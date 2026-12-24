// Tapo Desktop Client – recognises people and animals in the picture, on this computer
#include "detect.h"
#include "app.h"
#include "player.h"

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixdesc.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
}
#include <SDL.h>

#include "cpu.h"
#include "net.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

extern "C" const char g_detect_param[];
extern "C" const unsigned char g_detect_bin[];

const char* thing_name(Thing t) {
    static const char* const n[] = {"Person", "Cat", "Dog", "Bird", "Animal"};
    return n[(int)t];
}

const char* thing_key(Thing t) {
    static const char* const n[] = {"person", "cat", "dog", "bird", "animal"};
    return n[(int)t];
}

// ------------------------------------------------------------------ network

namespace {

constexpr int kClasses = 80, kBins = 8;
constexpr int kStrides[] = {8, 16, 32, 64};
constexpr int kLong = 640;  // longer side of the picture for the network
constexpr int kPart = 448;  // ... of an enlarged part
constexpr int kCell = 16;   // blocks for the comparison of two pictures

constexpr int kFirstAnimal = 14, kLastAnimal = 23;

// COCO class -> thing, -1 = of no interest
int thing_of(int c) {
    switch (c) {
        case 0: return (int)Thing::Person;
        case 14: return (int)Thing::Bird;
        case 15: return (int)Thing::Cat;
        case 16: return (int)Thing::Dog;
        default: return c >= 17 && c <= 23 ? (int)Thing::Animal : -1;  // horse, sheep, cow, ...
    }
}

float iou(const Box& a, const Box& b) {
    const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0), h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    if (w <= 0 || h <= 0) return 0;
    const float i = w * h;
    return i / (a.w() * a.h() + b.w() * b.h() - i);
}

// share of the smaller box that lies inside the other one
float inside(const Box& a, const Box& b) {
    const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0), h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    if (w <= 0 || h <= 0) return 0;
    return w * h / std::max(1e-9f, std::min(a.w() * a.h(), b.w() * b.h()));
}

bool same_group(Thing a, Thing b) { return (a == Thing::Person) == (b == Thing::Person); }

}  // namespace

struct ThingFinder::Impl {
    ncnn::Net net;
    bool ok = false;
    SwsContext *sws = nullptr, *sws_part = nullptr;
    std::vector<uint8_t> bgr;  // shrunk picture as the camera delivers it
    int w = 0, h = 0;          // its size
    int uw = 0, uh = 0;        // upright size
    int nw = 0, nh = 0;        // size of the network's input
    PicMap map;                // decoded picture (0..1) <-> upright picture (pixels)
    ncnn::Mat in;
    std::vector<uint8_t> cells;  // of the whole picture
    int cw = 0, ch = 0;
    float cell_w = 0, cell_h = 0;  // 0..1
    Box part{0, 0, 1, 1};      // what bgr shows of the picture
};

// Start of a part of a picture; x and y are even. False: format not supported.
static bool part_of(const AVFrame* f, int x, int y, const uint8_t* src[4]) {
    const AVPixFmtDescriptor* d = av_pix_fmt_desc_get((AVPixelFormat)f->format);
    if (!d || d->comp[0].depth != 8) return false;
    src[0] = f->data[0] + (ptrdiff_t)y * f->linesize[0] + x;
    src[1] = src[2] = src[3] = nullptr;
    if (f->format == AV_PIX_FMT_NV12) {
        src[1] = f->data[1] + (ptrdiff_t)(y / 2) * f->linesize[1] + x;
    } else if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) {
        for (int i = 1; i < 3; i++) src[i] = f->data[i] + (ptrdiff_t)(y / 2) * f->linesize[i] + x / 2;
    } else {
        return false;
    }
    return true;
}

ThingFinder::ThingFinder() : p_(std::make_unique<Impl>()) {
    ncnn::Option& o = p_->net.opt;
    o.num_threads = 1;
    o.use_vulkan_compute = false;
    p_->ok = p_->net.load_param_mem(g_detect_param) == 0 && p_->net.load_model(g_detect_bin) > 0;
}

ThingFinder::~ThingFinder() {
    sws_freeContext(p_->sws);
    sws_freeContext(p_->sws_part);
}

bool ThingFinder::ok() const { return p_->ok; }

bool ThingFinder::load(const AVFrame* f, const Look& look, const Box* part) {
    Impl& p = *p_;
    if (f->width < 16 || f->height < 16) return false;
    int fw = f->width, fh = f->height;
    const uint8_t* src[4] = {f->data[0], f->data[1], f->data[2], f->data[3]};
    p.part = {0, 0, 1, 1};
    if (part) {
        const int x = std::clamp((int)(part->x0 * f->width), 0, f->width - 16) & ~1, y = std::clamp((int)(part->y0 * f->height), 0, f->height - 16) & ~1;
        fw = std::clamp((int)(part->w() * f->width), 16, f->width - x) & ~1;
        fh = std::clamp((int)(part->h() * f->height), 16, f->height - y) & ~1;
        if (!part_of(f, x, y, src)) return false;
        p.part = {(float)x / f->width, (float)y / f->height, (float)(x + fw) / f->width, (float)(y + fh) / f->height};
    }
    const double s = (double)(part ? kPart : kLong) / std::max(fw, fh);
    const int w = std::max(16, (int)std::lround(fw * s)), h = std::max(16, (int)std::lround(fh * s));
    SwsContext*& sws = part ? p.sws_part : p.sws;
    sws = sws_getCachedContext(sws, fw, fh, (AVPixelFormat)f->format, w, h, AV_PIX_FMT_BGR24, s > 1 ? SWS_BILINEAR : SWS_AREA, nullptr,
                               nullptr, nullptr);
    if (!sws) return false;
    const int full = f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P;
    const int* k = sws_getCoefficients(SWS_CS_DEFAULT);
    sws_setColorspaceDetails(sws, k, full, k, 1, 0, 1 << 16, 1 << 16);
    const int stride = (w * 3 + 63) & ~63;
    p.bgr.resize((size_t)stride * h + 64);
    uint8_t* dst[4] = {p.bgr.data(), nullptr, nullptr, nullptr};
    int ls[4] = {stride, 0, 0, 0};
    sws_scale(sws, src, f->linesize, 0, fh, dst, ls);
    p.w = w;
    p.h = h;

    // The network only knows upright people: undo what a camera on the ceiling does.
    Look turn;
    turn.quarter = look.quarter;
    turn.flip_h = look.flip_h;
    turn.flip_v = look.flip_v;
    look_size(turn, w, h, p.uw, p.uh);
    p.map = map_picture(turn, w, h, 0, 0, (float)p.uw, (float)p.uh, 1, 0.5f, 0.5f);
    p.nw = (p.uw + 63) & ~63;
    p.nh = (p.uh + 63) & ~63;
    p.in.create(p.nw, p.nh, 3);
    static const float mean[3] = {103.53f, 116.28f, 123.675f}, norm[3] = {0.017429f, 0.017507f, 0.017125f};
    for (int c = 0; c < 3; c++) {
        ncnn::Mat ch = p.in.channel(c);
        ch.fill(0.0f);
        float lut[256];
        for (int i = 0; i < 256; i++) lut[i] = ((float)i - mean[c]) * norm[c];
        // the turns are exact: one step right or down in the upright picture is one step in the source
        const auto at = [&](float x, float y, int& sx, int& sy) {
            float u, v;
            p.map.to_texture(x + 0.5f, y + 0.5f, u, v);
            sx = std::clamp((int)std::floor(u * w), 0, w - 1);
            sy = std::clamp((int)std::floor(v * h), 0, h - 1);
        };
        for (int y = 0; y < p.uh; y++) {
            int x0, y0, x1, y1;
            at(0, (float)y, x0, y0);
            at((float)(p.uw - 1), (float)y, x1, y1);
            const ptrdiff_t step = x1 != x0 ? (x1 > x0 ? 3 : -3) : (y1 > y0 ? stride : -stride);
            const uint8_t* q = p.bgr.data() + (size_t)y0 * stride + (size_t)x0 * 3 + c;
            float* o = ch.row(y);
            for (int x = 0; x < p.uw; x++, q += step) o[x] = lut[*q];
        }
    }

    if (part) return true;
    // average green per block, for picture_change() and motion()
    const int cw = w / kCell, chh = h / kCell;
    p.cw = cw;
    p.ch = chh;
    p.cell_w = (float)kCell / w;
    p.cell_h = (float)kCell / h;
    p.cells.assign((size_t)cw * chh, 0);
    for (int y = 0; y < chh; y++)
        for (int x = 0; x < cw; x++) {
            int sum = 0;
            for (int j = 0; j < kCell; j++) {
                const uint8_t* q = p.bgr.data() + (size_t)(y * kCell + j) * stride + x * kCell * 3 + 1;
                for (int i = 0; i < kCell; i++) sum += q[i * 3];
            }
            p.cells[(size_t)y * cw + x] = (uint8_t)(sum / (kCell * kCell));
        }
    return true;
}

const std::vector<uint8_t>& ThingFinder::cells() const { return p_->cells; }

float picture_change(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    if (a.size() != b.size() || a.empty()) return 255;
    // Without the common part a slow change of the light does not count as movement.
    int sum = 0;
    for (size_t i = 0; i < a.size(); i++) sum += a[i] - b[i];
    const float mean = (float)sum / (float)a.size();
    float most = std::fabs(mean) > 12 ? std::fabs(mean) : 0;
    for (size_t i = 0; i < a.size(); i++) most = std::max(most, std::fabs((float)(a[i] - b[i]) - mean));
    return most;
}

float Motion::share(const Box& b) const {
    if (!cols) return 0;
    int n = 0, on = 0;
    for (int y = std::max(0, (int)(b.y0 / bh)); y < rows && y * bh < b.y1; y++)
        for (int x = std::max(0, (int)(b.x0 / bw)); x < cols && x * bw < b.x1; x++) {
            n++;
            on += hot[(size_t)y * cols + x];
        }
    return n ? (float)on / n : 0;
}

void ThingFinder::motion(const std::vector<uint8_t>& before, Motion& m) const {
    const Impl& p = *p_;
    m = Motion();
    if (before.size() != p.cells.size() || p.cells.empty()) return;
    const std::vector<uint8_t>& a = p.cells;
    m.cols = p.cw;
    m.rows = p.ch;
    m.bw = p.cell_w;
    m.bh = p.cell_h;
    int sum = 0, on = 0;
    for (size_t i = 0; i < a.size(); i++) sum += a[i] - before[i];
    const float mean = (float)sum / (float)a.size();
    m.hot.resize(a.size());
    for (size_t i = 0; i < a.size(); i++) on += m.hot[i] = std::fabs((float)(a[i] - before[i]) - mean) >= 6;
    m.local = on > 0 && on < (int)a.size() * 2 / 5;
    if (!m.local) return;
    // blocks that touch each other, or nearly so, belong together
    std::vector<uint8_t> left = m.hot;
    std::vector<std::pair<int, Box>> parts;
    for (int i = 0; i < (int)left.size(); i++) {
        if (!left[(size_t)i]) continue;
        std::vector<int> open{i};
        left[(size_t)i] = 0;
        int n = 0, x0 = m.cols, y0 = m.rows, x1 = 0, y1 = 0;
        while (!open.empty()) {
            const int at = open.back(), x = at % m.cols, y = at / m.cols;
            open.pop_back();
            n++;
            x0 = std::min(x0, x);
            y0 = std::min(y0, y);
            x1 = std::max(x1, x + 1);
            y1 = std::max(y1, y + 1);
            for (int v = std::max(0, y - 2); v < std::min(m.rows, y + 3); v++)
                for (int u = std::max(0, x - 2); u < std::min(m.cols, x + 3); u++) {
                    uint8_t& l = left[(size_t)v * m.cols + u];
                    if (l) open.push_back(v * m.cols + u);
                    l = 0;
                }
        }
        parts.push_back({n, {x0 * m.bw, y0 * m.bh, std::min(1.0f, x1 * m.bw), std::min(1.0f, y1 * m.bh)}});
    }
    std::sort(parts.begin(), parts.end(), [](auto& x, auto& y) { return x.first > y.first; });
    for (auto& q : parts) m.areas.push_back(q.second);
}

void ThingFinder::run(float min_score, std::vector<Found>& out) {
    out.clear();
    Impl& p = *p_;
    if (!p.ok) return;
    ncnn::Mat o;
    {
        ncnn::Extractor ex = p.net.create_extractor();
        ex.set_light_mode(true);
        if (ex.input("data", p.in) != 0 || ex.extract("output", o) != 0) return;
    }
    if (o.w != kClasses + 4 * kBins) return;
    std::vector<Found> all;
    int row = 0;
    for (const int st : kStrides) {
        const int gw = (p.nw + st - 1) / st, gh = (p.nh + st - 1) / st;
        for (int gy = 0; gy < gh; gy++)
            for (int gx = 0; gx < gw; gx++, row++) {
                if (row >= o.h) return;
                const float* r = o.row(row);
                const int best = (int)(std::max_element(r, r + kClasses) - r);
                // The network does not know rabbits, guinea pigs or hedgehogs and wavers between the
                // animals that it does know: together they count, but then without a name.
                const float* kind = std::max_element(r + kFirstAnimal, r + kLastAnimal + 1);
                float animal = 0;
                for (int i = kFirstAnimal; i <= kLastAnimal; i++) animal += r[i] > 0.05f ? r[i] : 0;
                animal = std::min(animal, 0.99f);
                const bool person = r[0] >= animal;
                const float score = person ? r[0] : animal;
                if (score < min_score || (thing_of(best) < 0 && r[best] > score)) continue;
                const Thing t = person ? Thing::Person : *kind >= 0.45f && *kind >= animal * 0.65f ? (Thing)thing_of((int)(kind - r)) : Thing::Animal;
                float side[4];  // distance to left, top, right, bottom as a distribution over bins
                for (int s = 0; s < 4; s++) {
                    const float* b = r + kClasses + s * kBins;
                    const float top = *std::max_element(b, b + kBins);
                    float sum = 0, e = 0;
                    for (int i = 0; i < kBins; i++) {
                        const float v = std::exp(b[i] - top);
                        sum += v;
                        e += v * i;
                    }
                    side[s] = e / sum * st;
                }
                const float cx = (float)gx * st, cy = (float)gy * st;
                Found f;
                f.what = t;
                f.score = score;
                f.kind = person ? Thing::Person : (Thing)thing_of((int)(kind - r));
                f.alone = person ? r[0] : *kind;
                f.box = {std::clamp(cx - side[0], 0.0f, (float)p.uw), std::clamp(cy - side[1], 0.0f, (float)p.uh),
                         std::clamp(cx + side[2], 0.0f, (float)p.uw), std::clamp(cy + side[3], 0.0f, (float)p.uh)};
                if (f.box.w() < 6 || f.box.h() < 6) continue;
                all.push_back(f);
            }
    }
    std::sort(all.begin(), all.end(), [](const Found& a, const Found& b) { return a.score > b.score; });
    for (const Found& f : all) {
        bool dup = false;
        for (const Found& k : out)
            dup |= same_group(f.what, k.what) && (iou(f.box, k.box) > 0.5f || inside(f.box, k.box) > 0.85f);
        if (!dup) out.push_back(f);
        if (out.size() >= 50) break;
    }
    for (Found& f : out) {  // back to the decoded picture
        float u0, v0, u1, v1;
        p.map.to_texture(f.box.x0, f.box.y0, u0, v0);
        p.map.to_texture(f.box.x1, f.box.y1, u1, v1);
        f.box = {std::clamp(std::min(u0, u1), 0.0f, 1.0f), std::clamp(std::min(v0, v1), 0.0f, 1.0f),
                 std::clamp(std::max(u0, u1), 0.0f, 1.0f), std::clamp(std::max(v0, v1), 0.0f, 1.0f)};
        const Box& q = p.part;
        f.box = {q.x0 + f.box.x0 * q.w(), q.y0 + f.box.y0 * q.h(), q.x0 + f.box.x1 * q.w(), q.y0 + f.box.y1 * q.h()};
    }
}

// ----------------------------------------------------------------- tracking

static constexpr int64_t kSec = 1000000;

std::vector<size_t> Tracker::update(const std::vector<Found>& found, int64_t now, float start_score) {
    std::vector<size_t> news;
    struct Pair {
        float q;
        size_t t, f;
    };
    std::vector<Pair> pairs;
    for (size_t t = 0; t < tracks_.size(); t++)
        for (size_t f = 0; f < found.size(); f++) {
            const Track& a = tracks_[t];
            const Box& b = found[f].box;
            if (!same_group(a.what, found[f].what)) continue;
            float q = iou(a.box, b);
            if (q < 0.2f && now - a.seen < 2 * kSec) {
                // fast things may not overlap from one picture to the next
                const float dx = (a.box.x0 + a.box.x1 - b.x0 - b.x1) * 0.5f, dy = (a.box.y0 + a.box.y1 - b.y0 - b.y1) * 0.5f;
                const float size = std::sqrt(a.box.w() * a.box.h()) + std::sqrt(b.w() * b.h());
                const float ratio = (a.box.w() * a.box.h()) / std::max(1e-6f, b.w() * b.h());
                if (dx * dx + dy * dy < size * size * 0.5f && ratio > 0.4f && ratio < 2.5f) q = 0.1f;
            }
            if (q >= 0.1f) pairs.push_back({q, t, f});
        }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.q > b.q; });
    std::vector<bool> tu(tracks_.size()), fu(found.size());
    const auto feed = [&](Track& t, const Found& f) {
        t.votes[(int)f.what] += f.score;
        t.what = (Thing)(std::max_element(t.votes, t.votes + (int)Thing::Count) - t.votes);
        t.score = t.hits ? t.score * 0.6f + f.score * 0.4f : f.score;
        t.hits++;
    };
    for (const Pair& p : pairs) {
        if (tu[p.t] || fu[p.f]) continue;
        tu[p.t] = fu[p.f] = true;
        Track& t = tracks_[p.t];
        const Box& b = found[p.f].box;
        feed(t, found[p.f]);
        {
            const float dt = std::max(0.05f, (float)(now - t.seen) / kSec), dead = 0.02f;  // jitter is no movement
            float vx = (b.x0 + b.x1 - t.box.x0 - t.box.x1) * 0.5f / dt, vy = (b.y0 + b.y1 - t.box.y0 - t.box.y1) * 0.5f / dt;
            if (dt > 1 || std::fabs(vx) + std::fabs(vy) < dead) vx = vy = 0;
            t.vx = t.vx * 0.5f + vx * 0.5f;
            t.vy = t.vy * 0.5f + vy * 0.5f;
        }
        const float k = t.vx != 0 || t.vy != 0 ? 0.9f : 0.6f;  // steady frames at rest, quick ones in motion
        t.box = {t.box.x0 + (b.x0 - t.box.x0) * k, t.box.y0 + (b.y0 - t.box.y0) * k, t.box.x1 + (b.x1 - t.box.x1) * k, t.box.y1 + (b.y1 - t.box.y1) * k};
        t.seen = now;
        if (!t.confirmed) {
            if (t.hits >= 3 || (t.hits >= 2 && t.score >= start_score + 0.1f)) {
                t.confirmed = true;
                t.moved = now;
                t.anchor = t.box;
                news.push_back(p.t);
            }
        } else if (iou(t.anchor, t.box) < 0.6f) {
            if (now - t.moved > 30 * kSec) news.push_back(p.t);
            t.moved = now;
            t.anchor = t.box;
        }
    }
    for (size_t f = 0; f < found.size(); f++) {
        if (fu[f] || found[f].vague || found[f].score < start_score) continue;
        Track t;
        t.id = next_++;
        t.box = t.anchor = found[f].box;
        t.seen = t.moved = now;
        feed(t, found[f]);
        tracks_.push_back(t);
    }
    // Something that rested stays known for a while: if it is not recognised for a moment, it
    // must not count as new afterwards.
    std::vector<Track> keep;
    std::vector<size_t> moved_news;
    for (size_t i = 0; i < tracks_.size(); i++) {
        const Track& t = tracks_[i];
        const int64_t patience = !t.confirmed ? 1500000 : t.seen - t.moved > 8 * kSec ? 300 * kSec : 4 * kSec;
        if (now - t.seen > patience) continue;
        if (std::find(news.begin(), news.end(), i) != news.end()) moved_news.push_back(keep.size());
        keep.push_back(t);
    }
    tracks_ = std::move(keep);
    return moved_news;
}

void Tracker::still(int64_t now) {
    for (Track& t : tracks_)
        if (t.confirmed && now - t.seen < 4 * kSec) {
            t.seen = now;
            t.vx = t.vy = 0;
        }
}

// ------------------------------------------------------------------ worker

static constexpr float kLevels[3] = {0.62f, 0.5f, 0.4f};

// Part of the picture that deserves a second look: something moves there, or something was there
// a moment ago, and the first look found nothing.
static bool closer_area(const Motion& m, const std::vector<Box>& known, const std::vector<Found>& found, Box& area) {
    const auto covered = [&](const Box& b) {
        return std::any_of(found.begin(), found.end(), [&](const Found& f) { return inside(f.box, b) > 0.4f; });
    };
    const Box* b = nullptr;
    if (m.local)
        for (const Box& a : m.areas)
            if (!covered(a)) {
                b = &a;
                break;
            }
    if (!b)
        for (const Box& k : known)
            if (!covered(k)) {
                b = &k;
                break;
            }
    if (!b) return false;
    // some surroundings, equally large in both directions relative to the picture
    const float side = std::max(0.25f, std::max(b->w(), b->h()) * 1.6f);
    if (side > 0.6f) return false;  // no gain
    const float x = std::clamp((b->x0 + b->x1 - side) * 0.5f, 0.0f, 1 - side), y = std::clamp((b->y0 + b->y1 - side) * 0.5f, 0.0f, 1 - side);
    area = {x, y, x + side, y + side};
    return true;
}

// Adds the results of the second look that are really new. True: one of them scores enough.
static bool add_near(const std::vector<Found>& near, const Box& area, float enough, std::vector<Found>& found) {
    bool hit = false;
    for (const Found& n : near) {
        const float e = 0.01f;  // cut off by the edge of the part?
        const int cut = (area.x0 > 0 && n.box.x0 < area.x0 + e) + (area.y0 > 0 && n.box.y0 < area.y0 + e) +
                        (area.x1 < 1 && n.box.x1 > area.x1 - e) + (area.y1 < 1 && n.box.y1 > area.y1 - e);
        if (cut > 1) continue;
        bool known = false;
        for (Found& f : found)
            if (same_group(f.what, n.what) && (iou(f.box, n.box) > 0.4f || inside(f.box, n.box) > 0.7f)) {
                known = true;
                if (n.score > f.score) {
                    f = n;
                    hit |= n.score >= enough;
                }
                break;
            }
        if (!known) {
            found.push_back(n);
            hit |= n.score >= enough;
        }
    }
    return hit;
}

// Part of the picture around the thing as a small JPEG for the notification.
static bool write_preview(const AVFrame* f, const Box& b, const Look& look, const std::string& file) {
    const float bw = b.w() * f->width, bh = b.h() * f->height;
    const float side = std::min({std::max({bw, bh, f->height * 0.3f}) * 1.4f, (float)f->width, (float)f->height});
    const int n = std::max(32, (int)side) & ~1;
    if (n > f->width || n > f->height) return false;
    const int x = std::clamp((int)((b.x0 + b.x1) * 0.5f * f->width - n * 0.5f), 0, f->width - n) & ~1;
    const int y = std::clamp((int)((b.y0 + b.y1) * 0.5f * f->height - n * 0.5f), 0, f->height - n) & ~1;
    const uint8_t* src[4];
    if (!part_of(f, x, y, src)) return false;
    AVFrame* o = av_frame_alloc();
    o->format = AV_PIX_FMT_YUV420P;
    o->width = o->height = std::min(n, 384);
    o->color_range = AVCOL_RANGE_JPEG;
    bool ok = false;
    SwsContext* s = av_frame_get_buffer(o, 0) < 0 ? nullptr
                                                   : sws_getContext(n, n, (AVPixelFormat)f->format, o->width, o->height, AV_PIX_FMT_YUV420P,
                                                                    SWS_AREA, nullptr, nullptr, nullptr);
    if (s) {
        const int full = f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P;
        const int* k = sws_getCoefficients(SWS_CS_DEFAULT);
        sws_setColorspaceDetails(s, k, full, k, 1, 0, 1 << 16, 1 << 16);
        sws_scale(s, src, f->linesize, 0, n, o->data, o->linesize);
        sws_freeContext(s);
        Look turn;
        turn.quarter = look.quarter;
        turn.flip_h = look.flip_h;
        turn.flip_v = look.flip_v;
        AVFrame* t = turn.geometry() ? render_geometry(o, turn) : nullptr;
        const size_t sl = file.rfind('/');
        mkdirs(file.substr(0, sl), 0700);
        std::string err;
        ok = save_jpeg(t ? t : o, file, err);
        if (ok) chmod(file.c_str(), 0600);
        av_frame_free(&t);
    }
    av_frame_free(&o);
    return ok;
}

void DetectHub::stop() {
    {
        std::lock_guard<std::mutex> lk(mx_);
        quit_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
    std::lock_guard<std::mutex> lk(mx_);
    for (auto& c : cams_) av_frame_free(&c.second.next);
    cams_.clear();
}

void DetectHub::set(const std::string& id, const DetectConfig& c) {
    std::lock_guard<std::mutex> lk(mx_);
    auto it = cams_.find(id);
    if (it != cams_.end() && it->second.cfg == c) return;
    Cam& cam = cams_[id];
    const bool reset = it == cams_.end() || cam.cfg.things != c.things || cam.cfg.look.quarter != c.look.quarter;
    cam.cfg = c;
    if (reset) {
        cam.tracker = Tracker();
        cam.gen = ++gen_;  // a result that is being worked out no longer counts
    }
}

void DetectHub::remove(const std::string& id) {
    std::lock_guard<std::mutex> lk(mx_);
    auto it = cams_.find(id);
    if (it == cams_.end()) return;
    av_frame_free(&it->second.next);
    cams_.erase(it);
}

std::vector<std::string> DetectHub::cameras() {
    std::lock_guard<std::mutex> lk(mx_);
    std::vector<std::string> r;
    for (auto& c : cams_) r.push_back(c.first);
    return r;
}

void DetectHub::submit(const std::string& id, const AVFrame* f) {
    {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = cams_.find(id);
        if (it == cams_.end() || failed_ || quit_) return;
        Cam& c = it->second;
        const int64_t now = av_gettime_relative();
        if (now < c.due) return;
        c.due = now + (c.cfg.shown ? 160000 : 350000);
        av_frame_free(&c.next);
        c.next = av_frame_clone(f);
        c.next_t = now;
        if (!th_.joinable()) th_ = std::thread(&DetectHub::run, this);
    }
    cv_.notify_one();
}

std::vector<Seen> DetectHub::seen(const std::string& id) {
    std::lock_guard<std::mutex> lk(mx_);
    std::vector<Seen> r;
    auto it = cams_.find(id);
    if (it == cams_.end()) return r;
    const int64_t now = av_gettime_relative();
    for (auto& t : it->second.tracker.tracks())
        if (it->second.tracker.visible(t, now)) {
            // the examination takes a moment; things move on in the meantime
            const float age = std::min((float)(now - t.seen) / kSec, 0.5f), dx = t.vx * age, dy = t.vy * age;
            r.push_back({t.id, t.what, t.score, {t.box.x0 + dx, t.box.y0 + dy, t.box.x1 + dx, t.box.y1 + dy},
                         it->second.tracker.active(t, now)});
        }
    return r;
}

unsigned DetectHub::active(const std::string& id) {
    unsigned b = 0;
    for (auto& s : seen(id))
        if (s.active) b |= thing_bit(s.what);
    return b;
}

bool DetectHub::watching(const std::string& id) {
    std::lock_guard<std::mutex> lk(mx_);
    auto it = cams_.find(id);
    return !failed_ && it != cams_.end() && it->second.done && av_gettime_relative() - it->second.done < 10 * kSec;
}

bool DetectHub::take_event(DetectEvent& e) {
    std::lock_guard<std::mutex> lk(mx_);
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

bool DetectHub::failed() {
    std::lock_guard<std::mutex> lk(mx_);
    return failed_;
}

float DetectHub::cost_ms() {
    std::lock_guard<std::mutex> lk(mx_);
    return cost_;
}

void DetectHub::run() {
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);  // on Linux this is per thread
    const int64_t t_load = av_gettime_relative();
    ThingFinder finder;
    if (!finder.ok()) {
        logf("detection: cannot load the network");
        std::lock_guard<std::mutex> lk(mx_);
        failed_ = true;
        return;
    }
    logf("detection: network loaded in %d ms", (int)((av_gettime_relative() - t_load) / 1000));
    std::vector<Found> found;
    std::unique_lock<std::mutex> lk(mx_);
    for (;;) {
        // the next camera in turn that has a picture waiting
        std::map<std::string, Cam>::iterator it;
        const auto pick = [&] {
            it = cams_.upper_bound(last_);
            for (size_t i = 0; i <= cams_.size(); i++) {
                if (it == cams_.end()) it = cams_.begin();
                if (it == cams_.end()) return false;
                if (it->second.next) return true;
                ++it;
            }
            return false;
        };
        cv_.wait(lk, [&] { return quit_ || pick(); });
        if (quit_) return;
        const std::string id = last_ = it->first;
        AVFrame* f = it->second.next;
        it->second.next = nullptr;
        const int64_t taken = it->second.next_t;
        const DetectConfig cfg = it->second.cfg;
        const unsigned gen = it->second.gen;
        const std::vector<uint8_t> base = it->second.base;
        const bool settled = it->second.settled;
        const int64_t ran = it->second.ran;
        std::vector<Box> known;  // places of what was there a moment ago
        for (auto& t : it->second.tracker.tracks())
            if (t.confirmed && taken - t.seen < 10 * kSec) known.push_back(t.box);
        Box closer = it->second.closer;
        int in_vain = it->second.in_vain;
        int64_t closer_at = it->second.closer_at;
        lk.unlock();

        const int64_t t0 = av_gettime_relative();
        const float start = kLevels[std::clamp(cfg.sensitivity, 0, 2)];
        const bool loaded = finder.load(f, cfg.look);
        // an unchanged picture needs no second look; every few seconds it gets one nevertheless
        const bool rest = loaded && settled && t0 - ran < 3 * kSec && picture_change(finder.cells(), base) < 6;
        if (loaded && !rest) {
            finder.run(start * 0.45f, found);
            Motion m;
            finder.motion(base, m);
            Box area;
            // a second look at small or distant things, enlarged
            if (t0 >= closer_at && closer_area(m, known, found, area)) {
                if (iou(area, closer) < 0.2f) in_vain = 0;
                closer = area;
                std::vector<Found> near;
                if (finder.load(f, cfg.look, &area)) finder.run(start * 0.45f, near);
                const bool hit = add_near(near, area, start * 0.7f, found);
                in_vain = hit ? 0 : std::min(in_vain + 1, 6);
                closer_at = hit ? 0 : t0 + (kSec / 4 << in_vain);
            }
            // What moves is hardly a cushion that looks a bit like a cat. An animal that the network
            // cannot name has to move once before it counts.
            for (Found& x : found) {
                if (!cfg.small) {
                    x.what = x.kind;
                    x.score = x.alone;
                }
                const bool moves = m.local && m.share(x.box) > 0.12f;
                x.vague = !moves && x.alone < start;
                if (moves) x.score = std::min(0.99f, x.score + 0.12f);
            }
            found.erase(std::remove_if(found.begin(), found.end(),
                                       [&](const Found& x) { return x.score < start * 0.7f || !(cfg.things & thing_bit(x.what)); }),
                        found.end());
        }
        const int64_t t1 = av_gettime_relative();

        lk.lock();
        std::vector<DetectEvent> news;
        std::vector<Box> where;
        it = cams_.find(id);
        if (loaded && it != cams_.end() && it->second.gen == gen) {
            Cam& c = it->second;
            const size_t before = c.tracker.tracks().size();
            if (rest) {
                c.tracker.still(taken);
            } else {
                cost_ = cost_ <= 0 ? (float)(t1 - t0) / 1000 : cost_ * 0.9f + (float)(t1 - t0) / 10000;
                for (size_t i : c.tracker.update(found, taken, start)) {
                    const Tracker::Track& t = c.tracker.tracks()[i];
                    news.push_back({id, t.what, ""});
                    where.push_back(t.box);
                    logf("detection: %s (%.0f %%)", thing_key(t.what), t.score * 100);
                }
                c.base = finder.cells();
                c.closer = closer;
                c.in_vain = in_vain;
                c.closer_at = closer_at;
                c.ran = t1;
                c.settled = true;
                for (auto& t : c.tracker.tracks()) c.settled &= t.confirmed && (t.seen == taken || taken - t.seen > 4 * kSec);
            }
            c.done = t1;
            if (before || !c.tracker.tracks().empty()) {
                SDL_Event e{};
                e.type = wake_;
                SDL_PushEvent(&e);
            }
        }
        if (!news.empty()) {
            lk.unlock();
            // a name of its own for every picture: desktops keep images by name
            const std::string file = cfg.preview + "-" + std::to_string(t1 / 1000) + ".jpg";
            if (!cfg.preview.empty() && write_preview(f, where[0], cfg.look, file)) news[0].preview = file;
            lk.lock();
            it = cams_.find(id);
            if (it != cams_.end() && !news[0].preview.empty()) {
                if (!it->second.old_preview.empty()) unlink(it->second.old_preview.c_str());
                it->second.old_preview = news[0].preview;
            }
            for (auto& n : news) events_.push_back(std::move(n));
            SDL_Event e{};
            e.type = wake_;
            SDL_PushEvent(&e);
        }
        av_frame_free(&f);
        cv_.wait_for(lk, std::chrono::microseconds(std::min<int64_t>(t1 - t0, kSec)), [&] { return quit_; });
        if (quit_) return;
    }
}
