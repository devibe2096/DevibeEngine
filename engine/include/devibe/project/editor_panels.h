#pragma once
// Data behind two editor panels (no window or GPU needed, so it is tested on its own):
//   Fast Scene  : a hand-made list of scenes to jump to (groups, order, check marks, thumbnails)
//   FileSystem  : back / forward history, folder colors, the filter
// Both keep their state inside the project, in <project>/.devibe/ (thumbnails in .devibe/cache/).

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "devibe/project/project.h"

namespace devibe::project {

// "scenes/town.scene.json" style path (UTF-8, '/' between folders) of a file inside the project.
// Empty when the file is not inside the project folder.
std::string projectRelative(const Project& project, const std::filesystem::path& full);
// What the panels show: "project://scenes/town.scene.json" ("project://" alone for the top folder).
std::string displayPath(const std::string& relative);
std::filesystem::path editorDataDir(const Project& project);  // <project>/.devibe

// ---------------------------------------------------------------- Fast Scene

struct FastScene {
  std::string path;   // relative to the project, see projectRelative()
  std::string group;  // "" = no group
  bool checked = false;
  bool operator==(const FastScene&) const = default;
};

struct FastSceneList {
  std::vector<std::string> groups;  // made by hand, in this order (an entry's group is always one of them or "")
  std::vector<FastScene> scenes;

  int indexOf(const std::string& path) const;  // -1 when not listed
  // Adds at the end. False when it is already in the list (then nothing changes).
  bool add(const std::string& path, const std::string& group = "");
  bool remove(int index);
  // Moves one place up (-1) or down (+1) among the scenes shown with the same group filter
  // (shownGroup: nullptr = all groups). False when it is already at that end.
  bool move(int index, int delta, const std::string* shownGroup = nullptr);
  int removeChecked();  // returns how many were removed
  bool addGroup(const std::string& name);  // false for "" or a name already there
  // Removes the group; its scenes go back to "no group".
  bool removeGroup(const std::string& name);
  bool operator==(const FastSceneList&) const = default;
};

std::filesystem::path fastSceneFile(const Project& project);  // <project>/.devibe/fast_scenes.json
bool loadFastScenes(const std::filesystem::path& file, FastSceneList& out, std::string* error = nullptr);
bool saveFastScenes(const std::filesystem::path& file, const FastSceneList& list, std::string* error = nullptr);

// Copies a scene file next to itself as "<name>_copy.scene.json" (then _copy2, _copy3 ...).
// Returns the new relative path, or nothing on failure.
std::optional<std::string> duplicateSceneFile(const Project& project, const std::string& relative,
                                              std::string* error = nullptr);
// Where the small picture of a scene is kept: <project>/.devibe/cache/thumbnails/<path with __>.png
std::filesystem::path thumbnailFile(const Project& project, const std::string& relative);
// Shrinks a picture (RGBA, rows top to bottom) to w x h, cutting the sides or top/bottom so it is
// not squashed. Each output pixel is the average of the source pixels under it.
std::vector<std::uint8_t> makeThumbnail(const std::vector<std::uint8_t>& rgba, int width, int height, int w, int h);

// ---------------------------------------------------------------- FileSystem

// Back / forward like a web browser. Going somewhere new drops the "forward" steps.
class NavHistory {
 public:
  explicit NavHistory(std::string start = "") : items_{std::move(start)} {}
  const std::string& current() const { return items_[pos_]; }
  void go(const std::string& place);  // no-op when already there
  bool canBack() const { return pos_ > 0; }
  bool canForward() const { return pos_ + 1 < items_.size(); }
  bool back();
  bool forward();

 private:
  std::vector<std::string> items_;
  std::size_t pos_ = 0;
};

// Folder colors: the standard folders have their own color (scenes orange, images green ...),
// any folder can be given one by hand, and sub folders take the color of the nearest colored parent.
struct FolderColors {
  std::map<std::string, std::uint32_t> custom;  // relative folder -> 0xRRGGBB
  // nothing when the folder (and its parents) has no color
  std::optional<std::uint32_t> colorOf(const std::string& relativeFolder) const;
  bool operator==(const FolderColors&) const = default;
};
std::optional<std::uint32_t> standardFolderColor(const std::string& topFolder);
// The colors offered in the "folder color" menu (0xRRGGBB, with a Japanese and an English name).
struct NamedColor {
  std::uint32_t rgb;
  const char* ja;
  const char* en;
};
const std::vector<NamedColor>& folderColorChoices();
std::filesystem::path folderColorFile(const Project& project);  // <project>/.devibe/folder_colors.json
bool loadFolderColors(const std::filesystem::path& file, FolderColors& out);
bool saveFolderColors(const std::filesystem::path& file, const FolderColors& colors);

// The FileSystem filter: every word (split by spaces) must be in the name, upper/lower case
// ignored; a word with * or ? is a wildcard pattern ("*.png"). An empty filter matches everything.
bool matchesFilter(const std::string& name, const std::string& filter);

struct DirEntry {
  std::string name;      // UTF-8
  std::string relative;  // from the project folder
  bool isDir = false;
  std::uintmax_t bytes = 0;
};
// One folder's contents: folders first, then files, each by name. Hidden entries (".devibe",
// ".gitkeep" ...) are left out.
std::vector<DirEntry> listFolder(const Project& project, const std::string& relativeFolder);
// Every file under the project (hidden ones left out) whose name matches the filter.
std::vector<DirEntry> findFiles(const Project& project, const std::string& filter, std::size_t limit = 500);

}  // namespace devibe::project
