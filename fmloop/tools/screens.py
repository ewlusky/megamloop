#!/usr/bin/env python3
"""The manual's pictures, docs/screens.png (six moments) and docs/meter.png, from the picture test's own shots.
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

# the Meter chapter's picture: the setup page with METER at 7/8, and the bar of seven as the main page shows it
TWO = ["26-meter-seven", "27-seven-eight"]
sheet = Image.new("RGB", (990, 500), (11, 16, 38))
for i, name in enumerate(TWO):
    im = Image.open(shots / (name + ".ppm")).convert("RGB").resize((480, 480), Image.NEAREST)
    sheet.paste(im, (10 + i * 490, 10))
out = out.with_name("meter.png")
sheet.save(out, optimize=True)
print(out)
