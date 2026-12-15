// The 3D world as nodes: tree <-> ECS world in both directions, old scene files, parents moving children.

#include "devibe/nodes/transform.h"
#include "devibe/scene/node_world.h"
#include "test_framework.h"

using namespace devibe;
using scene::ObjectData;
using scene::PrefabKind;

namespace {
ObjectData obj(PrefabKind k, glm::vec3 p) { return scene::makeDefaultObject(k, p); }
}  // namespace

TEST_CASE(classes_for_every_kind) {
  scene::registerWorldNodeClasses();
  for (const scene::PrefabInfo& info : scene::allPrefabs()) {
    const std::string cls = scene::worldClassOf(info.kind);
    CHECK(nodes::ClassDB::instance().isA(cls, "Node3D"));
    // a node made from an object gives the same object back
    nodes::SceneTree tree;
    ObjectData d = obj(info.kind, {1.5f, 0.0f, -2.0f});
    d.yawDeg = 30.0f;
    nodes::Node* n = scene::addObjectNode(tree, nullptr, d);
    CHECK(n != nullptr);
    const auto back = scene::objectOfNode(*n);
    CHECK(back.has_value());
    if (!back) continue;
    CHECK(back->kind == info.kind);
    CHECK_NEAR(back->position.x, 1.5f, 1e-4);
    CHECK_NEAR(back->yawDeg, 30.0f, 1e-3);
    CHECK_NEAR(back->scale.y, d.scale.y, 1e-4);
    CHECK(back->color == d.color);
    if (scene::prefabInfo(info.kind).shape == scene::PrefabShape::Light) {
      CHECK_NEAR(back->light.pitchDeg, d.light.pitchDeg, 1e-3);
      CHECK_NEAR(back->light.intensity, d.light.intensity, 1e-5);
    }
  }
}

TEST_CASE(volume_numbers_survive) {
  nodes::SceneTree tree;
  ObjectData v = obj(PrefabKind::PostVolume, {});
  v.volume.settings.bloomIntensity = 0.77f;
  nodes::Node* n = scene::addObjectNode(tree, nullptr, v);
  nodes::SceneTree back;
  CHECK(back.fromJson(tree.toJson()));
  const auto d = scene::objectOfNode(*back.find(n->id()));
  CHECK(d && std::abs(d->volume.settings.bloomIntensity - 0.77f) < 1e-5f);
}

TEST_CASE(sun_shadow_properties) {
  // the sun's shadow settings are properties of its node, in both directions
  scene::registerWorldNodeClasses();
  nodes::SceneTree tree;
  ObjectData sun = obj(PrefabKind::DirectionalLight, {0, 4, 0});
  nodes::Node* n = scene::addObjectNode(tree, nullptr, sun);
  CHECK(n && !n->getBool("shadow_enabled"));
  CHECK(nodes::ClassDB::instance().property("DirectionalLight3D", "shadow_enabled") != nullptr);
  CHECK(nodes::ClassDB::instance().property("OmniLight3D", "shadow_enabled") == nullptr);  // only the sun, for now
  n->set("shadow_enabled", true);
  n->set("shadow_strength", 0.5f);
  n->set("shadow_distance", 12.0f);
  n->set("shadow_softness", 2.0f);
  const auto d = scene::objectOfNode(*n);
  CHECK(d && d->light.castShadows);
  CHECK(d && std::abs(d->light.shadowStrength - 0.5f) < 1e-5f && std::abs(d->light.shadowDistance - 12.0f) < 1e-5f &&
        std::abs(d->light.shadowSoftness - 2.0f) < 1e-5f);
  ObjectData changed = *d;
  changed.light.castShadows = false;
  changed.light.shadowDistance = 20.0f;
  scene::writeObjectToNode(*n, changed);
  CHECK(!n->getBool("shadow_enabled"));
  CHECK_NEAR(n->getFloat("shadow_distance"), 20.0f, 1e-4);
}

TEST_CASE(old_files_and_one_player) {
  nodes::SceneTree tree;
  scene::treeFromObjects(tree, {obj(PrefabKind::Cube, {1, 0, 0}), obj(PrefabKind::Tree, {2, 0, 0})});
  CHECK(tree.size() == 4);  // root, cube, tree, player added
  CHECK(scene::objectsOfTree(tree).size() == 3);
  scene::treeFromObjects(tree, {obj(PrefabKind::Player, {}), obj(PrefabKind::Player, {3, 0, 0})});
  CHECK(scene::objectsOfTree(tree).size() == 1);
}

TEST_CASE(push_pull_both_ways) {
  ecs::Registry reg;
  const scene::SceneAssets assets{};  // no GPU: empty handles are fine for logic
  nodes::SceneTree tree;
  scene::treeFromObjects(tree, {obj(PrefabKind::Cube, {1, 0, 0})});
  scene::NodeWorld world;
  world.rebuild(reg, assets, tree);
  CHECK(scene::objectEntities(reg).size() == 2);  // cube + player

  nodes::Node* cube = tree.findByPath("Cube");
  CHECK(cube != nullptr);
  const ecs::Entity e = world.entityOf(cube->id());
  CHECK(reg.valid(e));
  CHECK(world.nodeOf(e) == cube->id());

  // inspector edit -> world
  cube->set("position", glm::vec3{5, 0, 5});
  world.push(reg, assets, tree);
  CHECK_NEAR(reg.get<scene::Transform>(e).position.x, 5.0f, 1e-5);

  // dragged in the world -> node
  reg.get<scene::Transform>(e).position = {7, 0, 2};
  world.pull(reg, tree);
  CHECK_NEAR(cube->getVec3("position").x, 7.0f, 1e-4);
  world.push(reg, assets, tree);  // nothing changed on the node side: the world keeps its value
  CHECK_NEAR(reg.get<scene::Transform>(e).position.x, 7.0f, 1e-5);

  // a group (plain Node3D) moves its children
  nodes::Node* group = tree.create("Node3D", nullptr, "Group");
  CHECK(tree.reparent(cube->id(), group->id()));
  nodes::setGlobalPosition3D(*cube, {7, 0, 2});
  group->set("position", glm::vec3{0, 0, 10});
  world.push(reg, assets, tree);
  CHECK_NEAR(reg.get<scene::Transform>(e).position.z, 12.0f, 1e-4);
  // hidden group: its objects leave the world, and come back when shown
  group->set("visible", false);
  world.push(reg, assets, tree);
  CHECK(!reg.valid(e));
  group->set("visible", true);
  world.push(reg, assets, tree);
  const ecs::Entity e2 = world.entityOf(cube->id());
  CHECK(reg.valid(e2));

  // changing the shape remakes the entity
  cube->set("mesh", 4);  // sphere
  world.push(reg, assets, tree);
  CHECK(reg.get<scene::SceneObject>(world.entityOf(cube->id())).kind == PrefabKind::Sphere);

  // placed in the world (mouse): gets a node under the chosen parent
  scene::spawnObject(reg, assets, obj(PrefabKind::Cone, {0, 0, 0}));
  world.pull(reg, tree, group);
  CHECK(group->childCount() == 2);

  // deleted in the world: node removed, children move up
  nodes::Node* kid = tree.create("Node3D", cube, "Kid");
  kid->set("position", glm::vec3{1, 0, 0});
  const glm::vec3 kidWorld = nodes::globalPosition3D(*kid);
  reg.destroy(world.entityOf(cube->id()));
  world.pull(reg, tree);
  CHECK(tree.findByPath("Group/Sphere") == nullptr);
  nodes::Node* moved = tree.findByPath("Group/Kid");
  CHECK(moved != nullptr);
  if (moved) CHECK_NEAR(nodes::globalPosition3D(*moved).x, kidWorld.x, 1e-4);

  // node removed from the tree: entity goes
  nodes::Node* cone = group->child(0)->type() == "MeshInstance3D" ? group->child(0) : group->child(1);
  const ecs::Entity coneE = world.entityOf(cone->id());
  tree.remove(cone->id());
  world.push(reg, assets, tree);
  CHECK(!reg.valid(coneE));
}
