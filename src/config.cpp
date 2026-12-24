// Tapo Desktop Client – configuration storage (INI file, mode 0600)
#include "app.h"

#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <climits>
#include <random>
#include <sys/stat.h>
#include <unistd.h>

void logf(const char* fmt, ...) {
    time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char ts[16];
    strftime(ts, sizeof ts, "%H:%M:%S", &tm);
    fprintf(stderr, "[tapo-desktop %s] ", ts);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

std::string exe_path() {
    char b[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    if (n <= 0) return "tapo-desktop";
    b[n] = 0;
    return b;
}

std::string exe_dir() {
    std::string p = exe_path();
    size_t s = p.rfind('/');
    return s == std::string::npos ? "." : p.substr(0, s);
}

static std::string home_dir() {
    const char* h = getenv("HOME");
    return (h && *h) ? h : "/tmp";
}

bool mkdirs(const std::string& p, int mode) {
    for (size_t i = 1; i <= p.size(); i++) {
        if (i == p.size() || p[i] == '/') {
            std::string part = p.substr(0, i);
            if (mkdir(part.c_str(), mode) != 0 && errno != EEXIST) return false;
        }
    }
    return true;
}

std::string sanitize_filename(const std::string& s) {
    std::string o;
    for (unsigned char c : s) o += (isalnum(c) || c == '-' || c == '_' || c >= 0x80) ? (char)c : '_';
    return o.empty() ? "camera" : o;
}

std::string timestamp_now() {
    time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", &tm);
    return b;
}

std::string new_camera_id() {
    std::random_device rd;
    char b[20];
    snprintf(b, sizeof b, "%08x%04x", (unsigned)rd(), (unsigned)rd() & 0xffffu);
    return b;
}

std::string cache_dir(const Store& st) {
    if (st.portable) return exe_dir() + "/tapo-desktop-cache";
    const char* xc = getenv("XDG_CACHE_HOME");
    return ((xc && *xc) ? std::string(xc) : home_dir() + "/.cache") + "/tapo-desktop";
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string unquote(const std::string& v) {
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') return v.substr(1, v.size() - 2);
    return v;
}

static std::string quote_if_needed(const std::string& v) {
    if (v.empty()) return v;
    if (isspace((unsigned char)v.front()) || isspace((unsigned char)v.back()) || v.front() == '"' ||
        v.back() == '"' || v.front() == '#' || v.front() == ';')
        return "\"" + v + "\"";
    return v;
}

static bool truthy(const std::string& v) {
    std::string l;
    for (char c : v) l += (char)tolower((unsigned char)c);
    return l == "1" || l == "on" || l == "yes" || l == "true";
}

// XDG_VIDEOS_DIR from ~/.config/user-dirs.dirs, fallback ~/Videos
std::string default_media_dir() {
    std::string dir = home_dir() + "/Videos";
    const char* xc = getenv("XDG_CONFIG_HOME");
    std::string f = (xc && *xc) ? std::string(xc) + "/user-dirs.dirs" : home_dir() + "/.config/user-dirs.dirs";
    if (FILE* fp = fopen(f.c_str(), "r")) {
        char line[1024];
        while (fgets(line, sizeof line, fp)) {
            std::string s = trim(line);
            if (s.rfind("XDG_VIDEOS_DIR=", 0) != 0) continue;
            std::string v = unquote(s.substr(15));
            if (v.rfind("$HOME", 0) == 0) v = home_dir() + v.substr(5);
            if (!v.empty() && v[0] == '/') dir = v;
        }
        fclose(fp);
    }
    return dir + "/Tapo Desktop";
}

struct LookInt {
    const char* key;
    int Look::*field;
};
static const LookInt kLookInts[] = {
    {"brightness", &Look::brightness}, {"contrast", &Look::contrast}, {"shadows", &Look::shadows},
    {"saturation", &Look::saturation}, {"warmth", &Look::warmth},     {"clarity", &Look::clarity},
    {"sharpness", &Look::sharpness},   {"denoise", &Look::denoise},
};

static void load_look(Look& l, const std::string& k, const std::string& v) {
    if (k == "straighten") l.angle = (float)atof(v.c_str());
    else if (k == "rotate") l.quarter = atoi(v.c_str()) / 90;
    else if (k == "mirror") {
        l.flip_h = v == "horizontal" || v == "both";
        l.flip_v = v == "vertical" || v == "both";
    } else if (k == "straighten_crop") l.crop = truthy(v);
    else if (k == "auto_levels") l.auto_levels = truthy(v);
    else if (k == "effect") l.effect = effect_from_key(v.c_str());
    else
        for (auto& i : kLookInts)
            if (k == i.key) l.*i.field = atoi(v.c_str());
}

// Only what differs from the default is written.
static void save_look(FILE* f, const Look& l) {
    // whole tenths, written without the C library's locale
    const int tenths = (int)(l.angle * 10 + (l.angle < 0 ? -0.5f : 0.5f));
    if (tenths) fprintf(f, "straighten = %s%d.%d\n", tenths < 0 ? "-" : "", abs(tenths) / 10, abs(tenths) % 10);
    if (l.quarter) fprintf(f, "rotate = %d\n", l.quarter * 90);
    if (l.flip_h || l.flip_v) fprintf(f, "mirror = %s\n", l.flip_h && l.flip_v ? "both" : l.flip_h ? "horizontal" : "vertical");
    if (!l.crop) fprintf(f, "straighten_crop = off\n");
    if (l.auto_levels) fprintf(f, "auto_levels = on\n");
    for (auto& i : kLookInts)
        if (l.*i.field) fprintf(f, "%s = %d\n", i.key, l.*i.field);
    if (l.effect != Effect::None) fprintf(f, "effect = %s\n", effect_key(l.effect));
}

void Store::locate(const std::string& explicit_path) {
    if (!explicit_path.empty()) {
        path = explicit_path;
        portable = false;
        custom_path = true;
        return;
    }
    // portable mode: tapo-desktop.ini next to the executable (e.g. on a USB stick)
    std::string p = exe_dir() + "/tapo-desktop.ini";
    if (access(p.c_str(), F_OK) == 0) {
        path = p;
        portable = true;
        return;
    }
    const char* xc = getenv("XDG_CONFIG_HOME");
    std::string base = (xc && *xc) ? xc : home_dir() + "/.config";
    path = base + "/tapo-desktop/config.ini";
    portable = false;
}

bool Store::load() {
    cams.clear();
    set = Settings();
    unreadable = false;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) {
        if (errno != ENOENT) {
            unreadable = true;
            logf("cannot read %s: %s", path.c_str(), strerror(errno));
        }
        set.media_dir = default_media_dir();
        return false;
    }
    char line[4096];
    std::string sec;
    while (fgets(line, sizeof line, f)) {
        std::string s = trim(line);
        if (s.empty() || s[0] == '#' || s[0] == ';') continue;
        if (s[0] == '[') {
            size_t e = s.find(']');
            sec = trim(s.substr(1, e == std::string::npos ? std::string::npos : e - 1));
            for (auto& c : sec) c = (char)tolower((unsigned char)c);
            if (sec == "camera") cams.emplace_back();
            continue;
        }
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(s.substr(0, eq));
        std::string v = unquote(trim(s.substr(eq + 1)));
        for (auto& c : k) c = (char)tolower((unsigned char)c);

        if (sec == "camera" && !cams.empty()) {
            Camera& c = cams.back();
            if (k == "name") c.name = v;
            else if (k == "host") c.host = v;
            else if (k == "user") c.user = v;
            else if (k == "password") c.password = v;
            else if (k == "rtsp_port") c.rtsp_port = atoi(v.c_str());
            else if (k == "onvif_port") c.onvif_port = atoi(v.c_str());
            else if (k == "stream_hd") c.stream_hd = v;
            else if (k == "stream_sd") c.stream_sd = v;
            else if (k == "id") c.id = v;
            else if (k == "password_in") c.in_keyring = v == "keyring";
            else if (k == "former_name") c.file_names.push_back(v);
            else if (k == "motion_notify") c.motion_notify = truthy(v);
            else if (k == "motion_record") c.motion_record = truthy(v);
            else if (k == "detect") c.detect = truthy(v);
            else if (k == "detect_people") c.detect_people = truthy(v);
            else if (k == "detect_animals") c.detect_animals = truthy(v);
            else if (k == "detect_small") c.detect_small = truthy(v);
            else if (k == "detect_only") c.detect_only = truthy(v);
            else load_look(c.look, k, v);
        } else if (sec == "settings") {
            if (k == "last_camera") set.last_camera = atoi(v.c_str());
            else if (k == "start_quality") set.start_sd = (v == "sd" || v == "SD");
            else if (k == "audio") set.audio = truthy(v);
            else if (k == "ptz_invert") set.ptz_invert = truthy(v);
            else if (k == "ptz_speed") set.ptz_speed = (float)atof(v.c_str());
            else if (k == "decoder_threads") set.decoder_threads = atoi(v.c_str());
            else if (k == "transport") set.transport = (v == "udp") ? "udp" : "tcp";
            else if (k == "startup_timeout") set.startup_timeout = (float)atof(v.c_str());
            else if (k == "stall_timeout") set.stall_timeout = (float)atof(v.c_str());
            else if (k == "failover_after") set.failover_after = atoi(v.c_str());
            else if (k == "language") set.language = v;
            else if (k == "update_check") set.update_check = truthy(v);
            else if (k == "update_auto") set.update_auto = truthy(v);
            else if (k == "update_last") set.update_last = atoll(v.c_str());
            else if (k == "update_skip") set.update_skip = v;
            else if (k == "hw_decode") set.hw_decode = truthy(v);
            else if (k == "photo_look") set.photo_look = truthy(v);
            else if (k == "keyring") {
                set.keyring_asked = true;
                set.use_keyring = truthy(v);
            } else if (k == "motion_gap") set.motion_gap = atoi(v.c_str());
            else if (k == "clip_pre") set.clip_pre = atoi(v.c_str());
            else if (k == "clip_post") set.clip_post = atoi(v.c_str());
            else if (k == "clip_limit_gb") set.clip_limit_gb = atoi(v.c_str());
            else if (k == "detect_boxes") set.detect_boxes = truthy(v);
            else if (k == "detect_sensitivity") set.detect_level = v == "low" ? 0 : v == "high" ? 2 : 1;
            else if (k == "notice_picture") set.notice_picture = truthy(v);
            else if (k == "quiet") set.quiet = truthy(v);
            else if (k == "quiet_hours") {
                int a = -1, b = -1;
                if (sscanf(v.c_str(), "%d-%d", &a, &b) == 2 && a >= 0 && a < 24 && b >= 0 && b < 24) {
                    set.quiet_from = a;
                    set.quiet_to = b;
                }
            } else if (k == "mini_window") sscanf(v.c_str(), "%d %d %d", &set.mini_x, &set.mini_y, &set.mini_w);
            else if (k == "media_dir") set.media_dir = (v.rfind("~/", 0) == 0) ? home_dir() + v.substr(1) : v;
        }
    }
    fclose(f);

    for (auto& c : cams) {
        if (c.rtsp_port <= 0) c.rtsp_port = 554;
        if (c.onvif_port <= 0) c.onvif_port = 2020;
        if (c.stream_hd.empty()) c.stream_hd = "stream1";
        if (c.stream_sd.empty()) c.stream_sd = "stream2";
        if (c.name.empty()) c.name = c.host;
        // every camera needs its own id; it is written with the next save
        bool dup = c.id.empty();
        for (auto* o = &cams[0]; !dup && o != &c; o++) dup = o->id == c.id;
        if (dup) {
            c.id = new_camera_id();
            ids_added = true;
            // the keyring entry of a copied section belongs to the original
        }
        if (c.in_keyring && !c.password.empty()) c.in_keyring = false;  // a password typed into the file wins
        c.pw_missing = c.in_keyring;
        c.look.sanitize();
    }
    set.motion_gap = set.motion_gap < 5 ? 5 : set.motion_gap > 3600 ? 3600 : set.motion_gap;
    set.clip_pre = set.clip_pre < 0 ? 0 : set.clip_pre > 30 ? 30 : set.clip_pre;
    set.clip_post = set.clip_post < 5 ? 5 : set.clip_post > 120 ? 120 : set.clip_post;
    if (set.clip_limit_gb < 0) set.clip_limit_gb = 10;
    if (set.ptz_speed < 0.1f || set.ptz_speed > 1.0f) set.ptz_speed = 0.5f;
    if (set.decoder_threads < 1 || set.decoder_threads > 16) set.decoder_threads = 2;
    if (set.startup_timeout < 2) set.startup_timeout = 8;
    if (set.stall_timeout < 2) set.stall_timeout = 5;
    if (set.failover_after < 0) set.failover_after = 2;
    if (set.media_dir.empty()) set.media_dir = default_media_dir();
    return true;
}

bool Store::save() const {
    if (unreadable) return false;
    size_t sl = path.rfind('/');
    if (sl != std::string::npos) mkdirs(path.substr(0, sl), 0700);
    std::string tmp = path + ".tmp";
    int old = umask(077);
    FILE* f = fopen(tmp.c_str(), "w");
    umask(old);
    if (!f) {
        logf("cannot write %s: %s", tmp.c_str(), strerror(errno));
        return false;
    }
    fprintf(f, "# Tapo Desktop configuration – may contain camera passwords, keep private.\n\n");
    fprintf(f, "[settings]\n");
    fprintf(f, "last_camera = %d\n", set.last_camera);
    fprintf(f, "start_quality = %s\n", set.start_sd ? "sd" : "hd");
    fprintf(f, "audio = %s\n", set.audio ? "on" : "off");
    fprintf(f, "ptz_speed = %.2f\n", set.ptz_speed);
    fprintf(f, "ptz_invert = %s\n", set.ptz_invert ? "on" : "off");
    fprintf(f, "decoder_threads = %d\n", set.decoder_threads);
    fprintf(f, "transport = %s\n", set.transport.c_str());
    fprintf(f, "startup_timeout = %.0f\n", set.startup_timeout);
    fprintf(f, "stall_timeout = %.0f\n", set.stall_timeout);
    fprintf(f, "failover_after = %d\n", set.failover_after);
    fprintf(f, "language = %s\n", set.language.c_str());
    fprintf(f, "update_check = %s\n", set.update_check ? "on" : "off");
    fprintf(f, "update_auto = %s\n", set.update_auto ? "on" : "off");
    fprintf(f, "update_last = %lld\n", set.update_last);
    fprintf(f, "update_skip = %s\n", quote_if_needed(set.update_skip).c_str());
    fprintf(f, "hw_decode = %s\n", set.hw_decode ? "on" : "off");
    fprintf(f, "photo_look = %s\n", set.photo_look ? "on" : "off");
    if (set.keyring_asked) fprintf(f, "keyring = %s\n", set.use_keyring ? "on" : "off");
    fprintf(f, "motion_gap = %d\n", set.motion_gap);
    fprintf(f, "clip_pre = %d\n", set.clip_pre);
    fprintf(f, "clip_post = %d\n", set.clip_post);
    fprintf(f, "clip_limit_gb = %d\n", set.clip_limit_gb);
    fprintf(f, "detect_boxes = %s\n", set.detect_boxes ? "on" : "off");
    fprintf(f, "detect_sensitivity = %s\n", set.detect_level == 0 ? "low" : set.detect_level == 2 ? "high" : "normal");
    fprintf(f, "notice_picture = %s\n", set.notice_picture ? "on" : "off");
    fprintf(f, "quiet = %s\n", set.quiet ? "on" : "off");
    fprintf(f, "quiet_hours = %d-%d\n", set.quiet_from, set.quiet_to);
    if (set.mini_w > 0) fprintf(f, "mini_window = %d %d %d\n", set.mini_x, set.mini_y, set.mini_w);
    fprintf(f, "media_dir = %s\n", quote_if_needed(set.media_dir).c_str());
    for (const auto& c : cams) {
        fprintf(f, "\n[camera]\n");
        fprintf(f, "name = %s\n", quote_if_needed(c.name).c_str());
        fprintf(f, "host = %s\n", c.host.c_str());
        fprintf(f, "user = %s\n", quote_if_needed(c.user).c_str());
        if (c.in_keyring) fprintf(f, "password_in = keyring\n");
        else fprintf(f, "password = %s\n", quote_if_needed(c.password).c_str());
        fprintf(f, "id = %s\n", c.id.c_str());
        for (const auto& n : c.file_names) fprintf(f, "former_name = %s\n", quote_if_needed(n).c_str());
        if (c.motion_notify) fprintf(f, "motion_notify = on\n");
        if (c.motion_record) fprintf(f, "motion_record = on\n");
        if (c.detect) fprintf(f, "detect = on\n");
        if (!c.detect_people) fprintf(f, "detect_people = off\n");
        if (!c.detect_animals) fprintf(f, "detect_animals = off\n");
        if (!c.detect_small) fprintf(f, "detect_small = off\n");
        if (!c.detect_only) fprintf(f, "detect_only = off\n");
        save_look(f, c.look);
        fprintf(f, "rtsp_port = %d\n", c.rtsp_port);
        fprintf(f, "onvif_port = %d\n", c.onvif_port);
        fprintf(f, "stream_hd = %s\n", c.stream_hd.c_str());
        fprintf(f, "stream_sd = %s\n", c.stream_sd.c_str());
    }
    bool ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
    fclose(f);
    if (!ok || rename(tmp.c_str(), path.c_str()) != 0) {
        logf("cannot save %s", path.c_str());
        unlink(tmp.c_str());
        return false;
    }
    return true;
}
