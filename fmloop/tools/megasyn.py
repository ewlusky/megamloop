#!/usr/bin/env python3
"""The Mega Synthesis patches into FMLOOP's Mega Drive sounds (W_OPN).

Mega Synthesis is a set of YM2612 tones taken from Mega Drive game music (Gunstar Heroes, Revenge of Shinobi, Ristar,
Rocket Knight Adventures and others) for Sonicware's Liven synths, one SysEx file a tone. Evan found them; they are
not in this repository. This reads them and writes app/fl_megasyn.h, the ones picked in tools/megasyn.json.

    python3 tools/megasyn.py dump <folder> <out.h>     every distinct tone as C, to survey them
    python3 tools/megasyn.py fill <folder>             the picks' bytes from their files into tools/megasyn.json
    python3 tools/megasyn.py header                    app/fl_megasyn.h from tools/megasyn.json

How they were picked: every distinct tone (2,454 of 3,062 files) was played through the engine at C2, C4 and C5 and
measured (loudness, attack, how much is left at 0.3 s and 0.9 s, brightness early and late, the share of the
fundamental, what lies off the harmonics). Bass: a quick attack, a strong fundamental, clean at C2; lead: held notes
that stay, clean at C5; chords: clean at C4. No tone a semitone-free octave below its note (a half multiple), no two
alike. Among those, the ones the games used most, spread as far apart in sound as could be, two at most from a game.

A file is a few SysEx messages; the second carries the tone, seven bits a byte, each eight bytes a group whose first
byte holds the top bits of the seven after it (the first of them in its bit 6). Inside: a "TPDT" chunk of 84 bytes,
and an "FMNM" chunk with the tone's name. In TPDT, for operator i (0..3, in the chip's own order: 1 bends 2 in
algorithm 0 and so on):
    24+4i  the multiple times 100, 16 bits (50 is the chip's MUL 0, a half)
    26+4i  the level, 0..127 (127 - the chip's TL)
    27+4i  the detune, a signed byte, NOT the chip's own: measured against the games' VGM rips (tools/vgm_check), 3 is
           the chip's 0, 2 is -1, 1 is -2, -1 is +2, -2 is +3, and 0 is -3 or +1 (both happen). So each pick's "dt" in
           megasyn.json is the game's own detune, read from its VGM, and the header takes that
    40+4i  AR, 41+4i D1R, 42+4i D2R (0..31), 43+4i RR times two (31 for 15)
    56+i   the sustain level, 127 at the top (the chip's SL 0) down to 0 (SL 15)
    68+i   KS, 0..3
    79     the algorithm, 80 the feedback times 18
The chip's own bytes go out as FL_OPN_BYTES (38): the algorithm, the feedback, then for each operator MUL times two,
DT + 3, TL, AR, D1R, D2R, RR, SL, KS (fl_engine.c, W_OPN).
"""
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def messages(b):
    out, i = [], 0
    while i < len(b):
        j = b.index(0xF7, i)
        out.append(b[i:j + 1])
        i = j + 1
    return out


def unpack(p):
    o = bytearray()
    for g in range(0, len(p), 8):
        top = p[g]
        for k, x in enumerate(p[g + 1:g + 8]):
            o.append(x | (((top >> (6 - k)) & 1) << 7))
    return bytes(o)


DT_CHIP = {3: 0, 2: -1, 1: -2, 0: -3, -1: 2, -2: 3}     # Mega Synthesis's detune: the chip's (0: -3, or +1 now and then)


def read(path):
    """(name, the chip's 38 bytes) of one Mega Synthesis file"""
    u = unpack(messages(open(path, 'rb').read())[1][9:-1])
    i = u.index(b'TPDT')
    t = u[i + 8:i + 8 + u[i + 4]]
    j = u.index(b'FMNM')
    name = u[j + 16:j + 16 + u[j + 12]].decode('latin1')
    assert len(t) == 84, path
    out = [t[79] & 7, min(7, (t[80] + 9) // 18)]
    for k in range(4):
        mul = t[24 + 4 * k] | t[25 + 4 * k] << 8
        dt = t[27 + 4 * k]
        dt = DT_CHIP.get(dt - 256 if dt > 127 else dt, 0)
        sl = 15 - min(15, round(t[56 + k] * 15 / 127))
        out += [max(1, min(30, round(mul / 50))), max(0, min(6, dt + 3)), 127 - min(127, t[26 + 4 * k]),
                t[40 + 4 * k] & 31, t[41 + 4 * k] & 31, t[42 + 4 * k] & 31, min(15, t[43 + 4 * k] // 2), sl,
                t[68 + k] & 3]
    return name, bytes(out)


def tones(folder):
    """every distinct tone in the folder: {bytes: [the files it is in]}"""
    seen = {}
    for f in sorted(glob.glob(os.path.join(folder, '**', '*.syx'), recursive=True)):
        try:
            _, b = read(f)
        except (ValueError, IndexError, AssertionError):
            continue
        seen.setdefault(b, []).append(os.path.relpath(f, folder))
    return seen


def c_bytes(b):
    return '{' + ', '.join(str(x) for x in b) + '}'


def dump(folder, out):
    seen = tones(folder)
    with open(out, 'w') as f:
        f.write('/* every distinct Mega Synthesis tone (tools/megasyn.py dump) */\n')
        f.write('#define NTONE %d\n' % len(seen))
        f.write('static const uint8_t TONE[NTONE][38] = {\n')
        for b in seen:
            f.write('    %s,\n' % c_bytes(b))
        f.write('};\nstatic const char *const TONE_FROM[NTONE] = {\n')
        for b, where in seen.items():
            f.write('    "%s",\n' % where[0].replace('"', "'"))
        f.write('};\n')
    print('%d tones from %s' % (len(seen), folder))


def fill(folder):
    """each pick's 38 bytes, read from its file, into tools/megasyn.json (so the header needs only the JSON)"""
    path = os.path.join(HERE, 'megasyn.json')
    picks = json.load(open(path))
    for part in picks:
        for p in picks[part]:
            p['opn'] = list(read(os.path.join(folder, p['from']))[1])
    with open(path, 'w') as f:
        json.dump(picks, f, indent=1)
        f.write('\n')
    print('filled', path)


KEYS = ('id', 'from', 'name', 'kr', 'level', 'opn', 'dt')


def chip_bytes(p):
    """the pick's 38 bytes, with each operator's detune the game's own (its "dt", from the VGM rip) where it is known"""
    b = list(p['opn'])
    for k, d in enumerate(p.get('dt', [])):
        b[3 + 9 * k] = d + 3
    return b


def c_float(x):
    t = '%.6g' % x
    return t + ('f' if '.' in t or 'e' in t else '.0f')


def c_val(v):
    return v if isinstance(v, str) else (c_float(v) if isinstance(v, float) else str(v))


def header():
    picks = json.load(open(os.path.join(HERE, 'megasyn.json')))
    out = os.path.join(HERE, '..', 'app', 'fl_megasyn.h')
    lines = ['/* The Mega Drive sounds: tones from Mega Synthesis (YM2612 tones from Mega Drive games, made for Sonicware\'s',
             ' * Liven synths), picked and named for FMLOOP. Made by tools/megasyn.py from tools/megasyn.json: do not edit.',
             ' * Each is FL_OPN_BYTES: the algorithm, the feedback, then each operator\'s MUL x2, DT+3, TL, AR, D1R, D2R, RR,',
             ' * SL, KS. The sounds go at the end of their lists (fl_engine.c), where a song finds them by place. */', '']
    for part in ('bass', 'chords', 'lead'):
        for p in picks[part]:
            lines.append('static const uint8_t OPN_%s[FL_OPN_BYTES] = %s;   /* %s */' % (p['id'], c_bytes(chip_bytes(p)), p['from']))
    for part, macro in (('bass', 'BASSES'), ('chords', 'CHORDS'), ('lead', 'LEADS')):
        lines += ['', '#define FL_MEGASYN_%s \\' % macro]
        for n, p in enumerate(picks[part]):
            fb = p['opn'][1]
            f = ['.name = "%s"' % p['name'], '.wa = W_OPN', '.opn = OPN_%s' % p['id'], '.ratio = 1', '.sus = 1',
                 '.fb = %s' % c_float(2.0 ** (fb - 6) if fb else 0.0)]
            if 'vib_rate' not in p:
                f.append('.vib_rate = 5.8f')
            f += ['.%s = %s' % (k, c_val(v)) for k, v in p.items() if k not in KEYS]
            f += ['.level = %.3ff' % p['level'], '.kr = K4(%s)' % ', '.join(p['kr'])]
            lines.append('    {%s}%s' % (', '.join(f), ', \\' if n + 1 < len(picks[part]) else ''))
    open(out, 'w').write('\n'.join(lines) + '\n')
    print('wrote', os.path.normpath(out))


if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'dump':
        dump(sys.argv[2], sys.argv[3])
    elif len(sys.argv) >= 3 and sys.argv[1] == 'fill':
        fill(sys.argv[2])
    elif len(sys.argv) >= 2 and sys.argv[1] == 'header':
        header()
    else:
        print(__doc__)
        sys.exit(1)
