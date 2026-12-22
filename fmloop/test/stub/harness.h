/* The FM-1 for a test, as test/stub/plat.h pretends it: FMLOOP's app.c compiled in (as fm1-base's unity build does),
 * and one millisecond at a time of its three callers: the 1 kHz tick, the audio interrupt when a block is due, a
 * frame every 16 ms. For test/app_test.c and test/script_run.c. SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "plat.h"

uint32_t st_ms, st_keys, st_btn, st_lit_btn, st_lit_keys, st_dim_btn, st_dim_keys, st_mid_keys;
int32_t st_enc[NE];
uint8_t st_flash[0x100000];
long st_erases, st_writes, st_blits, st_rows;
int st_flash_fail;
uint16_t st_screen[240 * 240];
int st_ann_on, st_ann_where;
char st_said[8192];
long st_said_n;
struct st_later_s st_later;
uint32_t st_cpu_pct, st_t24;
int st_cpu2 = 1;
int st_jack;
int st_usb_rec;
uint32_t st_midi[32];
int st_midi_port[32];
int st_midi_n;
uint32_t st_midi_from, st_midi_t[32], st_midi_t_last;
uint32_t st_mroom = 64u, st_mlink = 1u, st_mout[4096], st_mout_ms[4096], st_mout_to[4096];
int st_ble_conn, st_ble_dev, st_dev_id = 0x1234, st_ble_off;
uint32_t st_ble_t;
char st_ble_peer[24];
int st_mout_n;
long st_mout_all, st_mclocks;

#include "../../app/app.h"
#include "../../app/app.c"

static int32_t out[APP_BLOCK * 2];
static double samples;                  /* rendered so far */
static long frames;
static uint32_t st_master = 4096;
static float st_peak;                   /* the loudest sample since it was last set to 0 */
static FILE *st_wav;
static void (*st_block)(const int32_t *lr, uint32_t n);   /* (a test's) each block as it is made */

static void ms1(void)
{
    static uint32_t frame_at;
    uint32_t k;
    st_ms++;
    app_tick();
    while (samples < st_ms * 44.1) {
        app_render(out, APP_BLOCK, st_master);
        if (st_block)
            st_block(out, APP_BLOCK);
        for (k = 0; k < 2u * APP_BLOCK; k++) {
            float v = (float)fabs((double)out[k] / 8388608.0);
            int16_t w = (int16_t)(out[k] >> 8);
            if (v > st_peak)
                st_peak = v;
            if (st_wav)
                fwrite(&w, 2, 1, st_wav);
        }
        samples += APP_BLOCK;
    }
    if (st_ms - frame_at >= 16u) {
        frame_at = st_ms;
        app_frame();
        frames++;
    }
}
