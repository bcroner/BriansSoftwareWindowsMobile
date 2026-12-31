// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/clock.hpp"

#include <algorithm>
#include <cstdio>

namespace bswm::core {

std::time_t next_ring(const Alarm& a, std::time_t after) {
    if (!a.enabled) return 0;
    std::tm base{};
    localtime_r(&after, &base);
    for (int d = 0; d <= 8; ++d) {
        std::tm t = base;
        t.tm_mday += d;
        t.tm_hour = a.hour;
        t.tm_min = a.minute;
        t.tm_sec = 0;
        t.tm_isdst = -1; // let the clock change apply
        std::time_t r = std::mktime(&t);
        if (r > after && (a.days == 0 || (a.days >> t.tm_wday & 1))) return r;
    }
    return 0;
}

std::string format_duration(double s, bool tenths) {
    s = std::max(0.0, s);
    long total = (long)s;
    char b[48];
    if (total >= 3600) std::snprintf(b, sizeof b, "%ld:%02ld:%02ld", total / 3600, total / 60 % 60, total % 60);
    else std::snprintf(b, sizeof b, "%02ld:%02ld", total / 60, total % 60);
    std::string out = b;
    if (tenths) out += "." + std::to_string((long)(s * 10) % 10);
    return out;
}

std::string format_clock(std::time_t t, bool h24) {
    std::tm tm{};
    localtime_r(&t, &tm);
    char b[16];
    std::strftime(b, sizeof b, h24 ? "%H:%M" : "%I:%M %p", &tm);
    return !h24 && b[0] == '0' ? b + 1 : b;
}

std::string describe_days(unsigned d) {
    if (d == 0) return "Once";
    if (d == 0x7F) return "Every day";
    if (d == 0x3E) return "Weekdays";
    if (d == 0x41) return "Weekends";
    static const char* n[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    std::string out;
    for (int i = 0; i < 7; ++i) if (d >> i & 1) out += (out.empty() ? "" : " ") + std::string(n[i]);
    return out;
}

} // namespace bswm::core
