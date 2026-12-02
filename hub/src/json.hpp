#pragma once
// Small JSON value type: enough for the hub API. Not a general-purpose library.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mitty {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : type_(Type::Bool), bool_(b) {}
    Json(int n) : type_(Type::Number), num_(n) {}
    Json(int64_t n) : type_(Type::Number), num_(static_cast<double>(n)) {}
    Json(double n) : type_(Type::Number), num_(n) {}
    Json(const char* s) : type_(Type::String), str_(s) {}
    Json(std::string s) : type_(Type::String), str_(std::move(s)) {}

    static Json object() { Json j; j.type_ = Type::Object; return j; }
    static Json array() { Json j; j.type_ = Type::Array; return j; }

    Type type() const { return type_; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }
    bool isString() const { return type_ == Type::String; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNull() const { return type_ == Type::Null; }

    Json& set(const std::string& key, Json value);
    Json& push(Json value);

    const Json* get(const std::string& key) const;
    std::optional<std::string> getString(const std::string& key) const;
    std::optional<double> getNumber(const std::string& key) const;
    std::optional<bool> getBool(const std::string& key) const;

    const std::string& asString() const { return str_; }
    double asNumber() const { return num_; }
    bool asBool() const { return bool_; }
    const std::vector<Json>& items() const { return arr_; }
    const std::vector<std::pair<std::string, Json>>& members() const { return obj_; }

    std::string dump() const;

    // Returns nullopt on any syntax error, trailing data, or nesting deeper than 32.
    static std::optional<Json> parse(const std::string& text);

private:
    void dumpTo(std::string& out) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<std::pair<std::string, Json>> obj_;
    friend class JsonParser;
};

}  // namespace mitty
