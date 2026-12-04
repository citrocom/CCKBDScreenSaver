@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem CCKBDScreenSaver - Ken Burns slideshow screen saver
rem Copyright (c) 2026 Markus Debus, CITRO Computer
rem
rem install.cmd - installs CCKBDScreenSaver for all users:
rem   1. copies CCKBDScreenSaver.scr from this folder to %SystemRoot%\System32
rem      (asks for administrator rights if necessary)
rem   2. sets it as the active screen saver of the current user and opens
rem      the Windows screen saver settings
rem
rem Note: the "Install" command in the context menu of a .scr file does NOT
rem copy the file. Windows then uses it from its current location.

setlocal EnableExtensions
set "SRC=%~dp0CCKBDScreenSaver.scr"
set "TARGET=%SystemRoot%\System32\CCKBDScreenSaver.scr"
rem A 32-bit command prompt must use "Sysnative" to reach the real System32 folder.
set "SYSDIR=%SystemRoot%\System32"
if exist "%SystemRoot%\Sysnative\cmd.exe" set "SYSDIR=%SystemRoot%\Sysnative"

if /i "%~1"=="/elevated" goto :elevated

echo CCKBDScreenSaver - installation
echo.
if not exist "%SRC%" (
    echo ERROR: CCKBDScreenSaver.scr was not found next to this script:
    echo   %~dp0
    goto :failed
)

rem --- Administrator rights available? ---
fltmc >nul 2>&1
if not errorlevel 1 (
    call :copyfile
    if errorlevel 1 goto :failed
    goto :activate
)

echo Requesting administrator rights to copy the file to %SystemRoot%\System32 ...
set "SCRIPT=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ^
  "try { $p = Start-Process -FilePath $env:SCRIPT -ArgumentList '/elevated' -Verb RunAs -Wait -PassThru; exit $p.ExitCode } catch { exit 1223 }"
if errorlevel 1223 if not errorlevel 1224 (
    echo Cancelled - administrator rights were not granted.
    goto :failed
)
if errorlevel 1 goto :failed

:activate
rem Verify the result instead of relying on exit codes only:
rem the installed file must exist and have the size and time stamp of the source.
set "SRCINFO=" & set "DSTINFO="
for %%A in ("%SRC%") do set "SRCINFO=%%~zA %%~tA"
if exist "%SYSDIR%\CCKBDScreenSaver.scr" for %%A in ("%SYSDIR%\CCKBDScreenSaver.scr") do set "DSTINFO=%%~zA %%~tA"
if not "%SRCINFO%"=="%DSTINFO%" (
    echo ERROR: %TARGET% is missing or differs from the file in this folder.
    goto :failed
)
echo Setting CCKBDScreenSaver as the active screen saver ...
rem Same call Windows uses for "Install" (path without quotes, as Windows does).
"%SYSDIR%\rundll32.exe" desk.cpl,InstallScreenSaver %TARGET%
echo.
echo Done. CCKBDScreenSaver is installed in:
echo   %TARGET%
echo Choose your picture folder under "Settings..." in the screen saver settings.
echo.
pause
exit /b 0

:failed
echo.
echo Installation failed.
echo.
pause
exit /b 1

rem ---------------------------------------------------------------------------
rem Elevated part (started with administrator rights)
rem ---------------------------------------------------------------------------
:elevated
call :copyfile
if errorlevel 1 (
    echo.
    pause
    exit /b 1
)
exit /b 0

:copyfile
rem A running copy (e.g. the preview in the settings) cannot be overwritten,
rem but it can be renamed - so an existing file is renamed first.
if exist "%SYSDIR%\CCKBDScreenSaver.scr" (
    del /f /q "%SYSDIR%\CCKBDScreenSaver.scr.old" >nul 2>&1
    ren "%SYSDIR%\CCKBDScreenSaver.scr" CCKBDScreenSaver.scr.old >nul 2>&1
)
copy /y "%SRC%" "%SYSDIR%\CCKBDScreenSaver.scr" >nul
if errorlevel 1 (
    echo ERROR: the file could not be copied to %SystemRoot%\System32.
    echo Close the Windows screen saver settings and try again.
    if exist "%SYSDIR%\CCKBDScreenSaver.scr.old" ren "%SYSDIR%\CCKBDScreenSaver.scr.old" CCKBDScreenSaver.scr >nul 2>&1
    exit /b 1
)
del /f /q "%SYSDIR%\CCKBDScreenSaver.scr.old" >nul 2>&1
echo Copied to %TARGET%
exit /b 0
