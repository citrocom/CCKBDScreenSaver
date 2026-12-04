// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// User settings, stored per user in the registry under
// HKEY_CURRENT_USER\Software\CITRO Computer\CCKBDScreenSaver

#pragma once

#include <windows.h>
#include <string>

enum class PictureOrder : int { Sequential = 0, Random = 1, Shuffle = 2 };

enum class FitMode : int {
    Fill = 0,          // fill the screen, crop what does not fit
    FitBlur = 1,       // whole picture, blurred copy of the picture behind it
    FitBlack = 2,      // whole picture, black borders
    Stretch = 3        // stretch to the screen aspect ratio (distorts)
};

enum class MonitorMode : int {
    Same = 0,          // same picture on all monitors
    Different = 1,     // different picture on each monitor
    Span = 2           // one picture spanning all monitors
};

enum class OverlayCorner : int { BottomRight = 0, BottomLeft = 1, TopRight = 2, TopLeft = 3 };

// Transition flags (bit set of enabled transitions).
enum TransitionFlag : unsigned {
    TR_CROSSFADE = 1u << 0,
    TR_DIPBLACK  = 1u << 1,
    TR_WIPE      = 1u << 2,
    TR_PUSH      = 1u << 3,
    TR_ZOOM      = 1u << 4,
    TR_BLUR      = 1u << 5,
    TR_IRIS      = 1u << 6,
    TR_BLINDS    = 1u << 7,
};
constexpr int      TRANSITION_COUNT = 8;
constexpr unsigned TR_ALL = (1u << TRANSITION_COUNT) - 1u;

struct Settings {
    // --- Pictures
    std::wstring  pictureFolder;
    bool          includeSubfolders = false;  // scan all subfolders as well
    PictureOrder  order            = PictureOrder::Shuffle;
    int           secondsPerImage  = 8;      // 2 .. 300
    FitMode       fitMode          = FitMode::Fill;
    bool          resumeSequence   = true;   // sequential order: continue where it stopped
    DWORD         lastIndex        = 0;      // internal: next index for resume

    // --- Motion (Ken Burns)
    int  zoomSpeed       = 5;   // 1 .. 10
    int  panSpeed        = 5;   // 1 .. 10
    int  zoomDistance    = 5;   // 1 .. 10
    int  quality         = 2;   // 0 = low, 1 = medium, 2 = high
    bool alwaysPanEntire = false;
    bool verticalBias    = false;
    bool detailFocus     = true;
    bool smoothMotion    = false;

    // --- Transitions
    int      transitionSpeed = 4;  // 1 (short) .. 10 (long)
    unsigned transitions     = TR_CROSSFADE | TR_WIPE | TR_ZOOM | TR_BLUR | TR_IRIS;

    // --- Overlays
    bool          showClock          = true;
    bool          showDate           = true;
    bool          showFileName       = false;
    bool          showDateTaken      = false;
    bool          showCounter        = false;
    OverlayCorner overlayCorner      = OverlayCorner::BottomRight;
    int           overlaySize        = 1;    // 0 small, 1 medium, 2 large
    bool          overlayPrimaryOnly = true;

    // --- Monitors / rendering
    MonitorMode  monitorMode      = MonitorMode::Same;
    std::wstring disabledMonitors;           // ';' separated GDI device names (\\.\DISPLAY2;...)
    bool         forceSoftware    = false;

    // --- Troubleshooting
    bool         logFile          = false;   // write %LOCALAPPDATA%\CCKBDScreenSaver\CCKBDScreenSaver.log

    void Load();
    void Save() const;
    static void SaveLastIndex(DWORD index);
    static Settings Defaults();

    // Normalizes all values into their valid ranges.
    void Sanitize();

    // Derived values
    double TransitionSeconds() const;   // 0.4 .. 4.0 s
    double MaxZoomFactor() const;       // 1.08 .. 2.25
    double ZoomRatePerSecond() const;   // logarithmic zoom rate
    double PanRatePerSecond() const;    // fraction of the visible width per second
    double LoadQualityFactor() const;   // resolution factor used when decoding

    bool IsMonitorDisabled(const std::wstring& device) const;
};
