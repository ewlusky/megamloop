#!/usr/bin/env python3
"""FMLOOP's game drum kits: the drum samples Mega Drive games play through the YM2612's DAC, cut from the games' VGM
rips and written as app/fl_dacs.h (FM-1 edition only; the VIBE edition carries no samples).

    python3 tools/dac_kits/dac_kits.py RAW_DIR            writes app/fl_dacs.h
    python3 tools/dac_kits/dac_kits.py RAW_DIR --list S2  prints a game's samples by rank (to pick from)
    python3 tools/dac_kits/dac_kits.py RAW_DIR --cal F    folds eng_test's FL_CAL file F into gains.json, then writes

RAW_DIR holds a folder per game, named as in GAMES below (the vgmrips packs, as archive.org's item
vgm_genesis-mega-drive has them).

How a sample is found: in a VGM every DAC seek (command 0xE0) is a sample's start in that track's PCM bank, so a sample
runs from one seek to the next start, or to where the longest run played from it ends. The same sample in other
tracks is the same first 48 bytes; the samples a game plays most often, in the most tracks, rank first. The rate is
the median rate the driver played it at. A pick names its game and rank, and the CRC of its first 48 bytes so a
different rip set cannot slip in a different sound under the same rank.
"""
import sys, os, glob, json, statistics, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vgm  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'app', 'fl_dacs.h')
GAINS = os.path.join(HERE, 'gains.json')

GAMES = {
    'S2': 'Sonic the Hedgehog 2',
    'SOR': 'Streets of Rage 2 (Bare Knuckle II)',
    'GUN': 'Gunstar Heroes',
    'SH3': 'Shinobi III',
    'ROS': 'Revenge of Shinobi',
    'PS4': 'Phantasy Star IV',
}

# a sample: (game, rank, crc of its first 48 bytes, start, cut)
#   start: ms into the sample to begin from (then on to the first loud sample), or 0
#   cut: ms after which the next hit (a second sample run on) is looked for and cut off, or 0
SAMPLES = {
    'S2_KICK': ('S2', 1, 0xf5a1d982, 0, 0),
    'S2_PUNCH': ('S2', 14, 0x6da1f6b1, 0, 0),
    'S2_SNARE': ('S2', 0, 0xce4a5377, 0, 0),
    'S2_CLAP': ('S2', 2, 0xa0c01249, 0, 0),
    'S2_TOM': ('S2', 6, 0x49ba4969, 0, 0),
    'S2_TIMPANI': ('S2', 3, 0xfa8af005, 0, 0),
    'S2_SCRATCH': ('S2', 4, 0xd45c2858, 100, 0),
    'SOR_KICK': ('SOR', 0, 0xaf075ebf, 0, 150),
    'SOR_PUNCH': ('SOR', 2, 0x3cc69743, 0, 250),
    'SOR_SNARE': ('SOR', 1, 0x991419c2, 0, 0),
    'SOR_CRACK': ('SOR', 7, 0x9a4a1f10, 0, 0),
    'SOR_RIM': ('SOR', 6, 0x2a02c5ec, 0, 0),
    'SOR_TOM': ('SOR', 11, 0xed7bcebf, 0, 0),
    'SOR_TOM2': ('SOR', 14, 0x2bccd19f, 0, 0),
    'GUN_KICK': ('GUN', 0, 0x8572f9b7, 0, 0),
    'GUN_PUNCH': ('GUN', 4, 0x0c2e9db6, 0, 0),
    'GUN_SNARE': ('GUN', 1, 0x8e6fb0cb, 0, 150),
    'GUN_CLAP': ('GUN', 2, 0x84229150, 0, 0),
    'GUN_RIM': ('GUN', 6, 0x1c321904, 0, 0),
    'GUN_HAT': ('GUN', 7, 0xd9c76dba, 0, 0),
    'GUN_BLAST': ('GUN', 11, 0x61d8fc4d, 0, 0),
    'GUN_HIT': ('GUN', 3, 0x0704b9e7, 0, 0),
    'GUN_LASER': ('GUN', 5, 0x90473a19, 0, 0),
    'SH3_KICK': ('SH3', 0, 0x181d9880, 0, 0),
    'SH3_PUNCH': ('SH3', 13, 0x2e434c48, 0, 0),
    'SH3_SNARE': ('SH3', 1, 0xa9a7e6bb, 0, 0),
    'SH3_CLAP': ('SH3', 11, 0x34296ac0, 0, 50),
    'SH3_RIM': ('SH3', 8, 0x2e1ad1d4, 0, 0),
    'SH3_SHAKER': ('SH3', 9, 0x8e0d5380, 0, 0),
    'SH3_TAIKO': ('SH3', 2, 0x81096bfd, 0, 0),
    'SH3_CRACK': ('SH3', 14, 0xd4d17dfd, 0, 0),
    'SH3_BELL': ('SH3', 12, 0x6947fb50, 0, 0),
    'ROS_KICK': ('ROS', 0, 0x6bb570cb, 0, 60),
    'ROS_BOOM': ('ROS', 3, 0x1fa1e8ed, 0, 0),
    'ROS_SNARE': ('ROS', 1, 0x77d4a503, 0, 0),
    'ROS_RIM': ('ROS', 2, 0xc1913d37, 0, 0),
    'ROS_HAT': ('ROS', 10, 0x9a511954, 0, 0),
    'ROS_OPEN': ('ROS', 5, 0xbedfcc35, 0, 0),
    'ROS_TOM': ('ROS', 11, 0xb3dfda60, 0, 0),
    'PS4_KICK': ('PS4', 0, 0x465a5214, 0, 0),
    'PS4_PUNCH': ('PS4', 5, 0x227d03a2, 95, 0),
    'PS4_SNARE': ('PS4', 1, 0x7e980982, 0, 0),
    'PS4_GHOST': ('PS4', 14, 0xa445442c, 0, 0),
    'PS4_HAT': ('PS4', 7, 0xeb9148c1, 0, 0),
    'PS4_CRASH': ('PS4', 6, 0xdbbbafe1, 0, 0),
    'PS4_SLAP': ('PS4', 10, 0xa3965b90, 0, 0),
}

# (Streets of Rage 2's hats are left out: the game plays them 5 steps loud, two bits of noise; the FM hats play there)
# the kits, appended to FMLOOP's list in this order: each names the synth kit that plays its other slots, and its
# sampled slots (slot: name on screen, sample, half steps up). The slots keep their jobs (0 kick .. 15 effect), so
# every beat and fill plays on them as on the synth kits.
SLOT = ['KICK', 'PUNCH', 'SNARE', 'CLAP', 'RIM', 'HAT', 'OPEN HAT', 'SHAKER', 'LOW TOM', 'MID TOM', 'HIGH TOM',
        'CRASH', 'COWBELL', 'STAB', 'BELL', 'ZAP']
KITS = [
    ('SONIC KIT', 'KIT_CHIP', {
        0: ('KICK', 'S2_KICK', 0), 1: ('PUNCH', 'S2_PUNCH', 0), 2: ('SNARE', 'S2_SNARE', 0),
        3: ('CLAP', 'S2_CLAP', 0), 8: ('LOW TOM', 'S2_TOM', -5), 9: ('MID TOM', 'S2_TOM', 0),
        10: ('HIGH TOM', 'S2_TOM', 5), 13: ('TIMPANI', 'S2_TIMPANI', 0), 15: ('SCRATCH', 'S2_SCRATCH', 0)}),
    ('RAGE KIT', 'KIT_FM', {
        0: ('KICK', 'SOR_KICK', 0), 1: ('PUNCH', 'SOR_PUNCH', 0), 2: ('SNARE', 'SOR_SNARE', 0),
        3: ('CRACK', 'SOR_CRACK', 0), 4: ('RIM', 'SOR_RIM', 0), 8: ('LOW TOM', 'SOR_TOM', -3),
        9: ('MID TOM', 'SOR_TOM', 2), 10: ('HIGH TOM', 'SOR_TOM2', 2)}),
    ('GUNSTAR KIT', 'KIT_FM', {
        0: ('KICK', 'GUN_KICK', 0), 1: ('PUNCH', 'GUN_PUNCH', 0), 2: ('SNARE', 'GUN_SNARE', 0),
        3: ('CLAP', 'GUN_CLAP', 0), 4: ('RIM', 'GUN_RIM', 0), 5: ('HAT', 'GUN_HAT', 0),
        11: ('BLAST', 'GUN_BLAST', 0), 13: ('HIT', 'GUN_HIT', 0), 15: ('LASER', 'GUN_LASER', 0)}),
    ('SHINOBI KIT', 'KIT_FM', {
        0: ('KICK', 'SH3_KICK', 0), 1: ('PUNCH', 'SH3_PUNCH', 0), 2: ('SNARE', 'SH3_SNARE', 0),
        3: ('CLAP', 'SH3_CLAP', 0), 4: ('RIM', 'SH3_RIM', 0), 7: ('SHAKER', 'SH3_SHAKER', 0),
        8: ('LOW TAIKO', 'SH3_TAIKO', -5), 9: ('TAIKO', 'SH3_TAIKO', 0), 10: ('HI TAIKO', 'SH3_TAIKO', 4),
        13: ('CRACK', 'SH3_CRACK', 0), 14: ('BELL', 'SH3_BELL', 0)}),
    ('NINJA KIT', 'KIT_FM', {
        0: ('KICK', 'ROS_KICK', 0), 1: ('BOOM', 'ROS_BOOM', -4), 2: ('SNARE', 'ROS_SNARE', 0),
        4: ('RIM', 'ROS_RIM', 0), 5: ('HAT', 'ROS_HAT', 0), 6: ('OPEN HAT', 'ROS_OPEN', 0),
        8: ('LOW TOM', 'ROS_TOM', -3), 9: ('MID TOM', 'ROS_TOM', 1), 10: ('HIGH TOM', 'ROS_TOM', 5)}),
    ('MOTAVIA KIT', 'KIT_FM', {
        0: ('KICK', 'PS4_KICK', 0), 1: ('PUNCH', 'PS4_PUNCH', 0), 2: ('SNARE', 'PS4_SNARE', 0),
        4: ('GHOST', 'PS4_GHOST', 0), 5: ('HAT', 'PS4_HAT', 0), 11: ('CRASH', 'PS4_CRASH', 0),
        13: ('SLAP', 'PS4_SLAP', 0)}),
]


def per_vgm(f):
    runs = {}
    cur = {'s': None, 'n': 0, 't0': 0, 't1': 0}

    def close():
        if cur['s'] is not None and cur['n'] >= 32:
            runs.setdefault(cur['s'], []).append((cur['n'], cur['t1'] - cur['t0']))
        cur['s'] = None
        cur['n'] = 0

    def on_dac(k, info, t):
        if k == 'seek':
            close()
            cur['s'] = info
            cur['t0'] = cur['t1'] = t
            return
        if k != 'byte' or cur['s'] is None:
            return
        if cur['n'] and t - cur['t1'] > 400:     # the stream stopped: the run is over
            close()
            return
        cur['n'] += 1
        cur['t1'] = t

    pcm, blocks, T = vgm.parse(f, on_dac=on_dac)
    close()
    starts = sorted(runs)
    out = []
    for i, s in enumerate(starts):
        nxt = starts[i + 1] if i + 1 < len(starts) else len(pcm)
        end = min(nxt, s + max(n for n, d in runs[s]))
        rates = [n * 44100.0 / d for n, d in runs[s] if d > 0 and n > 32]
        if end - s < 32 or not rates:
            continue
        out.append((bytes(pcm[s:end]), statistics.median(rates), len(runs[s])))
    return out


def game_samples(raw, tag):
    G = {}
    for f in sorted(glob.glob(os.path.join(raw, GAMES[tag], '*.vg*'))):
        try:
            got = per_vgm(f)
        except Exception as e:                    # a broken rip: leave it out, say so
            print('skip', f, e, file=sys.stderr)
            continue
        for b, rate, n in got:
            g = G.setdefault(b[:48], {'n': 0, 'tracks': set(), 'b': b, 'rates': []})
            g['n'] += n
            g['tracks'].add(os.path.basename(f))
            g['rates'].append(rate)
            if len(b) > len(g['b']):
                g['b'] = b
    if not G:
        sys.exit('no DAC samples found for %s in %s' % (tag, os.path.join(raw, GAMES[tag])))
    return sorted(G.values(), key=lambda g: -g['n'] * len(g['tracks']))


def shape(b, rate, start_ms, cut_ms):
    """unsigned bytes -> int8: begun at its onset, a run-on hit cut off, DC out, the tail faded, peak 127"""
    x = [v - 128 for v in b]
    i0 = 0
    if start_ms:
        i0 = int(rate * start_ms / 1000)
        while i0 < len(x) and abs(x[i0]) < 12:
            i0 += 1
    x = x[i0:]
    if cut_ms:
        pk = max(abs(v) for v in x)
        i = int(rate * cut_ms / 1000)
        while i < len(x) and abs(x[i]) < pk * 0.5:
            i += 1
        x = x[:max(32, i - int(rate * 0.002))]
    tail = sorted(x[-max(8, len(x) // 10):])
    dc = tail[len(tail) // 2]
    if abs(dc) <= 6:
        x = [v - dc for v in x]
    last = max(i for i, v in enumerate(x) if abs(v) > 2) + 1
    x = x[:last]
    fade = min(len(x) // 4, int(rate * 0.003))
    for k in range(fade):
        x[len(x) - fade + k] *= (fade - k) / float(fade + 1)
    pk = max(abs(v) for v in x) or 1
    return [max(-127, min(127, int(round(v * 127.0 / pk)))) for v in x], pk


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    raw = sys.argv[1]
    if '--list' in sys.argv:
        tag = sys.argv[sys.argv.index('--list') + 1]
        for r, g in enumerate(game_samples(raw, tag)[:40]):
            print('%-4s rank %2d  crc %08x  %5d Hz  %5d bytes  played %4d times in %2d tracks' % (
                tag, r, zlib.crc32(g['b'][:48]), int(statistics.median(g['rates'])), len(g['b']), g['n'], len(g['tracks'])))
        return
    gains = json.load(open(GAINS)) if os.path.exists(GAINS) else {}
    if '--cal' in sys.argv:                       # eng_test's FL_CAL: "D kit slot dB KIT_NAME" (dB to the target)
        names = {}
        for line in open(sys.argv[sys.argv.index('--cal') + 1]):
            p = line.split()
            if len(p) == 5 and p[0] == 'D':
                names[(p[4].replace('_', ' '), int(p[2]))] = float(p[3])
        for kname, base, slots in KITS:
            for s in slots:
                if (kname, s) in names:
                    key = '%s/%d' % (kname, s)
                    gains[key] = round(gains.get(key, 1.0) * 10 ** (names[(kname, s)] / 20.0), 4)
        json.dump(gains, open(GAINS, 'w'), indent=1, sort_keys=True)
    ranked = {}
    pcm = {}
    total = 0
    for key, (tag, rank, crc, start, cut) in SAMPLES.items():
        if tag not in ranked:
            ranked[tag] = game_samples(raw, tag)
        g = ranked[tag][rank]
        c = zlib.crc32(g['b'][:48])
        if crc and c != crc:
            sys.exit('%s: %s rank %d is a different sample (crc %08x, wanted %08x)' % (key, tag, rank, c, crc))
        rate = int(statistics.median(g['rates']))
        x, pk = shape(g['b'], rate, start, cut)
        pcm[key] = (x, rate, tag, rank, c)
        total += len(x)
    L = []
    L.append('/* fl_dacs.h: drum samples from Mega Drive games, as their sound drivers play them through the YM2612\'s DAC.')
    L.append(' * Generated by tools/dac_kits/dac_kits.py from the games\' VGM rips: do not edit. %d samples, %d bytes. */' % (len(pcm), total))
    L.append('#ifndef FL_DACS_H')
    L.append('#define FL_DACS_H')
    for key in SAMPLES:
        x, rate, tag, rank, c = pcm[key]
        L.append('/* %s: %s, rank %d (crc %08x), %d Hz, %d ms */' % (key, GAMES[tag], rank, c, rate, len(x) * 1000 // rate))
        L.append('static const int8_t DAC_%s[%d] = {' % (key, len(x)))
        for i in range(0, len(x), 24):
            L.append('    ' + ','.join(str(v) for v in x[i:i + 24]) + ',')
        L.append('};')
    for kname, base, slots in KITS:
        ident = 'SMP_' + kname.split()[0]
        L.append('/* %s: the sampled slots (the rest play %s) */' % (kname, base))
        L.append('static const fl_samp %s[FL_NDRUM] = {' % ident)
        for s in range(16):
            if s in slots:
                name, key, semis = slots[s]
                x, rate = pcm[key][0], pcm[key][1]
                gain = gains.get('%s/%d' % (kname, s), 1.0)
                L.append('    {"%s", DAC_%s, %d, %d, %d, %.4ff},' % (name, key, len(x), rate, semis, gain))
            else:
                L.append('    {0, 0, 0, 0, 0, 0},')
        L.append('};')
    L.append('#define FL_DAC_KITS \\')
    rows = []
    for kname, base, slots in KITS:
        rows.append('    {"%s", %s, 0, 1.0f, 0, 0.08f, 0, 0, K4(%%s), SMP_%s}' % (kname, base, kname.split()[0]))
    L.append(', \\\n'.join(r % KNOBS[k[0]] for r, k in zip(rows, KITS)))
    L.append('#endif')
    open(OUT, 'w').write('\n'.join(L) + '\n')
    print('wrote %s: %d samples, %d bytes' % (os.path.normpath(OUT), len(pcm), total))


# each kit's four knobs (no two alike within a kit; the jobs every sampled slot answers to)
KNOBS = {
    'SONIC KIT': 'PITCH, TONE, PUNCH, CRUNCH',
    'RAGE KIT': 'PITCH, PUNCH, DRIVE, TONE',
    'GUNSTAR KIT': 'PITCH, CRUNCH, PUNCH, TONE',
    'SHINOBI KIT': 'PITCH, TONE, DRIVE, PUNCH',
    'NINJA KIT': 'TONE, PITCH, CRUNCH, DRIVE',
    'MOTAVIA KIT': 'PITCH, DRIVE, TONE, CRUNCH',
}

if __name__ == '__main__':
    main()
