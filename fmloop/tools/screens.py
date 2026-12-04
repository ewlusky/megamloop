#!/usr/bin/env python3
"""The manual's picture of six moments, docs/screens.png, from the picture test's own shots.
usage: tools/screens.py SHOTS_DIR      (sh build.sh check leaves them in out/check/shots)"""
import sys
from pathlib import Path
from PIL import Image

SIX = ["02-count-in", "05-hatched", "09-chords-later", "12-lead-grown", "13-effects", "20-section-waits"]
shots = Path(sys.argv[1])
sheet = Image.new("RGB", (1480, 990), (11, 16, 38))
for i, name in enumerate(SIX):
    im = Image.open(shots / (name + ".ppm")).convert("RGB").resize((480, 480), Image.NEAREST)
    sheet.paste(im, (10 + (i % 3) * 490, 10 + (i // 3) * 490))
out = Path(__file__).resolve().parent.parent / "docs" / "screens.png"
sheet.save(out, optimize=True)
print(out)
