// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/live_tile_grid.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cmath>

namespace bswm::shell {

LiveTileGrid::LiveTileGrid(int columns) : columns_(std::max(4, columns)) {}

std::string LiveTileGrid::default_config_path() { return (core::config_dir() / "start_layout.json").string(); }

bool LiveTileGrid::save_layout(const std::string& path) const {
    auto list = core::Json::array();
    for (const auto& t : tiles_) {
        auto o = core::Json::object();
        o.set("id", t.id).set("title", t.title).set("front_glyph", t.front_glyph).set("exec_command", t.exec_command)
            .set("size", (int)t.size).set("r", (int)t.r).set("g", (int)t.g).set("b", (int)t.b);
        list.push(o);
    }
    return core::save_json(path, core::Json::object().set("version", 2).set("tiles", list));
}

bool LiveTileGrid::load_layout(const std::string& path) {
    auto file = core::load_json(path);
    const core::Json* list = file ? file->find("tiles") : nullptr;
    if (!list || !list->is_array()) return false;
    std::vector<LiveTile> loaded;
    for (const auto& o : list->items()) {
        LiveTile t;
        t.id = o.str("id");
        t.title = core::sanitize_utf8(o.str("title"));
        t.front_glyph = core::sanitize_utf8(o.str("front_glyph"));
        t.exec_command = o.str("exec_command");
        int size = o.integer("size", 1, 4, 2);
        t.size = size == 1 ? TileSize::Small : size == 4 ? TileSize::Wide : TileSize::Medium;
        t.r = (uint8_t)o.integer("r", 0, 255, 0);
        t.g = (uint8_t)o.integer("g", 0, 255, 120);
        t.b = (uint8_t)o.integer("b", 0, 255, 215);
        t.flip_cooldown = 2.5f + (float)loaded.size() * 1.15f;
        if (!t.id.empty()) loaded.push_back(std::move(t));
    }
    if (loaded.empty()) return false;
    tiles_ = std::move(loaded);
    return true;
}

void LiveTileGrid::set_scroll_limit(float limit) {
    scroll_limit_ = std::max(0.0f, limit);
    scroll_offset_ = std::min(scroll_offset_, scroll_limit_);
}

void LiveTileGrid::set_live_text(const std::string& id, const std::string& title, const std::string& text) {
    for (auto& t : tiles_) {
        if (t.id != id) continue;
        t.live_badge_title = title;
        t.live_badge_text = text;
        if (text.empty()) t.flip_target = 0.0f;
    }
}

bool LiveTileGrid::has_tile(const std::string& id) const {
    return std::any_of(tiles_.begin(), tiles_.end(), [&](const LiveTile& t) { return t.id == id; });
}

bool LiveTileGrid::is_animating() const {
    return edit_mode_ || std::any_of(tiles_.begin(), tiles_.end(), [](const LiveTile& t) { return std::abs(t.flip_target - t.flip_progress) > 0.001f; });
}

void LiveTileGrid::add_tile(LiveTile tile) {
    tile.flip_cooldown = 2.5f + (float)tiles_.size() * 1.15f;
    tiles_.push_back(std::move(tile));
}

void LiveTileGrid::remove_tile(size_t index) {
    if (index < tiles_.size()) {
        tiles_.erase(tiles_.begin() + (ptrdiff_t)index);
        selected_index_ = -1;
        dragging_index_ = -1;
        if (tiles_.empty()) edit_mode_ = false;
        save_layout();
    }
}

void LiveTileGrid::cycle_tile_size(size_t index) {
    if (index >= tiles_.size()) return;
    switch (tiles_[index].size) {
        case TileSize::Small: tiles_[index].size = TileSize::Medium; break;
        case TileSize::Medium: tiles_[index].size = TileSize::Wide; break;
        case TileSize::Wide: tiles_[index].size = TileSize::Small; break;
    }
    save_layout();
}

void LiveTileGrid::move_tile(size_t from_index, size_t to_index) {
    if (from_index >= tiles_.size() || to_index >= tiles_.size() || from_index == to_index) return;
    LiveTile item = std::move(tiles_[from_index]);
    tiles_.erase(tiles_.begin() + (ptrdiff_t)from_index);
    tiles_.insert(tiles_.begin() + (ptrdiff_t)to_index, std::move(item));
}

void LiveTileGrid::update(float dt_seconds) {
    edit_phase_ = edit_mode_ ? (edit_phase_ + dt_seconds * 11.0f) : 0.0f;
    const float flip_speed = 3.2f;
    for (auto& tile : tiles_) {
        if (!edit_mode_ && !tile.live_badge_text.empty()) {
            tile.flip_cooldown -= dt_seconds;
            if (tile.flip_cooldown <= 0.0f) {
                tile.flip_target = (tile.flip_target < 0.5f) ? 1.0f : 0.0f;
                tile.flip_cooldown = 4.5f;
            }
        }
        if (edit_mode_) tile.flip_target = 0.0f;
        float diff = tile.flip_target - tile.flip_progress;
        if (std::abs(diff) > 0.001f) {
            float step = flip_speed * dt_seconds;
            tile.flip_progress = (std::abs(diff) <= step) ? tile.flip_target : tile.flip_progress + (diff > 0.0f ? step : -step);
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
    if (index < tiles_.size()) tiles_[index].press_scale = pressed ? 0.95f : 1.0f;
}

void LiveTileGrid::on_touch_scroll(float delta_y) {
    scroll_offset_ = std::clamp(scroll_offset_ + delta_y, 0.0f, scroll_limit_);
}

void LiveTileGrid::set_edit_mode(bool enabled) noexcept {
    edit_mode_ = enabled;
    if (!enabled) { selected_index_ = -1; dragging_index_ = -1; }
}

void LiveTileGrid::begin_drag(size_t index, float mouse_x, float mouse_y) {
    if (index >= tiles_.size()) return;
    edit_mode_ = true;
    selected_index_ = (int)index;
    dragging_index_ = (int)index;
    drag_curr_x_ = mouse_x;
    drag_curr_y_ = mouse_y;
}

void LiveTileGrid::update_drag(float mouse_x, float mouse_y, const std::vector<TileRect>& layout) {
    if (dragging_index_ < 0 || dragging_index_ >= (int)tiles_.size()) return;
    drag_curr_x_ = mouse_x;
    drag_curr_y_ = mouse_y;
    for (size_t i = 0; i < layout.size(); ++i) {
        if ((int)i == dragging_index_) continue;
        const auto& r = layout[i];
        if (mouse_x >= r.x && mouse_x <= r.x + r.w && mouse_y >= r.y && mouse_y <= r.y + r.h) {
            move_tile((size_t)dragging_index_, i);
            dragging_index_ = (int)i;
            selected_index_ = (int)i;
            break;
        }
    }
}

void LiveTileGrid::end_drag() {
    if (dragging_index_ >= 0) {
        dragging_index_ = -1;
        save_layout();
    }
}

std::vector<TileRect> LiveTileGrid::compute_layout(float start_x, float start_y, float usable_w, float gutter) const {
    std::vector<TileRect> result;
    result.reserve(tiles_.size());
    const float unit = (usable_w - gutter * 3.0f) * 0.25f;
    std::vector<std::vector<bool>> occ;

    auto ensure_rows = [&](size_t rows_needed) {
        while (occ.size() < rows_needed) occ.emplace_back(4, false);
    };
    auto can_place = [&](size_t row, int col, int span_c, int span_r) -> bool {
        if (col + span_c > 4) return false;
        ensure_rows(row + (size_t)span_r);
        for (int dr = 0; dr < span_r; ++dr)
            for (int dc = 0; dc < span_c; ++dc)
                if (occ[row + (size_t)dr][(size_t)(col + dc)]) return false;
        return true;
    };

    for (const auto& tile : tiles_) {
        int span_c = (tile.size == TileSize::Small) ? 1 : (tile.size == TileSize::Wide ? 4 : 2);
        int span_r = (tile.size == TileSize::Small) ? 1 : 2;
        size_t placed_row = 0;
        int placed_col = 0;
        bool found = false;
        for (size_t r = 0; !found; ++r) {
            for (int c = 0; c <= 4 - span_c; ++c) {
                if (can_place(r, c, span_c, span_r)) {
                    placed_row = r; placed_col = c; found = true; break;
                }
            }
        }
        for (int dr = 0; dr < span_r; ++dr)
            for (int dc = 0; dc < span_c; ++dc)
                occ[placed_row + (size_t)dr][(size_t)(placed_col + dc)] = true;

        result.push_back({
            start_x + (float)placed_col * (unit + gutter),
            start_y + (float)placed_row * (unit + gutter),
            unit * (float)span_c + gutter * (float)(span_c - 1),
            unit * (float)span_r + gutter * (float)(span_r - 1)
        });
    }
    return result;
}

} // namespace bswm::shell
