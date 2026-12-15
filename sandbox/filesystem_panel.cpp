#include "filesystem_panel.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <imgui.h>

#include "editor.h"
#include "fast_scene_panel.h"
#include "os_open.h"

namespace devibe::app {

namespace fs = std::filesystem;

namespace {
const char* T(bool ja, const char* j, const char* e) { return ja ? j : e; }
std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

ImU32 rgbToU32(std::uint32_t rgb, int alpha) {
  return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, alpha);
}
ImVec4 rgbToVec4(std::uint32_t rgb) {
  return ImVec4{((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, 1.0f};
}

std::string parentOf(const std::string& rel) {
  const auto slash = rel.rfind('/');
  return slash == std::string::npos ? std::string() : rel.substr(0, slash);
}

bool isScene(const std::string& name) {
  const std::string e = ".scene.json";
  return name.size() > e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0;
}

std::string sizeText(std::uintmax_t bytes) {
  char buf[32];
  if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
  else if (bytes < 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
  else std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  return buf;
}

// "project://scenes/" or "scenes" -> "scenes"
std::string normalizeTyped(std::string s) {
  const std::string prefix = "project://";
  if (s.rfind(prefix, 0) == 0) s.erase(0, prefix.size());
  std::replace(s.begin(), s.end(), '\\', '/');
  while (!s.empty() && s.back() == '/') s.pop_back();
  while (!s.empty() && s.front() == '/') s.erase(0, 1);
  return s;
}
}  // namespace

FileSystemPanel::FileSystemPanel(Editor& editor, FastScenePanel& fastScenes) : editor_(editor), fastScenes_(fastScenes) {}

void FileSystemPanel::load() {
  history_ = project::NavHistory("");
  colors_ = {};
  project::loadFolderColors(project::folderColorFile(editor_.project()), colors_);
  cache_.clear();
  selectedFile_.clear();
  revealFolder_.clear();
  filter_[0] = '\0';
  syncPathText();
}

void FileSystemPanel::syncPathText() {
  std::snprintf(path_, sizeof(path_), "%s", project::displayPath(history_.current()).c_str());
}

const std::vector<project::DirEntry>& FileSystemPanel::folder(const std::string& relative) {
  auto it = cache_.find(relative);
  if (it == cache_.end()) it = cache_.emplace(relative, project::listFolder(editor_.project(), relative)).first;
  return it->second;
}

bool FileSystemPanel::navigate(const std::string& relativeFolder) {
  const std::string rel = normalizeTyped(relativeFolder);
  std::error_code ec;
  if (!fs::is_directory(rel.empty() ? editor_.project().dir : editor_.project().dir / fromUtf8(rel), ec)) return false;
  history_.go(rel);
  revealFolder_ = rel;
  syncPathText();
  return true;
}

bool FileSystemPanel::back() {
  if (!history_.back()) return false;
  revealFolder_ = history_.current();
  syncPathText();
  return true;
}

bool FileSystemPanel::forward() {
  if (!history_.forward()) return false;
  revealFolder_ = history_.current();
  syncPathText();
  return true;
}

void FileSystemPanel::setFilter(const std::string& text) {
  std::snprintf(filter_, sizeof(filter_), "%s", text.c_str());
}

std::vector<project::DirEntry> FileSystemPanel::filteredFiles() const {
  return project::findFiles(editor_.project(), filter_);
}

void FileSystemPanel::setFolderColor(const std::string& relativeFolder, std::optional<std::uint32_t> rgb) {
  if (rgb) colors_.custom[relativeFolder] = *rgb;
  else colors_.custom.erase(relativeFolder);
  project::saveFolderColors(project::folderColorFile(editor_.project()), colors_);
}

void FileSystemPanel::openFile(const std::string& relative) {
  selectedFile_ = relative;
  const fs::path full = editor_.project().dir / fromUtf8(relative);
  if (isScene(relative)) editor_.requestOpenScene(full, false);
  else openWithSystem(full);
}

// ---------------------------------------------------------------- drawing

void FileSystemPanel::draw(bool ja, bool* open) {
  if (!ImGui::Begin(T(ja, "FileSystem###filesystem", "FileSystem###filesystem"), open, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  cacheAge_ += ImGui::GetIO().DeltaTime;
  if (cacheAge_ > 2.0f) {  // files come and go outside the editor too
    cache_.clear();
    filteredFor_ = "\x01";
    cacheAge_ = 0.0f;
  }
  drawToolbar(ja);

  const float footer = ImGui::GetFrameHeightWithSpacing();
  ImGui::BeginChild("##tree", ImVec2{0, -footer}, ImGuiChildFlags_Borders);
  if (filter_[0] != '\0') {
    if (filteredFor_ != filter_) {
      filtered_ = filteredFiles();
      filteredFor_ = filter_;
    }
    for (const project::DirEntry& e : filtered_) drawFile(ja, e, 0, true);
    if (filtered_.empty()) ImGui::TextDisabled("%s", T(ja, "（合うファイルがありません）", "(no matching files)"));
  } else {
    project::DirEntry root;
    root.name = "project://";
    root.isDir = true;
    drawFolder(ja, root, 0);
  }
  ImGui::EndChild();
  revealFolder_.clear();

  // the chosen file's (or folder's) path
  const std::string shown = selectedFile_.empty() ? history_.current() : selectedFile_;
  ImGui::TextDisabled("%s", project::displayPath(shown).c_str());
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", toUtf8(editor_.project().dir / fromUtf8(shown)).c_str());
  ImGui::End();
}

void FileSystemPanel::drawToolbar(bool ja) {
  ImGui::BeginDisabled(!history_.canBack());
  if (ImGui::ArrowButton("##back", ImGuiDir_Left)) back();
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T(ja, "戻る", "Back"));
  ImGui::SameLine(0, 2);
  ImGui::BeginDisabled(!history_.canForward());
  if (ImGui::ArrowButton("##forward", ImGuiDir_Right)) forward();
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T(ja, "進む", "Forward"));
  ImGui::SameLine();
  const float refreshW = ImGui::CalcTextSize(T(ja, "読み直す", "Refresh")).x + ImGui::GetStyle().FramePadding.x * 2;
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  // wide panel: path and filter on one row (more room for the tree); narrow: the filter goes below
  const float avail = ImGui::GetContentRegionAvail().x - refreshW - spacing;
  const bool oneRow = avail > 460.0f;
  const float filterW = oneRow ? std::min(260.0f, avail * 0.4f) : 0.0f;
  ImGui::SetNextItemWidth(oneRow ? avail - filterW - spacing : avail);
  if (ImGui::InputText("##path", path_, sizeof(path_), ImGuiInputTextFlags_EnterReturnsTrue)) {
    if (!navigate(path_)) syncPathText();  // no such folder: show where we are again
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "場所（入力して Enter でも移動）", "Path (type and press Enter to go)"));
  ImGui::SameLine();
  if (oneRow) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(filterW);
    ImGui::InputTextWithHint("##filter", T(ja, "フィルター（例: town  *.png）", "Filter files (e.g. town  *.png)"), filter_, sizeof(filter_));
    ImGui::SameLine();
  }
  if (ImGui::Button(T(ja, "読み直す", "Refresh"))) cacheAge_ = 1e9f;
  if (oneRow) return;
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", T(ja, "フィルター（例: town  *.png）", "Filter files (e.g. town  *.png)"), filter_, sizeof(filter_));
}

void FileSystemPanel::drawFolder(bool ja, const project::DirEntry& entry, int depth) {
  const std::string& rel = entry.relative;
  const auto color = colors_.colorOf(rel);
  const bool current = history_.current() == rel;
  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                             ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
  if (current && selectedFile_.empty()) flags |= ImGuiTreeNodeFlags_Selected;
  if (depth == 0) flags |= ImGuiTreeNodeFlags_DefaultOpen;
  // open the way down to the folder we just went to
  if (!revealFolder_.empty() && (revealFolder_ == rel || revealFolder_.rfind(rel + "/", 0) == 0 || rel.empty()))
    ImGui::SetNextItemOpen(true);

  ImGui::PushID(rel.c_str());
  const ImVec2 rowMin = ImGui::GetCursorScreenPos();
  if (color) ImGui::PushStyleColor(ImGuiCol_Text, rgbToVec4(*color));
  const std::string label = "      " + entry.name;  // room for the color swatch
  const bool open = ImGui::TreeNodeEx("##folder", flags, "%s", label.c_str());
  if (color) ImGui::PopStyleColor();
  const ImVec2 itemMin = ImGui::GetItemRectMin(), itemMax = ImGui::GetItemRectMax();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (color) dl->AddRectFilled(ImVec2{rowMin.x - 4, itemMin.y}, ImVec2{itemMax.x, itemMax.y}, rgbToU32(*color, 34));
  // a small square of the folder's color (gray for folders without one)
  const float sx = itemMin.x + ImGui::GetTreeNodeToLabelSpacing() + 2, sy = (itemMin.y + itemMax.y) * 0.5f;
  const ImU32 sw = color ? rgbToU32(*color, 255) : IM_COL32(110, 114, 122, 255);
  dl->AddRectFilled(ImVec2{sx, sy - 5}, ImVec2{sx + 10, sy + 5}, sw, 2.0f);
  if (current && revealFolder_ == rel) ImGui::SetScrollHereY(0.2f);  // just went here: show it
  if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
    selectedFile_.clear();
    navigate(rel);
    revealFolder_.clear();  // clicking does not force it open
  }
  if (ImGui::BeginPopupContextItem("##folder_menu")) {
    folderMenu(ja, rel);
    ImGui::EndPopup();
  }
  if (open) {
    for (const project::DirEntry& e : folder(rel)) {
      if (e.isDir) drawFolder(ja, e, depth + 1);
      else drawFile(ja, e, depth + 1, false);
    }
    if (folder(rel).empty()) ImGui::TextDisabled("    %s", T(ja, "（空）", "(empty)"));
    ImGui::TreePop();
  }
  ImGui::PopID();
}

void FileSystemPanel::drawFile(bool ja, const project::DirEntry& entry, int /*depth*/, bool showPath) {
  ImGui::PushID(entry.relative.c_str());
  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                             ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
  if (selectedFile_ == entry.relative) flags |= ImGuiTreeNodeFlags_Selected;
  const std::string label = showPath ? project::displayPath(entry.relative) : entry.name;
  const bool scene = isScene(entry.name);
  if (scene) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.86f, 0.70f, 1.0f});
  ImGui::TreeNodeEx("##file", flags, "%s", label.c_str());
  if (scene) ImGui::PopStyleColor();
  const ImVec2 itemMin = ImGui::GetItemRectMin(), itemMax = ImGui::GetItemRectMax();
  // a light band of the folder's color, like the folder itself
  if (const auto color = colors_.colorOf(parentOf(entry.relative)))
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2{itemMin.x - 4, itemMin.y}, itemMax, rgbToU32(*color, 16));
  // size on the right
  const std::string size = sizeText(entry.bytes);
  const float sw = ImGui::CalcTextSize(size.c_str()).x;
  if (itemMax.x - itemMin.x > sw + ImGui::CalcTextSize(label.c_str()).x + 60)
    ImGui::GetWindowDrawList()->AddText(ImVec2{itemMax.x - sw - 6, itemMin.y + ImGui::GetStyle().FramePadding.y},
                                        ImGui::GetColorU32(ImGuiCol_TextDisabled), size.c_str());
  if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedFile_ = entry.relative;
  if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) openFile(entry.relative);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s\n%s\n%s", project::displayPath(entry.relative).c_str(), size.c_str(),
                      scene ? T(ja, "ダブルクリックでこのエディターで開く", "Double-click: open here")
                            : T(ja, "ダブルクリックでいつものアプリで開く", "Double-click: open in its usual app"));
  if (ImGui::BeginPopupContextItem("##file_menu")) {
    selectedFile_ = entry.relative;
    fileMenu(ja, entry);
    ImGui::EndPopup();
  }
  ImGui::PopID();
}

void FileSystemPanel::folderMenu(bool ja, const std::string& rel) {
  if (ImGui::BeginMenu(T(ja, "フォルダーの色", "Folder color"))) {
    const auto mine = colors_.custom.find(rel);
    for (const project::NamedColor& c : project::folderColorChoices()) {
      ImGui::PushID(static_cast<int>(c.rgb));
      ImGui::ColorButton("##sw", rgbToVec4(c.rgb), ImGuiColorEditFlags_NoTooltip, ImVec2{14, 14});
      ImGui::SameLine();
      if (ImGui::MenuItem(ja ? c.ja : c.en, nullptr, mine != colors_.custom.end() && mine->second == c.rgb))
        setFolderColor(rel, c.rgb);
      ImGui::PopID();
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "元の色に戻す", "Default color"), nullptr, false, mine != colors_.custom.end()))
      setFolderColor(rel, std::nullopt);
    ImGui::EndMenu();
  }
  if (ImGui::MenuItem(T(ja, "ここへ移動", "Go here"))) navigate(rel);
  if (ImGui::MenuItem(T(ja, "エクスプローラーで開く", "Open in file manager")))
    openWithSystem(rel.empty() ? editor_.project().dir : editor_.project().dir / fromUtf8(rel));
}

void FileSystemPanel::fileMenu(bool ja, const project::DirEntry& entry) {
  const fs::path full = editor_.project().dir / fromUtf8(entry.relative);
  if (ImGui::MenuItem(T(ja, "開く", "Open"))) openFile(entry.relative);
  if (isScene(entry.name)) {
    const bool listed = fastScenes_.list().indexOf(entry.relative) >= 0;
    if (ImGui::MenuItem(T(ja, "Fast Scene に追加", "Add to Fast Scene"), nullptr, false, !listed))
      fastScenes_.addScene(entry.relative);
  }
  if (ImGui::MenuItem(T(ja, "このフォルダーへ移動", "Go to its folder"))) navigate(parentOf(entry.relative));
  if (ImGui::MenuItem(T(ja, "エクスプローラーで表示", "Show in file manager"))) openWithSystem(full.parent_path());
  if (ImGui::MenuItem(T(ja, "パスをコピー", "Copy path"))) ImGui::SetClipboardText(project::displayPath(entry.relative).c_str());
}

}  // namespace devibe::app
