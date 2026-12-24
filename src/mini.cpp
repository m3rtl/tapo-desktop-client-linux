// Tapo Desktop Client – mini window: small, frameless, always in front
#include "app_state.h"

#include <algorithm>
#include <cmath>

static float aspect() {
    int w = 16, h = 9;
    if (A.v->tex_w && A.v->tex_h) look_size(shown_look(), A.v->tex_w, A.v->tex_h, w, h);
    return (float)w / (float)h;
}

static int min_width() { return (int)px(200); }

void mini_fit() {
    if (!A.mini) return;
    int w, h;
    SDL_GetWindowSize(A.win, &w, &h);
    const int nh = (int)std::lround(w / aspect());
    if (nh != h) SDL_SetWindowSize(A.win, w, nh);
}

static void remember() {
    SDL_GetWindowPosition(A.win, &A.store.set.mini_x, &A.store.set.mini_y);
    int h;
    SDL_GetWindowSize(A.win, &A.store.set.mini_w, &h);
}

void set_mini(bool on) {
    if (on == A.mini) return;
    if (on) {
        if (!cur_cam()) return;
        save_look_if_dirty();
        if (A.grid) set_grid(false);
        if (A.fullscreen) {
            A.fullscreen = false;
            SDL_SetWindowFullscreen(A.win, 0);
        }
        A.mini_restore_max = (SDL_GetWindowFlags(A.win) & SDL_WINDOW_MAXIMIZED) != 0;
        if (A.mini_restore_max) SDL_RestoreWindow(A.win);
        SDL_GetWindowPosition(A.win, &A.mini_restore.x, &A.mini_restore.y);
        SDL_GetWindowBordersSize(A.win, &A.mini_border, nullptr, nullptr, nullptr);
        SDL_GetWindowSize(A.win, &A.mini_restore.w, &A.mini_restore.h);
        A.mini = true;
        A.show_image = A.loupe = A.loupe_hold = false;
        A.line_tool = 0;
        reset_zoom();
        Settings& s = A.store.set;
        const int disp = std::max(0, SDL_GetWindowDisplayIndex(A.win));
        SDL_Rect ub{0, 0, 1280, 720};
        SDL_GetDisplayUsableBounds(disp, &ub);
        const int w = std::clamp(s.mini_w > 0 ? s.mini_w : (int)px(400), min_width(), std::max(min_width(), ub.w));
        const int h = (int)std::lround(w / aspect());
        // the remembered place may be on a monitor that is gone
        bool visible = false;
        for (int i = 0; s.mini_w > 0 && i < SDL_GetNumVideoDisplays(); i++) {
            SDL_Rect r;
            if (SDL_GetDisplayBounds(i, &r) != 0) continue;
            visible |= s.mini_x + w / 2 >= r.x && s.mini_x + w / 2 < r.x + r.w && s.mini_y + h / 2 >= r.y && s.mini_y + h / 2 < r.y + r.h;
        }
        const int x = visible ? s.mini_x : ub.x + ub.w - w - (int)px(24), y = visible ? s.mini_y : ub.y + ub.h - h - (int)px(24);
        SDL_SetWindowMinimumSize(A.win, min_width(), (int)px(80));
        SDL_SetWindowBordered(A.win, SDL_FALSE);
        SDL_SetWindowAlwaysOnTop(A.win, SDL_TRUE);
        SDL_SetWindowSize(A.win, w, h);
        SDL_SetWindowPosition(A.win, x, y);
    } else {
        remember();
        A.mini = false;
        A.mini_drag = 0;
        SDL_SetWindowAlwaysOnTop(A.win, SDL_FALSE);
        SDL_SetWindowBordered(A.win, SDL_TRUE);
        // SDL takes the frame into account when it moves the window, but learns its size only
        // when the window manager reports it. Without waiting the window would creep downwards.
        for (int i = 0, top = 0; A.mini_border > 0 && i < 30; i++) {
            SDL_PumpEvents();
            if (SDL_GetWindowBordersSize(A.win, &top, nullptr, nullptr, nullptr) == 0 && top > 0) break;
            SDL_Delay(10);
        }
        SDL_SetWindowSize(A.win, A.mini_restore.w, A.mini_restore.h);
        SDL_SetWindowPosition(A.win, A.mini_restore.x, A.mini_restore.y);
        SDL_SetWindowMinimumSize(A.win, (int)(480 * ui::scale), (int)(320 * ui::scale));
        if (A.mini_restore_max) SDL_MaximizeWindow(A.win);
        reset_zoom();
        A.store.save();
    }
}

// 0 = middle, 2..5 = corner (top left, top right, bottom left, bottom right)
static int corner_at(int x, int y) {
    int w, h;
    SDL_GetWindowSize(A.win, &w, &h);
    const int c = (int)px(18);
    const bool l = x < c, r = x >= w - c, t = y < c, b = y >= h - c;
    return l && t ? 2 : r && t ? 3 : l && b ? 4 : r && b ? 5 : 0;
}

bool mini_mouse(const SDL_Event& e) {
    if (!A.mini) return false;
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (ImGui::GetIO().WantCaptureMouse) return false;
        if (e.button.clicks == 2) {
            set_mini(false);
            return true;
        }
        const int c = corner_at(e.button.x, e.button.y);
        A.mini_drag = c ? c : 1;
        SDL_GetGlobalMouseState(&A.mini_mx, &A.mini_my);
        SDL_GetWindowPosition(A.win, &A.mini_start.x, &A.mini_start.y);
        SDL_GetWindowSize(A.win, &A.mini_start.w, &A.mini_start.h);
        SDL_CaptureMouse(SDL_TRUE);
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT && A.mini_drag) {
        A.mini_drag = 0;
        SDL_CaptureMouse(SDL_FALSE);
        remember();
        return true;
    }
    if (e.type == SDL_MOUSEMOTION && A.mini_drag) {
        int mx, my;  // global: window coordinates jump while the window itself moves
        SDL_GetGlobalMouseState(&mx, &my);
        const int dx = mx - A.mini_mx, dy = my - A.mini_my;
        const SDL_Rect& s = A.mini_start;
        if (A.mini_drag == 1) {
            SDL_SetWindowPosition(A.win, s.x + dx, s.y + dy);
        } else {
            const bool left = A.mini_drag == 2 || A.mini_drag == 4, top = A.mini_drag == 2 || A.mini_drag == 3;
            const int w = std::clamp(s.w + (left ? -dx : dx), min_width(), 3840), h = (int)std::lround(w / aspect());
            SDL_SetWindowSize(A.win, w, h);
            if (left || top) SDL_SetWindowPosition(A.win, left ? s.x + s.w - w : s.x, top ? s.y + s.h - h : s.y);
        }
        return true;
    }
    return false;
}

void ui_mini(float alpha) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const Camera* c = cur_cam();
    if (!c) return;
    ImFont* f = ui::font_body;
    const float fs = f->FontSize * 0.86f;
    if (!A.v->player->live()) {
        const std::string err = secrets_error(c->id), st = !err.empty() ? err : c->pw_missing ? tr("Waiting for the keyring…") : A.v->player->status();
        const float wrap = io.DisplaySize.x - px(24);
        const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, wrap, st.c_str());
        dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 150));
        dl->AddText(f, fs, ImVec2((io.DisplaySize.x - ts.x) * 0.5f, (io.DisplaySize.y - ts.y) * 0.5f), rgba(ui::kText), st.c_str(), nullptr, wrap);
    }
    if (const unsigned what = A.detect.active(c->id))
        ui::draw_icon(dl, what & kPersonBit ? ui::Icon::Person : ui::Icon::Paw, ImVec2(px(32), px(14)), px(15), rgba(what & kPersonBit ? ui::kAccentHover : ui::kWarn));
    if (A.v->player->recording_wanted()) dl->AddCircleFilled(ImVec2(px(14), px(14)), px(5), IM_COL32(240, 60, 60, 255), 16);
    if (alpha > 0.01f) {  // the way back, visible while the mouse is over the window
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - px(6), px(6)), ImGuiCond_Always, ImVec2(1, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(10));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(px(10), px(10)));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kOverlay);
        ImGui::Begin("##miniback", nullptr, kOverlayFlags | ImGuiWindowFlags_AlwaysAutoResize);
        const bool back = ui::icon_button("##back", ui::Icon::Fullscreen, tr("Back to the normal window (Esc, T or double-click)"));
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(4);
        dl->AddRect(ImVec2(px(0.5f), px(0.5f)), ImVec2(io.DisplaySize.x - px(0.5f), io.DisplaySize.y - px(0.5f)), rgba(ImVec4(1, 1, 1, 0.35f), alpha), 0, 0, px(1));
        if (!io.WantCaptureMouse) {
            const int k = A.mini_drag > 1 ? A.mini_drag : corner_at((int)io.MousePos.x, (int)io.MousePos.y);
            ImGui::SetMouseCursor(k == 2 || k == 5 ? ImGuiMouseCursor_ResizeNWSE : k ? ImGuiMouseCursor_ResizeNESW
                                                                              : A.mini_drag ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Arrow);
        }
        if (back) set_mini(false);
    }
}
