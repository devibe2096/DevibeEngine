#include "devibe/scene/systems.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "devibe/scene/components.h"

namespace devibe::scene {

glm::vec2 moveAxisFromKeys(bool up, bool down, bool left, bool right) {
  return {static_cast<float>(right) - static_cast<float>(left),
          static_cast<float>(up) - static_cast<float>(down)};
}

void playerControlSystem(ecs::Registry& registry, const MoveInput& input, float cameraYawDeg) {
  const glm::vec3 dir = moveDirectionFromInput(input.axis, cameraYawDeg);
  registry.each<PlayerControl, Velocity>(
      [&](ecs::Entity, PlayerControl& control, Velocity& velocity) {
        const float speed = control.speed * (input.run ? control.runMultiplier : 1.0f);
        velocity.value = dir * speed;
      });
}

void movementSystem(ecs::Registry& registry, float dt, float boundsHalfExtent) {
  registry.each<Transform, Velocity>([&](ecs::Entity, Transform& t, const Velocity& v) {
    t.position += v.value * dt;
    t.position.x = std::clamp(t.position.x, -boundsHalfExtent, boundsHalfExtent);
    t.position.z = std::clamp(t.position.z, -boundsHalfExtent, boundsHalfExtent);
  });
}

void billboardAnimationSystem(ecs::Registry& registry, float cameraYawDeg, float dt) {
  const glm::vec3 right = groundRight(cameraYawDeg);
  registry.each<Billboard, Velocity>([&](ecs::Entity, Billboard& b, const Velocity& v) {
    if (!b.faceMovement) return;
    const float sideways = glm::dot(v.value, right);
    if (sideways > 0.01f) b.flipX = false;
    if (sideways < -0.01f) b.flipX = true;

    const float speed = glm::length(v.value);
    if (speed > 0.01f) {
      b.walkPhase += dt * (4.0f + speed * 1.2f);
      if (b.walkPhase > 6.2831853f) b.walkPhase -= 6.2831853f;
    } else {
      b.walkPhase = 0.0f;
    }
  });
}

glm::vec3 smoothFollow(glm::vec3 current, glm::vec3 goal, float sharpness, float dt) {
  const float t = 1.0f - std::exp(-sharpness * dt);
  return current + (goal - current) * t;
}

void renderSceneSystem(ecs::Registry& registry, render::Renderer& renderer,
                       const OrbitCamera& camera, const SceneMeshes& meshes) {
  registry.each<StaticMesh>([&](ecs::Entity, const StaticMesh& m) {
    render::DrawItem item;
    item.mesh = m.mesh;
    item.texture = m.texture;
    item.model = m.model;
    item.uvScale = m.uvScale;
    item.tint = m.tint;
    renderer.submit(item);
  });

  registry.each<Transform, Billboard>([&](ecs::Entity, const Transform& t, const Billboard& b) {
    const float hop = b.hopHeight * std::abs(std::sin(b.walkPhase));
    render::DrawItem item;
    item.mesh = meshes.billboardQuad;
    item.texture = b.texture;
    item.model = billboardMatrix(t.position + glm::vec3{0.0f, hop, 0.0f}, b.size, camera.yawDeg,
                                 b.flipX);
    item.tint = b.tint;
    renderer.submit(item);
  });

  registry.each<Transform, GroundShadow>([&](ecs::Entity, const Transform& t,
                                              const GroundShadow& s) {
    glm::mat4 model = glm::translate(glm::mat4{1.0f}, t.position + glm::vec3{0.0f, 0.01f, 0.0f});
    model = glm::scale(model, glm::vec3{s.radius * 2.0f, 1.0f, s.radius * 2.0f});
    render::DrawItem item;
    item.mesh = meshes.groundQuad;
    item.texture = s.texture;
    item.model = model;
    item.blend = render::BlendMode::Alpha;
    renderer.submit(item);
  });
}

}  // namespace devibe::scene
