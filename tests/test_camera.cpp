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
