// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "imageloader.h"
#include <propidl.h>
#include <shlwapi.h>
#include <cstdio>

namespace {

// Maximum number of pixels of a decoded picture (~96 MB at 32 bpp). Two pictures per
// monitor are on the GPU at the same time, so this keeps the video memory usage moderate
// even with several 4K monitors and integrated graphics.
constexpr double kMaxPixels = 24.0e6;

WICBitmapTransformOptions OrientationToTransform(int orientation) {
    switch (orientation) {
        case 2: return WICBitmapTransformFlipHorizontal;
        case 3: return WICBitmapTransformRotate180;
        case 4: return WICBitmapTransformFlipVertical;
        case 5: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
        case 6: return WICBitmapTransformRotate90;
        case 7: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
        case 8: return WICBitmapTransformRotate270;
        default: return WICBitmapTransformRotate0;
    }
}

// EXIF date "YYYY:MM:DD HH:MM:SS" -> localized short date + time.
std::wstring FormatExifDate(const char* s) {
    if (!s) return {};
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    if (sscanf(s, "%d:%d:%d %d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 3) return {};
    if (y < 1900 || y > 2200 || mo < 1 || mo > 12 || d < 1 || d > 31) return {};
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(y); st.wMonth = static_cast<WORD>(mo); st.wDay = static_cast<WORD>(d);
    st.wHour = static_cast<WORD>(Clamp(h, 0, 23)); st.wMinute = static_cast<WORD>(Clamp(mi, 0, 59));
    st.wSecond = static_cast<WORD>(Clamp(se, 0, 59));
    wchar_t date[128] = L"", time[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, date, 128, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, time, 64);
    std::wstring r = date;
    if (h || mi || se) { r += L"  "; r += time; }
    return r;
}

void ReadMetadata(IWICBitmapFrameDecode* frame, int& orientation, std::wstring& dateTaken) {
    Com<IWICMetadataQueryReader> qr;
    if (FAILED(frame->GetMetadataQueryReader(qr.Put()))) return;

    PROPVARIANT v;
    PropVariantInit(&v);
    if (SUCCEEDED(qr->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2)
        orientation = v.uiVal;
    PropVariantClear(&v);

    static const wchar_t* const kDateQueries[] = {
        L"/app1/ifd/exif/{ushort=36867}",  // DateTimeOriginal
        L"/app1/ifd/exif/{ushort=36868}",  // DateTimeDigitized
        L"/app1/ifd/{ushort=306}",         // DateTime
    };
    for (const wchar_t* q : kDateQueries) {
        if (SUCCEEDED(qr->GetMetadataByName(q, &v)) && v.vt == VT_LPSTR) dateTaken = FormatExifDate(v.pszVal);
        PropVariantClear(&v);
        if (!dateTaken.empty()) break;
    }
}

// Separable box blur on a premultiplied BGRA buffer (in place, clamped edges).
void BoxBlur(std::vector<BYTE>& px, UINT w, UINT h, int radius, int passes) {
    std::vector<BYTE> tmp(px.size());
    auto pass = [&](const std::vector<BYTE>& src, std::vector<BYTE>& dst, bool horizontal) {
        const int len = horizontal ? static_cast<int>(w) : static_cast<int>(h);
        const int lines = horizontal ? static_cast<int>(h) : static_cast<int>(w);
        const int div = radius * 2 + 1;
        for (int line = 0; line < lines; ++line) {
            auto at = [&](int i) -> size_t {
                i = Clamp(i, 0, len - 1);
                return horizontal ? (static_cast<size_t>(line) * w + i) * 4 : (static_cast<size_t>(i) * w + line) * 4;
            };
            int sum[4] = {0, 0, 0, 0};
            for (int i = -radius; i <= radius; ++i)
                for (int c = 0; c < 4; ++c) sum[c] += src[at(i) + c];
            for (int i = 0; i < len; ++i) {
                const size_t o = at(i);
                for (int c = 0; c < 4; ++c) dst[o + c] = static_cast<BYTE>(sum[c] / div);
                const size_t add = at(i + radius + 1), rem = at(i - radius);
                for (int c = 0; c < 4; ++c) sum[c] += src[add + c] - src[rem + c];
            }
        }
    };
    for (int p = 0; p < passes; ++p) {
        pass(px, tmp, true);
        pass(tmp, px, false);
    }
}

// Finds up to four areas with many details (high local gradient energy).
// Weighted slightly towards the center, borders are ignored.
std::vector<FocusPoint> ComputeFocus(const std::vector<BYTE>& px, UINT w, UINT h) {
    std::vector<FocusPoint> result;
    if (w < 8 || h < 8) return result;

    std::vector<float> lum(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < lum.size(); ++i)
        lum[i] = 0.114f * px[i * 4] + 0.587f * px[i * 4 + 1] + 0.299f * px[i * 4 + 2];

    // Sobel gradient magnitude
    std::vector<double> integral(static_cast<size_t>(w + 1) * (h + 1), 0.0);
    double totalMag = 0;
    for (UINT y = 0; y < h; ++y) {
        double row = 0;
        for (UINT x = 0; x < w; ++x) {
            double m = 0;
            if (x > 0 && y > 0 && x + 1 < w && y + 1 < h) {
                auto L = [&](UINT xx, UINT yy) { return lum[static_cast<size_t>(yy) * w + xx]; };
                const double gx = (L(x + 1, y - 1) + 2 * L(x + 1, y) + L(x + 1, y + 1)) -
                                  (L(x - 1, y - 1) + 2 * L(x - 1, y) + L(x - 1, y + 1));
                const double gy = (L(x - 1, y + 1) + 2 * L(x, y + 1) + L(x + 1, y + 1)) -
                                  (L(x - 1, y - 1) + 2 * L(x, y - 1) + L(x + 1, y - 1));
                m = std::sqrt(gx * gx + gy * gy);
            }
            totalMag += m;
            row += m;
            integral[static_cast<size_t>(y + 1) * (w + 1) + (x + 1)] = integral[static_cast<size_t>(y) * (w + 1) + (x + 1)] + row;
        }
    }
    if (totalMag / (static_cast<double>(w) * h) < 4.0) return result;  // flat picture, no useful focus

    const int r = std::max(2, static_cast<int>(std::lround(std::max(w, h) * 0.08)));
    auto boxSum = [&](int x0, int y0, int x1, int y1) {
        x0 = Clamp(x0, 0, static_cast<int>(w)); x1 = Clamp(x1, 0, static_cast<int>(w));
        y0 = Clamp(y0, 0, static_cast<int>(h)); y1 = Clamp(y1, 0, static_cast<int>(h));
        auto I = [&](int x, int y) { return integral[static_cast<size_t>(y) * (w + 1) + x]; };
        return I(x1, y1) - I(x0, y1) - I(x1, y0) + I(x0, y0);
    };

    std::vector<double> score(static_cast<size_t>(w) * h, -1.0);
    const int margin = r;
    for (int y = margin; y < static_cast<int>(h) - margin; ++y) {
        for (int x = margin; x < static_cast<int>(w) - margin; ++x) {
            const double e = boxSum(x - r, y - r, x + r + 1, y + r + 1);
            const double dx = (x + 0.5) / w - 0.5, dy = (y + 0.5) / h - 0.5;
            const double prior = 0.55 + 0.45 * std::exp(-(dx * dx + dy * dy) / (2.0 * 0.28 * 0.28));
            score[static_cast<size_t>(y) * w + x] = e * prior;
        }
    }

    double best = 0;
    for (int n = 0; n < 4; ++n) {
        size_t bi = 0;
        double bv = -1;
        for (size_t i = 0; i < score.size(); ++i)
            if (score[i] > bv) { bv = score[i]; bi = i; }
        if (bv <= 0) break;
        if (n == 0) best = bv;
        else if (bv < best * 0.45) break;

        const int bx = static_cast<int>(bi % w), by = static_cast<int>(bi / w);
        FocusPoint f;
        f.x = static_cast<float>((bx + 0.5) / w);
        f.y = static_cast<float>((by + 0.5) / h);
        f.score = static_cast<float>(bv / best);
        result.push_back(f);

        // Non-maximum suppression around the found peak.
        const int sr = static_cast<int>(r * 2.5);
        for (int y = std::max(0, by - sr); y < std::min(static_cast<int>(h), by + sr + 1); ++y)
            for (int x = std::max(0, bx - sr); x < std::min(static_cast<int>(w), bx + sr + 1); ++x)
                score[static_cast<size_t>(y) * w + x] = -1.0;
    }
    return result;
}

}  // namespace

HRESULT LoadPicture(IWICImagingFactory* factory, const std::wstring& path, const LoadParams& prm, LoadedImage& out) {
    out = LoadedImage();
    const ULONGLONG t0 = GetTickCount64();
    HRESULT hr;

    Com<IWICBitmapDecoder> decoder;
    if (FAILED(hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                       WICDecodeMetadataCacheOnDemand, decoder.Put())))
        return hr;
    Com<IWICBitmapFrameDecode> frame;
    if (FAILED(hr = decoder->GetFrame(0, frame.Put()))) return hr;

    UINT w = 0, h = 0;
    if (FAILED(hr = frame->GetSize(&w, &h))) return hr;
    if (w == 0 || h == 0) return WINCODEC_ERR_BADIMAGE;
    out.sourceW = w;
    out.sourceH = h;

    int orientation = 1;
    ReadMetadata(frame.Get(), orientation, out.dateTaken);
    if (orientation < 1 || orientation > 8) orientation = 1;
    const bool swapped = orientation >= 5;

    // Size in display orientation
    const double dw = swapped ? h : w, dh = swapped ? w : h;
    out.aspect = dw / dh;

    // Resolution actually needed on screen (incl. maximum zoom and quality factor).
    const double reqW = prm.screenW * prm.maxZoom * prm.qualityFactor;
    const double reqH = prm.screenH * prm.maxZoom * prm.qualityFactor;
    double scale;
    if (prm.fitMode == FitMode::Fill || prm.fitMode == FitMode::Stretch)
        scale = std::max(reqW / dw, reqH / dh);   // picture must cover the screen
    else
        scale = std::min(reqW / dw, reqH / dh);   // picture must fit into the screen
    scale = std::min(scale, 1.0);                  // never upscale
    const double maxDim = std::max<UINT>(prm.maxDimension, 256);
    scale = std::min(scale, maxDim / std::max(dw, dh));
    if (dw * dh * scale * scale > kMaxPixels) scale = std::sqrt(kMaxPixels / (dw * dh));

    const UINT tw = std::max<UINT>(1, static_cast<UINT>(std::lround(dw * scale)));
    const UINT th = std::max<UINT>(1, static_cast<UINT>(std::lround(dh * scale)));
    const UINT sw = swapped ? th : tw;   // scaler works before rotation
    const UINT sh = swapped ? tw : th;

    Com<IWICBitmapSource> src;
    frame.As(src);
    if (sw != w || sh != h) {
        Com<IWICBitmapScaler> scaler;
        if (FAILED(hr = factory->CreateBitmapScaler(scaler.Put()))) return hr;
        if (FAILED(hr = scaler->Initialize(src.Get(), sw, sh, WICBitmapInterpolationModeFant))) return hr;
        scaler.As(src);
    }
    Com<IWICFormatConverter> conv;
    if (FAILED(hr = factory->CreateFormatConverter(conv.Put()))) return hr;
    if (FAILED(hr = conv->Initialize(src.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        return hr;
    // Decoding happens here (WICBitmapCacheOnLoad): one sequential pass over the file.
    if (FAILED(hr = factory->CreateBitmapFromSource(conv.Get(), WICBitmapCacheOnLoad, out.bitmap.Put()))) return hr;

    // EXIF orientation: rotate the picture that is already decoded in memory.
    // Important: a flip/rotator placed directly on the decoder (or on the scaler) reads
    // the source column by column, which makes the JPEG decoder decompress the whole
    // file again for every line of the result - minutes for a 12 MP photo.
    if (orientation != 1) {
        Com<IWICBitmapFlipRotator> rot;
        Com<IWICBitmap> rotated;
        if (SUCCEEDED(factory->CreateBitmapFlipRotator(rot.Put())) &&
            SUCCEEDED(rot->Initialize(out.bitmap.Get(), OrientationToTransform(orientation))) &&
            SUCCEEDED(factory->CreateBitmapFromSource(rot.Get(), WICBitmapCacheOnLoad, rotated.Put())))
            out.bitmap = rotated;
    }
    out.orientation = orientation;
    out.bitmap->GetSize(&out.width, &out.height);
    if (out.width && out.height) out.aspect = static_cast<double>(out.width) / out.height;

    // Small thumbnail for detail analysis and the blurred background.
    if (prm.wantFocus || prm.wantBackground) {
        constexpr double kThumb = 160.0;
        UINT smW, smH;
        if (out.width >= out.height) { smW = static_cast<UINT>(kThumb); smH = std::max<UINT>(1, static_cast<UINT>(std::lround(kThumb * out.height / out.width))); }
        else                         { smH = static_cast<UINT>(kThumb); smW = std::max<UINT>(1, static_cast<UINT>(std::lround(kThumb * out.width / out.height))); }
        Com<IWICBitmapScaler> sm;
        if (SUCCEEDED(factory->CreateBitmapScaler(sm.Put())) &&
            SUCCEEDED(sm->Initialize(out.bitmap.Get(), smW, smH, WICBitmapInterpolationModeFant))) {
            std::vector<BYTE> px(static_cast<size_t>(smW) * smH * 4);
            if (SUCCEEDED(sm->CopyPixels(nullptr, smW * 4, static_cast<UINT>(px.size()), px.data()))) {
                if (prm.wantFocus) out.focus = ComputeFocus(px, smW, smH);
                if (prm.wantBackground) {
                    BoxBlur(px, smW, smH, 6, 3);
                    factory->CreateBitmapFromMemory(smW, smH, GUID_WICPixelFormat32bppPBGRA, smW * 4,
                                                    static_cast<UINT>(px.size()), px.data(), out.background.Put());
                }
            }
        }
    }

    // File name without folder and extension
    std::wstring name = PathFindFileNameW(path.c_str());
    const size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) name.resize(dot);
    out.fileName = name;
    out.loadMs = static_cast<DWORD>(GetTickCount64() - t0);
    return S_OK;
}
