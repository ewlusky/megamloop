#!/usr/bin/env python3
"""The YM2612 patches a Mega Drive game's VGM rip plays: at every key-on, the channel's registers as they are then.
    python3 vgmpatch.py <file.vgz> [...]   -> a JSON line for each distinct patch: its key-ons, blocks, LFO"""
import gzip, struct, sys, json, collections

def read_vgm(path):
    b = open(path, 'rb').read()
    if b[:2] == b'\x1f\x8b':
        b = gzip.decompress(b)
    if b[:4] != b'Vgm ':
        raise ValueError('not a VGM')
    ver = struct.unpack_from('<I', b, 8)[0]
    off = 0x40
    if ver >= 0x150:
        d = struct.unpack_from('<I', b, 0x34)[0]
        if d:
            off = 0x34 + d
    clock = struct.unpack_from('<I', b, 0x2C)[0] if ver >= 0x110 else struct.unpack_from('<I', b, 0x10)[0]
    return b, off, clock & 0x3FFFFFFF

SLOT = (0, 8, 4, 12)   # logical operator 1..4 -> register offset (the chip's S1 S3 S2 S4 layout)

def scan(path):
    b, i, clock = read_vgm(path)
    reg = [bytearray(256), bytearray(256)]
    t = 0
    lfo = 0
    hits = collections.OrderedDict()
    n = len(b)
    while i < n:
        c = b[i]
        if c in (0x52, 0x53):
            p, a, v = c - 0x52, b[i + 1], b[i + 2]
            reg[p][a] = v
            i += 3
            if p == 0 and a == 0x22:
                lfo = v
            if p == 0 and a == 0x28 and (v & 0xF0):
                ch = v & 7
                if ch in (3, 7):
                    continue
                port, cc = (1, ch - 4) if ch >= 4 else (0, ch)
                r = reg[port]
                if port == 0 and cc == 2 and (reg[0][0x27] & 0xC0):
                    pass   # channel 3 special mode: frequencies per operator (kept anyway)
                alg = r[0xB0 + cc] & 7
                fb = r[0xB0 + cc] >> 3 & 7
                ops = []
                for k in range(4):
                    o = cc + SLOT[k]
                    ops.append(dict(dt=r[0x30 + o] >> 4 & 7, mul=r[0x30 + o] & 15, tl=r[0x40 + o] & 127,
                                    ks=r[0x50 + o] >> 6, ar=r[0x50 + o] & 31, am=r[0x60 + o] >> 7, d1r=r[0x60 + o] & 31,
                                    d2r=r[0x70 + o] & 31, sl=r[0x80 + o] >> 4, rr=r[0x80 + o] & 15, ssg=r[0x90 + o] & 15))
                fnum = (r[0xA4 + cc] & 7) << 8 | r[0xA0 + cc]
                blk = r[0xA4 + cc] >> 3 & 7
                pan = r[0xB4 + cc]
                carriers = {0: [3], 1: [3], 2: [3], 3: [3], 4: [1, 3], 5: [1, 2, 3], 6: [1, 2, 3], 7: [0, 1, 2, 3]}[alg]
                key = (alg, fb) + tuple((o['dt'], o['mul'], None if k in carriers else o['tl'], o['ks'], o['ar'], o['am'],
                                         o['d1r'], o['d2r'], o['sl'], o['rr'], o['ssg']) for k, o in enumerate(ops))
                h = hits.get(key)
                if h is None:
                    h = hits[key] = dict(alg=alg, fb=fb, ops=ops, n=0, tl_car=[], blk=[], ams=set(), pms=set(), lfo=set())
                h['n'] += 1
                h['tl_car'].append(min(ops[k]['tl'] for k in carriers))
                h['blk'].append(blk)
                h['ams'].add(pan >> 4 & 3); h['pms'].add(pan & 7); h['lfo'].add(lfo)
            continue
        if c == 0x61: t += struct.unpack_from('<H', b, i + 1)[0]; i += 3; continue
        if c in (0x62, 0x63): t += 735 if c == 0x62 else 882; i += 1; continue
        if c == 0x66: break
        if c == 0x67:
            sz = struct.unpack_from('<I', b, i + 3)[0] & 0x7FFFFFFF; i += 7 + sz; continue
        if 0x70 <= c <= 0x7F: t += (c & 15) + 1; i += 1; continue
        if 0x80 <= c <= 0x8F: t += c & 15; i += 1; continue
        if c == 0x50: i += 2; continue
        if c == 0x4F: i += 2; continue
        if 0x30 <= c <= 0x3F: i += 2; continue
        if 0x40 <= c <= 0x4E: i += 3; continue
        if 0x51 <= c <= 0x5F: i += 3; continue
        if 0xA0 <= c <= 0xBF: i += 3; continue
        if 0xC0 <= c <= 0xDF: i += 4; continue
        if c == 0xE0: i += 5; continue
        if 0xE1 <= c <= 0xFF: i += 5; continue
        if c in (0x90, 0x91, 0x95): i += 5 if c != 0x95 else 5; continue
        if c in (0x92,): i += 6; continue
        if c in (0x93,): i += 11; continue
        if c in (0x94,): i += 2; continue
        i += 1
    return hits, t

if __name__ == '__main__':
    for p in sys.argv[1:]:
        hits, t = scan(p)
        for k, h in hits.items():
            out = dict(file=p, alg=h['alg'], fb=h['fb'], ops=h['ops'], n=h['n'], tl_car_min=min(h['tl_car']),
                       tl_car_max=max(h['tl_car']), blk=sorted(set(h['blk'])), ams=sorted(h['ams']), pms=sorted(h['pms']),
                       lfo=sorted(h['lfo']))
            print(json.dumps(out))
