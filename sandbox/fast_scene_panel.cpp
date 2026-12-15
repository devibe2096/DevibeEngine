#include "fast_scene_panel.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "devibe/core/image_io.h"
#include "editor.h"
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

// "scenes/town.scene.json" -> "town"
std::string sceneName(const std::string& relative) {
  std::string n = relative.substr(relative.find_last_of('/') == std::string::npos ? 0 : relative.find_last_of('/') + 1);
  for (const char* ext : {".scene.json", ".json"}) {
    const std::string e = ext;
    if (n.size() > e.size() && n.compare(n.size() - e.size(), e.size(), e) == 0) {
      n.resize(n.size() - e.size());
      break;
    }
  }
  return n;
}

// Shortens text from the front so its end (the file name) stays visible: "…es/town.scene.json".
std::string fitEnd(const std::string& text, float width) {
  if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
  const char* dots = "\xE2\x80\xA6";  // …
  std::size_t start = 0;
  while (start < text.size()) {
    ++start;
    while (start < text.size() && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) ++start;  // whole UTF-8 letters
    const std::string t = dots + text.substr(start);
    if (ImGui::CalcTextSize(t.c_str()).x <= width) return t;
  }
  return dots;
}

constexpr ImU32 kAccent = IM_COL32(245, 166, 60, 255);  // the editor's orange (current scene, selection)
}  // namespace

FastScenePanel::FastScenePanel(Editor& editor, render::Renderer& renderer) : editor_(editor), renderer_(renderer) {}

void FastScenePanel::load() {
  file_ = project::fastSceneFile(editor_.project());
  std::error_code ec;
  if (fs::exists(file_, ec)) {
    std::string error;
    if (!project::loadFastScenes(file_, list_, &error)) message_ = error;
  } else {
    list_ = {};
  }
  thumbs_.clear();
  selected_ = list_.scenes.empty() ? -1 : 0;
}

bool FastScenePanel::save() {
  std::string error;
  if (!project::saveFastScenes(file_, list_, &error)) {
    message_ = error;
    return false;
  }
  return true;
}

void FastScenePanel::changed() {
  if (selected_ >= static_cast<int>(list_.scenes.size())) selected_ = static_cast<int>(list_.scenes.size()) - 1;
  save();
}

bool FastScenePanel::addScene(const std::string& relative) {
  if (!list_.add(relative, newSceneGroup())) {
    selected_ = list_.indexOf(relative);
    message_ = "もう一覧にあります";
    return false;
  }
  selected_ = static_cast<int>(list_.scenes.size()) - 1;
  message_.clear();
  changed();
  return true;
}

bool FastScenePanel::addCurrentScene() {
  if (editor_.currentFile().empty()) {
    editor_.saveAsThenAddToFastScene();  // never saved: ask for a name, then add it
    return false;
  }
  const std::string rel = project::projectRelative(editor_.project(), editor_.currentFile());
  if (rel.empty()) {
    message_ = "このプロジェクトの外のシーンは追加できません";
    return false;
  }
  const bool added = addScene(rel);
  if (!hasThumbnail(rel)) editor_.requestThumbnail();
  return added;
}

bool FastScenePanel::duplicate(int index) {
  if (index < 0 || index >= static_cast<int>(list_.scenes.size())) return false;
  const project::FastScene src = list_.scenes[static_cast<std::size_t>(index)];
  std::string error;
  const auto copy = project::duplicateSceneFile(editor_.project(), src.path, &error);
  if (!copy) {
    message_ = error;
    return false;
  }
  list_.scenes.insert(list_.scenes.begin() + index + 1, project::FastScene{*copy, src.group, false});
  // the copy looks the same: start it with the same picture
  std::error_code ec;
  const fs::path from = project::thumbnailFile(editor_.project(), src.path);
  if (fs::exists(from, ec)) fs::copy_file(from, project::thumbnailFile(editor_.project(), *copy), fs::copy_options::overwrite_existing, ec);
  selected_ = index + 1;
  message_ = "複製しました: " + *copy;
  changed();
  return true;
}

bool FastScenePanel::move(int index, int delta) {
  if (index < 0 || index >= static_cast<int>(list_.scenes.size())) return false;
  const std::string path = list_.scenes[static_cast<std::size_t>(index)].path;
  const std::string g = filterGroup_;
  if (!list_.move(index, delta, filter_ == Filter::Group ? &g : nullptr)) return false;
  selected_ = list_.indexOf(path);
  changed();
  return true;
}

void FastScenePanel::runScene(int index) {
  if (index < 0 || index >= static_cast<int>(list_.scenes.size())) return;
  selected_ = index;
  editor_.requestOpenScene(editor_.project().dir / fromUtf8(list_.scenes[static_cast<std::size_t>(index)].path), true);
}

void FastScenePanel::editScene(int index) {
  if (index < 0 || index >= static_cast<int>(list_.scenes.size())) return;
  selected_ = index;
  editor_.requestOpenScene(editor_.project().dir / fromUtf8(list_.scenes[static_cast<std::size_t>(index)].path), false);
}

void FastScenePanel::removeScene(int index) {
  if (!list_.remove(index)) return;
  message_ = "一覧から外しました（ファイルは消していません）";
  changed();
}

bool FastScenePanel::hasThumbnail(const std::string& relative) const {
  std::error_code ec;
  return fs::exists(project::thumbnailFile(editor_.project(), relative), ec);
}

void FastScenePanel::thumbnailChanged(const std::string& relative) {
  auto it = thumbs_.find(relative);
  if (it != thumbs_.end()) it->second.tried = false;  // read the file again next time it is drawn
}

render::TextureHandle FastScenePanel::thumbnail(const std::string& relative) {
  Thumb& t = thumbs_[relative];
  if (!t.tried) {
    t.tried = true;
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (loadImage(toUtf8(project::thumbnailFile(editor_.project(), relative)), w, h, rgba)) {
      if (w != kThumbW || h != kThumbH) rgba = project::makeThumbnail(rgba, w, h, kThumbW, kThumbH);
      if (t.texture.valid()) {
        renderer_.updateTexture(t.texture, 0, 0, kThumbW, kThumbH, rgba.data());
      } else {
        render::TextureDesc d;
        d.width = kThumbW;
        d.height = kThumbH;
        d.rgba = rgba.data();
        d.pixelated = false;
        t.texture = renderer_.createTexture(d);
      }
    }
  }
  return t.texture;
}

// ---------------------------------------------------------------- drawing

void FastScenePanel::draw(bool ja, bool* open) {
  if (!ImGui::Begin(T(ja, "Fast Scene###fastscene", "Fast Scene###fastscene"), open, ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  if (!message_.empty() && (messageAge_ += ImGui::GetIO().DeltaTime) > 5.0f) message_.clear();
  if (message_.empty()) messageAge_ = 0.0f;
  drawHeader(ja);
  const float footer = ImGui::GetFrameHeightWithSpacing() * 2.0f + 6.0f;
  ImGui::BeginChild("##scenes", ImVec2{0, -footer}, ImGuiChildFlags_Borders);
  const float width = ImGui::GetContentRegionAvail().x;
  int shownCount = 0;
  for (int i = 0; i < static_cast<int>(list_.scenes.size()); ++i) {
    if (!shown(list_.scenes[static_cast<std::size_t>(i)])) continue;
    drawRow(ja, i, width);
    ++shownCount;
  }
  if (shownCount == 0) {
    ImGui::Spacing();
    ImGui::TextDisabled("%s", list_.scenes.empty()
                                  ? T(ja, "まだありません。上の「シーンを追加」か「今のシーンを追加」で入れてください。",
                                      "Empty. Use Add Scene or Add Current Scene above.")
                                  : T(ja, "このグループのシーンはありません。", "No scenes in this group."));
  }
  ImGui::EndChild();
  drawFooter(ja);
  drawPopups(ja);
  ImGui::End();
}

void FastScenePanel::drawHeader(bool ja) {
  const float full = ImGui::GetContentRegionAvail().x;
  const float half = (full - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
  if (ImGui::Button(T(ja, "シーンを追加", "Add Scene"), ImVec2{half, 0})) openAddPopup_ = true;
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "今のシーンを追加", "Add Current Scene"), ImVec2{half, 0})) addCurrentScene();
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T(ja, "いま開いているシーンを一覧に入れます（まだ保存していなければ名前を聞きます）",
                              "Adds the open scene (asks for a name if it was never saved)"));

  // group drop-down
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(T(ja, "グループ", "Group"));
  ImGui::SameLine();
  const std::string none = T(ja, "（グループなし）", "(no group)");
  const std::string current = filter_ == Filter::All ? std::string(T(ja, "すべて", "All"))
                                                     : (filterGroup_.empty() ? none : filterGroup_);
  const char* plus = T(ja, "＋グループ", "+ Group");
  const float plusW = ImGui::CalcTextSize(plus).x + ImGui::GetStyle().FramePadding.x * 2;
  ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - plusW - ImGui::GetStyle().ItemSpacing.x));
  if (ImGui::BeginCombo("##group", current.c_str())) {
    if (ImGui::Selectable(T(ja, "すべて", "All"), filter_ == Filter::All)) showAllGroups();
    if (ImGui::Selectable(none.c_str(), filter_ == Filter::Group && filterGroup_.empty())) setGroupFilter("");
    for (const std::string& g : list_.groups) {
      int n = 0;
      for (const auto& s : list_.scenes) n += s.group == g ? 1 : 0;
      const std::string text = g + "  (" + std::to_string(n) + ")";
      if (ImGui::Selectable(text.c_str(), filter_ == Filter::Group && filterGroup_ == g)) setGroupFilter(g);
    }
    ImGui::Separator();
    if (ImGui::Selectable(T(ja, "新しいグループ…", "New group..."))) openGroupPopup_ = true;
    if (filter_ == Filter::Group && !filterGroup_.empty()) {
      const std::string del = std::string(T(ja, "このグループを消す: ", "Delete group: ")) + filterGroup_;
      if (ImGui::Selectable(del.c_str())) {
        list_.removeGroup(filterGroup_);
        showAllGroups();
        changed();
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  if (ImGui::Button(plus)) openGroupPopup_ = true;
}

void FastScenePanel::drawRow(bool ja, int index, float width) {
  project::FastScene& s = list_.scenes[static_cast<std::size_t>(index)];
  const fs::path full = editor_.project().dir / fromUtf8(s.path);
  std::error_code ec;
  const bool exists = fs::exists(full, ec);
  const bool current = !editor_.currentFile().empty() &&
                       project::projectRelative(editor_.project(), editor_.currentFile()) == s.path;
  const bool selected = index == selected_;

  ImGui::PushID(s.path.c_str());
  const float thumbW = 88.0f, thumbH = 50.0f, pad = 6.0f;
  const float rowH = thumbH + pad * 2.0f;
  const ImVec2 start = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // the whole row is one selectable (click = choose, double-click = edit, drag = reorder)
  ImGui::SetNextItemAllowOverlap();
  if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2{width, rowH})) {
    selected_ = index;
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && exists) editScene(index);
  }
  if (ImGui::BeginDragDropSource()) {
    ImGui::SetDragDropPayload("DEVIBE_FAST_SCENE", &index, sizeof(int));
    ImGui::TextUnformatted(sceneName(s.path).c_str());
    ImGui::EndDragDropSource();
  }
  int moveTo = -1;
  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("DEVIBE_FAST_SCENE")) moveTo = *static_cast<const int*>(p->Data);
    ImGui::EndDragDropTarget();
  }
  if (ImGui::BeginPopupContextItem("##menu")) {
    selected_ = index;
    ImGui::BeginDisabled(!exists);
    if (ImGui::MenuItem(T(ja, "実行 (Run Scene)", "Run Scene"))) runScene(index);
    if (ImGui::MenuItem(T(ja, "編集 (Edit Scene)", "Edit Scene"))) editScene(index);
    if (ImGui::MenuItem(T(ja, "複製（ファイルもコピー）", "Duplicate (copies the file)"))) duplicate(index);
    ImGui::EndDisabled();
    if (ImGui::MenuItem(T(ja, "上へ", "Move up"))) move(index, -1);
    if (ImGui::MenuItem(T(ja, "下へ", "Move down"))) move(index, 1);
    if (ImGui::BeginMenu(T(ja, "グループ", "Group"))) {
      if (ImGui::MenuItem(T(ja, "（グループなし）", "(no group)"), nullptr, s.group.empty())) {
        s.group.clear();
        changed();
      }
      for (const std::string& g : list_.groups) {
        if (ImGui::MenuItem(g.c_str(), nullptr, s.group == g)) {
          s.group = g;
          changed();
        }
      }
      ImGui::EndMenu();
    }
    ImGui::BeginDisabled(!exists);
    if (ImGui::MenuItem(T(ja, "フォルダーで表示", "Show in folder"))) openWithSystem(full.parent_path());
    ImGui::EndDisabled();
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "一覧から外す（ファイルは残る）", "Remove from list (file stays)"))) removeScene(index);
    ImGui::EndPopup();
  }
  const bool hovered = ImGui::IsItemHovered();

  // left edge: orange bar for the scene that is open now
  if (current) dl->AddRectFilled(start, ImVec2{start.x + 4, start.y + rowH}, kAccent);

  // check box
  ImGui::SetCursorScreenPos(ImVec2{start.x + 10, start.y + (rowH - ImGui::GetFrameHeight()) * 0.5f});
  if (ImGui::Checkbox("##check", &s.checked)) changed();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "チェックした物は下のボタンでまとめて外せます", "Checked scenes can be removed together below"));

  // thumbnail (or a plain box with the first letter)
  const ImVec2 t0{start.x + 10 + ImGui::GetFrameHeight() + 8, start.y + pad};
  const ImVec2 t1{t0.x + thumbW, t0.y + thumbH};
  const render::TextureHandle tex = thumbnail(s.path);
  if (tex.valid()) {
    dl->AddImage(ImTextureRef(static_cast<ImTextureID>(renderer_.uiTextureId(tex))), t0, t1);
  } else {
    dl->AddRectFilled(t0, t1, IM_COL32(38, 40, 46, 255));
    const std::string name = sceneName(s.path);
    const char* hint = exists ? T(ja, "画像なし", "no picture") : T(ja, "見つからない", "missing");
    const ImVec2 ts = ImGui::CalcTextSize(hint);
    dl->AddText(ImVec2{t0.x + (thumbW - ts.x) * 0.5f, t0.y + (thumbH - ts.y) * 0.5f}, IM_COL32(120, 124, 132, 255), hint);
  }
  dl->AddRect(t0, t1, selected ? kAccent : IM_COL32(70, 74, 82, 255), 0.0f, 0, selected ? 2.0f : 1.0f);

  // name, path, group
  const float textX = t1.x + 10;
  const float buttonsW = 52.0f;
  const float textW = std::max(20.0f, start.x + width - buttonsW - 10 - textX);
  dl->PushClipRect(ImVec2{textX, start.y}, ImVec2{textX + textW, start.y + rowH}, true);
  const ImU32 nameColor = exists ? ImGui::GetColorU32(ImGuiCol_Text) : IM_COL32(230, 110, 100, 255);
  dl->AddText(ImVec2{textX, start.y + pad + 2}, nameColor, sceneName(s.path).c_str());
  dl->AddText(ImVec2{textX, start.y + pad + 20}, ImGui::GetColorU32(ImGuiCol_TextDisabled),
              fitEnd(project::displayPath(s.path), textW).c_str());
  if (!s.group.empty() || current) {
    std::string tag = s.group;
    if (current) tag += (tag.empty() ? "" : "  ・ ") + std::string(T(ja, "開いている", "open"));
    dl->AddText(ImVec2{textX, start.y + pad + 37}, IM_COL32(245, 166, 60, 220), fitEnd(tag, textW).c_str());
  }
  dl->PopClipRect();
  if (hovered) ImGui::SetTooltip("%s", toUtf8(full).c_str());

  // Run / Edit on the right
  const float bx = start.x + width - buttonsW - 4;
  const float bh = (rowH - pad * 2 - 4) * 0.5f;
  ImGui::BeginDisabled(!exists);
  ImGui::SetCursorScreenPos(ImVec2{bx, start.y + pad});
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.20f, 0.45f, 0.25f, 1.0f});
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.26f, 0.58f, 0.32f, 1.0f});
  if (ImGui::Button(T(ja, "実行", "Run"), ImVec2{buttonsW, bh})) runScene(index);
  ImGui::PopStyleColor(2);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "Run Scene: 開いてすぐプレイ", "Run Scene: open and play"));
  ImGui::SetCursorScreenPos(ImVec2{bx, start.y + pad + bh + 4});
  if (ImGui::Button(T(ja, "編集", "Edit"), ImVec2{buttonsW, bh})) editScene(index);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "Edit Scene: 開いて編集", "Edit Scene: open to edit"));
  ImGui::EndDisabled();

  ImGui::SetCursorScreenPos(ImVec2{start.x, start.y + rowH + 2});
  ImGui::Dummy(ImVec2{0, 0});
  ImGui::PopID();

  if (moveTo >= 0 && moveTo != index) {  // dropped another row here: put it in this place
    const project::FastScene moved = list_.scenes[static_cast<std::size_t>(moveTo)];
    list_.scenes.erase(list_.scenes.begin() + moveTo);
    list_.scenes.insert(list_.scenes.begin() + index, moved);
    selected_ = index;
    changed();
  }
}

void FastScenePanel::drawFooter(bool ja) {
  // tools for the chosen scene
  const bool has = selected_ >= 0 && selected_ < static_cast<int>(list_.scenes.size());
  ImGui::BeginDisabled(!has);
  if (ImGui::Button(T(ja, "上へ", "Up"))) move(selected_, -1);
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "下へ", "Down"))) move(selected_, 1);
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "複製", "Duplicate"))) duplicate(selected_);
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "削除", "Delete"))) removeScene(selected_);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "一覧から外します（シーンのファイルは消しません）", "Removes it from the list (the file stays)"));
  ImGui::EndDisabled();
  int checked = 0;
  for (const auto& s : list_.scenes) checked += s.checked ? 1 : 0;
  if (checked > 0) {
    ImGui::SameLine();
    char text[64];
    std::snprintf(text, sizeof(text), ja ? "チェックした %d 個を外す" : "Remove %d checked", checked);
    if (ImGui::Button(text)) {
      list_.removeChecked();
      changed();
    }
  }
  // where the chosen scene is
  if (!message_.empty()) {
    ImGui::TextColored(ImVec4{1.0f, 0.72f, 0.40f, 1.0f}, "%s", message_.c_str());
  } else if (has) {
    const std::string& rel = list_.scenes[static_cast<std::size_t>(selected_)].path;
    ImGui::TextDisabled("%s", fitEnd(project::displayPath(rel), ImGui::GetContentRegionAvail().x).c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", toUtf8(editor_.project().dir / fromUtf8(rel)).c_str());
  } else {
    ImGui::TextDisabled("%s", T(ja, "右クリックでメニュー、ドラッグで並べ替え", "Right-click for more, drag to reorder"));
  }
}

void FastScenePanel::drawPopups(bool ja) {
  if (openAddPopup_) {
    ImGui::OpenPopup("##add_scene");
    openAddPopup_ = false;
  }
  if (ImGui::BeginPopup("##add_scene")) {
    ImGui::TextUnformatted(T(ja, "追加するシーン", "Scene to add"));
    ImGui::Separator();
    int n = 0;
    for (const project::Asset& a : project::listAssets(editor_.project())) {
      if (a.kind != project::AssetKind::Scene) continue;
      const std::string rel = toUtf8(fs::path(a.relative.generic_u8string()));
      if (rel.size() < 5 || rel.compare(rel.size() - 5, 5, ".json") != 0) continue;
      const bool listed = list_.indexOf(rel) >= 0;
      ++n;
      if (ImGui::MenuItem(project::displayPath(rel).c_str(), nullptr, listed, !listed)) addScene(rel);
    }
    if (n == 0) ImGui::TextDisabled("%s", T(ja, "（scenes フォルダーにシーンがありません）", "(no scenes in the scenes folder)"));
    ImGui::EndPopup();
  }
  if (openGroupPopup_) {
    ImGui::OpenPopup("##new_group");
    groupName_[0] = '\0';
    openGroupPopup_ = false;
  }
  if (ImGui::BeginPopup("##new_group")) {
    ImGui::TextUnformatted(T(ja, "新しいグループの名前", "New group name"));
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool enter = ImGui::InputText("##name", groupName_, sizeof(groupName_), ImGuiInputTextFlags_EnterReturnsTrue);
    if ((ImGui::Button(T(ja, "作る", "Create")) || enter) && groupName_[0] != '\0') {
      list_.addGroup(groupName_);
      setGroupFilter(groupName_);  // scenes added now go into it; right-click a scene to move it here
      message_ = std::string("グループを作りました: ") + groupName_;
      changed();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

}  // namespace devibe::app
