#pragma once
// A property value of a node (like Godot's Variant, but only the kinds the inspector can edit).

#include <cstdint>
#include <string>
#include <variant>

#include <glm/glm.hpp>

namespace devibe::nodes {

enum class ValueType : std::uint8_t { Bool, Int, Float, String, Vec2, Vec3, Color };

// The order matches ValueType.
using Value = std::variant<bool, int, float, std::string, glm::vec2, glm::vec3, glm::vec4>;

inline ValueType typeOf(const Value& v) { return static_cast<ValueType>(v.index()); }

const char* valueTypeName(ValueType t);  // "bool", "int", "float", "string", "vec2", "vec3", "color"

// Converts between kinds where it makes sense (int <-> float, vec3 -> vec2 ...).
// Returns false when it does not (then `out` is the default of `to`).
bool convertValue(const Value& in, ValueType to, Value& out);
Value defaultValue(ValueType t);

}  // namespace devibe::nodes
