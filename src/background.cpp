// Tapo Desktop Client – work behind the display: motion monitoring and the keyring
#include "app_state.h"
#include "keyring.h"

#include <algorithm>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <map>

// ------------------------------------------------------------------- motion

MotionWatch* watch_of(const std::string& id) {
    for (auto& w : A.watches)
        if (w->cam_id() == id) return w.get();
    return nullptr;
}

void sync_watches() {
    for (size_t i = 0; i < A.watches.size();) {
        const Camera* c = cam_by_id(A.watches[i]->cam_id());
        if (c && (c->motion_notify || c->motion_record) && A.watches[i]->matches(*c, A.store.set)) {
            i++;
            continue;
        }
        A.watches[i]->request_stop();
        A.dying_watches.push_back(std::move(A.watches[i]));
        A.watches.erase(A.watches.begin() + (ptrdiff_t)i);
    }
    for (auto& c : A.store.cams)
        if ((c.motion_notify || c.motion_record) && !c.pw_missing && !watch_of(c.id))
            A.watches.push_back(std::make_unique<MotionWatch>(c, A.store.set, A.ev_wake));
}

static void motion_poll() {
    for (auto& w : A.watches) {
        if (!w->take_event()) continue;
        const Camera* c = cam_by_id(w->cam_id());
        if (!c || !c->motion_notify) continue;
        const Uint32 now = SDL_GetTicks();
        auto last = std::find_if(A.last_notice.begin(), A.last_notice.end(), [&](auto& n) { return n.first == c->id; });
        if (last != A.last_notice.end() && now - last->second < (Uint32)A.store.set.motion_gap * 1000) continue;
        if (last == A.last_notice.end()) A.last_notice.push_back({c->id, now});
        else last->second = now;
        const time_t t = time(nullptr);
        struct tm tm;
        localtime_r(&t, &tm);
        char ts[16];
        strftime(ts, sizeof ts, "%H:%M:%S", &tm);
        A.notifier.send(c->name, trs("Motion detected at ") + ts, c->id);
    }
    // streams that have to stand in for a refused recording connection
    for (auto& v : A.views) {
        MotionWatch* w = watch_of(v->id);
        v->player->set_tap(w ? w->wanted_tap() : nullptr);
    }
    std::string id;
    while (A.notifier.take_click(id)) {
        for (int i = 0; i < (int)A.store.cams.size(); i++) {
            if (A.store.cams[(size_t)i].id != id) continue;
            if (A.grid) open_from_grid(i);
            else if (i != A.cur) open_camera(i);
        }
        SDL_RestoreWindow(A.win);
        SDL_RaiseWindow(A.win);
    }
}

// ------------------------------------------------------------------ keyring

namespace {

struct Job {
    enum Kind { Check, Load, Store, Remove } kind;
    std::string id, label, pw;
};
struct Done {
    Job job;
    bool ok = false, found = false;
    std::string err;
};

// The keyring may ask for its password and block for minutes, hence the separate thread.
struct Worker {
    std::thread th;
    std::mutex mx;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::deque<Done> done;
    bool quit = false, busy = false;

    void push(Job j) {
        {
            std::lock_guard<std::mutex> lk(mx);
            jobs.push_back(std::move(j));
            if (!th.joinable()) th = std::thread([this] { run(); });
        }
        cv.notify_all();
    }
    void run() {
        for (;;) {
            Done d;
            {
                std::unique_lock<std::mutex> lk(mx);
                busy = false;
                cv.notify_all();
                cv.wait(lk, [&] { return quit || !jobs.empty(); });
                if (jobs.empty()) return;
                d.job = jobs.front();
                jobs.pop_front();
                busy = true;
            }
            switch (d.job.kind) {
                case Job::Check: d.ok = keyring_reachable(d.err); break;
                case Job::Load: d.ok = keyring_lookup(d.job.id, d.job.pw, d.found, d.err); break;
                case Job::Store: {
                    // written, read back and compared before the file gives the password up
                    std::string back;
                    d.ok = keyring_store(d.job.id, d.job.label, d.job.pw, d.err) && keyring_lookup(d.job.id, back, d.found, d.err) &&
                           d.found && back == d.job.pw;
                    break;
                }
                case Job::Remove: d.ok = keyring_remove(d.job.id, d.err); break;
            }
            {
                std::lock_guard<std::mutex> lk(mx);
                done.push_back(std::move(d));
            }
            wake();
        }
    }
    void stop() {
        if (!th.joinable()) return;
        {
            std::unique_lock<std::mutex> lk(mx);
            quit = true;
            cv.notify_all();
            // let short work finish, but do not wait for a password prompt
            cv.wait_for(lk, std::chrono::milliseconds(1500), [&] { return jobs.empty() && !busy; });
            jobs.clear();
        }
        keyring_cancel();
        th.join();
    }
};

Worker g_worker;
std::map<std::string, std::string> g_errors;  // camera id -> message

}  // namespace

bool keyring_possible() { return !A.store.portable && !A.store.custom_path && keyring_loaded(); }

std::string secrets_error(const std::string& id) {
    auto i = g_errors.find(id);
    return i == g_errors.end() ? "" : i->second;
}

void secrets_store(const std::string& id) {
    const Camera* c = cam_by_id(id);
    if (!c || !A.store.set.use_keyring || c->in_keyring || c->password.empty() || !keyring_possible()) return;
    g_worker.push({Job::Store, id, "Tapo Desktop: " + c->name, c->password});
}

void secrets_reload(const std::string& id) {
    g_errors.erase(id);
    g_worker.push({Job::Load, id, "", ""});
}

void secrets_remove(const std::string& id) {
    g_errors.erase(id);
    g_worker.push({Job::Remove, id, "", ""});
}

void secrets_start() {
    bool any = false;
    for (auto& c : A.store.cams) {
        if (c.in_keyring) secrets_reload(c.id);
        else if (!c.password.empty()) {
            any = true;
            secrets_store(c.id);  // left over from an attempt that failed
        }
    }
    if (any && !A.store.set.keyring_asked && keyring_possible()) g_worker.push({Job::Check, "", "", ""});
}

void secrets_use(bool on) {
    A.store.set.keyring_asked = true;
    A.keyring_offer = false;
    if (on == A.store.set.use_keyring) {
        A.store.save();
        return;
    }
    if (on) {
        A.store.set.use_keyring = true;
        A.store.save();
        for (auto& c : A.store.cams) secrets_store(c.id);
        return;
    }
    // back into the file: written there first, removed from the keyring afterwards
    for (auto& c : A.store.cams)
        if (c.in_keyring && c.pw_missing) {
            notify(tr("Not all passwords could be read from the keyring. Nothing was changed."));
            return;
        }
    std::vector<std::string> moved;
    for (auto& c : A.store.cams)
        if (c.in_keyring) {
            c.in_keyring = false;
            moved.push_back(c.id);
        }
    A.store.set.use_keyring = false;
    if (!A.store.save()) {
        for (auto& id : moved) cam_by_id(id)->in_keyring = true;
        A.store.set.use_keyring = true;
        notify(tr("Could not save ") + A.store.path);
        return;
    }
    for (auto& id : moved) secrets_remove(id);
}

static void secrets_poll() {
    for (;;) {
        Done d;
        {
            std::lock_guard<std::mutex> lk(g_worker.mx);
            if (g_worker.done.empty()) return;
            d = std::move(g_worker.done.front());
            g_worker.done.pop_front();
        }
        Camera* c = cam_by_id(d.job.id);
        switch (d.job.kind) {
            case Job::Check:
                if (d.ok && !A.store.set.keyring_asked) A.keyring_offer = true;
                else if (!d.ok) logf("keyring: %s", d.err.c_str());
                break;
            case Job::Load:
                if (!c || !c->pw_missing) break;
                if (d.ok && d.found) {
                    c->password = d.job.pw;
                    c->pw_missing = false;
                    g_errors.erase(c->id);
                    if (view_of(c->id)) sync_views();
                    if (cur_cam() == c) open_camera(A.cur);
                    sync_watches();
                } else {
                    if (!d.err.empty()) logf("keyring: %s", d.err.c_str());
                    g_errors[c->id] = d.ok ? tr("The password is missing in the keyring. Please enter it again under \"Edit camera\".")
                                           : tr("The keyring is locked or not available.");
                }
                break;
            case Job::Store:
                if (!c) {  // removed in the meantime
                    secrets_remove(d.job.id);
                    break;
                }
                if (!A.store.set.use_keyring || c->password != d.job.pw) break;
                if (d.ok) {
                    c->in_keyring = true;
                    if (!A.store.save()) c->in_keyring = false;  // the file still has the password
                } else {
                    logf("keyring: %s", d.err.c_str());
                    notify(tr("The keyring did not accept the password. It stays in the configuration file."));
                }
                break;
            case Job::Remove: break;
        }
    }
}

void background_poll() {
    secrets_poll();
    motion_poll();
}

void background_shutdown() {
    for (auto& w : A.watches) w->request_stop();
    for (auto& w : A.dying_watches) w->request_stop();
    A.watches.clear();
    A.dying_watches.clear();
    A.notifier.stop();
    g_worker.stop();
}
