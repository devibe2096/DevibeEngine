#pragma once
// A packaged game. The export copies the engine's program next to the game's data and writes
// game.devibe.json beside it; when that file is there, the same program starts as the game:
// no editor panels, the project's main scene in play at once, the game's own name, icon and
// window size, the log under %LOCALAPPDATA%.
//
// Keys for players: F11 or Alt+Enter switch full screen.
// Command line (used by the export's start test): --hidden, --frames N, --selftest,
// --screenshot FILE, --windowed, --fullscreen.

#include <optional>

namespace devibe::app {

// Nothing when this is the editor (no game.devibe.json next to the program); otherwise the game
// ran and this is its exit code.
std::optional<int> runPackagedGame(int argc, char** argv);

}  // namespace devibe::app
