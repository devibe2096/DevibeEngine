# Devibe Engine 開発用スクリプト
#
# R 用（エディターは build\default から動く）
#   launch     : ショートカットが使う。最新なら黒い窓なしですぐ開き、古ければ run の窓でビルドしてから開く
#                -DryRun をつけると、どうするかを書くだけ（ビルドも起動もしない。AI の確認用）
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
  [ValidateSet('run', 'launch', 'test', 'screenshot', 'build', 'dev', 'console', 'relaunch')]
  [string]$Task = 'run',
  [int]$WaitPid = 0,
  [string]$Project = '',
  [string]$Commands = '',
  [switch]$DryRun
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

# The newest engine source file (or $null).
function Get-NewestSource {
  $files = @(Get-Item (Join-Path $root 'CMakeLists.txt'), (Join-Path $root 'CMakePresets.json'))
  foreach ($d in 'engine', 'sandbox', 'cmake', 'tools', 'branding') {
    $files += Get-ChildItem (Join-Path $root $d) -Recurse -File -ErrorAction SilentlyContinue
  }
  return $files | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
}

# True when some engine source is newer than the built program (then it must be built again).
function Test-NeedsBuild {
  if (-not (Test-Path $exe)) { return $true }
  $newest = Get-NewestSource
  return [bool]($newest -and $newest.LastWriteTimeUtc -gt (Get-Item $exe).LastWriteTimeUtc)
}

# After a good build the exe counts as up to date, even when only a file that does not change
# the program (a note, a picture) was newer. Otherwise every start would build again for nothing.
function Set-BuiltNow {
  if (Test-Path $exe) { (Get-Item $exe).LastWriteTime = Get-Date }
}

# R's editor (build\default) when it is already open, else $null.
function Get-RunningEditor {
  Get-Process DevibeSandbox -ErrorAction SilentlyContinue | Where-Object {
    try { $_.Path -and ([IO.Path]::GetFullPath($_.Path) -ieq [IO.Path]::GetFullPath($exe)) } catch { $false }
  } | Select-Object -First 1
}

# "Devibe Engine.lnk" in the top folder and on the desktop. Both go through "dev.ps1 launch",
# so they always open the newest code (they never point straight at an old exe).
function New-Shortcut {
  $shell = New-Object -ComObject WScript.Shell
  $ps = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
  $script = Join-Path $root 'scripts\dev.ps1'
  $icon = if (Test-Path $exe) { "$exe,0" } else { "$ps,0" }
  foreach ($dir in $root, [Environment]::GetFolderPath('Desktop')) {
    $s = $shell.CreateShortcut((Join-Path $dir 'Devibe Engine.lnk'))
    $s.TargetPath = $ps
    $s.Arguments = "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$script`" launch"
    $s.WorkingDirectory = $root
    $s.IconLocation = $icon
    $s.WindowStyle = 7   # minimized, so no black window flashes
    $s.Description = 'Devibe Engine editor (always the newest build)'
    $s.Save()
  }
}

# Build R's editor; when the build fails, say so and open the previous version (if there is one).
function Build-Editor {
  try { Build 'default' 'release'; Set-BuiltNow; return $true }
  catch {
    Write-Host $_ -ForegroundColor Red
    if (-not (Test-Path $exe)) { throw }
    return $false
  }
}

switch ($Task) {
  'build' { Build 'default' 'release'; Set-BuiltNow; New-Shortcut }
  'launch' {
    # Started hidden by the shortcut. Up to date: open the editor right away (no window).
    # Old: open a visible window that builds first ("run"), so R sees the progress.
    $needs = Test-NeedsBuild
    $running = Get-RunningEditor
    if ($DryRun) {
      $newest = Get-NewestSource
      Write-Host "exe          : $exe"
      Write-Host ("exe の時刻   : " + $(if (Test-Path $exe) { (Get-Item $exe).LastWriteTime } else { 'なし' }))
      Write-Host ("一番新しいコード: " + $(if ($newest) { "$($newest.LastWriteTime)  $($newest.FullName)" } else { 'なし' }))
      Write-Host "起動中のエディター: $(if ($running) { "あり (PID $($running.Id))" } else { 'なし' })"
      Write-Host ("するはずのこと: " + $(if ($needs) { 'ビルドしてから開く（run の窓を出す）' } else { 'そのまま開く' }))
      return
    }
    if (-not $needs) { Start-Process -FilePath $exe -WorkingDirectory $root; return }
    # run.bat = "dev.ps1 run" and it stops on errors, so the window stays open if something fails
    Start-Process -FilePath (Join-Path $root 'run.bat') -WorkingDirectory $root
  }
  'run' {
    if (Test-NeedsBuild) {
      if (Get-RunningEditor) {
        # The open editor holds its exe, so it cannot be built now.
        Write-Host 'エディターがもう開いていて、そのエディターは最新ではありません。' -ForegroundColor Yellow
        Write-Host 'エディターの右上の「最新にして開き直す」を押すか、エディターを閉じてからもう一度開いてください。'
        Read-Host 'Enter で閉じます'
        return
      }
      Write-Host 'コードが変わっているので、ビルドしてから開きます。' -ForegroundColor Yellow
      if (-not (Build-Editor)) {
        Write-Host ''
        Write-Host 'ビルドに失敗したので、前の版で開きます。エラーはエディターの F2 →「ビルドエラー」で見られます。' -ForegroundColor Yellow
        Read-Host 'Enter で開きます'
      }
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
    try { Build 'default' 'release'; Set-BuiltNow } catch { $failed = $true; Write-Host $_ -ForegroundColor Red }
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
