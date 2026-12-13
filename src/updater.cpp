// Tapo Desktop Client – self-update from GitHub releases
// The binary has no TLS, so HTTPS goes through a curl/wget child process (no shell involved).
#include "updater.h"
#include "app.h"

extern "C" {
#include <libavutil/mem.h>
#include <libavutil/sha.h>
}

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

extern char** environ;

#define ASSET_BIN "tapo-desktop-x86_64-linux"
#define ASSET_SUMS "SHA256SUMS"

// ---- version comparison ----------------------------------------------------------------------

namespace {

struct Ver {
    std::vector<long> nums;
    std::string pre;  // text after '-' / '+', empty for a final release
};

Ver parse_version(const std::string& s) {
    Ver v;
    size_t i = 0;
    if (i < s.size() && (s[i] == 'v' || s[i] == 'V')) i++;
    while (i < s.size() && isdigit((unsigned char)s[i])) {
        long n = 0;
        while (i < s.size() && isdigit((unsigned char)s[i])) n = n * 10 + (s[i++] - '0');
        v.nums.push_back(n);
        if (i < s.size() && s[i] == '.') i++;
        else break;
    }
    if (i < s.size()) v.pre = s.substr(i + ((s[i] == '-' || s[i] == '+') ? 1 : 0));
    return v;
}

// ---- minimal JSON parser (enough for the GitHub release object) -----------------------------

struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o;
    const Json* get(const char* k) const {
        for (auto& p : o)
            if (p.first == k) return &p.second;
        return nullptr;
    }
    std::string str(const char* k) const {
        const Json* j = get(k);
        return (j && j->t == Str) ? j->s : std::string();
    }
    bool flag(const char* k) const {
        const Json* j = get(k);
        return j && j->t == Bool && j->b;
    }
    double num(const char* k) const {
        const Json* j = get(k);
        return (j && j->t == Num) ? j->n : 0;
    }
};

struct JsonParser {
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    explicit JsonParser(const std::string& str) : s(str) {}

    void ws() {
        while (i < s.size() && isspace((unsigned char)s[i])) i++;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F));
        } else {
            o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 0x3F));
            o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F));
        }
    }
    bool hex4(unsigned& out) {
        if (i + 4 > s.size()) return false;
        out = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= c - '0';
            else if (c >= 'a' && c <= 'f') out |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') out |= c - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool string(std::string& o) {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) return false;
            char e = s[i++];
            switch (e) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case '"': case '\\': case '/': o += e; break;
                case 'u': {
                    unsigned c1;
                    if (!hex4(c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        size_t save = i;
                        i += 2;
                        unsigned c2;
                        if (hex4(c2) && c2 >= 0xDC00 && c2 < 0xE000) c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                        else i = save;
                    }
                    utf8(o, c1);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool value(Json& j) {
        if (++depth > 64) return false;
        struct D { int& d; ~D() { d--; } } guard{depth};
        ws();
        if (i >= s.size()) return false;
        char c = s[i];
        if (c == '{') {
            j.t = Json::Obj;
            i++;
            ws();
            if (i < s.size() && s[i] == '}') { i++; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!string(k)) return false;
                ws();
                if (i >= s.size() || s[i++] != ':') return false;
                j.o.emplace_back(k, Json());
                if (!value(j.o.back().second)) return false;
                ws();
                if (i >= s.size()) return false;
                if (s[i] == ',') { i++; continue; }
                if (s[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (c == '[') {
            j.t = Json::Arr;
            i++;
            ws();
            if (i < s.size() && s[i] == ']') { i++; return true; }
            for (;;) {
                j.a.emplace_back();
                if (!value(j.a.back())) return false;
                ws();
                if (i >= s.size()) return false;
                if (s[i] == ',') { i++; continue; }
                if (s[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (c == '"') { j.t = Json::Str; return string(j.s); }
        if (s.compare(i, 4, "true") == 0) { j.t = Json::Bool; j.b = true; i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { j.t = Json::Bool; i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { i += 4; return true; }
        char* end = nullptr;
        j.n = strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i) return false;
        j.t = Json::Num;
        i = (size_t)(end - s.c_str());
        return true;
    }
};

bool parse_json(const std::string& text, Json& out) {
    JsonParser p(text);
    return p.value(out);
}

}  // namespace

bool version_newer(const std::string& a, const std::string& b) {
    Ver x = parse_version(a), y = parse_version(b);
    size_t n = std::max(x.nums.size(), y.nums.size());
    for (size_t i = 0; i < n; i++) {
        long p = i < x.nums.size() ? x.nums[i] : 0, q = i < y.nums.size() ? y.nums[i] : 0;
        if (p != q) return p > q;
    }
    if (x.pre.empty() != y.pre.empty()) return x.pre.empty();  // final release beats "-rc1"
    return x.pre > y.pre;
}

// ---- updater ---------------------------------------------------------------------------------

namespace {
// Remembered once: the binary may be replaced (and then reported as "(deleted)") while we run.
std::string real_exe_path() {
    static std::string p = [] {
        std::string s = exe_path();
        const std::string suf = " (deleted)";
        if (s.size() > suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0) s.erase(s.size() - suf.size());
        return s;
    }();
    return p;
}

bool in_path(const char* prog) {
    const char* e = getenv("PATH");
    std::string path = (e && *e) ? e : "/usr/local/bin:/usr/bin:/bin";
    size_t pos = 0;
    while (pos <= path.size()) {
        size_t c = path.find(':', pos);
        if (c == std::string::npos) c = path.size();
        std::string d = path.substr(pos, c - pos);
        if (d.empty()) d = ".";
        if (access((d + "/" + prog).c_str(), X_OK) == 0) return true;
        pos = c + 1;
    }
    return false;
}
}  // namespace

struct Updater::Impl {
    std::mutex mu;
    std::thread th;
    bool busy = false;
    bool cancel = false;
    bool oversize = false;
    pid_t child = 0;

    UpdateState state = UpdateState::Idle;
    UpdateInfo info;
    float progress = 0;
    std::string error;
    std::string bin_url, sums_url;
    long long bin_size = 0;

    void set_state(UpdateState s, const std::string& err = std::string()) {
        std::lock_guard<std::mutex> l(mu);
        state = s;
        error = err;
    }
    bool cancelled() {
        std::lock_guard<std::mutex> l(mu);
        return cancel;
    }

    // Runs a child (argv array, no shell). stdout goes to *out if given, else /dev/null. tick() is called about
    // every 100 ms. Returns the exit status, -1 when it could not be started, -2 on timeout/cancel.
    int run(const std::vector<std::string>& args, std::string* out, double timeout_s, const std::function<bool()>& tick = nullptr) {
        int pfd[2] = {-1, -1};
        if (out && pipe2(pfd, O_CLOEXEC) != 0) return -1;
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        if (out) posix_spawn_file_actions_adddup2(&fa, pfd[1], 1);
        else posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
        std::vector<char*> av;
        for (auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
        av.push_back(nullptr);
        pid_t pid = 0;
        int rc = posix_spawnp(&pid, av[0], &fa, nullptr, av.data(), environ);
        posix_spawn_file_actions_destroy(&fa);
        if (out) close(pfd[1]);
        if (rc != 0) {
            if (out) close(pfd[0]);
            return -1;
        }
        {
            std::lock_guard<std::mutex> l(mu);
            child = pid;
            if (cancel) kill(pid, SIGTERM);
        }
        auto t0 = std::chrono::steady_clock::now();
        bool aborted = false;
        int status = 0;
        for (;;) {
            if (out) {
                struct pollfd p = {pfd[0], POLLIN, 0};
                int pr = poll(&p, 1, 100);
                if (pr > 0) {
                    char buf[4096];
                    ssize_t n = read(pfd[0], buf, sizeof buf);
                    if (n > 0 && out->size() < (8u << 20)) out->append(buf, (size_t)n);
                }
            } else {
                usleep(100 * 1000);
            }
            pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) break;
            if (w < 0 && errno != EINTR) { status = 0; break; }
            bool big = tick && tick();
            bool over = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > timeout_s;
            if (over || big || cancelled()) {
                aborted = true;
                kill(pid, SIGTERM);
                bool gone = false;
                for (int k = 0; k < 20 && !gone; k++) {
                    if (waitpid(pid, &status, WNOHANG) == pid) gone = true;
                    else usleep(50 * 1000);
                }
                if (!gone) { kill(pid, SIGKILL); waitpid(pid, &status, 0); }
                break;
            }
        }
        if (out) {
            // collect what is left in the pipe
            char buf[4096];
            ssize_t n;
            fcntl(pfd[0], F_SETFL, fcntl(pfd[0], F_GETFL) | O_NONBLOCK);
            while ((n = read(pfd[0], buf, sizeof buf)) > 0 && out->size() < (8u << 20)) out->append(buf, (size_t)n);
            close(pfd[0]);
        }
        {
            std::lock_guard<std::mutex> l(mu);
            child = 0;
        }
        if (aborted) return -2;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -3;
    }

    // HTTPS GET via curl (fallback wget); to_file empty -> body into *body.
    bool fetch(const std::string& url, std::string* body, const std::string& to_file, double max_time,
               long long max_size, const std::function<bool()>& tick, std::string& err) {
        static const std::string ua = std::string("tapo-desktop/") + APP_VERSION;
        // plain http only for the test hook
        const char* hook = getenv("TAPO_UPDATE_API");
        bool plain = hook && *hook;
        std::vector<std::string> a;
        if (in_path("curl")) {
            const char* protos = plain ? "=http,https" : "=https";
            a = {"curl", "-fsSL", "--proto", protos, "--proto-redir", protos, "--max-filesize", std::to_string(max_size),
                 "--connect-timeout", "15", "--max-time", std::to_string((int)max_time), "-A", ua};
            if (to_file.empty()) { a.push_back("-H"); a.push_back("Accept: application/vnd.github+json"); }
            else { a.push_back("-o"); a.push_back(to_file); }
            a.push_back("--");
            a.push_back(url);
        } else if (in_path("wget")) {
            a = {"wget", "-q", "--timeout=15", "-U", ua, "-O", to_file.empty() ? "-" : to_file};
            if (!plain) a.insert(a.begin() + 2, "--https-only");
            a.push_back("--");
            a.push_back(url);
        } else {
            err = "curl or wget is required for updates";
            return false;
        }
        int rc = run(a, to_file.empty() ? body : nullptr, max_time + 10, tick);
        if (rc == -2) { err = cancelled() ? "cancelled" : oversize ? "download larger than expected" : "request timed out"; return false; }
        if (rc != 0) { err = "download failed (" + a[0] + " exit " + std::to_string(rc) + ")"; return false; }
        return true;
    }

    void do_check(bool then_install) {
        set_state(UpdateState::Checking);
        const char* env = getenv("TAPO_UPDATE_API");  // test hook: alternative release JSON URL
        std::string url = (env && *env) ? env : std::string("https://api.github.com/repos/") + APP_REPO + "/releases/latest";
        std::string body, err;
        if (!fetch(url, &body, "", 30, 1 << 20, nullptr, err)) return set_state(UpdateState::Failed, err);
        Json j;
        if (!parse_json(body, j) || j.t != Json::Obj) return set_state(UpdateState::Failed, "unexpected reply from GitHub");
        std::string tag = j.str("tag_name");
        if (tag.empty()) return set_state(UpdateState::Failed, "release has no tag");
        std::string ver = (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
        std::lock_guard<std::mutex> l(mu);
        if (j.flag("draft") || j.flag("prerelease") || !version_newer(ver, APP_VERSION)) {
            state = UpdateState::UpToDate;
            error.clear();
            return;
        }
        info.version = ver;
        info.notes = j.str("body");
        info.page = j.str("html_url");
        bin_url.clear();
        sums_url.clear();
        bin_size = 0;
        if (const Json* as = j.get("assets"))
            for (auto& x : as->a) {
                std::string n = x.str("name");
                if (n == ASSET_BIN) { bin_url = x.str("browser_download_url"); bin_size = (long long)x.num("size"); }
                else if (n == ASSET_SUMS) sums_url = x.str("browser_download_url");
            }
        progress = 0;
        // with an install pending go straight on, so the UI never sees an idle Available in between
        state = then_install ? UpdateState::Downloading : UpdateState::Available;
        error.clear();
    }

    static bool sha256_file(const std::string& path, std::string& hex) {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        AVSHA* c = av_sha_alloc();
        if (!c) { fclose(f); return false; }
        av_sha_init(c, 256);
        unsigned char buf[65536], dig[32];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) av_sha_update(c, buf, n);
        bool ok = !ferror(f);
        fclose(f);
        av_sha_final(c, dig);
        av_free(c);
        char h[65];
        for (int i = 0; i < 32; i++) snprintf(h + 2 * i, 3, "%02x", dig[i]);
        hex = h;
        return ok;
    }

    // sha256sum format: "<64 hex>  name" or "<64 hex> *name"
    static std::string find_sum(const std::string& sums, const std::string& name) {
        size_t pos = 0;
        while (pos < sums.size()) {
            size_t e = sums.find('\n', pos);
            if (e == std::string::npos) e = sums.size();
            std::string line = sums.substr(pos, e - pos);
            pos = e + 1;
            while (!line.empty() && isspace((unsigned char)line.back())) line.pop_back();
            size_t sp = line.find_first_of(" \t");
            if (sp != 64) continue;
            size_t k = line.find_first_not_of(" \t*", sp);
            if (k != std::string::npos && line.substr(k) == name) {
                std::string h = line.substr(0, 64);
                for (auto& c : h) c = (char)tolower((unsigned char)c);
                return h;
            }
        }
        return "";
    }

    void do_install() {
        std::string burl, surl, ver, target = real_exe_path();
        long long bsize;
        {
            std::lock_guard<std::mutex> l(mu);
            if (state != UpdateState::Available && state != UpdateState::Failed && state != UpdateState::Downloading) return;
            if (info.version.empty()) return;
            burl = bin_url; surl = sums_url; bsize = bin_size; ver = info.version;
        }
        if (burl.empty() || surl.empty()) return set_state(UpdateState::Failed, "release lacks " ASSET_BIN " or " ASSET_SUMS);
        size_t sl = target.rfind('/');
        std::string dir = sl == std::string::npos ? "." : target.substr(0, sl);
        if (access(dir.c_str(), W_OK) != 0) return set_state(UpdateState::Manual, "install directory is not writable");

        std::string tmp = dir + "/.tapo-desktop.update-" + std::to_string((long)getpid());
        auto fail = [&](const std::string& e) {
            unlink(tmp.c_str());
            set_state(UpdateState::Failed, e);
        };
        {
            std::lock_guard<std::mutex> l(mu);
            state = UpdateState::Downloading;
            progress = 0;
            error.clear();
        }
        std::string sums, err;
        if (!fetch(surl, &sums, "", 30, 1 << 20, nullptr, err)) return fail(err);
        std::string want = find_sum(sums, ASSET_BIN);
        if (want.empty()) return fail("no checksum for " ASSET_BIN);

        unlink(tmp.c_str());
        long long limit = (bsize > 0 ? bsize : 200LL << 20) + (64 << 10);
        auto tick = [&]() -> bool {
            struct stat st;
            if (stat(tmp.c_str(), &st) != 0) return false;
            if (st.st_size > limit) { std::lock_guard<std::mutex> l(mu); oversize = true; return true; }
            if (bsize > 0) {
                std::lock_guard<std::mutex> l(mu);
                float p = (float)((double)st.st_size / (double)bsize);
                progress = p < 0 ? 0 : (p > 1 ? 1 : p);
            }
            return false;
        };
        if (!fetch(burl, nullptr, tmp, 600, limit, tick, err)) return fail(err);
        std::string got;
        if (!sha256_file(tmp, got)) return fail("cannot read downloaded file");
        if (got != want) return fail("checksum mismatch");
        if (chmod(tmp.c_str(), 0755) != 0) return fail("cannot make file executable");

        // sanity probe: the new binary must run and report the new version
        std::string outv;
        int rc = run({tmp, "--version"}, &outv, 5);
        while (!outv.empty() && isspace((unsigned char)outv.back())) outv.pop_back();
        if (rc != 0 || outv != std::string(APP_NAME " ") + ver) return fail("downloaded binary failed its version check");
        if (cancelled()) return fail("cancelled");
        if (rename(tmp.c_str(), target.c_str()) != 0) return fail(std::string("cannot replace binary: ") + strerror(errno));
        std::lock_guard<std::mutex> l(mu);
        progress = 1;
        state = UpdateState::Ready;
        error.clear();
    }

    void start(bool chk, bool inst) {
        std::thread old;
        {
            std::lock_guard<std::mutex> l(mu);
            if (busy || cancel) return;
            // publish the new state before returning so the UI keeps polling from its very next frame
            if (chk) {
                state = UpdateState::Checking;
            } else if ((state == UpdateState::Available || state == UpdateState::Failed) && !info.version.empty()) {
                state = UpdateState::Downloading;
                progress = 0;
            } else {
                return;
            }
            error.clear();
            busy = true;
            old = std::move(th);
        }
        if (old.joinable()) old.join();
        std::lock_guard<std::mutex> l(mu);
        if (cancel) { busy = false; return; }  // shutdown() ran meanwhile; it must find th assigned or never started
        th = std::thread([this, chk, inst] {
            if (chk) do_check(inst);
            if (inst) do_install();
            std::lock_guard<std::mutex> l2(mu);
            busy = false;
        });
    }
};

Updater::~Updater() {
    shutdown();
    delete d_;
}
Updater::Impl* Updater::impl() {
    static std::mutex create_mu;
    std::lock_guard<std::mutex> l(create_mu);
    return d_ ? d_ : (d_ = new Impl);
}

void Updater::check() { impl()->start(true, false); }
void Updater::install() { impl()->start(false, true); }
void Updater::check_and_install() { impl()->start(true, true); }

UpdateState Updater::state() {
    Impl* d = impl();
    std::lock_guard<std::mutex> l(d->mu);
    return d->state;
}
UpdateInfo Updater::info() {
    Impl* d = impl();
    std::lock_guard<std::mutex> l(d->mu);
    return d->info;
}
float Updater::progress() {
    Impl* d = impl();
    std::lock_guard<std::mutex> l(d->mu);
    return d->progress;
}
std::string Updater::error() {
    Impl* d = impl();
    std::lock_guard<std::mutex> l(d->mu);
    return d->error;
}

bool Updater::restart(char** argv) {
    if (!argv) return false;
    std::string p = real_exe_path();
    execv(p.c_str(), argv);
    logf("restart failed: %s", strerror(errno));
    return false;
}

void Updater::shutdown() {
    Impl* d = impl();
    std::thread t;
    {
        std::lock_guard<std::mutex> l(d->mu);
        d->cancel = true;
        if (d->child > 0) kill(d->child, SIGTERM);
        t = std::move(d->th);
    }
    if (t.joinable()) t.join();
}
