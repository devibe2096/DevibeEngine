// The 2D view of the editor, like Godot's 2D workspace: 2D nodes and UI controls of the same scene
// tree, drawn on a canvas with the game screen's frame (kBaseViewport).
//
//   middle drag / Space + left drag: slide the view     wheel: zoom at the mouse
//   left click: select (top-most under the mouse)       left drag on the selection: move it
//   F: show the selection                               2D / 3D buttons at the top of the view
//
// Moving a Node2D changes its position; moving a Control changes its four offsets (it keeps its
// anchors, like Godot). Play draws the same nodes over the 3D picture (renderCanvas).

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <imgui_internal.h>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/transform.h"
#include "devibe/platform/window.h"
#include "editor.h"
#include "modules.h"

namespace devibe::app {

using nodes::CanvasItems;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using platform::Key;
using platform::MouseButton;

namespace {
const char* T(bool ja, const char* j, const char* e) { return ja ? j : e; }
}  // namespace

bool Editor::isCanvasNode(const nodes::Node& n) {
  return n.family() == nodes::Family::Canvas2D || n.family() == nodes::Family::Control;
}

void Editor::setView2D(bool on) {
  if (view2D_ == on) return;
  view2D_ = on;
  drag2D_ = Drag2D::None;
  setStatus(on ? "2D ビュー（2D と UI のノード）。中ドラッグで動かす・ホイールで拡大" : "3D ビュー");
}

glm::mat3 Editor::view2DMatrix() const {
  return nodes::translate2D(pan2D_) * nodes::scale2D(glm::vec2{zoom2D_});
}

glm::vec2 Editor::screenToCanvas(glm::vec2 px) const { return (px - pan2D_) / zoom2D_; }

// Fits a canvas rectangle into the game view.
void Editor::frame2D(const CanvasRect& r) {
  const ImVec4 v = gameViewRect();
  const glm::vec2 size = glm::max(r.size, glm::vec2{32.0f});
  zoom2D_ = std::clamp(std::min(v.z / size.x, v.w / size.y) * 0.85f, 0.02f, 16.0f);
  const glm::vec2 center{v.x + v.z * 0.5f, v.y + v.w * 0.5f};
  pan2D_ = center - (r.pos + size * 0.5f) * zoom2D_;
}

void Editor::focus2D() {
  const nodes::Node* n = tree_.find(selNode_);
  if (n && isCanvasNode(*n)) {
    if (auto c = CanvasItems::instance().corners(*n)) {
      glm::vec2 lo = (*c)[0], hi = (*c)[0];
      for (glm::vec2 p : *c) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
      }
      frame2D({lo - glm::vec2{32.0f}, hi - lo + glm::vec2{64.0f}});
      return;
    }
    const glm::vec2 p = nodes::apply2D(CanvasItems::instance().transformOf(*n), glm::vec2{0.0f});
    frame2D({p - glm::vec2{200.0f}, glm::vec2{400.0f}});
    return;
  }
  frame2D(CanvasRect{glm::vec2{0.0f}, nodes::kBaseViewport});
}

void Editor::updateView2D(bool keys, bool mouseFree) {
  platform::Input& in = window_.input();
  const glm::vec2 mouse{in.mouseX(), in.mouseY()};
  CanvasItems& items = CanvasItems::instance();
  items.camera2D = glm::mat3{1.0f};  // the editor shows the world, not the play camera
  items.layout(tree_, nodes::kBaseViewport, &uiFont_);
  // Until the view is moved by hand, it shows the whole game screen (also while the panels settle
  // and when the window changes size).
  if (!view2DTouched_) {
    const ImVec4 v = gameViewRect();
    if (v.x != lastFitRect_.x || v.y != lastFitRect_.y || v.z != lastFitRect_.z || v.w != lastFitRect_.w) {
      lastFitRect_ = v;
      frame2D(CanvasRect{glm::vec2{0.0f}, nodes::kBaseViewport});
    }
  }
  if (keys && in.pressed(Key::F)) {
    focus2D();
    view2DTouched_ = true;
  }

  // zoom at the mouse
  if (mouseFree && in.scrollY() != 0.0f) {
    const glm::vec2 before = screenToCanvas(mouse);
    zoom2D_ = std::clamp(zoom2D_ * std::pow(1.15f, in.scrollY()), 0.02f, 16.0f);
    pan2D_ = mouse - before * zoom2D_;
    view2DTouched_ = true;
  }
  const bool space = keys && in.down(Key::Space);
  if (drag2D_ == Drag2D::None && mouseFree &&
      (in.mousePressed(MouseButton::Middle) || (space && in.mousePressed(MouseButton::Left)))) {
    drag2D_ = Drag2D::Pan;
    drag2DLast_ = mouse;
  } else if (drag2D_ == Drag2D::None && mouseFree && in.mousePressed(MouseButton::Left)) {
    const nodes::NodeId hit = items.pick(tree_, screenToCanvas(mouse));
    // clicking the selection again keeps it (so a control under its parent can be dragged)
    const nodes::Node* sel = tree_.find(selNode_);
    bool onSelection = false;
    if (sel && isCanvasNode(*sel)) {
      if (auto b = items.boundsOf(*sel)) {
        const glm::vec2 local = nodes::apply2D(glm::inverse(items.transformOf(*sel)), screenToCanvas(mouse));
        onSelection = b->contains(local);
      }
    }
    if (!onSelection) selectNode(hit);
    if (nodes::Node* n = tree_.find(selNode_); n && isCanvasNode(*n) && n->parent()) {
      drag2D_ = Drag2D::Move;
      drag2DStart_ = mouse;
      drag2DMoved_ = false;
      drag2DOrigPos_ = n->getVec2("position");
      drag2DOrigOffsets_ = {n->getFloat("offset_left"), n->getFloat("offset_top"), n->getFloat("offset_right"),
                            n->getFloat("offset_bottom")};
    }
  }

  if (drag2D_ == Drag2D::Pan) {
    if (in.mouseDown(MouseButton::Middle) || in.mouseDown(MouseButton::Left)) {
      pan2D_ += mouse - drag2DLast_;
      view2DTouched_ = true;
      drag2DLast_ = mouse;
    } else {
      drag2D_ = Drag2D::None;
    }
  } else if (drag2D_ == Drag2D::Move) {
    nodes::Node* n = tree_.find(selNode_);
    if (!n || !in.mouseDown(MouseButton::Left)) {
      if (n && drag2DMoved_) {
        commitEdit();
        setStatus(n->name() + " を動かしました");
      }
      drag2D_ = Drag2D::None;
    } else {
      glm::vec2 delta = (mouse - drag2DStart_) / zoom2D_;  // canvas units
      if (glm::length(mouse - drag2DStart_) > 3.0f) drag2DMoved_ = true;
      if (drag2DMoved_) {
        const float snap = settings_.gridSnap ? 8.0f : 0.0f;
        if (snap > 0.0f) delta = glm::round(delta / snap) * snap;
        if (n->family() == nodes::Family::Control) {
          // keep the anchors, move the offsets (canvas units = pixels of the game screen)
          n->set("offset_left", drag2DOrigOffsets_.x + delta.x);
          n->set("offset_top", drag2DOrigOffsets_.y + delta.y);
          n->set("offset_right", drag2DOrigOffsets_.z + delta.x);
          n->set("offset_bottom", drag2DOrigOffsets_.w + delta.y);
        } else {
          // the mouse moves in canvas space; the position is in the parent's space
          const glm::mat3 parent = n->parent() && n->parent()->family() == nodes::Family::Canvas2D
                                       ? nodes::globalTransform2D(*n->parent())
                                       : glm::mat3{1.0f};
          const glm::mat3 inv = glm::inverse(parent);
          const glm::vec2 d = glm::vec2(inv * glm::vec3(delta, 0.0f));
          n->set("position", drag2DOrigPos_ + d);
        }
      }
    }
  }
}

// Draws the canvas: in the editor's 2D view (with the frame of the game screen and the selection), or
// in play over the 3D picture (fitted to the window, through the 2D camera).
void Editor::renderCanvas(int fbw, int fbh) {
  CanvasItems& items = CanvasItems::instance();
  const glm::vec2 fb{static_cast<float>(fbw), static_cast<float>(fbh)};
  const float winW = std::max(1.0f, static_cast<float>(window_.input().windowWidth()));
  const float dpi = fb.x / winW;  // framebuffer pixels per window pixel
  canvasList_.clear();
  if (mode_ == Mode::Play) {
    glm::vec2 viewport;
    const glm::mat3 fit = CanvasItems::fitToWindow(fb, &viewport);
    items.layout(tree_, viewport, &uiFont_);
    items.camera2D = sandbox_modules::camera2D(tree_, viewport);
    CanvasPainter painter(canvasList_, &uiFont_, fit, render::Rect{0, 0, fb.x, fb.y});
    items.draw(tree_, painter);
    items.camera2D = glm::mat3{1.0f};
  } else {
    const glm::mat3 view = nodes::scale2D(glm::vec2{dpi}) * view2DMatrix();
    const ImVec4 r = gameViewRect();
    const render::Rect clip{r.x * dpi, r.y * dpi, r.z * dpi, r.w * dpi};
    CanvasPainter painter(canvasList_, &uiFont_, view, clip);
    painter.editorView = true;
    const glm::mat3 id{1.0f};
    // grid every 64 units (dim), the axes, and the game screen frame
    const glm::vec2 lo = screenToCanvas({r.x, r.y}), hi = screenToCanvas({r.x + r.z, r.y + r.w});
    const float step = zoom2D_ < 0.25f ? 256.0f : 64.0f;
    const float line = 1.0f / (zoom2D_ * dpi);
    for (float x = std::floor(lo.x / step) * step; x <= hi.x; x += step)
      painter.rect(id, {{x, lo.y}, {line, hi.y - lo.y}}, glm::vec4{1, 1, 1, 0.05f});
    for (float y = std::floor(lo.y / step) * step; y <= hi.y; y += step)
      painter.rect(id, {{lo.x, y}, {hi.x - lo.x, line}}, glm::vec4{1, 1, 1, 0.05f});
    painter.rect(id, {{0.0f, lo.y}, {line * 2, hi.y - lo.y}}, glm::vec4{0.4f, 0.9f, 0.4f, 0.5f});
    painter.rect(id, {{lo.x, 0.0f}, {hi.x - lo.x, line * 2}}, glm::vec4{0.9f, 0.4f, 0.4f, 0.5f});
    painter.frame(id, {glm::vec2{0.0f}, nodes::kBaseViewport}, glm::vec4{0.45f, 0.55f, 1.0f, 0.9f}, 2.0f);
    items.draw(tree_, painter);
    // the selection box (orange, like Godot)
    if (const nodes::Node* n = tree_.find(selNode_); n && isCanvasNode(*n)) {
      if (auto c = items.corners(*n)) {
        const glm::vec4 orange{1.0f, 0.62f, 0.2f, 1.0f};
        for (int i = 0; i < 4; ++i) {
          const glm::vec2 a = (*c)[static_cast<std::size_t>(i)], b = (*c)[static_cast<std::size_t>((i + 1) % 4)];
          const glm::vec2 d = b - a;
          const float len = glm::length(d);
          if (len <= 0.0f) continue;
          const glm::vec2 nrm = glm::vec2{-d.y, d.x} / len * (line * 1.5f);
          painter.polygon(id, {a - nrm, b - nrm, b + nrm, a + nrm}, orange);
        }
        for (glm::vec2 p : *c) painter.rect(id, {p - glm::vec2{line * 4}, glm::vec2{line * 8}}, orange);
      } else {
        const glm::vec2 p = nodes::apply2D(items.transformOf(*n), glm::vec2{0.0f});
        painter.rect(id, {p - glm::vec2{line * 5}, glm::vec2{line * 10}}, glm::vec4{1.0f, 0.62f, 0.2f, 1.0f});
      }
    }
  }
  uiRenderer_->submit(canvasList_, uiFont_);
}

// Play: the mouse on game UI buttons. Clicked names go to the status bar and the log.
void Editor::updateGameUi() {
  platform::Input& in = window_.input();
  const glm::vec2 fb{static_cast<float>(window_.framebufferWidth()), static_cast<float>(window_.framebufferHeight())};
  const float dpi = fb.x / std::max(1.0f, static_cast<float>(in.windowWidth()));
  glm::vec2 viewport;
  const glm::mat3 fit = CanvasItems::fitToWindow(fb, &viewport);
  CanvasItems::instance().layout(tree_, viewport, &uiFont_);
  sandbox_modules::Pointer p;
  p.position = nodes::apply2D(glm::inverse(fit), glm::vec2{in.mouseX(), in.mouseY()} * dpi);
  p.down = in.mouseDown(MouseButton::Left);
  p.pressed = in.mousePressed(MouseButton::Left);
  p.released = in.mouseReleased(MouseButton::Left);
  for (const std::string& name : sandbox_modules::uiPointer(tree_, p)) {
    std::printf("[UI] pressed %s\n", name.c_str());
    ++uiClicks_;
    setStatus("ボタン「" + name + "」が押されました");
  }
  sandbox_modules::breedingPointer(tree_, p);  // the breeding lab draws and clicks its own buttons
}

// The 2D / 3D switch at the top middle of the view (Godot's workspace buttons).
void Editor::drawViewSwitch(bool ja) {
  if (mode_ != Mode::Edit) return;
  const ImVec4 v = gameViewRect();
  ImGui::SetNextWindowPos(ImVec2{v.x + v.z * 0.5f, v.y + 6.0f}, ImGuiCond_Always, ImVec2{0.5f, 0.0f});
  ImGui::SetNextWindowBgAlpha(0.75f);
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking;
  if (ImGui::Begin("###viewswitch", nullptr, flags)) {
    auto button = [&](const char* label, bool active) {
      if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      const bool pressed = ImGui::Button(label, ImVec2{56, 0});
      if (active) ImGui::PopStyleColor();
      return pressed;
    };
    if (button("2D", view2D_)) setView2D(true);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "2D と UI のノードを編集（Ctrl+F1）", "Edit 2D and UI nodes (Ctrl+F1)"));
    ImGui::SameLine();
    if (button("3D", !view2D_)) setView2D(false);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "3D のノードを編集（Ctrl+F2）", "Edit 3D nodes (Ctrl+F2)"));
  }
  ImGui::End();
}

}  // namespace devibe::app
