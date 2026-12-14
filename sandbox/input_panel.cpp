#include "input_panel.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <imgui.h>

#include "devibe/input/gamepad_sdl.h"

namespace devibe::app {

namespace {
std::string toUtf8(const std::filesystem::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
const char* T(bool ja, const char* j, const char* e) { return ja ? j : e; }
}  // namespace

GameInput::GameInput(std::filesystem::path settingsFile) : file_(std::move(settingsFile)) {
  map_ = input::ActionMap::defaults();
  std::string error;
  std::error_code ec;
  if (std::filesystem::exists(file_, ec) && !load(&error)) std::fprintf(stderr, "[Input] %s\n", error.c_str());
  if (auto pads = input::createSdlGamepadBackend(&backendError_)) backends_.push_back(std::move(pads));
  else std::fprintf(stderr, "[Input] %s\n", backendError_.c_str());
}

void GameInput::update(const platform::Input& keyboard) {
  previous_ = frame_;
  frame_ = input::InputFrame{};
  frame_.keysFrom(keyboard);
  for (auto& b : backends_) b->poll(frame_);
  for (auto& [index, pad] : simulated_) {
    if (index >= 0 && index < input::InputFrame::kMaxPads) frame_.pads[static_cast<std::size_t>(index)] = pad;
  }
  state_.update(map_, frame_);

  if (listeningAction_ >= 0 && ++listenFrames_ > 2) {  // skip the click that started listening
    if (auto b = input::firstNewPress(frame_, previous_)) {
      auto& bindings = map_.actions()[static_cast<std::size_t>(listeningAction_)].bindings;
      if (std::find(bindings.begin(), bindings.end(), *b) == bindings.end()) bindings.push_back(*b);
      message_ = "割り当てました: " + input::bindingLabel(*b, displayPadType());
      listeningAction_ = -1;
    }
  }
}

input::PadType GameInput::displayPadType() const {
  if (state_.lastDevice() == input::ActionState::Device::Pad && state_.lastPadType() != input::PadType::Unknown)
    return state_.lastPadType();
  for (const auto& p : frame_.pads) {
    if (p.connected) return p.type;
  }
  return input::PadType::Xbox;
}

std::string GameInput::status() const {
  const int n = frame_.connectedPads();
  if (n == 0) return "コントローラー: つながっていません";
  std::string s = "コントローラー: ";
  for (const auto& p : frame_.pads) {
    if (p.connected) s += std::string(input::padTypeName(p.type)) + " ";
  }
  return s;
}

bool GameInput::save(std::string* error) {
  std::error_code ec;
  std::filesystem::create_directories(file_.parent_path(), ec);
  std::ofstream f(file_, std::ios::binary);
  if (!f || !(f << input::actionMapToJson(map_))) {
    if (error) *error = "保存できませんでした: " + toUtf8(file_);
    return false;
  }
  return true;
}

bool GameInput::load(std::string* error) {
  std::ifstream f(file_, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  input::ActionMap m;
  if (!input::actionMapFromJson(ss.str(), m, error)) return false;
  map_ = std::move(m);
  return true;
}

void GameInput::drawSettings(bool* open, bool ja) {
  ImGui::SetNextWindowSize(ImVec2{720, 560}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(T(ja, "操作の割り当て###input", "Input map###input"), open)) {
    ImGui::End();
    return;
  }
  const input::PadType pad = displayPadType();
  ImGui::TextUnformatted(status().c_str());
  if (!backendError_.empty()) ImGui::TextColored(ImVec4{1, 0.6f, 0.4f, 1}, "%s", backendError_.c_str());
  ImGui::TextDisabled("%s %s", T(ja, "ボタン名の表示:", "Button names:"), input::padTypeName(pad));
  ImGui::Separator();
  if (ImGui::BeginTable("actions", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY,
                        ImVec2{0, -70})) {
    ImGui::TableSetupColumn(T(ja, "操作", "Action"), ImGuiTableColumnFlags_WidthFixed, 150);
    ImGui::TableSetupColumn(T(ja, "割り当て（押すと外す）", "Bindings (click to remove)"));
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 90);
    ImGui::TableHeadersRow();
    auto& actions = map_.actions();
    for (std::size_t i = 0; i < actions.size(); ++i) {
      input::ActionDef& a = actions[i];
      ImGui::PushID(static_cast<int>(i));
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      const bool active = state_.down(a.name);
      if (active) ImGui::TextColored(ImVec4{0.4f, 0.85f, 1, 1}, "%s", a.labelJa.c_str());
      else ImGui::TextUnformatted(a.labelJa.c_str());
      ImGui::TextDisabled("%s", a.name.c_str());
      ImGui::TableNextColumn();
      const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
      for (std::size_t b = 0; b < a.bindings.size(); ++b) {
        ImGui::PushID(static_cast<int>(b));
        const std::string label = input::bindingLabel(a.bindings[b], pad);
        if (b) {
          // wrap to the next line when the button would not fit
          const float w = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
          ImGui::SameLine();
          if (ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
        }
        if (ImGui::SmallButton(label.c_str())) {
          a.bindings.erase(a.bindings.begin() + static_cast<std::ptrdiff_t>(b));
          ImGui::PopID();
          break;
        }
        ImGui::PopID();
      }
      ImGui::TableNextColumn();
      if (listeningAction_ == static_cast<int>(i)) {
        if (ImGui::SmallButton(T(ja, "やめる", "Cancel"))) listeningAction_ = -1;
        ImGui::TextColored(ImVec4{1, 0.85f, 0.3f, 1}, "%s", T(ja, "押してください", "Press..."));
      } else if (ImGui::SmallButton(T(ja, "押して追加", "Add"))) {
        listeningAction_ = static_cast<int>(i);
        listenFrames_ = 0;
        message_.clear();
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (!message_.empty()) ImGui::TextUnformatted(message_.c_str());
  if (ImGui::Button(T(ja, "保存（game/input.json）", "Save"))) {
    std::string error;
    message_ = save(&error) ? "保存しました: game/input.json" : error;
  }
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "はじめの割り当てに戻す", "Reset to defaults"))) {
    map_ = input::ActionMap::defaults();
    message_ = "はじめの割り当てに戻しました（まだ保存していません）";
  }
  ImGui::End();
}

}  // namespace devibe::app
