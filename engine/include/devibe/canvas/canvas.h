#pragma once
// The UI layer: 2D parts drawn on top of the game in screen coordinates
// (like Godot's CanvasLayer). The game is drawn first, then every visible CanvasLayer,
// lowest `layer` number first.
//
// Parts and files use the same shape as Canvas Conductor's export, so a screen designed there
// can be loaded as is:
//   node      = {"type": "Button", "name": "Start", "props": {"text": "はじめる"}, "children": []}
//   part defs = components/*.json  {id, label, category, isContainer, layout{direction, defaultSize},
//                                   props{name: {type, default, min, max}}, targets{...}}
// A .ui.json file is either that bare node tree, or
//   {"format": "devibe-ui", "version": 1, "designSize": [1280, 720], "root": <node>}
// designSize = the screen size the layout was made for; the layer is scaled to fit the window
// (aspect kept, centered). Without it, 1 unit = 1 window pixel.
//
// Layout rules follow Canvas Conductor's preview: containers stack children (HBox = row, others =
// column) with 8 px padding and `gap` (default 8) between them; leaf parts have their defaultSize;
// a container stretches across its parent (full width in a column, full height in a row);
// the root fills the whole screen. ScrollContainer keeps its default height and scrolls its content.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/render/renderer.h"

namespace devibe::canvas {

class FontAtlas;

using PropValue = std::variant<bool, double, std::string>;

struct PropDef {
  std::string type;  // "string" | "bool" | "number" | "color"
  PropValue defaultValue;
  std::optional<double> min, max;
};

enum class Direction : std::uint8_t { Column, Row, None };

struct ComponentDef {
  std::string id, label, category;
  bool isContainer = false;
  Direction direction = Direction::None;
  glm::vec2 defaultSize{100.0f, 30.0f};
  std::map<std::string, PropDef> props;
  std::string targetsJson;  // kept as is ({"gdscript": {...}, "devibe": {...}})
};

// The catalogue of parts. Starts with the built-in set (same as Canvas Conductor's components/).
class ComponentCatalog {
 public:
  ComponentCatalog();  // built-in parts
  // Adds / replaces defs from a folder of components/*.json. Returns how many were read.
  int loadDirectory(const std::string& utf8Path, std::string* error = nullptr);
  bool addFromJson(const std::string& text, std::string* error = nullptr);
  const ComponentDef* find(std::string_view id) const;
  const std::map<std::string, ComponentDef, std::less<>>& all() const { return defs_; }

 private:
  std::map<std::string, ComponentDef, std::less<>> defs_;
};

struct Node {
  std::string type;
  std::string name;
  std::map<std::string, PropValue> props;
  std::vector<Node> children;

  // filled by layout (design units)
  render::Rect rect;
  float scroll = 0.0f;       // ScrollContainer: how far the content is moved up
  float contentHeight = 0.0f;
};

struct UiDocument {
  Node root;
  glm::vec2 designSize{0.0f};  // 0 = window pixels
};

// Reads a Canvas Conductor export or a devibe-ui file. Unknown part types are kept but not drawn.
bool documentFromJson(const std::string& text, UiDocument& out, std::string* error);
// Writes the devibe-ui wrapper; `root` alone is exactly Canvas Conductor's export shape.
std::string documentToJson(const UiDocument& doc);
std::string nodeToJson(const Node& node);

// Colors as Canvas Conductor writes them: "#RGB", "#RRGGBB" or "#RRGGBBAA".
glm::vec4 parseColor(std::string_view text, glm::vec4 fallback = glm::vec4{1.0f});

struct UiInput {
  glm::vec2 mouse{-1.0f};  // window pixels
  bool mouseDown = false, mousePressed = false, mouseReleased = false;
  float wheel = 0.0f;
  std::u32string typed;
  bool backspace = false, enter = false, escape = false;
};

struct UiEvent {
  enum class Kind : std::uint8_t { Pressed, Changed } kind;
  std::string name;  // the node's name
};

// Vertices ready for Renderer::submitOverlay. Texture: 0 = solid / font, else an image.
struct DrawCommand {
  std::size_t firstIndex = 0, indexCount = 0;
  render::Rect clip;
  enum class Source : std::uint8_t { Solid, Font, Image } source = Source::Solid;
  std::string image;     // Image: the source path
  std::string material;  // a material file from the material editor that draws this (not for text); empty: none
  glm::mat3 toCanvas{1.0f};  // with a material: window pixels -> canvas units (so its patterns stay put when the view zooms)
};

struct DrawList {
  std::vector<render::Vertex2D> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<DrawCommand> commands;
  void clear() {
    vertices.clear();
    indices.clear();
    commands.clear();
  }
};

class CanvasLayer {
 public:
  int layer = 1;        // lower layers are drawn first (behind)
  bool visible = true;

  // Replace what the layer shows (also forgets hover / focus).
  void load(UiDocument doc);
  bool loadFile(const std::string& utf8Path, std::string* error);
  const UiDocument& document() const { return document_; }
  UiDocument& document() { return document_; }

  // Window size in pixels. Lays everything out. With a font, text parts grow to fit their words.
  void layout(glm::vec2 windowSize, const ComponentCatalog& catalog, FontAtlas* font = nullptr);
  // Mouse / keyboard for this frame. Returns events (button pressed, value changed).
  std::vector<UiEvent> update(const UiInput& input, const ComponentCatalog& catalog);
  void buildDrawList(DrawList& out, const ComponentCatalog& catalog, FontAtlas& font) const;

  // True when the mouse is over a part (so the game should not use the click).
  bool wantsMouse() const { return hoverBlocks_ || active_ != nullptr; }
  // True while a text field is being typed into.
  bool wantsKeyboard() const { return focus_ != nullptr; }

  Node* find(std::string_view name);
  // Reading / writing part values by name (nullopt / false if there is no such node).
  std::optional<double> number(std::string_view name, std::string_view prop = "value");
  std::optional<bool> flag(std::string_view name, std::string_view prop = "checked");
  std::optional<std::string> text(std::string_view name, std::string_view prop = "text");
  bool set(std::string_view name, std::string_view prop, PropValue value);

  glm::vec2 toDesign(glm::vec2 windowPx) const { return (windowPx - offset_) / scale_; }
  glm::vec2 toWindow(glm::vec2 design) const { return design * scale_ + offset_; }
  float scale() const { return scale_; }
  const Node* hovered() const { return hover_; }

 private:
  UiDocument document_;
  FontAtlas* font_ = nullptr;
  float scale_ = 1.0f;
  glm::vec2 offset_{0.0f};
  glm::vec2 windowSize_{0.0f};
  Node* hover_ = nullptr;
  Node* active_ = nullptr;  // pressed and held
  Node* focus_ = nullptr;   // text field
  bool hoverBlocks_ = false;
};

// Every visible layer, in layer order, sent to the renderer. Keeps the font texture and
// image textures (loaded from disk, relative to imageRoot) on the renderer side.
class CanvasRenderer {
 public:
  explicit CanvasRenderer(render::Renderer& renderer, std::string imageRoot = {});
  void draw(const std::vector<CanvasLayer*>& layers, const ComponentCatalog& catalog, FontAtlas& font);
  // Sends an already built list (e.g. from nodes::CanvasPainter) to the GPU, on top of the 3D picture.
  void submit(const DrawList& list, FontAtlas& font);
  // Commands with a material file are drawn with the material this gives for the path (the
  // material module sets it; an invalid handle or no resolver: drawn the usual way).
  void setMaterialResolver(std::function<render::MaterialHandle(const std::string&)> resolver) { materialResolver_ = std::move(resolver); }

 private:
  render::Renderer& renderer_;
  std::function<render::MaterialHandle(const std::string&)> materialResolver_;
  std::string imageRoot_;
  render::TextureHandle fontTexture_;
  std::map<std::string, render::TextureHandle> images_;
  DrawList list_;
  render::TextureHandle image(const std::string& source);
};

}  // namespace devibe::canvas
