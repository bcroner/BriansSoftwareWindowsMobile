// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bswm::shell {

enum class TileSize : uint8_t { Small = 1, Medium = 2, Wide = 4 };

struct LiveTile {
    std::string id;
    std::string title;
    std::string front_glyph;
    std::string live_badge_title;
    std::string live_badge_text;
    std::string exec_command;
    TileSize size{TileSize::Medium};
    uint8_t r{0};
    uint8_t g{120};
    uint8_t b{215};
    float flip_progress{0.0f};
    float flip_target{0.0f};
    float flip_cooldown{0.0f};
    float press_scale{1.0f};
};

class LiveTileGrid {
public:
    explicit LiveTileGrid(int columns = 4);
    void add_tile(LiveTile tile);
    void update(float dt_seconds);
    void trigger_flip(size_t index);
    void set_pressed(size_t index, bool pressed);
    void on_touch_scroll(float delta_y);

    [[nodiscard]] std::vector<LiveTile>& tiles() noexcept { return tiles_; }
    [[nodiscard]] const std::vector<LiveTile>& tiles() const noexcept { return tiles_; }
    [[nodiscard]] float scroll_offset() const noexcept { return scroll_offset_; }

private:
    int columns_;
    float scroll_offset_{0.0f};
    std::vector<LiveTile> tiles_;
};

} // namespace bswm::shell
