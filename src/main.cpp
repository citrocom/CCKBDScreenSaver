// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Entry point. Windows starts a screen saver with these arguments:
//   /s            run the screen saver (full screen)
//   /c[:hwnd]     show the settings dialog (also: no arguments)
//   /p <hwnd>     preview inside the small monitor picture of the settings page
//   /a <hwnd>     change password (Windows 9x only - ignored)
//   /installsystem  copy this file to %SystemRoot%\System32 (needs administrator rights;
//                   used by the "Install..." button of the settings dialog)

#include <windows.h>
#include <dwrite.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <cstdlib>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>
#include "../res/resource.h"
#include "common.h"
#include "configdlg.h"
#include "install.h"
#include "log.h"
#include "monitors.h"
#include "playlist.h"
#include "renderer.h"
#include "settings.h"
#include "version.h"

namespace {

const wchar_t kWindowClass[] = L"CCKBDScreenSaverWindow";

enum class RunMode { Config, Preview, Saver, InstallSystem, None };

struct CommandLine {
    RunMode mode = RunMode::Config;
    HWND    hwnd = nullptr;
};

bool  g_preview = false;
bool  g_exiting = false;
POINT g_startCursor{};

// GUID_CONSOLE_DISPLAY_STATE {6FE69556-704A-47A0-8F24-C28D936FDA47}: display off / on / dimmed.
const GUID kGuidConsoleDisplayState = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};

// Watchdog (log file only): detects render/loader threads that make no progress.
constexpr UINT_PTR      kWatchdogTimer = 1;
std::vector<Renderer*>  g_watch;
std::vector<bool>       g_stallReported;
std::vector<bool>       g_loaderReported;

CommandLine ParseCommandLine() {
    CommandLine cl;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return cl;
    if (argc >= 2) {
        std::wstring a = argv[1];
        if (_wcsicmp(a.c_str(), L"/installsystem") == 0 || _wcsicmp(a.c_str(), L"-installsystem") == 0) {
            cl.mode = RunMode::InstallSystem;
        } else if (!a.empty() && (a[0] == L'/' || a[0] == L'-')) {
            const wchar_t c = static_cast<wchar_t>(towlower(a.size() > 1 ? a[1] : L' '));
            std::wstring num;
            const size_t colon = a.find(L':');
            if (colon != std::wstring::npos) num = a.substr(colon + 1);
            else if (argc >= 3) num = argv[2];
            const HWND h = num.empty() ? nullptr : reinterpret_cast<HWND>(static_cast<INT_PTR>(_wcstoui64(num.c_str(), nullptr, 10)));
            switch (c) {
                case L's': cl.mode = RunMode::Saver; break;
                case L'p': cl.mode = h ? RunMode::Preview : RunMode::None; cl.hwnd = h; break;
                case L'c': cl.mode = RunMode::Config; cl.hwnd = h; break;
                case L'a': cl.mode = RunMode::None; break;
                default:   cl.mode = RunMode::Config; break;
            }
        }
    }
    LocalFree(argv);
    return cl;
}

void RequestExit(const wchar_t* reason) {
    if (!g_exiting) {
        g_exiting = true;
        LOG(L"exit requested: %ls", reason);
        PostQuitMessage(0);
    }
}

void CheckRenderers() {
    const ULONGLONG now = GetTickCount64();
    for (size_t i = 0; i < g_watch.size(); ++i) {
        Renderer* r = g_watch[i];
        const ULONGLONG age = now - r->LastBeat();
        if (age > 5000 && !g_stallReported[i]) {
            g_stallReported[i] = true;
            LOG(L"WATCHDOG: M%d render thread without progress for %.1f s, phase '%ls'", r->Id(), age / 1000.0,
                r->Phase());
        } else if (age <= 5000 && g_stallReported[i]) {
            g_stallReported[i] = false;
            LOG(L"WATCHDOG: M%d render thread running again", r->Id());
        }
        std::wstring file;
        ULONGLONG since = 0;
        const bool busy = r->LoaderBusy(file, since);
        if (busy && now - since > 20000 && !g_loaderReported[i]) {
            g_loaderReported[i] = true;
            LOG(L"WATCHDOG: M%d loader busy with '%ls' for %.1f s", r->Id(), file.c_str(), (now - since) / 1000.0);
        } else if (!busy) {
            g_loaderReported[i] = false;
        }
    }
}

// Waits until the given threads have ended, while still processing window
// messages: Direct2D/DXGI may send messages to the windows (which belong to this
// thread) while a render target is released - not pumping would block both sides.
// Returns false if threads are still running after 'timeoutMs'.
bool WaitForThreads(std::vector<HANDLE> handles, DWORD timeoutMs) {
    handles.erase(std::remove(handles.begin(), handles.end(), static_cast<HANDLE>(nullptr)), handles.end());
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (!handles.empty()) {
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline) return false;
        const DWORD r = MsgWaitForMultipleObjects(static_cast<DWORD>(std::min<size_t>(handles.size(), 63)),
                                                  handles.data(), FALSE, static_cast<DWORD>(deadline - now),
                                                  QS_ALLINPUT);
        if (r >= WAIT_OBJECT_0 && r < WAIT_OBJECT_0 + handles.size()) {
            handles.erase(handles.begin() + (r - WAIT_OBJECT_0));
        } else if (r == WAIT_OBJECT_0 + std::min<size_t>(handles.size(), 63)) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        } else if (r == WAIT_TIMEOUT) {
            return false;
        } else {
            Sleep(10);
        }
    }
    return true;
}

// Stops all renderers quickly:
//  1. render threads (they own the GPU resources) are awaited, max. 3 s
//  2. loader threads get a short moment only - a loader that is just decoding a
//     file cannot be interrupted and owns nothing that needs cleaning up.
// Returns false if the process should be ended right away (threads still busy).
bool StopRenderers(const std::vector<Renderer*>& renderers) {
    std::vector<HANDLE> renderThreads, loaderThreads;
    for (Renderer* r : renderers) {
        r->SignalStop();
        renderThreads.push_back(r->RenderThread());
        loaderThreads.push_back(r->LoaderThread());
    }
    const ULONGLONG start = GetTickCount64();
    const bool rendersDone = WaitForThreads(renderThreads, 3000);
    const bool loadersDone = WaitForThreads(loaderThreads, 250);
    LOG(L"render threads %ls, loader threads %ls (%llu ms)", rendersDone ? L"stopped" : L"did NOT stop (timeout)",
        loadersDone ? L"stopped" : L"still busy", GetTickCount64() - start);
    if (!loadersDone && applog::Enabled()) {
        for (Renderer* r : renderers) {
            std::wstring file;
            ULONGLONG since = 0;
            if (r->LoaderBusy(file, since))
                LOG(L"M%d: loader still busy with '%ls' for %.1f s", r->Id(), file.c_str(), (GetTickCount64() - since) / 1000.0);
        }
    }
    return rendersDone && loadersDone;
}

void LogSystemInfo() {
    if (!applog::Enabled()) return;
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW*);
    OSVERSIONINFOW ov{};
    ov.dwOSVersionInfoSize = sizeof(ov);
    if (auto fn = reinterpret_cast<RtlGetVersionFn>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))))
        fn(&ov);
    BOOL wow = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow);
    LOG(L"%ls %ls (%ls%ls), Windows %lu.%lu build %lu", L"" APP_NAME, L"" APP_VERSION_STR,
        sizeof(void*) == 8 ? L"x64" : L"x86", wow ? L" on 64-bit Windows" : L"", ov.dwMajorVersion, ov.dwMinorVersion,
        ov.dwBuildNumber);
    LOG(L"file: %ls", install::ModulePath().c_str());
}

void LogSettings(const Settings& s) {
    if (!applog::Enabled()) return;
    LOG(L"settings: folder '%ls'%ls, order %d, %d s/picture, display %d, zoom %d/%d, pan %d, quality %d, "
        L"transitions 0x%02X (%.1f s), monitor mode %d, disabled '%ls', software %d",
        s.pictureFolder.c_str(), s.includeSubfolders ? L" + subfolders" : L"", static_cast<int>(s.order),
        s.secondsPerImage, static_cast<int>(s.fitMode), s.zoomSpeed, s.zoomDistance, s.panSpeed, s.quality,
        s.transitions, s.TransitionSeconds(), static_cast<int>(s.monitorMode), s.disabledMonitors.c_str(),
        s.forceSoftware ? 1 : 0);
}

LRESULT CALLBACK SaverWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SETCURSOR:
            if (!g_preview) { SetCursor(nullptr); return TRUE; }
            break;

        case WM_MOUSEMOVE:
            if (!g_preview) {
                POINT pt;
                GetCursorPos(&pt);
                if (std::abs(pt.x - g_startCursor.x) > 10 || std::abs(pt.y - g_startCursor.y) > 10)
                    RequestExit(L"mouse moved");
            }
            return 0;

        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            if (!g_preview) RequestExit(msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN ? L"key pressed" : L"mouse button/wheel");
            return 0;

        case WM_ACTIVATEAPP:
            if (!wp && !g_preview) RequestExit(L"another application was activated");
            break;

        case WM_TIMER:
            if (wp == kWatchdogTimer) CheckRenderers();
            return 0;

        case WM_POWERBROADCAST:
            if (wp == PBT_APMSUSPEND) LOG(L"system goes to sleep");
            else if (wp == PBT_APMRESUMEAUTOMATIC) LOG(L"system resumed from sleep");
            else if (wp == PBT_POWERSETTINGCHANGE && lp) {
                const auto* ps = reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
                if (IsEqualGUID(ps->PowerSetting, kGuidConsoleDisplayState) && ps->DataLength >= sizeof(DWORD)) {
                    const DWORD state = *reinterpret_cast<const DWORD*>(ps->Data);
                    LOG(L"display %ls", state == 0 ? L"switched off" : state == 1 ? L"switched on" : L"dimmed");
                }
            }
            return TRUE;

        case WM_WTSSESSION_CHANGE: {
            const wchar_t* what = nullptr;
            switch (wp) {
                case WTS_SESSION_LOCK:          what = L"session locked"; break;
                case WTS_SESSION_UNLOCK:        what = L"session unlocked"; break;
                case WTS_CONSOLE_CONNECT:       what = L"console connected"; break;
                case WTS_CONSOLE_DISCONNECT:    what = L"console disconnected"; break;
                case WTS_REMOTE_CONNECT:        what = L"remote session connected"; break;
                case WTS_REMOTE_DISCONNECT:     what = L"remote session disconnected"; break;
            }
            if (what) LOG(L"%ls", what);
            break;
        }

        case WM_QUERYENDSESSION:
            LOG(L"Windows is logging off or shutting down");
            return TRUE;

        case WM_DISPLAYCHANGE:
            LOG(L"display settings changed: %ux%u, %u bpp", LOWORD(lp), HIWORD(lp), static_cast<unsigned>(wp));
            break;

        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_SCREENSAVE) return 0;   // already running
            break;

        case WM_ERASEBKGND: {
            // Direct2D paints the window; only erase while no renderer is attached or it failed.
            auto* r = reinterpret_cast<Renderer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (r && !r->Failed()) return 1;
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            auto* r = reinterpret_cast<Renderer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (r && r->Failed()) {
                // Fallback text with GDI if Direct2D is not available at all.
                RECT rc;
                GetClientRect(hwnd, &rc);
                FillRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(200, 200, 200));
                SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
                DrawTextW(dc, r->FailText().c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CLOSE:
            if (!g_preview) { RequestExit(L"WM_CLOSE"); return 0; }
            break;

        case WM_DESTROY:
            if (g_preview) PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void RegisterWindowClass(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = SaverWndProc;
    wc.hInstance     = inst;
    wc.hIcon         = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hCursor       = nullptr;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kWindowClass;
    RegisterClassExW(&wc);
}

Com<IDWriteFactory> CreateDWrite() {
    Com<IDWriteFactory> f;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(f.Put()));
    return f;
}

uint64_t MakeSeed() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return Mix64(static_cast<uint64_t>(c.QuadPart) ^ (GetTickCount64() << 20) ^ GetCurrentProcessId());
}

void MessageLoop() {
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

// ---------------------------------------------------------------------------
// Full screen mode (/s)
// ---------------------------------------------------------------------------
struct SaverWindow {
    RECT rect{};               // screen coordinates
    bool render = false;       // false = disabled monitor (black)
    bool hasPrimary = false;
    RECT primaryRect{};        // screen coordinates of the primary monitor
    HWND hwnd = nullptr;
};

int RunSaver(HINSTANCE inst) {
    // Only one instance (Windows may start the screen saver again while it is running).
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\CCKBDScreenSaver.Running");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    timeBeginPeriod(1);
    Settings s;
    s.Load();
    applog::Init(s.logFile, L"screen saver /s");
    LogSystemInfo();
    LogSettings(s);
    GetCursorPos(&g_startCursor);
    RegisterWindowClass(inst);

    // ---- Decide which windows are needed
    std::vector<MonitorDesc> mons = EnumerateMonitors();
    std::vector<MonitorDesc> enabled, disabled;
    for (const auto& m : mons) {
        (s.IsMonitorDisabled(m.device) ? disabled : enabled).push_back(m);
        LOG(L"monitor %ls %ldx%ld at %ld,%ld%ls%ls", m.device.c_str(), m.rect.right - m.rect.left,
            m.rect.bottom - m.rect.top, m.rect.left, m.rect.top, m.primary ? L" (primary)" : L"",
            s.IsMonitorDisabled(m.device) ? L" - disabled" : L"");
    }
    if (enabled.empty() && !mons.empty()) {   // never switch everything off
        enabled.push_back(mons.front());
        disabled.erase(disabled.begin());
    }
    if (mons.empty()) {
        MonitorDesc v;
        v.rect = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                  GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                  GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
        v.primary = true;
        enabled.push_back(v);
    }
    RECT primaryRect = enabled.front().rect;
    for (const auto& m : mons)
        if (m.primary) primaryRect = m.rect;

    std::vector<SaverWindow> wins;
    if (s.monitorMode == MonitorMode::Span) {
        SaverWindow w;
        w.render = true;
        w.rect = enabled.front().rect;
        for (const auto& m : enabled) {
            UnionRect(&w.rect, &w.rect, &m.rect);
            if (m.primary) w.hasPrimary = true;
        }
        w.primaryRect = primaryRect;
        wins.push_back(w);
    } else {
        for (const auto& m : enabled) {
            SaverWindow w;
            w.render = true;
            w.rect = m.rect;
            w.hasPrimary = m.primary;
            w.primaryRect = m.rect;
            wins.push_back(w);
        }
    }
    for (const auto& m : disabled) {   // created last -> on top of a spanning window
        SaverWindow w;
        w.rect = m.rect;
        wins.push_back(w);
    }

    for (auto& w : wins) {
        w.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kWindowClass, L"CCKBDScreenSaver",
                                 WS_POPUP | WS_VISIBLE, w.rect.left, w.rect.top, w.rect.right - w.rect.left,
                                 w.rect.bottom - w.rect.top, nullptr, nullptr, inst, nullptr);
    }
    if (!wins.empty() && wins.front().hwnd) SetForegroundWindow(wins.front().hwnd);

    // ---- Picture list and renderers
    Playlist playlist;
    std::wstring playlistError;
    const ULONGLONG scanStart = GetTickCount64();
    playlist.Scan(s.pictureFolder, s.includeSubfolders, playlistError);
    LOG(L"picture list: %u pictures, scanned in %llu ms%ls%ls", static_cast<unsigned>(playlist.Count()),
        GetTickCount64() - scanStart, playlistError.empty() ? L"" : L" - ", playlistError.c_str());
    Com<IDWriteFactory> dwrite = CreateDWrite();
    const uint64_t seed = MakeSeed();
    const size_t startIndex =
        (s.order == PictureOrder::Sequential && s.resumeSequence && playlist.Count()) ? s.lastIndex % playlist.Count() : 0;

    int renderCount = 0;
    bool anyPrimary = false;
    for (const auto& w : wins) {
        if (w.render) ++renderCount;
        if (w.render && w.hasPrimary) anyPrimary = true;
    }
    const int streamCount = s.monitorMode == MonitorMode::Different ? renderCount : 1;

    std::vector<std::unique_ptr<Renderer>> renderers;
    int streamIndex = 0;
    bool firstRender = true;
    for (auto& w : wins) {
        if (!w.render || !w.hwnd) continue;
        RendererConfig rc;
        rc.id          = streamIndex + 1;
        rc.hwnd        = w.hwnd;
        rc.streamIndex = s.monitorMode == MonitorMode::Different ? streamIndex : 0;
        rc.streamCount = streamCount;
        rc.seed        = seed;
        rc.startIndex  = startIndex;
        rc.overlays    = !s.overlayPrimaryOnly || w.hasPrimary || (!anyPrimary && firstRender);
        GetClientRect(w.hwnd, &rc.overlayRect);
        if (s.overlayPrimaryOnly && w.hasPrimary) {
            // Overlay only in the part of the window that is the primary monitor.
            rc.overlayRect = w.primaryRect;
            OffsetRect(&rc.overlayRect, -w.rect.left, -w.rect.top);
        }
        auto r = std::make_unique<Renderer>(s, playlist, playlistError, dwrite.Get(), rc);
        SetWindowLongPtrW(w.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(r.get()));
        LOG(L"M%d: window %ldx%ld at %ld,%ld, stream %d/%d%ls", rc.id, w.rect.right - w.rect.left,
            w.rect.bottom - w.rect.top, w.rect.left, w.rect.top, rc.streamIndex + 1, rc.streamCount,
            rc.overlays ? L", overlays" : L"");
        r->Start();
        renderers.push_back(std::move(r));
        ++streamIndex;
        firstRender = false;
    }

    // Power and session events for the log file (display off/on, lock/unlock).
    HPOWERNOTIFY powerNotify = nullptr;
    bool sessionNotify = false;
    if (applog::Enabled() && !wins.empty() && wins.front().hwnd) {
        powerNotify = RegisterPowerSettingNotification(wins.front().hwnd, &kGuidConsoleDisplayState,
                                                       DEVICE_NOTIFY_WINDOW_HANDLE);
        sessionNotify = WTSRegisterSessionNotification(wins.front().hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;
    }

    // Watchdog for the log file.
    if (applog::Enabled() && !renderers.empty()) {
        for (auto& r : renderers) g_watch.push_back(r.get());
        g_stallReported.assign(g_watch.size(), false);
        g_loaderReported.assign(g_watch.size(), false);
        SetTimer(renderers.front() ? wins.front().hwnd : nullptr, kWatchdogTimer, 1000, nullptr);
    }

    MessageLoop();

    // ---- Shutdown: fast and without blocking
    const ULONGLONG stopStart = GetTickCount64();
    if (!wins.empty() && wins.front().hwnd) {
        KillTimer(wins.front().hwnd, kWatchdogTimer);
        if (sessionNotify) WTSUnRegisterSessionNotification(wins.front().hwnd);
    }
    if (powerNotify) UnregisterPowerSettingNotification(powerNotify);
    for (auto& w : wins)                       // desktop becomes visible immediately
        if (w.hwnd) ShowWindow(w.hwnd, SW_HIDE);
    std::vector<Renderer*> all;
    for (auto& r : renderers) all.push_back(r.get());
    const bool stopped = StopRenderers(all);   // all monitors stop in parallel

    if (s.order == PictureOrder::Sequential && s.resumeSequence && !renderers.empty() && playlist.Count()) {
        const LONG idx = renderers.front()->CurrentListIndex();
        if (idx >= 0)
            Settings::SaveLastIndex(static_cast<DWORD>((static_cast<size_t>(idx) + streamCount) % playlist.Count()));
    }
    if (!stopped) {
        // A thread is still busy (graphics driver, decoding a file): end the process
        // right away instead of letting the user wait (Windows cleans up everything).
        LOG(L"ending the process without waiting for busy threads");
        applog::Shutdown();
        TerminateProcess(GetCurrentProcess(), 0);
    }
    g_watch.clear();
    for (auto& w : wins)
        if (w.hwnd) {
            SetWindowLongPtrW(w.hwnd, GWLP_USERDATA, 0);
            DestroyWindow(w.hwnd);
        }
    renderers.clear();
    dwrite.Reset();
    timeEndPeriod(1);
    CoUninitialize();
    if (mutex) CloseHandle(mutex);
    LOG(L"screen saver ended after %llu ms shutdown", GetTickCount64() - stopStart);
    applog::Shutdown();
    return 0;
}

// ---------------------------------------------------------------------------
// Preview mode (/p <hwnd>)
// ---------------------------------------------------------------------------
int RunPreview(HINSTANCE inst, HWND parent) {
    g_preview = true;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    RegisterWindowClass(inst);
    RECT rc;
    GetClientRect(parent, &rc);
    HWND hwnd = CreateWindowExW(0, kWindowClass, L"CCKBDScreenSaver Preview", WS_CHILD | WS_VISIBLE, 0, 0,
                                rc.right - rc.left, rc.bottom - rc.top, parent, nullptr, inst, nullptr);
    if (!hwnd) { CoUninitialize(); return 1; }

    Settings s;
    s.Load();
    applog::Init(s.logFile, L"preview /p");
    Playlist playlist;
    std::wstring err;
    if (!playlist.Scan(s.pictureFolder, s.includeSubfolders, err)) err = L"No pictures";
    LOG(L"preview %ldx%ld, %u pictures", rc.right - rc.left, rc.bottom - rc.top, static_cast<unsigned>(playlist.Count()));
    Com<IDWriteFactory> dwrite = CreateDWrite();

    RendererConfig cfg;
    cfg.hwnd = hwnd;
    cfg.seed = MakeSeed();
    cfg.preview = true;
    cfg.overlays = false;
    {
        Renderer r(s, playlist, err, dwrite.Get(), cfg);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&r));
        r.Start();
        MessageLoop();
        if (!StopRenderers({&r})) {
            LOG(L"preview: ending the process without waiting for busy threads");
            applog::Shutdown();
            TerminateProcess(GetCurrentProcess(), 0);
        }
        if (IsWindow(hwnd)) SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    dwrite.Reset();
    CoUninitialize();
    LOG(L"preview ended");
    applog::Shutdown();
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    const CommandLine cl = ParseCommandLine();
    switch (cl.mode) {
        case RunMode::Saver:
            return RunSaver(inst);
        case RunMode::Preview:
            return RunPreview(inst, cl.hwnd);
        case RunMode::InstallSystem: {
            // Elevated helper started by the settings dialog: copy to System32.
            Settings s;
            s.Load();
            applog::Init(s.logFile, L"/installsystem");
            const int rc = install::RunInstallSystem();
            LOG(L"install to %ls: %ls (%d)", install::SystemInstallPath().c_str(), rc == 0 ? L"ok" : L"FAILED", rc);
            applog::Shutdown();
            return rc;
        }
        case RunMode::Config: {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            {
                Settings s;
                s.Load();
                applog::Init(s.logFile, L"settings dialog");
                LogSystemInfo();
            }
            HWND parent = (cl.hwnd && IsWindow(cl.hwnd)) ? cl.hwnd : nullptr;
            ShowConfigDialog(inst, parent);
            LOG(L"settings dialog closed");
            applog::Shutdown();
            CoUninitialize();
            return 0;
        }
        default:
            return 0;
    }
}
