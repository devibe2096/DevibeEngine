#pragma once
// Shared by the runner (evo_nodes.cpp) and the drawing (evo_draw.cpp). Not part of the module's API.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/evo/evo_nodes.h"
#include "devibe/nodes/canvas_items.h"

namespace devibe::evo {

inline constexpr float kSelectSeconds = 2.6f;  // showing who became a parent (at speed x1)
inline constexpr float kBirthSeconds = 1.3f;   // showing the children appear
inline constexpr int kFastGenerations = 10;    // the "10 世代すすめる" button
inline constexpr int kSpeeds[4] = {1, 2, 4, 8};
inline constexpr const char* kEnvNames[3] = {"ひろい池", "まばらな池", "藻のかたまり"};
inline constexpr const char* kEnvNotes[3] = {"えさがたくさん、まんべんなく浮かぶ", "えさが少ない。遠くまで探せるものが有利",
                                             "えさが3か所にかたまる。小回りがきくものが有利"};

struct EvoState {
  nodes::NodeId pond = nodes::kNoNode;
  std::unique_ptr<Population> pop;
  std::unique_ptr<PondSim> sim;
  int seed = 7;

  Phase phase = Phase::Swim;
  float phaseTime = 0.0f;  // seconds into Select / Birth
  float tickDebt = 0.0f;   // swim time not yet stepped
  int fastTotal = 0;       // generations asked for by this fast-forward
  float fastElapsed = 0.0f;
  std::map<int, int> parentRanks;  // id -> rank, while Select is shown
  std::string banner, bannerSub;
  int selectedId = -1;
  int hoverId = -1;
  glm::vec2 pointer{-1.0e6f};  // canvas units
  float clock = 0.0f;          // seconds in play (for the water, the food and the wait mark)
  std::vector<float> shownMeans;  // gene means as drawn (they glide to the real ones)
};

// The running pond, or nullptr while editing. One per program (the editor plays one scene).
const EvoState* activeState();
void setActiveState(const EvoState* state);

// A clickable area drawn by a node. rect is in the node's own space.
struct UiButton {
  std::string id;
  nodes::CanvasRect rect;
  std::string label;
  bool active = false;   // drawn as "on"
  bool primary = false;  // the one we want pressed
  bool enabled = true;
};

// Layout shared by drawing and clicking (so a button is always where it is drawn).
std::vector<UiButton> controlsButtons(const nodes::Node& n, const nodes::Node* pond, const EvoState* s);
std::vector<UiButton> settingsButtons(const nodes::Node& n);
// The selected creature's card inside the pond (pond space). Empty rect size = no card.
nodes::CanvasRect cardRect(const nodes::Node& pond);
std::vector<UiButton> cardButtons(const nodes::Node& pond, const EvoState* s);
// The wait panel's cancel button, in canvas units.
nodes::CanvasRect waitCancelRect(glm::vec2 viewport);
// The pond's size in pond units: 640 high, as wide as the node's shape asks (so the water fills it).
glm::vec2 pondSimSize(const nodes::Node& pond);
// Pond units <-> the pond node's own space.
float pondZoom(const nodes::Node& pond, glm::vec2 simSize);
glm::vec2 pondOrigin(const nodes::Node& pond, glm::vec2 simSize);

void registerDrawers();

}  // namespace devibe::evo
