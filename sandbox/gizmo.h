#pragma once
// Move / rotate / scale handles on the selected object (like Unreal's W / E / R), drawn with ImGuizmo.

#include <glm/glm.hpp>

namespace devibe::app {

enum class GizmoMode { Select, Move, Rotate, Scale };  // Q W E R

// An object's matrix (it stands on its position, turned by yaw, then scaled) and back.
glm::mat4 gizmoMatrix(glm::vec3 position, float yawDeg, glm::vec3 scale);
void fromGizmoMatrix(const glm::mat4& m, glm::vec3& position, float& yawDeg, glm::vec3& scale);

struct GizmoResult {
  bool hovered = false;  // the mouse is over a handle (clicks belong to the gizmo)
  bool using_ = false;   // a handle is being dragged
  bool changed = false;  // the object moved this frame
};

// Call once per ImGui frame, after ImGui::NewFrame.
void beginGizmoFrame();

// Draws the handles for `mode` and applies a drag. Rotation turns around the up axis only (objects
// only have a yaw). snapMove: grid step in meters (0 = none); rotation snaps by 15 degrees.
GizmoResult drawGizmo(GizmoMode mode, const glm::mat4& view, const glm::mat4& projection, bool orthographic,
                      glm::vec3& position, float& yawDeg, glm::vec3& scale, float snapMove);

}  // namespace devibe::app
