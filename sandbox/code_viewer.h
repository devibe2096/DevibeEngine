#pragma once
// In-app window for looking at the engine's own source code:
//  - Files:   folder tree, source with line numbers + colors, search, marks on changed lines
//  - Changes: what changed (not yet committed, and each recent commit) as a diff with line
//             numbers; click a line to open the file there
//  - Errors:  errors / warnings from the last build, click to jump to the line
// It refreshes itself when files, git state or the build log change.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "devibe/core/build_log.h"
#include "devibe/core/diff.h"

struct ImFont;

namespace devibe::app {

class CodeViewer {
 public:
  void setRoot(const std::filesystem::path& root);
  const std::filesystem::path& root() const { return root_; }

  void draw(bool* open, bool japanese, ImFont* codeFont);

  void openFile(const std::filesystem::path& path, int line = 0);
  void showTab(int tab) { requestedTab_ = tab; }  // 0 files, 1 changes, 2 errors
  void refresh();                                 // re-read file list, git and build log
  void setSearch(const std::string& text);

 private:
  struct ChangedFile {
    std::string status;  // "M", "A", "D", "??" ...
    std::string path;    // relative to root
  };
  struct Commit {
    std::string hash, date, subject;
  };
  struct DirNode {
    std::map<std::string, DirNode> dirs;
    std::vector<std::string> files;  // relative paths
  };

  void drawFilesTab(bool ja, ImFont* codeFont);
  void drawFileTree(const DirNode& node, const std::string& current, bool ja);
  void drawFileView(bool ja, ImFont* codeFont);
  void drawChangesTab(bool ja, ImFont* codeFont);
  void drawErrorsTab(bool ja);
  void loadDiff(const std::string& gitArgs, const std::string& title);
  void reloadCurrentFile();
  void updateSearch();
  void jumpToMatch(int index);
  void pollForChanges();
  std::string git(const std::string& args) const;
  const ChangedFile* changeFor(const std::string& relPath) const;
  std::string relative(const std::filesystem::path& p) const;

  std::filesystem::path root_;
  std::vector<std::string> files_;  // relative paths
  DirNode tree_;
  char filter_[128] = {};

  // open file
  std::filesystem::path currentFile_;
  std::filesystem::file_time_type currentFileTime_{};
  std::vector<std::string> lines_;
  std::vector<bool> lineStartsInComment_;
  std::vector<LineChange> marks_;
  int targetLine_ = 0;
  bool scrollToTarget_ = false;
  float fontSize_ = 16.0f;

  // search in file
  char search_[128] = {};
  std::string lastSearch_;
  struct Match {
    int line;  // 0-based
    int column;
  };
  std::vector<Match> matches_;
  int currentMatch_ = -1;
  bool focusSearch_ = false;

  // git
  bool gitAvailable_ = false;
  std::string lastStatusText_;
  std::vector<ChangedFile> changes_;
  std::vector<Commit> commits_;
  std::string diffTitle_;
  std::string diffArgs_;
  std::vector<DiffLine> diff_;

  // build log
  std::vector<BuildMessage> messages_;
  std::string buildLogInfo_;
  std::filesystem::file_time_type buildLogTime_{};

  bool autoRefresh_ = true;
  double lastPoll_ = 0.0;
  int requestedTab_ = -1;
  bool loaded_ = false;
};

}  // namespace devibe::app
