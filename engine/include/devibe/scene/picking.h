#pragma once
// Turning a mouse position into a ray in the world, and finding what it touches.

#include <optional>

#include <glm/glm.hpp>

#include "devibe/scene/camera.h"

namespace devibe::scene {

struct Ray {
  glm::vec3 origin{0.0f};
  glm::vec3 direction{0.0f, 0.0f, -1.0f};  // length 1
};

// ndc: mouse position in -1..1 (x right, y up). Works for perspective and orthographic.
Ray rayFromScreen(const OrbitCamera& camera, float aspect, glm::vec2 ndc);

// Window pixels (0,0 = top left) -> -1..1
glm::vec2 pixelToNdc(glm::vec2 pixel, glm::vec2 windowSize);

// Where the ray meets the flat plane y = height (only in front of the ray).
std::optional<glm::vec3> intersectGround(const Ray& ray, float height = 0.0f);

// Ray against an axis-aligned box given in the local space of `model`.
// Returns the distance along the ray to the first hit.
std::optional<float> intersectBox(const Ray& ray, const glm::mat4& model, glm::vec3 boxMin,
                                  glm::vec3 boxMax);

// Rounds to the nearest multiple of `step` (step <= 0: unchanged).
float snapToGrid(float value, float step);

}  // namespace devibe::scene
