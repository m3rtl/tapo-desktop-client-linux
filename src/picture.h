// Tapo Desktop Client – picture: straightening, mirroring, enhancement filters and effects
#pragma once
#include <cstdint>
#include <vector>

struct AVFrame;

enum class Effect { None, Gray, Sepia, Negative, NightVision, Heat, Count };
const char* effect_key(Effect e);  // name in the configuration file
Effect effect_from_key(const char* s);

// How the picture of one camera is shown. The camera itself is not touched.
struct Look {
    // geometry – done while drawing. Order: mirror, quarter turns, fine rotation.
    float angle = 0;       // degrees clockwise, -45..45
    int quarter = 0;       // quarter turns clockwise, 0..3
    bool flip_h = false, flip_v = false;
    bool crop = true;      // enlarge until the slanted edges are outside
    // enhancement – done on the decoded picture
    bool auto_levels = false;                                       // stretch a flat picture to full contrast
    int brightness = 0, contrast = 0, shadows = 0;                  // -100..100
    int saturation = 0, warmth = 0;                                 // -100..100
    int clarity = 0, sharpness = 0, denoise = 0;                    // 0..100
    Effect effect = Effect::None;

    bool geometry() const { return angle != 0 || quarter != 0 || flip_h || flip_v; }
    bool filters() const {
        return auto_levels || brightness || contrast || shadows || saturation || warmth || clarity || sharpness ||
               denoise || effect != Effect::None;
    }
    void reset_geometry();
    void reset_filters();
    void sanitize();
    bool same_filters(const Look& o) const;
};

constexpr int kFilterPresets = 5;
extern const char* const kFilterPresetNames[kFilterPresets];  // English, for tr()
void apply_filter_preset(Look& l, int i);

// Applies the filters of a Look to a sequence of pictures. Keeps state for noise reduction and
// automatic levels, so every stream needs its own instance.
class PictureFilter {
public:
    ~PictureFilter();
    // Returns a new frame (free with av_frame_free), or nullptr if there is nothing to do or
    // the pixel format is not supported.
    AVFrame* process(const AVFrame* in, const Look& l);
    void reset();

private:
    void denoise(uint8_t* p, int stride, int w, int h, std::vector<uint8_t>& prev, const int16_t* lut, bool fresh);
    std::vector<uint8_t> prev_y_, prev_u_, prev_v_;
    std::vector<uint8_t> row_[3];
    std::vector<int> tiles_;  // smoothed tone curves of the local contrast, 8.8 fixed point
    int w_ = 0, h_ = 0;
    float lo_ = -1, hi_ = -1;  // smoothed automatic levels
};

// Maps texture coordinates (0..1 on the decoded picture) to the window and back.
struct PicMap {
    float x = 0, y = 0, w = 0, h = 0;  // where the picture sits in the window
    float m[6] = {1, 0, 0, 0, 1, 0};   // u,v -> window
    float inv[6] = {1, 0, 0, 0, 1, 0};
    void to_window(float u, float v, float& ox, float& oy) const {
        ox = m[0] * u + m[1] * v + m[2];
        oy = m[3] * u + m[4] * v + m[5];
    }
    void to_texture(float px, float py, float& u, float& v) const {
        u = inv[0] * px + inv[1] * py + inv[2];
        v = inv[3] * px + inv[4] * py + inv[5];
    }
};

// Size of the shown picture: width and height are swapped after an odd number of quarter turns.
void look_size(const Look& l, int tw, int th, int& w, int& h);
// (cx, cy) = middle of the visible part in shown-picture coordinates 0..1
PicMap map_picture(const Look& l, int tw, int th, float x, float y, float w, float h, float zoom, float cx, float cy);

// Applies the geometry to a picture for snapshots (planar 4:2:0 only); nullptr on failure.
AVFrame* render_geometry(const AVFrame* f, const Look& l);

// Finds the angle that makes long edges horizontal or vertical. The result is the new value
// for Look::angle. False if the picture has no clear lines.
bool detect_tilt(const AVFrame* f, const Look& l, float& angle);
