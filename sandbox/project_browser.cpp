#include "project_browser.h"

#include <chrono>
#include <ctime>

#include <imgui.h>

#include "devibe/version.h"
#include "os_open.h"

namespace devibe::app {

namespace fs = std::filesystem;

namespace {
std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
const char* T(bool ja, const char* j, const char* e) { return ja ? j : e; }

bool inputText(const char* label, std::string& value) {
  char buf[512];
  std::snprintf(buf, sizeof(buf), "%s", value.c_str());
  const bool changed = ImGui::InputText(label, buf, sizeof(buf));
  if (changed) value = buf;
  return changed;
}

std::string whenText(std::int64_t t, bool ja) {
  if (t <= 0) return "";
  const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch()).count();
  const std::int64_t d = now - t;
  char buf[64];
  if (d < 3600) std::snprintf(buf, sizeof(buf), ja ? "%lld 分前" : "%lld min ago", static_cast<long long>(d / 60));
  else if (d < 86400) std::snprintf(buf, sizeof(buf), ja ? "%lld 時間前" : "%lld h ago", static_cast<long long>(d / 3600));
  else std::snprintf(buf, sizeof(buf), ja ? "%lld 日前" : "%lld days ago", static_cast<long long>(d / 86400));
  return buf;
}
}  // namespace

ProjectBrowser::ProjectBrowser(project::RecentProjects& recent, fs::path engineRoot)
    : recent_(recent), engineRoot_(std::move(engineRoot)) {
  newParent_ = toUtf8(documentsFolder() / "Devibe Projects");
}

std::optional<project::Project> ProjectBrowser::open(const fs::path& dir) {
  std::string error;
  auto p = project::loadProject(dir, &error);
  if (!p) message_ = error;
  return p;
}

std::optional<project::Project> ProjectBrowser::draw(bool ja) {
  std::optional<project::Project> chosen;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{28, 22});
  ImGui::Begin("##projects", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImGui::PopStyleVar();

  ImGui::SetWindowFontScale(1.5f);
  ImGui::TextUnformatted("Devibe Engine");
  ImGui::SetWindowFontScale(1.0f);
  ImGui::SameLine();
  ImGui::TextDisabled("version %s", DEVIBE_VERSION);
  ImGui::TextDisabled("%s", T(ja, "開くプロジェクトを選ぶか、新しく作ってください。", "Choose a project to open, or make a new one."));
  ImGui::Spacing();

  const float rightW = 380.0f;
  const float leftW = ImGui::GetContentRegionAvail().x - rightW - 20.0f;

  // ---- left: recent projects ----
  ImGui::BeginChild("recent", ImVec2{leftW, -40}, ImGuiChildFlags_Borders);
  ImGui::SeparatorText(T(ja, "最近のプロジェクト", "Recent projects"));
  const fs::path starter = engineRoot_ / "projects" / "starter";
  fs::path removeDir;
  int shown = 0;
  auto card = [&](const fs::path& dir, const std::string& name, const std::string& sub, bool removable) {
    ImGui::PushID(toUtf8(dir).c_str());
    const bool exists = project::isProjectFolder(dir);
    const ImVec2 size{ImGui::GetContentRegionAvail().x - (removable ? 70.0f : 0.0f), 54};
    if (!exists) ImGui::BeginDisabled();
    if (ImGui::Selectable("##card", false, ImGuiSelectableFlags_AllowDoubleClick, size)) chosen = open(dir);
    const ImVec2 min = ImGui::GetItemRectMin();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2{min.x, min.y}, ImVec2{min.x + 6, min.y + size.y}, IM_COL32(245, 166, 60, exists ? 255 : 80));
    dl->AddText(ImVec2{min.x + 16, min.y + 6}, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
    const std::string line = exists ? toUtf8(dir) + (sub.empty() ? "" : "   ・ " + sub)
                                    : toUtf8(dir) + T(ja, "   ・ 見つかりません", "   - not found");
    dl->AddText(ImVec2{min.x + 16, min.y + 30}, ImGui::GetColorU32(ImGuiCol_TextDisabled), line.c_str());
    if (!exists) ImGui::EndDisabled();
    if (removable) {
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "外す", "Remove"), ImVec2{64, size.y})) removeDir = dir;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "一覧から消すだけで、フォルダーは消しません", "Only from this list; the folder stays"));
    }
    ImGui::PopID();
    ++shown;
  };
  for (const project::RecentProject& r : recent_.items()) card(r.dir, r.name, whenText(r.lastOpened, ja), true);
  if (!removeDir.empty()) {
    recent_.remove(removeDir);
    recent_.save();
  }
  bool starterListed = false;
  for (const project::RecentProject& r : recent_.items())
    if (fs::absolute(r.dir).lexically_normal() == fs::absolute(starter).lexically_normal()) starterListed = true;
  if (!starterListed && project::isProjectFolder(starter)) {
    ImGui::SeparatorText(T(ja, "見本", "Sample"));
    card(starter, T(ja, "はじめのプロジェクト（見本）", "Starter project (sample)"), "", false);
  }
  if (shown == 0) ImGui::TextDisabled("%s", T(ja, "（まだありません）", "(none yet)"));
  ImGui::EndChild();

  // ---- right: new / open ----
  ImGui::SameLine(0, 20);
  ImGui::BeginChild("actions", ImVec2{rightW, -40}, ImGuiChildFlags_Borders);
  ImGui::SeparatorText(T(ja, "新しいプロジェクト", "New project"));
  ImGui::TextUnformatted(T(ja, "名前", "Name"));
  ImGui::SetNextItemWidth(-1);
  inputText("##name", newName_);
  ImGui::TextUnformatted(T(ja, "作る場所", "Location"));
  ImGui::SetNextItemWidth(-70);
  inputText("##parent", newParent_);
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "選ぶ", "Browse"), ImVec2{-1, 0})) {
    const fs::path p = pickFolder(T(ja, "プロジェクトを作る場所", "Where to make the project"));
    if (!p.empty()) newParent_ = toUtf8(p);
  }
  const fs::path target = fromUtf8(newParent_) / fromUtf8(newName_);
  ImGui::TextDisabled("%s", toUtf8(target).c_str());
  ImGui::BeginDisabled(newName_.empty() || newParent_.empty());
  if (ImGui::Button(T(ja, "作って開く", "Create and open"), ImVec2{-1, 36})) {
    std::string error;
    if (auto p = project::createProject(target, newName_, DEVIBE_VERSION, &error)) {
      chosen = *p;
    } else {
      message_ = error;
    }
  }
  ImGui::EndDisabled();
  ImGui::Spacing();
  ImGui::SeparatorText(T(ja, "フォルダーから開く", "Open a folder"));
  ImGui::TextWrapped("%s", T(ja, "project.devibe.json が入ったフォルダーを選んでください。",
                             "Choose a folder that has project.devibe.json in it."));
  if (ImGui::Button(T(ja, "開く…", "Open..."), ImVec2{-1, 36})) {
    const fs::path p = pickFolder(T(ja, "開くプロジェクトのフォルダー", "Project folder to open"));
    if (!p.empty()) chosen = open(p);
  }
  ImGui::EndChild();

  if (!message_.empty()) ImGui::TextColored(ImVec4{1.0f, 0.55f, 0.45f, 1.0f}, "%s", message_.c_str());
  else ImGui::TextDisabled("%s", T(ja, "ダブルクリックでも開けます。", "Double-click works too."));
  ImGui::End();
  return chosen;
}

}  // namespace devibe::app
