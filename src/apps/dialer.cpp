// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/clock.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <ctime>
#include <map>

namespace bswm::apps {

namespace {

struct Entry { std::string number; bool incoming; bool answered; std::time_t when; int seconds; };

class Dialer final : public App {
public:
    explicit Dialer(AppContext& c) : App(c) {
        if (auto j = core::load_json(file())) if (auto* a = j->find("calls")) for (const auto& e : a->items())
            log_.push_back({core::sanitize_utf8(e.str("number")), e.flag("incoming"), e.flag("answered"), (std::time_t)e.num("when"), e.integer("seconds", 0, 1 << 30, 0)});
    }

    const char* title() const override { return "Phone"; }
    void open_with(const std::string& n) override { number_ = core::normalize_phone_number(n); tab_ = 0; }
    std::string tile_title() const override { return log_.empty() ? "" : "Last call"; }
    std::string tile_text() const override { return log_.empty() ? "" : log_[0].number + "\n" + describe(log_[0]); }
    int badge() const override { return missed_; }

    void update(float) override {
        const auto& now = ctx.radio.calls();
        bool ringing = false;
        for (const auto& c : now) {
            auto& t = live_[c.id];
            if (t.started == 0) { t.started = std::time(nullptr); t.info = c; }
            t.info = c;
            if (c.state == hal::CallState::Active && t.answered == 0) t.answered = std::time(nullptr);
            ringing = ringing || (c.incoming && c.state == hal::CallState::Ringing);
        }
        for (auto it = live_.begin(); it != live_.end();) {
            bool here = std::any_of(now.begin(), now.end(), [&](const hal::CallInfo& c) { return c.id == it->first && c.state != hal::CallState::Ended; });
            if (here) { ++it; continue; }
            const auto& t = it->second;
            bool answered = t.answered != 0;
            log_.insert(log_.begin(), {t.info.number.empty() ? "Unknown" : core::sanitize_utf8(t.info.number), t.info.incoming, answered, t.started, answered ? (int)(std::time(nullptr) - t.answered) : 0});
            if (log_.size() > 200) log_.resize(200);
            save();
            if (t.info.incoming && !answered && declined_ != it->first) { ++missed_; ctx.notifications.notify("Phone", "Missed call", log_[0].number, "bswm-dialer"); }
            it = live_.erase(it);
            if (live_.empty()) hidden_call_ = false;
        }
        if (ringing != ringing_) {
            ringing_ = ringing;
            hidden_call_ = false;
            if (ringing && !ctx.settings.quiet_hours) ctx.audio.loop(ui::Audio::Tone::Ring); else ctx.audio.stop_loop();
        }
    }

    // A call in progress stays reachable on a locked phone.
    bool wants_overlay() const override { return ringing_ || (!live_.empty() && !hidden_call_ && ctx.locked()); }
    void render_overlay() override {
        for (const auto& c : ctx.radio.calls()) {
            if (!c.incoming || c.state != hal::CallState::Ringing) continue;
            ui::quiet(ctx.radio.status().simulated ? "Incoming call (simulated)" : "Incoming call");
            ImGui::PushFont(nullptr, 38);
            ImGui::TextWrapped("%s", c.number.empty() ? "Unknown" : core::sanitize_utf8(c.number).c_str());
            ImGui::PopFont();
            ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 140);
            float w = (ImGui::GetContentRegionAvail().x - 12) / 2;
            if (ui::primary_button("Decline", {w, 64}, IM_COL32(190, 40, 50, 255))) { declined_ = c.id; ctx.radio.hang_up(c.id); }
            ImGui::SameLine(0, 12);
            if (ui::primary_button("Answer", {w, 64}, IM_COL32(16, 124, 16, 255))) { ctx.radio.accept(c.id, reply()); ctx.open("bswm-dialer", ""); }
            return;
        }
        if (live_.empty()) return;
        auto call = *live_.begin();
        render_call(call.first, call.second, 60);
        if (ImGui::Button("Unlock the phone", {-1, 48})) hidden_call_ = true;
    }

    void render() override {
        for (auto& l : live_) if (!(l.second.info.incoming && l.second.info.state == hal::CallState::Ringing)) { render_call(l.first, l.second, 0); return; }
        ui::tabs("tabs", {"Keypad", "Recent"}, &tab_);
        if (tab_ == 1) { render_log(); return; }
        const auto& s = ctx.radio.status();
        if (!s.modem_present) ui::quiet("No phone radio found, so calls can't be placed.");
        else if (s.simulated) ui::quiet("Simulated radio. No real call is placed.");
        else if (!s.registered) ui::quiet(s.carrier_name);
        ui::error_text(error_);

        ui::field("##number", "Phone number", &number_, ImGui::GetContentRegionAvail().x - 78);
        ImGui::SameLine();
        if (ImGui::Button("Del", {70, 0})) core::pop_utf8(number_);
        if (keypad(ImGui::GetContentRegionAvail().y - 66)) { number_ += key_; if (!ctx.settings.quiet_hours) ctx.audio.play(ui::Audio::Tone::Key); }
        if (ui::primary_button("Call", {-1, 54}, IM_COL32(16, 124, 16, 255))) {
            error_.clear();
            std::string n = core::normalize_phone_number(number_);
            if (n.empty()) error_ = "Enter a phone number";
            else { ctx.radio.dial(n, reply()); ctx.status("Calling " + n); }
        }
    }

private:
    struct Live { hal::CallInfo info; std::time_t started{0}, answered{0}; };

    static std::filesystem::path file() { return core::data_dir() / "calls.json"; }
    hal::RadioService::Reply reply() { return [this](const hal::Result& r) { error_ = r.ok ? "" : r.error; }; }

    std::string describe(const Entry& e) const {
        std::string kind = !e.incoming ? (e.answered ? "Outgoing" : "No answer") : e.answered ? "Incoming" : "Missed";
        if (e.answered) kind += ", " + core::format_duration(e.seconds);
        char day[32];
        std::tm t{};
        localtime_r(&e.when, &t);
        std::strftime(day, sizeof day, "%b %d ", &t);
        return kind + " · " + day + core::format_clock(e.when, ctx.settings.hours24);
    }
    void save() {
        auto a = core::Json::array();
        for (const auto& e : log_) { auto o = core::Json::object(); o.set("number", e.number).set("incoming", e.incoming).set("answered", e.answered).set("when", (long long)e.when).set("seconds", e.seconds); a.push(o); }
        core::save_json(file(), core::Json::object().set("calls", a));
    }
    bool keypad(float height) {
        const char* keys = "123456789*0#";
        float gap = 8, w = (ImGui::GetContentRegionAvail().x - 2 * gap) / 3, h = std::clamp((height - 3 * gap) / 4 - 2, 30.0f, 84.0f);
        bool hit = false;
        ImGui::PushFont(nullptr, 26);
        for (int i = 0; i < 12; ++i) {
            if (i % 3) ImGui::SameLine(0, gap);
            char k[2] = {keys[i], 0};
            if (ImGui::Button(k, {w, h})) { key_ = keys[i]; hit = true; }
        }
        ImGui::PopFont();
        return hit;
    }
    void render_call(const std::string& id, const Live& l, float below) {
        ImGui::PushFont(nullptr, 34);
        ImGui::TextUnformatted(l.info.number.empty() ? "Unknown" : core::sanitize_utf8(l.info.number).c_str());
        ImGui::PopFont();
        using S = hal::CallState;
        S s = l.info.state;
        ui::quiet(s == S::Active ? core::format_duration((double)(std::time(nullptr) - l.answered)) : s == S::Held ? "On hold" : s == S::Dialing ? "Calling..." : "Ringing...");
        if (ctx.radio.status().simulated) ui::quiet("Simulated call");
        ui::error_text(error_);
        if (s == S::Active && keypad(ImGui::GetContentRegionAvail().y - 70 - below)) ctx.radio.dtmf(id, key_);
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 72 - below);
        if (ui::primary_button("End call", {-1, 58}, IM_COL32(190, 40, 50, 255))) ctx.radio.hang_up(id, reply());
    }
    void render_log() {
        missed_ = 0;
        if (log_.empty()) { ui::quiet("Calls you make and receive will be listed here."); return; }
        if (ui::begin_scroll("log", 48)) {
            for (size_t i = 0; i < log_.size(); ++i) {
                const auto& e = log_[i];
                bool miss = e.incoming && !e.answered;
                if (ui::row(std::to_string(i).c_str(), e.number, describe(e), e.incoming ? "IN" : "OUT", miss ? IM_COL32(190, 40, 50, 255) : 0)) { number_ = core::normalize_phone_number(e.number); tab_ = 0; }
            }
        }
        ui::end_scroll();
        if (ImGui::Button("Clear list")) { log_.clear(); save(); }
    }

    int tab_{0}, missed_{0};
    char key_{0};
    bool ringing_{false}, hidden_call_{false};
    std::string number_, error_, declined_;
    std::vector<Entry> log_;
    std::map<std::string, Live> live_;
};

} // namespace

std::unique_ptr<App> make_dialer(AppContext& c) { return std::make_unique<Dialer>(c); }

} // namespace bswm::apps
