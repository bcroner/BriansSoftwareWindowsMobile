// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/text.hpp"

#include <cctype>
#include <cstdio>

namespace bswm::core {

void append_utf8(std::string& out, unsigned cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) cp = 0xFFFD;
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 63)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
}

std::string sanitize_utf8(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        unsigned char c = (unsigned char)in[i];
        if (c < 0x80) { if (c) out += (char)c; ++i; continue; }
        int n = (c >= 0xC2 && c < 0xE0) ? 1 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : 0;
        unsigned cp = n == 1 ? c & 31 : n == 2 ? c & 15 : c & 7;
        bool ok = n > 0 && i + (size_t)n < in.size();
        for (int k = 1; ok && k <= n; ++k) {
            unsigned char d = (unsigned char)in[i + (size_t)k];
            if ((d & 0xC0) != 0x80) ok = false;
            cp = (cp << 6) | (d & 63);
        }
        if (ok && ((n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) || cp > 0x10FFFF)) ok = false;
        if (ok) { append_utf8(out, cp); i += (size_t)n + 1; }
        else { append_utf8(out, 0xFFFD); ++i; }
    }
    return out;
}

void pop_utf8(std::string& s) {
    while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace((unsigned char)s.front())) s.remove_prefix(1);
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.remove_suffix(1);
    return std::string(s);
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t e = s.find(sep, start);
        out.emplace_back(s.substr(start, e == std::string_view::npos ? e : e - start));
        if (e == std::string_view::npos) return out;
        start = e + 1;
    }
}

bool starts_with(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
bool ends_with(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(s.size() - p.size()) == p; }

std::string url_encode(std::string_view s) {
    std::string out;
    for (char c : s) {
        if (std::isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') out += c;
        else { char b[4]; std::snprintf(b, sizeof b, "%%%02X", (unsigned char)c); out += b; }
    }
    return out;
}

std::string normalize_phone_number(std::string_view s) {
    std::string out;
    for (char c : trim(s)) {
        if (std::isdigit((unsigned char)c) || c == '*' || c == '#') out += c;
        else if (c == '+' && out.empty()) out += c;
        else if (c == ' ' || c == '-' || c == '(' || c == ')' || c == '.') continue;
        else return "";
    }
    return out == "+" ? "" : out;
}

std::string preview(std::string_view s, size_t max_bytes) {
    std::string out(s.substr(0, s.find('\n')));
    if (out.size() <= max_bytes) return out;
    out.resize(max_bytes);
    pop_utf8(out);
    return out + "...";
}

} // namespace bswm::core
