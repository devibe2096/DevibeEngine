#pragma once
// Plain data components. Systems (systems.h) hold the behaviour.

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "devibe/render/renderer.h"
#include "devibe/scene/prefabs.h"

namespace devibe::scene {

struct Transform {
  glm::vec3 position{0.0f};
};

struct Velocity {
  glm::vec3 value{0.0f};
};

// A block the player is carrying (in play mode). Not solid while carried: nothing stands on it.
struct Carried {};

// Marks the entity the keyboard moves.
struct PlayerControl {
  float speed = 5.0f;          // meters per second
  float runMultiplier = 1.8f;  // while Shift is held
};

// A flat "paper" picture standing upright and always turned toward the camera.
struct Billboard {
  render::TextureHandle texture;
  glm::vec2 size{1.0f, 1.5f};
  glm::vec4 tint{1.0f};
  bool flipX = false;       // mirror when walking left on screen
  bool faceMovement = false;
  float walkPhase = 0.0f;   // drives the little hop while walking
  float hopHeight = 0.0f;   // 0 = no hop
};

// Soft round shadow on the ground under an entity.
struct GroundShadow {
  render::TextureHandle texture;
  float radius = 0.5f;
};

// Something the editor placed (and that gets saved). Position is in Transform.
struct SceneObject {
  PrefabKind kind = PrefabKind::Cube;
  float yawDeg = 0.0f;
  glm::vec3 scale{1.0f};
  glm::vec4 color{1.0f};
  std::uint64_t serial = 0;  // creation order; keeps save order and undo stable
  std::string material;      // shapes: a material file from the material editor (empty: the prototype look)
};

// A mesh placed once in the world (e.g. the ground).
struct StaticMesh {
  render::MeshHandle mesh;
  render::TextureHandle texture;
  glm::mat4 model{1.0f};
  glm::vec2 uvScale{1.0f};
  glm::vec4 tint{1.0f};
};

}  // namespace devibe::scene
