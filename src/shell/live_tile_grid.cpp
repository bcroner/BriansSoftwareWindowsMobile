// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/live_tile_grid.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bswm::shell {

namespace {

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

std::string ExtractJsonString(const std::string& obj, const std::string& key) {
    std::string pat = "\"" + key + "\":\"";
    size_t pos = obj.find(pat);
    if (pos == std::string::npos) return "";
    pos += pat.size();
    std::string val;
    while (pos < obj.size()) {
        char c = obj[pos++];
        if (c == '\\' && pos < obj.size()) {
            char next = obj[pos++];
            val += (next == 'n') ? '\n' : next;
        } else if (c == '"') {
            break;
        } else {
            val += c;
        }
    }
    return val;
}

int ExtractJsonInt(const std::string& obj, const std::string& key, int fallback) {
    std::string pat = "\"" + key + "\":";
    size_t pos = obj.find(pat);
    if (pos == std::string::npos) return fallback;
    pos += pat.size();
    return std::atoi(obj.c_str() + pos);
}

} // namespace

LiveTileGrid::LiveTileGrid(int columns) : columns_(std::max(4, columns)) {}

std::string LiveTileGrid::default_config_path() {
    const char* home = std::getenv("HOME");
    std::string base = home ? std::string(home) : ".";
    return base + "/.config/bswm/start_layout.json";
}

bool LiveTileGrid::save_layout(const std::string& path) const {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return false;

    out << "{\n  \"version\": 1,\n  \"tiles\": [\n";
    for (size_t i = 0; i < tiles_.size(); ++i) {
        const auto& t = tiles_[i];
        out << "    {"
            << "\"id\":\"" << EscapeJson(t.id) << "\","
            << "\"title\":\"" << EscapeJson(t.title) << "\","
            << "\"front_glyph\":\"" << EscapeJson(t.front_glyph) << "\","
            << "\"live_badge_title\":\"" << EscapeJson(t.live_badge_title) << "\","
            << "\"live_badge_text\":\"" << EscapeJson(t.live_badge_text) << "\","
            << "\"exec_command\":\"" << EscapeJson(t.exec_command) << "\","
            << "\"size\":" << (int)t.size << ","
            << "\"r\":" << (int)t.r << ","
            << "\"g\":" << (int)t.g << ","
            << "\"b\":" << (int)t.b
            << "}" << (i + 1 < tiles_.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return true;
}

bool LiveTileGrid::load_layout(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    size_t arr_start = content.find("\"tiles\"");
    if (arr_start == std::string::npos) return false;

    std::vector<LiveTile> loaded;
    size_t pos = arr_start;
    while (true) {
        size_t obj_start = content.find('{', pos);
        if (obj_start == std::string::npos) break;
        size_t obj_end = content.find('}', obj_start);
        if (obj_end == std::string::npos) break;

        std::string obj = content.substr(obj_start, obj_end - obj_start + 1);
        LiveTile t;
        t.id = ExtractJsonString(obj, "id");
        t.title = ExtractJsonString(obj, "title");
        t.front_glyph = ExtractJsonString(obj, "front_glyph");
        t.live_badge_title = ExtractJsonString(obj, "live_badge_title");
        t.live_badge_text = ExtractJsonString(obj, "live_badge_text");
        t.exec_command = ExtractJsonString(obj, "exec_command");
        int sz = ExtractJsonInt(obj, "size", 2);
        t.size = (sz == 1) ? TileSize::Small : (sz == 4 ? TileSize::Wide : TileSize::Medium);
        t.r = (uint8_t)std::clamp(ExtractJsonInt(obj, "r", 0), 0, 255);
        t.g = (uint8_t)std::clamp(ExtractJsonInt(obj, "g", 120), 0, 255);
        t.b = (uint8_t)std::clamp(ExtractJsonInt(obj, "b", 215), 0, 255);
        t.flip_cooldown = 2.5f + (float)loaded.size() * 1.15f;

        if (!t.id.empty()) loaded.push_back(std::move(t));
        pos = obj_end + 1;
    }

    if (loaded.empty()) return false;
    tiles_ = std::move(loaded);
    return true;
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
    scroll_offset_ = std::clamp(scroll_offset_ + delta_y, 0.0f, 480.0f);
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
