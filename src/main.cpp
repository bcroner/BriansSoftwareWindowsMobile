// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/builtin_apps.hpp"
#include "hal/telephony_hal.hpp"
#include "shell/action_center.hpp"
#include "shell/all_apps_drawer.hpp"
#include "shell/live_tile_grid.hpp"
#include "shell/lock_screen.hpp"
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

namespace {

constexpr float kPi = 3.14159265358979323846f;

void LoadMetroFont(ImGuiIO& io) {
    const char* candidates[] = {
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/SFNS.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    for (const char* path : candidates) {
        FILE* f = std::fopen(path, "rb");
        if (f) { std::fclose(f); io.Fonts->AddFontFromFileTTF(path, 19.0f); return; }
    }
    io.Fonts->AddFontDefault();
}

std::string CurrentTimeString() {
    std::time_t now = std::time(nullptr);
    std::tm* local = std::localtime(&now);
    char buf[16]{};
    if (local) { std::strftime(buf, sizeof(buf), "%I:%M", local); }
    return buf[0] == '0' ? std::string(buf + 1) : std::string(buf);
}

std::string CurrentDateString() {
    std::time_t now = std::time(nullptr);
    std::tm* local = std::localtime(&now);
    char buf[48]{};
    if (local) { std::strftime(buf, sizeof(buf), "%A, %B %d", local); }
    return std::string(buf);
}

} // namespace

int main(int argc, char** argv) {
    bool headless = false;
    for (int ai = 1; ai < argc; ++ai) {
        if (std::string(argv[ai]) == "--headless") { headless = true; }
    }
    if (headless) { SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy"); }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "BriansSoftwareWindowsMobile",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        450, 820,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!window) { SDL_Quit(); return 1; }

    Uint32 rflags = headless ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, rflags);
    if (!renderer) { SDL_DestroyWindow(window); SDL_Quit(); return 1; }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    LoadMetroFont(io);

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.WindowPadding = ImVec2(0.0f, 0.0f);

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    bswm::shell::LiveTileGrid grid(4);
    auto populate_default_tiles = [&]() {
        grid.clear();
        grid.add_tile({"phone", "Phone", "CALL", "Recent Call", "Brian Croner - Mobile (Just now)", "bswm-dialer", bswm::shell::TileSize::Medium, 16, 124, 16});
        grid.add_tile({"msg", "Messaging", "SMS", "Unread Thread", "Clean-room AGPLv3 build active.", "bswm-sms", bswm::shell::TileSize::Medium, 0, 120, 215});
        grid.add_tile({"mail", "BriansMail", "MAIL", "Inbox (2)", "BriansSoftwareWindowsMobile v0.6 ready", "bswm-mail", bswm::shell::TileSize::Wide, 0, 90, 158});
        grid.add_tile({"browser", "BriansWeb", "WEB", "", "", "bswm-browser", bswm::shell::TileSize::Medium, 0, 130, 114});
        grid.add_tile({"calc", "Calc", "CALC", "", "", "bswm-calc", bswm::shell::TileSize::Small, 0, 120, 215});
        grid.add_tile({"cam", "Camera", "CAM", "", "", "bswm-camera", bswm::shell::TileSize::Small, 80, 80, 80});
        grid.add_tile({"music", "Music", "AUD", "", "", "bswm-music", bswm::shell::TileSize::Small, 232, 17, 35});
        grid.add_tile({"files", "Files", "DIR", "", "", "bswm-files", bswm::shell::TileSize::Small, 218, 165, 32});
        grid.add_tile({"store", "App Store", "APPS", "AGPLv3 Catalog", "16 open-source packages available", "bswm-store", bswm::shell::TileSize::Medium, 180, 0, 158});
        grid.add_tile({"settings", "Settings", "SYS", "System Status", "Wayland / SDL2 Compositor - 60 FPS", "bswm-settings", bswm::shell::TileSize::Wide, 80, 80, 80});
    };
    if (!grid.load_layout()) {
        populate_default_tiles();
        grid.save_layout();
    }
    bswm::hal::LinuxDbusTelephonyHAL telephony_hal;
    auto signal_status = telephony_hal.query_signal();

    int press_hold_idx = -1;
    float press_hold_sec = 0.0f;
    float press_start_x = 0.0f, press_start_y = 0.0f;

    bswm::shell::ActionCenter action_center;
    bswm::shell::LockScreen lock_screen;
    bswm::shell::AllAppsDrawer all_apps;
    bswm::apps::BuiltinApps builtin_apps;

    std::string active_status = "Swipe left for All Apps • Pull top bar for Action Center";
    std::string continuum_window_title = "BriansWord — CleanRoomSpec.md";
    bool continuum_start_open = false;
    bool prev_continuum = false;

    bool horiz_tracking = false;
    float horiz_start_x = 0.0f, horiz_start_y = 0.0f;

    bool running = true;
    int frame_count = 0;
    uint64_t last_ticks = SDL_GetTicks64();
    while (running) {
        if (headless && frame_count == 1) { lock_screen.unlock(); }
        if (headless && ++frame_count >= 3) { running = false; }
        bool continuum = action_center.is_continuum_enabled();
        if (continuum != prev_continuum) {
            prev_continuum = continuum;
            if (continuum) {
                SDL_SetWindowSize(window, 1220, 740);
                SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                action_center.close();
                all_apps.close();
            } else {
                SDL_SetWindowSize(window, 450, 820);
                SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                continuum_start_open = false;
            }
        }

        int win_w = 450, win_h = 820;
        SDL_GetWindowSize(window, &win_w, &win_h);
        const float fw = (float)win_w;
        const float fh = (float)win_h;

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_l) {
                grid.set_edit_mode(false);
                action_center.close();
                all_apps.close();
                lock_screen.lock();
            } else if (event.type == SDL_KEYDOWN && (event.key.keysym.sym == SDLK_e || event.key.keysym.sym == SDLK_ESCAPE)) {
                if (event.key.keysym.sym == SDLK_ESCAPE) { grid.set_edit_mode(false); }
                else { grid.set_edit_mode(!grid.is_edit_mode()); }
                active_status = grid.is_edit_mode() ? "Edit Mode: Drag tiles to reorder • Click [S/M/W] to resize" : "Start Screen";
            } else if (!continuum && event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                float mx = (float)event.button.x, my = (float)event.button.y;
                if (lock_screen.is_locked()) {
                    lock_screen.begin_swipe_up(my);
                } else if (my <= 44.0f || (action_center.is_open() && my >= fh * action_center.pull_progress() - 48.0f)) {
                    action_center.begin_drag(my);
                } else if (!action_center.is_open() && !all_apps.is_letter_overlay_open()) {
                    horiz_tracking = true;
                    horiz_start_x = mx;
                    horiz_start_y = my;
                }
            } else if (!continuum && event.type == SDL_MOUSEMOTION) {
                float my = (float)event.motion.y;
                if (lock_screen.is_locked()) { lock_screen.update_swipe_up(my, fh); }
                else { action_center.update_drag(my, fh); }
            } else if (!continuum && event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
                float mx = (float)event.button.x, my = (float)event.button.y;
                press_hold_idx = -1;
                press_hold_sec = 0.0f;
                if (grid.is_dragging()) { grid.end_drag(); }
                if (lock_screen.is_locked()) { lock_screen.end_swipe_up(); }
                else { action_center.end_drag(); }
                if (horiz_tracking) {
                    horiz_tracking = false;
                    float dx = mx - horiz_start_x;
                    float dy = std::abs(my - horiz_start_y);
                    if (dx < -70.0f && dy < 60.0f) { all_apps.open(); }
                    else if (dx > 70.0f && dy < 60.0f) { all_apps.close(); }
                }
            } else if (event.type == SDL_MOUSEWHEEL && !lock_screen.is_locked() && !action_center.is_open()) {
                if (all_apps.is_open() && !all_apps.is_letter_overlay_open()) {
                    all_apps.on_scroll(-event.wheel.y * 28.0f);
                } else if (!continuum) {
                    grid.on_touch_scroll(-event.wheel.y * 28.0f);
                }
            }
        }

        uint64_t now = SDL_GetTicks64();
        float dt = std::min(0.05f, (float)(now - last_ticks) / 1000.0f);
        last_ticks = now;
        grid.update(dt);
        action_center.update(dt);
        lock_screen.update(dt);
        all_apps.update(dt);
        builtin_apps.update(dt);

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(fw, fh));
        ImGui::Begin("BSWMShell", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(fw, fh), IM_COL32(0, 0, 0, 255));
        if (!continuum) {
            const float slide_x = -fw * all_apps.slide_progress();
            const float margin = 16.0f, gutter = 10.0f;
            const float usable_w = fw - margin * 2.0f;
            auto layout = grid.compute_layout(margin + slide_x, 44.0f - grid.scroll_offset(), usable_w, gutter);

            if (press_hold_idx >= 0 && !grid.is_dragging()) {
                press_hold_sec += dt;
                int imx = 0, imy = 0;
                SDL_GetMouseState(&imx, &imy);
                float moved = std::hypot((float)imx - press_start_x, (float)imy - press_start_y);
                if (press_hold_sec >= 0.42f || (grid.is_edit_mode() && moved > 6.0f)) {
                    grid.begin_drag((size_t)press_hold_idx, (float)imx, (float)imy);
                    horiz_tracking = false;
                    active_status = "Edit Mode: Drag to reorder • Click [S/M/W] to resize";
                }
            }

            if (grid.is_dragging()) {
                int imx = 0, imy = 0;
                SDL_GetMouseState(&imx, &imy);
                grid.update_drag((float)imx, (float)imy, layout);
                layout = grid.compute_layout(margin + slide_x, 44.0f - grid.scroll_offset(), usable_w, gutter);
            }

            float max_bottom_y = 120.0f;
            for (const auto& r : layout) { max_bottom_y = std::max(max_bottom_y, r.y + r.h); }

            auto& tiles = grid.tiles();
            auto render_single_tile = [&](size_t i, bool floating_drag) {
                auto& tile = tiles[i];
                const auto& rect = layout[i];
                const float angle = tile.flip_progress * kPi;
                const float cos_a = std::cos(angle);
                const bool show_back = (tile.flip_progress > 0.5f);

                float scale = tile.press_scale;
                if (floating_drag) { scale = 1.06f; }
                else if (grid.is_edit_mode() && grid.selected_index() != (int)i) {
                    scale = 0.94f + 0.012f * std::sin(grid.edit_anim_phase() + (float)i * 1.3f);
                }

                const float height_scale = std::max(0.04f, std::abs(cos_a)) * scale;
                const float width_scale = (1.0f - 0.04f * std::sin(angle)) * scale;
                const float draw_w = rect.w * width_scale, draw_h = rect.h * height_scale;
                float center_x = floating_drag ? grid.drag_x() : (rect.x + rect.w * 0.5f);
                float center_y = floating_drag ? grid.drag_y() : (rect.y + rect.h * 0.5f);

                ImVec2 p_min(center_x - draw_w * 0.5f, center_y - draw_h * 0.5f);
                ImVec2 p_max(center_x + draw_w * 0.5f, center_y + draw_h * 0.5f);

                const float shade = 0.65f + 0.35f * std::abs(cos_a);
                dl->AddRectFilled(p_min, p_max, IM_COL32(
                    (uint8_t)std::min(255.0f, tile.r * shade),
                    (uint8_t)std::min(255.0f, tile.g * shade),
                    (uint8_t)std::min(255.0f, tile.b * shade), floating_drag ? 235 : 255));
                ImU32 border_col = (grid.is_edit_mode() && grid.selected_index() == (int)i) ? IM_COL32(255, 255, 255, 240) : IM_COL32(255, 255, 255, 38);
                dl->AddRect(p_min, p_max, border_col, 0.0f, 0, floating_drag ? 2.5f : 1.0f);

                const bool can_interact = !lock_screen.is_locked() && !action_center.is_open() && !all_apps.is_open() && !builtin_apps.is_app_open();
                if (can_interact && !floating_drag) {
                    ImGui::SetCursorScreenPos(ImVec2(rect.x, rect.y));
                    ImGui::PushID((int)i);
                    ImGui::InvisibleButton("##tile", ImVec2(rect.w, rect.h));
                    grid.set_pressed(i, ImGui::IsItemActive());
                    if (ImGui::IsItemActivated()) {
                        press_hold_idx = (int)i;
                        press_hold_sec = 0.0f;
                        int imx = 0, imy = 0;
                        SDL_GetMouseState(&imx, &imy);
                        press_start_x = (float)imx;
                        press_start_y = (float)imy;
                        if (grid.is_edit_mode()) { grid.set_selected_index((int)i); }
                    }
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !grid.is_dragging()) {
                        if (grid.is_edit_mode()) { grid.set_selected_index((int)i); }
                        else { builtin_apps.launch(tile.exec_command); active_status = "Active: " + tile.title; }
                    }
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !grid.is_edit_mode()) { grid.trigger_flip(i); }
                    ImGui::PopID();
                }

                if (height_scale > 0.35f) {
                    const bool is_small = (tile.size == bswm::shell::TileSize::Small);
                    if (!show_back || is_small) {
                        ImVec2 glyph_sz = ImGui::CalcTextSize(tile.front_glyph.c_str());
                        dl->AddText(ImVec2(center_x - glyph_sz.x * 0.5f, center_y - glyph_sz.y * (is_small ? 0.5f : 0.65f)), IM_COL32(255, 255, 255, 245), tile.front_glyph.c_str());
                        if (!is_small) { dl->AddText(ImVec2(p_min.x + 12.0f, p_max.y - 28.0f), IM_COL32(255, 255, 255, 255), tile.title.c_str()); }
                    } else {
                        dl->AddText(ImVec2(p_min.x + 12.0f, p_min.y + 12.0f), IM_COL32(255, 255, 255, 255), tile.live_badge_title.c_str());
                        dl->AddText(nullptr, 15.0f, ImVec2(p_min.x + 12.0f, p_min.y + 38.0f), IM_COL32(235, 242, 255, 230), tile.live_badge_text.c_str(), nullptr, draw_w - 24.0f);
                        dl->AddText(nullptr, 14.0f, ImVec2(p_min.x + 12.0f, p_max.y - 24.0f), IM_COL32(255, 255, 255, 190), tile.title.c_str());
                    }
                }

                if (can_interact && grid.is_edit_mode() && grid.selected_index() == (int)i && !grid.is_dragging()) {
                    const float badge_sz = 26.0f;
                    ImVec2 unpin_pos(p_max.x - badge_sz - 4.0f, p_min.y + 4.0f);
                    dl->AddRectFilled(unpin_pos, ImVec2(unpin_pos.x + badge_sz, unpin_pos.y + badge_sz), IM_COL32(20, 20, 24, 245));
                    dl->AddRect(unpin_pos, ImVec2(unpin_pos.x + badge_sz, unpin_pos.y + badge_sz), IM_COL32(255, 255, 255, 220));
                    dl->AddText(nullptr, 14.0f, ImVec2(unpin_pos.x + 8.0f, unpin_pos.y + 5.0f), IM_COL32(255, 255, 255, 255), "X");
                    ImGui::SetCursorScreenPos(unpin_pos);
                    ImGui::PushID((int)(4000 + i));
                    if (ImGui::InvisibleButton("##unpin", ImVec2(badge_sz, badge_sz))) { grid.remove_tile(i); active_status = "Unpinned tile from Start"; }
                    ImGui::PopID();

                    const char* sz_lbl = (tile.size == bswm::shell::TileSize::Small) ? "S" : (tile.size == bswm::shell::TileSize::Medium) ? "M" : "W";
                    ImVec2 res_pos(p_max.x - badge_sz - 4.0f, p_max.y - badge_sz - 4.0f);
                    dl->AddRectFilled(res_pos, ImVec2(res_pos.x + badge_sz, res_pos.y + badge_sz), IM_COL32(0, 120, 215, 250));
                    dl->AddRect(res_pos, ImVec2(res_pos.x + badge_sz, res_pos.y + badge_sz), IM_COL32(255, 255, 255, 230));
                    dl->AddText(nullptr, 14.0f, ImVec2(res_pos.x + 7.0f, res_pos.y + 5.0f), IM_COL32(255, 255, 255, 255), sz_lbl);
                    ImGui::SetCursorScreenPos(res_pos);
                    ImGui::PushID((int)(4500 + i));
                    if (ImGui::InvisibleButton("##resize", ImVec2(badge_sz, badge_sz))) { grid.cycle_tile_size(i); active_status = std::string("Resized ") + tile.title + " -> " + sz_lbl; }
                    ImGui::PopID();
                }
            };

            for (size_t i = 0; i < tiles.size(); ++i) {
                if ((int)i == grid.dragging_index()) { continue; }
                render_single_tile(i, false);
            }
            if (grid.is_dragging() && grid.dragging_index() < (int)tiles.size()) { render_single_tile((size_t)grid.dragging_index(), true); }

            if (!lock_screen.is_locked() && !action_center.is_open() && !all_apps.is_open() && !builtin_apps.is_app_open()) {
                if (grid.is_edit_mode()) {
                    ImGui::SetCursorScreenPos(ImVec2(margin + slide_x, max_bottom_y + 10.0f));
                    if (ImGui::Button("Done", ImVec2(76.0f, 32.0f))) { grid.set_edit_mode(false); grid.save_layout(); active_status = "Layout saved to ~/.config/bswm"; }
                    ImGui::SetCursorScreenPos(ImVec2(margin + 84.0f + slide_x, max_bottom_y + 10.0f));
                    if (ImGui::Button("Reset", ImVec2(76.0f, 32.0f))) { populate_default_tiles(); grid.save_layout(); grid.set_edit_mode(false); active_status = "Default layout restored"; }
                }
                ImGui::SetCursorScreenPos(ImVec2(fw - 132.0f + slide_x, max_bottom_y + 10.0f));
                if (ImGui::Button("All apps ->", ImVec2(116.0f, 32.0f))) { grid.set_edit_mode(false); all_apps.open(); }
            }

            if (all_apps.is_open()) {
                const float drawer_x = fw + slide_x;
                dl->AddRectFilled(ImVec2(drawer_x, 32.0f), ImVec2(drawer_x + fw, fh - 70.0f), IM_COL32(0, 0, 0, 255));
                dl->AddText(nullptr, 24.0f, ImVec2(drawer_x + 18.0f, 42.0f), IM_COL32(255, 255, 255, 255), "All apps");
                ImGui::SetCursorScreenPos(ImVec2(drawer_x + fw - 96.0f, 42.0f));
                if (ImGui::Button("<- Start", ImVec2(80.0f, 28.0f))) { all_apps.close(); }

                float ay = 82.0f - all_apps.scroll_offset();
                char prev_header = '\0';
                const auto& apps = all_apps.apps();
                for (size_t idx = 0; idx < apps.size(); ++idx) {
                    char letter = (char)std::toupper((unsigned char)apps[idx].name[0]);
                    if (letter != prev_header) {
                        prev_header = letter;
                        if (ay >= 74.0f && ay <= fh - 110.0f) {
                            char h_str[] = {letter, '\0'};
                            dl->AddRect(ImVec2(drawer_x + 18.0f, ay), ImVec2(drawer_x + 50.0f, ay + 32.0f), IM_COL32(0, 120, 215, 255), 0.0f, 0, 1.5f);
                            dl->AddText(ImVec2(drawer_x + 28.0f, ay + 6.0f), IM_COL32(0, 140, 240, 255), h_str);
                            ImGui::SetCursorScreenPos(ImVec2(drawer_x + 18.0f, ay));
                            ImGui::PushID((int)(500 + idx));
                            if (ImGui::InvisibleButton("##letterhdr", ImVec2(32.0f, 32.0f))) { all_apps.toggle_letter_overlay(); }
                            ImGui::PopID();
                        }
                        ay += 38.0f;
                    }
                    if (ay >= 74.0f && ay <= fh - 110.0f) {
                        dl->AddRectFilled(ImVec2(drawer_x + 18.0f, ay), ImVec2(drawer_x + 58.0f, ay + 40.0f), IM_COL32(apps[idx].r, apps[idx].g, apps[idx].b, 255));
                        dl->AddText(nullptr, 13.0f, ImVec2(drawer_x + 23.0f, ay + 13.0f), IM_COL32(255, 255, 255, 255), apps[idx].glyph.c_str());
                        dl->AddText(ImVec2(drawer_x + 70.0f, ay + 10.0f), IM_COL32(255, 255, 255, 255), apps[idx].name.c_str());

                        ImGui::SetCursorScreenPos(ImVec2(drawer_x + 70.0f, ay));
                        ImGui::PushID((int)(800 + idx));
                        if (ImGui::InvisibleButton("##appitem", ImVec2(fw - 155.0f, 40.0f))) {
                            builtin_apps.launch(apps[idx].exec_command);
                            active_status = "Active: " + apps[idx].name;
                            all_apps.close();
                        }
                        ImGui::PopID();

                        ImGui::SetCursorScreenPos(ImVec2(drawer_x + fw - 72.0f, ay + 6.0f));
                        ImGui::PushID((int)(1100 + idx));
                        if (ImGui::Button("Pin", ImVec2(54.0f, 28.0f))) {
                            grid.add_tile({apps[idx].id, apps[idx].name, apps[idx].glyph, apps[idx].name, "Pinned from All Apps", apps[idx].exec_command, bswm::shell::TileSize::Medium, apps[idx].r, apps[idx].g, apps[idx].b});
                            grid.save_layout();
                            active_status = "Pinned " + apps[idx].name + " to Start";
                            all_apps.close();
                        }
                        ImGui::PopID();
                    }
                    ay += 52.0f;
                }

                if (all_apps.is_letter_overlay_open()) {
                    dl->AddRectFilled(ImVec2(drawer_x, 32.0f), ImVec2(drawer_x + fw, fh - 70.0f), IM_COL32(10, 10, 14, 246));
                    dl->AddText(ImVec2(drawer_x + 24.0f, 52.0f), IM_COL32(255, 255, 255, 255), "Jump to letter");
                    const char* letters = "#ABCDEFGHIJKLMNOPQRSTUVWXYZ";
                    const float cell = 64.0f, gap = 10.0f;
                    for (int li = 0; li < 27; ++li) {
                        int c = li % 5, r = li / 5;
                        float lx = drawer_x + 34.0f + c * (cell + gap);
                        float ly = 96.0f + r * (cell + gap);
                        dl->AddRectFilled(ImVec2(lx, ly), ImVec2(lx + cell, ly + cell), IM_COL32(0, 120, 215, 255));
                        char lbuf[] = {letters[li], '\0'};
                        dl->AddText(nullptr, 24.0f, ImVec2(lx + 23.0f, ly + 19.0f), IM_COL32(255, 255, 255, 255), lbuf);
                        ImGui::SetCursorScreenPos(ImVec2(lx, ly));
                        ImGui::PushID(1500 + li);
                        if (ImGui::InvisibleButton("##jlet", ImVec2(cell, cell))) { all_apps.jump_to_letter(letters[li]); }
                        ImGui::PopID();
                    }
                }
            }
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(fw, 32.0f), IM_COL32(0, 0, 0, 230));
            std::string top_radio = signal_status.carrier_name + "  ||||  " + signal_status.wifi_ssid;
            dl->AddText(ImVec2(16.0f, 7.0f), IM_COL32(230, 230, 230, 255), top_radio.c_str());
            std::string time_str = CurrentTimeString();
            ImVec2 time_sz = ImGui::CalcTextSize(time_str.c_str());
            dl->AddText(ImVec2(fw - time_sz.x - 16.0f, 7.0f), IM_COL32(255, 255, 255, 255), time_str.c_str());

            const float ac_progress = action_center.pull_progress();
            if (ac_progress > 0.005f) {
                const float shade_h = fh * ac_progress;
                dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(fw, shade_h), IM_COL32(18, 18, 22, 248));
                dl->AddLine(ImVec2(0.0f, shade_h - 1.0f), ImVec2(fw, shade_h - 1.0f), IM_COL32(0, 120, 215, 255), 2.0f);
                if (shade_h > 90.0f) {
                    dl->AddText(ImVec2(16.0f, 14.0f), IM_COL32(255, 255, 255, 255), "ACTION CENTER");
                    ImGui::SetCursorScreenPos(ImVec2(fw - 84.0f, 10.0f));
                    if (ImGui::Button("Close", ImVec2(68.0f, 26.0f))) { action_center.close(); }
                    auto& toggles = action_center.toggles();
                    const float btn_gap = 8.0f, btn_w = (fw - 32.0f - btn_gap * 3.0f) * 0.25f, btn_h = 56.0f;
                    for (size_t idx = 0; idx < toggles.size(); ++idx) {
                        int col = (int)(idx % 4), row = (int)(idx / 4);
                        float bx = 16.0f + col * (btn_w + btn_gap), by = 48.0f + row * (btn_h + btn_gap);
                        if (by + btn_h > shade_h - 20.0f) break;
                        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + btn_w, by + btn_h), toggles[idx].enabled ? IM_COL32(0, 120, 215, 255) : IM_COL32(45, 45, 50, 255));
                        dl->AddText(nullptr, 13.0f, ImVec2(bx + 8.0f, by + 8.0f), IM_COL32(255, 255, 255, 255), toggles[idx].glyph.c_str());
                        dl->AddText(nullptr, 13.0f, ImVec2(bx + 8.0f, by + 32.0f), IM_COL32(240, 240, 240, 240), toggles[idx].label.c_str());
                        ImGui::SetCursorScreenPos(ImVec2(bx, by));
                        ImGui::PushID((int)(100 + idx));
                        if (ImGui::InvisibleButton("##qtoggle", ImVec2(btn_w, btn_h))) { action_center.toggle_setting(toggles[idx].id); if (toggles[idx].id == "wifi") telephony_hal.set_wifi_enabled(toggles[idx].enabled); if (toggles[idx].id == "cell") telephony_hal.set_wwan_enabled(toggles[idx].enabled); }
                        ImGui::PopID();
                    }
                    float notif_y = 182.0f;
                    if (shade_h > notif_y + 40.0f) {
                        dl->AddText(nullptr, 14.0f, ImVec2(16.0f, notif_y), IM_COL32(160, 160, 170, 255), "NOTIFICATIONS");
                        if (!action_center.notifications().empty()) {
                            ImGui::SetCursorScreenPos(ImVec2(fw - 96.0f, notif_y - 4.0f));
                            if (ImGui::Button("Clear all", ImVec2(80.0f, 22.0f))) { action_center.clear_notifications(); }
                        }
                        notif_y += 28.0f;
                        for (const auto& n : action_center.notifications()) {
                            if (notif_y + 68.0f > shade_h - 16.0f) break;
                            dl->AddRectFilled(ImVec2(16.0f, notif_y), ImVec2(fw - 16.0f, notif_y + 62.0f), IM_COL32(30, 30, 36, 255));
                            dl->AddRectFilled(ImVec2(16.0f, notif_y), ImVec2(20.0f, notif_y + 62.0f), IM_COL32(0, 120, 215, 255));
                            dl->AddText(nullptr, 14.0f, ImVec2(28.0f, notif_y + 6.0f), IM_COL32(120, 190, 255, 255), n.app_name.c_str());
                            dl->AddText(nullptr, 15.0f, ImVec2(28.0f, notif_y + 23.0f), IM_COL32(255, 255, 255, 255), n.title.c_str());
                            dl->AddText(nullptr, 13.0f, ImVec2(28.0f, notif_y + 41.0f), IM_COL32(200, 200, 205, 230), n.body.c_str());
                            notif_y += 70.0f;
                        }
                    }
                }
            }

            if (builtin_apps.is_app_open() && !action_center.is_open()) {
                builtin_apps.render(0.0f, 32.0f, fw, fh - 102.0f, false);
            }

            const float nav_h = 44.0f, nav_y = fh - nav_h;
            dl->AddRectFilled(ImVec2(0.0f, nav_y - 26.0f), ImVec2(fw, nav_y), IM_COL32(18, 18, 18, 240));
            dl->AddText(nullptr, 14.0f, ImVec2(14.0f, nav_y - 21.0f), IM_COL32(160, 210, 255, 255), active_status.c_str());
            dl->AddRectFilled(ImVec2(0.0f, nav_y), ImVec2(fw, fh), IM_COL32(10, 10, 10, 255));
            dl->AddText(ImVec2(fw * 0.20f, nav_y + 12.0f), IM_COL32(255, 255, 255, 255), "<");
            dl->AddText(ImVec2(fw * 0.49f, nav_y + 12.0f), IM_COL32(255, 255, 255, 255), "[#]");
            dl->AddText(ImVec2(fw * 0.78f, nav_y + 12.0f), IM_COL32(255, 255, 255, 255), "Q");

            if (!lock_screen.is_locked()) {
                ImGui::SetCursorScreenPos(ImVec2(fw * 0.12f, nav_y));
                if (ImGui::InvisibleButton("##navback", ImVec2(fw * 0.22f, nav_h))) {
                    if (builtin_apps.is_app_open()) { builtin_apps.close(); active_status = "Returned to Start"; }
                    else if (all_apps.is_open()) { all_apps.close(); }
                }
                ImGui::SetCursorScreenPos(ImVec2(fw * 0.39f, nav_y));
                if (ImGui::InvisibleButton("##navstart", ImVec2(fw * 0.22f, nav_h))) {
                    builtin_apps.close();
                    all_apps.close();
                    action_center.close();
                    active_status = "Start Screen";
                }
                ImGui::SetCursorScreenPos(ImVec2(fw * 0.68f, nav_y));
                if (ImGui::InvisibleButton("##navsearch", ImVec2(fw * 0.22f, nav_h))) {
                    builtin_apps.launch("bswm-browser");
                    active_status = "Active: BriansWeb";
                }
            }

            if (lock_screen.is_locked()) {
                const float offset_y = -fh * lock_screen.unlock_progress();
                dl->AddRectFilled(ImVec2(0.0f, offset_y), ImVec2(fw, fh + offset_y), IM_COL32(0, 0, 0, 252));
                dl->AddRectFilled(ImVec2(0.0f, offset_y), ImVec2(fw, 4.0f + offset_y), IM_COL32(0, 120, 215, 255));
                dl->AddText(nullptr, 72.0f, ImVec2(28.0f, fh * 0.50f + offset_y), IM_COL32(255, 255, 255, 255), time_str.c_str());
                std::string date_str = CurrentDateString();
                dl->AddText(nullptr, 22.0f, ImVec2(30.0f, fh * 0.50f + 78.0f + offset_y), IM_COL32(210, 210, 215, 255), date_str.c_str());
                dl->AddText(nullptr, 16.0f, ImVec2(30.0f, fh * 0.50f + 124.0f + offset_y), IM_COL32(0, 150, 255, 255), "CALL: 0   |   SMS: 1   |   MAIL: 2");
                dl->AddText(nullptr, 15.0f, ImVec2(30.0f, fh - 48.0f + offset_y), IM_COL32(150, 150, 160, 220), "^ Drag up anywhere to unlock");
            }
        } else {
            const float tb_h = 42.0f, desk_h = fh - tb_h;
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(fw, desk_h), IM_COL32(12, 26, 48, 255));

            dl->AddRectFilled(ImVec2(140.0f, 44.0f), ImVec2(fw - 80.0f, desk_h - 44.0f), IM_COL32(24, 26, 30, 255));
            dl->AddRectFilled(ImVec2(140.0f, 44.0f), ImVec2(fw - 80.0f, 78.0f), IM_COL32(0, 120, 215, 255));
            std::string win_title = builtin_apps.is_app_open() ? builtin_apps.active_title() : continuum_window_title;
            dl->AddText(ImVec2(154.0f, 52.0f), IM_COL32(255, 255, 255, 255), win_title.c_str());
            if (builtin_apps.is_app_open() && !continuum_start_open) {
                builtin_apps.render(140.0f, 78.0f, fw - 220.0f, desk_h - 122.0f, true);
            } else {
                dl->AddText(ImVec2(164.0f, 102.0f), IM_COL32(220, 230, 240, 255), "Continuum External Monitor Mode — BriansSoftwareWindowsMobile v0.4.0");
                dl->AddText(ImVec2(164.0f, 134.0f), IM_COL32(170, 185, 205, 255), "• Launch Phone, Messaging, or BriansWeb from [#] Start to run them in desktop mode");
                dl->AddText(ImVec2(164.0f, 162.0f), IM_COL32(170, 185, 205, 255), "• Click Undock Phone on the taskbar to return to the mobile portrait shell");
            }

            if (continuum_start_open) {
                dl->AddRectFilled(ImVec2(0.0f, desk_h - 460.0f), ImVec2(460.0f, desk_h), IM_COL32(18, 20, 24, 250));
                dl->AddRect(ImVec2(0.0f, desk_h - 460.0f), ImVec2(460.0f, desk_h), IM_COL32(0, 120, 215, 255));
                dl->AddText(ImVec2(18.0f, desk_h - 444.0f), IM_COL32(255, 255, 255, 255), "Continuum Apps & Live Tiles");
                const auto& apps = all_apps.apps();
                for (size_t i = 0; i < std::min((size_t)10, apps.size()); ++i) {
                    float ry = desk_h - 406.0f + i * 38.0f;
                    dl->AddRectFilled(ImVec2(18.0f, ry), ImVec2(48.0f, ry + 30.0f), IM_COL32(apps[i].r, apps[i].g, apps[i].b, 255));
                    dl->AddText(ImVec2(58.0f, ry + 5.0f), IM_COL32(240, 240, 245, 255), apps[i].name.c_str());
                    ImGui::SetCursorScreenPos(ImVec2(18.0f, ry));
                    ImGui::PushID((int)(2000 + i));
                    if (ImGui::InvisibleButton("##capp", ImVec2(420.0f, 32.0f))) {
                        builtin_apps.launch(apps[i].exec_command);
                        continuum_window_title = apps[i].name + " (" + apps[i].exec_command + ")";
                        continuum_start_open = false;
                    }
                    ImGui::PopID();
                }
            }

            dl->AddRectFilled(ImVec2(0.0f, desk_h), ImVec2(fw, fh), IM_COL32(10, 12, 16, 255));
            ImGui::SetCursorScreenPos(ImVec2(6.0f, desk_h + 5.0f));
            if (ImGui::Button("[#] Start", ImVec2(92.0f, 32.0f))) { continuum_start_open = !continuum_start_open; }
            dl->AddText(ImVec2(116.0f, desk_h + 11.0f), IM_COL32(200, 220, 245, 255), continuum_window_title.c_str());

            ImGui::SetCursorScreenPos(ImVec2(fw - 250.0f, desk_h + 5.0f));
            if (ImGui::Button("Undock Phone", ImVec2(126.0f, 32.0f))) { action_center.toggle_setting("continuum"); }
            std::string ctime = CurrentTimeString();
            dl->AddText(ImVec2(fw - 108.0f, desk_h + 11.0f), IM_COL32(255, 255, 255, 255), ctime.c_str());
        }

        ImGui::End();
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (headless) { std::printf("Headless smoke test passed (%d frames rendered).\n", frame_count); }
    return 0;
}
