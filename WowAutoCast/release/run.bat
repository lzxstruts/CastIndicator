@echo off
setlocal EnableExtensions
cd /d "%~dp0"


if not exist "%~dp0loader.dll" (
  echo [ERROR] loader.dll not found.
  echo Please run builder\build.bat first.
  pause
  exit /b 1
)

rundll32.exe "%~dp0loader.dll",RunAutoCast
if errorlevel 1 echo [ERROR] AutoCast exited with an error.
pause
