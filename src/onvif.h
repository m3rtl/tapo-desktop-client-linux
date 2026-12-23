// Tapo Desktop Client – ONVIF: discovery, login check, pan/tilt
#pragma once
#include "app.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct Discovered {
    std::string host;
    int onvif_port = 2020;
    std::string model;  // e.g. "C200" (from WS-Discovery scopes)
};

// WS-Discovery multicast probe + TCP sweep of the local /24 networks (port 2020).
std::vector<Discovered> onvif_discover(int timeout_ms);

// Verifies the camera account via ONVIF. Returns true on success; msg is human readable.
bool onvif_check_login(const Camera& cam, std::string& msg);

// Events of one camera over an ONVIF PullPoint subscription. Belongs to one thread.
class EventSub {
public:
    enum class Result { Ok, Failed, Unsupported, LoginFailed };
    EventSub(const Camera& cam, const std::atomic<bool>& quit) : cam_(cam), quit_(quit) {}
    Result open(std::string& err);
    // Waits for events (up to half a minute). motion = motion was reported.
    Result pull(bool& motion, std::string& err);
    void close();

private:
    int post(const std::string& body, std::string& resp, int timeout_ms, bool event_url);
    Camera cam_;
    const std::atomic<bool>& quit_;
    long long offset_ = 0, renew_at_ = 0;
    int port_ = 0;
    std::string path_;
    bool open_ = false;
};
// Motion in the answer to PullMessages; exposed for tests.
bool onvif_motion_in(const std::string& xml);

struct PresetInfo {
    std::string token, name;
    bool has_pos = false;
    float x = 0, y = 0;
};

class Ptz {
public:
    ~Ptz() { close(); }
    void open(const Camera& cam);
    void close();
    void move(float x, float y);  // velocity -1..1; (0,0) = stop
    void goto_preset(int index);
    // Changes on the camera; the list is read again afterwards. The outcome comes through
    // take_result() as a translated sentence.
    void save_preset(const std::string& name);                          // current position, new entry
    void overwrite_preset(const std::string& token);                    // current position, same name
    void rename_preset(const std::string& token, const std::string& name);  // moves there and back
    void remove_preset(const std::string& token);
    bool take_result(std::string& msg);
    bool busy();  // a change is being made

    void request_close();                  // close() without waiting
    bool finished() const { return done_; }

    bool available();
    std::vector<PresetInfo> presets();
    std::string message();

private:
    struct Cmd {
        enum Kind { None, Move, Stop, Preset, Save, Overwrite, Rename, Remove } kind = None;
        float x = 0, y = 0;
        int index = 0;
        std::string token, name;
    };
    void push_edit(Cmd c);
    void edit(const Cmd& c);
    void rename(const Cmd& c);
    bool load_presets(std::vector<PresetInfo>& out);
    bool position(float& x, float& y);
    bool pause(int ms);  // false when closing
    void run();
    bool init();
    bool call(const std::string& body, std::string& resp, int timeout_ms = 4000);
    void set_msg(const std::string& m);

    Camera cam_;
    std::thread th_;
    std::mutex mx_;
    std::condition_variable cv_;
    std::atomic<bool> quit_{false}, done_{true};
    bool has_cmd_ = false;
    Cmd cmd_;               // movement: the newest command replaces the previous one
    std::deque<Cmd> edits_;  // changes to presets: every one counts
    bool busy_ = false;
    std::deque<std::string> results_;

    // guarded by mx_
    bool ok_ = false;
    std::string msg_;
    std::vector<PresetInfo> presets_;

    // worker-thread only
    bool inited_ = false;
    std::chrono::steady_clock::time_point last_move_{};  // ptz thread only
    bool moving_ = false;
    std::string profile_;
    long long offset_ = 0;
};
