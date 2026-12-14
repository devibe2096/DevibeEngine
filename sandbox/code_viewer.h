#pragma once
// In-app window for looking at the engine's own source code:
//  - Files:   browse and read source files (with line numbers and colors)
//  - Changes: what changed (not yet committed, and each recent commit), shown as a diff
//  - Errors:  errors / warnings from the last build, click to jump to the line

#include <filesystem>
#include <string>
#include <vector>

#include "devibe/core/build_log.h"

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

 private:
  struct ChangedFile {
    std::string status;  // "M", "A", "D", "??" ...
    std::string path;    // relative to root
  };
  struct Commit {
    std::string hash, date, subject;
  };

  void drawFilesTab(bool ja, ImFont* codeFont);
  void drawChangesTab(bool ja, ImFont* codeFont);
  void drawErrorsTab(bool ja);
  void loadDiff(const std::string& gitArgs, const std::string& title);
  std::string git(const std::string& args) const;
  const ChangedFile* changeFor(const std::string& relPath) const;

  std::filesystem::path root_;
  std::vector<std::string> files_;  // relative paths
  char filter_[128] = {};

  // open file
  std::filesystem::path currentFile_;
  std::vector<std::string> lines_;
  std::vector<bool> lineStartsInComment_;
  int targetLine_ = 0;
  bool scrollToTarget_ = false;

  // git
  bool gitAvailable_ = false;
  std::vector<ChangedFile> changes_;
  std::vector<Commit> commits_;
  std::string diffTitle_;
  std::vector<std::string> diffLines_;
  int selectedChange_ = -1;  // -1 = all uncommitted

  // build log
  std::vector<BuildMessage> messages_;
  std::string buildLogInfo_;

  int requestedTab_ = -1;
  bool loaded_ = false;
};

}  // namespace devibe::app
