// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/document_app.hpp"
#include "core/sheet.hpp"
#include "core/slides.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cctype>

namespace bswm::apps {

namespace {

class Word final : public DocumentApp {
public:
    using DocumentApp::DocumentApp;
    const char* title() const override { return "BriansWord"; }

protected:
    const char* suffix() const override { return ".md"; }
    const char* new_name() const override { return "Document"; }
    const char* glyph() const override { return "DOC"; }
    bool lists(const std::filesystem::path& p) const override {
        std::string n = core::lower(p.filename().string());
        return (core::ends_with(n, ".md") && !core::ends_with(n, ".slides.md")) || core::ends_with(n, ".txt");
    }
    bool load(const std::string& t) override { text_ = t; count(); return true; }
    std::string content() const override { return text_; }
    void render_document() override {
        if (ImGui::InputTextMultiline("##text", &text_, {-1, -30}, ImGuiInputTextFlags_WordWrap | (read_only_ ? ImGuiInputTextFlags_ReadOnly : 0))) { changed(); count(); }
        ui::quiet(std::to_string(words_) + " words");
    }

private:
    void count() {
        words_ = 0;
        bool in = false;
        for (char c : text_) { bool s = std::isspace((unsigned char)c); if (!s && !in) ++words_; in = !s; }
    }
    std::string text_;
    int words_{0};
};

class Sheets final : public DocumentApp {
public:
    using DocumentApp::DocumentApp;
    const char* title() const override { return "BriansSheets"; }

protected:
    const char* suffix() const override { return ".csv"; }
    const char* new_name() const override { return "Sheet"; }
    const char* glyph() const override { return "XLS"; }
    bool load(const std::string& t) override { bool ok = sheet_.from_csv(t); col_ = row_ = 0; edit_ = sheet_.raw(0, 0); return ok; }
    std::string content() const override { return sheet_.to_csv(); }
    void render_document() override {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(core::Sheet::name(col_, row_).c_str());
        ImGui::SameLine(56);
        if (focus_) { ImGui::SetKeyboardFocusHere(); focus_ = false; }
        bool enter = ui::field("##cell", "Text, a number, or =SUM(A1:A9)", &edit_, -1, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll | (read_only_ ? ImGuiInputTextFlags_ReadOnly : 0));
        if (enter || ImGui::IsItemDeactivatedAfterEdit()) commit();
        if (enter && row_ + 1 < core::Sheet::kMaxRows) { select(col_, row_ + 1); focus_ = true; }
        const float w = 96, h = 34, head = 44;
        if (ImGui::BeginChild("grid", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoBackground)) {
            ImVec2 size = ImGui::GetWindowSize(), view = ImGui::GetWindowPos();
            float sx = ImGui::GetScrollX(), sy = ImGui::GetScrollY();
            ImGui::InvisibleButton("##area", {head + w * core::Sheet::kMaxCols, h * (core::Sheet::kMaxRows + 1)});
            // Drag in both directions to look around.
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 8)) { ImGui::SetScrollX(sx - ImGui::GetIO().MouseDelta.x); ImGui::SetScrollY(sy - ImGui::GetIO().MouseDelta.y); }
            auto* d = ImGui::GetWindowDrawList();
            ImU32 grid = IM_COL32(56, 61, 71, 255), bar = IM_COL32(34, 38, 46, 255);
            int c0 = (int)(sx / w), r0 = (int)(sy / h);
            int c1 = std::min(core::Sheet::kMaxCols - 1, c0 + (int)(size.x / w) + 1), r1 = std::min(core::Sheet::kMaxRows - 1, r0 + (int)(size.y / h) + 1);
            for (int r = r0; r <= r1; ++r) for (int c = c0; c <= c1; ++c) {
                ImVec2 a = {view.x + head + (float)c * w - sx, view.y + h + (float)r * h - sy}, b = {a.x + w, a.y + h};
                std::string t = sheet_.display(c, r);
                if (!t.empty()) {
                    d->PushClipRect({a.x + 2, a.y}, {b.x - 2, b.y}, true);
                    bool err = t[0] == '#' && core::starts_with(sheet_.raw(c, r), "=");
                    d->AddText(nullptr, 15, {a.x + 6, a.y + 8}, err ? IM_COL32(255, 138, 128, 255) : IM_COL32(230, 233, 238, 255), t.c_str());
                    d->PopClipRect();
                }
                d->AddRect(a, {b.x + 1, b.y + 1}, grid);
                if (c == col_ && r == row_) d->AddRect(a, b, ui::accent(), 0, 2.5f);
                if (ui::tapped(a, b) && ImGui::GetMousePos().y > view.y + h && ImGui::GetMousePos().x > view.x + head) { commit(); select(c, r); }
            }
            for (int r = r0; r <= r1; ++r) {
                ImVec2 a = {view.x, view.y + h + (float)r * h - sy};
                d->AddRectFilled(a, {a.x + head, a.y + h}, bar);
                d->AddText(nullptr, 14, {a.x + 6, a.y + 9}, IM_COL32(165, 172, 184, 255), std::to_string(r + 1).c_str());
            }
            d->AddRectFilled(view, {view.x + size.x, view.y + h}, bar);
            for (int c = c0; c <= c1; ++c) {
                char n[2] = {(char)('A' + c), 0};
                float x = view.x + head + (float)c * w - sx;
                if (x + w / 2 > view.x + head) d->AddText(nullptr, 14, {x + w / 2 - 5, view.y + 9}, IM_COL32(165, 172, 184, 255), n);
            }
            d->AddRectFilled(view, {view.x + head, view.y + h}, bar);
        }
        ImGui::EndChild();
    }

private:
    void select(int c, int r) { col_ = c; row_ = r; edit_ = sheet_.raw(c, r); }
    void commit() { if (!read_only_ && edit_ != sheet_.raw(col_, row_)) { sheet_.set(col_, row_, edit_); changed(); } }
    core::Sheet sheet_;
    int col_{0}, row_{0};
    bool focus_{false};
    std::string edit_;
};

class Slides final : public DocumentApp {
public:
    using DocumentApp::DocumentApp;
    const char* title() const override { return "BriansSlides"; }
    bool back() override { if (showing_) { showing_ = false; return true; } return DocumentApp::back(); }

protected:
    const char* suffix() const override { return ".slides.md"; }
    const char* new_name() const override { return "Slides"; }
    const char* glyph() const override { return "PPT"; }
    std::string new_content() const override { return "# Title\n\n- First point\n- Second point\n\n---\n\n# Next slide\n"; }
    bool load(const std::string& t) override { text_ = t; deck_ = core::parse_deck(t); at_ = 0; showing_ = false; return true; }
    std::string content() const override { return text_; }
    void render_document() override {
        at_ = std::clamp(at_, 0, (int)deck_.size() - 1);
        ImVec2 a = ImGui::GetContentRegionAvail();
        float w = a.x, h = w * 9 / 16;
        if (showing_ && h > a.y - 60) { h = std::max(60.0f, a.y - 60); w = h * 16 / 9; }
        if (!showing_) { h = std::min(h, a.y * 0.42f); w = h * 16 / 9; }
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (a.x - w) / 2);
        ImVec2 p = ImGui::GetCursorScreenPos();
        draw(p, w, h);
        if (ImGui::InvisibleButton("##slide", {w, h}) && at_ + 1 < (int)deck_.size()) ++at_;
        float b = (ImGui::GetContentRegionAvail().x - 16) / 3;
        if (ImGui::Button("Previous", {b, 44}) && at_ > 0) --at_;
        ImGui::SameLine();
        if (ui::primary_button(showing_ ? "Edit" : "Present", {b, 44})) showing_ = !showing_;
        ImGui::SameLine();
        if (ImGui::Button("Next", {b, 44}) && at_ + 1 < (int)deck_.size()) ++at_;
        if (showing_) return;
        ui::quiet("Slide " + std::to_string(at_ + 1) + " of " + std::to_string(deck_.size()) + ". Start a slide with # Title and separate slides with ---");
        if (ImGui::InputTextMultiline("##deck", &text_, {-1, -1}, ImGuiInputTextFlags_WordWrap | (read_only_ ? ImGuiInputTextFlags_ReadOnly : 0))) { deck_ = core::parse_deck(text_); changed(); }
    }

private:
    void draw(ImVec2 p, float w, float h) {
        const auto& s = deck_[(size_t)at_];
        auto* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(250, 250, 248, 255));
        d->AddRectFilled(p, {p.x + w * 0.012f, p.y + h}, ui::accent());
        d->PushClipRect(p, {p.x + w, p.y + h}, true);
        float x = p.x + w * 0.06f, wrap = w * 0.88f, ts = h * 0.115f, bs = h * 0.07f, y = p.y + h * 0.09f;
        ImFont* f = ImGui::GetFont();
        if (!s.title.empty()) {
            d->AddText(nullptr, ts, {x, y}, IM_COL32(24, 26, 30, 255), s.title.c_str(), nullptr, wrap);
            y += f->CalcTextSizeA(ts, FLT_MAX, wrap, s.title.c_str()).y + h * 0.06f;
        }
        for (const auto& l : s.lines) {
            d->AddText(nullptr, bs, {x, y}, IM_COL32(52, 56, 64, 255), l.c_str(), nullptr, wrap);
            y += f->CalcTextSizeA(bs, FLT_MAX, wrap, l.c_str()).y + h * 0.025f;
        }
        d->PopClipRect();
    }
    std::string text_;
    std::vector<core::Slide> deck_{1};
    int at_{0};
    bool showing_{false};
};

} // namespace

std::unique_ptr<App> make_word(AppContext& c) { return std::make_unique<Word>(c); }
std::unique_ptr<App> make_sheets(AppContext& c) { return std::make_unique<Sheets>(c); }
std::unique_ptr<App> make_slides(AppContext& c) { return std::make_unique<Slides>(c); }

} // namespace bswm::apps
