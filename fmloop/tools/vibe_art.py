"""FMLOOP for the VIBE FM: its face. The VIBE's menu tile (vibe/icon.png, 960 x 540) and the hub's card
(vibe/card.png, 512 x 512): the four grown creatures singing on a night stage, from the drawings in gen_art.py.
Run: python3 tools/vibe_art.py   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import os, random, sys
from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
import gen_art as G  # noqa: E402

HERE = os.path.join(os.path.dirname(__file__), "..", "vibe")


def rgb(v):
    return (v >> 16 & 255, v >> 8 & 255, v & 255)


def creature(px, text, part, x0, y0, s):
    pal, P = G.PARTS[part], G.PAGE
    for yy, row in enumerate(G.rows(text)):
        for xx, ch in enumerate(row):
            col = {"k": P["INK"], "a": pal[0], "b": pal[1], "c": pal[2], "e": P["WHITE"], "p": P["INK"],
                   "m": P["MOUTH"], "n": P["MOUTH"], "w": P["WHITE"], "x": pal[3], "y": pal[4], "t": P["WHITE"],
                   "o": pal[3], "g": 0xFFC93C, "r": 0xE23A4F, "h": 0x3C3F5C}.get(ch)
            if col is not None:
                for a in range(s):
                    for c in range(s):
                        px[x0 + xx * s + a, y0 + yy * s + c] = rgb(col)


def scene(w, h, s, ground):
    img = Image.new("RGB", (w, h), rgb(G.PAGE["BG"]))
    px = img.load()
    rnd = random.Random(7)
    for _ in range(w * h // 2600):      # the stars, on the art's own grid
        x, y = rnd.randrange(0, w // s) * s, rnd.randrange(0, ground // s) * s
        c = rgb(G.PAGE["STAR"] if rnd.random() < 0.8 else G.PAGE["TEXT"])
        for a in range(s):
            for b in range(s):
                px[x + a, y + b] = c
    for y in range(ground, h):
        for x in range(w):
            px[x, y] = rgb(G.PAGE["GROUND"] if y < ground + s * 2 else G.PAGE["BG2"])
    grown = [G.DRUMS[2], G.BASS[2], G.CHORDS[2], G.LEAD[2]]
    sizes = [(len(G.rows(t)[0]), len(G.rows(t))) for t in grown]
    gap = (w - sum(cw for cw, _ in sizes) * s) // 5
    x = gap
    for part, t in enumerate(grown):
        cw, ch = sizes[part]
        creature(px, t, part, x, ground - ch * s, s)
        hat = G.HATS[part]                 # grown up: each wears the hat it earns by playing
        hw, hh = len(G.rows(hat)[0]), len(G.rows(hat))
        creature(px, hat, part, x + (cw - hw) * s // 2, ground - ch * s + (G.body_top(t) - hh + 1) * s, s)
        x += cw * s + gap
    return img


def title(img, text, y, s):            # the name in the FM-1's own letters
    px = img.load()
    x0 = (img.size[0] - (len(text) * 6 - 1) * s) // 2
    for i, ch in enumerate(text):
        bits = G.glyph_bits(G.FONT.get(ch, G.FONT[" "]))
        for yy in range(7):
            for xx in range(5):
                if bits[yy] >> (4 - xx) & 1:
                    for a in range(s):
                        for b in range(s):
                            px[x0 + (i * 6 + xx) * s + a, y + yy * s + b] = rgb(G.PAGE["GOLD"])


scene(960, 540, 10, 470).save(os.path.join(HERE, "icon.png"), optimize=True)
card = scene(512, 512, 5, 400)
title(card, "FMLOOP", 120, 12)
card.save(os.path.join(HERE, "card.png"), optimize=True)
print("vibe/icon.png, vibe/card.png")
