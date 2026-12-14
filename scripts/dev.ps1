# Devibe Engine 開発用スクリプト
#   run        : ビルドしてゲームを起動
#   test       : ふつうのテスト + メモリ検査(ASan)つきテスト
#   screenshot : 自動で斜めに歩かせて画面を build\screenshot.png に保存
param(
  [ValidateSet('run', 'test', 'screenshot', 'build')]
  [string]$Task = 'run'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

function Find-CMake {
  $c = Get-Command cmake -ErrorAction SilentlyContinue
  if ($c) { return $c.Source }
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $p = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if (Test-Path $p) { return $p }
  }
  throw 'CMake が見つかりません。Visual Studio Build Tools (C++) を入れてください。'
}

$cmake = Find-CMake
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'

function Step([string]$title, [scriptblock]$block) {
  Write-Host ''
  Write-Host "=== $title ===" -ForegroundColor Cyan
  & $block
  if ($LASTEXITCODE -ne 0) { throw "失敗しました: $title" }
}

function Build([string]$preset, [string]$buildPreset) {
  Step "準備 ($preset)" { & $cmake --preset $preset | Out-Null }
  # The build log is kept so the in-app code viewer can list errors and jump to them.
  $log = Join-Path $root 'build\last_build.log'
  Step "ビルド ($buildPreset)" { & $cmake --build --preset $buildPreset -- /m /v:minimal /nologo "/flp:LogFile=$log;Verbosity=minimal;Encoding=UTF-8" }
}

switch ($Task) {
  'build' { Build 'default' 'release' }
  'run' {
    Build 'default' 'release'
    Step '起動' { & "$root\build\default\bin\Release\DevibeSandbox.exe" }
  }
  'screenshot' {
    Build 'default' 'release'
    $out = Join-Path $root 'build\screenshot.png'
    Step 'スクリーンショット' { & "$root\build\default\bin\Release\DevibeSandbox.exe" --hidden --demo --frames 90 --selftest --screenshot $out }
    Write-Host "保存しました: $out" -ForegroundColor Green
  }
  'test' {
    Build 'default' 'debug'
    Step 'テスト（ふつう）' { & $ctest --preset debug }
    Build 'asan' 'asan'
    Step 'テスト（メモリ検査 ASan）' { & $ctest --preset asan }
    Write-Host ''
    Write-Host 'すべてのテストに合格しました。' -ForegroundColor Green
  }
}
