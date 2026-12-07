# opn_check: FMLOOP's Mega Drive sounds against the chip

FMLOOP's thirty Mega Drive sounds (`W_OPN` in `app/fl_engine.c`, patches in `app/fl_megasyn.h`) are a model of the
YM2612. This measures the model against [Nuked-OPN2](https://github.com/nukeykt/Nuked-OPN2), which reproduces the chip
gate by gate from its die, so "sounds like a Mega Drive" is a number and not an opinion.

    cd fmloop && sh tools/opn_check/run.sh [WORKDIR]

It fetches Nuked-OPN2 (LGPL 2.1, pinned to 1.0.9; not kept in this repository), plays every sound for a second at its
own register (bass C2, chords C4, lead C5) through the chip and through the engine, and prints, per sound, how far
apart the loudness curves, the attack, the release and the harmonics are (`measure.py` says what each column is).
`chip.c` takes `DUMP=file` to write each operator's envelope a sample, and `ours.c` the same a chunk: put the two side by
side to see where an envelope parts from the chip's.

The block and F-number are set as the games' sound drivers set them (the block is the octave, C near F-number 644),
because the key scaling of the envelopes depends on them.

## What it found (December 2026)

- **The attack curve.** The chip rounds each attack step up, a whole step at the least, so its attacks finish sooner than
  a pure "a sixteenth of what is left" curve. Ours crawled the last 2 dB: GOTHAM SWELL took 720 ms to come within 3 dB
  of full where the chip takes 550. Fixed (`u + 9` falls as the curve): the operators' envelopes now follow the chip's
  within a few of its 1024 steps (under half a dB) all through.
- **Feedback** matches the chip's scale (the mean of operator 1's last two outputs, 2^(fb-6) cycles at full) and its
  harmonics within about a dB for feedback up to 5. At 6 and 7 the chip goes chaotic, and there the one-sample loop
  at 44.1 kHz (the chip runs at 53.3 kHz) gives a different chaos: GUNSTAR WAH and THUNDER BELL are brighter than on a
  Mega Drive. Matching that would mean running the voice at the chip's rate.
- **Release**: kept faster than the chip's on purpose (no slower than rate 28, about two seconds), since some of the
  games' tones ring for ten seconds and a loop would pile them up.
- **The chip's 9-bit DAC**: each carrier reaches the DAC as 9 bits, which on quiet patches (GOTHAM SWELL, VANIA HARP)
  puts a grain of noise and distortion only 20-30 dB under the note; the Mega Drive 1's YM2612 adds its "ladder" step
  at zero. The engine is clean there. Not modelled yet: FMLOOP sets every sound to the same loudness, so the grain of a
  patch the games played quietly would come up with it.
- Between the two, harmonics are within 1.6 dB on average at 50 ms and 0.3 s.
