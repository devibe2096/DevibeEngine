#include "gizmo.h"

#include <cmath>

#include <imgui.h>
#include <ImGuizmo.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace devibe::app {

glm::mat4 gizmoMatrix(glm::vec3 position, float yawDeg, glm::vec3 scale) {
  glm::mat4 m = glm::translate(glm::mat4{1.0f}, position);
  m = glm::rotate(m, glm::radians(yawDeg), glm::vec3{0.0f, 1.0f, 0.0f});
  return glm::scale(m, scale);
}

void fromGizmoMatrix(const glm::mat4& m, glm::vec3& position, float& yawDeg, glm::vec3& scale) {
  position = glm::vec3(m[3]);
  scale = {glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2]))};
  yawDeg = glm::degrees(std::atan2(-m[0][2], m[0][0]));
  if (std::abs(yawDeg) < 1e-4f) yawDeg = 0.0f;
}

void beginGizmoFrame() { ImGuizmo::BeginFrame(); }

GizmoResult drawGizmo(GizmoMode mode, const glm::mat4& view, const glm::mat4& projection, bool orthographic,
                      glm::vec3& position, float& yawDeg, glm::vec3& scale, float snapMove) {
  GizmoResult r;
  if (mode == GizmoMode::Select) return r;
  const ImGuiIO& io = ImGui::GetIO();
  ImGuizmo::SetOrthographic(orthographic);
  ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());  // under the panels
  ImGuizmo::SetRect(0.0f, 0.0f, io.DisplaySize.x, io.DisplaySize.y);
  ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
  float snap[3] = {snapMove, snapMove, snapMove};
  bool useSnap = snapMove > 0.0f;
  if (mode == GizmoMode::Rotate) {
    op = ImGuizmo::ROTATE_Y;
    snap[0] = snap[1] = snap[2] = 15.0f;
    useSnap = true;
  } else if (mode == GizmoMode::Scale) {
    op = ImGuizmo::SCALE;
    snap[0] = snap[1] = snap[2] = 0.1f;
    useSnap = snapMove > 0.0f;
  }
  glm::mat4 m = gizmoMatrix(position, yawDeg, scale);
  const bool moved = ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), op,
                                          mode == GizmoMode::Move ? ImGuizmo::WORLD : ImGuizmo::LOCAL,
                                          glm::value_ptr(m), nullptr, useSnap ? snap : nullptr);
  r.hovered = ImGuizmo::IsOver();
  r.using_ = ImGuizmo::IsUsing();
  if (moved) {
    fromGizmoMatrix(m, position, yawDeg, scale);
    scale = glm::max(scale, glm::vec3{0.05f});
    r.changed = true;
  }
  return r;
}

}  // namespace devibe::app
