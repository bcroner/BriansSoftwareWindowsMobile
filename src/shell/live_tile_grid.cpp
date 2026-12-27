// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/live_tile_grid.hpp"
#include <algorithm>
#include <cmath>

namespace bswm::shell {

LiveTileGrid::LiveTileGrid(int columns) : columns_(std::max(2, columns)) {}

void LiveTileGrid::add_tile(LiveTile tile) {
    tile.flip_cooldown = 2.5f + (float)tiles_.size() * 1.15f;
    tiles_.push_back(std::move(tile));
}

void LiveTileGrid::update(float dt_seconds) {
    const float flip_speed = 3.2f;
    for (auto& tile : tiles_) {
        if (!tile.live_badge_text.empty()) {
            tile.flip_cooldown -= dt_seconds;
            if (tile.flip_cooldown <= 0.0f) {
                tile.flip_target = (tile.flip_target < 0.5f) ? 1.0f : 0.0f;
                tile.flip_cooldown = 4.5f;
            }
        }
        float diff = tile.flip_target - tile.flip_progress;
        if (std::abs(diff) > 0.001f) {
            float step = flip_speed * dt_seconds;
            tile.flip_progress = (std::abs(diff) <= step)
                ? tile.flip_target
                : tile.flip_progress + (diff > 0.0f ? step : -step);
        }
    }
}

void LiveTileGrid::trigger_flip(size_t index) {
    if (index < tiles_.size() && !tiles_[index].live_badge_text.empty()) {
        tiles_[index].flip_target = (tiles_[index].flip_target < 0.5f) ? 1.0f : 0.0f;
        tiles_[index].flip_cooldown = 4.5f;
    }
}

void LiveTileGrid::set_pressed(size_t index, bool pressed) {
    if (index < tiles_.size()) {
        tiles_[index].press_scale = pressed ? 0.95f : 1.0f;
    }
}

void LiveTileGrid::on_touch_scroll(float delta_y) {
    scroll_offset_ = std::clamp(scroll_offset_ + delta_y, 0.0f, 320.0f);
}

} // namespace bswm::shell
