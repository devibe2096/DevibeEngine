#define _CRT_SECURE_NO_WARNINGS  // fopen
// Input actions: keys and controller buttons -> named actions. No window or controller needed.
#include <cstdio>
#include <string>

#include "devibe/input/actions.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::input;
using platform::Key;

namespace {
InputFrame withKeys(std::initializer_list<Key> keys) {
  InputFrame f;
  for (Key k : keys) f.keys[static_cast<std::size_t>(k)] = true;
  return f;
}
InputFrame withPad(PadType type, std::initializer_list<PadButton> buttons, glm::vec2 leftStick = {0, 0}) {
  InputFrame f;
  PadState& p = f.pads[0];
  p.connected = true;
  p.type = type;
  for (PadButton b : buttons) p.buttons[static_cast<std::size_t>(b)] = true;
  p.axes[static_cast<std::size_t>(PadAxis::LeftX)] = leftStick.x;
  p.axes[static_cast<std::size_t>(PadAxis::LeftY)] = leftStick.y;
  return f;
}
}  // namespace

TEST_CASE(keys_and_buttons_trigger_the_same_action) {
  const ActionMap map = ActionMap::defaults();
  ActionState s;
  s.update(map, withKeys({Key::Space}));
  CHECK(s.pressed("jump") && s.down("jump"));
  s.update(map, withKeys({Key::Space}));
  CHECK(!s.pressed("jump") && s.down("jump"));  // held, not pressed again
  s.update(map, InputFrame{});
  CHECK(s.released("jump") && !s.down("jump"));
  s.update(map, withPad(PadType::Xbox, {PadButton::South}));
  CHECK(s.pressed("jump"));
  CHECK(s.lastDevice() == ActionState::Device::Pad && s.lastPadType() == PadType::Xbox);
  CHECK(!s.pressed("nothing_by_this_name"));
}

TEST_CASE(confirm_follows_each_platforms_habit) {
  const ActionMap map = ActionMap::defaults();
  ActionState s;
  s.update(map, withPad(PadType::Xbox, {PadButton::South}));          // A on Xbox
  CHECK(s.down("confirm") && !s.down("cancel"));
  s.update(map, withPad(PadType::PlayStation, {PadButton::South}));   // Cross
  CHECK(s.down("confirm"));
  s.update(map, withPad(PadType::SwitchPro, {PadButton::East}));      // A on Switch is on the right
  CHECK(s.down("confirm") && !s.down("cancel"));
  s.update(map, withPad(PadType::SwitchPro, {PadButton::South}));     // B on Switch
  CHECK(s.down("cancel") && !s.down("confirm"));
  CHECK(std::string(padButtonLabel(PadType::SwitchPro, PadButton::East)) == "A");
  CHECK(std::string(padButtonLabel(PadType::PlayStation, PadButton::South)) == "×");
  CHECK(bindingLabel(Binding::confirm(), PadType::SwitchPro) == "A ボタン");
  CHECK(bindingLabel(Binding::confirm(), PadType::Xbox) == "A ボタン");
  CHECK(bindingLabel(Binding::confirm(), PadType::PlayStation) == "× ボタン");
}

TEST_CASE(sticks_dead_zone_and_diagonals) {
  const ActionMap map = ActionMap::defaults();
  ActionState s;
  s.update(map, withPad(PadType::Xbox, {}, {0.1f, 0.0f}));  // a little drift: ignored
  CHECK(s.value("move_right") == 0.0f);
  s.update(map, withPad(PadType::Xbox, {}, {1.0f, -1.0f}));  // up-right corner
  const glm::vec2 v = s.vector("move_left", "move_right", "move_down", "move_up");
  CHECK_NEAR(glm::length(v), 1.0f, 1e-4f);  // diagonals are not faster
  CHECK(v.x > 0.6f && v.y > 0.6f);
  s.update(map, withKeys({Key::W, Key::D}));
  CHECK_NEAR(glm::length(s.vector("move_left", "move_right", "move_down", "move_up")), 1.0f, 1e-4f);
  s.update(map, withPad(PadType::Xbox, {}, {0.625f, 0.0f}));  // half way between dead zone and full
  CHECK_NEAR(s.value("move_right"), 0.5f, 1e-3f);
}

TEST_CASE(action_backends_can_set_actions_directly) {
  // Steam Input hands over actions, not buttons.
  const ActionMap map = ActionMap::defaults();
  ActionState s;
  InputFrame f;
  f.overrides["jump"] = 1.0f;
  s.update(map, f);
  CHECK(s.pressed("jump"));
}

TEST_CASE(bindings_as_text_and_files) {
  for (const char* t : {"Space", "W", "Num0", "F12", "pad:South", "pad:DPadLeft", "pad:Confirm", "pad:Cancel",
                        "axis:LeftX-", "axis:RightTrigger+", "mouse:Left"}) {
    Binding b;
    CHECK(bindingFromText(t, b));
    CHECK(bindingToText(b) == t);
  }
  Binding b;
  CHECK(!bindingFromText("pad:Jump", b));
  CHECK(!bindingFromText("axis:LeftX", b));
  CHECK(!bindingFromText("Spacebar", b));

  const ActionMap map = ActionMap::defaults();
  ActionMap back;
  std::string error;
  CHECK(actionMapFromJson(actionMapToJson(map), back, &error));
  CHECK(back.actions().size() == map.actions().size());
  for (std::size_t i = 0; i < map.actions().size(); ++i) {
    CHECK(back.actions()[i].name == map.actions()[i].name);
    CHECK(back.actions()[i].bindings == map.actions()[i].bindings);
  }
  CHECK(!actionMapFromJson("{\"actions\": [{\"name\": \"jump\", \"bindings\": [\"pad:Jump\"]}]}", back, &error));
  CHECK(error.find("jump") != std::string::npos);
  CHECK(!actionMapFromJson("nope", back, &error));
}

TEST_CASE(press_to_assign_finds_the_new_press) {
  InputFrame before = withKeys({Key::W});
  InputFrame now = withKeys({Key::W, Key::J});
  auto b = firstNewPress(now, before);
  CHECK(b && *b == Binding::key(Key::J));
  before = withPad(PadType::Xbox, {});
  now = withPad(PadType::Xbox, {PadButton::North});
  b = firstNewPress(now, before);
  CHECK(b && *b == Binding::pad(PadButton::North));
  now = withPad(PadType::Xbox, {}, {-0.9f, 0.0f});
  b = firstNewPress(now, before);
  CHECK(b && *b == Binding::axis(PadAxis::LeftX, -1.0f));
  CHECK(!firstNewPress(before, before));
}

TEST_CASE(every_key_has_a_name) {
  for (int i = 0; i < static_cast<int>(Key::Count); ++i) {
    Key k;
    CHECK(platform::keyFromName(platform::keyName(static_cast<Key>(i)), k) && static_cast<int>(k) == i);
  }
}

TEST_CASE(shipped_input_file_matches_the_defaults) {
  std::FILE* f = std::fopen(DEVIBE_SOURCE_DIR "/projects/starter/input.json", "rb");
  CHECK(f != nullptr);
  if (!f) return;
  std::string text;
  char buf[4096];
  for (std::size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
  std::fclose(f);
  ActionMap fromFile;
  std::string error;
  CHECK(actionMapFromJson(text, fromFile, &error));
  const ActionMap defaults = ActionMap::defaults();
  CHECK(fromFile.actions().size() == defaults.actions().size());
  for (std::size_t i = 0; i < defaults.actions().size() && i < fromFile.actions().size(); ++i) {
    CHECK(fromFile.actions()[i].bindings == defaults.actions()[i].bindings);
  }
}
