#!/usr/bin/env python3
"""Compares FMLOOP's W_OPN sounds with the chip (run.sh makes the renders). For each sound, the chip as a YM3438 (ref)
against our engine (eng), both normalised to their own loudest moment:
  env     mean gap between the two loudness curves (10 ms steps, dB, where either is above -50 dB)
  atk     ms to come within 3 dB of the loudest
  .3s .9s loudness then, dB below the loudest
  rel     ms after the key is let go to fall 30 dB (-1: not within 0.6 s)
  harm    mean gap between the harmonics (in half steps of the note, so a MUL of one half counts), dB, at 50 ms,
          0.3 s and 0.9 s
  bright  our spectral centroid over the chip's, at the same moments
  level   the chip's loudness (0.1-0.4 s) against its full scale, and ours, dBFS (ours is set by each sound's .level)
"""
import sys
import numpy as np
from scipy.signal import resample_poly

D = sys.argv[1] if len(sys.argv) > 1 else 'r'
FS_CHIP, SR = 7670453 / 144, 44100
NOTE = {'B': 36, 'C': 60, 'L': 72}
names = [l.strip() for l in open(D + '/names.txt') if l.strip()]
ids = [g + str(i) for g in 'BCL' for i in range(10)]


def load(kind, pid):
    x = np.fromfile('%s/%s_%s.f32' % (D, kind, pid), dtype=np.float32).astype(float)
    return x if kind == 'eng' else resample_poly(x, 441, 533)       # 53,267 Hz to 44,100 (within 0.06 %)


def env(x, hop=441):
    n = len(x) // hop
    e = 20 * np.log10(np.sqrt((x[:n * hop].reshape(n, hop) ** 2).mean(1)) + 1e-12)
    return e - e.max()


def spectrum(x, t):
    N = 4096
    s = x[int(t * SR):int(t * SR) + N]
    s = s - s.mean()
    return np.abs(np.fft.rfft(s * np.hanning(N))), np.fft.rfftfreq(N, 1 / SR)


def harm(x, t, f0, nh=24):
    S, f = spectrum(x, t)
    h = np.array([S[max(int(round(k * f0 / 2 * 4096 / SR)) - 2, 0):int(round(k * f0 / 2 * 4096 / SR)) + 3].max()
                  if k * f0 / 2 < SR / 2 - 200 else 0.0 for k in range(1, nh + 1)])
    return np.maximum(20 * np.log10(h / (h.max() + 1e-12) + 1e-6), -50)


def centroid(x, t):
    S, f = spectrum(x, t)
    return (S ** 2 * f).sum() / ((S ** 2).sum() + 1e-12)


def attack(e):
    return int(np.argmax(e > -3)) * 10


def release(e):
    k = int(np.argmax(e[100:] < e[99] - 30))
    return k * 10 if k > 0 else -1


print('id  sound           env   atk chip/ours   .3s chip/ours  .9s chip/ours   rel chip/ours   harm .05 .3 .9'
      '    bright .05 .3 .9   level chip ours')
tot_env, tot_h = [], []
for pid, nm in zip(ids, names):
    f0 = 440 * 2 ** ((NOTE[pid[0]] - 69) / 12)
    a, b = load('ref', pid), load('eng', pid)
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    ea, eb = env(a), env(b)
    m = (ea > -50) | (eb > -50)
    de = float(np.mean(np.abs(np.maximum(ea, -60) - np.maximum(eb, -60))[m]))
    hd, br = [], []
    for t in (0.05, 0.3, 0.9):
        ha, hb = harm(a, t, f0), harm(b, t, f0)
        sel = (ha > -40) | (hb > -40)
        hd.append(float(np.mean(np.abs(ha - hb)[sel])) if sel.any() else 0.0)
        br.append(centroid(b, t) / max(centroid(a, t), 1.0))
    la = 20 * np.log10(np.sqrt(np.mean(a[int(.1 * SR):int(.4 * SR)] ** 2)) / 765 + 1e-12)   # 765: a full carrier
    lb = 20 * np.log10(np.sqrt(np.mean(b[int(.1 * SR):int(.4 * SR)] ** 2)) + 1e-12)
    tot_env.append(de)
    tot_h += hd[:2]
    print('%-3s %-14s %4.1f   %4d/%-4d    %6.1f/%-6.1f %6.1f/%-6.1f  %5d/%-5d    %4.1f %4.1f %4.1f    %4.2f %4.2f %4.2f'
          '   %6.1f %6.1f' % (pid, nm, de, attack(ea), attack(eb), max(ea[30], -99), max(eb[30], -99), max(ea[90], -99),
                             max(eb[90], -99), release(ea), release(eb), hd[0], hd[1], hd[2], br[0], br[1], br[2], la, lb))
print('mean: loudness curves %.2f dB apart, harmonics (50 ms, 0.3 s) %.2f dB' % (np.mean(tot_env), np.mean(tot_h)))
