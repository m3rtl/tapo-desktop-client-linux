// Tapo Desktop Client – gallery: photos, recordings and motion clips
#include "app_state.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}
#include "imgui_internal.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace {

enum Kind { kPhoto, kVideo, kMotion };
constexpr int kPeople = 3, kAnimals = 4;  // more filters

struct Item {
    std::string path, prefix, stamp;  // stamp: 2026-01-31_12-00-00
    Kind kind;
    long long size = 0, mtime = 0;
    unsigned tags = 0;  // what was recognised in a clip
};

constexpr int kThumbW = 320, kThumbH = 180;

struct Bitmap {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA
};

// Everything that touches the disk happens on this thread; the window only asks and receives.
struct Loader {
    std::thread th;
    std::mutex mx;
    std::condition_variable cv;
    bool quit = false, want_scan = false;
    std::string dir, cache;
    std::deque<Item> want;       // thumbnails, newest request first
    std::string want_photo;      // photo in full size
    std::set<std::string> queued;
    // results
    bool scanned = false;
    std::vector<Item> items;
    std::vector<std::pair<std::string, Bitmap>> thumbs;
    std::pair<std::string, Bitmap> photo;
};

struct Thumb {
    SDL_Texture* tex = nullptr;
    int w = 0, h = 0;
    bool failed = false;
    int used = 0;  // frame of the last use
};

struct Gallery {
    Loader ld;
    std::vector<Item> items;
    bool loading = false;
    std::map<std::string, Thumb> thumbs;
    std::string cam;  // filter: camera id, "=" + prefix for files of removed cameras, empty = all
    int kind = -1;  // Kind, then kPeople and kAnimals
    std::string open;  // photo shown in full size
    SDL_Texture* photo = nullptr;
    int photo_w = 0, photo_h = 0;
    bool photo_failed = false;
    std::string confirm;  // file that may go to the trash
};
Gallery G;

// -------------------------------------------------------------- worker side

bool to_rgba(const AVFrame* f, int maxw, int maxh, Bitmap& out) {
    if (f->width <= 0 || f->height <= 0) return false;
    const double s = std::min({1.0, (double)maxw / f->width, (double)maxh / f->height});
    out.w = std::max(1, (int)(f->width * s));
    out.h = std::max(1, (int)(f->height * s));
    SwsContext* c = sws_getContext(f->width, f->height, (AVPixelFormat)f->format, out.w, out.h, AV_PIX_FMT_RGBA, SWS_AREA, nullptr, nullptr, nullptr);
    if (!c) return false;
    if (f->color_range == AVCOL_RANGE_JPEG) {
        const int* k = sws_getCoefficients(SWS_CS_DEFAULT);
        sws_setColorspaceDetails(c, k, 1, k, 1, 0, 1 << 16, 1 << 16);
    }
    out.px.resize((size_t)out.w * out.h * 4 + 64);
    uint8_t* dst[4] = {out.px.data(), nullptr, nullptr, nullptr};
    int stride[4] = {out.w * 4, 0, 0, 0};
    sws_scale(c, f->data, f->linesize, 0, f->height, dst, stride);
    sws_freeContext(c);
    return true;
}

AVFrame* decode_one(const AVCodecParameters* par, AVCodecID id, const AVPacket* pkt) {
    const AVCodec* codec = avcodec_find_decoder(id);
    AVCodecContext* d = codec ? avcodec_alloc_context3(codec) : nullptr;
    if (!d) return nullptr;
    if (par) avcodec_parameters_to_context(d, par);
    d->thread_count = 1;
    AVFrame* f = av_frame_alloc();
    bool ok = avcodec_open2(d, codec, nullptr) >= 0 && avcodec_send_packet(d, pkt) >= 0;
    if (ok) {
        avcodec_send_packet(d, nullptr);
        ok = avcodec_receive_frame(d, f) >= 0;
    }
    avcodec_free_context(&d);
    if (!ok) av_frame_free(&f);
    return f;
}

AVFrame* load_jpeg(const std::string& path) {
    FILE* fp = fopen(path.c_str(), "rb");
    if (!fp) return nullptr;
    fseek(fp, 0, SEEK_END);
    const long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    AVFrame* f = nullptr;
    AVPacket* p = av_packet_alloc();
    if (n > 0 && n < (64 << 20) && av_new_packet(p, (int)n) >= 0 && fread(p->data, 1, (size_t)n, fp) == (size_t)n)
        f = decode_one(nullptr, AV_CODEC_ID_MJPEG, p);
    av_packet_free(&p);
    fclose(fp);
    return f;
}

AVFrame* load_video_frame(const std::string& path) {
    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, path.c_str(), nullptr, nullptr) < 0) return nullptr;
    AVFrame* f = nullptr;
    AVPacket* p = av_packet_alloc();
    const int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    for (int i = 0; vi >= 0 && !f && i < 400 && av_read_frame(fmt, p) >= 0; i++) {
        if (p->stream_index == vi && (p->flags & AV_PKT_FLAG_KEY))
            f = decode_one(fmt->streams[vi]->codecpar, fmt->streams[vi]->codecpar->codec_id, p);
        av_packet_unref(p);
    }
    av_packet_free(&p);
    avformat_close_input(&fmt);
    return f;
}

uint64_t fnv(const std::string& s) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ULL;
    return h;
}

Bitmap make_thumb(const Item& it, const std::string& cache) {
    Bitmap b;
    char name[40];
    snprintf(name, sizeof name, "/thumbs/%016llx.jpg",
             (unsigned long long)fnv(it.path + "|" + std::to_string(it.size) + "|" + std::to_string(it.mtime)));
    const std::string cached = cache + name;
    AVFrame* f = load_jpeg(cached);
    if (!f) {
        f = it.kind == kPhoto ? load_jpeg(it.path) : load_video_frame(it.path);
        if (!f) return b;
        // small copy for the next time
        const double s = std::min({1.0, (double)kThumbW / f->width, (double)kThumbH / f->height});
        AVFrame* t = av_frame_alloc();
        t->format = AV_PIX_FMT_YUV420P;
        t->width = std::max(2, (int)(f->width * s) & ~1);
        t->height = std::max(2, (int)(f->height * s) & ~1);
        SwsContext* c = av_frame_get_buffer(t, 0) < 0 ? nullptr
                                                       : sws_getContext(f->width, f->height, (AVPixelFormat)f->format, t->width, t->height,
                                                                        AV_PIX_FMT_YUV420P, SWS_AREA, nullptr, nullptr, nullptr);
        if (c) {
            if (f->color_range == AVCOL_RANGE_JPEG) {
                const int* k = sws_getCoefficients(SWS_CS_DEFAULT);
                sws_setColorspaceDetails(c, k, 1, k, 1, 0, 1 << 16, 1 << 16);
                t->color_range = AVCOL_RANGE_JPEG;
            }
            sws_scale(c, f->data, f->linesize, 0, f->height, t->data, t->linesize);
            sws_freeContext(c);
            std::string err;
            save_jpeg(t, cached, err);
            av_frame_free(&f);
            f = t;
        } else {
            av_frame_free(&t);
        }
    }
    to_rgba(f, kThumbW, kThumbH, b);
    av_frame_free(&f);
    return b;
}

void scan_dir(const std::string& dir, bool motion, std::vector<Item>& out) {
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    const std::map<std::string, unsigned> tags = motion ? read_clip_tags(dir) : std::map<std::string, unsigned>();
    while (struct dirent* e = readdir(d)) {
        Item it;
        std::string ext;
        if (!split_media_name(e->d_name, it.prefix, it.stamp, ext)) continue;
        if (ext == ".mkv") it.kind = motion ? kMotion : kVideo;
        else if (ext == ".jpg" && !motion) it.kind = kPhoto;
        else continue;
        it.path = dir + "/" + e->d_name;
        struct stat st;
        if (stat(it.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        it.size = st.st_size;
        it.mtime = st.st_mtime;
        if (auto t = tags.find(e->d_name); t != tags.end()) it.tags = t->second;
        out.push_back(std::move(it));
    }
    closedir(d);
}

void prune_cache(const std::string& dir) {  // thumbnails unused for 90 days
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    const time_t old = time(nullptr) - 90 * 86400;
    while (struct dirent* e = readdir(d)) {
        const std::string n = e->d_name, p = dir + "/" + n;
        struct stat st;
        if (n.size() == 20 && n.compare(16, 4, ".jpg") == 0 && lstat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_mtime < old &&
            st.st_atime < old)
            unlink(p.c_str());
    }
    closedir(d);
}

void loader_run() {
    Loader& l = G.ld;
    bool pruned = false;
    for (;;) {
        Item it;
        std::string dir, cache, photo;
        bool scan = false;
        {
            std::unique_lock<std::mutex> lk(l.mx);
            l.cv.wait(lk, [&] { return l.quit || l.want_scan || !l.want_photo.empty() || !l.want.empty(); });
            if (l.quit) return;
            dir = l.dir;
            cache = l.cache;
            if (l.want_scan) {
                scan = true;
                l.want_scan = false;
            } else if (!l.want_photo.empty()) {
                photo.swap(l.want_photo);
            } else {
                it = l.want.front();
                l.want.pop_front();
            }
        }
        if (scan) {
            std::vector<Item> r;
            scan_dir(dir, false, r);
            scan_dir(dir + "/" + kMotionDir, true, r);
            std::sort(r.begin(), r.end(), [](const Item& a, const Item& b) { return a.stamp != b.stamp ? a.stamp > b.stamp : a.path < b.path; });
            std::lock_guard<std::mutex> lk(l.mx);
            l.items = std::move(r);
            l.scanned = true;
        } else if (!photo.empty()) {
            Bitmap b;
            if (AVFrame* f = load_jpeg(photo)) {
                to_rgba(f, 4096, 4096, b);
                av_frame_free(&f);
            }
            std::lock_guard<std::mutex> lk(l.mx);
            l.photo = {photo, std::move(b)};
        } else {
            Bitmap b = make_thumb(it, cache);
            std::lock_guard<std::mutex> lk(l.mx);
            l.queued.erase(it.path);
            l.thumbs.push_back({it.path, std::move(b)});
        }
        wake();
        if (scan && !pruned) {
            pruned = true;
            prune_cache(cache + "/thumbs");
        }
    }
}

// -------------------------------------------------------------- window side

SDL_Texture* to_texture(const Bitmap& b) {
    if (b.px.empty()) return nullptr;
    SDL_Texture* t = SDL_CreateTexture(A.ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, b.w, b.h);
    if (t) {
        SDL_UpdateTexture(t, nullptr, b.px.data(), b.w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    }
    return t;
}

void rescan() {
    Loader& l = G.ld;
    {
        std::lock_guard<std::mutex> lk(l.mx);
        l.dir = A.store.set.media_dir;
        l.cache = cache_dir(A.store);
        l.want_scan = true;
        if (!l.th.joinable()) l.th = std::thread(loader_run);
    }
    l.cv.notify_all();
    G.loading = true;
}

void receive() {
    Loader& l = G.ld;
    std::vector<std::pair<std::string, Bitmap>> th;
    std::pair<std::string, Bitmap> ph;
    {
        std::lock_guard<std::mutex> lk(l.mx);
        if (l.scanned) {
            G.items = std::move(l.items);
            l.scanned = false;
            G.loading = false;
        }
        const size_t n = std::min<size_t>(l.thumbs.size(), 24);  // a few per frame keep scrolling smooth
        std::move(l.thumbs.begin(), l.thumbs.begin() + (ptrdiff_t)n, std::back_inserter(th));
        l.thumbs.erase(l.thumbs.begin(), l.thumbs.begin() + (ptrdiff_t)n);
        if (!l.thumbs.empty()) ui::redraw_in(0);
        ph.swap(l.photo);
    }
    for (auto& t : th) {
        Thumb& x = G.thumbs[t.first];
        if (x.tex) SDL_DestroyTexture(x.tex);
        x.tex = to_texture(t.second);
        x.w = t.second.w;
        x.h = t.second.h;
        x.failed = !x.tex;
        x.used = ImGui::GetFrameCount();
    }
    if (!ph.first.empty() && ph.first == G.open) {
        if (G.photo) SDL_DestroyTexture(G.photo);
        G.photo = to_texture(ph.second);
        G.photo_w = ph.second.w;
        G.photo_h = ph.second.h;
        G.photo_failed = !G.photo;
    }
    if (G.thumbs.size() > 500) {  // free what has been out of sight the longest
        std::vector<std::pair<int, std::string>> age;
        for (auto& t : G.thumbs) age.push_back({t.second.used, t.first});
        std::sort(age.begin(), age.end());
        for (size_t i = 0; i < age.size() - 350 && age[i].first < ImGui::GetFrameCount() - 2; i++) {
            if (G.thumbs[age[i].second].tex) SDL_DestroyTexture(G.thumbs[age[i].second].tex);
            G.thumbs.erase(age[i].second);
        }
    }
}

void show_photo(const std::string& path) {
    G.open = path;
    if (G.photo) SDL_DestroyTexture(G.photo);
    G.photo = nullptr;
    G.photo_failed = false;
    if (path.empty()) return;
    {
        std::lock_guard<std::mutex> lk(G.ld.mx);
        G.ld.want_photo = path;
    }
    G.ld.cv.notify_all();
}

// Files carry the camera's name at the time. Former names are kept in the configuration.
std::string camera_of(const std::string& prefix) {
    for (auto& c : A.store.cams)
        if (sanitize_filename(c.name) == prefix) return c.id;
    for (auto& c : A.store.cams)
        for (auto& n : c.file_names)
            if (sanitize_filename(n) == prefix) return c.id;
    return "=" + prefix;
}

std::string camera_label(const std::string& key) {
    if (key.empty()) return tr("All cameras");
    if (key[0] == '=') return key.substr(1);
    const Camera* c = cam_by_id(key);
    return c ? c->name : "?";
}

std::string date_label(const std::string& stamp) {  // 2026-01-31_12-00-00
    if (language() != "de") return stamp.substr(0, 10);
    return stamp.substr(8, 2) + "." + stamp.substr(5, 2) + "." + stamp.substr(0, 4);
}

std::string time_label(const std::string& s) { return s.substr(11, 2) + ":" + s.substr(14, 2) + ":" + s.substr(17, 2); }

std::string size_label(long long n) {
    char b[32];
    if (n >= 1000000000) snprintf(b, sizeof b, "%.1f GB", n / 1e9);
    else if (n >= 1000000) snprintf(b, sizeof b, "%.1f MB", n / 1e6);
    else snprintf(b, sizeof b, "%lld kB", (n + 999) / 1000);
    return b;
}

void open_item(const Item& it) {
    if (it.kind == kPhoto) show_photo(it.path);
    else if (!run_program({"xdg-open", it.path}, false)) notify(tr("No video player found."));
}

void trash(const std::string& path) {
    if (!trash_file(path)) {
        notify(tr("Could not move the file to the trash."));
        return;
    }
    G.items.erase(std::remove_if(G.items.begin(), G.items.end(), [&](const Item& i) { return i.path == path; }), G.items.end());
    show_toast(tr("Moved to the trash"));
}

void item_menu(const Item& it) {
    if (ImGui::Selectable(it.kind == kPhoto ? tr("Show") : tr("Play"))) open_item(it);
    if (ImGui::Selectable(tr("Show in folder"))) A.notifier.show_in_folder(it.path);
    ImGui::Separator();
    if (ImGui::Selectable(tr("Move to trash…"))) G.confirm = it.path;
}

void tile(const Item& it, float w, float h, float label_h) {
    ImGui::PushID(it.path.c_str());
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool click = ImGui::InvisibleButton("##t", ImVec2(w, h + label_h));
    const bool hov = ImGui::IsItemHovered();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(10)));
    if (ImGui::BeginPopupContextItem("##menu")) {
        item_menu(it);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 q(p.x + w, p.y + h);
    dl->AddRectFilled(p, q, rgba(ui::kCard), px(8));
    auto t = G.thumbs.find(it.path);
    if (t == G.thumbs.end()) {
        std::lock_guard<std::mutex> lk(G.ld.mx);
        if (G.ld.queued.insert(it.path).second) {
            G.ld.want.push_front(it);  // what is visible now comes first
            if (G.ld.want.size() > 120) {
                G.ld.queued.erase(G.ld.want.back().path);
                G.ld.want.pop_back();
            }
            G.ld.cv.notify_all();
        }
    } else {
        t->second.used = ImGui::GetFrameCount();
        if (t->second.tex) {
            const float s = std::min(w / t->second.w, h / t->second.h), iw = t->second.w * s, ih = t->second.h * s;
            const ImVec2 a(p.x + (w - iw) * 0.5f, p.y + (h - ih) * 0.5f);
            dl->AddImageRounded((ImTextureID)(intptr_t)t->second.tex, a, ImVec2(a.x + iw, a.y + ih), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE,
                                iw > w - 2 && ih > h - 2 ? px(8) : 0);
        } else {
            ui::draw_icon(dl, it.kind == kPhoto ? ui::Icon::Photo : ui::Icon::Videocam, ImVec2(p.x + w * 0.5f, p.y + h * 0.5f), px(28), rgba(ui::kMuted));
        }
    }
    if (it.kind != kPhoto) {
        const ImVec2 c(p.x + px(18), q.y - px(18));
        dl->AddCircleFilled(c, px(12), rgba(ui::kOverlay), 24);
        const bool person = it.tags & kPersonBit;
        const ui::Icon ic = it.kind != kMotion ? ui::Icon::Play : person ? ui::Icon::Person : it.tags ? ui::Icon::Paw : ui::Icon::Motion;
        ui::draw_icon(dl, ic, c, px(13), rgba(it.kind != kMotion ? ui::kText : person ? ui::kAccentHover : ui::kWarn));
    }
    if (hov) dl->AddRect(p, q, rgba(ui::kAccentHover), px(8), 0, px(2));
    ImFont* f = ui::font_body;
    const float fs = f->FontSize * 0.86f, x1 = p.x + w;
    ImGui::PushClipRect(ImVec2(p.x, q.y), ImVec2(x1, q.y + label_h), true);
    const std::string line = time_label(it.stamp) + "  " + camera_label(camera_of(it.prefix));
    dl->AddText(f, fs, ImVec2(p.x + px(2), q.y + px(4)), rgba(ui::kMuted), line.c_str());
    ImGui::PopClipRect();
    if (hov) ui::tooltip((it.path.substr(it.path.rfind('/') + 1) + "\n" + size_label(it.size) + (it.tags ? "\n" + things_label(it.tags) : "")).c_str());
    ImGui::PopID();
    if (click) open_item(it);
}

// photos before / after the open one, in the order of the filtered list
void step_photo(const std::vector<const Item*>& list, int d) {
    int at = -1;
    std::vector<const Item*> photos;
    for (auto* i : list)
        if (i->kind == kPhoto) {
            if (i->path == G.open) at = (int)photos.size();
            photos.push_back(i);
        }
    if (at >= 0 && at + d >= 0 && at + d < (int)photos.size()) show_photo(photos[(size_t)(at + d)]->path);
}

bool kind_matches(const Item& i) {
    if (G.kind == kPeople) return i.tags & kPersonBit;
    if (G.kind == kAnimals) return i.tags & kAnimalBits;
    return G.kind < 0 || i.kind == G.kind;
}

int g_step = 0;  // requested with the arrow keys

}  // namespace

void open_gallery() {
    if (A.mini) set_mini(false);
    save_look_if_dirty();
    A.show_gallery = true;
    show_photo("");
    G.confirm.clear();
    rescan();
}

bool gallery_key(SDL_Keycode c) {
    if (!A.show_gallery) return false;
    if (c == SDLK_ESCAPE) {
        if (!G.confirm.empty()) G.confirm.clear();
        else if (!G.open.empty()) show_photo("");
        else A.show_gallery = false;
        return true;
    }
    if (c == SDLK_b && G.confirm.empty()) {
        A.show_gallery = false;
        return true;
    }
    if (!G.open.empty() && G.confirm.empty()) {
        if (c == SDLK_LEFT || c == SDLK_RIGHT) g_step = c == SDLK_RIGHT ? 1 : -1;
        if (c == SDLK_DELETE) G.confirm = G.open;
        return true;
    }
    return false;
}

void ui_gallery() {
    receive();
    if (!A.show_gallery) {
        if (!G.thumbs.empty()) {  // give the graphics memory back
            for (auto& t : G.thumbs)
                if (t.second.tex) SDL_DestroyTexture(t.second.tex);
            G.thumbs.clear();
            show_photo("");
        }
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (!begin_dialog("Gallery", "gallery", &A.show_gallery, io.DisplaySize.x / ui::scale, io.DisplaySize.y / ui::scale)) return;

    std::vector<const Item*> list;
    std::vector<std::string> cams;
    long long total = 0;
    for (auto& i : G.items) {
        const std::string key = camera_of(i.prefix);
        if (std::find(cams.begin(), cams.end(), key) == cams.end()) cams.push_back(key);
        if ((!G.cam.empty() && key != G.cam) || !kind_matches(i)) continue;
        list.push_back(&i);
        total += i.size;
    }

    if (!G.confirm.empty()) {
        ImGui::Dummy(ImVec2(0, px(8)));
        ui::heading(tr("Move this file to the trash?"));
        ImGui::TextUnformatted(G.confirm.substr(G.confirm.rfind('/') + 1).c_str());
        ImGui::Dummy(ImVec2(0, px(4)));
        if (ui::danger_button(tr("Move to trash"))) {
            const std::string p = G.confirm;
            G.confirm.clear();
            if (p == G.open) show_photo("");
            trash(p);
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Keep"))) G.confirm.clear();
        ImGui::End();
        return;
    }

    if (!G.open.empty()) {
        if (g_step) step_photo(list, g_step);
        g_step = 0;
        const std::string path = G.open;
        if (ImGui::Button(tr("Back"))) show_photo("");
        ImGui::SameLine();
        if (ImGui::Button("<")) step_photo(list, -1);
        ImGui::SameLine();
        if (ImGui::Button(">")) step_photo(list, 1);
        ImGui::SameLine();
        if (ImGui::Button(tr("Show in folder"))) A.notifier.show_in_folder(path);
        ImGui::SameLine();
        if (ImGui::Button(tr("Move to trash…"))) G.confirm = path;
        if (ImGui::GetContentRegionAvail().x > px(300)) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", path.substr(path.rfind('/') + 1).c_str());
        }
        const ImVec2 a = ImGui::GetCursorScreenPos(), av = ImGui::GetContentRegionAvail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + av.x, a.y + av.y), IM_COL32(0, 0, 0, 255), px(8));
        if (G.photo) {
            const float s = std::min(av.x / G.photo_w, av.y / G.photo_h), w = G.photo_w * s, h = G.photo_h * s;
            const ImVec2 p(a.x + (av.x - w) * 0.5f, a.y + (av.y - h) * 0.5f);
            dl->AddImage((ImTextureID)(intptr_t)G.photo, p, ImVec2(p.x + w, p.y + h));
        } else if (G.photo_failed) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + av.y * 0.45f);
            ui::text_centered(tr("This photo cannot be displayed."), &ui::kMuted);
        }
        ImGui::End();
        return;
    }
    g_step = 0;

    // ---- filter row
    ImGui::SetNextItemWidth(std::min(px(230), ImGui::GetContentRegionAvail().x * 0.35f));
    if (ImGui::BeginCombo("##cam", camera_label(G.cam).c_str())) {
        if (ImGui::Selectable(tr("All cameras"), G.cam.empty())) G.cam.clear();
        for (auto& c : cams)
            if (ImGui::Selectable((camera_label(c) + "##" + c).c_str(), G.cam == c)) G.cam = c;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    {
        int k = G.kind + 1;
        const char* l[] = {tr("All"), tr("Photos"), tr("Recordings"), tr("Motion"), tr("People"), tr("Animals")};
        if (ImGui::GetContentRegionAvail().x >= px(560)) {
            ui::segmented("##kind", &k, l, 6, px(560));
        } else {
            ImGui::SetNextItemWidth(std::min(px(180), ImGui::GetContentRegionAvail().x));
            ImGui::Combo("##kind", &k, l, 6);
        }
        G.kind = k - 1;
    }
    char sum[96];
    snprintf(sum, sizeof sum, tr("%d files, %s"), (int)list.size(), size_label(total).c_str());
    const float sw = ImGui::CalcTextSize(sum).x;
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x > sw) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sw);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", sum);
    } else {
        ImGui::NewLine();
    }

    ImGui::BeginChild("##tiles", ImVec2(0, -footer_height()));
    if (list.empty()) {
        ImGui::Dummy(ImVec2(0, px(60)));
        ui::text_centered(G.loading ? tr("Searching...") : tr("Nothing here yet. Photos (P) and recordings (V) appear in this list."), &ui::kMuted);
    }
    // rows: a date heading or up to n tiles; only visible rows are drawn
    const float gap = px(12), full = ImGui::GetContentRegionAvail().x;
    const int cols = std::max(2, (int)((full + gap) / (px(208) + gap)));
    const float tw = std::floor((full - gap * (cols - 1)) / cols), th = std::floor(tw * 9 / 16), lh = px(26), row_h = th + lh + px(4), head_h = px(34);
    struct Row {
        size_t first;
        int n;  // 0 = heading
        float y;
    };
    std::vector<Row> rows;
    float y = 0;
    for (size_t i = 0; i < list.size();) {
        const std::string day = list[i]->stamp.substr(0, 10);
        rows.push_back({i, 0, y});
        y += head_h;
        while (i < list.size() && list[i]->stamp.compare(0, 10, day) == 0) {
            int n = 0;
            const size_t first = i;
            while (n < cols && i < list.size() && list[i]->stamp.compare(0, 10, day) == 0) n++, i++;
            rows.push_back({first, n, y});
            y += row_h;
        }
    }
    const ImVec2 o = ImGui::GetCursorPos();
    const float top = ImGui::GetScrollY() - row_h, bottom = ImGui::GetScrollY() + ImGui::GetWindowHeight() + px(40);
    auto r = std::lower_bound(rows.begin(), rows.end(), top - o.y, [](const Row& a, float v) { return a.y < v; });
    for (; r != rows.end() && r->y + o.y < bottom; ++r) {
        ImGui::SetCursorPos(ImVec2(o.x, o.y + r->y));
        if (r->n == 0) {
            ImGui::SetCursorPosY(o.y + r->y + px(8));
            ui::heading(date_label(list[r->first]->stamp).c_str());
            continue;
        }
        for (int i = 0; i < r->n; i++) {
            ImGui::SetCursorPos(ImVec2(o.x + i * (tw + gap), o.y + r->y));
            tile(*list[r->first + (size_t)i], tw, th, lh);
        }
    }
    ImGui::SetCursorPos(ImVec2(o.x, o.y + y));
    ImGui::Dummy(ImVec2(1, 1));
    ImGui::EndChild();

    const float bw = footer_begin(2);
    if (ImGui::Button(tr("Open folder"), ImVec2(bw, 0))) {
        mkdirs(A.store.set.media_dir, 0755);
        run_program({"xdg-open", A.store.set.media_dir}, false);
    }
    ImGui::SameLine();
    if (ui::primary_button(tr("Close"), ImVec2(bw, 0))) A.show_gallery = false;
    ImGui::End();
}

void gallery_shutdown() {
    Loader& l = G.ld;
    {
        std::lock_guard<std::mutex> lk(l.mx);
        l.quit = true;
    }
    l.cv.notify_all();
    if (l.th.joinable()) l.th.join();
    for (auto& t : G.thumbs)
        if (t.second.tex) SDL_DestroyTexture(t.second.tex);
    G.thumbs.clear();
    if (G.photo) SDL_DestroyTexture(G.photo);
}
