// Tapo Desktop Client – motion reported by the camera: notifications and clips
#include "motion.h"
#include "onvif.h"
#include "player.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/time.h>
}
#include <SDL.h>

#include <algorithm>
#include <unistd.h>

MotionWatch::MotionWatch(const Camera& cam, const Settings& s, uint32_t wake_event) : cam_(cam), set_(s), wake_(wake_event) {
    if (cam.motion_record) {
        clip_ = std::make_shared<ClipBuffer>(s.media_dir + "/" + kMotionDir, sanitize_filename(cam.name), s.clip_pre, s.clip_post,
                                             s.clip_limit_gb);
        rec_done_ = false;
        rec_th_ = std::thread(&MotionWatch::record, this);
    }
    ev_th_ = std::thread(&MotionWatch::events, this);
}

MotionWatch::~MotionWatch() {
    quit_ = true;
    if (ev_th_.joinable()) ev_th_.join();
    if (rec_th_.joinable()) rec_th_.join();
}

bool MotionWatch::matches(const Camera& c, const Settings& s) const {
    return c.host == cam_.host && c.user == cam_.user && c.password == cam_.password && c.name == cam_.name &&
           c.rtsp_port == cam_.rtsp_port && c.onvif_port == cam_.onvif_port && c.stream_hd == cam_.stream_hd &&
           c.motion_record == cam_.motion_record && s.media_dir == set_.media_dir && s.transport == set_.transport &&
           s.clip_pre == set_.clip_pre && s.clip_post == set_.clip_post && s.clip_limit_gb == set_.clip_limit_gb;
}

void MotionWatch::wake() {
    SDL_Event e{};
    e.type = wake_;
    SDL_PushEvent(&e);
}

bool MotionWatch::pause(int ms) {
    for (int i = 0; i < ms / 50 && !quit_; i++) usleep(50000);
    return !quit_;
}

bool MotionWatch::take_event() { return event_.exchange(false); }

bool MotionWatch::active() { return last_motion_ != 0 && av_gettime_relative() - last_motion_ < 5000000; }

MotionState MotionWatch::state(std::string& detail) {
    std::lock_guard<std::mutex> lk(mx_);
    detail = detail_;
    return state_;
}

std::string MotionWatch::clip_problem() { return clip_ ? clip_->problem() : ""; }

std::shared_ptr<ClipBuffer> MotionWatch::wanted_tap() { return use_tap_ ? clip_ : nullptr; }

void MotionWatch::events() {
    EventSub sub(cam_, quit_);
    int fails = 0;
    bool open = false;
    auto set_state = [&](MotionState st, const std::string& d) {
        {
            std::lock_guard<std::mutex> lk(mx_);
            if (state_ == st && detail_ == d) return;
            state_ = st;
            detail_ = d;
        }
        logf("motion (%s): %s %s", cam_.name.c_str(),
             st == MotionState::Ready ? "ready" : st == MotionState::Unsupported ? "not supported" : "no connection:", d.c_str());
        wake();
    };
    while (!quit_) {
        std::string err;
        EventSub::Result r;
        if (!open) {
            r = sub.open(err);
            if (r == EventSub::Result::Ok) {
                open = true;
                set_state(MotionState::Ready, "");
            }
        } else {
            bool motion = false;
            r = sub.pull(motion, err);
            if (r == EventSub::Result::Ok) {
                fails = 0;
                if (motion) {
                    last_motion_ = av_gettime_relative();
                    if (clip_ && clip_on_motion_) clip_->motion();
                    event_ = true;
                    wake();
                }
                // an answer without delay must not become a busy loop
                pause(motion ? 200 : 100);
                continue;
            }
            open = false;  // subscribe again
            if (fails == 0) {
                fails = 1;
                continue;  // subscriptions end now and then; that is not worth a message
            }
        }
        if (r == EventSub::Result::Ok || quit_) continue;
        fails++;
        set_state(r == EventSub::Result::Unsupported   ? MotionState::Unsupported
                  : r == EventSub::Result::LoginFailed ? MotionState::LoginFailed
                                                       : MotionState::Failed,
                  err);
        // repeated wrong logins would lock the account; a camera without events will not learn it
        pause(r == EventSub::Result::Failed ? std::min(2000 * fails, 30000) : 300000);
    }
    sub.close();
    ev_done_ = true;
}

int MotionWatch::interrupt_cb(void* o) {
    auto* m = static_cast<MotionWatch*>(o);
    return m->quit_ || av_gettime_relative() - m->last_io_ > m->io_timeout_;
}

// The muxer needs the picture size, which the RTSP description does not give: decode the
// first key frame, and nothing after it.
static bool read_size(AVCodecParameters* cp, const AVPacket* key) {
    const AVCodec* c = avcodec_find_decoder(cp->codec_id);
    AVCodecContext* d = c ? avcodec_alloc_context3(c) : nullptr;
    if (!d) return false;
    avcodec_parameters_to_context(d, cp);
    d->thread_count = 1;
    AVFrame* f = av_frame_alloc();
    if (avcodec_open2(d, c, nullptr) >= 0 && avcodec_send_packet(d, key) >= 0) {
        avcodec_send_packet(d, nullptr);
        if (avcodec_receive_frame(d, f) >= 0) {
            cp->width = f->width;
            cp->height = f->height;
        } else if (d->width > 0) {
            cp->width = d->width;
            cp->height = d->height;
        }
    }
    av_frame_free(&f);
    avcodec_free_context(&d);
    return cp->width > 0 && cp->height > 0;
}

void MotionWatch::record() {
    int refused = 0;
    while (!quit_) {
        last_io_ = av_gettime_relative();
        io_timeout_ = 10000000;
        int err = 0;
        AVPacket* pkt = av_packet_alloc();
        bool ready = false;
        AVFormatContext* fmt = rtsp_open(cam_, set_, false, AVIOInterruptCB{interrupt_cb, this}, err);
        if (fmt) {
            const int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
            const int ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
            last_io_ = av_gettime_relative();
            while (!quit_ && vi >= 0 && av_read_frame(fmt, pkt) >= 0) {
                last_io_ = av_gettime_relative();
                const int kind = pkt->stream_index == vi ? 0 : pkt->stream_index == ai ? 1 : -1;
                if (!ready && kind == 0 && (pkt->flags & AV_PKT_FLAG_KEY)) {
                    AVStream *v = fmt->streams[vi], *a = ai >= 0 ? fmt->streams[ai] : nullptr;
                    if (v->codecpar->width > 0 || read_size(v->codecpar, pkt)) {
                        use_tap_ = false;
                        wake();
                        clip_->stream(this, v->codecpar, a ? a->codecpar : nullptr, {v->time_base.num, v->time_base.den},
                                      a ? Rational{a->time_base.num, a->time_base.den} : Rational{});
                        ready = true;
                        refused = 0;
                        logf("motion clips (%s): own connection", cam_.name.c_str());
                    }
                }
                if (ready && kind >= 0) clip_->packet(this, pkt, kind);
                av_packet_unref(pkt);
            }
            if (ready) clip_->end_stream(this);
            avformat_close_input(&fmt);
        }
        av_packet_free(&pkt);
        if (quit_) break;
        if (ready) {
            pause(1000);
            continue;
        }
        refused++;
        if (refused == 3 && !use_tap_) {
            logf("motion clips (%s): no connection of their own, using the displayed stream", cam_.name.c_str());
            use_tap_ = true;
            wake();
        }
        pause(refused < 3 ? 3000 : 120000);
    }
    rec_done_ = true;
}
