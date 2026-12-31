// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/action_center.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ctime>

namespace bswm::shell {

ActionCenter::ActionCenter() {
    toggles_ = {
        {"wifi", "Wi-Fi", "WIFI"},
        {"bt", "Bluetooth", "BT"},
        {"cell", "Cellular", "CELL"},
        {"airplane", "Airplane", "AIR"},
        {"continuum", "Continuum", "DOCK"},
        {"flashlight", "Flashlight", "LITE"},
        {"battery", "Battery saver", "BAT"},
        {"quiet", "Quiet hours", "MUTE"}
    };
}

void ActionCenter::update(float dt_seconds) {
    if (dragging_) {
        return;
    }
    const float speed = 7.5f;
    float diff = target_progress_ - pull_progress_;
    if (diff != 0.0f) {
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

bool ActionCenter::is_enabled(const std::string& id) const {
    for (const auto& t : toggles_) if (t.id == id) return t.enabled;
    return false;
}

void ActionCenter::set_toggle(const std::string& id, bool enabled, bool available) {
    for (auto& t : toggles_) if (t.id == id) { t.enabled = enabled && available; t.available = available; }
}

void ActionCenter::notify(const std::string& app, const std::string& title, const std::string& body, const std::string& exec) {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    char when[8];
    std::strftime(when, sizeof when, "%H:%M", &tm);
    notifications_.insert(notifications_.begin(), {app, title, body, when, exec});
    if (notifications_.size() > 50) notifications_.resize(50);
    new_ = true;
}

void ActionCenter::dismiss(size_t index) {
    if (index < notifications_.size()) notifications_.erase(notifications_.begin() + (std::ptrdiff_t)index);
}

} // namespace bswm::shell
