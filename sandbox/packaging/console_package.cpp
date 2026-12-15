// Console commands for packaging (docs/packaging.md). The same settings and the same job as the
// "パッケージ化" window, so the AI and the tests can make builds without a window.
//
//   package                     what is set, and what would be exported
//   package set KEY VALUE       name exe version company copyright description icon width height
//                               fullscreen resizable vsync output zip installer test steam appid
//                               depotid branch readme   (true / false for the switches)
//   package check               lists what must be fixed; fails if there is an error
//   package save                writes package.devibe.json
//   package export              makes the builds and waits; fails if a stage fails
//   package open [PAGE]         shows the window (0 app, 1 window, 2 files, 3 download, 4 Steam)
//   package start / package wait   the export from the window's button (progress on screen) / wait for it
#include "console_package.h"

#include <chrono>
#include <cstdlib>
#include <thread>

#include "../editor.h"
#include "devibe/packaging/packager.h"
#include "package_panel.h"

namespace devibe::app {

namespace {

using packaging::Issue;
using packaging::PackageSettings;
using packaging::Progress;
using packaging::Severity;
using packaging::StageState;

bool toBool(const std::string& s, bool& out) {
  if (s == "true" || s == "on" || s == "1" || s == "yes") return out = true, true;
  if (s == "false" || s == "off" || s == "0" || s == "no") return out = false, true;
  return false;
}

bool setValue(PackageSettings& s, const std::string& key, const std::string& value) {
  auto flag = [&](bool& target) { return toBool(value, target); };
  if (key == "name") s.appName = value;
  else if (key == "exe") s.exeName = value;
  else if (key == "version") s.version = value;
  else if (key == "company") s.company = value;
  else if (key == "copyright") s.copyright = value;
  else if (key == "description") s.description = value;
  else if (key == "icon") s.icon = value == "none" ? std::string() : value;
  else if (key == "width") s.windowWidth = std::atoi(value.c_str());
  else if (key == "height") s.windowHeight = std::atoi(value.c_str());
  else if (key == "output") s.outputDir = value;
  else if (key == "appid") s.steam.appId = value;
  else if (key == "depotid") s.steam.depotId = value;
  else if (key == "branch") s.steam.branch = value == "none" ? std::string() : value;
  else if (key == "fullscreen") return flag(s.fullscreen);
  else if (key == "resizable") return flag(s.resizable);
  else if (key == "vsync") return flag(s.vsync);
  else if (key == "zip") return flag(s.makeZip);
  else if (key == "installer") return flag(s.makeInstaller);
  else if (key == "test") return flag(s.smokeTest);
  else if (key == "steam") return flag(s.steam.enabled);
  else if (key == "readme") return flag(s.readme);
  else return false;
  return true;
}

const char* stateText(StageState s) {
  switch (s) {
    case StageState::Waiting: return "待ち";
    case StageState::Running: return "実行中";
    case StageState::Done: return "済み";
    case StageState::Failed: return "失敗";
    case StageState::Skipped: return "なし";
  }
  return "";
}

}  // namespace

bool runPackageCommand(Editor& ed, const std::vector<std::string>& a, bool& handled, const ConsolePrint& print) {
  if (a.empty() || a[0] != "package") return false;
  handled = true;
  PackagePanel& panel = ed.packaging();
  PackageSettings& s = panel.settings();
  const std::string sub = a.size() > 1 ? a[1] : "";
  auto fail = [&](const std::string& why) {
    print(why, 2);
    return false;
  };
  auto report = [&](const Progress& p) {
    for (const auto& st : p.stages) {
      std::string line = std::string("  ") + stateText(st.state) + "  " +
                         (st.state == StageState::Done ? packaging::formatStageTime(st.seconds) + "  " : "") + st.label;
      if (!st.note.empty()) line += "  … " + st.note;
      print(line, st.state == StageState::Failed ? 2 : 0);
    }
    for (const auto& w : p.warnings) print("  注意: " + w, 0);
    for (const auto& o : p.outputs) print("  できたもの: " + o.label + "  " + packaging::formatBytes(o.bytes) + "  " + packaging::pathToUtf8(o.path), 0);
    print(std::string(p.ok ? "書き出しが終わりました" : "書き出せませんでした") + "（合計 " + packaging::formatElapsed(p.seconds) + "）", p.ok ? 0 : 2);
  };

  if (sub.empty() || sub == "status") {
    print("アプリ: " + s.appName + "  実行ファイル: " + s.exeName + ".exe  バージョン: " + s.version, 0);
    print("作者: " + (s.company.empty() ? std::string("（なし）") : s.company) + "  アイコン: " +
          (s.icon.empty() ? std::string("（エンジンのもの）") : s.icon), 0);
    print("ウィンドウ: " + std::to_string(s.windowWidth) + "×" + std::to_string(s.windowHeight) + (s.fullscreen ? "  全画面で始める" : ""), 0);
    print(std::string("配布先: フォルダー") + (s.makeZip ? "・zip" : "") + (s.makeInstaller ? "・インストーラー" : "") +
          (s.steam.enabled ? "・Steam (App " + s.steam.appId + " / Depot " + s.steam.depotId + ")" : ""), 0);
    print("書き出し先: " + packaging::pathToUtf8(packaging::outputRoot(ed.project(), s)), 0);
    return true;
  }
  if (sub == "set") {
    if (a.size() < 4) return fail("使い方: package set KEY VALUE");
    std::string value = a[3];
    for (std::size_t i = 4; i < a.size(); ++i) value += " " + a[i];  // names with spaces
    if (!setValue(s, a[2], value)) return fail("設定できません: " + a[2] + " = " + value);
    return true;
  }
  if (sub == "check") {
    const std::vector<Issue> issues = panel.issues();
    for (const Issue& i : issues) print(std::string(i.severity == Severity::Error ? "エラー: " : "注意: ") + i.text, i.severity == Severity::Error ? 2 : 0);
    if (packaging::hasErrors(issues)) return false;
    print("書き出せます", 0);
    return true;
  }
  if (sub == "save") {
    std::string error;
    if (!panel.save(&error)) return fail(error);
    print(std::string("保存しました: ") + packaging::kSettingsFile, 0);
    return true;
  }
  if (sub == "export") {
    if (panel.exporting()) return fail("もう書き出しています");
    // each stage is printed when it starts and when it ends, so a person watching sees it move
    const Progress p = panel.job().run(panel.request(), [&](const Progress& now) {
      if (now.current < 0 || now.finished) return;
      const auto& st = now.stages[static_cast<std::size_t>(now.current)];
      if (st.state == StageState::Running) print("… " + st.label + "（経過 " + packaging::formatElapsed(now.seconds) + "）", 0);
    });
    report(p);
    return p.ok;
  }
  if (sub == "open") {
    panel.open(a.size() > 2 ? std::atoi(a[2].c_str()) : -1);
    return true;
  }
  if (sub == "start") {
    std::string error;
    panel.open();
    if (!panel.startExport(&error)) return fail(error);
    print("書き出しを始めました（package wait で終わりを待てます）", 0);
    return true;
  }
  if (sub == "wait") {
    while (panel.exporting()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const Progress p = panel.job().progress();
    if (!p.finished) return fail("書き出しは始まっていません");
    report(p);
    return p.ok;
  }
  return fail("使い方: package [status | set KEY VALUE | check | save | export | open [PAGE] | start | wait]");
}

}  // namespace devibe::app
