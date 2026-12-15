#pragma once
// FileSystem panel (after Godot's FileSystem dock): back / forward, the path, a filter, and the
// project's folders as a tree with colors (standard folders have their own color; right-click a
// folder to pick another). Double-click a scene to open it here, other files open in their usual app.
// Folder colors are kept in <project>/.devibe/folder_colors.json.

#include <map>
#include <string>
#include <vector>

#include "devibe/project/editor_panels.h"

namespace devibe::app {

class Editor;
class FastScenePanel;

class FileSystemPanel {
 public:
  static constexpr const char* kWindowId = "###filesystem";

  FileSystemPanel(Editor& editor, FastScenePanel& fastScenes);
  void load();  // the editor's project
  void draw(bool ja, bool* open);

  // --- actions (also used by the self test) ---
  bool navigate(const std::string& relativeFolder);  // false when there is no such folder
  bool back();
  bool forward();
  const std::string& currentFolder() const { return history_.current(); }
  void setFilter(const std::string& text);
  // what the tree shows when a filter is typed (flat list of matching files)
  std::vector<project::DirEntry> filteredFiles() const;
  void setFolderColor(const std::string& relativeFolder, std::optional<std::uint32_t> rgb);
  const project::FolderColors& colors() const { return colors_; }
  void openFile(const std::string& relative);

 private:
  const std::vector<project::DirEntry>& folder(const std::string& relative);
  void drawToolbar(bool ja);
  void drawFolder(bool ja, const project::DirEntry& entry, int depth);
  void drawFile(bool ja, const project::DirEntry& entry, int depth, bool showPath);
  void folderMenu(bool ja, const std::string& relative);
  void fileMenu(bool ja, const project::DirEntry& entry);
  void syncPathText();

  Editor& editor_;
  FastScenePanel& fastScenes_;
  project::NavHistory history_;
  project::FolderColors colors_;
  std::map<std::string, std::vector<project::DirEntry>> cache_;
  float cacheAge_ = 0.0f;
  std::string selectedFile_;
  std::string revealFolder_;  // open the tree down to here once (after navigating)
  char path_[512] = {};
  char filter_[128] = {};
  std::vector<project::DirEntry> filtered_;
  std::string filteredFor_;
};

}  // namespace devibe::app
