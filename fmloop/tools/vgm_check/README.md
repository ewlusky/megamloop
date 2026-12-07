# vgm_check: FMLOOP's Mega Drive sounds against the games themselves

FMLOOP's thirty Mega Drive sounds came from Mega Synthesis, a set of tones taken from Mega Drive game music for
Sonicware's Liven synths. `opn_check` says how close our engine plays those patches to the chip; this says whether the
patches are the games' own. It reads the games' VGM rips (every write the game's sound driver made to the YM2612, as
vgmrips.net packs them), takes the channel's registers at every key-on, and finds each of our sounds among them.

    cd fmloop && sh tools/vgm_check/run.sh [WORKDIR]

It fetches the fourteen games' packs from the Internet Archive's "VGM_Genesis-Mega Drive" collection (not kept in this
repository), or takes a folder of them: `python3 tools/vgm_check/check.py <folder>`.

## What it found (December 2026)

- **Every sound is its game's patch.** All thirty match a patch their game plays, register for register (algorithm,
  feedback, each operator's multiple, the modulators' levels, the four rates, the sustain level, the key scaling), and
  in every case the game uses exactly one detune for it.
- **The detune was read wrongly.** Mega Synthesis does not store the chip's detune as it is: its 3 is the chip's 0, 2
  is -1, 1 is -2, -1 is +2, -2 is +3, and 0 is -3 or (MOTAVIA) +1. Read as the chip's own, every one of the 30 sounds had
  a wrong detune on some operator, and 21 had +3 where the game has 0. Each sound's `dt` in `tools/megasyn.json` is now the game's own,
  and `tools/megasyn.py` reads the files the measured way. The engine's detune is now the chip's too: a number of the
  chip's frequency steps that grows with the key (Nuked-OPN2's table), where it was a fixed 0.03 % a step.
- **What the games do that a patch does not say.** GOTHAM BASS and GOTHAM LEAD always play with the chip's own vibrato
  (PMS 4, about 14 cents, at 6.0 and 6.9 Hz), THUNDER WAH on some notes (PMS 6, about 40 cents), STREETS PAD and
  STREETS LEAD now and then. No sound uses SSG-EG. Several are played lower than FMLOOP plays them (SHINOBI KEYS in
  blocks 1 to 3, RISTAR LEAD in 2 and 3).
