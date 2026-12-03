# LOOPTRON, FM-1 edition

LOOPTRON as a firmware of its own for the M-VAVE FM-1: the chiptune loop station runs inside the FM-1. No computer and
no VIBE FM are needed to play it. It is a separate build from the LOOPTRON Vibe in this repository (MIT): the same
idea and the same rules for the loops, written again in whole numbers for the FM-1's chip.

**Status: 0.9, not yet tried on a real FM-1.** It is tested on a computer (Dinghy's host harness runs the firmware
unchanged, scripts press the keys) and its package is built on GitHub. Installing any firmware on an FM-1 is at your
own risk; the way back is under "Getting back".

What it is: four tracks, each with a chip sound of its own (pulse waves, the triangle, noise, two 4-bit wave tables,
twelve drums), with glide on legato notes, a vibrato that comes in late, arpeggios and a chip echo. You play on the
FM-1's keys and loop it, layer on layer, the way you would on a loop pedal. Sixteen punch-in effects on the black and
white keys behind FX. Eight songs are kept in the FM-1, and the last one is there again at power-on.

One thing is different from the Vibe, and it is what makes it fit. The FM-1 has no audio input and a third of a
megabyte to spare, which would be a few seconds of tape. So a loop here is kept as what you played (which key went
down and up, and when), not as sound. A loop can be a minute and a half long, costs four bytes a key press, stays as
clean as the voice that plays it, and you can change its tempo or its sound afterwards.

## The first minute

1. Press **LFO** (track 3, CHIP DRUMS), then **REC**: the track says READY. Play a beat on the keys; the take starts
   with your first hit. Press **REC** again when the bar is over. That first loop sets the length; the tempo it makes
   shows top right.
2. Press **ENV** (track 2, TRI BASS), **REC**, play a bass line, **REC**. LOOPTRON rounds the take to the first loop
   (a quarter, a half, one, two, three, four, six or eight times as long), so it always lines up. A take you stop
   early records on until that length is full (CLOSE).
3. Press **SEL** (track 1, HERO LEAD). Hold long notes and hear the vibrato come in late; play legato for the glide.
4. Press **EDIT** (track 4, CHORD ARP). Hold two or three keys and they arpeggiate.
5. Hold **FX** and press black keys: the loops stutter, reverse, slow down. Let go and they snap back.
6. **REC** on a track that plays: overdub on, off. **REC held**: undo, again: redo.

## The panel

| | |
| --- | --- |
| Keys | Play the sound of the selected track. OCT- and OCT+ move them by octaves (each sound remembers its own). |
| SEL, ENV, LFO, EDIT | The four tracks. A tap selects one. A tap on the selected one mutes it, another brings it back. |
| REC | On an empty track: READY, and the take starts with your first note. REC again ends it. On a loop: overdub on, off. Held: undo, again redo. SAVE + REC: the track is empty again. |
| PLAY | Every loop from the top, or stop. |
| FX held | The keys are the punch-in effects. Black keys, left to right: LOOP 1/4, 1/8, 1/16, 1/32, TRIPLET, BUZZ, REVERSE, SCRATCH, TAPE STOP, HALF, DOUBLE. The first five white keys: GATE, LOW-PASS, HI-PASS, CRUSH, ECHO. OCT- and OCT+ are the two sweeps as well. A short press latches an effect (press it again to let it go), a long press keeps it on while held. |
| FX tapped | The FX page. Tapped again there: all latches off. |
| SELECT (knob) | The tempo of all the loops. They keep their pitch. |
| PRESETS | The sound of the selected track (12). |
| ALGORITHM | The song (8). |
| HOME | The LOOP page: KNOB 1 to 4 are the levels of the four tracks. Held: the song comes back as it was kept. |
| SEQ | The SOUND page, again: ENV. |
| ARP | The ARP page, again: VIBRATO. |
| GLO | SETUP. |
| SAVE held | Keeps the song: the four loops, their sounds, the tempo. It goes to flash when the loops stand and nothing sounds (the light is on until then). |

The pages and their knobs:

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| LOOP | TRK 1 (the level of track 1) | TRK 2 | TRK 3 | TRK 4 |
| SOUND | WAVE (PULSE 12, 25, 50, TRI, NOISE, METAL, WAVE A, WAVE B, DRUMS) | GLIDE | SWEEP (a fall from that many semitones up) | ECHO |
| ENV | ATTACK | DECAY | SUSTAIN | RELEASE |
| ARP | ARP (OFF, HELD, MAJOR, MINOR, OCTAVE, FIFTH) | SPEED | OCTAVE | |
| VIBRATO | DELAY | DEPTH | RATE | |
| FX | ECHO (feedback) | TIME | RESO | SWEEP |
| SETUP | AFTER a take (PLAY, or straight on to DUB) | FX ON (the LOOPS, or ALL: the keys too) | MIDI (the channel) | OUT (KEYS: the keys go out as MIDI notes) |

The twelve sounds: HERO LEAD, PULSE LEAD, THIN LEAD, TRI BASS, PULSE BASS, CHORD ARP, OCTAVE ARP, WAVE PAD, WAVE BELL,
PEW ZAP, NOISE FX, CHIP DRUMS. On CHIP DRUMS every key of the octave is a drum: C kick, C# rim, D snare, D# clap,
E low tom, F mid tom, F# closed hat, G high tom, G# pedal hat, A crash, A# open hat, B laser.

The sounds that play one note at a time (all but the pads and bells) keep a voice for each of three layers of a loop,
so an overdub does not cut the notes under it. The pads, the bells and the drums play three notes at once on a track.
A track holds 500 notes.

MIDI in (USB or the TRS jack): notes play the selected track's sound, with velocity, pitch bend, the mod wheel
(vibrato) and the sustain pedal. CC 20 to 34 are the knobs of the pages SOUND, ENV, ARP and VIBRATO in order, CC 40 to
43 the four levels. A program change 1 to 12 calls a sound. With OUT set to KEYS, the panel's keys go out as notes.

## Install

1. Connect the FM-1 to a computer by USB (a data cable) and switch it on. Close other tabs and apps that use MIDI.
2. Open <https://evanlusky.com/fm1/native/> in Chrome or Edge (Web MIDI is needed), press **Install** on LOOPTRON,
   then **Write it**, and allow MIDI when the browser asks. The same page has **Try it**, which runs the package in
   the FM-1 emulator in the browser, and **Check**, which only reads what is on the FM-1.
   Without the page: Dinghy's `tools/fm1_install.py looptron-fm1-0.9.fwsc`.
3. Wait until it says Done and the FM-1 restarts by itself (about two minutes). Do not unplug it while it writes.
   An install that was cut off goes on where it stopped: replug and press Install again.

## Getting back

- Any other firmware installs over LOOPTRON the same way, from the [FM-1 Firmware Hub](https://thefirmwarehub.com) or
  any web installer: the updater is Dinghy's and always answers.
- If the FM-1 does not start: hold **OCT-** while switching it on. That is the USB rescue: no sound, only the updater.
  Install any firmware from there. Two crashes at boot lead there by themselves.

## Build

`fm1/build.sh host` runs the firmware on a computer (a C compiler, Python 3 with numpy and Pillow): the scripts in
`fm1/tests/scripts/` press the keys, `fm1/tests/report.py` says what was heard and seen.

`fm1/build.sh` builds the package, `fm1/out/looptron-fm1-<version>.fwsc`. It fetches Dinghy at a pinned commit, lays
`fm1/src/` and the generated tables over it and runs Dinghy's own build, which needs JieLi's Linux toolchain and three
files of JieLi's AC79 SDK (Dinghy's README says where they come from). `.github/workflows/fm1-build.yml` does all of
that on GitHub. The package identity is `FM-1_952`.

## Credits and licence

This folder is GPL-3.0-only (`LICENSE`), because the firmware is built on Dinghy. The Vibe in the repository's root
stays MIT.

- [Dinghy](https://github.com/zvenson/dinghy) by zvenson (GPL-3.0-only): the platform under this firmware, itself
  based on [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments) as
  [SLOOP](https://github.com/isod89/sloop-fm1) (isod89) carries it, with the kit from OberVave. Dinghy's
  `LICENSING.md` lists everyone whose work is in it. It is fetched at build time and not copied into this repository.
- The punch-in effects are the ones of the PIKOVIBE FM-1 edition (github.com/ewlusky/pikovibe, `fm1/`).
- Every sound is made by the firmware's own voice. No samples are in it.

"M-VAVE" and "FM-1" belong to their owners. This firmware is not made or endorsed by them.
