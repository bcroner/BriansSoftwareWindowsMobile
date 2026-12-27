// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

namespace bswm::shell {

class LockScreen {
public:
    void lock() noexcept { locked_ = true; unlock_progress_ = 0.0f; dragging_ = false; }
    void unlock() noexcept { locked_ = false; unlock_progress_ = 0.0f; dragging_ = false; }

    void update(float dt_seconds);
    void begin_swipe_up(float start_y);
    void update_swipe_up(float current_y, float screen_height);
    void end_swipe_up();

    [[nodiscard]] bool is_locked() const noexcept { return locked_; }
    [[nodiscard]] float unlock_progress() const noexcept { return unlock_progress_; }

private:
    bool locked_{true}; // Boot directly to Glance Lock Screen like Windows 10 Mobile
    bool dragging_{false};
    float drag_start_y_{0.0f};
    float unlock_progress_{0.0f};
};

} // namespace bswm::shell
