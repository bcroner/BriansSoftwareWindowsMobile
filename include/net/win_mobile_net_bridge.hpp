// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "bs_net.h"

#include <string>

namespace bswm::net {

// Runs BriansSoftwareNet over a Linux TAP device, giving the phone its own
// user-space ARP/DHCP/DNS/TCP stack. It speaks plain http on port 80 only, so
// https always goes through libcurl.
class BriansNet {
public:
    // Opens an existing or new TAP interface. Not available outside Linux.
    static bool open_tap(const std::string& interface_name, std::string& error);
    // Uses any network card; tests pass a pretend one.
    static void start(const bs_net_nic_ops_t& card);
    [[nodiscard]] static bool running();
    [[nodiscard]] static std::string address();

    struct Page { bool ok{false}; int status{0}; std::string type, location, body, error; };
    static Page get(const std::string& url);
};

} // namespace bswm::net
