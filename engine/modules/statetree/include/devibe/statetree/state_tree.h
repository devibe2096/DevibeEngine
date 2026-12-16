#pragma once
// Module "statetree": a state tree like Unreal Engine's StateTree, built from nodes in the editor.
//
//   StateTree            the tree (parameters, loop). Its State children are the top states.
//     State              a state. Child States make the tree; it may also hold:
//       StateTask        what the state does while it is active (wait N seconds, or any task class)
//       StateTaskSetParam / StateTaskEvent / StateTaskLog   small built-in tasks
//       StateTransition  where to go, on what (every tick / done / succeeded / failed / an event)
//                        and when (a condition, expr.h)
//
// Selection: from a state, it is entered when it is enabled and its enter_if holds; then its child
// states are tried from the top, and the first one that can be entered is entered (and so on down).
// The active states are one line from a top state to a leaf. The tasks of all of them run.
// The leaf is done when all its tasks finished (failed when one failed). Transitions are looked at
// from the leaf up to the top (a child's transition wins), at most one per tick. A transition to a
// state enters it again even when it is active; "parent" and "root" select again and keep the
// states that stay the same. A transition with a higher priority wins over lower ones anywhere in
// the active line (like Unreal's transition priority); within one priority the leaf's come first.
//
// Games feed parameters (setParam) and events (sendEvent), tick the runner, and read the active
// states and tasks. Turn the module off with -DDEVIBE_MODULE_STATETREE=OFF.

#include <map>
#include <set>
#include <string>
#include <vector>

#include "devibe/nodes/node.h"
#include "devibe/statetree/expr.h"

namespace devibe::statetree {

void registerModule();  // safe to call more than once

enum class Trigger : int { Tick = 0, Completed = 1, Succeeded = 2, Failed = 3, Event = 4 };
enum class Target : int { State = 0, NextSibling = 1, Parent = 2, Root = 3, TreeSucceeded = 4, TreeFailed = 5 };
// ByTransitionOnly: never picked when the parent tries its children, only entered as a transition's target.
enum class Selection : int { SelfThenChildren = 0, ChildrenOnly = 1, ByTransitionOnly = 2 };
enum class Status : int { Running = 0, Succeeded = 1, Failed = 2 };

const char* statusNameJa(Status s);

struct TaskInfo {
  nodes::NodeId node = nodes::kNoNode;
  std::string type;  // the node class ("StateTask", "ChaseTaskMove" ...)
  std::string name;
  int state = -1;    // index of its state
  float duration = 0.0f;
  Status result = Status::Succeeded;  // what a task with a duration ends with
  // built-in tasks
  std::string param;
  Expr value;
  std::string event;
  std::string text;
};

struct TaskRun {
  Status status = Status::Running;
  float elapsed = 0.0f;
};

struct TransitionInfo {
  nodes::NodeId node = nodes::kNoNode;
  std::string name;
  Trigger trigger = Trigger::Tick;
  std::string event;
  Expr when;
  Target target = Target::State;
  int targetState = -1;  // for Target::State
  int priority = 0;      // 0 normal, 1 high, 2 highest
  bool broken = false;   // its target or condition could not be read: never fires
};

struct StateInfo {
  nodes::NodeId node = nodes::kNoNode;
  std::string name;
  int parent = -1;  // -1 = a top state (the StateTree node is the root)
  int depth = 0;
  std::vector<int> children;
  bool enabled = true;
  Selection selection = Selection::SelfThenChildren;
  Expr enterIf;
  std::vector<int> tasks;
  std::vector<TransitionInfo> transitions;
};

class StateTreeRunner {
 public:
  // Reads the StateTree node `treeNode` and its children. Problems (unknown target, bad condition,
  // two states with one name ...) are kept in problems(); the tree still runs without the broken parts.
  // Returns false only when `treeNode` is not a StateTree.
  bool build(const nodes::SceneTree& tree, nodes::NodeId treeNode);
  bool built() const { return treeNode_ != nodes::kNoNode; }
  nodes::NodeId treeNode() const { return treeNode_; }
  const std::string& treeName() const { return treeName_; }
  const std::vector<std::string>& problems() const { return problems_; }

  // Parameters back to their first values (then `params` on top), then select from the top.
  void start(const std::map<std::string, float>& params = {});
  void stop();    // leaves every state (tasks get their end)
  void tick(float dt);
  bool running() const { return started_ && status_ == Status::Running; }
  Status status() const { return status_; }

  void sendEvent(const std::string& name) { nextEvents_.insert(name); }
  void setParam(const std::string& name, float v) { params_[name] = v; }
  float param(const std::string& name) const;
  const std::map<std::string, float>& params() const { return params_; }

  const std::vector<StateInfo>& states() const { return states_; }
  const std::vector<TaskInfo>& tasks() const { return tasks_; }
  const std::vector<int>& activePath() const { return active_; }  // top state first
  bool isActive(int state) const;
  int findState(const std::string& name) const;
  int stateOfNode(nodes::NodeId node) const;
  float timeInState(int state) const;
  const TaskRun& taskRun(int task) const { return taskRuns_[static_cast<std::size_t>(task)]; }
  std::string activePathText() const;  // "Hunt/Learned"
  // The active tasks, leaf first (so the deepest one of a kind comes first).
  std::vector<int> activeTasks() const;
  int transitionCount() const { return transitionCount_; }
  float totalTime() const { return totalTime_; }
  // Lines like "Wander -> Hunt (when distance < 300)" since the last call.
  std::vector<std::string> takeLog();

 private:
  int readState(const nodes::Node& n, int parent, int depth);
  bool select(int state, std::vector<int>& out, bool targeted = false) const;
  bool selectTop(std::vector<int>& out) const;
  bool selectFrom(const std::vector<int>& candidates, std::vector<int>& out) const;
  // Goes to `path`. States in the old path up to `keep` levels deep that are the same stay.
  void moveTo(const std::vector<int>& path, std::size_t keep);
  void enterState(int s);
  void exitState(int s);
  Status leafStatus() const;
  bool tryTransition(int owner, const TransitionInfo& t, Status leaf);
  float lookup(const std::string& name, int state) const;
  void finish(Status s);

  nodes::NodeId treeNode_ = nodes::kNoNode;
  std::string treeName_;
  bool loop_ = true;
  std::map<std::string, float> firstParams_;
  std::vector<StateInfo> states_;
  std::vector<int> top_;
  std::vector<TaskInfo> tasks_;
  std::vector<std::string> problems_;

  bool started_ = false;
  Status status_ = Status::Running;
  std::map<std::string, float> params_;
  std::set<std::string> events_, nextEvents_;
  std::vector<int> active_;
  std::vector<float> stateTime_;
  std::vector<TaskRun> taskRuns_;
  std::vector<std::string> log_;
  int transitionCount_ = 0;
  float totalTime_ = 0.0f;
};

// Every StateTree in a scene while it plays. Trees with autostart run by themselves (step);
// a module that drives a tree itself (the chase enemy) claims it, and step leaves it alone.
class PlayRuntime {
 public:
  void start(nodes::SceneTree& tree);
  // Ticks the trees nobody claimed, writes "active_state" on every StateTree node. Returns log lines.
  std::vector<std::string> step(nodes::SceneTree& tree, float dt);
  void stop();
  void claim(nodes::NodeId treeNode, const StateTreeRunner* external);
  // The runner of a StateTree node in play (its own or the claimed one), nullptr when none.
  const StateTreeRunner* runner(nodes::NodeId treeNode) const;
  StateTreeRunner* ownRunner(nodes::NodeId treeNode);
  bool active() const { return active_; }

 private:
  bool active_ = false;
  std::map<nodes::NodeId, StateTreeRunner> own_;
  std::map<nodes::NodeId, const StateTreeRunner*> claimed_;
};

PlayRuntime& playRuntime();

// Reads "name = value" lines (value: a constant expression; # starts a comment).
std::map<std::string, float> parseParameters(const std::string& text, std::vector<std::string>* problems = nullptr);

}  // namespace devibe::statetree
