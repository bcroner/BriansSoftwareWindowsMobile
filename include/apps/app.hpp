// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "core/settings.hpp"
#include "core/tasks.hpp"
#include "hal/device.hpp"
#include "hal/radio_service.hpp"
#include "shell/action_center.hpp"
#include "ui/audio.hpp"

#include <functional>
#include <memory>
#include <string>

struct SDL_Renderer;

namespace bswm::apps {

// What the shell lends to every app.
struct AppContext {
    core::Settings& settings;
    hal::RadioService& radio;
    hal::Device& device;
    core::Tasks& tasks;
    ui::Audio& audio;
    shell::ActionCenter& notifications;
    SDL_Renderer* renderer{nullptr};
    std::function<void(const std::string& exec, const std::string& argument)> open;
    std::function<void(const std::string&)> status;
    std::function<bool()> locked;
    std::function<void()> reset_start; // puts the default tiles back
};

class App {
public:
    explicit App(AppContext& context) : ctx(context) {}
    virtual ~App() = default;
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    [[nodiscard]] virtual const char* title() const = 0;
    virtual void render() = 0;                    // fills the current window
    virtual void update(float) {}                 // every frame, open or not
    virtual void open_with(const std::string&) {} // a file, number or address to show
    virtual bool back() { return false; }         // true when the app used the Back key
    virtual void hidden() {}                      // left the screen
    [[nodiscard]] virtual std::string tile_title() const { return ""; }
    [[nodiscard]] virtual std::string tile_text() const { return ""; }
    [[nodiscard]] virtual int badge() const { return 0; }
    // A full-screen interruption such as a ringing call. Shown over the lock screen.
    virtual bool wants_overlay() const { return false; }
    virtual void render_overlay() {}

protected:
    AppContext& ctx;
};

std::unique_ptr<App> make_dialer(AppContext&);
std::unique_ptr<App> make_messaging(AppContext&);
std::unique_ptr<App> make_browser(AppContext&);
std::unique_ptr<App> make_mail(AppContext&);
std::unique_ptr<App> make_clock(AppContext&);
std::unique_ptr<App> make_calculator(AppContext&);
std::unique_ptr<App> make_camera(AppContext&);
std::unique_ptr<App> make_files(AppContext&);
std::unique_ptr<App> make_music(AppContext&);
std::unique_ptr<App> make_maps(AppContext&);
std::unique_ptr<App> make_settings(AppContext&);
std::unique_ptr<App> make_store(AppContext&);
std::unique_ptr<App> make_terminal(AppContext&);
std::unique_ptr<App> make_word(AppContext&);
std::unique_ptr<App> make_sheets(AppContext&);
std::unique_ptr<App> make_slides(AppContext&);

} // namespace bswm::apps
