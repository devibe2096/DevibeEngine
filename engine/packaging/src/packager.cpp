#define _CRT_SECURE_NO_WARNINGS
#include "devibe/packaging/packager.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>

#include <nlohmann/json.hpp>

#include "devibe/core/image_io.h"
#include "devibe/packaging/exe_resources.h"
#include "devibe/packaging/icon.h"
#include "devibe/packaging/installer.h"
#include "devibe/packaging/pe_imports.h"
#include "devibe/packaging/process.h"
#include "devibe/packaging/steam.h"
#include "devibe/packaging/zip.h"

namespace devibe::packaging {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

constexpr const char* kMarkerFile = ".devibe_build";  // in an output folder: "the engine made this"
constexpr const char* kBom = "\xEF\xBB\xBF";

double secondsSince(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

bool writeText(const fs::path& file, const std::string& text) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  std::ofstream f(file, std::ios::binary);
  f << text;
  return static_cast<bool>(f);
}

bool copyFile(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  if (ec) return false;
  fs::permissions(to, fs::perms::owner_write, fs::perm_options::add, ec);  // a read-only source stays editable here
  return true;
}

struct FolderSize {
  std::uintmax_t bytes = 0;
  std::size_t files = 0;
};
FolderSize folderSize(const fs::path& dir) {
  FolderSize s;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    s.bytes += it->file_size(ec);
    ++s.files;
  }
  return s;
}

std::vector<fs::path> filesUnder(const fs::path& dir) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    if (it->is_regular_file(ec)) out.push_back(it->path());
  std::sort(out.begin(), out.end());
  return out;
}

std::string nowText() {
  const std::time_t t = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  char buf[64];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &local);
  return buf;
}

std::string lastLines(const std::string& text, std::size_t count) {
  std::size_t pos = text.size();
  for (std::size_t n = 0; n < count && pos != std::string::npos && pos > 0; ++n) pos = text.rfind('\n', pos - 1);
  return pos == std::string::npos ? text : text.substr(pos == 0 ? 0 : pos + 1);
}

std::string readmeText(const PackageSettings& s) {
  const std::string logDir = "%LOCALAPPDATA%\\" + safeFileName(s.exeName);
  std::string t = kBom;
  t += s.appName + "  バージョン " + s.version + "\r\n";
  if (!s.company.empty()) t += s.company + "\r\n";
  t += "\r\n■ 遊び方\r\n";
  t += "  " + s.exeName + ".exe をダブルクリックしてください。\r\n";
  t += "  F11 または Alt+Enter で、全画面とウィンドウを切り替えます。Alt+F4 で終わります。\r\n";
  t += "\r\n■ 動作環境\r\n";
  t += "  Windows 10 / 11（64 ビット）\r\n";
  t += "  OpenGL 3.3 に対応したグラフィック機能（ここ 10 年ほどの PC なら、ほぼ対応しています）\r\n";
  t += "\r\n■ はじめて起動するとき\r\n";
  t += "  「Windows によって PC が保護されました」と出たら、［詳細情報］→［実行］を押してください。\r\n";
  t += "  （作者の署名が付いていないプログラムに、Windows が出す確認です）\r\n";
  t += "\r\n■ 消し方\r\n";
  t += "  このフォルダーごと削除してください（インストーラーで入れたときは、Windows の\r\n";
  t += "  「インストールされているアプリ」から削除できます）。記録（ログ）は " + logDir + " にあります。\r\n";
  t += "\r\n■ うまく動かないとき\r\n";
  t += "  " + logDir + "\\logs\\game.log を作者に送ってください。\r\n";
  t += "\r\n";
  if (!s.copyright.empty()) t += s.copyright + "\r\n";
  t += "このゲームは Devibe Engine で作られています。使っているライブラリのライセンスは licenses フォルダーにあります。\r\n";
  return t;
}

}  // namespace

std::string formatElapsed(double seconds) {
  const int total = static_cast<int>(std::max(0.0, seconds));
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d", total / 60, total % 60);
  return buf;
}

std::string formatStageTime(double seconds) {
  if (seconds >= 10.0) return formatElapsed(seconds);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.1f 秒", std::max(0.0, seconds));
  return buf;
}

std::string downloadBaseName(const PackageSettings& s) { return safeFileName(s.exeName + "-" + s.version + "-win64"); }

std::vector<Stage> plannedStages(const PackageSettings& s) {
  std::vector<Stage> stages = {
      {"check", "設定の検査"},
      {"exe", "実行ファイル（アイコン・バージョン情報）"},
      {"data", "ゲームのデータ"},
      {"runtime", "ランタイムとライセンス"},
      {"test", "起動テスト"},
      {"zip", "zip（ダウンロード販売）"},
      {"installer", "インストーラー"},
      {"steam", "Steam アップロード用フォルダー"},
      {"report", "まとめ"},
  };
  auto skip = [&](const char* id, const char* why) {
    for (Stage& st : stages)
      if (st.id == id) st.state = StageState::Skipped, st.note = why;
  };
  if (!s.smokeTest) skip("test", "設定でオフ");
  if (!s.makeZip) skip("zip", "設定でオフ");
  if (!s.makeInstaller) skip("installer", "設定でオフ");
  if (!s.steam.enabled) skip("steam", "設定でオフ");
  return stages;
}

// ---------------------------------------------------------------- the job

struct PackageJob::Impl {
  mutable std::mutex mutex;
  Progress progress;
  std::thread thread;
  std::atomic<bool> cancel{false};
  std::atomic<bool> running{false};
  Clock::time_point started{}, stageStarted{};
  std::function<void(const Progress&)> onChange;

  // ---- reporting (any thread) ----
  Progress snapshot() const {
    std::lock_guard<std::mutex> lock(mutex);
    Progress p = progress;
    if (p.running) {
      p.seconds = secondsSince(started);
      if (p.current >= 0 && p.current < static_cast<int>(p.stages.size())) p.stages[static_cast<std::size_t>(p.current)].seconds = secondsSince(stageStarted);
    }
    return p;
  }
  void changed() {
    if (onChange) onChange(snapshot());
  }
  void log(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex);
    progress.log.push_back(text);
  }
  void warn(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex);
    progress.warnings.push_back(text);
    progress.log.push_back("注意: " + text);
  }
  void item(const std::string& text, float fraction) {
    std::lock_guard<std::mutex> lock(mutex);
    progress.item = text;
    progress.fraction = fraction;
  }
  void output(const std::string& label, const fs::path& path) {
    std::error_code ec;
    Output o;
    o.label = label;
    o.path = path;
    o.bytes = fs::is_directory(path, ec) ? folderSize(path).bytes : fs::file_size(path, ec);
    std::lock_guard<std::mutex> lock(mutex);
    progress.outputs.push_back(std::move(o));
  }
  int indexOf(const char* id) const {
    for (std::size_t i = 0; i < progress.stages.size(); ++i)
      if (progress.stages[i].id == id) return static_cast<int>(i);
    return -1;
  }

  // Runs one stage. fn returns "" when it worked, else why it failed; it may set note.
  bool stage(const char* id, const std::function<std::string(std::string& note)>& fn) {
    int index = -1;
    {
      std::lock_guard<std::mutex> lock(mutex);
      index = indexOf(id);
      if (index < 0) return true;
      Stage& st = progress.stages[static_cast<std::size_t>(index)];
      if (st.state == StageState::Skipped) return true;
      if (cancel.load()) {
        st.state = StageState::Failed;
        st.note = "中止しました";
        progress.cancelled = true;
        progress.error = "中止しました";
        return false;
      }
      st.state = StageState::Running;
      progress.current = index;
      progress.item.clear();
      progress.fraction = -1.0f;
      stageStarted = Clock::now();
      progress.log.push_back("［" + st.label + "］");
    }
    changed();
    std::string note, error;
    try {
      error = fn(note);
    } catch (const std::exception& e) {
      error = std::string("思わぬエラー: ") + e.what();
    }
    {
      std::lock_guard<std::mutex> lock(mutex);
      Stage& st = progress.stages[static_cast<std::size_t>(index)];
      st.seconds = secondsSince(stageStarted);
      progress.item.clear();
      progress.fraction = -1.0f;
      if (error.empty() && cancel.load()) error = "中止しました";
      if (error.empty()) {
        st.state = StageState::Done;
        st.note = note;
        progress.log.push_back("  済み  " + formatStageTime(st.seconds) + (note.empty() ? "" : "  " + note));
      } else {
        st.state = StageState::Failed;
        st.note = error;
        progress.error = error;
        progress.cancelled = cancel.load();
        progress.log.push_back("  失敗  " + error);
      }
    }
    changed();
    return error.empty();
  }

  void work(const PackageRequest& r);
  bool makeBuild(const PackageRequest& r);
};

void PackageJob::Impl::work(const PackageRequest& r) {
  {
    std::lock_guard<std::mutex> lock(mutex);
    progress = Progress{};
    progress.stages = plannedStages(r.settings);
    progress.running = true;
    progress.outputRoot = outputRoot(r.project, r.settings);
    started = stageStarted = Clock::now();
  }
  const bool ok = makeBuild(r);
  {
    std::lock_guard<std::mutex> lock(mutex);
    progress.seconds = secondsSince(started);
    progress.running = false;
    progress.finished = true;
    progress.ok = ok;
    progress.current = -1;
    progress.log.push_back(ok ? "書き出しが終わりました（合計 " + formatElapsed(progress.seconds) + "）"
                              : "書き出しは最後まで行けませんでした（" + formatElapsed(progress.seconds) + "）");
  }
  running = false;
  changed();
}

bool PackageJob::Impl::makeBuild(const PackageRequest& r) {
  const PackageSettings& s = r.settings;
  const project::Project& project = r.project;
  std::error_code ec;
  const fs::path root = outputRoot(project, s);
  const fs::path gameDir = root / "windows" / pathFromUtf8(safeFileName(s.exeName));
  const fs::path gameExe = gameDir / pathFromUtf8(s.exeName + ".exe");
  const fs::path dataDir = gameDir / kGameDataDir;
  const fs::path downloadDir = root / "download";
  const fs::path steamDir = root / "steam";
  const fs::path templateDir = r.templateExe.parent_path();
  const std::string baseName = downloadBaseName(s);
  const fs::path zipFile = downloadDir / pathFromUtf8(baseName + ".zip");
  const fs::path setupFile = downloadDir / pathFromUtf8(baseName + "-setup.exe");

  std::array<std::uint16_t, 4> versionNumbers{1, 0, 0, 0};
  std::vector<IconImage> icon;
  std::vector<std::uint8_t> iconPng;  // 256x256, the window's picture
  ExeInfo exeInfo;
  DependencyReport deps;
  std::vector<ContentFile> content;

  // ---- check ----
  if (!stage("check", [&](std::string& note) -> std::string {
        const std::vector<Issue> issues = validate(project, s);
        int errors = 0, warnings = 0;
        std::string first;
        for (const Issue& i : issues) {
          if (i.severity == Severity::Error) {
            log("  エラー: " + i.text);
            if (first.empty()) first = i.text;
            ++errors;
          } else {
            warn(i.text);
            ++warnings;
          }
        }
        if (errors) return errors == 1 ? first : first + "（ほかに " + std::to_string(errors - 1) + " 件）";
        if (!fs::is_regular_file(r.templateExe, ec)) return "エンジンの実行ファイルが見つかりません: " + pathToUtf8(r.templateExe);
        parseVersion(s.version, versionNumbers);

        // the picture: the project's, else the engine's own (put next to the engine exe by the build)
        fs::path iconFile = s.icon.empty() ? templateDir / "engine_icon.png" : project.path(s.icon);
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        if (fs::is_regular_file(iconFile, ec) && loadImage(pathToUtf8(iconFile), w, h, rgba)) {
          icon = buildIconImages(rgba, w, h);
          int side = 0;
          const auto square = padToSquare(rgba, w, h, side);
          iconPng = encodePng(256, 256, side == 256 ? square : resizeRgba(square, side, side, 256, 256));
        }
        if (!s.icon.empty() && icon.empty()) return "アイコンを作れません: " + s.icon;

        // never delete a folder this engine did not make
        if (fs::exists(root, ec) && !fs::is_empty(root, ec) && !fs::exists(root / kMarkerFile, ec))
          return "書き出し先に、Devibe Engine が作ったものではないファイルがあります: " + pathToUtf8(root) +
                 "（空のフォルダーか、別の場所を選んでください）";
        fs::create_directories(root, ec);
        if (ec || !writeText(root / kMarkerFile, "Devibe Engine が書き出したフォルダーです。次の書き出しで作り直されます。\n"))
          return "書き出し先を作れません: " + pathToUtf8(root);
        // inside a project the builds stay out of git by themselves
        const fs::path base = root.parent_path();
        const std::string inProject = pathToUtf8(base.lexically_relative(project.dir));
        if (!inProject.empty() && inProject != "." && !inProject.starts_with("..") && !fs::exists(base / ".gitignore", ec))
          writeText(base / ".gitignore", "*\n");
        for (const fs::path& old : {root / "windows", downloadDir, steamDir / "content", steamDir / "scripts"}) {
          fs::remove_all(old, ec);
          if (ec) return "前の書き出しを消せません（開いているファイルがあれば閉じてください）: " + pathToUtf8(old);
        }
        fs::remove(root / "build_report.txt", ec);
        content = collectContent(project, s);
        std::uintmax_t bytes = 0;
        for (const ContentFile& c : content) bytes += c.bytes;
        note = "エラーなし" + (warnings ? "、注意 " + std::to_string(warnings) + " 件" : std::string()) + "  データ " +
               std::to_string(content.size()) + " ファイル / " + formatBytes(bytes);
        return {};
      }))
    return false;

  // ---- exe ----
  if (!stage("exe", [&](std::string& note) -> std::string {
        item(s.exeName + ".exe", -1.0f);
        if (!copyFile(r.templateExe, gameExe)) return "実行ファイルを写せません: " + pathToUtf8(gameExe);
        exeInfo.productName = s.appName;
        exeInfo.fileDescription = s.description.empty() ? s.appName : s.description;
        exeInfo.companyName = s.company;
        exeInfo.copyright = s.copyright;
        exeInfo.version = s.version;
        exeInfo.originalFilename = s.exeName + ".exe";
        exeInfo.versionNumbers = versionNumbers;
        std::string error;
        if (!patchExecutable(gameExe, icon, exeInfo, &error)) return error;
        std::string back;
        if (!readVersionString(gameExe, "ProductName", back) || back != s.appName) return "書き込んだバージョン情報を読み返せません";
        note = "アイコン " + std::to_string(iconImageCount(gameExe)) + " サイズ、バージョン " + s.version;
        if (s.icon.empty()) note += "（アイコンは Devibe Engine のもの）";
        return {};
      }))
    return false;

  // ---- data ----
  if (!stage("data", [&](std::string& note) -> std::string {
        std::uintmax_t bytes = 0;
        for (std::size_t i = 0; i < content.size(); ++i) {
          if (cancel.load()) return "中止しました";
          const ContentFile& c = content[i];
          item(c.relative, static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(1, content.size())));
          if (!copyFile(c.source, dataDir / pathFromUtf8(c.relative))) return "写せません: " + c.relative;
          bytes += c.bytes;
        }
        if (!iconPng.empty()) {
          std::ofstream f(dataDir / kGameIconFile, std::ios::binary);
          f.write(reinterpret_cast<const char*>(iconPng.data()), static_cast<std::streamsize>(iconPng.size()));
        }
        nlohmann::json game;
        game["format"] = "devibe-game";
        game["version"] = 1;
        game["name"] = s.appName;
        game["appVersion"] = s.version;
        game["company"] = s.company;
        game["saveFolder"] = safeFileName(s.exeName);  // under %LOCALAPPDATA%: logs (and later saves)
        game["engineVersion"] = r.engineVersion;
        game["data"] = kGameDataDir;
        game["window"] = {{"width", s.windowWidth},
                          {"height", s.windowHeight},
                          {"fullscreen", s.fullscreen},
                          {"resizable", s.resizable},
                          {"vsync", s.vsync}};
        if (!writeText(gameDir / kGameFile, game.dump(2) + "\n")) return std::string(kGameFile) + " を書けません";

        bool hasReadme = false;
        for (const std::string& extra : s.extraFiles) {
          if (extra.empty()) continue;
          const fs::path from = project.path(extra);
          item(extra, -1.0f);
          if (!copyFile(from, gameDir / from.filename())) return "写せません: " + extra;
          if (globMatch("readme.txt", pathToUtf8(from.filename()))) hasReadme = true;
        }
        if (s.readme && !hasReadme && !writeText(gameDir / "README.txt", readmeText(s))) return "README.txt を書けません";
        note = std::to_string(content.size()) + " ファイル / " + formatBytes(bytes);
        return {};
      }))
    return false;

  // ---- runtime ----
  if (!stage("runtime", [&](std::string& note) -> std::string {
        // the Visual C++ runtime (redist/), then anything else the engine's exe keeps beside itself
        const fs::path redist = templateDir / "redist";
        int dlls = 0;
        for (const fs::path& dll : runtimeDllsFor(gameExe, {redist, templateDir})) {
          item(pathToUtf8(dll.filename()), -1.0f);
          if (!copyFile(dll, gameDir / dll.filename())) return "写せません: " + pathToUtf8(dll.filename());
          ++dlls;
        }
        int licenses = 0;
        for (const fs::path& f : filesUnder(templateDir / "licenses")) {
          if (!copyFile(f, gameDir / "licenses" / f.filename())) return "写せません: " + pathToUtf8(f.filename());
          ++licenses;
        }
        if (licenses == 0) warn("ライブラリのライセンス文が見つかりませんでした（エンジンをビルドし直すと licenses フォルダーができます）");

        deps = checkDependencies(gameExe);
        if (deps.debugRuntime) {
          warn("開発用（Debug）ビルドのエンジンから書き出しています。この PC では動きますが、人には配れません。"
               "配布するときは、ふだんのエディター（Release ビルド）から書き出してください");
          std::erase_if(deps.missing, [](const std::string& n) { return isDebugRuntime(n); });
        }
        if (!deps.missing.empty()) {
          std::string names;
          for (const std::string& n : deps.missing) names += (names.empty() ? "" : ", ") + n;
          return "足りない DLL があります: " + names + "（" + pathToUtf8(redist) + " に無い）";
        }
        note = "DLL " + std::to_string(dlls) + " 個、ライセンス " + std::to_string(licenses) + " 件、足りない DLL なし";
        return {};
      }))
    return false;

  // ---- test ----
  if (!stage("test", [&](std::string& note) -> std::string {
        item(s.exeName + ".exe をウィンドウなしで起動", -1.0f);
        const ProcessResult run = runHidden(gameExe, {"--hidden", "--frames", "30", "--selftest"}, gameDir, 90.0, &cancel);
        if (!run.started) return "できたゲームを起動できません";
        if (!run.output.empty()) log(lastLines(run.output, 6));
        if (run.timedOut) return "起動テストが 90 秒たっても終わりません";
        if (run.exitCode != 0) return "起動テストに失敗しました（終了コード " + std::to_string(run.exitCode) + "）";
        note = "起動して 30 フレーム描けました";
        return {};
      }))
    return false;
  output("配布用フォルダー", gameDir);

  // ---- zip ----
  const std::string zipFolder = safeFileName(s.exeName);
  auto writeZip = [&](const fs::path& file, std::string& note) -> std::string {
    const std::vector<fs::path> files = filesUnder(gameDir);
    ZipWriter zip(file);
    for (std::size_t i = 0; i < files.size() && zip.ok(); ++i) {
      if (cancel.load()) return "中止しました";
      const std::string relative = pathToUtf8(files[i].lexically_relative(gameDir));
      item(relative, static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(1, files.size())));
      zip.addFile(zipFolder + "/" + relative, files[i]);
    }
    if (!zip.finish()) return zip.error();
    // read it back: every file is there and unpacks to the same bytes
    std::vector<ZipEntry> entries;
    std::string error;
    if (!readZipDirectory(file, entries, &error) || entries.size() != files.size()) return "できた zip を読み返せません: " + error;
    item("読み返して確かめています", -1.0f);
    for (const ZipEntry& e : entries) {
      if (cancel.load()) return "中止しました";
      if (e.size > 64ull * 1024 * 1024) continue;  // big files: the size check above has to do
      std::vector<std::uint8_t> bytes;
      if (!readZipEntry(file, e, bytes, &error)) return "zip の中身が壊れています: " + e.name + "（" + error + "）";
    }
    note = std::to_string(files.size()) + " ファイル / " + formatBytes(fs::file_size(file, ec)) + "、読み返して確認";
    return {};
  };
  if (!stage("zip", [&](std::string& note) -> std::string { return writeZip(zipFile, note); })) return false;
  if (s.makeZip) output("zip（ダウンロード販売）", zipFile);

  // ---- installer ----
  if (!stage("installer", [&](std::string& note) -> std::string {
        fs::path payload = zipFile;
        std::string zipNote;
        if (!s.makeZip) {  // the installer carries a zip of its own
          payload = downloadDir / pathFromUtf8(baseName + ".payload.tmp");
          if (const std::string e = writeZip(payload, zipNote); !e.empty()) return e;
        }
        item(pathToUtf8(setupFile.filename()), -1.0f);
        ExeInfo setupInfo = exeInfo;
        setupInfo.fileDescription = s.appName + " セットアップ";
        setupInfo.originalFilename = pathToUtf8(setupFile.filename());
        std::string error;
        const bool built = buildInstaller(templateDir / kSetupStubName, payload, setupFile,
                                          installerInfoJson(s, zipFolder, folderSize(gameDir).bytes), icon, setupInfo, &error);
        if (!s.makeZip) fs::remove(payload, ec);
        if (!built) return error;
        InstallerFooter footer;
        std::vector<ZipEntry> entries;
        if (!readInstallerFooter(setupFile, footer) || !readZipDirectory(setupFile, entries, &error, footer.zipOffset) || entries.empty())
          return "できたインストーラーの中身を読み返せません";
        note = formatBytes(fs::file_size(setupFile, ec)) + "、中に " + std::to_string(entries.size()) + " ファイル";
        return {};
      }))
    return false;
  if (s.makeInstaller) output("インストーラー", setupFile);

  // ---- steam ----
  if (!stage("steam", [&](std::string& note) -> std::string {
        const std::vector<fs::path> files = filesUnder(gameDir);
        for (std::size_t i = 0; i < files.size(); ++i) {
          if (cancel.load()) return "中止しました";
          const fs::path relative = files[i].lexically_relative(gameDir);
          item("content/" + pathToUtf8(relative), static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(1, files.size())));
          if (!copyFile(files[i], steamDir / "content" / relative)) return "写せません: " + pathToUtf8(relative);
        }
        fs::create_directories(steamDir / "output", ec);
        // (plain letters by default: the exe name, not the display name, which is often Japanese)
        const std::string description = s.steam.description.empty() ? s.exeName + " " + s.version : s.steam.description;
        const fs::path scripts = steamDir / "scripts";
        bool ok = writeText(scripts / steamAppBuildFileName(s.steam, false), steamAppBuildVdf(s.steam, description, false));
        ok = ok && writeText(scripts / steamAppBuildFileName(s.steam, true), steamAppBuildVdf(s.steam, description, true));
        ok = ok && writeText(scripts / steamDepotBuildFileName(s.steam), steamDepotBuildVdf(s.steam));
        ok = ok && writeText(steamDir / "upload_steam.bat", steamUploadBat(s.steam, false));
        ok = ok && writeText(steamDir / "check_steam.bat", steamUploadBat(s.steam, true));
        ok = ok && writeText(steamDir / "README_Steam.txt", steamReadme(s));
        if (!ok) return "Steam 用のファイルを書けません";
        note = "App " + s.steam.appId + " / Depot " + s.steam.depotId + "、" + std::to_string(files.size()) + " ファイル";
        return {};
      }))
    return false;
  if (s.steam.enabled) output("Steam アップロード用フォルダー", steamDir);

  // ---- report ----
  return stage("report", [&](std::string& note) -> std::string {
    const Progress now = snapshot();
    std::string t = kBom;
    t += s.appName + " " + s.version + " の書き出し結果\r\n";
    t += "日時: " + nowText() + "    Devibe Engine " + r.engineVersion + "\r\n";
    t += "プロジェクト: " + pathToUtf8(project.dir) + "\r\n\r\n";
    t += "■ できたもの\r\n";
    for (const Output& o : now.outputs)
      t += "  " + o.label + "  " + formatBytes(o.bytes) + "\r\n    " + pathToUtf8(o.path.lexically_relative(root)) + "\r\n";
    t += "\r\n■ 段階とかかった時間\r\n";
    for (const Stage& st : now.stages) {
      if (st.id == "report") continue;
      const char* state = st.state == StageState::Done ? "済み" : st.state == StageState::Skipped ? "なし" : "失敗";
      t += std::string("  ") + state + "  " + (st.state == StageState::Done ? formatStageTime(st.seconds) + "  " : "") + st.label +
           (st.note.empty() ? "" : "  … " + st.note) + "\r\n";
    }
    t += "\r\n■ 同梱した DLL\r\n";
    if (deps.bundled.empty()) t += "  なし\r\n";
    for (const std::string& d : deps.bundled) t += "  " + d + "\r\n";
    if (!now.warnings.empty()) {
      t += "\r\n■ 注意\r\n";
      for (const std::string& w : now.warnings) t += "  ・" + w + "\r\n";
    }
    t += "\r\n■ 配る前に\r\n";
    t += "  ・別の PC（できれば開発用のソフトが入っていない PC）で、zip を展開して起動を確かめてください。\r\n";
    t += "  ・ストアへのアップロード・審査の提出は、この書き出しでは行っていません。\r\n";
    if (!writeText(root / "build_report.txt", t)) return "build_report.txt を書けません";
    note = "build_report.txt";
    return {};
  });
}

PackageJob::PackageJob() : impl_(std::make_unique<Impl>()) {}

PackageJob::~PackageJob() {
  impl_->cancel = true;
  if (impl_->thread.joinable()) impl_->thread.join();
}

bool PackageJob::start(PackageRequest request) {
  if (impl_->running.exchange(true)) return false;
  if (impl_->thread.joinable()) impl_->thread.join();
  impl_->cancel = false;
  impl_->onChange = {};
  {
    // the list of stages is there from the first frame on
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->progress = Progress{};
    impl_->progress.stages = plannedStages(request.settings);
    impl_->progress.running = true;
    impl_->started = impl_->stageStarted = Clock::now();
  }
  impl_->thread = std::thread([this, request = std::move(request)] { impl_->work(request); });
  return true;
}

Progress PackageJob::run(PackageRequest request, const std::function<void(const Progress&)>& onChange) {
  if (impl_->running.exchange(true)) return progress();
  if (impl_->thread.joinable()) impl_->thread.join();
  impl_->cancel = false;
  impl_->onChange = onChange;
  impl_->work(request);
  impl_->onChange = {};
  return progress();
}

void PackageJob::cancel() { impl_->cancel = true; }
bool PackageJob::running() const { return impl_->running.load(); }
Progress PackageJob::progress() const { return impl_->snapshot(); }

}  // namespace devibe::packaging
