// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <ctime>
#include <string>
#include <vector>

namespace bswm::core {

struct Alarm {
    int hour{7}, minute{0};
    unsigned days{0};       // bit 0 = Sunday; 0 = rings once
    bool enabled{true};
    std::string label{"Alarm"};
};

// The next time an alarm rings after `after`, or 0 when it is off.
std::time_t next_ring(const Alarm& alarm, std::time_t after);
std::string format_duration(double seconds, bool tenths = false);
std::string format_clock(std::time_t t, bool hours24);
std::string describe_days(unsigned days);

} // namespace bswm::core
