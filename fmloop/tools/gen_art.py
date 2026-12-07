#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""FMLOOP's pixel art, drawn here as text and written out as C tables (app/fl_art.h).

  tools/gen_art.py            writes app/fl_art.h
  tools/gen_art.py sheet.png  also draws every glyph and creature on one sheet, to look at

A creature is drawn once; the code turns the same drawing into its moods:
  .  nothing          k  outline          a b c  body, its shade, its light
  e  the white of an eye, p its pupil     (asleep or blinking: e becomes body, p a closed line)
  m  the open mouth   (quiet: body)       n  the closed mouth's line (singing: open mouth)
  t  teeth, o the lower beak              (only while singing; quiet: body)
  x y  the creature's two accent colours  w  white
  g r h  a hat's gold, red and felt         l q  a leaf's green, a pink
"""
import sys, pathlib

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE.parent / "app" / "fl_art.h"
LETTERS = ".kabcepmnwxytogrhlq"

FONT = {
    ' ': "...../...../...../...../...../...../.....",
    '!': "..#../..#../..#../..#../..#../...../..#..",
    '"': ".#.#./.#.#./...../...../...../...../.....",
    '#': ".#.#./.#.#./#####/.#.#./#####/.#.#./.#.#.",
    '$': "..#../.####/#.#../.###./..#.#/####./..#..",
    '%': "##.../##..#/...#./..#../.#.../#..##/...##",
    '&': ".##../#..#./#.#../.#.../#.#.#/#..#./.##.#",
    "'": "..#../..#../...../...../...../...../.....",
    '(': "...#./..#../.#.../.#.../.#.../..#../...#.",
    ')': ".#.../..#../...#./...#./...#./..#../.#...",
    '*': "...../..#../#.#.#/.###./#.#.#/..#../.....",
    '+': "...../..#../..#../#####/..#../..#../.....",
    ',': "...../...../...../...../.##../..#../.#...",
    '-': "...../...../...../#####/...../...../.....",
    '.': "...../...../...../...../...../.##../.##..",
    '/': "...../....#/...#./..#../.#.../#..../.....",
    '0': ".###./#...#/#..##/#.#.#/##..#/#...#/.###.",
    '1': "..#../.##../..#../..#../..#../..#../.###.",
    '2': ".###./#...#/....#/...#./..#../.#.../#####",
    '3': "#####/...#./..#../...#./....#/#...#/.###.",
    '4': "...#./..##./.#.#./#..#./#####/...#./...#.",
    '5': "#####/#..../####./....#/....#/#...#/.###.",
    '6': "..##./.#.../#..../####./#...#/#...#/.###.",
    '7': "#####/....#/...#./..#../.#.../.#.../.#...",
    '8': ".###./#...#/#...#/.###./#...#/#...#/.###.",
    '9': ".###./#...#/#...#/.####/....#/...#./.##..",
    ':': "...../.##../.##../...../.##../.##../.....",
    ';': "...../.##../.##../...../.##../..#../.#...",
    '<': "...#./..#../.#.../#..../.#.../..#../...#.",
    '=': "...../...../#####/...../#####/...../.....",
    '>': ".#.../..#../...#./....#/...#./..#../.#...",
    '?': ".###./#...#/....#/...#./..#../...../..#..",
    '@': ".###./#...#/....#/.##.#/#.#.#/#.#.#/.###.",
    'A': ".###./#...#/#...#/#...#/#####/#...#/#...#",
    'B': "####./#...#/#...#/####./#...#/#...#/####.",
    'C': ".###./#...#/#..../#..../#..../#...#/.###.",
    'D': "###../#..#./#...#/#...#/#...#/#..#./###..",
    'E': "#####/#..../#..../####./#..../#..../#####",
    'F': "#####/#..../#..../####./#..../#..../#....",
    'G': ".###./#...#/#..../#.###/#...#/#...#/.####",
    'H': "#...#/#...#/#...#/#####/#...#/#...#/#...#",
    'I': ".###./..#../..#../..#../..#../..#../.###.",
    'J': "..###/...#./...#./...#./...#./#..#./.##..",
    'K': "#...#/#..#./#.#../##.../#.#../#..#./#...#",
    'L': "#..../#..../#..../#..../#..../#..../#####",
    'M': "#...#/##.##/#.#.#/#.#.#/#...#/#...#/#...#",
    'N': "#...#/#...#/##..#/#.#.#/#..##/#...#/#...#",
    'O': ".###./#...#/#...#/#...#/#...#/#...#/.###.",
    'P': "####./#...#/#...#/####./#..../#..../#....",
    'Q': ".###./#...#/#...#/#...#/#.#.#/#..#./.##.#",
    'R': "####./#...#/#...#/####./#.#../#..#./#...#",
    'S': ".####/#..../#..../.###./....#/....#/####.",
    'T': "#####/..#../..#../..#../..#../..#../..#..",
    'U': "#...#/#...#/#...#/#...#/#...#/#...#/.###.",
    'V': "#...#/#...#/#...#/#...#/#...#/.#.#./..#..",
    'W': "#...#/#...#/#...#/#.#.#/#.#.#/#.#.#/.#.#.",
    'X': "#...#/#...#/.#.#./..#../.#.#./#...#/#...#",
    'Y': "#...#/#...#/#...#/.#.#./..#../..#../..#..",
    'Z': "#####/....#/...#./..#../.#.../#..../#####",
    '[': ".###./.#.../.#.../.#.../.#.../.#.../.###.",
    '\\': "...../#..../.#.../..#../...#./....#/.....",
    ']': ".###./...#./...#./...#./...#./...#./.###.",
    '^': "..#../.#.#./#...#/...../...../...../.....",
    '_': "...../...../...../...../...../...../#####",
    '`': ".#.../..#../...#./...../...../...../.....",
    'a': "...../...../.###./....#/.####/#...#/.####",
    'b': "#..../#..../#.##./##..#/#...#/#...#/####.",
    'c': "...../...../.###./#..../#..../#...#/.###.",
    'd': "....#/....#/.##.#/#..##/#...#/#...#/.####",
    'e': "...../...../.###./#...#/#####/#..../.###.",
    'f': "..##./.#..#/.#.../###../.#.../.#.../.#...",
    'g': "...../.####/#...#/#...#/.####/....#/.###.",
    'h': "#..../#..../#.##./##..#/#...#/#...#/#...#",
    'i': "..#../...../.##../..#../..#../..#../.###.",
    'j': "...#./...../..##./...#./...#./#..#./.##..",
    'k': "#..../#..../#..#./#.#../##.../#.#../#..#.",
    'l': ".##../..#../..#../..#../..#../..#../.###.",
    'm': "...../...../##.#./#.#.#/#.#.#/#...#/#...#",
    'n': "...../...../#.##./##..#/#...#/#...#/#...#",
    'o': "...../...../.###./#...#/#...#/#...#/.###.",
    'p': "...../...../####./#...#/####./#..../#....",
    'q': "...../...../.##.#/#..##/.####/....#/....#",
    'r': "...../...../#.##./##..#/#..../#..../#....",
    's': "...../...../.###./#..../.###./....#/####.",
    't': ".#.../.#.../###../.#.../.#.../.#..#/..##.",
    'u': "...../...../#...#/#...#/#...#/#..##/.##.#",
    'v': "...../...../#...#/#...#/#...#/.#.#./..#..",
    'w': "...../...../#...#/#...#/#.#.#/#.#.#/.#.#.",
    'x': "...../...../#...#/.#.#./..#../.#.#./#...#",
    'y': "...../...../#...#/#...#/.####/....#/.###.",
    'z': "...../...../#####/...#./..#../.#.../#####",
    '{': "...#./..#../..#../.#.../..#../..#../...#.",
    '|': "..#../..#../..#../..#../..#../..#../..#..",
    '}': ".#.../..#../..#../...#./..#../..#../.#...",
    '~': "...../...../.#.../#.#.#/...#./...../.....",
}
# small pictures that sit in the font, at codes 1..: fl_art.h names them
ICONS = [
    ("NOTE", "..##./..#.#/..#../..#../.##../###../.#..."),
    ("SPARK", "...../..#../..#../##.##/..#../..#../....."),
    ("PLAY", "#..../##.../###../####./###../##.../#...."),
    ("STOP", "...../#####/#####/#####/#####/#####/....."),
    ("DOT", "...../.###./#####/#####/#####/.###./....."),
    ("HEART", "...../.#.#./#####/#####/.###./..#../....."),
    ("ZED", "...../...../####./..#../.#.../####./....."),
    ("RING", "...../.###./#...#/#...#/#...#/.###./....."),
    ("STAR", "..#../..#../#####/.###./.#.#./#...#/....."),
    ("BIT", "...../...../..#../.###./..#../...../....."),
    ("DICE", "...../#####/#.###/##.##/###.#/#####/....."),
]

EGG = """
....kkkk....
...kcccck...
..kccccack..
.kcccccaack.
.kccaccccck.
kcccaaccccck
kccccacccbck
kcccccccabck
kccccccaabck
kcacccccbbck
.kaaccccbbk.
.kccccbbbbk.
..kkbbbbkk..
....kkkk....
"""
EGG_CRACK = """
....kkkk....
...kcccck...
..kccccack..
.kcccccaack.
.kccaccccck.
kcckaackcckk
kkckkakkkkck
kckccckcabck
kccccccaabck
kcacccccbbck
.kaaccccbbk.
.kccccbbbbk.
..kkbbbbkk..
....kkkk....
"""
DRUMS = ["""
..k......k..
.kxk....kxk.
..b......b..
..kkkkkkkk..
.kaaaaaaaak.
kaeeaaaaeeak
kaepaaaapeak
kaaaammaaaak
kaaaannaaaak
kbaaaaaaaabk
.kbbbbbbbbk.
..kk....kk..
""", """
..kk........kk..
.kxxk......kxxk.
..bb........bb..
...b........b...
...kkkkkkkkkk...
..kaaaaaaaaaak..
.kaaaaaaaaaaaak.
.kaeeeaaaaeeeak.
kaaeepaaaapeeaak
kaaeepaaaapeeaak
kaaaaaammaaaaaak
kaaaaaannaaaaaak
kbaaaaaaaaaaaabk
.kbbaaaaaaaabbk.
..kkbbbbbbbbkk..
...kk......kk...
""", """
..kk............kk..
.kxxk..........kxxk.
.kxxk..........kxxk.
..bb............bb..
...b............b...
...kkkkkkkkkkkkkk...
..kaaaaaaaaaaaaaak..
.kaaaaaaaaaaaaaaaak.
.kaaeeeaaaaaaeeeaak.
kaaaeepaaaaaapeeaaak
kaaaeepaaaaaapeeaaak
kaaaaaaaammaaaaaaaak
kaaaaaaaannaaaaaaaak
kaaaaxxxxxxxxxxaaaak
kbaaaxccccccccxaaabk
kbaaaxccccccccxaaabk
.kbaaaxxxxxxxxaaabk.
..kbbaaaaaaaaaabbk..
...kkbbbbbbbbbbkk...
....kkk......kkk....
"""]
BASS = ["""
..kk......kk..
.keek....keek.
.kpek....kepk.
kkaakkkkkkaakk
kaaaaaaaaaaaak
kannnnnnnnnnak
kammmmmmmmmmak
kbaaaaaaaaaabk
.kbbbbbbbbbbk.
..kk......kk..
""", """
...kkk........kkk...
..keeek......keeek..
..kepek......kepek..
.kkaaakkkkkkkkaaakk.
kaaaaaaaaaaaaaaaaaak
kaaaaaaaaaaaaaaaaaak
kaannnnnnnnnnnnnnaak
kaammmmmmmmmmmmmmaak
kaaammmmmmmmmmmmaaak
kbaaaaaaaaaaaaaaaabk
kbbaaaaaaaaaaaaaabbk
.kkbbbbbbbbbbbbbbkk.
...kkk........kkk...
""", """
....kkkk..........kkkk....
...keeeek........keeeek...
...kepeek........keepek...
...keeeek........keeeek...
.kkkaaaakkkkkkkkkkaaaakkk.
kaaaaaaaaaaaaaaaaaaaaaaaak
kaaaaaaaaaaaaaaaaaaaaaaaak
kaannnnnnnnnnnnnnnnnnnnaak
kaamtmtmtmtmtmtmtmtmtmmaak
kaammmmmmmmmmmmmmmmmmmmaak
kaaammmmmmmmmmmmmmmmmmaaak
kbaaaaccccccccccccccaaaabk
kbbaaaccccccccccccccaaabbk
.kbbbaaaaaaaaaaaaaaaabbbk.
..kkkbbbbbbbbbbbbbbbbkkk..
....kkkk..........kkkk....
"""]
CHORDS = ["""
....kkkkk....
..kkaaaaakk..
.kaaaaaaaaak.
.kaeaaeaaeak.
.kapaapaapak.
.kaaaaaaaaak.
.kaaaamaaaak.
.kaaaanaaaak.
.kbaaaaaaabk.
.kbkbbkbbkbk.
.kk.kk.kk.kk.
""", """
.....kkkkkkkk.....
...kkaaaaaaaakk...
..kaaaaaaaaaaaak..
.kaaaaaaaaaaaaaak.
.kaeeaaaeeaaaeeak.
.kaepaaaepaaaepak.
.kaaaaaaaaaaaaaak.
.kaaaaaammaaaaaak.
.kaaaaaannaaaaaak.
.kaaaaaaaaaaaaaak.
.kbaaaaaaaaaaaabk.
.kbbaaaaaaaaaabbk.
.kbbkbbbkkbbbkbbk.
.kbk.kbk..kbk.kbk.
..k...k....k...k..
""", """
...x.......xx.......x.
..xxx.....xxxx.....xxx
...x.......xx.......x.
......kkkkkkkkkk......
....kkaaaaaaaaaakk....
...kaaaaaaaaaaaaaak...
..kaaaaaaaaaaaaaaaak..
..kaeeeaaeeeeaaeeeak..
..kaeepaaeppeaapeeak..
..kaeeeaaeeeeaaeeeak..
..kaaaaaaaaaaaaaaaak..
..kaaaaaaammaaaaaaak..
..kaaaaaaannaaaaaaak..
..kaaaaaaaaaaaaaaaak..
..kbaaaaaaaaaaaaaabk..
..kbbaaaaaaaaaaaabbk..
..kbbkbbbbkkbbbbkbbk..
..kbk.kbbk..kbbk.kbk..
...k...kk....kk...k...
"""]
LEAD = ["""
.....kk.....
....kaak....
..kkkaakkk..
.kaaaaaaaak.
kaaeaaaaeaak
kaapaaaapaak
kaaaaxxaaaak
kaaaammaaaak
kbaaaooaaabk
.kbbaaaabbk.
..kkxkkxkk..
""", """
.......kk.......
......kaak......
.....kkaakk.....
...kkaaaaaakk...
..kaaaaaaaaaak..
.kaaeeaaaaeeaak.
.kaaepaaaapeaak.
.kaaaaaxxaaaaak.
kkaaaaammaaaaakk
kbkaaaaooaaaakbk
kbkaaaaaaaaaakbk
.kkbaaaaaaaabkk.
..kbbaaaaaabbk..
...kkbbbbbbkk...
....kxk..kxk....
....kkk..kkk....
""", """
.....k...kk...k.....
....kak.kaak.kak....
....kaakkaakkaak....
.....kaaaaaaaak.....
....kaaaaaaaaaak....
...kaaaaaaaaaaaak...
..kaaeeeaaaaeeeaak..
..kaaeepaaaapeeaak..
..kaaeeeaaaaeeeaak..
..kaaaaaaxxaaaaaak..
.kkaaaaaxxxxaaaaakk.
kbbkaaaaammaaaaakbbk
kbbkaaaaaooaaaaakbbk
kbbkaaaaaaaaaaaakbbk
.kbkaaccccccccaakbk.
..kkbaccccccccabkk..
...kbbaaaaaaaabbk...
....kkbbbbbbbbkk....
.....kxk....kxk.....
....kxxk....kxxk....
....kkkk....kkkk....
"""]

# the hats a creature earns by playing a while: each part its own, drawn on its head (g gold, r red, h the hat's felt)
HATS = ["""
...kkkkk....
..kxxwxxk...
.kxxxxxxxk..
.kxxxxxxxk..
.kkkkkkkkkkk
""", """
.....kk.....
....kwwk....
..kkkkkkkk..
.kyyyyyyyyk.
.kyxyxyxyxk.
.kkkkkkkkkk.
""", """
..kkkkkkkk..
..khhhhhhk..
..khhhhhhk..
..krrrrrrk..
kkhhhhhhhhkk
.kkkkkkkkkk.
""", """
.k...kk...k.
kgk.kggk.kgk
kggkggggkggk
kgggrggrgggk
kggggggggggk
.kkkkkkkkkk.
"""]


# what each sound's creature wears on its head (sound 1 of a part: nothing; see fl_view.c): drawn on its head's middle
ORNAMENTS = ["""
.kkk.
kxxxk
kxwxk
.kkk.
..k..
..k..
""", """
.k.k.k.
kykykyk
kyyyyyk
""", """
.kk..kk.
kllkkllk
.kllllk.
...kk...
...kk...
""", """
..k..
.kwk.
.kgk.
kwwwk
kgggk
""", """
kk.....kk
kqqk.kqqk
kqqqkqqqk
kqqk.kqqk
kk.....kk
""", """
kkkk.kkkk
kyyykxxxk
kkkkkkkkk
...kxk...
..kxxxk..
""", """
.kkkkkkk.
kgg...ggk
.kkkkkkk.
"""]


def body_top(text):
    """the first row of a creature that is mostly body: where a hat sits"""
    r = rows(text)
    for y, x in enumerate(r):
        if max(len(run) for run in x.split(".")) * 2 >= len(x):
            return y
    return 0


# the backgrounds: NIGHT (section A), DUSK (B), SEA (C). Six bands of sky from the top, the ground, the stars, and a
# colour for each one's own things (DUSK: the sun and the hills; SEA: the bubbles and the weed)
SCENES = [
    ("NIGHT", [0x0B1026] * 6, 0x1F2A52, 0x44558A, 0x44558A, 0x2E3A6B),
    ("DUSK", [0x1A1238, 0x2B1748, 0x46205A, 0x6B2A5E, 0x9A3A5C, 0xC8545A], 0x2A1430, 0x5A4A8A, 0xFFB347, 0x3A1A44),
    ("SEA", [0x041A2E, 0x06253D, 0x08314C, 0x0A3D5A, 0x0D4A66, 0x105872], 0x0B2E3A, 0x2C7A96, 0x7FD8F0, 0x1F7A5A),
]

# colours: the page's, then for each part body, shade, light, accent 1, accent 2
PAGE = {
    "BG": 0x0B1026, "BG2": 0x141B3A, "GROUND": 0x1F2A52, "LINE": 0x2E3A6B, "DIM": 0x6C7896, "TEXT": 0xF4F1DE,
    "INK": 0x10102A, "WHITE": 0xFFFFFF, "RED": 0xFF4D6D, "GREEN": 0x80ED99, "GOLD": 0xFFD166, "MOUTH": 0x7A1F3D,
    "SHELL": 0xFFF1D0, "SHELL2": 0xD9C29A, "STAR": 0x44558A, "REDDIM": 0x6B2138,
}
PARTS = [  # DRUMS, BASS, CHORDS, LEAD
    (0xFF8C42, 0xC75B1E, 0xFFD9A8, 0xFFE066, 0xFF4D6D),
    (0x9D6BFF, 0x6A3FD0, 0xD9C8FF, 0xFF7BD5, 0x5CE1E6),
    (0x2EC4B6, 0x148F86, 0xBFF5EE, 0xFFE066, 0xFF8FA3),
    (0xFFD23F, 0xD99A1C, 0xFFF3B0, 0xFF7A3C, 0x5CE1E6),
]


def rows(text):
    r = [x for x in text.strip("\n").split("\n")]
    w = len(r[0])
    for x in r:
        assert len(x) == w, f"a row of {len(x)} in a sprite {w} wide:\n{text}"
        for ch in x:
            assert ch in LETTERS, f"unknown letter {ch!r}"
    return r


def c565(rgb):
    r, g, b = rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


def glyph_bits(g):
    out = []
    for row in g.split("/"):
        assert len(row) == 5, g
        out.append(sum(1 << (4 - i) for i, ch in enumerate(row) if ch == "#"))
    assert len(out) == 7, g
    return out


def main():
    sprites = [("EGG", EGG), ("EGG_CRACK", EGG_CRACK)]
    for i, t in enumerate(HATS):
        sprites.append((f"HAT{i + 1}", t))
    for i, t in enumerate(ORNAMENTS):
        sprites.append((f"ORN{i + 1}", t))
    for name, set_ in (("DRUMS", DRUMS), ("BASS", BASS), ("CHORDS", CHORDS), ("LEAD", LEAD)):
        for i, t in enumerate(set_):
            sprites.append((f"{name}{i + 1}", t))
    o = ["/* FMLOOP's pixel art: made by tools/gen_art.py from the drawings in it. Do not edit. SPDX-License-Identifier: MIT */",
         "#pragma once", "#include <stdint.h>", ""]
    o.append("/* the font: 5 x 7, a byte a row, bit 4 the leftmost pixel; codes 1.. are small pictures, 32..126 ASCII */")
    for i, (n, _) in enumerate(ICONS):
        o.append(f"#define FL_ICON_{n} {i + 1}")
    o.append("static const uint8_t FL_FONT[127][7] = {")
    for code in range(127):
        if 1 <= code <= len(ICONS):
            b = glyph_bits(ICONS[code - 1][1])
        elif chr(code) in FONT:
            b = glyph_bits(FONT[chr(code)])
        else:
            b = [0] * 7
        o.append("    {" + ", ".join(f"0x{x:02X}" for x in b) + "},")
    o.append("};")
    o.append("")
    o.append("/* a sprite: its width, its height, then a byte a pixel (what each number means: FL_PX_*) */")
    for i, ch in enumerate(LETTERS):
        nm = {".": "NONE", "k": "INK", "a": "BODY", "b": "SHADE", "c": "LIGHT", "e": "EYE", "p": "PUPIL", "m": "MOUTH",
              "n": "LIP", "w": "WHITE", "x": "ACC1", "y": "ACC2", "t": "TEETH", "o": "BEAK", "g": "GOLD", "r": "RED",
              "h": "FELT", "l": "LEAF", "q": "PINK"}[ch]
        o.append(f"#define FL_PX_{nm} {i}")
    for name, text in sprites:
        r = rows(text)
        o.append(f"static const uint8_t FL_SPR_{name}[] = {{{len(r[0])}, {len(r)},")
        for x in r:
            o.append("    " + ", ".join(str(LETTERS.index(ch)) for ch in x) + ",")
        o.append("};")
    o.append("static const uint8_t *const FL_CREATURE[4][3] = {")
    for name in ("DRUMS", "BASS", "CHORDS", "LEAD"):
        o.append(f"    {{FL_SPR_{name}1, FL_SPR_{name}2, FL_SPR_{name}3}},")
    o.append("};")
    o.append("static const uint8_t *const FL_HAT[4] = {FL_SPR_HAT1, FL_SPR_HAT2, FL_SPR_HAT3, FL_SPR_HAT4};")
    o.append(f"#define FL_NORN {len(ORNAMENTS) + 1}")
    o.append("static const uint8_t *const FL_ORN[FL_NORN] = {0, " + ", ".join(f"FL_SPR_ORN{i + 1}" for i in range(len(ORNAMENTS))) + "};")
    o.append("static const uint8_t FL_HAT_Y[4][3] = {     /* the row of each creature a hat sits on */")
    for set_ in (DRUMS, BASS, CHORDS, LEAD):
        o.append("    {" + ", ".join(str(body_top(t)) for t in set_) + "},")
    o.append("};")
    o.append("")
    o.append("/* colours, RGB565; with FL_LCD_SWAP the two bytes are the other way round, as the FM-1's screen takes them */")
    o.append("#ifdef FL_LCD_SWAP")
    o.append("#define FL_C(v) ((uint16_t)((((v) & 255u) << 8) | ((v) >> 8)))")
    o.append("#else")
    o.append("#define FL_C(v) ((uint16_t)(v))")
    o.append("#endif")
    for k, v in PAGE.items():
        o.append(f"#define FL_COL_{k} FL_C(0x{c565(v):04X}u)")
    o.append("#define FL_NSCENE 3")
    o.append("static const char *const FL_SCENE_NAME[FL_NSCENE] = {" + ", ".join(f'"{n[0]}"' for n in SCENES) + "};")
    o.append("static const uint16_t FL_SCENE[FL_NSCENE][10] = {     /* six bands of sky, the ground, the stars, two of its own */")
    for n in SCENES:
        o.append("    {" + ", ".join(f"FL_C(0x{c565(v):04X}u)" for v in n[1] + [n[2], n[3], n[4], n[5]]) + "},")
    o.append("};")
    o.append("#define FL_COL_HATGOLD FL_C(0x%04Xu)" % c565(0xFFC93C))
    o.append("#define FL_COL_HATRED FL_C(0x%04Xu)" % c565(0xE23A4F))
    o.append("#define FL_COL_FELT FL_C(0x%04Xu)" % c565(0x3C3F5C))
    o.append("#define FL_COL_LEAF FL_C(0x%04Xu)" % c565(0x6BD66B))
    o.append("#define FL_COL_PINK FL_C(0x%04Xu)" % c565(0xFF8FB8))
    o.append("static const uint16_t FL_PARTCOL[4][5] = {     /* body, shade, light, accent 1, accent 2 */")
    for p in PARTS:
        o.append("    {" + ", ".join(f"FL_C(0x{c565(v):04X}u)" for v in p) + "},")
    o.append("};")
    OUT.write_text("\n".join(o) + "\n")
    print(f"{OUT.name}: {len(sprites)} sprites, 95 letters, {len(ICONS)} small pictures")

    if len(sys.argv) > 1:
        from PIL import Image
        S = 3
        img = Image.new("RGB", (760, 520), (11, 16, 38))
        px = img.load()

        def rgb(v):
            return (v >> 16 & 255, v >> 8 & 255, v & 255)

        x0, y0 = 6, 6
        for code in range(1, 127):
            b = glyph_bits(ICONS[code - 1][1]) if code <= len(ICONS) else glyph_bits(FONT.get(chr(code), FONT[' ']))
            for yy in range(7):
                for xx in range(5):
                    if b[yy] >> (4 - xx) & 1:
                        for a in range(2):
                            for c in range(2):
                                px[x0 + xx * 2 + a, y0 + yy * 2 + c] = (244, 241, 222)
            x0 += 14
            if x0 > 740:
                x0, y0 = 6, y0 + 20
        y0 += 30
        for mood in range(3):               # quiet, singing, asleep
            x0 = 6
            for name, text in sprites:
                r = rows(text)
                part = {"D": 0, "B": 1, "C": 2, "L": 3}.get(name[0], 0) if not name.startswith("EGG") else 3
                pal = PARTS[part]
                for yy, row in enumerate(r):
                    for xx, ch in enumerate(row):
                        col = None
                        if ch == "k": col = PAGE["INK"]
                        elif ch == "a": col = pal[0]
                        elif ch == "b": col = pal[1] if not name.startswith("EGG") else PAGE["SHELL2"]
                        elif ch == "c": col = pal[2] if not name.startswith("EGG") else PAGE["SHELL"]
                        elif ch == "e": col = PAGE["WHITE"] if mood != 2 else pal[0]
                        elif ch == "p": col = PAGE["INK"]
                        elif ch == "m": col = PAGE["MOUTH"] if mood == 1 else pal[0]
                        elif ch == "n": col = PAGE["MOUTH"] if mood == 1 else PAGE["INK"]
                        elif ch == "w": col = PAGE["WHITE"]
                        elif ch == "x": col = pal[3]
                        elif ch == "y": col = pal[4]
                        elif ch == "t": col = PAGE["WHITE"] if mood == 1 else pal[0]
                        elif ch == "o": col = pal[3] if mood == 1 else pal[0]
                        if col is not None:
                            for a in range(S):
                                for c in range(S):
                                    px[x0 + xx * S + a, y0 + yy * S + c] = rgb(col)
                x0 += len(r[0]) * S + 8
                if x0 > 680:
                    x0, y0 = 6, y0 + 70
            y0 += 72
        img.save(sys.argv[1])
        print("sheet:", sys.argv[1])


if __name__ == "__main__":
    main()
