/* The chip: one of FMLOOP's W_OPN patches (app/fl_megasyn.h) played through Nuked-OPN2, a model of the YM3438 and
 * YM2612 made gate by gate from the die, as the reference the engine's W_OPN voice is measured against.
 *     chip PATCH NOTE HOLD RELEASE YM2612 OUT          (OUT: float32, mono, the chip's 53,267 Hz)
 * PATCH is OPN_B0 .. OPN_L9, or FBn: one operator alone with feedback n. YM2612 1: the Mega Drive 1's chip, with its
 * DAC's "ladder" step at zero; 0: the YM3438. DUMP=file: each operator's envelope (op1..op4) a sample, float32 x 4.
 * NOFB=1: no feedback. A host tool (MIT, as FMLOOP); Nuked-OPN2 is LGPL 2.1 and is not kept here (run.sh fetches it). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ym3438.h"
#define FL_OPN_BYTES 38
#include "../../app/fl_megasyn.h"
static const struct { const char *n; const uint8_t *p; } PT[] = {
#define X(a) {#a, a},
X(OPN_B0) X(OPN_B1) X(OPN_B2) X(OPN_B3) X(OPN_B4) X(OPN_B5) X(OPN_B6) X(OPN_B7) X(OPN_B8) X(OPN_B9)
X(OPN_C0) X(OPN_C1) X(OPN_C2) X(OPN_C3) X(OPN_C4) X(OPN_C5) X(OPN_C6) X(OPN_C7) X(OPN_C8) X(OPN_C9)
X(OPN_L0) X(OPN_L1) X(OPN_L2) X(OPN_L3) X(OPN_L4) X(OPN_L5) X(OPN_L6) X(OPN_L7) X(OPN_L8) X(OPN_L9)
};
static ym3438_t chip;
static FILE *out;
static int ym2612;
static long nsamp;
static FILE *dump;
static void sample(void)   /* 24 chip cycles = one output sample; sums the multiplexed DAC */
{
    int i;
    long acc = 0;
    Bit16s b[2];
    for (i = 0; i < 24; i++) {
        OPN2_Clock(&chip, b);
        acc += b[0];
    }
    float f = (float)acc;
    fwrite(&f, 4, 1, out);
    if (dump) { float e[4] = {chip.eg_level[0], chip.eg_level[12], chip.eg_level[6], chip.eg_level[18]}; fwrite(e, 4, 4, dump); }
    nsamp++;
}
static void wr(int reg, int val)
{
    OPN2_Write(&chip, 0, (Bit8u)reg);
    sample();
    OPN2_Write(&chip, 1, (Bit8u)val);
    sample();
}
int main(int argc, char **argv)
{
    const uint8_t *p = 0;
    int i, k, note, block;
    double hold, rel, hz, fs = 7670453.0 / 144.0, fn;
    static const int OFF[4] = {0, 8, 4, 12};
    if (argc < 7) return 2;
    for (i = 0; i < 30; i++) if (!strcmp(PT[i].n, argv[1])) p = PT[i].p;
    static uint8_t T[38];
    if (!strncmp(argv[1], "FB", 2)) {   /* FBn: one operator alone (op1, algorithm 7), feedback n */
        int k;
        memset(T, 0, sizeof T);
        T[0] = 7; T[1] = (uint8_t)atoi(argv[1] + 2);
        for (k = 0; k < 4; k++) { uint8_t *o = T + 2 + k * 9; o[0] = 2; o[1] = 3; o[2] = k ? 127 : 0; o[3] = 31; o[6] = 15; }
        p = T;
    }
    if (!p) return 3;
    note = atoi(argv[2]); hold = atof(argv[3]); rel = atof(argv[4]); ym2612 = atoi(argv[5]);
    OPN2_SetChipType(ym2612 ? ym3438_mode_ym2612 : 0);
    OPN2_Reset(&chip);
    out = fopen(argv[6], "wb");
    wr(0x22, 0); wr(0x27, 0); wr(0x2B, 0); wr(0x28, 0);
    for (k = 0; k < 4; k++) {
        const uint8_t *o = p + 2 + k * 9;
        int mul = o[0] <= 1 ? 0 : o[0] / 2, dt = (int)o[1] - 3, dtr = dt >= 0 ? dt : 4 - dt;
        wr(0x30 + OFF[k], dtr << 4 | mul);
        wr(0x40 + OFF[k], o[2] & 127);
        wr(0x50 + OFF[k], (o[8] & 3) << 6 | (o[3] & 31));
        wr(0x60 + OFF[k], o[4] & 31);
        wr(0x70 + OFF[k], o[5] & 31);
        wr(0x80 + OFF[k], (o[7] & 15) << 4 | (o[6] & 15));
        wr(0x90 + OFF[k], 0);
    }
    wr(0xB0, (getenv("NOFB") ? 0 : (p[1] & 7) << 3) | (p[0] & 7));
    wr(0xB4, 0xC0);
    hz = 440.0 * pow(2.0, (note - 69) / 12.0);
    block = note / 12 - 1;               /* as the games' drivers do it (SMPS): the block is the octave, C near fnum 644 */
    if (block < 0) block = 0;
    if (block > 7) block = 7;
    fn = hz * 1048576.0 / fs / pow(2.0, block - 1);
    wr(0xA4, block << 3 | ((int)(fn + 0.5) >> 8));
    wr(0xA0, (int)(fn + 0.5) & 0xFF);
    for (i = 0; i < 400; i++) sample();      /* let the envelopes settle at silence */
    nsamp = 0;
    fseek(out, 0, SEEK_SET);
    if (getenv("DUMP")) dump = fopen(getenv("DUMP"), "wb");
    wr(0x28, 0xF0);
    while (nsamp < (long)(hold * fs)) sample();
    wr(0x28, 0x00);
    while (nsamp < (long)((hold + rel) * fs)) sample();
    fclose(out);
    fprintf(stderr, "%s note %d block %d fnum %.1f\n", argv[1], note, block, fn);
    return 0;
}
