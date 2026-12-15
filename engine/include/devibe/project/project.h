#pragma once
// A game project: one folder with a fixed layout, like Godot / Unreal projects.
//
//   MyGame/
//     project.devibe.json   name, main scene, engine version   <- this file marks the folder as a project
//     scenes/   *.scene.json        maps and levels
//     ui/       *.ui.json           screen UI (Canvas Conductor format)
//     images/   png jpg ...         pictures, textures, sprites
//     models/   gltf glb            3D models
//     audio/    wav ogg mp3         sounds and music
//     scripts/                      game code
//     fonts/    ttf otf
//     data/     json csv            tables, parameters
//     input.json                    key / controller bindings
//     exports/                      files written for other engines (not kept in git)
//
// Because every kind of file has one place, the engine can list them (asset browser), and a
// person or an AI only has to look in one folder for one kind of thing.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace devibe::project {

inline constexpr const char* kProjectFile = "project.devibe.json";

enum class AssetKind : std::uint8_t { Scene, Ui, Image, Model, Audio, Script, Font, Data, Other, Material };

struct FolderInfo {
  const char* folder;  // "scenes"
  AssetKind kind;
  const char* labelJa;  // "シーン"
};
// The standard folders, in display order.
const std::vector<FolderInfo>& standardFolders();
const char* assetKindLabel(AssetKind kind);
// What kind of asset a file is, from its name (".scene.json" -> Scene, ".png" -> Image ...).
AssetKind assetKindFromName(const std::filesystem::path& file);

struct Project {
  std::filesystem::path dir;  // the project folder
  std::string name;
  std::string mainScene = "scenes/main.scene.json";  // relative to dir
  std::string engineVersion;  // version that last saved the project

  std::filesystem::path path(const std::string& relative) const;  // a UTF-8 path inside the project
  std::filesystem::path scenesDir() const { return dir / "scenes"; }
  std::filesystem::path uiDir() const { return dir / "ui"; }
  std::filesystem::path inputFile() const { return dir / "input.json"; }
  std::filesystem::path exportsDir() const { return dir / "exports"; }
};

bool isProjectFolder(const std::filesystem::path& dir);
std::optional<Project> loadProject(const std::filesystem::path& dir, std::string* error = nullptr);
bool saveProject(const Project& project, std::string* error = nullptr);
// Makes a new project folder with the standard layout and an empty stage as the main scene
// (scenes/main.scene.json: only the player). Fails if the folder has files in it.
std::optional<Project> createProject(const std::filesystem::path& dir, const std::string& name,
                                     const std::string& engineVersion, std::string* error = nullptr);

struct Asset {
  std::filesystem::path relative;  // from the project folder, e.g. "images/tree.png"
  AssetKind kind = AssetKind::Other;
  std::uintmax_t bytes = 0;
};
// Every file in the project's standard folders (not exports/), sorted by folder then name.
std::vector<Asset> listAssets(const Project& project);

// ---- recently opened projects (kept per user, outside any project) ----
struct RecentProject {
  std::filesystem::path dir;
  std::string name;
  std::int64_t lastOpened = 0;  // seconds since 1970
};
class RecentProjects {
 public:
  explicit RecentProjects(std::filesystem::path file);
  // The usual place: %APPDATA%\DevibeEngine (Windows), ~/Library/Application Support/DevibeEngine
  // (macOS), ~/.config/DevibeEngine (Linux).
  static std::filesystem::path defaultFile();

  const std::vector<RecentProject>& items() const { return items_; }
  void touch(const Project& project, std::int64_t now);  // move to the top
  void remove(const std::filesystem::path& dir);
  bool save() const;

 private:
  std::filesystem::path file_;
  std::vector<RecentProject> items_;
};

}  // namespace devibe::project
