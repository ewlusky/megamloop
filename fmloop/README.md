# FMLOOP

A chip band in a loop pedal, for the **FM-1**. Four parts (drums, bass, chords, lead), each one a pixel creature.
You play, press REC, and keep playing: the loop closes on the bar by itself, and you stack layers on top or just
noodle over it.

![FMLOOP's screen at six moments](docs/screens.png)

**Status: version 2.6.1: IMPROVISE plays only steps you played ("Changes in 2.6.1" at the end).** A part that
improvises on its loop (the DICE page) is meant to move only by steps the player played: every two notes in a row, two
that the player played in a row. Until 2.6 that was not quite so: over a progression the bass and the lead now and then
jumped to a note of the chord from a note it had never followed, a layer taken back was still listened to, and the
first note of a time round could come after a note it had never followed. On 96 made-up loops 6 steps in a hundred
were not the player's at IMPROVISE 6, and 20 at 10; none is now. At IMPROVISE 0 the loop is what it was, note for
note, the drums choose as they did, and nothing else has changed. A song kept with IMPROVISE up improvises anew.

**What 2.6 brought: four more drum kits ("Changes in 2.6").** After the thirteen come 808 KIT (the
rhythm box of early hip hop and electro), LATIN KIT (surdo, timbale, congas, clave, guiro, agogo), QUEST KIT (an
orchestra's percussion: timpani, field snare, triangle, anvil, tam-tam) and SID KIT (a home computer's one chip, with
a laser, a jump and a power-up). Each has sixteen drums and four knobs of its own, and all seventeen kits are as loud
as one another. Four of the eighteen bands bring them: MARCH the QUEST KIT, BOSSA the LATIN KIT, ONE DROP the 808 KIT,
THUNDER the SID KIT. No control has moved, your songs keep the kit they had, and the sound's code is 2.5.2's (on a
real FM-1 the band's worst block takes 45.8 % of the time a block has, with any of the new kits no more).

**What 2.5.2 brought: STOP is silence, whatever is locked ("Changes in 2.5.2").** With REPEAT, BOUNCE,
SCRATCH or FREEZE locked, the last moment of the band played on for good after STOP; a locked BUILD hissed by itself,
and a locked TAPE STOP kept the next PLAY silent. Such a lock now rests while the song stands and takes hold again
when there is music to hold. And a song that comes back (HOME held, or from the computer) leaves no effect sounding.
Nothing else has changed: the sound, the controls and the time it takes are 2.5.1's (on a real FM-1 the band's worst
block takes 46.3 % of the time a block has).

**What 2.5.1 brought: 2.5 in much less of the FM-1's time ("Changes in 2.5.1").** The code that makes
every sample now runs from RAM. On a real FM-1 the band's blocks take 2,079 µs where 2.5's took 3,558, and the
worst block 46.2 % of the time a block has, where it took 72.5 %: less than any version since 2.0. The sound is
2.5's, sample for sample, and no control has moved. One old fault is mended with it: with a computer on USB,
bringing the last song back stopped the FM-1 for five seconds (every version since 2.2).

**What 2.5 brought: a new room, a master that no longer lets the kick bend the band, and every sound, kit and
drum set to its level again ("Changes in 2.5").** The room is eight delay lines where there were
four: it answers every key alike, where the old one rang on a handful of notes. The music now ends in a limiter that
looks ahead, with the bass and the drums each saturated on their own, so a loud kick turns a held chord down for a
moment and no longer distorts it. Measured through both, the chord and lead sounds are within 0.1 dB of each other
over the twelve keys, the thirteen kits within 0.3 LU, and twelve drums that had been set too quiet (the tabla's
GONG by 8 dB) are where they were meant to be. No control has moved. Everything of 2.4 is here as it was: the Mega
Drive chip's SSG-EG envelopes and its LFO as two effects, with 2.3's loop layers that fade like tape, erase head and
PICK A BAND, and 2.2's new band on PLAY held, MIDI out over USB, a voice for the FM-1's own speaker, the song and the
arps as files on the computer. Built on fm1-base a62027d.

Every earlier version in brief, and each version's full changes, are at the end of this manual:
[Versions in brief](#versions-in-brief).

**On the VIBE FM:** FMLOOP 2.10.5, the same band with 2.5's sound, a TAPE that loops IN 1, INTENSITY (one control that
builds the band up from the kick alone), the rear jacks (the bass on a modular from CV and GATE OUT, CLK IN leading the
tempo) and a big picture that answers a click, with a button for a NEW BAND, is in [vibe/](vibe/README.md).

This is the rebuild of LOOPTRON's FM-1 edition (the folder `fm1/` beside this one). The design it was built to is
[docs/DESIGN.md](docs/DESIGN.md).

## The first minute

0. **PLAY** first, on a machine just switched on: the band plays at once (CHIP RUN on the drums, OCTAVES on the bass,
   the chords strummed over FORTRESS, Am G F G), and the keys play the LEAD over it. **REC** loops what you play over
   it. Each part's style goes with **ARP** held and **HOME** on that part; **HOME** held gives your last song back,
   or a new, silent one. **PLAY held** brings in another band at the next bar line, with a fill up to it (a beat, a
   bass line, a way for the chords to play, the progression and the kit that go with them: eighteen bands, each once
   before any comes again); **REC held** brings the one before back, and **SELECT** turned while PLAY is held picks
   one by name. Press **REC** first instead and nothing plays but the count and what you play, as below.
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
| SEL | DRUMS | white keys: sixteen drums; a black key held: the last drum rolls | CHIP KIT, MICRO KIT, SYNTH KIT, DUST KIT, SEGA KIT, TABLA KIT, METAL KIT; sampled: SONIC KIT, RAGE KIT, GUNSTAR KIT, SHINOBI KIT, NINJA KIT, MOTAVIA KIT; from 2.6: 808 KIT, LATIN KIT, QUEST KIT, SID KIT |
| ENV | BASS | notes, one at a time | TRI BASS, PULSE BASS, SUB, SAW BASS, RUBBER, FM BASS, OCTAVE, PLUCK, SLAP, SEGA BASS, ZAP BASS; Mega Drive FM: WILY BASS, VANIA PLUCK, X3 BASS, GUNSTAR BUZZ, MOTAVIA POP, THUNDER WAH, NINJA BASS, GOTHAM BASS, STREETS BASS, AQUATIC BASS, JOKER BASS, SHINOBI BASS, SPARK BASS, RISTAR BASS; 808 BOOM, REESE, SID BASS, DPCM BASS, WAVE BASS |
| LFO | CHORDS | white keys: the chords of the key; black keys: change the chord | SOFT PAD, PULSE PAD, E PIANO, ORGAN, GLASS, CHIP CHORD, STRINGS, PLUCKS, FM STAB; Mega Drive FM: STREETS PAD, SHINOBI KEYS, GOTHAM SWELL, CASINO ORGAN, VANIA HARP, SPARK PAD, WING STRINGS, RISTAR KEYS, THUNDER BELL, WABI KOTO |
| EDIT | LEAD | notes, one at a time, with a vibrato that waits and a slide of your choice | HERO, SWEEP, SQUARE, BLEND, TRIANGLE, FOUR BIT, ARPY, ECHOES, SAWTOOTH, BELL, WHISTLE, ZAPPER, FM BRASS, SEGA LEAD, SUPER; Mega Drive FM: GOTHAM LEAD, MOTAVIA HORN, NINJA BRASS, VANIA FLUTE, RISTAR LEAD, SONIC LEAD, STREETS LEAD, THUNDER LEAD, GUNSTAR WAH, SHINOBI LEAD |

A part's button chooses it; pressed when it is already chosen, it mutes or unmutes the part; held, it wipes the
part's loop (REC held brings it back).

**The lead sings like the PO-128's.** HERO is a plain 25 % pulse, as the PO-128 Mega Man's lead is (we measured it):
hold a note and it stays dead straight for about half a second, then a wide vibrato comes in, about half a semitone
either way at nearly six times a second. KNOB 1, VIB WAIT, is how long the vibrato waits (left: at once); KNOB 2,
VIBRATO, how deep it is (past halfway a tremolo joins it); KNOB 3, SLIDE, how one note goes to the next; KNOB 4,
WIDTH, the pulse. The slides, from the left:

| SLIDE | What a note does |
| --- | --- |
| OFF | starts on its own pitch |
| SCOOP | scoops up from two semitones below, every note |
| LEGATO | slides from the last note only when you play legato (the next key down before the last is up), on the same voice; HERO starts here |
| STEPS | the same, in half steps, as old game music does it |
| FALL | falls away when let go |
| ALWAYS | slides from the last note every time, if it was played in the last second and a half |

How quick a slide is depends on the sound (GLIDE, where a sound has it). Several of the Mega Drive leads and basses
have SLIDE too.

**Every sound has four knobs of its own.** The screen names them above the knobs, and they change with the sound:
HERO has WIDTH, VIBRATO, GLIDE and ECHO; FM BRASS has FM, FEEDBACK, VIBRATO and GLIDE; ARPY has ARP (a chip
arpeggio on each note: octave, fifth, major, minor and more, named on the screen), SPEED, WIDTH and ECHO. No sound
has two knobs that do one thing. **A sound keeps its knobs:** turn to another sound and back, and it is as you left
it; the song keeps every sound's knobs, too. A new start has every sound as it was made. The FM sounds (FM BRASS, SEGA
LEAD, SLAP, SEGA BASS, FM STAB and the SEGA KIT) are two operators with the modulator fed back into itself, as the
Mega Drive's chip makes them: FEEDBACK turns them from smooth to buzzing and brassy.

**The Mega Drive sounds** (the ten at the end of each list but the drums') are four operators, as the Mega Drive's
YM2612 makes them: its eight algorithms, its envelopes counted in its own steps, its detune, its feedback on the first
operator. Each one is a patch from a real game, taken from the Liven Mega Synthesis banks and picked out of 2,454 by
rendering every one and choosing the ones that sound most unlike each other: WILY BASS from Mega Man: The Wily Wars,
VANIA from Castlevania: Bloodlines, X3 from Mega Man X3, GUNSTAR from Gunstar Heroes, MOTAVIA from Phantasy Star IV,
THUNDER from Thunder Force IV, NINJA and SHINOBI from The Revenge of Shinobi, GOTHAM from Batman, STREETS from Streets
of Rage 2, AQUATIC and SONIC from Sonic the Hedgehog 2, CASINO, SPARK, WING, RISTAR and WABI from other Mega Drive
games. Their BRIGHT knob turns the operators that bend the sound up or down, FEEDBACK the first operator's own.
`tools/megasyn.py` reads the banks and writes them in.

### The sounds and their knobs

| Part | Sound | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
| --- | --- | --- | --- | --- | --- |
| drums | CHIP KIT | TONE | LENGTH | PITCH | PUNCH |
| drums | MICRO KIT | BITS | LENGTH | PITCH | PUNCH |
| drums | SYNTH KIT | TONE | SNAP | DRIVE | PUNCH |
| drums | DUST KIT | BITS | LENGTH | TONE | PUNCH |
| drums | SEGA KIT | TONE | LENGTH | PITCH | CRUNCH |
| drums | TABLA KIT | PITCH | LENGTH | SNAP | TONE |
| drums | METAL KIT | TONE | LENGTH | CRUNCH | DRIVE |
| drums | SONIC KIT | PITCH | TONE | PUNCH | CRUNCH |
| drums | RAGE KIT | PITCH | PUNCH | DRIVE | TONE |
| drums | GUNSTAR KIT | PITCH | CRUNCH | PUNCH | TONE |
| drums | SHINOBI KIT | PITCH | TONE | DRIVE | PUNCH |
| drums | NINJA KIT | TONE | PITCH | CRUNCH | DRIVE |
| drums | MOTAVIA KIT | PITCH | DRIVE | TONE | CRUNCH |
| drums | 808 KIT | LENGTH | TONE | PITCH | DRIVE |
| drums | LATIN KIT | PITCH | LENGTH | SNAP | TONE |
| drums | QUEST KIT | TONE | LENGTH | PITCH | PUNCH |
| drums | SID KIT | PITCH | LENGTH | BITS | CRUNCH |
| bass | TRI BASS | PUNCH | GLIDE | DRIVE | BITS |
| bass | PULSE BASS | WIDTH | LENGTH | PWM | DRIVE |
| bass | SUB | BLEND | PUNCH | SLIDE | DRIVE |
| bass | SAW BASS | CUTOFF | BITE | PUNCH | DRIVE |
| bass | RUBBER | CUTOFF | BITE | LENGTH | PUNCH |
| bass | FM BASS | FM | LENGTH | PLUCK | DRIVE |
| bass | OCTAVE | BLEND | WIDTH | LENGTH | SLIDE |
| bass | PLUCK | CUTOFF | BITE | LENGTH | DRIVE |
| bass | SLAP | FM | FEEDBACK | LENGTH | PUNCH |
| bass | SEGA BASS | HARMONIC | FEEDBACK | LENGTH | DRIVE |
| bass | ZAP BASS | PUNCH | WIDTH | LENGTH | DRIVE |
| bass | WILY BASS | BRIGHT | PLUCK | SLIDE | GRIT |
| bass | VANIA PLUCK | LENGTH | BRIGHT | TIMBRE | VARY |
| bass | X3 BASS | BRIGHT | FEEDBACK | LENGTH | PLUCK |
| bass | GUNSTAR BUZZ | FEEDBACK | BRIGHT | PLUCK | GRIT |
| bass | MOTAVIA POP | BRIGHT | LENGTH | FEEDBACK | PLUCK |
| bass | THUNDER WAH | BRIGHT | CHIP LFO | PLUCK | DRIVE |
| bass | NINJA BASS | BRIGHT | FEEDBACK | PUNCH | TIMBRE |
| bass | GOTHAM BASS | BRIGHT | CHIP LFO | LENGTH | PUNCH |
| bass | STREETS BASS | BRIGHT | PUNCH | LENGTH | GRIT |
| bass | AQUATIC BASS | BRIGHT | LENGTH | WEIGHT | CHIP LFO |
| bass | JOKER BASS | BRIGHT | CHIP LFO | PLUCK | GRIT |
| bass | SHINOBI BASS | BRIGHT | PLUCK | TIMBRE | PUNCH |
| bass | SPARK BASS | BRIGHT | LENGTH | PLUCK | CHIP LFO |
| bass | RISTAR BASS | BRIGHT | PLUCK | GRIT | VARY |
| bass | 808 BOOM | SWEEP | LENGTH | DRIVE | SLIDE |
| bass | REESE | DETUNE | CUTOFF | RESO | DRIVE |
| bass | SID BASS | PWM | CUTOFF | RESO | BITE |
| bass | DPCM BASS | RATE | LENGTH | PUNCH | DRIVE |
| bass | WAVE BASS | SHAPE | LENGTH | PUNCH | VARY |
| chords | SOFT PAD | CUTOFF | ATTACK | MOTION | BREATH |
| chords | PULSE PAD | PWM | CUTOFF | MOTION | ATTACK |
| chords | E PIANO | FM | LENGTH | TREMOLO | PLUCK |
| chords | ORGAN | BLEND | MOTION | DRIVE | CHIP LFO |
| chords | GLASS | FM | HARMONIC | LENGTH | PLUCK |
| chords | CHIP CHORD | WIDTH | LENGTH | BITS | ATTACK |
| chords | STRINGS | ATTACK | CUTOFF | MOTION | CHIP LFO |
| chords | PLUCKS | CUTOFF | BITE | LENGTH | RESO |
| chords | FM STAB | FM | FEEDBACK | LENGTH | PLUCK |
| chords | STREETS PAD | BRIGHT | PLUCK | MOTION | FAT |
| chords | SHINOBI KEYS | BRIGHT | PLUCK | GRIT | CHIP LFO |
| chords | GOTHAM SWELL | LENGTH | BRIGHT | FAT | CHIP LFO |
| chords | CASINO ORGAN | BRIGHT | MOTION | DRIVE | TIMBRE |
| chords | VANIA HARP | LENGTH | FAT | GRIT | ATTACK |
| chords | SPARK PAD | BRIGHT | FAT | MOTION | PLUCK |
| chords | WING STRINGS | BRIGHT | FAT | CHIP LFO | ATTACK |
| chords | RISTAR KEYS | BRIGHT | GRIT | LENGTH | TIMBRE |
| chords | THUNDER BELL | LENGTH | BRIGHT | GRIT | MOTION |
| chords | WABI KOTO | BRIGHT | PLUCK | VARY | FAT |
| lead | HERO | VIB WAIT | VIBRATO | SLIDE | WIDTH |
| lead | SWEEP | PWM | VIBRATO | VIB WAIT | PUNCH |
| lead | SQUARE | WIDTH | VIBRATO | GLIDE | BITS |
| lead | BLEND | BLEND | VIBRATO | SLIDE | PUNCH |
| lead | TRIANGLE | VIBRATO | GLIDE | ATTACK | PUNCH |
| lead | FOUR BIT | BITS | VIBRATO | SWEEP | ARP |
| lead | ARPY | ARP | SPEED | WIDTH | LENGTH |
| lead | ECHOES | WIDTH | RELEASE | VIBRATO | SLIDE |
| lead | SAWTOOTH | CUTOFF | RESO | GLIDE | BITE |
| lead | BELL | FM | HARMONIC | RELEASE | PLUCK |
| lead | WHISTLE | VIBRATO | ATTACK | BREATH | BLEND |
| lead | ZAPPER | SWEEP | WIDTH | LENGTH | BITS |
| lead | FM BRASS | FM | FEEDBACK | VIBRATO | GLIDE |
| lead | SEGA LEAD | FEEDBACK | FM | VIBRATO | PLUCK |
| lead | SUPER | DETUNE | WIDTH | GLIDE | CHIP LFO |
| lead | GOTHAM LEAD | BRIGHT | CHIP LFO | SLIDE | PLUCK |
| lead | MOTAVIA HORN | BRIGHT | VIBRATO | ATTACK | FAT |
| lead | NINJA BRASS | BRIGHT | VIB WAIT | GLIDE | ATTACK |
| lead | VANIA FLUTE | VIBRATO | SLIDE | ATTACK | BREATH |
| lead | RISTAR LEAD | BRIGHT | VIBRATO | SLIDE | TIMBRE |
| lead | SONIC LEAD | BRIGHT | VIBRATO | PLUCK | FAT |
| lead | STREETS LEAD | VIBRATO | BRIGHT | GLIDE | DRIVE |
| lead | THUNDER LEAD | BRIGHT | TIMBRE | VIB WAIT | GRIT |
| lead | GUNSTAR WAH | SLIDE | BRIGHT | CHIP LFO | PLUCK |
| lead | SHINOBI LEAD | BRIGHT | VIBRATO | PLUCK | GRIT |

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
| VIBRATO | the late vibrato: deeper as it turns, past halfway a tremolo joins in, at the end a wide, fast warble |
| VIB WAIT | how long before the vibrato arrives |
| TREMOLO | the level wobbling, late as the vibrato |
| GLIDE | how slowly a note slides to the next |
| DRIVE | clean to growling |
| MOTION | still to swirling, at the end a spinning speaker |
| SWEEP | each note starts below or above and drops into place |
| ARP | a chip arpeggio on each note: off, octave, fifth, major, minor, power, sus, trill |
| SPEED | the arpeggio's speed |
| PWM | the pulse's width swaying |
| BITS | fewer bits: grittier |
| TONE | dark to bright |
| PITCH | the kit tuned down or up |
| SNAP | the drums' rattle against their tone |
| SLIDE | how a note slides: off, a scoop up into every note, a slide only when notes overlap, the same in half steps, a fall when let go, or a slide into every note |
| BRIGHT | the operators that bend the sound: softer to brighter |
| PUNCH | the attack: each note starts with a snap of pitch and level, from soft to a kick-drum thump (drums: the hits stand out of the ring) |
| PLUCK | how the FM's brightness moves: held steady, as made, then snapping shut after each attack (a sound already held: as made at the left) |
| FAT | the operators pulled apart in pitch: pure, as made, then wide and beating like a chorus (a sound already pure: as made at the left) |
| CHIP LFO | the chip's own LFO, as the Mega Drive's: a vibrato that grows, then a wobbling tone, then a fast growl |
| GRIT | the Mega Drive's DAC: clean as a later model, the first model's crunch on quiet notes, then fewer bits |
| TIMBRE | the bending operator's multiple, a whole step at a time: hollow, as made, then bell and metal |
| WEIGHT | a sine under the note: light to heavy, at the end an octave down |
| CRUNCH | the kit through an old sampler: its rate and its bits come down |
| BREATH | air in the tone, as a flute's or a bow's: a breath, a chiff at each start, at the end mostly wind |
| VARY | each note a little different, as played by hand: its pitch, brightness, level and length roll each time |
| SHAPE | the wave channel's shape, 32 steps of 4 bits: saw, square, sine, triangle, hump, hollow, octave, buzz |
| RATE | the NES delta channel's rate: its fastest, smooth, down to its slowest, a gritty slur |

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
| SLIDE | how a note slides: off, a scoop up into every note, a slide only when notes overlap, the same in half steps, a fall when let go, or a slide into every note |
| BRIGHT | the operators that bend the sound: softer to brighter |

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

**Every sound is its own creature.** A part's first sound is the creature as drawn; each of the others has its own
colour, something on its head (an antenna, a crest, a sprout, a unicorn's horn, a bow, a propeller, a halo) and
something on its face (rosy cheeks, dark glasses, a moustache), so that no two sounds of a part look alike.

**The hat party.** When all four creatures wear their hats, the sky turns disco, a mirror ball comes down, confetti
falls, the four dance on the beat and a fanfare runs up the chord. It comes again only after one of them has lost
its hat. HAT PARTY on the setup page switches it off.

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
- **FADE** (the setup page, 2.3): with it on, each new layer (REC going round again, KEEP) pushes every older layer of
  that loop back a step, as a tape loop's older passes sink under each new one. FADE 1 takes a tenth of their level
  each time, 5 half, 10 all of it (the new layer takes the old ones' place). Nothing is written over: REC held, taking
  the newest layer back, brings the older ones up again, and FADE OFF brings every layer back as it was played. A
  layer made while FADE was OFF pushes nothing. A layer pushed under -40 dB is no longer played, and it goes for good
  as the next layer begins (unless taking the newest back would bring it up again). The lanes draw a layer a step
  back darker, one far back (a quarter of its level or less) dim, and one that is gone not at all.
- **The erase head** (2.3): hold FX and press REC. For as long as REC is down (FX may be let go once it is), the
  chosen part's notes go as the playhead passes them, as a tape loop's erase head takes what runs under it; the screen
  says ERASING and REC flickers. While recording, what you play meanwhile stays, as a looper's REPLACE: the head takes
  the old notes, not the new. Afterwards REC held brings back what it took (ERASED NOTES BACK), and REC held again
  takes back the layer played over them. The next layer begun lets what the head took go for good, and so does a
  wipe: the loop it brings back is the loop without it.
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

### KEYS = CHORD: the black keys are moves

With KEYS on CHORD (the setup page), the white keys of BASS and LEAD play the key's scale bent to the chord that
sounds: under a borrowed chord (Bb in C, say) the white key that would clash plays the chord's note instead. The
black keys stop being notes and become **moves** for the white keys you play while you hold them. Moves of different
kinds held together add up: a harmony (3RD, 6TH, OCTAVE), a touch (GRACE, SLIDE, FALL), a figure (HOP, TRILL, PEDAL),
ECHO and FLAT. Of one kind, the one furthest left plays (3RD and OCTAVE together: the 3RD). Tap one twice and it
stays on (HOME lets every move go). The loop keeps each note's moves.

| Black key (from the left) | Move | What it does |
| --- | --- | --- |
| 1 | GRACE | a quick note under it first |
| 2 | SLIDE | slides in from the last note |
| 3 | 3RD | a third above with it (the scale's) |
| 4 | 6TH | a sixth above with it |
| 5 | OCTAVE | an octave above with it |
| 6 | HOP | hops an octave each eighth |
| 7 | TRILL | trills with the note above |
| 8 | FALL | falls away when let go |
| 9 | ECHO | three echoes behind it |
| 10 | PEDAL | taps the key's note under it |
| 11 | FLAT | a half step down |

With the lead's style on, FLAT, 3RD, 6TH, OCTAVE and HOP change what the arpeggio plays (HOP on one held key: the
arpeggio hops octaves on that note instead of filling in the chord).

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
| Walks: eight chords, a new way each time round | WANDER (keeps mostly to the key), WANDER FAR (takes the film-score turns: C to Ab, C to E, C to Eb). See "The DICE page" |
| After the walks: the Mega Man devices | MINOR FOUR (Cadd9, Fm6/C: the minor four over a C that stays), PEDAL RISE (D/C, E/C, F/C, Gsus4/C: the chords climb, the floor holds), SLASH WALK (6: C/E, Bb/D, Am/C, Ab/C, Bb, C: the bass walks down), GRAVITY (8: Am, F, Am, F, F, G, Am, Am) |

**A long progression and the loop.** A progression of five, six or seven bars goes round in five, six or seven bars,
and the band follows it. A loop you record closes on the bar line as always, so a two-bar drum loop simply goes round
under it. To record a loop as long as the progression (a bass line that follows all seven chords), set **LOOP** on
the setup page to **PROGRESSION**: the first take then closes by itself after the whole progression.

Chords you play by hand and a chords loop you recorded sound together with the progression. The chord that began
last is the one written on the screen, and the one the bass line and the key lights follow.

The progressions are written from the first note of the major scale, so a minor one starts on its sixth step: with
KEY C and SCALE MAJOR, SAD FOUR is in A minor. HIDEOUT starts on the second step, which makes it Dorian: KEY Eb gives
F Dorian. Two of its chords have a sixth on top (Eb6, Abmaj13): the 6TH black key makes those by hand.

### The band and the styles (ARP)

**ARP** steps the chosen part through the ways it can play by itself. **ARP held** opens the style page: SELECT
picks a style without tapping round, the four knobs set that style's own values, and HOME (ARP still held) turns the
style off and puts its values back as they came. Let ARP go and the page closes. Each style keeps its own values,
and the song keeps them.

| Part | Styles |
| --- | --- |
| DRUMS | FOUR FLOOR, BACKBEAT, BOOM BAP, BREAK, HALF TIME, CHIP RUN, SHUFFLE, TRIBAL, DISCO, RUSH, GALLOP, NEW JACK, MARCH, TAIKO, BOSS FIGHT, BOSSA, ONE DROP, THUNDER. Each turns into every fourth bar its own way (claps, toms, a snare run, a kick pickup) and lands on a crash, an open hat or nothing |
| BASS | ROOTS, EIGHTHS, OCTAVES, OFFBEAT, WALK, PUSH, GALLOP, CHIP ARP, CLIMB, PEDAL (the key's note whatever the chord), APPROACH (roots, and the half step under the next root before each change); all follow the chord sounding |
| CHORDS | BLOCK, STRUM, PICK, STAB, ARP, CHIP, SHAPES, EUCLID, PATTERN: how every chord is played, by hand, by a chords loop or by the progression; then the arps you kept (U1 to U8) |
| LEAD | OFF, ARP, CHIP, TWINKLE, SHAPES, EUCLID, PATTERN: the lead's own arpeggiator; then the arps you kept |

**NEW BAND (PLAY held).** Hold PLAY for 0.8 s and a whole new band comes in at the next bar line, with a fill up to
it when the drums play: a beat, a bass line and a way for the chords to play, with the progression and the kit that
go with them. There are eighteen, dealt as a deck is (each once before any comes again, never the one that plays),
and the screen names the band, then its kit and progression ("NEW BAND: DISCO", "SONIC KIT, LUCKY"). A part with a
loop of its own goes on playing it and the band does not double it: a drum loop keeps the beat it had (the new kit
plays it), a bass loop the line, a chords loop its chords (no progression over them; the new way of playing plays
them). The sounds of the bass, the chords and the lead, the key, the tempo, the lead's style and INTENSITY stay as
they are. **REC held** then brings back the band there was before, kit and all (again: the new one), or, before the
bar line, keeps the new one from coming ("THE BAND STAYS"); once a layer is recorded or a loop wiped, REC held is
about that again. Stopped (or counting in before a recording), PLAY held brings it in at once. Since a hold is
PLAY's second job, a tap of PLAY now stops the song as PLAY comes up; it still starts it as PLAY goes down.

**PICK A BAND (2.3): SELECT turned while PLAY is held.** Each click goes on (or back) to the next band in the table's
order, from the one that waits or plays, round from THUNDER to CASTLE, and the screen names it ("NEW BAND: BOSSA").
The one you stop on comes in as a new one does: at the next bar line, with a fill up to it. Turned back onto the band
that plays, nothing waits ("THE BAND STAYS"). Letting PLAY go then does not stop the song, and no new band is dealt;
held long enough for a NEW BAND first, SELECT goes on from the one dealt. REC held works as after NEW.

| Band | Beat | Bass | Chords | Progression | Kit |
| --- | --- | --- | --- | --- | --- |
| CASTLE (the first PLAY's) | CHIP RUN | OCTAVES | STRUM, FOLK | FORTRESS | CHIP KIT |
| HOUSE | FOUR FLOOR | OFFBEAT | STAB, OFFBEAT | DORIAN VAMP | SYNTH KIT |
| DISCO | DISCO | OCTAVES | STRUM, FUNK | LUCKY | SONIC KIT |
| ROCK | BACKBEAT | EIGHTHS | STRUM, EIGHTHS | ROCK STEPS | GUNSTAR KIT |
| BOOM BAP | BOOM BAP | PUSH | STAB, COMP | TWO FIVE | DUST KIT |
| BREAKS | BREAK | APPROACH | ARP, UP | SAD FOUR | MOTAVIA KIT |
| HALF TIME | HALF TIME | ROOTS | BLOCK | DRIFT | MICRO KIT |
| SHUFFLE | SHUFFLE | WALK | STRUM, CHUCK | TWELVE BAR | SEGA KIT |
| TRIBAL | TRIBAL | PEDAL | EUCLID | ANDALUSIA | TABLA KIT |
| RUSH | RUSH | EIGHTHS | ARP, UP DOWN | BLUE BOMBER | MOTAVIA KIT |
| GALLOP | GALLOP | GALLOP | STAB, GALLOP | CREEPER | METAL KIT |
| NEW JACK | NEW JACK | PUSH | STAB, POP | RIGHT PLACE | RAGE KIT |
| MARCH | MARCH | ROOTS | STAB, QUARTERS | VICTORY | QUEST KIT |
| TAIKO | TAIKO | PEDAL | SHAPES | STARSHIP | SHINOBI KIT |
| BOSS FIGHT | BOSS FIGHT | GALLOP | CHIP, UP | BOSS FIGHT | NINJA KIT |
| BOSSA | BOSSA | PUSH | PICK, TRAVIS | CIRCLE | LATIN KIT |
| ONE DROP | ONE DROP | CLIMB | STAB, OFFBEAT | MINOR FOUR | 808 KIT |
| THUNDER | THUNDER | CHIP ARP | PATTERN | DESCENT | SID KIT |

**The chords.** BLOCK is the chord as it comes, all notes at once, held. The others:

- **STRUM**: strokes, as a guitarist's right hand makes them. K1 RHYTHM picks the strokes in a bar, K2 STROKE the
  time from one string to the next (TOGETHER to 23 ms; 9 ms as it comes), K3 FEEL where the strokes fall, K4 DICE.
- **STAB**: the same engine, all strings together, in the PUSH rhythm: the chord hit on the off-beats.
- **PICK**: one string at a time, TRAVIS as it comes: the thumb alternates two bass notes under the fingers.
- **ARP**: the arpeggiator, up the chord in sixteenths over two octaves as it comes. K1 ORDER, K2 RATE, K3 RANGE
  (1 to 4 octaves), K4 DICE. A new chord starts it from the bottom again.
- **CHIP**: one voice that changes its note with every frame of an old console, 60 times a second (or 30): the
  chord as a buzz, as in Mega Man.
- **SHAPES** (chords and lead): a figure that knows where it is in its phrase of 1, 2 or 4 bars (K3 LENGTH), so it
  builds, waits and resolves. K1 SHAPE, K2 RATE, K4 DICE. The figures are below.
- **EUCLID**: K1 HITS spread as evenly as they go over K2 STEPS (2 to 16, the bar or not: 3 of 8 is the tresillo,
  5 of 8 the cinquillo), turned round by K3 TURN, at K4 RATE; each hit is the next note up.
- **PATTERN**: a run of K1 LENGTH steps (2 to 16) rolled by the dice, the lowest note twice as likely (the MiniFreak's
  rule), kept as places in the chord so the figure keeps its shape when the chord changes. Another LENGTH or another
  ROLL, another run. K2 RATE, K3 RANGE, K4 SPICE (rests, octave jumps, longer or shorter notes).

| Shape | The figure |
| --- | --- |
| SHOUT | the first half climbs through the upper notes, the second falls through the lower ones |
| HOP | one note (the fifth) again and again, and a melody an octave up between |
| BUILD | four rising, each time from one note higher; the last quarter of the phrase twice as fast |
| ARROW, ARROW 2 | up, down, up a little less, down a little less; ARROW ends on the third (it settles), ARROW 2 on the second (it stays open) |
| WAIT | the root all phrase long; only the last two steps move |
| BUMP | the root, then a run that comes sooner each quarter of the phrase |
| HORROR | the fifth and the half step above it, again and again; the last two steps resolve |
| PRELUDE | the bass, then three upper notes rising, those three again (1 3 5 8 10 5 8 10) |
| PEDAL | the lowest note between each of the others |
| SEQUENCE | a falling cell of four, each beat from one note lower (the Baroque sequence) |

**The FEEL and ECHO rows.** With ARP held, PRESETS turns from the style's own four knobs to two rows every arpeggio
style of the part shares (a kept arp, U1 to U8, has its own). FEEL: K1 GATE (how long each note), K2 SWING, K3 MUTATE
(once round, each step may move a fifth up, a fourth down, an octave, or swap with a neighbour, by the MiniFreak's
odds, and the moves build up so the figure drifts; it comes back as it was each RETURN of the DICE page), K4 ACCENT.
ECHO: the echo voice of the NES games (measured over 156 tracks of Mega Man 1 to 3, Castlevania, Ninja Gaiden and
others: a quieter copy of each note half a step to three steps later, at about 0.64 of its level): K1 DELAY (OFF as
it comes), K2 LEVEL, K3 PITCH, K4 REPEATS. HOME on a row puts that row back as it came.

**LATCH.** Tap ARP while you hold the lead's keys and they keep playing after you let go; new keys replace them. A
drum fill doubles the arpeggios' rate for its bar, so one tap builds the whole band into the next section.

| Rhythm | Strokes in a bar (D down, U up, d u soft, x a muted scratch, - the strings damped) |
| --- | --- |
| ONCE, HALVES, QUARTERS, EIGHTHS | `D...............` `D.......D.......` `D...d...D...d...` `D.u.D.u.D.u.D.u.` |
| FOLK (as it comes), POP | `D...D.U...U.D.U.` `D..U.UD.D..U.UD.` |
| FUNK, CHUCK | `D.xU.UxUD.xU.Ux.` `D...x...D...x...` |
| PUSH, COMP, OFFBEAT, GALLOP | `D..D..D.D..D..D.` `D-....D-........` `..U-..U-..U-..U-` `D.DDD.DDD.DDD.DD` |

| Feel | Where the strokes fall |
| --- | --- |
| STRAIGHT | on the grid |
| HUMAN (as it comes) | a few ms either way, and centred: the stroke starts early, so its middle string is on the beat |
| BEHIND · AHEAD | late, laid back · early, pushing |
| SWING · SHUFFLE | the off-beat sixteenths late, 60 % · 67 % |

| Order | The notes |
| --- | --- |
| UP, DOWN, UP DOWN, DOWN UP | the chord's notes low to high, high to low, or both ways without playing the turn twice |
| INWARD, OUTWARD | from the outside in, from the middle out |
| THUMB, PINKY | the lowest (or highest) note between every other note |
| ALBERTI, STAIRS | low, high, middle, high; two up and one back |
| TRAVIS | the thumb's two bass notes alternating under the fingers' notes |
| RANDOM | any of the chord's notes, at random (the same in every pass of a variation, as DICE plays) |
| WALK | from the note before: the next one half the time, the same one or the one before a quarter each (the MiniFreak's) |

RATE is 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, or CHIP 30 and CHIP 60 (a console's frames). The arpeggio plays the
chord's notes above its bass (the bass line has the bass); THUMB and TRAVIS take the bass too.

**DICE** (K4, 0 to 10) lets each style vary itself: strokes or notes left out or added, a note played harder or
softer, an octave up, now and then twice in one step. A new variation comes every two bars, and the DICE page's
ROLL, HOLD and RETURN say which (the same ROLL plays the same again; every RETURN-th time it plays as set). 0: as set.

**The lead.** With a style on (ARP, CHIP or TWINKLE), the keys you hold are arpeggiated: one key, that note and the
chord's notes above it, an octave's worth; two or more keys, those notes. A lead loop is kept as you played it and
its notes are arpeggiated each time round. With no keys and no lead loop, while the song plays, the lead
arpeggiates the chord by itself.

**Your own arps (U1 to U8).** When an arp sounds right, hold **ARP** and tap **SAVE**: the screen says KEPT IN U1.
What is kept is the arp as it plays at that moment: its style and four values, its FEEL and ECHO rows, PATTERN's run
(the very notes, whatever ROLL says later) and the figure MUTATE has drifted to. The slots come after the machine's
styles when you turn SELECT with ARP held, on the chords and on the lead alike (a strum is offered only to the
chords). SAVE while a part plays a slot keeps over that slot; otherwise the first free one, and with all eight full,
round from U1. The eight belong to the FM-1, kept in the flash for every song; a song that picks one keeps its own
copy, so changing the slot later does not change the song. The copy plays with its own FEEL and ECHO rows and its own
figure, in every section that picks it; the part's other styles keep theirs, and play no kept figure.

**How a strum is made, and how it was checked.** The numbers come from Evan's own guitar loops, measured onset by
onset (the low strings' band against the high strings'): a strummed chord rises in 52 to 62 ms, a downstroke reaches
the high strings 30 to 55 ms after the low ones (about 9 ms a string), downstrokes outnumber upstrokes about five to
one, and the strokes start 20 to 40 ms before the grid so that they sound on the beat. The same meter on FMLOOP's
STRUM (FOLK, 9 ms, HUMAN, at 120, VANIA HARP and WABI KOTO): rises of 61 and 55 ms, downstrokes 46 and 48 ms from low
to high, downstrokes seven to one, and the strokes 16 to 21 ms ahead of the grid. BLOCK, through the same meter:
14 ms and no lag. On a real FM-1 (1.8, its USB output, the same STRUM on VANIA HARP over a one-bar chords loop):
42 strokes in 12 seconds, rises of 63 ms (half of them 54 to 79 ms), 32 downstrokes to 4 upstrokes, and 29 ms from
the low strings to the high ones.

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
- **A chain**, as a Pocket Operator chains its patterns: hold SEQ and tap two or more sections in the order they
  should play, repeats and all (A A B A, or A B B C): let SEQ go and the song plays them in that order, round and
  round. Each place plays its section once round (its longest loop or its progression, two bars when there is
  neither), then the next comes in on the bar line, with a fill when the drums play; the same section twice just
  plays on. The screen's top line shows where the chain is and the two places after it (`ABA 1/4`). PLAY starts it
  from its first place; a tap of SEQ lets it go and the song stays where it is; a new chain replaces it. The song
  keeps its chain.

**A section starts out the same as the one you came to it from.** Go to B for the first time and nothing drops out:
B plays A's loops, and the screen says `B=A`. The first thing you change in B (a note recorded, a loop wiped, another
beat, another progression, a part put to sleep) makes B its own: from then on A and B go their own ways, and B's
letter stands on white. So the way to a chorus is: build the verse, tap SEQ, and change what should be different.

**The fill** takes the kit for the rest of the bar, whatever beat or drum loop was playing, gets louder as it goes
and ends in a crash on the "one". There are seven, played in turn: a snare roll, down the toms, stops, LIFT (the hats open up), GAP (the drums drop out
and come back in on a kick pickup), CLAPS and HITS (stabs with the crash while the band plays on), in the beat's
own swing. A fill asked for late in the bar is short.

**Recording goes with you.** With REC on, a change of section ends what was being recorded at the bar line (a first
take becomes a loop there), and REC stays on for the same part in the new section.

**SEQ and HOME held two seconds**: only the section you are in keeps its loops; the other two are the same as it
again. That is how B and C are started afresh from a verse that has grown. The same hold once more gives the other
two theirs back, as long as nothing has been changed in them since. HOME held alone is still a new song, in
section A.

**INTENSITY: SEQ held, turn SELECT** (2.1; the VIBE FM edition's since its 2.6.0). The band from the kick alone up to
all of it, a layer a click: KICK; SNARE (the snare, the clap and the rim come in); HATS (the hats and the shaker);
BASS (the bass, on the beat only); BASSLINE (all of the bass line); CHORDS; LEAD; and ALL, which adds the toms, the
open hat, the crash, the percussion and the soft hits. Turn it down to drop the band out under a riff, and back up
for the chorus. It thins only what the loops and the band play: the keys you play always sound, and so do a fill or
a roll you ask for, and a chord the chords no longer play still leads the bass and the lead (as a sleeping part's
does). The level shows on the screen for a moment as it changes, and while the band is thinned it stays in gold at
the stage's top left; the parts it has taken out wait with their eyes shut, their names and lanes dim. Letting SEQ
go after a turn is not a tap, so the section stays. It belongs to the moment, not to the song: it is not kept, and
the FM-1 starts at ALL. An expression pedal on MIDI does the same (see "MIDI").

## Effects

Hold **FX**: the sixteen white keys are sixteen effect keys. A key's effect is on the whole band for as long as the
key is down. Once a key is down you can let FX go.

**While an effect key is down, the knobs are that effect's own:**

- **KNOB 1, 2 and 3** are its three values. The screen names them and shows where each stands.
- **KNOB 4 is the lock.** A twist to the right, and the effect stays on when you let the key go: it is listed in
  red on the screen and its key glows. Press the key again and twist to the left, and it is free. While the song
  stands, a locked effect that holds the music still (REPEAT, BOUNCE, SCRATCH, FREEZE, TAPE STOP) or that sounds by
  itself (BUILD) rests: STOP is silence. PLAY begins with music, and the lock takes hold again at the first bar line
  with two beats of music before it. A finger on the key is the effect at any time. (From 2.5.2.)
- **SELECT** puts another effect on the key, round a pool of twenty-four (on the FM-1, from 2.4, twenty-six: SSG-EG
  and BAND LFO join it). You hear it at once, so you can choose by ear.
- **HOME** gives the key back the effect and the values it came with.

With no key down, **HOME** lets every lock go at once, and with FX held the four knobs are the four parts' levels.
FX and HOME held two seconds puts all sixteen keys back as they came (your loops are left alone).

Which effect a key holds and how you set it is kept with the song. Locks are not: a song starts clean.

The keys as they come, from the left: REPEAT 4, REPEAT 8, REPEAT 16, BOUNCE, HALF, SCRATCH, REVERSE, TAPE STOP,
LOW PASS, HIGH PASS, CRUSH, GATE, PUMP, ECHO, BUILD, SOLO. The three REPEAT keys are one effect set three ways, and
two keys may hold the same effect with different settings: the key pressed last gives it its values. DOUBLE, SHUFFLE,
FREEZE, SWEEP, DRIVE, WASH, ROBOT, WOBBLE, FLANGE and HARMONY wait in the pool, and on the FM-1 SSG-EG and BAND LFO,
two effects that work inside the voices as the Mega Drive's own chip does.

**Each effect does something of its own to the picture:** REPEAT shows the chosen creature four times, BOUNCE
bounces them all on the beat, HALF draws a slow tape's lines, DOUBLE sends lines rushing past, REVERSE turns the
picture round, TAPE STOP lets it sink and go dark, SCRATCH pulls it back and forth, SHUFFLE swaps the four about on
every beat, FREEZE ices it (icicles, and the creatures stand still), LOW PASS sinks it under water, HIGH PASS washes
it out, SWEEP runs a light over it, CRUSH makes big pixels, DRIVE heats it red and turns every eye red, GATE opens
and shuts blinds in sixteenths, PUMP darkens it on the beat, ECHO leaves a copy behind, WASH fogs it, ROBOT goes
green in lines, WOBBLE waves it, FLANGE turns the colours round, BUILD sends lines up as the light grows, SOLO
leaves only the parts it keeps in the light, and HARMONY spreads a rainbow and sends notes up from all four. On the
FM-1, SSG-EG dims and lights the stage in its own shape and pace, and BAND LFO sways the whole picture (and dims it
in time with its tremolo).

### The pool

The first nine play the tape. FMLOOP writes the band onto a tape of three quarters of a second all the time, and a
tape effect reads it back its own way in place of the music. One of them runs at a time, the newest. The other
fifteen (seventeen on the FM-1) can all be on together, and with a tape effect.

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
| SSG-EG | (the FM-1's, from 2.4) the Mega Drive chip's own envelopes that repeat, sway and hold, inside every note of the bass, chords and lead. SHAPE: the chip's eight (REPEAT falls again and again, ONCE falls and is gone, SWAY falls and rises, ONCE BACK falls and comes back to hold, RISE rises again and again, SWELL rises and holds, SWAY UP rises and falls, RISE CUT rises and is gone). RATE: CHIP, each sound's own decay four times quicker, as the chip runs it in this mode (so each Mega Drive sound has a pace of its own, quicker on high notes), or in time with the song, 2 BARS to 1/32 (BAR is the meter's bar). WHERE: LEVEL (the operators you hear), TONE (the operators that bend them: the brightness moves), BOTH. A sound that is not the chip's takes the shape on its level |
| BAND LFO | (the FM-1's, from 2.4) the Mega Drive chip's one LFO, on every note of the bass, chords and lead at once, as the chip has one for all six of its voices. SPEED: the chip's eight, 3.98 to 72.2 Hz (the last two growl). VIBRATO: its eight pitch depths (PMS), 3.4 to 80 cents either way. TREMOLO: its three level depths (AMS), 1.4, 5.9 or 11.8 dB, on the TONE (the bending operators) or the LVL (the ones you hear) |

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
| SSG-EG | SHAPE: **REPEAT**, ONCE, SWAY, ONCE BACK, RISE, SWELL, SWAY UP, RISE CUT | RATE: CHIP, 2 BARS, BAR, 1/2, 1/4, **1/8**, 1/16, 1/32 | WHERE: **LEVEL**, TONE, BOTH |
| BAND LFO | SPEED: 3.98 HZ, 5.56 HZ, **6.02 HZ**, 6.37 HZ, 6.88 HZ, 9.63 HZ, 48.1 HZ, 72.2 HZ | VIBRATO: OFF, 3.4 CENT, 6.7 CENT, 10 CENT, 14 CENT, **20 CENT**, 40 CENT, 80 CENT | TREMOLO: **OFF**, TONE 1.4, TONE 5.9, TONE 11.8, LVL 1.4, LVL 5.9, LVL 11.8 |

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
| REC held |  | TAKE BACK | take back the last layer of the chosen part (with FADE on, the older layers come up a step again); again: bring it back; after a wipe: bring the loop back; after the erase head (FX and REC): what it took; after a NEW BAND: the band before it (one waiting for its bar line: it does not come) |
| PLAY |  | PLAY | start from the top (as PLAY goes down), or stop (as it comes up) |
| PLAY held |  | NEW BAND | a new band, all at once: a beat, a bass line and a way for the chords to play, with the progression and the kit that go with them (eighteen, each once before any comes again). A part with a loop of its own keeps playing it, and the band does not double it. Playing: at the next bar line, with a fill up to it when the drums play; stopped, it starts the song with the band it had, and the new one comes in at the bar line |
| SAVE |  | KEEP | keep what you just played: the last pass becomes a layer of the chosen part |
| SAVE held |  | EDIT | held: the note editor for the chosen part's loop (the next table) |
| ARP |  | STYLE | the next way the chosen part plays: drum beats and bass lines by themselves; the chords held, strummed, picked, stabbed, arpeggiated or chip-arpeggiated; the lead's keys arpeggiated |
| ARP held |  | STYLE PAGE | while held: the chosen part's style page (the table While ARP is held) |
| SEQ |  | A / B | to the section you were in before (B the first time) at the next bar line, with a drum fill up to it when the drums play; again before the line: called off. Stopped: at once. A chain playing: it lets go, and the song stays where it is |
| SEQ held |  | SECTIONS | while held: the four part buttons are sections A, B and C and the fill; two or more sections tapped in turn are a chain (held and let go with nothing pressed: only a look) |
| GLO |  | SETUP | open the setup page |
| HOME |  | RESET | everything locked or latched lets go: effects, chord changes, moves, the lead's held keys; the octaves go home |
| HOME held |  | NEW SONG | held two seconds: all four loops wiped, the band and the progression off (REC held brings a loop back); on a song with no loops yet: the last song back |
| FX held |  | FX | while held: the white keys are the sixteen effect keys, the four knobs are the four levels |
| OCT- |  | OCT- | the chosen part an octave lower |
| OCT+ |  | OCT+ | the chosen part an octave higher |
| SELECT |  | TEMPO | the tempo, 40 to 240 beats a minute |
| ALGORITHM |  | CHORDS | the chord progression that plays by itself; FREE: none. WANDER and WANDER FAR, after DESCENT, walk a new way each time round and always come home (the DICE page says how); MINOR FOUR, PEDAL RISE, SLASH WALK and GRAVITY come after them |
| PRESETS |  | SOUND | the chosen part's sound; each sound keeps its knobs as you left them, and the song keeps them too |
| MASTER |  | VOLUME | the volume |
| KNOB 1 |  | VALUE 1 | the chosen sound's first value: each sound has four of its own, named on the screen (see The sounds and their knobs) |
| KNOB 2 |  | VALUE 2 | its second |
| KNOB 3 |  | VALUE 3 | its third |
| KNOB 4 |  | VALUE 4 | its fourth |
| white keys | drums | PADS | the sixteen drums |
| black keys | drums | ROLLS | held: the last drum rolls, a different speed on each black key |
| white keys | bass | NOTES | play the bass |
| black keys | bass | NOTES / MOVES | the notes between. KEYS = CHORD (setup): held, a move for the white keys, from the left GRACE, SLIDE, 3RD, 6TH, OCTAVE, HOP, TRILL, FALL, ECHO, PEDAL, FLAT; moves of different kinds held together add up (a harmony: 3RD, 6TH, OCTAVE; a touch: GRACE, SLIDE, FALL; a figure: HOP, TRILL, PEDAL; ECHO; FLAT), of one kind the leftmost plays, and the loop keeps each note's moves |
| black keys tapped twice | bass | LATCH | KEYS = CHORD: a move stays on until tapped again (HOME lets every move go) |
| white keys | chords | CHORDS | each white key is a chord of the key you are in |
| black keys | chords | CHANGE | held: changes the chord, each black key its own way: from the left INV 1, INV 2, WIDE, FLIP, 7TH, SUS4, ADD9, FLAT, SUS2, 6TH, DIM; held together they add up |
| black keys tapped twice | chords | LATCH | a chord change stays on until tapped again |
| white keys | lead | NOTES | play the lead; with its style on, ARP tapped while keys are down keeps them playing (LATCH) until ARP is tapped with keys down again |
| black keys | lead | NOTES / MOVES | the notes between; KEYS = CHORD: a move, as for the bass (with the lead's style on, FLAT, 3RD, 6TH, OCTAVE and HOP change what it plays) |
| black keys tapped twice | lead | LATCH | KEYS = CHORD: a move stays on until tapped again |

### While FX is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| white keys |  | EFFECT | the key's effect for as long as the key is down; while it is down the controls of the next table are its own |
| KNOB 1 |  | DRUMS | the drums' level |
| KNOB 2 |  | BASS | the bass level |
| KNOB 3 |  | CHORDS | the chords' level |
| KNOB 4 |  | LEAD | the lead's level |
| REC |  | ERASE | the erase head (FM-1 2.3): for as long as REC is down, the chosen part's notes go as the playhead passes them (FX may be let go once REC is down). What REC records meanwhile stays (a looper's REPLACE): the head takes the old notes, not the new. REC held afterwards brings back what it took; again: takes back the layer played over it |
| HOME held |  | ALL AS NEW | held two seconds: all sixteen effect keys get back the effects and the values they came with (the loops are left alone) |
| MASTER |  | VOLUME | the volume |

### While an effect key is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| KNOB 1 |  | FIRST | the effect's first value; its name and where it stands are on the screen |
| KNOB 2 |  | SECOND | its second value |
| KNOB 3 |  | THIRD | its third value |
| KNOB 4 |  | LOCK | to the right: the effect stays on when the key is let go; to the left: it is free again (HOME lets every lock go) |
| SELECT |  | EFFECT | another effect for this key, round the pool of twenty-four (twenty-six on the FM-1, from 2.4); it comes with its own first values and sounds at once |
| HOME |  | AS NEW | this key gets back the effect and the values it came with |
| MASTER |  | VOLUME | the volume |

### While ARP is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SELECT |  | STYLE | the chosen part's style, from OFF (BLOCK on the chords) through each one, without tapping round; on the chords and the lead, then the arps kept in U1 to U8 that the part can play (a strum is not offered to the lead) |
| PRESETS |  | ROW | the arpeggio styles' row of knobs: VALUES (the style's own four), FEEL (GATE, SWING, MUTATE, ACCENT) or ECHO (DELAY, LEVEL, PITCH, REPEATS: the NES echo voice, a quieter copy of each note a step or so later) |
| KNOB 1 | chords | RHYTHM / ORDER / SHAPE / HITS / LENGTH | STRUM and STAB: the rhythm of strokes (ONCE, HALVES, QUARTERS, EIGHTHS, FOLK, POP, FUNK, CHUCK, PUSH, COMP, OFFBEAT, GALLOP). PICK, ARP, CHIP: the order of the notes (UP, DOWN, UP DOWN, DOWN UP, INWARD, OUTWARD, THUMB, PINKY, ALBERTI, STAIRS, TRAVIS, RANDOM, WALK). SHAPES: the figure (SHOUT, HOP, BUILD, ARROW, ARROW 2, WAIT, BUMP, HORROR, PRELUDE, PEDAL, SEQUENCE). EUCLID: HITS. PATTERN: its LENGTH, 2 to 16 steps (another length, another run). On the FEEL row GATE, on the ECHO row DELAY |
| KNOB 2 | chords | STROKE / RATE / STEPS | STRUM and STAB: the time from string to string, TOGETHER (a stab) to 23 ms (9 ms as a guitarist strums). The arpeggio styles: how fast, 1/4 to 1/32 with triplets, or CHIP 30 and CHIP 60, a console's frames. EUCLID: STEPS, 2 to 16. On the FEEL row SWING, on the ECHO row LEVEL |
| KNOB 3 | chords | FEEL / RANGE / LENGTH / TURN | STRUM and STAB: where the strokes fall: STRAIGHT, HUMAN, BEHIND, AHEAD, SWING, SHUFFLE. PICK, ARP, CHIP, PATTERN: over 1 to 4 octaves. SHAPES: its phrase, 1, 2 or 4 bars. EUCLID: TURN, the rhythm moved round. On the FEEL row MUTATE (the figure drifts by the MiniFreak's odds), on the ECHO row PITCH |
| KNOB 4 | chords | DICE / RATE / SPICE | 0 to 10: strokes or notes left out, added, played harder or softer, an octave up or twice in a step; a new variation every two bars as the DICE page's ROLL, HOLD and RETURN say (0: as set). EUCLID: its RATE. PATTERN: SPICE, rests, octave jumps and longer or shorter notes. On the FEEL row ACCENT, on the ECHO row REPEATS |
| KNOB 1 | lead | ORDER / SHAPE / HITS / LENGTH | as for the chords' arpeggio styles |
| KNOB 2 | lead | RATE / STEPS | as for the chords' arpeggio styles |
| KNOB 3 | lead | RANGE / LENGTH / TURN | as for the chords' arpeggio styles |
| KNOB 4 | lead | DICE / RATE / SPICE | as for the chords |
| SAVE |  | KEEP ARP | the chords' or the lead's arp as it plays now (its style, four values, FEEL and ECHO rows, PATTERN's run and MUTATE's figure) into the slot the part plays, or the first free one of U1 to U8 (all full: round from U1); the screen says KEPT IN U3. The eight are the machine's, kept in the flash for every song; a song that picks one keeps its own copy |
| HOME |  | OFF | the part plays as it is played (no style), and the style's four values are as they came. On the FEEL or ECHO row: that row as it came |
| MASTER |  | VOLUME | the volume |

### While SEQ is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SEL |  | A | to section A at the next bar line, with no fill (the section you are in: a change that waits is called off). After another section: the chain's next place |
| ENV |  | B | to section B at the next bar line; after another section: the chain's next place |
| LFO |  | C | to section C at the next bar line; after another section: the chain's next place |
| EDIT |  | FILL | the drums play a fill to the end of the bar; the song stays where it is |
| HOME held |  | ONLY THIS | held two seconds: only the section you are in keeps its loops, and the other two are the same as it again; once more gives them theirs back |
| SELECT |  | INTENSITY | the band from the kick alone up to all of it, a layer a click: KICK, + SNARE (clap, rim), + HATS (shaker), + BASS on the beat, + BASSLINE (all of it), + CHORDS, + LEAD, ALL (toms, open hat, crash, percussion, soft hits). It thins what the loops and the band play, never what you play, a fill or a roll. Not kept with the song: ALL at power-on. A pedal on MIDI CC 11 turns it too |
| MASTER |  | VOLUME | the volume |

### While PLAY is held

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SELECT |  | PICK A BAND | any of the eighteen bands by name, in their order (CASTLE, HOUSE, DISCO ... THUNDER, round again), from the one that waits or plays. It comes in as a NEW BAND does: at the next bar line, with a fill up to it when the drums play. Back on the band that plays: it stays. Letting PLAY go then does not stop the song, and no NEW BAND is dealt |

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
| PLAY held |  | NEW BAND | a new band, as on the main page |
| MASTER |  | VOLUME | the volume |

### The setup page (GLO)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| SELECT |  | ROW | which setting |
| PRESETS |  | VALUE | change it (LOOP: AUTO closes a first loop when REC is pressed; 1 to 16 BARS or PROGRESSION, the progression's length, close it by themselves. FADE: how far each new layer pushes the older ones back) |
| KNOB 1 |  | DRUMS | the drums' level (the MIX under the list) |
| KNOB 2 |  | BASS | the bass level |
| KNOB 3 |  | CHORDS | the chords' level |
| KNOB 4 |  | LEAD | the lead's level |
| GLO |  | DICE | the DICE page (the next table) |
| HOME |  | BACK | back to the main page |
| PLAY |  | PLAY | start from the top, or stop |
| PLAY held |  | NEW BAND | a new band, as on the main page |
| MASTER |  | VOLUME | the volume |

### The DICE page (GLO again)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| KNOB 1 |  | DRUMS | how far the drums improvise on their loop, 0 to 10: a hit becomes another drum the player put on that sixteenth (the kick keeps the one). 0: the loop as played |
| KNOB 2 |  | BASS | how far the bass improvises: the player's own notes in a new order, every two in a row two the player played in a row, at the loop's own times |
| KNOB 3 |  | CHORDS | how far the chords loop improvises: the player's chords, with their changes, in another order |
| KNOB 4 |  | LEAD | how far the lead improvises, as the bass does |
| SELECT |  | ROW | ROLL, HOLD or RETURN |
| PRESETS |  | VALUE | change it. ROLL 1 to 99: other dice, other variations (the same ROLL plays the same again). HOLD: a variation plays 1, 2 or 4 times round. RETURN: the loop as played comes back every 2nd, 4th or 8th time, or never |
| HOME held |  | AS PLAYED | held two seconds: nothing random left. All four back to 0 (every loop as it was played), and every style's DICE, PATTERN's SPICE and both parts' MUTATE at 0 |
| GLO |  | SPACE | the SPACE page (the next table) |
| HOME |  | BACK | back to the main page |
| PLAY |  | PLAY | start from the top, or stop |
| PLAY held |  | NEW BAND | a new band, as on the main page |
| MASTER |  | VOLUME | the volume |

### The SPACE page (GLO a third time)

| Control | Part | Name | What it does |
| --- | --- | --- | --- |
| KNOB 1 |  | TIME / TONE / DRUMS | row one: the echo's TIME, a sixteenth to a dotted quarter. Row two: the echo's TONE, dark (0) to bright (10); each repeat darker by as much. Rows three and four: the drums' ECHO and ROOM sends |
| KNOB 2 |  | REPEATS / WOBBLE / BASS | row one: how many times the echo comes back, from once to nearly for ever. Row two: WOBBLE, the repeats bend in pitch like a worn tape (OFF to 10). Rows three and four: the bass's sends |
| KNOB 3 |  | SIZE / DUCK / CHORDS | row one: the room's SIZE, a booth to a cathedral. Row two: DUCK, the echo dips while the lead plays and swells up in its gaps (OFF to 10). Rows three and four: the chords' sends |
| KNOB 4 |  | SHIMMER / ROOM TONE / LEAD | row one: SHIMMER, the room's tail climbs an octave and again (OFF to 10). Row two: the room's TONE, a dark hall (0) to a bright plate (10). Rows three and four: the lead's sends |
| SELECT |  | ROW | ECHO AND ROOM, TONE AND MOTION, ECHO SENDS or ROOM SENDS. A send is how much of the part goes to the echo or the room: OFF to 10, AS MADE in the middle (as the sound was made). At the top of ROOM, ROOM ONLY: the part's own sound goes and only its room (and its echo) is heard, so an arpeggio becomes a wash of chords |
| PRESETS |  | SPACE | eight spaces: AS MADE, SLAPBACK, DUB, TAPE, CATHEDRAL, SHIMMER, UNDERWATER, CLEAR ARPS. A space with a knob turned is OWN, and PRESETS from OWN goes back to the space it came from |
| HOME held |  | AS MADE | held two seconds: the echo, the room and every send as a new song has them |
| GLO |  | BACK | back to the main page |
| HOME |  | BACK | back to the main page |
| PLAY |  | PLAY | start from the top, or stop |
| PLAY held |  | NEW BAND | a new band, as on the main page |
| MASTER |  | VOLUME | the volume |

## The setup page (GLO)

| Row | Values | What it is |
| --- | --- | --- |
| KEY | C to B | the key the chords, the progression and the key lights are in |
| SCALE | MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, HARMONIC, MAJ PENTA, MIN PENTA, BLUES, LOCRIAN, MELODIC (minor), PHRYG DOM, HUNGARIAN (minor), DOUBLE HARM, HIRAJOSHI, IN SEN | its scale. The five- and six-note scales light and play only their own notes; the chords still come from the seven-note scale they belong to |
| METER | 4/4, 3/4, 5/4, 7/8 | how long a bar is and how it is counted (see "Meter"). It changes only while the song has no loops |
| KEYS | IN KEY, CHORD, PIANO | IN KEY (as it comes): the white keys of BASS and LEAD play the scale of the key, whatever the key, and a black key the half step above its neighbour. CHORD: the white keys play the scale with the sounding chord's own notes in it (a borrowed chord's flat or sharp), and the eleven black keys are moves (see "KEYS = CHORD"). PIANO: the keys are the notes printed on them |
| SNAP | OFF, 1/32, 1/16, 1/8 | recorded notes are moved to the nearest step, or left where they were played |
| COUNT IN | OFF, 1 BAR, 2 BARS | the count before a recording from a stop |
| LOOP | AUTO, 1 BAR, 2 BARS, 4 BARS, 8 BARS, 16 BARS, PROGRESSION | how long a first loop is. AUTO (as it comes): REC closes it, rounded to the nearest bar. A number of bars, or the progression's length, closes it by itself |
| FADE | OFF, 1 to 10 | (2.3) how far each new layer pushes the older layers of its loop back: 1 a tenth of their level each time, 10 all of it. OFF (as it comes): every layer as played. Kept with the song (see "Recording") |
| CLICK | OFF, AUTO, ON | the metronome while the song plays. AUTO (as it comes): it clicks until drums give the time (a beat, or a drum loop, that is awake) and comes back when they stop. The count before a recording always clicks |
| CLICK LEVEL | 0 to 10 | how loud the metronome is |
| LATENCY | 0 to 40 MS | how long the FM-1 takes from a key to its sound. A recorded note is stored that much earlier, so it plays back where you played it. 14 until it has been measured on a real FM-1 |
| HAT PARTY | ON, OFF | the party when all four creatures wear their hats (see "The creatures") |

**The four knobs on this page are the four parts' levels**, shown as MIX under the list: the easy way to balance
the band (FX held does the same from the main page). The page also shows the processor load and the number of audio
blocks that came late.

## The DICE page (GLO again): the band improvises

Press **GLO** on the setup page and the DICE page opens (HOME goes back; GLO a third time opens SPACE). Its four knobs say how
far each part **improvises** on its own loop, 0 to 10, drawn as bars like the MIX of the setup page. At 0 a part plays
its loop exactly as you played it, note for note; that is how every song starts, and how every older song opens.

- **What improvising is.** The loop keeps its rhythm: every note comes at its own time and lasts as long as it did.
  What changes is which note. The part listens to the notes it has just played, finds the places in your loop where
  you played the same ones, and goes on as you did after one of them, choosing one you played at the same place in
  the beat and, on the bass and the lead, one that belongs to the chord that sounds. It then goes on through your
  notes in your order until it chooses again. So it plays your own turns of phrase, joined in new ways: on the bench
  (a lead loop of sixteen notes, IMPROVISE 6), every note it played was one of the loop's, and all 192 pairs of notes
  in a row were pairs you had played in a row. That holds from one time round into the next as well: the part leaves
  the loop only where it can come back to it, by steps of yours, before the loop starts over. The knob sets how often
  it chooses (1: one note in a hundred, 5: a quarter, 10: every note) and how freely it joins your phrases.
- **The drums** choose each hit on its own: a drum you put on that sixteenth of the bar. At 10, over 24 bars on the
  bench, the kick stayed on the one in every bar and the snare on two and four 46 times of 48; one hit in twenty
  moved.
- **The chords loop** plays your chords, with their changes, in another order.
- **Time round.** The first time round is always the loop as played; then each time round is a variation, held for
  **HOLD** (1, 2 or 4 times round). The loop as played comes back on every **RETURN** (every 2nd, 4th as it comes,
  or 8th variation, or never), and now and then a variation heard a little before comes back (as a musician repeats
  an idea). A part that records, or whose notes the editor has open, plays its loop as played.
- **ROLL** (1 to 99) picks the dice. The same song with the same ROLL plays the same improvising every time it is
  played from the top; another ROLL, other variations.
- **HOME held two seconds** on the DICE page leaves nothing random: all four back to 0 (everything as you played it),
  and every style's DICE, PATTERN's SPICE and both parts' MUTATE at 0 as well (the song's own kept arps too).
- Under the rows, **NOW** says what each part plays this time round: AS PLAYED, or a die and the variation's number.
  On the main page an improvising creature steps from side to side on the beat, throws a die now and then and a few
  when a new variation starts, and has a die beside its name.
- **WANDER and WANDER FAR** (ALGORITHM, after DESCENT) are eight chords, a bar each, that leave the key's
  own chord one step at a time and always end a step from home, so the loop closes. A step keeps two of a chord's
  three notes and moves one (the neo-Riemannian moves P, L and R), or, as a pair, goes up or down a fifth (WANDER) or
  to a chord a third away (WANDER FAR). Each time round is another walk, as HOLD, RETURN and ROLL say. On the bench,
  WANDER kept to C major in 94 of 96 chords, WANDER FAR in 39 of 96, and every change was one such step.

The DICE page, its four amounts, ROLL, HOLD and RETURN are kept with the song.

How it is made: the parts improvise with **dicebox**, a small library shared by FMLOOP, FINGERPAINT and PIKOVIBE
(`app/db_*.h`, copies of `dicebox/` in [ewlusky/fingerpaint](https://github.com/ewlusky/fingerpaint/tree/main/dicebox)):
a variable-order Markov model read straight from your loop (after François Pachet's Continuator and Marcus Pearce's
IDyOM), Riemann's moves on the 24 major and minor chords for the walks (after Richard Cohn and Dmitri Tymoczko), and a
form that holds, returns and repeats (after the deja vu of Mutable Instruments Marbles). Every choice is a roll of
dice that depend only on the song, ROLL, the part, the variation and the note: nothing random is kept, nothing grows.

## The SPACE page (GLO a third time): the echo and the room

The four parts share one echo and one room. The SPACE page is how they sound, and how much of each part goes to
them. Press **GLO** on the DICE page to open it (GLO again or HOME goes back to the main page). The
keys go on playing, so you hear each turn of a knob.

| Row | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| ECHO AND ROOM | TIME: 1/16, 1/8T, 1/8, 1/8., 1/4, 1/4. | REPEATS: once to nearly for ever | SIZE: a booth to a cathedral | SHIMMER: the room's tail climbs in octaves |
| TONE AND MOTION | TONE: each repeat darker (0) or brighter (10) | WOBBLE: the repeats bend like a worn tape | DUCK: the echo dips while the lead plays | ROOM TONE: a dark hall (0) to a bright plate (10) |
| ECHO SENDS | DRUMS | BASS | CHORDS | LEAD |
| ROOM SENDS | DRUMS | BASS | CHORDS | LEAD |

SELECT goes through the four rows. A send runs from OFF to 10, with AS MADE in the middle (as the sound was made, so
a song sounds as before until you turn it). At the top of each ROOM send is **ROOM ONLY**: the part's own sound goes
and only its room is heard (with its echo, as its ECHO send says), at twice the send, so an arpeggio turns into a wash
of chords behind the band (Sound On Sound's trick of an arp fed only into a long reverb). On the bench, a lead note
with ROOM ONLY kept 1.8 % of its energy in the first 0.2 s and all of its tail.

**PRESETS** turns through eight spaces:

| Space | What it is |
| --- | --- |
| AS MADE | the echo and room every song had before SPACE: a dotted eighth, a medium room |
| SLAPBACK | one quick repeat and a small bright room: rockabilly, chip leads |
| DUB | long dark repeats that dip under the lead |
| TAPE | a worn tape echo: its repeats bend |
| CATHEDRAL | a huge room, a little shimmer |
| SHIMMER | the room climbs an octave and again behind the music |
| UNDERWATER | dark, slow, wobbling |
| CLEAR ARPS | the echo only in the gaps between the lead's notes (full DUCK) |

A space with a knob turned is **OWN**; turn the knob back and it has its name again, and PRESETS from OWN goes back to
the space it came from. PRESETS leaves the sends as they are. **HOME held two seconds** gives AS MADE, sends and all. A new song starts AS MADE; the song keeps its space,
and a song saved before SPACE opens with AS MADE, as it was made. On the bench, the tail of a lead note 0.6 to 1.4 s
after it had 45 times the energy in CATHEDRAL as in SLAPBACK.

How it is made: since 2.5 (VIBE 2.10.0) the room is eight delay lines, 30 to 58 ms long, that feed each other through
a Householder matrix (each takes the others' sum, less its own share), behind two all-passes; it runs at half the
rate and keeps its lines as 16-bit numbers scaled chunk by chunk, so it takes less memory than the four lines it
replaces and its quietest tail is not cut short. SHIMMER is a pitch shifter an octave up inside the room's feedback loop (after the Eventide H8000 and
Valhalla Shimmer), high-passed, kept to 80 % of what the room can take back before its tail would stop falling (ten
times what the room loses each pass: measured at every SIZE and ROOM TONE), with a gentle limiter on what goes into it,
so the tail always dies away. On the bench, after ten seconds of all four parts played as loud as they go into the
room, it is under -60 dBFS within 5 s at any SIZE and SHIMMER, and within 22 s even with WASH locked at its biggest
room (20 s there without SHIMMER). The echo's line runs at half the rate, so it holds 1.48 s and every TIME is the
time it says; at the slowest tempos a time longer than that plays as the longest one under it that fits (below 61
BPM 1/4. plays as 1/4; at 40 BPM 1/4 and 1/4. play as 1/8.). WOBBLE moves the echo's time
with two slow oscillators that do not repeat together (wow and flutter); DUCK follows the lead's level and lowers the
echo's return while it plays (as a dub engineer rides the send); the repeats go round as they were, only what is
heard dips.

## What the lights say

- **PLAY**: dim green when stopped; green on every counted beat when playing; red on every beat during the count; red
  while recording, with the green beat on top.
- **REC**: lit while recording (blinking during the count, quickly while a first loop runs on to its bar line);
  flickering while the erase head is down (2.3).
- **The part buttons**: the chosen part is bright; a part that has a loop or plays by itself glows.
- **SEQ**: blinks while a change of section waits for the bar line, and is bright during a fill. While it is held,
  SEL, ENV and LFO show the section the song is in, and EDIT a fill.
- **The keys**: on DRUMS the drums as they play; on CHORDS the white key of the chord sounding and the black keys
  whose change is on; on BASS and LEAD the root of the chord sounding now (bright), its other notes (half bright) and
  the notes of the scale that sit well beside them (dim); with FX or an effect key held, the sixteen effect keys: bright
  while down, half bright when locked.

## The song is kept

Stop, leave the FM-1 alone for four seconds, and the song (the loops of its sections, sounds, every sound's knobs,
levels, tempo, key, meter, band, the sixteen effect keys, the chain, HAT PARTY, FADE and which layers push) is written to the FM-1's memory; SONG SAVED says so. The FM-1 is
switched on with a new song, whose first PLAY plays the band; the kept song is a HOME hold away (the screen says HOME
HELD: YOUR LAST SONG, and LAST SONG BACK when it is), and opens in section A. The writing is done only when nothing sounds (no note, no latched arp,
and the echo's repeats and the room's tail under -60 dBFS for half a second; it waits for them), because writing to
this memory stops the sound for a moment, and it is given up the moment you touch anything. Two copies are kept in turn,
so that switching off in the middle of a write loses nothing older. A song written by version 1.0 or 1.1 is read as
it is: it is section A. A song of version 1.2 or older is in 4/4. A song of 1.5 or older has no chain, and its
sounds other than those playing are as they were made. A song of 2.2.1 or older has FADE OFF, and none of its layers
push (turned on, FADE then pushes only the layers recorded after).

**HOME held two seconds** starts a new song. The sounds, the tempo and the effect keys stay as you set them. On a
song with no loops in any section (a new one), it brings the last song back instead; held again, a new song.

The song's place in the memory is FMLOOP's own choice, and another firmware may use the same place. After another
firmware has been installed and FMLOOP put back, the song may be gone: FMLOOP then starts a new one.

**On the computer (2.2).** fm1-base's companion page (Chrome or Edge, the FM-1 on USB; or `tools/fm1_companion.py`)
lists two files: `song`, the kept song as the memory holds it, and `arps`, U1 to U8. "Back up all" saves both in a
zip; put one back and FMLOOP writes it as it writes a song of its own (into the copy that does not count, checked,
the old one counting until the new one is whole: a cable pulled half way loses nothing), then plays it: the song in
place of the one that played, as HOME held does, the arps in their slots. The screen says SONG FROM COMPUTER or ARPS
FROM COMPUTER. A song or arps go back only while the song is stopped and nothing sounds; they can be read any time.
So a song survives another firmware: back it up first, put it back after.

## A screen reader

With [fm1-reader](https://github.com/charlesvestal/fm1-reader) open on the computer, FMLOOP says in words what its
picture shows: where things stand when the reader starts to listen, the part chosen and its sound, a value once it
settles, a recording as it starts and closes, a chord played by hand, an effect as it comes on, a held effect key's
value, its lock and the effect put on it, a change of section, the setup page's row; on the SPACE page the space
PRESETS chose and the row SELECT chose, with its four values. Asked to say everything while the setup page is open, it also says the load, the voices and the late blocks,
which only that page shows; on the SPACE page it says the space and the row the knobs turn first, as a reader is sent
240 characters at a time. While no reader listens nothing is sent.

## MIDI

Notes 53 to 79 (F3 to G5) arriving by USB or the TRS input play the FM-1's own keys, on the chosen part. ALL NOTES
OFF and ALL SOUND OFF (CC 123 and 120, what a DAW sends when it stops) let go of every key a note holds. CC 11, an
expression pedal, is INTENSITY (2.1): heel the kick alone, toe all of it, as on the VIBE FM; RESET ALL CONTROLLERS
(CC 121) brings all of it back. FMLOOP does not follow MIDI clock.

**MIDI out (2.2).** Over USB FMLOOP sends what the band plays, as it is heard, as the VIBE FM edition does: the drums
on channel 10 as General MIDI notes (KICK 36, BOOM 35, SNARE 38, CLAP 39, RIM 37, the hats 42 and 46, SHAKER 82, the
toms 45, 47 and 50, CRASH 49, COWBELL 56, ZAP 75, COIN 81, BLAST 57), the bass on 2, the chords on 3, the lead on 4, each note with its own velocity (2.3: a layer FADE has pushed back as soft as it sounds). A note is on while a voice
holds it and off as it is let go, taken by another or slides to another note, so none hangs, whoever played it (a
loop, the band, the keys, an arp); a drum's note lasts 50 ms. The MIDI clock, 24 ticks a beat, goes out at the song's
tempo all the time, START as the song starts from its top (after the count-in) and STOP as it stops, so a DAW set to
follow it plays along bar for bar. Each message goes out at the millisecond its sound comes out of the FM-1, not when
the audio block is made: the clock's ticks are even to a millisecond. A muted part or one INTENSITY takes out sends
nothing. Notes on channels 2, 3, 4 and 10 that come back from the computer are taken for FMLOOP's own (a DAW track
with its input monitored and its output to the FM-1) and play nothing; a keyboard on USB plays on channel 1 or 5 to
16, and the TRS input takes every channel.

## Timing

| What | Design figure | Measured |
| --- | --- | --- |
| Key to sound | two audio blocks (11.6 ms) and up to 1 ms for the key to be read, the same for every key and wherever the screen is in its drawing; the FM-1's key scan adds 1 to 2 ms before it trusts a press | in the timing model: 11.9 to 13.8 ms (`test/seq_test.c`). On hardware: not yet |
| Where a recorded note lands | within 1 ms of where it was played against what was heard | in the simulator's timing model: yes (`test/seq_test.c`) |
| Loop length | exact, in whole bars | yes: positions are counted in ticks of the tempo clock |
| Playhead | at the audio's own position | yes: `fl_seq_heard()` |
| Processor load | a quarter of a block spare at the heaviest, so a late block never happens | on a real FM-1 (version 1.0, read off the setup page): 37 % with the band, ten voices and two effects on; no late block. In the FM-1 emulator: 28 % with fifteen voices and effects. Version 1.1 in the FM-1 emulator: 17 % with the band alone (seven voices), 29 % with eleven effects locked on top of it (a tape effect and ten of the others), no late block. Version 1.2 in the FM-1 emulator: 26 % with the whole band playing by itself (seventeen voices), no late block. Version 1.3 in the FM-1 emulator, in 7/8: 30 % with the whole band playing by itself (sixteen to nineteen voices), no late block. On a PC one effect adds at most a ninth to the time the music itself takes, and a tape effect with all fifteen others on adds three quarters. That heaviest case has not been measured on the hardware. Version 1.8 on a real FM-1, the chords strumming VANIA HARP (up to ten voices): at most 53 %, the longest block 3.2 ms of its 5.8; the lead's arpeggio alone: at most 23 %. Version 1.9, its heaviest band (every part on a Mega Drive FM sound, the FM drum kit, the chords strumming, the shimmer, room and echo at their fullest): in the FM-1 emulator at most 53 % (the longest block 3.1 ms of its 5.8); on a real FM-1 (10 December 2026, the release package) at most 80 % (4.6 ms), 67 % on average, seventeen voices at most; the chords arpeggiating instead, 70 %; eight effects held on top of that, 82 % (4.8 ms); no late block. That heaviest case leaves a fifth of a block, not the quarter the design asks for. The hardware reads about 1.5 times the emulator. Version 2.0, the same heaviest band made on both cores: in the FM-1 emulator at most 35 %; on a real FM-1 (11 December 2026, the release package) at most 68 % (4.0 ms), 56 % on average, 17 voices at most; the chords arpeggiating, 58 %; eight effects held on top, 68 %; no late block and no voice let go |
| The key timer | the timer that scans the keys and the lights runs ten thousand times a second, and FMLOOP takes the keys from it every millisecond | on a real FM-1 while the band played with effects on: never more than 102 microseconds from one turn to the next (100 is exact), none late. Once, 17 ms: while the song was being written to the flash, which happens only after a stop. Version 1.9 on a real FM-1: never more than 104 microseconds while the heaviest band played with eight effects held; once 17 ms, eight seconds after the stop, while an arp kept in U1 was written to the flash with everything silent (the audio's blocks 18 ms apart that once, and none late) |
| The song in the flash | written four seconds after a stop, never while anything sounds | on a real FM-1: SONG SAVED 4.7 s after the stop, twice |
| Memory | 475 KB of RAM, 8 KB kept spare | 432 KB used, 43 KB free (the build's own report, versions 1.2 and 1.3: the three sections' loops and the longer song take 66 KB more than 1.1). Version 2.0: 455 KB used, 20 KB free (the sampled kits, the parts' arrays for the two cores, the stereo). Version 2.5.1: 455 KB used, 19.8 KB free: 46 KB of code in RAM (the sound's, 42 KB, and the flash driver's), paid for by fm1-base's canvas, cut from 144 rows to the 64 FMLOOP uses |

### What the FM-1 says about itself

FMLOOP keeps its own measurements, and gives them to a computer that asks over USB-MIDI. Send the SysEx message
`F0 7D 4C 47 F7` (fm1-base's development readout); the answer is a line of text a message, and FMLOOP's own lines
come last:

```
fmloop 2.5 load 28 peak 31 lim 912       the load in percent of a block's time, now and the most since the last readout;
                                         (2.5) the lowest the master's limiter went since then, in thousandths (1000: idle)
block us avg 1630 max 2410 n 13780       microseconds to make one block of sound (it has 5805), and how many blocks
gap us min 5790 max 5820                 microseconds from one block's start to the next: how evenly they are asked for
voices 15 peak 17 late 0 over 0          voices sounding, the most since the last readout, late blocks, blocks over 90 %
cores 2 cap 19 off 0 bad 0 stack 600     (2.0) cores making the sound, the voices allowed (fewer after a long block),
                                         the second core's jobs given up, its faults, the bytes of its stack used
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
| `test/eng_test.c` | the sound engine: every sound makes sound, stays inside its level, falls silent when let go; each of the effects (twenty-four; the FM-1's twenty-six) over a tune, at every extreme of its values, while its knobs turn, and all that can be on at once |
| `test/tail_check.c` | every sound ends cleanly with every knob anywhere: nothing held up after the sound's own release and then cut off, no voice cut dead, none that hangs on; a voice taken while it still sounds starts without a click |
| `test/knob_check.c` | every sound's four knobs, each turned end to end: the check fails on a knob that changes its sound's spectrum by under 3 dB (2 dB for a vibrato, a slide and the like), or on one that starts mid-turn and does nothing one way |
| `test/seq_test.c` | the player: count-in, loop closing, layers, take back, KEEP, chords, progressions, the effect keys, the sections and the fill, the meters (what the bass, the drums and the click play in each, by the tick), lights, where notes land, songs of older versions |
| `test/app_test.c` | the song in flash: written once, back after a restart, a write given up half way loses nothing, a song where an older version kept it; the screen reader's words; MIDI out (the channels, the clock against the kicks, every note let go, a computer that comes mid-song, little room); the speaker's voice; every effect locked over a STOP and a PLAY; the song and the arps as the computer's files |
| `test/app_random_test.c` | random hands: players who press, hold and turn anything for twenty seconds, with MIDI, a computer, headphones and the power coming and going, then let go and stop. It fails on a hang, a sanitizer's finding, a sound or a note at the computer that does not end, a write to the flash while something sounds, or a song that does not come back as it was |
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
| `app/db_*.h` | dicebox: the dice, EAR, HARMONY and FORM the DICE page improvises with. Copies: change them in ewlusky/fingerpaint `dicebox/`, then `sh dicebox/vendor.sh`; `app/dicebox-check.sh` (run by `build.sh check`) fails on a copy edited here |
| `app/app.c` | the only file that talks to fm1-base: keys in, sound out, the screen, the song in flash, MIDI out, the computer's files |
| `app/spk_voice.h` | the FM-1 speaker's voice, PIKOVIBE's (ewlusky/pikovibe `fm1/app/`): a copy |
| `docs/DESIGN.md`, `docs/VIBE-PORT.md` | the design brief; how this goes back to the VIBE FM edition |

## Licence and thanks

MIT, see `LICENSE` at the top of this repository. Built on fm1-base by Charles Vestal (MPL-2.0) and the felucca
board support it uses. The sounds take their bearings from the Mega Man pocket operator and the Gamma mini synth;
no code or samples of either are used. Every sound is made by the firmware, except the six sampled kits in both
editions: their drums are the 8-bit samples the games play through the Mega Drive's DAC, cut from VGM rips by
`tools/dac_kits` into `app/fl_dacs.h`.

## Versions in brief

Newest first; the sections after this one list each version's changes in full.

Version 2.6, the release before 2.6.1: four more drum kits ("Changes in 2.6"): 808 KIT, LATIN KIT, QUEST KIT and
SID KIT, made by the chip voices with no samples, as loud as the thirteen before them, and four bands that bring them.

Version 2.5.2, the release before 2.6: STOP is silence whatever is locked, and a song that comes back leaves no
effect on ("Changes in 2.5.2"). Two faults that players who press anything at random found on the bench; the sound,
the controls and the time it takes are 2.5.1's.

Version 2.5.1, the release before 2.5.2: 2.5 in much less of the FM-1's time ("Changes in 2.5.1"). The code that
makes every sample runs from RAM, out of the way of the small cache the FM-1 runs its flash through: on a real FM-1
the band's worst block fell from 72.5 % of a block's time to 46.2 %, with the sound the same sample for sample. And a
kept song brought back with a computer on USB no longer stops the FM-1 for five seconds.

Version 2.5, the release before 2.5.1: a new room, a master that keeps the kick off the band, levels set again
("Changes in 2.5"). FINGERPAINT's room of eight delay lines in place of the four that rang on a handful of notes;
the bass and the drums each saturated on their own and a limiter that looks ahead, where one soft limit had bent
the whole band under each kick; every sound, kit and drum set to its level again through both. On a real FM-1
(22 December 2026) it ran silent with no late block, its worst block at 72.5 % of a block's time.

Version 2.4, the release before 2.5: the Mega Drive chip's own SSG-EG envelopes and its LFO, as two effects in the
FM-1's pool ("Changes in 2.4"). SSG-EG runs the YM2612's eight envelope shapes inside every note of the bass, the
chords and the lead, at each sound's own pace or in time with the song; BAND LFO is the chip's one LFO on all of
them at once. On a real FM-1 (16 December 2026) it passed a silent check of nineteen points with no late block.

Version 2.3, not released on its own (its three things came out with 2.4): loop layers that fade like tape, an
erase head, PICK A BAND ("Changes in 2.3"). With FADE on (the setup page), each layer you add pushes the older layers of its loop back a step until they
are gone, and REC held brings them up again; FX held and REC down erases the chosen part's notes as the playhead
passes them, while what you record meanwhile stays; PLAY held and SELECT turned picks any of the eighteen bands by
name. It passes its checks here (the player's 1,353, the adversarial player's 2,031, the app's 145, the simulator's
eleven scripts).

Version 2.2.1, the release before 2.4: 2.2 in less of the FM-1's time ("Changes in 2.2.1"). The speaker's voice
keeps its state in registers and runs in one pass, in a unit of its own built for speed: on a real FM-1 (13 December
2026) the band's blocks took 186 µs less on average and its worst block 58.5 to 59.6 % of the time a block has, where
2.2's took 60.9 to 63.3 %. The same sound, to -99 dB.

Version 2.2, the release before 2.2.1: a new band on PLAY held (REC held brings the band before back), the band as
MIDI over USB, a voice for the FM-1's own speaker, the song and the arps as files on a computer, fm1-base a62027d
("Changes in 2.2"). Installed on a real FM-1 on 13 December 2026 and checked there with its sound at zero.

Version 2.1, the release before 2.2: INTENSITY, the VIBE FM edition's build-up control, on the FM-1 ("Changes
in 2.1"). Hold SEQ and turn SELECT: the band thins down to the kick alone and builds back up a layer a click (the
snare, the hats, the bass on the beat, the whole bass line, the chords, the lead, all of it), while what you play on
the keys always sounds. An expression pedal on MIDI CC 11 does the same. At ALL, where it starts, FMLOOP sounds as
2.0 did, sample for sample: the seven simulator scripts' sound is the same, byte for byte (see "Sections").

Version 2.0, the release before 2.1: the band on both of the FM-1's cores, stereo in headphones, drum kits as loud as
one another ("Changes in 2.0"). The heaviest band FMLOOP can play (every part on a Mega Drive FM sound, the
FM drum kit, the chords strumming, SPACE at its fullest) used at most 68 % of an audio block on a real FM-1 (11
December 2026), where 1.9 used 80 % on one core, and a block that ever runs long now lets the oldest voices go
instead of breaking up. In headphones every part and every drum has its place and the echo's repeats go from side
to side; the FM-1's own speaker plays the mix as 1.9 did. The thirteen kits are as loud as one another (they were 9
LU apart), FOUR BIT no longer buzzes in its top octaves, a silent FMLOOP no longer slows itself down, and the first
PLAY's hint is shown whole. It passes its checks here (the player's 1,228, the adversarial player's 2,031, the app's
130, the engine's own, every sound's tails, the simulator's seven scripts).

Version 1.9, the release before 2.0: arpeggios with a sense of form, a shared echo and room, new basses and new drum
kits ("Changes in 1.9"). The chords and the lead get three more ways to play:
SHAPES (eleven figures that know where they are in a phrase of 1, 2 or 4 bars: they build, wait and resolve, as game
themes do), EUCLID (hits spread evenly over 2 to 16 steps) and PATTERN (a run rolled by the dice and kept as places
in the chord). Every arpeggio has a FEEL row (gate, swing, mutate, accent) and the NES games' ECHO voice (measured
over 156 tracks). ARP held + SAVE keeps the arp you made in one of eight slots, U1 to U8, for every song. KEYS =
CHORD makes the white keys spell the chord that sounds and the eleven black keys moves (grace, slide, trill, fall and
seven more). GLO a third time opens the SPACE page: an echo and a room the four parts share, with a shimmer, each
part's own sends and ROOM ONLY. Ten more scales, four more progressions, two more bass lines; nine new basses, every
sound's four knobs re-picked and measured; eight new drum kits (TABLA, METAL, 6 sampled); nine new beats with their own
turns. The FM-1 starts with a new song whose first PLAY plays the band, and HOME held brings the last one back. It
passes its checks here (the player's 1,228, the adversarial player's 2,031, the app's 123, every sound's tails, the
simulator's seven scripts), and in the FM-1 emulator its heaviest band (every part on a Mega Drive FM sound, the FM
drum kit, the chords strumming, SPACE at its fullest) used at most 53 % of an audio block; on a real FM-1 (10
December 2026) the same band used at most 80 %, and 82 % with eight effects held on top, with no block late.

Version 1.8, the chords strum and the parts arpeggiate: STRUM, PICK and STAB play the chords the way a guitarist
does, ARP and CHIP arpeggiate them, and the lead gets the arpeggiator too. The strums were measured with the same
meter on Evan's own guitar loops and on FMLOOP (see "How a strum is made"). On 7 December 2026 it played on a real
FM-1, with the chords strumming the load at most 53 %. It is the release before 1.9.

Version 1.7, the band improvises: GLO twice opens the DICE page,
where four knobs set how far each creature improvises on its own loop: its own notes, in its own order, at the
loop's own times, with the loop as you played it coming back every so often. Two new progressions, WANDER and WANDER
FAR, walk a new way each time round and always come home. Turned to 0, everything plays exactly as before. It passes
its checks here (the player's 896, the simulator's seven scripts), and on 7 December 2026 it played on a real FM-1
(all four parts improvising at 10: load 47 %, no audio block late). It is the release before 1.8.

Version 1.6, made from the wishes of the second playtest ("Changes in 1.6"): a lead
that sings like the PO-128's (the vibrato waits, the first knob says how long), six ways to slide, thirty Mega Drive
FM sounds taken from real game patches, a louder bass, sounds that keep their knobs, sections chained in an order
with repeats as on a Pocket Operator, the four levels on the setup page's knobs, a creature for every sound, a
picture for every effect, and a hat party. It is the release before 1.7.

Version 1.5, from the first playtest ("Changes in 1.5"): every
sound has four knobs of its own, new chip and Mega Drive FM sounds, eleven chord changes on the eleven black keys, a
note editor, a loop length you can set, progressions of up to eight chords, creatures that show their knobs and earn
hats, and a scene for each section. It passed its checks here and in fm1-base's simulator, ran in the FM-1 emulator,
and is the release before 1.6. Version 1.4.1 was the release before it. Version 1.0 was installed on a real FM-1 on 4 December 2026 and played there, by hand and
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

## Changes in 2.6.1 (IMPROVISE plays the player's own steps)

- **IMPROVISE plays the player's own steps, every one of them.** The manual says that every two notes in a row of a
  part that improvises are two the player played in a row. That was not quite so: over a progression the bass and the
  lead preferred a note of the chord to one the player had played next (on 96 made-up loops, 6 steps in a hundred at
  IMPROVISE 6 and 20 at 10 were not the player's), a layer taken back was still listened to, and every other time a
  loop started over, its first note came after one it had never followed. None is left now. The three reasons and what
  mends them are in `app/fl_seq.c`: what fits worst weighs a quarter of what fits best (`imp_weigh`; the ear forgets
  what came before when nothing after it fits a quarter as well), a note taken back is not there (`imp_next`,
  `imp_prime`), and a part leaves the loop only where it is back on it, by the player's steps, before the time round is
  over (`imp_home`). At 0 the loop is what it was, note for note; a song kept with IMPROVISE up improvises anew. The
  drums choose as they did. The VIBE FM edition has it since 2.10.4.
- **Checked**: `sh fmloop/build.sh check` passes; `test/seq_test.c` plays eight tunes over a progression, half with a
  layer taken back, sixteen times round each: 5,392 steps, none that is not the player's (258 before). In the emulator
  (fm1-emu, the package itself) a song without IMPROVISE gives 2.6's samples, every one. On a real FM-1 on 29 December
  2026, played by the remote panel with its sound at zero: 19 of 19 checks, no block late, and the first band's worst block took
  45.5 % of the FM-1's time (2.6: 45.8 %). A choice now walks the rest of the loop once more, so busy loops were
  measured too (`test/dense_loops.py`: four one-bar loops of 135, 90, 12 and 90 notes): with every part's IMPROVISE
  at 10 a block took 2.7 to 2.8 ms of its 5.8 on average and 84 % at worst, none late (at 0: 2.7 ms and 53 %); in the
  emulator the worst block is 3 % longer than 2.6's.
- **A limit that is as old as IMPROVISE, and not mended here**: a part that improvises reads its whole loop each time
  it asks for a next note, about 3 µs a note, up to six times a block. That fits up to about 150 notes a loop. With 450
  notes in the lead's loop (a loop holds 512) and every part at 10, the FM-1 made about twelve blocks a second too
  late, the longest in 14 ms, and the band stutters; in the emulator 2.6 does the same. On the built-in speaker a late
  block is heard before MASTER has been applied to it, at full level whatever the knob says, so keep IMPROVISE low on
  a loop that full. For the same reason `dense_loops.py` with its 450 notes is for the emulator, never for an FM-1
  whose speaker can be heard: MASTER at 0 does not silence a late block.

## Changes in 2.6 (four more drum kits)

Four kits after the thirteen, on the FM-1 alone (the VIBE FM edition stays as it was entered). They are made by the
chip voices the other kits use, no samples, so they cost no flash to speak of and no more of the FM-1's time than
CHIP KIT does. No control has moved. A song keeps the kit it had: the new ones come after MOTAVIA KIT in the list
(DRUMS chosen, PRESET turned to the right).

| Kit | Its sixteen drums, on the white keys from the left | Knobs |
| --- | --- | --- |
| 808 KIT | KICK, LONG KICK, SNARE, CLAP, RIM, HAT, OPEN HAT, MARACAS, LOW TOM, MID TOM, HIGH TOM, CYMBAL, COWBELL, CLAVE, LOW CONGA, HI CONGA | LENGTH, TONE, PITCH, DRIVE |
| LATIN KIT | KICK, SURDO, TIMBALE, CLAP, CLAVE, CABASA, GUIRO, MARACAS, LOW CONGA, MID CONGA, BONGO, CRASH, COWBELL, AGOGO HI, AGOGO LO, SLAP | PITCH, LENGTH, SNAP, TONE |
| QUEST KIT | BASS DRUM, TIMPANI, SNARE, CASTANET, WOODBLOCK, TRIANGLE, TRI OPEN, TAMBOURIN, LOW TOM, MID TOM, HIGH TOM, CRASH, ANVIL, SWELL, CHIME, TAM TAM | TONE, LENGTH, PITCH, PUNCH |
| SID KIT | KICK, THUD, SNARE, CRACK, TICK, HAT, OPEN HAT, FIZZ, LOW TOM, MID TOM, HIGH TOM, CRASH, BELL, LASER, POWER UP, JUMP | PITCH, LENGTH, BITS, CRUNCH |

- **808 KIT**: a sine for a kick that goes on (LONG KICK: half a second), two detuned squares for the cowbell, the
  hats two operators far from whole numbers with noise, as the box's six squares through a high-pass sound.
- **LATIN KIT**: hands on skins and sticks on wood. A surdo under the kick, a timbale where the snare is, a cabasa
  and a guiro where the hats are (the guiro's rasp is eight short bursts), congas and a bongo for toms, two agogo
  bells and a conga's slap.
- **QUEST KIT**: an orchestra's percussion, as a quest's overworld and its battles have it. A bass drum and a timpani
  (in A, with its fifth as a kettle is tuned), a field snare, castanets, a triangle damped and let ring where the
  hats are, a tambourine, an anvil, a chime, a tam-tam, and SWELL: a cymbal that swells for half a second before it
  rings, so play it early.
- **SID KIT**: every drum a pulse wave that falls, or noise, hard-edged; the kick and the toms square where CHIP
  KIT's are triangles. Its extras are its games' own: a laser, a jump, a power-up of two notes.
- **Each drum is where the beats expect it** (kick, second kick, snare, clap, rim, hat, open hat, shaker, three toms,
  crash, cowbell), so every beat and every loop plays on any of them.
- **As loud as the others**: all seventeen kits within 0.3 LU of CHIP KIT by the two standard beats (`eng_test`),
  each drum set alone as in 2.5.
- **Four bands bring them** (PLAY held, or PLAY held and SELECT turned): MARCH the QUEST KIT (it had CHIP KIT, which
  CASTLE has), BOSSA the LATIN KIT (SEGA KIT, as SHUFFLE), ONE DROP the 808 KIT (DUST KIT, as BOOM BAP), THUNDER the
  SID KIT (NINJA KIT, as BOSS FIGHT). Each took the place of a kit another band has too, so the eighteen bands now
  play all seventeen kits.
- **Checked**: `sh fmloop/build.sh check` passes (the player's checks are 1,389 with the new ones: seventeen kits,
  MOTAVIA KIT still the thirteenth, each new kit's knobs and level, the four bands and their kits).
- **In the FM-1 emulator**, which runs the package itself: the first band with CHIP KIT is 2.5's sound, sample for
  sample (fourteen seconds, 1.2 million samples), so nothing that was there has moved. With each new kit in CHIP
  KIT's place the band takes the same time within 2 % and is as loud within 0.7 dB.
- **On a real FM-1** (silent, 22 December 2026, µs a block of 5,805; 2.5.2's in brackets): stopped 1,256 (1,256); the
  first band 2,077 to 2,094 (2,078 to 2,097), its worst block 45.8 % of a block's time (46.3 %); the heaviest case we
  have 46.2 % (46.3 %). No block late, nothing crashed, all 19 feature checks. PRESET turned to the right from CHIP
  KIT names every kit up to SID KIT and stays there; the band with each new kit: 808 KIT 2,064 (worst 45.3 %), LATIN
  KIT 2,104 (45.1 %), QUEST KIT 2,064 (44.3 %), SID KIT 2,069 (44.9 %). PICK A BAND brought BOSSA with the LATIN KIT,
  ONE DROP with the 808 KIT and THUNDER with the SID KIT, and REC held the band before. The one longer block a band
  change costs is as it was (63 to 67 % of a block's time; 2.5.2: 59 to 66 %). Nobody has listened to the kits on
  the FM-1 yet.

## Changes in 2.5.2 (STOP is silence whatever is locked; a song that comes back leaves no effect on)

22 December 2026, in the evening. Two faults that players who press anything at random ran into on the bench (15 of
200 before, none of 400 now; `test/app_random_test.c`). No control has moved, and the sound and the time it takes are
2.5.1's:

- **STOP is silence, whatever is locked.** With REPEAT, BOUNCE, SCRATCH or FREEZE locked, the last moment of the band
  played on for good after STOP, as loud as the band (a locked BUILD hissed by itself), and at the next PLAY the old
  moment went on in place of the music; a locked TAPE STOP kept PLAY silent. Such a lock now rests while the song
  stands and takes hold again when there is music to hold ("Effects"). It is what the VIBE FM edition does since 2.10.1.
- **A song that takes another's place leaves no effect on.** With an effect locked, HOME held for the last song (or a
  song from the computer) forgot the lock and left the effect sounding: nothing let it go but that effect pressed again.
- **In the FM-1 emulator**, which runs the package itself: with REPEAT 4 locked and the band stopped, 2.5.1 plays the
  last beat on at the band's own level (-15 dB) for as long as one listens; 2.5.2 is 90 dB down two seconds after
  STOP and silent after four. Without a lock the band's sound is 2.5's, sample for sample (fourteen seconds, 1.2
  million samples).
- **On a real FM-1** (silent, the same evening, µs a block of 5,805): stopped 1,256 (2.5.1: 1,252); the first band
  2,078 to 2,097 (2,070 to 2,088), its worst block 46.3 % of a block's time (46.2 %); the heaviest case we have
  46.3 % (45.5 %). No block late, nothing crashed, all 19 feature checks. With REPEAT 4 locked, STOP leaves the FM-1
  as it is when nothing is locked (no voice, 1,257 µs a block), PLAY is the band again, and the last song brought
  back with HOME names no lock. A kept song comes back in an ordinary block, as in 2.5.1.

## Changes in 2.5.1 (the sound's code runs from RAM: 2.5 in much less of the FM-1's time)

22 December 2026, the same day as 2.5. Nothing to hear and nothing to learn: the sound is 2.5's sample for sample
(fourteen seconds of the band out of the FM-1 emulator's converter, 2.5 against 2.5.1: every one of 1.2 million
samples the same), no control moves, no song changes, and the VIBE FM edition is as released.

- **Why**: each version since 2.2.1 took more of the FM-1's time than its new work explains. On a real FM-1 the
  band's blocks took 2,719 µs in 2.2.1, 3,111 in 2.4 and 3,558 in 2.5, of the 5,805 a block has. The FM-1 runs its
  program out of the flash through a cache of 32 KB, and the code that makes the sound had outgrown it: the FM-1
  emulator, counting as the chip does, saw the first core go back to the flash about 930 times a block in 2.2.1,
  1,480 in 2.4 and 1,860 in 2.5, each time for a thousandth of a millisecond and more. Half of those were in two
  functions of 19 KB each, the voices and the mix with its effects, whose busy stretches fall on the same places
  of the cache and push each other out. Where the code lands in the flash decides how badly, so a build could be a
  tenth slower or faster than one with the same work in it (two builds of the SYNC work, 572 bytes apart, were 320 µs
  apart on the same FM-1).
- **What**: the eight functions that make every sample (the voices, the drums, the room's far half, the mix, the
  effects, the limiter: 42 KB) are copied to RAM when the FM-1 starts and run there, on both cores, where nothing
  pushes them out. The emulator's count falls from 1,860 to 168 a block on the first core and from 330 to 2 on the
  second; what is left is the screen's drawing, which is not in a block's time, and about 60 a block in the player.
- **Measured on a real FM-1** (silent, 22 December 2026, µs a block of 5,805, each after a fresh start): stopped
  1,252 (2.5: 1,352); the first band 2,079 (3,558); its worst block 46.2 % of a block's time (72.5 %); with
  layers, SSG-EG and BAND LFO locked and RATE CHIP, the heaviest case we have, 45.5 % (74.6 %). No block late.
- **A fault mended that every version since 2.2 had**: with a computer listening on USB, bringing the last song
  back (HOME held with nothing in the song) or sending a song from the computer stopped the FM-1 for five to six
  seconds, and the computer lost its MIDI port to it. The song put in place starts its clock at nothing; MIDI out
  took that for a clock gone all the way round and had 26 million ticks to send, inside the sound's own time. A
  clock that steps further than it can in a chunk is now a new song's, and no tick is sent for it. Found in this
  version's own run on a real FM-1 (the kept song brought back with the computer attached) and seen again in the
  FM-1 emulator in 2.2.1, 2.4 and 2.5. The app's test now holds HOME with a computer listening and counts the
  clock's ticks. Without a computer there was no fault.
- **Where the memory came from**: fm1-base keeps a canvas of 240 by 144 pixels for an app to draw on (69 KB).
  FMLOOP draws on its own and used that one for nothing but its name at the start and the system's lines of text,
  64 rows at the most. It is 64 rows now, and the 38 KB given back hold the code. 19.8 KB of the FM-1's 475 KB are
  free (2.5: 23.8), 8 KB of them kept spare as before.
- **For whoever builds it**: `FL_SND_RAM`, `FL_SND_FAR` and `FL_SND_INL` in `app/fl_engine.h` mark what runs from RAM,
  how the flash's code calls it, and the nine small helpers both sides use (part of each caller). `app/fm1.toml`
  asks for them with `-DFL_SND_IN_RAM=1`; the simulator, the tests and the VIBE FM edition see none of it (their
  sources are the same text after the preprocessor). fm1-base's own check reads the image's disassembly and stops
  the build if code in RAM calls code in the flash. A new helper used by the sound's code needs one of the marks.

## Changes in 2.5 (a new room, a master that keeps the kick off the band, levels set again)

The third of the improvements kept for after the contest (22 December 2026). All of it is in the FM-1 edition's
sound; no control moves, no song changes, and the VIBE FM edition is as released (built from this tree it makes the
same code and data, byte for byte).

- **The room**: FINGERPAINT's, eight delay lines through a Householder matrix where FMLOOP had four. The old room
  rang on a few notes (A, C sharp, E, G sharp and C stood 8 to 12 dB over the rest), so how much room a band had
  depended on its key: its share of the music swung 5 dB from one key to the next. The new one's swings 1.6 dB. It
  is as loud as the old one where that can be said: its share of a whole band (chords, lead, bass and drums through
  four chords) is the old room's within 0.1 dB as the mean of the twelve keys, and its answer to a click or to noise
  within 0.6 dB in every octave from 125 Hz to 4 kHz, at every SIZE and TONE. Its tails are as long (0.9, 1.3 and
  3.3 s to 30 dB down at SIZE 0, 5 and 10). It runs at half the rate on 16-bit lines scaled chunk by chunk: less
  memory than before, and a quiet tail keeps all its length. SHIMMER, WASH and the eight spaces are as they were.
- **The master**: until 2.4 the whole music went through one soft limit, so each kick bent the bass and the chord
  under it. Now the bass and the drums are each saturated on their own, the chords and the lead are left clean, and
  the sum ends in a limiter that sees 0.7 ms ahead: it turns the music down just before a peak and lets it back up
  over 80 ms, with no clipping at all. Measured with a bass note and a chord held and a kick every half second, in
  the tenth of a second after each kick: what the kick adds that is not the kick or the notes fell from 3.8 to
  5.2 % of the held notes to 0.1 to 0.8 % (2.1 % under the loudest sampled kick); the price is that the notes dip
  0.4 to 2.8 dB for that moment, as a pumping compressor would have them. The eighteen bands at full INTENSITY are
  0.3 LU quieter than 2.4 (-11.1 LUFS for -10.9); the limiter takes at most 4 dB off the loudest of them and nothing
  off two. Sound reaches the output 0.7 ms later than before (a key to its sound: 12.7 to 14.6 ms in the player's
  model, for 12.0 to 13.9).
- **The sounds' levels**: each chord and lead sound had been set to its part's loudness by one chord, A minor, or
  one note, A: the very notes the old room rang on. A sound with much room in it read louder than it is anywhere
  else, and a dry one a little quieter. Each is now set by the mean of the twelve keys, through the new room, and
  the nineteen chord sounds and twenty-five leads are within 0.1 dB of their part's level (they were up to 1.5 dB
  out: STRINGS, SPARK PAD, PULSE PAD and GLASS come up 0.9 to 1.5 dB, PLUCKS down 1.0).
- **The kits**: matched again through the new room and the drums' own saturation: all thirteen within 0.3 LU of
  CHIP KIT (DUST KIT had drifted 1.3 LU over).
- **Twelve drums at the level they were meant to have**: the check that sets a drum's level played a kit's sixteen
  drums one after another, and read each with the last one still ringing under it. Heard alone, twelve were out by
  more than the check allows. The tabla's GONG, after its long TUN, was 8 dB too quiet; the cowbells of CHIP, SYNTH
  and SEGA KIT and METAL KIT's BELL and SWEEP 3 to 4 dB; the tabla's SHAKER, GE BEND and CHIME 2 to 3 dB; CHIP
  KIT's RIM and SEGA KIT's ZAP 2 dB; and SYNTH KIT's RISER was 1.6 dB too loud. Each is at its place now, and the
  check plays every drum alone.
- **BLEND** (the lead): its pulse is a fifth narrower, so the BLEND knob has further to go from the triangle (3.6 dB
  end to end, where it did 3.0, the least that is heard). As made, nine parts triangle, it sounds as it did.
- **The readout** (a computer asking over USB) ends its first line with `lim`, the lowest the limiter went since it
  was last asked, in thousandths.
- **Checks**: the sound's checks measure what they name. A sound's level is also read as the mean of the twelve
  keys; the lead's vibrato and slides are read without the echo and the room (a room turns a vibrato into a swing of
  level, and its tail pulls at the count of a note's pitch); each drum is played alone; and FAT, which pulls a Mega
  Drive sound's four operators a few cents apart, is held to the floor of the jobs that move pitch (2 dB), as DETUNE
  is: it had read over 3 dB on the plucked sounds only while the old room rang on the test's own chords.

## Changes in 2.4 (the chip's SSG-EG and its LFO)

The second of the improvements kept for after the contest (14 December 2026): two effects that work inside the
voices, as the Mega Drive's YM2612 does, in the pool on the FM-1 (twenty-six effects now). No control moves and no
key's effect changes: they are on SELECT, round the pool, as any effect is. The VIBE FM edition is as released (built
from this tree it makes the same code and data, section for section).

- **SSG-EG**: the chip's SSG-EG envelopes, which none of the games' sounds FMLOOP takes its Mega Drive patches from
  switch on, so it is new to every one of them. SHAPE is the chip's eight, in its order (its register's 8 to 15):
  REPEAT, ONCE, SWAY, ONCE BACK, RISE, SWELL, SWAY UP, RISE CUT. RATE **CHIP** runs it as the chip does (the shapes'
  rules are Nuked-OPN2's, the cycle-exact model of the YM2612): with it on, an operator's decay and release run four
  times quicker, and when its level is 48 dB down the shape acts: it begins again with a new attack (REPEAT and RISE
  also from the operator's own start), turns round (SWAY, SWAY UP), holds at the top until the key is let go (ONCE
  BACK, SWELL) or is gone (ONCE, RISE CUT); the four rising shapes are the same envelopes turned upside down, and a
  key let go releases from the level that is heard. So each Mega Drive sound has a pace of its own, quicker on high
  notes. **2 BARS** to **1/32** run it in time instead: the four that repeat keep to the song's bars and beats, the
  same on every note (BAR and 2 BARS are the meter's bar, so three beats in 3/4); the four that run once count from
  the note's start, or from when the effect came on if that was later. WHERE: **LEVEL** (the operators you hear),
  **TONE** (the operators that bend them: the brightness moves, not the level), **BOTH**. A sound that is not the
  chip's takes the shape on its level (half as deep for TONE). The drums are left as they are.
- **BAND LFO**: the chip's one LFO, on every note of the bass, the chords and the lead at once, as the chip has one
  for all six of its voices. SPEED: its eight, 3.98 to 72.2 Hz (the last two growl). VIBRATO: its eight pitch depths
  (PMS), 3.4 to 80 cents either way, a sine. TREMOLO: its three level depths (AMS), 1.4, 5.9 or 11.8 dB, a
  triangle, on the TONE (the bending operators) or the LVL (the ones you hear); a sound that is not the chip's takes
  it on its level (half as deep for TONE). It is the band's, all at once and on a key; the CHIP LFO knob that
  thirteen sounds have stays each part's own, and the two add up.
- **Songs**: a key's SSG-EG or BAND LFO is kept with the song, as any effect is. A version before 2.4 loads such a
  song with that key's effect as it came.
- **Their pictures**: SSG-EG dims and lights the stage in its own shape and pace, and BAND LFO sways the whole
  picture, row by row (and dims it with its tremolo).
- **Checks**: new checks of the engine, measured: at 80 CENT a note swings 81 cents; at LVL 11.8 its level swings
  10.1 dB; REPEAT at 1/4 falls 44 dB through each beat (CASINO ORGAN held) and starts each beat as loud as the last;
  ONCE is silent after its beat while the key is still down; 2 BARS in 3/4, synced a block at a time as the player
  does, falls 44 dB over its six beats and is back up on the bar line after them; at the chip's pace VANIA HARP held
  starts again 9 times in two seconds; let go, everything is silent and no voice is left. Both effects at every
  corner of their values and while their knobs turn, with the others, as every effect is checked. Two new pictures
  from `view_shot` (40 and 41). Everything else passes as it did.

## Changes in 2.3 (layers that fade, an erase head, PICK A BAND)

The first of the improvements kept for after the contest (14 December 2026). All three are the FM-1's own: the VIBE
FM edition is as released (built from this tree it makes the same code and data, section for section; only its debug
notes differ).

- **FADE: layers that fade like tape** (the setup page, after LOOP: OFF as it comes, 1 to 10). Each layer begun
  while FADE is on (REC going round again, KEEP) pushes every older layer of its loop back a step: each newer layer
  that pushed leaves an older one (1 - FADE/10) of its level. Nothing is written over. A note's level is worked out
  each time it plays, from the layers that are there and which of them pushed, so REC held brings the older layers up
  again, FADE OFF brings every layer back as it was played, and a layer recorded while FADE was OFF pushes nothing.
  Under -40 dB a layer is no longer played, and one still that far down with the newest layer taken back goes for good
  as the next layer begins: a loop's 512 notes are kept for what can be heard. The level goes with every way a loop's
  note sounds (a drum, a note, a chord's strum or arpeggio, the lead's style, a move, the echo's repeats), on top of
  its velocity, so a layer can fade all the way, which a velocity cannot (a soft note keeps a third of its level);
  MIDI out sends it as soft as it sounds. The lanes draw a layer a step back in its part's darker colour, one far back
  dim, one gone not at all. The song keeps FADE and which layers push ("FD" at its end: 4 bytes, and 33 for each loop
  that has any); a song of 2.2.1 or older loads with FADE OFF. When a loop's layer numbers run out (250 layers begun),
  they are now numbered again from 1, each as far back as it was; before, they all became one layer.
- **The erase head** (FX held, REC pressed). For as long as REC is down (FX may be let go once it is), the chosen
  part's notes go as the playhead passes them: the screen says ERASING and REC flickers, then ERASED. While recording,
  what you play meanwhile stays, as a looper's REPLACE: the head takes the old notes, not the new, so holding it down
  for a pass while you play swaps the part's loop for what you played. REC held then brings back what the head took
  (ERASED NOTES BACK), and REC held again takes back the layer played over it. The next layer begun, or a wipe, lets
  what it took go for good. A section that shares its loops with another gets its own copy first, as with any change.
- **PICK A BAND** (SELECT turned while PLAY is held). The eighteen bands in their order, from the one that waits or
  plays, round from THUNDER to CASTLE; the one you stop on comes in as a NEW BAND does (at the next bar line with a
  fill up to it; in a count, at once). Back on the band that plays, nothing waits. PLAY let go then neither stops the
  song nor deals a band. NEW BAND's deck is for a surprise; this is for when you know which one you want.
- **The setup page moves**: twelve rows now, so the list moves up to show HAT PARTY when it is chosen.
- **The VIBE FM edition's build** (`vibe/build.sh`) puts `FL_VIBE` at the head of FMLOOP's headers as well as its
  .c files, so that `vibe/main.c` sees FL as the player it is built with has it (the FADE row and 2.3's fields are
  the FM-1's alone).
- **Checks**: 84 new checks of the player (1,353 in all): FADE's levels heard layer by layer, taken back and brought
  back, OFF and on again, kept with the song, gone layers let go, layers numbered again, a bass's level and its MIDI
  velocity; the erase head over half a bar, while recording, and before a wipe; PICK A BAND on, back, round, from a
  deal and in a count. A simulator script, `app/tests/11_layers.txt` (FADE heard at half and back, the head erasing a
  bar and REC held bringing it back, a band picked), and five new pictures from `view_shot` (the FADE row, the
  twelfth row, three layers fading, the head erasing, after it). Everything else passes as it did.

## Changes in 2.2.1 (the speaker's voice in less time)

2.2 was installed on a real FM-1 on 13 December 2026 and measured there: the first band's worst block of sound took
61 % of the time a block has, where 2.1's took 49 %. About half of that rise was the speaker's voice, so 2.2.1 makes
the same sound in less time:

- **The voice keeps its state in registers** (`app/spk_voice.h`, its second version). The block it runs over is a
  float pointer too, so the compiler had to read the whole voice back from memory after every sample it wrote. Now
  every value that lives from sample to sample is a local for the length of the block, stored back at its end: the
  same arithmetic in the same order, the same samples, bit for bit.
- **One pass for a block that is all speaker** (`spk_voice_lr`): the render's block is folded to mono, voiced, set
  to MASTER and written to both channels in one go, with no buffer between. Only the few blocks of a crossfade (the
  jack plugged in or out, a computer starting or stopping a USB recording) go the longer way.
- **A unit of its own** (`app/fl_spk.c`), built at -O2 as the sound's other code is; in 2.2 the voice was in
  `app.c`, which the FM-1 build compiles for size.
- **Measured on a real FM-1** (13 December 2026, its sound at zero, the first band; 2.2, 2.2.1, 2.2, 2.2.1 in
  turn, twice 20 seconds each). While the band plays on the speaker, 2.2.1's blocks took 2,710 to 2,728 µs on
  average against 2.2's 2,897 to 2,914, about 186 µs (3.2 % of the block) less, and its worst block 3,394 to
  3,458 µs (58.5 to 59.6 %) against 3,533 to 3,674 (60.9 to 63.3 %). Stopped it saves 52 µs a block, and with a
  computer recording the USB audio, when the voice does not run at all, 121 µs: most likely the code's new layout
  in the flash. Nothing ran late in any round.
- **The same sound.** The crossfades are 2.2's, sample for sample; once the voice is all of the sound it now is all
  of it (2.2's share stopped just short of it, at 99.9993 %), so the two differ by at most 95 of 8,388,000 (-99 dB). The
  checks print the same numbers as 2.2's: under 150 Hz 20.0 % of the sound in headphones, 0.9 % on the speaker,
  and at full volume a peak of 0.890.

## Changes in 2.2 (a new band, MIDI out, the speaker, the song on the computer)

From the refinements of 13 December 2026 (what the other firmwares and fm1-base had learnt since 2.1):

- **NEW BAND: PLAY held** (both editions). Eighteen bands, each a beat, a bass line, a way for the chords to play,
  a progression and a kit that go together (CASTLE, HOUSE, DISCO, ROCK, BOOM BAP, BREAKS, HALF TIME, SHUFFLE, TRIBAL,
  RUSH, GALLOP, NEW JACK, MARCH, TAIKO, BOSS FIGHT, BOSSA, ONE DROP, THUNDER), dealt like cards: each once before any
  comes again, never the one playing. Playing, the new band waits for the bar line, with a fill up to it when the
  drums play ("NEW BAND: TAIKO", "FROM THE NEXT BAR"); stopped, it is there at the next PLAY. A part with a loop of its
  own keeps it. REC held brings the band before back ("LAST BAND BACK"), again the new one; on a band still waiting
  for its bar line, it does not come ("THE BAND STAYS"). PLAY tapped while the song plays now stops it as PLAY comes
  up, so holding PLAY never stops the song first.
- **MIDI out over USB** (above, "MIDI"): the band as heard on four channels, the clock with START and STOP, each
  message at its sound's millisecond.
- **The speaker's voice.** PIKOVIBE's (its 4.2): with the jack empty, the mono mix is taken out under 270 Hz (where
  the speaker plays nothing), its bump at 590 Hz halved, made 7 dB louder, and limited 1.45 ms ahead only where the
  volume would make it clip, so at full volume no sample goes over -1 dB. In the checks the energy under 150 Hz falls
  from 20 % of the sound to 0.9 %. Headphones, and a computer recording the USB audio (it takes what FMLOOP makes),
  get the sound exactly as 2.1 made it; the voice comes and goes over a few milliseconds when the jack changes.
- **The song and the arps as files** on the computer (above, "The song is kept"), through fm1-base's companion
  services.
- **fm1-base a62027d** (felucca-bsp 135fe4b): the boot guard read safely (the pin before could drop an FM-1 into its
  update mode when two firmwares were installed in turn without a power-off), a missed byte on the TRS MIDI input,
  USB audio through flash writes.
- **Checks**: two new simulator scripts, `9_new_band` and `10_midi_out`, both passing on fm1-base's own simulator
  too; the player's NEW BAND checks (41) and the VIBE edition's; app_test's MIDI out, speaker and files sections;
  `tools/fm1_companion.py` against the simulator wrote a song and the arps over fm1-base's own protocol and read
  them back the same.

## Changes in 2.1 (INTENSITY)

The VIBE FM edition has had INTENSITY since its 2.6.0 (10 December 2026): one control that builds the band up from
the kick alone, the way a DJ or a live band does. The FM-1 edition was compiled without it; now both editions run
the same code for it (fl_seq.c), and the FM-1 gets its own controls and screen for it.

- **SEQ held, SELECT turned**: INTENSITY, a layer a click (KICK, SNARE, HATS, BASS, BASSLINE, CHORDS, LEAD, ALL).
  SELECT without SEQ is still the tempo. A turn while SEQ is held makes letting SEQ go no tap (no section change).
- **A pedal**: CC 11 sets it, heel to toe; CC 121 (RESET ALL CONTROLLERS) brings all of it back.
- **The screen**: the level for a moment as it changes; while the band is thinned, `INTENSITY BASS` (or whichever
  level) in gold at the stage's top left, kept clear of the chord's bubble; the parts taken out wait with their
  eyes shut, their names and lanes dim. SEQ's page names it: `TAP 2+: A CHAIN   SELECT: INTENSITY`.
- **The screen reader** says the level as it settles, and "INTENSITY CHORDS" (or whichever) in where things stand
  while the band is thinned.
- **The same sound at ALL.** The seven simulator scripts, recorded on 2.0 and on 2.1, are the same byte for byte
  (3 minutes of sound), and so are their screenshots but for SEQ's page, whose bottom line now names INTENSITY. The
  VIBE FM edition built from this code has the same code and data as 2.8.0, byte for byte.
- **Checks**: a new simulator script, `8_intensity` (the levels, the hands over a thinned band, SEQ let go after a
  turn, the tempo still on SELECT, the pedal and RESET ALL CONTROLLERS, the screen reader, a restart at ALL).

## Changes in 2.0 (two cores, stereo, kits)

From the adversarial review of the three FM-1 firmwares (10 December 2026): FMLOOP made all of its sound on one of
the FM-1's two cores, at 80 % of a block at the heaviest with nothing to catch a block that ran late; its mix was
mono; its kits were far apart in loudness; the 4-bit triangle folded back as a buzz; and a silent FMLOOP worked
harder than a playing one on a computer without flush-to-zero.

- **Both cores.** Each part (its voices and its own treatment: PUNCH, CRUNCH, the bass's harmonics, the chords'
  chorus...) and the first half of the room go, chunk by chunk, to whichever core has less to do (fm1-base's
  `cpu2`, with `cpu2_fallback` so that a unit whose second core fails plays on with one). Every part writes only its
  own arrays and the first core adds them up in a fixed order, so the sound is the same, sample for sample,
  whichever core made what, and the same as one core's: the engine's test renders a band five ways (one core, the
  second core first or last, a job dropped, a job not taken) and compares them. The room is split where it can be
  exactly: its delay lines are read at least 1117 samples after they are written. The heaviest band strummed: 80 %
  of a block on the real FM-1 in 1.9, 68 % now, which leaves the quarter of a block the design asks for (in the
  emulator 53 % went to 35 %: the real second core gains less, as it shares the first one's cache and flash).
- **When a block runs long anyway** (over 90 % of its time), one voice fewer may sound (the oldest goes first, never
  fewer than eight), and one comes back every 3 s once the load is under 65 %. The readout says how many may sound.
- **Stereo.** In headphones each part and each drum has a place: the bass, the kick and the snare in the middle, the
  chords a little left and the lead a little right, the hats and the cowbell right, the shaker and the crash left,
  the toms from left to right; and the echo's repeats go from side to side. A place is a gain of 1 - x on the left
  and 1 + x on the right, so left and right added up are what the mono mix was. On the FM-1's speaker (nothing in the
  jack) the width is 0, which is 1.9's mix sample for sample: one speaker has no sides to give, and nobody has yet
  measured whether it plays their sum or one of them. A recording over USB with nothing in the jack is the speaker's
  mix: put headphones in for the stereo. The width glides when a plug goes in or out.
- **The kits as loud as one another.** Each drum was set by its peak, and a long kick or a ringing bell at the same
  peak is far louder than a short one: on two standard beats the kits were 9 LU apart (TABLA the loudest, SONIC the
  quietest). Each kit now has its own level, measured (ITU-R BS.1770) against CHIP KIT's, which is unchanged: all
  thirteen are within -0.5 to +0.3 LU of it. A quiet kit comes up 2.5 dB at most, so that its peaks stay below the
  others'.
- **FOUR BIT and TRI BASS**: the console's sixteen-step triangle keeps its steps, but each is band-limited, and from
  F5 to F6 they fade into a plain triangle, which is all of them that fits under half the sample rate. The buzz that
  folded back was 24 to 37 dB under the note from C4 to G6; now 46 to 78 dB.
- **Quiet when silent.** Two places (the output's soft limit and the DUCK follower) made denormal numbers once the
  sound died away; a computer without flush-to-zero took 43 microseconds a block to make silence, now 14.
- **The first PLAY's hint** ("KEYS PLAY OVER IT, REC LOOPS IT") was cut by the chord's bubble; it goes under it.

## Changes in 1.9 (forms, space, sounds, kits)

The wishes Evan sent after 1.8 (arpeggio shapes from game music, a shimmer, more scales, "keeps starting with stuff
on the tracks already that doesn't make sense"), worked out in the design doc "FMLOOP: arps, sequences and
game-music forms", and his playtest of 1.8.

**The arps and the forms**

- **Three new styles** for the chords and the lead: **SHAPES** (SHOUT, HOP, BUILD, ARROW, ARROW 2, WAIT,
  BUMP, HORROR, PRELUDE, PEDAL, SEQUENCE: each knows where it is in its phrase of 1, 2 or 4 bars), **EUCLID** (HITS
  over 2 to 16 STEPS, TURN, RATE) and **PATTERN** (a dice-rolled run of 2 to 16 steps, the MiniFreak's rule, kept as
  places in the chord; SPICE adds rests, octave jumps and longer or shorter notes). ORDER gains **WALK** (next 50 %,
  stay 25 %, back 25 %).
- **FEEL and ECHO rows** (ARP held, PRESETS): GATE, SWING, MUTATE (the figure drifts by the MiniFreak's odds and comes
  home on the DICE page's RETURN), ACCENT; and the NES echo voice, DELAY (OFF as it comes), LEVEL (0.64, the games'
  median), PITCH, REPEATS. Measured over 156 tracks of ten NES games' music, played back from their own code.
- **LATCH**: tap ARP while holding the lead's keys and they play on. A drum fill doubles the arps' rate for its bar.
- **Your own arps, U1 to U8**: ARP held + SAVE keeps the arp as it plays (style, values, FEEL and ECHO rows, PATTERN's
  run and MUTATE's figure) in the FM-1's flash for every song; they follow the built-in styles in the list, and a song
  that uses one keeps its own copy.
- **KEYS = CHORD** (setup page): the white keys play the scale with the sounding chord's own notes in it, and the
  eleven black keys are moves: GRACE, SLIDE, 3RD, 6TH, OCTAVE, HOP, TRILL, FALL, ECHO, PEDAL, FLAT. Hold one, or tap it
  twice to latch it; moves of different kinds add up; HOME lets them go; a loop keeps each note's moves.
- **Ten more scales** (MAJ PENTA, MIN PENTA, BLUES, LOCRIAN, MELODIC minor, PHRYG DOM, HUNGARIAN minor, DOUBLE HARM,
  HIRAJOSHI, IN SEN), **four more progressions** (MINOR FOUR, PEDAL RISE, SLASH WALK, GRAVITY) and **two bass lines**
  (PEDAL, APPROACH).

**The space**

- **The SPACE page** (GLO a third time): a tempo echo and a room (four delay lines and two all-passes) that the four
  parts share. Row 1 ECHO TIME, REPEATS, ROOM SIZE, SHIMMER (an octave-up voice fed back into the room); row 2 ECHO
  TONE, WOBBLE, DUCK (the echo bows out while the lead plays), ROOM TONE; rows 3 and 4 each part's echo and room
  send, as the sound made it at 5, ROOM ONLY at the top. PRESETS turns through eight spaces, AS MADE to CLEAR ARPS.
  The ECHO and WASH effect keys throw into the same echo and room.
- **DICE page, HOME held**: every die back to 0 at once, the arp styles' DICE and SPICE and both MUTATEs too.

**The start**

- **The FM-1 starts with a new song**, so nothing plays that you did not put there. The last song is kept: HOME held
  brings it back until you record something new.
- **PLAY first plays the band.** On a machine just switched on (on the VIBE FM, a first open), the first PLAY brings
  in the drums, the bass and the chords on a progression, and the screen says PLAY: THE BAND before it. REC first, a
  style or a progression chosen first, or HOME held: no band, as before.

**The sounds, the basses, the kits**


Evan's playtest of 1.8: "the bass could still use some work", "some of the parameters for sounds seem a bit lazy,
like repeats just tossed in that don't do much", "the drum kits could use a bit more variety".

- **Every knob measured** (`test/knob_check.c`): each knob turned end to end, the change in the sound's spectrum
  measured. In 1.8, 72 of 280 knobs changed the sound by under 3 dB (VANIA FLUTE's FEEDBACK, VANIA HARP's BRIGHT,
  WING STRINGS' LENGTH did nothing at all). Now 0 of 332: `build.sh check` fails on a knob under its floor.
- **No echo or room on a sound's knobs**: the SPACE page sends each part to the echo and the room. In their place,
  new jobs: PUNCH (the attack's thump), PLUCK, FAT, CHIP LFO (the chip's own vibrato and tremolo), GRIT (the
  YM2612's ladder distortion), TIMBRE (an operator's multiple), WEIGHT (a sine under the note), BREATH (wind and a
  chiff), VARY (each note a little different, as played by hand). VIBRATO, MOTION, SLIDE and DETUNE reach further.
- **The bass on a small speaker**: under 250 Hz the FM-1's speaker gives little, so a bass was 6 to 10 dB under the
  lead there. Each bass now adds the harmonics that make the ear hear its note (as a phone speaker plays a bass), and
  every bass is levelled by its riff's loudness (`test/bass_cal.c`): all at -11.3 LUFS on headphones, within 4 dB of
  each other through a small-speaker model (were 11 dB apart).
- **Nine new basses** (at the end of the list, so a song keeps its own): JOKER BASS (Batman: Revenge of the Joker),
  SHINOBI BASS (Shinobi III), SPARK BASS (Sparkster), RISTAR BASS (Ristar), each the game's patch register for
  register from its VGM rip; 808 BOOM (a sine that drops into the note), REESE (two detuned saws), SID BASS (pulse
  width swept through a resonant filter), DPCM BASS (the NES delta channel: 7 bits, steps of 4/127, its 16 clock
  rates on RATE), WAVE BASS (the Game Boy's wave channel: eight 32-step, 4-bit shapes on SHAPE).
- **Two new drum kits**, made by the firmware like every sound: TABLA KIT (the bayan's GE that bends up, the
  dayan's ringing NA, TIT, TE and TUN, dhol, dholak, ghungroo bells, manjira, a gong) and METAL KIT (pipes, sheets
  and tubes struck, two operators at ratios that are not whole numbers; a kick driven by its index).
- **Six kits of the games' own drums** (both editions): SONIC KIT, RAGE KIT, GUNSTAR KIT, SHINOBI KIT, NINJA KIT
  and MOTAVIA KIT, 46 samples cut from the games' sound drivers by `tools/dac_kits` and played as the Mega Drive's
  DAC played them, at each game's own rate, through the console's output filter. PITCH, TONE, PUNCH, CRUNCH and
  DRIVE in six different sets; each kit's other slots play a synth kit's drums. They cost no more than the synth
  kits.
- **Nine new beats** (RUSH, GALLOP, NEW JACK, MARCH, TAIKO, BOSS FIGHT, BOSSA, ONE DROP, THUNDER) and **four new
  fills** (LIFT, GAP, CLAPS, HITS). The beats' turn into every fourth bar was the same three snare hits in every beat;
  now most beats have their own, and land on a crash, an open hat or nothing.

## Changes in 1.8 (strums and arpeggios)

- **Chords styles**: BLOCK, STRUM, PICK, STAB, ARP, CHIP (were BLOCK, STRUM, ARP, UP DOWN, PULSE, PUSH). **Lead
  styles**: OFF, ARP, CHIP, TWINKLE (were ARP, FAST ARP, TWINKLE, always on).
- **The style page** (ARP held): SELECT the style, K1 to K4 its own four values, HOME off. ARP held no longer turns
  the part's style off; HOME with ARP held does.
- **STRUM, STAB**: twelve rhythms of downstrokes, upstrokes, scratches and damps; the time from string to string;
  six feels. **PICK, ARP, CHIP**: twelve orders, eight rates (two of them a console's frames), one to four octaves.
- **The lead's arpeggiator** plays the keys you hold, and its loop's notes as they come round.
- **The Mega Drive sounds' detune is the games' own.** Checked against the games' VGM rips (`tools/vgm_check`): all
  thirty sounds are their game's patch register for register, but Mega Synthesis stores the detune its own way: all
  thirty had a wrong detune somewhere, 21 of them +3 where the game has 0. Fixed, and the engine's detune now grows with the key as the chip's does.
- **DICE** on every style, varied every two bars by the DICE page's ROLL, HOLD and RETURN.
- **The song** keeps each style's values (a block "SV" at the end); a song of 1.7 opens with its styles mapped to
  the new ones (STRUM as STRUM ONCE, ARP as ARP in eighths, UP DOWN, PULSE as STAB on the beats, FAST ARP in
  sixteenths).
- The screen draws the style on the chosen part's lane (the strokes as arrows, the arpeggio's steps), with the
  playhead; the screen reader says the style and each value ("STRUM FOLK", "STROKE 9 MS").
- New checks: FOLK's strokes in their places, 9 ms from string to string, upstrokes on the top half high to low;
  HUMAN centred; STAB on PUSH; PICK's thumb; ARP up in sixteenths, round again, two octaves; 1/8T and DOWN; CHIP 60
  notes a second on one voice; DICE different per block and the same on replay; HOME on the page; values kept with a
  song; a 1.7 song mapped; the lead's arpeggio from one key, two keys and a loop's note; silence after the stop.

## Changes in 1.7 (the band improvises)

- **The DICE page** (GLO twice): four knobs, how far each part improvises on its own loop (0: as played); ROLL,
  HOLD, RETURN; HOME held two seconds: everything as played. See "The DICE page".
- **WANDER and WANDER FAR**: two progressions after DESCENT in the list that walk a new way each time round and come
  home. Songs keep their progressions by place, so older songs are unchanged.
- **GLO on the setup page** now opens the DICE page; HOME is the way back from both pages (GLO a third time too).
- **Creatures** that improvise step to the beat, throw dice and wear a die beside their names.
- **The song** keeps the DICE page (a block "DI" after the chain); a song of 1.6 opens with every part as played.
- The screen reader says the DICE page ("DICE. ROLL 1", "LEAD IMPROVISE 3").
- New checks: IMPROVISE 0 plays the loop note for note sixteen times round; at 6 every note is one of the loop's and
  191 of 192 note pairs are the player's; the same ROLL plays the same twice, another ROLL differs; RETURN brings the
  loop back on every 4th; the drums keep the one; every WANDER change is one step and each walk starts at home; the
  DICE page is kept with a song and a 1.6 song loads.

## Changes in 1.6 (the second playtest)

What Evan asked for after playing 1.5, and what came of it:

- **"The hero lead still sounds off ... the vibrato I think needs to happen later ... the first control ... whatever
  controls how late the vibrato comes in ... the po-128."** HERO is made again after the PO-128's lead, measured: a
  plain 25 % pulse, dead straight for half a second, then a wide vibrato (about half a semitone either way, nearly six
  times a second). KNOB 1 is VIB WAIT, how late the vibrato comes; then VIBRATO, SLIDE and WIDTH.
- **"Some different ways to do [glide] ... the glide trigger is dependent on something."** SLIDE has six ways: OFF,
  SCOOP (up into every note), LEGATO (only when notes overlap: the 303's and the NES composers' way), STEPS (the same
  in half steps), FALL (away when let go) and ALWAYS. See "The lead sings like the PO-128's".
- **"Link multiple loops together and then play them, kinda like the pocket operators."** A chain of the three
  sections, in any order, with repeats, up to sixteen places: hold SEQ and tap them in turn (see "Sections"). It is
  kept with the song.
- **"Easily control the level of all 4 parts."** On the setup page the four knobs are the four levels, with a MIX
  under the list (FX held still does it from the main page). The levels are kept with the song.
- **"The bass needs to be louder."** The bass sits 3 dB higher in the mix, every sound measured again to its part's
  level.
- **"Kept the settings in between changing presets."** Each sound keeps its knobs as you left it, and the song keeps
  them.
- **"The liven mega genesis ones are right there."** Thirty Mega Drive patches from the Liven Mega Synthesis banks,
  ten each for the bass, the chords and the lead, played by a new voice built like the Mega Drive's YM2612: four
  operators, its eight algorithms, its envelope steps and detune, feedback on the first operator. They were chosen
  from 2,454 by rendering every one (see "Every sound has four knobs of its own").
- **"Each preset had a different little guy."** Every sound's creature has its own colour, something on its head and
  something on its face.
- **"Each punch in effect created a different, relevant, visual effect."** All twenty-four do (see "Effects").
- **"If all 4 guys get their hats something cool happens and it does a neat audio effect ... turn off in global."**
  The hat party: disco sky, a mirror ball, confetti, dancing, and a fanfare up the chord. HAT PARTY on the setup page
  turns it off.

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

