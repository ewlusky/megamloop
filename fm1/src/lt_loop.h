/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOPTRON FM-1 edition - the loop station (it runs in the audio interrupt).
 * Copyright (C) 2026 Evan (ewlusky)
 *
 * Four tracks. A loop is kept as what was played - which key went down and up, and when - not as sound: the FM-1 has
 * a third of a megabyte to spare, which would be a few seconds of tape, and this way a loop can be a minute and a half
 * long, costs four bytes a key press, stays as clean as the voice that plays it, and can be slowed down, sped up or
 * given another sound afterwards. A track's part (lt_voice.h) plays its loop; the keys have a part of their own.
 *
 * The rules of LOOPTRON for VIBE FM stand: the first loop is as long as you played it (from your first note to the
 * press that ends it) and sets the length; every other loop is rounded to a quarter, a half, one, two, three, four,
 * six or eight times it, and a take that is stopped early records on until that length is full. What was played after
 * the end goes to the top of the loop. Each track has one step of undo and redo. The beat for the effects comes from
 * the first loop: the tempo between 80 and 160 BPM that fits it.
 *
 * An event is 32 bits: when (20 bits, in steps of 4 frames from the top of its loop), the note (7), the layer's voice
 * (2), the velocity (3; 0 = the key goes up). A track keeps them in order of time, LT_NEV at most, and a second copy
 * for undo. Time is counted in frames x 256, so the tempo (lt_rate) can move by a fraction of a percent. */
#pragma once

#define LT_NEV 1000u                             /* events a track (500 notes) */
#define LT_MAXLEN 3999936u                       /* frames a loop at most: 90 s (a multiple of 192) */
#define LT_MINLEN 11136u                         /* the first loop at least: a quarter second */
#define LT_EVT 0xFFFFFu
enum { TS_EMPTY, TS_ARMED, TS_REC, TS_PLAY, TS_DUB };
enum { LC_NOTE_ON = 1, LC_NOTE_OFF, LC_REC, LC_UNDO, LC_CLEAR, LC_MUTE, LC_PLAY, LC_SEL, LC_LOAD, LC_PANIC, LC_STOP };
enum { LM_KEPT = 1, LM_CLOSING, LM_FULL, LM_UNDO, LM_REDO, LM_THROWN, LM_LOADED };

typedef struct {
    uint32_t state, n, ix, len, pos, target;     /* n events; ix: the next to play; len frames; pos, target frames x 256 */
    uint32_t layer, mute, has_undo, un, cur, snap, undone, gen;
    uint32_t on[4];                              /* the keys that went on the track and are still down (bit = note) */
} lt_track;
static lt_track lt_tk[4];
static uint32_t lt_evb[4][2][LT_NEV] __attribute__((section(".pool")));

/* a song as it is kept in a slot of the flash: the four loops, their sounds, the tempo */
#define LT_SONG_VER 1u
typedef struct {
    uint8_t ver, sel, pad_[2];
    uint8_t snd[4][SN_N];
    uint8_t level[4], mute[4];
    uint32_t M, rate, len[4], n[4], ofs[4], layer[4];
    uint32_t ev[4][LT_NEV];
} lt_song_t;
static lt_song_t lt_save __attribute__((section(".pool")));

/* ---- the main loop writes, the interrupt reads */
static volatile uint32_t lc_q[64], lc_w, lc_r;   /* commands: cmd | a << 8 | b << 16 */
static volatile uint32_t lt_rate = 4096;         /* the tempo against the tempo the loops were played at, Q12 */
static volatile uint32_t lt_after_dub, lt_fx_all;   /* SETUP: after a take straight on to DUB; the effects take the keys too */
/* ---- the interrupt writes, the main loop reads */
static volatile uint32_t lt_st_state[4], lt_st_len[4], lt_st_pos[4], lt_st_n[4], lt_st_mute[4], lt_st_undo[4],
                         lt_st_target[4], lt_st_gen[4], lt_st_act[5];
static volatile uint32_t lt_st_run, lt_st_M, lt_st_beats, lt_st_blen, lt_st_e8, lt_st_sel, lt_st_peak, lt_st_quiet,
                         lt_st_msg, lt_st_fresh, lt_st_loads;

static void lt_send(uint32_t cmd, uint32_t a, uint32_t b)   /* the main loop: a command for the next block */
{
    uint32_t w = lc_w;
    if (w - lc_r >= 64u) return;
    lc_q[w & 63u] = cmd | a << 8 | b << 16;
    lc_w = w + 1u;
}

/* ---- from here on: the interrupt */
static uint32_t lt_M, lt_mpos, lt_run, lt_sel;   /* the first loop's length (frames) and where it is (x 256); playing */
static uint32_t lt_beats, lt_blen = 22050;       /* beats in the first loop, frames a beat (120 BPM until there is one) */
static uint32_t lt_s8, lt_e8, lt_quiet, lt_top;  /* lt_top: the first loop is at its top now (PLAY, a first loop made) */

static inline uint32_t lt_ev_t(uint32_t e) { return e & LT_EVT; }
static inline uint32_t *lt_ev(uint32_t k) { return lt_evb[k & 3u][lt_tk[k & 3u].cur & 1u]; }
static void lt_msg(uint32_t code, uint32_t k) { lt_st_msg = (((lt_st_msg >> 16) + 1u) << 16) | (k & 255u) << 8 | code; }

static void lt_seek(uint32_t k)                  /* the cursor: the first event at or after where the loop is */
{
    lt_track *t = &lt_tk[k];
    const uint32_t *e = lt_ev(k);
    uint32_t i = 0;
    while (i < t->n && (lt_ev_t(e[i]) << 10) < t->pos) i++;
    t->ix = i;
}

static int lt_any(void)                          /* is there a loop, or a take running? */
{
    uint32_t k;
    for (k = 0; k < 4u; k++) if (lt_tk[k].state >= TS_REC) return 1;
    return 0;
}

static void lt_set_beat(void)                    /* the first loop's beat: the tempo from 80 BPM up that fits it */
{
    uint32_t b = 1;
    if (!lt_M) { lt_beats = 0; lt_blen = 22050; return; }
    while (2646000u * b < 80u * lt_M && b < 64u) b *= 2u;
    lt_beats = b; lt_blen = lt_M / b;
    if (lt_blen < 96u) lt_blen = 96u;
}

static void lt_put(uint32_t k, uint32_t note, uint32_t v3)   /* a key of yours goes on track k, where its loop is now */
{
    lt_track *t = &lt_tk[k];
    uint32_t *e = lt_ev(k), tm, i, j;
    if (t->snap) {                               /* the first key of an overdub: the loop as it was, for undo */
        uint32_t *s = lt_evb[k][(t->cur ^ 1u) & 1u];
        for (i = 0; i < t->n; i++) s[i] = e[i];
        t->un = t->n; t->has_undo = 1; t->undone = 0; t->snap = 0;
    }
    if (t->n >= LT_NEV - (v3 ? 16u : 0u)) {      /* full (the last places are kept for keys that are down to go up) */
        if (v3) lt_msg(LM_FULL, k);
        return;
    }
    tm = t->pos >> 10;
    if (t->state == TS_DUB && tm >= t->len >> 2) tm = (t->len >> 2) - 1u;
    if (tm > LT_EVT) tm = LT_EVT;
    i = t->state == TS_REC ? t->n : t->ix;
    if (i > t->n) i = t->n;
    for (j = t->n; j > i; j--) e[j] = e[j - 1u];
    e[i] = tm | (note & 127u) << 20 | (t->layer % 3u) << 27 | (v3 & 7u) << 29;
    t->n++;
    if (t->state == TS_DUB) t->ix = i + 1u;      /* (it is heard from the keys now: the loop plays it from the next round) */
    t->gen++;
}

static void lt_flush_on(uint32_t k)              /* a take ends with keys still down: they go up on the track here */
{
    lt_track *t = &lt_tk[k];
    uint32_t w, b;
    for (w = 0; w < 4u; w++)
        for (b = 0; t->on[w] && b < 32u; b++)
            if (t->on[w] >> b & 1u) { t->on[w] &= ~(1u << b); lt_put(k, w * 32u + b, 0); }
}

static void lt_dub_begin(uint32_t k)
{
    lt_track *t = &lt_tk[k];
    t->state = TS_DUB; t->snap = 1;
    t->on[0] = t->on[1] = t->on[2] = t->on[3] = 0;
}

static void lt_dub_end(uint32_t k)
{
    lt_track *t = &lt_tk[k];
    lt_flush_on(k);
    if (t->snap) t->snap = 0;                    /* (nothing was played: no layer, the undo stays) */
    else t->layer++;
    t->state = TS_PLAY;
}

static void lt_restart(void)                     /* every loop to where it is when the first one is at its top */
{
    uint32_t k, d = lt_mpos;
    for (k = 0; k < 4u; k++) {
        lt_track *t = &lt_tk[k];
        if (t->state >= TS_PLAY && t->len) {
            uint32_t lenq = t->len << 8;
            t->pos = (t->pos % lenq + lenq - d % lenq) % lenq;
            lt_seek(k);
        }
    }
    lt_mpos = 0; lt_top = 1;
}

static void lt_rec_begin(uint32_t k)             /* the first key after REC: the take starts with it */
{
    lt_track *t = &lt_tk[k];
    if (!lt_run) { if (lt_M) lt_restart(); lt_run = 1; }
    t->state = TS_REC; t->pos = 0; t->n = 0; t->ix = 0; t->len = 0; t->target = 0;
    t->has_undo = 0; t->un = 0; t->snap = 0; t->layer = 0; t->undone = 0;
    t->on[0] = t->on[1] = t->on[2] = t->on[3] = 0;
    t->gen++;
}

static void lt_rec_close(uint32_t k, uint32_t len)   /* the take is a loop of len frames now */
{
    lt_track *t = &lt_tk[k];
    uint32_t *e = lt_ev(k), *s = lt_evb[k][(t->cur ^ 1u) & 1u], lu = len >> 2, lenq = len << 8, n, j, i, a, b;
    n = t->n;
    lt_flush_on(k);
    /* the keys still down as it closes go up at the very end of the loop (at the top they would cut the same key
     * played there) - unless the press came long after the end: then they go up where they are, like the rest */
    if (t->n > n && lt_ev_t(e[n]) < lu + 64u)
        for (i = n; i < t->n; i++) e[i] = (e[i] & ~LT_EVT) | (lu - 1u);
    else n = t->n;
    for (j = 0; j < n && lt_ev_t(e[j]) < lu; j++) {}
    if (j < n) {                                 /* what was played after the end goes to the top (two runs in order: merged) */
        for (i = j; i < n; i++) {
            uint32_t tm = lt_ev_t(e[i]) - lu;
            if (tm >= lu) tm = lu - 1u;
            e[i] = (e[i] & ~LT_EVT) | tm;
        }
        for (i = 0; i < j; i++) s[i] = e[i];
        a = 0; b = j; i = 0;
        while (a < j && b < n) e[i++] = lt_ev_t(e[b]) < lt_ev_t(s[a]) ? e[b++] : s[a++];
        while (a < j) e[i++] = s[a++];
    }
    t->len = len; t->target = 0;
    while (t->pos >= lenq) t->pos -= lenq;
    t->state = TS_PLAY; t->layer = 1; t->snap = 0;
    t->has_undo = 1; t->un = 0; t->undone = 0;   /* (undo: the loop without this take, silent but as long) */
    lt_seek(k);
    if (!lt_M) { lt_M = len; lt_mpos = t->pos; lt_top = 1; lt_set_beat(); lt_st_fresh = lt_st_fresh + 1u; }
    lt_msg(LM_KEPT, k);
    if (lt_after_dub && k == lt_sel && lt_run) lt_dub_begin(k);
    t->gen++;
}

static void lt_rec_stop(uint32_t k, uint32_t now)   /* REC again: how long will it be? (now: it closes whatever) */
{
    static const uint8_t RN[8] = {1, 1, 1, 2, 3, 4, 6, 8}, RD[8] = {4, 2, 1, 1, 1, 1, 1, 1};
    lt_track *t = &lt_tk[k];
    uint32_t rl = t->pos >> 8, tg, i, best = 0xFFFFFFFFu;
    if (!lt_M) {                                 /* the first loop: as it was played (a multiple of 192 frames, so
                                                  * every beat and every shorter loop is a whole number of them) */
        tg = rl / 192u * 192u;
        if (tg < LT_MINLEN) tg = LT_MINLEN;
        if (tg > LT_MAXLEN) tg = LT_MAXLEN;
    } else {                                     /* the others: the nearest of 1/4 .. 8 times the first */
        tg = lt_M / 4u;
        for (i = 0; i < 8u; i++) {
            uint32_t L = lt_M / RD[i] * RN[i], d;
            if (L > LT_MAXLEN) break;
            d = L > rl ? L - rl : rl - L;
            if (d < best) { best = d; tg = L; }
        }
    }
    if (now || tg <= rl) lt_rec_close(k, tg);
    else { t->target = tg << 8; lt_msg(LM_CLOSING, k); }
}

static void lt_clear(uint32_t k)
{
    lt_track *t = &lt_tk[k];
    uint32_t gen = t->gen + 1u, cur = t->cur, i;
    for (i = 0; i < sizeof *t / 4u; i++) ((uint32_t *)t)[i] = 0;
    t->gen = gen; t->cur = cur;
    lt_part_all_off(&lt_pt[k]);
    if (!lt_any()) { lt_M = 0; lt_mpos = 0; lt_run = 0; lt_set_beat(); lt_st_fresh = lt_st_fresh + 1u; }
}

static void lt_undo(uint32_t k)                  /* REC held */
{
    lt_track *t = &lt_tk[k];
    uint32_t n;
    switch (t->state) {
    case TS_ARMED: t->state = TS_EMPTY; return;
    case TS_REC: lt_clear(k); lt_msg(LM_THROWN, k); return;   /* the take is thrown away */
    case TS_DUB:
        if (t->snap) { t->snap = 0; t->state = TS_PLAY; }
        else lt_dub_end(k);
        break;
    case TS_PLAY: break;
    default: return;
    }
    if (!t->has_undo) return;
    n = t->n; t->cur ^= 1u; t->n = t->un; t->un = n;
    t->undone ^= 1u;
    if (!t->undone) t->layer++;
    else if (t->layer) t->layer--;
    lt_seek(k);
    lt_part_all_off(&lt_pt[k]);
    t->gen++;
    lt_msg(t->undone ? LM_UNDO : LM_REDO, k);
}

static void lt_stop(void)
{
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        lt_track *t = &lt_tk[k];
        if (t->state == TS_ARMED) t->state = TS_EMPTY;
        if (t->state == TS_REC) lt_rec_stop(k, 1);
        if (t->state == TS_DUB) lt_dub_end(k);
        lt_part_all_off(&lt_pt[k]);
    }
    lt_run = 0;
}

static void lt_cycle(uint32_t k)                 /* REC: empty -> ready -> a take -> play -> overdub -> play ... */
{
    lt_track *t = &lt_tk[k];
    switch (t->state) {
    case TS_EMPTY: t->state = TS_ARMED; break;
    case TS_ARMED: t->state = TS_EMPTY; break;
    case TS_REC: if (!t->target) lt_rec_stop(k, 0); break;
    case TS_PLAY:
        if (!lt_run) { lt_restart(); lt_run = 1; }
        lt_dub_begin(k);
        break;
    default: lt_dub_end(k); break;
    }
}

static void lt_select(uint32_t k)                /* the keys play another track's sound */
{
    lt_track *t = &lt_tk[lt_sel];
    if (k == lt_sel) return;
    if (t->state == TS_ARMED) t->state = TS_EMPTY;
    else if (t->state == TS_REC) { if (!t->target) lt_rec_stop(lt_sel, 0); }
    else if (t->state == TS_DUB) lt_dub_end(lt_sel);
    lt_part_all_off(&lt_pt[LT_LIVE]);
    lt_sel = k;
    lt_pt[LT_LIVE].src = k;
}

static void lt_live_on(uint32_t note, uint32_t vel)
{
    lt_track *t = &lt_tk[lt_sel];
    uint32_t v3 = 1u + (vel > 127u ? 127u : vel) * 7u / 128u;   /* seven steps of velocity: the loop plays what you heard */
    if (t->state == TS_ARMED) lt_rec_begin(lt_sel);
    lt_part_on(&lt_pt[LT_LIVE], 0, note, v3 * 18u + 1u);
    if (t->state == TS_REC || t->state == TS_DUB) {
        lt_put(lt_sel, note, v3);
        t->on[note >> 5 & 3u] |= 1u << (note & 31u);
    }
}

static void lt_live_off(uint32_t note)
{
    lt_track *t = &lt_tk[lt_sel];
    lt_part_off(&lt_pt[LT_LIVE], 0, note);
    if (t->on[note >> 5 & 3u] >> (note & 31u) & 1u) {
        t->on[note >> 5 & 3u] &= ~(1u << (note & 31u));
        if (t->state == TS_REC || t->state == TS_DUB) lt_put(lt_sel, note, 0);
    }
}

static void lt_load(void)                        /* the song the main loop put in lt_save */
{
    const lt_song_t *s = &lt_save;
    uint32_t k, i;
    lt_stop();
    lt_part_all_off(&lt_pt[LT_LIVE]);
    for (k = 0; k < 4u; k++) {
        lt_track *t = &lt_tk[k];
        uint32_t gen = t->gen + 1u, len = s->len[k], n = s->n[k], *e = lt_evb[k][0];
        for (i = 0; i < sizeof *t / 4u; i++) ((uint32_t *)t)[i] = 0;
        t->gen = gen;
        if (len < 96u || len > LT_MAXLEN || (len & 3u) || n > LT_NEV) continue;
        for (i = 0; i < n; i++) {
            uint32_t v = s->ev[k][i];
            if (lt_ev_t(v) >= len >> 2) v = (v & ~LT_EVT) | ((len >> 2) - 1u);
            if (i && lt_ev_t(v) < lt_ev_t(e[i - 1u])) v = (v & ~LT_EVT) | lt_ev_t(e[i - 1u]);
            e[i] = v;
        }
        t->n = n; t->len = len; t->pos = s->ofs[k] % (len << 8); t->state = TS_PLAY;
        t->layer = s->layer[k] ? s->layer[k] : 1u; t->mute = s->mute[k] & 1u;
        lt_seek(k);
    }
    lt_M = lt_any() && s->M >= 96u && s->M <= LT_MAXLEN ? s->M : 0u;
    if (!lt_M)
        for (k = 0; k < 4u; k++) if (lt_tk[k].state == TS_PLAY && !lt_M) lt_M = lt_tk[k].len;
    lt_mpos = 0; lt_run = 0;
    lt_set_beat();
    lt_select(s->sel & 3u);
    lt_st_loads = lt_st_loads + 1u;
}

static void lt_commands(void)                    /* what the main loop asked for since the last block */
{
    uint32_t r = lc_r, w = lc_w, k;
    for (; r != w; r++) {
        uint32_t c = lc_q[r & 63u], a = c >> 8 & 255u, b = c >> 16 & 255u;
        switch (c & 255u) {
        case LC_NOTE_ON: lt_live_on(a & 127u, b); break;
        case LC_NOTE_OFF: lt_live_off(a & 127u); break;
        case LC_REC: lt_cycle(a & 3u); break;
        case LC_UNDO: lt_undo(a & 3u); break;
        case LC_CLEAR: lt_clear(a & 3u); break;
        case LC_MUTE:
            lt_tk[a & 3u].mute ^= 1u;
            if (lt_tk[a & 3u].mute) lt_part_all_off(&lt_pt[a & 3u]);
            break;
        case LC_PLAY:
            if (lt_run) lt_stop();
            else if (lt_any()) { lt_restart(); lt_run = 1; }
            break;
        case LC_SEL: lt_select(a & 3u); break;
        case LC_LOAD: lt_load(); break;
        case LC_PANIC: for (k = 0; k < LT_NPART; k++) lt_part_all_off(&lt_pt[k]); break;
        case LC_STOP: lt_stop(); break;
        default: break;
        }
    }
    lc_r = r;
}

static inline void lt_fire(uint32_t k, uint32_t e)   /* the loop plays an event */
{
    uint32_t v3 = e >> 29;
    if (v3) lt_part_on(&lt_pt[k], e >> 27 & 3u, e >> 20 & 127u, v3 * 18u + 1u);
    else lt_part_off(&lt_pt[k], e >> 27 & 3u, e >> 20 & 127u);
}

static void lt_advance(uint32_t adv)             /* the loops go on by adv (frames x 256): their events for this step */
{
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        lt_track *t = &lt_tk[k];
        if (t->state == TS_REC) {
            uint32_t lim = lt_M && lt_M * 8u < LT_MAXLEN ? lt_M * 8u : LT_MAXLEN;
            t->pos += adv;
            if (t->target) { if (t->pos >= t->target) lt_rec_close(k, t->target >> 8); }
            else if (t->pos >= lim << 8) lt_rec_stop(k, 1);
        } else if (t->state >= TS_PLAY && t->len) {
            const uint32_t *e = lt_ev(k);
            uint32_t lenq = t->len << 8, end = t->pos + adv;
            while (t->ix < t->n && (lt_ev_t(e[t->ix]) << 10) < end) { if (!t->mute) lt_fire(k, e[t->ix]); t->ix++; }
            if (end >= lenq) {
                end -= lenq; t->ix = 0;
                while (t->ix < t->n && (lt_ev_t(e[t->ix]) << 10) < end) { if (!t->mute) lt_fire(k, e[t->ix]); t->ix++; }
            }
            t->pos = end;
        }
    }
    if (lt_M) { lt_mpos += adv; if (lt_mpos >= lt_M << 8) lt_mpos -= lt_M << 8; }
}

/* ---- the chip echo: a quieter copy a dotted eighth later (each sound says how much of it goes there) */
#define LT_EB 32768u
static int16_t lt_eb[LT_EB] __attribute__((section(".pool")));
static uint32_t lt_ew;
static int32_t lt_bl[288], lt_bk[288], lt_bs[288], lt_tmp[LT_TICK];   /* a block: the loops, the keys, the echo's feed */

static inline int32_t lt_knee(int32_t x)         /* straight up to 3/4, then a round shoulder: nothing ever clips hard */
{
    int32_t a = x < 0 ? -x : x, d;
    if (a <= 24576) return x;
    d = a - 24576;
    if (d > 16384) d = 16384;
    a = 24576 + d - ((d * d) >> 15);
    if (a > 32767) a = 32767;
    return x < 0 ? -a : a;
}

static void lt_block(int32_t *out, uint32_t n)   /* one block of sound */
{
    uint32_t rate, spe, c, i, k, bits, peak = 0, locked, start, e8q, line_at = 0xFFFFFFFFu, line_e8 = 0, dl, all;
    int32_t src;
    if (n > 256u) n = 256u;
    lt_commands();
    rate = lt_rate;
    rate = rate < 2048u ? 2048u : rate > 8192u ? 8192u : rate;
    for (i = 0; i < n; i++) { lt_bl[i] = 0; lt_bk[i] = 0; lt_bs[i] = 0; }
    locked = lt_run && lt_M;
    start = lt_mpos; e8q = lt_blen << 7;
    for (c = 0; c < n; c += LT_TICK) {
        if (lt_run) lt_advance(2u * rate);       /* (32 frames x 256, times the tempo) */
        for (k = 0; k < LT_NPART; k++) {
            lt_part *p = &lt_pt[k];
            int32_t *dst = k == LT_LIVE ? &lt_bk[c] : &lt_bl[c], es;
            if (!(p->v[0].stage | p->v[1].stage | p->v[2].stage)) { p->active = 0; continue; }
            for (i = 0; i < LT_TICK; i++) lt_tmp[i] = 0;
            if (!lt_part_render(p, lt_tmp)) continue;
            es = (int32_t)lt_snd[p->src & 3u][SN_ECHO] * 128 / 100;
            if (es > 128) es = 128;
            for (i = 0; i < LT_TICK; i++) { dst[i] += lt_tmp[i]; lt_bs[c + i] += (lt_tmp[i] * es) >> 7; }
        }
    }
    if (lt_top) { lt_top = 0; line_at = 0; line_e8 = 0; }   /* the loops start from the top with this block */
    else if (locked && lt_run && lt_M) {         /* an eighth note of the first loop begins in this block: where? */
        uint32_t i0 = start / e8q, i1 = lt_mpos / e8q, dist = 0;
        if (lt_mpos < start) { dist = (lt_M << 8) - start; line_e8 = 0; line_at = 0; }
        else if (i1 != i0) { dist = i1 * e8q - start; line_e8 = i1; line_at = 0; }
        if (!line_at) { line_at = dist * 16u / rate; if (line_at >= n) line_at = n - 1u; }
    }
    spe = (lt_blen * 2048u / rate + 12u) / 24u * 24u;   /* frames an eighth note, as the effects want it */
    if (spe < 96u) spe = 96u;
    fx_prepare(spe);
    src = fx_src; bits = fx_bits; all = lt_fx_all;
    dl = spe * 3u / 2u;
    while (dl > LT_EB - 64u) dl >>= 1;
    for (i = 0; i < n; i++) {
        int32_t line = 0, d, o;
        if (i == line_at) { line = 1; lt_s8 = 0; lt_e8 = line_e8; }
        else if (!locked && lt_s8 >= spe) { line = 1; lt_s8 = 0; lt_e8++; }   /* no loop: a beat of its own */
        d = lt_eb[(lt_ew - dl) & (LT_EB - 1u)];
        lt_eb[lt_ew & (LT_EB - 1u)] = (int16_t)lt_clamp(lt_bs[i] + d * 11469 / 32768, -32767, 32767);
        lt_ew++;
        /* (twice full scale into the effects at most: over that the knee is flat anyway, and their sums stay small) */
        if (all) o = fx_frame(lt_clamp(lt_bl[i] + d + lt_bk[i], -65534, 65534), line, lt_s8, lt_e8, src, bits);
        else o = fx_frame(lt_clamp(lt_bl[i] + d, -65534, 65534), line, lt_s8, lt_e8, src, bits) + lt_clamp(lt_bk[i], -65534, 65534);
        o = lt_knee(o);
        out[2u * i] += o;
        out[2u * i + 1u] += o;
        if (o < 0) o = -o;
        if ((uint32_t)o > peak) peak = (uint32_t)o;
        lt_s8++;
    }
    for (k = 0; k < 4u; k++) {
        const lt_track *t = &lt_tk[k];
        lt_st_state[k] = t->state; lt_st_len[k] = t->len; lt_st_pos[k] = t->pos; lt_st_n[k] = t->n;
        lt_st_mute[k] = t->mute; lt_st_undo[k] = t->has_undo; lt_st_target[k] = t->target; lt_st_gen[k] = t->gen;
    }
    for (k = 0; k < LT_NPART; k++) lt_st_act[k] = lt_pt[k].active;
    lt_st_run = lt_run; lt_st_M = lt_M; lt_st_beats = lt_beats; lt_st_blen = lt_blen; lt_st_e8 = lt_e8; lt_st_sel = lt_sel;
    lt_st_peak = peak;
    lt_quiet = peak < 16u ? lt_quiet + 1u : 0u;
    lt_st_quiet = lt_quiet;
}
