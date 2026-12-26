/* FMLOOP's player. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Time is counted in ticks of the tempo clock (960 a beat), never in elapsed time, so a loop is a whole number of
 * bars by construction. The clock moves once every 32 samples (0.7 ms); everything that happens to the music happens
 * between two such steps, in the audio interrupt.
 *
 * A press is not acted on the moment the audio interrupt sees it, but a fixed time after it was made (one audio
 * block), so the time from finger to sound is the same for every press instead of depending on where in the block it
 * fell. A recorded note is then stored where the player heard it: the clock's place minus lat_ms. */
#include "fl_seq.h"
#include "db_dice.h"                    /* dicebox (ewlusky/fingerpaint dicebox/, copies checked by dicebox-check.sh): */
#include "db_ear.h"                     /* the dice, the ear that learns a loop, the form that holds and returns */
#include "db_form.h"

void *memset(void *, int, size_t);    /* (the FM-1's firmware has memset and memcpy, and no memmove) */
void *memcpy(void *, const void *, size_t);

static fl_track sec_tr[FL_NSEC][FL_NPART];      /* the loops: four for each section */
fl_seq_t FL = {.tr = sec_tr[0], .bar = FL_BAR};

#define CH 32
/* (FM-1 2.3) FADE: a faded layer's level goes with each note to the engine (fl_eng_lv), from what plays it: the loop's
 * note itself, the chord player, the lead's, a move's job, an echo waiting. Each keeps how much quieter it is (dim, 0
 * as played: a player nothing set is at full level). The VIBE edition is as released: none of it is there */
#ifndef FL_VIBE
#define LV(dim) fl_eng_lv(1.0f - (dim))
#define LVARG(x) , x
static float cur_dim;                    /* the loop's note being fired: how much quieter its layer is */
#else
#define LV(dim) ((void)0)
#define LVARG(x)
#endif
/* The engine sounds a note above 120 as 120 and finds it again by that number when it is let go: a note the keys
 * hold (no gate: only a note_off ends it) is sent as the engine keeps it, so that the key let go stops it. The top
 * keys three octaves up in a key far from C (or a chord's ninth up there) went past 120 and hung on. Such a note is
 * sent an octave lower, not as 120: the same note of the scale and of the chord (the keys lit for a chord's ninth
 * were D while a C sounded) */
#define NOTE_TOP 120
static int top_fold(int n) { while (n > NOTE_TOP) n -= 12; return n; }
static const int8_t HOME_OCT[FL_NPART] = {0, -2, 0, 1};
static const int8_t WI[FL_NKEY] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7, -1, 8, -1, 9, -1, 10, 11, -1, 12, -1, 13, 14, -1, 15};
static const uint8_t WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
/* a black key by its note: what it does to a chord, and how fast it rolls a drum (ticks) */
/* the chord change a key holds: each black key its own (fl_music.c: fl_black_mod), 0 for a white key */
static int black_i(int k)                /* a black key's place from the left, 0..10; -1 a white key */
{
    static const int8_t B[FL_NKEY] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1, -1, 5, -1, 6, -1, 7, -1, -1, 8, -1, 9,
                                      -1, -1, 10, -1};       /* F3 .. G5 */
    return k < 0 || k >= FL_NKEY ? -1 : B[k];
}
static unsigned modbit(int k)
{
    int b = black_i(k);
    return b < 0 ? 0u : fl_black_mod(b);
}
/* A key as played on BASS or LEAD (a frame: its MIDI note, with FLAT in the top bit) to the note that sounds: KEYS
 * IN KEY puts the white keys on the scale, KEYS CHORD on the chord's spelling of it too (fl_chord_alter) */
#define FRAME_FLAT 0x80u
#define WHITE_PCS 0xAB5u                 /* C D E F G A B */
static int is_white(int frame) { return WHITE_PCS >> ((frame & 127) % 12) & 1u; }
static int map_key(int frame)
{
    int f = frame & 127, n = fl_map_note(f, FL.key, FL.scale, FL.in_key);
    if (FL.in_key == 2 && FL.chord_on && is_white(f))
        n = fl_chord_alter(&FL.chord, FL.key, FL.scale, n);
    if (frame & FRAME_FLAT)
        n--;
    return n < 0 ? 0 : n > 127 ? 127 : n;
}
/* the white key s white keys above (below, s < 0) the white key f, FLAT kept */
static int white_step(int frame, int s)
{
    static const int8_t W7[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}, PC7[7] = {0, 2, 4, 5, 7, 9, 11};
    int f = frame & 127, w = f / 12 * 7 + W7[f % 12] + s, n;
    if (w < 0)
        w = 0;
    n = w / 7 * 12 + PC7[w % 7];
    return (n > 127 ? n - 12 : n) | (frame & FRAME_FLAT);
}
/* a chord's changes kept with its note: the first six in flags, the next four in the top of note (the white key is
 * 0..15), the last in the top of vel (0..127). Songs from before 1.5 have none of them set */
static void ev_pack(unsigned mods, uint8_t *note, uint8_t *vel, uint8_t *flags)
{
    *note = (uint8_t)((*note & 15u) | ((mods >> 6) & 15u) << 4);
    *vel = (uint8_t)((*vel & 127u) | ((mods >> 10) & 1u) << 7);
    *flags = (uint8_t)((*flags & (uint8_t)~FL_EV_MODS) | (mods & FL_EV_MODS));
}
static unsigned ev_mods(uint8_t note, uint8_t vel, uint8_t flags)
{
    return (flags & FL_EV_MODS) | (unsigned)(note >> 4) << 6 | (unsigned)(vel >> 7) << 10;
}
static const uint16_t ROLL[12] = {0, 480, 0, 240, 0, 0, 120, 0, 320, 0, 160, 0};

/* ------------------------------------------------------------ the presses --- */
typedef struct {
    uint32_t ms;
    uint8_t kind, id;
    int8_t val;
} fl_in;
enum { IN_KEY, IN_BTN };
#define QN 64u
static fl_in qa[QN];
static volatile uint32_t qa_w, qa_r;
static volatile int32_t turns[FL_NE];   /* clicks not yet taken, written by the main loop */

void fl_seq_key(int key, int down, uint32_t ms)
{
    uint32_t w = qa_w;
    if (key < 0 || key >= FL_NKEY || w - qa_r >= QN)
        return;
    qa[w % QN].ms = ms;
    qa[w % QN].kind = IN_KEY;
    qa[w % QN].id = (uint8_t)key;
    qa[w % QN].val = (int8_t)(down != 0);
    qa_w = w + 1u;
}
void fl_seq_button(int b, int down, uint32_t ms)
{
    uint32_t w = qa_w;
    if (b < 0 || b >= FL_NB || w - qa_r >= QN)
        return;
    qa[w % QN].ms = ms;
    qa[w % QN].kind = IN_BTN;
    qa[w % QN].id = (uint8_t)b;
    qa[w % QN].val = (int8_t)(down != 0);
    qa_w = w + 1u;
}
void fl_seq_turn(int enc, int clicks)
{
    if (enc >= 0 && enc < FL_NE)
        turns[enc] += clicks;
}

/* ------------------------------------------------------------------ state --- */
enum { R_NONE, R_NOTE, R_DRUM, R_CHORD, R_MOD, R_FX, R_ROLL, R_MOVE };
typedef struct {
    uint8_t kind;                       /* 0 nothing to finish, 1 a note of a loop, 2 a note of the memory */
    uint8_t part, note, take;
    uint16_t at;
    uint32_t ring;
    int32_t on;                         /* the tick it began at, as heard */
} fl_ref;
typedef struct {
    uint8_t role, part;
    uint16_t note;                      /* (R_MOD: the chord change, an FL_M_* bit; R_MOVE: the move's bit) */
    uint8_t frame;                      /* R_NOTE: the key as played (FLAT in its top bit) */
    uint8_t extra;                      /* the LEAD's style: a second note it put into the set (a 3RD, a HOP), 0 none */
    uint8_t job;                        /* its moves' job + 1, 0 none */
    fl_ref ref;
} fl_held;
static fl_held held[FL_NKEY];
static uint32_t tap_ms[FL_NKEY];

/* what was played without REC, kept a while: KEEP makes a layer of it */
#define RING_N 128u
typedef struct {
    int32_t tick;
    uint16_t dur;                       /* 0: still held */
    uint8_t note, vel, flags, pad;
} fl_mem;
static fl_mem ring[FL_NPART][RING_N];
static uint32_t ring_w[FL_NPART];


static uint32_t clk_acc, clk_inc;       /* the clock: ticks a step, 16.16 */
static int32_t clk_adj;                 /* while a host leads (fl_seq_follow): a nudge to clk_inc, toward its beat */
static float spt;                       /* samples a tick */
static int32_t free_tick;               /* a clock that never stops, for what must keep time while the song is stopped */
static int32_t lat_ticks;
static uint32_t bdown, bfired, sel_new;
static uint32_t b_ms[FL_NB];
static int8_t chord_key = -1, roll_key = -1;
static uint16_t roll_period, pads;
static uint8_t drum_t[FL_NDRUM];
static int8_t prog_playing = -1;
static uint8_t prog_was;
static uint8_t fill_fig;                /* the fill played last: the next one is another */
static uint8_t sec_lost;                 /* sections given up by "only this one" whose loops are still in their place */
static uint32_t sec_press;              /* part buttons that went down as section buttons (SEQ was held) */
static uint8_t chain_new[FL_CHAIN], chain_new_n;  /* the sections tapped while SEQ is held: a chain being made */
static int32_t chain_bar0;              /* the bar of the section's clock that the chain's place began at */
static uint8_t chain_asked, chain_going;  /* its next place asked for at the coming bar line; a change that is the chain's */
static uint32_t fx_now;                 /* the effects that are on in the engine, a bit each */
static uint32_t fx_stamp[FL_NFXKEY], fx_clock;   /* when each effect key was last pressed: the newest leads */
/* (2.2) NEW (PLAY held, "a new band" below): one that waits for the bar line (its band, -1 none); the band dealt last
 * (-1: the player's own); REC held now brings back the band before it (1) or it again (2), 0 nothing to bring back;
 * PLAY's press started the song (its release stops nothing) */
static int8_t band_wait = -1, band_is = -1;
static uint8_t band_back, play_went;
static void band_apply(int r);

static void say(int m)
{
    FL.msg = (uint8_t)m;
    FL.msg_part = FL.part;
    FL.msg_ms = FL.now_ms;
}
void fl_seq_say(int msg) { say(msg); }
static char *put(char *d, const char *s);
static char *putn(char *d, int v);
static void tempo_apply(void);
void fl_seq_latency(int ms)
{
    FL.lat_ms = (uint8_t)(ms < 0 ? 0 : ms > 40 ? 40 : ms);
    tempo_apply();
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t gate(int32_t ticks)
{
    int32_t g = (int32_t)((float)ticks * spt);
    return g < 64 ? 64 : g;
}
/* is there a k with k * period + off inside [t0, t1)? that k, or -1. Nothing may be negative */
static int32_t crossed(int32_t t0, int32_t t1, int32_t period, int32_t off)
{
    int32_t k = t0 <= off ? 0 : (t0 - off + period - 1) / period;
    return k * period + off < t1 ? k : -1;
}
static void tempo_apply(void)
{
    FL.tempo = (uint16_t)clampi(FL.tempo, 40, 240);
    clk_inc = (uint32_t)((float)FL.tempo * 760.8723f + 0.5f);       /* 960 / 60 * 32 / 44100 * 65536 */
    spt = 2756.25f / (float)FL.tempo;
    lat_ticks = (int32_t)FL.lat_ms * FL.tempo * 16 / 1000;
    fl_eng_tempo((float)FL.tempo);
}
int fl_seq_white(int key) { return key < 0 || key >= FL_NKEY ? -1 : WI[key]; }
/* the longest a loop can be, in bars: sixteen, or as many as fit the sixteen bits a note's place is kept in */
static int maxbars(void)
{
    int m = (int)(65535 / FL.bar);
    return m > FL_MAXBARS ? FL_MAXBARS : m;
}
/* the bars a first take closes after by itself (LOOP on the setup page), 0: when REC is pressed */
static int loop_want(void)
{
    static const uint8_t B[FL_NLOOP] = {0, 1, 2, 4, 8, 16, 0};
    int b = B[FL.loop_len < FL_NLOOP ? FL.loop_len : 0];
    if (FL.loop_len == FL_LOOP_PROG && FL.prog && fl_prog_get(FL.prog)->n)    /* the progression's bars, rounded up */
        b = (int)((fl_prog_ticks(fl_prog_get(FL.prog), FL.meter) + FL.bar - 1) / FL.bar);
    return b > maxbars() ? maxbars() : b;
}
/* the counted beat that begins within `width` ticks before `tick`: 1 for the bar's first, 2 for another, 0 for none */
static int pulse_near(int32_t tick, int32_t width)
{
    const fl_meter *m = fl_meter_get(FL.meter);
    int32_t in = ((tick % FL.bar) + FL.bar) % FL.bar;
    int i;
    for (i = 0; i < m->npulse; i++)
        if (in >= m->pulse[i] * FL_STEP && in < m->pulse[i] * FL_STEP + width)
            return i ? 2 : 1;
    return 0;
}
int fl_seq_pulse(void)
{
    const fl_meter *m = fl_meter_get(FL.meter);
    int32_t in = ((FL.tick % FL.bar) + FL.bar) % FL.bar;
    int i = m->npulse - 1;
    if (!FL.run)
        return -1;
    while (i > 0 && in < m->pulse[i] * FL_STEP)
        i--;
    return i;
}

/* ------------------------------------------------------------ the sections --- */
/* The song has three sections, A, B and C. Each can have its own four loops, its own choice of what plays by itself
 * and of who sleeps, and its own progression; the sounds, the knobs, the levels, the octaves, the tempo, the key and
 * the effect keys belong to the whole song. A section that has nothing of its own yet is the same as the one it was
 * come to from: it plays that one's loops (FL.tr stays where it was), so going there drops nothing. The first thing
 * changed in it (a note recorded, a loop wiped, another beat, another progression, a part put to sleep) makes it its
 * own: the loops are copied, and from then on the two go their own ways. */
static int sec_src(void) { return (int)((FL.tr - &sec_tr[0][0]) / FL_NPART); }
int fl_seq_sec_src(void) { return sec_src(); }
/* something of the section the song is in is about to change. Whoever holds a pointer into FL.tr takes it again */
static void own(void)
{
    fl_track *was = FL.tr;
    int p;
    if (FL.sec_own >> FL.sec & 1u)
        return;
    memcpy(sec_tr[FL.sec], FL.tr, sizeof sec_tr[0]);
    FL.sec_prog[sec_src()] = FL.prog;    /* (the one it was the same as keeps its progression) */
    FL.tr = sec_tr[FL.sec];
    for (p = 0; p < FL_NPART; p++)       /* a recording goes on in the copy: the parts it was taken from are not being
                                            recorded (back there, a first take of nothing grew a lane for 16 bars) */
        was[p].rec = 0;
    FL.sec_own |= (uint8_t)(1u << FL.sec);
    sec_lost &= (uint8_t)~(1u << FL.sec);        /* (what was given up here is written over now) */
}
/* the drums of a section are awake and have something to play: they give the time, and they can play a fill */
static int drums_play(const fl_track *T)
{
    return !T[FL_DRUMS].mute && (T[FL_DRUMS].style || (T[FL_DRUMS].bars && T[FL_DRUMS].takes));
}
/* the metronome: always during a count; then as CLICK on the setup page says. AUTO: for as long as no drums give the
 * time (and to the end of a first loop that REC was let go of early) */
int fl_seq_click_on(void)
{
    if (FL.run == 1)
        return 1;
    if (!FL.run || FL.click == FL_CLICK_OFF)
        return 0;
    return FL.click == FL_CLICK_ON || FL.closing || !drums_play(FL.tr);
}

/* ---------------------------------------------------------------- a loop --- */
static void seek(fl_track *T, int32_t pos)
{
    int lo = 0, hi = T->n;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if ((int32_t)T->ev[mid].at < pos)
            lo = mid + 1;
        else
            hi = mid;
    }
    T->next = (uint16_t)lo;
    T->done = pos;
}
static int ev_insert(fl_track *T, const fl_ev *e)
{
    int lo = 0, hi = T->n;
    if (T->n >= FL_NOTES) {
        if (!T->full)
            say(FL_MSG_FULL);
        T->full = 1;
        return -1;
    }
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (T->ev[mid].at <= e->at)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (hi = T->n; hi > lo; hi--)      /* the later notes one place up, the last first */
        T->ev[hi] = T->ev[hi - 1];
    T->ev[lo] = *e;
    T->n++;
    return lo;
}
static void recount(fl_track *T)
{
    uint8_t seen[32];
    int i, n = 0;
    memset(seen, 0, sizeof seen);
    for (i = 0; i < T->n; i++)
        if (!(T->ev[i].flags & FL_EV_HIDE) && !(seen[T->ev[i].take >> 3] >> (T->ev[i].take & 7) & 1)) {
            seen[T->ev[i].take >> 3] |= (uint8_t)(1u << (T->ev[i].take & 7));
            n++;
        }
    T->takes = (uint8_t)n;
#ifndef FL_VIBE
    memcpy(T->vis, seen, sizeof seen);
#endif
}
#ifndef FL_VIBE
/* ---- fading layers (FM-1 2.3) ----
 * FADE (the setup page, kept with the song): each layer begun while FADE is on (REC going round again, KEEP) pushes
 * every older layer of its loop back a step, as a tape loop's older passes sink under each new one. FADE says how
 * far: 1 a tenth of their level each time, 10 all of it (a new layer takes the old ones' place). Nothing is written
 * over: a layer's level is worked out each time it plays, (1 - FADE / 10) to the power of the newer layers that
 * sound and pushed. So REC held, taking the newest back, brings the older ones up again, bringing it back pushes them
 * down, and FADE OFF brings them all back. A layer added while FADE was OFF pushes nothing. Under -40 dB a layer is
 * gone: it is not played, and one that would still be gone with the newest taken back is let go for good as the
 * next layer begins (the loop's room is for what can be heard) */
#define FADE_GONE 0.01f
static int fade_steps(const fl_track *T, int take)  /* the newer layers that sound and push */
{
    int i = (take + 1) >> 3, n = 0;
    unsigned m = (0xFFu << ((take + 1) & 7)) & 0xFFu;
    for (; i < 32; i++, m = 0xFFu) {
        unsigned x = (unsigned)(T->vis[i] & T->fb[i]) & m;
        while (x) {
            x &= x - 1u;
            n++;
        }
    }
    return n;
}
static float fade_keep(void) { return (float)(FL_FADE_MAX - FL.fade) * (1.0f / FL_FADE_MAX); }
static float fade_level(const fl_track *T, int take)
{
    float f = fade_keep(), l = 1.0f;
    int s = FL.fade ? fade_steps(T, take) : 0;
    while (s-- > 0 && l >= FADE_GONE)
        l *= f;
    return l;
}
/* a new layer begins: the layers that are gone, and would be with it taken back, are let go */
static void fade_let_go(fl_track *T)
{
    uint8_t gone[32];
    float f = fade_keep(), l = 1.0f;
    int t, i, k = 0, any = 0;
    if (!FL.fade)
        return;
    memset(gone, 0, sizeof gone);
    for (t = 255; t >= 1; t--) {         /* the newest first: each that sounds and pushed takes the older a step down */
        if (l < FADE_GONE) {
            gone[t >> 3] |= (uint8_t)(1u << (t & 7));
            any = 1;
        }
        if ((T->vis[t >> 3] & T->fb[t >> 3]) >> (t & 7) & 1u)
            l *= f;
    }
    if (!any)
        return;
    any = 0;
    for (i = 0; i < T->n; i++) {
        const fl_ev *e = &T->ev[i];
        if (!(e->flags & FL_EV_HIDE) && (gone[e->take >> 3] >> (e->take & 7) & 1u)) {
            any = 1;
            continue;
        }
        T->ev[k++] = *e;
    }
    if (!any)
        return;
    T->n = (uint16_t)k;
    T->full = 0;
    if (T->done >= 0)                    /* (the playhead finds its place again: what it passed stays passed) */
        seek(T, T->done);
    recount(T);
}
/* for the picture: each take of a part's loop, 0 as played, 1 a step or more back, 2 far back (a quarter of its
 * level or less), 3 gone. 0 when nothing is back */
int fl_seq_fade_shade(int part, uint8_t *shade)
{
    const fl_track *T = &FL.tr[part & 3];
    float f = fade_keep(), l = 1.0f;
    int t, any = 0;
    memset(shade, 0, 256);
    if (!FL.fade)
        return 0;
    for (t = 255; t >= 0; t--) {
        if (l < 1.0f) {
            shade[t] = (uint8_t)(l < FADE_GONE ? 3 : l <= 0.25f ? 2 : 1);
            any = 1;
        }
        if ((T->vis[t >> 3] & T->fb[t >> 3]) >> (t & 7) & 1u)
            l *= f;
    }
    return any;
}
#endif
/* what was taken back is let go for good */
static void purge(fl_track *T)
{
    int i, k = 0;
    for (i = 0; i < T->n; i++)
        if (!(T->ev[i].flags & FL_EV_HIDE))
            T->ev[k++] = T->ev[i];
    T->n = (uint16_t)k;
    T->full = 0;
    T->done = -1;
}
#ifndef FL_VIBE
/* (FM-1 2.3) the numbers run out: the layers numbered again from 1, in their order, each keeping whether it pushes.
 * 0 when that frees nothing (as many layers as numbers): then they become one, as before */
static int take_renumber(fl_track *T)
{
    static uint8_t map[256], fb[32];     /* (static: off the stack of whatever plays the note that begins a layer) */
    int i, t, k = 0;
    memset(map, 0, sizeof map);
    for (i = 0; i < T->n; i++)
        map[T->ev[i].take] = 1;
    memset(fb, 0, sizeof fb);
    for (t = 0; t < 256; t++)
        if (map[t]) {
            map[t] = (uint8_t)++k;
            if (T->fb[t >> 3] >> (t & 7) & 1u)
                fb[k >> 3] |= (uint8_t)(1u << (k & 7));
        }
    if (k >= 240)
        return 0;
    for (i = 0; i < T->n; i++)
        T->ev[i].take = map[T->ev[i].take];
    memcpy(T->fb, fb, sizeof fb);
    T->take = (uint8_t)k;
    recount(T);
    return 1;
}
#endif
static void take_begin(fl_track *T)
{
    int i;
#ifndef FL_VIBE
    int head = T->undo == 4 && FL.erase && T == &FL.tr[FL.erase - 1];  /* (2.3: played while the erase head is down, a
                                            looper's REPLACE: what the head took can still come back after it lifts) */
    if (T->undo >= 2 && !head)
        purge(T);
#else
    if (T->undo >= 2)
        purge(T);
#endif
#ifndef FL_VIBE
    fade_let_go(T);                      /* (the stack as it is, which REC held would come back to) */
    if (T->take >= 250 && take_renumber(T))
        ;
    else
#endif
    if (T->take >= 250) {                /* the numbers run out: the old layers become one */
        for (i = 0; i < T->n; i++)
            T->ev[i].take = 1;
        T->take = 1;
#ifndef FL_VIBE
        memset(T->fb, 0, sizeof T->fb);
#endif
    }
    T->take++;
#ifndef FL_VIBE
    if (FL.fade)                         /* FADE on: this layer pushes the older ones back */
        T->fb[T->take >> 3] |= (uint8_t)(1u << (T->take & 7));
    else
        T->fb[T->take >> 3] &= (uint8_t)~(1u << (T->take & 7));
#endif
    T->fresh = 0;
    T->undo = 1;
#ifndef FL_VIBE
    if (head)                            /* (REC held: what the head took first, then this layer) */
        T->undo = 4;
#endif
    band_back = 0;                       /* (REC held takes this layer back now, not a band) */
}
/* a first take becomes a loop: its length is the nearest whole number of bars to what was played, and its notes are
 * turned so that the loop's bar one falls on a bar one of the song. Returns 1 when REC was let go before the last
 * bar was over: the recording then runs on until the loop comes round.
 * plays_on: the song plays on here (REC, another part chosen, the longest loop reached). A loop closed a moment after
 * its line (REC acts when it is let go: tapped on the "one", that is a tenth of a second later) has already begun its
 * second pass, and the playhead was past its first notes when it became a loop: they are played now, a little late,
 * not left out (the downbeat of every loop closed on the beat was silent the first time round) */
static void fire(int part, fl_ev *e);
#define CATCH_MS 250                     /* how late a note may still come: later than that, it waits for the next pass */
static int close_take(fl_track *T, int32_t now, int may_go_on, int plays_on)
{
    int32_t span = now - T->origin, len, rot, end, late;
    int i, j, bars, any = 0;
    for (i = 0; i < T->n; i++)
        any |= !(T->ev[i].flags & FL_EV_HIDE);
    if (T->rec != 2 || T->bars || !any) {
        T->rec = 0;
        return 0;
    }
    bars = (int)((span + FL.bar / 2) / FL.bar);
    bars = clampi(bars, 1, maxbars());
    len = bars * FL.bar;
    late = (FL.tick > now ? FL.tick : now) - T->origin - len;     /* how far the playhead is into the second pass */
    if (plays_on && late > 0 && late <= CATCH_MS * FL.tempo * 16 / 1000)
        for (i = 0; i < T->n; i++)
            if (T->ev[i].at < late)      /* (a note played after the line lies at len or more: it was heard then) */
                fire((int)(T - FL.tr), &T->ev[i]);
    rot = ((T->origin % len) + len) % len;
    for (i = 0; i < T->n; i++)
        T->ev[i].at = (uint16_t)(((int32_t)T->ev[i].at + rot) % len);
    for (i = 1; i < T->n; i++) {         /* in order again */
        fl_ev v = T->ev[i];
        for (j = i; j > 0 && T->ev[j - 1].at > v.at; j--)
            T->ev[j] = T->ev[j - 1];
        T->ev[j] = v;
    }
    for (i = 0; i < FL_NKEY; i++)        /* notes still held know their new place */
        if (held[i].role && held[i].ref.kind == 1 && &FL.tr[held[i].ref.part] == T)
            held[i].ref.at = (uint16_t)(((int32_t)held[i].ref.at + rot) % len);
    end = T->origin + len;
    T->bars = (uint8_t)bars;
    T->origin = 0;
    T->done = -1;
    recount(T);
    say(FL_MSG_LOOP);
    if (may_go_on && span < len && FL.tick < end) {      /* (the clock too, not only the ear: it runs a little ahead) */
        T->rec = 3;
        return 1;
    }
    T->rec = 0;
    return 0;
}

/* ------------------------------------------------------------- INTENSITY --- */
/* One control builds the band up from the kick alone and takes it down again while it plays, as SFX FORGE's layers
 * do: 0 the kick; 1 the snare, clap and rim with it; 2 the hats and the shaker; 3 the bass on the beat; 4 all of the
 * bass; 5 the chords; 6 the lead; 7 (FL_INTEN_MAX) all of it: the toms, the open hat, the crash, the percussion and the
 * soft hits too. It thins what the loops and the band play, never what the hands play, a fill asked for or a roll; a
 * chord not heard still leads the bass and the lead, as a muted part's does. A performance control, as the TAPE is:
 * not kept with the song, and ALL when the machine starts, so the song sounds as it did before there was one. The
 * VIBE FM edition's since 2.6.0 (SHIFT + B, a pedal, the stage, the DAW); the FM-1's since 2.1 (SELECT turned with
 * SEQ held, a pedal's CC 11) */
static uint8_t inten = FL_INTEN_MAX;
static const uint8_t DRUM_LAYER[FL_NDRUM] = {0, 0, 1, 1, 1, 2, 7, 2, 7, 7, 7, 7, 7, 7, 7, 7};    /* by the kits' slots:
                                         KICK BOOM SNARE CLAP RIM HAT OPEN-HAT SHAKER, the three toms, CRASH, the rest */
static int on_beat(int32_t at)           /* at (ticks from a bar line) rounds to a sixteenth that begins a beat */
{
    int32_t s = (at % FL.bar + FL_STEP / 2) / FL_STEP * FL_STEP;
    return s >= FL.bar || s % FL_PPQ == 0;
}
static int inten_hears(int part, int32_t at)   /* a note of the part at `at` (-1: does it hear any) */
{
    if (part == FL_BASS)
        return inten >= 4 || (inten == 3 && (at < 0 || on_beat(at)));
    return part == FL_CHORDS ? inten >= 5 : part == FL_LEAD ? inten >= 6 : 1;
}
static void drum_hit(int d, float vel);
static void band_hit(int d, float vel)   /* a drum the loop or the band plays */
{
    if (inten >= FL_INTEN_MAX || (vel >= 0.5f && inten >= DRUM_LAYER[d & 15]))
        drum_hit(d, vel);
}
#define BAND_HIT(d, vel) band_hit(d, vel)
#define MUTED(tr, part, at) ((tr).mute || !inten_hears(part, at))

/* ------------------------------------------------------------- the chords --- */
/* The chords and the lead play in their part's style (fl_music.h: the styles). A player plays one set of notes in a
 * style: the chord of the keys, of the loop or of the progression (one player each), or what the lead plays. BLOCK
 * holds the chord. STRUM and STAB strike a rhythm of strokes, each a sweep across the notes from the bass up (or,
 * coming up, across the top half) at STROKE's pace; a stroke's notes ring until they are struck again, damped, or the
 * chord ends. PICK, ARP and CHIP play an arpeggio. Strokes and notes keep to the song's grid while it runs (its own
 * from the first stroke while it stops), so a chord that comes on the beat is struck on it, and one that comes late
 * is caught. DICE varies them as IMPROVISE varies a loop: a variation each two bars, by the DICE page's ROLL, HOLD
 * and RETURN, worked out from where it is asked (dicebox), so the song plays the same every time. */
#define SET_MAX 8
typedef struct {
    uint8_t on, n, style, vel;
    uint8_t part, src, chords;          /* the engine's part and player; the CHORDS' styles (1) or the LEAD's (0) */
    uint8_t eng;                        /* FL_SE_*: who plays the style */
    uint8_t notes[SET_MAX];             /* low to high */
    uint16_t down;                      /* notes held until they are struck again or let go, a bit each */
    int32_t age, left;                  /* ticks since it began; ticks until it ends (below 0: until told) */
    int32_t g;                          /* where it is on the grid: the song's place while the song runs, else its own */
    int32_t next;                       /* RHYTHM: the last sixteenth struck; ARP: the tick the next note is due */
    int32_t rt_at;                      /* ARP: a second hit in the step (DICE's ratchet, BUILD) due then, -1 none */
    int32_t rt_len;
    uint8_t rt_note;
    int8_t last;                        /* ARP: the place in its notes of the note it played last (WALK, DICE), -1 none */
    int8_t leap;                        /* DICE: the last move was a leap up (1) or down (-1): a step back answers it */
    uint32_t ai;                        /* ARP: notes played since it began */
    uint32_t si;                        /* ARP at a CHIP rate: steps since it began */
    int32_t lr;                         /* ARP: the rate it played at last */
    int32_t sk_at;                      /* a stroke on its way: the tick its first string sounds */
    int32_t sk_gap;                     /* ticks string to string */
    uint8_t sk_n, sk_i, sk_kind;
    uint8_t sk_str[SET_MAX];            /* its strings in the order the hand meets them */
    float sk_vel;
    int16_t chip;                       /* CHIP: the note its one voice holds, -1 none */
    float chip_acc;                     /* samples since it last changed */
#ifndef FL_VIBE
    float dim;                          /* (FM-1 2.3) FADE: the loop's chord or notes it plays, how much quieter */
#endif
} fl_cplay;
static fl_cplay cp[3];                  /* the chords: the keys, the loop, the progression */
static fl_cplay lp;                     /* the lead (the engine's player 3) */
static uint8_t lk[SET_MAX], lk_n;       /* the lead's keys held while its style plays them (or latched) */
static uint8_t lk_fr[SET_MAX];          /* each one's key as played (KEYS = CHORD: it follows the chord); 0: a note a
                                           move put in */
static uint32_t lk_keys;                /* the keys down that are in it, a bit each */
static struct {
    uint8_t note, vel;
    int32_t end;
#ifndef FL_VIBE
    float dim;
#endif
} ll[SET_MAX];                          /* the lead loop's notes that sound now, while its style plays them */
static uint8_t ll_n;

static fl_ucopy *ucopy(int chords, int style)  /* a user arp as the song keeps it; 0: one of the machine's styles */
{
    return style >= FL_USTYLE && style < FL_USTYLE + FL_NUSER ? &FL.ust[chords != 0][style - FL_USTYLE] : 0;
}
static int base_style(int chords, int style)
{
    const fl_ucopy *u = ucopy(chords, style);
    return u ? u->base : style;
}
static int seng(int chords, int style) { return fl_style_engine(chords, base_style(chords, style)); }
static uint8_t *sval(int chords, int style)
{
    fl_ucopy *u = ucopy(chords, style);
    return u ? u->v : FL.sval[chords != 0][style >= 0 && style < FL_NSTYLE_MAX ? style : 0];
}
static int ucopy_ok(int chords, const fl_ucopy *u)     /* (one a song has kept: a style that plays by itself) */
{
    return u->base && fl_style_engine(chords, u->base) != FL_SE_NONE;
}
static void ucopy_clear(fl_ucopy *u)    /* none: no style, its rows as they come, a figure with nothing moved */
{
    int s;
    memset(u, 0, sizeof *u);
    fl_row_home(FL_ROW_FEEL, u->row[0]);
    fl_row_home(FL_ROW_ECHO, u->row[1]);
    for (s = 0; s < 16; s++)
        u->from[s] = (uint8_t)s;
}
static void mu_home(int ch, int style);
static void sval_home(void)             /* (and the FEEL and ECHO rows, the song's kept arps, and MUTATE's drift) */
{
    int c, s;
    for (c = 0; c < 2; c++) {
        for (s = 0; s < FL_NSTYLE_MAX; s++)
            fl_style_home(c, s, FL.sval[c][s]);
        fl_row_home(FL_ROW_FEEL, FL.arow[c][0]);
        fl_row_home(FL_ROW_ECHO, FL.arow[c][1]);
        for (s = 0; s < FL_NUSER; s++)
            ucopy_clear(&FL.ust[c][s]);
        mu_home(c, 0);                   /* (a style that plays brings its own figure) */
    }
}
static const uint8_t IMP_HOLD[3] = {1, 2, 4};
static const uint8_t IMP_RET[4] = {2, 4, 8, 0};         /* (0: the loop as played never comes back by itself) */
static uint32_t sty_lane(const fl_cplay *c) { return dice_lane(FL.dice, 0x53545931u + c->part); }
static uint32_t sty_var(uint32_t lane, int32_t bar)    /* the variation the two bars that hold `bar` play */
{
    return form_var(lane, form_block((uint32_t)(bar < 0 ? 0 : bar) / 2u, IMP_HOLD[FL.hold % 3]), IMP_RET[FL.ret & 3],
                    16384u, 4u);
}
static int32_t ms_ticks(float ms) { return (int32_t)(ms * ((float)FL_SR / 1000.0f) / spt); }
static void sp_damp(fl_cplay *c)        /* the notes a stroke left ringing stop */
{
    int i;
    for (i = 0; i < c->n; i++)
        if (c->down >> i & 1u)
            fl_eng_note_off(c->part, c->notes[i], c->src);
    c->down = 0;
}
static void sp_end(fl_cplay *c)
{
    if (!c->on)
        return;
    fl_eng_release(c->part, c->src);     /* (all the player sounds: held notes, an arpeggio's, the chip's voice) */
    c->on = 0;
    c->down = 0;
    c->sk_n = 0;
    c->chip = -1;
    c->rt_at = -1;
}
static void chord_end(int src) { sp_end(&cp[src]); }
static int arp_like(const fl_cplay *c) { return FL_SE_ARPLIKE(c->eng); }

/* ---- strokes ---- */
static char rhy_at(const fl_cplay *c, int32_t s)        /* the stroke on sixteenth s of the grid, as DICE has it */
{
    const fl_meter *mt = fl_meter_get(FL.meter);
    const uint8_t *v = sval(c->chords, c->style);
    int32_t bar = s / mt->steps;
    int sb = (int)(s % mt->steps);
    char ch = fl_rhythm_get(v[FL_SK_RHYTHM])->steps[mt->map[sb]];
    uint32_t a = v[FL_SK_DICE], lane, var, b;
    if (!a)
        return ch;
    lane = sty_lane(c);
    var = sty_var(lane, bar);
    if (!var)
        return ch;
    b = (uint32_t)((bar & 1) * 32 + sb) * 4u;
    if (ch == '.') {                     /* a stroke that was not there: a chuck down, a light one up */
        if (dice_hit(lane, var, b, a * 1966u))
            return sb & 1 ? 'u' : 'x';
    } else if (ch != '-') {
        if (sb && dice_hit(lane, var, b + 1u, a * 3277u))
            return '.';                  /* left out (never the bar's first) */
        if (dice_hit(lane, var, b + 2u, a * 2621u))     /* hit harder, or lighter */
            return ch == 'D' ? 'd' : ch == 'd' ? 'D' : ch == 'U' ? 'u' : ch == 'u' ? 'U' : ch;
    }
    return ch;
}
/* when the stroke of sixteenth s falls: FEEL's swing, lateness and stray (never as far as half a sixteenth) */
static int32_t rhy_time(const fl_cplay *c, int32_t s)
{
    const fl_feel *f = fl_feel_get(sval(c->chords, c->style)[FL_SK_FEEL]);
    int32_t t = s * FL_STEP, x = t % FL_PPQ, w, off;
    if (x <= FL_PPQ / 2)                 /* the beat bent so that its second eighth falls where SWING says */
        w = (int32_t)(((uint32_t)x * 2u * f->swing) >> 16);
    else
        w = (int32_t)((uint32_t)FL_PPQ * f->swing >> 16) + (int32_t)(((uint32_t)(x - FL_PPQ / 2) * 2u * (65536u - f->swing)) >> 16);
    off = w - x + ms_ticks((float)f->late);
    if (f->stray) {
        uint32_t r = dice_u16(dice_lane(FL.dice, 0x48554Du + c->part), 0, (uint32_t)s);
        off += ms_ticks((float)f->stray * ((float)r * (2.0f / 65535.0f) - 1.0f));
    }
    off = clampi((int)off, -(FL_STEP / 2 - 1), FL_STEP / 2 - 1);
    return t + off;
}
static void sk_run(fl_cplay *c, int32_t g1)             /* the strings of the stroke on its way that are due */
{
    while (c->sk_i < c->sk_n && c->sk_at + (int32_t)c->sk_i * c->sk_gap < g1) {
        int i = c->sk_str[c->sk_i++];
        LV(c->dim);
        if (c->sk_kind == 'x')           /* muted: a short dull tick */
            fl_eng_note_on(c->part, c->notes[i], c->sk_vel, c->src, FL_SR * 3 / 100);
        else {
            fl_eng_note_on(c->part, c->notes[i], c->sk_vel, c->src, 0);
            c->down |= (uint16_t)(1u << i);
        }
    }
}
/* how long before its time a stroke sets off: half its sweep, when FEEL centres strokes on the beat */
static int32_t sk_gap(const fl_cplay *c, char kind)
{
    int32_t gap = ms_ticks((float)sval(c->chords, c->style)[FL_SK_STROKE] * 2.25f);     /* (4: 9 ms a string) */
    return kind == 'U' || kind == 'u' ? gap * 7 / 10 : kind == 'x' ? gap / 2 : gap;
}
static int sk_strings(const fl_cplay *c, char kind) { return kind == 'U' || kind == 'u' ? (c->n + 1) / 2 : c->n; }
static int32_t sk_lead(const fl_cplay *c, char kind)
{
    if (kind == '.' || kind == '-' || !fl_feel_get(sval(c->chords, c->style)[FL_SK_FEEL])->centre)
        return 0;
    return (sk_strings(c, kind) - 1) * sk_gap(c, kind) / 2;
}
/* a stroke of kind D d U u x - that begins on the grid at `at` (centred: its middle string there, as FEEL says) */
static void sk_stroke(fl_cplay *c, char kind, int32_t at, int centre)
{
    const uint8_t *v = sval(c->chords, c->style);
    const fl_feel *f = fl_feel_get(v[FL_SK_FEEL]);
    int n = c->n, m = sk_strings(c, kind), i;
    float vel = (float)c->vel * (1.0f / 127.0f) * (float)f->force * (1.0f / 255.0f);
    int32_t gap = sk_gap(c, kind);
    c->sk_i = c->sk_n;                   /* (one on its way is finished at once) */
    sk_run(c, 0x3FFFFFFF);
    if (kind == '-' || kind == 'x')      /* the hand lands on the strings */
        sp_damp(c);
    if (kind == '-' || n <= 0)
        return;
    if (kind == 'U' || kind == 'u') {    /* up: the top half, from the top, a little quicker */
        for (i = 0; i < m; i++)
            c->sk_str[i] = (uint8_t)(n - 1 - i);
        vel *= kind == 'U' ? 0.72f : 0.48f;
    } else {
        for (i = 0; i < m; i++)
            c->sk_str[i] = (uint8_t)i;
        if (kind == 'x')
            vel *= 0.3f;
        else if (kind == 'd')
            vel *= 0.62f;
    }
    if (centre)
        at -= sk_lead(c, (char)kind);
    c->sk_at = at;
    c->sk_gap = gap;
    c->sk_n = (uint8_t)m;
    c->sk_i = 0;
    c->sk_kind = (uint8_t)kind;
    c->sk_vel = vel;
}
static void rhythm_start(fl_cplay *c)
{
    const fl_rhythm *r = fl_rhythm_get(sval(c->chords, c->style)[FL_SK_RHYTHM]);
    int32_t s, into;
    char ch;
    if (FL.run != 2) {                   /* its own clock: from the rhythm's first stroke, now */
        for (s = 0; s < 15 && (r->steps[s] == '.' || r->steps[s] == '-'); s++)
            ;
        c->g = s * FL_STEP;
    }
    s = c->g / FL_STEP;
    into = c->g - s * FL_STEP;
    c->next = s;
    ch = rhy_at(c, s);
    if (into <= FL_STEP / 2 && ch != '.' && ch != '-')      /* on its stroke, or a little late for it: struck now */
        sk_stroke(c, ch, c->g, 0);
    else if (r->steps[0] != '.' && rhy_at(c, s + 1) == '.' && rhy_at(c, s + 2) == '.')
        sk_stroke(c, 'd', c->g, 0);         /* a rhythm on the one: a new chord is heard at once, not a beat later */
    sk_run(c, c->g + 1);
}
static void rhythm_run(fl_cplay *c, int32_t g0, int32_t g1, int jumped)
{
    if (jumped || c->next < g0 / FL_STEP - 2) {
        c->sk_n = 0;
        c->next = (g0 + FL_STEP - 1) / FL_STEP - 1;
    }
    sk_run(c, g1);
    for (;;) {
        int32_t s = c->next + 1, t;
        char ch = rhy_at(c, s);
        t = ch == '.' ? s * FL_STEP : rhy_time(c, s);
        if (t - sk_lead(c, ch) >= g1)    /* (a centred stroke sets off before its time) */
            break;
        c->next = s;
        if (ch != '.') {
            sk_stroke(c, ch, t, 1);
            sk_run(c, g1);
        }
    }
}

/* ---- the arpeggio ---- */
/* ARP, SHAPES, EUCLID and PATTERN share the arpeggio's clock: a note on each step of RATE (a bar line begins the grid
 * again), its GATE, SWING, ACCENT, MUTATE (the part's FEEL row) and its echo voice (the ECHO row). A drum fill plays
 * them twice as fast to the bar line, so that one tap builds the whole band into what comes next */
static uint8_t *arow(int chords, int style, int row)   /* the FEEL or ECHO row a style plays: a kept arp's own, else
                                                            the one the part's styles share */
{
    fl_ucopy *u = ucopy(chords, style);
    return u ? u->row[row == FL_ROW_ECHO] : FL.arow[chords != 0][row == FL_ROW_ECHO];
}
const uint8_t *fl_seq_row_vals(int part, int row)
{
    return arow(part == FL_CHORDS, part == FL_CHORDS || part == FL_LEAD ? FL.tr[part].style : 0, row);
}
static int32_t arp_r(const fl_cplay *c)
{
    int32_t r = fl_rate_ticks(fl_style_rate(c->eng, sval(c->chords, c->style)));
    if (r >= FL_STEP / 2 && FL.fill && FL.run == 2)
        r /= 2;
    return r;
}
static int32_t arp_pt(int32_t t, int32_t r, int after)  /* the grid point at or before t; or the one after it */
{
    int32_t bs = t / FL.bar * FL.bar, p = bs + (t - bs) / r * r;
    if (!after)
        return p;
    p += r;
    return p < bs + FL.bar ? p : bs + FL.bar;           /* (a bar line begins the grid again) */
}
static int32_t arp_step(int32_t at, int32_t r)           /* the step of the grid at `at`, counted from the song's top */
{
    int32_t bar, spb = (FL.bar + r - 1) / r;
    if (at < 0)
        at = 0;
    bar = at / FL.bar;
    return bar * spb + (at - bar * FL.bar) / r;
}
/* when the step at grid point p sounds: SWING puts every second step of the bar late, up to a third of a step */
static int32_t arp_due(const fl_cplay *c, int32_t p, int32_t r)
{
    int sw = arow(c->chords, c->style, FL_ROW_FEEL)[FL_AF_SWING];
    int32_t bs = p / FL.bar * FL.bar;
    if (!sw || r <= 0 || !(((p - bs) / r) & 1))
        return p;
    return p + r * sw / 30;
}

/* the echo voice (the ECHO row): each note again DELAY steps later, LEVEL as loud (and that again, REPEATS times), at
 * the same pitch, the next note up, or an octave away: the NES's second pulse a few frames behind the first. The
 * repeats keep to a clock of their own, so they ring on past a chord change */
#define EQ_N 32
static struct {
    int32_t due, gate;
    float vel;
    uint8_t part, src, note;
#ifndef FL_VIBE
    float dim;
#endif
} eq[EQ_N];
static uint8_t eq_n;
static int32_t ft0;                     /* the never-stopping clock at the start of the block the players play */
static int32_t pl_g0;                   /* where the player that plays now was at the start of it */
static void eq_add(int32_t due, int32_t gt, float vel, int part, int src, int note
#ifndef FL_VIBE
                   , float dim
#endif
                   )
{
    if (eq_n == EQ_N)
        return;
#ifndef FL_VIBE
    eq[eq_n].dim = dim;
#endif
    eq[eq_n].due = due;
    eq[eq_n].gate = gt;
    eq[eq_n].vel = vel;
    eq[eq_n].part = (uint8_t)part;
    eq[eq_n].src = (uint8_t)src;
    eq[eq_n].note = (uint8_t)note;
    eq_n++;
}
static void echo_push(const fl_cplay *c, int note, int next, float vel, int32_t len, int32_t at, int32_t r)
{
    const uint8_t *e = arow(c->chords, c->style, FL_ROW_ECHO);
    float d = fl_echo_steps(e[FL_AE_DELAY]), lv = 0.04f + 0.1f * (float)e[FL_AE_LEVEL];
    int k, n = e[FL_AE_REPEATS] + 1;
    if (lv > 1.0f)                       /* (LEVEL at the top: as loud as the note, no louder) */
        lv = 1.0f;
    if (d <= 0.0f || r <= 0)
        return;
    note += e[FL_AE_PITCH] == 1 ? next - note : e[FL_AE_PITCH] == 2 ? 12 : e[FL_AE_PITCH] == 3 ? -12 : 0;
    while (note > 108)
        note -= 12;
    for (k = 1; k <= n; k++) {
        vel *= lv;
        if (vel < 0.03f || eq_n == EQ_N)
            break;
        eq_add((ft0 + (at - pl_g0) + (int32_t)(d * (float)r * (float)k)) & 0x3FFFFFFF, gate(len), vel, c->part,
               c->part == FL_LEAD ? 2 : c->src, note LVARG(c->dim));    /* (the lead's own glide stays its own) */
    }
}
static void echo_run(int32_t now)
{
    int i;
    for (i = 0; i < eq_n; i++)
        if (((now - eq[i].due) & 0x3FFFFFFF) < 0x20000000) {   /* (due: at or before now, on a clock that wraps) */
            if (!FL.tr[eq[i].part].mute) {
                LV(eq[i].dim);
                fl_eng_note_on(eq[i].part, eq[i].note, eq[i].vel, eq[i].src, eq[i].gate);
            }
            eq[i--] = eq[--eq_n];
        }
}

/* The moves (KEYS = CHORD), each note that has some a job of its own on the never-stopping clock: GRACE starts it on
 * the scale's note under it for 35 ms, SLIDE from the part's last note a half step each 15 ms (an NES pitch table
 * stepped by hand), FALL lets it go a half step down each 25 ms, five times. The figures alternate it with a second
 * note: HOP with its octave each eighth, TRILL with the scale's note above it each 32nd (legato, one voice), PEDAL with
 * the key's note under it each sixteenth (Mega Man's bass). 3RD, 6TH and OCTAVE sound a second note with it (the
 * scale's third or sixth above, as the chord spells it), ECHO three repeats a dotted eighth apart, each 0.64 as loud
 * (the NES's echo voice: the median of 35 tracks). A note without moves never makes a job */
#define MV_N 8
enum { MV_IN, MV_BODY, MV_FALL };
typedef struct {
    int32_t t0, end, nx;                /* free_tick it began at; ticks it lasts (0: until its key comes up); its next change */
    float vel;
    uint8_t on, part, src, hsrc, key;   /* key: the key that holds it + 1, 0 a loop's note */
    uint8_t frame, p, cur, alt, harm, touch, fig, stage, k;
#ifndef FL_VIBE
    float dim;                          /* (FM-1 2.3) a loop's note of a faded layer: how much quieter */
#endif
} mv_job;
static mv_job mv[MV_N];
static int16_t last_note[FL_NPART];     /* each part's last note (SLIDE comes from it), -1 none */
static int32_t ms_t(int ms)             /* milliseconds in ticks, at the tempo */
{
    int32_t t = (int32_t)ms * FL.tempo * 16 / 1000;
    return t < 1 ? 1 : t;
}
static const int16_t MV_PER[4] = {0, 480, 120, 240};    /* (none) HOP TRILL PEDAL */
static int harm_note(int frame, int h)  /* 1 3RD, 2 6TH, 3 OCTAVE above the key's note (a third, a sixth: the scale's) */
{
    int p = map_key(frame);
    if (h == 3)
        return top_fold(p + 12);
    return top_fold(map_key(white_step(frame & 127, h == 1 ? 2 : 5)));  /* (FLAT or not: the scale's) */
}
static int step_note(int frame, int s)  /* the scale's next note above (s 1) or under (s -1), another than the key's */
{
    int p = map_key(frame), i, n = p;
    for (i = 1; i < 4 && n == p; i++)
        n = map_key(white_step(frame & 127, s * i));
    return n == p ? p + s : n;
}
static void mv_end(mv_job *j)           /* it stops now */
{
    if (!j->on)
        return;
    fl_eng_note_off(j->part, j->cur, j->src);
    if (j->harm)
        fl_eng_note_off(j->part, j->harm, j->hsrc);
    j->on = 0;
}
static void mv_cut(int part, int src)   /* a new bass note from the same player: the bass plays one at a time */
{
    int i;
    if (part != FL_BASS)
        return;
    for (i = 0; i < MV_N; i++)
        if (mv[i].on && mv[i].part == part && mv[i].src == src)
            mv_end(&mv[i]);
}
static void mv_body(mv_job *j, int32_t el)
{
    j->stage = MV_BODY;
    j->nx = j->fig ? el + MV_PER[j->fig] : 0x3FFFFFFF;
}
static int mv_start(int part, int frame, unsigned fl, int vel8, int src, int key, int32_t len)
{
    mv_job *j = 0;
    int i, start, p = top_fold(map_key(frame)), hm = (int)(fl & 3u);
    float v = (float)(vel8 & 127) * (1.0f / 127.0f);
    mv_cut(part, src);
    for (i = 0; i < MV_N && !j; i++)
        if (!mv[i].on)
            j = &mv[i];
    if (!j) {                            /* (all busy: the oldest gives way) */
        j = &mv[0];
        for (i = 1; i < MV_N; i++)
            if (((mv[i].t0 - j->t0) & 0x3FFFFFFF) >= 0x20000000)
                j = &mv[i];
        mv_end(j);
    }
    memset(j, 0, sizeof *j);
    j->on = 1;
    j->part = (uint8_t)part;
    j->src = (uint8_t)src;
    j->hsrc = (uint8_t)(part == FL_BASS ? 3 : src);
    j->key = (uint8_t)key;
    j->t0 = free_tick;
    j->end = len;
    j->vel = v;
#ifndef FL_VIBE
    j->dim = key ? 0.0f : cur_dim;       /* (a key's note: as played) */
#endif
    j->frame = (uint8_t)frame;
    j->p = (uint8_t)p;
    j->touch = (uint8_t)(fl >> 2 & 3u);
    j->fig = (uint8_t)(fl >> 4 & 3u);
    j->alt = (uint8_t)(j->fig == 1 ? top_fold(p + 12) : j->fig == 2 ? top_fold(step_note(frame, 1)) :
                       j->fig == 3 ? clampi(p - 1 - (p - 1 - FL.key + 120) % 12, 0, NOTE_TOP) : 0);
    start = p;
    if (j->touch == 1)                   /* GRACE */
        start = step_note(frame, -1);
    else if (j->touch == 2 && last_note[part] >= 0 && last_note[part] != p)     /* SLIDE */
        start = clampi(last_note[part], p - 12, p + 12);
    start = clampi(start, 0, NOTE_TOP);
    j->cur = (uint8_t)start;
    LV(j->dim);
    fl_eng_note_on(part, start, v, src, 0);
    if (hm) {
        j->harm = (uint8_t)harm_note(frame, hm);
        LV(j->dim);
        fl_eng_note_on(part, j->harm, v * 0.7f, j->hsrc, 0);
    }
    if (vel8 & 0x80)                     /* ECHO */
        for (i = 1; i <= 3; i++)
            eq_add((free_tick + 720 * i) & 0x3FFFFFFF, gate(len && len < 360 ? len : 360), v * (i == 1 ? 0.64f : i == 2 ? 0.41f : 0.26f),
                   part, part == FL_BASS ? 3 : 2, p LVARG(j->dim));
    last_note[part] = (int16_t)p;
    if (start != p)
        j->nx = ms_t(j->touch == 1 ? 35 : 15);
    else
        mv_body(j, 0);
    return (int)(j - mv) + 1;
}
static void mv_let_go(int job)          /* its key came up */
{
    mv_job *j;
    if (job <= 0 || job > MV_N || !mv[job - 1].on)
        return;
    j = &mv[job - 1];
    j->end = (free_tick - j->t0) & 0x3FFFFFFF;
    if (j->end < 1)
        j->end = 1;
}
static void mv_run(int32_t now)
{
    int i;
    for (i = 0; i < MV_N; i++) {
        mv_job *j = &mv[i];
        int32_t el;
        int g;
        if (!j->on)
            continue;
        el = (now - j->t0) & 0x3FFFFFFF;
        if (j->end && el >= j->end && j->stage != MV_FALL) {     /* its end: FALL falls, the rest stop */
            if (j->touch != 3) {
                mv_end(j);
                continue;
            }
            if (j->cur != j->p && j->fig == 2)   /* (a trill falls from its own note) */
                fl_eng_note_move(j->part, j->cur, j->p, j->src);
            j->cur = j->p;
            j->stage = MV_FALL;
            j->k = 0;
            j->nx = el + ms_t(25);
        }
        for (g = 0; g < 16 && j->on && el >= j->nx; g++)
            switch (j->stage) {
            case MV_IN: {
                int from = j->cur;
                j->cur = (uint8_t)(j->touch == 1 ? j->p : j->cur + (j->cur < j->p ? 1 : -1));
                fl_eng_note_move(j->part, from, j->cur, j->src);
                if (j->cur == j->p)
                    mv_body(j, j->nx);
                else
                    j->nx += ms_t(15);
                break;
            }
            case MV_BODY: {
                int to = j->cur == j->p ? j->alt : j->p;
                if (j->fig == 2)
                    fl_eng_note_move(j->part, j->cur, to, j->src);
                else {
                    fl_eng_note_off(j->part, j->cur, j->src);
                    LV(j->dim);
                    fl_eng_note_on(j->part, to, j->vel * (to == j->p ? 1.0f : 0.8f), j->src, 0);
                }
                j->cur = (uint8_t)to;
                j->nx += MV_PER[j->fig];
                break;
            }
            default:                     /* MV_FALL */
                if (j->k++ >= 5) {
                    mv_end(j);
                    break;
                }
                fl_eng_note_move(j->part, j->cur, j->cur - 1, j->src);
                j->cur--;
                j->nx += ms_t(25);
                break;
            }
    }
}
/* the moves on, kept with a note: harmony (3RD 6TH OCTAVE), touch (GRACE SLIDE FALL), figure (HOP TRILL PEDAL), two
 * bits each in flags (of two held at once, the one on the left); ECHO rides in vel's top bit, FLAT in the frame's */
static unsigned mv_pack(unsigned m)
{
    static const uint8_t HARM[3] = {FL_MV_3RD, FL_MV_6TH, FL_MV_OCT}, TOUCH[3] = {FL_MV_GRACE, FL_MV_SLIDE, FL_MV_FALL},
                         FIG[3] = {FL_MV_HOP, FL_MV_TRILL, FL_MV_PEDAL};
    unsigned f = 0;
    int i;
    for (i = 2; i >= 0; i--) {
        if (m >> HARM[i] & 1u)
            f = (f & ~3u) | (unsigned)(i + 1);
        if (m >> TOUCH[i] & 1u)
            f = (f & ~12u) | (unsigned)(i + 1) << 2;
        if (m >> FIG[i] & 1u)
            f = (f & ~48u) | (unsigned)(i + 1) << 4;
    }
    return f;
}
/* the LEAD's style plays what is held: a 3RD, 6TH or OCTAVE joins the set, and a HOP the octave */
static int set_extra(int frame, unsigned fl)
{
    if (fl & 3u)
        return harm_note(frame, (int)(fl & 3u));
    if ((fl >> 4 & 3u) == 1)
        return top_fold(map_key(frame) + 12);
    return 0;
}
static void mv_stop_loops(void)         /* the song stops: the loops' notes with it */
{
    int i;
    for (i = 0; i < MV_N; i++)
        if (mv[i].on && !mv[i].key)
            mv_end(&mv[i]);
}

/* MUTATE (the FEEL row, the MiniFreak's odds): once round, each of a figure's sixteen steps may move a fifth up, a
 * fourth down, an octave, or swap with the next step or the one after; the moves build up, so the figure drifts. It
 * drifts once each HOLD times round (the DICE page) and comes back as it was every RETURN-th drift; HOME on the row,
 * or MUTATE at 0, brings it back at once. Each part has its own drift, from the song's dice. As it came: a kept arp's
 * figure as it was kept; the machine's styles, nothing moved */
static struct {
    int8_t semi[16];
    uint8_t from[16];
    int32_t pass;                       /* the time round it has drifted to; -1 as it came */
    uint8_t st;                         /* the style it drifts in (another: from where that one came) */
} mu[2];
static void mu_home(int ch, int style)
{
    const fl_ucopy *u = ucopy(ch, style);
    int k;
    for (k = 0; k < 16; k++) {
        mu[ch].semi[k] = (int8_t)(u ? u->semi[k] : 0);
        mu[ch].from[k] = (uint8_t)(u ? u->from[k] : k);
    }
    mu[ch].pass = -1;
    mu[ch].st = (uint8_t)style;
}
static void mu_drift(int ch, int32_t pass, int amount)
{
    uint32_t lane = dice_lane(FL.dice, 0x4D555401u + (uint32_t)ch);
    int k, j, t;
    for (k = 0; k < 16; k++) {
        int kind = fl_mutate_kind(dice_u16(lane, (uint32_t)pass, (uint32_t)k), amount);
        switch (kind) {
        case FL_MU_FIFTH: mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] + 7); break;
        case FL_MU_FOURTH: mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] - 5); break;
        case FL_MU_OCTUP: mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] + 12); break;
        case FL_MU_OCTDN: mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] - 12); break;
        case FL_MU_SWAP1:
        case FL_MU_SWAP2:
            j = (k + 1 + (kind == FL_MU_SWAP2)) & 15;
            t = mu[ch].semi[k]; mu[ch].semi[k] = mu[ch].semi[j]; mu[ch].semi[j] = (int8_t)t;
            t = mu[ch].from[k]; mu[ch].from[k] = mu[ch].from[j]; mu[ch].from[j] = (uint8_t)t;
            break;
        default:
            break;
        }
        while (mu[ch].semi[k] > 19)     /* (it wanders within an octave and a half or so of where it was) */
            mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] - 12);
        while (mu[ch].semi[k] < -19)
            mu[ch].semi[k] = (int8_t)(mu[ch].semi[k] + 12);
    }
}
/* the drift of step i (of the grid): the step whose note it plays instead (as a difference) and semitones to add */
static void mu_at(const fl_cplay *c, int32_t i, int *dsrc, int *semi)
{
    int ch = c->chords != 0, amount = arow(ch, c->style, FL_ROW_FEEL)[FL_AF_MUTATE], k = (int)(i & 15);
    int32_t pass = i >> 4, hold = IMP_HOLD[FL.hold % 3], ret = IMP_RET[FL.ret & 3];
    if (mu[ch].st != c->style || (!amount && mu[ch].pass >= 0))
        mu_home(ch, c->style);
    if (!amount) {
        const fl_ucopy *u = ucopy(ch, c->style);
        *dsrc = u ? u->from[k] - k : 0;
        *semi = u ? u->semi[k] : 0;
        return;
    }
    if (pass != mu[ch].pass) {
        if (pass == mu[ch].pass + 1 && pass % hold == 0) {
            if (ret && pass % (hold * ret) == 0)
                mu_home(ch, c->style);   /* RETURN: as it came, this time round */
            else
                mu_drift(ch, pass, amount);
        } else if (pass != mu[ch].pass + 1)
            mu_home(ch, c->style);       /* (somewhere else in the song: from where it came) */
        mu[ch].pass = pass;
    }
    *dsrc = mu[ch].from[k] - k;
    *semi = mu[ch].semi[k];
}
/* a note moved by MUTATE, kept to the song's scale or the chord (the nearest such note, a lower one on a tie) */
static int in_tune(int note)
{
    uint16_t ok = (uint16_t)(fl_scale_pcs(FL.key, FL.scale) | (FL.chord_on ? FL.chord.pcs : 0u));
    int d;
    for (d = 0; d < 7; d++) {
        if (ok >> ((note - d + 120) % 12) & 1u)
            return note - d;
        if (ok >> ((note + d) % 12) & 1u)
            return note + d;
    }
    return note;
}

/* The notes an arpeggio runs over, low to high, each once: the chord's hands over RANGE octaves (its bass only for
 * the orders that pick a bass with the thumb; the rest leave it to the bass line), or the lead's notes */
static int arp_set(const fl_cplay *c, int order, int range, uint8_t *out)
{
    int o, i, j, k, m = 0, from = c->chords && c->n > 2 && order != FL_OR_THUMB && order != FL_OR_TRAVIS;
    for (o = 0; o < range; o++)
        for (i = from; i < c->n; i++) {
            int v = c->notes[i] + 12 * o;
            if (v > 108 || m == 24)
                continue;
            for (j = 0; j < m && out[j] < v; j++)
                ;
            if (j < m && out[j] == v)
                continue;
            for (k = m; k > j; k--)
                out[k] = out[k - 1];
            out[j] = (uint8_t)v;
            m++;
        }
    return m;
}
static int root_at(const uint8_t *set, int n)            /* the lowest of the notes that is the chord's root */
{
    int i, root = FL.chord_on ? FL.chord.root % 12 : FL.key;
    for (i = 0; i < n; i++)
        if (set[i] % 12 == root)
            return i;
    return 0;
}
static int wrap(int32_t i, int n) { return (int)(((i % n) + n) % n); }
/* PATTERN's run: its own dice from the song's ROLL and its LENGTH; on the lead, the keys held too (new keys, a new run,
 * as on the MiniFreak). On the chords it is kept as places in the chord, so it keeps its shape as they change */
static uint32_t pat_lane(const fl_cplay *c, int len)
{
    const fl_ucopy *u = ucopy(c->chords, c->style);
    uint32_t h = dice_lane(FL.dice, 0x50415454u + c->part) ^ (uint32_t)len * 0x9E3779B1u;
    int i;
    if (u && u->lane && u->len == len)
        return u->lane;                  /* a kept arp: its run as it was kept (another LENGTH: a new one) */
    if (!c->chords)
        for (i = 0; i < c->n; i++)
            h = h * 31u + c->notes[i];
    return h;
}
static void arp_play(fl_cplay *c, int32_t at, int32_t r)        /* the note of the step at `at` (r < 0: CHIP's) */
{
    const uint8_t *v = sval(c->chords, c->style), *fe = arow(c->chords, c->style, FL_ROW_FEEL);
    uint8_t set[24];
    int N, idx, note, rat = 0, up = 0, semi = 0, twice = 0, dsrc, msemi, cyc = 0, cpos = 0, dice = 0, move;
    int32_t i = r > 0 ? arp_step(at, r) : (int32_t)(c->si++ & 0x7FFFFFFFu), bar = at / FL.bar, len;
    uint32_t lane = sty_lane(c), var = 0, b;
    float vel = (float)c->vel * (1.0f / 127.0f), glen = 1.0f;
    mu_at(c, i, &dsrc, &msemi);
    b = r > 0 ? (uint32_t)((bar & 1) * 64 + (at - bar * FL.bar) / r) : c->ai & 255u;
    switch (c->eng) {
    case FL_SE_SHAPE: {                  /* where the step is in its phrase of LENGTH bars */
        int32_t P, p, bars = 1 << (v[2] > 2 ? 2 : v[2]);
        N = arp_set(c, v[0] == FL_SH_PRELUDE || v[0] == FL_SH_PEDAL ? FL_OR_THUMB : FL_OR_UP, 2, set);
        if (N <= 0)
            return;
        if (r > 0) {
            int32_t spb = (FL.bar + r - 1) / r;
            P = spb * bars;
            p = (bar % bars) * spb + (at - bar * FL.bar) / r;
        } else {
            P = 16 * bars;
            p = i % P;
        }
        idx = fl_shape_pick(v[0], N, p + dsrc, P, &semi, &twice);
        if (idx < 0)
            return;
        dice = v[3];
        cyc = 8;
        cpos = (int)(p & 7);
        break;
    }
    case FL_SE_EUCLID: {                 /* HITS over STEPS, turned by TURN; each hit the next note up */
        int steps = v[1] + 2;
        if (!fl_euclid_hit(v[0] + 1, steps, v[2], i))
            return;
        N = arp_set(c, FL_OR_UP, 2, set);
        if (N <= 0)
            return;
        idx = wrap((int32_t)(c->ai++ % 4096u) + dsrc, N);
        cyc = steps;
        cpos = wrap(i + v[2], steps);
        break;
    }
    case FL_SE_PATTERN: {                /* the run's step: a place in the notes, and SPICE's rest, jump and length */
        int L = v[0] + 2, j = wrap(i + dsrc, L), sp = v[3];
        uint32_t pl = pat_lane(c, L);
        N = arp_set(c, FL_OR_UP, 1 + (v[2] & 3), set);
        if (N <= 0)
            return;
        idx = fl_pattern_pick(dice_u16(pl, 0, (uint32_t)j), N);
        if (sp) {
            if (j && dice_hit(pl, 1, (uint32_t)j, (uint32_t)sp * 2621u))       /* a rest: up to four in ten */
                return;
            if (dice_hit(pl, 2, (uint32_t)j, (uint32_t)sp * 1966u))
                up = dice_u16(pl, 3, (uint32_t)j) & 1u ? 1 : -1;
            if (dice_hit(pl, 4, (uint32_t)j, (uint32_t)sp * 1966u))
                glen = dice_u16(pl, 5, (uint32_t)j) & 1u ? 1.8f : 0.4f;
        }
        cyc = L;
        cpos = (int)(i % L);
        break;
    }
    default:                             /* ARP: ORDER over RANGE octaves */
        N = arp_set(c, v[0], 1 + (v[2] & 3), set);
        if (N <= 0)
            return;
        dice = v[3];
        var = dice ? sty_var(lane, bar) : 0u;
        if (v[0] == FL_OR_WALK)
            idx = c->last < 0 ? 0 : fl_walk_step(c->last, N, dice_u16(lane ^ 0x57414Bu, var, (uint32_t)i));
        else
            idx = fl_order_pick(v[0], N, (uint32_t)((int32_t)c->ai + dsrc), dice_u16(lane ^ 0x524E44u, var, b));
        cpos = (int)(c->ai % (uint32_t)N);
        cyc = N;
        c->ai++;
        break;
    }
    if (dice && !var)
        var = sty_var(lane, bar);
    if (var) {                           /* DICE, with taste: rests and changes off the beat, a step rather than a leap,
                                            a leap answered by a step back, the phrase's last note on the root */
        int strong = r > 0 ? at % FL_PPQ == 0 : (b & 3u) == 0, end = r > 0 && (bar & 1) && at + r >= (bar + 1) * FL.bar;
        if (end)
            idx = root_at(set, N);
        else if (!strong) {
            if (dice_hit(lane, var, b * 4u, (uint32_t)dice * 3932u))   /* a rest: up to six in ten */
                return;
            if (dice_hit(lane, var, b * 4u + 1u, (uint32_t)dice * 2621u)) {
                uint32_t q = dice_u16(lane, var, b * 4u + 2u);
                int from = c->last >= 0 && c->last < N ? c->last : idx;
                int dir = c->leap ? -c->leap : q & 1u ? 1 : -1;
                idx = clampi(from + dir * ((q >> 1) % 4u ? 1 : 2), 0, N - 1);
            }
        }
        if (!end)
            up = dice_hit(lane, var, b * 4u + 3u, (uint32_t)dice * 1966u);
        rat = r >= FL_STEP && !end && dice_hit(lane ^ 0x524154u, var, b, (uint32_t)dice * 1311u);
    }
    move = c->last >= 0 ? idx - c->last : 0;
    c->leap = (int8_t)(move >= 3 ? 1 : move <= -3 ? -1 : 0);
    c->last = (int8_t)idx;
    note = set[idx] + 12 * up + semi;
    if (msemi)
        note = in_tune(note + msemi);
    while (note > 108)
        note -= 12;
    while (note < 24)
        note += 12;
    if (r < 0) {                         /* CHIP: the one voice goes to it */
        if (c->chip < 0 || !fl_eng_note_move(c->part, c->chip, note, c->src)) {
            LV(c->dim);
            fl_eng_note_on(c->part, note, vel * 0.9f, c->src, 0);
        }
        c->chip = (int16_t)note;
        return;
    }
    if (at % FL_PPQ)
        vel *= 0.82f;
    if (fe[FL_AF_ACCENT] && cyc > 1) {   /* ACCENT: the first note of each time round loud, the rest fading */
        float a = (float)fe[FL_AF_ACCENT] * 0.1f;
        vel *= cpos == 0 ? 1.0f + 0.5f * a : 1.0f - 0.45f * a * (float)cpos / (float)(cyc - 1);
    }
    glen *= (float)(10 + 11 * fe[FL_AF_GATE]) * 0.01f;     /* GATE: of the step (TRAVIS's thumb rings on) */
    len = (int32_t)((float)(c->eng == FL_SE_ARP && v[0] == FL_OR_TRAVIS ? r * 4 : r) * glen * (rat || twice ? 0.5f : 1.0f));
    if (len < 24)
        len = 24;
    LV(c->dim);
    fl_eng_note_on(c->part, note, vel, c->src, gate(len));
    if (rat || twice) {
        c->rt_at = at + r / 2;
        c->rt_len = len;
        c->rt_note = (uint8_t)note;
    }
    echo_push(c, note, idx + 1 < N ? set[idx + 1] + 12 * up + semi : note + 12, vel, len, arp_due(c, at, r), r);
}
static void arp_start(fl_cplay *c)
{
    int32_t r = arp_r(c), p0, nx;
    c->lr = r;
    c->rt_at = -1;
    c->last = -1;
    c->leap = 0;
    c->si = 0;
    pl_g0 = c->g;
    if (r < 0) {
        c->chip_acc = 0.0f;
        arp_play(c, c->g, r);
        return;
    }
    if (FL.run != 2)                     /* its own clock: the first note now */
        c->g = 0;
    pl_g0 = c->g;
    p0 = arp_pt(c->g, r, 0);
    nx = arp_pt(p0, r, 1);
    if (c->g - p0 <= r / 4) {            /* on a step, or a little late for it */
        arp_play(c, p0, r);
        c->next = nx;
    } else {
        if (nx - c->g > r / 2)           /* the next step is far: one now, off the grid */
            arp_play(c, p0, r);
        c->next = nx;
    }
}
static void arp_run(fl_cplay *c, int32_t g0, int32_t g1, int jumped)
{
    int32_t r = arp_r(c);
    pl_g0 = g0;
    if (r < 0) {                         /* CHIP: a new note every frame or two of a console's sixty a second */
        float fr = (float)(-r) * ((float)FL_SR / 60.0f);
        c->chip_acc += (float)(g1 - g0) * spt;
        if (c->chip < 0)
            arp_play(c, g0, r);
        while (c->chip_acc >= fr) {
            c->chip_acc -= fr;
            arp_play(c, g0, r);
        }
        return;
    }
    if (c->chip >= 0) {                  /* (from CHIP to a rate on the grid: its voice lets go) */
        fl_eng_note_off(c->part, c->chip, c->src);
        c->chip = -1;
    }
    if (jumped || c->next < g0 - r || c->next > g1 + FL.bar) {
        c->next = arp_pt(g0, r, 0);
        if (c->next < g0)
            c->next = arp_pt(g0, r, 1);
        c->rt_at = -1;
    }    if (r < c->lr) {                     /* a quicker rate (a fill, a knob): the steps it has before the next */
        int32_t nx = arp_pt(g0, r, 0);
        if (nx < g0)
            nx = arp_pt(g0, r, 1);
        if (nx < c->next)
            c->next = nx;
    }
    c->lr = r;
    if (c->rt_at >= 0 && c->rt_at < g1) {
        LV(c->dim);
        fl_eng_note_on(c->part, c->rt_note, (float)c->vel * (0.7f / 127.0f), c->src, gate(c->rt_len));
        c->rt_at = -1;
    }
    while (arp_due(c, c->next, r) < g1) {
        arp_play(c, c->next, r);
        c->next = arp_pt(c->next, r, 1);
    }
}

/* ---- a player ---- */
static void sp_start(fl_cplay *c)
{
    int i;
    c->eng = (uint8_t)seng(c->chords, c->style);
    c->age = 0;
    c->ai = 0;
    c->down = 0;
    c->sk_n = c->sk_i = 0;
    c->chip = -1;
    c->rt_at = -1;
    c->g = FL.run == 2 ? FL.tick : 0;
    switch (c->eng) {
    case FL_SE_RHYTHM:
        rhythm_start(c);
        break;
    case FL_SE_NONE:                     /* BLOCK: the chord, held */
        for (i = 0; i < c->n; i++) {
            LV(c->dim);
            fl_eng_note_on(c->part, c->notes[i], (float)c->vel * (1.0f / 127.0f), c->src, 0);
        }
        c->down = (uint16_t)((1u << c->n) - 1u);
        break;
    default:                             /* the arpeggio and its kin */
        arp_start(c);
        break;
    }
}
static void sp_run(fl_cplay *c, int32_t dt)
{
    int32_t g0 = c->g, g1;
    int jumped = 0, st = FL.tr[c->part].style;
    if (st != c->style) {                /* the style changed under it: the same notes in the new one */
        if (!c->chords && !st) {
            sp_end(c);
            return;
        }
        fl_eng_release(c->part, c->src);
        c->style = (uint8_t)st;
        sp_start(c);
        g0 = c->g;
    }
    if (FL.run == 2) {                   /* the song's place (a section that began again, a host's nudge: caught up) */
        int32_t now = FL.tick - dt < 0 ? 0 : FL.tick - dt;
        g1 = now + dt;
        if (c->age || g0 <= now || g0 > g1) {   /* (one begun in this block, as the lead's is: from where it began,
                                                    its first step played once) */
            jumped = now != g0;
            g0 = now;
        }
    } else
        g1 = g0 + dt;
    if (c->eng == FL_SE_RHYTHM)
        rhythm_run(c, g0, g1, jumped);
    else if (arp_like(c))
        arp_run(c, g0, g1, jumped);
    c->g = g1;
    c->age += dt;
    if (c->left >= 0) {
        c->left -= dt;
        if (c->left <= 0)
            sp_end(c);
    }
}
static void keys_follow(void);
static void chord_begin(int src, int deg, int reg, unsigned mods, int32_t len, int vel)
{
    fl_cplay *c = &cp[src];
    int i;
    chord_end(src);
    fl_chord_build(&FL.chord, FL.key, FL.scale, deg, mods);
    FL.chord_on = 1;
    FL.chord_deg = (uint8_t)deg;
    FL.chord_mods = (uint16_t)mods;
    FL.chord_live = (uint8_t)(src == 0);
    keys_follow();
    if (src != 0 && MUTED(FL.tr[FL_CHORDS], FL_CHORDS, -1))  /* asleep (or INTENSITY under the chords): the chord is
                                                                known (the lights, the bass) but not heard */
        return;
    c->n = (uint8_t)fl_chord_voice(&FL.chord, 62 + 12 * (reg + FL.tr[FL_CHORDS].oct), c->notes);
    for (i = 0; i < c->n; i++)           /* (the engine sounds 120 at most: its note_off must find the same note) */
        c->notes[i] = (uint8_t)top_fold(c->notes[i]);
    c->on = 1;
    c->part = FL_CHORDS;
    c->src = (uint8_t)src;
    c->chords = 1;
    c->style = FL.tr[FL_CHORDS].style;
    c->left = len;
    c->vel = (uint8_t)vel;
#ifndef FL_VIBE
    c->dim = src == 1 ? cur_dim : 0.0f;  /* (the loop's chord: as far back as its layer) */
#endif
    sp_start(c);
}
static void chord_run(int src, int32_t dt) { sp_run(&cp[src], dt); }

/* ---- the lead ---- */
/* While the lead's style is on, what the lead plays is what its arpeggio plays from: the keys held (one key: it and
 * the chord's notes above it, an octave's worth; more: those keys), else the notes of its loop that sound now, else,
 * while the song runs and the lead has no loop, the chord's notes by themselves (the band) */
static int lead_on(void) { return FL.tr[FL_LEAD].style != 0; }
static int lead_from(const uint8_t *in, int n, uint8_t *out)
{
    int i, j, k, m = 0;
    if (n == 1) {
        fl_chord tonic;
        const fl_chord *c = &FL.chord;
        if (!FL.chord_on) {
            fl_chord_build(&tonic, FL.key, FL.scale, 0, 0);
            c = &tonic;
        }
        out[m++] = in[0];
        for (i = 1; i < 12 && m < 5; i++)
            if (c->pcs >> ((in[0] + i) % 12) & 1u)
                out[m++] = (uint8_t)(in[0] + i);
        return m;
    }
    for (i = 0; i < n && m < SET_MAX; i++) {     /* (low to high, once each) */
        for (j = 0; j < m && out[j] < in[i]; j++)
            ;
        if (j < m && out[j] == in[i])
            continue;
        for (k = m; k > j; k--)
            out[k] = out[k - 1];
        out[j] = in[i];
        m++;
    }
    return m;
}
static void lead_run(int32_t dt)
{
    uint8_t in[SET_MAX], set[SET_MAX];
    int i, n = 0, vel = 90;
    const fl_track *T = &FL.tr[FL_LEAD];
    if (FL.run != 2)
        ll_n = 0;
    for (i = 0; i < ll_n; i++)
        if (ll[i].end <= FL.tick)
            ll[i--] = ll[--ll_n];
    if (!lead_on()) {
        sp_end(&lp);
        if (FL.latch) {                  /* (the style off: what was latched goes) */
            FL.latch = 0;
            lk_n = 0;
        }
        return;
    }
#ifndef FL_VIBE
    lp.dim = 0.0f;
#endif
    if (lk_n) {
        n = lead_from(lk, lk_n, set);
        vel = 102;
    } else if (ll_n) {
        for (i = 0; i < ll_n; i++)
            in[i] = ll[i].note;
        n = lead_from(in, ll_n, set);
        vel = ll[ll_n - 1].vel;
#ifndef FL_VIBE
        lp.dim = ll[ll_n - 1].dim;       /* (as its loudness: the note that came last) */
#endif
    } else if (FL.run == 2 && !T->bars && !MUTED(*T, FL_LEAD, -1)) {
        fl_chord tonic;
        const fl_chord *c = &FL.chord;
        int base;
        if (!FL.chord_on) {
            fl_chord_build(&tonic, FL.key, FL.scale, 0, 0);
            c = &tonic;
        }
        base = 72 + ((c->root - 72) % 12 + 12) % 12;
        for (n = 0; n < c->n && n < 4; n++)
            set[n] = (uint8_t)(base + c->iv[n]);
    }
    if (!n) {
        sp_end(&lp);
        return;
    }
    lp.n = (uint8_t)n;                   /* (a player that goes on: its next note is from the new notes) */
    memcpy(lp.notes, set, (size_t)n);
    lp.vel = (uint8_t)vel;
    if (!lp.on) {
        lp.on = 1;
        lp.part = FL_LEAD;
        lp.src = 3;
        lp.chords = 0;
        lp.style = T->style;
        lp.left = -1;
        sp_start(&lp);
    }
    sp_run(&lp, dt);
}
static void lk_set(int note, int frame, int on)
{
    int i;
    for (i = 0; i < lk_n; i++)
        if (lk[i] == note) {
            for (lk_n--; i < lk_n; i++) {
                lk[i] = lk[i + 1];
                lk_fr[i] = lk_fr[i + 1];
            }
            break;
        }
    if (on && lk_n < SET_MAX) {
        lk_fr[lk_n] = (uint8_t)frame;
        lk[lk_n++] = (uint8_t)note;
    }
}
/* KEYS = CHORD: a note held on BASS or LEAD follows the chord's spelling as the chord changes (G held under C, then E:
 * it moves up to G#) */
static void keys_follow(void)
{
    int k;
    if (FL.in_key != 2)
        return;
    for (k = 0; k < FL_NKEY; k++) {
        fl_held *h = &held[k];
        int n;
        if (h->role != R_NOTE || h->part == FL_DRUMS || h->part == FL_CHORDS)
            continue;
        n = top_fold(map_key(h->frame));
        if (n == h->note)
            continue;
        if (h->part == FL_LEAD && (lk_keys >> k & 1u)) {
            lk_set(h->note, 0, 0);
            lk_set(n, h->frame, 1);
        } else if (h->job) {
            mv_job *j = &mv[h->job - 1];
            if (j->on && j->key == k + 1) {
                if (j->cur == j->p && j->stage != MV_IN) {
                    fl_eng_note_move(j->part, j->cur, n, j->src);
                    j->cur = (uint8_t)n;
                }
                j->p = (uint8_t)n;
            }
        } else
            fl_eng_note_move(h->part, h->note, n, 0);
        h->note = (uint16_t)n;
    }
    for (k = 0; k < lk_n; k++)           /* the lead's keys that stay on after they were let go: the same */
        if (lk_fr[k])
            lk[k] = (uint8_t)top_fold(map_key(lk_fr[k]));
}
static void ll_add(int note, int vel, int32_t len)
{
    int i;
    for (i = 0; i < ll_n; i++)
        if (ll[i].note == note)
            break;
    if (i == ll_n) {
        if (ll_n == SET_MAX)             /* (full: the oldest goes) */
            for (i = 0; i < SET_MAX - 1; i++)
                ll[i] = ll[i + 1];
        else
            ll_n++;
        i = ll_n - 1;
    }
    ll[i].note = (uint8_t)note;
    ll[i].vel = (uint8_t)vel;
    ll[i].end = FL.tick + (len > 60 ? len : 60);
#ifndef FL_VIBE
    ll[i].dim = cur_dim;
#endif
}

/* ----------------------------------------------------- playing and keeping --- */
static void drum_hit(int d, float vel)
{
    LV(cur_dim);                         /* (FM-1 2.3: a loop's hit of a faded layer, quieter; else as played) */
    fl_eng_drum(d, vel);
    FL.drum_lit |= (uint16_t)(1u << d);
    drum_t[d] = 14;
}
static int32_t quantise(int32_t at)
{
    static const int16_t GRID[4] = {0, 120, 240, 480};
    int32_t g = GRID[FL.quant & 3];
    return g ? (at + g / 2) / g * g : at;
}
/* a note played on a part: into its loop when REC is on, else into the memory KEEP reads */
static fl_ref take_note(int part, int note, int vel, unsigned flags, int32_t heard)
{
    fl_track *T = &FL.tr[part];
    fl_ref r;
    fl_ev e;
    int32_t at, len;
    uint8_t pn = (uint8_t)note, pv = (uint8_t)vel, pf = (uint8_t)(flags & FL_EV_MODS);
    if (part == FL_CHORDS)               /* every chord change rides with the note */
        ev_pack(flags, &pn, &pv, &pf);
    note = pn;
    vel = pv;
    memset(&r, 0, sizeof r);
    r.part = (uint8_t)part;
    r.note = (uint8_t)note;
    r.on = heard;
    if (!FL.run)
        return r;
    if (FL.rec && part == FL.part && T->rec && !(FL.run == 1 && heard < -FL_PPQ / 4)) {
        own();
        T = &FL.tr[part];
        if (heard < 0)
            heard = 0;                   /* a touch before the "one": on it */
        if (T->fresh && T->bars && !T->takes) {   /* a loop with everything taken back: this starts it anew */
            purge(T);
            T->n = 0;
            T->bars = 0;
            T->rec = 1;
        }
        if (!T->bars) {
            if (T->rec != 2) {           /* the first note: the loop's first bar is the bar it falls in */
                int32_t o = heard - heard % FL.bar;
                if (heard - o > FL.bar - FL_PPQ / 4)
                    o += FL.bar;
                T->origin = o;
                T->rec = 2;
                T->fresh = 1;
            }
            at = quantise(heard - T->origin);
            if (at < 0)
                at = 0;
            if (at > 65535)
                at = 65535;
            len = 0;
        } else {
            len = (int32_t)T->bars * FL.bar;
            at = quantise(((heard % len) + len) % len) % len;
        }
        if (T->fresh)
            take_begin(T);
        e.at = (uint16_t)at;
        e.len = 0;
        e.note = (uint8_t)note;
        e.vel = (uint8_t)vel;
        e.take = T->take;
        e.flags = pf;
        if (len && T->done >= 0 && ((T->done - at + len) % len) >= len / 2)
            e.flags |= FL_EV_SKIP;       /* it lies a little ahead of the playhead: heard already */
        if (len && FL.run == 1)          /* played a hair before the "one" of a count: heard already, not again on it
                                            (an overdub from a stop played it twice, a flam on its first beat) */
            e.flags |= FL_EV_SKIP;
        if (ev_insert(T, &e) < 0)
            return r;
        if (len && T->done >= 0)
            seek(T, T->done);
        recount(T);
        r.kind = 1;
        r.take = T->take;
        r.at = (uint16_t)at;
        return r;
    }
    {
        fl_mem *m = &ring[part][ring_w[part] % RING_N];
        m->tick = heard;
        m->dur = 0;
        m->note = (uint8_t)note;
        m->vel = (uint8_t)vel;
        m->flags = pf;
        r.kind = 2;
        r.ring = ring_w[part]++;
    }
    return r;
}
static void note_end(fl_ref *r, int32_t heard)
{
    int32_t dur = heard - r->on;
    int i;
    if (dur < 30)
        dur = 30;
    if (dur > 60000)
        dur = 60000;
    if (r->kind == 1) {
        fl_track *T = &FL.tr[r->part];
        for (i = 0; i < T->n; i++)
            if (T->ev[i].at == r->at && T->ev[i].note == r->note && T->ev[i].take == r->take && !T->ev[i].len) {
                T->ev[i].len = (uint16_t)dur;
                break;
            }
    } else if (r->kind == 2 && ring_w[r->part] - r->ring <= RING_N)
        ring[r->part][r->ring % RING_N].dur = (uint16_t)dur;
    r->kind = 0;
}
#ifndef FL_VIBE
static void fire_now(int part, fl_ev *e);
static void fire(int part, fl_ev *e)
{
    float lv;
    if (e->flags & FL_EV_HIDE)
        return;
    if (e->flags & FL_EV_SKIP) {
        e->flags &= (uint8_t)~FL_EV_SKIP;
        return;
    }
    lv = fade_level(&FL.tr[part], e->take);
    if (lv < FADE_GONE)                  /* (FADE: a layer that is gone) */
        return;
    cur_dim = 1.0f - lv;
    fire_now(part, e);
    cur_dim = 0.0f;
}
static void fire_now(int part, fl_ev *e)
{
    fl_track *T = &FL.tr[part];
#else
static void fire(int part, fl_ev *e)
{
    fl_track *T = &FL.tr[part];
    if (e->flags & FL_EV_HIDE)
        return;
    if (e->flags & FL_EV_SKIP) {
        e->flags &= (uint8_t)~FL_EV_SKIP;
        return;
    }
#endif
    switch (part) {
    case FL_DRUMS:
        if (!T->mute && !FL.fill)        /* (a fill takes the kit for itself) */
            BAND_HIT(e->note & 15, (float)e->vel * (1.0f / 127.0f));
        break;
    case FL_CHORDS:
        chord_begin(1, ((e->note & 15) + 3) % 7, ((e->note & 15) + 3) / 7 - 1, ev_mods(e->note, e->vel, e->flags),
                    e->len ? e->len : 480, e->vel & 127);
        break;
    default: {
        unsigned fl = e->flags & FL_EV_MODS;     /* (on BASS and LEAD: the note's moves) */
        int32_t len = e->len ? e->len : 240;
        if (MUTED(*T, part, (int32_t)e->at))
            break;
        if (part == FL_LEAD && lead_on()) {      /* the lead's style plays it */
            int x = set_extra(e->note, fl);
            ll_add(top_fold(map_key(e->note)), e->vel & 127, len);
            if (x)
                ll_add(x, e->vel & 127, len);
        } else if (fl || (e->vel & 0x80))
            mv_start(part, e->note, fl, e->vel, 1, 0, len);
        else {
            int n = top_fold(map_key(e->note));
            mv_cut(part, 1);
            LV(cur_dim);
            fl_eng_note_on(part, n, (float)e->vel * (1.0f / 127.0f), 1, gate(len));
            last_note[part] = (int16_t)n;
        }
        break;
    }
    }
}
/* ------------------------------------------------------------- IMPROVISE --- */
/* A part improvises on its own loop (the DICE page: KNOB 1..4, 0..FL_IMP_MAX). Each time round the loop is a block of
 * HOLD passes with a variation number (dicebox FORM): 0, the loop as it was played, on the first block and on every
 * RETURN-th, and now and then one heard a little before (deja vu); otherwise a new one. In a variation each note of
 * the loop, at its place and with its length, may become another note of the same loop: the one the player put after
 * the notes that have just sounded (dicebox EAR, a variable-order Markov model read straight from the loop: no table,
 * nothing to keep), and of those, one that was played at that place in the beat, and over BASS and LEAD, one that
 * belongs to the chord that sounds. The bass, the chords and the lead then go on from there, the player's notes in
 * the player's order, until the ear is asked again (as Pachet's Continuator does): so every two notes in a row are
 * two the player played in a row, and the rhythm is the loop's own. That holds where the loop starts over too: a
 * part only wanders off to a place from which it is back on the loop's own note before the time round is over
 * (imp_home), so the first note of the next one follows the note it always followed. Notes taken back count as not
 * there. The drums ask for each hit on its own, a drum the player put on that sixteenth. IMPROVISE sets how often the
 * ear is asked (1 a note in a hundred, 5 a quarter of them, 10 every one) and how freely it joins the player's
 * phrases; at 0 it never is: the loop, note for note. Every choice is a roll of (ROLL, part, variation, note): the
 * same song and dice play the same, every time. */
static ear_hist imp_h[FL_NPART];        /* what each part has just sounded */
static int32_t imp_pass[FL_NPART];      /* the time round that imp_v is for; -1: none yet */
static uint8_t imp_v[FL_NPART];         /* its variation (folded into eight bits for the picture), 0 as played */
static uint32_t imp_var_n[FL_NPART];
static uint16_t imp_cur[FL_NPART];      /* the loop's note the part goes on to while it wanders (not the drums) */
static int16_t imp_till[FL_NPART];      /* the loop's note at which it is back on the loop as played; -1: it is there */
/* The ear reads the whole loop for each note it is asked about (a 512-note loop: a few microseconds on a computer,
 * perhaps a tenth of a millisecond on the FM-1). So that four dense loops at 10 can never take an audio block's time,
 * it is asked at most IMP_ASKS times in each eight steps of the clock (256 samples, the FM-1's block); a note past
 * that plays as the part would have gone on. The steps are counted from the song's start, so this too plays the same
 * every time. */
#define IMP_ASKS 6
static uint8_t imp_asks, imp_steps;

static void dice_home(void)             /* the DICE page as a new song has it: nobody improvises */
{
    memset(FL.imp, 0, sizeof FL.imp);
    FL.dice = 1;
    FL.hold = 0;
    FL.ret = 1;
}
static uint32_t imp_lane(int part) { return dice_lane(FL.dice, 0x494D5052u + (uint32_t)part); }
static uint32_t imp_var(int part, int32_t pass)
{
    return form_var(imp_lane(part), form_block((uint32_t)pass, IMP_HOLD[FL.hold % 3]), IMP_RET[FL.ret & 3], 16384u, 4u);
}
static int imp_on(int part)             /* it may improvise now: an amount, a loop, and nobody working on it */
{
    const fl_track *T = &FL.tr[part];
    return FL.imp[part] && T->bars && !T->rec && !(FL.edit && FL.part == part);
}
int fl_seq_imp_now(int part)
{
    return part >= 0 && part < FL_NPART && FL.run == 2 && imp_on(part) && imp_pass[part] >= 0 ? imp_v[part] : 0;
}

typedef struct {
    const fl_track *T;
    int part, step;                     /* the sixteenth of the bar the note to be changed falls on */
} imp_ctx;
static int imp_step(int32_t at) { return (int)(((at + FL_STEP / 2) % FL.bar) / FL_STEP); }
static uint32_t imp_weigh(void *ctx, int place)
{
    const imp_ctx *q = (const imp_ctx *)ctx;
    const fl_ev *e = &q->T->ev[place];
    int st = imp_step(e->at);
    uint32_t w;
    if (e->flags & FL_EV_HIDE)          /* (taken back: not the player's any more) */
        return 0;
    if (q->part == FL_DRUMS)            /* a drum keeps to where the player put drums: the same sixteenth of the bar */
        return st == q->step ? 256u : 8u;
    if (q->part == FL_CHORDS)            /* the same place in the beat */
        return st % 4 == q->step % 4 ? 160u : 40u;
    w = st % 4 == q->step % 4 ? 160u : 64u;
    if (FL.chord_on && (FL.chord.pcs >> (map_key(e->note) % 12) & 1u))
        w += 96u;                       /* in the chord that sounds */
    /* (never under a quarter of the best, 256: where nothing the player played next fits that well, the ear forgets
        what sounded before and takes any note that does, and the step is not the player's. It was 40 until FM-1 2.6
        and VIBE 2.10.2: one step in sixteen at IMPROVISE 6, one in five at 10) */
    return w;
}
/* the loop's first note from place j on that is there (not taken back); after the loop's end comes its start */
static int imp_there(const fl_track *T, int j)
{
    int k;
    for (k = 0; k < T->n; k++, j++) {
        if (j >= T->n)
            j = 0;
        if (!(T->ev[j].flags & FL_EV_HIDE))
            break;
    }
    return j < T->n ? j : 0;
}
/* does place j come right after a note like the last one that sounded? (A note taken back between the two is not
 * there; the ear itself still sees it, and may take what followed that one) */
static int imp_next(const fl_track *T, const ear_hist *h, int j)
{
    int k;
    for (k = 0; k < T->n; k++) {
        j = j ? j - 1 : T->n - 1;
        if (!(T->ev[j].flags & FL_EV_HIDE))
            return T->ev[j].note == ear_heard(h, 0);
    }
    return 0;
}
/* A part that plays place j where the loop has note i, and goes on from there in the loop's order: the last note of
 * this time round at which it plays what the loop has there itself, so that it can go over to the loop as played with
 * a step the player played. -1: it would still be somewhere else when the loop starts over */
static int imp_home(const fl_track *T, int i, int j)
{
    int home = -1;
    for (; i < T->n; i++) {
        if (T->ev[i].flags & FL_EV_HIDE)
            continue;
        j = imp_there(T, j);
        if (T->ev[j].note == T->ev[i].note)
            home = i;
        j++;
    }
    return home;
}
/* what a line has in its ears that starts at note i of the loop: the notes before it, newest last (the loop's end
 * comes before its start) */
static void imp_prime(ear_hist *h, const fl_track *T, int i)
{
    uint8_t was[EAR_ORDER];
    int k, n = 0;
    for (k = 1; k < T->n && n < EAR_ORDER; k++) {
        int j = i - k < 0 ? i - k + T->n : i - k;
        if (!(T->ev[j].flags & FL_EV_HIDE))
            was[n++] = T->ev[j].note;
    }
    ear_reset(h);
    while (n)
        ear_hear(h, was[--n]);
}
/* the note x (at its own place, its own length) becomes the loop's note y */
static void imp_take(int part, fl_ev *x, const fl_ev *y)
{
    x->note = y->note;
    if (part == FL_DRUMS)                /* a drum comes with how hard it was played */
        x->vel = y->vel;
    else {                               /* a chord with its changes, a note with its moves (some ride in vel's top bit) */
        x->vel = (uint8_t)((x->vel & 127u) | (y->vel & 128u));
        x->flags = (uint8_t)((x->flags & ~FL_EV_MODS) | (y->flags & FL_EV_MODS));
    }
}
/* note i of the part's loop, this time round: as played, or the ear's */
static void fire_imp(int part, int i, int32_t pass)
{
    fl_track *T = &FL.tr[part];
    fl_ev *e = &T->ev[i], x;
    ear_corpus c;
    uint32_t v, amt;
    if (e->flags & (FL_EV_HIDE | FL_EV_SKIP)) {
        if (e->flags & FL_EV_SKIP)       /* (the player's own hand has just played it: the part goes on from there) */
            imp_till[part] = -1;
        fire(part, e);
        return;
    }
    if (!imp_on(part)) {
        imp_pass[part] = -1;
        fire(part, e);
        return;
    }
    c.sym = &T->ev[0].note;
    c.stride = (uint16_t)sizeof(fl_ev);
    c.n = T->n;
    c.loop = 1;
    if (imp_pass[part] != pass) {        /* a new time round: its variation, and the ear hears the loop's end before */
        v = imp_var(part, pass);
        imp_pass[part] = pass;
        imp_var_n[part] = v;
        imp_v[part] = (uint8_t)(v ? 1u + (v - 1u) % 255u : 0u);
        imp_prime(&imp_h[part], T, i);
        imp_till[part] = -1;
    }
    v = imp_var_n[part];
    amt = FL.imp[part] > FL_IMP_MAX ? FL_IMP_MAX : FL.imp[part];
    x = *e;
    if (part != FL_DRUMS && imp_till[part] >= 0) {   /* away from the loop as played: the one after the last it took */
        int j = imp_there(T, imp_cur[part]);
        imp_take(part, &x, &T->ev[j]);
        imp_cur[part] = (uint16_t)(j + 1);
    }
    if (v && imp_asks && dice_hit(imp_lane(part) ^ 0x41534Bu, v, (uint32_t)i, amt * amt * 65536u / (FL_IMP_MAX * FL_IMP_MAX))) {
        imp_ctx q;
        ear_ask a;
        int j;
        q.T = T;
        q.part = part;
        q.step = imp_step(e->at);
        a.lane = imp_lane(part) ^ 0x454152u;
        a.a = v;
        a.b = (uint32_t)i;
        a.freedom = amt * 32768u / FL_IMP_MAX;       /* (at most a half: two notes in a row are always the player's) */
        a.avoid = part == FL_DRUMS ? -1 : x.note;    /* a melody's change is a change; a drum may stay what it was */
        a.weigh = imp_weigh;
        a.ctx = &q;
        imp_asks--;
        j = ear_pick(&c, &imp_h[part], &a);
        if (part == FL_DRUMS) {
            if (j >= 0)
                imp_take(part, &x, &T->ev[j]);
        } else if (j >= 0 && imp_next(T, &imp_h[part], j)) {
            int home = imp_home(T, i, j);
            if (home >= 0) {             /* (else it stays on its way: that one leads back) */
                imp_take(part, &x, &T->ev[j]);
                imp_cur[part] = (uint16_t)(j + 1);
                imp_till[part] = (int16_t)home;
            }
        }
    }
    if (part != FL_DRUMS && imp_till[part] >= 0 && i >= imp_till[part])
        imp_till[part] = -1;             /* the loop's own note: from the next on the loop as played, until it is asked */
    fire(part, &x);
    ear_hear(&imp_h[part], x.note);
}

#ifndef FL_VIBE
/* ---- the erase head (FM-1 2.3) ----
 * REC pressed while FX is held, and held: the chosen part's notes go as the playhead passes them, as a tape loop's
 * erase head takes what runs under it, until REC comes up (FX may be let go once REC is down). What is played meanwhile
 * while REC records stays: the head takes the old, not the new (a looper's REPLACE). REC held then brings back what
 * it took; the next layer begun lets it go for good. A note that has begun sounds on to its end */
static int erase_takes(fl_track *T, fl_ev *e)
{
    if ((e->flags & FL_EV_HIDE) || !(FL.sec_own >> FL.sec & 1u) || T->undo == 2)
        return 0;                        /* (a section that shares this loop with another, or one whose newest layer
                                            was taken back: the head waits) */
    if (T->rec == 3 && !T->fresh && e->take == T->take)
        return 0;                        /* (what is being played now) */
    e->flags |= FL_EV_HIDE;
    if (T->undo != 4) {                  /* the first it takes: REC held brings them back (and not a layer) */
        T->undo = 4;
        band_back = 0;
    }
    return 1;
}
static void erase_down(void)
{
    fl_track *T;
    own();
    T = &FL.tr[FL.part];
    if (T->undo == 2) {                  /* a layer taken back: gone for good now */
        purge(T);
        T->undo = 0;
    } else if (T->undo == 4) {           /* what a head took before: the same */
        purge(T);
        T->undo = T->takes ? 1 : 0;
    }
    FL.erase = (uint8_t)(FL.part + 1);
    say(FL_MSG_ERASE);
}
static void erase_up(void)
{
    int p = FL.erase - 1;
    FL.erase = 0;
    if (p >= 0 && FL.tr[p].undo == 4) {
        say(FL_MSG_ERASED);
        FL.msg_part = (uint8_t)p;
    }
}
#endif
static void track_run(int part, int32_t t0, int32_t dt)
{
    fl_track *T = &FL.tr[part];
    int32_t len, p0, p1, pass;
#ifndef FL_VIBE
    int erased = 0;
#endif
    if (!T->bars) {
        int want = loop_want();
        if (T->rec == 2 && (t0 + dt - T->origin >= maxbars() * FL.bar ||     /* as long as a loop can be */
                            (want && t0 + dt - T->origin >= want * FL.bar))) {  /* or as LOOP says */
            close_take(T, want && want < maxbars() ? T->origin + want * FL.bar : t0 + dt, 1, 1);
            if (!T->rec && part == FL.part) {    /* it plays now, and REC goes off as if it had been pressed (it
                                                    stayed lit, PLAY red, while nothing more was recorded, and KEEP
                                                    refused what was played) */
                FL.rec = 0;
                FL.closing = 0;
            }
        }
        return;
    }
    len = (int32_t)T->bars * FL.bar;
    p0 = t0 % len;
    p1 = p0 + dt;
    pass = t0 / len;
    if (T->done != p0)
        seek(T, p0);
    for (;;) {
        int32_t end = p1 < len ? p1 : len;
        while (T->next < T->n && (int32_t)T->ev[T->next].at < end) {
#ifndef FL_VIBE
            if (FL.erase == part + 1 && erase_takes(T, &T->ev[T->next])) {
                T->next++;
                erased = 1;
                continue;
            }
#endif
            fire_imp(part, T->next, pass);
            T->next++;
        }
        if (p1 < len)
            break;
        p1 -= len;
        pass++;
        T->next = 0;
#ifndef FL_VIBE
        if (erased) {                    /* (the layers that still sound, before the next pass's notes are weighed) */
            recount(T);
            erased = 0;
        }
#endif
        if (T->rec == 3) {               /* round again: what is played now is a new layer */
            T->fresh = 1;
            if (FL.closing && part == FL.part) {
                FL.closing = 0;
                FL.rec = 0;
                T->rec = 0;
            }
        }
    }
    T->done = p1;
#ifndef FL_VIBE
    if (erased)
        recount(T);
#endif
}

/* --------------------------------------------------------------- the band --- */
static int band_next = -1;               /* the progression's next chord root (-1: none known), and the ticks to it */
static int32_t band_left = 0x7FFFFFFF;
static int band_note(char what, int lo)
{
    fl_chord tonic;
    const fl_chord *c = &FL.chord;
    int n;
    if (!FL.chord_on) {
        fl_chord_build(&tonic, FL.key, FL.scale, 0, 0);
        c = &tonic;
    }
    n = lo + ((c->root - lo) % 12 + 12) % 12;
    switch (what) {
    case 'R': return lo + ((c->bass - lo) % 12 + 12) % 12;
    case 'O': return lo + ((c->bass - lo) % 12 + 12) % 12 + 12;
    case 'P': return lo + ((FL.key - lo) % 12 + 12) % 12;
    case 'A':
        if (band_next >= 0 && band_left <= 2 * FL_STEP && band_next != c->root)
            return lo + ((band_next - 1 - lo) % 12 + 12) % 12;
        return lo + ((c->bass - lo) % 12 + 12) % 12;
    case 'F': return n + c->iv[2];
    case 'T': return n + c->iv[1];
    case 'S': return n + (c->n > 3 && c->iv[3] < 12 ? c->iv[3] : c->iv[1] == 3 ? 10 : 9);
    case '7': return n + c->sev;
    case '9': return n + 14;
    case 't': return n + c->iv[1] + 12;
    case 'e': return n + c->elev;
    case 'v': return n + c->sev + 12;
    default: return n;
    }
}
/* WANDER and WANDER FAR (the last two progressions) walk a new way each time round, as the DICE page's ROLL, HOLD and
 * RETURN say: the walk of variation 0 first and on every RETURN-th time, now and then one heard a little before */
static uint32_t wander_sig = 0xFFFFFFFFu;
static void wander(int32_t pass)
{
    uint32_t lane = dice_lane(FL.dice, 0x57414E44u), v, sig;
    v = pass < 0 ? 0u : form_var(lane, form_block((uint32_t)pass, IMP_HOLD[FL.hold % 3]), IMP_RET[FL.ret & 3], 16384u, 4u);
    sig = v * 0x9E3779B1u ^ (uint32_t)FL.dice << 16 ^ (uint32_t)FL.key << 8 ^ FL.scale;
    if (sig != wander_sig) {
        wander_sig = sig;
        fl_prog_walk(FL.key, FL.scale, lane, v);
    }
}
static void band(int32_t t0, int32_t dt)
{
    const fl_prog *pr = fl_prog_get(FL.prog);
    const fl_meter *mt = fl_meter_get(FL.meter);
    int32_t t1 = t0 + dt, k;
    if (dt <= 0)
        return;
    if (fl_prog_wander(FL.prog))         /* (before its chord is read: the walk of the time round that this step ends in) */
        wander((t1 - 1) / fl_prog_ticks(pr, FL.meter));
    if (pr->n) {                         /* the chord of the last tick of this step: when a chord's first tick lies inside
                                            the step, the chord is there before the bass and the lead play on it */
        int32_t c = (t1 - 1) % fl_prog_ticks(pr, FL.meter), end;
        int s = fl_prog_step(pr, FL.meter, c, &end);
        {
            fl_chord nx;
            const fl_pstep *ps = &pr->s[(s + 1) % pr->n];
            fl_chord_build(&nx, FL.key, FL.scale, ps->deg, ps->mods);
            band_next = nx.root;
            band_left = end - c;
        }
        if (s != prog_playing || FL.prog != prog_was) {
            prog_playing = (int8_t)s;
            prog_was = FL.prog;
            FL.prog_step = (int8_t)s;
            chord_begin(2, pr->s[s].deg, 0, pr->s[s].mods, end - c, 96);
        }
    } else if (prog_was) {
        band_next = -1;
        prog_was = 0;
        prog_playing = -1;
        FL.prog_step = -1;
        chord_end(2);
    }
    if (FL.fill) {                       /* a fill: its figure from where it was asked for to the end of the bar,
                                            louder as it goes, in the beat's own swing. Its end is the bar's end: a
                                            shorter bar plays the last of it (a longer one its first beat twice) */
        const fl_beat *ft = fl_fill_get(fill_fig);
        int par, r, sw = fl_beat_get(FL.tr[FL_DRUMS].style)->swing;
        for (par = 0; par < 2; par++) {
            int stp;
            k = crossed(t0, t1, 480, par ? 240 + sw : 0);
            if (k < 0)
                continue;
            stp = (int)((2 * k + par) % mt->steps);
            if (stp + 16 >= mt->steps)
                stp += 16 - mt->steps;
            for (r = 0; r < 5 && ft->row[r].drum >= 0; r++) {
                char ch = ft->row[r].steps[stp];
                if (ch != '.')
                    drum_hit(ft->row[r].drum, (ch == 'X' ? 1.0f : ch == 'x' ? 0.8f : 0.55f) * (0.76f + 0.016f * (float)stp));
            }
        }
    } else if (FL.tr[FL_DRUMS].style && !FL.tr[FL_DRUMS].mute) {
        const fl_beat *bt = fl_beat_get(FL.tr[FL_DRUMS].style);
        int par, r;
        for (par = 0; par < 2; par++) {
            int stp, bar, left;
            k = crossed(t0, t1, 480, par ? 240 + bt->swing : 0);
            if (k < 0)
                continue;
            stp = (int)((2 * k + par) % mt->steps);
            bar = (int)((2 * k + par) / mt->steps);
            left = mt->steps - stp;      /* sixteenths to the bar line, this one counted */
            for (r = 0; r < 5 && bt->row[r].drum >= 0; r++) {
                char ch = bt->row[r].steps[mt->map[stp]];
                if (ch != '.')
                    BAND_HIT(bt->row[r].drum, ch == 'X' ? 1.0f : ch == 'x' ? 0.8f : 0.45f);
            }
            if (bar % 4 == 3 && left <= 4) {     /* a turn into every fourth bar: the beat's own, or the snare's three */
                if (bt->turn[0].steps) {
                    for (r = 0; r < 2 && bt->turn[r].steps; r++) {
                        char ch = bt->turn[r].steps[4 - left];
                        if (ch != '.')
                            BAND_HIT(bt->turn[r].drum, ch == 'X' ? 1.0f : ch == 'x' ? 0.8f : 0.5f);
                    }
                } else if (left <= 3)
                    BAND_HIT(2, 0.4f + 0.13f * (float)(4 - left));
            }
            if (bar % 4 == 0 && stp == 0 && bar > 0 && bt->land >= 0)   /* and what lands out of it (the crash) */
                BAND_HIT(bt->land ? bt->land : 11, 0.5f);
        }
    }
    k = crossed(t0, t1, 240, 0);
    if (k < 0)
        return;
    if (FL.tr[FL_BASS].style && !MUTED(FL.tr[FL_BASS], FL_BASS, k * FL_STEP)) {
        const fl_line *ln = fl_line_get(FL.tr[FL_BASS].style);
        char ch = ln->steps[mt->map[k % mt->steps]];
        if (ch != '.')
            fl_eng_note_on(FL_BASS, band_note(ch, 33), 0.85f, 2, gate(ln->gate));
    }
}

/* ------------------------------------------------------------- the clock --- */
static unsigned starts;                  /* (2.2) each start from the top: MIDI out's START */
static void start_reset(void)
{
    int p, i;
    clk_acc = 0;
    starts++;
    for (p = 0; p < FL_NPART; p++) {
        for (i = 0; i < FL.tr[p].n; i++) /* (a note heard ahead of a playhead that stopped before it: not silent the
                                            next time round) */
            FL.tr[p].ev[i].flags &= (uint8_t)~FL_EV_SKIP;
        FL.tr[p].done = -1;
        ring_w[p] = 0;
        memset(ring[p], 0, sizeof ring[p]);
        imp_pass[p] = -1;
    }
    imp_steps = 0;
    chord_end(1);
    chord_end(2);
    ll_n = 0;
    prog_playing = -1;
    FL.prog_step = -1;
}
static void start(void)
{
    start_reset();
    FL.tick = 0;
    FL.run = 2;
}
static void arm(fl_track *T);
/* The song goes to section s. at: the place on the clock where it does (the bar line, while the song runs). What was
 * being recorded ends there; REC, if it is on, goes with the hand into the new section, as it does from part to part.
 * The caller sets the clock: the new section starts from its top. */
static void section_go(int s, int32_t at)
{
    int p, i;
    for (i = 0; i < FL_NKEY; i++)        /* a note held across the line ends, in the loop, at the line */
        if (held[i].role && held[i].ref.kind)
            note_end(&held[i].ref, at);
    for (p = 0; p < FL_NPART; p++) {
        if (FL.tr[p].rec == 2)
            close_take(&FL.tr[p], at, 0, 0);
        FL.tr[p].rec = 0;
    }
    if (FL.closing) {
        FL.closing = 0;
        FL.rec = 0;
    }
    FL.msg_fx = (uint8_t)(s | sec_src() << 2);
    if (FL.sec_own >> s & 1u) {          /* it has loops of its own (one that has not plays on what plays now) */
        fl_track *to = sec_tr[s];
        FL.sec_prog[sec_src()] = FL.prog;
        for (p = 0; p < FL_NPART; p++)
            to[p].oct = FL.tr[p].oct;
        FL.prog = FL.sec_prog[s];
        FL.tr = to;
        FL.msg_fx = (uint8_t)(s | s << 2);
    }
    FL.sec_last = FL.sec;
    FL.sec = (uint8_t)s;
    FL.sec_next = 0;
    if (FL.chain_n) {                    /* the chain's next place (or, a chain just made, its first) begins */
        FL.chain_at = chain_going ? (uint8_t)((FL.chain_at + 1) % FL.chain_n) : 0;
        chain_bar0 = 0;
        chain_asked = chain_going = 0;
    }
    for (p = 0; p < FL_NPART; p++) {
        FL.tr[p].done = -1;
        ring_w[p] = 0;
        imp_pass[p] = -1;
    }
    if (FL.rec) {
        arm(&FL.tr[FL.part]);
        if (FL.run == 1 && !FL.tr[FL.part].bars) {
            FL.tr[FL.part].rec = 2;
            FL.tr[FL.part].origin = 0;
        }
    }
    chord_end(1);
    chord_end(2);
    prog_playing = -1;
    FL.prog_step = -1;
    say(FL_MSG_SEC);
}
/* a bar line with something waiting for it: a fill ends in a crash, the song goes to the section asked for, a new
 * band comes in.
 * Returns 1 when it went */
static int at_line(int32_t at)
{
    int went = 0;
    if (FL.sec_next) {
        section_go(FL.sec_next - 1, at);
        went = 1;
    }
    if (band_wait >= 0) {                /* (2.2) a new band comes in on the line (into the section it goes to), and
                                            the fill's crash is its kit's */
        band_apply(band_wait);
        band_wait = -1;
    }
    if (FL.fill) {
        FL.fill = 0;
        drum_hit(11, 0.75f);
    }
    return went;
}
/* The chain (SEQ held and sections tapped in order, as a Pocket Operator chains its patterns): each place plays its
 * section once round (fl_seq_sec_bars), then the next; after the last, the first again. Another section is asked for
 * in the last bar, with a fill when the drums play; the same one again just plays on. */
static void fill_ask(void);
int fl_seq_sec_bars(void)
{
    const fl_prog *pr = fl_prog_get(FL.prog);
    int p, b = 0;
    for (p = 0; p < FL_NPART; p++)
        if (FL.tr[p].bars > b)
            b = FL.tr[p].bars;
    if (pr->n) {
        int pb = (int)((fl_prog_ticks(pr, FL.meter) + FL.bar - 1) / FL.bar);
        if (pb > b)
            b = pb;
    }
    return b ? b : 2;                    /* (nothing but the band's beat: two bars) */
}
static void chain_step(int32_t t)
{
    int32_t bar = (t - 1) / FL.bar, in = bar - chain_bar0;  /* (the bar of the last tick played: t is the first one
                                                            *  still to come, and may be a bar line itself) */
    int len = fl_seq_sec_bars(), next = (FL.chain_at + 1) % FL.chain_n, s = FL.chain[next];
    if (FL.sec_next)                     /* (a change waits for the line, the chain's or its first section: the count */
        return;                          /*  begins again there) */
    if (in < 0) {                        /* (the clock began again) */
        chain_bar0 = bar;
        in = 0;
    }
    if (in >= len) {                     /* once round, and the same section next: it plays on, the chain moves */
        FL.chain_at = (uint8_t)next;
        chain_bar0 += len * (in / len);
        chain_asked = 0;
        return;
    }
    if (in == len - 1 && !chain_asked) { /* its last bar: another section next is asked for at the line */
        chain_asked = 1;
        if (s != FL.sec && !FL.sec_next) {
            if (drums_play(FL.tr) || ((FL.sec_own >> s & 1u) && drums_play(sec_tr[s])))
                fill_ask();
            FL.sec_next = (uint8_t)(s + 1);
            chain_going = 1;
        }
    }
}
static void chain_clear(int quiet)
{
    if (!FL.chain_n)
        return;
    FL.chain_n = 0;
    chain_going = 0;
    if (!quiet)
        say(FL_MSG_UNCHAIN);
}
int fl_seq_chain_building(void) { return FL.seq_held ? chain_new_n : 0; }
const uint8_t *fl_seq_chain_new(void) { return chain_new; }
static void play(int32_t t0, int32_t dt)
{
    int p;
    track_run(FL_CHORDS, t0, dt);        /* the chords first, then the band's: a chord that begins on a note's tick is
                                            there before the bass and the lead play (KEYS = CHORD spells them by it) */
    band(t0, dt);
    for (p = 0; p < FL_NPART; p++)
        if (p != FL_CHORDS)
            track_run(p, t0, dt);
}
static void locks_run(int32_t dt);
static void step(void)
{
    uint32_t a = clk_acc + (uint32_t)((int32_t)clk_inc + clk_adj);
    int32_t dt = (int32_t)(a >> 16), base, span = dt, k;
    int p;
    clk_acc = a & 0xFFFFu;
    if (!(imp_steps++ & 7u))             /* (IMPROVISE's asks: a new eight steps) */
        imp_asks = IMP_ASKS;
    base = free_tick;
    ft0 = free_tick;
    free_tick = (free_tick + dt) & 0x3FFFFFFF;
    if (FL.run) {
        int32_t t0 = FL.tick, t1 = t0 + dt;
        k = crossed(t0 + 4 * FL.bar, t1 + 4 * FL.bar, FL_STEP, 0);       /* (a count is two bars at most) */
        if (k >= 0 && (k = pulse_near(k * FL_STEP, 1)) != 0) {           /* a counted beat begins */
            if (fl_seq_click_on())
                fl_eng_click(k == 1);
            FL.beat_flash = k == 1 ? 2 : 1;
        }
        if (t1 > 0) {
            int32_t s0 = t0 < 0 ? 0 : t0;
            FL.run = 2;
            if ((FL.sec_next || FL.fill || band_wait >= 0) && (k = crossed(s0, t1, FL.bar, 0)) >= 0) {
                int32_t at = k * FL.bar;
                if (at > s0)
                    play(s0, at - s0);
                if (at_line(at)) {       /* another section: it starts from its top, and so does the clock */
                    t1 -= at;
                    at = 0;
                }
                s0 = at;
            }
            play(s0, t1 - s0);
            base = s0;
            span = t1 - s0;
        }
        FL.tick = t1;
        if (FL.chain_n && t1 > 0)
            chain_step(t1);
    }
    locks_run(dt);
    for (p = 0; p < 3; p++)
        if (cp[p].on)
            chord_run(p, dt);
    lead_run(dt);
    echo_run(free_tick);
    mv_run(free_tick);
    if (roll_period && span > 0) {       /* a roll: on the song's grid while it runs, and written into the loop like any drum */
        k = crossed(base, base + span, roll_period, 0);
        if (k >= 0) {
            uint32_t m = pads ? pads : 1u << FL.last_drum;
            int d;
            for (d = 0; d < FL_NDRUM; d++)
                if (m >> d & 1u) {
                    drum_hit(d, 0.72f);
                    if (FL.run == 2)
                        take_note(FL_DRUMS, d, 92, 0, k * roll_period);
                }
        }
    }
}

/* ---------------------------------------------------------------- the jobs --- */
/* The effect keys that are down or locked, into the engine. Two keys may hold the same effect with different values
 * (three REPEATs of different lengths come that way): the one pressed last gives the effect its values. */
static const uint8_t FX_HOME[FL_NFXKEY] = {
    FL_FX_REPEAT, FL_FX_REPEAT, FL_FX_REPEAT, FL_FX_BOUNCE, FL_FX_HALF, FL_FX_SCRATCH, FL_FX_REVERSE, FL_FX_STOP,
    FL_FX_LOWPASS, FL_FX_HIPASS, FL_FX_CRUSH, FL_FX_GATE, FL_FX_PUMP, FL_FX_ECHO, FL_FX_BUILD, FL_FX_SOLO};
static void fx_type(int key, int type)   /* the key holds this effect, with the values the effect starts with */
{
    const fl_fxdef *d = fl_eng_fx_def(type);
    int k;
    FL.fx_slot[key].type = (uint8_t)type;
    for (k = 0; k < FL_NFXP; k++)
        FL.fx_slot[key].v[k] = d->p[k].def;
}
static void fx_home(int key)             /* the key as it came */
{
    fx_type(key, FX_HOME[key]);
    if (key < 3)                         /* the three REPEATs: a quarter, an eighth, a sixteenth */
        FL.fx_slot[key].v[0] = (uint8_t)(1 + 2 * key);
}
/* (VIBE 2.10.1, the FM-1 after 2.5.1) An effect that holds the music still, or makes a sound of its own, rests while the
 * song stands, if it is only locked and no finger is on it. After STOP a locked REPEAT played its last beat for ever, and
 * BUILD hissed with nothing played; and at the next PLAY a locked REPEAT, BOUNCE, SCRATCH, FREEZE or TAPE STOP held the
 * silence from before it. They take hold again at the first bar line with music before it (two beats at least), BUILD,
 * which needs none, with PLAY. */
#define FX_HOLDS (1u << FL_FX_REPEAT | 1u << FL_FX_BOUNCE | 1u << FL_FX_SCRATCH | 1u << FL_FX_FREEZE | 1u << FL_FX_STOP)
static uint16_t fx_rest;                 /* the effect keys that rest */
static void fx_apply(void);
static uint16_t locked_as(uint32_t types)        /* the keys locked, with no finger on them, that are one of these effects */
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < FL_NFXKEY; i++)
        if (((FL.fx_latch & ~FL.fx_held) >> i & 1u) && (types >> FL.fx_slot[i].type & 1u))
            m |= (uint16_t)(1u << i);
    return m;
}
static void locks_run(int32_t dt)        /* once a chunk, the clock moved on by dt */
{
    static int32_t ran, last;            /* the ticks since the start; the clock a chunk ago */
    uint16_t r;
    if (FL.run != 2) {
        ran = 0;
        r = locked_as(FX_HOLDS | 1u << FL_FX_BUILD);
        if (r & ~fx_rest)
            fl_eng_fx_par(FL_FX_STOP, 1, 0);     /* (let go by the stop: no SPIN UP) */
    } else {
        ran += dt;
        r = fx_rest & locked_as(FX_HOLDS);
        if (ran >= 2 * FL_PPQ && (FL.tick < last || FL.tick / FL.bar != last / FL.bar))
            r = 0;
    }
    last = FL.tick;
    if (r != fx_rest) {
        fx_rest = r;
        fx_apply();
    }
}
static void fx_apply(void)
{
    uint16_t act = FL.fx_held | (FL.fx_latch & (uint16_t)~fx_rest);
    uint32_t want = 0;
    int8_t lead[FL_NFXT];
    int i, k;
    for (i = 0; i < FL_NFXT; i++)
        lead[i] = -1;
    for (i = 0; i < FL_NFXKEY; i++)
        if (act >> i & 1u) {
            int t = FL.fx_slot[i].type;
            if (lead[t] < 0 || fx_stamp[i] > fx_stamp[lead[t]])
                lead[t] = (int8_t)i;
        }
    for (i = 0; i < FL_NFXT; i++)
        if (lead[i] >= 0) {
            for (k = 0; k < FL_NFXP; k++)
                fl_eng_fx_par(i, k, FL.fx_slot[lead[i]].v[k]);
            want |= 1u << i;
        }
    for (;;) {                           /* (several at once: the one pressed last comes last, and is the tape's) */
        int next = -1;
        for (i = 0; i < FL_NFXT; i++)
            if (((want & ~fx_now) >> i & 1u) && (next < 0 || fx_stamp[lead[i]] < fx_stamp[lead[next]]))
                next = i;
        if (next < 0)
            break;
        fl_eng_fx(next, 1);
        fx_now |= 1u << next;
    }
    for (i = 0; i < FL_NFXT; i++)
        if ((want ^ fx_now) >> i & 1u)
            fl_eng_fx(i, (int)(want >> i & 1u));
    fx_now = want;
}
static void fx_refocus(void)             /* the knobs belong to the effect key pressed last of those still down */
{
    int i, best = -1;
    for (i = 0; i < FL_NFXKEY; i++)
        if ((FL.fx_held >> i & 1u) && (best < 0 || fx_stamp[i] > fx_stamp[best]))
            best = i;
    FL.fx_focus = (uint8_t)(best + 1);
}
const char *fl_seq_fx_label(int key, char *buf)
{
    const fl_fxslot *sl = &FL.fx_slot[key & 15];
    const char *v;
    char *d;
    if (sl->type != FL_FX_REPEAT)
        return fl_eng_fx_name(sl->type);
    v = fl_eng_fx_val(sl->type, 0, sl->v[0], buf);       /* "1/8": the three REPEATs are told apart as REPEAT 8 */
    d = put(buf, "REPEAT ");
    put(d, v[0] == '1' && v[1] == '/' ? v + 2 : v);
    return buf;
}
static void live_chord(int k, int32_t heard)
{
    int wi = held[k].note;
    unsigned mods = FL.mods_held | FL.mods_latch;
    chord_begin(0, (wi + 3) % 7, (wi + 3) / 7 - 1, mods, -1, 102);
    held[k].ref = take_note(FL_CHORDS, wi, 102, mods, heard);
}
static void revoice(int32_t heard)
{
    if (chord_key < 0)
        return;
    note_end(&held[chord_key].ref, heard);
    live_chord(chord_key, heard);
}
static void key_up(int k, int32_t heard);
static void key_down(int k, uint32_t ms, int32_t heard)
{
    fl_held *h = &held[k];
    int wi = WI[k], pc = (FL_KEY0 + k) % 12, twice = ms - tap_ms[k] < 300u, part = FL.part;
    fl_track *T = &FL.tr[part];
    tap_ms[k] = ms;
    if (h->role)                         /* (down twice without coming up: the first press ends first) */
        key_up(k, heard);
    memset(h, 0, sizeof *h);
    FL.keys_down |= 1u << k;
    if (FL.fx_layer) {                   /* the white keys are the sixteen effect keys: on while down, and the knobs
                                            are that effect's own (knob 4 locks it) */
        if (wi < 0)
            return;
        FL.fx_held |= (uint16_t)(1u << wi);
        h->role = R_FX;
        h->note = (uint8_t)wi;
        fx_stamp[wi] = ++fx_clock;
        FL.fx_focus = (uint8_t)(wi + 1);
        fx_apply();
        return;
    }
    h->part = (uint8_t)part;
    switch (part) {
    case FL_DRUMS:
        if (wi >= 0) {
            h->role = R_DRUM;
            h->note = (uint8_t)wi;
            pads |= (uint16_t)(1u << wi);
            FL.last_drum = (uint8_t)wi;
            drum_hit(wi, 1.0f);
            take_note(FL_DRUMS, wi, 127, 0, heard);
        } else {
            h->role = R_ROLL;
            roll_key = (int8_t)k;
            roll_period = ROLL[pc];
        }
        break;
    case FL_CHORDS:
        if (wi >= 0) {
            if (chord_key >= 0)
                note_end(&held[chord_key].ref, heard);
            h->role = R_CHORD;
            h->note = (uint8_t)wi;
            chord_key = (int8_t)k;
            live_chord(k, heard);
        } else {
            uint16_t bit = (uint16_t)modbit(k);
            if (FL.mods_latch & bit)
                FL.mods_latch &= (uint16_t)~bit;
            else if (twice) {
                FL.mods_latch |= bit;
                say(FL_MSG_LATCH);
            } else {
                FL.mods_held |= bit;
                h->role = R_MOD;
                h->note = bit;
            }
            revoice(heard);
        }
        break;
    default: {
        int frame = clampi(FL_KEY0 + k + 12 * T->oct, 0, 127), vel = 102;
        unsigned mvs = 0, fl = 0;
        if (FL.in_key == 2 && wi < 0) {  /* KEYS = CHORD: a black key is a move, held, or tapped twice to stay on */
            int m = black_i(k);
            uint16_t bit = (uint16_t)(1u << m);
            if (FL.moves_latch & bit) {  /* (on: a tap lets it go) */
                FL.moves_latch &= (uint16_t)~bit;
                break;
            }
            if (twice) {
                FL.moves_latch |= bit;
                say(FL_MSG_LATCH);
                break;
            }
            FL.moves_held |= bit;
            h->role = R_MOVE;
            h->note = bit;
            FL.msg_fx = (uint8_t)m;
            say(FL_MSG_MOVE);
            break;
        }
        if (FL.in_key == 2) {
            mvs = FL.moves_held | FL.moves_latch;
            fl = mv_pack(mvs);
            if (mvs >> FL_MV_ECHO & 1u)
                vel |= 0x80;
            if (mvs >> FL_MV_FLAT & 1u)
                frame |= FRAME_FLAT;
        }
        h->role = R_NOTE;
        h->frame = (uint8_t)frame;
        h->note = (uint8_t)top_fold(map_key(frame));      /* (as the engine keeps it) */
        if (part == FL_LEAD && lead_on()) {      /* the lead's style plays it (with what else is held) */
            if (FL.latch && !lk_keys)    /* latched: new keys take over from the old */
                lk_n = 0;
            lk_keys |= 1u << k;
            lk_set(h->note, frame, 1);
            h->extra = (uint8_t)set_extra(frame, fl);
            if (h->extra)
                lk_set(h->extra, 0, 1);
        } else if (fl || (vel & 0x80))
            h->job = (uint8_t)mv_start(part, frame, fl, vel, 0, k + 1, 0);
        else {
            mv_cut(part, 0);
            fl_eng_note_on(part, h->note, 0.8f, 0, 0);
            last_note[part] = (int16_t)h->note;
        }
        h->ref = take_note(part, frame, vel, fl, heard);
        break;
    }
    }
}
static void key_up(int k, int32_t heard)
{
    fl_held *h = &held[k];
    FL.keys_down &= ~(1u << k);
    switch (h->role) {
    case R_NOTE:
        if (h->job)
            mv_let_go(h->job);
        else
            fl_eng_note_off(h->part, h->note, 0);
        if (h->part == FL_LEAD) {
            if (!FL.latch || !(lk_keys >> k & 1u)) {
                lk_set(h->note, 0, 0);
                if (h->extra)
                    lk_set(h->extra, 0, 0);
            }
            lk_keys &= ~(1u << k);
        }
        note_end(&h->ref, heard);
        break;
    case R_MOVE:
        FL.moves_held &= (uint16_t)~h->note;
        break;
    case R_DRUM:
        pads &= (uint16_t)~(1u << h->note);
        break;
    case R_CHORD:
        if (chord_key == k) {
            chord_end(0);
            note_end(&h->ref, heard);
            chord_key = -1;
        }
        break;
    case R_MOD:
        FL.mods_held &= (uint16_t)~h->note;
        revoice(heard);
        break;
    case R_FX:
        FL.fx_held &= (uint16_t)~(1u << h->note);
        fx_refocus();
        fx_apply();
        break;
    case R_ROLL:
        if (roll_key == k) {
            roll_key = -1;
            roll_period = 0;
        }
        break;
    default:
        break;
    }
    h->role = R_NONE;
}

static void arm(fl_track *T)
{
    T->rec = T->bars ? 3 : 1;
    T->fresh = 1;
}
/* to section s: at the next bar line while the song runs, at once when it does not. The section the song is in: a
 * change that waits is called off */
static void section_ask(int s)
{
    if (s == FL.sec) {
        if (FL.sec_next) {
            FL.sec_next = 0;
            say(FL_MSG_STAY);
        }
        return;
    }
    if (FL.run != 2) {
        section_go(s, FL.tick);
        return;
    }
    FL.sec_next = (uint8_t)(s + 1);
    FL.msg_fx = (uint8_t)s;
    say(FL_MSG_SECNEXT);
}
static void fill_ask(void)               /* the drums play a fill from here to the end of the bar */
{
    if (FL.run != 2 || FL.fill)
        return;
    FL.fill = 1;
    fill_fig = (uint8_t)((fill_fig + 1) % fl_nfill());
}
/* SEQ tapped: to the section the song was in before (B the first time), with a fill when the drums play here or
 * there; a change that waits is called off instead */
static void section_swap(void)
{
    int s = FL.sec_last != FL.sec && FL.sec_last < FL_NSEC ? FL.sec_last : (FL.sec + 1) % FL_NSEC;
    if (FL.chain_n) {                    /* a chain lets go, and the song stays where it is */
        chain_clear(0);
        FL.sec_next = 0;
        return;
    }
    if (FL.sec_next) {
        FL.sec_next = 0;
        say(FL_MSG_STAY);
        return;
    }
    if (drums_play(FL.tr) || ((FL.sec_own >> s & 1u) && drums_play(sec_tr[s])))
        fill_ask();
    section_ask(s);
}
/* SEQ and HOME held: only the section the song is in keeps its loops; the other two are the same as it again */
/* SEQ and HOME held: only the section the song is in keeps its loops. What the others had stays where it was until
 * something is changed in them, so the same gesture again (when it would do nothing else) gives it back to them. */
int fl_seq_sec_back(void) { return sec_lost && FL.sec_own == 1u << FL.sec; }
static void section_only(void)
{
    FL.sec_next = 0;
    if (fl_seq_sec_back()) {
        FL.sec_own |= sec_lost;
        sec_lost = 0;
        say(FL_MSG_SECBACK);
        return;
    }
    own();
    sec_lost = (uint8_t)((sec_lost | FL.sec_own) & ~(1u << FL.sec));
    FL.sec_own = (uint8_t)(1u << FL.sec);
    FL.msg_fx = FL.sec;
    say(FL_MSG_SECONLY);
}
static uint8_t band_offer;
static void rec_toggle(int32_t heard)
{
    fl_track *T = &FL.tr[FL.part];
    band_offer = 0;                      /* (REC first: the loop pedal's start, no band) */
    if (!FL.rec) {
        FL.rec = 1;
        FL.closing = 0;
        arm(T);
        if (!FL.run) {
            if (FL.countin) {
                start_reset();
                FL.tick = -(int32_t)FL.countin * FL.bar;
                FL.run = 1;
            } else
                start();
            if (!T->bars) {              /* from a stop the loop begins on the "one" after the count, played or not */
                T->rec = 2;
                T->origin = 0;
            }
        }
        return;
    }
    if (FL.run == 1) {                   /* a change of mind during the count */
        FL.run = 0;
        FL.rec = 0;
        T->rec = 0;
        return;
    }
    if (T->rec == 2 && close_take(T, heard, !FL.closing, 1)) {     /* (a first take always closes) */
        FL.closing = 1;
        return;
    }
    FL.closing = 0;
    FL.rec = 0;
    T->rec = 0;
}
static void part_select(int p, int32_t heard)
{
    if (FL.rec) {                        /* the recording goes with the hand */
        fl_track *T = &FL.tr[FL.part];
        if (T->rec == 2)
            close_take(T, heard, 0, 1);
        T->rec = 0;
        FL.closing = 0;
        arm(&FL.tr[p]);
        if (FL.run == 1 && !FL.tr[p].bars) {
            FL.tr[p].rec = 2;
            FL.tr[p].origin = 0;
        }
    }
    FL.part = (uint8_t)p;
}
/* The band the machine starts with (fl_seq_band_offer, at power-on or a first open with no song): the first PLAY of
 * a song nobody has touched brings in the drums, the bass and the chords on a progression, so that the first press
 * plays music and the keys play the lead over it. A song with anything in it (a loop, a style, a progression, a
 * chain), a first REC (the loop pedal's own start: the count, then what is played), HOME held (a new song, silent)
 * or a song loaded: no band. Each part of it goes as any style does (ARP held + HOME). */
void fl_seq_band_offer(void) { band_offer = 1; }
int fl_seq_band_offered(void) { return band_offer; }
static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static int band_pick(int kind, const char *want)    /* the place in its list of a beat (0), a line (1), a progression */
{
    int i, n = kind == 0 ? fl_nbeat() : kind == 1 ? fl_nline() : fl_nprog();
    for (i = 1; i < n; i++)
        if (same(kind == 0 ? fl_beat_get(i)->name : kind == 1 ? fl_line_get(i)->name : fl_prog_get(i)->name, want))
            return i;
    return 0;
}
static void band_in(void)
{
    int p;
    if (!band_offer)
        return;
    band_offer = 0;
    if (fl_seq_has_loops() || FL.prog || FL.chain_n || FL.sec_own != 1)
        return;
    for (p = 0; p < FL_NPART; p++)
        if (FL.tr[p].style || FL.tr[p].n)
            return;
    FL.tr[FL_DRUMS].style = (uint8_t)band_pick(0, "CHIP RUN");
    FL.tr[FL_BASS].style = (uint8_t)band_pick(1, "OCTAVES");
    FL.tr[FL_CHORDS].style = FL_CS_STRUM;
    FL.prog = (uint8_t)band_pick(2, "FORTRESS");
    band_is = 0;                         /* (the first of the bands below: NEW deals another) */
    say(FL_MSG_BAND);
}

/* (2.2) NEW: PLAY held brings in a new band, the whole of it at once: a beat, a bass line and a way for the chords to
 * play, with the progression and the kit that go with them. Eighteen bands, dealt as a deck is: each once before any
 * comes again, never the one that plays. A part with a loop of its own here goes on playing it, and the band does not
 * double it: a drum loop keeps the beat it had (the new kit plays it), a bass loop the line, a chords loop its chords
 * (no progression over them; the chords' new way of playing plays them). The sounds of the bass, the chords and the
 * lead, the key, the tempo, the lead's style and INTENSITY stay as they are. While the song runs the band comes in at
 * the next bar line, with a fill up to it when the drums play; stopped, at once. REC held brings back the band there
 * was before (again: the new one), or calls off one that waits for its line */
#ifdef FL_VIBE                          /* (2.6) four bands play the FM-1's four new kits, each in place of a kit that
                                           another band has too; the VIBE FM edition has thirteen kits and stays as it is */
#define KIT_FM1(fm1, vibe) vibe
#else
#define KIT_FM1(fm1, vibe) fm1
#endif
typedef struct {
    const char *name, *beat, *line;
    uint8_t cs;                         /* the chords' style (FL_CS_*) */
    int8_t k1;                          /* and its first value: the strum's rhythm, the arpeggio's order; -1 as it is */
    const char *prog, *kit;
} band_rcp;
static const band_rcp RCP[] = {
    {"CASTLE",     "CHIP RUN",   "OCTAVES",  FL_CS_STRUM,    4, "FORTRESS",    "CHIP KIT"},     /* the first PLAY's */
    {"HOUSE",      "FOUR FLOOR", "OFFBEAT",  FL_CS_STAB,    10, "DORIAN VAMP", "SYNTH KIT"},    /* stabs on the and */
    {"DISCO",      "DISCO",      "OCTAVES",  FL_CS_STRUM,    6, "LUCKY",       "SONIC KIT"},    /* FUNK */
    {"ROCK",       "BACKBEAT",   "EIGHTHS",  FL_CS_STRUM,    3, "ROCK STEPS",  "GUNSTAR KIT"},  /* EIGHTHS */
    {"BOOM BAP",   "BOOM BAP",   "PUSH",     FL_CS_STAB,     9, "TWO FIVE",    "DUST KIT"},     /* COMP */
    {"BREAKS",     "BREAK",      "APPROACH", FL_CS_ARP,      0, "SAD FOUR",    "MOTAVIA KIT"},  /* UP */
    {"HALF TIME",  "HALF TIME",  "ROOTS",    FL_CS_BLOCK,   -1, "DRIFT",       "MICRO KIT"},
    {"SHUFFLE",    "SHUFFLE",    "WALK",     FL_CS_STRUM,    7, "TWELVE BAR",  "SEGA KIT"},     /* CHUCK */
    {"TRIBAL",     "TRIBAL",     "PEDAL",    FL_CS_EUCLID,  -1, "ANDALUSIA",   "TABLA KIT"},
    {"RUSH",       "RUSH",       "EIGHTHS",  FL_CS_ARP,      2, "BLUE BOMBER", "MOTAVIA KIT"},  /* UP DOWN */
    {"GALLOP",     "GALLOP",     "GALLOP",   FL_CS_STAB,    11, "CREEPER",     "METAL KIT"},    /* GALLOP */
    {"NEW JACK",   "NEW JACK",   "PUSH",     FL_CS_STAB,     5, "RIGHT PLACE", "RAGE KIT"},     /* POP */
    {"MARCH",      "MARCH",      "ROOTS",    FL_CS_STAB,     2, "VICTORY",     KIT_FM1("QUEST KIT", "CHIP KIT")},  /* QUARTERS */
    {"TAIKO",      "TAIKO",      "PEDAL",    FL_CS_SHAPES,  -1, "STARSHIP",    "SHINOBI KIT"},
    {"BOSS FIGHT", "BOSS FIGHT", "GALLOP",   FL_CS_CHIP,     0, "BOSS FIGHT",  "NINJA KIT"},    /* UP */
    {"BOSSA",      "BOSSA",      "PUSH",     FL_CS_PICK,    10, "CIRCLE",      KIT_FM1("LATIN KIT", "SEGA KIT")},  /* TRAVIS */
    {"ONE DROP",   "ONE DROP",   "CLIMB",    FL_CS_STAB,    10, "MINOR FOUR",  KIT_FM1("808 KIT", "DUST KIT")},    /* the skank */
    {"THUNDER",    "THUNDER",    "CHIP ARP", FL_CS_PATTERN, -1, "DESCENT",     KIT_FM1("SID KIT", "NINJA KIT")},
};
#define NRCP ((int)(sizeof RCP / sizeof RCP[0]))
int fl_seq_nband(void) { return NRCP; }
const char *fl_seq_band_name(int i) { return RCP[i < 0 || i >= NRCP ? 0 : i].name; }
int fl_seq_band_waits(void) { return band_wait >= 0; }
/* what REC held brings back: a band as the section and the song have it */
typedef struct {
    uint8_t beat, line, cs, prog, kit;
    uint8_t cv[FL_NSTYLE_MAX][4];       /* the chords' styles' values (a band sets its style's first) */
} band_snap;
static band_snap band_was, band_got;    /* the band before the NEW, and the one it brought */
static fl_track *band_tr;               /* the loops of the section it came into */
static int8_t band_was_is;              /* (band_is before it) */
static uint8_t deck[NRCP], deck_n;      /* the bands not dealt yet this time round the deck */
static uint32_t band_deals;
static void snap_get(band_snap *b)
{
    b->beat = FL.tr[FL_DRUMS].style;
    b->line = FL.tr[FL_BASS].style;
    b->cs = FL.tr[FL_CHORDS].style;
    b->prog = FL.prog;
    b->kit = (uint8_t)fl_eng_patch_now(FL_DRUMS);
    memcpy(b->cv, FL.sval[1], sizeof b->cv);
}
static void snap_put(const band_snap *b)
{
    own();
    FL.tr[FL_DRUMS].style = b->beat;
    FL.tr[FL_BASS].style = b->line;
    FL.tr[FL_CHORDS].style = b->cs;
    FL.prog = b->prog;
    if (b->kit != fl_eng_patch_now(FL_DRUMS))
        fl_eng_patch(FL_DRUMS, b->kit);
    memcpy(FL.sval[1], b->cv, sizeof b->cv);
}
static int kit_pick(const char *want)
{
    int i, n = fl_eng_npatch(FL_DRUMS);
    for (i = 0; i < n; i++)
        if (same(fl_eng_patch_name(FL_DRUMS, i), want))
            return i;
    return -1;
}
static int own_loop(int p) { return FL.tr[p].bars || FL.tr[p].rec == 2; }
static int deal(uint32_t now)           /* the next band off the deck (the press's moment shuffles it) */
{
    int i, j;
    uint32_t x;
    if (deck_n == 1 && deck[0] == band_is)
        deck_n = 0;                      /* (the last one left is the one that plays: a new deck) */
    if (!deck_n) {
        for (i = 0; i < NRCP; i++)
            deck[i] = (uint8_t)i;
        deck_n = NRCP;
    }
    x = now * 0x9E3779B1u ^ ++band_deals * 0x85EBCA6Bu;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    j = (int)(x % deck_n);
    if (deck[j] == band_is)
        j = (j + 1) % deck_n;
    i = deck[j];
    deck[j] = deck[--deck_n];
    return i;
}
static void band_apply(int r)
{
    const band_rcp *c = &RCP[r];
    int k;
    snap_get(&band_was);
    band_was_is = band_is;
    own();
    if (!own_loop(FL_DRUMS))
        FL.tr[FL_DRUMS].style = (uint8_t)band_pick(0, c->beat);
    if (!own_loop(FL_BASS))
        FL.tr[FL_BASS].style = (uint8_t)band_pick(1, c->line);
    FL.tr[FL_CHORDS].style = c->cs;
    if (c->k1 >= 0)
        FL.sval[1][c->cs][0] = (uint8_t)c->k1;
    if (!own_loop(FL_CHORDS))
        FL.prog = (uint8_t)band_pick(2, c->prog);
    k = kit_pick(c->kit);
    if (k >= 0 && k != fl_eng_patch_now(FL_DRUMS))
        fl_eng_patch(FL_DRUMS, k);
    snap_get(&band_got);
    band_tr = FL.tr;
    band_is = (int8_t)r;
    band_back = 1;
    band_offer = 0;
    FL.msg_fx = (uint8_t)r;
    say(FL_MSG_NEWBAND);
}
static void band_new(uint32_t now)      /* PLAY held */
{
    int r = deal(now);
    if (FL.run != 2) {
        band_apply(r);
        return;
    }
    band_wait = (int8_t)r;               /* (again before the line: another one waits instead) */
    if (drums_play(FL.tr))
        fill_ask();
    FL.msg_fx = (uint8_t)r;
    say(FL_MSG_NEWBAND);
}
/* (FM-1 2.3, VIBE 2.10) PICK A BAND: SELECT (the VIBE's DATA) turned while PLAY is held goes through the eighteen in
 * their order, from the one that waits (or plays), round from the last to the first. The one picked comes in as a NEW
 * one does: at the next bar line with a fill up to it when the drums play, at once when the song is stopped. Back on
 * the one that plays: nothing waits, the band stays. The deck NEW deals from is left as it is */
static void band_choose(int d)
{
    int r = band_wait >= 0 ? band_wait : band_is >= 0 ? band_is : d > 0 ? -1 : 0;
    r = ((r + d) % NRCP + NRCP) % NRCP;
    if (FL.run != 2) {
        band_apply(r);
        return;
    }
    if (r == band_is) {
        band_wait = -1;
        FL.msg_fx = 1;
        say(FL_MSG_BANDBACK);
        return;
    }
    if (drums_play(FL.tr))
        fill_ask();
    band_wait = (int8_t)r;
    FL.msg_fx = (uint8_t)r;
    say(FL_MSG_NEWBAND);
}
#ifdef FL_VIBE
/* (VIBE 2.10) the picture's NEW BAND button: d 0 deals a new one, as PLAY held does; else d bands on from the one that
 * waits or plays, as PLAY held and DATA do */
void fl_seq_band_ask(int d)
{
    if (d)
        band_choose(d);
    else
        band_new(FL.now_ms);
}
/* the band to name there: the one that waits for its line; else the one asked for last while the section still plays it (a
 * loop of one's own in a part's place is no matter); else the one whose beat, bass line and way of the chords these are, as
 * in a song that comes back; -1: none of the eighteen, a band made by hand. (The control flow's: the lists are gone
 * through by name once) */
int fl_seq_band_now(void)
{
    static uint8_t beat[NRCP], line[NRCP], known;
    int i, r;
    if (!known)
        for (known = 1, r = 0; r < NRCP; r++) {
            beat[r] = (uint8_t)band_pick(0, RCP[r].beat);
            line[r] = (uint8_t)band_pick(1, RCP[r].line);
        }
    if (band_wait >= 0)
        return band_wait;
    for (i = -1; i < NRCP; i++) {
        int asked = i < 0;
        r = asked ? band_is : i;
        if (r >= 0 && FL.tr[FL_CHORDS].style == RCP[r].cs && ((asked && own_loop(FL_DRUMS)) || FL.tr[FL_DRUMS].style == beat[r]) &&
            ((asked && own_loop(FL_BASS)) || FL.tr[FL_BASS].style == line[r]))
            return r;
    }
    return -1;
}
#endif
static int band_undo(void)              /* REC held: 1 when it was about a band */
{
    band_snap now;
    int8_t is;
    if (band_wait >= 0) {                /* one waits: it does not come */
        band_wait = -1;
        FL.msg_fx = 1;
        say(FL_MSG_BANDBACK);
        return 1;
    }
    if (!band_back || FL.tr != band_tr)
        return 0;
    snap_get(&now);
    {
        const uint8_t *a = (const uint8_t *)&now, *b = (const uint8_t *)(band_back == 1 ? &band_got : &band_was);
        unsigned i;
        for (i = 0; i < sizeof now; i++)
            if (a[i] != b[i])
                return 0;                /* (changed by hand since: the band is the player's now) */
    }
    snap_put(band_back == 1 ? &band_was : &band_got);
    is = band_is;
    band_is = band_was_is;
    band_was_is = is;
    band_back = (uint8_t)(3 - band_back);
    if (band_back == 2) {
        FL.msg_fx = 0;
        say(FL_MSG_BANDBACK);
    } else {
        FL.msg_fx = (uint8_t)band_is;
        say(FL_MSG_NEWBAND);
    }
    return 1;
}
int fl_seq_band_bad(void)
{
    int r, bad = 0;
    for (r = 0; r < NRCP; r++)
        bad += !band_pick(0, RCP[r].beat) + !band_pick(1, RCP[r].line) + !band_pick(2, RCP[r].prog) + (kit_pick(RCP[r].kit) < 0);
    return bad;
}
const char *fl_seq_band_what(char *buf)
{
    char *d = put(buf, fl_eng_patch_name(FL_DRUMS, fl_eng_patch_now(FL_DRUMS)));
    d = put(d, ", ");
    if (FL.prog)
        put(d, fl_prog_get(FL.prog)->name);
    else
        put(d, fl_seq_style_name(FL_CHORDS));
    return buf;
}
static void transport(int32_t heard)
{
    int p;
    if (!FL.run) {
        if (FL.chain_n) {                /* a chain plays from its first place */
            chain_going = 0;
            if (FL.chain[0] != FL.sec)
                section_go(FL.chain[0], 0);
            FL.chain_at = 0;
            chain_bar0 = 0;
            chain_asked = 0;
        }
        band_in();
        start();
        return;
    }
    for (p = 0; p < FL_NPART; p++) {
        if (FL.tr[p].rec == 2)
            close_take(&FL.tr[p], heard, 0, 0);
        FL.tr[p].rec = 0;
    }
    FL.rec = 0;
    FL.closing = 0;
    FL.run = 0;
    FL.sec_next = 0;
    FL.fill = 0;
    if (band_wait >= 0) {                /* (2.2) a new band that waited for its line: in, for the next start */
        band_apply(band_wait);
        band_wait = -1;
    }
    chord_end(1);
    chord_end(2);
    fl_eng_release(-1, 1);               /* the loops' and the band's notes stop with the song: a note held for bars in
                                            a loop sang on after the stop for as long as it was held (minutes at 40) */
    fl_eng_release(-1, 2);
    eq_n = 0;                            /* (and the echoes on their way) */
    mv_stop_loops();
    prog_playing = -1;
    FL.prog_step = -1;
}
/* A host that leads (the VIBE FM in a DAW, or a MIDI clock into it): its tempo, its start and stop, and its bar lines.
 * Its tempo is the song's while it gives one, to the hundredth (the screen shows it whole); FMLOOP's own comes back
 * when it stops giving one. When it starts, the song starts at the host's place in the bar; when it stops, the song
 * stops. PLAY still works in between (stopped while the host plays, the song waits for PLAY). While both play, the
 * clock is held to the host's bar lines (to its beats when its bar is not FMLOOP's meter): a small gap is closed in
 * half a second by running up to an eighth faster or slower, a gap of more than a sixteenth (the host jumped) by
 * moving the song forward to the host's place. Sections still change when FMLOOP says: the host's bar lines are kept,
 * not its song position. pos: where the host is in its bar, in ticks, at the moment the next step of the clock plays
 * (-1: it gives no place, only play and tempo); bar: the host's bar, in ticks. */
static uint8_t host_on, host_run;
static uint16_t own_tempo;
void fl_seq_follow(int playing, float bpm, int32_t pos, int32_t bar)
{
    float b = bpm;
    if (!(bpm > 0.0f)) {                 /* no tempo from the host (any more): FMLOOP's own clock */
        if (host_on) {
            host_on = 0;
            clk_adj = 0;
            FL.tempo = own_tempo;
            tempo_apply();
        }
        host_run = 0;
        return;
    }
    if (!host_on) {
        host_on = 1;
        own_tempo = FL.tempo;
        host_run = 0;
    }
    b = b < 40.0f ? 40.0f : b > 240.0f ? 240.0f : b;
    FL.tempo = (uint16_t)(b + 0.5f);
    clk_inc = (uint32_t)(b * 760.8723f + 0.5f);     /* (as tempo_apply, from the host's tempo as it is) */
    spt = 2756.25f / b;
    lat_ticks = (int32_t)((float)FL.lat_ms * b * 0.016f);
    fl_eng_tempo(b);
    if (playing && !host_run && !FL.run)             /* the host starts: so does the song */
        transport(FL.tick - lat_ticks);
    else if (!playing && host_run && FL.run)         /* the host stops: so does the song */
        transport(FL.tick - lat_ticks);
    if (playing && !host_run && pos >= 0 && FL.run == 2 && FL.tick == 0)
        host_run = 2;                    /* (just started: put on the host's place below, straight away) */
    else
        host_run = (uint8_t)(playing != 0);
    if (playing && pos >= 0 && FL.run == 2 && b == bpm) {
        int32_t per = bar == FL.bar ? FL.bar : FL_PPQ, want = pos % per, have, e;   /* (another meter: its beats) */
        have = ((FL.tick % per) + per) % per;
        e = want - have;
        if (e >= per / 2)
            e -= per;
        else if (e < -per / 2)
            e += per;
        if (host_run == 2 || e > FL_PPQ / 4 || e < -FL_PPQ / 4) {   /* just started, or the host jumped: go there */
            if (e < 0)
                e += per;                /* (always forward: back would play the same notes again) */
            FL.tick += e;
            clk_adj = 0;
            host_run = 1;
        } else {                         /* close the gap in half a second (689 steps), an eighth faster at most */
            int32_t lim = (int32_t)(clk_inc >> 3), adj = (int32_t)((long long)e * 65536 / 689);
            clk_adj = adj > lim ? lim : adj < -lim ? -lim : adj;
        }
    } else
        clk_adj = 0;
}
/* KEEP: what was just played without REC becomes a layer, as if REC had been on */
static void keep(int32_t heard)
{
    int part = FL.part, got = 0;
    fl_track *T;
    uint32_t w = ring_w[part], i, count = w < RING_N ? w : RING_N;
    int32_t from, len;
    if (FL.run != 2 || FL.rec || !w) {
        say(FL_MSG_NOKEEP);
        return;
    }
    own();
    T = &FL.tr[part];
    if (T->bars && !T->takes) {          /* everything was taken back: this starts the loop anew */
        purge(T);
        T->n = 0;
        T->bars = 0;
    }
    if (T->bars) {
        len = (int32_t)T->bars * FL.bar;
        from = heard - len;
    } else {                             /* no loop yet: the phrase that led up to now (a rest of two bars ends it) */
        int32_t first = heard, o, bars;
        for (i = 0; i < count; i++) {
            const fl_mem *m = &ring[part][(w - 1u - i) % RING_N];
            if (m->tick > heard || first - m->tick > 2 * FL.bar || heard - m->tick > maxbars() * FL.bar)
                break;
            first = m->tick;
            got++;
        }
        if (!got) {
            say(FL_MSG_NOKEEP);
            return;
        }
        if (first < 0)
            first = 0;
        o = first - first % FL.bar;
        if (first - o > FL.bar - FL_PPQ / 4)
            o += FL.bar;
        bars = (heard - o + FL.bar / 2) / FL.bar;
        bars = clampi((int)bars, 1, maxbars());
        T->bars = (uint8_t)bars;
        len = bars * FL.bar;
        from = first - 1;
        got = 0;
    }
    T->fresh = 1;
    for (i = 0; i < count; i++) {
        const fl_mem *m = &ring[part][(w - count + i) % RING_N];
        fl_ev e;
        int32_t dur;
        if (m->tick <= from || m->tick > heard)
            continue;
        if (T->fresh)
            take_begin(T);
        dur = m->dur ? m->dur : heard - m->tick;
        e.at = (uint16_t)(quantise(((m->tick < 0 ? 0 : m->tick) % len)) % len);
        e.len = (uint16_t)clampi((int)dur, 30, 60000);
        e.note = m->note;
        e.vel = m->vel;
        e.take = T->take;
        e.flags = m->flags;
        if (ev_insert(T, &e) < 0)
            break;
        got++;
    }
    if (!got) {
        if (!T->n)
            T->bars = 0;
        say(FL_MSG_NOKEEP);
        return;
    }
    ring_w[part] = 0;                    /* kept once, not twice */
    T->done = -1;
    recount(T);
    say(FL_MSG_KEPT);
}
static void undo(int32_t heard)
{
    fl_track *T = &FL.tr[FL.part];
    int i;
    if (!FL.rec && band_undo())          /* (2.2) after a NEW: the band before it */
        return;
    if (FL.rec) {                        /* held while recording: the recording stops, and what it made is taken back */
        if (FL.run == 1) {
            rec_toggle(heard);
            return;
        }
        if (T->rec == 2)
            close_take(T, heard, 0, 0);
        T->rec = 0;
        FL.rec = 0;
        FL.closing = 0;
    }
    if (T->undo) {
        own();
        T = &FL.tr[FL.part];
    }
    switch (T->undo) {
    case 1:
        for (i = 0; i < T->n; i++)
            if (T->ev[i].take == T->take)
                T->ev[i].flags |= FL_EV_HIDE;
        T->undo = 2;
        say(FL_MSG_UNDO);
        break;
    case 2:
        for (i = 0; i < T->n; i++)
            if (T->ev[i].take == T->take)
                T->ev[i].flags &= (uint8_t)~FL_EV_HIDE;
        T->undo = 1;
        say(FL_MSG_REDO);
        break;
    case 3:
        for (i = 0; i < T->n; i++)
            T->ev[i].flags &= (uint8_t)~FL_EV_HIDE;
        T->bars = T->bars_was;
        T->undo = 0;
        T->done = -1;
        say(FL_MSG_BACK);
        break;
#ifndef FL_VIBE
    case 4:                              /* (FM-1 2.3) what the erase head took */
        for (i = 0; i < T->n; i++)
            T->ev[i].flags &= (uint8_t)~FL_EV_HIDE;
        T->undo = 1;
        say(FL_MSG_ERASEBACK);
        break;
#endif
    default:
        say(FL_MSG_NOUNDO);
        break;
    }
    recount(T);
}
static void wipe(int p, int quiet)
{
    fl_track *T = &FL.tr[p];
    int i;
    if (!T->bars && T->rec != 2) {
        if (!quiet)
            say(FL_MSG_NOUNDO);
        return;
    }
    own();
    T = &FL.tr[p];
    band_back = 0;                       /* (REC held brings the loop back now, not a band) */
    if (T->undo == 2)
        purge(T);
#ifndef FL_VIBE
    else if (T->undo == 4)               /* (FM-1 2.3: what the erase head took, the same: the loop comes back without it) */
        purge(T);
#endif
    for (i = 0; i < T->n; i++)
        T->ev[i].flags |= FL_EV_HIDE;
    T->bars_was = T->bars;
    T->bars = 0;
    T->takes = 0;
    T->undo = T->bars_was ? 3 : 0;
    if (!T->bars_was)
        T->n = 0;
    T->rec = 0;
    if (p == FL.part)                    /* (a first loop that was closing is gone: REC must not end the next one as if
                                            it were that, leaving it unclosed, its notes kept to come back later) */
        FL.closing = 0;
    if (FL.rec && p == FL.part)
        arm(T);
    if (p == FL_CHORDS)
        chord_end(1);
    fl_eng_release(p, 1);                /* (its notes that are sounding go with it) */
    if (!quiet)
        say(FL_MSG_WIPED);
}
static void latch_off(void)             /* the lead's keys latched no more: what is held plays on */
{
    int k;
    FL.latch = 0;
    lk_n = 0;
    for (k = 0; k < FL_NKEY; k++)
        if (lk_keys >> k & 1u) {
            lk_set(held[k].note, held[k].frame, 1);
            if (held[k].extra)
                lk_set(held[k].extra, 0, 1);
        }
}
#ifdef FL_VIBE
/* (VIBE 2.10.2) STOP while the song stands: what still sounds ends, a key that is down too (its style played on for as long
 * as it was held), or one whose end never came. The keys that only change something stay: an effect's, a move's */
void fl_seq_hush(uint32_t ms)
{
    int k;
    if (FL.latch)
        latch_off();
    for (k = 0; k < FL_NKEY; k++)
        if (held[k].role == R_NOTE || held[k].role == R_CHORD || held[k].role == R_DRUM || held[k].role == R_ROLL)
            fl_seq_key(k, 0, ms);
    fl_eng_all_off(-1);
}
#endif
static void reset_latched(void)
{
    int p;
    latch_off();
    FL.fx_latch = 0;
    FL.fx_held = 0;
    FL.fx_focus = 0;
    fx_apply();
    FL.mods_latch = 0;
    FL.mods_held = 0;
    FL.moves_latch = 0;
    FL.moves_held = 0;
    for (p = 0; p < FL_NPART; p++)
        FL.tr[p].oct = HOME_OCT[p];
    roll_period = 0;
    roll_key = -1;
    chain_clear(1);
    say(FL_MSG_RESET);
}
/* ------------------------------------------------------------------ SPACE --- */
/* the spaces PRESETS turns through: TIME REPEATS SIZE SHIMMER, TONE WOBBLE DUCK ROOM TONE */
static const struct { const char *name; uint8_t v[FL_NSPACE]; } SPPRE[FL_NSPPRE] = {
    {"AS MADE", {3, 5, 6, 0, 5, 0, 0, 5}},
    {"SLAPBACK", {0, 1, 3, 0, 7, 0, 0, 6}},          /* one quick repeat, a small bright room: rockabilly, chip leads */
    {"DUB", {3, 8, 6, 0, 2, 3, 4, 4}},               /* long dark repeats that dip under the lead */
    {"TAPE", {2, 6, 4, 0, 3, 8, 2, 3}},              /* a worn tape echo: its repeats bend */
    {"CATHEDRAL", {4, 3, 10, 2, 5, 0, 3, 6}},
    {"SHIMMER", {5, 4, 8, 8, 6, 2, 5, 8}},           /* the room climbs in octaves behind the music */
    {"UNDERWATER", {1, 7, 7, 0, 0, 10, 0, 0}},
    {"CLEAR ARPS", {3, 4, 5, 0, 6, 0, 10, 6}},       /* the echo only in the gaps between the lead's notes */
};
const char *fl_seq_space_pre(int i) { return i >= 0 && i < FL_NSPPRE ? SPPRE[i].name : "OWN"; }
static int space_is(int pre)
{
    int k;
    for (k = 0; k < FL_NSPACE && FL.space[k] == SPPRE[pre].v[k]; k++)
        ;
    return k == FL_NSPACE;
}
int fl_seq_space_n(int k)
{
    return k < FL_NSPACE ? fl_eng_space_n(k) : k < FL_NSPACE + FL_NPART ? 11 : FL_SP_ROOMONLY + 1;
}
static void send_apply(int p)           /* a part's ECHO and ROOM sends (5: as the sound was made), ROOM ONLY */
{
    int e = FL.space[FL_NSPACE + p], r = FL.space[FL_NSPACE + FL_NPART + p];
    fl_eng_send(p, 0, (float)e * (1.0f / FL_SP_SEND_HOME));
    fl_eng_send(p, 1, r >= FL_SP_ROOMONLY ? 2.0f : (float)r * (1.0f / FL_SP_SEND_HOME));
    fl_eng_dry(p, r >= FL_SP_ROOMONLY ? 0.0f : 1.0f);
}
static void space_apply(void)
{
    int k;
    for (k = 0; k < FL_NSPACE; k++)
        fl_eng_space(k, FL.space[k]);
    for (k = 0; k < FL_NPART; k++)
        send_apply(k);
}
static void sends_home(void)
{
    memset(FL.space + FL_NSPACE, FL_SP_SEND_HOME, 2 * FL_NPART);
}
static uint8_t sp_base;                  /* the preset the values were last chosen from (OWN is that one, changed) */
static void space_named(void)           /* the preset the values are, or OWN */
{
    int k;
    FL.space_pre = FL_NSPPRE;
    for (k = 0; k < FL_NSPPRE; k++)
        if (space_is(k))
            FL.space_pre = (uint8_t)k;
}
static void space_set(int pre)
{
    memcpy(FL.space, SPPRE[pre].v, FL_NSPACE);
    FL.space_pre = sp_base = (uint8_t)pre;
    space_apply();
}
static void space_turn(int e, int d)    /* SPACE: SELECT the row of four, the knobs its values, PRESETS a space */
{
    if (e == FL_E_SELECT)
        FL.space_row = (uint8_t)clampi(FL.space_row + d, 0, FL_NSPV / 4 - 1);
#ifdef FL_VIBE
    else if (e == FL_E_PRESET && d <= -FL_NSPPRE)    /* (a click on the last one, on the screen: the first) */
        space_set(0);
#endif
    else if (e == FL_E_PRESET)           /* (from OWN, the first click either way: the preset it was made from) */
        space_set(FL.space_pre >= FL_NSPPRE ? sp_base : clampi(FL.space_pre + (d > 0 ? 1 : -1), 0, FL_NSPPRE - 1));
    else if (e >= FL_E_K1) {
        int k = FL.space_row * 4 + (e - FL_E_K1);
        FL.space[k] = (uint8_t)clampi(FL.space[k] + d, 0, fl_seq_space_n(k) - 1);
        FL.space_k = (uint8_t)k;
        if (k < FL_NSPACE) {
            fl_eng_space(k, FL.space[k]);
            space_named();
        } else
            send_apply((k - FL_NSPACE) % FL_NPART);
    }
}
static void new_song(void)
{
    int p;
    band_offer = 0;                      /* (a new song is silent until something is put in it) */
    band_wait = -1;
    band_back = 0;
    own();
    for (p = 0; p < FL_NPART; p++) {
        wipe(p, 1);
        FL.tr[p].style = 0;
        FL.tr[p].mute = 0;
    }
    if (FL.tr != sec_tr[0]) {            /* what is left (loops that REC held brings back) is section A, the only one */
        memcpy(sec_tr[0], FL.tr, sizeof sec_tr[0]);
        FL.tr = sec_tr[0];
    }
    FL.sec = 0;
    FL.sec_own = 1;
    sec_lost = 0;
    FL.sec_last = 1;
    FL.sec_next = 0;
    FL.fill = 0;
    memset(FL.sec_prog, 0, sizeof FL.sec_prog);
    FL.prog = 0;
    FL.chain_n = 0;
    sval_home();
    dice_home();                         /* (a new song improvises on nothing, and has the echo and room it came with) */
    sends_home();
    space_set(0);
    reset_latched();
    FL.edit = 0;
    say(FL_MSG_NEW);
}
static int nstyle(int part)
{
    return part == FL_DRUMS ? fl_nbeat() : part == FL_BASS ? fl_nline() : part == FL_CHORDS ? FL_NCSTYLE : FL_NLSTYLE;
}
/* the style page (ARP held): SELECT the style (OFF or BLOCK first), K1..K4 its values */
int fl_seq_style_engine(int part)
{
    return part == FL_CHORDS || part == FL_LEAD ? seng(part == FL_CHORDS, FL.tr[part].style) : FL_SE_NONE;
}
const uint8_t *fl_seq_style_vals(int part) { return sval(part == FL_CHORDS, FL.tr[part].style); }
/* the style page's picture: step i (0..15) of what the part's arpeggio style plays, as a place among *n notes (low to
 * high), or -1 for a rest; SHAPES over its whole phrase */
int fl_seq_style_step(int part, int i, int *n)
{
    int e = fl_seq_style_engine(part), semi, twice, k, idx;
    const uint8_t *v = fl_seq_style_vals(part);
    switch (e) {
    case FL_SE_SHAPE: {
        int32_t P = 16 << (v[2] > 2 ? 2 : v[2]);
        *n = 8;
        return fl_shape_pick(v[0], 8, (int32_t)i * P / 16, P, &semi, &twice);
    }
    case FL_SE_EUCLID:
        *n = 8;
        for (k = 0, idx = 0; k < i; k++)
            idx += fl_euclid_hit(v[0] + 1, v[1] + 2, v[2], k);
        return fl_euclid_hit(v[0] + 1, v[1] + 2, v[2], i) ? idx % 8 : -1;
    case FL_SE_PATTERN: {
        fl_cplay d;
        int L = v[0] + 2, j = i % L;
        uint32_t pl;
        memset(&d, 0, sizeof d);
        d.part = (uint8_t)part;
        d.chords = part == FL_CHORDS;
        d.style = FL.tr[part].style;
        if (part == FL_LEAD && lp.on) {
            d.n = lp.n;
            memcpy(d.notes, lp.notes, sizeof d.notes);
        }
        pl = pat_lane(&d, L);
        *n = 3 * (1 + (v[2] & 3));
        if (v[3] && j && dice_hit(pl, 1, (uint32_t)j, (uint32_t)v[3] * 2621u))
            return -1;
        return fl_pattern_pick(dice_u16(pl, 0, (uint32_t)j), *n);
    }
    default:
        *n = 4 * (1 + (v[2] & 3));
        if (v[0] != FL_OR_WALK)
            return fl_order_pick(v[0], *n, (uint32_t)i, (uint32_t)(i * 40503));
        for (k = 1, idx = 0; k <= i; k++)
            idx = fl_walk_step(idx, *n, dice_u16(0x57414Bu, 0, (uint32_t)k));
        return idx;
    }
}
int fl_seq_style_row(int part) { return FL_SE_ARPLIKE(fl_seq_style_engine(part)) ? FL.style_row : FL_ROW_VALUES; }

/* ---- the user arps, U1..U8: the machine's (fl_seq.h), kept with ARP held and SAVE ---- */
fl_uslot fl_bank[FL_NUSER];
uint32_t fl_bank_gen;
static uint8_t bank_next;               /* where an arp goes when all eight hold one: round from the first */
static int umap(int k, int chords)      /* the style slot k plays on this part (-1: one this part has not) */
{
    const fl_uslot *u = &fl_bank[k];
    int e;
    if (!u->used)
        return -1;
    if (!u->chords == !chords)
        return u->base;
    e = fl_style_engine(u->chords, u->base);
    switch (e) {                         /* (the four values mean the same on both parts: a style of the same kind) */
    case FL_SE_ARP:
        if (u->base == (u->chords ? FL_CS_CHIP : FL_LS_CHIP))
            return chords ? FL_CS_CHIP : FL_LS_CHIP;
        return chords ? FL_CS_ARP : FL_LS_ARP;
    case FL_SE_SHAPE: return chords ? FL_CS_SHAPES : FL_LS_SHAPES;
    case FL_SE_EUCLID: return chords ? FL_CS_EUCLID : FL_LS_EUCLID;
    case FL_SE_PATTERN: return chords ? FL_CS_PATTERN : FL_LS_PATTERN;
    default: return -1;                  /* (the strokes: the lead has none) */
    }
}
static int uoffer(int chords, uint8_t *list)    /* the slots this part can play, in order */
{
    int k, n = 0;
    for (k = 0; k < FL_NUSER; k++)
        if (umap(k, chords) >= 0)
            list[n++] = (uint8_t)k;
    return n;
}
static void uslot_apply(int part, int k)        /* the song takes slot k: its own copy, with its rows and figure (the
                                                   part's other styles keep theirs) */
{
    int ch = part == FL_CHORDS;
    const fl_uslot *u = &fl_bank[k];
    fl_ucopy *c = &FL.ust[ch][k];
    c->base = (uint8_t)umap(k, ch);
    c->len = u->len;
    c->lane = u->lane;
    memcpy(c->v, u->v, 4);
    memcpy(c->row, u->row, sizeof c->row);
    memcpy(c->semi, u->semi, 16);
    memcpy(c->from, u->from, 16);
    own();
    FL.tr[part].style = (uint8_t)(FL_USTYLE + k);
    mu_home(ch, FL_USTYLE + k);
}
/* ARP held, SAVE: the part's arp as it plays now into the slot it plays, or the first free one (all eight full: round
 * from U1). PATTERN keeps its run (the dice it came from), MUTATE its figure; the song then plays that slot */
static void keep_arp(void)
{
    int part = FL.part, ch = part == FL_CHORDS, st = FL.tr[part].style, k;
    fl_uslot *u;
    if ((part != FL_CHORDS && part != FL_LEAD) || seng(ch, st) == FL_SE_NONE) {
        say(FL_MSG_ARPNOKEEP);
        return;
    }
    if (ucopy(ch, st))
        k = st - FL_USTYLE;
    else {
        for (k = 0; k < FL_NUSER && fl_bank[k].used; k++)
            ;
        if (k == FL_NUSER) {
            k = bank_next;
            bank_next = (uint8_t)((k + 1) % FL_NUSER);
        } else
            bank_next = 0;               /* (2.2: once the eight are full again, from U1) */
    }
    u = &fl_bank[k];
    u->used = 1;
    u->chords = (uint8_t)ch;
    u->base = (uint8_t)base_style(ch, st);
    memcpy(u->v, sval(ch, st), 4);
    memcpy(u->row[0], arow(ch, st, FL_ROW_FEEL), 4);
    memcpy(u->row[1], arow(ch, st, FL_ROW_ECHO), 4);
    u->len = 0;
    u->lane = 0;
    if (seng(ch, st) == FL_SE_PATTERN) {
        fl_cplay d;
        memset(&d, 0, sizeof d);
        d.part = (uint8_t)part;
        d.chords = (uint8_t)ch;
        d.style = (uint8_t)st;
        if (part == FL_LEAD && lp.on) {
            d.n = lp.n;
            memcpy(d.notes, lp.notes, sizeof d.notes);
        }
        u->len = (uint8_t)(u->v[0] + 2);
        u->lane = pat_lane(&d, u->len);
        if (!u->lane)
            u->lane = 1;
    }
    if (mu[ch].st != st)                 /* MUTATE's figure as it has drifted to (in this style) */
        mu_home(ch, st);
    memcpy(u->semi, mu[ch].semi, 16);
    memcpy(u->from, mu[ch].from, 16);
    fl_bank_gen++;
    uslot_apply(part, k);
    FL.msg_fx = (uint8_t)k;
    say(FL_MSG_ARPKEPT);
}
/* the bank as bytes: "UB", its version, the count, then each slot's 52 */
int fl_seq_bank_save(uint8_t *b, int max)
{
    int k, n = 0;
    if (max < FL_BANK_MAX)
        return 0;
    b[n++] = 'U'; b[n++] = 'B'; b[n++] = 1; b[n++] = FL_NUSER;
    for (k = 0; k < FL_NUSER; k++) {
        const fl_uslot *u = &fl_bank[k];
        b[n++] = u->used; b[n++] = u->chords; b[n++] = u->base; b[n++] = u->len;
        memcpy(b + n, u->v, 4);
        n += 4;
        memcpy(b + n, u->row, 8);
        n += 8;
        b[n++] = (uint8_t)u->lane; b[n++] = (uint8_t)(u->lane >> 8);
        b[n++] = (uint8_t)(u->lane >> 16); b[n++] = (uint8_t)(u->lane >> 24);
        memcpy(b + n, u->semi, 16);
        n += 16;
        memcpy(b + n, u->from, 16);
        n += 16;
    }
    return n;
}
int fl_seq_bank_load(const uint8_t *b, int n)  /* (a slot that does not fit this version: empty) */
{
    int k, i, cnt;
    if (n < 4 || b[0] != 'U' || b[1] != 'B' || b[2] != 1)
        return 0;
    cnt = b[3];
    if (4 + cnt * 52 > n)
        return 0;
    memset(fl_bank, 0, sizeof fl_bank);
    for (k = 0; k < cnt && k < FL_NUSER; k++) {
        const uint8_t *s = b + 4 + k * 52;
        fl_uslot *u = &fl_bank[k];
        int ok = s[0] == 1 && s[1] <= 1 && s[2] < (s[1] ? FL_NCSTYLE : FL_NLSTYLE), e;
        if (!ok)
            continue;
        e = fl_style_engine(s[1], s[2]);
        ok &= e != FL_SE_NONE;           /* (BLOCK, OFF: no arp is kept as those) */
        for (i = 0; i < 4; i++)
            ok &= s[4 + i] < fl_style_n(e, i);
        for (i = 0; i < 4; i++)
            ok &= s[8 + i] < fl_row_n(FL_ROW_FEEL, i) && s[12 + i] < fl_row_n(FL_ROW_ECHO, i);
        for (i = 0; i < 16; i++)
            ok &= (int8_t)s[20 + i] >= -24 && (int8_t)s[20 + i] <= 24 && s[36 + i] < 16;
        if (!ok)
            continue;
        u->used = 1;
        u->chords = s[1];
        u->base = s[2];
        u->len = s[3];
        memcpy(u->v, s + 4, 4);
        memcpy(u->row, s + 8, 8);
        u->lane = (uint32_t)s[16] | (uint32_t)s[17] << 8 | (uint32_t)s[18] << 16 | (uint32_t)s[19] << 24;
        memcpy(u->semi, s + 20, 16);
        memcpy(u->from, s + 36, 16);
    }
    return 1;
}
/* HOME held on the DICE page: not only the parts' IMPROVISE but every style's DICE and PATTERN's SPICE (the song's own
 * kept arps too) and both parts' MUTATE, at 0: one press and nothing random is left (EUCLID's fourth knob is RATE) */
static void dice_styles_off(void)
{
    int c, st;
    for (c = 0; c < 2; c++) {
        for (st = 0; st < FL_NSTYLE_MAX + FL_NUSER; st++) {
            int s2 = st < FL_NSTYLE_MAX ? st : FL_USTYLE + st - FL_NSTYLE_MAX, e = seng(c, s2);
            if (e == FL_SE_RHYTHM || e == FL_SE_ARP || e == FL_SE_SHAPE || e == FL_SE_PATTERN)
                sval(c, s2)[3] = 0;
        }
        FL.arow[c][0][FL_AF_MUTATE] = 0;
        for (st = 0; st < FL_NUSER; st++)
            FL.ust[c][st].row[0][FL_AF_MUTATE] = 0;
        mu_home(c, FL.tr[c ? FL_CHORDS : FL_LEAD].style);
    }
}
static void style_pick(int d)           /* ARP held, SELECT: the machine's styles, then the kept arps this part can play */
{
    fl_track *T = &FL.tr[FL.part];
    int ch = FL.part == FL_CHORDS, ns = nstyle(FL.part), nu = 0, to, i, k = -1;
    uint8_t list[FL_NUSER];
    if (FL.part == FL_CHORDS || FL.part == FL_LEAD) {
        nu = uoffer(ch, list);
        if (ucopy(ch, T->style))
            k = T->style - FL_USTYLE;
    }
    if (k >= 0) {
        int below = 0, on = 0;
        for (i = 0; i < nu; i++) {
            below += list[i] < k;
            on |= list[i] == k;
        }
        to = ns + below + (on || d < 0 ? d : d - 1);    /* (a slot no longer offered: between its neighbours) */
    } else
        to = T->style + d;
    to = clampi(to, 0, ns + nu - 1);
    if (to >= ns) {
        if (list[to - ns] != k)
            uslot_apply(FL.part, list[to - ns]);
    } else if (to != T->style || k >= 0) {
        own();
        T->style = (uint8_t)to;
    }
}
static void style_turn(int e, int d)
{
    fl_track *T = &FL.tr[FL.part];
    int eng = fl_seq_style_engine(FL.part), k = e - FL_E_K1, row = fl_seq_style_row(FL.part);
    if (e == FL_E_PRESET) {              /* the row of knobs: the style's own, FEEL, ECHO (the arpeggio's kin only) */
        FL.style_row = (uint8_t)(FL_SE_ARPLIKE(eng) ? clampi(row + d, 0, FL_NROW - 1) : FL_ROW_VALUES);
        say(FL_MSG_ROW);
    } else if (e == FL_E_SELECT) {       /* (on any row: SELECT is the style) */
        style_pick(d);
        say(FL_MSG_STYLE);
    } else if (row != FL_ROW_VALUES) {
        uint8_t *v = arow(FL.part == FL_CHORDS, T->style, row);
        v[k] = (uint8_t)clampi(v[k] + d, 0, fl_row_n(row, k) - 1);
        FL.msg_fx = (uint8_t)(k | row << 2);
        say(FL_MSG_SVAL);
    } else if (eng != FL_SE_NONE) {
        uint8_t *v = sval(FL.part == FL_CHORDS, T->style);
        v[k] = (uint8_t)clampi(v[k] + d, 0, fl_style_n(eng, k) - 1);
        FL.msg_fx = (uint8_t)k;
        say(FL_MSG_SVAL);
    }
}
static void style_off(void)
{
    fl_track *T = &FL.tr[FL.part];
    if ((FL.part == FL_CHORDS || FL.part == FL_LEAD) && !ucopy(FL.part == FL_CHORDS, T->style))
        fl_style_home(FL.part == FL_CHORDS, T->style, sval(FL.part == FL_CHORDS, T->style));
    if (T->style) {
        own();
        FL.tr[FL.part].style = 0;
    }
    say(FL_MSG_STYLE);
}

static void ed_pick_near(void);
static void edit_open(void);
static void edit_delete(void);
static void edit_undelete(void);
static int32_t save_heard;              /* where the song was when KEEP went down: a tap keeps the pass before it */
static void btn_down(int b, uint32_t ms, int32_t heard)
{
    bdown |= 1u << b;
    bfired &= ~(1u << b);
    b_ms[b] = ms;
    switch (b) {
    case FL_B_FX:
        FL.fx_layer = 1;
        break;
#ifndef FL_VIBE
    case FL_B_REC:                       /* (FM-1 2.3) with FX held: the erase head, while REC is down */
        if (FL.fx_layer && !FL.edit) {
            bfired |= 1u << FL_B_REC;    /* (not a tap when it comes up, not TAKE BACK held) */
            erase_down();
        }
        break;
#endif
    case FL_B_SEL:
    case FL_B_ENV:
    case FL_B_LFO:
    case FL_B_EDIT:
        if (FL.seq_held) {               /* SEQ is held: A, B, C and FILL */
            bfired |= 1u << FL_B_SEQ;    /* (SEQ was held for this: letting it go is not a tap) */
            sec_press |= 1u << b;
            if (b == FL_B_EDIT) {
                fill_ask();
                say(FL_MSG_FILL);
            } else {                     /* the first: to that section (and an old chain lets go); more: a chain */
                if (!chain_new_n) {
                    chain_clear(1);
                    section_ask(b - FL_B_SEL);
                }
                if (chain_new_n < FL_CHAIN)
                    chain_new[chain_new_n++] = (uint8_t)(b - FL_B_SEL);
                if (chain_new_n > 1)
                    say(FL_MSG_CHAIN);
            }
            break;
        }
        sec_press &= ~(1u << b);
        if (FL.part != b - FL_B_SEL) {
            part_select(b - FL_B_SEL, heard);
            sel_new |= 1u << b;
            if (FL.edit)                 /* the editor follows the part */
                ed_pick_near();
        } else
            sel_new &= ~(1u << b);
        break;
    case FL_B_PLAY:                      /* (2.2) from a stop the song starts as PLAY goes down; while it runs, a tap
                                            stops it as PLAY comes up, and held it brings in a new band (holds) */
        play_went = !FL.run;
        if (play_went)
            transport(heard);
        break;
    case FL_B_SAVE:                      /* a tap keeps (when it comes up), held opens the note editor */
        save_heard = heard;
        if (bdown >> FL_B_ARP & 1u) {    /* ARP held: the arp, in a user slot */
            bfired |= 1u << FL_B_ARP | 1u << FL_B_SAVE;
            keep_arp();
        }
        break;
    case FL_B_SEQ:
        FL.seq_held = 1;
        break;
    case FL_B_HOME:
        if (FL.seq_held)
            bfired |= 1u << FL_B_SEQ;
        if (bdown >> FL_B_ARP & 1u) {    /* ARP held: the part plays as it is played (its style off), and the style's
                                            values are as they came */
            bfired |= 1u << FL_B_ARP | 1u << FL_B_HOME;
            if (fl_seq_style_row(FL.part) != FL_ROW_VALUES) {    /* on FEEL or ECHO: that row as it came */
                int ch = FL.part == FL_CHORDS;
                fl_row_home(FL.style_row, arow(ch, FL.tr[FL.part].style, FL.style_row));
                if (FL.style_row == FL_ROW_FEEL)
                    mu_home(ch, FL.tr[FL.part].style);
                say(FL_MSG_ROWHOME);
            } else
                style_off();
        }
        break;
    case FL_B_GLO:                       /* the main page, SETUP, DICE, SPACE, and round again */
        FL.setup = (uint8_t)((FL.setup + 1) % 4);
        break;
    case FL_B_OCTDN:
    case FL_B_OCTUP:
        if (FL.part != FL_DRUMS)
            FL.tr[FL.part].oct = (int8_t)clampi(FL.tr[FL.part].oct + (b == FL_B_OCTUP ? 1 : -1), -3, 3);
        say(FL_MSG_OCT);
        break;
    default:
        break;
    }
}
static void mute_flip(int p)            /* a part asleep, or awake again (its button again; the DAW's mute) */
{
    fl_track *T = &FL.tr[p];
    own();
    T->mute ^= 1;
    if (T->mute) {
        if (p == FL_CHORDS) {
            chord_end(1);
            chord_end(2);
        }
        fl_eng_release(p, 1);            /* asleep: its long notes do not sing on */
        fl_eng_release(p, 2);
    }
    if (p == FL.part)                    /* (the message tells of the chosen part; the DAW may mute another) */
        say(FL_MSG_MUTE);
}
static void btn_up(int b, uint32_t ms, int32_t heard)
{
    int fired = (int)(bfired >> b & 1u);
    fl_track *T;
    bdown &= ~(1u << b);
    switch (b) {
    case FL_B_FX:
        FL.fx_layer = 0;                 /* an effect whose key is still down stays until the key comes up */
        break;
    case FL_B_SEQ:
        FL.seq_held = 0;
        if (chain_new_n > 1) {           /* sections tapped in order: they play as a chain */
            memcpy(FL.chain, chain_new, chain_new_n);
            FL.chain_n = chain_new_n;
            FL.chain_at = 0;
            chain_asked = chain_going = 0;
            if (FL.chain[0] == FL.sec && !FL.sec_next) {     /* in its first section already: from this time round */
                int len = fl_seq_sec_bars();
                chain_bar0 = FL.run == 2 && FL.tick > 0 ? FL.tick / FL.bar / len * len : 0;
            }
            say(FL_MSG_CHAIN);
        }
        chain_new_n = 0;
        if (!fired && ms - b_ms[b] < 500u)       /* a tap (held longer with nothing pressed: only a look) */
            section_swap();
        break;
    case FL_B_SEL:
    case FL_B_ENV:
    case FL_B_LFO:
    case FL_B_EDIT:
        if (sec_press >> b & 1u) {       /* it was a section's button */
            sec_press &= ~(1u << b);
            break;
        }
        if (!fired && !(sel_new >> b & 1u))      /* the chosen part's button again: asleep, awake */
            mute_flip(b - FL_B_SEL);
        break;
    case FL_B_REC:
#ifndef FL_VIBE
        if (FL.erase) {
            erase_up();
            break;
        }
#endif
        if (!fired) {
            if (FL.edit)
                edit_delete();
            else
                rec_toggle(heard);
        }
        break;
    case FL_B_PLAY:
        if (!fired && !play_went && FL.run)
            transport(heard);
        play_went = 0;
        break;
    case FL_B_SAVE:
        if (!fired) {
            if (FL.edit) {
                FL.edit = 0;
                say(FL_MSG_EDIT);
            } else
                keep(save_heard);
        }
        break;
    case FL_B_ARP:
        if (!fired && FL.part == FL_LEAD && lead_on() && lk_keys) {      /* with the lead's keys held: they stay on
                                                                            after they are let go (again: no more) */
            if (FL.latch)
                latch_off();
            else
                FL.latch = 1;
            say(FL.latch ? FL_MSG_KEYSLATCH : FL_MSG_UNLATCH);
        } else if (!fired) {
            own();
            T = &FL.tr[FL.part];
            T->style = (uint8_t)((base_style(FL.part == FL_CHORDS, T->style) + 1) % nstyle(FL.part));
            say(FL_MSG_STYLE);
        }
        break;
    case FL_B_HOME:
        if (!fired) {
            if (FL.edit && !FL.fx_focus && !FL.setup)    /* the note editor: done */
                FL.edit = 0;
            else if (FL.fx_focus) {      /* an effect key is held: that key as it came */
                fx_home(FL.fx_focus - 1);
                fx_apply();
                FL.msg_fx = (uint8_t)(FL.fx_focus - 1);
                say(FL_MSG_ASNEW);
            } else if (FL.setup)
                FL.setup = 0;
            else
                reset_latched();
        }
        break;
    default:
        break;
    }
}
static void holds(uint32_t now, int32_t heard)
{
    int b;
    FL.style_page = (uint8_t)((bdown & bfired) >> FL_B_ARP & 1u);   /* ARP held a moment, or a knob turned with it */
    for (b = 0; b < FL_NB; b++) {
        uint32_t t = now - b_ms[b];
        if (!(bdown >> b & 1u) || (bfired >> b & 1u))
            continue;
        if (b == FL_B_REC && t >= 600u) {
            bfired |= 1u << b;
            if (FL.edit)
                edit_undelete();
            else
                undo(heard);
        } else if (b == FL_B_SAVE && t >= 600u) {
            bfired |= 1u << b;
            if (FL.edit)
                FL.edit = 0;
            else
                edit_open();
        } else if (b >= FL_B_SEL && b <= FL_B_EDIT && t >= 800u && !(sec_press >> b & 1u)) {
            bfired |= 1u << b;
            wipe(b - FL_B_SEL, 0);
        } else if (b == FL_B_ARP && t >= 300u) {     /* ARP held a moment: its page (letting it go is not a tap) */
            bfired |= 1u << b;
        } else if (b == FL_B_PLAY && t >= 800u) {    /* (2.2) PLAY held: a new band */
            bfired |= 1u << b;
            band_new(now);
        } else if (b == FL_B_HOME && t >= 2000u && FL.setup == 3) {  /* SPACE: the echo and room as they came */
            bfired |= 1u << b;
            sends_home();
            space_set(0);
            say(FL_MSG_SPACENEW);
        } else if (b == FL_B_HOME && t >= 2000u && FL.setup == 2) {  /* DICE: every part plays its loop as played */
            bfired |= 1u << b;
            memset(FL.imp, 0, sizeof FL.imp);
            dice_styles_off();
            say(FL_MSG_ASPLAYED);
        } else if (b == FL_B_HOME && t >= 2000u && !FL.setup) {   /* (on SETUP, HOME is BACK only: a long press
                                                             * there must not wipe the song) */
            bfired |= 1u << b;
            if (FL.seq_held)                     /* with SEQ: only this section keeps its loops */
                section_only();
            else if (FL.fx_layer || FL.fx_focus) {    /* with FX: all sixteen effect keys as they came, and nothing else */
                int k;
                for (k = 0; k < FL_NFXKEY; k++)
                    fx_home(k);
                fx_apply();
                say(FL_MSG_FXNEW);
            } else if (FL.last_song && !fl_seq_has_loops())
                FL.want_last = 1;        /* a song with nothing in it: the one kept from before, back (the app's) */
            else
                new_song();
        }
    }
}

/* The meter can change only while the song has no loops: a loop is so many bars long, and each of its notes has its
 * place in those bars. What could still be brought back (a wiped loop, the sections given up) is let go for the same
 * reason. The song begins its bar again, and a count its count. */
static int notes_of(const fl_track *T);
static void meter_apply(void) { FL.bar = (int32_t)fl_meter_get(FL.meter)->steps * FL_STEP; }
static void meter_set(int m)
{
    int s, p;
    m = clampi(m, 0, FL_NMETER - 1);
    if (m == FL.meter)
        return;
    for (s = 0; s < FL_NSEC; s++)
        for (p = 0; p < FL_NPART; p++) {
            const fl_track *T = &sec_tr[s][p];
            if ((FL.sec_own >> s & 1u) && (T->bars || (T->rec == 2 && notes_of(T)))) {
                say(FL_MSG_NOMETER);
                return;
            }
        }
    for (s = 0; s < FL_NSEC; s++)
        for (p = 0; p < FL_NPART; p++) {
            fl_track *T = &sec_tr[s][p];
            T->n = 0;
            T->takes = T->undo = T->bars_was = T->full = 0;
            T->origin = 0;
            T->done = -1;
        }
    sec_lost = 0;
    FL.meter = (uint8_t)m;
    meter_apply();
    if (FL.run == 1)
        FL.tick = -(int32_t)FL.countin * FL.bar;
    else if (FL.run == 2) {
        start_reset();
        FL.tick = 0;
        FL.fill = 0;
    }
}
static void set_change(int row, int d)
{
    switch (row) {
    case FL_SET_KEY: FL.key = (uint8_t)(((FL.key + d) % 12 + 12) % 12); break;
    case FL_SET_SCALE: FL.scale = (uint8_t)clampi(FL.scale + d, 0, FL_NSCALE - 1); break;
    case FL_SET_METER: meter_set(FL.meter + d); break;
    case FL_SET_KEYS: {                  /* IN KEY, CHORD, PIANO from the left */
        static const uint8_t PLACE[3] = {2, 0, 1}, VAL[3] = {1, 2, 0};
        FL.in_key = VAL[clampi(PLACE[FL.in_key % 3] + (d < 0 ? -1 : 1), 0, 2)];
        if (FL.in_key != 2)
            FL.moves_held = FL.moves_latch = 0;
        break;
    }
    case FL_SET_QUANT: FL.quant = (uint8_t)clampi(FL.quant + d, 0, 3); break;
    case FL_SET_COUNT: FL.countin = (uint8_t)clampi(FL.countin + d, 0, 2); break;
    case FL_SET_LOOP: FL.loop_len = (uint8_t)clampi(FL.loop_len + d, 0, FL_NLOOP - 1); break;
#ifndef FL_VIBE
    case FL_SET_FADE: FL.fade = (uint8_t)clampi(FL.fade + d, 0, FL_FADE_MAX); break;
#endif
    case FL_SET_CLICK: FL.click = (uint8_t)clampi(FL.click + d, 0, FL_CLICK_ON); break;
    case FL_SET_CLICKLVL:
        FL.click_lvl = (uint8_t)clampi(FL.click_lvl + d, 0, 10);
        fl_eng_click_level((float)FL.click_lvl * 0.1f);
        break;
    case FL_SET_LAT:
        FL.lat_ms = (uint8_t)clampi(FL.lat_ms + d, 0, 40);
        tempo_apply();
        break;
    case FL_SET_PARTY: FL.party = (uint8_t)(d > 0); break;
    default: break;
    }
}
static void dice_change(int row, int d)
{
    switch (row) {
    case FL_DICE_ROLL: FL.dice = (uint8_t)((FL.dice - 1 + d % 99 + 99) % 99 + 1); break;     /* 1..99, round */
    case FL_DICE_HOLD: FL.hold = (uint8_t)clampi(FL.hold + d, 0, 2); break;
    default: FL.ret = (uint8_t)clampi(FL.ret + d, 0, 3); break;
    }
}
/* ------------------------------------------------------------ the note editor --- */
/* KEEP held opens it on the chosen part's loop; KEEP or HOME closes it. KNOB 1 chooses a note (it sounds, and is
 * marked on its lane), KNOB 2 moves it (a step of SNAP, a sixteenth when SNAP is off), KNOB 3 makes it longer or
 * shorter (on the drums: louder or softer), KNOB 4 changes it (a semitone; on the drums the drum; on the chords the
 * chord, its changes kept). REC deletes it, REC held brings the last one deleted back. The loop plays on. */
static fl_ev del_ev;
static int8_t del_part = -1, ed_part = -1;   /* the part a deleted note came from; the part edit_i is in */
static int ed_vis(const fl_track *T, int i) { return i >= 0 && i < T->n && !(T->ev[i].flags & FL_EV_HIDE); }
static int ed_step(void)
{
    static const int16_t GRID[4] = {240, 120, 240, 480};
    return GRID[FL.quant & 3];
}
static void ed_hear(const fl_ev *e)       /* the chosen note, sounded once */
{
    int part = FL.part;
    if (part == FL_DRUMS)
        drum_hit(e->note & 15, (float)(e->vel & 127) * (1.0f / 127.0f));
    else if (part == FL_CHORDS) {
        fl_chord c;
        uint8_t n[FL_CHORD_MAX];
        int i, m;
        fl_chord_build(&c, FL.key, FL.scale, ((e->note & 15) + 3) % 7, ev_mods(e->note, e->vel, e->flags));
        m = fl_chord_voice(&c, 62 + 12 * (((e->note & 15) + 3) / 7 - 1 + FL.tr[FL_CHORDS].oct), n);
        for (i = 0; i < m; i++)
            fl_eng_note_on(FL_CHORDS, top_fold(n[i]), 0.7f, 3, (int)gate(240));
    } else
        fl_eng_note_on(part, top_fold(map_key(e->note)), 0.8f, 3, (int)gate(240));
}
static void ed_pick_near(void)            /* the note nearest the playhead, or the first */
{
    fl_track *T = &FL.tr[FL.part];
    int i, best = -1;
    int32_t len = (int32_t)T->bars * FL.bar, pos, bd = 0x7FFFFFFF;
    FL.edit_i = -1;
    ed_part = (int8_t)FL.part;
    if (!T->bars)
        return;
    pos = FL.run == 2 ? ((fl_seq_heard() % len) + len) % len : 0;
    for (i = 0; i < T->n; i++)
        if (ed_vis(T, i)) {
            int32_t d = (int32_t)T->ev[i].at - pos;
            if (d < 0)
                d += len;
            if (d < bd) {
                bd = d;
                best = i;
            }
        }
    FL.edit_i = (int16_t)best;
}
static void ed_fix(fl_track *T)           /* after a change: the playhead finds its place again */
{
    if (T->done >= 0)
        seek(T, T->done);
    recount(T);
}
static void ed_move(fl_track *T, int i, const fl_ev *e)    /* note i becomes e, in its place in time */
{
    int k;
    for (k = i; k + 1 < T->n; k++)
        T->ev[k] = T->ev[k + 1];
    T->n--;
    FL.edit_i = (int16_t)ev_insert(T, e);
    ed_fix(T);
}
static void edit_open(void)
{
    fl_track *T = &FL.tr[FL.part];
    if (!T->bars || !fl_seq_notes(FL.part)) {
        say(FL_MSG_NOEDIT);
        return;
    }
    FL.setup = 0;
    FL.edit = 1;
    ed_pick_near();
    say(FL_MSG_EDIT);
}
static void edit_turn(int e, int d)
{
    fl_track *T;
    fl_ev v;
    int i, n, len;
    own();
    T = &FL.tr[FL.part];
    if (!T->bars || ed_part != FL.part || !ed_vis(T, FL.edit_i))
        ed_pick_near();
    i = FL.edit_i;
    if (i < 0)
        return;
    len = (int)T->bars * FL.bar;
    v = T->ev[i];
    v.flags &= (uint8_t)~FL_EV_SKIP;
    switch (e) {
    case FL_E_K1:                        /* the next or the last note, round the loop */
        n = T->n;
        while (d) {
            int s = d > 0 ? 1 : -1, k = i;
            do
                k = (k + s + n) % n;
            while (!ed_vis(T, k) && k != i);
            i = k;
            d -= s;
        }
        FL.edit_i = (int16_t)i;
        ed_hear(&T->ev[i]);
        return;
    case FL_E_K2:
        v.at = (uint16_t)((((int)v.at + d * ed_step()) % len + len) % len);
        break;
    case FL_E_K3:
        if (FL.part == FL_DRUMS)
            v.vel = (uint8_t)clampi((v.vel & 127) + d * 8, 8, 127);
        else
            v.len = (uint16_t)clampi((v.len ? v.len : 120) + d * ed_step() / 2, 30, len < 60000 ? len : 60000);
        break;
    case FL_E_K4:
        if (FL.part == FL_DRUMS)
            v.note = (uint8_t)(((v.note & 15) + d + 16) % 16);
        else if (FL.part == FL_CHORDS)
            v.note = (uint8_t)((v.note & 0xF0u) | (unsigned)clampi((v.note & 15) + d, 0, 15));
        else
            v.note = (uint8_t)((v.note & FRAME_FLAT) | (unsigned)clampi((v.note & 127) + d, 24, 108));
        ed_hear(&v);
        break;
    default:
        return;
    }
    ed_move(T, i, &v);
}
static void edit_delete(void)
{
    fl_track *T;
    int i, k;
    own();
    T = &FL.tr[FL.part];
    i = FL.edit_i;
    if (!ed_vis(T, i))
        return;
    del_ev = T->ev[i];
    del_part = (int8_t)FL.part;
    for (k = i; k + 1 < T->n; k++)
        T->ev[k] = T->ev[k + 1];
    T->n--;
    ed_fix(T);
    if (!fl_seq_notes(FL.part)) {        /* the last note: an empty loop is no loop */
        wipe(FL.part, 0);
        FL.edit = 0;
        FL.edit_i = -1;
    } else {
        if (i >= T->n)
            i = 0;
        while (!ed_vis(T, i))
            i = (i + 1) % T->n;
        FL.edit_i = (int16_t)i;
    }
    say(FL_MSG_DELETED);
}
static void edit_undelete(void)
{
    fl_track *T;
    int i;
    if (del_part != FL.part) {
        say(FL_MSG_NOUNDO);
        return;
    }
    own();
    T = &FL.tr[FL.part];
    if (!T->bars)
        return;
    del_ev.at = (uint16_t)(del_ev.at % ((int32_t)T->bars * FL.bar));
    i = ev_insert(T, &del_ev);
    if (i < 0)
        return;
    FL.edit_i = (int16_t)i;
    del_part = -1;
    ed_fix(T);
    say(FL_MSG_UNDELETED);
}
const char *fl_seq_edit_name(int k)
{
    static const char *const N[4] = {"NOTE", "START", "LENGTH", "PITCH"};
    if (k == 2 && FL.part == FL_DRUMS)
        return "LEVEL";
    if (k == 3)
        return FL.part == FL_DRUMS ? "DRUM" : FL.part == FL_CHORDS ? "CHORD" : "PITCH";
    return N[k & 3];
}
const char *fl_seq_edit_value(int k, char *buf)
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const fl_track *T = &FL.tr[FL.part];
    const fl_ev *e;
    char *d = buf;
    int i = FL.edit_i, n, at;
    if (ed_part != FL.part || !ed_vis(T, i)) {
        put(buf, "-");
        return buf;
    }
    e = &T->ev[i];
    switch (k) {
    case 0:                              /* "3/12": which of the notes, counted in time */
        for (n = 0, at = 0; at < T->n; at++)
            n += ed_vis(T, at) && at <= i;
        d = putn(d, n);
        d = put(d, "/");
        putn(d, fl_seq_notes(FL.part));
        return buf;
    case 1: {                            /* bar.beat.sixteenth, counted from 1 */
        int st = e->at / FL_STEP, steps = fl_meter_get(FL.meter)->steps;
        d = putn(d, st / steps + 1);
        d = put(d, ".");
        d = putn(d, st % steps / 4 + 1);
        d = put(d, ".");
        putn(d, st % 4 + 1);
        return buf;
    }
    case 2:
        if (FL.part == FL_DRUMS) {
            putn(d, (e->vel & 127) * 100 / 127);
            return buf;
        }
        n = e->len ? e->len : 120;       /* in sixteenths and a half */
        d = putn(d, n / FL_STEP);
        if (n % FL_STEP >= FL_STEP / 2)
            d = put(d, ".5");
        put(d, n >= FL_STEP && n < 2 * FL_STEP ? " STEP" : " STEPS");
        return buf;
    default:
        if (FL.part == FL_DRUMS)
            return fl_eng_drum_name(e->note & 15);
        if (FL.part == FL_CHORDS) {
            fl_chord c;
            fl_chord_build(&c, FL.key, FL.scale, ((e->note & 15) + 3) % 7, ev_mods(e->note, e->vel, e->flags));
            put(buf, c.name);
            return buf;
        }
        n = map_key(e->note);
        d = put(d, NN[n % 12]);
        putn(d, n / 12 - 1);
        return buf;
    }
}

static void turn(int e, int d)
{
    int part = FL.part, i;
    if (!d)
        return;
    if (FL.fx_focus && (e == FL_E_SELECT || e >= FL_E_K1)) {     /* an effect key is held: these five are its own */
        int key = FL.fx_focus - 1;
        fl_fxslot *sl = &FL.fx_slot[key];
        uint16_t bit = (uint16_t)(1u << key);
        if (e == FL_E_SELECT) {          /* another effect for this key, round the pool */
            fx_type(key, ((sl->type + d) % FL_NFXT + FL_NFXT) % FL_NFXT);
            fx_stamp[key] = ++fx_clock;
            FL.msg_fx = (uint8_t)key;    /* (the key a word is about is set with the word: one still on the
                                            screen keeps its own) */
            say(FL_MSG_FXSWAP);
        } else if (e == FL_E_K4) {       /* to the right: locked; to the left: free */
            if (d > 0 && !(FL.fx_latch & bit)) {
                FL.fx_latch |= bit;
                FL.msg_fx = (uint8_t)key;
                say(FL_MSG_LOCK);
            } else if (d < 0 && (FL.fx_latch & bit)) {
                FL.fx_latch &= (uint16_t)~bit;
                FL.msg_fx = (uint8_t)key;
                say(FL_MSG_FREE);
            }
        } else {
            i = e - FL_E_K1;
            sl->v[i] = (uint8_t)clampi(sl->v[i] + d, 0, fl_eng_fx_def(sl->type)->p[i].n - 1);
            fx_stamp[key] = ++fx_clock;  /* (the key being turned leads its effect) */
        }
        fx_apply();
        return;
    }
    if ((bdown >> FL_B_ARP & 1u) && !FL.setup && e != FL_E_ALGO) {   /* ARP held: the style, PRESET its rows */
        bfired |= 1u << FL_B_ARP;        /* (letting it go is not a tap) */
        style_turn(e, d);
        return;
    }
    if (FL.edit && !FL.setup && !FL.fx_layer && e >= FL_E_K1) {    /* the note editor: the knobs are the note's */
        edit_turn(e, d);
        return;
    }
    if (FL.setup == 3) {
        space_turn(e, d);
        return;
    }
    if (FL.setup == 2) {                 /* DICE: the rows, and the four knobs the four parts' IMPROVISE */
        if (e == FL_E_SELECT)
            FL.dice_row = (uint8_t)clampi(FL.dice_row + d, 0, FL_NDICE - 1);
        else if (e == FL_E_PRESET)
            dice_change(FL.dice_row, d);
        else if (e >= FL_E_K1) {
            i = e - FL_E_K1;
            FL.imp[i] = (uint8_t)clampi(FL.imp[i] + d, 0, FL_IMP_MAX);
        }
        return;
    }
    if (FL.setup) {
        if (e == FL_E_SELECT)
            FL.setup_row = (uint8_t)clampi(FL.setup_row + d, 0, FL_NSET - 1);
        else if (e == FL_E_PRESET)
            set_change(FL.setup_row, d);
        else if (e >= FL_E_K1) {         /* the four knobs: the four parts' levels, the MIX bars under the list */
            i = e - FL_E_K1;
            FL.level[i] = (uint8_t)clampi(FL.level[i] + d, 0, 32);
            fl_eng_level(i, (float)FL.level[i] * (1.0f / 32.0f));
        }
        return;
    }
#ifndef FL_VIBE
    if (FL.seq_held && e == FL_E_SELECT) {       /* (FM-1 2.1) SEQ held: SELECT is INTENSITY (the VIBE's: SHIFT + B) */
        bfired |= 1u << FL_B_SEQ;        /* (letting SEQ go is not a tap) */
        fl_seq_set_intensity(inten + d);
        say(FL_MSG_INTEN);
        return;
    }
#endif
    if ((bdown >> FL_B_PLAY & 1u) && e == FL_E_BAND) {    /* PLAY held: SELECT (the VIBE's DATA) picks the band */
        bfired |= 1u << FL_B_PLAY;       /* (letting PLAY go is not a tap, and no NEW is dealt) */
        band_choose(d);
        return;
    }
    switch (e) {
    case FL_E_SELECT:
        FL.tempo = (uint16_t)clampi(FL.tempo + d, 40, 240);
        tempo_apply();
        say(FL_MSG_TEMPO);
        break;
    case FL_E_ALGO:
        i = clampi(FL.prog + d, 0, fl_nprog() - 1);
        if (i != FL.prog) {
            own();
            FL.prog = (uint8_t)i;
        }
        say(FL_MSG_PROG);
        break;
    case FL_E_PRESET:
        fl_eng_patch(part, clampi(fl_eng_patch_now(part) + d, 0, fl_eng_npatch(part) - 1));
        say(FL_MSG_SOUND);
        break;
    default:
        i = e - FL_E_K1;
        if (FL.fx_layer) {
            FL.level[i] = (uint8_t)clampi(FL.level[i] + d, 0, 32);
            fl_eng_level(i, (float)FL.level[i] * (1.0f / 32.0f));
        } else
            fl_eng_knob(part, i, fl_eng_knob_now(part, i) + (float)d * (1.0f / 32.0f));
        break;
    }
}

#ifdef FL_VIBE
/* Knob i (0..3) pushed: the value it turns right now, as turn() finds it, goes back to how it was made: a sound's to the
 * sound's own, an effect key's and a style's to where they start, SPACE's to the echo and room of a new song, a part's
 * IMPROVISE to 0, its level to a new song's. Pushed again, what you had is back. With an effect key held the fourth is
 * its lock: on, and off again. The note editor's knobs have nothing to go back to */
void fl_seq_push(int i)
{
    static struct { uint32_t what; float v; } had[4];   /* what a push put back, and the value it had */
    int part = FL.part, home = 0, k = 0;
    uint8_t *v = 0, h[4];
    uint32_t what;
    float now, made, to;
    i &= 3;
    if (FL.fx_focus) {
        fl_fxslot *sl = &FL.fx_slot[k = FL.fx_focus - 1];
        if (i == 3) {
            turn(FL_E_K4, FL.fx_latch >> k & 1u ? -1 : 1);
            return;
        }
        v = &sl->v[i];                   /* (the three REPEATs came with lengths of their own: fx_home) */
        home = k < 3 && !i && sl->type == FL_FX_REPEAT ? 1 + 2 * k : fl_eng_fx_def(sl->type)->p[i].def;
        what = 1u << 24 | (uint32_t)k << 16 | sl->type;
    } else if ((bdown >> FL_B_ARP & 1u) && !FL.setup) {
        int ch = part == FL_CHORDS, st = FL.tr[part].style, row = fl_seq_style_row(part);
        bfired |= 1u << FL_B_ARP;        /* (letting it go is not a tap) */
        if (row != FL_ROW_VALUES) {
            v = &arow(ch, st, row)[i];
            fl_row_home(row, h);
        } else if (fl_seq_style_engine(part) != FL_SE_NONE) {
            v = &sval(ch, st)[i];        /* (a kept arp's: as the machine's style it was made from) */
            fl_style_home(ch, base_style(ch, st), h);
        } else
            return;
        home = h[i];
        what = 2u << 24 | (uint32_t)part << 16 | (uint32_t)row << 8 | (uint32_t)st;
    } else if (FL.edit && !FL.setup && !FL.fx_layer) {
        return;
    } else if (FL.setup == 3) {
        k = FL.space_row * 4 + i;
        v = &FL.space[k];
        home = k < FL_NSPACE ? fl_eng_space_home(k) : FL_SP_SEND_HOME;
        what = 3u << 24 | (uint32_t)k;
    } else if (FL.setup == 2) {
        v = &FL.imp[i];
        what = 4u << 24;
    } else if (FL.setup || FL.fx_layer) {
        v = &FL.level[i];
        home = FL_LEVEL_HOME;
        what = 5u << 24;
    } else
        what = 6u << 24 | (uint32_t)part << 16 | (uint32_t)fl_eng_patch_now(part);
    now = v ? (float)*v : fl_eng_knob_now(part, i);
    made = v ? (float)home : fl_eng_knob_home(part, i);
    to = made;
    FL.msg_fx = 0;
    if (now - made > 0.002f || made - now > 0.002f) {
        had[i].what = what;
        had[i].v = now;
    } else if (had[i].what == what) {
        to = had[i].v;
        had[i].what = 0;
        FL.msg_fx = 1;
    }
    if (!v)
        fl_eng_knob(part, i, to);
    else if (what >> 24 == 3u) {
        FL.space_k = (uint8_t)k;
        fl_seq_set_space(k, (int)to);
    } else if (what >> 24 == 5u)
        fl_seq_set_level(i, (int)to);
    else {
        *v = (uint8_t)to;
        if (what >> 24 == 1u) {
            fx_stamp[k] = ++fx_clock;    /* (the key being turned leads its effect) */
            fx_apply();
        }
    }
    say(FL_MSG_KNOB);
}
#endif

/* -------------------------------------------------------------- the lights --- */
static void lights(void)
{
    uint32_t b = 0, m = 0, d = 0, bb = 0, bd = 0;
    int k, p, part = FL.part;
    if (FL.fx_layer || FL.fx_focus) {    /* the effect keys: bright while down, half when locked, dim otherwise */
        for (k = 0; k < FL_NFXKEY; k++) {
            if (FL.fx_held >> k & 1u)
                b |= 1u << WK[k];
            else if (FL.fx_latch >> k & 1u)
                m |= 1u << WK[k];
            else
                d |= 1u << WK[k];
        }
    } else if (part == FL_DRUMS) {
        for (k = 0; k < FL_NKEY; k++) {
            if (WI[k] >= 0 && (FL.drum_lit >> WI[k] & 1u))
                b |= 1u << k;
            else if (k == roll_key)
                b |= 1u << k;
            else
                d |= 1u << k;
        }
    } else if (part == FL_CHORDS) {
        int sounding = cp[0].on || cp[1].on || cp[2].on;
        for (k = 0; k < FL_NKEY; k++) {
            if (WI[k] >= 0) {
                if (sounding && (WI[k] + 3) % 7 == FL.chord_deg)
                    b |= 1u << k;
                else
                    d |= 1u << k;
            } else {
                unsigned bit = modbit(k);
                if (FL.mods_latch & bit)
                    b |= 1u << k;
                else if (FL.mods_held & bit)
                    m |= 1u << k;
                else
                    d |= 1u << k;
            }
        }
    } else {                             /* BASS, LEAD: the chord's root bright, its other notes, then what fits beside them
                                            (KEYS = CHORD: the black keys are moves, lit as the chords' changes are) */
        uint16_t root, tones, safe;
        fl_guide(FL.chord_on ? &FL.chord : 0, FL.key, FL.scale, &root, &tones, &safe);
        for (k = 0; k < FL_NKEY; k++) {
            int pc;
            if (FL.in_key == 2 && WI[k] < 0) {
                unsigned bit = 1u << black_i(k);
                if (FL.moves_latch & bit)
                    b |= 1u << k;
                else if (FL.moves_held & bit)
                    m |= 1u << k;
                else
                    d |= 1u << k;
                continue;
            }
            pc = map_key(clampi(FL_KEY0 + k + 12 * FL.tr[part].oct, 0, 127)) % 12;
            if (root >> pc & 1u)
                b |= 1u << k;
            else if (tones >> pc & 1u)
                m |= 1u << k;
            else if (safe >> pc & 1u)
                d |= 1u << k;
        }
    }
    FL.led_key = b;
    FL.led_key_mid = m;
    FL.led_key_dim = d;

    for (p = 0; p < FL_NPART; p++) {
        if (FL.seq_held) {               /* SEQ is held: the section the song is in; FILL while one plays */
            if (p < FL_NSEC ? p == FL.sec : FL.fill)
                bb |= 1u << (FL_B_SEL + p);
            else
                bd |= 1u << (FL_B_SEL + p);
        } else if (p == part)
            bb |= 1u << (FL_B_SEL + p);
        else if ((FL.tr[p].bars || FL.tr[p].style || (p == FL_CHORDS && fl_prog_get(FL.prog)->n)) && !FL.tr[p].mute)
            bd |= 1u << (FL_B_SEL + p);
    }
    if (FL.rec && (FL.run != 1 || (FL.now_ms >> 7 & 1u)) && (!FL.closing || (FL.now_ms >> 6 & 1u)))
        bb |= 1u << FL_B_REC;
#ifndef FL_VIBE
    else if (FL.erase && (FL.now_ms >> 6 & 1u))  /* (FM-1 2.3) the erase head: REC flickers while it takes */
        bb |= 1u << FL_B_REC;
#endif
    if (FL.fx_latch || FL.fx_held || FL.fx_layer)
        bb |= 1u << FL_B_FX;
    else
        bd |= 1u << FL_B_FX;
    if (FL.seq_held || FL.fill || (FL.sec_next && (FL.now_ms >> 7 & 1u)))     /* a change that waits: it blinks */
        bb |= 1u << FL_B_SEQ;
    else
        bd |= 1u << FL_B_SEQ;
    if (FL.tr[part].style)
        bb |= 1u << FL_B_ARP;
    else
        bd |= 1u << FL_B_ARP;
    if (FL.setup)
        bb |= 1u << FL_B_GLO;
    else
        bd |= 1u << FL_B_GLO;
    if (FL.fx_latch || FL.mods_latch || FL.moves_latch)
        bb |= 1u << FL_B_HOME;
    else
        bd |= 1u << FL_B_HOME;
    if (FL.msg == FL_MSG_KEPT && FL.now_ms - FL.msg_ms < 400u)
        bb |= 1u << FL_B_SAVE;
    else
        bd |= 1u << FL_B_SAVE;
    if (part != FL_DRUMS && FL.tr[part].oct < HOME_OCT[part])
        bb |= 1u << FL_B_OCTDN;
    else
        bd |= 1u << FL_B_OCTDN;
    if (part != FL_DRUMS && FL.tr[part].oct > HOME_OCT[part])
        bb |= 1u << FL_B_OCTUP;
    else
        bd |= 1u << FL_B_OCTUP;
    FL.led_btn = bb;
    FL.led_btn_dim = bd;
    /* PLAY: green in time with the beat while the song runs, red while what is played is kept (the beat shows through
     * as both), red on each beat of the count; a dim green at rest */
    k = pulse_near(FL.tick, FL_PPQ / 4) != 0;
    FL.led_play = (uint8_t)(FL.run == 0 ? FL_LED_GREEN_DIM
                            : FL.run == 1 ? (k ? FL_LED_RED : 0)
                            : FL.rec ? FL_LED_RED | (k ? FL_LED_GREEN : 0) : k ? FL_LED_GREEN : FL_LED_GREEN_DIM);
}

/* ------------------------------------------------------------------ render --- */
/* all four creatures wear their hats (the picture knows): the fanfare, and the word */
static volatile uint8_t party_go;
void fl_seq_party(void) { party_go = 1; }
static void party(void)
{
    fl_chord c;
    party_go = 0;
    if (FL.chord_on)
        c = FL.chord;
    else
        fl_chord_build(&c, FL.key, FL.scale, 0, 0);
    fl_eng_fanfare(72 + c.root, c.iv[1], c.iv[2]);
    say(FL_MSG_PARTY);
}
void fl_seq_render(int32_t *lr, uint32_t n, float gain, uint32_t now_ms)
{
    uint32_t off;
    int i;
    FL.now_ms = now_ms;
    if (party_go)
        party();
    for (i = 0; i < FL_NE; i++) {
        int32_t t = turns[i];
        if (t) {
            turns[i] -= t;
            turn(i, (int)t);
        }
    }
    holds(now_ms, FL.tick - lat_ticks);
    if (fl_prog_wander(FL.prog) && FL.run != 2)     /* (stopped or counting in: the first walk, ready and on the screen) */
        wander(0);
    for (i = 0; i < FL_NDRUM; i++)
        if (drum_t[i] && !--drum_t[i])
            FL.drum_lit &= (uint16_t)~(1u << i);
    {                                    /* the engine's clock (GATE, PUMP): the beat of the bar; stopped, a clock
                                            that goes on, so that they go on too */
        int32_t t = FL.run ? FL.tick + 4 * FL.bar : free_tick;
        fl_eng_sync((float)(t % FL.bar) * (1.0f / (float)FL_PPQ));
#ifndef FL_VIBE
        fl_eng_sync_bars((float)(t % (2 * FL.bar)) * (1.0f / (float)FL_PPQ), (float)FL.bar * (1.0f / (float)FL_PPQ));
#endif
    }
    for (off = 0; off + CH <= n; off += CH) {
        while (qa_r != qa_w) {
            const fl_in *e = &qa[qa_r % QN];
            int32_t age = (int32_t)(now_ms - e->ms), heard = FL.tick - lat_ticks;
            if (age < 0 || (int32_t)n - age * 44 > (int32_t)off)     /* not yet a block old: its turn comes */
                break;
            if (e->kind == IN_KEY) {
                if (e->val)
                    key_down(e->id, e->ms, heard);
                else
                    key_up(e->id, heard);
            } else {
                if (e->val)
                    btn_down(e->id, e->ms, heard);
                else
                    btn_up(e->id, e->ms, heard);
            }
            qa_r++;
        }
        step();
        FL_SND_FAR(fl_eng_render)(lr + 2u * off, CH, gain);     /* (2.5.1: it runs from RAM on the FM-1) */
        if (fl_seq_chunk)
            fl_seq_chunk(off);
    }
    if (off < n)
        FL_SND_FAR(fl_eng_render)(lr + 2u * off, n - off, gain);
    lights();
}
void (*fl_seq_chunk)(uint32_t off);
int32_t fl_seq_free_tick(void) { return free_tick; }
unsigned fl_seq_starts(void) { return starts; }

/* ------------------------------------------------------------ for the view --- */
int fl_seq_has_loops(void)
{
    int s, p;
    for (s = 0; s < FL_NSEC; s++)
        for (p = 0; p < FL_NPART; p++) {
            const fl_track *T = &sec_tr[s][p];
            if ((FL.sec_own >> s & 1u) && (T->bars || (T->rec == 2 && notes_of(T))))
                return 1;
        }
    return 0;
}
int fl_seq_stage(int part)
{
    const fl_track *T = &FL.tr[part];
    if (!T->bars || !T->takes)
        return 0;
    return T->takes >= 4 ? 3 : T->takes >= 2 ? 2 : 1;
}
static int notes_of(const fl_track *T)
{
    int i, n = 0;
    for (i = 0; i < T->n; i++)
        n += !(T->ev[i].flags & FL_EV_HIDE);
    return n;
}
int fl_seq_notes(int part) { return notes_of(&FL.tr[part]); }
int32_t fl_seq_heard(void) { return FL.tick - lat_ticks / 2; }
/* the counted beats that have not ended yet, the one that sounds now among them */
int fl_seq_countin(void)
{
    const fl_meter *m = fl_meter_get(FL.meter);
    int32_t left = -FL.tick, in;
    int i, n;
    if (FL.run != 1 || left <= 0)
        return 0;
    n = (int)((left - 1) / FL.bar) * m->npulse;  /* the whole bars still to come */
    in = FL.bar - 1 - (left - 1) % FL.bar;       /* the place in the bar that is being counted */
    for (i = 0; i < m->npulse; i++)
        n += m->pulse[i] * FL_STEP > in;
    return n + 1;
}
const char *fl_seq_style_name(int part)
{
    int s = FL.tr[part].style;
    if ((part == FL_CHORDS || part == FL_LEAD) && ucopy(part == FL_CHORDS, s)) {      /* "U3 PATTERN" */
        static char nm[2][16];
        char *d = nm[part == FL_CHORDS];
        const char *b = part == FL_CHORDS ? fl_cstyle_name(base_style(1, s)) : fl_lstyle_name(base_style(0, s));
        int i = 3;
        d[0] = 'U'; d[1] = (char)('1' + s - FL_USTYLE); d[2] = ' ';
        while (*b && i < 15)
            d[i++] = *b++;
        d[i] = 0;
        return d;
    }
    switch (part) {
    case FL_DRUMS: return fl_beat_get(s)->name;
    case FL_BASS: return fl_line_get(s)->name;
    case FL_CHORDS: return fl_cstyle_name(s);
    default: return fl_lstyle_name(s);
    }
}
static char *put(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}
static char *putn(char *d, int v)
{
    char t[8];
    int n = 0;
    if (v < 0) {
        *d++ = '-';
        v = -v;
    }
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *d++ = t[--n];
    *d = 0;
    return d;
}
const char *fl_seq_set_name(int row)
{
    static const char *const N[FL_NSET + FL_NDICE + FL_NSPV] = {
        "KEY", "SCALE", "METER", "KEYS", "SNAP", "COUNT IN", "LOOP",
#ifndef FL_VIBE
        "FADE",
#endif
        "CLICK", "CLICK LEVEL", "LATENCY", "HAT PARTY",
        "ROLL", "HOLD", "RETURN",
        "ECHO TIME", "REPEATS", "ROOM SIZE", "SHIMMER", "ECHO TONE", "WOBBLE", "DUCK", "ROOM TONE",
        "DRUMS ECHO", "BASS ECHO", "CHORDS ECHO", "LEAD ECHO", "DRUMS ROOM", "BASS ROOM", "CHORDS ROOM", "LEAD ROOM"};
    return N[row < 0 || row >= FL_NSET + FL_NDICE + FL_NSPV ? 0 : row];
}
int fl_seq_row(void)
{
    return FL.setup == 3 ? FL_NSET + FL_NDICE + FL.space_k : FL.setup == 2 ? FL_NSET + FL.dice_row : FL.setup_row;
}
const char *fl_seq_set_value(int row, char *buf)
{
    static const char *const Q[4] = {"OFF", "1/32", "1/16", "1/8"};
    static const char *const C[3] = {"OFF", "1 BAR", "2 BARS"};
    static const char *const K[3] = {"OFF", "AUTO", "ON"};
    static const char *const H[3] = {"1 TIME ROUND", "2 TIMES ROUND", "4 TIMES ROUND"};
    static const char *const R[4] = {"EVERY 2ND", "EVERY 4TH", "EVERY 8TH", "NEVER"};
    if (row >= FL_NSET + FL_NDICE + FL_NSPACE && row < FL_NSET + FL_NDICE + FL_NSPV) {    /* a part's send */
        int v = FL.space[row - FL_NSET - FL_NDICE];
        if (!v || v == FL_SP_SEND_HOME || v >= FL_SP_ROOMONLY)
            return !v ? "OFF" : v == FL_SP_SEND_HOME ? "AS MADE" : "ROOM ONLY";
        putn(buf, v);
        return buf;
    }
    if (row >= FL_NSET + FL_NDICE && row < FL_NSET + FL_NDICE + FL_NSPACE)
        return fl_eng_space_val(row - FL_NSET - FL_NDICE, FL.space[row - FL_NSET - FL_NDICE], buf);
    switch (row) {
    case FL_NSET + FL_DICE_ROLL: putn(buf, FL.dice); return buf;
    case FL_NSET + FL_DICE_HOLD: return H[FL.hold % 3];
    case FL_NSET + FL_DICE_RETURN: return R[FL.ret & 3];
    case FL_SET_KEY: return fl_key_name(FL.key);
    case FL_SET_SCALE: return fl_scale_name(FL.scale);
    case FL_SET_METER: return fl_meter_get(FL.meter)->name;
    case FL_SET_KEYS: return FL.in_key == 2 ? "CHORD" : FL.in_key ? "IN KEY" : "PIANO";
    case FL_SET_QUANT: return Q[FL.quant & 3];
    case FL_SET_COUNT: return C[FL.countin > 2 ? 2 : FL.countin];
    case FL_SET_LOOP: {
        static const char *const L[FL_NLOOP] = {"AUTO", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "PROGRESSION"};
        return L[FL.loop_len < FL_NLOOP ? FL.loop_len : 0];
    }
    case FL_SET_CLICK: return K[FL.click > FL_CLICK_ON ? FL_CLICK_AUTO : FL.click];
    case FL_SET_CLICKLVL: putn(buf, FL.click_lvl); return buf;
#ifndef FL_VIBE
    case FL_SET_FADE:
        if (!FL.fade)
            return "OFF";
        putn(buf, FL.fade);
        return buf;
#endif
    case FL_SET_LAT: put(putn(buf, FL.lat_ms), " MS"); return buf;
    default: return FL.party ? "ON" : "OFF";
    }
}
const char *fl_seq_msg_text(char *buf)
{
    int p = FL.msg_part;
    char *d;
    switch (FL.msg) {
    case FL_MSG_KEPT: return "KEPT!";
    case FL_MSG_ASPLAYED: return "AS PLAYED";
    case FL_MSG_NOKEEP: return FL.run == 2 ? "NOTHING TO KEEP" : "PRESS PLAY FIRST";
    case FL_MSG_UNDO: return "TAKEN BACK";
    case FL_MSG_REDO: return "BACK AGAIN";
    case FL_MSG_WIPED: return "WIPED";
    case FL_MSG_BACK: return "LOOP IS BACK";
    case FL_MSG_FULL: return "LOOP IS FULL";
    case FL_MSG_NEW: return "NEW SONG";
    case FL_MSG_RESET: return "ALL LET GO";
    case FL_MSG_STYLE:                   /* "STRUM FOLK", "ARP UP" */
        d = put(buf, fl_seq_style_name(p));
        if (fl_seq_style_engine(p) != FL_SE_NONE) {
            char w[12];
            d = put(d, " ");
            put(d, fl_style_word(fl_seq_style_engine(p), 0, fl_seq_style_vals(p)[0], w));
        }
        return buf;
    case FL_MSG_ROW: d = put(buf, fl_row_name(fl_seq_style_row(p))); put(d, " KNOBS"); return buf;
    case FL_MSG_ROWHOME: d = put(buf, fl_row_name(FL.style_row)); put(d, " AS IT CAME"); return buf;
    case FL_MSG_KEYSLATCH: return "KEYS STAY ON";
    case FL_MSG_LASTBACK: return "LAST SONG BACK";
    case FL_MSG_BAND: return "THE BAND PLAYS";
    case FL_MSG_NEWBAND: put(put(buf, "NEW BAND: "), fl_seq_band_name(FL.msg_fx)); return buf;
    case FL_MSG_BANDBACK: return FL.msg_fx ? "THE BAND STAYS" : "LAST BAND BACK";
    case FL_MSG_FROMPC: return FL.msg_fx ? "ARPS FROM COMPUTER" : "SONG FROM COMPUTER";   /* (2.2, the app's) */
#ifndef FL_VIBE
    case FL_MSG_ERASE: return "ERASING";
    case FL_MSG_ERASED: return "ERASED";
    case FL_MSG_ERASEBACK: return "ERASED NOTES BACK";
#else
    case FL_MSG_KNOB: return FL.msg_fx ? "YOURS AGAIN" : "KNOB AS MADE";
#endif
    case FL_MSG_UNLATCH: return "KEYS LET GO";
    case FL_MSG_SVAL: {                  /* a value of the style: "STROKE 9 MS", "DICE 4"; of a row: "GATE 76 %" */
        int e = fl_seq_style_engine(p), k = FL.msg_fx & 3, row = FL.msg_fx >> 2 & 3;
        int v = row ? fl_seq_row_vals(p, row)[k] : fl_seq_style_vals(p)[k];
        char w[12];
        const char *wd = row ? fl_row_word(row, k, v, w) : fl_style_word(e, k, v, w);
        d = put(buf, row ? fl_row_knob(row, k) : fl_style_knob(e, k));
        d = put(d, " ");
        if (wd)
            put(d, wd);
        else
            putn(d, v);
        return buf;
    }
    case FL_MSG_SOUND: return fl_eng_patch_name(p, fl_eng_patch_now(p));
    case FL_MSG_TEMPO: put(putn(buf, FL.tempo), " BPM"); return buf;
#ifndef FL_VIBE
    case FL_MSG_INTEN: put(put(buf, "INTENSITY "), fl_seq_intensity_name(inten)); return buf;  /* (the VIBE: its own) */
#endif
    case FL_MSG_PROG: return fl_prog_get(FL.prog)->name;
    case FL_MSG_OCT:
        if (p == FL_DRUMS)
            return "NO OCTAVES";
        d = put(buf, "OCTAVE ");
        if (FL.tr[p].oct - HOME_OCT[p] > 0)
            *d++ = '+';
        putn(d, FL.tr[p].oct - HOME_OCT[p]);
        return buf;
    case FL_MSG_SEC:                     /* "SECTION B", or "B, THE SAME AS A" */
        d = buf;
        if ((FL.msg_fx & 3) == (FL.msg_fx >> 2 & 3))
            d = put(d, "SECTION ");
        *d++ = (char)('A' + (FL.msg_fx & 3));
        *d = 0;
        if ((FL.msg_fx & 3) != (FL.msg_fx >> 2 & 3)) {
            d = put(d, ", SAME AS ");
            *d++ = (char)('A' + (FL.msg_fx >> 2 & 3));
            *d = 0;
        }
        return buf;
    case FL_MSG_SECNEXT:
        d = put(buf, "NEXT BAR: ");
        *d++ = (char)('A' + (FL.msg_fx & 3));
        *d = 0;
        return buf;
    case FL_MSG_STAY:
        d = put(buf, "STAYS IN ");
        *d++ = (char)('A' + FL.sec);
        *d = 0;
        return buf;
    case FL_MSG_FILL: return FL.run == 2 ? "FILL" : "PRESS PLAY FIRST";
    case FL_MSG_SECONLY:
        d = put(buf, "ONLY ");
        *d++ = (char)('A' + (FL.msg_fx & 3));
        put(d, " KEPT");
        return buf;
    case FL_MSG_SECBACK: return "OTHERS BACK";
    case FL_MSG_NOMETER: return "WIPE THE LOOPS FIRST";
    case FL_MSG_EDIT: return FL.edit ? "EDIT NOTES" : "EDIT DONE";
    case FL_MSG_NOEDIT: return "NO LOOP TO EDIT";
    case FL_MSG_DELETED: return "NOTE DELETED";
    case FL_MSG_UNDELETED: return "NOTE BACK";
    case FL_MSG_CHAIN: {                 /* "CHAIN A A B C", the one being made while SEQ is held */
        const uint8_t *c = FL.seq_held ? chain_new : FL.chain;
        int i, n = FL.seq_held ? chain_new_n : FL.chain_n;
        d = put(buf, "CHAIN ");
        for (i = 0; i < n && i < 16; i++)
            *d++ = (char)('A' + c[i]);
        *d = 0;
        return buf;
    }
    case FL_MSG_UNCHAIN: return "CHAIN OFF";
    case FL_MSG_PARTY: return "HAT PARTY!";
    case FL_MSG_MUTE: return FL.tr[p].mute ? "ASLEEP" : "AWAKE";
    case FL_MSG_LATCH: return "STAYS ON";
    case FL_MSG_MOVE: return fl_move_name(FL.msg_fx);
    case FL_MSG_SPACENEW: return "SPACE AS MADE";
    case FL_MSG_ARPKEPT: d = put(buf, "KEPT IN U"); d[0] = (char)('1' + (FL.msg_fx & 7)); d[1] = 0; return buf;
    case FL_MSG_ARPNOKEEP: return "NO ARP TO KEEP";
    case FL_MSG_NOUNDO: return "NOTHING THERE";
    case FL_MSG_LOOP: d = putn(buf, FL.tr[p].bars); put(d, " BAR LOOP"); return buf;
    case FL_MSG_SAVED: return "SONG SAVED";
    case FL_MSG_FXSWAP: return fl_seq_fx_label(FL.msg_fx, buf);
    case FL_MSG_LOCK:
    case FL_MSG_FREE:
    case FL_MSG_ASNEW: {
        char name[12];
        d = put(buf, fl_seq_fx_label(FL.msg_fx, name));
        put(d, FL.msg == FL_MSG_LOCK ? " LOCKED" : FL.msg == FL_MSG_FREE ? " FREE" : " AS NEW");
        return buf;
    }
    case FL_MSG_FXNEW: return "EFFECTS AS NEW";
    default: return "";
    }
}

/* ------------------------------------------------------------ the song --- */
/* a loop as bytes: its length in bars, the count of its notes, the notes (what was taken back is not kept) */
static int loop_save(const fl_track *T, uint8_t *b)
{
    int i, n = 0, cnt = notes_of(T), bars = cnt ? T->bars : 0;
    if (!bars)
        cnt = 0;
    b[n++] = (uint8_t)bars;
    b[n++] = (uint8_t)(cnt & 255); b[n++] = (uint8_t)(cnt >> 8);
    for (i = 0; i < T->n; i++) {
        const fl_ev *e = &T->ev[i];
        if (!bars || (e->flags & FL_EV_HIDE))
            continue;
        b[n++] = (uint8_t)(e->at & 255); b[n++] = (uint8_t)(e->at >> 8);
        b[n++] = (uint8_t)(e->len & 255); b[n++] = (uint8_t)(e->len >> 8);
        b[n++] = e->note; b[n++] = e->vel; b[n++] = e->take; b[n++] = e->flags & FL_EV_MODS;
    }
    return n;
}
/* and back: the bytes read, or -1 when they are not a loop */
static int loop_load(fl_track *T, const uint8_t *b, int len)
{
    int i, n = 0, cnt, bars;
    if (len < 3)
        return -1;
    bars = b[n++];
    cnt = b[n] | b[n + 1] << 8;
    n += 2;
    if (bars > maxbars() || cnt > FL_NOTES || n + cnt * 8 > len)
        return -1;
    T->take = 0;
    for (i = 0; i < cnt; i++) {
        fl_ev *e = &T->ev[i];
        e->at = (uint16_t)(b[n] | b[n + 1] << 8);
        e->len = (uint16_t)(b[n + 2] | b[n + 3] << 8);
        e->note = b[n + 4]; e->vel = b[n + 5]; e->take = b[n + 6]; e->flags = b[n + 7] & FL_EV_MODS;
        if (bars && e->at >= bars * FL.bar)
            e->at = 0;
        if (i && e->at < T->ev[i - 1].at)
            e->at = T->ev[i - 1].at;
        if (e->take > T->take)
            T->take = e->take;
        n += 8;
    }
    T->n = (uint16_t)cnt;
    T->bars = (uint8_t)(cnt ? bars : 0);
    T->done = -1;
    recount(T);
    return n;
}
/* The song as bytes. First what version 1.0 wrote: the settings and four loops (those of the first section that
 * has loops of its own, which is A unless A was given up). Then the effect keys ("FX", from 1.1). Then the sections
 * ("SC", from 1.2): which have loops of their own, each one's progression, and the other sections' loops. An older
 * version stops reading where what it knows ends, and plays the first section. */
int fl_seq_save(uint8_t *b, int max)
{
    int p, i, k, n = 0, s, src = sec_src(), first = 0;
    if (max < FL_SONG_MAX)
        return 0;
    while (first < FL_NSEC - 1 && !(FL.sec_own >> first & 1u))
        first++;
    b[n++] = 'F'; b[n++] = 'L'; b[n++] = 'S'; b[n++] = '1';
    b[n++] = (uint8_t)FL.tempo;
    b[n++] = FL.key; b[n++] = FL.scale; b[n++] = FL.in_key;
    b[n++] = (uint8_t)(FL.quant | FL.meter << 4);        /* (the meter, from 1.3: older versions read the low bits only) */
    b[n++] = (uint8_t)(FL.countin | FL.loop_len << 4);     /* (LOOP, from 1.5: older versions take a count of 1) */
    b[n++] = FL.click; b[n++] = FL.click_lvl; b[n++] = FL.lat_ms;
    b[n++] = first == src ? FL.prog : FL.sec_prog[first];
    b[n++] = FL.part;
    for (p = 0; p < FL_NPART; p++) {
        const fl_track *T = &sec_tr[first][p];
        b[n++] = (uint8_t)fl_eng_patch_now(p);
        for (k = 0; k < FL_NKNOB; k++)
            b[n++] = (uint8_t)(fl_eng_knob_now(p, k) * 255.0f + 0.5f);
        b[n++] = FL.level[p];
        b[n++] = T->mute; b[n++] = T->style; b[n++] = (uint8_t)FL.tr[p].oct;
        n += loop_save(T, b + n);
    }
    b[n++] = 'F'; b[n++] = 'X'; b[n++] = FL_NFXKEY;      /* (version 1.0 stops reading before this) */
    for (i = 0; i < FL_NFXKEY; i++) {
        b[n++] = FL.fx_slot[i].type;
        for (k = 0; k < FL_NFXP; k++)
            b[n++] = FL.fx_slot[i].v[k];
    }
    b[n++] = 'S'; b[n++] = 'C'; b[n++] = FL_NSEC;        /* (version 1.1 stops reading before this) */
    b[n++] = FL.sec_own; b[n++] = (uint8_t)first;
    for (s = 0; s < FL_NSEC; s++)
        b[n++] = s == src ? FL.prog : FL.sec_prog[s];
    for (s = 0; s < FL_NSEC; s++) {
        if (s == first || !(FL.sec_own >> s & 1u))
            continue;
        for (p = 0; p < FL_NPART; p++) {
            b[n++] = sec_tr[s][p].mute; b[n++] = sec_tr[s][p].style;
            n += loop_save(&sec_tr[s][p], b + n);
        }
    }
    {                                    /* each sound's own knobs ("KN", from 1.6): those not as the sound was made;
                                            not the sound that plays, whose knobs are above (and read from there:
                                            kept here too, in steps of 1/254, the song came back a step off and was
                                            written again) */
        int at = n + 2, cnt = 0, i2;
        uint8_t k4[FL_NKNOB];
        b[n++] = 'K'; b[n++] = 'N'; b[n++] = 0;
        for (p = 0; p < FL_NPART; p++)
            for (i2 = 0; i2 < fl_eng_npatch(p) && i2 < FL_KMEM; i2++)
                if (i2 != fl_eng_patch_now(p) && fl_eng_knob_mem(p, i2, k4)) {
                    b[n++] = (uint8_t)p; b[n++] = (uint8_t)i2;
                    for (k = 0; k < FL_NKNOB; k++)
                        b[n++] = k4[k];
                    cnt++;
                }
        b[at] = (uint8_t)cnt;
    }
    b[n++] = 'C'; b[n++] = 'H'; b[n++] = FL.chain_n;    /* the chain ("CH", from 1.6), and PARTY */
    for (i = 0; i < FL.chain_n; i++)
        b[n++] = FL.chain[i];
    b[n++] = FL.party;
    b[n++] = 'D'; b[n++] = 'I';                         /* the DICE page ("DI", from 1.7) */
    for (p = 0; p < FL_NPART; p++)
        b[n++] = FL.imp[p];
    b[n++] = FL.dice; b[n++] = FL.hold; b[n++] = FL.ret;
    b[n++] = 'S'; b[n++] = 'V'; b[n++] = FL_NCSTYLE; b[n++] = FL_NLSTYLE;     /* each style's values ("SV", from 1.8) */
    for (s = 0; s < FL_NCSTYLE; s++)
        for (k = 0; k < 4; k++)
            b[n++] = FL.sval[1][s][k];
    for (s = 0; s < FL_NLSTYLE; s++)
        for (k = 0; k < 4; k++)
            b[n++] = FL.sval[0][s][k];
    b[n++] = 'A'; b[n++] = 'X';                         /* the FEEL and ECHO rows ("AX", from the experimental 1.9) */
    memcpy(b + n, FL.arow, 16);
    n += 16;
    b[n++] = 'S'; b[n++] = 'P'; b[n++] = FL_NSPV;       /* SPACE ("SP", its count: a later one may keep more) */
    memcpy(b + n, FL.space, FL_NSPV);
    n += FL_NSPV;
    b[n++] = 'U'; b[n++] = 'S'; b[n++] = FL_NUSER;      /* the user arps as the song keeps them, and MUTATE's figures */
    for (p = 0; p < 2; p++)
        for (k = 0; k < FL_NUSER; k++) {
            const fl_ucopy *u = &FL.ust[p][k];
            b[n++] = u->base; b[n++] = u->len;
            memcpy(b + n, u->v, 4);
            n += 4;
            b[n++] = (uint8_t)u->lane; b[n++] = (uint8_t)(u->lane >> 8);
            b[n++] = (uint8_t)(u->lane >> 16); b[n++] = (uint8_t)(u->lane >> 24);
        }
    for (p = 0; p < 2; p++) {            /* (the figure of the kept arp each part plays, for a version that keeps one
                                            figure a part: nothing moved on the machine's styles) */
        const fl_ucopy *u = ucopy(p, FL.tr[p ? FL_CHORDS : FL_LEAD].style);
        for (k = 0; k < 16; k++) {
            b[n + p * 16 + k] = (uint8_t)(u ? u->semi[k] : 0);
            b[n + 32 + p * 16 + k] = (uint8_t)(u ? u->from[k] : k);
        }
    }
    n += 64;
    {                                    /* each kept arp's own rows and figure ("UR", from 1.9): the copies the song
                                            has, each its part and slot (a byte) and 40 */
        int at = n + 2, cnt = 0;
        b[n++] = 'U'; b[n++] = 'R'; b[n++] = 0;
        for (p = 0; p < 2; p++)
            for (k = 0; k < FL_NUSER; k++) {
                const fl_ucopy *u = &FL.ust[p][k];
                if (!ucopy_ok(p, u))
                    continue;
                b[n++] = (uint8_t)(p << 3 | k);
                memcpy(b + n, u->row, 8);
                n += 8;
                memcpy(b + n, u->semi, 16);
                n += 16;
                memcpy(b + n, u->from, 16);
                n += 16;
                cnt++;
            }
        b[at] = (uint8_t)cnt;
    }
#ifndef FL_VIBE
    {                                    /* FADE and the layers that push ("FD", from FM-1 2.3): each loop that has any,
                                            its section and part (a byte) and its 32 */
        int at = n + 3, cnt = 0;
        b[n++] = 'F'; b[n++] = 'D'; b[n++] = FL.fade; b[n++] = 0;
        for (s = 0; s < FL_NSEC; s++)
            for (p = 0; p < FL_NPART; p++) {
                const fl_track *T = &sec_tr[s][p];
                int any = 0;
                for (k = 0; k < 32; k++)
                    any |= T->fb[k];
                if (!any || !T->n || (s != first && !(FL.sec_own >> s & 1u)))
                    continue;
                b[n++] = (uint8_t)(s << 2 | p);
                memcpy(b + n, T->fb, 32);
                n += 32;
                cnt++;
            }
        b[at] = (uint8_t)cnt;
    }
#endif
    return n;
}
/* a style's values as a song has them (any that does not fit: as it comes) */
static void sval_put(int chords, int style, const uint8_t *v)
{
    uint8_t home[4];
    int k, e = fl_style_engine(chords, style);
    fl_style_home(chords, style, home);
    for (k = 0; k < 4; k++)
        FL.sval[chords][style][k] = v[k] < fl_style_n(e, k) ? v[k] : home[k];
}
/* a song from before 1.8: the styles its chords and lead had, as they are now */
static void style_old(void)
{
    static const uint8_t CS[6] = {FL_CS_BLOCK, FL_CS_STRUM, FL_CS_ARP, FL_CS_ARP, FL_CS_STAB, FL_CS_STAB};
    static const uint8_t LS[4] = {FL_LS_OFF, FL_LS_ARP, FL_LS_ARP, FL_LS_TWINKLE};
    int s;
    for (s = 0; s < FL_NSEC; s++) {
        fl_track *C = &sec_tr[s][FL_CHORDS], *L = &sec_tr[s][FL_LEAD];
        int c = C->style < 6 ? C->style : 0, l = L->style < 4 ? L->style : 0;
        uint8_t *v;
        C->style = CS[c];
        v = sval(1, C->style);
        if (c == 1)                      /* STRUM was one strum a chord */
            v[FL_SK_RHYTHM] = 0;
        else if (c == 2 || c == 3) {     /* ARP up in eighths, UP DOWN in sixteenths, an octave */
            v[0] = c == 2 ? FL_OR_UP : FL_OR_UPDOWN;
            v[1] = c == 2 ? 1 : 3;
            v[2] = 0;
        } else if (c == 4)               /* PULSE: on the beats (PUSH is STAB's own) */
            v[FL_SK_RHYTHM] = 2;
        L->style = LS[l];
        if (l == 1 || l == 2)            /* ARP in eighths, FAST ARP in sixteenths */
            sval(0, FL_LS_ARP)[1] = l == 1 ? 1 : 3;
    }
}
static void ucopy_load(int c, int k, const uint8_t *b)    /* a user arp as a song keeps it (one that does not fit: none) */
{
    fl_ucopy *u = &FL.ust[c][k];
    int e, i;
    if (b[0] >= (c ? FL_NCSTYLE : FL_NLSTYLE))
        return;
    e = fl_style_engine(c, b[0]);
    if (e == FL_SE_NONE)                 /* (BLOCK, OFF: no arp is kept as those) */
        return;
    for (i = 0; i < 4; i++)
        if (b[2 + i] >= fl_style_n(e, i))
            return;
    u->base = b[0];
    u->len = b[1];
    memcpy(u->v, b + 2, 4);
    u->lane = (uint32_t)b[6] | (uint32_t)b[7] << 8 | (uint32_t)b[8] << 16 | (uint32_t)b[9] << 24;
}
static void urow_load(fl_ucopy *u, const uint8_t *b)    /* a kept arp's own rows and figure (any that does not fit:
                                                           as the song had them before) */
{
    int k, ok = 1;
    for (k = 0; k < 4; k++)
        ok &= b[k] < fl_row_n(FL_ROW_FEEL, k) && b[4 + k] < fl_row_n(FL_ROW_ECHO, k);
    for (k = 0; k < 16; k++)
        ok &= (int8_t)b[8 + k] >= -24 && (int8_t)b[8 + k] <= 24 && b[24 + k] < 16;
    if (!ok)
        return;
    memcpy(u->row, b, 8);
    memcpy(u->semi, b + 8, 16);
    memcpy(u->from, b + 24, 16);
}
static int style_ok(int p, int st)      /* a track's style a song may have: the machine's, or a user arp (CHORDS, LEAD) */
{
    return st < nstyle(p) || ((p == FL_CHORDS || p == FL_LEAD) && st >= FL_USTYLE && st < FL_USTYLE + FL_NUSER);
}
#ifndef FL_VIBE
static int fade_load(const uint8_t *b)   /* "FD": the bytes read (the loops are in already) */
{
    int i, cnt = b[3], n = 4;
    FL.fade = b[2] <= FL_FADE_MAX ? b[2] : 0;
    for (i = 0; i < cnt; i++, n += 33)
        if ((b[n] >> 2) < FL_NSEC) {
            fl_track *T = &sec_tr[b[n] >> 2][b[n] & 3];
            memcpy(T->fb, b + n + 1, 32);
        }
    return n;
}
#endif
int fl_seq_load(const uint8_t *b, int len)
{
    int p, i, k, n = 0, s, got, styles = 0;
    if (len < 15 || b[0] != 'F' || b[1] != 'L' || b[2] != 'S' || b[3] != '1')
        return 0;
    band_offer = 0;                      /* (a song of one's own: no band) */
    band_wait = band_is = -1;
    band_back = 0;
    n = 4;
    FL.tempo = b[n++];
    FL.key = b[n++] % 12; FL.scale = b[n++] % FL_NSCALE; FL.in_key = b[n] > 2 ? 1 : b[n]; n++;
    FL.meter = (uint8_t)((b[n] >> 4) < FL_NMETER ? b[n] >> 4 : 0);       /* (before the loops: their length is in its bars) */
    meter_apply();
    FL.quant = b[n++] & 3;
    FL.loop_len = (uint8_t)((b[n] >> 4) < FL_NLOOP ? b[n] >> 4 : 0);
    FL.countin = (b[n++] & 15) > 2 ? 1 : b[n - 1] & 15;
    FL.click = b[n++] > FL_CLICK_ON ? FL_CLICK_AUTO : b[n - 1];      /* (a song of 1.1 with the click on: AUTO) */
    FL.click_lvl = b[n++] > 10 ? 6 : b[n - 1]; FL.lat_ms = b[n++] > 40 ? 12 : b[n - 1];
    FL.prog = b[n++]; FL.part = b[n++] & 3;
    if (FL.prog >= fl_nprog())
        FL.prog = 0;
    fl_eng_knob_forget();                /* (the sounds' own knobs: the song's, or as made) */
    FL.chain_n = 0;
    FL.party = 1;
#ifndef FL_VIBE
    FL.fade = 0;                         /* (a song from before 2.3: FADE OFF) */
#endif
    dice_home();                         /* (a song from before 1.7: its loops as played) */
    sval_home();
    memcpy(FL.space, SPPRE[0].v, FL_NSPACE);     /* (one from before SPACE: the echo and room it was made with) */
    sends_home();
    FL.space_pre = sp_base = 0;
    memset(sec_tr, 0, sizeof sec_tr);
    FL.tr = sec_tr[0];
    FL.sec = 0;
    FL.sec_own = 1;
    sec_lost = 0;
    FL.sec_last = 1;
    FL.sec_next = FL.fill = 0;
    memset(FL.sec_prog, 0, sizeof FL.sec_prog);
    for (p = 0; p < FL_NPART; p++) {
        fl_track *T = &FL.tr[p];
        if (n + 12 > len)
            return 0;
        fl_eng_patch(p, b[n++]);
        for (k = 0; k < FL_NKNOB; k++)
            fl_eng_knob(p, k, (float)b[n++] * (1.0f / 255.0f));
#ifdef FL_VIBE
        for (k = 0; k < FL_NKNOB; k++) {        /* a knob as the sound was made: there to the hair, not on the song's
                                                   step beside it (it sounds and reads as when the song was kept) */
            float made = fl_eng_knob_home(p, k);
            if ((uint8_t)(made * 255.0f + 0.5f) == (uint8_t)(fl_eng_knob_now(p, k) * 255.0f + 0.5f))
                fl_eng_knob(p, k, made);
        }
#endif
        FL.level[p] = b[n++] > 32 ? 22 : b[n - 1];
        fl_eng_level(p, (float)FL.level[p] * (1.0f / 32.0f));
        T->mute = b[n++] != 0;
        T->style = b[n++];
        if (!style_ok(p, T->style))
            T->style = 0;
        T->oct = (int8_t)b[n++];
        if (T->oct < -3 || T->oct > 3)
            T->oct = HOME_OCT[p];
        got = loop_load(T, b + n, len - n);
        if (got < 0)
            return 0;
        n += got;
    }
    for (i = 0; i < FL_NFXKEY; i++)      /* the effect keys: as the song has them, or (a song of version 1.0) as they come */
        fx_home(i);
    if (n + 3 <= len && b[n] == 'F' && b[n + 1] == 'X') {
        int cnt = b[n + 2];
        n += 3;
        for (i = 0; i < cnt && n + 1 + FL_NFXP <= len; i++, n += 1 + FL_NFXP)
            if (i < FL_NFXKEY && b[n] < FL_NFXT) {
                fx_type(i, b[n]);
                for (k = 0; k < FL_NFXP; k++)
                    if (b[n + 1 + k] < fl_eng_fx_def(b[n])->p[k].n)
                        FL.fx_slot[i].v[k] = b[n + 1 + k];
            }
    }
    if (n + 5 + FL_NSEC <= len && b[n] == 'S' && b[n + 1] == 'C' && b[n + 2] == FL_NSEC) {     /* the sections */
        int own = b[n + 3] & ((1 << FL_NSEC) - 1), first = b[n + 4];
        n += 5;
        if (first >= FL_NSEC || !(own >> first & 1))
            return 0;
        for (s = 0; s < FL_NSEC; s++, n++)
            FL.sec_prog[s] = b[n] < fl_nprog() ? b[n] : 0;
        if (first) {                     /* (A was given up: what was read is the first section that is its own) */
            memcpy(sec_tr[first], sec_tr[0], sizeof sec_tr[0]);
            memset(sec_tr[0], 0, sizeof sec_tr[0]);
        }
        for (s = 0; s < FL_NSEC; s++) {
            if (s == first || !(own >> s & 1))
                continue;
            for (p = 0; p < FL_NPART; p++) {
                fl_track *T = &sec_tr[s][p];
                if (n + 5 > len)
                    return 0;
                T->mute = b[n++] != 0;
                T->style = style_ok(p, b[n]) ? b[n] : 0;
                n++;
                T->oct = sec_tr[first][p].oct;
                got = loop_load(T, b + n, len - n);
                if (got < 0)
                    return 0;
                n += got;
            }
        }
        FL.sec_own = (uint8_t)own;
        FL.sec = (uint8_t)first;         /* the song opens in its first section */
        FL.tr = sec_tr[first];
        FL.prog = FL.sec_prog[first];
        FL.sec_last = (uint8_t)((first + 1) % FL_NSEC);
        if (n + 3 <= len && b[n] == 'K' && b[n + 1] == 'N') {        /* each sound's own knobs */
            int cnt = b[n + 2];
            n += 3;
            for (i = 0; i < cnt && n + 2 + FL_NKNOB <= len; i++, n += 2 + FL_NKNOB)
                if (b[n] < FL_NPART && b[n + 1] != fl_eng_patch_now(b[n]))   /* (the sound that plays has its knobs) */
                    fl_eng_knob_mem_set(b[n], b[n + 1], b + n + 2);
        }
        if (n + 3 <= len && b[n] == 'C' && b[n + 1] == 'H' && b[n + 2] <= FL_CHAIN && n + 4 + b[n + 2] <= len) {
            int cnt = b[n + 2];
            n += 3;
            for (i = 0; i < cnt; i++)
                FL.chain[i] = b[n + i] < FL_NSEC ? b[n + i] : 0;
            FL.chain_n = (uint8_t)cnt;
            FL.chain_at = 0;
            n += cnt;
            FL.party = b[n++] != 0;
            if (n + 2 + FL_NPART + 3 <= len && b[n] == 'D' && b[n + 1] == 'I') {
                n += 2;
                for (p = 0; p < FL_NPART; p++)
                    FL.imp[p] = b[n++] > FL_IMP_MAX ? 0 : b[n - 1];
                FL.dice = b[n] >= 1 && b[n] <= 99 ? b[n] : 1;
                FL.hold = b[n + 1] <= 2 ? b[n + 1] : 0;
                FL.ret = b[n + 2] <= 3 ? b[n + 2] : 1;
                n += 3;
                if (n + 4 <= len && b[n] == 'S' && b[n + 1] == 'V' && n + 4 + 4 * (b[n + 2] + b[n + 3]) <= len) {
                    int nc = b[n + 2], nl = b[n + 3];
                    n += 4;
                    for (i = 0; i < nc; i++, n += 4)
                        if (i < FL_NCSTYLE)
                            sval_put(1, i, b + n);
                    for (i = 0; i < nl; i++, n += 4)
                        if (i < FL_NLSTYLE)
                            sval_put(0, i, b + n);
                    styles = 1;
                    if (n + 18 <= len && b[n] == 'A' && b[n + 1] == 'X') {
                        int c, r;
                        n += 2;
                        for (c = 0; c < 2; c++)
                            for (r = 0; r < 2; r++)
                                for (k = 0; k < 4; k++, n++)
                                    if (b[n] < fl_row_n(r ? FL_ROW_ECHO : FL_ROW_FEEL, k))
                                        FL.arow[c][r][k] = b[n];
                        if (n + 3 <= len && b[n] == 'S' && b[n + 1] == 'P' && n + 3 + b[n + 2] <= len) {
                            int ns = b[n + 2];
                            n += 3;
                            for (k = 0; k < ns; k++, n++)
                                if (k < FL_NSPV && b[n] < fl_seq_space_n(k))
                                    FL.space[k] = b[n];
                            space_named();
                            sp_base = FL.space_pre < FL_NSPPRE ? FL.space_pre : 0;
                            if (n + 3 <= len && b[n] == 'U' && b[n + 1] == 'S' &&
                                n + 3 + 2 * b[n + 2] * 10 + 64 <= len) {
                                int nu = b[n + 2], c;
                                n += 3;
                                for (c = 0; c < 2; c++)
                                    for (k = 0; k < nu; k++, n += 10)
                                        if (k < FL_NUSER)
                                            ucopy_load(c, k, b + n);
                                for (c = 0; c < 2; c++)    /* (a song from before "UR": one figure and one
                                                              pair of rows a part, every kept arp's) */
                                    for (i = 0; i < FL_NUSER; i++) {
                                        fl_ucopy *u = &FL.ust[c][i];
                                        memcpy(u->row, FL.arow[c], sizeof u->row);
                                        for (k = 0; k < 16; k++) {
                                            int8_t sm = (int8_t)b[n + c * 16 + k];
                                            uint8_t fr = b[n + 32 + c * 16 + k];
                                            u->semi[k] = (int8_t)(sm >= -24 && sm <= 24 ? sm : 0);
                                            u->from[k] = fr < 16 ? fr : (uint8_t)k;
                                        }
                                    }
                                n += 64;
                                if (n + 3 <= len && b[n] == 'U' && b[n + 1] == 'R' && n + 3 + b[n + 2] * 41 <= len) {
                                    nu = b[n + 2];
                                    n += 3;
                                    for (i = 0; i < nu; i++, n += 41)
                                        if (b[n] < 2 * FL_NUSER)
                                            urow_load(&FL.ust[b[n] >> 3][b[n] & 7], b + n + 1);
#ifndef FL_VIBE
                                    if (n + 4 <= len && b[n] == 'F' && b[n + 1] == 'D' && n + 4 + b[n + 3] * 33 <= len)
                                        n += fade_load(b + n);
#endif
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    space_apply();
    if (!styles)
        style_old();
    for (s = 0; s < FL_NSEC; s++)        /* a kept arp the song has no copy of (one cut short): the style off */
        for (p = FL_CHORDS; p <= FL_LEAD; p++) {
            const fl_ucopy *u = ucopy(p == FL_CHORDS, sec_tr[s][p].style);
            if (u && !ucopy_ok(p == FL_CHORDS, u))
                sec_tr[s][p].style = 0;
        }
    mu_home(0, FL.tr[FL_LEAD].style);
    mu_home(1, FL.tr[FL_CHORDS].style);
    fx_apply();
    tempo_apply();
    fl_eng_click_level((float)FL.click_lvl * 0.1f);
    return n;
}

void fl_seq_init(void)
{
    int p, k;
    memset(&FL, 0, sizeof FL);
    band_offer = 0;
    band_wait = band_is = -1;
    band_back = play_went = 0;
    deck_n = 0;
    dice_home();
    sval_home();
    sends_home();
    space_set(0);
    memset(&lp, 0, sizeof lp);
    lk_n = ll_n = 0;
    lk_keys = 0;
    eq_n = 0;
    memset(mv, 0, sizeof mv);
    for (p = 0; p < FL_NPART; p++)
        last_note[p] = -1;
    wander_sig = 0xFFFFFFFFu;
    imp_steps = 0;
    imp_asks = IMP_ASKS;
    memset(sec_tr, 0, sizeof sec_tr);
    FL.tr = sec_tr[0];
    FL.sec_own = 1;                      /* A; B and C are the same as it until something is changed in them */
    FL.sec_last = 1;
    fill_fig = 0;
    sec_press = 0;
    sec_lost = 0;
    memset(held, 0, sizeof held);
    memset(cp, 0, sizeof cp);
    memset(ring, 0, sizeof ring);
    qa_w = qa_r = 0;
    for (k = 0; k < FL_NE; k++)
        turns[k] = 0;
    for (k = 0; k < FL_NKEY; k++)
        tap_ms[k] = 0x80000000u;
    for (p = 0; p < FL_NPART; p++) {
        ring_w[p] = 0;
        FL.level[p] = FL_LEVEL_HOME;
        FL.tr[p].oct = HOME_OCT[p];
        FL.tr[p].done = -1;
        imp_pass[p] = -1;
        fl_eng_level(p, 22.0f / 32.0f);
    }
    FL.tempo = 120;
    meter_apply();
    FL.in_key = 1;
    FL.countin = 1;
    FL.click = FL_CLICK_AUTO;
    FL.click_lvl = 6;
    FL.lat_ms = 12;
    FL.party = 1;
    FL.part = FL_LEAD;
    FL.prog_step = -1;
    clk_acc = 0;
    free_tick = 0;
    bfired = bdown;                      /* (a button still down, as when HOME brought the last song back: its letting
                                            go is not a tap) */
    sel_new = 0;
    chord_key = roll_key = -1;
    roll_period = pads = 0;
    prog_playing = -1;
    prog_was = 0;
    for (k = 0; k < FL_NFXT; k++)        /* (a song that takes another's place, the last one back or the computer's: an effect
                                            that was locked is off in the engine too. It sounded on for good, and HOME did
                                            not let it go) */
        fl_eng_fx(k, 0);
    fx_now = 0;
    fx_rest = 0;
    fx_clock = 0;
    for (k = 0; k < FL_NFXKEY; k++) {
        fx_stamp[k] = 0;
        fx_home(k);
    }
    memset(drum_t, 0, sizeof drum_t);
    tempo_apply();
    fl_eng_click_level(0.6f);
}

#ifdef FL_VIBE
/* (VIBE 2.10.1) What is on as a DAW saves its project, and no part of the song: the effects that are locked (and which was
 * pressed last), the chord changes and the moves that stay on */
int fl_seq_now_save(uint8_t *b)
{
    int i, j, n = 0;
    b[n++] = 'N'; b[n++] = '1';
    b[n++] = (uint8_t)FL.fx_latch; b[n++] = (uint8_t)(FL.fx_latch >> 8);
    b[n++] = (uint8_t)FL.mods_latch; b[n++] = (uint8_t)(FL.mods_latch >> 8);
    b[n++] = (uint8_t)FL.moves_latch; b[n++] = (uint8_t)(FL.moves_latch >> 8);
    for (i = 0; i < FL_NFXKEY; i++) {    /* (its place in the order they were pressed in) */
        for (b[n] = 0, j = 0; j < FL_NFXKEY; j++)
            b[n] += fx_stamp[j] < fx_stamp[i];
        n++;
    }
    return n;
}
void fl_seq_now_load(const uint8_t *b, int n)    /* after fl_seq_init or fl_seq_load, the song stands */
{
    uint16_t mods = 0;
    int i;
    if (n < FL_NOW_MAX || b[0] != 'N' || b[1] != '1')
        return;
    for (i = 0; i < 11; i++)
        mods |= (uint16_t)fl_black_mod(i);
    FL.fx_latch = (uint16_t)(b[2] | b[3] << 8);
    FL.mods_latch = (uint16_t)(b[4] | b[5] << 8) & mods;
    FL.moves_latch = (uint16_t)(b[6] | b[7] << 8) & 0x7FFu;
    for (i = 0; i < FL_NFXKEY; i++)
        fx_stamp[i] = b[8 + i] & 15u;
    fx_clock = 16;
    fx_rest = locked_as(FX_HOLDS | 1u << FL_FX_BUILD);
    fx_apply();
}
#endif

/* (VIBE 2.5.0) the DAW's parameters: a value set from outside, as its knob or button would have set it */
void fl_seq_set_level(int p, int v)
{
    FL.level[p] = (uint8_t)clampi(v, 0, 32);
    fl_eng_level(p, (float)FL.level[p] * (1.0f / 32.0f));
}
void fl_seq_set_mute(int p, int on)
{
    if (!FL.tr[p].mute != !on)
        mute_flip(p);
}
static const char *const INTEN_NAME[FL_INTEN_MAX + 1] = {"KICK", "SNARE", "HATS", "BASS", "BASSLINE", "CHORDS", "LEAD",
                                                         "ALL"};
const char *fl_seq_intensity_name(int v) { return INTEN_NAME[clampi(v, 0, FL_INTEN_MAX)]; }
int fl_seq_intensity(void) { return inten; }
void fl_seq_set_intensity(int v)         /* (the audio flow) a part that goes out lets go at once, as a muted one does */
{
    int was = inten;
    inten = (uint8_t)clampi(v, 0, FL_INTEN_MAX);
    if (inten >= was)
        return;
    if (!inten_hears(FL_CHORDS, -1)) {
        chord_end(1);
        chord_end(2);
        fl_eng_release(FL_CHORDS, 1);
        fl_eng_release(FL_CHORDS, 2);
    }
    if (!inten_hears(FL_LEAD, -1)) {
        ll_n = 0;                        /* (what the lead's style had of the loop) */
        if (!lk_n)                       /* (its player plays the keys held too: those play on) */
            sp_end(&lp);
        fl_eng_release(FL_LEAD, 1);
        fl_eng_release(FL_LEAD, 2);
    }
    if (!inten_hears(FL_BASS, -1)) {
        fl_eng_release(FL_BASS, 1);
        fl_eng_release(FL_BASS, 2);
    }
}
void fl_seq_set_space(int k, int v)
{
    if (k < 0 || k >= FL_NSPV)
        return;
    FL.space[k] = (uint8_t)clampi(v, 0, fl_seq_space_n(k) - 1);
    if (k < FL_NSPACE) {
        fl_eng_space(k, FL.space[k]);
        space_named();
    } else
        send_apply((k - FL_NSPACE) % FL_NPART);
}
