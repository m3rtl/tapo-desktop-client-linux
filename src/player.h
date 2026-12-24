// Tapo Desktop Client – RTSP player thread (FFmpeg), audio (SDL), recording
#pragma once
#include "app.h"
#include "clip.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

struct AVFrame;
class DetectHub;
struct AVFormatContext;
struct AVPacket;
struct AVBufferRef;
struct AVIOInterruptCB;

// Opens the camera's RTSP stream with the settings for low delay. Returns nullptr and an
// AVERROR code on failure.
AVFormatContext* rtsp_open(const Camera& cam, const Settings& s, bool sd, const AVIOInterruptCB& cb, int& err);

// A graphics driver that hangs makes the program start again with this variable set.
inline constexpr const char* kGpuStallEnv = "TAPO_DESKTOP_GPU_STALLED";
void gpu_watch_setup(char** argv);  // arguments for that restart; call before the first stream
void gpu_watch_leaving();           // the program is ending: leave instead of starting again

struct StreamStats {
    int width = 0, height = 0;
    float fps = 0;           // decoded frames per second (smoothed)
    float kbps = 0;          // received video+audio bitrate (smoothed)
    std::string codec;       // "H.264", "H.265"
    bool gpu = false;        // decoded on the graphics card
    float filter_ms = 0;     // time spent on filters per picture (smoothed)
    int connect_ms = 0;      // time from open to the first decoded frame of this session
};

class Player {
public:
    explicit Player(uint32_t wake_event) : wake_event_(wake_event) {}
    ~Player() { close(); }

    void open(const Camera& cam, const Settings& s, bool sd);
    void close();
    void request_close() { quit_ = true; }  // close() without waiting
    bool finished() const { return done_; }
    bool opened() const { return th_.joinable(); }

    void set_quality(bool sd);
    bool quality_sd() const { return sd_; }
    void reconnect() { reconnect_req_ = true; }
    void set_muted(bool m) { muted_ = m; }
    bool muted() const { return muted_; }
    // Only the selected camera uses the sound card; the others do not even open it.
    void set_audio(bool on) { audio_ = on; }
    // Allows switching between HD and SD after repeated errors.
    void set_failover(bool on) { failover_ = on; }
    void set_look(const Look& l);
    // Hands every picture to the detection as well, before filters; nullptr = off.
    void set_detect(DetectHub* hub) { detect_ = hub; }
    // Without a display: the stream only serves the detection and the clips.
    void set_hidden(bool on) { hidden_ = on; }
    // Copies the received packets for motion clips when the camera refuses a second connection.
    void set_tap(std::shared_ptr<ClipBuffer> t);
    bool live() const { return live_; }
    std::string status();
    StreamStats stats();

    // Newest picture (caller owns it, free with av_frame_free) or nullptr. raw receives the
    // picture without filters if there are any, else nullptr.
    AVFrame* fetch_frame(AVFrame** raw);

    // recording into <dir>/<prefix>_<timestamp>.mkv (stream copy, no re-encoding)
    void set_recording(bool on, const std::string& dir, const std::string& prefix);
    bool recording_wanted() const { return rec_want_; }
    std::string recording_file();

private:
    void run();
    void session(bool& got_frame);
    void set_status(const std::string& s);
    void publish(AVFrame* f, AVFrame* raw);
    bool show(AVFrame* f);  // download from the graphics card, filter, publish
    void rec_open(AVFormatContext* in, int vi, int ai);
    void rec_close();
    static int interrupt_cb(void* opaque);

    uint32_t wake_event_;
    Camera cam_;
    Settings set_;
    std::thread th_;
    std::atomic<bool> quit_{false}, reconnect_req_{false}, sd_{false}, muted_{false}, live_{false};
    std::atomic<bool> timed_out_{false};
    std::atomic<bool> done_{true}, audio_{true}, failover_{true}, hidden_{false};
    std::atomic<DetectHub*> detect_{nullptr};
    std::atomic<int64_t> last_io_{0}, io_timeout_{0};

    std::mutex mx_;
    std::string status_;
    AVFrame *frame_ = nullptr, *raw_ = nullptr;
    bool frame_new_ = false;
    StreamStats stats_;  // guarded by mx_

    std::atomic<bool> rec_want_{false};
    std::string rec_dir_, rec_prefix_, rec_file_;  // guarded by mx_
    MkvWriter rec_;                                // player thread only

    Look look_;                          // guarded by mx_
    std::shared_ptr<ClipBuffer> tap_;    // guarded by mx_
    PictureFilter filter_;               // player thread only
    bool hw_broken_ = false;             // VAAPI failed with this camera: stay on the CPU
};

// Encodes a frame as JPEG. Returns false and sets err on failure.
bool save_jpeg(const AVFrame* frame, const std::string& path, std::string& err);
