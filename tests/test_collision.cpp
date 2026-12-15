// Module collision: distances between shapes, rays, sweeps, channels and presets, traces through
// a world, sliding along walls, overlap events, and bodies made from a node tree (3D and 2D).

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "devibe/collision/collision.h"
#include "devibe/nodes/node.h"
#include "devibe/scene/node_world.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::collision;

namespace {
bool near(float a, float b, float eps = 2e-3f) { return std::fabs(a - b) <= eps; }
bool near(glm::vec3 a, glm::vec3 b, float eps = 2e-3f) { return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps); }
Pose at(glm::vec3 p) { return Pose{p, glm::mat3{1.0f}}; }
Pose turnedY(glm::vec3 p, float degrees) {
  return Pose{p, glm::mat3(glm::rotate(glm::mat4{1.0f}, glm::radians(degrees), glm::vec3{0, 1, 0}))};
}
Body body(const char* name, Shape shape, Pose pose, const char* preset, std::uint64_t actor) {
  const Preset* p = Settings::project().preset(preset);
  Body b;
  b.name = name;
  b.shape = std::move(shape);
  b.pose = pose;
  b.enabled = p->enabled;
  b.channel = p->objectChannel;
  b.responses = p->responses;
  b.actor = b.node = actor;
  return b;
}
}  // namespace

TEST_CASE(distance_between_simple_shapes) {
  // two balls
  Separation s = separation(Shape::sphere(1.0f), at({0, 0, 0}), Shape::sphere(0.5f), at({4, 0, 0}));
  CHECK(near(s.distance, 2.5f));
  CHECK(near(s.normal, {-1, 0, 0}));  // from B toward A
  CHECK(near(s.pointA, {1, 0, 0}));
  CHECK(near(s.pointB, {3.5f, 0, 0}));
  // a ball above a box
  s = separation(Shape::sphere(0.5f), at({0, 3, 0}), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(near(s.distance, 1.5f));
  CHECK(near(s.normal, {0, 1, 0}));
  // a ball beside a box's corner: the corner is the nearest point
  s = separation(Shape::sphere(0.5f), at({3, 3, 0}), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(near(s.distance, std::sqrt(8.0f) - 0.5f));
  CHECK(near(s.pointB, {1, 1, 0}));
  // an upright capsule next to a box
  s = separation(Shape::capsule(0.5f, 1.0f), at({3, 0, 0}), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(near(s.distance, 1.5f));
  // two boxes, one turned 45 degrees: its corner points at the other
  s = separation(Shape::box({1, 1, 1}), turnedY({4, 0, 0}, 45.0f), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(near(s.distance, 4.0f - 1.0f - std::sqrt(2.0f)));
  // a cylinder standing on its end over a ball
  s = separation(Shape::cylinder(1.0f, 1.0f, 0.5f), at({0, 3, 0}), Shape::sphere(1.0f), at({0, 0, 0}));
  CHECK(near(s.distance, 1.5f));
  // a cone: its tip is nearest when something is above it
  s = separation(Shape::sphere(0.25f), at({0, 3, 0}), Shape::cone(1.0f, 1.0f, 1.0f), at({0, 0, 0}));
  CHECK(near(s.distance, 1.75f));
}

TEST_CASE(overlap_and_the_way_out) {
  // boxes 0.5 into each other along x: the cheapest way out is 0.5 along x
  Separation s = separation(Shape::box({1, 1, 1}), at({1.5f, 0, 0}), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(s.distance < 0.0f);
  CHECK(near(-s.distance, 0.5f));
  CHECK(near(s.normal, {1, 0, 0}));
  CHECK(overlaps(Shape::box({1, 1, 1}), at({1.5f, 0, 0}), Shape::box({1, 1, 1}), at({0, 0, 0})));
  CHECK(!overlaps(Shape::box({1, 1, 1}), at({2.5f, 0, 0}), Shape::box({1, 1, 1}), at({0, 0, 0})));
  // balls that overlap a little
  s = separation(Shape::sphere(1.0f), at({0, 0, 0}), Shape::sphere(1.0f), at({1.5f, 0, 0}));
  CHECK(near(-s.distance, 0.5f));
  CHECK(near(s.normal, {-1, 0, 0}));
  // a ball whose middle is inside a box: out through the nearest face
  s = separation(Shape::sphere(0.25f), at({0.8f, 0, 0}), Shape::box({1, 1, 1}), at({0, 0, 0}));
  CHECK(s.distance < 0.0f);
  CHECK(near(s.normal, {1, 0, 0}));
  CHECK(near(-s.distance, 0.45f));
  // moving A by that much really separates them
  const Pose moved = at(glm::vec3{0.8f, 0, 0} + s.normal * (-s.distance + 0.01f));
  CHECK(!overlaps(Shape::sphere(0.25f), moved, Shape::box({1, 1, 1}), at({0, 0, 0})));
}

TEST_CASE(rays) {
  auto hit = raycast({-5, 0, 0}, {1, 0, 0}, 100.0f, Shape::sphere(1.0f), at({0, 0, 0}));
  CHECK(hit && near(hit->distance, 4.0f) && near(hit->normal, {-1, 0, 0}));
  hit = raycast({-5, 0.5f, 0}, {1, 0, 0}, 100.0f, Shape::box({1, 1, 1}), turnedY({0, 0, 0}, 90.0f));
  CHECK(hit && near(hit->distance, 4.0f) && near(hit->point, {-1, 0.5f, 0}) && near(hit->normal, {-1, 0, 0}));
  CHECK(!raycast({-5, 3, 0}, {1, 0, 0}, 100.0f, Shape::box({1, 1, 1}), at({0, 0, 0})));
  CHECK(!raycast({-5, 0, 0}, {1, 0, 0}, 2.0f, Shape::box({1, 1, 1}), at({0, 0, 0})));  // too short
  // a capsule: its side, and its round top
  hit = raycast({-5, 0, 0}, {1, 0, 0}, 100.0f, Shape::capsule(0.5f, 1.5f), at({0, 0, 0}));
  CHECK(hit && near(hit->distance, 4.5f));
  hit = raycast({0, 5, 0}, {0, -1, 0}, 100.0f, Shape::capsule(0.5f, 1.5f), at({0, 0, 0}));
  CHECK(hit && near(hit->distance, 3.5f) && near(hit->normal, {0, 1, 0}));
  // the other shapes go through the general way
  hit = raycast({-5, 0, 0}, {1, 0, 0}, 100.0f, Shape::cylinder(1.0f, 1.0f, 1.0f), at({0, 0, 0}));
  CHECK(hit && near(hit->distance, 4.0f, 5e-3f) && near(hit->normal, {-1, 0, 0}, 1e-2f));
  hit = raycast({0, 5, 0}, {0, -1, 0}, 100.0f, Shape::ellipsoid({1.0f, 2.0f, 1.0f}), at({0, 0, 0}));
  CHECK(hit && near(hit->distance, 3.0f, 5e-3f));
  // starting inside
  hit = raycast({0, 0, 0}, {1, 0, 0}, 10.0f, Shape::sphere(1.0f), at({0, 0, 0}));
  CHECK(hit && hit->startInside && near(hit->distance, 0.0f));
}

TEST_CASE(moving_shapes) {
  // a ball rolling toward a wall: stops when its skin touches
  auto hit = sweep(Shape::sphere(0.5f), at({-5, 0, 0}), {10, 0, 0}, Shape::box({1, 2, 2}), at({0, 0, 0}));
  CHECK(hit && near(hit->time, 0.35f, 1e-3f) && near(hit->normal, {-1, 0, 0}, 1e-2f));
  // passing beside it
  CHECK(!sweep(Shape::sphere(0.5f), at({-5, 5, 0}), {10, 0, 0}, Shape::box({1, 2, 2}), at({0, 0, 0})));
  // a box against a box
  hit = sweep(Shape::box({0.5f, 0.5f, 0.5f}), at({0, 5, 0}), {0, -10, 0}, Shape::box({2, 0.5f, 2}), at({0, 0, 0}));
  CHECK(hit && near(hit->time, 0.4f, 1e-3f) && near(hit->normal, {0, 1, 0}, 1e-2f));
  // moving away from something it touches is not a hit
  CHECK(!sweep(Shape::sphere(0.5f), at({-1.5f, 0, 0}), {-3, 0, 0}, Shape::box({1, 2, 2}), at({0, 0, 0})));
}

TEST_CASE(channels_and_presets) {
  const Settings& s = Settings::project();
  CHECK(s.channelIndex("WorldStatic") == WorldStatic && s.channelIndex("Pawn") == Pawn && s.channelIndex("Visibility") == Visibility);
  const Preset* block = s.preset("BlockAll");
  const Preset* pawn = s.preset("Pawn");
  const Preset* trigger = s.preset("Trigger");
  const Preset* none = s.preset("NoCollision");
  CHECK(block && pawn && trigger && none);
  CHECK(!block->description.empty());  // every preset says what it is for
  // both must block to block; the weaker answer wins
  CHECK(pairResponse(pawn->objectChannel, pawn->responses, block->objectChannel, block->responses) == Response::Block);
  CHECK(pairResponse(pawn->objectChannel, pawn->responses, trigger->objectChannel, trigger->responses) == Response::Overlap);
  CHECK(pairResponse(pawn->objectChannel, pawn->responses, none->objectChannel, none->responses) == Response::Ignore);
  CHECK(pawn->responses[Visibility] == Response::Ignore);  // sight lines pass through characters
  // answers as text and back
  const std::string text = responsesToText(pawn->responses, s);
  CHECK(text == "*:B,Visibility:I");
  CHECK(responsesFromText(text, s) == pawn->responses);
  CHECK(responsesFromText("*:O,Pawn:B", s)[Pawn] == Response::Block);
  CHECK(responsesFromText("*:O,Pawn:B", s)[WorldStatic] == Response::Overlap);
}

TEST_CASE(project_channels_and_presets_as_json) {
  Settings s;
  std::string error;
  CHECK(s.addChannel({"Enemy", "敵", false, Response::Block}, &error));
  CHECK(!s.addChannel({"Enemy", "", false, Response::Block}, &error));  // taken
  CHECK(s.channelIndex("Enemy") == kFirstCustomChannel);
  CHECK(s.preset("BlockAll")->responses[kFirstCustomChannel] == Response::Block);     // old presets get its default
  CHECK(s.preset("NoCollision")->responses[kFirstCustomChannel] == Response::Ignore);
  Preset p;
  p.name = "EnemyBody";
  p.description = "敵の体。プレイヤーとは重なるだけ";
  p.objectChannel = s.channelIndex("Enemy");
  p.responses[Pawn] = Response::Overlap;
  CHECK(s.setPreset(p, &error));
  Preset bad = p;
  bad.name = "BlockAll";
  CHECK(!s.setPreset(bad, &error));  // the built-in ones stay as they are
  const std::string json = s.toJson();
  Settings back;
  CHECK(back.fromJson(json, &error));
  CHECK(back.channelIndex("Enemy") == kFirstCustomChannel);
  CHECK(back.preset("EnemyBody") && back.preset("EnemyBody")->responses[Pawn] == Response::Overlap);
  CHECK(back.preset("EnemyBody")->description == p.description);
  CHECK(back.toJson() == json);
  CHECK(!back.fromJson("{\"format\":\"something-else\"}", &error));
  CHECK(back.preset("EnemyBody") != nullptr);  // a file that cannot be read changes nothing
  CHECK(back.removePreset("EnemyBody") && !back.removePreset("BlockAll"));
  CHECK(back.removeChannel("Enemy") && !back.removeChannel("Pawn"));
}

TEST_CASE(line_traces_through_a_world) {
  World w;
  const BodyId wall = w.add(body("Wall", Shape::box({0.5f, 2, 2}), at({5, 0, 0}), "BlockAll", 1));
  const BodyId zone = w.add(body("Zone", Shape::sphere(1.0f), at({2, 0, 0}), "Trigger", 2));
  const BodyId glass = w.add(body("Glass", Shape::box({0.1f, 2, 2}), at({3.5f, 0, 0}), "InvisibleWall", 3));
  const BodyId ghost = w.add(body("Ghost", Shape::box({0.5f, 2, 2}), at({1, 0, 0}), "NoCollision", 4));
  (void)ghost;
  // sight (Visibility): the trigger and the invisible wall ignore it, the wall blocks
  auto hit = w.lineTrace({0, 0, 0}, {10, 0, 0}, Query::onChannel(Visibility));
  CHECK(hit && hit->body == wall && near(hit->distance, 4.5f) && near(hit->normal, {-1, 0, 0}));
  CHECK(near(hit->impactPoint, {4.5f, 0, 0}));
  // the camera channel: the invisible wall blocks it; the trigger overlaps (seen by the multi trace)
  hit = w.lineTrace({0, 0, 0}, {10, 0, 0}, Query::onChannel(Camera));
  CHECK(hit && hit->body == glass);
  const auto all = w.lineTraceMulti({0, 0, 0}, {10, 0, 0}, Query::onChannel(Camera));
  CHECK(all.size() == 2 && all[0].body == zone && !all[0].blocking && all[1].body == glass && all[1].blocking);
  // as a Pawn would move: blocked by the invisible wall too, and never by its own actor
  hit = w.lineTrace({0, 0, 0}, {10, 0, 0}, Query::likePreset(*Settings::project().preset("Pawn")));
  CHECK(hit && hit->body == glass);
  hit = w.lineTrace({0, 0, 0}, {10, 0, 0}, Query::likePreset(*Settings::project().preset("Pawn"), 3));
  CHECK(hit && hit->body == wall);
  CHECK(!w.lineTrace({0, 5, 0}, {10, 5, 0}, Query::onChannel(Visibility)));  // over the top
  // a ball swept along the same line stops half a meter earlier
  hit = w.sweep(Shape::sphere(0.5f), glm::mat3{1.0f}, {0, 0, 0}, {10, 0, 0}, Query::onChannel(Visibility));
  CHECK(hit && hit->body == wall && near(hit->location, {4.0f, 0, 0}, 5e-3f));
  // what is in a place
  const auto inside = w.overlap(Shape::sphere(0.5f), at({2.2f, 0, 0}), Query::likePreset(*Settings::project().preset("Pawn")));
  CHECK(inside.size() == 1 && inside[0] == zone);
}

TEST_CASE(sliding_along_walls) {
  World w;
  w.add(body("Wall", Shape::box({0.5f, 2, 20}), at({3, 0, 0}), "BlockAll", 1));
  const BodyId me = w.add(body("Me", Shape::capsule(0.5f, 1.0f), at({0, 0, 0}), "Pawn", 2));
  // straight at the wall: stops with the capsule touching it
  World::MoveResult r = w.moveAndSlide(me, {5, 0, 0});
  CHECK(near(r.position.x, 2.0f, 5e-3f) && r.hits.size() == 1 && near(r.hits[0].normal, {-1, 0, 0}, 1e-2f));
  // at an angle: the part along the wall is kept
  r = w.moveAndSlide(me, {1, 0, 2});
  CHECK(near(r.position.x, 2.0f, 5e-3f) && near(r.position.z, 2.0f, 5e-3f));
  // a trigger does not stop anyone
  w.add(body("Zone", Shape::box({1, 2, 1}), at({0, 0, 6}), "Trigger", 3));
  r = w.moveAndSlide(me, {-2, 0, 6});
  CHECK(near(r.position, {0, 0, 8}, 1e-2f) && r.hits.empty());
  // a corner: two walls stop the move
  w.add(body("Wall2", Shape::box({5, 2, 0.5f}), at({0, 0, 12}), "BlockAll", 4));
  w.setPose(me, at({1.9f, 0, 10}));
  r = w.moveAndSlide(me, {3, 0, 3});
  CHECK(r.position.x <= 2.01f && r.position.z <= 11.01f);
  // started inside a wall: pushed out first
  w.setPose(me, at({2.4f, 0, 0}));
  r = w.moveAndSlide(me, {0, 0, 0.5f});
  CHECK(r.position.x <= 2.01f);
}

TEST_CASE(overlap_events_begin_and_end) {
  World w;
  const BodyId zone = w.add(body("Zone", Shape::box({1, 1, 1}), at({0, 0, 0}), "Trigger", 1));
  const BodyId me = w.add(body("Me", Shape::sphere(0.5f), at({5, 0, 0}), "Pawn", 2));
  std::vector<Event> ev;
  w.step(ev);
  CHECK(ev.empty());
  w.setPose(me, at({1.2f, 0, 0}));
  w.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::BeginOverlap);
  CHECK(eventText(ev[0]) == "BeginOverlap: Zone <- Me");
  CHECK(w.overlapping(zone, me));
  ev.clear();
  w.step(ev);
  CHECK(ev.empty());  // still inside: nothing new
  w.setPose(me, at({5, 0, 0}));
  w.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::EndOverlap);
  // "generate overlap events" off on one side: no events
  ev.clear();
  Body quiet = *w.find(zone);
  quiet.overlapEvents = false;
  w.update(zone, quiet);
  w.setPose(me, at({1.0f, 0, 0}));
  w.step(ev);
  CHECK(ev.empty());
  // removing a body ends its overlaps
  quiet.overlapEvents = true;
  w.update(zone, quiet);
  w.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::BeginOverlap);
  ev.clear();
  w.remove(me);
  w.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::EndOverlap && ev[0].nameB == "Me");
  // blocking pairs are not overlaps; a hit event comes from the move
  World w2;
  Body wall = body("Wall", Shape::box({0.5f, 2, 2}), at({3, 0, 0}), "BlockAll", 1);
  wall.hitEvents = true;
  w2.add(wall);
  const BodyId runner = w2.add(body("Runner", Shape::sphere(0.5f), at({0, 0, 0}), "Pawn", 2));
  w2.moveAndSlide(runner, {5, 0, 0});
  ev.clear();
  w2.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::Hit && near(ev[0].point, {2.5f, 0, 0}, 1e-2f));
}

TEST_CASE(bodies_from_a_node_tree) {
  collision::registerModule();
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* enemy = tree.create("Node3D", &tree.root(), "Enemy");
  enemy->set("position", glm::vec3{4, 0, 0});
  nodes::Node* boxNode = tree.create("BoxCollision3D", enemy, "Body");
  boxNode->set("box_extent", glm::vec3{1, 2, 1});
  boxNode->set("collision_preset", std::string("BlockAllDynamic"));
  nodes::Node* sense = tree.create("SphereCollision3D", enemy, "Sense");
  sense->set("sphere_radius", 3.0f);  // default preset: OverlapAllDynamic
  nodes::Node* block = tree.create("MeshInstance3D", &tree.root(), "Block");  // a cube: BlockAll by itself
  block->set("position", glm::vec3{-4, 0, 0});
  nodes::Node* hero = tree.create("Player3D", &tree.root(), "Player");

  SceneCollision sc;
  sc.sync(tree);
  CHECK(sc.world().bodies().size() == 4);
  const Body* b = sc.world().find(sc.bodyOf(boxNode->id()));
  CHECK(b && b->actor == enemy->id() && b->shape.type == Shape::Type::Box && near(b->pose.position, {4, 0, 0}));
  CHECK(b->channel == WorldDynamic && b->enabled == Enabled::QueryAndPhysics);
  const Body* blockBody = sc.world().find(sc.bodyOf(block->id()));
  CHECK(blockBody && blockBody->terrain && near(blockBody->pose.position, {-4, 0.5f, 0}));  // stands on its position
  const Body* heroBody = sc.world().find(sc.bodyOf(hero->id()));
  CHECK(heroBody && heroBody->channel == Pawn && heroBody->shape.type == Shape::Type::Capsule && !heroBody->terrain);
  // a trace from above the block finds it; one toward the enemy finds its box, not the sensing ball
  auto hit = sc.world().lineTrace({-4, 5, 0}, {-4, -1, 0}, Query::onChannel(Visibility));
  CHECK(hit && hit->node == block->id() && near(hit->impactPoint, {-4, 1, 0}));
  hit = sc.world().lineTrace({0.5f, 0.5f, 0}, {10, 0.5f, 0}, Query::onChannel(Visibility, hero->id()));
  CHECK(hit && hit->node == boxNode->id() && near(hit->distance, 2.5f));
  // the parent moves and grows: the shape follows
  enemy->set("position", glm::vec3{8, 0, 0});
  enemy->set("scale", glm::vec3{2.0f});
  sc.sync(tree);
  b = sc.world().find(sc.bodyOf(boxNode->id()));
  CHECK(near(b->pose.position, {8, 0, 0}) && near(b->shape.half, {2, 4, 2}));
  // Custom: set by hand, starting from what the preset had
  makeCustom(*sense);
  CHECK(sense->getString("collision_preset") == kCustomPreset && sense->getString("collision_responses") == "*:O");
  sense->set("collision_responses", std::string("*:I,Pawn:O"));
  NodeSettings ns = settingsOfNode(*sense);
  CHECK(ns.responses[Pawn] == Response::Overlap && ns.responses[WorldStatic] == Response::Ignore && ns.enabled == Enabled::QueryOnly);
  // hidden or removed nodes have no body; an unknown preset means no collision
  boxNode->set("visible", false);
  tree.remove(block->id());
  sense->set("collision_preset", std::string("NoSuchPreset"));
  sc.sync(tree);
  CHECK(sc.world().bodies().size() == 2);
  CHECK(sc.bodyOf(boxNode->id()) == kNoBody);
  CHECK(sc.world().find(sc.bodyOf(sense->id()))->enabled == Enabled::NoCollision);
}

TEST_CASE(shapes_in_2d) {
  collision::registerModule();
  nodes::SceneTree tree("Node2D", "Scene");
  nodes::Node* coin = tree.create("CircleCollision2D", &tree.root(), "Coin");
  coin->set("position", glm::vec2{300, 200});
  coin->set("circle_radius", 20.0f);
  nodes::Node* hero = tree.create("Node2D", &tree.root(), "Hero");
  hero->set("position", glm::vec2{100, 200});
  nodes::Node* heroBody = tree.create("CapsuleCollision2D", hero, "Body");
  heroBody->set("collision_preset", std::string("Pawn"));
  nodes::Node* floor = tree.create("BoxCollision2D", &tree.root(), "Floor");
  floor->set("position", glm::vec2{400, 400});
  floor->set("box_extent", glm::vec2{400, 20});
  floor->set("collision_preset", std::string("BlockAll"));
  // a 3D shape at the same numbers never meets the 2D ones
  nodes::Node* far3d = tree.create("SphereCollision3D", &tree.root(), "Other");
  far3d->set("sphere_radius", 1000.0f);

  SceneCollision sc;
  sc.sync(tree);
  World& w = sc.world();
  CHECK(w.find(sc.bodyOf(coin->id()))->space == Space::Canvas2D);
  std::vector<Event> ev;
  w.step(ev);
  CHECK(ev.empty());
  // the hero walks right onto the coin
  const BodyId me = sc.bodyOf(heroBody->id());
  World::MoveResult r = w.moveAndSlide(me, {190, 0, 0});
  CHECK(near(r.position.x, 290.0f, 1e-2f) && r.hits.empty());
  w.step(ev);
  CHECK(ev.size() == 1 && ev[0].type == Event::Type::BeginOverlap);
  // and falls onto the floor: stopped with the capsule's end on it (never pushed out of the plane)
  r = w.moveAndSlide(me, {0, 400, 0});
  CHECK(near(r.position.y, 400.0f - 20.0f - 40.0f, 0.05f) && near(r.position.z, 0.0f));
  CHECK(r.hits.size() == 1 && near(r.hits[0].normal, {0, -1, 0}, 1e-2f));
  // a 2D line trace down from above the floor
  auto hit = w.lineTrace({600, 0, 0}, {600, 800, 0}, Query::onChannel(Visibility, 0, Space::Canvas2D));
  CHECK(hit && hit->node == floor->id() && near(hit->distance, 380.0f, 1e-2f));
  CHECK(!w.lineTrace({600, 0, 0}, {600, 800, 0}, Query::onChannel(Visibility)).has_value() ||
        w.lineTrace({600, 0, 0}, {600, 800, 0}, Query::onChannel(Visibility))->node == far3d->id());
}

TEST_CASE(wire_frames_for_showing_collision) {
  CHECK(wireframe(Shape::box({1, 1, 1}), at({0, 0, 0})).size() == 24);  // 12 edges
  CHECK(!wireframe(Shape::sphere(1.0f), at({0, 0, 0})).empty());
  CHECK(!wireframe(Shape::capsule(0.5f, 1.0f), at({0, 0, 0})).empty());
  // a wedge has 9 edges (lines across its faces are left out)
  const Shape wedge = Shape::convex({{-1, -1, -1}, {1, -1, -1}, {-1, -1, 1}, {1, -1, 1}, {-1, 1, -1}, {1, 1, -1}});
  CHECK(wireframe(wedge, at({0, 0, 0})).size() == 18);
}
