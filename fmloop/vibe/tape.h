/* FMLOOP for the VIBE FM: the TAPE, a fifth part that loops what comes in at IN 1 (a guitar, a voice), in whole bars
 * of the song's clock, inside the engine: the room, the echo and the punch-in effects take it like the other parts.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>

enum { TAPE_EMPTY, TAPE_ARMED, TAPE_REC, TAPE_CLOSING, TAPE_PLAY, TAPE_DUB };
enum { TAPE_TAP, TAPE_WIPE, TAPE_MUTE };
typedef struct {
    /* the audio flow's */
    int state, bars, bars_so_far, mute;
    float pos01, peak, in_peak;
    /* the control flow's */
    float level, mon;                   /* the loop's level, what comes in heard as it comes (0..1) */
    int kind;                           /* 0 LINE, 1 MIC, 2 GUITAR */
    int lrt;                            /* frames at the host's rate from a sound heard to the same sound played back in */
} tape_t;
extern tape_t TP;
#define TAPE_LEVEL_HOME 0.8f
#define TAPE_MON_HOME 1.0f

void tape_init(float host_sr, double step, double c0, int pass);
void tape_input(const float *in, int frames);   /* the audio flow, first in each block: IN 1 (0 when off) */
void tape_cmd(int cmd, int held_ms);             /* the audio flow (from the queue); held_ms: how long K3 was down
                                                    before the tap (a tap pressed before a bar line counts there) */
