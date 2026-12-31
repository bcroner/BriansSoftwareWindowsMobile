// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace bswm::hal {

struct Battery { int percent{0}; bool charging{false}; };

// Battery, screen and flash through /sys. Each reports nothing where the
// machine has no such part. `sys` is replaced in tests.
class Device {
public:
    explicit Device(std::filesystem::path sys = "/sys");

    [[nodiscard]] std::optional<Battery> battery() const;
    [[nodiscard]] bool has_flashlight() const { return !flash_.empty(); }
    bool set_flashlight(bool on);
    [[nodiscard]] bool has_brightness() const { return !backlight_.empty(); }
    bool set_brightness(int percent); // never fully dark
    bool set_screen(bool on);          // the panel's backlight

private:
    std::filesystem::path sys_, flash_, backlight_;
};

} // namespace bswm::hal
