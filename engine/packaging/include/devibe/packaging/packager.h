#pragma once
// Makes the builds: the game folder, the zip, Setup.exe and the Steam upload folder.
//
// The work runs in stages on its own thread, so the editor stays alive and can show which stage
// is running, for how long, and a turning mark. The console runs the same job and waits for it.
//
//   <output>/<version>/
//     windows/<exe name>/      the game: exe, runtime DLLs, data/, licenses/, README.txt
//     download/<name>-<version>-win64.zip        (and -setup.exe)
//     steam/                   see steam.h
//     build_report.txt         what was made, sizes, checks

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "devibe/packaging/settings.h"
#include "devibe/project/project.h"

namespace devibe::packaging {

struct PackageRequest {
  project::Project project;
  PackageSettings settings;
  // The program a packaged game runs on: the engine's own exe (it turns into the game when
  // game.devibe.json sits next to it). Next to it: redist/ (runtime DLLs), licenses/ and the
  // installer stub, put there by the build (sandbox/packaging/packaging.cmake).
  std::filesystem::path templateExe;
  std::string engineVersion;
};

enum class StageState : std::uint8_t { Waiting, Running, Done, Failed, Skipped };

struct Stage {
  std::string id;     // "check", "exe", "data", "runtime", "test", "zip", "installer", "steam", "report"
  std::string label;  // Japanese, for people
  StageState state = StageState::Waiting;
  double seconds = 0.0;  // how long it took (or has been running)
  std::string note;      // "42 ファイル / 12.3 MB", or why it was skipped / failed
};

struct Output {
  std::string label;  // "配布用フォルダー"
  std::filesystem::path path;
  std::uintmax_t bytes = 0;
};

struct Progress {
  std::vector<Stage> stages;
  int current = -1;      // index of the running stage
  bool running = false;
  bool finished = false;
  bool ok = false;
  bool cancelled = false;
  double seconds = 0.0;  // since the start
  std::string item;      // the file being worked on
  float fraction = -1.0f;  // how far the running stage is, 0..1 (-1: cannot be told)
  std::vector<std::string> log;
  std::vector<std::string> warnings;
  std::vector<Output> outputs;
  std::string error;
  std::filesystem::path outputRoot;
};

class PackageJob {
 public:
  PackageJob();
  ~PackageJob();  // asks a running job to stop and waits for it
  PackageJob(const PackageJob&) = delete;
  PackageJob& operator=(const PackageJob&) = delete;

  // Starts on another thread. False if a job is already running.
  bool start(PackageRequest request);
  // Runs on this thread until done. onChange is called when a stage starts or ends.
  Progress run(PackageRequest request, const std::function<void(const Progress&)>& onChange = {});
  void cancel();  // stops after the file being worked on
  bool running() const;
  Progress progress() const;  // a copy; safe to call from the UI every frame

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// "0:07", "2:35"
std::string formatElapsed(double seconds);
// One stage's time: "0.3 秒" while short (most stages are), "0:12" from ten seconds on.
std::string formatStageTime(double seconds);
// The stages a request goes through (all Waiting), so the UI can show the list before starting.
std::vector<Stage> plannedStages(const PackageSettings& settings);
// "<name>-<version>-win64": the base name of the zip and Setup.exe.
std::string downloadBaseName(const PackageSettings& settings);

}  // namespace devibe::packaging
