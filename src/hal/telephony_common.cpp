// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/text.hpp"
#include "hal/telephony_hal.hpp"

#include <algorithm>
#include <chrono>

namespace bswm::hal {

const char* tech_name(RadioTech t) {
    switch (t) {
        case RadioTech::GSM: return "2G";
        case RadioTech::UMTS: return "3G";
        case RadioTech::LTE: return "LTE";
        case RadioTech::NR_5G: return "5G";
        default: return "";
    }
}

namespace {
double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
} // namespace

SignalStatus SimulatedTelephonyHAL::query_signal() {
    std::lock_guard<std::mutex> l(m_);
    SignalStatus s;
    s.simulated = s.modem_present = s.sim_present = true;
    s.wwan_enabled = s.registered = wwan_;
    s.bars = wwan_ ? 4 : 0;
    s.tech = wwan_ ? RadioTech::NR_5G : RadioTech::None;
    s.carrier_name = "Simulated";
    s.wifi_available = true;
    s.wifi_enabled = s.wifi_connected = wifi_;
    s.wifi_ssid = wifi_ ? "Simulated Wi-Fi" : "";
    s.bluetooth_available = true;
    s.bluetooth_enabled = bt_;
    return s;
}

std::vector<CallInfo> SimulatedTelephonyHAL::calls() {
    std::lock_guard<std::mutex> l(m_);
    for (size_t i = 0; i < calls_.size(); ++i) {
        if (calls_[i].incoming || calls_[i].state == CallState::Ended) continue;
        double age = seconds() - started_[i];
        calls_[i].state = age < 1 ? CallState::Dialing : age < 3 ? CallState::Ringing : CallState::Active;
    }
    auto out = calls_;
    for (size_t i = calls_.size(); i-- > 0;) if (calls_[i].state == CallState::Ended) { calls_.erase(calls_.begin() + (long)i); started_.erase(started_.begin() + (long)i); }
    return out;
}

Result SimulatedTelephonyHAL::dial(const std::string& number) {
    std::lock_guard<std::mutex> l(m_);
    std::string n = core::normalize_phone_number(number);
    if (n.empty()) return {false, "That is not a phone number"};
    if (!wwan_) return {false, "Cellular is off"};
    calls_.push_back({"sim-call-" + std::to_string(next_++), n, false, CallState::Dialing});
    started_.push_back(seconds());
    return {true, ""};
}

void SimulatedTelephonyHAL::ring(const std::string& number) {
    std::lock_guard<std::mutex> l(m_);
    calls_.push_back({"sim-call-" + std::to_string(next_++), number, true, CallState::Ringing});
    started_.push_back(seconds());
}

Result SimulatedTelephonyHAL::accept(const std::string& id) {
    std::lock_guard<std::mutex> l(m_);
    for (auto& c : calls_) if (c.id == id) { c.state = CallState::Active; return {true, ""}; }
    return {false, "The call has ended"};
}

Result SimulatedTelephonyHAL::hang_up(const std::string& id) {
    std::lock_guard<std::mutex> l(m_);
    for (auto& c : calls_) if (c.id == id) { c.state = CallState::Ended; return {true, ""}; }
    return {false, "The call has ended"};
}

Result SimulatedTelephonyHAL::send_sms(const std::string& to, const std::string& body) {
    std::lock_guard<std::mutex> l(m_);
    std::string n = core::normalize_phone_number(to);
    if (n.empty()) return {false, "That is not a phone number"};
    if (!wwan_) return {false, "Cellular is off"};
    inbox_.push_back({"sim-sms-" + std::to_string(next_++), n, "[Simulated reply] " + body, ""});
    return {true, ""};
}

std::vector<ReceivedSms> SimulatedTelephonyHAL::received_sms() { std::lock_guard<std::mutex> l(m_); return inbox_; }

Result SimulatedTelephonyHAL::delete_sms(const std::string& id) {
    std::lock_guard<std::mutex> l(m_);
    inbox_.erase(std::remove_if(inbox_.begin(), inbox_.end(), [&](const ReceivedSms& s) { return s.id == id; }), inbox_.end());
    return {true, ""};
}

Result SimulatedTelephonyHAL::set_wifi_enabled(bool e) { std::lock_guard<std::mutex> l(m_); wifi_ = e; return {true, ""}; }
Result SimulatedTelephonyHAL::set_wwan_enabled(bool e) { std::lock_guard<std::mutex> l(m_); wwan_ = e; return {true, ""}; }
Result SimulatedTelephonyHAL::set_bluetooth_enabled(bool e) { std::lock_guard<std::mutex> l(m_); bt_ = e; return {true, ""}; }

} // namespace bswm::hal
