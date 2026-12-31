// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace bswm::core {

// Small JSON value used for every settings and data file the shell writes.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(int v) : type_(Type::Number), num_(v) {}
    Json(long long v) : type_(Type::Number), num_((double)v) {}
    Json(std::string v) : type_(Type::String), str_(std::move(v)) {}
    Json(const char* v) : type_(Type::String), str_(v) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }
    static std::optional<Json> parse(const std::string& text);
    [[nodiscard]] std::string dump(int indent = 0) const;

    [[nodiscard]] Type type() const noexcept { return type_; }
    [[nodiscard]] bool is_object() const noexcept { return type_ == Type::Object; }
    [[nodiscard]] bool is_array() const noexcept { return type_ == Type::Array; }

    Json& set(const std::string& key, Json value);
    void push(Json value) { type_ = Type::Array; items_.push_back(std::move(value)); }

    [[nodiscard]] const Json* find(const std::string& key) const;
    [[nodiscard]] const std::vector<Json>& items() const noexcept { return items_; }

    [[nodiscard]] std::string as_string(const std::string& fallback = "") const { return type_ == Type::String ? str_ : fallback; }
    [[nodiscard]] double as_number(double fallback = 0) const { return type_ == Type::Number ? num_ : fallback; }
    [[nodiscard]] bool as_bool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }

    [[nodiscard]] std::string str(const std::string& key, const std::string& fallback = "") const { auto* v = find(key); return v ? v->as_string(fallback) : fallback; }
    [[nodiscard]] double num(const std::string& key, double fallback = 0) const { auto* v = find(key); return v ? v->as_number(fallback) : fallback; }
    // Like num(), but safe to use as an int whatever the file contains.
    [[nodiscard]] int integer(const std::string& key, int lo, int hi, int fallback) const;
    [[nodiscard]] bool flag(const std::string& key, bool fallback = false) const { auto* v = find(key); return v ? v->as_bool(fallback) : fallback; }

private:
    void write(std::string& out, int indent, int depth) const;

    Type type_{Type::Null};
    bool bool_{false};
    double num_{0};
    std::string str_;
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

} // namespace bswm::core
