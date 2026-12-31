// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/all_apps_drawer.hpp"
#include "core/process.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace bswm::shell {

AllAppsDrawer::AllAppsDrawer() {
    built_in_ = {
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
    apps_ = built_in_;
}

void AllAppsDrawer::update(float dt_seconds) {
    const float speed = 8.0f;
    float diff = target_slide_ - slide_progress_;
    if (diff != 0.0f) {
        float step = speed * dt_seconds;
        slide_progress_ = (std::abs(diff) <= step)
            ? target_slide_
            : slide_progress_ + (diff > 0.0f ? step : -step);
    }
}

char AllAppsDrawer::header_of(const InstalledApp& app) {
    char c = app.name.empty() ? '#' : (char)std::toupper((unsigned char)app.name[0]);
    return c >= 'A' && c <= 'Z' ? c : '#';
}

bool AllAppsDrawer::has_letter(char header) const {
    return std::any_of(apps_.begin(), apps_.end(), [&](const InstalledApp& a) { return header_of(a) == header; });
}

void AllAppsDrawer::jump_to_letter(char letter) {
    letter_jump_overlay_ = false;
    if (has_letter(letter)) jump_ = letter;
}

std::vector<std::filesystem::path> AllAppsDrawer::default_folders() {
    return {core::data_dir().parent_path() / "applications", "/usr/local/share/applications", "/usr/share/applications"};
}

void AllAppsDrawer::scan_installed(const std::vector<std::filesystem::path>& folders) {
    namespace fs = std::filesystem;
    apps_ = built_in_;
    std::set<std::string> seen; // the first folder wins, as the desktop entry rules say
    for (const auto& folder : folders) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(folder, ec)) {
            if (e.path().extension() != ".desktop" || !seen.insert(e.path().filename().string()).second) continue;
            auto text = core::read_file(e.path(), 1u << 20);
            if (!text) continue;
            bool inside = false, show = true, app = false;
            InstalledApp a;
            for (const auto& raw : core::split(*text, '\n')) {
                std::string l = core::trim(raw);
                if (!l.empty() && l[0] == '[') { inside = l == "[Desktop Entry]"; continue; }
                size_t eq = l.find('=');
                if (!inside || eq == std::string::npos) continue;
                std::string k = core::trim(l.substr(0, eq)), v = core::trim(l.substr(eq + 1));
                if (k == "Type") app = v == "Application";
                else if (k == "Name") a.name = core::sanitize_utf8(v);
                else if (k == "Exec") a.exec_command = v;
                else if ((k == "NoDisplay" || k == "Hidden" || k == "Terminal") && v == "true") show = false;
            }
            auto argv = core::split_exec(a.exec_command);
            if (!app || !show || a.name.empty() || argv.empty() || !core::in_path(argv[0])) continue;
            a.id = "app:" + e.path().stem().string();
            a.glyph = "APP";
            a.r = 81; a.g = 92; a.b = 107;
            apps_.push_back(std::move(a));
        }
    }
    std::stable_sort(apps_.begin(), apps_.end(), [](const InstalledApp& x, const InstalledApp& y) {
        char hx = header_of(x), hy = header_of(y);
        return hx != hy ? hx < hy : core::lower(x.name) < core::lower(y.name);
    });
}

} // namespace bswm::shell
