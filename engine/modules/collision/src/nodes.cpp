// The collision nodes (like Unreal's Box / Sphere / Capsule Collision components) and the bodies of
// a scene, made from its node tree.

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "devibe/collision/collision.h"
#include "devibe/nodes/transform.h"
#include "devibe/scene/node_world.h"

namespace devibe::collision {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::prop;
using nodes::PropertyInfo;
using nodes::rangeProp;

namespace {

bool isCustom(const Node& n) { return n.getString("collision_preset") == kCustomPreset; }

// The collision settings every shape has (Unreal's "Collision" section of the Details panel).
std::vector<PropertyInfo> collisionProps(const char* defaultPreset, const char* defaultChannel, int defaultEnabled,
                                         const char* defaultResponses) {
  std::vector<PropertyInfo> out;
  PropertyInfo preset = nodes::choiceProp("collision_preset", defaultPreset, [] { return Settings::project().presetNames(true); },
                                          "プリセット", "コリジョン");
  preset.noteJa = "何と当たるかの決まり。なるべくプリセットで管理する。Custom にすると下の項目を手で決められる";
  // The hand-set fields follow the chosen preset, so switching to Custom later starts from what
  // the preset had (what Unreal does).
  preset.onChanged = [](Node& n) {
    if (isCustom(n)) return;
    const Settings& s = Settings::project();
    if (const Preset* p = s.preset(n.getString("collision_preset"))) {
      n.set("collision_enabled", static_cast<int>(p->enabled));
      n.set("object_channel", s.channels()[static_cast<std::size_t>(p->objectChannel)].name);
      n.set("collision_responses", responsesToText(p->responses, s));
    }
  };
  out.push_back(std::move(preset));

  PropertyInfo enabled = nodes::enumProp("collision_enabled", defaultEnabled,
                                         {"No Collision（当たらない）", "Query Only（トレース・重なり・移動）", "Physics Only（物理だけ）",
                                          "Collision Enabled（両方）"},
                                         "コリジョンの有効", "コリジョン");
  enabled.enabledIf = isCustom;
  enabled.noteJa = "Custom のときだけ変えられる。剛体の物理はまだないので、Physics Only は今は何にも当たらない";
  out.push_back(std::move(enabled));

  PropertyInfo channel = nodes::choiceProp("object_channel", defaultChannel, [] { return Settings::project().objectChannelNames(); },
                                           "オブジェクトタイプ", "コリジョン");
  channel.enabledIf = isCustom;
  channel.noteJa = "この形が何の仲間か（相手はこの種類への応答で決める）。Custom のときだけ変えられる";
  out.push_back(std::move(channel));

  PropertyInfo responses = prop("collision_responses", std::string(defaultResponses), "応答", "コリジョン");
  responses.hint = nodes::Hint::Hidden;  // edited with the table of channels in the inspector
  out.push_back(std::move(responses));

  PropertyInfo overlap = prop("generate_overlap_events", true, "Overlap イベント", "コリジョン");
  overlap.noteJa = "重なり始め・重なり終わり（BeginOverlap / EndOverlap）を知らせる。相手もオンのときだけ出る";
  out.push_back(std::move(overlap));

  PropertyInfo hit = prop("generate_hit_events", false, "Hit イベント", "コリジョン");
  hit.noteJa = "ぶつかって止まったとき（Hit）に、当たった位置と向きを知らせる";
  out.push_back(std::move(hit));

  PropertyInfo tags = prop("tags", std::string{}, "タグ（, で区切る）", "コリジョン");
  tags.noteJa = "相手を見分けるための名前。例: enemy, pickup";
  out.push_back(std::move(tags));
  return out;
}

std::vector<std::string> splitTags(const std::string& text) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t comma = text.find(',', start);
    std::string part = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
    const auto first = part.find_first_not_of(" \t");
    const auto last = part.find_last_not_of(" \t");
    if (first != std::string::npos) out.push_back(part.substr(first, last - first + 1));
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  return out;
}

// position, turn and size of a 3D node in the world
void decompose(const glm::mat4& m, Pose& pose, glm::vec3& scale) {
  pose.position = glm::vec3(m[3]);
  for (int i = 0; i < 3; ++i) {
    const glm::vec3 axis(m[i]);
    const float len = glm::length(axis);
    scale[i] = len;
    pose.basis[i] = len > 1e-8f ? axis / len : glm::vec3{i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f};
  }
}

// The shape of a placed object (a block, a ball, the player ...): its own form.
bool shapeOfObject(const scene::ObjectData& d, Shape& shape, Pose& pose, bool& terrain) {
  const scene::PrefabInfo& info = scene::prefabInfo(d.kind);
  const glm::vec3 s = glm::max(d.scale, glm::vec3{0.01f});
  const float yaw = glm::radians(d.yawDeg);
  pose.basis = glm::mat3{glm::vec3{std::cos(yaw), 0.0f, -std::sin(yaw)}, glm::vec3{0.0f, 1.0f, 0.0f},
                         glm::vec3{std::sin(yaw), 0.0f, std::cos(yaw)}};
  // placed shapes stand on their position: the middle is half a height up
  pose.position = d.position + glm::vec3{0.0f, 0.5f * s.y, 0.0f};
  terrain = true;
  switch (info.shape) {
    case scene::PrefabShape::Box: shape = Shape::box(s * 0.5f); return true;
    case scene::PrefabShape::Cylinder: shape = Shape::cylinder(s.x * 0.5f, s.z * 0.5f, s.y * 0.5f); return true;
    case scene::PrefabShape::Cone: shape = Shape::cone(s.x * 0.5f, s.z * 0.5f, s.y * 0.5f); return true;
    case scene::PrefabShape::Sphere:
      if (std::abs(s.x - s.y) < 1e-4f && std::abs(s.x - s.z) < 1e-4f) shape = Shape::sphere(s.x * 0.5f);
      else shape = Shape::ellipsoid(s * 0.5f);
      return true;
    case scene::PrefabShape::Ramp:
      // a wedge: full height at the back (-z), down to the ground at the front (+z)
      shape = Shape::convex({{-0.5f * s.x, -0.5f * s.y, -0.5f * s.z}, {0.5f * s.x, -0.5f * s.y, -0.5f * s.z},
                             {-0.5f * s.x, -0.5f * s.y, 0.5f * s.z},  {0.5f * s.x, -0.5f * s.y, 0.5f * s.z},
                             {-0.5f * s.x, 0.5f * s.y, -0.5f * s.z},  {0.5f * s.x, 0.5f * s.y, -0.5f * s.z}});
      return true;
    case scene::PrefabShape::Billboard: {
      // a paper person or tree: an upright capsule as wide as the picture's lower part
      const glm::vec2 size = info.billboardSize * glm::vec2{s.x, s.y};
      const float radius = std::max(0.05f, size.x * 0.3f);
      const float halfHeight = std::max(radius, size.y * 0.5f);
      shape = Shape::capsule(radius, halfHeight);
      pose.position = d.position + glm::vec3{0.0f, halfHeight, 0.0f};
      pose.basis = glm::mat3{1.0f};
      terrain = false;
      return true;
    }
    default: return false;  // lights and post process volumes have no shape
  }
}

}  // namespace

// ---------------------------------------------------------------- classes

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("CollisionShape3D")) return;

  ClassInfo base3;
  base3.name = "CollisionShape3D";
  base3.parent = "Node3D";
  base3.labelJa = "コリジョン（3D）";
  base3.descriptionJa = "当たり判定の形の土台。親ノード（アクター）に付けて使う";
  base3.module = "collision";
  base3.canCreate = false;
  base3.properties = collisionProps("OverlapAllDynamic", "WorldDynamic", static_cast<int>(Enabled::QueryOnly), "*:O");
  db.registerClass(base3);

  ClassInfo box3;
  box3.name = "BoxCollision3D";
  box3.parent = "CollisionShape3D";
  box3.labelJa = "ボックスコリジョン";
  box3.descriptionJa = "箱の形の当たり判定。壁・トリガーの範囲などに";
  box3.module = "collision";
  box3.properties = {prop("box_extent", glm::vec3{0.5f}, "箱の半分の大きさ（m）", "形")};
  db.registerClass(box3);

  ClassInfo sphere3;
  sphere3.name = "SphereCollision3D";
  sphere3.parent = "CollisionShape3D";
  sphere3.labelJa = "スフィアコリジョン";
  sphere3.descriptionJa = "球の形の当たり判定。近づいたら反応する範囲などに";
  sphere3.module = "collision";
  sphere3.properties = {rangeProp("sphere_radius", 0.5f, 0.01f, 1000.0f, 0.01f, "半径（m）", "形")};
  db.registerClass(sphere3);

  ClassInfo capsule3;
  capsule3.name = "CapsuleCollision3D";
  capsule3.parent = "CollisionShape3D";
  capsule3.labelJa = "カプセルコリジョン";
  capsule3.descriptionJa = "カプセル（両端が丸い筒）の当たり判定。キャラクターの体に";
  capsule3.module = "collision";
  capsule3.properties = {rangeProp("capsule_radius", 0.35f, 0.01f, 1000.0f, 0.01f, "半径（m）", "形"),
                         rangeProp("capsule_half_height", 0.9f, 0.01f, 1000.0f, 0.01f, "高さの半分（m・丸い端を含む）", "形")};
  db.registerClass(capsule3);

  ClassInfo base2;
  base2.name = "CollisionShape2D";
  base2.parent = "Node2D";
  base2.labelJa = "コリジョン（2D）";
  base2.descriptionJa = "2D の当たり判定の形の土台。親ノードに付けて使う";
  base2.module = "collision";
  base2.canCreate = false;
  base2.properties = collisionProps("OverlapAllDynamic", "WorldDynamic", static_cast<int>(Enabled::QueryOnly), "*:O");
  db.registerClass(base2);

  ClassInfo box2;
  box2.name = "BoxCollision2D";
  box2.parent = "CollisionShape2D";
  box2.labelJa = "ボックスコリジョン（2D）";
  box2.descriptionJa = "四角の当たり判定（2D）";
  box2.module = "collision";
  box2.properties = {prop("box_extent", glm::vec2{32.0f}, "四角の半分の大きさ（px）", "形")};
  db.registerClass(box2);

  ClassInfo circle2;
  circle2.name = "CircleCollision2D";
  circle2.parent = "CollisionShape2D";
  circle2.labelJa = "サークルコリジョン（2D）";
  circle2.descriptionJa = "円の当たり判定（2D）";
  circle2.module = "collision";
  circle2.properties = {rangeProp("circle_radius", 32.0f, 0.1f, 100000.0f, 0.5f, "半径（px）", "形")};
  db.registerClass(circle2);

  ClassInfo capsule2;
  capsule2.name = "CapsuleCollision2D";
  capsule2.parent = "CollisionShape2D";
  capsule2.labelJa = "カプセルコリジョン（2D）";
  capsule2.descriptionJa = "カプセルの当たり判定（2D）。キャラクターの体に";
  capsule2.module = "collision";
  capsule2.properties = {rangeProp("capsule_radius", 20.0f, 0.1f, 100000.0f, 0.5f, "半径（px）", "形"),
                         rangeProp("capsule_half_height", 40.0f, 0.1f, 100000.0f, 0.5f, "高さの半分（px・丸い端を含む）", "形")};
  db.registerClass(capsule2);

  // Placed 3D objects have a shape of their own form. Blocks stop everything, the player is a
  // Pawn, paper people and trees do not collide unless asked to.
  scene::registerWorldNodeClasses();
  for (const PropertyInfo& p : collisionProps("BlockAll", "WorldStatic", static_cast<int>(Enabled::QueryAndPhysics), "*:B"))
    db.addProperty("MeshInstance3D", p);
  for (const PropertyInfo& p : collisionProps("Pawn", "Pawn", static_cast<int>(Enabled::QueryAndPhysics), "*:B,Visibility:I"))
    db.addProperty("Player3D", p);
  for (const PropertyInfo& p : collisionProps("NoCollision", "WorldStatic", static_cast<int>(Enabled::NoCollision), "*:I"))
    db.addProperty("Sprite3D", p);
}

bool isCollisionNode(const Node& n) { return n.isA("CollisionShape3D") || n.isA("CollisionShape2D"); }

bool hasCollisionSettings(const Node& n) {
  return ClassDB::instance().property(n.type(), "collision_preset") != nullptr;
}

NodeSettings settingsOfNode(const Node& n, const Settings& settings) {
  NodeSettings out;
  const std::string name = n.getString("collision_preset");
  if (name == kCustomPreset) {
    out.enabled = static_cast<Enabled>(std::clamp(n.getInt("collision_enabled"), 0, 3));
    const int channel = settings.channelIndex(n.getString("object_channel"));
    out.channel = channel >= 0 ? channel : static_cast<int>(WorldDynamic);
    out.responses = responsesFromText(n.getString("collision_responses"), settings);
    return out;
  }
  if (const Preset* p = settings.preset(name)) {
    out.enabled = p->enabled;
    out.channel = p->objectChannel;
    out.responses = p->responses;
    return out;
  }
  out.known = false;  // a preset from another project, or one that was removed: no collision
  return out;
}

void makeCustom(Node& n, const Settings& settings) {
  const NodeSettings now = settingsOfNode(n, settings);
  n.set("collision_enabled", static_cast<int>(now.enabled));
  n.set("object_channel", settings.channels()[static_cast<std::size_t>(now.channel)].name);
  n.set("collision_responses", responsesToText(now.responses, settings));
  n.set("collision_preset", std::string(kCustomPreset));
}

// ---------------------------------------------------------------- the scene's bodies

void SceneCollision::clear() {
  world_.clear();
  byNode_.clear();
}

BodyId SceneCollision::bodyOf(nodes::NodeId node) const {
  auto it = byNode_.find(node);
  return it == byNode_.end() ? kNoBody : it->second;
}

nodes::NodeId SceneCollision::nodeOf(BodyId body) const {
  const Body* b = world_.find(body);
  return b ? static_cast<nodes::NodeId>(b->node) : nodes::kNoNode;
}

void SceneCollision::sync(const nodes::SceneTree& tree, const Settings& settings) {
  std::unordered_set<nodes::NodeId> seen;
  for (const Node* n : tree.all()) {
    if (!hasCollisionSettings(*n) || !nodes::isVisibleInTree(*n)) continue;
    Body body;
    bool ok = false;
    if (n->isA("CollisionShape3D")) {
      glm::vec3 s{1.0f};
      decompose(nodes::globalTransform3D(*n), body.pose, s);
      if (n->type() == "BoxCollision3D") {
        body.shape = Shape::box(n->getVec3("box_extent") * s);
        ok = true;
      } else if (n->type() == "SphereCollision3D") {
        body.shape = Shape::sphere(n->getFloat("sphere_radius") * std::max({s.x, s.y, s.z}));
        ok = true;
      } else if (n->type() == "CapsuleCollision3D") {
        body.shape = Shape::capsule(n->getFloat("capsule_radius") * std::max(s.x, s.z), n->getFloat("capsule_half_height") * s.y);
        ok = true;
      }
    } else if (n->isA("CollisionShape2D")) {
      body.space = Space::Canvas2D;
      const glm::mat3 m = nodes::globalTransform2D(*n);
      const glm::vec2 x(m[0]), y(m[1]);
      const float sx = std::max(glm::length(x), 1e-6f), sy = std::max(glm::length(y), 1e-6f);
      body.pose.position = glm::vec3(glm::vec2(m[2]), 0.0f);
      body.pose.basis = glm::mat3{glm::vec3(x / sx, 0.0f), glm::vec3(y / sy, 0.0f), glm::vec3{0.0f, 0.0f, 1.0f}};
      if (n->type() == "BoxCollision2D") {
        const glm::vec2 e = n->getVec2("box_extent");
        body.shape = Shape::box({e.x * sx, e.y * sy, 1.0f});
        ok = true;
      } else if (n->type() == "CircleCollision2D") {
        body.shape = Shape::sphere(n->getFloat("circle_radius") * std::max(sx, sy));
        ok = true;
      } else if (n->type() == "CapsuleCollision2D") {
        body.shape = Shape::capsule(n->getFloat("capsule_radius") * sx, n->getFloat("capsule_half_height") * sy);
        ok = true;
      }
    } else if (const auto object = scene::objectOfNode(*n)) {
      ok = shapeOfObject(*object, body.shape, body.pose, body.terrain);
    }
    if (!ok) continue;

    const NodeSettings ns = settingsOfNode(*n, settings);
    body.enabled = ns.enabled;
    body.channel = ns.channel;
    body.responses = ns.responses;
    body.overlapEvents = n->getBool("generate_overlap_events");
    body.hitEvents = n->getBool("generate_hit_events");
    body.tags = splitTags(n->getString("tags"));
    body.node = n->id();
    body.name = n->path();
    // The owner: a shape node belongs to its parent (unless that is the scene's root); a placed
    // object is its own actor.
    const Node* parent = n->parent();
    body.actor = isCollisionNode(*n) && parent && parent->parent() ? parent->id() : n->id();

    seen.insert(n->id());
    auto it = byNode_.find(n->id());
    if (it != byNode_.end() && world_.find(it->second)) world_.update(it->second, body);
    else byNode_[n->id()] = world_.add(std::move(body));
  }
  for (auto it = byNode_.begin(); it != byNode_.end();) {
    if (seen.count(it->first)) {
      ++it;
      continue;
    }
    world_.remove(it->second);
    it = byNode_.erase(it);
  }
}

}  // namespace devibe::collision
