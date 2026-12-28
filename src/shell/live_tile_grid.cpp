// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/live_tile_grid.hpp"
#include <algorithm>
#include <cmath>

namespace bswm::shell {

LiveTileGrid::LiveTileGrid(int columns) : columns_(std::max(4, columns)) {}

void LiveTileGrid::add_tile(LiveTile tile) {
    tile.flip_cooldown = 2.5f + (float)tiles_.size() * 1.15f;
    tiles_.push_back(std::move(tile));
}

void LiveTileGrid::remove_tile(size_t index) {
    if (index < tiles_.size()) {
        tiles_.erase(tiles_.begin() + (ptrdiff_t)index);
        selected_index_ = -1;
        dragging_index_ = -1;
        if (tiles_.empty()) {
            edit_mode_ = false;
        }
    }
}

void LiveTileGrid::cycle_tile_size(size_t index) {
    if (index >= tiles_.size()) {
        return;
    }
    switch (tiles_[index].size) {
        case TileSize::Small:
            tiles_[index].size = TileSize::Medium;
            break;
        case TileSize::Medium:
            tiles_[index].size = TileSize::Wide;
            break;
        case TileSize::Wide:
            tiles_[index].size = TileSize::Small;
            break;
    }
}

void LiveTileGrid::move_tile(size_t from_index, size_t to_index) {
    if (from_index >= tiles_.size() || to_index >= tiles_.size() || from_index == to_index) {
        return;
    }
    LiveTile item = std::move(tiles_[from_index]);
    tiles_.erase(tiles_.begin() + (ptrdiff_t)from_index);
    tiles_.insert(tiles_.begin() + (ptrdiff_t)to_index, std::move(item));
}

void LiveTileGrid::update(float dt_seconds) {
    if (edit_mode_) {
        edit_phase_ += dt_seconds * 11.0f;
    } else {
        edit_phase_ = 0.0f;
    }

    const float flip_speed = 3.2f;
    for (size_t i = 0; i < tiles_.size(); ++i) {
        auto& tile = tiles_[i];
        if (!edit_mode_ && !tile.live_badge_text.empty()) {
            tile.flip_cooldown -= dt_seconds;
            if (tile.flip_cooldown <= 0.0f) {
                tile.flip_target = (tile.flip_target < 0.5f) ? 1.0f : 0.0f;
                tile.flip_cooldown = 4.5f;
            }
        }
        if (edit_mode_) {
            tile.flip_target = 0.0f;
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
    scroll_offset_ = std::clamp(scroll_offset_ + delta_y, 0.0f, 480.0f);
}

void LiveTileGrid::set_edit_mode(bool enabled) noexcept {
    edit_mode_ = enabled;
    if (!enabled) {
        selected_index_ = -1;
        dragging_index_ = -1;
    }
}

void LiveTileGrid::begin_drag(size_t index, float mouse_x, float mouse_y) {
    if (index >= tiles_.size()) {
        return;
    }
    edit_mode_ = true;
    selected_index_ = (int)index;
    dragging_index_ = (int)index;
    drag_curr_x_ = mouse_x;
    drag_curr_y_ = mouse_y;
}

void LiveTileGrid::update_drag(float mouse_x, float mouse_y, const std::vector<TileRect>& layout) {
    if (dragging_index_ < 0 || dragging_index_ >= (int)tiles_.size()) {
        return;
    }
    drag_curr_x_ = mouse_x;
    drag_curr_y_ = mouse_y;

    for (size_t i = 0; i < layout.size(); ++i) {
        if ((int)i == dragging_index_) {
            continue;
        }
        const auto& r = layout[i];
        if (mouse_x >= r.x && mouse_x <= r.x + r.w &&
            mouse_y >= r.y && mouse_y <= r.y + r.h) {
            move_tile((size_t)dragging_index_, i);
            dragging_index_ = (int)i;
            selected_index_ = (int)i;
            break;
        }
    }
}

void LiveTileGrid::end_drag() {
    dragging_index_ = -1;
}

std::vector<TileRect> LiveTileGrid::compute_layout(float start_x, float start_y, float usable_w, float gutter) const {
    std::vector<TileRect> result;
    result.reserve(tiles_.size());

    const float unit = (usable_w - gutter * 3.0f) * 0.25f;
    // Occupancy grid: 4 columns wide, dynamically grown rows
    std::vector<std::vector<bool>> occ;

    auto ensure_rows = [&](size_t rows_needed) {
        while (occ.size() < rows_needed) {
            occ.emplace_back(4, false);
        }
    };

    auto can_place = [&](size_t row, int col, int span_c, int span_r) -> bool {
        if (col + span_c > 4) {
            return false;
        }
        ensure_rows(row + (size_t)span_r);
        for (int dr = 0; dr < span_r; ++dr) {
            for (int dc = 0; dc < span_c; ++dc) {
                if (occ[row + (size_t)dr][(size_t)(col + dc)]) {
                    return false;
                }
            }
        }
        return true;
    };

    for (const auto& tile : tiles_) {
        int span_c = 2;
        int span_r = 2;
        if (tile.size == TileSize::Small) {
            span_c = 1;
            span_r = 1;
        } else if (tile.size == TileSize::Wide) {
            span_c = 4;
            span_r = 2;
        }

        size_t placed_row = 0;
        int placed_col = 0;
        bool found = false;
        for (size_t r = 0; !found; ++r) {
            for (int c = 0; c <= 4 - span_c; ++c) {
                if (can_place(r, c, span_c, span_r)) {
                    placed_row = r;
                    placed_col = c;
                    found = true;
                    break;
                }
            }
        }

        for (int dr = 0; dr < span_r; ++dr) {
            for (int dc = 0; dc < span_c; ++dc) {
                occ[placed_row + (size_t)dr][(size_t)(placed_col + dc)] = true;
            }
        }

        TileRect rect;
        rect.x = start_x + (float)placed_col * (unit + gutter);
        rect.y = start_y + (float)placed_row * (unit + gutter);
        rect.w = unit * (float)span_c + gutter * (float)(span_c - 1);
        rect.h = unit * (float)span_r + gutter * (float)(span_r - 1);
        result.push_back(rect);
    }

    return result;
}

} // namespace bswm::shell
