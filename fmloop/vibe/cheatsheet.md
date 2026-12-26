# FMLOOP on one page

A chip band in a loop pedal. Version 2.10.4 for the VIBE FM. The full manual: [README](README.md); the music in full
(chords, styles, sections, every effect's values): [the FM-1 edition's manual](../README.md).

## The first minute

1. **PLAY**: the band starts (drums, bass, chords on a progression).
2. **Pad 4** is the LEAD: play it on the keys over the band; the lit keys fit the chord.
3. **REC**, play, **REC**: the loop closes on the bar line by itself. Hold **REC** to take the last layer back.
4. Click **NEW BAND** on the picture, or **hold PLAY**: a whole new band comes in at the next bar line. Drag along the
   button to pick one by name. Hold **REC** and the band before is back.
5. **SHIFT + B** to the left: the band thins down to the kick (INTENSITY); to the right, it builds back up.

## Play

| | |
|---|---|
| Keys | the chosen part: sixteen drums, chords that fit, or the lead |
| Pads 1 to 4 | DRUMS, BASS, CHORDS, LEAD; again: mute; held: wipe its loop (SHIFT + F1 to F4 without pads) |
| Pads 5 to 16 | effects on the whole band while held: REPEAT 4, 8 and 16, BOUNCE, HALF, SCRATCH, REVERSE, TAPE STOP, LOW PASS, HIGH PASS, CRUSH, GATE |
| K5 held + white keys | all sixteen effects (PUMP, ECHO, BUILD and SOLO too); encoders 1 to 4: the parts' levels |
| An effect held + encoders 1 to 3 | its three values |
| An effect held + encoder 4 | the lock: right, it stays on; left, it is free |
| An effect held + A | another effect on that pad, from a pool of twenty-four |
| Encoders 1 to 4 | the chosen sound's four values; pushed (or clicked on the web player): as the sound was made, again: yours |
| A · B | the part · its sound |
| SHIFT + A · SHIFT + B | the tempo · INTENSITY |
| DATA | the chord progression |
| OCT − / + | the keys an octave down or up |

## The song

| | |
|---|---|
| PLAY · STOP | from the top (PLAY tapped while it plays stops it as it comes up) · stop; again: what still rings ends |
| PLAY held, or NEW BAND clicked | a new band at the next bar line, one of eighteen; a part with its own loop keeps it |
| PLAY held + DATA, or NEW BAND dragged | the band by name |
| REC | record on the chosen part; held: the last layer back (again: forward); after a new band: the band before |
| F1 F2 F3 | sections A, B and C, from the next bar line |
| F4 · F5 · F6 | a FILL · MUTE the part · HELP |
| K6 | the other section, with a fill; K6 held + F1 to F3 in turn: a chain |
| K1 KEEP | the last pass you played with REC off, added as a layer; K1 held: the note editor |
| K3 TAPE | loops IN 1: tap to arm, tap to close, then each tap adds a layer; held: the last layer back, held again: wipe (and again: there it is); SHIFT + K3: mute |
| RETURN | every lock off; held 2 s: a new, empty song |
| HOME | every control, on the screen |

## Pages

| Key | Page | What A, B and the encoders do |
|---|---|---|
| K2 | SETUP | A the row (key, scale, meter, keys, snap, count-in, loop, click, latency, hat party), B its value, encoders the parts' levels |
| K2 again | DICE | encoders: how far each part improvises (0: as played); A ROLL, HOLD or RETURN, B its value; RETURN held 2 s: nothing random |
| K2 a third time | SPACE | A the row (echo and room, tone and motion, sends), B eight spaces, encoders its values |
| K4 | STYLE | the band on the chosen part: a beat, a bass line, a strum, an arpeggio |
| K4 held | the style page | A the style (then your arps U1 to U8), B the row, encoders its values; K1 keeps the arp |
| K3 held | TAPE | encoders 1 to 3: the TAPE's level, how loud IN 1 is heard, the input (LINE, MIC, GUITAR) |

## Around it

- **Pedal**: the switch is REC (tap to loop, hold to take back); an expression pedal is INTENSITY.
- **MIDI out**: drums on channel 10, bass on 2, chords on 3, the lead on 4, the clock with START and STOP.
- **CV OUT and GATE OUT**: the bass, the lead or the kicks to a modular, 1 V an octave (the `cv_out` parameter).
- **CLK IN**, a DAW or a MIDI clock lead the tempo; in a DAW, 49 parameters sit on twelve Editor cards, and the project
  keeps the song, the TAPE and what is locked.
