@echo off
rem ================================================================================================
rem  SoundCompas - Windows 10/11 build (VST3 plug-in + standalone .exe)
rem
rem  Requirements: Visual Studio 2022 (workload "Desktop development with C++"), CMake 3.22+, Git
rem
rem    build-windows.bat            x64 release   -> dist\Windows-x64\
rem    build-windows.bat arm64      ARM64 release -> dist\Windows-ARM64\
rem    build-windows.bat all        both
rem
rem  The binaries use the static C++ runtime: they run on any Windows 10 / 11 PC without installing
rem  the Visual C++ redistributable. Copy SoundCompas.vst3 to C:\Program Files\Common Files\VST3\
rem  (or run the installer built by Installer\Windows\SoundCompas.iss with Inno Setup 6).
rem ================================================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"

set ARCHES=x64
if /i "%1"=="arm64" set ARCHES=ARM64
if /i "%1"=="all" set ARCHES=x64 ARM64

where cmake >nul 2>nul || (echo CMake not found. Install it from https://cmake.org or with: winget install Kitware.CMake & exit /b 1)

if not exist ThirdParty\JUCE\CMakeLists.txt (
  where git >nul 2>nul || (echo Git not found. Install it with: winget install Git.Git & exit /b 1)
  git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git ThirdParty\JUCE || exit /b 1
)

for %%A in (%ARCHES%) do (
  echo ==^> Configuring %%A
  cmake -S . -B build-win-%%A -G "Visual Studio 17 2022" -A %%A %2 %3 %4 || exit /b 1
  echo ==^> Building %%A
  cmake --build build-win-%%A --config Release --parallel || exit /b 1

  set OUT=dist\Windows-%%A
  if exist !OUT! rmdir /s /q !OUT!
  mkdir !OUT!
  xcopy /e /i /q /y "build-win-%%A\SoundCompas_artefacts\Release\VST3\SoundCompas.vst3" "!OUT!\SoundCompas.vst3" >nul
  copy /y "build-win-%%A\SoundCompas_artefacts\Release\Standalone\SoundCompas.exe" "!OUT!\" >nul
  xcopy /e /i /q /y "Resources\SoundFonts" "!OUT!\SoundFonts" >nul
  copy /y LICENSE "!OUT!\" >nul
  copy /y THIRD_PARTY_NOTICES.md "!OUT!\" >nul
  copy /y README.md "!OUT!\" >nul
  echo ==^> %%A results in !OUT!
  dir /b "!OUT!"
)
endlocal
