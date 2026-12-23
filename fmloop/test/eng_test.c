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
#define ET_PI 3.14159265358979323846
/* a bass's loudness as the ear has it: a riff in the bass lines' own register (A1 to A2), 120 BPM, ITU-R BS.1770
 * K-weighted, LUFS (as test/bass_cal.c, which sets each bass's level and its harmonics for small speakers) */
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } biq;
static double biq_run(biq *q, double x)
{
    double y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
/* buf's first n frames, K-weighted, LUFS (ungated) */
static double k_lufs(int n)
{
    double A = pow(10, 3.99984 / 40), w = 2 * ET_PI * 1681.97 / FL_SR, al = sin(w) / (2 * 0.7071752), cw = cos(w), a0;
    double acc = 0;
    biq sh[2] = {{0}}, hp[2] = {{0}};
    int i, c;
    a0 = (A + 1) - (A - 1) * cw + 2 * sqrt(A) * al;
    sh[0].b0 = A * ((A + 1) + (A - 1) * cw + 2 * sqrt(A) * al) / a0;
    sh[0].b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0;
    sh[0].b2 = A * ((A + 1) + (A - 1) * cw - 2 * sqrt(A) * al) / a0;
    sh[0].a1 = 2 * ((A - 1) - (A + 1) * cw) / a0;
    sh[0].a2 = ((A + 1) - (A - 1) * cw - 2 * sqrt(A) * al) / a0;
    w = 2 * ET_PI * 38.135 / FL_SR; al = sin(w) / (2 * 0.5003); cw = cos(w); a0 = 1 + al;
    hp[0].b0 = (1 + cw) / 2 / a0; hp[0].b1 = -(1 + cw) / a0; hp[0].b2 = (1 + cw) / 2 / a0;
    hp[0].a1 = -2 * cw / a0; hp[0].a2 = (1 - al) / a0;
    sh[1] = sh[0];
    hp[1] = hp[0];
    for (i = 0; i < n; i++)
        for (c = 0; c < 2; c++) {
            double x = biq_run(&hp[c], biq_run(&sh[c], buf[2 * i + c] / 8388608.0));
            acc += x * x;
        }
    return acc > 0 ? -0.691 + 10 * log10(acc / n) : -99;
}
static double bass_lufs(int idx)
{
    static const int L[16] = {33, 33, 45, 33, 40, 40, 43, 45, 38, 38, 50, 38, 36, 36, 43, 44};
    int st, six = FL_SR / 8, at = 0, n = FL_SR * 4;
    fl_eng_init();
    fl_eng_patch(FL_BASS, idx);
    fl_eng_tempo(120.0f);
    for (st = 0; st < 32; st++) {
        fl_eng_sync((float)(st % 16) * 0.25f);
        if (st % 2 == 0) fl_eng_note_on(FL_BASS, L[st / 2], 0.85f, 0, six * 3 / 2);
        render(buf + 2 * at, six);
        at += six;
    }
    render(buf + 2 * at, n - at);
    return k_lufs(n);
}
/* (2.0) a kit's loudness: two bars at 120 BPM of two standard beats (kick on the beat, snare 2 and 4, eighth hats; and a
 * busier one with a clap, sixteenth hats and an open hat), K-weighted, LUFS, the two averaged */
static double kit_lufs(int idx)
{
    int st, six = FL_SR / 8, beat, n = FL_SR * 4;
    double sum = 0;
    for (beat = 0; beat < 2; beat++) {
        int at = 0;
        fl_eng_init();
        fl_eng_patch(FL_DRUMS, idx);
        fl_eng_tempo(120.0f);
        for (st = 0; st < 32; st++) {
            fl_eng_sync((float)(st % 16) * 0.25f);
            if (!beat) {
                if (st % 4 == 0) fl_eng_drum(0, 1.0f);
                if (st % 8 == 4) fl_eng_drum(2, 0.9f);
                if (st % 2 == 0) fl_eng_drum(5, 0.6f);
            } else {
                if (st % 4 == 0 || st % 16 == 10) fl_eng_drum(0, 1.0f);
                if (st % 8 == 4) {
                    fl_eng_drum(2, 0.9f);
                    fl_eng_drum(3, 0.7f);
                }
                fl_eng_drum(5, st % 2 ? 0.4f : 0.6f);
                if (st % 8 == 6) fl_eng_drum(6, 0.6f);
            }
            render(buf + 2 * at, six);
            at += six;
        }
        render(buf + 2 * at, n - at);
        sum += k_lufs(n);
    }
    return sum / 2;
}
static double db(double x);
static void check(int ok, const char *what, const char *name, double got, double limit)
{
    if (!ok) {
        fails++;
        printf("  FAIL %s: %s is %.4f (limit %.4f)\n", name, what, got, limit);
    }
}
/* a pulse's frequency over a short window: its rising crossings of the window's mean, from the first to the last */
static double freq_at(const int32_t *b, int from, int n)
{
    double mean = 0, t0 = -1, t1 = -1;
    int i, cross = 0;
    for (i = 0; i < n; i++)
        mean += b[2 * (from + i)];
    mean /= n;
    for (i = 1; i < n; i++) {
        double y0 = b[2 * (from + i - 1)] - mean, y1 = b[2 * (from + i)] - mean;
        if (y0 < 0 && y1 >= 0) {
            double t = i - 1 + y0 / (y0 - y1);
            if (t0 < 0) t0 = t;
            t1 = t;
            cross++;
        }
    }
    return cross > 1 ? FL_SR * (cross - 1) / (t1 - t0) : 0;
}
/* (2.5) the master's limiter sees a chunk ahead, so what a note-on or a turned knob does comes out 32 samples (0.7 ms)
 * after the render that follows it begins: the windows below, which count from a note's start, begin that much later */
#define LAT 32
/* the widest a note strays from want, in cents, over windows of 12 ms between two times */
static double stray(const int32_t *b, double s0, double s1, int note)
{
    double want = 440.0 * pow(2.0, (note - 69) / 12.0), worst = 0, t;
    int w = FL_SR * 12 / 1000;
    b += 2 * LAT;
    for (t = s0; t + 0.012 <= s1; t += 0.006) {
        double f = freq_at(b, (int)(t * FL_SR), w), c = f > 0 ? 1200.0 * log2(f / want) : 9999;
        if (fabs(c) > fabs(worst)) worst = c;
    }
    return worst;
}
/* how far the level swings, in dB, over windows of 20 ms between two times */
static double swing(const int32_t *b, double s0, double s1)
{
    double lo = 1e30, hi = 0, t;
    int w = FL_SR / 50, k;
    b += 2 * LAT;
    for (t = s0; t + 0.02 <= s1; t += 0.01) {
        double sq = 0;
        for (k = 0; k < w; k++) {
            double x = b[2 * ((int)(t * FL_SR) + k)] / 8388608.0;
            sq += x * x;
        }
        sq = sqrt(sq / w);
        if (sq < lo) lo = sq;
        if (sq > hi) hi = sq;
    }
    return db(hi) - db(lo);
}
static double db(double x) { return x > 1e-9 ? 20.0 * log10(x) : -180.0; }
/* (FM-1 2.4) the level of n samples from sample `from`, in dBFS (the left channel) */
static double rms_db(const int32_t *b, int from, int n)
{
    double sq = 0;
    int k;
    for (k = 0; k < n; k++) {
        double x = b[2 * (from + k)] / 8388608.0;
        sq += x * x;
    }
    return db(sqrt(sq / n));
}

/* the effects' tune: drums, a bass line, chords and a lead at 120, sixteen steps a bar; effect fx (or none: -1) is
 * on from bar `from` up to bar `to`. tune_par: its three values for that time; tune_turn: its values are turned,
 * each through all its places, while it is on */
/* (2.0) a stand-in second core: 1 does the job the moment it is handed over (before the first core's share), 2 when it
 * is waited for (after), 3 drops it (the fallback does it), 4 never takes it */
static void (*t2_job)(uint32_t);
static int t2_mode;
static int t2_kick(void (*fn)(uint32_t))
{
    if (t2_mode == 4)
        return 0;
    if (t2_mode == 1)
        fn(0);
    t2_job = fn;
    return 1;
}
static int t2_join(void)
{
    if (t2_mode == 2)
        t2_job(0);
    return t2_mode == 3 ? -1 : 0;
}
static const int *tune_par;
static int tune_turn, tune_pad;          /* tune_pad: held chords and a bass alone, so that a click stands out */
static int tune_all;                     /* every effect that can be on with others comes on with the one given */
static int tune(int32_t *b, int bars, int fx, int from, int to)
{
    static const int BASSL[8] = {33, 33, 45, 33, 36, 36, 48, 43};
    static const int CHD[4][3] = {{57, 60, 64}, {53, 57, 60}, {48, 52, 55}, {55, 59, 62}};
    static const int LEADL[16] = {69, 72, 76, 72, 81, 79, 76, 72, 69, 72, 76, 79, 76, 74, 72, 71};
    int step, n = 0, steplen = FL_SR * 60 / 120 / 4, k;
    fl_eng_init();
    fl_eng_tempo(120.0f);
    for (step = 0; step < bars * 16; step++) {
        int bar = step / 16, st = step % 16;
        fl_eng_sync((float)(step % 16) * 0.25f);
        if (st == 0) {
        }
        if (st == (tune_pad == 2 ? 8 : 0)) {
            if (fx >= 0 && bar == from) {
                for (k = 0; tune_par && k < 3; k++)
                    fl_eng_fx_par(fx, k, tune_par[k]);
                fl_eng_fx(fx, 1);
                for (k = FL_FX_NTAPE; tune_all && k < FL_NFXT; k++)
                    fl_eng_fx(k, 1);
            }
            if (fx >= 0 && bar == to) {
                fl_eng_fx(fx, 0);
                for (k = FL_FX_NTAPE; tune_all && k < FL_NFXT; k++)
                    fl_eng_fx(k, 0);
            }
        }
        if (st == 0) {
            for (k = 0; k < 3; k++)
                fl_eng_note_on(FL_CHORDS, CHD[tune_pad ? 0 : bar & 3][k], 0.7f, 0, tune_pad ? steplen * 16 + 200 : steplen * 15);
        }
        if (tune_turn && fx >= 0 && bar >= from && bar < to) {
            int at = step - from * 16, kn = (at / 22) % 3, nn = fl_eng_fx_def(fx)->p[kn].n;
            int v = (at % 22) * (nn - 1) / 21;
            fl_eng_fx_par(fx, kn, (at / 66) & 1 ? nn - 1 - v : v);
        }
        if (tune_pad) {
            if (st == 0)
                fl_eng_note_on(FL_BASS, BASSL[0], 0.9f, 0, steplen * 16);
        } else {
            if (st % 4 == 0) {
                fl_eng_drum(0, 1.0f);
                fl_eng_click(st == 0);
            }
            if (st % 8 == 4)
                fl_eng_drum(2, 0.9f);
            if (st % 2 == 0)
                fl_eng_drum(5, 0.6f);
            if (st % 2 == 0)
                fl_eng_note_on(FL_BASS, BASSL[(st / 2) & 7], 0.9f, 0, steplen * 3 / 2);
            fl_eng_note_on(FL_LEAD, LEADL[st], 0.8f, 0, steplen * 3 / 4);
        }
        render(b + 2 * n, steplen);
        n += steplen;
    }
    return n;
}
/* every sample inside full scale (a sum gone wrong shows as one that is not) */
static int sane(const int32_t *b, int n)
{
    int i;
    for (i = 0; i < 2 * n; i++)
        if (b[i] > 8388608 || b[i] < -8388608)
            return 0;
    return 1;
}
/* the sharpest corner in a stretch of sound: the largest second difference (a click is one) */
static double corner(const int32_t *b, int from, int to)
{
    double worst = 0;
    int i;
    for (i = from + 2; i < to; i++) {
        double d = fabs((b[2 * i] - 2.0 * b[2 * i - 2] + b[2 * i - 4]) / 8388608.0);
        if (d > worst) worst = d;
    }
    return worst;
}
/* the manual's table of the effects, from the engine's own */
static void table(void)
{
    int t, k, v;
    char nb[4];
    printf("| Effect | Knob 1 | Knob 2 | Knob 3 |\n| --- | --- | --- | --- |\n");
    for (t = 0; t < FL_NFXT; t++) {
        const fl_fxdef *d = fl_eng_fx_def(t);
        printf("| %s |", d->name);
        for (k = 0; k < FL_NFXP; k++) {
            printf(" %s: ", d->p[k].name);
            if (d->p[k].list)
                for (v = 0; v < d->p[k].n; v++)
                    printf("%s%s%s%s", v ? ", " : "", v == d->p[k].def ? "**" : "", d->p[k].list[v], v == d->p[k].def ? "**" : "");
            else
                printf("0 to %d, **%s**", d->p[k].n - 1, fl_eng_fx_val(t, k, d->p[k].def, nb));
            printf(" |");
        }
        printf("\n");
    }
}

/* the manual's table of the sounds and their own four knobs, and what each knob's job is */
static void sounds(void)
{
    static const char *const PN[4] = {"drums", "bass", "chords", "lead"};
    int part, i, k, used[64] = {0};
    printf("| Part | Sound | Knob 1 | Knob 2 | Knob 3 | Knob 4 |\n| --- | --- | --- | --- | --- | --- |\n");
    for (part = 0; part < FL_NPART; part++)
        for (i = 0; i < fl_eng_npatch(part); i++) {
            printf("| %s | %s |", PN[part], fl_eng_patch_name(part, i));
            for (k = 0; k < 4; k++) {
                int j = fl_eng_knob_job(part, i, k);
                used[j & 63] = 1;
                printf(" %s |", fl_eng_job_name(j));
            }
            printf("\n");
        }
    printf("\n| Knob | What it does |\n| --- | --- |\n");
    for (i = 0; i < 64; i++)
        if (used[i])
            printf("| %s | %s |\n", fl_eng_job_name(i), fl_eng_job_what(i));
}
/* a sound's knob by its name: set it (a test's way to reach VIBRATO whichever knob it is on); 0 if it has none */
static int set_job(int part, const char *name, float v)
{
    int k;
    for (k = 0; k < 4; k++)
        if (!strcmp(fl_eng_knob_name(part, k), name)) {
            fl_eng_knob(part, k, v);
            return 1;
        }
    return 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0;
    static const char *PN[4] = {"drums", "bass", "chords", "lead"};
    static const int NOTE[4] = {0, 45, 57, 69};
    /* how loud each part's sounds are meant to be alone, dB (one bass or lead note, a chord of four), and each drum's peak */
    static const double TARGET[4] = {0, -12.0, -17.0, -16.0};   /* (the bass 3 dB up in 1.6: Evan found it too quiet) */
    const double BASS_LUFS = -11.3;      /* (1.9) the bass by its riff's LUFS instead: bass_lufs() */
    static const double DTARGET[FL_NDRUM] = {-8, -8, -8, -9, -12, -17, -17, -18, -10, -10, -10, -14, -13, -12, -13, -10};
    FILE *cal = getenv("FL_CAL") ? fopen(getenv("FL_CAL"), "w") : 0;
    int part, i, k;
    char name[128];

    if (dir && !strcmp(dir, "table")) {  /* eng_test table: the manual's table of the effects, and nothing else */
        fl_eng_init();
        table();
        return 0;
    }
    if (dir && !strcmp(dir, "sounds")) { /* eng_test sounds: the manual's table of the sounds' knobs */
        fl_eng_init();
        sounds();
        return 0;
    }
    fl_eng_init();
    fl_eng_width(0.0f);  /* (2.0) every level and peak below is the mix as 1.9 made it (no pans, the echo in the middle):
                          * width 0 is that mix sample for sample; the stereo checks further on turn it up */

    /* ---- tuning of the note table and the two series the engine uses in place of libm ---- */
    {
        double worst = 0;
        for (part = FL_BASS; part <= FL_LEAD; part++) {
            int notes[4] = {33, 45, 60, 84};
            for (k = 0; k < 4; k++) {
                double want = 440.0 * pow(2.0, (notes[k] - 69) / 12.0), got, cents;
                fl_eng_init();
                fl_eng_patch(part, part == FL_LEAD ? 4 : part == FL_BASS ? 2 : 3);     /* the plainest waves */
                set_job(part, "VIBRATO", 0.0f);             /* no vibrato, no slide, no chorus, no drive */
                set_job(part, "GLIDE", 0.0f);
                set_job(part, "MOTION", 0.0f);
                set_job(part, "DRIVE", 0.0f);
                set_job(part, "ROOM", 0.0f);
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
            double loud, keys = 0;
            int n = FL_SR * 5, tail = 0, tr;
            /* (2.5) first over the twelve keys: a room answers each note its own way, so one chord's reading leans on
             * the notes it holds (the old room rang on A, C and E: this very chord's). A sound's level is set by the
             * mean of the twelve (FL_CAL's Q lines: what to add to it, in dB) */
            for (tr = -6; tr < 6 && part != FL_BASS; tr++) {
                fl_eng_init();
                fl_eng_patch(part, i);
                if (part == FL_CHORDS) {
                    fl_eng_note_on(part, 57 + tr, 0.8f, 0, 0);
                    fl_eng_note_on(part, 60 + tr, 0.8f, 0, 0);
                    fl_eng_note_on(part, 64 + tr, 0.8f, 0, 0);
                    fl_eng_note_on(part, 45 + tr, 0.8f, 0, 0);
                } else
                    fl_eng_note_on(part, NOTE[part] + tr, 0.8f, 0, 0);
                render(buf, FL_SR);
                keys += db(loud_of(buf, 0, FL_SR)) / 12.0;
            }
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
            if (part != FL_BASS) {
                if (cal)
                    fprintf(cal, "P %d %d %.3f\nQ %d %d %.3f\n", part, i, TARGET[part] - loud, part, i, TARGET[part] - keys);
                check(fabs(loud - TARGET[part]) < 1.5, "loudness, dB", name, loud, TARGET[part]);
                check(fabs(keys - TARGET[part]) < 0.5, "loudness as the mean of the twelve keys, dB", name, keys, TARGET[part]);
            }
            check(s.peak < 0.9, "peak", name, s.peak, 0.9);
            check(fabs(s.dc) < 0.02, "dc", name, s.dc, 0.02);
            check(t.peak < 0.001, "sound 4 s after the keys are let go", name, t.peak, 0.001);
            check(fl_eng_voices() == 0, "voices left on", name, fl_eng_voices(), 0);
            if (part == FL_BASS) {
                double lu = bass_lufs(i);
                if (cal)
                    fprintf(cal, "P %d %d %.3f\n", part, i, BASS_LUFS - lu);
                check(fabs(lu - BASS_LUFS) < 1.0, "riff loudness, LUFS", name, lu, BASS_LUFS);
            }
        }

    /* ---- every drum of every kit ---- */
    for (i = 0; i < fl_eng_npatch(FL_DRUMS); i++) {
        int n = 0, d, sampled = 0;
        char kn[32];
        double kg = 20 * log10(fl_eng_kit_gain(i));
        fl_eng_init();
        fl_eng_patch(FL_DRUMS, i);
        for (d = 0; d < FL_NDRUM; d++)
            sampled |= fl_eng_drum_sampled(d);
        snprintf(kn, sizeof kn, "%s", fl_eng_patch_name(FL_DRUMS, i));
        for (d = 0; kn[d]; d++)
            if (kn[d] == ' ')
                kn[d] = '_';
        printf("kit %-10s", fl_eng_patch_name(FL_DRUMS, i));
        for (d = 0; d < FL_NDRUM; d++) {
            stat s;
            /* (2.5) each drum alone: the drum before it rings into the next one's three quarters of a second, and a
             * quiet drum after a long one read as that one's tail. (The tabla's GONG after its TUN: 8 dB quieter
             * than its line says since it was made; the old room, which rang on TUN's C, hid it) */
            fl_eng_init();
            fl_eng_patch(FL_DRUMS, i);
            fl_eng_drum(d, 1.0f);
            render(buf + 2 * n, FL_SR * 3 / 4);
            s = measure(buf, n, n + FL_SR * 3 / 4);
            printf(" %s %.0f", fl_eng_drum_name(d), db(s.peak));
            snprintf(name, sizeof name, "kit %d %s", i, fl_eng_drum_name(d));
            /* kits 1 and 3 are 0 and 2 retuned and crushed; a sampled kit's other slots are its synth kit's drums */
            /* (the drum's own peak: the kit's level, matching the kits' loudness, taken out) */
            if (cal && i != 1 && i != 3 && (!sampled || fl_eng_drum_sampled(d)))
                fprintf(cal, "D %d %d %.3f %s\n", i, d, DTARGET[d] - db(s.peak) + kg, kn);
            if (i != 1 && i != 3 && (!sampled || fl_eng_drum_sampled(d)))
                check(fabs(db(s.peak) - kg - DTARGET[d]) < 1.5, "peak (the kit's level out), dB", name, db(s.peak) - kg,
                      DTARGET[d]);
            check(s.peak < 0.9, "peak", name, s.peak, 0.9);
            n += FL_SR * 3 / 4;
        }
        printf("\n");
        snprintf(name, sizeof name, "drums-%02d-%s", i, fl_eng_patch_name(FL_DRUMS, i));
        wav(dir, name, buf, n);
    }

    /* ---- (2.0) the kits as loud as one another: each within 1 LU of CHIP KIT's (the first, as 1.9 had it) ---- */
    {
        double ref = kit_lufs(0), lo = 0, hi = 0;
        printf("kits' loudness (two standard beats, LUFS):");
        for (i = 0; i < fl_eng_npatch(FL_DRUMS); i++) {
            double lu = i ? kit_lufs(i) : ref;
            printf("%s %s %.1f", i % 5 ? "," : "\n ", fl_eng_patch_name(FL_DRUMS, i), lu);
            if (cal)                     /* the kit's level that would put it on CHIP KIT's */
                fprintf(cal, "K %d %.4f %s\n", i, fl_eng_kit_gain(i) * pow(10, (ref - lu) / 20), fl_eng_patch_name(FL_DRUMS, i));
            snprintf(name, sizeof name, "kit %d %s", i, fl_eng_patch_name(FL_DRUMS, i));
            check(fabs(lu - ref) <= 1.0, "LU from CHIP KIT's loudness", name, lu - ref, 1.0);
            lo = lu - ref < lo ? lu - ref : lo;
            hi = lu - ref > hi ? lu - ref : hi;
        }
        printf("\n  all within %+.1f to %+.1f LU of CHIP KIT\n", lo, hi);
    }

    /* ---- each sound's own four knobs: four jobs, none twice (Evan's rule), and every knob at both ends sounds sane ---- */
    {
        int worst_part = 0, worst_i = 0, worst_k = 0, worst_end = 0;
        double worst = 0;
        for (part = 0; part < FL_NPART; part++)
            for (i = 0; i < fl_eng_npatch(part); i++) {
                int j[4], a, b2;
                snprintf(name, sizeof name, "%s %s", PN[part], fl_eng_patch_name(part, i));
                for (a = 0; a < 4; a++) {
                    j[a] = fl_eng_knob_job(part, i, a);
                    check(strlen(fl_eng_job_name(j[a])) <= 9 && strlen(fl_eng_job_name(j[a])) > 0, "a knob's name of 1 to 9 letters", name, a, 0);
                    for (b2 = 0; b2 < a; b2++) {
                        const char *x = fl_eng_job_name(j[a]), *y = fl_eng_job_name(j[b2]);
                        int same = j[a] == j[b2] || (!strcmp(x, "VIBRATO") && !strcmp(y, "TREMOLO")) ||
                                   (!strcmp(x, "TREMOLO") && !strcmp(y, "VIBRATO")) || (!strcmp(x, "BLEND") && !strcmp(y, "SUB")) ||
                                   (!strcmp(x, "SUB") && !strcmp(y, "BLEND"));
                        check(!same, "two knobs of one sound with one job", name, a, b2);
                    }
                }
                for (k = 0; k < 4; k++) {
                    int end;
                    for (end = 0; end < 2; end++) {
                        stat st;
                        double lim;
                        int n;
                        fl_eng_init();
                        fl_eng_patch(part, i);
                        fl_eng_knob(part, k, end ? 1.0f : 0.0f);
                        if (part == FL_DRUMS) {
                            for (n = 0; n < FL_NDRUM; n++) {
                                fl_eng_drum(n, 1.0f);
                                render(buf + 2 * (n * FL_SR / 8), FL_SR / 8);
                            }
                            n = FL_NDRUM * FL_SR / 8;
                        } else {
                            if (part == FL_CHORDS) {
                                fl_eng_note_on(part, 57, 1.0f, 0, 0);
                                fl_eng_note_on(part, 60, 1.0f, 0, 0);
                                fl_eng_note_on(part, 64, 1.0f, 0, 0);
                                fl_eng_note_on(part, 45, 1.0f, 0, 0);
                            } else
                                fl_eng_note_on(part, NOTE[part] + 12, 1.0f, 0, 0);
                            render(buf, FL_SR);
                            fl_eng_all_off(part);
                            render(buf + 2 * FL_SR, FL_SR);
                            n = 2 * FL_SR;
                        }
                        st = measure(buf, 0, n);
                        lim = fl_eng_limit() / 1000.0;      /* (2.5) the master only turns the music down: how far */
                        if (st.peak / lim > worst) {
                            worst = st.peak / lim;
                            worst_part = part; worst_i = i; worst_k = k; worst_end = end;
                        }
                        snprintf(name, sizeof name, "%s %s %s %s", PN[part], fl_eng_patch_name(part, i), fl_eng_knob_name(part, k),
                                 end ? "right" : "left");
                        check(st.peak < 0.971 && lim > 0.62, "what the master's limiter leaves of a sound with a knob at its end "
                              "(0.62: turned down 4 dB, as far in as the soft limit's 0.95 was)", name, lim, 0.62);
                        check(st.peak > 0.002, "a sound with a knob at its end (not silence)", name, st.peak, 0.002);
                        check(fabs(st.dc) < 0.05, "dc with a knob at its end", name, st.dc, 0.05);
                    }
                }
            }
        fl_eng_init();
        fl_eng_patch(worst_part, worst_i);
        printf("knobs: every sound's four knobs at both ends: loudest %.1f dB before the master (%s %s, %s to the %s)\n", db(worst), PN[worst_part],
               fl_eng_patch_name(worst_part, worst_i), fl_eng_knob_name(worst_part, worst_k), worst_end ? "right" : "left");
    }

    /* ---- the effects: the table itself, each one over a tune, its values' extremes, its values turned, its cost ---- */
    {
        int bad = 0;
        for (k = 0; k < FL_NFXT; k++) {
            const fl_fxdef *d = fl_eng_fx_def(k);
            int a, b2, v;
            if (strlen(d->name) > 9) bad++;
            for (a = 0; a < k; a++)
                if (!strcmp(d->name, fl_eng_fx_def(a)->name)) bad++;
            for (a = 0; a < FL_NFXP; a++) {
                if (strlen(d->p[a].name) > 9 || d->p[a].def >= d->p[a].n || d->p[a].n < 2 || d->p[a].n > 33) bad++;
                for (b2 = 0; b2 < a; b2++)
                    if (!strcmp(d->p[a].name, d->p[b2].name)) bad++;         /* no two knobs alike */
                for (v = 0; d->p[a].list && v < d->p[a].n; v++)
                    if (strlen(d->p[a].list[v]) > 9) bad++;
                if (fl_eng_fx_par_now(k, a) != d->p[a].def) bad++;
            }
        }
        printf("effects: %d in the pool\n", FL_NFXT);
        check(!bad, "faults in the table", "effects", bad, 0);
    }
    {
        stat ref, s;
        int steplen = FL_SR * 60 / 120 / 4, bar = 16 * steplen, n, t;
        n = tune(buf, 8, -1, 0, 0);
        s = measure(buf, 0, FL_SR * 4);
        printf("tune (no effect): peak %.1f dB, rms %.1f dB, step %.3f\n", db(s.peak), db(s.rms), s.step);
        check(s.peak < 0.99, "peak", "tune", s.peak, 0.99);
        check(s.rms > 0.08, "rms", "tune", s.rms, 0.08);
        ref = measure(buf, 6 * bar, 8 * bar);
        wav(dir, "tune", buf, n);
        for (t = 0; t < FL_NFXT; t++) {  /* two bars without, two with, four without: it must sound, and let go */
            stat e, after;
            n = tune(buf, 8, t, 2, 4);
            e = measure(buf, 2 * bar, 4 * bar);
            after = measure(buf, 6 * bar, 8 * bar);
            printf("  %-10s peak %6.1f rms %6.1f step %.3f   two bars after: rms %+5.1f dB\n", fl_eng_fx_name(t), db(e.peak), db(e.rms),
                   e.step, db(after.rms) - db(ref.rms));
            snprintf(name, sizeof name, "fx %s", fl_eng_fx_name(t));
            check(e.peak < 0.999, "peak", name, e.peak, 0.999);
            check(e.rms > 0.01, "rms (silent)", name, e.rms, 0.01);
            check(sane(buf, n), "a sample out of range", name, 0, 0);
            check(fabs(db(after.rms) - db(ref.rms)) < 1.5, "level two bars after it is let go, dB off", name,
                  db(after.rms) - db(ref.rms), 1.5);
            check(fl_eng_fx_mask() == 0, "still on", name, fl_eng_fx_mask(), 0);
            snprintf(name, sizeof name, "fx-%02d-%s", t, fl_eng_fx_name(t));
            wav(dir, name, buf, 6 * bar);
        }
        for (t = 0; t < FL_NFXT; t++) {  /* every corner of its three values, and the values turned while it is on */
            const fl_fxdef *d = fl_eng_fx_def(t);
            int c, worst = 0;
            double step = 0;
            snprintf(name, sizeof name, "fx %s", fl_eng_fx_name(t));
            for (c = 0; c < 8; c++) {
                int v[3], a;
                for (a = 0; a < 3; a++)
                    v[a] = c >> a & 1 ? d->p[a].n - 1 : 0;
                tune_par = v;
                n = tune(buf, 4, t, 1, 3);
                tune_par = 0;
                if (!sane(buf, n))
                    worst++;
                s = measure(buf, bar, 3 * bar);
                if (s.step > step) step = s.step;
            }
            check(!worst, "corners with a sample out of range", name, worst, 0);
            tune_turn = 1;
            n = tune(buf, 6, t, 1, 5);
            tune_turn = 0;
            check(sane(buf, n), "a sample out of range while its knobs turn", name, 0, 0);
            printf("  %-10s corners and turning: in range, largest step %.3f\n", fl_eng_fx_name(t), step);
        }
        if (getenv("FL_PAD")) {          /* a look for clicks: how sharp the sound's sharpest corner is where an effect
                                            comes on, while it is on, and where it is let go, against the pad alone */
            double base;
            tune_pad = 1;
            n = tune(buf, 6, -1, 0, 0);
            base = corner(buf, bar + 2000, 5 * bar);
            printf("  pad alone: sharpest corner %.5f\n", base);
            for (t = 0; t < FL_NFXT; t++) {
                int half = bar / 2;
                n = tune(buf, 6, t, 2, 4);
                fl_eng_init();
                /* (on and off fall half a bar in, away from the notes' own beginnings) */
                tune_pad = 2;
                n = tune(buf, 6, t, 2, 4);
                tune_pad = 1;
                printf("  %-10s on %6.1f  during %6.1f  off %6.1f  (times the pad's own)\n", fl_eng_fx_name(t),
                       corner(buf, 2 * bar + half - 300, 2 * bar + half + 900) / base,
                       corner(buf, 2 * bar + half + 900, 4 * bar + half - 300) / base,
                       corner(buf, 4 * bar + half - 300, 4 * bar + half + 900) / base);
                snprintf(name, sizeof name, "pad-%02d-%s", t, fl_eng_fx_name(t));
                wav(dir, name, buf, n);
            }
            tune_pad = 0;
        }
        {                                /* what each costs: the tune's time with it on against the tune alone */
            double base = 1e30, worst = 0;
            int wt = 0, rr;
            clock_t t0;
            for (rr = 0; rr < 7; rr++) {
                t0 = clock();
                for (k = 0; k < 4; k++)
                    tune(buf, 8, -1, 0, 0);
                if ((double)(clock() - t0) < base)
                    base = (double)(clock() - t0);
            }
            printf("  cost, as a share of the tune's own time (on this machine):");
            for (t = 0; t < FL_NFXT; t++) {
                double c = 1e30;
                for (rr = 0; rr < 7; rr++) {
                    t0 = clock();
                    for (k = 0; k < 4; k++)
                        tune(buf, 8, t, 0, 8);
                    if ((double)(clock() - t0) < c)
                        c = (double)(clock() - t0);
                }
                c = (c - base) / base * 100.0;
                printf("%s%s %+.0f%%", t % 6 ? ", " : "\n    ", fl_eng_fx_name(t), c);
                if (c > worst) {
                    worst = c;
                    wt = t;
                }
            }
            printf("\n  the dearest: %s, %+.0f %%\n", fl_eng_fx_name(wt), worst);
            {                            /* all sixteen keys locked: that tape effect and the fifteen others at once */
                stat e, after;
                double c = 1e30;
                int steplen = FL_SR * 60 / 120 / 4, bar = 16 * steplen, n;
                tune_all = 1;
                n = tune(buf, 8, wt < FL_FX_NTAPE ? wt : FL_FX_FREEZE, 2, 4);
                e = measure(buf, 2 * bar, 4 * bar);
                after = measure(buf, 6 * bar, 8 * bar);
                check(sane(buf, n) && e.peak < 0.999, "peak", "all at once", e.peak, 0.999);
                check(fl_eng_fx_mask() == 0, "still on", "all at once", fl_eng_fx_mask(), 0);
                check(fabs(db(after.rms) - db(measure(buf, 0, 2 * bar).rms)) < 1.5, "level two bars after, dB", "all at once",
                      db(after.rms) - db(measure(buf, 0, 2 * bar).rms), 1.5);
                wav(dir, "fx-all", buf, n);
                for (rr = 0; rr < 7; rr++) {
                    t0 = clock();
                    for (k = 0; k < 4; k++)
                        tune(buf, 8, FL_FX_FREEZE, 0, 8);
                    if ((double)(clock() - t0) < c)
                        c = (double)(clock() - t0);
                }
                tune_all = 0;
                printf("  all at once (a tape effect and the fifteen others): peak %.1f dB, cost %+.0f %%\n", db(e.peak),
                       (c - base) / base * 100.0);
            }
        }
    }

    /* ---- the lead as the PO-128's: KNOB 1 how late the vibrato comes, KNOB 2 how deep, KNOB 3 how notes slide ---- */
    {
        const int S = FL_SR;
        double c;
#define SLIDE_AT(x) (((x) + 0.02f) / 5.99f)  /* SLIDE: OFF SCOOP LEGATO STEPS FALL ALWAYS (each at its quick left edge) */
        fl_eng_init();
        fl_eng_patch(FL_LEAD, 0);                                   /* HERO with its own knobs */
        fl_eng_send(FL_LEAD, 0, 0.0f);                              /* (no echo or room: the voice's own pitch and level.
                                                                       A room turns a vibrato into a swing of level, note
                                                                       by note, and its tail of the note before pulls at
                                                                       the count of the next one's zero crossings) */
        fl_eng_send(FL_LEAD, 1, 0.0f);
        check(!strcmp(fl_eng_knob_name(FL_LEAD, 0), "VIB WAIT"), "KNOB 1 is VIB WAIT", "HERO knobs", 0, 0);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S * 2);
        c = stray(buf, 0.03, 0.45, 72);
        check(fabs(c) < 6, "cents astray before the vibrato arrives", "HERO late vibrato", c, 6);
        c = stray(buf, 0.75, 1.40, 72);
        check(fabs(c) > 30 && fabs(c) < 60, "the vibrato's widest swing in cents", "HERO late vibrato", c, 45);
        printf("lead: HERO's vibrato waits half a second, then swings %.0f cents\n", fabs(c));
        c = swing(buf, 0.75, 1.40);
        check(c < 1.5, "the level's swing in dB with the vibrato as made", "HERO no tremolo", c, 1.5);
        fl_eng_note_on(FL_LEAD, 79, 0.9f, 0, 0);                    /* a fifth up, the first still held: LEGATO slides */
        render(buf, S / 5);
        c = stray(buf, 0.0, 0.012, 79);
        check(c < -150, "cents below the new note at its start", "HERO legato slide", c, -150);
        c = stray(buf, 0.10, 0.15, 79);
        check(fabs(c) < 10, "cents astray once the slide is done", "HERO legato slide", c, 10);
        fl_eng_note_off(FL_LEAD, 79, 0);
        render(buf, S / 4);                                          /* (the last note's tail gone, or it crosses the line) */
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);                    /* after a gap: LEGATO starts clean */
        render(buf, S / 5);
        c = stray(buf, 0.0, 0.03, 72);
        check(fabs(c) < 10, "cents astray at the start of a note after a gap", "HERO no slide when detached", c, 10);
        fl_eng_note_off(FL_LEAD, 72, 0);
        fl_eng_knob(FL_LEAD, 2, SLIDE_AT(1));                       /* SCOOP: up into every note */
        check(!strcmp(fl_eng_knob_word(FL_LEAD, 2), "SCOOP"), "KNOB 3 says SCOOP", "HERO scoop", 0, 0);
        render(buf, S / 10);
        fl_eng_note_on(FL_LEAD, 76, 0.9f, 0, 0);
        render(buf, S / 5);
        c = stray(buf, 0.0, 0.012, 76);
        check(c < -100 && c > -260, "cents below the note at its start", "HERO scoop", c, -100);
        c = stray(buf, 0.10, 0.15, 76);
        check(fabs(c) < 10, "cents astray once the scoop is done", "HERO scoop", c, 10);
        fl_eng_knob(FL_LEAD, 2, SLIDE_AT(3));                       /* STEPS: a held note to the next in half steps */
        fl_eng_note_on(FL_LEAD, 84, 0.9f, 0, 0);
        render(buf, S / 4);
        c = stray(buf, 0.0, 0.012, 84);
        check(c < -300, "cents below the new note at its start", "HERO steps", c, -300);
        c = stray(buf, 0.16, 0.22, 84);
        check(fabs(c) < 10, "cents astray once the steps are done", "HERO steps", c, 10);
        fl_eng_all_off(FL_LEAD);
        fl_eng_knob(FL_LEAD, 2, SLIDE_AT(4));                       /* FALL: let go, the note falls away */
        render(buf, S / 5);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S / 2);
        fl_eng_note_off(FL_LEAD, 72, 0);
        render(buf, S / 4);
        c = stray(buf, 0.05, 0.09, 72);
        check(c < -150, "cents below the note soon after it is let go", "HERO fall", c, -150);
        fl_eng_knob(FL_LEAD, 2, SLIDE_AT(5));                       /* ALWAYS: from the last note, even after a gap */
        render(buf, S);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S / 5);
        fl_eng_note_off(FL_LEAD, 72, 0);
        render(buf, S / 4);
        fl_eng_note_on(FL_LEAD, 79, 0.9f, 0, 0);
        render(buf, S * 3 / 10);
        c = stray(buf, 0.0, 0.012, 79);
        check(c < -500, "cents below the new note at its start", "HERO always", c, -500);
        c = stray(buf, 0.22, 0.28, 79);
        check(fabs(c) < 10, "cents astray once the slide is done", "HERO always", c, 10);
        fl_eng_note_off(FL_LEAD, 79, 0);
        fl_eng_knob(FL_LEAD, 1, 1.0f);                               /* the vibrato knob all the way: a tremolo too */
        render(buf, S * 2);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S * 13 / 10);
        c = swing(buf, 0.75, 1.25);
        check(c > 4, "the level's swing in dB with the vibrato knob all the way", "HERO tremolo", c, 4);
        printf("lead: with KNOB 2 all the way the level swings %.1f dB\n", c);
        fl_eng_knob(FL_LEAD, 1, 0.0f);
        fl_eng_knob(FL_LEAD, 2, 0.0f);
        fl_eng_note_off(FL_LEAD, 72, 0);
        render(buf, S * 2);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S);
        c = stray(buf, 0.03, 0.95, 72);
        check(fabs(c) < 6, "cents astray with KNOB 2 and KNOB 3 to the left", "HERO plain", c, 6);
        c = swing(buf, 0.60, 0.95);
        check(c < 1.0, "the level's swing in dB with KNOB 2 to the left", "HERO plain", c, 1.0);
        fl_eng_note_off(FL_LEAD, 72, 0);
        fl_eng_knob(FL_LEAD, 1, 0.5f);
        fl_eng_knob(FL_LEAD, 0, 0.0f);                               /* VIB WAIT to the left: the vibrato at once */
        render(buf, S);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S / 2);
        c = stray(buf, 0.10, 0.40, 72);
        check(fabs(c) > 30, "the vibrato's swing in cents soon after the note starts", "HERO no wait", c, 30);
        fl_eng_all_off(FL_LEAD);
        render(buf, S);
#undef SLIDE_AT
    }

    /* ---- the echo's TIME as it is heard: a short lead note into the echo alone, one repeat, where it lands. Each
     * time the line can hold (1.48 s) lands on its beat; a longer one is never shorter than the time before it ---- */
    {
        static const int TEMPO[4] = {40, 60, 120, 240};
        static const double BEATS[6] = {0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5};
        static double ref[2048];         /* the note itself, from its start */
        int ti, v, bad = 0, off = 0;
        double late = 0, worst = 0;
        for (v = -1; v < 6 * 4; v++) {
            int at = 0, tv = v < 0 ? 0 : v % 6, lag, n = 0;
            double best = 0, want;
            ti = v < 0 ? 3 : v / 6;
            fl_eng_init();
            fl_eng_tempo((float)TEMPO[ti]);
            fl_eng_space(FL_SP_TIME, tv);
            fl_eng_space(FL_SP_REPEATS, 0);
            fl_eng_send(FL_LEAD, 0, v < 0 ? 0.0f : 2.0f);
            fl_eng_send(FL_LEAD, 1, 0.0f);
            fl_eng_dry(FL_LEAD, v < 0 ? 1.0f : 0.0f);      /* (v -1: the note itself) */
            render(buf, FL_SR);             /* (a second for its time to settle) */
            fl_eng_note_on(FL_LEAD, 84, 1.0f, 1, 300);
            render(buf, FL_SR * 5 / 2);
            for (i = 0; i < FL_SR * 5 / 2; i++)
                if (fabs((double)buf[2 * i]) > best) {
                    best = fabs((double)buf[2 * i]);
                    at = i;
                }
            if (v < 0) {
                for (i = 0; i < 2048; i++)
                    ref[i] = buf[2 * i] / 8388608.0;
                off = at;
                continue;
            }
            best = -1e30;                /* where the repeat matches the note best (its loudest sample alone can be
                                            any cycle of it) */
            for (lag = at - off - 441; lag <= at - off + 441; lag++) {
                double c = 0;
                if (lag < 0 || lag + 2048 > FL_SR * 5 / 2)
                    continue;
                for (i = 0; i < 2048; i++)
                    c += ref[i] * (buf[2 * (lag + i)] / 8388608.0);
                if (c > best) {
                    best = c;
                    n = lag;
                }
            }
            want = BEATS[tv] * 60.0 / TEMPO[ti] * FL_SR;
            if (want < FL_SR * 1.48 && fabs(n - want) > FL_SR * 0.002)    /* (a cycle of the note either way) */
                bad++;
            if (fabs(n - want) > fabs(worst) && want < FL_SR * 1.48)
                worst = n - want;
            if (tv && n < late - FL_SR / 1000)
                bad++;
            late = n;
        }
        printf("echo: every TIME the line holds lands on its beat (worst %+.2f ms), and none is shorter than the one before\n",
               worst * 1000.0 / FL_SR);
        check(!bad, "TIMEs off their beat, or shorter than the one before", "echo", bad, 0);
    }

    /* ---- the room always dies away: every part played loud into it (level and room send at the top) for ten
     * seconds, then nothing. SIZE 0 to 10 with SHIMMER 10, every ROOM TONE, SHIMMER 9 (it used to ring a minute),
     * and WASH locked at its biggest (a room bigger than SIZE 10) at each of its TONEs ---- */
    {
        static const int CHD[4][3] = {{60, 64, 67}, {57, 60, 64}, {65, 69, 72}, {67, 71, 74}};
        double worst = 0, worst_space = 0, plain = 0;
        int c;
        for (c = 0; c < 18; c++) {
            int size = c < 11 ? c : 10, shim = c == 13 ? 9 : c == 17 ? 0 : 10, rt = c == 11 ? 0 : c == 12 || c >= 14 ? 5 : 10;
            int wash = c >= 14 && c < 17 ? 1 + (c - 14) * 16 : c == 17 ? 17 : 0, t, p;   /* (c 17: WASH without SHIMMER) */
            double last = 0;
            fl_eng_init();
            fl_eng_tempo(120.0f);
            fl_eng_space(FL_SP_SIZE, size);
            fl_eng_space(FL_SP_SHIMMER, shim);
            fl_eng_space(FL_SP_RTONE, rt);
            for (p = 0; p < FL_NPART; p++) {
                fl_eng_level(p, 1.0f);
                fl_eng_send(p, 1, 2.0f);
            }
            if (wash) {
                fl_eng_fx_par(FL_FX_WASH, 0, 32);
                fl_eng_fx_par(FL_FX_WASH, 1, 32);
                fl_eng_fx_par(FL_FX_WASH, 2, wash - 1);
                fl_eng_fx(FL_FX_WASH, 1);
            }
            for (t = 0; t < 40; t++) {
                const int *ch = CHD[(t / 4) & 3];
                for (k = 0; k < 3; k++)
                    fl_eng_note_on(FL_CHORDS, ch[k], 1.0f, 1, FL_SR / 5);
                fl_eng_note_on(FL_LEAD, ch[t % 3] + 12 + (t & 4 ? 7 : 0), 1.0f, 1, FL_SR / 6);
                fl_eng_note_on(FL_BASS, ch[0] - 24, 1.0f, 1, FL_SR / 6);
                fl_eng_drum(t & 1 ? 2 : 0, 1.0f);
                fl_eng_drum(4 + (t & 1), 1.0f);
                render(buf, FL_SR / 4);
            }
            fl_eng_all_off(-1);
            for (t = 0; t < 70; t++) {   /* 35 s after: the end of the last half second above -60 dBFS */
                double pk = 0;
                render(buf, FL_SR / 2);
                for (i = 0; i < FL_SR; i++)
                    if (fabs(buf[i] / 8388608.0) > pk)
                        pk = fabs(buf[i] / 8388608.0);
                if (db(pk) > -60.0)
                    last = 0.5 * (t + 1);
            }
            if (c == 17)
                plain = last;
            else if (last > worst)
                worst = last;
            if (!wash && last > worst_space)
                worst_space = last;
            check(last <= 30.0, "seconds until it is under -60 dBFS after loud playing", wash ? "the room, WASH locked" : "the room",
                  last, 30.0);
        }
        printf("the room after ten seconds played as loud as it goes: under -60 dBFS within %.1f s at any SIZE and SHIMMER, "
               "%.1f s with WASH locked at its biggest (%.1f s without SHIMMER)\n", worst_space, worst, plain);
        check(worst_space <= 10.0, "seconds until SPACE's biggest room with SHIMMER is under -60 dBFS", "the room", worst_space, 10.0);
    }

    /* ---- (2.0) two cores: the chords' voices and the room on the second core sound the same whichever core is first,
     * dropped or not taken; and the voice cap holds ---- */
    {
        static int32_t one[FL_SR * 9 * 2];
        int n1 = 0, m, bad = 0, live;
        fl_eng_width(1.0f);              /* (the panned parts' and the echo's own paths too) */
        for (m = 0; m <= 4; m++) {
            int n;
            t2_mode = m;
            fl_eng_cores(m ? t2_kick : 0, m ? t2_join : 0);
            tune_all = 1;
            n = tune(buf, 4, FL_FX_WASH, 1, 3);
            tune_all = 0;
            if (!m) {
                n1 = n;
                memcpy(one, buf, sizeof(int32_t) * 2 * (size_t)n);
            } else if (n != n1 || memcmp(one, buf, sizeof(int32_t) * 2 * (size_t)n))
                bad++;
        }
        fl_eng_cores(0, 0);
        fl_eng_width(0.0f);
        check(!bad, "renders that differ from one core's", "two cores", bad, 0);
        fl_eng_init();
        fl_eng_voice_cap(FL_VOICE_CAP_MIN);
        for (k = 0; k < 10; k++)
            fl_eng_note_on(FL_CHORDS, 48 + k * 2, 0.8f, 0, 0);
        for (k = 0; k < 6; k++)
            fl_eng_note_on(FL_LEAD, 60 + k * 3, 0.8f, k & 3, 0);
        render(buf, FL_SR / 10);
        live = fl_eng_voices();
        check(live <= FL_VOICE_CAP_MIN, "voices sounding with the cap at its least", "voice cap", live, FL_VOICE_CAP_MIN);
        for (k = 0; k < 6; k++)          /* the lead's newest notes are what is held */
            fl_eng_note_off(FL_LEAD, 60 + k * 3, k & 3);
        fl_eng_voice_cap(fl_eng_nvoice());
        printf("two cores: the same sound whichever core is first, dropped or not taken; %d voices under the least cap\n",
               live);
    }

    /* ---- (2.0) stereo: the parts and the drums in places, the echo's repeats from side to side; the sum of the two
     * sides (what one speaker playing both hears) the same at any width ---- */
    {
        static int32_t mono[FL_SR * 9 * 2];
        double mid[2] = {0, 0}, side[2] = {0, 0}, rep[4][2], el, er;
        int n = 0, w, j, nrep = 0, last = -1000, win = FL_SR / 40;
        for (w = 0; w < 2; w++) {
            fl_eng_width((float)w);
            n = tune(w ? buf : mono, 4, -1, 0, 0);
        }
        for (i = 0; i < n; i++)
            for (w = 0; w < 2; w++) {
                const int32_t *b = w ? buf : mono;
                double l = b[2 * i] / 8388608.0, r = b[2 * i + 1] / 8388608.0;
                mid[w] += (l + r) * (l + r) * 0.25;
                side[w] += (l - r) * (l - r) * 0.25;
            }
        printf("stereo: the band's middle %.1f dB at width 0, %.1f at width 1; its sides %.1f dB under the middle at width 0, "
               "%.1f at width 1\n", 10 * log10(mid[0] / n), 10 * log10(mid[1] / n), 10 * log10(mid[0] / side[0]),
               10 * log10(mid[1] / side[1]));
        check(fabs(10 * log10(mid[1] / mid[0])) <= 0.3, "dB the middle moves between widths 0 and 1", "stereo",
              10 * log10(mid[1] / mid[0]), 0.3);
        check(10 * log10(side[1] / side[0]) >= 2.5, "dB the sides grow from width 0 to 1 (the bass and the kick, in "
              "the middle, are most of the band)", "stereo", 10 * log10(side[1] / side[0]), 2.5);
        /* one lead note into the echo and no room: each repeat on the other side from the one before */
        fl_eng_width(1.0f);
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_space(FL_SP_REPEATS, 7);
        fl_eng_space(FL_SP_SIZE, 0);
        for (k = 0; k < 4; k++)
            fl_eng_send(k, 1, 0.0f);
        fl_eng_send(FL_LEAD, 0, 2.0f);
        fl_eng_note_on(FL_LEAD, 72, 1.0f, 0, 2000);
        render(buf, FL_SR * 3);
        {                                /* each repeat at its loudest 25 ms: a window louder than both beside it */
            static double we[FL_SR * 3 / (FL_SR / 40)][2];
            int nw = FL_SR * 3 / win;
            for (j = 0; j < nw; j++)
                for (i = j * win, we[j][0] = we[j][1] = 0; i < (j + 1) * win; i++) {
                    double l = buf[2 * i] / 8388608.0, r = buf[2 * i + 1] / 8388608.0;
                    we[j][0] += l * l;
                    we[j][1] += r * r;
                }
            for (j = 2; j + 1 < nw && nrep < 4; j++) {
                double e0 = we[j - 1][0] + we[j - 1][1], e1 = we[j][0] + we[j][1], e2 = we[j + 1][0] + we[j + 1][1];
                if (e1 > 1e-6 * win && e1 > e0 && e1 >= e2 && j - last > 8) {
                    rep[nrep][0] = we[j][0];
                    rep[nrep][1] = we[j][1];
                    nrep++;
                    last = j;
                }
            }
        }
        check(nrep == 4, "repeats found", "stereo echo", nrep, 4);
        for (j = 0; j < nrep; j++) {
            double d = 10 * log10(rep[j][1] / rep[j][0]) * (j & 1 ? -1 : 1);  /* the first to the right, then left... */
            check(d >= 6.0, "dB the repeat leans to its side", "stereo echo", d, 6.0);
        }
        fl_eng_width(0.0f);
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_space(FL_SP_REPEATS, 7);
        fl_eng_space(FL_SP_SIZE, 0);
        for (k = 0; k < 4; k++)
            fl_eng_send(k, 1, 0.0f);
        fl_eng_send(FL_LEAD, 0, 2.0f);
        fl_eng_note_on(FL_LEAD, 72, 1.0f, 0, 2000);
        render(buf, FL_SR * 3);
        for (i = 0, el = er = 0; i < FL_SR * 3; i++) {
            el += (double)buf[2 * i] * buf[2 * i];
            er += (double)buf[2 * i + 1] * buf[2 * i + 1];
        }
        check(fabs(10 * log10(er / el)) <= 0.1, "dB between the sides at width 0", "stereo echo", 10 * log10(er / el), 0.1);
        printf("stereo echo: %d repeats, each on the other side (width 1); the two sides even at width 0\n", nrep);
    }

#ifndef FL_VIBE
    /* ---- (FM-1 2.4) the effects inside the voices. BAND LFO: the chip's one LFO, a vibrato as deep as its PMS says and
     * a tremolo as deep as its AMS says. SSG-EG: a shape in time repeats on the beat (REPEAT down 48 dB each round),
     * runs once (ONCE: silent after it while the key is still down), and at the chip's own pace starts a decaying
     * sound again and again (VANIA HARP, REPEAT) ---- */
    {
        const int S = FL_SR;
        double c, lo = 1e9, first[4];
        int idx, w, harp = -1, swell = -1, rises = 0;
        for (idx = 0; idx < fl_eng_npatch(FL_CHORDS); idx++) {
            if (!strcmp(fl_eng_patch_name(FL_CHORDS, idx), "VANIA HARP"))
                harp = idx;
            if (!strcmp(fl_eng_patch_name(FL_CHORDS, idx), "CASINO ORGAN"))
                swell = idx;
        }
        check(harp >= 0 && swell >= 0, "VANIA HARP and CASINO ORGAN found", "SSG-EG sounds", harp, 0);
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_patch(FL_LEAD, 0);                                   /* HERO: a pulse that holds, its own vibrato late */
        fl_eng_send(FL_LEAD, 0, 0.0f);                              /* (no echo or room, as above) */
        fl_eng_send(FL_LEAD, 1, 0.0f);
        fl_eng_fx_par(FL_FX_CHIPLFO, 0, 2);                         /* 6.02 HZ */
        fl_eng_fx_par(FL_FX_CHIPLFO, 1, 7);                         /* 80 CENT */
        fl_eng_fx_par(FL_FX_CHIPLFO, 2, 0);
        fl_eng_fx(FL_FX_CHIPLFO, 1);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S / 2);
        c = stray(buf, 0.03, 0.45, 72);
        check(fabs(c) > 60 && fabs(c) < 100, "BAND LFO's widest swing in cents at 80 CENT", "BAND LFO vibrato", c, 80);
        printf("BAND LFO: at 80 CENT a note swings %.0f cents", fabs(c));
        fl_eng_fx(FL_FX_CHIPLFO, 0);
        fl_eng_note_off(FL_LEAD, 72, 0);
        fl_eng_init();
        fl_eng_patch(FL_LEAD, 0);
        fl_eng_send(FL_LEAD, 0, 0.0f);
        fl_eng_send(FL_LEAD, 1, 0.0f);
        fl_eng_fx_par(FL_FX_CHIPLFO, 0, 2);
        fl_eng_fx_par(FL_FX_CHIPLFO, 1, 0);
        fl_eng_fx_par(FL_FX_CHIPLFO, 2, 6);                         /* LVL 11.8 */
        fl_eng_fx(FL_FX_CHIPLFO, 1);
        fl_eng_note_on(FL_LEAD, 72, 0.9f, 0, 0);
        render(buf, S / 2);
        c = swing(buf, 0.05, 0.45);
        check(c > 8.5 && c < 14.0, "BAND LFO's level swing in dB at LVL 11.8", "BAND LFO tremolo", c, 11.8);
        c = stray(buf, 0.03, 0.45, 72);
        check(fabs(c) < 6, "cents astray with the vibrato OFF", "BAND LFO tremolo alone", c, 6);
        printf("; at LVL 11.8 its level swings %.1f dB\n", swing(buf, 0.05, 0.45));
        fl_eng_note_off(FL_LEAD, 72, 0);

        /* SSG-EG REPEAT at 1/4 on the level: each beat starts loud and ends 48 dB down */
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_sync(0.0f);
        fl_eng_patch(FL_CHORDS, swell);
        fl_eng_send(FL_CHORDS, 0, 0.0f);                            /* (no echo or room: the sound's own level) */
        fl_eng_send(FL_CHORDS, 1, 0.0f);
        fl_eng_fx_par(FL_FX_SSG, 0, 0);                             /* REPEAT */
        fl_eng_fx_par(FL_FX_SSG, 1, 4);                             /* 1/4 */
        fl_eng_fx_par(FL_FX_SSG, 2, 0);                             /* LEVEL */
        fl_eng_fx(FL_FX_SSG, 1);
        fl_eng_note_on(FL_CHORDS, 60, 0.9f, 0, 0);
        render(buf, S * 2);
        w = S / 50;
        for (idx = 1; idx < 4; idx++) {                             /* beats 2 to 4 (a beat is half a second) */
            double a = rms_db(buf, idx * S / 2 + w / 4, w), b = rms_db(buf, idx * S / 2 + S / 2 - w - w / 4, w);
            first[idx] = a;
            if (a - b < lo)
                lo = a - b;
        }
        check(lo > 30.0, "SSG-EG REPEAT 1/4: dB from a beat's start to its end (the least of three)", "SSG-EG in time", lo, 30);
        c = fabs(first[1] - first[3]) > fabs(first[2] - first[3]) ? fabs(first[1] - first[3]) : fabs(first[2] - first[3]);
        check(c < 3.0, "SSG-EG REPEAT 1/4: dB between the beats' starts", "SSG-EG in time", c, 3);
        printf("SSG-EG: REPEAT at 1/4 falls %.0f dB through each beat (CASINO ORGAN held)", lo);
        fl_eng_fx(FL_FX_SSG, 0);
        fl_eng_note_off(FL_CHORDS, 60, 0);

        /* ONCE at 1/4: one fall, then silence while the key is still down */
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_sync(0.0f);
        fl_eng_patch(FL_CHORDS, swell);
        fl_eng_send(FL_CHORDS, 0, 0.0f);
        fl_eng_send(FL_CHORDS, 1, 0.0f);
        fl_eng_fx_par(FL_FX_SSG, 0, 1);
        fl_eng_fx_par(FL_FX_SSG, 1, 4);
        fl_eng_fx_par(FL_FX_SSG, 2, 0);
        fl_eng_fx(FL_FX_SSG, 1);
        fl_eng_note_on(FL_CHORDS, 60, 0.9f, 0, 0);
        render(buf, S);
        c = rms_db(buf, S / 50, S / 25) - rms_db(buf, S * 6 / 10, S / 5);
        check(c > 50.0, "SSG-EG ONCE 1/4: dB from its start to after its one beat", "SSG-EG once", c, 50);
        printf("; ONCE is %.0f dB down after its beat", c);
        fl_eng_fx(FL_FX_SSG, 0);
        fl_eng_note_off(FL_CHORDS, 60, 0);

        /* 2 BARS keeps to the song's bars as the player gives them, a block at a time: in 3/4 a round is six beats,
         * three seconds at 120 (falling all the way through them, back up on the bar line after them) */
        fl_eng_init();
        fl_eng_tempo(120.0f);
        fl_eng_patch(FL_CHORDS, swell);
        fl_eng_send(FL_CHORDS, 0, 0.0f);
        fl_eng_send(FL_CHORDS, 1, 0.0f);
        fl_eng_fx_par(FL_FX_SSG, 0, 0);                             /* REPEAT */
        fl_eng_fx_par(FL_FX_SSG, 1, 1);                             /* 2 BARS */
        fl_eng_fx_par(FL_FX_SSG, 2, 0);
        fl_eng_fx(FL_FX_SSG, 1);
        fl_eng_note_on(FL_CHORDS, 60, 0.9f, 0, 0);
        for (idx = 0; idx < S * 7; idx += 256) {
            float bt = (float)idx / (float)(S / 2);
            int m = S * 7 - idx < 256 ? S * 7 - idx : 256;
            fl_eng_sync(bt - 3.0f * (float)(int)(bt / 3.0f));
            fl_eng_sync_bars(bt - 6.0f * (float)(int)(bt / 6.0f), 3.0f);
            fl_eng_render(buf + 2 * idx, (uint32_t)m, 1.0f);
        }
        w = S / 50;
        c = rms_db(buf, S / 10, w) - rms_db(buf, S * 28 / 10, w);
        lo = rms_db(buf, S * 31 / 10, w) - rms_db(buf, S / 10, w);
        check(c > 30.0, "SSG-EG REPEAT 2 BARS in 3/4: dB from its round's start to near its end, six beats on",
              "SSG-EG bars", c, 30);
        check(fabs(lo) < 3.0, "SSG-EG REPEAT 2 BARS in 3/4: dB between two rounds' starts", "SSG-EG bars", lo, 3);
        printf("; 2 BARS in 3/4 falls %.0f dB over its six beats", c);
        fl_eng_fx(FL_FX_SSG, 0);
        fl_eng_note_off(FL_CHORDS, 60, 0);

        /* at the chip's own pace: VANIA HARP held starts again and again, as its decay reaches 48 dB down */
        fl_eng_init();
        fl_eng_patch(FL_CHORDS, harp);
        fl_eng_send(FL_CHORDS, 0, 0.0f);
        fl_eng_send(FL_CHORDS, 1, 0.0f);
        fl_eng_fx_par(FL_FX_SSG, 0, 0);
        fl_eng_fx_par(FL_FX_SSG, 1, 0);                             /* CHIP */
        fl_eng_fx_par(FL_FX_SSG, 2, 0);
        fl_eng_fx(FL_FX_SSG, 1);
        fl_eng_note_on(FL_CHORDS, 60, 0.9f, 0, 0);
        render(buf, S * 2);
        w = S / 100;
        for (idx = 1; idx < 200; idx++)                             /* rises of 12 dB or more, from 10 ms to 10 ms */
            if (rms_db(buf, idx * w, w) - rms_db(buf, (idx - 1) * w, w) > 12.0)
                rises++;
        check(rises >= 4, "SSG-EG REPEAT at the chip's pace: VANIA HARP's new starts in two seconds", "SSG-EG CHIP", rises, 4);
        printf("; at the chip's pace VANIA HARP starts again %d times in two seconds\n", rises);
        fl_eng_fx(FL_FX_SSG, 0);
        fl_eng_note_off(FL_CHORDS, 60, 0);
        render(buf, S * 3);
        c = rms_db(buf, S * 5 / 2, S / 2);
        check(c < -90.0 && !fl_eng_voices(), "dBFS 2.5 s after SSG-EG let go and the key too (and no voice left)",
              "SSG-EG let go", c, -90);
    }
#endif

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
