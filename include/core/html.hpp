// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <vector>

namespace bswm::core {

struct TextRun { std::string text; std::string href; };
struct HtmlBlock {
    enum class Kind { Paragraph, Heading, Item, Preformatted, Rule } kind{Kind::Paragraph};
    std::vector<TextRun> runs;
};
struct HtmlPage { std::string title; std::vector<HtmlBlock> blocks; };

// Reads a page as text, headings, lists and links. No scripts, styles or images.
HtmlPage parse_html(const std::string& html);
HtmlPage parse_plain(const std::string& text);
std::string decode_entities(const std::string& s);
std::string html_to_text(const std::string& html);
std::string resolve_url(const std::string& base, const std::string& href);
// Turns what was typed in the address bar into an address or a search.
std::string address_to_url(const std::string& typed, const std::string& search_prefix);

} // namespace bswm::core
