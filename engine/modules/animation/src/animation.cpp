#include "devibe/anim/animation.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace devibe::anim {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;
using nodes::Value;
using nodes::ValueType;

namespace {
constexpr float kPi = 3.14159265358979f;

float bounceOut(float t) {
  const float n = 7.5625f, d = 2.75f;
  if (t < 1.0f / d) return n * t * t;
  if (t < 2.0f / d) { t -= 1.5f / d; return n * t * t + 0.75f; }
  if (t < 2.5f / d) { t -= 2.25f / d; return n * t * t + 0.9375f; }
  t -= 2.625f / d;
  return n * t * t + 0.984375f;
}

// Mixes two values of the same kind (numbers only; others jump at the end).
Value mix(const Value& a, const Value& b, float t) {
  switch (nodes::typeOf(a)) {
    case ValueType::Float: return std::get<float>(a) + (std::get<float>(b) - std::get<float>(a)) * t;
    case ValueType::Int:
      return static_cast<int>(std::lround(std::get<int>(a) + (std::get<int>(b) - std::get<int>(a)) * t));
    case ValueType::Vec2: return std::get<glm::vec2>(a) + (std::get<glm::vec2>(b) - std::get<glm::vec2>(a)) * t;
    case ValueType::Vec3: return std::get<glm::vec3>(a) + (std::get<glm::vec3>(b) - std::get<glm::vec3>(a)) * t;
    case ValueType::Color: return std::get<glm::vec4>(a) + (std::get<glm::vec4>(b) - std::get<glm::vec4>(a)) * t;
    default: return t < 1.0f ? a : b;
  }
}

// from / to are stored as 4 numbers; the target property takes as many as it needs.
Value fromNumbers(glm::vec4 v, ValueType type) {
  switch (type) {
    case ValueType::Float: return v.x;
    case ValueType::Int: return static_cast<int>(std::lround(v.x));
    case ValueType::Vec2: return glm::vec2{v};
    case ValueType::Vec3: return glm::vec3{v};
    case ValueType::Color: return v;
    case ValueType::Bool: return v.x != 0.0f;
    default: return v.x;
  }
}

// "1 2.5 0" -> {1, 2.5, 0, 1} (missing numbers: 0, alpha 1)
glm::vec4 parseNumbers(const std::string& text) {
  glm::vec4 v{0.0f, 0.0f, 0.0f, 1.0f};
  std::istringstream ss(text);
  for (int i = 0; i < 4; ++i)
    if (!(ss >> v[i])) break;
  return v;
}

ValueType typeOfProperty(const Node& n, const std::string& p) {
  if (const nodes::PropertyInfo* info = ClassDB::instance().property(n.type(), p)) return info->type;
  return nodes::typeOf(n.get(p));
}
}  // namespace

float ease(Ease e, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  switch (e) {
    case Ease::Linear: return t;
    case Ease::In: return t * t * t;
    case Ease::Out: return 1.0f - std::pow(1.0f - t, 3.0f);
    case Ease::InOut: return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
    case Ease::Back: {
      const float c1 = 1.70158f, c3 = c1 + 1.0f;
      return 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
    }
    case Ease::Bounce: return bounceOut(t);
    case Ease::Elastic:
      if (t <= 0.0f || t >= 1.0f) return t;
      return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * (2.0f * kPi / 3.0f)) + 1.0f;
  }
  return t;
}

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("Timer")) return;

  ClassInfo timer;
  timer.name = "Timer";
  timer.parent = "Node";
  timer.labelJa = "タイマー";
  timer.descriptionJa = "決めた秒数ごとに「時間になった」を出す（プレイ中）";
  timer.module = "animation";
  timer.properties = {rangeProp("wait_time", 1.0f, 0.01f, 3600.0f, 0.01f, "待つ秒数", "タイマー"),
                      prop("one_shot", false, "一度だけ", "タイマー"),
                      prop("autostart", true, "プレイで始める", "タイマー")};
  db.registerClass(timer);

  ClassInfo tween;
  tween.name = "PropertyTween";
  tween.parent = "Node";
  tween.labelJa = "値を動かす（Tween）";
  tween.descriptionJa = "ほかのノードのプロパティを、決めた秒数で from から to へ動かす。位置・回転・大きさ・色・ゲージの値など";
  tween.module = "animation";
  tween.properties = {
      prop("target", std::string{}, "動かすノード（親からのパス・空なら親）", "動かすもの"),
      prop("property", std::string{"position"}, "プロパティ", "動かすもの"),
      prop("use_from", false, "from から始める（オフなら今の値から）", "値"),
      prop("from", std::string{"0 0 0"}, "from（数を空白で区切る）", "値"),
      prop("to", std::string{"0 1 0"}, "to（例: 位置なら 0 2 0、色なら 1 0 0 1）", "値"),
      rangeProp("duration", 1.0f, 0.01f, 600.0f, 0.01f, "秒数", "時間"),
      rangeProp("delay", 0.0f, 0.0f, 600.0f, 0.01f, "始めるまでの秒数", "時間"),
      enumProp("ease", static_cast<int>(Ease::InOut),
               {"一定", "だんだん速く", "だんだん遅く", "ゆっくり始めてゆっくり止まる", "少し行き過ぎて戻る", "弾む", "ばねのように"},
               "動き方", "時間"),
      enumProp("loop", 0, {"一度だけ", "くり返す", "行って戻る"}, "くり返し", "時間"),
      prop("autoplay", true, "プレイで始める", "時間")};
  db.registerClass(tween);
}

nodes::Node* tweenTarget(const nodes::SceneTree& tree, const nodes::Node& tween) {
  Node* parent = tween.parent();
  if (!parent) return nullptr;
  const std::string path = tween.getString("target");
  if (path.empty() || path == "..") return parent;
  // a path from the parent, through its children ("Body/Arm")
  Node* n = parent;
  std::size_t start = 0;
  while (n && start <= path.size()) {
    const std::size_t slash = path.find('/', start);
    const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    Node* next = nullptr;
    for (const auto& c : n->children())
      if (c->name() == part) next = c.get();
    n = next;
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  (void)tree;
  return n;
}

bool Animator::play(nodes::SceneTree& tree, nodes::NodeId id) {
  Node* n = tree.find(id);
  if (!n || (n->type() != "Timer" && n->type() != "PropertyTween")) return false;
  State s;
  s.running = true;
  if (n->type() == "PropertyTween") {
    if (Node* t = tweenTarget(tree, *n)) s.from = t->get(n->getString("property"));
  }
  state_[id] = s;
  return true;
}

bool Animator::running(nodes::NodeId id) const {
  auto it = state_.find(id);
  return it != state_.end() && it->second.running;
}

void Animator::start(nodes::SceneTree& tree) {
  state_.clear();
  for (Node* n : tree.all()) {
    if ((n->type() == "Timer" && n->getBool("autostart")) || (n->type() == "PropertyTween" && n->getBool("autoplay")))
      play(tree, n->id());
  }
}

std::vector<AnimEvent> Animator::step(nodes::SceneTree& tree, float dt) {
  std::vector<AnimEvent> events;
  changed_.clear();
  for (auto it = state_.begin(); it != state_.end();) {
    Node* n = tree.find(it->first);
    if (!n) {
      it = state_.erase(it);
      continue;
    }
    State& s = it->second;
    if (!s.running) {
      ++it;
      continue;
    }
    s.time += dt;
    if (n->type() == "Timer") {
      const float wait = std::max(0.01f, n->getFloat("wait_time"));
      while (s.running && s.time >= wait) {
        s.time -= wait;
        events.push_back({n->id(), n->name(), "timeout"});
        if (n->getBool("one_shot")) s.running = false;
      }
    } else {
      Node* target = tweenTarget(tree, *n);
      const std::string p = n->getString("property");
      if (target && !p.empty()) {
        const ValueType type = typeOfProperty(*target, p);
        const Value from = n->getBool("use_from") ? fromNumbers(parseNumbers(n->getString("from")), type) : s.from;
        const Value to = fromNumbers(parseNumbers(n->getString("to")), type);
        const float duration = std::max(0.01f, n->getFloat("duration"));
        const float local = s.time - n->getFloat("delay");
        if (local >= 0.0f) {
          const int loop = n->getInt("loop");
          float t = local / duration;
          bool finished = false;
          if (loop == 0) {
            finished = t >= 1.0f;
            t = std::min(t, 1.0f);
          } else if (loop == 1) {
            t = t - std::floor(t);
          } else {
            const float k = std::fmod(t, 2.0f);
            t = k <= 1.0f ? k : 2.0f - k;
          }
          target->set(p, mix(from, to, ease(static_cast<Ease>(n->getInt("ease")), t)));
          changed_.push_back(target->id());
          if (finished) {
            s.running = false;
            events.push_back({n->id(), n->name(), "finished"});
          }
        }
      }
    }
    ++it;
  }
  return events;
}

}  // namespace devibe::anim
