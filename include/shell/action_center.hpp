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
};

struct NotificationItem {
    std::string app_name;
    std::string title;
    std::string body;
    std::string timestamp;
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

    void toggle_setting(const std::string& id);
    void clear_notifications();

    [[nodiscard]] float pull_progress() const noexcept { return pull_progress_; }
    [[nodiscard]] bool is_open() const noexcept { return pull_progress_ > 0.02f || dragging_; }
    [[nodiscard]] bool is_continuum_enabled() const noexcept;
    [[nodiscard]] std::vector<QuickToggle>& toggles() noexcept { return toggles_; }
    [[nodiscard]] const std::vector<NotificationItem>& notifications() const noexcept { return notifications_; }

private:
    float pull_progress_{0.0f};
    float target_progress_{0.0f};
    float drag_start_y_{0.0f};
    float drag_start_progress_{0.0f};
    bool dragging_{false};
    std::vector<QuickToggle> toggles_;
    std::vector<NotificationItem> notifications_;
};

} // namespace bswm::shell
