#pragma once
// Module "breeding": the breeding lab as one node, BreedingLab2D. It draws the whole screen
// (1280 x 720: the ranch, the nest, the champions, and the tabs pair / family tree / evolution)
// and runs it in play. The same screen and the same rules as the Godot version (BreedLab).
//
//   BreedingLab       the screen: state, step(dt), pointer(), draw(). No nodes needed (tests use it alone).
//   BreedingRunner    in play: finds the first BreedingLab2D, runs a BreedingLab for it and writes
//                     generation / nest_count / best_score back to the node.
//
// In the editor (not playing) the node shows a still picture of generation 1 for its seed.
// Turn this module off with -DDEVIBE_MODULE_BREEDING=OFF.

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/breeding/genetics.h"
#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/node.h"

namespace devibe::breeding {

void registerModule();  // safe to call more than once

struct LabPointer {
  glm::vec2 position{0.0f};  // in the lab's own space (0..1280, 0..720)
  bool down = false, pressed = false, released = false;
};

class BreedingLab {
 public:
  enum class Phase : int { Idle, Trial, Select, Breed, Born };
  enum class Tab : int { Pair, Tree, Evo };
  static constexpr int kSpeedCount = 4;
  // A free place in the top bar (between the generation and the trial buttons), where the editor
  // may put its own "back to edit" button while the lab plays.
  static constexpr glm::vec2 kFreeSpot{352.0f, 13.0f};
  static float speedOf(int index);         // x1, x3, x10, x40
  static float phaseSeconds(Phase phase);  // at speed x1
  static const char* phaseLabel(Phase phase);

  BreedingLab();

  // ---- state (the views read it)
  Evolution evo;
  std::int64_t seed = 20261216;
  float time = 0.0f;
  Phase phase = Phase::Idle;
  float phaseProgress = 0.0f;  // 0..1 inside the current phase
  float busyElapsed = 0.0f;    // seconds since "next generation" / auto started
  bool autoEvolve = false;
  int speedIndex = 0;
  int pairA = 0, pairB = 0;               // the parents picked in the ranch (0 = none)
  int cmpA = 0, cmpB = 0, cmpChild = 0;   // the three shown in the pair tab
  int focus = 0;                          // the center of the family tree
  Tab tab = Tab::Pair;
  Genes firstAvg{};                       // gene averages of generation 1
  int nestShown = 0;                      // children shown in the nest (they appear one by one)
  float lastBornTime = -10.0f;

  // ---- actions (the same names as the Godot version; buttons and tests call these)
  void reset();
  void onCreatureClicked(int id);
  int breedSelected();
  bool canBreed() const;
  void clearPair();
  void focusCreature(int id);
  void compareFamily();
  void setTab(Tab t) { tab = t; }
  void setTrial(int index);
  void startCycle();
  void toggleAuto();
  void cycleSpeed();
  void skipGenerations(int n);  // without waiting (tests, pictures)
  bool busy() const { return phase != Phase::Idle; }
  std::string statusText() const;

  // ---- frame
  void step(float dt);
  void pointer(const LabPointer& p);
  void draw(nodes::CanvasPainter& painter, const glm::mat3& xf) const;

  // A text command (the console and tests): "pick 2", "breed", "next", "auto on", "speed 3",
  // "trial 2", "tab tree", "skip 5", "focus child", "family", "clear", "reset", "click 400 300", "status".
  bool command(const std::string& line, std::string& out);

  // ---- the ranch (walking creatures)
  struct Actor {
    int id = 0;
    glm::vec2 pos{0.0f}, target{0.0f}, start{0.0f};
    int facing = 1;
    float wait = 0.0f, moving = 0.0f, born = 0.0f, shrink = 1.0f;
    int lane = 0;
  };
  const std::vector<Actor>& actors() const { return actors_; }
  int hoverCreature() const { return hoverCreature_; }
  const std::string& hoverButton() const { return hoverButton_; }
  int hoverNest() const { return hoverNest_; }
  int hoverGallery() const { return hoverGallery_; }
  int hoverTree() const { return hoverTree_; }

 private:
  void enter(Phase next);
  void syncPopulation();
  void wander(Actor& a, const Creature& c, float dt);
  void race(Actor& a, const Creature& c, float dt);
  glm::vec2 randomSpot();
  int pickCreature(glm::vec2 fieldPos) const;
  void pressButton(const std::string& id);

  std::vector<Actor> actors_;
  Rng visual_{99};  // only for where creatures walk; never touches the breeding results
  float phaseT_ = 0.0f;
  int nestBefore_ = 0;
  int hoverCreature_ = 0, hoverNest_ = -1, hoverGallery_ = -1, hoverTree_ = 0;
  std::string hoverButton_;
};

class BreedingRunner {
 public:
  BreedingRunner() = default;
  ~BreedingRunner() { stop(); }
  BreedingRunner(const BreedingRunner&) = delete;
  BreedingRunner& operator=(const BreedingRunner&) = delete;
  // Finds the first visible BreedingLab2D and starts a lab from its properties.
  void start(nodes::SceneTree& tree);
  // Returns texts like "generation 2" (for the log).
  std::vector<std::string> step(nodes::SceneTree& tree, float dt);
  // canvasPosition: the pointer in canvas units (the runner turns it into the node's own space).
  void pointer(nodes::SceneTree& tree, glm::vec2 canvasPosition, bool down, bool pressed, bool released);
  bool command(nodes::SceneTree& tree, const std::string& line, std::string& out);
  void stop();
  bool active() const { return active_; }
  BreedingLab& lab() { return lab_; }

 private:
  void writeBack(nodes::Node& node);
  bool active_ = false;
  nodes::NodeId node_ = nodes::kNoNode;
  BreedingLab lab_;
  int lastGeneration_ = 1;
};

}  // namespace devibe::breeding
