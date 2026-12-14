#pragma once
// Input by named actions ("jump", "confirm", "move_left" ...), like Godot's Input Map.
// Game code asks only about actions; which keys and controller buttons trigger them is data
// (game/input.json), so players and designers can change it without touching code.
//
//   ActionMap map = ActionMap::defaults();          // or loadActionMapFile("game/input.json")
//   InputFrame frame;  window keyboard + every connected controller, filled by the backends
//   ActionState state;  state.update(map, frame);
//   if (state.pressed("jump")) ...;   glm::vec2 m = state.vector("move_left", "move_right", "move_up", "move_down");
//
// Where the raw input comes from is a "backend" (InputBackend):
//   keyboard/mouse  : the window (GLFW today)
//   controllers     : SDL3 gamepad (Xbox, PlayStation, Switch Pro, and more)
//   later           : Steam Input (it hands over actions, not buttons -> ActionOverrides),
//                     Nintendo Switch (needs Nintendo's SDK; its controllers map to the same
//                     positional buttons below).

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/platform/input.h"

namespace devibe::input {

// Buttons by POSITION, not by printed letter: South is A on Xbox, B on Switch, Cross on PlayStation.
// (Same naming as SDL3 and Godot; a Switch backend maps to these too.)
enum class PadButton : std::uint8_t {
  South, East, West, North,
  Back, Guide, Start,
  LeftStick, RightStick, LeftShoulder, RightShoulder,
  DPadUp, DPadDown, DPadLeft, DPadRight,
  Misc1,  // Switch capture, PlayStation mic, Xbox share
  Count
};

enum class PadAxis : std::uint8_t { LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };

enum class PadType : std::uint8_t { Unknown, Xbox, PlayStation, SwitchPro, SwitchJoyCon, Steam, Other };

struct PadState {
  bool connected = false;
  PadType type = PadType::Unknown;
  std::string name;
  std::array<bool, static_cast<std::size_t>(PadButton::Count)> buttons{};
  std::array<float, static_cast<std::size_t>(PadAxis::Count)> axes{};  // sticks -1..1 (down = +Y), triggers 0..1
  bool button(PadButton b) const { return buttons[static_cast<std::size_t>(b)]; }
  float axis(PadAxis a) const { return axes[static_cast<std::size_t>(a)]; }
};

// Values an action backend (Steam Input) sets directly, by action name. They win over bindings.
using ActionOverrides = std::map<std::string, float, std::less<>>;

// Everything raw for one frame.
struct InputFrame {
  static constexpr int kMaxPads = 8;
  std::array<bool, static_cast<std::size_t>(platform::Key::Count)> keys{};
  std::array<bool, static_cast<std::size_t>(platform::MouseButton::Count)> mouse{};
  std::array<PadState, kMaxPads> pads{};
  ActionOverrides overrides;

  void keysFrom(const platform::Input& in);
  int connectedPads() const;
};

class InputBackend {
 public:
  virtual ~InputBackend() = default;
  virtual const char* name() const = 0;
  // Add this frame's state into frame (keys, pads or action overrides).
  virtual void poll(InputFrame& frame) = 0;
  // Optional: rumble (0..1) for ms milliseconds.
  virtual void rumble(int /*pad*/, float /*low*/, float /*high*/, int /*ms*/) {}
};

// ---- bindings ----

struct Binding {
  enum class Source : std::uint8_t { Key, Mouse, PadButton, PadAxis, Confirm, Cancel };
  Source source = Source::Key;
  std::uint8_t code = 0;    // Key / MouseButton / PadButton / PadAxis value
  float direction = 1.0f;   // PadAxis: +1 or -1 = which half of the stick
  // Confirm / Cancel: the platform's usual button (South/East on Xbox and PlayStation West,
  // East/South on Nintendo, where "A" is on the right).

  static Binding key(platform::Key k) { return {Source::Key, static_cast<std::uint8_t>(k), 1.0f}; }
  static Binding pad(PadButton b) { return {Source::PadButton, static_cast<std::uint8_t>(b), 1.0f}; }
  static Binding axis(PadAxis a, float dir) { return {Source::PadAxis, static_cast<std::uint8_t>(a), dir}; }
  static Binding mouse(platform::MouseButton b) { return {Source::Mouse, static_cast<std::uint8_t>(b), 1.0f}; }
  static Binding confirm() { return {Source::Confirm, 0, 1.0f}; }
  static Binding cancel() { return {Source::Cancel, 0, 1.0f}; }

  bool operator==(const Binding&) const = default;
};

struct ActionDef {
  std::string name;
  std::string labelJa;  // shown in settings screens
  std::vector<Binding> bindings;
  float deadzone = 0.25f;
};

class ActionMap {
 public:
  // The usual set: move_left/right/up/down, look_left/right/up/down, run, jump, confirm, cancel, menu.
  static ActionMap defaults();

  ActionDef& add(std::string name, std::string labelJa, std::vector<Binding> bindings = {});
  ActionDef* find(std::string_view name);
  const ActionDef* find(std::string_view name) const;
  const std::vector<ActionDef>& actions() const { return actions_; }
  std::vector<ActionDef>& actions() { return actions_; }

 private:
  std::vector<ActionDef> actions_;
};

// "Space", "pad:South", "axis:LeftX-", "mouse:Left", "pad:Confirm" <-> Binding
std::string bindingToText(const Binding& b);
bool bindingFromText(std::string_view text, Binding& out);
// For people: "Space キー", "A ボタン" (Xbox), "× ボタン" (PlayStation), "左スティック ←" ...
std::string bindingLabel(const Binding& b, PadType pad);
const char* padButtonLabel(PadType type, PadButton b);
const char* padTypeName(PadType type);

// {"format": "devibe-input", "version": 1, "actions": [{"name", "label", "deadzone", "bindings": ["Space", "pad:South"]}]}
std::string actionMapToJson(const ActionMap& map);
bool actionMapFromJson(const std::string& text, ActionMap& out, std::string* error);

// ---- per-frame state ----

class ActionState {
 public:
  void update(const ActionMap& map, const InputFrame& frame);

  bool down(std::string_view action) const;
  bool pressed(std::string_view action) const;   // went down this frame
  bool released(std::string_view action) const;  // went up this frame
  float value(std::string_view action) const;    // 0..1 (sticks and triggers give in-between values)
  // Two opposite pairs as one direction, length at most 1 (diagonals are not faster).
  glm::vec2 vector(std::string_view negX, std::string_view posX, std::string_view negY, std::string_view posY) const;

  // Which device was used last (to show the right button pictures).
  enum class Device : std::uint8_t { Keyboard, Pad };
  Device lastDevice() const { return lastDevice_; }
  PadType lastPadType() const { return lastPadType_; }

 private:
  struct Value {
    float value = 0.0f;
    bool down = false, wasDown = false;
  };
  std::map<std::string, Value, std::less<>> values_;
  Device lastDevice_ = Device::Keyboard;
  PadType lastPadType_ = PadType::Unknown;
};

// The first key / button pressed this frame that was not held last frame (for "press a key to assign").
std::optional<Binding> firstNewPress(const InputFrame& now, const InputFrame& before);

}  // namespace devibe::input
