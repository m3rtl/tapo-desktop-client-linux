// Tapo Desktop Client – recognises people and animals in the picture, on this computer
#pragma once
#include "picture.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct AVFrame;

enum class Thing { Person, Cat, Dog, Bird, Animal, Count };
const char* thing_name(Thing t);  // English, for tr()
const char* thing_key(Thing t);   // name in files
inline unsigned thing_bit(Thing t) { return 1u << (int)t; }
constexpr unsigned kPersonBit = 1u, kAnimalBits = 0x1Eu;

struct Box {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // 0..1 on the decoded picture
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
};

struct Found {
    Thing what = Thing::Person;
    float score = 0;
    Box box;
    Thing kind = Thing::Person;  // the best single kind and its score; score adds up all animals
    float alone = 0;
    bool vague = false;  // not enough to be believed as something new
};

// Where the picture has changed.
struct Motion {
    std::vector<uint8_t> hot;  // per block of the brightness map
    int cols = 0, rows = 0;
    float bw = 0, bh = 0;      // size of a block, 0..1 on the picture
    bool local = false;        // only a part changed: something moves, not the camera or the light
    std::vector<Box> areas;    // connected parts, largest first
    float share(const Box& b) const;  // of the blocks under b
};

// The neural network (NanoDet-Plus, part of the program file). Belongs to one thread.
class ThingFinder {
public:
    ThingFinder();
    ~ThingFinder();
    bool ok() const;
    // Shrinks the picture for the network and turns it upright. False: format not supported.
    // part: only this part of the picture, enlarged; run() then still returns places on the whole one.
    bool load(const AVFrame* f, const Look& l, const Box* part = nullptr);
    // Coarse brightness map of the loaded picture, see picture_change().
    const std::vector<uint8_t>& cells() const;
    void run(float min_score, std::vector<Found>& out);
    // Compares with the brightness map of an earlier picture.
    void motion(const std::vector<uint8_t>& before, Motion& m) const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

// Largest local difference of two brightness maps, 0..255.
float picture_change(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b);

// Follows things from picture to picture: suppresses flicker, tells moving from resting things.
class Tracker {
public:
    struct Track {
        int id = 0;
        Thing what = Thing::Person;
        float votes[(int)Thing::Count] = {};
        float score = 0;
        Box box, anchor;
        float vx = 0, vy = 0;   // movement of the middle per second
        int hits = 0;
        bool confirmed = false;
        int64_t seen = 0;       // last recognised, us
        int64_t moved = 0;      // last change of place
    };
    // Returns the tracks (by index) that deserve a message: new ones and those that move again
    // after a long rest.
    std::vector<size_t> update(const std::vector<Found>& found, int64_t now, float start_score);
    void still(int64_t now);  // the picture has not changed: everything is where it was
    bool visible(const Track& t, int64_t now) const { return t.confirmed && now - t.seen < 1500000; }
    bool active(const Track& t, int64_t now) const { return visible(t, now) && now - t.moved < 5000000; }
    const std::vector<Track>& tracks() const { return tracks_; }

private:
    std::vector<Track> tracks_;
    int next_ = 1;
};

struct DetectConfig {
    unsigned things = kPersonBit | kAnimalBits;
    int sensitivity = 1;  // 0 low, 1 normal, 2 high
    bool small = true;    // also animals that the network cannot name, once they move
    Look look;            // only turns and mirroring matter
    bool shown = true;    // on screen: more pictures per second
    std::string preview;  // start of the file name for pictures of messages, empty = none
    bool operator==(const DetectConfig& o) const {
        return things == o.things && sensitivity == o.sensitivity && small == o.small && shown == o.shown && preview == o.preview &&
               look.quarter == o.look.quarter && look.flip_h == o.look.flip_h && look.flip_v == o.look.flip_v;
    }
};

struct DetectEvent {
    std::string cam;
    Thing what = Thing::Person;
    std::string preview;  // JPEG, empty if there is none
};

struct Seen {
    int id = 0;
    Thing what = Thing::Person;
    float score = 0;
    Box box;              // where it should be by now
    bool active = false;  // new or moving
};

// One thread looks at the pictures of all cameras in turn. It rests at least as long as it
// works, so that a slow processor keeps room for the video.
class DetectHub {
public:
    ~DetectHub() { stop(); }
    void start(uint32_t wake_event) { wake_ = wake_event; }
    void stop();
    void set(const std::string& cam, const DetectConfig& c);
    void remove(const std::string& cam);
    std::vector<std::string> cameras();

    void submit(const std::string& cam, const AVFrame* f);  // from the player threads
    std::vector<Seen> seen(const std::string& cam);
    unsigned active(const std::string& cam);  // bits of the things that are new or moving
    bool watching(const std::string& cam);    // pictures arrived and were examined recently
    bool take_event(DetectEvent& e);
    bool failed();                            // the network could not be loaded
    float cost_ms();                          // time per picture

private:
    struct Cam {
        DetectConfig cfg;
        AVFrame* next = nullptr;
        int64_t next_t = 0;  // when it arrived
        int64_t due = 0, done = 0, ran = 0;
        unsigned gen = 0;
        std::vector<uint8_t> base;  // brightness map of the last examined picture
        std::string old_preview;
        bool settled = false;       // nothing is appearing or vanishing
        Box closer;                 // part that was enlarged last
        int in_vain = 0;            // ... without a result, times in a row
        int64_t closer_at = 0;      // not again before
        Tracker tracker;
    };
    void run();

    uint32_t wake_ = 0;
    std::mutex mx_;
    std::condition_variable cv_;
    std::map<std::string, Cam> cams_;
    std::deque<DetectEvent> events_;
    std::string last_;  // camera examined last
    std::thread th_;
    bool quit_ = false, failed_ = false;
    float cost_ = 0;
    unsigned gen_ = 0;
};
