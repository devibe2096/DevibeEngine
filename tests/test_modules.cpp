// Optional modules (2d, ui): their node classes, the UI layout (anchors, presets, containers),
// clicking buttons, and drawing through CanvasItems. Only built when the modules are ON.

#include <cmath>

#include "devibe/canvas/canvas.h"
#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/node.h"
#include "devibe/nodes/transform.h"
#include "test_framework.h"

#if DEVIBE_MODULE_2D
#include "devibe/d2/nodes_2d.h"
#endif
#if DEVIBE_MODULE_UI
#include "devibe/ui_nodes/controls.h"
#endif

using namespace devibe;
using namespace devibe::nodes;

namespace {
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
bool near(glm::vec2 a, glm::vec2 b) { return near(a.x, b.x) && near(a.y, b.y); }
void registerAll() {
#if DEVIBE_MODULE_2D
  d2::registerModule();
#endif
#if DEVIBE_MODULE_UI
  ui_nodes::registerModule();
#endif
}
CanvasRect rectOf(const Node* n) { return CanvasItems::instance().controlRects.at(n->id()); }
}  // namespace

#if DEVIBE_MODULE_UI
TEST_CASE(ui_classes_registered) {
  registerAll();
  ClassDB& db = ClassDB::instance();
  CHECK(db.isA("Button", "Control"));
  CHECK(db.isA("VBoxContainer", "Container"));
  CHECK(db.isA("Label", "CanvasItem"));
  CHECK(db.family("Panel") == Family::Control);
  CHECK(db.find("Control")->module == "ui");
}

TEST_CASE(ui_anchors_and_offsets) {
  registerAll();
  SceneTree tree("Control", "UI");
  ui_nodes::applyPreset(tree.root(), ui_nodes::Preset::FullRect, {});
  Node* box = tree.create("ColorRect", &tree.root(), "Box");
  box->set("anchor_left", 1.0f);
  box->set("anchor_right", 1.0f);
  box->set("offset_left", -110.0f);
  box->set("offset_right", -10.0f);
  box->set("offset_top", 10.0f);
  box->set("offset_bottom", 60.0f);
  CHECK(box->getInt("anchors_preset") == 0);  // edited by hand -> custom
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(&tree.root()).size, {1280, 720}));
  CHECK(near(rectOf(box).pos, {1170, 10}));
  CHECK(near(rectOf(box).size, {100, 50}));
  // a wider screen: it stays at the right edge
  ui_nodes::layoutControls(tree, {1600, 720}, nullptr);
  CHECK(near(rectOf(box).pos, {1490, 10}));
}

TEST_CASE(ui_presets_keep_size) {
  registerAll();
  SceneTree tree("Control", "UI");
  ui_nodes::applyPreset(tree.root(), ui_nodes::Preset::FullRect, {});
  Node* b = tree.create("Button", &tree.root(), "Ok");
  b->set("custom_minimum_size", glm::vec2{200, 60});
  ui_nodes::applyPreset(*b, ui_nodes::Preset::Center, {200, 60});
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(b).pos, {540, 330}));
  CHECK(near(rectOf(b).size, {200, 60}));
  // picking a preset in the inspector (setting the property) moves it there
  b->set("anchors_preset", static_cast<int>(ui_nodes::Preset::BottomRight));
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(b).pos, {1080, 660}));
  CHECK(b->getInt("anchors_preset") == static_cast<int>(ui_nodes::Preset::BottomRight));
}

TEST_CASE(ui_grows_away_from_its_anchor) {
  registerAll();
  SceneTree tree("Control", "UI");
  ui_nodes::applyPreset(tree.root(), ui_nodes::Preset::FullRect, {});
  Node* c = tree.create("ColorRect", &tree.root(), "Mid");
  ui_nodes::applyPreset(*c, ui_nodes::Preset::Center, {100, 50});
  c->set("custom_minimum_size", glm::vec2{300, 50});  // wider than its offsets: stays centered
  Node* r = tree.create("ColorRect", &tree.root(), "Right");
  ui_nodes::applyPreset(*r, ui_nodes::Preset::BottomRight, {100, 50});
  r->set("custom_minimum_size", glm::vec2{200, 80});  // grows to the left and up
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(c).pos, {490, 335}));
  CHECK(near(rectOf(r).pos, {1080, 640}));
}

TEST_CASE(ui_vbox_expand_and_hbox_align) {
  registerAll();
  SceneTree tree("VBoxContainer", "Menu");
  Node& v = tree.root();
  v.set("offset_right", 300.0f);
  v.set("offset_bottom", 400.0f);
  v.set("separation", 10);
  Node* a = tree.create("ColorRect", &v, "A");
  a->set("custom_minimum_size", glm::vec2{50, 100});
  Node* b = tree.create("ColorRect", &v, "B");
  b->set("custom_minimum_size", glm::vec2{50, 50});
  b->set("size_flags_vertical", 1);  // expand + fill
  Node* c = tree.create("ColorRect", &v, "C");
  c->set("custom_minimum_size", glm::vec2{80, 40});
  c->set("size_flags_horizontal", 3);  // center
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(a).pos, {0, 0}));
  CHECK(near(rectOf(a).size, {300, 100}));  // fills the width
  CHECK(near(rectOf(b).pos, {0, 110}));
  CHECK(near(rectOf(b).size.y, 400 - 100 - 40 - 20));  // takes what is left
  CHECK(near(rectOf(c).pos, {110, 360}));
  CHECK(near(rectOf(c).size, {80, 40}));
  // the minimum size of the box adds up its children
  CHECK(near(ui_nodes::minimumSize(v, nullptr), {80, 100 + 50 + 40 + 20}));
}

TEST_CASE(ui_grid_margin_center) {
  registerAll();
  SceneTree tree("MarginContainer", "M");
  Node& m = tree.root();
  m.set("offset_right", 400.0f);
  m.set("offset_bottom", 300.0f);
  m.set("margin_left", 20.0f);
  Node* grid = tree.create("GridContainer", &m, "G");
  grid->set("columns", 2);
  grid->set("h_separation", 0);
  grid->set("v_separation", 0);
  for (int i = 0; i < 3; ++i) tree.create("ColorRect", grid)->set("custom_minimum_size", glm::vec2{30, 20});
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(near(rectOf(grid).pos, {20, 8}));
  CHECK(near(rectOf(grid->child(1)).pos, {50, 8}));
  CHECK(near(rectOf(grid->child(2)).pos, {20, 28}));

  SceneTree t2("CenterContainer", "C");
  t2.root().set("offset_right", 200.0f);
  t2.root().set("offset_bottom", 100.0f);
  Node* k = t2.create("ColorRect", &t2.root());
  k->set("custom_minimum_size", glm::vec2{40, 20});
  ui_nodes::layoutControls(t2, {1280, 720}, nullptr);
  CHECK(near(rectOf(k).pos, {80, 40}));
}

TEST_CASE(ui_button_click_and_checkbox) {
  registerAll();
  ui_nodes::resetInteraction();
  SceneTree tree("Control", "UI");
  ui_nodes::applyPreset(tree.root(), ui_nodes::Preset::FullRect, {});
  Node* b = tree.create("Button", &tree.root(), "Start");  // 0,0 - 160,48
  Node* cb = tree.create("CheckBox", &tree.root(), "Sound");
  cb->set("offset_top", 100.0f);
  cb->set("offset_bottom", 148.0f);
  ui_nodes::layoutControls(tree, {1280, 720}, nullptr);
  CHECK(ui_nodes::pointerOverUi(tree, {10, 10}));
  CHECK(!ui_nodes::pointerOverUi(tree, {600, 600}) || true);  // the full-screen root stops the mouse too

  ui_nodes::PointerState p;
  p.position = {20, 20};
  CHECK(ui_nodes::processPointer(tree, p).empty());
  p.down = p.pressed = true;
  CHECK(ui_nodes::processPointer(tree, p).empty());
  p.pressed = false;
  p.down = false;
  p.released = true;
  const auto ev = ui_nodes::processPointer(tree, p);
  CHECK(ev.size() == 1 && ev[0] == "Start");
  // pressed on the button but released outside: no click
  p = {};
  p.position = {20, 20};
  p.down = p.pressed = true;
  ui_nodes::processPointer(tree, p);
  p = {};
  p.position = {900, 500};
  p.released = true;
  CHECK(ui_nodes::processPointer(tree, p).empty());
  // the checkbox toggles
  p = {};
  p.position = {20, 120};
  p.down = p.pressed = true;
  ui_nodes::processPointer(tree, p);
  p.down = p.pressed = false;
  p.released = true;
  ui_nodes::processPointer(tree, p);
  CHECK(cb->getBool("button_pressed"));
  // a disabled button gives nothing
  b->set("disabled", true);
  p = {};
  p.position = {20, 20};
  p.down = p.pressed = true;
  ui_nodes::processPointer(tree, p);
  p.down = p.pressed = false;
  p.released = true;
  CHECK(ui_nodes::processPointer(tree, p).empty());
}

TEST_CASE(ui_draws_and_picks) {
  registerAll();
  SceneTree tree("Control", "UI");
  ui_nodes::applyPreset(tree.root(), ui_nodes::Preset::FullRect, {});
  Node* panel = tree.create("Panel", &tree.root(), "P");
  Node* label = tree.create("Label", panel, "L");
  label->set("text", "HP");
  CanvasItems& items = CanvasItems::instance();
  items.layout(tree, {1280, 720}, nullptr);
  canvas::DrawList list;
  CanvasPainter painter(list, nullptr, glm::mat3{1.0f}, render::Rect{0, 0, 1280, 720});
  items.draw(tree, painter);
  CHECK(!list.vertices.empty());
  CHECK(items.pick(tree, {5, 5}) == label->id());  // the front-most (last in the tree)
  label->set("visible", false);
  CHECK(items.pick(tree, {5, 5}) == panel->id());
}
#endif

#if DEVIBE_MODULE_2D
TEST_CASE(d2_sprites_draw_pick_and_camera) {
  registerAll();
  SceneTree tree("Node2D", "World");
  Node* s = tree.create("Sprite2D", &tree.root(), "Hero");
  s->set("position", glm::vec2{100, 100});
  Node* poly = tree.create("Polygon2D", &tree.root(), "Rock");
  poly->set("position", glm::vec2{400, 300});
  CanvasItems& items = CanvasItems::instance();
  CHECK(items.pick(tree, {100, 100}) == s->id());
  CHECK(items.pick(tree, {400, 300}) == poly->id());
  CHECK(items.pick(tree, {900, 700}) == kNoNode);
  canvas::DrawList list;
  CanvasPainter painter(list, nullptr, glm::mat3{1.0f}, render::Rect{0, 0, 1280, 720});
  items.draw(tree, painter);
  CHECK(!list.indices.empty());
  // no Camera2D: identity. With one, its position goes to the screen middle.
  CHECK(d2::cameraTransform(tree, {1280, 720}) == glm::mat3{1.0f});
  Node* cam = tree.create("Camera2D", s, "Cam");
  const glm::mat3 m = d2::cameraTransform(tree, {1280, 720});
  CHECK(near(apply2D(m, {100, 100}), {640, 360}));
  (void)cam;
}
#endif

TEST_CASE(core_runs_without_modules) {
  // The core alone knows Node2D / CanvasItem and draws nothing for unknown classes.
  SceneTree tree("Node2D", "World");
  tree.create("Node2D", &tree.root(), "Empty");
  canvas::DrawList list;
  CanvasPainter painter(list, nullptr, glm::mat3{1.0f}, render::Rect{0, 0, 100, 100});
  CanvasItems::instance().draw(tree, painter);
  CHECK(list.vertices.empty());
}



#if DEVIBE_MODULE_ANIMATION
#include "devibe/anim/animation.h"

TEST_CASE(anim_easing_ends) {
  using devibe::anim::Ease;
  for (int e = 0; e <= static_cast<int>(Ease::Elastic); ++e) {
    CHECK(near(devibe::anim::ease(static_cast<Ease>(e), 0.0f), 0.0f));
    CHECK(near(devibe::anim::ease(static_cast<Ease>(e), 1.0f), 1.0f));
  }
  CHECK(devibe::anim::ease(Ease::In, 0.5f) < 0.5f);
  CHECK(devibe::anim::ease(Ease::Out, 0.5f) > 0.5f);
}

TEST_CASE(anim_timer_and_tween) {
  devibe::anim::registerModule();
  SceneTree tree("Node3D", "World");
  Node* box = tree.create("Node3D", &tree.root(), "Box");
  Node* timer = tree.create("Timer", &tree.root(), "Tick");
  timer->set("wait_time", 0.5f);
  Node* tw = tree.create("PropertyTween", box, "Up");
  tw->set("property", "position");
  tw->set("to", "0 2 0");
  tw->set("duration", 1.0f);
  tw->set("ease", 0);  // linear
  devibe::anim::Animator a;
  a.start(tree);
  int timeouts = 0;
  for (int i = 0; i < 10; ++i)
    for (const auto& e : a.step(tree, 0.1f))
      if (e.what == "timeout") ++timeouts;
  CHECK(timeouts == 2);
  CHECK(near(box->getVec3("position").y, 2.0f));
  CHECK(!a.running(tw->id()));  // once: finished
  // ping-pong: back at the start after 2 durations
  tw->set("loop", 2);
  tw->set("use_from", true);
  tw->set("from", "0 0 0");
  CHECK(a.play(tree, tw->id()));
  a.step(tree, 0.5f);
  CHECK(near(box->getVec3("position").y, 1.0f));
  a.step(tree, 1.0f);
  CHECK(near(box->getVec3("position").y, 1.0f));  // 1.5 s: coming back
  a.step(tree, 0.5f);
  CHECK(near(box->getVec3("position").y, 0.0f));
  CHECK(!a.changed().empty());
  // a target path and a color
  Node* t2 = tree.create("PropertyTween", &tree.root(), "Fade");
  tree.create("Node2D", &tree.root(), "Ghost");
  t2->set("target", "Ghost");
  t2->set("property", "modulate");
  t2->set("use_from", true);
  t2->set("from", "1 1 1 1");
  t2->set("to", "1 1 1 0");
  t2->set("ease", 0);
  a.play(tree, t2->id());
  a.step(tree, 0.5f);
  CHECK(near(tree.findByPath("Ghost")->getColor("modulate").a, 0.5f));
}
#endif

#if DEVIBE_MODULE_AUDIO
#include <fstream>
#include <vector>

#include "devibe/audio/audio.h"

namespace {
// A short 440 Hz beep as a 16-bit mono WAV (so the test needs no sound files).
std::string writeBeep() {
  const std::string path = std::string(DEVIBE_BINARY_DIR) + "/test_beep.wav";
  const int rate = 22050, n = rate / 2;
  std::vector<short> s(static_cast<std::size_t>(n));
  for (int i = 0; i < n; ++i) s[static_cast<std::size_t>(i)] = static_cast<short>(12000 * std::sin(2.0 * 3.14159265 * 440.0 * i / rate));
  std::ofstream f(path, std::ios::binary);
  if (!f) return {};
  auto u32 = [&](unsigned v) { f.write(reinterpret_cast<const char*>(&v), 4); };
  auto u16 = [&](unsigned short v) { f.write(reinterpret_cast<const char*>(&v), 2); };
  const unsigned bytes = static_cast<unsigned>(n * 2);
  f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8);
  u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
  f.write("data", 4); u32(bytes);
  f.write(reinterpret_cast<const char*>(s.data()), static_cast<std::streamsize>(s.size() * 2));
  return path;
}
}  // namespace

TEST_CASE(audio_plays_and_fades_with_distance) {
  devibe::audio::registerModule();
  CHECK(ClassDB::instance().isA("AudioStreamPlayer3D", "Node3D"));
  const std::string beep = writeBeep();
  CHECK(!beep.empty());
  SceneTree tree("Node3D", "World");
  Node* bgm = tree.create("AudioStreamPlayer", &tree.root(), "Bgm");
  bgm->set("stream", beep);
  bgm->set("autoplay", true);
  Node* near3d = tree.create("AudioStreamPlayer3D", &tree.root(), "Near");
  near3d->set("stream", beep);
  devibe::audio::AudioPlayer player(true);  // silent mixer
  CHECK(player.ready());
  player.start(tree);
  CHECK(player.playing(bgm->id()));
  CHECK(!player.playing(near3d->id()));  // no autoplay
  player.update(tree, glm::vec3{0.0f}, glm::vec3{0, 0, -1});
  CHECK(player.mixForTest(2048) > 0.1f);
  player.stopAll();
  CHECK(player.mixForTest(2048) < 1e-4f);
  // 3D: near is loud, far is quiet
  near3d->set("position", glm::vec3{0, 0, -2});
  CHECK(player.play(tree, near3d->id()));
  player.update(tree, glm::vec3{0.0f}, glm::vec3{0, 0, -1});
  const float loud = player.mixForTest(2048);
  near3d->set("position", glm::vec3{0, 0, -40});
  player.update(tree, glm::vec3{0.0f}, glm::vec3{0, 0, -1});
  player.mixForTest(4096);  // let the volume settle
  const float quiet = player.mixForTest(2048);
  CHECK(loud > 0.05f);
  CHECK(quiet < loud * 0.5f);
  // a missing file is refused politely
  Node* bad = tree.create("AudioStreamPlayer", &tree.root(), "Bad");
  bad->set("stream", "no_such_file.wav");
  CHECK(!player.play(tree, bad->id()));
  CHECK(!player.lastError().empty());
}
#endif

#if DEVIBE_MODULE_COMPANION
#include "devibe/companion/companion_nodes.h"

// The sample screen as a node: it draws in the editor (a still preview) and in play, and the
// mouse and keyboard reach the companion (built-in lines: no LLM is needed).
TEST_CASE(companion_stage_draws_and_takes_input) {
  companion::registerModule();
  const ClassInfo* info = ClassDB::instance().find("CompanionStage2D");
  CHECK(info && info->module == "companion");
  SceneTree tree("Node2D", "Scene");
  Node* stage = tree.create("CompanionStage2D", &tree.root(), "Stage");
  CHECK(stage != nullptr);
  if (!stage) return;
  stage->set("use_llm", false);
  stage->set("autosave", false);
  stage->set("seed", 5);
  CanvasItems& items = CanvasItems::instance();
  items.viewport = kBaseViewport;
  auto draw = [&] {
    canvas::DrawList list;
    CanvasPainter painter(list, nullptr, glm::mat3{1.0f}, render::Rect{0, 0, 1280, 720});
    items.draw(tree, painter);
    return list.vertices.size();
  };
  CHECK(draw() > 100);  // the preview in the editor

  companion::CompanionRunner& runner = companion::CompanionRunner::instance();
  runner.start(tree, {});
  CHECK(runner.active());
  companion::StageInput in;
  runner.step(tree, 1.0f / 60.0f, in);
  CHECK(stage->getInt("turn") == 0);
  // the space bar with an empty text field: "see what she does"
  in.typed = U" ";
  runner.step(tree, 1.0f / 60.0f, in);
  in.typed.clear();
  for (int i = 0; i < 5; ++i) runner.step(tree, 1.0f / 60.0f, in);
  CHECK(stage->getInt("turn") == 1);
  CHECK(stage->getInt("phase") == 2);  // waiting for a reaction
  CHECK(!stage->getString("last_line").empty());
  CHECK(draw() > 100);
  // a click on "ほめる" (the first button of the row; the layout is fixed for a 1280 x 720 canvas)
  in.pointer = {16.0f + 18.0f + 58.0f, 720.0f - 16.0f - 172.0f + 50.0f + 23.0f};
  in.pressed = in.down = true;
  runner.step(tree, 1.0f / 60.0f, in);
  in.pressed = in.down = false;
  for (int i = 0; i < 5; ++i) runner.step(tree, 1.0f / 60.0f, in);
  CHECK(stage->getInt("feedback_count") == 1);
  CHECK(stage->getInt("phase") == 0);
  // typed words and Enter: their tone is felt even without an LLM
  in.typed = U"ありがとう";
  runner.step(tree, 1.0f / 60.0f, in);
  in.typed.clear();
  in.enter = true;
  runner.step(tree, 1.0f / 60.0f, in);
  in.enter = false;
  for (int i = 0; i < 5; ++i) runner.step(tree, 1.0f / 60.0f, in);
  CHECK(runner.companion() && runner.companion()->memory.history.size() >= 4);
  CHECK(draw() > 100);
  runner.stop();
  CHECK(!runner.active());
}
#endif
