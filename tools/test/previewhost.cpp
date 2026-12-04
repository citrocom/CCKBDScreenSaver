// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Test harness: emulates the Windows screen saver settings page.
// Creates a 304x228 host window, starts "CCKBD.exe /p <hwnd>", waits, destroys the
// host window and checks that the preview process ends by itself.
#include <windows.h>
#include <cstdio>

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

static void Pump(DWORD ms) {
    DWORD end = GetTickCount() + ms;
    while (GetTickCount() < end) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        Sleep(10);
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = inst; wc.lpszClassName = L"PreviewHost";
    wc.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH);
    RegisterClassW(&wc);
    HWND host = CreateWindowExW(0, L"PreviewHost", L"Host", WS_POPUP | WS_VISIBLE, 40, 40, 304, 228, nullptr, nullptr, inst, nullptr);
    wchar_t cmd[256];
    swprintf(cmd, 256, L"CCKBD.exe /p %llu", (unsigned long long)(UINT_PTR)host);
    STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
    FILE* f = _wfopen(L"C:\\preview_result.txt", L"w");
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        fprintf(f, "CreateProcess failed %lu\n", GetLastError()); fclose(f); return 1;
    }
    Pump(9000);                      // screenshot is taken by the test script meanwhile
    DestroyWindow(host);             // settings page closed
    DWORD wr = WAIT_TIMEOUT;
    for (int i = 0; i < 50 && wr == WAIT_TIMEOUT; ++i) { Pump(100); wr = WaitForSingleObject(pi.hProcess, 0); }
    fprintf(f, "preview process %s after host window was destroyed\n", wr == WAIT_OBJECT_0 ? "ENDED" : "STILL RUNNING");
    fclose(f);
    if (wr != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    return 0;
}
