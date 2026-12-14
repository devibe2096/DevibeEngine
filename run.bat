@echo off
rem Devibe Engine: opens the editor. Builds first only when the code changed.
rem After the first run you can also use "Devibe Engine" (the shortcut with the icon) in this folder.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\dev.ps1" run
if errorlevel 1 pause
