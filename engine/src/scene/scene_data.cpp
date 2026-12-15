#include "devibe/scene/scene_data.h"

#include <cstdlib>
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


// Post process volume settings ("volume" in a scene file). Missing values keep their defaults.
json volumeToJson(const PostVolume& v) {
  const render::PostProcessSettings& s = v.settings;
  return {{"unbound", v.unbound},
          {"blendDistance", v.blendDistance},
          {"priority", v.priority},
          {"light", {{"sunColor", vec(s.sunColor)}, {"sunIntensity", s.sunIntensity},
                     {"ambientColor", vec(s.ambientColor)}, {"ambientIntensity", s.ambientIntensity}}},
          {"color", {{"exposure", s.exposure}, {"contrast", s.contrast}, {"saturation", s.saturation},
                     {"temperature", s.temperature}, {"filter", vec(s.colorFilter)}}},
          {"bloom", {{"intensity", s.bloomIntensity}, {"threshold", s.bloomThreshold}, {"radius", s.bloomRadius}}},
          {"depthOfField", {{"amount", s.dofAmount}, {"autoFocus", s.autoFocus}, {"focusDistance", s.focusDistance},
                            {"focusRange", s.focusRange}, {"tiltShift", s.tiltShift}}},
          {"vignette", s.vignette},
          {"lens", {{"tonemapper", s.tonemapper == 1 ? "aces" : "none"}, {"chromaticAberration", s.chromaticAberration},
                    {"filmGrain", s.filmGrain}}},
          {"ambientOcclusion", {{"intensity", s.aoIntensity}, {"radius", s.aoRadius}}}};
}

json lightToJson(const Light& l) {
  return {{"color", vec(l.color)}, {"intensity", l.intensity}, {"range", l.range}, {"pitch", l.pitchDeg},
          {"innerAngle", l.innerDeg}, {"outerAngle", l.outerDeg}, {"groundColor", vec(l.groundColor)},
          {"shadows", l.castShadows}, {"shadowStrength", l.shadowStrength}, {"shadowDistance", l.shadowDistance},
          {"shadowSoftness", l.shadowSoftness}};
}

void lightFromJson(const json& j, Light& l) {  // the type comes from the object's kind
  readVec(j, "color", l.color);
  readValue(j, "intensity", l.intensity);
  readValue(j, "range", l.range);
  readValue(j, "pitch", l.pitchDeg);
  readValue(j, "innerAngle", l.innerDeg);
  readValue(j, "outerAngle", l.outerDeg);
  readVec(j, "groundColor", l.groundColor);
  readValue(j, "shadows", l.castShadows);
  readValue(j, "shadowStrength", l.shadowStrength);
  readValue(j, "shadowDistance", l.shadowDistance);
  readValue(j, "shadowSoftness", l.shadowSoftness);
}

void volumeFromJson(const json& j, PostVolume& v) {
  render::PostProcessSettings& s = v.settings;
  readValue(j, "unbound", v.unbound);
  readValue(j, "blendDistance", v.blendDistance);
  readValue(j, "priority", v.priority);
  readValue(j, "vignette", s.vignette);
  if (j.contains("light")) {
    const json& l = j.at("light");
    readVec(l, "sunColor", s.sunColor);
    readValue(l, "sunIntensity", s.sunIntensity);
    readVec(l, "ambientColor", s.ambientColor);
    readValue(l, "ambientIntensity", s.ambientIntensity);
  }
  if (j.contains("color")) {
    const json& c = j.at("color");
    readValue(c, "exposure", s.exposure);
    readValue(c, "contrast", s.contrast);
    readValue(c, "saturation", s.saturation);
    readValue(c, "temperature", s.temperature);
    readVec(c, "filter", s.colorFilter);
  }
  if (j.contains("bloom")) {
    const json& b = j.at("bloom");
    readValue(b, "intensity", s.bloomIntensity);
    readValue(b, "threshold", s.bloomThreshold);
    readValue(b, "radius", s.bloomRadius);
  }
  if (j.contains("depthOfField")) {
    const json& d = j.at("depthOfField");
    readValue(d, "amount", s.dofAmount);
    readValue(d, "autoFocus", s.autoFocus);
    readValue(d, "focusDistance", s.focusDistance);
    readValue(d, "focusRange", s.focusRange);
    readValue(d, "tiltShift", s.tiltShift);
  }
  if (j.contains("lens")) {
    const json& l = j.at("lens");
    if (l.contains("tonemapper") && l.at("tonemapper").is_string()) s.tonemapper = l.at("tonemapper").get<std::string>() == "aces" ? 1 : 0;
    readValue(l, "chromaticAberration", s.chromaticAberration);
    readValue(l, "filmGrain", s.filmGrain);
  }
  if (j.contains("ambientOcclusion")) {
    const json& a = j.at("ambientOcclusion");
    readValue(a, "intensity", s.aoIntensity);
    readValue(a, "radius", s.aoRadius);
  }
}

// "bloom.intensity light.sunColor ..." : every setting of a volume by its place in the JSON.
void volumeKeys(const json& j, const std::string& prefix, std::string& out) {
  for (auto it = j.begin(); it != j.end(); ++it) {
    if (it.value().is_object()) volumeKeys(it.value(), prefix + it.key() + ".", out);
    else out += (out.empty() ? "" : " ") + prefix + it.key();
  }
}

}  // namespace

bool setVolumeValue(PostVolume& v, const std::string& key, const std::vector<std::string>& values, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  json j = volumeToJson(v);
  auto unknown = [&] {
    std::string keys;
    volumeKeys(j, "", keys);
    return fail("その設定はありません: " + key + "（ある設定: " + keys + "）");
  };
  json* at = &j;
  for (std::size_t from = 0;;) {
    const std::size_t dot = key.find('.', from);
    const std::string part = key.substr(from, dot == std::string::npos ? std::string::npos : dot - from);
    if (!at->is_object() || !at->contains(part)) return unknown();
    at = &(*at)[part];
    if (dot == std::string::npos) break;
    from = dot + 1;
  }
  if (at->is_object()) return unknown();
  auto number = [](const std::string& s, float& out) {
    char* end = nullptr;
    out = std::strtof(s.c_str(), &end);
    return end && end != s.c_str() && *end == '\0';
  };
  if (values.empty()) return fail("値がありません: " + key);
  if (at->is_boolean()) {
    *at = values[0] == "true" || values[0] == "on" || values[0] == "1";
  } else if (at->is_string()) {
    *at = values[0];
  } else if (at->is_array()) {
    if (values.size() != at->size()) return fail(key + " は数字 " + std::to_string(at->size()) + " つです");
    for (std::size_t i = 0; i < values.size(); ++i) {
      float f = 0.0f;
      if (!number(values[i], f)) return fail("数字ではありません: " + values[i]);
      (*at)[i] = f;
    }
  } else {
    float f = 0.0f;
    if (!number(values[0], f)) return fail("数字ではありません: " + values[0]);
    if (at->is_number_integer()) *at = static_cast<int>(f);
    else *at = f;
  }
  try {
    volumeFromJson(j, v);
  } catch (const json::exception&) {
    return fail("その値は入れられません: " + key);
  }
  return true;
}

ObjectData makeDefaultObject(PrefabKind kind, glm::vec3 position) {
  const PrefabInfo& info = prefabInfo(kind);
  ObjectData o;
  o.kind = kind;
  o.position = position;
  o.scale = info.defaultScale;
  o.color = info.defaultColor;
  if (info.shape == PrefabShape::Light) {
    o.light = defaultLight(lightTypeOf(kind));
    if (kind == PrefabKind::PointLight || kind == PrefabKind::SpotLight) o.position.y += 2.5f;  // up in the air
    if (kind == PrefabKind::DirectionalLight || kind == PrefabKind::SkyLight) o.position.y += 4.0f;
  }
  return o;
}

std::string volumeToJsonText(const PostVolume& v) { return volumeToJson(v).dump(); }

bool volumeFromJsonText(const std::string& text, PostVolume& v) {
  const json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return false;
  try {
    volumeFromJson(j, v);
  } catch (const json::exception&) {
    return false;
  }
  return true;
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
      json item{{"kind", prefabInfo(o.kind).id},
              {"position", vec(o.position)},
              {"yaw", o.yawDeg},
              {"scale", vec(o.scale)},
              {"color", vec(o.color)}};
    if (prefabInfo(o.kind).shape == PrefabShape::Volume) item["volume"] = volumeToJson(o.volume);
    if (prefabInfo(o.kind).shape == PrefabShape::Light) item["light"] = lightToJson(o.light);
    objects.push_back(std::move(item));
  }
  j["objects"] = std::move(objects);
  if (!scene.nodes.empty()) {
    json tree = json::parse(scene.nodes, nullptr, false);
    if (!tree.is_discarded()) j["nodes"] = std::move(tree);
  }
  return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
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
        if (o.contains("volume") && o.at("volume").is_object()) volumeFromJson(o.at("volume"), d.volume);
        if (o.contains("light") && o.at("light").is_object()) lightFromJson(o.at("light"), d.light);
        result.objects.push_back(d);
      }
    }
    if (j.contains("nodes") && j.at("nodes").is_object()) result.nodes = j.at("nodes").dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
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
  std::filesystem::path tmp = p;  // not p.string(): that breaks on names outside the ANSI code page
  tmp += ".tmp";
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
