// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>

namespace bswm::core {

std::string sha256(const std::string& data); // 32 raw bytes
std::string to_hex(const std::string& bytes);
// PBKDF2-HMAC-SHA256, first 32 bytes, as hex. Used for the lock-screen PIN.
std::string pbkdf2_hex(const std::string& secret, const std::string& salt, int iterations);
std::string random_hex(int bytes);
bool constant_time_equal(const std::string& a, const std::string& b);

} // namespace bswm::core
