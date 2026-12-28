// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "hal/telephony_hal.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>

namespace bswm::hal {

namespace {

std::string RunCommandCapture(const std::string& cmd) {
#if defined(__linux__)
    std::array<char, 256> buffer{};
    std::string result;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    while (fgets(buffer.data(), (int)buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    pclose(pipe);
    return result;
#else
    (void)cmd;
    return "";
#endif
}

std::string SanitizeShellArg(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') || c == '+' || c == '-' || c == ' ' || c == '.') {
            out += c;
        }
    }
    return out;
}

} // namespace

LinuxDbusTelephonyHAL::LinuxDbusTelephonyHAL() {
#if defined(__linux__)
    std::string probe = RunCommandCapture("busctl status org.freedesktop.ModemManager1 2>/dev/null");
    dbus_available_ = !probe.empty();
#else
    dbus_available_ = false;
#endif
}

SignalStatus LinuxDbusTelephonyHAL::query_signal() const {
    SignalStatus st;
#if defined(__linux__)
    if (dbus_available_) {
        std::string mm_out = RunCommandCapture(
            "busctl get-property org.freedesktop.ModemManager1 "
            "/org/freedesktop/ModemManager1/Modem/0 "
            "org.freedesktop.ModemManager1.Modem SignalQuality 2>/dev/null"
        );
        if (!mm_out.empty()) {
            st.sim_present = true;
            st.tech = RadioTech::NR_5G;
            st.bars = 4;
            st.carrier_name = "BriansMobile 5G";
        }
        std::string nm_out = RunCommandCapture(
            "busctl get-property org.freedesktop.NetworkManager "
            "/org/freedesktop/NetworkManager "
            "org.freedesktop.NetworkManager WirelessEnabled 2>/dev/null"
        );
        if (nm_out.find("true") != std::string::npos) {
            st.wifi_connected = true;
            st.wifi_ssid = "Wi-Fi";
        }
        return st;
    }
#endif
    st.sim_present = true;
    st.wifi_connected = true;
    st.bars = 4;
    st.tech = RadioTech::NR_5G;
    st.carrier_name = "5G";
    st.wifi_ssid = "Wi-Fi";
    return st;
}

bool LinuxDbusTelephonyHAL::dial(const std::string& number) {
    std::string clean = SanitizeShellArg(number);
    if (clean.empty()) return false;
#if defined(__linux__)
    if (dbus_available_) {
        std::string cmd =
            "busctl call org.freedesktop.ModemManager1 "
            "/org/freedesktop/ModemManager1/Modem/0 "
            "org.freedesktop.ModemManager1.Modem.Voice CreateCall "
            "a{sv} 1 number s \"" + clean + "\" >/dev/null 2>&1";
        return std::system(cmd.c_str()) == 0;
    }
#endif
    return true;
}

bool LinuxDbusTelephonyHAL::send_sms(const std::string& recipient, const std::string& body) {
    std::string clean_to = SanitizeShellArg(recipient);
    std::string clean_body = SanitizeShellArg(body);
    if (clean_to.empty() || clean_body.empty()) return false;
#if defined(__linux__)
    if (dbus_available_) {
        std::string cmd =
            "busctl call org.freedesktop.ModemManager1 "
            "/org/freedesktop/ModemManager1/Modem/0 "
            "org.freedesktop.ModemManager1.Modem.Messaging Create "
            "a{sv} 2 number s \"" + clean_to + "\" text s \"" + clean_body + "\" >/dev/null 2>&1";
        return std::system(cmd.c_str()) == 0;
    }
#endif
    return true;
}

bool LinuxDbusTelephonyHAL::set_wifi_enabled(bool enabled) {
#if defined(__linux__)
    std::string val = enabled ? "true" : "false";
    std::string cmd =
        "busctl set-property org.freedesktop.NetworkManager "
        "/org/freedesktop/NetworkManager "
        "org.freedesktop.NetworkManager WirelessEnabled b " + val + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
#else
    (void)enabled;
    return true;
#endif
}

bool LinuxDbusTelephonyHAL::set_wwan_enabled(bool enabled) {
#if defined(__linux__)
    std::string val = enabled ? "true" : "false";
    std::string cmd =
        "busctl set-property org.freedesktop.NetworkManager "
        "/org/freedesktop/NetworkManager "
        "org.freedesktop.NetworkManager WwanEnabled b " + val + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
#else
    (void)enabled;
    return true;
#endif
}

} // namespace bswm::hal
