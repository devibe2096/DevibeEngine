#pragma once
// The "パッケージ化" window: what the finished game is called, what goes into it, where it goes
// (download shops, Steam), and the export itself with its stages, times and a turning mark.
// The work is done by devibe::packaging (engine/packaging); this file is only the screen.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "devibe/packaging/packager.h"
#include "devibe/packaging/settings.h"
#include "devibe/render/renderer.h"

namespace devibe::app {

class Editor;

class PackagePanel {
 public:
  PackagePanel(Editor& editor, render::Renderer& renderer);
  ~PackagePanel();

  void open(int page = -1);  // shows the window (page: 0 app, 1 window, 2 files, 3 download, 4 Steam)
  bool isOpen() const { return open_; }
  void draw(bool ja);

  // ---- also used by the console (and so by tests) ----
  packaging::PackageSettings& settings();  // loads them from the project the first time
  bool save(std::string* error = nullptr);
  std::vector<packaging::Issue> issues();
  packaging::PackageRequest request();
  bool startExport(std::string* error = nullptr);  // on another thread; the window shows the progress
  packaging::PackageJob& job() { return job_; }
  bool exporting() const { return job_.running(); }

 private:
  void load();
  void refresh(bool force);
  void drawSettings(bool ja);
  void drawSidebar(bool ja, float width);
  void drawPageApp(bool ja);
  void drawPageWindow(bool ja);
  void drawPageFiles(bool ja);
  void drawPageDownload(bool ja);
  void drawPageSteam(bool ja);
  void drawFooter(bool ja);
  void drawExport(bool ja);
  bool textRow(const char* label, const char* id, std::string& value, const char* field, const char* help, const char* hint = nullptr);
  void issueText(const char* field);
  void rowLabel(const char* label);
  render::TextureHandle iconTexture(const std::string& relative);
  int pageIssues(int page, bool errors) const;

  Editor& editor_;
  render::Renderer& renderer_;
  bool open_ = false;
  bool loaded_ = false;
  int appearing_ = 0;  // frames left in which the window is put in the middle and in front
  int page_ = 0;
  packaging::PackageSettings settings_, saved_, checked_;
  std::vector<packaging::Issue> issues_;
  std::vector<packaging::ContentFile> content_;
  std::uintmax_t contentBytes_ = 0;
  std::vector<std::string> pngFiles_;
  double lastRefresh_ = -1e9;
  std::string excludeText_, extraText_;  // the lists as text, one per line
  std::string message_;                  // "保存しました" in the footer
  double messageUntil_ = 0.0;
  bool showExport_ = false;  // the progress view instead of the settings
  bool showLog_ = false;
  packaging::PackageJob job_;
  std::map<std::string, render::TextureHandle> iconTextures_;
};

}  // namespace devibe::app
