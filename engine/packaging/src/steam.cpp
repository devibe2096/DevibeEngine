#include "devibe/packaging/steam.h"

#include <algorithm>
#include <cctype>

namespace devibe::packaging {

namespace {

// Text inside "..." in a .vdf: no quotes, no line breaks, no backslashes (steamcmd's reader has
// its own ideas about those).
std::string vdfText(std::string s) {
  for (char& c : s) {
    if (c == '"') c = '\'';
    else if (c == '\\') c = '/';
    else if (c == '\r' || c == '\n' || c == '\t') c = ' ';
  }
  return s;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

// The branch to make live after the upload. "default" cannot be set from here (Steam refuses it:
// the public branch is switched by hand on the Steamworks site), so it counts as none.
std::string liveBranch(const SteamSettings& steam) {
  const std::string b = lower(steam.branch);
  return b == "default" || b == "public" ? std::string() : steam.branch;
}

}  // namespace

std::string steamAppBuildFileName(const SteamSettings& steam, bool preview) {
  return "app_build_" + steam.appId + (preview ? "_preview.vdf" : ".vdf");
}

std::string steamDepotBuildFileName(const SteamSettings& steam) { return "depot_build_" + steam.depotId + ".vdf"; }

std::string steamAppBuildVdf(const SteamSettings& steam, const std::string& description, bool preview) {
  std::string t;
  t += "\"AppBuild\"\r\n{\r\n";
  t += "\t\"AppID\" \"" + vdfText(steam.appId) + "\"\r\n";
  t += "\t\"Desc\" \"" + vdfText(description) + "\"\r\n";
  t += std::string("\t\"Preview\" \"") + (preview ? "1" : "0") + "\"\r\n";
  if (const std::string branch = liveBranch(steam); !branch.empty() && !preview)
    t += "\t\"SetLive\" \"" + vdfText(branch) + "\"\r\n";
  // both are seen from the folder this file is in (steam/scripts)
  t += "\t\"ContentRoot\" \"..\\content\"\r\n";
  t += "\t\"BuildOutput\" \"..\\output\"\r\n";
  t += "\t\"Depots\"\r\n\t{\r\n";
  t += "\t\t\"" + vdfText(steam.depotId) + "\" \"" + steamDepotBuildFileName(steam) + "\"\r\n";
  t += "\t}\r\n}\r\n";
  return t;
}

std::string steamDepotBuildVdf(const SteamSettings& steam) {
  std::string t;
  t += "\"DepotBuild\"\r\n{\r\n";
  t += "\t\"DepotID\" \"" + vdfText(steam.depotId) + "\"\r\n";
  t += "\t\"FileMapping\"\r\n\t{\r\n";
  t += "\t\t\"LocalPath\" \"*\"\r\n";
  t += "\t\t\"DepotPath\" \".\"\r\n";
  t += "\t\t\"Recursive\" \"1\"\r\n";
  t += "\t}\r\n";
  t += "\t\"FileExclusion\" \"*.pdb\"\r\n";
  t += "}\r\n";
  return t;
}

std::string steamUploadBat(const SteamSettings& steam, bool preview) {
  const std::string script = steamAppBuildFileName(steam, preview);
  std::string t;
  t += "@echo off\r\n";
  t += "chcp 65001 >nul\r\n";
  t += "setlocal\r\n";
  t += "rem Devibe Engine が書き出したファイルです。アップロードは、この bat を自分で実行したときだけ行われます。\r\n";
  t += "set \"HERE=%~dp0\"\r\n";
  t += "if \"%STEAMCMD%\"==\"\" set \"STEAMCMD=steamcmd.exe\"\r\n";
  t += "where \"%STEAMCMD%\" >nul 2>nul\r\n";
  t += "if errorlevel 1 if not exist \"%STEAMCMD%\" (\r\n";
  t += "  echo steamcmd.exe が見つかりません。\r\n";
  t += "  echo Steamworks SDK の tools\\ContentBuilder\\builder にあります。\r\n";
  t += "  echo この bat と同じフォルダーに置くか、環境変数 STEAMCMD に場所を入れてください。\r\n";
  t += "  pause\r\n";
  t += "  exit /b 1\r\n";
  t += ")\r\n";
  if (preview) {
    t += "echo 検査だけ行います（Steam には何もアップロードしません）。\r\n";
  } else {
    t += "echo App " + steam.appId + " / Depot " + steam.depotId + " を Steam にアップロードします。\r\n";
    t += "echo やめるときは、このウィンドウを閉じてください。\r\n";
  }
  t += "set /p STEAM_USER=Steam のアカウント名（ビルド用）: \r\n";
  t += "if \"%STEAM_USER%\"==\"\" exit /b 1\r\n";
  t += "\"%STEAMCMD%\" +login \"%STEAM_USER%\" +run_app_build \"%HERE%scripts\\" + script + "\" +quit\r\n";
  t += "echo.\r\n";
  t += "echo 終わりました（終了コード %ERRORLEVEL%）。くわしい記録は output フォルダーにあります。\r\n";
  t += "pause\r\n";
  return t;
}

std::string steamReadme(const PackageSettings& s) {
  const SteamSettings& st = s.steam;
  const std::string exe = s.exeName + ".exe";
  const std::string branch = liveBranch(st);
  std::string t;
  t += "\xEF\xBB\xBF";  // so Notepad reads it as UTF-8
  t += s.appName + " " + s.version + " ― Steam へのアップロード用フォルダー\r\n";
  t += "（Devibe Engine が書き出しました。アップロードそのものは、あなたが自分のアカウントで行います）\r\n\r\n";
  t += "■ このフォルダーの中身\r\n";
  t += "  content\\                ゲーム本体。この中身がそのままプレイヤーの PC に入ります\r\n";
  t += "  scripts\\" + steamAppBuildFileName(st, false) + "            アップロードの設定（App ID " + st.appId + "）\r\n";
  t += "  scripts\\" + steamAppBuildFileName(st, true) + "    検査だけする設定（アップロードしない）\r\n";
  t += "  scripts\\" + steamDepotBuildFileName(st) + "          どのファイルを入れるか（Depot ID " + st.depotId + "）\r\n";
  t += "  output\\                 steamcmd の記録とキャッシュ（最初は空）\r\n";
  t += "  check_steam.bat         検査だけ行う\r\n";
  t += "  upload_steam.bat        アップロードする\r\n\r\n";
  t += "■ はじめに 1 回だけすること（Steamworks のサイトで、あなたが行うこと）\r\n";
  t += "  1. Steamworks に登録して、アプリを作る（登録料の支払い・規約への同意があります）\r\n";
  t += "  2. アプリ管理 → SteamPipe → デポで、Depot ID が " + st.depotId + " になっていることを確かめる\r\n";
  t += "  3. アプリ管理 → インストール → 一般で「起動オプション」を足す\r\n";
  t += "       実行ファイル: " + exe + "     OS: Windows\r\n";
  t += "  4. アップロード用のアカウントを用意する（ふだんのアカウントとは別にし、\r\n";
  t += "     ビルドのアップロードに要る権限だけを付けるのがおすすめ。権限の名前は Steamworks の説明を見てください）\r\n";
  t += "  5. Steamworks SDK を入れて、tools\\ContentBuilder\\builder\\steamcmd.exe の場所を確かめる\r\n";
  t += "     （この bat と同じフォルダーに置くか、環境変数 STEAMCMD に場所を入れる）\r\n\r\n";
  t += "■ アップロードのたびにすること\r\n";
  t += "  1. check_steam.bat を実行する（設定とファイルの検査だけ。何もアップロードされません）\r\n";
  t += "  2. 問題がなければ upload_steam.bat を実行する。アカウント名を聞かれ、\r\n";
  t += "     そのあと steamcmd がパスワードと Steam Guard のコードを聞きます\r\n";
  if (branch.empty()) {
    t += "  3. Steamworks → SteamPipe → ビルドで、上がったビルドを確かめ、公開したいブランチに設定する\r\n";
    t += "     （default ブランチ＝一般公開への切り替えは、サイトで手で行う決まりです）\r\n";
  } else {
    t += "  3. アップロードが終わると、ブランチ「" + branch + "」に自動で設定されます\r\n";
    t += "     （default ブランチ＝一般公開への切り替えは、Steamworks のサイトで手で行います）\r\n";
  }
  t += "  4. Steam クライアントで自分のゲームを入れ直して、起動を確かめる\r\n\r\n";
  t += "■ 知っておくこと\r\n";
  t += "  ・このビルドには Steamworks SDK（実績・クラウドセーブ・オーバーレイ用の steam_api64.dll）は\r\n";
  t += "    入っていません。Steam から起動して遊ぶことはできますが、実績などは使えません。\r\n";
  t += "  ・パスワードと Steam Guard のコードは steamcmd に直接入れます。このフォルダーには保存されません。\r\n";
  t += "  ・ストアページの公開・価格・審査の提出は、Steamworks のサイトで別に行います。\r\n";
  return t;
}

}  // namespace devibe::packaging
