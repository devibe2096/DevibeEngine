#include "devibe/nodes/canvas_items.h"

#include <algorithm>
#include <cmath>

#include "devibe/canvas/font.h"
#include "devibe/nodes/transform.h"

namespace devibe::nodes {

glm::mat3 translate2D(glm::vec2 t) { return glm::mat3{glm::vec3{1, 0, 0}, glm::vec3{0, 1, 0}, glm::vec3{t, 1}}; }
glm::mat3 scale2D(glm::vec2 s) { return glm::mat3{glm::vec3{s.x, 0, 0}, glm::vec3{0, s.y, 0}, glm::vec3{0, 0, 1}}; }

namespace {
std::uint32_t pack(glm::vec4 c) {
  auto b = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
  return b(c.r) | (b(c.g) << 8) | (b(c.b) << 16) | (b(c.a) << 24);
}
}  // namespace

// ---------------------------------------------------------------- painter

CanvasPainter::CanvasPainter(canvas::DrawList& out, canvas::FontAtlas* font, const glm::mat3& view, render::Rect clip)
    : out_(out), font_(font), view_(view), clip_(clip) {}

float CanvasPainter::viewScale() const { return glm::length(glm::vec2(view_[0])); }

void CanvasPainter::quad(const std::array<glm::vec2, 4>& p, const std::array<glm::vec2, 4>& uv, glm::vec4 color,
                         canvas::DrawCommand::Source source, const std::string& image) {
  float minX = p[0].x, maxX = p[0].x, minY = p[0].y, maxY = p[0].y;
  for (const glm::vec2& q : p) {
    minX = std::min(minX, q.x), maxX = std::max(maxX, q.x);
    minY = std::min(minY, q.y), maxY = std::max(maxY, q.y);
  }
  if (minX >= clip_.x + clip_.w || minY >= clip_.y + clip_.h || maxX <= clip_.x || maxY <= clip_.y) return;
  canvas::DrawCommand* cmd = out_.commands.empty() ? nullptr : &out_.commands.back();
  const bool sameClip = cmd && cmd->clip.x == clip_.x && cmd->clip.y == clip_.y && cmd->clip.w == clip_.w &&
                        cmd->clip.h == clip_.h;
  static const std::string kNoMaterial;
  const std::string& material = source == canvas::DrawCommand::Source::Font ? kNoMaterial : material_;  // letters stay letters
  if (!cmd || cmd->source != source || cmd->image != image || cmd->material != material || !sameClip) {
    canvas::DrawCommand c;
    c.firstIndex = out_.indices.size();
    c.clip = clip_;
    c.source = source;
    c.image = image;
    c.material = material;
    if (!material.empty()) c.toCanvas = glm::inverse(view_);
    out_.commands.push_back(c);
    cmd = &out_.commands.back();
  }
  const auto base = static_cast<std::uint32_t>(out_.vertices.size());
  const std::uint32_t col = pack(color);
  for (int i = 0; i < 4; ++i) out_.vertices.push_back({p[static_cast<std::size_t>(i)], uv[static_cast<std::size_t>(i)], col});
  for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) out_.indices.push_back(base + i);
  cmd->indexCount += 6;
}

void CanvasPainter::rect(const glm::mat3& xf, const CanvasRect& r, glm::vec4 color) {
  if (color.a <= 0.0f || r.size.x == 0.0f || r.size.y == 0.0f) return;
  const glm::mat3 m = view_ * xf;
  const glm::vec2 a = r.pos, b = r.pos + r.size;
  quad({apply2D(m, a), apply2D(m, {b.x, a.y}), apply2D(m, b), apply2D(m, {a.x, b.y})},
       {glm::vec2{0, 0}, {1, 0}, {1, 1}, {0, 1}}, color, canvas::DrawCommand::Source::Solid, {});
}

void CanvasPainter::frame(const glm::mat3& xf, const CanvasRect& r, glm::vec4 color, float widthPixels) {
  const glm::mat3 m = view_ * xf;
  const glm::vec2 c[4] = {apply2D(m, r.pos), apply2D(m, {r.pos.x + r.size.x, r.pos.y}), apply2D(m, r.pos + r.size),
                          apply2D(m, {r.pos.x, r.pos.y + r.size.y})};
  for (int i = 0; i < 4; ++i) {
    const glm::vec2 a = c[i], b = c[(i + 1) % 4];
    glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) continue;
    const glm::vec2 n = glm::vec2{-d.y, d.x} / len * (widthPixels * 0.5f);
    quad({a - n, b - n, b + n, a + n}, {glm::vec2{0, 0}, {1, 0}, {1, 1}, {0, 1}}, color,
         canvas::DrawCommand::Source::Solid, {});
  }
}

void CanvasPainter::image(const glm::mat3& xf, const CanvasRect& r, const std::string& path, glm::vec4 tint, bool flipX,
                          bool flipY) {
  if (path.empty()) return;
  const glm::mat3 m = view_ * xf;
  const glm::vec2 a = r.pos, b = r.pos + r.size;
  const float u0 = flipX ? 1.0f : 0.0f, u1 = 1.0f - u0, v0 = flipY ? 1.0f : 0.0f, v1 = 1.0f - v0;
  quad({apply2D(m, a), apply2D(m, {b.x, a.y}), apply2D(m, b), apply2D(m, {a.x, b.y})},
       {glm::vec2{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}}, tint, canvas::DrawCommand::Source::Image, path);
}

void CanvasPainter::polygon(const glm::mat3& xf, const std::vector<glm::vec2>& pts, glm::vec4 color) {
  if (pts.size() < 3 || color.a <= 0.0f) return;
  const glm::mat3 m = view_ * xf;
  const glm::vec2 c = apply2D(m, pts[0]);
  // a fan of quads (each a triangle with one corner doubled): keeps the one-quad drawing path
  for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
    const glm::vec2 a = apply2D(m, pts[i]), b = apply2D(m, pts[i + 1]);
    quad({c, a, b, b}, {glm::vec2{0, 0}, {1, 0}, {1, 1}, {1, 1}}, color, canvas::DrawCommand::Source::Solid, {});
  }
}

float CanvasPainter::lineHeight(float sizeUnits) const {
  if (!font_ || !font_->loaded()) return sizeUnits;
  const int px = std::max(6, static_cast<int>(std::lround(sizeUnits * viewScale())));
  return font_->lineHeight(px) / std::max(viewScale(), 1e-4f);
}

glm::vec2 CanvasPainter::measure(const std::string& utf8, float sizeUnits) const {
  if (!font_ || !font_->loaded()) return {utf8.size() * sizeUnits * 0.5f, sizeUnits};
  const float s = std::max(viewScale(), 1e-4f);
  const int px = std::max(6, static_cast<int>(std::lround(sizeUnits * s)));
  return {font_->measure(utf8, px) / s, font_->lineHeight(px) / s};
}

void CanvasPainter::text(const glm::mat3& xf, glm::vec2 at, const std::string& utf8, float sizeUnits, glm::vec4 color) {
  if (!font_ || !font_->loaded() || utf8.empty() || color.a <= 0.0f) return;
  const glm::mat3 m = view_ * xf;
  // letters are drawn upright at the pixel size they appear (sharp); the item's turn is not applied
  const float s = glm::length(glm::vec2(m[0]));
  const int px = std::max(6, static_cast<int>(std::lround(sizeUnits * s)));
  glm::vec2 pen = apply2D(m, at);
  pen.y += std::round(font_->ascent(px));
  pen.x = std::round(pen.x);
  for (char32_t ch : canvas::utf8ToUtf32(utf8)) {
    const canvas::Glyph& g = font_->glyph(ch, px);
    if (g.size.x > 0) {
      const glm::vec2 a = pen + g.offset, b = a + g.size;
      quad({a, glm::vec2{b.x, a.y}, b, glm::vec2{a.x, b.y}},
           {g.uv0, glm::vec2{g.uv1.x, g.uv0.y}, g.uv1, glm::vec2{g.uv0.x, g.uv1.y}}, color,
           canvas::DrawCommand::Source::Font, {});
    }
    pen.x += g.advance;
  }
}

// ---------------------------------------------------------------- registry

CanvasItems& CanvasItems::instance() {
  static CanvasItems items;
  return items;
}

void CanvasItems::registerType(const std::string& cls, CanvasItemType type) { types_[cls] = std::move(type); }

void CanvasItems::registerLayout(std::function<void(SceneTree&, glm::vec2, canvas::FontAtlas*)> pass) {
  layouts_.push_back(std::move(pass));
}

void CanvasItems::layout(SceneTree& tree, glm::vec2 vp, canvas::FontAtlas* font) {
  viewport = vp;
  for (auto& l : layouts_) l(tree, vp, font);
}

const CanvasItemType* CanvasItems::typeFor(const std::string& cls) const {
  // the class itself, else the nearest parent class that has a drawer
  for (const ClassInfo* c = ClassDB::instance().find(cls); c; c = c->parent.empty() ? nullptr : ClassDB::instance().find(c->parent)) {
    auto it = types_.find(c->name);
    if (it != types_.end()) return &it->second;
  }
  return nullptr;
}

glm::mat3 CanvasItems::transformOf(const Node& n) const {
  if (n.family() == Family::Control) {
    auto it = controlRects.find(n.id());
    return translate2D(it == controlRects.end() ? glm::vec2{0.0f} : it->second.pos);
  }
  return camera2D * globalTransform2D(n);
}

std::optional<CanvasRect> CanvasItems::boundsOf(const Node& n) const {
  if (n.family() == Family::Control) {
    auto it = controlRects.find(n.id());
    if (it == controlRects.end()) return std::nullopt;
    return CanvasRect{glm::vec2{0.0f}, it->second.size};
  }
  const CanvasItemType* t = typeFor(n.type());
  if (t && t->bounds) return t->bounds(n);
  return std::nullopt;
}

std::optional<std::array<glm::vec2, 4>> CanvasItems::corners(const Node& n) const {
  const auto b = boundsOf(n);
  if (!b) return std::nullopt;
  const glm::mat3 m = transformOf(n);
  return std::array<glm::vec2, 4>{apply2D(m, b->pos), apply2D(m, {b->pos.x + b->size.x, b->pos.y}),
                                  apply2D(m, b->pos + b->size), apply2D(m, {b->pos.x, b->pos.y + b->size.y})};
}

std::vector<const Node*> CanvasItems::drawOrder(const SceneTree& tree) const {
  std::vector<std::pair<int, const Node*>> items;
  int order = 0;
  for (const Node* n : tree.all()) {
    ++order;
    if (!n->isA("CanvasItem") || !isVisibleInTree(*n)) continue;
    // z_index adds up through CanvasItem parents (like Godot's relative z)
    int z = 0;
    for (const Node* p = n; p; p = p->parent())
      if (p->isA("CanvasItem")) z += p->getInt("z_index");
    items.emplace_back(z, n);
  }
  std::stable_sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<const Node*> out;
  for (const auto& it : items) out.push_back(it.second);
  return out;
}

void CanvasItems::draw(const SceneTree& tree, CanvasPainter& painter) const {
  for (const Node* n : drawOrder(tree)) {
    const CanvasItemType* t = typeFor(n->type());
    if (!t || !t->draw) continue;
    // a node with a material file (the material module's "material" property) is drawn by it
    painter.setMaterial(n->isSet("material") ? n->getString("material") : std::string{});
    t->draw(*n, transformOf(*n), painter);
  }
  painter.setMaterial({});
}

NodeId CanvasItems::pick(const SceneTree& tree, glm::vec2 point) const {
  const auto order = drawOrder(tree);
  for (auto it = order.rbegin(); it != order.rend(); ++it) {  // front first
    const Node* n = *it;
    const auto b = boundsOf(*n);
    if (!b) continue;
    const glm::vec2 local = apply2D(glm::inverse(transformOf(*n)), point);
    if (b->contains(local)) return n->id();
  }
  return kNoNode;
}

glm::mat3 CanvasItems::fitToWindow(glm::vec2 window, glm::vec2* viewportOut) {
  const float s = std::max(1e-4f, std::min(window.x / kBaseViewport.x, window.y / kBaseViewport.y));
  if (viewportOut) *viewportOut = window / s;
  return scale2D(glm::vec2{s});
}

}  // namespace devibe::nodes
