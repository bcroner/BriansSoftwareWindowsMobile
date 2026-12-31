// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/json.hpp"
#include "core/text.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bswm::core {

namespace {

struct Parser {
    const std::string& s;
    size_t p{0};
    static constexpr int kMaxDepth = 64;

    void ws() { while (p < s.size() && std::strchr(" \t\r\n", s[p]) && s[p]) ++p; }
    bool lit(const char* w) {
        size_t n = std::strlen(w);
        if (s.compare(p, n, w) != 0) return false;
        p += n;
        return true;
    }
    bool hex4(unsigned& out) {
        if (p + 4 > s.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[p++];
            int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (v < 0) return false;
            out = out * 16 + (unsigned)v;
        }
        return true;
    }
    bool string(std::string& out) {
        if (p >= s.size() || s[p] != '"') return false;
        ++p;
        while (p < s.size()) {
            char c = s[p++];
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (p >= s.size()) return false;
            switch (char e = s[p++]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = 0;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && s.compare(p, 2, "\\u") == 0) {
                        size_t mark = p;
                        p += 2;
                        unsigned lo = 0;
                        if (!hex4(lo)) return false;
                        if (lo >= 0xDC00 && lo < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else p = mark;
                    }
                    append_utf8(out, cp);
                    break;
                }
                case '"': case '\\': case '/': out += e; break;
                default: return false;
            }
        }
        return false;
    }
    bool value(Json& out, int depth) {
        if (depth > kMaxDepth) return false;
        ws();
        if (p >= s.size()) return false;
        char c = s[p];
        if (c == '{') {
            ++p;
            out = Json::object();
            ws();
            if (p < s.size() && s[p] == '}') { ++p; return true; }
            while (true) {
                ws();
                std::string key;
                if (!string(key)) return false;
                ws();
                if (p >= s.size() || s[p++] != ':') return false;
                Json v;
                if (!value(v, depth + 1)) return false;
                out.set(key, std::move(v));
                ws();
                if (p >= s.size()) return false;
                char d = s[p++];
                if (d == '}') return true;
                if (d != ',') return false;
            }
        }
        if (c == '[') {
            ++p;
            out = Json::array();
            ws();
            if (p < s.size() && s[p] == ']') { ++p; return true; }
            while (true) {
                Json v;
                if (!value(v, depth + 1)) return false;
                out.push(std::move(v));
                ws();
                if (p >= s.size()) return false;
                char d = s[p++];
                if (d == ']') return true;
                if (d != ',') return false;
            }
        }
        if (c == '"') { std::string v; if (!string(v)) return false; out = Json(std::move(v)); return true; }
        if (lit("true")) { out = Json(true); return true; }
        if (lit("false")) { out = Json(false); return true; }
        if (lit("null")) { out = Json(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            char* end = nullptr;
            double v = std::strtod(s.c_str() + p, &end);
            if (end == s.c_str() + p || !std::isfinite(v)) return false;
            p = (size_t)(end - s.c_str());
            out = Json(v);
            return true;
        }
        return false;
    }
};

void write_string(std::string& out, const std::string& s) {
    out += '"';
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if ((unsigned char)c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof b, "\\u%04x", c);
                    out += b;
                } else {
                    out += c;
                }
        }
    }
    out += '"';
}

} // namespace

std::optional<Json> Json::parse(const std::string& text) {
    Parser ps{text};
    Json out;
    if (!ps.value(out, 0)) return std::nullopt;
    ps.ws();
    if (ps.p != text.size()) return std::nullopt;
    return out;
}

Json& Json::set(const std::string& key, Json value) {
    type_ = Type::Object;
    for (auto& m : members_) {
        if (m.first == key) { m.second = std::move(value); return *this; }
    }
    members_.emplace_back(key, std::move(value));
    return *this;
}

const Json* Json::find(const std::string& key) const {
    for (const auto& m : members_) if (m.first == key) return &m.second;
    return nullptr;
}

int Json::integer(const std::string& key, int lo, int hi, int fallback) const {
    double v = num(key, fallback);
    return v < lo ? lo : v > hi ? hi : (int)v;
}

void Json::write(std::string& out, int indent, int depth) const {
    auto newline = [&](int d) { if (indent) { out += '\n'; out.append((size_t)(indent * d), ' '); } };
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            char b[40];
            if (num_ == std::floor(num_) && std::abs(num_) < 1e15) std::snprintf(b, sizeof b, "%.0f", num_);
            else std::snprintf(b, sizeof b, "%.17g", num_);
            out += b;
            break;
        }
        case Type::String: write_string(out, str_); break;
        case Type::Array:
            out += '[';
            for (size_t i = 0; i < items_.size(); ++i) { if (i) out += ','; newline(depth + 1); items_[i].write(out, indent, depth + 1); }
            if (!items_.empty()) newline(depth);
            out += ']';
            break;
        case Type::Object:
            out += '{';
            for (size_t i = 0; i < members_.size(); ++i) {
                if (i) out += ',';
                newline(depth + 1);
                write_string(out, members_[i].first);
                out += indent ? ": " : ":";
                members_[i].second.write(out, indent, depth + 1);
            }
            if (!members_.empty()) newline(depth);
            out += '}';
            break;
    }
}

std::string Json::dump(int indent) const { std::string out; write(out, indent, 0); return out; }

} // namespace bswm::core
