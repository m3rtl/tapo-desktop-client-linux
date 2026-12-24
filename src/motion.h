// Tapo Desktop Client – motion reported by the camera: notifications and clips
#pragma once
#include "app.h"
#include "clip.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

enum class MotionState { Connecting, Ready, Unsupported, LoginFailed, Failed };

// Watches one camera, whether or not it is on screen: one thread waits for ONVIF events and,
// if clips are wanted, a second one keeps an HD connection for the pre-roll.
class MotionWatch {
public:
    MotionWatch(const Camera& cam, const Settings& s, uint32_t wake_event);
    ~MotionWatch();
    void request_stop() { quit_ = true; }
    bool finished() const { return ev_done_ && rec_done_; }

    const std::string& cam_id() const { return cam_.id; }
    // true if this watch already does what the settings ask for
    bool matches(const Camera& cam, const Settings& s) const;

    // Off: motion reported by the camera starts no clips, only clip() does.
    void set_clip_on_motion(bool on) { clip_on_motion_ = on; }
    void clip(unsigned tags) {  // the detection sees something
        if (clip_) clip_->motion(tags);
    }

    bool take_event();  // motion since the last call
    bool active();      // motion within the last seconds, for the display
    bool recording() { return clip_ && clip_->recording(); }
    MotionState state(std::string& detail);
    std::string clip_problem();
    // Set while the camera refuses a connection for clips: the displayed stream has to serve.
    std::shared_ptr<ClipBuffer> wanted_tap();

private:
    void events();
    void record();
    void wake();
    bool pause(int ms);
    static int interrupt_cb(void* opaque);

    Camera cam_;
    Settings set_;
    uint32_t wake_;
    std::atomic<bool> quit_{false}, ev_done_{false}, rec_done_{true}, event_{false}, use_tap_{false}, clip_on_motion_{true};
    std::atomic<int64_t> last_motion_{0}, last_io_{0}, io_timeout_{0};
    std::mutex mx_;
    MotionState state_ = MotionState::Connecting;
    std::string detail_;
    std::shared_ptr<ClipBuffer> clip_;
    std::thread ev_th_, rec_th_;
};
