/* midi_clock.h - follow a MIDI clock, or lead one: its tempo, START, STOP, CONTINUE and song position, to the
 * microsecond the messages landed. One header, no platform calls, no libm, no 64-bit division: copy it.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Made so that two M-VAVE FM-1s play as one (FMLOOP, PIKOVIBE, FINGERPAINT and AFTERGLOW on fm1-base): the one that
 * plays leads and sends its clock; the other follows it. It knows nothing of where the bytes travel (USB, the TRS
 * jack, Bluetooth MIDI between two FM-1s, a computer in between): the app hands it what plat_midi_in gives, with the
 * time plat_midi_in_t24 says it landed, and asks it where the leader is.
 *
 * FOLLOWING (mck_in). The tempo is a straight line fitted through the last MCK_N clock ticks (24 a beat), so a stamp's
 * jitter is averaged away: 0.05 ms stamps (USB and the TRS jack with fm1.toml midi_stamp) give the tempo to a few
 * thousandths of a BPM within a beat, and Bluetooth's bunching (ticks arriving a connection interval at a time, ~11 ms,
 * when the sender's own times are not used) still gives it to a few hundredths. A tick far off the line is held back
 * as an outlier; three in a row on the same side are a step when they are spaced at the line's own tempo (the line
 * moves to them, its tempo kept), else a new tempo, and the line starts again from them. The first tick after START or
 * CONTINUE moves the line at once: most leaders begin their ticks again with the song. How fine the stamps are is
 * told with mck_in_jitter (Bluetooth MIDI's are whole milliseconds: MCK_JIT_BLE_US). The place is
 * the song position: START puts it at 0, CONTINUE at the last SONG POSITION (or where STOP left it), and each tick
 * moves it one 24th of a beat. The line says where the leader is at any time, so the render can ask for the place at
 * the moment its sound will be heard, between ticks, and play there.
 *
 *     static mck_in clk;                     mck_in_init(&clk);
 *     mck_in_jitter(&clk, MCK_JIT_BLE_US);              (only when the clock comes over Bluetooth MIDI)
 *   where plat_midi_in is read (the main loop, or the render), a packet pkt that landed at plat_midi_in_t24() (t):
 *     if (mck_in_midi(&clk, pkt, t)) continue;          (1: a clock message, taken)
 *   once a pass or a block:
 *     mck_in_poll(&clk, plat_ticks24());                (a clock gone, or a START with no tick, for MCK_LOST_MS: MCK_EV_LOST)
 *     ev = mck_in_take(&clk);                           (MCK_EV_START, _CONT, _STOP, _SPP, _FOUND, _LOST, _TEMPO)
 *   anywhere on the same core (a snapshot published whole, so an interrupt that reads it never sees half of one):
 *     mck_view v;  mck_in_view(&clk, &v);
 *     ph = mck_view_phase(&v, t_heard, 96);             (where the leader is in its bar when this block is heard)
 *     bpm = mck_view_bpm(&v);                           (0: no tempo yet)
 *
 * LEADING (mck_out). For each piece of sound the app makes, tell it how far the song went (in clocks) and when that
 * piece is heard; it gives the ticks, START or SONG POSITION + CONTINUE, and STOP, each with the time it is due, for
 * the app to send when due (plat_midi_send from a tick, or plat_midi_rt from app_tick_fast):
 *     mck_out_chunk(&o, playing, restarted, pos, d24, due, dur, emit, ctx);
 * pos counts on from START: a song that goes back to its top at a new section or a loop's end keeps counting (the
 * follower's place in the bar stays right); keep it under a few thousand bars (whole bars off now and then).
 *
 * TWO FM-1s (the rule the four apps keep, so nothing ever follows itself round in a circle). Each sends its clock to the
 * other while it does not follow: stopped, its tempo (so the other knows it before a START); playing, START, the ticks,
 * STOP. A unit follows only a clock that plays: stopped, the leader's START starts it and its STOP stops it, its tempo
 * the tempo; PLAY pressed on a stopped unit while the leader plays joins it where it is. A unit that plays on its own
 * when the other's START comes goes on leading (two leaders: stop one, and PLAY on it joins the other). A follower
 * sends nothing to the leader. A new link while the leader plays gets SONG POSITION + CONTINUE, its first tick on the
 * next sixteenth, so the follower joins in place.
 *
 * Times are the platform's free-running timer (fm1-base plat_ticks24: MCK_TPU ticks a microsecond, wrapping at 2^32,
 * 179 s): only differences are used, so the wrap does no harm. Floats only (the FM-1 has a single-precision FPU). */
#pragma once
#include <stdint.h>

#ifndef MCK_TPU
#define MCK_TPU 24u                       /* timer ticks a microsecond (fm1-base PLAT_TICKS_PER_US) */
#endif
#define MCK_PPQ 24                        /* MIDI clocks a beat */
#define MCK_N 64u                         /* ticks the tempo is fitted over: 2 2/3 beats (a power of two) */
#define MCK_MIN_FIT 6u                    /* ticks before a new clock's tempo is given (a quarter of a beat) */
#ifndef MCK_LOST_MS
#define MCK_LOST_MS 1000u                 /* no tick this long: the clock is gone (the app's own tempo again) */
#endif
#define MCK_SLOW_US 150000u               /* a gap longer than this between ticks (16.7 BPM): the clock began again */
#define MCK_FAST_US 4000u                 /* a first tempo faster than this a tick (625 BPM): bunched ticks, no tempo */
#define MCK_JIT_US 60.0f                  /* the least jitter a stamp is taken to have (the 10 kHz look: 0.05 ms) */
#define MCK_JIT_BLE_US 500.0f             /* the same for Bluetooth MIDI's stamps, the sender's whole milliseconds */
#define MCK_STEP_KEEP 8u                  /* ticks kept when the line moves to a step (enough for the tempo; few enough
                                           * that a glide's start, which looks like a step, is followed as fast) */

/* the leader's transport, as followed */
enum { MCK_STOPPED, MCK_ARMED, MCK_RUNNING };
/* what happened since the app last asked (mck_in_take), a bit each */
#define MCK_EV_START 1u                   /* START: the song began at its top (place 0 at the first tick after it) */
#define MCK_EV_CONT 2u                    /* CONTINUE: it went on from the place SONG POSITION or STOP left */
#define MCK_EV_STOP 4u                    /* STOP */
#define MCK_EV_SPP 8u                     /* SONG POSITION: a new place (stopped: where CONTINUE starts; playing: a jump) */
#define MCK_EV_FOUND 16u                  /* a clock came: its tempo is known (mck_view_bpm) */
#define MCK_EV_LOST 32u                   /* no clock for MCK_LOST_MS: no tempo, stopped; the app plays on by itself */
#define MCK_EV_TEMPO 64u                  /* the tempo jumped (the line began again) */

typedef struct {                          /* what the render reads: published whole by the main loop */
    uint32_t t;                           /* the newest tick, where the line puts it (timer) */
    int32_t pos;                          /* the song's place at t, in clocks from its top (mck_view_phase for its
                                           * place in a bar: exact however long the song has run) */
    float per;                            /* timer ticks a clock; 0: no tempo yet */
    uint8_t run;                          /* MCK_STOPPED / MCK_ARMED / MCK_RUNNING */
    uint8_t gen;                          /* +1 at each START, CONTINUE or jump: a new place to go to, not a drift */
    uint8_t live;                         /* a clock is coming in */
    uint8_t rsv;
} mck_view;

typedef struct {
    uint32_t ring[MCK_N];                 /* the ticks the line is fitted through (an outlier: where it should have been) */
    uint32_t raw[3];                      /* the last three ticks as they came (a new tempo starts from them) */
    uint32_t n, w, nraw;                  /* ticks in the fit; the ring's next slot; ticks in raw */
    uint32_t last;                        /* the newest tick's stamp */
    float per, off, var;                  /* the line: timer ticks a clock; where it puts the newest tick, from its stamp;
                                           * the stamps' variance about it (timer ticks squared) */
    float j2;                             /* the least variance a stamp is taken to have (mck_in_jitter) */
    int32_t pos, spp;                     /* the place at the newest tick (clocks); where a CONTINUE starts */
    uint32_t ev;
    uint8_t run, live, have, bad;         /* transport; ticks come; a tempo is given; outliers in a row (bit 7: late) */
    uint8_t gen, rsv[3];
    uint32_t ticks, jumps, outl, steps;   /* (diagnostics: ticks since the clock came, new tempos, outliers, and the
                                           * times the line moved with its tempo kept) */
    mck_view pub[2];
    volatile uint8_t cur;
} mck_in;

static inline void mck_in_publish(mck_in *c)
{
    mck_view *v = &c->pub[c->cur ^ 1u];
    v->t = c->last + (uint32_t)(int32_t)(c->off >= 0.0f ? c->off + 0.5f : c->off - 0.5f);
    v->pos = c->pos;
    v->per = c->have ? c->per : 0.0f;
    v->run = c->run;
    v->gen = c->gen;
    v->live = c->live;
    __asm__ volatile("" ::: "memory");    /* (the copy is whole before it is the one) */
    c->cur ^= 1u;
}

static inline void mck_in_init(mck_in *c)
{
    uint8_t *p = (uint8_t *)c;
    uint32_t i;
    for (i = 0; i < sizeof *c; i++)
        p[i] = 0;
    c->j2 = MCK_JIT_US * MCK_JIT_US * (float)(MCK_TPU * MCK_TPU);
}

/* How fine this clock's stamps are, after mck_in_init: the least jitter one is taken to have, microseconds. As it
 * starts, MCK_JIT_US (USB's and the jack's stamps on the FM-1). Bluetooth MIDI's are the sender's whole milliseconds
 * (MCK_JIT_BLE_US): left at USB's, a steady Bluetooth clock looked like one whose tempo jumped several times a second
 * (the stamps' rounding flips by a whole millisecond now and then, far outside a 0.06 ms jitter) */
static inline void mck_in_jitter(mck_in *c, float us)
{
    float j = us * (float)MCK_TPU;
    c->j2 = j * j;
}

/* The curve through the ring's ticks, oldest first (k = 0 .. n-1): each stamp less k times a first guess of the
 * period (the ends' slope), so every sum is of small numbers; then least squares on three orthogonal polynomials of k
 * (1, k - kbar, (k - kbar)^2 - m2). The square term is kept only when it is three times its own noise: a tempo that
 * glides (a knob turned, a ritardando) bends the ticks' times, and a straight line through a bend misplaces its end by
 * c n^2 / 6 (13 ms for 100 -> 140 BPM over two bars); otherwise the straight line, the steadier of the two.
 * Sets per (the tempo at the newest tick), var, and off: where the curve puts the newest tick, from c->last */
static inline void mck_fit(mck_in *c)
{
    uint32_t n = c->n, i, first = (c->w - n) & (MCK_N - 1u), t0 = c->ring[first];
    uint32_t tn = c->ring[(c->w - 1u) & (MCK_N - 1u)];
    float fn = (float)n, p0, kbar, m2, se = 0.0f, ske = 0.0f, sqe = 0.0f, see = 0.0f, skk, sqq, b, q2, emean, sse, en, kn;
    if (n < 2u) {
        c->off = (float)(int32_t)(tn - c->last);
        c->var = 0.0f;
        return;
    }
    p0 = (float)(int32_t)(tn - t0) / (fn - 1.0f);
    kbar = 0.5f * (fn - 1.0f);
    m2 = (fn * fn - 1.0f) / 12.0f;
    for (i = 0; i < n; i++) {
        float k = (float)i - kbar, e = (float)(int32_t)(c->ring[(first + i) & (MCK_N - 1u)] - t0) - p0 * (float)i;
        se += e;
        ske += k * e;
        sqe += (k * k - m2) * e;
        see += e * e;
    }
    skk = fn * (fn * fn - 1.0f) / 12.0f;
    sqq = fn * (fn * fn - 1.0f) * (fn * fn - 4.0f) / 180.0f;
    b = ske / skk;
    emean = se / fn;
    sse = see - fn * emean * emean - b * ske;
    q2 = 0.0f;
    if (n >= 8u) {
        float q = sqe / sqq, sse2 = sse - q * sqe, v2 = sse2 > 0.0f ? sse2 / (fn - 3.0f) : 0.0f;
        float j2 = c->j2;
        if (q * q * sqq > 9.0f * (v2 > j2 ? v2 : j2)) {   /* (the bend is real: three times its noise) */
            q2 = q;
            sse = sse2;
        }
    }
    kn = (fn - 1.0f) - kbar;              /* (the newest tick's k - kbar) */
    c->per = p0 + b + 2.0f * q2 * kn;     /* the slope at the newest tick */
    en = (float)(int32_t)(tn - t0) - p0 * (fn - 1.0f);   /* (the newest in the ring, less the guess) */
    c->off = emean + b * kn + q2 * (kn * kn - m2) - en + (float)(int32_t)(tn - c->last);
    c->var = n > 3u && sse > 0.0f ? sse / (fn - (q2 != 0.0f ? 3.0f : 2.0f)) : 0.0f;
}

static inline void mck_in_push(mck_in *c, uint32_t t)
{
    c->ring[c->w] = t;
    c->w = (c->w + 1u) & (MCK_N - 1u);
    if (c->n < MCK_N)
        c->n++;
}

static inline void mck_in_raw(mck_in *c, uint32_t t)
{
    if (c->nraw == 3u) {
        c->raw[0] = c->raw[1];
        c->raw[1] = c->raw[2];
        c->nraw = 2u;
    }
    c->raw[c->nraw++] = t;
}

/* the line moves by d (timer ticks) with its tempo kept: every tick it is fitted through moves with it */
static inline void mck_in_shift(mck_in *c, float d)
{
    uint32_t i, u = (uint32_t)(int32_t)(d >= 0.0f ? d + 0.5f : d - 0.5f);
    for (i = 0; i < MCK_N; i++)
        c->ring[i] += u;
}

/* a clock tick (F8) that landed at t */
static inline void mck_in_tick(mck_in *c, uint32_t t)
{
    int32_t gap = (int32_t)(t - c->last);
    if (!c->live || gap > (int32_t)(MCK_SLOW_US * MCK_TPU)) {
        c->n = 0;                         /* a clock (again): the line from here */
        c->w = 0;
        c->nraw = 0;
        c->bad = 0;
        c->have = 0;
        c->live = 1;
        c->ticks = 0;
        gap = 0;
    }
    if (gap < 0)
        t = c->last;                      /* (a stamp before the last one: taken as the same moment) */
    c->ticks++;
    mck_in_raw(c, t);
    if (c->n >= MCK_MIN_FIT && c->per > 0.0f) {
        /* where the line said this tick would land, and how far off it is */
        float want = (float)(int32_t)(c->last - t) + c->off + c->per;   /* (the line's place, from t) */
        float j2 = c->j2;
        /* (three sigma off: an outlier. No allowance for a glide: the square term follows a bend, and a glide's sudden
         * start or end is caught soonest as three outliers in a row, a new line) */
        float s2 = c->var > j2 ? c->var : j2;
        if (c->run == MCK_ARMED && want * want > s2) {
            /* the first tick after START / CONTINUE, more than a stamp's own jitter off the line: the leader began its
             * ticks again with the song (most do: a drum machine, a DAW, an FM-1 whose stopped ticks ran on a grid of
             * their own), up to half a tick from where they were. The tempo is the same one, so the line goes through
             * this tick and keeps its slope: the place is right from the song's first tick. (Left to the three-in-a-row
             * rule, the song ran two ticks on the old grid and then on a tempo made from three stamps: on two FM-1s
             * over Bluetooth, 14 Dec 2026, the follower was up to 14 ms off for the first two seconds after PLAY.) */
            mck_in_shift(c, -want);
            c->bad = 0;
            c->steps++;
            mck_in_push(c, t);
            c->last = t;
            mck_fit(c);
            return;
        }
        if (want * want > 9.0f * s2) {
            uint8_t side = want < 0.0f ? 0x80u : 0u;                     /* (late) */
            c->outl++;
            if ((c->bad & 0x80u) != side)
                c->bad = 0;
            c->bad = (uint8_t)(side | ((c->bad & 0x7Fu) + 1u));
            if ((c->bad & 0x7Fu) >= 3u && c->nraw == 3u && c->n >= 3u) {
                /* three in a row, the same side. Evenly spaced at the line's own tempo (their spacing within three
                 * sigma of it: a difference of two stamps has twice a stamp's variance): the ticks stepped, the tempo
                 * did not (the leader moved its grid, or a Bluetooth sender's time base stepped). The line moves to
                 * them, by the mean of how far off the three were, and they go in the ring as they came */
                float d1 = (float)(int32_t)(c->raw[1] - c->raw[0]) - c->per;
                float d2 = (float)(int32_t)(c->raw[2] - c->raw[0]) - 2.0f * c->per;
                if (d1 * d1 <= 18.0f * s2 && d2 * d2 <= 18.0f * s2) {
                    uint32_t i1 = (c->w - 2u) & (MCK_N - 1u), i2 = (c->w - 1u) & (MCK_N - 1u);
                    float w1 = (float)(int32_t)(c->ring[i1] - c->raw[0]), w2 = (float)(int32_t)(c->ring[i2] - c->raw[1]);
                    mck_in_shift(c, -(w1 + w2 + want) * (1.0f / 3.0f));
                    c->ring[i1] = c->raw[0];
                    c->ring[i2] = c->raw[1];
                    if (c->n > MCK_STEP_KEEP - 1u)
                        c->n = MCK_STEP_KEEP - 1u;
                    c->bad = 0;
                    c->steps++;
                    mck_in_push(c, t);
                    c->last = t;
                    mck_fit(c);
                    return;
                }
            }
            if ((c->bad & 0x7Fu) >= 3u) { /* three in a row, the same side, at another spacing: a new tempo, from the three */
                uint32_t i;
                c->n = 0;
                c->w = 0;
                for (i = 0; i < c->nraw; i++)
                    mck_in_push(c, c->raw[i]);
                c->bad = 0;
                c->jumps++;
                c->ev |= MCK_EV_TEMPO;
                c->last = t;
                mck_fit(c);
                if (c->per < (float)MCK_FAST_US * (float)MCK_TPU)
                    c->per = (float)MCK_FAST_US * (float)MCK_TPU;   /* (three bunched: the next ticks will say) */
                return;
            }
            /* held back: the line's own place goes in the ring; the stamp waits to see if more follow it */
            mck_in_push(c, t + (uint32_t)(int32_t)(want >= 0.0f ? want + 0.5f : want - 0.5f));
            c->last = t;
            mck_fit(c);
            return;
        }
        c->bad = 0;
    }
    mck_in_push(c, t);
    c->last = t;
    mck_fit(c);
    if (!c->have && c->n >= MCK_MIN_FIT &&
        c->per >= (float)MCK_FAST_US * (float)MCK_TPU && c->per <= (float)MCK_SLOW_US * (float)MCK_TPU) {
        c->have = 1;                      /* a tempo: given from now */
        c->ev |= MCK_EV_FOUND;
    }
}

/* a real-time message (F8, FA, FB, FC) that landed at t */
static inline void mck_in_rt(mck_in *c, uint32_t st, uint32_t t)
{
    switch (st) {
    case 0xF8u:
        mck_in_tick(c, t);
        if (c->run == MCK_ARMED) {        /* the first tick after START / CONTINUE: the place it named */
            c->run = MCK_RUNNING;
            c->pos = c->spp;
            c->gen++;
        } else if (c->run == MCK_RUNNING)
            c->pos++;
        break;
    case 0xFAu:                           /* START: from the top */
        if (!c->live)
            c->last = t;                  /* (no clock yet: its first tick is waited for MCK_LOST_MS, then given up) */
        c->spp = 0;
        c->run = MCK_ARMED;
        c->ev |= MCK_EV_START;
        c->ev &= ~MCK_EV_STOP;
        break;
    case 0xFBu:                           /* CONTINUE: from the song position */
        if (c->run == MCK_RUNNING)
            return;
        if (!c->live)
            c->last = t;
        c->run = MCK_ARMED;
        c->ev |= MCK_EV_CONT;
        c->ev &= ~MCK_EV_STOP;
        break;
    case 0xFCu:                           /* STOP: the place kept, a CONTINUE goes on from the next tick */
        if (c->run == MCK_RUNNING)
            c->spp = c->pos + 1;
        c->run = MCK_STOPPED;
        c->ev |= MCK_EV_STOP;
        break;
    default:
        return;
    }
    mck_in_publish(c);
}

/* SONG POSITION (F2): sixteenths from the top. Stopped: where CONTINUE starts. Playing: a jump, the next tick there */
static inline void mck_in_spp(mck_in *c, uint32_t sixteenths)
{
    c->spp = (int32_t)(sixteenths & 0x3FFFu) * 6;
    if (c->run == MCK_RUNNING) {
        c->pos = c->spp - 1;              /* (the next tick is the place) */
        c->gen++;
    }
    c->ev |= MCK_EV_SPP;
    mck_in_publish(c);
}

/* a USB-MIDI event packet as plat_midi_in gives it (byte 0 cable/CIN, then status, data 1, data 2) that landed at t:
 * 1 = a clock message, taken (F8 FA FB FC, F2); 0 = anything else, for the app */
static inline int mck_in_midi(mck_in *c, uint32_t pkt, uint32_t t)
{
    uint32_t st = (pkt >> 8) & 0xFFu;
    if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu) {
        mck_in_rt(c, st, t);
        return 1;
    }
    if (st == 0xF2u) {
        mck_in_spp(c, ((pkt >> 16) & 0x7Fu) | ((pkt >> 24) & 0x7Fu) << 7);
        return 1;
    }
    return 0;
}

/* the main loop, every pass: a clock gone for MCK_LOST_MS is no clock (no tempo; stopped as followed), and so is a START
 * or CONTINUE that no tick followed in that time */
static inline void mck_in_poll(mck_in *c, uint32_t now)
{
    if ((c->live || c->run != MCK_STOPPED) && (int32_t)(now - c->last) > (int32_t)(MCK_LOST_MS * 1000u * MCK_TPU)) {
        c->live = 0;
        c->have = 0;
        c->n = 0;
        c->w = 0;
        c->per = 0.0f;
        if (c->run == MCK_RUNNING)
            c->spp = c->pos + 1;
        c->run = MCK_STOPPED;
        c->ev |= MCK_EV_LOST;
        mck_in_publish(c);
    }
}

/* what happened since the last call (MCK_EV_*), once */
static inline uint32_t mck_in_take(mck_in *c)
{
    uint32_t e = c->ev;
    c->ev = 0;
    return e;
}

static inline void mck_in_view(const mck_in *c, mck_view *v)
{
    *v = c->pub[c->cur];
}

/* the tempo, BPM (0: none yet) */
static inline float mck_view_bpm(const mck_view *v)
{
    return v->per > 0.0f ? 2.5e6f * (float)MCK_TPU / v->per : 0.0f;
}

/* how far past the newest tick the leader is at time t, in clocks (0 when it does not play or no tempo is known) */
static inline float mck_view_frac(const mck_view *v, uint32_t t)
{
    if (v->run != MCK_RUNNING || !(v->per > 0.0f))
        return 0.0f;
    return (float)(int32_t)(t - v->t) / v->per;
}

/* the leader's place at time t (clocks from the song's top, fractions between ticks); stopped: where it stopped. A float:
 * for a long song's place in its bar, mck_view_phase */
static inline float mck_view_pos(const mck_view *v, uint32_t t)
{
    return (float)v->pos + mck_view_frac(v, t);
}

/* the leader's place at time t within a span of `every` clocks counted from the song's top (a bar: 96 in 4/4), 0 ..
 * every: the whole clocks taken first, so it stays exact */
static inline float mck_view_phase(const mck_view *v, uint32_t t, int32_t every)
{
    int32_t w = every > 0 ? v->pos % every : v->pos;
    float p = (float)(w < 0 ? w + every : w) + mck_view_frac(v, t);
    if (every > 0) {
        while (p >= (float)every)
            p -= (float)every;
        while (p < 0.0f)
            p += (float)every;
    }
    return p;
}

/* when (timer) the leader's place is next a whole multiple of `every` clocks (a bar: 96 in 4/4; a beat: 24), at or
 * after t; t itself when it does not play or no tempo is known */
static inline uint32_t mck_view_next(const mck_view *v, uint32_t t, int32_t every)
{
    float p, k;
    if (v->run != MCK_RUNNING || !(v->per > 0.0f) || every <= 0)
        return t;
    p = mck_view_phase(v, t, every);
    k = p > 0.0f ? (float)every - p : 0.0f;   /* (clocks to the next whole span) */
    return t + (uint32_t)(int32_t)(k * v->per + 0.5f);
}

/* ------------------------------------------------------------------------------------------------- leading --- */
typedef struct {
    float acc;                            /* stopped and ticking: how far into a tick the clock is (0..1) */
    int32_t next;                         /* playing: the next whole place (clock) a tick goes out on */
    uint8_t run;                          /* START (or CONTINUE) went out, STOP not yet */
    uint8_t ticking;                      /* stopped, the ticks go on (a computer's tempo); else nothing while stopped */
    uint8_t wait;                         /* CONTINUE went out, its first tick (on the next sixteenth) not yet */
    uint8_t rsv;
} mck_out;

typedef void (*mck_emit)(void *ctx, uint32_t pkt, uint32_t due);   /* a USB-MIDI packet (cable 0) and when it is due */
#define MCK_PKT(st) (0x0Fu | (uint32_t)(st) << 8)

static inline void mck_out_init(mck_out *o, int ticking_when_stopped)
{
    o->acc = 0.0f;
    o->next = 0;
    o->run = 0;
    o->ticking = (uint8_t)(ticking_when_stopped != 0);
    o->wait = 0;
    o->rsv = 0;
}

/* A piece of sound heard from `due` for `dur` (in whatever the emitter's `due` counts), in which the song's clock moved
 * d24 clocks (its tempo / 2.5 s, times the piece's seconds). playing: the song plays; restarted: it began again with
 * this piece (from its top when pos < 0.5, sent as START; else from pos, as SONG POSITION + CONTINUE, its first tick
 * on the next sixteenth); pos: the song's place at the piece's start (clocks from its top). Ticks go on the song's
 * whole places in [pos, pos + d24), each due at its moment in the piece; a START's first tick is due with it. */
static inline void mck_out_chunk(mck_out *o, int playing, int restarted, float pos, float d24, uint32_t due, uint32_t dur,
                                 mck_emit emit, void *ctx)
{
    float step = d24 > 0.0f ? (float)dur / d24 : 0.0f, end = pos + d24;
    int32_t k;
    if (playing && (!o->run || restarted)) {
        if (o->run)
            emit(ctx, MCK_PKT(0xFCu), due);
        if (pos < 0.5f) {
            emit(ctx, MCK_PKT(0xFAu), due);
            o->next = 0;
            o->wait = 0;
            pos = 0.0f;                   /* (its first tick with it) */
            end = d24;
        } else {
            uint32_t s = ((uint32_t)(int32_t)pos + 5u) / 6u;          /* (the next sixteenth: SPP's unit) */
            if ((float)(s * 6u) < pos)
                s++;
            emit(ctx, 0x03u | 0xF2u << 8 | (s & 0x7Fu) << 16 | ((s >> 7) & 0x7Fu) << 24, due);
            emit(ctx, MCK_PKT(0xFBu), due);
            o->next = (int32_t)(s * 6u);
            o->wait = 1;                  /* (up to 6 clocks ahead of the place until then) */
        }
        o->run = 1;
    } else if (!playing && o->run) {
        emit(ctx, MCK_PKT(0xFCu), due);
        o->run = 0;
        o->wait = 0;
    }
    if (playing) {
        if ((float)o->next < pos - 0.5f || (float)o->next > end + (o->wait ? 6.0f : 1.0f)) {
            k = (int32_t)pos;             /* (the place moved without a restart: the ticks go on from its grid) */
            o->next = (float)k < pos ? k + 1 : k;
            o->wait = 0;
        }
        for (k = o->next; (float)k < end; k++) {
            float at = ((float)k - pos) * step;
            emit(ctx, MCK_PKT(0xF8u), due + (uint32_t)(at > 0.0f ? at + 0.5f : 0.0f));
            o->wait = 0;
        }
        o->next = k;
        return;
    }
    if (!o->ticking) {
        o->acc = 0.0f;
        return;
    }
    {                                     /* stopped, ticking at the tempo: the first tick 1 - acc clocks in */
        float at = o->acc > 0.0f ? 1.0f - o->acc : 0.0f;
        for (; at < d24; at += 1.0f)
            emit(ctx, MCK_PKT(0xF8u), due + (uint32_t)(at * step + 0.5f));
        o->acc = 1.0f - (at - d24);       /* (at - d24: how far past the piece the next tick is) */
        if (o->acc >= 1.0f)
            o->acc = 0.0f;
    }
}

/* an FM-1 by the name it advertises over Bluetooth MIDI (fm1-base: "FM-1 XXXX", or an app's own name) */
static inline int mck_is_fm1(const char *name)
{
    static const char *const AP[] = {"FM-1 ", "FM1-", "Optimist ", "FMLOOP", "PIKOVIBE", "FINGERPAINT", "AFTERGLOW"};
    uint32_t i, j;
    for (i = 0; i < sizeof AP / sizeof AP[0]; i++) {
        for (j = 0; AP[i][j] && name[j] == AP[i][j]; j++)
            ;
        if (!AP[i][j])
            return 1;
    }
    return 0;
}
