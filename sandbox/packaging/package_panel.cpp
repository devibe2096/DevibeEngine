#include "package_panel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <imgui.h>

#include "../editor.h"
#include "../os_open.h"
#include "devibe/core/image_io.h"
#include "devibe/packaging/installer.h"
#include "devibe/packaging/steam.h"
#include "devibe/version.h"

namespace devibe::app {

namespace {

namespace fs = std::filesystem;
using packaging::Issue;
using packaging::PackageSettings;
using packaging::Severity;
using packaging::StageState;

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

constexpr ImVec4 kAccent{0.95f, 0.65f, 0.20f, 1.0f};
constexpr ImVec4 kAccentHover{1.00f, 0.72f, 0.28f, 1.0f};
constexpr ImVec4 kOnAccent{0.10f, 0.08f, 0.05f, 1.0f};
constexpr ImVec4 kError{0.96f, 0.42f, 0.38f, 1.0f};
constexpr ImVec4 kWarning{0.96f, 0.78f, 0.34f, 1.0f};
constexpr ImVec4 kGood{0.46f, 0.82f, 0.52f, 1.0f};
constexpr float kLabelWidth = 168.0f;
constexpr float kSidebarWidth = 208.0f;

// Which settings page an issue belongs to (the mark in the list on the left).
int pageOfField(const std::string& f) {
  if (f == "windowWidth" || f == "windowHeight") return 1;
  if (f == "extraFiles" || f == "mainScene") return 2;
  if (f == "outputDir" || f == "makeZip") return 3;
  if (f.rfind("steam.", 0) == 0) return 4;
  return 0;
}

std::string joinLines(const std::vector<std::string>& v) {
  std::string out;
  for (const std::string& s : v) out += s + "\n";
  return out;
}

std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> out;
  std::string line;
  auto flush = [&] {
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) line.pop_back();
    std::size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
    if (start < line.size()) out.push_back(line.substr(start));
    line.clear();
  };
  for (char c : text) {
    if (c == '\n' || c == ';') flush();
    else line.push_back(c);
  }
  flush();
  return out;
}

// A text box on a std::string.
bool inputText(const char* id, std::string& value, const char* hint = nullptr, float width = -1.0f) {
  char buf[512];
  std::snprintf(buf, sizeof(buf), "%s", value.c_str());
  ImGui::SetNextItemWidth(width);
  const bool changed = hint ? ImGui::InputTextWithHint(id, hint, buf, sizeof(buf)) : ImGui::InputText(id, buf, sizeof(buf));
  if (changed) value = buf;
  return changed;
}

bool inputLines(const char* id, std::string& value, float height) {
  char buf[4096];
  std::snprintf(buf, sizeof(buf), "%s", value.c_str());
  const bool changed = ImGui::InputTextMultiline(id, buf, sizeof(buf), ImVec2{-1.0f, height});
  if (changed) value = buf;
  return changed;
}

// A turning arc: "still working".
void drawSpinner(ImDrawList* dl, ImVec2 center, float radius, float thickness, ImU32 color) {
  const float t = static_cast<float>(ImGui::GetTime());
  const float start = t * 5.5f;
  const float sweep = 1.4f + 2.4f * (0.5f + 0.5f * std::sin(t * 2.2f));
  dl->PathClear();
  dl->PathArcTo(center, radius, start, start + sweep, 28);
  dl->PathStroke(color, ImDrawFlags_None, thickness);
}

// The mark in front of a stage: waiting (ring), running (turning arc), done (dot), failed (dot), left out (short line).
void drawStageMark(StageState state, float size) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const ImVec2 c{p.x + size * 0.5f, p.y + size * 0.5f};
  const float r = size * 0.30f;
  const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  switch (state) {
    case StageState::Waiting: dl->AddCircle(c, r, dim, 20, 1.5f); break;
    case StageState::Running: drawSpinner(dl, c, r + 1.0f, 2.5f, ImGui::GetColorU32(kAccent)); break;
    case StageState::Done: dl->AddCircleFilled(c, r, ImGui::GetColorU32(kGood), 20); break;
    case StageState::Failed: dl->AddCircleFilled(c, r, ImGui::GetColorU32(kError), 20); break;
    case StageState::Skipped: dl->AddLine(ImVec2{c.x - r, c.y}, ImVec2{c.x + r, c.y}, dim, 1.5f); break;
  }
  ImGui::Dummy(ImVec2{size, size});
}

bool primaryButton(const char* label, ImVec2 size, bool enabled) {
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccent);
  ImGui::PushStyleColor(ImGuiCol_Text, kOnAccent);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleColor(4);
  ImGui::EndDisabled();
  return pressed;
}

void sectionTitle(const char* title, const char* description) {
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  if (description && *description) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", description);
    ImGui::PopTextWrapPos();
  }
  ImGui::Dummy(ImVec2{0, 6});
  ImGui::Separator();
  ImGui::Dummy(ImVec2{0, 8});
}

void subTitle(const char* title) {
  ImGui::Dummy(ImVec2{0, 10});
  ImGui::TextColored(kAccent, "%s", title);
  ImGui::Dummy(ImVec2{0, 2});
}

void helpText(const char* text) {
  if (!text || !*text) return;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextDisabled("%s", text);
  ImGui::PopTextWrapPos();
}

// A note in a box (what will happen, what the person has to do themselves).
void noteBox(const char* id, const std::string& text) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{14, 10});
  ImGui::BeginChild(id, ImVec2{-1, 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(text.c_str());
  ImGui::PopTextWrapPos();
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

}  // namespace

PackagePanel::PackagePanel(Editor& editor, render::Renderer& renderer) : editor_(editor), renderer_(renderer) {}
PackagePanel::~PackagePanel() = default;

void PackagePanel::load() {
  loaded_ = true;
  std::string error;
  if (!packaging::loadSettings(editor_.project(), settings_, &error)) {
    message_ = error;
    messageUntil_ = ImGui::GetTime() + 8.0;
  }
  saved_ = settings_;
  excludeText_ = joinLines(settings_.exclude);
  extraText_ = joinLines(settings_.extraFiles);
  refresh(true);
}

PackageSettings& PackagePanel::settings() {
  if (!loaded_) load();
  return settings_;
}

void PackagePanel::open(int page) {
  if (!loaded_) load();
  open_ = true;
  appearing_ = 2;
  if (page >= 0 && page <= 4) page_ = page;
}

bool PackagePanel::save(std::string* error) {
  if (!loaded_) load();
  std::string why;
  if (!packaging::saveSettings(editor_.project(), settings_, &why)) {
    if (error) *error = why;
    message_ = why;
    messageUntil_ = ImGui::GetTime() + 8.0;
    return false;
  }
  saved_ = settings_;
  message_ = std::string("保存しました（") + packaging::kSettingsFile + "）";
  messageUntil_ = ImGui::GetTime() + 4.0;
  return true;
}

// The checks read files (icon, scenes, sizes): done when something changed, and now and then.
void PackagePanel::refresh(bool force) {
  const double now = ImGui::GetTime();
  if (!force && settings_ == checked_ && now - lastRefresh_ < 2.0) return;
  lastRefresh_ = now;
  checked_ = settings_;
  issues_ = packaging::validate(editor_.project(), settings_);
  content_ = packaging::collectContent(editor_.project(), settings_);
  contentBytes_ = 0;
  for (const auto& c : content_) contentBytes_ += c.bytes;
  pngFiles_.clear();
  for (const project::Asset& a : project::listAssets(editor_.project())) {
    const std::string rel = packaging::pathToUtf8(a.relative);
    if (packaging::globMatch("*.png", rel)) pngFiles_.push_back(rel);
  }
}

std::vector<Issue> PackagePanel::issues() {
  if (!loaded_) load();
  refresh(true);
  return issues_;
}

packaging::PackageRequest PackagePanel::request() {
  if (!loaded_) load();
  packaging::PackageRequest r;
  r.project = editor_.project();
  r.settings = settings_;
  r.templateExe = currentExecutable();
  r.engineVersion = DEVIBE_VERSION;
  return r;
}

bool PackagePanel::startExport(std::string* error) {
  if (!loaded_) load();
  refresh(true);
  if (packaging::hasErrors(issues_)) {
    for (const Issue& i : issues_) {
      if (i.severity != Severity::Error) continue;
      if (error) *error = i.text;
      break;
    }
    return false;
  }
  if (!(settings_ == saved_)) save();  // what was exported is what is in the project
  if (!job_.start(request())) {
    if (error) *error = "もう書き出しています";
    return false;
  }
  showExport_ = true;
  showLog_ = false;
  return true;
}

int PackagePanel::pageIssues(int page, bool errors) const {
  int n = 0;
  for (const Issue& i : issues_)
    if (pageOfField(i.field) == page && (i.severity == Severity::Error) == errors) ++n;
  return n;
}

render::TextureHandle PackagePanel::iconTexture(const std::string& relative) {
  const auto found = iconTextures_.find(relative);
  if (found != iconTextures_.end()) return found->second;
  render::TextureHandle handle;
  int w = 0, h = 0;
  std::vector<std::uint8_t> rgba;
  const fs::path file = relative.empty() ? currentExecutable().parent_path() / "engine_icon.png" : editor_.project().path(relative);
  if (loadImage(packaging::pathToUtf8(file), w, h, rgba) && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
    // the picture as the exe gets it: square, 256
    int side = 0;
    const auto square = packaging::padToSquare(rgba, w, h, side);
    const auto shown = side == 256 ? square : packaging::resizeRgba(square, side, side, 256, 256);
    render::TextureDesc d;
    d.width = 256;
    d.height = 256;
    d.rgba = shown.data();
    d.pixelated = false;
    handle = renderer_.createTexture(d);
  }
  iconTextures_[relative] = handle;
  return handle;
}

// ---------------------------------------------------------------- rows

void PackagePanel::rowLabel(const char* label) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(kLabelWidth);
}

void PackagePanel::issueText(const char* field) {
  const Issue* issue = packaging::issueFor(issues_, field);
  if (!issue) return;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextColored(issue->severity == Severity::Error ? kError : kWarning, "%s", issue->text.c_str());
  ImGui::PopTextWrapPos();
}

bool PackagePanel::textRow(const char* label, const char* id, std::string& value, const char* field, const char* help,
                           const char* hint) {
  rowLabel(label);
  const Issue* issue = field ? packaging::issueFor(issues_, field) : nullptr;
  const bool bad = issue && issue->severity == Severity::Error;
  if (bad) ImGui::PushStyleColor(ImGuiCol_Border, kError);
  if (bad) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  const bool changed = inputText(id, value, hint);
  if (bad) ImGui::PopStyleVar();
  if (bad) ImGui::PopStyleColor();
  if (field) issueText(field);
  helpText(help);
  ImGui::Dummy(ImVec2{0, 4});
  return changed;
}

// ---------------------------------------------------------------- window

void PackagePanel::draw(bool ja) {
  if (!open_) return;
  if (!loaded_) load();
  const bool busy = job_.running();
  if (!busy) refresh(false);

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImVec2 want{std::min(1080.0f, vp->WorkSize.x - 40.0f), std::min(700.0f, vp->WorkSize.y - 40.0f)};
  ImGui::SetNextWindowSize(want, appearing_ ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(vp->GetWorkCenter(), appearing_ ? ImGuiCond_Always : ImGuiCond_FirstUseEver, ImVec2{0.5f, 0.5f});
  ImGui::SetNextWindowSizeConstraints(ImVec2{760, 480}, ImVec2{4096, 4096});
  if (appearing_) ImGui::SetNextWindowFocus();
  if (appearing_ > 0) --appearing_;

  ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
  bg.w = 1.0f;
  ImGui::PushStyleColor(ImGuiCol_WindowBg, bg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0, 0});
  bool keepOpen = true;
  const bool visible = ImGui::Begin(T(ja, "パッケージ化###package", "Package###package"), busy ? nullptr : &keepOpen,
                                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar();
  if (visible) {
    if (showExport_) drawExport(ja);
    else drawSettings(ja);
  }
  ImGui::End();
  ImGui::PopStyleColor();
  if (!keepOpen && !busy) open_ = false;
}

void PackagePanel::drawSettings(bool ja) {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float footer = ImGui::GetFrameHeight() + 26.0f;
  const ImVec2 avail = ImGui::GetContentRegionAvail();

  drawSidebar(ja, kSidebarWidth);
  ImGui::SameLine(0.0f, 0.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{26, 20});
  ImGui::BeginChild("##page", ImVec2{avail.x - kSidebarWidth, avail.y - footer}, ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{style.ItemSpacing.x, 6.0f});
  switch (page_) {
    case 0: drawPageApp(ja); break;
    case 1: drawPageWindow(ja); break;
    case 2: drawPageFiles(ja); break;
    case 3: drawPageDownload(ja); break;
    default: drawPageSteam(ja); break;
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleVar();

  drawFooter(ja);
}

void PackagePanel::drawSidebar(bool ja, float width) {
  const float footer = ImGui::GetFrameHeight() + 26.0f;
  ImVec4 side = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
  side.w = 0.55f;
  ImGui::PushStyleColor(ImGuiCol_ChildBg, side);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0, 14});
  ImGui::BeginChild("##sidebar", ImVec2{width, ImGui::GetContentRegionAvail().y - footer}, ImGuiChildFlags_AlwaysUseWindowPadding);

  struct Item {
    const char* ja;
    const char* en;
    const char* group;  // a small heading above the item (nullptr: none)
  };
  const Item items[] = {
      {"アプリ", "App", "ゲームの設定"},
      {"ウィンドウ", "Window", nullptr},
      {"同梱するファイル", "Files", nullptr},
      {"ダウンロード販売", "Download shops", "配布先"},
      {"Steam", "Steam", nullptr},
  };
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float rowHeight = ImGui::GetFrameHeight() + 8.0f;
  for (int i = 0; i < 5; ++i) {
    if (items[i].group) {
      ImGui::Dummy(ImVec2{0, i == 0 ? 0.0f : 10.0f});
      ImGui::SetCursorPosX(18.0f);
      ImGui::TextDisabled("%s", ja ? items[i].group : (i == 0 ? "Game" : "Targets"));
      ImGui::Dummy(ImVec2{0, 2});
    }
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(i);
    const bool selected = page_ == i;
    if (ImGui::Selectable("##item", selected, ImGuiSelectableFlags_None, ImVec2{width, rowHeight})) page_ = i;
    ImGui::PopID();
    if (selected) dl->AddRectFilled(p, ImVec2{p.x + 4.0f, p.y + rowHeight}, ImGui::GetColorU32(kAccent));
    const float textY = p.y + (rowHeight - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2{p.x + 22.0f, textY}, ImGui::GetColorU32(selected ? ImGuiCol_Text : ImGuiCol_Text), ja ? items[i].ja : items[i].en);
    // a dot when this page has something to fix (red) or to look at (yellow); a small label for targets that are on
    const int errors = pageIssues(i, true), warnings = pageIssues(i, false);
    const bool on = (i == 3 && (settings_.makeZip || settings_.makeInstaller)) || (i == 4 && settings_.steam.enabled);
    if (errors || warnings) {
      dl->AddCircleFilled(ImVec2{p.x + width - 22.0f, p.y + rowHeight * 0.5f}, 4.5f, ImGui::GetColorU32(errors ? kError : kWarning), 16);
    } else if (i >= 3) {
      const char* label = on ? T(ja, "作る", "on") : T(ja, "なし", "off");
      const ImVec2 size = ImGui::CalcTextSize(label);
      dl->AddText(ImVec2{p.x + width - 18.0f - size.x, textY}, ImGui::GetColorU32(on ? kGood : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)), label);
    }
  }

  // what one press of the button makes
  ImGui::Dummy(ImVec2{0, 16});
  ImGui::SetCursorPosX(18.0f);
  ImGui::TextDisabled("%s", T(ja, "書き出されるもの", "This export makes"));
  ImGui::Dummy(ImVec2{0, 2});
  auto line = [&](const char* text, bool on) {
    ImGui::SetCursorPosX(22.0f);
    if (on) ImGui::TextUnformatted(text);
    else ImGui::TextDisabled("%s", text);
  };
  line(T(ja, "配布用フォルダー", "Game folder"), true);
  line("zip", settings_.makeZip);
  line(T(ja, "インストーラー", "Installer"), settings_.makeInstaller);
  line(T(ja, "Steam 用フォルダー", "Steam folder"), settings_.steam.enabled);
  ImGui::Dummy(ImVec2{0, 8});
  ImGui::SetCursorPosX(22.0f);
  ImGui::TextDisabled("%s", T(ja, "データ", "Data"));
  ImGui::SetCursorPosX(22.0f);
  ImGui::Text("%zu %s / %s", content_.size(), T(ja, "ファイル", "files"), packaging::formatBytes(contentBytes_).c_str());

  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void PackagePanel::drawPageApp(bool ja) {
  sectionTitle(T(ja, "アプリ", "App"),
               T(ja, "できあがったゲームの名前や見た目です。exe のプロパティ、タイトルバー、インストーラー、Steam のビルド名に使われます。",
                 "Name and look of the finished game: exe properties, title bar, installer."));
  textRow(T(ja, "アプリ名", "Name"), "##name", settings_.appName, "appName",
          T(ja, "タイトルバーとストアに出る名前。日本語でかまいません。", "Shown in the title bar."));

  rowLabel(T(ja, "実行ファイル名", "Executable"));
  {
    const Issue* issue = packaging::issueFor(issues_, "exeName");
    const bool bad = issue && issue->severity == Severity::Error;
    if (bad) ImGui::PushStyleColor(ImGuiCol_Border, kError);
    if (bad) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    inputText("##exe", settings_.exeName, "MyGame", ImGui::GetContentRegionAvail().x - 48.0f);
    if (bad) ImGui::PopStyleVar();
    if (bad) ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::TextDisabled(".exe");
  }
  issueText("exeName");
  helpText(T(ja, "フォルダー名・zip の名前にも使います。半角の英数字がおすすめです。", "Also the folder and zip name. Plain letters are safest."));
  ImGui::Dummy(ImVec2{0, 4});

  textRow(T(ja, "バージョン", "Version"), "##version", settings_.version, "version",
          T(ja, "1.0.0 の形。直すたびに上げると、どの版の報告かが分かります。", "Like 1.0.0."), "1.0.0");
  textRow(T(ja, "作者・サークル名", "Author / company"), "##company", settings_.company, "company", nullptr);
  textRow(T(ja, "著作権表示", "Copyright"), "##copyright", settings_.copyright, nullptr,
          T(ja, "例: (C) 2026 サークル名", "e.g. (C) 2026 Name"), "(C) 2026 ...");
  textRow(T(ja, "説明（1 行）", "Description"), "##description", settings_.description, nullptr,
          T(ja, "exe のプロパティと、タスクマネージャーの表示名になります。空ならアプリ名。", "Shown in the exe properties. Empty: the name."));

  subTitle(T(ja, "アイコン", "Icon"));
  rowLabel(T(ja, "画像（PNG）", "Picture (PNG)"));
  {
    const std::string preview = settings_.icon.empty() ? std::string(T(ja, "（なし：Devibe Engine のアイコン）", "(none: the engine's icon)")) : settings_.icon;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##icon", preview.c_str())) {
      if (ImGui::Selectable(T(ja, "（なし：Devibe Engine のアイコン）", "(none: the engine's icon)"), settings_.icon.empty())) settings_.icon.clear();
      for (const std::string& f : pngFiles_)
        if (ImGui::Selectable(f.c_str(), settings_.icon == f)) settings_.icon = f;
      if (pngFiles_.empty()) ImGui::TextDisabled("%s", T(ja, "プロジェクトに PNG がありません（images フォルダーに置いてください）", "No PNG in the project (put one in images/)"));
      ImGui::EndCombo();
    }
  }
  issueText("icon");
  helpText(T(ja, "256×256 以上の正方形の PNG。プロジェクトの images フォルダーに置くと、ここで選べます。",
             "A square PNG, 256x256 or larger, from the project's images folder."));
  ImGui::Dummy(ImVec2{0, 6});
  // how it will look: large, and at the small sizes Explorer and the task bar use
  if (const render::TextureHandle tex = iconTexture(settings_.icon); tex.valid()) {
    const ImTextureRef ref(static_cast<ImTextureID>(renderer_.uiTextureId(tex)));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float x = start.x;
    const float baseline = start.y + 96.0f;
    for (float size : {96.0f, 48.0f, 32.0f, 16.0f}) {
      dl->AddImage(ref, ImVec2{x, baseline - size}, ImVec2{x + size, baseline});
      char text[16];
      std::snprintf(text, sizeof(text), "%.0f", size);
      dl->AddText(ImVec2{x, baseline + 4.0f}, ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
      x += size + 22.0f;
    }
    ImGui::Dummy(ImVec2{x - start.x, 96.0f + ImGui::GetFontSize() + 8.0f});
  }
}

void PackagePanel::drawPageWindow(bool ja) {
  sectionTitle(T(ja, "ウィンドウ", "Window"), T(ja, "ゲームを起動したときの画面です。遊ぶ人は F11 か Alt+Enter で全画面を切り替えられます。",
                                               "How the game opens. Players can switch full screen with F11 or Alt+Enter."));
  rowLabel(T(ja, "大きさ", "Size"));
  {
    const float w = 110.0f;
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("##w", &settings_.windowWidth, 0, 0);
    ImGui::SameLine(0.0f, 8.0f);
    ImGui::TextDisabled("×");
    ImGui::SameLine(0.0f, 8.0f);
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("##h", &settings_.windowHeight, 0, 0);
    ImGui::SameLine(0.0f, 16.0f);
    struct Preset {
      int w, h;
    };
    for (const Preset& p : {Preset{1280, 720}, Preset{1920, 1080}, Preset{960, 540}}) {
      char text[32];
      std::snprintf(text, sizeof(text), "%d×%d", p.w, p.h);
      const bool active = settings_.windowWidth == p.w && settings_.windowHeight == p.h;
      if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      if (ImGui::Button(text)) settings_.windowWidth = p.w, settings_.windowHeight = p.h;
      if (active) ImGui::PopStyleColor();
      ImGui::SameLine(0.0f, 6.0f);
    }
    ImGui::NewLine();
  }
  issueText("windowWidth");
  issueText("windowHeight");
  helpText(T(ja, "全画面で始めるときも、ウィンドウに戻したときの大きさとして使います。", "Also the size when leaving full screen."));
  ImGui::Dummy(ImVec2{0, 8});

  auto check = [&](const char* label, const char* id, bool& value, const char* help) {
    rowLabel(label);
    ImGui::Checkbox(id, &value);
    helpText(help);
    ImGui::Dummy(ImVec2{0, 4});
  };
  check(T(ja, "全画面で始める", "Start full screen"), "##fullscreen", settings_.fullscreen,
        T(ja, "画面いっぱい（枠なし）で始めます。", "Borderless, the whole screen."));
  check(T(ja, "大きさを変えられる", "Resizable"), "##resizable", settings_.resizable,
        T(ja, "ウィンドウの端をつかんで大きさを変えられます。", "The edges can be dragged."));
  check(T(ja, "垂直同期", "VSync"), "##vsync", settings_.vsync,
        T(ja, "画面の更新に合わせて描きます。絵のちらつき（ティアリング）が出ず、PC も熱くなりにくくなります。", "Draw in step with the screen."));

  // the shape of the window, to scale
  subTitle(T(ja, "形の目安", "Shape"));
  if (settings_.windowWidth > 0 && settings_.windowHeight > 0) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float screenW = 300.0f, screenH = 300.0f * 9.0f / 16.0f;  // a 1920x1080 screen
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRect(p, ImVec2{p.x + screenW, p.y + screenH}, ImGui::GetColorU32(ImGuiCol_TextDisabled), 4.0f);
    const float w = std::min(1.0f, static_cast<float>(settings_.windowWidth) / 1920.0f) * screenW;
    const float h = std::min(1.0f, static_cast<float>(settings_.windowHeight) / 1080.0f) * screenH;
    const ImVec2 a{p.x + (screenW - w) * 0.5f, p.y + (screenH - h) * 0.5f};
    ImVec4 fill = kAccent;
    fill.w = settings_.fullscreen ? 0.10f : 0.28f;
    dl->AddRectFilled(a, ImVec2{a.x + w, a.y + h}, ImGui::GetColorU32(fill), 3.0f);
    dl->AddRect(a, ImVec2{a.x + w, a.y + h}, ImGui::GetColorU32(kAccent), 3.0f, 0, 1.5f);
    if (settings_.fullscreen) {
      ImVec4 full = kAccent;
      full.w = 0.22f;
      dl->AddRectFilled(p, ImVec2{p.x + screenW, p.y + screenH}, ImGui::GetColorU32(full), 4.0f);
    }
    ImGui::Dummy(ImVec2{screenW, screenH + 4.0f});
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
    ImGui::TextDisabled("%s", T(ja, "外枠は 1920×1080 の画面", "The outline is a 1920x1080 screen"));
  }
}

void PackagePanel::drawPageFiles(bool ja) {
  sectionTitle(T(ja, "同梱するファイル", "Files"),
               T(ja, "プロジェクトのうち、遊ぶのに要るファイルだけを入れます。エディター用のデータ・書き出し先・制作用のファイルは入りません。",
                 "Only what the game needs to run goes in."));
  issueText("mainScene");

  ImGui::Text("%s  %zu %s / %s", T(ja, "入るファイル", "Included"), content_.size(), T(ja, "個", "files"),
              packaging::formatBytes(contentBytes_).c_str());
  const float listHeight = std::max(120.0f, ImGui::GetContentRegionAvail().y - 300.0f);
  if (ImGui::BeginTable("##files", 2, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchProp,
                        ImVec2{-1, listHeight})) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(T(ja, "ファイル", "File"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(T(ja, "大きさ", "Size"), ImGuiTableColumnFlags_WidthFixed, 96.0f);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(content_.size()));
    while (clipper.Step()) {
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
        const auto& c = content_[static_cast<std::size_t>(i)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(c.relative.c_str());
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", packaging::formatBytes(c.bytes).c_str());
      }
    }
    ImGui::EndTable();
  }

  subTitle(T(ja, "入れないファイル", "Left out"));
  rowLabel(T(ja, "名前のパターン", "Patterns"));
  if (inputLines("##exclude", excludeText_, 84.0f)) settings_.exclude = splitLines(excludeText_);
  helpText(T(ja, "1 行に 1 つ。* は何文字でも、? は 1 文字（例: *.psd）。", "One per line. * = any characters, ? = one (e.g. *.psd)."));
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
  if (ImGui::SmallButton(T(ja, "はじめのパターンに戻す", "Back to the defaults"))) {
    settings_.exclude = packaging::defaultExcludes();
    excludeText_ = joinLines(settings_.exclude);
  }

  subTitle(T(ja, "いっしょに配る文書", "Documents"));
  rowLabel("README.txt");
  ImGui::Checkbox(T(ja, "自動で付ける（遊び方・動作環境・困ったとき）", "Write one (how to start, requirements)"), &settings_.readme);
  ImGui::Dummy(ImVec2{0, 4});
  rowLabel(T(ja, "追加のファイル", "Extra files"));
  if (inputLines("##extra", extraText_, 58.0f)) settings_.extraFiles = splitLines(extraText_);
  issueText("extraFiles");
  helpText(T(ja, "説明書など、exe の隣に置くファイル。プロジェクトから見た場所を 1 行に 1 つ（例: docs/manual.pdf）。",
             "Files put next to the exe, one project path per line (e.g. docs/manual.pdf)."));
}

void PackagePanel::drawPageDownload(bool ja) {
  sectionTitle(T(ja, "ダウンロード販売", "Download shops"),
               T(ja, "ダウンロード販売サイトや自分のサイトで配るためのファイルです。", "Files for download shops or your own site."));
  const std::string base = packaging::downloadBaseName(settings_);
  textRow(T(ja, "書き出し先", "Output folder"), "##out", settings_.outputDir, "outputDir",
          T(ja, "プロジェクトの中のフォルダー名か、フルパス。この下にバージョンごとのフォルダーができます。",
            "A folder in the project, or a full path. One folder per version is made inside."));
  {
    const fs::path root = packaging::outputRoot(editor_.project(), settings_);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
    ImGui::TextDisabled("%s", packaging::pathToUtf8(root).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton(T(ja, "開く", "Open"))) {
      std::error_code ec;
      if (fs::exists(root, ec)) openWithSystem(root);
      else if (fs::exists(root.parent_path(), ec)) openWithSystem(root.parent_path());
    }
  }

  subTitle("zip");
  rowLabel(T(ja, "zip を作る", "Make a zip"));
  ImGui::Checkbox("##zip", &settings_.makeZip);
  issueText("makeZip");
  helpText((std::string("download/") + base + ".zip").c_str());
  helpText(T(ja, "展開すると、ゲームのフォルダーが 1 つ出てきます。日本語のファイル名も文字化けしません。",
             "Unpacks to one game folder. Japanese file names are kept."));

  subTitle(T(ja, "インストーラー", "Installer"));
  rowLabel(T(ja, "Setup.exe を作る", "Make Setup.exe"));
  ImGui::Checkbox("##installer", &settings_.makeInstaller);
  helpText((std::string("download/") + base + "-setup.exe").c_str());
  helpText(T(ja, "管理者の許可なしで入り、スタートメニューへの登録と、Windows の設定からのアンインストールに対応します。",
             "Installs without administrator rights, adds a Start menu entry and an uninstaller."));
  {
    std::error_code ec;
    if (settings_.makeInstaller && !fs::exists(currentExecutable().parent_path() / packaging::kSetupStubName, ec)) {
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kLabelWidth);
      ImGui::TextColored(kError, "%s", T(ja, "インストーラーの土台がありません。エンジンをビルドし直してください。", "The installer stub is missing: rebuild the engine."));
    }
  }

  subTitle(T(ja, "確かめ", "Checks"));
  rowLabel(T(ja, "起動テスト", "Start test"));
  ImGui::Checkbox(T(ja, "書き出したゲームを、ウィンドウを出さずに一度起動する", "Start the finished game once, without a window"), &settings_.smokeTest);
  helpText(T(ja, "起動して絵が描けるところまで確かめます。足りない DLL の検査は、いつも行います。",
             "Checks that it starts and draws. Missing DLLs are always checked."));

  ImGui::Dummy(ImVec2{0, 12});
  noteBox("##note_dl", T(ja,
                         "ストアへのアップロード・登録・規約への同意は、この画面では行いません。できた zip や Setup.exe を、"
                         "各サイトの案内（ファイル名・容量・同梱物の決まり）に合わせて自分でアップロードしてください。\n"
                         "署名のない exe は、はじめての起動で Windows の確認が出ます（README.txt に進め方を書いてあります）。",
                         "Nothing is uploaded from here: upload the zip or Setup.exe yourself."));
}

void PackagePanel::drawPageSteam(bool ja) {
  sectionTitle("Steam", T(ja, "SteamPipe（steamcmd）でアップロードするためのフォルダーと設定ファイルを作ります。アップロードそのものは行いません。",
                          "Makes the folder and scripts SteamPipe (steamcmd) reads. Nothing is uploaded."));
  rowLabel(T(ja, "Steam 用に書き出す", "Export for Steam"));
  ImGui::Checkbox("##steam", &settings_.steam.enabled);
  ImGui::Dummy(ImVec2{0, 6});

  ImGui::BeginDisabled(!settings_.steam.enabled);
  textRow("App ID", "##appid", settings_.steam.appId, settings_.steam.enabled ? "steam.appId" : nullptr,
          T(ja, "Steamworks のアプリ管理ページに出ている数字。", "The number on the app's Steamworks page."), "480");
  rowLabel("Depot ID");
  {
    const Issue* issue = settings_.steam.enabled ? packaging::issueFor(issues_, "steam.depotId") : nullptr;
    const bool bad = issue != nullptr;
    if (bad) ImGui::PushStyleColor(ImGuiCol_Border, kError);
    if (bad) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    inputText("##depot", settings_.steam.depotId, "481", ImGui::GetContentRegionAvail().x - 150.0f);
    if (bad) ImGui::PopStyleVar();
    if (bad) ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 8.0f);
    const bool numeric = !settings_.steam.appId.empty() && settings_.steam.appId.size() < 10 &&
                         std::all_of(settings_.steam.appId.begin(), settings_.steam.appId.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    ImGui::BeginDisabled(!numeric);
    if (ImGui::Button(T(ja, "App ID + 1 にする", "App ID + 1"), ImVec2{142.0f, 0})) settings_.steam.depotId = std::to_string(std::stoll(settings_.steam.appId) + 1);
    ImGui::EndDisabled();
  }
  if (settings_.steam.enabled) issueText("steam.depotId");
  helpText(T(ja, "ゲームのファイルを入れる箱の番号。はじめの 1 つは、ふつう App ID + 1 です。", "The depot the files go into, usually App ID + 1."));
  ImGui::Dummy(ImVec2{0, 4});
  textRow(T(ja, "公開するブランチ", "Branch to set live"), "##branch", settings_.steam.branch, settings_.steam.enabled ? "steam.branch" : nullptr,
          T(ja, "空のまま：アップロードだけして、公開は Steamworks のサイトで行う（おすすめ）。beta などを書くと、アップロード後にそのブランチへ自動で出ます。",
            "Empty: upload only, set it live on the Steamworks site (recommended)."),
          T(ja, "（空：サイトで手動）", "(empty: by hand)"));
  textRow(T(ja, "ビルドの説明", "Build description"), "##desc", settings_.steam.description, nullptr,
          T(ja, "Steamworks のビルド一覧に出るメモ。空なら実行ファイル名とバージョン。半角の英数字が無難です。",
            "A note in the build list. Empty: exe name and version. Plain letters are safest."),
          (settings_.exeName + " " + settings_.version).c_str());
  ImGui::EndDisabled();

  subTitle(T(ja, "書き出されるフォルダー", "What is written"));
  const std::string app = settings_.steam.appId.empty() ? "<App ID>" : settings_.steam.appId;
  const std::string depot = settings_.steam.depotId.empty() ? "<Depot ID>" : settings_.steam.depotId;
  const std::string tree = "steam/\n"
                           "  content/                      " + std::string(T(ja, "ゲーム本体（このままプレイヤーの PC に入る）", "the game")) + "\n"
                           "  scripts/app_build_" + app + ".vdf\n"
                           "  scripts/app_build_" + app + "_preview.vdf   " + T(ja, "検査だけ（アップロードしない）", "check only") + "\n"
                           "  scripts/depot_build_" + depot + ".vdf\n"
                           "  output/                       " + T(ja, "steamcmd の記録", "steamcmd logs") + "\n"
                           "  check_steam.bat / upload_steam.bat / README_Steam.txt";
  noteBox("##tree", tree);
  ImGui::Dummy(ImVec2{0, 8});
  noteBox("##note_steam", T(ja,
                            "Steamworks への登録・規約への同意・アップロード・公開は、あなたが自分のアカウントで行います。"
                            "手順は、書き出されるフォルダーの README_Steam.txt にまとめてあります。\n"
                            "このビルドには Steamworks SDK は入っていません（実績・クラウドセーブは使えません。Steam から起動して遊ぶことはできます）。",
                            "Registration, agreements, the upload and publishing are yours to do. Steps are in README_Steam.txt."));
}

void PackagePanel::drawFooter(bool ja) {
  const ImGuiStyle& style = ImGui::GetStyle();
  ImGui::Separator();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{18, 12});
  ImGui::BeginChild("##footer", ImVec2{-1, -1}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

  int errors = 0, warnings = 0;
  const Issue* first = nullptr;
  for (const Issue& i : issues_) {
    if (i.severity == Severity::Error) {
      ++errors;
      if (!first) first = &i;
    } else {
      ++warnings;
    }
  }
  ImGui::AlignTextToFramePadding();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const ImVec4 mark = errors ? kError : warnings ? kWarning : kGood;
  dl->AddCircleFilled(ImVec2{p.x + 6.0f, p.y + ImGui::GetFrameHeight() * 0.5f}, 5.0f, ImGui::GetColorU32(mark), 16);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 20.0f);
  const bool hasMessage = !message_.empty() && ImGui::GetTime() < messageUntil_;
  if (hasMessage) {
    ImGui::TextUnformatted(message_.c_str());
  } else if (errors) {
    ImGui::TextColored(kError, "%s %d %s  %s", T(ja, "直すところ", "To fix:"), errors, T(ja, "件", ""), first ? first->text.c_str() : "");
  } else if (warnings) {
    ImGui::Text("%s  %s %d %s", T(ja, "書き出せます", "Ready"), T(ja, "注意", "notes:"), warnings, T(ja, "件", ""));
    if (ImGui::IsItemHovered()) {
      ImGui::BeginTooltip();
      for (const Issue& i : issues_) ImGui::BulletText("%s", i.text.c_str());
      ImGui::EndTooltip();
    }
  } else {
    ImGui::TextUnformatted(T(ja, "書き出せます", "Ready"));
  }

  const bool dirty = !(settings_ == saved_);
  const float exportWidth = 168.0f, saveWidth = 120.0f;
  ImGui::SameLine(ImGui::GetWindowWidth() - exportWidth - saveWidth - style.ItemSpacing.x - 18.0f);
  ImGui::BeginDisabled(!dirty);
  if (ImGui::Button(T(ja, "設定を保存", "Save"), ImVec2{saveWidth, 0})) save();
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (primaryButton(T(ja, "書き出す", "Export"), ImVec2{exportWidth, 0}, errors == 0)) {
    std::string error;
    if (!startExport(&error)) {
      message_ = error;
      messageUntil_ = ImGui::GetTime() + 8.0;
    }
  }
  if (errors && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && first) ImGui::SetTooltip("%s", first->text.c_str());
  ImGui::EndChild();
  ImGui::PopStyleVar();
}

// ---------------------------------------------------------------- the export

void PackagePanel::drawExport(bool ja) {
  const packaging::Progress p = job_.progress();
  const ImGuiStyle& style = ImGui::GetStyle();
  const float footer = ImGui::GetFrameHeight() + 26.0f;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{30, 22});
  ImGui::BeginChild("##export", ImVec2{-1, ImGui::GetContentRegionAvail().y - footer}, ImGuiChildFlags_AlwaysUseWindowPadding);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // ---- the headline: what is happening, the turning mark, the time so far ----
  const float bigFont = style.FontSizeBase * 1.45f;
  {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    float textX = 0.0f;
    if (p.running) {
      drawSpinner(dl, ImVec2{at.x + 14.0f, at.y + bigFont * 0.60f}, 11.0f, 3.0f, ImGui::GetColorU32(kAccent));
      textX = 40.0f;
    } else {
      dl->AddCircleFilled(ImVec2{at.x + 12.0f, at.y + bigFont * 0.60f}, 9.0f, ImGui::GetColorU32(p.ok ? kGood : kError), 24);
      textX = 34.0f;
    }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + textX);
    ImGui::PushFont(nullptr, bigFont);
    const char* title = p.running ? T(ja, "書き出しています", "Exporting")
                                  : p.ok ? T(ja, "書き出しが終わりました", "Export finished")
                                         : p.cancelled ? T(ja, "中止しました", "Cancelled") : T(ja, "書き出せませんでした", "Export failed");
    ImGui::TextUnformatted(title);
    const std::string time = packaging::formatElapsed(p.seconds);
    const float timeWidth = ImGui::CalcTextSize(time.c_str()).x;
    ImGui::SameLine(ImGui::GetWindowWidth() - timeWidth - 30.0f);
    ImGui::TextUnformatted(time.c_str());
    ImGui::PopFont();
    const char* caption = p.running ? T(ja, "経過時間", "elapsed") : T(ja, "かかった時間", "total time");
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::CalcTextSize(caption).x - 30.0f);
    ImGui::TextDisabled("%s", caption);
  }

  // ---- how far: finished stages out of the ones that run ----
  int total = 0, done = 0;
  for (const auto& st : p.stages) {
    if (st.state == StageState::Skipped) continue;
    ++total;
    if (st.state == StageState::Done) ++done;
  }
  float fraction = total ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;
  if (p.running && p.fraction >= 0.0f && total) fraction += p.fraction / static_cast<float>(total);
  {
    char overlay[64];
    std::snprintf(overlay, sizeof(overlay), "%d / %d %s", done, total, T(ja, "段階", "stages"));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, p.finished && !p.ok ? kError : kAccent);
    ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f), ImVec2{-1, 8.0f}, "");
    ImGui::PopStyleColor();
    ImGui::TextDisabled("%s", overlay);
    if (p.running && !p.item.empty()) {
      ImGui::SameLine(0.0f, 16.0f);
      ImGui::TextDisabled("%s", p.item.c_str());
    }
  }
  ImGui::Dummy(ImVec2{0, 8});

  // ---- the stages ----
  const float markSize = ImGui::GetFrameHeight();
  if (ImGui::BeginTable("##stages", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
    ImGui::TableSetupColumn("##mark", ImGuiTableColumnFlags_WidthFixed, markSize + 6.0f);
    ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##time", ImGuiTableColumnFlags_WidthFixed, 124.0f);
    for (const auto& st : p.stages) {
      ImGui::TableNextRow(ImGuiTableRowFlags_None, markSize + 6.0f);
      ImGui::TableNextColumn();
      drawStageMark(st.state, markSize);
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      const bool dim = st.state == StageState::Waiting || st.state == StageState::Skipped;
      if (dim) ImGui::TextDisabled("%s", st.label.c_str());
      else ImGui::TextUnformatted(st.label.c_str());
      if (!st.note.empty()) {
        ImGui::SameLine(0.0f, 14.0f);
        if (st.state == StageState::Failed) {
          ImGui::PushTextWrapPos(0.0f);
          ImGui::TextColored(kError, "%s", st.note.c_str());
          ImGui::PopTextWrapPos();
        } else {
          ImGui::TextDisabled("%s", st.note.c_str());
        }
      }
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      switch (st.state) {
        case StageState::Waiting: ImGui::TextDisabled("%s", T(ja, "待ち", "waiting")); break;
        case StageState::Running: ImGui::TextColored(kAccent, "%s  %s", T(ja, "実行中", "running"), packaging::formatStageTime(st.seconds).c_str()); break;
        case StageState::Done: ImGui::Text("%s  %s", T(ja, "済み", "done"), packaging::formatStageTime(st.seconds).c_str()); break;
        case StageState::Failed: ImGui::TextColored(kError, "%s", p.cancelled ? T(ja, "中止", "cancelled") : T(ja, "失敗", "failed")); break;
        case StageState::Skipped: ImGui::TextDisabled("%s", T(ja, "なし", "off")); break;
      }
    }
    ImGui::EndTable();
  }

  // ---- what came out ----
  if (p.finished && !p.outputs.empty()) {
    subTitle(T(ja, "できたもの", "Made"));
    if (ImGui::BeginTable("##outputs", 3, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("##what", ImGuiTableColumnFlags_WidthFixed, 230.0f);
      ImGui::TableSetupColumn("##where", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("##open", ImGuiTableColumnFlags_WidthFixed, 150.0f);
      int id = 0;
      for (const auto& o : p.outputs) {
        ImGui::PushID(id++);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(o.label.c_str());
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s   %s", packaging::pathToUtf8(o.path.lexically_relative(p.outputRoot)).c_str(), packaging::formatBytes(o.bytes).c_str());
        ImGui::TableNextColumn();
        std::error_code ec;
        const bool isDir = fs::is_directory(o.path, ec);
        if (ImGui::Button(isDir ? T(ja, "フォルダーを開く", "Open folder") : T(ja, "場所を開く", "Show in folder"), ImVec2{-1, 0}))
          openWithSystem(isDir ? o.path : o.path.parent_path());
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
  }
  if (p.finished && !p.warnings.empty()) {
    subTitle(T(ja, "注意", "Notes"));
    ImGui::PushTextWrapPos(0.0f);
    for (const std::string& w : p.warnings) {
      ImGui::Bullet();
      ImGui::TextColored(kWarning, "%s", w.c_str());
    }
    ImGui::PopTextWrapPos();
  }
  if (p.finished && !p.ok && !p.cancelled) {
    ImGui::Dummy(ImVec2{0, 6});
    noteBox("##failed", T(ja, "止まった段階より前にできたファイルは、書き出し先に残っています。原因を直して、もう一度書き出してください。",
                          "Files made before the failing stage are still in the output folder. Fix the cause and export again."));
  }

  // ---- the record ----
  ImGui::Dummy(ImVec2{0, 8});
  if (ImGui::SmallButton(showLog_ ? T(ja, "記録を隠す", "Hide the log") : T(ja, "記録を見る", "Show the log"))) showLog_ = !showLog_;
  if (showLog_) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::BeginChild("##log", ImVec2{-1, 170.0f}, ImGuiChildFlags_Borders);
    for (const std::string& l : p.log) ImGui::TextUnformatted(l.c_str());
    if (p.running) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::PopStyleColor();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();

  // ---- buttons ----
  ImGui::Separator();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{18, 12});
  ImGui::BeginChild("##exportFooter", ImVec2{-1, -1}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
  ImGui::AlignTextToFramePadding();
  if (p.running) ImGui::TextDisabled("%s", T(ja, "書き出しのあいだも、エディターはそのまま使えます。", "The editor stays usable while exporting."));
  else ImGui::TextDisabled("%s", packaging::pathToUtf8(p.outputRoot).c_str());
  const float w = 150.0f;
  if (p.running) {
    ImGui::SameLine(ImGui::GetWindowWidth() - w - 18.0f);
    if (ImGui::Button(T(ja, "中止", "Cancel"), ImVec2{w, 0})) job_.cancel();
  } else {
    ImGui::SameLine(ImGui::GetWindowWidth() - w * 3 - style.ItemSpacing.x * 2 - 18.0f);
    std::error_code ec;
    ImGui::BeginDisabled(!fs::exists(p.outputRoot / "build_report.txt", ec));
    if (ImGui::Button(T(ja, "結果のメモを開く", "Open the report"), ImVec2{w, 0})) openWithSystem(p.outputRoot / "build_report.txt");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!fs::exists(p.outputRoot, ec));
    if (ImGui::Button(T(ja, "書き出し先を開く", "Open the output"), ImVec2{w, 0})) openWithSystem(p.outputRoot);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (primaryButton(T(ja, "設定に戻る", "Back to settings"), ImVec2{w, 0}, true)) showExport_ = false;
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
}

}  // namespace devibe::app
