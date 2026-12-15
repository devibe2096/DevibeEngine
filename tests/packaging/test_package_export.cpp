// The whole export with the real engine program (needs a GPU for the start tests):
//   test_package_export <DevibeSandbox.exe> <work folder>
// A fresh project becomes a game folder, a zip, Setup.exe (when the stub was built) and a Steam
// folder. Then: the icon and version are read back from the exe, no DLL is missing, the zip is
// unpacked somewhere else and the game is started from there without a window, the export is
// run a second time over the first, and Setup.exe installs and uninstalls inside the work folder.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "devibe/core/image_io.h"
#include "devibe/packaging/exe_resources.h"
#include "devibe/packaging/installer.h"
#include "devibe/packaging/packager.h"
#include "devibe/packaging/pe_imports.h"
#include "devibe/packaging/process.h"
#include "devibe/packaging/steam.h"
#include "devibe/packaging/zip.h"

using namespace devibe;
using namespace devibe::packaging;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
  std::printf("[%s] %s\n", ok ? "OK" : "NG", what.c_str());
  if (!ok) ++failures;
}

void writeFile(const fs::path& file, const std::string& text) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  std::ofstream f(file, std::ios::binary);
  f << text;
}

std::string readFile(const fs::path& file) {
  std::ifstream f(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

std::size_t countFiles(const fs::path& dir) {
  std::size_t n = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) n += it->is_regular_file(ec) ? 1 : 0;
  return n;
}

void printProgress(const Progress& p) {
  for (const auto& st : p.stages) {
    const char* state = st.state == StageState::Done ? "done" : st.state == StageState::Skipped ? "off " : st.state == StageState::Failed ? "FAIL" : "... ";
    std::printf("    %s %5.1fs  %s  %s\n", state, st.seconds, st.label.c_str(), st.note.c_str());
  }
  for (const auto& w : p.warnings) std::printf("    note: %s\n", w.c_str());
  if (!p.ok) {
    std::printf("    error: %s\n", p.error.c_str());
    for (const auto& l : p.log) std::printf("    | %s\n", l.c_str());
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: test_package_export <DevibeSandbox.exe> <work folder>\n");
    return 2;
  }
  const fs::path sandbox = fs::absolute(pathFromUtf8(argv[1]));
  const fs::path work = fs::absolute(pathFromUtf8(argv[2]));
  std::error_code ec;
  fs::remove_all(work, ec);
  fs::create_directories(work, ec);

  // ---- a small project, with the kinds of files real ones have ----
  std::string error;
  const auto project = project::createProject(work / "MyGame", "テストのゲーム", "0.1", &error);
  if (!project) {
    std::printf("createProject: %s\n", error.c_str());
    return 1;
  }
  {
    const int size = 320;  // a round badge on a see-through background
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(size) * size * 4, 0);
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        const float dx = static_cast<float>(x - size / 2), dy = static_cast<float>(y - size / 2);
        if (dx * dx + dy * dy > 150.0f * 150.0f) continue;
        std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * size + x) * 4];
        p[0] = 240;
        p[1] = static_cast<std::uint8_t>(120 + y / 4);
        p[2] = 60;
        p[3] = 255;
      }
    }
    fs::create_directories(project->dir / "images", ec);
    check(writePng(pathToUtf8(project->dir / "images" / "icon.png"), size, size, rgba), "the test icon is written");
  }
  writeFile(project->dir / "images" / "icon_work.psd", "a file only the makers need");
  writeFile(project->dir / "data" / pathFromUtf8("日本語の表.csv"), "名前,数\nねこ,3\n");
  writeFile(project->dir / "data" / "manual.txt", "あそびかた");
  writeFile(project->dir / ".devibe" / "fast_scenes.json", "{}");

  PackageRequest request;
  request.project = *project;
  request.templateExe = sandbox;
  request.engineVersion = "test";
  PackageSettings& s = request.settings;
  s = defaultSettings(*project);
  s.appName = "テストのゲーム";
  s.exeName = "MyGame";
  s.version = "1.2.3";
  s.company = "Devibe Test";
  s.copyright = "(C) 2026 Devibe Test";
  s.description = "書き出しのテスト";
  s.icon = "images/icon.png";
  s.windowWidth = 960;
  s.windowHeight = 540;
  s.extraFiles = {"data/manual.txt"};
  s.makeZip = true;
  s.makeInstaller = fs::exists(sandbox.parent_path() / kSetupStubName, ec);
  s.steam.enabled = true;
  s.steam.appId = "1000000";
  s.steam.depotId = "1000001";
  check(saveSettings(*project, s), "the settings are saved in the project");
  if (!s.makeInstaller) std::printf("(no %s next to the engine: the installer part is left out)\n", kSetupStubName);

  // ---- export ----
  PackageJob job;
  int stageEvents = 0;
  Progress p = job.run(request, [&](const Progress&) { ++stageEvents; });
  printProgress(p);
  check(p.finished && p.ok, "the export finishes without an error");
  check(stageEvents >= 12, "every stage reported its start and its end");
  if (!p.ok) return 1;

  const fs::path root = outputRoot(*project, s);
  const fs::path game = root / "windows" / "MyGame";
  const fs::path exe = game / "MyGame.exe";
  check(root == project->dir / "builds" / "1.2.3", "everything is under builds/<version>");
  check(fs::exists(exe), "MyGame.exe is there");

  // ---- the exe carries the game's name, version and icon ----
  std::string text;
  check(readVersionString(exe, "ProductName", text) && text == "テストのゲーム", "exe: product name (Japanese)");
  check(readVersionString(exe, "FileVersion", text) && text == "1.2.3", "exe: version 1.2.3");
  check(readVersionString(exe, "CompanyName", text) && text == "Devibe Test", "exe: company");
  check(readVersionString(exe, "FileDescription", text) && text == "書き出しのテスト", "exe: description");
  check(iconImageCount(exe) == 6, "exe: icon in 6 sizes");
  check(iconImageCount(sandbox) >= 1 && !readVersionString(sandbox, "ProductName", text), "the engine's own exe was not changed");

  // ---- the files ----
  check(fs::exists(game / kGameFile), "game.devibe.json");
  check(fs::exists(game / "data" / "project.devibe.json"), "data/project.devibe.json");
  check(fs::exists(game / "data" / "scenes" / "main.scene.json"), "data/scenes/main.scene.json");
  check(fs::exists(game / "data" / "data" / pathFromUtf8("日本語の表.csv")), "a file with a Japanese name");
  check(fs::exists(game / "data" / kGameIconFile), "the window's icon");
  check(!fs::exists(game / "data" / "images" / "icon_work.psd"), "a work file (.psd) is left out");
  check(!fs::exists(game / "data" / ".devibe"), "the editor's own data is left out");
  check(!fs::exists(game / "data" / kSettingsFile), "the packaging settings are not shipped");
  check(fs::exists(game / "manual.txt"), "an extra file next to the exe");
  check(readFile(game / "README.txt").find("MyGame.exe") != std::string::npos, "README.txt tells how to start");
  check(fs::exists(game / "licenses") && countFiles(game / "licenses") >= 5, "licenses of the libraries");
  check(readFile(root / "build_report.txt").find("MyGame-1.2.3-win64.zip") != std::string::npos, "build_report.txt lists the zip");
  check(fs::exists(project->dir / "builds" / ".gitignore"), "builds/ keeps itself out of git");

  // ---- no DLL is missing ----
  const DependencyReport deps = checkDependencies(exe);
  std::vector<std::string> missing;
  for (const auto& m : deps.missing)
    if (!isDebugRuntime(m)) missing.push_back(m);
  for (const auto& m : missing) std::printf("    missing: %s\n", m.c_str());
  check(missing.empty(), "no DLL is missing next to the exe");
  if (deps.debugRuntime) std::printf("(a Debug build of the engine: the runtime DLLs of a Release build are not checked here)\n");
  else check(!deps.bundled.empty(), "the Visual C++ runtime DLLs travel with the game");

  // ---- the zip: unpack it somewhere else and start the game from there ----
  const fs::path zip = root / "download" / "MyGame-1.2.3-win64.zip";
  std::vector<ZipEntry> entries;
  check(readZipDirectory(zip, entries, &error), "the zip can be read");
  check(entries.size() == countFiles(game), "the zip holds every file of the game folder");
  const fs::path unpacked = work / "unpacked";
  bool unpackOk = !entries.empty(), japanese = false;
  for (const ZipEntry& e : entries) {
    std::vector<std::uint8_t> bytes;
    if (!readZipEntry(zip, e, bytes, &error)) {
      unpackOk = false;
      std::printf("    %s: %s\n", e.name.c_str(), error.c_str());
      break;
    }
    japanese = japanese || e.name == "MyGame/data/data/日本語の表.csv";
    const fs::path out = unpacked / pathFromUtf8(e.name);
    fs::create_directories(out.parent_path(), ec);
    std::ofstream f(out, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  check(unpackOk, "every file in the zip unpacks and matches its checksum");
  check(japanese, "the Japanese file name is kept in the zip");
  check(readFile(unpacked / "MyGame" / "MyGame.exe") == readFile(exe), "the unpacked exe is the same file");
  {
    const fs::path shot = work / "game.png";
    const ProcessResult run = runHidden(unpacked / "MyGame" / "MyGame.exe",
                                        {"--hidden", "--frames", "20", "--selftest", "--screenshot", pathToUtf8(shot)},
                                        unpacked / "MyGame", 120.0);
    std::printf("%s", run.output.c_str());
    check(run.started && run.exitCode == 0, "the game from the unpacked zip starts and draws (no window)");
    check(run.output.find("game mode") != std::string::npos, "it ran as the game, not as the editor");
    check(fs::exists(shot) && fs::file_size(shot, ec) > 1000, "a picture of the running game was saved");
  }

  // ---- Steam ----
  const fs::path steam = root / "steam";
  check(fs::exists(steam / "content" / "MyGame.exe"), "steam/content holds the game");
  check(countFiles(steam / "content") == countFiles(game), "steam/content has every file");
  check(readFile(steam / "scripts" / "app_build_1000000.vdf").find("\"1000001\" \"depot_build_1000001.vdf\"") != std::string::npos, "steam: app build script");
  check(readFile(steam / "scripts" / "app_build_1000000_preview.vdf").find("\"Preview\" \"1\"") != std::string::npos, "steam: preview script (uploads nothing)");
  check(fs::exists(steam / "scripts" / "depot_build_1000001.vdf"), "steam: depot script");
  check(fs::is_directory(steam / "output"), "steam/output for steamcmd");
  check(fs::exists(steam / "upload_steam.bat") && fs::exists(steam / "check_steam.bat") && fs::exists(steam / "README_Steam.txt"), "steam: bat files and steps");

  // ---- Setup.exe: install into the work folder, start the game, uninstall ----
  if (s.makeInstaller) {
    const fs::path setup = root / "download" / "MyGame-1.2.3-win64-setup.exe";
    InstallerFooter footer;
    check(readInstallerFooter(setup, footer), "Setup.exe carries its payload");
    check(readZipDirectory(setup, entries, &error, footer.zipOffset) && entries.size() == countFiles(game), "Setup.exe holds every file");
    check(readVersionString(setup, "ProductName", text) && text == "テストのゲーム" && iconImageCount(setup) == 6, "Setup.exe has the game's name and icon");
    const fs::path installed = work / "installed" / "MyGame";
    // /TEST: no shortcuts and no entry in Windows' list of apps, so the test leaves nothing behind
    ProcessResult run = runHidden(setup, {"/S", "/TEST", "/D=" + pathToUtf8(installed)}, work, 120.0);
    std::printf("%s", run.output.c_str());
    check(run.started && run.exitCode == 0, "Setup.exe /S installs without a window");
    check(fs::exists(installed / "MyGame.exe") && fs::exists(installed / "data" / "scenes" / "main.scene.json"), "the installed game is complete");
    check(fs::exists(installed / "uninstall.exe"), "an uninstaller is put next to the game");
    run = runHidden(installed / "MyGame.exe", {"--hidden", "--frames", "5", "--selftest"}, installed, 120.0);
    check(run.started && run.exitCode == 0, "the installed game starts");
    run = runHidden(installed / "uninstall.exe", {"/S", "/TEST", "/WAIT"}, work, 120.0);
    check(run.started && run.exitCode == 0, "uninstall.exe /S runs");
    check(!fs::exists(installed / "MyGame.exe") && !fs::exists(installed / "data"), "uninstalling removes the game's files");
    // uninstall.exe cannot delete itself while it runs: it and the empty folder go a few seconds later
    for (int i = 0; i < 100 && fs::exists(installed, ec); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    check(!fs::exists(installed), "a few seconds later the folder itself is gone too");
  }

  // ---- exporting again replaces the first export; a folder we did not make is never emptied ----
  s.makeInstaller = false;
  s.steam.enabled = false;
  s.smokeTest = false;
  p = job.run(request);
  check(p.ok, "a second export over the first one works");
  check(!fs::exists(root / "steam" / "content"), "the old Steam content is gone when Steam is switched off");
  {
    PackageRequest other = request;
    other.settings.outputDir = pathToUtf8(work / "not_ours");
    writeFile(work / "not_ours" / "1.2.3" / "my_notes.txt", "someone's file");
    const Progress refused = job.run(other);
    check(!refused.ok && fs::exists(work / "not_ours" / "1.2.3" / "my_notes.txt"), "a folder with other people's files is refused, nothing is deleted");
  }
  {
    PackageRequest bad = request;
    bad.settings.version = "not a version";
    const Progress refused = job.run(bad);
    check(!refused.ok && !refused.stages.empty() && refused.stages[0].state == StageState::Failed, "bad settings stop the export at the first stage");
  }

  std::printf("%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
