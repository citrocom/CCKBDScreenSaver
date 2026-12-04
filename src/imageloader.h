// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Picture loading with the Windows Imaging Component (WIC):
//  - decodes JPEG / PNG
//  - applies the EXIF orientation
//  - reads the EXIF "date taken"
//  - downscales to the resolution actually needed (prevents shimmering and saves memory)
//  - computes "detail focus" points (areas with many details, e.g. faces)
//  - creates a small, blurred copy for the "blurred background" display mode

#pragma once

#include <windows.h>
#include <wincodec.h>
#include <string>
#include <vector>
#include "common.h"
#include "motion.h"
#include "settings.h"

struct LoadParams {
    UINT    screenW = 1920, screenH = 1080;  // render area in pixels
    double  maxZoom = 1.5;
    double  qualityFactor = 1.0;
    FitMode fitMode = FitMode::Fill;
    UINT    maxDimension = 8192;             // max. texture size of the render target
    bool    wantBackground = false;
    bool    wantFocus = true;
};

struct LoadedImage {
    Com<IWICBitmap>         bitmap;          // 32bpp PBGRA, display orientation
    Com<IWICBitmap>         background;      // small blurred version (optional)
    UINT                    width = 0, height = 0;
    double                  aspect = 1.0;    // width / height after orientation
    std::vector<FocusPoint> focus;           // detail focus candidates (may be empty)
    std::wstring            fileName;        // without path and extension
    std::wstring            dateTaken;       // formatted, empty if unknown
    size_t                  listIndex = 0;
    // Diagnostics (log file)
    UINT                    sourceW = 0, sourceH = 0;  // size of the file
    int                     orientation = 1;           // EXIF orientation (1 = none)
    DWORD                   loadMs = 0;                // decoding time
};

// Returns S_OK or the HRESULT of the failing WIC call.
HRESULT LoadPicture(IWICImagingFactory* factory, const std::wstring& path, const LoadParams& params, LoadedImage& out);
