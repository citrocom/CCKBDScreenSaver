@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem CCKBDScreenSaver - Ken Burns slideshow screen saver
rem Copyright (c) 2026 Markus Debus, CITRO Computer
rem
rem uninstall.cmd - removes CCKBDScreenSaver:
rem   1. deactivates it, if it is the active screen saver of the current user
rem   2. deletes the copy for the current user (%LOCALAPPDATA%\Programs\CCKBDScreenSaver)
rem   3. deletes the copy for all users in %SystemRoot%\System32
rem      (asks for administrator rights if necessary)
rem   4. optionally deletes the settings and the log file of the current user

setlocal EnableExtensions
set "SYSDIR=%SystemRoot%\System32"
if exist "%SystemRoot%\Sysnative\cmd.exe" set "SYSDIR=%SystemRoot%\Sysnative"
set "USERDIR=%LOCALAPPDATA%\Programs\CCKBDScreenSaver"

if /i "%~1"=="/elevated" goto :elevated

echo CCKBDScreenSaver - uninstallation
echo.

rem --- 1. Deactivate, if it is the active screen saver ---
rem Windows stores the path of the active screen saver as a short 8.3 path
rem (e.g. C:\Users\...\CCKBDS~1.SCR), which does not contain the name.
rem "dir /b" returns the long file name of such a path.
set "CUR="
for /f "tokens=2,*" %%A in ('reg query "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE 2^>nul ^| find /i "SCRNSAVE.EXE"') do set "CUR=%%B"
set "ISOURS="
if defined CUR (
    echo "%CUR%" | find /i "CCKBDScreenSaver" >nul && set "ISOURS=1"
    for /f "delims=" %%N in ('dir /b "%CUR%" 2^>nul') do if /i "%%N"=="CCKBDScreenSaver.scr" set "ISOURS=1"
)
if defined ISOURS (
    reg delete "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE /f >nul 2>&1
    echo Screen saver deactivated.
)

rem --- 2. Copy for the current user ---
if exist "%USERDIR%" (
    rd /s /q "%USERDIR%" >nul 2>&1
    if exist "%USERDIR%" (echo WARNING: %USERDIR% could not be deleted completely.) else (echo Deleted %USERDIR%)
)

rem --- 3. Copy for all users ---
if not exist "%SYSDIR%\CCKBDScreenSaver.scr" goto :settings
fltmc >nul 2>&1
if not errorlevel 1 (
    call :deletefile
    goto :settings
)
echo Requesting administrator rights to delete the file from %SystemRoot%\System32 ...
set "SCRIPT=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ^
  "try { $p = Start-Process -FilePath $env:SCRIPT -ArgumentList '/elevated' -Verb RunAs -Wait -PassThru; exit $p.ExitCode } catch { exit 1223 }"
if errorlevel 1223 if not errorlevel 1224 echo Cancelled - administrator rights were not granted.
if exist "%SYSDIR%\CCKBDScreenSaver.scr" echo WARNING: %SystemRoot%\System32\CCKBDScreenSaver.scr was not deleted.

:settings
rem --- 4. Settings (optional) ---
reg query "HKCU\Software\CITRO Computer\CCKBDScreenSaver" >nul 2>&1
if errorlevel 1 goto :done
echo.
choice /c YN /m "Also delete your CCKBDScreenSaver settings and log file"
if errorlevel 2 goto :done
reg delete "HKCU\Software\CITRO Computer\CCKBDScreenSaver" /f >nul 2>&1
echo Settings deleted.
if exist "%LOCALAPPDATA%\CCKBDScreenSaver" (
    rd /s /q "%LOCALAPPDATA%\CCKBDScreenSaver" >nul 2>&1
    echo Log folder deleted.
)

:done
echo.
echo Done.
echo.
pause
exit /b 0

rem ---------------------------------------------------------------------------
rem Elevated part (started with administrator rights)
rem ---------------------------------------------------------------------------
:elevated
call :deletefile
exit /b %errorlevel%

:deletefile
del /f /q "%SYSDIR%\CCKBDScreenSaver.scr" >nul 2>&1
del /f /q "%SYSDIR%\CCKBDScreenSaver.scr.old" >nul 2>&1
if exist "%SYSDIR%\CCKBDScreenSaver.scr" (
    echo ERROR: %SystemRoot%\System32\CCKBDScreenSaver.scr could not be deleted.
    echo Close the Windows screen saver settings and try again.
    exit /b 1
)
echo Deleted %SystemRoot%\System32\CCKBDScreenSaver.scr
exit /b 0
