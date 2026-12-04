// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "motion.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

double ClampCenter(double c, double size, double lo, double hi) {
    if (size >= hi - lo) return (lo + hi) * 0.5;
    return Clamp(c, lo + size * 0.5, hi - size * 0.5);
}

// Picks a focus point, weighted by detail score (deterministic via rng).
bool PickFocus(Rng& rng, const std::vector<FocusPoint>& focus, double& fx, double& fy) {
    if (focus.empty()) return false;
    double total = 0;
    for (const auto& f : focus) total += f.score * f.score;
    if (total <= 0) return false;
    double r = rng.Uniform() * total;
    for (const auto& f : focus) {
        r -= f.score * f.score;
        if (r <= 0) { fx = f.x; fy = f.y; return true; }
    }
    fx = focus.back().x;
    fy = focus.back().y;
    return true;
}

}  // namespace

MotionPlan PlanMotion(const Settings& s, Rng& rng, double imageAspect, double screenAspect,
                      const std::vector<FocusPoint>& focus, double duration, double edgeInset) {
    MotionPlan p;
    const double S = screenAspect > 0 ? screenAspect : 16.0 / 9.0;
    const double A = (s.fitMode == FitMode::Stretch) ? S : (imageAspect > 0 ? imageAspect : S);
    p.drawAspect = A;
    p.smooth = s.smoothMotion;

    // Region the viewport may move in.
    if (s.fitMode == FitMode::Fill || s.fitMode == FitMode::Stretch) {
        const double in = Clamp(edgeInset, 0.0, 0.01);
        p.region = { in, in, A - in, 1.0 - in };
    } else {
        // Smallest rectangle with screen aspect that contains the whole picture.
        double fw, fh;
        if (A > S) { fw = A; fh = A / S; } else { fh = 1.0; fw = S; }
        p.region = { A * 0.5 - fw * 0.5, 0.5 - fh * 0.5, A * 0.5 + fw * 0.5, 0.5 + fh * 0.5 };
    }

    // Largest viewport (screen aspect) that fits into the region = zoom 1.
    const RectD& R = p.region;
    if (R.Width() / R.Height() > S) { p.maxH = R.Height(); p.maxW = p.maxH * S; }
    else                            { p.maxW = R.Width();  p.maxH = p.maxW / S; }

    // Point of interest in picture units.
    double fx, fy;
    if (!(s.detailFocus && PickFocus(rng, focus, fx, fy))) {
        fx = rng.Range(0.3, 0.7);
        fy = rng.Range(0.3, 0.7);
    }
    if (s.verticalBias) fy = Lerp(fy, 0.3, 0.6);  // faces in portraits are usually in the upper third
    fx *= A;

    // ---- "Always pan across the entire picture": travel from one end to the other.
    const double slackX = R.Width() - p.maxW;
    const double slackY = R.Height() - p.maxH;
    if (s.alwaysPanEntire && std::max(slackX / p.maxW, slackY / p.maxH) > 0.06) {
        const double z0 = 0.0, z1 = std::log(1.04);
        const bool zoomIn = rng.Chance(0.5);
        p.start.logZoom = zoomIn ? z0 : z1;
        p.end.logZoom   = zoomIn ? z1 : z0;
        const double wMax = p.maxW, hMax = p.maxH;
        if (slackX / p.maxW >= slackY / p.maxH) {
            const double c0 = R.l + wMax * 0.5, c1 = R.r - wMax * 0.5;
            const bool forward = rng.Chance(0.5);
            p.start.cx = forward ? c0 : c1;
            p.end.cx   = forward ? c1 : c0;
            p.start.cy = p.end.cy = ClampCenter(fy, hMax, R.t, R.b);
        } else {
            const double c0 = R.t + hMax * 0.5, c1 = R.b - hMax * 0.5;
            // With vertical bias the motion ends at the top (where faces usually are).
            const bool downwards = s.verticalBias ? false : rng.Chance(0.5);
            p.start.cy = downwards ? c0 : c1;
            p.end.cy   = downwards ? c1 : c0;
            p.start.cx = p.end.cx = ClampCenter(fx, wMax, R.l, R.r);
        }
        return p;
    }

    // ---- Normal Ken Burns motion: zoom towards / away from the focus point plus a pan.
    const double logMax   = std::log(s.MaxZoomFactor());
    const double logZoom  = std::min(logMax, s.ZoomRatePerSecond() * duration) * rng.Range(0.75, 1.0);
    const double panLimit = s.PanRatePerSecond() * duration * p.maxW;

    ViewKey tight, wide;
    tight.logZoom = logZoom;
    wide.logZoom  = 0.0;

    const double tw = p.maxW / std::exp(logZoom), th = p.maxH / std::exp(logZoom);
    tight.cx = ClampCenter(fx, tw, R.l, R.r);
    tight.cy = ClampCenter(fy, th, R.t, R.b);

    const double angle = rng.Range(0.0, 2.0 * kPi);
    const double dist  = panLimit * rng.Range(0.4, 1.0);
    double wx = Lerp(R.CenterX(), fx, 0.35) + std::cos(angle) * dist;
    double wy = Lerp(R.CenterY(), fy, 0.35) + std::sin(angle) * dist;
    wx = ClampCenter(wx, p.maxW, R.l, R.r);
    wy = ClampCenter(wy, p.maxH, R.t, R.b);

    // Respect the maximum pan speed.
    const double dx = wx - tight.cx, dy = wy - tight.cy;
    const double d = std::sqrt(dx * dx + dy * dy);
    if (d > panLimit && d > 0) {
        wx = tight.cx + dx * (panLimit / d);
        wy = tight.cy + dy * (panLimit / d);
        wx = ClampCenter(wx, p.maxW, R.l, R.r);
        wy = ClampCenter(wy, p.maxH, R.t, R.b);
    }
    wide.cx = wx;
    wide.cy = wy;

    if (rng.Chance(0.5)) { p.start = wide;  p.end = tight; }   // zoom in
    else                 { p.start = tight; p.end = wide;  }   // zoom out
    return p;
}

Viewport EvaluateMotion(const MotionPlan& p, double u) {
    // Normally u stays within 0..1 (the next picture has replaced this one at u = 1).
    // If the next picture is late (slow drive, huge file), the motion does not
    // freeze but swings smoothly back and forth along its path until it arrives.
    if (u > 1.0) u = 0.5 + 0.5 * std::cos(3.14159265358979323846 * (u - 1.0));
    const double t = p.smooth ? SmoothStep(u) : Clamp(u, 0.0, 1.0);
    const double z = std::exp(Lerp(p.start.logZoom, p.end.logZoom, t));
    Viewport v;
    v.w = p.maxW / z;
    v.h = p.maxH / z;
    v.cx = ClampCenter(Lerp(p.start.cx, p.end.cx, t), v.w, p.region.l, p.region.r);
    v.cy = ClampCenter(Lerp(p.start.cy, p.end.cy, t), v.h, p.region.t, p.region.b);
    return v;
}
