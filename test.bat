@echo off
rem Run all automated tests, normal and with the memory checker (AddressSanitizer)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\dev.ps1" test
pause
