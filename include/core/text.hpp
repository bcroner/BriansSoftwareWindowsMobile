// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace bswm::core {

void append_utf8(std::string& out, unsigned codepoint);
// Replaces anything that is not valid UTF-8, so text from the network is safe to draw.
std::string sanitize_utf8(std::string_view in);
// Removes the last whole character, not just the last byte.
void pop_utf8(std::string& s);
std::string trim(std::string_view s);
std::string lower(std::string_view s);
std::vector<std::string> split(std::string_view s, char sep);
bool starts_with(std::string_view s, std::string_view prefix);
bool ends_with(std::string_view s, std::string_view suffix);
std::string url_encode(std::string_view s);
// Keeps digits and * # with an optional leading +. Empty when the input is not a phone number.
std::string normalize_phone_number(std::string_view s);
// First line only, shortened to fit a tile or a notification.
std::string preview(std::string_view s, size_t max_bytes = 80);

} // namespace bswm::core
