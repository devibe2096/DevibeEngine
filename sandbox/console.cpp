#include "console.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <imgui.h>

#include "devibe/platform/window.h"
#include "devibe/scene/components.h"
#include "devibe/scene/prefabs.h"
#include "devibe/scene/scene_world.h"
#include "devibe/version.h"
#include "editor.h"
#include "os_open.h"
#include "packaging/console_package.h"

namespace devibe::app {
namespace {

namespace fs = std::filesystem;

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

// Splits one command into words; "quoted words" may contain spaces.
std::vector<std::string> splitWords(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  bool quoted = false, any = false;
  for (char c : line) {
    if (c == '"') {
      quoted = !quoted;
      any = true;
    } else if (!quoted && (c == ' ' || c == '\t')) {
      if (any) out.push_back(cur);
      cur.clear();
      any = false;
    } else {
      cur += c;
      any = true;
    }
  }
  if (any) out.push_back(cur);
  return out;
}

// Splits "a; b; c" into commands (a ';' inside quotes stays).
std::vector<std::string> splitCommands(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  bool quoted = false;
  for (char c : line) {
    if (c == '"') quoted = !quoted;
    if ((c == ';' || c == '\n') && !quoted) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

bool toFloat(const std::string& s, float& out) {
  char* end = nullptr;
  out = std::strtof(s.c_str(), &end);
  return end && end != s.c_str() && *end == '\0';
}
bool toInt(const std::string& s, int& out) {
  char* end = nullptr;
  const long v = std::strtol(s.c_str(), &end, 10);
  out = static_cast<int>(v);
  return end && end != s.c_str() && *end == '\0';
}

std::string fmt(const char* f, double a, double b, double c) {
  char buf[96];
  std::snprintf(buf, sizeof buf, f, a, b, c);
  return buf;
}

constexpr const char* kHelp =
    "コマンド（; で区切ると続けて実行）:\n"
    "  help                       この説明\n"
    "  status                     版・プロジェクト・シーン・モード・物の数\n"
    "  list                       置いた物の一覧（番号 種類 位置）\n"
    "  kinds                      置ける物の種類\n"
    "  place 種類 X Y Z           物を置く（例: place cube 2 0 -1）。Ctrl+Z で戻せる\n"
    "  select 番号 / delete [番号] / move 番号 X Y Z\n"
    "  undo / redo\n"
    "  new [2d] / open ファイル / save [ファイル]   （new 2d は空の 2D シーン。ファイルはプロジェクトのフォルダーから見た場所でもよい）\n"
    "  layout godot / layout unreal   パネルの並び\n"
    "  panel 名前                 タブを前に出す（tools outliner fastscene details content filesystem console sequencer statetree）\n"
    "  play / edit                プレイモード / 編集モード\n"
    "  frames N                   ゲームを N フレーム進める（コマンドから使うとき）\n"
    "  screenshot ファイル        いまの画面を PNG で保存\n"
    "  export [フォルダー]        他のエンジン向けに書き出す（glTF・CSV・JSON）\n"
    "  expect count N             物の数が N でなければ失敗にする（テスト用）\n"
    "  log [N]                    logs/devibe.log の最後の N 行\n"
    "  restart                    最新のコードでビルドして開き直す（エディターのみ・保存してから）\n"
    "  tree / classes             ノードの木 / 足せるノードの種類\n"
    "  add 種類 [親] [名前]       ノードを足す（親はパス 例: Scene/Group）\n"
    "  node パス                  ノードを選ぶ\n"
    "  set パス プロパティ 値     プロパティを変える（例: set Cube position 1 0 2）\n"
    "  get パス プロパティ        プロパティを見る\n"
    "  reparent パス 親 / rename パス 名前 / remove パス   親を変える / 名前を変える / 消す\n"
    "  expect nodes N / expect prop パス プロパティ 値   （テスト用）\n"
    "  view 2d / view 3d          2D ビュー（2D と UI）/ 3D ビューにする\n"
    "  rect パス                  UI の部品の四角（画面 1280x720 での位置と大きさ）\n"
    "  expect rect パス x y 幅 高さ   （テスト用）\n"
    "  uiclick パス               プレイ中に UI のボタンを押す\n"
    "  modules                    入っているモジュール（2d, ui ...）\n"
    "  sound パス / expect playing パス [false]   音を鳴らす / 鳴っているか（テスト用）\n"
    "  collision / collision show on|off     当たり判定の形の数 / ビューに形を出す\n"
    "  trace X0 Y0 Z0 X1 Y1 Z1 [チャンネル]  線を飛ばして何に当たるか（2D は trace2d）\n"
    "  events                     このプレイで起きた当たり判定のイベント（BeginOverlap など）\n"
    "  expect trace ... チャンネル パス|none / expect overlap A B [false] / expect event 文字...   （テスト用）\n"
    "  player X Y Z               プレイヤーを動かす（プレイ中。壁には止められる）\n"
    "  effect 名前 [親] [2d]      出来合いのパーティクル（Fountain Fire Smoke Sparks Rain Snow Magic Explosion Fireflies）\n"
    "  particles パス / particles restart パス / particles check   エミッターの粒の数 / 出し直す / GPU の計算の確かめ\n"
    "  expect particles パス 最小 [最大]   （テスト用）\n"
    "  material / material templates / material new テンプレート [名前] / material info パス / material open パス   マテリアル（ノードで作る材質）\n"
    "  material add パス 種類 / material connect パス 元 ピン 先 ピン / material value パス ノード 名前 数... / material text パス ノード 名前 文字\n"
    "  material check             GPU の計算が CPU と同じか確かめる / expect material パス ok|error|params N|nodes N   （テスト用）\n"
    "  seq                        シーケンス（カットシーン）の一覧。seq info シーケンス で中身\n"
    "  seq key シーケンス ノード プロパティ 時間 [値...] [constant|linear|cubic]   キーを打つ（値を省くと今の値）\n"
    "  seq track / delkey / deltrack / clear   トラックを足す / キーを消す / トラックを消す / 空にする\n"
    "  seq cut シーケンス 時間 カメラ|game [ブレンド秒] / seq trigger シーケンス 時間 ノード / seq fade シーケンス 時間 値\n"
    "  seq show シーケンス 時間 / seq hide      編集中: その瞬間をビューに出す / 置いた状態に戻す\n"
    "  seq play シーケンス [時間] / seq stop [シーケンス]   再生（プレイ中はゲームで、編集中はプレビュー）/ 止める\n"
    "  seq autokey on|off / seq look on|off / seq loop on|off / seq camera [名前]   自動キー / カメラカットの絵で見る / くり返す / 今の視点でカメラを作る\n"
    "  expect seq シーケンス playing|stopped|time 最小 最大|tracks N|keys ノード プロパティ N / expect fade 最小 最大 / expect view X Y Z 距離   （テスト用）\n"
    "  post パス 設定 値...       見た目の箱の設定を変える（例: post PostVolume lens.tonemapper aces / post PostVolume bloom.intensity 0.5）\n"
    "  shade X Y Z                絵の、その場所が映っている所の明るさ（0 黒 〜 1 白。パネルなしの絵で測る）\n"
    "  expect shade X Y Z 最小 最大 / expect brighter X1 Y1 Z1 X2 Y2 Z2 [差]   明るさが範囲内か / 1 つめが 2 つめより明るいか（テスト用）\n"
    "  st / st event パス 名前     ステートツリーの様子 / プレイ中の木にイベントを送る\n"
    "  expect state パス 状態名    その状態が動いていなければ失敗（テスト用）\n"
    "  clear                     この画面を消す\n"
    "  quit                       終わる（--console のときだけ）";

}  // namespace

Console::Console(Editor& editor, fs::path engineRoot) : ed_(editor), root_(std::move(engineRoot)) {}

void Console::print(const std::string& text, int kind) {
  std::istringstream ss(text);
  std::string line;
  while (std::getline(ss, line)) {
    lines_.push_back({line, kind});
    std::printf("%s%s\n", kind == 1 ? "> " : kind == 2 ? "[エラー] " : "", line.c_str());
  }
  std::fflush(stdout);
  if (lines_.size() > 2000) lines_.erase(lines_.begin(), lines_.begin() + 500);
  scrollToEnd_ = true;
}

fs::path Console::resolve(const std::string& file) const {
  fs::path p = fromUtf8(file);
  if (p.is_absolute()) return p;
  return ed_.project().dir / p;
}

bool Console::run(const std::string& line) {
  bool ok = true;
  const auto cmds = splitCommands(line);
  for (std::size_t i = 0; i < cmds.size(); ++i) {
    const std::string& cmd = cmds[i];
    const auto args = splitWords(cmd);
    if (args.empty()) continue;
    print(cmd.substr(cmd.find_first_not_of(" \t")), 1);
    if (!runOne(args)) {
      ++errors_;
      ok = false;
    }
    // "frames N" / "screenshot": the rest waits until the frames ran and the picture is saved
    if (headless && (framesToRun > 0 || !pendingScreenshot.empty()) && i + 1 < cmds.size()) {
      waiting.insert(waiting.begin(), cmds.begin() + static_cast<std::ptrdiff_t>(i + 1), cmds.end());
      break;
    }
  }
  return ok;
}

bool Console::runOne(const std::vector<std::string>& a) {
  const std::string& c = a[0];
  auto fail = [&](const std::string& why) {
    print(why, 2);
    return false;
  };
  auto objectAt = [&](const std::string& s, ecs::Entity& out) {
    int i = 0;
    const auto list = scene::objectEntities(ed_.reg_);
    if (!toInt(s, i) || i < 0 || i >= static_cast<int>(list.size())) return false;
    out = list[static_cast<std::size_t>(i)];
    return true;
  };
  auto vec3At = [&](std::size_t first, glm::vec3& v) {
    return a.size() >= first + 3 && toFloat(a[first], v.x) && toFloat(a[first + 1], v.y) && toFloat(a[first + 2], v.z);
  };

  if (c == "help" || c == "?") {
    print(kHelp);
    return true;
  }
  {
    bool handled = false;
    const bool r = runNodeCommand(a, handled);
    if (handled) return r;
  }
  {  // "package ...": builds to share (sandbox/packaging/console_package.cpp)
    bool handled = false;
    const bool r = runPackageCommand(ed_, a, handled, [this](const std::string& text, int kind) { print(text, kind); });
    if (handled) return r;
  }
  if (c == "status") {
    const auto objs = ed_.objects();
    const fs::path& file = ed_.currentFile();
    print(std::string("Devibe Engine ") + DEVIBE_VERSION + "  プロジェクト: " + ed_.project().name + " (" +
          toUtf8(ed_.project().dir) + ")");
    print("シーン: " + (file.empty() ? std::string("（まだ保存していない）") : toUtf8(file)) +
          (ed_.isDirty() ? "  ＊未保存の変更あり" : ""));
    print(std::string("モード: ") + (ed_.mode() == Mode::Play ? "プレイ" : "編集") + "  物: " +
          std::to_string(objs.size()) + " 個  選択: " +
          (ed_.reg_.valid(ed_.selected_) ? "あり" : "なし") + (headless ? "  (ウィンドウなし)" : ""));
    if (codeNewer_) print("コードがこのプログラムより新しくなっています（restart で取り込めます）");
    return true;
  }
  if (c == "list") {
    const auto list = scene::objectEntities(ed_.reg_);
    for (std::size_t i = 0; i < list.size(); ++i) {
      const auto& o = ed_.reg_.get<scene::SceneObject>(list[i]);
      const auto& t = ed_.reg_.get<scene::Transform>(list[i]);
      print(std::to_string(i) + "  " + scene::prefabInfo(o.kind).id +
            fmt("  (%.2f, %.2f, %.2f)", t.position.x, t.position.y, t.position.z) +
            (list[i] == ed_.selected_ ? "  ← 選択中" : ""));
    }
    print(std::to_string(list.size()) + " 個");
    return true;
  }
  if (c == "kinds") {
    std::string s;
    for (const scene::PrefabInfo& p : scene::allPrefabs())
      if (p.kind != scene::PrefabKind::Player) s += std::string(p.id) + "（" + p.labelJa + "）  ";
    print(s);
    return true;
  }
  if (c == "place") {
    glm::vec3 pos{0.0f};
    if (a.size() < 2) return fail("使い方: place 種類 X Y Z（種類は kinds で見られます）");
    const auto kind = scene::prefabFromId(a[1]);
    if (!kind || *kind == scene::PrefabKind::Player) return fail("その種類はありません: " + a[1] + "（kinds で一覧）");
    if (a.size() > 2 && !vec3At(2, pos)) return fail("位置は数字 3 つで: place " + a[1] + " X Y Z");
    if (ed_.mode() == Mode::Play) ed_.setMode(Mode::Edit);
    ed_.selected_ = ed_.spawnForTest(scene::makeDefaultObject(*kind, pos));
    ed_.commitEdit();
    print("置きました: " + a[1] + " 番号 " + std::to_string(scene::objectEntities(ed_.reg_).size() - 1));
    return true;
  }
  if (c == "select") {
    ecs::Entity e = ecs::kNullEntity;
    if (a.size() < 2 || !objectAt(a[1], e)) return fail("使い方: select 番号（list で番号が見られます）");
    ed_.selected_ = e;
    return true;
  }
  if (c == "delete") {
    if (a.size() >= 2) {
      ecs::Entity e = ecs::kNullEntity;
      if (!objectAt(a[1], e)) return fail("その番号の物はありません");
      ed_.selected_ = e;
    }
    if (!ed_.reg_.valid(ed_.selected_)) return fail("消す物が選ばれていません");
    if (ed_.reg_.get<scene::SceneObject>(ed_.selected_).kind == scene::PrefabKind::Player)
      return fail("プレイヤーは消せません（1人必要です）");
    ed_.deleteSelected();
    print("消しました");
    return true;
  }
  if (c == "move") {
    ecs::Entity e = ecs::kNullEntity;
    glm::vec3 pos;
    if (a.size() < 5 || !objectAt(a[1], e) || !vec3At(2, pos)) return fail("使い方: move 番号 X Y Z");
    ed_.reg_.get<scene::Transform>(e).position = pos;
    ed_.commitEdit();
    return true;
  }
  if (c == "undo" || c == "redo") {
    const bool undo = c == "undo";
    if (undo ? !ed_.history_.canUndo() : !ed_.history_.canRedo()) return fail(undo ? "戻せる操作がありません" : "やり直せる操作がありません");
    ed_.applyUndoState(undo ? ed_.history_.undo() : ed_.history_.redo());
    return true;
  }
  if (c == "new") {
    if (a.size() >= 2 && a[1] == "2d") ed_.newScene2D();
    else ed_.newScene();
    return true;
  }
  if (c == "layout") {
    if (a.size() < 2 || (a[1] != "godot" && a[1] != "unreal")) return fail("使い方: layout godot / layout unreal");
    ed_.setLayout(a[1] == "unreal" ? Layout::Unreal : Layout::Godot);
    return true;
  }
  if (c == "panel") {
    static const char* const kPanels[] = {"###tools",   "###outliner",   "###fastscene", "###details", "###content",
                                          "###filesystem", "###console", "###sequencer", "###statetree"};
    for (const char* id : kPanels) {
      if (a.size() >= 2 && a[1] == id + 3) {
        ed_.focusPanel(id);
        return true;
      }
    }
    return fail("使い方: panel tools / outliner / fastscene / details / content / filesystem / console / sequencer / statetree");
  }
  if (c == "open") {
    if (a.size() < 2) return fail("使い方: open ファイル");
    if (!ed_.openScene(resolve(a[1]))) return fail("開けませんでした: " + a[1]);
    print("開きました: " + toUtf8(resolve(a[1])));
    return true;
  }
  if (c == "save") {
    fs::path file = a.size() >= 2 ? resolve(a[1]) : ed_.currentFile();
    if (file.empty()) return fail("まだ名前がありません: save ファイル名 で保存してください");
    if (!ed_.saveScene(file)) return fail("保存できませんでした: " + toUtf8(file));
    print("保存しました: " + toUtf8(file));
    return true;
  }
  if (c == "play" || c == "edit") {
    ed_.setMode(c == "play" ? Mode::Play : Mode::Edit);
    return true;
  }
  if (c == "frames" || c == "wait") {
    int n = 0;
    if (a.size() < 2 || !toInt(a[1], n) || n < 0) return fail("使い方: frames N");
    framesToRun += n;
    return true;
  }
  if (c == "screenshot") {
    if (a.size() < 2) return fail("使い方: screenshot ファイル.png");
    pendingScreenshot = toUtf8(fromUtf8(a[1]).is_absolute() ? fromUtf8(a[1]) : fs::absolute(fromUtf8(a[1])));
    screenshotFrames = 3;  // let the panels settle first
    return true;
  }
  if (c == "export") {
    const fs::path dir = a.size() >= 2 ? resolve(a[1]) : ed_.exportDir();
    const int n = ed_.exportForOtherEngines(dir);
    if (n < 0) return fail("書き出せませんでした");
    print("書き出しました: " + std::to_string(n) + " ファイル → " + toUtf8(dir));
    return true;
  }
  if (c == "expect") {
    int n = 0;
    if (a.size() < 3 || a[1] != "count" || !toInt(a[2], n)) return fail("使い方: expect count N");
    const int have = static_cast<int>(ed_.objects().size());
    if (have != n) return fail("物の数が違います: " + std::to_string(have) + " 個（期待 " + std::to_string(n) + " 個）");
    print("OK: 物は " + std::to_string(have) + " 個");
    return true;
  }
  if (c == "log") {
    int n = 20;
    if (a.size() >= 2 && (!toInt(a[1], n) || n <= 0)) return fail("使い方: log [行数]");
    std::ifstream f(root_ / "logs" / "devibe.log");
    std::vector<std::string> all;
    for (std::string l; std::getline(f, l);) all.push_back(l);
    if (all.empty()) print("（ログはまだ空です）");
    for (std::size_t i = all.size() > static_cast<std::size_t>(n) ? all.size() - n : 0; i < all.size(); ++i)
      lines_.push_back({all[i], 0});  // only on screen: printing it would add it to the same log again
    if (!headless) return true;
    for (std::size_t i = all.size() > static_cast<std::size_t>(n) ? all.size() - n : 0; i < all.size(); ++i)
      std::printf("%s\n", all[i].c_str());
    return true;
  }
  if (c == "clear") {
    lines_.clear();
    return true;
  }
  if (c == "restart") {
    if (headless) return fail("restart はエディターの中でだけ使えます");
    return restartWithLatest();
  }
  if (c == "quit" || c == "exit") {
    if (!headless) return fail("エディターはコマンドでは閉じません（ウィンドウの × で閉じてください）");
    quit = true;
    return true;
  }
  return fail("知らないコマンドです: " + c + "（help で一覧）");
}

void Console::screenshotSaved(bool ok) {
  if (ok) print("画面を保存しました: " + pendingScreenshot);
  else {
    ++errors_;
    print("画面を保存できませんでした: " + pendingScreenshot, 2);
  }
  pendingScreenshot.clear();
}

// ---------------------------------------------------------------- newer code and restart

bool Console::scanForNewerCode() const {
  std::error_code ec;
  const auto built = fs::last_write_time(exe_, ec);
  if (ec) return false;
  auto newer = [&](const fs::path& p) {
    std::error_code e;
    const auto t = fs::last_write_time(p, e);
    return !e && t > built;
  };
  for (const char* f : {"CMakeLists.txt", "CMakePresets.json"})
    if (newer(root_ / f)) return true;
  for (const char* d : {"engine", "sandbox", "cmake", "tools"}) {
    for (fs::recursive_directory_iterator it(root_ / d, ec), end; !ec && it != end; it.increment(ec)) {
      if (it->is_regular_file(ec) && newer(it->path())) return true;
    }
  }
  return false;
}

void Console::tick(float dt) {
  if (exe_.empty()) return;
  watchAge_ += dt;
  if (watchAge_ < 3.0f) return;
  watchAge_ = 0.0f;
  codeNewer_ = scanForNewerCode();
}

bool Console::restartWithLatest() {
  if (ed_.isDirty()) {
    print("保存していない変更があります。先に保存（Ctrl+S）してから restart してください", 2);
    return false;
  }
#if defined(_WIN32)
  const fs::path script = root_ / "scripts" / "dev.ps1";
  const std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"" + script.wstring() +
                           L"\" relaunch -WaitPid " + std::to_wstring(currentProcessId()) + L" -Project \"" +
                           ed_.project().dir.wstring() + L"\"";
  if (!startProgramInNewWindow(cmd, root_)) {
    print("開き直す準備ができませんでした（PowerShell を起動できません）", 2);
    return false;
  }
  print("最新のコードでビルドしてから開き直します（黒い窓に進み具合が出ます）");
  ed_.window_.requestClose();
  return true;
#else
  print("restart は今は Windows だけです。run.command で開き直してください", 2);
  return false;
#endif
}

// ---------------------------------------------------------------- the tab

int Console::historyCallback(void* raw) {
  auto* data = static_cast<ImGuiInputTextCallbackData*>(raw);
  if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || history_.empty()) return 0;
  const int n = static_cast<int>(history_.size());
  if (data->EventKey == ImGuiKey_UpArrow) historyPos_ = historyPos_ < 0 ? n - 1 : std::max(0, historyPos_ - 1);
  else if (data->EventKey == ImGuiKey_DownArrow) historyPos_ = historyPos_ < 0 || historyPos_ + 1 >= n ? -1 : historyPos_ + 1;
  data->DeleteChars(0, data->BufTextLen);
  if (historyPos_ >= 0) data->InsertChars(0, history_[static_cast<std::size_t>(historyPos_)].c_str());
  return 0;
}

void Console::readLogTail() {
  std::error_code ec;
  const fs::path file = root_ / "logs" / "devibe.log";
  const auto size = fs::file_size(file, ec);
  if (ec || size == logSize_) return;
  logSize_ = size;
  std::ifstream f(file);
  logLines_.clear();
  for (std::string l; std::getline(f, l);) logLines_.push_back(l);
  if (logLines_.size() > 500) logLines_.erase(logLines_.begin(), logLines_.end() - 500);
}

void Console::draw(bool ja, bool* open) {
  if (!ImGui::Begin(ja ? "コンソール###console" : "Console###console", open)) {
    ImGui::End();
    return;
  }
  if (codeNewer_) {
    ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "%s",
                       T(ja, "コードが新しくなっています（AI が変えました）", "The code is newer than this program"));
    ImGui::SameLine();
    if (ImGui::SmallButton(T(ja, "最新にして開き直す", "Restart with latest"))) restartWithLatest();
  }
  if (ImGui::SmallButton(showLog_ ? T(ja, "コマンドを見る", "Commands") : T(ja, "ログを見る", "Log"))) {
    showLog_ = !showLog_;
    logSize_ = 0;
  }
  ImGui::SameLine();
  if (ImGui::SmallButton(T(ja, "消す", "Clear"))) lines_.clear();
  ImGui::SameLine();
  ImGui::TextDisabled("%s", T(ja, "help でコマンド一覧", "type help"));

  const float inputH = ImGui::GetFrameHeightWithSpacing();
  ImGui::BeginChild("##lines", ImVec2{0, -inputH}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  if (showLog_) {
    logAge_ += ImGui::GetIO().DeltaTime;
    if (logAge_ > 1.0f) {
      logAge_ = 0.0f;
      const auto before = logSize_;
      readLogTail();
      if (logSize_ != before) scrollToEnd_ = true;
    }
    for (const std::string& l : logLines_) ImGui::TextUnformatted(l.c_str());
  } else {
    for (const Line& l : lines_) {
      if (l.kind == 1) ImGui::TextColored(ImVec4{0.55f, 0.8f, 1.0f, 1.0f}, "> %s", l.text.c_str());
      else if (l.kind == 2) ImGui::TextColored(ImVec4{1.0f, 0.45f, 0.4f, 1.0f}, "%s", l.text.c_str());
      else ImGui::TextUnformatted(l.text.c_str());
    }
  }
  if (scrollToEnd_) {
    ImGui::SetScrollHereY(1.0f);
    scrollToEnd_ = false;
  }
  ImGui::EndChild();

  ImGui::SetNextItemWidth(-1.0f);
  if (refocus_) {
    ImGui::SetKeyboardFocusHere();
    refocus_ = false;
  }
  const auto flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory;
  auto cb = [](ImGuiInputTextCallbackData* d) { return static_cast<Console*>(d->UserData)->historyCallback(d); };
  if (ImGui::InputTextWithHint("##cmd", T(ja, "コマンド（例: place cube 2 0 1）", "command"), input_, sizeof input_, flags, cb, this)) {
    const std::string line = input_;
    input_[0] = '\0';
    if (line.find_first_not_of(" \t") != std::string::npos) {
      history_.push_back(line);
      historyPos_ = -1;
      showLog_ = false;
      run(line);
    }
    refocus_ = true;  // keep typing
  }
  ImGui::End();
}

}  // namespace devibe::app
