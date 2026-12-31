// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/slides.hpp"
#include "core/text.hpp"

namespace bswm::core {

std::vector<Slide> parse_deck(const std::string& md) {
    std::vector<Slide> deck(1);
    for (auto& raw : split(md, '\n')) {
        std::string l = trim(raw);
        if (l == "---") { deck.emplace_back(); continue; }
        if (l.empty()) continue;
        Slide& s = deck.back();
        if (l[0] == '#' && s.title.empty()) s.title = trim(l.substr(l.find_first_not_of('#') == std::string::npos ? l.size() : l.find_first_not_of('#')));
        else if (starts_with(l, "- ") || starts_with(l, "* ")) s.lines.push_back("• " + trim(l.substr(2)));
        else s.lines.push_back(l);
    }
    return deck;
}

} // namespace bswm::core
