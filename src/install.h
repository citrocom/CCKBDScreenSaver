// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Self-installation.
//
// Windows' own "Install" command in the context menu of a .scr file does NOT
// copy the file - it only registers the file at its current location as the
// active screen saver. These functions copy the screen saver to a permanent
// location and activate it from there:
//   - for all users: %SystemRoot%\System32 (requires administrator rights)
//   - for the current user: %LOCALAPPDATA%\Programs\CCKBDScreenSaver

#pragma once

#include <windows.h>
#include <string>

namespace install {

// Full path of the running .scr file.
std::wstring ModulePath();

// Target path for all users as Windows sees it (C:\Windows\System32\CCKBDScreenSaver.scr).
std::wstring SystemInstallPath();

// Target path for the current user (%LOCALAPPDATA%\Programs\CCKBDScreenSaver\CCKBDScreenSaver.scr).
std::wstring UserInstallPath();

// True if the running file is an installed copy (system or user location).
bool IsInstalledCopy();

// Copies the running file to 'target' (replacing an existing copy, even if it is
// currently running). Returns ERROR_SUCCESS or a Win32 error code.
DWORD CopySelfTo(const std::wstring& target);

// Starts this program elevated with /installsystem and waits for it.
// Returns ERROR_SUCCESS, ERROR_CANCELLED (UAC prompt declined) or an error code.
DWORD InstallForAllUsersElevated(HWND owner);

// Entry point of the elevated helper process (/installsystem). Returns the exit code.
int RunInstallSystem();

// Sets 'path' as the active screen saver of the current user and opens the
// Windows screen saver settings (same function Windows uses for "Install").
bool ActivateScreenSaver(const std::wstring& path);

}  // namespace install
