// Tapo Desktop Client – main window, UI and input handling
#include "app.h"
#include "i18n.h"
#include "onvif.h"
#include "player.h"
#include "ui_kit.h"
#include "updater.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}
#include <SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <climits>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using ui::px;

struct App {
    Store store;
    Player* player = nullptr;
    Ptz ptz;
    bool running = true;

    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* tex = nullptr;
    int tex_w = 0, tex_h = 0;
    bool tex_full = false;
    Uint32 tex_fmt = 0;
    AVFrame* shown = nullptr;  // last displayed frame (for snapshots)
    SwsContext* sws = nullptr;
    AVFrame* conv = nullptr;
    Uint32 ev_wake = 0;

    int cur = -1;
    bool fullscreen = false;
    bool muted = false;

    bool show_cams = false, show_settings = false, show_help = false, show_ptz = true, show_info = false;
    int settings_tab = 0;
    bool edit_open = false, edit_tried = false, edit_show_pw = false;
    int edit_idx = -1;
    Camera edit;
    int confirm_remove = -1;
    Settings set_edit;

    std::thread scan_th;
    std::atomic<bool> scanning{false};
    std::mutex scan_mx;
    std::vector<Discovered> scan_res;
    bool scanned = false;

    std::thread test_th;
    std::atomic<bool> testing{false};
    std::mutex test_mx;
    std::string test_msg;
    bool test_ok = false;

    Uint32 last_mouse = 0;
    float ctl_alpha = 1;  // toolbar / overlay fade
    std::string toast;
    Uint32 toast_start = 0, toast_until = 0;
    Uint32 rec_start = 0;
    float pad_x = 0, pad_y = 0, sent_x = 0, sent_y = 0;

    // digital zoom: 1 = whole picture; (zoom_cx, zoom_cy) = middle of the visible part, 0..1
    float zoom = 1, zoom_cx = 0.5f, zoom_cy = 0.5f;
    bool panning = false;      // left mouse button dragging the zoomed picture
    float pan_x = 0, pan_y = 0;  // last mouse position while panning
    bool loupe = false;        // magnifier switched on (L / toolbar)
    bool loupe_hold = false;   // right mouse button held: magnifier while held
    float loupe_zoom = 3;      // magnification of the lens relative to the picture on screen

    char** argv = nullptr;
    std::string banner_dismissed;  // update version whose banner was closed
    std::chrono::steady_clock::time_point t0;
    bool first_picture = false;
    std::string last_status;
};
static App A;
static Updater g_upd;

static int ms_since_start() {
    return (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - A.t0).count();
}

static void wake() {
    SDL_Event e{};
    e.type = A.ev_wake;
    SDL_PushEvent(&e);
}

static void show_toast(const std::string& m) {
    A.toast = m;
    A.toast_start = SDL_GetTicks();
    A.toast_until = A.toast_start + 4500;
}

static void notify(const std::string& m) {
    logf("%s", m.c_str());
    show_toast(m);
}

static const Camera* cur_cam() { return (A.cur >= 0 && A.cur < (int)A.store.cams.size()) ? &A.store.cams[A.cur] : nullptr; }

// ------------------------------------------------------------------ actions

static void set_window_title(const std::string& title);

static void reset_zoom() {
    A.zoom = 1;
    A.zoom_cx = A.zoom_cy = 0.5f;
    A.panning = false;
}

static void stop_ptz_motion() {
    if (A.sent_x != 0 || A.sent_y != 0) A.ptz.move(0, 0);
    A.sent_x = A.sent_y = 0;
}

static void open_camera(int idx) {
    if (idx < 0 || idx >= (int)A.store.cams.size()) return;
    A.player->set_recording(false, "", "");
    stop_ptz_motion();
    A.cur = idx;
    reset_zoom();
    if (A.store.set.last_camera != idx) {
        A.store.set.last_camera = idx;
        A.store.save();
    }
    const Camera& c = A.store.cams[idx];
    if (A.shown) av_frame_free(&A.shown);
    if (A.tex) {
        SDL_DestroyTexture(A.tex);
        A.tex = nullptr;
        A.tex_w = A.tex_h = 0;
    }
    A.player->open(c, A.store.set, A.store.set.start_sd);
    A.player->set_muted(A.muted);
    A.ptz.open(c);
    // at startup the stream is opened before the window exists
    if (A.win) set_window_title(c.name + " – " APP_NAME);
}

static void close_camera() {
    stop_ptz_motion();
    A.player->set_recording(false, "", "");
    A.player->close();
    A.ptz.close();
    A.cur = -1;
    reset_zoom();
    if (A.shown) av_frame_free(&A.shown);
    if (A.tex) {
        SDL_DestroyTexture(A.tex);
        A.tex = nullptr;
        A.tex_w = A.tex_h = 0;
    }
    set_window_title(APP_NAME);
}

static void remove_camera(int i) {
    if (i < 0 || i >= (int)A.store.cams.size()) return;
    bool was_cur = i == A.cur;
    if (was_cur) close_camera();
    A.store.cams.erase(A.store.cams.begin() + i);
    if (!was_cur && A.cur > i) A.cur--;
    A.store.set.last_camera = std::max(A.cur, 0);
    A.confirm_remove = -1;
    A.store.save();
    if (was_cur && !A.store.cams.empty()) open_camera(0);
}

static void toggle_fullscreen() {
    A.fullscreen = !A.fullscreen;
    SDL_SetWindowFullscreen(A.win, A.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

static void toggle_mute() {
    A.muted = !A.muted;
    A.player->set_muted(A.muted);
    notify(A.muted ? tr("Sound off") : tr("Sound on"));
}

static void snapshot() {
    const Camera* c = cur_cam();
    if (!c || !A.shown) {
        notify(tr("No picture yet"));
        return;
    }
    std::string path = A.store.set.media_dir + "/" + sanitize_filename(c->name) + "_" + timestamp_now() + ".jpg";
    std::string err;
    if (save_jpeg(A.shown, path, err)) notify(tr("Snapshot saved: ") + path);
    else notify(tr("Snapshot failed: ") + err);
}

static void toggle_record() {
    const Camera* c = cur_cam();
    if (!c) return;
    bool on = !A.player->recording_wanted();
    A.player->set_recording(on, A.store.set.media_dir, sanitize_filename(c->name));
    A.rec_start = SDL_GetTicks();
    notify(on ? tr("Recording to ") + A.store.set.media_dir : trs("Recording stopped"));
}

static void start_scan() {
    if (A.scanning) return;
    if (A.scan_th.joinable()) A.scan_th.join();
    A.scanning = true;
    A.scan_th = std::thread([] {
        auto r = onvif_discover(2500);
        {
            std::lock_guard<std::mutex> lk(A.scan_mx);
            A.scan_res = r;
            A.scanned = true;
        }
        A.scanning = false;
        wake();
    });
}

static void start_test() {
    if (A.testing) return;
    if (A.test_th.joinable()) A.test_th.join();
    A.testing = true;
    Camera c = A.edit;
    A.test_th = std::thread([c] {
        std::string m;
        bool ok = onvif_check_login(c, m);
        {
            std::lock_guard<std::mutex> lk(A.test_mx);
            A.test_msg = m;
            A.test_ok = ok;
        }
        A.testing = false;
        wake();
    });
}

static void open_settings(int tab) {
    if (!A.show_settings) A.set_edit = A.store.set;
    A.settings_tab = tab;
    A.show_settings = true;
}

// Opens a web page in the user's browser without going through a shell.
static void open_url(const std::string& url) {
    if (url.compare(0, 8, "https://") != 0) return;
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() == 0) {  // double fork: no zombie, independent of our lifetime
            setsid();
            execlp("xdg-open", "xdg-open", url.c_str(), (char*)nullptr);
        }
        _exit(0);
    }
    if (pid > 0) waitpid(pid, nullptr, 0);
}

// Starts the freshly installed version. Recording and configuration are finished first.
static void restart_for_update() {
    int cur = A.cur;
    stop_ptz_motion();
    A.player->set_recording(false, "", "");
    A.player->close();
    A.ptz.close();
    A.store.save();
    if (g_upd.restart(A.argv)) return;
    std::string e = g_upd.error();
    notify(e.empty() ? trs("Restart failed – please start the program again yourself.")
                     : tr("Restart failed: ") + e);
    if (cur >= 0) open_camera(cur);
}

static void begin_edit(int idx, const Discovered* d = nullptr) {
    A.edit_idx = idx;
    A.edit = idx >= 0 ? A.store.cams[idx] : Camera();
    if (idx < 0) {
        // most people use the same camera account on all cameras
        if (const Camera* last = cur_cam() ? cur_cam() : (A.store.cams.empty() ? nullptr : &A.store.cams[0])) {
            A.edit.user = last->user;
            A.edit.password = last->password;
        }
        if (d) {
            A.edit.host = d->host;
            A.edit.onvif_port = d->onvif_port;
            A.edit.name = d->model.empty() ? tr("Camera ") + d->host : "Tapo " + d->model;
        }
    }
    {
        std::lock_guard<std::mutex> lk(A.test_mx);
        A.test_msg.clear();
    }
    A.edit_tried = A.edit_show_pw = false;
    A.edit_open = true;
}

static std::string trim_ws(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// Returns a translated hint if the address cannot work, nullptr if it looks fine.
static const char* host_problem(const std::string& raw) {
    std::string h = trim_ws(raw);
    if (h.empty()) return tr("Enter the IP address or host name of the camera.");
    bool numeric = true;
    int colons = 0;
    for (unsigned char ch : h) {
        if (!(isalnum(ch) || ch == '.' || ch == '-' || ch == '_' || ch == ':' || ch == '[' || ch == ']'))
            return tr("Only the address, please – no spaces, no rtsp:// and no path.");
        if (ch == ':') colons++;
        if (!(isdigit(ch) || ch == '.')) numeric = false;
    }
    if (colons == 1) return tr("Only the address, please – the port is set under \"Advanced\".");
    if (numeric) {
        int parts = 0, val = -1;
        bool ok = true;
        for (size_t i = 0; i <= h.size() && ok; i++) {
            if (i == h.size() || h[i] == '.') {
                ok = val >= 0 && val <= 255;
                parts++;
                val = -1;
            } else {
                val = (val < 0 ? 0 : val) * 10 + (h[i] - '0');
                if (val > 255) ok = false;
            }
        }
        if (!ok || parts != 4) return tr("That is not a valid IP address (example: 192.0.2.10).");
    }
    return nullptr;
}

static bool port_ok(int p) { return p >= 1 && p <= 65535; }

static bool edit_valid() { return !host_problem(A.edit.host) && port_ok(A.edit.rtsp_port) && port_ok(A.edit.onvif_port); }

static void save_edit() {
    A.edit_tried = true;
    if (!edit_valid()) return;
    Camera c = A.edit;
    c.host = trim_ws(c.host);
    c.name = trim_ws(c.name);
    c.user = trim_ws(c.user);
    if (c.name.empty()) c.name = c.host;
    if (c.stream_hd.empty()) c.stream_hd = "stream1";
    if (c.stream_sd.empty()) c.stream_sd = "stream2";
    bool ok;
    if (A.edit_idx >= 0 && A.edit_idx < (int)A.store.cams.size()) {
        A.store.cams[A.edit_idx] = c;
        ok = A.store.save();
        if (A.edit_idx == A.cur) open_camera(A.cur);
    } else {
        A.store.cams.push_back(c);
        ok = A.store.save();
        open_camera((int)A.store.cams.size() - 1);
        A.show_cams = false;  // straight to the picture of the new camera
    }
    A.edit_open = false;
    if (!ok) notify(tr("Could not save ") + A.store.path);
}

// ------------------------------------------------------------------- video

static void upload(AVFrame* f) {
    bool full = f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG;
    // NV12 (hardware decoders) goes to the GPU as it is, everything else as planar YUV
    Uint32 fmt = f->format == AV_PIX_FMT_NV12 ? SDL_PIXELFORMAT_NV12 : SDL_PIXELFORMAT_IYUV;
    if (!A.tex || A.tex_w != f->width || A.tex_h != f->height || A.tex_full != full || A.tex_fmt != fmt) {
        if (A.tex) SDL_DestroyTexture(A.tex);
        SDL_SetYUVConversionMode(full ? SDL_YUV_CONVERSION_JPEG : SDL_YUV_CONVERSION_AUTOMATIC);
        A.tex = SDL_CreateTexture(A.ren, fmt, SDL_TEXTUREACCESS_STREAMING, f->width, f->height);
        A.tex_w = f->width;
        A.tex_h = f->height;
        A.tex_full = full;
        A.tex_fmt = fmt;
        if (!A.tex) {
            logf("texture: %s", SDL_GetError());
            A.tex_w = A.tex_h = 0;
            return;
        }
    }
    if (fmt == SDL_PIXELFORMAT_NV12) {
        SDL_UpdateNVTexture(A.tex, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1]);
        return;
    }
    if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) {
        SDL_UpdateYUVTexture(A.tex, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1], f->data[2],
                             f->linesize[2]);
        return;
    }
    A.sws = sws_getCachedContext(A.sws, f->width, f->height, (AVPixelFormat)f->format, f->width, f->height,
                                 AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!A.sws) return;
    if (!A.conv || A.conv->width != f->width || A.conv->height != f->height) {
        av_frame_free(&A.conv);
        A.conv = av_frame_alloc();
        A.conv->format = AV_PIX_FMT_YUV420P;
        A.conv->width = f->width;
        A.conv->height = f->height;
        if (av_frame_get_buffer(A.conv, 0) < 0) {
            av_frame_free(&A.conv);
            return;
        }
    }
    sws_scale(A.sws, f->data, f->linesize, 0, f->height, A.conv->data, A.conv->linesize);
    SDL_UpdateYUVTexture(A.tex, nullptr, A.conv->data[0], A.conv->linesize[0], A.conv->data[1], A.conv->linesize[1],
                         A.conv->data[2], A.conv->linesize[2]);
}

// Where the picture sits in the window (window coordinates, the same as ImGui's and the mouse's).
static SDL_FRect video_rect() {
    int ww, wh;
    SDL_GetWindowSize(A.win, &ww, &wh);
    if (!A.tex_w || !A.tex_h) return {0, 0, (float)ww, (float)wh};
    double s = std::min((double)ww / A.tex_w, (double)wh / A.tex_h);
    float w = std::round(A.tex_w * s), h = std::round(A.tex_h * s);
    return {std::round((ww - w) * 0.5f), std::round((wh - h) * 0.5f), w, h};
}

// ------------------------------------------------------------- digital zoom

constexpr float kZoomMax = 8, kLoupeMin = 1.5f, kLoupeMax = 8;

static bool zoomed() { return A.zoom > 1.001f; }

// keeps the visible part inside the picture
static void clamp_zoom() {
    A.zoom = std::clamp(A.zoom, 1.0f, kZoomMax);
    const float half = 0.5f / A.zoom;
    A.zoom_cx = std::clamp(A.zoom_cx, half, 1 - half);
    A.zoom_cy = std::clamp(A.zoom_cy, half, 1 - half);
}

// visible part of the picture in texture coordinates (0..1)
static void zoom_view(float& u0, float& v0, float& u1, float& v1) {
    const float half = 0.5f / A.zoom;
    u0 = A.zoom_cx - half;
    v0 = A.zoom_cy - half;
    u1 = A.zoom_cx + half;
    v1 = A.zoom_cy + half;
}

// texture coordinates under a window position; false if it is not on the picture
static bool picture_at(float x, float y, float& u, float& v) {
    if (!A.tex) return false;
    const SDL_FRect r = video_rect();
    if (r.w < 1 || r.h < 1 || x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return false;
    float u0, v0, u1, v1;
    zoom_view(u0, v0, u1, v1);
    u = u0 + (x - r.x) / r.w * (u1 - u0);
    v = v0 + (y - r.y) / r.h * (v1 - v0);
    return true;
}

// Zooms so that the point under (x, y) stays where it is; outside the picture around the middle.
static void zoom_to(float z, float x, float y) {
    if (!A.tex) return;
    z = std::clamp(z, 1.0f, kZoomMax);
    if (z < 1.02f) z = 1;  // snap back to the whole picture
    const SDL_FRect r = video_rect();
    float u, v;
    if (!picture_at(x, y, u, v)) {
        x = r.x + r.w * 0.5f;
        y = r.y + r.h * 0.5f;
        u = A.zoom_cx;
        v = A.zoom_cy;
    }
    A.zoom = z;
    A.zoom_cx = u - ((x - r.x) / r.w - 0.5f) / z;
    A.zoom_cy = v - ((y - r.y) / r.h - 0.5f) / z;
    clamp_zoom();
}

// moves the zoomed picture by a mouse movement in window pixels
static void pan_by(float dx, float dy) {
    const SDL_FRect r = video_rect();
    if (r.w < 1 || r.h < 1) return;
    A.zoom_cx -= dx / r.w / A.zoom;
    A.zoom_cy -= dy / r.h / A.zoom;
    clamp_zoom();
}

// Draws the visible part of the picture. Geometry instead of SDL_RenderCopy: its texture
// coordinates are not rounded to whole pixels, so panning a strongly zoomed picture stays smooth.
// The renderer's scale maps window coordinates to pixels.
static void draw_video() {
    const SDL_FRect r = video_rect();
    if (!zoomed()) {
        SDL_RenderCopyF(A.ren, A.tex, nullptr, &r);
        return;
    }
    float u0, v0, u1, v1;
    zoom_view(u0, v0, u1, v1);
    u0 = std::max(u0, 0.0f), v0 = std::max(v0, 0.0f), u1 = std::min(u1, 1.0f), v1 = std::min(v1, 1.0f);
    const float x0 = r.x, y0 = r.y, x1 = r.x + r.w, y1 = r.y + r.h;
    const SDL_Color w = {255, 255, 255, 255};
    const SDL_Vertex vx[4] = {{{x0, y0}, w, {u0, v0}}, {{x1, y0}, w, {u1, v0}}, {{x1, y1}, w, {u1, v1}}, {{x0, y1}, w, {u0, v1}}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    if (SDL_RenderGeometry(A.ren, A.tex, vx, 4, idx, 6) != 0) {
        // renderer without geometry support: whole-pixel source rectangle
        const SDL_Rect src = {(int)(u0 * A.tex_w), (int)(v0 * A.tex_h), std::max(1, (int)((u1 - u0) * A.tex_w)),
                              std::max(1, (int)((v1 - v0) * A.tex_h))};
        const SDL_FRect d = {x0, y0, x1 - x0, y1 - y0};
        SDL_RenderCopyF(A.ren, A.tex, &src, &d);
    }
}

// --------------------------------------------------------------------- UI

static const ImGuiWindowFlags kOverlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                              ImGuiWindowFlags_NoNav;

static bool any_dialog() { return A.show_cams || A.show_settings || A.show_help || A.edit_open; }

static ImU32 rgba(const ImVec4& c, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a)); }

static float toolbar_top() { return ImGui::GetIO().DisplaySize.y - px(14) - px(54); }

static std::string fmt_duration(Uint32 ms) {
    unsigned s = ms / 1000;
    char b[32];
    if (s >= 3600) snprintf(b, sizeof b, "%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, sizeof b, "%02u:%02u", s / 60, s % 60);
    return b;
}

// The player reports problems as text only; these fragments mark a failed attempt.
static bool status_is_error(const std::string& st) {
    return st.find("): ") != std::string::npos || st.find(tr(" – retrying in ")) != std::string::npos ||
           st.find(tr(" – switching to ")) != std::string::npos;
}

static void toolbar_separator() {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(px(9), px(38)));
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + px(4), p.y + px(9)), ImVec2(p.x + px(4), p.y + px(29)),
                                        ImGui::GetColorU32(ImVec4(1, 1, 1, 0.14f)));
    ImGui::SameLine();
}

static void ui_toolbar(float alpha) {
    if (alpha <= 0.01f) return;
    ImGuiIO& io = ImGui::GetIO();
    const Camera* c = cur_cam();
    const bool compact = io.DisplaySize.x < px(590);

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - px(14)), ImGuiCond_Always, ImVec2(0.5f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(10), px(8)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(27));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(4), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(px(40), px(40)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
    ImGui::Begin("##toolbar", nullptr, kOverlayFlags | ImGuiWindowFlags_AlwaysAutoResize);

    // camera switcher
    const float fixed = px(42) * (compact ? 7 : 9) + px(50) + px(13) * 2 + px(20) + px(24);
    const float chip_w = std::clamp(io.DisplaySize.x - fixed, px(62), px(220));
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool open_menu = ImGui::InvisibleButton("##cam", ImVec2(chip_w, px(38)));
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        bool hov = ImGui::IsItemHovered();
        dl->AddRectFilled(p, ImVec2(p.x + chip_w, p.y + px(38)), ImGui::GetColorU32(ImVec4(1, 1, 1, hov ? 0.14f : 0.08f)), px(19));
        ui::draw_icon(dl, ui::Icon::Videocam, ImVec2(p.x + px(21), p.y + px(19)), px(18), ImGui::GetColorU32(ui::kAccentHover));
        ui::draw_icon(dl, ui::Icon::ChevronDown, ImVec2(p.x + chip_w - px(17), p.y + px(19)), px(16), ImGui::GetColorU32(ui::kMuted));
        if (chip_w > px(110)) {
            const char* name = c ? c->name.c_str() : tr("No camera");
            float y = p.y + (px(38) - ImGui::GetFontSize()) * 0.5f;
            ImGui::RenderTextEllipsis(dl, ImVec2(p.x + px(38), y), ImVec2(p.x + chip_w - px(28), y + ImGui::GetFontSize()),
                                      p.x + chip_w - px(28), p.x + chip_w - px(28), name, nullptr, nullptr);
        }
    }
    ui::tooltip(tr("Switch camera (PgUp/PgDn)"));
    if (open_menu) ImGui::OpenPopup("##cammenu");
    ImGui::PopStyleVar(4);  // the menu uses the normal style
    ImGui::SetNextWindowPos(ImVec2(p.x - px(10), p.y - px(16)), ImGuiCond_Always, ImVec2(0, 1));
    ImGui::SetNextWindowSizeConstraints(ImVec2(px(230), 0), ImVec2(px(420), io.DisplaySize.y * 0.7f));
    if (ImGui::BeginPopup("##cammenu")) {
        for (int i = 0; i < (int)A.store.cams.size(); i++) {
            ImGui::PushID(i);
            if (ImGui::Selectable(A.store.cams[i].name.c_str(), i == A.cur) && i != A.cur) open_camera(i);
            ImGui::PopID();
        }
        if (!A.store.cams.empty()) ImGui::Separator();
        if (ImGui::Selectable(tr("Manage cameras..."))) A.show_cams = true;
        ImGui::EndPopup();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(4), 0));

    ImGui::SameLine();
    toolbar_separator();
    ImGui::BeginDisabled(!c);
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.14f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.20f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(10));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
        ImGui::PushFont(ui::font_bold);
        if (ImGui::Button(A.player->quality_sd() ? "SD###q" : "HD###q", ImVec2(px(46), px(38))))
            A.player->set_quality(!A.player->quality_sd());
        ImGui::PopFont();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        ui::tooltip(tr("Picture quality: HD = sharp, SD = saves bandwidth (H)"));
    }
    ImGui::SameLine();
    if (ui::icon_button("##mute", A.muted ? ui::Icon::SpeakerOff : ui::Icon::Speaker,
                        A.muted ? tr("Sound is off – click to turn on (M)") : tr("Sound is on – click to mute (M)"), false,
                        A.muted ? &ui::kMuted : nullptr))
        toggle_mute();
    ImGui::SameLine();
    if (ui::icon_button("##snap", ui::Icon::Photo, tr("Save a photo of the current picture (P)"))) snapshot();
    ImGui::SameLine();
    bool rec = c && A.player->recording_wanted();
    if (ui::icon_button("##rec", rec ? ui::Icon::Stop : ui::Icon::Record,
                        rec ? tr("Stop recording (V)") : tr("Record video to a local MKV file (V)"), false, &ui::kErr))
        toggle_record();
    ImGui::SameLine();
    if (ui::icon_button("##ptz", ui::Icon::Move, tr("Show pan/tilt control – or use the arrow keys / WASD (Shift = fast)"),
                        A.show_ptz))
        A.show_ptz = !A.show_ptz;
    ImGui::SameLine();
    if (ui::icon_button("##loupe", ui::Icon::Magnifier,
                        tr("Magnifier: enlarges the picture around the mouse pointer (L, or hold the right mouse button; "
                           "mouse wheel = magnification)"),
                        A.loupe))
        A.loupe = !A.loupe;
    if (!compact) {
        ImGui::SameLine();
        if (ui::icon_button("##info", ui::Icon::Info, tr("Stream details (I)"), A.show_info)) A.show_info = !A.show_info;
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    toolbar_separator();
    if (ui::icon_button("##settings", ui::Icon::Gear, tr("Settings (F2)"))) open_settings(0);
    ImGui::SameLine();
    if (ui::icon_button("##fs", A.fullscreen ? ui::Icon::Windowed : ui::Icon::Fullscreen,
                        A.fullscreen ? tr("Leave fullscreen (F / F11 / double-click)") : tr("Fullscreen (F / F11 / double-click)")))
        toggle_fullscreen();
    if (!compact) {
        ImGui::SameLine();
        if (ui::icon_button("##help", ui::Icon::Help, tr("Keyboard shortcuts (F1)"))) A.show_help = true;
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

// Live badge, recording time and stream details in the top left corner, drawn straight onto the video.
static void ui_status_chips(float alpha) {
    const Camera* c = cur_cam();
    if (!c) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* fb = ui::font_bold;
    ImFont* fr = ui::font_body;
    const float fs = fb->FontSize, h = px(32), pad = px(12);
    float x = px(14), y = px(14);
    auto text_w = [&](ImFont* f, const char* s) { return f->CalcTextSizeA(fs, FLT_MAX, 0, s).x; };
    const bool live = A.player->live();

    if (live && alpha > 0.01f) {
        const char* q = A.player->quality_sd() ? "SD" : "HD";
        float max_name = std::max(0.0f, ImGui::GetIO().DisplaySize.x - px(260));
        float wn = std::min(text_w(fr, c->name.c_str()), max_name);
        float w = pad + px(16) + text_w(fb, "LIVE") + px(10) + text_w(fb, q) + px(14) + (wn > 0 ? px(10) + wn : 0) + pad;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), rgba(ui::kOverlay, alpha), h * 0.5f);
        float cx = x + pad, ty = y + (h - fs) * 0.5f;
        dl->AddCircleFilled(ImVec2(cx + px(4), y + h * 0.5f), px(4.5f), rgba(ui::kOk, alpha), 16);
        cx += px(16);
        dl->AddText(fb, fs, ImVec2(cx, ty), rgba(ui::kText, alpha), "LIVE");
        cx += text_w(fb, "LIVE") + px(10);
        float bw = text_w(fb, q) + px(14);
        dl->AddRectFilled(ImVec2(cx, y + px(6)), ImVec2(cx + bw, y + h - px(6)), rgba(ui::kAccent, alpha * 0.9f), px(6));
        dl->AddText(fb, fs * 0.82f, ImVec2(cx + (bw - text_w(fb, q) * 0.82f) * 0.5f, y + (h - fs * 0.82f) * 0.5f), rgba(ui::kOnAccent, alpha), q);
        cx += bw + px(10);
        if (wn > 0) {
            dl->PushClipRect(ImVec2(cx, y), ImVec2(cx + wn, y + h), true);
            dl->AddText(fr, fs, ImVec2(cx, ty), rgba(ui::kText, alpha), c->name.c_str());
            dl->PopClipRect();
        }
        x += w + px(8);
    }

    // the recording indicator stays visible even when the controls are hidden
    if (A.player->recording_wanted()) {
        Uint32 el = SDL_GetTicks() - A.rec_start;
        std::string t = "REC " + fmt_duration(el);
        float w = pad + px(16) + text_w(fb, "REC 00:00") + (el >= 3600000 ? text_w(fb, "0:") : 0) + pad;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), rgba(ui::kOverlay), h * 0.5f);
        if ((el / 500) % 2 == 0) dl->AddCircleFilled(ImVec2(x + pad + px(4), y + h * 0.5f), px(5), IM_COL32(240, 60, 60, 255), 16);
        dl->AddText(fb, fs, ImVec2(x + pad + px(16), y + (h - fs) * 0.5f), rgba(ui::kText), t.c_str());
        ui::redraw_in(500 - el % 500 + 1);
        x += w + px(8);
    }

    // zoom level; a click shows the whole picture again
    if (zoomed() && live && alpha > 0.01f) {
        char t[16];
        snprintf(t, sizeof t, "%.1f×", A.zoom);
        const float w = pad + px(16) + px(8) + text_w(fb, t) + px(10) + px(14) + px(10);
        ImGui::SetNextWindowPos(ImVec2(x, y));
        ImGui::SetNextWindowSize(ImVec2(w, h));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, h * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(px(10), px(10)));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
        ImGui::Begin("##zoomchip", nullptr, kOverlayFlags);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool reset = ImGui::InvisibleButton("##zoomreset", ImVec2(w, h));
        ImDrawList* wl = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            wl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ImGui::GetColorU32(ImVec4(1, 1, 1, ImGui::IsItemActive() ? 0.16f : 0.10f)), h * 0.5f);
        ui::tooltip(tr("Show the whole picture (0)"));
        ui::draw_icon(wl, ui::Icon::Magnifier, ImVec2(p.x + pad + px(8), p.y + h * 0.5f), px(17), ImGui::GetColorU32(ui::kAccentHover));
        wl->AddText(fb, fs, ImVec2(p.x + pad + px(24), p.y + (h - fs) * 0.5f), ImGui::GetColorU32(ui::kText), t);
        ui::draw_icon(wl, ui::Icon::Close, ImVec2(p.x + w - px(10) - px(7), p.y + h * 0.5f), px(13), ImGui::GetColorU32(ui::kMuted));
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(4);
        if (reset) reset_zoom();
    }

    if (A.show_info) {
        StreamStats s = A.player->stats();
        char v[5][64];
        if (live && s.width > 0) snprintf(v[0], sizeof v[0], "%d × %d", s.width, s.height);
        else snprintf(v[0], sizeof v[0], "–");
        if (live && s.fps > 0) snprintf(v[1], sizeof v[1], "%.1f fps", s.fps);
        else snprintf(v[1], sizeof v[1], "–");
        if (live && s.kbps >= 1000) snprintf(v[2], sizeof v[2], "%.1f Mbit/s", s.kbps / 1000);
        else if (live && s.kbps > 0) snprintf(v[2], sizeof v[2], "%.0f kbit/s", s.kbps);
        else snprintf(v[2], sizeof v[2], "–");
        snprintf(v[3], sizeof v[3], "%s", live && !s.codec.empty() ? s.codec.c_str() : "–");
        if (live && s.connect_ms > 0) snprintf(v[4], sizeof v[4], "%.1f s", s.connect_ms / 1000.0);
        else snprintf(v[4], sizeof v[4], "–");
        const char* labels[5] = {tr("Resolution"), tr("Frame rate"), tr("Bit rate"), tr("Codec"), tr("Connected in")};
        float wl = 0, wv = 0;
        for (int i = 0; i < 5; i++) {
            wl = std::max(wl, text_w(fr, labels[i]));
            wv = std::max(wv, text_w(fb, v[i]));
        }
        const float line = fs + px(6), bx = px(14), by = px(14) + h + px(8);
        const float bw = pad * 2 + wl + px(22) + std::max(wv, px(70)), bh = pad * 2 + line * 5 - px(6);
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), rgba(ui::kOverlay), px(12));
        for (int i = 0; i < 5; i++) {
            float ly = by + pad + line * i;
            dl->AddText(fr, fs, ImVec2(bx + pad, ly), rgba(ui::kMuted), labels[i]);
            dl->AddText(fb, fs, ImVec2(bx + pad + wl + px(22), ly), rgba(ui::kText), v[i]);
        }
        ui::redraw_in(1000);
    }
}

static bool loupe_on() { return (A.loupe || A.loupe_hold) && cur_cam() && A.tex && !any_dialog(); }

// The magnifier follows the mouse over the picture; the mouse cursor shows what a drag does.
static void ui_view_mouse() {
    ImGuiIO& io = ImGui::GetIO();
    if (!cur_cam() || !A.tex || any_dialog() || io.WantCaptureMouse) return;
    if (A.panning) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        return;
    }
    const ImVec2 m = io.MousePos;
    float u, v;
    if (!ImGui::IsMousePosValid(&m) || !picture_at(m.x, m.y, u, v)) return;
    if (!loupe_on()) {
        if (zoomed()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return;
    }
    const SDL_FRect r = video_rect();
    const float R = std::clamp(std::min(r.w, r.h) * 0.22f, px(60), px(160));
    // texture units per window pixel inside the lens
    const float su = 1.0f / (r.w * A.zoom * A.loupe_zoom), sv = 1.0f / (r.h * A.zoom * A.loupe_zoom);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddCircleFilled(m, R, IM_COL32(0, 0, 0, 255), 0);
    // The lens as a fan of triangles, cut to the picture's edge: SDL rejects every texture
    // coordinate outside 0..1 – and with it the whole background layer.
    const ImVec2 lo(m.x - u / su, m.y - v / sv), hi(m.x + (1 - u) / su, m.y + (1 - v) / sv);
    const int N = 72;
    dl->PushTextureID((ImTextureID)(intptr_t)A.tex);
    dl->PrimReserve(N * 3, N + 1);
    const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
    auto vtx = [&](ImVec2 q) {
        q.x = std::clamp(q.x, lo.x, hi.x);
        q.y = std::clamp(q.y, lo.y, hi.y);
        const ImVec2 t(std::clamp(u + (q.x - m.x) * su, 0.0f, 1.0f), std::clamp(v + (q.y - m.y) * sv, 0.0f, 1.0f));
        dl->PrimWriteVtx(q, t, IM_COL32_WHITE);
    };
    vtx(m);
    for (int i = 0; i < N; i++) {
        const float ang = i * 6.2831853f / N;
        vtx(ImVec2(m.x + std::cos(ang) * R, m.y + std::sin(ang) * R));
    }
    for (int i = 0; i < N; i++) {
        dl->PrimWriteIdx(base);
        dl->PrimWriteIdx((ImDrawIdx)(base + 1 + i));
        dl->PrimWriteIdx((ImDrawIdx)(base + 1 + (i + 1) % N));
    }
    dl->PopTextureID();
    dl->AddCircle(m, R + px(1.5f), IM_COL32(0, 0, 0, 120), 0, px(3));
    dl->AddCircle(m, R, IM_COL32(255, 255, 255, 220), 0, px(2));
    // small cross instead of the mouse pointer, which would hide the middle
    const float g = px(4), l = px(10);
    for (int pass = 0; pass < 2; pass++) {
        const ImU32 col = pass ? IM_COL32(255, 255, 255, 230) : IM_COL32(0, 0, 0, 140);
        const float th = pass ? px(1.5f) : px(3.5f);
        dl->AddLine(ImVec2(m.x - l, m.y), ImVec2(m.x - g, m.y), col, th);
        dl->AddLine(ImVec2(m.x + g, m.y), ImVec2(m.x + l, m.y), col, th);
        dl->AddLine(ImVec2(m.x, m.y - l), ImVec2(m.x, m.y - g), col, th);
        dl->AddLine(ImVec2(m.x, m.y + g), ImVec2(m.x, m.y + l), col, th);
    }
    char t[16];
    snprintf(t, sizeof t, "%.1f×", A.loupe_zoom);
    ImFont* f = ui::font_bold;
    const float fs = f->FontSize * 0.86f;
    const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t);
    const ImVec2 tp(m.x - ts.x * 0.5f, m.y + R - ts.y - px(12));
    dl->AddRectFilled(ImVec2(tp.x - px(8), tp.y - px(3)), ImVec2(tp.x + ts.x + px(8), tp.y + ts.y + px(3)), rgba(ui::kOverlay),
                      (ts.y + px(6)) * 0.5f);
    dl->AddText(f, fs, tp, rgba(ui::kText), t);
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
}

static void ui_center_status() {
    const Camera* c = cur_cam();
    if (!c || A.player->live() || any_dialog()) return;
    ImGuiIO& io = ImGui::GetIO();
    std::string st = A.player->status();
    const bool err = status_is_error(st);
    const float w = std::min(px(440), io.DisplaySize.x - px(24));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.46f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, FLT_MAX));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(26), px(24)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(18));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
    ImGui::Begin("##status", nullptr, kOverlayFlags | ImGuiWindowFlags_AlwaysAutoResize);
    const float avail = ImGui::GetContentRegionAvail().x;
    if (err) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - px(40)) * 0.5f);
        ui::icon(ui::Icon::Warning, ui::kWarn, px(40));
    } else {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - px(40)) * 0.5f);
        ui::spinner(px(20), ui::kAccent);
    }
    ImGui::Dummy(ImVec2(0, px(2)));
    ImGui::PushFont(ui::font_title);
    ui::text_centered(err ? tr("No picture") : tr("Connecting…"));
    ImGui::PopFont();
    ui::text_centered(st.c_str(), &ui::kMuted);
    if (err) {
        ImGui::Dummy(ImVec2(0, px(6)));
        const float bw = std::floor((avail - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
        if (ui::primary_button(tr("Try again"), ImVec2(bw, 0))) A.player->reconnect();
        ImGui::SameLine();
        if (ImGui::Button(tr("Edit camera"), ImVec2(bw, 0))) begin_edit(A.cur);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// First start: nothing configured yet.
static void ui_welcome() {
    if (!A.store.cams.empty() || any_dialog()) return;
    ImGuiIO& io = ImGui::GetIO();
    const float w = std::min(px(480), io.DisplaySize.x - px(24));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, (io.DisplaySize.y - px(60)) * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, std::max(px(200), io.DisplaySize.y - px(90))));
    const bool compact = io.DisplaySize.y < px(560);  // small window: only the essentials
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, compact ? ImVec2(px(20), px(14)) : ImVec2(px(30), px(28)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(18));
    ImGui::Begin("##welcome", nullptr, (kOverlayFlags & ~ImGuiWindowFlags_NoScrollbar) | ImGuiWindowFlags_AlwaysAutoResize);
    const float avail = ImGui::GetContentRegionAvail().x, bh = compact ? 0.0f : px(42);
    if (!compact) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        const float d = px(68);
        ImGui::Dummy(ImVec2(avail, d));
        ImVec2 ctr(p.x + avail * 0.5f, p.y + d * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(ctr, d * 0.5f, rgba(ui::kAccent, 0.16f), 48);
        ui::draw_icon(dl, ui::Icon::Videocam, ctr, px(36), rgba(ui::kAccentHover));
        ImGui::Dummy(ImVec2(0, px(4)));
    }
    ImGui::PushFont(ui::font_title);
    ui::text_centered(tr("Welcome to Tapo Desktop"));
    ImGui::PopFont();
    ui::text_centered(tr("Watch your Tapo cameras live on this computer. Let's set up your first camera."), &ui::kMuted);
    if (!compact) ImGui::Dummy(ImVec2(0, px(8)));
    if (ui::primary_button(tr("Find cameras"), ImVec2(avail, bh))) {
        A.show_cams = true;
        start_scan();
    }
    if (ImGui::Button(tr("Add camera manually"), ImVec2(avail, bh))) begin_edit(-1);
    if (!compact) {
        ImGui::Dummy(ImVec2(0, px(4)));
        ui::text_centered(tr("You need the Camera Account that you set up in the Tapo app."), &ui::kMuted);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static void ui_ptz(float alpha) {
    A.pad_x = A.pad_y = 0;
    if (!A.show_ptz || !cur_cam() || alpha <= 0.01f) return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - px(14), toolbar_top() - px(10)), ImGuiCond_Always, ImVec2(1, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(12)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(20));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(6), px(6)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
    ImGui::Begin("##ptz", nullptr, kOverlayFlags | ImGuiWindowFlags_AlwaysAutoResize);
    if (!A.ptz.available()) {
        std::string m = A.ptz.message();
        ImGui::TextDisabled("%s", m.empty() ? tr("Pan/tilt not available") : m.c_str());
        ui::redraw_in(300);  // the ONVIF thread has no way to wake us
    } else {
        // round joystick: drag the knob, or hold one of the four arrows; release to stop
        const float R = px(60), knob = px(21), reach = R - knob - px(3);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##joy", ImVec2(R * 2, R * 2));
        const bool act = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
        const ImVec2 ctr(p.x + R, p.y + R), m(io.MousePos.x - ctr.x, io.MousePos.y - ctr.y);
        const float mlen = std::sqrt(m.x * m.x + m.y * m.y);
        static const ImVec2 dirs[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        // the ring around the knob is split into four arrow segments: 0 up, 1 right, 2 down, 3 left
        const int zone = mlen <= knob + px(2) || mlen > R ? -1
                         : std::fabs(m.x) > std::fabs(m.y) ? (m.x > 0 ? 1 : 3) : (m.y > 0 ? 2 : 0);
        static int held = -1;           // arrow the current press started on
        static bool hint_done = false;  // nobody needs the hint after the first use
        if (ImGui::IsItemActivated()) held = zone;
        if (!act) held = -1;
        ImVec2 d(0, 0);
        if (held >= 0) {
            A.pad_x = dirs[held].x;
            A.pad_y = -dirs[held].y;
            d = ImVec2(dirs[held].x * px(7), dirs[held].y * px(7));
        } else if (act) {
            d = m;
            if (mlen > reach) d = ImVec2(d.x * reach / mlen, d.y * reach / mlen);
            // three speed steps per axis keep the number of ONVIF commands small
            auto step = [&](float v) { return std::fabs(v) < 0.3f ? 0.0f : (std::fabs(v) < 0.75f ? 0.5f : 1.0f) * (v < 0 ? -1 : 1); };
            A.pad_x = step(d.x / reach);
            A.pad_y = step(-d.y / reach);
        }
        if (act) hint_done = true;
        const int hot = act ? held : (hov ? zone : -1);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(ctr, R, ImGui::GetColorU32(ImVec4(1, 1, 1, 0.06f)), 64);
        dl->AddCircle(ctr, R, ImGui::GetColorU32(ImVec4(1, 1, 1, 0.14f)), 64, px(1));
        const float a = R - px(11), s = px(5);
        for (int k = 0; k < 4; k++) {
            const ImVec2 v = dirs[k], n(-v.y, v.x);
            const bool on = k == hot, down = on && act;
            if (on) {
                const float mid = (k - 1) * 1.5707963f, half = 0.7853982f - 0.07f;
                dl->PathArcTo(ctr, R - px(3), mid - half, mid + half, 20);
                dl->PathArcTo(ctr, knob + px(6), mid + half, mid - half, 12);
                dl->PathFillConcave(ImGui::GetColorU32(down ? ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.30f) : ImVec4(1, 1, 1, 0.09f)));
            }
            const ImVec2 tip(ctr.x + v.x * (a + s), ctr.y + v.y * (a + s)), base(ctr.x + v.x * (a - s * 0.4f), ctr.y + v.y * (a - s * 0.4f));
            dl->AddTriangleFilled(tip, ImVec2(base.x - n.x * s, base.y - n.y * s), ImVec2(base.x + n.x * s, base.y + n.y * s),
                                  ImGui::GetColorU32(on ? ui::kAccentHover : ImVec4(1, 1, 1, 0.55f)));
        }
        const bool knob_hot = hov && !act && mlen <= knob + px(2);
        dl->AddCircleFilled(ImVec2(ctr.x + d.x, ctr.y + d.y), knob,
                            ImGui::GetColorU32(act && held < 0 ? ui::kAccent : (knob_hot ? ImVec4(0.38f, 0.42f, 0.49f, 1) : ImVec4(0.29f, 0.32f, 0.38f, 1))), 32);
        // beside the panel, so that it never covers the joystick or the presets
        if (!act && !hint_done)
            ui::tooltip_beside(tr("Drag the knob or hold an arrow"),
                               ImVec2(ImGui::GetWindowPos().x - px(8), ctr.y), ImVec2(1, 0.5f));

        auto presets = A.ptz.presets();
        if (!presets.empty()) {
            const int per_row = 4;
            const float bs = std::floor((R * 2 - px(6) * (per_row - 1)) / per_row);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, bs * 0.5f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
            for (int i = 0; i < (int)presets.size(); i++) {
                if (i % per_row) ImGui::SameLine();
                ImGui::PushID(i);
                if (ImGui::Button(std::to_string(i + 1).c_str(), ImVec2(bs, bs))) A.ptz.goto_preset(i);
                ImGui::PopID();
                ui::tooltip(presets[i].c_str());
            }
            ImGui::PopStyleVar(2);
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

static void ptz_update() {
    float x = A.pad_x, y = A.pad_y;
    bool fast = false;
    if (cur_cam() && !any_dialog() && !ImGui::GetIO().WantTextInput && (SDL_GetWindowFlags(A.win) & SDL_WINDOW_INPUT_FOCUS)) {
        const Uint8* k = SDL_GetKeyboardState(nullptr);
        if (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) x -= 1;
        if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) x += 1;
        if (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]) y += 1;
        if (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) y -= 1;
        fast = (SDL_GetModState() & KMOD_SHIFT) != 0;
    }
    x = std::clamp(x, -1.0f, 1.0f);
    y = std::clamp(y, -1.0f, 1.0f);
    float sp = fast ? 1.0f : A.store.set.ptz_speed;
    if (A.store.set.ptz_invert) {
        x = -x;
        y = -y;
    }
    x *= sp;
    y *= sp;
    if (x != A.sent_x || y != A.sent_y) {
        A.ptz.move(x, y);
        A.sent_x = x;
        A.sent_y = y;
    }
}

// ---------------------------------------------------------------- dialogs

// Dialogs are centered, cannot be moved behind the video and never grow beyond the window.
// h = 0: height follows the content.
static bool begin_dialog(const char* title_en, const char* id, bool* open, float w, float h) {
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 max(io.DisplaySize.x - px(16), io.DisplaySize.y - px(16));
    w = std::min(px(w), max.x);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                          ImGuiWindowFlags_NoResize;
    if (h > 0) {
        ImGui::SetNextWindowSize(ImVec2(w, std::min(px(h), max.y)), ImGuiCond_Always);
    } else {
        ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, max.y));
        fl |= ImGuiWindowFlags_AlwaysAutoResize;
    }
    std::string title = trs(title_en) + "###" + id;
    ImGui::PushFont(ui::font_bold);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), px(11)));  // taller title bar
    bool vis = ImGui::Begin(title.c_str(), open, fl);
    ImGui::PopStyleVar();
    ImGui::PopFont();
    if (ImGui::IsWindowAppearing()) ImGui::SetWindowFocus();
    if (!vis) ImGui::End();
    return vis;
}

// Enter triggers the default action unless a drop-down is open.
static bool enter_pressed() {
    if (ImGui::IsWindowAppearing() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return false;
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return false;
    return ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
}

static float footer_height() { return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 2 + px(1); }

// Right-aligned button row at the bottom of a dialog; call before the first of n buttons.
static float footer_begin(int n) {
    const float bw = std::min(px(132), (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * (n - 1)) / n);
    ImGui::Separator();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw * n - ImGui::GetStyle().ItemSpacing.x * (n - 1));
    return bw;
}

static void status_line(ui::Icon ic, const ImVec4& col, const char* text) {
    ui::icon(ic, col);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

static void hint_box(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.30f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(10)));
    ImGui::BeginChild(text, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ui::icon(ui::Icon::Info, ui::kAccentHover);
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

static float button_width(const char* label) { return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }

static bool card_begin(const char* id, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool r = ImGui::BeginChild(id, ImVec2(0, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    return r;
}

// Two text lines on the left of a card, clipped so they never run into the buttons.
static void card_text(ui::Icon ic, const ImVec4& icon_col, const char* line1, const char* line2, float right_reserved, float card_h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    const float w = ImGui::GetWindowWidth(), fs = ImGui::GetFontSize();
    ui::draw_icon(dl, ic, ImVec2(p.x + px(26), p.y + card_h * 0.5f), px(22), rgba(icon_col));
    const float x0 = p.x + px(50), x1 = p.x + w - right_reserved - px(10);
    if (x1 <= x0) return;
    const float gap = px(3), y0 = p.y + (card_h - (line2 ? fs * 2 + gap : fs)) * 0.5f;
    ImGui::PushFont(ui::font_bold);
    ImGui::RenderTextEllipsis(dl, ImVec2(x0, y0), ImVec2(x1, y0 + fs), x1, x1, line1, nullptr, nullptr);
    ImGui::PopFont();
    if (line2) {
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kMuted);
        ImGui::RenderTextEllipsis(dl, ImVec2(x0, y0 + fs + gap), ImVec2(x1, y0 + fs * 2 + gap), x1, x1, line2, nullptr, nullptr);
        ImGui::PopStyleColor();
    }
}

static void ui_cameras() {
    if (!A.show_cams || A.edit_open) return;  // the camera form temporarily replaces the list
    if (!begin_dialog("Cameras", "cams", &A.show_cams, 680, 600)) return;
    const float card_h = px(62), sp = ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginChild("##body", ImVec2(0, -footer_height()));

    ui::heading(tr("Your cameras"));
    if (A.store.cams.empty()) ui::text_muted(tr("None yet – search your network or add a camera manually."));
    for (int i = 0; i < (int)A.store.cams.size(); i++) {
        const Camera& c = A.store.cams[i];
        ImGui::PushID(i);
        bool removed = false;
        card_begin("##card", card_h);
        const float by = (card_h - ImGui::GetFrameHeight()) * 0.5f, w = ImGui::GetWindowWidth();
        if (A.confirm_remove == i) {
            const char *l1 = tr("Remove"), *l2 = tr("Keep");
            const float bw = button_width(l1) + button_width(l2) + sp + px(12);
            card_text(ui::Icon::Warning, ui::kWarn, tr("Really remove this camera?"), c.name.c_str(), bw, card_h);
            ImGui::SetCursorPos(ImVec2(w - bw, by));
            if (ui::danger_button(l1)) removed = true;
            ImGui::SameLine();
            if (ImGui::Button(l2)) A.confirm_remove = -1;
        } else {
            const char *l1 = tr("Open"), *l2 = tr("Edit"), *l3 = tr("Remove");
            const float bw = button_width(l1) + button_width(l2) + button_width(l3) + sp * 2 + px(12);
            std::string sub = c.host + (i == A.cur ? std::string("  ·  ") + tr("on screen") : "");
            card_text(ui::Icon::Videocam, i == A.cur ? ui::kAccentHover : ui::kMuted, c.name.c_str(), sub.c_str(), bw, card_h);
            ImGui::SetCursorPos(ImVec2(w - bw, by));
            if (ui::primary_button(l1)) {
                open_camera(i);
                A.show_cams = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(l2)) begin_edit(i);
            ImGui::SameLine();
            if (ImGui::Button(l3)) A.confirm_remove = i;
        }
        ImGui::EndChild();
        ImGui::PopID();
        if (removed) {
            remove_camera(i);
            break;
        }
    }
    if (ImGui::Button(tr("Add camera manually"))) begin_edit(-1);

    ImGui::Dummy(ImVec2(0, px(6)));
    ui::heading(tr("Find cameras in your network"));
    ImGui::BeginDisabled(A.scanning);
    if (ImGui::Button(A.scanning ? tr("Searching...") : tr("Search network"))) start_scan();
    ImGui::EndDisabled();
    std::vector<Discovered> res;
    bool scanned;
    {
        std::lock_guard<std::mutex> lk(A.scan_mx);
        res = A.scan_res;
        scanned = A.scanned;
    }
    if (A.scanning) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ui::text_muted(tr("Looking for cameras, this takes a few seconds..."));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, px(1)));
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-FLT_MIN, px(5)), "");
        ImGui::PopStyleVar();
        ui::redraw_in(0);
    } else if (scanned && res.empty()) {
        status_line(ui::Icon::Warning, ui::kWarn,
                    tr("No cameras found. Make sure the camera is in the same network as this computer and that "
                       "a Camera Account is set up in the Tapo app."));
    }
    if (!A.scanning) {
        for (int i = 0; i < (int)res.size(); i++) {
            const Discovered& d = res[i];
            bool saved = false;
            for (auto& c : A.store.cams) saved |= c.host == d.host;
            ImGui::PushID(1000 + i);
            card_begin("##found", card_h);
            const char* l = saved ? tr("already added") : tr("Add");
            const float bw = button_width(l) + px(12), w = ImGui::GetWindowWidth();
            std::string title = d.model.empty() ? trs("ONVIF camera") : "Tapo " + d.model;
            card_text(ui::Icon::Videocam, saved ? ui::kMuted : ui::kAccentHover, title.c_str(), d.host.c_str(), bw, card_h);
            if (saved) {
                ImGui::SetCursorPos(ImVec2(w - bw + ImGui::GetStyle().FramePadding.x, (card_h - ImGui::GetFontSize()) * 0.5f));
                ImGui::TextDisabled("%s", l);
            } else {
                ImGui::SetCursorPos(ImVec2(w - bw, (card_h - ImGui::GetFrameHeight()) * 0.5f));
                if (ui::primary_button(l)) begin_edit(-1, &d);
            }
            ImGui::EndChild();
            ImGui::PopID();
        }
    }
    ImGui::Dummy(ImVec2(0, px(6)));
    hint_box(tr("Tapo cameras need a Camera Account for access from other apps: Tapo app > camera > "
                "Settings > Advanced Settings > Camera Account. Use those credentials here – not your "
                "TP-Link ID."));
    ImGui::EndChild();

    const float bw = footer_begin(1);
    if (ImGui::Button(tr("Close"), ImVec2(bw, 0)) || enter_pressed()) A.show_cams = false;
    ImGui::End();
}

static void field_label(const char* text) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, px(3)));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleVar();
}

// Marks the next input as invalid (red frame). Pair with pop_invalid().
static void push_invalid(bool bad) {
    ImGui::PushStyleColor(ImGuiCol_Border, bad ? ui::kErr : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, bad ? px(1.5f) : 0.0f);
}

static void pop_invalid() {
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

static void ui_edit() {
    if (!A.edit_open) return;
    if (!begin_dialog(A.edit_idx >= 0 ? "Edit camera" : "Add camera", "edit", &A.edit_open, 500, 0)) return;
    const bool appearing = ImGui::IsWindowAppearing();
    const float full = -FLT_MIN;

    ui::heading(tr("Connection"));
    field_label(tr("Name"));
    ImGui::SetNextItemWidth(full);
    if (appearing) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##name", tr("e.g. Living room"), &A.edit.name);

    field_label(tr("IP address or host name"));
    const char* host_err = host_problem(A.edit.host);
    // an empty address is only an error once the user tried to save
    const bool show_host_err = host_err && (A.edit_tried || !trim_ws(A.edit.host).empty());
    push_invalid(show_host_err);
    ImGui::SetNextItemWidth(full);
    ImGui::InputTextWithHint("##host", "192.0.2.10", &A.edit.host);
    pop_invalid();
    if (show_host_err) status_line(ui::Icon::Warning, ui::kErr, host_err);

    ImGui::Dummy(ImVec2(0, px(4)));
    ui::heading(tr("Camera Account"));
    ui::text_muted(tr("Not your TP-Link ID: create a Camera Account in the Tapo app under camera > Settings > "
                      "Advanced Settings > Camera Account and enter it here."));
    field_label(tr("User name"));
    ImGui::SetNextItemWidth(full);
    ImGui::InputText("##user", &A.edit.user);
    field_label(tr("Password"));
    const char* pw_label = A.edit_show_pw ? tr("Hide") : tr("Show");
    const float pw_btn = std::max(button_width(tr("Hide")), button_width(tr("Show")));
    ImGui::SetNextItemWidth(-(pw_btn + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputText("##pw", &A.edit.password, A.edit_show_pw ? 0 : ImGuiInputTextFlags_Password);
    ImGui::SameLine();
    if (ImGui::Button((std::string(pw_label) + "###showpw").c_str(), ImVec2(pw_btn, 0))) A.edit_show_pw = !A.edit_show_pw;

    ImGui::Dummy(ImVec2(0, px(2)));
    const bool rtsp_bad = !port_ok(A.edit.rtsp_port), onvif_bad = !port_ok(A.edit.onvif_port);
    if (A.edit_tried && (rtsp_bad || onvif_bad)) ImGui::SetNextItemOpen(true);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    bool adv = ImGui::TreeNodeEx("##adv", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen, "%s", tr("Advanced"));
    ImGui::PopStyleColor();
    if (adv) {
        ui::text_muted(tr("The defaults fit all Tapo cameras. Change them only if you know you have to."));
        const float half = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
        ImGui::BeginGroup();
        field_label(tr("RTSP port (video)"));
        push_invalid(rtsp_bad);
        ImGui::SetNextItemWidth(half);
        ImGui::InputInt("##rtsp", &A.edit.rtsp_port, 0);
        pop_invalid();
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::BeginGroup();
        field_label(tr("ONVIF port (pan/tilt)"));
        push_invalid(onvif_bad);
        ImGui::SetNextItemWidth(half);
        ImGui::InputInt("##onvif", &A.edit.onvif_port, 0);
        pop_invalid();
        ImGui::EndGroup();
        if (rtsp_bad || onvif_bad) status_line(ui::Icon::Warning, ui::kErr, tr("Ports must be between 1 and 65535."));
        ImGui::BeginGroup();
        field_label(tr("HD stream path"));
        ImGui::SetNextItemWidth(half);
        ImGui::InputTextWithHint("##hd", "stream1", &A.edit.stream_hd);
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::BeginGroup();
        field_label(tr("SD stream path"));
        ImGui::SetNextItemWidth(half);
        ImGui::InputTextWithHint("##sd", "stream2", &A.edit.stream_sd);
        ImGui::EndGroup();
    }

    ImGui::Dummy(ImVec2(0, px(2)));
    ImGui::BeginDisabled(A.testing || host_err != nullptr);
    if (ImGui::Button(tr("Test connection"))) start_test();
    ImGui::EndDisabled();
    if (A.testing) {
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - px(18)) * 0.5f);
        ui::spinner(px(9), ui::kAccent);
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - (ImGui::GetFrameHeight() - px(18)) * 0.5f);
        ImGui::AlignTextToFramePadding();
        ui::text_muted(tr("Testing..."));
    } else {
        std::lock_guard<std::mutex> lk(A.test_mx);
        if (!A.test_msg.empty()) status_line(A.test_ok ? ui::Icon::Check : ui::Icon::Error, A.test_ok ? ui::kOk : ui::kErr, A.test_msg.c_str());
    }

    ImGui::Dummy(ImVec2(0, px(2)));
    const float bw = footer_begin(2);
    if (ImGui::Button(tr("Cancel"), ImVec2(bw, 0))) A.edit_open = false;
    ImGui::SameLine();
    if (ui::primary_button(tr("Save"), ImVec2(bw, 0)) || enter_pressed()) save_edit();
    ImGui::End();
}

// ---------------------------------------------------------------- settings

static bool g_restart_note = false;  // a setting marked with * was shown on this page

static bool nav_item(const char* label, bool selected) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = px(38);
    bool pressed = ImGui::InvisibleButton(label, ImVec2(w, h));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected) {
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), rgba(ui::kAccent, 0.17f), px(9));
        dl->AddRectFilled(ImVec2(p.x + px(4), p.y + px(10)), ImVec2(p.x + px(7), p.y + h - px(10)), rgba(ui::kAccent), px(2));
    } else if (hov) {
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 16), px(9));
    }
    ImFont* f = selected ? ui::font_bold : ui::font_body;
    ImVec2 a(p.x + px(16), p.y + (h - f->FontSize) * 0.5f);
    ImGui::PushFont(f);
    ImGui::RenderTextEllipsis(dl, a, ImVec2(p.x + w - px(6), a.y + f->FontSize), p.x + w - px(6), p.x + w - px(6), label, nullptr, nullptr);
    ImGui::PopFont();
    return pressed;
}

static bool settings_table() {
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(px(4), px(8)));
    bool r = ImGui::BeginTable("##rows", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit);
    if (!r) {
        ImGui::PopStyleVar();
        return false;
    }
    const float ctl = std::min(px(250), ImGui::GetContentRegionAvail().x * 0.46f);
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthFixed, ctl);
    return true;
}

static void settings_table_end() {
    ImGui::EndTable();
    ImGui::PopStyleVar();
}

// Label with a grey explanation on the left; the caller draws the control afterwards.
static void setting_row(const char* label, const char* help, bool restarts_stream = false) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (restarts_stream) {
        ImGui::SameLine(0, px(5));
        ImGui::TextColored(ui::kWarn, "*");
        g_restart_note = true;
    }
    if (help) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(1));
        ui::text_muted(help);
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}

static bool row_toggle(const char* id, bool* v) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - px(44));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - px(24)) * 0.5f);
    return ui::toggle(id, v);
}

static void settings_general(Settings& s) {
    if (!settings_table()) return;
    setting_row(tr("Language"), tr("Language of the user interface."));
    {
        const auto& langs = languages();
        int li = 0;
        for (int i = 0; i < (int)langs.size(); i++)
            if (s.language == langs[i].code) li = i;
        if (ImGui::BeginCombo("##language", langs[li].name)) {
            for (int i = 0; i < (int)langs.size(); i++)
                if (ImGui::Selectable(langs[i].name, i == li)) s.language = langs[i].code;
            ImGui::EndCombo();
        }
    }
    settings_table_end();
    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::TextUnformatted(tr("Folder for photos and recordings"));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##media", default_media_dir().c_str(), &s.media_dir);
    ui::text_muted(tr("Photos (JPEG) and recordings (MKV) are saved here. Leave empty for the default folder."));
}

static void settings_video(Settings& s) {
    if (!settings_table()) return;
    setting_row(tr("Quality at start"), tr("HD is sharper, SD needs less bandwidth and CPU."));
    {
        int q = s.start_sd ? 1 : 0;
        const char* l[] = {"HD", "SD"};
        ui::segmented("##q", &q, l, 2);
        s.start_sd = q == 1;
    }
    setting_row(tr("Sound on at start"), tr("Play the camera's microphone right away."));
    row_toggle("##audio", &s.audio);
    setting_row(tr("Transport"), tr("TCP is robust. UDP has the lowest delay but needs good Wi-Fi."), true);
    {
        int tp = s.transport == "udp" ? 1 : 0;
        const char* l[] = {"TCP", "UDP"};
        ui::segmented("##tp", &tp, l, 2);
        s.transport = tp ? "udp" : "tcp";
    }
    setting_row(tr("Decoder threads"), tr("1 = lowest delay. 2 or more spreads the work on slow CPUs (about 1 frame more delay)."), true);
    ImGui::SliderInt("##threads", &s.decoder_threads, 1, 8, "%d", ImGuiSliderFlags_AlwaysClamp);
    setting_row(tr("Connect timeout"), tr("How long to wait for the first picture."), true);
    ImGui::SliderFloat("##startup", &s.startup_timeout, 3, 30, "%.0f s", ImGuiSliderFlags_AlwaysClamp);
    setting_row(tr("Stall timeout"), tr("Reconnect when no data arrived for this long."), true);
    ImGui::SliderFloat("##stall", &s.stall_timeout, 2, 30, "%.0f s", ImGuiSliderFlags_AlwaysClamp);
    setting_row(tr("Switch HD/SD after errors"), tr("If a stream fails this many times in a row, switch to the other one (0 = never)."), true);
    ImGui::SliderInt("##failover", &s.failover_after, 0, 5, "%d", ImGuiSliderFlags_AlwaysClamp);
    settings_table_end();
}

static void settings_control(Settings& s) {
    if (!settings_table()) return;
    setting_row(tr("Pan/tilt speed"), tr("Speed for the arrow keys and the on-screen control. Hold Shift for full speed."));
    {
        int pct = (int)std::lround(s.ptz_speed * 100);
        if (ImGui::SliderInt("##speed", &pct, 10, 100, "%d %%", ImGuiSliderFlags_AlwaysClamp)) s.ptz_speed = pct / 100.0f;
    }
    setting_row(tr("Invert directions"), tr("For cameras mounted upside down on the ceiling."));
    row_toggle("##invert", &s.ptz_invert);
    settings_table_end();
    ImGui::Dummy(ImVec2(0, px(4)));
    hint_box(tr("Saved positions (keys 1 to 8) are set up in the Tapo app."));
}

static void settings_updates(Settings& s) {
    UpdateState st = g_upd.state();
    UpdateInfo inf = g_upd.info();
    const bool busy = st == UpdateState::Checking || st == UpdateState::Downloading;

    if (settings_table()) {
        setting_row(tr("Check for updates at startup"), tr("Asks GitHub once a day whether a new version exists."));
        row_toggle("##check", &s.update_check);
        ImGui::BeginDisabled(!s.update_check);
        setting_row(tr("Install updates automatically"), tr("New versions are downloaded in the background and used after the next restart."));
        row_toggle("##auto", &s.update_auto);
        ImGui::EndDisabled();
        settings_table_end();
    }
    ImGui::Dummy(ImVec2(0, px(4)));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(14), px(12)));
    ImGui::BeginChild("##upd", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    {
        const char* l = tr("Check now");
        const float bx = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - button_width(l);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s %s", tr("Installed version:"), APP_VERSION);
        ImGui::SameLine(bx);
        ImGui::BeginDisabled(busy);
        if (ImGui::Button(l)) {
            A.banner_dismissed.clear();
            g_upd.check();
        }
        ImGui::EndDisabled();
    }
    ImGui::Separator();
    std::string ver = inf.version.empty() ? "?" : inf.version;
    auto msg = [&](const char* en) {  // "%s" in the translation stands for the version
        std::string m = tr(en);
        size_t p = m.find("%s");
        if (p != std::string::npos) m.replace(p, 2, ver);
        return m;
    };
    switch (st) {
        case UpdateState::Idle:
            if (A.store.set.update_last > 0) {
                time_t t = (time_t)A.store.set.update_last;
                struct tm tm;
                localtime_r(&t, &tm);
                char b[48];
                strftime(b, sizeof b, language() == "de" ? "%d.%m.%Y, %H:%M" : "%Y-%m-%d %H:%M", &tm);
                ui::text_muted((trs("Last checked: ") + b).c_str());
            } else {
                ui::text_muted(tr("Not checked yet."));
            }
            break;
        case UpdateState::Checking:
            ui::spinner(px(9), ui::kAccent);
            ImGui::SameLine();
            ImGui::TextUnformatted(tr("Checking for updates..."));
            break;
        case UpdateState::UpToDate: status_line(ui::Icon::Check, ui::kOk, tr("You have the latest version.")); break;
        case UpdateState::Available: {
            const bool skipped = !inf.version.empty() && inf.version == A.store.set.update_skip;
            status_line(ui::Icon::Download, ui::kAccentHover, msg(skipped ? "Version %s is available (skipped)." : "Version %s is available.").c_str());
            if (!inf.notes.empty()) {
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kPanel);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(10), px(8)));
                ImGui::BeginChild("##notes", ImVec2(0, px(130)), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(inf.notes.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndChild();
            }
            if (ui::primary_button(tr("Install"))) g_upd.install();
            if (!skipped) {
                ImGui::SameLine();
                if (ImGui::Button(tr("Skip this version"))) {
                    A.store.set.update_skip = s.update_skip = inf.version;
                    A.store.save();
                }
            }
            break;
        }
        case UpdateState::Downloading: {
            ImGui::TextUnformatted(msg("Downloading version %s...").c_str());
            float f = std::clamp(g_upd.progress(), 0.0f, 1.0f);
            char b[16];
            snprintf(b, sizeof b, "%d %%", (int)(f * 100 + 0.5f));
            ImGui::ProgressBar(f, ImVec2(-FLT_MIN, 0), b);
            break;
        }
        case UpdateState::Ready:
            status_line(ui::Icon::Check, ui::kOk, msg("Version %s is installed. Restart to use it.").c_str());
            if (ui::primary_button(tr("Restart now"))) restart_for_update();
            break;
        case UpdateState::Failed: {
            status_line(ui::Icon::Error, ui::kErr, tr("The update did not work. Please try again later."));
            std::string e = g_upd.error();
            if (!e.empty()) ui::text_muted(e.c_str());
            break;
        }
        case UpdateState::Manual: {
            status_line(ui::Icon::Info, ui::kWarn,
                        msg("Version %s is available, but it cannot be installed automatically here (the program "
                            "folder is read-only). Please download it from the release page.").c_str());
            if (!inf.page.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kAccentHover);
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(inf.page.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
                if (ImGui::Button(tr("Open page"))) open_url(inf.page);
            }
            std::string e = g_upd.error();
            if (!e.empty()) ui::text_muted(e.c_str());
            break;
        }
    }
    ImGui::EndChild();
}

static void settings_about() {
    ImGui::PushFont(ui::font_title);
    ImGui::TextUnformatted(APP_NAME);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ui::font_title->FontSize - ui::font_body->FontSize - px(2));
    ImGui::TextDisabled("%s %s", tr("Version"), APP_VERSION);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(tr("Live view and pan/tilt control for Tapo cameras – local, without cloud."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, px(4)));
    if (ImGui::Button(tr("Keyboard shortcuts"))) A.show_help = true;
    ImGui::SameLine();
    if (ImGui::Button(tr("Project page"))) open_url("https://github.com/" APP_REPO);
    ImGui::Dummy(ImVec2(0, px(6)));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, px(2)));
    ImGui::TextDisabled("%s%s", tr("Configuration file"), A.store.portable ? tr(" (portable)") : "");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(A.store.path.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, px(6)));
    ui::text_muted(tr("Not affiliated with TP-Link. Tapo is a trademark of TP-Link."));
    ui::text_muted(tr("Built with FFmpeg, SDL and Dear ImGui – see THIRD_PARTY.md."));
}

static void save_settings() {
    Settings& s = A.set_edit;
    const Settings& o = A.store.set;
    bool reopen = o.transport != s.transport || o.decoder_threads != s.decoder_threads ||
                  o.startup_timeout != s.startup_timeout || o.stall_timeout != s.stall_timeout ||
                  o.failover_after != s.failover_after;
    // these change behind the dialog's back
    s.last_camera = o.last_camera;
    s.update_last = o.update_last;
    s.update_skip = o.update_skip;
    s.media_dir = trim_ws(s.media_dir);
    if (s.media_dir.empty()) s.media_dir = default_media_dir();
    A.store.set = s;
    set_language(s.language);
    if (!A.store.save()) notify(tr("Could not save ") + A.store.path);
    A.show_settings = false;
    if (reopen && cur_cam()) open_camera(A.cur);
}

static void ui_settings() {
    if (!A.show_settings || A.show_help) return;
    if (!begin_dialog("Settings", "settings", &A.show_settings, 800, 640)) return;
    Settings& s = A.set_edit;
    static const char* const tabs[] = {"General", "Video & stream", "Control", "Updates", "About"};
    const float fh = footer_height();
    const bool narrow = ImGui::GetContentRegionAvail().x < px(520);

    if (narrow) {  // small windows: categories as a drop-down instead of a sidebar
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##tab", tr(tabs[A.settings_tab]))) {
            for (int i = 0; i < 5; i++)
                if (ImGui::Selectable(tr(tabs[i]), i == A.settings_tab)) A.settings_tab = i;
            ImGui::EndCombo();
        }
    } else {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, px(3)));
        ImGui::BeginChild("##nav", ImVec2(px(178), -fh));
        for (int i = 0; i < 5; i++)
            if (nav_item(tr(tabs[i]), i == A.settings_tab)) A.settings_tab = i;
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::SameLine(0, px(16));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(2), 0));
    ImGui::BeginChild("##page", ImVec2(0, -fh), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    ImGui::PushFont(ui::font_title);
    ImGui::TextUnformatted(tr(tabs[A.settings_tab]));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, px(2)));
    g_restart_note = false;
    switch (A.settings_tab) {
        case 0: settings_general(s); break;
        case 1: settings_video(s); break;
        case 2: settings_control(s); break;
        case 3: settings_updates(s); break;
        default: settings_about(); break;
    }
    if (g_restart_note) {
        ImGui::Dummy(ImVec2(0, px(2)));
        ImGui::TextColored(ui::kWarn, "*");
        ImGui::SameLine(0, px(5));
        ui::text_muted(tr("The stream reconnects briefly when you save a change here."));
    }
    ImGui::EndChild();

    const float bw = footer_begin(2);
    if (ImGui::Button(tr("Cancel"), ImVec2(bw, 0))) A.show_settings = false;
    ImGui::SameLine();
    if (ui::primary_button(tr("Save"), ImVec2(bw, 0)) || enter_pressed()) save_settings();
    ImGui::End();
}

static void ui_help() {
    if (!A.show_help) return;
    if (!begin_dialog("Keyboard shortcuts", "help", &A.show_help, 620, 760)) return;
    struct Key {
        const char *keys, *what;  // what == nullptr: section title
    };
    static const Key keys[] = {
        {"Picture and sound", nullptr},
        {"H / Tab", "switch HD / SD stream"},
        {"M", "sound on / off"},
        {"P", "snapshot (JPEG)"},
        {"V", "start / stop recording (MKV)"},
        {"I", "show / hide stream details"},
        {"F / F11 / double-click", "fullscreen"},
        {"R", "reconnect"},
        {"Zoom", nullptr},
        {"Mouse wheel", "zoom in / out at the mouse pointer"},
        {"+ / - / 0", "zoom in / out / show the whole picture"},
        {"Drag (zoomed in)", "move the picture"},
        {"L / hold right mouse button", "magnifier at the mouse pointer (mouse wheel = magnification)"},
        {"Pan and tilt", nullptr},
        {"Arrow keys / WASD", "pan / tilt while held (Shift = fast)"},
        {"Space", "stop pan / tilt"},
        {"1 - 8", "go to preset (set up in the Tapo app)"},
        {"Program", nullptr},
        {"PgUp / PgDn", "previous / next camera"},
        {"C", "manage cameras"},
        {"F2", "settings"},
        {"F1", "this help"},
        {"Esc", "close dialog / leave fullscreen"},
        {"Q / Ctrl+Q", "quit"},
    };
    ImGui::BeginChild("##body", ImVec2(0, -footer_height()));
    bool table = false;
    auto end_table = [&] {
        if (table) {
            ImGui::EndTable();
            ImGui::PopStyleVar();
        }
        table = false;
    };
    for (auto& k : keys) {
        if (!k.what) {
            end_table();
            if (&k != keys) ImGui::Dummy(ImVec2(0, px(4)));
            ui::heading(tr(k.keys));
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(px(8), px(5)));
            table = ImGui::BeginTable(k.keys, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH);
            if (!table) {
                ImGui::PopStyleVar();
                continue;
            }
            ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, std::min(px(210), ImGui::GetContentRegionAvail().x * 0.42f));
            ImGui::TableSetupColumn("w", ImGuiTableColumnFlags_WidthStretch);
            continue;
        }
        if (!table) continue;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushFont(ui::font_bold);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(tr(k.keys));
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        ImGui::TableNextColumn();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(tr(k.what));
        ImGui::PopTextWrapPos();
    }
    end_table();
    ImGui::EndChild();
    const float bw = footer_begin(1);
    if (ui::primary_button(tr("Close"), ImVec2(bw, 0)) || enter_pressed()) A.show_help = false;
    ImGui::End();
}

// Small card in the top right corner when a new version waits.
static void ui_update_banner() {
    UpdateState st = g_upd.state();
    if (st == UpdateState::Checking || st == UpdateState::Downloading) ui::redraw_in(150);  // the updater cannot wake us
    if (any_dialog()) return;
    if (st != UpdateState::Ready && st != UpdateState::Available && st != UpdateState::Manual) return;
    UpdateInfo inf = g_upd.info();
    if (inf.version.empty() || inf.version == A.banner_dismissed) return;
    if (st != UpdateState::Ready && inf.version == A.store.set.update_skip) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - px(14), px(14)), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(8)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), px(4)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
    ImGui::Begin("##update", nullptr, kOverlayFlags | ImGuiWindowFlags_AlwaysAutoResize);
    std::string m = tr(st == UpdateState::Ready ? "Version %s is ready" : "Version %s is available");
    size_t p = m.find("%s");
    if (p != std::string::npos) m.replace(p, 2, inf.version);
    ImGui::AlignTextToFramePadding();
    ui::icon(ui::Icon::Download, ui::kAccentHover);
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(m.c_str());
    ImGui::SameLine();
    if (st == UpdateState::Ready) {
        if (ui::primary_button(tr("Restart"))) restart_for_update();
    } else {
        if (st == UpdateState::Available) {
            if (ui::primary_button(tr("Install"))) g_upd.install();
            ImGui::SameLine();
        }
        if (ImGui::Button(tr("Details"))) open_settings(3);
    }
    ImGui::SameLine();
    {
        ImVec2 q = ImGui::GetCursorScreenPos();
        const float sz = ImGui::GetFrameHeight();
        if (ImGui::InvisibleButton("##x", ImVec2(sz, sz))) A.banner_dismissed = inf.version;
        ui::draw_icon(ImGui::GetWindowDrawList(), ui::Icon::Close, ImVec2(q.x + sz * 0.5f, q.y + sz * 0.5f), px(14),
                      ImGui::GetColorU32(ImGui::IsItemHovered() ? ui::kText : ui::kMuted));
        ui::tooltip(tr("Later"));
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

static void ui_toast() {
    Uint32 now = SDL_GetTicks();
    if (A.toast.empty() || now >= A.toast_until) return;
    ImGuiIO& io = ImGui::GetIO();
    const float in = (now - A.toast_start) / 160.0f, out = (A.toast_until - now) / 320.0f;
    const float a = std::clamp(std::min(in, out), 0.0f, 1.0f);
    ImFont* f = ui::font_body;
    const float wrap = std::min(px(560), io.DisplaySize.x - px(60));
    ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, A.toast.c_str());
    const ImVec2 pad(px(18), px(12));
    ImVec2 size(ts.x + pad.x * 2, ts.y + pad.y * 2);
    // above the toolbar; at the top while a dialog is open so it never covers the dialog's buttons
    const float y = any_dialog() ? px(14) - (1 - a) * px(10) : toolbar_top() - px(12) - size.y + (1 - a) * px(10);
    ImVec2 pos(std::floor((io.DisplaySize.x - size.x) * 0.5f), std::floor(y));
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), rgba(ImVec4(0.13f, 0.15f, 0.18f, 0.97f), a), px(13));
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), rgba(ImVec4(1, 1, 1, 0.12f), a), px(13));
    dl->AddRectFilled(ImVec2(pos.x + px(7), pos.y + px(10)), ImVec2(pos.x + px(10), pos.y + size.y - px(10)), rgba(ui::kAccent, a), px(2));
    dl->AddText(f, f->FontSize, ImVec2(pos.x + pad.x, pos.y + pad.y), rgba(ui::kText, a), A.toast.c_str(), nullptr, wrap);
    if (a < 1) ui::redraw_in(0);
    else ui::redraw_in(A.toast_until - now - 320 + 1);
}

// ------------------------------------------------------------------ input

static void handle_key(const SDL_KeyboardEvent& k) {
    SDL_Keycode c = k.keysym.sym;
    const bool zoom_key = c == SDLK_PLUS || c == SDLK_EQUALS || c == SDLK_KP_PLUS || c == SDLK_MINUS || c == SDLK_KP_MINUS;
    if (k.repeat && !zoom_key) return;  // holding + or - keeps zooming
    if (c == SDLK_ESCAPE) {
        // an open drop-down closes first (ImGui handles that itself)
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
        if (A.edit_open) A.edit_open = false;
        else if (A.show_help) A.show_help = false;
        else if (A.show_settings) A.show_settings = false;
        else if (A.show_cams) A.show_cams = false;
        else if (A.fullscreen) toggle_fullscreen();
        return;
    }
    if (c == SDLK_q && (k.keysym.mod & KMOD_CTRL)) {
        A.running = false;
        return;
    }
    if (c == SDLK_F11) {
        toggle_fullscreen();
        return;
    }
    if (c == SDLK_F1) {
        A.show_help = !A.show_help;
        return;
    }
    // the remaining shortcuts belong to the live view
    if (ImGui::GetIO().WantTextInput || any_dialog()) return;
    if (k.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) return;  // keep Ctrl+C, Alt+F etc. free for the desktop
    switch (c) {
        case SDLK_q: A.running = false; break;
        case SDLK_f: toggle_fullscreen(); break;
        case SDLK_F2: open_settings(0); break;
        case SDLK_c: A.show_cams = true; break;
        case SDLK_i:
            if (cur_cam()) A.show_info = !A.show_info;
            break;
        case SDLK_h:
        case SDLK_TAB:
            if (cur_cam()) A.player->set_quality(!A.player->quality_sd());
            break;
        case SDLK_m: toggle_mute(); break;
        case SDLK_r:
            if (cur_cam()) A.player->reconnect();
            break;
        case SDLK_p: snapshot(); break;
        case SDLK_v: toggle_record(); break;
        case SDLK_SPACE: stop_ptz_motion(); break;
        case SDLK_PLUS:
        case SDLK_EQUALS:  // the + key without Shift on US keyboards
        case SDLK_KP_PLUS:
            if (cur_cam()) zoom_to(A.zoom * 1.25f, -1, -1);
            break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            if (cur_cam()) zoom_to(A.zoom / 1.25f, -1, -1);
            break;
        case SDLK_0:
        case SDLK_KP_0: reset_zoom(); break;
        case SDLK_l:
            if (cur_cam()) A.loupe = !A.loupe;
            break;
        case SDLK_PAGEUP:
        case SDLK_PAGEDOWN:
            if (A.store.cams.size() > 1) {
                int n = (int)A.store.cams.size();
                int d = c == SDLK_PAGEDOWN ? 1 : -1;
                open_camera(((A.cur < 0 ? 0 : A.cur) + d + n) % n);
            }
            break;
        default:
            if (c >= SDLK_1 && c <= SDLK_8 && cur_cam()) A.ptz.goto_preset(c - SDLK_1);
            break;
    }
}

// Mouse wheel over the picture: zoom at the pointer, or with the magnifier its magnification.
static void handle_wheel(const SDL_MouseWheelEvent& w) {
    if (ImGui::GetIO().WantCaptureMouse || any_dialog() || !cur_cam() || !A.tex) return;
    float dy = w.preciseY;
    if (w.direction == SDL_MOUSEWHEEL_FLIPPED) dy = -dy;
    if (dy == 0) return;
    if (loupe_on()) A.loupe_zoom = std::clamp(A.loupe_zoom + 0.5f * dy, kLoupeMin, kLoupeMax);
    else zoom_to(A.zoom * std::pow(1.25f, dy), (float)w.mouseX, (float)w.mouseY);
}

static void handle_button(const SDL_MouseButtonEvent& b) {
    const bool free = !ImGui::GetIO().WantCaptureMouse && !any_dialog() && cur_cam() && A.tex;
    if (b.type == SDL_MOUSEBUTTONUP) {
        if (b.button == SDL_BUTTON_LEFT) A.panning = false;
        if (b.button == SDL_BUTTON_RIGHT) A.loupe_hold = false;
        return;
    }
    float u, v;
    if (b.button == SDL_BUTTON_LEFT) {
        if (b.clicks == 2 && !ImGui::GetIO().WantCaptureMouse && !any_dialog()) {
            A.panning = false;
            toggle_fullscreen();
        } else if (free && zoomed() && picture_at((float)b.x, (float)b.y, u, v)) {
            A.panning = true;
            A.pan_x = (float)b.x;
            A.pan_y = (float)b.y;
        }
    } else if (b.button == SDL_BUTTON_RIGHT && free) {
        A.loupe_hold = true;
    }
}

// ------------------------------------------------------------------- main

static int install_desktop_entry() {
    const char* h = getenv("HOME");
    if (!h) return 1;
    std::string dir = std::string(h) + "/.local/share/applications";
    mkdirs(dir, 0755);
    std::string f = dir + "/tapo-desktop.desktop";
    FILE* fp = fopen(f.c_str(), "w");
    if (!fp) {
        fprintf(stderr, "cannot write %s\n", f.c_str());
        return 1;
    }
    fprintf(fp,
            "[Desktop Entry]\nType=Application\nName=" APP_NAME
            "\nComment=Live view and pan/tilt control for Tapo cameras\nComment[de]=Livebild und Schwenksteuerung für Tapo-Kameras"
            "\nExec=\"%s\"\nIcon=camera-web\n"
            "Terminal=false\nCategories=AudioVideo;Video;Network;\nStartupWMClass=tapo-desktop\n",
            exe_path().c_str());
    fclose(fp);
    printf("%s%s\n", tr("Menu entry installed: "), f.c_str());
    return 0;
}

static void usage() {
    // the text must match the key in i18n.cpp exactly
    static const char* kUsage =
        "Usage: tapo-desktop [options]\n"
        "  --config FILE      use this configuration file\n"
        "  --portable         keep the configuration next to the executable (tapo-desktop.ini)\n"
        "  --camera N         start with camera number N (1 = first)\n"
        "  --fullscreen       start in fullscreen\n"
        "  --lang de|en       user interface language (default: German)\n"
        "  --no-update        do not look for a new version at startup\n"
        "  --install-desktop  add a menu entry for the current user\n"
        "  --verbose          print FFmpeg diagnostics\n"
        "  --version, --help\n\n"
        "Configuration is stored in ~/.config/tapo-desktop/config.ini (or tapo-desktop.ini\n"
        "next to the executable in portable mode). Press F1 in the app for keyboard shortcuts.\n";
    printf("%s %s – %s\n\n%s", APP_NAME, APP_VERSION, tr("live view and pan/tilt control for Tapo cameras"),
           tr(kUsage));
}

// UI scale from the monitor's DPI; TAPO_DESKTOP_SCALE overrides it (e.g. 1.5).
static float detect_scale() {
    if (const char* e = getenv("TAPO_DESKTOP_SCALE")) {
        float v = (float)atof(e);
        if (v >= 0.5f && v <= 4.0f) return v;
    }
    float ddpi = 0, hdpi = 0, vdpi = 0;
    if (SDL_GetDisplayDPI(0, &ddpi, &hdpi, &vdpi) != 0 || hdpi < 60 || hdpi > 500) return 1.0f;
    // quarter steps; ordinary monitors (up to ~120 dpi) stay at 1.0
    float s = std::floor(hdpi / 96.0f * 4.0f + 0.5f) / 4.0f;
    return std::clamp(s < 1.3f ? 1.0f : s, 1.0f, 3.0f);
}

int main(int argc, char** argv) {
    setlocale(LC_CTYPE, "");  // Xlib needs the user's character set for window titles and text input
    A.t0 = std::chrono::steady_clock::now();
    A.argv = argv;
    std::string cfg_path, lang, unknown;
    bool portable = false, fullscreen = false, verbose = false, help = false, install = false, no_update = false;
    int start_cam = -1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--config" && i + 1 < argc) cfg_path = argv[++i];
        else if (a == "--portable") portable = true;
        else if (a == "--camera" && i + 1 < argc) start_cam = atoi(argv[++i]) - 1;
        else if (a == "--lang" && i + 1 < argc) lang = argv[++i];
        else if (a == "--fullscreen" || a == "-f") fullscreen = true;
        else if (a == "--verbose" || a == "-v") verbose = true;
        else if (a == "--no-update") no_update = true;
        else if (a == "--install-desktop") install = true;
        else if (a == "--help" || a == "-h") help = true;
        else if (a == "--version") {
            printf(APP_NAME " " APP_VERSION "\n");
            return 0;
        } else if (unknown.empty()) unknown = a;
    }

    A.store.locate(cfg_path);
    if (portable && cfg_path.empty()) {
        A.store.path = exe_dir() + "/tapo-desktop.ini";
        A.store.portable = true;
    }
    A.store.load();
    if (!lang.empty()) A.store.set.language = lang;  // --lang overrides the saved setting
    set_language(A.store.set.language);
    A.store.set.language = language();

    if (!unknown.empty()) {
        fprintf(stderr, "%s%s\n\n", tr("unknown option: "), unknown.c_str());
        usage();
        return 2;
    }
    if (help) {
        usage();
        return 0;
    }
    if (install) return install_desktop_entry();

    av_log_set_level(verbose ? AV_LOG_INFO : AV_LOG_ERROR);
    avformat_network_init();

    logf("config: %s (%zu cameras)", A.store.path.c_str(), A.store.cams.size());

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    SDL_SetHint("SDL_APP_NAME", APP_NAME);
    SDL_SetHint("SDL_AUDIO_DEVICE_STREAM_NAME", "Camera audio");
    if (SDL_Init(SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    A.ev_wake = SDL_RegisterEvents(1);
    // The player checks SDL_WasInit(AUDIO) when a stream opens, so audio has to be up first.
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) logf("no audio: %s", SDL_GetError());

    // Connect to the camera now: the network handshake runs while the window, renderer and
    // fonts are being set up.
    A.player = new Player(A.ev_wake);
    A.muted = !A.store.set.audio;
    if (!A.store.cams.empty()) {
        int idx = start_cam >= 0 ? start_cam : A.store.set.last_camera;
        if (idx < 0 || idx >= (int)A.store.cams.size()) idx = 0;
        open_camera(idx);
    }

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    const float scale = detect_scale();
    int win_w = (int)(1280 * scale), win_h = (int)(760 * scale);
    SDL_Rect ub;
    if (SDL_GetDisplayUsableBounds(0, &ub) == 0 && ub.w > 0 && ub.h > 0) {
        win_w = std::min(win_w, ub.w * 9 / 10);
        win_h = std::min(win_h, ub.h * 9 / 10);
    }
    const Camera* first = cur_cam();
    A.win = SDL_CreateWindow(first ? (first->name + " – " APP_NAME).c_str() : APP_NAME, SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, win_w, win_h, SDL_WINDOW_RESIZABLE);
    if (!A.win) {
        fprintf(stderr, "cannot create window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(A.win, (int)(480 * scale), (int)(320 * scale));
    A.ren = SDL_CreateRenderer(A.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!A.ren) A.ren = SDL_CreateRenderer(A.win, -1, SDL_RENDERER_SOFTWARE);
    if (!A.ren) {
        fprintf(stderr, "cannot create renderer: %s\n", SDL_GetError());
        return 1;
    }
    // only now: creating an OpenGL renderer replaces the X11 window
    set_window_title(SDL_GetWindowTitle(A.win));
    SDL_RendererInfo ri;
    if (SDL_GetRendererInfo(A.ren, &ri) == 0) logf("renderer: %s", ri.name);
    const int t_window = ms_since_start();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ui::apply_theme(scale);
    ui::load_fonts();
    ImGui_ImplSDL2_InitForSDLRenderer(A.win, A.ren);
    ImGui_ImplSDLRenderer2_Init(A.ren);

    if (fullscreen) toggle_fullscreen();

    // Look for a new version at most once a day; the updater works on its own thread.
    if (!no_update && A.store.set.update_check && (long long)time(nullptr) - A.store.set.update_last >= 86400) {
        A.store.set.update_last = (long long)time(nullptr);
        A.store.save();
        if (A.store.set.update_auto) g_upd.check_and_install();
        else g_upd.check();
    }

    A.last_mouse = SDL_GetTicks();
    int extra_frames = 2;   // frames still to draw after the current one (ImGui needs a few to settle)
    unsigned sleep_ms = 0;  // how long the UI can stay untouched
    Uint32 last_frame = 0;
    bool first_frame = true;
    while (A.running) {
        // Sleep until something happens: input, a new video picture (ev_wake) or a timer of the UI.
        SDL_Event e;
        int timeout = extra_frames > 0 ? 0 : (int)std::min<unsigned>(sleep_ms, 5000);
        if (timeout < 16) {  // animating: at most ~60 pictures per second, even without vsync
            Uint32 since = SDL_GetTicks() - last_frame;
            timeout = since >= 16 ? 0 : (int)(16 - since);
        }
        bool woke = false;
        if (SDL_WaitEventTimeout(&e, timeout)) {
            do {
                if (e.type == A.ev_wake) {
                    woke = true;
                    continue;
                }
                ImGui_ImplSDL2_ProcessEvent(&e);
                extra_frames = 2;
                switch (e.type) {
                    case SDL_QUIT: A.running = false; break;
                    case SDL_KEYDOWN: handle_key(e.key); break;
                    case SDL_MOUSEMOTION:
                        A.last_mouse = SDL_GetTicks();
                        if (A.panning) {
                            pan_by(e.motion.x - A.pan_x, e.motion.y - A.pan_y);
                            A.pan_x = (float)e.motion.x;
                            A.pan_y = (float)e.motion.y;
                        }
                        break;
                    case SDL_MOUSEWHEEL:
                        A.last_mouse = SDL_GetTicks();
                        handle_wheel(e.wheel);
                        break;
                    case SDL_MOUSEBUTTONDOWN:
                    case SDL_MOUSEBUTTONUP:
                        A.last_mouse = SDL_GetTicks();
                        handle_button(e.button);
                        break;
                    case SDL_WINDOWEVENT:
                        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                            stop_ptz_motion();
                            A.panning = A.loupe_hold = false;
                        }
                        break;
                    default: break;
                }
            } while (SDL_PollEvent(&e));
            // a flood of input must not turn into a flood of frames when vsync is missing
            Uint32 since = SDL_GetTicks() - last_frame;
            if (since < 5) SDL_Delay(5 - since);
        } else if (extra_frames > 0) {
            extra_frames--;
        }

        bool new_picture = false;
        if (cur_cam()) {
            if (AVFrame* f = A.player->fetch_frame()) {
                upload(f);
                if (A.shown) av_frame_free(&A.shown);
                A.shown = f;
                new_picture = true;
                if (!A.first_picture) {
                    A.first_picture = true;
                    logf("startup: first picture after %d ms", ms_since_start());
                }
            }
        }
        // a wake-up without a picture is a status change: give auto-sized windows a second frame
        if (woke && !new_picture) extra_frames = std::max(extra_frames, 1);
        last_frame = SDL_GetTicks();

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        ui::take_redraw();
        // ImGui spreads a burst of key/mouse events over several frames; keep drawing until it is through
        if (ImGui::GetCurrentContext()->InputEventsQueue.Size > 0) ui::redraw_in(0);

        const bool dialog = any_dialog();
        const Uint32 idle = SDL_GetTicks() - A.last_mouse;
        const bool live = cur_cam() && A.player->live();
        if (const Camera* c = cur_cam()) {
            // While a picture is shown the player only speaks up when something goes wrong
            // (e.g. a recording that cannot be written); pass that on as a toast.
            std::string st = A.player->status();
            if (st != A.last_status) {
                if (live && !st.empty() && st.compare(0, c->name.size() + 4, c->name + " · ") != 0) show_toast(st);
                A.last_status = st;
            }
        }
        // controls hide after 3 s without mouse movement while a picture is shown
        const bool want_controls = !dialog && (idle < 3000 || !live || io.WantCaptureMouse);
        if (want_controls && live && !io.WantCaptureMouse) ui::redraw_in(3000 - idle + 1);
        {
            const float target = want_controls ? 1.0f : 0.0f, step = std::min(io.DeltaTime, 0.05f) * 7.0f;
            if (A.ctl_alpha < target) A.ctl_alpha = std::min(target, A.ctl_alpha + step);
            else if (A.ctl_alpha > target) A.ctl_alpha = std::max(target, A.ctl_alpha - step);
            if (A.ctl_alpha != target) ui::redraw_in(0);
        }
        const float alpha = A.ctl_alpha;

        if (dialog) ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 150));
        else ui_status_chips(alpha);
        ui_view_mouse();
        ui_toolbar(alpha);
        ui_ptz(alpha);
        ui_center_status();
        ui_welcome();
        ui_cameras();
        ui_settings();
        ui_help();
        ui_edit();
        ui_update_banner();
        ui_toast();
        if (io.WantTextInput) ui::redraw_in(250);  // blinking text cursor
        if (A.fullscreen && !want_controls && !dialog) ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        ImGui::Render();
        ptz_update();
        sleep_ms = ui::take_redraw();

        SDL_RenderSetScale(A.ren, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(A.ren, 0, 0, 0, 255);
        SDL_RenderClear(A.ren);
        if (A.tex) draw_video();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), A.ren);
        SDL_RenderPresent(A.ren);
        if (first_frame) {
            first_frame = false;
            logf("startup: window after %d ms, first frame after %d ms", t_window, ms_since_start());
        }
    }

    g_upd.shutdown();
    stop_ptz_motion();
    A.ptz.close();
    A.player->close();
    delete A.player;
    if (A.scan_th.joinable()) A.scan_th.join();
    if (A.test_th.joinable()) A.test_th.join();
    if (A.shown) av_frame_free(&A.shown);
    av_frame_free(&A.conv);
    sws_freeContext(A.sws);
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    if (A.tex) SDL_DestroyTexture(A.tex);
    SDL_DestroyRenderer(A.ren);
    SDL_DestroyWindow(A.win);
    SDL_Quit();
    return 0;
}

// ------------------------------------------------------------- window title

// Xlib's headers define macros such as None and Status, so they come after everything else.
#include <SDL_syswm.h>
#include <dlfcn.h>

// SDL converts the title through the C library locale and leaves _NET_WM_NAME unset when that
// fails (C/POSIX locale, or one that is not installed). The desktop then reads the UTF-8 bytes
// as Latin-1. Writing the property ourselves works with every locale.
static void set_window_title(const std::string& title) {
    SDL_SetWindowTitle(A.win, title.c_str());
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(A.win, &wm) || wm.subsystem != SDL_SYSWM_X11) return;
    using InternAtom = Atom (*)(Display*, const char*, Bool);
    using ChangeProperty = int (*)(Display*, Window, Atom, Atom, int, int, const unsigned char*, int);
    using Flush = int (*)(Display*);
    static void* x11 = dlopen("libX11.so.6", RTLD_LAZY);  // SDL has loaded it already
    if (!x11) return;
    static auto intern = (InternAtom)dlsym(x11, "XInternAtom");
    static auto change = (ChangeProperty)dlsym(x11, "XChangeProperty");
    static auto flush = (Flush)dlsym(x11, "XFlush");
    if (!intern || !change || !flush) return;
    Display* dpy = wm.info.x11.display;
    const Atom utf8 = intern(dpy, "UTF8_STRING", False);
    for (const char* prop : {"_NET_WM_NAME", "_NET_WM_ICON_NAME"})
        change(dpy, wm.info.x11.window, intern(dpy, prop, False), utf8, 8, PropModeReplace,
               (const unsigned char*)title.data(), (int)title.size());
    flush(dpy);
}
