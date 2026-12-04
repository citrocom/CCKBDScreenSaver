# SPDX-License-Identifier: GPL-3.0-or-later
# CCKBDScreenSaver - Ken Burns slideshow screen saver
# Copyright (c) 2026 Markus Debus, CITRO Computer
#
# Generates synthetic test pictures with different aspect ratios, EXIF data and a "detail" area.
# Usage: python3 make_testimages.py <output folder>      (requires Pillow)
import sys, random, math
from PIL import Image, ImageDraw, ImageFilter
out = sys.argv[1]
random.seed(7)

def scene(w, h, hue, label, detail_at):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    top = [(60,110,190),(200,120,60),(90,60,140),(40,140,120),(150,60,60)][hue]
    bot = [(180,215,240),(250,210,150),(220,180,230),(170,230,200),(240,190,170)][hue]
    for y in range(h):
        t = y/h
        d.line([(0,y),(w,y)], fill=tuple(int(top[i]+(bot[i]-top[i])*t) for i in range(3)))
    # hills
    for k in range(3):
        base = h*(0.55+0.12*k)
        pts=[(0,h)]
        for x in range(0,w+40,40):
            pts.append((x, base + math.sin(x/(w/6)+k*2)*h*0.05))
        pts.append((w,h))
        c = tuple(max(0,int(v*(0.35+0.15*k))) for v in top)
        d.polygon(pts, fill=c)
    # detailed area (checker + text) where the "interesting" thing is
    cx, cy = int(w*detail_at[0]), int(h*detail_at[1]); r = int(min(w,h)*0.12)
    for i in range(-r, r, max(4,r//8)):
        for j in range(-r, r, max(4,r//8)):
            if (i//max(4,r//8)+j//max(4,r//8))%2==0 and i*i+j*j<r*r:
                d.rectangle([cx+i,cy+j,cx+i+max(4,r//8),cy+j+max(4,r//8)], fill=(250,250,250))
    d.ellipse([cx-r,cy-r,cx+r,cy+r], outline=(255,255,0), width=max(2,r//15))
    # big label
    d.text((w*0.05, h*0.05), label, fill=(255,255,255))
    return img

imgs = [
  ("01_landscape_4x3.jpg", 2400, 1800, 0, (0.70,0.35)),
  ("02_wide_16x9.jpg",     3200, 1800, 1, (0.25,0.60)),
  ("03_portrait_3x4.jpg",  1500, 2000, 2, (0.50,0.25)),
  ("04_panorama_3x1.jpg",  4500, 1500, 3, (0.80,0.50)),
  ("05_square.png",        1600, 1600, 4, (0.40,0.40)),
]
for name,w,h,hue,da in imgs:
    im = scene(w,h,hue,name,da)
    if name.endswith(".png"):
        im.save(f"{out}/{name}")
    else:
        exif = Image.Exif()
        exif[0x0132] = "2019:08:12 14:33:05"           # DateTime
        ifd = exif.get_ifd(0x8769)
        ifd[0x9003] = "2019:08:12 14:33:05"            # DateTimeOriginal
        im.save(f"{out}/{name}", quality=88, exif=exif)

# Portrait stored rotated with EXIF orientation 6 (must be displayed upright)
im = scene(1500, 2000, 0, "06_exif_rotated", (0.5,0.3)).rotate(90, expand=True)  # stored sideways
exif = Image.Exif(); exif[0x0112] = 6
ifd = exif.get_ifd(0x8769); ifd[0x9003] = "2021:05:01 09:15:00"
im.save(f"{out}/06_exif_rotated.jpg", quality=88, exif=exif)

# Broken file that must be skipped
open(f"{out}/07_broken.jpg","wb").write(b"\xff\xd8\xff\xe0garbage-not-a-jpeg")
print("ok")
