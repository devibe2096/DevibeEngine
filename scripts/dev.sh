#!/usr/bin/env bash
# Devibe Engine development script for macOS / Linux (the Windows one is dev.ps1).
#   run        : open the editor (build first only when the code changed)
#   build      : build
#   test       : normal tests + tests with the memory checker (AddressSanitizer)
#   screenshot : walk diagonally by itself and save build/screenshot.png
# Needs CMake and Ninja (macOS: brew install cmake ninja) and a C++ compiler
# (macOS: xcode-select --install).
set -euo pipefail
task="${1:-run}"
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

for tool in cmake ninja; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "$tool が見つかりません。macOS なら: brew install cmake ninja" >&2
    exit 1
  fi
done

if [[ "$(uname)" == "Darwin" ]]; then
  exe="$root/build/unix/bin/Release/DevibeSandbox.app/Contents/MacOS/DevibeSandbox"
  app="$root/build/unix/bin/Release/DevibeSandbox.app"
else
  exe="$root/build/unix/bin/Release/DevibeSandbox"
  app=""
fi

step() { echo; echo "=== $1 ==="; }
build() {  # build <configure preset> <build preset>
  step "準備 ($1)"
  cmake --preset "$1" >/dev/null
  step "ビルド ($2)"
  cmake --build --preset "$2" 2>&1 | tee "$root/build/last_build.log"
}
needs_build() {  # true when some engine source is newer than the built program
  [[ ! -x "$exe" ]] && return 0
  [[ -n "$(find CMakeLists.txt CMakePresets.json engine sandbox cmake tools branding -newer "$exe" -type f 2>/dev/null | head -n 1)" ]]
}

case "$task" in
  build) build unix unix-release ;;
  run)
    if needs_build; then
      echo "コードが変わっているので、ビルドしてから開きます。"
      build unix unix-release
    fi
    if [[ -n "$app" ]]; then open "$app" --args --root "$root"; else (cd "$root" && "$exe" &) ; fi
    ;;
  test)
    build unix unix-debug
    step "テスト（ふつう）"
    ctest --preset unix
    build unix-asan unix-asan
    step "テスト（メモリ検査 ASan）"
    ctest --preset unix-asan
    echo; echo "すべてのテストに合格しました。"
    ;;
  screenshot)
    build unix unix-release
    "$exe" --root "$root" --hidden --demo --frames 90 --selftest --screenshot "$root/build/screenshot.png"
    echo "保存しました: $root/build/screenshot.png"
    ;;
  *) echo "使い方: scripts/dev.sh [run|build|test|screenshot]" >&2; exit 2 ;;
esac
