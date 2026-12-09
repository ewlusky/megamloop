/* The VIBE edition under a host that leads, and at the host's rate and block size: vibe/main.c on the SDK's own native
 * C, as a host calls it. Built (with the address and undefined sanitizers) and run by `sh fmloop/vibe/build.sh <sdk> check`.
 *
 *   the song's tempo is the song's at every rate and block size (44.1 to 192 kHz, blocks of 1 to 256), and a host far
 *   below 44.1 kHz does not stop the sound for ever (under 5.6 kHz a block's engine frames did not fit their buffer);
 *   a host that plays at a tempo with a fraction holds the song on its bar lines for two minutes;
 *   a host in a meter FMLOOP does not have, with an odd count of eighths (5/8, 7/8, 9/8), is followed by its beats
 *   without a jump (its bar ends on half a beat: counted from each bar line, the song jumped half a beat a bar).
 * One case a process (a firmware starts once): vibe_host_test rate <Hz> <block> | host <bpm> <num> <den> [<meter>].
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "vibe.h"
#include "fl_seq.h"
float *vibe_wasm_io(void);
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
void *vibe_wasm_transport(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }
int vibe_host_store(int op, const char *name, int name_len, void *data, int len) { (void)op; (void)name; (void)name_len; (void)data; (void)len; return -1; }

static double RATE = 48000.0;
static int BLOCK = 128, fails;
static struct { int has, playing, num, den; double bpm, beat; } H = {0, 0, 4, 4, 120.0, 0.0};
static void blk(void)
{
    vibe_transport_info *t = vibe_wasm_transport();
    double bar = (double)H.num * 4.0 / (double)H.den;
    t->has = H.has;
    t->playing = H.playing;
    t->bpm = (float)H.bpm;
    t->sig_num = H.num;
    t->sig_den = H.den;
    t->beat = H.beat;
    t->bar_start = floor(H.beat / bar) * bar;
    vibe_wasm_audio(BLOCK, 0);
    if (H.has && H.playing)
        H.beat += (double)BLOCK * H.bpm / 60.0 / RATE;
}
static void run(double s) { long n = (long)(s * RATE / BLOCK + 0.5); while (n-- > 0) blk(); }
static void button(int b) { vibe_wasm_event(VIBE_EV_BUTTON, b, 1, 0, 0); run(0.05); vibe_wasm_event(VIBE_EV_BUTTON, b, 0, 0, 0); run(0.05); }
#define CHECK(c, ...) do { printf((c) ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)

int main(int argc, char **argv)
{
    alarm(120);                          /* (a wait that never ends is a failure) */
    if (argc > 3 && !strcmp(argv[1], "rate")) {
        int32_t t0;
        double want, got;
        RATE = atof(argv[2]);
        BLOCK = atoi(argv[3]);
        vibe_wasm_init((float)RATE);
        run(0.3);
        button(VB_PLAY);
        run(1.0);
        t0 = FL.tick;
        run(20.0);
        got = (double)(FL.tick - t0);
        want = 20.0 * (double)FL.tempo * 960.0 / 60.0;
        CHECK(FL.run == 2 && fabs(got / want - 1.0) < 0.004, "%.0f Hz in blocks of %d: tempo %d, %.0f ticks in 20 s for %.0f",
              RATE, BLOCK, FL.tempo, got, want);
    } else if (argc > 4 && !strcmp(argv[1], "host")) {
        double bpm = atof(argv[2]), lo = 1e18, hi = -1e18, bar, first = 0.0;
        long i, n;
        int have = 0, per, k;
        H.num = atoi(argv[3]);
        H.den = atoi(argv[4]);
        bar = (double)H.num * 4.0 / (double)H.den;
        vibe_wasm_init((float)RATE);
        run(0.5);
        if (argc > 5) {                  /* FMLOOP's own METER: SETUP, the row (A), the value (B), back */
            button(VB_K2);
            for (k = 0; k < 2; k++) { vibe_wasm_event(VIBE_EV_ENCODER, VE_A, 0, 1.0f, 0); run(0.05); }
            for (k = 0; k < atoi(argv[5]); k++) { vibe_wasm_event(VIBE_EV_ENCODER, VE_B, 0, 1.0f, 0); run(0.05); }
            button(VB_RETURN);
        }
        H.has = 1;
        H.bpm = bpm;
        vibe_wasm_event(VIBE_EV_TRANSPORT, VIBE_TRANSPORT_TEMPO, 0, (float)bpm, 0);
        run(0.2);
        H.playing = 1;
        vibe_wasm_event(VIBE_EV_TRANSPORT, VIBE_TRANSPORT_PLAY, 1, 0, 0);
        n = (long)(120.0 * RATE / BLOCK);
        per = (int)(bar * 960.0 + 0.5) == FL.bar ? FL.bar : 960;     /* its bars when they are FMLOOP's, else its beats */
        for (i = 0; i < n; i++) {
            double hb = H.beat, g;
            blk();
            if (FL.run != 2 || i < (long)(2.0 * RATE / BLOCK))
                continue;                /* (two seconds to lock) */
            g = (double)FL.tick - hb * 960.0;                        /* the song's place less the host's, in ticks */
            g -= floor(g / per) * per;
            if (!have) {
                first = g;
                have = 1;
            }
            g -= first;
            if (g > per / 2) g -= per;
            if (g < -per / 2) g += per;
            if (g < lo) lo = g;
            if (g > hi) hi = g;
        }
        CHECK(have && hi - lo < 12.0, "a host at %.1f in %d/%d, FMLOOP's bar %d ticks: for two minutes the gap moved %.1f ticks (%.1f ms)",
              bpm, H.num, H.den, FL.bar, hi - lo, (hi - lo) * 60000.0 / bpm / 960.0);
    } else {
        fprintf(stderr, "usage: vibe_host_test rate <Hz> <block> | host <bpm> <num> <den> [<meter>]\n");
        return 2;
    }
    return fails != 0;
}
