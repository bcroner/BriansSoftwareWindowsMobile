// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/all_apps_drawer.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace bswm::shell {

AllAppsDrawer::AllAppsDrawer() {
    apps_ = {
        {"alarms", "Alarms & Clock", "CLK", "bswm-clock", 0, 120, 215},
        {"store", "App Store", "APPS", "bswm-store", 180, 0, 158},
        {"mail", "BriansMail", "MAIL", "bswm-mail", 0, 90, 158},
        {"sheets", "BriansSheets", "XLS", "bswm-sheets", 16, 124, 16},
        {"slides", "BriansSlides", "PPT", "bswm-slides", 210, 71, 38},
        {"browser", "BriansWeb", "WEB", "bswm-browser", 0, 130, 114},
        {"word", "BriansWord", "DOC", "bswm-word", 43, 87, 154},
        {"calc", "Calculator", "CALC", "bswm-calc", 0, 120, 215},
        {"camera", "Camera", "CAM", "bswm-camera", 80, 80, 80},
        {"files", "File Explorer", "DIR", "bswm-files", 218, 165, 32},
        {"maps", "Maps", "MAP", "bswm-maps", 0, 130, 114},
        {"msg", "Messaging", "SMS", "bswm-sms", 0, 120, 215},
        {"music", "Music", "AUD", "bswm-music", 232, 17, 35},
        {"phone", "Phone", "CALL", "bswm-dialer", 16, 124, 16},
        {"settings", "Settings", "SYS", "bswm-settings", 80, 80, 80},
        {"terminal", "Terminal", "SH", "bswm-term", 35, 35, 40}
    };
}

void AllAppsDrawer::update(float dt_seconds) {
    const float speed = 8.0f;
    float diff = target_slide_ - slide_progress_;
    if (std::abs(diff) > 0.001f) {
        float step = speed * dt_seconds;
        slide_progress_ = (std::abs(diff) <= step)
            ? target_slide_
            : slide_progress_ + (diff > 0.0f ? step : -step);
    }
}

void AllAppsDrawer::jump_to_letter(char letter) {
    char target = (char)std::toupper((unsigned char)letter);
    float y = 0.0f;
    char current_header = '\0';
    for (const auto& app : apps_) {
        char first = (char)std::toupper((unsigned char)app.name[0]);
        if (first != current_header) {
            current_header = first;
            if (current_header >= target) {
                scroll_offset_ = std::clamp(y, 0.0f, 520.0f);
                letter_jump_overlay_ = false;
                return;
            }
            y += 38.0f;
        }
        y += 52.0f;
    }
    letter_jump_overlay_ = false;
}

void AllAppsDrawer::on_scroll(float delta_y) {
    scroll_offset_ = std::clamp(scroll_offset_ + delta_y, 0.0f, 520.0f);
}

} // namespace bswm::shell
