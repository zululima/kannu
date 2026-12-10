#pragma once

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// The little JSON the voice room's events need: kannu_core has no JSON library, and these events
// come from other devices, so the reader takes any valid JSON and refuses the rest.
namespace kannu::json {

struct Value;
using Array = std::vector<Value>;
// In the order written. The last of two equal keys wins, as in Swift's JSONDecoder.
using Object = std::vector<std::pair<std::string, Value>>;

struct Value {
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data;

    const Value* member(const std::string& key) const;
    const std::string* string() const { return std::get_if<std::string>(&data); }
    const double* number() const { return std::get_if<double>(&data); }
    const Object* object() const { return std::get_if<Object>(&data); }
    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
};

// Nil for text that is not one JSON value.
std::optional<Value> parse(const std::string& text);

// The text in quotes, escaped as Swift's JSONEncoder does with slashes left as they are.
std::string quoted(const std::string& text);

}  // namespace kannu::json
