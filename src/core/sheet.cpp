// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/sheet.hpp"
#include "core/expression.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace bswm::core {

void Sheet::set(int col, int row, const std::string& raw) {
    if (col < 0 || row < 0 || col >= kMaxCols || row >= kMaxRows) return;
    if (raw.empty()) cells_.erase({row, col}); else cells_[{row, col}] = raw;
    cache_.clear();
}

std::string Sheet::raw(int col, int row) const {
    auto it = cells_.find({row, col});
    return it == cells_.end() ? "" : it->second;
}

bool Sheet::parse_ref(const std::string& ref, int& col, int& row) {
    if (ref.size() < 2 || ref.size() > 5 || !std::isalpha((unsigned char)ref[0])) return false;
    if (!std::all_of(ref.begin() + 1, ref.end(), [](unsigned char c) { return std::isdigit(c); })) return false;
    col = std::toupper((unsigned char)ref[0]) - 'A';
    row = std::atoi(ref.c_str() + 1) - 1;
    return row >= 0 && row < kMaxRows;
}

Sheet::Value Sheet::eval(int col, int row) const {
    std::pair<int, int> key{row, col};
    if (auto hit = cache_.find(key); hit != cache_.end()) return hit->second;
    Value v;
    std::string r = raw(col, row);
    if (r.empty()) return v;
    if (r[0] != '=') {
        std::string t = trim(r);
        char* end = nullptr;
        double n = std::strtod(t.c_str(), &end);
        bool numeric = !t.empty() && *end == '\0' && std::isfinite(n) && t.find_first_of("xXnN") == std::string::npos;
        v.number = numeric;
        v.n = numeric ? n : 0;
        v.text = r;
    } else if (visiting_.count(key) || visiting_.size() > 400) {
        // Not cached: only the cell being computed knows whether the loop is real.
        v.error = true;
        v.text = visiting_.count(key) ? "#Circular reference" : "#Too many steps";
        return v;
    } else {
        visiting_.insert(key);
        auto lookup = [this](const std::string& ref, std::vector<double>& out, std::string& error) {
            auto parts = split(ref, ':');
            int c0, r0, c1, r1;
            if (!parse_ref(parts[0], c0, r0)) { error = "Unknown name " + parts[0]; return false; }
            bool range = parts.size() == 2;
            if (!range) { c1 = c0; r1 = r0; }
            else if (!parse_ref(parts[1], c1, r1)) { error = "Unknown name " + parts[1]; return false; }
            if (c0 > c1) std::swap(c0, c1);
            if (r0 > r1) std::swap(r0, r1);
            for (int y = r0; y <= r1; ++y) for (int x = c0; x <= c1; ++x) {
                Value cv = eval(x, y);
                if (cv.error) { error = cv.text.substr(1); return false; }
                if (cv.number) out.push_back(cv.n);
                else if (!range && !cv.text.empty()) { error = name(x, y) + " is text"; return false; }
            }
            return true;
        };
        EvalResult res = evaluate(r.substr(1), lookup);
        visiting_.erase(key);
        v.number = res.ok;
        v.error = !res.ok;
        v.n = res.value;
        v.text = res.ok ? format_number(res.value) : "#" + res.error;
    }
    cache_[key] = v;
    return v;
}

std::string Sheet::display(int col, int row) const {
    // Work through the sheet from the top once, so long running totals stay shallow.
    if (cache_.empty()) for (const auto& c : cells_) eval(c.first.second, c.first.first);
    return eval(col, row).text;
}

std::string Sheet::to_csv() const {
    int max_row = -1;
    for (const auto& c : cells_) max_row = std::max(max_row, c.first.first);
    std::string out;
    for (int r = 0; r <= max_row; ++r) {
        int last = -1;
        for (int c = 0; c < kMaxCols; ++c) if (cells_.count({r, c})) last = c;
        for (int c = 0; c <= last; ++c) {
            if (c) out += ',';
            std::string v = raw(c, r);
            if (v.find_first_of(",\"\n\r") != std::string::npos) {
                out += '"';
                for (char ch : v) { if (ch == '"') out += '"'; out += ch; }
                out += '"';
            } else out += v;
        }
        out += '\n';
    }
    return out;
}

bool Sheet::from_csv(const std::string& text) {
    clear();
    int row = 0, col = 0;
    bool quoted = false, fits = true;
    std::string cell;
    auto put = [&] {
        if (!cell.empty()) { if (col >= kMaxCols || row >= kMaxRows) fits = false; else cells_[{row, col}] = sanitize_utf8(cell); }
        cell.clear();
    };
    size_t i = starts_with(text, "\xEF\xBB\xBF") ? 3 : 0;
    for (; i < text.size(); ++i) {
        char c = text[i];
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; ++i; }
            else if (c == '"') quoted = false;
            else cell += c;
        } else if (c == '"' && cell.empty()) quoted = true;
        else if (c == ',') { put(); ++col; }
        else if (c == '\n') { put(); ++row; col = 0; }
        else if (c != '\r') cell += c;
    }
    put();
    return fits;
}

} // namespace bswm::core
