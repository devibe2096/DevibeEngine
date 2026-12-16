// Projects: the fixed folder layout, the project file, listing assets, recent projects.
#include <filesystem>
#include <fstream>

#include "devibe/project/project.h"
#include "devibe/scene/scene_data.h"
#include "test_framework.h"

using namespace devibe::project;
namespace fs = std::filesystem;

namespace {
fs::path freshDir(const char* name) {
  const fs::path d = fs::temp_directory_path() / "devibe_test_project" / name;
  std::error_code ec;
  fs::remove_all(d, ec);
  return d;
}
}  // namespace

TEST_CASE(create_open_and_list_a_project) {
  const fs::path dir = freshDir("MyGame");
  std::string error;
  auto p = createProject(dir, "テストのゲーム", "0.1.9", &error);
  CHECK(p.has_value());
  if (!p) return;
  for (const FolderInfo& f : standardFolders()) CHECK(fs::is_directory(dir / f.folder));
  CHECK(fs::exists(dir / "README.md"));
  CHECK(isProjectFolder(dir));

  auto again = loadProject(dir, &error);
  CHECK(again && again->name == "テストのゲーム" && again->mainScene == "scenes/main.scene.json");
  CHECK(again && again->engineVersion == "0.1.9");

  // a new project starts with an empty stage as its main scene: only the player
  devibe::scene::SceneData stage;
  const std::u8string mainScene = p->path(p->mainScene).u8string();
  CHECK(devibe::scene::loadSceneFile(std::string(mainScene.begin(), mainScene.end()), stage, &error));
  CHECK(stage.objects.size() == 1);
  CHECK(!stage.objects.empty() && stage.objects[0].kind == devibe::scene::PrefabKind::Player);

  std::ofstream(dir / "images" / "tree.png") << "x";
  std::ofstream(dir / "scenes" / "main.scene.json") << "{}";
  std::ofstream(dir / "ui" / "hud.ui.json") << "{}";
  std::ofstream(dir / "exports" / "not_listed.gltf") << "{}";
  const auto assets = listAssets(*again);
  CHECK(assets.size() == 3);  // scene, ui, image (README.md and exports/ are not assets)
  bool scene = false, ui = false, image = false;
  for (const Asset& a : assets) {
    if (a.relative == fs::path("scenes") / "main.scene.json") scene = a.kind == AssetKind::Scene;
    if (a.relative == fs::path("ui") / "hud.ui.json") ui = a.kind == AssetKind::Ui;
    if (a.relative == fs::path("images") / "tree.png") image = a.kind == AssetKind::Image;
    CHECK(a.relative.begin()->string() != "exports");
  }
  CHECK(scene && ui && image);

  // a folder that already has files is not turned into a project
  CHECK(!createProject(dir, "again", "0.1", &error));
  CHECK(!error.empty());
}

TEST_CASE(new_project_in_a_japanese_folder_has_its_empty_stage) {
  const fs::path dir = freshDir("x") .parent_path() / fs::path(u8"新しいフォルダー") / "MyGame";
  std::error_code ec;
  fs::remove_all(dir, ec);
  std::string error;
  auto p = createProject(dir, "MyGame", "0.1", &error);
  CHECK(p.has_value());
  CHECK(fs::is_regular_file(dir / "scenes" / "main.scene.json"));
  CHECK(!fs::exists(dir / "scenes" / "main.scene.json.tmp"));
}

TEST_CASE(project_file_is_saved_in_a_folder_with_characters_the_ansi_code_page_lacks) {
  // p.string() turns characters outside the system code page into '?', so the temp file could not be written
  const fs::path dir = freshDir("x").parent_path() / fs::path(u8"遊び\U0001F3AE\u0394") / "MyGame";
  std::error_code ec;
  fs::remove_all(dir, ec);
  std::string error;
  auto p = createProject(dir, "MyGame", "0.1", &error);
  CHECK(p.has_value());
  CHECK(isProjectFolder(dir));
  CHECK(!fs::exists(dir / "project.devibe.json.tmp"));
  fs::remove_all(dir.parent_path(), ec);
}

TEST_CASE(not_a_project) {
  const fs::path dir = freshDir("Empty");
  fs::create_directories(dir);
  std::string error;
  CHECK(!isProjectFolder(dir));
  CHECK(!loadProject(dir, &error));
  CHECK(error.find("project.devibe.json") != std::string::npos);
  std::ofstream(dir / kProjectFile) << "{ broken";
  CHECK(!loadProject(dir, &error));
}

TEST_CASE(asset_kinds_from_file_names) {
  CHECK(assetKindFromName("a.scene.json") == AssetKind::Scene);
  CHECK(assetKindFromName("HUD.UI.JSON") == AssetKind::Ui);
  CHECK(assetKindFromName("x.PNG") == AssetKind::Image);
  CHECK(assetKindFromName("m.glb") == AssetKind::Model);
  CHECK(assetKindFromName("s.ogg") == AssetKind::Audio);
  CHECK(assetKindFromName("f.ttf") == AssetKind::Font);
  CHECK(assetKindFromName("t.csv") == AssetKind::Data);
  CHECK(assetKindFromName("noext") == AssetKind::Other);
}

TEST_CASE(recent_projects_list) {
  const fs::path file = freshDir("recent") / "recent.json";
  Project a, b;
  a.dir = freshDir("A");
  a.name = "A";
  b.dir = freshDir("B");
  b.name = "B";
  {
    RecentProjects r(file);
    CHECK(r.items().empty());
    r.touch(a, 100);
    r.touch(b, 200);
    r.touch(a, 300);  // opened again: back to the top, not twice
    CHECK(r.save());
  }
  RecentProjects r(file);
  CHECK(r.items().size() == 2);
  CHECK(r.items()[0].name == "A" && r.items()[0].lastOpened == 300);
  r.remove(a.dir);
  CHECK(r.items().size() == 1 && r.items()[0].name == "B");
}

TEST_CASE(the_starter_project_is_a_project) {
  auto p = loadProject(fs::path(DEVIBE_SOURCE_DIR) / "projects" / "starter");
  CHECK(p.has_value());
  if (p) CHECK(fs::exists(p->uiDir() / "hud.ui.json") && fs::exists(p->inputFile()));
}
