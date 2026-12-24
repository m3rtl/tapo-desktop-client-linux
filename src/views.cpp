// Tapo Desktop Client – cameras on screen: streams, textures, grid, zoom, drawing
#include "app_state.h"

extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>

constexpr int kPerPage = 9;

CamView::~CamView() {
    drop_picture();
    av_frame_free(&conv);
    sws_freeContext(sws);
}

void CamView::drop_picture() {
    av_frame_free(&shown);
    av_frame_free(&raw);
    if (tex) SDL_DestroyTexture(tex);
    tex = nullptr;
    tex_w = tex_h = 0;
}

Camera* cam_by_id(const std::string& id) {
    for (auto& c : A.store.cams)
        if (c.id == id) return &c;
    return nullptr;
}

CamView* view_of(const std::string& id) {
    for (auto& v : A.views)
        if (v->id == id) return v.get();
    return nullptr;
}

// ------------------------------------------------------ opening and closing

// Closing takes as long as the camera needs to answer. The view goes to a waiting list and is
// deleted when its thread has ended, so the window never waits.
static void retire(std::unique_ptr<CamView> v) {
    v->player->set_recording(false, "", "");
    v->player->request_close();
    v->drop_picture();
    A.dying_views.push_back(std::move(v));
}

void reap(bool all) {
    auto sweep = [&](auto& list) {
        for (size_t i = 0; i < list.size();)
            if (all || list[i]->finished()) list.erase(list.begin() + (ptrdiff_t)i);
            else i++;
    };
    for (auto& v : A.dying_views)
        if (all || v->player->finished()) v->player->close();
    A.dying_views.erase(std::remove_if(A.dying_views.begin(), A.dying_views.end(), [](auto& v) { return !v->player->opened(); }),
                        A.dying_views.end());
    sweep(A.dying_ptz);
    sweep(A.dying_watches);
}

static void start(CamView& v) {
    Camera* c = cam_by_id(v.id);
    if (!c || c->pw_missing) return;  // started once the keyring has answered
    // a camera allows few connections: the previous one has to be gone
    for (auto& d : A.dying_views)
        if (d->id == v.id) d->player->close();
    v.player->open(*c, A.store.set, v.hidden || A.grid || A.store.set.start_sd);
}

// The stream goes on when a camera disappears from the screen or comes back; at most its
// quality changes.
static void set_hidden(CamView& v, bool on) {
    v.hidden = on;
    v.player->set_hidden(on);
    if (on) {
        v.player->set_recording(false, "", "");
        v.drop_picture();
    } else {
        AVFrame* raw = nullptr;
        AVFrame* old = v.player->fetch_frame(&raw);  // left over from before
        av_frame_free(&old);
        av_frame_free(&raw);
    }
    const bool sd = on || A.grid || A.store.set.start_sd;
    if (v.player->opened() && v.player->quality_sd() != sd) v.player->set_quality(sd);
}

static int page_start() { return std::max(A.cur, 0) / kPerPage * kPerPage; }
static int page_count() { return std::min((int)A.store.cams.size() - page_start(), kPerPage); }

void sync_views() {
    std::vector<std::string> want;
    if (A.grid)
        for (int i = 0; i < page_count(); i++) want.push_back(A.store.cams[(size_t)(page_start() + i)].id);
    else if (const Camera* c = cur_cam()) want.push_back(c->id);

    // Cameras whose detection reports something keep a small stream while they are not displayed.
    const size_t displayed = want.size();
    for (auto& c : A.store.cams)
        if (detects_hidden(c) && std::find(want.begin(), want.end(), c.id) == want.end()) want.push_back(c.id);

    for (size_t i = 0; i < A.views.size();) {
        if (std::find(want.begin(), want.end(), A.views[i]->id) == want.end()) {
            retire(std::move(A.views[i]));
            A.views.erase(A.views.begin() + (ptrdiff_t)i);
        } else {
            i++;
        }
    }
    for (size_t i = 0; i < want.size(); i++) {
        const std::string& id = want[i];
        const bool hidden = i >= displayed;
        if (CamView* v = view_of(id)) {
            if (v->hidden != hidden) set_hidden(*v, hidden);
            continue;
        }
        auto v = std::make_unique<CamView>();
        v->id = id;
        v->hidden = hidden;
        v->player = std::make_unique<Player>(A.ev_wake);
        v->player->set_hidden(hidden);
        A.views.push_back(std::move(v));
    }
    static CamView* idle = [] {
        auto* v = new CamView;
        v->player = std::make_unique<Player>(A.ev_wake);
        return v;
    }();
    const Camera* c = cur_cam();
    A.v = c ? view_of(c->id) : nullptr;
    if (!A.v) A.v = idle;
    for (auto& v : A.views) {
        v->player->set_failover(!A.grid && !v->hidden);
        v->player->set_audio(v.get() == A.v);
        v->player->set_muted(A.muted);
        if (!v->player->opened()) start(*v);
        else if (A.grid && !v->player->quality_sd()) v->player->set_quality(true);
    }
    sync_detect();
}

static std::string g_ptz_cam;  // camera the pan/tilt connection belongs to

static void sync_ptz(bool force) {
    const Camera* c = cur_cam();
    const std::string id = c && !c->pw_missing ? c->id : "";
    if (A.ptz && !force && id == g_ptz_cam) return;
    if (A.ptz) {
        A.ptz->request_close();
        A.dying_ptz.push_back(std::move(A.ptz));
    }
    A.ptz = std::make_unique<Ptz>();
    g_ptz_cam = id;
    if (!id.empty()) A.ptz->open(*c);
}

void reset_zoom() {
    A.zoom = 1;
    A.zoom_cx = A.zoom_cy = 0.5f;
    A.panning = A.follow_out = false;
}

void stop_ptz_motion() {
    if ((A.sent_x != 0 || A.sent_y != 0) && A.ptz) A.ptz->move(0, 0);
    A.sent_x = A.sent_y = 0;
}

void open_camera(int idx) {
    if (idx < 0 || idx >= (int)A.store.cams.size()) return;
    save_look_if_dirty();
    stop_ptz_motion();
    if (idx != A.cur) {
        reset_zoom();
        A.follow = false;
        A.line_tool = 0;
        A.compare = false;
        A.preset_dlg = App::PresetDlg::None;
    }
    A.cur = idx;
    if (A.store.set.last_camera != idx) {
        A.store.set.last_camera = idx;
        A.store.save();
    }
    sync_views();
    sync_ptz(false);
    // at startup the stream is opened before the window exists
    if (A.win) {
        set_window_title(A.store.cams[(size_t)idx].name + " – " APP_NAME);
        if (A.mini) mini_fit();
    }
}

void reopen_camera(const std::string& id) {
    for (size_t i = 0; i < A.views.size(); i++)
        if (A.views[i]->id == id) {
            if (A.v == A.views[i].get()) A.v = nullptr;
            retire(std::move(A.views[i]));
            A.views.erase(A.views.begin() + (ptrdiff_t)i);
            break;
        }
    sync_views();
    if (const Camera* c = cur_cam(); c && c->id == id) {
        stop_ptz_motion();
        sync_ptz(true);
        if (A.win) set_window_title(c->name + " – " APP_NAME);
    }
}

void close_camera() {
    save_look_if_dirty();
    stop_ptz_motion();
    A.cur = -1;
    A.grid = A.grid_return = A.show_image = false;
    A.line_tool = 0;
    reset_zoom();
    sync_views();
    sync_ptz(false);
    if (A.win) set_window_title(APP_NAME);
}

// --------------------------------------------------------------------- grid

void set_grid(bool on) {
    if (on == A.grid) return;
    if (on && A.store.cams.size() < 2) {
        notify(tr("The grid needs at least two cameras."));
        return;
    }
    save_look_if_dirty();
    if (on && A.mini) set_mini(false);
    A.grid = on;
    A.grid_return = false;
    A.show_image = false;
    A.line_tool = 0;
    A.loupe_hold = A.follow = false;
    reset_zoom();
    if (A.cur < 0) A.cur = 0;
    sync_views();
    sync_ptz(false);
    const bool sd = A.store.set.start_sd;
    if (!on && A.v->player->opened() && A.v->player->quality_sd() != sd) A.v->player->set_quality(sd);
}

void open_from_grid(int idx) {
    if (!A.grid || idx < 0) return;
    A.grid = false;
    A.grid_return = true;
    open_camera(idx);
    if (A.v->player->opened()) A.v->player->set_quality(false);
}

static SDL_FRect grid_cell(int i) {
    int ww, wh;
    SDL_GetWindowSize(A.win, &ww, &wh);
    const int n = std::max(page_count(), 1);
    int cols = n <= 1 ? 1 : n <= 4 ? 2 : 3, rows = (n + cols - 1) / cols;
    if (wh > ww) std::swap(cols, rows);
    if (cols * rows < n) rows = (n + cols - 1) / cols;
    const float gap = px(4), w = (ww - gap * (cols - 1)) / cols, h = (wh - gap * (rows - 1)) / rows;
    return {std::floor((i % cols) * (w + gap)), std::floor((i / cols) * (h + gap)), std::ceil(w), std::ceil(h)};
}

int grid_cam_at(float x, float y) {
    for (int i = 0; i < page_count(); i++) {
        const SDL_FRect r = grid_cell(i);
        if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) return page_start() + i;
    }
    return -1;
}

// ----------------------------------------------------------------- pictures

static void yuv_mode(bool full) {
    const SDL_YUV_CONVERSION_MODE m = full ? SDL_YUV_CONVERSION_JPEG : SDL_YUV_CONVERSION_AUTOMATIC;
    if (SDL_GetYUVConversionMode() == m) return;
    // The mode is global. OpenGL remembers it per texture, other renderers read it while drawing.
    SDL_RenderFlush(A.ren);
    SDL_SetYUVConversionMode(m);
}

static void upload(CamView& v, AVFrame* f) {
    const bool full = f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG;
    // NV12 (hardware decoders) goes to the GPU as it is, everything else as planar YUV
    const Uint32 fmt = f->format == AV_PIX_FMT_NV12 ? SDL_PIXELFORMAT_NV12 : SDL_PIXELFORMAT_IYUV;
    yuv_mode(full);
    if (!v.tex || v.tex_w != f->width || v.tex_h != f->height || v.tex_full != full || v.tex_fmt != fmt) {
        if (v.tex) SDL_DestroyTexture(v.tex);
        v.tex = SDL_CreateTexture(A.ren, fmt, SDL_TEXTUREACCESS_STREAMING, f->width, f->height);
        const bool shape = v.tex_w != f->width || v.tex_h != f->height;
        v.tex_w = f->width;
        v.tex_h = f->height;
        v.tex_full = full;
        v.tex_fmt = fmt;
        if (!v.tex) {
            logf("texture: %s", SDL_GetError());
            v.tex_w = v.tex_h = 0;
            return;
        }
        if (shape && &v == A.v && A.mini) mini_fit();
    }
    if (fmt == SDL_PIXELFORMAT_NV12) {
        SDL_UpdateNVTexture(v.tex, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1]);
        return;
    }
    if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) {
        SDL_UpdateYUVTexture(v.tex, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1], f->data[2], f->linesize[2]);
        return;
    }
    v.sws = sws_getCachedContext(v.sws, f->width, f->height, (AVPixelFormat)f->format, f->width, f->height, AV_PIX_FMT_YUV420P,
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!v.sws) return;
    if (!v.conv || v.conv->width != f->width || v.conv->height != f->height) {
        av_frame_free(&v.conv);
        v.conv = av_frame_alloc();
        v.conv->format = AV_PIX_FMT_YUV420P;
        v.conv->width = f->width;
        v.conv->height = f->height;
        if (av_frame_get_buffer(v.conv, 0) < 0) {
            av_frame_free(&v.conv);
            return;
        }
    }
    sws_scale(v.sws, f->data, f->linesize, 0, f->height, v.conv->data, v.conv->linesize);
    SDL_UpdateYUVTexture(v.tex, nullptr, v.conv->data[0], v.conv->linesize[0], v.conv->data[1], v.conv->linesize[1],
                         v.conv->data[2], v.conv->linesize[2]);
}

bool fetch_pictures() {
    bool any = false;
    for (auto& v : A.views) {
        if (v->hidden) continue;
        AVFrame* raw = nullptr;
        AVFrame* f = v->player->fetch_frame(&raw);
        if (!f) continue;
        upload(*v, f);
        av_frame_free(&v->shown);
        av_frame_free(&v->raw);
        v->shown = f;
        v->raw = raw;
        any = true;
    }
    return any;
}

AVFrame* snapshot_frame() {
    const Camera* c = cur_cam();
    if (!c || !A.v->shown) return nullptr;
    const AVFrame* src = A.v->shown;
    if (!A.store.set.photo_look) return av_frame_clone(A.v->raw ? A.v->raw : src);
    if (!c->look.geometry()) return av_frame_clone(src);
    AVFrame* tmp = nullptr;
    if (src->format != AV_PIX_FMT_YUV420P && src->format != AV_PIX_FMT_YUVJ420P) {
        tmp = av_frame_alloc();
        tmp->format = AV_PIX_FMT_YUV420P;
        tmp->width = src->width;
        tmp->height = src->height;
        SwsContext* s = sws_getContext(src->width, src->height, (AVPixelFormat)src->format, src->width, src->height, AV_PIX_FMT_YUV420P,
                                       SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (s && av_frame_get_buffer(tmp, 0) >= 0) {
            sws_scale(s, src->data, src->linesize, 0, src->height, tmp->data, tmp->linesize);
            tmp->color_range = src->color_range;
            src = tmp;
        }
        sws_freeContext(s);
    }
    AVFrame* out = render_geometry(src, c->look);
    if (!out) out = av_frame_clone(A.v->shown);
    av_frame_free(&tmp);
    return out;
}

// ------------------------------------------------------ layout and drawing

const Look& shown_look() {
    static const Look neutral;
    const Camera* c = cur_cam();
    return c && !A.compare ? c->look : neutral;
}

// largest rectangle with the picture's shape in the middle of an area
static SDL_FRect fit(const CamView& v, const Look& l, SDL_FRect a) {
    if (!v.tex_w || !v.tex_h) return a;
    int w, h;
    look_size(l, v.tex_w, v.tex_h, w, h);
    const double s = std::min((double)a.w / w, (double)a.h / h);
    const float rw = (float)std::round(w * s), rh = (float)std::round(h * s);
    return {a.x + std::round((a.w - rw) * 0.5f), a.y + std::round((a.h - rh) * 0.5f), rw, rh};
}

// Where the picture sits in the window (window coordinates, the same as ImGui's and the mouse's).
SDL_FRect video_rect() {
    int ww, wh;
    SDL_GetWindowSize(A.win, &ww, &wh);
    return fit(*A.v, shown_look(), {0, 0, std::max(50.0f, ww - image_panel_width()), (float)wh});
}

PicMap current_map() {
    const SDL_FRect r = video_rect();
    return map_picture(shown_look(), A.v->tex_w, A.v->tex_h, r.x, r.y, r.w, r.h, A.zoom, A.zoom_cx, A.zoom_cy);
}

bool zoomed() { return A.zoom > 1.001f; }

// keeps the visible part inside the picture
void clamp_zoom() {
    A.zoom = std::clamp(A.zoom, 1.0f, kZoomMax);
    const float half = 0.5f / A.zoom;
    A.zoom_cx = std::clamp(A.zoom_cx, half, 1 - half);
    A.zoom_cy = std::clamp(A.zoom_cy, half, 1 - half);
}

// Position on the shown picture (0..1, after straightening) under a window position; false if
// it is not on the picture.
bool picture_at(float x, float y, float& u, float& v) {
    if (!A.v->tex || A.grid) return false;
    const SDL_FRect r = video_rect();
    if (r.w < 1 || r.h < 1 || x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return false;
    u = A.zoom_cx + ((x - r.x) / r.w - 0.5f) / A.zoom;
    v = A.zoom_cy + ((y - r.y) / r.h - 0.5f) / A.zoom;
    return true;
}

// Zooms so that the point under (x, y) stays where it is; outside the picture around the middle.
void zoom_to(float z, float x, float y) {
    if (!A.v->tex || A.grid) return;
    z = std::clamp(z, 1.0f, kZoomMax);
    A.follow = A.follow_out = false;  // the user takes over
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
void pan_by(float dx, float dy) {
    const SDL_FRect r = video_rect();
    if (r.w < 1 || r.h < 1) return;
    A.follow = A.follow_out = false;
    A.zoom_cx -= dx / r.w / A.zoom;
    A.zoom_cy -= dy / r.h / A.zoom;
    clamp_zoom();
}

// Draws one picture. Straightened or zoomed pictures are a rotated rectangle that is clipped to
// the picture area: the texture coordinates stay within 0..1, which SDL insists on.
static void draw(const CamView& v, const Look& l, const SDL_FRect& r, float zoom, float cx, float cy) {
    if (!v.tex) return;
    yuv_mode(v.tex_full);
    if (!l.geometry() && zoom <= 1.001f) {
        SDL_RenderCopyF(A.ren, v.tex, nullptr, &r);
        return;
    }
    const PicMap m = map_picture(l, v.tex_w, v.tex_h, r.x, r.y, r.w, r.h, zoom, cx, cy);
    SDL_Vertex vx[4];
    static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; i++) {
        vx[i].color = {255, 255, 255, 255};
        vx[i].tex_coord = {uv[i][0], uv[i][1]};
        m.to_window(uv[i][0], uv[i][1], vx[i].position.x, vx[i].position.y);
    }
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    const SDL_Rect clip = {(int)r.x, (int)r.y, (int)std::ceil(r.w), (int)std::ceil(r.h)};
    SDL_RenderSetClipRect(A.ren, &clip);
    if (SDL_RenderGeometry(A.ren, v.tex, vx, 4, idx, 6) != 0) SDL_RenderCopyF(A.ren, v.tex, nullptr, &r);
    SDL_RenderSetClipRect(A.ren, nullptr);
}

void draw_views() {
    if (!A.grid) {
        if (A.v->tex) draw(*A.v, shown_look(), video_rect(), A.zoom, A.zoom_cx, A.zoom_cy);
        return;
    }
    for (int i = 0; i < page_count(); i++) {
        const Camera& c = A.store.cams[(size_t)(page_start() + i)];
        if (const CamView* v = view_of(c.id)) draw(*v, c.look, fit(*v, c.look, grid_cell(i)), 1, 0.5f, 0.5f);
    }
}

bool view_map(const CamView& v, PicMap& m, SDL_FRect& r) {
    if (!A.grid) {
        if (&v != A.v) return false;
        r = video_rect();
        m = current_map();
        return true;
    }
    for (int i = 0; i < page_count(); i++) {
        const Camera& c = A.store.cams[(size_t)(page_start() + i)];
        if (c.id != v.id) continue;
        r = fit(v, c.look, grid_cell(i));
        m = map_picture(c.look, v.tex_w, v.tex_h, r.x, r.y, r.w, r.h, 1, 0.5f, 0.5f);
        return true;
    }
    return false;
}

// Names, states and the selection frame of the tiles.
void ui_grid(float alpha) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont *fb = ui::font_bold, *fr = ui::font_body;
    const float fs = fb->FontSize * 0.92f, h = px(26);
    for (int i = 0; i < page_count(); i++) {
        const int idx = page_start() + i;
        const Camera& c = A.store.cams[(size_t)idx];
        CamView* v = view_of(c.id);
        if (!v) continue;
        const SDL_FRect r = grid_cell(i);
        const ImVec2 a(r.x, r.y), b(r.x + r.w, r.y + r.h);
        dl->PushClipRect(a, b, true);
        const bool live = v->player->live();
        if (!live) {
            dl->AddRectFilled(a, b, v->tex ? IM_COL32(0, 0, 0, 150) : rgba(ui::kPanel));
            const std::string err = secrets_error(c.id);
            const std::string st = !err.empty() ? err : c.pw_missing ? tr("Waiting for the keyring…") : v->player->status();
            const float wrap = r.w - px(40);
            const ImVec2 ts = fr->CalcTextSizeA(fs, FLT_MAX, wrap, st.c_str());
            dl->AddText(fr, fs, ImVec2(r.x + (r.w - ts.x) * 0.5f, r.y + (r.h - ts.y) * 0.5f), rgba(ui::kMuted), st.c_str(), nullptr, wrap);
        }
        // name chip; stays visible, so that the tiles can be told apart
        MotionWatch* w = watch_of(c.id);
        const bool rec = v->player->recording_wanted() || (w && w->recording()), motion = w && w->active();
        const float marks = (rec ? px(16) : 0) + (motion ? px(20) : 0);
        const float tw = std::min(fb->CalcTextSizeA(fs, FLT_MAX, 0, c.name.c_str()).x, std::max(0.0f, r.w - px(70) - marks));
        const ImVec2 p(r.x + px(8), r.y + px(8)), q(p.x + tw + px(34) + marks, p.y + h);
        dl->AddRectFilled(p, q, rgba(ui::kOverlay, 0.9f), h * 0.5f);
        dl->AddCircleFilled(ImVec2(p.x + px(13), p.y + h * 0.5f), px(4), rgba(live ? ui::kOk : ui::kWarn), 16);
        dl->PushClipRect(p, ImVec2(p.x + px(24) + tw, q.y), true);
        dl->AddText(fb, fs, ImVec2(p.x + px(23), p.y + (h - fs) * 0.5f), rgba(ui::kText), c.name.c_str());
        dl->PopClipRect();
        float x = p.x + px(30) + tw;
        if (rec) {
            dl->AddCircleFilled(ImVec2(x + px(5), p.y + h * 0.5f), px(5), IM_COL32(240, 60, 60, 255), 16);
            x += px(16);
        }
        if (motion) {
            ui::draw_icon(dl, ui::Icon::Motion, ImVec2(x + px(8), p.y + h * 0.5f), px(15), rgba(ui::kWarn));
            ui::redraw_in(500);
        }
        if (motion) dl->AddRect(ImVec2(a.x + px(1), a.y + px(1)), ImVec2(b.x - px(1), b.y - px(1)), rgba(ui::kWarn), 0, 0, px(2));
        if (idx == A.cur) dl->AddRect(ImVec2(a.x + px(1.5f), a.y + px(1.5f)), ImVec2(b.x - px(1.5f), b.y - px(1.5f)), rgba(ui::kAccent), 0, 0, px(3));
        dl->PopClipRect();
    }
    const int pages = ((int)A.store.cams.size() + kPerPage - 1) / kPerPage;
    if (pages > 1 && alpha > 0.01f) {
        char t[64];
        snprintf(t, sizeof t, "%s %d / %d", tr("Page"), page_start() / kPerPage + 1, pages);
        const ImVec2 ts = fb->CalcTextSizeA(fs, FLT_MAX, 0, t), d = ImGui::GetIO().DisplaySize;
        const ImVec2 p(d.x - ts.x - px(36), px(8));
        dl->AddRectFilled(p, ImVec2(p.x + ts.x + px(28), p.y + h), rgba(ui::kOverlay, alpha), h * 0.5f);
        dl->AddText(fb, fs, ImVec2(p.x + px(14), p.y + (h - fs) * 0.5f), rgba(ui::kText, alpha), t);
    }
}
