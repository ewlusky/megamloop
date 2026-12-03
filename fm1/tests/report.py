#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""After a host run (Dinghy's tests/host.c): what was heard and what was seen, as text for a log.

  report.py OUT SCRIPT [--brief]

Reads OUT.wav, OUT.log and OUT-<ms>.ppm. Prints the level every quarter second, suspected clicks (a single frame
that jumps out of its surroundings), and checks the script's own expectations:

  #expect sound A B      between A and B ms something is heard (RMS over -45 dBFS)
  #expect silent A B     between A and B ms nothing is (peak under 48)
  #expect out TEXT       the run printed TEXT (a save, a MIDI message out)
  #expect noclick A B    no suspected click between A and B ms

Without --brief it also prints three pictures as base64 PNG between "@@FILE name bytes" and "@@END" lines: the
screens the script asked for (one sheet), the wave form, a spectrogram. Exit code 1 when an expectation fails.
Needs numpy and Pillow.
"""
import base64
import io
import sys
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

FS = 44100


def emit(name, img):
    buf = io.BytesIO()
    img.save(buf, "PNG", optimize=True)
    data = buf.getvalue()
    print(f"@@FILE {name} {len(data)}")
    b = base64.b64encode(data).decode()
    for i in range(0, len(b), 100):
        print(b[i:i + 100])
    print("@@END")


def db(v):
    return -99.0 if v < 1.0 else round(20.0 * np.log10(v / 32768.0), 1)


def clicks(x):
    """frames that stand out of their surroundings: (time ms, jump, how many times the neighbourhood's own)"""
    if len(x) < 4096:
        return []
    d2 = np.abs(np.diff(x, 2))
    blk = 128
    n = len(d2) // blk
    m = d2[:n * blk].reshape(n, blk)
    top = m.max(axis=1)
    arg = m.argmax(axis=1)
    med = np.median(m, axis=1)
    found = []
    for i in range(1, n - 1):
        around = max(med[i - 1], med[i], med[i + 1]) + 40.0
        second = np.partition(m[i], -4)[-4]                 # a real click is one or two frames, not a burst
        if top[i] > 2500 and top[i] > 22 * around and top[i] > 3.0 * (second + 40.0):
            found.append((int((i * blk + arg[i]) * 1000 // FS), int(top[i]), round(float(top[i] / around), 1)))
    return found


def main():
    out, script = Path(sys.argv[1]), Path(sys.argv[2])
    brief = "--brief" in sys.argv
    name = out.name
    logp = Path(str(out) + ".log")
    log = logp.read_text(errors="replace") if logp.exists() else ""
    wavp = Path(str(out) + ".wav")
    ok = True
    if not wavp.exists():
        print(f"report {name}: FAIL no sound file (the run did not reach its end)")
        return 1
    with wave.open(str(wavp)) as w:
        raw = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2)
    x = raw[:, 0].astype(np.float64)
    stereo = float(np.max(np.abs(raw[:, 0].astype(np.int32) - raw[:, 1].astype(np.int32)))) if len(raw) else 0.0
    win = FS // 4
    rms, peak = [], []
    for i in range(0, len(x), win):
        seg = x[i:i + win]
        rms.append(db(float(np.sqrt(np.mean(seg * seg)))))
        peak.append(int(np.max(np.abs(seg))))
    ck = clicks(x)
    print(f"report {name}: {len(x) / FS:.2f} s, peak {int(np.max(np.abs(x))) if len(x) else 0}, "
          f"RMS {db(float(np.sqrt(np.mean(x * x)))) if len(x) else -99} dBFS, DC {float(np.mean(x)) if len(x) else 0:+.1f}, "
          f"L-R max {stereo:.0f}, frames at full scale {int(np.sum(np.abs(x) >= 32767))}")
    if not brief:
        print("  RMS dBFS per 250 ms: " + " ".join(f"{v:.0f}" for v in rms))
        print("  peak     per 250 ms: " + " ".join(str(v // 328) for v in peak) + "  (percent of full scale)")
    print(f"  suspected clicks: {len(ck)}" + ("" if not ck else "  " + ", ".join(f"{t} ms (jump {j}, x{r})" for t, j, r in ck[:16])))
    for t, j, r in ck[:6]:                          # the frames around the first few: a step, a spike, or a hit?
        d2 = np.abs(np.diff(x, 2))
        lo, hi = max(t * FS // 1000 - 300, 0), min(t * FS // 1000 + 300, len(d2))
        c = lo + int(np.argmax(d2[lo:hi])) + 1
        print(f"    at {t} ms: " + " ".join(str(int(v)) for v in x[max(c - 6, 0):c + 7]))

    def span(a, b):
        return x[int(a) * FS // 1000:int(b) * FS // 1000]

    for line in script.read_text().splitlines():
        if not line.startswith("#expect "):
            continue
        p = line.split(None, 2)
        kind, rest = p[1], (p[2] if len(p) > 2 else "")
        good, what = True, ""
        if kind in ("sound", "silent", "noclick"):
            a, b = [int(v) for v in rest.split()[:2]]
            seg = span(a, b)
            if kind == "sound":
                v = db(float(np.sqrt(np.mean(seg * seg)))) if len(seg) else -99.0
                good, what = v > -45.0, f"RMS {v} dBFS"
            elif kind == "silent":
                v = int(np.max(np.abs(seg))) if len(seg) else 0
                good, what = v < 48, f"peak {v}"
            else:
                hit = [c for c in ck if a <= c[0] <= b]
                good, what = not hit, f"{len(hit)} suspected"
        elif kind == "out":
            good, what = rest in log, "printed" if rest in log else "not printed"
        else:
            good, what = False, "unknown expectation"
        print(f"  {'ok  ' if good else 'FAIL'} expect {kind} {rest}: {what}")
        ok = ok and good

    if brief:
        return 0 if ok else 1

    # the screens, one sheet
    shots = sorted(out.parent.glob(name + "-*.ppm"), key=lambda p: int(p.stem.rsplit("-", 1)[1]))
    if shots:
        cols = min(len(shots), 5)
        rows = (len(shots) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * 248 + 8, rows * 264 + 8), (40, 40, 48))
        dr = ImageDraw.Draw(sheet)
        for i, p in enumerate(shots):
            ox, oy = 8 + (i % cols) * 248, 8 + (i // cols) * 264
            sheet.paste(Image.open(p).convert("RGB"), (ox, oy + 16))
            dr.text((ox, oy + 2), p.stem.rsplit("-", 1)[1] + " ms", fill=(255, 255, 255))
        emit(f"{name}-screens.png", sheet.quantize(64))

    # the wave form: the lowest and the highest of every column, a tick every second
    W, H = 1200, 96
    wavimg = Image.new("L", (W, H), 0)
    dr = ImageDraw.Draw(wavimg)
    if len(x):
        for c in range(W):
            seg = x[c * len(x) // W:max((c + 1) * len(x) // W, c * len(x) // W + 1)]
            lo, hi = float(seg.min()), float(seg.max())
            dr.line([(c, H // 2 - int(hi * (H // 2 - 1) / 32768)), (c, H // 2 - int(lo * (H // 2 - 1) / 32768))], fill=255)
        for s in range(0, int(len(x) / FS) + 1):
            c = int(s * FS * W / len(x))
            dr.line([(c, H - 6), (c, H - 1)], fill=128)
    emit(f"{name}-wave.png", wavimg.quantize(4))

    # a spectrogram: 0 .. 11 kHz upwards, 60 dB of range
    if len(x) > 4096:
        Wn, Hn, N = 900, 128, 1024
        hop = max((len(x) - N) // Wn, 1)
        window = np.hanning(N)
        cols = []
        for c in range(Wn):
            seg = x[c * hop:c * hop + N]
            if len(seg) < N:
                seg = np.pad(seg, (0, N - len(seg)))
            mag = np.abs(np.fft.rfft(seg * window))[:256]
            cols.append(mag.reshape(Hn, 2).mean(axis=1))
        s = 20.0 * np.log10(np.array(cols).T / (32768.0 * N / 4) + 1e-9)
        s = np.clip((s + 72.0) / 60.0, 0.0, 1.0)
        img = Image.fromarray((s[::-1] * 255).astype(np.uint8), "L")
        emit(f"{name}-spec.png", img.quantize(16))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
