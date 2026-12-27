// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/action_center.hpp"
#include <algorithm>
#include <cmath>

namespace bswm::shell {

ActionCenter::ActionCenter() {
    toggles_ = {
        {"wifi", "Wi-Fi", "WIFI", true},
        {"bt", "Bluetooth", "BT", true},
        {"cell", "Cellular", "5G", true},
        {"airplane", "Airplane", "AIR", false},
        {"continuum", "Continuum", "DOCK", false},
        {"flashlight", "Flashlight", "LITE", false},
        {"battery", "Battery Saver", "BAT", false},
        {"rotate", "Rotation Lock", "ROT", true}
    };
    notifications_ = {
        {"BriansMail", "Clean-Room Kernel & Shell", "AGPL-3.0-or-later build pipeline verified.", "1:45 PM"},
        {"Messaging", "Brian Croner", "Testing Live Tile 3D flips & Action Center shade.", "1:42 PM"}
    };
}

void ActionCenter::update(float dt_seconds) {
    if (dragging_) {
        return;
    }
    const float speed = 7.5f;
    float diff = target_progress_ - pull_progress_;
    if (std::abs(diff) > 0.001f) {
        float step = speed * dt_seconds;
        pull_progress_ = (std::abs(diff) <= step)
            ? target_progress_
            : pull_progress_ + (diff > 0.0f ? step : -step);
    }
}

void ActionCenter::begin_drag(float start_y) {
    dragging_ = true;
    drag_start_y_ = start_y;
    drag_start_progress_ = pull_progress_;
}

void ActionCenter::update_drag(float current_y, float screen_height) {
    if (!dragging_ || screen_height <= 1.0f) {
        return;
    }
    float delta = (current_y - drag_start_y_) / (screen_height * 0.65f);
    pull_progress_ = std::clamp(drag_start_progress_ + delta, 0.0f, 1.0f);
}

void ActionCenter::end_drag() {
    if (!dragging_) {
        return;
    }
    dragging_ = false;
    target_progress_ = (pull_progress_ >= 0.30f) ? 1.0f : 0.0f;
}

void ActionCenter::toggle_setting(const std::string& id) {
    for (auto& t : toggles_) {
        if (t.id == id) {
            t.enabled = !t.enabled;
            if (id == "airplane" && t.enabled) {
                for (auto& other : toggles_) {
                    if (other.id == "wifi" || other.id == "bt" || other.id == "cell") {
                        other.enabled = false;
                    }
                }
            }
            break;
        }
    }
}

void ActionCenter::clear_notifications() {
    notifications_.clear();
}

bool ActionCenter::is_continuum_enabled() const noexcept {
    for (const auto& t : toggles_) {
        if (t.id == "continuum") {
            return t.enabled;
        }
    }
    return false;
}

} // namespace bswm::shell
