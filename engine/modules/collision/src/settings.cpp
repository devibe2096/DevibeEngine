// Channels, answers and presets (Unreal's Project Settings > Collision), and the project's
// collision.json with the channels and presets it added.

#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/collision/collision.h"

namespace devibe::collision {
namespace {

using json = nlohmann::json;

Preset make(const char* name, const char* description, Enabled enabled, int channel, Response all,
            std::initializer_list<std::pair<int, Response>> others = {}) {
  Preset p;
  p.name = name;
  p.description = description;
  p.enabled = enabled;
  p.objectChannel = channel;
  p.responses = allResponses(all);
  for (const auto& [ch, r] : others) p.responses[static_cast<std::size_t>(ch)] = r;
  p.builtIn = true;
  return p;
}

char responseLetter(Response r) { return r == Response::Ignore ? 'I' : r == Response::Overlap ? 'O' : 'B'; }

bool responseFromLetter(char c, Response& out) {
  switch (c) {
    case 'I': case 'i': out = Response::Ignore; return true;
    case 'O': case 'o': out = Response::Overlap; return true;
    case 'B': case 'b': out = Response::Block; return true;
    default: return false;
  }
}

std::string trim(std::string_view s) {
  const auto first = s.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const auto last = s.find_last_not_of(" \t\r\n");
  return std::string(s.substr(first, last - first + 1));
}

}  // namespace

Responses allResponses(Response r) {
  Responses out;
  out.fill(r);
  return out;
}

const char* responseName(Response r) {
  switch (r) {
    case Response::Ignore: return "Ignore";
    case Response::Overlap: return "Overlap";
    case Response::Block: return "Block";
  }
  return "?";
}

const char* enabledName(Enabled e) {
  switch (e) {
    case Enabled::NoCollision: return "NoCollision";
    case Enabled::QueryOnly: return "QueryOnly";
    case Enabled::PhysicsOnly: return "PhysicsOnly";
    case Enabled::QueryAndPhysics: return "QueryAndPhysics";
  }
  return "?";
}

Response pairResponse(int channelA, const Responses& a, int channelB, const Responses& b) {
  if (channelA < 0 || channelA >= kMaxChannels || channelB < 0 || channelB >= kMaxChannels) return Response::Ignore;
  return std::min(a[static_cast<std::size_t>(channelB)], b[static_cast<std::size_t>(channelA)]);
}

Settings::Settings() {
  channels_ = {
      {"WorldStatic", "動かない物（地形・壁）", false, Response::Block},
      {"WorldDynamic", "動く物（扉・リフト・トリガー）", false, Response::Block},
      {"Pawn", "キャラクター（プレイヤー・敵）", false, Response::Block},
      {"Visibility", "見えるか（トレース用）", true, Response::Block},
      {"Camera", "カメラ（トレース用）", true, Response::Block},
      {"PhysicsBody", "物理で動く物", false, Response::Block},
      {"Vehicle", "乗り物", false, Response::Block},
      {"Destructible", "壊せる物", false, Response::Block},
  };
  const Response I = Response::Ignore, O = Response::Overlap, B = Response::Block;
  const Enabled none = Enabled::NoCollision, query = Enabled::QueryOnly, both = Enabled::QueryAndPhysics;
  presets_ = {
      make("NoCollision", "当たり判定なし。飾りや遠くの物に（いちばん軽い）", none, WorldStatic, I),
      make("BlockAll", "動かない物。すべてを止める（壁・床）", both, WorldStatic, B),
      make("OverlapAll", "動かない物。何も止めず、重なりだけ知らせる", query, WorldStatic, O),
      make("BlockAllDynamic", "動く物。すべてを止める（動く足場・扉）", both, WorldDynamic, B),
      make("OverlapAllDynamic", "動く物。何も止めず、重なりだけ知らせる", query, WorldDynamic, O),
      make("IgnoreOnlyPawn", "キャラクターと乗り物だけすり抜け、ほかは止める", query, WorldDynamic, B, {{Pawn, I}, {Vehicle, I}}),
      make("OverlapOnlyPawn", "キャラクターと乗り物とは重なりだけ、ほかは止める（カメラは無視）", query, WorldDynamic, B,
           {{Pawn, O}, {Vehicle, O}, {Camera, I}}),
      make("Pawn", "キャラクター。すべてに止められる（視線のトレースは通す）", both, Pawn, B, {{Visibility, I}}),
      make("Spectator", "見るだけのキャラクター。動かない物にだけ止められる", query, Pawn, I, {{WorldStatic, B}}),
      make("CharacterMesh", "キャラクターの見た目用。キャラクターどうしはすり抜ける", query, Pawn, B, {{Pawn, I}, {Vehicle, I}, {Visibility, I}}),
      make("PhysicsActor", "物理で動く物。すべてを止める", both, PhysicsBody, B),
      make("Destructible", "壊せる物。すべてを止める", both, Destructible, B),
      make("InvisibleWall", "見えない壁（動かない）。止めるが、視線のトレースは通す", both, WorldStatic, B, {{Visibility, I}}),
      make("InvisibleWallDynamic", "見えない壁（動く）。止めるが、視線のトレースは通す", both, WorldDynamic, B, {{Visibility, I}}),
      make("Trigger", "トリガー。入った・出たを知らせるだけ（視線のトレースは通す）", query, WorldDynamic, O, {{Visibility, I}}),
      make("Vehicle", "乗り物。すべてを止める", both, Vehicle, B),
  };
}

Settings& Settings::project() {
  static Settings s;
  return s;
}

int Settings::channelIndex(std::string_view name) const {
  for (std::size_t i = 0; i < channels_.size(); ++i)
    if (channels_[i].name == name) return static_cast<int>(i);
  return -1;
}

const Preset* Settings::preset(std::string_view name) const {
  for (const Preset& p : presets_)
    if (p.name == name) return &p;
  return nullptr;
}

std::vector<std::string> Settings::presetNames(bool withCustom) const {
  std::vector<std::string> out;
  for (const Preset& p : presets_) out.push_back(p.name);
  if (withCustom) out.emplace_back(kCustomPreset);
  return out;
}

std::vector<std::string> Settings::objectChannelNames() const {
  std::vector<std::string> out;
  for (const ChannelInfo& c : channels_)
    if (!c.trace) out.push_back(c.name);
  return out;
}

bool Settings::addChannel(ChannelInfo info, std::string* error) {
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  info.name = trim(info.name);
  if (info.name.empty()) return fail("チャンネルの名前が空です");
  if (info.name.find_first_of(":,*\"") != std::string::npos) return fail("名前に : , * \" は使えません");
  if (channelIndex(info.name) >= 0) return fail("同じ名前のチャンネルがもうあります");
  if (static_cast<int>(channels_.size()) >= kMaxChannels) return fail("チャンネルは 32 個までです");
  const std::size_t index = channels_.size();
  // presets made before this channel existed answer with its default
  for (Preset& p : presets_) p.responses[index] = p.enabled == Enabled::NoCollision ? Response::Ignore : info.defaultResponse;
  channels_.push_back(std::move(info));
  return true;
}

bool Settings::removeChannel(std::string_view name) {
  const int index = channelIndex(name);
  if (index < kFirstCustomChannel) return false;
  const std::size_t at = static_cast<std::size_t>(index);
  channels_.erase(channels_.begin() + index);
  // later channels move down one place
  for (Preset& p : presets_) {
    for (std::size_t i = at; i + 1 < static_cast<std::size_t>(kMaxChannels); ++i) p.responses[i] = p.responses[i + 1];
    p.responses[kMaxChannels - 1] = Response::Block;
    if (p.objectChannel == index) p.objectChannel = WorldDynamic;
    else if (p.objectChannel > index) --p.objectChannel;
  }
  return true;
}

bool Settings::setPreset(Preset preset, std::string* error) {
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  preset.name = trim(preset.name);
  if (preset.name.empty()) return fail("プリセットの名前が空です");
  if (preset.name == kCustomPreset) return fail("Custom という名前は使えません");
  if (preset.objectChannel < 0 || preset.objectChannel >= static_cast<int>(channels_.size()) ||
      channels_[static_cast<std::size_t>(preset.objectChannel)].trace)
    return fail("オブジェクトタイプが正しくありません");
  preset.builtIn = false;
  for (Preset& p : presets_) {
    if (p.name != preset.name) continue;
    if (p.builtIn) return fail("はじめからあるプリセットは書き換えられません（複製して別の名前で作ってください）");
    p = std::move(preset);
    return true;
  }
  presets_.push_back(std::move(preset));
  return true;
}

bool Settings::removePreset(std::string_view name) {
  for (auto it = presets_.begin(); it != presets_.end(); ++it) {
    if (it->name != name) continue;
    if (it->builtIn) return false;
    presets_.erase(it);
    return true;
  }
  return false;
}

std::string responsesToText(const Responses& r, const Settings& settings) {
  // the answer most channels have becomes "*", the others are listed
  const std::size_t count = settings.channels().size();
  int votes[3] = {0, 0, 0};
  for (std::size_t i = 0; i < count; ++i) ++votes[static_cast<int>(r[i])];
  Response common = Response::Block;
  if (votes[0] >= votes[1] && votes[0] >= votes[2]) common = Response::Ignore;
  else if (votes[1] >= votes[2]) common = Response::Overlap;
  std::string out = std::string("*:") + responseLetter(common);
  for (std::size_t i = 0; i < count; ++i) {
    if (r[i] == common) continue;
    out += "," + settings.channels()[i].name + ":" + responseLetter(r[i]);
  }
  return out;
}

Responses responsesFromText(std::string_view text, const Settings& settings) {
  Responses out = allResponses(Response::Block);
  std::size_t start = 0;
  std::vector<std::pair<int, Response>> named;
  while (start <= text.size()) {
    const std::size_t comma = text.find(',', start);
    const std::string_view part = text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    const std::size_t colon = part.find(':');
    if (colon != std::string_view::npos) {
      const std::string name = trim(part.substr(0, colon));
      const std::string value = trim(part.substr(colon + 1));
      Response r = Response::Block;
      if (!value.empty() && responseFromLetter(value[0], r)) {
        if (name == "*") {
          out = allResponses(r);
        } else if (const int index = settings.channelIndex(name); index >= 0) {
          named.emplace_back(index, r);
        }
      }
    }
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
  for (const auto& [index, r] : named) out[static_cast<std::size_t>(index)] = r;
  return out;
}

std::string Settings::toJson() const {
  json j;
  j["format"] = "devibe-collision";
  j["version"] = 1;
  json channels = json::array();
  for (std::size_t i = static_cast<std::size_t>(kFirstCustomChannel); i < channels_.size(); ++i) {
    const ChannelInfo& c = channels_[i];
    channels.push_back({{"name", c.name}, {"label", c.labelJa}, {"trace", c.trace}, {"default", responseName(c.defaultResponse)}});
  }
  j["channels"] = std::move(channels);
  json presets = json::array();
  for (const Preset& p : presets_) {
    if (p.builtIn) continue;
    presets.push_back({{"name", p.name},
                       {"description", p.description},
                       {"enabled", enabledName(p.enabled)},
                       {"objectType", channels_[static_cast<std::size_t>(p.objectChannel)].name},
                       {"responses", responsesToText(p.responses, *this)}});
  }
  j["presets"] = std::move(presets);
  return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool Settings::fromJson(const std::string& text, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  const json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("JSON として読めません");
  if (j.value("format", "") != "devibe-collision") return fail("コリジョン設定のファイルではありません");
  Settings fresh;
  try {
    if (j.contains("channels") && j["channels"].is_array()) {
      for (const json& c : j["channels"]) {
        ChannelInfo info;
        info.name = c.value("name", "");
        info.labelJa = c.value("label", "");
        info.trace = c.value("trace", false);
        const std::string def = c.value("default", "Block");
        info.defaultResponse = def == "Ignore" ? Response::Ignore : def == "Overlap" ? Response::Overlap : Response::Block;
        std::string why;
        if (!fresh.addChannel(info, &why)) return fail("チャンネル「" + info.name + "」: " + why);
      }
    }
    if (j.contains("presets") && j["presets"].is_array()) {
      for (const json& p : j["presets"]) {
        Preset preset;
        preset.name = p.value("name", "");
        preset.description = p.value("description", "");
        const std::string enabled = p.value("enabled", "QueryAndPhysics");
        preset.enabled = enabled == "NoCollision"   ? Enabled::NoCollision
                         : enabled == "QueryOnly"   ? Enabled::QueryOnly
                         : enabled == "PhysicsOnly" ? Enabled::PhysicsOnly
                                                    : Enabled::QueryAndPhysics;
        const int channel = fresh.channelIndex(p.value("objectType", "WorldDynamic"));
        preset.objectChannel = channel >= 0 ? channel : static_cast<int>(WorldDynamic);
        preset.responses = responsesFromText(p.value("responses", "*:B"), fresh);
        std::string why;
        if (!fresh.setPreset(preset, &why)) return fail("プリセット「" + preset.name + "」: " + why);
      }
    }
  } catch (const json::exception& e) {
    return fail(std::string("値の種類が正しくありません: ") + e.what());
  }
  *this = std::move(fresh);
  return true;
}

bool Settings::loadFile(const std::filesystem::path& file, std::string* error) {
  std::ifstream f(file, std::ios::binary);
  if (!f) {
    *this = Settings{};  // no file: only the built-in ones
    return true;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return fromJson(ss.str(), error);
}

bool Settings::saveFile(const std::filesystem::path& file, std::string* error) const {
  std::error_code ec;
  if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
  std::filesystem::path tmp = file;
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) {
      if (error) *error = "ファイルを書けません";
      return false;
    }
    f << toJson();
  }
  std::filesystem::rename(tmp, file, ec);
  if (ec) {
    if (error) *error = "保存に失敗しました: " + ec.message();
    return false;
  }
  return true;
}

}  // namespace devibe::collision
