/* FMLOOP for the VIBE FM: the TAPE. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * K3 tapped: armed; it records from the next bar line (from a stop the song starts and one bar is counted in);
 * tapped again it closes at the next bar line and plays round, in whole bars, as the note loops do; then each tap
 * switches adding a layer on and off. Held a second: wiped. With SHIFT: muted. K3 acts when it comes up (so that
 * K3 held with the knobs sets the levels without a tap), but a tap that went down before a bar line and came up
 * just after it (a tenth of a second at most) counts at that line: the take starts there, or the loop closes there.
 *
 * Where the sound is: the engine makes 44.1 kHz in chunks of 32 frames; fl_vibe_tape is called in each chunk after the
 * four parts, so the TAPE goes through the room, the echo and the punch-in effects. IN 1 comes at the host's rate: it
 * is kept in a ring and read at the engine's rate through a windowed sinc, a fixed DH frames late (so that what a
 * chunk needs has always come). What is played in was played to what was heard: it is written TP.lrt + DH host frames
 * and the engine's own delay (FL_ENG_LATE) earlier than it came, so a layer lands where it was played. The loop's place follows the song's bars: at each bar
 * line its place is checked and the speed is nudged (a tenth of a cent at most), or set, after a stop or a section. */
#include "vibe.h"
#include "fl_seq.h"
#include "tape.h"

void *memset(void *, int, size_t);

tape_t TP = {0, 0, 0, 0, 0.0f, 0.0f, 0.0f, TAPE_LEVEL_HOME, TAPE_MON_HOME, 0, 0};

#define TMAX (44100 * 150)              /* two and a half minutes */
#define XF 256                          /* the loop's seam: a crossfade this long */
#define IHN 8192u
#define DH 160
static int16_t T[TMAX + XF + 64];
static float IH[IHN];
static uint64_t ih_n, ef;
static int pass;
static double bstep, c0;
static float K2[513][32];

static int run_was, skip, tail;
static int32_t tick_was, bar_was;
static int32_t barc, origin;
static double L, pos, rate_fix = 1.0, barlen;
static uint64_t rec_e0, chunk_e0, bar_e0;
static int bar_ok;                      /* (bar_e0 is the last bar line of the song as it runs now) */
static int64_t tail_end;
static float tempo_rec, g;

static double dsin(double x)
{
    const double PI = 3.14159265358979323846;
    double x2, t, r;
    int k;
    x -= 2.0 * PI * (double)(int64_t)(x / (2.0 * PI));
    if (x > PI) x -= 2.0 * PI;
    if (x < -PI) x += 2.0 * PI;
    if (x > PI / 2) x = PI - x;
    if (x < -PI / 2) x = -PI - x;
    x2 = x * x;
    t = r = x;
    for (k = 1; k < 12; k++) {
        t *= -x2 / (double)((2 * k) * (2 * k + 1));
        r += t;
    }
    return r;
}
void tape_init(float host_sr, double step, double c, int ps)
{
    const double PI = 3.14159265358979323846;
    double fc = 0.478 * (host_sr > 44100.0f ? 44100.0 / host_sr : 1.0);
    int p, m;
    pass = ps;
    bstep = step;
    c0 = c;
    for (p = 0; p <= 512; p++) {
        double f = (double)p / 512.0, sum = 0.0, h[32];
        for (m = 0; m < 32; m++) {
            double t = (double)(m - 15) - f, x = 2.0 * fc * t;
            double s = x > -1e-9 && x < 1e-9 ? 1.0 : dsin(PI * x) / (PI * x);
            double w = t <= -16.0 || t >= 16.0 ? 0.0 : 0.42 + 0.5 * dsin(PI * t / 16.0 + PI / 2) + 0.08 * dsin(PI * t / 8.0 + PI / 2);
            h[m] = s * w;
            sum += h[m];
        }
        for (m = 0; m < 32; m++)
            K2[p][m] = (float)(h[m] / sum);
    }
}

void tape_input(const float *in, int frames)
{
    int i;
    float pk = TP.in_peak * 0.9f;
    for (i = 0; i < frames; i++) {
        float x = in ? in[i] : 0.0f;
        if (x != x || x > 4.0f || x < -4.0f) x = 0.0f;    /* (nothing that is not a sound gets in) */
        IH[(ih_n + (uint64_t)i) & (IHN - 1u)] = x;
        if (x < 0.0f) x = -x;
        if (x > pk) pk = x;
    }
    ih_n += (uint64_t)frames;
    TP.in_peak = pk;
}
static float in_at(uint64_t e)          /* IN 1 at engine frame e, DH host frames late */
{
    double hf = ((double)e - c0) / bstep - DH;
    int64_t i = (int64_t)hf;
    int m;
    float s = 0.0f;
    const float *k;
    if (hf < 16.0)
        return 0.0f;
    if ((int64_t)ih_n - i > (int64_t)IHN - 40)
        return 0.0f;                    /* (gone from the ring) */
    if (pass)
        return i < (int64_t)ih_n ? IH[(uint64_t)i & (IHN - 1u)] : 0.0f;
    if (i + 16 >= (int64_t)ih_n)
        return 0.0f;
    k = K2[(int)((hf - (double)i) * 512.0 + 0.5)];
    for (m = 0; m < 32; m++)
        s += k[m] * IH[(uint64_t)(i - 15 + m) & (IHN - 1u)];
    return s;
}
static int16_t to16(float x)
{
    x = x > 0.999f ? 0.999f : x < -0.999f ? -0.999f : x;
    return (int16_t)(x * 32767.0f);
}

static void rec_from(uint64_t e)        /* the first take starts at engine frame e (a bar line) */
{
    TP.state = TAPE_REC;
    TP.bars_so_far = 0;
    rec_e0 = e;
    origin = barc;
    tempo_rec = (float)FL.tempo;
    barlen = (double)FL.bar * 2756.25 / (double)FL.tempo;
}
static void close_loop(void);
#define GRACE 4410u                     /* a tenth of a second at the engine's rate */
static int64_t wlag_now(void) { return (int64_t)((double)(DH + TP.lrt) * bstep + 0.5) + FL_ENG_LATE; }
static int late(int held_ms)            /* K3 went down before the last bar line and came up just after it */
{
    uint64_t since = ef - bar_e0;
    return FL.run == 2 && bar_ok && since <= GRACE && since <= (uint64_t)(held_ms > 0 ? held_ms : 0) * 441u / 10u + 64u;
}
void tape_cmd(int cmd, int held_ms)
{
    switch (cmd) {
    case TAPE_TAP:
        switch (TP.state) {
        case TAPE_EMPTY:
            if (late(held_ms)) {         /* the take from that bar line: what came in since is written at once */
                int64_t w = wlag_now(), at;
                uint64_t e;
                rec_from(bar_e0);
                for (e = bar_e0; e < ef; e++)
                    if ((at = (int64_t)(e - rec_e0) - w) >= 0)
                        T[at] = to16(in_at(e));
            } else {
                TP.state = TAPE_ARMED;
                skip = FL.run != 2;
            }
            break;
        case TAPE_ARMED: TP.state = TAPE_EMPTY; break;
        case TAPE_REC:
            if (late(held_ms) && TP.bars_so_far > 0) {   /* closed at that bar line: it plays from there */
                close_loop();
                pos = (double)(ef - bar_e0);
            } else
                TP.state = TAPE_CLOSING;
            break;
        case TAPE_PLAY: TP.state = TAPE_DUB; break;
        case TAPE_DUB: TP.state = TAPE_PLAY; break;
        default: break;
        }
        break;
    case TAPE_WIPE:
        TP.state = TAPE_EMPTY;
        TP.bars = TP.bars_so_far = 0;
        TP.pos01 = 0.0f;
        tail = 0;
        break;
    default:
        TP.mute = !TP.mute;
        break;
    }
}

static void close_loop(void)            /* at a bar line: the take becomes the loop */
{
    TP.bars = TP.bars_so_far;
    L = (double)TP.bars * barlen;
    pos = 0.0;
    rate_fix = 1.0;
    TP.state = TAPE_PLAY;
    tail = 1;                           /* what was played up to the bar line is still coming in */
    tail_end = (int64_t)L + XF + 2;
}
static void bar_line(void)
{
    double want, d;
    bar_e0 = chunk_e0;
    bar_ok = 1;
    switch (TP.state) {
    case TAPE_ARMED:
        if (skip) {                     /* (from a stop: the first bar is counted in) */
            skip = 0;
            break;
        }
        rec_from(chunk_e0);
        break;
    case TAPE_REC:
    case TAPE_CLOSING:
        TP.bars_so_far++;
        if (TP.state == TAPE_CLOSING || (double)(TP.bars_so_far + 1) * barlen > (double)TMAX)
            close_loop();
        break;
    case TAPE_PLAY:
    case TAPE_DUB:                      /* where the loop should be at this bar line, and how far it is from it */
        want = (double)(((barc - origin) % TP.bars + TP.bars) % TP.bars) * barlen;   /* (in the tape's own frames) */
        d = pos - want;
        if (d > L / 2) d -= L;
        if (d < -L / 2) d += L;
        if (d > 2000.0 || d < -2000.0) {
            pos = want;
            rate_fix = 1.0;
        } else {
            rate_fix = 1.0 - 0.25 * d / barlen;
            if (rate_fix > 1.0001) rate_fix = 1.0001;
            if (rate_fix < 0.9999) rate_fix = 0.9999;
        }
        break;
    default:
        break;
    }
}

void fl_vibe_tape(float *l, float *r, float *verb_in, int n);
void fl_vibe_tape(float *l, float *r, float *verb_in, int n)
{
    uint64_t e0 = ef;
    int i, run = FL.run == 2, play;
    int64_t wlag = wlag_now();
    float pk = TP.peak * 0.93f, want_g;
    double rate;
    (void)verb_in;
    chunk_e0 = e0;
    ef += (uint64_t)n;
    if (run) {                          /* a bar line in this chunk: the song's start, a bar's start, a section's top */
        int32_t bi = FL.tick / FL.bar;
        if (!run_was) {
            barc = 0;
            bar_line();
        } else if (bi != bar_was || FL.tick < tick_was) {
            barc++;
            bar_line();
        }
        bar_was = bi;
        tick_was = FL.tick;
    } else if (run_was) {               /* the song stopped: a first take is lost, a layer ends, an armed TAPE waits */
        bar_ok = 0;
        if (TP.state == TAPE_REC || TP.state == TAPE_CLOSING) {
            TP.state = TAPE_EMPTY;
            TP.bars_so_far = 0;
        } else if (TP.state == TAPE_DUB)
            TP.state = TAPE_PLAY;
        else if (TP.state == TAPE_ARMED)
            skip = 1;
    }
    run_was = run;
    play = run && (TP.state == TAPE_PLAY || TP.state == TAPE_DUB) && L > 1.0;
    rate = play ? (double)FL.tempo / (double)tempo_rec * rate_fix : 1.0;
    want_g = play && !TP.mute ? TP.level * TP.level * 1.6f : 0.0f;
    for (i = 0; i < n; i++) {
        uint64_t e = e0 + (uint64_t)i;
        float x = (TP.state == TAPE_REC || TP.state == TAPE_CLOSING || tail || TP.state == TAPE_DUB) ? in_at(e) : 0.0f;
        if (TP.state == TAPE_REC || TP.state == TAPE_CLOSING || tail) {      /* the first take, written as it came */
            int64_t at = (int64_t)(e - rec_e0) - wlag;
            if (at >= 0 && at < (int64_t)(sizeof T / sizeof T[0]))
                T[at] = to16(x);
            if (tail && at >= tail_end) {   /* all of it is in: the seam is smoothed, what went past it fades in */
                int j, Ln = (int)L;
                for (j = 0; j < XF; j++) {
                    float a = (float)j / XF;
                    T[j] = (int16_t)((float)T[j] * a + (float)T[Ln + j] * (1.0f - a));
                }
                tail = 0;
            }
        }
        g += (want_g - g) * 0.002f;
        if (play) {
            int k = (int)pos, Ln = (int)L, k1 = k + 1 > Ln ? 0 : k + 1;
            float f = (float)(pos - (double)k), y = ((float)T[k] + f * (float)(T[k1] - T[k])) * (1.0f / 32768.0f) * g;
            l[i] += y;
            r[i] += y;
            y = y < 0.0f ? -y : y;
            if (y > pk) pk = y;
            if (TP.state == TAPE_DUB) {             /* a layer: added where it was played */
                double w = pos - (double)wlag * rate;
                int wi;
                while (w < 0.0) w += L;
                wi = (int)(w + 0.5);
                if (wi > Ln) wi = 0;
                T[wi] = to16((float)T[wi] * (1.0f / 32768.0f) + x);
            }
            pos += rate;
            if (pos >= L)
                pos -= L;
        }
    }
    TP.peak = pk;
    TP.pos01 = play ? (float)(pos / L) : 0.0f;
}
