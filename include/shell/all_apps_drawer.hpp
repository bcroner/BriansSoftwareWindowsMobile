// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bswm::shell {

struct InstalledApp {
    std::string id;
    std::string name;
    std::string glyph;
    std::string exec_command;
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
    void jump_to_letter(char letter);
    void on_scroll(float delta_y);

    [[nodiscard]] float slide_progress() const noexcept { return slide_progress_; }
    [[nodiscard]] bool is_open() const noexcept { return slide_progress_ > 0.02f; }
    [[nodiscard]] bool is_letter_overlay_open() const noexcept { return letter_jump_overlay_; }
    [[nodiscard]] float scroll_offset() const noexcept { return scroll_offset_; }
    [[nodiscard]] const std::vector<InstalledApp>& apps() const noexcept { return apps_; }

private:
    float slide_progress_{0.0f};
    float target_slide_{0.0f};
    float scroll_offset_{0.0f};
    bool letter_jump_overlay_{false};
    std::vector<InstalledApp> apps_;
};

} // namespace bswm::shell
