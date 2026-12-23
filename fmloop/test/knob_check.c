/* knob_check: how much each sound's four knobs really change it, and how loud each sound is to an ear.
 * A host program (doubles and libm allowed). SPDX-License-Identifier: MIT
 *
 * For every sound: a short phrase of its part (a bass riff with a held note, two chords, a lead line with a long note),
 * played with each knob at 0, where it starts, and 1. Each take becomes a spectrogram of 40 bands (mel-spaced, in dB,
 * floored 60 dB under the take's loudest band); a knob's IMPACT is the mean change in dB, band by band and frame by
 * frame, between its two ends. Under 3 dB a knob is hard to hear (2 dB for a job that moves pitch or time: a
 * vibrato, a slide); under 1.5 dB it might as well not be there. A knob that starts in the middle third of its
 * turn (one that goes both ways from the sound as made) is heard each way from there too: a half (LO, the left end
 * against where it starts; HI, the right end) under half the floor is weak (h), and under 0.5 dB it does nothing
 * (H; QA, 12-08: FAT and PLUCK had left halves like that on six sounds; pitch and timing jobs are left out, as a
 * spectrogram hears them least). It exits 1 if any knob is under its floor or has a half that does nothing.
 * LOUD is the take's loudness as ITU-R BS.1770 has it (K-weighting, the loudest 400 ms) in LUFS; SPKR the same through
 * a small speaker's low end (a second-order high-pass at 250 Hz on top), for the FM-1's own speaker.
 *
 *   knob_check            the table
 *   knob_check csv FILE   the same as CSV */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/fl_engine.h"

#define SECS 4
#define N (FL_SR * SECS)
#define FR 2048
#define HOP 1024
#define NB 40
static int32_t buf[N * 2];
static const char *const PN[4] = {"drums", "bass", "chords", "lead"};

static void render(int at, int n)
{
    int k = 0;
    while (k < n) {
        int m = n - k < 256 ? n - k : 256;
        fl_eng_render(buf + 2 * (at + k), (uint32_t)m, 1.0f);
        k += m;
    }
}
/* the phrase: 120 BPM, sixteenth = 5512 samples */
static void phrase(int part)
{
    static const int BASSL[8] = {36, 36, 48, 36, 43, 43, 46, 48};
    static const int LEADL[8] = {72, 74, 76, 79, 76, 74, 72, 72};
    static const int CHD[2][4] = {{48, 55, 60, 64}, {53, 57, 60, 65}};
    int st, six = FL_SR / 8, at = 0, k;
    fl_eng_tempo(120.0f);
    for (st = 0; st < 32; st++) {
        fl_eng_sync((float)(st % 16) * 0.25f);
        if (part == FL_DRUMS) {
            if (st % 4 == 0) fl_eng_drum(0, 1.0f);
            if (st % 8 == 4) fl_eng_drum(2, 0.9f);
            if (st % 2 == 0) fl_eng_drum(5, 0.6f);
            if (st == 14) fl_eng_drum(6, 0.7f);
            if (st == 22) fl_eng_drum(3, 0.8f);
            if (st == 27) fl_eng_drum(9, 0.8f);
            if (st == 29) fl_eng_drum(8, 0.8f);
            if (st == 24) fl_eng_drum(11, 0.7f);
        } else if (part == FL_BASS) {
            if (st < 16 && st % 2 == 0)
                fl_eng_note_on(part, BASSL[st / 2], 0.9f, 0, six * 3 / 2);
            if (st == 16)
                fl_eng_note_on(part, 36, 0.9f, 0, six * 10);     /* a held note: its body and tail */
            if (st == 28)
                fl_eng_note_on(part, 43, 0.9f, 0, six * 3);
        } else if (part == FL_CHORDS) {
            if (st == 0 || st == 16)
                for (k = 0; k < 4; k++)
                    fl_eng_note_on(part, CHD[st / 16][k], 0.8f, 0, six * 14);
        } else {
            if (st < 16 && st % 2 == 0)
                fl_eng_note_on(part, LEADL[st / 2], 0.85f, 0, six * 2 - 200);
            if (st == 16)
                fl_eng_note_on(part, 79, 0.85f, 0, six * 12);    /* a long note: vibrato and its wait */
        }
        render(at, six);
        at += six;
    }
    render(at, N - at);
}

/* ---- spectrogram ---- */
static void fft(double *re, double *im, int n)
{
    int i, j, k, m;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (m = 2; m <= n; m <<= 1) {
        double a = -2 * M_PI / m;
        for (k = 0; k < n; k += m)
            for (j = 0; j < m / 2; j++) {
                double wr = cos(a * j), wi = sin(a * j);
                double xr = re[k + j + m / 2] * wr - im[k + j + m / 2] * wi, xi = re[k + j + m / 2] * wi + im[k + j + m / 2] * wr;
                re[k + j + m / 2] = re[k + j] - xr; im[k + j + m / 2] = im[k + j] - xi;
                re[k + j] += xr; im[k + j] += xi;
            }
    }
}
#define NFRAME ((N - FR) / HOP + 1)
static double bandlo[NB + 1];
static void spec(double out[NFRAME][NB])
{
    static double re[FR], im[FR];
    int f, i, b;
    double top = -1e9;
    for (f = 0; f < NFRAME; f++) {
        for (i = 0; i < FR; i++) {
            double w = 0.5 - 0.5 * cos(2 * M_PI * i / FR);
            re[i] = (buf[2 * (f * HOP + i)] + buf[2 * (f * HOP + i) + 1]) / 16777216.0 * w;
            im[i] = 0;
        }
        fft(re, im, FR);
        for (b = 0; b < NB; b++) {
            double e = 1e-12;
            int lo = (int)(bandlo[b] * FR / FL_SR), hi = (int)(bandlo[b + 1] * FR / FL_SR);
            if (hi <= lo) hi = lo + 1;
            for (i = lo; i < hi; i++) e += re[i] * re[i] + im[i] * im[i];
            out[f][b] = 10 * log10(e);
            if (out[f][b] > top) top = out[f][b];
        }
    }
    for (f = 0; f < NFRAME; f++)
        for (b = 0; b < NB; b++)
            if (out[f][b] < top - 60) out[f][b] = top - 60;
}
static double dist(double a[NFRAME][NB], double b[NFRAME][NB])
{
    double s = 0;
    int f, k;
    for (f = 0; f < NFRAME; f++)
        for (k = 0; k < NB; k++) s += fabs(a[f][k] - b[f][k]);
    return s / (NFRAME * NB);
}

/* ---- loudness (BS.1770): two biquads, then the loudest 400 ms ---- */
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
static double lufs(int speaker)
{
    bq s[2] = {shelf(1681.97, 3.99984, 0.7071752), shelf(1681.97, 3.99984, 0.7071752)};
    bq h[2] = {highpass(38.135, 0.5003), highpass(38.135, 0.5003)};
    bq p[2] = {highpass(250, 0.7071), highpass(250, 0.7071)};
    static double sq[N];
    double best = 0, acc = 0;
    int i, w = FL_SR * 4 / 10;
    for (i = 0; i < N; i++) {
        double e = 0;
        int c;
        for (c = 0; c < 2; c++) {
            double x = buf[2 * i + c] / 8388608.0;
            if (speaker) x = bq_run(&p[c], x);
            x = bq_run(&h[c], bq_run(&s[c], x));
            e += x * x;
        }
        sq[i] = e;
        acc += e;
        if (i >= w) acc -= sq[i - w];
        if (i >= w && acc / w > best) best = acc / w;
    }
    return best > 0 ? -0.691 + 10 * log10(best) : -99;
}

#define NF 186                          /* fine bins: 21.5 Hz each, to 4 kHz */
static double F0[NFRAME][NF], F1[NFRAME][NF], FD[NFRAME][NF];
static void fine(double out[NFRAME][NF])
{
    static double re[FR], im[FR];
    int f, i;
    double top = -1e9;
    for (f = 0; f < NFRAME; f++) {
        for (i = 0; i < FR; i++) {
            double w = 0.5 - 0.5 * cos(2 * M_PI * i / FR);
            re[i] = (buf[2 * (f * HOP + i)] + buf[2 * (f * HOP + i) + 1]) / 16777216.0 * w;
            im[i] = 0;
        }
        fft(re, im, FR);
        for (i = 0; i < NF; i++) {
            out[f][i] = 10 * log10(re[i + 2] * re[i + 2] + im[i + 2] * im[i + 2] + 1e-12);
            if (out[f][i] > top) top = out[f][i];
        }
    }
    for (f = 0; f < NFRAME; f++)
        for (i = 0; i < NF; i++)
            if (out[f][i] < top - 50) out[f][i] = top - 50;
}
static double fdist(double a[NFRAME][NF], double b[NFRAME][NF])
{
    double s = 0;
    int f, k;
    for (f = 0; f < NFRAME; f++)
        for (k = 0; k < NF; k++) s += fabs(a[f][k] - b[f][k]);
    return s / (NFRAME * NF);
}
static double S0[NFRAME][NB], S1[NFRAME][NB], SD[NFRAME][NB];
/* jobs that move pitch or time (a vibrato, a slide, a wait): a spectrogram hears them less than an ear does, so their
 * floor is 2 dB; every other job's is 3. (2.5: FAT with them. It is DETUNE for a sound of four operators: they are
 * pulled a few cents apart and beat. It had read over 3 dB on the plucked sounds only while the old room rang on the
 * phrase's chords, C and F: 4.7 on VANIA HARP there, 0.5 with no room at all, 2.2 through a room that is even) */
static double floor_of(const char *job)
{
    static const char *const MOVE[] = {"VIBRATO", "VIB WAIT", "GLIDE", "SLIDE", "MOTION", "TREMOLO", "PWM",
                                       "CHIP LFO", "PITCH", "SWEEP", "SPEED", "DETUNE", "FAT"};
    unsigned i;
    for (i = 0; i < sizeof MOVE / sizeof MOVE[0]; i++)
        if (!strcmp(job, MOVE[i])) return 2.0;
    return 3.0;
}
int main(int argc, char **argv)
{
    FILE *csv = argc > 2 && !strcmp(argv[1], "csv") ? fopen(argv[2], "w") : 0;
    int part, i, k, b, weak = 0, total = 0, dead = 0, weakh = 0;
    for (b = 0; b <= NB; b++) {          /* mel bands from 40 Hz to 16 kHz */
        double m0 = 2595 * log10(1 + 40 / 700.0), m1 = 2595 * log10(1 + 16000 / 700.0), m = m0 + (m1 - m0) * b / NB;
        bandlo[b] = 700 * (pow(10, m / 2595) - 1);
    }
    if (csv) fprintf(csv, "part,sound,loud,spkr,k,job,impact,lo,hi\n");
    printf("%-6s %-13s %6s %6s | %-22s %-22s %-22s %-22s\n", "part", "sound", "LUFS", "SPKR", "knob 1 (lo/hi dB)", "knob 2", "knob 3", "knob 4");
    for (part = 0; part < FL_NPART; part++)
        for (i = 0; i < fl_eng_npatch(part); i++) {
            double loud, spkr;
            char cell[4][64];
            fl_eng_init();
            fl_eng_patch(part, i);
            phrase(part);
            spec(SD);
            fine(FD);
            loud = lufs(0);
            spkr = lufs(1);
            for (k = 0; k < 4; k++) {
                double lo, hi, imp, at;
                int half, none;
                const char *job = fl_eng_job_name(fl_eng_knob_job(part, i, k));
                fl_eng_init(); fl_eng_patch(part, i); at = fl_eng_knob_now(part, k);
                fl_eng_init(); fl_eng_patch(part, i); fl_eng_knob(part, k, 0.0f); phrase(part); spec(S0); fine(F0);
                fl_eng_init(); fl_eng_patch(part, i); fl_eng_knob(part, k, 1.0f); phrase(part); spec(S1); fine(F1);
                /* the larger of the two: the coarse bands hear tone and level, the fine bins hear pitch (x 0.5: a
                 * fine bin swings far more for the same change heard) */
                lo = fmax(dist(S0, SD), 0.5 * fdist(F0, FD)); hi = fmax(dist(S1, SD), 0.5 * fdist(F1, FD));
                imp = fmax(dist(S0, S1), 0.5 * fdist(F0, F1));
                half = at > 0.33 && at < 0.67 && (lo < 0.5 * floor_of(job) || hi < 0.5 * floor_of(job));
                none = half && floor_of(job) > 2.5 && (lo < 0.5 || hi < 0.5);
                snprintf(cell[k], sizeof cell[k], "%-9s %4.1f %s(%3.1f/%3.1f)", job, imp,
                         imp < 1.5 ? "!!" : imp < floor_of(job) ? "! " : none ? "H " : half ? "h " : "  ", lo, hi);
                total++;
                weak += imp < floor_of(job);
                weakh += half;
                dead += none;
                if (csv) fprintf(csv, "%s,%s,%.2f,%.2f,%d,%s,%.2f,%.2f,%.2f\n", PN[part], fl_eng_patch_name(part, i), loud, spkr, k + 1, job, imp, lo, hi);
            }
            printf("%-6s %-13s %6.1f %6.1f | %s %s %s %s\n", PN[part], fl_eng_patch_name(part, i), loud, spkr, cell[0], cell[1], cell[2], cell[3]);
        }
    printf("\n%d of %d knobs under their floor (3 dB end to end; 2 dB for pitch and timing jobs)\n", weak, total);
    printf("%d starting mid-turn with a half that does nothing (H: under 0.5 dB), %d with a weak half (h: under half the "
           "floor)\n", dead, weakh);
    if (csv) fclose(csv);
    return weak || dead ? 1 : 0;
}
