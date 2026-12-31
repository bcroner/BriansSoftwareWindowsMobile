// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace bswm::core {

struct EvalResult {
    bool ok{false};
    double value{0};
    std::string error;
};

// Arithmetic shared by the Calculator and BriansSheets.
// Operators: + - * / ^ and a trailing %, comparisons, parentheses.
// `cells` looks up "B3" or "A1:B3"; leave it empty where there are no cells.
using CellLookup = std::function<bool(const std::string& ref, std::vector<double>& out, std::string& error)>;
EvalResult evaluate(const std::string& expression, const CellLookup& cells = {});

std::string format_number(double value);

} // namespace bswm::core
