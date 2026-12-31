// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <vector>

namespace bswm::ui {

// On-screen keyboard. Taps are taken before ImGui sees them, so the text box
// being typed in keeps its focus.
class Keyboard {
public:
    [[nodiscard]] float height(float screen_w, float screen_h) const;
    void show(bool visible) { if (visible_ && !visible) release(); visible_ = visible; }
    [[nodiscard]] bool visible() const noexcept { return visible_; }

    // Both return true when the keyboard used the event.
    bool press(float x, float y, float screen_w, float screen_h);
    bool release();
    void render(float screen_w, float screen_h);
    bool take_hide() { bool h = hide_; hide_ = false; return h; }

private:
    struct Key { std::string label, text; float x, y, w, h; };
    [[nodiscard]] std::vector<Key> layout(float w, float h) const;
    bool visible_{false}, shift_{false}, symbols_{false}, hide_{false};
    int held_{0}; // an ImGuiKey kept down so it repeats
    std::string lit_;
};

} // namespace bswm::ui
