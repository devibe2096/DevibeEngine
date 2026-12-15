#include "devibe/d2/nodes_2d.h"

#include <cmath>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/transform.h"

namespace devibe::d2 {

using nodes::CanvasItems;
using nodes::CanvasItemType;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;

namespace {

CanvasRect spriteRect(const Node& n) {
  const glm::vec2 size = n.getVec2("size");
  const glm::vec2 pos = n.getBool("centered") ? -size * 0.5f : glm::vec2{0.0f};
  return {pos, size};
}

std::vector<glm::vec2> polygonPoints(const Node& n) {
  const int sides = std::max(3, n.getInt("sides"));
  const float r = n.getFloat("radius");
  std::vector<glm::vec2> pts;
  for (int i = 0; i < sides; ++i) {
    const float a = glm::radians(-90.0f) + 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(sides);
    pts.push_back({std::cos(a) * r, std::sin(a) * r});
  }
  return pts;
}

}  // namespace

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("Sprite2D")) return;

  ClassInfo sprite;
  sprite.name = "Sprite2D";
  sprite.parent = "Node2D";
  sprite.labelJa = "2D の絵";
  sprite.descriptionJa = "絵（PNG など）を出す。絵がなければ色の四角";
  sprite.module = "2d";
  sprite.properties = {prop("texture", std::string{}, "絵のファイル", "絵"), prop("size", glm::vec2{64.0f}, "大きさ（px）", "絵"),
                       prop("color", glm::vec4{0.35f, 0.65f, 1.0f, 1.0f}, "色（絵がないとき）", "絵"),
                       prop("centered", true, "真ん中が位置", "絵"), prop("flip_h", false, "左右反転", "絵"),
                       prop("flip_v", false, "上下反転", "絵")};
  sprite.properties[0].hint = nodes::Hint::File;
  sprite.properties[0].filter = ".png;.jpg;.bmp;.tga";
  db.registerClass(sprite);

  ClassInfo poly;
  poly.name = "Polygon2D";
  poly.parent = "Node2D";
  poly.labelJa = "2D の多角形";
  poly.descriptionJa = "正多角形（辺を増やすと丸）";
  poly.module = "2d";
  poly.properties = {rangeProp("sides", 6.0f, 3.0f, 64.0f, 1.0f, "辺の数", "形"), rangeProp("radius", 32.0f, 1.0f, 4096.0f, 0.5f, "半径（px）", "形"),
                     prop("color", glm::vec4{1.0f, 0.75f, 0.3f, 1.0f}, "色", "形")};
  poly.properties[0].type = nodes::ValueType::Int;
  poly.properties[0].def = 6;
  db.registerClass(poly);

  ClassInfo marker;
  marker.name = "Marker2D";
  marker.parent = "Node2D";
  marker.labelJa = "2D の目印";
  marker.descriptionJa = "場所の目印（エディターだけで見える十字）";
  marker.module = "2d";
  db.registerClass(marker);

  ClassInfo cam;
  cam.name = "Camera2D";
  cam.parent = "Node2D";
  cam.labelJa = "2D カメラ";
  cam.descriptionJa = "プレイ中、2D の世界をこの位置から見る（UI は動かない）";
  cam.module = "2d";
  cam.properties = {prop("enabled", true, "使う", "カメラ"), prop("zoom", glm::vec2{1.0f}, "拡大", "カメラ")};
  db.registerClass(cam);

  CanvasItems& items = CanvasItems::instance();
  items.registerType("Sprite2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
        const glm::vec4 mod = n.getColor("modulate");
        const CanvasRect r = spriteRect(n);
        const std::string tex = n.getString("texture");
        if (tex.empty()) p.rect(xf, r, n.getColor("color") * mod);
        else p.image(xf, r, tex, mod, n.getBool("flip_h"), n.getBool("flip_v"));
      },
      [](const Node& n) -> std::optional<CanvasRect> { return spriteRect(n); }});
  items.registerType("Polygon2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
        p.polygon(xf, polygonPoints(n), n.getColor("color") * n.getColor("modulate"));
      },
      [](const Node& n) -> std::optional<CanvasRect> {
        const float r = n.getFloat("radius");
        return CanvasRect{glm::vec2{-r}, glm::vec2{2.0f * r}};
      }});
  auto cross = [](const Node&, const glm::mat3& xf, CanvasPainter& p) {
    if (!p.editorView) return;
    p.rect(xf, {{-12.0f, -1.0f}, {24.0f, 2.0f}}, {1.0f, 0.6f, 0.2f, 1.0f});
    p.rect(xf, {{-1.0f, -12.0f}, {2.0f, 24.0f}}, {1.0f, 0.6f, 0.2f, 1.0f});
  };
  auto crossBounds = [](const Node&) -> std::optional<CanvasRect> { return CanvasRect{glm::vec2{-12.0f}, glm::vec2{24.0f}}; };
  items.registerType("Marker2D", CanvasItemType{cross, crossBounds});
  items.registerType("Camera2D", CanvasItemType{
      [](const Node& n, const glm::mat3& xf, CanvasPainter& p) {
        if (!p.editorView) return;
        // the area the camera shows, in purple like Godot
        const glm::vec2 zoom = glm::max(n.getVec2("zoom"), glm::vec2{0.01f});
        const glm::vec2 half = nodes::kBaseViewport * 0.5f / zoom;
        p.frame(xf, {-half, half * 2.0f}, {0.7f, 0.45f, 1.0f, 1.0f}, 2.0f);
      },
      crossBounds});
}

glm::mat3 cameraTransform(const nodes::SceneTree& tree, glm::vec2 viewport) {
  for (const Node* n : tree.all()) {
    if (n->type() != "Camera2D" || !n->getBool("enabled") || !nodes::isVisibleInTree(*n)) continue;
    const glm::vec2 zoom = glm::max(n->getVec2("zoom"), glm::vec2{0.01f});
    // the camera's position goes to the middle of the screen
    return nodes::translate2D(viewport * 0.5f) * nodes::scale2D(zoom) * nodes::translate2D(-nodes::globalPosition2D(*n));
  }
  return glm::mat3{1.0f};
}

}  // namespace devibe::d2
