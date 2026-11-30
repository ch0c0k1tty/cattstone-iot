#include "json.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace mitty {

Json& Json::set(const std::string& key, Json value) {
    if (type_ != Type::Object) { *this = Json::object(); }
    for (auto& kv : obj_) {
        if (kv.first == key) { kv.second = std::move(value); return *this; }
    }
    obj_.emplace_back(key, std::move(value));
    return *this;
}

Json& Json::push(Json value) {
    if (type_ != Type::Array) { *this = Json::array(); }
    arr_.push_back(std::move(value));
    return *this;
}

const Json* Json::get(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    for (const auto& kv : obj_) if (kv.first == key) return &kv.second;
    return nullptr;
}

std::optional<std::string> Json::getString(const std::string& key) const {
    const Json* j = get(key);
    if (!j || !j->isString()) return std::nullopt;
    return j->str_;
}

std::optional<double> Json::getNumber(const std::string& key) const {
    const Json* j = get(key);
    if (!j || !j->isNumber()) return std::nullopt;
    return j->num_;
}

std::optional<bool> Json::getBool(const std::string& key) const {
    const Json* j = get(key);
    if (!j || !j->isBool()) return std::nullopt;
    return j->bool_;
}

static void escapeTo(const std::string& s, std::string& out) {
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
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}

void Json::dumpTo(std::string& out) const {
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            if (!std::isfinite(num_)) { out += "null"; break; }
            char buf[40];
            if (num_ == std::floor(num_) && std::fabs(num_) < 1e15) {
                std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(num_));
            } else {
                std::snprintf(buf, sizeof buf, "%.10g", num_);
            }
            out += buf;
            break;
        }
        case Type::String: escapeTo(str_, out); break;
        case Type::Array: {
            out += '[';
            bool first = true;
            for (const auto& v : arr_) { if (!first) out += ','; first = false; v.dumpTo(out); }
            out += ']';
            break;
        }
        case Type::Object: {
            out += '{';
            bool first = true;
            for (const auto& kv : obj_) {
                if (!first) out += ',';
                first = false;
                escapeTo(kv.first, out);
                out += ':';
                kv.second.dumpTo(out);
            }
            out += '}';
            break;
        }
    }
}

std::string Json::dump() const { std::string out; dumpTo(out); return out; }

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}

    std::optional<Json> run() {
        auto v = value(0);
        if (!v) return std::nullopt;
        skip();
        if (pos_ != s_.size()) return std::nullopt;
        return v;
    }

private:
    const std::string& s_;
    size_t pos_ = 0;

    void skip() { while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_; }
    bool eat(char c) { skip(); if (pos_ < s_.size() && s_[pos_] == c) { ++pos_; return true; } return false; }
    bool literal(const char* lit) {
        size_t n = std::char_traits<char>::length(lit);
        if (s_.compare(pos_, n, lit) == 0) { pos_ += n; return true; }
        return false;
    }

    std::optional<Json> value(int depth) {
        if (depth > 32) return std::nullopt;
        skip();
        if (pos_ >= s_.size()) return std::nullopt;
        char c = s_[pos_];
        if (c == '{') return object(depth);
        if (c == '[') return array(depth);
        if (c == '"') { auto s = str(); if (!s) return std::nullopt; return Json(*s); }
        if (literal("true")) return Json(true);
        if (literal("false")) return Json(false);
        if (literal("null")) return Json(nullptr);
        return number();
    }

    std::optional<Json> number() {
        const char* start = s_.c_str() + pos_;
        if (!(*start == '-' || std::isdigit(static_cast<unsigned char>(*start)))) return std::nullopt;
        char* end = nullptr;
        double d = std::strtod(start, &end);
        if (end == start || !std::isfinite(d)) return std::nullopt;
        pos_ += static_cast<size_t>(end - start);
        return Json(d);
    }

    std::optional<std::string> str() {
        if (!eat('"')) return std::nullopt;
        std::string out;
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20) return std::nullopt;
            if (c != '\\') { out += c; continue; }
            if (pos_ >= s_.size()) return std::nullopt;
            char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    if (pos_ + 4 > s_.size()) return std::nullopt;
                    unsigned cp = 0;
                    for (int i = 0; i < 4; ++i) {
                        char h = s_[pos_++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                        else return std::nullopt;
                    }
                    if (cp < 0x80) {
                        out += static_cast<char>(cp);
                    } else if (cp < 0x800) {
                        out += static_cast<char>(0xC0 | (cp >> 6));
                        out += static_cast<char>(0x80 | (cp & 0x3F));
                    } else {
                        out += static_cast<char>(0xE0 | (cp >> 12));
                        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (cp & 0x3F));
                    }
                    break;
                }
                default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    std::optional<Json> array(int depth) {
        eat('[');
        Json arr = Json::array();
        if (eat(']')) return arr;
        while (true) {
            auto v = value(depth + 1);
            if (!v) return std::nullopt;
            arr.push(std::move(*v));
            if (eat(',')) continue;
            if (eat(']')) return arr;
            return std::nullopt;
        }
    }

    std::optional<Json> object(int depth) {
        eat('{');
        Json obj = Json::object();
        if (eat('}')) return obj;
        while (true) {
            skip();
            auto k = str();
            if (!k) return std::nullopt;
            if (!eat(':')) return std::nullopt;
            auto v = value(depth + 1);
            if (!v) return std::nullopt;
            obj.set(*k, std::move(*v));
            if (eat(',')) continue;
            if (eat('}')) return obj;
            return std::nullopt;
        }
    }
};

std::optional<Json> Json::parse(const std::string& text) {
    JsonParser p(text);
    return p.run();
}

}  // namespace mitty
