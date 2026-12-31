// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/settings.hpp"
#include "core/sha256.hpp"
#include "core/storage.hpp"

#include <algorithm>

namespace bswm::core {

void Settings::set_pin(const std::string& pin) {
    pin_rounds_ = 60000;
    pin_salt_ = random_hex(16);
    pin_hash_ = pbkdf2_hex(pin, pin_salt_, pin_rounds_);
}

bool Settings::check_pin(const std::string& pin) const {
    return !has_pin() || constant_time_equal(pbkdf2_hex(pin, pin_salt_, pin_rounds_), pin_hash_);
}

void Settings::load(const std::filesystem::path& path) {
    path_ = path;
    auto j = load_json(path);
    if (!j) return;
    accent = j->integer("accent", 0, 100, accent);
    hours24 = j->flag("hours24", hours24);
    text_scale = (float)std::clamp(j->num("text_scale", text_scale), 0.85, 1.4);
    brightness = j->integer("brightness", 5, 100, brightness);
    quiet_hours = j->flag("quiet_hours");
    battery_saver = j->flag("battery_saver");
    lock_after_seconds = j->integer("lock_after_seconds", 0, 3600, lock_after_seconds);
    keyboard = (KeyboardMode)j->integer("keyboard", 0, 2, 0);
    home_page = j->str("home_page", home_page);
    search_prefix = j->str("search_prefix", search_prefix);
    pin_failures = j->integer("pin_failures", 0, 1000, 0);
    pin_blocked_until = (long long)j->num("pin_blocked_until");
    pin_hash_ = j->str("pin_hash");
    pin_salt_ = j->str("pin_salt");
    pin_rounds_ = j->integer("pin_rounds", 1, 10000000, 60000);
}

bool Settings::save() const {
    if (path_.empty()) return false;
    Json j = Json::object();
    j.set("accent", accent).set("hours24", hours24).set("text_scale", (double)text_scale).set("brightness", brightness)
        .set("quiet_hours", quiet_hours).set("battery_saver", battery_saver).set("lock_after_seconds", lock_after_seconds)
        .set("keyboard", (int)keyboard).set("home_page", home_page).set("search_prefix", search_prefix)
        .set("pin_failures", pin_failures).set("pin_blocked_until", pin_blocked_until).set("pin_hash", pin_hash_).set("pin_salt", pin_salt_).set("pin_rounds", pin_rounds_);
    return save_json(path_, j);
}

} // namespace bswm::core
