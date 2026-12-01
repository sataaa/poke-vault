// Minimal UTF-8 JSON value, parser and pretty printer for the host's own
// files (games.json, config.json, library.json). Objects keep key order.
#pragma once

#include <climits>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pv::app {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : m_type(Type::Bool), m_bool(b) {}
    Json(int n) : m_type(Type::Number), m_num(n) {}
    Json(int64_t n) : m_type(Type::Number), m_num((double)n) {}
    Json(double n) : m_type(Type::Number), m_num(n) {}
    Json(const char* s) : m_type(Type::String), m_str(s) {}
    Json(std::string s) : m_type(Type::String), m_str(std::move(s)) {}

    static Json array() {
        Json j;
        j.m_type = Type::Array;
        return j;
    }
    static Json object() {
        Json j;
        j.m_type = Type::Object;
        return j;
    }

    Type type() const { return m_type; }
    bool is_null() const { return m_type == Type::Null; }
    bool is_bool() const { return m_type == Type::Bool; }
    bool is_number() const { return m_type == Type::Number; }
    bool is_string() const { return m_type == Type::String; }
    bool is_array() const { return m_type == Type::Array; }
    bool is_object() const { return m_type == Type::Object; }

    bool as_bool(bool def = false) const { return m_type == Type::Bool ? m_bool : def; }
    double as_number(double def = 0) const { return m_type == Type::Number ? m_num : def; }
    // `def` unless the value is a finite number within int range.
    int as_int(int def = 0) const {
        if (m_type != Type::Number || !std::isfinite(m_num) || m_num < (double)INT_MIN || m_num > (double)INT_MAX)
            return def;
        return (int)m_num;
    }
    const std::string& as_string() const;
    std::string as_string(const std::string& def) const { return m_type == Type::String ? m_str : def; }

    // Arrays
    size_t size() const;
    const Json& operator[](size_t i) const;
    void push_back(Json v);
    const std::vector<Json>& items() const { return m_arr; }

    // Objects
    bool has(const std::string& key) const;
    const Json& operator[](const std::string& key) const; // null value if missing
    Json& set(const std::string& key, Json v);
    const std::vector<std::pair<std::string, Json>>& members() const { return m_obj; }

    std::string dump(int indent = 2) const;
    static Json parse(const std::string& text, std::string* err = nullptr);

private:
    void dump_to(std::string& out, int indent, int depth) const;

    Type m_type = Type::Null;
    bool m_bool = false;
    double m_num = 0;
    std::string m_str;
    std::vector<Json> m_arr;
    std::vector<std::pair<std::string, Json>> m_obj;
};

} // namespace pv::app
