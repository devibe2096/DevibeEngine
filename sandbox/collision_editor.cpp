// Editor screens of the collision module:
//   - the answers per channel under a node's properties (Unreal: Details > Collision). They are
//     grayed out while a preset is chosen; "Custom" makes them editable, starting from the preset.
//   - Project settings > Collision: the project's own channels and presets (collision.json). Every
//     preset has a note saying what it is for.

#include "module_editors.h"

#if DEVIBE_MODULE_COLLISION

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include <imgui.h>

#include "devibe/collision/collision.h"
#include "devibe/ui/theme.h"

namespace sandbox_modules::detail {

using namespace devibe;
namespace col = devibe::collision;

namespace {

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

// A table with one row per channel and the three answers as round buttons. True when one was clicked.
bool responseTable(const char* id, col::Responses& r, const col::Settings& settings, bool ja) {
  bool changed = false;
  const auto& channels = settings.channels();
  if (!ImGui::BeginTable(id, 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) return false;
  ImGui::TableSetupColumn(T(ja, "相手", "Against"), ImGuiTableColumnFlags_WidthStretch, 2.2f);
  ImGui::TableSetupColumn(T(ja, "無視", "Ignore"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableSetupColumn(T(ja, "重なる", "Overlap"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableSetupColumn(T(ja, "止める", "Block"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableHeadersRow();

  // one row sets them all
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::AlignTextToFramePadding();
  ImGui::TextDisabled("%s", T(ja, "（すべて）", "(all)"));
  for (int k = 0; k < 3; ++k) {
    ImGui::TableSetColumnIndex(k + 1);
    bool all = true;
    for (std::size_t i = 0; i < channels.size(); ++i) all = all && r[i] == static_cast<col::Response>(k);
    ImGui::PushID(k);
    if (ImGui::RadioButton("##all", all)) {
      for (std::size_t i = 0; i < channels.size(); ++i) r[i] = static_cast<col::Response>(k);
      changed = true;
    }
    ImGui::PopID();
  }
  for (std::size_t i = 0; i < channels.size(); ++i) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(channels[i].name.c_str());
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s%s", channels[i].labelJa.c_str(), channels[i].trace ? T(ja, "\nトレース用のチャンネル", "\nA trace channel") : "");
    ImGui::PushID(static_cast<int>(i) + 100);
    for (int k = 0; k < 3; ++k) {
      ImGui::TableSetColumnIndex(k + 1);
      ImGui::PushID(k);
      if (ImGui::RadioButton("##r", r[i] == static_cast<col::Response>(k))) {
        r[i] = static_cast<col::Response>(k);
        changed = true;
      }
      ImGui::PopID();
    }
    ImGui::PopID();
  }
  ImGui::EndTable();
  return changed;
}

constexpr const char* kEnabledJa[] = {"No Collision（当たらない）", "Query Only（トレース・重なり・移動）", "Physics Only（物理だけ）",
                                      "Collision Enabled（両方）"};

struct SettingsState {
  int selected = 0;
  bool editing = false;  // `work` is a new or changed preset not saved yet
  col::Preset work;
  char name[64] = {};
  char description[256] = {};
  char channelName[48] = {};
  char channelLabel[96] = {};
  bool channelTrace = false;
  int channelDefault = 2;
  std::string message;
  bool messageIsError = false;
};
SettingsState& state() {
  static SettingsState s;
  return s;
}

void beginWork(const col::Preset& from, const std::string& name) {
  SettingsState& st = state();
  st.work = from;
  st.work.name = name;
  st.work.builtIn = false;
  st.editing = true;
  std::snprintf(st.name, sizeof(st.name), "%s", name.c_str());
  std::snprintf(st.description, sizeof(st.description), "%s", from.description.c_str());
}

}  // namespace

bool collisionInspector(nodes::Node& n, bool ja) {
  if (!col::hasCollisionSettings(n)) return false;
  if (!ui::collapsingHeader(T(ja, "コリジョンの応答", "Collision responses"), ImGuiTreeNodeFlags_DefaultOpen)) return false;
  bool done = false;
  const col::Settings& settings = col::Settings::project();
  const std::string presetName = n.getString("collision_preset");
  const bool custom = presetName == col::kCustomPreset;
  if (custom) {
    ImGui::TextDisabled("%s", T(ja, "Custom: 相手の種類ごとの応答を、下の表で決めます", "Custom: set the answer to each channel below"));
  } else if (const col::Preset* preset = settings.preset(presetName)) {
    ImGui::TextWrapped("%s: %s", preset->name.c_str(), preset->description.c_str());
    if (ImGui::Button(T(ja, "Custom にして手で決める", "Make it Custom"))) {
      col::makeCustom(n, settings);
      done = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "今のプリセットの値から始まります", "Starts from the preset's values"));
  } else {
    ImGui::TextColored(ui::palette().error, "%s: %s", presetName.c_str(),
                       T(ja, "このプリセットが見つかりません（当たり判定なしになります）", "preset not found (no collision)"));
  }
  col::Responses r = col::settingsOfNode(n, settings).responses;
  ImGui::BeginDisabled(!custom);
  if (responseTable("##noderesponses", r, settings, ja)) {
    n.set("collision_responses", col::responsesToText(r, settings));
    done = true;
  }
  ImGui::EndDisabled();
  return done;
}

void collisionSettings(bool* open, bool ja, const std::string& projectDir) {
  if (!*open) return;
  namespace fs = std::filesystem;
  const ui::Palette& p = ui::palette();
  col::Settings& settings = col::Settings::project();
  SettingsState& st = state();
  const fs::path file = fs::path(std::u8string(projectDir.begin(), projectDir.end())) / "collision.json";
  auto save = [&] {
    std::string error;
    if (settings.saveFile(file, &error)) {
      st.message = "collision.json に保存しました";
      st.messageIsError = false;
    } else {
      st.message = "保存できませんでした: " + error;
      st.messageIsError = true;
    }
  };

  ImGui::SetNextWindowSize(ImVec2{900.0f, 600.0f}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(T(ja, "プロジェクト設定: コリジョン###collisionsettings", "Project settings: Collision###collisionsettings"), open,
                    ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  ImGui::TextWrapped("%s", T(ja,
                             "何と当たるかは「チャンネル」と「応答（無視・重なる・止める）」で決まります。2 つの形の間では、弱いほうの応答が勝ちます"
                             "（両方が「止める」のときだけ止まる）。なるべくプリセットだけで管理し、作ったプリセットには何に使うかを書いておきます。",
                             "Collision is decided by channels and answers (Ignore / Overlap / Block). Between two shapes the weaker answer wins."));
  if (!st.message.empty()) ImGui::TextColored(st.messageIsError ? p.error : p.success, "%s", st.message.c_str());

  // ---- channels
  if (ui::collapsingHeader(T(ja, "チャンネル", "Channels"), ImGuiTreeNodeFlags_DefaultOpen)) {
    std::string removeName;
    if (ImGui::BeginTable("##channels", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(T(ja, "名前", "Name"), ImGuiTableColumnFlags_WidthStretch, 1.4f);
      ImGui::TableSetupColumn(T(ja, "何のチャンネルか", "What it is"), ImGuiTableColumnFlags_WidthStretch, 2.6f);
      ImGui::TableSetupColumn(T(ja, "種類", "Kind"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
      ImGui::TableSetupColumn(T(ja, "既定の応答", "Default"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
      ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 0.8f);
      ImGui::TableHeadersRow();
      for (std::size_t i = 0; i < settings.channels().size(); ++i) {
        const col::ChannelInfo& c = settings.channels()[i];
        const bool builtIn = static_cast<int>(i) < col::kFirstCustomChannel;
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(c.name.c_str());
        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(c.labelJa.c_str());
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(c.trace ? T(ja, "トレース", "Trace") : T(ja, "オブジェクト", "Object"));
        ImGui::TableSetColumnIndex(3);
        ImGui::TextUnformatted(col::responseName(c.defaultResponse));
        ImGui::TableSetColumnIndex(4);
        if (builtIn) {
          ImGui::TextDisabled("%s", T(ja, "はじめからある", "built in"));
        } else {
          ImGui::PushID(static_cast<int>(i));
          if (ImGui::SmallButton(T(ja, "削除", "Remove"))) removeName = c.name;
          ImGui::PopID();
        }
      }
      ImGui::EndTable();
    }
    if (!removeName.empty() && settings.removeChannel(removeName)) save();
    // a new channel
    ImGui::SetNextItemWidth(150.0f);
    ImGui::InputTextWithHint("##chname", T(ja, "名前（英数字）", "Name"), st.channelName, sizeof(st.channelName));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240.0f);
    ImGui::InputTextWithHint("##chlabel", T(ja, "何のチャンネルか", "What it is"), st.channelLabel, sizeof(st.channelLabel));
    ImGui::SameLine();
    ImGui::Checkbox(T(ja, "トレース用", "Trace"), &st.channelTrace);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::Combo("##chdefault", &st.channelDefault, "Ignore\0Overlap\0Block\0");
    ImGui::SameLine();
    if (ImGui::Button(T(ja, "チャンネルを追加", "Add channel"))) {
      std::string error;
      if (settings.addChannel({st.channelName, st.channelLabel, st.channelTrace, static_cast<col::Response>(st.channelDefault)}, &error)) {
        st.channelName[0] = st.channelLabel[0] = '\0';
        save();
      } else {
        st.message = error;
        st.messageIsError = true;
      }
    }
  }

  // ---- presets
  if (ui::collapsingHeader(T(ja, "プリセット", "Presets"), ImGuiTreeNodeFlags_DefaultOpen)) {
    const auto& presets = settings.presets();
    st.selected = std::clamp(st.selected, 0, static_cast<int>(presets.size()) - 1);
    ImGui::BeginChild("##presetlist", ImVec2{250.0f, 0.0f}, ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
      const col::Preset& preset = presets[static_cast<std::size_t>(i)];
      ui::colorChip(preset.builtIn ? p.accentGray : p.accentPurple);
      if (ImGui::Selectable(preset.name.c_str(), !st.editing && st.selected == i)) {
        st.selected = i;
        st.editing = false;
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", preset.description.c_str());
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##presetdetail");
    const col::Preset shown = st.editing ? st.work : presets[static_cast<std::size_t>(st.selected)];
    if (!st.editing) {
      if (ImGui::Button(T(ja, "新しいプリセット", "New preset"))) beginWork(*settings.preset("BlockAll"), "NewPreset");
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "複製して編集", "Duplicate and edit"))) beginWork(shown, shown.name + "Copy");
      if (!shown.builtIn) {
        ImGui::SameLine();
        if (ImGui::Button(T(ja, "編集", "Edit"))) beginWork(shown, shown.name);
        ImGui::SameLine();
        if (ImGui::Button(T(ja, "削除", "Remove"))) {
          settings.removePreset(shown.name);
          save();
        }
      } else {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", T(ja, "はじめからあるプリセットは変えられません", "Built-in presets cannot be changed"));
      }
      ImGui::Separator();
      if (ui::boldFont()) ImGui::PushFont(ui::boldFont(), 0.0f);
      ImGui::TextUnformatted(shown.name.c_str());
      if (ui::boldFont()) ImGui::PopFont();
      ImGui::TextWrapped("%s", shown.description.c_str());
      ImGui::Text("%s: %s", T(ja, "コリジョンを有効にする", "Collision enabled"), kEnabledJa[static_cast<int>(shown.enabled)]);
      ImGui::Text("%s: %s", T(ja, "オブジェクトタイプ", "Object type"), settings.channels()[static_cast<std::size_t>(shown.objectChannel)].name.c_str());
      col::Responses r = shown.responses;
      ImGui::BeginDisabled();
      responseTable("##presetresponses", r, settings, ja);
      ImGui::EndDisabled();
    } else {
      ImGui::TextDisabled("%s", T(ja, "名前", "Name"));
      ImGui::SetNextItemWidth(260.0f);
      ImGui::InputText("##pname", st.name, sizeof(st.name));
      ImGui::TextDisabled("%s", T(ja, "何に使うか（必ず書く）", "What it is for"));
      ImGui::InputTextMultiline("##pdesc", st.description, sizeof(st.description), ImVec2{-1.0f, 54.0f});
      int enabled = static_cast<int>(st.work.enabled);
      ImGui::SetNextItemWidth(320.0f);
      if (ImGui::Combo(T(ja, "コリジョンを有効にする", "Collision enabled"), &enabled, kEnabledJa, 4)) st.work.enabled = static_cast<col::Enabled>(enabled);
      const std::vector<std::string> objects = settings.objectChannelNames();
      const std::string current = settings.channels()[static_cast<std::size_t>(st.work.objectChannel)].name;
      ImGui::SetNextItemWidth(320.0f);
      if (ImGui::BeginCombo(T(ja, "オブジェクトタイプ", "Object type"), current.c_str())) {
        for (const std::string& name : objects)
          if (ImGui::Selectable(name.c_str(), name == current)) st.work.objectChannel = settings.channelIndex(name);
        ImGui::EndCombo();
      }
      responseTable("##workresponses", st.work.responses, settings, ja);
      if (ui::primaryButton(T(ja, "保存", "Save"))) {
        st.work.name = st.name;
        st.work.description = st.description;
        std::string error;
        if (st.work.description.empty()) {
          st.message = "何に使うプリセットかを書いてください";
          st.messageIsError = true;
        } else if (settings.setPreset(st.work, &error)) {
          for (int i = 0; i < static_cast<int>(settings.presets().size()); ++i)
            if (settings.presets()[static_cast<std::size_t>(i)].name == st.work.name) st.selected = i;
          st.editing = false;
          save();
        } else {
          st.message = error;
          st.messageIsError = true;
        }
      }
      ImGui::SameLine();
      if (ImGui::Button(T(ja, "やめる", "Cancel"))) st.editing = false;
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

}  // namespace sandbox_modules::detail

#endif  // DEVIBE_MODULE_COLLISION
