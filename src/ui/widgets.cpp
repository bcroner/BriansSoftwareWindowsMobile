// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "ui/widgets.hpp"
#include "core/text.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>

namespace bswm::ui {

namespace {
int g_accent = 0;
int g_reveal = 0; // frame number until which a focused field scrolls into view
constexpr ImU32 kQuiet = IM_COL32(165, 172, 184, 255);
constexpr float kDragStart = 10.0f;
} // namespace

const std::vector<Accent>& accents() {
    static const std::vector<Accent> a = {
        {"Blue", 0, 120, 215}, {"Teal", 0, 130, 114}, {"Green", 16, 124, 16}, {"Orange", 202, 80, 16},
        {"Red", 209, 52, 56}, {"Magenta", 180, 0, 158}, {"Purple", 116, 77, 169}, {"Steel", 81, 92, 107}};
    return a;
}
void set_accent(int i) { g_accent = std::clamp(i, 0, (int)accents().size() - 1); apply_style(); }
ImU32 accent(int alpha) { const auto& a = accents()[(size_t)g_accent]; return IM_COL32(a.r, a.g, a.b, alpha); }

void apply_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.ScrollbarRounding = s.GrabRounding = s.PopupRounding = 0;
    s.WindowBorderSize = s.ChildBorderSize = 0;
    s.WindowPadding = {0, 0};
    s.FramePadding = {12, 9};
    s.ItemSpacing = {8, 8};
    s.ScrollbarSize = 4;
    s.GrabMinSize = 26;
    ImVec4 a = ImGui::ColorConvertU32ToFloat4(accent());
    ImVec4 dim = {0.17f, 0.18f, 0.21f, 1}, over = {0.23f, 0.25f, 0.29f, 1};
    s.Colors[ImGuiCol_Button] = dim;
    s.Colors[ImGuiCol_ButtonHovered] = over;
    s.Colors[ImGuiCol_ButtonActive] = a;
    s.Colors[ImGuiCol_FrameBg] = {0.13f, 0.14f, 0.17f, 1};
    s.Colors[ImGuiCol_FrameBgHovered] = {0.16f, 0.17f, 0.21f, 1};
    s.Colors[ImGuiCol_FrameBgActive] = {0.16f, 0.17f, 0.21f, 1};
    s.Colors[ImGuiCol_SliderGrab] = s.Colors[ImGuiCol_SliderGrabActive] = a;
    s.Colors[ImGuiCol_Header] = dim;
    s.Colors[ImGuiCol_HeaderHovered] = over;
    s.Colors[ImGuiCol_HeaderActive] = a;
    s.Colors[ImGuiCol_PlotHistogram] = a;
    s.Colors[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
    s.Colors[ImGuiCol_TextSelectedBg] = {a.x, a.y, a.z, 0.5f};
    s.Colors[ImGuiCol_NavCursor] = {0, 0, 0, 0};
}

void touch_scroll() {
    static ImGuiID owner = 0;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGuiIO& io = ImGui::GetIO();
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    float* speed = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##glide"), 0);
    if (ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) { owner = w->ID; *speed = 0; }
    if (owner == w->ID && !ImGui::IsMouseDown(0)) owner = 0;
    if (owner == w->ID) {
        // Dragging inside a focused text box selects text instead.
        bool typing = g.ActiveId != 0 && g.ActiveId == g.InputTextState.ID;
        if (!typing && ImGui::IsMouseDragging(0, kDragStart)) {
            ImGui::ClearActiveID();
            ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
            if (io.DeltaTime > 0) *speed = *speed * 0.6f - io.MouseDelta.y / io.DeltaTime * 0.4f;
        }
    } else if (std::abs(*speed) > 20) {
        ImGui::SetScrollY(ImGui::GetScrollY() + *speed * io.DeltaTime);
        *speed *= std::exp(-4.0f * io.DeltaTime);
    } else *speed = 0;
}

bool tapped(ImVec2 a, ImVec2 b) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 c = io.MouseClickedPos[0];
    return ImGui::IsMouseReleased(0) && io.MouseDragMaxDistanceSqr[0] < kDragStart * kDragStart &&
           ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(a, b) &&
           c.x >= a.x && c.x < b.x && c.y >= a.y && c.y < b.y;
}

bool begin_scroll(const char* id, float bottom) { return ImGui::BeginChild(id, {0, bottom > 0 ? -bottom : 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground); }
void end_scroll() { touch_scroll(); ImGui::EndChild(); }

bool primary_button(const char* label, ImVec2 size, ImU32 color) {
    ImGui::PushStyleColor(ImGuiCol_Button, color ? color : accent());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color ? color : accent(225));
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor(2);
    return r;
}

std::string fit(const std::string& text, float width, float size) {
    ImFont* f = ImGui::GetFont();
    if (size <= 0) size = ImGui::GetFontSize();
    auto wide = [&](const std::string& s) { return f->CalcTextSizeA(size, FLT_MAX, 0, s.c_str()).x; };
    std::string line = text.substr(0, text.find('\n'));
    if (line.size() > 400) { line.resize(400); core::pop_utf8(line); }
    if (wide(line) <= width) return line;
    while (!line.empty() && wide(line + "...") > width) core::pop_utf8(line);
    return line + "...";
}

bool row(const char* id, const std::string& title, const std::string& detail, const char* glyph, ImU32 color, float right_gap) {
    float fs = ImGui::GetFontSize(), h = std::max(56.0f, detail.empty() ? fs + 26 : fs * 1.85f + 22), w = ImGui::GetContentRegionAvail().x - right_gap;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    bool r = ImGui::InvisibleButton("##row", {std::max(1.0f, w), h});
    bool held = ImGui::IsItemActive();
    ImGui::PopID();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, held ? IM_COL32(52, 57, 67, 255) : IM_COL32(27, 30, 36, 255));
    float x = p.x + 14;
    if (glyph) {
        d->AddRectFilled({p.x + 8, p.y + (h - 40) / 2}, {p.x + 48, p.y + (h + 40) / 2}, color ? color : accent());
        float gs = 13;
        ImVec2 s = ImGui::GetFont()->CalcTextSizeA(gs, FLT_MAX, 0, glyph);
        d->AddText(nullptr, gs, {p.x + 28 - s.x / 2, p.y + (h - s.y) / 2}, IM_COL32_WHITE, glyph);
        x = p.x + 60;
    }
    float room = p.x + w - x - 10;
    if (detail.empty()) d->AddText({x, p.y + (h - fs) / 2}, IM_COL32_WHITE, fit(title, room).c_str());
    else {
        d->AddText({x, p.y + 9}, IM_COL32_WHITE, fit(title, room).c_str());
        d->AddText(nullptr, fs * 0.8f, {x, p.y + 13 + fs}, kQuiet, fit(detail, room, fs * 0.8f).c_str());
    }
    return r;
}

bool toggle(const char* label, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 52;
    bool hit = ImGui::InvisibleButton(label, {w, h});
    if (hit) *v = !*v;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddText({p.x + 2, p.y + (h - ImGui::GetFontSize()) / 2}, IM_COL32_WHITE, label, ImGui::FindRenderedTextEnd(label));
    ImVec2 a = {p.x + w - 54, p.y + 14}, b = {p.x + w - 4, p.y + 38};
    if (*v) d->AddRectFilled(a, b, accent(), 12);
    d->AddRect(a, b, *v ? accent() : kQuiet, 12, 2);
    d->AddCircleFilled({*v ? b.x - 12 : a.x + 12, p.y + 26}, 6.5f, *v ? IM_COL32_WHITE : kQuiet);
    return hit;
}

void tabs(const char* id, const std::vector<const char*>& names, int* cur) {
    ImGui::PushID(id);
    float gap = 6, w = (ImGui::GetContentRegionAvail().x - gap * (float)(names.size() - 1)) / (float)names.size();
    for (int i = 0; i < (int)names.size(); ++i) {
        if (i) ImGui::SameLine(0, gap);
        if (*cur == i ? primary_button(names[(size_t)i], {w, 40}) : ImGui::Button(names[(size_t)i], {w, 40})) *cur = i;
    }
    ImGui::PopID();
}

bool field(const char* id, const char* hint, std::string* v, float width, ImGuiInputTextFlags flags) {
    ImGui::SetNextItemWidth(width);
    bool r = ImGui::InputTextWithHint(id, hint, v, flags);
    if (ImGui::GetFrameCount() <= g_reveal && ImGui::IsItemActive()) ImGui::SetScrollHereY(0.5f);
    return r;
}

void reveal_focus() { g_reveal = ImGui::GetFrameCount() + 3; }

void heading(const char* t) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.35f);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
}
void quiet(const char* t) {
    ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(t);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
void quiet(const std::string& t) { quiet(t.c_str()); }
void error_text(const std::string& t) {
    if (t.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 138, 128, 255));
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

} // namespace bswm::ui
