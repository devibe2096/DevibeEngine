// CSV object lists, parameter JSON, colors and file helpers for interchange.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/interchange/interchange.h"

namespace devibe::interchange {
namespace {

using nlohmann::json;
using scene::ObjectData;

std::filesystem::path toPath(const std::string& utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

// Shortest text that reads back to the same float ("1.5", not "1.500000").
std::string num(float v) {
  if (v == 0.0f) return "0";
  char buf[32];
  for (int precision = 6; precision <= 9; ++precision) {
    std::snprintf(buf, sizeof(buf), "%.*g", precision, static_cast<double>(v));
    if (std::strtof(buf, nullptr) == v) break;
  }
  return buf;
}

std::vector<std::string> splitCsvLine(const std::string& line) {
  std::vector<std::string> cells;
  std::string cell;
  bool quoted = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quoted) {
      if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
        cell += '"';
        ++i;
      } else if (c == '"') {
        quoted = false;
      } else {
        cell += c;
      }
    } else if (c == '"') {
      quoted = true;
    } else if (c == ',' || c == ';' || c == '\t') {
      cells.push_back(cell);
      cell.clear();
    } else {
      cell += c;
    }
  }
  cells.push_back(cell);
  for (auto& s : cells) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  }
  return cells;
}

bool parseFloat(const std::string& s, float& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  const float v = std::strtof(s.c_str(), &end);
  if (end != s.c_str() + s.size() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

template <class T>
void readValue(const json& j, const char* key, T& out) {
  if (j.is_object() && j.contains(key) && !j.at(key).is_null()) out = j.at(key).get<T>();
}

}  // namespace

// ---- colors ----

std::string colorToHex(const glm::vec4& c) {
  auto byte = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02X%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b), byte(c.a));
  return buf;
}

bool colorFromHex(const std::string& text, glm::vec4& out) {
  std::string h = text;
  if (!h.empty() && h[0] == '#') h.erase(0, 1);
  for (char c : h) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  }
  if (h.size() == 3) h = {h[0], h[0], h[1], h[1], h[2], h[2]};
  if (h.size() == 6) h += "FF";
  if (h.size() != 8) return false;
  for (int i = 0; i < 4; ++i) out[i] = std::stoi(h.substr(i * 2, 2), nullptr, 16) / 255.0f;
  return true;
}

// ---- CSV ----

static const char* kCsvHeader = "kind,x,y,z,yaw_deg,scale_x,scale_y,scale_z,color";

std::string objectsToCsv(const std::vector<ObjectData>& objects) {
  std::string out = std::string(kCsvHeader) + "\n";
  for (const ObjectData& o : objects) {
    out += scene::prefabInfo(o.kind).id;
    for (float v : {o.position.x, o.position.y, o.position.z, o.yawDeg, o.scale.x, o.scale.y, o.scale.z}) {
      out += ',' + num(v);
    }
    out += ',' + colorToHex(o.color) + "\n";
  }
  return out;
}

bool objectsFromCsv(const std::string& textIn, std::vector<ObjectData>& out, std::string* error, int* skipped) {
  auto fail = [&](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };
  if (skipped) *skipped = 0;
  std::string text = textIn;
  if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // Excel's UTF-8 mark
  std::istringstream in(text);
  std::string line;
  // Header: column names in any order. Missing columns keep the part's defaults.
  std::vector<std::string> header;
  while (std::getline(in, line)) {
    if (line.find_first_not_of(" \r\t") == std::string::npos) continue;
    header = splitCsvLine(line);
    break;
  }
  auto column = [&](const char* name) -> int {
    for (std::size_t i = 0; i < header.size(); ++i) {
      if (header[i] == name) return static_cast<int>(i);
    }
    return -1;
  };
  const int cKind = column("kind");
  if (cKind < 0) return fail("CSV の1行目に kind の列がありません（例: " + std::string(kCsvHeader) + "）。");
  const int cols[7] = {column("x"),       column("y"),       column("z"),      column("yaw_deg"),
                       column("scale_x"), column("scale_y"), column("scale_z")};
  const int cColor = column("color");

  std::vector<ObjectData> result;
  int lineNo = 1, skippedCount = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.find_first_not_of(" \r\t") == std::string::npos) continue;
    const auto cells = splitCsvLine(line);
    auto cell = [&](int c) -> std::string { return c >= 0 && c < static_cast<int>(cells.size()) ? cells[c] : ""; };
    const auto kind = scene::prefabFromId(cell(cKind));
    if (!kind) {
      ++skippedCount;
      continue;
    }
    ObjectData o = scene::makeDefaultObject(*kind);
    float* targets[7] = {&o.position.x, &o.position.y, &o.position.z, &o.yawDeg, &o.scale.x, &o.scale.y, &o.scale.z};
    for (int i = 0; i < 7; ++i) {
      const std::string s = cell(cols[i]);
      if (s.empty()) continue;
      if (!parseFloat(s, *targets[i])) {
        return fail(std::to_string(lineNo) + " 行目の " + header[cols[i]] + " が数字ではありません: " + s);
      }
    }
    const std::string color = cell(cColor);
    if (!color.empty() && !colorFromHex(color, o.color)) {
      return fail(std::to_string(lineNo) + " 行目の color が読めません（#RRGGBB か #RRGGBBAA）: " + color);
    }
    result.push_back(o);
  }
  if (skipped) *skipped = skippedCount;
  out = std::move(result);
  return true;
}

// ---- parameters ----

std::string settingsToJson(const scene::SceneSettings& s) {
  json j;
  j["$schema"] = "https://devibe.local/schemas/parameters.schema.json";
  j["format"] = "devibe-parameters";
  j["version"] = 1;
  j["camera"] = {{"yaw_deg", s.cameraYawDeg},
                 {"pitch_deg", s.cameraPitchDeg},
                 {"distance_m", s.cameraDistance},
                 {"fov_deg", s.cameraFovDeg},
                 {"orthographic", s.cameraOrthographic},
                 {"ortho_height_m", s.cameraOrthoHeight},
                 {"follow_sharpness", s.followSharpness}};
  j["player"] = {{"speed_m_per_s", s.playerSpeed}, {"run_multiplier", s.playerRunMultiplier}};
  j["editor"] = {{"grid_snap", s.gridSnap}, {"grid_size_m", s.gridSize}};
  return j.dump(2);
}

bool settingsFromJson(const std::string& text, scene::SceneSettings& out, std::string* error) {
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) {
    if (error) *error = "数値ファイルが JSON として読めません。";
    return false;
  }
  scene::SceneSettings s = out;
  try {
    const json cam = j.value("camera", json::object());
    readValue(cam, "yaw_deg", s.cameraYawDeg);
    readValue(cam, "pitch_deg", s.cameraPitchDeg);
    readValue(cam, "distance_m", s.cameraDistance);
    readValue(cam, "fov_deg", s.cameraFovDeg);
    readValue(cam, "orthographic", s.cameraOrthographic);
    readValue(cam, "ortho_height_m", s.cameraOrthoHeight);
    readValue(cam, "follow_sharpness", s.followSharpness);
    const json player = j.value("player", json::object());
    readValue(player, "speed_m_per_s", s.playerSpeed);
    readValue(player, "run_multiplier", s.playerRunMultiplier);
    const json editor = j.value("editor", json::object());
    readValue(editor, "grid_snap", s.gridSnap);
    readValue(editor, "grid_size_m", s.gridSize);
  } catch (const json::exception&) {
    if (error) *error = "数値ファイルの中に、数字や true/false でない値があります。";
    return false;
  }
  out = s;
  return true;
}

// ---- files ----

bool writeTextFile(const std::string& path, const std::string& text, std::string* error) {
  namespace fs = std::filesystem;
  const fs::path target = toPath(path);
  std::error_code ec;
  if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
  fs::path temp = target;
  temp += ".tmp";
  {
    std::ofstream f(temp, std::ios::binary);
    if (!f || !(f << text) || !f.flush()) {
      if (error) *error = "書き込めませんでした: " + path;
      return false;
    }
  }
  fs::rename(temp, target, ec);
  if (ec) {
    fs::remove(temp, ec);
    if (error) *error = "保存できませんでした（ほかのアプリが開いているかも）: " + path;
    return false;
  }
  return true;
}

bool readTextFile(const std::string& path, std::string& out, std::string* error) {
  std::ifstream f(toPath(path), std::ios::binary);
  if (!f) {
    if (error) *error = "ファイルを開けません: " + path;
    return false;
  }
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

}  // namespace devibe::interchange
