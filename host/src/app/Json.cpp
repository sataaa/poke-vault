#include "Json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace pv::app {

namespace {

const Json& null_json() {
    static const Json n;
    return n;
}

const std::string& empty_string() {
    static const std::string s;
    return s;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

struct Parser {
    const std::string& s;
    size_t i = 0;
    std::string err;

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
    }
    bool fail(const char* what) {
        if (err.empty()) err = std::string(what) + " at offset " + std::to_string(i);
        return false;
    }
    bool hex4(uint32_t* out) {
        if (i + 4 > s.size()) return fail("short \\u escape");
        uint32_t v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
            else return fail("bad \\u escape");
        }
        *out = v;
        return true;
    }
    bool string(std::string* out) {
        if (i >= s.size() || s[i] != '"') return fail("expected string");
        i++;
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if ((unsigned char)c < 0x20) return fail("control character in string");
            if (c != '\\') {
                *out += c;
                continue;
            }
            if (i >= s.size()) break;
            char e = s[i++];
            switch (e) {
            case '"': *out += '"'; break;
            case '\\': *out += '\\'; break;
            case '/': *out += '/'; break;
            case 'b': *out += '\b'; break;
            case 'f': *out += '\f'; break;
            case 'n': *out += '\n'; break;
            case 'r': *out += '\r'; break;
            case 't': *out += '\t'; break;
            case 'u': {
                uint32_t cp;
                if (!hex4(&cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00) {
                    uint32_t lo;
                    if (i + 2 > s.size() || s[i] != '\\' || s[i + 1] != 'u') return fail("lone surrogate");
                    i += 2;
                    if (!hex4(&lo) || lo < 0xDC00 || lo > 0xDFFF) return fail("bad surrogate pair");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                append_utf8(*out, cp);
                break;
            }
            default: return fail("bad escape");
            }
        }
        return fail("unterminated string");
    }
    bool value(Json* out, int depth) {
        if (depth > 64) return fail("nesting too deep");
        ws();
        if (i >= s.size()) return fail("unexpected end");
        char c = s[i];
        if (c == '{') {
            i++;
            *out = Json::object();
            ws();
            if (i < s.size() && s[i] == '}') {
                i++;
                return true;
            }
            for (;;) {
                ws();
                std::string key;
                if (!string(&key)) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return fail("expected ':'");
                i++;
                Json v;
                if (!value(&v, depth + 1)) return false;
                out->set(key, std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                if (i < s.size() && s[i] == '}') {
                    i++;
                    return true;
                }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            i++;
            *out = Json::array();
            ws();
            if (i < s.size() && s[i] == ']') {
                i++;
                return true;
            }
            for (;;) {
                Json v;
                if (!value(&v, depth + 1)) return false;
                out->push_back(std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                if (i < s.size() && s[i] == ']') {
                    i++;
                    return true;
                }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            std::string str;
            if (!string(&str)) return false;
            *out = Json(std::move(str));
            return true;
        }
        if (s.compare(i, 4, "true") == 0) {
            i += 4;
            *out = Json(true);
            return true;
        }
        if (s.compare(i, 5, "false") == 0) {
            i += 5;
            *out = Json(false);
            return true;
        }
        if (s.compare(i, 4, "null") == 0) {
            i += 4;
            *out = Json();
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            size_t start = i;
            if (s[i] == '-') i++;
            while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' ||
                                    s[i] == '+' || s[i] == '-'))
                i++;
            std::string num = s.substr(start, i - start);
            char* end = nullptr;
            double d = strtod(num.c_str(), &end);
            if (!end || *end != '\0') return fail("bad number");
            *out = Json(d);
            return true;
        }
        return fail("unexpected character");
    }
};

void dump_string(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            } else {
                out += (char)c;
            }
        }
    }
    out += '"';
}

} // namespace

const std::string& Json::as_string() const { return m_type == Type::String ? m_str : empty_string(); }

size_t Json::size() const {
    if (m_type == Type::Array) return m_arr.size();
    if (m_type == Type::Object) return m_obj.size();
    return 0;
}

const Json& Json::operator[](size_t i) const {
    if (m_type != Type::Array || i >= m_arr.size()) return null_json();
    return m_arr[i];
}

void Json::push_back(Json v) {
    if (m_type != Type::Array) {
        *this = array();
    }
    m_arr.push_back(std::move(v));
}

bool Json::has(const std::string& key) const {
    if (m_type != Type::Object) return false;
    for (auto& kv : m_obj)
        if (kv.first == key) return true;
    return false;
}

const Json& Json::operator[](const std::string& key) const {
    if (m_type != Type::Object) return null_json();
    for (auto& kv : m_obj)
        if (kv.first == key) return kv.second;
    return null_json();
}

Json& Json::set(const std::string& key, Json v) {
    if (m_type != Type::Object) *this = object();
    for (auto& kv : m_obj)
        if (kv.first == key) {
            kv.second = std::move(v);
            return kv.second;
        }
    m_obj.emplace_back(key, std::move(v));
    return m_obj.back().second;
}

std::string Json::dump(int indent) const {
    std::string out;
    dump_to(out, indent, 0);
    out += '\n';
    return out;
}

void Json::dump_to(std::string& out, int indent, int depth) const {
    auto nl = [&](int d) {
        out += '\n';
        out.append((size_t)(indent * d), ' ');
    };
    switch (m_type) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += m_bool ? "true" : "false"; break;
    case Type::Number: {
        char buf[64];
        if (std::isfinite(m_num) && m_num == std::floor(m_num) && std::fabs(m_num) < 1e15)
            snprintf(buf, sizeof buf, "%lld", (long long)m_num);
        else if (std::isfinite(m_num))
            snprintf(buf, sizeof buf, "%.17g", m_num);
        else
            snprintf(buf, sizeof buf, "0");
        out += buf;
        break;
    }
    case Type::String: dump_string(out, m_str); break;
    case Type::Array:
        if (m_arr.empty()) {
            out += "[]";
            break;
        }
        out += '[';
        for (size_t i = 0; i < m_arr.size(); i++) {
            if (i) out += ',';
            nl(depth + 1);
            m_arr[i].dump_to(out, indent, depth + 1);
        }
        nl(depth);
        out += ']';
        break;
    case Type::Object:
        if (m_obj.empty()) {
            out += "{}";
            break;
        }
        out += '{';
        for (size_t i = 0; i < m_obj.size(); i++) {
            if (i) out += ',';
            nl(depth + 1);
            dump_string(out, m_obj[i].first);
            out += ": ";
            m_obj[i].second.dump_to(out, indent, depth + 1);
        }
        nl(depth);
        out += '}';
        break;
    }
}

Json Json::parse(const std::string& text, std::string* err) {
    Parser p{text};
    Json out;
    // Tolerate a UTF-8 byte order mark.
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        p.i = 3;
    if (!p.value(&out, 0)) {
        if (err) *err = p.err;
        return Json();
    }
    p.ws();
    if (p.i != text.size()) {
        if (err) *err = "trailing characters at offset " + std::to_string(p.i);
        return Json();
    }
    if (err) err->clear();
    return out;
}

} // namespace pv::app
