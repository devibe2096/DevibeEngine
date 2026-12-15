#include "devibe/packaging/settings.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/core/image_io.h"

namespace devibe::packaging {

namespace fs = std::filesystem;
using json = nlohmann::json;

fs::path pathFromUtf8(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string pathToUtf8(const fs::path& path) {
  const std::u8string s = path.generic_u8string();
  return {s.begin(), s.end()};
}

namespace {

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
  fs::path tmp = p;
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

bool allDigits(const std::string& s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

bool isAscii(const std::string& s) {
  return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x80; });
}

// CON, NUL, COM1 ... cannot be file names on Windows (with or without an extension).
bool isReservedName(const std::string& name) {
  std::string base = lower(name.substr(0, name.find('.')));
  for (const char* r : {"con", "prn", "aux", "nul"})
    if (base == r) return true;
  if (base.size() == 4 && (base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0) && std::isdigit(static_cast<unsigned char>(base[3])))
    return true;
  return false;
}

bool isBadFileChar(unsigned char c) {
  return c < 0x20 || c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
}

bool isInside(const fs::path& child, const fs::path& parent) {
  const fs::path rel = child.lexically_normal().lexically_relative(parent.lexically_normal());
  return !rel.empty() && *rel.begin() != ".." && !rel.is_absolute();
}

}  // namespace

bool PackageSettings::operator==(const PackageSettings& o) const {
  return appName == o.appName && exeName == o.exeName && version == o.version && company == o.company &&
         copyright == o.copyright && description == o.description && icon == o.icon && windowWidth == o.windowWidth &&
         windowHeight == o.windowHeight && fullscreen == o.fullscreen && resizable == o.resizable && vsync == o.vsync &&
         exclude == o.exclude && extraFiles == o.extraFiles && readme == o.readme && outputDir == o.outputDir &&
         makeZip == o.makeZip && makeInstaller == o.makeInstaller && smokeTest == o.smokeTest &&
         steam.enabled == o.steam.enabled && steam.appId == o.steam.appId && steam.depotId == o.steam.depotId &&
         steam.branch == o.steam.branch && steam.description == o.steam.description;
}

const std::vector<std::string>& defaultExcludes() {
  // files people keep beside the finished ones while working, and notes for the makers
  static const std::vector<std::string> patterns = {
      "*.psd", "*.clip", "*.kra", "*.xcf", "*.aseprite", "*.ase", "*.blend", "*.blend1",
      "*.bak", "*.tmp", "*.md", "README*", "Thumbs.db", "desktop.ini",
  };
  return patterns;
}

PackageSettings defaultSettings(const project::Project& project) {
  PackageSettings s;
  s.appName = project.name;
  // the folder name is the safest guess for a file name (the project name is often Japanese)
  const std::string folder = pathToUtf8(project.dir.filename());
  s.exeName = safeFileName(isAscii(folder) && !folder.empty() ? folder : std::string("Game"));
  s.exclude = defaultExcludes();
  return s;
}

bool loadSettings(const project::Project& project, PackageSettings& out, std::string* error) {
  out = defaultSettings(project);
  std::string text;
  if (!readAll(project.dir / kSettingsFile, text)) return true;  // never saved: the defaults
  try {
    const json j = json::parse(text);
    if (j.value("format", "") != "devibe-package") {
      if (error) *error = std::string(kSettingsFile) + " の format が devibe-package ではありません";
      return false;
    }
    if (const auto a = j.find("app"); a != j.end()) {
      out.appName = a->value("name", out.appName);
      out.exeName = a->value("executable", out.exeName);
      out.version = a->value("version", out.version);
      out.company = a->value("company", out.company);
      out.copyright = a->value("copyright", out.copyright);
      out.description = a->value("description", out.description);
      out.icon = a->value("icon", out.icon);
    }
    if (const auto w = j.find("window"); w != j.end()) {
      out.windowWidth = w->value("width", out.windowWidth);
      out.windowHeight = w->value("height", out.windowHeight);
      out.fullscreen = w->value("fullscreen", out.fullscreen);
      out.resizable = w->value("resizable", out.resizable);
      out.vsync = w->value("vsync", out.vsync);
    }
    if (const auto f = j.find("files"); f != j.end()) {
      out.exclude = f->value("exclude", out.exclude);
      out.extraFiles = f->value("extra", out.extraFiles);
      out.readme = f->value("readme", out.readme);
    }
    if (const auto o = j.find("output"); o != j.end()) {
      out.outputDir = o->value("dir", out.outputDir);
      out.makeZip = o->value("zip", out.makeZip);
      out.makeInstaller = o->value("installer", out.makeInstaller);
      out.smokeTest = o->value("smokeTest", out.smokeTest);
    }
    if (const auto s = j.find("steam"); s != j.end()) {
      out.steam.enabled = s->value("enabled", out.steam.enabled);
      out.steam.appId = s->value("appId", out.steam.appId);
      out.steam.depotId = s->value("depotId", out.steam.depotId);
      out.steam.branch = s->value("branch", out.steam.branch);
      out.steam.description = s->value("description", out.steam.description);
    }
    return true;
  } catch (const std::exception& e) {
    out = defaultSettings(project);
    if (error) *error = std::string(kSettingsFile) + " を読めません: " + e.what();
    return false;
  }
}

bool saveSettings(const project::Project& project, const PackageSettings& s, std::string* error) {
  json j;
  j["format"] = "devibe-package";
  j["version"] = 1;
  j["app"] = {{"name", s.appName},       {"executable", s.exeName},       {"version", s.version}, {"company", s.company},
              {"copyright", s.copyright}, {"description", s.description}, {"icon", s.icon}};
  j["window"] = {{"width", s.windowWidth},
                 {"height", s.windowHeight},
                 {"fullscreen", s.fullscreen},
                 {"resizable", s.resizable},
                 {"vsync", s.vsync}};
  j["files"] = {{"exclude", s.exclude}, {"extra", s.extraFiles}, {"readme", s.readme}};
  j["output"] = {{"dir", s.outputDir}, {"zip", s.makeZip}, {"installer", s.makeInstaller}, {"smokeTest", s.smokeTest}};
  j["steam"] = {{"enabled", s.steam.enabled},
                {"appId", s.steam.appId},
                {"depotId", s.steam.depotId},
                {"branch", s.steam.branch},
                {"description", s.steam.description}};
  if (!writeAll(project.dir / kSettingsFile, j.dump(2) + "\n")) {
    if (error) *error = std::string(kSettingsFile) + " を書けません";
    return false;
  }
  return true;
}

bool parseVersion(const std::string& text, std::array<std::uint16_t, 4>& out) {
  out = {0, 0, 0, 0};
  if (text.empty()) return false;
  std::size_t part = 0, digits = 0;
  unsigned long value = 0;
  for (std::size_t i = 0; i <= text.size(); ++i) {
    const char c = i < text.size() ? text[i] : '.';
    if (std::isdigit(static_cast<unsigned char>(c))) {
      value = value * 10 + static_cast<unsigned long>(c - '0');
      if (++digits > 5 || value > 65535) return false;
    } else if (c == '.') {
      if (digits == 0 || part >= 4) return false;
      out[part++] = static_cast<std::uint16_t>(value);
      value = 0;
      digits = 0;
    } else {
      return false;
    }
  }
  return true;
}

bool isSafeFileName(const std::string& s) {
  if (s.empty() || s.size() > 120 || isReservedName(s)) return false;
  if (s.back() == '.' || s.back() == ' ' || s.front() == ' ') return false;
  return std::none_of(s.begin(), s.end(), isBadFileChar);
}

std::string safeFileName(const std::string& utf8) {
  std::string out;
  for (unsigned char c : utf8) out.push_back(isBadFileChar(c) ? '_' : static_cast<char>(c));
  while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  if (out.size() > 120) out.resize(120);
  if (out.empty() || isReservedName(out)) out = "Game";
  return out;
}

bool globMatch(const std::string& patternIn, const std::string& nameIn) {
  const std::string p = lower(patternIn), n = lower(nameIn);
  std::size_t pi = 0, ni = 0, star = std::string::npos, mark = 0;
  while (ni < n.size()) {
    if (pi < p.size() && (p[pi] == '?' || p[pi] == n[ni])) {
      ++pi;
      ++ni;
    } else if (pi < p.size() && p[pi] == '*') {
      star = pi++;
      mark = ni;
    } else if (star != std::string::npos) {
      pi = star + 1;
      ni = ++mark;
    } else {
      return false;
    }
  }
  while (pi < p.size() && p[pi] == '*') ++pi;
  return pi == p.size();
}

fs::path outputRoot(const project::Project& project, const PackageSettings& s) {
  const fs::path dir = pathFromUtf8(s.outputDir);
  const fs::path base = dir.is_absolute() ? dir : project.dir / dir;
  return (base / pathFromUtf8(safeFileName(s.version))).lexically_normal();
}

std::vector<ContentFile> collectContent(const project::Project& project, const PackageSettings& s) {
  std::vector<ContentFile> out;
  std::error_code ec;
  const fs::path outDir = [&] {
    const fs::path dir = pathFromUtf8(s.outputDir);
    return (dir.is_absolute() ? dir : project.dir / dir).lexically_normal();
  }();
  auto excluded = [&](const std::string& name, const std::string& relative) {
    if (name.empty() || name[0] == '.') return true;  // .gitkeep, .gitignore, .DS_Store ...
    for (const std::string& pattern : s.exclude) {
      if (pattern.empty()) continue;
      if (globMatch(pattern, name) || globMatch(pattern, relative)) return true;
    }
    return false;
  };
  auto add = [&](const fs::path& file) {
    const std::string relative = pathToUtf8(file.lexically_relative(project.dir));
    if (excluded(pathToUtf8(file.filename()), relative)) return;
    ContentFile c;
    c.source = file;
    c.relative = relative;
    c.bytes = fs::file_size(file, ec);
    if (ec) c.bytes = 0;
    out.push_back(std::move(c));
  };
  for (const char* name : {project::kProjectFile, "input.json"}) {
    const fs::path f = project.dir / name;
    if (fs::is_regular_file(f, ec)) add(f);
  }
  for (const project::FolderInfo& folder : project::standardFolders()) {
    const fs::path dir = project.dir / folder.folder;
    if (!fs::is_directory(dir, ec)) continue;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
      const fs::path p = it->path();
      const std::string name = pathToUtf8(p.filename());
      if (it->is_directory(ec)) {
        // hidden folders and the output folder (if someone put it inside) are not walked into
        if ((!name.empty() && name[0] == '.') || p.lexically_normal() == outDir) it.disable_recursion_pending();
        continue;
      }
      if (it->is_regular_file(ec)) add(p);
    }
  }
  std::sort(out.begin(), out.end(), [](const ContentFile& a, const ContentFile& b) { return a.relative < b.relative; });
  return out;
}

std::vector<Issue> validate(const project::Project& project, const PackageSettings& s) {
  std::vector<Issue> out;
  auto error = [&](const char* field, std::string text) { out.push_back({Severity::Error, field, std::move(text)}); };
  auto warn = [&](const char* field, std::string text) { out.push_back({Severity::Warning, field, std::move(text)}); };
  std::error_code ec;

  if (s.appName.empty()) error("appName", "アプリ名を入れてください");
  else if (s.appName.size() > 120) error("appName", "アプリ名が長すぎます");

  if (s.exeName.empty()) {
    error("exeName", "実行ファイル名を入れてください");
  } else if (lower(s.exeName).size() > 4 && lower(s.exeName).rfind(".exe") == s.exeName.size() - 4) {
    error("exeName", ".exe は書かなくてかまいません（自動で付きます）");
  } else if (!isSafeFileName(s.exeName)) {
    error("exeName", "ファイル名に使えない文字があります（\\ / : * ? \" < > | など）");
  } else if (!isAscii(s.exeName)) {
    warn("exeName", "半角の英数字にしておくと、海外の PC や古い展開ソフトでも文字化けしません");
  } else if (s.exeName.find(' ') != std::string::npos) {
    warn("exeName", "空白のない名前のほうが、コマンドや Steam の起動設定で扱いやすくなります");
  }

  std::array<std::uint16_t, 4> v{};
  if (!parseVersion(s.version, v)) error("version", "バージョンは 1.0.0 のように、数字をドットで区切って書きます（4 つまで）");

  if (s.company.empty()) warn("company", "作者名（サークル名・会社名）が空です。exe のプロパティとインストーラーに出ます");

  if (s.icon.empty()) {
    warn("icon", "アイコンが未設定です。Devibe Engine のアイコンのまま書き出されます");
  } else {
    const fs::path file = project.path(s.icon);
    const std::string ext = lower(pathToUtf8(file.extension()));
    if (!fs::is_regular_file(file, ec)) {
      error("icon", "アイコンの画像が見つかりません: " + s.icon);
    } else if (ext != ".png") {
      error("icon", "アイコンは PNG にしてください（256×256 以上の正方形がおすすめ）");
    } else {
      int w = 0, h = 0;
      std::vector<std::uint8_t> rgba;
      if (!loadImage(pathToUtf8(file), w, h, rgba)) error("icon", "アイコンの画像を読めません: " + s.icon);
      else if (w != h) warn("icon", "アイコンが正方形ではありません（" + std::to_string(w) + "×" + std::to_string(h) + "）。余白を足して正方形にします");
      else if (w < 256) warn("icon", "アイコンが小さめです（" + std::to_string(w) + "×" + std::to_string(h) + "）。256×256 以上だと大きく表示してもきれいです");
    }
  }

  if (s.windowWidth < 320 || s.windowWidth > 7680) error("windowWidth", "幅は 320〜7680 にしてください");
  if (s.windowHeight < 240 || s.windowHeight > 4320) error("windowHeight", "高さは 240〜4320 にしてください");

  if (!fs::is_regular_file(project.path(project.mainScene), ec))
    error("mainScene", "はじめに開くシーンがありません: " + project.mainScene + "（エディターでシーンを保存してください）");

  if (s.outputDir.empty()) {
    error("outputDir", "書き出し先のフォルダーを入れてください");
  } else {
    const fs::path dir = pathFromUtf8(s.outputDir);
    const fs::path full = (dir.is_absolute() ? dir : project.dir / dir).lexically_normal();
    if (full == project.dir.lexically_normal()) {
      error("outputDir", "プロジェクトのフォルダーそのものは書き出し先にできません");
    } else {
      for (const project::FolderInfo& f : project::standardFolders()) {
        const fs::path standard = project.dir / f.folder;
        if (full == standard.lexically_normal() || isInside(full, standard))
          error("outputDir", std::string("素材のフォルダー（") + f.folder + "）の中には書き出せません");
      }
    }
  }

  for (const std::string& extra : s.extraFiles) {
    if (extra.empty()) continue;
    if (!fs::is_regular_file(project.path(extra), ec)) error("extraFiles", "同梱するファイルが見つかりません: " + extra);
  }

  std::uintmax_t total = 0;
  for (const ContentFile& c : collectContent(project, s)) total += c.bytes;
  if ((s.makeZip || s.makeInstaller) && total > 3800ull * 1024 * 1024)
    error("makeZip", "データが 3.8 GB を超えています。zip とインストーラーは 4 GB までです（Steam とフォルダーは書き出せます）");

  if (s.steam.enabled) {
    if (!allDigits(s.steam.appId)) error("steam.appId", "App ID は数字です（Steamworks のアプリ管理ページにあります）");
    if (!allDigits(s.steam.depotId)) error("steam.depotId", "Depot ID は数字です（ふつうは App ID + 1）");
    const std::string b = lower(s.steam.branch);
    if (b == "default" || b == "public")
      warn("steam.branch", "default ブランチは SteamPipe からは公開できません。空にして書き出し、公開は Steamworks のサイトで行います");
    else if (!b.empty() && !std::all_of(b.begin(), b.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; }))
      error("steam.branch", "ブランチ名は半角の英数字・_・- だけにしてください");
  }
  return out;
}

bool hasErrors(const std::vector<Issue>& issues) {
  return std::any_of(issues.begin(), issues.end(), [](const Issue& i) { return i.severity == Severity::Error; });
}

const Issue* issueFor(const std::vector<Issue>& issues, const std::string& field) {
  const Issue* found = nullptr;
  for (const Issue& i : issues) {
    if (i.field != field) continue;
    if (i.severity == Severity::Error) return &i;
    if (!found) found = &i;
  }
  return found;
}

bool loadGameInfo(const fs::path& file, GameInfo& out, std::string* error) {
  out = GameInfo{};
  std::string text;
  if (!readAll(file, text)) {
    if (error) *error = std::string(kGameFile) + " を読めません";
    return false;
  }
  try {
    const json j = json::parse(text);
    if (j.value("format", "") != "devibe-game") {
      if (error) *error = std::string(kGameFile) + " の format が devibe-game ではありません";
      return false;
    }
    out.name = j.value("name", "Game");
    out.appVersion = j.value("appVersion", "");
    out.company = j.value("company", "");
    out.saveFolder = safeFileName(j.value("saveFolder", out.name));
    out.dataDir = j.value("data", out.dataDir);
    if (const auto w = j.find("window"); w != j.end()) {
      out.windowWidth = std::clamp(w->value("width", out.windowWidth), 320, 7680);
      out.windowHeight = std::clamp(w->value("height", out.windowHeight), 240, 4320);
      out.fullscreen = w->value("fullscreen", out.fullscreen);
      out.resizable = w->value("resizable", out.resizable);
      out.vsync = w->value("vsync", out.vsync);
    }
    return true;
  } catch (const std::exception& e) {
    if (error) *error = std::string(kGameFile) + " を読めません: " + e.what();
    return false;
  }
}

std::string formatBytes(std::uintmax_t bytes) {
  char buf[48];
  const double b = static_cast<double>(bytes);
  if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
  else if (bytes < 1024ull * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", b / 1024.0);
  else if (bytes < 1024ull * 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f MB", b / (1024.0 * 1024.0));
  else std::snprintf(buf, sizeof(buf), "%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
  return buf;
}

}  // namespace devibe::packaging
