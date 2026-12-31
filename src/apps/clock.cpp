// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/clock.hpp"
#include "apps/app.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace bswm::apps {

namespace {

// Wall-clock seconds: a timer must keep counting while the phone sleeps.
double now_seconds() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

class Clock final : public App {
public:
    explicit Clock(AppContext& c) : App(c) {
        if (auto j = core::load_json(file())) {
            if (auto* a = j->find("alarms")) for (const auto& e : a->items())
                alarms_.push_back({e.integer("hour", 0, 23, 7), e.integer("minute", 0, 59, 0), (unsigned)e.integer("days", 0, 127, 0), e.flag("enabled", true), core::sanitize_utf8(e.str("label", "Alarm"))});
            timer_end_ = j->num("timer_end");
        }
        checked_ = std::time(nullptr);
    }
    const char* title() const override { return "Alarms & Clock"; }
    std::string tile_title() const override { return next_ ? "Next alarm" : ""; }
    std::string tile_text() const override { return next_ ? core::format_clock(next_, ctx.settings.hours24) : ""; }

    void update(float) override {
        std::time_t now = std::time(nullptr);
        if (now < checked_) checked_ = now; // the clock was set back
        if (now != checked_) {
            // Anything due since the last look rings, unless the phone was off long past it.
            std::time_t from = std::max(checked_, now - 600);
            checked_ = now;
            for (auto& a : alarms_) {
                std::time_t t = core::next_ring(a, from);
                if (t && t <= now) { start(a.label, true); if (a.days == 0) { a.enabled = false; save(); } }
            }
            if (snooze_ && now >= snooze_) { snooze_ = 0; start("Snoozed alarm", true); }
            next_ = snooze_;
            for (const auto& a : alarms_) { std::time_t t = core::next_ring(a, now); if (t && (!next_ || t < next_)) next_ = t; }
        }
        if (timer_end_ > 0 && now_seconds() >= timer_end_) { bool late = now_seconds() - timer_end_ > 3600; timer_end_ = 0; save(); if (!late) start("Timer finished", false); }
    }

    bool wants_overlay() const override { return ringing_; }
    void render_overlay() override {
        ImGui::PushFont(nullptr, 64);
        ImGui::TextUnformatted(core::format_clock(std::time(nullptr), ctx.settings.hours24).c_str());
        ImGui::PopFont();
        ui::heading(label_.c_str());
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 210);
        if (can_snooze_ && ImGui::Button("Snooze 10 minutes", {-1, 60})) { snooze_ = std::time(nullptr) + 600; stop(); }
        if (ui::primary_button("Dismiss", {-1, 70})) stop();
    }

    void render() override {
        ui::tabs("tabs", {"Alarm", "Timer", "Stopwatch"}, &tab_);
        if (tab_ == 0) alarms(); else if (tab_ == 1) timer(); else stopwatch();
    }
    bool back() override { if (editing_ < 0) return false; editing_ = -1; save(); return true; }
    void hidden() override { if (editing_ >= 0) { editing_ = -1; save(); } }

private:
    static std::filesystem::path file() { return core::data_dir() / "clock.json"; }
    void save() {
        auto a = core::Json::array();
        for (const auto& e : alarms_) { auto o = core::Json::object(); o.set("hour", e.hour).set("minute", e.minute).set("days", (int)e.days).set("enabled", e.enabled).set("label", e.label); a.push(o); }
        core::save_json(file(), core::Json::object().set("alarms", a).set("timer_end", timer_end_));
    }
    void start(const std::string& label, bool snooze) { ringing_ = true; label_ = label; can_snooze_ = snooze; ctx.audio.loop(ui::Audio::Tone::Alarm); }
    void stop() { ringing_ = false; ctx.audio.stop_loop(); }

    // A value with - and + buttons, easier to hit than a wheel.
    void step(const char* id, int* v, int count, const char* format) {
        ImGui::PushID(id);
        ImGui::BeginGroup();
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
        if (ImGui::Button("+", {92, 44})) *v = (*v + 1) % count;
        char b[16];
        std::snprintf(b, sizeof b, format, *v);
        ImGui::PushFont(nullptr, 44);
        ImVec2 s = ImGui::CalcTextSize(b), p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddText({p.x + (92 - s.x) / 2, p.y}, IM_COL32_WHITE, b);
        ImGui::Dummy({92, s.y});
        ImGui::PopFont();
        if (ImGui::Button("-", {92, 44})) *v = (*v + count - 1) % count;
        ImGui::PopItemFlag();
        ImGui::EndGroup();
        ImGui::PopID();
    }
    void alarms() {
        if (editing_ >= 0 && editing_ < (int)alarms_.size()) {
            auto& a = alarms_[(size_t)editing_];
            step("h", &a.hour, 24, "%02d");
            ImGui::SameLine();
            step("m", &a.minute, 60, "%02d");
            ImGui::SameLine();
            std::tm t{};
            t.tm_year = 126; t.tm_mday = 1; t.tm_hour = a.hour; t.tm_min = a.minute; t.tm_isdst = -1;
            ImGui::BeginGroup();
            ImGui::Dummy({1, 60});
            ImGui::TextUnformatted(core::format_clock(std::mktime(&t), ctx.settings.hours24).c_str());
            ImGui::EndGroup();
            ui::field("##label", "Name", &a.label);
            const char* names[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
            float w = (ImGui::GetContentRegionAvail().x - 24) / 7;
            for (int i = 0; i < 7; ++i) {
                if (i) ImGui::SameLine(0, 4);
                bool on = a.days >> i & 1;
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 9});
                if (on ? ui::primary_button(names[i], {w, 42}) : ImGui::Button(names[i], {w, 42})) a.days ^= 1u << i;
                ImGui::PopStyleVar();
            }
            ui::quiet("Rings: " + core::describe_days(a.days));
            if (ui::primary_button("Save", {-1, 48})) { a.enabled = true; editing_ = -1; save(); return; }
            if (ImGui::Button("Delete alarm", {-1, 44})) { alarms_.erase(alarms_.begin() + editing_); editing_ = -1; save(); }
            return;
        }
        if (ui::primary_button("New alarm", {-1, 44})) { alarms_.push_back({}); alarms_.back().enabled = false; editing_ = (int)alarms_.size() - 1; return; }
        if (alarms_.empty()) ui::quiet("No alarms yet.");
        if (ui::begin_scroll("alarms")) for (size_t i = 0; i < alarms_.size(); ++i) {
            auto& a = alarms_[i];
            std::tm t{};
            t.tm_year = 126; t.tm_mday = 1; t.tm_hour = a.hour; t.tm_min = a.minute; t.tm_isdst = -1;
            if (ui::row(std::to_string(i).c_str(), core::format_clock(std::mktime(&t), ctx.settings.hours24), a.label + " · " + core::describe_days(a.days), nullptr, 0, 74)) editing_ = (int)i;
            ImGui::SameLine();
            ImGui::PushID((int)i);
            if (a.enabled ? ui::primary_button("On", {66, 56}) : ImGui::Button("Off", {66, 56})) { a.enabled = !a.enabled; save(); }
            ImGui::PopID();
        }
        ui::end_scroll();
    }
    void timer() {
        if (timer_end_ > 0) {
            ImGui::PushFont(nullptr, 72);
            ImGui::TextUnformatted(core::format_duration(timer_end_ - now_seconds() + 0.99).c_str());
            ImGui::PopFont();
            if (ImGui::Button("Cancel", {-1, 52})) { timer_end_ = 0; save(); }
            return;
        }
        step("h", &th_, 24, "%02d"); ImGui::SameLine();
        step("m", &tm_, 60, "%02d"); ImGui::SameLine();
        step("s", &ts_, 60, "%02d");
        ui::quiet("Hours, minutes, seconds");
        int total = th_ * 3600 + tm_ * 60 + ts_;
        ImGui::BeginDisabled(total == 0);
        if (ui::primary_button("Start", {-1, 52})) { timer_end_ = now_seconds() + total; save(); }
        ImGui::EndDisabled();
    }
    void stopwatch() {
        double run = banked_ + (since_ > 0 ? now_seconds() - since_ : 0);
        ImGui::PushFont(nullptr, 72);
        ImGui::TextUnformatted(core::format_duration(run, true).c_str());
        ImGui::PopFont();
        float w = (ImGui::GetContentRegionAvail().x - 8) / 2;
        if (ui::primary_button(since_ > 0 ? "Stop" : "Start", {w, 52})) { if (since_ > 0) { banked_ = run; since_ = 0; } else since_ = now_seconds(); }
        ImGui::SameLine();
        if (ImGui::Button(since_ > 0 ? "Lap" : "Reset", {w, 52})) { if (since_ > 0) laps_.push_back(run); else { banked_ = 0; laps_.clear(); } }
        if (ui::begin_scroll("laps")) for (size_t i = laps_.size(); i-- > 0;)
            ImGui::Text("Lap %d    %s    %s", (int)i + 1, core::format_duration(laps_[i] - (i ? laps_[i - 1] : 0), true).c_str(), core::format_duration(laps_[i], true).c_str());
        ui::end_scroll();
    }

    int tab_{0}, editing_{-1}, th_{0}, tm_{5}, ts_{0};
    bool ringing_{false}, can_snooze_{false};
    std::string label_;
    std::vector<core::Alarm> alarms_;
    std::time_t checked_{0}, snooze_{0}, next_{0};
    double timer_end_{0}, since_{0}, banked_{0};
    std::vector<double> laps_;
};

} // namespace

std::unique_ptr<App> make_clock(AppContext& c) { return std::make_unique<Clock>(c); }

} // namespace bswm::apps
