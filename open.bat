@echo off
rem Open the Devibe Engine editor right away (no build). Use run.bat after the code changed.
set EXE=%~dp0build\default\bin\Release\DevibeSandbox.exe
if not exist "%EXE%" (
  echo Not built yet. Building once with run.bat ...
  call "%~dp0run.bat"
  exit /b
)
start "" "%EXE%"
