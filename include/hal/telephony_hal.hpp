// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software
#pragma once
#include <cstdint>
#include <string>

namespace bswm::hal {
enum class RadioTech : uint8_t { None, GSM, LTE, NR_5G };
struct SignalStatus { bool sim_present{false}; uint8_t bars{0}; RadioTech tech{RadioTech::None}; std::string carrier_name{"No Service"}; };
class TelephonyHAL {
public:
    virtual ~TelephonyHAL() = default;
    [[nodiscard]] virtual SignalStatus query_signal() const = 0;
    virtual bool dial(const std::string& number) = 0;
    virtual bool send_sms(const std::string& recipient, const std::string& body) = 0;
};
} // namespace bswm::hal
