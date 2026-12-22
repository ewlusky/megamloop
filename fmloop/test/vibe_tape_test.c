/* The VIBE edition's TAPE (vibe/tape.c), and what a DAW's project keeps: vibe/main.c on the SDK's own native C, as a host
 * calls it, with tones at IN 1. Built (with the address and undefined sanitizers) and run by
 * `sh fmloop/vibe/build.sh <sdk> check`, one part a process:
 *
 *   lines            K3 tapped across a bar line counts at that line (a take starts there, a loop closes there); a tap well
 *                    before a line arms; held a second, wiped, and held once more, back;
 *   time <bpm>       a loop taken and played in a DAW at a tempo with a fraction stays on the DAW's bars for a minute
 *                    (until 2.10.0 it slid by up to 50 ms and jumped back); clk <bpm>: the same on CLK IN's pulses;
 *   mid              a DAW that starts in the middle of a bar, or whose playhead is moved, finds the loop at its place;
 *   layer <steps>    a tone laid over a loop at another tempo than the loop's (so many BPM on) comes back clean;
 *   edges            STOP, PLAY, a wipe and MUTE cut nothing: no step in the sound;
 *   undo             K3 held takes the last layer back, and nothing else;
 *   keep             a project saved in a DAW and opened again has its loop, its levels, what was locked and latched, and
 *                    is silent until PLAY; a new song has no TAPE; a file that is spoilt is left alone;
 *   locks            whichever effect is locked, STOP is silence and PLAY is music (2.10.1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "vibe.h"
#include "fl_seq.h"
#include "fl_engine.h"
#include "tape.h"
float *vibe_wasm_io(void);
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
void *vibe_wasm_transport(void);
uint16_t *vibe_wasm_draw(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }

/* the host's store, shared by the processes that are one visit each */
typedef struct { int n; uint8_t b[14000000]; } kept;
static const char *const FILES[4] = {"song.fl", "bank.fl", "tape.fl", "now.fl"};
static kept *ST;
int vibe_host_store(int op, const char *name, int name_len, void *data, int len)
{
    int i;
    for (i = 0; i < 4 && ((int)strlen(FILES[i]) != name_len || memcmp(name, FILES[i], (size_t)name_len)); i++)
        ;
    if (!ST || i == 4 || op > 1)
        return -1;
    if (op == 1) {
        memcpy(ST[i].b, data, (size_t)len);
        ST[i].n = len;
        return 0;
    }
    if (ST[i].n <= 0)
        return -1;
    if (len > ST[i].n)
        len = ST[i].n;
    memcpy(data, ST[i].b, (size_t)len);
    return len;
}

#define RATE 48000.0
#define BLOCK 128
static int fails;
#define CHECK(c, ...) do { printf((c) ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)
static struct { int has, playing; double bpm, beat; } H = {0, 0, 120.0, 0.0};     /* a DAW */
static struct { double per, next, last, now, from; } C = {0.0, 0.0, -1.0, 0.0, 0.0};      /* CLK IN: a pulse every per s */
static double freq = 220.0, ph;          /* the tone at IN 1 */
static float amp;
static float *rec;                       /* what comes out (left), while it is asked for */
static long nrec, nblk;
static void blk(void)
{
    vibe_transport_info *t = vibe_wasm_transport();
    float *io = vibe_wasm_io();
    int i;
    t->has = H.has;
    t->playing = H.playing;
    t->bpm = (float)H.bpm;
    t->sig_num = t->sig_den = 4;
    t->beat = H.beat;
    t->bar_start = floor(H.beat / 4.0) * 4.0;
    while (C.per > 0.0 && C.next < C.now + BLOCK / RATE) {
        vibe_wasm_event(VIBE_EV_CLOCK, 0, 1, C.last < 0.0 ? 0.0f : (float)(C.next - C.last), 0);
        C.last = C.next;
        C.next += C.per;
    }
    C.now += BLOCK / RATE;
    for (i = 0; i < BLOCK; i++) {
        io[i] = amp * (float)sin(ph);
        ph += 2.0 * M_PI * freq / RATE;
    }
    vibe_wasm_audio(BLOCK, 1);
    if (rec) {
        memcpy(rec + nrec, io + 256, BLOCK * sizeof(float));
        nrec += BLOCK;
    }
    if (++nblk % 6 == 0)
        vibe_wasm_draw();
    if (H.has && H.playing)
        H.beat += BLOCK / RATE * H.bpm / 60.0;
}
static void run(double s) { long n = (long)(s * RATE / BLOCK + 0.5); while (n-- > 0) blk(); }
static float *hear(double s)             /* the sound of the next s seconds (nrec frames of it) */
{
    rec = malloc((size_t)(s * RATE + 2 * BLOCK) * sizeof *rec);
    nrec = 0;
    run(s);
    float *r = rec;
    rec = 0;
    return r;
}
static double level(const float *x, long n)      /* dB */
{
    double e = 0.0;
    long i;
    for (i = 0; i < n; i++)
        e += (double)x[i] * x[i];
    return 10.0 * log10(e / (double)n + 1e-20);
}
static double sounds(double s) { float *x = hear(s); double d = level(x, nrec); free(x); return d; }
static double tone(const float *x, long n, double f, double *rest)       /* how loud the tone f is in x; what else there is, in dB
                                                                            * under it */
{
    double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0, e = 0, det, a, b;
    long i;
    for (i = 0; i < n; i++) {
        double c = cos(2 * M_PI * f * (double)i / RATE), s = sin(2 * M_PI * f * (double)i / RATE);
        cc += c * c; ss += s * s; cs += c * s; xc += x[i] * c; xs += x[i] * s;
    }
    det = cc * ss - cs * cs;
    a = (xc * ss - xs * cs) / det;
    b = (xs * cc - xc * cs) / det;
    for (i = 0; i < n; i++) {
        double r = x[i] - a * cos(2 * M_PI * f * (double)i / RATE) - b * sin(2 * M_PI * f * (double)i / RATE);
        e += r * r;
    }
    if (rest)
        *rest = 10.0 * log10(e / (double)n / ((a * a + b * b) / 2.0 + 1e-20) + 1e-20);
    return sqrt(a * a + b * b);
}
static double step_in(const float *x, long n)    /* the largest step from one sample to the next */
{
    double m = 0.0;
    long i;
    for (i = 1; i < n; i++)
        m = fabs((double)x[i] - x[i - 1]) > m ? fabs((double)x[i] - x[i - 1]) : m;
    return m;
}
static void down(int b) { vibe_wasm_event(VIBE_EV_BUTTON, b, 1, 0, 0); }
static void up(int b) { vibe_wasm_event(VIBE_EV_BUTTON, b, 0, 0, 0); }
static void tap(int b) { down(b); run(0.04); up(b); run(0.04); }
static void held(int b, double s) { down(b); run(s); up(b); run(0.04); }
static void knob(int k, int clicks) { vibe_wasm_event(VIBE_EV_ENCODER, k, 0, (float)clicks, 0); run(0.02); }
static void only_tape(void)              /* the band and the metronome silent */
{
    int p;
    for (p = 0; p < FL_NPART; p++) {
        FL.tr[p].mute = 1;
        fl_eng_level(p, 0.0f);
    }
    FL.click = 0;
}
static void take(int bars)               /* a loop of so many bars, of what is at IN 1, from the next bar line */
{
    tap(VB_K3);
    while (TP.state != TAPE_REC) blk();
    while (TP.bars_so_far < bars - 1) blk();
    run(0.3);
    tap(VB_K3);
    while (TP.state != TAPE_PLAY) blk();
}
static void daw(double bpm, int playing)
{
    H.has = 1;
    H.bpm = bpm;
    H.playing = playing;
    vibe_wasm_event(VIBE_EV_TRANSPORT, VIBE_TRANSPORT_TEMPO, 0, (float)bpm, 0);
    vibe_wasm_event(VIBE_EV_TRANSPORT, VIBE_TRANSPORT_PLAY, playing, 0, 0);
}
static void lock(int key, int type)      /* effect key 0..11 given this effect and locked, as by hand */
{
    vibe_wasm_event(VIBE_EV_PAD, 4 + key, 1, 1.0f, 0); run(0.02);
    while (FL.fx_slot[key].type != type)
        knob(VE_A, 1);
    knob(VE_4, 1);
    vibe_wasm_event(VIBE_EV_PAD, 4 + key, 0, 0, 0); run(0.02);
}
static int visit(int (*what)(void))      /* a process of its own: the firmware starts afresh on what the store has */
{
    int st = 0;
    pid_t p;
    fflush(stdout);
    p = fork();
    if (!p) {
        int ok;
        vibe_wasm_init((float)RATE);
        run(0.2);
        ok = what();
        fflush(stdout);
        _exit(ok && !fails ? 0 : 1);
    }
    waitpid(p, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st))
        fails++;
    return WIFEXITED(st) && !WEXITSTATUS(st);
}

/* ---------------------------------------------------------------------------------------------- lines --- */
static double ms_to_line(void) { int32_t t = FL.tick % FL.bar; return (double)(FL.bar - t) / (FL.tempo * 960.0 / 60000.0); }
static void k3_around(double before, double after) /* K3 down `before` ms ahead of the next bar line, up `after` ms past it */
{
    while (ms_to_line() > before + 3.0 || ms_to_line() < before - 3.0) blk();
    down(VB_K3);
    run((before + after) * 0.001);
    up(VB_K3);
    run(0.006);
}
static void lines(void)
{
    vibe_wasm_init((float)RATE);
    amp = 0.3f;
    run(0.3);
    tap(VB_PLAY);
    run(2.5);
    CHECK(FL.run == 2, "the song runs (run %d)", FL.run);
    k3_around(50, 60);
    CHECK(TP.state == TAPE_REC, "K3 down 50 ms before a bar line, up 60 ms after: recording from that line (state %d)", TP.state);
    run(2.5);
    k3_around(40, 70);
    CHECK(TP.state == TAPE_PLAY && TP.bars == 2, "closed the same way two bars on: plays, 2 bars (state %d, bars %d)", TP.state, TP.bars);
    amp = 0.0f;
    run(0.5);
    CHECK(TP.peak > 0.05f, "and the loop sounds (peak %.3f)", (double)TP.peak);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_EMPTY, "K3 held a second: wiped (state %d)", TP.state);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_PLAY && TP.bars == 2, "held once more: back (state %d, bars %d)", TP.state, TP.bars);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_EMPTY, "and wiped again (state %d)", TP.state);
    amp = 0.3f;
    k3_around(400, -200);                /* a tap well before the line: armed, recording from the line */
    CHECK(TP.state == TAPE_ARMED, "a tap 400 ms before the line: armed (state %d)", TP.state);
    run(0.3);
    CHECK(TP.state == TAPE_REC, "and recording from the line (state %d)", TP.state);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_EMPTY, "held while it records: the take is gone (state %d)", TP.state);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_EMPTY, "and what was there before it too (state %d)", TP.state);
    k3_around(400, -200);
    run(0.8);
    k3_around(500, 140);                 /* held long across the line (over a tenth of a second past it): the next line */
    CHECK(TP.state == TAPE_CLOSING, "a tap held 140 ms past the line: closes at the next one (state %d)", TP.state);
}

/* ----------------------------------------------------------------------------- where the loop is --- */
static double beat0;                     /* the beat its first frame belongs to */
static double off_by(double beat, double bpm)    /* ms the loop is ahead of its place */
{
    double len = TP.bars * 4.0, e = (double)TP.pos01 - fmod(fmod(beat - beat0, len) + len, len) / len;
    e -= floor(e + 0.5);
    return e * len * 60000.0 / bpm;
}
static void time_at(double bpm, int clk)
{
    double lo = 1e9, hi = -1e9, last = 0.0, jump = 0.0, first = 0.0;
    long i, n = (long)(60.0 * RATE / BLOCK);
    vibe_wasm_init((float)RATE);
    amp = 0.2f;
    if (clk) {
        run(0.3);
        C.per = 15.0 / bpm;
        C.next = C.from = C.now;
        run(3.0);
        tap(VB_PLAY);
    } else {
        run(0.3);
        daw(bpm, 1);
    }
    run(1.0);
    tap(VB_K3);
    while (TP.state != TAPE_REC) blk();
    beat0 = floor((clk ? (C.now - C.from) * bpm / 60.0 : H.beat) * 4.0 + 0.5) / 4.0;      /* (PLAY waited for a pulse: a
                                                                                          * sixteenth) */
    while (TP.bars_so_far < 3) blk();
    run(0.3);
    tap(VB_K3);
    while (TP.state != TAPE_PLAY) blk();
    for (i = 0; i < n; i++) {
        double e;
        blk();
        e = off_by(clk ? (C.now - C.from) * bpm / 60.0 : H.beat, bpm);
        if (!i)
            first = e;
        else if (fabs(e - last) > jump)
            jump = fabs(e - last);
        last = e;
        lo = e < lo ? e : lo;
        hi = e > hi ? e : hi;
    }
    CHECK(TP.bars == 4, "%s at %.1f BPM: a loop of 4 bars (%d)", clk ? "CLK IN" : "a DAW", bpm, TP.bars);
    CHECK(hi - lo < (clk ? 8.0 : 2.0) && fabs(first) < 25.0, "a minute on it is where it was: from %.1f to %.1f ms", lo, hi);
    CHECK(jump < 1.5, "and never jumped (%.2f ms from one block to the next)", jump);
}
static void mid(void)
{
    double e, worst = 0.0;
    int k;
    static const double AT[5] = {17.4, 6.0, 30.95, 8.0, 101.7};
    vibe_wasm_init((float)RATE);
    amp = 0.2f;
    run(0.3);
    daw(111.3, 1);
    take(1);
    beat0 = 0.0;                         /* (one bar: only its place in the bar counts) */
    run(1.0);
    e = off_by(H.beat, H.bpm);
    CHECK(fabs(e) < 5.0, "a loop of a bar plays %.1f ms from the DAW's bar", e);
    for (k = 0; k < 5; k++) {            /* stopped, and started elsewhere */
        daw(111.3, 0);
        run(0.4);
        H.beat = AT[k];
        daw(111.3, 1);
        run(0.05);
        e = off_by(H.beat, H.bpm);
        worst = fabs(e) > worst ? fabs(e) : worst;
        run(0.7);
    }
    CHECK(worst < 6.0, "started at five other places, some in mid-bar: it is there within 50 ms (%.1f ms off)", worst);
    for (worst = 0.0, k = 0; k < 5; k++) {   /* the playhead moved while it plays */
        H.beat = AT[k] + 0.37;
        run(0.05);
        e = off_by(H.beat, H.bpm);
        worst = fabs(e) > worst ? fabs(e) : worst;
        run(0.7);
    }
    CHECK(worst < 6.0, "the DAW's playhead moved five times while it plays: the same (%.1f ms off)", worst);
}

/* ------------------------------------------------------------------------------------- what is heard --- */
static void layer(int steps)
{
    float *x;
    double a = 0.0, sum = 0.0, r;
    long i;
    int k, n = 0;
    vibe_wasm_init((float)RATE);
    run(0.3);
    take(1);                             /* (a bar of silence) */
    tap(VB_STOP);
    only_tape();
    for (down(VB_SHIFT), k = 0; k < abs(steps); k++)     /* another tempo */
        knob(VE_A, steps > 0 ? 1 : -1);
    up(VB_SHIFT);
    knob(VE_1, 0);
    TP.mon = 0.0f;
    TP.level = 0.79f;                    /* (its square times 1.6: as loud as it came) */
    tap(VB_PLAY);
    run(1.0);
    freq = 997.0;
    amp = 0.3f;
    run(0.2);
    tap(VB_K3);
    run(1.2);
    tap(VB_K3);
    run(0.3);
    amp = 0.0f;
    run(1.0);
    CHECK(TP.state == TAPE_PLAY, "a layer of 1.2 s over a loop taken at 120, played at %d", FL.tempo);
    x = hear(4.0);
    for (i = 0; i + 4800 <= nrec; i += 4800) {   /* (tenths of a second; not those the layer begins or ends in) */
        double t = tone(x + i, 4800, freq, &r);
        if (t > 0.285) {
            sum += pow(10.0, r / 10.0);
            a = t > a ? t : a;
            n++;
        }
    }
    r = n ? 10.0 * log10(sum / n) : 0.0;
    CHECK(n > 15 && a < 0.305, "it comes back as loud as it came (%.3f of 0.3, in %d tenths of a second)", a, n);
    CHECK(r < -38.0, "and clean: all else is %.1f dB under it", r);
    free(x);
}
static void edges(void)
{
    float *x;
    double m = 0.0, s;
    int k;
    vibe_wasm_init((float)RATE);
    freq = 110.0;
    amp = 0.3f;
    run(0.3);
    take(2);
    tap(VB_STOP);
    only_tape();
    TP.mon = 0.0f;
    TP.level = 0.79f;
    tap(VB_PLAY);
    amp = 0.0f;
    run(1.0);
    x = hear(4.2);                       /* once round, its seam too */
    s = step_in(x, nrec);
    CHECK(level(x, nrec) > -15.0 && s < 0.006, "a tone goes round and its seam is not heard (the largest step %.4f)", s);
    free(x);
    for (k = 0; k < 6; k++) {
        down(k & 1 ? VB_PLAY : VB_STOP);
        x = hear(0.171 + 0.0113 * k);
        s = step_in(x, nrec);
        m = s > m ? s : m;
        free(x);
        up(k & 1 ? VB_PLAY : VB_STOP);
        x = hear(0.4 + 0.0171 * k);
        s = step_in(x, nrec);
        m = s > m ? s : m;
        free(x);
    }
    CHECK(m < 0.011, "STOP and PLAY three times: no step in the sound (the largest %.4f)", m);
    down(VB_SHIFT); run(0.02);
    down(VB_K3);
    x = hear(0.3);
    m = step_in(x, nrec);
    free(x);
    up(VB_K3);
    x = hear(0.3);
    s = step_in(x, nrec);
    CHECK(TP.mute && m < 0.006 && s < 0.006, "muted: no step (%.4f)", s > m ? s : m);
    free(x);
    tap(VB_K3);
    up(VB_SHIFT);
    CHECK(!TP.mute && sounds(0.5) > -15.0, "and heard again");
    down(VB_K3);
    x = hear(1.5);
    s = step_in(x, nrec);
    CHECK(TP.state == TAPE_EMPTY && level(x + nrec - 4800, 4800) < -90.0 && s < 0.006, "wiped while it plays: silent, no step (%.4f)", s);
    up(VB_K3);
    free(x);
}
static void loop_and_layer(void)         /* two bars of a tone at 220 Hz, and one at 997 laid over them */
{
    freq = 220.0;
    amp = 0.2f;
    run(0.3);
    take(2);
    amp = 0.0f;
    run(0.5);
    freq = 997.0;
    amp = 0.1f;
    tap(VB_K3);
    run(5.0);                            /* (more than once round) */
    tap(VB_K3);
    amp = 0.0f;
    run(0.5);
    only_tape();
    TP.mon = 0.0f;
}
static double both[2];
static void both_heard(void)             /* how loud either tone is now, over a second */
{
    float *x = hear(1.0);
    both[0] = tone(x, nrec, 220.0, 0);
    both[1] = tone(x, nrec, 997.0, 0);
    free(x);
}
static void undo(void)
{
    double a;
    vibe_wasm_init((float)RATE);
    loop_and_layer();
    both_heard();
    a = both[0];
    CHECK(a > 0.15 && both[1] > 0.05, "a loop (%.3f) and a layer over it (%.3f)", a, both[1]);
    down(VB_K3);
    run(1.02);
    CHECK(TP.state == TAPE_PLAY && TP.says == TAPE_SAYS_UNDONE, "K3 held: UNDONE, and the loop plays on (state %d)", TP.state);
    up(VB_K3);
    run(0.1);
    both_heard();
    CHECK(fabs(both[0] - a) < 0.002 && both[1] < 0.0005, "the layer is gone (%.4f), the loop as it was (%.3f)", both[1], both[0]);
    held(VB_K3, 1.2);
    CHECK(TP.state == TAPE_EMPTY && sounds(0.5) < -90.0, "K3 held again: wiped");
    held(VB_K3, 1.2);
    both_heard();
    CHECK(TP.state == TAPE_PLAY && fabs(both[0] - a) < 0.002 && both[1] < 0.0005, "and again: the loop is back (%.3f)", both[0]);
    held(VB_RETURN, 2.4);
    CHECK(TP.state == TAPE_EMPTY, "RETURN held, a new song: it has no TAPE (state %d)", TP.state);
}

/* ------------------------------------------------------------------------------- what a project keeps --- */
static int saves(void)
{
    loop_and_layer();
    TP.mon = 1.0f;
    down(VB_K3);
    knob(VE_1, -3);                      /* K3 held: the TAPE's level, what comes in heard, the input's kind */
    knob(VE_2, -8);
    knob(VE_3, 2);
    up(VB_K3);
    run(0.1);
    CHECK(fabsf(TP.level - 0.70625f) < 1e-4f && TP.mon == 0.75f && TP.kind == 2, "level %.3f, hear %.2f, GUITAR", (double)TP.level, (double)TP.mon);
    vibe_wasm_event(VIBE_EV_SAVE, 0, 0, 0, 0);
    CHECK(ST[2].n > 300000 && ST[3].n == 24, "the project is saved while it plays (tape.fl %d bytes)", ST[2].n);
    ST[2].b[0] ^= 1;                     /* (nothing has changed since: not written again) */
    vibe_wasm_event(VIBE_EV_SAVE, 0, 0, 0, 0);
    ST[2].b[0] ^= 1;
    CHECK(ST[2].b[0] == 'T', "and once is enough");
    return 1;
}
static int opens(void)
{
    int p, k, n = 0;
    double d;
    for (p = 0; p < FL_NPART; p++)
        for (k = 0; k < FL_NKNOB; k++)
            n += fl_eng_knob_now(p, k) == fl_eng_knob_home(p, k);
    CHECK(n == FL_NPART * FL_NKNOB, "opened again: its sounds are to the hair as they were made (%d values)", n);
    CHECK(TP.state == TAPE_PLAY && TP.bars == 2 && fabsf(TP.level - 0.70625f) < 1e-4f && TP.mon == 0.75f && TP.kind == 2,
          "its loop of 2 bars, its level, its input (state %d, %.4f)", TP.state, (double)TP.level);
    d = sounds(3.0);
    CHECK(d < -190.0, "silent until PLAY (%.0f dB)", d);
    only_tape();
    TP.mon = 0.0f;
    tap(VB_PLAY);
    run(0.5);
    both_heard();
    CHECK(both[0] > 0.12 && both[1] > 0.05, "then both tones are there (%.3f, %.3f)", both[0], both[1]);
    held(VB_K3, 1.2);
    tap(VB_STOP);
    run(6.0);                            /* (stopped and untouched: the song keeps itself) */
    CHECK(TP.state == TAPE_EMPTY && ST[2].n == 32, "wiped, stopped and left alone: the file says so (%d bytes)", ST[2].n);
    return 1;
}
static int opens_empty(void) { CHECK(TP.state == TAPE_EMPTY && fabsf(TP.level - 0.70625f) < 1e-4f, "opened once more: empty, its level kept"); return 1; }
static int spoilt_ok(void)               /* whatever the file says: no loop, silence, and a take works */
{
    int ok = TP.state == TAPE_EMPTY && sounds(0.5) < -190.0;
    amp = 0.2f;
    take(1);
    amp = 0.0f;
    run(0.3);
    return ok && TP.state == TAPE_PLAY && TP.peak > 0.05f;
}
static int locks_on(void)
{
    tap(VB_PLAY);
    run(1.0);
    lock(0, FL_FX_REPEAT);
    lock(5, FL_FX_LOWPASS);
    lock(6, FL_FX_BUILD);
    run(1.0);
    vibe_wasm_event(VIBE_EV_SAVE, 0, 0, 0, 0);
    CHECK(FL.fx_latch == 0x61u, "REPEAT, LOW PASS and BUILD locked, saved (%04x)", FL.fx_latch);
    return 1;
}
static int locks_back(void)
{
    double d;
    CHECK(FL.fx_latch == 0x61u, "opened again: they are locked (%04x)", FL.fx_latch);
    d = sounds(4.0);
    CHECK(d < -190.0, "and silent until PLAY (%.0f dB)", d);
    tap(VB_PLAY);
    d = sounds(6.0);
    CHECK(d > -30.0, "then they play (%.1f dB)", d);
    return 1;
}
static void keep(void)
{
    static const struct { int at, v; } BAD[] = {{0, 0}, {4, 1}, {8, 0x7F}, {11, 0x7F}, {14, 0x7F}, {15, 0xFF}, {19, 0xFF}, {20, 0}, {21, 200}, {23, 9}, {40000, 0x55}};
    kept *good = malloc(sizeof *good);
    int k, n = 0, m = (int)(sizeof BAD / sizeof BAD[0]);
    visit(saves);
    memcpy(good, &ST[2], sizeof *good);
    visit(opens);
    visit(opens_empty);
    for (k = 0; k < m + 3; k++) {
        ST[0].n = ST[1].n = ST[3].n = 0;
        memcpy(&ST[2], good, sizeof *good);
        if (k < m)
            ST[2].b[BAD[k].at] = (uint8_t)(ST[2].b[BAD[k].at] == BAD[k].v ? BAD[k].v ^ 0x33 : BAD[k].v);
        else
            ST[2].n = k == m ? 31 : k == m + 1 ? 32 : ST[2].n - 1;       /* cut short */
        n += visit(spoilt_ok);
    }
    CHECK(n == m + 3, "a file that is spoilt or cut short, %d ways: no loop, and a new take works (%d)", m + 3, n);
    for (k = 0; k < 4; k++)
        ST[k].n = 0;
    visit(locks_on);
    visit(locks_back);
    free(good);
}

/* --------------------------------------------------------------------------------- STOP and the locks --- */
static int which;
static int locked_stop(void)             /* locked while the song plays, stopped, started again */
{
    double a, b, c;
    tap(VB_PLAY);
    run(2.5);
    lock(0, which);
    run(2.0);
    tap(VB_STOP);
    run(9.5);
    a = sounds(1.0);
    tap(VB_PLAY);
    run(0.2);
    b = sounds(1.6);
    c = sounds(3.0);
    if (a > -120.0 || b < -30.0 || (c < -30.0 && which != FL_FX_STOP))
        printf("     %s: %.0f dB ten seconds after STOP; PLAY: %.0f dB, then %.0f dB\n", fl_eng_fx_name(which), a, b, c);
    return a < -120.0 && b > -30.0 && (c > -30.0 || which == FL_FX_STOP);
}
static int locked_first(void)            /* locked before anything has played */
{
    double a, b;
    lock(0, which);
    a = sounds(2.0);
    tap(VB_PLAY);
    b = sounds(6.0);
    if (a > -190.0 || b < -30.0)
        printf("     %s: %.0f dB before the first PLAY, %.0f dB after it\n", fl_eng_fx_name(which), a, b);
    return a < -190.0 && b > -30.0;
}
static void locks(int from, int to)
{
    int n = 0, m = 0;
    for (which = from; which < to && which < FL_NFXT; which++) {
        n += visit(locked_stop);
        m += visit(locked_first);
    }
    CHECK(n == which - from, "effects %d to %d, locked: STOP is silence, and PLAY is music (%d)", from, which - 1, n);
    CHECK(m == which - from, "and locked before the first PLAY (%d)", m);
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "lines", *v = argc > 2 ? argv[2] : "0";
    ST = mmap(0, 4 * sizeof *ST, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (ST == MAP_FAILED)
        return 2;
    if (!strcmp(w, "time")) time_at(atof(v), 0);
    else if (!strcmp(w, "clk")) time_at(atof(v), 1);
    else if (!strcmp(w, "mid")) mid();
    else if (!strcmp(w, "layer")) layer(atoi(v));
    else if (!strcmp(w, "edges")) edges();
    else if (!strcmp(w, "undo")) undo();
    else if (!strcmp(w, "keep")) keep();
    else if (!strcmp(w, "locks")) locks(atoi(v), argc > 3 ? atoi(argv[3]) : FL_NFXT);
    else lines();
    if (fails)
        printf("tape %s: %d FAILED\n", w, fails);
    else
        printf("tape %s: all passed\n", w);
    return fails != 0;
}
