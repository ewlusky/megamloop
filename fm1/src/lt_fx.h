/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOPTRON FM-1 edition - the punch-in effects (they run in the audio interrupt).
 * Copyright (C) 2026 Evan (ewlusky)
 *
 * The effects of the PIKOVIBE FM-1 edition (its pk_fx.h), with a sixth loop size in place of the stutter. Sixteen
 * effects on the loops (or on everything: SETUP, FX ON), each on for as long as it is held or latched. Two kinds.
 * The TIME effects play the last moments again from a ring: the five loops and the triplet, reverse, scratch, tape
 * stop, half and double speed - one at a time, the one pressed last. The TONE effects shape what comes out of that
 * and add up: gate, the two filter sweeps, crush, echo. All of it is cut to the beat of the first loop: the render
 * loop hands over, for every frame, whether an eighth note begins on it and how far into the eighth it is.
 *
 * In whole numbers: the ring keeps a byte a frame (mu-law, 1.5 s), the echo runs at half the sample rate (its repeats
 * are dull anyway), the filters are two-pole state-variable ones with 64-bit products. In here the signal is at half
 * its size, so the tracks together never clip before the knee at the output. */
#pragma once

/* ---- one byte a frame, both ways (the G.711 mu-law curve: sign, 3 bits of segment, 4 of mantissa) */
static int16_t lt_ulaw[256];
static void lt_ulaw_init(void)
{
    uint32_t c;
    for (c = 0; c < 256u; c++) {
        int32_t m = (int32_t)((((2u * (c & 15u) + 33u) << ((c >> 4) & 7u)) - 33u) << 2);
        lt_ulaw[c] = (int16_t)(c & 128u ? -m : m);
    }
}
static inline uint32_t lt_enc(int32_t x)
{
    uint32_t s = 0, a, seg;
    if (x < 0) { x = -x; s = 128u; }
    a = (uint32_t)x >> 2;
    if (a > 8158u) a = 8158u;
    a += 33u;
    seg = a >= 1024u ? (a >= 4096u ? 7u : a >= 2048u ? 6u : 5u)
                     : a >= 256u ? (a >= 512u ? 4u : 3u) : a >= 128u ? 2u : a >= 64u ? 1u : 0u;
    return s | seg << 4 | ((a >> (seg + 1u)) & 15u);
}

/* the four knobs of the FX page, as this file wants them (the main loop writes) */
enum { LP_ECHO_FB, LP_ECHO_TIME, LP_FX_RESO, LP_FX_SWEEP, LP_COUNT };
static volatile int32_t ltp[LP_COUNT];

#define FX_RB 65536u                             /* the ring, frames */
#define FX_RM (FX_RB - 1u)
#define FX_EB 16384u                             /* the echo, frames at half rate: up to 0.74 s */
#define FX_EM (FX_EB - 1u)
enum { FX_LOOP4, FX_LOOP8, FX_LOOP16, FX_LOOP32, FX_TRIPLET, FX_BUZZ, FX_REVERSE, FX_SCRATCH, FX_STOP, FX_HALF,
       FX_DOUBLE, FX_GATE, FX_LOWPASS, FX_HIPASS, FX_CRUSH, FX_ECHO, FX_COUNT };
#define FX_TONE ((1u << FX_GATE) | (1u << FX_LOWPASS) | (1u << FX_HIPASS) | (1u << FX_CRUSH) | (1u << FX_ECHO))

/* the main loop writes, the interrupt reads */
static volatile int32_t fx_src = -1;             /* the time effect that leads (FX_LOOP4 .. FX_DOUBLE), -1 none */
static volatile uint32_t fx_bits;                /* every effect that is on, bit FX_... */

static uint8_t fx_rb[FX_RB] __attribute__((section(".pool")));
static int16_t fx_eb[FX_EB] __attribute__((section(".pool")));

typedef struct { int32_t ic1, ic2, a1, a2, a3; } fx_svf;   /* a1..a3: Q28 */

static uint32_t fx_w;                            /* the ring's next frame */
static uint32_t fx_A;                            /* the anchor of the effect that runs (a ring index) */
static int32_t fx_cur = -1, fx_jump, fx_busy;
static int32_t fx_k, fx_len, fx_q4;              /* loops: frames since the anchor, the loop's length, a quarter note (what is kept) */
static uint32_t fx_lag, fx_rate, fx_dec;         /* tape stop: how far behind it reads (Q16), how fast (Q24), how fast it slows */
static uint32_t fx_ph, fx_span;                  /* scratch: its swing (once an eighth) and how far back it reaches */
static uint32_t fx_q;                            /* double speed: a quarter note */
static int32_t fx_dc, fx_prev;                   /* a step in the signal becomes an offset that dies away: no click */
static int32_t fx_gate_g = 32768;
static uint32_t fx_lp_pos, fx_hp_pos;            /* the sweeps: 0 .. 2^28 */
static fx_svf fx_lp, fx_hp;
static uint32_t fx_ftick, fx_cr_acc;
static int32_t fx_cr_hold;
static int32_t fx_send, fx_dl, fx_ez, fx_ehp, fx_epre, fx_rep, fx_rep0, fx_eidle = 1, fx_eodd;
static uint32_t fx_ew, fx_equiet;
/* set once a block (fx_prepare) */
static uint32_t fx_spe = 8016, fx_phinc, fx_up, fx_kq = 93623;
static int32_t fx_dl_t, fx_efb;

static inline int32_t fx_rd(uint32_t i) { return lt_ulaw[fx_rb[i & FX_RM]]; }
static inline int32_t fx_lerp(uint32_t i, uint32_t f)   /* between frame i and the one before it, f / 256 of the way back */
{
    int32_t a = fx_rd(i), b = fx_rd(i - 1u);
    return a + (((b - a) * (int32_t)f) >> 8);
}

static int fx_is_loop(int32_t s) { return s >= FX_LOOP4 && s <= FX_BUZZ; }
static int32_t fx_loop_len(int32_t s)            /* a quarter is a multiple of 48 frames: every size divides it */
{
    return s == FX_LOOP4 ? fx_q4 : s == FX_LOOP8 ? fx_q4 / 2 : s == FX_LOOP16 ? fx_q4 / 4 : s == FX_LOOP32 ? fx_q4 / 8
           : s == FX_BUZZ ? fx_q4 / 16 : fx_q4 / 3;
}

static void fx_svf_set(fx_svf *f, const uint32_t *tab, uint32_t pos)   /* pos 0 .. 2^28 along one of the two sweeps */
{
    uint32_t i = pos >> 22, fr = (pos >> 14) & 255u, g, den, q, r;
    int32_t t0, t1;
    if (i >= 64u) { i = 63u; fr = 256u; }
    t0 = (int32_t)tab[i]; t1 = (int32_t)tab[i + 1u];
    g = (uint32_t)(t0 + (((t1 - t0) * (int32_t)fr) >> 8));          /* tan(pi f / fs), Q16 */
    den = 65536u + (uint32_t)(((uint64_t)g * (g + fx_kq)) >> 16);   /* 1 + g (g + k), Q16 */
    q = 2147483648u / den; r = 2147483648u % den;                   /* (no 64-bit division on this chip: in two steps) */
    f->a1 = (int32_t)((q << 13) + ((r << 13) / den));               /* 1 / den */
    f->a2 = (int32_t)(((uint64_t)g * (uint32_t)f->a1) >> 16);
    f->a3 = (int32_t)(((uint64_t)g * (uint32_t)f->a2) >> 16);
}
static inline int32_t fx_svf_tick(fx_svf *f, int32_t v0, int hp)    /* v0: the signal times 64 */
{
    int32_t v3 = v0 - f->ic2;
    int32_t v1 = (int32_t)(((int64_t)f->a1 * f->ic1 + (int64_t)f->a2 * v3) >> 28);
    int32_t v2 = f->ic2 + (int32_t)(((int64_t)f->a2 * f->ic1 + (int64_t)f->a3 * v3) >> 28);
    f->ic1 = lt_clamp(2 * v1 - f->ic1, -(1 << 29), 1 << 29);
    f->ic2 = lt_clamp(2 * v2 - f->ic2, -(1 << 29), 1 << 29);
    return hp ? v0 - (int32_t)(((int64_t)fx_kq * v1) >> 16) - v2 : v2;
}

/* once a block: the knobs, and what depends on the tempo (spe: frames an eighth note, a multiple of 24) */
static void fx_prepare(uint32_t spe)
{
    static const uint8_t SWEEP[4] = {4, 8, 16, 32};
    int32_t reso = lt_clamp(ltp[LP_FX_RESO], 0, 100), t;
    uint32_t dl;
    if (spe < 96u) spe = 96u;
    fx_spe = spe;
    fx_phinc = 0xFFFFFFFFu / spe;
    fx_kq = 6553600u / (uint32_t)(70 + reso * reso * 9 / 100);                  /* 1 / Q, Q16: Q = 0.7 .. 9.7 */
    fx_up = (1u << 28) / ((uint32_t)SWEEP[ltp[LP_FX_SWEEP] & 3] * spe);         /* the sweep takes that many eighths */
    if (!fx_up) fx_up = 1u;
    fx_efb = lt_clamp(ltp[LP_ECHO_FB], 0, 30147);                               /* at most 0.92 */
    t = ltp[LP_ECHO_TIME] & 3;
    dl = spe * (uint32_t)(t + 1) / 4u;                                          /* 1/16, 1/8, 3/16, 1/4 note, in echo frames */
    while (dl > FX_EB - 64u) dl >>= 1;                                          /* (a slow tempo: half of it, until it fits) */
    if (dl < 16u) dl = 16u;
    fx_dl_t = (int32_t)(dl << 8);
    if (fx_eidle) fx_dl = fx_dl_t;
}

static void fx_start(int32_t src, uint32_t s8)
{
    uint32_t spe = fx_spe;
    fx_jump = 1;
    if (fx_is_loop(src)) {
        if (!fx_is_loop(fx_cur)) {
            /* the loop begins on the sixteenth nearest to the press: one just gone is taken from the ring, one just ahead is waited for */
            int32_t s16 = (int32_t)(s8 % (spe / 2u)), back = s16 < (int32_t)(spe / 4u) ? s16 : s16 - (int32_t)(spe / 2u);
            fx_q4 = (int32_t)(2u * spe);
            if (fx_q4 > (int32_t)FX_RB - 4096) fx_q4 = ((int32_t)FX_RB - 4096) / 24 * 24;
            fx_A = fx_w - (uint32_t)back;
            fx_k = back;
        }
        fx_len = fx_loop_len(src);                /* another size while a loop is held: the same anchor, the same beat */
        if (fx_len < 1) fx_len = 1;
    } else if (src == FX_SCRATCH) {
        fx_A = fx_w; fx_ph = 0;
        fx_span = spe * 6u / 10u;
        if (fx_span > FX_RB / 2u) fx_span = FX_RB / 2u;
    } else if (src == FX_STOP) {
        uint32_t d = 2u * spe;
        if (d < FS * 35u / 100u) d = FS * 35u / 100u;
        fx_lag = 0; fx_rate = 1u << 24; fx_dec = (1u << 24) / d;
    } else if (src == FX_DOUBLE) {
        fx_A = fx_w; fx_q = 2u * spe;
        if (fx_q > FX_RB - 1024u) fx_q = FX_RB - 1024u;
    } else fx_A = fx_w;                          /* reverse, half */
    fx_cur = src;
}

/* one frame. x: what is heard, line: an eighth note begins here, s8: frames into the eighth,
 * e8: which eighth it is. Returns what goes on to the knee. */
static inline int32_t fx_frame(int32_t x, int32_t line, uint32_t s8, uint32_t e8, int32_t src, uint32_t bits)
{
    int32_t y, xh, jump, cur;
    uint32_t w, spe = fx_spe;
    if (src < 0 || src > FX_DOUBLE) src = -1;
    xh = x >> 1;
    if (src < 0 && fx_cur < 0 && !(bits & FX_TONE) && !fx_busy) {   /* nothing held, nothing ringing: only remember */
        fx_rb[fx_w & FX_RM] = (uint8_t)lt_enc(xh);
        fx_w++;
        fx_prev = xh;
        return x;
    }
    if (src != fx_cur) fx_start(src, s8);
    cur = fx_cur; jump = fx_jump; fx_jump = 0;
    w = fx_w;
    /* the ring goes on underneath - but a loop keeps its quarter note, and a scratch the bit it scratches */
    if (!((fx_is_loop(cur) && fx_k >= fx_q4) || (cur == FX_SCRATCH && w != fx_A))) {
        fx_rb[w & FX_RM] = (uint8_t)lt_enc(xh);
        fx_w = w + 1u;
    }
    y = xh;
    switch (cur) {
    case FX_LOOP4: case FX_LOOP8: case FX_LOOP16: case FX_LOOP32: case FX_TRIPLET: case FX_BUZZ:
        if (fx_k >= 0) {
            int32_t m = fx_k % fx_len;
            if (m == 0 && fx_k > 0) jump = 1;
            if (fx_k >= fx_len) y = fx_rd(fx_A + (uint32_t)m);   /* (the first pass is what plays anyway) */
        }
        if (++fx_k >= 2 * fx_q4) fx_k -= fx_q4;
        break;
    case FX_REVERSE:                             /* each eighth: the one before it, backwards */
        if ((line && w != fx_A) || w - fx_A > FX_RB / 2u) { fx_A = w; jump = 1; }
        y = fx_rd(2u * fx_A - w);
        break;
    case FX_SCRATCH: {                           /* back and forth over the last bit, once an eighth */
        uint32_t u = fx_ph >> 16, h, d;
        if (u < 16384u) h = (u * u) >> 13;       /* (a raised cosine out of three parabolas, 0 .. 65536) */
        else if (u < 49152u) { int32_t v = (int32_t)u - 32768; h = 65536u - (uint32_t)((v * v) >> 13); }
        else { uint32_t v = 65536u - u; h = (v * v) >> 13; }
        d = (fx_span * h) >> 8;                  /* frames back, Q8 */
        y = fx_lerp(fx_A - (d >> 8), d & 255u);
        fx_ph += fx_phinc;
        break; }
    case FX_STOP:                                /* the motor is switched off */
        if (fx_rate) {
            y = (fx_lerp(w - (fx_lag >> 16), (fx_lag >> 8) & 255u) * (int32_t)(fx_rate >> 9)) >> 15;
            fx_lag += 65536u - (fx_rate >> 8);
            fx_rate = fx_rate > fx_dec ? fx_rate - fx_dec : 0u;
        } else y = 0;
        break;
    case FX_HALF: {                              /* half speed, from the top again every half note */
        uint32_t dlt, i;
        if ((line && (e8 & 3u) == 0u && w != fx_A) || w - fx_A > FX_RB + FX_RB / 2u) { fx_A = w; jump = 1; }
        dlt = w - fx_A; i = fx_A + (dlt >> 1);
        y = fx_rd(i);
        if (dlt & 1u) y = (y + fx_rd(i + 1u)) >> 1;
        break; }
    case FX_DOUBLE: {                            /* double speed: each quarter starts a quarter back and catches up */
        uint32_t dlt;
        if ((line && (e8 & 1u) == 0u && w != fx_A) || w - fx_A > fx_q) { fx_A = w; jump = 1; }
        dlt = w - fx_A;
        if (dlt < fx_q) y = fx_rd(fx_A - fx_q + 2u * dlt);
        break; }
    default: break;
    }
    if (jump) fx_dc += fx_prev - y;
    if (fx_dc) { y += fx_dc; fx_dc = fx_dc * 127 / 128; }
    fx_prev = y;

    if ((bits >> FX_GATE & 1u) || fx_gate_g < 32700) {   /* gate: the first half of every sixteenth */
        int32_t tg = 32768;
        if (bits >> FX_GATE & 1u) tg = s8 % (spe / 2u) < spe / 4u ? 32768 : 0;
        fx_gate_g += ((tg - fx_gate_g) * 617) >> 15;
        y = (y * fx_gate_g) >> 15;
    }
    if ((bits >> FX_LOWPASS & 1u) || fx_lp_pos) {         /* the sweeps: down (or up) while held, back in a moment when let go */
        if (bits >> FX_LOWPASS & 1u) { fx_lp_pos += fx_up; if (fx_lp_pos > (1u << 28)) fx_lp_pos = 1u << 28; }
        else fx_lp_pos = fx_lp_pos > 76088u ? fx_lp_pos - 76088u : 0u;
        if (!(fx_ftick & 15u)) fx_svf_set(&fx_lp, LT_SWEEP_LP, fx_lp_pos);
        {                                         /* (the first sixteenth of the way it fades in: a sweep that ends makes no step) */
            int32_t f = lt_clamp(fx_svf_tick(&fx_lp, y * 64, 0) / 64, -49151, 49151);
            y = fx_lp_pos >= (1u << 24) ? f : y + (((f - y) * (int32_t)(fx_lp_pos >> 12)) >> 12);
        }
        if (!fx_lp_pos) fx_lp.ic1 = fx_lp.ic2 = 0;
    }
    if ((bits >> FX_HIPASS & 1u) || fx_hp_pos) {
        if (bits >> FX_HIPASS & 1u) { fx_hp_pos += fx_up; if (fx_hp_pos > (1u << 28)) fx_hp_pos = 1u << 28; }
        else fx_hp_pos = fx_hp_pos > 76088u ? fx_hp_pos - 76088u : 0u;
        if (!(fx_ftick & 15u)) fx_svf_set(&fx_hp, LT_SWEEP_HP, fx_hp_pos);
        {
            int32_t f = lt_clamp(fx_svf_tick(&fx_hp, y * 64, 1) / 64, -49151, 49151);
            y = fx_hp_pos >= (1u << 24) ? f : y + (((f - y) * (int32_t)(fx_hp_pos >> 12)) >> 12);
        }
        if (!fx_hp_pos) fx_hp.ic1 = fx_hp.ic2 = 0;
    }
    y = lt_clamp(y, -49151, 49151);              /* (a resonance may ring far over the top: the knee would flatten it anyway) */
    fx_ftick++;
    if (bits >> FX_CRUSH & 1u) {                 /* 5.5 kHz, fifteen levels */
        fx_cr_acc += 8173u;
        if (fx_cr_acc >= 65536u) {
            fx_cr_acc -= 65536u;
            fx_cr_hold = ((y * 7 + (y >= 0 ? 8192 : -8192)) / 16384) * 2341;
        }
        y = fx_cr_hold;
    }
    if ((bits >> FX_ECHO & 1u) || !fx_eidle) {   /* echo: fed while held, it rings out by itself */
        fx_eidle = 0;
        fx_epre += ((y - fx_epre) * 13700) >> 15;        /* (3.8 kHz: what the echo's own rate can carry) */
        if ((fx_eodd ^= 1)) {
            int32_t d = fx_dl_t - fx_dl, di, a, b, wet, rep;
            fx_send += ((((bits >> FX_ECHO & 1u) ? 32768 : 0) - fx_send) * 370) >> 15;
            fx_dl += d / 2048 + (d > 0) - (d < 0);       /* a new time is reached like a tape head moved: it glides */
            di = fx_dl >> 8;
            a = fx_eb[(fx_ew - (uint32_t)di) & FX_EM]; b = fx_eb[(fx_ew - (uint32_t)di - 1u) & FX_EM];
            wet = a + (((b - a) * (fx_dl & 255)) >> 8);
            fx_ez += ((wet - fx_ez) * 21668) / 32768;    /* every repeat a little duller */
            rep = fx_ez - (fx_ehp >> 8); fx_ehp += rep;   /* (its state times 256: no offset stays in the loop) */
            fx_eb[fx_ew & FX_EM] = (int16_t)lt_clamp(((fx_epre * fx_send) >> 15) + rep * fx_efb / 32768, -32767, 32767);
            fx_ew++;
            fx_rep0 = fx_rep; fx_rep = rep;
            y += ((fx_rep0 + fx_rep) * 13107) / 32768;   /* (between two of the echo's frames: their mean) */
            if (fx_send < 33 && rep < 3 && rep > -3) {
                if (++fx_equiet > FX_EB) { fx_eidle = 1; fx_ez = fx_ehp = fx_epre = fx_rep = fx_rep0 = 0; fx_send = 0; }
            } else fx_equiet = 0;
        } else y += fx_rep * 26214 / 32768;
    }
    fx_busy = fx_dc != 0 || fx_gate_g < 32700 || fx_lp_pos || fx_hp_pos || !fx_eidle;
    return y * 2;
}
