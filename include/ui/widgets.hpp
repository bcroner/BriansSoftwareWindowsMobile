// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "imgui.h"
#include "imgui_stdlib.h"

#include <string>
#include <vector>

namespace bswm::ui {

struct Accent { const char* name; unsigned char r, g, b; };
const std::vector<Accent>& accents();
void set_accent(int index);
ImU32 accent(int alpha = 255);

void apply_style();

// Scrolls the current window by dragging a finger, with a little glide.
// Call last inside a child window.
void touch_scroll();
// A tap inside this rectangle: pressed and released there without dragging.
bool tapped(ImVec2 min, ImVec2 max);

// Scrolling area that fills the rest of the page, less `bottom` pixels.
bool begin_scroll(const char* id, float bottom = 0);
void end_scroll();

bool primary_button(const char* label, ImVec2 size = {0, 0}, ImU32 color = 0);
// A row with a title and a quieter second line. Returns true when tapped.
bool row(const char* id, const std::string& title, const std::string& detail = "", const char* glyph = nullptr, ImU32 color = 0, float right_gap = 0);
bool toggle(const char* label, bool* value);
// Pill tabs across the page.
void tabs(const char* id, const std::vector<const char*>& names, int* current);
bool field(const char* id, const char* hint, std::string* value, float width = -1, ImGuiInputTextFlags flags = 0);
// Asks the next field() that has focus to scroll itself into view.
void reveal_focus();
void heading(const char* text);
void quiet(const char* text);    // wrapped secondary text
void quiet(const std::string& text);
void error_text(const std::string& text);
// Shortens text to fit, ending in "...".
std::string fit(const std::string& text, float width, float font_size = 0);

} // namespace bswm::ui
