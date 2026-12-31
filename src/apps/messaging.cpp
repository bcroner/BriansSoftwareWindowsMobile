// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/clock.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <ctime>

namespace bswm::apps {

namespace {

enum class State { Received, Sending, Sent, Failed };
struct Text { long long id; std::string number, body; State state; std::time_t when; bool read; };

class Messaging final : public App {
public:
    explicit Messaging(AppContext& c) : App(c) {
        if (auto j = core::load_json(file())) if (auto* a = j->find("messages")) for (const auto& e : a->items()) {
            auto st = (State)e.integer("state", 0, 3, 0);
            // The shell stopped before this one was confirmed.
            if (st == State::Sending) st = State::Failed;
            texts_.push_back({next_++, core::sanitize_utf8(e.str("number")), core::sanitize_utf8(e.str("body")), st, (std::time_t)e.num("when"), e.flag("read", true)});
        }
    }
    const char* title() const override { return "Messaging"; }
    void open_with(const std::string& n) override { std::string v = core::normalize_phone_number(n); if (!v.empty()) enter(v); }
    int badge() const override { return (int)std::count_if(texts_.begin(), texts_.end(), [](const Text& t) { return !t.read; }); }
    std::string tile_title() const override { return texts_.empty() ? "" : texts_.back().number; }
    std::string tile_text() const override { return texts_.empty() ? "" : core::preview(texts_.back().body, 90); }
    bool back() override {
        if (view_ == View::List) return false;
        view_ = View::List;
        return true;
    }
    void hidden() override { visible_ = false; }

    void update(float) override {
        bool looking = visible_;
        visible_ = false; // render() sets it again while on screen
        auto in = ctx.radio.take_received();
        if (in.empty()) return;
        size_t before = texts_.size();
        for (const auto& s : in) {
            std::string n = s.number.empty() ? "Unknown" : s.number;
            bool open = looking && view_ == View::Thread && who_ == n;
            texts_.push_back({next_++, n, s.text, State::Received, std::time(nullptr), open});
            if (!open) ctx.notifications.notify("Messaging", n, core::preview(s.text), "bswm-sms");
        }
        bottom_ = true;
        if (!ctx.settings.quiet_hours) ctx.audio.play(ui::Audio::Tone::Message);
        // Only once they are on disk may the modem drop its copies.
        if (save()) for (const auto& s : in) ctx.radio.forget_sms(s.id);
        else ctx.status("Could not save " + std::to_string(texts_.size() - before) + " new texts");
    }

    void render() override {
        visible_ = true;
        const auto& s = ctx.radio.status();
        if (!s.modem_present) ui::quiet("No phone radio found, so texts can't be sent.");
        else if (s.simulated) ui::quiet("Simulated radio. No real text is sent.");
        if (view_ == View::List) list(); else thread();
    }

private:
    enum class View { List, New, Thread };
    static std::filesystem::path file() { return core::data_dir() / "messages.json"; }

    bool save() {
        auto a = core::Json::array();
        for (const auto& t : texts_) { auto o = core::Json::object(); o.set("number", t.number).set("body", t.body).set("state", (int)t.state).set("when", (long long)t.when).set("read", t.read); a.push(o); }
        return core::save_json(file(), core::Json::object().set("messages", a));
    }
    void enter(const std::string& n) {
        who_ = n;
        view_ = View::Thread;
        bottom_ = true;
        bool changed = false;
        for (auto& t : texts_) if (t.number == n && !t.read) { t.read = true; changed = true; }
        if (changed) save();
    }
    void send(const std::string& body, const std::string& to) {
        long long id = next_++;
        texts_.push_back({id, to, body, State::Sending, std::time(nullptr), true});
        save();
        bottom_ = true;
        ctx.radio.send_sms(to, body, [this, id](const hal::Result& r) {
            for (auto& t : texts_) if (t.id == id) t.state = r.ok ? State::Sent : State::Failed;
            error_ = r.ok ? "" : r.error;
            save();
        });
    }
    void list() {
        if (ui::primary_button("New message", {-1, 44})) { view_ = View::New; who_.clear(); }
        std::vector<const Text*> last;
        for (auto it = texts_.rbegin(); it != texts_.rend(); ++it)
            if (std::none_of(last.begin(), last.end(), [&](const Text* t) { return t->number == it->number; })) last.push_back(&*it);
        if (last.empty()) ui::quiet("No messages yet.");
        std::string open;
        if (ui::begin_scroll("threads")) for (const auto* t : last) {
            std::string who = t->number + (t->read ? "" : "  (new)");
            if (ui::row(t->number.c_str(), who, (t->state == State::Received ? "" : "You: ") + core::preview(t->body), "SMS")) open = t->number;
        }
        ui::end_scroll();
        if (!open.empty()) enter(open);
    }
    void thread() {
        if (view_ == View::New) ui::field("##to", "To: phone number", &who_);
        else { ImGui::TextUnformatted(who_.c_str()); ImGui::SameLine(ImGui::GetContentRegionAvail().x - 50); if (ImGui::Button("Call")) ctx.open("bswm-dialer", who_); }
        ui::error_text(error_);
        if (ui::begin_scroll("thread", 54)) {
            float full = ImGui::GetContentRegionAvail().x, wide = full * 0.8f;
            std::string retry, retry_to;
            for (size_t i = 0; view_ == View::Thread && i < texts_.size(); ++i) {
                const auto& t = texts_[i];
                if (t.number != who_) continue;
                bool mine = t.state != State::Received;
                ImVec2 ts = ImGui::CalcTextSize(t.body.c_str(), nullptr, false, wide - 24);
                float w = std::max(ts.x + 24, 110.0f), h = ts.y + 40;
                ImVec2 p = ImGui::GetCursorScreenPos();
                if (mine) p.x += full - w;
                auto* d = ImGui::GetWindowDrawList();
                d->AddRectFilled(p, {p.x + w, p.y + h}, mine ? ui::accent() : IM_COL32(38, 42, 48, 255));
                d->AddText(nullptr, 0, {p.x + 12, p.y + 8}, IM_COL32_WHITE, t.body.c_str(), nullptr, wide - 24);
                std::string foot = t.state == State::Sending ? "Sending..." : t.state == State::Failed ? "Not sent. Tap to retry" : core::format_clock(t.when, ctx.settings.hours24);
                d->AddText(nullptr, 13, {p.x + 12, p.y + h - 23}, IM_COL32(255, 255, 255, 190), foot.c_str());
                if (t.state == State::Failed && ui::tapped(p, {p.x + w, p.y + h})) { retry = t.body; retry_to = t.number; texts_.erase(texts_.begin() + (long)i); break; }
                ImGui::Dummy({full, h});
            }
            if (!retry.empty()) send(retry, retry_to);
            if (bottom_) { ImGui::SetScrollHereY(1); bottom_ = false; }
        }
        ui::end_scroll();
        bool enter_key = ui::field("##draft", "Message", &draft_, ImGui::GetContentRegionAvail().x - 88, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ui::primary_button("Send", {80, 0}) || enter_key) && !core::trim(draft_).empty()) {
            std::string to = core::normalize_phone_number(who_);
            if (to.empty()) { error_ = "Enter a phone number to send to"; return; }
            if (view_ == View::New) enter(to);
            error_.clear();
            send(draft_, to);
            draft_.clear();
        }
    }

    View view_{View::List};
    bool visible_{false}, bottom_{false};
    std::string who_, draft_, error_;
    long long next_{1};
    std::vector<Text> texts_;
};

} // namespace

std::unique_ptr<App> make_messaging(AppContext& c) { return std::make_unique<Messaging>(c); }

} // namespace bswm::apps
