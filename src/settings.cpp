// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "settings.h"
#include "common.h"

namespace {

const wchar_t kRegKey[] = L"Software\\CITRO Computer\\CCKBDScreenSaver";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD def) {
    DWORD value = 0, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS &&
        type == REG_DWORD)
        return value;
    return def;
}

std::wstring ReadString(HKEY key, const wchar_t* name, const std::wstring& def) {
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ))
        return def;
    std::wstring s(size / sizeof(wchar_t) + 1, L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&s[0]), &size) != ERROR_SUCCESS)
        return def;
    s.resize(wcsnlen(s.c_str(), s.size()));
    if (type == REG_EXPAND_SZ) {
        wchar_t buf[4096];
        DWORD n = ExpandEnvironmentStringsW(s.c_str(), buf, 4096);
        if (n > 0 && n <= 4096) s = buf;
    }
    return s;
}

void WriteDword(HKEY key, const wchar_t* name, DWORD v) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
}

void WriteString(HKEY key, const wchar_t* name, const std::wstring& s) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(s.c_str()),
                   static_cast<DWORD>((s.size() + 1) * sizeof(wchar_t)));
}

}  // namespace

Settings Settings::Defaults() {
    Settings s;
    // Sensible default: the user's "Pictures" library folder.
    wchar_t buf[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%USERPROFILE%\\Pictures", buf, MAX_PATH);
    if (n > 0 && n <= MAX_PATH) s.pictureFolder = buf;
    return s;
}

void Settings::Load() {
    *this = Defaults();
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return;

    pictureFolder   = ReadString(key, L"PictureFolder", pictureFolder);
    includeSubfolders = ReadDword(key, L"IncludeSubfolders", includeSubfolders) != 0;
    order          = static_cast<PictureOrder>(ReadDword(key, L"Order", static_cast<DWORD>(order)));
    secondsPerImage = static_cast<int>(ReadDword(key, L"SecondsPerImage", secondsPerImage));
    fitMode         = static_cast<FitMode>(ReadDword(key, L"FitMode", static_cast<DWORD>(fitMode)));
    resumeSequence  = ReadDword(key, L"ResumeSequence", resumeSequence) != 0;
    lastIndex       = ReadDword(key, L"LastIndex", 0);

    zoomSpeed       = static_cast<int>(ReadDword(key, L"ZoomSpeed", zoomSpeed));
    panSpeed        = static_cast<int>(ReadDword(key, L"PanSpeed", panSpeed));
    zoomDistance    = static_cast<int>(ReadDword(key, L"ZoomDistance", zoomDistance));
    quality         = static_cast<int>(ReadDword(key, L"Quality", quality));
    alwaysPanEntire = ReadDword(key, L"AlwaysPanEntire", alwaysPanEntire) != 0;
    verticalBias    = ReadDword(key, L"VerticalBias", verticalBias) != 0;
    detailFocus     = ReadDword(key, L"DetailFocus", detailFocus) != 0;
    smoothMotion    = ReadDword(key, L"SmoothMotion", smoothMotion) != 0;

    transitionSpeed = static_cast<int>(ReadDword(key, L"TransitionSpeed", transitionSpeed));
    transitions     = ReadDword(key, L"Transitions", transitions);

    showClock          = ReadDword(key, L"ShowClock", showClock) != 0;
    showDate           = ReadDword(key, L"ShowDate", showDate) != 0;
    showFileName       = ReadDword(key, L"ShowFileName", showFileName) != 0;
    showDateTaken      = ReadDword(key, L"ShowDateTaken", showDateTaken) != 0;
    showCounter        = ReadDword(key, L"ShowCounter", showCounter) != 0;
    overlayCorner      = static_cast<OverlayCorner>(ReadDword(key, L"OverlayCorner", static_cast<DWORD>(overlayCorner)));
    overlaySize        = static_cast<int>(ReadDword(key, L"OverlaySize", overlaySize));
    overlayPrimaryOnly = ReadDword(key, L"OverlayPrimaryOnly", overlayPrimaryOnly) != 0;

    monitorMode      = static_cast<MonitorMode>(ReadDword(key, L"MonitorMode", static_cast<DWORD>(monitorMode)));
    disabledMonitors = ReadString(key, L"DisabledMonitors", disabledMonitors);
    forceSoftware    = ReadDword(key, L"ForceSoftware", forceSoftware) != 0;
    logFile          = ReadDword(key, L"LogFile", logFile) != 0;

    RegCloseKey(key);
    Sanitize();
}

void Settings::Save() const {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;

    WriteString(key, L"PictureFolder", pictureFolder);
    WriteDword(key, L"IncludeSubfolders", includeSubfolders);
    WriteDword(key, L"Order", static_cast<DWORD>(order));
    WriteDword(key, L"SecondsPerImage", secondsPerImage);
    WriteDword(key, L"FitMode", static_cast<DWORD>(fitMode));
    WriteDword(key, L"ResumeSequence", resumeSequence);

    WriteDword(key, L"ZoomSpeed", zoomSpeed);
    WriteDword(key, L"PanSpeed", panSpeed);
    WriteDword(key, L"ZoomDistance", zoomDistance);
    WriteDword(key, L"Quality", quality);
    WriteDword(key, L"AlwaysPanEntire", alwaysPanEntire);
    WriteDword(key, L"VerticalBias", verticalBias);
    WriteDword(key, L"DetailFocus", detailFocus);
    WriteDword(key, L"SmoothMotion", smoothMotion);

    WriteDword(key, L"TransitionSpeed", transitionSpeed);
    WriteDword(key, L"Transitions", transitions);

    WriteDword(key, L"ShowClock", showClock);
    WriteDword(key, L"ShowDate", showDate);
    WriteDword(key, L"ShowFileName", showFileName);
    WriteDword(key, L"ShowDateTaken", showDateTaken);
    WriteDword(key, L"ShowCounter", showCounter);
    WriteDword(key, L"OverlayCorner", static_cast<DWORD>(overlayCorner));
    WriteDword(key, L"OverlaySize", overlaySize);
    WriteDword(key, L"OverlayPrimaryOnly", overlayPrimaryOnly);

    WriteDword(key, L"MonitorMode", static_cast<DWORD>(monitorMode));
    WriteString(key, L"DisabledMonitors", disabledMonitors);
    WriteDword(key, L"ForceSoftware", forceSoftware);
    WriteDword(key, L"LogFile", logFile);

    RegCloseKey(key);
}

void Settings::SaveLastIndex(DWORD index) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    WriteDword(key, L"LastIndex", index);
    RegCloseKey(key);
}

void Settings::Sanitize() {
    secondsPerImage = Clamp(secondsPerImage, 2, 300);
    zoomSpeed       = Clamp(zoomSpeed, 1, 10);
    panSpeed        = Clamp(panSpeed, 1, 10);
    zoomDistance    = Clamp(zoomDistance, 1, 10);
    quality         = Clamp(quality, 0, 2);
    transitionSpeed = Clamp(transitionSpeed, 1, 10);
    overlaySize     = Clamp(overlaySize, 0, 2);
    transitions    &= TR_ALL;
    if (transitions == 0) transitions = TR_CROSSFADE;
    if (static_cast<int>(order) < 0 || static_cast<int>(order) > 2) order = PictureOrder::Shuffle;
    if (static_cast<int>(fitMode) < 0 || static_cast<int>(fitMode) > 3) fitMode = FitMode::Fill;
    if (static_cast<int>(monitorMode) < 0 || static_cast<int>(monitorMode) > 2) monitorMode = MonitorMode::Same;
    if (static_cast<int>(overlayCorner) < 0 || static_cast<int>(overlayCorner) > 3)
        overlayCorner = OverlayCorner::BottomRight;
}

double Settings::TransitionSeconds() const { return 0.4 + (transitionSpeed - 1) * (3.6 / 9.0); }
double Settings::MaxZoomFactor() const     { return 1.08 + (zoomDistance - 1) * (1.17 / 9.0); }
double Settings::ZoomRatePerSecond() const { return 0.006 * zoomSpeed; }
double Settings::PanRatePerSecond() const  { return 0.004 * panSpeed; }

double Settings::LoadQualityFactor() const {
    switch (quality) {
        case 0:  return 0.6;
        case 1:  return 0.85;
        default: return 1.0;
    }
}

bool Settings::IsMonitorDisabled(const std::wstring& device) const {
    if (device.empty() || disabledMonitors.empty()) return false;
    size_t start = 0;
    while (start <= disabledMonitors.size()) {
        size_t end = disabledMonitors.find(L';', start);
        if (end == std::wstring::npos) end = disabledMonitors.size();
        if (_wcsicmp(disabledMonitors.substr(start, end - start).c_str(), device.c_str()) == 0) return true;
        start = end + 1;
    }
    return false;
}
