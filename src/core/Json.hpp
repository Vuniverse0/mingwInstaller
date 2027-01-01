#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// Small strict JSON reader: enough for the GitHub API, throws Error(BadResponse) on bad input.
struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    std::string text;                                  ///< string value, or raw number / bool
    std::vector<Json> items;                           ///< array
    std::vector<std::pair<std::string, Json>> members; ///< object

    static Json parse(std::string_view source);

    const Json* find(std::string_view key) const;
    std::string string(std::string_view key) const;          ///< "" when absent or not a string
    unsigned long long number(std::string_view key) const;   ///< 0 when absent or not a number
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }
};
