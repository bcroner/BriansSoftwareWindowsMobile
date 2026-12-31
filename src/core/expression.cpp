// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/expression.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>

namespace bswm::core {

namespace {

struct Eval {
    const std::string& s;
    const CellLookup& cells;
    size_t p{0};
    int depth{0};
    std::string err{};

    bool fail(const std::string& m) { if (err.empty()) err = m; return false; }
    void ws() { while (p < s.size() && std::isspace((unsigned char)s[p])) ++p; }
    bool eat(const char* t) {
        ws();
        size_t n = std::char_traits<char>::length(t);
        if (s.compare(p, n, t) != 0) return false;
        p += n;
        return true;
    }

    bool compare(double& v) {
        if (++depth > 100) return fail("Too deeply nested");
        if (!sum(v)) return false;
        double r = 0;
        int op = eat("<=") ? 1 : eat(">=") ? 2 : eat("<>") ? 3 : eat("<") ? 4 : eat(">") ? 5 : eat("=") ? 6 : 0;
        if (op) {
            if (!sum(r)) return false;
            v = op == 1 ? v <= r : op == 2 ? v >= r : op == 3 ? v != r : op == 4 ? v < r : op == 5 ? v > r : v == r;
        }
        --depth;
        return true;
    }
    bool sum(double& v) {
        if (!product(v)) return false;
        while (true) {
            double r = 0;
            if (eat("+")) { if (!product(r)) return false; v += r; }
            else if (eat("-")) { if (!product(r)) return false; v -= r; }
            else return true;
        }
    }
    bool product(double& v) {
        if (!unary(v)) return false;
        while (true) {
            double r = 0;
            if (eat("*") || eat("×")) { if (!unary(r)) return false; v *= r; }
            else if (eat("/") || eat("÷")) {
                if (!unary(r)) return false;
                if (r == 0) return fail("Cannot divide by zero");
                v /= r;
            } else return true;
        }
    }
    bool unary(double& v) {
        if (++depth > 100) return fail("Too deeply nested");
        bool ok;
        if (eat("-")) { ok = unary(v); v = -v; }
        else if (eat("+")) ok = unary(v);
        else ok = power(v);
        --depth;
        return ok;
    }
    bool power(double& v) {
        if (!primary(v)) return false;
        while (eat("%")) v /= 100;
        if (eat("^")) {
            double r = 0;
            if (!unary(r)) return false;
            v = std::pow(v, r);
        }
        return true;
    }
    bool args(std::vector<double>& out) {
        if (eat(")")) return true;
        while (true) {
            ws();
            size_t mark = p;
            std::string a = word(), b;
            if (!a.empty() && eat(":") && !(b = word()).empty()) {
                if (!lookup(a + ":" + b, out)) return false;
            } else {
                p = mark;
                double v = 0;
                if (!compare(v)) return false;
                out.push_back(v);
            }
            if (eat(")")) return true;
            if (!eat(",")) return fail("Missing )");
        }
    }
    std::string word() {
        ws();
        std::string w;
        while (p < s.size() && (std::isalnum((unsigned char)s[p]) || s[p] == '_')) w += (char)std::toupper((unsigned char)s[p++]);
        return w;
    }
    bool lookup(const std::string& ref, std::vector<double>& out) {
        std::string e;
        if (!cells) return fail("Unknown name " + ref);
        return cells(ref, out, e) || fail(e.empty() ? "Bad cell " + ref : e);
    }
    bool primary(double& v) {
        ws();
        if (p >= s.size()) return fail("Incomplete");
        if (eat("(")) return compare(v) && (eat(")") || fail("Missing )"));
        if (eat("π")) { v = M_PI; return true; }
        if (eat("√")) { if (!primary(v)) return false; if (v < 0) return fail("Invalid input"); v = std::sqrt(v); return true; }
        if (std::isdigit((unsigned char)s[p]) || s[p] == '.') {
            // Read digits by hand: strtod also accepts hexadecimal and "infinity".
            std::string n;
            while (p < s.size() && (std::isdigit((unsigned char)s[p]) || s[p] == '.')) n += s[p++];
            if (p < s.size() && (s[p] == 'e' || s[p] == 'E')) {
                size_t q = p + 1;
                if (q < s.size() && (s[q] == '+' || s[q] == '-')) ++q;
                if (q < s.size() && std::isdigit((unsigned char)s[q])) {
                    n.append(s, p, q - p);
                    p = q;
                    while (p < s.size() && std::isdigit((unsigned char)s[p])) n += s[p++];
                }
            }
            char* end = nullptr;
            v = std::strtod(n.c_str(), &end);
            return *end == '\0' || fail("Bad number " + n);
        }
        std::string w = word();
        if (w.empty()) return fail(std::string("Unexpected ") + s.substr(p, 1));
        if (!eat("(")) {
            if (w == "PI") { v = M_PI; return true; }
            if (w == "E") { v = M_E; return true; }
            std::vector<double> c;
            if (!lookup(w, c)) return false;
            v = c.empty() ? 0 : c[0];
            return true;
        }
        std::vector<double> a;
        if (!args(a)) return false;
        return call(w, a, v);
    }
    bool call(const std::string& f, const std::vector<double>& a, double& v) {
        double total = std::accumulate(a.begin(), a.end(), 0.0);
        if (f == "SUM") { v = total; return true; }
        if (f == "COUNT") { v = (double)a.size(); return true; }
        if (a.empty()) return fail(f + " needs a value");
        if (f == "AVERAGE" || f == "AVG") { v = total / (double)a.size(); return true; }
        if (f == "MIN") { v = *std::min_element(a.begin(), a.end()); return true; }
        if (f == "MAX") { v = *std::max_element(a.begin(), a.end()); return true; }
        if (f == "IF") { if (a.size() != 3) return fail("IF needs 3 values"); v = a[0] != 0 ? a[1] : a[2]; return true; }
        if (f == "ROUND") { double m = std::pow(10.0, a.size() > 1 ? a[1] : 0); v = std::round(a[0] * m) / m; return true; }
        if (f == "MOD") { if (a.size() != 2 || a[1] == 0) return fail("MOD needs 2 values"); v = a[0] - a[1] * std::floor(a[0] / a[1]); return true; }
        if (a.size() != 1) return fail(f + " takes one value");
        double x = a[0];
        if (f == "SQRT") { if (x < 0) return fail("Invalid input"); v = std::sqrt(x); }
        else if (f == "SIN") v = std::sin(x);
        else if (f == "COS") v = std::cos(x);
        else if (f == "TAN") v = std::tan(x);
        else if (f == "LN" || f == "LOG") { if (x <= 0) return fail("Invalid input"); v = f == "LN" ? std::log(x) : std::log10(x); }
        else if (f == "ABS") v = std::abs(x);
        else if (f == "INT") v = std::floor(x);
        else return fail("Unknown function " + f);
        return true;
    }
};

} // namespace

EvalResult evaluate(const std::string& expression, const CellLookup& cells) {
    Eval e{expression, cells};
    EvalResult r;
    if (e.compare(r.value)) {
        e.ws();
        if (e.p != expression.size()) e.fail("Unexpected " + expression.substr(e.p, 1));
        else if (!std::isfinite(r.value)) e.fail("Out of range");
    }
    r.ok = e.err.empty();
    r.error = e.err;
    return r;
}

std::string format_number(double v) {
    if (v == 0) return "0";
    char b[48];
    std::snprintf(b, sizeof b, "%.12g", v);
    return b;
}

} // namespace bswm::core
