// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "install.h"
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>

namespace install {
namespace {

const wchar_t kFileName[] = L"CCKBDScreenSaver.scr";

std::wstring WindowsDir() {
    wchar_t buf[MAX_PATH] = L"C:\\Windows";
    GetWindowsDirectoryW(buf, MAX_PATH);
    return buf;
}

// True for a 32-bit process on 64-bit Windows (file system redirection active).
bool IsWow64() {
    BOOL wow = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow);
    return wow != FALSE;
}

// Directory used to WRITE into the 64-bit system folder. A 32-bit process
// must use "Sysnative", otherwise Windows redirects to SysWOW64.
std::wstring SystemCopyDir() { return WindowsDir() + (IsWow64() ? L"\\Sysnative" : L"\\System32"); }

std::wstring NormalizePath(const std::wstring& p) {
    wchar_t full[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 2, full, nullptr);
    std::wstring r = (n > 0 && n < MAX_PATH * 2) ? full : p;
    wchar_t longp[MAX_PATH * 2];
    n = GetLongPathNameW(r.c_str(), longp, MAX_PATH * 2);
    if (n > 0 && n < MAX_PATH * 2) r = longp;
    return r;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(NormalizePath(a).c_str(), NormalizePath(b).c_str()) == 0;
}

}  // namespace

std::wstring ModulePath() {
    wchar_t buf[MAX_PATH * 2] = L"";
    GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    return buf;
}

std::wstring SystemInstallPath() { return WindowsDir() + L"\\System32\\" + kFileName; }

std::wstring UserInstallPath() {
    std::wstring base;
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_UserProgramFiles, 0, nullptr, &p)) && p) base = p;
    if (p) CoTaskMemFree(p);
    if (base.empty()) {
        wchar_t buf[MAX_PATH];
        const DWORD n = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs", buf, MAX_PATH);
        if (n > 0 && n <= MAX_PATH) base = buf;
    }
    return base + L"\\CCKBDScreenSaver\\" + kFileName;
}

bool IsInstalledCopy() {
    const std::wstring self = ModulePath();
    const std::wstring win = WindowsDir();
    return SamePath(self, SystemInstallPath()) || SamePath(self, win + L"\\SysWOW64\\" + kFileName) ||
           SamePath(self, win + L"\\Sysnative\\" + kFileName) || SamePath(self, UserInstallPath());
}

DWORD CopySelfTo(const std::wstring& target) {
    const std::wstring source = ModulePath();
    if (SamePath(source, target)) return ERROR_SUCCESS;

    const size_t slash = target.find_last_of(L'\\');
    if (slash != std::wstring::npos) {
        const int r = SHCreateDirectoryExW(nullptr, target.substr(0, slash).c_str(), nullptr);
        if (r != ERROR_SUCCESS && r != ERROR_ALREADY_EXISTS && r != ERROR_FILE_EXISTS) return static_cast<DWORD>(r);
    }

    // An existing copy may be running (e.g. the preview in the Windows settings).
    // A running file cannot be overwritten, but it can be renamed.
    const std::wstring old = target + L".old";
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(old.c_str());
        if (!MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) return GetLastError();
    }
    if (!CopyFileW(source.c_str(), target.c_str(), FALSE)) {
        const DWORD err = GetLastError();
        MoveFileExW(old.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);   // restore the previous copy
        return err;
    }
    if (GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(old.c_str()))
        MoveFileExW(old.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);   // still running: remove at next restart
    return ERROR_SUCCESS;
}

DWORD InstallForAllUsersElevated(HWND owner) {
    const std::wstring self = ModulePath();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    // .scr files have no "runas" verb of their own -> use the verbs of the "exefile" class.
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_CLASSNAME | SEE_MASK_NOASYNC;
    sei.lpClass = L"exefile";
    sei.hwnd = owner;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = L"/installsystem";
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) return GetLastError();   // ERROR_CANCELLED if the UAC prompt was declined
    if (!sei.hProcess) return ERROR_SUCCESS;
    WaitForSingleObject(sei.hProcess, INFINITE);
    DWORD code = ERROR_GEN_FAILURE;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    return code;
}

int RunInstallSystem() {
    return static_cast<int>(CopySelfTo(SystemCopyDir() + L"\\" + kFileName));
}

bool ActivateScreenSaver(const std::wstring& path) {
    // 1. Register it as the active screen saver of the current user ourselves (like
    //    Windows, with the short 8.3 path), so it works even if step 2 is not available.
    std::wstring value = path;
    wchar_t shortPath[MAX_PATH];
    const DWORD n = GetShortPathNameW(path.c_str(), shortPath, MAX_PATH);
    if (n > 0 && n < MAX_PATH) value = shortPath;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegSetValueExW(key, L"SCRNSAVE.EXE", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
    SystemParametersInfoW(SPI_SETSCREENSAVEACTIVE, TRUE, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);

    // 2. rundll32 desk.cpl,InstallScreenSaver <path> - exactly what Explorer runs for "Install".
    //    It opens the Windows screen saver settings with the screen saver selected.
    // The path is passed unquoted, as Explorer does (desk.cpl takes the rest of the line).
    const std::wstring rundll = SystemCopyDir() + L"\\rundll32.exe";
    std::wstring cmd = L"\"" + rundll + L"\" desk.cpl,InstallScreenSaver " + path;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(rundll.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace install
