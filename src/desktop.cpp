// Tapo Desktop Client – desktop integration: notifications, file manager, trash
#include "desktop.h"
#include "app.h"
#include "i18n.h"

#include <SDL.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <cstddef>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <map>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static std::string uri_encode(const std::string& p) {
    std::string o;
    for (unsigned char c : p) {
        if (isalnum(c) || strchr("/-_.~", c)) o += (char)c;
        else {
            char b[4];
            snprintf(b, sizeof b, "%%%02X", c);
            o += b;
        }
    }
    return o;
}

bool run_program(const std::vector<std::string>& args, bool wait) {
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        if (wait || fork() == 0) {  // double fork: no zombie, independent of our lifetime
            if (!wait) setsid();
            int n = open("/dev/null", O_RDWR);
            if (n >= 0) {
                dup2(n, 0);
                dup2(n, 1);
                dup2(n, 2);
            }
            execvp(argv[0], argv.data());
            _exit(127);
        }
        _exit(0);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

bool trash_file(const std::string& path) {
    if (run_program({"gio", "trash", "--", path}, true)) return access(path.c_str(), F_OK) != 0;
    // Without gio: the home trash of the freedesktop.org specification, same file system only.
    const char *xd = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if ((!xd || !*xd) && (!home || !*home)) return false;
    const std::string t = ((xd && *xd) ? std::string(xd) : std::string(home) + "/.local/share") + "/Trash";
    if (!mkdirs(t + "/files", 0700) || !mkdirs(t + "/info", 0700)) return false;
    const std::string base = path.substr(path.rfind('/') + 1);
    for (int i = 0; i < 100; i++) {
        const std::string name = i ? base + "." + std::to_string(i) : base, info = t + "/info/" + name + ".trashinfo";
        const int fd = open(info.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) continue;
        time_t now = time(nullptr);
        struct tm tm;
        localtime_r(&now, &tm);
        char ts[32];
        strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tm);
        const std::string txt = "[Trash Info]\nPath=" + uri_encode(path) + "\nDeletionDate=" + ts + "\n";
        const bool ok = write(fd, txt.data(), txt.size()) == (ssize_t)txt.size();
        ::close(fd);
        const std::string dst = t + "/files/" + name;
        if (ok && access(dst.c_str(), F_OK) != 0 && rename(path.c_str(), dst.c_str()) == 0) return true;
        unlink(info.c_str());
        if (errno == EXDEV) return false;
    }
    return false;
}

// ------------------------------------------------------------- one instance

bool OnlyOne::claim(const std::string& key, bool show) {
    struct sockaddr_un a{};
    a.sun_family = AF_UNIX;
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned char c : key) h = (h ^ c) * 1099511628211ULL;
    // abstract name: nothing is left behind in the file system
    const int n = snprintf(a.sun_path + 1, sizeof a.sun_path - 1, "tapo-desktop-%u-%016llx", (unsigned)getuid(), h);
    const socklen_t len = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + (size_t)n);
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return true;
    if (bind(fd, (struct sockaddr*)&a, len) == 0 && ::listen(fd, 4) == 0) {
        fd_ = fd;
        return true;
    }
    bool other = false;
    struct ucred u{};
    socklen_t ul = sizeof u;
    // only a program of the same user counts, and only if it answers
    if (connect(fd, (struct sockaddr*)&a, len) == 0 && getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &u, &ul) == 0 && u.uid == getuid()) {
        const char c = show ? 's' : '-';
        char r = 0;
        struct pollfd p{fd, POLLIN, 0};
        other = send(fd, &c, 1, MSG_NOSIGNAL) == 1 && poll(&p, 1, 3000) == 1 && recv(fd, &r, 1, 0) == 1 && r == 'k';
    }
    ::close(fd);
    return !other;
}

void OnlyOne::listen(unsigned wake) {
    if (fd_ < 0 || th_.joinable()) return;
    th_ = std::thread([this, wake] {
        while (!quit_) {
            struct pollfd p{fd_, POLLIN, 0};
            if (poll(&p, 1, 500) != 1) continue;
            const int c = accept4(fd_, nullptr, nullptr, SOCK_CLOEXEC);
            if (c < 0) {
                usleep(100000);
                continue;
            }
            struct ucred u{};
            socklen_t ul = sizeof u;
            struct pollfd q{c, POLLIN, 0};
            char b = 0;
            if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &u, &ul) == 0 && u.uid == getuid() && poll(&q, 1, 1000) == 1 && recv(c, &b, 1, 0) == 1) {
                if (b == 's') {
                    show_ = true;
                    SDL_Event e{};
                    e.type = wake;
                    SDL_PushEvent(&e);
                }
                (void)!send(c, "k", 1, MSG_NOSIGNAL);
            }
            ::close(c);
        }
    });
}

void OnlyOne::stop() {
    quit_ = true;
    if (fd_ >= 0) ::shutdown(fd_, SHUT_RDWR);  // wakes the thread
    if (th_.joinable()) th_.join();
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

// --------------------------------------------------------------- autostart

std::string desktop_exec(const std::string& path) {
    std::string o = "\"";
    for (char c : path) {
        // quoting of the argument and of the string value itself (Desktop Entry Specification)
        if (c == '\\') o += "\\\\\\\\";
        else if (c == '"' || c == '`' || c == '$') o += std::string("\\\\") + c;
        else if (c == '%') o += "%%";
        else o += c;
    }
    return o + "\"";
}

static std::string autostart_file() {
    const char *xc = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (xc && *xc) return std::string(xc) + "/autostart/tapo-desktop.desktop";
    return home && *home ? std::string(home) + "/.config/autostart/tapo-desktop.desktop" : "";
}

bool autostart_enabled() {
    const std::string f = autostart_file();
    return !f.empty() && access(f.c_str(), F_OK) == 0;
}

bool set_autostart(bool on) {
    const std::string f = autostart_file();
    if (f.empty()) return false;
    if (!on) return unlink(f.c_str()) == 0 || errno == ENOENT;
    if (!mkdirs(f.substr(0, f.rfind('/')), 0700)) return false;
    FILE* fp = fopen(f.c_str(), "w");
    if (!fp) return false;
    fprintf(fp, "[Desktop Entry]\nType=Application\nName=" APP_NAME "\nExec=%s --minimized\nIcon=camera-web\nTerminal=false\n",
            desktop_exec(exe_path()).c_str());
    return fclose(fp) == 0;
}

// -------------------------------------------------------------------- D-Bus

namespace {

// The parts of the stable libdbus-1 ABI that are used here.
struct DBusError {
    const char *name, *message;
    unsigned int bits;
    void* pad;
};
struct DBusIter {
    void* pad[16];  // DBusMessageIter is opaque and smaller than this
};

struct DBusLib {
    void (*error_init)(DBusError*);
    void (*error_free)(DBusError*);
    unsigned (*error_is_set)(const DBusError*);
    unsigned (*threads_init)();
    void* (*bus_get_private)(int, DBusError*);
    void (*set_exit)(void*, unsigned);
    void (*add_match)(void*, const char*, DBusError*);
    void* (*new_call)(const char*, const char*, const char*, const char*);
    void (*iter_init_append)(void*, DBusIter*);
    unsigned (*append)(DBusIter*, int, const void*);
    unsigned (*open)(DBusIter*, int, const char*, DBusIter*);
    unsigned (*close)(DBusIter*, DBusIter*);
    void* (*send_block)(void*, void*, int, DBusError*);
    unsigned (*iter_init)(void*, DBusIter*);
    int (*arg_type)(DBusIter*);
    void (*get_basic)(DBusIter*, void*);
    unsigned (*iter_next)(DBusIter*);
    void (*unref)(void*);
    unsigned (*read_write)(void*, int);
    void* (*pop)(void*);
    unsigned (*is_signal)(void*, const char*, const char*);
    void (*conn_close)(void*);
    void (*conn_unref)(void*);
    bool ok = false;

    DBusLib() {
        void* h = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
        if (!h) return;
        ok = true;
        auto get = [&](auto& fn, const char* n) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(dlsym(h, n));
            if (!fn) ok = false;
        };
        get(error_init, "dbus_error_init");
        get(error_free, "dbus_error_free");
        get(error_is_set, "dbus_error_is_set");
        get(threads_init, "dbus_threads_init_default");
        get(bus_get_private, "dbus_bus_get_private");
        get(set_exit, "dbus_connection_set_exit_on_disconnect");
        get(add_match, "dbus_bus_add_match");
        get(new_call, "dbus_message_new_method_call");
        get(iter_init_append, "dbus_message_iter_init_append");
        get(append, "dbus_message_iter_append_basic");
        get(open, "dbus_message_iter_open_container");
        get(close, "dbus_message_iter_close_container");
        get(send_block, "dbus_connection_send_with_reply_and_block");
        get(iter_init, "dbus_message_iter_init");
        get(arg_type, "dbus_message_iter_get_arg_type");
        get(get_basic, "dbus_message_iter_get_basic");
        get(iter_next, "dbus_message_iter_next");
        get(unref, "dbus_message_unref");
        get(read_write, "dbus_connection_read_write");
        get(pop, "dbus_connection_pop_message");
        get(is_signal, "dbus_message_is_signal");
        get(conn_close, "dbus_connection_close");
        get(conn_unref, "dbus_connection_unref");
        if (ok) threads_init();
    }
};

const DBusLib& dbus() {
    static DBusLib l;
    return l;
}

}  // namespace

void Notifier::push(Job j) {
    {
        std::lock_guard<std::mutex> lk(mx_);
        if (quit_) return;
        jobs_.push_back(std::move(j));
        if (!th_.joinable()) th_ = std::thread(&Notifier::run, this);
    }
    cv_.notify_all();
}

void Notifier::send(const std::string& title, const std::string& body, const std::string& tag, const std::string& image) {
    push({0, title, body, tag, image});
}
void Notifier::show_in_folder(const std::string& path) { push({1, path, "", "", ""}); }

bool Notifier::take_click(std::string& tag) {
    std::lock_guard<std::mutex> lk(mx_);
    if (clicks_.empty()) return false;
    tag = clicks_.front();
    clicks_.pop_front();
    return true;
}

bool Notifier::failed() {
    std::lock_guard<std::mutex> lk(mx_);
    return failed_;
}

void Notifier::stop() {
    {
        std::lock_guard<std::mutex> lk(mx_);
        quit_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

// Replaces everything that is not valid UTF-8 by '?'.
static std::string valid_utf8(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        const int n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool ok = n > 0 && c != 0 && i + (size_t)n <= s.size();
        for (int k = 1; ok && k < n; k++) ok = ((unsigned char)s[i + (size_t)k] & 0xC0) == 0x80;
        if (ok && n > 2) {
            const unsigned char d = (unsigned char)s[i + 1];
            // overlong forms, surrogates, beyond U+10FFFF
            ok = !((c == 0xE0 && d < 0xA0) || (c == 0xED && d >= 0xA0) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d >= 0x90));
        }
        if (ok) o.append(s, i, (size_t)n);
        else o += '?';
        i += ok ? (size_t)n : 1;
    }
    return o;
}

void Notifier::run() {
    const DBusLib& d = dbus();
    void* conn = nullptr;
    std::map<uint32_t, std::string> open;  // notification id -> tag
    auto disconnect = [&] {
        if (!conn) return;
        d.conn_close(conn);
        d.conn_unref(conn);
        conn = nullptr;
        open.clear();
    };
    auto connect = [&] {
        if (conn || !d.ok) return conn != nullptr;
        DBusError e;
        d.error_init(&e);
        conn = d.bus_get_private(0 /* session bus */, &e);
        if (d.error_is_set(&e)) d.error_free(&e);
        if (!conn) return false;
        d.set_exit(conn, 0);
        d.add_match(conn, "type='signal',interface='org.freedesktop.Notifications'", nullptr);
        return true;
    };
    for (;;) {
        Job j;
        bool have = false;
        {
            std::unique_lock<std::mutex> lk(mx_);
            // with notifications on screen the loop also has to listen for clicks
            if (open.empty()) cv_.wait(lk, [&] { return quit_ || !jobs_.empty(); });
            if (quit_) break;
            if (!jobs_.empty()) {
                j = jobs_.front();
                jobs_.pop_front();
                have = true;
            }
        }
        if (have) {
            bool ok = false;
            if (connect()) {
                DBusError e;
                d.error_init(&e);
                void *msg, *rep;
                DBusIter it, sub, dict, var;
                d.iter_init_append(msg = j.kind == 0 ? d.new_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                                 "org.freedesktop.Notifications", "Notify")
                                                    : d.new_call("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                                                 "org.freedesktop.FileManager1", "ShowItems"),
                                   &it);
                auto str = [&](DBusIter* i, const std::string& s) {
                    const std::string u = valid_utf8(s);  // libdbus aborts the program otherwise
                    const char* p = u.c_str();
                    d.append(i, 's', &p);
                };
                if (j.kind == 0) {
                    uint32_t replaces = 0;
                    for (auto& o : open)
                        if (o.second == j.tag) replaces = o.first;  // one notification per camera is enough
                    str(&it, APP_NAME);
                    d.append(&it, 'u', &replaces);
                    str(&it, "camera-web");
                    str(&it, j.a);
                    str(&it, j.b);
                    d.open(&it, 'a', "s", &sub);
                    str(&sub, "default");
                    str(&sub, tr("Open"));
                    d.close(&it, &sub);
                    d.open(&it, 'a', "{sv}", &sub);
                    d.open(&sub, 'e', nullptr, &dict);
                    str(&dict, "desktop-entry");
                    d.open(&dict, 'v', "s", &var);
                    str(&var, "tapo-desktop");
                    d.close(&dict, &var);
                    d.close(&sub, &dict);
                    if (!j.image.empty()) {
                        d.open(&sub, 'e', nullptr, &dict);
                        str(&dict, "image-path");
                        d.open(&dict, 'v', "s", &var);
                        str(&var, "file://" + uri_encode(j.image));
                        d.close(&dict, &var);
                        d.close(&sub, &dict);
                    }
                    d.close(&it, &sub);
                    int32_t timeout = -1;
                    d.append(&it, 'i', &timeout);
                } else {
                    d.open(&it, 'a', "s", &sub);
                    str(&sub, "file://" + uri_encode(j.a));
                    d.close(&it, &sub);
                    str(&it, "");
                }
                rep = d.send_block(conn, msg, 3000, &e);
                d.unref(msg);
                if (rep) {
                    ok = true;
                    if (j.kind == 0 && d.iter_init(rep, &it) && d.arg_type(&it) == 'u') {
                        uint32_t id = 0;
                        d.get_basic(&it, &id);
                        open[id] = j.tag;
                        while (open.size() > 32) open.erase(open.begin());
                    }
                    d.unref(rep);
                }
                if (d.error_is_set(&e)) {
                    logf("D-Bus: %s", e.message ? e.message : "error");
                    d.error_free(&e);
                    disconnect();  // the session bus may have gone away
                }
            }
            if (j.kind == 0) {
                std::lock_guard<std::mutex> lk(mx_);
                failed_ = !ok;
            } else if (!ok) {
                run_program({"xdg-open", j.a.substr(0, j.a.rfind('/'))}, false);
            }
            continue;
        }
        if (!conn || !d.read_write(conn, 250)) {
            disconnect();
            continue;
        }
        while (void* m = d.pop(conn)) {
            const bool act = d.is_signal(m, "org.freedesktop.Notifications", "ActionInvoked");
            const bool closed = d.is_signal(m, "org.freedesktop.Notifications", "NotificationClosed");
            DBusIter it;
            if ((act || closed) && d.iter_init(m, &it) && d.arg_type(&it) == 'u') {
                uint32_t id = 0;
                d.get_basic(&it, &id);
                auto f = open.find(id);
                if (f != open.end()) {
                    if (act) {
                        std::lock_guard<std::mutex> lk(mx_);
                        clicks_.push_back(f->second);
                        SDL_Event ev{};
                        ev.type = wake_;
                        SDL_PushEvent(&ev);
                    }
                    open.erase(f);
                }
            }
            d.unref(m);
        }
    }
    disconnect();
}
