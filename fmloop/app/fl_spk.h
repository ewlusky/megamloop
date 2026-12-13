/* fl_spk.h - FMLOOP on the FM-1's built-in speaker (fl_spk.c). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan
 * (ewlusky). */
#pragma once
#include <stdint.h>

#define FL_SPK_MAXN 256u                 /* frames a block at most (the FM-1's APP_BLOCK) */

/* lr: the render's block (L R interleaved, int32, full scale 8388000) made at gain 1; g: MASTER (linear); sv: the
 * speaker plays and nothing records the USB audio. The voice comes in (and goes out) over a few milliseconds */
void fl_spk_block(int32_t *lr, uint32_t n, float g, int sv);
int fl_spk_on(void);                     /* the voice runs, or still fades out: the render goes through fl_spk_block */
float fl_spk_mix(void);                  /* its share of the sound, 0..1 */
void fl_spk_reset(void);                 /* off, at once (app_init) */
