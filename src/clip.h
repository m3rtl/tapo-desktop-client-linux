// Tapo Desktop Client – MKV writer and the motion clip buffer with pre-roll
#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>

struct AVFormatContext;
struct AVCodecParameters;
struct AVPacket;

struct Rational {
    int num = 1, den = 90000;
};

// Writes video (kind 0) and audio (kind 1) packets into a Matroska file without re-encoding.
class MkvWriter {
public:
    ~MkvWriter() { close(); }
    // audio may be nullptr; if the container refuses the audio codec, the file gets no sound
    bool open(const std::string& file, const AVCodecParameters* video, const AVCodecParameters* audio, Rational tb_video,
              Rational tb_audio);
    // false: writing failed (disk full, ...), see error(); the file is closed then
    bool write(const AVPacket* pkt, int kind);
    void close();
    bool is_open() const { return o_ != nullptr; }
    const std::string& file() const { return file_; }
    const std::string& error() const { return err_; }

private:
    AVFormatContext* o_ = nullptr;
    int map_[2] = {-1, -1};
    Rational tb_[2];
    int64_t t0_ = 0;
    bool have_t0_ = false, wait_key_ = true;
    std::string file_, err_;
};

// Keeps the last seconds of a stream and writes them out, together with what follows, as soon
// as motion is reported. stream(), packet() and end_stream() come from the thread that reads
// the stream. The source can change (own connection or displayed stream): stream() takes the
// buffer over, and calls of the previous owner are ignored from then on.
class ClipBuffer {
public:
    ClipBuffer(const std::string& dir, const std::string& prefix, int pre_s, int post_s, double limit_gb);
    ~ClipBuffer();

    void stream(const void* owner, const AVCodecParameters* video, const AVCodecParameters* audio, Rational tb_video, Rational tb_audio);
    void packet(const void* owner, const AVPacket* pkt, int kind);
    void end_stream(const void* owner);  // connection lost: finishes the clip and forgets the buffer

    // Starts a clip or extends the running one. tags: what was recognised (thing_bit()).
    void motion(unsigned tags = 0);
    bool recording();
    std::string problem();  // empty = fine

private:
    struct Item {
        AVPacket* pkt;
        int kind;
        int64_t t;  // arrival, us
    };
    void clear();
    void finish();
    void drop();
    bool start();

    const void* owner_ = nullptr;
    std::string dir_, prefix_;
    int64_t pre_us_, post_us_;
    double limit_gb_;
    std::mutex mx_;
    std::deque<Item> buf_;
    size_t bytes_ = 0;
    AVCodecParameters *vpar_ = nullptr, *apar_ = nullptr;
    Rational tbv_, tba_;
    MkvWriter out_;
    int64_t until_ = 0, started_ = 0, retry_at_ = 0;
    unsigned tags_ = 0;
    std::string problem_;
};

// Name of the folder for motion clips inside the media folder.
extern const char* const kMotionDir;
// Deletes the oldest motion clips until the folder is below the limit. Only touches finished
// files that carry a clip name, never photos or manual recordings.
void enforce_clip_limit(const std::string& dir, double limit_gb);
// What was recognised in the clips of a folder: file name -> thing_bit()s.
std::map<std::string, unsigned> read_clip_tags(const std::string& dir);
// true if name is <prefix>_YYYY-MM-DD_HH-MM-SS<ext>
bool split_media_name(const std::string& name, std::string& prefix, std::string& stamp, std::string& ext);
