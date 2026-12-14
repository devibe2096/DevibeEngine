#pragma once
// Oblique top-down ("looking down at an angle") camera that orbits a target on the ground.
//
// World convention: Y is up, the ground is the XZ plane.
// yawDeg   = which side we look from (0 = camera sits on +Z looking toward -Z)
// pitchDeg = how steeply we look down (90 = straight down, 0 = level, -90 = from below)

#include <glm/glm.hpp>

namespace devibe::scene {

struct OrbitCamera {
  glm::vec3 target{0.0f};
  float yawDeg = 45.0f;
  float pitchDeg = 50.0f;
  float distance = 11.0f;
  float fovDeg = 40.0f;
  bool orthographic = false;
  float orthoHeight = 12.0f;  // visible world height when orthographic
  float nearPlane = 0.1f;
  float farPlane = 300.0f;

  glm::vec3 position() const;
  glm::mat4 view() const;
  glm::mat4 projection(float aspect) const;
};

// Directions on the ground that match the screen: "forward" = up on screen, "right" = right on screen.
glm::vec3 groundForward(float cameraYawDeg);
glm::vec3 groundRight(float cameraYawDeg);

// Turns a key axis (x: left/right, y: down/up, each -1..1) into a world move direction on the
// ground, relative to the camera. Length is at most 1, so diagonal movement is not faster.
glm::vec3 moveDirectionFromInput(glm::vec2 axis, float cameraYawDeg);

// Model matrix for an upright "paper" quad standing at `feet`, turned to face the camera.
// The quad mesh spans x -0.5..0.5, y 0..1.
glm::mat4 billboardMatrix(glm::vec3 feet, glm::vec2 size, float cameraYawDeg, bool flipX);

}  // namespace devibe::scene
