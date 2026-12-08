/* tail_check: does every sound end cleanly, with every knob anywhere? A host program (doubles and libm allowed).
 * SPDX-License-Identifier: MIT
 *
 * For every melodic sound, as made and with each knob at 0, a third, a half and 1: one note held a second, then
 * let go, dry (no echo, no room), four seconds. The take's level over 20 ms, every 2 ms, in dBFS:
 *   CUT    the largest fall in 20 ms while the level is above -45 dBFS. A release falls steadily; a voice cut off,
 *          or something held and then stopped dead, falls tens of dB at once.
 *   HANG   how long after the note is let go the take stays above -60 dBFS.
 *   HOLD   from 0.3 s after the note is let go: how far the take stays above the same sound as made (while above
 *          -50 dBFS). A knob that holds something up after the sound's own release has let it go (QA, 12-08:
 *          WEIGHT, BREATH, GRIT on the FM sounds) measured 33 to 65 dB over it; a knob that changes the tone
 *          moves a tail up to about 15 (RESO at its top on PLUCKS).
 * A knob's take is flagged when its HOLD is over 18 dB; its CUT is over 30 dB and 10 dB more than the sound's own
 * as made; or its HANG is over 3 s while the sound's own is under 2 s (LENGTH and RELEASE are meant to lengthen).
 * Not a CUT: a sound that ends on a step as made (the NES's 4-bit volume, which goes from its last step to
 * nothing; a release at the chip's quickest, gone in under 0.1 s), LENGTH (a short note falls fast) and BITS (a
 * bit crusher's quietest step is nothing).
 * Then STEAL (chords and lead): more held notes than the part has voices, 30 ms apart, so that the later ones take
 * voices still sounding. At each of those, the largest kink (second difference) in its first 8 samples against the
 * largest in the 256 before it: a voice restarted from nothing jumps, and a jump is a kink a smooth sound never has
 * (over 4x, and over 0.02, is a click; a pulse or a saw has kinks of its own that hide one).
 * It exits 1 if anything is flagged.
 *
 *   tail_check          the flagged takes, then a count
 *   tail_check all      every take
 *   tail_check steal    the steals only */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/fl_engine.h"

int fl_eng_steps(int part);             /* (FL_DEBUG) 1: the part's sound has the NES's volume steps */

#define SECS 4
#define N (FL_SR * SECS)
#define FRM (FL_SR / 500)
#define WIN 10                          /* frames a level is measured over: 20 ms, a cycle of the lowest bass */
#define NFR (N / FRM - WIN)
static int32_t buf[N * 2];
static double lev[NFR], lev0[NFR];
static const char *const PN[4] = {"drums", "bass", "chords", "lead"};
static const int NOTE[4] = {0, 36, 60, 72};

static void dry(void)
{
    int p;
    for (p = 0; p < FL_NPART; p++) {
        fl_eng_send(p, 0, 0.0f);
        fl_eng_send(p, 1, 0.0f);
    }
}
static void render(int at, int n)
{
    int k = 0;
    while (k < n) {
        int m = n - k < 256 ? n - k : 256;
        fl_eng_render(buf + 2 * (at + k), (uint32_t)m, 1.0f);
        k += m;
    }
}
static void levels(void)
{
    int f, i;
    for (f = 0; f < NFR; f++) {
        double e = 1e-20;
        for (i = f * FRM; i < (f + WIN) * FRM; i++) {
            double l = buf[2 * i] / 8388608.0, r = buf[2 * i + 1] / 8388608.0;
            e += (l * l + r * r) * 0.5;
        }
        lev[f] = 10 * log10(e / (FRM * WIN));
        if (lev[f] < -80)                /* (silence: as far down as an ear can follow a fall) */
            lev[f] = -80;
    }
}
/* one note, let go at 0.25 s: the largest fall (dB a frame) and how long it hangs on after it is let go (s) */
static void one(int part, int idx, int k, float v, double *cut, double *hang)
{
    int f, gate = FL_SR, last = 0;
    fl_eng_init();
    dry();
    fl_eng_patch(part, idx);
    if (k >= 0)
        fl_eng_knob(part, k, v);
    fl_eng_tempo(120.0f);
    fl_eng_note_on(part, NOTE[part], 0.9f, 0, gate);
    render(0, N);
    levels();
    *cut = 0;
    for (f = 0; f < NFR; f++) {
        if (f + WIN < NFR && lev[f] > -45 && lev[f] - lev[f + WIN] > *cut)
            *cut = lev[f] - lev[f + WIN];
        if (lev[f] > -60)
            last = f + WIN;
    }
    *hang = (double)last * FRM / FL_SR - 1.0;
    if (*hang < 0)
        *hang = 0;
}
/* voices stolen while they sound: more held notes than the part has voices, 30 ms apart (each from its own player,
 * so no slide joins them), so that each one past the last voice takes the oldest; the worst jump at those notes,
 * against the largest in the 256 samples before */
static double steal(int part, int idx, double *absj)
{
    static const int CAP[4] = {0, 3, 10, 6};
    int n, i, gap = FL_SR * 3 / 100, nn = CAP[part] + 6;
    double worst = 0;
    fl_eng_init();
    dry();
    fl_eng_patch(part, idx);
    fl_eng_tempo(120.0f);
    *absj = 0;
    for (n = 0; n < nn; n++) {
        fl_eng_note_on(part, NOTE[part] + (n * 7) % 24, 0.9f, n % FL_NSRC, FL_SR * 2);
        render(n * gap, gap);
    }
    for (n = CAP[part]; n < nn; n++) {
        int s0 = n * gap;
        double before = 1e-9, after = 0;
        for (i = s0 - 256; i < s0; i++) {
            double d = fabs((double)buf[2 * i] - 2.0 * buf[2 * i - 2] + buf[2 * i - 4]) / 8388608.0;
            if (d > before) before = d;
        }
        for (i = s0; i < s0 + 8; i++) {
            double d = fabs((double)buf[2 * i] - 2.0 * buf[2 * i - 2] + buf[2 * i - 4]) / 8388608.0;
            if (d > after) after = d;
        }
        if (after > 0.02 && after / before > worst) {
            worst = after / before;
            *absj = after;
        }
    }
    return worst;
}
int main(int argc, char **argv)
{
    int all = argc > 1 && !strcmp(argv[1], "all"), only = argc > 1 && !strcmp(argv[1], "steal");
    int part, i, k, bad = 0, takes = 0;
    for (part = 1; part < FL_NPART; part++)
        for (i = 0; i < fl_eng_npatch(part); i++) {
            double cut0, hang0, st, sj;
            if (only)
                goto steals;
            one(part, i, -1, 0, &cut0, &hang0);
            memcpy(lev0, lev, sizeof lev);
            takes++;
            if (all)
                printf("%-6s %-13s %-9s         cut %5.1f dB  hang %4.2f s\n", PN[part], fl_eng_patch_name(part, i), "as made",
                       cut0, hang0);
            for (k = 0; k < 4; k++) {
                static const float AT[4] = {0.0f, 0.33f, 0.5f, 1.0f};
                const char *job = fl_eng_job_name(fl_eng_knob_job(part, i, k));
                int v, longer = !strcmp(job, "LENGTH") || !strcmp(job, "RELEASE");
                int stepped = fl_eng_steps(part) || hang0 < 0.1 || !strcmp(job, "LENGTH") || !strcmp(job, "BITS");
                for (v = 0; v < 4; v++) {
                    double cut, hang, hold = 0;
                    int f_cut, f_hang, f_hold, f;
                    one(part, i, k, AT[v], &cut, &hang);
                    takes++;
                    for (f = (int)(1.3 * 500); f < NFR; f++)
                        if (lev[f] > -50 && lev[f] - lev0[f] > hold)
                            hold = lev[f] - lev0[f];
                    f_cut = cut > 30 && cut > cut0 + 10 && !stepped;
                    f_hang = hang > 3.0 && hang0 < 2.0 && !longer;
                    f_hold = hold > 18 && !longer;
                    if (all || f_cut || f_hang || f_hold)
                        printf("%-6s %-13s %-9s at %.2f  cut %5.1f dB  hang %4.2f s  hold %4.1f dB%s%s%s\n", PN[part],
                               fl_eng_patch_name(part, i), job, AT[v], cut, hang, hold, f_cut ? "  <- CUT" : "",
                               f_hang ? "  <- HANG" : "", f_hold ? "  <- HOLD" : "");
                    bad += f_cut || f_hang || f_hold;
                }
            }
        steals:
            if (part == FL_BASS)         /* (a bass note at a time from each player: its voices are let go, not taken) */
                continue;
            st = steal(part, i, &sj);
            if (all || only || st > 4)
                printf("%-6s %-13s steal: a jump of %.3f, %.1fx the largest before it%s\n", PN[part], fl_eng_patch_name(part, i),
                       sj, st, st > 4 ? "  <- STEAL" : "");
            bad += st > 4;
        }
    printf("\n%d flagged (%d takes, and a steal for each sound)\n", bad, takes);
    return bad ? 1 : 0;
}
