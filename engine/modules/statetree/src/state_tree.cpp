#include "devibe/statetree/state_tree.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

#include "devibe/nodes/class_db.h"

namespace devibe::statetree {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::enumProp;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;

const char* statusNameJa(Status s) {
  switch (s) {
    case Status::Running: return "動いている";
    case Status::Succeeded: return "成功";
    case Status::Failed: return "失敗";
  }
  return "";
}

// ---------------------------------------------------------------- node classes

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("StateTree")) return;

  ClassInfo tree;
  tree.name = "StateTree";
  tree.parent = "Node";
  tree.labelJa = "ステートツリー";
  tree.descriptionJa = "状態とその切り替えを木の形で組む（Unreal の StateTree と同じ考え方）。子に State を置く";
  tree.module = "statetree";
  tree.properties = {prop("autostart", true, "プレイで自動で動かす", "ツリー"),
                     prop("loop", true, "最後まで来たら最初から", "ツリー"),
                     prop("parameters", std::string{}, "パラメーター（1 行に 名前 = 値）", "ツリー"),
                     prop("active_state", std::string{}, "いまの状態（プレイ中）", "状態")};
  tree.properties[2].hint = nodes::Hint::Multiline;
  db.registerClass(tree);

  ClassInfo state;
  state.name = "State";
  state.parent = "Node";
  state.labelJa = "状態";
  state.descriptionJa = "ステートツリーの状態。子の状態・タスク（StateTask）・遷移（StateTransition）を持つ";
  state.module = "statetree";
  state.properties = {prop("enabled", true, "使う", "状態"),
                      enumProp("selection", 0, {"自分に入って子を試す", "子に入れるときだけ入る", "遷移でだけ入る"}, "入り方", "状態"),
                      prop("enter_if", std::string{}, "入る条件（空ならいつでも）", "状態"),
                      prop("description", std::string{}, "メモ", "状態")};
  state.properties[3].hint = nodes::Hint::Multiline;
  db.registerClass(state);

  ClassInfo task;
  task.name = "StateTask";
  task.parent = "Node";
  task.labelJa = "タスク（待つ）";
  task.descriptionJa = "状態が動いている間のしごと。これ自体は「時間がたったら終わる」だけ。ほかのタスクの元";
  task.module = "statetree";
  task.properties = {rangeProp("duration", 0.0f, 0.0f, 3600.0f, 0.05f, "時間（秒・0 で終わらない）", "タスク"),
                     enumProp("result", 0, {"成功", "失敗"}, "時間がたったら", "タスク")};
  db.registerClass(task);

  ClassInfo setParam;
  setParam.name = "StateTaskSetParam";
  setParam.parent = "StateTask";
  setParam.labelJa = "タスク: 値を入れる";
  setParam.descriptionJa = "状態に入ったとき、パラメーターに式の値を入れて終わる";
  setParam.module = "statetree";
  setParam.properties = {prop("param", std::string{"value"}, "パラメーター名", "値を入れる"),
                         prop("value", std::string{"1"}, "値（式）", "値を入れる")};
  db.registerClass(setParam);

  ClassInfo event;
  event.name = "StateTaskEvent";
  event.parent = "StateTask";
  event.labelJa = "タスク: イベントを送る";
  event.descriptionJa = "状態に入ったとき、ツリーにイベントを送って終わる（次のフレームの遷移が受け取る）";
  event.module = "statetree";
  event.properties = {prop("event", std::string{"done"}, "イベント名", "イベント")};
  db.registerClass(event);

  ClassInfo log;
  log.name = "StateTaskLog";
  log.parent = "StateTask";
  log.labelJa = "タスク: ログに書く";
  log.descriptionJa = "状態に入ったとき、ログに 1 行書いて終わる";
  log.module = "statetree";
  log.properties = {prop("text", std::string{"入りました"}, "書くこと", "ログ")};
  db.registerClass(log);

  ClassInfo tr;
  tr.name = "StateTransition";
  tr.parent = "Node";
  tr.labelJa = "遷移";
  tr.descriptionJa = "状態の切り替え。きっかけ（毎フレーム・終わった・イベントなど）と条件がそろうと行き先へ移る";
  tr.module = "statetree";
  tr.properties = {enumProp("trigger", 0, {"毎フレーム", "終わったとき", "成功したとき", "失敗したとき", "イベント"}, "きっかけ", "遷移"),
                   prop("event", std::string{}, "イベント名（きっかけがイベントのとき）", "遷移"),
                   prop("when", std::string{}, "条件（空ならいつでも）", "遷移"),
                   enumProp("target", 0, {"状態", "次の兄弟", "親（選び直す）", "根（選び直す）", "ツリー成功", "ツリー失敗"}, "行き先", "遷移"),
                   prop("target_state", std::string{}, "行き先の状態の名前", "遷移"),
                   enumProp("priority", 0, {"ふつう", "高い", "最優先"}, "優先度（高いものが子の遷移より先）", "遷移")};
  db.registerClass(tr);
}

// ---------------------------------------------------------------- parameters

std::map<std::string, float> parseParameters(const std::string& text, std::vector<std::string>* problems) {
  std::map<std::string, float> out;
  std::istringstream in(text);
  std::string line;
  int lineNo = 0;
  auto trim = [](std::string s) {
    const auto b = s.find_first_not_of(" \t\r");
    const auto e = s.find_last_not_of(" \t\r");
    return b == std::string::npos ? std::string{} : s.substr(b, e - b + 1);
  };
  while (std::getline(in, line)) {
    ++lineNo;
    if (const auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
    line = trim(line);
    if (line.empty()) continue;
    const auto eq = line.find('=');
    std::string name = trim(line.substr(0, eq));
    std::string value = eq == std::string::npos ? std::string{"0"} : trim(line.substr(eq + 1));
    Expr e;
    std::string err;
    if (name.empty() || !e.parse(value, &err)) {
      if (problems) problems->push_back("パラメーター " + std::to_string(lineNo) + " 行目が読めません: " + (err.empty() ? line : err));
      continue;
    }
    out[name] = e.eval(nullptr);
  }
  return out;
}

// ---------------------------------------------------------------- building

bool StateTreeRunner::build(const nodes::SceneTree& tree, nodes::NodeId treeNode) {
  *this = StateTreeRunner{};
  const Node* root = tree.find(treeNode);
  if (!root || !root->isA("StateTree")) return false;
  treeNode_ = treeNode;
  treeName_ = root->name();
  loop_ = root->getBool("loop");
  firstParams_ = parseParameters(root->getString("parameters"), &problems_);

  for (const auto& c : root->children())
    if (c->isA("State")) top_.push_back(readState(*c, -1, 0));

  // transitions last: their targets are states anywhere in the tree
  for (std::size_t s = 0; s < states_.size(); ++s) {
    const Node* sn = tree.find(states_[s].node);
    for (const auto& c : sn->children()) {
      if (!c->isA("StateTransition")) continue;
      TransitionInfo t;
      t.node = c->id();
      t.name = c->name();
      t.trigger = static_cast<Trigger>(std::clamp(c->getInt("trigger"), 0, 4));
      t.event = c->getString("event");
      t.target = static_cast<Target>(std::clamp(c->getInt("target"), 0, 5));
      t.priority = std::clamp(c->getInt("priority"), 0, 2);
      const std::string where = "状態「" + states_[s].name + "」の遷移「" + t.name + "」";
      std::string err;
      if (!t.when.parse(c->getString("when"), &err)) {
        problems_.push_back(where + "の条件: " + err);
        t.broken = true;
      }
      if (t.trigger == Trigger::Event && t.event.empty()) {
        problems_.push_back(where + ": イベント名が空です");
        t.broken = true;
      }
      if (t.target == Target::State) {
        t.targetState = findState(c->getString("target_state"));
        if (t.targetState < 0) {
          problems_.push_back(where + ": 行き先の状態「" + c->getString("target_state") + "」がありません");
          t.broken = true;
        }
      }
      states_[s].transitions.push_back(std::move(t));
    }
  }
  if (top_.empty()) problems_.push_back("状態（State）がありません。ツリーの子に State を足してください");
  stateTime_.assign(states_.size(), 0.0f);
  taskRuns_.assign(tasks_.size(), TaskRun{});
  return true;
}

int StateTreeRunner::readState(const Node& n, int parent, int depth) {
  const int idx = static_cast<int>(states_.size());
  if (findState(n.name()) >= 0) problems_.push_back("状態の名前「" + n.name() + "」が 2 つあります（遷移の行き先は先の方になります）");
  StateInfo s;
  s.node = n.id();
  s.name = n.name();
  s.parent = parent;
  s.depth = depth;
  s.enabled = n.getBool("enabled");
  s.selection = static_cast<Selection>(std::clamp(n.getInt("selection"), 0, 2));
  std::string err;
  if (!s.enterIf.parse(n.getString("enter_if"), &err)) {
    problems_.push_back("状態「" + s.name + "」の入る条件: " + err + "（直すまで入りません）");
    s.enabled = false;
  }
  states_.push_back(std::move(s));
  for (const auto& c : n.children()) {
    if (c->isA("State")) {
      const int child = readState(*c, idx, depth + 1);
      states_[static_cast<std::size_t>(idx)].children.push_back(child);
    } else if (c->isA("StateTask")) {
      TaskInfo t;
      t.node = c->id();
      t.type = c->type();
      t.name = c->name();
      t.state = idx;
      t.duration = std::max(0.0f, c->getFloat("duration"));
      t.result = c->getInt("result") == 1 ? Status::Failed : Status::Succeeded;
      if (c->isA("StateTaskSetParam")) {
        t.param = c->getString("param");
        if (!t.value.parse(c->getString("value"), &err))
          problems_.push_back("タスク「" + t.name + "」の値: " + err);
      } else if (c->isA("StateTaskEvent")) {
        t.event = c->getString("event");
      } else if (c->isA("StateTaskLog")) {
        t.text = c->getString("text");
      }
      states_[static_cast<std::size_t>(idx)].tasks.push_back(static_cast<int>(tasks_.size()));
      tasks_.push_back(std::move(t));
    }
  }
  return idx;
}

// ---------------------------------------------------------------- queries

float StateTreeRunner::param(const std::string& name) const {
  const auto it = params_.find(name);
  return it == params_.end() ? 0.0f : it->second;
}

int StateTreeRunner::findState(const std::string& name) const {
  for (std::size_t i = 0; i < states_.size(); ++i)
    if (states_[i].name == name) return static_cast<int>(i);
  return -1;
}

int StateTreeRunner::stateOfNode(nodes::NodeId node) const {
  for (std::size_t i = 0; i < states_.size(); ++i)
    if (states_[i].node == node) return static_cast<int>(i);
  return -1;
}

bool StateTreeRunner::isActive(int state) const { return std::find(active_.begin(), active_.end(), state) != active_.end(); }

float StateTreeRunner::timeInState(int state) const {
  return state >= 0 && static_cast<std::size_t>(state) < stateTime_.size() ? stateTime_[static_cast<std::size_t>(state)] : 0.0f;
}

std::string StateTreeRunner::activePathText() const {
  std::string out;
  for (int s : active_) {
    if (!out.empty()) out += '/';
    out += states_[static_cast<std::size_t>(s)].name;
  }
  return out;
}

std::vector<int> StateTreeRunner::activeTasks() const {
  std::vector<int> out;
  for (auto it = active_.rbegin(); it != active_.rend(); ++it)
    for (int t : states_[static_cast<std::size_t>(*it)].tasks) out.push_back(t);
  return out;
}

std::vector<std::string> StateTreeRunner::takeLog() {
  std::vector<std::string> out;
  out.swap(log_);
  return out;
}

float StateTreeRunner::lookup(const std::string& name, int state) const {
  if (name == "time") return state >= 0 && isActive(state) ? timeInState(state) : 0.0f;
  if (name == "tree_time") return totalTime_;
  return param(name);
}

// ---------------------------------------------------------------- selection

bool StateTreeRunner::select(int state, std::vector<int>& out, bool targeted) const {
  const StateInfo& s = states_[static_cast<std::size_t>(state)];
  if (!s.enabled) return false;
  if (s.selection == Selection::ByTransitionOnly && !targeted) return false;
  if (!s.enterIf.holds([&](const std::string& n) { return lookup(n, -1); })) return false;
  std::vector<int> below;
  if (!s.children.empty() && selectFrom(s.children, below)) {
    out.push_back(state);
    out.insert(out.end(), below.begin(), below.end());
    return true;
  }
  if (!s.children.empty() && s.selection == Selection::ChildrenOnly) return false;
  out.push_back(state);
  return true;
}

bool StateTreeRunner::selectFrom(const std::vector<int>& candidates, std::vector<int>& out) const {
  for (int c : candidates) {
    std::vector<int> path;
    if (select(c, path)) {
      out.insert(out.end(), path.begin(), path.end());
      return true;
    }
  }
  return false;
}

bool StateTreeRunner::selectTop(std::vector<int>& out) const { return selectFrom(top_, out); }

// ---------------------------------------------------------------- running

void StateTreeRunner::start(const std::map<std::string, float>& params) {
  stop();
  params_ = firstParams_;
  for (const auto& [k, v] : params) params_[k] = v;
  events_.clear();
  nextEvents_.clear();
  totalTime_ = 0.0f;
  transitionCount_ = 0;
  status_ = Status::Running;
  started_ = true;
  std::vector<int> path;
  if (selectTop(path)) moveTo(path, 0);
}

void StateTreeRunner::stop() {
  for (auto it = active_.rbegin(); it != active_.rend(); ++it) exitState(*it);
  active_.clear();
  started_ = false;
}

void StateTreeRunner::enterState(int s) {
  stateTime_[static_cast<std::size_t>(s)] = 0.0f;
  for (int t : states_[static_cast<std::size_t>(s)].tasks) {
    TaskRun& run = taskRuns_[static_cast<std::size_t>(t)];
    run = TaskRun{};
    const TaskInfo& info = tasks_[static_cast<std::size_t>(t)];
    if (ClassDB::instance().isA(info.type, "StateTaskSetParam")) {
      if (!info.param.empty()) params_[info.param] = info.value.eval([&](const std::string& n) { return lookup(n, s); });
      run.status = Status::Succeeded;
    } else if (ClassDB::instance().isA(info.type, "StateTaskEvent")) {
      if (!info.event.empty()) nextEvents_.insert(info.event);
      run.status = Status::Succeeded;
    } else if (ClassDB::instance().isA(info.type, "StateTaskLog")) {
      log_.push_back(states_[static_cast<std::size_t>(s)].name + ": " + info.text);
      run.status = Status::Succeeded;
    }
  }
}

void StateTreeRunner::exitState(int /*s*/) {
  // Built-in tasks need no clean-up. Modules that act on their tasks look at activeTasks() each
  // tick, so leaving a state simply stops what its tasks did.
}

void StateTreeRunner::moveTo(const std::vector<int>& path, std::size_t keep) {
  std::size_t common = 0;
  while (common < keep && common < active_.size() && common < path.size() && active_[common] == path[common]) ++common;
  for (std::size_t i = active_.size(); i > common; --i) exitState(active_[i - 1]);
  for (std::size_t i = common; i < path.size(); ++i) enterState(path[i]);
  active_ = path;
}

Status StateTreeRunner::leafStatus() const {
  if (active_.empty()) return Status::Running;
  const StateInfo& leaf = states_[static_cast<std::size_t>(active_.back())];
  if (leaf.tasks.empty()) return Status::Running;
  bool allDone = true;
  for (int t : leaf.tasks) {
    const Status st = taskRuns_[static_cast<std::size_t>(t)].status;
    if (st == Status::Failed) return Status::Failed;
    if (st == Status::Running) allDone = false;
  }
  return allDone ? Status::Succeeded : Status::Running;
}

void StateTreeRunner::finish(Status s) {
  for (auto it = active_.rbegin(); it != active_.rend(); ++it) exitState(*it);
  active_.clear();
  status_ = s;
  log_.push_back(std::string("ツリーが") + statusNameJa(s) + "で終わりました");
}

bool StateTreeRunner::tryTransition(int owner, const TransitionInfo& t, Status leaf) {
  if (t.broken) return false;
  switch (t.trigger) {
    case Trigger::Tick: break;
    case Trigger::Completed: if (leaf == Status::Running) return false; break;
    case Trigger::Succeeded: if (leaf != Status::Succeeded) return false; break;
    case Trigger::Failed: if (leaf != Status::Failed) return false; break;
    case Trigger::Event: if (!events_.count(t.event)) return false; break;
  }
  if (!t.when.holds([&](const std::string& n) { return lookup(n, owner); })) return false;

  auto ancestors = [&](int s) {
    std::vector<int> up;
    for (int p = states_[static_cast<std::size_t>(s)].parent; p >= 0; p = states_[static_cast<std::size_t>(p)].parent) up.push_back(p);
    std::reverse(up.begin(), up.end());
    return up;
  };
  const std::string before = activePathText();
  std::vector<int> path;
  std::size_t keep = 0;
  switch (t.target) {
    case Target::State: {
      path = ancestors(t.targetState);
      keep = path.size();  // the target itself is entered again
      if (!select(t.targetState, path, true)) return false;
      break;
    }
    case Target::NextSibling: {
      const int parent = states_[static_cast<std::size_t>(owner)].parent;
      const std::vector<int>& sibs = parent < 0 ? top_ : states_[static_cast<std::size_t>(parent)].children;
      const auto me = std::find(sibs.begin(), sibs.end(), owner);
      const std::vector<int> after(me == sibs.end() ? sibs.end() : me + 1, sibs.end());
      path = ancestors(owner);
      keep = path.size();
      if (!selectFrom(after, path)) return false;
      break;
    }
    case Target::Parent: {
      const int parent = states_[static_cast<std::size_t>(owner)].parent;
      if (parent < 0) {
        if (!selectTop(path)) return false;
      } else {
        path = ancestors(parent);
        if (!select(parent, path)) return false;
      }
      keep = path.size();
      break;
    }
    case Target::Root:
      if (!selectTop(path)) return false;
      keep = path.size();
      break;
    case Target::TreeSucceeded:
    case Target::TreeFailed:
      ++transitionCount_;
      finish(t.target == Target::TreeSucceeded ? Status::Succeeded : Status::Failed);
      return true;
  }
  // "parent" / "root" that select the same states again change nothing: let the next transition try
  if (path == active_ && keep >= path.size()) return false;
  moveTo(path, keep);
  ++transitionCount_;
  std::string why;
  switch (t.trigger) {
    case Trigger::Tick: why = t.when.empty() ? "毎フレーム" : "条件 " + t.when.text(); break;
    case Trigger::Completed: why = "終わった"; break;
    case Trigger::Succeeded: why = "成功"; break;
    case Trigger::Failed: why = "失敗"; break;
    case Trigger::Event: why = "イベント " + t.event; break;
  }
  log_.push_back(before + " -> " + activePathText() + "（" + why + "）");
  return true;
}

void StateTreeRunner::tick(float dt) {
  if (!started_) return;
  events_ = std::move(nextEvents_);
  nextEvents_.clear();
  if (status_ != Status::Running) {
    if (!loop_) return;
    status_ = Status::Running;  // loop: start over (parameters keep their values)
    std::vector<int> path;
    if (selectTop(path)) moveTo(path, 0);
    return;
  }
  totalTime_ += dt;
  if (active_.empty()) {  // nothing could be entered yet: try again (the parameters may have changed)
    std::vector<int> path;
    if (selectTop(path)) moveTo(path, 0);
    events_.clear();
    return;
  }
  for (int s : active_) {
    stateTime_[static_cast<std::size_t>(s)] += dt;
    for (int t : states_[static_cast<std::size_t>(s)].tasks) {
      TaskRun& run = taskRuns_[static_cast<std::size_t>(t)];
      if (run.status != Status::Running) continue;
      run.elapsed += dt;
      const TaskInfo& info = tasks_[static_cast<std::size_t>(t)];
      if (info.duration > 0.0f && run.elapsed >= info.duration) run.status = info.result;
    }
  }
  const Status leaf = leafStatus();
  bool moved = false;
  for (int prio = 2; prio >= 0 && !moved; --prio) {
    for (std::size_t i = active_.size(); i > 0 && !moved; --i) {
      const int owner = active_[i - 1];
      for (const TransitionInfo& t : states_[static_cast<std::size_t>(owner)].transitions) {
        if (t.priority == prio && tryTransition(owner, t, leaf)) {
          moved = true;
          break;
        }
      }
    }
  }
  if (!moved && leaf != Status::Running) {
    // no transition takes the end: the whole tree ends with it (and starts over when it loops)
    finish(leaf);
  }
  events_.clear();
}

// ---------------------------------------------------------------- play runtime

void PlayRuntime::start(nodes::SceneTree& tree) {
  stop();
  active_ = true;
  for (const Node* n : tree.all()) {
    if (!n->isA("StateTree") || !n->getBool("autostart")) continue;
    StateTreeRunner& r = own_[n->id()];
    r.build(tree, n->id());
    for (const std::string& p : r.problems()) std::printf("[StateTree] %s: %s\n", r.treeName().c_str(), p.c_str());
    r.start();
  }
}

std::vector<std::string> PlayRuntime::step(nodes::SceneTree& tree, float dt) {
  std::vector<std::string> out;
  if (!active_) return out;
  auto show = [&](nodes::NodeId id, const StateTreeRunner& r) {
    if (Node* n = tree.find(id)) {
      const std::string text = r.status() == Status::Running ? r.activePathText() : std::string("（") + statusNameJa(r.status()) + "）";
      if (n->getString("active_state") != text) n->set("active_state", text);
    }
  };
  for (auto& [id, r] : own_) {
    if (claimed_.count(id)) continue;
    r.tick(dt);
    for (std::string& line : r.takeLog()) out.push_back(r.treeName() + ": " + line);
    show(id, r);
  }
  for (const auto& [id, r] : claimed_)
    if (r) show(id, *r);
  return out;
}

void PlayRuntime::stop() {
  for (auto& [id, r] : own_) r.stop();
  own_.clear();
  claimed_.clear();
  active_ = false;
}

void PlayRuntime::claim(nodes::NodeId treeNode, const StateTreeRunner* external) {
  if (external) claimed_[treeNode] = external;
  else claimed_.erase(treeNode);
}

const StateTreeRunner* PlayRuntime::runner(nodes::NodeId treeNode) const {
  if (const auto c = claimed_.find(treeNode); c != claimed_.end()) return c->second;
  if (const auto o = own_.find(treeNode); o != own_.end()) return &o->second;
  return nullptr;
}

StateTreeRunner* PlayRuntime::ownRunner(nodes::NodeId treeNode) {
  const auto o = own_.find(treeNode);
  return o == own_.end() ? nullptr : &o->second;
}

PlayRuntime& playRuntime() {
  static PlayRuntime r;
  return r;
}

}  // namespace devibe::statetree
