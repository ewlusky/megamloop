# FMLOOP

A chip band in a loop pedal, for the **FM-1**. Four parts (drums, bass, chords, lead), each one a pixel creature.
You play, press REC, and keep playing: the loop closes on the bar by itself, and you stack layers on top or just
noodle over it.

![FMLOOP's screen at six moments](docs/screens.png)

**Status: version 1.5, made from the wishes of the first playtest (listed at the end, "Changes in 1.5"):** every
sound has four knobs of its own, new chip and Mega Drive FM sounds, eleven chord changes on the eleven black keys, a
note editor, a loop length you can set, progressions of up to eight chords, creatures that show their knobs and earn
hats, and a scene for each section. It passes its checks here and in fm1-base's simulator; it has not been on the
hardware. Version 1.4.1 was the release before it. Version 1.0 was installed on a real FM-1 on 4 December 2026 and played there, by hand and
over USB: it starts, counts in, records and plays loops, plays the band and the effects, and keeps the song in the
FM-1's memory. Version 1.1 added the effect keys' own knobs, the lock on knob 4 and the pool of twenty-four effects;
it passes its checks here and in fm1-base's simulator, and its package runs in the
[FM-1 emulator](https://github.com/joakimeriksson/fm1-emu). Version 1.2 adds the sections A, B and C with drum fills
between them, and a metronome that falls silent once the drums give the time; it passes its checks here and in
fm1-base's simulator (five scripts, 221 checks), and its package runs in the FM-1 emulator: the sections change on
the bar line with their fills, and a song with two sections is back after a restart. Version 1.3 adds the METER
(4/4, 3/4, 5/4, and 7/8 counted in three, two and two), the progression HIDEOUT and the bass line CLIMB made for
7/8, and mends a fault of every version before it: now and then the bass played the last chord's root on the first
note of a bar. It passes its checks here (the player's 492) and in fm1-base's simulator (six scripts, 273 checks),
and its package runs in the FM-1 emulator: with METER at 7/8 the band plays HIDEOUT with the bass line CLIMB, the
click and the picture count long, short, short. Version 1.4 makes the lead sing like a Mega Man lead: a deeper vibrato
that arrives late, a quick slide into each note on by default, a tremolo past halfway on the vibrato knob (see "The
lead sings like a Mega Man lead" below). None of 1.1 to 1.4 has been on the hardware yet. The table
under "Timing" says which numbers were measured on the hardware, on which version, and which are still the design's.

**On the VIBE FM:** FMLOOP 2.0.0, the same band with a TAPE that loops IN 1, is in [vibe/](vibe/README.md).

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
8. Hold **FX** and press white keys to throw effects at the whole band. While a key is down the knobs are that
   effect's own, and a twist of knob 4 to the right locks it on. **HOME** lets everything go.
9. Tap **SEQ**. The drums play a fill, and on the next bar line you are in **section B**, which starts out the
   same as A. Change something there (another beat with ARP, another progression with ALGORITHM, a loop wiped and
   played anew) and B is its own. Tap SEQ again to go back.

Or let the band play: turn **ALGORITHM** to pick a chord progression, press **ARP** on the drums and on the bass to
give them a beat and a line, press **PLAY**, and solo over it on the LEAD.

## The four parts

| Button | Part | Keys | Sounds (PRESETS) |
| --- | --- | --- | --- |
| SEL | DRUMS | white keys: sixteen drums; a black key held: the last drum rolls | CHIP KIT, MICRO KIT, SYNTH KIT, DUST KIT, SEGA KIT |
| ENV | BASS | notes, one at a time | TRI BASS, PULSE BASS, SUB, SAW BASS, RUBBER, FM BASS, OCTAVE, PLUCK, SLAP, SEGA BASS, ZAP BASS |
| LFO | CHORDS | white keys: the chords of the key; black keys: change the chord | SOFT PAD, PULSE PAD, E PIANO, ORGAN, GLASS, CHIP CHORD, STRINGS, PLUCKS, FM STAB |
| EDIT | LEAD | notes, one at a time, with glide and a vibrato that arrives late | HERO, SWEEP, SQUARE, BLEND, TRIANGLE, FOUR BIT, ARPY, ECHOES, SAWTOOTH, BELL, WHISTLE, ZAPPER, FM BRASS, SEGA LEAD, SUPER |

A part's button chooses it; pressed when it is already chosen, it mutes or unmutes the part; held, it wipes the
part's loop (REC held brings it back).

**The lead sings like a Mega Man lead.** Hold a note and, a sixth of a second later, a vibrato comes in (HERO's
KNOB 2, VIBRATO; halfway, where HERO starts, it swings about half a semitone either way; past halfway a tremolo joins
it, so the level wobbles too). Each new note slides in from the last one (KNOB 3, GLIDE; HERO starts with a short,
quick slide), and each starts with the console's "bwip", its pulse settling from square to thin. Play legato, the
next key down before the last is up, and the same voice slides on and its vibrato waits again, as on a new note. A
note after a rest of a second and a half or more starts clean, without a slide. Turn VIBRATO or GLIDE to the left to
switch either off.

**Every sound has four knobs of its own.** The screen names them above the knobs, and they change with the sound:
HERO has WIDTH, VIBRATO, GLIDE and ECHO; FM BRASS has FM, FEEDBACK, VIBRATO and GLIDE; ARPY has ARP (a chip
arpeggio on each note: octave, fifth, major, minor and more, named on the screen), SPEED, WIDTH and ECHO. No sound
has two knobs that do one thing. A sound chosen again starts from its own settings. The FM sounds (FM BRASS, SEGA
LEAD, SLAP, SEGA BASS, FM STAB and the SEGA KIT) are two operators with the modulator fed back into itself, as the
Mega Drive's chip makes them: FEEDBACK turns them from smooth to buzzing and brassy.

### The sounds and their knobs

| Part | Sound | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
| --- | --- | --- | --- | --- | --- |
| drums | CHIP KIT | TONE | LENGTH | PITCH | ROOM |
| drums | MICRO KIT | BITS | LENGTH | PITCH | ECHO |
| drums | SYNTH KIT | TONE | SNAP | DRIVE | ROOM |
| drums | DUST KIT | BITS | LENGTH | TONE | ROOM |
| drums | SEGA KIT | TONE | LENGTH | PITCH | DRIVE |
| bass | TRI BASS | LENGTH | GLIDE | SWEEP | DRIVE |
| bass | PULSE BASS | WIDTH | LENGTH | GLIDE | DRIVE |
| bass | SUB | BLEND | LENGTH | GLIDE | DRIVE |
| bass | SAW BASS | CUTOFF | BITE | GLIDE | DRIVE |
| bass | RUBBER | CUTOFF | RESO | LENGTH | GLIDE |
| bass | FM BASS | FM | LENGTH | GLIDE | DRIVE |
| bass | OCTAVE | BLEND | WIDTH | LENGTH | GLIDE |
| bass | PLUCK | CUTOFF | BITE | LENGTH | DRIVE |
| bass | SLAP | FM | FEEDBACK | LENGTH | GLIDE |
| bass | SEGA BASS | HARMONIC | FEEDBACK | LENGTH | DRIVE |
| bass | ZAP BASS | SWEEP | WIDTH | LENGTH | BITS |
| chords | SOFT PAD | CUTOFF | LENGTH | MOTION | ROOM |
| chords | PULSE PAD | PWM | LENGTH | MOTION | ROOM |
| chords | E PIANO | FM | LENGTH | TREMOLO | ROOM |
| chords | ORGAN | BLEND | MOTION | DRIVE | ROOM |
| chords | GLASS | FM | HARMONIC | LENGTH | ROOM |
| chords | CHIP CHORD | WIDTH | LENGTH | BITS | ECHO |
| chords | STRINGS | ATTACK | CUTOFF | MOTION | ROOM |
| chords | PLUCKS | CUTOFF | BITE | LENGTH | ECHO |
| chords | FM STAB | FM | FEEDBACK | LENGTH | ROOM |
| lead | HERO | WIDTH | VIBRATO | GLIDE | ECHO |
| lead | SWEEP | PWM | VIBRATO | VIB WAIT | ROOM |
| lead | SQUARE | WIDTH | TREMOLO | GLIDE | BITS |
| lead | BLEND | BLEND | VIBRATO | DETUNE | ECHO |
| lead | TRIANGLE | VIBRATO | GLIDE | ATTACK | ROOM |
| lead | FOUR BIT | BITS | VIBRATO | SWEEP | ECHO |
| lead | ARPY | ARP | SPEED | WIDTH | ECHO |
| lead | ECHOES | WIDTH | RELEASE | VIBRATO | ECHO |
| lead | SAWTOOTH | CUTOFF | RESO | GLIDE | ECHO |
| lead | BELL | FM | HARMONIC | RELEASE | ROOM |
| lead | WHISTLE | VIBRATO | ATTACK | GLIDE | ROOM |
| lead | ZAPPER | SWEEP | WIDTH | LENGTH | ECHO |
| lead | FM BRASS | FM | FEEDBACK | VIBRATO | GLIDE |
| lead | SEGA LEAD | FEEDBACK | FM | VIB WAIT | ECHO |
| lead | SUPER | DETUNE | WIDTH | GLIDE | ROOM |

| Knob | What it does |
| --- | --- |
| WIDTH | the pulse's width: thin and nasal to a round square |
| BLEND | the second wave mixed in |
| CUTOFF | the filter: dark to bright |
| RESO | the filter's ring |
| BITE | how far the filter opens on each note |
| FM | how hard the FM bites: soft to brassy and bright |
| FEEDBACK | the FM wave fed back into itself: smooth to buzzing |
| HARMONIC | the FM's second wave, in whole steps: a half to seven times |
| DETUNE | the second wave against the first: wider |
| LENGTH | short to long |
| ATTACK | how slowly a note swells in |
| RELEASE | how long a note rings after it is let go |
| VIBRATO | the late vibrato: deeper as it turns, and past halfway a tremolo joins in |
| VIB WAIT | how long before the vibrato arrives |
| TREMOLO | the level wobbling, late as the vibrato |
| GLIDE | how slowly a note slides to the next |
| ECHO | the echo, in time with the tempo |
| ROOM | the room around it |
| DRIVE | clean to growling |
| MOTION | still to swirling |
| SWEEP | each note starts below or above and drops into place |
| ARP | a chip arpeggio on each note: off, octave, fifth, major, minor, power, sus, trill |
| SPEED | the arpeggio's speed |
| PWM | the pulse's width swaying |
| BITS | fewer bits: grittier |
| TONE | dark to bright |
| PITCH | the kit tuned down or up |
| SNAP | the drums' rattle against their tone |

**The creatures.** An empty part is an egg. Its first loop hatches it, more layers make it grow, muting puts it to
sleep, wiping turns it back into an egg. A creature jumps when its part makes a sound, and only then.

They also show what their sound's knobs are doing, whichever four the sound has: a colour knob (WIDTH, CUTOFF, FM,
TONE and the like) makes the body darker or lighter; VIBRATO, TREMOLO, MOTION or PWM make it sway as it sings; ECHO
and ROOM give it a shadow that stands further off as they turn; DRIVE, BITS, FEEDBACK or RESO turned past halfway
turn its eyes red and throw sparks; LENGTH, ATTACK, RELEASE, SNAP or PITCH change how high it jumps; GLIDE, SWEEP or
ARP draw speed lines behind it. And they grow up as you play: a creature that has been heard for a while (about forty
seconds, sooner under an effect; each layer counts too) starts to glitter, and one that keeps going gets its hat (a
cap for the drummer, a beanie for the bass, a top hat for the chords, a crown for the lead), with a shower of hearts.
An egg starts again from nothing.

**The scenes.** Each section has its own: A is the night sky, B a dusk with the sun going down behind the hills a
little more each bar, C under the sea, with weed that sways and bubbles that rise on the beat.

**The loop lanes** under the creatures show each part's loop note by note, with one playhead. The playhead is drawn
at the place the audio has reached, taken from the same clock the sound is made from.

## Recording

- **From a stop**, REC counts one bar in and then records. The click sounds for the count, and after it for as
  long as no drums give the time (CLICK on the setup page: OFF, AUTO, ON). The count is the bar's own: four beats in
  4/4, three in 7/8 (see "Meter").
- **While playing**, REC is an on/off switch: on, what you play is added to the chosen part; off, you play for free.
- **The first loop of a part** sets its length: 1 to 16 bars (13 in 5/4), rounded to the nearest bar when you press
  REC. Parts can have different lengths.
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
| Odd time | HIDEOUT, in the manner of Dorian Concept's "Hide": a minor ninth chord, then the major chords a third, a fifth and a seventh above it (see "Meter") |
| Long ones: five to eight chords | FIVE ALIVE (5), DRIFT (5), BLUE BOMBER (6, a Mega Man minor), SUNSET (6), ALL FIFTHS (7: every chord of the key round the circle), DESCENT (8: the bass walks down a step a bar, with inversions) |

**A long progression and the loop.** A progression of five, six or seven bars goes round in five, six or seven bars,
and the band follows it. A loop you record closes on the bar line as always, so a two-bar drum loop simply goes round
under it. To record a loop as long as the progression (a bass line that follows all seven chords), set **LOOP** on
the setup page to **PROGRESSION**: the first take then closes by itself after the whole progression.

Chords you play by hand and a chords loop you recorded sound together with the progression. The chord that began
last is the one written on the screen, and the one the bass line and the key lights follow.

The progressions are written from the first note of the major scale, so a minor one starts on its sixth step: with
KEY C and SCALE MAJOR, SAD FOUR is in A minor. HIDEOUT starts on the second step, which makes it Dorian: KEY Eb gives
F Dorian. Two of its chords have a sixth on top (Eb6, Abmaj13): the 6TH black key makes those by hand.

### The band (ARP: STYLE)

ARP steps the chosen part through the ways it can play by itself; ARP held turns that off.

| Part | Styles |
| --- | --- |
| DRUMS | FOUR FLOOR, BACKBEAT, BOOM BAP, BREAK, HALF TIME, CHIP RUN, SHUFFLE, TRIBAL, DISCO |
| BASS | ROOTS, EIGHTHS, OCTAVES, OFFBEAT, WALK, PUSH, GALLOP, CHIP ARP, CLIMB (all follow the chord sounding) |
| CHORDS | BLOCK, STRUM, ARP, UP DOWN, PULSE, PUSH (how a chord is played, by hand or by the progression) |
| LEAD | ARP, FAST ARP, TWINKLE (the lead plays the notes of the chord sounding, by itself) |

## Meter

**METER** on the setup page (GLO) says how long a bar is and how it is counted:

| METER | A bar | Counted | What the band's patterns do |
| --- | --- | --- | --- |
| 4/4 | four beats | 1 2 3 4 | as written |
| 3/4 | three beats | 1 2 3 | the first three beats of each pattern |
| 5/4 | five beats | 1 2 3 4 5 | three beats and two: the first three, then the first two again |
| 7/8 | seven eighths | long, short, short (3 + 2 + 2 eighths) | 4/4 with its fourth eighth left out: the first three eighths, then the second half |

![The setup page with METER at 7/8, and a bar of seven on the main page](docs/meter.png)

Everything keeps to the bar of the meter: the click and the count-in sound the counted beats (in 7/8 three clicks a
bar, the first of them long), the boxes at the top of the screen are as wide as their beats are long, a loop closes
on a whole number of those bars, a progression's chords last a bar each, a fill ends on the bar line and a section
changes there. A chord that lasts half a bar (CANON) gives way where the bar divides: after three eighths in 7/8,
after three beats in 5/4, after two in 3/4.

The meter belongs to the whole song, and it can change only while the song has no loops, because a loop is so many
bars long. With a loop anywhere, METER stays and the page says WIPE THE LOOPS FIRST. The band alone (beats, bass
lines, a progression) changes meter while it plays, from the top of a bar.

**The riff this was made for.** Dorian Concept's "Hide" climbs through its chords in seven: three eighths, two and
two. To play in its manner:

1. GLO: KEY **Eb** (the notes of F Dorian), METER **7/8**. GLO again.
2. ALGORITHM all the way to the right: **HIDEOUT**. The chords are Fm9, Abmaj13, Cm9 and Eb6, a bar each.
3. ENV for the BASS, then ARP until it says **CLIMB**: the root, the fifth and the seventh; the ninth and the tenth;
   the eleventh and the seventh an octave up. On the first chord that is F2 C3 Eb3, G3 Ab3, Bb3 Eb4.
4. PLAY. The click counts long, short, short until you give the drums a beat (SEL, then ARP).
5. EDIT for the LEAD and play over it: the lit keys are the chord's notes, as always.

CLIMB follows any chord in any meter. In 4/4 it rests for an eighth after its third note; in 7/8 that rest is what
the meter leaves out, and the figure fills the bar. The chords and the figure are written here from a description of
the piece, not taken from the recording.

## Sections

A song has three sections, **A**, **B** and **C**: a verse, a chorus and a bridge, or a groove, its variation and a
breakdown. Each section has its own four loops, its own beat, bass line and styles (ARP), its own sleeping parts and
its own chord progression. The sounds, the knobs, the levels, the octaves, the tempo, the key and the effect keys
belong to the whole song.

- **Tap SEQ**: the drums play a **fill**, and on the next bar line the song is in the other section, from its top.
  The other section is the one you were in before; the first time, B. Tapped again before the line, the change is
  called off. Where the drums are silent or asleep in both sections there is no fill, only the change.
- **Hold SEQ** and the four part buttons are **A, B, C** and **FILL**: SEL, ENV and LFO go to that section at the
  next bar line with no fill, EDIT plays a fill and the song stays where it is. The screen shows the four while SEQ
  is down. Held and let go with nothing pressed, SEQ does nothing: a look.
- **Stopped**, a change is made at once, so a section can be set up before it is played.

**A section starts out the same as the one you came to it from.** Go to B for the first time and nothing drops out:
B plays A's loops, and the screen says `B=A`. The first thing you change in B (a note recorded, a loop wiped, another
beat, another progression, a part put to sleep) makes B its own: from then on A and B go their own ways, and B's
letter stands on white. So the way to a chorus is: build the verse, tap SEQ, and change what should be different.

**The fill** takes the kit for the rest of the bar, whatever beat or drum loop was playing, gets louder as it goes
and ends in a crash on the "one". There are three (a snare roll, down the toms, stops), played in turn, in the beat's
own swing. A fill asked for late in the bar is short.

**Recording goes with you.** With REC on, a change of section ends what was being recorded at the bar line (a first
take becomes a loop there), and REC stays on for the same part in the new section.

**SEQ and HOME held two seconds**: only the section you are in keeps its loops; the other two are the same as it
again. That is how B and C are started afresh from a verse that has grown. The same hold once more gives the other
two theirs back, as long as nothing has been changed in them since. HOME held alone is still a new song, in
section A.

## Effects

Hold **FX**: the sixteen white keys are sixteen effect keys. A key's effect is on the whole band for as long as the
key is down. Once a key is down you can let FX go.

**While an effect key is down, the knobs are that effect's own:**

- **KNOB 1, 2 and 3** are its three values. The screen names them and shows where each stands.
- **KNOB 4 is the lock.** A twist to the right, and the effect stays on when you let the key go: it is listed in
  red on the screen and its key glows. Press the key again and twist to the left, and it is free.
- **SELECT** puts another effect on the key, round a pool of twenty-four. You hear it at once, so you can choose by
  ear.
- **HOME** gives the key back the effect and the values it came with.

With no key down, **HOME** lets every lock go at once, and with FX held the four knobs are the four parts' levels.
FX and HOME held two seconds puts all sixteen keys back as they came (your loops are left alone).

Which effect a key holds and how you set it is kept with the song. Locks are not: a song starts clean.

The keys as they come, from the left: REPEAT 4, REPEAT 8, REPEAT 16, BOUNCE, HALF, SCRATCH, REVERSE, TAPE STOP,
LOW PASS, HIGH PASS, CRUSH, GATE, PUMP, ECHO, BUILD, SOLO. The three REPEAT keys are one effect set three ways, and
two keys may hold the same effect with different settings: the key pressed last gives it its values. DOUBLE, SHUFFLE,
FREEZE, SWEEP, DRIVE, WASH, ROBOT, WOBBLE, FLANGE and HARMONY wait in the pool.

### The pool

The first nine play the tape. FMLOOP writes the band onto a tape of three quarters of a second all the time, and a
tape effect reads it back its own way in place of the music. One of them runs at a time, the newest. The other
fifteen can all be on together, and with a tape effect.

| Effect | What it does |
| --- | --- |
| REPEAT | the last LENGTH of the music, again and again. FADE: each repeat quieter, and when it has gone the music comes back and a new piece is taken. PITCH: each repeat that many half steps higher or lower |
| BOUNCE | a ball let fall: the piece repeats, each time shorter (SHRINK) and, with RISE, higher |
| HALF | the tape slowed: a PIECE of the music at SPEED, then on from where the music is now. DARK dulls it |
| DOUBLE | the tape sped up, a PIECE at a time |
| REVERSE | backwards from now, a PIECE at a time |
| TAPE STOP | the tape runs down to a stop in TIME. Let go, the music is back at once, or spins up (SPIN UP). AGAIN: while it is on, it runs down again every two bars, bar or half bar |
| SCRATCH | the tape held and pushed to and fro under the head, at RATE and DEPTH far. CUT chops it like a fader |
| SHUFFLE | the music slice by slice: this slice, an earlier one (JUMPS), or one played backwards (BACKWARD) |
| FREEZE | the moment held as a cloud of grains: their SIZE, how far apart they are taken (SPRAY), their PITCH |
| LOW PASS | the highs taken away: the filter closes to CUTOFF in SWEEP's time and springs back when let go |
| HIGH PASS | the lows taken away, the same way |
| SWEEP | a ringing band that climbs and falls in time by itself |
| CRUSH | fewer steps (GRIT) and fewer samples a second (RATE) |
| DRIVE | overdrive: GAIN, TONE, and BIAS for a lopsided, broken edge |
| GATE | the band chopped in time: RATE, how long each piece is open (WIDTH), and a PATTERN of eight steps |
| PUMP | the band ducks on the beat and swells back |
| ECHO | the band thrown into an echo in time; its tail rings on after the key |
| WASH | a large room on everything |
| ROBOT | the band multiplied by a tone: its PITCH, the DEPTH, its SHAPE from round to square |
| WOBBLE | the pitch sways like a warped record |
| FLANGE | a very short echo that feeds itself, its length swept: the jet |
| BUILD | over LENGTH the lows are taken away (CUT) and a noise climbs (NOISE). Let go on the one, and everything is back at once |
| SOLO | only PART is heard. REST: how much of the others stays. FADE: how fast they go and come back |
| HARMONY | the same music a few notes higher or lower beside it: INTERVAL, MIX, DETUNE |

Each effect's three knobs, with the value it comes with in bold. A length is a part of a bar (1/8 is an eighth
note). A piece longer than the tape is halved until it fits. This table is printed by the sound engine itself
(`eng_test table`), and the build fails when the two differ.

| Effect | Knob 1 | Knob 2 | Knob 3 |
| --- | --- | --- | --- |
| REPEAT | LENGTH: 1/2, 1/4, 1/6, **1/8**, 1/12, 1/16, 1/24, 1/32, 1/64 | FADE: 0 to 32, **0** | PITCH: -6, -5, -4, -3, -2, -1, **0**, +1, +2, +3, +4, +5, +6 |
| BOUNCE | LENGTH: 1/2, **1/4**, 1/6, 1/8, 1/12, 1/16, 1/24, 1/32, 1/64 | SHRINK: 0 to 32, **12** | RISE: 0 to 32, **0** |
| HALF | SPEED: 3/4, 2/3, **1/2**, 1/3, 1/4 | PIECE: BAR, 1/2, **1/4**, 1/8, 1/16 | DARK: 0 to 32, **0** |
| DOUBLE | SPEED: X 1.5, **X 2**, X 3, X 4 | PIECE: BAR, 1/2, **1/4**, 1/8, 1/16 | MIX: 0 to 32, **32** |
| REVERSE | PIECE: BAR, 1/2, **1/4**, 1/8, 1/16 | SPEED: HALF, **PLAIN**, DOUBLE | MIX: 0 to 32, **32** |
| TAPE STOP | TIME: 1/8, 1/4, **1/2**, BAR, 2 BARS | SPIN UP: **OFF**, 1/16, 1/8, 1/4, 1/2 | AGAIN: **OFF**, 2 BARS, BAR, 1/2 |
| SCRATCH | RATE: 1/4, **1/8**, 1/12, 1/16, 1/24, 1/32 | DEPTH: 0 to 32, **16** | CUT: 0 to 32, **0** |
| SHUFFLE | SLICE: 1/8, **1/16**, 1/32 | JUMPS: 0 to 32, **20** | BACKWARD: 0 to 32, **8** |
| FREEZE | SIZE: 0 to 32, **12** | SPRAY: 0 to 32, **8** | PITCH: -12, -7, -5, **0**, +5, +7, +12 |
| LOW PASS | CUTOFF: 0 to 32, **6** | RESONANCE: 0 to 32, **10** | SWEEP: AT ONCE, **1/4**, 1/2, BAR, 2 BARS, 4 BARS |
| HIGH PASS | CUTOFF: 0 to 32, **26** | RESONANCE: 0 to 32, **10** | SWEEP: AT ONCE, **1/4**, 1/2, BAR, 2 BARS, 4 BARS |
| SWEEP | RATE: 4 BARS, 2 BARS, **BAR**, 1/2, 1/4, 1/8, 1/16 | RANGE: 0 to 32, **24** | RESONANCE: 0 to 32, **16** |
| CRUSH | GRIT: 0 to 32, **8** | RATE: 0 to 32, **5** | MIX: 0 to 32, **32** |
| DRIVE | GAIN: 0 to 32, **16** | TONE: 0 to 32, **20** | BIAS: 0 to 32, **0** |
| GATE | RATE: 1/4, 1/8, 1/12, **1/16**, 1/24, 1/32 | WIDTH: 0 to 32, **16** | PATTERN: **ALL**, OFFBEAT, 3 3 2, GALLOP, SKIP, SPARSE |
| PUMP | DEPTH: 0 to 32, **32** | RATE: 1/2, **1/4**, 1/8 | SHAPE: 0 to 32, **24** |
| ECHO | TIME: 1/16, 1/12, 1/8, **3/16**, 1/4, 3/8 | FEEDBACK: 0 to 32, **16** | TONE: 0 to 32, **10** |
| WASH | SIZE: 0 to 32, **20** | AMOUNT: 0 to 32, **20** | TONE: 0 to 32, **14** |
| ROBOT | PITCH: 0 to 32, **24** | DEPTH: 0 to 32, **27** | SHAPE: 0 to 32, **0** |
| WOBBLE | RATE: 0 to 32, **19** | DEPTH: 0 to 32, **16** | MIX: 0 to 32, **32** |
| FLANGE | RATE: 0 to 32, **8** | DEPTH: 0 to 32, **24** | FEEDBACK: 0 to 32, **22** |
| BUILD | LENGTH: 1 BAR, **2 BARS**, 4 BARS, 8 BARS | NOISE: 0 to 32, **16** | CUT: 0 to 32, **20** |
| SOLO | PART: **DRUMS**, BASS, CHORDS, LEAD, DRUM+BASS, CHRD+LEAD | REST: 0 to 32, **0** | FADE: 0 to 32, **2** |
| HARMONY | INTERVAL: -12, -7, -5, 0, +3, +4, +5, **+7**, +12 | MIX: 0 to 32, **16** | DETUNE: 0 to 32, **4** |

The pool is drawn from the punch-in effects of the pocket operators (the repeats and the bouncing ball, half rate,
reverse, scratch, the filters and their sweeps, bit crush, distortion, the trance gate, the solos, the build-up, the
fifth) and from what a DJ mixer does to a whole track (echo out, wash, flanger, pump).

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
| SAVE held |  | EDIT | held: the note editor for the chosen part's loop (the next table) |
| ARP |  | STYLE | the next way the chosen part plays by itself: beats, bass lines, strums and arpeggios |
| ARP held |  | STYLE OFF | the chosen part stops playing by itself |
| SEQ |  | A / B | to the section you were in before (B the first time) at the next bar line, with a drum fill up to it when the drums play; again before the line: called off. Stopped: at once |
| SEQ held |  | SECTIONS | while held: the four part buttons are sections A, B and C and the fill (held and let go with nothing pressed: only a look) |
| GLO |  | SETUP | open the setup page |
| HOME |  | RESET | everything locked or latched lets go: effects, chord changes; the octaves go home |
| HOME held |  | NEW SONG | held two seconds: all four loops wiped, the band and the progression off (REC held brings a loop back) |
| FX held |  | FX | while held: the white keys are the sixteen effect keys, the four knobs are the four levels |
| OCT- |  | OCT- | the chosen part an octave lower |
| OCT+ |  | OCT+ | the chosen part an octave higher |
| SELECT |  | TEMPO | the tempo, 40 to 240 beats a minute |
| ALGORITHM |  | CHORDS | the chord progression that plays by itself; FREE: none |
| PRESETS |  | SOUND | the chosen part's sound |
| MASTER |  | VOLUME | the volume |
| KNOB 1 |  | VALUE 1 | the chosen sound's first value: each sound has four of its own, named on the screen (see The sounds and their knobs) |
| KNOB 2 |  | VALUE 2 | its second |
| KNOB 3 |  | VALUE 3 | its third |
| KNOB 4 |  | VALUE 4 | its fourth |
| white keys | drums | PADS | the sixteen drums |
| black keys | drums | ROLLS | held: the last drum rolls, a different speed on each black key |
| white keys | bass | NOTES | play the bass |
| black keys | bass | NOTES | the notes between |
| white keys | chords | CHORDS | each white key is a chord of the key you are in |
| black keys | chords | CHANGE | held: changes the chord, each black key its own way: from the left INV 1, INV 2, WIDE, FLIP, 7TH, SUS4, ADD9, FLAT, SUS2, 6TH, DIM; held together they add up |
| black keys tapped twice | chords | LATCH | a chord change stays on until tapped again |
| white keys | lead | NOTES | play the lead |
| black keys | lead | NOTES | the notes between |

### While FX is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| white keys |  | EFFECT | the key's effect for as long as the key is down; while it is down the controls of the next table are its own |
| KNOB 1 |  | DRUMS | the drums' level |
| KNOB 2 |  | BASS | the bass level |
| KNOB 3 |  | CHORDS | the chords' level |
| KNOB 4 |  | LEAD | the lead's level |
| HOME held |  | ALL AS NEW | held two seconds: all sixteen effect keys get back the effects and the values they came with (the loops are left alone) |
| MASTER |  | VOLUME | the volume |

### While an effect key is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| KNOB 1 |  | FIRST | the effect's first value; its name and where it stands are on the screen |
| KNOB 2 |  | SECOND | its second value |
| KNOB 3 |  | THIRD | its third value |
| KNOB 4 |  | LOCK | to the right: the effect stays on when the key is let go; to the left: it is free again (HOME lets every lock go) |
| SELECT |  | EFFECT | another effect for this key, round the pool of twenty-four; it comes with its own first values and sounds at once |
| HOME |  | AS NEW | this key gets back the effect and the values it came with |
| MASTER |  | VOLUME | the volume |

### While SEQ is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SEL |  | A | to section A at the next bar line, with no fill (the section you are in: a change that waits is called off) |
| ENV |  | B | to section B at the next bar line |
| LFO |  | C | to section C at the next bar line |
| EDIT |  | FILL | the drums play a fill to the end of the bar; the song stays where it is |
| HOME held |  | ONLY THIS | held two seconds: only the section you are in keeps its loops, and the other two are the same as it again; once more gives them theirs back |
| MASTER |  | VOLUME | the volume |

### The note editor (KEEP held)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| KNOB 1 |  | NOTE | which note: the next or the one before, round the loop; it sounds, and it is marked on its lane |
| KNOB 2 |  | START | move it, a step of SNAP at a time (a sixteenth when SNAP is off) |
| KNOB 3 |  | LENGTH | make it longer or shorter; on the drums LEVEL: louder or softer |
| KNOB 4 |  | PITCH | a semitone up or down; on the drums another drum, on the chords another chord (its changes kept) |
| REC |  | DELETE | delete the note |
| REC held |  | BACK | the note deleted last comes back |
| SAVE |  | DONE | close the editor |
| HOME |  | DONE | close the editor |
| PLAY |  | PLAY | start from the top, or stop |
| MASTER |  | VOLUME | the volume |

### The setup page (GLO)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SELECT |  | ROW | which setting |
| PRESETS |  | VALUE | change it (LOOP: AUTO closes a first loop when REC is pressed; 1 to 16 BARS or PROGRESSION, the progression's length, close it by themselves) |
| GLO |  | BACK | back to the main page |
| HOME |  | BACK | back to the main page |
| PLAY |  | PLAY | start from the top, or stop |
| MASTER |  | VOLUME | the volume |

## The setup page (GLO)

| Row | Values | What it is |
| --- | --- | --- |
| KEY | C to B | the key the chords, the progression and the key lights are in |
| SCALE | MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, HARMONIC | its scale |
| METER | 4/4, 3/4, 5/4, 7/8 | how long a bar is and how it is counted (see "Meter"). It changes only while the song has no loops |
| KEYS | IN KEY, PIANO | IN KEY (as it comes): the white keys of BASS and LEAD play the scale of the key, whatever the key, and a black key the half step above its neighbour. PIANO: the keys are the notes printed on them |
| SNAP | OFF, 1/32, 1/16, 1/8 | recorded notes are moved to the nearest step, or left where they were played |
| COUNT IN | OFF, 1 BAR, 2 BARS | the count before a recording from a stop |
| CLICK | OFF, AUTO, ON | the metronome while the song plays. AUTO (as it comes): it clicks until drums give the time (a beat, or a drum loop, that is awake) and comes back when they stop. The count before a recording always clicks |
| CLICK LEVEL | 0 to 10 | how loud the metronome is |
| LATENCY | 0 to 40 MS | how long the FM-1 takes from a key to its sound. A recorded note is stored that much earlier, so it plays back where you played it. 14 until it has been measured on a real FM-1 |

The page also shows the processor load and the number of audio blocks that came late.

## What the lights say

- **PLAY**: dim green when stopped; green on every counted beat when playing; red on every beat during the count; red
  while recording, with the green beat on top.
- **The part buttons**: the chosen part is bright; a part that has a loop or plays by itself glows.
- **SEQ**: blinks while a change of section waits for the bar line, and is bright during a fill. While it is held,
  SEL, ENV and LFO show the section the song is in, and EDIT a fill.
- **The keys**: on DRUMS the drums as they play; on CHORDS the white key of the chord sounding and the black keys
  whose change is on; on BASS and LEAD the root of the chord sounding now (bright), its other notes (half bright) and
  the notes of the scale that sit well beside them (dim); with FX or an effect key held, the sixteen effect keys: bright
  while down, half bright when locked.

## The song is kept

Stop, leave the FM-1 alone for four seconds, and the song (the loops of its sections, sounds, knobs, tempo, key,
meter, band, the sixteen effect keys) is written to the FM-1's memory; SONG SAVED says so. It is there when the FM-1 is
switched on again, and opens in section A. The writing is done only when nothing sounds, because writing to this
memory stops the sound for a moment, and it is given up the moment you touch anything. Two copies are kept in turn,
so that switching off in the middle of a write loses nothing older. A song written by version 1.0 or 1.1 is read as
it is: it is section A. A song of version 1.2 or older is in 4/4.

**HOME held two seconds** starts a new song. The sounds, the tempo and the effect keys stay as you set them.

The song's place in the memory is FMLOOP's own choice, and another firmware may use the same place. After another
firmware has been installed and FMLOOP put back, the song may be gone: FMLOOP then starts a new one.

## A screen reader

With [fm1-reader](https://github.com/charlesvestal/fm1-reader) open on the computer, FMLOOP says in words what its
picture shows: where things stand when the reader starts to listen, the part chosen and its sound, a value once it
settles, a recording as it starts and closes, a chord played by hand, an effect as it comes on, a held effect key's
value, its lock and the effect put on it, a change of section, the setup page's row. Asked to say everything while the setup page is open, it also says the load, the voices and the late blocks,
which only that page shows. While no reader listens nothing is sent.

## MIDI

Notes 53 to 79 (F3 to G5) arriving by USB or the TRS input play the FM-1's own keys, on the chosen part. ALL NOTES
OFF and ALL SOUND OFF (CC 123 and 120, what a DAW sends when it stops) let go of every key a note holds. FMLOOP sends
no MIDI yet and does not follow MIDI clock.

## Timing

| What | Design figure | Measured |
| --- | --- | --- |
| Key to sound | two audio blocks (11.6 ms) and up to 1 ms for the key to be read, the same for every key and wherever the screen is in its drawing; the FM-1's key scan adds 1 to 2 ms before it trusts a press | in the timing model: 11.9 to 13.8 ms (`test/seq_test.c`). On hardware: not yet |
| Where a recorded note lands | within 1 ms of where it was played against what was heard | in the simulator's timing model: yes (`test/seq_test.c`) |
| Loop length | exact, in whole bars | yes: positions are counted in ticks of the tempo clock |
| Playhead | at the audio's own position | yes: `fl_seq_heard()` |
| Processor load | under half a block, so a late block never happens | on a real FM-1 (version 1.0, read off the setup page): 37 % with the band, ten voices and two effects on; no late block. In the FM-1 emulator: 28 % with fifteen voices and effects. Version 1.1 in the FM-1 emulator: 17 % with the band alone (seven voices), 29 % with eleven effects locked on top of it (a tape effect and ten of the others), no late block. Version 1.2 in the FM-1 emulator: 26 % with the whole band playing by itself (seventeen voices), no late block. Version 1.3 in the FM-1 emulator, in 7/8: 30 % with the whole band playing by itself (sixteen to nineteen voices), no late block. On a PC one effect adds at most a ninth to the time the music itself takes, and a tape effect with all fifteen others on adds three quarters. That heaviest case has not been measured on the hardware |
| The key timer | the timer that scans the keys and the lights runs ten thousand times a second, and FMLOOP takes the keys from it every millisecond | on a real FM-1 while the band played with effects on: never more than 102 microseconds from one turn to the next (100 is exact), none late. Once, 17 ms: while the song was being written to the flash, which happens only after a stop |
| The song in the flash | written four seconds after a stop, never while anything sounds | on a real FM-1: SONG SAVED 4.7 s after the stop, twice |
| Memory | 475 KB of RAM, 8 KB kept spare | 432 KB used, 43 KB free (the build's own report, versions 1.2 and 1.3: the three sections' loops and the longer song take 66 KB more than 1.1) |

### What the FM-1 says about itself

FMLOOP keeps its own measurements, and gives them to a computer that asks over USB-MIDI. Send the SysEx message
`F0 7D 4C 47 F7` (fm1-base's development readout); the answer is a line of text a message, and FMLOOP's own lines
come last:

```
fmloop 1.3 load 28 peak 31               the load in percent of a block's time, now and the most since the last readout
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
| `tools/device_calls.py` | the firmware's sources call nothing of the C library but memset and memcpy, which is all the FM-1 has |
| `test/eng_test.c` | the sound engine: every sound makes sound, stays inside its level, falls silent when let go; each of the twenty-four effects over a tune, at every extreme of its values, while its knobs turn, and all that can be on at once |
| `test/seq_test.c` | the player: count-in, loop closing, layers, take back, KEEP, chords, progressions, the effect keys, the sections and the fill, the meters (what the bass, the drums and the click play in each, by the tick), lights, where notes land, songs of older versions |
| `test/app_test.c` | the song in flash: written once, back after a restart, a write given up half way loses nothing, a song where an older version kept it; the screen reader's words |
| `test/view_shot.c` | the picture: plays a minute of music and writes the screen out along the way |
| `test/script_run.c` | the simulator scripts in `app/tests/` against a stand-in FM-1 |

The firmware itself is built with [fm1-base](https://github.com/charlesvestal/fm1-base) by the `fmloop-build`
workflow on GitHub: `sh build.sh host` runs the same scripts in fm1-base's own simulator, `sh build.sh package`
makes the `.fwsc` package.

## Layout

| File | What it is |
| --- | --- |
| `app/fl_engine.c` | the sound: voices, drums, the band's effects. Knows nothing of the FM-1 |
| `app/fl_music.c` | scales, chords, progressions, meters, beats, fills, bass lines |
| `app/fl_seq.c` | the clock, the loops, the sections, what every control does, the lights |
| `app/fl_view.c`, `app/fl_art.h` | the picture; the pixel art is made by `tools/gen_art.py` |
| `app/fl_ctl.def` | the control map |
| `app/app.c` | the only file that talks to fm1-base: keys in, sound out, the screen, the song in flash |
| `docs/DESIGN.md`, `docs/VIBE-PORT.md` | the design brief; how this goes back to the VIBE FM edition |

## Licence and thanks

MIT, see `LICENSE` at the top of this repository. Built on fm1-base by Charles Vestal (MPL-2.0) and the felucca
board support it uses. The sounds take their bearings from the Mega Man pocket operator and the Gamma mini synth;
no code or samples of either are used, and every sound is made by the firmware.

## Changes in 1.5 (the first playtest)

What Evan asked for after playing 1.4.1, and what came of it:

- **"Presetting the loop length in the global settings ... as an option."** LOOP on the setup page: AUTO (as
  before, REC closes it), 1, 2, 4, 8 or 16 bars, or PROGRESSION (as long as the chord progression). The first take
  closes by itself at that length; REC pressed sooner still closes it on the nearest bar. It is kept with the song.
- **"The black keys didn't repeat chord variants."** Eleven black keys, eleven changes, none twice: INV 1, INV 2
  (inversions), WIDE (spread over two octaves), FLIP, 7TH, SUS4, ADD9, FLAT, SUS2, 6TH, DIM. Held together they add
  up (INV 1 with 7TH: a seventh chord with its third in the bass). The screen names the chord with its bass note.
- **"Being able to scroll through the notes, change start, end, note, and delete."** The note editor: hold KEEP.
  KNOB 1 picks a note (it sounds, and is marked on its lane), KNOB 2 moves it, KNOB 3 makes it longer or shorter (on
  the drums: louder or softer), KNOB 4 changes its pitch (on the drums another drum, on the chords another chord).
  REC deletes it, REC held brings it back. KEEP or HOME: done.
- **"Every single one didn't have the same 4 parameters for the knobs."** Each sound now names its own four from
  twenty-nine jobs (see "The sounds and their knobs"); no sound has two knobs that do one thing.
- **"The lead and bass and drums could use a bit of work."** HERO starts each note with the console's duty sweep.
  New sounds after the Mega Drive (two operators, the modulator fed back into itself, as its YM2612 chip): FM BRASS
  and SEGA LEAD, SLAP and SEGA BASS, FM STAB, and the SEGA KIT, whose kick clicks and whose hats and crash ring like
  metal. Also SUPER (two detuned pulses), RUBBER (in place of ACID) and ZAP BASS. Drive, crush, tremolo and the echo
  work on every part now.
- **"Not sure what happens if there are 5, 6, 7 chords."** Six progressions of five to eight chords; with LOOP at
  PROGRESSION a loop is recorded as long as the progression (see "A long progression and the loop").
- **"Evolved as you kept playing ... each knob affects some part of them ... a little hat ... a touch bigger ...
  backgrounds that weren't just black."** The creatures are drawn a quarter larger, wear what their knobs do, glitter
  and then earn a hat as they are heard, and each section has a scene: night, dusk, the sea.

## Changes in 1.4.1 (the QA pass)

1.4's sounds and controls, unchanged; what a player could trip over is mended:

- The top notes stop when let go: LEAD or BASS in KEY F# three octaves up, or Cadd9 on CHORDS at the top, used to
  hang for good (and the song could not be saved while they sounded). Notes above the engine's top now sound an
  octave lower instead of all as a C.
- A first loop let go early and wiped before its bar line no longer stays half-closed.
- A loop closed by a tap of REC on the "one" plays its downbeat the first time round.
- The longest first loop (16 bars; 13 in 5/4) closes with REC's light off and KEEP working.
- Long notes stop with the song, and when their part sleeps or is wiped (at 40 BPM they rang for over a minute).
- Recording in a section that is the same as another leaves that other one alone.
- An overdub counted in from a stop does not play its first note twice; with SNAP a moved note is not silent.
- A note held from MIDI holds off the song's write (no holes in the sound); ALL NOTES OFF is obeyed.
- HOME held on the SETUP page only goes back (it used to start a NEW SONG there).

