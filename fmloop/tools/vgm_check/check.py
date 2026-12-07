#!/usr/bin/env python3
"""FMLOOP's thirty Mega Drive sounds (tools/megasyn.json, from Mega Synthesis) against their games' own VGM rips.

    python3 tools/vgm_check/check.py <folder of the rips, one folder a game>

For each sound: the game's patches that match it in every register Mega Synthesis carries (algorithm, feedback, and
each operator's MUL, the modulators' TL, AR, D1R, D2R, RR, SL, KS), how often the game plays them, and the detune
(DT) they have there, which must be the sound's "dt" in megasyn.json. Also what the game does that the patch does not
say: the chip's LFO vibrato (PMS) and tremolo (AMS), SSG-EG, the octave blocks it plays in. Fails when a sound has no
match in its game, or its "dt" is not the game's."""
import collections, glob, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vgmpatch import scan

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = {'Mega Man': 'Mega Man - The Wily Wars', 'Castlevania Bloodlines': 'Castlevania - Bloodlines',
        'Rockman X3': 'Rockman X3', 'Gunstar Heroes': 'Gunstar Heroes', 'Phantasy Star IV': 'Phantasy Star IV',
        'Thunder Force IV': 'Thunder Force IV', 'Revenge of Shinobi': 'Revenge of Shinobi', 'Shinobi III': 'Shinobi III',
        'Streets of Rage 2': 'Streets of Rage 2', 'Sonic the Hedgehog 2': 'Sonic the Hedgehog 2', 'Sparkster': 'Sparkster',
        'Ristar': 'Ristar'}
CAR = {0: [3], 1: [3], 2: [3], 3: [3], 4: [1, 3], 5: [1, 2, 3], 6: [1, 2, 3], 7: [0, 1, 2, 3]}
LFO_HZ = (3.98, 5.56, 6.02, 6.37, 6.88, 9.63, 48.1, 72.2)


def folder(raw, src):
    game, track = src.split('/')[:2]
    g = (('Batman - Revenge of the Joker' if 'Revenge of the Joker' in track else 'Batman (Genesis)')
         if game == 'Batman' else GAME[game])
    found = [d for d in glob.glob(os.path.join(raw, '*')) if os.path.basename(d).startswith(g)]
    return found[0] if found else None


def sdt(r):
    return -(r & 3) if r & 4 else r & 3


def same(p, h):
    b = p['opn']
    if b[0] != h['alg'] or b[1] != h['fb']:
        return False
    for k in range(4):
        m2, _, tl, ar, d1r, d2r, rr, sl, ks = b[2 + 9 * k:11 + 9 * k]
        g = h['ops'][k]
        if (m2 // 2 if m2 != 1 else 0, ar, d1r, d2r, rr, sl, ks) != (g['mul'], g['ar'], g['d1r'], g['d2r'], g['rr'],
                                                                      g['sl'], g['ks']):
            return False
        if k not in CAR[b[0]] and tl != g['tl']:
            return False
    return True


def main(raw):
    picks = json.load(open(os.path.join(HERE, '..', 'megasyn.json')))
    bad = 0
    for part in ('bass', 'chords', 'lead'):
        for p in picks[part]:
            fd = folder(raw, p['from'])
            dts, n, files, blk, pms, lfo, ssg = collections.Counter(), 0, set(), collections.Counter(), set(), set(), set()
            for f in sorted(glob.glob(os.path.join(fd, '*.vgz'))) if fd else []:
                for h in scan(f)[0].values():
                    if same(p, h):
                        dts[tuple(sdt(o['dt']) for o in h['ops'])] += h['n']
                        n += h['n']
                        files.add(f)
                        blk.update(h['blk'])
                        pms |= set(h['pms'])
                        lfo |= {v for v in h['lfo'] if v & 8}
                        ssg |= {o['ssg'] for o in h['ops'] if o['ssg'] & 8}
            if not n:
                print('%s %-13s no patch of %s matches it' % (p['id'], p['name'], fd and os.path.basename(fd)))
                bad += 1
                continue
            dt = list(dts.most_common(1)[0][0])
            ok = dt == p.get('dt')
            bad += not ok
            extra = []
            if max(pms):
                extra.append('vibrato PMS %s at %s Hz' % ('/'.join(str(x) for x in sorted(pms)),
                                                          '/'.join('%.2f' % LFO_HZ[v & 7] for v in sorted(lfo))))
            if ssg:
                extra.append('SSG-EG')
            print('%s %-13s %s, DT %s%s: %d key-ons in %d tracks, blocks %s%s' % (
                p['id'], p['name'], 'matches' if ok else 'DT DIFFERS', dt, '' if ok else ' (json %s)' % p.get('dt'),
                n, len(files), '-'.join(str(b) for b in (min(blk), max(blk))), '; ' + ', '.join(extra) if extra else ''))
    print('vgm_check: %s' % ('every sound is its game\'s patch' if not bad else '%d sounds differ' % bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
