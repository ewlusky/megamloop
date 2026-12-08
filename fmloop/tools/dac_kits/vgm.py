# Minimal VGM reader (used by dac_kits.py): YM2612 writes, PSG writes, and the DAC stream (drum samples).
import gzip, struct, sys, os, glob, json, collections

def load(path):
    d = open(path, 'rb').read()
    if d[:2] == b'\x1f\x8b':
        d = gzip.decompress(d)
    assert d[:4] == b'Vgm ', path
    return d

def parse(path, on_ym=None, on_psg=None, on_dac=None, on_wait=None):
    """Walks a VGM. Callbacks: on_ym(port, addr, val, t), on_psg(val, t), on_dac(kind, info, t)."""
    d = load(path)
    ver = struct.unpack_from('<I', d, 8)[0]
    off = 0x40
    if ver >= 0x150:
        do = struct.unpack_from('<I', d, 0x34)[0]
        if do:
            off = 0x34 + do
    t = 0
    pcm = bytearray()       # data blocks of type 0x00 concatenated
    blocks = []             # (start, length) of each type-0 block
    pcm_pos = 0
    streams = {}
    i = off
    n = len(d)
    while i < n:
        c = d[i]
        if c == 0x66:
            break
        if c == 0x67:
            tt = d[i + 2]; sz = struct.unpack_from('<I', d, i + 3)[0] & 0x7fffffff
            if tt == 0x00:
                blocks.append((len(pcm), sz))
                pcm += d[i + 7:i + 7 + sz]
            i += 7 + sz
            continue
        if c == 0x52 or c == 0x53:
            if on_ym: on_ym(c - 0x52, d[i + 1], d[i + 2], t)
            i += 3; continue
        if c == 0x50:
            if on_psg: on_psg(d[i + 1], t)
            i += 2; continue
        if c == 0x4F:
            i += 2; continue
        if c == 0x61:
            t += struct.unpack_from('<H', d, i + 1)[0]; i += 3; continue
        if c == 0x62: t += 735; i += 1; continue
        if c == 0x63: t += 882; i += 1; continue
        if 0x70 <= c <= 0x7F: t += (c & 15) + 1; i += 1; continue
        if 0x80 <= c <= 0x8F:
            if on_dac: on_dac('byte', (pcm_pos, pcm[pcm_pos] if pcm_pos < len(pcm) else 0x80), t)
            if on_ym: on_ym(0, 0x2A, pcm[pcm_pos] if pcm_pos < len(pcm) else 0x80, t)
            pcm_pos += 1
            t += c & 15; i += 1; continue
        if c == 0xE0:
            pcm_pos = struct.unpack_from('<I', d, i + 1)[0]
            if on_dac: on_dac('seek', pcm_pos, t)
            i += 5; continue
        if c == 0x90: i += 5; continue
        if c == 0x91: i += 5; continue
        if c == 0x92:
            s = d[i + 1]; streams.setdefault(s, {})['freq'] = struct.unpack_from('<I', d, i + 2)[0]; i += 6; continue
        if c == 0x93:
            s = d[i + 1]; a = struct.unpack_from('<I', d, i + 2)[0]; mode = d[i + 6]; ln = struct.unpack_from('<I', d, i + 7)[0]
            if on_dac: on_dac('stream', (a, mode, ln, streams.get(s, {}).get('freq', 0)), t)
            i += 11; continue
        if c == 0x94: i += 2; continue
        if c == 0x95:
            s = d[i + 1]; b = struct.unpack_from('<H', d, i + 2)[0]
            if on_dac and b < len(blocks):
                st, ln = blocks[b]
                on_dac('stream', (st, 0x80, ln, streams.get(s, {}).get('freq', 0)), t)
            i += 5; continue
        # other chips' commands: skip by length
        if 0x30 <= c <= 0x3F: i += 2; continue
        if 0x40 <= c <= 0x4E: i += 3; continue
        if 0xA0 <= c <= 0xBF: i += 3; continue
        if 0xC0 <= c <= 0xDF: i += 4; continue
        if 0xE1 <= c <= 0xFF: i += 5; continue
        if 0x51 <= c <= 0x5F: i += 3; continue
        raise ValueError('cmd %02x at %x in %s' % (c, i, path))
    return pcm, blocks, t
