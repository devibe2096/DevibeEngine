#pragma once
// Lights placed in a scene, like Unreal's: Directional (the sun), Point, Spot and Sky light.
// With none placed, the scene keeps its built-in sun and sky.

#include <cstdint>

#include <glm/glm.hpp>

#include "devibe/core/ecs.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/prefabs.h"

namespace devibe::scene {

enum class LightType : std::uint8_t { Directional, Point, Spot, Sky };

struct Light {
  LightType type = LightType::Point;
  glm::vec3 color{1.0f};
  float intensity = 1.0f;
  float range = 8.0f;          // point / spot: meters the light reaches
  float pitchDeg = -50.0f;     // directional / spot: how far it points down (-90 straight down)
  float innerDeg = 20.0f;      // spot: full brightness inside this angle from the middle
  float outerDeg = 35.0f;      // spot: dark outside this angle
  glm::vec3 groundColor{0.55f, 0.50f, 0.45f};  // sky: light coming up from the ground
  // directional: shadows of the sun (see render::SceneLights)
  bool castShadows = false;
  float shadowStrength = 0.85f;
  float shadowDistance = 30.0f;
  float shadowSoftness = 1.0f;

  bool operator==(const Light&) const = default;
};

// The light type of a light prefab kind (Point for anything else).
LightType lightTypeOf(PrefabKind kind);

// The default light of each placeable light object.
Light defaultLight(LightType type);

// Which way a directional or spot light shines (unit vector), from the object's yaw and the light's pitch.
glm::vec3 lightDirection(float yawDeg, float pitchDeg);

// Every light in the scene, ready for the renderer (the nearest local lights to `focus` first
// when there are more than the renderer can take).
render::SceneLights collectLights(ecs::Registry& registry, glm::vec3 focus);

}  // namespace devibe::scene
