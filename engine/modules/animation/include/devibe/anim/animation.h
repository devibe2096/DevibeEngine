#pragma once
// Module "animation": things that change over time, as nodes (work in 3D, 2D and UI alike).
//
//   Timer          counts down wait_time and says "timeout" (once, or again and again)
//   PropertyTween  moves one property of another node from a value to a value (Godot's Tween as a
//                  node): easing, delay, once / loop / ping-pong. Works on any number property:
//                  position, rotation_degrees, scale, modulate, value of a ProgressBar ...
//
// In play the editor calls Animator::step every frame; leaving play puts the scene back, so the
// edited values are never lost. Turn this module off with -DDEVIBE_MODULE_ANIMATION=OFF.

#include <map>
#include <string>
#include <vector>

#include "devibe/nodes/node.h"

namespace devibe::anim {

void registerModule();  // safe to call more than once

enum class Ease : int { Linear, In, Out, InOut, Back, Bounce, Elastic };
float ease(Ease e, float t);  // t in 0..1 -> 0..1 (Back / Elastic go a little past)

// What happened in one step (for the game, the log and tests).
struct AnimEvent {
  nodes::NodeId node = nodes::kNoNode;
  std::string name;  // the node's name
  std::string what;  // "timeout" / "finished"
};

class Animator {
 public:
  // Starts the autostart timers and autoplay tweens (call when play starts).
  void start(nodes::SceneTree& tree);
  // Advances time. Returns the events of this step. Nodes it changed are in changed().
  std::vector<AnimEvent> step(nodes::SceneTree& tree, float dt);
  const std::vector<nodes::NodeId>& changed() const { return changed_; }
  void stop() { state_.clear(); }
  // Starts one timer / tween by hand (e.g. from the console).
  bool play(nodes::SceneTree& tree, nodes::NodeId id);
  bool running(nodes::NodeId id) const;

 private:
  struct State {
    bool running = false;
    float time = 0.0f;  // seconds since start (timer: since the last timeout)
    bool backwards = false;
    nodes::Value from;  // tweens: the value when it started, if from is not used
  };
  std::map<nodes::NodeId, State> state_;
  std::vector<nodes::NodeId> changed_;
};

// The node a PropertyTween changes ("target" is a path from the tween's parent; empty = the parent).
nodes::Node* tweenTarget(const nodes::SceneTree& tree, const nodes::Node& tween);

}  // namespace devibe::anim
