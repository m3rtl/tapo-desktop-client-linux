// Tapo Desktop Client – picture: straightening, mirroring, enhancement filters and effects
#include "picture.h"

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

static constexpr float kPi = 3.14159265358979f;

static uint8_t u8(float v) { return (uint8_t)std::clamp((int)std::lround(v), 0, 255); }

// ----------------------------------------------------------------- settings

static const char* const kEffectKeys[] = {"none", "gray", "sepia", "negative", "nightvision", "heat"};

const char* effect_key(Effect e) { return kEffectKeys[std::clamp((int)e, 0, (int)Effect::Count - 1)]; }

Effect effect_from_key(const char* s) {
    for (int i = 0; i < (int)Effect::Count; i++)
        if (!strcmp(s, kEffectKeys[i])) return (Effect)i;
    return Effect::None;
}

void Look::reset_geometry() {
    angle = 0;
    quarter = 0;
    flip_h = flip_v = false;
    crop = true;
}

void Look::reset_filters() {
    Look d;
    d.angle = angle;
    d.quarter = quarter;
    d.flip_h = flip_h;
    d.flip_v = flip_v;
    d.crop = crop;
    *this = d;
}

void Look::sanitize() {
    if (!std::isfinite(angle)) angle = 0;
    angle = std::clamp(angle, -45.0f, 45.0f);
    if (std::fabs(angle) < 0.05f) angle = 0;
    quarter = ((quarter % 4) + 4) % 4;
    for (int* v : {&brightness, &contrast, &shadows, &saturation, &warmth}) *v = std::clamp(*v, -100, 100);
    for (int* v : {&clarity, &sharpness, &denoise}) *v = std::clamp(*v, 0, 100);
    if ((int)effect < 0 || effect >= Effect::Count) effect = Effect::None;
}

bool Look::same_filters(const Look& o) const {
    return auto_levels == o.auto_levels && brightness == o.brightness && contrast == o.contrast && shadows == o.shadows &&
           saturation == o.saturation && warmth == o.warmth && clarity == o.clarity && sharpness == o.sharpness &&
           denoise == o.denoise && effect == o.effect;
}

const char* const kFilterPresetNames[kFilterPresets] = {"Original", "Clear", "Night", "Haze", "Vivid"};

void apply_filter_preset(Look& l, int i) {
    const Effect e = l.effect;
    l.reset_filters();
    l.effect = e;  // effects are chosen separately
    switch (i) {
        case 1:  // clear: a little of everything
            l.auto_levels = true;
            l.clarity = 25;
            l.sharpness = 20;
            break;
        case 2:  // night: lift the dark parts, calm the noise
            l.denoise = 60;
            l.shadows = 35;
            l.clarity = 25;
            l.sharpness = 15;
            break;
        case 3:  // haze, fog, dirty window
            l.auto_levels = true;
            l.contrast = 15;
            l.clarity = 60;
            l.saturation = 15;
            break;
        case 4:  // vivid
            l.contrast = 15;
            l.saturation = 35;
            l.sharpness = 20;
            break;
        default:
            l.effect = Effect::None;
            break;
    }
}

// ------------------------------------------------------------------ filters

PictureFilter::~PictureFilter() = default;

void PictureFilter::reset() {
    w_ = h_ = 0;
    lo_ = hi_ = -1;
}

// Recursive noise reduction: small differences to the previous picture are mostly noise and get
// averaged away, large ones are movement and pass unchanged.
void PictureFilter::denoise(uint8_t* p, int stride, int w, int h, std::vector<uint8_t>& prev, const int16_t* lut, bool fresh) {
    if (fresh || prev.size() != (size_t)w * h) {
        prev.resize((size_t)w * h);
        for (int y = 0; y < h; y++) memcpy(&prev[(size_t)y * w], p + (size_t)y * stride, (size_t)w);
        return;
    }
    for (int y = 0; y < h; y++) {
        uint8_t *s = p + (size_t)y * stride, *q = &prev[(size_t)y * w];
        for (int x = 0; x < w; x++) s[x] = q[x] = (uint8_t)(q[x] + lut[(int)s[x] - (int)q[x] + 255]);
    }
}

static constexpr int kTilesX = 8, kTilesY = 6;

AVFrame* PictureFilter::process(const AVFrame* in, const Look& l) {
    if (!l.filters()) return nullptr;
    const bool nv12 = in->format == AV_PIX_FMT_NV12;
    if (!nv12 && in->format != AV_PIX_FMT_YUV420P && in->format != AV_PIX_FMT_YUVJ420P) return nullptr;
    const int w = in->width, h = in->height, cw = (w + 1) / 2, ch = (h + 1) / 2;
    if (w < 16 || h < 16) return nullptr;
    const bool full = in->format == AV_PIX_FMT_YUVJ420P || in->color_range == AVCOL_RANGE_JPEG;
    const float lo = full ? 0.0f : 16.0f, span = full ? 255.0f : 219.0f;

    AVFrame* out = av_frame_alloc();
    if (!out) return nullptr;
    out->format = full ? AV_PIX_FMT_YUVJ420P : AV_PIX_FMT_YUV420P;
    out->width = w;
    out->height = h;
    if (av_frame_get_buffer(out, 0) < 0) {
        av_frame_free(&out);
        return nullptr;
    }
    out->color_range = full ? AVCOL_RANGE_JPEG : in->color_range;
    out->colorspace = in->colorspace;
    out->pts = in->pts;

    uint8_t *Y = out->data[0], *U = out->data[1], *V = out->data[2];
    const int ys = out->linesize[0], us = out->linesize[1], vs = out->linesize[2];
    for (int y = 0; y < h; y++) memcpy(Y + (size_t)y * ys, in->data[0] + (ptrdiff_t)y * in->linesize[0], (size_t)w);
    for (int y = 0; y < ch; y++) {
        uint8_t *u = U + (size_t)y * us, *v = V + (size_t)y * vs;
        if (nv12) {
            const uint8_t* s = in->data[1] + (ptrdiff_t)y * in->linesize[1];
            for (int x = 0; x < cw; x++) {
                u[x] = s[x * 2];
                v[x] = s[x * 2 + 1];
            }
        } else {
            memcpy(u, in->data[1] + (ptrdiff_t)y * in->linesize[1], (size_t)cw);
            memcpy(v, in->data[2] + (ptrdiff_t)y * in->linesize[2], (size_t)cw);
        }
    }
    const bool fresh = w != w_ || h != h_;
    w_ = w;
    h_ = h;

    // ---- noise
    if (l.denoise > 0) {
        const float k = l.denoise / 100.0f;
        const float limit = 4 + 22 * k;           // differences beyond this are movement
        const float keep = 0.45f + 0.47f * k;     // how much of the old picture stays
        int16_t lut[511];
        for (int i = 0; i < 511; i++) {
            const float d = (float)(i - 255), t = std::min(1.0f, std::fabs(d) / limit);
            const float a = 1 - keep * (1 - t * t) * (1 - t * t);  // 1 = take the new value
            float o = d * a;
            if (d != 0 && std::fabs(o) < 1) o = d > 0 ? 1.0f : -1.0f;  // rounding must not freeze a value
            lut[i] = (int16_t)std::lround(o);
        }
        denoise(Y, ys, w, h, prev_y_, lut, fresh);
        denoise(U, us, cw, ch, prev_u_, lut, fresh);
        denoise(V, vs, cw, ch, prev_v_, lut, fresh);
    } else {
        prev_y_.clear();
        prev_u_.clear();
        prev_v_.clear();
    }

    // ---- automatic levels: ignore the darkest and brightest 0.5 %
    float a = 0, b = 1;
    if (l.auto_levels) {
        unsigned hist[256] = {0}, n = 0;
        for (int y = 0; y < h; y += 4) {
            const uint8_t* s = Y + (size_t)y * ys;
            for (int x = 0; x < w; x += 4, n++) hist[s[x]]++;
        }
        const unsigned cut = n / 200;
        int i0 = 0, i1 = 255;
        for (unsigned c = 0; i0 < 255 && (c += hist[i0]) <= cut;) i0++;
        for (unsigned c = 0; i1 > 0 && (c += hist[i1]) <= cut;) i1--;
        float t0 = std::clamp((i0 - lo) / span, 0.0f, 0.6f), t1 = std::clamp((i1 - lo) / span, 0.0f, 1.0f);
        if (t1 - t0 < 0.33f) {  // at most three times the contrast: do not turn noise into a picture
            const float mid = std::clamp((t0 + t1) * 0.5f, 0.165f, 0.835f);
            t0 = mid - 0.165f;
            t1 = mid + 0.165f;
        }
        if (lo_ < 0 || fresh) {
            lo_ = t0;
            hi_ = t1;
        } else {  // slowly, so that the picture does not pump
            lo_ += (t0 - lo_) * 0.08f;
            hi_ += (t1 - hi_) * 0.08f;
        }
        a = lo_;
        b = hi_;
    } else {
        lo_ = hi_ = -1;
    }

    // ---- one tone curve for levels, brightness, contrast, shadows and negative
    const float gamma = std::pow(2.0f, -l.shadows / 80.0f), gain = std::pow(2.2f, l.contrast / 100.0f);
    uint8_t tone[256];
    for (int i = 0; i < 256; i++) {
        float t = std::clamp(((i - lo) / span - a) / std::max(0.05f, b - a), 0.0f, 1.0f);
        t = std::pow(t, gamma);
        t = (t - 0.5f) * gain + 0.5f + l.brightness / 200.0f;
        if (l.effect == Effect::Negative) t = 1 - t;
        tone[i] = u8(lo + std::clamp(t, 0.0f, 1.0f) * span);
    }

    if (l.clarity > 0) {
        // Local contrast (CLAHE): a tone curve per tile, blended between the tile centers.
        const float k = l.clarity / 100.0f;
        const bool init = fresh || tiles_.size() != (size_t)kTilesX * kTilesY * 256;
        tiles_.resize((size_t)kTilesX * kTilesY * 256);
        for (int ty = 0; ty < kTilesY; ty++)
            for (int tx = 0; tx < kTilesX; tx++) {
                const int x0 = w * tx / kTilesX, x1 = w * (tx + 1) / kTilesX, y0 = h * ty / kTilesY, y1 = h * (ty + 1) / kTilesY;
                float hist[256] = {0};
                float n = 0;
                for (int y = y0; y < y1; y += 2)
                    for (int x = x0; x < x1; x += 2, n++) hist[Y[(size_t)y * ys + x]]++;
                n = std::max(n, 1.0f);
                const float clip = n / 256 * 3.0f;
                float over = 0;
                for (float& v : hist)
                    if (v > clip) {
                        over += v - clip;
                        v = clip;
                    }
                float sum = 0;
                int* t = &tiles_[(size_t)(ty * kTilesX + tx) * 256];
                for (int i = 0; i < 256; i++) {
                    sum += hist[i] + over / 256;
                    const float eq = lo + sum / n * span;
                    const int v = (int)((i + (eq - i) * k) * 256);
                    t[i] = init ? v : t[i] + (v - t[i]) / 8;  // smooth over time against flicker
                }
            }
        std::vector<uint8_t> curve(tiles_.size());
        for (size_t i = 0; i < tiles_.size(); i++) curve[i] = tone[std::clamp((tiles_[i] + 128) >> 8, 0, 255)];
        // per column: left tile and weight
        std::vector<int> cx((size_t)w), wx((size_t)w);
        for (int x = 0; x < w; x++) {
            const float f = std::clamp((x + 0.5f) * kTilesX / w - 0.5f, 0.0f, kTilesX - 1.001f);
            cx[x] = (int)f * 256;
            wx[x] = (int)((f - (int)f) * 256);
        }
        for (int y = 0; y < h; y++) {
            const float f = std::clamp((y + 0.5f) * kTilesY / h - 0.5f, 0.0f, kTilesY - 1.001f);
            const int ty = (int)f, wy = (int)((f - ty) * 256);
            const uint8_t *t0 = &curve[(size_t)ty * kTilesX * 256], *t1 = t0 + kTilesX * 256;
            uint8_t* s = Y + (size_t)y * ys;
            for (int x = 0; x < w; x++) {
                const int i = cx[x] + s[x], p = wx[x];
                const int r0 = t0[i] * (256 - p) + t0[i + 256] * p, r1 = t1[i] * (256 - p) + t1[i + 256] * p;
                s[x] = (uint8_t)((r0 * (256 - wy) + r1 * wy + 32768) >> 16);
            }
        }
    } else {
        tiles_.clear();
        bool same = true;
        for (int i = (int)lo; i <= (int)(lo + span); i++) same &= tone[i] == i;
        if (!same)
            for (int y = 0; y < h; y++) {
                uint8_t* s = Y + (size_t)y * ys;
                for (int x = 0; x < w; x++) s[x] = tone[s[x]];
            }
    }

    // ---- sharpness: unsharp mask that leaves tiny differences (noise) alone
    if (l.sharpness > 0) {
        const int amount = l.sharpness * 80 / 100, core = 2;  // amount: 32 = add the difference once
        for (auto& r : row_) r.resize((size_t)w);
        uint8_t *up = row_[0].data(), *cur = row_[1].data(), *dn = row_[2].data();
        memcpy(cur, Y, (size_t)w);
        memcpy(up, Y, (size_t)w);
        for (int y = 0; y < h; y++) {
            memcpy(dn, Y + (size_t)std::min(y + 1, h - 1) * ys, (size_t)w);
            uint8_t* d = Y + (size_t)y * ys;
            for (int x = 1; x < w - 1; x++) {
                const int blur = up[x - 1] + 2 * up[x] + up[x + 1] + 2 * cur[x - 1] + 4 * cur[x] + 2 * cur[x + 1] + dn[x - 1] +
                                 2 * dn[x] + dn[x + 1];
                int e = cur[x] * 16 - blur;  // 1/16 steps
                const int m = std::max(std::abs(e) - core * 16, 0);
                e = e < 0 ? -m : m;
                d[x] = (uint8_t)std::clamp(cur[x] + ((e * amount) >> 9), 0, 255);
            }
            uint8_t* t = up;
            up = cur;
            cur = dn;
            dn = t;
        }
    }

    // ---- colour
    if (l.effect == Effect::Heat) {
        // false colours from dark blue over magenta and orange to pale yellow
        static const float stops[6][3] = {{0, 0, 20}, {50, 10, 110}, {150, 30, 120}, {225, 85, 50}, {250, 175, 40}, {255, 250, 200}};
        uint8_t ly[256], lu[256], lv[256];
        for (int i = 0; i < 256; i++) {
            const float t = std::clamp((i - lo) / span, 0.0f, 1.0f) * 4.999f;
            const int s = (int)t;
            float c[3];
            for (int j = 0; j < 3; j++) c[j] = (stops[s][j] + (stops[s + 1][j] - stops[s][j]) * (t - s)) / 255;
            const float yy = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2], cs = full ? 255.0f : 224.0f;
            ly[i] = u8(lo + yy * span);
            lu[i] = u8(128 + (c[2] - yy) * 0.564f * cs);
            lv[i] = u8(128 + (c[0] - yy) * 0.713f * cs);
        }
        for (int y = 0; y < ch; y++) {
            const uint8_t* s = Y + (size_t)std::min(y * 2, h - 1) * ys;
            for (int x = 0; x < cw; x++) {
                const uint8_t i = s[std::min(x * 2, w - 1)];
                U[(size_t)y * us + x] = lu[i];
                V[(size_t)y * vs + x] = lv[i];
            }
        }
        for (int y = 0; y < h; y++) {
            uint8_t* s = Y + (size_t)y * ys;
            for (int x = 0; x < w; x++) s[x] = ly[s[x]];
        }
    } else if (l.effect == Effect::Gray || l.effect == Effect::Sepia || l.effect == Effect::NightVision) {
        const int u = l.effect == Effect::Gray ? 128 : l.effect == Effect::Sepia ? 108 : 98;
        const int v = l.effect == Effect::Gray ? 128 : l.effect == Effect::Sepia ? 144 : 92;
        for (int y = 0; y < ch; y++) {
            memset(U + (size_t)y * us, u, (size_t)cw);
            memset(V + (size_t)y * vs, v, (size_t)cw);
        }
    } else if (l.saturation || l.warmth || l.effect == Effect::Negative) {
        float s = l.saturation >= 0 ? 1 + l.saturation / 60.0f : 1 + l.saturation / 100.0f;
        const float warm = l.warmth * 0.22f;
        if (l.effect == Effect::Negative) s = -s;
        uint8_t lu[256], lv[256];
        for (int i = 0; i < 256; i++) {
            lu[i] = u8(128 + (i - 128) * s - warm);
            lv[i] = u8(128 + (i - 128) * s + warm * 0.8f);
        }
        for (int y = 0; y < ch; y++) {
            uint8_t *u = U + (size_t)y * us, *v = V + (size_t)y * vs;
            for (int x = 0; x < cw; x++) {
                u[x] = lu[u[x]];
                v[x] = lv[v[x]];
            }
        }
    }
    return out;
}

// ----------------------------------------------------------------- geometry

void look_size(const Look& l, int tw, int th, int& w, int& h) {
    w = l.quarter & 1 ? th : tw;
    h = l.quarter & 1 ? tw : th;
}

PicMap map_picture(const Look& l, int tw, int th, float x, float y, float w, float h, float zoom, float cx, float cy) {
    int iw, ih;
    look_size(l, tw, th, iw, ih);
    const float dw = (float)std::max(iw, 1), dh = (float)std::max(ih, 1);
    // texture -> picture pixels around the middle: mirror, quarter turns, fine rotation
    float ax = l.flip_h ? -(float)tw : (float)tw, ay = 0;  // image of the u axis
    float bx = 0, by = l.flip_v ? -(float)th : (float)th;  // image of the v axis
    for (int i = 0; i < l.quarter; i++) {
        float t = ax;
        ax = -ay;
        ay = t;
        t = bx;
        bx = -by;
        by = t;
    }
    const float r = l.angle * kPi / 180, c = std::cos(r), s = std::sin(r);
    float t = ax * c - ay * s;
    ay = ax * s + ay * c;
    ax = t;
    t = bx * c - by * s;
    by = bx * s + by * c;
    bx = t;
    const float grow = c + std::fabs(s) * std::max(dw / dh, dh / dw);
    const float k = l.crop ? grow : 1 / grow;
    // picture pixels -> window
    const float sx = k * zoom * w / dw, sy = k * zoom * h / dh;
    PicMap p;
    p.x = x;
    p.y = y;
    p.w = w;
    p.h = h;
    p.m[0] = ax * sx;
    p.m[1] = bx * sx;
    p.m[3] = ay * sy;
    p.m[4] = by * sy;
    p.m[2] = x + ((0.5f - cx) * zoom + 0.5f) * w - 0.5f * (p.m[0] + p.m[1]);
    p.m[5] = y + ((0.5f - cy) * zoom + 0.5f) * h - 0.5f * (p.m[3] + p.m[4]);
    const float det = p.m[0] * p.m[4] - p.m[1] * p.m[3];
    if (std::fabs(det) > 1e-9f) {
        p.inv[0] = p.m[4] / det;
        p.inv[1] = -p.m[1] / det;
        p.inv[3] = -p.m[3] / det;
        p.inv[4] = p.m[0] / det;
        p.inv[2] = -(p.inv[0] * p.m[2] + p.inv[1] * p.m[5]);
        p.inv[5] = -(p.inv[3] * p.m[2] + p.inv[4] * p.m[5]);
    }
    return p;
}

static void warp_plane(const uint8_t* src, int ss, int sw, int sh, uint8_t* dst, int ds, int dw, int dh, const PicMap& m, int border) {
    // m maps the unit square; coordinates are pixel centers
    const double du = (double)m.inv[0] / dw * sw, dv = (double)m.inv[3] / dw * sh;
    for (int y = 0; y < dh; y++) {
        const double py = (y + 0.5) / dh, px = 0.5 / dw;
        double u = (m.inv[0] * px + m.inv[1] * py + m.inv[2]) * sw - 0.5, v = (m.inv[3] * px + m.inv[4] * py + m.inv[5]) * sh - 0.5;
        uint8_t* d = dst + (size_t)y * ds;
        for (int x = 0; x < dw; x++, u += du, v += dv) {
            if (u < -0.75 || v < -0.75 || u > sw - 0.25 || v > sh - 0.25) {
                d[x] = (uint8_t)border;
                continue;
            }
            const double cu = std::clamp(u, 0.0, (double)sw - 1), cv = std::clamp(v, 0.0, (double)sh - 1);
            const int x0 = (int)cu, y0 = (int)cv, x1 = std::min(x0 + 1, sw - 1), y1 = std::min(y0 + 1, sh - 1);
            const int fx = (int)((cu - x0) * 256), fy = (int)((cv - y0) * 256);
            const uint8_t *r0 = src + (ptrdiff_t)y0 * ss, *r1 = src + (ptrdiff_t)y1 * ss;
            const int a = r0[x0] * (256 - fx) + r0[x1] * fx, b = r1[x0] * (256 - fx) + r1[x1] * fx;
            d[x] = (uint8_t)((a * (256 - fy) + b * fy + 32768) >> 16);
        }
    }
}

AVFrame* render_geometry(const AVFrame* f, const Look& l) {
    if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return nullptr;
    AVFrame* o = av_frame_alloc();
    if (!o) return nullptr;
    look_size(l, f->width, f->height, o->width, o->height);
    o->format = f->format;
    if (av_frame_get_buffer(o, 0) < 0) {
        av_frame_free(&o);
        return nullptr;
    }
    o->color_range = f->color_range;
    o->colorspace = f->colorspace;
    const bool full = f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG;
    const PicMap m = map_picture(l, f->width, f->height, 0, 0, 1, 1, 1, 0.5f, 0.5f);
    warp_plane(f->data[0], f->linesize[0], f->width, f->height, o->data[0], o->linesize[0], o->width, o->height, m, full ? 0 : 16);
    for (int i = 1; i < 3; i++)
        warp_plane(f->data[i], f->linesize[i], (f->width + 1) / 2, (f->height + 1) / 2, o->data[i], o->linesize[i],
                   (o->width + 1) / 2, (o->height + 1) / 2, m, 128);
    return o;
}

// ------------------------------------------------------------ find the tilt

// Hough transform limited to nearly horizontal and nearly vertical lines. Squaring the votes
// makes one long edge (wall, tile joint, shelf) count more than many short ones (straw, leaves).
bool detect_tilt(const AVFrame* f, const Look& l, float& angle) {
    if (!f || !f->data[0] || f->width < 64 || f->height < 64) return false;
    const int step = std::max(1, f->width / 480), w = f->width / step, h = f->height / step;
    std::vector<float> g((size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int s = 0;
            for (int j = 0; j < step; j++)
                for (int i = 0; i < step; i++) s += f->data[0][(ptrdiff_t)(y * step + j) * f->linesize[0] + x * step + i];
            g[(size_t)y * w + x] = (float)s / (step * step);
        }
    struct Edge {
        float x, y, dir, mag;
        bool vert;
    };
    std::vector<Edge> edges;
    std::vector<float> mags;
    constexpr float kRange = 20, kStep = 0.25f;
    constexpr int N = (int)(2 * kRange / kStep) + 1;
    for (int y = 2; y < h - 2; y++)
        for (int x = 2; x < w - 2; x++) {
            auto p = [&](int dx, int dy) { return g[(size_t)(y + dy) * w + x + dx]; };
            const float gx = p(1, -1) + 2 * p(1, 0) + p(1, 1) - p(-1, -1) - 2 * p(-1, 0) - p(-1, 1);
            const float gy = p(-1, 1) + 2 * p(0, 1) + p(1, 1) - p(-1, -1) - 2 * p(0, -1) - p(1, -1);
            const float mag = std::sqrt(gx * gx + gy * gy);
            if (mag < 24) continue;
            // tilt of the edge against the nearest axis, clockwise positive
            const bool vert = std::fabs(gx) > std::fabs(gy);
            const float dir = (vert ? std::atan(gy / gx) : -std::atan(gx / gy)) * 180 / kPi;
            if (std::fabs(dir) > kRange + 4) continue;
            edges.push_back({x - w * 0.5f, y - h * 0.5f, dir, mag, vert});
            mags.push_back(mag);
        }
    if (edges.size() < 200) return false;
    const size_t keep = std::min<size_t>(edges.size(), (size_t)w * h / 12);
    std::nth_element(mags.begin(), mags.begin() + (ptrdiff_t)(mags.size() - keep), mags.end());
    const float limit = mags[mags.size() - keep];
    const int R = (int)std::ceil(std::sqrt((float)(w * w + h * h)) / 2) + 2;
    std::vector<float> score((size_t)N, 0.0f), acc((size_t)(2 * R + 1) * N * 2, 0.0f);
    std::vector<float> cs((size_t)N), sn((size_t)N);
    for (int i = 0; i < N; i++) {
        cs[i] = std::cos((i * kStep - kRange) * kPi / 180);
        sn[i] = std::sin((i * kStep - kRange) * kPi / 180);
    }
    for (const Edge& e : edges) {
        if (e.mag < limit) continue;
        // only angles close to the edge's own direction get a vote
        const int i0 = std::max(0, (int)((e.dir - 5 + kRange) / kStep)), i1 = std::min(N - 1, (int)((e.dir + 5 + kRange) / kStep));
        for (int i = i0; i <= i1; i++) {
            // distance of the line from the middle: normal of a line tilted by t
            const float rho = e.vert ? e.x * cs[i] + e.y * sn[i] : e.y * cs[i] - e.x * sn[i];
            acc[((size_t)i * 2 + e.vert) * (2 * R + 1) + (size_t)((int)std::lround(rho) + R)] += 1;
        }
    }
    const float min_len = h * 0.12f;
    for (int i = 0; i < N; i++)
        for (int r = 0; r < 2 * (2 * R + 1); r++) {
            const float v = acc[(size_t)i * 2 * (2 * R + 1) + r];
            if (v > min_len) score[i] += v * v;
        }
    std::vector<float> smooth((size_t)N);
    for (int i = 0; i < N; i++) {
        float s = 0, n = 0;
        for (int d = -8; d <= 8; d++) {
            if (i + d < 0 || i + d >= N) continue;
            const float k = std::exp(-0.5f * (d / 3.0f) * (d / 3.0f));
            s += score[i + d] * k;
            n += k;
        }
        smooth[i] = s / n;
    }
    const int best = (int)(std::max_element(smooth.begin(), smooth.end()) - smooth.begin());
    std::vector<float> sorted = smooth;
    std::nth_element(sorted.begin(), sorted.begin() + N / 2, sorted.end());
    if (smooth[best] <= 0 || smooth[best] < sorted[N / 2] * 2.0f || best == 0 || best == N - 1) return false;
    // center of the peak
    float s = 0, n = 0;
    for (int d = -6; d <= 6; d++) {
        if (best + d < 0 || best + d >= N) continue;
        const float k = std::max(0.0f, smooth[best + d] - smooth[best] * 0.5f);
        s += k * (best + d);
        n += k;
    }
    float tilt = (n > 0 ? s / n : best) * kStep - kRange;
    if (l.flip_h != l.flip_v) tilt = -tilt;
    angle = std::round(-tilt * 10) / 10;
    if (angle == 0) angle = 0;  // no minus zero
    return true;
}
