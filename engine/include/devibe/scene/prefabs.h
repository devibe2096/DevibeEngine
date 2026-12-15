#pragma once
// The catalogue of things that can be placed in a scene (the editor's palette).

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include <glm/glm.hpp>

#include "devibe/render/renderer.h"

namespace devibe::scene {

enum class PrefabKind : std::uint8_t {
  Player,     // the character the keyboard moves (exactly one per scene)
  Character,  // paper person (does not move yet)
  Tree,
  Cube,
  Plate,      // thin floor board (a flattened cube)
  Ramp,
  Cylinder,
  Sphere,
  Cone,
  DirtBlock,   // 1 m block whose soil look is drawn by the shader
  GrassBlock,  // same, with grass on top
  PostVolume,  // invisible box that changes the look of the picture (post process volume)
  DirectionalLight,  // the sun: parallel light from one direction
  PointLight,        // a bulb: light in every direction from a point
  SpotLight,         // a cone of light
  SkyLight,          // light from the whole sky (ambient)
  Count
};

// Volume: an invisible box (shown only while editing), nothing stands on it.
// Light: a light source (a small marker while editing, nothing in play).
enum class PrefabShape : std::uint8_t { Billboard, Box, Ramp, Cylinder, Sphere, Cone, Volume, Light };

struct PrefabInfo {
  PrefabKind kind;
  const char* id;        // saved in scene files; never rename
  const char* labelJa;
  const char* labelEn;
  PrefabShape shape;
  glm::vec3 defaultScale;
  glm::vec4 defaultColor;
  glm::vec2 billboardSize;  // base size in meters for Billboard shapes
  bool inPalette;           // shown in the editor palette
  render::SurfaceMaterial material = render::SurfaceMaterial::Texture;  // shader-made surface
};

std::span<const PrefabInfo> allPrefabs();
const PrefabInfo& prefabInfo(PrefabKind kind);
std::optional<PrefabKind> prefabFromId(std::string_view id);

inline bool isSolidShape(PrefabShape s) {
  return s != PrefabShape::Billboard && s != PrefabShape::Volume && s != PrefabShape::Light;
}
inline bool isRoundShape(PrefabShape s) {
  return s == PrefabShape::Cylinder || s == PrefabShape::Sphere || s == PrefabShape::Cone;
}

}  // namespace devibe::scene
