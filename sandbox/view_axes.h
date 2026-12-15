#pragma once
// The little X/Y/Z axes in the corner of the 3D view (like Blender / Unreal):
// they turn with the camera, so you always see which way you are looking.
// Click a ball to look from that side (front / top / side), straight on.

#include <optional>

#include <glm/glm.hpp>

namespace devibe::app {

struct AxisView {
  float yawDeg = 0.0f;
  float pitchDeg = 0.0f;
  const char* nameJa = "";
};

// The camera angles for looking from the side of axis `axis` (0 X, 1 Y, 2 Z), positive or negative.
AxisView axisView(int axis, bool positive);

// Draws the widget with ImGui in a corner of the screen. `view` is the camera's view matrix.
// center/radius in screen pixels. Returns the chosen view when a ball was clicked.
// *middleClicked is set when the widget was clicked with the middle button (go back).
std::optional<AxisView> drawViewAxes(const glm::mat4& view, glm::vec2 center, float radius, bool ja,
                                     bool* middleClicked = nullptr);

}  // namespace devibe::app
