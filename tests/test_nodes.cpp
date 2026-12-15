// The node tree (Godot-like scenes): classes, properties, tree edits, saving, undo, transforms.

#include "devibe/nodes/node.h"
#include "devibe/nodes/transform.h"
#include "test_framework.h"

using namespace devibe::nodes;

TEST_CASE(core_classes_exist) {
  ClassDB& db = ClassDB::instance();
  CHECK(db.exists("Node"));
  CHECK(db.exists("Node3D"));
  CHECK(db.exists("Node2D"));
  CHECK(db.isA("Node3D", "Node"));
  CHECK(db.isA("Node2D", "CanvasItem"));
  CHECK(!db.isA("Node2D", "Node3D"));
  CHECK(db.family("Node3D") == Family::Spatial3D);
  // properties of the parents come first
  const auto props = db.properties("Node3D");
  CHECK(!props.empty() && props.front()->name == "editor_description");
  CHECK(db.property("Node3D", "position") != nullptr);
  CHECK(db.property("Node2D", "modulate") != nullptr);  // from CanvasItem
}

TEST_CASE(register_a_module_class) {
  ClassInfo c;
  c.name = "TestBox3D";
  c.parent = "Node3D";
  c.module = "test";
  c.properties = {prop("size", glm::vec3{1.0f}), enumProp("mode", 0, {"a", "b", "c"}),
                  rangeProp("speed", 2.0f, 0.0f, 10.0f, 0.1f)};
  CHECK(ClassDB::instance().registerClass(c));
  CHECK(ClassDB::instance().family("TestBox3D") == Family::Spatial3D);  // from the parent
  ClassInfo bad;
  bad.name = "Orphan";
  bad.parent = "NoSuchClass";
  CHECK(!ClassDB::instance().registerClass(bad));
}

TEST_CASE(properties_defaults_and_conversion) {
  SceneTree tree;
  Node* box = tree.create("TestBox3D", nullptr);
  CHECK(box != nullptr);
  CHECK(box->getVec3("scale") == glm::vec3{1.0f});
  CHECK(!box->isSet("scale"));
  box->set("speed", 50.0f);  // clamped to the range
  CHECK_NEAR(box->getFloat("speed"), 10.0f, 1e-6);
  box->set("speed", 3);  // int -> float
  CHECK_NEAR(box->getFloat("speed"), 3.0f, 1e-6);
  box->set("mode", 7);  // clamped to the enum
  CHECK(box->getInt("mode") == 2);
  box->set("speed", 2.0f);  // back to the default: no longer stored
  CHECK(!box->isSet("speed"));
  const auto rev = box->revision();
  box->set("position", glm::vec3{1, 2, 3});
  CHECK(box->revision() > rev);
  box->set("position", std::string("oops"));  // wrong kind: ignored
  CHECK(box->getVec3("position") == glm::vec3(1, 2, 3));
  box->set("custom_thing", 5);  // unknown property: kept
  CHECK(box->getInt("custom_thing") == 5);
}

TEST_CASE(tree_edits) {
  SceneTree tree("Node3D", "World");
  CHECK(tree.root().name() == "World");
  Node* a = tree.create("Node3D", nullptr, "Group");
  Node* b = tree.create("TestBox3D", a, "Box");
  Node* c = tree.create("TestBox3D", a, "Box");  // same name: made unique
  CHECK(c->name() == "Box2");
  Node* d = tree.create("TestBox3D", a, "Box2");
  CHECK(d->name() == "Box3");
  CHECK(tree.size() == 5);
  CHECK(tree.findByPath("World/Group/Box2") == c);
  CHECK(tree.findByPath("Group/Box") == b);
  CHECK(b->path() == "World/Group/Box");
  CHECK(tree.create("NoSuchClass", nullptr) == nullptr);

  // reorder and reparent
  CHECK(tree.moveTo(d->id(), 0));
  CHECK(a->child(0) == d);
  CHECK(!tree.reparent(a->id(), b->id()));  // not under its own child
  CHECK(tree.reparent(b->id(), tree.root().id()));
  CHECK(b->parent() == &tree.root());
  CHECK(a->childCount() == 2);
  CHECK(tree.rename(c->id(), "Box3"));  // taken by d: becomes unique
  CHECK(c->name() != d->name());

  // duplicate copies children, with new ids, right after the original
  Node* inner = tree.create("Node", c, "Inner");
  inner->set("editor_description", std::string("hello"));
  Node* copy = tree.duplicate(c->id());
  CHECK(copy != nullptr && copy->id() != c->id());
  CHECK(copy->indexInParent() == c->indexInParent() + 1);
  CHECK(copy->childCount() == 1);
  CHECK(copy->child(0)->getString("editor_description") == "hello");
  CHECK(copy->child(0)->id() != inner->id());
  CHECK(tree.find(copy->child(0)->id()) == copy->child(0));

  // remove takes the children too
  const std::size_t before = tree.size();
  CHECK(tree.remove(copy->id()));
  CHECK(tree.size() == before - 2);
  CHECK(!tree.remove(tree.root().id()));

  // change type keeps id and children
  const NodeId cid = c->id();
  CHECK(tree.changeType(cid, "Node3D"));
  CHECK(tree.find(cid)->type() == "Node3D");
  CHECK(tree.find(cid)->childCount() == 1);
}

TEST_CASE(json_round_trip) {
  SceneTree tree("Node3D", "Level");
  Node* g = tree.create("Node3D", nullptr, "Group");
  g->set("position", glm::vec3{1, 0, 2});
  Node* box = tree.create("TestBox3D", g, "Box");
  box->set("mode", 2);
  box->set("speed", 4.5f);
  box->payload = R"({"light":{"intensity":3}})";
  Node* two = tree.create("Node2D", nullptr, "Sprite");
  two->set("modulate", glm::vec4{1, 0, 0, 1});
  // a class from a module that is switched off: still kept
  const std::string text = tree.toJson();

  SceneTree back;
  std::string err;
  CHECK(back.fromJson(text, &err));
  CHECK(back.size() == tree.size());
  CHECK(back.root().name() == "Level");
  Node* b2 = back.findByPath("Group/Box");
  CHECK(b2 != nullptr);
  CHECK(b2->id() == box->id());  // ids are kept (undo keeps the selection)
  CHECK(b2->getInt("mode") == 2);
  CHECK_NEAR(b2->getFloat("speed"), 4.5f, 1e-6);
  CHECK(b2->payload.find("intensity") != std::string::npos);
  CHECK(back.findByPath("Sprite")->getColor("modulate") == glm::vec4(1, 0, 0, 1));
  CHECK(back.toJson() == text);
  // new nodes after loading get new ids
  Node* fresh = back.create("Node", nullptr);
  for (Node* n : tree.all()) CHECK(n->id() != fresh->id());

  // unknown class survives a round trip
  const std::string unknown =
      R"({"format":"devibe-nodes","version":1,"root":{"id":1,"type":"Node","name":"R","children":[{"id":2,"type":"FutureThing","name":"F","props":{"power":3,"tint":[1,2,3,4]}}]}})";
  SceneTree u;
  CHECK(u.fromJson(unknown));
  Node* f = u.findByPath("F");
  CHECK(f && f->type() == "FutureThing" && f->getInt("power") == 3);
  CHECK(u.toJson().find("FutureThing") != std::string::npos);

  CHECK(!u.fromJson("{nope", &err));
  CHECK(!u.fromJson(R"({"format":"other"})", &err));
  CHECK(u.size() == 2);  // a failed load changes nothing
}

TEST_CASE(copy_paste_branch) {
  SceneTree tree;
  Node* a = tree.create("Node3D", nullptr, "A");
  tree.create("Node3D", a, "Child");
  const std::string clip = tree.branchToJson(a->id());
  Node* pasted = tree.pasteBranch(clip, a);
  CHECK(pasted && pasted->parent() == a && pasted->name() == "A" && pasted->childCount() == 1);
  CHECK(tree.pasteBranch("garbage", nullptr) == nullptr);
}

TEST_CASE(history_undo_redo) {
  SceneTree tree;
  TreeHistory h;
  h.reset(tree.toJson());
  tree.create("Node3D", nullptr, "One");
  h.commit(tree.toJson());
  h.commit(tree.toJson());  // nothing changed: no extra step
  CHECK(h.undoSteps() == 1);
  tree.create("Node3D", nullptr, "Two");
  h.commit(tree.toJson());
  CHECK(tree.fromJson(h.undo()));
  CHECK(tree.findByPath("Two") == nullptr && tree.findByPath("One") != nullptr);
  CHECK(tree.fromJson(h.undo()));
  CHECK(tree.size() == 1);
  CHECK(h.canRedo());
  CHECK(tree.fromJson(h.redo()));
  CHECK(tree.findByPath("One") != nullptr);
}

TEST_CASE(transform_3d_parent_child) {
  SceneTree tree;
  Node* parent = tree.create("Node3D", nullptr, "P");
  parent->set("position", glm::vec3{10, 0, 0});
  parent->set("rotation_degrees", glm::vec3{0, 90, 0});
  parent->set("scale", glm::vec3{2.0f});
  Node* child = tree.create("Node3D", parent, "C");
  child->set("position", glm::vec3{1, 0, 0});
  // turned 90 degrees around Y: local +X points to world -Z, doubled by the scale
  const glm::vec3 g = globalPosition3D(*child);
  CHECK_NEAR(g.x, 10.0f, 1e-4);
  CHECK_NEAR(g.z, -2.0f, 1e-4);
  // a plain Node in between passes the transform through
  Node* plain = tree.create("Node", parent, "Plain");
  Node* deep = tree.create("Node3D", plain, "Deep");
  CHECK_NEAR(globalPosition3D(*deep).x, 10.0f, 1e-4);

  // put the child somewhere in the world: local values are worked out
  setGlobalPosition3D(*child, glm::vec3{10, 0, 4});
  CHECK_NEAR(child->getVec3("position").x, -2.0f, 1e-4);
  CHECK_NEAR(globalPosition3D(*child).z, 4.0f, 1e-4);

  glm::mat4 world = compose3D({1, 2, 3}, {0, 45, 0}, {1, 3, 1});
  setGlobalTransform3D(*child, world);
  const Decomposed3D d = decompose3D(globalTransform3D(*child));
  CHECK_NEAR(d.position.y, 2.0f, 1e-4);
  CHECK_NEAR(d.rotationDeg.y, 45.0f, 1e-3);
  CHECK_NEAR(d.scale.y, 3.0f, 1e-4);

  const Decomposed3D e = decompose3D(compose3D({0, 0, 0}, {20, 30, 10}, {1, 1, 1}));
  CHECK_NEAR(e.rotationDeg.x, 20.0f, 1e-3);
  CHECK_NEAR(e.rotationDeg.y, 30.0f, 1e-3);
  CHECK_NEAR(e.rotationDeg.z, 10.0f, 1e-3);
}

TEST_CASE(transform_2d_parent_child) {
  SceneTree tree("Node2D", "Stage");
  Node* p = tree.create("Node2D", nullptr, "P");
  p->set("position", glm::vec2{100, 50});
  p->set("rotation_degrees", 90.0f);
  Node* c = tree.create("Node2D", p, "C");
  c->set("position", glm::vec2{10, 0});
  // y is down on screen: +90 turns +X to +Y (clockwise)
  const glm::vec2 g = globalPosition2D(*c);
  CHECK_NEAR(g.x, 100.0f, 1e-3);
  CHECK_NEAR(g.y, 60.0f, 1e-3);
  setGlobalPosition2D(*c, {100, 70});
  CHECK_NEAR(c->getVec2("position").x, 20.0f, 1e-3);

  // visibility goes down the tree
  CHECK(isVisibleInTree(*c));
  p->set("visible", false);
  CHECK(!isVisibleInTree(*c));
}
