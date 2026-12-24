// Tapo Desktop Client – look and feel: theme, fonts, hand-drawn icons and small widgets
#pragma once
#include "imgui.h"

#include <cmath>

namespace ui {

extern float scale;  // HiDPI factor, 1.0 = 96 dpi
extern ImFont* font_body;
extern ImFont* font_bold;   // body size, bold
extern ImFont* font_title;  // headings

inline float px(float v) { return std::floor(v * scale + 0.5f); }

extern const ImVec4 kAccent, kAccentHover, kAccentActive, kOnAccent;
extern const ImVec4 kText, kMuted, kOk, kWarn, kErr;
extern const ImVec4 kPanel, kCard, kOverlay;

void apply_theme(float ui_scale);
void load_fonts();

// The main loop sleeps until an event arrives. Anything that changes on its own (animations,
// timers) asks for the next frame here; 0 = animate continuously.
void redraw_in(unsigned ms);
unsigned take_redraw();  // returns the smallest request since the last call (UINT_MAX = none)

enum class Icon {
    Play, Record, Stop, Photo, Speaker, SpeakerOff, Gear, Fullscreen, Windowed, Videocam, Move, Info, Help,
    Search, Plus, Check, Warning, Error, Close, Download, Refresh, ChevronDown, Magnifier,
    Grid, Mini, Gallery, Sliders, More, Trash, Folder, TurnRight, TurnLeft, MirrorH, MirrorV, Motion, Back, Person, Paw, Target,
};
void draw_icon(ImDrawList* dl, Icon ic, ImVec2 center, float size, ImU32 col);
void icon(Icon ic, const ImVec4& col, float size = 0);  // as a layout item, aligned with text

void tooltip(const char* text);
// like tooltip(), but anchored at pos instead of following the mouse, and after a longer rest
void tooltip_beside(const char* text, ImVec2 pos, ImVec2 pivot);
bool icon_button(const char* id, Icon ic, const char* tip, bool active = false, const ImVec4* tint = nullptr);
bool primary_button(const char* label, ImVec2 size = ImVec2(0, 0));
bool danger_button(const char* label, ImVec2 size = ImVec2(0, 0));
bool toggle(const char* id, bool* v);
bool segmented(const char* id, int* v, const char* const* labels, int n, float width = 0);
void spinner(float radius, const ImVec4& col);
void text_centered(const char* text, const ImVec4* col = nullptr);  // word-wrapped, every line centered
void text_muted(const char* text);                                   // wrapped, grey
void heading(const char* text);                                      // section title

}  // namespace ui
