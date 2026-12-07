@echo off
rem ==========================================================================
rem  Builds SampleScribe (VST3 + Standalone) in Release mode.
rem  Run this from "x64 Native Tools Command Prompt for VS 2022", or just
rem  double-click it if CMake and Git are on your PATH.
rem  The first build downloads JUCE and takes several minutes.
rem ==========================================================================
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] CMake was not found.
    echo Open "x64 Native Tools Command Prompt for VS 2022" from the Start menu,
    echo then run this script from there. See README.md, section "Building".
    goto :fail
)

where git >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Git was not found. Install "Git for Windows" - see README.md.
    goto :fail
)

echo.
echo === Configuring (first time: downloads JUCE) ===
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto :fail

echo.
echo === Building Release ===
cmake --build build --config Release --parallel
if errorlevel 1 goto :fail

echo.
echo === Build succeeded ===
echo VST3 plugin : %CD%\build\Source\SampleScribe_artefacts\Release\VST3\SampleScribe.vst3
echo Standalone  : %CD%\build\Source\SampleScribe_artefacts\Release\Standalone\SampleScribe.exe
echo.
echo To install the VST3, right-click install.bat and choose "Run as administrator".
pause
exit /b 0

:fail
echo.
echo === Build FAILED - scroll up to see the first error ===
pause
exit /b 1
