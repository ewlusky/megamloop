/* fl_spk.c - FMLOOP on the FM-1's built-in speaker: PIKOVIBE's voice for it (spk_voice.h) on the render's output, MASTER
 * after it. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * With the jack empty the speaker plays, and it plays the left channel only, nothing under about 280 Hz, with a bump at
 * 560-700 Hz and no limiter after MASTER (measured on a real FM-1, 12-10/11). So for it the sound (mono there already:
 * no width on the speaker) is taken out under 270 Hz, the bump halved, made up +7 dB, and limited ahead of MASTER only
 * where the output would clip. Headphones, or a computer recording the USB audio (it takes the render as it is), get
 * the sound as 2.1 made it, bit for bit: the voice comes in and goes out over a few milliseconds.
 *
 * A unit of its own at -O2 (fm1.toml o2), as the sound's other code is; 2.2 had it in app.c, at the unity build's -Os.
 * A block that is all voice takes one pass (spk_voice_lr: folded, voiced, MASTER, both channels); only the blocks of a
 * crossfade fold into a buffer and mix (2.2.1). Knows nothing of the FM-1 but its output's scale */
#include <stdint.h>
#include "spk_voice.h"
#include "fl_spk.h"

static spk_voice_t fs_v;
static float fs_buf[FL_SPK_MAXN];
static uint8_t fs_on;                    /* the voice runs (else it starts afresh: its state would be stale) */
static float fs_mix;                     /* its share, glided 0..1; at 1 a block takes the one pass */

int fl_spk_on(void) { return fs_on; }
float fl_spk_mix(void) { return fs_mix; }
void fl_spk_reset(void)
{
    fs_on = 0;
    fs_mix = 0.0f;
}

void fl_spk_block(int32_t *lr, uint32_t n, float g, int sv)
{
    uint32_t i;
    if (n > FL_SPK_MAXN)
        n = FL_SPK_MAXN;                 /* (the caller sends no more) */
    if (!fs_on) {
        spk_voice_init(&fs_v);
        fs_on = 1;
        fs_mix = 0.0f;
    }
    fs_v.ceiling = g * 16.0f > 1.0f ? SV_CEIL / g : SV_CEIL * 16.0f;     /* (only what MASTER would clip) */
    if (sv && fs_mix == 1.0f) {          /* all of it the speaker's: one pass */
        spk_voice_lr(&fs_v, lr, (int)n, g);
        return;
    }
    for (i = 0; i < n; i++)              /* a crossfade, to the voice or from it */
        fs_buf[i] = ((float)lr[2u * i] + (float)lr[2u * i + 1u]) * (0.5f / SV_FULL);
    spk_voice_block(&fs_v, fs_buf, (int)n);
    for (i = 0; i < n; i++) {
        float l = (float)lr[2u * i] * (1.0f / SV_FULL), r = (float)lr[2u * i + 1u] * (1.0f / SV_FULL);
        fs_mix += ((float)sv - fs_mix) * 0.004f;
        l = (l + (fs_buf[i] - l) * fs_mix) * g * SV_FULL;
        r = (r + (fs_buf[i] - r) * fs_mix) * g * SV_FULL;
        lr[2u * i] = (int32_t)(l > SV_FULL ? SV_FULL : l < -SV_FULL ? -SV_FULL : l);
        lr[2u * i + 1u] = (int32_t)(r > SV_FULL ? SV_FULL : r < -SV_FULL ? -SV_FULL : r);
    }
    if (sv && fs_mix > 0.99999f)
        fs_mix = 1.0f;                   /* (in: the next block takes the one pass) */
    else if (!sv && fs_mix < 0.0005f)
        fs_on = 0;                       /* (gone: the next block as 2.1 made it) */
}
