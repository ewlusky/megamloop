# dac_kits: the games' own drums

**A private build only.** `dac_kits.py` cuts the drum samples Mega Drive games play through the YM2612's DAC out of
your own VGM rips and writes `app/fl_dacs.h`: the samples as signed 8-bit, and six sampled kits (SONIC, RAGE,
GUNSTAR, SHINOBI, NINJA from Revenge of Shinobi, MOTAVIA from Phantasy Star IV) that an FM-1 build appends to its kit
list when the file is there. The file is in `.gitignore` and must never be committed or published: the samples are
the games', and the hub and the contest take no samples you do not own. Without it (the public builds, and always
the VIBE edition) there are no sampled kits.

    python3 tools/dac_kits/dac_kits.py RAW_DIR              # write app/fl_dacs.h
    python3 tools/dac_kits/dac_kits.py RAW_DIR --list GUN   # a game's samples by rank, to pick from
    FL_CAL=/tmp/cal.txt eng_test /tmp/wav                   # each drum's dB from its slot's target
    python3 tools/dac_kits/dac_kits.py RAW_DIR --cal /tmp/cal.txt   # fold that into gains.json and write again

`RAW_DIR` holds one folder per game, named as in `GAMES` (the vgmrips packs, as archive.org's item
`vgm_genesis-mega-drive` has them).

How a sample is found: in a VGM each DAC seek (command 0xE0) is where the driver starts a sample in that track's PCM
bank. A sample runs to the next start, or to where the longest run played from it ends; the same first 48 bytes in
other tracks are the same sample. Rank 0 is the sample the game plays most often, in the most tracks. The rate is the
median rate the driver played it at. Each pick names its game, rank and the CRC of its first 48 bytes, so a different
rip set cannot put a different sound under the same rank.

Shaping: begun at its onset, a second hit the driver ran on into cut off, DC out, the last 3 ms faded, peak 127.
Streets of Rage 2's own hats are left out: the game plays them 5 steps loud (two bits of noise).

In the engine a sample plays at its game's rate, held between points as the DAC held them, with a pole at 0.45 of the
rate for the console's output filter. PITCH moves the rate, TONE darkens below halfway (the drum bus) and sharpens the
steps above it, PUNCH, CRUNCH and DRIVE work on the drum bus as for every kit. `gains.json` sets each slot to the same
peak as the synth kits' (eng_test checks it to 1.5 dB).
