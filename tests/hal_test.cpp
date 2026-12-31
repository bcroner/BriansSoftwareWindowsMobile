// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

// Talks to tests/mock_phone.cpp over a private D-Bus. Run through hal_test.sh.
#include "check.hpp"
#include "hal/radio_service.hpp"

#include <chrono>
#include <functional>
#include <systemd/sd-bus.h>
#include <thread>

using namespace bswm::hal;

static sd_bus* bus;
static std::string probe(const char* name) {
    sd_bus_message* m = nullptr;
    const char* s = "";
    std::string out;
    if (sd_bus_get_property(bus, "org.freedesktop.ModemManager1", "/test", "test.Phone", name, nullptr, &m, "s") >= 0 && sd_bus_message_read(m, "s", &s) >= 0) out = s;
    sd_bus_message_unref(m);
    return out;
}
static bool wait_for(RadioService& r, const std::function<bool()>& ok) {
    for (int i = 0; i < 800; ++i) { r.drain(); if (ok()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    return false;
}

int main() {
    CHECK(sd_bus_open_system(&bus) >= 0);
    RadioService r;
    CHECK(wait_for(r, [&] { return r.status().modem_present; }));
    const auto& s = r.status();
    CHECK(s.sim_present && s.registered && !s.simulated && s.wwan_enabled);
    CHECK_EQ(s.carrier_name, "Mock Mobile");
    CHECK_EQ((int)s.bars, 3);
    CHECK(s.tech == RadioTech::LTE);
    CHECK(s.wifi_available && s.wifi_enabled && s.wifi_connected);
    CHECK_EQ(s.wifi_ssid, "Home Wi-Fi");
    CHECK(s.bluetooth_available && !s.bluetooth_enabled);

    // A call out, with a menu tone, then hung up
    r.dial("+1 (555) 010-0100");
    CHECK(wait_for(r, [&] { return !r.calls().empty() && r.calls()[0].state == CallState::Active; }));
    if (!r.calls().empty()) {
        CHECK_EQ(r.calls()[0].number, "+15550100100");
        CHECK(!r.calls()[0].incoming);
        r.dtmf(r.calls()[0].id, '5');
        CHECK(wait_for(r, [&] { return probe("Dtmf") == "5"; }));
        r.hang_up(r.calls()[0].id);
    }
    bool ended = false;
    CHECK(wait_for(r, [&] { for (auto& c : r.calls()) ended = ended || c.state == CallState::Ended; return ended; }));
    CHECK(wait_for(r, [&] { return r.calls().empty(); }));

    Result got{true, "unset"};
    auto reply = [&](const Result& x) { got = x; };
    r.dial("000000", reply);
    CHECK(wait_for(r, [&] { return got.error != "unset"; }));
    CHECK(!got.ok);
    CHECK_EQ(got.error, "Network refused the call");

    // A call in
    sd_bus_call_method(bus, "org.freedesktop.ModemManager1", "/test", "test.Phone", "Ring", nullptr, nullptr, "s", "+15550199");
    CHECK(wait_for(r, [&] { return !r.calls().empty(); }));
    if (!r.calls().empty()) {
        CHECK(r.calls()[0].incoming && r.calls()[0].state == CallState::Ringing);
        r.accept(r.calls()[0].id);
        CHECK(wait_for(r, [&] { return !r.calls().empty() && r.calls()[0].state == CallState::Active; }));
        r.hang_up(r.calls()[0].id);
        CHECK(wait_for(r, [&] { return r.calls().empty(); }));
    }

    // Texts keep their punctuation, and nothing reaches a shell
    got = {false, ""};
    r.send_sms("5550100", "It's 5 o'clock; \"$(reboot)\" \xE2\x82\xAC!", reply);
    CHECK(wait_for(r, [&] { return got.ok; }));
    CHECK_EQ(probe("Sent"), "5550100|It's 5 o'clock; \"$(reboot)\" \xE2\x82\xAC!");
    sd_bus_call_method(bus, "org.freedesktop.ModemManager1", "/test", "test.Phone", "Text", nullptr, nullptr, "ss", "+15550199", "Hi there");
    std::vector<ReceivedSms> in;
    CHECK(wait_for(r, [&] { for (auto& t : r.take_received()) in.push_back(t); return !in.empty(); }));
    CHECK_EQ(in.size(), (size_t)1); // the half-arrived one waits
    if (!in.empty()) { CHECK_EQ(in[0].text, "Hi there"); r.forget_sms(in[0].id); }
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    r.drain();
    CHECK(r.take_received().empty());

    r.set_wifi(false);
    r.set_bluetooth(true);
    r.set_cellular(false);
    CHECK(wait_for(r, [&] { return !r.status().wifi_enabled && r.status().bluetooth_enabled && !r.status().wwan_enabled; }));
    CHECK_EQ(r.status().carrier_name, "Cellular off");
    sd_bus_unref(bus);
    return REPORT("hal");
}
