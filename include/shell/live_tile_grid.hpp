// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bswm::shell {

enum class TileSize : uint8_t {
    Small = 1,
    Medium = 2,
    Wide = 4
};

struct TileRect {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};
};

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
    void clear() noexcept { tiles_.clear(); selected_index_ = -1; dragging_index_ = -1; }
    void remove_tile(size_t index);
    void cycle_tile_size(size_t index);
    void move_tile(size_t from_index, size_t to_index);

    [[nodiscard]] static std::string default_config_path();
    bool save_layout(const std::string& path = default_config_path()) const;
    bool load_layout(const std::string& path = default_config_path());

    void update(float dt_seconds);
    void trigger_flip(size_t index);
    void set_pressed(size_t index, bool pressed);
    void on_touch_scroll(float delta_y);
    // How far the tiles can scroll, worked out from the last layout.
    void set_scroll_limit(float limit);
    // Refreshes the back of every tile with this id.
    void set_live_text(const std::string& id, const std::string& title, const std::string& text);
    [[nodiscard]] bool has_tile(const std::string& id) const;
    [[nodiscard]] bool is_animating() const;

    void set_edit_mode(bool enabled) noexcept;
    [[nodiscard]] bool is_edit_mode() const noexcept { return edit_mode_; }
    [[nodiscard]] int selected_index() const noexcept { return selected_index_; }
    void set_selected_index(int idx) noexcept { selected_index_ = idx; }

    void begin_drag(size_t index, float mouse_x, float mouse_y);
    void update_drag(float mouse_x, float mouse_y, const std::vector<TileRect>& layout);
    void end_drag();
    [[nodiscard]] bool is_dragging() const noexcept { return dragging_index_ >= 0; }
    [[nodiscard]] int dragging_index() const noexcept { return dragging_index_; }
    [[nodiscard]] float drag_x() const noexcept { return drag_curr_x_; }
    [[nodiscard]] float drag_y() const noexcept { return drag_curr_y_; }
    [[nodiscard]] float edit_anim_phase() const noexcept { return edit_phase_; }

    [[nodiscard]] std::vector<TileRect> compute_layout(float start_x, float start_y, float usable_w, float gutter) const;

    [[nodiscard]] std::vector<LiveTile>& tiles() noexcept { return tiles_; }
    [[nodiscard]] const std::vector<LiveTile>& tiles() const noexcept { return tiles_; }
    [[nodiscard]] float scroll_offset() const noexcept { return scroll_offset_; }

private:
    int columns_;
    float scroll_offset_{0.0f};
    float scroll_limit_{0.0f};
    bool edit_mode_{false};
    int selected_index_{-1};
    int dragging_index_{-1};
    float drag_curr_x_{0.0f};
    float drag_curr_y_{0.0f};
    float edit_phase_{0.0f};
    std::vector<LiveTile> tiles_;
};

} // namespace bswm::shell
