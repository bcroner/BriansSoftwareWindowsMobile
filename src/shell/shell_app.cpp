// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/shell_app.hpp"
#include "core/clock.hpp"
#include "core/process.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace bswm::shell {

namespace {

constexpr float kStatusBar = 32, kNav = 44, kHint = 26, kGutter = 10, kMargin = 16, kTop = 44;
constexpr float kLongPress = 0.45f;

ImGuiKey to_imgui(SDL_Keycode k) {
    if (k >= SDLK_a && k <= SDLK_z) return (ImGuiKey)(ImGuiKey_A + (k - SDLK_a));
    if (k >= SDLK_0 && k <= SDLK_9) return (ImGuiKey)(ImGuiKey_0 + (k - SDLK_0));
    switch (k) {
        case SDLK_TAB: return ImGuiKey_Tab;
        case SDLK_LEFT: return ImGuiKey_LeftArrow;
        case SDLK_RIGHT: return ImGuiKey_RightArrow;
        case SDLK_UP: return ImGuiKey_UpArrow;
        case SDLK_DOWN: return ImGuiKey_DownArrow;
        case SDLK_PAGEUP: return ImGuiKey_PageUp;
        case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
        case SDLK_HOME: return ImGuiKey_Home;
        case SDLK_END: return ImGuiKey_End;
        case SDLK_INSERT: return ImGuiKey_Insert;
        case SDLK_DELETE: return ImGuiKey_Delete;
        case SDLK_BACKSPACE: return ImGuiKey_Backspace;
        case SDLK_SPACE: return ImGuiKey_Space;
        case SDLK_RETURN: return ImGuiKey_Enter;
        case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
        default: return ImGuiKey_None;
    }
}

std::string date_text() {
    std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_r(&now, &t);
    char b[64];
    std::strftime(b, sizeof b, "%A, %B ", &t);
    return std::string(b) + std::to_string(t.tm_mday);
}

// A layer over the whole screen or part of it. Later layers sit on top and
// keep taps from reaching the ones below.
bool begin_layer(const char* id, ImVec2 pos, ImVec2 size, ImU32 color) {
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, color);
    bool open = ImGui::BeginChild(id, {std::max(1.0f, size.x), std::max(1.0f, size.y)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    return open;
}

void text_at(ImVec2 p, float size, ImU32 color, const std::string& s, float wrap = 0) { ImGui::GetWindowDrawList()->AddText(nullptr, size, p, color, s.c_str(), nullptr, wrap); }
ImVec2 measure(const std::string& s, float size) { return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, s.c_str()); }

bool is_emergency_number(const std::string& n) {
    static const char* known[] = {"112", "911", "999", "000", "110", "119", "118", "120", "122", "100", "101", "102", "108", "15", "17", "18", "190", "191", "192", "193", "10111", "111", "113", "117", "144"};
    return std::any_of(std::begin(known), std::end(known), [&](const char* k) { return n == k; });
}

} // namespace

ShellApp::ShellApp(SDL_Window* window, SDL_Renderer* renderer, const ShellOptions& options)
    : window_(window), renderer_(renderer), options_(options) {
    settings_.load(core::config_dir() / "settings.json");
    ui::set_accent(settings_.accent);
    int w = 450, h = 820;
    SDL_GetWindowSize(window_, &w, &h);
    fit_window(w, h);
    if (options.simulate) sim_ = std::make_shared<hal::SimulatedTelephonyHAL>();
    tasks_ = std::make_unique<core::Tasks>();
    radio_ = std::make_unique<hal::RadioService>(sim_);
    context_ = std::make_unique<apps::AppContext>(apps::AppContext{settings_, *radio_, device_, *tasks_, audio_, center_, renderer_,
        [this](const std::string& e, const std::string& a) { open(e, a); }, [this](const std::string& s) { status_ = s; },
        [this] { return lock_.is_locked(); }, [this] { default_tiles(); grid_.save_layout(); }});
    apps_ = std::make_unique<apps::BuiltinApps>(*context_);
    if (!grid_.load_layout()) { default_tiles(); grid_.save_layout(); }
    if (!options.headless) drawer_.scan_installed(AllAppsDrawer::default_folders());
    if (device_.has_brightness() && options.kiosk) device_.set_brightness(settings_.brightness);
    status_ = "Swipe left for All apps · Pull down for Action Center";
}

ShellApp::~ShellApp() {
    apps_->close();
    if (!screen_on_) device_.set_screen(true);
    device_.set_flashlight(false);
}

void ShellApp::default_tiles() {
    grid_.clear();
    auto add = [&](const char* id, const char* title, const char* glyph, const char* exec, TileSize size, int r, int g, int b) {
        LiveTile t;
        t.id = id; t.title = title; t.front_glyph = glyph; t.exec_command = exec; t.size = size;
        t.r = (uint8_t)r; t.g = (uint8_t)g; t.b = (uint8_t)b;
        grid_.add_tile(std::move(t));
    };
    add("phone", "Phone", "CALL", "bswm-dialer", TileSize::Medium, 16, 124, 16);
    add("msg", "Messaging", "SMS", "bswm-sms", TileSize::Medium, 0, 120, 215);
    add("mail", "BriansMail", "MAIL", "bswm-mail", TileSize::Wide, 0, 90, 158);
    add("browser", "BriansWeb", "WEB", "bswm-browser", TileSize::Medium, 0, 130, 114);
    add("calc", "Calculator", "CALC", "bswm-calc", TileSize::Small, 0, 120, 215);
    add("camera", "Camera", "CAM", "bswm-camera", TileSize::Small, 80, 80, 80);
    add("music", "Music", "AUD", "bswm-music", TileSize::Small, 232, 17, 35);
    add("files", "File Explorer", "DIR", "bswm-files", TileSize::Small, 180, 130, 20);
    add("alarms", "Alarms & Clock", "CLK", "bswm-clock", TileSize::Medium, 116, 77, 169);
    add("store", "App Store", "APPS", "bswm-store", TileSize::Medium, 180, 0, 158);
    add("settings", "Settings", "SYS", "bswm-settings", TileSize::Wide, 80, 80, 80);
}

// ---- Moving between screens ------------------------------------------------

void ShellApp::open(const std::string& exec, const std::string& argument) {
    if (lock_.is_locked() && !apps_->overlay_wanted()) return;
    grid_.set_edit_mode(false);
    center_.close();
    drawer_.close();
    switcher_open_ = continuum_menu_ = false;
    if (apps_->launch(exec, argument)) {
        switcher_.register_app({exec, apps_->active_title(), -1, AppLifecycleState::Foreground});
        status_ = apps_->active_title();
        return;
    }
    std::string name = exec;
    for (const auto& a : drawer_.apps()) if (a.exec_command == exec) name = a.name;
    int pid = core::start_process(core::split_exec(exec));
    if (pid > 0) { apps_->close(); switcher_.register_app({exec, name, pid, AppLifecycleState::Foreground}); }
    status_ = pid > 0 ? "Opened " + name : "Could not open " + name;
}

void ShellApp::go_start() {
    apps_->close();
    switcher_.suspend_all();
    drawer_.close();
    center_.close();
    switcher_open_ = continuum_menu_ = false;
    grid_.set_edit_mode(false);
    status_ = "Start";
}

void ShellApp::go_back() {
    if (center_.is_open()) center_.close();
    else if (switcher_open_) switcher_open_ = false;
    else if (continuum_menu_) continuum_menu_ = false;
    else if (drawer_.is_letter_overlay_open()) drawer_.close_letter_overlay();
    else if (drawer_.is_open()) drawer_.close();
    else if (apps_->is_app_open()) { if (!apps_->back()) go_start(); }
    else if (grid_.is_edit_mode()) { grid_.set_edit_mode(false); grid_.save_layout(); }
}

void ShellApp::lock() {
    if (lock_.is_locked()) return;
    grid_.set_edit_mode(false);
    center_.close();
    switcher_open_ = continuum_menu_ = false;
    pin_.clear();
    pin_message_.clear();
    ImGui::ClearActiveID();
    lock_.lock();
}

void ShellApp::wake() {
    idle_ = 0;
    if (!screen_on_) { device_.set_screen(true); screen_on_ = true; }
}

void ShellApp::toggle(const std::string& id) {
    auto reply = [this](const hal::Result& r) { if (!r.ok) status_ = r.error; since_sync_ = 100; };
    bool on = !center_.is_enabled(id);
    center_.flip(id);
    if (id == "wifi") radio_->set_wifi(on, reply);
    else if (id == "cell") radio_->set_cellular(on, reply);
    else if (id == "bt") radio_->set_bluetooth(on, reply);
    else if (id == "airplane") {
        if (on) before_airplane_.clear();
        for (const char* r : {"wifi", "cell", "bt"}) {
            bool was = std::find(before_airplane_.begin(), before_airplane_.end(), r) != before_airplane_.end();
            if (on && center_.is_enabled(r)) { before_airplane_.emplace_back(r); toggle(r); }
            else if (!on && was && !center_.is_enabled(r)) toggle(r);
        }
    } else if (id == "flashlight") { if (!device_.set_flashlight(on)) { center_.set_toggle(id, false); status_ = "The flashlight did not respond"; } }
    else if (id == "battery") { settings_.battery_saver = on; settings_.save(); }
    else if (id == "quiet") { settings_.quiet_hours = on; settings_.save(); }
}

void ShellApp::sync_state(float dt) {
    if ((since_sync_ += dt) < 1) return;
    since_sync_ = 0;
    const auto& s = radio_->status();
    center_.set_toggle("wifi", s.wifi_enabled, s.wifi_available);
    center_.set_toggle("cell", s.wwan_enabled, s.modem_present);
    center_.set_toggle("bt", s.bluetooth_enabled, s.bluetooth_available);
    center_.set_toggle("airplane", center_.is_enabled("airplane"), s.wifi_available || s.modem_present || s.bluetooth_available);
    center_.set_toggle("flashlight", center_.is_enabled("flashlight"), device_.has_flashlight());
    center_.set_toggle("battery", settings_.battery_saver);
    center_.set_toggle("quiet", settings_.quiet_hours);
    for (const auto& a : drawer_.apps()) if (auto* app = apps_->find(a.exec_command)) grid_.set_live_text(a.id, app->tile_title(), app->tile_text());
    size_t before = switcher_.apps().size();
    switcher_.reap();
    // A new program may have been installed, or one just removed.
    static int ticks = 0;
    if (!options_.headless && (++ticks % 60 == 0 || before != switcher_.apps().size())) drawer_.scan_installed(AllAppsDrawer::default_folders());
    lock_.require_pin(settings_.has_pin());
}

bool ShellApp::wants_smooth_frames() const {
    return !screen_on_ ? false : idle_ < 1.5f || down_ || grid_.is_animating() || center_.is_animating() || drawer_.is_animating() || lock_.is_animating() || std::abs(glide_) > 1;
}

void ShellApp::fit_window(int w, int h) {
    // Phone panels are dense: lay out for a 450-unit-wide screen and enlarge.
    scale_ = options_.scale > 0 ? options_.scale : options_.kiosk ? std::max(1.0f, (float)std::min(w, h) / 450.0f) : 1.0f;
}

// ---- Input -----------------------------------------------------------------

void ShellApp::event(const SDL_Event& e) {
    ImGuiIO& io = ImGui::GetIO();
    switch (e.type) {
        case SDL_QUIT: running_ = false; break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) io.AddFocusEvent(false);
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) io.AddFocusEvent(true);
            if (e.window.event == SDL_WINDOWEVENT_LEAVE && !down_) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            break;
        case SDL_MOUSEMOTION: {
            float x = (float)e.motion.x / scale_, y = (float)e.motion.y / scale_;
            if (asleep_press_) break;
            if (e.motion.state || e.motion.which != SDL_TOUCH_MOUSEID) io.AddMousePosEvent(x, y);
            if (e.motion.state) wake();
            pointer_move(x, y);
            break;
        }
        case SDL_MOUSEBUTTONDOWN: {
            float x = (float)e.button.x / scale_, y = (float)e.button.y / scale_;
            if (e.button.which == SDL_TOUCH_MOUSEID) touch_seen_ = true;
            // The tap that lights the screen does nothing else.
            if (!screen_on_) { wake(); asleep_press_ = true; break; }
            wake();
            if (e.button.button == SDL_BUTTON_X1) { if (!lock_.is_locked()) go_back(); break; }
            if (e.button.button != SDL_BUTTON_LEFT) break;
            if (keyboard_.press(x, y, width_, height_)) break;
            io.AddMouseSourceEvent(e.button.which == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
            io.AddMousePosEvent(x, y);
            io.AddMouseButtonEvent(0, true);
            pointer_down(x, y);
            break;
        }
        case SDL_MOUSEBUTTONUP: {
            if (asleep_press_) { asleep_press_ = false; break; }
            if (e.button.button != SDL_BUTTON_LEFT) break;
            if (keyboard_.release()) break;
            float x = (float)e.button.x / scale_, y = (float)e.button.y / scale_;
            io.AddMousePosEvent(x, y);
            io.AddMouseButtonEvent(0, false);
            if (e.button.which == SDL_TOUCH_MOUSEID) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            pointer_up(x, y);
            break;
        }
        case SDL_MOUSEWHEEL:
            wake();
            io.AddMouseWheelEvent(-e.wheel.preciseX, e.wheel.preciseY);
            if (!lock_.is_locked() && !continuum_ && !apps_->is_app_open() && !drawer_.is_open() && !center_.is_open() && !switcher_open_) grid_.on_touch_scroll(-e.wheel.preciseY * 40);
            break;
        case SDL_TEXTINPUT: wake(); keys_seen_ = true; io.AddInputCharactersUTF8(e.text.text); break;
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            bool press = e.type == SDL_KEYDOWN;
            auto k = e.key.keysym.sym;
            auto mod = e.key.keysym.mod;
            if (k == SDLK_POWER || k == SDLK_SLEEP) {
                if (press && !e.key.repeat) { if (screen_on_ && !lock_.is_locked()) lock(); else if (screen_on_) { idle_ = 1000; } else wake(); }
                break;
            }
            if (press) wake();
            io.AddKeyEvent(ImGuiMod_Ctrl, mod & KMOD_CTRL);
            io.AddKeyEvent(ImGuiMod_Shift, mod & KMOD_SHIFT);
            io.AddKeyEvent(ImGuiMod_Alt, mod & KMOD_ALT);
            io.AddKeyEvent(ImGuiMod_Super, mod & KMOD_GUI);
            if (ImGuiKey ik = to_imgui(k); ik != ImGuiKey_None) { io.AddKeyEvent(ik, press); keys_seen_ = true; }
            if (!press || e.key.repeat || (mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI))) break;
            if (k == SDLK_F9 && sim_) { sim_->ring("+15550123"); break; }
            if (lock_.is_locked()) {
                if (lock_.is_asking_pin() && k == SDLK_ESCAPE) lock_.cancel_pin();
                else if (!lock_.is_asking_pin() && (k == SDLK_RETURN || k == SDLK_SPACE)) { lock_.begin_swipe_up(height_); lock_.update_swipe_up(0, height_); lock_.end_swipe_up(); }
                break;
            }
            if (k == SDLK_AC_BACK) go_back();
            else if (k == SDLK_ESCAPE) { if (io.WantTextInput) ImGui::ClearActiveID(); else go_back(); }
            else if (k == SDLK_AC_HOME) go_start();
            // Letters are shortcuts only while nothing is being typed.
            else if (!io.WantTextInput && k == SDLK_l) lock();
            else if (!io.WantTextInput && k == SDLK_e && !apps_->is_app_open()) { bool on = !grid_.is_edit_mode(); grid_.set_edit_mode(on); if (!on) grid_.save_layout(); }
            break;
        }
        default: break;
    }
}

void ShellApp::pointer_down(float x, float y) {
    down_ = true;
    moved_ = held_ = on_start_ = false;
    down_x_ = x_ = x;
    down_y_ = y_ = y;
    down_time_ = 0;
    press_tile_ = -1;
    glide_ = 0;
    if (apps_->overlay_wanted() || continuum_) return;
    if (lock_.is_locked()) { lock_.begin_swipe_up(y); return; }
    bool edge = center_.is_open() && y >= height_ * center_.pull_progress() - 44;
    if (y <= kStatusBar + 4 ? !center_.is_open() : edge) { center_.begin_drag(y); return; }
    on_start_ = !center_.is_open() && !drawer_.is_open() && !switcher_open_ && !apps_->is_app_open() && y < height_ - kNav - kHint;
    if (on_start_) for (size_t i = 0; i < layout_.size(); ++i) { const auto& r = layout_[i]; if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) press_tile_ = (int)i; }
}

void ShellApp::pointer_move(float x, float y) {
    float dy = y - y_;
    x_ = x;
    y_ = y;
    if (!down_) return;
    if (lock_.is_locked()) { lock_.update_swipe_up(y, height_); return; }
    if (center_.is_dragging()) { center_.update_drag(y, height_); return; }
    if (!moved_ && std::hypot(x - down_x_, y - down_y_) > 10) {
        moved_ = true;
        vertical_ = std::abs(y - down_y_) > std::abs(x - down_x_);
        if (on_start_ && grid_.is_edit_mode() && press_tile_ >= 0 && !grid_.is_dragging()) grid_.begin_drag((size_t)press_tile_, x, y);
    }
    if (grid_.is_dragging()) grid_.update_drag(x, y, layout_);
    else if (on_start_ && moved_ && vertical_) { grid_.on_touch_scroll(-dy); glide_ = glide_ * 0.6f - dy * 60 * 0.4f; }
}

void ShellApp::pointer_up(float x, float y) {
    bool was = down_;
    down_ = false;
    if (lock_.is_locked()) { lock_.end_swipe_up(); return; }
    if (center_.is_dragging()) { center_.end_drag(); return; }
    if (!was) return;
    if (grid_.is_dragging()) { grid_.end_drag(); return; }
    float dx = x - down_x_, dy = std::abs(y - down_y_);
    if (on_start_ && dx < -70 && dy < 60) { drawer_.open(); return; }
    if (drawer_.is_open() && dx > 70 && dy < 60) { drawer_.close(); return; }
    if (!on_start_ || moved_ || held_) return;
    if (press_tile_ < 0 || press_tile_ >= (int)grid_.tiles().size()) return;
    size_t i = (size_t)press_tile_;
    if (!grid_.is_edit_mode()) { std::string exec = grid_.tiles()[i].exec_command; open(exec); return; }
    const auto& r = layout_[i];
    bool right = x > r.x + r.w - 40;
    if (grid_.selected_index() == press_tile_ && right && y < r.y + 40) { grid_.remove_tile(i); status_ = "Tile removed. It is still in All apps"; }
    else if (grid_.selected_index() == press_tile_ && right && y > r.y + r.h - 40) grid_.cycle_tile_size(i);
    else grid_.set_selected_index(press_tile_);
}

// ---- Drawing ---------------------------------------------------------------

void ShellApp::frame(float dt, float w, float h) {
    width_ = w;
    height_ = h;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle().FontScaleMain = settings_.text_scale;
    tasks_->drain();
    radio_->drain();
    apps_->update(dt);
    sync_state(dt);
    grid_.update(dt);
    center_.update(dt);
    lock_.update(dt);
    drawer_.update(dt);
    if (center_.take_new()) wake();

    bool ringing = apps_->overlay_wanted();
    if (ringing || !radio_->calls().empty()) wake();
    else idle_ += dt;
    if (settings_.lock_after_seconds > 0 && idle_ > (float)settings_.lock_after_seconds && !options_.headless) lock();
    if (options_.kiosk && lock_.is_locked() && idle_ > 15 && screen_on_ && !options_.headless) { screen_on_ = false; device_.set_screen(false); }

    if (down_) down_time_ += dt;
    if (down_ && on_start_ && !moved_ && !held_ && press_tile_ >= 0 && down_time_ > kLongPress) {
        held_ = true;
        grid_.begin_drag((size_t)press_tile_, x_, y_);
        status_ = "Drag to move · X removes · S/M/W resizes";
    }
    if (!down_ && std::abs(glide_) > 5) { grid_.on_touch_scroll(glide_ * dt); glide_ *= std::exp(-4 * dt); } else if (!down_) glide_ = 0;

    bool dock = center_.is_continuum_enabled();
    if (dock != continuum_) {
        continuum_ = dock;
        continuum_menu_ = false;
        center_.close();
        drawer_.close();
        if (!options_.kiosk && !options_.headless) { SDL_SetWindowSize(window_, dock ? 1220 : 450, dock ? 740 : 820); SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED); }
    }

    // The keyboard follows the text box that has focus.
    bool allowed = settings_.keyboard == core::KeyboardMode::Always || (settings_.keyboard == core::KeyboardMode::Auto && (options_.kiosk || touch_seen_) && !keys_seen_);
    if (keyboard_.take_hide()) ImGui::ClearActiveID();
    bool want = allowed && ImGui::GetCurrentContext()->WantTextInputNextFrame != 0 && io.WantTextInput && !lock_.is_locked() && !ringing;
    if (want && !keyboard_.visible()) ui::reveal_focus();
    keyboard_.show(want);

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 255));
    ImGui::Begin("BSWMShell", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleColor();

    if (ringing) apps_->render_overlay(w, h);
    else if (lock_.is_locked()) draw_lock(w, h);
    else if (continuum_) draw_continuum(w, h);
    else {
        if (apps_->is_app_open()) {
            float bottom = keyboard_.visible() ? keyboard_.height(w, h) : kNav + kHint;
            apps_->render(0, kStatusBar, w, h - kStatusBar - bottom, false);
        } else draw_start(w, h, dt);
        draw_status_bar(w);
        if (!keyboard_.visible()) draw_nav(w, h);
        if (switcher_open_) draw_switcher(w, h);
        draw_action_center(w, h);
    }
    ImGui::End();
    keyboard_.render(w, h);
}

void ShellApp::draw_start(float w, float h, float) {
    const float slide = -w * drawer_.slide_progress();
    layout_ = grid_.compute_layout(kMargin + slide, kTop - grid_.scroll_offset(), w - 2 * kMargin, kGutter);
    float bottom = kTop;
    for (const auto& r : layout_) bottom = std::max(bottom, r.y + r.h);
    grid_.set_scroll_limit(bottom + grid_.scroll_offset() + 58 - (h - kNav - kHint));

    bool live = !lock_.is_locked() && !center_.is_open() && !drawer_.is_open() && !switcher_open_;
    for (size_t i = 0; i < grid_.tiles().size(); ++i) {
        grid_.set_pressed(i, live && down_ && !moved_ && press_tile_ == (int)i);
        if ((int)i != grid_.dragging_index()) draw_tile(i, layout_[i], false, live);
    }
    if (live) {
        if (grid_.is_edit_mode()) {
            ImGui::SetCursorScreenPos({kMargin, bottom + 10});
            if (ImGui::Button("Done", {90, 40})) { grid_.set_edit_mode(false); grid_.save_layout(); status_ = "Start screen saved"; }
        }
        ImGui::SetCursorScreenPos({w - 142, bottom + 10});
        if (ImGui::Button("All apps  >", {126, 40}) && !moved_) { grid_.set_edit_mode(false); drawer_.open(); }
    }
    if (grid_.is_dragging()) draw_tile((size_t)grid_.dragging_index(), layout_[(size_t)grid_.dragging_index()], true, false);
    if (drawer_.is_open()) draw_drawer(w + slide, w, h, !center_.is_open() && !lock_.is_locked());
}

void ShellApp::draw_tile(size_t i, const TileRect& rect, bool floating, bool interactive) {
    if (!floating && (rect.y > height_ || rect.y + rect.h < 0)) return;
    const auto& tile = grid_.tiles()[i];
    auto* d = ImGui::GetWindowDrawList();
    const float angle = tile.flip_progress * (float)M_PI, c = std::abs(std::cos(angle));
    const bool selected = grid_.is_edit_mode() && grid_.selected_index() == (int)i;
    float scale = floating ? 1.06f : tile.press_scale;
    if (!floating && grid_.is_edit_mode() && !selected) scale = 0.94f + 0.012f * std::sin(grid_.edit_anim_phase() + (float)i * 1.3f);
    const float fold = std::max(0.04f, c), tw = rect.w * (1 - 0.04f * std::sin(angle)) * scale, th = rect.h * fold * scale;
    const float cx = floating ? grid_.drag_x() : rect.x + rect.w / 2, cy = floating ? grid_.drag_y() : rect.y + rect.h / 2;
    const ImVec2 a(cx - tw / 2, cy - th / 2), b(cx + tw / 2, cy + th / 2);
    const float shade = 0.65f + 0.35f * c;
    d->AddRectFilled(a, b, IM_COL32((int)(tile.r * shade), (int)(tile.g * shade), (int)(tile.b * shade), floating ? 235 : 255));
    d->AddRect(a, b, selected ? IM_COL32(255, 255, 255, 240) : IM_COL32(255, 255, 255, 38), 0, floating ? 2.5f : 1.0f);
    if (fold * scale < 0.35f) return;

    const bool small = tile.size == TileSize::Small;
    d->PushClipRect(a, b, true);
    if (small || tile.flip_progress <= 0.5f) {
        float gs = small ? 17.0f : 24.0f;
        ImVec2 s = measure(tile.front_glyph, gs);
        d->AddText(nullptr, gs, {cx - s.x / 2, cy - s.y * (small ? 0.5f : 0.65f)}, IM_COL32(255, 255, 255, 245), tile.front_glyph.c_str());
        if (!small) d->AddText(nullptr, 17, {a.x + 12, b.y - 28}, IM_COL32_WHITE, ui::fit(tile.title, tw - 24, 17).c_str());
        if (auto* app = apps_->find(tile.exec_command); app && app->badge() > 0) {
            std::string n = app->badge() > 99 ? "99+" : std::to_string(app->badge());
            ImVec2 m = measure(n, 15);
            d->AddRectFilled({b.x - m.x - 20, a.y + 8}, {b.x - 8, a.y + 30}, IM_COL32(0, 0, 0, 110));
            d->AddText(nullptr, 15, {b.x - m.x - 14, a.y + 11}, IM_COL32_WHITE, n.c_str());
        }
    } else {
        d->AddText(nullptr, 17, {a.x + 12, a.y + 12}, IM_COL32_WHITE, ui::fit(tile.live_badge_title, tw - 24, 17).c_str());
        d->AddText(nullptr, 15, {a.x + 12, a.y + 38}, IM_COL32(235, 242, 255, 230), tile.live_badge_text.c_str(), nullptr, tw - 24);
    }
    d->PopClipRect();

    if (interactive && selected && !grid_.is_dragging()) {
        auto badge = [&](ImVec2 p, const char* t, ImU32 color) {
            d->AddRectFilled(p, {p.x + 32, p.y + 32}, color);
            d->AddRect(p, {p.x + 32, p.y + 32}, IM_COL32(255, 255, 255, 225));
            ImVec2 s = measure(t, 16);
            d->AddText(nullptr, 16, {p.x + 16 - s.x / 2, p.y + 16 - s.y / 2}, IM_COL32_WHITE, t);
        };
        badge({b.x - 36, a.y + 4}, "X", IM_COL32(20, 20, 24, 245));
        badge({b.x - 36, b.y - 36}, small ? "S" : tile.size == TileSize::Medium ? "M" : "W", ui::accent(250));
    }
}

void ShellApp::draw_drawer(float x, float w, float h, bool interactive) {
    if (begin_layer("##drawer", {x, kStatusBar}, {w, h - kStatusBar - kNav - kHint}, IM_COL32(0, 0, 0, 255))) {
        ImGui::BeginDisabled(!interactive);
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
        text_at({x + 18, kStatusBar + 12}, 26, IM_COL32_WHITE, "All apps");
        ImGui::SetCursorScreenPos({x + w - 116, kStatusBar + 8});
        if (ImGui::Button("<  Start", {100, 36})) drawer_.close();
        ImGui::SetCursorScreenPos({x + 16, kStatusBar + 54});
        if (drawer_.is_letter_overlay_open()) {
            const float cell = std::min(64.0f, (w - 32 - 4 * 10) / 5);
            for (int i = 0; i < 27; ++i) {
                char l[2] = {"#ABCDEFGHIJKLMNOPQRSTUVWXYZ"[i], 0};
                if (i % 5) ImGui::SameLine(0, 10); else ImGui::SetCursorScreenPos({x + 16, ImGui::GetCursorScreenPos().y});
                bool has = drawer_.has_letter(l[0]);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
                if (ui::primary_button(l, {cell, cell}, has ? 0 : IM_COL32(38, 40, 46, 255)) && has) drawer_.jump_to_letter(l[0]);
                ImGui::PopStyleVar();
            }
        } else {
            std::string launch;
            const InstalledApp* pin = nullptr;
            char jump = drawer_.take_jump(), prev = 0;
            ImGui::BeginChild("##list", {w - 24, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            const auto& list = drawer_.apps();
            for (size_t i = 0; i < list.size(); ++i) {
                char head = AllAppsDrawer::header_of(list[i]);
                if (head != prev) {
                    prev = head;
                    if (head == jump) ImGui::SetScrollHereY(0);
                    char l[2] = {head, 0};
                    ImGui::PushID(head);
                    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_Border, ui::accent());
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
                    if (ImGui::Button(l, {36, 36})) drawer_.toggle_letter_overlay();
                    ImGui::PopStyleVar(2);
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
                ImGui::PushID((int)i);
                bool pinned = grid_.has_tile(list[i].id);
                if (ui::row("app", list[i].name, "", list[i].glyph.c_str(), IM_COL32(list[i].r, list[i].g, list[i].b, 255), pinned ? 0 : 66)) launch = list[i].exec_command;
                if (!pinned) { ImGui::SameLine(0, 6); if (ImGui::Button("Pin", {60, 56})) pin = &list[i]; }
                ImGui::PopID();
            }
            ui::end_scroll();
            if (pin) {
                LiveTile t;
                t.id = pin->id; t.title = pin->name; t.front_glyph = pin->glyph; t.exec_command = pin->exec_command;
                t.r = pin->r; t.g = pin->g; t.b = pin->b;
                grid_.add_tile(std::move(t));
                grid_.save_layout();
                status_ = "Pinned " + pin->name + " to Start";
            }
            if (!launch.empty()) open(launch);
        }
        ImGui::PopStyleVar();
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

void ShellApp::draw_status_bar(float w) {
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled({0, 0}, {w, kStatusBar}, IM_COL32(0, 0, 0, 255));
    const auto& s = radio_->status();
    float x = 16;
    if (s.modem_present) {
        for (int i = 0; i < 4; ++i) d->AddRectFilled({x + (float)i * 5, 21 - (float)i * 3.5f}, {x + (float)i * 5 + 3, 24}, i < s.bars ? IM_COL32_WHITE : IM_COL32(90, 94, 102, 255));
        x += 28;
    }
    std::string left = !s.modem_present ? "" : s.carrier_name + (s.registered && s.tech != hal::RadioTech::None ? std::string(" ") + hal::tech_name(s.tech) : "");
    if (center_.is_enabled("airplane")) left = "Airplane mode";
    if (s.wifi_connected) left += (left.empty() ? "" : "  ·  ") + s.wifi_ssid;
    if (left.empty()) left = "No connection";
    std::string right = core::format_clock(std::time(nullptr), settings_.hours24);
    static std::optional<hal::Battery> battery;
    static float age = 100;
    if ((age += ImGui::GetIO().DeltaTime) > 10) { battery = device_.battery(); age = 0; }
    if (battery) right = std::to_string(battery->percent) + "%" + (battery->charging ? "+" : "") + "   " + right;
    float rw = measure(right, 16).x;
    d->AddText(nullptr, 16, {x, 7}, IM_COL32(225, 228, 233, 255), ui::fit(left, w - x - rw - 34, 16).c_str());
    d->AddText(nullptr, 16, {w - rw - 16, 7}, IM_COL32_WHITE, right.c_str());
}

void ShellApp::draw_action_center(float w, float h) {
    const float shade = h * center_.pull_progress();
    if (shade < 2) return;
    // Contents are laid out for the full height and revealed as the shade comes down.
    if (begin_layer("##center", {0, 0}, {w, shade}, IM_COL32(18, 18, 22, 255))) {
        ImGui::BeginDisabled(center_.is_dragging());
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
        text_at({16, 14}, 18, IM_COL32_WHITE, "Action center");
        ImGui::SetCursorScreenPos({w - 92, 8});
        if (ImGui::Button("Close", {76, 34})) center_.close();
        const float gap = 8, bw = (w - 32 - 3 * gap) / 4, bh = 60;
        std::string hit;
        auto* d = ImGui::GetWindowDrawList();
        const auto& toggles = center_.toggles();
        for (size_t i = 0; i < toggles.size(); ++i) {
            const auto& t = toggles[i];
            ImVec2 p = {16 + (float)(i % 4) * (bw + gap), 54 + (float)(i / 4) * (bh + gap)};
            d->AddRectFilled(p, {p.x + bw, p.y + bh}, t.enabled ? ui::accent() : t.available ? IM_COL32(45, 45, 50, 255) : IM_COL32(28, 28, 32, 255));
            ImU32 ink = t.available ? IM_COL32(245, 245, 248, 255) : IM_COL32(110, 112, 120, 255);
            d->AddText(nullptr, 15, {p.x + 8, p.y + 9}, ink, t.glyph.c_str());
            d->AddText(nullptr, 13, {p.x + 8, p.y + 36}, ink, ui::fit(t.label, bw - 12, 13).c_str());
            ImGui::SetCursorScreenPos(p);
            ImGui::PushID((int)i);
            if (ImGui::InvisibleButton("##t", {bw, bh})) { if (t.available) hit = t.id; else status_ = t.label + " is not available on this device"; }
            ImGui::PopID();
        }
        if (!hit.empty()) toggle(hit);
        float y = 54 + 2 * (bh + gap) + 10;
        text_at({16, y + 8}, 15, IM_COL32(160, 160, 170, 255), center_.notifications().empty() ? "No new notifications" : "Notifications");
        if (!center_.notifications().empty()) { ImGui::SetCursorScreenPos({w - 112, y}); if (ImGui::Button("Clear all", {96, 32})) center_.clear_notifications(); }
        ImGui::SetCursorScreenPos({16, y + 40});
        ImGui::BeginChild("##notes", {w - 32, std::max(1.0f, h - y - 70)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        const auto notes = center_.notifications();
        for (size_t i = 0; i < notes.size(); ++i) {
            const auto& n = notes[i];
            ImGui::PushID((int)i);
            if (ui::row("n", n.app_name + ": " + n.title, n.timestamp + "  " + n.body, nullptr, 0, 44)) { center_.dismiss(i); if (!n.exec_command.empty()) open(n.exec_command); }
            ImGui::SameLine(0, 4);
            if (ImGui::Button("X", {40, 56})) center_.dismiss(i);
            ImGui::PopID();
        }
        ui::end_scroll();
        d->AddLine({0, shade - 2}, {w, shade - 2}, ui::accent(), 3);
        ImGui::PopStyleVar();
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

void ShellApp::draw_nav(float w, float h) {
    auto* d = ImGui::GetWindowDrawList();
    const float y = h - kNav;
    d->AddRectFilled({0, y - kHint}, {w, y}, IM_COL32(18, 18, 18, 255));
    d->AddText(nullptr, 14, {14, y - 21}, IM_COL32(160, 210, 255, 255), ui::fit(status_, w - 28, 14).c_str());
    d->AddRectFilled({0, y}, {w, h}, IM_COL32(10, 10, 10, 255));
    const ImU32 ink = IM_COL32(235, 238, 242, 255);
    float third = w / 3;
    ImVec2 b = {third / 2, y + kNav / 2}, s = {third * 1.5f, b.y}, q = {third * 2.5f, b.y};
    d->AddLine({b.x + 9, b.y}, {b.x - 9, b.y}, ink, 2);
    d->AddLine({b.x - 9, b.y}, {b.x - 2, b.y - 7}, ink, 2);
    d->AddLine({b.x - 9, b.y}, {b.x - 2, b.y + 7}, ink, 2);
    for (int i = 0; i < 4; ++i) { ImVec2 p = {s.x + (i % 2 ? 1.0f : -9.0f), s.y + (i / 2 ? 1.0f : -9.0f)}; d->AddRectFilled(p, {p.x + 8, p.y + 8}, ink); }
    d->AddCircle({q.x - 2, q.y - 2}, 7, ink, 0, 2);
    d->AddLine({q.x + 3, q.y + 3}, {q.x + 9, q.y + 9}, ink, 2.5f);

    static bool long_back = false;
    ImGui::SetCursorScreenPos({0, y});
    bool back = ImGui::InvisibleButton("##back", {third, kNav});
    if (ImGui::IsItemActivated()) long_back = false;
    if (ImGui::IsItemActive() && !long_back && ImGui::GetIO().MouseDownDuration[0] > kLongPress) { long_back = true; switcher_open_ = !switcher_open_; }
    if (back && !long_back) go_back();
    ImGui::SetCursorScreenPos({third, y});
    if (ImGui::InvisibleButton("##start", {third, kNav})) go_start();
    ImGui::SetCursorScreenPos({2 * third, y});
    if (ImGui::InvisibleButton("##search", {third, kNav})) open("bswm-browser");
}

void ShellApp::draw_switcher(float w, float h) {
    if (begin_layer("##switcher", {0, kStatusBar}, {w, h - kStatusBar - kNav - kHint}, IM_COL32(10, 11, 15, 250))) {
        text_at({16, kStatusBar + 12}, 26, IM_COL32_WHITE, "Recent apps");
        ImGui::SetCursorScreenPos({16, kStatusBar + 56});
        ImGui::BeginChild("##recent", {w - 32, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        const auto list = switcher_.apps();
        if (list.empty()) ui::quiet("Nothing is open.");
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& a = list[i];
            ImGui::PushID((int)i);
            if (ui::row("r", a.display_name, a.pid > 0 ? "Running in its own window" : a.app_id == apps_->active_exec() ? "On screen" : "In the background", nullptr, 0, 76) && a.pid < 0) open(a.app_id);
            ImGui::SameLine(0, 4);
            if (ImGui::Button("Close", {72, 56})) { if (a.app_id == apps_->active_exec()) apps_->close(); switcher_.close_app(a.app_id); }
            ImGui::PopID();
        }
        ui::end_scroll();
    }
    ImGui::EndChild();
}

void ShellApp::draw_lock(float w, float h) {
    if (lock_.is_asking_pin()) { draw_pin(w, h); return; }
    const float up = -h * lock_.unlock_progress();
    // Without a PIN there is nothing to protect, so the Start screen shows through as the lock lifts.
    if (up < 0 && !settings_.has_pin() && !apps_->is_app_open() && !continuum_) draw_start(w, h, 0);
    if (begin_layer("##lock", {0, up}, {w, h}, IM_COL32(0, 0, 0, 255))) {
        ImGui::GetWindowDrawList()->AddRectFilled({0, up}, {w, up + 4}, ui::accent());
        float y = h * 0.42f + up;
        text_at({28, y}, 72, IM_COL32_WHITE, core::format_clock(std::time(nullptr), settings_.hours24));
        text_at({30, y + 82}, 22, IM_COL32(210, 210, 215, 255), date_text());
        std::string counts;
        auto count = [&](const char* exec, const char* one, const char* many) { auto* a = apps_->find(exec); int n = a ? a->badge() : 0; if (n) counts += (counts.empty() ? "" : "\n") + std::to_string(n) + " " + (n == 1 ? one : many); };
        count("bswm-dialer", "missed call", "missed calls");
        count("bswm-sms", "new message", "new messages");
        count("bswm-mail", "unread email", "unread emails");
        text_at({30, y + 126}, 17, IM_COL32(120, 190, 255, 255), counts);
        text_at({30, h - 48 + up}, 16, IM_COL32(165, 168, 178, 255), "Swipe up to unlock");
    }
    ImGui::EndChild();
}

void ShellApp::draw_pin(float w, float h) {
    if (begin_layer("##pin", {0, 0}, {w, h}, IM_COL32(6, 8, 12, 255))) {
        const long long now = (long long)std::time(nullptr);
        const long long wait = std::min(settings_.pin_blocked_until - now, 3600LL); // a clock set far back must not lock the owner out
        const float pad = std::min(w - 48, 420.0f), x = (w - pad) / 2, gap = 10, bw = (pad - 2 * gap) / 3, bh = std::min(70.0f, (h - 330) / 4);
        text_at({x, h * 0.08f}, 26, IM_COL32_WHITE, "Enter your PIN");
        std::string dots;
        for (size_t i = 0; i < pin_.size(); ++i) dots += "• ";
        text_at({x, h * 0.08f + 42}, 34, IM_COL32_WHITE, dots);
        text_at({x, h * 0.08f + 88}, 16, IM_COL32(255, 160, 150, 255), wait > 0 ? "Too many tries. Wait " + core::format_duration((double)wait) : pin_message_, pad);
        float y = h * 0.08f + 136;
        auto submit = [&] {
            if (wait > 0) return;
            if (settings_.check_pin(pin_)) { settings_.pin_failures = 0; settings_.pin_blocked_until = 0; settings_.save(); pin_message_.clear(); lock_.unlock(); }
            else {
                int n = ++settings_.pin_failures;
                // Five free tries, then waits of 30 seconds, doubling up to an hour.
                if (n >= 5) settings_.pin_blocked_until = now + std::min(3600LL, 30LL << std::min(n - 5, 7));
                settings_.save();
                pin_message_ = "That PIN is not right";
            }
            pin_.clear();
        };
        const char* keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Del", "0", "OK"};
        for (int i = 0; i < 12; ++i) {
            ImGui::SetCursorScreenPos({x + (float)(i % 3) * (bw + gap), y + (float)(i / 3) * (bh + gap)});
            std::string k = keys[i];
            if (k == "OK" ? ui::primary_button("OK", {bw, bh}) : ImGui::Button(keys[i], {bw, bh})) { if (k == "OK") submit(); else if (k == "Del") { if (!pin_.empty()) pin_.pop_back(); } else if (pin_.size() < 12) pin_ += k; }
        }
        for (int d = 0; d < 10; ++d) if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_0 + d), false) && pin_.size() < 12) pin_ += (char)('0' + d);
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !pin_.empty()) pin_.pop_back();
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) && !pin_.empty()) submit();
        y += 4 * (bh + gap) + 8;
        ImGui::SetCursorScreenPos({x, y});
        if (ImGui::Button("Emergency call", {(pad - gap) / 2, 46})) {
            if (is_emergency_number(pin_)) { radio_->dial(pin_, [this](const hal::Result& r) { pin_message_ = r.ok ? "" : "Call failed. " + r.error; }); pin_.clear(); }
            else pin_message_ = "Type an emergency number such as 112 or 911, then tap Emergency call";
        }
        ImGui::SameLine(0, gap);
        if (ImGui::Button("Back", {(pad - gap) / 2, 46})) { pin_.clear(); lock_.cancel_pin(); }
        for (const auto& c : radio_->calls()) if (c.state != hal::CallState::Ended && !c.incoming) {
            ImGui::SetCursorScreenPos({x, y + 54});
            if (ui::primary_button(("End call to " + c.number).c_str(), {pad, 46}, IM_COL32(190, 40, 50, 255))) radio_->hang_up(c.id);
            break;
        }
    }
    ImGui::EndChild();
}

void ShellApp::draw_continuum(float w, float h) {
    auto* d = ImGui::GetWindowDrawList();
    const float bar = 46, desk = h - (keyboard_.visible() ? keyboard_.height(w, h) : bar);
    d->AddRectFilledMultiColor({0, 0}, {w, desk}, IM_COL32(10, 24, 46, 255), IM_COL32(14, 40, 74, 255), IM_COL32(8, 18, 36, 255), IM_COL32(6, 14, 30, 255));
    if (apps_->is_app_open()) {
        const float x = std::max(0.0f, w * 0.06f), y = keyboard_.visible() ? 0.0f : 30.0f, ww = w - 2 * x, hh = desk - 2 * y;
        d->AddRectFilled({x, y}, {x + ww, y + 36}, ui::accent());
        d->AddText(nullptr, 18, {x + 14, y + 8}, IM_COL32_WHITE, apps_->active_title().c_str());
        ImGui::SetCursorScreenPos({x + ww - 128, y});
        if (ImGui::Button("Back", {64, 36})) go_back();
        ImGui::SetCursorScreenPos({x + ww - 62, y});
        if (ImGui::Button("X", {62, 36})) { switcher_.close_app(apps_->active_exec()); apps_->close(); }
        apps_->render(x, y + 36, ww, hh - 36, true);
    } else {
        text_at({40, 44}, 30, IM_COL32(230, 236, 245, 255), "Continuum");
        text_at({40, 86}, 17, IM_COL32(170, 185, 205, 255), "Open an app from Start. Undock returns to the phone screen.");
    }
    if (keyboard_.visible()) return;
    if (continuum_menu_) {
        const float mh = std::min(520.0f, desk);
        if (begin_layer("##menu", {0, desk - mh}, {380, mh}, IM_COL32(18, 20, 24, 252))) {
            ImGui::SetCursorScreenPos({10, desk - mh + 10});
            ImGui::BeginChild("##mlist", {362, mh - 14}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            std::string launch;
            const auto& list = drawer_.apps();
            for (size_t i = 0; i < list.size(); ++i) { ImGui::PushID((int)i); if (ui::row("a", list[i].name, "", list[i].glyph.c_str(), IM_COL32(list[i].r, list[i].g, list[i].b, 255))) launch = list[i].exec_command; ImGui::PopID(); }
            ui::end_scroll();
            if (!launch.empty()) open(launch);
        }
        ImGui::EndChild();
    }
    d->AddRectFilled({0, desk}, {w, h}, IM_COL32(10, 12, 16, 255));
    ImGui::SetCursorScreenPos({6, desk + 4});
    if (ui::primary_button("Start", {84, 38})) continuum_menu_ = !continuum_menu_;
    const auto running = switcher_.apps();
    std::string time = core::format_clock(std::time(nullptr), settings_.hours24);
    const float tw = measure(time, 18).x, right = w - tw - 128;
    float x = 96;
    for (size_t i = 0; i < running.size() && x + 130 < right; ++i, x += 134) {
        ImGui::SetCursorScreenPos({x, desk + 4});
        ImGui::PushID((int)i);
        std::string name = ui::fit(running[i].display_name, 108);
        bool front = running[i].app_id == apps_->active_exec();
        if ((front ? ui::primary_button(name.c_str(), {130, 38}, ui::accent(150)) : ImGui::Button(name.c_str(), {130, 38})) && running[i].pid < 0) open(running[i].app_id);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos({right, desk + 4});
    if (ImGui::Button("Undock", {92, 38})) center_.set_toggle("continuum", false);
    d->AddText(nullptr, 18, {w - tw - 16, desk + 13}, IM_COL32_WHITE, time.c_str());
}

} // namespace bswm::shell
