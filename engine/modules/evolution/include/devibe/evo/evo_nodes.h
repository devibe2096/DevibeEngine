#pragma once
// Module "evolution": the evolution pond as nodes, so it is laid out in the editor like any 2D scene.
//
//   EvoPond2D      the pond: creatures swim, compete for food, the best become parents. Its
//                  properties are the settings (population, mutation, environment, speed ...) and,
//                  in play, the results (generation, best_score, mean_score, families).
//   EvoControls2D  the top bar: title, generation, environment, pause, speed, fast-forward, restart
//   EvoChart2D     best and mean score per generation
//   EvoGenes2D     the mean of every gene, with the first generation's place kept as a white line
//   EvoGallery2D   the champion of every generation side by side (the bodies change left to right)
//   EvoSettings2D  mutation rate / strength and how many families are left
//
// The panels show the first EvoPond2D of the scene. In play the editor calls EvoRunner::step every
// frame; leaving play puts the scene back. Fast-forward (the fast_forward property, or the button)
// computes generations without showing the swimming, a slice per frame, and shows a wait panel:
// a turning mark, the stage, the elapsed time, a bar and a cancel button.
// Turn this module off with -DDEVIBE_MODULE_EVOLUTION=OFF.

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/evo/evo_pond.h"
#include "devibe/nodes/node.h"

namespace devibe::evo {

void registerModule();  // safe to call more than once

enum class Phase : int { Swim, Select, Birth, Fast };

struct EvoState;  // what is running (evo_internal.h)

class EvoRunner {
 public:
  EvoRunner();
  ~EvoRunner();
  // Finds the first visible EvoPond2D and starts its first generation.
  void start(nodes::SceneTree& tree);
  // pointer: canvas units; pressed: the left button went down this frame.
  // Returns texts like "generation 3: best 12.3 mean 5.1".
  std::vector<std::string> step(nodes::SceneTree& tree, float dt, glm::vec2 pointer, bool pressed);
  void stop();
  bool active() const { return state_ != nullptr; }

  // For tests and the console.
  Phase phase() const;
  const Population* population() const;
  const PondSim* sim() const;
  int selectedId() const;

 private:
  bool click(nodes::SceneTree& tree, nodes::Node& pond, glm::vec2 pointer);
  void press(nodes::Node& pond, const std::string& button);
  void closeGeneration(nodes::Node& pond, std::vector<std::string>& events);
  void beginSelect(nodes::Node& pond, std::vector<std::string>& events);
  void beginBirth();
  void beginSwim();
  void applySettings(nodes::Node& pond);
  void restart(nodes::Node& pond);
  std::unique_ptr<EvoState> state_;
};

}  // namespace devibe::evo
