// Tapo Desktop Client – MKV writer and the motion clip buffer with pre-roll
#include "clip.h"
#include "app.h"
#include "detect.h"
#include "i18n.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/time.h>
}

#include <algorithm>
#include <cctype>
#include <cstring>
#include <dirent.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

const char* const kMotionDir = "Bewegung";

static AVRational av(Rational r) { return AVRational{r.num, r.den}; }

// --------------------------------------------------------------- MKV writer

bool MkvWriter::open(const std::string& file, const AVCodecParameters* video, const AVCodecParameters* audio, Rational tbv,
                     Rational tba) {
    close();
    err_.clear();
    for (int attempt = audio ? 0 : 1; attempt < 2; attempt++) {
        AVFormatContext* o = nullptr;
        if (avformat_alloc_output_context2(&o, nullptr, "matroska", file.c_str()) < 0 || !o) break;
        map_[0] = map_[1] = -1;
        const AVCodecParameters* src[2] = {video, attempt == 0 ? audio : nullptr};
        const Rational tb[2] = {tbv, tba};
        for (int k = 0; k < 2; k++) {
            if (!src[k]) continue;
            AVStream* s = avformat_new_stream(o, nullptr);
            avcodec_parameters_copy(s->codecpar, src[k]);
            s->codecpar->codec_tag = 0;
            s->time_base = av(tb[k]);
            map_[k] = s->index;
            tb_[k] = tb[k];
        }
        if (avio_open(&o->pb, file.c_str(), AVIO_FLAG_WRITE) < 0) {
            avformat_free_context(o);
            break;
        }
        if (avformat_write_header(o, nullptr) < 0) {
            avio_closep(&o->pb);
            avformat_free_context(o);
            unlink(file.c_str());
            continue;  // retry without audio
        }
        o_ = o;
        have_t0_ = false;
        wait_key_ = true;
        file_ = file;
        return true;
    }
    err_ = file;
    return false;
}

bool MkvWriter::write(const AVPacket* pkt, int k) {
    if (!o_ || k < 0 || k > 1 || map_[k] < 0) return true;
    if (wait_key_) {  // start every file with a key frame
        if (k != 0 || !(pkt->flags & AV_PKT_FLAG_KEY)) return true;
        wait_key_ = false;
    }
    const AVRational itb = av(tb_[k]);
    const int64_t ts = pkt->dts != AV_NOPTS_VALUE ? pkt->dts : pkt->pts;
    if (ts == AV_NOPTS_VALUE) return true;
    if (!have_t0_) {
        t0_ = av_rescale_q(ts, itb, AV_TIME_BASE_Q);
        have_t0_ = true;
    }
    const int64_t off = av_rescale_q(t0_, AV_TIME_BASE_Q, itb);
    AVPacket* c = av_packet_clone(pkt);
    if (!c) return true;
    if (c->pts == AV_NOPTS_VALUE) c->pts = c->dts;  // muxer wants a pts
    if (c->pts != AV_NOPTS_VALUE) c->pts -= off;
    if (c->dts != AV_NOPTS_VALUE) c->dts -= off;
    if ((c->dts != AV_NOPTS_VALUE && c->dts < 0) || (c->pts != AV_NOPTS_VALUE && c->pts < 0)) {
        av_packet_free(&c);
        return true;
    }
    AVStream* os = o_->streams[map_[k]];
    av_packet_rescale_ts(c, itb, os->time_base);
    c->stream_index = os->index;
    c->pos = -1;
    const int r = av_interleaved_write_frame(o_, c);
    av_packet_free(&c);
    // the muxer reports a full disk late, the output buffer knows it first
    const int e = r < 0 ? r : (o_->pb ? o_->pb->error : 0);
    if (e < 0) {
        char b[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(e, b, sizeof b);
        close();
        err_ = b;
        return false;
    }
    return true;
}

void MkvWriter::close() {
    if (!o_) return;
    av_write_trailer(o_);
    avio_closep(&o_->pb);
    avformat_free_context(o_);
    o_ = nullptr;
}

// --------------------------------------------------------------- file names

bool split_media_name(const std::string& n, std::string& prefix, std::string& stamp, std::string& ext) {
    const size_t dot = n.rfind('.');
    if (dot == std::string::npos || dot < 21) return false;
    const size_t s = dot - 19;
    if (n[s - 1] != '_') return false;
    static const char* pat = "dddd-dd-dd_dd-dd-dd";
    for (int i = 0; i < 19; i++) {
        const char c = n[s + i];
        if (pat[i] == 'd' ? !isdigit((unsigned char)c) : c != pat[i]) return false;
    }
    prefix = n.substr(0, s - 1);
    stamp = n.substr(s, 19);
    ext = n.substr(dot);
    return true;
}

// ------------------------------------------------------------- storage limit

static std::mutex g_active_mx;
static std::set<std::string> g_active;  // clips being written by any camera

void enforce_clip_limit(const std::string& dir, double limit_gb) {
    if (limit_gb <= 0) return;
    std::lock_guard<std::mutex> lk(g_active_mx);
    struct F {
        std::string stamp, path;
        long long size;
    };
    std::vector<F> files;
    long long total = 0;
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        std::string prefix, stamp, ext;
        if (!split_media_name(e->d_name, prefix, stamp, ext) || ext != ".mkv") continue;
        const std::string p = dir + "/" + e->d_name;
        struct stat st;
        if (lstat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        total += st.st_size;
        if (!g_active.count(p)) files.push_back({stamp, p, (long long)st.st_size});
    }
    closedir(d);
    const long long limit = (long long)(limit_gb * 1e9);
    std::sort(files.begin(), files.end(), [](const F& a, const F& b) { return a.stamp < b.stamp; });
    for (const F& f : files) {
        if (total <= limit) break;
        if (unlink(f.path.c_str()) == 0) {
            total -= f.size;
            logf("motion clips: storage limit reached, removed %s", f.path.c_str());
        }
    }
}

// --------------------------------------------------------------- clip tags

// A small text file next to the clips: "<file name>\t<person,cat,...>" per line.
static const char* const kTagFile = "/.erkennung.tsv";
static std::mutex g_tags_mx;

static std::map<std::string, unsigned> read_tags(const std::string& dir) {
    std::map<std::string, unsigned> r;
    FILE* f = fopen((dir + kTagFile).c_str(), "r");
    if (!f) return r;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        const std::string s = line;
        const size_t tab = s.find('\t');
        if (tab == std::string::npos) continue;
        const std::string keys = "," + s.substr(tab + 1, s.find_last_not_of("\r\n") - tab) + ",";
        for (int t = 0; t < (int)Thing::Count; t++)
            if (keys.find("," + std::string(thing_key((Thing)t)) + ",") != std::string::npos) r[s.substr(0, tab)] |= thing_bit((Thing)t);
    }
    fclose(f);
    return r;
}

static void write_tags(FILE* f, const std::string& name, unsigned tags) {
    std::string keys;
    for (int t = 0; t < (int)Thing::Count; t++)
        if (tags & thing_bit((Thing)t)) keys += (keys.empty() ? "" : ",") + std::string(thing_key((Thing)t));
    fprintf(f, "%s\t%s\n", name.c_str(), keys.c_str());
}

std::map<std::string, unsigned> read_clip_tags(const std::string& dir) {
    std::lock_guard<std::mutex> lk(g_tags_mx);
    return read_tags(dir);
}

static void add_clip_tags(const std::string& dir, const std::string& name, unsigned tags) {
    std::lock_guard<std::mutex> lk(g_tags_mx);
    const std::string file = dir + kTagFile;
    struct stat st;
    if (stat(file.c_str(), &st) == 0 && st.st_size > 200000) {  // forget the clips that are gone
        const std::string tmp = file + ".tmp";
        if (FILE* f = fopen(tmp.c_str(), "w")) {
            for (auto& t : read_tags(dir))
                if (access((dir + "/" + t.first).c_str(), F_OK) == 0) write_tags(f, t.first, t.second);
            const bool ok = !ferror(f);
            if (fclose(f) != 0 || !ok || rename(tmp.c_str(), file.c_str()) != 0) unlink(tmp.c_str());
        }
    }
    if (FILE* f = fopen(file.c_str(), "a")) {
        write_tags(f, name, tags);
        fclose(f);
    }
}

// -------------------------------------------------------------- clip buffer

static constexpr size_t kMaxBuffer = 96u << 20;          // bytes per camera
static constexpr int64_t kMaxClip = 10 * 60 * 1000000LL;  // a new file after ten minutes
static constexpr unsigned long long kMinFree = 1000000000ULL;

ClipBuffer::ClipBuffer(const std::string& dir, const std::string& prefix, int pre_s, int post_s, double limit_gb)
    : dir_(dir), prefix_(prefix), pre_us_(pre_s * 1000000LL), post_us_(post_s * 1000000LL), limit_gb_(limit_gb) {}

ClipBuffer::~ClipBuffer() { drop(); }

void ClipBuffer::clear() {
    for (Item& i : buf_) av_packet_free(&i.pkt);
    buf_.clear();
    bytes_ = 0;
}

void ClipBuffer::stream(const void* owner, const AVCodecParameters* v, const AVCodecParameters* a, Rational tbv, Rational tba) {
    std::lock_guard<std::mutex> lk(mx_);
    drop();
    owner_ = owner;
    vpar_ = avcodec_parameters_alloc();
    avcodec_parameters_copy(vpar_, v);
    if (a) {
        apar_ = avcodec_parameters_alloc();
        avcodec_parameters_copy(apar_, a);
    }
    tbv_ = tbv;
    tba_ = tba;
}

void ClipBuffer::end_stream(const void* owner) {
    std::lock_guard<std::mutex> lk(mx_);
    if (owner != owner_) return;
    drop();
    owner_ = nullptr;
}

void ClipBuffer::drop() {
    finish();
    clear();
    avcodec_parameters_free(&vpar_);
    avcodec_parameters_free(&apar_);
}

bool ClipBuffer::start() {
    const int64_t now = av_gettime_relative();
    if (now < retry_at_) return false;
    retry_at_ = now + 10000000;
    if (!mkdirs(dir_, 0755)) {
        problem_ = tr("Recording: cannot create ") + dir_;
        return false;
    }
    enforce_clip_limit(dir_, limit_gb_);
    struct statvfs fs;
    if (statvfs(dir_.c_str(), &fs) == 0 && (unsigned long long)fs.f_bavail * fs.f_frsize < kMinFree) {
        problem_ = tr("Motion clips are paused: less than 1 GB of disk space left");
        return false;
    }
    std::string file = dir_ + "/" + prefix_ + "_" + timestamp_now() + ".mkv";
    if (access(file.c_str(), F_OK) == 0) {  // same second as the previous clip: a moment later
        retry_at_ = now + 1000000;
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(g_active_mx);
        g_active.insert(file);
    }
    if (!out_.open(file, vpar_, apar_, tbv_, tba_)) {
        std::lock_guard<std::mutex> lk(g_active_mx);
        g_active.erase(file);
        problem_ = tr("Recording failed: cannot write ") + file;
        return false;
    }
    problem_.clear();
    retry_at_ = 0;
    started_ = now;
    logf("motion clip: %s", file.c_str());
    for (const Item& i : buf_)
        if (!out_.write(i.pkt, i.kind)) break;
    return true;
}

void ClipBuffer::finish() {
    if (out_.is_open()) out_.close();
    if (out_.file().empty() || started_ == 0) return;
    started_ = 0;
    {
        std::lock_guard<std::mutex> lk(g_active_mx);
        g_active.erase(out_.file());
    }
    if (tags_) add_clip_tags(dir_, out_.file().substr(out_.file().rfind('/') + 1), tags_);
    tags_ = 0;
    enforce_clip_limit(dir_, limit_gb_);
}

void ClipBuffer::packet(const void* owner, const AVPacket* pkt, int kind) {
    std::lock_guard<std::mutex> lk(mx_);
    if (!vpar_ || owner != owner_) return;
    const int64_t now = av_gettime_relative();
    if (started_ && !out_.is_open()) {  // the pre-roll could not be written
        problem_ = tr("Recording stopped: ") + out_.error();
        retry_at_ = now + 10000000;
        finish();
    }
    if (started_) {
        const bool key = kind == 0 && (pkt->flags & AV_PKT_FLAG_KEY);
        if (now > until_ || (now - started_ > kMaxClip && key)) finish();
        else if (!out_.write(pkt, kind)) {
            problem_ = tr("Recording stopped: ") + out_.error();
            retry_at_ = now + 10000000;
            finish();
        }
    }
    // The buffer keeps running during a clip, so that the next one has its pre-roll as well.
    if (AVPacket* c = av_packet_clone(pkt)) {
        buf_.push_back({c, kind, now});
        bytes_ += (size_t)c->size;
    }
    // drop the oldest group of pictures while the next one alone covers the pre-roll
    for (;;) {
        size_t next = 1;
        while (next < buf_.size() && !(buf_[next].kind == 0 && (buf_[next].pkt->flags & AV_PKT_FLAG_KEY))) next++;
        const bool headless = !buf_.empty() && !(buf_[0].kind == 0 && (buf_[0].pkt->flags & AV_PKT_FLAG_KEY));
        if (next >= buf_.size()) {
            if (headless || bytes_ > kMaxBuffer) clear();
            break;
        }
        if (!headless && buf_[next].t > now - pre_us_ && bytes_ <= kMaxBuffer) break;
        for (size_t i = 0; i < next; i++) {
            bytes_ -= (size_t)buf_.front().pkt->size;
            av_packet_free(&buf_.front().pkt);
            buf_.pop_front();
        }
    }
    if (!started_ && now <= until_ && !buf_.empty()) start();
}

void ClipBuffer::motion(unsigned tags) {
    std::lock_guard<std::mutex> lk(mx_);
    const int64_t now = av_gettime_relative();
    if (!started_ && now > until_) tags_ = 0;  // left over from a clip that could not be written
    tags_ |= tags;
    until_ = now + post_us_;
}

bool ClipBuffer::recording() {
    std::lock_guard<std::mutex> lk(mx_);
    return started_ != 0;
}

std::string ClipBuffer::problem() {
    std::lock_guard<std::mutex> lk(mx_);
    return problem_;
}
