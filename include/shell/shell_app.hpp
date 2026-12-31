// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "apps/builtin_apps.hpp"
#include "shell/action_center.hpp"
#include "shell/all_apps_drawer.hpp"
#include "shell/app_switcher.hpp"
#include "shell/live_tile_grid.hpp"
#include "shell/lock_screen.hpp"
#include "ui/keyboard.hpp"

#include <SDL.h>
#include <memory>
#include <string>

namespace bswm::shell {

struct ShellOptions {
    bool headless{false};
    bool kiosk{false};      // fills the screen; there is no desktop around it
    bool simulate{false};   // pretend phone radio
    float scale{0};         // 0 = work it out
    std::string screenshots;
};

// The whole phone interface, drawn into one SDL window.
class ShellApp {
public:
    ShellApp(SDL_Window* window, SDL_Renderer* renderer, const ShellOptions& options);
    ~ShellApp();
    ShellApp(const ShellApp&) = delete;
    ShellApp& operator=(const ShellApp&) = delete;

    // Called each frame: a Wayland window gets its real size only after it opens.
    void fit_window(int width, int height);
    void event(const SDL_Event& e);
    void frame(float dt, float width, float height); // between NewFrame and Render
    [[nodiscard]] bool running() const noexcept { return running_; }
    // False when nothing on screen is moving, so the loop can rest.
    [[nodiscard]] bool wants_smooth_frames() const;
    [[nodiscard]] float scale() const noexcept { return scale_; }

    // For the smoke test.
    void unlock_for_test() { lock_.unlock(); }
    apps::BuiltinApps& builtin() { return *apps_; }
    void open(const std::string& exec, const std::string& argument = "");
    AllAppsDrawer& drawer() { return drawer_; }
    ActionCenter& action_center() { return center_; }
    LockScreen& lock_screen() { return lock_; }
    void show_switcher(bool on) { switcher_open_ = on; }
    hal::SimulatedTelephonyHAL* simulated_radio() { return sim_.get(); }

private:
    void go_start();
    void go_back();
    void lock();
    void wake();
    void sync_state(float dt);
    void default_tiles();
    void toggle(const std::string& id);
    void pointer_down(float x, float y);
    void pointer_move(float x, float y);
    void pointer_up(float x, float y);

    void draw_start(float w, float h, float dt);
    void draw_tile(size_t i, const TileRect& rect, bool floating, bool interactive);
    void draw_drawer(float x, float w, float h, bool interactive);
    void draw_status_bar(float w);
    void draw_action_center(float w, float h);
    void draw_nav(float w, float h);
    void draw_switcher(float w, float h);
    void draw_lock(float w, float h);
    void draw_pin(float w, float h);
    void draw_continuum(float w, float h);

    SDL_Window* window_;
    SDL_Renderer* renderer_;
    ShellOptions options_;
    float scale_{1};
    bool running_{true};

    core::Settings settings_;
    std::shared_ptr<hal::SimulatedTelephonyHAL> sim_;
    hal::Device device_;
    ui::Audio audio_;
    ActionCenter center_;
    std::unique_ptr<core::Tasks> tasks_;
    std::unique_ptr<hal::RadioService> radio_;
    std::unique_ptr<apps::AppContext> context_;
    std::unique_ptr<apps::BuiltinApps> apps_;

    LiveTileGrid grid_{4};
    AllAppsDrawer drawer_;
    AppSwitcher switcher_;
    LockScreen lock_;
    ui::Keyboard keyboard_;

    std::string status_;
    float width_{450}, height_{820};
    bool continuum_{false}, continuum_menu_{false}, switcher_open_{false};

    // Pointer
    bool down_{false}, on_start_{false}, moved_{false}, held_{false}, vertical_{false};
    float down_x_{0}, down_y_{0}, x_{0}, y_{0}, down_time_{0};
    int press_tile_{-1};
    std::vector<TileRect> layout_;
    float glide_{0};
    bool touch_seen_{false}, keys_seen_{false};

    float idle_{0}, since_sync_{100};
    bool screen_on_{true}, asleep_press_{false};
    std::string pin_, pin_message_;
    std::vector<std::string> before_airplane_;
};

} // namespace bswm::shell
