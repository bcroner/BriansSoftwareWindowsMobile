// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace bswm::core {

enum class KeyboardMode { Auto, Always, Never };

struct Settings {
    int accent{0};              // index into ui::accents()
    bool hours24{false};
    float text_scale{1.0f};     // 0.85 to 1.4
    int brightness{80};
    bool quiet_hours{false};    // silences everything except alarms
    bool battery_saver{false};
    int lock_after_seconds{120}; // 0 = never
    KeyboardMode keyboard{KeyboardMode::Auto};
    int pin_failures{0};         // kept on disk so a restart does not reset the wait
    long long pin_blocked_until{0};
    std::string home_page{"bswm://start"};
    std::string search_prefix{"https://html.duckduckgo.com/html/?q="};

    [[nodiscard]] bool has_pin() const noexcept { return !pin_hash_.empty(); }
    void set_pin(const std::string& pin);
    void clear_pin() { pin_hash_.clear(); pin_salt_.clear(); }
    [[nodiscard]] bool check_pin(const std::string& pin) const;

    void load(const std::filesystem::path& path);
    bool save() const;

private:
    std::filesystem::path path_;
    std::string pin_hash_, pin_salt_;
    int pin_rounds_{0};
};

} // namespace bswm::core
