# FMLOOP: design brief

FMLOOP is the rebuild of LOOPTRON's FM-1 edition. This page was written before the code, and the code is held to it.

## Who it is for

Someone who used to put a guitar riff on a loop pedal and stack parts on top, who loves the Mega Man kind of chip
lead (a slide into each note and a vibrato that arrives late, as in the Mega Man games; since 1.4 both on by default, with a tremolo past halfway on the vibrato knob), and who wants to pick the FM-1 up and be inside a tune within ten seconds.
Not someone who wants to program steps.

## The one gesture

**Play, press REC, keep playing.** Everything else exists to make that gesture safe and in time:

- a click that is there until drums give the time, and a one-bar count-in when REC is pressed from a stop, so you
  know where "one" is before the first note;
- loops that close on a bar line whether REC is pressed a little early or a little late;
- REC as a plain on/off switch while the loop runs: on, what you play is added; off, you noodle for free;
- KEEP (the SAVE button), for the phrase you only knew was good after you had played it: the last pass is added
  as a layer, as if REC had been on;
- REC held takes the last take back, and brings it back.

## What makes it its own

- **Four parts, four creatures.** DRUMS, BASS, CHORDS and LEAD each have a button, a voice and a pixel creature.
  A part with nothing in it is an egg. Its first loop hatches it, more layers make it grow, muting puts it to
  sleep, clearing turns it back into an egg. The screen is a picture of the tune, not a table of numbers.
- **A chord part that thinks in keys.** On CHORDS every white key is a chord of the key you are in. A black key held
  with it changes the chord: FLIP (major to minor and back), 7TH, SUS, ADD9, FLAT (the chord a half step lower, the
  borrowed chords of film and rock). Tapped twice, a change stays on.
- **Keys that show the way.** On BASS and LEAD the key lights follow the chord that is sounding: its notes bright,
  the rest of the scale dim. When the chord changes, the lights change with it.
- **A band that can play itself.** ALGORITHM picks a chord progression (plain ones, and stranger ones in the
  manner of Radiohead and film music); STYLE gives the drums a beat, the bass a line that follows the chords, the
  chords a strum or an arpeggio. All of it is off until asked for, and all of it follows the same clock as the loops.
- **Three sections, changed by hand.** A, B and C each have their own loops, beat and progression. SEQ goes to the
  other one on the bar line, with a drum fill up to it. A section is the same as the one it was come to from until
  something is changed in it, so a change of section never drops the music, and a chorus is made by changing what
  should be different. (Added in version 1.2, after Evan asked for a main part, a fill and versions B and C.)
- **A bar that need not be four beats.** METER makes the bar 4/4, 3/4, 5/4 or 7/8 for the whole song. The band's
  patterns stay written in sixteen steps: a meter is a table that says how many sixteenths its bar has, which of them
  are counted, where the bar divides, and which step of a pattern each sixteenth plays, so every beat, fill and bass
  line works in every meter and 7/8 falls in three, two and two. The meter cannot change under a loop. (Added in
  version 1.3, after Evan asked for the riff of Dorian Concept's "Hide": the progression HIDEOUT and the bass line
  CLIMB are that request.)
- **Loops are notes, not audio.** The FM-1 has no audio input and about 460 KB of memory. As notes, a loop costs
  8 bytes a note, can change tempo, key and sound after it is played, and can be drawn note by note with a playhead
  that is the audio's own position.

## What it leaves out, on purpose

A step sequencer, a song mode that chains the sections by itself, samples, pages of synthesis parameters, MIDI
clock (for now). Four knobs a part is the
whole sound editor: what a knob does is printed above it on the screen, and no two knobs do the same thing.

## The rules the controls follow

1. One control, one gesture, one job. The whole map is one file, `app/fl_ctl.def`; the screen's labels and the
   manual's table are made from it, and `tools/controls.py check` fails the build when two controls share a job.
2. The four knobs belong to the chosen part. Held FX turns them into the four levels and the white keys into the
   sixteen effect keys. An effect key held down turns the knobs into that effect's own: three values, and knob 4 as
   its lock; SELECT puts another effect on the key. What the knobs are is always written above them. Held SEQ
   turns the four part buttons into the sections A, B and C and the fill, and the screen says so while it is down.
3. Anything that stays on (a locked effect, a chord change, a roll) lets go with one press of HOME. An effect key
   that has been changed goes back to how it came with HOME while it is held.
4. Nothing is lost by a wrong press: clearing a part and recording over it can both be taken back with REC held.
5. What moves on the screen is measured, not animated: the playhead is the audio clock's position, a creature moves
   when its part makes a sound, a key lights because its note fits the chord that is sounding now.

## Timing budget

| What | Budget | How it is met |
| --- | --- | --- |
| Key to sound | under 15 ms, within 2 ms the same for every key | keys read in the 1 kHz timer interrupt, not between screen frames; a note is in the next audio block (5.8 ms) and that block is heard one block later. The timing model gives 11.9 to 13.8 ms |
| Where a recorded note lands | within 1 ms of where it was played against what was heard | each key press carries its millisecond; the looper takes the output delay off before it stores the note |
| Loop length | exact, in whole bars | positions are counted in ticks of the tempo clock (960 a beat), never in elapsed time |
| Screen | never delays sound | drawing happens in the main loop; the audio and the keys interrupt it |

The block stays at 256 frames: fm1-base's audio path is built around it (its USB audio takes 256-frame halves, and
every firmware on it uses 256), though the load would allow less. In the FM-1 emulator the whole band with fifteen
voices and the effects on took 28 % of a block (version 1.0), so the second core was left alone at first. By 1.9 the
heaviest band took 80 % of a block on a real FM-1, with nothing to catch a block that ran late, so 2.0 puts the
second core to work (fm1-base's `cpu2`, with `cpu2_fallback` so that a unit whose second core fails goes on with one):
each part (its voices and its own treatment) and the far half of the room go to whichever core has less to do that
moment, every part writes only its own arrays, and the first core adds them up in a fixed order, so the sound is the
same sample for sample whichever core made what. A block that still runs past 90 % of its time (`app_overload`)
lowers the number of voices that may sound (the oldest is let go, never fewer than eight), and one comes back every
3 s once the load is under 65 %.

## Sounds

- **Lead** after the Mega Man pocket operator's list: pulse, pulse with a slow width sweep, pulse and triangle
  mixed, triangle, the 4-bit triangle, a self-arpeggio, a late vibrato, an echo voice; and beside them a few fuller
  ones (a filtered saw, a bell, a whistle).
- **Bass**: triangle and pulse basses of the old consoles, a sub, a filtered saw, a plucked FM bass.
- **Chords** after the Gamma mini synth: two detuned oscillators into a filter, chorus and reverb; pads, an electric
  piano, an organ, a glass bell, and a plain chip chord.
- **Drums**: kits of sixteen drawn from pulse, triangle and shift-register noise, and a rounder synth kit.

## How it goes back to the Vibe

`fl_engine.c` (sound), `fl_seq.c` (clock, loops, chords, lights) and `fl_view.c` (the picture) know nothing of the
FM-1: they take key presses and give samples, light masks and pixels. `app.c` is the only file that talks to
fm1-base. The Vibe edition needs a second `main.c` in its place; see `docs/VIBE-PORT.md`.
