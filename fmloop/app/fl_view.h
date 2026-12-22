/* FMLOOP's picture: the 240 x 240 screen drawn in four bands into a buffer the caller gives, RGB565.
 * Hardware-free: it reads the player's state (fl_seq.h) and the engine's levels, and knows nothing of the FM-1's
 * screen. What moves is measured: a creature moves with its part's level, the playhead is the clock's place.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>

#define FL_VIEW_W 240
enum { FL_BAND_HEAD, FL_BAND_STAGE, FL_BAND_LANES, FL_BAND_KNOBS, FL_NBAND };
typedef struct { uint8_t y, h; } fl_band;
extern const fl_band FL_BANDS[FL_NBAND];
#define FL_BAND_MAXH 100                /* the tallest band: a buffer of 240 x 100 pixels holds any of them */

void fl_view_init(void);
void fl_view_tick(uint32_t ms);                 /* once a frame, before drawing: moods, sparks, what has changed */
int fl_view_dirty(int band);                    /* 1 when the band no longer shows what is so */
void fl_view_draw(int band, uint16_t *px);      /* 240 x FL_BANDS[band].h pixels, top row first */
void fl_view_stats(int cpu_pct, int xruns);     /* shown on the setup page */
#ifdef FL_VIBE
int fl_view_band_btn(int x, int y);             /* (VIBE 2.10) x, y of the picture are on its NEW BAND button, and it is there */
#endif
