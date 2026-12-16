// The frame around the editor's panels, laid out like Unreal Engine 5's level editor:
//
//   menu bar        File / Edit / Window / Tools / Help
//   main toolbar    save, mode (select / place), "+ add", play, settings
//   view toolbar    inside the view: projection, what to show, handles (Q W E R), snapping, 2D / 3D
//   status bar      content drawer, console, a command line, messages, saved or not, FPS
//   place panel     everything that can be put into the scene, by category ("Place Actors")
//
// The panels themselves are in editor.cpp, scene_dock.cpp, inspector.cpp ... Colors come from
// devibe/ui/theme.h. No icons are used: words and color only.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

#include <imgui.h>
#include <imgui_internal.h>  // BeginViewportSideBar

#include "devibe/nodes/transform.h"
#include "devibe/platform/window.h"
#include "devibe/project/project.h"
#include "devibe/render/renderer.h"
#include "devibe/ui/theme.h"
#include "devibe/version.h"
#include "editor.h"
#include "modules.h"
#include "os_open.h"

namespace devibe::app {

namespace {

namespace fs = std::filesystem;
using scene::PrefabKind;

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}

// ---- what can be placed: prefab kinds (clicked into the view) and node classes (added as a child)

enum Category : int { kAll, kBasic, kShapes, kLights, kEffects, kCollision, kCinema, k2D, kUi, kMotion, kCategoryCount };

struct CategoryInfo {
  const char* ja;
  const char* en;
};
constexpr CategoryInfo kCategories[kCategoryCount] = {
    {"すべて", "All"},     {"基本", "Basic"},       {"形", "Shapes"},     {"ライト", "Lights"}, {"エフェクト", "Effects"},
    {"コリジョン", "Collision"}, {"シネマ", "Cinematics"}, {"2D", "2D"}, {"UI", "UI"},         {"音・動き", "Sound & motion"},
};

struct PlaceEntry {
  int category = kBasic;
  std::string labelJa, labelEn, hint;
  ImVec4 color{1, 1, 1, 1};
  bool isKind = false;
  PrefabKind kind = PrefabKind::Cube;
  std::string cls;
  std::string effect;  // a ready-made particle effect (a template id)
  int number = 0;  // 1..9: the number key that picks it (palette kinds)
};

int categoryOfClass(const nodes::ClassInfo& c) {
  if (c.module == "2d") return k2D;
  if (c.module == "ui") return kUi;
  if (c.module == "animation" || c.module == "audio") return kMotion;
  if (c.module == "collision") return kCollision;
  if (c.module == "particles") return kEffects;
  if (c.module == "sequencer") return kCinema;
  if (c.family == nodes::Family::Canvas2D) return k2D;
  if (c.family == nodes::Family::Control) return kUi;
  return kBasic;
}

ImVec4 colorOfCategory(int category) {
  const ui::Palette& p = ui::palette();
  switch (category) {
    case kShapes: return p.accentBlue;
    case kLights: return p.accentYellow;
    case kEffects: return p.accentOrange;
    case kCollision: return p.accentPurple;
    case kCinema: return p.accentPink;
    case k2D: return p.accentGreen;
    case kUi: return ui::assetColor(ui::AssetColor::Ui);
    case kMotion: return ui::assetColor(ui::AssetColor::Audio);
    default: return p.accentGray;
  }
}

std::vector<PlaceEntry> placeEntries() {
  std::vector<PlaceEntry> out;
  int number = 0;
  for (const scene::PrefabInfo& info : scene::allPrefabs()) {
    if (!info.inPalette) continue;
    PlaceEntry e;
    e.isKind = true;
    e.kind = info.kind;
    e.labelJa = info.labelJa;
    e.labelEn = info.labelEn;
    e.number = ++number;
    switch (info.shape) {
      case scene::PrefabShape::Light: e.category = kLights; break;
      case scene::PrefabShape::Volume: e.category = kEffects; break;
      case scene::PrefabShape::Billboard: e.category = kBasic; break;
      default: e.category = kShapes; break;
    }
    e.color = info.shape == scene::PrefabShape::Billboard || !scene::isSolidShape(info.shape)
                  ? colorOfCategory(e.category)
                  : ImVec4{info.defaultColor.r, info.defaultColor.g, info.defaultColor.b, 1.0f};
    e.hint = "ビューをクリックして置く";
    out.push_back(std::move(e));
  }
  for (const nodes::ClassInfo* c : nodes::ClassDB::instance().classes()) {
    if (!c->canCreate || scene::isWorldClass(c->name)) continue;
    PlaceEntry e;
    e.cls = c->name;
    e.labelJa = c->labelJa.empty() ? c->name : c->labelJa;
    e.labelEn = c->name;
    e.hint = c->descriptionJa;
    e.category = categoryOfClass(*c);
    e.color = colorOfCategory(e.category);
    out.push_back(std::move(e));
  }
  for (const sandbox_modules::EffectTemplate& t : sandbox_modules::effectTemplates()) {
    PlaceEntry e;
    e.effect = t.id;
    e.labelJa = "エフェクト: " + t.labelJa;
    e.labelEn = "Effect: " + t.id;
    e.hint = "出来合いのパーティクル（子のエミッターで調整できる）";
    e.category = kEffects;
    e.color = ui::assetColor(ui::AssetColor::Particle);
    out.push_back(std::move(e));
  }
  return out;
}

bool containsNoCase(const std::string& text, const std::string& part) {
  if (part.empty()) return true;
  auto lower = [](std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
  };
  return lower(text).find(lower(part)) != std::string::npos;
}

fs::path prefsFile() { return project::RecentProjects::defaultFile().parent_path() / "editor_prefs.txt"; }

// Hidden and timed runs (tests, the AI's console) never read or write R's own settings.
bool prefsAllowed() { return ImGui::GetIO().IniFilename != nullptr; }

constexpr float kToolbarPad = 6.0f;

}  // namespace

// ---------------------------------------------------------------- preferences (per user)

void Editor::loadPrefs() {
  if (!prefsAllowed()) return;
  std::ifstream f(prefsFile());
  for (std::string line; std::getline(f, line);) {
    if (line == "layout=unreal") layout_ = Layout::Unreal;
    if (line == "layout=godot") layout_ = Layout::Godot;
    if (line == "hints=1") showHints_ = true;
  }
}

void Editor::savePrefs() const {
  if (!prefsAllowed()) return;
  std::error_code ec;
  fs::create_directories(prefsFile().parent_path(), ec);
  std::ofstream f(prefsFile(), std::ios::trunc);
  f << "layout=" << (layout_ == Layout::Unreal ? "unreal" : "godot") << "\n";
  f << "hints=" << (showHints_ ? 1 : 0) << "\n";
}

void Editor::setLayout(Layout layout) {
  layout_ = layout;
  dockBuilt_ = false;  // made again next frame
  showTools_ = showOutliner_ = showDetails_ = showContent_ = showConsole_ = showFiles_ = showFast_ = showSequencer_ = showStateTree_ = true;
  savePrefs();
  setStatus(layout == Layout::Unreal ? "パネルを Unreal 風に並べました（右にアウトライナーと詳細）"
                                     : "パネルを Godot 風に並べました（左にシーン、右にインスペクター）");
}

// ---------------------------------------------------------------- adding things

nodes::Node* Editor::addNodeOfClass(const std::string& type) {
  nodes::Node* parent = tree_.find(selNode_);
  if (!parent) parent = &tree_.root();
  nodes::Node* n = tree_.create(type, parent);
  if (!n) return nullptr;
  initNewNode(*n);
  world_.push(reg_, assets_, tree_);
  selectNode(n->id());
  tool_ = Tool::Select;
  commitEdit();
  setStatus(n->name() + " を足しました");
  // a kind of node with a tab of its own (a Sequence: the timeline): bring that tab to the front
  if (const char* panel = sandbox_modules::panelForNode(*n)) {
    if (std::strcmp(panel, sandbox_modules::kSequencerWindowId) == 0) showSequencer_ = true;
    focusPanel(panel);
  }
  return n;
}

nodes::Node* Editor::addEffect(const std::string& id) {
  nodes::Node* parent = tree_.find(selNode_);
  if (!parent) parent = &tree_.root();
  nodes::Node* n = sandbox_modules::createEffect(tree_, parent, id, view2D_ || is2DScene());
  if (!n) return nullptr;
  initNewNode(*n);
  world_.push(reg_, assets_, tree_);
  selectNode(n->id());
  tool_ = Tool::Select;
  commitEdit();
  setStatus(n->name() + " を足しました（子のエミッターを選ぶと、インスペクターで調整できます）");
  return n;
}

void Editor::quickAddMenu(bool ja) {
  const std::vector<PlaceEntry> entries = placeEntries();
  for (int cat = kBasic; cat < kCategoryCount; ++cat) {
    bool any = false;
    for (const PlaceEntry& e : entries) any = any || e.category == cat;
    if (!any) continue;
    if (!ImGui::BeginMenu(T(ja, kCategories[cat].ja, kCategories[cat].en))) continue;
    for (const PlaceEntry& e : entries) {
      if (e.category != cat) continue;
      ui::colorChip(e.color);
      const std::string label = (ja ? e.labelJa : e.labelEn) + "##" +
                                (e.isKind ? std::string("k") + std::to_string(static_cast<int>(e.kind)) : !e.effect.empty() ? "fx" + e.effect : e.cls);
      if (ImGui::MenuItem(label.c_str(), e.isKind && e.number <= 9 ? std::to_string(e.number).c_str() : nullptr)) {
        if (!e.effect.empty()) {
          addEffect(e.effect);
        } else if (e.isKind) {
          setView2D(false);
          setPlaceKind(e.kind);
          setStatus("ビューをクリックして置きます（Esc でやめる）");
        } else {
          addNodeOfClass(e.cls);
        }
      }
      if (!e.hint.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", e.hint.c_str());
    }
    ImGui::EndMenu();
  }
  ImGui::Separator();
  if (ImGui::MenuItem(T(ja, "すべてのノードから選ぶ…", "All node classes..."), "Ctrl+A")) addNodePopup_ = true;
}

// ---------------------------------------------------------------- menu bar

void Editor::drawMenuBar(bool ja) {
  if (!ImGui::BeginMainMenuBar()) return;
  const ui::Palette& p = ui::palette();

  if (ImGui::BeginMenu(T(ja, "ファイル", "File"))) {
    if (ImGui::MenuItem(T(ja, "新規シーン（3D）", "New scene (3D)"))) {
      newScene();
      setStatus("新しいシーンにしました");
    }
    if (ImGui::MenuItem(T(ja, "新規シーン（2D）", "New scene (2D)"))) newScene2D();
    if (ImGui::MenuItem(T(ja, "シーンを開く…", "Open scene..."))) openPopup_ = true;
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "保存", "Save"), "Ctrl+S")) {
      if (currentFile_.empty()) saveAsPopup_ = true;
      else saveScene(currentFile_);
    }
    if (ImGui::MenuItem(T(ja, "別名で保存…", "Save as..."))) saveAsPopup_ = true;
    ImGui::Separator();
    if (ImGui::BeginMenu(T(ja, "他のエンジンへ渡す", "For other engines"))) {
      if (ImGui::MenuItem(T(ja, "書き出す（glTF・CSV・数値）", "Export (glTF, CSV, numbers)"))) exportForOtherEngines(exportDir());
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", T(ja,
                                  "scene.gltf … シーン全体（Godot・Unity・Unreal・Blender で開ける）\n"
                                  "selected.gltf … 選んだ物だけ\n"
                                  "parts/*.gltf … 置ける物を1つずつ\n"
                                  "objects.csv … 置いた物の一覧（Excel・スプレッドシートで開ける）\n"
                                  "parameters.json … カメラや速さの数値",
                                  "scene.gltf, selected.gltf, parts/*.gltf, objects.csv, parameters.json"));
      }
      if (ImGui::MenuItem(T(ja, "読み込む…", "Import..."))) importPopup_ = true;
      if (ImGui::MenuItem(T(ja, "書き出し先のフォルダーを開く", "Open the export folder"))) {
        std::error_code ec;
        fs::create_directories(exportDir(), ec);
        openWithSystem(exportDir());
      }
      ImGui::TextDisabled("exports/%s", toUtf8(exportDir().filename()).c_str());
      ImGui::EndMenu();
    }
    // like Unreal's Platforms > Package Project
    if (ImGui::MenuItem(T(ja, "パッケージ化（配布用ビルド）…", "Package (builds to share)..."))) package_->open();
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "Windows 向けの配布用ビルドを書き出します\n（フォルダー・zip・インストーラー・Steam 用フォルダー）",
                                "Export Windows builds: folder, zip, installer, Steam folder"));
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "プロジェクトのフォルダーを開く", "Open the project folder"))) openWithSystem(project_.dir);
    if (ImGui::MenuItem(T(ja, "プロジェクトを切り替える…", "Switch project..."))) switchProject_ = true;
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu(T(ja, "編集", "Edit"))) {
    if (ImGui::MenuItem(T(ja, "元に戻す", "Undo"), "Ctrl+Z", false, history_.canUndo())) applyUndoState(history_.undo());
    if (ImGui::MenuItem(T(ja, "やり直す", "Redo"), "Ctrl+Y", false, history_.canRedo())) applyUndoState(history_.redo());
    ImGui::Separator();
    const nodes::Node* sel = tree_.find(selNode_);
    const bool canEdit = sel && sel->parent();
    if (ImGui::MenuItem(T(ja, "複製", "Duplicate"), "Ctrl+D", false, canEdit)) duplicateSelected();
    if (ImGui::MenuItem(T(ja, "削除", "Delete"), "Del", false, canEdit)) deleteSelected();
    if (ImGui::MenuItem(T(ja, "選んだ物を見る", "Focus the selection"), "F", false, sel != nullptr)) {
      if (view2D_) focus2D();
      else focusSelection();
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "ノードを追加…", "Add node..."), "Ctrl+A")) addNodePopup_ = true;
    ImGui::MenuItem(T(ja, "マス目に合わせる", "Snap to grid"), nullptr, &settings_.gridSnap);
    ImGui::Separator();
    if (ImGui::BeginMenu(T(ja, "プロジェクト設定", "Project settings"))) {
      if (ImGui::MenuItem(T(ja, "コリジョン（チャンネルとプリセット）…", "Collision (channels and presets)..."))) showCollisionSettings_ = true;
      if (ImGui::MenuItem(T(ja, "操作の割り当て（キー・コントローラー）…", "Input map..."))) showInput_ = !showInput_;
      ImGui::EndMenu();
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu(T(ja, "ウィンドウ", "Window"))) {
    ImGui::MenuItem(T(ja, "配置", "Place"), nullptr, &showTools_);
    ImGui::MenuItem(T(ja, "シーン（アウトライナー）", "Scene (outliner)"), nullptr, &showOutliner_);
    ImGui::MenuItem(T(ja, "インスペクター（詳細）", "Inspector (details)"), nullptr, &showDetails_);
    ImGui::MenuItem(T(ja, "コンテンツ", "Content"), "Ctrl+Space", &showContent_);
    ImGui::MenuItem("FileSystem", nullptr, &showFiles_);
    ImGui::MenuItem("Fast Scene", nullptr, &showFast_);
    ImGui::MenuItem(T(ja, "コンソール", "Console"), nullptr, &showConsole_);
    if (sandbox_modules::hasSequencer() && ImGui::MenuItem(T(ja, "シーケンサー（カットシーンのタイムライン）", "Sequencer (cutscene timeline)"), nullptr, showSequencer_)) {
      showSequencer_ = !showSequencer_;
      if (showSequencer_) focusPanel(sandbox_modules::kSequencerWindowId);
    }
    if (sandbox_modules::hasMaterials() && ImGui::MenuItem(T(ja, "マテリアルエディター（ノードで材質を作る）", "Material editor (materials made of nodes)"), nullptr, showMaterial_)) {
      showMaterial_ = !showMaterial_;
      if (showMaterial_) materialFocus_ = 2;
    }
    if (sandbox_modules::stateTreeAvailable() && ImGui::MenuItem(T(ja, "ステートツリー", "State tree"), nullptr, showStateTree_)) {
      showStateTree_ = !showStateTree_;
      if (showStateTree_) focusPanel("###statetree");
    }
    ImGui::Separator();
    if (ImGui::BeginMenu(T(ja, "レイアウト", "Layout"))) {
      if (ImGui::MenuItem(T(ja, "Godot 風（左にシーン、右にインスペクター）", "Like Godot (scene left, inspector right)"), nullptr,
                          layout_ == Layout::Godot))
        setLayout(Layout::Godot);
      if (ImGui::MenuItem(T(ja, "Unreal 風（右にアウトライナーと詳細）", "Like Unreal (outliner and details right)"), nullptr,
                          layout_ == Layout::Unreal))
        setLayout(Layout::Unreal);
      ImGui::Separator();
      if (ImGui::MenuItem(T(ja, "並びを元に戻す", "Reset the layout"))) setLayout(layout_);
      ImGui::EndMenu();
    }
    ImGui::MenuItem(T(ja, "パネルを表示", "Show the panels"), "F1", &showPanels_);
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu(T(ja, "ツール", "Tools"))) {
    if (ImGui::MenuItem(T(ja, "コードを見る", "Code viewer"), "F2")) showCodeViewer(!showCode_);
    if (ImGui::MenuItem(T(ja, "ログを見る（logs/devibe.log）", "Log"))) {
      std::fflush(stdout);
      showCodeViewer(true, 0);
      code_.openFile(root_ / "logs" / "devibe.log");
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "HD-2D 風の見た目の箱を置く", "Add an HD-2D post process volume"))) addHd2dVolume();
    ImGui::MenuItem(T(ja, "編集中もポストプロセスを反映", "Post process while editing"), nullptr, &postPreview_);
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu(T(ja, "ヘルプ", "Help"))) {
    if (ImGui::MenuItem(T(ja, "キー操作のヒントを下に出す", "Key hints in the status bar"), nullptr, &showHints_)) savePrefs();
    if (ImGui::MenuItem(T(ja, "説明書き（README）を開く", "Open the README"))) openWithSystem(root_ / "README.md");
    if (ImGui::MenuItem(T(ja, "機能一覧を開く", "Open the feature list"))) openWithSystem(root_ / "docs" / "FEATURES.md");
    ImGui::Separator();
    ImGui::TextDisabled("Devibe Engine %s", DEVIBE_VERSION);
    ImGui::TextDisabled("%s", renderer_.backendName());
    ImGui::EndMenu();
  }

  // right end: the project (like the project name at the right of Unreal's menu bar)
  const std::string name = project_.name;
  const float w = ImGui::CalcTextSize(name.c_str()).x + 16.0f;
  if (ImGui::GetContentRegionAvail().x > w) {
    ImGui::SameLine(ImGui::GetWindowWidth() - w);
    ImGui::TextColored(p.foregroundDim, "%s", name.c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", toUtf8(project_.dir).c_str());
  }
  ImGui::EndMainMenuBar();
}

// ---------------------------------------------------------------- main toolbar

void Editor::drawMainToolbar(bool ja) {
  const ui::Palette& p = ui::palette();
  ImGuiViewport* vp = ImGui::GetMainViewport();
  const float h = ImGui::GetFrameHeight() + kToolbarPad * 2.0f;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{8.0f, kToolbarPad});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, p.panel);
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (ImGui::BeginViewportSideBar("##maintoolbar", vp, ImGuiDir_Up, h, flags)) {
    if (ImGui::Button(T(ja, "保存", "Save"))) {
      if (currentFile_.empty()) saveAsPopup_ = true;
      else saveScene(currentFile_);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "シーンを保存（Ctrl+S）", "Save the scene (Ctrl+S)"));
    ui::toolbarSeparator();

    // mode: select / place (Unreal's mode selector)
    if (ui::toggleButton(T(ja, "選ぶ・動かす", "Select"), tool_ == Tool::Select)) tool_ = Tool::Select;
    ImGui::SameLine(0.0f, 2.0f);
    if (ui::toggleButton(T(ja, "置く", "Place"), tool_ == Tool::Place)) {
      setView2D(false);
      tool_ = Tool::Place;
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T(ja, "ビューをクリックして置く（数字キー 1〜9 で物を選ぶ・R で向き・Esc でやめる）",
                                "Click in the view to place (1-9 pick, R turns, Esc stops)"));
    ui::toolbarSeparator();

    if (ImGui::Button(T(ja, "+ 追加", "+ Add"))) ImGui::OpenPopup("##quickadd");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "シーンに物やノードを足す", "Add things to the scene"));
    if (ImGui::BeginPopup("##quickadd")) {
      quickAddMenu(ja);
      ImGui::EndPopup();
    }
    ui::toolbarSeparator();

    if (ui::accentButton(T(ja, "プレイ", "Play"), p.success)) setMode(Mode::Play);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "ゲームを動かす（Tab）。Esc か Tab で編集に戻る", "Run the game (Tab). Esc or Tab comes back"));

    // right end: settings
    const char* settings = T(ja, "設定", "Settings");
    const float w = ImGui::CalcTextSize(settings).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SameLine(ImGui::GetWindowWidth() - w - 8.0f);
    if (ImGui::Button(settings)) ImGui::OpenPopup("##settings");
    if (ImGui::BeginPopup("##settings")) {
      ImGui::TextDisabled("%s", T(ja, "パネルの並び", "Layout"));
      if (ImGui::MenuItem(T(ja, "Godot 風", "Like Godot"), nullptr, layout_ == Layout::Godot)) setLayout(Layout::Godot);
      if (ImGui::MenuItem(T(ja, "Unreal 風", "Like Unreal"), nullptr, layout_ == Layout::Unreal)) setLayout(Layout::Unreal);
      ImGui::Separator();
      ImGui::MenuItem(T(ja, "マス目に合わせる", "Snap to grid"), nullptr, &settings_.gridSnap);
      ImGui::MenuItem(T(ja, "編集中もポストプロセスを反映", "Post process while editing"), nullptr, &postPreview_);
      if (ImGui::MenuItem(T(ja, "キー操作のヒントを下に出す", "Key hints in the status bar"), nullptr, &showHints_)) savePrefs();
      ImGui::Separator();
      if (ImGui::MenuItem(T(ja, "操作の割り当て…", "Input map..."))) showInput_ = !showInput_;
      ImGui::EndPopup();
    }
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- status bar

void Editor::drawBottomBar(bool ja) {
  const ui::Palette& p = ui::palette();
  ImGuiViewport* vp = ImGui::GetMainViewport();
  const float h = ImGui::GetFrameHeight() + 8.0f;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{8.0f, 4.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (ImGui::BeginViewportSideBar("##statusbar", vp, ImGuiDir_Down, h, flags)) {
    // like Unreal's "Content Drawer" and "Output Log": bring the tab to the front (a hidden one comes back)
    if (ImGui::Button(T(ja, "コンテンツ", "Content"))) {
      showContent_ = true;
      focusPanel("###content");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "コンテンツブラウザーを前に出す（Ctrl+Space で出す・隠す）", "Content browser (Ctrl+Space shows / hides)"));
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button(T(ja, "コンソール", "Console"))) {
      showConsole_ = true;
      focusPanel(Console::kWindowId);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "コンソール（コマンドとログ）を前に出す", "Console (commands and the log)"));
    ui::toolbarSeparator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Cmd");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::clamp(vp->WorkSize.x * 0.22f, 140.0f, 320.0f));
    if (ImGui::InputTextWithHint("##cmdline", T(ja, "コマンド（help で一覧）", "command (help)"), cmdLine_, sizeof(cmdLine_),
                                 ImGuiInputTextFlags_EnterReturnsTrue)) {
      const std::string line = cmdLine_;
      cmdLine_[0] = '\0';
      if (line.find_first_not_of(" \t") != std::string::npos) {
        showConsole_ = true;
        focusPanel(Console::kWindowId);
        console_->run(line);
      }
    }

    // the latest message, or the key hints
    ImGui::SameLine(0.0f, 16.0f);
    ImGui::AlignTextToFramePadding();
    const char* hint = "";
    if (showHints_) {
      if (view2D_)
        hint = T(ja, "2D: クリックで選ぶ・ドラッグで動かす / 中ドラッグ・Space+ドラッグ 移動 / ホイール 拡大 / F 選んだ物へ",
                 "2D: click select, drag move / middle-drag pan / wheel zoom / F focus");
      else if (tool_ == Tool::Place)
        hint = T(ja, "置く: 左クリックで置く / R 向き / Esc やめる / 右ボタン+WASD 飛ぶ / 中ドラッグ 回る",
                 "Place: click / R turn / Esc stop / right + WASD fly / middle-drag orbit");
      else
        hint = T(ja, "選ぶ: クリック / W 移動・E 回転・R 大きさ・Q 選ぶだけ / F 選んだ物へ / 右ボタン+WASD 飛ぶ / 中ドラッグ 回る / Del 消す / Ctrl+D 複製",
                 "Select: click / W move, E rotate, R scale, Q select / F focus / right + WASD fly / middle-drag orbit");
    }

    // right end: saved or not, FPS (laid out first so the message can be cut before it)
    char right[160];
    const std::string scene = currentFile_.empty() ? std::string(T(ja, "（名前なし）", "(untitled)")) : toUtf8(currentFile_.filename());
    std::snprintf(right, sizeof(right), "%.0f FPS  %s %u", ImGui::GetIO().Framerate, T(ja, "描画", "draws"), renderer_.drawCallsLastFrame());
    const char* saved = dirty_ ? T(ja, "未保存の変更あり", "Unsaved changes") : T(ja, "保存済み", "Saved");
    const float rightW = ImGui::CalcTextSize(right).x + ImGui::CalcTextSize(saved).x + ImGui::CalcTextSize(scene.c_str()).x + 56.0f;
    const float rightX = ImGui::GetWindowWidth() - rightW;
    const float room = rightX - ImGui::GetCursorPosX() - 12.0f;
    if (room > 60.0f) {
      ImGui::PushClipRect(ImGui::GetCursorScreenPos(), ImVec2{ImGui::GetCursorScreenPos().x + room, ImGui::GetCursorScreenPos().y + h}, true);
      if (statusTime_ > 0.0f && !status_.empty()) ImGui::TextColored(p.warning, "%s", status_.c_str());
      else if (hint[0] != '\0') ImGui::TextDisabled("%s", hint);
      else ImGui::TextUnformatted("");
      ImGui::PopClipRect();
    }
    if (rightX > ImGui::GetCursorPosX()) {
      ImGui::SameLine(rightX);
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("%s", scene.c_str());
      ImGui::SameLine(0.0f, 12.0f);
      ImGui::TextColored(dirty_ ? p.warning : p.foregroundDim, "%s", saved);
      ImGui::SameLine(0.0f, 20.0f);
      ImGui::TextDisabled("%s", right);
    }
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- the toolbar inside the view

void Editor::drawViewportToolbar(bool ja) {
  if (mode_ != Mode::Edit) return;
  const ui::Palette& p = ui::palette();
  const ImVec4 v = gameViewRect();
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking |
                                 ImGuiWindowFlags_NoMove;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{5.0f, 4.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{4.0f, 4.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{8.0f, 2.0f});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::withAlpha(p.background, 0.86f));

  // ---- left: how the view looks
  ImGui::SetNextWindowPos(ImVec2{v.x + 8.0f, v.y + 8.0f}, ImGuiCond_Always);
  if (ImGui::Begin("###viewbar", nullptr, flags)) {
    if (view2D_) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(T(ja, "2D ビュー", "2D view"));
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "全体を見る", "Show all"))) {
        frame2D(nodes::CanvasRect{glm::vec2{0.0f}, nodes::kBaseViewport});
        view2DTouched_ = false;
      }
    } else {
      if (ImGui::Button(camera_.orthographic ? T(ja, "平行投影", "Orthographic") : T(ja, "透視投影", "Perspective")))
        ImGui::OpenPopup("##projection");
      if (ImGui::BeginPopup("##projection")) {
        if (ImGui::MenuItem(T(ja, "透視投影", "Perspective"), nullptr, !camera_.orthographic)) {
          camera_.orthographic = false;
          orthoFromAxes_ = false;
        }
        if (ImGui::MenuItem(T(ja, "平行投影", "Orthographic"), nullptr, camera_.orthographic)) {
          if (!camera_.orthographic) camera_.orthoHeight = camera_.distance * 2.0f * std::tan(glm::radians(camera_.fovDeg) * 0.5f);
          camera_.orthographic = true;
          orthoFromAxes_ = false;
        }
        ImGui::Separator();
        struct Side {
          const char* ja;
          const char* en;
          int axis;
          bool positive;
        };
        constexpr Side sides[] = {{"上から", "Top", 1, true},   {"下から", "Bottom", 1, false}, {"前から", "Front", 2, true},
                                  {"後ろから", "Back", 2, false}, {"右から", "Right", 0, true},   {"左から", "Left", 0, false}};
        for (const Side& s : sides)
          if (ImGui::MenuItem(T(ja, s.ja, s.en))) lookFromAxis(s.axis, s.positive);
        ImGui::Separator();
        ImGui::SetNextItemWidth(140.0f);
        if (camera_.orthographic) ImGui::SliderFloat(T(ja, "映す高さ", "Height"), &camera_.orthoHeight, 1.0f, 120.0f, "%.1f m");
        else ImGui::SliderFloat(T(ja, "画角", "FOV"), &camera_.fovDeg, 15.0f, 90.0f, "%.0f deg");
        ImGui::EndPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "表示", "Show"))) ImGui::OpenPopup("##showflags");
      if (ImGui::BeginPopup("##showflags")) {
        ImGui::TextDisabled("%s", T(ja, "ビューに出す物（編集中）", "Shown while editing"));
        ImGui::MenuItem(T(ja, "まとめ役ノードの印", "Group node markers"), nullptr, &show_.markers);
        ImGui::MenuItem(T(ja, "ライトの印", "Light markers"), nullptr, &show_.lights);
        ImGui::MenuItem(T(ja, "見た目の箱", "Post process volumes"), nullptr, &show_.volumes);
        ImGui::MenuItem(T(ja, "コリジョン（当たり判定）", "Collision"), nullptr, &show_.collision);
        ImGui::MenuItem(T(ja, "右下の軸", "Corner axes"), nullptr, &show_.axes);
        ImGui::Separator();
        ImGui::MenuItem(T(ja, "ポストプロセス", "Post process"), nullptr, &postPreview_);
        ImGui::EndPopup();
      }
    }
  }
  ImGui::End();

  // ---- right: handles, snapping, 2D / 3D
  ImGui::SetNextWindowPos(ImVec2{v.x + v.z - 8.0f, v.y + 8.0f}, ImGuiCond_Always, ImVec2{1.0f, 0.0f});
  if (ImGui::Begin("###viewswitch", nullptr, flags)) {
    if (!view2D_) {
      struct Handle {
        const char* ja;
        const char* en;
        const char* tip;
        GizmoMode mode;
      };
      constexpr Handle handles[] = {{"選ぶ", "Select", "Q", GizmoMode::Select},
                                    {"移動", "Move", "W", GizmoMode::Move},
                                    {"回転", "Rotate", "E", GizmoMode::Rotate},
                                    {"拡大", "Scale", "R", GizmoMode::Scale}};
      for (const Handle& hnd : handles) {
        if (ui::toggleButton(T(ja, hnd.ja, hnd.en), tool_ == Tool::Select && gizmo_ == hnd.mode)) {
          tool_ = Tool::Select;
          gizmo_ = hnd.mode;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", hnd.tip);
        ImGui::SameLine(0.0f, 2.0f);
      }
      ui::toolbarSeparator();
    }
    if (ui::toggleButton(T(ja, "吸着", "Snap"), settings_.gridSnap)) settings_.gridSnap = !settings_.gridSnap;
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", view2D_ ? T(ja, "8 ずつ動かす", "Move in steps of 8") : T(ja, "マス目に合わせる", "Snap to the grid"));
    if (!view2D_) {
      ImGui::SameLine(0.0f, 2.0f);
      char grid[24];
      std::snprintf(grid, sizeof(grid), "%.2g m", settings_.gridSize);
      if (ImGui::Button(grid)) ImGui::OpenPopup("##gridsize");
      if (ImGui::BeginPopup("##gridsize")) {
        for (float g : {0.25f, 0.5f, 1.0f, 2.0f}) {
          char label[24];
          std::snprintf(label, sizeof(label), "%.2g m", g);
          if (ImGui::MenuItem(label, nullptr, settings_.gridSize == g)) settings_.gridSize = g;
        }
        ImGui::EndPopup();
      }
    }
    ui::toolbarSeparator();
    if (ui::toggleButton("2D", view2D_)) setView2D(true);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "2D と UI のノードを編集（Ctrl+F1）", "Edit 2D and UI nodes (Ctrl+F1)"));
    ImGui::SameLine(0.0f, 2.0f);
    if (ui::toggleButton("3D", !view2D_)) setView2D(false);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "3D のノードを編集（Ctrl+F2）", "Edit 3D nodes (Ctrl+F2)"));
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);
}

// ---------------------------------------------------------------- place panel

void Editor::drawPlacePanel(bool ja) {
  ImGui::SetNextWindowSize(ImVec2{300.0f, 360.0f}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(T(ja, "配置###tools", "Place###tools"), &showTools_, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();  // another tab is in front
    return;
  }
  const ui::Palette& p = ui::palette();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##placefilter", T(ja, "探す", "Search"), placeFilter_, sizeof(placeFilter_));
  const std::string filter = placeFilter_;
  const std::vector<PlaceEntry> entries = placeEntries();

  // categories as a wrapped row of small buttons
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{7.0f, 2.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{3.0f, 3.0f});
  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  for (int cat = 0; cat < kCategoryCount; ++cat) {
    bool any = cat == kAll;
    for (const PlaceEntry& e : entries) any = any || e.category == cat;
    if (!any) continue;
    const char* name = T(ja, kCategories[cat].ja, kCategories[cat].en);
    const float w = ImGui::CalcTextSize(name).x + 14.0f;
    if (cat > 0 && ImGui::GetItemRectMax().x + 3.0f + w < right) ImGui::SameLine();
    if (ui::toggleButton(name, placeCategory_ == cat)) placeCategory_ = cat;
  }
  ImGui::PopStyleVar(2);
  ImGui::Separator();

  ImGui::BeginChild("##placelist");
  int shown = 0;
  for (const PlaceEntry& e : entries) {
    if (placeCategory_ != kAll && e.category != placeCategory_ && filter.empty()) continue;
    if (!containsNoCase(e.labelJa, filter) && !containsNoCase(e.labelEn, filter) && !containsNoCase(e.cls, filter)) continue;
    ++shown;
    ImGui::PushID(shown);
    ui::colorChip(e.color);
    const bool active = e.isKind && tool_ == Tool::Place && placeKind_ == e.kind;
    const std::string label = ja ? e.labelJa : e.labelEn;
    if (ImGui::Selectable(label.c_str(), active, ImGuiSelectableFlags_None, ImVec2{0, ImGui::GetFrameHeight()})) {
      if (!e.effect.empty()) {
        addEffect(e.effect);
      } else if (e.isKind) {
        setView2D(false);
        setPlaceKind(e.kind);
      } else {
        addNodeOfClass(e.cls);
      }
    }
    if (ImGui::IsItemHovered()) {
      if (e.isKind) ImGui::SetTooltip("%s", T(ja, "選んでから、ビューをクリックして置く", "Pick, then click in the view"));
      else ImGui::SetTooltip("%s\n%s", e.hint.empty() ? e.cls.c_str() : e.hint.c_str(), T(ja, "クリックで、選んでいるノードの子として足す", "Click: add as a child of the selection"));
    }
    // on the right: the number key, or the class name
    const std::string side = e.isKind ? (e.number <= 9 ? std::to_string(e.number) : std::string{}) : e.cls;
    if (!side.empty()) {
      const float w = ImGui::CalcTextSize(side.c_str()).x;
      const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
      if (mx.x - mn.x > ImGui::CalcTextSize(label.c_str()).x + w + 40.0f)
        ImGui::GetWindowDrawList()->AddText(ImVec2{mx.x - w - 6.0f, mn.y + (mx.y - mn.y - ImGui::GetTextLineHeight()) * 0.5f},
                                            ui::toU32(p.foregroundDim), side.c_str());
    }
    ImGui::PopID();
  }
  if (shown == 0) ImGui::TextDisabled("%s", T(ja, "（見つかりません）", "(nothing found)"));
  if (tool_ == Tool::Place) {
    ImGui::Separator();
    ImGui::TextDisabled("%s %.0f deg  (R)", T(ja, "置く向き:", "Place yaw:"), placeYawDeg_);
  }
  ImGui::EndChild();
  ImGui::End();
}

}  // namespace devibe::app
