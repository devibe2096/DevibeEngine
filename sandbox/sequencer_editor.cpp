// Editor screens of the sequencer module:
//
//   the timeline     a tab at the bottom, after Unreal's Sequencer. Left: the tracks (camera cuts,
//                    fade, triggers, then every animated node with its properties). Right: time,
//                    with the keys. Click or drag the ruler to move the playhead: the scene shows
//                    that moment (and is still saved as it was placed).
//   the inspector    for a Sequence: open the timeline, pick the shape that starts it.
//                    for a Camera3D: go to its view, copy the view to it, look through it.
//   the console      "seq ..." commands, so everything can be done and tested without a window.
//
// No icons are used: words, colors and the shapes of the keys (round = smooth, triangle =
// straight, square = hold) only.

#include "module_editors.h"

#if DEVIBE_MODULE_SEQUENCER

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <optional>

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include "devibe/nodes/transform.h"
#include "devibe/ui/theme.h"

namespace sandbox_modules::detail {

using namespace devibe;
namespace sq = devibe::sequencer;

// ---------------------------------------------------------------- the shared state

SequencerEdit& sequencerEdit() {
  static SequencerEdit e;
  return e;
}

nodes::Node* SequencerEdit::node(const nodes::SceneTree& tree) const {
  nodes::Node* n = tree.find(sequence);
  return n && sq::isSequence(*n) ? n : nullptr;
}

const sq::SequenceData& SequencerEdit::data(const nodes::Node& seq) {
  if (dataOf_ != seq.id() || dataFrom_ != seq.payload) {
    dataOf_ = seq.id();
    dataFrom_ = seq.payload;
    data_ = sq::dataOf(seq);
  }
  return data_;
}

void SequencerEdit::scrub(nodes::NodeId seq, float seconds) {
  if (sequence != seq) {
    sequence = seq;
    playing = false;
  }
  time = std::max(0.0f, seconds);
  showing = true;
  refresh = true;
}

bool SequencerEdit::hide(nodes::SceneTree& tree) {
  showing = false;
  playing = false;
  if (!preview.active()) return false;
  preview.stop(tree);
  return !preview.changed().empty();
}

namespace {

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

bool toNumber(const std::string& s, float& out) {
  char* end = nullptr;
  out = std::strtof(s.c_str(), &end);
  return end && end != s.c_str() && *end == '\0';
}

bool isOn(const std::string& s) { return s == "on" || s == "true" || s == "1"; }

std::string numbersText(glm::vec4 v, int count) {
  std::string out;
  for (int i = 0; i < std::clamp(count, 1, 4); ++i) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v[i]));
    out += (i ? " " : "") + std::string(buf);
  }
  return out;
}

std::string secondsText(float t) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(t));
  return buf;
}

std::string propertyLabel(bool ja, const nodes::Node* n, const std::string& property) {
  if (n && ja)
    if (const nodes::PropertyInfo* p = nodes::ClassDB::instance().property(n->type(), property))
      if (!p->labelJa.empty()) return p->labelJa;
  return property;
}

std::string leafName(const std::string& path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

// Nodes a trigger can set off: sounds, effects, tweens, timers, other sequences.
bool canBeSetOff(const nodes::Node& n) {
  static const char* const kinds[] = {"AudioStreamPlayer", "AudioStreamPlayer3D", "ParticleSystem3D", "ParticleSystem2D",
                                      "PropertyTween",     "Timer",               "Sequence"};
  for (const char* k : kinds)
    if (n.type() == k) return true;
  return false;
}

sq::CameraPose poseOfView(const ViewPose& view, float fov) {
  sq::CameraPose pose;
  pose.position = view.position;
  pose.forward = view.forward;
  pose.fovDegrees = std::clamp(fov, 5.0f, 120.0f);
  pose.focusDistance = std::clamp(view.focusDistance, 0.1f, 300.0f);
  return pose;
}

// A new camera that sees what the 3D view sees now.
nodes::Node* cameraFromView(nodes::SceneTree& tree, const ViewPose& view, const std::string& name) {
  nodes::Node* cam = tree.create("Camera3D", &tree.root(), name.empty() ? std::string("Camera") : name);
  if (cam) sq::setPose(*cam, poseOfView(view, view.fovDeg));
  return cam;
}

nodes::Node* newSequence(nodes::SceneTree& tree) { return tree.create("Sequence", &tree.root(), "Sequence"); }

// What is selected in the timeline.
struct Selection {
  enum class Kind { None, Key, Cut, Trigger, Fade } kind = Kind::None;
  int track = -1;  // Key: which track
  int index = -1;
  bool operator==(const Selection&) const = default;
};

// The timeline panel's own state (how it is zoomed, what is selected or dragged).
struct PanelState {
  float zoom = 110.0f;   // pixels per second
  float scroll = 0.0f;   // the time at the left edge
  bool autoFit = true;   // the whole sequence stays in view (until the user zooms or pans)
  bool snap = true;      // times stick to whole frames
  nodes::NodeId fittedFor = nodes::kNoNode;
  Selection sel;
  // a key / cut / trigger being dragged: where it is now (it really moves when the mouse lets go)
  bool dragging = false;
  Selection dragWhat;
  float dragTime = 0.0f;
  // the time field of the selected item while it is being edited
  bool stripActive = false;
  float stripTime = 0.0f;
  float rowsScrollY = 0.0f;
  nodes::NodeId lastSelected = nodes::kNoNode;
};

PanelState& panelState() {
  static PanelState s;
  return s;
}

}  // namespace

// ---------------------------------------------------------------- the inspector

bool sequencerInspector(nodes::Node& node, EditorHost& host) {
  const bool ja = host.ja;
  SequencerEdit& e = sequencerEdit();
  bool done = false;
  if (sq::isSequence(node)) {
    if (!ui::collapsingHeader(T(ja, "シーケンス", "Sequence"), ImGuiTreeNodeFlags_DefaultOpen)) return false;
    const sq::SequenceData& d = e.data(node);
    if (ui::primaryButton(T(ja, "タイムラインを開く", "Open the timeline"))) {
      if (e.sequence != node.id()) {
        e.sequence = node.id();
        e.time = 0.0f;
        e.playing = false;
      }
      if (host.focusPanel) host.focusPanel(kSequencerWindowId);
    }
    int keys = 0;
    for (const sq::Track& t : d.tracks) keys += static_cast<int>(t.keys.size());
    ImGui::SameLine();
    const int tracks = static_cast<int>(d.tracks.size()), cuts = static_cast<int>(d.cuts.size()), triggers = static_cast<int>(d.triggers.size());
    if (ja) ui::textDim("トラック %d（キー %d）・カメラカット %d・きっかけ %d", tracks, keys, cuts, triggers);
    else ui::textDim("%d tracks (%d keys), %d camera cuts, %d triggers", tracks, keys, cuts, triggers);
    // the shape that starts it: picked from the scene's collision shapes
    const std::string zone = node.getString("play_on_overlap");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(T(ja, "入ったら始める形", "Starts when entered"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##zone", zone.empty() ? T(ja, "（なし）", "(none)") : zone.c_str())) {
      if (ImGui::Selectable(T(ja, "（なし）", "(none)"), zone.empty())) {
        node.set("play_on_overlap", std::string{});
        done = true;
      }
      for (const nodes::Node* n : host.tree->all()) {
        if (!nodes::ClassDB::instance().property(n->type(), "collision_preset")) continue;
        const std::string path = n->path();
        if (ImGui::Selectable(path.c_str(), path == zone)) {
          node.set("play_on_overlap", path);
          done = true;
        }
      }
      ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "プレイ中、この当たり判定の形に何かが重なり始めたら、このシーケンスが始まります\n（プリセットは Trigger などの「重なる」ものに）",
                                "In play, the sequence starts when something begins to overlap this collision shape"));
    return done;
  }
  if (sq::isCamera3D(node)) {
    if (!ui::collapsingHeader(T(ja, "カメラの視点", "Camera view"), ImGuiTreeNodeFlags_DefaultOpen)) return false;
    const ImVec2 wide{-FLT_MIN, 0.0f};  // one button per line: the inspector is narrow
    if (ImGui::Button(T(ja, "このカメラの視点へ行く", "Go to this camera's view"), wide)) {
      const sq::CameraPose p = sq::poseOf(node);
      e.pilot = nodes::kNoNode;
      if (host.setView) host.setView(ViewPose{p.position, p.forward, host.view.fovDeg, p.focusDistance});
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "ビューを、このカメラの場所と向きにします（そこから動かして構図を決められます）", "Moves the view to this camera"));
    const bool looking = e.pilot == node.id();
    ImGui::BeginDisabled(looking);  // (while the view is this camera's picture, there is no other view to copy)
    if (ImGui::Button(T(ja, "今の視点をこのカメラに写す", "Copy the view to this camera"), wide)) {
      sq::setPose(node, poseOfView(host.view, node.getFloat("fov")));
      done = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", T(ja, "カメラを、今ビューで見ている場所と向きにします（画角はカメラのまま）\nタイムラインで自動キーがオンなら、その時間のキーになります",
                                "Puts the camera where the view is now (its angle of view stays)"));
    if (ui::toggleButton(T(ja, "このカメラの絵を見る", "Look through this camera"), looking, wide)) e.pilot = looking ? nodes::kNoNode : node.id();
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "ビューを、このカメラが映す絵（場所・向き・画角）に固定します。もう一度押すと戻ります", "Locks the view to what this camera shows"));
    return done;
  }
  return false;
}

// ---------------------------------------------------------------- the console

ConsoleResult sequencerConsole(nodes::SceneTree& tree, const std::vector<std::string>& a, bool play, const ViewPose& view) {
  ConsoleResult r;
  SequencerEdit& e = sequencerEdit();
  auto fail = [&](const std::string& why) {
    r.ok = false;
    r.lines.push_back(why);
    return r;
  };
  auto say = [&](const std::string& text) { r.lines.push_back(text); };
  auto sequenceAt = [&](const std::string& path) -> nodes::Node* {
    nodes::Node* n = tree.findByPath(path);
    return n && sq::isSequence(*n) ? n : nullptr;
  };
  auto interpOf = [](const std::string& s, sq::Interp& out) {
    if (s == "constant") out = sq::Interp::Constant;
    else if (s == "linear") out = sq::Interp::Linear;
    else if (s == "cubic") out = sq::Interp::Cubic;
    else return false;
    return true;
  };
  auto write = [&](nodes::Node& seq, sq::SequenceData& d) {
    sq::sortByTime(d);
    sq::setData(seq, d);
    r.edited = true;
    if (e.sequence == seq.id()) e.refresh = true;
  };
  // shows the playhead's moment right now (commands that follow in the same line see it)
  auto showNow = [&] { r.moved |= sequencerEditUpdate(tree, 0.0f); };

  const bool expect = a[0] == "expect";
  const std::size_t base = expect ? 2 : 1;  // "seq sub ..." or "expect seq ..."
  const std::string sub = a.size() > base ? a[base] : std::string{};

  if (expect) {
    // expect seq シーケンス playing|stopped / time 最小 最大 / tracks N / keys ノード プロパティ N
    nodes::Node* seq = a.size() > 2 ? sequenceAt(a[2]) : nullptr;
    if (!seq || a.size() < 4) return fail("使い方: expect seq シーケンス playing|stopped / time 最小 最大 / tracks N / keys ノード プロパティ N");
    const std::string& what = a[3];
    const float now = play ? sequencerTime(seq->id()) : (e.sequence == seq->id() && e.showing ? e.time : -1.0f);
    const bool running = play ? now >= 0.0f : (e.sequence == seq->id() && e.playing);
    const sq::SequenceData d = sq::dataOf(*seq);
    if (what == "playing" || what == "stopped") {
      if (running != (what == "playing")) return fail(seq->path() + (running ? " は再生中です" : " は再生していません"));
      say("OK: " + seq->path() + (running ? " は再生中（" + secondsText(now) + " 秒）" : " は止まっている"));
      return r;
    }
    if (what == "time" && a.size() >= 6) {
      float lo = 0.0f, hi = 0.0f;
      if (!toNumber(a[4], lo) || !toNumber(a[5], hi)) return fail("数字ではありません");
      if (now < lo || now > hi) return fail(seq->path() + " の時間は " + secondsText(now) + " 秒（期待 " + a[4] + " 〜 " + a[5] + "）");
      say("OK: " + seq->path() + " の時間は " + secondsText(now) + " 秒");
      return r;
    }
    if (what == "tracks" && a.size() >= 5) {
      if (static_cast<int>(d.tracks.size()) != std::atoi(a[4].c_str()))
        return fail(seq->path() + " のトラックは " + std::to_string(d.tracks.size()) + " 本（期待 " + a[4] + "）");
      say("OK: トラックは " + std::to_string(d.tracks.size()) + " 本");
      return r;
    }
    if (what == "keys" && a.size() >= 7) {
      const nodes::Node* target = tree.findByPath(a[4]);
      const sq::Track* t = target ? sq::findTrack(d, target->path(), a[5]) : nullptr;
      const int have = t ? static_cast<int>(t->keys.size()) : 0;
      if (have != std::atoi(a[6].c_str())) return fail(a[4] + "." + a[5] + " のキーは " + std::to_string(have) + " 個（期待 " + a[6] + "）");
      say("OK: " + a[4] + "." + a[5] + " のキーは " + std::to_string(have) + " 個");
      return r;
    }
    return fail("使い方: expect seq シーケンス playing|stopped / time 最小 最大 / tracks N / keys ノード プロパティ N");
  }

  if (sub.empty()) {  // the scene's sequences
    int count = 0;
    for (const nodes::Node* n : tree.all()) {
      if (!sq::isSequence(*n)) continue;
      ++count;
      const sq::SequenceData d = sq::dataOf(*n);
      const float now = play ? sequencerTime(n->id()) : -1.0f;
      say(n->path() + "  長さ " + secondsText(n->getFloat("duration")) + " 秒  トラック " + std::to_string(d.tracks.size()) + "  カメラカット " +
          std::to_string(d.cuts.size()) + "  きっかけ " + std::to_string(d.triggers.size()) + (now >= 0.0f ? "  再生中 " + secondsText(now) + " 秒" : ""));
    }
    if (count == 0) say("シーケンスはまだありません（add Sequence で足せます）");
    if (!play && e.showing && e.node(tree)) say("表示中: " + e.node(tree)->path() + " の " + secondsText(e.time) + " 秒" + (e.autoKey ? "  自動キー: オン" : ""));
    return r;
  }
  if (sub == "hide") {
    r.moved = e.hide(tree);
    e.pilot = nodes::kNoNode;
    say("置いた状態に戻しました");
    return r;
  }
  if (sub == "autokey" || sub == "look" || sub == "loop") {
    if (a.size() < 3) return fail("使い方: seq " + sub + " on|off");
    const bool on = isOn(a[2]);
    if (sub == "autokey") e.autoKey = on;
    else if (sub == "look") e.throughCamera = on;
    else e.loop = on;
    say(std::string(sub == "autokey" ? "自動キー" : sub == "look" ? "カメラカットの絵で見る" : "くり返す") + (on ? ": オン" : ": オフ"));
    return r;
  }
  if (sub == "select") {  // seq select key トラック番号 キー番号 | cut N | trigger N | fade N | none: what the timeline has selected
    Selection sel;
    const std::string what = a.size() >= 3 ? a[2] : std::string("none");
    const int first = a.size() >= 4 ? std::atoi(a[3].c_str()) : 0, second = a.size() >= 5 ? std::atoi(a[4].c_str()) : 0;
    if (what == "key") sel = {Selection::Kind::Key, first, second};
    else if (what == "cut") sel = {Selection::Kind::Cut, -1, first};
    else if (what == "trigger") sel = {Selection::Kind::Trigger, -1, first};
    else if (what == "fade") sel = {Selection::Kind::Fade, -1, first};
    else if (what != "none") return fail("使い方: seq select key トラック番号 キー番号 / cut 番号 / trigger 番号 / fade 番号 / none");
    panelState().sel = sel;
    say("タイムラインの選択: " + what);
    return r;
  }
  if (sub == "camera") {  // seq camera [名前]: a camera where the view is now
    nodes::Node* cam = cameraFromView(tree, view, a.size() >= 3 ? a[2] : std::string{});
    if (!cam) return fail("カメラを作れませんでした");
    r.edited = true;
    say("今の視点でカメラを作りました: " + cam->path());
    return r;
  }
  if (sub == "stop" && a.size() < 3) {
    if (play) sequencerStop();
    e.playing = false;
    say("止めました");
    return r;
  }

  // everything below names a sequence: seq <sub> シーケンス ...
  nodes::Node* seq = a.size() >= 3 ? sequenceAt(a[2]) : nullptr;
  if (!seq) return fail(a.size() >= 3 ? "シーケンスが見つかりません: " + a[2] : "使い方: seq " + sub + " シーケンスのパス ...（help で一覧）");
  sq::SequenceData d = sq::dataOf(*seq);
  const float duration = std::max(0.01f, seq->getFloat("duration"));

  if (sub == "info") {
    say(seq->path() + "  長さ " + secondsText(duration) + " 秒");
    for (const sq::Track& t : d.tracks) {
      const nodes::Node* target = tree.findByPath(t.target);
      const int count = target ? sq::numberCount(sq::propertyType(*target, t.property)) : 4;
      std::string line = "  " + t.target + "." + t.property + (t.enabled ? "" : "（オフ）") + (target ? "" : "（ノードが見つかりません）") + ":";
      for (const sq::Key& k : t.keys) line += "  " + secondsText(k.time) + "s=(" + numbersText(k.value, count) + ") " + sq::interpName(k.interp);
      say(line);
    }
    for (const sq::CameraCut& c : d.cuts)
      say("  カメラカット " + secondsText(c.time) + "s → " + (c.camera.empty() ? std::string("ゲームのカメラ") : c.camera) +
          (c.blend > 0.0f ? "  ブレンド " + secondsText(c.blend) + " 秒" : ""));
    for (const sq::Trigger& t : d.triggers) say("  きっかけ " + secondsText(t.time) + "s → " + t.target);
    for (const sq::Key& k : d.fade) say("  フェード " + secondsText(k.time) + "s = " + secondsText(k.value.x) + " " + sq::interpName(k.interp));
    return r;
  }
  if (sub == "show") {  // seq show シーケンス 時間: the scene shows that moment (editing)
    float t = 0.0f;
    if (a.size() < 4 || !toNumber(a[3], t)) return fail("使い方: seq show シーケンス 時間（秒）");
    if (play) return fail("seq show は編集中に使います（プレイ中は seq play）");
    e.scrub(seq->id(), std::clamp(t, 0.0f, duration));
    e.playing = false;
    showNow();
    say(seq->path() + " の " + secondsText(e.time) + " 秒を表示しています（保存されるのは置いた状態です）");
    return r;
  }
  if (sub == "play") {
    float from = 0.0f;
    if (a.size() >= 4 && !toNumber(a[3], from)) return fail("使い方: seq play シーケンス [時間]");
    if (play) {
      if (!sequencerPlay(tree, seq->id(), from)) return fail("再生できませんでした");
    } else {
      e.scrub(seq->id(), std::clamp(from, 0.0f, duration));
      e.playing = true;
      showNow();
    }
    say("再生します: " + seq->path());
    return r;
  }
  if (sub == "stop") {
    if (play) sequencerStopOne(tree, seq->id());
    if (e.sequence == seq->id()) e.playing = false;
    say("止めました: " + seq->path());
    return r;
  }
  if (sub == "clear") {
    d = sq::SequenceData{};
    write(*seq, d);
    say("空にしました: " + seq->path());
    return r;
  }
  if (sub == "track" || sub == "key" || sub == "delkey" || sub == "deltrack") {
    // seq track シーケンス ノード プロパティ [時間] / seq key シーケンス ノード プロパティ 時間 [値...] [constant|linear|cubic]
    if (a.size() < 5) return fail("使い方: seq " + sub + " シーケンス ノード プロパティ" + (sub == "key" ? " 時間 [値...] [constant|linear|cubic]" : sub == "delkey" ? " 時間" : ""));
    nodes::Node* target = tree.findByPath(a[3]);
    if (!target) return fail("ノードが見つかりません: " + a[3]);
    const std::string& property = a[4];
    if (!sq::hasProperty(*target, property)) return fail(target->path() + " に " + property + " というプロパティはありません");
    const nodes::ValueType type = sq::propertyType(*target, property);
    if (!sq::canAnimate(type)) return fail(property + " は文字なので、キーを打てません");
    const std::string path = target->path();
    if (sub == "deltrack") {
      const auto before = d.tracks.size();
      d.tracks.erase(std::remove_if(d.tracks.begin(), d.tracks.end(), [&](const sq::Track& t) { return t.target == path && t.property == property; }),
                     d.tracks.end());
      if (d.tracks.size() == before) return fail("そのトラックはありません");
      write(*seq, d);
      say("トラックを消しました: " + path + "." + property);
      return r;
    }
    float time = 0.0f;
    if (a.size() >= 6 && !toNumber(a[5], time)) return fail("時間は数字で: " + a[5]);
    if (sub != "track" && a.size() < 6) return fail("時間がありません");
    time = std::max(0.0f, time);
    if (sub == "delkey") {
      sq::Track* t = sq::findTrack(d, path, property);
      const int at = t ? sq::keyAt(t->keys, time, 0.001f) : -1;
      if (at < 0) return fail("その時間にキーはありません");
      t->keys.erase(t->keys.begin() + at);
      write(*seq, d);
      say("キーを消しました");
      return r;
    }
    // the value: the numbers given, else what the node has now
    glm::vec4 value = sq::numbersOf(target->get(property));
    sq::Interp interp = sq::Interp::Cubic;
    bool interpGiven = false;
    std::vector<float> numbers;
    for (std::size_t i = 6; i < a.size(); ++i) {
      float f = 0.0f;
      if (toNumber(a[i], f)) numbers.push_back(f);
      else if (a[i] == "true" || a[i] == "false") numbers.push_back(a[i] == "true" ? 1.0f : 0.0f);
      else if (interpOf(a[i], interp)) interpGiven = true;
      else return fail("値でも補間（constant / linear / cubic）でもありません: " + a[i]);
    }
    const int want = sq::numberCount(type);
    if (!numbers.empty()) {
      if (static_cast<int>(numbers.size()) != want) return fail(property + " は数字 " + std::to_string(want) + " 個です");
      value = glm::vec4{0.0f};
      for (int i = 0; i < want; ++i) value[i] = numbers[static_cast<std::size_t>(i)];
    }
    sq::Track& t = sq::addTrack(d, path, property);
    if (sub == "track" && !t.keys.empty()) return fail("そのトラックはもうあります");
    const int at = sq::setKey(t.keys, time, value, interp);
    if (interpGiven) t.keys[static_cast<std::size_t>(at)].interp = interp;
    write(*seq, d);
    say((sub == "track" ? "トラックを足しました: " : "キーを打ちました: ") + path + "." + property + "  " + secondsText(time) + "s = (" + numbersText(value, want) + ")");
    return r;
  }
  if (sub == "cut") {  // seq cut シーケンス 時間 カメラ|game [ブレンド秒]
    float time = 0.0f, blend = 0.0f;
    if (a.size() < 5 || !toNumber(a[3], time)) return fail("使い方: seq cut シーケンス 時間 カメラのパス|game [ブレンド秒]");
    if (a.size() >= 6 && !toNumber(a[5], blend)) return fail("ブレンドは秒の数字で");
    std::string camera;
    if (a[4] != "game") {
      const nodes::Node* cam = tree.findByPath(a[4]);
      if (!cam || !sq::isCamera(*cam)) return fail("カメラが見つかりません: " + a[4] + "（Camera3D / Camera2D のパス、または game）");
      camera = cam->path();
    }
    time = std::max(0.0f, time);
    d.cuts.erase(std::remove_if(d.cuts.begin(), d.cuts.end(), [&](const sq::CameraCut& c) { return std::abs(c.time - time) < 0.0005f; }), d.cuts.end());
    d.cuts.push_back({time, camera, std::max(0.0f, blend)});
    write(*seq, d);
    say("カメラカット: " + secondsText(time) + "s → " + (camera.empty() ? std::string("ゲームのカメラ") : camera));
    return r;
  }
  if (sub == "trigger") {  // seq trigger シーケンス 時間 ノード
    float time = 0.0f;
    if (a.size() < 5 || !toNumber(a[3], time)) return fail("使い方: seq trigger シーケンス 時間 ノードのパス");
    const nodes::Node* target = tree.findByPath(a[4]);
    if (!target) return fail("ノードが見つかりません: " + a[4]);
    d.triggers.push_back({std::max(0.0f, time), target->path()});
    write(*seq, d);
    say("きっかけ: " + secondsText(time) + "s → " + target->path() + (canBeSetOff(*target) ? "" : "（このノードの種類は、きっかけでは動きません）"));
    return r;
  }
  if (sub == "fade") {  // seq fade シーケンス 時間 値 [constant|linear|cubic]
    float time = 0.0f, value = 0.0f;
    sq::Interp interp = sq::Interp::Linear;
    if (a.size() < 5 || !toNumber(a[3], time) || !toNumber(a[4], value)) return fail("使い方: seq fade シーケンス 時間 値（0 = 見える 〜 1 = 真っ黒）");
    if (a.size() >= 6 && !interpOf(a[5], interp)) return fail("補間は constant / linear / cubic");
    const int at = sq::setKey(d.fade, std::max(0.0f, time), glm::vec4{std::clamp(value, 0.0f, 1.0f), 0.0f, 0.0f, 0.0f}, interp);
    d.fade[static_cast<std::size_t>(at)].interp = interp;
    write(*seq, d);
    say("フェード: " + secondsText(time) + "s = " + secondsText(value));
    return r;
  }
  return fail("知らない seq のコマンドです: " + sub + "（track key delkey deltrack cut trigger fade clear info show hide play stop autokey look loop camera）");
}

// ---------------------------------------------------------------- the timeline

namespace {

constexpr float kPad = 12.0f;  // room left of time 0, so a key there is not cut in half

ImVec4 trackColor(const std::string& property, nodes::ValueType type) {
  const ui::Palette& p = ui::palette();
  if (property == "position" || property == "rotation_degrees" || property == "scale") return p.accentBlue;
  if (type == nodes::ValueType::Color) return p.accentPurple;
  if (type == nodes::ValueType::Bool) return p.accentGreen;
  return p.accentOrange;
}

// A key's mark. Its shape says how the value goes on from it, like in Unreal:
// round = smooth (cubic), triangle = straight (linear), square = holds (constant).
void drawKey(ImDrawList* dl, ImVec2 c, sq::Interp interp, ImU32 fill, ImU32 line) {
  const float r = 4.5f;
  switch (interp) {
    case sq::Interp::Cubic:
      dl->AddCircleFilled(c, r, fill, 16);
      dl->AddCircle(c, r, line, 16, 1.0f);
      break;
    case sq::Interp::Linear:
      dl->AddTriangleFilled({c.x, c.y - r - 0.5f}, {c.x + r + 0.5f, c.y + r}, {c.x - r - 0.5f, c.y + r}, fill);
      dl->AddTriangle({c.x, c.y - r - 0.5f}, {c.x + r + 0.5f, c.y + r}, {c.x - r - 0.5f, c.y + r}, line, 1.0f);
      break;
    case sq::Interp::Constant:
      dl->AddRectFilled({c.x - r, c.y - r}, {c.x + r, c.y + r}, fill);
      dl->AddRect({c.x - r, c.y - r}, {c.x + r, c.y + r}, line);
      break;
  }
}

const char* interpLabel(bool ja, sq::Interp i) {
  switch (i) {
    case sq::Interp::Constant: return T(ja, "止めておく（次のキーで切り替わる）", "Hold (constant)");
    case sq::Interp::Linear: return T(ja, "まっすぐ", "Straight (linear)");
    case sq::Interp::Cubic: return T(ja, "なめらか", "Smooth (cubic)");
  }
  return "";
}

bool interpCombo(bool ja, const char* id, sq::Interp& interp) {
  bool changed = false;
  if (ImGui::BeginCombo(id, interpLabel(ja, interp))) {
    for (sq::Interp i : {sq::Interp::Cubic, sq::Interp::Linear, sq::Interp::Constant}) {
      if (ImGui::Selectable(interpLabel(ja, i), i == interp)) {
        interp = i;
        changed = true;
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

}  // namespace

void sequencerPanel(EditorHost& host, bool* open) {
  const bool ja = host.ja;
  const ui::Palette& p = ui::palette();
  SequencerEdit& e = sequencerEdit();
  PanelState& st = panelState();
  nodes::SceneTree& tree = *host.tree;
  const ImGuiIO& io = ImGui::GetIO();

  ImGui::SetNextWindowSize(ImVec2{900.0f, 260.0f}, ImGuiCond_FirstUseEver);
  // (it does not come to the front by itself when the editor starts: the tabs before it stay as they were)
  if (!ImGui::Begin(T(ja, "シーケンサー###sequencer", "Sequencer###sequencer"), open,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::End();  // another tab is in front
    return;
  }

  // Which sequence: the one just selected in the scene, else the one from before, else the first there is.
  if (host.selected != st.lastSelected) {
    st.lastSelected = host.selected;
    const nodes::Node* s = tree.find(host.selected);
    if (s && sq::isSequence(*s) && e.sequence != s->id()) {
      e.hide(tree);
      e.sequence = s->id();
      e.time = 0.0f;
      st.sel = {};
    }
  }
  nodes::Node* seq = e.node(tree);
  if (!seq) {
    for (nodes::Node* n : tree.all()) {
      if (!sq::isSequence(*n)) continue;
      e.sequence = n->id();
      e.time = 0.0f;
      st.sel = {};
      seq = n;
      break;
    }
  }
  auto createSequence = [&] {
    if (nodes::Node* n = newSequence(tree)) {
      e.hide(tree);
      e.sequence = n->id();
      e.time = 0.0f;
      st.sel = {};
      if (host.select) host.select(n->id());
      if (host.commit) host.commit();
      if (host.status) host.status(n->name() + " を作りました。シーンでノードを選んで「+ トラック」で、その動きを足せます");
    }
  };
  if (!seq) {
    ImGui::Spacing();
    ImGui::TextWrapped("%s", T(ja,
                               "シーケンス（カットシーン）は、タイムラインに物の動き・カメラの切り替え・音やエフェクトのきっかけ・暗転を並べたものです。"
                               "プレイ中に再生され、編集中はどの瞬間でもビューで確かめられます。",
                               "A sequence (cutscene) lines up movement, camera cuts, triggers for sounds and effects, and fades on a timeline."));
    ImGui::Spacing();
    if (ui::primaryButton(T(ja, "+ シーケンスを作る", "+ New sequence"))) createSequence();
    ImGui::End();
    return;
  }

  sq::SequenceData data = e.data(*seq);  // a copy to change; written back to the node when `dirty`
  bool dirty = false, commit = false;
  std::function<void()> later;  // one change to the data, made after the rows are drawn
  const float duration = std::max(0.1f, seq->getFloat("duration"));
  const int fps = std::max(1, seq->getInt("frame_rate"));
  auto snapTime = [&](float t) {
    t = std::clamp(t, 0.0f, duration);
    return st.snap ? std::round(t * static_cast<float>(fps)) / static_cast<float>(fps) : t;
  };
  auto showMoment = [&](float t) { e.scrub(seq->id(), t); };
  const float now = std::clamp(e.time, 0.0f, duration);

  // ---------------------------------------------------------------- toolbar
  ImGui::SetNextItemWidth(150.0f);
  if (ImGui::BeginCombo("##sequence", seq->name().c_str())) {
    for (nodes::Node* n : tree.all()) {
      if (!sq::isSequence(*n)) continue;
      ImGui::PushID(static_cast<int>(n->id()));
      if (ImGui::Selectable(n->name().c_str(), n == seq) && n != seq) {
        e.hide(tree);
        e.sequence = n->id();
        e.time = 0.0f;
        st.sel = {};
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", n->path().c_str());
      ImGui::PopID();
    }
    ImGui::Separator();
    if (ImGui::Selectable(T(ja, "+ 新しいシーケンス", "+ New sequence"))) createSequence();
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "タイムラインに出すシーケンス", "The sequence in the timeline"));
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "+ トラック", "+ Track"))) ImGui::OpenPopup("##addtrack");
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T(ja, "シーンで選んでいるノードの動き、カメラカット、きっかけ、フェードを足す", "Add: movement of the selected node, a camera cut, a trigger, a fade"));
  if (ImGui::BeginPopup("##addtrack")) {
    nodes::Node* target = tree.find(host.selected);
    if (target && !sq::isSequence(*target)) {
      ImGui::TextDisabled("%s: %s", T(ja, "選んでいるノード", "Selected node"), target->name().c_str());
      const std::string path = target->path();
      for (const std::string& property : sq::animatableProperties(*target)) {
        const bool has = sq::findTrack(data, path, property) != nullptr;
        const std::string label = propertyLabel(ja, target, property) + "  (" + property + ")";
        if (ImGui::MenuItem(label.c_str(), nullptr, has, !has)) {
          sq::Track& t = sq::addTrack(data, path, property);
          sq::setKey(t.keys, snapTime(now), sq::numbersOf(target->get(property)));
          dirty = commit = true;
          showMoment(snapTime(now));
          if (host.status) host.status(target->name() + " の「" + propertyLabel(ja, target, property) + "」のトラックを足しました（今の値でキーを 1 つ打ちました）");
        }
      }
    } else {
      ImGui::TextDisabled("%s", T(ja, "シーンでノードを選ぶと、その位置・回転・色などのトラックを足せます", "Select a node in the scene to add tracks for its properties"));
    }
    ImGui::Separator();
    if (ImGui::BeginMenu(T(ja, "カメラカット（この時間から、このカメラの絵にする）", "Camera cut (from this time, show this camera)"))) {
      auto addCut = [&](const std::string& camera) {
        const float t = snapTime(now);
        data.cuts.erase(std::remove_if(data.cuts.begin(), data.cuts.end(), [&](const sq::CameraCut& c) { return std::abs(c.time - t) < 0.0005f; }),
                        data.cuts.end());
        data.cuts.push_back({t, camera, 0.0f});
        sq::sortByTime(data);
        dirty = commit = true;
      };
      int cameras = 0;
      for (const nodes::Node* n : tree.all()) {
        if (!sq::isCamera(*n)) continue;
        ++cameras;
        if (ImGui::MenuItem(n->path().c_str())) addCut(n->path());
      }
      if (cameras == 0) ImGui::TextDisabled("%s", T(ja, "（カメラがまだありません）", "(no cameras yet)"));
      ImGui::Separator();
      if (!host.view2D && ImGui::MenuItem(T(ja, "今の視点でカメラを作って、ここで切り替える", "New camera at the current view, cut to it here"))) {
        if (nodes::Node* cam = cameraFromView(tree, host.view, "Camera")) addCut(cam->path());
      }
      if (ImGui::MenuItem(T(ja, "ゲームのカメラに戻す", "Back to the game's camera"))) addCut(std::string{});
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(T(ja, "きっかけ（この時間に、音・エフェクトなどを始める）", "Trigger (start a sound, an effect ... at this time)"))) {
      int count = 0;
      for (const nodes::Node* n : tree.all()) {
        if (!canBeSetOff(*n) || n == seq) continue;
        ++count;
        if (ImGui::MenuItem(n->path().c_str(), n->type().c_str())) {
          data.triggers.push_back({snapTime(now), n->path()});
          sq::sortByTime(data);
          dirty = commit = true;
        }
      }
      if (count == 0)
        ImGui::TextDisabled("%s", T(ja, "（音・パーティクル・Tween・タイマー・ほかのシーケンスのノードがまだありません）", "(no sounds, effects, tweens, timers or other sequences yet)"));
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(T(ja, "フェード（暗転）", "Fade"))) {
      auto addFade = [&](float value) {
        const int at = sq::setKey(data.fade, snapTime(now), glm::vec4{value, 0.0f, 0.0f, 0.0f}, sq::Interp::Linear);
        data.fade[static_cast<std::size_t>(at)].interp = sq::Interp::Linear;
        dirty = commit = true;
      };
      if (ImGui::MenuItem(T(ja, "この時間で真っ黒（1）", "Black at this time (1)"))) addFade(1.0f);
      if (ImGui::MenuItem(T(ja, "この時間で見えている（0）", "Clear at this time (0)"))) addFade(0.0f);
      ImGui::TextDisabled("%s", T(ja, "2 つのキーの間で、だんだん変わります", "Between two keys it changes gradually"));
      ImGui::EndMenu();
    }
    ImGui::EndPopup();
  }

  // The toolbar's groups stay on one line while they fit; a narrow panel gets a second line.
  const ImGuiStyle& style = ImGui::GetStyle();
  auto buttonWidth = [&](const char* label) { return ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f; };
  auto group = [&](float width) {
    ImGui::SameLine();
    if (ImGui::GetCursorPosX() + width + 14.0f > ImGui::GetWindowContentRegionMax().x) ImGui::NewLine();
    else ui::toolbarSeparator();
  };

  group(buttonWidth(T(ja, "先頭", "Start")) + buttonWidth(T(ja, "止める", "Stop")) + buttonWidth(T(ja, "末尾", "End")) + buttonWidth(T(ja, "くり返す", "Loop")) + 6.0f);
  if (ImGui::Button(T(ja, "先頭", "Start"))) {
    showMoment(0.0f);
    e.playing = false;
  }
  ImGui::SameLine(0.0f, 2.0f);
  if (e.playing) {
    if (ui::accentButton(T(ja, "止める", "Stop"), p.warning)) e.playing = false;
  } else if (ui::accentButton(T(ja, "再生", "Play"), p.success)) {
    showMoment(now >= duration - 1e-4f ? 0.0f : now);
    e.playing = true;
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "編集中のまま、ビューで再生して確かめる（音は鳴りません。エフェクトは出ます）", "Preview in the view while editing"));
  ImGui::SameLine(0.0f, 2.0f);
  if (ImGui::Button(T(ja, "末尾", "End"))) {
    showMoment(duration);
    e.playing = false;
  }
  ImGui::SameLine(0.0f, 2.0f);
  if (ui::toggleButton(T(ja, "くり返す", "Loop"), e.loop)) e.loop = !e.loop;

  group(78.0f * 2.0f + 24.0f + ImGui::CalcTextSize(T(ja, "0000 コマ目", "frame 0000")).x + style.ItemSpacing.x);
  float timeField = now;
  ImGui::SetNextItemWidth(78.0f);
  if (ImGui::DragFloat("##time", &timeField, 1.0f / static_cast<float>(fps), 0.0f, duration, T(ja, "%.2f 秒", "%.2f s"))) {
    showMoment(snapTime(timeField));
    e.playing = false;
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "今の時間（ドラッグか、ダブルクリックして数字を入れる）", "The time now"));
  ImGui::SameLine(0.0f, 4.0f);
  ImGui::TextDisabled("/");
  ImGui::SameLine(0.0f, 4.0f);
  float lengthField = duration;
  ImGui::SetNextItemWidth(78.0f);
  if (ImGui::DragFloat("##duration", &lengthField, 0.1f, 0.1f, 3600.0f, T(ja, "%.1f 秒", "%.1f s"))) seq->set("duration", lengthField);
  if (ImGui::IsItemDeactivatedAfterEdit() && host.commit) host.commit();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "シーケンスの長さ", "The length of the sequence"));
  ImGui::SameLine();
  const int frameNow = static_cast<int>(std::lround(now * static_cast<float>(fps)));
  if (ja) ui::textDim("%d コマ目", frameNow);
  else ui::textDim("frame %d", frameNow);

  group(buttonWidth(T(ja, "自動キー", "Auto key")) + buttonWidth(T(ja, "カメラで見る", "Through the cameras")) + buttonWidth(T(ja, "吸着", "Snap")) + 4.0f);
  if (e.autoKey) {
    ImGui::PushStyleColor(ImGuiCol_Button, ui::withAlpha(p.accentRed, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentRed);
    ImGui::PushStyleColor(ImGuiCol_Text, p.foregroundHover);
  }
  const bool autoKeyWas = e.autoKey;
  if (ImGui::Button(T(ja, "自動キー", "Auto key"))) e.autoKey = !e.autoKey;
  if (autoKeyWas) ImGui::PopStyleColor(3);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T(ja, "オンの間、トラックがある値をビューやインスペクターで変えると、今の時間のキーになります", "While on, changing a tracked value sets a key at the time now"));
  ImGui::SameLine(0.0f, 2.0f);
  if (ui::toggleButton(T(ja, "カメラで見る", "Through the cameras"), e.throughCamera)) {
    e.throughCamera = !e.throughCamera;
    if (e.throughCamera) showMoment(now);
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "ビューを、カメラカットで選ばれているカメラの絵にします", "The view shows the camera chosen by the camera cuts"));
  ImGui::SameLine(0.0f, 2.0f);
  if (ui::toggleButton(T(ja, "吸着", "Snap"), st.snap)) st.snap = !st.snap;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "時間をコマ（1 秒のコマ数）に合わせる", "Times stick to whole frames"));

  if (st.fittedFor != seq->id()) {  // another sequence: show all of it
    st.fittedFor = seq->id();
    st.autoFit = true;
  }
  {
    const char* fitLabel = T(ja, "全体", "Fit");
    const char* backLabel = T(ja, "置いた状態に戻す", "Back to as placed");
    float w = buttonWidth(fitLabel);
    if (e.showing) w += buttonWidth(backLabel) + style.ItemSpacing.x;
    const float x = ImGui::GetWindowContentRegionMax().x - w;
    ImGui::SameLine();
    if (x > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(x);  // at the right end
    else ImGui::NewLine();
    if (e.showing) {
      if (ui::accentButton(backLabel, p.warning)) e.hide(tree);
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T(ja, "ビューに出しているこの瞬間をやめて、置いたときの状態に戻します（保存されるのは、いつも置いた状態です）",
                                  "Stops showing this moment: the scene is as it was placed (that is what is saved)"));
      ImGui::SameLine();
    }
    if (ui::toggleButton(fitLabel, st.autoFit)) st.autoFit = true;
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "シーケンス全体がいつも見えるようにする\n（Ctrl+ホイールで拡大、Shift+ホイールか中ボタンのドラッグで横に動かすと、解除されます）",
                                "Keep the whole sequence in view (Ctrl+wheel zooms, Shift+wheel or middle drag pans)"));
  }

  // ---------------------------------------------------------------- layout of the tracks area
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float rowH = ImGui::GetFrameHeight() + 2.0f;
  const float rulerH = rowH;
  const float stripH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 2.0f;
  const float labelW = std::clamp(avail.x * 0.26f, 150.0f, 300.0f);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float tlX = origin.x + labelW;
  const float tlW = std::max(60.0f, avail.x - labelW);
  if (st.autoFit) {  // the whole sequence, whatever the panel's width and the sequence's length become
    st.zoom = std::clamp((tlW - kPad * 2.0f - 14.0f) / duration, 4.0f, 4000.0f);
    st.scroll = 0.0f;
  }
  auto timeToX = [&](float t) { return tlX + kPad + (t - st.scroll) * st.zoom; };
  auto xToTime = [&](float x) { return (x - tlX - kPad) / st.zoom + st.scroll; };
  const float rowsH = std::max(rowH * 2.0f, avail.y - rulerH - stripH);
  const ImVec2 areaMin{tlX, origin.y}, areaMax{tlX + tlW, origin.y + rulerH + rowsH};
  const bool overTimeline = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && io.MousePos.x >= areaMin.x && io.MousePos.x < areaMax.x &&
                            io.MousePos.y >= areaMin.y && io.MousePos.y < areaMax.y;
  bool zoomedByWheel = false;
  if (overTimeline) {
    if (io.KeyCtrl && io.MouseWheel != 0.0f) {  // zoom around the mouse
      const float at = xToTime(io.MousePos.x);
      st.zoom = std::clamp(st.zoom * std::pow(1.2f, io.MouseWheel), 4.0f, 4000.0f);
      st.scroll = at - (io.MousePos.x - tlX - kPad) / st.zoom;
      zoomedByWheel = true;
      st.autoFit = false;
    } else if (io.KeyShift && io.MouseWheel != 0.0f) {
      st.scroll -= io.MouseWheel * 80.0f / st.zoom;
      zoomedByWheel = true;
      st.autoFit = false;
    }
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 1.0f)) {
      st.scroll -= io.MouseDelta.x / st.zoom;
      st.autoFit = false;
    }
  }
  if (e.playing && (timeToX(now) > tlX + tlW - 24.0f || timeToX(now) < tlX)) st.scroll = now - (tlW * 0.15f) / st.zoom;  // follow the playhead
  st.scroll = std::clamp(st.scroll, 0.0f, std::max(0.0f, duration + 2.0f));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImU32 colLine = ui::toU32(p.dropdownOutline);
  const ImU32 colHead = e.showing ? ui::toU32(p.accentRed) : ui::toU32(p.hover2);

  // ---------------------------------------------------------------- ruler
  dl->AddRectFilled(origin, {origin.x + avail.x, origin.y + rulerH}, ui::toU32(p.header));
  dl->AddText({origin.x + 8.0f, origin.y + (rulerH - ImGui::GetTextLineHeight()) * 0.5f}, ui::toU32(p.foregroundDim), T(ja, "トラック", "Tracks"));
  ImGui::SetCursorScreenPos({tlX, origin.y});
  ImGui::InvisibleButton("##ruler", {tlW, rulerH});
  if (ImGui::IsItemActive()) {  // click or drag on the ruler: the playhead goes there, the scene shows that moment
    showMoment(snapTime(xToTime(io.MousePos.x)));
    e.playing = false;
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "クリック・ドラッグで時間を動かす（ビューがその瞬間になります）", "Click or drag: move the time"));
  {
    dl->PushClipRect({tlX, origin.y}, {tlX + tlW, origin.y + rulerH}, true);
    // numbered ticks at least 64 pixels apart, small ticks between them
    static const float steps[] = {0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f, 60.0f, 120.0f, 300.0f, 600.0f};
    float major = steps[std::size(steps) - 1];
    for (float s : steps) {
      if (s * st.zoom >= 64.0f) {
        major = s;
        break;
      }
    }
    const float minor = major / 5.0f;
    const float first = std::floor(st.scroll / minor) * minor;
    for (float t = first; timeToX(t) < tlX + tlW; t += minor) {
      if (t < -1e-4f) continue;
      const float x = std::floor(timeToX(t)) + 0.5f;
      const bool big = std::abs(t / major - std::round(t / major)) < 1e-3f;
      dl->AddLine({x, origin.y + (big ? rulerH * 0.45f : rulerH * 0.72f)}, {x, origin.y + rulerH}, colLine);
      if (big) {
        char label[24];
        const double seconds = static_cast<double>(std::round(t / major) * major);
        if (major < 1.0f) std::snprintf(label, sizeof(label), "%.2f", seconds);
        else std::snprintf(label, sizeof(label), "%.0f", seconds);
        dl->AddText({x + 3.0f, origin.y + 1.0f}, ui::toU32(p.foregroundDim), label);
      }
    }
    // where the sequence ends
    const float endX = std::floor(timeToX(duration)) + 0.5f;
    dl->AddLine({endX, origin.y}, {endX, origin.y + rulerH}, ui::toU32(p.accentRed, 0.8f), 2.0f);
    // the playhead's handle with the frame number
    const float hx = std::floor(timeToX(now)) + 0.5f;
    char frame[16];
    std::snprintf(frame, sizeof(frame), "%d", static_cast<int>(std::lround(now * static_cast<float>(fps))));
    const float fw = ImGui::CalcTextSize(frame).x + 8.0f;
    dl->AddRectFilled({hx - fw * 0.5f, origin.y + 1.0f}, {hx + fw * 0.5f, origin.y + rulerH - 4.0f}, colHead, 3.0f);
    dl->AddTriangleFilled({hx - 4.0f, origin.y + rulerH - 4.0f}, {hx + 4.0f, origin.y + rulerH - 4.0f}, {hx, origin.y + rulerH}, colHead);
    dl->AddText({hx - fw * 0.5f + 4.0f, origin.y + 1.0f + (rulerH - 5.0f - ImGui::GetTextLineHeight()) * 0.5f}, IM_COL32(255, 255, 255, 255), frame);
    dl->PopClipRect();
  }

  // ---------------------------------------------------------------- rows
  ImGui::SetCursorScreenPos({origin.x, origin.y + rulerH});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
  ImGui::PushStyleColor(ImGuiCol_ChildBg, p.recessed);
  ImGui::BeginChild("##rows", {avail.x, rowsH}, ImGuiChildFlags_None, ImGuiWindowFlags_None);
  if (zoomedByWheel) ImGui::SetScrollY(st.rowsScrollY);  // the wheel was for the zoom, not for scrolling the rows
  else st.rowsScrollY = ImGui::GetScrollY();
  ImDrawList* rdl = ImGui::GetWindowDrawList();
  const ImVec2 rowsOrigin = ImGui::GetCursorScreenPos();
  const ImVec2 childMin = ImGui::GetWindowPos(), childMax{childMin.x + ImGui::GetWindowSize().x, childMin.y + ImGui::GetWindowSize().y};
  float y = rowsOrigin.y;
  int rowCount = 0;
  const ImU32 colKey = ui::toU32(p.foreground), colKeyLine = IM_COL32(0, 0, 0, 200), colKeySel = ui::toU32(p.warning);

  // One row: its background, and the clip rectangle of its part of the timeline.
  auto beginRow = [&](bool heading) {
    const ImU32 bg = heading ? ui::toU32(p.header, 0.55f) : (rowCount % 2 ? IM_COL32(255, 255, 255, 5) : IM_COL32(0, 0, 0, 0));
    rdl->AddRectFilled({origin.x, y}, {origin.x + avail.x, y + rowH}, bg);
    rdl->AddRectFilled({origin.x, y}, {tlX, y + rowH}, ui::toU32(p.panel, heading ? 0.0f : 0.85f));
    const float endX = timeToX(duration);
    if (endX < tlX + tlW) rdl->AddRectFilled({std::max(tlX, endX), y}, {tlX + tlW, y + rowH}, IM_COL32(0, 0, 0, 70));  // after the end
    ++rowCount;
  };
  auto endRow = [&] {
    rdl->AddLine({origin.x, y + rowH - 0.5f}, {origin.x + avail.x, y + rowH - 0.5f}, IM_COL32(0, 0, 0, 60));
    y += rowH;
  };
  auto labelText = [&](float indent, const ImVec4& color, const std::string& text, float maxRight) {
    rdl->PushClipRect({origin.x, y}, {std::max(origin.x, maxRight), y + rowH}, true);
    rdl->AddText({origin.x + indent, y + (rowH - ImGui::GetTextLineHeight()) * 0.5f}, ui::toU32(color), text.c_str());
    rdl->PopClipRect();
  };
  // A mark on the timeline that can be selected and dragged along time. Returns its x (for drawing).
  // onMove(time) / menu() are called for the mark that is being moved / right clicked.
  auto mark = [&](const Selection& me, float time, const std::function<void(float)>& onMove, const std::function<void()>& menu,
                  const std::string& tip, const std::function<void()>& onDoubleClick) {
    const bool beingDragged = st.dragging && st.dragWhat == me;
    const float x = std::floor(timeToX(beingDragged ? st.dragTime : time)) + 0.5f;
    if (x < tlX - 10.0f || x > tlX + tlW + 10.0f) return x;
    ImGui::SetCursorScreenPos({x - 6.0f, y});
    ImGui::InvisibleButton("##mark", {12.0f, rowH});
    if (ImGui::IsItemActivated()) st.sel = me;
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
      st.dragging = true;
      st.dragWhat = me;
      st.dragTime = snapTime(xToTime(io.MousePos.x));
    }
    if (ImGui::IsItemDeactivated() && beingDragged) {
      st.dragging = false;
      const float to = st.dragTime;
      if (std::abs(to - time) > 1e-5f) later = [onMove, to] { onMove(to); };
    }
    if (ImGui::IsItemHovered()) {
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && onDoubleClick) onDoubleClick();
      ImGui::SetTooltip("%s", tip.c_str());
    }
    if (ImGui::BeginPopupContextItem("##markmenu")) {
      st.sel = me;
      menu();
      ImGui::EndPopup();
    }
    return x;
  };
  // Keeps the selection on a key after it moved to another time.
  auto moveKey = [&](std::vector<sq::Key>& keys, int index, float to, Selection sel) {
    if (index < 0 || index >= static_cast<int>(keys.size())) return;
    const sq::Key k = keys[static_cast<std::size_t>(index)];
    keys.erase(keys.begin() + index);
    const int at = sq::setKey(keys, to, k.value, k.interp);
    keys[static_cast<std::size_t>(at)].interp = k.interp;
    sel.index = at;
    st.sel = sel;
    dirty = commit = true;
  };

  // -- camera cuts: one bar per cut, to the next cut
  if (!data.cuts.empty()) {
    beginRow(false);
    labelText(8.0f, p.accentPink, T(ja, "カメラカット", "Camera cuts"), tlX - 4.0f);
    rdl->PushClipRect({tlX, y}, {tlX + tlW, y + rowH}, true);
    for (std::size_t i = 0; i < data.cuts.size(); ++i) {
      const sq::CameraCut& c = data.cuts[i];
      const Selection me{Selection::Kind::Cut, -1, static_cast<int>(i)};
      const bool dragged = st.dragging && st.dragWhat == me;
      const float x0 = timeToX(dragged ? st.dragTime : c.time);
      const float x1 = timeToX(i + 1 < data.cuts.size() ? data.cuts[i + 1].time : std::max(duration, c.time));
      const bool own = c.camera.empty();
      const nodes::Node* cam = own ? nullptr : tree.findByPath(c.camera);
      const ImVec4 base = own ? p.accentGray : (cam ? (i % 2 ? p.accentPink : p.accentPurple) : p.error);
      rdl->AddRectFilled({x0, y + 2.0f}, {std::max(x0 + 2.0f, x1 - 1.0f), y + rowH - 2.0f}, ui::toU32(base, st.sel == me ? 0.75f : 0.42f), 2.0f);
      if (c.blend > 0.0f) {  // the glide in: a dark slope at the start, as long as the glide
        const float xb = std::min(timeToX((dragged ? st.dragTime : c.time) + c.blend), x1);
        rdl->AddTriangleFilled({x0, y + 2.0f}, {xb, y + 2.0f}, {x0, y + rowH - 2.0f}, IM_COL32(0, 0, 0, 120));
      }
      const std::string name = own ? std::string(T(ja, "ゲームのカメラ", "Game camera")) : (cam ? cam->name() : leafName(c.camera) + T(ja, "（見つかりません）", " (missing)"));
      rdl->PushClipRect({x0, y}, {std::max(x0, x1 - 2.0f), y + rowH}, true);
      rdl->AddText({x0 + 9.0f, y + (rowH - ImGui::GetTextLineHeight()) * 0.5f}, IM_COL32(255, 255, 255, 235), name.c_str());
      rdl->PopClipRect();
      ImGui::PushID(static_cast<int>(1000 + i));
      const int index = static_cast<int>(i);
      const float x = mark(
          me, c.time,
          [&, index](float to) {
            if (index >= static_cast<int>(data.cuts.size())) return;
            sq::CameraCut moved = data.cuts[static_cast<std::size_t>(index)];
            moved.time = to;
            data.cuts.erase(data.cuts.begin() + index);
            data.cuts.push_back(moved);
            sq::sortByTime(data);
            for (std::size_t k = 0; k < data.cuts.size(); ++k)
              if (data.cuts[k] == moved) st.sel = {Selection::Kind::Cut, -1, static_cast<int>(k)};
            dirty = commit = true;
          },
          [&, index] {
            if (ImGui::MenuItem(T(ja, "この時間へ", "Go to this time"))) showMoment(data.cuts[static_cast<std::size_t>(index)].time);
            if (ImGui::MenuItem(T(ja, "消す", "Delete"))) later = [&, index] {
              data.cuts.erase(data.cuts.begin() + index);
              st.sel = {};
              dirty = commit = true;
            };
          },
          name + "  " + secondsText(c.time) + T(ja, " 秒から", " s"), [&, index] { showMoment(data.cuts[static_cast<std::size_t>(index)].time); });
      ImGui::PopID();
      rdl->AddRectFilled({x - 2.0f, y + 2.0f}, {x + 2.0f, y + rowH - 2.0f}, st.sel == me ? colKeySel : IM_COL32(255, 255, 255, 200));
    }
    rdl->PopClipRect();
    endRow();
  }

  // -- fade: how black the picture is, as a dark hill, with its keys
  if (!data.fade.empty()) {
    beginRow(false);
    labelText(8.0f, p.foreground, T(ja, "フェード（暗転）", "Fade"), tlX - 60.0f);
    {
      const char* keyLabel = T(ja, "キー", "Key");
      const float bw = ImGui::CalcTextSize(keyLabel).x + 12.0f;
      ImGui::SetCursorScreenPos({tlX - bw - 6.0f, y + 1.0f});
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{6.0f, 1.0f});
      if (ImGui::Button((std::string(keyLabel) + "##fadekey").c_str(), {bw, rowH - 2.0f})) {
        const int at = sq::setKey(data.fade, snapTime(now), glm::vec4{sq::fadeAt(data, now), 0.0f, 0.0f, 0.0f}, sq::Interp::Linear);
        st.sel = {Selection::Kind::Fade, -1, at};
        dirty = commit = true;
      }
      ImGui::PopStyleVar();
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "今の時間にフェードのキーを打つ（値は下で変える）", "A fade key at the time now"));
    }
    rdl->PushClipRect({tlX, y}, {tlX + tlW, y + rowH}, true);
    const float top = y + 3.0f, bottom = y + rowH - 3.0f;
    float px = tlX, pv = sq::fadeAt(data, xToTime(tlX));
    for (float x = tlX + 4.0f; x <= tlX + tlW + 4.0f; x += 4.0f) {  // the curve in small steps
      const float v = sq::fadeAt(data, xToTime(x));
      if (pv > 0.001f || v > 0.001f)
        rdl->AddQuadFilled({px, bottom}, {px, bottom - (bottom - top) * pv}, {x, bottom - (bottom - top) * v}, {x, bottom}, IM_COL32(0, 0, 0, 200));
      rdl->AddLine({px, bottom - (bottom - top) * pv}, {x, bottom - (bottom - top) * v}, ui::toU32(p.foregroundDim), 1.0f);
      px = x;
      pv = v;
    }
    for (std::size_t i = 0; i < data.fade.size(); ++i) {
      const sq::Key& k = data.fade[i];
      const Selection me{Selection::Kind::Fade, -1, static_cast<int>(i)};
      const int index = static_cast<int>(i);
      ImGui::PushID(static_cast<int>(2000 + i));
      const float x = mark(
          me, k.time, [&, index, me](float to) { moveKey(data.fade, index, to, me); },
          [&, index] {
            if (ImGui::MenuItem(T(ja, "この時間へ", "Go to this time"))) showMoment(data.fade[static_cast<std::size_t>(index)].time);
            if (ImGui::MenuItem(T(ja, "消す", "Delete"))) later = [&, index] {
              data.fade.erase(data.fade.begin() + index);
              st.sel = {};
              dirty = commit = true;
            };
          },
          secondsText(k.time) + T(ja, " 秒  黒さ ", " s  black ") + secondsText(k.value.x), [&, index] { showMoment(data.fade[static_cast<std::size_t>(index)].time); });
      ImGui::PopID();
      drawKey(rdl, {x, y + rowH * 0.5f}, k.interp, st.sel == me ? colKeySel : colKey, colKeyLine);
    }
    rdl->PopClipRect();
    endRow();
  }

  // -- triggers: a flag with the name of what starts
  if (!data.triggers.empty()) {
    beginRow(false);
    labelText(8.0f, p.accentOrange, T(ja, "きっかけ", "Triggers"), tlX - 4.0f);
    rdl->PushClipRect({tlX, y}, {tlX + tlW, y + rowH}, true);
    for (std::size_t i = 0; i < data.triggers.size(); ++i) {
      const sq::Trigger& t = data.triggers[i];
      const Selection me{Selection::Kind::Trigger, -1, static_cast<int>(i)};
      const int index = static_cast<int>(i);
      const nodes::Node* target = tree.findByPath(t.target);
      const std::string name = target ? target->name() : leafName(t.target) + T(ja, "（見つかりません）", " (missing)");
      ImGui::PushID(static_cast<int>(3000 + i));
      const float x = mark(
          me, t.time,
          [&, index](float to) {
            if (index >= static_cast<int>(data.triggers.size())) return;
            sq::Trigger moved = data.triggers[static_cast<std::size_t>(index)];
            moved.time = to;
            data.triggers.erase(data.triggers.begin() + index);
            data.triggers.push_back(moved);
            sq::sortByTime(data);
            for (std::size_t k = 0; k < data.triggers.size(); ++k)
              if (data.triggers[k] == moved) st.sel = {Selection::Kind::Trigger, -1, static_cast<int>(k)};
            dirty = commit = true;
          },
          [&, index] {
            if (ImGui::MenuItem(T(ja, "この時間へ", "Go to this time"))) showMoment(data.triggers[static_cast<std::size_t>(index)].time);
            if (ImGui::MenuItem(T(ja, "消す", "Delete"))) later = [&, index] {
              data.triggers.erase(data.triggers.begin() + index);
              st.sel = {};
              dirty = commit = true;
            };
          },
          name + "  " + secondsText(t.time) + T(ja, " 秒に始める", " s"), [&, index] { showMoment(data.triggers[static_cast<std::size_t>(index)].time); });
      ImGui::PopID();
      const ImU32 col = st.sel == me ? colKeySel : ui::toU32(target ? p.accentOrange : p.error);
      rdl->AddLine({x, y + 2.0f}, {x, y + rowH - 2.0f}, col, 2.0f);
      rdl->AddTriangleFilled({x, y + 3.0f}, {x + 8.0f, y + 7.0f}, {x, y + 11.0f}, col);
      rdl->AddText({x + 11.0f, y + (rowH - ImGui::GetTextLineHeight()) * 0.5f}, ui::toU32(p.foreground), name.c_str());
    }
    rdl->PopClipRect();
    endRow();
  }

  // -- the animated nodes, each with its properties
  std::string rowsOf;  // the node whose rows are being drawn
  for (std::size_t ti = 0; ti < data.tracks.size(); ++ti) {
    sq::Track& track = data.tracks[ti];
    nodes::Node* target = tree.findByPath(track.target);
    const int trackIndex = static_cast<int>(ti);
    ImGui::PushID(static_cast<int>(10000 + ti));
    if (ti == 0 || track.target != rowsOf) {  // the node's own row
      rowsOf = track.target;
      beginRow(true);
      ImGui::SetCursorScreenPos({origin.x + 4.0f, y});
      ImGui::PushStyleColor(ImGuiCol_Text, target ? p.foregroundHeader : p.warning);
      ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2{0.0f, 0.5f});
      const std::string name = target ? target->name() : leafName(track.target) + T(ja, "（見つかりません）", " (missing)");
      if (ImGui::Selectable((name + "##node").c_str(), target && target->id() == host.selected, ImGuiSelectableFlags_None, {labelW - 8.0f, rowH - 1.0f}) && target &&
          host.select)
        host.select(target->id());
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s\n%s", track.target.c_str(),
                          target ? T(ja, "クリックで、シーンのこのノードを選ぶ", "Click: select this node")
                                 : T(ja, "このパスのノードがありません。右クリックで、選んでいるノードに付け替えられます", "No node at this path. Right click: use the selected node"));
      if (ImGui::BeginPopupContextItem("##nodemenu")) {
        const nodes::Node* chosen = tree.find(host.selected);
        if (ImGui::MenuItem(T(ja, "選んでいるノードに付け替える", "Use the selected node instead"), nullptr, false, chosen && !sq::isSequence(*chosen))) {
          const std::string from = track.target, to = chosen->path();
          later = [&, from, to] {
            for (sq::Track& t : data.tracks)
              if (t.target == from) t.target = to;
            dirty = commit = true;
          };
        }
        if (ImGui::MenuItem(T(ja, "このノードのトラックを全部消す", "Delete all tracks of this node"))) {
          const std::string from = track.target;
          later = [&, from] {
            data.tracks.erase(std::remove_if(data.tracks.begin(), data.tracks.end(), [&](const sq::Track& t) { return t.target == from; }), data.tracks.end());
            st.sel = {};
            dirty = commit = true;
          };
        }
        ImGui::EndPopup();
      }
      endRow();
    }

    beginRow(false);
    const nodes::ValueType type = target && sq::hasProperty(*target, track.property) ? sq::propertyType(*target, track.property) : nodes::ValueType::Vec3;
    const bool usable = target && sq::hasProperty(*target, track.property) && sq::canAnimate(type);
    const ImVec4 color = trackColor(track.property, type);
    // the label side: on / off, the property's name, "key"
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{2.0f, 1.0f});
    ImGui::SetCursorScreenPos({origin.x + 18.0f, y + 1.0f});
    bool enabled = track.enabled;
    if (ImGui::Checkbox("##on", &enabled)) {
      track.enabled = enabled;
      dirty = commit = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "オフにすると、このトラックは動かしません", "Off: this track does nothing"));
    ImGui::PopStyleVar();
    const char* keyLabel = T(ja, "キー", "Key");
    const float bw = ImGui::CalcTextSize(keyLabel).x + 12.0f;
    rdl->AddRectFilled({origin.x + 42.0f, y + 6.0f}, {origin.x + 46.0f, y + rowH - 6.0f}, ui::toU32(color));
    labelText(52.0f, usable ? (track.enabled ? p.foreground : p.foregroundDim) : p.warning,
              propertyLabel(ja, target, track.property) + (usable || !target ? "" : T(ja, "（このプロパティはありません）", " (no such property)")), tlX - bw - 10.0f);
    ImGui::SetCursorScreenPos({origin.x + 48.0f, y});
    ImGui::InvisibleButton("##label", {std::max(4.0f, labelW - 48.0f - bw - 10.0f), rowH});
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s.%s\n%s", track.target.c_str(), track.property.c_str(), T(ja, "右クリックでメニュー", "Right click for the menu"));
    if (ImGui::BeginPopupContextItem("##trackmenu")) {
      if (ImGui::MenuItem(T(ja, "このトラックを消す", "Delete this track"))) later = [&, trackIndex] {
        data.tracks.erase(data.tracks.begin() + trackIndex);
        st.sel = {};
        dirty = commit = true;
      };
      ImGui::EndPopup();
    }
    ImGui::BeginDisabled(!usable);
    ImGui::SetCursorScreenPos({tlX - bw - 6.0f, y + 1.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{6.0f, 1.0f});
    if (ImGui::Button(keyLabel, {bw, rowH - 2.0f}) && usable) {  // a key at the time now, with the value the node has now
      const int at = sq::setKey(track.keys, snapTime(now), sq::numbersOf(target->get(track.property)));
      st.sel = {Selection::Kind::Key, trackIndex, at};
      dirty = commit = true;
      showMoment(snapTime(now));
    }
    ImGui::PopStyleVar();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", T(ja, "今の時間に、このノードの今の値でキーを打つ", "A key at the time now, with the node's value now"));

    // the timeline side: a bar from the first to the last key, and the keys
    ImGui::SetCursorScreenPos({tlX, y});
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##lane", {tlW, rowH});
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && usable) {
      // a key on the curve: the value the track has there already (not on top of a key that is there)
      const float t = snapTime(xToTime(io.MousePos.x));
      if (sq::keyAt(track.keys, xToTime(io.MousePos.x), 8.0f / st.zoom) < 0 && sq::keyAt(track.keys, t) < 0) {
        const glm::vec4 v = type == nodes::ValueType::Bool ? sq::evaluateStepped(track.keys, t) : sq::evaluate(track.keys, t);
        later = [&, trackIndex, t, v] {
          const int at = sq::setKey(data.tracks[static_cast<std::size_t>(trackIndex)].keys, t, v);
          st.sel = {Selection::Kind::Key, trackIndex, at};
          dirty = commit = true;
        };
      }
    } else if (ImGui::IsItemClicked()) {
      st.sel = {};
    }
    rdl->PushClipRect({tlX, y}, {tlX + tlW, y + rowH}, true);
    if (!track.keys.empty()) {
      const float x0 = timeToX(track.keys.front().time), x1 = timeToX(track.keys.back().time);
      rdl->AddRectFilled({x0, y + rowH * 0.5f - 3.0f}, {std::max(x0 + 1.0f, x1), y + rowH * 0.5f + 3.0f}, ui::toU32(color, track.enabled ? 0.38f : 0.15f), 2.0f);
    }
    const int count = sq::numberCount(type);
    for (std::size_t ki = 0; ki < track.keys.size(); ++ki) {
      const sq::Key& k = track.keys[ki];
      const Selection me{Selection::Kind::Key, trackIndex, static_cast<int>(ki)};
      const int index = static_cast<int>(ki);
      ImGui::PushID(static_cast<int>(ki));
      const float x = mark(
          me, k.time, [&, trackIndex, index, me](float to) { moveKey(data.tracks[static_cast<std::size_t>(trackIndex)].keys, index, to, me); },
          [&, trackIndex, index] {
            sq::Key& key = data.tracks[static_cast<std::size_t>(trackIndex)].keys[static_cast<std::size_t>(index)];
            if (ImGui::MenuItem(T(ja, "この時間へ", "Go to this time"))) showMoment(key.time);
            ImGui::Separator();
            ImGui::TextDisabled("%s", T(ja, "ここから次のキーまで", "From here to the next key"));
            for (sq::Interp i : {sq::Interp::Cubic, sq::Interp::Linear, sq::Interp::Constant}) {
              if (ImGui::MenuItem(interpLabel(ja, i), nullptr, key.interp == i)) {
                key.interp = i;
                dirty = commit = true;
              }
            }
            ImGui::Separator();
            if (ImGui::MenuItem(T(ja, "消す", "Delete"))) later = [&, trackIndex, index] {
              auto& keys = data.tracks[static_cast<std::size_t>(trackIndex)].keys;
              keys.erase(keys.begin() + index);
              st.sel = {};
              dirty = commit = true;
            };
          },
          secondsText(k.time) + T(ja, " 秒 = ", " s = ") + numbersText(k.value, count) + "\n" + interpLabel(ja, k.interp), [&, trackIndex, index] {
            showMoment(data.tracks[static_cast<std::size_t>(trackIndex)].keys[static_cast<std::size_t>(index)].time);
          });
      ImGui::PopID();
      drawKey(rdl, {x, y + rowH * 0.5f}, k.interp, st.sel == me ? colKeySel : (track.enabled ? colKey : ui::toU32(p.foregroundDim)), colKeyLine);
    }
    rdl->PopClipRect();
    endRow();
    ImGui::PopID();
  }

  if (data.empty()) {
    ImGui::SetCursorScreenPos({origin.x + 12.0f, y + 10.0f});
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(120.0f, avail.x - 32.0f));
    ImGui::TextDisabled("%s", T(ja,
                                "まだ何もありません。シーンでノード（ドア・ライト・カメラなど）を選んで、上の「+ トラック」からプロパティを選ぶと、その動きを足せます。\n"
                                "カメラの切り替え・音やエフェクトのきっかけ・暗転も「+ トラック」から足します。",
                                "Nothing yet. Select a node in the scene and pick one of its properties from \"+ Track\"."));
    ImGui::PopTextWrapPos();
    y += rowH * 3.0f;
  }
  // the area's full height (for scrolling), then the playhead over everything
  ImGui::SetCursorScreenPos({origin.x, y});
  ImGui::Dummy({1.0f, 4.0f});
  {
    rdl->PushClipRect({tlX, childMin.y}, {tlX + tlW, childMax.y}, false);
    const float hx = std::floor(timeToX(now)) + 0.5f;
    rdl->AddLine({hx, childMin.y}, {hx, childMax.y}, colHead, 1.5f);
    const float endX = std::floor(timeToX(duration)) + 0.5f;
    rdl->AddLine({endX, childMin.y}, {endX, childMax.y}, ui::toU32(p.accentRed, 0.35f), 1.0f);
    rdl->PopClipRect();
    rdl->AddLine({tlX - 0.5f, childMin.y}, {tlX - 0.5f, childMax.y}, IM_COL32(0, 0, 0, 160));
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  if (later) later();

  // ---------------------------------------------------------------- the selected item, in one line
  ImGui::Spacing();
  ImGui::AlignTextToFramePadding();
  const float fieldW = 78.0f;
  // The time of the selected item: typed or dragged, applied when the edit is finished.
  auto timeField2 = [&](float current) -> std::optional<float> {
    float t = st.stripActive ? st.stripTime : current;
    ImGui::SetNextItemWidth(fieldW);
    const bool edited = ImGui::DragFloat("##itemtime", &t, 1.0f / static_cast<float>(fps), 0.0f, duration, T(ja, "%.2f 秒", "%.2f s"));
    const bool active = ImGui::IsItemActive();
    if (active && !st.stripActive) st.stripTime = current;  // the edit starts from where the item is
    if (edited) st.stripTime = t;
    st.stripActive = active;
    if (ImGui::IsItemDeactivatedAfterEdit()) return snapTime(st.stripTime);
    return std::nullopt;
  };
  Selection sel = st.sel;
  auto validKey = [&] { return sel.track >= 0 && sel.track < static_cast<int>(data.tracks.size()) && sel.index >= 0 &&
                               sel.index < static_cast<int>(data.tracks[static_cast<std::size_t>(sel.track)].keys.size()); };
  if (sel.kind == Selection::Kind::Key && validKey()) {
    sq::Track& track = data.tracks[static_cast<std::size_t>(sel.track)];
    sq::Key& k = track.keys[static_cast<std::size_t>(sel.index)];
    const nodes::Node* target = tree.findByPath(track.target);
    const nodes::ValueType type = target && sq::hasProperty(*target, track.property) ? sq::propertyType(*target, track.property) : nodes::ValueType::Vec3;
    ImGui::TextColored(p.warning, "%s", T(ja, "キー", "Key"));
    ImGui::SameLine();
    ui::textDim("%s / %s", leafName(track.target).c_str(), propertyLabel(ja, target, track.property).c_str());
    ImGui::SameLine();
    if (auto to = timeField2(k.time)) moveKey(track.keys, sel.index, *to, sel);
    ImGui::SameLine();
    ImGui::TextUnformatted(T(ja, "値", "Value"));
    ImGui::SameLine();
    if (sel == st.sel && validKey()) {  // (the key may just have moved)
      sq::Key& key = track.keys[static_cast<std::size_t>(st.sel.index)];
      bool changed = false, finished = false;
      switch (type) {
        case nodes::ValueType::Bool: {
          bool on = key.value.x >= 0.5f;
          if (ImGui::Checkbox("##keyvalue", &on)) {
            key.value.x = on ? 1.0f : 0.0f;
            changed = finished = true;
          }
          break;
        }
        case nodes::ValueType::Color:
          ImGui::SetNextItemWidth(220.0f);
          changed = ImGui::ColorEdit4("##keyvalue", glm::value_ptr(key.value), ImGuiColorEditFlags_AlphaBar);
          finished = ImGui::IsItemDeactivatedAfterEdit();
          break;
        default: {
          const int n = sq::numberCount(type);
          ImGui::SetNextItemWidth(fieldW * static_cast<float>(n));
          const float speed = track.property == "rotation_degrees" ? 0.5f : (type == nodes::ValueType::Int ? 0.2f : 0.02f);
          changed = ImGui::DragScalarN("##keyvalue", ImGuiDataType_Float, glm::value_ptr(key.value), n, speed, nullptr, nullptr, "%.3g");
          finished = ImGui::IsItemDeactivatedAfterEdit();
          break;
        }
      }
      if (changed) dirty = true;
      if (finished) dirty = commit = true;
      ImGui::SameLine();
      ImGui::SetNextItemWidth(210.0f);
      if (interpCombo(ja, "##keyinterp", key.interp)) dirty = commit = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "このキーから次のキーまでの進み方", "How the value goes from this key to the next"));
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "消す", "Delete"))) {
        track.keys.erase(track.keys.begin() + st.sel.index);
        st.sel = {};
        dirty = commit = true;
      }
    }
  } else if (sel.kind == Selection::Kind::Cut && sel.index >= 0 && sel.index < static_cast<int>(data.cuts.size())) {
    sq::CameraCut& c = data.cuts[static_cast<std::size_t>(sel.index)];
    ImGui::TextColored(p.accentPink, "%s", T(ja, "カメラカット", "Camera cut"));
    ImGui::SameLine();
    if (auto to = timeField2(c.time)) {
      sq::CameraCut moved = c;
      moved.time = *to;
      data.cuts.erase(data.cuts.begin() + sel.index);
      data.cuts.push_back(moved);
      sq::sortByTime(data);
      for (std::size_t k = 0; k < data.cuts.size(); ++k)
        if (data.cuts[k] == moved) st.sel = {Selection::Kind::Cut, -1, static_cast<int>(k)};
      dirty = commit = true;
    } else {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(220.0f);
      if (ImGui::BeginCombo("##cutcamera", c.camera.empty() ? T(ja, "ゲームのカメラ", "Game camera") : c.camera.c_str())) {
        if (ImGui::Selectable(T(ja, "ゲームのカメラ", "Game camera"), c.camera.empty())) {
          c.camera.clear();
          dirty = commit = true;
        }
        for (const nodes::Node* n : tree.all()) {
          if (!sq::isCamera(*n)) continue;
          const std::string path = n->path();
          if (ImGui::Selectable(path.c_str(), path == c.camera)) {
            c.camera = path;
            dirty = commit = true;
          }
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      ImGui::TextUnformatted(T(ja, "なめらかに移る秒数", "Glide"));
      ImGui::SameLine();
      ImGui::SetNextItemWidth(fieldW);
      if (ImGui::DragFloat("##cutblend", &c.blend, 0.05f, 0.0f, 60.0f, T(ja, "%.2f 秒", "%.2f s"))) {
        c.blend = std::max(0.0f, c.blend);
        dirty = true;
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) dirty = commit = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "0 ならパッと切り替わる。大きくすると、前のカメラからなめらかに移る", "0 = a hard cut. More: glides from the camera before"));
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "消す", "Delete"))) {
        data.cuts.erase(data.cuts.begin() + sel.index);
        st.sel = {};
        dirty = commit = true;
      }
    }
  } else if (sel.kind == Selection::Kind::Trigger && sel.index >= 0 && sel.index < static_cast<int>(data.triggers.size())) {
    sq::Trigger& t = data.triggers[static_cast<std::size_t>(sel.index)];
    ImGui::TextColored(p.accentOrange, "%s", T(ja, "きっかけ", "Trigger"));
    ImGui::SameLine();
    if (auto to = timeField2(t.time)) {
      sq::Trigger moved = t;
      moved.time = *to;
      data.triggers.erase(data.triggers.begin() + sel.index);
      data.triggers.push_back(moved);
      sq::sortByTime(data);
      for (std::size_t k = 0; k < data.triggers.size(); ++k)
        if (data.triggers[k] == moved) st.sel = {Selection::Kind::Trigger, -1, static_cast<int>(k)};
      dirty = commit = true;
    } else {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(260.0f);
      if (ImGui::BeginCombo("##triggertarget", t.target.c_str())) {
        for (const nodes::Node* n : tree.all()) {
          if (!canBeSetOff(*n) || n == seq) continue;
          const std::string path = n->path();
          if (ImGui::Selectable(path.c_str(), path == t.target)) {
            t.target = path;
            dirty = commit = true;
          }
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "消す", "Delete"))) {
        data.triggers.erase(data.triggers.begin() + sel.index);
        st.sel = {};
        dirty = commit = true;
      }
    }
  } else if (sel.kind == Selection::Kind::Fade && sel.index >= 0 && sel.index < static_cast<int>(data.fade.size())) {
    sq::Key& k = data.fade[static_cast<std::size_t>(sel.index)];
    ImGui::TextUnformatted(T(ja, "フェード", "Fade"));
    ImGui::SameLine();
    if (auto to = timeField2(k.time)) {
      moveKey(data.fade, sel.index, *to, sel);
    } else {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(160.0f);
      if (ImGui::SliderFloat("##fadevalue", &k.value.x, 0.0f, 1.0f, T(ja, "黒さ %.2f", "black %.2f"))) dirty = true;
      if (ImGui::IsItemDeactivatedAfterEdit()) dirty = commit = true;
      ImGui::SameLine();
      ImGui::SetNextItemWidth(210.0f);
      if (interpCombo(ja, "##fadeinterp", k.interp)) dirty = commit = true;
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "消す", "Delete"))) {
        data.fade.erase(data.fade.begin() + sel.index);
        st.sel = {};
        dirty = commit = true;
      }
    }
  } else {
    st.stripActive = false;
    ui::textDim("%s", T(ja, "目盛りをドラッグ: 時間を動かす ／ キー: ドラッグで移動・右クリックでメニュー ／ 行をダブルクリック: キーを足す",
                        "Ruler: drag to move the time / Keys: drag, right click / Double click a row: add a key"));
  }

  if (dirty) {
    sq::setData(*seq, data);
    e.refresh = true;
    if (commit && host.commit) host.commit();
  }
  ImGui::End();
}

}  // namespace sandbox_modules::detail

#endif  // DEVIBE_MODULE_SEQUENCER
