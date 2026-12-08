/* bass_cal: how much of its own harmonics each bass needs (its .pres) so that a small speaker hears it nearly as well
 * as headphones do. A host program built against the engine's source (it sets a part's value directly).
 * SPDX-License-Identifier: MIT
 *
 * For each bass: a riff in the bass lines' own register (A1 to A2), loudness as ITU-R BS.1770 has it (LUFS) through
 * headphones and through a small speaker's low end (a second-order high-pass at 250 Hz, the FM-1's own speaker); then
 * the least .pres that brings the speaker within GAP dB of the headphones, and the level that puts the riff at TARGET
 * LUFS (test/eng_test.c checks it the same way). Prints the table and, last, the values: name, .pres, level x.
 *   cc -O2 -std=c99 -D_DEFAULT_SOURCE -o bass_cal test/bass_cal.c -lm && ./bass_cal */
#include <math.h>
#include <stdio.h>
#include "../app/fl_engine.c"

#define SECS 4
#define NS (FL_SR * SECS)
#define GAP 5.5
#define TARGET (-11.3)                    /* LUFS of the riff, every bass */
static int32_t obuf[NS * 2];
static void rend(int at, int n)
{
    int k = 0;
    while (k < n) {
        int m = n - k < 256 ? n - k : 256;
        fl_eng_render(obuf + 2 * (at + k), (uint32_t)m, 1.0f);
        k += m;
    }
}
static void riff(int idx, float pres)
{
    static const int L[16] = {33, 33, 45, 33, 40, 40, 43, 45, 38, 38, 50, 38, 36, 36, 43, 44};
    int st, six = FL_SR / 8, at = 0;
    fl_eng_init();
    fl_eng_patch(FL_BASS, idx);
    if (pres >= 0.0f) P[FL_BASS].pres = pres;
    fl_eng_tempo(120.0f);
    for (st = 0; st < 32; st++) {
        fl_eng_sync((float)(st % 16) * 0.25f);
        if (st % 2 == 0) fl_eng_note_on(FL_BASS, L[st / 2], 0.85f, 0, six * 3 / 2);
        rend(at, six);
        at += six;
    }
    rend(at, NS - at);
}
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } bq;
static double bq_run(bq *q, double x)
{
    double y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
static bq shelf(double f0, double gdb, double Q)
{
    double A = pow(10, gdb / 40), w = 2 * M_PI * f0 / FL_SR, al = sin(w) / (2 * Q), c = cos(w), a0;
    bq q = {0};
    a0 = (A + 1) - (A - 1) * c + 2 * sqrt(A) * al;
    q.b0 = A * ((A + 1) + (A - 1) * c + 2 * sqrt(A) * al) / a0;
    q.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) + (A - 1) * c - 2 * sqrt(A) * al) / a0;
    q.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
    q.a2 = ((A + 1) - (A - 1) * c - 2 * sqrt(A) * al) / a0;
    return q;
}
static bq highpass(double f0, double Q)
{
    double w = 2 * M_PI * f0 / FL_SR, al = sin(w) / (2 * Q), c = cos(w), a0 = 1 + al;
    bq q = {0};
    q.b0 = (1 + c) / 2 / a0; q.b1 = -(1 + c) / a0; q.b2 = (1 + c) / 2 / a0;
    q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0;
    return q;
}
static double lufs(int speaker)          /* gated as BS.1770 is: the mean of 400 ms blocks above -70 LUFS */
{
    bq s[2] = {shelf(1681.97, 3.99984, 0.7071752), shelf(1681.97, 3.99984, 0.7071752)};
    bq h[2] = {highpass(38.135, 0.5003), highpass(38.135, 0.5003)};
    bq p[2] = {highpass(250, 0.7071), highpass(250, 0.7071)};
    double acc = 0;
    int i;
    for (i = 0; i < NS; i++) {
        int c;
        for (c = 0; c < 2; c++) {
            double x = obuf[2 * i + c] / 8388608.0;
            if (speaker) x = bq_run(&p[c], x);
            x = bq_run(&h[c], bq_run(&s[c], x));
            acc += x * x;
        }
    }
    return acc > 0 ? -0.691 + 10 * log10(acc / NS) : -99;
}
int main(void)
{
    int i, n = fl_eng_npatch(FL_BASS);
    float best[64];
    printf("%-13s %6s %6s %5s | %5s %6s %6s %5s\n", "bass", "LUFS", "SPKR", "gap", "pres", "LUFS", "SPKR", "gap");
    for (i = 0; i < n && i < 64; i++) {
        double l0, s0, l1, s1, lo = 0, hi = 3;
        int it;
        riff(i, 0.0f); l0 = lufs(0); s0 = lufs(1);
        if (s0 - l0 >= -GAP) hi = 0;
        else
            for (it = 0; it < 14; it++) {
                double m = 0.5 * (lo + hi);
                riff(i, (float)m);
                if (lufs(1) - lufs(0) >= -GAP) hi = m; else lo = m;
            }
        best[i] = (float)hi;
        riff(i, best[i]); l1 = lufs(0); s1 = lufs(1);
        printf("%-13s %6.1f %6.1f %5.1f | %5.2f %6.1f %6.1f %5.1f\n", fl_eng_patch_name(FL_BASS, i), l0, s0, s0 - l0,
               best[i], l1, s1, s1 - l1);
    }
    printf("\n");
    for (i = 0; i < n && i < 64; i++) {
        riff(i, best[i]);
        printf("CAL\t%s\t%.2f\t%.4f\n", fl_eng_patch_name(FL_BASS, i), best[i], pow(10, (TARGET - lufs(0)) / 20));
    }
    return 0;
}
