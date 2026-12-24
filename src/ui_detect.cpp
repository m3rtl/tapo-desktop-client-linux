// Tapo Desktop Client – people and animals in the picture: frames, automatic zoom, messages
#include "app_state.h"

#include <algorithm>
#include <cmath>
#include <dirent.h>
#include <map>
#include <unistd.h>

static std::string preview_dir() { return cache_dir(A.store) + "/preview"; }

// Pictures of messages are only needed while the desktop shows them.
static void clear_previews() {
    const std::string dir = preview_dir();
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.compare(0, 8, "message-") == 0 && n.size() > 4 && n.compare(n.size() - 4, 4, ".jpg") == 0) unlink((dir + "/" + n).c_str());
    }
    closedir(d);
}

bool detects(const Camera& c) { return c.detect && (c.detect_people || c.detect_animals); }

// Needs a stream although the camera is not displayed?
bool detects_hidden(const Camera& c) { return detects(c) && (c.motion_notify || c.motion_record) && !c.pw_missing; }

void sync_detect() {
    for (auto& id : A.detect.cameras()) {
        const Camera* c = cam_by_id(id);
        if (!c || !detects(*c) || !view_of(id)) A.detect.remove(id);
    }
    for (auto& v : A.views) {
        const Camera* c = cam_by_id(v->id);
        if (!c || !detects(*c)) {
            v->player->set_detect(nullptr);
            continue;
        }
        DetectConfig d;
        d.things = (c->detect_people ? kPersonBit : 0) | (c->detect_animals ? kAnimalBits : 0);
        d.sensitivity = A.store.set.detect_level;
        d.small = c->detect_small;
        d.look = c->look;
        d.shown = !v->hidden;
        if (c->motion_notify && A.store.set.notice_picture) d.preview = preview_dir() + "/message-" + c->id;
        A.detect.set(c->id, d);
        v->player->set_detect(&A.detect);
    }
}

void toggle_detect() {
    Camera* c = cur_cam();
    if (!c) return;
    c->detect = !c->detect;
    if (c->detect && !c->detect_people && !c->detect_animals) c->detect_people = c->detect_animals = true;
    if (!c->detect) A.follow = false;
    if (!A.store.save()) notify(tr("Could not save ") + A.store.path);
    sync_views();
    if (!c->detect) notify(tr("Detection off"));
    else if (c->detect_only && (c->motion_notify || c->motion_record))
        notify(tr("Detection on – notifications and clips now only for people and animals"));
    else notify(tr("Detection on: people and animals get a frame"));
}

std::string things_label(unsigned bits) {
    std::string r;
    for (int t = 0; t < (int)Thing::Count; t++)
        if (bits & thing_bit((Thing)t)) r += (r.empty() ? "" : ", ") + trs(thing_name((Thing)t));
    return r;
}

// ------------------------------------------------------------------- frames

namespace {
struct Shown {
    Box box;
    Uint32 last = 0;
};
std::map<std::pair<std::string, int>, Shown> g_shown;  // eased frames, so that they glide with the picture
}  // namespace

static void draw_frames(const CamView& v, const PicMap& m, const SDL_FRect& r, bool small) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const Uint32 now = SDL_GetTicks();
    dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), true);
    for (const Seen& s : A.detect.seen(v.id)) {
        Shown& e = g_shown[{v.id, s.id}];
        const float dt = (float)(now - e.last) / 1000;
        const float k = !e.last || dt > 0.5f ? 1 : 1 - std::exp(-dt * 18);
        e.last = now;
        e.box.x0 += (s.box.x0 - e.box.x0) * k;
        e.box.y0 += (s.box.y0 - e.box.y0) * k;
        e.box.x1 += (s.box.x1 - e.box.x1) * k;
        e.box.y1 += (s.box.y1 - e.box.y1) * k;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int i = 0; i < 4; i++) {  // the picture may be turned
            float x, y;
            m.to_window(i & 1 ? e.box.x1 : e.box.x0, i & 2 ? e.box.y1 : e.box.y0, x, y);
            x0 = std::min(x0, x);
            y0 = std::min(y0, y);
            x1 = std::max(x1, x);
            y1 = std::max(y1, y);
        }
        const bool person = s.what == Thing::Person;
        const ImVec4 col = person ? ui::kAccentHover : ui::kWarn;
        // corners instead of a full frame: they hide less
        const float len = std::max(px(6), std::min(std::min(x1 - x0, y1 - y0) * 0.22f, px(26)));
        for (int pass = 0; pass < 2; pass++) {
            const ImU32 c = pass ? rgba(col, s.active ? 1.0f : 0.75f) : IM_COL32(0, 0, 0, 120);
            const float th = pass ? px(2) : px(4);
            for (int i = 0; i < 4; i++) {
                const float cx = i & 1 ? x1 : x0, cy = i & 2 ? y1 : y0, sx = i & 1 ? -len : len, sy = i & 2 ? -len : len;
                const ImVec2 p[3] = {ImVec2(cx + sx, cy), ImVec2(cx, cy), ImVec2(cx, cy + sy)};
                dl->AddPolyline(p, 3, c, 0, th);
            }
        }
        if (small) continue;
        ImFont* f = ui::font_bold;
        const float fs = f->FontSize * 0.84f, h = fs + px(7);
        char t[64];
        snprintf(t, sizeof t, "%s %.0f %%", tr(thing_name(s.what)), s.score * 100);
        const float w = f->CalcTextSizeA(fs, FLT_MAX, 0, t).x + px(28);
        const float lx = std::clamp(x0, r.x, std::max(r.x, r.x + r.w - w)), ly = y0 - h - px(4) < r.y ? std::max(y0, r.y) + px(4) : y0 - h - px(4);
        dl->AddRectFilled(ImVec2(lx, ly), ImVec2(lx + w, ly + h), rgba(ui::kOverlay, 0.92f), h * 0.5f);
        ui::draw_icon(dl, person ? ui::Icon::Person : ui::Icon::Paw, ImVec2(lx + px(12), ly + h * 0.5f), px(13), rgba(col));
        dl->AddText(f, fs, ImVec2(lx + px(21), ly + (h - fs) * 0.5f), rgba(ui::kText), t);
    }
    dl->PopClipRect();
    for (auto i = g_shown.begin(); i != g_shown.end();) i = now - i->second.last > 3000 ? g_shown.erase(i) : std::next(i);
}

void ui_detect() {
    if (!A.store.set.detect_boxes || any_dialog()) return;
    for (auto& v : A.views) {
        PicMap m;
        SDL_FRect r;
        if (!v->hidden && v->tex && v->player->live() && view_map(*v, m, r)) draw_frames(*v, m, r, A.grid || A.mini);
    }
}

// ---------------------------------------------------------- automatic zoom

void toggle_follow() {
    Camera* c = cur_cam();
    if (!c || A.grid) return;
    A.follow = !A.follow;
    if (A.follow && !detects(*c)) toggle_detect();
    notify(A.follow ? tr("Automatic zoom on: the picture follows people and animals") : tr("Automatic zoom off"));
    if (!A.follow) A.follow_out = true;
}

// Zooms gently to everything that was recognised, and out again when nothing is left.
void follow_update(float dt) {
    if ((!A.follow && !A.follow_out) || A.grid || !A.v->tex_w) return;
    const Camera* c = cur_cam();
    if (!c || A.panning || A.line_tool) return;
    static float tz = 1, tx = 0.5f, ty = 0.5f;
    static Uint32 last = 0;
    const Uint32 now = SDL_GetTicks();
    int w, h;
    look_size(c->look, A.v->tex_w, A.v->tex_h, w, h);
    const PicMap m = map_picture(c->look, A.v->tex_w, A.v->tex_h, 0, 0, (float)w, (float)h, 1, 0.5f, 0.5f);
    float x0 = 1, y0 = 1, x1 = 0, y1 = 0;
    const std::vector<Seen> seen = A.follow ? A.detect.seen(c->id) : std::vector<Seen>();
    const bool moving = std::any_of(seen.begin(), seen.end(), [](const Seen& s) { return s.active; });
    for (const Seen& s : seen) {
        if (moving && !s.active) continue;  // the moving ones are more interesting than the sleeping dog
        for (int i = 0; i < 4; i++) {
            float x, y;
            m.to_window(i & 1 ? s.box.x1 : s.box.x0, i & 2 ? s.box.y1 : s.box.y0, x, y);
            x0 = std::min(x0, x / (float)w);
            x1 = std::max(x1, x / (float)w);
            y0 = std::min(y0, y / (float)h);
            y1 = std::max(y1, y / (float)h);
        }
    }
    if (x1 > x0 && y1 > y0) {
        last = now;
        const float z = std::clamp(0.78f / std::max(x1 - x0, y1 - y0), 1.0f, 4.0f);
        // small changes of the size would make the picture pump
        if (std::fabs(z / tz - 1) > 0.18f) tz = z;
        tx = (x0 + x1) * 0.5f;
        ty = (y0 + y1) * 0.5f;
    } else if (!A.follow || now - last > 2500) {
        tz = 1;
        tx = ty = 0.5f;
    }
    const float k = 1 - std::exp(-std::min(dt, 0.1f) * 2.6f);
    A.zoom += (tz - A.zoom) * k;
    A.zoom_cx += (tx - A.zoom_cx) * k;
    A.zoom_cy += (ty - A.zoom_cy) * k;
    if (tz == 1 && A.zoom < 1.01f) {
        A.zoom = 1;
        A.follow_out = false;
    }
    clamp_zoom();
    const float goal_x = std::clamp(tx, 0.5f / tz, 1 - 0.5f / tz), goal_y = std::clamp(ty, 0.5f / tz, 1 - 0.5f / tz);
    if (std::fabs(A.zoom - tz) > 0.005f * tz || (tz > 1 && (std::fabs(A.zoom_cx - goal_x) > 0.002f || std::fabs(A.zoom_cy - goal_y) > 0.002f)))
        ui::redraw_in(0);
}

// ----------------------------------------------------------------- messages

bool quiet_now() {
    const Settings& s = A.store.set;
    if (!s.quiet || s.quiet_from == s.quiet_to) return false;
    const time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    return s.quiet_from < s.quiet_to ? tm.tm_hour >= s.quiet_from && tm.tm_hour < s.quiet_to
                                     : tm.tm_hour >= s.quiet_from || tm.tm_hour < s.quiet_to;
}

// One message per camera and kind within the configured time.
static void notice(const Camera& c, bool thing, const std::string& what, const std::string& image) {
    if (!c.motion_notify || quiet_now()) return;
    const std::string key = c.id + (thing ? "/thing" : "/motion");
    const Uint32 now = SDL_GetTicks();
    auto last = std::find_if(A.last_notice.begin(), A.last_notice.end(), [&](auto& n) { return n.first == key; });
    if (last != A.last_notice.end() && now - last->second < (Uint32)A.store.set.motion_gap * 1000) return;
    if (last == A.last_notice.end()) A.last_notice.push_back({key, now});
    else last->second = now;
    const time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char ts[16];
    strftime(ts, sizeof ts, "%H:%M:%S", &tm);
    A.notifier.send(c.name, what + ts, c.id, image);
}

bool only_things(const Camera& c) {
    // If the detection gets no pictures, the camera's own motion messages have to do.
    return detects(c) && c.detect_only && A.detect.watching(c.id);
}

void detect_poll() {
    for (auto& w : A.watches) {
        const Camera* c = cam_by_id(w->cam_id());
        if (!c) continue;
        const bool only = only_things(*c);
        w->set_clip_on_motion(!only);
        if (const unsigned a = A.detect.active(c->id)) w->clip(a);
        if (w->take_event() && !only) notice(*c, false, tr("Motion detected at "), "");
    }
    DetectEvent e;
    while (A.detect.take_event(e))
        if (const Camera* c = cam_by_id(e.cam)) notice(*c, true, trs(thing_name(e.what)) + tr(" detected at "), e.preview);
}

void detect_start() {
    clear_previews();
    A.detect.start(A.ev_wake);
}

void detect_shutdown() {
    A.detect.stop();
    clear_previews();
}
