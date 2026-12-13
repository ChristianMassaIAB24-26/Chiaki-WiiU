#!/usr/bin/env python3
"""Draws the app's icon and start-up pictures (icon.png, splash_tv.png, splash_drc.png) next to this file.

Own design: a screen with a play triangle and the Wi-Fi waves that bring the picture. Needs Pillow.
Layout after GreenU's tools/arte/hacer_arte.py.   usage: make_art.py [font file]
"""
import pathlib
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = pathlib.Path(__file__).resolve().parent
FONT = sys.argv[1] if len(sys.argv) > 1 else "/System/Library/Fonts/HelveticaNeue.ttc"
TOP, BOTTOM = (24, 36, 56), (9, 13, 20)
BLUE, LIGHT, WHITE, GRAY = (59, 142, 234), (120, 184, 255), (242, 245, 247), (147, 162, 180)
SS = 4  # drawn larger and reduced, for smooth edges


def background(w, h):
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / (h - 1)
        d.line([(0, y), (w, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(TOP, BOTTOM)))
    return im


def mark(d, cx, cy, s):
    """The screen, centred on cx, cy; s = its width."""
    w, h = s, s * 0.62
    x0, y0 = cx - w / 2, cy - h / 2 + s * 0.10
    for i, (r, color) in enumerate(((0.16, LIGHT), (0.30, BLUE))):  # waves above the screen
        rr, t = s * r, s * 0.05
        by = y0 - s * 0.02
        d.arc([cx - rr, by - rr, cx + rr, by + rr], 215, 325, fill=color, width=round(t))
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=s * 0.09, fill=BLUE)
    b = s * 0.055
    d.rounded_rectangle([x0 + b, y0 + b, x0 + w - b, y0 + h - b], radius=s * 0.05, fill=(14, 19, 27))
    my, t = y0 + h / 2, s * 0.15
    d.polygon([(cx - t * 0.75, my - t), (cx - t * 0.75, my + t), (cx + t, my)], fill=WHITE)
    d.rounded_rectangle([cx - s * 0.17, y0 + h + s * 0.035, cx + s * 0.17, y0 + h + s * 0.085], radius=s * 0.025, fill=BLUE)


def icon():
    im = background(128 * SS, 128 * SS)
    mark(ImageDraw.Draw(im), 64 * SS, 62 * SS, 92 * SS)
    im.resize((128, 128), Image.LANCZOS).save(HERE / "icon.png")


def splash(name, w, h):
    im = background(w * SS, h * SS)
    d = ImageDraw.Draw(im)
    k = h * SS / 720
    cx = w * SS / 2
    mark(d, cx, 270 * k, 270 * k)
    d.text((cx, 500 * k), "Chiaki", font=ImageFont.truetype(FONT, round(96 * k)), fill=WHITE, anchor="mm")
    d.text((cx, 574 * k), "Juega a tu PlayStation en la Wii U", font=ImageFont.truetype(FONT, round(30 * k)), fill=GRAY, anchor="mm")
    d.rounded_rectangle([cx - 60 * k, 620 * k, cx + 60 * k, 626 * k], radius=3 * k, fill=BLUE)
    im.resize((w, h), Image.LANCZOS).save(HERE / name)


icon()
splash("splash_tv.png", 1280, 720)
splash("splash_drc.png", 854, 480)
