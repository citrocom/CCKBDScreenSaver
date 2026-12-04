// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "renderer.h"
#include <d2d1effects.h>
#include <cwchar>
#include "log.h"

namespace {

// Built-in Direct2D Gaussian blur effect {1FEB6D69-2FE6-4AC9-8C58-1D7F93E7A6A5}
const CLSID kClsidGaussianBlur = {0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};

enum TransitionIndex {
    T_CROSSFADE = 0, T_DIPBLACK, T_WIPE, T_PUSH, T_ZOOM, T_BLUR, T_IRIS, T_BLINDS
};

const D2D1::Matrix3x2F kIdentity = D2D1::Matrix3x2F::Identity();

const wchar_t* const kTransitionNames[TRANSITION_COUNT] = {
    L"crossfade", L"dip to black", L"soft wipe", L"push", L"zoom", L"blur", L"iris", L"blinds"};

// Short file name for the log (without folder).
const wchar_t* ShortName(const std::wstring& path) {
    const size_t p = path.find_last_of(L'\\');
    return p == std::wstring::npos ? path.c_str() : path.c_str() + p + 1;
}

}  // namespace

// ===========================================================================
// Construction / threads
// ===========================================================================

Renderer::Renderer(const Settings& settings, const Playlist& playlist, const std::wstring& playlistError,
                   IDWriteFactory* dwrite, const RendererConfig& cfg)
    : s_(settings), playlist_(playlist), playlistError_(playlistError), cfg_(cfg) {
    InitializeCriticalSection(&cs_);
    wakeLoader_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (dwrite) { dwrite->AddRef(); dwrite_.Attach(dwrite); }
    displaySec_    = s_.secondsPerImage;
    transitionSec_ = s_.TransitionSeconds();
    if (playlist_.Count() == 0) errorText_ = playlistError_;
}

Renderer::~Renderer() {
    Stop();
    if (wakeLoader_) CloseHandle(wakeLoader_);
    DeleteCriticalSection(&cs_);
}

bool Renderer::Start() {
    loaderThread_ = CreateThread(nullptr, 0, LoaderThreadProc, this, 0, nullptr);
    renderThread_ = CreateThread(nullptr, 0, RenderThreadProc, this, 0, nullptr);
    return loaderThread_ && renderThread_;
}

void Renderer::SignalStop() {
    InterlockedExchange(&quit_, 1);
    if (wakeLoader_) SetEvent(wakeLoader_);
}

int Renderer::ThreadHandles(HANDLE out[2]) const {
    int n = 0;
    if (renderThread_) out[n++] = renderThread_;
    if (loaderThread_) out[n++] = loaderThread_;
    return n;
}

bool Renderer::LoaderBusy(std::wstring& file, ULONGLONG& sinceTick) {
    EnterCriticalSection(&cs_);
    const bool busy = loaderFile_[0] != L'\0';
    if (busy) { file = loaderFile_; sinceTick = loaderSince_; }
    LeaveCriticalSection(&cs_);
    return busy;
}

void Renderer::Stop() {
    SignalStop();
    if (renderThread_) {
        WaitForSingleObject(renderThread_, 5000);
        CloseHandle(renderThread_);
        renderThread_ = nullptr;
    }
    if (loaderThread_) {
        WaitForSingleObject(loaderThread_, 5000);
        CloseHandle(loaderThread_);
        loaderThread_ = nullptr;
    }
}

DWORD WINAPI Renderer::RenderThreadProc(void* self) { return static_cast<Renderer*>(self)->RenderLoop(); }
DWORD WINAPI Renderer::LoaderThreadProc(void* self) { return static_cast<Renderer*>(self)->LoaderLoop(); }

// ===========================================================================
// Loader thread
// ===========================================================================

void Renderer::RequestSlot(int64_t slot) {
    EnterCriticalSection(&cs_);
    reqSlot_ = slot;
    reqPending_ = true;
    resultReady_ = false;
    result_ = LoadedImage();
    LeaveCriticalSection(&cs_);
    SetEvent(wakeLoader_);
}

bool Renderer::TakeResult(LoadedImage& img, int64_t& slot, bool& ok) {
    EnterCriticalSection(&cs_);
    const bool ready = resultReady_;
    if (ready) {
        img = std::move(result_);
        result_ = LoadedImage();
        slot = resultSlot_;
        ok = resultOk_;
        resultReady_ = false;
    }
    LeaveCriticalSection(&cs_);
    return ready;
}

DWORD Renderer::LoaderLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // Normal priority (not below the render thread): the next picture must always get CPU time.
    {
        // Explicitly WIC factory 1: the Windows SDK maps CLSID_WICImagingFactory to
        // factory 2 for Windows 8+ targets, which does not exist on Windows 7.
        Com<IWICImagingFactory> wic;
        const HRESULT whr = CoCreateInstance(CLSID_WICImagingFactory1, nullptr, CLSCTX_INPROC_SERVER,
                                             __uuidof(IWICImagingFactory), reinterpret_cast<void**>(wic.Put()));
        if (FAILED(whr)) LOG(L"M%d: WIC imaging factory not available (0x%08lX)", cfg_.id, static_cast<unsigned long>(whr));
        Sequence seq(playlist_.Count(), s_.order, cfg_.seed, cfg_.streamIndex, cfg_.streamCount, cfg_.startIndex);

        for (;;) {
            WaitForSingleObject(wakeLoader_, INFINITE);
            if (quit_) break;

            EnterCriticalSection(&cs_);
            const bool pending = reqPending_;
            const int64_t slot = reqSlot_;
            const LoadParams prm = loadParams_;
            LeaveCriticalSection(&cs_);
            if (!pending) continue;

            LoadedImage img;
            bool ok = false;
            int64_t used = slot;
            if (wic && playlist_.Count() > 0) {
                // Unreadable files are skipped (up to 25 in a row).
                for (int attempt = 0; attempt < 25 && !quit_; ++attempt) {
                    used = slot + attempt;
                    const size_t idx = seq.IndexForSlot(used);
                    const std::wstring& path = playlist_.Path(idx);
                    EnterCriticalSection(&cs_);
                    wcsncpy(loaderFile_, path.c_str(), MAX_PATH - 1);
                    loaderFile_[MAX_PATH - 1] = L'\0';
                    loaderSince_ = GetTickCount64();
                    LeaveCriticalSection(&cs_);
                    const HRESULT lhr = LoadPicture(wic.Get(), path, prm, img);
                    EnterCriticalSection(&cs_);
                    loaderFile_[0] = L'\0';
                    LeaveCriticalSection(&cs_);
                    if (SUCCEEDED(lhr)) {
                        img.listIndex = idx;
                        ok = true;
                        LOG(L"M%d: loaded #%u '%ls' %ux%u -> %ux%u%ls in %lu ms (%u focus points)", cfg_.id,
                            static_cast<unsigned>(idx + 1), ShortName(path), img.sourceW, img.sourceH, img.width,
                            img.height, img.orientation != 1 ? L" (EXIF rotated)" : L"", img.loadMs,
                            static_cast<unsigned>(img.focus.size()));
                        break;
                    }
                    LOG(L"M%d: cannot load '%ls' (0x%08lX) - skipped", cfg_.id, path.c_str(),
                        static_cast<unsigned long>(lhr));
                    EnterCriticalSection(&cs_);
                    const bool superseded = reqSlot_ != slot;
                    LeaveCriticalSection(&cs_);
                    if (superseded) break;
                }
            }

            EnterCriticalSection(&cs_);
            if (reqPending_ && reqSlot_ == slot) {
                result_ = std::move(img);
                resultOk_ = ok;
                resultSlot_ = used;
                resultReady_ = true;
                reqPending_ = false;
            }
            LeaveCriticalSection(&cs_);
        }
    }
    CoUninitialize();
    return 0;
}

// ===========================================================================
// Render thread
// ===========================================================================

DWORD Renderer::RenderLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // Normal priority on purpose: a render thread with a higher priority than the
    // loader thread can starve it (then the next picture is never ready).
    Beat();
    SetPhase(L"init");

    D2D1_FACTORY_OPTIONS opts{};
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), &opts,
                                   reinterpret_cast<void**>(factory_.Put()));
    if (FAILED(hr)) LOG(L"M%d: D2D1CreateFactory failed (0x%08lX)", cfg_.id, static_cast<unsigned long>(hr));
    bool software = s_.forceSoftware;
    int hardwareFailures = 0;
    double softwareSince = 0;   // > 0: automatic fallback to software rendering is active

    // Statistics for the log file (one line per minute).
    double statStart = NowSeconds(), lastEnd = statStart, statSum = 0, statMax = 0;
    unsigned statFrames = 0;

    while (SUCCEEDED(hr) && !quit_) {
        const double frameStart = NowSeconds();
        Beat();
        // After an automatic fallback, try hardware rendering again once per minute
        // (the GPU may only have been unavailable for a moment, e.g. during a driver reset).
        if (rt_ && softwareSince > 0 && frameStart - softwareSince > 60.0) {
            LOG(L"M%d: trying hardware rendering again", cfg_.id);
            DiscardDevice();
            software = false;
            softwareSince = 0;
            hardwareFailures = 0;
        }
        if (!rt_) {
            SetPhase(L"create render target");
            if (!CreateDevice(software)) {
                DiscardDevice();
                if (!software) {
                    // Temporary failures are possible (display waking up, driver reset, remote
                    // session): retry for about 5 seconds before using the software renderer.
                    if (++hardwareFailures < 10) {
                        Sleep(500);
                        continue;
                    }
                    LOG(L"M%d: hardware rendering not available - using the software renderer", cfg_.id);
                    software = true;
                    softwareSince = NowSeconds();
                    continue;
                }
                failText_ = L"Direct2D could not be initialized on this monitor.";
                LOG(L"M%d: %ls", cfg_.id, failText_.c_str());
                InterlockedExchange(&failed_, 1);
                InvalidateRect(cfg_.hwnd, nullptr, TRUE);
                break;
            }
            if (!software) hardwareFailures = 0;
        }

        // Windows reports the window as occluded e.g. while the display is switched off,
        // the session is locked or another window covers it. That state is only updated
        // when a frame is presented - so drawing must never stop completely (otherwise
        // the slideshow would stay frozen after the display comes back). While occluded,
        // frames are drawn at a low rate only.
        const bool occluded = (rt_->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) != 0;
        if (occluded != wasOccluded_) {
            LOG(L"M%d: window %ls", cfg_.id, occluded ? L"occluded (display off, locked or covered) - low frame rate"
                                                       : L"visible again");
            wasOccluded_ = occluded;
        }

        const double now = NowSeconds();
        SetPhase(L"update");
        Update(now);
        SetPhase(L"draw");
        Draw(now);
        SetPhase(L"present (EndDraw)");
        const HRESULT er = rt_->EndDraw();
        if (FAILED(er)) {
            LOG(L"M%d: EndDraw failed (0x%08lX) - recreating the render target", cfg_.id,
                static_cast<unsigned long>(er));
            DiscardDevice();
            Sleep(100);   // no tight loop if the device keeps failing
            continue;
        }

        const double end = NowSeconds();
        const double ft = end - lastEnd;
        lastEnd = end;
        ++statFrames;
        statSum += ft;
        statMax = std::max(statMax, ft);
        if (end - statStart >= 60.0) {
            if (!cfg_.preview)
                LOG(L"M%d: %.1f fps, frame time avg %.1f ms / max %.1f ms (display %.0f Hz)%ls", cfg_.id,
                    statFrames / (end - statStart), statSum / statFrames * 1000.0, statMax * 1000.0, refreshHz_,
                    occluded ? L", occluded" : L"");
            statStart = end;
            statFrames = 0;
            statSum = statMax = 0;
        }

        // Frame pacing: EndDraw normally waits for the display refresh (v-sync). If it
        // returns early (display off, remote session, some drivers), wait here - the
        // loop must never spin, otherwise it takes the CPU away from the loader thread.
        SetPhase(L"pacing");
        const double target = occluded ? 0.25 : (cfg_.preview ? 1.0 / 30.0 : 1.0 / refreshHz_);
        const double spent = NowSeconds() - frameStart;
        if (spent < target * 0.85) Sleep(static_cast<DWORD>((target - spent) * 1000.0));
    }

    if (FAILED(hr)) {
        failText_ = L"Direct2D is not available.";
        InterlockedExchange(&failed_, 1);
        InvalidateRect(cfg_.hwnd, nullptr, TRUE);
    }

    SetPhase(L"release");
    DiscardDevice();
    ready_ = LoadedImage();
    factory_.Reset();
    dwrite_.Reset();
    CoUninitialize();
    SetPhase(L"finished");
    return 0;
}

// ===========================================================================
// Device resources
// ===========================================================================

bool Renderer::CreateDevice(bool software) {
    RECT rc;
    GetClientRect(cfg_.hwnd, &rc);
    width_  = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    height_ = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));

    // DPI 96 -> one DIP equals one physical pixel (the process is per-monitor DPI aware).
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        software ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hprops =
        D2D1::HwndRenderTargetProperties(cfg_.hwnd, D2D1::SizeU(width_, height_), D2D1_PRESENT_OPTIONS_NONE);
    const HRESULT chr = factory_->CreateHwndRenderTarget(&props, &hprops, rt_.Put());
    if (FAILED(chr)) {
        LOG(L"M%d: CreateHwndRenderTarget (%ls, %ux%u) failed (0x%08lX)", cfg_.id, software ? L"software" : L"hardware",
            width_, height_, static_cast<unsigned long>(chr));
        return false;
    }

    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt_.As(dc_);  // optional: high quality interpolation and effects (Windows 8 and newer)

    if (FAILED(rt_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), white_.Put()))) return false;
    if (FAILED(rt_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), black_.Put()))) return false;

    // Opacity masks (only alpha matters).
    const D2D1_GRADIENT_STOP lin[2] = {{0.0f, D2D1::ColorF(1, 1, 1, 1)}, {1.0f, D2D1::ColorF(1, 1, 1, 0)}};
    const D2D1_GRADIENT_STOP rad[3] = {
        {0.0f, D2D1::ColorF(1, 1, 1, 1)}, {0.80f, D2D1::ColorF(1, 1, 1, 1)}, {1.0f, D2D1::ColorF(1, 1, 1, 0)}};
    if (SUCCEEDED(rt_->CreateGradientStopCollection(lin, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, linearStops_.Put())))
        rt_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(1, 0)),
                                       linearStops_.Get(), wipeBrush_.Put());
    if (SUCCEEDED(rt_->CreateGradientStopCollection(rad, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, radialStops_.Put())))
        rt_->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, 0), 1, 1),
            radialStops_.Get(), irisBrush_.Put());
    rt_->CreateLayer(nullptr, layer_.Put());

    if (dc_ && SUCCEEDED(dc_->CreateEffect(kClsidGaussianBlur, blur_.Put()))) {
        const UINT32 border = D2D1_BORDER_MODE_HARD;
        blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_PROPERTY_TYPE_ENUM,
                        reinterpret_cast<const BYTE*>(&border), sizeof(border));
        const UINT32 black = 0;
        if (FAILED(rt_->CreateBitmap(D2D1::SizeU(1, 1), &black, 4,
                                     D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                                              D2D1_ALPHA_MODE_PREMULTIPLIED)),
                                     blurPlaceholder_.Put())))
            blur_.Reset();   // without the placeholder the blur transition is not used
    }

    maxBitmap_ = rt_->GetMaximumBitmapSize();
    CreateTextFormats();

    // Refresh rate of the monitor (for frame pacing).
    refreshHz_ = 60.0;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(cfg_.hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
            refreshHz_ = Clamp(static_cast<double>(dm.dmDisplayFrequency), 24.0, 500.0);
    }
    wasOccluded_ = false;
    LOG(L"M%d: render target %ux%u, %ls, device context %ls, blur %ls, max. bitmap %u, %.0f Hz", cfg_.id, width_,
        height_, software ? L"software" : L"hardware", dc_ ? L"yes" : L"no", blur_ ? L"yes" : L"no", maxBitmap_,
        refreshHz_);

    LoadParams prm;
    prm.screenW        = width_;
    prm.screenH        = height_;
    prm.maxZoom        = s_.alwaysPanEntire ? std::max(1.05, s_.MaxZoomFactor()) : s_.MaxZoomFactor();
    prm.qualityFactor  = s_.LoadQualityFactor();
    prm.fitMode        = s_.fitMode;
    prm.maxDimension   = std::min<UINT>(maxBitmap_, 8192);
    prm.wantBackground = s_.fitMode == FitMode::FitBlur;
    prm.wantFocus      = s_.detailFocus;
    EnterCriticalSection(&cs_);
    loadParams_ = prm;
    LeaveCriticalSection(&cs_);
    return true;
}

void Renderer::CreateTextFormats() {
    if (!dwrite_) return;
    const float hs = cfg_.overlays ? static_cast<float>(cfg_.overlayRect.bottom - cfg_.overlayRect.top)
                                   : static_cast<float>(height_);
    static const float kBig[3] = {0.045f, 0.06f, 0.08f};
    const float big  = std::max(12.0f, hs * kBig[s_.overlaySize]);
    const float date = std::max(9.0f, big * 0.36f);
    const float info = std::max(9.0f, big * 0.30f);
    const float msg  = cfg_.preview ? std::max(8.0f, height_ * 0.07f) : std::max(11.0f, height_ * 0.022f);

    auto make = [&](Com<IDWriteTextFormat>& f, DWRITE_FONT_WEIGHT weight, float size) {
        dwrite_->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                  size, L"", f.Put());
        if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    };
    make(fmtTime_, DWRITE_FONT_WEIGHT_LIGHT, big);
    make(fmtDate_, DWRITE_FONT_WEIGHT_NORMAL, date);
    make(fmtInfo_, DWRITE_FONT_WEIGHT_NORMAL, info);
    make(fmtMsg_,  DWRITE_FONT_WEIGHT_NORMAL, msg);
    if (fmtMsg_) {
        fmtMsg_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        fmtMsg_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fmtMsg_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void Renderer::DiscardDevice() {
    // Device lost: everything on the GPU is gone. The slideshow restarts with
    // the picture that was visible (it fades in again from black).
    if (cur_.valid) resumeSlot_ = cur_.slot;
    cur_ = Slot();
    nxt_ = Slot();
    transitioning_ = false;
    requestedFirst_ = false;
    haveReady_ = false;
    ready_ = LoadedImage();

    blur_.Reset();
    blurPlaceholder_.Reset();
    layer_.Reset();
    irisBrush_.Reset();
    wipeBrush_.Reset();
    radialStops_.Reset();
    linearStops_.Reset();
    white_.Reset();
    black_.Reset();
    dc_.Reset();
    rt_.Reset();
}

// ===========================================================================
// Slideshow logic
// ===========================================================================

int Renderer::ChooseTransition(Rng& rng) const {
    // Only offer transitions whose resources could be created on this device.
    unsigned enabled = s_.transitions;
    if (!blur_ || !dc_) enabled &= ~TR_BLUR;
    if (!layer_) enabled &= ~(TR_WIPE | TR_IRIS | TR_BLINDS);
    if (!wipeBrush_) enabled &= ~TR_WIPE;
    if (!irisBrush_) enabled &= ~TR_IRIS;
    if (enabled == 0) enabled = TR_CROSSFADE;
    int list[TRANSITION_COUNT];
    int n = 0;
    for (int i = 0; i < TRANSITION_COUNT; ++i)
        if (enabled & (1u << i)) list[n++] = i;
    return list[rng.Int(n)];
}

bool Renderer::MakeSlot(Slot& sl, LoadedImage& img, int64_t slot, double now) {
    sl = Slot();
    sl.slot = slot;
    sl.info = std::move(img);
    if (!sl.info.bitmap) return false;
    SetPhase(L"upload bitmap");
    const HRESULT bhr = rt_->CreateBitmapFromWicBitmap(sl.info.bitmap.Get(), nullptr, sl.bitmap.Put());
    if (FAILED(bhr)) {
        LOG(L"M%d: cannot create GPU bitmap %ux%u for '%ls' (0x%08lX) - skipped", cfg_.id, sl.info.width,
            sl.info.height, sl.info.fileName.c_str(), static_cast<unsigned long>(bhr));
        return false;
    }
    if (sl.info.background)
        rt_->CreateBitmapFromWicBitmap(sl.info.background.Get(), nullptr, sl.background.Put());
    // The pixels now live on the GPU - free the system memory copy.
    sl.info.bitmap.Reset();
    sl.info.background.Reset();

    const uint64_t stream = static_cast<uint64_t>(cfg_.streamIndex);
    const double duration = displaySec_ + 2.0 * transitionSec_;
    const double inset = 1.0 / std::max<UINT>(1, sl.info.height);

    Rng motionRng(HashCombine(cfg_.seed, 0x4D4F54494F4Eull + stream, static_cast<uint64_t>(slot)));
    sl.plan = PlanMotion(s_, motionRng, sl.info.aspect, static_cast<double>(width_) / height_, sl.info.focus,
                         duration, inset);

    Rng trRng(HashCombine(cfg_.seed, 0x5452414E53ull + stream, static_cast<uint64_t>(slot)));
    sl.transition = ChooseTransition(trRng);
    sl.direction  = trRng.Int(4);
    sl.irisX      = static_cast<float>(trRng.Range(0.3, 0.7));
    sl.irisY      = static_cast<float>(trRng.Range(0.3, 0.7));

    sl.tStart = now;
    sl.valid = true;
    return true;
}

void Renderer::Update(double now) {
    if (playlist_.Count() == 0) return;

    LoadedImage img;
    int64_t slot = 0;
    bool ok = false;
    if (TakeResult(img, slot, ok)) {
        if (ok) {
            ready_ = std::move(img);
            readySlot_ = slot;
            haveReady_ = true;
            errorText_.clear();
        } else if (!cur_.valid) {
            errorText_ = L"None of the pictures could be loaded.";
        } else {
            RequestSlot(slot + 1);   // keep trying with the following pictures
        }
    }

    if (!cur_.valid) {
        if (!requestedFirst_) {
            RequestSlot(resumeSlot_);
            requestedFirst_ = true;
        }
        if (haveReady_) {
            haveReady_ = false;
            if (MakeSlot(cur_, ready_, readySlot_, now)) {
                LOG(L"M%d: showing #%u '%ls' (slot %lld)", cfg_.id, static_cast<unsigned>(cur_.info.listIndex + 1),
                    cur_.info.fileName.c_str(), static_cast<long long>(cur_.slot));
                cur_.first = true;
                InterlockedExchange(&currentIndex_, static_cast<LONG>(cur_.info.listIndex));
                RequestSlot(cur_.slot + 1);
            } else {
                RequestSlot(readySlot_ + 1);
            }
            ready_ = LoadedImage();
        }
        return;
    }

    if (!transitioning_) {
        if (now >= cur_.tStart + transitionSec_ + displaySec_ && haveReady_) {
            haveReady_ = false;
            if (MakeSlot(nxt_, ready_, readySlot_, now)) {
                transitioning_ = true;
                LOG(L"M%d: next #%u '%ls' (slot %lld), transition %ls", cfg_.id,
                    static_cast<unsigned>(nxt_.info.listIndex + 1), nxt_.info.fileName.c_str(),
                    static_cast<long long>(nxt_.slot), kTransitionNames[nxt_.transition]);
            } else {
                RequestSlot(readySlot_ + 1);
            }
            ready_ = LoadedImage();
        } else if (!haveReady_ && now >= cur_.tStart + transitionSec_ + displaySec_ + 2.0 &&
                   lateLoggedSlot_ != cur_.slot && applog::Enabled()) {
            lateLoggedSlot_ = cur_.slot;
            std::wstring file;
            ULONGLONG since = 0;
            if (LoaderBusy(file, since))
                LOG(L"M%d: next picture is late - loader busy with '%ls' for %.1f s", cfg_.id, file.c_str(),
                    (GetTickCount64() - since) / 1000.0);
            else
                LOG(L"M%d: next picture is late - loader idle", cfg_.id);
        }
    } else if (now >= nxt_.tStart + transitionSec_) {
        cur_ = std::move(nxt_);
        nxt_ = Slot();
        cur_.first = false;
        transitioning_ = false;
        InterlockedExchange(&currentIndex_, static_cast<LONG>(cur_.info.listIndex));
        RequestSlot(cur_.slot + 1);
    }
}

// ===========================================================================
// Drawing
// ===========================================================================

void Renderer::Draw(double now) {
    rt_->BeginDraw();
    rt_->SetTransform(kIdentity);
    rt_->Clear(D2D1::ColorF(D2D1::ColorF::Black));

    if (cur_.valid) {
        if (transitioning_) {
            DrawTransition(now);
        } else {
            const float a = cur_.first ? static_cast<float>(SmoothStep((now - cur_.tStart) / transitionSec_)) : 1.0f;
            DrawFrame(cur_, now, a, kIdentity);
        }
    } else if (!errorText_.empty()) {
        DrawMessage(errorText_);
    }
    DrawOverlays(now);
}

void Renderer::DrawBitmapQ(ID2D1Bitmap* bmp, const D2D1_RECT_F& dest, float opacity) {
    if (dc_) {
        static const D2D1_INTERPOLATION_MODE kModes[3] = {
            D2D1_INTERPOLATION_MODE_LINEAR, D2D1_INTERPOLATION_MODE_CUBIC, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC};
        dc_->DrawBitmap(bmp, &dest, opacity, kModes[s_.quality], nullptr, nullptr);
    } else {
        rt_->DrawBitmap(bmp, &dest, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
    }
}

void Renderer::DrawFrame(const Slot& sl, double now, float opacity, const D2D1::Matrix3x2F& extra, float blurSigma) {
    if (opacity <= 0.002f || !sl.bitmap) return;

    const double duration = displaySec_ + 2.0 * transitionSec_;
    const Viewport vp = EvaluateMotion(sl.plan, (now - sl.tStart) / duration);
    const float W = static_cast<float>(width_), H = static_cast<float>(height_);
    const float k = static_cast<float>(W / vp.w);
    const D2D1::Matrix3x2F kenBurns =
        D2D1::Matrix3x2F::Translation(static_cast<float>(-(vp.cx - vp.w * 0.5)), static_cast<float>(-(vp.cy - vp.h * 0.5))) *
        D2D1::Matrix3x2F::Scale(k, k);

    const bool hasBackground = s_.fitMode == FitMode::FitBlur || s_.fitMode == FitMode::FitBlack;
    const bool useBlur = blurSigma > 0.3f && blur_ && dc_;
    // Picture + background must fade as one unit -> use a layer for partial opacity.
    const bool layered = opacity < 0.998f && (hasBackground || useBlur) && layer_;
    const float op = layered ? 1.0f : opacity;

    if (layered) {
        rt_->SetTransform(kIdentity);
        rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                             D2D1::IdentityMatrix(), opacity),
                       layer_.Get());
    }

    if (hasBackground) {
        rt_->SetTransform(extra);
        const D2D1_RECT_F screen = D2D1::RectF(0, 0, W, H);
        if (s_.fitMode == FitMode::FitBlur && sl.background) {
            // Blurred copy of the picture, covering the whole screen, slightly darkened.
            const float A = static_cast<float>(sl.plan.drawAspect), S = W / H;
            float bw, bh;
            if (A > S) { bh = H; bw = H * A; } else { bw = W; bh = W / A; }
            const D2D1_RECT_F r = D2D1::RectF((W - bw) * 0.5f, (H - bh) * 0.5f, (W + bw) * 0.5f, (H + bh) * 0.5f);
            DrawBitmapQ(sl.background.Get(), r, op);
            black_->SetOpacity(0.35f * op);
            rt_->FillRectangle(screen, black_.Get());
        } else {
            black_->SetOpacity(op);
            rt_->FillRectangle(screen, black_.Get());
        }
        black_->SetOpacity(1.0f);
    }

    const D2D1_RECT_F dest = D2D1::RectF(0, 0, static_cast<float>(sl.plan.drawAspect), 1.0f);
    if (useBlur) {
        const D2D1_SIZE_U px = sl.bitmap->GetPixelSize();
        // Sigma is given in screen pixels; convert to bitmap pixels.
        float sigma = blurSigma * static_cast<float>(px.height) / k;
        sigma = Clamp(sigma, 0.0f, 250.0f);
        blur_->SetInput(0, sl.bitmap.Get(), TRUE);
        blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, D2D1_PROPERTY_TYPE_FLOAT,
                        reinterpret_cast<const BYTE*>(&sigma), sizeof(sigma));
        Com<ID2D1Image> out;
        blur_->GetOutput(out.Put());
        dc_->SetTransform(D2D1::Matrix3x2F::Scale(static_cast<float>(sl.plan.drawAspect) / px.width, 1.0f / px.height) *
                          kenBurns * extra);
        dc_->DrawImage(out.Get(), nullptr, nullptr, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_OVER);
        // Do not keep the picture alive after it is gone (a 1x1 placeholder instead of
        // nullptr - some Direct2D implementations do not accept a null input).
        blur_->SetInput(0, blurPlaceholder_.Get(), FALSE);
    } else {
        rt_->SetTransform(kenBurns * extra);
        DrawBitmapQ(sl.bitmap.Get(), dest, op);
    }

    if (layered) rt_->PopLayer();
    rt_->SetTransform(kIdentity);
}

void Renderer::DrawTransition(double now) {
    const float W = static_cast<float>(width_), H = static_cast<float>(height_);
    const double p = Clamp01((now - nxt_.tStart) / transitionSec_);
    const float e = static_cast<float>(SmoothStep(p));

    switch (nxt_.transition) {
        case T_DIPBLACK:
            if (p < 0.5) DrawFrame(cur_, now, 1.0f - static_cast<float>(SmoothStep(p * 2.0)), kIdentity);
            else         DrawFrame(nxt_, now, static_cast<float>(SmoothStep(p * 2.0 - 1.0)), kIdentity);
            break;

        case T_WIPE: {
            // Soft edge travelling across the screen in one of four directions.
            DrawFrame(cur_, now, 1.0f, kIdentity);
            const bool horizontal = nxt_.direction < 2;
            const float L = horizontal ? W : H;
            const float soft = 0.18f * L;
            const float front = -soft + e * (L + soft);
            D2D1_POINT_2F a, b;
            switch (nxt_.direction) {
                case 0:  a = D2D1::Point2F(front, 0);            b = D2D1::Point2F(front + soft, 0);     break;
                case 1:  a = D2D1::Point2F(W - front, 0);        b = D2D1::Point2F(W - front - soft, 0); break;
                case 2:  a = D2D1::Point2F(0, front);            b = D2D1::Point2F(0, front + soft);     break;
                default: a = D2D1::Point2F(0, H - front);        b = D2D1::Point2F(0, H - front - soft); break;
            }
            wipeBrush_->SetStartPoint(a);
            wipeBrush_->SetEndPoint(b);
            rt_->SetTransform(kIdentity);
            rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                 D2D1::IdentityMatrix(), 1.0f, wipeBrush_.Get()),
                           layer_.Get());
            DrawFrame(nxt_, now, 1.0f, kIdentity);
            rt_->PopLayer();
            break;
        }

        case T_PUSH: {
            // New picture pushes the old one off the screen.
            const float t = static_cast<float>(SmootherStep(p));
            static const float kDir[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            const float dx = kDir[nxt_.direction][0], dy = kDir[nxt_.direction][1];
            DrawFrame(cur_, now, 1.0f, D2D1::Matrix3x2F::Translation(dx * t * W, dy * t * H));
            DrawFrame(nxt_, now, 1.0f, D2D1::Matrix3x2F::Translation(-dx * (1 - t) * W, -dy * (1 - t) * H));
            break;
        }

        case T_ZOOM: {
            // "Zoom through": old picture flies towards the viewer, new one settles in.
            const D2D1_POINT_2F c = D2D1::Point2F(W * 0.5f, H * 0.5f);
            DrawFrame(cur_, now, 1.0f, D2D1::Matrix3x2F::Scale(1.0f + 0.35f * e, 1.0f + 0.35f * e, c));
            DrawFrame(nxt_, now, e, D2D1::Matrix3x2F::Scale(1.25f - 0.25f * e, 1.25f - 0.25f * e, c));
            break;
        }

        case T_BLUR: {
            const float sigma = 0.018f * H;
            DrawFrame(cur_, now, 1.0f, kIdentity, sigma * e);
            DrawFrame(nxt_, now, e, kIdentity, sigma * (1.0f - e));
            break;
        }

        case T_IRIS: {
            // Soft circle opening from a point near the center.
            DrawFrame(cur_, now, 1.0f, kIdentity);
            const float cx = nxt_.irisX * W, cy = nxt_.irisY * H;
            const float dx = std::max(cx, W - cx), dy = std::max(cy, H - cy);
            const float maxR = std::sqrt(dx * dx + dy * dy);
            const float r = std::max(1.0f, e * maxR / 0.80f);
            irisBrush_->SetCenter(D2D1::Point2F(cx, cy));
            irisBrush_->SetGradientOriginOffset(D2D1::Point2F(0, 0));
            irisBrush_->SetRadiusX(r);
            irisBrush_->SetRadiusY(r);
            rt_->SetTransform(kIdentity);
            rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                 D2D1::IdentityMatrix(), 1.0f, irisBrush_.Get()),
                           layer_.Get());
            DrawFrame(nxt_, now, 1.0f, kIdentity);
            rt_->PopLayer();
            break;
        }

        case T_BLINDS: {
            // Venetian blinds, opening one after another.
            DrawFrame(cur_, now, 1.0f, kIdentity);
            const int n = 10;
            const bool vertical = (nxt_.direction & 1) == 0;
            const float L = vertical ? W : H, stripe = L / n;
            Com<ID2D1Geometry> rects[n];
            ID2D1Geometry* raw[n];
            int count = 0;
            for (int i = 0; i < n; ++i) {
                const float pi = static_cast<float>(SmoothStep(p * 1.4 - 0.4 * i / (n - 1)));
                if (pi <= 0.0f) continue;
                const float a0 = i * stripe, a1 = a0 + pi * stripe + 0.5f;
                const D2D1_RECT_F rc = vertical ? D2D1::RectF(a0, 0, a1, H) : D2D1::RectF(0, a0, W, a1);
                Com<ID2D1RectangleGeometry> g;
                if (SUCCEEDED(factory_->CreateRectangleGeometry(rc, g.Put()))) {
                    g.As(rects[count]);
                    raw[count] = rects[count].Get();
                    ++count;
                }
            }
            if (count > 0) {
                Com<ID2D1GeometryGroup> group;
                if (SUCCEEDED(factory_->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw, count, group.Put()))) {
                    rt_->SetTransform(kIdentity);
                    rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), group.Get(), D2D1_ANTIALIAS_MODE_ALIASED),
                                   layer_.Get());
                    DrawFrame(nxt_, now, 1.0f, kIdentity);
                    rt_->PopLayer();
                }
            }
            break;
        }

        case T_CROSSFADE:
        default:
            DrawFrame(cur_, now, 1.0f, kIdentity);
            DrawFrame(nxt_, now, e, kIdentity);
            break;
    }
}

float Renderer::DrawTextBlock(const std::wstring& text, IDWriteTextFormat* fmt, float x, float y, float maxW,
                              bool alignRight, float alpha, bool measureOnly) {
    if (text.empty() || !fmt || !dwrite_) return 0.0f;
    Com<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt, maxW, 10000.0f,
                                         layout.Put())))
        return 0.0f;
    layout->SetTextAlignment(alignRight ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    if (!measureOnly && alpha > 0.01f) {
        const float off = std::max(1.0f, fmt->GetFontSize() * 0.05f);
        black_->SetOpacity(0.55f * alpha);
        rt_->DrawTextLayout(D2D1::Point2F(x + off, y + off), layout.Get(), black_.Get());
        white_->SetOpacity(0.95f * alpha);
        rt_->DrawTextLayout(D2D1::Point2F(x, y), layout.Get(), white_.Get());
        black_->SetOpacity(1.0f);
        white_->SetOpacity(1.0f);
    }
    return m.height;
}

void Renderer::DrawOverlays(double now) {
    if (!cfg_.overlays) return;
    const bool clock = s_.showClock || s_.showDate;
    const bool info = s_.showFileName || s_.showDateTaken || s_.showCounter;
    if (!clock && !info) return;

    SYSTEMTIME st;
    GetLocalTime(&st);
    if (st.wSecond != lastSecond_) {
        lastSecond_ = st.wSecond;
        wchar_t buf[128];
        if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, buf, 128)) timeText_ = buf;
        if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, buf, 128, nullptr)) dateText_ = buf;
    }

    rt_->SetTransform(kIdentity);
    const RECT& o = cfg_.overlayRect;
    const float hs = static_cast<float>(o.bottom - o.top), ws = static_cast<float>(o.right - o.left);
    const float margin = hs * 0.035f, gap = hs * 0.025f, maxW = ws * 0.6f;
    const bool right  = s_.overlayCorner == OverlayCorner::BottomRight || s_.overlayCorner == OverlayCorner::TopRight;
    const bool bottom = s_.overlayCorner == OverlayCorner::BottomRight || s_.overlayCorner == OverlayCorner::BottomLeft;
    const float x = right ? o.right - margin - maxW : o.left + margin;

    auto clockBlock = [&](float y, bool measure) {
        float h = 0;
        if (s_.showClock) h += DrawTextBlock(timeText_, fmtTime_.Get(), x, y + h, maxW, right, 1.0f, measure);
        if (s_.showDate)  h += DrawTextBlock(dateText_, fmtDate_.Get(), x, y + h, maxW, right, 1.0f, measure);
        return h;
    };
    auto infoBlock = [&](const Slot& sl, float y, float alpha, bool measure) {
        float h = 0;
        if (s_.showFileName) h += DrawTextBlock(sl.info.fileName, fmtInfo_.Get(), x, y + h, maxW, right, alpha, measure);
        if (s_.showDateTaken) h += DrawTextBlock(sl.info.dateTaken, fmtInfo_.Get(), x, y + h, maxW, right, alpha, measure);
        if (s_.showCounter) {
            wchar_t buf[64];
            swprintf(buf, 64, L"%u / %u", static_cast<unsigned>(sl.info.listIndex + 1), static_cast<unsigned>(playlist_.Count()));
            h += DrawTextBlock(buf, fmtInfo_.Get(), x, y + h, maxW, right, alpha, measure);
        }
        return h;
    };

    // Picture info fades together with the pictures.
    const Slot* slots[2] = {nullptr, nullptr};
    float alphas[2] = {0, 0};
    if (cur_.valid) {
        if (transitioning_) {
            // Old info fades out in the first half, new info fades in during the second half
            // (avoids two overlapping, unreadable texts).
            const double p = Clamp01((now - nxt_.tStart) / transitionSec_);
            slots[0] = &cur_; alphas[0] = 1.0f - static_cast<float>(SmoothStep(p * 2.0));
            slots[1] = &nxt_; alphas[1] = static_cast<float>(SmoothStep(p * 2.0 - 1.0));
        } else {
            slots[0] = &cur_;
            alphas[0] = cur_.first ? static_cast<float>(SmoothStep((now - cur_.tStart) / transitionSec_)) : 1.0f;
        }
    }

    const float hc = clock ? clockBlock(0, true) : 0.0f;
    if (bottom) {
        const float yc = o.bottom - margin - hc;
        if (clock) clockBlock(yc, false);
        const float base = clock ? yc - gap : o.bottom - margin;
        for (int i = 0; i < 2; ++i)
            if (info && slots[i]) {
                const float hi = infoBlock(*slots[i], 0, alphas[i], true);
                infoBlock(*slots[i], base - hi, alphas[i], false);
            }
    } else {
        const float yc = o.top + margin;
        if (clock) clockBlock(yc, false);
        const float base = clock ? yc + hc + gap : yc;
        for (int i = 0; i < 2; ++i)
            if (info && slots[i]) infoBlock(*slots[i], base, alphas[i], false);
    }
}

void Renderer::DrawMessage(const std::wstring& text) {
    if (!fmtMsg_ || !dwrite_) return;
    rt_->SetTransform(kIdentity);
    const float W = static_cast<float>(width_), H = static_cast<float>(height_);
    Com<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmtMsg_.Get(), W * 0.8f, H,
                                         layout.Put())))
        return;
    white_->SetOpacity(0.85f);
    rt_->DrawTextLayout(D2D1::Point2F(W * 0.1f, 0), layout.Get(), white_.Get());
    white_->SetOpacity(1.0f);
}
