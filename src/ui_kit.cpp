// Tapo Desktop Client – look and feel: theme, fonts, hand-drawn icons and small widgets
#include "ui_kit.h"

#include "imgui_internal.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <string>
#include <unistd.h>

namespace ui {

float scale = 1.0f;
ImFont* font_body = nullptr;
ImFont* font_bold = nullptr;
ImFont* font_title = nullptr;

const ImVec4 kAccent(0.00f, 0.74f, 0.70f, 1), kAccentHover(0.16f, 0.83f, 0.79f, 1), kAccentActive(0.00f, 0.62f, 0.59f, 1);
const ImVec4 kOnAccent(0.02f, 0.11f, 0.11f, 1);
const ImVec4 kText(0.93f, 0.95f, 0.97f, 1), kMuted(0.62f, 0.66f, 0.72f, 1);
const ImVec4 kOk(0.36f, 0.84f, 0.52f, 1), kWarn(0.98f, 0.75f, 0.30f, 1), kErr(0.97f, 0.42f, 0.42f, 1);
const ImVec4 kPanel(0.090f, 0.102f, 0.122f, 1), kCard(0.125f, 0.141f, 0.168f, 1), kOverlay(0.065f, 0.075f, 0.092f, 0.86f);

static unsigned g_redraw = UINT_MAX;

void redraw_in(unsigned ms) { g_redraw = std::min(g_redraw, ms); }

unsigned take_redraw() {
    unsigned r = g_redraw;
    g_redraw = UINT_MAX;
    return r;
}

void apply_theme(float ui_scale) {
    scale = ui_scale;
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowRounding = 12;
    st.ChildRounding = 10;
    st.FrameRounding = 8;
    st.PopupRounding = 10;
    st.GrabRounding = 8;
    st.ScrollbarRounding = 8;
    st.TabRounding = 8;
    st.WindowPadding = ImVec2(18, 16);
    st.FramePadding = ImVec2(12, 7);
    st.ItemSpacing = ImVec2(10, 9);
    st.ItemInnerSpacing = ImVec2(8, 6);
    st.CellPadding = ImVec2(8, 7);
    st.WindowBorderSize = 1;
    st.ChildBorderSize = 1;
    st.PopupBorderSize = 1;
    st.FrameBorderSize = 0;
    st.ScrollbarSize = 12;
    st.GrabMinSize = 14;
    st.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    st.SeparatorTextBorderSize = 1;
    st.DisabledAlpha = 0.42f;
    st.HoverDelayShort = 0.35f;
    st.HoverDelayNormal = 0.80f;
    st.ScaleAllSizes(scale);

    const ImVec4 frame(0.165f, 0.185f, 0.220f, 1), frame_hover(0.205f, 0.230f, 0.272f, 1);
    const ImVec4 border(1, 1, 1, 0.09f);
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_WindowBg] = kPanel;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(0.110f, 0.124f, 0.148f, 0.98f);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = frame;
    c[ImGuiCol_FrameBgHovered] = frame_hover;
    c[ImGuiCol_FrameBgActive] = frame_hover;
    c[ImGuiCol_TitleBg] = kPanel;
    c[ImGuiCol_TitleBgActive] = kPanel;
    c[ImGuiCol_TitleBgCollapsed] = kPanel;
    c[ImGuiCol_MenuBarBg] = kPanel;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.16f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1, 1, 1, 0.26f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(1, 1, 1, 0.34f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = kAccentHover;
    c[ImGuiCol_Button] = ImVec4(0.205f, 0.230f, 0.272f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.255f, 0.285f, 0.335f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.180f, 0.200f, 0.240f, 1);
    c[ImGuiCol_Header] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.22f);
    c[ImGuiCol_HeaderHovered] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_HeaderActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.32f);
    c[ImGuiCol_Separator] = border;
    c[ImGuiCol_SeparatorHovered] = border;
    c[ImGuiCol_SeparatorActive] = border;
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripActive] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_TableHeaderBg] = kCard;
    c[ImGuiCol_TableBorderStrong] = border;
    c[ImGuiCol_TableBorderLight] = ImVec4(1, 1, 1, 0.05f);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.025f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.38f);
    c[ImGuiCol_NavHighlight] = kAccent;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
}

void load_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    // Latin incl. umlauts, Latin Extended-A and typographic punctuation; icons are drawn, not typeset
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0100, 0x017F, 0x2010, 0x203A, 0};
    static const char* const candidates[][2] = {
        {"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"},
        {"/usr/share/fonts/opentype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/opentype/noto/NotoSans-Bold.ttf"},
        {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-Bold.ttf"},
        {"/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/google-noto/NotoSans-Bold.ttf"},
        {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf", "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf"},
        {"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
         "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"},
    };
    ImFontConfig cfg;
    cfg.OversampleH = 2;  // keeps the atlas small; 3 is not visibly better at these sizes
    cfg.OversampleV = 1;
    const float body = px(16.5f), title = px(23);
    for (auto& cand : candidates) {
        if (access(cand[0], R_OK) != 0) continue;
        font_body = io.Fonts->AddFontFromFileTTF(cand[0], body, &cfg, ranges);
        if (!font_body) continue;
        const char* bold = access(cand[1], R_OK) == 0 ? cand[1] : cand[0];
        font_bold = io.Fonts->AddFontFromFileTTF(bold, body, &cfg, ranges);
        font_title = io.Fonts->AddFontFromFileTTF(bold, title, &cfg, ranges);
        break;
    }
    if (!font_body) {
        ImFontConfig d;
        d.SizePixels = px(13);
        font_body = io.Fonts->AddFontDefault(&d);
    }
    if (!font_bold) font_bold = font_body;
    if (!font_title) font_title = font_bold;
}

// ------------------------------------------------------------------ icons

// All icons live in a 20 x 20 box around the center (coordinates -10..10) and share one stroke
// width. Every shape is a single path or fill: overlapping pieces would show seams as soon as
// the color is translucent (disabled buttons, fading toolbar).
void draw_icon(ImDrawList* dl, Icon ic, ImVec2 c, float s, ImU32 col) {
    const float u = s / 20.0f, t = std::max(1.0f, 1.7f * u), pi = 3.14159265f;
    auto P = [&](float x, float y) { return ImVec2(c.x + x * u, c.y + y * u); };
    auto line = [&](float x1, float y1, float x2, float y2, float th) { dl->AddLine(P(x1, y1), P(x2, y2), col, th); };
    auto poly = [&](std::initializer_list<ImVec2> pts, bool closed = false) {
        dl->AddPolyline(pts.begin(), (int)pts.size(), col, closed ? ImDrawFlags_Closed : 0, t);
    };
    auto fill = [&](std::initializer_list<ImVec2> pts) { dl->AddConcavePolyFilled(pts.begin(), (int)pts.size(), col); };
    auto dot = [&](float x, float y, float r) { dl->AddCircleFilled(P(x, y), r * u, col, 12); };
    switch (ic) {
        case Icon::Play: dl->AddTriangleFilled(P(-5, -7), P(-5, 7), P(7.5f, 0), col); break;
        case Icon::Record: dl->AddCircleFilled(c, 6.5f * u, col, 24); break;
        case Icon::Stop: dl->AddRectFilled(P(-6, -6), P(6, 6), col, 2 * u); break;
        case Icon::Photo:  // body and viewfinder bump as one outline
            dl->PathArcTo(P(-6.5f, -2.6f), 2 * u, pi, pi * 1.5f, 6);
            dl->PathLineTo(P(-4.2f, -4.6f));
            dl->PathLineTo(P(-2.7f, -7.4f));
            dl->PathLineTo(P(2.7f, -7.4f));
            dl->PathLineTo(P(4.2f, -4.6f));
            dl->PathArcTo(P(6.5f, -2.6f), 2 * u, pi * 1.5f, pi * 2, 6);
            dl->PathArcTo(P(6.5f, 5.2f), 2 * u, 0, pi * 0.5f, 6);
            dl->PathArcTo(P(-6.5f, 5.2f), 2 * u, pi * 0.5f, pi, 6);
            dl->PathStroke(col, ImDrawFlags_Closed, t);
            dl->AddCircle(P(0, 1.3f), 3.1f * u, col, 20, t);
            break;
        case Icon::Speaker:
        case Icon::SpeakerOff:
            fill({P(-8.6f, -2.9f), P(-5.2f, -2.9f), P(-0.6f, -7), P(-0.6f, 7), P(-5.2f, 2.9f), P(-8.6f, 2.9f)});
            if (ic == Icon::Speaker) {
                dl->PathArcTo(P(1.4f, 0), 3.4f * u, -0.9f, 0.9f, 10);
                dl->PathStroke(col, 0, t);
                dl->PathArcTo(P(1.4f, 0), 7.0f * u, -0.9f, 0.9f, 16);
                dl->PathStroke(col, 0, t);
            } else {
                line(2.9f, -3.2f, 9.3f, 3.2f, t);
                line(9.3f, -3.2f, 2.9f, 3.2f, t);
            }
            break;
        case Icon::Gear: {  // outline of a six-toothed wheel
            const float ro = 8.7f * u, ri = 6.3f * u;
            for (int i = 0; i < 6; i++) {
                const float a = i * pi / 3 - pi / 2;
                for (float o : {-0.33f, -0.21f, 0.21f, 0.33f}) {
                    const float r = std::fabs(o) > 0.3f ? ri : ro;
                    dl->PathLineTo(ImVec2(c.x + cosf(a + o) * r, c.y + sinf(a + o) * r));
                }
            }
            dl->PathStroke(col, ImDrawFlags_Closed, t);
            dl->AddCircle(c, 2.7f * u, col, 16, t);
            break;
        }
        case Icon::Fullscreen:
            poly({P(-7.5f, -2.8f), P(-7.5f, -7.5f), P(-2.8f, -7.5f)});
            poly({P(2.8f, -7.5f), P(7.5f, -7.5f), P(7.5f, -2.8f)});
            poly({P(7.5f, 2.8f), P(7.5f, 7.5f), P(2.8f, 7.5f)});
            poly({P(-2.8f, 7.5f), P(-7.5f, 7.5f), P(-7.5f, 2.8f)});
            break;
        case Icon::Windowed:
            poly({P(-7.5f, -2.8f), P(-2.8f, -2.8f), P(-2.8f, -7.5f)});
            poly({P(2.8f, -7.5f), P(2.8f, -2.8f), P(7.5f, -2.8f)});
            poly({P(7.5f, 2.8f), P(2.8f, 2.8f), P(2.8f, 7.5f)});
            poly({P(-2.8f, 7.5f), P(-2.8f, 2.8f), P(-7.5f, 2.8f)});
            break;
        case Icon::Videocam:
            dl->AddRect(P(-8.6f, -5.5f), P(3, 5.5f), col, 2.2f * u, 0, t);
            dl->AddQuadFilled(P(4.8f, -1.3f), P(9.4f, -4.8f), P(9.4f, 4.8f), P(4.8f, 1.3f), col);
            break;
        case Icon::Move:
            dl->AddTriangleFilled(P(0, -9), P(-3.4f, -5), P(3.4f, -5), col);
            dl->AddTriangleFilled(P(0, 9), P(3.4f, 5), P(-3.4f, 5), col);
            dl->AddTriangleFilled(P(-9, 0), P(-5, 3.4f), P(-5, -3.4f), col);
            dl->AddTriangleFilled(P(9, 0), P(5, -3.4f), P(5, 3.4f), col);
            dot(0, 0, 2.1f);
            break;
        case Icon::Info:
            dl->AddCircle(c, 8 * u, col, 28, t);
            dot(0, -3.7f, 1.2f);
            line(0, -0.9f, 0, 4.9f, t * 1.2f);
            break;
        case Icon::Help:  // drawn, because a font glyph cannot be centered exactly
            dl->AddCircle(c, 8 * u, col, 28, t);
            dl->PathArcTo(P(0, -2.2f), 2.6f * u, pi * 1.02f, pi * 2.3f, 14);
            dl->PathLineTo(P(0, 0.7f));
            dl->PathLineTo(P(0, 1.7f));
            dl->PathStroke(col, 0, t);
            dot(0, 4.4f, 1.2f);
            break;
        case Icon::Search:
            dl->AddCircle(P(-2, -2), 5.2f * u, col, 24, t);
            line(2, 2, 8, 8, t * 1.3f);
            break;
        case Icon::Magnifier:  // lens with a plus: zoom, unlike Search
            dl->AddCircle(P(-1.8f, -1.8f), 6.4f * u, col, 28, t);
            line(-4.6f, -1.8f, 1.0f, -1.8f, t);
            line(-1.8f, -4.6f, -1.8f, 1.0f, t);
            line(2.9f, 2.9f, 8, 8, t * 1.4f);
            break;
        case Icon::Plus:
            line(-7, 0, 7, 0, t * 1.2f);
            line(0, -7, 0, 7, t * 1.2f);
            break;
        case Icon::Check: dl->AddPolyline(std::initializer_list<ImVec2>{P(-7, 0.5f), P(-2.2f, 5), P(7, -5)}.begin(), 3, col, 0, 2.2f * u); break;
        case Icon::Warning:
            poly({P(0, -8), P(-9, 7.5f), P(9, 7.5f)}, true);
            line(0, -2.8f, 0, 2.2f, t);
            dot(0, 4.9f, 1.1f);
            break;
        case Icon::Error:
            dl->AddCircle(c, 8 * u, col, 28, t);
            line(-3.2f, -3.2f, 3.2f, 3.2f, t);
            line(3.2f, -3.2f, -3.2f, 3.2f, t);
            break;
        case Icon::Close:
            line(-5, -5, 5, 5, t);
            line(5, -5, -5, 5, t);
            break;
        case Icon::Download:
            line(0, -8, 0, 3, t);
            poly({P(-4.5f, -1.2f), P(0, 3.4f), P(4.5f, -1.2f)});
            poly({P(-7.5f, 4), P(-7.5f, 8), P(7.5f, 8), P(7.5f, 4)});
            break;
        case Icon::Refresh: {
            const float r = 6.6f, a1 = 5.5f;
            dl->PathArcTo(c, r * u, 0.75f, a1, 24);
            dl->PathStroke(col, 0, t);
            float ex = cosf(a1) * r, ey = sinf(a1) * r, tx = -sinf(a1), ty = cosf(a1);
            dl->AddTriangleFilled(P(ex + tx * 4.2f, ey + ty * 4.2f), P(ex + cosf(a1) * 3.4f, ey + sinf(a1) * 3.4f),
                                  P(ex - cosf(a1) * 3.4f, ey - sinf(a1) * 3.4f), col);
            break;
        }
        case Icon::Grid:
            for (float x : {-7.6f, 1.2f})
                for (float y : {-7.6f, 1.2f}) dl->AddRect(P(x, y), P(x + 6.4f, y + 6.4f), col, 1.4f * u, 0, t);
            break;
        case Icon::Mini:  // small window in front of a big one
            poly({P(-0.6f, 6.5f), P(-8.5f, 6.5f), P(-8.5f, -6.5f), P(8.5f, -6.5f), P(8.5f, -0.6f)});
            dl->AddRectFilled(P(1.4f, 1.4f), P(9.2f, 7.4f), col, 1.2f * u);
            break;
        case Icon::Gallery:  // picture with a mountain
            dl->AddRect(P(-8.4f, -7), P(8.4f, 7), col, 2.2f * u, 0, t);
            poly({P(-7.6f, 4.6f), P(-2.6f, -1), P(1, 2.8f), P(3.6f, 0.4f), P(7.6f, 4.4f)});
            dot(3.8f, -3.2f, 1.5f);
            break;
        case Icon::Sliders:
            for (int i = 0; i < 3; i++) {
                const float y = -5.6f + 5.6f * i, k = i == 0 ? 2.8f : i == 1 ? -3.4f : 4.4f;
                line(-8.4f, y, k - 2.2f, y, t);
                line(k + 2.2f, y, 8.4f, y, t);
                dl->AddCircle(P(k, y), 2.2f * u, col, 16, t);
            }
            break;
        case Icon::More:
            for (float x : {-6.0f, 0.0f, 6.0f}) dot(x, 0, 1.8f);
            break;
        case Icon::Trash:
            line(-7.5f, -5, 7.5f, -5, t);
            poly({P(-2.8f, -5.2f), P(-2.8f, -8), P(2.8f, -8), P(2.8f, -5.2f)});
            poly({P(-5.8f, -4.4f), P(-5, 8), P(5, 8), P(5.8f, -4.4f)});
            break;
        case Icon::Folder:
            poly({P(-8.4f, 6.5f), P(-8.4f, -6.5f), P(-2.6f, -6.5f), P(-0.6f, -4), P(8.4f, -4), P(8.4f, 6.5f)}, true);
            break;
        case Icon::TurnRight:
        case Icon::TurnLeft: {
            const float m = ic == Icon::TurnRight ? 1.0f : -1.0f;
            for (int i = 0; i <= 20; i++) {
                const float a = -pi * 0.95f + i / 20.0f * pi * 1.35f;
                dl->PathLineTo(P(m * cosf(a) * 6.6f, 1 + sinf(a) * 6.6f));
            }
            dl->PathStroke(col, 0, t);
            const float a = pi * 0.40f, ex = cosf(a) * 6.6f, ey = 1 + sinf(a) * 6.6f;
            dl->AddTriangleFilled(P(m * (ex - 4.6f), ey + 1.2f), P(m * (ex + 0.6f), ey - 3.0f), P(m * (ex + 0.8f), ey + 3.4f), col);
            break;
        }
        case Icon::MirrorH:
        case Icon::MirrorV: {
            auto Q = [&](float x, float y) { return ic == Icon::MirrorH ? P(x, y) : P(y, x); };
            for (float y = -8.5f; y < 8; y += 4.4f) dl->AddLine(Q(0, y), Q(0, y + 2.6f), col, t);
            dl->AddTriangleFilled(Q(-2.6f, -6), Q(-2.6f, 6), Q(-9, 6), col);
            dl->AddTriangle(Q(2.6f, -6), Q(2.6f, 6), Q(9, 6), col, t);
            break;
        }
        case Icon::Motion:  // bell
            poly({P(-7.4f, 4.4f), P(-5.2f, 1.4f), P(-5.2f, -2.4f), P(-3.6f, -6), P(0, -7.6f), P(3.6f, -6), P(5.2f, -2.4f), P(5.2f, 1.4f), P(7.4f, 4.4f)}, true);
            dl->AddCircleFilled(P(0, 7.2f), 1.8f * u, col, 12);
            break;
        case Icon::Person:
            dl->AddCircleFilled(P(0, -4.4f), 3.4f * u, col, 20);
            dl->PathArcTo(P(0, 7.6f), 6.4f * u, pi, 2 * pi, 20);
            dl->PathFillConvex(col);
            break;
        case Icon::Paw:
            dl->AddEllipseFilled(P(0, 3.4f), ImVec2(4.7f * u, 3.9f * u), col, 0, 20);
            dl->AddEllipseFilled(P(-6.4f, -0.9f), ImVec2(1.7f * u, 2.3f * u), col, 0, 14);
            dl->AddEllipseFilled(P(6.4f, -0.9f), ImVec2(1.7f * u, 2.3f * u), col, 0, 14);
            dl->AddEllipseFilled(P(-2.5f, -4.6f), ImVec2(1.8f * u, 2.6f * u), col, 0, 14);
            dl->AddEllipseFilled(P(2.5f, -4.6f), ImVec2(1.8f * u, 2.6f * u), col, 0, 14);
            break;
        case Icon::Target:  // a person within a frame
            for (float x : {-1.0f, 1.0f})
                for (float y : {-1.0f, 1.0f}) poly({P(x * 4.4f, y * 8.2f), P(x * 8.2f, y * 8.2f), P(x * 8.2f, y * 4.4f)});
            dl->AddCircleFilled(P(0, -2.6f), 2.3f * u, col, 18);
            dl->PathArcTo(P(0, 5.0f), 4.2f * u, pi, 2 * pi, 18);
            dl->PathFillConvex(col);
            break;
        case Icon::Back:
            line(-7, 0, 7.5f, 0, t);
            poly({P(-1.6f, -5.6f), P(-7.2f, 0), P(-1.6f, 5.6f)});
            break;
        case Icon::ChevronDown: poly({P(-4.5f, -2.2f), P(0, 2.4f), P(4.5f, -2.2f)}); break;
    }
}

void icon(Icon ic, const ImVec4& col, float size) {
    if (size <= 0) size = ImGui::GetFontSize() * 1.1f;
    float h = std::max(size, ImGui::GetFontSize());
    ImVec2 p = ImGui::GetCursorScreenPos();
    float off = ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset;
    ImGui::Dummy(ImVec2(size, h + off));
    draw_icon(ImGui::GetWindowDrawList(), ic, ImVec2(p.x + size * 0.5f, p.y + off + h * 0.5f), size,
              ImGui::GetColorU32(col));
}

// ---------------------------------------------------------------- widgets

static void tooltip_impl(const char* text, ImGuiHoveredFlags delay, const ImVec2* pos, ImVec2 pivot) {
    if (!text || !*text) return;
    if (ImGui::IsItemHovered(delay | ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (pos) ImGui::SetNextWindowPos(*pos, ImGuiCond_Always, pivot);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(10), px(7)));
        if (ImGui::BeginTooltip()) {
            ImGui::PushTextWrapPos(px(pos ? 230 : 340));
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::PopStyleVar();
    } else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        redraw_in(60);  // the hover delay only advances while frames are drawn
    }
}

void tooltip(const char* text) { tooltip_impl(text, ImGuiHoveredFlags_DelayShort, nullptr, ImVec2(0, 0)); }

void tooltip_beside(const char* text, ImVec2 pos, ImVec2 pivot) {
    tooltip_impl(text, ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay, &pos, pivot);
}

bool icon_button(const char* id, Icon ic, const char* tip, bool active, const ImVec4* tint) {
    const float sz = px(38);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, ImVec2(sz, sz));
    bool hov = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + sz, p.y + sz);
    if (active) dl->AddRectFilled(p, q, ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, held ? 0.34f : 0.22f)), px(10));
    else if (hov || held) dl->AddRectFilled(p, q, ImGui::GetColorU32(ImVec4(1, 1, 1, held ? 0.16f : 0.10f)), px(10));
    ImVec4 col = tint ? *tint : (active ? kAccentHover : kText);
    draw_icon(dl, ic, ImVec2(p.x + sz * 0.5f, p.y + sz * 0.5f), px(20), ImGui::GetColorU32(col));
    tooltip(tip);
    return pressed;
}

bool primary_button(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
    ImGui::PushStyleColor(ImGuiCol_Text, kOnAccent);
    ImGui::PushFont(font_bold);
    bool r = ImGui::Button(label, size);
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    return r;
}

bool danger_button(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.20f, 0.22f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.84f, 0.27f, 0.29f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.62f, 0.16f, 0.18f, 1));
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return r;
}

bool toggle(const char* id, bool* v) {
    const float h = px(24), w = px(44);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, ImVec2(w, h));
    if (pressed) *v = !*v;
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 bg = *v ? (hov ? kAccentHover : kAccent) : ImGui::GetStyleColorVec4(hov ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ImGui::GetColorU32(bg), h * 0.5f);
    dl->AddCircleFilled(ImVec2(*v ? p.x + w - h * 0.5f : p.x + h * 0.5f, p.y + h * 0.5f), h * 0.5f - px(3),
                        ImGui::GetColorU32(*v ? ImVec4(1, 1, 1, 1) : ImVec4(0.80f, 0.83f, 0.87f, 1)), 20);
    return pressed;
}

bool segmented(const char* id, int* v, const char* const* labels, int n, float width) {
    const ImGuiStyle& st = ImGui::GetStyle();
    if (width <= 0) width = ImGui::CalcItemWidth();
    const float h = ImGui::GetFrameHeight(), w = std::floor(width / n);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w * n, p.y + h), ImGui::GetColorU32(ImGuiCol_FrameBg), st.FrameRounding);
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < n; i++) {
        ImVec2 a(p.x + w * i, p.y), b(a.x + w, a.y + h);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton(labels[i], ImVec2(w, h)) && *v != i) {
            *v = i;
            changed = true;
        }
        bool sel = *v == i, hov = ImGui::IsItemHovered();
        if (sel) dl->AddRectFilled(ImVec2(a.x + px(2), a.y + px(2)), ImVec2(b.x - px(2), b.y - px(2)), ImGui::GetColorU32(kAccent), st.FrameRounding - px(2));
        else if (hov) dl->AddRectFilled(ImVec2(a.x + px(2), a.y + px(2)), ImVec2(b.x - px(2), b.y - px(2)), ImGui::GetColorU32(ImVec4(1, 1, 1, 0.07f)), st.FrameRounding - px(2));
        ImFont* f = sel ? font_bold : font_body;
        ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, labels[i]);
        dl->AddText(f, f->FontSize, ImVec2(a.x + (w - ts.x) * 0.5f, a.y + (h - ts.y) * 0.5f),
                    ImGui::GetColorU32(sel ? kOnAccent : kText), labels[i]);
        if (i + 1 < n) ImGui::SameLine(0, 0);
    }
    ImGui::PopID();
    return changed;
}

void spinner(float radius, const ImVec4& col) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(radius * 2, radius * 2));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 c(p.x + radius, p.y + radius);
    const float th = std::max(2.0f, radius * 0.22f), r = radius - th * 0.5f;
    float a = (float)ImGui::GetTime() * 5.2f;
    dl->AddCircle(c, r, ImGui::GetColorU32(ImVec4(1, 1, 1, 0.10f)), 40, th);
    dl->PathArcTo(c, r, a, a + 1.9f, 24);
    dl->PathStroke(ImGui::GetColorU32(col), 0, th);
    redraw_in(0);
}

void text_centered(const char* text, const ImVec4* col) {
    const float avail = ImGui::GetContentRegionAvail().x, x0 = ImGui::GetCursorPosX();
    ImFont* f = ImGui::GetFont();
    const float fscale = ImGui::GetFontSize() / f->FontSize;
    const char* s = text;
    const char* end = text + strlen(text);
    if (col) ImGui::PushStyleColor(ImGuiCol_Text, *col);
    const float gap = ImGui::GetStyle().ItemSpacing.y;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, px(3)));  // lines of one text belong together
    while (s < end) {
        const char* nl = (const char*)memchr(s, '\n', end - s);
        const char* seg_end = nl ? nl : end;
        do {  // word-wrap this paragraph, centering every line
            const char* e = f->CalcWordWrapPositionA(fscale, s, seg_end, avail);
            if (e == s && s < seg_end) e = s + 1;
            float w = ImGui::CalcTextSize(s, e).x;
            ImGui::SetCursorPosX(x0 + std::max(0.0f, (avail - w) * 0.5f));
            ImGui::TextUnformatted(s, e);
            s = e;
            while (s < seg_end && *s == ' ') s++;
        } while (s < seg_end);
        s = seg_end + 1;
    }
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, std::max(0.0f, gap - px(3) * 2)));
    if (col) ImGui::PopStyleColor();
}

void text_muted(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void heading(const char* text) {
    ImGui::PushFont(font_bold);
    ImGui::PushStyleColor(ImGuiCol_Text, kAccentHover);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

}  // namespace ui
