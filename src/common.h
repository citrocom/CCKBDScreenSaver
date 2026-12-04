// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Small shared helpers: a minimal COM smart pointer, a deterministic random
// number generator and a few math utilities.

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cmath>
#include <algorithm>

// ---------------------------------------------------------------------------
// Com<T> - minimal reference counting smart pointer for COM interfaces.
// (Avoids a dependency on WRL/ATL so the code builds with MinGW and MSVC.)
// ---------------------------------------------------------------------------
template <class T>
class Com {
public:
    Com() = default;
    Com(const Com& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    Com(Com&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~Com() { Reset(); }

    Com& operator=(const Com& o) {
        if (this != &o) {
            if (o.p_) o.p_->AddRef();
            Reset();
            p_ = o.p_;
        }
        return *this;
    }
    Com& operator=(Com&& o) noexcept {
        if (this != &o) {
            Reset();
            p_ = o.p_;
            o.p_ = nullptr;
        }
        return *this;
    }

    // Takes over an already AddRef'ed pointer.
    void Attach(T* p) { Reset(); p_ = p; }
    void Reset() { if (p_) { p_->Release(); p_ = nullptr; } }
    T* Get() const { return p_; }
    T* operator->() const { return p_; }
    T** Put() { Reset(); return &p_; }
    explicit operator bool() const { return p_ != nullptr; }

    template <class U>
    HRESULT As(Com<U>& out) const {
        if (!p_) return E_POINTER;
        return p_->QueryInterface(__uuidof(U), reinterpret_cast<void**>(out.Put()));
    }

private:
    T* p_ = nullptr;
};

// ---------------------------------------------------------------------------
// Deterministic RNG (SplitMix64). Deterministic seeding is important: in the
// "same picture on all monitors" mode every monitor computes picture order,
// motion and transition from the same seed and therefore stays in sync
// without any communication between the render threads.
// ---------------------------------------------------------------------------
inline uint64_t Mix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

inline uint64_t HashCombine(uint64_t a, uint64_t b, uint64_t c = 0) {
    return Mix64(Mix64(Mix64(a) ^ (b + 0x632BE59BD9B4E019ull)) ^ (c + 0x8CB92BA72F3D8DD7ull));
}

class Rng {
public:
    explicit Rng(uint64_t seed) : s_(seed) {}
    uint64_t Next() { s_ += 0x9E3779B97F4A7C15ull; return Mix64(s_); }
    // Uniform double in [0, 1)
    double Uniform() { return (Next() >> 11) * (1.0 / 9007199254740992.0); }
    double Range(double lo, double hi) { return lo + (hi - lo) * Uniform(); }
    // Uniform integer in [0, n)
    int Int(int n) { return n <= 1 ? 0 : static_cast<int>(Next() % static_cast<uint64_t>(n)); }
    bool Chance(double p) { return Uniform() < p; }
private:
    uint64_t s_;
};

// ---------------------------------------------------------------------------
// Math helpers
// ---------------------------------------------------------------------------
template <class T> inline T Clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double Lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double Clamp01(double v) { return Clamp(v, 0.0, 1.0); }
inline double SmoothStep(double t) { t = Clamp01(t); return t * t * (3.0 - 2.0 * t); }
inline double SmootherStep(double t) { t = Clamp01(t); return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

// High resolution clock in seconds.
inline double NowSeconds() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / static_cast<double>(freq.QuadPart);
}
