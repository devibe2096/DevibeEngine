// Console commands for the node tree (docs/background-dev.md):
//   tree                         the scene's nodes, indented
//   classes                      node classes that can be added
//   add 種類 [親] [名前]          add a node (parent = a path like Scene/Group; default: the root)
//   node パス                     select a node
//   set パス プロパティ 値...      change a property (vec3: 3 numbers, color: 4 numbers, bool: true/false)
//   get パス プロパティ            print a property
//   reparent パス 新しい親         move a node (its place in the world stays)
//   remove パス                   delete a node with its children
//   expect nodes N               fails when the tree does not have N nodes (tests)
//   expect prop パス プロパティ 値  fails when the value differs (tests)
//   rename パス 新しい名前         rename a node (sequences that move it follow)

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <sstream>

#include "console.h"
#include "devibe/platform/window.h"
#include "devibe/nodes/transform.h"
#include "devibe/nodes/canvas_items.h"
#include "editor.h"
#include "modules.h"

namespace devibe::app {

namespace {

std::string valueText(const nodes::Value& v) {
  std::ostringstream s;
  switch (nodes::typeOf(v)) {
    case nodes::ValueType::Bool: s << (std::get<bool>(v) ? "true" : "false"); break;
    case nodes::ValueType::Int: s << std::get<int>(v); break;
    case nodes::ValueType::Float: s << std::get<float>(v); break;
    case nodes::ValueType::String: s << std::get<std::string>(v); break;
    case nodes::ValueType::Vec2: { auto a = std::get<glm::vec2>(v); s << a.x << " " << a.y; break; }
    case nodes::ValueType::Vec3: { auto a = std::get<glm::vec3>(v); s << a.x << " " << a.y << " " << a.z; break; }
    case nodes::ValueType::Color: { auto a = std::get<glm::vec4>(v); s << a.x << " " << a.y << " " << a.z << " " << a.w; break; }
  }
  return s.str();
}

// Reads words a[first..] as a value of the property's kind (or a guess for unknown properties).
bool parseValue(const std::vector<std::string>& a, std::size_t first, const nodes::PropertyInfo* p, nodes::Value& out) {
  const std::size_t n = a.size() > first ? a.size() - first : 0;
  auto num = [&](std::size_t i, float& f) {
    char* end = nullptr;
    f = std::strtof(a[first + i].c_str(), &end);
    return end && *end == 0;
  };
  float f[4] = {};
  const nodes::ValueType type = p ? p->type : n == 1 ? nodes::ValueType::Float : n == 2 ? nodes::ValueType::Vec2
                                                   : n == 3 ? nodes::ValueType::Vec3 : nodes::ValueType::Color;
  switch (type) {
    case nodes::ValueType::Bool:
      if (n != 1) return false;
      out = a[first] == "true" || a[first] == "1" || a[first] == "on";
      return true;
    case nodes::ValueType::Int:
      if (n != 1 || !num(0, f[0])) {
        // an enum may be given by its name
        if (p && n == 1)
          for (std::size_t i = 0; i < p->enumNames.size(); ++i)
            if (p->enumNames[i] == a[first]) { out = static_cast<int>(i); return true; }
        return false;
      }
      out = static_cast<int>(f[0]);
      return true;
    case nodes::ValueType::Float:
      if (n != 1 || !num(0, f[0])) return false;
      out = f[0];
      return true;
    case nodes::ValueType::String: {
      std::string s;
      for (std::size_t i = first; i < a.size(); ++i) s += (i > first ? " " : "") + a[i];
      out = s;
      return true;
    }
    case nodes::ValueType::Vec2:
      if (n != 2 || !num(0, f[0]) || !num(1, f[1])) return false;
      out = glm::vec2{f[0], f[1]};
      return true;
    case nodes::ValueType::Vec3:
      if (n != 3 || !num(0, f[0]) || !num(1, f[1]) || !num(2, f[2])) return false;
      out = glm::vec3{f[0], f[1], f[2]};
      return true;
    case nodes::ValueType::Color:
      if (n != 4) return false;
      for (std::size_t i = 0; i < 4; ++i)
        if (!num(i, f[i])) return false;
      out = glm::vec4{f[0], f[1], f[2], f[3]};
      return true;
  }
  return false;
}

}  // namespace

bool Console::runNodeCommand(const std::vector<std::string>& a, bool& handled) {
  handled = true;
  const std::string& c = a[0];
  Editor& ed = ed_;
  auto fail = [&](const std::string& why) {
    print(why, 2);
    return false;
  };
  auto nodeAt = [&](const std::string& path) -> nodes::Node* { return ed.tree_.findByPath(path); };
  auto finish = [&] {
    ed.world_.push(ed.reg_, ed.assets_, ed.tree_);
    ed.commitEdit();
  };

  if (c == "tree") {
    std::function<void(const nodes::Node&, int)> show = [&](const nodes::Node& n, int depth) {
      print(std::string(static_cast<std::size_t>(depth) * 2, ' ') + n.name() + "  (" + n.type() + ")" +
            (n.id() == ed.selNode_ ? "  ← 選択中" : ""));
      for (const auto& k : n.children()) show(*k, depth + 1);
    };
    show(ed.tree_.root(), 0);
    return true;
  }
  if (c == "classes") {
    for (const nodes::ClassInfo* k : nodes::ClassDB::instance().classes())
      if (k->canCreate) print(k->name + "  " + k->labelJa + "  [" + k->module + "]");
    return true;
  }
  if (c == "add") {
    if (a.size() < 2) return fail("使い方: add 種類 [親のパス] [名前]");
    nodes::Node* parent = a.size() >= 3 ? nodeAt(a[2]) : &ed.tree_.root();
    if (!parent) return fail("親が見つかりません: " + a[2]);
    const nodes::ClassInfo* k = nodes::ClassDB::instance().find(a[1]);
    if (!k || !k->canCreate) return fail("その種類のノードは作れません: " + a[1] + "（classes で一覧）");
    nodes::Node* n = ed.tree_.create(a[1], parent, a.size() >= 4 ? a[3] : std::string{});
    if (!n) return fail("作れませんでした");
    ed.initNewNode(*n);
    ed.selectNode(n->id());
    finish();
    print("足しました: " + n->path());
    return true;
  }
  if (c == "node") {
    if (a.size() < 2) return fail("使い方: node パス");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    ed.selectNode(n->id());
    print("選びました: " + n->path() + " (" + n->type() + ")");
    return true;
  }
  if (c == "set") {
    if (a.size() < 4) return fail("使い方: set パス プロパティ 値...");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    const nodes::PropertyInfo* p = nodes::ClassDB::instance().property(n->type(), a[2]);
    nodes::Value v;
    if (!parseValue(a, 3, p, v)) return fail("値の形が違います（" + std::string(p ? nodes::valueTypeName(p->type) : "?") + "）");
    n->set(a[2], v);
    finish();
    print(n->path() + "." + a[2] + " = " + valueText(n->get(a[2])));
    return true;
  }
  if (c == "get") {
    if (a.size() < 3) return fail("使い方: get パス プロパティ");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    print(n->path() + "." + a[2] + " = " + valueText(n->get(a[2])));
    return true;
  }
  if (c == "reparent") {
    if (a.size() < 3) return fail("使い方: reparent パス 新しい親のパス");
    nodes::Node* n = nodeAt(a[1]);
    nodes::Node* p = nodeAt(a[2]);
    if (!n || !p) return fail("見つかりません");
    const glm::mat4 world = nodes::globalTransform3D(*n);
    const std::string before = n->path();
    if (!ed.tree_.reparent(n->id(), p->id())) return fail("そこへは動かせません（自分の子の下など）");
    if (n->family() == nodes::Family::Spatial3D) nodes::setGlobalTransform3D(*n, world);
    ed.nodePathChanged(before, *n);
    finish();
    print("動かしました: " + n->path());
    return true;
  }
  if (c == "rename") {
    if (a.size() < 3) return fail("使い方: rename パス 新しい名前");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    const std::string before = n->path();
    if (!ed.tree_.rename(n->id(), a[2])) return fail("その名前にはできません");
    ed.nodePathChanged(before, *n);
    finish();
    print("名前を変えました: " + n->path());
    return true;
  }
  if (c == "remove") {
    if (a.size() < 2) return fail("使い方: remove パス");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    const std::size_t before = ed.tree_.size();
    ed.deleteNode(n->id());
    if (ed.tree_.size() == before) return fail("消せませんでした（根・プレイヤーは消せません）");
    print("消しました");
    return true;
  }
  if (c == "expect" && a.size() >= 3 && a[1] == "nodes") {
    const int want = std::atoi(a[2].c_str());
    const int have = static_cast<int>(ed.tree_.size());
    if (have != want) return fail("ノードの数が違います: " + std::to_string(have) + "（期待 " + a[2] + "）");
    print("OK: ノードは " + std::to_string(have) + " 個");
    return true;
  }
  if (c == "expect" && a.size() >= 5 && a[1] == "prop") {
    nodes::Node* n = nodeAt(a[2]);
    if (!n) return fail("見つかりません: " + a[2]);
    const nodes::PropertyInfo* p = nodes::ClassDB::instance().property(n->type(), a[3]);
    nodes::Value want;
    if (!parseValue(a, 4, p, want)) return fail("値の形が違います");
    const nodes::Value have = n->get(a[3]);
    bool same = have == want;
    if (!same && nodes::typeOf(have) == nodes::typeOf(want)) {  // numbers: allow tiny float noise
      const std::string h = valueText(have), w = valueText(want);
      std::istringstream hs(h), ws(w);
      same = true;
      for (float x, y; ws >> y;) same = same && (hs >> x) && std::abs(x - y) < 1e-3f;
    }
    if (!same) return fail(n->path() + "." + a[3] + " = " + valueText(have) + "（期待 " + valueText(want) + "）");
    print("OK: " + n->path() + "." + a[3] + " = " + valueText(have));
    return true;
  }
  // State trees (statetree module): st = every tree, its active states and parameters;
  // st event パス 名前 = send an event in play; expect state パス 状態名 = fails unless that state is active.
  if (c == "st" || (c == "expect" && a.size() >= 4 && a[1] == "state")) {
    if (!sandbox_modules::stateTreeAvailable()) return fail("statetree モジュールが入っていません");
    if (c == "st" && a.size() >= 4 && a[1] == "event") {
      nodes::Node* n = nodeAt(a[2]);
      if (!n || !n->isA("StateTree")) return fail("ステートツリーではありません: " + a[2]);
      if (!sandbox_modules::stateTreeSend(n->id(), a[3])) return fail("動いていないので送れません（プレイ中・自分で動くツリーだけ）");
      print("イベントを送りました: " + a[3]);
      return true;
    }
    if (c == "expect") {
      nodes::Node* n = nodeAt(a[2]);
      if (!n || !n->isA("StateTree")) return fail("ステートツリーではありません: " + a[2]);
      sandbox_modules::StateTreeView v;
      if (!sandbox_modules::stateTreeView(ed.tree_, n->id(), v) || !v.playing) return fail(n->path() + " は動いていません");
      const std::string path = "/" + v.activeText + "/";
      if (path.find("/" + a[3] + "/") == std::string::npos) return fail(n->path() + " の状態は " + v.activeText + "（期待 " + a[3] + "）");
      print("OK: " + n->path() + " は " + v.activeText);
      return true;
    }
    int count = 0;
    for (nodes::Node* n : ed.tree_.all()) {
      if (!n->isA("StateTree")) continue;
      ++count;
      sandbox_modules::StateTreeView v;
      sandbox_modules::stateTreeView(ed.tree_, n->id(), v);
      std::string line = n->path() + ": ";
      if (v.playing) {
        std::ostringstream t;
        t << v.status << " / " << (v.activeText.empty() ? "（状態なし）" : v.activeText) << " / 切り替え " << v.transitions << " 回";
        line += t.str();
      } else {
        line += "編集中";
      }
      print(line);
      std::string params;
      for (const auto& [name, value] : v.params) params += (params.empty() ? "" : ", ") + name + "=" + valueText(nodes::Value{value});
      if (!params.empty()) print("  パラメーター: " + params);
      for (const std::string& p : v.problems) print("  ! " + p);
    }
    if (count == 0) print("ステートツリーはありません");
    return true;
  }
  if (c == "modules") {
    std::string list;
    for (const std::string& m : sandbox_modules::enabledNames()) list += (list.empty() ? "" : ", ") + m;
    print("入っているモジュール: " + (list.empty() ? std::string("（なし）") : list));
    return true;
  }
  if (c == "view") {
    if (a.size() < 2 || (a[1] != "2d" && a[1] != "3d")) return fail("使い方: view 2d / view 3d");
    ed.setView2D(a[1] == "2d");
    print(a[1] == "2d" ? "2D ビュー" : "3D ビュー");
    return true;
  }
  // The rectangle of a UI control (canvas units, after layout for the game screen 1280x720).
  if (c == "rect" || (c == "expect" && a.size() >= 7 && a[1] == "rect")) {
    const bool expect = c == "expect";
    const std::string& path = expect ? a[2] : (a.size() >= 2 ? a[1] : std::string{});
    nodes::Node* n = nodeAt(path);
    if (!n) return fail("見つかりません: " + path);
    nodes::CanvasItems& items = nodes::CanvasItems::instance();
    items.layout(ed.tree_, nodes::kBaseViewport, &ed.uiFont_);
    auto it = items.controlRects.find(n->id());
    if (it == items.controlRects.end()) return fail(path + " は UI の部品ではありません");
    const nodes::CanvasRect r = it->second;
    std::ostringstream text;
    text << r.pos.x << " " << r.pos.y << " " << r.size.x << " " << r.size.y;
    if (expect) {
      const float want[4] = {std::strtof(a[3].c_str(), nullptr), std::strtof(a[4].c_str(), nullptr),
                             std::strtof(a[5].c_str(), nullptr), std::strtof(a[6].c_str(), nullptr)};
      const float have[4] = {r.pos.x, r.pos.y, r.size.x, r.size.y};
      for (int i = 0; i < 4; ++i)
        if (std::abs(want[i] - have[i]) > 0.5f) return fail(path + " の四角が違います: " + text.str());
      print("OK: " + path + " の四角 = " + text.str());
    } else {
      print(path + " の四角（左上 x y・幅・高さ）= " + text.str());
    }
    return true;
  }
  // Clicks a UI control in play like the mouse would (press and release in its middle).
  if (c == "uiclick") {
    if (a.size() < 2) return fail("使い方: uiclick パス（プレイ中）");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    nodes::CanvasItems& items = nodes::CanvasItems::instance();
    items.layout(ed.tree_, nodes::kBaseViewport, &ed.uiFont_);
    auto it = items.controlRects.find(n->id());
    if (it == items.controlRects.end()) return fail(a[1] + " は UI の部品ではありません");
    sandbox_modules::Pointer p;
    p.position = it->second.pos + it->second.size * 0.5f;
    p.down = p.pressed = true;
    sandbox_modules::uiPointer(ed.tree_, p);
    p.down = p.pressed = false;
    p.released = true;
    const auto clicked = sandbox_modules::uiPointer(ed.tree_, p);
    if (clicked.empty()) return fail(a[1] + " は押せませんでした（隠れている・使えない・ボタンでない）");
    for (const std::string& name : clicked) print("押されました: " + name);
    return true;
  }
  if (c == "sound") {
    if (a.size() < 2) return fail("使い方: sound パス（音のノードを鳴らす）");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    if (!sandbox_modules::audioPlay(ed.tree_, n->id())) {
      const std::string why = sandbox_modules::audioError();
      return fail("鳴らせませんでした" + (why.empty() ? std::string("（audio モジュールがない・音のノードでない）") : "（" + why + "）"));
    }
    print("鳴らしました: " + n->path());
    return true;
  }
  // expect near パス X Y Z 距離: the node is within that distance of the point (2D nodes: X Y, Z is not used)
  if (c == "expect" && a.size() >= 7 && a[1] == "near") {
    nodes::Node* n = nodeAt(a[2]);
    if (!n) return fail("見つかりません: " + a[2]);
    const glm::vec3 want{std::strtof(a[3].c_str(), nullptr), std::strtof(a[4].c_str(), nullptr), std::strtof(a[5].c_str(), nullptr)};
    const float radius = std::strtof(a[6].c_str(), nullptr);
    const bool is2D = n->isA("Node2D");
    const glm::vec3 have = is2D ? glm::vec3(nodes::globalPosition2D(*n), want.z) : nodes::globalPosition3D(*n);
    std::ostringstream where;
    where << have.x << " " << have.y;
    if (!is2D) where << " " << have.z;
    if (glm::distance(have, want) > radius) return fail(n->path() + " は " + where.str() + " にいます（期待 " + a[3] + " " + a[4] + " " + a[5] + " から " + a[6] + " 以内）");
    print("OK: " + n->path() + " は " + where.str());
    return true;
  }
  // player X Y Z: moves the player there in play, stopped by collision shapes on the way
  if (c == "player") {
    if (a.size() < 4) return fail("使い方: player X Y Z（プレイ中）");
    if (ed.mode() != Mode::Play) return fail("player はプレイ中に使います（先に play）");
    const ecs::Entity e = scene::findPlayer(ed.reg_);
    if (!ed.reg_.valid(e)) return fail("プレイヤーがいません（2D のシーン）");
    const glm::vec3 target{std::strtof(a[1].c_str(), nullptr), std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr)};
    glm::vec3& pos = ed.reg_.get<scene::Transform>(e).position;
    sandbox_modules::collisionSync(ed.tree_);
    pos = sandbox_modules::collisionMovePlayer(ed.tree_, pos, target);
    std::ostringstream where;
    where << pos.x << " " << pos.y << " " << pos.z;
    print("プレイヤー: " + where.str());
    return true;
  }
  // ---- particles (docs/particles.md)
  // effect 名前 [親のパス] [2d]: a ready-made particle effect
  if (c == "effect") {
    if (a.size() < 2) return fail("使い方: effect 名前 [親のパス] [2d]（名前: Fountain Fire Smoke Sparks Rain Snow Magic Explosion Fireflies）");
    const bool make2D = a.back() == "2d";
    nodes::Node* parent = a.size() >= 3 && a[2] != "2d" ? nodeAt(a[2]) : &ed.tree_.root();
    if (!parent) return fail("親が見つかりません: " + a[2]);
    nodes::Node* n = sandbox_modules::createEffect(ed.tree_, parent, a[1], make2D);
    if (!n) return fail("そのエフェクトはありません: " + a[1] + "（particles モジュールが要ります）");
    ed.selectNode(n->id());
    finish();
    print("足しました: " + n->path());
    return true;
  }
  if (c == "particles") {
    if (a.size() >= 2 && a[1] == "check") {  // does the GPU move particles like the CPU reference?
      const std::string error = sandbox_modules::particlesSelfCheck();
      if (!error.empty()) return fail(error);
      print("OK: GPU の計算は CPU の計算と同じ結果でした");
      return true;
    }
    if (a.size() >= 3 && a[1] == "restart") {
      nodes::Node* n = nodeAt(a[2]);
      if (!n || !sandbox_modules::particlesRestart(ed.tree_, n->id())) return fail("パーティクルシステムではありません: " + a[2]);
      print("はじめから出し直します: " + n->path());
      return true;
    }
    if (a.size() < 2) return fail("使い方: particles パス（エミッター）/ particles restart パス（システム）/ particles check");
    nodes::Node* n = nodeAt(a[1]);
    if (!n) return fail("見つかりません: " + a[1]);
    const sandbox_modules::ParticleStats s = sandbox_modules::particlesStats(n->id());
    if (!s.known) return fail(a[1] + " は動いているエミッターではありません");
    std::ostringstream text;
    text << n->path() << ": 生きている粒 " << s.alive << " / " << s.capacity;
    if (s.alive > 0) text << "  真ん中 " << s.center.x << " " << s.center.y << " " << s.center.z << "  高さ " << s.lowest.y << " 〜 " << s.highest.y;
    print(text.str());
    return true;
  }
  // expect particles パス 最小 [最大]: how many particles of the emitter are alive
  if (c == "expect" && a.size() >= 4 && a[1] == "particles") {
    nodes::Node* n = nodeAt(a[2]);
    if (!n) return fail("見つかりません: " + a[2]);
    const sandbox_modules::ParticleStats s = sandbox_modules::particlesStats(n->id());
    if (!s.known) return fail(a[2] + " は動いているエミッターではありません");
    const int lo = std::atoi(a[3].c_str()), hi = a.size() >= 5 ? std::atoi(a[4].c_str()) : 1 << 30;
    if (s.alive < lo || s.alive > hi)
      return fail(n->path() + " の生きている粒は " + std::to_string(s.alive) + " 個（期待 " + a[3] + (a.size() >= 5 ? " 〜 " + a[4] : " 以上") + "）");
    print("OK: " + n->path() + " の生きている粒は " + std::to_string(s.alive) + " 個");
    return true;
  }
  // ---- collision (docs/collision.md)
  if (c == "collision") {
    // "collision show on/off": the shapes as lines in the view. Otherwise: how many shapes there are.
    if (a.size() >= 3 && a[1] == "show") {
      ed.show_.collision = a[2] == "on" || a[2] == "true" || a[2] == "1";
      print(ed.show_.collision ? "コリジョンを表示します" : "コリジョンの表示をやめました");
      return true;
    }
    sandbox_modules::collisionSync(ed.tree_);
    print("当たり判定の形: " + std::to_string(sandbox_modules::collisionBodyCount()) + " 個");
    return true;
  }
  // trace X0 Y0 Z0 X1 Y1 Z1 [チャンネル]   /   expect trace X0 Y0 Z0 X1 Y1 Z1 チャンネル パス|none
  if (c == "trace" || c == "trace2d" || (c == "expect" && a.size() >= 2 && (a[1] == "trace" || a[1] == "trace2d"))) {
    const bool expect = c == "expect";
    const std::size_t first = expect ? 2 : 1;
    const bool in2D = (expect ? a[1] : c) == "trace2d";
    float f[6] = {};
    if (a.size() < first + 6) return fail("使い方: trace X0 Y0 Z0 X1 Y1 Z1 [チャンネル]（2D は trace2d。Z は 0）");
    for (std::size_t i = 0; i < 6; ++i) {
      char* end = nullptr;
      f[i] = std::strtof(a[first + i].c_str(), &end);
      if (!end || *end != 0) return fail("数字ではありません: " + a[first + i]);
    }
    const std::string channel = a.size() > first + 6 ? a[first + 6] : std::string("Visibility");
    sandbox_modules::collisionSync(ed.tree_);
    const sandbox_modules::TraceResult r = sandbox_modules::collisionTrace({f[0], f[1], f[2]}, {f[3], f[4], f[5]}, channel, in2D);
    if (!r.error.empty()) return fail(r.error);
    std::ostringstream text;
    if (r.hit) text << "当たりました: " << r.name << "  位置 " << r.point.x << " " << r.point.y << " " << r.point.z << "  向き " << r.normal.x << " "
                    << r.normal.y << " " << r.normal.z << "  距離 " << r.distance;
    else text << "何にも当たりませんでした";
    if (expect) {
      if (a.size() < first + 8) return fail("使い方: expect trace X0 Y0 Z0 X1 Y1 Z1 チャンネル パス（当たらないはずなら none）");
      const std::string& want = a[first + 7];
      const nodes::Node* wanted = want == "none" ? nullptr : nodeAt(want);
      if (want != "none" && !wanted) return fail("見つかりません: " + want);
      const bool ok = wanted ? (r.hit && r.name == wanted->path()) : !r.hit;
      if (!ok) return fail("トレースの結果が違います（期待 " + want + "）: " + text.str());
      print("OK: " + text.str());
    } else {
      print(text.str());
    }
    return true;
  }
  // expect overlap パスA パスB [false]: the two nodes' shapes overlap now (or do not)
  if (c == "expect" && a.size() >= 4 && a[1] == "overlap") {
    nodes::Node* x = nodeAt(a[2]);
    nodes::Node* y = nodeAt(a[3]);
    if (!x || !y) return fail("見つかりません");
    const bool want = a.size() < 5 || a[4] != "false";
    sandbox_modules::collisionSync(ed.tree_);
    const int r = sandbox_modules::collisionOverlapping(x->id(), y->id());
    if (r < 0) return fail("当たり判定の形がないノードです");
    if ((r == 1) != want) return fail(x->path() + " と " + y->path() + (want ? " は重なっていません" : " が重なっています"));
    print(std::string("OK: ") + x->path() + " と " + y->path() + (want ? " は重なっている" : " は重なっていない"));
    return true;
  }
  // expect event 文字...: an event of this play whose text contains all the words (BeginOverlap Zone Player)
  if (c == "expect" && a.size() >= 3 && a[1] == "event") {
    for (const std::string& e : sandbox_modules::collisionEventLog()) {
      bool all = true;
      for (std::size_t i = 2; i < a.size(); ++i) all = all && e.find(a[i]) != std::string::npos;
      if (all) {
        print("OK: " + e);
        return true;
      }
    }
    std::string words;
    for (std::size_t i = 2; i < a.size(); ++i) words += a[i] + " ";
    return fail("そのイベントはまだ起きていません: " + words + "（起きたイベント " + std::to_string(sandbox_modules::collisionEventLog().size()) + " 件）");
  }
  if (c == "events") {
    const auto& log = sandbox_modules::collisionEventLog();
    for (const std::string& e : log) print(e);
    print("イベント " + std::to_string(log.size()) + " 件（このプレイ中）");
    return true;
  }
  if (c == "expect" && a.size() >= 3 && a[1] == "playing") {
    nodes::Node* n = nodeAt(a[2]);
    if (!n) return fail("見つかりません: " + a[2]);
    const bool want = a.size() < 4 || a[3] != "false";
    if (sandbox_modules::audioPlaying(n->id()) != want)
      return fail(n->path() + (want ? " は鳴っていません" : " が鳴っています"));
    print(std::string("OK: ") + n->path() + (want ? " は鳴っている" : " は鳴っていない"));
    return true;
  }
  // ---- materials (docs/materials.md): material ... / expect material ...
  if (c == "material" || (c == "expect" && a.size() >= 2 && a[1] == "material")) {
    const sandbox_modules::ConsoleResult r = sandbox_modules::materialConsole(ed.tree_, a);
    for (std::size_t i = 0; i < r.lines.size(); ++i) print(r.lines[i], !r.ok && i + 1 == r.lines.size() ? 2 : 0);
    return r.ok;
  }
  // ---- sequencer (docs/sequencer.md): seq ... / expect seq ...
  if (c == "seq" || (c == "expect" && a.size() >= 2 && a[1] == "seq")) {
    sandbox_modules::EditorHost host = ed.moduleHost(true);
    const sandbox_modules::ConsoleResult r = sandbox_modules::sequencerConsole(ed.tree_, a, ed.mode() == Mode::Play, host.view);
    for (std::size_t i = 0; i < r.lines.size(); ++i) print(r.lines[i], !r.ok && i + 1 == r.lines.size() ? 2 : 0);
    if (r.edited && ed.mode() == Mode::Edit) finish();  // one undo step
    else if (r.edited || r.moved) ed.world_.push(ed.reg_, ed.assets_, ed.tree_);
    ed.applySceneCamera();  // "look through the cameras" shows at once
    return r.ok;
  }
  // expect fade 最小 最大: how black a cutscene makes the picture now (0 clear .. 1 black)
  if (c == "expect" && a.size() >= 4 && a[1] == "fade") {
    const float lo = std::strtof(a[2].c_str(), nullptr), hi = std::strtof(a[3].c_str(), nullptr);
    const float fade = sandbox_modules::sequencerFade(ed.tree_, ed.mode() == Mode::Play);
    std::ostringstream text;
    text << fade;
    if (fade < lo - 1e-4f || fade > hi + 1e-4f) return fail("フェードは " + text.str() + "（期待 " + a[2] + " 〜 " + a[3] + "）");
    print("OK: フェードは " + text.str());
    return true;
  }
  // expect view X Y Z 距離: the eye of the camera that shows the picture is within that distance of the point
  if (c == "expect" && a.size() >= 6 && a[1] == "view") {
    const glm::vec3 want{std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr), std::strtof(a[4].c_str(), nullptr)};
    const float radius = std::strtof(a[5].c_str(), nullptr);
    const glm::vec3 eye = ed.camera_.position();
    std::ostringstream where;
    where << eye.x << " " << eye.y << " " << eye.z;
    if (glm::distance(eye, want) > radius) return fail("カメラは " + where.str() + " にあります（期待 " + a[2] + " " + a[3] + " " + a[4] + " から " + a[5] + " 以内）");
    print("OK: カメラは " + where.str());
    return true;
  }
  // ---- the picture (docs/rendering.md): post / shade / expect shade / expect brighter
  // post パス 設定 値...: one setting of a post process volume ("lens.tonemapper aces", "bloom.intensity 0.5")
  if (c == "post") {
    if (a.size() < 4) return fail("使い方: post パス 設定 値...（例: post PostVolume lens.tonemapper aces）");
    nodes::Node* n = nodeAt(a[1]);
    if (!n || n->type() != "PostProcessVolume3D") return fail("見た目の箱（PostProcessVolume3D）ではありません: " + a[1]);
    scene::PostVolume v;
    if (!n->payload.empty()) scene::volumeFromJsonText(n->payload, v);
    std::string why;
    if (!scene::setVolumeValue(v, a[2], std::vector<std::string>(a.begin() + 3, a.end()), &why)) return fail(why);
    n->payload = scene::volumeToJsonText(v);
    finish();
    print(n->path() + " の " + a[2] + " を変えました");
    return true;
  }
  const bool shade = c == "shade" && a.size() >= 4;
  const bool expectShade = c == "expect" && a.size() >= 7 && a[1] == "shade";
  const bool expectBrighter = c == "expect" && a.size() >= 8 && a[1] == "brighter";
  if (shade || expectShade || expectBrighter) {
    // how bright the scene's picture is (0 black .. 1 white) where a point of the world shows; without the panels
    int w = 0, h = 0;
    const std::vector<std::uint8_t> picture = ed.grabScene(w, h);
    if (picture.empty()) return fail("絵を読めませんでした");
    auto number = [&](std::size_t i) { return std::strtof(a[i].c_str(), nullptr); };
    auto brightness = [&](std::size_t first, float& out, glm::vec3& rgb) {
      bool front = false;
      const glm::vec2 at = ed.projectToScreen({number(first), number(first + 1), number(first + 2)}, &front);
      const platform::Input& in = ed.window_.input();
      const int x = static_cast<int>(at.x * static_cast<float>(w) / std::max(1.0f, in.windowWidth()));
      const int y = static_cast<int>(at.y * static_cast<float>(h) / std::max(1.0f, in.windowHeight()));
      if (!front || x < 2 || y < 2 || x >= w - 2 || y >= h - 2) return false;
      glm::vec3 sum{0.0f};
      for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
          const std::uint8_t* p = &picture[(static_cast<std::size_t>(y + dy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + dx)) * 4];
          sum += glm::vec3{p[0], p[1], p[2]};
        }
      rgb = sum / (25.0f * 255.0f);
      out = glm::dot(rgb, glm::vec3{0.2126f, 0.7152f, 0.0722f});
      return true;
    };
    auto text = [](float v) {
      char buf[32];
      std::snprintf(buf, sizeof buf, "%.3f", static_cast<double>(v));
      return std::string(buf);
    };
    float first = 0.0f, second = 0.0f;
    glm::vec3 rgb{0.0f}, rgb2{0.0f};
    if (!brightness(shade ? 1 : 2, first, rgb)) return fail("その場所は画面に映っていません");
    if (shade) {
      print("明るさ " + text(first) + "（赤 " + text(rgb.r) + " 緑 " + text(rgb.g) + " 青 " + text(rgb.b) + "）");
      return true;
    }
    if (expectShade) {
      const float lo = number(5), hi = number(6);
      if (first < lo || first > hi) return fail("明るさは " + text(first) + "（期待 " + a[5] + " 〜 " + a[6] + "）");
      print("OK: 明るさは " + text(first));
      return true;
    }
    if (!brightness(5, second, rgb2)) return fail("2 つめの場所は画面に映っていません");
    const float need = a.size() >= 9 ? number(8) : 0.05f;
    if (first - second < need) return fail("明るさは " + text(first) + " と " + text(second) + "（差は " + text(need) + " 以上のはず）");
    print("OK: 明るさは " + text(first) + " と " + text(second) + "（差 " + text(first - second) + "）");
    return true;
  }
  handled = false;
  return false;
}

}  // namespace devibe::app
