#include "devibe/project/editor_panels.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace devibe::project {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool hidden(const std::string& name) { return !name.empty() && name[0] == '.'; }

bool readJson(const fs::path& file, json& out, std::string* error) {
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    if (error) *error = "開けません: " + toUtf8(file);
    return false;
  }
  out = json::parse(in, nullptr, false);
  if (out.is_discarded()) {
    if (error) *error = "JSON として読めません: " + toUtf8(file);
    return false;
  }
  return true;
}

bool writeJson(const fs::path& file, const json& j, std::string* error) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out) {
    if (error) *error = "書き込めません: " + toUtf8(file);
    return false;
  }
  out << j.dump(2) << '\n';
  return static_cast<bool>(out);
}

// '*' any run of characters, '?' one character (both already lower case)
bool wildcard(const char* p, const char* s) {
  if (*p == '\0') return *s == '\0';
  if (*p == '*') return wildcard(p + 1, s) || (*s != '\0' && wildcard(p, s + 1));
  if (*s == '\0') return false;
  return (*p == '?' || *p == *s) && wildcard(p + 1, s + 1);
}

}  // namespace

std::string projectRelative(const Project& project, const fs::path& full) {
  std::error_code ec;
  const fs::path base = fs::weakly_canonical(fs::absolute(project.dir, ec), ec);
  const fs::path target = fs::weakly_canonical(fs::absolute(full, ec), ec);
  const fs::path rel = target.lexically_relative(base);
  if (rel.empty()) return "";
  const std::u8string g = rel.generic_u8string();
  const std::string s(g.begin(), g.end());
  if (s == "." || s.rfind("..", 0) == 0) return "";
  return s;
}

std::string displayPath(const std::string& relative) { return "project://" + relative; }

fs::path editorDataDir(const Project& project) { return project.dir / ".devibe"; }

// ---------------------------------------------------------------- Fast Scene

int FastSceneList::indexOf(const std::string& path) const {
  for (std::size_t i = 0; i < scenes.size(); ++i)
    if (scenes[i].path == path) return static_cast<int>(i);
  return -1;
}

bool FastSceneList::add(const std::string& path, const std::string& group) {
  if (path.empty() || indexOf(path) >= 0) return false;
  if (!group.empty()) addGroup(group);
  scenes.push_back(FastScene{path, group, false});
  return true;
}

bool FastSceneList::remove(int index) {
  if (index < 0 || index >= static_cast<int>(scenes.size())) return false;
  scenes.erase(scenes.begin() + index);
  return true;
}

bool FastSceneList::move(int index, int delta, const std::string* shownGroup) {
  if (index < 0 || index >= static_cast<int>(scenes.size()) || delta == 0) return false;
  auto shown = [&](int i) { return !shownGroup || scenes[static_cast<std::size_t>(i)].group == *shownGroup; };
  const int step = delta < 0 ? -1 : 1;
  int other = index + step;
  while (other >= 0 && other < static_cast<int>(scenes.size()) && !shown(other)) other += step;
  if (other < 0 || other >= static_cast<int>(scenes.size())) return false;
  std::swap(scenes[static_cast<std::size_t>(index)], scenes[static_cast<std::size_t>(other)]);
  return true;
}

int FastSceneList::removeChecked() {
  const auto before = scenes.size();
  std::erase_if(scenes, [](const FastScene& s) { return s.checked; });
  return static_cast<int>(before - scenes.size());
}

bool FastSceneList::addGroup(const std::string& name) {
  if (name.empty() || std::find(groups.begin(), groups.end(), name) != groups.end()) return false;
  groups.push_back(name);
  return true;
}

bool FastSceneList::removeGroup(const std::string& name) {
  const auto it = std::find(groups.begin(), groups.end(), name);
  if (it == groups.end()) return false;
  groups.erase(it);
  for (FastScene& s : scenes)
    if (s.group == name) s.group.clear();
  return true;
}

fs::path fastSceneFile(const Project& project) { return editorDataDir(project) / "fast_scenes.json"; }

bool loadFastScenes(const fs::path& file, FastSceneList& out, std::string* error) {
  out = FastSceneList{};
  json j;
  if (!readJson(file, j, error)) return false;
  if (j.contains("groups") && j["groups"].is_array())
    for (const auto& g : j["groups"])
      if (g.is_string()) out.addGroup(g.get<std::string>());
  if (j.contains("scenes") && j["scenes"].is_array()) {
    for (const auto& s : j["scenes"]) {
      if (!s.is_object() || !s.contains("path") || !s["path"].is_string()) continue;
      const std::string group = s.value("group", std::string());
      if (out.add(s["path"].get<std::string>(), group)) out.scenes.back().checked = s.value("checked", false);
    }
  }
  return true;
}

bool saveFastScenes(const fs::path& file, const FastSceneList& list, std::string* error) {
  json j;
  j["format"] = "devibe.fast_scenes";
  j["version"] = 1;
  j["groups"] = list.groups;
  j["scenes"] = json::array();
  for (const FastScene& s : list.scenes) j["scenes"].push_back({{"path", s.path}, {"group", s.group}, {"checked", s.checked}});
  return writeJson(file, j, error);
}

std::optional<std::string> duplicateSceneFile(const Project& project, const std::string& relative, std::string* error) {
  const fs::path src = project.dir / fromUtf8(relative);
  std::error_code ec;
  if (!fs::is_regular_file(src, ec)) {
    if (error) *error = "ファイルがありません: " + relative;
    return std::nullopt;
  }
  std::string name = toUtf8(src.filename());
  std::string ext;
  for (const char* e : {".scene.json", ".json"}) {
    const std::string s = e;
    if (name.size() > s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0) {
      ext = s;
      name.resize(name.size() - s.size());
      break;
    }
  }
  if (ext.empty()) {
    ext = toUtf8(src.extension());
    name = toUtf8(src.stem());
  }
  for (int n = 1; n < 1000; ++n) {
    const std::string candidate = name + (n == 1 ? "_copy" : "_copy" + std::to_string(n)) + ext;
    const fs::path dst = src.parent_path() / fromUtf8(candidate);
    if (fs::exists(dst, ec)) continue;
    if (!fs::copy_file(src, dst, ec)) {
      if (error) *error = "複製できません: " + ec.message();
      return std::nullopt;
    }
    return projectRelative(project, dst);
  }
  if (error) *error = "複製の名前が見つかりません";
  return std::nullopt;
}

fs::path thumbnailFile(const Project& project, const std::string& relative) {
  std::string flat = relative;
  for (std::size_t p = flat.find('/'); p != std::string::npos; p = flat.find('/', p)) flat.replace(p, 1, "__");
  return editorDataDir(project) / "cache" / "thumbnails" / fromUtf8(flat + ".png");
}

std::vector<std::uint8_t> makeThumbnail(const std::vector<std::uint8_t>& rgba, int width, int height, int w, int h) {
  std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4, 0);
  if (width <= 0 || height <= 0 || w <= 0 || h <= 0 || rgba.size() < static_cast<std::size_t>(width) * height * 4) return out;
  // the largest centered part of the source with the thumbnail's shape
  double cw = width, ch = width * static_cast<double>(h) / w;
  if (ch > height) {
    ch = height;
    cw = height * static_cast<double>(w) / h;
  }
  const double x0 = (width - cw) * 0.5, y0 = (height - ch) * 0.5;
  for (int ty = 0; ty < h; ++ty) {
    const int sy0 = static_cast<int>(y0 + ch * ty / h);
    const int sy1 = std::max(sy0 + 1, static_cast<int>(y0 + ch * (ty + 1) / h));
    for (int tx = 0; tx < w; ++tx) {
      const int sx0 = static_cast<int>(x0 + cw * tx / w);
      const int sx1 = std::max(sx0 + 1, static_cast<int>(x0 + cw * (tx + 1) / w));
      std::uint32_t sum[4] = {0, 0, 0, 0};
      std::uint32_t n = 0;
      for (int sy = sy0; sy < std::min(sy1, height); ++sy) {
        for (int sx = sx0; sx < std::min(sx1, width); ++sx) {
          const std::uint8_t* p = &rgba[(static_cast<std::size_t>(sy) * width + sx) * 4];
          for (int c = 0; c < 4; ++c) sum[c] += p[c];
          ++n;
        }
      }
      std::uint8_t* q = &out[(static_cast<std::size_t>(ty) * w + tx) * 4];
      for (int c = 0; c < 4; ++c) q[c] = static_cast<std::uint8_t>(n ? sum[c] / n : 0);
      q[3] = 255;
    }
  }
  return out;
}

// ---------------------------------------------------------------- FileSystem

void NavHistory::go(const std::string& place) {
  if (place == current()) return;
  items_.resize(pos_ + 1);
  items_.push_back(place);
  pos_ = items_.size() - 1;
}

bool NavHistory::back() {
  if (!canBack()) return false;
  --pos_;
  return true;
}

bool NavHistory::forward() {
  if (!canForward()) return false;
  ++pos_;
  return true;
}

std::optional<std::uint32_t> standardFolderColor(const std::string& topFolder) {
  static const std::map<std::string, std::uint32_t> colors = {
      {"scenes", 0xF5A63C}, {"ui", 0xB27CF0},    {"images", 0x6CC46C}, {"models", 0x4FA3F0},
      {"audio", 0x3EC9C0},  {"scripts", 0xF0D85A}, {"fonts", 0xF27BB0}, {"data", 0x9AA5B5},
      {"exports", 0x8A8F98}, {"materials", 0x40C040},
  };
  const auto it = colors.find(topFolder);
  if (it == colors.end()) return std::nullopt;
  return it->second;
}

const std::vector<NamedColor>& folderColorChoices() {
  static const std::vector<NamedColor> choices = {
      {0xE8574F, "赤", "Red"},     {0xF5A63C, "オレンジ", "Orange"}, {0xF0D85A, "黄", "Yellow"},
      {0x6CC46C, "緑", "Green"},   {0x3EC9C0, "青緑", "Teal"},     {0x4FA3F0, "青", "Blue"},
      {0xB27CF0, "紫", "Purple"},  {0xF27BB0, "ピンク", "Pink"},    {0x9AA5B5, "灰", "Gray"},
  };
  return choices;
}

std::optional<std::uint32_t> FolderColors::colorOf(const std::string& relativeFolder) const {
  std::string f = relativeFolder;
  while (!f.empty()) {
    if (const auto it = custom.find(f); it != custom.end()) return it->second;
    const auto slash = f.rfind('/');
    if (slash == std::string::npos) break;
    f.resize(slash);
  }
  if (relativeFolder.empty()) return std::nullopt;
  return standardFolderColor(relativeFolder.substr(0, relativeFolder.find('/')));
}

fs::path folderColorFile(const Project& project) { return editorDataDir(project) / "folder_colors.json"; }

bool loadFolderColors(const fs::path& file, FolderColors& out) {
  out = FolderColors{};
  json j;
  if (!readJson(file, j, nullptr) || !j.contains("folders") || !j["folders"].is_object()) return false;
  for (const auto& [folder, value] : j["folders"].items()) {
    if (!value.is_string()) continue;
    std::string hex = value.get<std::string>();
    if (!hex.empty() && hex[0] == '#') hex.erase(0, 1);
    if (hex.size() != 6) continue;
    char* end = nullptr;
    const unsigned long rgb = std::strtoul(hex.c_str(), &end, 16);
    if (end && *end == '\0') out.custom[folder] = static_cast<std::uint32_t>(rgb);
  }
  return true;
}

bool saveFolderColors(const fs::path& file, const FolderColors& colors) {
  json j;
  j["format"] = "devibe.folder_colors";
  j["folders"] = json::object();
  for (const auto& [folder, rgb] : colors.custom) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%06X", static_cast<unsigned>(rgb & 0xFFFFFF));
    j["folders"][folder] = buf;
  }
  return writeJson(file, j, nullptr);
}

bool matchesFilter(const std::string& name, const std::string& filter) {
  const std::string n = lower(name);
  std::istringstream words(lower(filter));
  std::string w;
  while (words >> w) {
    if (w.find_first_of("*?") != std::string::npos) {
      if (!wildcard(w.c_str(), n.c_str())) return false;
    } else if (n.find(w) == std::string::npos) {
      return false;
    }
  }
  return true;
}

std::vector<DirEntry> listFolder(const Project& project, const std::string& relativeFolder) {
  std::vector<DirEntry> out;
  const fs::path dir = relativeFolder.empty() ? project.dir : project.dir / fromUtf8(relativeFolder);
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string name = toUtf8(e.path().filename());
    if (hidden(name)) continue;
    DirEntry d;
    d.name = name;
    d.relative = relativeFolder.empty() ? name : relativeFolder + "/" + name;
    d.isDir = e.is_directory(ec);
    if (!d.isDir) d.bytes = e.file_size(ec);
    out.push_back(std::move(d));
  }
  std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) {
    if (a.isDir != b.isDir) return a.isDir;
    return lower(a.name) < lower(b.name);
  });
  return out;
}

std::vector<DirEntry> findFiles(const Project& project, const std::string& filter, std::size_t limit) {
  std::vector<DirEntry> out;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(project.dir, ec); it != fs::recursive_directory_iterator();
       it.increment(ec)) {
    if (ec) break;
    const std::string name = toUtf8(it->path().filename());
    if (hidden(name)) {
      if (it->is_directory(ec)) it.disable_recursion_pending();
      continue;
    }
    if (it->is_directory(ec) || !matchesFilter(name, filter)) continue;
    DirEntry d;
    d.name = name;
    d.relative = projectRelative(project, it->path());
    d.bytes = it->file_size(ec);
    out.push_back(std::move(d));
    if (out.size() >= limit) break;
  }
  std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) { return lower(a.relative) < lower(b.relative); });
  return out;
}

}  // namespace devibe::project
