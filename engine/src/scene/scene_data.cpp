#include "devibe/scene/scene_data.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace devibe::scene {
namespace {

using nlohmann::json;

json vec(glm::vec3 v) { return json::array({v.x, v.y, v.z}); }
json vec(glm::vec4 v) { return json::array({v.x, v.y, v.z, v.w}); }

template <int N>
bool readVec(const json& j, const char* key, glm::vec<N, float>& out) {
  if (!j.contains(key)) return true;  // missing -> keep default
  const json& a = j.at(key);
  if (!a.is_array() || a.size() != N) return false;
  for (int i = 0; i < N; ++i) {
    if (!a[i].is_number()) return false;
    out[i] = a[i].get<float>();
  }
  return true;
}

template <class T>
void readValue(const json& j, const char* key, T& out) {
  if (j.contains(key) && !j.at(key).is_null()) out = j.at(key).get<T>();
}

std::filesystem::path toPath(const std::string& utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

}  // namespace

ObjectData makeDefaultObject(PrefabKind kind, glm::vec3 position) {
  const PrefabInfo& info = prefabInfo(kind);
  ObjectData o;
  o.kind = kind;
  o.position = position;
  o.scale = info.defaultScale;
  o.color = info.defaultColor;
  return o;
}

std::string sceneToJson(const SceneData& scene) {
  const SceneSettings& s = scene.settings;
  json j;
  j["format"] = "devibe-scene";
  j["version"] = kSceneFormatVersion;
  j["settings"] = {
      {"camera",
       {{"yaw", s.cameraYawDeg},
        {"pitch", s.cameraPitchDeg},
        {"distance", s.cameraDistance},
        {"fov", s.cameraFovDeg},
        {"orthographic", s.cameraOrthographic},
        {"orthoHeight", s.cameraOrthoHeight},
        {"followSharpness", s.followSharpness}}},
      {"player", {{"speed", s.playerSpeed}, {"runMultiplier", s.playerRunMultiplier}}},
      {"editor", {{"gridSnap", s.gridSnap}, {"gridSize", s.gridSize}}},
  };
  json objects = json::array();
  for (const ObjectData& o : scene.objects) {
    objects.push_back({{"kind", prefabInfo(o.kind).id},
                       {"position", vec(o.position)},
                       {"yaw", o.yawDeg},
                       {"scale", vec(o.scale)},
                       {"color", vec(o.color)}});
  }
  j["objects"] = std::move(objects);
  return j.dump(2);
}

bool sceneFromJson(const std::string& text, SceneData& out, std::string* error, int* skipped) {
  auto fail = [&](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded()) return fail("JSON として読めません（書き方の誤り）");
  if (!j.is_object() || j.value("format", "") != "devibe-scene")
    return fail("Devibe のシーンファイルではありません");
  if (j.value("version", 0) > kSceneFormatVersion)
    return fail("新しい版のエンジンで保存されたファイルです");

  SceneData result;
  int skippedCount = 0;
  try {
    if (j.contains("settings")) {
      const json& st = j.at("settings");
      SceneSettings& s = result.settings;
      if (st.contains("camera")) {
        const json& c = st.at("camera");
        readValue(c, "yaw", s.cameraYawDeg);
        readValue(c, "pitch", s.cameraPitchDeg);
        readValue(c, "distance", s.cameraDistance);
        readValue(c, "fov", s.cameraFovDeg);
        readValue(c, "orthographic", s.cameraOrthographic);
        readValue(c, "orthoHeight", s.cameraOrthoHeight);
        readValue(c, "followSharpness", s.followSharpness);
      }
      if (st.contains("player")) {
        readValue(st.at("player"), "speed", s.playerSpeed);
        readValue(st.at("player"), "runMultiplier", s.playerRunMultiplier);
      }
      if (st.contains("editor")) {
        readValue(st.at("editor"), "gridSnap", s.gridSnap);
        readValue(st.at("editor"), "gridSize", s.gridSize);
      }
    }
    if (j.contains("objects")) {
      if (!j.at("objects").is_array()) return fail("objects が配列ではありません");
      for (const json& o : j.at("objects")) {
        const auto kind = prefabFromId(o.value("kind", ""));
        if (!kind) {
          ++skippedCount;
          continue;
        }
        ObjectData d = makeDefaultObject(*kind);
        if (!readVec(o, "position", d.position) || !readVec(o, "scale", d.scale) ||
            !readVec(o, "color", d.color)) {
          return fail("物体の数値の形が正しくありません");
        }
        readValue(o, "yaw", d.yawDeg);
        result.objects.push_back(d);
      }
    }
  } catch (const json::exception& e) {
    return fail(std::string("数値の種類が正しくありません: ") + e.what());
  }
  out = std::move(result);
  if (skipped) *skipped = skippedCount;
  return true;
}

bool saveSceneFile(const std::string& path, const SceneData& scene, std::string* error) {
  const std::filesystem::path p = toPath(path);
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  // write to a temp file first, then replace: a crash never leaves a half-written scene
  const std::filesystem::path tmp = p.string() + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) {
      if (error) *error = "ファイルを書けません: " + path;
      return false;
    }
    f << sceneToJson(scene) << '\n';
    if (!f) {
      if (error) *error = "書き込みに失敗しました: " + path;
      return false;
    }
  }
  std::filesystem::rename(tmp, p, ec);
  if (ec) {
    if (error) *error = "保存に失敗しました: " + ec.message();
    return false;
  }
  return true;
}

bool loadSceneFile(const std::string& path, SceneData& out, std::string* error, int* skipped) {
  std::ifstream f(toPath(path), std::ios::binary);
  if (!f) {
    if (error) *error = "ファイルが開けません: " + path;
    return false;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return sceneFromJson(ss.str(), out, error, skipped);
}

void EditHistory::reset(std::vector<ObjectData> current) {
  current_ = std::move(current);
  undo_.clear();
  redo_.clear();
}

void EditHistory::commit(std::vector<ObjectData> current) {
  if (current == current_) return;  // nothing really changed
  undo_.push_back(std::move(current_));
  if (undo_.size() > kMaxSteps) undo_.erase(undo_.begin());
  current_ = std::move(current);
  redo_.clear();
}

const std::vector<ObjectData>& EditHistory::undo() {
  if (!undo_.empty()) {
    redo_.push_back(std::move(current_));
    current_ = std::move(undo_.back());
    undo_.pop_back();
  }
  return current_;
}

const std::vector<ObjectData>& EditHistory::redo() {
  if (!redo_.empty()) {
    undo_.push_back(std::move(current_));
    current_ = std::move(redo_.back());
    redo_.pop_back();
  }
  return current_;
}

}  // namespace devibe::scene
