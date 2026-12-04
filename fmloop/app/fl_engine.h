/* FMLOOP's sound: four parts (a drum kit, a bass, a chord voice, a lead), their effects and the punch-in effects.
 * Hardware-free C99 with single-precision floats only: no double, no libm. SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>
#include <stddef.h>

#define FL_SR 44100
#define FL_NPART 4
enum { FL_DRUMS, FL_BASS, FL_CHORDS, FL_LEAD };
#define FL_NKNOB 4
#define FL_NDRUM 16
#define FL_NFX 16
enum { FL_FX_STUT4, FL_FX_STUT8, FL_FX_STUT16, FL_FX_STUT32, FL_FX_HALF, FL_FX_DOUBLE, FL_FX_REVERSE, FL_FX_STOP,
       FL_FX_LOWPASS, FL_FX_HIPASS, FL_FX_CRUSH, FL_FX_GATE, FL_FX_PUMP, FL_FX_ECHO, FL_FX_ROBOT, FL_FX_WOBBLE };
#define FL_NSRC 4                       /* who plays a note: 0 the keys, 1..3 the loops' layers and the band */

void fl_eng_init(void);
int fl_eng_npatch(int part);
const char *fl_eng_patch_name(int part, int idx);
const char *fl_eng_drum_name(int drum);
const char *fl_eng_fx_name(int fx);
void fl_eng_patch(int part, int idx);            /* the part's sound, with that sound's own knob settings */
int fl_eng_patch_now(int part);
void fl_eng_knob(int part, int k, float v);      /* knob k of the part, 0..1 */
float fl_eng_knob_now(int part, int k);
void fl_eng_level(int part, float v);            /* 0..1, 0.7 the usual */
void fl_eng_mute(int part, int on);
void fl_eng_tempo(float bpm);
void fl_eng_sync(float beat);                    /* where the clock is, in beats (the effects that keep time) */
void fl_eng_note_on(int part, int note, float vel, int src, int gate);   /* gate: samples until it lets go; 0: note_off does */
void fl_eng_note_off(int part, int note, int src);
void fl_eng_drum(int drum, float vel);
void fl_eng_all_off(int part);                   /* -1: every part */
void fl_eng_click(int accent);
void fl_eng_click_level(float v);
void fl_eng_fx(int fx, int on);
uint32_t fl_eng_fx_mask(void);
void fl_eng_render(int32_t *lr, uint32_t n, float gain);   /* n stereo frames, interleaved, 24-bit */
float fl_eng_peak(int part);                     /* how loud the part is now, 0..1 (for the picture) */
int fl_eng_voices(void);                         /* voices sounding (for the load test) */
