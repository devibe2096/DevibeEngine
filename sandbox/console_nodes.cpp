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

#include <cmath>
#include <cstdlib>
#include <functional>
#include <sstream>

#include "console.h"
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
    if (!ed.tree_.reparent(n->id(), p->id())) return fail("そこへは動かせません（自分の子の下など）");
    if (n->family() == nodes::Family::Spatial3D) nodes::setGlobalTransform3D(*n, world);
    finish();
    print("動かしました: " + n->path());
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
  if (c == "expect" && a.size() >= 3 && a[1] == "playing") {
    nodes::Node* n = nodeAt(a[2]);
    if (!n) return fail("見つかりません: " + a[2]);
    const bool want = a.size() < 4 || a[3] != "false";
    if (sandbox_modules::audioPlaying(n->id()) != want)
      return fail(n->path() + (want ? " は鳴っていません" : " が鳴っています"));
    print(std::string("OK: ") + n->path() + (want ? " は鳴っている" : " は鳴っていない"));
    return true;
  }
  handled = false;
  return false;
}

}  // namespace devibe::app
