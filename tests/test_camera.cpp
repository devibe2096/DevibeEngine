#include <glm/glm.hpp>

#include "devibe/scene/camera.h"
#include "devibe/scene/procedural.h"
#include "test_framework.h"

using namespace devibe::scene;

namespace {
glm::vec3 toScreen(const OrbitCamera& cam, glm::vec3 world) {
  const glm::vec4 clip = cam.projection(16.0f / 9.0f) * cam.view() * glm::vec4(world, 1.0f);
  return glm::vec3(clip) / clip.w;  // -1..1 on screen
}
}  // namespace

TEST_CASE(camera_keeps_distance_and_looks_down) {
  OrbitCamera cam;
  cam.target = {3.0f, 0.0f, -2.0f};
  CHECK_NEAR(glm::length(cam.position() - cam.target), cam.distance, 1e-4);
  CHECK(cam.position().y > cam.target.y);  // above the ground
}

TEST_CASE(target_is_center_of_screen) {
  OrbitCamera cam;
  cam.target = {5.0f, 0.0f, 5.0f};
  const glm::vec3 s = toScreen(cam, cam.target);
  CHECK_NEAR(s.x, 0.0, 1e-4);
  CHECK_NEAR(s.y, 0.0, 1e-4);
}

TEST_CASE(forward_is_up_and_right_is_right_on_screen) {
  for (float yaw : {0.0f, 45.0f, 160.0f, -90.0f}) {
    for (bool ortho : {false, true}) {
      OrbitCamera cam;
      cam.yawDeg = yaw;
      cam.orthographic = ortho;
      const glm::vec3 up = toScreen(cam, cam.target + groundForward(yaw));
      const glm::vec3 right = toScreen(cam, cam.target + groundRight(yaw));
      CHECK(up.y > 0.05f);
      CHECK_NEAR(up.x, 0.0, 1e-4);
      CHECK(right.x > 0.05f);
      CHECK_NEAR(right.y, 0.0, 1e-4);
    }
  }
}

TEST_CASE(billboard_faces_camera_and_stands_up) {
  OrbitCamera cam;
  cam.yawDeg = 30.0f;
  const glm::vec3 feet{2.0f, 0.0f, 1.0f};
  const glm::mat4 m = billboardMatrix(feet, {1.0f, 1.5f}, cam.yawDeg, false);
  const glm::vec3 normal = glm::normalize(glm::vec3(m * glm::vec4(0, 0, 1, 0)));
  const glm::vec3 toCam = cam.position() - feet;
  CHECK(glm::dot(normal, glm::vec3{toCam.x, 0.0f, toCam.z}) > 0.0f);
  const glm::vec3 top = glm::vec3(m * glm::vec4(0, 1, 0, 1));
  CHECK_NEAR(top.y, 1.5, 1e-5);
  CHECK_NEAR(top.x, feet.x, 1e-5);
  const glm::vec3 bottom = glm::vec3(m * glm::vec4(0, 0, 0, 1));
  CHECK_NEAR(bottom.y, 0.0, 1e-5);  // feet on the ground
}

TEST_CASE(paper_character_picture) {
  const Image img = makePaperCharacterImage();
  CHECK(img.width == 64 && img.height == 96);
  CHECK(img.rgba.size() == 64u * 96u * 4u);
  CHECK(img.alphaAt(0, 0) == 0);             // corners are see-through
  CHECK(img.alphaAt(63, 0) == 0);
  CHECK(img.alphaAt(32, 50) == 255);         // body is solid
  CHECK(img.alphaAt(32, img.height - 4) > 0 || img.alphaAt(25, img.height - 5) > 0);  // feet near the bottom
}

TEST_CASE(shadow_is_soft) {
  const Image img = makeShadowImage();
  CHECK(img.alphaAt(32, 32) > 80);
  CHECK(img.alphaAt(0, 0) == 0);
  CHECK(img.alphaAt(32, 32) > img.alphaAt(32, 56));
}

TEST_CASE(straight_views_from_every_side) {
  devibe::scene::OrbitCamera cam;
  cam.target = {1, 0, 2};
  // top view: camera right above, the screen's up is "forward" on the ground, nothing is NaN
  cam.yawDeg = 0.0f;
  cam.pitchDeg = 90.0f;
  const glm::mat4 v = cam.view();
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) CHECK(std::isfinite(v[c][r]));
  CHECK_NEAR(cam.position().x, 1.0f, 1e-4f);
  CHECK(cam.position().y > 10.0f);
  const glm::vec3 screenUp = glm::vec3(glm::transpose(v)[1]);  // camera's up axis in world space
  CHECK_NEAR(screenUp.z, -1.0f, 1e-4f);                          // forward (-Z) is up on screen
  // side view from +X: camera on the +X side, level with the target
  cam.yawDeg = 90.0f;
  cam.pitchDeg = 0.0f;
  CHECK(cam.position().x > 10.0f);
  CHECK_NEAR(cam.position().y, 0.0f, 1e-4f);
  // from below
  cam.pitchDeg = -90.0f;
  CHECK(cam.position().y < -10.0f);
}
