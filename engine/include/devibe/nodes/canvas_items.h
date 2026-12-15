#pragma once
// Drawing 2D nodes and UI controls (Godot's CanvasItem): the same node tree as 3D, drawn on top of
// the 3D picture (in play) or in the editor's 2D view.
//
// The core knows how to walk the tree, sort by z_index, and turn shapes into vertices. What each
// node class looks like comes from modules (2d, ui): they register a drawer per class, and the ui
// module registers a layout pass that works out every Control's rectangle (anchors, containers).

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>

#include <glm/glm.hpp>

#include "devibe/canvas/canvas.h"
#include "devibe/nodes/node.h"

namespace devibe::canvas {
class FontAtlas;
}

namespace devibe::nodes {

// The game's screen size in canvas units (like Godot's viewport size). The window is fitted to it:
// the shorter side matches, the longer side shows more (Godot's stretch aspect "expand").
inline constexpr glm::vec2 kBaseViewport{1280.0f, 720.0f};

struct CanvasRect {
  glm::vec2 pos{0.0f}, size{0.0f};
  bool contains(glm::vec2 p) const { return p.x >= pos.x && p.y >= pos.y && p.x < pos.x + size.x && p.y < pos.y + size.y; }
};

// Writes shapes into a canvas::DrawList in window pixels. `view` turns canvas units into pixels.
class CanvasPainter {
 public:
  CanvasPainter(canvas::DrawList& out, canvas::FontAtlas* font, const glm::mat3& view, render::Rect clip);
  const glm::mat3& view() const { return view_; }
  // A rectangle in the item's own space, `xf` = the item's canvas transform.
  void rect(const glm::mat3& xf, const CanvasRect& r, glm::vec4 color);
  void frame(const glm::mat3& xf, const CanvasRect& r, glm::vec4 color, float widthPixels = 1.0f);
  void image(const glm::mat3& xf, const CanvasRect& r, const std::string& path, glm::vec4 tint, bool flipX = false,
             bool flipY = false);
  void polygon(const glm::mat3& xf, const std::vector<glm::vec2>& points, glm::vec4 color);  // convex
  // One line of text, top left at `at` (item space). sizeUnits = line height in canvas units.
  void text(const glm::mat3& xf, glm::vec2 at, const std::string& utf8, float sizeUnits, glm::vec4 color);
  glm::vec2 measure(const std::string& utf8, float sizeUnits) const;  // in canvas units
  float lineHeight(float sizeUnits) const;
  void setClip(render::Rect clip) { clip_ = clip; }
  render::Rect clip() const { return clip_; }
  // Shapes and pictures painted from now on are drawn by this material file (text is not).
  // Empty: the usual way. CanvasItems::draw sets it from each node's "material" property.
  void setMaterial(std::string path) { material_ = std::move(path); }
  // True in the editor's 2D view: drawers may add helpers (camera frames, markers) that play hides.
  bool editorView = false;

 private:
  canvas::DrawList& out_;
  canvas::FontAtlas* font_;
  glm::mat3 view_;
  render::Rect clip_;
  std::string material_;
  float viewScale() const;
  void quad(const std::array<glm::vec2, 4>& p, const std::array<glm::vec2, 4>& uv, glm::vec4 color,
            canvas::DrawCommand::Source source, const std::string& image);
};

struct CanvasItemType {
  // Draws the node; `xf` is its canvas transform (Node2D: globalTransform2D, Control: its rectangle's corner).
  std::function<void(const Node&, const glm::mat3& xf, CanvasPainter&)> draw;
  // The area in the node's own space (for clicking it and the selection box). Controls use their rectangle.
  std::function<std::optional<CanvasRect>(const Node&)> bounds;
};

// One per program, like ClassDB. Modules fill it in when they register.
class CanvasItems {
 public:
  static CanvasItems& instance();

  void registerType(const std::string& cls, CanvasItemType type);
  // A pass run before drawing (the ui module lays out the controls here).
  void registerLayout(std::function<void(SceneTree&, glm::vec2 viewport, canvas::FontAtlas*)> pass);
  void layout(SceneTree& tree, glm::vec2 viewport, canvas::FontAtlas* font);

  // Draws every visible 2D / UI node, lowest z_index first, then in tree order.
  void draw(const SceneTree& tree, CanvasPainter& painter) const;
  // The top-most node under a point (canvas units), or kNoNode.
  NodeId pick(const SceneTree& tree, glm::vec2 point) const;
  // The node's transform on the canvas and its corners (for the selection box).
  glm::mat3 transformOf(const Node& n) const;
  std::optional<std::array<glm::vec2, 4>> corners(const Node& n) const;
  std::optional<CanvasRect> boundsOf(const Node& n) const;

  // Rectangles of Controls in canvas units, written by the ui layout pass.
  std::unordered_map<NodeId, CanvasRect> controlRects;
  // The canvas size used by the last layout.
  glm::vec2 viewport = kBaseViewport;
  // The 2D camera in play (applied to Node2D items, not to UI controls). Identity in the editor.
  glm::mat3 camera2D{1.0f};

  // The canvas -> window transform for play: fit kBaseViewport into the window (stretch "expand").
  static glm::mat3 fitToWindow(glm::vec2 windowSize, glm::vec2* viewportOut = nullptr);

 private:
  const CanvasItemType* typeFor(const std::string& cls) const;
  std::map<std::string, CanvasItemType> types_;
  std::vector<std::function<void(SceneTree&, glm::vec2, canvas::FontAtlas*)>> layouts_;
  std::vector<const Node*> drawOrder(const SceneTree& tree) const;
};

glm::mat3 translate2D(glm::vec2 t);
glm::mat3 scale2D(glm::vec2 s);

}  // namespace devibe::nodes
