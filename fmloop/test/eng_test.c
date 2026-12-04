/* Renders every sound of the engine to WAV files and measures them: tuning, level, DC, clicks, clipping, speed.
 * A host program (it may use doubles and libm; the engine may not). SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../app/fl_engine.h"

#define MAXN (FL_SR * 40)
static int32_t buf[MAXN * 2];
static int fails;

static void render(int32_t *b, int n)
{
    int k = 0;
    while (k < n) {                      /* in blocks of 256, as the FM-1 asks for them */
        int m = n - k < 256 ? n - k : 256;
        fl_eng_render(b + 2 * k, (uint32_t)m, 1.0f);
        k += m;
    }
}
static void wav(const char *dir, const char *name, const int32_t *b, int n)
{
    char path[512];
    FILE *f;
    int i;
    uint32_t u;
    uint16_t h;
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    for (i = 0; path[i]; i++)
        if (path[i] == ' ')
            path[i] = '_';
    f = fopen(path, "wb");
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f); u = 36u + (uint32_t)n * 4u; fwrite(&u, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); u = 16; fwrite(&u, 4, 1, f);
    h = 1; fwrite(&h, 2, 1, f); h = 2; fwrite(&h, 2, 1, f);
    u = FL_SR; fwrite(&u, 4, 1, f); u = FL_SR * 4; fwrite(&u, 4, 1, f);
    h = 4; fwrite(&h, 2, 1, f); h = 16; fwrite(&h, 2, 1, f);
    fwrite("data", 1, 4, f); u = (uint32_t)n * 4u; fwrite(&u, 4, 1, f);
    for (i = 0; i < n * 2; i++) {
        int16_t s = (int16_t)(b[i] >> 8);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}
typedef struct { double peak, rms, dc, step; } stat;
static stat measure(const int32_t *b, int from, int to)
{
    stat s = {0, 0, 0, 0};
    double sum = 0, sq = 0, prev = b[2 * from] / 8388608.0;
    int i;
    for (i = from; i < to; i++) {
        double x = b[2 * i] / 8388608.0, d = fabs(x - prev);
        if (fabs(x) > s.peak) s.peak = fabs(x);
        if (d > s.step) s.step = d;
        sum += x;
        sq += x * x;
        prev = x;
    }
    s.dc = sum / (to - from);
    s.rms = sqrt(sq / (to - from));
    return s;
}
/* the pitch of a steady tone near `want` Hz: the autocorrelation's peak, with a parabola through it */
static double pitch_of(const int32_t *b, int from, int n, double want)
{
    double best = -1e30, bl = 0, p0 = FL_SR / want;
    int lag, lo = (int)(p0 * 0.94), hi = (int)(p0 * 1.06) + 2, i;
    static double ac[8192];
    if (hi >= 8190) hi = 8189;
    for (lag = lo - 1; lag <= hi + 1; lag++) {
        double a = 0;
        for (i = 0; i < n; i++)
            a += (double)b[2 * (from + i)] * (double)b[2 * (from + i + lag)];
        ac[lag] = a;
    }
    for (lag = lo; lag <= hi; lag++)
        if (ac[lag] > best) {
            best = ac[lag];
            bl = lag;
        }
    {
        int l = (int)bl;
        double y0 = ac[l - 1], y1 = ac[l], y2 = ac[l + 1], den = y0 - 2 * y1 + y2;
        if (den != 0)
            bl += 0.5 * (y0 - y2) / den;
    }
    return FL_SR / bl;
}
/* how loud a sound is at its loudest: the largest RMS over any 50 ms */
static double loud_of(const int32_t *b, int from, int to)
{
    int w = FL_SR / 20, i, k;
    double best = 0;
    for (i = from; i + w <= to; i += w / 2) {
        double sq = 0;
        for (k = 0; k < w; k++) {
            double x = b[2 * (i + k)] / 8388608.0;
            sq += x * x;
        }
        if (sq > best) best = sq;
    }
    return sqrt(best / w);
}
static void check(int ok, const char *what, const char *name, double got, double limit)
{
    if (!ok) {
        fails++;
        printf("  FAIL %s: %s is %.4f (limit %.4f)\n", name, what, got, limit);
    }
}
static double db(double x) { return x > 1e-9 ? 20.0 * log10(x) : -180.0; }

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0;
    static const char *PN[4] = {"drums", "bass", "chords", "lead"};
    static const int NOTE[4] = {0, 45, 57, 69};
    /* how loud each part's sounds are meant to be alone, dB (one bass or lead note, a chord of four), and each drum's peak */
    static const double TARGET[4] = {0, -15.0, -17.0, -16.0};
    static const double DTARGET[FL_NDRUM] = {-8, -8, -8, -9, -12, -17, -17, -18, -10, -10, -10, -14, -13, -12, -13, -10};
    FILE *cal = getenv("FL_CAL") ? fopen(getenv("FL_CAL"), "w") : 0;
    int part, i, k;
    char name[128];

    fl_eng_init();

    /* ---- tuning of the note table and the two series the engine uses in place of libm ---- */
    {
        double worst = 0;
        for (part = FL_BASS; part <= FL_LEAD; part++) {
            int notes[4] = {33, 45, 60, 84};
            for (k = 0; k < 4; k++) {
                double want = 440.0 * pow(2.0, (notes[k] - 69) / 12.0), got, cents;
                fl_eng_init();
                fl_eng_patch(part, part == FL_LEAD ? 4 : part == FL_BASS ? 2 : 3);     /* the plainest waves */
                fl_eng_knob(part, 1, part == FL_LEAD ? 0.0f : 0.5f);                    /* no vibrato */
                fl_eng_knob(part, 2, 0.0f);
                fl_eng_knob(part, 3, 0.0f);
                fl_eng_note_on(part, notes[k], 1.0f, 0, 0);
                render(buf, FL_SR * 3);
                got = pitch_of(buf, FL_SR / 2, FL_SR * 2, want);
                cents = 1200.0 * log2(got / want);
                if (fabs(cents) > worst) worst = fabs(cents);
                if (fabs(cents) > 3.0) {
                    fails++;
                    printf("  FAIL tuning %s note %d: %.2f Hz, want %.2f (%.2f cents)\n", PN[part], notes[k], got, want, cents);
                }
            }
        }
        printf("tuning: worst error %.2f cents over 12 notes\n", worst);
    }

    /* ---- every tuned sound: a second held, then let go ---- */
    printf("%-7s %-11s %7s %7s %7s %7s %7s %7s\n", "part", "sound", "peak dB", "rms dB", "dc", "step", "tail s", "loud dB");
    for (part = FL_BASS; part <= FL_LEAD; part++)
        for (i = 0; i < fl_eng_npatch(part); i++) {
            stat s, t;
            double loud;
            int n = FL_SR * 5, tail = 0;
            fl_eng_init();
            fl_eng_patch(part, i);
            if (part == FL_CHORDS) {
                fl_eng_note_on(part, 57, 0.8f, 0, 0);
                fl_eng_note_on(part, 60, 0.8f, 0, 0);
                fl_eng_note_on(part, 64, 0.8f, 0, 0);
                fl_eng_note_on(part, 45, 0.8f, 0, 0);
            } else
                fl_eng_note_on(part, NOTE[part], 0.8f, 0, 0);
            render(buf, FL_SR);
            if (part == FL_CHORDS) {
                fl_eng_note_off(part, 57, 0);
                fl_eng_note_off(part, 60, 0);
                fl_eng_note_off(part, 64, 0);
                fl_eng_note_off(part, 45, 0);
            } else
                fl_eng_note_off(part, NOTE[part], 0);
            render(buf + 2 * FL_SR, n - FL_SR);
            s = measure(buf, 0, FL_SR);
            for (k = n - 1; k > FL_SR; k--)
                if (abs(buf[2 * k]) > 8388) {            /* -60 dB */
                    tail = k - FL_SR;
                    break;
                }
            t = measure(buf, n - FL_SR / 2, n);
            loud = db(loud_of(buf, 0, FL_SR));
            printf("%-7s %-11s %7.1f %7.1f %7.4f %7.3f %7.2f %7.1f\n", PN[part], fl_eng_patch_name(part, i), db(s.peak),
                   db(s.rms), s.dc, s.step, tail / (double)FL_SR, loud);
            snprintf(name, sizeof name, "%s-%02d-%s", PN[part], i, fl_eng_patch_name(part, i));
            wav(dir, name, buf, FL_SR * 3);
            if (cal)
                fprintf(cal, "P %d %d %.3f\n", part, i, TARGET[part] - loud);
            check(s.peak < 0.9, "peak", name, s.peak, 0.9);
            check(fabs(loud - TARGET[part]) < 1.5, "loudness, dB", name, loud, TARGET[part]);
            check(fabs(s.dc) < 0.02, "dc", name, s.dc, 0.02);
            check(t.peak < 0.001, "sound 4 s after the keys are let go", name, t.peak, 0.001);
            check(fl_eng_voices() == 0, "voices left on", name, fl_eng_voices(), 0);
        }

    /* ---- every drum of every kit ---- */
    for (i = 0; i < fl_eng_npatch(FL_DRUMS); i++) {
        int n = 0, d;
        fl_eng_init();
        fl_eng_patch(FL_DRUMS, i);
        printf("kit %-10s", fl_eng_patch_name(FL_DRUMS, i));
        for (d = 0; d < FL_NDRUM; d++) {
            stat s;
            fl_eng_drum(d, 1.0f);
            render(buf + 2 * n, FL_SR * 3 / 4);
            s = measure(buf, n, n + FL_SR * 3 / 4);
            printf(" %s %.0f", fl_eng_drum_name(d), db(s.peak));
            snprintf(name, sizeof name, "kit %d %s", i, fl_eng_drum_name(d));
            if (cal && (i == 0 || i == 2))
                fprintf(cal, "D %d %d %.3f\n", i, d, DTARGET[d] - db(s.peak));
            if (i == 0 || i == 2)        /* the other two kits are these retuned and crushed */
                check(fabs(db(s.peak) - DTARGET[d]) < 1.5, "peak, dB", name, db(s.peak), DTARGET[d]);
            check(s.peak < 0.9, "peak", name, s.peak, 0.9);
            n += FL_SR * 3 / 4;
        }
        printf("\n");
        snprintf(name, sizeof name, "drums-%02d-%s", i, fl_eng_patch_name(FL_DRUMS, i));
        wav(dir, name, buf, n);
    }

    /* ---- a tune with everything in it, for the level of the whole and for the effects ---- */
    {
        static const int BASSL[8] = {33, 33, 45, 33, 36, 36, 48, 43};
        static const int CH[4][3] = {{57, 60, 64}, {53, 57, 60}, {48, 52, 55}, {55, 59, 62}};
        static const int LEADL[16] = {69, 72, 76, 72, 81, 79, 76, 72, 69, 72, 76, 79, 76, 74, 72, 71};
        int bars = 18, step, n = 0, steplen = FL_SR * 60 / 120 / 4;      /* sixteenths at 120 */
        stat s;
        fl_eng_init();
        fl_eng_tempo(120.0f);
        for (step = 0; step < bars * 16; step++) {
            int bar = step / 16, st = step % 16, fxn = bar - 2;
            if (st == 0) {
                fl_eng_sync(0.0f);
                for (k = 0; k < FL_NFX; k++)
                    fl_eng_fx(k, 0);
                if (fxn >= 0 && fxn < FL_NFX)
                    fl_eng_fx(fxn, 1);
                for (k = 0; k < 3; k++)
                    fl_eng_note_on(FL_CHORDS, CH[bar & 3][k], 0.7f, 0, steplen * 15);
            }
            if (st % 4 == 0) {
                fl_eng_drum(0, 1.0f);
                fl_eng_click(st == 0);
            }
            if (st % 8 == 4)
                fl_eng_drum(2, 0.9f);
            if (st % 2 == 0)
                fl_eng_drum(5, 0.6f);
            if (st % 2 == 0)
                fl_eng_note_on(FL_BASS, BASSL[(st / 2) & 7] + (bar & 3 ? 0 : 0), 0.9f, 0, steplen * 3 / 2);
            fl_eng_note_on(FL_LEAD, LEADL[st], 0.8f, 0, steplen * 3 / 4);
            render(buf + 2 * n, steplen);
            n += steplen;
        }
        s = measure(buf, 0, FL_SR * 4);
        printf("tune (no effect): peak %.1f dB, rms %.1f dB, step %.3f\n", db(s.peak), db(s.rms), s.step);
        check(s.peak < 0.99, "peak", "tune", s.peak, 0.99);
        check(s.rms > 0.08, "rms", "tune", s.rms, 0.08);
        for (k = 0; k < FL_NFX; k++) {
            stat e = measure(buf, (k + 2) * 16 * steplen, (k + 3) * 16 * steplen);
            printf("  %-10s peak %6.1f rms %6.1f step %.3f\n", fl_eng_fx_name(k), db(e.peak), db(e.rms), e.step);
            snprintf(name, sizeof name, "fx %s", fl_eng_fx_name(k));
            check(e.peak < 0.999, "peak", name, e.peak, 0.999);
            check(e.rms > 0.01, "rms (silent)", name, e.rms, 0.01);
        }
        wav(dir, "tune-effects", buf, n);
    }

    /* ---- speed: every voice sounding, all sends up, an effect on ---- */
    {
        clock_t t0;
        double sec;
        int n = FL_SR * 20;
        fl_eng_init();
        fl_eng_patch(FL_CHORDS, 0);
        fl_eng_patch(FL_LEAD, 8);
        fl_eng_patch(FL_BASS, 4);
        for (k = 0; k < 10; k++)
            fl_eng_note_on(FL_CHORDS, 48 + k * 2, 0.8f, 0, 0);
        for (k = 0; k < 6; k++)
            fl_eng_note_on(FL_LEAD, 60 + k * 3, 0.8f, k & 3, 0);
        for (k = 0; k < 3; k++)
            fl_eng_note_on(FL_BASS, 36 + k * 5, 0.8f, k, 0);
        fl_eng_fx(FL_FX_LOWPASS, 1);
        fl_eng_fx(FL_FX_WOBBLE, 1);
        t0 = clock();
        for (i = 0; i < n; i += 256) {
            if ((i / 256) % 20 == 0)
                for (k = 0; k < 6; k++)
                    fl_eng_drum(k * 2, 1.0f);
            fl_eng_render(buf, 256, 1.0f);
        }
        sec = (double)(clock() - t0) / CLOCKS_PER_SEC;
        printf("speed: %d voices, 20 s of sound in %.3f s on this machine (%.0f times real time)\n", fl_eng_voices(), sec,
               20.0 / sec);
    }
    if (cal)
        fclose(cal);
    printf(fails ? "engine: %d FAILED\n" : "engine: all checks passed\n", fails);
    return fails ? 1 : 0;
}
