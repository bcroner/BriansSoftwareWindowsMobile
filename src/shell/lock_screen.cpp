// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/lock_screen.hpp"
#include <algorithm>

namespace bswm::shell {

void LockScreen::update(float dt_seconds) {
    if (!locked_ || dragging_) {
        return;
    }
    if (unlock_progress_ > 0.0f) {
        unlock_progress_ = std::max(0.0f, unlock_progress_ - 5.0f * dt_seconds);
    }
}

void LockScreen::begin_swipe_up(float start_y) {
    if (!locked_ || asking_pin_) {
        return;
    }
    dragging_ = true;
    drag_start_y_ = start_y;
}

void LockScreen::update_swipe_up(float current_y, float screen_height) {
    if (!locked_ || !dragging_ || screen_height <= 1.0f) {
        return;
    }
    float delta = (drag_start_y_ - current_y) / (screen_height * 0.45f);
    unlock_progress_ = std::clamp(delta, 0.0f, 1.0f);
}

void LockScreen::end_swipe_up() {
    if (!locked_ || !dragging_) {
        return;
    }
    dragging_ = false;
    if (unlock_progress_ >= 0.35f) {
        if (pin_required_) { asking_pin_ = true; unlock_progress_ = 0.0f; }
        else unlock();
    }
}

} // namespace bswm::shell
