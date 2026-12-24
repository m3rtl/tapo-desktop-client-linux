// Tapo Desktop Client – panel for straightening the picture, filters and effects
#include "app_state.h"

#include <algorithm>
#include <cmath>

float image_panel_width() {
    if (!A.show_image || !cur_cam()) return 0;
    int w, h;
    SDL_GetWindowSize(A.win, &w, &h);
    return std::min(px(340), w * 0.62f);
}

void look_changed() {
    Camera* c = cur_cam();
    if (!c) return;
    c->look.sanitize();
    A.look_dirty = true;
    A.v->player->set_look(shown_look());
    sync_detect();  // the detection needs to know which way is up
    if (A.mini) mini_fit();
}

void save_look_if_dirty() {
    if (!A.look_dirty) return;
    A.look_dirty = false;
    if (!A.store.save()) notify(tr("Could not save ") + A.store.path);
}

// Two columns: name with the value on the right, slider below. Double-click resets.
static bool slider(const char* label, int* v, int lo, int hi) {
    ImGui::PushID(label);
    const float x1 = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(6), px(3)));
    ImGui::TextUnformatted(label);
    char t[16];
    snprintf(t, sizeof t, lo < 0 && *v > 0 ? "+%d" : "%d", *v);
    ImGui::SameLine(x1 - ImGui::CalcTextSize(t).x);
    ImGui::TextColored(*v ? ui::kAccentHover : ui::kMuted, "%s", t);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(4), px(2)));
    bool ch = ImGui::SliderInt("##v", v, lo, hi, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
    ImGui::PopStyleVar(2);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
        *v = 0;
        ch = true;
    }
    ImGui::PopID();
    return ch;
}

static bool row_switch(const char* label, bool* v, const char* tip = nullptr) {
    const float x1 = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (tip) ui::tooltip(tip);
    ImGui::SameLine(x1 - px(44));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - px(24)) * 0.5f);
    return ui::toggle(label, v);
}

static void auto_straighten() {
    Camera* c = cur_cam();
    if (!c || !A.v->shown) {
        notify(tr("No picture yet"));
        return;
    }
    float a;
    const AVFrame* f = A.v->raw ? A.v->raw : A.v->shown;
    if (!detect_tilt(f, c->look, a)) {
        notify(tr("No clear edges found. Use \"Draw line\" or the slider instead."));
        return;
    }
    c->look.angle = a;
    look_changed();
    char t[96];
    snprintf(t, sizeof t, tr("Straightened by %.1f°"), a);
    show_toast(t);
}

void ui_image() {
    A.show_guides = false;
    Camera* c = cur_cam();
    if (!A.show_image || !c) {
        if (A.compare) {
            A.compare = false;
            if (c) A.v->player->set_look(c->look);
        }
        return;
    }
    if (any_dialog()) return;
    ImGuiIO& io = ImGui::GetIO();
    Look& l = c->look;
    const float w = image_panel_width();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - w, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, io.DisplaySize.y), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(14)));
    ImGui::Begin("##image", nullptr, (kOverlayFlags & ~ImGuiWindowFlags_NoScrollbar));
    bool ch = false;

    ImGui::PushFont(ui::font_title);
    ImGui::TextUnformatted(tr("Adjust picture"));
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - px(34));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(5));
    if (ui::icon_button("##close", ui::Icon::Close, tr("Close (E)"))) A.show_image = false;

    // ---- straighten
    ui::heading(tr("Straighten"));
    const float sp = ImGui::GetStyle().ItemSpacing.x, half = std::floor((ImGui::GetContentRegionAvail().x - sp) * 0.5f);
    if (ui::primary_button(tr("Automatic"), ImVec2(half, 0))) auto_straighten();
    ui::tooltip(tr("Finds long edges in the picture and makes them level or upright"));
    ImGui::SameLine();
    {
        const bool on = A.line_tool != 0;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.35f));
        if (ImGui::Button(tr("Draw line"), ImVec2(half, 0))) A.line_tool = on ? 0 : 1;
        if (on) ImGui::PopStyleColor();
        ui::tooltip(tr("Draw a line along something that should be level or upright, such as a shelf or a door frame"));
    }
    {
        const float b = ImGui::GetFrameHeight();
        auto step = [&](const char* id, float d) {
            ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
            if (ImGui::Button(id, ImVec2(b, b))) {
                l.angle = std::round((l.angle + d) * 10) / 10;
                ch = true;
            }
            A.show_guides |= ImGui::IsItemHovered() || ImGui::IsItemActive();
            ImGui::PopItemFlag();
        };
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
        step("–", -0.1f);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-(b + sp));
        // the number sits on top of the grab: keep it readable
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.45f));
        if (ImGui::SliderFloat("##angle", &l.angle, -45, 45, "%.1f°", ImGuiSliderFlags_AlwaysClamp)) {
            l.angle = std::round(l.angle * 10) / 10;
            ch = true;
        }
        ImGui::PopStyleColor();
        A.show_guides |= ImGui::IsItemActive();
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            l.angle = 0;
            ch = true;
        }
        ui::tooltip(tr("Double-click = 0°, Ctrl+click = type a number"));
        ImGui::SameLine();
        step("+", 0.1f);
        ImGui::PopStyleVar();
    }
    if (row_switch(tr("Hide slanted edges"), &l.crop, tr("Enlarges the picture a little, so that no black corners are visible"))) ch = true;
    {
        const float g = (ImGui::GetContentRegionAvail().x - px(38) * 4) / 3;
        if (ui::icon_button("##tl", ui::Icon::TurnLeft, tr("Turn left by 90°"))) l.quarter = (l.quarter + 3) % 4, ch = true;
        ImGui::SameLine(0, g);
        if (ui::icon_button("##tr", ui::Icon::TurnRight, tr("Turn right by 90°"))) l.quarter = (l.quarter + 1) % 4, ch = true;
        ImGui::SameLine(0, g);
        // the mirror buttons work on what is seen, also after a quarter turn
        bool& mh = l.quarter & 1 ? l.flip_v : l.flip_h;
        bool& mv = l.quarter & 1 ? l.flip_h : l.flip_v;
        if (ui::icon_button("##mh", ui::Icon::MirrorH, tr("Mirror left and right"), mh)) mh = !mh, ch = true;
        ImGui::SameLine(0, g);
        if (ui::icon_button("##mv", ui::Icon::MirrorV, tr("Mirror top and bottom"), mv)) mv = !mv, ch = true;
    }

    // ---- filters
    ImGui::Dummy(ImVec2(0, px(2)));
    ImGui::Separator();
    ui::heading(tr("Filters"));
    {
        const float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(9), px(4)));
        float x = 0;
        for (int i = 0; i < kFilterPresets; i++) {
            Look t = l;
            apply_filter_preset(t, i);
            const bool on = t.same_filters(l);
            const float bw = button_width(tr(kFilterPresetNames[i]));
            if (i && x + bw <= full) ImGui::SameLine(x0 + x);
            else x = 0;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(ui::kAccent.x, ui::kAccent.y, ui::kAccent.z, 0.35f));
            if (ImGui::Button(tr(kFilterPresetNames[i]))) l = t, ch = true;
            if (on) ImGui::PopStyleColor();
            x += bw + px(6);
        }
        ImGui::PopStyleVar();
    }
    if (row_switch(tr("Automatic contrast"), &l.auto_levels, tr("Uses the full range from black to white, e.g. in fog or at dusk"))) ch = true;
    ch |= slider(tr("Brightness"), &l.brightness, -100, 100);
    ch |= slider(tr("Contrast"), &l.contrast, -100, 100);
    ch |= slider(tr("Shadows"), &l.shadows, -100, 100);
    ch |= slider(tr("Local contrast"), &l.clarity, 0, 100);
    ch |= slider(tr("Sharpness"), &l.sharpness, 0, 100);
    ch |= slider(tr("Noise reduction"), &l.denoise, 0, 100);
    ch |= slider(tr("Saturation"), &l.saturation, -100, 100);
    ch |= slider(tr("Colour temperature"), &l.warmth, -100, 100);

    // ---- effects
    ImGui::Dummy(ImVec2(0, px(2)));
    ImGui::Separator();
    ui::heading(tr("Effect"));
    static const char* const effects[] = {"None", "Black and white", "Sepia", "Negative", "Night vision green", "False colours"};
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##effect", tr(effects[(int)l.effect]), ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < (int)Effect::Count; i++)
            if (ImGui::Selectable(tr(effects[i]), i == (int)l.effect)) l.effect = (Effect)i, ch = true;
        ImGui::EndCombo();
    }

    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::Button(tr("Hold: original"), ImVec2(half, 0));
    const bool cmp = ImGui::IsItemActive();
    ui::tooltip(tr("Shows the camera's own picture while the button is held"));
    ImGui::SameLine();
    if (ImGui::Button(tr("Reset all"), ImVec2(half, 0))) l = Look(), ch = true;
    ui::text_muted(tr("Applies to this camera only. Recordings always contain the camera's original picture."));
    ImGui::End();
    ImGui::PopStyleVar(2);

    if (cmp != A.compare) {
        A.compare = cmp;
        A.v->player->set_look(shown_look());
    }
    if (ch) look_changed();
    if (!ImGui::IsAnyItemActive()) save_look_if_dirty();
}

// ---------------------------------------------------------------- line tool

bool line_tool_mouse(const SDL_Event& e) {
    if (!A.line_tool) return false;
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT) {
        A.line_tool = 0;
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (ImGui::GetIO().WantCaptureMouse) return false;
        A.line_x0 = A.line_x1 = (float)e.button.x;
        A.line_y0 = A.line_y1 = (float)e.button.y;
        A.line_tool = 2;
        return true;
    }
    if (e.type == SDL_MOUSEMOTION && A.line_tool == 2) {
        A.line_x1 = (float)e.motion.x;
        A.line_y1 = (float)e.motion.y;
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT && A.line_tool == 2) {
        A.line_tool = 1;
        const float dx = A.line_x1 - A.line_x0, dy = A.line_y1 - A.line_y0;
        Camera* c = cur_cam();
        if (!c || std::sqrt(dx * dx + dy * dy) < px(30)) return true;  // a click is not a line
        float t = std::atan2(dy, dx) * 57.29578f;  // clockwise, because y points down
        t -= std::round(t / 90) * 90;              // against the nearest axis
        c->look.angle = std::round((c->look.angle - t) * 10) / 10;
        A.line_tool = 0;
        look_changed();
        save_look_if_dirty();
        return true;
    }
    return false;
}

void ui_line_tool() {
    if (!cur_cam() || any_dialog()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const SDL_FRect r = video_rect();
    if (A.show_guides && !A.compare) {  // level lines to judge the picture by
        for (int i = 1; i < 8; i++) {
            const float x = r.x + r.w * i / 8, y = r.y + r.h * i / 8;
            for (int p = 0; p < 2; p++) {
                const ImU32 col = p ? IM_COL32(255, 255, 255, 95) : IM_COL32(0, 0, 0, 70);
                const float th = p ? px(1) : px(3);
                dl->AddLine(ImVec2(x, r.y), ImVec2(x, r.y + r.h), col, th);
                dl->AddLine(ImVec2(r.x, y), ImVec2(r.x + r.w, y), col, th);
            }
        }
    }
    if (!A.line_tool) return;
    ImFont* f = ui::font_bold;
    const char* hint = tr("Draw along an edge that should be level or upright. Right-click cancels.");
    const float wrap = r.w - px(60);
    const ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, hint);
    const ImVec2 p(r.x + (r.w - ts.x) * 0.5f, r.y + px(56));
    dl->AddRectFilled(ImVec2(p.x - px(14), p.y - px(8)), ImVec2(p.x + ts.x + px(14), p.y + ts.y + px(8)), rgba(ui::kOverlay), px(12));
    dl->AddText(f, f->FontSize, p, rgba(ui::kText), hint, nullptr, wrap);
    if (A.line_tool == 2) {
        const ImVec2 a(A.line_x0, A.line_y0), b(A.line_x1, A.line_y1);
        dl->AddLine(a, b, IM_COL32(0, 0, 0, 150), px(5));
        dl->AddLine(a, b, rgba(ui::kAccentHover), px(2.5f));
        for (const ImVec2& q : {a, b}) dl->AddCircleFilled(q, px(5), rgba(ui::kAccentHover), 16);
    }
    if (!ImGui::GetIO().WantCaptureMouse) ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
}
