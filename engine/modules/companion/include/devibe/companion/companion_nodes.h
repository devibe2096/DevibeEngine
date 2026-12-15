#pragma once
// Module "companion" as a node, so the raising-sim part can be dropped into a scene:
//
//   CompanionStage2D   the whole sample screen: the character "ルミ" in her room, the speech
//                      bubble, the reaction buttons and the text field, and on the right her
//                      "heart" (personality, what she likes to do now, memory, what she learned).
//
// In play the editor calls CompanionRunner::step every frame. The runner owns a Companion (the
// part without looks: companion.h), feeds it the mouse and the keyboard, and keeps what the
// screen shows. Leaving play stops it. Turn the module off with -DDEVIBE_MODULE_COMPANION=OFF.

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/companion/companion.h"
#include "devibe/nodes/node.h"

namespace devibe::companion {

void registerModule();  // safe to call more than once

// The mouse and keyboard of one frame.
struct StageInput {
  glm::vec2 pointer{-100000.0f};  // canvas units
  bool down = false, pressed = false, released = false;
  std::u32string typed;           // letters typed this frame (already composed by the OS / IME)
  bool enter = false;             // pressed this frame
  bool backspace = false;         // pressed this frame
  bool backspaceDown = false;     // held
  // Canvas units at the bottom of the screen that are covered (the editor's bars in play).
  float bottomInset = 0.0f;
};

struct StageView;  // what the screen shows (src/stage_view.h)

class CompanionRunner {
 public:
  static CompanionRunner& instance();
  CompanionRunner();
  ~CompanionRunner();

  // Finds the first CompanionStage2D and starts its companion. projectDir: where the save file is.
  void start(nodes::SceneTree& tree, const std::string& projectDir);
  // Returns texts for the log, like "action prank" or "feedback prank -0.8 chat".
  std::vector<std::string> step(nodes::SceneTree& tree, float dt, const StageInput& in);
  void stop();
  bool active() const { return companion_ != nullptr; }
  Companion* companion() { return companion_.get(); }
  // What to draw: the running screen in play, a still preview in the editor.
  const StageView& view() const;

  // Console commands (docs/background-dev.md): act, praise, watch, scold, say TEXT, wait [SECONDS],
  // status, reset. `out` is what to print. False when the command could not be done.
  bool command(nodes::SceneTree& tree, const std::vector<std::string>& args, std::string& out);

 private:
  void handleEvents(nodes::SceneTree& tree, std::vector<std::string>& log);
  void refresh(bool showChange);
  void writeStatus(nodes::SceneTree& tree);
  void sayInput();

  std::unique_ptr<Companion> companion_;
  std::unique_ptr<StageView> view_;
  mutable std::unique_ptr<StageView> preview_;  // made the first time the editor draws the node
  nodes::NodeId node_ = nodes::kNoNode;
  float backspaceHeld_ = 0.0f;
  std::string lastNote_;
};

}  // namespace devibe::companion
