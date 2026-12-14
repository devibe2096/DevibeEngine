#include "devibe/scene/picking.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace devibe::scene {

Ray rayFromScreen(const OrbitCamera& camera, float aspect, glm::vec2 ndc) {
  const glm::mat4 inv = glm::inverse(camera.projection(aspect) * camera.view());
  glm::vec4 nearP = inv * glm::vec4(ndc, -1.0f, 1.0f);
  glm::vec4 farP = inv * glm::vec4(ndc, 1.0f, 1.0f);
  nearP /= nearP.w;
  farP /= farP.w;
  return Ray{glm::vec3(nearP), glm::normalize(glm::vec3(farP - nearP))};
}

glm::vec2 pixelToNdc(glm::vec2 pixel, glm::vec2 windowSize) {
  if (windowSize.x <= 0.0f || windowSize.y <= 0.0f) return glm::vec2{0.0f};
  return {pixel.x / windowSize.x * 2.0f - 1.0f, 1.0f - pixel.y / windowSize.y * 2.0f};
}

std::optional<glm::vec3> intersectGround(const Ray& ray, float height) {
  if (std::abs(ray.direction.y) < 1e-6f) return std::nullopt;
  const float t = (height - ray.origin.y) / ray.direction.y;
  if (t < 0.0f) return std::nullopt;
  return ray.origin + ray.direction * t;
}

std::optional<float> intersectBox(const Ray& ray, const glm::mat4& model, glm::vec3 boxMin,
                                  glm::vec3 boxMax) {
  // Move the ray into the box's own space; t stays the same distance along the world ray.
  const glm::mat4 inv = glm::inverse(model);
  const glm::vec3 o = glm::vec3(inv * glm::vec4(ray.origin, 1.0f));
  const glm::vec3 d = glm::vec3(inv * glm::vec4(ray.direction, 0.0f));
  float tMin = 0.0f;
  float tMax = 1e30f;
  for (int axis = 0; axis < 3; ++axis) {
    if (std::abs(d[axis]) < 1e-9f) {
      if (o[axis] < boxMin[axis] || o[axis] > boxMax[axis]) return std::nullopt;
      continue;
    }
    float t1 = (boxMin[axis] - o[axis]) / d[axis];
    float t2 = (boxMax[axis] - o[axis]) / d[axis];
    if (t1 > t2) std::swap(t1, t2);
    tMin = std::max(tMin, t1);
    tMax = std::min(tMax, t2);
    if (tMin > tMax) return std::nullopt;
  }
  return tMin;
}

float snapToGrid(float value, float step) {
  if (step <= 0.0f) return value;
  return std::round(value / step) * step;
}

}  // namespace devibe::scene
