#pragma once
// What a packaged game is called and what goes into it. Kept in the project as
// package.devibe.json, edited in the editor's "パッケージ化" window (docs/packaging.md).

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "devibe/project/project.h"

namespace devibe::packaging {

inline constexpr const char* kSettingsFile = "package.devibe.json";  // in the project folder
inline constexpr const char* kGameFile = "game.devibe.json";         // next to a packaged game's exe
inline constexpr const char* kGameDataDir = "data";                  // the project's files in a packaged game
inline constexpr const char* kGameIconFile = "app_icon.png";         // in data/: the window's picture

struct SteamSettings {
  bool enabled = false;
  std::string appId;        // numbers, from the Steamworks page of the game
  std::string depotId;      // numbers, usually appId + 1
  std::string branch;       // "" = do not set a branch live after uploading (done by hand on the site)
  std::string description;  // shown in the build list on Steamworks; "" = "<name> <version>"
};

struct PackageSettings {
  // ---- the app ----
  std::string appName;            // shown in the title bar, installer, file properties
  std::string exeName;            // file name without ".exe"
  std::string version = "1.0.0";  // 1 to 4 numbers with dots
  std::string company;            // author / circle / company
  std::string copyright;
  std::string description;        // one line, in the exe's properties
  std::string icon;               // PNG inside the project ("" = the engine's picture)
  // ---- the window ----
  int windowWidth = 1280;
  int windowHeight = 720;
  bool fullscreen = false;
  bool resizable = true;
  bool vsync = true;
  // ---- the files ----
  std::vector<std::string> exclude;     // file name patterns left out of the build ("*.psd")
  std::vector<std::string> extraFiles;  // project files copied next to the exe (manual.pdf ...)
  bool readme = true;                   // write README.txt (how to start, where the log is)
  // ---- where it goes ----
  std::string outputDir = "builds";  // inside the project, or a full path
  bool makeZip = true;               // download shops
  bool makeInstaller = false;        // Setup.exe
  bool smokeTest = true;             // start the finished game once without a window
  SteamSettings steam;

  bool operator==(const PackageSettings&) const;
};

// Names from the project, the usual patterns for files that are only needed while making the game.
PackageSettings defaultSettings(const project::Project& project);
const std::vector<std::string>& defaultExcludes();
// A project without the file gets defaultSettings (that is not an error).
bool loadSettings(const project::Project& project, PackageSettings& out, std::string* error = nullptr);
bool saveSettings(const project::Project& project, const PackageSettings& settings, std::string* error = nullptr);

enum class Severity : std::uint8_t { Error, Warning };
struct Issue {
  Severity severity = Severity::Error;
  std::string field;  // "appName", "icon", "steam.appId" ... (the UI shows the text next to that field)
  std::string text;
};
// Everything that would make a bad build. Errors stop the export, warnings do not.
std::vector<Issue> validate(const project::Project& project, const PackageSettings& settings);
bool hasErrors(const std::vector<Issue>& issues);
const Issue* issueFor(const std::vector<Issue>& issues, const std::string& field);

// "1.2.3" -> {1, 2, 3, 0}. False unless it is 1 to 4 numbers (0..65535) with dots between.
bool parseVersion(const std::string& text, std::array<std::uint16_t, 4>& out);
// True when the name can be a Windows file name as it is (no \ / : * ? " < > |, no dot or space at the end ...).
bool isSafeFileName(const std::string& utf8);
// A file name close to the text: bad characters become '_'.
std::string safeFileName(const std::string& utf8);
// '*' = any run of characters, '?' = one character; letters match in any case. Matches the whole name.
bool globMatch(const std::string& pattern, const std::string& name);

struct ContentFile {
  std::filesystem::path source;  // full path
  std::string relative;          // from the project folder, with '/'
  std::uintmax_t bytes = 0;
};
// The project files a packaged game gets in its data folder: the project file, input.json and the
// standard folders, minus the excluded patterns. Never the editor's own data, exports or builds.
std::vector<ContentFile> collectContent(const project::Project& project, const PackageSettings& settings);

// <output>/<version>: where one export puts everything.
std::filesystem::path outputRoot(const project::Project& project, const PackageSettings& settings);

// "12.3 MB"
std::string formatBytes(std::uintmax_t bytes);

// What a packaged game reads when it starts: game.devibe.json next to its exe (written by the export).
struct GameInfo {
  std::string name;
  std::string appVersion;
  std::string company;
  std::string saveFolder;  // under %LOCALAPPDATA%: logs
  std::string dataDir = kGameDataDir;
  int windowWidth = 1280, windowHeight = 720;
  bool fullscreen = false, resizable = true, vsync = true;
};
bool loadGameInfo(const std::filesystem::path& file, GameInfo& out, std::string* error = nullptr);

// UTF-8 <-> path (std::filesystem wants char8_t).
std::filesystem::path pathFromUtf8(const std::string& utf8);
std::string pathToUtf8(const std::filesystem::path& path);

}  // namespace devibe::packaging
