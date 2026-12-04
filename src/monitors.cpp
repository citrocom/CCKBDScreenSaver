// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "monitors.h"
#include <algorithm>
#include <cwchar>

namespace {

BOOL CALLBACK MonitorEnumProc(HMONITOR mon, HDC, LPRECT, LPARAM param) {
    auto* list = reinterpret_cast<std::vector<MonitorDesc>*>(param);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return TRUE;

    MonitorDesc d;
    d.handle  = mon;
    d.rect    = mi.rcMonitor;
    d.device  = mi.szDevice;
    d.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;

    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    if (EnumDisplayDevicesW(mi.szDevice, 0, &dd, 0)) d.friendlyName = dd.DeviceString;

    list->push_back(d);
    return TRUE;
}

// Developer test hook: the environment variable CCKBD_TEST_MONITORS simulates
// several monitors on a single screen, e.g. "0,0,960,540;960,0,960,540"
// (x,y,width,height per monitor; the first one is the primary monitor).
// Used to test the multi-monitor modes on systems with one monitor.
bool TestMonitors(std::vector<MonitorDesc>& list) {
    wchar_t buf[512];
    const DWORD n = GetEnvironmentVariableW(L"CCKBD_TEST_MONITORS", buf, 512);
    if (n == 0 || n >= 512) return false;
    const wchar_t* p = buf;
    int index = 1;
    while (*p) {
        int x, y, w, h;
        if (swscanf(p, L"%d,%d,%d,%d", &x, &y, &w, &h) != 4 || w <= 0 || h <= 0) break;
        MonitorDesc d;
        d.rect = {x, y, x + w, y + h};
        d.device = L"\\\\.\\TEST" + std::to_wstring(index);
        d.friendlyName = L"Simulated monitor";
        d.primary = (index == 1);
        list.push_back(d);
        ++index;
        const wchar_t* next = wcschr(p, L';');
        if (!next) break;
        p = next + 1;
    }
    return !list.empty();
}

}  // namespace

std::vector<MonitorDesc> EnumerateMonitors() {
    std::vector<MonitorDesc> list;
    if (TestMonitors(list)) return list;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&list));
    std::stable_sort(list.begin(), list.end(), [](const MonitorDesc& a, const MonitorDesc& b) {
        if (a.primary != b.primary) return a.primary;
        if (a.rect.left != b.rect.left) return a.rect.left < b.rect.left;
        return a.rect.top < b.rect.top;
    });
    return list;
}
