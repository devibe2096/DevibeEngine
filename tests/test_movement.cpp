#include <cmath>

#include <glm/glm.hpp>

#include "devibe/core/ecs.h"
#include "devibe/scene/camera.h"
#include "devibe/scene/components.h"
#include "devibe/scene/systems.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::scene;

TEST_CASE(keys_to_axis) {
  const glm::vec2 up = moveAxisFromKeys(true, false, false, false);
  CHECK(up.x == 0.0f && up.y == 1.0f);
  const glm::vec2 upRight = moveAxisFromKeys(true, false, false, true);
  CHECK(upRight.x == 1.0f && upRight.y == 1.0f);
  const glm::vec2 cancel = moveAxisFromKeys(true, true, true, true);
  CHECK(cancel.x == 0.0f && cancel.y == 0.0f);
}

TEST_CASE(straight_moves_with_camera_at_yaw_0) {
  // camera on +Z looking toward -Z: "up" = -Z, "right" = +X
  const glm::vec3 up = moveDirectionFromInput({0, 1}, 0.0f);
  CHECK_NEAR(up.x, 0.0, 1e-5);
  CHECK_NEAR(up.z, -1.0, 1e-5);
  const glm::vec3 right = moveDirectionFromInput({1, 0}, 0.0f);
  CHECK_NEAR(right.x, 1.0, 1e-5);
  CHECK_NEAR(right.z, 0.0, 1e-5);
}

TEST_CASE(diagonal_is_not_faster_than_straight) {
  for (float yaw : {0.0f, 45.0f, 90.0f, -135.0f, 30.0f}) {
    for (int ix = -1; ix <= 1; ++ix) {
      for (int iy = -1; iy <= 1; ++iy) {
        if (ix == 0 && iy == 0) continue;
        const glm::vec3 d = moveDirectionFromInput({static_cast<float>(ix), static_cast<float>(iy)}, yaw);
        CHECK_NEAR(glm::length(d), 1.0, 1e-5);  // all 8 directions: same speed
        CHECK_NEAR(d.y, 0.0, 1e-6);             // stays on the ground
      }
    }
  }
}

TEST_CASE(diagonal_is_halfway_between) {
  const glm::vec3 d = moveDirectionFromInput({1, 1}, 0.0f);
  CHECK_NEAR(d.x, std::sqrt(0.5), 1e-5);
  CHECK_NEAR(d.z, -std::sqrt(0.5), 1e-5);
}

TEST_CASE(movement_follows_camera_rotation) {
  // camera turned 90 deg: it sits on +X, so "up on screen" is -X
  const glm::vec3 up = moveDirectionFromInput({0, 1}, 90.0f);
  CHECK_NEAR(up.x, -1.0, 1e-5);
  CHECK_NEAR(up.z, 0.0, 1e-5);
}

TEST_CASE(no_input_no_movement) {
  const glm::vec3 d = moveDirectionFromInput({0, 0}, 45.0f);
  CHECK(d.x == 0.0f && d.y == 0.0f && d.z == 0.0f);
}

TEST_CASE(player_moves_over_time_and_runs) {
  ecs::Registry r;
  const ecs::Entity p = r.create();
  r.emplace<Transform>(p);
  r.emplace<Velocity>(p);
  r.emplace<PlayerControl>(p, 4.0f, 2.0f);

  MoveInput in;
  in.axis = {0, 1};
  for (int i = 0; i < 60; ++i) {
    playerControlSystem(r, in, 0.0f);
    movementSystem(r, 1.0f / 60.0f, 100.0f);
  }
  CHECK_NEAR(r.get<Transform>(p).position.z, -4.0, 1e-3);  // 4 m/s for 1 s

  in.run = true;
  playerControlSystem(r, in, 0.0f);
  CHECK_NEAR(glm::length(r.get<Velocity>(p).value), 8.0, 1e-4);
}

TEST_CASE(player_stays_inside_bounds) {
  ecs::Registry r;
  const ecs::Entity p = r.create();
  r.emplace<Transform>(p);
  r.emplace<Velocity>(p, glm::vec3{100.0f, 0.0f, -100.0f});
  movementSystem(r, 1.0f, 10.0f);
  CHECK_NEAR(r.get<Transform>(p).position.x, 10.0, 1e-6);
  CHECK_NEAR(r.get<Transform>(p).position.z, -10.0, 1e-6);
}

TEST_CASE(character_mirrors_when_walking_left_on_screen) {
  ecs::Registry r;
  const ecs::Entity p = r.create();
  r.emplace<Velocity>(p, moveDirectionFromInput({-1, 0}, 45.0f) * 5.0f);
  Billboard b;
  b.faceMovement = true;
  r.emplace<Billboard>(p, b);
  billboardAnimationSystem(r, 45.0f, 0.016f);
  CHECK(r.get<Billboard>(p).flipX);
  r.get<Velocity>(p).value = moveDirectionFromInput({1, 1}, 45.0f) * 5.0f;
  billboardAnimationSystem(r, 45.0f, 0.016f);
  CHECK(!r.get<Billboard>(p).flipX);
  CHECK(r.get<Billboard>(p).walkPhase > 0.0f);
}

TEST_CASE(follow_reaches_goal) {
  glm::vec3 c{0.0f};
  for (int i = 0; i < 300; ++i) c = smoothFollow(c, {10.0f, 0.0f, 5.0f}, 8.0f, 1.0f / 60.0f);
  CHECK_NEAR(c.x, 10.0, 1e-3);
  CHECK_NEAR(c.z, 5.0, 1e-3);
}
