#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A random player for the host harness: keys, buttons, knobs and MIDI for SECONDS seconds, the same for the same SEED.

  gen_stress.py SEED SECONDS > script.txt
"""
import random
import sys

seed, seconds = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
t = 1400                                    # (after the first loop below: a loop of 0.8 s to play with)
keys = 0
held = set()
out = [f"# random panel and MIDI, seed {seed}", "300 btn 13", "500 keys 0x80", "700 keys 0", "1300 btn 13"]
notes = []
while t < seconds * 1000 - 500:
    t += r.choice([5, 10, 20, 40, 80, 150, 300, 600])
    k = r.random()
    if k < 0.30:                                # a key down or up
        keys ^= 1 << r.randrange(27)
        if r.random() < 0.3:
            keys &= ~(1 << r.randrange(27))
        out.append(f"{t} keys {keys:#x}")
    elif k < 0.36:
        keys = 0
        out.append(f"{t} keys 0")
    elif k < 0.48:                              # a button tapped
        out.append(f"{t} btn {r.randrange(14)}")
    elif k < 0.58:                              # a button held / let go
        b = r.randrange(14)
        if b in held:
            held.discard(b)
            out.append(f"{t} btnup {b}")
        else:
            held.add(b)
            out.append(f"{t} btndown {b}")
    elif k < 0.76:                              # a knob
        out.append(f"{t} enc {r.randrange(7)} {r.choice([-30, -8, -3, -1, 1, 1, 2, 5, 12, 40])}")
    elif k < 0.86:                              # a MIDI note
        if notes and r.random() < 0.5:
            n = notes.pop(r.randrange(len(notes)))
            out.append(f"{t} midi 0x80 {n} 0")
        else:
            n = r.randrange(30, 84)
            notes.append(n)
            out.append(f"{t} midi 0x90 {n} {r.randrange(1, 128)}")
    elif k < 0.93:                              # a controller, a program change, all notes off
        c = r.random()
        if c < 0.7:
            out.append(f"{t} midi 0xB0 {r.randrange(18, 48)} {r.randrange(128)}")
        elif c < 0.9:
            out.append(f"{t} midi 0xC0 {r.randrange(128)} 0")
        else:
            out.append(f"{t} midi 0xB0 123 0")
            notes = []
    else:                                       # a MIDI clock for a while, with START and STOP
        bpm = r.choice([47, 90, 128, 174, 236])
        n = r.randrange(24, 240)
        out.append(f"{t} midi 0xFA 0 0")
        out.append(f"{t} clock {bpm} {n}")
        if r.random() < 0.6:
            out.append(f"{t + n * 2500 // bpm} midi 0xFC 0 0")
out.append(f"{seconds * 1000} end")
print("\n".join(out))
