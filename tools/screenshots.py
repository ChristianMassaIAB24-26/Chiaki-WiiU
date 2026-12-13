#!/usr/bin/env python3
"""Puts some of the pictures left by test/run.sh together into docs/images/menus.png (for the README).

Needs Pillow.   usage: tools/screenshots.py [name of a shot...]
"""
import pathlib
import sys
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHOTS = ROOT / "build/test/shots"
NAMES = sys.argv[1:] or ["02_encontrada", "06_pin_escrito", "26_varias", "21_opciones"]
W, H, GAP = 800, 450, 12

rows = (len(NAMES) + 1) // 2
out = Image.new("RGB", (2 * W + 3 * GAP, rows * (H + GAP) + GAP), (232, 236, 241))
for i, name in enumerate(NAMES):
    shot = next(p for p in sorted(SHOTS.glob(name + "*.ppm")) if "gamepad" not in p.name)
    out.paste(Image.open(shot).resize((W, H), Image.LANCZOS), (GAP + i % 2 * (W + GAP), GAP + i // 2 * (H + GAP)))
target = ROOT / "docs/images/menus.png"
target.parent.mkdir(parents=True, exist_ok=True)
out.save(target, optimize=True)
print(target.relative_to(ROOT), out.size)
