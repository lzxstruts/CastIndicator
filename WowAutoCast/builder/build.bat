@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title WoW AutoCast - Native x64 Build

echo ============================================
echo   WoW AutoCast - Native C++ x64 Build
echo ============================================
echo.

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo [ERROR] Cannot find Visual Studio Installer vswhere.exe.
  goto fail
)
set "VSINSTALL="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
if not defined VSINSTALL (
  echo [ERROR] Visual Studio C++ x64 Build Tools not found.
  goto fail
)
if not exist "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" (
  echo [ERROR] VsDevCmd.bat not found.
  goto fail
)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 goto fail
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  echo [ERROR] Target architecture is not x64: %VSCMD_ARG_TGT_ARCH%
  goto fail
)
where cl >nul 2>nul
if errorlevel 1 goto fail

if not exist "..\release" mkdir "..\release"
if exist "loader.dll" del /q "loader.dll"
echo Compiling native C++ DLL...
cl /nologo /utf-8 /O2 /EHsc /std:c++17 /LD loader.cpp /link /MACHINE:X64 user32.lib gdi32.lib /OUT:loader.dll
if errorlevel 1 goto fail
copy /y "loader.dll" "..\release\loader.dll" >nul
if errorlevel 1 goto fail

echo.
echo [SUCCESS] Native x64 loader.dll built.
echo No Python, AES key, encrypted .dat, or OpenCV runtime is required.
echo Output: ..\release\loader.dll
echo.
pause
exit /b 0

:fail
echo.
echo [BUILD FAILED]
pause
exit /b 1
