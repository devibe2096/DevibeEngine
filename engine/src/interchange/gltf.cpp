// glTF 2.0 export / import of scenes. Spec: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include "devibe/core/image_io.h"
#include "devibe/interchange/interchange.h"
#include "devibe/scene/procedural.h"
#include "devibe/scene/scene_world.h"

namespace devibe::interchange {
namespace {

using nlohmann::json;
using scene::ObjectData;
using scene::PrefabInfo;
using scene::PrefabKind;
using scene::PrefabShape;

constexpr int kFloat = 5126;
constexpr int kUInt32 = 5125;
constexpr int kArrayBuffer = 34962;
constexpr int kElementArrayBuffer = 34963;

// ---- base64 ----

const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::vector<std::uint8_t>& data) {
  std::string out;
  out.reserve((data.size() + 2) / 3 * 4);
  std::size_t i = 0;
  for (; i + 2 < data.size(); i += 3) {
    const std::uint32_t n = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += kB64[(n >> 6) & 63];
    out += kB64[n & 63];
  }
  const std::size_t rest = data.size() - i;
  if (rest == 1) {
    const std::uint32_t n = data[i] << 16;
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += "==";
  } else if (rest == 2) {
    const std::uint32_t n = (data[i] << 16) | (data[i + 1] << 8);
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += kB64[(n >> 6) & 63];
    out += '=';
  }
  return out;
}

bool base64Decode(std::string_view text, std::vector<std::uint8_t>& out) {
  out.clear();
  std::uint32_t acc = 0;
  int bits = 0;
  for (char c : text) {
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '+' || c == '-') v = 62;
    else if (c == '/' || c == '_') v = 63;
    else if (c == '=' || c == '\n' || c == '\r') continue;
    else return false;
    acc = (acc << 6) | static_cast<std::uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xFF));
    }
  }
  return true;
}

// ---- writer ----

class GltfWriter {
 public:
  json root;

  GltfWriter() {
    root["asset"] = {{"version", "2.0"}, {"generator", "Devibe Engine"}};
    for (const char* key : {"buffers", "bufferViews", "accessors", "meshes", "materials", "textures",
                            "images", "samplers", "nodes"}) {
      root[key] = json::array();
    }
  }

  int addNode(json node) {
    root["nodes"].push_back(std::move(node));
    return static_cast<int>(root["nodes"].size()) - 1;
  }

  // A mesh made of one primitive. Meshes are shared between objects with the same shape and material.
  int meshFor(const std::string& key, const scene::MeshData& dataIn, int material, const std::string& name) {
    const std::string cacheKey = key + "#" + std::to_string(material);
    if (auto it = meshes_.find(cacheKey); it != meshes_.end()) return it->second;
    // glTF front faces are counter-clockwise and other engines cull back faces,
    // so turn any triangle whose winding disagrees with its vertex normals.
    scene::MeshData data = dataIn;
    for (std::size_t t = 0; t + 2 < data.indices.size(); t += 3) {
      const auto& a = data.vertices[data.indices[t]];
      const auto& b = data.vertices[data.indices[t + 1]];
      const auto& c = data.vertices[data.indices[t + 2]];
      const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
      if (glm::dot(face, a.normal + b.normal + c.normal) < 0.0f) std::swap(data.indices[t + 1], data.indices[t + 2]);
    }
    glm::vec3 lo{1e30f}, hi{-1e30f};
    std::vector<float> pos, nrm, uv;
    for (const auto& v : data.vertices) {
      lo = glm::min(lo, v.position);
      hi = glm::max(hi, v.position);
      pos.insert(pos.end(), {v.position.x, v.position.y, v.position.z});
      nrm.insert(nrm.end(), {v.normal.x, v.normal.y, v.normal.z});
      uv.insert(uv.end(), {v.uv.x, v.uv.y});
    }
    const int count = static_cast<int>(data.vertices.size());
    json attributes = {
        {"POSITION", accessor(view(pos.data(), pos.size() * 4, kArrayBuffer), kFloat, count, "VEC3",
                              json::array({lo.x, lo.y, lo.z}), json::array({hi.x, hi.y, hi.z}))},
        {"NORMAL", accessor(view(nrm.data(), nrm.size() * 4, kArrayBuffer), kFloat, count, "VEC3")},
        {"TEXCOORD_0", accessor(view(uv.data(), uv.size() * 4, kArrayBuffer), kFloat, count, "VEC2")},
    };
    const int indices = accessor(view(data.indices.data(), data.indices.size() * 4, kElementArrayBuffer),
                                 kUInt32, static_cast<int>(data.indices.size()), "SCALAR");
    json prim = {{"attributes", attributes}, {"indices", indices}, {"mode", 4}};
    if (material >= 0) prim["material"] = material;
    root["meshes"].push_back({{"name", name}, {"primitives", json::array({prim})}});
    const int index = static_cast<int>(root["meshes"].size()) - 1;
    meshes_[cacheKey] = index;
    return index;
  }

  int textureFor(const std::string& key, const scene::Image& image, bool repeat, bool nearest) {
    if (auto it = textures_.find(key); it != textures_.end()) return it->second;
    const auto png = encodePng(image.width, image.height, image.rgba);
    root["images"].push_back({{"name", key}, {"uri", "data:image/png;base64," + base64Encode(png)}});
    const int wrap = repeat ? 10497 : 33071;  // REPEAT : CLAMP_TO_EDGE
    root["samplers"].push_back({{"magFilter", nearest ? 9728 : 9729},
                                {"minFilter", nearest ? 9728 : 9987},
                                {"wrapS", wrap},
                                {"wrapT", wrap}});
    root["textures"].push_back({{"source", static_cast<int>(root["images"].size()) - 1},
                                {"sampler", static_cast<int>(root["samplers"].size()) - 1}});
    const int index = static_cast<int>(root["textures"].size()) - 1;
    textures_[key] = index;
    return index;
  }

  int materialFor(const std::string& key, json material) {
    if (auto it = materials_.find(key); it != materials_.end()) return it->second;
    root["materials"].push_back(std::move(material));
    const int index = static_cast<int>(root["materials"].size()) - 1;
    materials_[key] = index;
    return index;
  }

  std::string finish(json sceneObject) {
    if (!buffer_.empty()) {
      root["buffers"].push_back({{"byteLength", buffer_.size()},
                                 {"uri", "data:application/octet-stream;base64," + base64Encode(buffer_)}});
    }
    root["scenes"] = json::array({std::move(sceneObject)});
    root["scene"] = 0;
    // glTF does not allow empty top-level arrays.
    for (auto it = root.begin(); it != root.end();) {
      if (it->is_array() && it->empty()) it = root.erase(it);
      else ++it;
    }
    return root.dump(1);
  }

  void useExtension(const char* name) {
    auto& used = root["extensionsUsed"];
    if (!used.is_array()) used = json::array();
    if (std::find(used.begin(), used.end(), name) == used.end()) used.push_back(name);
  }

 private:
  std::vector<std::uint8_t> buffer_;
  std::map<std::string, int> meshes_, textures_, materials_;

  int view(const void* data, std::size_t bytes, int target) {
    while (buffer_.size() % 4) buffer_.push_back(0);
    const std::size_t offset = buffer_.size();
    buffer_.resize(offset + bytes);
    if (bytes) std::memcpy(buffer_.data() + offset, data, bytes);
    root["bufferViews"].push_back(
        {{"buffer", 0}, {"byteOffset", offset}, {"byteLength", bytes}, {"target", target}});
    return static_cast<int>(root["bufferViews"].size()) - 1;
  }

  int accessor(int bufferView, int componentType, int count, const char* type, json min = nullptr,
               json max = nullptr) {
    json a = {{"bufferView", bufferView}, {"componentType", componentType}, {"count", count}, {"type", type}};
    if (!min.is_null()) a["min"] = std::move(min);
    if (!max.is_null()) a["max"] = std::move(max);
    root["accessors"].push_back(std::move(a));
    return static_cast<int>(root["accessors"].size()) - 1;
  }
};

json vec(glm::vec3 v) { return json::array({v.x, v.y, v.z}); }
json vec(glm::vec4 v) { return json::array({v.x, v.y, v.z, v.w}); }

scene::MeshData meshForShape(PrefabShape shape) {
  switch (shape) {
    case PrefabShape::Box:
    case PrefabShape::Volume: return scene::makeCubeMesh();
    case PrefabShape::Light: return scene::makeSphereMesh();
    case PrefabShape::Ramp: return scene::makeRampMesh();
    case PrefabShape::Cylinder: return scene::makeCylinderMesh();
    case PrefabShape::Sphere: return scene::makeSphereMesh();
    case PrefabShape::Cone: return scene::makeConeMesh();
    case PrefabShape::Billboard: return scene::makeBillboardQuad();
  }
  return scene::makeCubeMesh();
}

const char* shapeName(PrefabShape shape) {
  switch (shape) {
    case PrefabShape::Box: return "box";
    case PrefabShape::Volume: return "volume";
    case PrefabShape::Light: return "light";
    case PrefabShape::Ramp: return "ramp";
    case PrefabShape::Cylinder: return "cylinder";
    case PrefabShape::Sphere: return "sphere";
    case PrefabShape::Cone: return "cone";
    case PrefabShape::Billboard: return "billboard";
  }
  return "box";
}

json objectExtras(const ObjectData& o) {
  const PrefabInfo& info = scene::prefabInfo(o.kind);
  json d = {{"kind", info.id},
            {"yaw", o.yawDeg},
            {"scale", vec(o.scale)},
            {"color", vec(o.color)},
            {"shape", shapeName(info.shape)}};
  if (info.shape == PrefabShape::Billboard) {
    d["billboard"] = true;  // in Devibe it always turns to face the camera
    d["billboardSize"] = json::array({info.billboardSize.x, info.billboardSize.y});
  }
  return {{"devibe", d}};
}

int addObjectNode(GltfWriter& w, const ObjectData& o, const std::string& name, bool atOrigin) {
  const PrefabInfo& info = scene::prefabInfo(o.kind);
  json node = {{"name", name}};
  int material;
  if (info.shape == PrefabShape::Billboard) {
    const bool tree = o.kind == PrefabKind::Tree;
    const int texture = tree ? w.textureFor("paper_tree", scene::makePaperTreeImage(), false, false)
                             : w.textureFor("paper_character", scene::makePaperCharacterImage(), false, false);
    w.useExtension("KHR_materials_unlit");
    material = w.materialFor(
        std::string(tree ? "paper_tree" : "paper_character") + colorToHex(o.color),
        {{"name", std::string(tree ? "PaperTree" : "PaperCharacter")},
         {"pbrMetallicRoughness",
          {{"baseColorTexture", {{"index", texture}}}, {"baseColorFactor", vec(o.color)}, {"metallicFactor", 0.0}}},
         {"alphaMode", "MASK"},
         {"alphaCutoff", 0.5},
         {"doubleSided", true},
         {"extensions", {{"KHR_materials_unlit", json::object()}}}});
    node["scale"] = vec(glm::vec3{info.billboardSize.x * o.scale.x, info.billboardSize.y * o.scale.y, o.scale.z});
  } else {
    material = w.materialFor("solid" + colorToHex(o.color),
                             {{"name", "Prototype " + colorToHex(o.color)},
                              {"pbrMetallicRoughness",
                               {{"baseColorFactor", vec(o.color)}, {"metallicFactor", 0.0}, {"roughnessFactor", 0.85}}},
                              {"alphaMode", o.color.a < 0.999f ? "BLEND" : "OPAQUE"}});
    node["scale"] = vec(o.scale);
  }
  node["mesh"] = w.meshFor(shapeName(info.shape), meshForShape(info.shape), material, shapeName(info.shape));
  if (!atOrigin) node["translation"] = vec(o.position);
  if (o.yawDeg != 0.0f) {
    const float h = glm::radians(o.yawDeg) * 0.5f;
    node["rotation"] = json::array({0.0f, std::sin(h), 0.0f, std::cos(h)});
  }
  node["extras"] = objectExtras(o);
  return w.addNode(std::move(node));
}

int addGroundNode(GltfWriter& w) {
  scene::MeshData ground = scene::makeGroundQuad();
  for (auto& v : ground.vertices) v.uv *= scene::kWorldHalfExtent;  // one picture = 2 m, like in the editor
  const int texture = w.textureFor("ground_checker", scene::makeCheckerImage(), true, true);
  const int material =
      w.materialFor("ground", {{"name", "Ground"},
                               {"pbrMetallicRoughness",
                                {{"baseColorTexture", {{"index", texture}}}, {"metallicFactor", 0.0},
                                 {"roughnessFactor", 1.0}}}});
  const float size = scene::kWorldHalfExtent * 2.0f;
  return w.addNode({{"name", "Ground"},
                    {"mesh", w.meshFor("ground", ground, material, "ground")},
                    {"scale", json::array({size, 1.0f, size})},
                    {"extras", {{"devibe", {{"kind", "ground"}, {"halfExtent", scene::kWorldHalfExtent}}}}}});
}

json settingsJson(const scene::SceneSettings& s) { return json::parse(settingsToJson(s)); }

// ---- reading ----

glm::mat4 nodeMatrix(const json& node) {
  if (node.contains("matrix") && node["matrix"].is_array() && node["matrix"].size() == 16) {
    glm::mat4 m{1.0f};
    for (int i = 0; i < 16; ++i) m[i / 4][i % 4] = node["matrix"][i].get<float>();  // column-major
    return m;
  }
  glm::vec3 t{0.0f}, s{1.0f};
  glm::vec4 q{0, 0, 0, 1};
  auto read = [&](const char* key, auto& out, int n) {
    if (node.contains(key) && node[key].is_array() && static_cast<int>(node[key].size()) == n) {
      for (int i = 0; i < n; ++i) out[i] = node[key][i].template get<float>();
    }
  };
  read("translation", t, 3);
  read("scale", s, 3);
  read("rotation", q, 4);
  // quaternion (x,y,z,w) -> matrix
  const float x = q.x, y = q.y, z = q.z, w = q.w;
  glm::mat4 r{1.0f};
  r[0] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0};
  r[1] = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0};
  r[2] = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0};
  return glm::translate(glm::mat4{1.0f}, t) * r * glm::scale(glm::mat4{1.0f}, s);
}

template <int N>
bool readVecJson(const json& j, const char* key, glm::vec<N, float>& out) {
  if (!j.contains(key) || !j[key].is_array() || j[key].size() != N) return false;
  for (int i = 0; i < N; ++i) {
    if (!j[key][i].is_number()) return false;
    out[i] = j[key][i].get<float>();
  }
  return true;
}

}  // namespace

std::string sceneToGltf(const scene::SceneData& sceneData, const GltfOptions& options) {
  GltfWriter w;
  json rootNodes = json::array();
  if (options.includeGround) rootNodes.push_back(addGroundNode(w));
  std::map<PrefabKind, int> counters;
  for (const ObjectData& o : sceneData.objects) {
    const PrefabInfo& info = scene::prefabInfo(o.kind);
    const std::string name = std::string(info.id) + "_" + std::to_string(++counters[o.kind]);
    rootNodes.push_back(addObjectNode(w, o, name, false));
  }
  json sceneObject = {{"name", options.sceneName}, {"nodes", rootNodes}};
  json devibe = {{"format", "devibe-scene"}, {"version", scene::kSceneFormatVersion}};
  if (options.includeSettings) devibe["settings"] = settingsJson(sceneData.settings);
  sceneObject["extras"] = {{"devibe", devibe}};
  return w.finish(std::move(sceneObject));
}

std::string objectToGltf(const ObjectData& object) {
  GltfWriter w;
  const int node = addObjectNode(w, object, scene::prefabInfo(object.kind).id, true);
  return w.finish({{"name", scene::prefabInfo(object.kind).labelEn}, {"nodes", json::array({node})}});
}

namespace {
bool sceneFromGltfImpl(const std::string& text, scene::SceneData& out, std::string* error, int* skipped);
}

bool sceneFromGltf(const std::string& text, scene::SceneData& out, std::string* error, int* skipped) {
  try {
    return sceneFromGltfImpl(text, out, error, skipped);
  } catch (const nlohmann::json::exception&) {
    if (error) *error = "glTF の中に、形式どおりでない値があります（数字の場所に文字など）。";
    return false;
  }
}

namespace {
bool sceneFromGltfImpl(const std::string& text, scene::SceneData& out, std::string* error, int* skipped) {
  auto fail = [&](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };
  if (skipped) *skipped = 0;
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("glTF の文字が壊れているか、JSON ではありません（.glb は未対応です）。");
  if (!j.contains("asset") || j["asset"].value("version", "") != "2.0") return fail("glTF 2.0 のファイルではありません。");
  const json& nodes = j.contains("nodes") ? j["nodes"] : json::array();
  const json& materials = j.contains("materials") ? j["materials"] : json::array();

  scene::SceneData result;
  result.settings = out.settings;
  std::vector<int> roots;
  int sceneIndex = j.value("scene", 0);
  if (j.contains("scenes") && j["scenes"].is_array() && sceneIndex < static_cast<int>(j["scenes"].size())) {
    const json& s = j["scenes"][sceneIndex];
    for (const auto& n : s.value("nodes", json::array())) roots.push_back(n.get<int>());
    if (s.contains("extras") && s["extras"].contains("devibe") && s["extras"]["devibe"].contains("settings")) {
      std::string ignored;
      settingsFromJson(s["extras"]["devibe"]["settings"].dump(), result.settings, &ignored);
    }
  } else {
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i) roots.push_back(i);
  }

  int skippedCount = 0;
  std::vector<int> visiting;
  auto visit = [&](auto&& self, int index, const glm::mat4& parent) -> void {
    if (index < 0 || index >= static_cast<int>(nodes.size())) return;
    if (std::find(visiting.begin(), visiting.end(), index) != visiting.end()) return;  // broken file loop
    visiting.push_back(index);
    const json& node = nodes[index];
    const glm::mat4 m = parent * nodeMatrix(node);
    const json* d = nullptr;
    if (node.contains("extras") && node["extras"].is_object() && node["extras"].contains("devibe")) {
      d = &node["extras"]["devibe"];
    }
    if (d && d->is_object() && d->contains("kind") && (*d)["kind"].is_string()) {
      const std::string kind = (*d)["kind"].get<std::string>();
      if (kind == "ground") {
        // the editor's ground is not a placed object
      } else if (auto pk = scene::prefabFromId(kind)) {
        const PrefabInfo& info = scene::prefabInfo(*pk);
        ObjectData o = scene::makeDefaultObject(*pk);
        o.position = glm::vec3(m[3]);
        glm::vec3 s{glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2]))};
        o.yawDeg = glm::degrees(std::atan2(-m[0][2], m[0][0]));
        if (std::abs(o.yawDeg) < 1e-4f) o.yawDeg = 0.0f;
        if (info.shape == PrefabShape::Billboard) {
          s.x /= info.billboardSize.x;
          s.y /= info.billboardSize.y;
        }
        o.scale = s;
        if (!readVecJson(*d, "color", o.color) && node.contains("mesh")) {
          // no Devibe color: take the material's base color
          const json& meshes = j.value("meshes", json::array());
          const int mi = node["mesh"].get<int>();
          if (mi >= 0 && mi < static_cast<int>(meshes.size())) {
            const json& prims = meshes[mi].value("primitives", json::array());
            if (!prims.empty() && prims[0].contains("material")) {
              const int mat = prims[0]["material"].get<int>();
              if (mat >= 0 && mat < static_cast<int>(materials.size())) {
                readVecJson(materials[mat].value("pbrMetallicRoughness", json::object()), "baseColorFactor",
                            o.color);
              }
            }
          }
        }
        // round away float noise from the matrix math
        auto tidy = [](float v) { return std::round(v * 1e5f) / 1e5f; };
        for (int i = 0; i < 3; ++i) {
          o.position[i] = tidy(o.position[i]);
          o.scale[i] = tidy(o.scale[i]);
        }
        o.yawDeg = tidy(o.yawDeg);
        result.objects.push_back(o);
      } else {
        ++skippedCount;
      }
    } else if (node.contains("mesh")) {
      ++skippedCount;  // a mesh we do not know how to turn into a Devibe object
    }
    for (const auto& child : node.value("children", json::array())) self(self, child.get<int>(), m);
    visiting.pop_back();
  };
  for (int r : roots) visit(visit, r, glm::mat4{1.0f});

  if (skipped) *skipped = skippedCount;
  out = std::move(result);
  return true;
}
}  // namespace

}  // namespace devibe::interchange
