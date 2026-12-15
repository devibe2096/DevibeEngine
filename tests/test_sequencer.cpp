// Module sequencer: keys and how values go between them, tracks on 3D / 2D nodes, camera cuts,
// triggers and fades, playing in the game, and looking at a moment while editing without the
// saved scene changing.

#include <cmath>

#include "devibe/nodes/node.h"
#include "devibe/nodes/transform.h"
#include "devibe/sequencer/sequencer.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::sequencer;

namespace {
bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool near(glm::vec3 a, glm::vec3 b, float eps = 1e-3f) { return glm::distance(a, b) <= eps; }

Key key(float t, glm::vec4 v, Interp i = Interp::Cubic) { return Key{t, v, i}; }

// A scene with a door and a sequence that lifts it from y 0 to y 2 in one second (straight).
struct DoorScene {
  nodes::SceneTree tree{"Node3D", "Scene"};
  nodes::Node* door = nullptr;
  nodes::Node* seq = nullptr;
  DoorScene() {
    registerModule();
    door = tree.create("Node3D", &tree.root(), "Door");
    door->set("position", glm::vec3{3.0f, 0.0f, 3.0f});
    seq = tree.create("Sequence", &tree.root(), "Intro");
    seq->set("duration", 2.0f);
    SequenceData d;
    Track& t = addTrack(d, "Scene/Door", "position");
    setKey(t.keys, 0.0f, {3.0f, 0.0f, 3.0f, 0.0f}, Interp::Linear);
    setKey(t.keys, 1.0f, {3.0f, 2.0f, 3.0f, 0.0f}, Interp::Linear);
    setData(*seq, d);
  }
};
}  // namespace

TEST_CASE(classes) {
  registerModule();
  nodes::ClassDB& db = nodes::ClassDB::instance();
  CHECK(db.exists("Sequence") && db.find("Sequence")->module == "sequencer");
  CHECK(db.isA("Camera3D", "Node3D"));
  CHECK(db.property("Sequence", "duration") && db.property("Sequence", "autoplay") && db.property("Camera3D", "fov"));
}

TEST_CASE(keys_stay_in_time_order) {
  std::vector<Key> keys;
  CHECK(setKey(keys, 1.0f, glm::vec4{1.0f}) == 0);
  CHECK(setKey(keys, 0.0f, glm::vec4{0.0f}) == 0);
  CHECK(setKey(keys, 2.0f, glm::vec4{2.0f}) == 2);
  CHECK(keys.size() == 3 && keys[0].time == 0.0f && keys[1].time == 1.0f && keys[2].time == 2.0f);
  // the same time again changes the value, it does not add a key
  keys[1].interp = Interp::Linear;
  CHECK(setKey(keys, 1.0002f, glm::vec4{5.0f}) == 1);
  CHECK(keys.size() == 3 && keys[1].value.x == 5.0f && keys[1].interp == Interp::Linear);
  CHECK(keyAt(keys, 2.0f) == 2 && keyAt(keys, 1.5f) == -1 && keyAt(keys, 1.4f, 0.5f) == 1);
}

TEST_CASE(values_between_keys) {
  // before the first and after the last key the value stays
  std::vector<Key> keys{key(1.0f, glm::vec4{10.0f}, Interp::Linear), key(3.0f, glm::vec4{20.0f}, Interp::Constant), key(4.0f, glm::vec4{0.0f})};
  CHECK(evaluate({}, 1.0f) == glm::vec4{0.0f});
  CHECK(near(evaluate(keys, 0.0f).x, 10.0f) && near(evaluate(keys, 9.0f).x, 0.0f));
  CHECK(near(evaluate(keys, 2.0f).x, 15.0f));   // linear: half way
  CHECK(near(evaluate(keys, 3.5f).x, 20.0f));   // constant: holds until the next key
  CHECK(near(evaluate(keys, 4.0f).x, 0.0f));
  CHECK(near(evaluateStepped(keys, 2.9f).x, 10.0f) && near(evaluateStepped(keys, 3.0f).x, 20.0f));
}

TEST_CASE(cubic_eases_and_never_overshoots) {
  // two keys: slow at both ends, half way in the middle
  std::vector<Key> two{key(0.0f, glm::vec4{0.0f}), key(1.0f, glm::vec4{1.0f})};
  CHECK(near(evaluate(two, 0.5f).x, 0.5f));
  CHECK(evaluate(two, 0.1f).x < 0.05f && evaluate(two, 0.9f).x > 0.95f);
  // through a middle key the value keeps moving (no stop like with two eased halves)
  std::vector<Key> three{key(0.0f, glm::vec4{0.0f}), key(1.0f, glm::vec4{1.0f}), key(2.0f, glm::vec4{2.0f})};
  CHECK(near(evaluate(three, 1.0f).x, 1.0f));
  CHECK(evaluate(three, 1.1f).x - evaluate(three, 0.9f).x > 0.15f);
  // uneven keys with a peak: between two keys the value never leaves the range of those two
  std::vector<Key> bumpy{key(0.0f, glm::vec4{0.0f}), key(0.2f, glm::vec4{5.0f}), key(2.0f, glm::vec4{5.5f}),
                         key(2.1f, glm::vec4{-3.0f}), key(4.0f, glm::vec4{-3.0f}), key(5.0f, glm::vec4{1.0f})};
  int outside = 0;
  for (std::size_t i = 0; i + 1 < bumpy.size(); ++i) {
    const float lo = std::min(bumpy[i].value.x, bumpy[i + 1].value.x), hi = std::max(bumpy[i].value.x, bumpy[i + 1].value.x);
    for (int s = 0; s <= 50; ++s) {
      const float t = bumpy[i].time + (bumpy[i + 1].time - bumpy[i].time) * static_cast<float>(s) / 50.0f;
      const float v = evaluate(bumpy, t).x;
      if (v < lo - 1e-3f || v > hi + 1e-3f) ++outside;
    }
  }
  CHECK(outside == 0);
}

TEST_CASE(json_round_trip_in_the_node) {
  registerModule();
  SequenceData d;
  Track& t = addTrack(d, "Scene/Door", "position");
  setKey(t.keys, 0.0f, {1.0f, 2.0f, 3.0f, 0.0f}, Interp::Linear);
  setKey(t.keys, 1.5f, {4.0f, 0.0f, 0.0f, 0.0f}, Interp::Constant);
  Track& c = addTrack(d, "Scene/Lamp", "light_color");
  setKey(c.keys, 0.25f, {1.0f, 0.5f, 0.25f, 1.0f});
  c.enabled = false;
  d.cuts = {{0.0f, "Scene/CamA", 0.0f}, {1.0f, "Scene/CamB", 0.5f}, {2.0f, "", 0.25f}};
  d.triggers = {{0.5f, "Scene/Boom"}};
  setKey(d.fade, 0.0f, glm::vec4{1.0f, 0.0f, 0.0f, 0.0f}, Interp::Linear);
  setKey(d.fade, 1.0f, glm::vec4{0.0f}, Interp::Linear);

  SequenceData back;
  CHECK(fromJson(toJson(d), back) && back == d);
  CHECK(!fromJson("[1, 2", back) && back.empty());

  // kept in the node's payload, next to whatever else is there, and saved with the tree
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* seq = tree.create("Sequence", &tree.root(), "Intro");
  seq->payload = R"({"other":{"keep":1}})";
  setData(*seq, d);
  CHECK(dataOf(*seq) == d && seq->payload.find("\"keep\"") != std::string::npos);
  nodes::SceneTree loaded;
  CHECK(loaded.fromJson(tree.toJson()));
  CHECK(loaded.findByPath("Scene/Intro") && dataOf(*loaded.findByPath("Scene/Intro")) == d);
  // an empty sequence leaves nothing behind
  setData(*seq, SequenceData{});
  CHECK(dataOf(*seq).empty() && seq->payload.find("sequence") == std::string::npos && seq->payload.find("keep") != std::string::npos);
  CHECK(near(lastTime(d), 2.25f));
}

TEST_CASE(tracks_move_3d_2d_and_switches) {
  registerModule();
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* door = tree.create("Node3D", &tree.root(), "Door");
  nodes::Node* sprite = tree.create("Node2D", &tree.root(), "Logo");
  SequenceData d;
  Track& pos = addTrack(d, "Scene/Door", "position");
  setKey(pos.keys, 0.0f, {0.0f, 0.0f, 0.0f, 0.0f}, Interp::Linear);
  setKey(pos.keys, 2.0f, {0.0f, 4.0f, 0.0f, 0.0f});
  Track& vis = addTrack(d, "Scene/Door", "visible");
  setKey(vis.keys, 0.0f, glm::vec4{1.0f, 0.0f, 0.0f, 0.0f});
  setKey(vis.keys, 1.0f, glm::vec4{0.0f});
  Track& p2 = addTrack(d, "Logo", "position");  // a path may leave out the root's name
  setKey(p2.keys, 0.0f, {100.0f, 50.0f, 0.0f, 0.0f}, Interp::Linear);
  setKey(p2.keys, 1.0f, {300.0f, 50.0f, 0.0f, 0.0f});
  Track& tint = addTrack(d, "Scene/Logo", "modulate");
  setKey(tint.keys, 0.0f, {1.0f, 1.0f, 1.0f, 0.0f}, Interp::Linear);
  setKey(tint.keys, 1.0f, {1.0f, 1.0f, 1.0f, 1.0f});
  addTrack(d, "Scene/Nobody", "position").keys.push_back(key(0.0f, glm::vec4{9.0f}));  // a node that is not there: skipped
  addTrack(d, "Scene/Door", "editor_description").keys.push_back(key(0.0f, glm::vec4{1.0f}));  // text: skipped
  CHECK(d.tracks.size() == 6 && d.tracks[2].target == "Scene/Door");  // tracks of one node stay together

  std::vector<nodes::NodeId> changed;
  apply(d, tree, 0.5f, &changed);
  CHECK(near(door->getVec3("position"), {0.0f, 1.0f, 0.0f}));
  CHECK(door->getBool("visible"));  // a switch does not flip half way
  CHECK(near(sprite->getVec2("position").x, 200.0f) && near(sprite->getColor("modulate").a, 0.5f));
  CHECK(changed.size() >= 2 && !door->isSet("editor_description"));
  apply(d, tree, 1.0f);
  CHECK(!door->getBool("visible"));
  // a track that is switched off leaves its property alone
  d.tracks[0].enabled = false;
  apply(d, tree, 2.0f);
  CHECK(near(door->getVec3("position"), {0.0f, 2.0f, 0.0f}));
  CHECK(animatableProperties(*door).size() >= 4);
}

TEST_CASE(camera_cuts_and_fades) {
  registerModule();
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* a = tree.create("Camera3D", &tree.root(), "CamA");
  nodes::Node* b = tree.create("Camera3D", &tree.root(), "CamB");
  SequenceData d;
  d.cuts = {{1.0f, "Scene/CamA", 0.0f}, {2.0f, "Scene/CamB", 1.0f}, {4.0f, "", 0.0f}};
  CHECK(!cameraAt(d, tree, 0.5f).active);  // before the first cut the game keeps its own camera
  CameraState s = cameraAt(d, tree, 1.5f);
  CHECK(s.active && s.camera == a->id() && near(s.blend, 1.0f));
  s = cameraAt(d, tree, 2.5f);  // gliding from A to B, eased
  CHECK(s.camera == b->id() && s.previous == a->id() && near(s.blend, 0.5f));
  CHECK(cameraAt(d, tree, 2.1f).blend < 0.1f && near(cameraAt(d, tree, 3.5f).blend, 1.0f));
  s = cameraAt(d, tree, 4.5f);  // an empty cut hands the picture back to the game
  CHECK(s.active && s.camera == nodes::kNoNode && s.previous == b->id());

  setKey(d.fade, 0.0f, glm::vec4{1.0f, 0.0f, 0.0f, 0.0f}, Interp::Linear);
  setKey(d.fade, 2.0f, glm::vec4{0.0f}, Interp::Linear);
  CHECK(near(fadeAt(d, 0.0f), 1.0f) && near(fadeAt(d, 1.0f), 0.5f) && near(fadeAt(d, 5.0f), 0.0f));
  CHECK(near(fadeAt(SequenceData{}, 1.0f), 0.0f));
}

TEST_CASE(camera_poses) {
  registerModule();
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* cam = tree.create("Camera3D", &tree.root(), "Cam");
  // as made, a camera looks along -Z
  CHECK(near(poseOf(*cam).forward, {0.0f, 0.0f, -1.0f}));
  // turned a quarter to the left (rotation Y +90) it looks along -X; tilted down it looks down
  cam->set("rotation_degrees", glm::vec3{0.0f, 90.0f, 0.0f});
  CHECK(near(poseOf(*cam).forward, {-1.0f, 0.0f, 0.0f}));
  cam->set("rotation_degrees", glm::vec3{-90.0f, 0.0f, 0.0f});
  CHECK(near(poseOf(*cam).forward, {0.0f, -1.0f, 0.0f}));
  // looking along any direction and reading it back gives that direction
  for (glm::vec3 f : {glm::vec3{1.0f, -0.5f, 0.25f}, glm::vec3{-0.3f, 0.2f, -1.0f}, glm::vec3{0.0f, -1.0f, 0.0f}, glm::vec3{0.0f, 0.0f, 1.0f}}) {
    f = glm::normalize(f);
    cam->set("rotation_degrees", rotationLookingAlong(f));
    CHECK(near(poseOf(*cam).forward, f));
  }
  // under a moved and turned parent the pose is in the world
  nodes::Node* rig = tree.create("Node3D", &tree.root(), "Rig");
  rig->set("position", glm::vec3{10.0f, 0.0f, 0.0f});
  rig->set("rotation_degrees", glm::vec3{0.0f, 180.0f, 0.0f});
  nodes::Node* child = tree.create("Camera3D", rig, "Cam");
  child->set("position", glm::vec3{0.0f, 2.0f, 1.0f});
  CameraPose p = poseOf(*child);
  CHECK(near(p.position, {10.0f, 2.0f, -1.0f}) && near(p.forward, {0.0f, 0.0f, 1.0f}));
  CameraPose want;
  want.position = {1.0f, 2.0f, 3.0f};
  want.forward = glm::normalize(glm::vec3{1.0f, -1.0f, 0.0f});
  want.fovDegrees = 35.0f;
  setPose(*child, want);
  p = poseOf(*child);
  CHECK(near(p.position, want.position) && near(p.forward, want.forward) && near(p.fovDegrees, 35.0f));

  // gliding: half way between two cameras, turning along the arc
  CameraPose from, to;
  from.forward = {0.0f, 0.0f, -1.0f};
  to.position = {4.0f, 0.0f, 0.0f};
  to.forward = {-1.0f, 0.0f, 0.0f};
  to.fovDegrees = 90.0f;
  const CameraPose mid = mixPoses(from, to, 0.5f);
  CHECK(near(mid.position, {2.0f, 0.0f, 0.0f}) && near(mid.fovDegrees, 70.0f));
  CHECK(near(mid.forward, glm::normalize(glm::vec3{-1.0f, 0.0f, -1.0f})) && near(glm::length(mid.forward), 1.0f));

  // "current" picks a camera for the whole play
  CHECK(currentCamera3D(tree) == nodes::kNoNode);
  child->set("current", true);
  CHECK(currentCamera3D(tree) == child->id());

  // 2D: the camera's place goes to the middle of the screen
  CameraPose2D flat;
  flat.position = {100.0f, 50.0f};
  flat.zoom = {2.0f, 2.0f};
  const glm::vec3 middle = canvasTransform(flat, {1280.0f, 720.0f}) * glm::vec3{100.0f, 50.0f, 1.0f};
  CHECK(near(middle.x, 640.0f) && near(middle.y, 360.0f));
  const glm::vec3 right = canvasTransform(flat, {1280.0f, 720.0f}) * glm::vec3{110.0f, 50.0f, 1.0f};
  CHECK(near(right.x, 660.0f));
}

TEST_CASE(playing_in_the_game) {
  DoorScene s;
  nodes::Node* fx = s.tree.create("Node3D", &s.tree.root(), "Fx");
  SequenceData d = dataOf(*s.seq);
  d.triggers = {{0.0f, "Scene/Fx"}, {0.5f, "Scene/Fx"}, {0.5f, "Scene/Gone"}, {2.0f, "Scene/Fx"}};
  setKey(d.fade, 0.0f, glm::vec4{1.0f, 0.0f, 0.0f, 0.0f}, Interp::Linear);
  setKey(d.fade, 1.0f, glm::vec4{0.0f}, Interp::Linear);
  setData(*s.seq, d);

  Player player;
  player.start(s.tree);
  CHECK(!player.anyPlaying());  // autoplay is off
  CHECK(!player.play(s.tree, s.door->id()));  // not a sequence
  CHECK(player.play(s.tree, s.seq->id()) && player.playing(s.seq->id()) && player.blocksInput(s.tree));

  // the first step shows the start itself (a trigger at 0 fires, the fade is black)
  std::vector<PlayerEvent> ev = player.step(s.tree, 0.25f);
  CHECK(ev.size() == 2 && ev[0].kind == PlayerEvent::Kind::Started && ev[1].kind == PlayerEvent::Kind::Trigger && ev[1].target == fx->id());
  CHECK(near(player.time(s.seq->id()), 0.0f) && near(player.fade(), 1.0f));
  CHECK(eventText(ev[1]) == "Intro: trigger Scene/Fx");

  ev = player.step(s.tree, 0.25f);
  CHECK(ev.empty() && near(s.door->getVec3("position").y, 0.5f) && !player.changed().empty());
  ev = player.step(s.tree, 0.25f);  // passes 0.5: both triggers there, each once (one names a node that is gone)
  CHECK(ev.size() == 2 && ev[0].target == fx->id() && ev[1].target == nodes::kNoNode && ev[1].targetPath == "Scene/Gone");
  CHECK(near(player.fade(), 0.5f));
  ev = player.step(s.tree, 0.25f);
  CHECK(ev.empty());

  // to the end: the last trigger, "finished", and things stay where the sequence left them
  ev = player.step(s.tree, 5.0f);
  CHECK(ev.size() == 2 && ev[0].kind == PlayerEvent::Kind::Trigger && ev[1].kind == PlayerEvent::Kind::Finished);
  CHECK(!player.playing(s.seq->id()) && near(player.time(s.seq->id()), -1.0f) && near(s.door->getVec3("position").y, 2.0f));
  CHECK(!player.blocksInput(s.tree) && near(player.fade(), 0.0f));

  // "restore_state": back to before when it ends, and when it is stopped
  s.door->set("position", glm::vec3{3.0f, 0.0f, 3.0f});
  s.seq->set("restore_state", true);
  s.seq->set("speed", 2.0f);
  player.play(s.tree, s.seq->id());
  player.step(s.tree, 0.0f);
  player.step(s.tree, 0.25f);  // twice as fast: half a second in
  CHECK(near(s.door->getVec3("position").y, 1.0f));
  player.stop(s.tree, s.seq->id());
  CHECK(near(s.door->getVec3("position").y, 0.0f) && !player.anyPlaying());
  player.play(s.tree, s.seq->id());
  for (int i = 0; i < 10; ++i) player.step(s.tree, 0.25f);
  CHECK(near(s.door->getVec3("position").y, 0.0f) && !player.anyPlaying());

  // looping: goes round, and a trigger at 0 fires again each time
  s.seq->set("restore_state", false);
  s.seq->set("speed", 1.0f);
  s.seq->set("loop", true);
  player.play(s.tree, s.seq->id());
  int zeroTriggers = 0;
  for (int i = 0; i < 21; ++i)  // 5 seconds = 2.5 rounds of 2 seconds
    for (const PlayerEvent& e : player.step(s.tree, 0.25f)) zeroTriggers += e.kind == PlayerEvent::Kind::Trigger && e.target == fx->id() ? 1 : 0;
  CHECK(player.playing(s.seq->id()) && near(player.time(s.seq->id()), 1.0f));
  CHECK(zeroTriggers == 3 * 3 - 1);  // each round: 0, 0.5, 2.0 -> rounds 1 and 2 whole, round 3 up to 1.0 (0 and 0.5)
  player.clear();
  CHECK(!player.anyPlaying());
}

TEST_CASE(autoplay_cameras_and_overlap_starts) {
  DoorScene s;
  nodes::Node* cam = s.tree.create("Camera3D", &s.tree.root(), "Cam");
  nodes::Node* zone = s.tree.create("Node3D", &s.tree.root(), "Zone");
  SequenceData d = dataOf(*s.seq);
  d.cuts = {{0.0f, "Scene/Cam", 0.0f}};
  setData(*s.seq, d);
  s.seq->set("autoplay", true);
  nodes::Node* second = s.tree.create("Sequence", &s.tree.root(), "Ending");
  second->set("play_on_overlap", std::string{"Scene/Zone"});
  second->set("block_input", false);

  Player player;
  player.start(s.tree);
  CHECK(player.playing(s.seq->id()) && !player.playing(second->id()));
  player.step(s.tree, 0.1f);
  CHECK(player.camera(s.tree).active && player.camera(s.tree).camera == cam->id());
  // something enters the zone: the second sequence starts (once, not again while it plays)
  CHECK(player.overlapBegan(s.tree, s.door->id(), cam->id()) == 0);
  CHECK(player.overlapBegan(s.tree, zone->id(), s.door->id()) == 1 && player.playing(second->id()));
  CHECK(player.overlapBegan(s.tree, s.door->id(), zone->id()) == 0);
  // a sequence that goes away with its node stops quietly
  s.tree.remove(s.seq->id());
  player.step(s.tree, 0.1f);
  CHECK(!player.camera(s.tree).active && player.playing(second->id()) && !player.blocksInput(s.tree));
}

TEST_CASE(looking_at_a_moment_keeps_the_scene_as_placed) {
  DoorScene s;
  const std::string placed = s.tree.toJson();
  Preview preview;
  CHECK(!preview.active());
  preview.show(s.tree, s.seq->id(), 0.5f);
  CHECK(preview.active() && near(s.door->getVec3("position").y, 1.0f) && preview.changed().size() == 1);
  preview.show(s.tree, s.seq->id(), 1.0f);
  CHECK(near(s.door->getVec3("position").y, 2.0f));

  // around saving: as placed, then the moment again
  preview.suspend(s.tree);
  CHECK(preview.suspended() && s.tree.toJson() == placed);
  preview.resume(s.tree);
  CHECK(!preview.suspended() && near(s.door->getVec3("position").y, 2.0f));

  // a change of a tracked value is not a key yet. It stays while an undo step is taken (the saved
  // state is still "as placed") ...
  s.door->set("position", glm::vec3{3.0f, 7.0f, 3.0f});
  CHECK(preview.keyChanges(s.tree, false) == 1);
  preview.suspend(s.tree);
  CHECK(s.tree.toJson() == placed);
  preview.resume(s.tree);
  CHECK(near(s.door->getVec3("position").y, 7.0f) && preview.keyChanges(s.tree, false) == 1);
  // ... and is lost at the next look; with "auto key" it becomes a key
  preview.show(s.tree, s.seq->id(), 1.0f);
  CHECK(near(s.door->getVec3("position").y, 2.0f) && preview.keyChanges(s.tree) == 0);
  preview.show(s.tree, s.seq->id(), 1.5f);
  s.door->set("position", glm::vec3{3.0f, 7.0f, 3.0f});
  CHECK(preview.keyChanges(s.tree) == 1);
  const SequenceData d = dataOf(*s.seq);
  CHECK(d.tracks[0].keys.size() == 3 && near(d.tracks[0].keys[2].time, 1.5f) && near(d.tracks[0].keys[2].value.y, 7.0f));
  preview.show(s.tree, s.seq->id(), 1.5f);
  CHECK(near(s.door->getVec3("position").y, 7.0f));

  // a track that is taken away gives its property back
  SequenceData none;
  setData(*s.seq, none);
  preview.show(s.tree, s.seq->id(), 1.5f);
  CHECK(near(s.door->getVec3("position").y, 0.0f));
  setData(*s.seq, d);
  preview.show(s.tree, s.seq->id(), 1.0f);
  CHECK(near(s.door->getVec3("position").y, 2.0f));

  // undo replaces the tree by an older state: that state is "as placed", the moment comes back on resume
  CHECK(s.tree.fromJson(placed));
  preview.treeReplaced();
  CHECK(preview.active() && preview.suspended());
  preview.resume(s.tree);
  CHECK(near(s.tree.findByPath("Scene/Door")->getVec3("position").y, 2.0f));
  preview.stop(s.tree);
  CHECK(!preview.active() && s.tree.toJson() == placed);
}

TEST_CASE(renaming_a_node_keeps_its_tracks) {
  DoorScene s;
  SequenceData d = dataOf(*s.seq);
  d.cuts = {{0.0f, "Scene/Door/Cam", 0.0f}};
  d.triggers = {{0.5f, "Scene/Doorbell"}};
  setData(*s.seq, d);
  s.seq->set("play_on_overlap", std::string{"Scene/Door/Zone"});
  CHECK(retargetAll(s.tree, "Scene/Door", "Scene/Gate") == 1);
  d = dataOf(*s.seq);
  CHECK(d.tracks[0].target == "Scene/Gate" && d.cuts[0].camera == "Scene/Gate/Cam");
  CHECK(d.triggers[0].target == "Scene/Doorbell");  // only whole names match
  CHECK(s.seq->getString("play_on_overlap") == "Scene/Gate/Zone");
  CHECK(retargetAll(s.tree, "Scene/Nothing", "Scene/Else") == 0);
  // renaming the scene's root moves everything
  CHECK(retargetAll(s.tree, "Scene", "Level") == 1 && dataOf(*s.seq).tracks[0].target == "Level/Gate");
}
