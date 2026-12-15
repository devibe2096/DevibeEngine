// The 3D view's camera, moved like in Godot's 3D editor (the "Godot" navigation scheme):
//
//   middle drag            : turn around the focus point (orbit)
//   Shift + middle drag    : slide the view (pan)
//   Ctrl + middle drag     : zoom
//   mouse wheel            : zoom (orthographic: how much is shown)
//   right button held      : look around (freelook); WASD fly, Q / E down / up, Shift faster,
//                            the wheel changes the flying speed
//   Alt + left drag        : same as middle drag, for a mouse or pad without a middle button
//                            (Godot's "Emulate 3 Button Mouse")
//   F                      : look at the selected node
//   arrow keys             : slide along the ground
//
// Straight front / side / top views: click a ball of the corner axes (middle click there goes back).

#include <algorithm>
#include <cmath>

#include "devibe/nodes/transform.h"
#include "devibe/platform/window.h"
#include "devibe/scene/components.h"
#include "editor.h"

namespace devibe::app {

using platform::Key;
using platform::MouseButton;

namespace {
float wrapDeg(float d) {
  d = std::fmod(d + 180.0f, 360.0f);
  if (d < 0.0f) d += 360.0f;
  return d - 180.0f;
}
}  // namespace

void Editor::updateGodotNavigation(float dt, bool keys, bool mouseFree) {
  platform::Input& in = window_.input();
  updateViewTurn(dt);
  const glm::vec2 mouse{in.mouseX(), in.mouseY()};
  // the mouse movement since last frame, only while a drag was already going (no jump on press)
  const bool wasDragging = navDrag_ != Drag3D::None || flying_;
  const glm::vec2 delta = wasDragging ? mouse - lastMouse_ : glm::vec2{0.0f};
  lastMouse_ = mouse;
  const bool shift = in.down(Key::LeftShift), ctrl = in.down(Key::LeftCtrl), alt = in.down(Key::LeftAlt);

  auto dragKind = [&] { return shift ? Drag3D::Pan : ctrl ? Drag3D::Zoom : Drag3D::Orbit; };
  if (mouseFree && in.mousePressed(MouseButton::Middle)) navDrag_ = dragKind();
  if (mouseFree && alt && in.mousePressed(MouseButton::Left)) navDrag_ = dragKind();
  if (!in.mouseDown(MouseButton::Middle) && !in.mouseDown(MouseButton::Left)) navDrag_ = Drag3D::None;
  if (mouseFree && in.mousePressed(MouseButton::Right)) flying_ = true;
  if (!in.mouseDown(MouseButton::Right)) flying_ = false;
  orbiting_ = navDrag_ == Drag3D::Orbit;

  auto leaveAxisView = [&] {  // turned by hand: this is the new view
    viewTurn_.t = 1.0f;
    beforeAxes_.reset();
    if (orthoFromAxes_) {
      camera_.orthographic = false;
      orthoFromAxes_ = false;
    }
  };
  auto zoomBy = [&](float factor) {
    camera_.distance = std::clamp(camera_.distance * factor, 0.5f, 300.0f);
    camera_.orthoHeight = std::clamp(camera_.orthoHeight * factor, 0.5f, 300.0f);
  };

  if (flying_) {
    lookAround(delta * 0.25f);
    if (in.scrollY() != 0.0f) flySpeed_ = std::clamp(flySpeed_ * std::pow(1.25f, in.scrollY()), 0.5f, 100.0f);
    if (keys) {
      const glm::vec3 eye = camera_.position();
      const glm::vec3 fwd = glm::normalize(camera_.target - eye);
      const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3{0.0f, 1.0f, 0.0f}));
      glm::vec3 v{0.0f};
      if (in.down(Key::W)) v += fwd;
      if (in.down(Key::S)) v -= fwd;
      if (in.down(Key::D)) v += right;
      if (in.down(Key::A)) v -= right;
      if (in.down(Key::E)) v.y += 1.0f;
      if (in.down(Key::Q)) v.y -= 1.0f;
      if (glm::dot(v, v) > 0.0f) camera_.target += glm::normalize(v) * flySpeed_ * (shift ? 3.0f : 1.0f) * dt;
    }
    return;
  }

  switch (navDrag_) {
    case Drag3D::Orbit:
      if (delta != glm::vec2{0.0f}) {
        camera_.yawDeg = wrapDeg(camera_.yawDeg - delta.x * 0.3f);
        camera_.pitchDeg = std::clamp(camera_.pitchDeg + delta.y * 0.3f, -89.0f, 89.0f);
        leaveAxisView();
      }
      break;
    case Drag3D::Pan: {
      const float viewH = std::max(in.windowHeight(), 1.0f);
      const float worldH = camera_.orthographic ? camera_.orthoHeight
                                                : 2.0f * camera_.distance * std::tan(glm::radians(camera_.fovDeg) * 0.5f);
      const glm::vec3 fwd = glm::normalize(camera_.target - camera_.position());
      glm::vec3 right = glm::cross(fwd, glm::vec3{0.0f, 1.0f, 0.0f});
      right = glm::dot(right, right) > 1e-6f ? glm::normalize(right) : glm::vec3{1.0f, 0.0f, 0.0f};
      const glm::vec3 up = glm::cross(right, fwd);
      const float perPixel = worldH / viewH;
      camera_.target += (-right * delta.x + up * delta.y) * perPixel;  // the scene follows the mouse
      break;
    }
    case Drag3D::Zoom:
      if (delta.y != 0.0f) zoomBy(std::pow(1.01f, delta.y));
      break;
    case Drag3D::None:
      break;
  }

  if (mouseFree && in.scrollY() != 0.0f) zoomBy(std::pow(0.9f, in.scrollY()));
  if (keys && !ctrl) {
    const glm::vec2 axis = scene::moveAxisFromKeys(in.down(Key::Up), in.down(Key::Down), in.down(Key::Left), in.down(Key::Right));
    camera_.target += scene::moveDirectionFromInput(axis, camera_.yawDeg) * camera_.distance * 0.9f * dt;
  }
}

void Editor::focusSelection() {
  if (reg_.valid(selected_) && reg_.has<scene::SceneObject>(selected_)) {
    const auto& so = reg_.get<scene::SceneObject>(selected_);
    camera_.target = reg_.get<scene::Transform>(selected_).position + glm::vec3{0.0f, 0.5f * so.scale.y, 0.0f};
    camera_.distance = std::clamp(4.0f + 2.0f * std::max({so.scale.x, so.scale.y, so.scale.z}), 4.0f, 40.0f);
    return;
  }
  const nodes::Node* n = tree_.find(selNode_);
  if (n && n->family() == nodes::Family::Spatial3D) {
    camera_.target = nodes::globalPosition3D(*n);
    camera_.distance = 6.0f;
  }
}

}  // namespace devibe::app
