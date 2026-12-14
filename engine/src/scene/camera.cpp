#include "devibe/scene/camera.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace devibe::scene {

glm::vec3 OrbitCamera::position() const {
  const float yaw = glm::radians(yawDeg);
  const float pitch = glm::radians(std::clamp(pitchDeg, -90.0f, 90.0f));
  const glm::vec3 offset{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                         std::cos(yaw) * std::cos(pitch)};
  return target + offset * distance;
}

glm::mat4 OrbitCamera::view() const {
  // Looking straight down (or up) the usual "up" is parallel to the view: use "forward on the
  // ground" as the screen's up instead, so the top view is not turned randomly.
  const glm::vec3 up = std::abs(pitchDeg) > 89.5f ? groundForward(yawDeg) : glm::vec3{0.0f, 1.0f, 0.0f};
  return glm::lookAt(position(), target, up);
}

glm::mat4 OrbitCamera::projection(float aspect) const {
  if (orthographic) {
    const float h = orthoHeight * 0.5f;
    const float w = h * aspect;
    return glm::ortho(-w, w, -h, h, nearPlane, farPlane);
  }
  return glm::perspective(glm::radians(fovDeg), aspect, nearPlane, farPlane);
}

glm::vec3 groundForward(float cameraYawDeg) {
  const float yaw = glm::radians(cameraYawDeg);
  return {-std::sin(yaw), 0.0f, -std::cos(yaw)};
}

glm::vec3 groundRight(float cameraYawDeg) {
  const float yaw = glm::radians(cameraYawDeg);
  return {std::cos(yaw), 0.0f, -std::sin(yaw)};
}

glm::vec3 moveDirectionFromInput(glm::vec2 axis, float cameraYawDeg) {
  if (glm::dot(axis, axis) < 1e-8f) return glm::vec3{0.0f};
  glm::vec3 dir = groundRight(cameraYawDeg) * axis.x + groundForward(cameraYawDeg) * axis.y;
  const float len = glm::length(dir);
  if (len > 1.0f) dir /= len;  // diagonal (both keys) must not be faster than straight
  return dir;
}

glm::mat4 billboardMatrix(glm::vec3 feet, glm::vec2 size, float cameraYawDeg, bool flipX) {
  glm::mat4 m = glm::translate(glm::mat4{1.0f}, feet);
  m = glm::rotate(m, glm::radians(cameraYawDeg), glm::vec3{0.0f, 1.0f, 0.0f});
  m = glm::scale(m, glm::vec3{flipX ? -size.x : size.x, size.y, 1.0f});
  return m;
}

}  // namespace devibe::scene
