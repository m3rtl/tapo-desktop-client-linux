// Tapo Desktop Client – shared types and helpers
#pragma once
#include "picture.h"

#include <string>
#include <vector>

#define APP_NAME "Tapo Desktop"
#define APP_VERSION "0.5.0"
#define APP_REPO "m3rtl/tapo-desktop-client-linux"  // GitHub owner/name for update checks

struct Camera {
    std::string id;              // random, never changes; keyring, gallery and motion refer to it
    std::string name;
    std::string host;
    std::string user;            // "Camera Account" from the Tapo app
    std::string password;
    int rtsp_port = 554;
    int onvif_port = 2020;
    std::string stream_hd = "stream1";
    std::string stream_sd = "stream2";
    Look look;                   // straightening, mirroring, filters
    bool motion_notify = false;  // desktop notification when the camera reports motion
    bool motion_record = false;  // save a clip when the camera reports motion
    bool detect = false;         // look for people and animals in the picture
    bool detect_people = true, detect_animals = true;
    bool detect_small = true;    // also moving animals that the network cannot name
    bool detect_only = true;     // notifications and clips only for them, not for any motion
    std::vector<std::string> file_names;  // former names used for photos and recordings
    bool in_keyring = false;     // the password is in the keyring, not in the file
    bool pw_missing = false;     // run time only: in_keyring, but not read (yet)
};

struct Settings {
    int last_camera = 0;
    bool start_sd = false;        // start with the low-resolution stream
    bool audio = true;
    bool ptz_invert = false;      // ceiling mount
    float ptz_speed = 0.5f;       // 0.1 .. 1.0 (Shift = full speed)
    int decoder_threads = 2;      // 1 = lowest latency, more = less CPU per core
    std::string transport = "tcp";  // tcp | udp
    float startup_timeout = 8.0f; // seconds until the first picture
    float stall_timeout = 5.0f;   // seconds without data => reconnect
    int failover_after = 2;       // failed attempts before switching HD <-> SD
    std::string media_dir;        // snapshots + recordings
    std::string language = "de";  // de | en
    bool update_check = true;     // look for a new release at startup (at most once a day)
    bool update_auto = true;      // download and install new releases without asking
    long long update_last = 0;    // unix time of the last automatic check
    std::string update_skip;      // version the user chose to skip
    bool hw_decode = false;       // decode on the graphics card (VAAPI) if possible
    bool photo_look = true;       // snapshots with straightening and filters
    bool use_keyring = false;     // keep passwords in the desktop's keyring
    bool keyring_asked = false;   // the question was answered
    int motion_gap = 60;          // seconds between two notifications of one camera
    int clip_pre = 5, clip_post = 15;  // seconds before / after the motion
    int clip_limit_gb = 10;       // storage for motion clips, 0 = no limit
    bool detect_boxes = true;     // frames around recognised people and animals
    int detect_level = 1;         // sensitivity: 0 low, 1 normal, 2 high
    bool notice_picture = true;   // notifications with a picture
    bool quiet = false;           // no notifications between these hours
    int quiet_from = 22, quiet_to = 7;
    int mini_x = -1, mini_y = -1, mini_w = 0;  // mini window
};

struct Store {
    std::vector<Camera> cams;
    Settings set;
    std::string path;
    bool portable = false;
    bool custom_path = false;  // --config
    bool unreadable = false;   // the file exists but cannot be read: never overwrite it
    bool ids_added = false;    // load() created camera ids that are not in the file yet

    void locate(const std::string& explicit_path);
    bool load();
    bool save() const;
};

void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string exe_path();
std::string exe_dir();
std::string default_media_dir();
bool mkdirs(const std::string& path, int mode);
std::string sanitize_filename(const std::string& s);
std::string cache_dir(const Store& st);  // thumbnails; next to the program in portable mode
std::string new_camera_id();
std::string timestamp_now();  // 2026-01-31_12-00-00
