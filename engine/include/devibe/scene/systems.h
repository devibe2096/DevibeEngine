#pragma once
#include <glm/glm.hpp>

#include "devibe/core/ecs.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/camera.h"

namespace devibe::scene {

struct MoveInput {
  glm::vec2 axis{0.0f};  // x: right(+)/left(-), y: up(+)/down(-) on screen
  bool run = false;
};

// Digital keys -> axis. Opposite keys cancel out.
glm::vec2 moveAxisFromKeys(bool up, bool down, bool left, bool right);

// Sets Velocity of every PlayerControl entity from the input, relative to the camera.
void playerControlSystem(ecs::Registry& registry, const MoveInput& input, float cameraYawDeg);

// position += velocity * dt, kept inside a square area of +-boundsHalfExtent.
void movementSystem(ecs::Registry& registry, float dt, float boundsHalfExtent);

// Mirrors billboards that walk left on screen, and advances the walking hop.
void billboardAnimationSystem(ecs::Registry& registry, float cameraYawDeg, float dt);

// Exponential smoothing toward `goal`; sharpness ~ how fast (higher = snappier).
glm::vec3 smoothFollow(glm::vec3 current, glm::vec3 goal, float sharpness, float dt);

struct SceneMeshes {
  render::MeshHandle billboardQuad;  // x -0.5..0.5, y 0..1
  render::MeshHandle groundQuad;     // XZ unit quad centered at origin
};

// Sends everything visible to the renderer.
void renderSceneSystem(ecs::Registry& registry, render::Renderer& renderer,
                       const OrbitCamera& camera, const SceneMeshes& meshes);

}  // namespace devibe::scene
