/* The VIBE edition's TAPE: K3 tapped across a bar line counts at that line (a take starts there, a loop closes
 * there); a tap well before a line arms; held a second, wiped. vibe/main.c and tape.c on the SDK's own native C, as a
 * host calls them, with a tone at IN 1. Built and run by `sh fmloop/vibe/build.sh <sdk> check`.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "vibe.h"
#include "fl_seq.h"
#include "tape.h"
float *vibe_wasm_io(void);
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
uint16_t *vibe_wasm_draw(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }
int vibe_host_store(int op, const char *name, int name_len, void *data, int len) { (void)op; (void)name; (void)name_len; (void)data; (void)len; return -1; }
static double ph; static float amp = 0.3f; static long frames;
static void blk(void) { float *io = vibe_wasm_io(); int i; for (i = 0; i < 128; i++) { io[i] = amp * (float)sin(ph); ph += 2 * M_PI * 220.0 / 48000.0; } vibe_wasm_audio(128, 1); frames += 128; if (frames % 768 == 0) vibe_wasm_draw(); }
static void run_ms(double ms) { long n = (long)(ms * 48.0 / 128.0 + 0.5); while (n-- > 0) blk(); }
static double ms_to_line(void) { int32_t t = FL.tick % FL.bar; return (double)(FL.bar - t) / (FL.tempo * 960.0 / 60000.0); }
static int fails;
#define CHECK(c, ...) do { printf((c) ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)
static void k3_around(double before, double after) /* K3 down `before` ms ahead of the next bar line, up `after` ms past it */
{
    while (ms_to_line() > before + 3.0 || ms_to_line() < before - 3.0) blk();
    vibe_wasm_event(VIBE_EV_BUTTON, VB_K3, 1, 0, 0);
    run_ms(before + after);
    vibe_wasm_event(VIBE_EV_BUTTON, VB_K3, 0, 0, 0);
    run_ms(6);
}
int main(void)
{
    vibe_wasm_init(48000.0f);
    run_ms(300);
    vibe_wasm_event(VIBE_EV_BUTTON, VB_PLAY, 1, 0, 0); run_ms(50); vibe_wasm_event(VIBE_EV_BUTTON, VB_PLAY, 0, 0, 0);
    run_ms(2500);
    CHECK(FL.run == 2, "the song runs (run %d)", FL.run);
    k3_around(50, 60);
    CHECK(TP.state == TAPE_REC, "K3 down 50 ms before a bar line, up 60 ms after: recording from that line (state %d)", TP.state);
    run_ms(2500);
    k3_around(40, 70);
    CHECK(TP.state == TAPE_PLAY && TP.bars == 2, "closed the same way two bars on: plays, 2 bars (state %d, bars %d)", TP.state, TP.bars);
    amp = 0.0f; run_ms(500);
    CHECK(TP.peak > 0.05f, "and the loop sounds (peak %.3f)", TP.peak);
    vibe_wasm_event(VIBE_EV_BUTTON, VB_K3, 1, 0, 0); run_ms(1200); vibe_wasm_event(VIBE_EV_BUTTON, VB_K3, 0, 0, 0); run_ms(20);
    CHECK(TP.state == TAPE_EMPTY, "K3 held a second: wiped (state %d)", TP.state);
    amp = 0.3f;
    k3_around(400, -200);                /* a tap well before the line: armed, recording from the line */
    CHECK(TP.state == TAPE_ARMED, "a tap 400 ms before the line: armed (state %d)", TP.state);
    run_ms(300);
    CHECK(TP.state == TAPE_REC, "and recording from the line (state %d)", TP.state);
    run_ms(500);
    k3_around(500, 140);                 /* held long across the line (over a tenth of a second past it): the next line */
    CHECK(TP.state == TAPE_CLOSING, "a tap held 140 ms past the line: closes at the next one (state %d)", TP.state);
    printf(fails ? "tape: %d FAILED\n" : "tape: all passed\n", fails);
    return fails != 0;
}
