// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Optional log file for troubleshooting.
//
// File: %LOCALAPPDATA%\CCKBDScreenSaver\CCKBDScreenSaver.log (UTF-8)
// Each line: local time, process id, thread id, message. All processes
// (screen saver, preview, settings) append to the same file. When the file
// is larger than 5 MB at start, it is renamed to CCKBDScreenSaver.log.old.
// Logging is thread safe and does nothing while it is disabled.

#pragma once

#include <windows.h>
#include <string>

namespace applog {

// Enables logging (opens the file). 'mode' is written to the start line.
void Init(bool enabled, const wchar_t* mode);
void Shutdown();
bool Enabled();

// printf-style formatting (wide strings, %ls for wide string arguments).
void Write(const wchar_t* fmt, ...);

std::wstring Folder();     // %LOCALAPPDATA%\CCKBDScreenSaver
std::wstring FilePath();   // ...\CCKBDScreenSaver.log

}  // namespace applog

// Cheap when logging is disabled: arguments are not evaluated.
#define LOG(...)                                  \
    do {                                          \
        if (applog::Enabled()) applog::Write(__VA_ARGS__); \
    } while (0)
