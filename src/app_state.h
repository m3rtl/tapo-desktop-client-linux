// Tapo Desktop Client – state of the user interface, shared by its source files
#pragma once
#include "app.h"
#include "detect.h"
#include "desktop.h"
#include "i18n.h"
#include "motion.h"
#include "onvif.h"
#include "player.h"
#include "ui_kit.h"
#include "updater.h"

#include <SDL.h>

#include "imgui.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using ui::px;

struct SwsContext;

// One camera on screen: its stream and its latest picture.
struct CamView {
    std::string id;  // Camera::id, empty for the placeholder without a camera
    std::unique_ptr<Player> player;
    SDL_Texture* tex = nullptr;
    int tex_w = 0, tex_h = 0;
    bool tex_full = false;
    Uint32 tex_fmt = 0;
    AVFrame* shown = nullptr;  // last displayed picture (for snapshots)
    AVFrame* raw = nullptr;    // the same without filters, if there are any
    SwsContext* sws = nullptr;
    AVFrame* conv = nullptr;
    std::string last_status;
    Uint32 rec_start = 0;
    bool hidden = false;  // not on screen: only feeds the detection and the clips

    ~CamView();
    void drop_picture();
};

enum SettingsTab { kTabGeneral, kTabVideo, kTabControl, kTabDetect, kTabUpdates, kTabAbout, kTabCount };

struct App {
    Store store;
    bool running = true;

    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    Uint32 ev_wake = 0;

    // cameras on screen
    std::vector<std::unique_ptr<CamView>> views, dying_views;
    CamView* v = nullptr;  // the selected camera, never nullptr
    std::unique_ptr<Ptz> ptz;  // follows the selected camera, never nullptr
    std::vector<std::unique_ptr<Ptz>> dying_ptz;
    int cur = -1;
    bool grid = false, grid_return = false;  // grid_return: Esc leads back to the grid
    bool fullscreen = false;
    bool muted = false;

    // mini window
    bool mini = false;
    SDL_Rect mini_restore{};
    bool mini_restore_max = false;
    int mini_border = 0;  // height of the title bar
    int mini_drag = 0;  // 1 = move, 2..5 = corner
    int mini_mx = 0, mini_my = 0;
    SDL_Rect mini_start{};
    float ui_scale = 1;

    bool show_cams = false, show_settings = false, show_help = false, show_ptz = true, show_info = false;
    bool show_gallery = false;
    int settings_tab = 0;
    bool edit_open = false, edit_tried = false, edit_show_pw = false;
    int edit_idx = -1;
    Camera edit;
    int confirm_remove = -1;
    Settings set_edit;
    struct MotionEdit {
        bool notify, record, detect, people, animals, small, only;
    };
    std::vector<MotionEdit> motion_edit;  // per camera while the settings are open

    // positions: dialog for a name or a confirmation
    enum class PresetDlg { None, Save, Rename, Overwrite, Remove } preset_dlg = PresetDlg::None;
    std::string preset_token, preset_name;

    // picture panel
    bool show_image = false;
    bool compare = false;    // "show original" is held
    bool look_dirty = false;  // changed, not saved yet
    int line_tool = 0;       // 0 off, 1 waiting for a line, 2 drawing
    float line_x0 = 0, line_y0 = 0, line_x1 = 0, line_y1 = 0;
    bool show_guides = false;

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
    float pad_x = 0, pad_y = 0, sent_x = 0, sent_y = 0;

    // digital zoom: 1 = whole picture; (zoom_cx, zoom_cy) = middle of the visible part, 0..1
    float zoom = 1, zoom_cx = 0.5f, zoom_cy = 0.5f;
    bool panning = false;      // left mouse button dragging the zoomed picture
    float pan_x = 0, pan_y = 0;  // last mouse position while panning
    bool loupe = false;        // magnifier switched on (L / toolbar)
    bool loupe_hold = false;   // right mouse button held: magnifier while held
    float loupe_zoom = 3;      // magnification of the lens relative to the picture on screen

    // people and animals
    DetectHub detect;
    bool follow = false;      // the zoom follows what was recognised
    bool follow_out = false;  // switched off: still zooming out
    bool autostart_edit = false;

    // motion
    std::vector<std::unique_ptr<MotionWatch>> watches, dying_watches;
    std::vector<std::pair<std::string, Uint32>> last_notice;  // camera id, time
    Notifier notifier;

    bool keyring_offer = false;  // ask whether passwords should move to the keyring

    char** argv = nullptr;
    std::string banner_dismissed;  // update version whose banner was closed
    std::chrono::steady_clock::time_point t0;
    bool first_picture = false;
};
extern App A;

// ----------------------------------------------------------------- main.cpp

void wake();
void show_toast(const std::string& m);
void notify(const std::string& m);
void set_window_title(const std::string& title);
bool any_dialog();
ImU32 rgba(const ImVec4& c, float a = 1.0f);
float toolbar_top();
std::string fmt_duration(Uint32 ms);
bool begin_dialog(const char* title_en, const char* id, bool* open, float w, float h);
bool enter_pressed();
float footer_height();
float footer_begin(int n);
float button_width(const char* label);
bool nav_item(const char* label, bool selected);
extern const ImGuiWindowFlags kOverlayFlags;

inline Camera* cur_cam() { return (A.cur >= 0 && A.cur < (int)A.store.cams.size()) ? &A.store.cams[A.cur] : nullptr; }
Camera* cam_by_id(const std::string& id);

// ---------------------------------------------------------------- views.cpp

CamView* view_of(const std::string& cam_id);
void open_camera(int idx);           // shows (or in the grid: selects) a camera
void reopen_camera(const std::string& cam_id);  // connects again with changed data
void close_camera();
void sync_views();                   // opens and closes streams to match the display mode
void reap(bool all);                 // removes finished streams; all = wait for every one
void set_grid(bool on);
void open_from_grid(int idx);
int grid_cam_at(float x, float y);   // camera index under a window position, -1 = none
bool fetch_pictures();               // new pictures of all views; true if there were any
void draw_views();
void ui_grid(float alpha);
void reset_zoom();
void stop_ptz_motion();
bool zoomed();
void clamp_zoom();
SDL_FRect video_rect();
PicMap current_map();
const Look& shown_look();            // look of the selected camera, neutral while comparing
bool picture_at(float x, float y, float& u, float& v);
void zoom_to(float z, float x, float y);
void pan_by(float dx, float dy);
constexpr float kZoomMax = 8, kLoupeMin = 1.5f, kLoupeMax = 8;
bool view_map(const CamView& v, PicMap& m, SDL_FRect& r);  // where a displayed camera is drawn
AVFrame* snapshot_frame();           // picture to save, as the settings ask for it

// ----------------------------------------------------------------- mini.cpp

void set_mini(bool on);
void mini_fit();                     // follows the picture's aspect ratio
bool mini_mouse(const SDL_Event& e);  // true = handled
void ui_mini(float alpha);

// ------------------------------------------------------------- ui_image.cpp

float image_panel_width();           // 0 when closed
void ui_image();
void ui_line_tool();
bool line_tool_mouse(const SDL_Event& e);
void look_changed();                 // applies the current camera's look to its stream
void save_look_if_dirty();

// --------------------------------------------------------------- gallery.cpp

void open_gallery();
void ui_gallery();
bool gallery_key(SDL_Keycode c);     // true = handled
void gallery_shutdown();

// ------------------------------------------------------------ ui_detect.cpp

bool detects(const Camera& c);         // detection on and something to look for
bool detects_hidden(const Camera& c);  // ... even while the camera is not displayed
void sync_detect();                  // tells the detection about cameras and settings
bool only_things(const Camera& c);     // plain motion does not count at the moment
void toggle_detect();
void toggle_follow();
void follow_update(float dt);        // once per frame
void ui_detect();                    // frames around people and animals
std::string things_label(unsigned bits);
void detect_start();
void detect_poll();                  // messages and clips
void detect_shutdown();

// ------------------------------------------------------------- background.cpp

void sync_watches();                 // starts and stops motion monitoring as configured
MotionWatch* watch_of(const std::string& cam_id);
void background_poll();              // called once per frame: motion, notifications, keyring
void background_shutdown();
void secrets_start();                // reads passwords, offers the keyring once
void secrets_reload(const std::string& cam_id);
void secrets_store(const std::string& cam_id);
void secrets_remove(const std::string& cam_id);
void secrets_use(bool on);           // moves all passwords into / out of the keyring
std::string secrets_error(const std::string& cam_id);  // empty = none
bool keyring_possible();             // allowed for this configuration and installed
