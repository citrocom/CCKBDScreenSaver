// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#pragma once

#include <windows.h>
#include <string>
#include <vector>

struct MonitorDesc {
    HMONITOR     handle = nullptr;
    RECT         rect{};          // in physical pixels (process is per-monitor DPI aware)
    std::wstring device;          // GDI device name, e.g. \\.\DISPLAY1
    std::wstring friendlyName;    // e.g. "Generic PnP Monitor"
    bool         primary = false;
};

// Returns all monitors, primary monitor first, then sorted left-to-right / top-to-bottom.
std::vector<MonitorDesc> EnumerateMonitors();
