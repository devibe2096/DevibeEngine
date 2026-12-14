// UI layer: parts, files, layout, mouse/keyboard and drawing. See devibe/canvas/canvas.h.
#include "devibe/canvas/canvas.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/canvas/font.h"

namespace devibe::canvas {
namespace {

using nlohmann::json;

#include "builtin_components.inc"

constexpr float kPadding = 8.0f;   // Canvas Conductor preview: padding 8
constexpr float kDefaultGap = 8.0f;
constexpr float kFontSize = 16.0f;

// Look of the parts, close to Canvas Conductor's preview styles.
const glm::vec4 kText = parseColor("#e6e6e6");
const glm::vec4 kButton = parseColor("#2f2f38");
const glm::vec4 kButtonHover = parseColor("#3a3a46");
const glm::vec4 kButtonDown = parseColor("#24242c");
const glm::vec4 kBorder = parseColor("#4a4a55");
const glm::vec4 kAccent = parseColor("#3b82f6");
const glm::vec4 kField = parseColor("#1c1c22");
const glm::vec4 kPlaceholder = parseColor("#8a8a96");

PropValue fromJson(const json& v) {
  if (v.is_boolean()) return v.get<bool>();
  if (v.is_number()) return v.get<double>();
  if (v.is_string()) return v.get<std::string>();
  return v.dump();
}

json toJson(const PropValue& v) {
  if (const bool* b = std::get_if<bool>(&v)) return *b;
  if (const double* d = std::get_if<double>(&v)) {
    if (std::floor(*d) == *d && std::abs(*d) < 1e15) return static_cast<long long>(*d);
    return *d;
  }
  return std::get<std::string>(v);
}

bool readNode(const json& j, Node& out, std::string* error, int depth) {
  if (depth > 64) {
    if (error) *error = "入れ子が深すぎます（64段まで）。";
    return false;
  }
  if (!j.is_object() || !j.contains("type") || !j["type"].is_string()) {
    if (error) *error = "部品に type がありません（Canvas Conductor の書き出しの形 {type, name, props, children}）。";
    return false;
  }
  out.type = j["type"].get<std::string>();
  out.name = j.value("name", out.type);
  out.props.clear();
  if (j.contains("props") && j["props"].is_object()) {
    for (const auto& [k, v] : j["props"].items()) out.props[k] = fromJson(v);
  }
  out.children.clear();
  if (j.contains("children") && j["children"].is_array()) {
    for (const auto& c : j["children"]) {
      Node child;
      if (!readNode(c, child, error, depth + 1)) return false;
      out.children.push_back(std::move(child));
    }
  }
  return true;
}

json writeNode(const Node& n) {
  json props = json::object();
  for (const auto& [k, v] : n.props) props[k] = toJson(v);
  json children = json::array();
  for (const Node& c : n.children) children.push_back(writeNode(c));
  return {{"type", n.type}, {"name", n.name}, {"props", props}, {"children", children}};
}

// ---- prop access ----

const PropValue* rawProp(const Node& n, const ComponentDef* def, std::string_view key) {
  if (auto it = n.props.find(std::string(key)); it != n.props.end()) return &it->second;
  if (def) {
    if (auto it = def->props.find(std::string(key)); it != def->props.end()) return &it->second.defaultValue;
  }
  return nullptr;
}

double numProp(const Node& n, const ComponentDef* def, std::string_view key, double fallback) {
  const PropValue* v = rawProp(n, def, key);
  if (!v) return fallback;
  if (const double* d = std::get_if<double>(v)) return *d;
  if (const bool* b = std::get_if<bool>(v)) return *b ? 1.0 : 0.0;
  try {
    return std::stod(std::get<std::string>(*v));
  } catch (...) {
    return fallback;
  }
}

bool boolProp(const Node& n, const ComponentDef* def, std::string_view key, bool fallback) {
  const PropValue* v = rawProp(n, def, key);
  if (!v) return fallback;
  if (const bool* b = std::get_if<bool>(v)) return *b;
  if (const double* d = std::get_if<double>(v)) return *d != 0.0;
  const std::string& s = std::get<std::string>(*v);
  return s == "true" || s == "1";
}

std::string strProp(const Node& n, const ComponentDef* def, std::string_view key, std::string fallback = {}) {
  const PropValue* v = rawProp(n, def, key);
  if (!v) return fallback;
  if (const std::string* s = std::get_if<std::string>(v)) return *s;
  return toJson(*v).dump();
}

bool isRow(const Node&, const ComponentDef* def) {
  return def && def->direction == Direction::Row;
}

// ---- layout ----

// Set while laying out: lets text parts grow so their words fit (Canvas Conductor lets the text
// spill out of the fixed box instead; growing keeps panels around the text).
FontAtlas* g_layoutFont = nullptr;

glm::vec2 preferred(const Node& n, const ComponentCatalog& cat) {
  const ComponentDef* def = cat.find(n.type);
  if (!def) return {100.0f, 30.0f};
  if (!def->isContainer) {
    glm::vec2 size = def->defaultSize;
    if (g_layoutFont) {
      const int px = static_cast<int>(kFontSize);
      if (n.type == "Label") size.x = std::max(size.x, g_layoutFont->measure(strProp(n, def, "text"), px));
      if (n.type == "Button") size.x = std::max(size.x, g_layoutFont->measure(strProp(n, def, "text"), px) + 24.0f);
      if (n.type == "CheckBox")
        size.x = std::max(size.x, g_layoutFont->measure(strProp(n, def, "text"), px) + 30.0f);
    }
    return size;
  }
  const float gap = static_cast<float>(numProp(n, def, "gap", kDefaultGap));
  const bool row = isRow(n, def);
  glm::vec2 content{0.0f};
  for (std::size_t i = 0; i < n.children.size(); ++i) {
    const glm::vec2 c = preferred(n.children[i], cat);
    if (row) {
      content.x += c.x + (i ? gap : 0.0f);
      content.y = std::max(content.y, c.y);
    } else {
      content.y += c.y + (i ? gap : 0.0f);
      content.x = std::max(content.x, c.x);
    }
  }
  glm::vec2 size = content + glm::vec2{kPadding * 2.0f};
  size.y = std::max(size.y, def->defaultSize.y);  // minHeight
  if (n.type == "ScrollContainer") size.y = def->defaultSize.y;
  return size;
}

void arrange(Node& n, render::Rect rect, const ComponentCatalog& cat) {
  n.rect = rect;
  const ComponentDef* def = cat.find(n.type);
  if (!def || !def->isContainer) return;
  const float gap = static_cast<float>(numProp(n, def, "gap", kDefaultGap));
  const bool row = isRow(n, def);
  const float innerW = std::max(0.0f, rect.w - kPadding * 2.0f);
  const float innerH = std::max(0.0f, rect.h - kPadding * 2.0f);
  float cursor = 0.0f;
  for (std::size_t i = 0; i < n.children.size(); ++i) {
    Node& c = n.children[i];
    const ComponentDef* cdef = cat.find(c.type);
    const glm::vec2 p = preferred(c, cat);
    const bool stretch = cdef && cdef->isContainer;  // alignSelf: stretch
    if (i) cursor += gap;
    render::Rect r;
    if (row) {
      r = {rect.x + kPadding + cursor, rect.y + kPadding, p.x, stretch ? innerH : p.y};
      cursor += p.x;
    } else {
      r = {rect.x + kPadding, rect.y + kPadding + cursor, stretch ? innerW : p.x, p.y};
      cursor += p.y;
    }
    arrange(c, r, cat);
  }
  n.contentHeight = cursor + kPadding * 2.0f;
  if (n.type == "ScrollContainer") {
    n.scroll = std::clamp(n.scroll, 0.0f, std::max(0.0f, n.contentHeight - rect.h));
    // move the content up by the scroll amount
    auto shift = [&](auto&& self, Node& node, float dy) -> void {
      node.rect.y -= dy;
      for (Node& ch : node.children) self(self, ch, dy);
    };
    for (Node& ch : n.children) shift(shift, ch, n.scroll);
  } else {
    n.scroll = 0.0f;
  }
}

bool contains(const render::Rect& r, glm::vec2 p) {
  return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h;
}

render::Rect intersect(const render::Rect& a, const render::Rect& b) {
  const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
  const float x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
  return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

// Topmost node under p (design units), with the path from the root.
void hitPath(Node& n, glm::vec2 p, render::Rect clip, std::vector<Node*>& path, std::vector<Node*>& best) {
  if (!contains(intersect(n.rect, clip), p)) return;
  path.push_back(&n);
  best = path;
  const render::Rect childClip = n.type == "ScrollContainer" ? intersect(clip, n.rect) : clip;
  for (Node& c : n.children) hitPath(c, p, childClip, path, best);
  path.pop_back();
}

bool isInteractive(const std::string& type) {
  return type == "Button" || type == "CheckBox" || type == "Slider" || type == "TextInput";
}

Node* findByName(Node& n, std::string_view name) {
  if (n.name == name) return &n;
  for (Node& c : n.children) {
    if (Node* f = findByName(c, name)) return f;
  }
  return nullptr;
}

std::uint32_t packColor(glm::vec4 c) {
  auto b = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
  return b(c.r) | (b(c.g) << 8) | (b(c.b) << 16) | (b(c.a) << 24);
}

// ---- drawing ----

class Painter {
 public:
  Painter(DrawList& list, FontAtlas& font, float scale, glm::vec2 offset)
      : list_(list), font_(font), scale_(scale), offset_(offset) {}

  render::Rect toWindow(const render::Rect& r) const {
    return {r.x * scale_ + offset_.x, r.y * scale_ + offset_.y, r.w * scale_, r.h * scale_};
  }

  void rect(const render::Rect& designRect, glm::vec4 color, const render::Rect& clip) {
    if (color.a <= 0.0f) return;
    const render::Rect r = toWindow(designRect);
    quad(r, {0, 0}, {1, 1}, color, clip, DrawCommand::Source::Solid, {});
  }

  void frame(const render::Rect& designRect, glm::vec4 color, const render::Rect& clip) {
    const float t = 1.0f / scale_;
    rect({designRect.x, designRect.y, designRect.w, t}, color, clip);
    rect({designRect.x, designRect.y + designRect.h - t, designRect.w, t}, color, clip);
    rect({designRect.x, designRect.y, t, designRect.h}, color, clip);
    rect({designRect.x + designRect.w - t, designRect.y, t, designRect.h}, color, clip);
  }

  void image(const render::Rect& designRect, const std::string& source, const render::Rect& clip) {
    quad(toWindow(designRect), {0, 0}, {1, 1}, glm::vec4{1.0f}, clip, DrawCommand::Source::Image, source);
  }

  float textWidth(const std::string& text) const {
    return font_.measure(text, pixelSize()) / scale_;  // in design units
  }

  // Draws one line; `at` is the top left in design units. Returns the width in design units.
  float text(const std::string& utf8, glm::vec2 at, glm::vec4 color, const render::Rect& clip) {
    const int px = pixelSize();
    const float lineH = font_.lineHeight(px);
    glm::vec2 pen = glm::vec2{at.x * scale_ + offset_.x, at.y * scale_ + offset_.y};
    pen.y += std::round((kFontSize * scale_ - lineH) * 0.5f + font_.ascent(px));
    pen.x = std::round(pen.x);
    const float start = pen.x;
    for (char32_t c : utf8ToUtf32(utf8)) {
      const Glyph& g = font_.glyph(c, px);
      if (g.size.x > 0) {
        quad({pen.x + g.offset.x, pen.y + g.offset.y, g.size.x, g.size.y}, g.uv0, g.uv1, color, clip,
             DrawCommand::Source::Font, {});
      }
      pen.x += g.advance;
    }
    return (pen.x - start) / scale_;
  }

  render::Rect clipToWindow(const render::Rect& designClip) const { return toWindow(designClip); }

 private:
  DrawList& list_;
  FontAtlas& font_;
  float scale_;
  glm::vec2 offset_;

  int pixelSize() const { return std::max(6, static_cast<int>(std::lround(kFontSize * scale_))); }

  void quad(const render::Rect& r, glm::vec2 uv0, glm::vec2 uv1, glm::vec4 color, const render::Rect& designClip,
            DrawCommand::Source source, const std::string& image) {
    const render::Rect clip = toWindow(designClip);
    if (r.x >= clip.x + clip.w || r.y >= clip.y + clip.h || r.x + r.w <= clip.x || r.y + r.h <= clip.y) return;
    DrawCommand* cmd = list_.commands.empty() ? nullptr : &list_.commands.back();
    const bool sameClip = cmd && cmd->clip.x == clip.x && cmd->clip.y == clip.y && cmd->clip.w == clip.w &&
                          cmd->clip.h == clip.h;
    if (!cmd || cmd->source != source || cmd->image != image || !sameClip) {
      DrawCommand c;
      c.firstIndex = list_.indices.size();
      c.clip = clip;
      c.source = source;
      c.image = image;
      list_.commands.push_back(c);
      cmd = &list_.commands.back();
    }
    const auto base = static_cast<std::uint32_t>(list_.vertices.size());
    const std::uint32_t col = packColor(color);
    list_.vertices.push_back({{r.x, r.y}, {uv0.x, uv0.y}, col});
    list_.vertices.push_back({{r.x + r.w, r.y}, {uv1.x, uv0.y}, col});
    list_.vertices.push_back({{r.x + r.w, r.y + r.h}, {uv1.x, uv1.y}, col});
    list_.vertices.push_back({{r.x, r.y + r.h}, {uv0.x, uv1.y}, col});
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) list_.indices.push_back(base + i);
    cmd->indexCount += 6;
  }
};

void drawNode(const Node& n, const ComponentCatalog& cat, Painter& p, render::Rect clip, const Node* hover,
              const Node* active, const Node* focus) {
  const ComponentDef* def = cat.find(n.type);
  if (!def) return;
  const render::Rect& r = n.rect;
  const float textH = kFontSize;
  const float midY = r.y + (r.h - textH) * 0.5f;
  if (n.type == "Panel") {
    p.rect(r, parseColor(strProp(n, def, "background", "#2b2b2b")), clip);
  } else if (n.type == "Label") {
    p.text(strProp(n, def, "text"), {r.x, midY}, parseColor(strProp(n, def, "color", "#ffffff")), clip);
  } else if (n.type == "Button") {
    const bool disabled = boolProp(n, def, "disabled", false);
    glm::vec4 bg = &n == active && &n == hover ? kButtonDown : (&n == hover ? kButtonHover : kButton);
    glm::vec4 fg = kText;
    if (disabled) {
      bg = kButton;
      bg.a *= 0.5f;
      fg.a *= 0.45f;
    }
    p.rect(r, bg, clip);
    p.frame(r, kBorder, clip);
    const std::string t = strProp(n, def, "text");
    p.text(t, {r.x + (r.w - p.textWidth(t)) * 0.5f, midY}, fg, clip);
  } else if (n.type == "CheckBox") {
    const float box = 16.0f;
    const render::Rect b{r.x + 2.0f, r.y + (r.h - box) * 0.5f, box, box};
    p.rect(b, kField, clip);
    p.frame(b, &n == hover ? kAccent : kBorder, clip);
    if (boolProp(n, def, "checked", false)) p.rect({b.x + 3.5f, b.y + 3.5f, box - 7.0f, box - 7.0f}, kAccent, clip);
    p.text(strProp(n, def, "text"), {b.x + box + 8.0f, midY}, kText, clip);
  } else if (n.type == "Slider") {
    const double mn = numProp(n, def, "min", 0.0), mx = numProp(n, def, "max", 100.0);
    const double v = numProp(n, def, "value", mn);
    const float t = mx > mn ? static_cast<float>(std::clamp((v - mn) / (mx - mn), 0.0, 1.0)) : 0.0f;
    const float knobW = 10.0f;
    const float trackX = r.x + knobW * 0.5f, trackW = r.w - knobW;
    p.rect({trackX, r.y + r.h * 0.5f - 2.0f, trackW, 4.0f}, kBorder, clip);
    p.rect({trackX, r.y + r.h * 0.5f - 2.0f, trackW * t, 4.0f}, kAccent, clip);
    p.rect({trackX + trackW * t - knobW * 0.5f, r.y + 2.0f, knobW, r.h - 4.0f},
           &n == hover || &n == active ? glm::vec4{1.0f} : kText, clip);
  } else if (n.type == "TextInput") {
    p.rect(r, kField, clip);
    p.frame(r, &n == focus ? kAccent : kBorder, clip);
    const render::Rect inner{r.x + 6.0f, r.y, r.w - 12.0f, r.h};
    const render::Rect textClip = intersect(clip, inner);
    const std::string t = strProp(n, def, "text");
    float w = 0.0f;
    if (t.empty() && &n != focus) {
      p.text(strProp(n, def, "placeholder"), {inner.x, midY}, kPlaceholder, textClip);
    } else {
      w = p.text(t, {inner.x, midY}, kText, textClip);
    }
    if (&n == focus) p.rect({inner.x + w + 1.0f, midY, 1.5f, textH}, kText, textClip);
  } else if (n.type == "Image") {
    const std::string src = strProp(n, def, "source");
    if (src.empty()) {
      p.rect(r, parseColor("#3a3a46"), clip);
      p.frame(r, kBorder, clip);
      const std::string label = def->label.empty() ? "Image" : def->label;
      p.text(label, {r.x + (r.w - p.textWidth(label)) * 0.5f, r.y + (r.h - textH) * 0.5f}, kPlaceholder, clip);
    } else {
      p.image(r, src, clip);
    }
  }
  const render::Rect childClip = n.type == "ScrollContainer" ? intersect(clip, r) : clip;
  for (const Node& c : n.children) drawNode(c, cat, p, childClip, hover, active, focus);
  if (n.type == "ScrollContainer" && n.contentHeight > r.h + 0.5f) {
    const float barH = std::max(16.0f, r.h * r.h / n.contentHeight);
    const float barY = r.y + (r.h - barH) * (n.scroll / (n.contentHeight - r.h));
    p.rect({r.x + r.w - 5.0f, barY, 3.0f, barH}, glm::vec4{1, 1, 1, 0.35f}, clip);
  }
}

}  // namespace

// ---- colors ----

glm::vec4 parseColor(std::string_view text, glm::vec4 fallback) {
  std::string h(text);
  if (!h.empty() && h[0] == '#') h.erase(0, 1);
  for (char c : h) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return fallback;
  }
  if (h.size() == 3 || h.size() == 4) {
    std::string e;
    for (char c : h) e += {c, c};
    h = e;
  }
  if (h.size() == 6) h += "ff";
  if (h.size() != 8) return fallback;
  glm::vec4 out;
  for (int i = 0; i < 4; ++i) out[i] = static_cast<float>(std::stoi(h.substr(i * 2, 2), nullptr, 16)) / 255.0f;
  return out;
}

// ---- catalog ----

ComponentCatalog::ComponentCatalog() {
  for (const char* text : kBuiltinComponents) addFromJson(text);
}

bool ComponentCatalog::addFromJson(const std::string& text, std::string* error) {
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object() || !j.contains("id") || !j["id"].is_string()) {
    if (error) *error = "部品の定義に id がありません。";
    return false;
  }
  try {
    ComponentDef d;
    d.id = j["id"].get<std::string>();
    d.label = j.value("label", d.id);
    d.category = j.value("category", "");
    d.isContainer = j.value("isContainer", false);
    const json layout = j.value("layout", json::object());
    const std::string dir = layout.value("direction", d.isContainer ? "column" : "none");
    d.direction = dir == "row" ? Direction::Row : dir == "column" ? Direction::Column : Direction::None;
    if (layout.contains("defaultSize") && layout["defaultSize"].is_array() && layout["defaultSize"].size() == 2) {
      d.defaultSize = {layout["defaultSize"][0].get<float>(), layout["defaultSize"][1].get<float>()};
    }
    const json props = j.value("props", json::object());  // keep alive while looping
    for (const auto& [name, p] : props.items()) {
      PropDef pd;
      pd.type = p.value("type", "string");
      pd.defaultValue = p.contains("default") ? fromJson(p["default"]) : PropValue{std::string()};
      if (p.contains("min") && p["min"].is_number()) pd.min = p["min"].get<double>();
      if (p.contains("max") && p["max"].is_number()) pd.max = p["max"].get<double>();
      d.props[name] = pd;
    }
    d.targetsJson = j.value("targets", json::object()).dump();
    defs_[d.id] = std::move(d);
  } catch (const json::exception&) {
    if (error) *error = "部品の定義の中に、形式どおりでない値があります。";
    return false;
  }
  return true;
}

int ComponentCatalog::loadDirectory(const std::string& utf8Path, std::string* error) {
  namespace fs = std::filesystem;
  std::error_code ec;
  int count = 0;
  for (const auto& e : fs::directory_iterator(fs::path(std::u8string(utf8Path.begin(), utf8Path.end())), ec)) {
    if (!e.is_regular_file() || e.path().extension() != ".json") continue;
    std::ifstream f(e.path(), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (addFromJson(ss.str(), error)) ++count;
  }
  if (ec && error) *error = "部品のフォルダを開けません: " + utf8Path;
  return count;
}

const ComponentDef* ComponentCatalog::find(std::string_view id) const {
  auto it = defs_.find(id);
  return it == defs_.end() ? nullptr : &it->second;
}

// ---- files ----

bool documentFromJson(const std::string& text, UiDocument& out, std::string* error) {
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) {
    if (error) *error = "UI ファイルが JSON として読めません。";
    return false;
  }
  try {
    UiDocument doc;
    const json* root = &j;
    if (j.value("format", "") == "devibe-ui") {
      if (!j.contains("root")) {
        if (error) *error = "devibe-ui ファイルに root がありません。";
        return false;
      }
      root = &j["root"];
      if (j.contains("designSize") && j["designSize"].is_array() && j["designSize"].size() == 2) {
        doc.designSize = {j["designSize"][0].get<float>(), j["designSize"][1].get<float>()};
      }
    }
    if (!readNode(*root, doc.root, error, 0)) return false;
    out = std::move(doc);
    return true;
  } catch (const json::exception&) {
    if (error) *error = "UI ファイルの中に、形式どおりでない値があります。";
    return false;
  }
}

std::string nodeToJson(const Node& node) { return writeNode(node).dump(2); }

std::string documentToJson(const UiDocument& doc) {
  json j = {{"format", "devibe-ui"}, {"version", 1}};
  if (doc.designSize.x > 0 && doc.designSize.y > 0) j["designSize"] = {doc.designSize.x, doc.designSize.y};
  j["root"] = writeNode(doc.root);
  return j.dump(2);
}

// ---- layer ----

void CanvasLayer::load(UiDocument doc) {
  document_ = std::move(doc);
  hover_ = active_ = focus_ = nullptr;
  hoverBlocks_ = false;
}

bool CanvasLayer::loadFile(const std::string& utf8Path, std::string* error) {
  std::ifstream f(std::filesystem::path(std::u8string(utf8Path.begin(), utf8Path.end())), std::ios::binary);
  if (!f) {
    if (error) *error = "UI ファイルを開けません: " + utf8Path;
    return false;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  UiDocument doc;
  if (!documentFromJson(ss.str(), doc, error)) return false;
  load(std::move(doc));
  return true;
}

void CanvasLayer::layout(glm::vec2 windowSize, const ComponentCatalog& catalog, FontAtlas* font) {
  windowSize_ = windowSize;
  if (font) font_ = font;
  g_layoutFont = font_;
  glm::vec2 design = document_.designSize;
  if (design.x <= 0 || design.y <= 0) {
    scale_ = 1.0f;
    offset_ = {0, 0};
    design = windowSize;
  } else {
    scale_ = std::min(windowSize.x / design.x, windowSize.y / design.y);
    offset_ = (windowSize - design * scale_) * 0.5f;
  }
  arrange(document_.root, {0, 0, design.x, design.y}, catalog);
  g_layoutFont = nullptr;
}

std::vector<UiEvent> CanvasLayer::update(const UiInput& in, const ComponentCatalog& catalog) {
  std::vector<UiEvent> events;
  if (!visible) {
    hover_ = active_ = focus_ = nullptr;
    hoverBlocks_ = false;
    return events;
  }
  const glm::vec2 p = toDesign(in.mouse);
  std::vector<Node*> path, best;
  hitPath(document_.root, p, document_.root.rect, path, best);
  hover_ = best.empty() ? nullptr : best.back();
  hoverBlocks_ = false;
  if (hover_) {
    const ComponentDef* def = catalog.find(hover_->type);
    if (def && !def->isContainer) hoverBlocks_ = true;
    if (hover_->type == "Panel" && parseColor(strProp(*hover_, def, "background", "#2b2b2b")).a > 0.02f)
      hoverBlocks_ = true;
    if (hover_->type == "ScrollContainer") hoverBlocks_ = true;
  }

  auto setValueFromMouse = [&](Node& n) {
    const ComponentDef* def = catalog.find(n.type);
    const double mn = numProp(n, def, "min", 0.0), mx = numProp(n, def, "max", 100.0);
    const float knobW = 10.0f;
    const float t = std::clamp((p.x - n.rect.x - knobW * 0.5f) / std::max(1.0f, n.rect.w - knobW), 0.0f, 1.0f);
    const double v = mn + (mx - mn) * t;
    if (numProp(n, def, "value", mn) != v) {
      n.props["value"] = v;
      events.push_back({UiEvent::Kind::Changed, n.name});
    }
  };

  if (in.mousePressed) {
    Node* target = hover_ && isInteractive(hover_->type) ? hover_ : nullptr;
    if (target && boolProp(*target, catalog.find(target->type), "disabled", false)) target = nullptr;
    active_ = target;
    focus_ = target && target->type == "TextInput" ? target : nullptr;
    if (active_ && active_->type == "Slider") setValueFromMouse(*active_);
  } else if (in.mouseDown && active_ && active_->type == "Slider") {
    setValueFromMouse(*active_);
  }
  if (in.mouseReleased && active_) {
    if (active_ == hover_) {
      if (active_->type == "Button") {
        events.push_back({UiEvent::Kind::Pressed, active_->name});
      } else if (active_->type == "CheckBox") {
        const bool now = !boolProp(*active_, catalog.find("CheckBox"), "checked", false);
        active_->props["checked"] = now;
        events.push_back({UiEvent::Kind::Changed, active_->name});
      }
    }
    active_ = nullptr;
  }
  if (in.wheel != 0.0f) {
    for (auto it = best.rbegin(); it != best.rend(); ++it) {
      if ((*it)->type == "ScrollContainer") {
        (*it)->scroll -= in.wheel * 40.0f;
        break;
      }
    }
  }
  if (focus_) {
    const ComponentDef* def = catalog.find("TextInput");
    std::u32string t = utf8ToUtf32(strProp(*focus_, def, "text"));
    bool changed = false;
    for (char32_t c : in.typed) {
      if (c >= 32 && c != 127) {
        t += c;
        changed = true;
      }
    }
    if (in.backspace && !t.empty()) {
      t.pop_back();
      changed = true;
    }
    if (changed) {
      focus_->props["text"] = utf32ToUtf8(t);
      events.push_back({UiEvent::Kind::Changed, focus_->name});
    }
    if (in.enter) {
      events.push_back({UiEvent::Kind::Pressed, focus_->name});
      focus_ = nullptr;
    } else if (in.escape) {
      focus_ = nullptr;
    }
  }
  if (in.wheel != 0.0f) layout(windowSize_, catalog);
  return events;
}

void CanvasLayer::buildDrawList(DrawList& out, const ComponentCatalog& catalog, FontAtlas& font) const {
  if (!visible) return;
  Painter painter(out, font, scale_, offset_);
  drawNode(document_.root, catalog, painter, document_.root.rect, hover_, active_, focus_);
}

Node* CanvasLayer::find(std::string_view name) { return findByName(document_.root, name); }

static const ComponentCatalog& builtinCatalog() {
  static const ComponentCatalog catalog;
  return catalog;
}

std::optional<double> CanvasLayer::number(std::string_view name, std::string_view prop) {
  Node* n = find(name);
  if (!n) return std::nullopt;
  return numProp(*n, builtinCatalog().find(n->type), prop, 0.0);
}

std::optional<bool> CanvasLayer::flag(std::string_view name, std::string_view prop) {
  Node* n = find(name);
  if (!n) return std::nullopt;
  return boolProp(*n, builtinCatalog().find(n->type), prop, false);
}

std::optional<std::string> CanvasLayer::text(std::string_view name, std::string_view prop) {
  Node* n = find(name);
  if (!n) return std::nullopt;
  return strProp(*n, builtinCatalog().find(n->type), prop);
}

bool CanvasLayer::set(std::string_view name, std::string_view prop, PropValue value) {
  Node* n = find(name);
  if (!n) return false;
  n->props[std::string(prop)] = std::move(value);
  return true;
}

}  // namespace devibe::canvas
