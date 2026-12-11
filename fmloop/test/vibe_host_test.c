/* The VIBE edition under a host that leads, and at the host's rate and block size: vibe/main.c on the SDK's own native
 * C, as a host calls it. Built (with the address and undefined sanitizers) and run by `sh fmloop/vibe/build.sh <sdk> check`.
 *
 *   the song's tempo is the song's at every rate and block size (44.1 to 192 kHz, blocks of 1 to 256), and a host far
 *   below 44.1 kHz does not stop the sound for ever (under 5.6 kHz a block's engine frames did not fit their buffer);
 *   a host that plays at a tempo with a fraction holds the song on its bar lines for two minutes;
 *   a host in a meter FMLOOP does not have, with an odd count of eighths (5/8, 7/8, 9/8), is followed by its beats
 *   without a jump (its bar ends on half a beat: counted from each bar line, the song jumped half a beat a bar);
 *   CLK IN (2.8): pulses as sixteenths or as taps on the beat, steady or jittered, set the tempo; PLAY from a stop waits
 *   for the next pulse and starts there; the song stays on the pulses for a minute; when they stop it plays on at their
 *   tempo; a song that plays when the clock comes is taken on without a jump; a DAW that leads wins over CLK IN;
 *   CV OUT and GATE OUT (2.8): BASS and LEAD give the part's newest note held (1 V an octave, 0 V at C1) with the gate
 *   high while it is held and one block low for each new note; KICK opens the gate for every kick with its accent;
 *   OFF leaves both at 0 V; nothing on the jacks is ever outside 0..5 V or not a number.
 * One case a process (a firmware starts once): vibe_host_test rate <Hz> <block> | host <bpm> <num> <den> [<meter>] |
 *   clk <bpm> <pulses a beat> [<jitter ms>] | clkplay <bpm> | clkdaw <bpm> | cv off|bass|lead|kick.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "vibe.h"
#include "fl_seq.h"
#include "fl_engine.h"
float *vibe_wasm_io(void);
void *vibe_wasm_rear(void);
int vibe_wasm_param_count(void);
const void *vibe_wasm_param_info(int i);
void vibe_wasm_param_set(int i, float v);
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

/* CLK IN: pulses every 60 / (bpm * per beat) s, each moved by up to +-jit ms (a fixed sequence), handed in before the
   block they fall in, with the seconds since the one before as the host measures them */
static double C_PER, C_JIT, c_next, c_last = -1.0, c_now;
static long c_count;
static unsigned c_rnd = 12345u;
static int c_on;
static double rnd1(void) { c_rnd = c_rnd * 1103515245u + 12345u; return (double)(c_rnd >> 8 & 0xFFFFu) / 65535.0 * 2.0 - 1.0; }
static void cblk(void)
{
    double end = c_now + (double)BLOCK / RATE;
    while (c_on && c_next < end) {
        double at = c_next;
        vibe_wasm_event(VIBE_EV_CLOCK, 0, 1, c_last < 0.0 ? 0.0f : (float)(at - c_last), 0);
        c_last = at;
        c_count++;
        c_next = (double)(c_count + 1) * C_PER + C_JIT * 0.001 * rnd1();
        if (c_next <= at) c_next = at + 0.001;
    }
    blk();
    c_now = end;
}
static void crun(double s) { long n = (long)(s * RATE / BLOCK + 0.5); while (n-- > 0) cblk(); }
static void cbutton(int b) { vibe_wasm_event(VIBE_EV_BUTTON, b, 1, 0, 0); cblk(); vibe_wasm_event(VIBE_EV_BUTTON, b, 0, 0, 0); cblk(); }
static int param_index(const char *id)
{
    int i, n = vibe_wasm_param_count();
    for (i = 0; i < n; i++) {
        const vibe_param *q = vibe_wasm_param_info(i);
        if (q && q->id && !strcmp(q->id, id))
            return i;
    }
    return -1;
}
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
    } else if (argc > 3 && !strcmp(argv[1], "clk")) {
        double bpm = atof(argv[2]), lo = 1e18, hi = -1e18, tpp, first = 0.0, ms;
        int div = atoi(argv[3]), have = 0, waited, t0, ticks;
        long k0, n, i, seen;
        C_JIT = argc > 4 ? atof(argv[4]) : 0.0;
        C_PER = 60.0 / (bpm * div);
        tpp = 960.0 / div;
        vibe_wasm_init((float)RATE);
        run(0.3);
        c_on = 1;
        c_next = 0.0;
        crun(3.0);
        CHECK(FL.run == 0 && abs((int)FL.tempo - (int)(bpm + 0.5)) <= 1, "CLK IN at %.1f, %d a beat%s: tempo %d before PLAY, the song waits",
              bpm, div, C_JIT > 0 ? " (jittered)" : "", FL.tempo);
        while (c_next - c_now < 0.4 * C_PER)     /* PLAY well between two pulses */
            cblk();
        k0 = c_count;
        cbutton(VB_PLAY);
        waited = FL.run == 0;
        while (c_count == k0)
            cblk();
        CHECK(waited && FL.run == 2 && FL.tick < 0.5 * tpp, "PLAY waited for the next pulse and started there (tick %d)", FL.tick);
        k0 = c_count;                    /* the pulse the song started on */
        n = (long)(60.0 * RATE / BLOCK);
        for (i = 0, seen = c_count; i < n; i++) {
            double g;
            cblk();
            if (c_count == seen)
                continue;
            seen = c_count;
            if (c_now < 2.0 + (double)k0 * C_PER)
                continue;                /* (two seconds to lock) */
            g = (double)FL.tick - (double)(c_count - k0) * tpp;     /* the song's place less the pulses', in ticks */
            g -= floor(g / FL.bar) * FL.bar;
            if (!have) {
                first = g;
                have = 1;
            }
            g -= first;
            if (g > FL.bar / 2) g -= FL.bar;
            if (g < -FL.bar / 2) g += FL.bar;
            if (g < lo) lo = g;
            if (g > hi) hi = g;
        }
        ms = (hi - lo) * 60000.0 / bpm / 960.0;
        CHECK(have && fabs(first) < tpp * 0.5 && ms < (C_JIT > 0 ? 4.0 * C_JIT + 12.0 : 12.0),
              "for a minute the song stayed on the pulses: off by %.1f ticks at first, then moved %.1f ticks (%.1f ms)",
              first, hi - lo, ms);
        CHECK(abs((int)FL.tempo - (int)(bpm + 0.5)) <= 1, "tempo %d while the clock leads", FL.tempo);
        c_on = 0;                        /* the clock stops */
        crun(4.0);
        t0 = FL.tick;
        crun(5.0);
        ticks = FL.tick - t0;
        CHECK(FL.run == 2 && abs((int)FL.tempo - (int)(bpm + 0.5)) <= 1 && fabs((double)ticks / (5.0 * FL.tempo * 16.0) - 1.0) < 0.01,
              "the pulses stopped: the song plays on at %d (%d ticks in 5 s)", FL.tempo, ticks);
    } else if (argc > 2 && !strcmp(argv[1], "clkplay")) {
        double bpm = atof(argv[2]);
        int32_t prev;
        int jump = 0;
        long i;
        C_PER = 60.0 / (bpm * 4);
        vibe_wasm_init((float)RATE);
        run(0.3);
        button(VB_PLAY);
        run(2.3);
        c_now = 0.0;
        c_on = 1;
        c_next = 0.013;                  /* (pulses off FMLOOP's own grid) */
        prev = FL.tick;
        for (i = 0; i < (long)(20.0 * RATE / BLOCK); i++) {
            cblk();
            if (FL.tick - prev > 960 / 4 || FL.tick < prev)
                jump++;
            prev = FL.tick;
        }
        CHECK(FL.run == 2 && !jump && abs((int)FL.tempo - (int)(bpm + 0.5)) <= 1,
              "a song that plays when a clock at %.1f comes: taken on without a jump, tempo %d", bpm, FL.tempo);
    } else if (argc > 2 && !strcmp(argv[1], "clkdaw")) {
        double bpm = atof(argv[2]);
        C_PER = 60.0 / (bpm * 4);
        vibe_wasm_init((float)RATE);
        run(0.3);
        c_on = 1;
        c_next = 0.0;
        crun(2.0);
        H.has = 1;
        H.bpm = 100.0;
        H.playing = 1;
        crun(3.0);
        CHECK(FL.run == 2 && FL.tempo == 100, "a DAW at 100 leads over CLK IN at %.1f: tempo %d", bpm, FL.tempo);
    } else if (argc > 2 && !strcmp(argv[1], "cv")) {
        const char *m = argv[2];
        int mode = !strcmp(m, "bass") ? 1 : !strcmp(m, "lead") ? 2 : !strcmp(m, "kick") ? 3 : 0;
        int pi, part = mode == 2 ? FL_LEAD : FL_BASS;
        long i, n, held_blocks = 0, wrong = 0, gate_hi = 0, rises = 0, drops = 0, bad = 0, kicks = 0, lead_keys = 0;
        unsigned k0 = 0, k1 = 0;
        float vel, pg = 0.0f, lo = 9.0f, hi = -9.0f;
        const float *rear = vibe_wasm_rear();
        vibe_wasm_init((float)RATE);
        run(0.3);
        pi = param_index("cv_out");
        CHECK(pi >= 0 && fabsf(vibe_param_get(pi) - 1.0f) < 0.01f, "the parameter cv_out is there (%d), BASS at the start", pi);
        if (pi < 0)
            return 1;
        vibe_wasm_param_set(pi, (float)mode);
        run(0.1);
        button(VB_PLAY);
        k0 = fl_eng_drum_hits(0, &vel);
        k1 = fl_eng_drum_hits(1, &vel);
        n = (long)(16.0 * RATE / BLOCK);
        for (i = 0; i < n; i++) {
            int best = -1, nv = fl_eng_nvoice(), j;
            uint32_t bs = 0;
            float cv, g;
            if (mode == 2 && i % 400 == 0) {   /* the lead plays only from the keys: a key every so often */
                vibe_wasm_event(VIBE_EV_KEY, 12 + (int)(i / 400 % 5) * 2, 1, 0.8f, 0);
                lead_keys++;
            }
            if (mode == 2 && i % 400 == 200)
                vibe_wasm_event(VIBE_EV_KEY, 12 + (int)(i / 400 % 5) * 2, 0, 0.0f, 0);
            blk();
            cv = rear[0];
            g = rear[1];
            if (!(cv >= 0.0f && cv <= 5.0f) || !(g == 0.0f || g == 5.0f))
                bad++;
            if (cv < lo) lo = cv;
            if (cv > hi) hi = cv;
            if (g > 0.0f) gate_hi++;
            if (g > 0.0f && pg == 0.0f) rises++;
            for (j = 0; j < nv; j++) {
                int p, nn;
                uint32_t id;
                float v;
                if (fl_eng_voice(j, &p, &nn, &id, &v) && p == part && (best < 0 || (int32_t)(id - bs) > 0)) {
                    best = nn;
                    bs = id;
                }
            }
            if ((mode == 1 || mode == 2) && best >= 0) {
                held_blocks++;
                if (fabsf(cv - (float)(best - 24) / 12.0f) > 1e-4f && !(best - 24 > 60 && cv == 5.0f))
                    wrong++;
                if (g == 0.0f)
                    drops++;             /* (held, gate low: a new note's one block) */
            }
            pg = g;
        }
        kicks = (long)(fl_eng_drum_hits(0, &vel) - k0) + (long)(fl_eng_drum_hits(1, &vel) - k1);
        if (mode == 0)
            CHECK(!bad && hi == 0.0f && lo == 0.0f && gate_hi == 0, "OFF: CV OUT and GATE OUT stay at 0 V");
        else if (mode == 3)
            CHECK(!bad && kicks > 10 && labs(rises - kicks) <= 1 && hi > 1.0f, "KICK: %ld kicks, %ld gates, accents %.2f..%.2f V", kicks, rises, lo, hi);
        else {
            CHECK(!bad && held_blocks > 50 && !wrong && rises > 4 && drops * 4 < held_blocks,
                  "%s: %ld blocks held, CV the newest note in all of them (%.3f..%.3f V), %ld gates, %ld one-block drops",
                  m, held_blocks, lo, hi, rises, drops);
            button(VB_STOP);             /* the song stops: the gate closes, the CV holds */
            run(1.0);
            CHECK(rear[1] == 0.0f && rear[0] > 0.0f, "stopped: GATE OUT 0 V, CV OUT holds %.3f V", rear[0]);
        }
        (void)lead_keys;
    } else {
        fprintf(stderr, "usage: vibe_host_test rate <Hz> <block> | host <bpm> <num> <den> [<meter>] | clk <bpm> <a beat> [<jitter ms>] | clkplay <bpm> | clkdaw <bpm> | cv off|bass|lead|kick\n");
        return 2;
    }
    return fails != 0;
}
