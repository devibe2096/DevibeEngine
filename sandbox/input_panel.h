#pragma once
// The game's input: actions ("jump", "confirm" ...) from the keyboard and controllers,
// plus the settings window where people see and change which key/button does what.

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "devibe/input/actions.h"
#include "devibe/platform/input.h"

namespace devibe::app {

class GameInput {
 public:
  explicit GameInput(std::filesystem::path settingsFile);

  // Once per frame, after the window read the keyboard.
  void update(const platform::Input& keyboard);
  const input::ActionState& state() const { return state_; }
  const input::ActionMap& map() const { return map_; }
  const input::InputFrame& frame() const { return frame_; }
  // For tests / demos: pretend controller `pad` is plugged in with these buttons and sticks.
  void simulatePad(int pad, const input::PadState& state) { simulated_[pad] = state; }

  bool save(std::string* error);
  bool load(std::string* error);

  // ImGui window. ja = Japanese labels.
  void drawSettings(bool* open, bool ja);
  // The type of controller to show button names for (last used, else first connected, else Xbox).
  input::PadType displayPadType() const;
  std::string status() const;

 private:
  std::filesystem::path file_;
  input::ActionMap map_;
  input::ActionState state_;
  input::InputFrame frame_, previous_;
  std::vector<std::unique_ptr<input::InputBackend>> backends_;
  std::map<int, input::PadState> simulated_;
  std::string backendError_;
  // "press a key to assign" mode
  int listeningAction_ = -1;
  int listenFrames_ = 0;
  std::string message_;
};

}  // namespace devibe::app
