#pragma once
// The console: type commands to the editor and read what happened (docs/background-dev.md).
//
// Two ways to use it:
//   - in the editor: the "コンソール" tab at the bottom (commands, plus the log file)
//   - without a visible window: DevibeSandbox --console           (commands from the keyboard / a pipe)
//                               DevibeSandbox --console --run "status; list; screenshot shot.png"
//     This is how the AI checks things in the background while R uses the editor.
//
// It also watches for newer code than the running program (the AI changed something) and can
// open the editor again with the latest code ("最新にして開き直す").

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace devibe::app {

class Editor;

class Console {
 public:
  Console(Editor& editor, std::filesystem::path engineRoot);

  // Runs one line ("place cube 1 0 2"). Several commands can be joined with ';'.
  // Returns false if a command failed (it is also counted in errorCount()).
  bool run(const std::string& line);
  int errorCount() const { return errors_; }

  // Work the frame loop does for the console:
  int framesToRun = 0;             // "frames N": let the game run N frames before the next command
  std::string pendingScreenshot;   // "screenshot FILE": save the picture after a few frames
  int screenshotFrames = 0;
  std::vector<std::string> waiting;  // commands after a "frames" / "screenshot" on the same line
  bool quit = false;               // "quit" (only without a window: the editor is never closed by a command)
  bool headless = false;           // started with --console
  void screenshotSaved(bool ok);   // called by the frame loop

  // The bottom tab in the editor.
  void draw(bool ja, bool* open);
  static constexpr const char* kWindowId = "###console";

  // Newer code than this program (checked every few seconds). exe empty: off.
  void watchForNewCode(std::filesystem::path exe) { exe_ = std::move(exe); }
  void tick(float dt);
  bool codeIsNewer() const { return codeNewer_; }
  // Closes the editor and opens it again after building the latest code (Windows).
  // Refuses when the scene has unsaved changes. Returns true if it started.
  bool restartWithLatest();

 private:
  struct Line {
    std::string text;
    int kind = 0;  // 0 output, 1 the command typed, 2 error
  };
  void print(const std::string& text, int kind = 0);
  bool runNodeCommand(const std::vector<std::string>& args, bool& handled);  // console_nodes.cpp
  bool runOne(const std::vector<std::string>& args);
  std::filesystem::path resolve(const std::string& file) const;
  void readLogTail();
  bool scanForNewerCode() const;

  Editor& ed_;
  std::filesystem::path root_;
  std::vector<Line> lines_;
  int errors_ = 0;
  char input_[512] = {};
  std::vector<std::string> history_;
  int historyPos_ = -1;
  bool scrollToEnd_ = false;
  bool refocus_ = false;
  bool showLog_ = false;
  std::vector<std::string> logLines_;
  float logAge_ = 1e9f;
  std::uintmax_t logSize_ = 0;
  std::filesystem::path exe_;
  float watchAge_ = 1e9f;
  bool codeNewer_ = false;

 public:
  // Up / Down in the input line go through earlier commands.
  int historyCallback(void* data);
};

}  // namespace devibe::app
