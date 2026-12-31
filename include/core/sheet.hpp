// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace bswm::core {

// Spreadsheet model: text, numbers and =formulas, saved as CSV.
class Sheet {
public:
    static constexpr int kMaxCols = 26;
    static constexpr int kMaxRows = 1000;

    void set(int col, int row, const std::string& raw);
    [[nodiscard]] std::string raw(int col, int row) const;
    // What the cell shows. Errors read "#" followed by the reason.
    [[nodiscard]] std::string display(int col, int row) const;

    [[nodiscard]] std::string to_csv() const;
    // False when the file has more rows or columns than the sheet can hold.
    bool from_csv(const std::string& text);
    void clear() { cells_.clear(); cache_.clear(); }

    static std::string name(int col, int row) { return std::string(1, (char)('A' + col)) + std::to_string(row + 1); }
    static bool parse_ref(const std::string& ref, int& col, int& row);

private:
    struct Value { bool number{false}; bool error{false}; double n{0}; std::string text; };
    Value eval(int col, int row) const;

    std::map<std::pair<int, int>, std::string> cells_; // (row, col)
    mutable std::map<std::pair<int, int>, Value> cache_;
    mutable std::set<std::pair<int, int>> visiting_;
};

} // namespace bswm::core
