// Tapo Desktop Client – RTSP player
#include "player.h"
#include "detect.h"
#include "i18n.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
}
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

static std::string averr(int e) {
    char b[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(e, b, sizeof b);
    return b;
}

// percent-encode characters that would break the user:password@host syntax
static std::string url_userinfo(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == ':' || c == '@' || c == '/' || c == '?' || c == '#' || c == '%' || c == '[' || c == ']' ||
            c <= 0x20 || c >= 0x7f) {
            char b[4];
            snprintf(b, sizeof b, "%%%02X", c);
            o += b;
        } else {
            o += (char)c;
        }
    }
    return o;
}

AVFormatContext* rtsp_open(const Camera& cam, const Settings& set, bool sd, const AVIOInterruptCB& cb, int& err) {
    const std::string url = "rtsp://" + url_userinfo(cam.user) + ":" + url_userinfo(cam.password) + "@" + cam.host + ":" +
                            std::to_string(cam.rtsp_port) + "/" + (sd ? cam.stream_sd : cam.stream_hd);
    AVFormatContext* fmt = avformat_alloc_context();
    fmt->interrupt_callback = cb;
    AVDictionary* o = nullptr;
    av_dict_set(&o, "rtsp_transport", set.transport.c_str(), 0);
    av_dict_set(&o, "fflags", "nobuffer+discardcorrupt", 0);
    av_dict_set(&o, "flags", "low_delay", 0);
    // TCP is in-order: no reorder queue / delay needed. UDP keeps a small one.
    if (set.transport == "tcp") {
        av_dict_set(&o, "reorder_queue_size", "0", 0);
    } else {
        av_dict_set(&o, "max_delay", "300000", 0);
        av_dict_set(&o, "reorder_queue_size", "16", 0);
    }
    av_dict_set(&o, "timeout", "5000000", 0);
    av_dict_set(&o, "user_agent", APP_NAME, 0);
    err = avformat_open_input(&fmt, url.c_str(), nullptr, &o);
    av_dict_free(&o);
    return err < 0 ? nullptr : fmt;  // freed by avformat_open_input on failure
}

// ------------------------------------------------------- hardware decoding

// Some drivers never return from a call. A thread cannot be freed from that, so every call into
// the driver is timed and a watcher starts the program again without hardware decoding.
static std::atomic<int64_t> g_gpu_calls[32];  // start time of the running calls, 0 = free
static std::atomic<bool> g_leaving{false};
static char** g_argv = nullptr;
static std::string g_exe;  // looked up early: an update may replace the file meanwhile
static constexpr int64_t kGpuStall = 5000000;

struct GpuCall {
    std::atomic<int64_t>* slot = nullptr;
    explicit GpuCall(bool on = true) {
        if (!on) return;
        for (auto& s : g_gpu_calls) {
            int64_t free = 0;
            if (s.compare_exchange_strong(free, av_gettime_relative())) {
                slot = &s;
                return;
            }
        }
    }
    ~GpuCall() {
        if (slot) *slot = 0;
    }
    GpuCall(const GpuCall&) = delete;
    GpuCall& operator=(const GpuCall&) = delete;
};

static void gpu_watch() {
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        bool stuck = false;
        for (auto& s : g_gpu_calls) {
            const int64_t t = s;
            if (t && av_gettime_relative() - t > kGpuStall) stuck = true;
        }
        if (!stuck) continue;
        if (g_leaving) _exit(0);
        logf("the graphics driver does not answer, restarting without hardware decoding");
        setenv(kGpuStallEnv, "1", 1);
        // connections must not survive: the camera allows only a few
        for (int fd = 3, n = (int)sysconf(_SC_OPEN_MAX); fd < std::min(n, 65536); fd++) fcntl(fd, F_SETFD, FD_CLOEXEC);
        if (g_argv) execv(g_exe.c_str(), g_argv);
        _exit(1);
    }
}

void gpu_watch_setup(char** argv) {
    g_exe = exe_path();
    g_argv = argv;
}
void gpu_watch_leaving() { g_leaving = true; }

// One VAAPI device for all cameras; opened when the first stream asks for it.
static AVBufferRef* vaapi_device() {
    static AVBufferRef* dev = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        std::thread(gpu_watch).detach();
        GpuCall call;
        const int old = av_log_get_level();
        if (old < AV_LOG_INFO) av_log_set_level(AV_LOG_QUIET);  // a missing driver is not an error
        const int r = av_hwdevice_ctx_create(&dev, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0);
        av_log_set_level(old);
        if (r < 0) {
            dev = nullptr;
            logf("hardware decoding not available (%s), using the CPU", averr(r).c_str());
        } else {
            logf("hardware decoding: VAAPI");
        }
    });
    return dev;
}

static AVPixelFormat pick_vaapi(AVCodecContext* c, const AVPixelFormat* list) {
    // small pictures: copying them back costs more than decoding them on the CPU
    if (c->coded_height >= 700)
        for (const AVPixelFormat* p = list; *p != AV_PIX_FMT_NONE; p++)
            if (*p == AV_PIX_FMT_VAAPI) return *p;
    for (const AVPixelFormat* p = list; *p != AV_PIX_FMT_NONE; p++)
        if (*p != AV_PIX_FMT_VAAPI) return *p;
    return AV_PIX_FMT_NONE;
}

void Player::open(const Camera& cam, const Settings& s, bool sd) {
    close();
    cam_ = cam;
    set_ = s;
    sd_ = sd;
    quit_ = false;
    reconnect_req_ = false;
    live_ = false;
    done_ = false;
    hw_broken_ = false;
    {
        std::lock_guard<std::mutex> lk(mx_);
        look_ = cam.look;
        if (!frame_) frame_ = av_frame_alloc();
        av_frame_unref(frame_);
        av_frame_free(&raw_);
        frame_new_ = false;
        status_ = tr("Connecting…");
    }
    th_ = std::thread(&Player::run, this);
}

void Player::close() {
    if (th_.joinable()) {
        quit_ = true;
        th_.join();
    }
    live_ = false;
    std::lock_guard<std::mutex> lk(mx_);
    if (frame_) av_frame_free(&frame_);
    av_frame_free(&raw_);
    frame_new_ = false;
}

void Player::set_quality(bool sd) {
    sd_ = sd;
    reconnect_req_ = true;
}

std::string Player::status() {
    std::lock_guard<std::mutex> lk(mx_);
    return status_;
}

void Player::set_status(const std::string& s) {
    {
        std::lock_guard<std::mutex> lk(mx_);
        if (status_ == s) return;
        status_ = s;
    }
    logf("%s", s.c_str());
    SDL_Event e{};
    e.type = wake_event_;
    SDL_PushEvent(&e);
}

AVFrame* Player::fetch_frame(AVFrame** raw) {
    std::lock_guard<std::mutex> lk(mx_);
    *raw = nullptr;
    if (!frame_new_ || !frame_) return nullptr;
    AVFrame* f = av_frame_alloc();
    av_frame_move_ref(f, frame_);
    *raw = raw_;
    raw_ = nullptr;
    frame_new_ = false;
    return f;
}

void Player::publish(AVFrame* f, AVFrame* raw) {
    bool wake;
    {
        std::lock_guard<std::mutex> lk(mx_);
        av_frame_free(&raw_);
        raw_ = raw;
        if (!frame_) return;
        av_frame_unref(frame_);
        av_frame_move_ref(frame_, f);
        wake = !frame_new_;
        frame_new_ = true;
    }
    if (wake) {
        SDL_Event e{};
        e.type = wake_event_;
        SDL_PushEvent(&e);
    }
}

bool Player::show(AVFrame* f) {
    if (f->hw_frames_ctx) {
        AVFrame* sw = av_frame_alloc();
        int r;
        {
            GpuCall call;
            r = av_hwframe_transfer_data(sw, f, 0);
        }
        if (r < 0) {
            av_frame_free(&sw);
            return false;
        }
        av_frame_copy_props(sw, f);
        av_frame_unref(f);
        av_frame_move_ref(f, sw);
        av_frame_free(&sw);
    }
    if (DetectHub* hub = detect_) hub->submit(cam_.id, f);
    if (hidden_) {
        av_frame_unref(f);
        return true;
    }
    Look l;
    {
        std::lock_guard<std::mutex> lk(mx_);
        l = look_;
    }
    if (!l.filters()) {
        filter_.reset();
        publish(f, nullptr);  // moves the reference out of f
        return true;
    }
    const int64_t t0 = av_gettime_relative();
    if (AVFrame* out = filter_.process(f, l)) {
        AVFrame* raw = av_frame_alloc();
        av_frame_move_ref(raw, f);
        publish(out, raw);
        av_frame_free(&out);
        const float ms = (float)(av_gettime_relative() - t0) / 1000;
        std::lock_guard<std::mutex> lk(mx_);
        stats_.filter_ms = stats_.filter_ms <= 0 ? ms : stats_.filter_ms * 0.9f + ms * 0.1f;
    } else {
        publish(f, nullptr);
    }
    return true;
}

void Player::set_look(const Look& l) {
    std::lock_guard<std::mutex> lk(mx_);
    look_ = l;
    if (!l.filters()) stats_.filter_ms = 0;
}

void Player::set_tap(std::shared_ptr<ClipBuffer> t) {
    std::lock_guard<std::mutex> lk(mx_);
    tap_ = std::move(t);
}

void Player::set_recording(bool on, const std::string& dir, const std::string& prefix) {
    {
        std::lock_guard<std::mutex> lk(mx_);
        rec_dir_ = dir;
        rec_prefix_ = prefix;
    }
    rec_want_ = on;
}

std::string Player::recording_file() {
    std::lock_guard<std::mutex> lk(mx_);
    return rec_file_;
}

int Player::interrupt_cb(void* opaque) {
    auto* p = static_cast<Player*>(opaque);
    if (p->quit_ || p->reconnect_req_) return 1;
    if (av_gettime_relative() - p->last_io_ > p->io_timeout_) {
        p->timed_out_ = true;
        return 1;
    }
    return 0;
}

void Player::run() {
    int fails = 0, sw = 0;  // fails: backoff counter; sw: failures since the last HD/SD switch
    while (!quit_) {
        reconnect_req_ = false;
        bool got = false;
        session(got);
        live_ = false;
        if (quit_) break;
        if (reconnect_req_) {
            fails = sw = 0;
            continue;
        }
        if (got) fails = sw = 0;
        fails++;
        sw++;
        std::string why = status();
        double delay;
        if (failover_ && set_.failover_after > 0 && sw >= set_.failover_after) {
            sd_ = !sd_;
            sw = 0;
            delay = 0.5;
            set_status(why + tr(" – switching to ") + (sd_ ? "SD" : "HD"));
        } else {
            // retry quickly after a dropped live stream; never for a camera that did not connect
            delay = (got && fails == 1) ? 0.25 : std::min(1.5 * fails, 10.0);
            char b[64];
            snprintf(b, sizeof b, "%s%.0f s", tr(" – retrying in "), std::max(1.0, std::ceil(delay)));
            set_status(why + b);
        }
        for (int i = 0; i < (int)(delay * 20) && !quit_ && !reconnect_req_; i++) usleep(50000);
    }
    done_ = true;
}

void Player::session(bool& got) {
    const bool sd = sd_;
    const std::string label = sd ? "SD" : "HD";
    set_status(tr("Connecting to ") + cam_.name + " (" + label + ") …");

    AVFormatContext* fmt = nullptr;
    AVCodecContext *vdec = nullptr, *adec = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* fr = nullptr;
    SDL_AudioDeviceID adev = 0;
    bool adev_tried = false;
    int vi = -1, ai = -1;
    std::string fail;
    bool hw = false;          // decoder may use the graphics card
    int hw_errors = 0, hw_silent = 0;
    std::shared_ptr<ClipBuffer> tap;  // the buffer that was told about this stream

    timed_out_ = false;
    last_io_ = av_gettime_relative();
    io_timeout_ = (int64_t)(set_.startup_timeout * 1e6);

    const int64_t t_open = av_gettime_relative();
    int64_t t_info = t_open;
    int64_t sec_t0 = 0, sec_bytes = 0, sec_frames = 0;  // 1 s window for fps / kbps
    bool first_pkt = false, gpu_shown = false;
    {
        std::lock_guard<std::mutex> lk(mx_);
        stats_ = StreamStats{};
    }

    int r = 0;
    fmt = rtsp_open(cam_, set_, sd, AVIOInterruptCB{interrupt_cb, this}, r);
    if (!fmt) {
        if (r == AVERROR_HTTP_UNAUTHORIZED || r == AVERROR_HTTP_FORBIDDEN) fail = tr("login failed – check the camera account");
        else if (timed_out_) fail = tr("no answer from camera");
        else fail = averr(r);
        goto out;
    }
    {
        // The SDP already carries codec ids, H.264/H.265 parameter sets (-> extradata) and G.711 audio
        // parameters. Probing is only needed when that is missing; the decoder copes with size 0 until
        // the first frame.
        bool sdp_ok = false;
        for (unsigned i = 0; i < fmt->nb_streams; i++) {
            const AVCodecParameters* cp = fmt->streams[i]->codecpar;
            if (cp->codec_type == AVMEDIA_TYPE_VIDEO && cp->extradata_size > 0 &&
                (cp->codec_id == AV_CODEC_ID_H264 || cp->codec_id == AV_CODEC_ID_HEVC))
                sdp_ok = true;
        }
        if (!sdp_ok) {
            fmt->probesize = 500000;
            fmt->max_analyze_duration = 500000;
            if ((r = avformat_find_stream_info(fmt, nullptr)) < 0) {
                fail = timed_out_ ? trs("no answer from camera") : averr(r);
                goto out;
            }
        }
        t_info = av_gettime_relative();
        logf("stream: open %d ms, %s", (int)((t_info - t_open) / 1000), sdp_ok ? "SDP parameters" : "probed");
    }
    {
        const AVCodec* vc = nullptr;
        vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &vc, 0);
        if (vi < 0 || !vc) {
            fail = tr("no supported video stream");
            goto out;
        }
        vdec = avcodec_alloc_context3(vc);
        avcodec_parameters_to_context(vdec, fmt->streams[vi]->codecpar);
        // slice threading adds no frame delay (frame threading adds threads-1 frames)
        vdec->flags |= AV_CODEC_FLAG_LOW_DELAY;
        vdec->thread_count = std::max(1, set_.decoder_threads);
        vdec->thread_type = FF_THREAD_SLICE;
        vdec->flags2 |= AV_CODEC_FLAG2_FAST;
        if (set_.hw_decode && !hw_broken_)
            if (AVBufferRef* dev = vaapi_device()) {
                vdec->hw_device_ctx = av_buffer_ref(dev);
                vdec->get_format = pick_vaapi;
                vdec->thread_count = 1;  // the graphics card does the work
                hw = true;
            }
        if ((r = avcodec_open2(vdec, vc, nullptr)) < 0) {
            fail = tr("video decoder: ") + averr(r);
            goto out;
        }
        {
            std::lock_guard<std::mutex> lk(mx_);
            stats_.codec = vc->id == AV_CODEC_ID_HEVC ? "H.265" : "H.264";
        }

        const AVCodec* ac = nullptr;
        ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, vi, &ac, 0);
        if (ai >= 0 && ac) {
            adec = avcodec_alloc_context3(ac);
            avcodec_parameters_to_context(adec, fmt->streams[ai]->codecpar);
            if (avcodec_open2(adec, ac, nullptr) < 0 ||
                (adec->sample_fmt != AV_SAMPLE_FMT_S16 && adec->sample_fmt != AV_SAMPLE_FMT_S16P) ||
                adec->ch_layout.nb_channels < 1 || adec->sample_rate <= 0) {
                avcodec_free_context(&adec);
            }
        }
        if (!adec) ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, vi, nullptr, 0);  // still record it
        for (unsigned i = 0; i < fmt->nb_streams; i++)
            if ((int)i != vi && (int)i != ai) fmt->streams[i]->discard = AVDISCARD_ALL;

    }

    pkt = av_packet_alloc();
    fr = av_frame_alloc();
    io_timeout_ = (int64_t)(set_.stall_timeout * 1e6);
    last_io_ = av_gettime_relative();

    while (!quit_ && !reconnect_req_) {
        // recording control (start/stop requested by the UI)
        if (rec_want_ && !rec_.is_open() && got) rec_open(fmt, vi, ai);  // after the first frame: size is known
        else if (!rec_want_ && rec_.is_open()) rec_close();

        // only the selected camera holds an audio device
        if (audio_ && adec && !adev && !adev_tried && SDL_WasInit(SDL_INIT_AUDIO)) {
            adev_tried = true;
            SDL_AudioSpec want{}, have{};
            want.freq = adec->sample_rate;
            want.format = AUDIO_S16SYS;
            want.channels = (Uint8)std::min(adec->ch_layout.nb_channels, 2);
            want.samples = adec->sample_rate <= 16000 ? 256 : 512;  // ~32 ms device buffer
            adev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
            if (adev) SDL_PauseAudioDevice(adev, muted_ ? 1 : 0);
            else logf("audio: %s", SDL_GetError());
        } else if (!audio_) {
            if (adev) SDL_CloseAudioDevice(adev);
            adev = 0;
            adev_tried = false;
        }

        // motion clips from this connection
        if (got) {
            std::shared_ptr<ClipBuffer> t;
            {
                std::lock_guard<std::mutex> lk(mx_);
                t = tap_;
            }
            if (t != tap) {
                if (tap) tap->end_stream(this);
                tap = t;
                if (tap) {
                    const AVStream *vs = fmt->streams[vi], *as = ai >= 0 ? fmt->streams[ai] : nullptr;
                    tap->stream(this, vs->codecpar, as ? as->codecpar : nullptr, {vs->time_base.num, vs->time_base.den},
                                as ? Rational{as->time_base.num, as->time_base.den} : Rational{});
                }
            }
        }

        r = av_read_frame(fmt, pkt);
        if (r < 0) {
            if (quit_ || reconnect_req_) break;
            fail = timed_out_ ? trs("stream stalled") : (r == AVERROR_EOF ? trs("stream ended") : averr(r));
            break;
        }
        last_io_ = av_gettime_relative();
        if (!first_pkt) {
            first_pkt = true;
            logf("stream: first packet %d ms after open", (int)((last_io_ - t_open) / 1000));
        }
        if (!sec_t0) sec_t0 = last_io_;
        sec_bytes += pkt->size;
        const int kind = pkt->stream_index == vi ? 0 : (pkt->stream_index == ai ? 1 : -1);
        if (rec_.is_open() && !rec_.write(pkt, kind)) {
            set_status(tr("Recording stopped: ") + rec_.error());
            rec_close();
            rec_want_ = false;
        }
        if (tap && kind >= 0) tap->packet(this, pkt, kind);

        if (pkt->stream_index == vi) {
            int sent;
            {
                GpuCall call(hw);
                sent = avcodec_send_packet(vdec, pkt);
            }
            if (hw) {
                // Some drivers accept the stream and then fail. Reconnecting without VAAPI brings a
                // key frame at once, so the picture is back within a moment.
                hw_errors = sent < 0 ? hw_errors + 1 : 0;
                if (hw_errors >= 5 || ++hw_silent > 60) {
                    logf("hardware decoding failed, using the CPU");
                    hw_broken_ = true;
                    reconnect_req_ = true;
                    break;
                }
            }
            if (sent >= 0) {
                while (avcodec_receive_frame(vdec, fr) >= 0) {
                    sec_frames++;
                    hw_silent = 0;
                    const bool gpu = fr->hw_frames_ctx != nullptr;
                    if (!got) {
                        got = true;
                        live_ = true;
                        int ms = (int)((av_gettime_relative() - t_open) / 1000);
                        logf("stream: first frame %d ms after open (info %d ms)", ms,
                             (int)((t_info - t_open) / 1000));
                        {
                            std::lock_guard<std::mutex> lk(mx_);
                            stats_.connect_ms = ms;
                            stats_.width = fr->width;
                            stats_.height = fr->height;
                        }
                        // the muxer needs the size, which the SDP does not give
                        AVCodecParameters* cp = fmt->streams[vi]->codecpar;
                        if (cp->width <= 0 || cp->height <= 0) {
                            cp->width = fr->width;
                            cp->height = fr->height;
                        }
                        set_status(cam_.name + " · " + label + " · " + std::to_string(fr->width) + "x" +
                                   std::to_string(fr->height));
                    }
                    if (gpu != gpu_shown) {
                        gpu_shown = gpu;
                        std::lock_guard<std::mutex> lk(mx_);
                        stats_.gpu = gpu;
                    }
                    if (!show(fr)) {
                        av_frame_unref(fr);
                        hw_silent = 1000;  // the copy from the graphics card failed
                    }
                }
            }
        } else if (pkt->stream_index == ai && adec && adev) {
            bool m = muted_;
            SDL_PauseAudioDevice(adev, m ? 1 : 0);
            if (avcodec_send_packet(adec, pkt) >= 0) {
                while (avcodec_receive_frame(adec, fr) >= 0) {
                    if (!m) {
                        int ch = std::min(fr->ch_layout.nb_channels, 2);
                        Uint32 bytes_per_sec = (Uint32)(adec->sample_rate * ch * 2);
                        // keep audio in sync with the video: drop the queue beyond 250 ms
                        if (SDL_GetQueuedAudioSize(adev) > bytes_per_sec / 4) SDL_ClearQueuedAudio(adev);
                        if (fr->format == AV_SAMPLE_FMT_S16) {
                            SDL_QueueAudio(adev, fr->data[0], (Uint32)(fr->nb_samples * ch * 2));
                        } else {  // planar -> interleaved
                            std::vector<int16_t> buf((size_t)fr->nb_samples * ch);
                            for (int s = 0; s < fr->nb_samples; s++)
                                for (int c = 0; c < ch; c++) buf[(size_t)s * ch + c] = ((int16_t*)fr->data[c])[s];
                            SDL_QueueAudio(adev, buf.data(), (Uint32)(buf.size() * 2));
                        }
                    } else {
                        SDL_ClearQueuedAudio(adev);
                    }
                    av_frame_unref(fr);
                }
            }
        }
        av_packet_unref(pkt);

        if (sec_t0 && last_io_ - sec_t0 >= 1000000) {
            double dt = (last_io_ - sec_t0) / 1e6;
            std::lock_guard<std::mutex> lk(mx_);
            stats_.fps = (float)(sec_frames / dt);
            stats_.kbps = (float)(sec_bytes * 8 / 1000.0 / dt);
            if (frame_ && frame_new_) {  // size of the latest image (rarely changes)
                stats_.width = frame_->width;
                stats_.height = frame_->height;
            }
            sec_t0 = last_io_;
            sec_frames = sec_bytes = 0;
        }
    }

out:
    if (tap) tap->end_stream(this);
    if (rec_.is_open()) rec_close();
    if (adev) SDL_CloseAudioDevice(adev);
    av_frame_free(&fr);
    av_packet_free(&pkt);
    {
        GpuCall call(hw);
        avcodec_free_context(&vdec);
    }
    avcodec_free_context(&adec);
    if (fmt) avformat_close_input(&fmt);
    {
        std::lock_guard<std::mutex> lk(mx_);
        stats_.fps = stats_.kbps = 0;
    }
    if (!fail.empty()) set_status(cam_.name + " (" + label + "): " + fail);
}

// ---------------------------------------------------------------- recording

void Player::rec_open(AVFormatContext* in, int vi, int ai) {
    std::string dir, prefix;
    {
        std::lock_guard<std::mutex> lk(mx_);
        dir = rec_dir_;
        prefix = rec_prefix_;
    }
    if (!mkdirs(dir, 0755)) {
        set_status(tr("Recording: cannot create ") + dir);
        rec_want_ = false;
        return;
    }
    std::string file = dir + "/" + prefix + "_" + timestamp_now() + ".mkv";
    const AVStream *v = in->streams[vi], *au = ai >= 0 ? in->streams[ai] : nullptr;
    if (!rec_.open(file, v->codecpar, au ? au->codecpar : nullptr, {v->time_base.num, v->time_base.den},
                   au ? Rational{au->time_base.num, au->time_base.den} : Rational{})) {
        set_status(tr("Recording failed: cannot write ") + file);
        rec_want_ = false;
        return;
    }
    {
        std::lock_guard<std::mutex> lk(mx_);
        rec_file_ = file;
    }
    logf("recording to %s", file.c_str());
}

void Player::rec_close() {
    rec_.close();
    std::string f;
    {
        std::lock_guard<std::mutex> lk(mx_);
        f = rec_file_;
        rec_file_.clear();
    }
    logf("recording saved: %s", f.c_str());
}

// ----------------------------------------------------------------- snapshot

bool save_jpeg(const AVFrame* src, const std::string& path, std::string& err) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    if (!codec) {
        err = tr("JPEG encoder missing");
        return false;
    }
    AVCodecContext* enc = avcodec_alloc_context3(codec);
    AVFrame* f = av_frame_alloc();
    AVPacket* pkt = av_packet_alloc();
    SwsContext* sws = nullptr;
    bool ok = false;

    bool full = src->format == AV_PIX_FMT_YUVJ420P ||
                (src->format == AV_PIX_FMT_YUV420P && src->color_range == AVCOL_RANGE_JPEG);
    if (full) {
        av_frame_ref(f, src);
    } else {
        f->format = AV_PIX_FMT_YUVJ420P;
        f->width = src->width;
        f->height = src->height;
        if (av_frame_get_buffer(f, 0) < 0) {
            err = tr("out of memory");
            goto done;
        }
        sws = sws_getContext(src->width, src->height, (AVPixelFormat)src->format, f->width, f->height,
                             AV_PIX_FMT_YUVJ420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws) {
            err = tr("unsupported pixel format");
            goto done;
        }
        sws_scale(sws, src->data, src->linesize, 0, src->height, f->data, f->linesize);
    }
    f->format = AV_PIX_FMT_YUVJ420P;
    f->color_range = AVCOL_RANGE_JPEG;
    f->pts = 0;
    f->quality = FF_QP2LAMBDA * 2;

    enc->width = f->width;
    enc->height = f->height;
    enc->time_base = AVRational{1, 25};
    enc->pix_fmt = AV_PIX_FMT_YUVJ420P;
    enc->color_range = AVCOL_RANGE_JPEG;
    enc->flags |= AV_CODEC_FLAG_QSCALE;
    enc->global_quality = FF_QP2LAMBDA * 2;
    if (avcodec_open2(enc, codec, nullptr) < 0) {
        err = tr("cannot open JPEG encoder");
        goto done;
    }
    if (avcodec_send_frame(enc, f) < 0 || avcodec_send_frame(enc, nullptr) < 0 ||
        avcodec_receive_packet(enc, pkt) < 0) {
        err = tr("JPEG encoding failed");
        goto done;
    }
    {
        size_t sl = path.rfind('/');
        if (sl != std::string::npos) mkdirs(path.substr(0, sl), 0755);
        FILE* fp = fopen(path.c_str(), "wb");
        if (!fp) {
            err = tr("cannot write ") + path;
            goto done;
        }
        ok = fwrite(pkt->data, 1, (size_t)pkt->size, fp) == (size_t)pkt->size;
        ok = (fclose(fp) == 0) && ok;
        if (!ok) err = tr("write error");
    }
done:
    sws_freeContext(sws);
    av_packet_free(&pkt);
    av_frame_free(&f);
    avcodec_free_context(&enc);
    return ok;
}

StreamStats Player::stats() {
    std::lock_guard<std::mutex> l(mx_);
    return stats_;
}
