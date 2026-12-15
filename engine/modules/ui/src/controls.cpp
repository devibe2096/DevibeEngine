#include "devibe/ui_nodes/controls.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "devibe/canvas/font.h"
#include "devibe/nodes/transform.h"

namespace devibe::ui_nodes {

using nodes::CanvasItems;
using nodes::CanvasItemType;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Family;
using nodes::Node;
using nodes::NodeId;
using nodes::prop;
using nodes::PropertyInfo;
using nodes::rangeProp;

namespace {

// size flags (index of the enum): fill, expand+fill, begin, center, end, expand+center
enum SizeFlag { kFill = 0, kExpandFill = 1, kBegin = 2, kCenter = 3, kEnd = 4, kExpandCenter = 5 };
bool expands(int f) { return f == kExpandFill || f == kExpandCenter; }

bool applyingPreset = false;
NodeId g_hover = nodes::kNoNode, g_pressed = nodes::kNoNode;

PropertyInfo intProp(std::string name, int def, float min, float max, std::string labelJa, std::string group) {
  PropertyInfo p = rangeProp(std::move(name), static_cast<float>(def), min, max, 1.0f, std::move(labelJa), std::move(group));
  p.type = nodes::ValueType::Int;
  p.def = def;
  return p;
}

bool isControl(const Node& n) { return n.family() == Family::Control; }

std::vector<const Node*> controlKids(const Node& n) {
  std::vector<const Node*> out;
  for (const auto& c : n.children())
    if (isControl(*c) && c->getBool("visible")) out.push_back(c.get());
  return out;
}

std::vector<std::string> lines(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream ss(text);
  for (std::string l; std::getline(ss, l);) out.push_back(l);
  if (out.empty()) out.emplace_back();
  return out;
}

glm::vec2 textSize(canvas::FontAtlas* font, const std::string& text, int px) {
  glm::vec2 size{0.0f};
  for (const std::string& l : lines(text)) {
    const float w = font && font->loaded() ? font->measure(l, px) : static_cast<float>(l.size()) * px * 0.5f;
    const float h = font && font->loaded() ? font->lineHeight(px) : static_cast<float>(px);
    size.x = std::max(size.x, w);
    size.y += h;
  }
  return size;
}

glm::vec4 effectiveModulate(const Node& n) {
  glm::vec4 m{1.0f};
  for (const Node* p = &n; p; p = p->parent())
    if (p->isA("CanvasItem")) m *= p->getColor("modulate");
  return m;
}

struct Layout {
  canvas::FontAtlas* font;
  std::unordered_map<NodeId, CanvasRect>& rects;

  CanvasRect anchored(const Node& c, const CanvasRect& parent) {
    const glm::vec2 a0{c.getFloat("anchor_left"), c.getFloat("anchor_top")};
    const glm::vec2 a1{c.getFloat("anchor_right"), c.getFloat("anchor_bottom")};
    const glm::vec2 o0{c.getFloat("offset_left"), c.getFloat("offset_top")};
    const glm::vec2 o1{c.getFloat("offset_right"), c.getFloat("offset_bottom")};
    glm::vec2 p0 = parent.pos + a0 * parent.size + o0;
    const glm::vec2 p1 = parent.pos + a1 * parent.size + o1;
    const glm::vec2 want = p1 - p0;
    const glm::vec2 size = glm::max(want, minimumSize(c, font));
    // Too small for its contents: grow away from the anchor (right of a left anchor, both ways
    // around a middle anchor, left of a right anchor), like Godot's grow direction from presets.
    for (int i = 0; i < 2; ++i) {
      const float extra = size[i] - want[i];
      if (extra <= 0.0f || a0[i] != a1[i]) continue;
      if (a0[i] >= 1.0f) p0[i] -= extra;
      else if (a0[i] > 0.0f) p0[i] -= extra * 0.5f;
    }
    return {p0, size};
  }

  // A child in a container's slot: fill it, or keep the minimum size and align (per axis).
  CanvasRect fitInSlot(const Node& c, const CanvasRect& slot, bool horizontal, bool vertical) {
    const glm::vec2 min = minimumSize(c, font);
    CanvasRect r = slot;
    auto axis = [&](int i, int flag) {
      if (flag == kFill || flag == kExpandFill) return;
      const float extra = std::max(0.0f, slot.size[i] - min[i]);
      r.size[i] = std::min(min[i], slot.size[i]);
      r.pos[i] = slot.pos[i] + (flag == kBegin ? 0.0f : flag == kEnd ? extra : extra * 0.5f);
    };
    if (horizontal) axis(0, c.getInt("size_flags_horizontal"));
    if (vertical) axis(1, c.getInt("size_flags_vertical"));
    return r;
  }

  void place(const Node& n, const CanvasRect& rect) {
    rects[n.id()] = rect;
    const std::string& t = n.type();
    const auto kids = controlKids(n);
    if (t == "VBoxContainer" || t == "HBoxContainer") {
      const int ax = t == "VBoxContainer" ? 1 : 0;  // the axis children are stacked along
      const float sep = static_cast<float>(n.getInt("separation"));
      float totalMin = kids.empty() ? 0.0f : sep * static_cast<float>(kids.size() - 1);
      float ratioSum = 0.0f;
      for (const Node* k : kids) {
        totalMin += minimumSize(*k, font)[ax];
        if (expands(k->getInt(ax == 1 ? "size_flags_vertical" : "size_flags_horizontal")))
          ratioSum += std::max(0.0f, k->getFloat("size_flags_stretch_ratio"));
      }
      const float extra = std::max(0.0f, rect.size[ax] - totalMin);
      float cursor = rect.pos[ax];
      if (ratioSum <= 0.0f) {
        const int align = n.getInt("alignment");  // 0 begin, 1 center, 2 end
        cursor += align == 1 ? extra * 0.5f : align == 2 ? extra : 0.0f;
      }
      for (const Node* k : kids) {
        float len = minimumSize(*k, font)[ax];
        if (ratioSum > 0.0f && expands(k->getInt(ax == 1 ? "size_flags_vertical" : "size_flags_horizontal")))
          len += extra * std::max(0.0f, k->getFloat("size_flags_stretch_ratio")) / ratioSum;
        CanvasRect slot = rect;
        slot.pos[ax] = cursor;
        slot.size[ax] = len;
        place(*k, fitInSlot(*k, slot, ax == 1, ax == 0));
        cursor += len + sep;
      }
      return;
    }
    if (t == "GridContainer") {
      const int cols = std::max(1, n.getInt("columns"));
      const float hs = static_cast<float>(n.getInt("h_separation")), vs = static_cast<float>(n.getInt("v_separation"));
      const std::size_t rows = (kids.size() + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols);
      std::vector<float> colW(static_cast<std::size_t>(cols), 0.0f), rowH(rows, 0.0f);
      std::vector<bool> colExpand(static_cast<std::size_t>(cols), false);
      for (std::size_t i = 0; i < kids.size(); ++i) {
        const glm::vec2 m = minimumSize(*kids[i], font);
        const std::size_t c = i % static_cast<std::size_t>(cols), r = i / static_cast<std::size_t>(cols);
        colW[c] = std::max(colW[c], m.x);
        rowH[r] = std::max(rowH[r], m.y);
        if (expands(kids[i]->getInt("size_flags_horizontal"))) colExpand[c] = true;
      }
      float usedW = hs * static_cast<float>(cols - 1);
      int expanding = 0;
      for (std::size_t c = 0; c < colW.size(); ++c) {
        usedW += colW[c];
        if (colExpand[c]) ++expanding;
      }
      const float extraW = std::max(0.0f, rect.size.x - usedW);
      for (std::size_t c = 0; c < colW.size(); ++c)
        if (colExpand[c]) colW[c] += extraW / static_cast<float>(expanding);
      float y = rect.pos.y;
      for (std::size_t r = 0; r < rows; ++r) {
        float x = rect.pos.x;
        for (std::size_t c = 0; c < colW.size(); ++c) {
          const std::size_t i = r * static_cast<std::size_t>(cols) + c;
          if (i >= kids.size()) break;
          place(*kids[i], fitInSlot(*kids[i], {{x, y}, {colW[c], rowH[r]}}, true, true));
          x += colW[c] + hs;
        }
        y += rowH[r] + vs;
      }
      return;
    }
    if (t == "MarginContainer" || t == "PanelContainer") {
      glm::vec4 m = t == "MarginContainer"
                        ? glm::vec4{n.getFloat("margin_left"), n.getFloat("margin_top"), n.getFloat("margin_right"), n.getFloat("margin_bottom")}
                        : glm::vec4{n.getFloat("padding")};
      const CanvasRect inner{rect.pos + glm::vec2{m.x, m.y}, glm::max(rect.size - glm::vec2{m.x + m.z, m.y + m.w}, glm::vec2{0.0f})};
      for (const Node* k : kids) place(*k, fitInSlot(*k, inner, true, true));
      return;
    }
    if (t == "CenterContainer") {
      for (const Node* k : kids) {
        const glm::vec2 min = minimumSize(*k, font);
        place(*k, {rect.pos + (rect.size - min) * 0.5f, min});
      }
      return;
    }
    for (const Node* k : kids) place(*k, anchored(*k, rect));  // not a container: anchors
  }
};

// ---------------------------------------------------------------- drawing

void drawText(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r, const std::string& text, float size, glm::vec4 color,
              int hAlign, int vAlign) {
  const auto ls = lines(text);
  const float lh = p.lineHeight(size);
  const float total = lh * static_cast<float>(ls.size());
  float y = r.pos.y + (vAlign == 1 ? (r.size.y - total) * 0.5f : vAlign == 2 ? r.size.y - total : 0.0f);
  for (const std::string& l : ls) {
    const float w = p.measure(l, size).x;
    const float x = r.pos.x + (hAlign == 1 ? (r.size.x - w) * 0.5f : hAlign == 2 ? r.size.x - w : 0.0f);
    p.text(xf, {x, y}, l, size, color);
    y += lh;
  }
}

void drawBox(CanvasPainter& p, const glm::mat3& xf, const CanvasRect& r, glm::vec4 bg, glm::vec4 border, float bw) {
  p.rect(xf, r, bg);
  if (bw > 0.0f && border.a > 0.0f) {
    p.rect(xf, {r.pos, {r.size.x, bw}}, border);
    p.rect(xf, {{r.pos.x, r.pos.y + r.size.y - bw}, {r.size.x, bw}}, border);
    p.rect(xf, {r.pos, {bw, r.size.y}}, border);
    p.rect(xf, {{r.pos.x + r.size.x - bw, r.pos.y}, {bw, r.size.y}}, border);
  }
}

CanvasRect localRect(const Node& n) {
  auto& rects = CanvasItems::instance().controlRects;
  auto it = rects.find(n.id());
  return {glm::vec2{0.0f}, it == rects.end() ? glm::vec2{0.0f} : it->second.size};
}

void registerDrawers() {
  CanvasItems& items = CanvasItems::instance();
  auto noBounds = std::function<std::optional<CanvasRect>(const Node&)>{};
  items.registerType("ColorRect", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                     p.rect(xf, localRect(n), n.getColor("color") * effectiveModulate(n));
                                   }, noBounds});
  auto panel = [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
    const glm::vec4 m = effectiveModulate(n);
    drawBox(p, xf, localRect(n), n.getColor("bg_color") * m, n.getColor("border_color") * m, n.getFloat("border_width"));
  };
  items.registerType("Panel", {panel, noBounds});
  items.registerType("PanelContainer", {panel, noBounds});
  items.registerType("Label", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                 drawText(p, xf, localRect(n), n.getString("text"), static_cast<float>(n.getInt("font_size")),
                                          n.getColor("font_color") * effectiveModulate(n), n.getInt("horizontal_alignment"),
                                          n.getInt("vertical_alignment"));
                               }, noBounds});
  items.registerType("Button", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                  const glm::vec4 m = effectiveModulate(n);
                                  const bool disabled = n.getBool("disabled");
                                  const char* bg = disabled ? "disabled_color"
                                                   : g_pressed == n.id() && g_hover == n.id() ? "pressed_color"
                                                   : g_hover == n.id() ? "hover_color" : "normal_color";
                                  const CanvasRect r = localRect(n);
                                  drawBox(p, xf, r, n.getColor(bg) * m, n.getColor("border_color") * m, 2.0f);
                                  drawText(p, xf, r, n.getString("text"), static_cast<float>(n.getInt("font_size")),
                                           n.getColor("font_color") * m * (disabled ? glm::vec4{1, 1, 1, 0.5f} : glm::vec4{1.0f}), 1, 1);
                                }, noBounds});
  items.registerType("CheckBox", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                    const glm::vec4 m = effectiveModulate(n);
                                    const CanvasRect r = localRect(n);
                                    const float fs = static_cast<float>(n.getInt("font_size"));
                                    const float box = fs;
                                    const CanvasRect b{{r.pos.x + 4.0f, r.pos.y + (r.size.y - box) * 0.5f}, {box, box}};
                                    drawBox(p, xf, b, glm::vec4{0.12f, 0.13f, 0.16f, 1.0f} * m,
                                            (g_hover == n.id() ? glm::vec4{1.0f} : glm::vec4{0.7f, 0.7f, 0.75f, 1.0f}) * m, 2.0f);
                                    if (n.getBool("button_pressed"))
                                      p.rect(xf, {b.pos + glm::vec2{box * 0.22f}, glm::vec2{box * 0.56f}}, n.getColor("check_color") * m);
                                    drawText(p, xf, {{b.pos.x + box + 8.0f, r.pos.y}, {r.size.x - box - 12.0f, r.size.y}},
                                             n.getString("text"), fs, n.getColor("font_color") * m, 0, 1);
                                  }, noBounds});
  items.registerType("TextureRect", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                       p.image(xf, localRect(n), n.getString("texture"), effectiveModulate(n),
                                               n.getBool("flip_h"), n.getBool("flip_v"));
                                     }, noBounds});
  items.registerType("ProgressBar", {[](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
                                       const glm::vec4 m = effectiveModulate(n);
                                       const CanvasRect r = localRect(n);
                                       const float lo = n.getFloat("min_value"), hi = n.getFloat("max_value");
                                       const float t = hi > lo ? std::clamp((n.getFloat("value") - lo) / (hi - lo), 0.0f, 1.0f) : 0.0f;
                                       drawBox(p, xf, r, n.getColor("bg_color") * m, glm::vec4{0, 0, 0, 0.6f} * m, 1.0f);
                                       p.rect(xf, {r.pos + glm::vec2{2.0f}, {std::max(0.0f, (r.size.x - 4.0f) * t), r.size.y - 4.0f}},
                                              n.getColor("fill_color") * m);
                                       if (n.getBool("show_percentage"))
                                         drawText(p, xf, r, std::to_string(static_cast<int>(std::lround(t * 100.0f))) + "%",
                                                  std::max(10.0f, r.size.y * 0.6f), n.getColor("font_color") * m, 1, 1);
                                     }, noBounds});
}

const std::vector<std::string> kSizeFlags = {"埋める", "広げて埋める", "始めに寄せる", "真ん中", "終わりに寄せる", "広げて真ん中"};
const std::vector<std::string> kHAlign = {"左", "真ん中", "右"};
const std::vector<std::string> kVAlign = {"上", "真ん中", "下"};

}  // namespace

const std::vector<std::string>& presetNames() {
  static const std::vector<std::string> names = {
      "自由（数値で決める）", "左上", "右上", "左下", "右下", "左の真ん中", "上の真ん中", "右の真ん中", "下の真ん中",
      "真ん中", "左に縦いっぱい", "上に横いっぱい", "右に縦いっぱい", "下に横いっぱい", "縦の真ん中に縦いっぱい",
      "横の真ん中に横いっぱい", "全体"};
  return names;
}

void applyPreset(Node& n, Preset preset, glm::vec2 size) {
  if (preset == Preset::Custom) return;
  struct A { float l, t, r, b; };
  static const A table[] = {
      {0, 0, 0, 0},        // Custom (unused)
      {0, 0, 0, 0},        {1, 0, 1, 0},     {0, 1, 0, 1},     {1, 1, 1, 1},  // corners
      {0, .5f, 0, .5f},    {.5f, 0, .5f, 0}, {1, .5f, 1, .5f}, {.5f, 1, .5f, 1},
      {.5f, .5f, .5f, .5f},                                                  // center
      {0, 0, 0, 1},        {0, 0, 1, 0},     {1, 0, 1, 1},     {0, 1, 1, 1},  // wide
      {0, .5f, 1, .5f},    {.5f, 0, .5f, 1}, {0, 0, 1, 1}};
  const A a = table[static_cast<int>(preset)];
  auto offsets = [&](float a0, float a1, float len, float& o0, float& o1) {
    if (a0 != a1) { o0 = 0.0f; o1 = 0.0f; return; }  // stretched: fill between the anchors
    if (a0 == 0.0f) { o0 = 0.0f; o1 = len; }
    else if (a0 == 1.0f) { o0 = -len; o1 = 0.0f; }
    else { o0 = -len * 0.5f; o1 = len * 0.5f; }
  };
  float ol, or_, ot, ob;
  offsets(a.l, a.r, size.x, ol, or_);
  offsets(a.t, a.b, size.y, ot, ob);
  applyingPreset = true;
  n.set("anchor_left", a.l);
  n.set("anchor_top", a.t);
  n.set("anchor_right", a.r);
  n.set("anchor_bottom", a.b);
  n.set("offset_left", ol);
  n.set("offset_top", ot);
  n.set("offset_right", or_);
  n.set("offset_bottom", ob);
  applyingPreset = false;
}

glm::vec2 minimumSize(const Node& n, canvas::FontAtlas* font) {
  glm::vec2 content{0.0f};
  const std::string& t = n.type();
  const int fs = std::max(1, n.getInt("font_size"));
  if (t == "Label") content = textSize(font, n.getString("text"), fs);
  else if (t == "Button") content = textSize(font, n.getString("text"), fs) + glm::vec2{24.0f, 12.0f};
  else if (t == "CheckBox") {
    const glm::vec2 ts = textSize(font, n.getString("text"), fs);
    content = {ts.x + fs + 16.0f, std::max(ts.y, static_cast<float>(fs)) + 8.0f};
  } else if (t == "ProgressBar") content = {32.0f, 24.0f};
  else if (t == "VBoxContainer" || t == "HBoxContainer") {
    const int ax = t == "VBoxContainer" ? 1 : 0;
    const auto kids = controlKids(n);
    for (const Node* k : kids) {
      const glm::vec2 m = minimumSize(*k, font);
      content[ax] += m[ax];
      content[1 - ax] = std::max(content[1 - ax], m[1 - ax]);
    }
    if (kids.size() > 1) content[ax] += static_cast<float>(n.getInt("separation")) * static_cast<float>(kids.size() - 1);
  } else if (t == "GridContainer") {
    const int cols = std::max(1, n.getInt("columns"));
    const auto kids = controlKids(n);
    std::vector<float> colW(static_cast<std::size_t>(cols), 0.0f);
    std::vector<float> rowH((kids.size() + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols), 0.0f);
    for (std::size_t i = 0; i < kids.size(); ++i) {
      const glm::vec2 m = minimumSize(*kids[i], font);
      colW[i % static_cast<std::size_t>(cols)] = std::max(colW[i % static_cast<std::size_t>(cols)], m.x);
      rowH[i / static_cast<std::size_t>(cols)] = std::max(rowH[i / static_cast<std::size_t>(cols)], m.y);
    }
    for (float w : colW) content.x += w;
    for (float h : rowH) content.y += h;
    content.x += static_cast<float>(n.getInt("h_separation")) * static_cast<float>(cols - 1);
    if (rowH.size() > 1) content.y += static_cast<float>(n.getInt("v_separation")) * static_cast<float>(rowH.size() - 1);
  } else if (t == "MarginContainer" || t == "PanelContainer" || t == "CenterContainer") {
    for (const Node* k : controlKids(n)) content = glm::max(content, minimumSize(*k, font));
    if (t == "MarginContainer")
      content += glm::vec2{n.getFloat("margin_left") + n.getFloat("margin_right"), n.getFloat("margin_top") + n.getFloat("margin_bottom")};
    if (t == "PanelContainer") content += glm::vec2{2.0f * n.getFloat("padding")};
  }
  return glm::max(content, n.getVec2("custom_minimum_size"));
}

void layoutControls(nodes::SceneTree& tree, glm::vec2 viewport, canvas::FontAtlas* font) {
  auto& rects = CanvasItems::instance().controlRects;
  rects.clear();
  Layout l{font, rects};
  const CanvasRect screen{glm::vec2{0.0f}, viewport};
  for (const Node* n : tree.all()) {
    if (!isControl(*n)) continue;
    if (n->parent() && isControl(*n->parent())) continue;  // placed by its parent
    l.place(*n, l.anchored(*n, screen));
  }
}

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("Control")) return;

  auto markCustom = [](Node& n) {
    if (!applyingPreset) n.set("anchors_preset", 0);
  };
  PropertyInfo preset = enumProp("anchors_preset", 1, presetNames(), "置き方（アンカー）", "配置");
  preset.onChanged = [](Node& n) {
    if (applyingPreset) return;
    auto& rects = CanvasItems::instance().controlRects;
    auto it = rects.find(n.id());
    const glm::vec2 size = it != rects.end() ? it->second.size
                                             : glm::vec2{n.getFloat("offset_right") - n.getFloat("offset_left"),
                                                         n.getFloat("offset_bottom") - n.getFloat("offset_top")};
    applyPreset(n, static_cast<Preset>(n.getInt("anchors_preset")), size);
  };
  std::vector<PropertyInfo> layout = {preset};
  for (const char* a : {"anchor_left", "anchor_top", "anchor_right", "anchor_bottom"}) {
    layout.push_back(rangeProp(a, 0.0f, 0.0f, 1.0f, 0.01f, std::string("アンカー ") + (a + 7), "配置"));
    layout.back().onChanged = markCustom;
  }
  const float defOffsets[] = {0.0f, 0.0f, 160.0f, 48.0f};
  int i = 0;
  for (const char* o : {"offset_left", "offset_top", "offset_right", "offset_bottom"}) {
    layout.push_back(prop(o, defOffsets[i++], std::string("ずらし ") + (o + 7), "配置"));
    layout.back().step = 1.0f;
    layout.back().onChanged = markCustom;
  }
  layout.push_back(prop("custom_minimum_size", glm::vec2{0.0f}, "最小の大きさ", "配置"));
  layout.push_back(enumProp("size_flags_horizontal", kFill, kSizeFlags, "横の広がり（箱の中）", "配置"));
  layout.push_back(enumProp("size_flags_vertical", kFill, kSizeFlags, "縦の広がり（箱の中）", "配置"));
  layout.push_back(rangeProp("size_flags_stretch_ratio", 1.0f, 0.0f, 100.0f, 0.1f, "広がる割合", "配置"));
  layout.push_back(enumProp("mouse_filter", 0, {"止める", "通す", "無視"}, "マウス", "操作"));

  ClassInfo control;
  control.name = "Control";
  control.parent = "CanvasItem";
  control.labelJa = "UI の箱";
  control.descriptionJa = "UI の部品の土台。アンカー（親のどこに付くか）とずらし（px）で置く。何も描かない";
  control.module = "ui";
  control.family = Family::Control;
  control.properties = layout;
  db.registerClass(control);

  auto add = [&](const char* name, const char* parent, const char* label, const char* desc, std::vector<PropertyInfo> props,
                 bool canCreate = true) {
    ClassInfo c;
    c.name = name;
    c.parent = parent;
    c.labelJa = label;
    c.descriptionJa = desc;
    c.module = "ui";
    c.family = Family::Control;
    c.canCreate = canCreate;
    c.properties = std::move(props);
    db.registerClass(c);
  };
  const auto text = [](std::string def) {
    PropertyInfo p = prop("text", std::move(def), "文字", "文字");
    p.hint = nodes::Hint::Multiline;
    return p;
  };
  const auto fontSize = [&](int def) { return intProp("font_size", def, 6, 256, "文字の大きさ（px）", "文字"); };
  PropertyInfo ignoreMouse = enumProp("mouse_filter", 2, {"止める", "通す", "無視"}, "マウス", "操作");

  add("ColorRect", "Control", "色の四角", "色で塗った四角", {prop("color", glm::vec4{1.0f}, "色", "見た目")});
  add("Panel", "Control", "パネル", "枠つきの背景",
      {prop("bg_color", glm::vec4{0.15f, 0.17f, 0.22f, 0.9f}, "背景の色", "見た目"),
       prop("border_color", glm::vec4{0.45f, 0.5f, 0.6f, 1.0f}, "枠の色", "見た目"),
       rangeProp("border_width", 2.0f, 0.0f, 32.0f, 1.0f, "枠の太さ", "見た目")});
  add("Label", "Control", "文字", "文字を出す（改行もできる）",
      {text("文字"), fontSize(24), prop("font_color", glm::vec4{1.0f}, "文字の色", "文字"),
       enumProp("horizontal_alignment", 0, kHAlign, "横のそろえ", "文字"), enumProp("vertical_alignment", 0, kVAlign, "縦のそろえ", "文字"),
       ignoreMouse});
  add("Button", "Control", "ボタン", "押せるボタン。プレイ中に押すと「押された」が分かる",
      {text("ボタン"), fontSize(22), prop("font_color", glm::vec4{1.0f}, "文字の色", "文字"),
       prop("normal_color", glm::vec4{0.22f, 0.36f, 0.62f, 1.0f}, "ふだんの色", "見た目"),
       prop("hover_color", glm::vec4{0.3f, 0.47f, 0.78f, 1.0f}, "マウスが乗った色", "見た目"),
       prop("pressed_color", glm::vec4{0.15f, 0.25f, 0.45f, 1.0f}, "押している色", "見た目"),
       prop("disabled_color", glm::vec4{0.3f, 0.3f, 0.32f, 1.0f}, "使えない色", "見た目"),
       prop("border_color", glm::vec4{0.85f, 0.9f, 1.0f, 0.6f}, "枠の色", "見た目"), prop("disabled", false, "使えなくする", "操作")});
  add("CheckBox", "Control", "チェックボックス", "押すとオン・オフが切り替わる",
      {text("チェック"), fontSize(22), prop("font_color", glm::vec4{1.0f}, "文字の色", "文字"),
       prop("button_pressed", false, "オン", "操作"), prop("check_color", glm::vec4{0.4f, 0.85f, 0.5f, 1.0f}, "印の色", "見た目")});
  PropertyInfo tex = prop("texture", std::string{}, "絵のファイル", "絵");
  tex.hint = nodes::Hint::File;
  tex.filter = ".png;.jpg;.bmp;.tga";
  add("TextureRect", "Control", "絵", "絵を四角に合わせて出す",
      {tex, prop("flip_h", false, "左右反転", "絵"), prop("flip_v", false, "上下反転", "絵"), ignoreMouse});
  add("ProgressBar", "Control", "ゲージ", "最小から最大までのどこかを棒で見せる（HP など）",
      {prop("min_value", 0.0f, "最小", "値"), prop("max_value", 100.0f, "最大", "値"), prop("value", 50.0f, "値", "値"),
       prop("show_percentage", true, "％を出す", "見た目"), prop("bg_color", glm::vec4{0.1f, 0.1f, 0.12f, 0.85f}, "背景の色", "見た目"),
       prop("fill_color", glm::vec4{0.35f, 0.8f, 0.45f, 1.0f}, "棒の色", "見た目"), prop("font_color", glm::vec4{1.0f}, "文字の色", "見た目")});

  add("Container", "Control", "並べる箱", "子を自動で並べる箱の土台", {ignoreMouse}, false);
  PropertyInfo sep = intProp("separation", 8, 0, 512, "すき間（px）", "並べ方");
  PropertyInfo align = enumProp("alignment", 0, {"始め", "真ん中", "終わり"}, "寄せ方", "並べ方");
  add("VBoxContainer", "Container", "縦に並べる箱", "子を上から下へ並べる（広げて埋めるで残りを分ける）", {sep, align});
  add("HBoxContainer", "Container", "横に並べる箱", "子を左から右へ並べる", {sep, align});
  add("GridContainer", "Container", "表に並べる箱", "子を列の数で折り返して並べる",
      {intProp("columns", 2, 1, 64, "列の数", "並べ方"), intProp("h_separation", 8, 0, 512, "横のすき間", "並べ方"),
       intProp("v_separation", 8, 0, 512, "縦のすき間", "並べ方")});
  add("MarginContainer", "Container", "余白の箱", "子のまわりに余白をとる",
      {prop("margin_left", 8.0f, "左の余白", "余白"), prop("margin_top", 8.0f, "上の余白", "余白"),
       prop("margin_right", 8.0f, "右の余白", "余白"), prop("margin_bottom", 8.0f, "下の余白", "余白")});
  add("CenterContainer", "Container", "真ん中に置く箱", "子を最小の大きさで真ん中に置く", {});
  add("PanelContainer", "Container", "パネルの箱", "背景つきで、子を中いっぱいに置く",
      {prop("bg_color", glm::vec4{0.15f, 0.17f, 0.22f, 0.9f}, "背景の色", "見た目"),
       prop("border_color", glm::vec4{0.45f, 0.5f, 0.6f, 1.0f}, "枠の色", "見た目"),
       rangeProp("border_width", 2.0f, 0.0f, 32.0f, 1.0f, "枠の太さ", "見た目"), prop("padding", 12.0f, "内側の余白", "見た目")});

  registerDrawers();
  CanvasItems::instance().registerLayout(layoutControls);
}

// ---------------------------------------------------------------- pointer

namespace {
const Node* hitControl(const nodes::SceneTree& tree, glm::vec2 pos, bool clickableOnly) {
  const auto& rects = CanvasItems::instance().controlRects;
  const Node* best = nullptr;
  int bestZ = -1000000;
  int order = 0, bestOrder = -1;
  for (const Node* n : tree.all()) {
    ++order;
    if (!isControl(*n) || !nodes::isVisibleInTree(*n) || n->getInt("mouse_filter") == 2) continue;
    if (clickableOnly && n->type() != "Button" && n->type() != "CheckBox") continue;
    auto it = rects.find(n->id());
    if (it == rects.end() || !it->second.contains(pos)) continue;
    int z = 0;
    for (const Node* p = n; p; p = p->parent())
      if (p->isA("CanvasItem")) z += p->getInt("z_index");
    if (z > bestZ || (z == bestZ && order > bestOrder)) {
      best = n;
      bestZ = z;
      bestOrder = order;
    }
  }
  return best;
}
}  // namespace

bool pointerOverUi(const nodes::SceneTree& tree, glm::vec2 position) {
  const Node* n = hitControl(tree, position, false);
  return n && n->getInt("mouse_filter") == 0;
}

void resetInteraction() {
  g_hover = nodes::kNoNode;
  g_pressed = nodes::kNoNode;
}

std::vector<std::string> processPointer(nodes::SceneTree& tree, const PointerState& p) {
  std::vector<std::string> events;
  const Node* hit = hitControl(tree, p.position, true);
  if (hit && hit->getBool("disabled")) hit = nullptr;
  g_hover = hit ? hit->id() : nodes::kNoNode;
  if (p.pressed) g_pressed = g_hover;
  if (p.released) {
    if (g_pressed != nodes::kNoNode && g_pressed == g_hover) {
      if (Node* n = tree.find(g_pressed)) {
        if (n->type() == "CheckBox") n->set("button_pressed", !n->getBool("button_pressed"));
        events.push_back(n->name());
      }
    }
    g_pressed = nodes::kNoNode;
  }
  if (!p.down && !p.released) g_pressed = nodes::kNoNode;
  return events;
}

}  // namespace devibe::ui_nodes
