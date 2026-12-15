#include "devibe/scene/carry.h"

#include <cmath>

#include "devibe/scene/components.h"
#include "devibe/scene/prefabs.h"
#include "devibe/scene/scene_world.h"

namespace devibe::scene {

std::optional<ecs::Entity> findCarryable(ecs::Registry& registry, glm::vec3 playerPos, glm::vec3 facing, float reach) {
  const glm::vec2 p{playerPos.x, playerPos.z};
  glm::vec2 f{facing.x, facing.z};
  if (glm::dot(f, f) < 1e-6f) return std::nullopt;
  f = glm::normalize(f);
  std::optional<ecs::Entity> best;
  float bestDistance = 1e9f, bestTop = -1e9f;
  registry.each<Transform, SceneObject>([&](ecs::Entity e, const Transform& t, const SceneObject& o) {
    if (registry.has<PlayerControl>(e) || registry.has<Carried>(e)) return;
    if (prefabInfo(o.kind).shape == PrefabShape::Billboard) return;  // people, trees
    if (o.scale.x > 1.5f || o.scale.z > 1.5f) return;                // plates and big pieces stay
    const glm::vec2 c{t.position.x, t.position.z};
    const glm::vec2 to = c - p;
    const float d = glm::length(to);
    if (d > reach + 0.5f * std::max(o.scale.x, o.scale.z)) return;
    if (d > 1e-3f && glm::dot(to / d, f) < 0.3f) return;  // not in front
    if (t.position.y > playerPos.y + 1.5f) return;         // out of reach above
    const float top = t.position.y + o.scale.y;
    const float rounded = std::round(d * 4.0f) / 4.0f;     // same spot: the higher one (top of a stack)
    if (rounded < bestDistance || (rounded == bestDistance && top > bestTop)) {
      best = e;
      bestDistance = rounded;
      bestTop = top;
    }
  });
  return best;
}

glm::vec2 cellInFront(glm::vec3 playerPos, glm::vec3 facing, float cell) {
  const glm::vec2 p{playerPos.x, playerPos.z};
  glm::vec2 f{facing.x, facing.z};
  f = glm::dot(f, f) < 1e-6f ? glm::vec2{0.0f, -1.0f} : glm::normalize(f);
  const glm::vec2 own{std::round(p.x / cell) * cell, std::round(p.y / cell) * cell};
  for (float d : {1.0f, 1.5f, 2.0f}) {
    const glm::vec2 q = p + f * d * cell;
    const glm::vec2 c{std::round(q.x / cell) * cell, std::round(q.y / cell) * cell};
    if (c != own) return c;
  }
  return own + glm::vec2{std::round(f.x), std::round(f.y)} * cell;
}

std::optional<glm::vec3> placeOnCell(ecs::Registry& registry, ecs::Entity block, glm::vec2 cell, glm::vec3 playerPos) {
  const glm::vec2 p{playerPos.x, playerPos.z};
  glm::vec2 half{0.5f};
  if (registry.has<SceneObject>(block)) half = 0.5f * glm::vec2{registry.get<SceneObject>(block).scale.x, registry.get<SceneObject>(block).scale.z};
  constexpr float kFoot = 0.3f;
  if (std::abs(cell.x - p.x) < half.x + kFoot && std::abs(cell.y - p.y) < half.y + kFoot) return std::nullopt;  // standing there
  const float y = surfaceHeightAt(registry, cell, block);
  if (y > playerPos.y + 2.0f) return std::nullopt;  // too high to reach
  return glm::vec3{cell.x, y, cell.y};
}

}  // namespace devibe::scene
