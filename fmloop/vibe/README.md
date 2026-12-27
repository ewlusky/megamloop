# FMLOOP for the VIBE FM

A chip band in a loop pedal. Four parts (drums, bass, chords, lead) live on the screen as pixel creatures. You
play, press REC, and keep playing: the loop closes on the bar by itself, and you stack layers on top or just noodle
over it. The chord keys light up what fits, the band can play a progression on its own, the song has sections A, B
and C with fills between them, and sixteen punch-in effects sit on the pads. On the VIBE FM there is a fifth part:
the **TAPE**, a loop of whatever comes in at IN 1 (a guitar, a voice), kept in time with the band.

![FMLOOP on the VIBE FM, the stage: a NEW BAND, DISCO, has just come in under a loop of the lead](stage.png)

Watch: [fmloop-in-60-seconds.mp4](fmloop-in-60-seconds.mp4) (58 s, sound and picture straight from the 2.10.2
firmware, played with the mouse): PLAY, the lead on the keys, a loop, INTENSITY down to the kick and back, NEW BAND by a
click and by a drag, a guitar into the TAPE (synthesised for the video), the effects, and a click on the lead's sound.

**Status: version 2.10.5.** This is FMLOOP 2.5 for the FM-1 (the folder above this one) on
the VIBE FM SDK: the same player, sounds and picture, compiled from the same files, plus the TAPE, the pads, touch,
the stage, INTENSITY, the rear jacks and VIBE FM Link. It passes the SDK's `vibe-check` and is in the VIBE FM
Playground's list: [play it in your browser](https://play.thefirmwarehub.com/?fw=fmloop-vibe), in Chrome or Edge.
There is no VIBE Box to try it on yet.

**New in 2.10.5:** the web player opens it with the stage, the big picture, in place of the device.
**New in 2.10.4:** a part that improvises plays your own steps, every one of them: two notes in a row are always two you
played in a row, also where the loop starts over and after a layer is taken back.
**New in 2.10.2:** the quickest tap on a key or a pad is heard, also a laptop trackpad's; and STOP pressed again ends what
still rings.
**New in 2.10.1:** the TAPE stays on the band at every tempo, adds clean layers and takes the last one back (K3 held);
a DAW's project keeps it, and what is locked; and STOP is silence whatever is locked.
**New in 2.10.0:** **NEW BAND** is a button in the picture's sky, with the name of the band that plays: click it and
another of the eighteen comes in at the next bar line, drag along it and pick one by name. And the sound is FMLOOP
2.5's: a new room, a master that keeps the kick off the band, and every sound's and kit's level set again.
**New in 2.9.4:** what you see answers a click: a big PLAY THE BAND on the first screen, the picture's tempo, key,
progression, sounds and values, and the sections beside the pads on the stage; and whoever comes back to a song nobody
has played gets the band again. **New in 2.9.3:** push an encoder (on the web player: click the knob) and its value
goes back to how the sound was made; push it again and yours is back. **New in 2.9.0:** hold PLAY and a whole new band
comes in at the next bar line (eighteen of them); REC held brings the band before back. What changed in every version
is in [Version history](#version-history) at the end.

**On one page:** every control and page is in [cheatsheet.md](cheatsheet.md).

## The first minute

1. **Pad 1** chooses the DRUMS. The white keys are sixteen drums.
2. **REC**. The metronome counts one bar in. Play a beat on "one", and press **REC** again when it has come round.
   It does not have to be on time: the loop closes on the nearest bar line, and the egg on the left hatches.
3. **Pad 2** chooses the BASS. Play along. Nothing is being recorded, so nothing can go wrong. When it sounds right,
   **REC**, play it, **REC**.
4. Played something good with REC off? **K1 KEEP** adds the last pass as if REC had been on. Do not like the last
   layer? Hold **REC**: it is taken back (hold again: it is back).
5. **Pad 3** chooses the CHORDS: every white key is a chord that fits. **Pad 4** chooses the LEAD: the lit keys are
   the notes of the chord sounding now. Hold a long note and the vibrato comes in late; play legato and it glides.
6. Hold **pads 5 to 16** to throw effects at the whole band. While a pad is held, **encoders 1 to 3** are its values
   and a twist of **encoder 4** to the right locks it on.
7. **F2** is section **B**: the drums play a fill and on the next bar line you are there. B starts as a copy of A;
   change something and it is its own. **F1** goes back to A.
8. Plug a guitar into **IN 1** and tap **K3 TAPE**. On the next bar line it records; tap again and it plays round
   in whole bars. Each tap after that adds a layer on or off.
9. Hold **SHIFT** and turn **B** to the left: the band thins out, layer by layer, down to the kick. Turn it back to
   the right and it comes in again, the hats, the bass, the chords, the lead. That is **INTENSITY**.
10. Click **NEW BAND** on the picture, or hold **PLAY**: a whole new band comes in on the next bar line, with a fill up
   to it (HOUSE, DISCO, BOOM BAP, SHUFFLE, TAIKO and thirteen more; drag along the button to pick one by name). Your
   loops go on. Hold **REC** and the band before is back.

Or let the band play: turn **DATA** to pick a chord progression, press **K4 STYLE** on the drums and on the bass to
give them a beat and a line, press **PLAY**, and solo over it on the LEAD.

## What FMLOOP does with the VIBE

| On the VIBE | In FMLOOP |
|---|---|
| The keys | the chosen part: sixteen drums, chords that fit, or the lead on the notes of the chord sounding now |
| Sixteen pads | pads 1 to 4 choose the four parts (again: mute); pads 5 to 16 throw effects at the whole band, several at once, lit while held and when locked |
| Seven encoders: 1 to 4, A, B and DATA | the sound's four values, the part, its sound and the chord progression; SHIFT + B is INTENSITY |
| The audio input (IN 1) | the TAPE: a fifth part that loops a guitar or a voice in whole bars, through the band's echo, room and effects |
| The 480 × 320 touch screen | FMLOOP's own picture beside the VIBE's: the creatures, the loop lanes, the chords to come; all of it answers a tap or a drag |
| The stage (Playground, plugin) | the picture three times as large, the transport, the TAPE, the pads, the sections, INTENSITY's eight steps and two octaves of keys |
| A pedal | switch: REC (tap to loop, hold to take back); expression: INTENSITY |
| MIDI in | notes play the chosen part |
| MIDI out | the band as it is heard: drums on channel 10, bass on 2, chords on 3, the lead on 4; the clock, START and STOP |
| The DAW and the Editor | 49 parameters on twelve cards (mix, sounds, space, INTENSITY, CV out), with the SDK's mixer ids, so a mixer controller works the parts |
| The DAW or a MIDI clock | the tempo, start, stop and bar lines follow it |
| CV OUT, GATE OUT | the bass, the lead or the kicks to a modular, 1 V an octave |
| CLK IN | a modular's clock or taps lead the tempo; PLAY waits for the next pulse |
| VIBE FM Link | an FM-1 shows FMLOOP's picture on its own screen and names its knobs after the part's values |
| Any sample rate | the engine makes 44.1 kHz and a windowed sinc brings it to the host's rate (checked at 44.1, 48, 96 and 192 kHz) |
| HOME | the controls on the screen |

## Controls

| Control | Does |
| --- | --- |
| **Keys** | play the chosen part (white keys: drums or chords on those parts) |
| **Pads 1 to 4** | DRUMS, BASS, CHORDS, LEAD. Pressed again: mute. Held: wipe its loop (REC held brings it back) |
| **Pads 5 to 16** | punch-in effects while held, several at once |
| a pad held + **encoders 1 to 3** | that effect's three values |
| a pad held + **encoder 4** | the lock: right, it stays on when you let go; left, it is free. Locked, REPEAT, BOUNCE, SCRATCH, FREEZE and TAPE STOP rest while the song stands and take hold again a bar after PLAY; BUILD starts again with PLAY |
| a pad held + **A** | another effect on that pad, round a pool of twenty-four, heard at once |
| **Encoders 1 to 4** | the chosen sound's four values, its own (each sound has four of its own), named on the screen |
| **Encoders 1 to 4** pushed (clicked, on the web player) | the value as the sound was made; pushed again: yours. The same for whatever the encoders turn just then: an effect's lock, the levels, DICE, SPACE, the TAPE |
| **A** · **B** | the part · its sound. **SHIFT + A**: the tempo |
| **SHIFT + B** | **INTENSITY**: the band from the kick alone (left) up to all of it (right), in eight steps; the screen shows the step for a moment, and a small meter of eight beside the part's name while the band is thinned |
| **DATA** | the chord progression |
| **REC** | record on / off on the chosen part. Held: take the last layer back (again: bring it back); after a new band, the band before |
| **PLAY** · **STOP** | start from the top (PLAY tapped while the song plays stops it as it comes up) · stop; again: what still rings ends (a long crash, the echo, latched keys) |
| **PLAY** held | **NEW BAND**: another beat, bass line, way of playing the chords, progression and kit at the next bar line, with a fill up to it (eighteen bands, each once before any comes again); a part with a loop of its own keeps playing it. With **DATA** turned meanwhile: one of the eighteen by name, and letting PLAY go changes nothing more |
| **F1 F2 F3** | sections **A**, **B**, **C**; the one waiting for the bar line blinks |
| **K6** held + **F1 F2 F3** in turn | a chain: the sections in that order, repeats and all, round and round (K6 tapped lets it go) |
| **F4** · **F5** · **F6** | a **FILL** into the same section · **MUTE** the chosen part · **HELP** |
| **SHIFT + F1 to F4** | the four parts, as pads 1 to 4 (for a VIBE Box without pads) |
| **K1 KEEP** | the last pass you played with REC off, added as a layer |
| **K1 held** | the note editor: encoders 1 to 4 pick a note, move it, make it longer or shorter, change its pitch; REC deletes it (held: back); K1 or RETURN: done |
| **K2 SETUP** | key, scale, meter, keys, snap, count-in, loop, click, latency, hat party; **A** chooses the row, **B** the value, **encoders 1 to 4** the four parts' levels |
| **K2** again: **DICE** | how far each part improvises on its loop, on **encoders 1 to 4** (0: as played); **A** ROLL, HOLD or RETURN, **B** its value; **RETURN** held 2 s: nothing random left (every DICE, SPICE and MUTATE at 0 too); RETURN: back |
| **K2** a third time: **SPACE** | the shared echo and room: **A** the row (ECHO AND ROOM, TONE AND MOTION, ECHO SENDS, ROOM SENDS), **encoders 1 to 4** its values, **B** eight spaces; **RETURN** held 2 s: as made; K2 again or RETURN: back |
| **K3 TAPE** | the TAPE (below). Held a second: take the last layer back, or wipe it. **SHIFT + K3**: mute it |
| K3 held + **encoders 1 to 3** | the TAPE's level, how loud IN 1 is heard as it comes, and the input (LINE, MIC, GUITAR) |
| **K4 STYLE** | the band on the chosen part: a beat, a bass line, a strum, an arpeggio |
| **K4 held** | the style page: **A** the style (then your kept arps, U1 to U8), **B** the row (the style's own values, FEEL, ECHO), **encoders 1 to 4** its values, **K1** keeps the arp in a slot, **RETURN** off |
| **K5 FX** held + white keys | all sixteen effects on the keys (pads 5 to 16 hold the first twelve). With K5 held, encoders 1 to 4 are the four parts' levels |
| **K6 SEQ** | tapped: the other section, with a fill. Held + pads 1 to 4: A, B, C, FILL |
| **OCT − / +** | the keys an octave down or up |
| **RETURN** | lets every effect lock go. Held 2 s: a new, empty song |
| **HOME** | the controls on the screen |
| **Pedal** (switch) | REC: tap to loop, hold to take back |
| **Pedal** (expression) | INTENSITY: heel, the kick alone; toe, all of it |
| **MIDI in** | notes play the chosen part, folded into the keys' range |
| **MIDI out** | the band as it is heard: drums on channel 10 (General MIDI notes), bass on 2, chords on 3, the lead on 4; the clock, START and STOP while FMLOOP keeps the time |
| **CV OUT** · **GATE OUT** | the bass on a modular (or the lead, or the kicks: the `cv_out` parameter): 1 V an octave, 0 V at C1; the gate is up while a note is held |
| **CLK IN** | a modular's clock (sixteenths) or taps (quarter notes) lead the tempo; PLAY then starts on the next pulse, STOP before it lets go |
| **Touch** (or a click on the screen) | the picture: the play mark is PLAY, the tempo follows a drag, the letter is the next section, NEW BAND another band (a drag along it: one of the eighteen by name), the key opens SETUP (again: DICE, SPACE, back), the progression and the sound's name are the next one (a drag: either way), the style's name the next style, a creature its part's pad, a lane its part; on a page, a row and its value. The four values follow a drag, right or up for more. The pads' tiles, the small keys, the TAPE's box (K3) and the captions over F1 to F6 are what they show |
| **Stage** | the picture three times as large, answering as on the screen; PLAY, REC and STOP; the TAPE (K3); the sixteen pads, with A, B, C and FILL beside them; INTENSITY's eight steps under them (tap one, or drag along them); two octaves of keys to play (slide along them); the computer's keys written under them. The mouse wheel turns what you last clicked or dragged in the picture (the tempo, a value, a name) |

## INTENSITY

One control for the whole arrangement, as a DJ or a game's music does it: the band comes in a layer at a time and
goes out again, while the loops, the styles and the progression play on underneath. The eight steps:

| Step | What plays |
| --- | --- |
| **KICK** | the kick (and the BOOM or PUNCH beside it): the loops' and the band's |
| **SNARE** | + the snare, the clap and the rim |
| **HATS** | + the hat and the shaker |
| **BASS** | + the bass, on the beat only |
| **BASSLINE** | + all of the bass |
| **CHORDS** | + the chords |
| **LEAD** | + the lead's loop |
| **ALL** | + everything else: the toms, the open hat, the crash, the percussion and the soft hits (ghost notes). FMLOOP as it always played |

- **What it never thins**: what you play on the keys or pads (the lead can solo over a lone kick), a **FILL** you ask
  for, a roll, and the TAPE.
- **The harmony stays**: while the chords are not heard, the chord they would play still leads the bass and the lit
  keys, as a muted part's does, so the bass comes back in on the right note.
- **Going down**, a part lets go at once (no long chord ringing on); **going up**, a part comes in on its next note.
- **Where**: **SHIFT + B** on the VIBE, an **expression pedal** in the PEDAL jack, the **strip under the pads** on the
  stage (tap a step or drag along), the `intensity` **parameter** in a DAW (on the SONG card; automate it to arrange
  a track). It starts at ALL and is not kept with the song: it is a hand on the mix (a DAW's project keeps it, as it
  does every parameter).
- **MIDI out** follows it: a note not heard is not sent.

## The TAPE

The TAPE loops what comes in at IN 1 in whole bars of the song's clock. It plays inside the engine, so the room, the
echo and the punch-in effects take it like the four parts, and the pads' REPEAT, REVERSE and TAPE STOP chop it too.

- **Tap K3**: armed (orange). From a stop the song starts and one bar is counted in. It records from the next bar
  line (red).
- **Tap again**: it closes on the next bar line and plays round. The bars it holds are on the screen, top right,
  with a playhead. Up to two and a half minutes.
- **Each tap after that** switches adding a layer on and off. A layer lands where you played it: the host's input
  and output latency is taken off, so what you heard and what you played line up.
- **K3 acts when it comes up**, so that K3 held with the encoders sets the levels without a tap. A tap that went
  down just before a bar line and comes up just after it (a tenth of a second at most) counts at that line: the
  take starts there, or the loop closes there.
- **Held a second**: the last layer is taken back (UNDONE). Held again, or with no layer to take back: wiped. Held once
  more, before anything new is recorded: the loop is there again (BACK). **SHIFT + K3**: muted, and unmuted.
- **On the stage** the TAPE box under the title shows the same (EMPTY, ARMED, REC, CLOSING, PLAY, LAYER, the
  playhead and the level coming in); click or touch it as K3.
- Change the tempo and the TAPE follows it as a tape would: faster and higher, or slower and lower. Its place is
  counted in the song's ticks, so it stays on the band at every tempo, also one with a fraction from a DAW or a clock,
  and a DAW that starts in the middle of a bar, or whose playhead is moved, finds it at its place.
- Stop during the first take and the take is lost; stop while adding a layer and the layer ends.
- **The TAPE is kept with the song**: its loop, its level, how loud IN 1 is heard, the input and the mute, in a DAW's
  project and, once you have stopped for four seconds, in the browser (`tape.fl`, 90 KB a second of loop). A new song
  (RETURN held) has no TAPE; K3 held brings the old one back.

## In a DAW, or with a MIDI clock

When the host gives a tempo (a DAW around the VIBE FM plugin, or a MIDI clock into the VIBE), FMLOOP follows it:

- **Tempo**: the host's, to the hundredth (the screen shows it whole). FMLOOP's own comes back when the host stops
  giving one.
- **Start and stop**: with the host's. FMLOOP starts at the host's place in the bar, not from the top of a bar.
- **Bar lines**: while both play, FMLOOP's bar lines stay on the host's (on its beats, when the host's meter is not
  FMLOOP's). A drift is closed within half a second by running up to an eighth faster or slower, and a jump of the
  host's playhead is followed at once. Sections, chains and fills still change when you play them: FMLOOP keeps the
  host's bar lines, not its song position.
- **PLAY and STOP** still work while the host plays. A stopped FMLOOP waits for PLAY.
- **The project** keeps all of it: the song, your arps, the TAPE, the parameters below, the effects that are locked and the
  chord changes and moves that stay on. It opens as you left it, and silent until it plays.

Checked in VIBE FM VST 0.9.1 (Linux CLAP): at 97 BPM, started in the middle of a bar, every click fell within half a
millisecond of the host's beat, the louder one on its bar line, and the song stopped with the host.

**Parameters** (the DAW's automation, a mapped controller, the plugin's Editor; 49 on twelve cards on three tabs):

- **MIX**: each part's level (as the MIX bars of the setup page) and mute, the part the knobs play (`mix_select`) and
  the section, A, B or C (it changes at the bar line, as **F1** to **F3** would). The ids are the SDK's mixer ones
  (`mix_1_level` … `mix_4_mute`), so a mixer controller works the four parts. MIDI out on or off. **INTENSITY**
  (`intensity`, KICK to ALL; since 2.6.0). **CV out** (`cv_out`, OFF, BASS, LEAD or KICK, on the REAR card; since
  2.8.0).
- **SOUNDS**: each part's sound (the drum kit, the bass, the chords, the lead) and its four knobs, which do what the
  sound's own knobs do (their names change with the sound, so the Editor calls them knob 1 to 4).
- **SPACE**: the SPACE page's sixteen values: echo time, repeats, tone, wobble and duck; room size, shimmer and tone;
  each part's ECHO and ROOM send (ROOM 11: ROOM ONLY).

A value FMLOOP changes itself (a knob, a song loaded, a sound picked) goes back to the DAW, so automation can be
recorded from the VIBE's own knobs.

**MIDI out** is what the band plays as it is heard, whoever plays it (a loop, a style, a progression, the keys): drums
on channel 10 as General MIDI notes (KICK 36, SNARE 38, HAT 42, OPEN HAT 46, the toms 45, 47 and 50, CRASH 49 and so
on), bass on channel 2, chords on 3, the lead on 4. A note goes out on the sample its sound comes out on (measured in
the SDK's wasmtest: the first kick's note within a tenth of a millisecond of its sound) and lets go when its voice
does, so nothing hangs. While FMLOOP keeps the time (no DAW or MIDI clock leading) it also sends the MIDI clock at its
tempo and START and STOP with its PLAY. The **MIDI out** parameter turns the notes off.

## A modular: CV, GATE and CLK IN

The VIBE FM's rear jacks (in the Playground, its ⋯ menu shows them):

- **CV OUT** and **GATE OUT** play one part of the band, whoever plays it (a loop, a style, a progression, the
  keys). The **CV out** parameter, on the REAR card, picks it: **BASS** (as FMLOOP opens), **LEAD**, **KICK** or
  OFF.
  - **BASS** and **LEAD**: the CV is the pitch of the newest note the part holds, 1 V an octave with 0 V at C1 (A1,
    the band's usual lowest bass note, is 0.75 V). It stays where it was between notes, so a release keeps its
    pitch. The gate is up (5 V) while a note is held; a new note while it is up drops it for one host block, a few
    milliseconds, so the modular's envelope starts again.
  - **KICK**: a gate a sixteenth long on every kick, with the kick's accent as the CV (5 V at full strength), for a
    modular's drum voice or a VCA that pumps.
  - A part that is muted, or that INTENSITY has taken out, sends nothing, as it plays nothing. After STOP the gate
    falls and the CV holds.
- **CLK IN** leads the tempo when nothing else does (a DAW or a MIDI clock wins). Pulses less than about a quarter of
  a second apart are sixteenths, a modular's clock; slower ones are quarter notes, someone tapping. The tempo is the
  mean of the last eight pulses, so a steady clock is followed exactly and taps settle within a few beats.
  - While the pulses lead and the song is stopped, **PLAY** arms it (its light blinks) and the song starts on the
    next pulse; **STOP** lets the arm go. A song already playing when the pulses come is taken on where it is,
    without a jump.
  - The bars stay on the pulses as they stay on a DAW's beats: a drift is closed within half a second. When the
    pulses stop, the song plays on at their tempo.
  - FMLOOP's own MIDI clock then runs at the pulses' tempo, so a drum machine on MIDI out follows the modular too.

Checked in the live VIBE FM Playground (11 December 2026, its rear panel): with the band playing, CV OUT walked the
bass line (0.75 to 2.58 V) and GATE OUT blinked with it; after STOP the CV held. Five taps on CLK IN 500 ms apart set
120 BPM, PLAY then waited with its light blinking and started on the next tap, the song played on when the taps
stopped, and sixteenths 150 ms apart set 100 BPM.

## The screen

The left half is FMLOOP's own picture, pixel for pixel as on the FM-1: the creatures, the loop lanes with their
playhead, the chord sounding and the chords to come. The right half is the VIBE FM's: the chosen part and its sound,
the TAPE's state and level, the sixteen pads in their colours (the effects glow while held and stay lit when locked),
the keys with the notes that fit the chord lit, and under them the four encoders' values. The F keys' captions sit
at the bottom. When INTENSITY moves, its step shows over the pads for a moment (with what it brings in); while the
band is thinned, a small meter of eight steps sits beside the part's name, and a part that is not heard is dimmed
as a muted one is.

The pads and keys light up on the hardware the same way: each part in its colour, red while recording, the chord's
notes on the keys.

![The stage at six moments: the first screen, REC on the lead, INTENSITY down at the kick, a NEW BAND, TAPE STOP held, the TAPE playing round](screens.png)

**The stage** (the larger window of the Playground or of VIBE FM Link) shows the picture three times as large, with
PLAY, REC and STOP, the TAPE (K3), the pad map, INTENSITY's eight steps and two octaves of keys beside it; click or touch them to play (each finger its own
key; slide along the keys for a glissando). The wheel turns what was last clicked or dragged in the picture. Under the keys: the computer's keys for the same (SPACE plays and stops,
O records, Z to / are the keys, 1 to 8 and Q to I the pads). **An FM-1 plugged in under VIBE FM Link** shows the
picture on its own screen and names its knobs after the chosen part's values.

## What else to read

The music is the FM-1 edition's, and [its manual](../README.md) says how it works in full: the chords and the black
keys that change them, the progressions, the band's styles, the METER (4/4, 3/4, 5/4, 7/8), the sections and fills,
the effects and their values, the setup page. Where the FM-1 says SEL, ENV, LFO and EDIT, read pads 1 to 4; for
ALGORITHM read DATA; for PRESETS read B; for SAVE read K1; for GLO read K2; for ARP read K4.

## Building and testing

With the [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk) checked out beside it (zig 0.13 on the path, or
named in `ZIG`):

```sh
sh fmloop/vibe/build.sh ../vibe-fm-sdk          # fmloop/out/vibe/fmloop.wasm and fmloop.zip
sh fmloop/vibe/build.sh ../vibe-fm-sdk check    # and the SDK's vibe-check
```

The script copies this folder and FMLOOP's player (`fmloop/app/fl_*.c`, with `FL_VIBE` defined) into the SDK and
builds there. What `FL_VIBE` changes in the shared files: the hints on the screen name the VIBE FM's controls, and
the engine calls the TAPE after the four parts. INTENSITY (`fl_seq.c`) is in both editions since the FM-1's 2.1; with
`FL_VIBE` the FM-1's own ways to it (SEQ + SELECT, its words on the screen, the quiet parts' looks) are left out. The
picture's NEW BAND button is this edition's (`fl_view.c`); the band it asks for is the player's own. The engine is the
same in both since 2.10.0.

`check` also builds the Vibe for this machine with the address and undefined-behaviour sanitizers and runs six tests
of its own, side by side: clicks and drags on all the screen and the stage show, NEW BAND, the first PLAY of whoever
comes back, taps that are over between two blocks, and STOP pressed again (`test/vibe_click_test.c`), encoders 1 to 4 pushed (`test/vibe_push_test.c`: every knob of every sound as made
and back again, and no pad played for a push), INTENSITY (`test/vibe_inten_test.c`: at each step only that step's drums are struck and the bass, chords
and lead come in where they should, the bass on the beat alone at BASS; the keys sound at KICK; SHIFT + B, the DAW,
the pedal and the stage set it and the DAW hears it back), the TAPE (`test/vibe_tape_test.c`: its taps near a bar line,
its place for a minute behind a DAW at 97.5 and 122.4 BPM and on CLK IN at 127.3, its layers at other tempos, its
edges, a layer taken back; a project saved, opened again and spoilt; each of the twenty-four effects locked over a STOP),
and a host that leads (`test/vibe_host_test.c`): the
tempo is right at 44.1, 48, 96 and 192 kHz and at 8 and 5 kHz, in blocks of 1 to 256 frames, and for two minutes
behind a host at 127.5 or 87.3 BPM in 4/4, 3/4, 9/8 and 7/8 the song's place against the host's beat moves by under
three ticks (1.4 ms). The sixth plays at random (`test/vibe_random_test.c`): 24 visitors who press, hold, turn and drag
anything for twenty seconds, a DAW and MIDI among it, then let go and press STOP twice: silence after every one.

GitHub builds it the same way on every push (the `vibe` job of `.github/workflows/fmloop-build.yml`, with the SDK at a
fixed commit) and runs `vibe-check`; the `.wasm` and `.zip` are kept with the run.

What was checked for 2.1.0: `vibe-check` passes (the audio takes about 1.3 % of a block on average and 4 % at the 99.9th
percentile; the stage draws in 1.2 ms at most), and FMLOOP 1.5's own checks pass (see its manual). The TAPE is as in
2.0.0.

What was checked for 2.0.0:

- `vibe-check`: passes. The audio takes about 1.5 % of a block on average and under 8 % at the 99.9th percentile, the stage
  draws in 1.5 ms at most, and the song is stored and loaded back.
- The rate converter: the engine makes 44.1 kHz and a 32-tap windowed sinc brings it to the host's rate. At 48 and
  96 kHz the band's energy is the same as at 44.1 kHz up to 20 kHz, and what is above 22 kHz is 52 dB down.
- The TAPE, scripted with a test signal at 44.1 and 48 kHz: a take recorded at 2.548 s plays back at 6.523, 10.524
  and 14.524 s (a four-second loop, minus the latency taken off), and two layers land the same way, to the sample.
- The live Playground: it loads with no errors, the band plays, the sections change on the bar line, and the audio
  runs without gaps.

## Version history

Newest first. The FM-1 edition's changes are at the end of [its manual](../README.md).

**New in 2.10.5: it opens with the stage.** A host that can show the stage (the web player) starts with the big picture in
place of the device; the device is one step away, under **View** in the top bar. Nothing else changed: over the same
presses it gives 2.10.4's samples.

**New in 2.10.4: IMPROVISE keeps its word.** The DICE page (K2 twice) lets a part play its own loop in another order, and
its manual says that every two notes in a row are two you played in a row. That was not quite so. Over a progression the
BASS and the LEAD preferred a note of the chord to one you had played next: on 96 made-up loops 6 steps in a hundred were
none of yours at IMPROVISE 6, and 20 at 10. After a layer was taken back (REC held) it was more, for the part still
listened to the notes that were gone. And half the times a loop started over, its first note came after one it had never
followed. Now none of these is left, by the way it chooses: a part leaves the loop only where it can come back to it, by
steps of yours, before the loop starts over. It still changes about half the notes at 6 and three in five at 10. At 0 (as
every song starts) FMLOOP plays what 2.10.2 played, sample for sample; a song kept with IMPROVISE up improvises anew. (2.10.3
was a release of the FM-1 edition; its VIBE was 2.10.2's.)

**New in 2.10.2: the quickest tap is heard.** A tap on a laptop's trackpad lets a key go a millisecond or two after it was
pressed. Both fell into one step of the sound: the BASS, the CHORDS and the LEAD said nothing, and an effect's pad did
nothing; only the drums were heard. What a hand lets go sooner than any finger can (30 ms) now lasts 100 ms, on the VIBE's
keys and pads, the screen and the stage, and a loop keeps the note as it was heard. MIDI ends where it says. And STOP while
nothing plays had no work: a crash with its LENGTH up rang for 24 seconds after the band had stopped, the echo with all its
REPEATS for half a minute at a slow tempo, the lead's latched keys until they were let go, and a MIDI note whose end never
came for good. STOP pressed again ends all of it, in 40 ms; the first STOP still lets the last notes ring. What the band plays is 2.10.1's, sample for sample.

**New in 2.10.1: the TAPE, and what a project keeps.** Behind a DAW or a clock whose tempo has a fraction the TAPE
turned at the whole number on the screen: at 97.5 BPM its loop slid away from the band by up to 50 ms in ten seconds, and
jumped back. Its place is counted in the song's ticks now, and it stays within a millisecond of where it was taken for as
long as it plays. A layer added at another tempo than the loop's had holes in it (its hiss was 12 to 14 dB under the
sound; now it is 48 dB under it or more). STOP, PLAY, a wipe and a jump of the DAW's playhead fade over a few
milliseconds, where they cut the loop with a click. K3 held takes the last layer back before it wipes, and held once
more it brings a wiped loop back. The TAPE, the locked effects and the chord changes and moves that stay on are kept in a
DAW's project; before, it opened without them. And a lock no longer spoils a stop: with REPEAT, BOUNCE, SCRATCH or
FREEZE locked the last beat went on for ever after STOP, BUILD hissed with nothing playing, and at the next PLAY those
and TAPE STOP held the silence from before it. What the band plays is 2.10.0's, sample for sample.

**New in 2.10.0: NEW BAND in the picture, and FMLOOP 2.5's sound.** While the band plays, a button in the picture's
sky, on the screen and on the stage, names it (CASTLE is the first) and brings another: a click deals one of the
eighteen, as PLAY held does, and a drag along it, or PLAY held with DATA turned, goes through them by name. The one that
waits for its bar line is lit; dragged back to the one that plays, nothing waits. The button lights up on each bar's
first beat until it has been used once. On the stage the mouse wheel turns what was last clicked or dragged in the
picture. The sound is the FM-1 edition's 2.5 (see [its changes](../README.md#changes-in-25-a-new-room-a-master-that-keeps-the-kick-off-the-band-levels-set-again)):
a room of eight lines in place of four, whose tail no longer rings on a few notes; a master in which the drums and the
bass are saturated apart, with a limiter that looks ahead, so a kick no longer bends the bass and the chord held under
it; and the levels of the chord sounds, the lead sounds, the kits and twelve quiet drums set again. The notes are the
same, and so is the loudness within half a decibel.

**New in 2.9.4: what you see answers a click.** Until something has played, a big **PLAY THE BAND** stands on the
screen and on the stage, and PLAY's light breathes, also before the first click, when a browser still holds the sound
back. A double click on it is one: for 0.6 s the first PLAY counts once (the second press stopped the band again). The
picture works what it shows, on the screen and on the stage: PLAY, the tempo, the next section, the setup pages and
their rows, the progression, the parts, the sounds, the styles and the four values. The stage has A, B, C and FILL
beside the pads. Mended: FMLOOP keeps the song by itself, also one nobody had touched, and whoever came back to it (or
changed to another Vibe and back) got the metronome alone on the first PLAY; now it is the band, as on a first open,
and a song you have emptied yourself (RETURN held) stays empty. A click on a row of the setup page no longer puts a
part to sleep behind it. BASSLINE fits its step on the stage. What FMLOOP plays is 2.9.0's, sample for sample.

**New in 2.9.3: a push on encoders 1 to 4** puts the value back to how it was made, and a second push brings yours
again. The web player sends a push for a click on a knob since December 2026, the iPad page for a tap, and the VIBE's
own encoders are buttons. FMLOOP did not take them, so the host played pads 1 to 4 for them: a click on a knob chose
another part, and a second one put it to sleep. Nothing else changed; what FMLOOP plays is 2.9.0's, sample for sample.
(2.9.1 and 2.9.2 were releases of the FM-1 edition.)

**New in 2.9.0: a new band on PLAY held** (FMLOOP 2.2's, see [its changes](../README.md#changes-in-22-a-new-band-midi-out-the-speaker-the-song-on-the-computer)).
Hold PLAY (Space) and a whole new band comes in at the next bar line, with a fill up to it: a beat, a bass line and a
way for the chords to play, with the progression and the kit that go with them. Eighteen of them (CASTLE, HOUSE,
DISCO, ROCK, BOOM BAP, BREAKS, HALF TIME, SHUFFLE, TRIBAL, RUSH, GALLOP, NEW JACK, MARCH, TAIKO, BOSS FIGHT, BOSSA,
ONE DROP, THUNDER), each once before any comes again. A part with a loop of its own keeps it. REC held brings the
band before back. PLAY tapped while the song plays stops it as PLAY comes up. Everything else is 2.8.0's, sample for
sample.

**New in 2.8.0: the rear jacks.** **CV OUT** and **GATE OUT** play a modular synth from the band: the bass as it
opens, or the lead, or a trigger on every kick (the `cv_out` parameter, on the Editor's REAR card). The pitch is 1 V
an octave, 0 V at C1, and the gate drops for a moment between two notes, so the modular's envelope starts again.
**CLK IN** leads the tempo: a modular's clock in sixteenths, or quarter notes tapped on a button. With pulses coming
in, PLAY waits for the next one, so the song starts in time, and the bars stay on the pulses the way they stay on a
DAW's beats. When the pulses stop, the song plays on at their tempo. See [A modular](#a-modular-cv-gate-and-clk-in)
below. What FMLOOP plays is 2.7.0's, sample for sample.

**New in 2.7.0** (FMLOOP 2.0's sound, see [its changes](../README.md#changes-in-20-two-cores-stereo-kits)): stereo.
Every part and every drum has its place (the bass, the kick and the snare in the middle, the chords a little left,
the lead a little right, the hats right, the shaker left, the toms across) and the echo's repeats go from side to
side; left and right added up are the mono mix as it was, so a speaker that adds them hears 2.6.0's balance. The thirteen drum kits are
as loud as one another (they were 9 LU apart; CHIP KIT is unchanged), FOUR BIT no longer buzzes in its top octaves,
and a silent FMLOOP costs the host less.

**New in 2.6.0: INTENSITY.** One control builds the band up from the kick alone and takes it down again while it
plays: **SHIFT + B**, an expression pedal, the strip under the pads on the stage, or the DAW (the `intensity`
parameter, on the SONG card). Eight steps: KICK, then the SNARE, the HATS, the BASS on the beat, the whole BASSLINE,
the CHORDS, the LEAD, and ALL (the toms, open hat, crash, percussion and soft hits too). It thins what the loops and
the band play, never what you play on the keys, a fill or a roll, so you can drop the band to a kick and solo over
it, then bring it back a layer at a time. See [INTENSITY](#intensity) below. At ALL, where it starts, FMLOOP plays as
2.5.1 did.

**New in 2.5.1** (released 10 December 2026) changes no sound: what it plays is 2.5.0's, sample for sample. In a DAW whose bar is 5,
7 or 9 eighths long while FMLOOP's METER is another, the song no longer skips half a beat at each of the DAW's bar
lines: FMLOOP stays on the DAW's beats, as "In a DAW" below says. And a host at a sample rate under 5.6 kHz (none is
known) no longer stops the audio.

**New in 2.4.0** (FMLOOP 1.8's, see [its changes](../README.md#changes-in-18-strums-and-arpeggios)): the chords
strum like a guitarist (downstrokes, upstrokes, scratches, in twelve rhythms and six feels), pick, stab, or run
through an arpeggiator (twelve orders, eight rates, one to four octaves) or a console's frame-fast CHIP arpeggio; the
lead has the arpeggiator too, on the keys you hold. **K4 held** opens the style page: **A** picks the style,
**encoders 1 to 4** its four values, **RETURN** turns it off. See
[the band and the styles](../README.md#the-band-and-the-styles-arp).

**New in 2.5.0** (FMLOOP 1.9's, see [its changes](../README.md#changes-in-19-forms-space-sounds-kits)): the first
PLAY of a first open plays the band (drums, bass, chords on a progression) and the keys play the lead over it; the
stage has PLAY, REC and STOP and keys you can play; new styles for the chords and the lead, SHAPES (eleven figures
that build, wait and resolve over a phrase), EUCLID and PATTERN, with FEEL and ECHO rows (**K4 held**, then **B**);
your own arps (**K4 held** and **K1**: KEPT IN U1, eight slots shared by every song, kept in `bank.fl`); ten more
scales, four more progressions, two more bass lines; KEYS = CHORD with eleven black-key moves; and **K2** a third
time: the SPACE page, the echo and room the parts share (eight spaces on **B**, four rows on **A**, each part's ECHO
and ROOM sends, ROOM ONLY). Nine new basses, every sound's four knobs re-picked and measured, eight new drum kits
(TABLA, METAL, and SONIC, RAGE, GUNSTAR, SHINOBI, NINJA and MOTAVIA, which play the Mega Drive games' own drum
samples), nine new beats with their own turns. In a DAW, 47 parameters to automate and map on eleven Editor cards (each
part's level and mute, the section, each part's sound and knobs, the SPACE page), and the band as MIDI out, a channel
each part, with the clock (see "In a DAW"). Unlike the FM-1, the VIBE edition opens the song it had: a DAW
project expects to come back as it was saved. See [the SPACE
page](../README.md#the-space-page-glo-a-third-time-the-echo-and-the-room) and [the band and the
styles](../README.md#the-band-and-the-styles-arp).

**New in 2.3.0** (FMLOOP 1.7's, see [its changes](../README.md#changes-in-17-the-band-improvises)): the band
improvises. **K2** tapped again on the setup page opens the DICE page, where **encoders 1 to 4** set how far each
part improvises on its own loop: your own notes, in your own order, at the loop's own times, with the loop as you
played it coming back every so often (**A** chooses ROLL, HOLD or RETURN, **B** changes it; **RETURN** held two
seconds: everything as played). Two new progressions at the end of the list, WANDER and WANDER FAR, walk a new way
each time round and always come home. See [the DICE page](../README.md#the-dice-page-glo-again-the-band-improvises).

**New in 2.2.0** (FMLOOP 1.6's, see [its changes](../README.md#changes-in-16-the-second-playtest)): a lead that sings
like the PO-128's (VIB WAIT on encoder 1) with six ways to slide, thirty Mega Drive FM sounds from real game patches
on a four-operator voice, a louder bass, sounds that keep their knobs, sections chained in an order with repeats
(hold K6 and tap F1 to F3 in turn), the four levels on the setup page's encoders, a creature for every sound, a
picture for every effect, and a hat party (off on the setup page).

**New in 2.1.0** (FMLOOP 1.5's, see [its changes](../README.md#changes-in-15-the-first-playtest)): every sound has
four knobs of its own, new Mega Drive FM sounds and a SEGA KIT, eleven chord changes on the black keys, a note editor
(K1 held), a LOOP length on the setup page, progressions of up to eight chords, creatures that show their knobs and
earn hats, and a scene for each section.

*Built with the VIBE FM SDK.* All sounds are made by the firmware, except the drums of the six sampled kits: 8-bit
samples built into the firmware (107 KB), so they play in the Playground and the plugin with nothing to load.

## Licence

MIT, as the rest of FMLOOP. See [../../LICENSE](../../LICENSE).
