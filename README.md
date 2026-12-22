# FMLOOP

A chip band in a loop pedal, for the **VIBE FM** and the **FM-1**. Four parts (drums, bass, chords, lead) live on
the screen as pixel creatures. You play, press REC, and keep playing: the loop closes on the bar by itself, and you
stack layers on top or just noodle over it. Chord keys that light up what fits, progressions, sections A, B and C
with fills, odd meters, a Mega Man lead with late vibrato and glide, and punch-in effects you can lock.

![FMLOOP on the VIBE FM, the stage: a NEW BAND, DISCO, has just come in under a loop of the lead](fmloop/vibe/stage.png)

Watch: [fmloop/vibe/fmloop-in-60-seconds.mp4](fmloop/vibe/fmloop-in-60-seconds.mp4) (58 s, sound and picture straight
from the 2.10.2 firmware, played with the mouse): PLAY, the lead on the keys, a loop, INTENSITY down to the kick and back,
NEW BAND by a click and by a drag, a guitar into the TAPE (synthesised for the video), the effects, and a click on the
lead's sound.

| Edition | Where | Manual |
| --- | --- | --- |
| **VIBE FM** 2.10.2: NEW BAND (click it, or hold PLAY), INTENSITY, the TAPE (a loop of a guitar or a voice from IN 1), MIDI out and the rear jacks (CV, GATE, CLK IN) | `fmloop/vibe/` | [fmloop/vibe/README.md](fmloop/vibe/README.md) |
| **FM-1** 2.5.1 (native, on fm1-base: both cores, the sound's code in RAM, stereo in headphones, a room of eight lines and a look-ahead limiter, NEW BAND and PICK A BAND, layers that fade like tape, an erase head, the Mega Drive chip's SSG-EG and LFO as effects, USB MIDI out, a voice of its own for the built-in speaker) | `fmloop/` | [fmloop/README.md](fmloop/README.md) |

Both are built from the same player, sounds and picture (`fmloop/app/`). The VIBE FM edition is a `.wasm` made
with the [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk); the FM-1 edition is a `.fwsc` package made on
GitHub Actions.

*Built with the VIBE FM SDK.* The sounds are made by the firmware, except six drum kits played from 8-bit samples.

**Try it:** [play FMLOOP in your browser](https://play.thefirmwarehub.com/?fw=fmloop-vibe), in Chrome or Edge. The
link opens the VIBE FM Playground with FMLOOP loaded, and PLAY starts the band. For the VIBE FM plugin, put
`fmloop.zip` from the [newest release](https://github.com/ewlusky/megamloop/releases/latest) in it; the `fmloop.wasm`
beside it loads in the Playground too, with "Load your own .wasm". **On one page:** every control and page is in
[fmloop/vibe/cheatsheet.md](fmloop/vibe/cheatsheet.md).

**LOOPTRON**, FMLOOP's forerunner on the VIBE FM, a loop station that records audio on four tape tracks, still lives
at the top of this repository (`main.c`, `lt_engine.c`, and `fm1/`, its first FM-1 edition). Its manual is
[LOOPTRON.md](LOOPTRON.md).
