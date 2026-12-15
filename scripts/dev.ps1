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

# The folder a build folder's CMakeCache.txt was made for, or $null when it is in the right place
# (or not made yet). It is wrong after the whole project folder was moved: CMake then refuses to run.
function Get-StaleCacheSource([string]$preset) {
  $cache = Join-Path $root "build\$preset\CMakeCache.txt"
  if (-not (Test-Path $cache)) { return $null }
  $m = Select-String -Path $cache -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$' | Select-Object -First 1
  if (-not $m) { return $null }
  $made = $m.Matches[0].Groups[1].Value
  try { if ([IO.Path]::GetFullPath($made).TrimEnd('\') -ieq [IO.Path]::GetFullPath($root).TrimEnd('\')) { return $null } } catch {}
  return $made
}

# A build folder made in the old place cannot be used again. It is moved aside (not deleted) to
# build\<preset>_old_<time>, and the build starts fresh. R's folder (default) asks first.
function Repair-MovedBuild([string]$preset) {
  $made = Get-StaleCacheSource $preset
  if (-not $made) { return }
  $dir = Join-Path $root "build\$preset"
  Write-Host ''
  Write-Host "build\$preset は前の場所 ($made) で作られたので、このままではビルドできません。" -ForegroundColor Yellow
  if ($preset -eq 'default') {
    Write-Host "build\$preset を build\${preset}_old_… に移して（消しません）、最初からビルドし直します。数分かかります。"
    $a = Read-Host 'よければ Y、やめるなら Enter'
    if ($a -notmatch '^[Yy]') { throw "やめました: build\$preset は前の場所のままです" }
  }
  $old = Join-Path $root ("build\{0}_old_{1}" -f $preset, (Get-Date -Format 'yyyyMMdd_HHmmss'))
  Move-Item -LiteralPath $dir -Destination $old
  Write-Host "移しました: $old （新しいビルドで動いたら消してかまいません）" -ForegroundColor Cyan
}

# 0:07 / 2:35
function Format-Elapsed([TimeSpan]$t) { '{0}:{1:00}' -f [int][Math]::Floor($t.TotalMinutes), $t.Seconds }

# Runs a program and shows that it is still working: a turning mark, the stage and the time so far
# (in a real window, redrawn on one line; when the output goes to a file or another program,
# a plain line every 5 seconds). -ShowOutput prints the program's lines as they come; without it
# they are kept and only the newest one is shown next to the mark. Returns @{ Code; Lines }.
function Invoke-WithProgress([string]$stage, [string]$file, [string]$arguments, [switch]$ShowOutput) {
  Write-Host ''
  Write-Host "=== $stage ===" -ForegroundColor Cyan
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = $file
  $psi.Arguments = $arguments
  $psi.WorkingDirectory = $root
  $psi.UseShellExecute = $false
  $psi.CreateNoWindow = $true
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  $enc = [Console]::OutputEncoding   # what the programs write in (same as running them directly)
  $psi.StandardOutputEncoding = $enc
  $psi.StandardErrorEncoding = $enc
  $p = [System.Diagnostics.Process]::Start($psi)

  $lines = New-Object System.Collections.Generic.List[string]
  $readers = @($p.StandardOutput, $p.StandardError)
  $tasks = @($readers[0].ReadLineAsync(), $readers[1].ReadLineAsync())
  $frames = '|', '/', '-', '\'
  $i = 0
  $last = ''
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $plain = [Console]::IsOutputRedirected
  $nextPlain = 5
  $width = 79
  try { $width = [Math]::Max(40, [Console]::WindowWidth - 1) } catch {}
  $clear = { if (-not $plain) { Write-Host ("`r" + (' ' * $width) + "`r") -NoNewline } }
  $exitedAt = $null

  while ($tasks[0] -or $tasks[1]) {
    $got = $false
    for ($k = 0; $k -lt 2; $k++) {
      $t = $tasks[$k]
      if ($t -and $t.IsCompleted) {
        $line = $t.Result
        if ($null -eq $line) { $tasks[$k] = $null; continue }
        $lines.Add($line)
        if ($line.Trim()) { $last = $line.Trim() }
        if ($ShowOutput) { & $clear; Write-Host $line }
        $tasks[$k] = $readers[$k].ReadLineAsync()
        $got = $true
      }
    }
    if ($got) { continue }
    # a program can leave helper processes holding the output open: stop waiting soon after it ends
    if ($p.HasExited) {
      if (-not $exitedAt) { $exitedAt = $sw.Elapsed }
      elseif (($sw.Elapsed - $exitedAt).TotalSeconds -gt 3) { break }
    }
    $time = Format-Elapsed $sw.Elapsed
    if ($plain) {
      if ($sw.Elapsed.TotalSeconds -ge $nextPlain) {
        Write-Host "  ... $stage  $time 経過"
        $nextPlain += 5
      }
    } else {
      $text = "  $($frames[$i % 4]) $stage  $time 経過"
      if (-not $ShowOutput -and $last) { $text += "  $last" }
      if ($text.Length -gt $width) { $text = $text.Substring(0, $width) }
      Write-Host ("`r" + $text.PadRight($width)) -NoNewline -ForegroundColor DarkCyan
      $i++
    }
    Start-Sleep -Milliseconds 150
  }
  $p.WaitForExit()
  & $clear
  $ok = $p.ExitCode -eq 0
  Write-Host ("  {0} {1}  {2}" -f $(if ($ok) { '済み' } else { '失敗' }), $stage, (Format-Elapsed $sw.Elapsed)) `
    -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
  return @{ Code = $p.ExitCode; Lines = $lines }
}

function Build([string]$preset, [string]$buildPreset) {
  # The build log is kept so the in-app code viewer can list errors and jump to them.
  $log = Join-Path $root 'build\last_build.log'
  Repair-MovedBuild $preset
  $total = [Diagnostics.Stopwatch]::StartNew()
  $r = Invoke-WithProgress "準備 ($preset)" $cmake "--preset $preset"
  if ($r.Code -ne 0) {
    # show it and keep it in the log too (before, a failed "準備" left the old log there)
    $r.Lines | ForEach-Object { Write-Host $_ -ForegroundColor Red }
    $r.Lines | Set-Content -LiteralPath $log -Encoding UTF8
    throw "失敗しました: 準備 ($preset)"
  }
  # /nr:false: no helper MSBuild left running afterwards (it would hold this window's output open)
  $r = Invoke-WithProgress "ビルド ($buildPreset)" $cmake `
    "--build --preset $buildPreset -- /m /nr:false /v:minimal /nologo `"/flp:LogFile=$log;Verbosity=minimal;Encoding=UTF-8`"" -ShowOutput
  if ($r.Code -ne 0) { throw "失敗しました: ビルド ($buildPreset)" }
  Write-Host ("ビルドの合計時間: {0}" -f (Format-Elapsed $total.Elapsed)) -ForegroundColor Green
}

# The last stage, so R sees the editor is on its way (it takes a moment to show its window).
function Start-Editor([string[]]$editorArgs) {
  Write-Host ''
  Write-Host '=== 起動 ===' -ForegroundColor Cyan
  if ($editorArgs) { Start-Process -FilePath $exe -ArgumentList $editorArgs -WorkingDirectory $root }
  else { Start-Process -FilePath $exe -WorkingDirectory $root }
  Write-Host '  エディターを開きました（窓が出るまで少しかかります）' -ForegroundColor Green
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
      $stale = Get-StaleCacheSource 'default'
      Write-Host ("build\default のキャッシュ: " + $(if ($stale) { "前の場所 ($stale) → ビルド前に build\default_old_… へ移す（R に Y/N で確認）" } else { 'OK' }))
      Write-Host ("するはずのこと: " + $(if ($needs) { 'ビルドしてから開く（run の窓を出す）' } else { 'そのまま開く' }))
      return
    }
    if (-not $needs) { Start-Process -FilePath $exe -WorkingDirectory $root; return }
    # run.bat = "dev.ps1 run" and it stops on errors, so the window stays open if something fails
    Start-Process -FilePath (Join-Path $root 'run.bat') -WorkingDirectory $root
  }
  'run' {
    $all = [Diagnostics.Stopwatch]::StartNew()
    $built = $false
    if (Test-NeedsBuild) {
      $built = $true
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
    Start-Editor   # the editor runs on its own; this window closes
    if ($built) {
      Write-Host ("合計時間: {0}（この窓は 5 秒で閉じます）" -f (Format-Elapsed $all.Elapsed)) -ForegroundColor Green
      Start-Sleep -Seconds 5
    }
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
    $all = [Diagnostics.Stopwatch]::StartNew()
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
    Start-Editor $argsList
    Write-Host ("合計時間: {0}" -f (Format-Elapsed $all.Elapsed)) -ForegroundColor Green
    if (-not $failed) { Start-Sleep -Seconds 5 }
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
