// The data behind the Fast Scene and FileSystem panels: the scene list (groups, order, check
// marks, duplicate), thumbnails, back/forward, folder colors and the filter.
#include <filesystem>
#include <fstream>

#include "devibe/project/editor_panels.h"
#include "test_framework.h"

using namespace devibe::project;
namespace fs = std::filesystem;

namespace {
Project freshProject(const char* name) {
  const fs::path d = fs::temp_directory_path() / "devibe_test_panels" / name;
  std::error_code ec;
  fs::remove_all(d, ec);
  auto p = createProject(d, name, "0.1.0");
  return p ? *p : Project{d, name};
}
}  // namespace

TEST_CASE(fast_scene_list_add_move_remove) {
  FastSceneList l;
  CHECK(l.add("scenes/a.scene.json"));
  CHECK(l.add("scenes/b.scene.json", "町"));
  CHECK(l.add("scenes/c.scene.json"));
  CHECK(!l.add("scenes/a.scene.json"));  // already listed: no second copy
  CHECK(l.scenes.size() == 3 && l.groups.size() == 1 && l.groups[0] == "町");

  CHECK(l.move(2, -1));  // c above b
  CHECK(l.scenes[1].path == "scenes/c.scene.json" && l.scenes[2].path == "scenes/b.scene.json");
  CHECK(!l.move(0, -1));  // already at the top
  // moving inside a group skips the scenes of other groups
  const std::string none;
  CHECK(l.move(1, -1, &none));  // c above a (both "no group")
  CHECK(l.scenes[0].path == "scenes/c.scene.json");
  CHECK(!l.move(1, 1, &none));  // a is the last "no group" scene (b is in 町)

  l.scenes[0].checked = true;
  l.scenes[2].checked = true;
  CHECK(l.removeChecked() == 2);
  CHECK(l.scenes.size() == 1 && l.scenes[0].path == "scenes/a.scene.json");

  l.add("scenes/d.scene.json", "町");
  CHECK(l.removeGroup("町"));
  CHECK(l.groups.empty() && l.scenes[1].group.empty());
  CHECK(l.remove(0) && l.scenes.size() == 1 && !l.remove(5));
}

TEST_CASE(fast_scene_list_saves_and_loads) {
  const Project p = freshProject("save");
  FastSceneList l;
  l.addGroup("ダンジョン");
  l.add("scenes/main.scene.json");
  l.add("scenes/洞窟.scene.json", "ダンジョン");
  l.scenes[1].checked = true;
  std::string error;
  CHECK(saveFastScenes(fastSceneFile(p), l, &error));
  CHECK(fs::exists(p.dir / ".devibe" / "fast_scenes.json"));
  FastSceneList back;
  CHECK(loadFastScenes(fastSceneFile(p), back, &error));
  CHECK(back == l);
  CHECK(!loadFastScenes(p.dir / "missing.json", back));
}

TEST_CASE(duplicate_scene_file) {
  const Project p = freshProject("dup");
  std::ofstream(p.dir / "scenes" / "town.scene.json") << "{\"objects\":[]}";
  auto a = duplicateSceneFile(p, "scenes/town.scene.json");
  auto b = duplicateSceneFile(p, "scenes/town.scene.json");
  CHECK(a && *a == "scenes/town_copy.scene.json");
  CHECK(b && *b == "scenes/town_copy2.scene.json");
  CHECK(fs::file_size(p.dir / "scenes" / "town_copy.scene.json") == fs::file_size(p.dir / "scenes" / "town.scene.json"));
  CHECK(!duplicateSceneFile(p, "scenes/none.scene.json"));
}

TEST_CASE(paths_inside_the_project) {
  const Project p = freshProject("paths");
  CHECK(projectRelative(p, p.dir / "scenes" / "a.scene.json") == "scenes/a.scene.json");
  CHECK(projectRelative(p, p.dir.parent_path() / "elsewhere.json").empty());
  CHECK(displayPath("scenes/a.scene.json") == "project://scenes/a.scene.json");
  CHECK(thumbnailFile(p, "scenes/sub/a.scene.json").filename() == "scenes__sub__a.scene.json.png");
}

TEST_CASE(thumbnail_keeps_the_shape) {
  // 4x2 picture: left half red, right half blue. A 2x2 thumbnail cuts the sides (the middle 2x2).
  std::vector<std::uint8_t> src;
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 4; ++x) {
      const bool left = x < 2;
      src.insert(src.end(), {static_cast<std::uint8_t>(left ? 255 : 0), 0, static_cast<std::uint8_t>(left ? 0 : 255), 255});
    }
  const auto t = makeThumbnail(src, 4, 2, 2, 2);
  CHECK(t.size() == 16);
  CHECK(t[0] == 255 && t[2] == 0);  // top left pixel comes from x=1 (red)
  CHECK(t[4] == 0 && t[6] == 255);  // top right from x=2 (blue)
  // shrinking averages
  const auto one = makeThumbnail(src, 4, 2, 1, 1);
  CHECK(one[0] == 127 && one[2] == 127 && one[3] == 255);
}

TEST_CASE(back_and_forward) {
  NavHistory h("");
  CHECK(!h.canBack() && !h.canForward());
  h.go("scenes");
  h.go("images");
  h.go("images");  // same place: no new step
  CHECK(h.current() == "images");
  CHECK(h.back() && h.current() == "scenes");
  CHECK(h.back() && h.current() == "");
  CHECK(!h.back());
  CHECK(h.forward() && h.current() == "scenes");
  h.go("ui");  // somewhere new drops "images" from forward
  CHECK(!h.canForward() && h.current() == "ui");
  CHECK(h.back() && h.current() == "scenes");
}

TEST_CASE(folder_colors) {
  FolderColors c;
  CHECK(c.colorOf("scenes") == 0xF5A63Cu);
  CHECK(c.colorOf("scenes/dungeon/deep") == 0xF5A63Cu);  // inherits from the standard folder
  CHECK(!c.colorOf("my_folder").has_value());
  CHECK(!c.colorOf("").has_value());
  c.custom["scenes/dungeon"] = 0xE8574F;
  CHECK(c.colorOf("scenes/dungeon/deep") == 0xE8574Fu);
  CHECK(c.colorOf("scenes/town") == 0xF5A63Cu);

  const Project p = freshProject("colors");
  CHECK(saveFolderColors(folderColorFile(p), c));
  FolderColors back;
  CHECK(loadFolderColors(folderColorFile(p), back));
  CHECK(back == c);
}

TEST_CASE(filter_words_and_wildcards) {
  CHECK(matchesFilter("Town_Night.scene.json", ""));
  CHECK(matchesFilter("Town_Night.scene.json", "town"));
  CHECK(matchesFilter("Town_Night.scene.json", "night TOWN"));
  CHECK(!matchesFilter("Town_Night.scene.json", "town day"));
  CHECK(matchesFilter("tree.png", "*.png"));
  CHECK(!matchesFilter("tree.png.txt", "*.png"));
  CHECK(matchesFilter("tree1.png", "tree?.png"));
  CHECK(matchesFilter("洞窟.scene.json", "洞窟"));
}

TEST_CASE(list_and_find_files) {
  const Project p = freshProject("list");
  fs::remove(p.dir / "scenes" / "main.scene.json");  // a new project's empty stage: not part of this count
  std::ofstream(p.dir / "scenes" / "b.scene.json") << "{}";
  std::ofstream(p.dir / "scenes" / "A.scene.json") << "{}";
  fs::create_directories(p.dir / "scenes" / "zone");
  std::ofstream(p.dir / "scenes" / "zone" / "c.scene.json") << "{}";
  std::ofstream(p.dir / "scenes" / ".gitkeep") << "";
  fs::create_directories(p.dir / ".devibe");
  std::ofstream(p.dir / ".devibe" / "secret.scene.json") << "{}";

  const auto list = listFolder(p, "scenes");
  CHECK(list.size() == 3);  // zone/, A, b (no .gitkeep)
  CHECK(list.size() == 3 && list[0].isDir && list[0].name == "zone" && list[1].name == "A.scene.json");
  CHECK(list.size() == 3 && list[2].relative == "scenes/b.scene.json");
  bool hiddenShown = false;
  for (const DirEntry& e : listFolder(p, "")) hiddenShown = hiddenShown || e.name == ".devibe";
  CHECK(!hiddenShown);

  const auto found = findFiles(p, "*.scene.json");
  CHECK(found.size() == 3);  // not the one in .devibe
  CHECK(found.size() == 3 && found[2].relative == "scenes/zone/c.scene.json");
}
