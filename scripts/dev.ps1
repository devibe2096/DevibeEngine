# Devibe Engine 開発用スクリプト
#
# R 用（エディターは build\default から動く）
#   run        : 起動（コードが変わっていたときだけビルド）。終わると黒い窓は閉じる
#   build      : R 用のエディターをビルドだけする
#   relaunch   : エディターの「最新にして開き直す」が使う。-WaitPid の終了を待ち、ビルドして -Project を開く
#
# AI・裏で開発する用（build\dev と build\asan だけを使う。R が起動中のエディターには触らない）
#   dev        : build\dev にビルド（Release）
#   test       : ふつうのテスト + メモリ検査(ASan)つきテスト
#   screenshot : 自動で斜めに歩かせて画面を build\screenshot.png に保存
#   console    : ウィンドウなしでコンソールのコマンドを実行  例) dev.ps1 console -Commands "status; list"
# 詳しくは docs\background-dev.md
param(
  [ValidateSet('run', 'test', 'screenshot', 'build', 'dev', 'console', 'relaunch')]
  [string]$Task = 'run',
  [int]$WaitPid = 0,
  [string]$Project = '',
  [string]$Commands = ''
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

$exe = Join-Path $root 'build\default\bin\Release\DevibeSandbox.exe'   # R's editor
$devExe = Join-Path $root 'build\dev\bin\Release\DevibeSandbox.exe'   # background (AI)

# True when some engine source is newer than the built program (then it must be built again).
function Test-NeedsBuild {
  if (-not (Test-Path $exe)) { return $true }
  $built = (Get-Item $exe).LastWriteTimeUtc
  $files = @(Get-Item (Join-Path $root 'CMakeLists.txt'), (Join-Path $root 'CMakePresets.json'))
  foreach ($d in 'engine', 'sandbox', 'cmake', 'tools', 'branding') {
    $files += Get-ChildItem (Join-Path $root $d) -Recurse -File -ErrorAction SilentlyContinue
  }
  return [bool]($files | Where-Object { $_.LastWriteTimeUtc -gt $built } | Select-Object -First 1)
}

# "Devibe Engine.lnk" in the top folder: double-click it to open the editor (no black window).
function New-Shortcut {
  $shell = New-Object -ComObject WScript.Shell
  $s = $shell.CreateShortcut((Join-Path $root 'Devibe Engine.lnk'))
  $s.TargetPath = $exe
  $s.WorkingDirectory = $root
  $s.IconLocation = "$exe,0"
  $s.Description = 'Devibe Engine editor'
  $s.Save()
}

switch ($Task) {
  'build' { Build 'default' 'release'; New-Shortcut }
  'run' {
    if (Test-NeedsBuild) {
      Write-Host 'コードが変わっているので、ビルドしてから開きます。' -ForegroundColor Yellow
      Build 'default' 'release'
    }
    New-Shortcut
    Start-Process -FilePath $exe -WorkingDirectory $root  # the editor runs on its own; this window closes
  }
  'dev' { Build 'dev' 'dev-release' }
  'console' {
    Build 'dev' 'dev-release'
    if (-not $Commands) { throw '-Commands "status; list" のように実行するコマンドを渡してください（対話で使うときは DevibeSandbox.exe --console にパイプで送る）' }
    # piped, so the window-less program prints here (and PowerShell waits for it)
    & $devExe --console --run $Commands | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'コンソールのコマンドが失敗しました' }
  }
  'relaunch' {
    $Host.UI.RawUI.WindowTitle = 'Devibe Engine を最新にしています'
    Write-Host 'Devibe Engine を最新のコードにしてから開き直します。' -ForegroundColor Cyan
    if ($WaitPid -gt 0) {
      Write-Host 'エディターが閉じるのを待っています…'
      Wait-Process -Id $WaitPid -Timeout 60 -ErrorAction SilentlyContinue
    }
    $failed = $false
    try { Build 'default' 'release' } catch { $failed = $true; Write-Host $_ -ForegroundColor Red }
    New-Shortcut
    $argsList = @()
    if ($Project) { $argsList = @('--project', "`"$Project`"") }
    if ($argsList.Count -gt 0) { Start-Process -FilePath $exe -ArgumentList $argsList -WorkingDirectory $root }
    else { Start-Process -FilePath $exe -WorkingDirectory $root }
    if ($failed) {
      Write-Host ''
      Write-Host 'ビルドに失敗したので、前の版で開きました。エラーはエディターの F2 →「ビルドエラー」で見られます。' -ForegroundColor Yellow
      Read-Host 'Enter で閉じます'
    }
  }
  'screenshot' {
    Build 'dev' 'dev-release'
    $out = Join-Path $root 'build\screenshot.png'
    Step 'スクリーンショット' { & $devExe --hidden --demo --frames 90 --selftest --screenshot $out }
    Write-Host "保存しました: $out" -ForegroundColor Green
  }
  'test' {
    Build 'dev' 'dev-debug'
    Step 'テスト（ふつう）' { & $ctest --preset dev }
    Build 'asan' 'asan'
    Step 'テスト（メモリ検査 ASan）' { & $ctest --preset asan }
    Write-Host ''
    Write-Host 'すべてのテストに合格しました。' -ForegroundColor Green
  }
}
