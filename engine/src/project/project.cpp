#define _CRT_SECURE_NO_WARNINGS  // getenv
#include "devibe/project/project.h"

#include "devibe/scene/scene_data.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace devibe::project {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return {s.begin(), s.end()};
}
std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}
bool readAll(const fs::path& p, std::string& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}
bool writeAll(const fs::path& p, const std::string& text) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  fs::path tmp = p;  // not p.string(): that mangles non-ASCII (e.g. Japanese) folder names on Windows
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) return false;
    f << text;
    if (!f) return false;
  }
  fs::rename(tmp, p, ec);
  return !ec;
}

const char* kProjectReadme = R"(# このフォルダーについて（Devibe Engine のプロジェクト）

ファイルの種類ごとに置き場所が決まっています。探すときは、その種類のフォルダーだけを見れば足ります。

| フォルダー | 入れるもの |
|---|---|
| scenes/ | シーン（*.scene.json）。main.scene.json がはじめに開く |
| ui/ | 画面の UI（*.ui.json、Canvas Conductor の形式） |
| images/ | 画像（png, jpg …） |
| materials/ | マテリアル（*.material.json、マテリアルエディターで作る材質） |
| models/ | 3D モデル（gltf, glb） |
| audio/ | 音（wav, ogg, mp3） |
| scripts/ | ゲームのコード |
| fonts/ | フォント（ttf, otf） |
| data/ | 表や数値（json, csv） |
| input.json | キーとコントローラーの割り当て |
| exports/ | 他のエンジン向けに書き出したもの（git には入れない） |

project.devibe.json がプロジェクトの目印です（名前、はじめに開くシーン）。
)";
}  // namespace

const std::vector<FolderInfo>& standardFolders() {
  static const std::vector<FolderInfo> folders = {
      {"scenes", AssetKind::Scene, "シーン"},          {"ui", AssetKind::Ui, "UI"},           {"images", AssetKind::Image, "画像"},
      {"materials", AssetKind::Material, "マテリアル"}, {"models", AssetKind::Model, "モデル"}, {"audio", AssetKind::Audio, "音"},
      {"scripts", AssetKind::Script, "スクリプト"},     {"fonts", AssetKind::Font, "フォント"}, {"data", AssetKind::Data, "データ"},
  };
  return folders;
}

const char* assetKindLabel(AssetKind kind) {
  for (const FolderInfo& f : standardFolders())
    if (f.kind == kind) return f.labelJa;
  return "その他";
}

AssetKind assetKindFromName(const fs::path& file) {
  const std::string name = lower(toUtf8(file.filename()));
  auto ends = [&](const char* suffix) {
    const std::string s(suffix);
    return name.size() >= s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0;
  };
  if (ends(".scene.json")) return AssetKind::Scene;
  if (ends(".ui.json")) return AssetKind::Ui;
  if (ends(".material.json")) return AssetKind::Material;
  for (const char* e : {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".hdr", ".ktx2", ".dds"})
    if (ends(e)) return AssetKind::Image;
  for (const char* e : {".gltf", ".glb", ".fbx", ".obj", ".blend"})
    if (ends(e)) return AssetKind::Model;
  for (const char* e : {".wav", ".ogg", ".mp3", ".flac"})
    if (ends(e)) return AssetKind::Audio;
  for (const char* e : {".lua", ".js", ".ts", ".py", ".wasm", ".cpp", ".h", ".gd", ".cs"})
    if (ends(e)) return AssetKind::Script;
  for (const char* e : {".ttf", ".otf", ".ttc"})
    if (ends(e)) return AssetKind::Font;
  for (const char* e : {".json", ".csv", ".tsv", ".txt", ".md"})
    if (ends(e)) return AssetKind::Data;
  return AssetKind::Other;
}

fs::path Project::path(const std::string& relative) const { return dir / fromUtf8(relative); }

bool isProjectFolder(const fs::path& dir) {
  std::error_code ec;
  return fs::is_regular_file(dir / kProjectFile, ec);
}

std::optional<Project> loadProject(const fs::path& dir, std::string* error) {
  auto fail = [&](std::string m) -> std::optional<Project> {
    if (error) *error = std::move(m);
    return std::nullopt;
  };
  std::string text;
  if (!readAll(dir / kProjectFile, text)) return fail("プロジェクトではありません（" + std::string(kProjectFile) + " がない）: " + toUtf8(dir));
  try {
    const json j = json::parse(text);
    if (j.value("format", "") != "devibe-project") return fail(std::string(kProjectFile) + " の format が devibe-project ではありません");
    Project p;
    p.dir = fs::absolute(dir).lexically_normal();
    p.name = j.value("name", toUtf8(p.dir.filename()));
    p.mainScene = j.value("mainScene", p.mainScene);
    p.engineVersion = j.value("engineVersion", "");
    return p;
  } catch (const std::exception& e) {
    return fail(std::string(kProjectFile) + " を読めません: " + e.what());
  }
}

bool saveProject(const Project& p, std::string* error) {
  const json j = {{"format", "devibe-project"},
                  {"version", 1},
                  {"name", p.name},
                  {"mainScene", p.mainScene},
                  {"engineVersion", p.engineVersion}};
  if (writeAll(p.dir / kProjectFile, j.dump(2) + "\n")) return true;
  if (error) *error = "書き込めません: " + toUtf8(p.dir / kProjectFile);
  return false;
}

std::optional<Project> createProject(const fs::path& dir, const std::string& name, const std::string& engineVersion,
                                     std::string* error) {
  std::error_code ec;
  if (fs::exists(dir, ec) && !fs::is_empty(dir, ec)) {
    if (error) *error = "このフォルダーにはもうファイルがあります。空のフォルダーか、新しい名前を選んでください: " + toUtf8(dir);
    return std::nullopt;
  }
  Project p;
  p.dir = fs::absolute(dir).lexically_normal();
  p.name = name;
  p.engineVersion = engineVersion;
  for (const FolderInfo& f : standardFolders()) fs::create_directories(p.dir / f.folder, ec);
  if (ec) {
    if (error) *error = "フォルダーを作れません: " + toUtf8(p.dir) + "（" + ec.message() + "）";
    return std::nullopt;
  }
  writeAll(p.dir / "README.md", kProjectReadme);
  writeAll(p.dir / ".gitignore", "/exports/\n");
  if (!saveProject(p, error)) return std::nullopt;
  // An empty stage (the ground and the player, nothing else) as the main scene, so the editor
  // opens straight into it instead of an unsaved sample.
  scene::SceneData stage;
  stage.objects.push_back(scene::makeDefaultObject(scene::PrefabKind::Player));
  if (!scene::saveSceneFile(toUtf8(p.path(p.mainScene)), stage, error)) return std::nullopt;
  return p;
}

std::vector<Asset> listAssets(const Project& project) {
  std::vector<Asset> out;
  std::error_code ec;
  for (const FolderInfo& f : standardFolders()) {
    const fs::path dir = project.dir / f.folder;
    if (!fs::is_directory(dir, ec)) continue;
    std::vector<Asset> here;
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (ec) break;
      if (!it->is_regular_file(ec)) continue;
      Asset a;
      a.relative = fs::relative(it->path(), project.dir, ec);
      a.kind = assetKindFromName(it->path());
      a.bytes = it->file_size(ec);
      here.push_back(std::move(a));
    }
    std::sort(here.begin(), here.end(), [](const Asset& x, const Asset& y) { return x.relative < y.relative; });
    out.insert(out.end(), here.begin(), here.end());
  }
  if (fs::is_regular_file(project.inputFile(), ec)) out.push_back({"input.json", AssetKind::Data, fs::file_size(project.inputFile(), ec)});
  return out;
}

// ---- recent projects ----

RecentProjects::RecentProjects(fs::path file) : file_(std::move(file)) {
  std::string text;
  if (!readAll(file_, text)) return;
  try {
    const json j = json::parse(text);
    for (const json& e : j.value("projects", json::array())) {
      RecentProject r;
      r.dir = fromUtf8(e.value("dir", ""));
      r.name = e.value("name", "");
      r.lastOpened = e.value("lastOpened", std::int64_t{0});
      if (!r.dir.empty()) items_.push_back(std::move(r));
    }
  } catch (const std::exception&) {
    items_.clear();  // a broken list is just forgotten
  }
}

fs::path RecentProjects::defaultFile() {
#if defined(_WIN32)
  if (const char* appData = std::getenv("APPDATA")) return fs::path(appData) / "DevibeEngine" / "recent_projects.json";
#elif defined(__APPLE__)
  if (const char* home = std::getenv("HOME"))
    return fs::path(home) / "Library" / "Application Support" / "DevibeEngine" / "recent_projects.json";
#else
  if (const char* config = std::getenv("XDG_CONFIG_HOME")) return fs::path(config) / "DevibeEngine" / "recent_projects.json";
  if (const char* home = std::getenv("HOME")) return fs::path(home) / ".config" / "DevibeEngine" / "recent_projects.json";
#endif
  return fs::path("recent_projects.json");
}

void RecentProjects::touch(const Project& project, std::int64_t now) {
  remove(project.dir);
  items_.insert(items_.begin(), RecentProject{project.dir, project.name, now});
  if (items_.size() > 20) items_.resize(20);
}

void RecentProjects::remove(const fs::path& dir) {
  const fs::path key = fs::absolute(dir).lexically_normal();
  std::erase_if(items_, [&](const RecentProject& r) { return fs::absolute(r.dir).lexically_normal() == key; });
}

bool RecentProjects::save() const {
  json list = json::array();
  for (const RecentProject& r : items_)
    list.push_back({{"dir", toUtf8(r.dir)}, {"name", r.name}, {"lastOpened", r.lastOpened}});
  return writeAll(file_, json{{"format", "devibe-recent-projects"}, {"projects", list}}.dump(2) + "\n");
}

}  // namespace devibe::project
