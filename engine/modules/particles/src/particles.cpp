// Module particles: the node classes (system + emitters with their "modules" as property groups),
// the templates, an emitter's bookkeeping, and ParticleSystems which runs a scene's emitters on
// the renderer.

#include "devibe/particles/particles.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_set>

#include "devibe/core/image_io.h"
#include "devibe/nodes/transform.h"

namespace devibe::particles {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Node;
using nodes::prop;
using nodes::PropertyInfo;
using nodes::rangeProp;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kPixelsPerMeter = 64.0f;  // a 2D emitter's defaults: 1 m of the 3D values = 64 canvas units

// group names = Niagara's stack sections
constexpr const char* kGroupEmitter = "Emitter Update（出す量）";
constexpr const char* kGroupSpawn = "Particle Spawn（生まれるとき）";
constexpr const char* kGroupUpdate = "Particle Update（動き）";
constexpr const char* kGroupRender = "Render（見た目）";

PropertyInfo intRange(std::string name, int def, int min, int max, std::string labelJa, std::string group) {
  PropertyInfo p = rangeProp(std::move(name), static_cast<float>(def), static_cast<float>(min), static_cast<float>(max), 1.0f,
                             std::move(labelJa), std::move(group));
  p.type = nodes::ValueType::Int;
  p.def = def;
  return p;
}

std::vector<std::string> templateLabels() {
  std::vector<std::string> out;
  for (int i = 0; i < static_cast<int>(Template::Count); ++i) out.emplace_back(templateLabelJa(static_cast<Template>(i)));
  return out;
}

// The emitter's modules as properties. `u`: length unit (1 for 3D meters, 64 for 2D canvas units),
// `up`: +1 when y points up (3D), -1 when it points down (2D).
std::vector<PropertyInfo> emitterProps(float u, float up) {
  std::vector<PropertyInfo> p;
  PropertyInfo tmpl = enumProp("template", 0, templateLabels(), "テンプレート", "テンプレート");
  tmpl.noteJa = "選ぶと、下の値がその効果のものに入れ替わる（あとから自由に変えられる）";
  tmpl.onChanged = [](Node& n) {
    const int t = n.getInt("template");
    if (t > 0) applyTemplate(n, static_cast<Template>(t));
  };
  p.push_back(std::move(tmpl));

  // ---- Emitter Update
  p.push_back(prop("emitting", true, "出す", kGroupEmitter));
  p.push_back(rangeProp("spawn_rate", 200.0f, 0.0f, 200000.0f, 1.0f, "1 秒に出す数", kGroupEmitter));
  p.push_back(intRange("burst_count", 0, 0, 1000000, "まとめて出す数（バースト）", kGroupEmitter));
  p.push_back(rangeProp("burst_interval", 0.0f, 0.0f, 600.0f, 0.01f, "バーストの間隔（秒・0 は最初だけ）", kGroupEmitter));
  PropertyInfo cap = intRange("max_particles", 0, 0, 2000000, "最大の数（0 は自動）", kGroupEmitter);
  cap.noteJa = "同時に生きていられる数。0 のときは、出す数と寿命から決める";
  p.push_back(std::move(cap));
  PropertyInfo local = prop("local_space", false, "エミッターと一緒に動く", kGroupEmitter);
  local.noteJa = "オン: 粒はエミッターに付いて動く。オフ: 出たあとは世界に残る（動かすと尾を引く）";
  p.push_back(std::move(local));

  // ---- Particle Spawn
  p.push_back(enumProp("shape", 0, {"点", "球", "箱", "円・リング", "線"}, "出る形", kGroupSpawn));
  p.push_back(prop("shape_size", glm::vec3{0.5f * u}, "形の大きさ（球・円は X が半径）", kGroupSpawn));
  p.push_back(rangeProp("ring_inner", 0.0f, 0.0f, 1.0f, 0.01f, "円の内側の空き（1 でふちだけ）", kGroupSpawn));
  p.push_back(prop("direction", glm::vec3{0.0f, up, 0.0f}, "飛ぶ向き", kGroupSpawn));
  p.push_back(rangeProp("spread_degrees", 15.0f, 0.0f, 180.0f, 0.5f, "向きのばらつき（度）", kGroupSpawn));
  p.push_back(rangeProp("speed_min", 3.0f * u, 0.0f, 100000.0f, 0.05f * u, "速さ（最小）", kGroupSpawn));
  p.push_back(rangeProp("speed_max", 5.0f * u, 0.0f, 100000.0f, 0.05f * u, "速さ（最大）", kGroupSpawn));
  p.push_back(rangeProp("radial_speed", 0.0f, -100000.0f, 100000.0f, 0.05f * u, "形の中心から外への速さ", kGroupSpawn));
  p.push_back(rangeProp("lifetime_min", 1.5f, 0.01f, 600.0f, 0.01f, "寿命（最小・秒）", kGroupSpawn));
  p.push_back(rangeProp("lifetime_max", 2.5f, 0.01f, 600.0f, 0.01f, "寿命（最大・秒）", kGroupSpawn));
  p.push_back(rangeProp("size_min", 0.08f * u, 0.0f, 100000.0f, 0.005f * u, "大きさ（最小）", kGroupSpawn));
  p.push_back(rangeProp("size_max", 0.14f * u, 0.0f, 100000.0f, 0.005f * u, "大きさ（最大）", kGroupSpawn));
  p.push_back(rangeProp("random_rotation_degrees", 0.0f, 0.0f, 180.0f, 1.0f, "はじめの回転のばらつき（度）", kGroupSpawn));
  p.push_back(rangeProp("spin_min", 0.0f, -3600.0f, 3600.0f, 1.0f, "回る速さ（最小・度/秒）", kGroupSpawn));
  p.push_back(rangeProp("spin_max", 0.0f, -3600.0f, 3600.0f, 1.0f, "回る速さ（最大・度/秒）", kGroupSpawn));

  // ---- Particle Update
  p.push_back(prop("gravity", glm::vec3{0.0f, -9.8f * u * up, 0.0f}, "重力・風（加速度）", kGroupUpdate));
  p.push_back(rangeProp("drag", 0.0f, 0.0f, 50.0f, 0.01f, "空気の抵抗", kGroupUpdate));
  PropertyInfo turb = rangeProp("turbulence", 0.0f, 0.0f, 100000.0f, 0.05f * u, "乱れ（カールノイズ）の強さ", kGroupUpdate);
  turb.noteJa = "煙のように渦を巻いて流れる動き";
  p.push_back(std::move(turb));
  p.push_back(rangeProp("turbulence_frequency", 1.0f / u, 0.0f, 1000.0f, 0.01f / u, "乱れの細かさ", kGroupUpdate));
  p.push_back(rangeProp("turbulence_speed", 0.5f, 0.0f, 100.0f, 0.01f, "乱れの変わる速さ", kGroupUpdate));
  p.push_back(rangeProp("vortex", 0.0f, -1000.0f, 1000.0f, 0.05f, "渦（軸のまわりを回す強さ）", kGroupUpdate));
  p.push_back(rangeProp("attraction", 0.0f, -100000.0f, 100000.0f, 0.05f * u, "中心へ引く強さ（マイナスで押す）", kGroupUpdate));
  PropertyInfo coll = enumProp("collision", 0, {"なし", "地面（高さ）", "見えている物（GPU の奥行き）"}, "当たり", kGroupUpdate);
  coll.noteJa = "地面: 決めた高さではね返る。見えている物: カメラに映っている物ではね返る（Niagara の GPU コリジョンと同じ考え方）";
  p.push_back(std::move(coll));
  p.push_back(rangeProp("collision_height", 0.0f, -100000.0f, 100000.0f, 0.01f * u, "地面の高さ", kGroupUpdate));
  p.push_back(rangeProp("bounce", 0.3f, 0.0f, 1.0f, 0.01f, "はね返り", kGroupUpdate));
  p.push_back(rangeProp("friction", 0.2f, 0.0f, 1.0f, 0.01f, "当たったときの横の減速", kGroupUpdate));

  // ---- Render
  p.push_back(enumProp("sprite", 0, {"光の玉", "丸", "火花（のびる）", "煙", "星", "リング", "四角", "画像"}, "粒の形", kGroupRender));
  PropertyInfo tex = nodes::fileProp("texture", ".png;.jpg;.bmp;.tga", "画像のファイル（粒の形が「画像」のとき）", kGroupRender);
  p.push_back(std::move(tex));
  p.push_back(enumProp("blend", 0, {"加算（光る）", "半透明"}, "重ね方", kGroupRender));
  p.push_back(prop("color_start", glm::vec4{0.45f, 0.80f, 1.0f, 1.0f}, "色（生まれたとき）", kGroupRender));
  p.push_back(prop("color_middle", glm::vec4{0.30f, 0.60f, 1.0f, 0.9f}, "色（途中）", kGroupRender));
  p.push_back(prop("color_end", glm::vec4{0.20f, 0.40f, 1.0f, 0.0f}, "色（消えるとき）", kGroupRender));
  p.push_back(rangeProp("color_middle_position", 0.5f, 0.02f, 0.98f, 0.01f, "「途中」の位置（0〜1）", kGroupRender));
  p.push_back(rangeProp("scale_start", 1.0f, 0.0f, 100.0f, 0.01f, "大きさの倍率（生まれたとき）", kGroupRender));
  p.push_back(rangeProp("scale_end", 1.0f, 0.0f, 100.0f, 0.01f, "大きさの倍率（消えるとき）", kGroupRender));
  PropertyInfo emissive = rangeProp("emissive", 1.5f, 0.0f, 100.0f, 0.05f, "明るさ（1 より上はブルームで光る）", kGroupRender);
  p.push_back(std::move(emissive));
  PropertyInfo stretch = rangeProp("stretch", 0.0f, 0.0f, 10.0f, 0.001f, "飛ぶ向きに伸ばす（秒）", kGroupRender);
  stretch.noteJa = "速いほど長くなる。火花・雨に";
  p.push_back(std::move(stretch));
  PropertyInfo front = prop("draw_in_front", true, "2D の物より手前に描く", kGroupRender);
  front.hint = u > 1.0f ? nodes::Hint::None : nodes::Hint::Hidden;  // only for 2D emitters
  p.push_back(std::move(front));
  return p;
}

std::vector<PropertyInfo> systemProps() {
  std::vector<PropertyInfo> p;
  p.push_back(prop("autoplay", true, "プレイで始める", "再生"));
  PropertyInfo loop = prop("loop", true, "出し続ける", "再生");
  loop.noteJa = "オフ: 「続く秒数」だけ出して終わる（爆発など 1 回きりの効果）";
  p.push_back(std::move(loop));
  p.push_back(rangeProp("duration", 1.0f, 0.0f, 3600.0f, 0.01f, "続く秒数（出し続けないとき）", "再生"));
  p.push_back(rangeProp("time_scale", 1.0f, 0.0f, 10.0f, 0.01f, "速さの倍率", "再生"));
  PropertyInfo warm = rangeProp("prewarm", 0.0f, 0.0f, 30.0f, 0.1f, "先に進めておく秒数", "再生");
  warm.noteJa = "始まった瞬間から粒が広がっているようにする（雨・雪・煙に）";
  p.push_back(std::move(warm));
  p.push_back(prop("preview_in_editor", true, "編集中もプレビューする", "再生"));
  return p;
}

glm::mat4 emitterMatrix(const Node& e) {
  if (is2D(e)) {
    const glm::mat3 m = nodes::globalTransform2D(e);
    glm::mat4 out{1.0f};
    out[0] = glm::vec4(m[0].x, m[0].y, 0.0f, 0.0f);
    out[1] = glm::vec4(m[1].x, m[1].y, 0.0f, 0.0f);
    out[3] = glm::vec4(m[2].x, m[2].y, 0.0f, 1.0f);
    return out;
  }
  return nodes::globalTransform3D(e);
}

float smooth(float a, float b, float x) {
  if (b <= a) return x >= b ? 1.0f : 0.0f;
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

}  // namespace

// ---------------------------------------------------------------- templates

const char* templateName(Template t) {
  switch (t) {
    case Template::None: return "None";
    case Template::Fountain: return "Fountain";
    case Template::Fire: return "Fire";
    case Template::Smoke: return "Smoke";
    case Template::Sparks: return "Sparks";
    case Template::Rain: return "Rain";
    case Template::Snow: return "Snow";
    case Template::Magic: return "Magic";
    case Template::Explosion: return "Explosion";
    case Template::Fireflies: return "Fireflies";
    case Template::Count: break;
  }
  return "None";
}

const char* templateLabelJa(Template t) {
  switch (t) {
    case Template::None: return "（選ばない）";
    case Template::Fountain: return "噴水";
    case Template::Fire: return "炎";
    case Template::Smoke: return "煙";
    case Template::Sparks: return "火花";
    case Template::Rain: return "雨";
    case Template::Snow: return "雪";
    case Template::Magic: return "魔法の渦";
    case Template::Explosion: return "爆発";
    case Template::Fireflies: return "蛍";
    case Template::Count: break;
  }
  return "";
}

Template templateFromName(const std::string& name) {
  auto lower = [](std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
  };
  for (int i = 1; i < static_cast<int>(Template::Count); ++i) {
    const Template t = static_cast<Template>(i);
    if (lower(templateName(t)) == lower(name) || name == templateLabelJa(t)) return t;
  }
  return Template::None;
}

void applyTemplate(Node& e, Template t) {
  if (t == Template::None || t == Template::Count || !isEmitter(e)) return;
  const bool flat = is2D(e);
  const float u = flat ? kPixelsPerMeter : 1.0f;  // lengths
  const float up = flat ? -1.0f : 1.0f;           // which way is up
  // every module property back to its default, then the template's own values
  for (const PropertyInfo* p : ClassDB::instance().properties(e.type())) {
    const std::string& g = p->group;
    if (g == kGroupEmitter || g == kGroupSpawn || g == kGroupUpdate || g == kGroupRender) e.reset(p->name);
  }
  auto len = [&](float meters) { return meters * u; };
  auto vec = [&](float x, float y, float z) { return glm::vec3{x * u, y * u * up, z * u}; };
  auto dir = [&](float x, float y, float z) { return glm::vec3{x, y * up, z}; };
  auto speed = [&](float a, float b) {
    e.set("speed_min", len(a));
    e.set("speed_max", len(b));
  };
  auto life = [&](float a, float b) {
    e.set("lifetime_min", a);
    e.set("lifetime_max", b);
  };
  auto size = [&](float a, float b) {
    e.set("size_min", len(a));
    e.set("size_max", len(b));
  };
  auto colors = [&](glm::vec4 a, glm::vec4 b, glm::vec4 c) {
    e.set("color_start", a);
    e.set("color_middle", b);
    e.set("color_end", c);
  };
  auto ground = [&](float bounce, float friction) {
    if (flat) return;  // a 2D scene has no ground of its own: set "collision" by hand where the floor is
    e.set("collision", 1);
    e.set("bounce", bounce);
    e.set("friction", friction);
  };
  switch (t) {
    case Template::Fountain:
      e.set("spawn_rate", 400.0f);
      e.set("shape", 3);
      e.set("shape_size", glm::vec3{len(0.05f)});
      e.set("direction", dir(0, 1, 0));
      e.set("spread_degrees", 12.0f);
      speed(5.0f, 6.5f);
      life(1.6f, 2.2f);
      size(0.06f, 0.10f);
      e.set("gravity", vec(0, -9.8f, 0));
      e.set("drag", 0.1f);
      ground(0.25f, 0.4f);
      colors({0.55f, 0.85f, 1.0f, 1.0f}, {0.30f, 0.60f, 1.0f, 0.9f}, {0.20f, 0.40f, 1.0f, 0.0f});
      e.set("emissive", 1.6f);
      e.set("stretch", 0.02f);
      break;
    case Template::Fire:
      e.set("spawn_rate", 180.0f);
      e.set("shape", 3);
      e.set("shape_size", glm::vec3{len(0.25f)});
      e.set("direction", dir(0, 1, 0));
      e.set("spread_degrees", 10.0f);
      speed(0.8f, 1.8f);
      life(0.5f, 1.0f);
      size(0.35f, 0.60f);
      e.set("gravity", vec(0, 1.5f, 0));
      e.set("drag", 0.6f);
      e.set("turbulence", len(2.0f));
      e.set("turbulence_frequency", 1.5f / u);
      e.set("turbulence_speed", 1.2f);
      e.set("random_rotation_degrees", 180.0f);
      e.set("spin_min", -40.0f);
      e.set("spin_max", 40.0f);
      // thin layers that add up: yellow-white where many overlap (the core), orange at the edges
      colors({1.0f, 0.72f, 0.28f, 0.30f}, {1.0f, 0.36f, 0.07f, 0.24f}, {0.45f, 0.08f, 0.02f, 0.0f});
      e.set("color_middle_position", 0.35f);
      e.set("scale_end", 0.3f);
      e.set("emissive", 1.3f);
      break;
    case Template::Smoke:
      e.set("spawn_rate", 30.0f);
      e.set("shape", 3);
      e.set("shape_size", glm::vec3{len(0.2f)});
      e.set("direction", dir(0, 1, 0));
      e.set("spread_degrees", 22.0f);
      speed(0.5f, 1.0f);
      life(2.5f, 4.0f);
      size(0.5f, 0.9f);
      e.set("gravity", vec(0, 0.4f, 0));
      e.set("drag", 0.4f);
      e.set("turbulence", len(0.5f));
      e.set("turbulence_frequency", 1.6f / u);
      e.set("random_rotation_degrees", 180.0f);
      e.set("spin_min", -25.0f);
      e.set("spin_max", 25.0f);
      e.set("sprite", 3);
      e.set("blend", 1);
      colors({0.25f, 0.25f, 0.25f, 0.0f}, {0.35f, 0.35f, 0.35f, 0.45f}, {0.50f, 0.50f, 0.50f, 0.0f});
      e.set("color_middle_position", 0.2f);
      e.set("scale_start", 0.6f);
      e.set("scale_end", 2.2f);
      e.set("emissive", 1.0f);
      break;
    case Template::Sparks:
      e.set("spawn_rate", 80.0f);
      e.set("direction", dir(0, 1, 0));
      e.set("spread_degrees", 60.0f);
      speed(4.0f, 9.0f);
      life(0.4f, 1.1f);
      size(0.03f, 0.06f);
      e.set("gravity", vec(0, -9.8f, 0));
      e.set("drag", 0.8f);
      ground(0.45f, 0.3f);
      e.set("sprite", 2);
      e.set("stretch", 0.05f);
      colors({1.0f, 0.90f, 0.60f, 1.0f}, {1.0f, 0.50f, 0.10f, 1.0f}, {0.8f, 0.10f, 0.0f, 0.0f});
      e.set("emissive", 3.0f);
      break;
    case Template::Rain:
      e.set("spawn_rate", 1500.0f);
      e.set("shape", 2);
      e.set("shape_size", flat ? glm::vec3{640.0f, 4.0f, 0.0f} : glm::vec3{8.0f, 0.1f, 8.0f});
      e.set("direction", dir(0, -1, 0));
      e.set("spread_degrees", 2.0f);
      speed(14.0f, 18.0f);
      life(0.6f, 0.8f);
      size(0.03f, 0.04f);
      e.set("gravity", vec(0, -4.0f, 0));
      e.set("sprite", 2);
      e.set("stretch", 0.035f);
      colors({0.70f, 0.80f, 1.0f, 0.45f}, {0.70f, 0.80f, 1.0f, 0.45f}, {0.70f, 0.80f, 1.0f, 0.30f});
      e.set("emissive", 1.0f);
      ground(0.0f, 1.0f);
      break;
    case Template::Snow:
      e.set("spawn_rate", 250.0f);
      e.set("shape", 2);
      e.set("shape_size", flat ? glm::vec3{640.0f, 4.0f, 0.0f} : glm::vec3{8.0f, 0.1f, 8.0f});
      e.set("direction", dir(0, -1, 0));
      e.set("spread_degrees", 25.0f);
      speed(0.8f, 1.6f);
      life(5.0f, 7.0f);
      size(0.04f, 0.09f);
      e.set("gravity", vec(0, -0.3f, 0));
      e.set("drag", 0.2f);
      e.set("turbulence", len(0.9f));
      e.set("turbulence_frequency", 0.5f / u);
      e.set("blend", 1);
      colors({1.0f, 1.0f, 1.0f, 0.9f}, {1.0f, 1.0f, 1.0f, 0.9f}, {1.0f, 1.0f, 1.0f, 0.0f});
      e.set("color_middle_position", 0.8f);
      e.set("emissive", 1.0f);
      ground(0.0f, 1.0f);
      break;
    case Template::Magic:
      e.set("spawn_rate", 300.0f);
      e.set("shape", 3);
      e.set("shape_size", glm::vec3{len(0.8f)});
      e.set("ring_inner", 0.9f);
      e.set("direction", dir(0, 1, 0));
      e.set("spread_degrees", 5.0f);
      speed(0.3f, 0.8f);
      life(1.5f, 2.5f);
      size(0.05f, 0.12f);
      e.set("gravity", vec(0, 0.6f, 0));
      e.set("vortex", 6.0f);
      e.set("attraction", len(1.5f));
      e.set("turbulence", len(0.6f));
      e.set("spin_min", -180.0f);
      e.set("spin_max", 180.0f);
      e.set("sprite", 4);
      colors({0.60f, 0.40f, 1.0f, 1.0f}, {0.30f, 0.90f, 1.0f, 1.0f}, {1.0f, 0.60f, 1.0f, 0.0f});
      e.set("emissive", 2.5f);
      break;
    case Template::Explosion:
      e.set("spawn_rate", 0.0f);
      e.set("burst_count", 500);
      e.set("shape", 1);
      e.set("shape_size", glm::vec3{len(0.2f)});
      e.set("spread_degrees", 180.0f);
      speed(0.0f, 2.0f);
      e.set("radial_speed", len(7.0f));
      life(0.5f, 1.2f);
      size(0.15f, 0.5f);
      e.set("gravity", vec(0, -2.0f, 0));
      e.set("drag", 2.5f);
      colors({1.0f, 0.85f, 0.55f, 0.55f}, {1.0f, 0.42f, 0.08f, 0.40f}, {0.3f, 0.05f, 0.0f, 0.0f});
      e.set("color_middle_position", 0.3f);
      e.set("scale_end", 0.2f);
      e.set("emissive", 1.6f);
      break;
    case Template::Fireflies:
      e.set("spawn_rate", 12.0f);
      e.set("shape", 2);
      e.set("shape_size", flat ? glm::vec3{256.0f, 96.0f, 0.0f} : glm::vec3{4.0f, 1.5f, 4.0f});
      e.set("spread_degrees", 180.0f);
      speed(0.1f, 0.4f);
      life(4.0f, 7.0f);
      size(0.05f, 0.09f);
      e.set("gravity", glm::vec3{0.0f});
      e.set("turbulence", len(1.2f));
      e.set("turbulence_frequency", 0.4f / u);
      colors({0.80f, 1.0f, 0.30f, 0.0f}, {0.80f, 1.0f, 0.30f, 1.0f}, {0.80f, 1.0f, 0.30f, 0.0f});
      e.set("emissive", 2.0f);
      break;
    case Template::None:
    case Template::Count: break;
  }
  // Remember which template it was. (Setting the property runs this function once more through
  // its onChanged; that pass finds the property already set and stops here.)
  if (e.getInt("template") != static_cast<int>(t)) e.set("template", static_cast<int>(t));
}

nodes::Node* createEffect(nodes::SceneTree& tree, Node* parent, Template t, bool make2D) {
  registerModule();
  if (t == Template::None || t == Template::Count) t = Template::Fountain;
  const char* systemClass = make2D ? "ParticleSystem2D" : "ParticleSystem3D";
  const char* emitterClass = make2D ? "ParticleEmitter2D" : "ParticleEmitter3D";
  Node* system = tree.create(systemClass, parent, templateName(t));
  if (!system) return nullptr;
  const float u = make2D ? kPixelsPerMeter : 1.0f, up = make2D ? -1.0f : 1.0f;
  auto emitter = [&](const char* name, Template what) {
    Node* e = tree.create(emitterClass, system, name);
    if (e) applyTemplate(*e, what);
    return e;
  };
  auto raise = [&](Node* e, float meters) {
    if (!e) return;
    if (make2D) e->set("position", glm::vec2{0.0f, meters * u * up});
    else e->set("position", glm::vec3{0.0f, meters, 0.0f});
  };
  switch (t) {
    case Template::Fire: {
      emitter("Flames", Template::Fire);
      Node* smoke = emitter("Smoke", Template::Smoke);
      raise(smoke, 0.7f);
      if (smoke) smoke->set("spawn_rate", 14.0f);
      if (Node* sparks = emitter("Sparks", Template::Sparks)) {
        sparks->set("spawn_rate", 12.0f);
        sparks->set("speed_min", 1.5f * u);
        sparks->set("speed_max", 3.5f * u);
        sparks->set("spread_degrees", 25.0f);
        sparks->set("gravity", glm::vec3{0.0f, -2.0f * u * up, 0.0f});
        sparks->set("collision", 0);
      }
      break;
    }
    case Template::Explosion: {
      system->set("loop", false);
      system->set("duration", 0.2f);
      emitter("Flash", Template::Explosion);
      if (Node* sparks = emitter("Sparks", Template::Sparks)) {
        sparks->set("spawn_rate", 0.0f);
        sparks->set("burst_count", 160);
        sparks->set("spread_degrees", 180.0f);
        sparks->set("speed_min", 6.0f * u);
        sparks->set("speed_max", 14.0f * u);
      }
      if (Node* smoke = emitter("Smoke", Template::Smoke)) {
        smoke->set("spawn_rate", 0.0f);
        smoke->set("burst_count", 40);
        smoke->set("spread_degrees", 180.0f);
        smoke->set("radial_speed", 1.5f * u);
        smoke->set("lifetime_min", 1.2f);
        smoke->set("lifetime_max", 2.2f);
      }
      break;
    }
    case Template::Rain:
    case Template::Snow: {
      system->set("prewarm", t == Template::Snow ? 4.0f : 1.0f);
      Node* e = emitter(t == Template::Rain ? "Drops" : "Flakes", t);
      raise(e, t == Template::Rain ? 9.0f : 6.0f);  // falls from above the system's place
      break;
    }
    default:
      emitter("Emitter", t);
      break;
  }
  return system;
}

// ---------------------------------------------------------------- classes

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("ParticleSystem3D")) return;

  ClassInfo sys3;
  sys3.name = "ParticleSystem3D";
  sys3.parent = "Node3D";
  sys3.labelJa = "パーティクルシステム";
  sys3.descriptionJa = "エフェクト（たくさんの粒）。子のエミッターが粒を出す。GPU で計算する（Niagara のシステムにあたる）";
  sys3.module = "particles";
  sys3.properties = systemProps();
  db.registerClass(sys3);

  ClassInfo em3;
  em3.name = "ParticleEmitter3D";
  em3.parent = "Node3D";
  em3.labelJa = "エミッター（粒を出す）";
  em3.descriptionJa = "パーティクルシステムの子に置く。出す量・生まれ方・動き・見た目を決める";
  em3.module = "particles";
  em3.properties = emitterProps(1.0f, 1.0f);
  db.registerClass(em3);

  ClassInfo sys2;
  sys2.name = "ParticleSystem2D";
  sys2.parent = "Node2D";
  sys2.labelJa = "パーティクルシステム（2D）";
  sys2.descriptionJa = "2D のエフェクト。子のエミッター（2D）が粒を出す。GPU で計算する";
  sys2.module = "particles";
  sys2.properties = systemProps();
  db.registerClass(sys2);

  ClassInfo em2;
  em2.name = "ParticleEmitter2D";
  em2.parent = "Node2D";
  em2.labelJa = "エミッター（2D）";
  em2.descriptionJa = "パーティクルシステム（2D）の子に置く。長さはピクセル";
  em2.module = "particles";
  em2.properties = emitterProps(kPixelsPerMeter, -1.0f);
  db.registerClass(em2);
}

bool isSystem(const Node& n) { return n.type() == "ParticleSystem3D" || n.type() == "ParticleSystem2D"; }
bool isEmitter(const Node& n) { return n.type() == "ParticleEmitter3D" || n.type() == "ParticleEmitter2D"; }
bool is2D(const Node& n) { return n.type() == "ParticleSystem2D" || n.type() == "ParticleEmitter2D"; }

// ---------------------------------------------------------------- one emitter

float maxLifetime(const Node& e) { return std::max(e.getFloat("lifetime_min"), e.getFloat("lifetime_max")); }

std::uint32_t capacityOf(const Node& e) {
  const int fixed = e.getInt("max_particles");
  if (fixed > 0) return static_cast<std::uint32_t>(std::clamp(fixed, 16, 2000000));
  // enough for everything alive at once, with some room
  const float alive = e.getFloat("spawn_rate") * maxLifetime(e) * 1.15f;
  const float interval = e.getFloat("burst_interval");
  const float bursts = static_cast<float>(e.getInt("burst_count")) * (interval > 0.0f ? std::ceil(maxLifetime(e) / interval) + 1.0f : 1.0f);
  const float want = alive + bursts + 16.0f;
  return static_cast<std::uint32_t>(std::clamp(want, 64.0f, 1000000.0f));
}

SpawnPlan advanceEmitter(EmitterState& s, const Node& e, float dt, bool emitting) {
  SpawnPlan plan;
  plan.first = s.cursor;
  if (s.capacity == 0) return plan;
  std::uint32_t count = 0;
  if (emitting && dt > 0.0f) {
    s.spawnDebt += e.getFloat("spawn_rate") * dt;
    const float whole = std::floor(s.spawnDebt);
    s.spawnDebt -= whole;
    count += static_cast<std::uint32_t>(whole);
    const int burst = e.getInt("burst_count");
    if (burst > 0) {
      const float interval = e.getFloat("burst_interval");
      if (!s.burstDone) {
        count += static_cast<std::uint32_t>(burst);
        s.burstDone = true;
        s.burstTimer = interval;
      } else if (interval > 0.0f) {
        s.burstTimer -= dt;
        while (s.burstTimer <= 0.0f) {
          count += static_cast<std::uint32_t>(burst);
          s.burstTimer += interval;
        }
      }
    }
  }
  count = std::min(count, s.capacity);  // never more than there are slots
  plan.count = count;
  s.cursor = (s.cursor + count) % s.capacity;
  s.time += dt;
  ++s.step;
  return plan;
}

render::ParticleSimParams simParams(const Node& e, const EmitterState& state, const SpawnPlan& plan, float dt) {
  render::ParticleSimParams p;
  const bool flat = is2D(e);
  const bool local = e.getBool("local_space");
  const glm::mat4 world = emitterMatrix(e);
  p.dt = dt;
  p.time = state.time;
  p.seed = state.step * 7919U + 17U;
  p.spawnFirst = plan.first;
  p.spawnCount = plan.count;
  p.capacity = state.capacity;
  p.emitter = local ? glm::mat4{1.0f} : world;
  p.planar = flat;
  p.shape = static_cast<render::ParticleShape>(std::clamp(e.getInt("shape"), 0, 4));
  p.shapeSize = e.getVec3("shape_size");
  p.ringInner = e.getFloat("ring_inner");
  p.direction = e.getVec3("direction");
  p.spread = glm::radians(e.getFloat("spread_degrees"));
  p.speed = {e.getFloat("speed_min"), e.getFloat("speed_max")};
  p.radialSpeed = e.getFloat("radial_speed");
  p.life = {e.getFloat("lifetime_min"), e.getFloat("lifetime_max")};
  p.size = {e.getFloat("size_min"), e.getFloat("size_max")};
  p.randomRotation = glm::radians(e.getFloat("random_rotation_degrees"));
  p.spin = {glm::radians(e.getFloat("spin_min")), glm::radians(e.getFloat("spin_max"))};
  p.acceleration = e.getVec3("gravity");
  p.drag = e.getFloat("drag");
  p.noiseStrength = e.getFloat("turbulence");
  p.noiseFrequency = e.getFloat("turbulence_frequency");
  p.noiseSpeed = e.getFloat("turbulence_speed");
  p.center = local ? glm::vec3{0.0f} : glm::vec3(world[3]);
  // the vortex turns around the emitter's up axis (2D: around the axis out of the screen)
  p.vortexAxis = flat ? glm::vec3{0.0f, 0.0f, 1.0f} : (local ? glm::vec3{0.0f, 1.0f, 0.0f} : glm::normalize(glm::vec3(world[1]) + glm::vec3{0.0f, 1e-6f, 0.0f}));
  p.vortex = e.getFloat("vortex");
  p.attraction = e.getFloat("attraction");
  const int collision = e.getInt("collision");
  p.collision = collision == 1 ? render::ParticleCollision::Ground
                : collision == 2 && !flat ? render::ParticleCollision::SceneDepth
                                          : render::ParticleCollision::None;
  p.groundHeight = e.getFloat("collision_height");
  p.bounce = e.getFloat("bounce");
  p.friction = e.getFloat("friction");
  p.up = flat ? -1.0f : 1.0f;
  return p;
}

render::ParticleDrawParams drawParams(const Node& e) {
  render::ParticleDrawParams d;
  d.transform = e.getBool("local_space") ? emitterMatrix(e) : glm::mat4{1.0f};
  d.blend = e.getInt("blend") == 1 ? render::ParticleBlend::Alpha : render::ParticleBlend::Additive;
  d.sprite = static_cast<render::ParticleSprite>(std::clamp(e.getInt("sprite"), 0, 7));
  const glm::vec4 a = e.getColor("color_start"), b = e.getColor("color_middle"), c = e.getColor("color_end");
  const float mid = std::clamp(e.getFloat("color_middle_position"), 0.02f, 0.98f);
  const float s0 = e.getFloat("scale_start"), s1 = e.getFloat("scale_end");
  for (int i = 0; i < 8; ++i) {
    const float t = static_cast<float>(i) / 7.0f;
    d.colorOverLife[static_cast<std::size_t>(i)] = t < mid ? glm::mix(a, b, smooth(0.0f, mid, t)) : glm::mix(b, c, smooth(mid, 1.0f, t));
    d.sizeOverLife[static_cast<std::size_t>(i)] = s0 + (s1 - s0) * t;
  }
  d.emissive = e.getFloat("emissive");
  d.stretch = e.getFloat("stretch");
  d.canvas = is2D(e);
  return d;
}

// ---------------------------------------------------------------- all systems of a scene

ParticleSystems::ParticleSystems(render::Renderer& renderer) : renderer_(renderer) {}

ParticleSystems::~ParticleSystems() { clear(); }

void ParticleSystems::clear() {
  for (auto& [id, e] : emitters_) renderer_.destroyParticleBuffer(e.buffer);
  emitters_.clear();
  systems_.clear();
}

void ParticleSystems::start() {
  clear();
  playMode_ = true;
}

std::uint32_t ParticleSystems::texture(const std::string& path) {
  if (path.empty()) return 0;
  if (auto it = textures_.find(path); it != textures_.end()) return it->second;
  std::uint32_t id = 0;
  int w = 0, h = 0;
  std::vector<std::uint8_t> rgba;
  const bool absolute = path.size() > 1 && (path[1] == ':' || path[0] == '/' || path[0] == '\\');
  const std::string full = absolute || projectDir_.empty() ? path : projectDir_ + "/" + path;
  if (loadImage(full, w, h, rgba) && w > 0 && h > 0) {
    render::TextureDesc desc;
    desc.width = w;
    desc.height = h;
    desc.rgba = rgba.data();
    desc.pixelated = false;
    id = renderer_.createTexture(desc).id;
  }
  textures_[path] = id;  // a picture that cannot be read is remembered too (drawn white)
  return id;
}

void ParticleSystems::step(const Node& system, const Node& emitter, Emitter& e, float dt, bool emitting) {
  (void)system;
  const SpawnPlan plan = advanceEmitter(e.state, emitter, dt, emitting && emitter.getBool("emitting"));
  renderer_.simulateParticles(e.buffer, simParams(emitter, e.state, plan, dt));
}

void ParticleSystems::update(const nodes::SceneTree& tree, float dt, bool preview) {
  if (preview && playMode_) {  // back from play to the editor: the preview starts fresh
    clear();
    playMode_ = false;
  }
  dt = std::clamp(dt, 0.0f, 1.0f / 15.0f);  // a long frame does not throw everything across the scene
  std::unordered_set<nodes::NodeId> seenEmitters, seenSystems;
  for (const Node* s : tree.all()) {
    if (!isSystem(*s) || !nodes::isVisibleInTree(*s)) continue;
    seenSystems.insert(s->id());
    auto found = systems_.find(s->id());
    if (found == systems_.end()) {
      System fresh;
      fresh.playing = preview ? s->getBool("preview_in_editor") : s->getBool("autoplay");
      found = systems_.emplace(s->id(), fresh).first;
    }
    System& sys = found->second;
    if (preview) sys.playing = s->getBool("preview_in_editor");
    const float scaled = dt * std::max(0.0f, s->getFloat("time_scale"));
    const bool loop = s->getBool("loop");
    const float duration = s->getFloat("duration");

    // the system's emitters (direct children)
    std::vector<const Node*> children;
    float longest = 0.0f;
    for (const auto& c : s->children()) {
      if (!isEmitter(*c) || is2D(*c) != is2D(*s) || !nodes::isVisibleInTree(*c)) continue;
      children.push_back(c.get());
      longest = std::max(longest, maxLifetime(*c));
    }
    // in the editor a one-shot effect plays again after it has faded, so it can be looked at
    if (preview && sys.playing && !loop && duration > 0.0f && sys.time > duration + longest + 0.75f) {
      sys.time = 0.0f;
      sys.fresh = true;
      for (const Node* c : children) {
        if (auto it = emitters_.find(c->id()); it != emitters_.end()) {
          renderer_.resetParticles(it->second.buffer);
          it->second.state = EmitterState{};
          it->second.state.capacity = capacityOf(*c);
        }
      }
    }
    for (const Node* c : children) {
      seenEmitters.insert(c->id());
      Emitter& e = emitters_[c->id()];
      const std::uint32_t capacity = capacityOf(*c);
      if (!e.buffer.valid() || e.state.capacity != capacity) {
        if (e.buffer.valid()) renderer_.destroyParticleBuffer(e.buffer);
        e.buffer = renderer_.createParticleBuffer(capacity);
        e.state = EmitterState{};
        e.state.capacity = capacity;
        e.system = s->id();
      }
    }
    if (!sys.playing) continue;
    if (sys.fresh) {
      // run ahead so the effect is already spread out when it is first seen
      sys.fresh = false;
      const float warm = std::min(s->getFloat("prewarm"), 30.0f);
      for (float done = 0.0f; done < warm; done += 1.0f / 30.0f) {
        for (const Node* c : children) step(*s, *c, emitters_[c->id()], 1.0f / 30.0f, true);
      }
    }
    sys.time += scaled;
    const bool emitting = loop || duration <= 0.0f || sys.time <= duration;
    for (const Node* c : children) step(*s, *c, emitters_[c->id()], scaled, emitting);
  }
  // emitters and systems that are gone
  for (auto it = emitters_.begin(); it != emitters_.end();) {
    if (seenEmitters.count(it->first)) {
      ++it;
      continue;
    }
    renderer_.destroyParticleBuffer(it->second.buffer);
    it = emitters_.erase(it);
  }
  for (auto it = systems_.begin(); it != systems_.end();) it = seenSystems.count(it->first) ? std::next(it) : systems_.erase(it);
}

void ParticleSystems::draw3D(const nodes::SceneTree& tree) {
  for (const auto& [id, e] : emitters_) {
    const Node* n = tree.find(id);
    if (!n || is2D(*n) || !e.buffer.valid()) continue;
    render::ParticleDrawParams d = drawParams(*n);
    if (d.sprite == render::ParticleSprite::Texture) d.texture = texture(n->getString("texture"));
    renderer_.submitParticles(e.buffer, d);
  }
}

void ParticleSystems::draw2D(const nodes::SceneTree& tree, const glm::mat3& canvasToFramebuffer, bool front) {
  for (const auto& [id, e] : emitters_) {
    const Node* n = tree.find(id);
    if (!n || !is2D(*n) || !e.buffer.valid() || n->getBool("draw_in_front") != front) continue;
    render::ParticleDrawParams d = drawParams(*n);
    d.canvasToFramebuffer = canvasToFramebuffer;
    if (d.sprite == render::ParticleSprite::Texture) d.texture = texture(n->getString("texture"));
    renderer_.submitParticles(e.buffer, d);
  }
}

bool ParticleSystems::restart(const nodes::SceneTree& tree, nodes::NodeId system) {
  const Node* s = tree.find(system);
  if (!s || !isSystem(*s)) return false;
  System& sys = systems_[system];
  sys.time = 0.0f;
  sys.playing = true;
  sys.fresh = true;
  for (auto& [id, e] : emitters_) {
    if (e.system != system) continue;
    renderer_.resetParticles(e.buffer);
    const std::uint32_t capacity = e.state.capacity;
    e.state = EmitterState{};
    e.state.capacity = capacity;
  }
  return true;
}

void ParticleSystems::setPlaying(nodes::NodeId system, bool playing) {
  auto it = systems_.find(system);
  if (it != systems_.end()) it->second.playing = playing;
}

std::vector<render::ParticleState> ParticleSystems::readback(nodes::NodeId emitter) {
  auto it = emitters_.find(emitter);
  if (it == emitters_.end()) return {};
  return renderer_.readParticles(it->second.buffer);
}

int ParticleSystems::aliveCount(nodes::NodeId emitter) {
  int alive = 0;
  for (const render::ParticleState& p : readback(emitter)) alive += p.alive() ? 1 : 0;
  return alive;
}

std::string selfCheck(render::Renderer& renderer) {
  for (const bool planar : {false, true}) {
    const std::uint32_t capacity = 512;
    const render::ParticleBufferHandle buffer = renderer.createParticleBuffer(capacity);
    if (!buffer.valid()) return "GPU パーティクルが使えません（バッファーを作れない）";
    std::vector<render::ParticleState> cpu(capacity);
    render::ParticleSimParams p;
    p.capacity = capacity;
    p.planar = planar;
    p.emitter = glm::mat4{1.0f};
    p.emitter[3] = glm::vec4(1.0f, 2.0f, planar ? 0.0f : -1.0f, 1.0f);
    p.shape = render::ParticleShape::Sphere;
    p.shapeSize = glm::vec3{0.3f};
    p.direction = {0.2f, 1.0f, 0.0f};
    p.spread = glm::radians(25.0f);
    p.speed = {2.0f, 4.0f};
    p.radialSpeed = 0.5f;
    p.life = {0.4f, 0.9f};
    p.size = {0.05f, 0.1f};
    p.randomRotation = 1.0f;
    p.spin = {-2.0f, 2.0f};
    p.acceleration = {0.0f, planar ? 6.0f : -6.0f, 0.0f};
    p.drag = 0.5f;
    p.noiseStrength = 0.6f;
    p.noiseFrequency = 0.7f;
    p.center = glm::vec3(p.emitter[3]);
    p.vortexAxis = planar ? glm::vec3{0, 0, 1} : glm::vec3{0, 1, 0};
    p.vortex = 1.5f;
    p.attraction = 0.8f;
    p.collision = render::ParticleCollision::Ground;
    p.groundHeight = planar ? 3.0f : 0.5f;
    p.up = planar ? -1.0f : 1.0f;
    std::uint32_t cursor = 0;
    for (std::uint32_t step = 0; step < 60; ++step) {
      p.dt = 1.0f / 60.0f;
      p.time = static_cast<float>(step) / 60.0f;
      p.seed = step * 7919U + 17U;
      p.spawnFirst = cursor;
      p.spawnCount = 6;
      cursor = (cursor + p.spawnCount) % capacity;
      renderer.simulateParticles(buffer, p);
      render::simulateParticlesCpu(cpu, p);
    }
    const std::vector<render::ParticleState> gpu = renderer.readParticles(buffer);
    renderer.destroyParticleBuffer(buffer);
    if (gpu.size() != cpu.size()) return "GPU から読み戻した数が違います";
    int alive = 0;
    float worst = 0.0f;
    for (std::size_t i = 0; i < cpu.size(); ++i) {
      if (gpu[i].alive() != cpu[i].alive() && std::abs(cpu[i].age - cpu[i].life) > 1e-3f)
        return "粒 " + std::to_string(i) + " の生き死にが GPU と CPU で違います";
      if (!cpu[i].alive()) continue;
      ++alive;
      worst = std::max(worst, glm::distance(gpu[i].position, cpu[i].position));
      if (std::abs(gpu[i].life - cpu[i].life) > 1e-3f) return "粒 " + std::to_string(i) + " の寿命が GPU と CPU で違います";
    }
    if (alive < 100) return "生きている粒が少なすぎます（" + std::to_string(alive) + " 個）";
    if (worst > 0.05f) return "位置が GPU と CPU で違います（最大 " + std::to_string(worst) + "）";
  }
  return {};
}

}  // namespace devibe::particles
