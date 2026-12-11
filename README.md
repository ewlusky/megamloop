# FMLOOP

A chip band in a loop pedal, for the **VIBE FM** and the **FM-1**. Four parts (drums, bass, chords, lead) live on
the screen as pixel creatures. You play, press REC, and keep playing: the loop closes on the bar by itself, and you
stack layers on top or just noodle over it. Chord keys that light up what fits, progressions, sections A, B and C
with fills, odd meters, a Mega Man lead with late vibrato and glide, and punch-in effects you can lock.

![FMLOOP](fmloop/vibe/icon.png)

| Edition | Where | Manual |
| --- | --- | --- |
| **VIBE FM** 2.8.0, with the TAPE (a loop of a guitar or a voice from IN 1), INTENSITY and the rear jacks (CV, GATE, CLK IN) | `fmloop/vibe/` | [fmloop/vibe/README.md](fmloop/vibe/README.md) |
| **FM-1** 2.0 (native, on fm1-base, both cores, stereo in headphones) | `fmloop/` | [fmloop/README.md](fmloop/README.md) |

Both are built from the same player, sounds and picture (`fmloop/app/`). The VIBE FM edition is a `.wasm` made
with the [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk); the FM-1 edition is a `.fwsc` package made on
GitHub Actions.

*Built with the VIBE FM SDK.* The sounds are made by the firmware, except six drum kits played from 8-bit samples.

The rest of this page is LOOPTRON, FMLOOP's forerunner on the VIBE FM: a loop station that records audio on four
tape tracks. Its files are the ones at the top of this repository (`main.c`, `lt_engine.c`), and `fm1/` is its
first FM-1 edition.

## LOOPTRON, the first VIBE FM edition

A chiptune loop station for **VIBE FM**, built with the VIBE FM SDK.

Play a chip voice (or plug in your guitar), loop it, and stack layers on top the way you would on a loop pedal:
drums, bass, a lead with glide and delayed vibrato, chord arpeggios. Every layer is audio on one of four tape tracks,
not a step sequence. Then punch in effects like on a pocket operator, give the tape some age, and cut any loop into
slices you can play from the pads.

*Built with the VIBE FM SDK.* All sounds are synthesized by the firmware. No samples ship with it.

### The first minute

1. **Pad 3** (or select track 3 with **A** and press **REC**): the keys now play **CHIP DRUMS**. Play a beat and press
   pad 3 again. That first loop sets the length; the tempo it makes shows top right.
2. **Pad 2**: **TRI BASS**. Play a bass line over the drums, press pad 2 again. LOOPTRON rounds the take to the first
   loop (a quarter, a half, one, two, three, four … times as long), so it always lines up.
3. **Pad 1**: **HERO LEAD**. Hold long notes and hear the vibrato come in late; play legato for the glide.
4. **Pad 4**: **CHORD ARP**. Hold two or three keys and they arpeggiate.
5. **Hold pads 5–16** to punch effects into the loops. Let go and it snaps back. **Double-tap** one to latch it.
6. Press a track's pad again to overdub on it. **Hold** it a second to undo (hold again to redo).
7. Played something good over the loop without recording it? Select an empty track and press **F2 CAPTURE**: LOOPTRON
   kept it anyway.

No pads? Every step works with the buttons: **SHIFT + F1–F4** are the four tracks, **REC** loops the selected one.
See [Without pads or keys](#without-pads-or-keys-vibe-box-fm-1).

### Controls

Pads 1–4 are the four tracks, like the big buttons of a loop station. Pads 5–16 are the punch-in effects.

| Control | Does |
|---|---|
| **Pad 1–4** | the track: empty → **REC** → **PLAY** → **DUB** → **PLAY** … (pressing also selects it) |
| Pad 1–4 held 1 s | **undo** the last layer (again: redo). During the first take: throw the take away |
| **SHIFT + pad 1–4** | mute / unmute (the track keeps its place). SHIFT + held 1 s: clear the track |
| **Pads 5–16** | punch-in effects while held, several at once (see below). **Double-tap**: latch it (double-tap again: let go) |
| **Keys** | the chip voice of the selected track. Each track has its own sound |
| **A** · **B** | select the track · choose its sound (loads a preset) |
| **REC** | rec / play / dub the selected track (the same as its pad). Held 1 s: undo. **SHIFT + REC**: mute / unmute |
| **SHIFT + F1–F4** | the four tracks, exactly like pads 1–4 (tap, hold 1 s to undo) |
| **PLAY** | all loops from the top (and unmute all) |
| **STOP** | stop everything (SHIFT + STOP twice: clear every loop) |
| **Encoders 1–4** | the four values on the page (on LOOP: track levels; SHIFT: pans) |
| **DATA** | choose the effect for **F5 PUNCH** (on CHOP: choose a slice) |
| **DATA push / ENTER** | latch the chosen effect on / off (on CHOP: play the chosen slice) |
| **F1–F4** | UNDO/REDO · CLEAR · REVERSE · SPEED (1× → 2× → ½×) of the selected track. On an empty track F2 is **CAPTURE** |
| **F5 PUNCH** | the chosen effect while held (double-tap: latch) |
| **F6 / MENU** | SETUP |
| **K1–K6** | pages LOOP · SOUND · ENV · ARP · FX · CHOP (press again: back to LOOP) |
| **◀ ▶** | previous / next track |
| **RETURN** | back to LOOP · **HOME** shows the controls of the page |
| **PEDAL** (switch) | tap: rec / play / dub the selected track · hold 1 s: undo |
| **PEDAL** (expression) | effect depth |
| **Touch** | tap a tab to open it, a track lane to select it, an effect to choose it, the waveform on CHOP to play a slice |
| **Stage** | the four reels and the twelve effects, big (see [The stage](#the-stage)) |

#### Pages

| Page | Encoder 1 | Encoder 2 | Encoder 3 | Encoder 4 | F keys |
|---|---|---|---|---|---|
| **LOOP** (K1) | T1 level | T2 level | T3 level | T4 level (SHIFT: pans) | UNDO CLEAR REVERSE SPEED PUNCH SETUP |
| **SOUND** (K2) | Wave | Glide | Vib delay | Vib depth (SHIFT + 1: vib rate) | as LOOP |
| **ENV** (K3) | Attack | Decay | Sustain | Release | as LOOP |
| **ARP** (K4) | Arp (off, held, major, minor, octave, fifth) | Arp speed | Sweep | Echo | as LOOP |
| **FX** (K5) | Effect | Depth | Tape age (track) | Feedback (track) (SHIFT: drive, FX on) | hold: RPT 1/2 · RPT 1/4 · REVERSE · TAPE STOP · LOWPASS · chosen |
| **CHOP** (K6) | Sensitivity | Slices (auto, 4, 8, 16) | Tune | Length (SHIFT + 1: keys play) | CHOP · KEYS · SLICE · EVEN · PUNCH · SETUP |
| **SETUP** (MENU, F6) | Input (off, line, mic, guitar) | Monitor | After rec (play, dub) | FX on (loops, all) (SHIFT: drive, volume, keys play) | UNDO CLEAR EXPORT SAVE PUNCH BACK |

### The sound

The voice copies how the old game consoles made music, without copying anyone's music: band-limited pulse waves at
12.5, 25 and 50 % duty, the 32-step triangle, a 15-bit noise register (long and "metal" mode), two 4-bit wave tables,
a 16-step volume envelope, and the tricks the composers used to make three channels sound like more: **glide** between
legato notes, **delayed vibrato** that only starts once a note has been held (it restarts with every note), fast
**arpeggios** for chords (60 steps a second, divided by the speed), a pitch **sweep** for zaps and drops, and an
**echo** made of a quieter copy a dotted eighth later. The mono sounds have last-note priority, like a lead channel.

| Sound | | Sound | |
|---|---|---|---|
| HERO LEAD | 25 % pulse, glide, late vibrato, echo | CHORD ARP | arpeggiates the keys you hold |
| PULSE LEAD | 50 % pulse, slower vibrato | OCTAVE ARP | thin pulse jumping octaves |
| THIN LEAD | 12.5 % pulse, wide vibrato | WAVE PAD | 4-bit wave, slow, polyphonic |
| TRI BASS | the triangle bass | WAVE BELL | 4-bit wave that rings out |
| PULSE BASS | short square bass | PEW ZAP | a pitch dive |
| CHIP DRUMS | each key a drum: C kick, D snare, F# closed hat, A# open hat, E F G toms, A crash, C# rim, D# clap, G# pedal hat, B laser | NOISE FX | noise with a sweep |

Every value is a parameter of its track, so the DAW can automate it and the plugin's Editor shows a tab per track.

### The loops

- **Four tracks**, up to 41 s each at 48 kHz (45 s at 44.1, 20 s at 96 kHz), one level of undo/redo each.
- **The first loop sets the length**, free, the way a loop pedal does: it starts and ends where you press. Other tracks
  are rounded to ¼, ½, 1, 2, 3, 4, 6, 8, 12 or 16 times it. If you stop a take early, it records on until the round
  length is full (the ring shows **CLOSING**).
- **Takes start where you heard them.** LOOPTRON keeps the last third of a second of what you play and uses the frame
  the host says you heard when you pressed (SDK 5 `vibe_event_heard`), so a late press does not cut the first note.
  Overdubs are shifted by the output (and input) latency the host reports, so they land where you played them.
- The tail of a take wraps round to the loop's start, so a ringing last note is not cut off.
- **CAPTURE: the take you didn't record.** LOOPTRON listens all the time. While loops play, select an empty track: F2
  turns red and says **CAPTURE**. Press it and the track gets what you just played over the last loop length (as long
  as the longest loop), lined up with the others, as if you had pressed REC before you started. No more "that was the
  good one and I wasn't recording".
- **Unity level.** A loop plays back as loud as you played it (track level 80 %, centre), the way a loop pedal does.
- **Feedback** (FX page, per track) is how much of the loop stays each time you overdub: below 100 % older layers fade
  like on a tape loop.
- **Tape age** (per track) adds wow, flutter, a darker top and a little hiss to that track's playback.
- **Reverse** and **speed** (½× is an octave down, 2× an octave up) per track, in time with the others.
- **After rec**: PLAY (the default) or DUB (keep layering straight away).
- Everything goes through a gentle tape saturation on the way in and a **drive** on the master.

### Punch-in effects

Hold a pad (5–16), F5, the F keys of the FX page, or a tile on the stage. **Double-tap** any of them to latch the effect
(the tile says LATCH); double-tap again to let it go. They work on the loops, so you can play on clean over a stutter
(SETUP → FX on: ALL puts your live playing through them too). **Depth** (FX page, or an expression pedal) shapes each.

| Pad | Effect | Pad | Effect | Pad | Effect |
|---|---|---|---|---|---|
| 5 | REPEAT 1 (beat) | 9 | REVERSE | 13 | CRUSH (bits and rate) |
| 6 | REPEAT 1/2 | 10 | TAPE STOP | 14 | LOWPASS (closes while held) |
| 7 | REPEAT 1/4 | 11 | HALF speed | 15 | GATE (16ths, 32nds with depth) |
| 8 | RISE (a stutter that climbs) | 12 | WOBBLE (warped tape) | 16 | ECHO throw (the tail rings on) |

The beat comes from the first loop: LOOPTRON finds the tempo between 80 and 160 BPM that fits it.

### Without pads or keys (VIBE Box, FM-1)

The VIBE Box has no pads and no keys, and the FM-1 under VIBE FM Link has keys but no pads. LOOPTRON plays completely
without them:

| You want | Without pads |
|---|---|
| rec / play / dub a track | **SHIFT + F1–F4** (track 1–4), or **REC** for the selected track, or the pedal |
| undo / redo | hold REC (or SHIFT + F*n*) for a second, or **F1** |
| mute | **SHIFT + REC** |
| select a track | **A**, ◀ ▶, or tap its lane |
| punch an effect | **DATA** chooses it, **F5** punches it (double-tap: latch), or the five F keys on the FX page |
| play the chip voice | the FM-1's keys, MIDI, or **SHIFT + K1–K6** (the VIBE's play keys, in its key and scale) |
| play slices | F2 on CHOP, then the keys from C3, or DATA + DATA push |

### The stage

Where the host can show a **stage** (SDK 23: the plugin and the web player), LOOPTRON draws a 960 × 540 picture beside
the device: four big tape reels that turn with their loops, the beats of the first loop, and the twelve punch-in effects
as tiles. Click or touch a reel to rec / play / dub it (hold for undo, SHIFT for mute); hold a tile to punch its effect,
double-tap to latch. Each element says which control it stands for (PAD 1 / SHIFT+F1, PAD 5 …). The stage is never
needed: the display and the controls do everything, and it sounds the same without it.

### CHOP: auto-cut slices

K6, then **F1 CHOP** cuts the selected track at its hits (a transient detector; **Sensitivity** sets how many it finds,
up to 16). **Slices** AUTO keeps the hits; 4 / 8 / 16 cut an even grid and pull each cut to a hit nearby; **F4 EVEN**
ignores the hits. On the CHOP page the pads play the slices; **F2 KEYS** lets the keys from C3 up play them on every
page, so you can play your own loop back as a kit and record that into another track. **Tune** and **Length** shape the
slices.

### Getting it out

- **SETUP → F3 EXPORT** writes the loops' mix as a WAV (`VIBE FM/looptron/looptron mix.wav` on the card, the stick or
  the plugin's media folder).
- **SETUP → F4 SAVE** keeps the sounds and settings (they also save when the DAW saves). The loops themselves are not
  kept between sessions.
- **GATE OUT** pulses on every beat of the loop; **CV OUT** follows the note you play (1 V/oct from C2).

### With an M-VAVE FM-1

The FM-1 runs LOOPTRON as a controller through **VIBE FM Link** (its keys play the voice, its knobs are encoders 1–4,
ALGORITHM is A, PRESETS is B, SELECT is DATA, and its buttons are the transport, F1–F6 and K1–K6). LOOPTRON draws a
**picture of its own for the FM-1's 240 × 240 screen**: the four track rings, which is recording or dubbing, the selected
sound, the effect you are punching and the tempo. Everything works without pads: **REC** loops the selected track, A
selects it, DATA chooses an effect, F5 punches it, F2 on CHOP plays slices from the FM-1's keys.

There is also an **FM-1 edition** in [`fm1/`](fm1/README.md): LOOPTRON as a firmware of its own that runs inside the
FM-1, with no computer and no VIBE. It is a separate build (GPL-3.0, on Dinghy) and it keeps its loops as the notes you
played instead of as audio, because the FM-1 has no audio input and little memory.

### What it does with the VIBE's own hardware

The things below are why LOOPTRON is a VIBE firmware and not an FM-1 firmware:

| The VIBE's | What LOOPTRON does with it |
|---|---|
| Audio inputs (Hi-Z, mic, line) | records a guitar, a mic or another synth into the loops, like a loop pedal |
| Memory | about 40 MB of tape: four tracks of up to 41 s with undo, and a ring that always listens (CAPTURE) |
| 480 × 320 colour touch screen | turning tape rings, waveforms with the cut points, tappable tabs, lanes and effects |
| The stage (SDK 23) | four big reels and twelve effect tiles beside the device |
| 16 RGB pads | the four loop buttons and twelve punch-in effects, lit by state |
| GATE OUT, CV OUT | a pulse on every beat of the loop, the note you play as 1 V/oct |
| Card and USB stick | WAV export of the mix |
| Pedal jack | a footswitch for rec / play / dub / undo, an expression pedal for effect depth |

And with an FM-1 under VIBE FM Link, the FM-1 is the controller and its screen shows LOOPTRON's own picture.

### What it uses of the VIBE

Audio inputs (guitar, mic or line, Hi-Z on the VIBE), the 480 × 320 screen, 16 RGB pads, the four encoders, the pedal
jack (switch and expression), GATE OUT and CV OUT, the DAW's transport (PLAY starts the loops from the top, STOP stops
them), latency-compensated recording (SDK 5), the mixer convention (SDK 11: `mix_1..4_level / pan / mute`,
`mix_select`), media export (SDK 13), touch (SDK 18/29), FOCUS (SDK 10), the stage (SDK 23), the FM-1's screen through Link (SDK 24/25),
two flows (SDK 5), and about 40 MB of loop memory.

### Build

```sh
cp -r looptron <your vibe-fm-sdk checkout>/
sh tools/build.sh looptron            # build/looptron.wasm + build/looptron.zip
node tools/vibe-check.mjs build/looptron.wasm
```

Drop `looptron.wasm` onto the device in the Playground (https://play.thefirmwarehub.com/), or `looptron.zip` onto the
VIBE FM plugin window.

### What was tested, and what was not

- 1.1.1: decay, release, glide and the drums' tails now last as long as their values say, at every sample rate. The
  SDK's `vd_coef` cut every time over about a quarter of a second short (a 0.70 s crash rang 0.18 s at 48 kHz and
  0.10 s at 96 kHz); LOOPTRON now computes these factors itself. Measured after the fix at 44.1, 48 and 96 kHz: crash
  0.70 s, open hat 0.25 s, high tom 0.20 s, the bell's decay 0.28 s, each as asked.
- 1.1: scripted runs of CAPTURE (the captured loop lines up with what was played, 0 frames off), SHIFT + F1–F4,
  REC held for undo, SHIFT + REC mute, double-tap latch, the stage's reels and tiles.
- `vibe-check` passes. Scripted runs with `tools/wasmtest.mjs` at 44.1, 48 and 96 kHz: recording from the audio input
  (a plucked test riff), takes with a late "heard" press, overdub, undo and redo, reverse, speed, stop and play, the
  pedal, auto-cut and slice playing, punch-in effects. It loads and plays in the SDK's emulator in Chromium.
- **Not heard by a person yet**, not run on a VIBE or with an FM-1 under Link, and not tried in the online Playground.
  The levels, the voice presets and the effect depths are first guesses to tune by ear.
- Known limits: one undo level per track. Holding the pedal to undo while a track is playing undoes the overdub that the
  press itself started, not the layer before it.

### Licence

MIT – see `LICENSE`. The VIBE FM SDK is Apache-2.0.
