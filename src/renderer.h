// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// One Renderer drives one window (one monitor, or the spanning window).
// It owns two threads:
//   - render thread: Direct2D drawing, timeline, transitions, overlays (v-synced)
//   - loader thread: decodes the next picture in the background (WIC)

#pragma once

#include <windows.h>
#include <d2d1_1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <string>
#include "common.h"
#include "imageloader.h"
#include "motion.h"
#include "playlist.h"
#include "settings.h"

struct RendererConfig {
    HWND     hwnd = nullptr;
    int      id = 1;              // number used in the log file (M1, M2, ...)
    int      streamIndex = 0;     // 0 .. streamCount-1
    int      streamCount = 1;
    uint64_t seed = 0;
    size_t   startIndex = 0;      // first index for sequential order
    bool     overlays = false;    // draw clock / info overlays
    RECT     overlayRect{};       // client coordinates of the overlay area
    bool     preview = false;     // small preview window in the control panel
};

class Renderer {
public:
    Renderer(const Settings& settings, const Playlist& playlist, const std::wstring& playlistError,
             IDWriteFactory* dwrite, const RendererConfig& cfg);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool Start();
    void SignalStop();                              // asks both threads to end (does not wait)
    int  ThreadHandles(HANDLE out[2]) const;        // running thread handles (for waiting)
    HANDLE RenderThread() const { return renderThread_; }
    HANDLE LoaderThread() const { return loaderThread_; }
    void Stop();                                    // SignalStop + wait (max. 5 s per thread)

    LONG CurrentListIndex() const { return currentIndex_; }  // -1 = none yet
    bool Failed() const { return failed_ != 0; }
    const std::wstring& FailText() const { return failText_; }
    int  Id() const { return cfg_.id; }

    // Watchdog support (log file): time of the last render loop pass and what the
    // render thread is doing right now; current file of the loader thread.
    ULONGLONG      LastBeat() const { return static_cast<ULONGLONG>(lastBeat_); }
    const wchar_t* Phase() const { return phase_; }
    bool           LoaderBusy(std::wstring& file, ULONGLONG& sinceTick);

private:
    struct Slot {
        bool          valid = false;
        int64_t       slot = 0;
        LoadedImage   info;                 // metadata (WIC bitmaps are released after upload)
        Com<ID2D1Bitmap> bitmap;
        Com<ID2D1Bitmap> background;
        MotionPlan    plan;
        double        tStart = 0;           // start of the fade-in of this picture
        bool          first = false;        // first picture: fade in from black
        int           transition = 0;       // index into transition table (for the fade-in)
        int           direction = 0;
        float         irisX = 0.5f, irisY = 0.5f;
    };

    static DWORD WINAPI RenderThreadProc(void* self);
    static DWORD WINAPI LoaderThreadProc(void* self);
    DWORD RenderLoop();
    DWORD LoaderLoop();

    // Loader communication (protected by cs_)
    void RequestSlot(int64_t slot);
    bool TakeResult(LoadedImage& img, int64_t& slot, bool& ok);

    void Beat() { InterlockedExchange64(&lastBeat_, static_cast<LONG64>(GetTickCount64())); }
    void SetPhase(const wchar_t* p) { phase_ = p; }

    // Device dependent resources
    bool CreateDevice(bool software);
    void DiscardDevice();
    void CreateTextFormats();

    // Slideshow logic
    void Update(double now);
    bool MakeSlot(Slot& s, LoadedImage& img, int64_t slot, double now);
    int  ChooseTransition(Rng& rng) const;

    // Drawing
    void Draw(double now);
    void DrawFrame(const Slot& s, double now, float opacity, const D2D1::Matrix3x2F& extra, float blurSigma = 0.0f);
    void DrawTransition(double now);
    void DrawBitmapQ(ID2D1Bitmap* bmp, const D2D1_RECT_F& dest, float opacity);
    void DrawOverlays(double now);
    void DrawMessage(const std::wstring& text);
    float DrawTextBlock(const std::wstring& text, IDWriteTextFormat* fmt, float x, float y, float maxW,
                        bool alignRight, float alpha, bool measureOnly);

    // Configuration
    Settings        s_;
    const Playlist& playlist_;
    std::wstring    playlistError_;
    RendererConfig  cfg_;
    UINT            width_ = 0, height_ = 0;
    double          transitionSec_ = 1.0;
    double          displaySec_ = 8.0;

    // Threads
    HANDLE           renderThread_ = nullptr;
    HANDLE           loaderThread_ = nullptr;
    HANDLE           wakeLoader_ = nullptr;
    volatile LONG    quit_ = 0;
    CRITICAL_SECTION cs_;

    // Shared with loader (cs_)
    int64_t     reqSlot_ = -1;
    bool        reqPending_ = false;
    bool        resultReady_ = false;
    bool        resultOk_ = false;
    int64_t     resultSlot_ = 0;
    LoadedImage result_;
    LoadParams  loadParams_;

    // Render thread state
    Com<ID2D1Factory>               factory_;
    Com<IDWriteFactory>             dwrite_;
    Com<ID2D1HwndRenderTarget>      rt_;
    Com<ID2D1DeviceContext>         dc_;        // optional (Windows 8+)
    Com<ID2D1SolidColorBrush>       white_, black_;
    Com<ID2D1GradientStopCollection> linearStops_, radialStops_;
    Com<ID2D1LinearGradientBrush>   wipeBrush_;
    Com<ID2D1RadialGradientBrush>   irisBrush_;
    Com<ID2D1Layer>                 layer_;
    Com<ID2D1Effect>                blur_;
    Com<ID2D1Bitmap>                blurPlaceholder_;   // 1x1, replaces the picture as blur input after drawing
    Com<IDWriteTextFormat>          fmtTime_, fmtDate_, fmtInfo_, fmtMsg_;
    UINT                            maxBitmap_ = 4096;
    double                          refreshHz_ = 60.0;
    bool                            wasOccluded_ = false;
    int64_t                         lateLoggedSlot_ = -1;

    Slot     cur_, nxt_;
    bool     transitioning_ = false;
    bool     waitingForFirst_ = true;
    int64_t  resumeSlot_ = 0;              // slot to (re)load when nothing is shown
    bool     requestedFirst_ = false;
    bool     haveReady_ = false;           // loaded picture waiting to become 'next'
    LoadedImage ready_;
    int64_t  readySlot_ = 0;
    std::wstring errorText_;

    volatile LONG64          lastBeat_ = 0;
    const wchar_t* volatile  phase_ = L"starting";
    wchar_t                  loaderFile_[MAX_PATH] = L"";   // protected by cs_
    ULONGLONG                loaderSince_ = 0;              // protected by cs_

    volatile LONG currentIndex_ = -1;
    volatile LONG failed_ = 0;
    std::wstring  failText_;

    // Overlay cache
    std::wstring timeText_, dateText_;
    WORD         lastSecond_ = 0xFFFF;
};
