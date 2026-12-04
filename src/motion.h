// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Ken Burns motion planning.
//
// Coordinate system ("picture units"): the picture is drawn into the rectangle
// [0, A] x [0, 1], where A is the drawn aspect ratio (width / height). A
// viewport is a rectangle in these units with the aspect ratio of the screen.
// The visible part of the picture is the viewport, scaled to fill the screen.
//
// A motion plan consists of two key viewports (start and end). In between,
// the zoom is interpolated logarithmically (constant perceived zoom speed)
// and the center linearly.

#pragma once

#include <vector>
#include "common.h"
#include "settings.h"

struct FocusPoint {
    float x = 0.5f;      // normalized 0..1 (display orientation)
    float y = 0.5f;
    float score = 0.0f;  // relative detail score, best = 1
};

struct RectD {
    double l = 0, t = 0, r = 0, b = 0;
    double Width() const { return r - l; }
    double Height() const { return b - t; }
    double CenterX() const { return (l + r) * 0.5; }
    double CenterY() const { return (t + b) * 0.5; }
};

struct ViewKey {
    double cx = 0, cy = 0;
    double logZoom = 0;  // log of zoom factor, 0 = whole region
};

struct Viewport {
    double cx = 0, cy = 0, w = 1, h = 1;
};

struct MotionPlan {
    double  drawAspect = 1.0;  // A: picture is drawn into [0,A] x [0,1]
    RectD   region;            // the viewport always stays inside this area
    double  maxW = 1, maxH = 1;// viewport size at zoom 1
    ViewKey start, end;
    bool    smooth = false;    // ease in / ease out
};

// Plans the motion for one picture.
//  imageAspect   width/height of the picture (after EXIF rotation)
//  screenAspect  width/height of the render area
//  duration      seconds the picture is visible (incl. both transitions)
//  edgeInset     inset in picture units that keeps texture filtering away from the picture border
MotionPlan PlanMotion(const Settings& s, Rng& rng, double imageAspect, double screenAspect,
                      const std::vector<FocusPoint>& focus, double duration, double edgeInset);

// u = 0 at the start of the fade-in, 1 at the end of the fade-out.
Viewport EvaluateMotion(const MotionPlan& plan, double u);
