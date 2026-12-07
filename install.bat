@echo off
rem ==========================================================================
rem  Copies SampleScribe.vst3 into C:\Program Files\Common Files\VST3\
rem  Right-click this file and choose "Run as administrator".
rem
rem  Works both from the source folder (after build.bat) and from the
rem  downloaded "SampleScribe-Windows-x64" zip (where SampleScribe.vst3
rem  sits right next to this file).
rem ==========================================================================
setlocal
cd /d "%~dp0"

rem --- Need admin rights to write into Program Files ---
net session >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Please right-click install.bat and choose "Run as administrator".
    goto :fail
)

rem --- Find the plugin ---
set "SRC=%~dp0SampleScribe.vst3"
if not exist "%SRC%" set "SRC=%~dp0build\Source\SampleScribe_artefacts\Release\VST3\SampleScribe.vst3"
if not exist "%SRC%" (
    echo [ERROR] Could not find SampleScribe.vst3. Run build.bat first.
    goto :fail
)

set "DEST=%CommonProgramFiles%\VST3\SampleScribe.vst3"

echo Installing:
echo   from %SRC%
echo   to   %DEST%

rem Remove any older copy first so no stale files are left behind.
rem (If this fails, close your DAW - it may have the plugin open.)
if exist "%DEST%" (
    rmdir /s /q "%DEST%"
    if exist "%DEST%" (
        echo [ERROR] Could not remove the old version. Close your DAW and try again.
        goto :fail
    )
)

xcopy "%SRC%" "%DEST%\" /E /I /Y /Q >nul
if errorlevel 1 goto :fail

echo.
echo === Installed. Rescan plugins in your DAW. ===
pause
exit /b 0

:fail
echo.
echo === Install FAILED ===
pause
exit /b 1
