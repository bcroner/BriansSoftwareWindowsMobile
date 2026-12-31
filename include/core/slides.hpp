// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <vector>

namespace bswm::core {

struct Slide { std::string title; std::vector<std::string> lines; };

// A deck is a Markdown file: "# Title", "- point", and --- between slides.
std::vector<Slide> parse_deck(const std::string& markdown);

} // namespace bswm::core
