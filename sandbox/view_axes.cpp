#include "view_axes.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <imgui.h>

namespace devibe::app {

AxisView axisView(int axis, bool positive) {
  // OrbitCamera: yaw 0 = camera on +Z, yaw 90 = camera on +X; pitch 90 = straight down.
  switch (axis) {
    case 0: return positive ? AxisView{90.0f, 0.0f, "右 (+X)"} : AxisView{-90.0f, 0.0f, "左 (-X)"};
    case 1: return positive ? AxisView{0.0f, 90.0f, "上 (+Y)"} : AxisView{0.0f, -90.0f, "下 (-Y)"};
    default: return positive ? AxisView{0.0f, 0.0f, "正面 (+Z)"} : AxisView{180.0f, 0.0f, "後ろ (-Z)"};
  }
}

std::optional<AxisView> drawViewAxes(const glm::mat4& view, glm::vec2 center, float radius, bool ja,
                                     bool* middleClicked) {
  const float ball = radius * 0.24f;
  const ImVec2 size{radius * 2.0f + ball * 2.0f, radius * 2.0f + ball * 2.0f};
  ImGui::SetNextWindowPos(ImVec2{center.x - size.x * 0.5f, center.y - size.y * 0.5f});
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0, 0});
  ImGui::Begin("##viewaxes", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 c{center.x, center.y};
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const bool inside = ImGui::IsWindowHovered();
  if (inside) dl->AddCircleFilled(c, radius + ball, IM_COL32(255, 255, 255, 28), 48);

  struct Item {
    int axis;
    bool positive;
    glm::vec3 v;  // in view space: x right, y up, z toward the viewer
  };
  std::array<Item, 6> items{};
  const glm::mat3 rot{view};
  for (int a = 0; a < 3; ++a) {
    glm::vec3 w{0.0f};
    w[a] = 1.0f;
    items[a * 2] = {a, true, rot * w};
    items[a * 2 + 1] = {a, false, rot * -w};
  }
  std::sort(items.begin(), items.end(), [](const Item& x, const Item& y) { return x.v.z < y.v.z; });  // back first

  const ImU32 colors[3] = {IM_COL32(230, 70, 80, 255), IM_COL32(110, 190, 60, 255), IM_COL32(70, 130, 235, 255)};
  const char* names[3] = {"X", "Y", "Z"};
  std::optional<AxisView> chosen;
  int hoveredIndex = -1;
  float hoveredDepth = -1e9f;
  for (int i = 0; i < 6; ++i) {
    const ImVec2 p{c.x + items[static_cast<std::size_t>(i)].v.x * radius, c.y - items[static_cast<std::size_t>(i)].v.y * radius};
    const float dx = mouse.x - p.x, dy = mouse.y - p.y;
    if (inside && dx * dx + dy * dy <= ball * ball && items[static_cast<std::size_t>(i)].v.z > hoveredDepth) {
      hoveredIndex = i;
      hoveredDepth = items[static_cast<std::size_t>(i)].v.z;
    }
  }
  for (int i = 0; i < 6; ++i) {
    const Item& it = items[static_cast<std::size_t>(i)];
    const ImVec2 p{c.x + it.v.x * radius, c.y - it.v.y * radius};
    const ImU32 col = colors[it.axis];
    const bool hovered = i == hoveredIndex;
    if (it.positive) {
      dl->AddLine(c, p, col, 2.5f);
      dl->AddCircleFilled(p, ball * (hovered ? 1.15f : 1.0f), col, 24);
      const ImVec2 ts = ImGui::CalcTextSize(names[it.axis]);
      dl->AddText(ImVec2{p.x - ts.x * 0.5f, p.y - ts.y * 0.5f}, IM_COL32(20, 20, 24, 255), names[it.axis]);
    } else {
      // the negative side: a hollow ball, so front and back are easy to tell apart
      const ImU32 faint = (col & 0x00FFFFFF) | (hovered ? 0xE0000000 : 0x70000000);
      dl->AddCircleFilled(p, ball * 0.8f, faint, 24);
      dl->AddCircle(p, ball * 0.8f, col, 24, 1.5f);
    }
    if (hovered) {
      const AxisView v = axisView(it.axis, it.positive);
      ImGui::SetTooltip("%s%s", ja ? v.nameJa : names[it.axis], ja ? " から見る" : "");
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) chosen = v;
    }
  }
  // middle click anywhere on the widget: back to the view from before the axis click
  if (middleClicked) *middleClicked = inside && ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
  ImGui::End();
  return chosen;
}

}  // namespace devibe::app
