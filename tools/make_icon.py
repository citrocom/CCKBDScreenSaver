# SPDX-License-Identifier: GPL-3.0-or-later
# CCKBDScreenSaver - Ken Burns slideshow screen saver
# Copyright (c) 2026 Markus Debus, CITRO Computer
#
# Generates res/app.ico: a small landscape photo with an orange
# "Ken Burns" viewport frame and a motion arrow.
# Usage: python3 make_icon.py <output.ico>      (requires Pillow)

import sys
from PIL import Image, ImageDraw


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def draw_icon(size):
    s = size * 4                      # supersampling
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # Background tile
    d.rounded_rectangle([0, 0, s - 1, s - 1], radius=int(s * 0.18), fill=(30, 36, 48, 255))

    # Photo area with sky gradient
    px0, py0, px1, py1 = int(s * 0.12), int(s * 0.20), int(s * 0.88), int(s * 0.80)
    sky_top, sky_bottom = (70, 130, 200), (170, 210, 240)
    for y in range(py0, py1):
        t = (y - py0) / max(1, py1 - py0)
        d.line([(px0, y), (px1, y)], fill=lerp(sky_top, sky_bottom, t) + (255,))

    # Sun
    r = int(s * 0.07)
    cx, cy = int(s * 0.70), int(s * 0.35)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 214, 90, 255))

    # Mountains
    w, h = px1 - px0, py1 - py0
    d.polygon([(px0, py1), (px0 + w * 0.30, py0 + h * 0.38), (px0 + w * 0.55, py1)], fill=(60, 90, 80, 255))
    d.polygon([(px0 + w * 0.30, py1), (px0 + w * 0.65, py0 + h * 0.48), (px1, py0 + h * 0.80), (px1, py1)],
              fill=(40, 70, 60, 255))
    d.rectangle([px0, py0, px1, py1], outline=(240, 240, 240, 255), width=max(2, int(s * 0.02)))

    # Ken Burns viewport: orange corner brackets
    orange = (255, 140, 30, 255)
    vx0, vy0, vx1, vy1 = int(s * 0.30), int(s * 0.32), int(s * 0.78), int(s * 0.68)
    lw = max(3, int(s * 0.035))
    L = int(s * 0.10)
    for (x, y, dx, dy) in [(vx0, vy0, 1, 1), (vx1, vy0, -1, 1), (vx0, vy1, 1, -1), (vx1, vy1, -1, -1)]:
        d.line([(x, y), (x + dx * L, y)], fill=orange, width=lw)
        d.line([(x, y), (x, y + dy * L)], fill=orange, width=lw)

    # Motion arrow (zoom in towards the viewport)
    ax0, ay0, ax1, ay1 = int(s * 0.16), int(s * 0.86), int(s * 0.36), int(s * 0.72)
    d.line([(ax0, ay0), (ax1, ay1)], fill=orange, width=lw)
    d.polygon([(ax1 + int(s * 0.03), ay1 - int(s * 0.02)), (ax1 - int(s * 0.07), ay1 - int(s * 0.01)),
               (ax1 - int(s * 0.01), ay1 + int(s * 0.07))], fill=orange)

    return img.resize((size, size), Image.LANCZOS)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "app.ico"
    sizes = [16, 24, 32, 48, 64, 128, 256]
    images = [draw_icon(sz) for sz in sizes]
    images[-1].save(out, format="ICO", sizes=[(sz, sz) for sz in sizes], append_images=images[:-1])


if __name__ == "__main__":
    main()
