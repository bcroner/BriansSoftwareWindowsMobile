// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/expression.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <vector>

namespace bswm::apps {

namespace {

class Calculator final : public App {
public:
    explicit Calculator(AppContext& c) : App(c) {}
    const char* title() const override { return "Calculator"; }

    void render() override {
        float h = ImGui::GetContentRegionAvail().y;
        if (ui::begin_scroll("history", std::min(h * 0.72f, 480.0f) + 62)) {
            for (const auto& l : history_) ui::quiet(l);
            if (bottom_) { ImGui::SetScrollHereY(1); bottom_ = false; }
        }
        ui::end_scroll();
        ImGui::PushFont(nullptr, 30);
        bool enter = ui::field("##expr", "0", &expr_, -1, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopFont();
        if (ImGui::IsItemEdited()) { error_.clear(); fresh_ = false; }
        if (enter) solve();
        if (!error_.empty()) ui::error_text(error_);
        else {
            // The answer so far, once there is something to work out.
            auto r = core::evaluate(expr_);
            ui::quiet(!fresh_ && r.ok && core::format_number(r.value) != expr_ ? "= " + core::format_number(r.value) : " ");
        }
        static const char* keys[] = {"C", "(", ")", "Del", "√", "^", "%", "÷", "7", "8", "9", "×", "4", "5", "6", "-", "1", "2", "3", "+", "π", "0", ".", "="};
        const float gap = 6, w = (ImGui::GetContentRegionAvail().x - 3 * gap) / 4, kh = std::max(28.0f, (ImGui::GetContentRegionAvail().y - 5 * 8) / 6);
        ImGui::PushFont(nullptr, 24);
        for (int i = 0; i < 24; ++i) {
            if (i % 4) ImGui::SameLine(0, gap);
            std::string k = keys[i];
            if (k == "=" ? ui::primary_button("=", {w, kh}) : ImGui::Button(keys[i], {w, kh})) press(k);
        }
        ImGui::PopFont();
    }

private:
    void press(const std::string& k) {
        error_.clear();
        if (k == "C") { expr_.clear(); fresh_ = false; }
        else if (k == "Del") { if (fresh_) expr_.clear(); else core::pop_utf8(expr_); fresh_ = false; }
        else if (k == "=") solve();
        else {
            bool op = k == "+" || k == "-" || k == "×" || k == "÷" || k == "^" || k == "%";
            if (fresh_ && !op) expr_.clear(); // a digit after = starts over
            fresh_ = false;
            expr_ += k;
        }
    }
    void solve() {
        if (core::trim(expr_).empty()) return;
        auto r = core::evaluate(expr_);
        if (!r.ok) { error_ = r.error; return; }
        std::string v = core::format_number(r.value);
        history_.push_back(expr_ + " = " + v);
        if (history_.size() > 100) history_.erase(history_.begin());
        expr_ = v;
        fresh_ = bottom_ = true;
    }
    std::string expr_, error_;
    bool fresh_{false}, bottom_{false};
    std::vector<std::string> history_;
};

} // namespace

std::unique_ptr<App> make_calculator(AppContext& c) { return std::make_unique<Calculator>(c); }

} // namespace bswm::apps
