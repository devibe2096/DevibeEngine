#include <cmath>

#include <glm/glm.hpp>

#include "devibe/core/build_log.h"
#include "devibe/core/diff.h"
#include "devibe/scene/carry.h"
#include "devibe/scene/lights.h"
#include "devibe/scene/post_volume.h"
#include "devibe/scene/components.h"
#include "devibe/scene/picking.h"
#include "devibe/scene/procedural.h"
#include "devibe/scene/scene_data.h"
#include "devibe/scene/scene_world.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::scene;

namespace {
void checkMesh(const MeshData& m) {
  CHECK(!m.vertices.empty());
  CHECK(m.indices.size() % 3 == 0);
  for (std::uint32_t i : m.indices) CHECK(i < m.vertices.size());
  for (const auto& v : m.vertices) {
    CHECK(v.position.x >= -0.5001f && v.position.x <= 0.5001f);
    CHECK(v.position.y >= -0.0001f && v.position.y <= 1.0001f);
    CHECK(v.position.z >= -0.5001f && v.position.z <= 0.5001f);
    CHECK(std::abs(glm::length(v.normal) - 1.0f) < 1e-3f);
  }
}
}  // namespace

TEST_CASE(prototype_shapes_fit_their_box) {
  checkMesh(makeCubeMesh());
  checkMesh(makeRampMesh());
  checkMesh(makeCylinderMesh());
  checkMesh(makeConeMesh());
  checkMesh(makeSphereMesh());
}

TEST_CASE(every_prefab_has_a_unique_id) {
  for (const PrefabInfo& a : allPrefabs()) {
    CHECK(prefabFromId(a.id).has_value());
    CHECK(*prefabFromId(a.id) == a.kind);
    CHECK(&prefabInfo(a.kind) == &a);
  }
  CHECK(!prefabFromId("no_such_thing").has_value());
}

TEST_CASE(mouse_at_screen_center_points_at_camera_target) {
  for (bool ortho : {false, true}) {
    OrbitCamera cam;
    cam.orthographic = ortho;
    cam.target = {3.0f, 0.0f, -2.0f};
    const Ray ray = rayFromScreen(cam, 16.0f / 9.0f, {0.0f, 0.0f});
    const auto hit = intersectGround(ray);
    CHECK(hit.has_value());
    CHECK_NEAR(hit->x, 3.0, 1e-3);
    CHECK_NEAR(hit->z, -2.0, 1e-3);
  }
}

TEST_CASE(pixel_to_ndc) {
  const glm::vec2 c = pixelToNdc({640, 360}, {1280, 720});
  CHECK_NEAR(c.x, 0.0, 1e-6);
  CHECK_NEAR(c.y, 0.0, 1e-6);
  const glm::vec2 tl = pixelToNdc({0, 0}, {1280, 720});
  CHECK_NEAR(tl.x, -1.0, 1e-6);
  CHECK_NEAR(tl.y, 1.0, 1e-6);  // top of the window is +1
}

TEST_CASE(ray_box_hits_and_misses) {
  const Ray down{{0.0f, 10.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
  const glm::mat4 m = shapeModelMatrix({0, 0, 0}, 30.0f, {2, 3, 2});
  const auto hit = intersectBox(down, m, {-0.5f, 0, -0.5f}, {0.5f, 1, 0.5f});
  CHECK(hit.has_value());
  CHECK_NEAR(*hit, 7.0, 1e-3);  // top of a 3 m tall box
  const Ray away{{5.0f, 10.0f, 5.0f}, {0.0f, -1.0f, 0.0f}};
  CHECK(!intersectBox(away, m, {-0.5f, 0, -0.5f}, {0.5f, 1, 0.5f}).has_value());
}

TEST_CASE(snap_to_grid) {
  CHECK_NEAR(snapToGrid(1.26f, 0.5f), 1.5, 1e-6);
  CHECK_NEAR(snapToGrid(-0.74f, 0.5f), -0.5, 1e-6);
  CHECK_NEAR(snapToGrid(1.26f, 0.0f), 1.26, 1e-6);
}

TEST_CASE(scene_json_round_trip) {
  SceneData s;
  s.settings.cameraYawDeg = -30.0f;
  s.settings.playerSpeed = 7.5f;
  s.settings.gridSnap = false;
  s.objects.push_back(makeDefaultObject(PrefabKind::Player));
  ObjectData ramp = makeDefaultObject(PrefabKind::Ramp, {1.5f, 0.0f, -2.0f});
  ramp.yawDeg = 90.0f;
  ramp.color = {0.1f, 0.2f, 0.3f, 0.5f};
  s.objects.push_back(ramp);

  SceneData back;
  std::string error;
  CHECK(sceneFromJson(sceneToJson(s), back, &error));
  CHECK(back.settings == s.settings);
  CHECK(back.objects == s.objects);
}

TEST_CASE(scene_json_rejects_bad_files_politely) {
  SceneData out;
  std::string error;
  CHECK(!sceneFromJson("{ this is not json", out, &error));
  CHECK(!error.empty());
  CHECK(!sceneFromJson(R"({"format":"something-else"})", out, &error));
  CHECK(!sceneFromJson(R"({"format":"devibe-scene","version":999})", out, &error));
  CHECK(!sceneFromJson(R"({"format":"devibe-scene","version":1,"objects":[{"kind":"cube","position":[1,2]}]})", out, &error));
}

TEST_CASE(scene_json_skips_unknown_kinds_and_fills_defaults) {
  SceneData out;
  std::string error;
  int skipped = 0;
  CHECK(sceneFromJson(R"({"format":"devibe-scene","version":1,
      "objects":[{"kind":"dragon"},{"kind":"plate","position":[1,0,1]}]})",
                      out, &error, &skipped));
  CHECK(skipped == 1);
  CHECK(out.objects.size() == 1);
  CHECK(out.objects[0].scale == prefabInfo(PrefabKind::Plate).defaultScale);
}

TEST_CASE(undo_redo_history) {
  EditHistory h;
  std::vector<ObjectData> a{makeDefaultObject(PrefabKind::Player)};
  h.reset(a);
  auto b = a;
  b.push_back(makeDefaultObject(PrefabKind::Cube));
  h.commit(b);
  h.commit(b);  // no change -> no extra step
  CHECK(h.canUndo());
  CHECK(h.undo() == a);
  CHECK(!h.canUndo());
  CHECK(h.redo() == b);
  CHECK(!h.canRedo());
}

TEST_CASE(load_objects_keeps_exactly_one_player) {
  ecs::Registry reg;
  const SceneAssets assets{};
  loadObjects(reg, assets, {makeDefaultObject(PrefabKind::Cube)});
  CHECK(findPlayer(reg) != ecs::kNullEntity);
  loadObjects(reg, assets, {makeDefaultObject(PrefabKind::Player), makeDefaultObject(PrefabKind::Player)});
  int players = 0;
  for (const auto& o : collectObjects(reg)) players += o.kind == PrefabKind::Player ? 1 : 0;
  CHECK(players == 1);
}

TEST_CASE(collect_keeps_order_after_reload) {
  ecs::Registry reg;
  const SceneAssets assets{};
  std::vector<ObjectData> objs{makeDefaultObject(PrefabKind::Player), makeDefaultObject(PrefabKind::Cube, {1, 0, 0}),
                               makeDefaultObject(PrefabKind::Tree, {2, 0, 0}), makeDefaultObject(PrefabKind::Cone, {3, 0, 0})};
  loadObjects(reg, assets, objs);
  reg.destroy(objectEntities(reg)[1]);
  auto now = collectObjects(reg);
  loadObjects(reg, assets, now);
  CHECK(collectObjects(reg) == now);
}

TEST_CASE(blocks_stack_and_ramps_slope) {
  ecs::Registry reg;
  const SceneAssets assets{};
  spawnObject(reg, assets, makeDefaultObject(PrefabKind::Cube, {0, 0, 0}));
  ObjectData plate = makeDefaultObject(PrefabKind::Plate, {0, 1, 0});  // 0.2 thick, on the cube
  spawnObject(reg, assets, plate);
  CHECK_NEAR(surfaceHeightAt(reg, {0, 0}), 1.2, 1e-4);
  CHECK_NEAR(surfaceHeightAt(reg, {0.8f, 0}), 1.2, 1e-4);  // plate is 2 m wide, cube only 1 m
  CHECK_NEAR(surfaceHeightAt(reg, {5, 5}), 0.0, 1e-6);

  ecs::Registry r2;
  ObjectData ramp = makeDefaultObject(PrefabKind::Ramp, {0, 0, 0});
  ramp.scale = {1, 1, 2};
  spawnObject(r2, assets, ramp);
  CHECK_NEAR(surfaceHeightAt(r2, {0, 0.99f}), 0.005, 0.01);  // low end
  CHECK_NEAR(surfaceHeightAt(r2, {0, 0}), 0.5, 1e-3);        // middle
  CHECK_NEAR(surfaceHeightAt(r2, {0, -0.99f}), 0.995, 0.01);  // high end
}

TEST_CASE(player_walks_up_ramps_but_not_through_walls) {
  const SceneAssets assets{};
  {  // a 1 m wall in the way: the player stops in front of it
    ecs::Registry reg;
    loadObjects(reg, assets, {makeDefaultObject(PrefabKind::Player), makeDefaultObject(PrefabKind::Cube, {0, 0, -2})});
    const ecs::Entity p = findPlayer(reg);
    reg.get<Velocity>(p).value = {0, 0, -5};
    for (int i = 0; i < 60; ++i) walkOnTerrainSystem(reg, 1.0f / 60.0f, 20.0f);
    const glm::vec3 pos = reg.get<Transform>(p).position;
    CHECK(pos.z > -1.5f);  // the cube starts at z = -1.5
    CHECK_NEAR(pos.y, 0.0, 1e-6);
  }
  {  // a gentle ramp: the player climbs it
    ecs::Registry reg;
    ObjectData ramp = makeDefaultObject(PrefabKind::Ramp, {0, 0, -3});
    ramp.scale = {2, 0.5f, 4};
    loadObjects(reg, assets, {makeDefaultObject(PrefabKind::Player), ramp});
    const ecs::Entity p = findPlayer(reg);
    reg.get<Velocity>(p).value = {0, 0, -3};
    for (int i = 0; i < 60; ++i) walkOnTerrainSystem(reg, 1.0f / 60.0f, 20.0f);
    const glm::vec3 pos = reg.get<Transform>(p).position;
    CHECK_NEAR(pos.z, -3.0, 1e-3);
    CHECK(pos.y > 0.2f);  // up on the slope
  }
}

TEST_CASE(picking_finds_the_nearest_object) {
  ecs::Registry reg;
  const SceneAssets assets{};
  const ecs::Entity low = spawnObject(reg, assets, makeDefaultObject(PrefabKind::Cube, {0, 0, 0}));
  const ecs::Entity top = spawnObject(reg, assets, makeDefaultObject(PrefabKind::Cube, {0, 1, 0}));
  const Ray down{{0.0f, 10.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
  auto hit = pickObject(reg, down, 45.0f);
  CHECK(hit.has_value());
  CHECK(hit->entity == top);
  reg.destroy(top);
  hit = pickObject(reg, down, 45.0f);
  CHECK(hit && hit->entity == low);
}

TEST_CASE(build_log_parsing) {
  const std::string log =
      "  devibe_core.vcxproj -> C:\\x\\devibe_core.lib\n"
      "C:\\x\\engine\\src\\a.cpp(12,7): error C2065: 'foo': undeclared identifier [C:\\x\\p.vcxproj]\r\n"
      "C:\\x\\engine\\src\\a.cpp(12,7): error C2065: 'foo': undeclared identifier [C:\\x\\p.vcxproj]\n"
      "C:\\x\\b.h(3): warning C4100: 'x': unreferenced parameter\n"
      "/home/u/c.cpp:40:2: error: expected ';' after expression\n";
  const auto msgs = parseBuildLog(log);
  CHECK(msgs.size() == 3);
  if (msgs.size() == 3) {
    CHECK(msgs[0].isError && msgs[0].line == 12 && msgs[0].column == 7 && msgs[0].code == "C2065");
    CHECK(msgs[0].file == "C:\\x\\engine\\src\\a.cpp");
    CHECK(msgs[0].text == "'foo': undeclared identifier");
    CHECK(!msgs[1].isError && msgs[1].line == 3);
    CHECK(msgs[2].isError && msgs[2].file == "/home/u/c.cpp" && msgs[2].line == 40);
  }
}

TEST_CASE(diff_line_numbers) {
  const std::string diff =
      "diff --git a/x.txt b/x.txt\n"
      "index 1..2 100644\n"
      "--- a/x.txt\n"
      "+++ b/x.txt\n"
      "@@ -3,3 +3,4 @@\n"
      " three\n"
      "-four\n"
      "+FOUR\n"
      "+four and a half\n"
      " five\n";
  const auto lines = annotateUnifiedDiff(diff);
  CHECK(lines.size() == 10);
  if (lines.size() == 10) {
    CHECK(lines[0].kind == DiffLine::Kind::FileHeader);
    CHECK(lines[3].kind == DiffLine::Kind::NewFile && lines[3].file == "x.txt");
    CHECK(lines[4].kind == DiffLine::Kind::Hunk);
    CHECK(lines[5].kind == DiffLine::Kind::Context && lines[5].oldLine == 3 && lines[5].newLine == 3);
    CHECK(lines[6].kind == DiffLine::Kind::Removed && lines[6].oldLine == 4 && lines[6].newLine == 0);
    CHECK(lines[7].kind == DiffLine::Kind::Added && lines[7].newLine == 4 && lines[7].oldLine == 0);
    CHECK(lines[8].kind == DiffLine::Kind::Added && lines[8].newLine == 5);
    CHECK(lines[9].kind == DiffLine::Kind::Context && lines[9].oldLine == 5 && lines[9].newLine == 6);
    CHECK(lines[9].file == "x.txt");
  }
}

TEST_CASE(diff_change_marks_with_no_context) {
  // What "git diff -U0" prints: line 2 replaced, line 5 added, old line 8 deleted (after new line 7).
  const std::string diff =
      "--- a/x.txt\n"
      "+++ b/x.txt\n"
      "@@ -2 +2 @@\n"
      "-old two\n"
      "+new two\n"
      "@@ -4,0 +5 @@\n"
      "+added five\n"
      "@@ -7 +7,0 @@\n"
      "-gone\n";
  const auto marks = lineChangesFromDiff(diff, 10);
  CHECK(marks.size() == 10);
  if (marks.size() == 10) {
    CHECK(marks[0] == LineChange::None);
    CHECK(marks[1] == LineChange::Modified);
    CHECK(marks[4] == LineChange::Added);
    CHECK(marks[6] == LineChange::DeletedAfter);
    CHECK(marks[7] == LineChange::None);
  }
  // Deleting the first line marks line 1; a diff of nothing marks nothing.
  const auto top = lineChangesFromDiff("@@ -1 +0,0 @@\n-first\n", 3);
  CHECK(top[0] == LineChange::DeletedAfter);
  const auto none = lineChangesFromDiff("", 3);
  CHECK(none[0] == LineChange::None && none[1] == LineChange::None && none[2] == LineChange::None);
}

TEST_CASE(carry_blocks_on_the_grid) {
  using namespace devibe::scene;
  devibe::ecs::Registry reg;
  auto add = [&](PrefabKind k, glm::vec3 p) {
    const auto e = reg.create();
    reg.emplace<Transform>(e, Transform{p});
    SceneObject o;
    o.kind = k;
    o.scale = prefabInfo(k).defaultScale;
    reg.emplace<SceneObject>(e, o);
    return e;
  };
  const auto low = add(PrefabKind::Cube, {0, 0, -1});
  const auto high = add(PrefabKind::Cube, {0, 1, -1});
  add(PrefabKind::Tree, {1, 0, 0});  // trees are not blocks
  const glm::vec3 feet{0, 0, 0};
  // in front: the top of the stack first; nothing behind or to the side
  CHECK(findCarryable(reg, feet, {0, 0, -1}) == high);
  CHECK(!findCarryable(reg, feet, {0, 0, 1}));
  CHECK(!findCarryable(reg, feet, {1, 0, 0}));
  // the cell in front is a whole-meter cell, never the player's own
  CHECK(cellInFront({0.2f, 0, 0.1f}, {1, 0, 0}) == glm::vec2(1, 0));
  CHECK(cellInFront({0.4f, 0, 0.4f}, {0.7f, 0, 0.7f}) != glm::vec2(0, 0));
  // putting the carried block on top of the other one, then on bare ground
  reg.emplace<Carried>(high);
  auto onStack = placeOnCell(reg, high, {0, -1}, feet);
  CHECK(onStack && std::abs(onStack->y - 1.0f) < 1e-4f);
  auto onGround = placeOnCell(reg, high, {3, 0}, feet);
  CHECK(onGround && std::abs(onGround->y) < 1e-4f);
  // not where the player stands, and a carried block does not hold anything up
  CHECK(!placeOnCell(reg, high, {0, 0}, feet));
  CHECK(std::abs(surfaceHeightAt(reg, {0, -1}) - 1.0f) < 1e-4f);  // only the low cube counts
  (void)low;
}

TEST_CASE(post_process_volumes) {
  using namespace devibe::scene;
  using devibe::render::PostProcessSettings;
  devibe::ecs::Registry reg;
  // nothing placed: the defaults, which change nothing
  CHECK(evaluatePostVolumes(reg, {0, 0, 0}) == PostProcessSettings{});
  CHECK(!devibe::render::needsPostPasses(PostProcessSettings{}));
  CHECK(devibe::render::needsPostPasses(devibe::render::hd2dPreset()));

  // a 4 m box at x=10 with 2 m of blending
  PostVolume box;
  box.settings.saturation = 0.0f;
  box.blendDistance = 2.0f;
  CHECK(std::abs(postVolumeWeight(box, {10, 0, 0}, 0, {4, 3, 4}, {10, 1, 0}) - 1.0f) < 1e-5f);  // inside
  CHECK(std::abs(postVolumeWeight(box, {10, 0, 0}, 0, {4, 3, 4}, {13, 1, 0}) - 0.5f) < 1e-5f);  // 1 m out
  CHECK(postVolumeWeight(box, {10, 0, 0}, 0, {4, 3, 4}, {20, 1, 0}) == 0.0f);                  // far

  ObjectData o = makeDefaultObject(PrefabKind::PostVolume, {10, 0, 0});
  o.scale = {4, 3, 4};
  o.volume = box;
  const auto e = reg.create();
  reg.emplace<Transform>(e, Transform{o.position});
  SceneObject so;
  so.kind = o.kind;
  so.scale = o.scale;
  reg.emplace<SceneObject>(e, so);
  reg.emplace<PostVolume>(e, box);
  CHECK(std::abs(evaluatePostVolumes(reg, {13, 1, 0}).saturation - 0.5f) < 1e-5f);  // half way
  CHECK(evaluatePostVolumes(reg, {0, 1, 0}) == PostProcessSettings{});

  // an unbound one with higher priority wins everywhere
  PostVolume all;
  all.unbound = true;
  all.priority = 5;
  all.settings.vignette = 0.4f;
  const auto e2 = reg.create();
  reg.emplace<Transform>(e2, Transform{{0, 0, 0}});
  reg.emplace<SceneObject>(e2, so);
  reg.emplace<PostVolume>(e2, all);
  CHECK(std::abs(evaluatePostVolumes(reg, {50, 0, 50}).vignette - 0.4f) < 1e-5f);
  CHECK(std::abs(evaluatePostVolumes(reg, {10, 1, 0}).saturation - 1.0f) < 1e-5f);  // priority 5 on top

  // volumes are saved in scene files with all their numbers, and nothing stands on them
  SceneData scene;
  o.volume.settings = devibe::render::hd2dPreset();
  o.volume.priority = 3;
  scene.objects.push_back(o);
  SceneData back;
  CHECK(sceneFromJson(sceneToJson(scene), back, nullptr));
  CHECK(back.objects.size() == 1 && back.objects[0] == o);
  CHECK(!isSolidShape(prefabInfo(PrefabKind::PostVolume).shape));
}

TEST_CASE(placed_lights) {
  using namespace devibe::scene;
  devibe::ecs::Registry reg;
  auto put = [&](PrefabKind k, glm::vec3 p, float yaw = 0.0f) {
    ObjectData o = makeDefaultObject(k, p);
    o.yawDeg = yaw;
    const auto e = reg.create();
    reg.emplace<Transform>(e, Transform{o.position});
    SceneObject so;
    so.kind = k;
    so.yawDeg = yaw;
    reg.emplace<SceneObject>(e, so);
    reg.emplace<Light>(e, o.light);
    return e;
  };
  // none placed: the built-in sun and sky
  const devibe::render::SceneLights none = collectLights(reg, {0, 0, 0});
  CHECK(none.sunColor == glm::vec3(1.0f) && none.skyColor == glm::vec3(1.0f) && none.locals.empty());

  // a sun pointing straight down replaces the built-in one; the light comes from above
  const auto sun = put(PrefabKind::DirectionalLight, {0, 4, 0});
  reg.get<Light>(sun).pitchDeg = -90.0f;
  reg.get<Light>(sun).color = glm::vec3(1.0f);
  reg.get<Light>(sun).intensity = 0.5f;
  auto lights = collectLights(reg, {0, 0, 0});
  CHECK(std::abs(lights.sunDirection.y - 1.0f) < 1e-4f);
  CHECK(std::abs(lights.sunColor.x - 0.5f) < 1e-4f);
  // yaw 90 turns a level light toward +X
  CHECK(std::abs(lightDirection(90.0f, 0.0f).x - 1.0f) < 1e-4f);

  // a sky light replaces the built-in ambient
  put(PrefabKind::SkyLight, {0, 4, 0});
  lights = collectLights(reg, {0, 0, 0});
  CHECK(lights.skyColor == defaultLight(LightType::Sky).color);

  // point and spot lights: placed in the air, the nearest ones first, at most 16
  CHECK(makeDefaultObject(PrefabKind::PointLight).position.y > 1.0f);
  for (int i = 0; i < 20; ++i) put(PrefabKind::PointLight, {float(i) * 3.0f, 2, 0});
  put(PrefabKind::SpotLight, {-1, 3, 0});
  lights = collectLights(reg, {0, 0, 0});
  CHECK(lights.locals.size() == devibe::render::kMaxLocalLights);
  CHECK(lights.locals[0].position.x <= 0.0f);  // the spot or the first lamp, both next to the focus
  bool spotKept = false;
  for (const auto& l : lights.locals) spotKept |= l.spot;
  CHECK(spotKept);
  // none of them is something to stand on
  CHECK(std::abs(surfaceHeightAt(reg, {0, 0})) < 1e-5f);

  // saved and loaded with every number
  SceneData scene;
  ObjectData spot = makeDefaultObject(PrefabKind::SpotLight, {1, 3, 2});
  spot.light.outerDeg = 44.0f;
  spot.light.color = {0.2f, 0.4f, 0.6f};
  scene.objects.push_back(spot);
  SceneData back;
  CHECK(sceneFromJson(sceneToJson(scene), back, nullptr));
  CHECK(back.objects.size() == 1 && back.objects[0] == spot);
}

TEST_CASE(sun_shadows_and_lens_settings) {
  using namespace devibe::scene;
  using devibe::render::PostProcessSettings;
  // the sun casts shadows only when asked; the shadows follow what the camera looks at
  devibe::ecs::Registry reg;
  ObjectData sun = makeDefaultObject(PrefabKind::DirectionalLight, {0, 4, 0});
  CHECK(!sun.light.castShadows);
  const auto e = reg.create();
  reg.emplace<Transform>(e, Transform{sun.position});
  SceneObject so;
  so.kind = sun.kind;
  reg.emplace<SceneObject>(e, so);
  reg.emplace<Light>(e, sun.light);
  CHECK(!collectLights(reg, {3, 0, 2}).sunShadows);
  CHECK(!devibe::render::SceneLights{}.sunShadows);  // the built-in sun: none
  reg.get<Light>(e).castShadows = true;
  reg.get<Light>(e).shadowStrength = 0.6f;
  reg.get<Light>(e).shadowDistance = 18.0f;
  const devibe::render::SceneLights lights = collectLights(reg, {3, 0, 2});
  CHECK(lights.sunShadows && std::abs(lights.shadowStrength - 0.6f) < 1e-5f && std::abs(lights.shadowDistance - 18.0f) < 1e-5f);
  CHECK(lights.shadowFocus == glm::vec3(3, 0, 2));

  // saved in scene files
  sun.light.castShadows = true;
  sun.light.shadowSoftness = 2.5f;
  SceneData scene, back;
  scene.objects.push_back(sun);
  CHECK(sceneFromJson(sceneToJson(scene), back, nullptr));
  CHECK(back.objects.size() == 1 && back.objects[0] == sun);

  // tonemapper, chromatic aberration, film grain and ambient occlusion: each needs the extra passes,
  // blends between volumes and is saved; the defaults change nothing
  PostProcessSettings s;
  for (int i = 0; i < 4; ++i) {
    PostProcessSettings one;
    if (i == 0) one.tonemapper = 1;
    if (i == 1) one.chromaticAberration = 0.5f;
    if (i == 2) one.filmGrain = 0.5f;
    if (i == 3) one.aoIntensity = 0.5f;
    CHECK(devibe::render::needsPostPasses(one));
  }
  s.tonemapper = 1;
  s.chromaticAberration = 0.8f;
  s.filmGrain = 0.4f;
  s.aoIntensity = 1.0f;
  s.aoRadius = 1.2f;
  const PostProcessSettings half = devibe::render::lerp(PostProcessSettings{}, s, 0.5f);
  CHECK(std::abs(half.chromaticAberration - 0.4f) < 1e-5f && std::abs(half.aoIntensity - 0.5f) < 1e-5f && std::abs(half.aoRadius - 0.9f) < 1e-5f);
  CHECK(half.tonemapper == 1 && devibe::render::lerp(PostProcessSettings{}, s, 0.25f).tonemapper == 0);
  PostVolume v;
  v.settings = s;
  PostVolume read;
  CHECK(volumeFromJsonText(volumeToJsonText(v), read) && read == v);

  // one setting by its name (the console's "post" command)
  PostVolume c;
  std::string why;
  CHECK(setVolumeValue(c, "lens.tonemapper", {"aces"}, &why) && c.settings.tonemapper == 1);
  CHECK(setVolumeValue(c, "ambientOcclusion.intensity", {"0.75"}, &why) && std::abs(c.settings.aoIntensity - 0.75f) < 1e-5f);
  CHECK(setVolumeValue(c, "unbound", {"true"}, &why) && c.unbound);
  CHECK(setVolumeValue(c, "priority", {"4"}, &why) && c.priority == 4);
  CHECK(setVolumeValue(c, "light.sunColor", {"1", "0.5", "0.25"}, &why) && std::abs(c.settings.sunColor.y - 0.5f) < 1e-5f);
  CHECK(!setVolumeValue(c, "lens.nothing", {"1"}, &why) && why.find("lens.filmGrain") != std::string::npos);  // says what there is
  CHECK(!setVolumeValue(c, "bloom.intensity", {"much"}, &why));
  CHECK(!setVolumeValue(c, "light.sunColor", {"1"}, &why));
  CHECK(!setVolumeValue(c, "bloom", {"1"}, &why));
  CHECK(c.settings.bloomIntensity == PostProcessSettings{}.bloomIntensity);  // a refused value changes nothing
}
