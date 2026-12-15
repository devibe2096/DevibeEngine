// The statetree module: the condition language, selection, tasks, transitions (order, events,
// completion, one per tick), problems in a broken tree, and the play runtime.

#include <cmath>
#include <string>

#include "devibe/nodes/node.h"
#include "devibe/statetree/expr.h"
#include "devibe/statetree/state_tree.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::statetree;

namespace {

float evalText(const std::string& text, float distance = 100.0f, float hasLos = 1.0f) {
  Expr e;
  std::string err;
  if (!e.parse(text, &err)) return -999.0f;
  return e.eval([&](const std::string& n) { return n == "distance" ? distance : n == "has_los" ? hasLos : 0.0f; });
}

nodes::Node* state(nodes::SceneTree& t, nodes::Node* parent, const std::string& name, const std::string& enterIf = {}) {
  nodes::Node* s = t.create("State", parent, name);
  if (!enterIf.empty()) s->set("enter_if", enterIf);
  return s;
}

nodes::Node* go(nodes::SceneTree& t, nodes::Node* from, const std::string& to, const std::string& when = {}, int trigger = 0,
                const std::string& event = {}) {
  nodes::Node* tr = t.create("StateTransition", from, "To" + to);
  tr->set("target_state", to);
  tr->set("when", when);
  tr->set("trigger", trigger);
  tr->set("event", event);
  return tr;
}

nodes::Node* wait(nodes::SceneTree& t, nodes::Node* in, float seconds, bool fail = false) {
  nodes::Node* w = t.create("StateTask", in, "Wait");
  w->set("duration", seconds);
  w->set("result", fail ? 1 : 0);
  return w;
}

// Root
//   Hunt   (if near || seen)  -> Wander when far
//     Close  (if distance < 100)
//     Far
//   Wander                    -> Hunt when near; caught event -> Rest
//   Rest   (by transition only) waits 1 s, then -> Wander when done
struct ChaseLikeTree {
  nodes::SceneTree t{"Node", "Scene"};
  nodes::Node* tree = nullptr;
  nodes::Node *hunt = nullptr, *close = nullptr, *far = nullptr, *wander = nullptr, *rest = nullptr;
  ChaseLikeTree() {
    registerModule();
    tree = t.create("StateTree", &t.root(), "Brain");
    tree->set("parameters", std::string("distance = 500\nhas_los = false  # seen?"));
    hunt = state(t, tree, "Hunt", "distance < 300 || has_los");
    close = state(t, hunt, "Close", "distance < 100");
    far = state(t, hunt, "Far");
    wander = state(t, tree, "Wander");
    rest = state(t, tree, "Rest");
    rest->set("selection", 2);
    go(t, hunt, "Wander", "distance > 350 && !has_los");
    go(t, close, "Far", "distance >= 120");
    go(t, far, "Close", "distance < 100");
    go(t, wander, "Hunt", "distance < 300 || has_los");
    go(t, tree->findChild("Wander"), "Rest", "", 4, "caught");
    go(t, hunt, "Rest", "", 4, "caught");
    wait(t, rest, 1.0f);
    go(t, rest, "Wander", "", 1);
  }
};

}  // namespace

TEST_CASE(expressions) {
  CHECK(evalText("distance < 260 && has_los") == 1.0f);
  CHECK(evalText("distance < 260 && !has_los") == 0.0f);
  CHECK(evalText("distance > 260 || has_los") == 1.0f);
  CHECK(evalText("(1 + 2) * 3 - 4 / 2") == 7.0f);
  CHECK(evalText("-distance + 100 == 0") == 1.0f);
  CHECK(evalText("not has_los or distance >= 100") == 1.0f);
  CHECK(evalText("unknown_name == 0") == 1.0f);
  CHECK(evalText("1 / 0") == 0.0f);
  CHECK(evalText("距離 < 5") == 1.0f);  // Japanese names are names too (unknown = 0)
  Expr e;
  std::string err;
  CHECK(!e.parse("distance <", &err) && !err.empty());
  CHECK(!e.parse("(1 + 2", &err));
  CHECK(!e.parse("a $ b", &err));
  CHECK(e.parse("   ", &err) && e.empty() && e.holds(nullptr));
  CHECK(e.parse("order > 1 and has_los", &err));  // "or" inside a name is not the operator
  const auto names = e.names();
  CHECK(names.size() == 2 && names[0] == "order" && names[1] == "has_los");
}

TEST_CASE(parameters_text) {
  std::vector<std::string> problems;
  const auto p = parseParameters("a = 1\n# comment\nb=2*3   # six\nflag = true\n = 4\nbad = (\n", &problems);
  CHECK(p.size() == 3 && p.at("a") == 1.0f && p.at("b") == 6.0f && p.at("flag") == 1.0f);
  CHECK(problems.size() == 2);
}

TEST_CASE(selection_goes_down_the_first_enterable_child) {
  ChaseLikeTree c;
  StateTreeRunner r;
  CHECK(r.build(c.t, c.tree->id()));
  CHECK(r.problems().empty());
  r.start();
  CHECK(r.activePathText() == "Wander");  // far and not seen: Hunt cannot be entered, Rest never
  r.setParam("distance", 80.0f);
  r.tick(0.1f);
  CHECK(r.activePathText() == "Hunt/Close");
  r.setParam("distance", 200.0f);
  r.tick(0.1f);
  CHECK(r.activePathText() == "Hunt/Far");
  r.setParam("distance", 1000.0f);
  r.setParam("has_los", 1.0f);  // still seen: stays hunting
  r.tick(0.1f);
  CHECK(r.activePathText() == "Hunt/Far");
  r.setParam("has_los", 0.0f);
  r.tick(0.1f);
  CHECK(r.activePathText() == "Wander");
  CHECK(r.transitionCount() == 3);
  const auto log = r.takeLog();
  CHECK(log.size() == 3 && log[0].find("Wander -> Hunt/Close") == 0);
}

TEST_CASE(children_only_and_disabled_states) {
  registerModule();
  nodes::SceneTree t("Node", "Scene");
  nodes::Node* tree = t.create("StateTree", &t.root(), "T");
  nodes::Node* a = state(t, tree, "A");
  a->set("selection", 1);  // only when a child can be entered
  state(t, a, "A1", "x > 0");
  nodes::Node* b = state(t, tree, "B");
  b->set("enabled", false);
  state(t, tree, "C");
  StateTreeRunner r;
  r.build(t, tree->id());
  r.start();
  CHECK(r.activePathText() == "C");
  r.setParam("x", 1.0f);
  go(t, t.findByPath("Scene/T/C"), "A");
  r.build(t, tree->id());
  r.start();
  r.setParam("x", 1.0f);
  r.tick(0.1f);
  CHECK(r.activePathText() == "A/A1");
}

TEST_CASE(child_transition_wins_and_one_per_tick) {
  registerModule();
  nodes::SceneTree t("Node", "Scene");
  nodes::Node* tree = t.create("StateTree", &t.root(), "T");
  nodes::Node* p = state(t, tree, "P");
  nodes::Node* c = state(t, p, "C");
  state(t, tree, "X");
  state(t, tree, "Y");
  go(t, p, "X");                         // the parent wants X ...
  go(t, c, "Y");                         // ... the child wants Y: the child wins
  go(t, t.findByPath("Scene/T/Y"), "X");  // and Y goes on to X, but only on the next tick
  StateTreeRunner r;
  r.build(t, tree->id());
  r.start();
  CHECK(r.activePathText() == "P/C");
  r.tick(0.1f);
  CHECK(r.activePathText() == "Y");
  r.tick(0.1f);
  CHECK(r.activePathText() == "X");
}

TEST_CASE(priority_beats_the_childs_transition) {
  ChaseLikeTree c;
  StateTreeRunner r;
  r.build(c.t, c.tree->id());
  r.start({{"distance", 50.0f}});  // starts near: straight into Hunt/Close
  CHECK(r.activePathText() == "Hunt/Close");
  r.setParam("distance", 200.0f);  // Close -> Far would fire ...
  r.sendEvent("caught");           // ... and so would Hunt's normal-priority "caught": the child wins
  r.tick(0.1f);
  CHECK(r.activePathText() == "Hunt/Far");
  nodes::Node* caught = c.t.findByPath("Scene/Brain/Hunt/ToRest");
  CHECK(caught != nullptr);
  caught->set("priority", 1);  // high: now the parent's caught comes first
  r.build(c.t, c.tree->id());
  r.start({{"distance", 50.0f}});
  r.setParam("distance", 200.0f);
  r.sendEvent("caught");
  r.tick(0.1f);
  CHECK(r.activePathText() == "Rest");
}

TEST_CASE(events_completion_and_tasks) {
  ChaseLikeTree c;
  nodes::Node* log = c.t.create("StateTaskLog", c.rest, "Say");
  log->set("text", "ひと休み");
  nodes::Node* setp = c.t.create("StateTaskSetParam", c.rest, "Count");
  setp->set("param", "rests");
  setp->set("value", "rests + 1");
  StateTreeRunner r;
  r.build(c.t, c.tree->id());
  r.start();
  r.takeLog();
  r.sendEvent("caught");
  r.tick(0.1f);
  CHECK(r.activePathText() == "Rest");  // the event reaches Wander's transition
  CHECK(r.param("rests") == 1.0f);       // set on entering
  auto lines = r.takeLog();
  CHECK(lines.size() == 2 && lines[0] == "Rest: ひと休み");
  r.sendEvent("caught");  // a second catch while resting: Rest has no such transition
  r.tick(0.5f);
  CHECK(r.activePathText() == "Rest");
  CHECK(std::fabs(r.timeInState(r.findState("Rest")) - 0.5f) < 1e-4f);
  r.tick(0.6f);  // the wait (1 s) is over: done -> Wander
  CHECK(r.activePathText() == "Wander");
  CHECK(r.param("rests") == 1.0f);
  r.tick(0.1f);
  CHECK(r.activePathText() == "Wander");  // the old event did not stay around
}

TEST_CASE(unhandled_end_finishes_or_loops) {
  registerModule();
  nodes::SceneTree t("Node", "Scene");
  nodes::Node* tree = t.create("StateTree", &t.root(), "T");
  nodes::Node* a = state(t, tree, "A");
  wait(t, a, 0.2f, true);  // fails after 0.2 s
  tree->set("loop", false);
  StateTreeRunner r;
  r.build(t, tree->id());
  r.start();
  r.tick(0.3f);
  CHECK(r.status() == Status::Failed && r.activePath().empty());
  r.tick(0.3f);
  CHECK(r.status() == Status::Failed);
  tree->set("loop", true);
  r.build(t, tree->id());
  r.start();
  r.tick(0.3f);
  CHECK(r.status() == Status::Failed);
  r.tick(0.01f);  // loops: starts over
  CHECK(r.status() == Status::Running && r.activePathText() == "A");
  CHECK(r.timeInState(r.findState("A")) == 0.0f);
}

TEST_CASE(transition_to_self_enters_again_root_keeps) {
  registerModule();
  nodes::SceneTree t("Node", "Scene");
  nodes::Node* tree = t.create("StateTree", &t.root(), "T");
  nodes::Node* a = state(t, tree, "A");
  go(t, a, "A", "time > 1.5");  // restart A now and then
  nodes::Node* toRoot = t.create("StateTransition", a, "Again");
  toRoot->set("target", 3);  // root: selects A again, nothing changes
  StateTreeRunner r;
  r.build(t, tree->id());
  r.start();
  const int ai = r.findState("A");
  r.tick(0.6f);
  r.tick(0.6f);
  CHECK(std::fabs(r.timeInState(ai) - 1.2f) < 1e-4f);  // the root transition kept A
  CHECK(r.transitionCount() == 0);
  r.tick(0.4f);  // time > 1.5: A again
  CHECK(r.timeInState(ai) == 0.0f && r.transitionCount() == 1);
}

TEST_CASE(problems_are_reported_and_broken_parts_never_fire) {
  registerModule();
  nodes::SceneTree t("Node", "Scene");
  nodes::Node* tree = t.create("StateTree", &t.root(), "T");
  nodes::Node* a = state(t, tree, "A");
  state(t, tree, "B", "x <");  // broken condition: cannot be entered
  state(t, tree, "A");         // the name is made unique by the tree ("A2"): no clash
  go(t, a, "Nowhere");
  go(t, a, "B", "y >");
  StateTreeRunner r;
  CHECK(r.build(t, tree->id()));
  CHECK(r.problems().size() == 3);
  r.start();
  r.tick(0.1f);
  CHECK(r.activePathText() == "A");
  CHECK(!r.build(t, a->id()));  // a state is not a tree
}

TEST_CASE(play_runtime_runs_autostart_trees_and_writes_the_state) {
  ChaseLikeTree c;
  PlayRuntime rt;
  rt.start(c.t);
  CHECK(rt.runner(c.tree->id()) != nullptr);
  rt.step(c.t, 0.1f);
  CHECK(c.tree->getString("active_state") == "Wander");
  StateTreeRunner mine;  // someone else drives it from now on
  mine.build(c.t, c.tree->id());
  mine.start();
  mine.setParam("distance", 50.0f);
  mine.tick(0.1f);
  rt.claim(c.tree->id(), &mine);
  rt.step(c.t, 0.1f);
  CHECK(rt.runner(c.tree->id()) == &mine);
  CHECK(c.tree->getString("active_state") == "Hunt/Close");
  rt.stop();
  CHECK(rt.runner(c.tree->id()) == nullptr);
}
