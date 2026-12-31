// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "ui/keyboard.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cctype>

namespace bswm::ui {

float Keyboard::height(float w, float h) const { return visible_ ? std::min(h * 0.45f, w > h ? 230.0f : 268.0f) : 0; }

std::vector<Keyboard::Key> Keyboard::layout(float w, float h) const {
    static const char* letters[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* symbols[] = {"1234567890", "@#$%&*-+=", "()/\\\"':;!?"};
    std::vector<Key> keys;
    float total = height(w, h), top = h - total + 6, rh = (total - 10) / 4, unit = w / 10;
    auto add = [&](const std::string& label, const std::string& text, float x, int row, float kw) { keys.push_back({label, text, x + 2, top + (float)row * rh + 2, kw - 4, rh - 5}); };
    for (int r = 0; r < 3; ++r) {
        std::string line = symbols_ ? symbols[r] : letters[r];
        bool side = r == 2;
        float kw = side ? (w - 2 * unit * 1.5f) / (float)line.size() : unit;
        float x = side ? unit * 1.5f : (w - kw * (float)line.size()) / 2;
        for (char c : line) {
            std::string s(1, shift_ && !symbols_ ? (char)std::toupper((unsigned char)c) : c);
            add(s, s, x, r, kw);
            x += kw;
        }
        if (side) {
            if (!symbols_) add(shift_ ? "SHIFT" : "Shift", "", 0, r, unit * 1.5f); else add("<", "", 0, r, unit * 1.5f);
            add("Del", "", w - unit * 1.5f, r, unit * 1.5f);
        }
    }
    add(symbols_ ? "abc" : "?123", "", 0, 3, unit * 1.5f);
    add(",", ",", unit * 1.5f, 3, unit);
    add("space", " ", unit * 2.5f, 3, unit * 3.5f);
    add(".", ".", unit * 6, 3, unit);
    add("Enter", "", unit * 7, 3, unit * 1.6f);
    add("Hide", "", unit * 8.6f, 3, unit * 1.4f);
    return keys;
}

bool Keyboard::press(float x, float y, float w, float h) {
    if (!visible_ || y < h - height(w, h)) return false;
    auto& io = ImGui::GetIO();
    // The nearest key wins, so a tap in the gap between two still types.
    const Key* hit = nullptr;
    auto keys = layout(w, h);
    float best = 1e9f;
    for (const auto& k : keys) {
        float dx = std::max({k.x - x, 0.0f, x - k.x - k.w}), dy = std::max({k.y - y, 0.0f, y - k.y - k.h});
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; hit = &k; }
    }
    if (!hit) return true;
    lit_ = hit->label;
    auto hold = [&](ImGuiKey k) { io.AddKeyEvent(k, true); held_ = k; };
    if (!hit->text.empty()) { io.AddInputCharactersUTF8(hit->text.c_str()); shift_ = false; }
    else if (hit->label == "Del") hold(ImGuiKey_Backspace);
    else if (hit->label == "Enter") hold(ImGuiKey_Enter);
    else if (hit->label == "<") hold(ImGuiKey_LeftArrow);
    else if (hit->label == "Hide") hide_ = true;
    else if (core::lower(hit->label) == "shift") shift_ = !shift_;
    else symbols_ = !symbols_;
    return true;
}

bool Keyboard::release() {
    bool used = !lit_.empty();
    if (held_) ImGui::GetIO().AddKeyEvent((ImGuiKey)held_, false);
    held_ = 0;
    lit_.clear();
    return used;
}

void Keyboard::render(float w, float h) {
    if (!visible_) return;
    auto* d = ImGui::GetForegroundDrawList();
    float top = h - height(w, h);
    d->AddRectFilled({0, top}, {w, h}, IM_COL32(20, 22, 27, 255));
    d->AddLine({0, top}, {w, top}, accent(), 2);
    ImFont* f = ImGui::GetFont();
    for (const auto& k : layout(w, h)) {
        bool down = k.label == lit_, special = k.text.empty();
        d->AddRectFilled({k.x, k.y}, {k.x + k.w, k.y + k.h}, down || k.label == "SHIFT" ? accent() : special ? IM_COL32(44, 48, 57, 255) : IM_COL32(60, 65, 76, 255));
        float size = k.label.size() > 1 ? 14.0f : 22.0f;
        ImVec2 s = f->CalcTextSizeA(size, FLT_MAX, 0, k.label.c_str());
        d->AddText(nullptr, size, {k.x + (k.w - s.x) / 2, k.y + (k.h - s.y) / 2}, IM_COL32_WHITE, k.label.c_str());
    }
}

} // namespace bswm::ui
