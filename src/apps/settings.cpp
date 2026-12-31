// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/settings.hpp"
#include "apps/app.hpp"
#include "core/text.hpp"
#include "core/version.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cctype>

namespace bswm::apps {

namespace {

class SettingsApp final : public App {
public:
    explicit SettingsApp(AppContext& c) : App(c) {}
    const char* title() const override { return "Settings"; }
    std::string tile_title() const override { return "Status"; }
    std::string tile_text() const override {
        const auto& s = ctx.radio.status();
        auto b = ctx.device.battery();
        return (s.modem_present ? s.carrier_name : std::string("No phone radio")) + "\n" + (s.wifi_connected ? s.wifi_ssid : s.wifi_enabled ? "Wi-Fi on" : "Wi-Fi off") + (b ? "\nBattery " + std::to_string(b->percent) + "%" : "");
    }
    void hidden() override { pin_.clear(); old_.clear(); message_.clear(); ctx.settings.save(); }

    void render() override {
        auto& s = ctx.settings;
        const auto& r = ctx.radio.status();
        bool changed = false;
        if (ui::begin_scroll("settings")) {
            ui::error_text(error_);
            ui::heading("Connections");
            auto reply = [this](const hal::Result& x) { error_ = x.ok ? "" : x.error; };
            if (r.wifi_available) { bool v = r.wifi_enabled; if (ui::toggle("Wi-Fi", &v)) ctx.radio.set_wifi(v, reply); } else ui::quiet("Wi-Fi: not found");
            if (r.modem_present) { bool v = r.wwan_enabled; if (ui::toggle("Cellular", &v)) ctx.radio.set_cellular(v, reply); } else ui::quiet("Cellular: no phone radio found");
            if (r.bluetooth_available) { bool v = r.bluetooth_enabled; if (ui::toggle("Bluetooth", &v)) ctx.radio.set_bluetooth(v, reply); } else ui::quiet("Bluetooth: not found");

            ui::heading("Look");
            ui::quiet("Accent color");
            const auto& a = ui::accents();
            float w = (ImGui::GetContentRegionAvail().x - 24) / 4;
            for (size_t i = 0; i < a.size(); ++i) {
                if (i % 4) ImGui::SameLine();
                std::string label = std::string((int)i == s.accent ? "[" : "") + a[i].name + ((int)i == s.accent ? "]" : "");
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 9});
                if (ui::primary_button((label + "##" + a[i].name).c_str(), {w, 44}, IM_COL32(a[i].r, a[i].g, a[i].b, 255))) { s.accent = (int)i; ui::set_accent(s.accent); changed = true; }
                ImGui::PopStyleVar();
            }
            ui::quiet("Text size");
            const float sizes[] = {0.85f, 1.0f, 1.2f, 1.4f};
            int cur = 0;
            for (int i = 0; i < 4; ++i) if (std::abs(sizes[i] - s.text_scale) < std::abs(sizes[cur] - s.text_scale)) cur = i;
            int was = cur;
            ui::tabs("size", {"Small", "Normal", "Large", "Larger"}, &cur);
            if (cur != was) { s.text_scale = sizes[cur]; changed = true; }
            changed |= ui::toggle("24-hour clock", &s.hours24);
            if (ctx.device.has_brightness()) {
                ui::quiet("Brightness");
                float bw = (ImGui::GetContentRegionAvail().x - 90) / 2;
                int before = s.brightness;
                if (ImGui::Button("-##b", {bw, 0})) s.brightness = std::max(5, s.brightness - 10);
                ImGui::SameLine(); ImGui::Text("%3d%%", s.brightness); ImGui::SameLine();
                if (ImGui::Button("+##b", {bw, 0})) s.brightness = std::min(100, s.brightness + 10);
                if (before != s.brightness) { ctx.device.set_brightness(s.brightness); changed = true; }
            }
            if (ImGui::Button("Reset Start screen tiles", {-1, 44})) { ctx.reset_start(); ctx.status("Start screen reset"); }

            ui::heading("Sound and power");
            changed |= ui::toggle("Quiet hours (alarms still ring)", &s.quiet_hours);
            changed |= ui::toggle("Battery saver", &s.battery_saver);

            ui::heading("Keyboard");
            int k = (int)s.keyboard;
            ui::tabs("kb", {"Automatic", "Always", "Never"}, &k);
            if (k != (int)s.keyboard) { s.keyboard = (core::KeyboardMode)k; changed = true; }

            ui::heading("Lock screen");
            const int times[] = {30, 120, 600, 0};
            int t = 1;
            for (int i = 0; i < 4; ++i) if (times[i] == s.lock_after_seconds) t = i;
            int t0 = t;
            ui::quiet("Lock when not used for");
            ui::tabs("lock", {"30 sec", "2 min", "10 min", "Never"}, &t);
            if (t != t0) { s.lock_after_seconds = times[t]; changed = true; }
            pin();

            ui::heading("Web");
            ui::quiet("Home page");
            ui::field("##home", "bswm://start", &s.home_page);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            ui::quiet("Search address (your words are added at the end)");
            ui::field("##search", "https://", &s.search_prefix);
            changed |= ImGui::IsItemDeactivatedAfterEdit();

            ui::heading("About");
            ui::quiet("BriansSoftwareWindowsMobile " BSWM_VERSION "\nCopyright (C) 2026 Brian Croner / Brians Software\nGNU AGPL-3.0-or-later, with no warranty.");
            if (ImGui::Button("Source code", {-1, 44})) ctx.open("bswm-browser", "https://github.com/bcroner/BriansSoftwareWindowsMobile");
        }
        ui::end_scroll();
        if (changed && !s.save()) error_ = "Could not save settings";
    }

private:
    void pin() {
        auto& s = ctx.settings;
        const auto flags = ImGuiInputTextFlags_Password | ImGuiInputTextFlags_CharsDecimal;
        ui::quiet(s.has_pin() ? "A PIN is set." : "No PIN. Anyone can unlock this phone.");
        if (s.has_pin()) ui::field("##old", "Current PIN", &old_, -1, flags);
        ui::field("##pin", "New PIN, 4 to 12 digits", &pin_, -1, flags);
        auto allowed = [&] { bool ok = s.check_pin(old_); if (!ok) message_ = "The current PIN is not right"; return ok; };
        if (ui::primary_button(s.has_pin() ? "Change PIN" : "Set PIN", {-1, 44})) {
            bool digits = std::all_of(pin_.begin(), pin_.end(), [](unsigned char c) { return std::isdigit(c); });
            if (pin_.size() < 4 || pin_.size() > 12 || !digits) message_ = "Use 4 to 12 digits";
            else if (allowed()) { s.set_pin(pin_); message_ = s.save() ? "PIN saved" : "Could not save the PIN"; pin_.clear(); old_.clear(); }
        }
        if (s.has_pin() && ImGui::Button("Remove PIN", {-1, 44}) && allowed()) { s.clear_pin(); s.save(); message_ = "PIN removed"; old_.clear(); }
        if (!message_.empty()) ui::quiet(message_);
    }
    std::string pin_, old_, message_, error_;
};

} // namespace

std::unique_ptr<App> make_settings(AppContext& c) { return std::make_unique<SettingsApp>(c); }

} // namespace bswm::apps
