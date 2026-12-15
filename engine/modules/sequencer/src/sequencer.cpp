#include "devibe/sequencer/sequencer.h"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/transform.h"

namespace devibe::sequencer {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::NodeId;
using nodes::prop;
using nodes::rangeProp;
using nodes::SceneTree;
using nodes::Value;
using nodes::ValueType;
using json = nlohmann::json;

// ---------------------------------------------------------------- classes

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("Sequence")) return;

  ClassInfo seq;
  seq.name = "Sequence";
  seq.parent = "Node";
  seq.labelJa = "シーケンス（カットシーン）";
  seq.descriptionJa = "タイムラインに、物の動き・カメラの切り替え・音やエフェクトのきっかけ・暗転を並べる（Unreal の Sequencer）";
  seq.module = "sequencer";
  seq.properties = {rangeProp("duration", 5.0f, 0.1f, 3600.0f, 0.1f, "長さ（秒）", "シーケンス"),
                    rangeProp("frame_rate", 30.0f, 1.0f, 120.0f, 1.0f, "1 秒のコマ数（目盛り）", "シーケンス"),
                    rangeProp("speed", 1.0f, 0.05f, 8.0f, 0.05f, "速さの倍率", "シーケンス"),
                    prop("loop", false, "くり返す", "シーケンス"),
                    prop("autoplay", false, "プレイで始める", "プレイ中"),
                    prop("play_on_overlap", std::string{}, "この形に何かが入ったら始める", "プレイ中"),
                    prop("block_input", true, "再生中はプレイヤーを動かせない", "プレイ中"),
                    prop("restore_state", false, "終わったら動かした物を元に戻す", "プレイ中")};
  seq.properties[1].type = ValueType::Int;
  seq.properties[1].def = 30;
  seq.properties[1].noteJa = "タイムラインの目盛りと、キーを置くときの吸着の細かさ。動きのなめらかさは変わりません";
  seq.properties[5].noteJa = "当たり判定のノード（BoxCollision3D など）のパス。例: Scene/Zone。何かが重なり始めたときに、このシーケンスが始まります";
  seq.properties[7].noteJa = "オフ: 終わったときの位置や色のまま（開いたドアは開いたまま）。オン: 始まる前の値に戻す";
  db.registerClass(seq);

  ClassInfo cam;
  cam.name = "Camera3D";
  cam.parent = "Node3D";
  cam.labelJa = "カメラ";
  cam.descriptionJa = "シーンに置くカメラ。シーケンスの「カメラカット」で、このカメラから見た絵に切り替える。見る向きは回転で決める";
  cam.module = "sequencer";
  cam.properties = {rangeProp("fov", 50.0f, 5.0f, 120.0f, 0.5f, "画角（度）", "カメラ"),
                    rangeProp("focus_distance", 10.0f, 0.1f, 300.0f, 0.1f, "見ている物までの距離（m）", "カメラ"),
                    prop("current", false, "プレイ中このカメラで見る", "カメラ")};
  cam.properties[0].noteJa = "小さいほど望遠（狭く大きく映る）、大きいほど広角";
  cam.properties[1].noteJa = "ピント（被写界深度）と、見た目の箱・光・音の基準になる場所までの距離";
  cam.properties[2].noteJa = "オンのカメラがあると、プレイ中はプレイヤーを追うカメラの代わりにこのカメラの絵になります（シーケンスのカメラカットが優先）";
  db.registerClass(cam);
}

bool isSequence(const Node& n) { return n.type() == "Sequence"; }
bool isCamera3D(const Node& n) { return n.type() == "Camera3D"; }
bool isCamera2D(const Node& n) { return n.type() == "Camera2D"; }

const char* interpName(Interp i) {
  switch (i) {
    case Interp::Constant: return "constant";
    case Interp::Linear: return "linear";
    case Interp::Cubic: return "cubic";
  }
  return "cubic";
}

// ---------------------------------------------------------------- JSON

namespace {

Interp interpFromName(const std::string& s) {
  if (s == "constant") return Interp::Constant;
  if (s == "linear") return Interp::Linear;
  return Interp::Cubic;
}

json keyToJson(const Key& k) {
  json j = json::object();
  j["t"] = k.time;
  int n = 4;  // zeros at the end are left out (a missing number reads as 0)
  while (n > 1 && k.value[n - 1] == 0.0f) --n;
  if (n == 1) {
    j["v"] = k.value.x;
  } else {
    json a = json::array();
    for (int i = 0; i < n; ++i) a.push_back(k.value[i]);
    j["v"] = std::move(a);
  }
  if (k.interp != Interp::Cubic) j["i"] = interpName(k.interp);
  return j;
}

bool keyFromJson(const json& j, Key& k) {
  if (!j.is_object() || !j.contains("t") || !j["t"].is_number()) return false;
  k.time = std::max(0.0f, j["t"].get<float>());
  k.value = glm::vec4{0.0f};
  if (j.contains("v")) {
    const json& v = j["v"];
    if (v.is_number()) {
      k.value.x = v.get<float>();
    } else if (v.is_boolean()) {
      k.value.x = v.get<bool>() ? 1.0f : 0.0f;
    } else if (v.is_array()) {
      for (std::size_t i = 0; i < v.size() && i < 4; ++i)
        if (v[i].is_number()) k.value[static_cast<int>(i)] = v[i].get<float>();
    }
  }
  k.interp = j.contains("i") && j["i"].is_string() ? interpFromName(j["i"].get<std::string>()) : Interp::Cubic;
  return true;
}

json keysToJson(const std::vector<Key>& keys) {
  json a = json::array();
  for (const Key& k : keys) a.push_back(keyToJson(k));
  return a;
}

void keysFromJson(const json& a, std::vector<Key>& out) {
  out.clear();
  if (!a.is_array()) return;
  for (const json& j : a) {
    Key k;
    if (keyFromJson(j, k)) out.push_back(k);
  }
}

json dataToJson(const SequenceData& d) {
  json j = json::object();
  if (!d.tracks.empty()) {
    json a = json::array();
    for (const Track& t : d.tracks) {
      json tj = json::object();
      tj["target"] = t.target;
      tj["property"] = t.property;
      if (!t.enabled) tj["enabled"] = false;
      tj["keys"] = keysToJson(t.keys);
      a.push_back(std::move(tj));
    }
    j["tracks"] = std::move(a);
  }
  if (!d.cuts.empty()) {
    json a = json::array();
    for (const CameraCut& c : d.cuts) {
      json cj = json::object();
      cj["t"] = c.time;
      cj["camera"] = c.camera;
      if (c.blend > 0.0f) cj["blend"] = c.blend;
      a.push_back(std::move(cj));
    }
    j["cuts"] = std::move(a);
  }
  if (!d.triggers.empty()) {
    json a = json::array();
    for (const Trigger& t : d.triggers) a.push_back(json{{"t", t.time}, {"target", t.target}});
    j["triggers"] = std::move(a);
  }
  if (!d.fade.empty()) j["fade"] = keysToJson(d.fade);
  return j;
}

bool dataFromJson(const json& j, SequenceData& out) {
  out = SequenceData{};
  if (!j.is_object()) return false;
  if (j.contains("tracks") && j["tracks"].is_array()) {
    for (const json& tj : j["tracks"]) {
      if (!tj.is_object()) continue;
      Track t;
      t.target = tj.value("target", std::string{});
      t.property = tj.value("property", std::string{});
      t.enabled = tj.value("enabled", true);
      if (tj.contains("keys")) keysFromJson(tj["keys"], t.keys);
      if (!t.target.empty() && !t.property.empty()) out.tracks.push_back(std::move(t));
    }
  }
  if (j.contains("cuts") && j["cuts"].is_array()) {
    for (const json& cj : j["cuts"]) {
      if (!cj.is_object() || !cj.contains("t") || !cj["t"].is_number()) continue;
      CameraCut c;
      c.time = std::max(0.0f, cj["t"].get<float>());
      c.camera = cj.value("camera", std::string{});
      c.blend = std::max(0.0f, cj.value("blend", 0.0f));
      out.cuts.push_back(std::move(c));
    }
  }
  if (j.contains("triggers") && j["triggers"].is_array()) {
    for (const json& tj : j["triggers"]) {
      if (!tj.is_object() || !tj.contains("t") || !tj["t"].is_number()) continue;
      Trigger t;
      t.time = std::max(0.0f, tj["t"].get<float>());
      t.target = tj.value("target", std::string{});
      out.triggers.push_back(std::move(t));
    }
  }
  if (j.contains("fade")) keysFromJson(j["fade"], out.fade);
  sortByTime(out);
  return true;
}

// "Scene/Door" is, or is under, `from`: put `to` in its place.
bool swapPrefix(std::string& path, const std::string& from, const std::string& to) {
  if (from.empty() || path.empty()) return false;
  if (path == from) {
    path = to;
    return true;
  }
  if (path.size() > from.size() && path.compare(0, from.size(), from) == 0 && path[from.size()] == '/') {
    path = to + path.substr(from.size());
    return true;
  }
  return false;
}

Node* nodeAt(const SceneTree& tree, const std::string& path) { return path.empty() ? nullptr : tree.findByPath(path); }

// Switches and choices from a list jump from key to key; everything else goes smoothly.
bool isStepped(const Node& n, const std::string& property, ValueType type) {
  if (type == ValueType::Bool) return true;
  if (type != ValueType::Int) return false;
  const nodes::PropertyInfo* p = ClassDB::instance().property(n.type(), property);
  return p && p->hint == nodes::Hint::Enum;
}

// The node and kind of a track, when it can be moved now.
Node* trackNode(const SceneTree& tree, const Track& t, ValueType* type = nullptr) {
  if (!t.enabled || t.keys.empty()) return nullptr;
  Node* n = nodeAt(tree, t.target);
  if (!n || !hasProperty(*n, t.property)) return nullptr;
  const ValueType kind = propertyType(*n, t.property);
  if (!canAnimate(kind)) return nullptr;
  if (type) *type = kind;
  return n;
}

Value valueAt(const Node& n, const Track& t, ValueType type, float time) {
  return valueFrom(isStepped(n, t.property, type) ? evaluateStepped(t.keys, time) : evaluate(t.keys, time), type);
}

float smooth(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

// True when two values of a property are not the same, beyond the noise of float math (a node
// that went through the 3D world and back may come out as 29.99999 instead of 30).
bool differs(const Value& a, const Value& b) {
  if (nodes::typeOf(a) != nodes::typeOf(b)) return true;
  if (!canAnimate(nodes::typeOf(a))) return a != b;
  const glm::vec4 x = numbersOf(a), y = numbersOf(b);
  for (int i = 0; i < 4; ++i)
    if (std::abs(x[i] - y[i]) > 1e-4f * std::max({1.0f, std::abs(x[i]), std::abs(y[i])})) return true;
  return false;
}

// The slope of the curve at key i: flat at the ends (ease in / out) and at peaks, and never so
// steep that the value would go past a key between two keys (a monotone cubic).
glm::vec4 slopeAt(const std::vector<Key>& keys, std::size_t i) {
  if (i == 0 || i + 1 >= keys.size()) return glm::vec4{0.0f};
  const Key& a = keys[i - 1];
  const Key& b = keys[i];
  const Key& c = keys[i + 1];
  const float before = b.time - a.time, after = c.time - b.time;
  if (before <= 1e-6f || after <= 1e-6f) return glm::vec4{0.0f};
  glm::vec4 m = (c.value - a.value) / (before + after);
  for (int k = 0; k < 4; ++k) {
    const float in = (b.value[k] - a.value[k]) / before, out = (c.value[k] - b.value[k]) / after;
    if (in * out <= 0.0f) {
      m[k] = 0.0f;
    } else {
      const float limit = 3.0f * std::min(std::abs(in), std::abs(out));
      m[k] = std::clamp(m[k], -limit, limit);
    }
  }
  return m;
}

}  // namespace

std::string toJson(const SequenceData& data) { return dataToJson(data).dump(-1, ' ', false, json::error_handler_t::replace); }

bool fromJson(const std::string& text, SequenceData& out, std::string* error) {
  const json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !dataFromJson(j, out)) {
    if (error) *error = "not a sequence (JSON object expected)";
    out = SequenceData{};
    return false;
  }
  return true;
}

SequenceData dataOf(const Node& sequence) {
  SequenceData d;
  if (sequence.payload.empty()) return d;
  const json root = json::parse(sequence.payload, nullptr, false);
  if (root.is_object() && root.contains("sequence")) dataFromJson(root["sequence"], d);
  return d;
}

void setData(Node& sequence, const SequenceData& data) {
  json root = sequence.payload.empty() ? json::object() : json::parse(sequence.payload, nullptr, false);
  if (!root.is_object()) root = json::object();  // other data kept with the node stays
  if (data.empty()) root.erase("sequence");
  else root["sequence"] = dataToJson(data);
  sequence.payload = root.empty() ? std::string{} : root.dump(-1, ' ', false, json::error_handler_t::replace);
}

// ---------------------------------------------------------------- keys and values

glm::vec4 evaluateStepped(const std::vector<Key>& keys, float time) {
  if (keys.empty()) return glm::vec4{0.0f};
  glm::vec4 v = keys.front().value;
  for (const Key& k : keys) {
    if (k.time > time) break;
    v = k.value;
  }
  return v;
}

glm::vec4 evaluate(const std::vector<Key>& keys, float time) {
  if (keys.empty()) return glm::vec4{0.0f};
  if (time <= keys.front().time) return keys.front().value;
  if (time >= keys.back().time) return keys.back().value;
  std::size_t i = 0;
  while (i + 2 < keys.size() && keys[i + 1].time <= time) ++i;
  const Key& a = keys[i];
  const Key& b = keys[i + 1];
  const float span = b.time - a.time;
  if (span <= 1e-6f) return b.value;
  const float u = (time - a.time) / span;
  switch (a.interp) {
    case Interp::Constant: return a.value;
    case Interp::Linear: return a.value + (b.value - a.value) * u;
    case Interp::Cubic: break;
  }
  const float u2 = u * u, u3 = u2 * u;
  const glm::vec4 ma = slopeAt(keys, i) * span, mb = slopeAt(keys, i + 1) * span;
  return a.value * (2.0f * u3 - 3.0f * u2 + 1.0f) + ma * (u3 - 2.0f * u2 + u) + b.value * (-2.0f * u3 + 3.0f * u2) + mb * (u3 - u2);
}

int keyAt(const std::vector<Key>& keys, float time, float tolerance) {
  int best = -1;
  float bestDistance = tolerance;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const float d = std::abs(keys[i].time - time);
    if (d <= bestDistance) {
      bestDistance = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

int setKey(std::vector<Key>& keys, float time, glm::vec4 value, Interp interp) {
  time = std::max(0.0f, time);
  const int same = keyAt(keys, time);
  if (same >= 0) {  // the key that is there keeps its time and its way of going on
    keys[static_cast<std::size_t>(same)].value = value;
    return same;
  }
  auto at = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const Key& k) { return t < k.time; });
  at = keys.insert(at, Key{time, value, interp});
  return static_cast<int>(at - keys.begin());
}

Track* findTrack(SequenceData& data, const std::string& target, const std::string& property) {
  for (Track& t : data.tracks)
    if (t.target == target && t.property == property) return &t;
  return nullptr;
}

const Track* findTrack(const SequenceData& data, const std::string& target, const std::string& property) {
  for (const Track& t : data.tracks)
    if (t.target == target && t.property == property) return &t;
  return nullptr;
}

Track& addTrack(SequenceData& data, const std::string& target, const std::string& property) {
  if (Track* t = findTrack(data, target, property)) return *t;
  // next to the other tracks of the same node
  auto at = data.tracks.end();
  for (auto it = data.tracks.begin(); it != data.tracks.end(); ++it)
    if (it->target == target) at = it + 1;
  at = data.tracks.insert(at, Track{target, property, {}, true});
  return *at;
}

void sortByTime(SequenceData& data) {
  auto byTime = [](const auto& a, const auto& b) { return a.time < b.time; };
  for (Track& t : data.tracks) std::stable_sort(t.keys.begin(), t.keys.end(), byTime);
  std::stable_sort(data.cuts.begin(), data.cuts.end(), byTime);
  std::stable_sort(data.triggers.begin(), data.triggers.end(), byTime);
  std::stable_sort(data.fade.begin(), data.fade.end(), byTime);
}

float lastTime(const SequenceData& data) {
  float t = 0.0f;
  for (const Track& tr : data.tracks)
    for (const Key& k : tr.keys) t = std::max(t, k.time);
  for (const CameraCut& c : data.cuts) t = std::max(t, c.time + c.blend);
  for (const Trigger& tr : data.triggers) t = std::max(t, tr.time);
  for (const Key& k : data.fade) t = std::max(t, k.time);
  return t;
}

bool retarget(SequenceData& data, const std::string& from, const std::string& to) {
  if (from == to) return false;
  bool changed = false;
  for (Track& t : data.tracks) changed |= swapPrefix(t.target, from, to);
  for (CameraCut& c : data.cuts) changed |= swapPrefix(c.camera, from, to);
  for (Trigger& t : data.triggers) changed |= swapPrefix(t.target, from, to);
  return changed;
}

int retargetAll(SceneTree& tree, const std::string& from, const std::string& to) {
  int count = 0;
  for (Node* n : tree.all()) {
    if (!isSequence(*n)) continue;
    bool changed = false;
    SequenceData d = dataOf(*n);
    if (retarget(d, from, to)) {
      setData(*n, d);
      changed = true;
    }
    std::string zone = n->getString("play_on_overlap");
    if (swapPrefix(zone, from, to)) {
      n->set("play_on_overlap", zone);
      changed = true;
    }
    if (changed) ++count;
  }
  return count;
}

bool canAnimate(ValueType type) { return type != ValueType::String; }

int numberCount(ValueType type) {
  switch (type) {
    case ValueType::Vec2: return 2;
    case ValueType::Vec3: return 3;
    case ValueType::Color: return 4;
    case ValueType::String: return 0;
    default: return 1;
  }
}

glm::vec4 numbersOf(const Value& value) {
  switch (nodes::typeOf(value)) {
    case ValueType::Bool: return {std::get<bool>(value) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    case ValueType::Int: return {static_cast<float>(std::get<int>(value)), 0.0f, 0.0f, 0.0f};
    case ValueType::Float: return {std::get<float>(value), 0.0f, 0.0f, 0.0f};
    case ValueType::Vec2: return {std::get<glm::vec2>(value), 0.0f, 0.0f};
    case ValueType::Vec3: return {std::get<glm::vec3>(value), 0.0f};
    case ValueType::Color: return std::get<glm::vec4>(value);
    case ValueType::String: break;
  }
  return glm::vec4{0.0f};
}

Value valueFrom(glm::vec4 v, ValueType type) {
  switch (type) {
    case ValueType::Bool: return v.x >= 0.5f;
    case ValueType::Int: return static_cast<int>(std::lround(v.x));
    case ValueType::Float: return v.x;
    case ValueType::Vec2: return glm::vec2{v};
    case ValueType::Vec3: return glm::vec3{v};
    case ValueType::Color: return v;
    case ValueType::String: break;
  }
  return v.x;
}

bool hasProperty(const Node& node, const std::string& property) {
  return ClassDB::instance().property(node.type(), property) != nullptr || node.isSet(property);
}

ValueType propertyType(const Node& node, const std::string& property) {
  if (const nodes::PropertyInfo* p = ClassDB::instance().property(node.type(), property)) return p->type;
  return nodes::typeOf(node.get(property));
}

std::vector<std::string> animatableProperties(const Node& node) {
  std::vector<std::string> out;
  for (const nodes::PropertyInfo* p : ClassDB::instance().properties(node.type()))
    if (p->hint != nodes::Hint::Hidden && canAnimate(p->type)) out.push_back(p->name);
  return out;
}

// ---------------------------------------------------------------- showing a moment

void apply(const SequenceData& data, SceneTree& tree, float time, std::vector<NodeId>* changed) {
  for (const Track& t : data.tracks) {
    ValueType type = ValueType::Float;
    Node* n = trackNode(tree, t, &type);
    if (!n) continue;
    const std::uint64_t before = n->revision();
    n->set(t.property, valueAt(*n, t, type, time));
    if (changed && n->revision() != before) changed->push_back(n->id());
  }
}

CameraState cameraAt(const SequenceData& data, const SceneTree& tree, float time) {
  CameraState s;
  int at = -1;
  for (std::size_t i = 0; i < data.cuts.size(); ++i)
    if (data.cuts[i].time <= time) at = static_cast<int>(i);
  if (at < 0) return s;
  auto cameraOf = [&](const CameraCut& c) {
    const Node* n = nodeAt(tree, c.camera);
    return n && isCamera(*n) ? n->id() : nodes::kNoNode;
  };
  const CameraCut& cut = data.cuts[static_cast<std::size_t>(at)];
  s.active = true;
  s.camera = cameraOf(cut);
  s.previous = at > 0 ? cameraOf(data.cuts[static_cast<std::size_t>(at) - 1]) : nodes::kNoNode;
  s.blend = cut.blend > 1e-4f ? smooth((time - cut.time) / cut.blend) : 1.0f;
  return s;
}

float fadeAt(const SequenceData& data, float time) {
  if (data.fade.empty()) return 0.0f;
  return std::clamp(evaluate(data.fade, time).x, 0.0f, 1.0f);
}

CameraPose poseOf(const Node& camera3D) {
  CameraPose p;
  const glm::mat4 m = nodes::globalTransform3D(camera3D);
  p.position = glm::vec3(m[3]);
  const glm::vec3 back = glm::vec3(m[2]);  // a Node3D looks along its -Z
  if (glm::dot(back, back) > 1e-12f) p.forward = -glm::normalize(back);
  if (ClassDB::instance().property(camera3D.type(), "fov")) p.fovDegrees = camera3D.getFloat("fov");
  if (ClassDB::instance().property(camera3D.type(), "focus_distance")) p.focusDistance = camera3D.getFloat("focus_distance");
  return p;
}

CameraPose mixPoses(const CameraPose& a, const CameraPose& b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  CameraPose p;
  p.position = glm::mix(a.position, b.position, t);
  p.fovDegrees = glm::mix(a.fovDegrees, b.fovDegrees, t);
  p.focusDistance = glm::mix(a.focusDistance, b.focusDistance, t);
  // turn along the arc between the two directions
  const float d = std::clamp(glm::dot(a.forward, b.forward), -1.0f, 1.0f);
  const float angle = std::acos(d);
  if (angle < 1e-3f) {
    p.forward = glm::normalize(glm::mix(a.forward, b.forward, t));
  } else if (d < -0.9999f) {
    p.forward = t < 0.5f ? a.forward : b.forward;  // exactly opposite: no single arc to follow
  } else {
    const float s = std::sin(angle);
    p.forward = glm::normalize(a.forward * (std::sin((1.0f - t) * angle) / s) + b.forward * (std::sin(t * angle) / s));
  }
  return p;
}

glm::vec3 rotationLookingAlong(glm::vec3 forward) {
  const float len = glm::length(forward);
  if (len < 1e-6f) return glm::vec3{0.0f};
  forward /= len;
  // with rotation order Y, X, Z the -Z axis ends up at (-cos(x) sin(y), sin(x), -cos(x) cos(y))
  const float pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
  const float yaw = std::abs(forward.x) < 1e-6f && std::abs(forward.z) < 1e-6f ? 0.0f : std::atan2(-forward.x, -forward.z);
  return {glm::degrees(pitch), glm::degrees(yaw), 0.0f};
}

void setPose(Node& camera3D, const CameraPose& pose) {
  nodes::setGlobalTransform3D(camera3D, nodes::compose3D(pose.position, rotationLookingAlong(pose.forward), glm::vec3{1.0f}));
  camera3D.set("fov", pose.fovDegrees);
  camera3D.set("focus_distance", pose.focusDistance);
}

CameraPose2D pose2DOf(const Node& camera2D) {
  CameraPose2D p;
  p.position = nodes::globalPosition2D(camera2D);
  if (ClassDB::instance().property(camera2D.type(), "zoom")) p.zoom = glm::max(camera2D.getVec2("zoom"), glm::vec2{0.01f});
  return p;
}

CameraPose2D mixPoses(const CameraPose2D& a, const CameraPose2D& b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return {glm::mix(a.position, b.position, t), glm::mix(a.zoom, b.zoom, t)};
}

glm::mat3 canvasTransform(const CameraPose2D& pose, glm::vec2 viewport) {
  // the camera's place goes to the middle of the screen
  return nodes::translate2D(viewport * 0.5f) * nodes::scale2D(pose.zoom) * nodes::translate2D(-pose.position);
}

NodeId currentCamera3D(const SceneTree& tree) {
  for (const Node* n : tree.all())
    if (isCamera3D(*n) && n->getBool("current") && nodes::isVisibleInTree(*n)) return n->id();
  return nodes::kNoNode;
}

// ---------------------------------------------------------------- playing

std::string eventText(const PlayerEvent& e) {
  switch (e.kind) {
    case PlayerEvent::Kind::Started: return e.sequenceName + ": started";
    case PlayerEvent::Kind::Finished: return e.sequenceName + ": finished";
    case PlayerEvent::Kind::Trigger: return e.sequenceName + ": trigger " + e.targetPath;
  }
  return e.sequenceName;
}

void Player::refresh(State& s, const Node& sequence) {
  if (s.payloadSeen == sequence.payload) return;  // (play() read it; only an edit while playing changes it)
  s.payloadSeen = sequence.payload;
  s.data = dataOf(sequence);
}

void Player::putBack(SceneTree& tree, const State& s) {
  for (const auto& [slot, value] : s.before) {
    Node* n = tree.find(slot.first);
    if (!n) continue;
    const std::uint64_t rev = n->revision();
    n->set(slot.second, value);
    if (n->revision() != rev) changed_.push_back(n->id());
  }
}

void Player::clear() {
  playing_.clear();
  pending_.clear();
  changed_.clear();
}

void Player::start(SceneTree& tree) {
  clear();
  for (Node* n : tree.all())
    if (isSequence(*n) && n->getBool("autoplay")) play(tree, n->id());
}

bool Player::play(SceneTree& tree, NodeId sequence, float fromTime) {
  Node* n = tree.find(sequence);
  if (!n || !isSequence(*n)) return false;
  State s;
  s.time = std::clamp(fromTime, 0.0f, std::max(0.01f, n->getFloat("duration")));
  s.order = ++counter_;
  s.payloadSeen = n->payload;
  s.data = dataOf(*n);
  auto old = playing_.find(sequence);
  if (old != playing_.end()) {
    s.before = std::move(old->second.before);  // started again: "before" is still before the first start
  } else {
    for (const Track& t : s.data.tracks)
      if (Node* target = trackNode(tree, t)) s.before.emplace(std::make_pair(target->id(), t.property), target->get(t.property));
  }
  playing_[sequence] = std::move(s);
  pending_.push_back({PlayerEvent::Kind::Started, sequence, n->name(), nodes::kNoNode, {}});
  return true;
}

void Player::stop(SceneTree& tree, NodeId sequence) {
  auto it = playing_.find(sequence);
  if (it == playing_.end()) return;
  const Node* n = tree.find(sequence);
  if (n && n->getBool("restore_state")) putBack(tree, it->second);
  playing_.erase(it);
}

float Player::time(NodeId sequence) const {
  auto it = playing_.find(sequence);
  return it == playing_.end() ? -1.0f : it->second.time;
}

std::vector<PlayerEvent> Player::step(SceneTree& tree, float dt) {
  std::vector<PlayerEvent> events = std::move(pending_);
  pending_.clear();
  changed_.clear();
  std::vector<NodeId> ids;
  for (const auto& [id, s] : playing_) ids.push_back(id);
  for (NodeId id : ids) {
    auto it = playing_.find(id);
    if (it == playing_.end()) continue;
    State& s = it->second;
    Node* n = tree.find(id);
    if (!n || !isSequence(*n)) {
      playing_.erase(it);
      continue;
    }
    refresh(s, *n);
    const float duration = std::max(0.01f, n->getFloat("duration"));
    // triggers between two times; `from` itself only counts on the very first step
    auto fire = [&](float from, float to, bool withFrom) {
      for (const Trigger& t : s.data.triggers) {
        if (t.time > to || (withFrom ? t.time < from : t.time <= from)) continue;
        const Node* target = nodeAt(tree, t.target);
        events.push_back({PlayerEvent::Kind::Trigger, id, n->name(), target ? target->id() : nodes::kNoNode, t.target});
      }
    };
    const float previous = s.time;
    const bool first = s.fresh;
    if (first) s.fresh = false;
    else s.time += std::max(0.0f, dt) * std::max(0.0f, n->getFloat("speed"));
    bool finished = false;
    if (s.time >= duration) {
      fire(previous, duration, first);
      if (n->getBool("loop")) {
        s.time = std::fmod(s.time, duration);
        fire(0.0f, s.time, true);
      } else {
        s.time = duration;
        finished = true;
      }
    } else {
      fire(previous, s.time, first);
    }
    apply(s.data, tree, s.time, &changed_);
    if (finished) {
      events.push_back({PlayerEvent::Kind::Finished, id, n->name(), nodes::kNoNode, {}});
      if (n->getBool("restore_state")) putBack(tree, s);
      playing_.erase(it);
    }
  }
  return events;
}

int Player::overlapBegan(SceneTree& tree, NodeId a, NodeId b) {
  int started = 0;
  for (Node* n : tree.all()) {
    if (!isSequence(*n) || playing(n->id())) continue;
    const Node* zone = nodeAt(tree, n->getString("play_on_overlap"));
    if (zone && (zone->id() == a || zone->id() == b) && play(tree, n->id())) ++started;
  }
  return started;
}

CameraState Player::camera(const SceneTree& tree) const {
  CameraState best;
  std::uint64_t bestOrder = 0;
  for (const auto& [id, s] : playing_) {
    const CameraState c = cameraAt(s.data, tree, s.time);
    if (c.active && s.order >= bestOrder) {
      best = c;
      bestOrder = s.order;
    }
  }
  return best;
}

float Player::fade() const {
  float f = 0.0f;
  for (const auto& [id, s] : playing_) f = std::max(f, fadeAt(s.data, s.time));
  return f;
}

bool Player::blocksInput(const SceneTree& tree) const {
  for (const auto& [id, s] : playing_) {
    const Node* n = tree.find(id);
    if (n && n->getBool("block_input")) return true;
  }
  return false;
}

// ---------------------------------------------------------------- looking at a moment

void Preview::putBack(SceneTree& tree) {
  for (const auto& [slot, value] : placed_) {
    Node* n = tree.find(slot.first);
    if (!n) continue;
    const std::uint64_t rev = n->revision();
    n->set(slot.second, value);
    if (n->revision() != rev) changed_.push_back(n->id());
  }
}

void Preview::show(SceneTree& tree, NodeId sequence, float time) {
  changed_.clear();
  held_.clear();
  Node* seq = tree.find(sequence);
  if (!seq || !isSequence(*seq)) {
    putBack(tree);
    placed_.clear();
    sequence_ = nodes::kNoNode;
    suspended_ = false;
    return;
  }
  if (sequence_ != sequence) {  // another sequence: the moment of the first one goes away
    putBack(tree);
    placed_.clear();
  }
  sequence_ = sequence;
  time_ = std::max(0.0f, time);
  suspended_ = false;
  const SequenceData data = dataOf(*seq);
  // remember "as placed" for everything the sequence moves, and let go of what it no longer moves
  std::map<Slot, Value> still;
  for (const Track& t : data.tracks) {
    Node* n = trackNode(tree, t);
    if (!n) continue;
    const Slot slot{n->id(), t.property};
    auto known = placed_.find(slot);
    still.emplace(slot, known != placed_.end() ? known->second : n->get(t.property));
  }
  for (const auto& [slot, value] : placed_) {
    if (still.count(slot)) continue;
    Node* n = tree.find(slot.first);
    if (!n) continue;
    const std::uint64_t rev = n->revision();
    n->set(slot.second, value);
    if (n->revision() != rev) changed_.push_back(n->id());
  }
  placed_ = std::move(still);
  apply(data, tree, time_, &changed_);
  // what the nodes hold now (a property may round or limit what it is given): keyChanges() compares with this
  shown_.clear();
  for (const auto& [slot, value] : placed_)
    if (const Node* n = tree.find(slot.first)) shown_.emplace(slot, n->get(slot.second));
}

void Preview::suspend(SceneTree& tree) {
  if (!active() || suspended_) return;
  changed_.clear();
  // what the user changed since the moment was shown is not a key (yet): hold it for resume()
  held_.clear();
  for (const auto& [slot, shown] : shown_) {
    const Node* n = tree.find(slot.first);
    if (!n) continue;
    const Value now = n->get(slot.second);
    if (differs(now, shown)) held_.emplace(slot, now);
  }
  putBack(tree);
  suspended_ = true;
}

void Preview::resume(SceneTree& tree) {
  if (!active() || !suspended_) return;
  const std::map<Slot, Value> held = std::move(held_);
  show(tree, sequence_, time_);
  // ... and what the user had changed is there again, on top of the moment (until the next show())
  for (const auto& [slot, value] : held) {
    Node* n = tree.find(slot.first);
    if (!n || !shown_.count(slot)) continue;
    const std::uint64_t rev = n->revision();
    n->set(slot.second, value);
    if (n->revision() != rev) changed_.push_back(n->id());
  }
}

void Preview::stop(SceneTree& tree) {
  changed_.clear();
  if (!suspended_) putBack(tree);
  placed_.clear();
  shown_.clear();
  held_.clear();
  sequence_ = nodes::kNoNode;
  suspended_ = false;
}

void Preview::treeReplaced() {
  placed_.clear();
  shown_.clear();
  held_.clear();
  changed_.clear();
  if (active()) suspended_ = true;
}

int Preview::keyChanges(SceneTree& tree, bool setKeys) {
  if (!active() || suspended_) return 0;
  Node* seq = tree.find(sequence_);
  if (!seq || !isSequence(*seq)) return 0;
  SequenceData data = dataOf(*seq);
  int count = 0;
  for (Track& t : data.tracks) {
    ValueType type = ValueType::Float;
    const Node* n = trackNode(tree, t, &type);
    if (!n) continue;
    auto shown = shown_.find(Slot{n->id(), t.property});
    if (shown == shown_.end()) continue;
    const Value now = n->get(t.property);
    // changed since the moment was shown, and not what the sequence says there by now (a key
    // button may just have taken it)
    if (!differs(now, shown->second) || !differs(now, valueAt(*n, t, type, time_))) continue;
    if (setKeys) {
      setKey(t.keys, time_, numbersOf(now));
      shown->second = now;
    }
    ++count;
  }
  if (count > 0 && setKeys) setData(*seq, data);
  return count;
}

}  // namespace devibe::sequencer
