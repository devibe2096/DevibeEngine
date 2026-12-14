// Handing data to other engines: glTF / CSV / parameter JSON, and reading them back.
#include <nlohmann/json.hpp>

#include "devibe/interchange/interchange.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::scene;
using namespace devibe::interchange;

namespace {

SceneData sampleScene() {
  SceneData s;
  s.settings.playerSpeed = 7.25f;
  s.settings.cameraPitchDeg = 33.0f;
  s.objects.push_back(makeDefaultObject(PrefabKind::Player, {0, 0, 2}));
  ObjectData cube = makeDefaultObject(PrefabKind::Cube, {1.5f, 0, -2});
  cube.yawDeg = 90.0f;
  cube.scale = {2, 1, 1.5f};
  cube.color = {0.2f, 0.4f, 0.8f, 1.0f};
  s.objects.push_back(cube);
  ObjectData ramp = makeDefaultObject(PrefabKind::Ramp, {-3, 1, 0});
  ramp.yawDeg = -45.0f;
  s.objects.push_back(ramp);
  ObjectData tree = makeDefaultObject(PrefabKind::Tree, {4, 0, 4});
  tree.scale = {1.5f, 2.0f, 1.0f};
  s.objects.push_back(tree);
  s.objects.push_back(makeDefaultObject(PrefabKind::Sphere, {0, 0, -5}));
  return s;
}

bool near(const ObjectData& a, const ObjectData& b) {
  auto close = [](float x, float y) { return std::abs(x - y) < 1e-3f; };
  for (int i = 0; i < 3; ++i) {
    if (!close(a.position[i], b.position[i]) || !close(a.scale[i], b.scale[i])) return false;
  }
  for (int i = 0; i < 4; ++i) {
    if (std::abs(a.color[i] - b.color[i]) > 0.003f) return false;
  }
  return a.kind == b.kind && close(a.yawDeg, b.yawDeg);
}

}  // namespace

TEST_CASE(gltf_is_valid_looking_gltf2) {
  const auto text = sceneToGltf(sampleScene());
  const auto j = nlohmann::json::parse(text, nullptr, false);
  CHECK(!j.is_discarded());
  CHECK(j["asset"]["version"] == "2.0");
  CHECK(j["scenes"][0]["nodes"].size() == 6);  // ground + 5 objects
  CHECK(j["buffers"].size() == 1);
  // every accessor points inside its buffer view; POSITION has min/max (required by the spec)
  const std::size_t bufferLength = j["buffers"][0]["byteLength"].get<std::size_t>();
  for (const auto& v : j["bufferViews"]) {
    CHECK(v["byteOffset"].get<std::size_t>() % 4 == 0);
    CHECK(v["byteOffset"].get<std::size_t>() + v["byteLength"].get<std::size_t>() <= bufferLength);
  }
  for (const auto& m : j["meshes"]) {
    const int pos = m["primitives"][0]["attributes"]["POSITION"].get<int>();
    CHECK(j["accessors"][pos].contains("min") && j["accessors"][pos].contains("max"));
  }
  // same shape + same color shares one mesh: player uses the paper character picture
  CHECK(j["images"].size() == 3);  // ground, character, tree
  CHECK(text.find("\"kind\": \"cube\"") != std::string::npos);
  for (const auto& [key, value] : j.items()) CHECK(!(value.is_array() && value.empty()));
}

TEST_CASE(gltf_round_trip) {
  const SceneData original = sampleScene();
  SceneData back;
  std::string error;
  int skipped = -1;
  CHECK(sceneFromGltf(sceneToGltf(original), back, &error, &skipped));
  CHECK(error.empty());
  CHECK(skipped == 0);
  CHECK(back.objects.size() == original.objects.size());
  if (back.objects.size() == original.objects.size()) {
    for (std::size_t i = 0; i < back.objects.size(); ++i) CHECK(near(back.objects[i], original.objects[i]));
  }
  CHECK(back.settings == original.settings);
}

TEST_CASE(gltf_keeps_moves_made_in_another_tool) {
  // Simulate another tool moving the cube node and wrapping everything in a parent node.
  auto j = nlohmann::json::parse(sceneToGltf(sampleScene()));
  for (auto& n : j["nodes"]) {
    if (n.contains("extras") && n["extras"]["devibe"]["kind"] == "cube") n["translation"] = {5.0, 0.5, 6.0};
  }
  nlohmann::json parent = {{"name", "Root"}, {"translation", {10.0, 0.0, 0.0}}, {"children", j["scenes"][0]["nodes"]}};
  j["nodes"].push_back(parent);
  j["scenes"][0]["nodes"] = {static_cast<int>(j["nodes"].size()) - 1};
  // plus a node from somewhere else that we cannot use
  j["nodes"].push_back({{"name", "Lamp"}, {"mesh", 0}});
  j["scenes"][0]["nodes"].push_back(static_cast<int>(j["nodes"].size()) - 1);
  SceneData back;
  int skipped = 0;
  CHECK(sceneFromGltf(j.dump(), back, nullptr, &skipped));
  CHECK(skipped == 1);
  bool found = false;
  for (const auto& o : back.objects) {
    if (o.kind == PrefabKind::Cube) {
      found = true;
      CHECK_NEAR(o.position.x, 15.0f, 1e-4f);
      CHECK_NEAR(o.position.y, 0.5f, 1e-4f);
      CHECK_NEAR(o.yawDeg, 90.0f, 1e-3f);
    }
  }
  CHECK(found);
}

TEST_CASE(gltf_rejects_bad_files_politely) {
  SceneData back;
  std::string error;
  CHECK(!sceneFromGltf("not json", back, &error));
  CHECK(!error.empty());
  CHECK(!sceneFromGltf("{\"asset\":{\"version\":\"1.0\"}}", back, &error));
  CHECK(!sceneFromGltf("{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"translation\":[\"a\",\"b\",\"c\"],\"extras\":{\"devibe\":{\"kind\":\"cube\"}}}]}", back, &error));
}

TEST_CASE(single_part_gltf_sits_at_origin) {
  const auto j = nlohmann::json::parse(objectToGltf(makeDefaultObject(PrefabKind::Cone, {3, 3, 3})));
  CHECK(j["nodes"].size() == 1);
  CHECK(!j["nodes"][0].contains("translation"));
}

TEST_CASE(csv_round_trip) {
  const SceneData original = sampleScene();
  const std::string csv = objectsToCsv(original.objects);
  CHECK(csv.rfind("kind,x,y,z,yaw_deg,scale_x,scale_y,scale_z,color\n", 0) == 0);
  CHECK(csv.find("cube,1.5,0,-2,90,2,1,1.5,#3366CCFF") != std::string::npos);
  std::vector<ObjectData> back;
  std::string error;
  CHECK(objectsFromCsv(csv, back, &error));
  CHECK(back.size() == original.objects.size());
  if (back.size() == original.objects.size()) {
    for (std::size_t i = 0; i < back.size(); ++i) CHECK(near(back[i], original.objects[i]));
  }
}

TEST_CASE(csv_from_a_spreadsheet) {
  // Excel style: UTF-8 mark, CRLF, columns in another order, some missing, an unknown kind.
  const std::string csv =
      "\xEF\xBB\xBF" "x,z,kind,color\r\n"
      "1,2,cube,#F00\r\n"
      "\r\n"
      "3,4,lamp,\r\n"
      "5,6,tree,\r\n";
  std::vector<ObjectData> back;
  int skipped = 0;
  CHECK(objectsFromCsv(csv, back, nullptr, &skipped));
  CHECK(skipped == 1);
  CHECK(back.size() == 2);
  if (back.size() == 2) {
    CHECK(back[0].kind == PrefabKind::Cube && back[0].position == glm::vec3(1, 0, 2));
    CHECK(back[0].color == glm::vec4(1, 0, 0, 1));
    CHECK(back[1].kind == PrefabKind::Tree && back[1].scale == prefabInfo(PrefabKind::Tree).defaultScale);
  }
  std::string error;
  CHECK(!objectsFromCsv("x,y\n1,2\n", back, &error));
  CHECK(!objectsFromCsv("kind,x\ncube,abc\n", back, &error));
  CHECK(error.find("2 行目") != std::string::npos);
}

TEST_CASE(parameters_round_trip) {
  SceneSettings s;
  s.playerSpeed = 3.5f;
  s.cameraOrthographic = true;
  s.gridSize = 0.25f;
  SceneSettings back;
  std::string error;
  CHECK(settingsFromJson(settingsToJson(s), back, &error));
  CHECK(back == s);
  // a file with only some numbers changes only those
  SceneSettings partial;
  CHECK(settingsFromJson("{\"player\":{\"speed_m_per_s\":9}}", partial, &error));
  CHECK(partial.playerSpeed == 9.0f && partial.cameraDistance == SceneSettings{}.cameraDistance);
  CHECK(!settingsFromJson("{\"player\":{\"speed_m_per_s\":\"fast\"}}", partial, &error));
}

TEST_CASE(colors_as_hex) {
  CHECK(colorToHex({1, 0.5f, 0, 1}) == "#FF8000FF");
  glm::vec4 c{};
  CHECK(colorFromHex("#336699", c) && std::abs(c.g - 0.4f) < 1e-6f && c.a == 1.0f);
  CHECK(!colorFromHex("#12345", c));
  CHECK(!colorFromHex("zzz", c));
}

TEST_CASE(gltf_triangles_face_outward) {
  // Other engines hide the back side of triangles, so every triangle must wind counter-clockwise
  // when seen from the side its normals point to.
  for (const auto& info : allPrefabs()) {
    const auto j = nlohmann::json::parse(objectToGltf(makeDefaultObject(info.kind)));
    std::vector<std::uint8_t> bytes;
    const std::string uri = j["buffers"][0]["uri"];
    // decode through a round trip: import is not needed, read the arrays directly
    const std::string b64 = uri.substr(uri.find(',') + 1);
    static const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::uint32_t acc = 0;
    int bits = 0;
    for (char ch : b64) {
      if (ch == '=') break;
      acc = (acc << 6) | static_cast<std::uint32_t>(chars.find(ch));
      bits += 6;
      if (bits >= 8) {
        bits -= 8;
        bytes.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xFF));
      }
    }
    const auto& prim = j["meshes"][0]["primitives"][0];
    auto viewOf = [&](int accessor) {
      const auto& v = j["bufferViews"][j["accessors"][accessor]["bufferView"].get<int>()];
      return bytes.data() + v["byteOffset"].get<std::size_t>();
    };
    const float* pos = reinterpret_cast<const float*>(viewOf(prim["attributes"]["POSITION"]));
    const float* nrm = reinterpret_cast<const float*>(viewOf(prim["attributes"]["NORMAL"]));
    const std::uint32_t* idx = reinterpret_cast<const std::uint32_t*>(viewOf(prim["indices"]));
    const int count = j["accessors"][prim["indices"].get<int>()]["count"];
    int wrong = 0;
    for (int t = 0; t + 2 < count; t += 3) {
      auto P = [&](int k) { return glm::vec3(pos[idx[t + k] * 3], pos[idx[t + k] * 3 + 1], pos[idx[t + k] * 3 + 2]); };
      auto N = [&](int k) { return glm::vec3(nrm[idx[t + k] * 3], nrm[idx[t + k] * 3 + 1], nrm[idx[t + k] * 3 + 2]); };
      if (glm::dot(glm::cross(P(1) - P(0), P(2) - P(0)), N(0) + N(1) + N(2)) < 0.0f) ++wrong;
    }
    CHECK(wrong == 0);
  }
}
