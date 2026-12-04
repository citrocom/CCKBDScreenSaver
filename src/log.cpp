// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "log.h"
#include <shlobj.h>
#include <cstdarg>
#include <cwchar>

namespace applog {
namespace {

constexpr LONGLONG kMaxSize = 5ll * 1024 * 1024;

CRITICAL_SECTION g_cs;
bool             g_csInit = false;
HANDLE           g_file = INVALID_HANDLE_VALUE;
volatile LONG    g_enabled = 0;

}  // namespace

std::wstring Folder() {
    wchar_t buf[MAX_PATH] = L"";
    const DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\CCKBDScreenSaver", buf, MAX_PATH);
    if (n == 0 || n > MAX_PATH) return L".";
    return buf;
}

std::wstring FilePath() { return Folder() + L"\\CCKBDScreenSaver.log"; }

bool Enabled() { return g_enabled != 0; }

void Init(bool enabled, const wchar_t* mode) {
    if (!enabled || g_enabled) return;
    if (!g_csInit) {
        InitializeCriticalSection(&g_cs);
        g_csInit = true;
    }
    SHCreateDirectoryExW(nullptr, Folder().c_str(), nullptr);
    const std::wstring path = FilePath();

    // Rotate a large file (only one old generation is kept).
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) {
        const LONGLONG size = (static_cast<LONGLONG>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
        if (size > kMaxSize) MoveFileExW(path.c_str(), (path + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);
    }

    // FILE_APPEND_DATA: every WriteFile is appended atomically, so several
    // processes (screen saver, preview, settings) can write to the same file.
    g_file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(g_file, &size) && size.QuadPart == 0) {
        static const BYTE bom[3] = {0xEF, 0xBB, 0xBF};
        DWORD written;
        WriteFile(g_file, bom, 3, &written, nullptr);
    }
    InterlockedExchange(&g_enabled, 1);
    Write(L"=================== start (%ls) ===================", mode ? mode : L"");
}

void Shutdown() {
    if (!g_enabled) return;
    EnterCriticalSection(&g_cs);
    InterlockedExchange(&g_enabled, 0);
    if (g_file != INVALID_HANDLE_VALUE) {
        CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }
    LeaveCriticalSection(&g_cs);
}

void Write(const wchar_t* fmt, ...) {
    if (!g_enabled) return;

    wchar_t msg[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(msg, 2047, fmt, ap);
    va_end(ap);
    msg[2047] = L'\0';

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[2300];
    const int n = _snwprintf(line, 2299, L"%04u-%02u-%02u %02u:%02u:%02u.%03u [%5lu:%5lu] %ls\r\n", st.wYear, st.wMonth,
                             st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentProcessId(),
                             GetCurrentThreadId(), msg);
    line[2299] = L'\0';
    if (n <= 0) return;

    char utf8[7000];
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (bytes <= 1) return;

    EnterCriticalSection(&g_cs);
    if (g_file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(g_file, utf8, static_cast<DWORD>(bytes - 1), &written, nullptr);   // no flush: the OS cache
    }                                                                                // keeps it even if we crash
    LeaveCriticalSection(&g_cs);
}

}  // namespace applog
