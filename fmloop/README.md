# FMLOOP

A chip band in a loop pedal, for the **FM-1**. Four parts (drums, bass, chords, lead), each one a pixel creature.
You play, press REC, and keep playing: the loop closes on the bar by itself, and you stack layers on top or just
noodle over it.

![FMLOOP's screen at six moments](docs/screens.png)

**Status: version 1.0.1. It runs on a real FM-1.** Version 1.0 was installed on one on 4 December 2026 and played
there, by hand and over USB: it starts, counts in, records and plays loops, plays the band and the effects, and keeps
the song in the FM-1's memory. It also passes its checks in fm1-base's simulator and runs in the
[FM-1 emulator](https://github.com/joakimeriksson/fm1-emu). The table under "Timing" says which numbers were
measured on the hardware and which are still the design's.

This is the rebuild of LOOPTRON's FM-1 edition (the folder `fm1/` beside this one). The design it was built to is
[docs/DESIGN.md](docs/DESIGN.md).

## The first minute

1. **SEL** chooses the DRUMS. The white keys are sixteen drums.
2. **REC**. The metronome counts one bar: 4, 3, 2, 1 on the screen, PLAY blinking red. Play a beat on "one".
3. **REC** again when the beat has come round. It does not have to be on time: the loop closes on the nearest bar
   line. The egg on the left hatches.
4. **ENV** chooses the BASS. Play along. The loop is running and nothing is being recorded, so there is nothing to
   get wrong. When it sounds right, press **REC**, play it, press **REC** again.
5. Played something good and REC was off? Press **SAVE** (KEEP): the last pass is added as if REC had been on.
6. Do not like the last thing you added? Hold **REC**: it is taken back. Hold it again: it is back.
7. **LFO** chooses the CHORDS: every white key is a chord that fits. **EDIT** chooses the LEAD: the keys that are lit
   are the notes of the chord sounding now.
8. Hold **FX** and press white keys to throw effects at the whole band. **HOME** lets everything go.

Or let the band play: turn **ALGORITHM** to pick a chord progression, press **ARP** on the drums and on the bass to
give them a beat and a line, press **PLAY**, and solo over it on the LEAD.

## The four parts

| Button | Part | Keys | Sounds (PRESETS) |
| --- | --- | --- | --- |
| SEL | DRUMS | white keys: sixteen drums; a black key held: the last drum rolls | CHIP KIT, MICRO KIT, SYNTH KIT, DUST KIT |
| ENV | BASS | notes, one at a time | TRI BASS, PULSE BASS, SUB, SAW BASS, ACID, FM BASS, OCTAVE, PLUCK |
| LFO | CHORDS | white keys: the chords of the key; black keys: change the chord | SOFT PAD, PULSE PAD, E PIANO, ORGAN, GLASS, CHIP CHORD, STRINGS, PLUCKS |
| EDIT | LEAD | notes, one at a time, with glide and a vibrato that arrives late | HERO, SWEEP, SQUARE, BLEND, TRIANGLE, FOUR BIT, ARPY, ECHOES, SAWTOOTH, BELL, WHISTLE, ZAPPER |

A part's button chooses it; pressed when it is already chosen, it mutes or unmutes the part; held, it wipes the
part's loop (REC held brings it back).

**The creatures.** An empty part is an egg. Its first loop hatches it, more layers make it grow, muting puts it to
sleep, wiping turns it back into an egg. A creature jumps when its part makes a sound, and only then.

**The loop lanes** under the creatures show each part's loop note by note, with one playhead. The playhead is drawn
at the place the audio has reached, taken from the same clock the sound is made from.

## Recording

- **From a stop**, REC counts one bar in and then records. The click is on from the start.
- **While playing**, REC is an on/off switch: on, what you play is added to the chosen part; off, you play for free.
- **The first loop of a part** sets its length: 1 to 16 bars, rounded to the nearest bar when you press REC. Parts
  can have different lengths.
- **KEEP** (SAVE) adds the last pass you played with REC off.
- **REC held** takes back the last layer, and brings it back. After a wipe it brings the whole loop back.
- A loop holds 512 notes a part. A full loop says LOOP IS FULL and plays on.

Loops are notes, not audio: change the tempo, the sound or the key afterwards and the loops follow.

## Chords

On CHORDS, each white key plays a chord of the key you are in (C major to begin with: C, Dm, Em, F, G, Am, Bdim, and
on up). A black key held with it changes the chord. Every black key of the same name does the same thing:

| Black key | Name | What it does to the chord |
| --- | --- | --- |
| C# | FLIP | major becomes minor, minor becomes major |
| D# | 7TH | adds the seventh |
| F# | SUS | the third becomes a fourth |
| G# | ADD9 | adds the ninth |
| A# | FLAT | the whole chord a half step lower: the borrowed chords of film music and rock |

Tap a black key twice and its change stays on (it is listed in gold on the screen) until you tap it again. **HOME**
lets all of them go.

The chord that is sounding is written large on the screen. On BASS and LEAD the key lights follow it: the chord's
root is bright, its other notes half bright, the notes of the scale that sit well beside them dim, and a note that
would rub against the chord is dark. When the chord changes the lights change with it.

### Progressions

**ALGORITHM** picks a progression that the chords part plays by itself, in the key and scale of the setup page.
FREE is none. The next three chords are shown beside the one sounding.

| | |
| --- | --- |
| Plain | POP FOUR, SAD FOUR, FIFTIES, CANON, ROYAL ROAD, CIRCLE, TWO FIVE, TWELVE BAR |
| The old consoles | BOSS FIGHT, FORTRESS, VICTORY, ANDALUSIA |
| In the manner of Radiohead | CREEPER, NO ALARMS, KARMA, RIGHT PLACE, EXIT, FISHES, FADE OUT, JUST SO, PYRAMID, HIGH DRY, LUCKY |
| Film and further out | STARSHIP, LYDIAN LIFT, DORIAN VAMP, ROCK STEPS, DREAM, ICE CAVE |

Chords you play by hand and a chords loop you recorded sound together with the progression. The chord that began
last is the one written on the screen, and the one the bass line and the key lights follow.

### The band (ARP: STYLE)

ARP steps the chosen part through the ways it can play by itself; ARP held turns that off.

| Part | Styles |
| --- | --- |
| DRUMS | FOUR FLOOR, BACKBEAT, BOOM BAP, BREAK, HALF TIME, CHIP RUN, SHUFFLE, TRIBAL, DISCO |
| BASS | ROOTS, EIGHTHS, OCTAVES, OFFBEAT, WALK, PUSH, GALLOP, CHIP ARP (all follow the chord sounding) |
| CHORDS | BLOCK, STRUM, ARP, UP DOWN, PULSE, PUSH (how a chord is played, by hand or by the progression) |
| LEAD | ARP, FAST ARP, TWINKLE (the lead plays the notes of the chord sounding, by itself) |

## Effects

Hold **FX**: the sixteen white keys are sixteen effects on the whole band, for as long as a key is down. Tapped
twice, an effect stays on (listed in red) until tapped again. **HOME** lets everything go at once.

REPEAT 4, REPEAT 8, REPEAT 16, BUZZ, HALF, DOUBLE, REVERSE, TAPE STOP, LOW PASS, HIGH PASS, CRUSH, GATE, PUMP, ECHO,
ROBOT, WOBBLE.

While FX is held the four knobs are the four parts' levels.

## Every control

Made from the control map, `app/fl_ctl.def`. One control, one gesture, one job; no two knobs do the same thing.
`tools/controls.py check` fails the build when that stops being true, or when this table and the map differ.

### The main page

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SEL |  | DRUMS | choose the drums; chosen already: mute or unmute them |
| ENV |  | BASS | choose the bass; chosen already: mute or unmute it |
| LFO |  | CHORDS | choose the chords; chosen already: mute or unmute them |
| EDIT |  | LEAD | choose the lead; chosen already: mute or unmute it |
| SEL held |  | WIPE | wipe the drums' loop (REC held brings it back) |
| ENV held |  | WIPE | wipe the bass loop |
| LFO held |  | WIPE | wipe the chords' loop |
| EDIT held |  | WIPE | wipe the lead's loop |
| REC |  | REC | record on the chosen part, or stop recording; from a stop it counts one bar in first |
| REC held |  | TAKE BACK | take back the last layer of the chosen part; again: bring it back; after a wipe: bring the loop back |
| PLAY |  | PLAY | start from the top, or stop |
| SAVE |  | KEEP | keep what you just played: the last pass becomes a layer of the chosen part |
| ARP |  | STYLE | the next way the chosen part plays by itself: beats, bass lines, strums and arpeggios |
| ARP held |  | STYLE OFF | the chosen part stops playing by itself |
| SEQ |  | CLICK | the metronome on or off (the count before a recording always clicks) |
| GLO |  | SETUP | open the setup page |
| HOME |  | RESET | everything latched lets go: effects, chord changes; the octaves go home |
| HOME held |  | NEW SONG | held two seconds: all four loops wiped, the band and the progression off (REC held brings a loop back) |
| FX held |  | FX | while held: the keys are effects, the four knobs are the four levels |
| OCT- |  | OCT- | the chosen part an octave lower |
| OCT+ |  | OCT+ | the chosen part an octave higher |
| SELECT |  | TEMPO | the tempo, 40 to 240 beats a minute |
| ALGORITHM |  | CHORDS | the chord progression that plays by itself; FREE: none |
| PRESETS |  | SOUND | the chosen part's sound |
| MASTER |  | VOLUME | the volume |
| KNOB 1 | drums | TONE | dark to bright |
| KNOB 2 | drums | LENGTH | tight to ringing |
| KNOB 3 | drums | PITCH | the kit tuned down or up |
| KNOB 4 | drums | ROOM | the room around the kit |
| KNOB 1 | bass | TONE | dark to bright |
| KNOB 2 | bass | LENGTH | plucked to held |
| KNOB 3 | bass | GLIDE | how slowly a note slides to the next |
| KNOB 4 | bass | DRIVE | clean to growling |
| KNOB 1 | chords | TONE | dark to bright |
| KNOB 2 | chords | LENGTH | stabs to slow pads |
| KNOB 3 | chords | MOTION | still to swirling |
| KNOB 4 | chords | SPACE | the reverb |
| KNOB 1 | lead | TONE | thin to full |
| KNOB 2 | lead | VIBRATO | how deep the late vibrato goes |
| KNOB 3 | lead | GLIDE | how slowly a note slides to the next |
| KNOB 4 | lead | ECHO | the echo, in time with the tempo |
| white keys | drums | PADS | the sixteen drums |
| black keys | drums | ROLLS | held: the last drum rolls, a different speed on each black key |
| white keys | bass | NOTES | play the bass |
| black keys | bass | NOTES | the notes between |
| white keys | chords | CHORDS | each white key is a chord of the key you are in |
| black keys | chords | CHANGE | held: changes the chord (FLIP, 7TH, SUS, ADD9, FLAT) |
| black keys tapped twice | chords | LATCH | a chord change stays on until tapped again |
| white keys | lead | NOTES | play the lead |
| black keys | lead | NOTES | the notes between |

### While FX is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| white keys |  | EFFECT | an effect for as long as the key is down |
| white keys tapped twice |  | LATCH | the effect stays on until tapped again (HOME lets all go) |
| KNOB 1 |  | DRUMS | the drums' level |
| KNOB 2 |  | BASS | the bass level |
| KNOB 3 |  | CHORDS | the chords' level |
| KNOB 4 |  | LEAD | the lead's level |
| MASTER |  | VOLUME | the volume |

### The setup page (GLO)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SELECT |  | ROW | which setting |
| PRESETS |  | VALUE | change it |
| GLO |  | BACK | back to the main page |
| HOME |  | BACK | back to the main page |
| PLAY |  | PLAY | start from the top, or stop |
| MASTER |  | VOLUME | the volume |


## The setup page (GLO)

| Row | Values | What it is |
| --- | --- | --- |
| KEY | C to B | the key the chords, the progression and the key lights are in |
| SCALE | MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, HARMONIC | its scale |
| KEYS | IN KEY, PIANO | IN KEY (as it comes): the white keys of BASS and LEAD play the scale of the key, whatever the key, and a black key the half step above its neighbour. PIANO: the keys are the notes printed on them |
| SNAP | OFF, 1/32, 1/16, 1/8 | recorded notes are moved to the nearest step, or left where they were played |
| COUNT IN | OFF, 1 BAR, 2 BARS | the count before a recording from a stop |
| CLICK | 0 to 10 | how loud the metronome is |
| LATENCY | 0 to 40 MS | how long the FM-1 takes from a key to its sound. A recorded note is stored that much earlier, so it plays back where you played it. 14 until it has been measured on a real FM-1 |

The page also shows the processor load and the number of audio blocks that came late.

## What the lights say

- **PLAY**: dim green when stopped; green on every beat when playing; red on every beat during the count; red while
  recording, with the green beat on top.
- **The part buttons**: the chosen part is bright; a part that has a loop or plays by itself glows.
- **The keys**: on DRUMS the drums as they play; on CHORDS the white key of the chord sounding and the black keys
  whose change is on; on BASS and LEAD the root of the chord sounding now (bright), its other notes (half bright) and
  the notes of the scale that sit well beside them (dim); with FX held, the effects that are on.

## The song is kept

Stop, leave the FM-1 alone for four seconds, and the song (four loops, sounds, knobs, tempo, key, band) is written
to the FM-1's memory; SONG SAVED says so. It is there when the FM-1 is switched on again. The writing is done only
when nothing sounds, because writing to this memory stops the sound for a moment, and it is given up the moment you
touch anything. Two copies are kept in turn, so that switching off in the middle of a write loses nothing older.

**HOME held two seconds** starts a new song.

## A screen reader

With [fm1-reader](https://github.com/charlesvestal/fm1-reader) open on the computer, FMLOOP says in words what its
picture shows: where things stand when the reader starts to listen, the part chosen and its sound, a value once it
settles, a recording as it starts and closes, a chord played by hand, an effect as it comes on, the setup page's
row. Asked to say everything while the setup page is open, it also says the load, the voices and the late blocks,
which only that page shows. While no reader listens nothing is sent.

## MIDI

Notes 53 to 79 (F3 to G5) arriving by USB or the TRS input play the FM-1's own keys, on the chosen part. FMLOOP sends
no MIDI yet and does not follow MIDI clock.

## Timing

| What | Design figure | Measured |
| --- | --- | --- |
| Key to sound | two audio blocks (11.6 ms) and up to 1 ms for the key to be read, the same for every key and wherever the screen is in its drawing; the FM-1's key scan adds 1 to 2 ms before it trusts a press | in the timing model: 11.9 to 13.8 ms (`test/seq_test.c`). On hardware: not yet |
| Where a recorded note lands | within 1 ms of where it was played against what was heard | in the simulator's timing model: yes (`test/seq_test.c`) |
| Loop length | exact, in whole bars | yes: positions are counted in ticks of the tempo clock |
| Playhead | at the audio's own position | yes: `fl_seq_heard()` |
| Processor load | under half a block, so a late block never happens | on a real FM-1 (version 1.0, read off the setup page): 37 % with the band, ten voices and two effects on; no late block. In the FM-1 emulator: 28 % with fifteen voices and effects |
| The key timer | the timer that scans the keys and the lights runs ten thousand times a second, and FMLOOP takes the keys from it every millisecond | on a real FM-1 while the band played with effects on: never more than 102 microseconds from one turn to the next (100 is exact), none late. Once, 17 ms: while the song was being written to the flash, which happens only after a stop |
| The song in the flash | written four seconds after a stop, never while anything sounds | on a real FM-1: SONG SAVED 4.7 s after the stop, twice |
| Memory | 475 KB of RAM, 8 KB kept spare | 353 KB used, 122 KB free (the build's own report) |

### What the FM-1 says about itself

FMLOOP keeps its own measurements, and gives them to a computer that asks over USB-MIDI. Send the SysEx message
`F0 7D 4C 47 F7` (fm1-base's development readout); the answer is a line of text a message, and FMLOOP's own lines
come last:

```
fmloop 1.0.1 load 28 peak 31             the load in percent of a block's time, now and the most since the last readout
block us avg 1630 max 2410 n 13780       microseconds to make one block of sound (it has 5805), and how many blocks
gap us min 5790 max 5820                 microseconds from one block's start to the next: how evenly they are asked for
voices 15 peak 17 late 0 over 0          voices sounding, the most since the last readout, late blocks, blocks over 90 %
song saves 2 fails 0 run 2 lat 14        the song's writes to the flash, the transport, the LATENCY setting
```

The averages and the extremes start again with each readout, so "play something, then ask" measures that something.
The same message works on any firmware built on fm1-base; the lines above are FMLOOP's (`app_log` in `app/app.c`).
The numbers in this example are made up to show the form; the measured ones are in the table above.

## Building and testing

`sh build.sh check` runs everything that needs no FM-1 framework, on any machine with gcc and python3:

| Check | What it covers |
| --- | --- |
| `tools/controls.py check` | the control map: one job a control, no job on two controls, every control has a job |
| `test/eng_test.c` | the sound engine: every sound makes sound, stays inside its level, falls silent when let go |
| `test/seq_test.c` | the player: count-in, loop closing, layers, take back, KEEP, chords, progressions, lights, where notes land |
| `test/app_test.c` | the song in flash: written once, back after a restart, a write given up half way loses nothing; the screen reader's words |
| `test/view_shot.c` | the picture: plays a minute of music and writes the screen out along the way |
| `test/script_run.c` | the simulator scripts in `app/tests/` against a stand-in FM-1 |

The firmware itself is built with [fm1-base](https://github.com/charlesvestal/fm1-base) by the `fmloop-build`
workflow on GitHub: `sh build.sh host` runs the same scripts in fm1-base's own simulator, `sh build.sh package`
makes the `.fwsc` package.

## Layout

| File | What it is |
| --- | --- |
| `app/fl_engine.c` | the sound: voices, drums, the band's effects. Knows nothing of the FM-1 |
| `app/fl_music.c` | scales, chords, progressions, beats, bass lines |
| `app/fl_seq.c` | the clock, the loops, what every control does, the lights |
| `app/fl_view.c`, `app/fl_art.h` | the picture; the pixel art is made by `tools/gen_art.py` |
| `app/fl_ctl.def` | the control map |
| `app/app.c` | the only file that talks to fm1-base: keys in, sound out, the screen, the song in flash |
| `docs/DESIGN.md`, `docs/VIBE-PORT.md` | the design brief; how this goes back to the VIBE FM edition |

## Licence and thanks

MIT, see `LICENSE` at the top of this repository. Built on fm1-base by Charles Vestal (MPL-2.0) and the felucca
board support it uses. The sounds take their bearings from the Mega Man pocket operator and the Gamma mini synth;
no code or samples of either are used, and every sound is made by the firmware.
