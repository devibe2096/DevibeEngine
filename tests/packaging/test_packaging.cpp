// Packaging, the parts that need no window: settings and their checks, which files go in, zip,
// icon, version information, Steam scripts, the installer's wrapping.
#include <filesystem>
#include <fstream>
#include <string>

#include "devibe/packaging/exe_resources.h"
#include "devibe/packaging/icon.h"
#include "devibe/packaging/installer.h"
#include "devibe/packaging/packager.h"
#include "devibe/packaging/pe_imports.h"
#include "devibe/packaging/settings.h"
#include "devibe/packaging/steam.h"
#include "devibe/packaging/zip.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::packaging;
namespace fs = std::filesystem;

namespace {

// Print each result at once: if a test ever crashes, the lines before it are not lost.
const int kUnbuffered = std::setvbuf(stdout, nullptr, _IONBF, 0);

fs::path scratch(const char* name) {
  const fs::path dir = fs::path(DEVIBE_BINARY_DIR) / "packaging_unit" / name;
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

void writeFile(const fs::path& file, const std::string& text) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  std::ofstream f(file, std::ios::binary);
  f << text;
}

project::Project makeProject(const char* name) {
  std::string error;
  const auto p = project::createProject(scratch(name) / "MyGame", "テストのゲーム", "0.1", &error);
  if (!p) std::printf("    createProject: %s\n", error.c_str());
  return p.value_or(project::Project{});
}

bool hasIssue(const std::vector<Issue>& issues, const char* field, Severity severity) {
  for (const Issue& i : issues)
    if (i.field == field && i.severity == severity) return true;
  return false;
}

}  // namespace

TEST_CASE(version_numbers) {
  std::array<std::uint16_t, 4> v{};
  CHECK(parseVersion("1.2.3", v) && v[0] == 1 && v[1] == 2 && v[2] == 3 && v[3] == 0);
  CHECK(parseVersion("10", v) && v[0] == 10);
  CHECK(parseVersion("1.0.0.65535", v) && v[3] == 65535);
  CHECK(!parseVersion("", v));
  CHECK(!parseVersion("1.2.", v));
  CHECK(!parseVersion("1..2", v));
  CHECK(!parseVersion("1.2.3.4.5", v));
  CHECK(!parseVersion("1.0-beta", v));
  CHECK(!parseVersion("1.70000", v));
}

TEST_CASE(file_names_and_patterns) {
  CHECK(isSafeFileName("MyGame"));
  CHECK(isSafeFileName("わたしのゲーム"));
  CHECK(!isSafeFileName("My:Game"));
  CHECK(!isSafeFileName("a/b"));
  CHECK(!isSafeFileName("name."));
  CHECK(!isSafeFileName("CON"));
  CHECK(!isSafeFileName("com1.txt"));
  CHECK(safeFileName("My:Game?") == "My_Game_");
  CHECK(safeFileName("") == "Game");
  CHECK(globMatch("*.psd", "hero.PSD"));
  CHECK(globMatch("README*", "readme.txt"));
  CHECK(globMatch("a?c", "abc"));
  CHECK(!globMatch("a?c", "abbc"));
  CHECK(globMatch("*", ""));
  CHECK(!globMatch("*.psd", "hero.psd.png"));
  CHECK(formatBytes(512) == "512 B");
  CHECK(formatBytes(1536) == "1.5 KB");
  CHECK(formatElapsed(7.9) == "0:07");
  CHECK(formatElapsed(155.0) == "2:35");
}

TEST_CASE(settings_save_and_load) {
  const project::Project p = makeProject("settings");
  PackageSettings s;
  CHECK(loadSettings(p, s));  // no file yet: the defaults
  CHECK(s.appName == "テストのゲーム");
  CHECK(s.exeName == "MyGame");
  CHECK(!s.exclude.empty());

  s.appName = "ねこの冒険";
  s.exeName = "NekoAdventure";
  s.version = "1.4.2";
  s.company = "ねこ工房";
  s.copyright = "(C) 2026 ねこ工房";
  s.icon = "images/icon.png";
  s.windowWidth = 1920;
  s.windowHeight = 1080;
  s.fullscreen = true;
  s.resizable = false;
  s.exclude = {"*.psd", "work_*"};
  s.extraFiles = {"data/manual.txt"};
  s.makeInstaller = true;
  s.steam.enabled = true;
  s.steam.appId = "1234560";
  s.steam.depotId = "1234561";
  s.steam.branch = "beta";
  CHECK(saveSettings(p, s));
  CHECK(fs::exists(p.dir / kSettingsFile));
  PackageSettings back;
  CHECK(loadSettings(p, back));
  CHECK(back == s);

  writeFile(p.dir / kSettingsFile, "{ not json");
  std::string error;
  CHECK(!loadSettings(p, back, &error));
  CHECK(!error.empty());
  CHECK(back.appName == "テストのゲーム");  // a broken file leaves usable defaults
}

TEST_CASE(checks_find_what_is_wrong) {
  const project::Project p = makeProject("checks");
  PackageSettings s = defaultSettings(p);
  s.company = "Tester";
  auto issues = validate(p, s);
  CHECK(!hasErrors(issues));
  CHECK(hasIssue(issues, "icon", Severity::Warning));  // no icon chosen: allowed, but said

  s.exeName = "My/Game";
  s.version = "one";
  s.windowWidth = 10;
  s.icon = "images/none.png";
  s.outputDir = "scenes/out";
  s.extraFiles = {"nothing.txt"};
  s.steam.enabled = true;
  s.steam.appId = "abc";
  s.steam.branch = "default";
  issues = validate(p, s);
  CHECK(hasIssue(issues, "exeName", Severity::Error));
  CHECK(hasIssue(issues, "version", Severity::Error));
  CHECK(hasIssue(issues, "windowWidth", Severity::Error));
  CHECK(hasIssue(issues, "icon", Severity::Error));
  CHECK(hasIssue(issues, "outputDir", Severity::Error));
  CHECK(hasIssue(issues, "extraFiles", Severity::Error));
  CHECK(hasIssue(issues, "steam.appId", Severity::Error));
  CHECK(hasIssue(issues, "steam.depotId", Severity::Error));
  CHECK(hasIssue(issues, "steam.branch", Severity::Warning));
  CHECK(issueFor(issues, "exeName") != nullptr);
  CHECK(issueFor(issues, "appName") == nullptr);

  // a project whose first scene is gone cannot be exported
  s = defaultSettings(p);
  std::error_code ec;
  fs::remove(p.path(p.mainScene), ec);
  CHECK(hasIssue(validate(p, s), "mainScene", Severity::Error));
}

TEST_CASE(only_game_files_go_in) {
  const project::Project p = makeProject("content");
  writeFile(p.dir / "images" / "hero.png", "png");
  writeFile(p.dir / "images" / "hero.psd", "work file");
  writeFile(p.dir / "images" / "deep" / "tile.png", "png");
  writeFile(p.dir / "data" / pathFromUtf8("日本語の表.csv"), "a,b");
  writeFile(p.dir / "audio" / ".gitkeep", "");
  writeFile(p.dir / ".devibe" / "fast_scenes.json", "{}");
  writeFile(p.dir / "exports" / "main" / "scene.gltf", "{}");
  writeFile(p.dir / "builds" / "1.0.0" / "windows" / "x.exe", "old build");
  writeFile(p.dir / "notes.txt", "outside the standard folders");
  PackageSettings s = defaultSettings(p);
  const auto files = collectContent(p, s);
  auto has = [&](const char* relative) {
    for (const auto& f : files)
      if (f.relative == relative) return true;
    return false;
  };
  CHECK(has("project.devibe.json"));
  CHECK(has("input.json") || !fs::exists(p.dir / "input.json"));
  CHECK(has("scenes/main.scene.json"));
  CHECK(has("images/hero.png"));
  CHECK(has("images/deep/tile.png"));
  CHECK(has("data/日本語の表.csv"));
  CHECK(!has("images/hero.psd"));
  CHECK(!has("audio/.gitkeep"));
  CHECK(!has(".devibe/fast_scenes.json"));
  CHECK(!has("exports/main/scene.gltf"));
  CHECK(!has("builds/1.0.0/windows/x.exe"));
  CHECK(!has("notes.txt"));
  CHECK(!has("README.md"));
  s.exclude = {"images/deep/*"};
  bool deep = false;
  for (const auto& f : collectContent(p, s)) deep = deep || f.relative == "images/deep/tile.png";
  CHECK(!deep);
  CHECK(outputRoot(p, s) == (p.dir / "builds" / "1.0.0").lexically_normal());
}

TEST_CASE(zip_round_trip) {
  const fs::path dir = scratch("zip");
  std::string text;
  for (int i = 0; i < 4000; ++i) text += "Devibe Engine packaging test line " + std::to_string(i % 17) + "\n";
  std::string noise;  // does not get smaller
  std::uint32_t seed = 7;
  for (int i = 0; i < 20000; ++i) {
    seed = seed * 1664525u + 1013904223u;
    noise.push_back(static_cast<char>(seed >> 24));
  }
  writeFile(dir / "src" / "text.txt", text);
  writeFile(dir / "src" / "noise.bin", noise);
  writeFile(dir / "src" / "empty.txt", "");
  writeFile(dir / "src" / pathFromUtf8("日本語.txt"), "こんにちは");

  const fs::path file = dir / "test.zip";
  {
    ZipWriter zip(file);
    CHECK(zip.ok());
    CHECK(zip.addFile("Game/text.txt", dir / "src" / "text.txt"));
    CHECK(zip.addFile("Game/noise.bin", dir / "src" / "noise.bin"));
    CHECK(zip.addFile("Game/empty.txt", dir / "src" / "empty.txt"));
    CHECK(zip.addFile("Game/data/日本語.txt", dir / "src" / pathFromUtf8("日本語.txt")));
    CHECK(zip.addData("Game/made.txt", {'a', 'b', 'c'}));
    CHECK(!zip.addFile("Game/missing.txt", dir / "src" / "missing.txt"));
    CHECK(!zip.ok());  // a failure is remembered
  }
  {
    ZipWriter zip(file);
    CHECK(zip.addFile("Game/text.txt", dir / "src" / "text.txt"));
    CHECK(zip.addFile("Game/noise.bin", dir / "src" / "noise.bin"));
    CHECK(zip.addFile("Game/empty.txt", dir / "src" / "empty.txt"));
    CHECK(zip.addFile("Game/data/日本語.txt", dir / "src" / pathFromUtf8("日本語.txt")));
    CHECK(zip.addData("Game/made.txt", {'a', 'b', 'c'}));
    CHECK(zip.finish());
    CHECK(zip.fileCount() == 5);
  }
  std::vector<ZipEntry> entries;
  std::string error;
  CHECK(readZipDirectory(file, entries, &error));
  CHECK(entries.size() == 5);
  if (entries.size() == 5) {
    CHECK(entries[0].name == "Game/text.txt");
    CHECK(entries[0].method == 8);                              // squeezed
    CHECK(entries[0].compressedSize < entries[0].size / 4);
    CHECK(entries[1].method == 0);                              // noise: stored as it is
    CHECK(entries[3].name == "Game/data/日本語.txt");
    std::vector<std::uint8_t> bytes;
    CHECK(readZipEntry(file, entries[0], bytes, &error) && std::string(bytes.begin(), bytes.end()) == text);
    CHECK(readZipEntry(file, entries[1], bytes, &error) && std::string(bytes.begin(), bytes.end()) == noise);
    CHECK(readZipEntry(file, entries[2], bytes, &error) && bytes.empty());
    CHECK(readZipEntry(file, entries[3], bytes, &error) && std::string(bytes.begin(), bytes.end()) == "こんにちは");
    CHECK(readZipEntry(file, entries[4], bytes, &error) && std::string(bytes.begin(), bytes.end()) == "abc");
  }
  const std::uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(crc32(check, 9) == 0xCBF43926u);  // the usual test value for this checksum

  // a damaged file is noticed
  {
    std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
    f.seekg(60);
    const char was = static_cast<char>(f.get());
    f.seekp(60);
    f.put(static_cast<char>(~was));
  }
  std::vector<std::uint8_t> bytes;
  CHECK(!entries.empty() && !readZipEntry(file, entries[0], bytes, &error));
  CHECK(!readZipDirectory(dir / "src" / "text.txt", entries, &error));
}

TEST_CASE(icon_sizes) {
  const int w = 300, h = 200;  // not square: padded
  std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * w + x) * 4];
      p[0] = static_cast<std::uint8_t>(x * 255 / w);
      p[1] = static_cast<std::uint8_t>(y * 255 / h);
      p[2] = 200;
      p[3] = 255;
    }
  }
  int side = 0;
  const auto square = padToSquare(rgba, w, h, side);
  CHECK(side == 300);
  CHECK(square.size() == 300u * 300u * 4u);
  CHECK(square[3] == 0);                                              // the top margin is see-through
  CHECK(square[(150u * 300u + 150u) * 4u + 3u] == 255);                // the middle is the picture

  const auto small = resizeRgba(square, side, side, 16, 16);
  CHECK(small.size() == 16u * 16u * 4u);
  CHECK(small[(8u * 16u + 8u) * 4u + 2u] == 200);                      // blue stays 200 where the picture is solid

  const auto images = buildIconImages(rgba, w, h);
  CHECK(images.size() == 6);
  if (images.size() == 6) {
    CHECK(images[0].size == 256);
    CHECK(images[0].data.size() > 8 && images[0].data[1] == 'P' && images[0].data[2] == 'N' && images[0].data[3] == 'G');
    CHECK(images[5].size == 16);
    CHECK(images[5].data.size() == 40u + 16u * 16u * 4u + 16u * 4u);  // header, pixels, mask
    const auto ico = buildIco(images);
    CHECK(ico.size() > 6 && ico[2] == 1 && ico[4] == 6);
    std::size_t total = 6 + 16 * 6;
    for (const auto& i : images) total += i.data.size();
    CHECK(ico.size() == total);
  }
  CHECK(buildIconImages({}, 0, 0).empty());
}

TEST_CASE(version_resource_layout) {
  ExeInfo info;
  info.productName = "ねこの冒険";
  info.companyName = "ねこ工房";
  info.version = "1.4.2";
  info.versionNumbers = {1, 4, 2, 0};
  info.originalFilename = "Neko.exe";
  const auto bytes = buildVersionResource(info);
  CHECK(bytes.size() > 200);
  // the first word is the size of the whole block; then the fixed part's size (52) and "binary"
  CHECK((bytes[0] | (bytes[1] << 8)) == static_cast<int>(bytes.size()));
  CHECK(bytes[2] == 52 && bytes[4] == 0);
  CHECK(bytes[6] == 'V' && bytes[8] == 'S' && bytes[10] == '_');
  // the fixed part starts on a 4-byte boundary after the key and carries the signature and 1.4.2.0
  const std::size_t fixed = 40;
  CHECK(bytes[fixed] == 0xBD && bytes[fixed + 1] == 0x04 && bytes[fixed + 2] == 0xEF && bytes[fixed + 3] == 0xFE);
  CHECK(bytes[fixed + 8] == 4 && bytes[fixed + 10] == 1 && bytes[fixed + 14] == 2);
}

TEST_CASE(steam_scripts) {
  SteamSettings st;
  st.appId = "1234560";
  st.depotId = "1234561";
  st.branch = "beta";
  CHECK(steamAppBuildFileName(st, false) == "app_build_1234560.vdf");
  CHECK(steamAppBuildFileName(st, true) == "app_build_1234560_preview.vdf");
  CHECK(steamDepotBuildFileName(st) == "depot_build_1234561.vdf");
  const std::string app = steamAppBuildVdf(st, "ねこ \"1.0\"", false);
  CHECK(app.find("\"AppID\" \"1234560\"") != std::string::npos);
  CHECK(app.find("\"Preview\" \"0\"") != std::string::npos);
  CHECK(app.find("\"SetLive\" \"beta\"") != std::string::npos);
  CHECK(app.find("\"ContentRoot\" \"..\\content\"") != std::string::npos);
  CHECK(app.find("\"1234561\" \"depot_build_1234561.vdf\"") != std::string::npos);
  CHECK(app.find("ねこ '1.0'") != std::string::npos);  // quotes cannot break the file
  const std::string preview = steamAppBuildVdf(st, "x", true);
  CHECK(preview.find("\"Preview\" \"1\"") != std::string::npos);
  CHECK(preview.find("SetLive") == std::string::npos);  // a check never publishes
  st.branch = "default";
  CHECK(steamAppBuildVdf(st, "x", false).find("SetLive") == std::string::npos);  // Steam refuses it from a script
  const std::string depot = steamDepotBuildVdf(st);
  CHECK(depot.find("\"DepotID\" \"1234561\"") != std::string::npos);
  CHECK(depot.find("\"LocalPath\" \"*\"") != std::string::npos);
  CHECK(depot.find("\"Recursive\" \"1\"") != std::string::npos);
  // braces pair up
  for (const std::string& t : {app, preview, depot})
    CHECK(std::count(t.begin(), t.end(), '{') == std::count(t.begin(), t.end(), '}'));
  const std::string bat = steamUploadBat(st, false);
  CHECK(bat.find("+run_app_build") != std::string::npos);
  CHECK(bat.find("app_build_1234560.vdf") != std::string::npos);
  CHECK(steamUploadBat(st, true).find("app_build_1234560_preview.vdf") != std::string::npos);
  PackageSettings s;
  s.appName = "ねこの冒険";
  s.exeName = "Neko";
  s.steam = st;
  CHECK(steamReadme(s).find("Neko.exe") != std::string::npos);
}

TEST_CASE(stages_follow_the_settings) {
  PackageSettings s;
  s.makeZip = true;
  s.makeInstaller = false;
  s.steam.enabled = false;
  const auto stages = plannedStages(s);
  CHECK(stages.size() == 9);
  auto state = [&](const char* id) {
    for (const auto& st : stages)
      if (st.id == id) return st.state;
    return StageState::Failed;
  };
  CHECK(state("check") == StageState::Waiting);
  CHECK(state("zip") == StageState::Waiting);
  CHECK(state("installer") == StageState::Skipped);
  CHECK(state("steam") == StageState::Skipped);
  s.exeName = "Neko";
  s.version = "1.4.2";
  CHECK(downloadBaseName(s) == "Neko-1.4.2-win64");
}

TEST_CASE(dll_kinds) {
  CHECK(classifyDll("KERNEL32.dll") == DllKind::System);
  CHECK(classifyDll("api-ms-win-crt-runtime-l1-1-0.dll") == DllKind::System);
  CHECK(classifyDll("VCRUNTIME140.dll") == DllKind::Runtime);
  CHECK(classifyDll("MSVCP140.dll") == DllKind::Runtime);
  CHECK(classifyDll("steam_api64.dll") == DllKind::Other);
  CHECK(isDebugRuntime("ucrtbased.dll"));
  CHECK(isDebugRuntime("VCRUNTIME140D.dll"));
  CHECK(isDebugRuntime("MSVCP140D_ATOMIC_WAIT.dll"));
  CHECK(isDebugRuntime("vcruntime140_1d.dll"));
  CHECK(!isDebugRuntime("vcruntime140.dll"));
  CHECK(!isDebugRuntime("msvcp140_atomic_wait.dll"));
  CHECK(!isDebugRuntime("msvcp140_codecvt_ids.dll"));
  CHECK(!isDebugRuntime("d3d11.dll"));
  std::vector<std::string> names;
  CHECK(!listImportedDlls(fs::path(DEVIBE_BINARY_DIR) / "no_such_file.exe", names));
}

TEST_CASE(installer_wrapping) {
  PackageSettings s;
  s.appName = "ねこの冒険";
  s.exeName = "Neko";
  s.version = "1.4.2";
  s.company = "ねこ工房";
  const std::string info = installerInfoJson(s, "Neko", 12345);
  CHECK(info.find("\"executable\":\"Neko.exe\"") != std::string::npos);
  CHECK(info.find("\"folder\":\"Neko\"") != std::string::npos);
  CHECK(info.find("ねこの冒険") != std::string::npos);
  InstallerFooter footer;
  const fs::path dir = scratch("installer");
  writeFile(dir / "plain.exe", "not an installer, just some bytes that are long enough to hold a footer");
  CHECK(!readInstallerFooter(dir / "plain.exe", footer));
}
