# FMLOOP: the way back to the VIBE FM

FMLOOP was built for the FM-1 first, in a shape that lets the VIBE FM edition (LOOPTRON, at the top of this
repository) take it over later. This page says what moves as it is, what needs a second look, and what the VIBE FM
has that the FM-1 does not.

**Built: FMLOOP for the VIBE FM 2.0.0 is in [`vibe/`](../vibe/README.md).** It took way 1 of "The picture" (the
FM-1's picture at 1:1 on the left of the screen, three times as large on the stage) and kept the engine at 44.1 kHz
with a converter to the host's rate, in place of making the rate a value. Sections are on F1 to F4, the twelve
first effects on pads 5 to 16, and it adds what this page did not plan: the TAPE, a loop of IN 1 in whole bars. The
rest of this page is the plan as it was written.

## What moves as it is

Four files know nothing of the FM-1. They take key presses with a time, and give samples, light masks and pixels:

| File | Takes | Gives | On the VIBE FM |
| --- | --- | --- | --- |
| `fl_engine.c` | notes, knobs, effects | stereo samples, a block at a time | called from `vibe_on_audio` |
| `fl_music.c` | key, scale, degree, changes | chords, progressions, beats, lines | as it is |
| `fl_seq.c` | keys and buttons with their millisecond, encoder clicks | what to play; the lights; the song as bytes | fed from `vibe_on_event` |
| `fl_view.c` | the player's state | 240 x 240 pixels in four bands | see "The picture" below |

`app.c` is the only file that talks to fm1-base (about 300 lines). The VIBE FM edition needs a `main.c` in its
place that does the same five things: hand presses to `fl_seq_key` and `fl_seq_button`, hand encoder clicks to
`fl_seq_turn`, call `fl_seq_render`, copy the light masks out, and keep the song.

## What needs a second look

| Thing | On the FM-1 | On the VIBE FM |
| --- | --- | --- |
| Sample rate | fixed, 44.1 kHz | the host's: 44.1, 48 or 96 kHz. The rate is a constant in three places today (`FL_SR` in `fl_engine.h`, `SRF` in `fl_engine.c`, the clock step and the 44 samples a millisecond in `fl_seq.c`); it has to become a value set at start, and what is made from it (pitch steps, envelope rates, echo lengths, the clock) made then |
| Where a press falls | stamped in a 1 kHz interrupt; the player takes a fixed delay off (LATENCY on the setup page) | the host says which frame the player heard when they pressed (`vibe_event_heard`, as LOOPTRON uses). Give `fl_seq` that frame in place of the millisecond and set LATENCY to 0 |
| Long decays | made by the engine's own arithmetic | the same: the engine does not use the SDK's `vd_coef` / `vd_exp2`, which cannot make a decay longer than about 0.27 s |
| The song | two copies in the FM-1's flash, written when stopped and quiet | the host's own save, with the bytes of `fl_seq_save` as they are |
| Memory | about 264 KB of 464 KB | no such limit: the echo and tape lines can be longer, and the loops can hold more than 512 notes a part |
| Maths | single floats on a Cortex-M4F, no doubles | the same code; nothing to change |

## The controls

The FM-1's map is `app/fl_ctl.def`, and the rule holds on the VIBE FM too: one control, one gesture, one job.

| FMLOOP on the FM-1 | On the VIBE FM |
| --- | --- |
| SEL, ENV, LFO, EDIT: the four parts | pads 1 to 4, as LOOPTRON's four tracks are today (and SHIFT + F1 to F4 without pads) |
| FX held + white keys: sixteen effect keys | pads 5 to 16 for twelve of them without holding anything; the other four stay on FX held |
| An effect key held: knobs 1 to 3 its values, knob 4 its lock, SELECT another effect | a pad held: encoders 1 to 3 its values, encoder 4 its lock, DATA another effect (DATA is the progression only while no pad is held) |
| REC, PLAY, KEEP, STYLE | REC, PLAY, and F keys with their names on the screen above them |
| SEQ tapped: the other section, with a fill; SEQ held: the part buttons are A, B, C and FILL | four F keys named A, B, C and FILL, with nothing to hold; the section that waits for the bar line blinks. The sections are in `fl_seq.c`, which does not know the FM-1 |
| Knobs 1 to 4: the chosen part's four values | encoders 1 to 4 on one page a part; no second page with the same values |
| ALGORITHM: the progression; PRESETS: the sound | DATA: the progression; B: the sound (as LOOPTRON's B chooses it) |
| The key lights that follow the chord | the same masks; the VIBE FM's keys can show colour, so root, chord note and scale note can be three colours, not three brightnesses |
| nothing | touch: tap a creature to choose its part, hold it to mute; tap a chord in the row of chords to come to jump to it |
| nothing | the pedal: tap is REC, hold is TAKE BACK, as LOOPTRON's pedal is today |

## The picture

`fl_view.c` draws 240 x 240 in RGB565, band by band, and only the bands that changed. The VIBE FM's screen and its
stage are larger. Two ways, in order of work:

1. Draw the FM-1's picture into a buffer and put it on the screen scaled by a whole number. The pixel art is meant to
   be seen large, and this is a day's work.
2. Lay the same pieces out for the larger screen: the four creatures in a row on the stage, the loop lanes under
   them at full width, the chord and the chords to come in between. The art (`tools/gen_art.py`) and the drawing
   routines stay; the positions change.

## What the VIBE FM adds

- **Audio loops beside note loops.** The VIBE FM has an input, and LOOPTRON's tape tracks already loop audio. A
  guitar or a voice can be a fifth part: an audio loop that takes its length from the same bar clock, so it closes on
  the bar line as the note loops do.
- **The host's clock.** In a DAW the tempo and the bar position come from the host; FMLOOP's clock is already in
  ticks of the tempo (960 a beat), so following it is a matter of setting the tick from the host's position. The
  meter can come from the host as well: FMLOOP's four (`fl_meter` in `fl_music.c`) are tables, and a host's time
  signature picks one or, for one FMLOOP does not have, is given a table of its own.
- **Parameters.** Every value of every part is already a number from 0 to 1 (`fl_eng_knob`); they map straight onto
  the host's parameters for automation.

## Order of work, when the time comes

1. Make the sample rate a value set at start (the only change inside the four files).
2. Write the VIBE FM `main.c`: events in, audio out, lights, save.
3. Put the FM-1's picture on the screen scaled; play it; then decide about the larger layout.
4. Bring LOOPTRON's tape tracks across as the audio part.
