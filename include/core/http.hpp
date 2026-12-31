// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <atomic>
#include <string>

namespace bswm::core {

struct HttpResponse {
    bool ok{false};      // a reply arrived, whatever its status
    long status{0};
    std::string url;     // after redirects
    std::string type;    // Content-Type
    std::string body;
    std::string error;
};

// http and https only. Blocks, so call it from Tasks.
HttpResponse http_get(const std::string& url, const std::atomic<bool>* cancel = nullptr, size_t max_bytes = 8u << 20);

const char* user_agent();
// Honors SSL_CERT_FILE, as the curl program does, for networks with their own CA.
void trust_custom_ca(void* curl);

} // namespace bswm::core
