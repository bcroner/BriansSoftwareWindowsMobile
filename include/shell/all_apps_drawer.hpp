// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bswm::shell {

struct InstalledApp {
    std::string id;
    std::string name;
    std::string glyph;
    std::string exec_command; // "bswm-..." for a built-in app, else a command line
    uint8_t r{0};
    uint8_t g{120};
    uint8_t b{215};
};

class AllAppsDrawer {
public:
    AllAppsDrawer();

    void update(float dt_seconds);
    void open() noexcept { target_slide_ = 1.0f; }
    void close() noexcept { target_slide_ = 0.0f; letter_jump_overlay_ = false; }
    void toggle_letter_overlay() noexcept { letter_jump_overlay_ = !letter_jump_overlay_; }
    void close_letter_overlay() noexcept { letter_jump_overlay_ = false; }

    // Adds programs installed on the system, from their .desktop files.
    void scan_installed(const std::vector<std::filesystem::path>& folders);
    [[nodiscard]] static std::vector<std::filesystem::path> default_folders();

    // '#' stands for every name that does not start with A to Z.
    [[nodiscard]] static char header_of(const InstalledApp& app);
    [[nodiscard]] bool has_letter(char header) const;
    void jump_to_letter(char letter);
    // The header to scroll to, once, or 0.
    char take_jump() noexcept { char j = jump_; jump_ = 0; return j; }

    [[nodiscard]] float slide_progress() const noexcept { return slide_progress_; }
    [[nodiscard]] bool is_open() const noexcept { return slide_progress_ > 0.02f; }
    [[nodiscard]] bool is_animating() const noexcept { return slide_progress_ != target_slide_; }
    [[nodiscard]] bool is_letter_overlay_open() const noexcept { return letter_jump_overlay_; }
    [[nodiscard]] const std::vector<InstalledApp>& apps() const noexcept { return apps_; }

private:
    float slide_progress_{0.0f};
    float target_slide_{0.0f};
    bool letter_jump_overlay_{false};
    char jump_{0};
    std::vector<InstalledApp> built_in_;
    std::vector<InstalledApp> apps_;
};

} // namespace bswm::shell
