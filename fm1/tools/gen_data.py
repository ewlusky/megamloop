#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""LOOPTRON, FM-1 edition: the tables the firmware needs, as lt_data.h. No samples: every sound is made by the chip
voice (fm1/src/lt_voice.h); these are its pitch table, its curves, its two 4-bit waves and the twelve drums.

  gen_data.py OUT/lt_data.h
"""
import math
import sys

FS = 44100
TICK = 32                    # frames a control step (lt_voice.h: LT_TICK)
DT = TICK / FS


def c_array(name, ctype, vals, per=12):
    lines = [f"static const {ctype} {name}[{len(vals)}] = {{"]
    for i in range(0, len(vals), per):
        lines.append("    " + ",".join(str(int(v)) for v in vals[i:i + per]) + ",")
    lines.append("};")
    return "\n".join(lines)


def coef(seconds):           # a one-pole factor a control step: 1/e of the way in `seconds`, Q16
    return 0 if seconds <= 0 else min(65535, round(math.exp(-DT / seconds) * 65536))


def sin1(p):                 # a sine by its phase in turns
    return math.sin(2.0 * math.pi * p)


# the drums, one a key of the octave (as LOOPTRON for VIBE FM): the tone falls from p0 to p1 (semitones) in `sweep`
# seconds, the tone and the noise die away in tdec and ndec seconds, their levels, the noise register's metal mode
DRUMS = [
    ("C  kick",       36, 12, 0.05, 0.22, 0.010, 1.0, 0.25, 0),
    ("C# rim",        72, 72, 0.01, 0.02, 0.015, 0.6, 0.50, 1),
    ("D  snare",      52, 45, 0.04, 0.06, 0.160, 0.6, 0.80, 0),
    ("D# clap",       60, 60, 0.01, 0.00, 0.120, 0.0, 0.90, 0),
    ("E  low tom",    45, 33, 0.12, 0.25, 0.020, 1.0, 0.15, 0),
    ("F  mid tom",    52, 40, 0.10, 0.22, 0.020, 1.0, 0.15, 0),
    ("F# closed hat", 96, 96, 0.01, 0.00, 0.035, 0.0, 0.60, 1),
    ("G  high tom",   59, 47, 0.09, 0.20, 0.020, 1.0, 0.15, 0),
    ("G# pedal hat",  96, 96, 0.01, 0.00, 0.060, 0.0, 0.55, 1),
    ("A  crash",      84, 84, 0.01, 0.00, 0.700, 0.0, 0.70, 0),
    ("A# open hat",   96, 96, 0.01, 0.00, 0.250, 0.0, 0.60, 1),
    ("B  laser",      96, 36, 0.25, 0.30, 0.000, 0.9, 0.00, 0),
]


def main():
    out_path = sys.argv[1]
    parts = ["/* made by fm1/tools/gen_data.py: do not edit */", "#pragma once"]

    # the phase a frame of MIDI notes 120 .. 132 (a 32-bit phase is one turn); lower octaves are shifts of these
    parts.append(c_array("LT_INC", "uint32_t", [round(440.0 * 2.0 ** ((120 + i - 69) / 12.0) * 2.0 ** 32 / FS) for i in range(13)], 7))
    parts.append(c_array("LT_SIN", "int16_t", [round(sin1(i / 64.0) * 32767) for i in range(65)], 13))
    # DECAY and RELEASE 0 .. 100: 1 ms .. 0.35 s; GLIDE 1 .. 100: 5 ms .. 0.5 s (0: none)
    parts.append(c_array("LT_KDEC", "uint16_t", [coef(v * 0.0035 + 0.001) for v in range(101)], 16))
    parts.append(c_array("LT_KGLD", "uint16_t", [coef(v * 0.005) for v in range(101)], 16))

    # the two waves of the wave channel: 32 steps of 4 bits (-15 .. 15, odd)
    wa, wb = [], []
    for i in range(32):
        p = i / 32.0
        a = 0.65 * sin1(p) + 0.35 * (4 * p - 1 if p < 0.5 else 3 - 4 * p)        # a soft, hollow pad wave
        b = 0.7 * sin1(p) + 0.3 * sin1(3 * p + 0.25)                              # a bell-ish wave
        wa.append(2 * int((a * 0.5 + 0.5) * 15.0 + 0.5) - 15)
        wb.append(2 * int((b * 0.5 + 0.5) * 15.0 + 0.5) - 15)
    parts.append(c_array("LT_WAVE_A", "int8_t", wa, 16))
    parts.append(c_array("LT_WAVE_B", "int8_t", wb, 16))

    # the drums: p0, p1 (semitones), the sweep in control steps, the two decay factors (Q16), the two levels (Q22),
    # metal
    rows = []
    for name, p0, p1, sweep, tdec, ndec, tone, noise, metal in DRUMS:
        rows.append(f"    {{{p0}, {p1}, {max(1, round(sweep / DT))}, {coef(tdec)}, {coef(ndec)}, {round(tone * 4194304)}, "
                    f"{round(noise * 4194304)}, {metal}}},   /* {name} */")
    parts.append("typedef struct { uint8_t p0, p1; uint16_t swt; uint16_t tk, nk; int32_t tone, noise; uint8_t metal; } lt_drum_t;")
    parts.append("static const lt_drum_t LT_DRUM[12] = {\n" + "\n".join(rows) + "\n};")

    # the two filter sweeps of the punch-in effects: 14 kHz down to 177 Hz, 30 Hz up to 5 kHz, in 64 steps;
    # g = tan(pi f / 44100), Q16
    lp = [round(math.tan(math.pi * 14000.0 * 2.0 ** (-6.3 * i / 64.0) / FS) * 65536) for i in range(65)]
    hp = [round(math.tan(math.pi * 30.0 * 2.0 ** (7.4 * i / 64.0) / FS) * 65536) for i in range(65)]
    parts.append(c_array("LT_SWEEP_LP", "uint32_t", lp, 13))
    parts.append(c_array("LT_SWEEP_HP", "uint32_t", hp, 13))
    with open(out_path, "w") as f:
        f.write("\n".join(parts) + "\n")
    print(f"  lt_data.h -> {out_path}", file=sys.stderr)


if __name__ == "__main__":
    main()
