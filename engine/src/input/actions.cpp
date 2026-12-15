#include "devibe/input/actions.h"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

namespace devibe::input {
namespace {

using nlohmann::json;
using platform::Key;
using platform::MouseButton;

constexpr const char* kPadButtonNames[] = {"South",      "East",       "West",         "North",
                                           "Back",       "Guide",      "Start",        "LeftStick",
                                           "RightStick", "LeftShoulder", "RightShoulder", "DPadUp",
                                           "DPadDown",   "DPadLeft",   "DPadRight",    "Misc1"};
constexpr const char* kPadAxisNames[] = {"LeftX", "LeftY", "RightX", "RightY", "LeftTrigger", "RightTrigger"};
constexpr const char* kMouseNames[] = {"Left", "Right", "Middle"};

template <std::size_t N>
int indexOf(const char* const (&names)[N], std::string_view s) {
  for (std::size_t i = 0; i < N; ++i) {
    if (s == names[i]) return static_cast<int>(i);
  }
  return -1;
}

bool isNintendo(PadType t) { return t == PadType::SwitchPro || t == PadType::SwitchJoyCon; }

// The positional button a Confirm / Cancel binding means on this controller.
PadButton resolve(Binding::Source s, PadType t) {
  const bool confirm = s == Binding::Source::Confirm;
  if (isNintendo(t)) return confirm ? PadButton::East : PadButton::South;  // A is on the right
  return confirm ? PadButton::South : PadButton::East;
}

float bindingValue(const Binding& b, const InputFrame& f, PadType* usedPad) {
  switch (b.source) {
    case Binding::Source::Key:
      return b.code < f.keys.size() && f.keys[b.code] ? 1.0f : 0.0f;
    case Binding::Source::Mouse:
      return b.code < f.mouse.size() && f.mouse[b.code] ? 1.0f : 0.0f;
    case Binding::Source::PadButton:
    case Binding::Source::Confirm:
    case Binding::Source::Cancel:
      for (const PadState& p : f.pads) {
        if (!p.connected) continue;
        const PadButton btn =
            b.source == Binding::Source::PadButton ? static_cast<PadButton>(b.code) : resolve(b.source, p.type);
        if (static_cast<std::size_t>(btn) < p.buttons.size() && p.button(btn)) {
          if (usedPad) *usedPad = p.type;
          return 1.0f;
        }
      }
      return 0.0f;
    case Binding::Source::PadAxis: {
      float best = 0.0f;
      for (const PadState& p : f.pads) {
        if (!p.connected || b.code >= p.axes.size()) continue;
        const float v = std::max(0.0f, p.axes[b.code] * b.direction);
        if (v > best) {
          best = v;
          if (usedPad && v > 0.5f) *usedPad = p.type;
        }
      }
      return std::min(best, 1.0f);
    }
  }
  return 0.0f;
}

}  // namespace

// ---- frame ----

void InputFrame::keysFrom(const platform::Input& in) {
  for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = in.down(static_cast<Key>(i));
  for (std::size_t i = 0; i < mouse.size(); ++i) mouse[i] = in.mouseDown(static_cast<MouseButton>(i));
}

int InputFrame::connectedPads() const {
  int n = 0;
  for (const PadState& p : pads) n += p.connected ? 1 : 0;
  return n;
}

// ---- map ----

ActionDef& ActionMap::add(std::string name, std::string labelJa, std::vector<Binding> bindings) {
  if (ActionDef* existing = find(name)) {
    existing->labelJa = std::move(labelJa);
    existing->bindings = std::move(bindings);
    return *existing;
  }
  actions_.push_back({std::move(name), std::move(labelJa), std::move(bindings)});
  return actions_.back();
}

ActionDef* ActionMap::find(std::string_view name) {
  for (ActionDef& a : actions_) {
    if (a.name == name) return &a;
  }
  return nullptr;
}

const ActionDef* ActionMap::find(std::string_view name) const {
  return const_cast<ActionMap*>(this)->find(name);
}

ActionMap ActionMap::defaults() {
  using B = Binding;
  ActionMap m;
  m.add("move_left", "左へ歩く", {B::key(Key::A), B::key(Key::Left), B::pad(PadButton::DPadLeft), B::axis(PadAxis::LeftX, -1)});
  m.add("move_right", "右へ歩く", {B::key(Key::D), B::key(Key::Right), B::pad(PadButton::DPadRight), B::axis(PadAxis::LeftX, +1)});
  m.add("move_up", "奥へ歩く", {B::key(Key::W), B::key(Key::Up), B::pad(PadButton::DPadUp), B::axis(PadAxis::LeftY, -1)});
  m.add("move_down", "手前へ歩く", {B::key(Key::S), B::key(Key::Down), B::pad(PadButton::DPadDown), B::axis(PadAxis::LeftY, +1)});
  m.add("look_left", "カメラを左へ回す", {B::key(Key::Q), B::axis(PadAxis::RightX, -1)});
  m.add("look_right", "カメラを右へ回す", {B::key(Key::E), B::axis(PadAxis::RightX, +1)});
  m.add("look_up", "カメラを上げる", {B::axis(PadAxis::RightY, -1)});
  m.add("look_down", "カメラを下げる", {B::axis(PadAxis::RightY, +1)});
  m.add("run", "走る", {B::key(Key::LeftShift), B::pad(PadButton::West), B::axis(PadAxis::RightTrigger, +1)});
  m.add("jump", "ジャンプ", {B::key(Key::Space), B::pad(PadButton::South)});
  m.add("grab", "ブロックを持つ・置く", {B::key(Key::F), B::pad(PadButton::North)});
  m.add("confirm", "決定", {B::key(Key::Enter), B::key(Key::Space), B::confirm()});
  m.add("cancel", "キャンセル", {B::key(Key::Escape), B::key(Key::Backspace), B::cancel()});
  m.add("menu", "メニュー", {B::key(Key::Escape), B::pad(PadButton::Start)});
  return m;
}

// ---- text ----

std::string bindingToText(const Binding& b) {
  switch (b.source) {
    case Binding::Source::Key: return platform::keyName(static_cast<Key>(b.code));
    case Binding::Source::Mouse: return std::string("mouse:") + (b.code < 3 ? kMouseNames[b.code] : "?");
    case Binding::Source::PadButton: return std::string("pad:") + (b.code < 16 ? kPadButtonNames[b.code] : "?");
    case Binding::Source::PadAxis:
      return std::string("axis:") + (b.code < 6 ? kPadAxisNames[b.code] : "?") + (b.direction < 0 ? "-" : "+");
    case Binding::Source::Confirm: return "pad:Confirm";
    case Binding::Source::Cancel: return "pad:Cancel";
  }
  return "?";
}

bool bindingFromText(std::string_view t, Binding& out) {
  auto starts = [&](std::string_view p) { return t.substr(0, p.size()) == p; };
  if (starts("pad:")) {
    const std::string_view n = t.substr(4);
    if (n == "Confirm") return out = Binding::confirm(), true;
    if (n == "Cancel") return out = Binding::cancel(), true;
    const int i = indexOf(kPadButtonNames, n);
    if (i < 0) return false;
    out = Binding::pad(static_cast<PadButton>(i));
    return true;
  }
  if (starts("axis:")) {
    std::string_view n = t.substr(5);
    if (n.empty()) return false;
    const char sign = n.back();
    if (sign != '+' && sign != '-') return false;
    n.remove_suffix(1);
    const int i = indexOf(kPadAxisNames, n);
    if (i < 0) return false;
    out = Binding::axis(static_cast<PadAxis>(i), sign == '-' ? -1.0f : 1.0f);
    return true;
  }
  if (starts("mouse:")) {
    const int i = indexOf(kMouseNames, t.substr(6));
    if (i < 0) return false;
    out = Binding::mouse(static_cast<MouseButton>(i));
    return true;
  }
  Key k;
  if (!platform::keyFromName(t, k)) return false;
  out = Binding::key(k);
  return true;
}

const char* padTypeName(PadType t) {
  switch (t) {
    case PadType::Xbox: return "Xbox";
    case PadType::PlayStation: return "PlayStation";
    case PadType::SwitchPro: return "Switch Pro";
    case PadType::SwitchJoyCon: return "Joy-Con";
    case PadType::Steam: return "Steam";
    case PadType::Other: return "コントローラー";
    case PadType::Unknown: break;
  }
  return "コントローラー";
}

const char* padButtonLabel(PadType t, PadButton b) {
  const bool ps = t == PadType::PlayStation, nin = isNintendo(t);
  switch (b) {
    case PadButton::South: return ps ? "×" : nin ? "B" : "A";
    case PadButton::East: return ps ? "○" : nin ? "A" : "B";
    case PadButton::West: return ps ? "□" : nin ? "Y" : "X";
    case PadButton::North: return ps ? "△" : nin ? "X" : "Y";
    case PadButton::Back: return ps ? "Create" : nin ? "−" : "View";
    case PadButton::Guide: return ps ? "PS" : nin ? "HOME" : "Xbox";
    case PadButton::Start: return ps ? "Options" : nin ? "＋" : "Menu";
    case PadButton::LeftStick: return ps ? "L3" : "左スティック押し込み";
    case PadButton::RightStick: return ps ? "R3" : "右スティック押し込み";
    case PadButton::LeftShoulder: return ps ? "L1" : nin ? "L" : "LB";
    case PadButton::RightShoulder: return ps ? "R1" : nin ? "R" : "RB";
    case PadButton::DPadUp: return "十字↑";
    case PadButton::DPadDown: return "十字↓";
    case PadButton::DPadLeft: return "十字←";
    case PadButton::DPadRight: return "十字→";
    case PadButton::Misc1: return nin ? "キャプチャー" : ps ? "マイク" : "共有";
    case PadButton::Count: break;
  }
  return "?";
}

std::string bindingLabel(const Binding& b, PadType pad) {
  const bool ps = pad == PadType::PlayStation, nin = isNintendo(pad);
  switch (b.source) {
    case Binding::Source::Key: return std::string(platform::keyName(static_cast<Key>(b.code))) + " キー";
    case Binding::Source::Mouse:
      return b.code == 0 ? "マウス左" : b.code == 1 ? "マウス右" : "マウス中";
    case Binding::Source::PadButton:
      return std::string(padButtonLabel(pad, static_cast<PadButton>(b.code))) + " ボタン";
    case Binding::Source::Confirm:
    case Binding::Source::Cancel:
      return std::string(padButtonLabel(pad, resolve(b.source, pad))) + " ボタン";
    case Binding::Source::PadAxis: {
      const auto a = static_cast<PadAxis>(b.code);
      const bool neg = b.direction < 0;
      switch (a) {
        case PadAxis::LeftX: return neg ? "左スティック ←" : "左スティック →";
        case PadAxis::LeftY: return neg ? "左スティック ↑" : "左スティック ↓";
        case PadAxis::RightX: return neg ? "右スティック ←" : "右スティック →";
        case PadAxis::RightY: return neg ? "右スティック ↑" : "右スティック ↓";
        case PadAxis::LeftTrigger: return ps ? "L2" : nin ? "ZL" : "LT";
        case PadAxis::RightTrigger: return ps ? "R2" : nin ? "ZR" : "RT";
        case PadAxis::Count: break;
      }
      return "?";
    }
  }
  return "?";
}

// ---- files ----

std::string actionMapToJson(const ActionMap& map) {
  json actions = json::array();
  for (const ActionDef& a : map.actions()) {
    json bindings = json::array();
    for (const Binding& b : a.bindings) bindings.push_back(bindingToText(b));
    actions.push_back({{"name", a.name}, {"label", a.labelJa}, {"deadzone", a.deadzone}, {"bindings", bindings}});
  }
  return json{{"format", "devibe-input"}, {"version", 1}, {"actions", actions}}.dump(2);
}

bool actionMapFromJson(const std::string& text, ActionMap& out, std::string* error) {
  auto fail = [&](const std::string& m) {
    if (error) *error = m;
    return false;
  };
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("入力の設定ファイルが JSON として読めません。");
  if (!j.contains("actions") || !j["actions"].is_array()) return fail("入力の設定ファイルに actions がありません。");
  ActionMap m;
  try {
    for (const json& a : j["actions"]) {
      const std::string name = a.value("name", "");
      if (name.empty()) return fail("名前（name）の無い操作があります。");
      ActionDef& d = m.add(name, a.value("label", name));
      d.deadzone = a.value("deadzone", 0.25f);
      for (const json& b : a.value("bindings", json::array())) {
        Binding binding;
        if (!b.is_string() || !bindingFromText(b.get<std::string>(), binding)) {
          return fail("操作「" + name + "」の割り当て " + b.dump() + " が分かりません（例: \"Space\", \"pad:South\", \"axis:LeftX-\"）。");
        }
        d.bindings.push_back(binding);
      }
    }
  } catch (const json::exception&) {
    return fail("入力の設定ファイルの中に、形式どおりでない値があります。");
  }
  out = std::move(m);
  return true;
}

// ---- state ----

void ActionState::update(const ActionMap& map, const InputFrame& frame) {
  for (auto& [name, v] : values_) {
    v.wasDown = v.down;
    v.down = false;
    v.value = 0.0f;
  }
  for (const ActionDef& a : map.actions()) {
    Value& v = values_[a.name];
    float best = 0.0f;
    for (const Binding& b : a.bindings) {
      PadType used = PadType::Unknown;
      const float x = bindingValue(b, frame, &used);
      if (x > best) best = x;
      if (x > 0.5f) {
        const bool fromPad = b.source != Binding::Source::Key && b.source != Binding::Source::Mouse;
        lastDevice_ = fromPad ? Device::Pad : Device::Keyboard;
        if (fromPad) lastPadType_ = used;
      }
    }
    if (auto it = frame.overrides.find(a.name); it != frame.overrides.end()) best = std::max(best, it->second);
    // below the dead zone a stick counts as untouched; above it, rescale to 0..1
    v.value = best <= a.deadzone ? 0.0f : (best >= 1.0f ? 1.0f : (best - a.deadzone) / (1.0f - a.deadzone));
    if (best >= 1.0f) v.value = 1.0f;
    v.down = v.value >= 0.5f;
  }
}

bool ActionState::down(std::string_view a) const {
  auto it = values_.find(a);
  return it != values_.end() && it->second.down;
}

bool ActionState::pressed(std::string_view a) const {
  auto it = values_.find(a);
  return it != values_.end() && it->second.down && !it->second.wasDown;
}

bool ActionState::released(std::string_view a) const {
  auto it = values_.find(a);
  return it != values_.end() && !it->second.down && it->second.wasDown;
}

float ActionState::value(std::string_view a) const {
  auto it = values_.find(a);
  return it == values_.end() ? 0.0f : it->second.value;
}

glm::vec2 ActionState::vector(std::string_view negX, std::string_view posX, std::string_view negY,
                              std::string_view posY) const {
  glm::vec2 v{value(posX) - value(negX), value(posY) - value(negY)};
  const float len = glm::length(v);
  return len > 1.0f ? v / len : v;
}

std::optional<Binding> firstNewPress(const InputFrame& now, const InputFrame& before) {
  for (std::size_t i = 0; i < now.keys.size(); ++i) {
    if (now.keys[i] && !before.keys[i]) return Binding::key(static_cast<Key>(i));
  }
  for (std::size_t p = 0; p < now.pads.size(); ++p) {
    const PadState& a = now.pads[p];
    const PadState& b = before.pads[p];
    if (!a.connected) continue;
    for (std::size_t i = 0; i < a.buttons.size(); ++i) {
      if (a.buttons[i] && !b.buttons[i]) return Binding::pad(static_cast<PadButton>(i));
    }
    for (std::size_t i = 0; i < a.axes.size(); ++i) {
      if (std::abs(a.axes[i]) > 0.6f && std::abs(b.axes[i]) <= 0.6f)
        return Binding::axis(static_cast<PadAxis>(i), a.axes[i] < 0 ? -1.0f : 1.0f);
    }
  }
  return std::nullopt;
}

}  // namespace devibe::input
