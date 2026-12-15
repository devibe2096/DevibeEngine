#include "devibe/scene/node_world.h"

#include <algorithm>
#include <unordered_set>

#include "devibe/nodes/transform.h"

namespace devibe::scene {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::NodeId;
using nodes::SceneTree;

namespace {

const PrefabKind kMeshKinds[] = {PrefabKind::Cube,   PrefabKind::Plate, PrefabKind::Ramp,      PrefabKind::Cylinder,
                                 PrefabKind::Sphere, PrefabKind::Cone,  PrefabKind::DirtBlock, PrefabKind::GrassBlock};
const PrefabKind kSpriteKinds[] = {PrefabKind::Character, PrefabKind::Tree};

template <std::size_t N>
std::vector<std::string> labels(const PrefabKind (&kinds)[N]) {
  std::vector<std::string> out;
  for (PrefabKind k : kinds) out.emplace_back(prefabInfo(k).labelJa);
  return out;
}

template <std::size_t N>
int indexIn(const PrefabKind (&kinds)[N], PrefabKind k) {
  for (std::size_t i = 0; i < N; ++i)
    if (kinds[i] == k) return static_cast<int>(i);
  return -1;
}

bool isLightKind(PrefabKind k) { return prefabInfo(k).shape == PrefabShape::Light; }

}  // namespace

void registerWorldNodeClasses() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("MeshInstance3D")) return;
  using nodes::enumProp;
  using nodes::prop;
  using nodes::rangeProp;

  ClassInfo vis;
  vis.name = "VisualInstance3D";
  vis.parent = "Node3D";
  vis.labelJa = "3D の見える物";
  vis.module = "scene3d";
  vis.canCreate = false;
  vis.properties = {prop("color", glm::vec4{1.0f}, "色", "見た目")};
  db.registerClass(vis);

  ClassInfo player;
  player.name = "Player3D";
  player.parent = "VisualInstance3D";
  player.labelJa = "プレイヤー";
  player.descriptionJa = "キーボードやコントローラーで動かすキャラクター（シーンに 1 人）";
  player.module = "scene3d";
  player.canCreate = false;  // always exactly one
  db.registerClass(player);

  ClassInfo sprite;
  sprite.name = "Sprite3D";
  sprite.parent = "VisualInstance3D";
  sprite.labelJa = "立ち絵（3D の紙）";
  sprite.descriptionJa = "いつもカメラの方を向く紙の絵（人・木）";
  sprite.module = "scene3d";
  sprite.properties = {enumProp("picture", 0, labels(kSpriteKinds), "絵", "見た目")};
  db.registerClass(sprite);

  ClassInfo mesh;
  mesh.name = "MeshInstance3D";
  mesh.parent = "VisualInstance3D";
  mesh.labelJa = "形（ブロック・球など）";
  mesh.descriptionJa = "箱・板・坂・円柱・球・円すい・土・草のブロック。上に乗れる";
  mesh.module = "scene3d";
  mesh.properties = {enumProp("mesh", 0, labels(kMeshKinds), "形", "見た目")};
  db.registerClass(mesh);

  ClassInfo vol;
  vol.name = "PostProcessVolume3D";
  vol.parent = "VisualInstance3D";
  vol.labelJa = "見た目の箱";
  vol.descriptionJa = "中にいると絵の見た目（明るさ・色・ぼかし）が変わる透明な箱";
  vol.module = "scene3d";
  db.registerClass(vol);

  ClassInfo light;
  light.name = "Light3D";
  light.parent = "VisualInstance3D";
  light.labelJa = "光";
  light.module = "scene3d";
  light.canCreate = false;
  light.properties = {prop("light_color", glm::vec4{1.0f}, "光の色", "光"),
                      rangeProp("light_energy", 1.0f, 0.0f, 16.0f, 0.05f, "明るさ", "光")};
  db.registerClass(light);

  ClassInfo sun;
  sun.name = "DirectionalLight3D";
  sun.parent = "Light3D";
  sun.labelJa = "太陽の光";
  sun.descriptionJa = "一方向から平行に来る光。向きは回転（X で下向き、Y で方角）。「影を落とす」で形の影が出る";
  sun.module = "scene3d";
  sun.properties = {prop("shadow_enabled", false, "影を落とす", "影"),
                    rangeProp("shadow_strength", 0.85f, 0.0f, 1.0f, 0.01f, "影の濃さ", "影"),
                    rangeProp("shadow_distance", 30.0f, 4.0f, 120.0f, 0.5f, "影の届く範囲（m）", "影"),
                    rangeProp("shadow_softness", 1.0f, 0.0f, 4.0f, 0.05f, "影のふちのやわらかさ", "影")};
  sun.properties[0].noteJa = "オンで、形（ブロック・球など）とマテリアルを付けた物が、地面やほかの物に影を落とす";
  sun.properties[2].noteJa = "カメラが見ている所から、この距離まで影を描く。狭いほど影がくっきりする";
  for (std::size_t i = 1; i < sun.properties.size(); ++i)
    sun.properties[i].enabledIf = [](const Node& n) { return n.getBool("shadow_enabled"); };
  db.registerClass(sun);

  ClassInfo omni;
  omni.name = "OmniLight3D";
  omni.parent = "Light3D";
  omni.labelJa = "点の光（電球）";
  omni.descriptionJa = "一点から全方向に広がる光";
  omni.module = "scene3d";
  omni.properties = {rangeProp("range", 8.0f, 0.1f, 100.0f, 0.1f, "届く距離（m）", "光")};
  db.registerClass(omni);

  ClassInfo spot;
  spot.name = "SpotLight3D";
  spot.parent = "Light3D";
  spot.labelJa = "スポットライト";
  spot.descriptionJa = "円すいの形に照らす光。向きは回転";
  spot.module = "scene3d";
  spot.properties = {rangeProp("range", 8.0f, 0.1f, 100.0f, 0.1f, "届く距離（m）", "光"),
                     rangeProp("spot_inner_degrees", 20.0f, 0.0f, 89.0f, 0.5f, "明るい内側の角度", "光"),
                     rangeProp("spot_outer_degrees", 35.0f, 0.0f, 89.0f, 0.5f, "外側の角度", "光")};
  db.registerClass(spot);

  ClassInfo sky;
  sky.name = "SkyLight3D";
  sky.parent = "Light3D";
  sky.labelJa = "空の光";
  sky.descriptionJa = "空全体からの柔らかい光（下からは地面の色の照り返し）";
  sky.module = "scene3d";
  sky.properties = {prop("ground_color", glm::vec4{0.55f, 0.50f, 0.45f, 1.0f}, "地面からの色", "光")};
  db.registerClass(sky);
}

std::string worldClassOf(PrefabKind kind) {
  switch (kind) {
    case PrefabKind::Player: return "Player3D";
    case PrefabKind::Character:
    case PrefabKind::Tree: return "Sprite3D";
    case PrefabKind::PostVolume: return "PostProcessVolume3D";
    case PrefabKind::DirectionalLight: return "DirectionalLight3D";
    case PrefabKind::PointLight: return "OmniLight3D";
    case PrefabKind::SpotLight: return "SpotLight3D";
    case PrefabKind::SkyLight: return "SkyLight3D";
    default: return "MeshInstance3D";
  }
}

bool isWorldClass(const std::string& type) {
  return type == "Player3D" || type == "Sprite3D" || type == "MeshInstance3D" || type == "PostProcessVolume3D" ||
         type == "DirectionalLight3D" || type == "OmniLight3D" || type == "SpotLight3D" || type == "SkyLight3D";
}

bool isPlayerNode(const Node& node) { return node.type() == "Player3D"; }

namespace {

std::optional<PrefabKind> kindOfNode(const Node& n) {
  const std::string& t = n.type();
  if (t == "Player3D") return PrefabKind::Player;
  if (t == "Sprite3D") return kSpriteKinds[std::clamp(n.getInt("picture"), 0, 1)];
  if (t == "MeshInstance3D") return kMeshKinds[std::clamp(n.getInt("mesh"), 0, 7)];
  if (t == "PostProcessVolume3D") return PrefabKind::PostVolume;
  if (t == "DirectionalLight3D") return PrefabKind::DirectionalLight;
  if (t == "OmniLight3D") return PrefabKind::PointLight;
  if (t == "SpotLight3D") return PrefabKind::SpotLight;
  if (t == "SkyLight3D") return PrefabKind::SkyLight;
  return std::nullopt;
}

}  // namespace

std::optional<ObjectData> objectOfNode(const Node& n) {
  const auto kind = kindOfNode(n);
  if (!kind) return std::nullopt;
  ObjectData d = makeDefaultObject(*kind);
  const nodes::Decomposed3D t = nodes::decompose3D(nodes::globalTransform3D(n));
  d.position = t.position;
  d.yawDeg = t.rotationDeg.y;
  d.scale = glm::abs(t.scale);
  d.color = n.getColor("color");
  if (n.isSet("material")) d.material = n.getString("material");  // (the property comes from the material module)
  if (isLightKind(*kind)) {
    d.light.color = glm::vec3(n.getColor("light_color"));
    d.light.intensity = n.getFloat("light_energy");
    d.light.pitchDeg = t.rotationDeg.x;
    if (*kind == PrefabKind::PointLight || *kind == PrefabKind::SpotLight) d.light.range = n.getFloat("range");
    if (*kind == PrefabKind::SpotLight) {
      d.light.innerDeg = n.getFloat("spot_inner_degrees");
      d.light.outerDeg = n.getFloat("spot_outer_degrees");
    }
    if (*kind == PrefabKind::SkyLight) d.light.groundColor = glm::vec3(n.getColor("ground_color"));
    if (*kind == PrefabKind::DirectionalLight) {
      d.light.castShadows = n.getBool("shadow_enabled");
      d.light.shadowStrength = n.getFloat("shadow_strength");
      d.light.shadowDistance = n.getFloat("shadow_distance");
      d.light.shadowSoftness = n.getFloat("shadow_softness");
    }
  }
  if (*kind == PrefabKind::PostVolume && !n.payload.empty()) volumeFromJsonText(n.payload, d.volume);
  return d;
}

void writeObjectToNode(Node& n, const ObjectData& d) {
  const bool light = isLightKind(d.kind);
  // keep the tilt the node already has (the world only knows the turn around Y)
  const nodes::Decomposed3D now = nodes::decompose3D(nodes::globalTransform3D(n));
  const glm::vec3 rot{light ? d.light.pitchDeg : now.rotationDeg.x, d.yawDeg, light ? 0.0f : now.rotationDeg.z};
  nodes::setGlobalTransform3D(n, nodes::compose3D(d.position, rot, d.scale));
  n.set("color", d.color);
  if (n.type() == "Sprite3D") n.set("picture", std::max(0, indexIn(kSpriteKinds, d.kind)));
  if (n.type() == "MeshInstance3D") n.set("mesh", std::max(0, indexIn(kMeshKinds, d.kind)));
  if (light) {
    n.set("light_color", glm::vec4(d.light.color, 1.0f));
    n.set("light_energy", d.light.intensity);
    if (d.kind == PrefabKind::PointLight || d.kind == PrefabKind::SpotLight) n.set("range", d.light.range);
    if (d.kind == PrefabKind::SpotLight) {
      n.set("spot_inner_degrees", d.light.innerDeg);
      n.set("spot_outer_degrees", d.light.outerDeg);
    }
    if (d.kind == PrefabKind::SkyLight) n.set("ground_color", glm::vec4(d.light.groundColor, 1.0f));
    if (d.kind == PrefabKind::DirectionalLight) {
      n.set("shadow_enabled", d.light.castShadows);
      n.set("shadow_strength", d.light.shadowStrength);
      n.set("shadow_distance", d.light.shadowDistance);
      n.set("shadow_softness", d.light.shadowSoftness);
    }
  }
  if (d.kind == PrefabKind::PostVolume) n.payload = volumeToJsonText(d.volume);
}

Node* addObjectNode(SceneTree& tree, Node* parent, const ObjectData& d) {
  registerWorldNodeClasses();
  const std::string type = worldClassOf(d.kind);
  Node* n = tree.create(type, parent, d.kind == PrefabKind::Player ? "Player" : prefabInfo(d.kind).labelEn);
  if (n) writeObjectToNode(*n, d);
  return n;
}

std::vector<ObjectData> objectsOfTree(const SceneTree& tree) {
  std::vector<ObjectData> out;
  for (const Node* n : tree.all())
    if (auto d = objectOfNode(*n)) out.push_back(*d);
  return out;
}

Node* ensurePlayerNode(SceneTree& tree) {
  registerWorldNodeClasses();
  for (Node* n : tree.all())
    if (isPlayerNode(*n)) return n;
  return addObjectNode(tree, nullptr, makeDefaultObject(PrefabKind::Player));
}

void treeFromObjects(SceneTree& tree, const std::vector<ObjectData>& objects) {
  registerWorldNodeClasses();
  tree.clear("Node3D", "Scene");
  bool havePlayer = false;
  for (const ObjectData& o : objects) {
    if (o.kind == PrefabKind::Player) {
      if (havePlayer) continue;
      havePlayer = true;
    }
    addObjectNode(tree, nullptr, o);
  }
  ensurePlayerNode(tree);
}

// ---------------------------------------------------------------- NodeWorld

void NodeWorld::link(NodeId id, ecs::Entity e, const ObjectData& d) {
  links_[id] = Link{e, d, d};
  byEntity_[e] = id;
}

void NodeWorld::unlink(NodeId id) {
  auto it = links_.find(id);
  if (it == links_.end()) return;
  byEntity_.erase(it->second.entity);
  links_.erase(it);
}

ecs::Entity NodeWorld::entityOf(NodeId id) const {
  auto it = links_.find(id);
  return it == links_.end() ? ecs::kNullEntity : it->second.entity;
}

NodeId NodeWorld::nodeOf(ecs::Entity e) const {
  auto it = byEntity_.find(e);
  return it == byEntity_.end() ? nodes::kNoNode : it->second;
}

void NodeWorld::rebuild(ecs::Registry& reg, const SceneAssets& assets, SceneTree& tree) {
  for (ecs::Entity e : objectEntities(reg)) reg.destroy(e);
  links_.clear();
  byEntity_.clear();
  // a 3D scene always has its player; a 2D or UI scene (root Node2D / Control) has no 3D world of its own
  const nodes::Family rootFamily = tree.root().family();
  if (rootFamily != nodes::Family::Canvas2D && rootFamily != nodes::Family::Control) ensurePlayerNode(tree);
  push(reg, assets, tree);
}

void NodeWorld::push(ecs::Registry& reg, const SceneAssets& assets, SceneTree& tree) {
  std::unordered_set<NodeId> seen;
  for (Node* n : tree.all()) {
    if (!isPlayerNode(*n) && !nodes::isVisibleInTree(*n)) continue;  // hidden: not in the world
    const auto d = objectOfNode(*n);
    if (!d) continue;
    seen.insert(n->id());
    auto it = links_.find(n->id());
    const bool alive = it != links_.end() && reg.valid(it->second.entity);
    if (alive && reg.get<SceneObject>(it->second.entity).kind == d->kind) {
      if (*d != it->second.nodeSide) {
        applyObjectData(reg, it->second.entity, *d);
        it->second.nodeSide = *d;
        it->second.entitySide = objectDataOf(reg, it->second.entity);
      }
      continue;
    }
    if (alive) reg.destroy(it->second.entity);  // the kind changed: make it again
    unlink(n->id());
    const ecs::Entity e = spawnObject(reg, assets, *d);
    link(n->id(), e, *d);
    links_[n->id()].entitySide = objectDataOf(reg, e);
  }
  std::vector<NodeId> gone;
  for (const auto& [id, l] : links_)
    if (!seen.count(id)) gone.push_back(id);
  for (NodeId id : gone) {
    const ecs::Entity e = links_[id].entity;
    if (reg.valid(e)) reg.destroy(e);
    unlink(id);
  }
}

void NodeWorld::pull(ecs::Registry& reg, SceneTree& tree, Node* newParent) {
  std::vector<NodeId> ids;
  for (const auto& [id, l] : links_) ids.push_back(id);
  for (NodeId id : ids) {
    Link& l = links_[id];
    Node* n = tree.find(id);
    if (!reg.valid(l.entity)) {
      // removed in the world (Delete key, console): the node goes too, its children move up
      if (n && n->parent()) {
        Node* parent = n->parent();
        int at = n->indexInParent();
        std::vector<Node*> kids;
        for (const auto& c : n->children()) kids.push_back(c.get());
        for (Node* k : kids) {
          const glm::mat4 world = nodes::globalTransform3D(*k);
          tree.reparent(k->id(), parent->id(), at++);
          nodes::setGlobalTransform3D(*k, world);
        }
        tree.remove(id);
      }
      unlink(id);
      continue;
    }
    if (!n) continue;
    const ObjectData cur = objectDataOf(reg, l.entity);
    if (cur != l.entitySide) {
      writeObjectToNode(*n, cur);
      l.entitySide = cur;
      if (auto d = objectOfNode(*n)) l.nodeSide = *d;
    }
  }
  // new in the world (placed with the mouse, imported, console): give each a node
  if (newParent && !tree.find(newParent->id())) newParent = nullptr;
  for (ecs::Entity e : objectEntities(reg)) {
    if (byEntity_.count(e)) continue;
    const ObjectData cur = objectDataOf(reg, e);
    Node* n = addObjectNode(tree, newParent, cur);
    if (!n) continue;
    link(n->id(), e, objectOfNode(*n).value_or(cur));
    links_[n->id()].entitySide = cur;
  }
}

}  // namespace devibe::scene
