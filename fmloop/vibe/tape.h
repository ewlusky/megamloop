/* FMLOOP for the VIBE FM: the TAPE, a fifth part that loops what comes in at IN 1 (a guitar, a voice), in whole bars
 * of the song's clock, inside the engine: the room, the echo and the punch-in effects take it like the other parts.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>

enum { TAPE_EMPTY, TAPE_ARMED, TAPE_REC, TAPE_CLOSING, TAPE_PLAY, TAPE_DUB };
enum { TAPE_TAP, TAPE_BACK, TAPE_MUTE };
enum { TAPE_SAYS_NO, TAPE_SAYS_UNDONE, TAPE_SAYS_BACK, TAPE_SAYS_NOROOM };
typedef struct {
    /* the audio flow's */
    int state, bars, bars_so_far, mute;
    float pos01, peak, in_peak;
    float bpm;                          /* the tempo as a DAW or a clock gives it, with its fraction (0: none leads, the
                                            song's own, FL.tempo) */
    uint32_t ver;                       /* counts each change of the loop's sound */
    /* the control flow's */
    float level, mon;                   /* the loop's level, what comes in heard as it comes (0..1) */
    int kind;                           /* 0 LINE, 1 MIC, 2 GUITAR */
    int lrt;                            /* frames at the host's rate from a sound heard to the same sound played back in */
    /* a word in its box for a moment (TAPE_SAYS_*), and when (FL.now_ms) */
    int says;
    uint32_t says_ms;
} tape_t;
extern tape_t TP;
#define TAPE_LEVEL_HOME 0.8f
#define TAPE_MON_HOME 1.0f

void tape_init(float host_sr, double step, double c0, int pass);
void tape_input(const float *in, int frames);   /* the audio flow, first in each block: IN 1 (0 when off) */
void tape_cmd(int cmd, int held_ms);             /* the audio flow (from the queue); held_ms: how long K3 was down
                                                    before the tap (a tap pressed before a bar line counts there) */
/* The loop and its settings, kept with the song (tape.fl), and back: the control flow, while no block runs or the song
 * stands. Written only when something changed. 0: something still moves, ask again; 1: nothing to do; 2: written */
int tape_store(int now);                         /* now: the host asks (VIBE_EV_SAVE), no block runs */
void tape_load(void);
static inline float tape_clean(float v)          /* what comes in, and nothing that is not a sound: 4 and up, an infinity or no
                                                    number at all is 0. By its bits: built with -ffast-math, a compiler may
                                                    take it for granted that there are no such numbers */
{
    union { float f; uint32_t u; } x;
    x.f = v;
    if ((x.u >> 23 & 255u) >= 129u)
        x.u = 0;
    return x.f;
}
