// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "hal/device.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace fs = std::filesystem;

namespace bswm::hal {

namespace {
std::string line(const fs::path& p) { std::ifstream in(p); std::string s; std::getline(in, s); return s; }
bool put(const fs::path& p, long v) { std::ofstream out(p); out << v; out.flush(); return out.good(); }
} // namespace

Device::Device(fs::path sys) : sys_(std::move(sys)) {
    std::error_code ec;
    for (const auto& d : fs::directory_iterator(sys_ / "class/leds", ec)) {
        std::string n = d.path().filename().string();
        if (n.find("flash") != std::string::npos || n.find("torch") != std::string::npos) flash_ = d.path();
    }
    for (const auto& d : fs::directory_iterator(sys_ / "class/backlight", ec)) backlight_ = d.path();
}

std::optional<Battery> Device::battery() const {
    std::error_code ec;
    for (const auto& d : fs::directory_iterator(sys_ / "class/power_supply", ec)) {
        // "Device" scope is a mouse or a headset, not this machine.
        if (line(d.path() / "type") != "Battery" || line(d.path() / "scope") == "Device") continue;
        std::string cap = line(d.path() / "capacity"), st = line(d.path() / "status");
        if (cap.empty()) continue;
        return Battery{std::clamp(std::atoi(cap.c_str()), 0, 100), st == "Charging" || st == "Full"};
    }
    return std::nullopt;
}

bool Device::set_flashlight(bool on) {
    if (flash_.empty()) return false;
    return put(flash_ / "brightness", on ? std::max(1L, std::atol(line(flash_ / "max_brightness").c_str())) : 0);
}

bool Device::set_brightness(int percent) {
    if (backlight_.empty()) return false;
    long max = std::atol(line(backlight_ / "max_brightness").c_str());
    return max > 0 && put(backlight_ / "brightness", std::max(1L, max * std::clamp(percent, 5, 100) / 100));
}

bool Device::set_screen(bool on) { return !backlight_.empty() && put(backlight_ / "bl_power", on ? 0 : 4); }

} // namespace bswm::hal
