@echo off
rem Build and start Devibe Engine (double-click this file)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\dev.ps1" run
if errorlevel 1 pause
