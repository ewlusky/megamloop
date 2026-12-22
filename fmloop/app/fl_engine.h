/* FMLOOP's sound: four parts (a drum kit, a bass, a chord voice, a lead), their effects and the punch-in effects.
 * Hardware-free C99 with single-precision floats only: no double, no libm. SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>
#include <stddef.h>

/* (FM-1 2.5.1) The code that makes every sample runs from RAM on the FM-1, out of the way of the flash's 32 KB cache
 * (2.5's no longer fitted it: about 1,860 misses a block of 256 frames, a quarter of the block's time). FL_SND_RAM
 * marks such a function (fm1-base's section .app_ram: copied to RAM at the start; it may call only other RAM code,
 * which the FM-1 build checks over the disassembly); FL_SND_FAR(fn) is how code in the flash calls one, through a
 * pointer (a direct call does not reach from the flash to RAM). Every helper those functions use carries FL_SND_RAM
 * too (should the compiler keep one out of line, it is in RAM with its callers), or FL_SND_INL when the flash's code
 * uses it as well. app/fm1.toml asks for all three with -DFL_SND_IN_RAM=1.
 * Everywhere else (the simulator, the tests, the VIBE) both are nothing: the same code as before. */
#if defined(FL_SND_IN_RAM) && !defined(PLAT_HOST) && !defined(FL_VIBE)
#define FL_SND_RAM __attribute__((section(".app_ram")))
static inline __attribute__((always_inline)) void *fl_snd_far_ptr(void *fn)
{
    void *volatile held = fn;           /* read back from memory: the compiler no longer knows the target */
    return held;
}
#define FL_SND_FAR(fn) ((__typeof__(&(fn)))fl_snd_far_ptr((void *)&(fn)))
#define FL_SND_INL __attribute__((always_inline))   /* a small helper that code in RAM and code in the flash both
                                                     * use: part of each caller, so neither calls across */
#else
#define FL_SND_RAM
#define FL_SND_FAR(fn) fn
#define FL_SND_INL
#endif

#define FL_SR 44100
#define FL_NPART 4
enum { FL_DRUMS, FL_BASS, FL_CHORDS, FL_LEAD };
#define FL_NKNOB 4
#define FL_NDRUM 16
/* The punch-in effects: a pool of twenty-four (the FM-1's, from 2.4: twenty-six). Each has three values of its own,
 * each value a number 0..n-1 (a place on a list of named values, or a plain amount). The first nine use the tape (the
 * last three quarters of a second of the music): one of those at a time, the newest. The others can all be on
 * together. SSG-EG and BAND LFO (FM-1 2.4) work inside the voices, as the Mega Drive's chip does: its envelopes that
 * repeat, sway and hold, and its one LFO for every channel. */
enum { FL_FX_REPEAT, FL_FX_BOUNCE, FL_FX_HALF, FL_FX_DOUBLE, FL_FX_REVERSE, FL_FX_STOP, FL_FX_SCRATCH, FL_FX_SHUFFLE,
       FL_FX_FREEZE,
       FL_FX_LOWPASS, FL_FX_HIPASS, FL_FX_SWEEP, FL_FX_CRUSH, FL_FX_DRIVE, FL_FX_GATE, FL_FX_PUMP, FL_FX_ECHO,
       FL_FX_WASH, FL_FX_ROBOT, FL_FX_WOBBLE, FL_FX_FLANGE, FL_FX_BUILD, FL_FX_SOLO, FL_FX_HARMONY,
#ifndef FL_VIBE
       FL_FX_SSG, FL_FX_CHIPLFO,
#endif
       FL_NFXT };
#define FL_FX_NTAPE FL_FX_LOWPASS       /* the effects below this one use the tape */
#define FL_NFXP 3
typedef struct {
    const char *name;                   /* nine letters at most */
    uint8_t n, def;                     /* how many values; the one it starts with */
    const char *const *list;            /* the values' names (nine letters at most), or 0: an amount, shown as a bar */
} fl_fxpar;
typedef struct {
    const char *name;
    fl_fxpar p[FL_NFXP];
} fl_fxdef;
#define FL_NSRC 4                       /* who plays a note: 0 the keys, 1..3 the loops' layers and the band */

void fl_eng_init(void);
int fl_eng_npatch(int part);
const char *fl_eng_patch_name(int part, int idx);
const char *fl_eng_drum_name(int drum);
int fl_eng_drum_sampled(int drum);      /* (1.9) 1: the kit plays a game's own sample on this slot */
float fl_eng_kit_gain(int kit);         /* (2.0) a kit's own level (its loudness matched to the others'), 1 = none */
void fl_eng_patch(int part, int idx);            /* the part's sound, with that sound's own knob settings */
int fl_eng_patch_now(int part);
/* each sound remembers its knobs (the first FL_KMEM of a list): a byte a knob, 0 as made, else 1 + 254 x where it is */
#define FL_KMEM 32
int fl_eng_knob_mem(int part, int idx, uint8_t *k4);           /* 1 when sound idx has a knob of its own */
void fl_eng_knob_mem_set(int part, int idx, const uint8_t *k4); /* 0: as made */
void fl_eng_knob_forget(void);
void fl_eng_knob(int part, int k, float v);      /* knob k of the part, 0..1 */
float fl_eng_knob_now(int part, int k);
#ifdef FL_VIBE
float fl_eng_knob_home(int part, int k);    /* (VIBE 2.9.3) where the part's sound has the knob as it was made */
#endif
/* Each sound has four knobs of its own: what knob k of the part's sound now does, as the screen names it, and as a
 * word where its value is one of a list (an arpeggio, a ratio; 0: a plain amount). A job is one of the catalogue. */
const char *fl_eng_knob_name(int part, int k);
const char *fl_eng_knob_word(int part, int k);
int fl_eng_knob_job(int part, int idx, int k);   /* sound idx of the part: knob k's job */
const char *fl_eng_job_name(int job);
const char *fl_eng_job_what(int job);
/* what a knob does to its part's creature on the screen: its colour, a sway, a shadow (echo), red eyes (grit), how
 * high it jumps (a note's length), speed lines (a slide, an arpeggio) */
enum { FL_LOOK_COLOUR, FL_LOOK_SWAY, FL_LOOK_GHOST, FL_LOOK_GRIT, FL_LOOK_HOP, FL_LOOK_TRAIL };
int fl_eng_knob_look(int part, int k);
void fl_eng_level(int part, float v);            /* 0..1, 0.7 the usual */
/* a part's sends, on top of its sound's own: which 0 the echo, 1 the room; amount 1 as the sound has it, 0 none, up
 * to 2 (twice) */
void fl_eng_send(int part, int which, float amount);
float fl_eng_send_now(int part, int which);
/* how much of a part itself is heard, 0..1 (1 as usual), its sends left as they are: ROOM ONLY at 0 */
void fl_eng_dry(int part, float amount);
void fl_eng_mute(int part, int on);
void fl_eng_tempo(float bpm);
void fl_eng_sync(float beat);                    /* where the clock is, in beats (the effects that keep time) */
void fl_eng_note_on(int part, int note, float vel, int src, int gate);   /* gate: samples until it lets go; 0: note_off does */
void fl_eng_note_off(int part, int note, int src);
/* the note `from` that player src holds becomes `to` at once, the same voice (no new attack, no slide): an 8-bit
 * console's arpeggio. 0 when it holds no such note */
int fl_eng_note_move(int part, int from, int to, int src);
void fl_eng_drum(int drum, float vel);
#ifndef FL_VIBE
/* (FM-1 2.3) FADE: the next note or drum that starts (fl_eng_note_on, fl_eng_drum) sounds at this level, 0..1, on top
 * of its velocity, down to nothing (a velocity has a floor); one note only, then 1 again */
void fl_eng_lv(float lv);
/* (FM-1 2.4) where the clock is within two bars, in beats, and a bar's length in beats (SSG-EG's BAR and 2 BARS keep
 * to the song's bars in every meter); after fl_eng_sync */
void fl_eng_sync_bars(float beat, float bar);
#endif
int fl_eng_nvoice(void);                 /* (VIBE 2.5.0, MIDI out) the synth voices */
int fl_eng_voice(int i, int *part, int *note, uint32_t *id, float *vel);   /* 1: voice i is held (id: each note's own) */
unsigned fl_eng_drum_hits(int drum, float *vel); /* how many times the drum was struck (counting on), the last one's vel */
void fl_eng_all_off(int part);                   /* -1: every part */
void fl_eng_release(int part, int src);          /* the notes one player holds let go, as a key let go would (-1: every part) */
#ifdef FL_VIBE
void fl_eng_hush(void);                          /* (VIBE 2.10.2) the echo, the room, the chorus and the effects' lines emptied */
#endif
void fl_eng_click(int accent);
void fl_eng_click_level(float v);
const fl_fxdef *fl_eng_fx_def(int type);
const char *fl_eng_fx_name(int type);
const char *fl_eng_fx_val(int type, int k, int v, char *buf);    /* value v of its knob k as the screen shows it; buf: 4 bytes */
void fl_eng_fx_par(int type, int k, int v);      /* knob k (0..2) of an effect: 0..n-1 */
int fl_eng_fx_par_now(int type, int k);
void fl_eng_fx(int type, int on);
uint32_t fl_eng_fx_mask(void);                   /* the effects that are on, a bit each */
int fl_eng_fx_solo(void);                        /* the parts SOLO keeps, a bit each (all four when it is off) */
void fl_eng_fanfare(int root, int third, int fifth);     /* the hat party's fanfare: up the chord on root */
/* SPACE: the shared echo and room as they rest (a punch-in that throws into them comes back to these). Each 0..10
 * (TIME 0..5: 1/16, 1/8T, 1/8, 1/8., 1/4, 1/4.) */
enum { FL_SP_TIME, FL_SP_REPEATS, FL_SP_SIZE, FL_SP_SHIMMER, FL_SP_TONE, FL_SP_WOBBLE, FL_SP_DUCK, FL_SP_RTONE, FL_NSPACE };
void fl_eng_space(int k, int v);
int fl_eng_space_n(int k);              /* how many values */
int fl_eng_space_home(int k);           /* as a new song has it: the echo and room of 1.8 */
const char *fl_eng_space_val(int k, int v, char *buf);  /* buf: 4 bytes */
void fl_eng_render(int32_t *lr, uint32_t n, float gain);   /* n stereo frames, interleaved, 24-bit */
#define FL_ENG_LATE 32                  /* (2.5) frames from a sound made to the sound given out: the master's limiter holds
                                           a chunk back to see the next one's peak */
float fl_eng_peak(int part);                     /* how loud the part is now, 0..1 (for the picture) */
int fl_eng_voices(void);                         /* voices sounding (for the load test) */
/* (FM-1 2.0) The FM-1's second core. kick hands it fn(0) and returns 1, or 0 when it cannot take it; join waits for it
 * and returns 0, or -1 when it dropped the job. In each chunk the second core makes the chords' voices and the room
 * while the first makes the rest; without the two (the VIBE edition, the PC's tests) the first makes it all, the same
 * sound. */
void fl_eng_cores(int (*kick)(void (*fn)(uint32_t)), int (*join)(void));
/* (FM-1 2.0) the synth voices allowed to sound at once (FL_VOICE_CAP_MIN .. fl_eng_nvoice()): past it a new note first
 * cuts the oldest let-go voice short (else the oldest held, its own part's first); lowered by the app when a block
 * runs late, raised again when there is room */
#define FL_VOICE_CAP_MIN 8
/* (2.0) how far the parts, each drum and the echo's repeats go to the sides, 0 (mono) .. 1 (as made, the default); left
 * and right added up stay the same at any width */
void fl_eng_width(float w);
float fl_eng_width_now(void);
void fl_eng_voice_cap(int n);
int fl_eng_voice_cap_now(void);
/* how loud what was given out is now, 0..1 before the volume, the echo's repeats and the room's tail with it: the
 * loudest of the last block, let go over a few (the app writes the flash only when it has been under 0.001) */
float fl_eng_loud(void);
#ifndef FL_VIBE
int fl_eng_limit(void);                 /* (FM-1 2.5) the lowest the master's limiter has turned the music since last
                                           asked, in thousandths (1000: not at all) */
#endif
