// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <vector>

namespace bswm::shell {

struct QuickToggle {
    std::string id;
    std::string label;
    std::string glyph;
    bool enabled{false};
    bool available{true}; // false when this phone lacks the part
};

struct NotificationItem {
    std::string app_name;
    std::string title;
    std::string body;
    std::string timestamp;
    std::string exec_command; // opened by a tap
};

class ActionCenter {
public:
    ActionCenter();

    void update(float dt_seconds);
    void begin_drag(float start_y);
    void update_drag(float current_y, float screen_height);
    void end_drag();
    void close() noexcept { target_progress_ = 0.0f; dragging_ = false; }
    void open() noexcept { target_progress_ = 1.0f; dragging_ = false; }

    [[nodiscard]] bool is_enabled(const std::string& id) const;
    void set_toggle(const std::string& id, bool enabled, bool available = true);
    void flip(const std::string& id) { set_toggle(id, !is_enabled(id)); }

    void notify(const std::string& app, const std::string& title, const std::string& body, const std::string& exec_command);
    void dismiss(size_t index);
    void clear_notifications() { notifications_.clear(); }
    // Set by notify(), cleared by the reader: used to wake the screen.
    bool take_new() { bool n = new_; new_ = false; return n; }

    [[nodiscard]] float pull_progress() const noexcept { return pull_progress_; }
    [[nodiscard]] bool is_open() const noexcept { return pull_progress_ > 0.02f || dragging_; }
    [[nodiscard]] bool is_dragging() const noexcept { return dragging_; }
    [[nodiscard]] bool is_animating() const noexcept { return dragging_ || pull_progress_ != target_progress_; }
    [[nodiscard]] bool is_continuum_enabled() const { return is_enabled("continuum"); }
    [[nodiscard]] const std::vector<QuickToggle>& toggles() const noexcept { return toggles_; }
    [[nodiscard]] const std::vector<NotificationItem>& notifications() const noexcept { return notifications_; }

private:
    float pull_progress_{0.0f};
    float target_progress_{0.0f};
    float drag_start_y_{0.0f};
    float drag_start_progress_{0.0f};
    bool dragging_{false};
    bool new_{false};
    std::vector<QuickToggle> toggles_;
    std::vector<NotificationItem> notifications_; // newest first
};

} // namespace bswm::shell
