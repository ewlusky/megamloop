/* FMLOOP for the VIBE FM: the same player, sound and picture as FMLOOP on the FM-1 (../app/fl_seq.c, fl_engine.c,
 * fl_music.c, fl_view.c, compiled as they are), joined to the VIBE FM SDK. SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky).
 *
 * Who does what:
 *   the control flow (vibe_on_event, vibe_on_draw)   turns pads, keys, buttons, knobs and touches into the FM-1's
 *                                                   presses and turns, and puts them on a queue; draws; keeps the song
 *   the audio flow (vibe_on_audio)                   takes the queue, runs the player and the engine at 44.1 kHz (the
 *                                                   rate FMLOOP is made and tested at) and brings the sound to the
 *                                                   host's rate with a windowed-sinc converter (none at 44.1 kHz)
 * The VIBE FM's own: four parts on pads 1-4, twelve effect keys on pads 5-16 with nothing to hold, the sections on
 * F1-F4, the 480 x 320 screen (the FM-1's picture, the pad map, the keys that fit the chord, the four values), the
 * picture three times as large on the stage, and the FM-1's own picture on an FM-1 that plays it over VIBE FM Link. */
#include "vibe.h"
#include "vibe_gfx.h"
#include "vibe_dsp.h"
#include "fl_seq.h"
#include "fl_view.h"
#include "fl_ctl_gen.h"
#include "tape.h"

void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);

VIBE_PARALLEL_AUDIO

#define ESR 44100                        /* the engine's rate */
static const char *const PART[FL_NPART] = {"DRUMS", "BASS", "CHORDS", "LEAD"};
static const uint16_t PARTCOL[FL_NPART] = {0xFC68u, 0x9B5Fu, 0x2E36u, 0xFE87u};    /* fl_art.h's bodies */
static uint32_t rgb(uint16_t c) { return (uint32_t)(c >> 11 << 19 | (c >> 5 & 63u) << 10 | (c & 31u) << 3); }
#define C_BG 0x0B1020u
#define C_BG2 0x121A38u
#define C_LINE 0x283A6Au
#define C_DIM 0x6A7A96u
#define C_TEXT 0xF2F0DEu
#define C_GOLD 0xFFD166u
#define C_RED 0xFF4D6Au
#define C_GREEN 0x86EE9Au
#define C_INK 0x10121Cu

/* =============================================================== the queue: control flow -> audio flow === */
enum { Q_KEY, Q_BTN, Q_TURN, Q_SAY, Q_TAPE, Q_PARAM, Q_CLK, Q_PUSH, Q_BAND, Q_HUSH };
typedef struct {
    uint8_t t, id;
    int16_t v;
} qcmd;
#define QN 512u
static qcmd Q[QN];
static uint32_t q_w, q_r;                /* q_w: the control flow's, q_r: the audio flow's */
static uint32_t eng_ms;                  /* the engine's clock, ms (the audio flow's) */

static void put(int t, int id, int v)
{
    uint32_t w = q_w, r = __atomic_load_n(&q_r, __ATOMIC_ACQUIRE);
    if (w - r >= QN)
        return;
    Q[w % QN].t = (uint8_t)t;
    Q[w % QN].id = (uint8_t)id;
    Q[w % QN].v = (int16_t)v;
    __atomic_store_n(&q_w, w + 1u, __ATOMIC_RELEASE);
}
static int q_empty(void) { return __atomic_load_n(&q_r, __ATOMIC_ACQUIRE) == q_w; }
static void param_apply(int i, int v);   /* (the DAW's parameters, below) */
static int clk_play(int down);           /* (CLK IN, below: PLAY from a stop waits for the next pulse) */
static void clk_in(int v);
static void clk_wait_no_more(void);
/* 2.10.2: STOP while the song stands ends what still sounds: a long crash, an echo with all its REPEATS at a slow tempo
   (half a minute), the lead's latched keys, a key still down or one whose end never came. The voices let go at once, all
   that is heard fades over 30 ms, and then the echo and the room are emptied. Whatever is played while it fades ends the
   fade, and is heard. */
#define HUSH_FADE 40                     /* steps of 32 frames */
#define HUSH_ALL 56                      /* and a little of nothing: a voice cut short takes 28 ms to be gone */
static int hush;                         /* 0, or which step of it comes next */
static void hush_begin(void)
{
    clk_wait_no_more();                  /* (PLAY waiting for CLK IN's next pulse: it waits no more) */
    if (FL.run)
        return;
    fl_seq_hush(eng_ms);
    hush = 1;
}
static void hush_end(void)
{
    if (hush)
        fl_eng_hush();
    hush = 0;
}
/* 2.10.2: a tap on a laptop's trackpad lets a key go a millisecond or two after it was pressed. Both fell into one step of
   the sound, and nothing was heard. No finger is that quick: the end of a hand's key (UP_HAND: the VIBE's keys, the
   stage's, an effect's pad) that comes within 30 ms of its beginning waits until the key has been down for 100. It waits
   here, in the audio flow, so it needs no picture, and a loop keeps the note as it was heard. MIDI ends where it says. */
#define TAP_QUICK 30u
#define TAP_LEN 100u
#define UP_HAND 2                        /* (Q_KEY's v: 1 down, 0 up, 2 up by a hand) */
static int slid;                         /* the control flow: a pointer went on to the next key: this one ends here */
static uint32_t tap_t0[FL_NKEY], tap_wait;       /* when each key went down (eng_ms), and whose end waits (a bit a key) */
static void tap_ends(uint32_t ms)
{
    int k;
    for (k = 0; tap_wait && k < FL_NKEY; k++)
        if ((tap_wait >> k & 1u) && ms - tap_t0[k] >= TAP_LEN) {
            tap_wait &= ~(1u << k);
            fl_seq_key(k, 0, ms);
        }
}
static void key_in(int k, int v, uint32_t ms)
{
    if (k < 0 || k >= FL_NKEY)
        return;
    if (v == UP_HAND && ms - tap_t0[k] < TAP_QUICK) {
        tap_wait |= 1u << k;
        return;
    }
    if (tap_wait >> k & 1u) {            /* (down again before that: the first one ends here) */
        tap_wait &= ~(1u << k);
        fl_seq_key(k, 0, ms);
    }
    if (v == 1) {
        tap_t0[k] = ms;
        hush_end();
    }
    fl_seq_key(k, v == 1, ms);
}
static void drain(void)                  /* the audio flow */
{
    uint32_t w = __atomic_load_n(&q_w, __ATOMIC_ACQUIRE), r = q_r, ms = eng_ms;
    tap_ends(ms);
    for (; r != w; r++) {
        const qcmd *c = &Q[r % QN];
        switch (c->t) {
        case Q_KEY: key_in(c->id, c->v, ms); break;
        case Q_BTN:
            if (c->id != FL_B_PLAY || !clk_play(c->v))
                fl_seq_button(c->id, c->v, ms);
            break;
        case Q_TURN: fl_seq_turn(c->id, c->v); break;
        case Q_TAPE: tape_cmd(c->id, c->v); break;
        case Q_PARAM: param_apply(c->id, c->v); break;
        case Q_CLK: clk_in(c->v); break;
        case Q_PUSH: fl_seq_push(c->id); break;
        case Q_BAND: fl_seq_band_ask(c->v); break;
        case Q_HUSH: hush_begin(); break;
        default: fl_seq_say(c->id); break;
        }
    }
    __atomic_store_n(&q_r, r, __ATOMIC_RELEASE);
}

/* ============================================================================ the sound (audio flow) === */
/* the converter: 32 taps of a Blackman-windowed sinc, 512 phases. Upward (48, 96 kHz) it cuts at 21 kHz, so nothing
   the chip voices make above that comes back as a mirror; downward it cuts below the host's half rate */
#define RT 32
#define RP 512
#define RN 2048
static float RK[RP + 1][RT];
static float host_sr = 48000.0f;
static float bl[RN], br[RN];
static int bn, pass;
static double bpos, bstep;
static uint64_t efr;
static int32_t elr[64];

static double dsin(double x)             /* sin, radians, to double precision (only for the table) */
{
    const double PI = 3.14159265358979323846;
    double s = 1.0, x2, t, r;
    int k;
    x -= 2.0 * PI * (double)(int64_t)(x / (2.0 * PI));
    if (x > PI) x -= 2.0 * PI;
    if (x < -PI) x += 2.0 * PI;
    if (x > PI / 2) x = PI - x;
    if (x < -PI / 2) x = -PI - x;
    x2 = x * x;
    t = x;
    r = x;
    for (k = 1; k < 12; k++) {
        t *= -x2 / (double)((2 * k) * (2 * k + 1));
        r += t;
    }
    (void)s;
    return r;
}
static void conv_init(float sr)
{
    const double PI = 3.14159265358979323846;
    double fc = 0.478 * (sr < ESR ? (double)sr / ESR : 1.0);
    int p, m;
    host_sr = sr;
    pass = sr > ESR - 1.0f && sr < ESR + 1.0f;
    bstep = (double)ESR / (double)sr;
    for (p = 0; p <= RP; p++) {
        double f = (double)p / RP, sum = 0.0, h[RT];
        for (m = 0; m < RT; m++) {
            double t = (double)(m - 15) - f, x = 2.0 * fc * t;
            double s = x > -1e-9 && x < 1e-9 ? 1.0 : dsin(PI * x) / (PI * x);
            double w = t <= -16.0 || t >= 16.0 ? 0.0 : 0.42 + 0.5 * dsin(PI * t / 16.0 + PI / 2) + 0.08 * dsin(PI * t / 8.0 + PI / 2);
            h[m] = s * w;
            sum += h[m];
        }
        for (m = 0; m < RT; m++)
            RK[p][m] = (float)(h[m] / sum);
    }
    bn = 0;
    bpos = pass ? 0.0 : 15.0;
    memset(bl, 0, sizeof bl);
    memset(br, 0, sizeof br);
    tape_init(sr, bstep, bpos, pass);
}
static uint64_t hf;                      /* host frames before this block (MIDI out) */
static int eng_n;                        /* the host frame of this block the engine is at (a pulse taken now came here) */
static void midi_scan(uint64_t at);
static void eng32(int n)                 /* 32 frames more from the engine (n: the host frame of this block we are at) */
{
    int i;
    if (bn + 32 > RN)
        bn = RN - 32;                    /* (never: what is used is let go after every block) */
    eng_n = n;
    drain();
    if (FL.run)
        hush_end();
    fl_seq_render(elr, 32, 1.0f, eng_ms);
    {                                    /* buffer place bn comes out when the converter's place bpos reaches it, and what
                                            these frames play is in the next ones (FL_ENG_LATE) */
        double ahead = ((double)(bn + FL_ENG_LATE) - bpos) / bstep;
        midi_scan(hf + (uint64_t)(n + (ahead > 0.0 ? ahead : 0.0)));
    }
    efr += 32;
    __atomic_store_n(&eng_ms, (uint32_t)(efr * 1000u / ESR), __ATOMIC_RELEASE);
    for (i = 0; i < 32; i++) {
        bl[bn + i] = (float)elr[2 * i] * (1.0f / 8388608.0f);
        br[bn + i] = (float)elr[2 * i + 1] * (1.0f / 8388608.0f);
    }
    if (hush) {
        for (i = 0; i < 32; i++) {
            float g = 1.0f - ((float)(hush - 1) + (float)i * (1.0f / 32.0f)) * (1.0f / HUSH_FADE);
            bl[bn + i] *= g > 0.0f ? g : 0.0f;
            br[bn + i] *= g > 0.0f ? g : 0.0f;
        }
        if (++hush > HUSH_ALL)
            hush_end();
    }
    bn += 32;
}
static float lim(float x)                /* the band is limited already; IN 1 heard on top of it is kept under 1 too */
{
    float a = x < 0.0f ? -x : x, u;
    if (a <= 0.9f)
        return x;
    u = (a - 0.9f) * 10.0f;
    a = 0.9f + 0.1f * u / (1.0f + u);
    return x < 0.0f ? -a : a;
}
/* ============================================================== MIDI out (SDK 9: audio flow) === */
/* What the band plays, as it is heard: drums on channel 10 as General MIDI notes, bass on 2, chords on 3, the lead on
   4. It is read off the engine every 32 frames (a voice held: its note on; let go, stolen or slid to another note: off),
   so a note never hangs, whatever played it (a loop, a style, the keys, a gate). Each message is stamped with the host
   frame its sound comes out on; one that falls in a later block waits for it. With FMLOOP as the clock (no DAW or
   MIDI clock leading) it also sends the clock and START and STOP. The MIDI out parameter turns it off. */
static const uint8_t MCH[FL_NPART] = {9, 1, 2, 3};
static const uint8_t GM[FL_NDRUM] = {36, 35, 38, 39, 37, 42, 46, 82, 45, 47, 50, 49, 56, 75, 81, 57};
static volatile int midi_on = 1;         /* the control flow's (the parameter) */
typedef struct { uint64_t at; uint8_t st, d1, d2; } mev;
#define MQN 512u
static mev MQ[MQN];
static uint32_t mq_w, mq_r;
#define VMAX 32
static uint8_t vh[VMAX], vp[VMAX], vn[VMAX];
static uint32_t vid[VMAX];
static uint8_t nref[FL_NPART][128];
static unsigned dseen[FL_NDRUM];
static uint64_t doff[FL_NDRUM];          /* a drum's note off, when (0: none) */
static int m_was, m_run;
static float m_tempo;                    /* the tempo FMLOOP's MIDI clock was last given */
static float clk_tempo_out(void);        /* (CLK IN, below: its tempo while it leads, else 0) */
static void mpush(uint64_t at, int st, int d1, int d2)
{
    if (mq_w - mq_r >= MQN)
        return;
    MQ[mq_w % MQN].at = at;
    MQ[mq_w % MQN].st = (uint8_t)st;
    MQ[mq_w % MQN].d1 = (uint8_t)d1;
    MQ[mq_w % MQN].d2 = (uint8_t)d2;
    mq_w++;
}
static void m_off(uint64_t at, int p, int n)
{
    if (nref[p][n] && --nref[p][n] == 0 && m_was)
        mpush(at, 0x80 | MCH[p], n, 0);
}
static void m_all_off(uint64_t at)       /* every note sent lets go (MIDI out turned off) */
{
    int p, n, d;
    for (p = 0; p < FL_NPART; p++)
        for (n = 0; n < 128; n++)
            if (nref[p][n])
                mpush(at, 0x80 | MCH[p], n, 0);
    for (d = 0; d < FL_NDRUM; d++)
        if (doff[d]) {
            mpush(at, 0x89, GM[d], 0);
            doff[d] = 0;
        }
}
/* =========================================== CV OUT and GATE OUT (2.8: the rear's 3.5 mm jacks, audio flow) === */
/* One part plays a modular. BASS or LEAD: GATE OUT is 5 V while one of the part's notes is held, and drops to 0 V for one
   block when a new note comes while it is high, so the modular's envelope starts again; a note shorter than a block is
   still a block long. CV OUT is the part's newest note held, 1 V an octave, 0 V at C1 (the bass plays from about A1,
   0.75 V), and it holds between notes. KICK: GATE OUT opens for a sixteenth on every kick (both kick drums), CV OUT is
   the kick's accent, 0 to 5 V. OFF: both at 0 V. A muted part, or one INTENSITY has taken out, plays no notes here
   either. The voices are read every 32 frames of the engine (with MIDI out) and the jacks are set once a block. */
enum { CV_OFF, CV_BASS, CV_LEAD, CV_KICK, CV_N };
static const char *const CVW[CV_N] = {"OFF", "BASS", "LEAD", "KICK"};
static volatile int cv_mode = CV_BASS;   /* the control flow's (the parameter) */
static int cv_m = -1, cv_began, cv_held, cv_g, cv_owe;
static uint32_t cv_ser;
static float cv_v;
static int32_t cv_left;                  /* KICK: host frames its gate stays open */
static void cv_scan(void)                /* every 32 frames of the engine, before the drums are read */
{
    int m = cv_mode, i, nv, best = -1, part;
    uint32_t bs = 0;
    if (m != cv_m) {                     /* another part, or off: from nothing */
        cv_m = m;
        cv_began = cv_held = cv_owe = 0;
        cv_ser = 0;
        cv_left = 0;
        cv_v = 0.0f;
    }
    if (m != CV_BASS && m != CV_LEAD)
        return;
    part = m == CV_BASS ? FL_BASS : FL_LEAD;
    nv = fl_eng_nvoice();
    for (i = 0; i < nv; i++) {
        int pp, n;
        uint32_t id;
        float vel;
        if (fl_eng_voice(i, &pp, &n, &id, &vel) && pp == part && n >= 0 && n < 128 && (best < 0 || (int32_t)(id - bs) > 0)) {
            best = n;
            bs = id;
        }
    }
    cv_held = best >= 0;
    if (best >= 0) {
        if ((int32_t)(bs - cv_ser) > 0) {    /* a newer note than any before: the envelope starts again */
            cv_began = 1;
            cv_ser = bs;
        }
        cv_v = (float)(best - 24) * (1.0f / 12.0f);
    }
}
static void cv_kick(float vel)           /* a kick: KICK's gate for a sixteenth, its accent on CV OUT */
{
    float t = FL.tempo > 0 ? (float)FL.tempo : 120.0f;
    cv_began = 1;
    cv_v = 5.0f * (vel < 0.0f ? 0.0f : vel > 1.0f ? 1.0f : vel);
    cv_left = (int32_t)(host_sr * 15.0f / t);
}
static void cv_block(int frames)         /* the end of a block: the jacks */
{
    int g;
    union { float f; uint32_t u; } b;
    if (cv_m <= CV_OFF || cv_m >= CV_N) {
        cv_g = cv_owe = cv_began = 0;
        vibe_gate_out(0);
        vibe_cv_out(0.0f);
        return;
    }
    if (cv_m == CV_KICK) {
        cv_held = cv_left > 0;
        cv_left = cv_left > frames ? cv_left - frames : 0;
    }
    if (cv_began && cv_g) {              /* a new note while the gate is high: one block low */
        g = 0;
        cv_owe = 1;
    } else if (cv_began || cv_owe) {     /* a new note: at least one block high */
        g = 1;
        cv_owe = 0;
    } else
        g = cv_held;
    cv_began = 0;
    cv_g = g;
    b.f = cv_v;
    if (((b.u >> 23) & 255u) == 255u)    /* (never a NaN or an infinity on a jack: by the bits, -ffast-math) */
        cv_v = 0.0f;
    vibe_gate_out(g);
    vibe_cv_out(cv_v < 0.0f ? 0.0f : cv_v > 5.0f ? 5.0f : cv_v);
}
static void midi_scan(uint64_t at)       /* after each 32 frames of the engine; at: the host frame they come out on */
{
    int i, nv = fl_eng_nvoice(), on = midi_on;
    uint64_t gap = (uint64_t)(host_sr * 0.05f);
    cv_scan();
    if (on != m_was) {
        if (!on)
            m_all_off(at);
        m_was = on;
    }
    for (i = 0; i < FL_NDRUM; i++) {
        float vel;
        unsigned h = fl_eng_drum_hits(i, &vel);
        if (h == dseen[i])
            continue;
        dseen[i] = h;
        if (i < 2 && cv_m == CV_KICK)    /* (GM 36 and 35: the kicks) */
            cv_kick(vel);
        if (!on)
            continue;
        if (doff[i])
            mpush(at, 0x89, GM[i], 0);
        mpush(at, 0x99, GM[i], 1 + (int)((vel < 0.0f ? 0.0f : vel > 1.0f ? 1.0f : vel) * 126.0f + 0.5f));
        doff[i] = at + gap;
    }
    for (i = 0; i < nv && i < VMAX; i++) {
        int p, n, held;
        uint32_t id;
        float vel;
        held = fl_eng_voice(i, &p, &n, &id, &vel);
        if (vh[i] && (!held || p != vp[i] || n != vn[i] || id != vid[i]))
            m_off(at, vp[i], vn[i]);
        if (held && (!vh[i] || p != vp[i] || n != vn[i] || id != vid[i]) && n < 128) {
            if (nref[p][n]++ == 0 && on)
                mpush(at, 0x90 | MCH[p], n, 1 + (int)((vel < 0.0f ? 0.0f : vel > 1.0f ? 1.0f : vel) * 126.0f + 0.5f));
            vp[i] = (uint8_t)p;
            vn[i] = (uint8_t)n;
            vid[i] = id;
        }
        vh[i] = (uint8_t)held;
    }
}
static void midi_block(int frames)       /* the end of a block: what falls in it goes out, and the clock's START, STOP */
{
    uint64_t end = hf + (uint64_t)frames;
    int d, run = FL.run != 0;
    float tempo = clk_tempo_out();       /* CLK IN leads: its tempo as it is (a fraction too), else the song's */
    if (!(tempo > 0.0f))
        tempo = (float)FL.tempo;
    if (tempo != m_tempo) {
        m_tempo = tempo;
        vibe_tempo_set(tempo);
    }
    cv_block(frames);
    if (run != m_run) {
        m_run = run;
        vibe_transport_out(run);
    }
    for (d = 0; d < FL_NDRUM; d++)
        if (doff[d] && doff[d] < end) {
            vibe_midi_send_at(0x89, GM[d], 0, doff[d] > hf ? (int)(doff[d] - hf) : 0);
            doff[d] = 0;
        }
    while (mq_r != mq_w && MQ[mq_r % MQN].at < end) {
        const mev *m = &MQ[mq_r % MQN];
        vibe_midi_send_at(m->st, m->d1, m->d2, m->at > hf ? (int)(m->at - hf) : 0);
        mq_r++;
    }
    hf = end;
}
static void used(void)                   /* what no output needs any more is let go */
{
    int d = (int)bpos - (pass ? 0 : 15), n;
    if (d > 0) {
        for (n = 0; n + d < bn; n++) {
            bl[n] = bl[n + d];
            br[n] = br[n + d];
        }
        bn -= d;
        bpos -= d;
    }
}
static double made_ahead(void)           /* seconds from this block's first frame to where the player's next step is heard: the
                                            engine's frames already made, the resampler's middle, the limiter's chunk */
{
    return ((double)(bn + FL_ENG_LATE) - bpos + (pass ? 0.0 : 7.5)) / ESR;
}
static volatile int ev_play;             /* the host's play and tempo as events (VIBE_EV_TRANSPORT: a host that gives no */
static volatile float ev_bpm;            /*  place, vibe_transport().has 0) */
/* ======================================================== CLK IN (2.8: the rear's clock input, audio flow) === */
/* A modular's clock, or the Playground's CLK IN (its taps, or a MIDI clock as sixteenths), leads when no DAW or MIDI
   clock does. Pulses less than 230 ms apart are sixteenths (four a beat), more than 270 ms apart quarter notes (taps on
   the beat); between, they stay what they were. The tempo is the mean of the last eight (a step of more than 6 %, 20 %
   for taps, starts the mean anew). PLAY from a stop waits for the next pulse and starts the song there, on a bar line;
   a song that already plays when the pulses come is taken where it is. From then on the song is held on the pulses as
   on a DAW's beats (fl_seq_follow): sixteenths hold its bar lines, taps its beats. No pulse for a second (or for two
   and a half of them) and the song plays on at the clock's last tempo. FMLOOP's MIDI clock goes out at the clock's
   tempo, so FMLOOP passes a modular's clock on to MIDI. */
static int ci_on, ci_div = 4, ci_n, ci_arm, ci_eat, ci_run, ci_said;
static float ci_iv[8], ci_bpm;
static int64_t ci_cnt;                   /* pulses since the song was put on the clock (its place: ci_cnt pulses on) */
static uint64_t ci_at;                   /* the host frame of the last pulse */
static uint32_t ci_said_ms;
static int clk_leads(void)
{
    const vibe_transport_info *tp = vibe_transport();
    return ci_on && !(tp && tp->has) && !(ev_bpm > 0.0f);
}
static float clk_tempo_out(void) { return clk_leads() ? ci_bpm : 0.0f; }
static void clk_wait_no_more(void) { ci_arm = 0; }
static void clk_start(void)              /* the song starts on this pulse */
{
    uint32_t ms = eng_ms;
    ci_arm = 0;
    fl_seq_button(FL_B_PLAY, 1, ms);
    fl_seq_button(FL_B_PLAY, 0, ms);
    ci_run = FL.run != 0;
    ci_cnt = 0;
}
static int clk_play(int down)            /* PLAY (the audio flow): 1 = CLK IN took it */
{
    if (!down && ci_eat) {               /* (the release of the press it took) */
        ci_eat = 0;
        return 1;
    }
    if (!down || FL.run || !clk_leads())
        return 0;
    ci_arm = !ci_arm;                    /* PLAY again before the pulse: never mind */
    ci_eat = 1;
    return 1;
}
static void clk_in(int v)                /* a pulse, v tenths of a ms since the one before (0: the first) */
{
    float s = (float)v * 1e-4f, avg = 0.0f, tol;
    int i, d;
    ci_at = hf + (uint64_t)eng_n;
    if (ci_run && FL.run)
        ci_cnt++;
    if (v > 0 && s <= 2.0f) {            /* (the first pulse, or one after a pause, brings no tempo) */
        d = s > 0.270f ? 1 : s < 0.230f ? 4 : ci_div;
        if (d != ci_div) {               /* sixteenths become taps, or taps sixteenths: the mean anew, the place counted
                                            in the new pulses from where the song is */
            ci_div = d;
            ci_n = 0;
            if (ci_run && FL.run)
                ci_cnt = ((int64_t)FL.tick * d + FL_PPQ / 2) / FL_PPQ;
        }
        tol = ci_div == 1 ? 0.20f : 0.06f;
        if (ci_n) {
            for (i = 0; i < ci_n; i++)
                avg += ci_iv[i];
            avg /= (float)ci_n;
            if (s > avg * (1.0f + tol) || s < avg * (1.0f - tol))
                ci_n = 0;                /* another tempo: from this pulse on */
        }
        if (ci_n == 8) {
            for (i = 0; i < 7; i++)
                ci_iv[i] = ci_iv[i + 1];
            ci_n = 7;
        }
        ci_iv[ci_n++] = s;
        for (avg = 0.0f, i = 0; i < ci_n; i++)
            avg += ci_iv[i];
        avg /= (float)ci_n;
        ci_bpm = 60.0f / (avg * (float)ci_div);
        if (!ci_on) {
            ci_on = 1;
            ci_said = 0;
        }
    } else if (!ci_on)
        return;
    if (!clk_leads())
        return;
    if (ci_arm && !FL.run)
        clk_start();
    else if (FL.run && !ci_run) {        /* the song played when the clock came: taken on at the pulse nearest its place */
        ci_run = 1;
        ci_cnt = ((int64_t)FL.tick * ci_div + FL_PPQ / 2) / FL_PPQ;
    }
}
static void follow(int playing, float bpm, int32_t pos, int32_t bar)      /* (the TAPE turns at that tempo too, not at the whole
                                                                      * number the screen shows) */
{
    TP.bpm = bpm > 0.0f ? vd_clamp(bpm, 40.0f, 240.0f) : 0.0f;
    fl_seq_follow(playing, bpm, pos, bar);
}
static void clk_block(void)              /* once a block, before the song plays it: the clock leads, or it stopped */
{
    float per, quiet;
    if (!ci_on)
        return;
    per = 60.0f / (ci_bpm * (float)ci_div);
    quiet = (float)(int64_t)(hf - ci_at) / host_sr;
    if (quiet > (per * 2.5f > 1.0f ? per * 2.5f : 1.0f)) {   /* no pulse: the song plays on at the clock's tempo */
        int lead = clk_leads(), t = (int)(ci_bpm + 0.5f);
        ci_on = ci_run = ci_n = 0;
        if (!lead)
            return;
        follow(0, 0.0f, -1, 0);
        if (t >= 40 && t <= 240) {
            FL.tempo = (uint16_t)t;
            fl_seq_latency(FL.lat_ms);   /* (which applies the tempo) */
        }
        if (ci_arm)                      /* PLAY waited for a pulse that never came: it starts now */
            clk_start();
        return;
    }
    if (!clk_leads()) {                  /* a DAW or a MIDI clock leads: CLK IN waits */
        ci_arm = ci_run = 0;
        return;
    }
    {
        double tpp = (double)FL_PPQ / (double)ci_div, fpp = (double)host_sr * per, frac, ahead, q;
        int32_t pos = -1, bar = ci_div == 4 ? FL.bar : 0, m = bar > 0 ? bar : FL_PPQ;
        if (!FL.run)
            ci_run = 0;
        if (ci_run) {                    /* where the pulses say the song is: at this block's first frame, plus what the
                                            engine has made already (as for a DAW) */
            frac = (double)(int64_t)(hf - ci_at) / fpp;
            frac = frac < 0.0 ? 0.0 : frac > 1.0 ? 1.0 : frac;   /* (a late pulse: the song waits, never runs past it) */
            ahead = made_ahead();
            q = ((double)ci_cnt + frac) * tpp + ahead * (double)ci_bpm / 60.0 * FL_PPQ;
            q -= (double)(int64_t)(q / m) * m;
            pos = (int32_t)q;
        }
        follow(FL.run != 0, ci_bpm, pos, bar);
    }
    if (!ci_said || (FL.tempo > ci_said + 1 || FL.tempo + 1 < ci_said)) {   /* the clock's tempo, on the screen */
        if (eng_ms - ci_said_ms > 1000u || !ci_said) {
            ci_said = FL.tempo;
            ci_said_ms = eng_ms;
            fl_seq_say(FL_MSG_TEMPO);
        }
    }
}
void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
    int n;
    float mon = TP.mon * TP.mon;
    {                                    /* a DAW or a MIDI clock leads: its tempo, start and stop, bar lines. Its place is
                                            this block's first frame, the player's next step made_ahead later */
        const vibe_transport_info *tp = vibe_transport();
        clk_block();                     /* (CLK IN: below a DAW and a MIDI clock, above FMLOOP's own) */
        if (tp && tp->has) {
            double q = tp->beat + made_ahead() * (double)tp->bpm / 60.0;
            double bar = tp->sig_den > 0 ? (double)tp->sig_num * 4.0 / (double)tp->sig_den : 4.0, in, t;
            if ((int32_t)(bar * FL_PPQ + 0.5) == FL.bar) {
                in = q - (tp->bar_start <= q ? tp->bar_start : 0.0);
                t = in * FL_PPQ;
                t -= (double)(long long)(t / (bar * FL_PPQ)) * bar * FL_PPQ;     /* (a bar line passed since) */
                if (t < 0.0)
                    t += bar * FL_PPQ;
            } else {                     /* another meter: the host's beats are followed, counted from its song's start,
                                            not from its bar line (a bar of 5, 7 or 9 eighths ends on half a beat: counted
                                            from each line, the beat turned round at every bar and the song jumped) */
                t = q * FL_PPQ;
                t -= (double)(long long)(t / FL_PPQ) * FL_PPQ;
                if (t < 0.0)
                    t += FL_PPQ;
            }
            follow(tp->playing, tp->bpm, (int32_t)t, (int32_t)(bar * FL_PPQ + 0.5));
        } else if (!clk_leads())
            follow(ev_play, ev_bpm, -1, 0);
    }
    tape_input(in, frames);
    for (n = 0; n < frames; n++) {
        int i = (int)bpos;
        float l, r;
        if (pass) {
            while (i >= bn)
                eng32(n);
            l = bl[i];
            r = br[i];
        } else {
            const float *k, *xl, *xr;
            int m;
            while (i + 16 >= bn)
                eng32(n);
            k = RK[(int)((bpos - i) * RP + 0.5)];
            xl = bl + i - 15;
            xr = br + i - 15;
            l = r = 0.0f;
            for (m = 0; m < RT; m++) {
                l += k[m] * xl[m];
                r += k[m] * xr[m];
            }
        }
        if (in) {                        /* what comes in at IN 1, heard as it comes */
            float x = tape_clean(in[n]) * mon;
            l += x;
            r += x;
        }
        out_l[n] = lim(l);
        out_r[n] = lim(r);
        bpos += bstep;
        if (bpos > (double)(RN - 128))   /* (a host far below 44.1 kHz in long blocks: the engine's frames of one block
                                            do not fit the buffer, so what is used is let go within it. Below 5.6 kHz
                                            the wait above never ended) */
            used();
    }
    midi_block(frames);
    used();
}

/* ================================================================== the song (control flow) === */
static uint8_t song[FL_SONG_MAX];
#define SONG_PART 14                     /* its byte for the chosen part: the top bit, which no version's player reads,
                                            says that the first PLAY's band is not on offer in it any more (2.9.4) */
static uint32_t sv_sum, sv_touched;
static int sv_checked;
static uint32_t crc(const uint8_t *p, int n)
{
    uint32_t c = 0xFFFFFFFFu;
    int i, k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
/* the user arps (U1..U8): the machine's, in a file of their own beside the song, written when they change */
static uint8_t bank[FL_BANK_MAX];
static uint32_t bank_gen;
static void bank_store(void)
{
    uint32_t g = __atomic_load_n(&fl_bank_gen, __ATOMIC_ACQUIRE);
    int n;
    if (g == bank_gen)
        return;
    n = fl_seq_bank_save(bank, (int)sizeof bank);
    if (n > 0 && vibe_store_write("bank.fl", bank, n) == 0)
        bank_gen = g;
}
static void song_store(int now)          /* now: the host asks (VIBE_EV_SAVE); else only when it has changed */
{
    bank_store();
    int n = fl_seq_save(song, (int)sizeof song);
    uint32_t c;
    if (n <= 0)
        return;
    if (!fl_seq_band_offered())
        song[SONG_PART] |= 0x80u;
    c = crc(song, n);
    if (!now && c == sv_sum)
        return;
    if (vibe_store_write("song.fl", song, n) == 0) {
        if (!now && sv_sum)
            put(Q_SAY, FL_MSG_SAVED, 0);
        sv_sum = c;
    }
}

/* what is locked and latched (now.fl): only as a DAW saves its project. In a browser the next visit begins with nothing on */
static void now_store(void)
{
    uint8_t b[FL_NOW_MAX];
    vibe_store_write("now.fl", b, fl_seq_now_save(b));
}

/* =============================================================== the controls (control flow) === */
static int shift, help, ui_part, k6_down, k4_down, k5_down;
static int WK[FL_NFXKEY];                /* effect key 0..15: the FM-1 key it is */
static float acc[VE_COUNT];
static uint8_t pad_on[16], fkind[6], key_on[VIBE_KEYS];
static uint32_t midi_held;
static void btn(int b, int d) { put(Q_BTN, b, d); }
static void tap(int b) { btn(b, 1); btn(b, 0); }
static int fl_key(int k);
static int BK[11];                       /* the FM-1's black keys from the left (F#3 to F#5): their keys */
static int8_t key_fk[VIBE_KEYS];         /* the FM-1 key each VIBE key went down as (it comes up as the same) */
/* A VIBE key as an FM-1 key. The notes go by pitch (C4 is C4). The FM-1's keys that go by their place do so here
 * too, since the VIBE's two octaves from C are not the FM-1's from F: the drums (white key i is drum i; SHIFT and
 * the top C the sixteenth), the effect keys while FX (K5) is held (white key i is effect key i), and KEYS = CHORD's
 * moves on the lead and the bass (black key i is move i; SHIFT and any black key: FLAT, the eleventh) */
static int vibe_fm1_key(int n)
{
    static const int8_t WV[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6}, BV[12] = {-1, 0, -1, 1, -1, -1, 2, -1, 3, -1, 4, -1};
    int w = WV[n % 12] < 0 ? -1 : n / 12 * 7 + WV[n % 12], b = BV[n % 12] < 0 ? -1 : n / 12 * 5 + BV[n % 12];
    if (w >= 0 && (k5_down || FL.part == FL_DRUMS))
        return WK[w + (shift && w == 14 && !k5_down)];
    if (b >= 0 && FL.in_key == 2 && (FL.part == FL_BASS || FL.part == FL_LEAD) && !k5_down)
        return BK[shift ? 10 : b];
    return fl_key(n);
}
static void key(int n, int d)            /* key n (0 the lowest C) down or up: the keyboard's, or the stage's piano */
{
    if (n >= 0 && n < VIBE_KEYS && key_on[n] != (d != 0)) {
        key_on[n] = (uint8_t)(d != 0);
        if (d)
            key_fk[n] = (int8_t)vibe_fm1_key(n);
        put(Q_KEY, key_fk[n], d ? 1 : slid ? 0 : UP_HAND);
    }
}
static int k3_down, k3_fired, k3_turned, k3_shift, input_asked;
static uint32_t k3_t0;
static const char *const KIND[3] = {"LINE", "MIC", "GUITAR"};
static void input_on(void)
{
    if (!input_asked) {
        vibe_request(VIBE_REQ_AUDIO_INPUT);
        input_asked = 1;
    }
    vibe_input_mode(0, TP.kind == 1 ? VIBE_IN_MIC : TP.kind == 2 ? VIBE_IN_HIZ : VIBE_IN_LINE);
}
static void k3(int d)                    /* the TAPE: tap = rec / close / layer on, off; held 1 s = a layer back, then all of
                                            it, then it is there again; SHIFT = mute */
{
    if (d) {
        k3_down = 1;
        k3_fired = k3_turned = 0;
        k3_shift = shift;
        k3_t0 = eng_ms;
        input_on();
        return;
    }
    k3_down = 0;
    if (k3_fired || k3_turned)
        return;
    if (k3_shift) {
        put(Q_TAPE, TAPE_MUTE, 0);
        return;
    }
    if (TP.state == TAPE_EMPTY && !FL.run)
        tap(FL_B_PLAY);                  /* from a stop: the song starts, a bar is counted in */
    put(Q_TAPE, TAPE_TAP, (int)(eng_ms - k3_t0));    /* (how long it was down: a tap begun before a bar line counts
                                                        there) */
}

static int fl_key(int k)                 /* a VIBE FM key (C to C) as an FM-1 key (F3 to G5): its lowest C is C4 */
{
    int i = k + 7;
    return i < FL_NKEY ? i : i - 12;
}
static void fx_key(int i, int d)         /* effect key i (0..15), without holding FX: FX down, the key, FX up (the effect
                                            stays while the key is down); with K5 held FX is down already */
{
    if (d && !k5_down) {
        btn(FL_B_FX, 1);
        put(Q_KEY, WK[i], 1);
        btn(FL_B_FX, 0);
    } else
        put(Q_KEY, WK[i], d ? 1 : slid ? 0 : UP_HAND);
}
static void sec_key(int k, int d)        /* a section (0..2) or the fill (3): SEQ held and the part's button. With K6 held
                                            SEQ is down already, and the sections in turn are a chain */
{
    static uint8_t seq[4];
    if (d) {
        seq[k] = !k6_down;
        if (seq[k])
            btn(FL_B_SEQ, 1);
        btn(FL_B_SEL + k, 1);
    } else {
        btn(FL_B_SEL + k, 0);
        if (seq[k])
            btn(FL_B_SEQ, 0);
    }
}
static void pad(int p, int d)
{
    if (p < 0 || p >= 16 || pad_on[p] == (d != 0))
        return;
    pad_on[p] = (uint8_t)(d != 0);
    if (p < 4) {                         /* the four parts: press = choose, again = mute, held = wipe */
        btn(FL_B_SEL + p, d);
        return;
    }
    fx_key(p - 4, d);
}
static void part_step(int c)
{
    int t = ((ui_part + c) % 4 + 4) % 4;
    if (t == ui_part)
        return;
    ui_part = t;
    tap(FL_B_SEL + t);
}
static void fkey(int k, int d)           /* F1-F3 the sections A-C, F4 the fill; with SHIFT: the four parts */
{
    if (d)
        fkind[k] = (uint8_t)(shift ? 2 : 1);
    if (k < 4 && fkind[k] == 2) {
        pad(k, d);
        return;
    }
    if (k < 4) {
        sec_key(k, d);
        return;
    }
    if (k == 4 && d)                     /* MUTE: the chosen part's button again */
        tap(FL_B_SEL + ui_part);
    if (k == 5 && d)
        help = !help;
}

/* ============================================= the DAW's parameters (SDK 8, 9, 11: automation, mixers, the Editor) === */
/* What a DAW automates and a mixer controller works: each part's level and mute and which part is chosen (the SDK's
   mix_* ids), the section, each part's sound and its four knobs, and the SPACE page's sixteen values. A value set from
   outside goes to the audio flow as the knob or button would set it (Q_PARAM); a value FMLOOP changes itself (a knob, a
   song loaded) goes back to the host (vibe_param_set), compared once a frame in the value's own steps, so automation
   that plays is never answered with a rounded copy of itself. The ids are for ever: never rename one. */
enum { P_LEVEL = 0, P_MUTE = 4, P_SELECT = 8, P_SECTION, P_SOUND, P_KNOB = P_SOUND + FL_NPART,
       P_SPACE = P_KNOB + FL_NPART * FL_NKNOB, P_MIDI = P_SPACE + FL_NSPV, P_INTEN, P_CVOUT, P_N };
static const char *const P_ID[P_N] = {
    "mix_1_level", "mix_2_level", "mix_3_level", "mix_4_level", "mix_1_mute", "mix_2_mute", "mix_3_mute", "mix_4_mute",
    "mix_select", "section", "drums_sound", "bass_sound", "chords_sound", "lead_sound",
    "drums_k1", "drums_k2", "drums_k3", "drums_k4", "bass_k1", "bass_k2", "bass_k3", "bass_k4",
    "chords_k1", "chords_k2", "chords_k3", "chords_k4", "lead_k1", "lead_k2", "lead_k3", "lead_k4",
    "space_time", "space_repeats", "space_size", "space_shimmer", "space_tone", "space_wobble", "space_duck",
    "space_room_tone", "echo_drums", "echo_bass", "echo_chords", "echo_lead", "room_drums", "room_bass", "room_chords",
    "room_lead", "midi_out", "intensity", "cv_out"};
static const char *const P_NAME[P_N] = {
    "Drums level", "Bass level", "Chords level", "Lead level", "Drums mute", "Bass mute", "Chords mute", "Lead mute",
    "Part", "Section", "Drum kit", "Bass sound", "Chords sound", "Lead sound",
    "Drums knob 1", "Drums knob 2", "Drums knob 3", "Drums knob 4", "Bass knob 1", "Bass knob 2", "Bass knob 3",
    "Bass knob 4", "Chords knob 1", "Chords knob 2", "Chords knob 3", "Chords knob 4", "Lead knob 1", "Lead knob 2",
    "Lead knob 3", "Lead knob 4",
    "Echo time", "Repeats", "Room size", "Shimmer", "Echo tone", "Wobble", "Duck", "Room tone",
    "Drums to echo", "Bass to echo", "Chords to echo", "Lead to echo", "Drums to room", "Bass to room",
    "Chords to room", "Lead to room", "MIDI out", "Intensity", "CV out"};
static const char *const P_GROUP[P_N] = {
    "MIX · LEVELS", "MIX · LEVELS", "MIX · LEVELS", "MIX · LEVELS", "MIX · MUTES", "MIX · MUTES", "MIX · MUTES",
    "MIX · MUTES", "MIX · SONG", "MIX · SONG",
    "SOUNDS · DRUMS", "SOUNDS · BASS", "SOUNDS · CHORDS", "SOUNDS · LEAD",
    "SOUNDS · DRUMS", "SOUNDS · DRUMS", "SOUNDS · DRUMS", "SOUNDS · DRUMS", "SOUNDS · BASS", "SOUNDS · BASS",
    "SOUNDS · BASS", "SOUNDS · BASS", "SOUNDS · CHORDS", "SOUNDS · CHORDS", "SOUNDS · CHORDS", "SOUNDS · CHORDS",
    "SOUNDS · LEAD", "SOUNDS · LEAD", "SOUNDS · LEAD", "SOUNDS · LEAD",
    "SPACE · ECHO", "SPACE · ECHO", "SPACE · ROOM", "SPACE · ROOM", "SPACE · ECHO", "SPACE · ECHO", "SPACE · ECHO",
    "SPACE · ROOM", "SPACE · SENDS", "SPACE · SENDS", "SPACE · SENDS", "SPACE · SENDS", "SPACE · SENDS",
    "SPACE · SENDS", "SPACE · SENDS", "SPACE · SENDS", "MIX · MIDI", "MIX · SONG", "MIX · REAR"};
static const vibe_card P_CARDS[] = {
    {"LEVELS", 6, "each part's level, as the MIX bars"}, {"MUTES", 3, "a part asleep"},
    {"SONG", 3, "the part the knobs play; the section; INTENSITY, the band from the kick alone up to all of it"},
    {"MIDI", 12, "the band as MIDI: drums on channel 10, bass 2, chords 3, lead 4; the clock and START, STOP"},
    {"REAR", 12, "a part on a modular from CV and GATE OUT (1 V an octave, 0 V at C1); CLK IN leads the tempo"},
    {"DRUMS", 3, "the kit and its four knobs"}, {"BASS", 3, 0}, {"CHORDS", 3, 0}, {"LEAD", 3, 0},
    {"ECHO", 6, "the echo the four parts share"}, {"ROOM", 6, "the room, its shimmer"},
    {"SENDS", 12, "how much of each part goes to the echo and the room (5: as the sound was made)"}};
static const char *const MUTEW[2] = {"PLAYS", "MUTED"};
static const char *const SECW[FL_NSEC] = {"A", "B", "C"};
static const char *const ONW[2] = {"OFF", "ON"};
static const char *inten_w[FL_INTEN_MAX + 1];
#define P_MAXSND 64
static const char *snd_name[FL_NPART][P_MAXSND];
static char sp_word[FL_NSPV][12][5];
static const char *sp_choice[FL_NSPV][12];
static vibe_param PL[P_N];
static float pv[P_N];                    /* what the host has (the control flow's) */
static int p_want[P_N] = {0};            /* a value set from outside, waiting to be heard: its steps, and until when */
static uint32_t p_until[P_N];
static int p_now(int i)                  /* what FMLOOP has now, in the value's own steps (a knob: in thousandths) */
{
    if (i < P_MUTE)
        return FL.level[i - P_LEVEL];
    if (i < P_SELECT)
        return FL.tr[i - P_MUTE].mute != 0;
    if (i == P_SELECT)
        return FL.part + 1;
    if (i == P_SECTION)
        return FL.sec;
    if (i < P_KNOB)
        return fl_eng_patch_now(i - P_SOUND);
    if (i < P_SPACE)
        return (int)(fl_eng_knob_now((i - P_KNOB) / FL_NKNOB, (i - P_KNOB) % FL_NKNOB) * 1000.0f + 0.5f);
    if (i < P_MIDI)
        return FL.space[i - P_SPACE];
    if (i == P_MIDI)
        return midi_on;
    if (i == P_CVOUT)
        return cv_mode;
    return fl_seq_intensity();
}
static int p_steps_of(int i, float v)    /* a host value in the same steps */
{
    if (i < P_MUTE)
        return (int)(v * 32.0f + 0.5f);
    if (i >= P_KNOB && i < P_SPACE)
        return (int)(v * 1000.0f + 0.5f);
    return (int)(v + 0.5f);
}
static float p_value(int i, int n)       /* steps as the host's value */
{
    if (i < P_MUTE)
        return (float)n * (1.0f / 32.0f);
    if (i >= P_KNOB && i < P_SPACE)
        return (float)n * 0.001f;
    return (float)n;
}
static void params_init(void)
{
    int i, p, k, v;
    char buf[4];
    for (p = 0; p < FL_NPART; p++)
        for (k = 0; k < fl_eng_npatch(p) && k < P_MAXSND; k++)
            snd_name[p][k] = fl_eng_patch_name(p, k);
    for (k = 0; k < FL_NSPV; k++)
        for (v = 0; v < fl_seq_space_n(k) && v < 12; v++) {
            const char *w = k < FL_NSPACE ? fl_eng_space_val(k, v, buf) : v == FL_SP_ROOMONLY ? "ONLY" : 0;
            if (!w) {
                buf[0] = (char)(v >= 10 ? '1' : '0' + v);
                buf[1] = v >= 10 ? '0' : 0;
                buf[2] = 0;
                w = buf;
            }
            for (i = 0; i < 4 && w[i]; i++)
                sp_word[k][v][i] = w[i];
            sp_word[k][v][i] = 0;
            sp_choice[k][v] = sp_word[k][v];
        }
    for (i = 0; i < P_N; i++) {
        vibe_param *q = &PL[i];
        q->id = P_ID[i];
        q->name = P_NAME[i];
        q->unit = "";
        if (i < P_MUTE) {
            q->min = 0.0f, q->max = 1.0f, q->def = 22.0f / 32.0f;
        } else if (i < P_SELECT) {
            q->max = 1.0f, q->steps = 2, q->choices = MUTEW;
        } else if (i == P_SELECT) {
            q->min = 1.0f, q->max = 4.0f, q->def = 4.0f, q->steps = 4, q->choices = PART;
        } else if (i == P_SECTION) {
            q->max = 2.0f, q->steps = FL_NSEC, q->choices = SECW;
        } else if (i < P_KNOB) {
            p = i - P_SOUND;
            q->max = (float)(fl_eng_npatch(p) - 1), q->steps = fl_eng_npatch(p), q->choices = snd_name[p];
        } else if (i < P_SPACE) {
            q->max = 1.0f, q->def = 0.5f;
        } else if (i < P_MIDI) {
            k = i - P_SPACE;
            q->max = (float)(fl_seq_space_n(k) - 1), q->steps = fl_seq_space_n(k), q->choices = sp_choice[k];
            q->def = k < FL_NSPACE ? (float)fl_eng_space_home(k) : (float)FL_SP_SEND_HOME;
        } else if (i == P_MIDI)
            q->max = 1.0f, q->def = 1.0f, q->steps = 2, q->choices = ONW;
        else if (i == P_CVOUT)
            q->max = (float)(CV_N - 1), q->def = (float)CV_BASS, q->steps = CV_N, q->choices = CVW;
        else {                           /* INTENSITY: what each level brings in */
            for (k = 0; k <= FL_INTEN_MAX; k++)
                inten_w[k] = fl_seq_intensity_name(k);
            q->max = q->def = (float)FL_INTEN_MAX, q->steps = FL_INTEN_MAX + 1, q->choices = inten_w;
        }
    }
    vibe_params(PL, P_N);
    vibe_param_groups(P_GROUP);
    vibe_editor_cards(P_CARDS, (int)(sizeof P_CARDS / sizeof P_CARDS[0]));
    for (i = 0; i < P_N; i++) {
        if (i == P_SELECT || i == P_SECTION || (i >= P_SOUND && i < P_KNOB) || (i >= P_SPACE && i < P_MIDI) || i == P_CVOUT)
            vibe_editor_control(i, VIBE_CTL_MENU);
        else if ((i >= P_MUTE && i < P_SELECT) || i == P_MIDI)
            vibe_editor_control(i, VIBE_CTL_TOGGLE);
        else if (i < P_MUTE || i == P_INTEN)
            vibe_editor_control(i, VIBE_CTL_SLIDER);
    }
    vibe_editor_accent(C_GOLD);
    for (i = 0; i < P_N; i++) {
        pv[i] = p_value(i, p_now(i));
        vibe_param_set(i, pv[i]);
    }
}
static void param_apply(int i, int v)    /* the audio flow: a value from outside, as its knob or button would set it */
{
    if (i < P_MUTE)
        fl_seq_set_level(i - P_LEVEL, v);
    else if (i < P_SELECT)
        fl_seq_set_mute(i - P_MUTE, v);
    else if (i >= P_SOUND && i < P_KNOB) {
        if (v != fl_eng_patch_now(i - P_SOUND))
            fl_eng_patch(i - P_SOUND, v < 0 ? 0 : v >= fl_eng_npatch(i - P_SOUND) ? fl_eng_npatch(i - P_SOUND) - 1 : v);
    } else if (i >= P_KNOB && i < P_SPACE)
        fl_eng_knob((i - P_KNOB) / FL_NKNOB, (i - P_KNOB) % FL_NKNOB, (float)v * 0.001f);
    else if (i >= P_SPACE && i < P_MIDI)
        fl_seq_set_space(i - P_SPACE, v);
    else if (i == P_INTEN)
        fl_seq_set_intensity(v);
}
static void param_in(int i, float value) /* the control flow: VIBE_EV_PARAM */
{
    int n;
    uint32_t ms = __atomic_load_n(&eng_ms, __ATOMIC_ACQUIRE);
    if (i < 0 || i >= P_N)
        return;
    pv[i] = value;
    n = p_steps_of(i, value);
    p_want[i] = n;
    p_until[i] = ms + (i == P_SECTION ? 8000u : 400u);   /* (a section waits for its bar line) */
    if (n == p_now(i))
        return;
    if (i == P_SELECT) {                 /* the part's button: chosen (once: again would put it to sleep) */
        if (n >= 1 && n <= FL_NPART && n - 1 != ui_part) {
            ui_part = n - 1;
            tap(FL_B_SEL + ui_part);
        }
    } else if (i == P_SECTION) {         /* as F1-F3: SEQ held and the section's button */
        if (n >= 0 && n < FL_NSEC) {
            btn(FL_B_SEQ, 1);
            tap(FL_B_SEL + n);
            btn(FL_B_SEQ, 0);
        }
    } else if (i == P_MIDI)
        midi_on = n != 0;                /* (the audio flow lets every note it sent go when this turns off) */
    else if (i == P_CVOUT)
        cv_mode = n < 0 ? 0 : n >= CV_N ? CV_N - 1 : n;   /* (the audio flow sets the jacks from the next block) */
    else
        put(Q_PARAM, i, n);
}
static void params_out(void)             /* the control flow, once a frame: what FMLOOP changed itself, to the host */
{
    uint32_t ms = __atomic_load_n(&eng_ms, __ATOMIC_ACQUIRE);
    int i;
    for (i = 0; i < P_N; i++) {
        int n = p_now(i);
        if (n == p_steps_of(i, pv[i]))
            continue;
        if (n != p_want[i] && (int32_t)(p_until[i] - ms) > 0)
            continue;                    /* (set from outside a moment ago, not heard yet) */
        pv[i] = p_value(i, n);
        vibe_param_set(i, pv[i]);
    }
}
/* INTENSITY (fl_seq.c): SHIFT + B, an expression pedal, the stage's strip, the DAW. ui_inten is the level the
   controls have set; the audio flow's follows through the queue (the DAW's parameter reports it back, as any value) */
static int ui_inten = FL_INTEN_MAX;
static void inten_set(int v)
{
    v = v < 0 ? 0 : v > FL_INTEN_MAX ? FL_INTEN_MAX : v;
    if (v == ui_inten)
        return;
    ui_inten = v;
    put(Q_PARAM, P_INTEN, v);
}
static int inten_out(int p)              /* the part is not heard at this INTENSITY (the drums always are: the kick) */
{
    int lv = fl_seq_intensity();
    return p == FL_BASS ? lv < 3 : p == FL_CHORDS ? lv < 5 : p == FL_LEAD ? lv < 6 : 0;
}

/* the screen's places (the same numbers draw and touch) */
#define PIC_X 0
#define PADS_X 240
#define PADS_Y 38
#define TILE_W 60
#define TILE_H 40
#define TAPE_X 392
#define KEYS_Y 200
#define KEYS_H 38
#define VAL_Y 242
#define FK_Y 283

/* The stage (1200 x 720): the FM-1's picture three times as large on the left; on the right the title with PLAY, REC and
 * STOP (the VIBE's own three: the same presses), the sixteen pads with the sections and the fill beside them, INTENSITY,
 * the two octaves of keys (slide along them: a glissando) and the computer's keys for all of it, written under them */
#define SG_X 744                         /* the right side: pads, keys, buttons */
#define SG_PADY 100
#define SG_PAD 100
#define SG_SECX (SG_X + 4 * SG_PAD)      /* A, B, C and FILL, one beside each row of pads */
#define SG_SECW 48
#define SG_INTY (SG_PADY + 4 * SG_PAD + 6)    /* INTENSITY under the pads: eight steps, KICK to ALL */
#define SG_INTH 44
#define SG_KEYY 560
#define SG_KEYW 448
#define SG_KEYH 120
#define SG_BTNY 16
#define SG_BTNW 70
#define SG_BTNH 66
#define SG_TAPEY 62                      /* the TAPE under the title: K3 */
#define SG_TAPEW 200
#define SG_TAPEH 32
static const int SG_BTNX[3] = {SG_X + SG_KEYW - 3 * SG_BTNW - 16, SG_X + SG_KEYW - 2 * SG_BTNW - 8, SG_X + SG_KEYW - SG_BTNW};
static int in_box(int x, int y, int bx, int by, int w, int h) { return x >= bx && x < bx + w && y >= by && y < by + h; }
static int stage_int_at(int x, int y, int drag)  /* the step of INTENSITY under a point (drag: anywhere along it) */
{
    int k;
    if (!drag && !in_box(x, y, SG_X, SG_INTY, SG_KEYW, SG_INTH))
        return -1;
    k = (x - SG_X) * (FL_INTEN_MAX + 1) / SG_KEYW;
    return k < 0 ? 0 : k > FL_INTEN_MAX ? FL_INTEN_MAX : k;
}
static int keys_at(int x, int y, int x0, int y0, int w, int h)   /* the note under a point of draw_keys' keys, -1 none (the
                                                                    black keys lie on top) */
{
    static const int8_t WH[7] = {0, 2, 4, 5, 7, 9, 11};
    int kw = w / 15, i;
    if (!in_box(x, y, x0, y0, 15 * kw, h))
        return -1;
    if (y < y0 + h * 3 / 5)
        for (i = 0; i < 14; i++) {
            int deg = i % 7, k = x0 + (i + 1) * kw - kw / 3;
            if (deg != 2 && deg != 6 && x >= k && x < k + kw * 2 / 3)
                return i / 7 * 12 + WH[deg] + 1;
        }
    i = (x - x0) / kw;
    return i / 7 * 12 + WH[i % 7];
}
static void play_btn(int d);
static void stage_btn(int b, int d)      /* as the VIBE's PLAY, REC and STOP, and K3 (the TAPE) */
{
    if (b == 3)
        k3(d);
    else if (b == 0)
        play_btn(d);
    else if (b == 1)
        btn(FL_B_REC, d);
    else if (b == 2 && d && FL.run)
        tap(FL_B_PLAY);
    else if (b == 2 && d)
        put(Q_HUSH, 0, 0);
}
/* Until the first PLAY a big button in the picture's sky says what it does (2.9.4), on the screen and on the stage, and
 * PLAY's light breathes: a first open, or a song come back to that has a band and no loops. The button makes room for a
 * word or a chord shown there for a moment */
#define OF_X 20                          /* on the screen; on the stage three times as large */
#define OF_Y 27
#define OF_W 200
#define OF_H 31
static int played;                       /* the song has run since FMLOOP was opened */
static int first_play(void)
{
    return !played && !FL.run && !FL.rec && !fl_seq_has_loops() &&
           (fl_seq_band_offered() || FL.prog || FL.tr[FL_DRUMS].style || FL.tr[FL_BASS].style);
}
static int offer(void)
{
    return first_play() && !FL.setup && !FL.chord_on && !(FL.msg && FL.now_ms - FL.msg_ms < 1200u);
}
static uint32_t br_ms, br_seen;          /* the breathing's clock: the sound's own, and while that waits (a browser holds the
                                            sound back until the first click) the pictures'; the sound's at the last picture */
static void breath_tick(uint32_t ms)     /* once a picture */
{
    static int still;
    still = ms == br_seen ? still + 1 : 0;
    br_ms += still > 6 ? 33u : ms - br_seen;
    br_seen = ms;
}
static uint32_t br_now(void)             /* (it goes on with no picture drawn: a plugin's closed window) */
{
    return br_ms + (__atomic_load_n(&eng_ms, __ATOMIC_ACQUIRE) - br_seen);
}
static float breath(void)                /* 0 to 1 and back, in 1.6 seconds */
{
    uint32_t t = br_ms % 1600u;
    return (float)(t < 800u ? t : 1600u - t) * (1.0f / 800.0f);
}
/* PLAY. The first one since FMLOOP was opened counts once however it is pressed: many a hand clicks twice, and the
 * second click stopped the band before it had played a bar. For 0.6 s it is nothing, on PLAY, on Space and on the big PLAY's
 * place (where it fell on the creature under it and put it to sleep) */
static uint32_t first_at;                /* when it was pressed (br_now + 1; 0: not yet) */
static int first_just(void) { return first_at && br_now() + 1u - first_at < 600u; }
static void play_btn(int d)
{
    static int skip;
    if (d && first_just())
        skip = 1;
    else if (!d && skip)
        skip = 0;
    else {
        if (d && !played && !FL.run)
            first_at = br_now() + 1u;
        btn(FL_B_PLAY, d);
    }
}

static void turned(int k, int c)         /* encoder k turned c steps, whatever it turns now */
{
    if (k3_down && k <= VE_3) {          /* K3 held: the TAPE's level, what comes in heard, the input's kind */
        k3_turned = 1;
        if (k == VE_1) TP.level = vd_clamp(TP.level + (float)c / 32.0f, 0.0f, 1.0f);
        else if (k == VE_2) TP.mon = vd_clamp(TP.mon + (float)c / 32.0f, 0.0f, 1.0f);
        else {
            TP.kind = ((TP.kind + c) % 3 + 3) % 3;
            input_on();
        }
    } else if (k <= VE_4)
        put(Q_TURN, FL_E_K1 + k, c);
    else if (k == VE_B && shift)         /* SHIFT + B: INTENSITY (SHIFT + DATA is the SDK's: the soft keys) */
        inten_set(ui_inten + c);
    else if (k == VE_B)
        put(Q_TURN, FL_E_PRESET, c);
    else if (k == VE_DATA)
        put(Q_TURN, FL_E_ALGO, c);
    else if (shift || FL.setup || FL.fx_focus || FL.style_page || k4_down)   /* A: the tempo with SHIFT, the setup's row,
                                                                   * another effect, another style (K4 down: at once,
                                                                   * as on the FM-1) */
        put(Q_TURN, FL_E_SELECT, c);
    else
        part_step(c);
}

/* ------------------------------------------- what the picture shows answers a click or a finger (2.9.4) --- */
/* Each pointer (on the screen: the finger, number SCR) holds one thing at a time, and lets it go as it comes up. */
#define SCR 10
enum { H_NO, H_KEY, H_PAD, H_BTN, H_FKEY, H_SEC, H_FX, H_INTEN, H_DRAG };
#define OWN(e) (VE_COUNT + (e))          /* H_DRAG: the player's own encoder (FL_E_*), whatever the VIBE's turns now */
#define BAND OWN(FL_NE)                  /* H_DRAG: the picture's NEW BAND: a click another one, a drag one by name */
typedef struct {
    uint8_t what, moved;
    int8_t id;                           /* the key, pad, button, F key, section or effect; H_DRAG: the encoder */
    uint8_t click;                       /* H_DRAG: let go where it went down, it is one step (at the end: the first) */
    int16_t x, y, px, n, done;           /* H_DRAG: where it went down; px of way are n steps; the steps turned so far */
} hold;
static hold hd[SCR + 1];
static int wheel_k = -1;                 /* the stage's wheel turns what a click or a drag last turned there; -1 nothing */

static void hold_turn(int k, int c)
{
    if (k == BAND)
        put(Q_BAND, 0, c);
    else if (k < VE_COUNT)
        turned(k, c);
    else
        put(Q_TURN, k - VE_COUNT, c);
}
static void hold_click(int k)            /* a click on a list: the next in it, after the last the first */
{
    int n = 1;
    if (k == BAND)                       /* (not the next: one off the deck) */
        n = 0;
    else if (k == VE_DATA && FL.prog >= fl_nprog() - 1)
        n = -FL.prog;
    else if (k == OWN(FL_E_PRESET) && !FL.setup && fl_eng_patch_now(FL.part) >= fl_eng_npatch(FL.part) - 1)
        n = -fl_eng_patch_now(FL.part);
    else if (k == OWN(FL_E_PRESET) && FL.setup == 3 && FL.space_pre == FL_NSPPRE - 1)
        n = -FL_NSPPRE;
    hold_turn(k, n);
}
static void hold_end(int f)
{
    hold *h = &hd[f];
    int what = h->what, id = h->id;
    h->what = H_NO;
    if (what == H_KEY) key(id, 0);
    else if (what == H_PAD) pad(id, 0);
    else if (what == H_BTN) stage_btn(id, 0);
    else if (what == H_FKEY) fkey(id, 0);
    else if (what == H_SEC) sec_key(id, 0);
    else if (what == H_FX) fx_key(id, 0);
    else if (what == H_DRAG && h->click && !h->moved)
        hold_click(id);
}
static void take(int f, int what, int id)
{
    slid = 1;
    hold_end(f);                         /* (never two at once) */
    slid = 0;
    hd[f].what = (uint8_t)what;
    hd[f].id = (int8_t)id;
    if (f != SCR)
        wheel_k = what == H_DRAG ? id : -1;
    if (what == H_KEY) key(id, 1);
    else if (what == H_PAD) pad(id, 1);
    else if (what == H_BTN) stage_btn(id, 1);
    else if (what == H_FKEY) fkey(id, 1);
    else if (what == H_SEC) sec_key(id, 1);
    else if (what == H_FX) fx_key(id, 1);
}
static void take_drag(int f, int k, int click, int x, int y, int px, int n)  /* right or up: more. px of way: n steps */
{
    hold *h = &hd[f];
    take(f, H_DRAG, k);
    h->moved = 0;
    h->click = (uint8_t)click;
    h->x = (int16_t)x;
    h->y = (int16_t)y;
    h->px = (int16_t)px;
    h->n = (int16_t)n;
    h->done = 0;
}
static int val_steps(int c)              /* the value over encoder c from end to end, in its own steps */
{
    int n = 32;
    if (k3_down)
        n = c == 2 ? 2 : 32;
    else if (FL.fx_focus)
        n = c < 3 ? fl_eng_fx_def(FL.fx_slot[FL.fx_focus - 1].type)->p[c].n - 1 : 1;
    else if (FL.setup == 3)
        n = fl_seq_space_n(FL.space_row * 4 + c) - 1;
    else if (FL.setup == 2)
        n = FL_IMP_MAX;
    else if (FL.style_page && !FL.setup) {
        int e = fl_seq_style_engine(FL.part), r = fl_seq_style_row(FL.part);
        n = r != FL_ROW_VALUES ? fl_row_n(r, c) - 1 : e ? fl_style_n(e, c) - 1 : 8;
    } else if (FL.edit && !FL.setup && !FL.fx_layer)
        n = 16;
    return n < 1 ? 1 : n;
}
static void take_value(int f, int c, int x, int y, int bar)   /* the value over encoder c: its bar, so many px long, goes
                                                                 with the pointer (a short list: a step every third) */
{
    int n = val_steps(c);
    if (n < 3)
        take_drag(f, VE_1 + c, 0, x, y, bar / 3, 1);
    else
        take_drag(f, VE_1 + c, 0, x, y, bar, n);
}
static void hold_move(int f, int x, int y)
{
    hold *h = &hd[f];
    int c;
    if (h->what != H_DRAG)
        return;
    c = ((x - h->x) - (y - h->y)) * h->n / h->px;
    if (c != h->done) {
        hold_turn(h->id, c - h->done);
        h->done = (int16_t)c;
        h->moved = 1;
    }
}
/* the FM-1's picture, drawn k times as large; x, y: in its own 240 x 240, px, py: as the pointer came (for a drag). What
 * it shows is what it works:
 *   its header: the play mark is PLAY (held: a new band); the tempo follows a drag; the section's letter is the next
 *   section; the key is SETUP (again: DICE, SPACE, back); the progression the next one, or either way with a drag;
 *   NEW BAND in the sky another band, a drag there one of the eighteen by name (2.10);
 *   a creature is its part's pad, a lane chooses its part (while the lanes show the effects: the effect);
 *   a page's rows are chosen, and the chosen row's value is the next one, or either way with a drag;
 *   under them the sound's name (as the progression's), the style's (the next) and the four values (a drag) */
static void pic_take(int f, int x, int y, int px, int py, int k)
{
    int page = FL.setup, plain = !page && !FL.fx_focus && !FL.fx_layer && !FL.style_page, c = x / 60, r;
    if (!in_box(x, y, 0, 0, FL_VIEW_W, FL_VIEW_W))
        return;
    if (y < 22) {
        if (x < 62)
            take(f, H_BTN, 0);
        else if (x < 121) {
            if (plain)
                take_drag(f, OWN(FL_E_SELECT), 0, px, py, 3 * k, 2);
        } else if (x < 160)
            take(f, H_SEC, (FL.sec_next ? FL.sec_next : FL.sec + 1) % FL_NSEC);
        else if (y < 11)
            tap(FL_B_GLO);
        else
            take_drag(f, VE_DATA, 1, px, py, 12 * k, 1);
    } else if (fl_view_band_btn(x, y))
        take_drag(f, BAND, 1, px, py, 12 * k, 1);
    else if (y < 122 && !page)
        take(f, H_PAD, c);
    else if (y < 122 && page == 3) {     /* SPACE: its title is the other two rows, PRESETS the next space, a row the row */
        r = (y - 35) / 36;
        if (y >= 35 && r < 2)
            put(Q_TURN, FL_E_SELECT, (FL.space_row & 2) + r - FL.space_row);
        else if (y < 35 && x < 100)
            put(Q_TURN, FL_E_SELECT, FL.space_row < 2 ? 2 : -2);
        else if (y < 35)
            take_drag(f, OWN(FL_E_PRESET), 1, px, py, 12 * k, 1);
    } else if (y < 122) {                /* SETUP, DICE */
        int at = page == 2 ? FL.dice_row : FL.setup_row;
        r = (y - 34) / 8;
        if (y < 34 || r >= (page == 2 ? FL_NDICE : FL_NSET))
            return;
        put(Q_TURN, FL_E_SELECT, r - at);
        if (x >= 120)
            take_drag(f, OWN(FL_E_PRESET), r == at, px, py, 12 * k, 1);
    } else if (y < 186) {
        r = (y - 122) / 16;
        if (FL.fx_layer || FL.fx_focus)
            take(f, H_FX, r * 4 + c);
        else if (plain && r != ui_part) {
            ui_part = r;
            tap(FL_B_SEL + r);
        }
    } else if (FL.seq_held && plain)     /* K6 held: the four are A, B, C and the fill */
        take(f, H_SEC, c);
    else if (y >= 200 && y < 227)
        take_value(f, c, px, py, 48 * k);
    else if (y < 200 && plain && !FL.edit) {
        if (x < 120)
            take_drag(f, OWN(FL_E_PRESET), 1, px, py, 12 * k, 1);
        else if (FL.tr[FL.part].style || FL.part == FL_CHORDS)
            tap(FL_B_ARP);
    }
}
static int big_play(int x, int y, int k) /* a press there is the big PLAY's */
{
    if (!in_box(x, y, k * OF_X, k * OF_Y, k * OF_W, k * OF_H) || (!offer() && !first_just()))
        return 0;
    play_btn(1);
    play_btn(0);
    return 1;
}
static void screen_take(int x, int y)    /* a finger, or a click, on the screen */
{
    int n;
    if (big_play(x, y, 1))
        return;
    if (y >= FK_Y) {                /* the captions over F1 to F6 */
        if (in_box(x, y, 0, FK_Y, 480, 320 - FK_Y))
            take(SCR, H_FKEY, x / 80);
    } else if (y >= VAL_Y)
        take_value(SCR, x < 10 ? 0 : x >= 355 ? 3 : (x - 10) / 115, x, y, 95);
    else if (x < PADS_X)
        pic_take(SCR, x, y, x, y, 1);
    else if (y < PADS_Y) {               /* the chosen part's sound, the TAPE */
        if (x >= TAPE_X)
            take(SCR, H_BTN, 3);
        else
            take_drag(SCR, OWN(FL_E_PRESET), 1, x, y, 12, 1);
    } else if (y < PADS_Y + 4 * TILE_H)
        take(SCR, H_PAD, (y - PADS_Y) / TILE_H * 4 + (x - PADS_X) / TILE_W);
    else if ((n = keys_at(x, y, PADS_X, KEYS_Y, 240, KEYS_H)) >= 0)
        take(SCR, H_KEY, n);
}
static void stage_take(int f, int x, int y)
{
    int n, b;
    if (big_play(x, y, 3))
        return;
    for (b = 0; b < 3; b++)
        if (in_box(x, y, SG_BTNX[b], SG_BTNY, SG_BTNW, SG_BTNH)) {
            take(f, H_BTN, b);
            return;
        }
    if ((n = keys_at(x, y, SG_X, SG_KEYY, SG_KEYW, SG_KEYH)) >= 0)
        take(f, H_KEY, n);
    else if (in_box(x, y, SG_X, SG_TAPEY - 4, SG_TAPEW, SG_TAPEH + 8))
        take(f, H_BTN, 3);
    else if ((n = stage_int_at(x, y, 0)) >= 0) {
        take(f, H_INTEN, 0);
        inten_set(n);
    } else if (in_box(x, y, SG_X, SG_PADY, 4 * SG_PAD, 4 * SG_PAD))
        take(f, H_PAD, (y - SG_PADY) / SG_PAD * 4 + (x - SG_X) / SG_PAD);
    else if (in_box(x, y, SG_SECX, SG_PADY, SG_SECW, 4 * SG_PAD))
        take(f, H_SEC, (y - SG_PADY) / SG_PAD);
    else
        pic_take(f, x / 3, y / 3, x, y, 3);
}
static uint32_t st_dirty = 0xFFFFFFFFu;  /* the picture's bands the stage has not drawn since they changed */
static void stage_touch(const vibe_event *e)
{
    int x = VIBE_STAGE_X(e), y = VIBE_STAGE_Y(e), f = e->midi[0] < 10 ? e->midi[0] : 0, n;
    if (e->id == VIBE_STAGE_SHOWN)
        st_dirty = 0xFFFFFFFFu;          /* (shown again: all of the picture) */
    else if (e->id == VIBE_STAGE_DOWN) {
        hold_end(f);
        stage_take(f, x, y);
    } else if (e->id == VIBE_STAGE_MOVE && hd[f].what == H_INTEN)    /* along INTENSITY's strip */
        inten_set(stage_int_at(x, y, 1));
    else if (e->id == VIBE_STAGE_MOVE && hd[f].what == H_KEY) {      /* along the keys: the next one */
        n = keys_at(x, y, SG_X, SG_KEYY, SG_KEYW, SG_KEYH);
        if (n >= 0 && n != hd[f].id)
            take(f, H_KEY, n);
    } else if (e->id == VIBE_STAGE_MOVE)
        hold_move(f, x, y);
    else if (e->id == VIBE_STAGE_UP)
        hold_end(f);
    else if (e->id == VIBE_STAGE_WHEEL) {    /* (its place is not told: it turns what was last clicked or dragged) */
        static float part;
        if (wheel_k >= 0) {
            part += e->value;
            n = (int)part;
            if (n)
                hold_turn(wheel_k, n);
            part -= (float)n;
        } else
            part = 0.0f;
    } else if (e->id == VIBE_STAGE_HIDDEN)
        for (f = 0; f < 10; f++) {       /* (the stage gone: everything it held let go, and none of it a click) */
            hd[f].moved = 1;
            hold_end(f);
        }
}

/* 2.9.3: encoders 1-4 pushed (they are buttons on a VIBE; on the web player a click on a knob, on the iPad page a tap):
   the value goes back to how it was made, pushed again to what you had (fl_seq_push says it for each page; the TAPE's
   three, K3 held, are here). Two pushes close together (a double click) are one, and a detent that comes with a push is
   the push's own. (Not taken by the firmware, a host plays pads 1-4 for them, vibe_extras_own: a click on a knob chose
   another part, the next one put it to sleep.) */
static uint32_t kp_ms[4];                /* when each was last pushed (eng_ms + 1; 0: never) */
static int kp_just(int k, uint32_t ms) { return kp_ms[k] && eng_ms + 1u - kp_ms[k] < ms; }
static void knob_push(int k)
{
    static float had[3] = {-1.0f, -1.0f, -1.0f};
    float now, to;
    if (help || kp_just(k, 350u))
        return;
    kp_ms[k] = eng_ms + 1u;
    if (!k3_down) {
        put(Q_PUSH, k, 0);
        return;
    }
    k3_turned = 1;                       /* (letting K3 go is not a tap) */
    if (k > 2)
        return;
    now = k == 0 ? TP.level : k == 1 ? TP.mon : (float)TP.kind;
    to = k == 0 ? TAPE_LEVEL_HOME : k == 1 ? TAPE_MON_HOME : 0.0f;
    if (now != to)
        had[k] = now;
    else if (had[k] >= 0.0f) {
        to = had[k];
        had[k] = -1.0f;
    }
    if (k == 0) TP.level = to;
    else if (k == 1) TP.mon = to;
    else {
        TP.kind = (int)to;
        input_on();
    }
}

void vibe_on_event(const vibe_event *e)
{
    int id, r = vf_event(e, &id);
    if (FL.run)
        played = 1;                      /* (here too: no picture is drawn in a closed window) */
    if (r != VF_NO)
        return;
    sv_touched = eng_ms;
    sv_checked = 0;
    switch (e->type) {
    case VIBE_EV_KEY:
        key(e->id, e->down);
        break;
    case VIBE_EV_PAD:
        pad(e->id, e->down);
        break;
    case VIBE_EV_MIDI: {                 /* a keyboard or the DAW: notes folded by octaves onto the FM-1's keys */
        int st = e->midi[0] & 0xF0, n = e->midi[1], down = st == 0x90 && e->midi[2];
        if (st == 0x90 || st == 0x80) {
            while (n < FL_KEY0) n += 12;
            while (n >= FL_KEY0 + FL_NKEY) n -= 12;
            n -= FL_KEY0;
            if (down) midi_held |= 1u << n;
            else midi_held &= ~(1u << n);
            put(Q_KEY, n, down);
        } else if (st == 0xB0 && (n == 120 || n == 123)) {
            for (n = 0; n < FL_NKEY; n++)
                if (midi_held >> n & 1u)
                    put(Q_KEY, n, 0);
            midi_held = 0;
        }
        break;
    }
    case VIBE_EV_ENCODER: {
        int k = e->id, c;
        if (k >= VE_COUNT || (k <= VE_4 && kp_just(k, 150u)))
            break;
        acc[k] += e->value;
        c = (int)acc[k];
        if (!c)
            break;
        acc[k] -= (float)c;
        turned(k, c);
        break;
    }
    case VIBE_EV_BUTTON:
        switch (e->id) {
        case VB_SHIFT: shift = e->down; break;
        case VB_HOME: if (e->down) help = !help; break;
        case VB_RETURN:
            if (help) {
                if (e->down) help = 0;
            } else
                btn(FL_B_HOME, e->down);
            break;
        case VB_PLAY: play_btn(e->down); break;
        case VB_STOP:
            if (e->down && FL.run)
                tap(FL_B_PLAY);
            else if (e->down)
                put(Q_HUSH, 0, 0);
            break;
        case VB_REC: btn(FL_B_REC, e->down); break;
        case VB_OCT_DOWN: btn(FL_B_OCTDN, e->down); break;
        case VB_OCT_UP: btn(FL_B_OCTUP, e->down); break;
        case VB_K1: btn(FL_B_SAVE, e->down); break;
        case VB_K2: btn(FL_B_GLO, e->down); break;
        case VB_K3: k3(e->down); break;
        case VB_K4:
            k4_down = e->down != 0;
            btn(FL_B_ARP, e->down);
            break;
        case VB_K5:
            k5_down = e->down != 0;
            btn(FL_B_FX, e->down);
            break;
        case VB_K6:
            k6_down = e->down != 0;
            btn(FL_B_SEQ, e->down);
            break;
        default:
            if (e->id >= VB_F1 && e->id <= VB_F6)
                fkey(e->id - VB_F1, e->down);
            else if (e->down && e->id >= VB_X1 && e->id < VB_X1 + 4)
                knob_push(e->id - VB_X1);    /* (A's and B's pushes have no job) */
            break;
        }
        break;
    case VIBE_EV_PEDAL:                  /* the switch is REC: tap to loop, hold to take the last layer back; an
                                            expression pedal is INTENSITY, heel the kick alone, toe all of it */
        if (e->id == VIBE_PEDAL_SWITCH)
            btn(FL_B_REC, e->down);
        else if (e->id == VIBE_PEDAL_EXPR)
            inten_set((int)(vd_clamp(e->value, 0.0f, 1.0f) * (float)FL_INTEN_MAX + 0.5f));
        break;
    case VIBE_EV_TOUCH: {
        int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
        if (help && e->id != VIBE_TOUCH_UP) {   /* a tap closes the controls (a finger's end always counts: a pad held
                                                   as HOME came is let go) */
            if (e->id == VIBE_TOUCH_DOWN) help = 0;
            break;
        }
        if (e->id == VIBE_TOUCH_DOWN) {
            hold_end(SCR);
            screen_take(x, y);
        } else if (e->id == VIBE_TOUCH_MOVE && hd[SCR].what == H_KEY) {
            int n = keys_at(x, y, PADS_X, KEYS_Y, 240, KEYS_H);
            if (n >= 0 && n != hd[SCR].id)
                take(SCR, H_KEY, n);
        } else if (e->id == VIBE_TOUCH_MOVE)
            hold_move(SCR, x, y);
        else if (e->id == VIBE_TOUCH_UP)
            hold_end(SCR);
        break;
    }
    case VIBE_EV_STAGE:                  /* the stage: each finger (pointer) holds one thing at a time */
        stage_touch(e);
        break;
    case VIBE_EV_SAVE:
        song_store(1);
        tape_store(1);
        now_store();
        break;
    case VIBE_EV_PARAM:
        param_in(e->id, e->value);
        break;
    case VIBE_EV_CLOCK: {                /* CLK IN: a pulse, value = seconds since the one before (0: the first) */
        float t = e->value * 10000.0f;
        put(Q_CLK, 0, !(t > 0.0f) ? 0 : t > 32767.0f ? 32767 : t < 1.0f ? 1 : (int)(t + 0.5f));
        break;
    }
    case VIBE_EV_TRANSPORT:              /* (a host that also fills vibe_transport() is followed from there) */
        if (e->id == VIBE_TRANSPORT_PLAY)
            ev_play = e->down;
        else if (e->id == VIBE_TRANSPORT_TEMPO)
            ev_bpm = e->value;
        break;
    default:
        break;
    }
}

/* ===================================================================== the start (control flow) === */
static uint16_t pic[FL_VIEW_W * FL_VIEW_W];      /* the FM-1's picture, 240 x 240 */
#define STW 1200
#define STH 720
static uint16_t stage_fb[STW * STH];

void vibe_on_init(float sample_rate)
{
    int k, n;
    conv_init(sample_rate);
    for (k = 0; k < FL_NKEY; k++)
        if (fl_seq_white(k) >= 0)
            WK[fl_seq_white(k)] = k;
    for (k = 0, n = 0; k < FL_NKEY && n < 11; k++)
        if (fl_seq_white(k) < 0)
            BK[n++] = k;
    fl_eng_init();
    fl_seq_init();
    fl_seq_latency(12);                  /* key to ear on a VIBE FM (an old song keeps its own) */
    n = vibe_store_read("bank.fl", bank, (int)sizeof bank);
    if (n > 0)
        fl_seq_bank_load(bank, n);
    bank_gen = fl_bank_gen;
    n = vibe_store_read("song.fl", song, (int)sizeof song);
    if (n > 0 && fl_seq_load(song, n) <= 0) {
        fl_eng_init();
        fl_seq_init();
        fl_seq_latency(12);
        fl_seq_band_offer();             /* (a song this version cannot read: as a first open) */
    }
    if (n > 0)
        sv_sum = crc(song, n);
    if (n <= 0 || !(song[SONG_PART] & 0x80u))
        fl_seq_band_offer();             /* a first open: its first PLAY is the band. And so again while nothing has been
                                            played (2.9.4: the untouched song was kept after four seconds, and whoever
                                            came back got the metronome alone; with anything in the song, no band) */
    {
        uint8_t b[FL_NOW_MAX];           /* a DAW's project: what was locked and latched */
        fl_seq_now_load(b, vibe_store_read("now.fl", b, (int)sizeof b));
    }
    tape_load();
    fl_view_init();
    ui_part = FL.part;
    params_init();
    vibe_clock_out(1);                   /* (silent while a DAW or a MIDI clock leads) */
    vf_mode(VF_ON_HOLD);                 /* DATA is the progression: ENTER held is FOCUS */
    vibe_extras_own(1);                  /* the encoders' pushes come here (knob_push), not as pads 1-4 */
    vibe_stage(stage_fb, STW, STH, 0x0B1020u, VIBE_STAGE_REPLACES);   /* (the stage is its face: a host that can opens with it, the device one key away) */
    for (k = 0; k < 6; k++)
        vibe_label(VB_K1 + k, (const char *const[]){"KEEP", "SETUP", "TAPE", "STYLE", "FX", "SEQ"}[k]);
}

/* ======================================================================= the picture (control flow) === */
static const char *const HELP[] = {      /* (the SDK's overview shows 22 rows, the second column about eighteen
                                            letters: keep to both, or rows are dropped and words cut) */
    "PADS 1-4", "part; held: wipe",
    "PADS 5-16", "effects; +A: swap",
    "PAD + ENC 1-4", "its values; 4: lock",
    "ENC 1-4", "value; push: reset",
    "A / B", "part / its sound",
    "SHIFT + A / B", "tempo / intensity",
    "DATA", "chord progression",
    "PLAY HELD", "a new band",
    "PLAY + DATA", "a band by name",
    "REC, PEDAL", "loop; held: undo",
    "F1-F3 F4 F5", "A B C, fill, mute",
    "SHIFT + F1-F4", "the four parts",
    "K1 KEEP", "loop; held: edit",
    "K2 SETUP", "then DICE, SPACE",
    "K3 TAPE: IN 1", "held: undo, wipe",
    "K3 + ENC 1-3", "level, hear, input",
    "K4 STYLE", "next; held: page",
    "K4 HELD + B / K1", "rows / keep arp",
    "K5 FX HELD", "16 effects on keys",
    "K6 SEQ", "tap: other section",
    "K6 HELD + F1-F3", "a chain, in turn",
    "RETURN", "free; 2s: new song",
};
static void lights(void)
{
    int p, a = 0;
    uint32_t held = FL.fx_held | FL.fx_latch;
    for (p = 0; p < 16; p++) {
        if (p < 4) {
            float lv = FL.tr[p].mute || inten_out(p) ? 0.06f : p == FL.part ? 1.0f : fl_seq_stage(p) ? 0.4f : 0.15f;
            if (FL.tr[p].rec) lv = (FL.now_ms >> 7 & 1u) ? 1.0f : 0.3f;
            vibe_led_pad(p, FL.tr[p].rec ? 0xFF3040u : rgb(PARTCOL[p]), lv);
        } else {
            int on = (int)(held >> (p - 4) & 1u);
            uint32_t col = FL.fx_slot[p - 4].type < FL_FX_NTAPE ? 0xFF8A3Du : 0x58C8FFu;
            vibe_led_pad(p, on ? 0xFFFFFFu : col, on ? 1.0f : 0.18f);
        }
    }
    for (p = 0; p < 4; p++) a |= FL.tr[p].rec;
    vibe_led_button(VB_REC, 0xFF3040u, a || FL.rec ? 1.0f : 0.1f);
    vibe_led_button(VB_PLAY, FL.led_play & FL_LED_RED ? 0xFF3040u : 0x40FF70u,
                    FL.run || (ci_arm && (FL.now_ms >> 7 & 1u)) ? 1.0f :         /* (blinks: PLAY waits for CLK IN) */
                    first_play() ? 0.25f + 0.75f * breath() : 0.1f);     /* (breathes: the band waits for it) */
    vibe_led_button(VB_K5, 0xFFD166u, FL.fx_layer ? 1.0f : 0.15f);
    vibe_led_button(VB_K6, 0xFFD166u, FL.seq_held ? 1.0f : 0.15f);
    vibe_led_button(VB_K2, FL.setup == 3 ? 0xB48CFFu : FL.setup == 2 ? 0x58C8FFu : 0xFFD166u, FL.setup ? 1.0f : 0.15f);
                                         /* (DICE: blue; SPACE: violet) */
    vibe_led_button(VB_K4, 0xFFD166u, FL.tr[FL.part].style ? 0.8f : 0.15f);
    vibe_led_button(VB_K1, 0xFFD166u, 0.15f);
    {
        int st = TP.state, blink = (int)(FL.now_ms >> 7 & 1u);
        uint32_t col = st == TAPE_REC || st == TAPE_CLOSING ? 0xFF3040u : st == TAPE_DUB ? 0xFF8A3Du : st == TAPE_PLAY ? 0x40FF70u : st == TAPE_ARMED ? 0xFF3040u : 0xFFD166u;
        vibe_led_button(VB_K3, col, st == TAPE_EMPTY ? 0.15f : st == TAPE_ARMED || st == TAPE_CLOSING ? (blink ? 1.0f : 0.2f) : TP.mute ? 0.2f : 1.0f);
    }
}
static void blit_pic(uint16_t *fb, int fbw, int x0, int y0, int s)
{
    int y, x, i, j;
    for (y = 0; y < FL_VIEW_W; y++) {
        const uint16_t *src = pic + y * FL_VIEW_W;
        for (j = 0; j < s; j++) {
            uint16_t *d = fb + (y0 + y * s + j) * fbw + x0;
            if (s == 1)
                memcpy(d, src, FL_VIEW_W * 2);
            else
                for (x = 0; x < FL_VIEW_W; x++)
                    for (i = 0; i < s; i++)
                        d[x * s + i] = src[x];
        }
    }
}
/* a name on a tile, around its middle: on two lines when it does not fit on one */
static void label(const char *name, int cx, int cy, int w, int f, uint32_t col)
{
    char s[24];
    int i, sp = -1, fh = vg_font_height(f);
    for (i = 0; name[i] && i < 23; i++) {
        s[i] = name[i];
        if (s[i] == ' ')
            sp = i;
    }
    s[i] = 0;
    if (vg_text_width(s, f) <= w || sp < 0) {
        vg_text(s, cx, cy - fh / 2, f, col, VG_CENTER);
        return;
    }
    s[sp] = 0;
    vg_text(s, cx, cy - fh, f, col, VG_CENTER);
    vg_text(s + sp + 1, cx, cy, f, col, VG_CENTER);
}
/* the pad map: four parts, twelve effect keys; w, h a tile; f the font */
static void draw_pads(int x0, int y0, int w, int h, int big)
{
    int p;
    char b[16];
    uint32_t held = FL.fx_held | FL.fx_latch;
    for (p = 0; p < 16; p++) {
        int x = x0 + p % 4 * w, y = y0 + p / 4 * h;
        if (p < 4) {
            uint32_t c = rgb(PARTCOL[p]);
            int on = p == FL.part, mute = FL.tr[p].mute, out = inten_out(p);
            vg_round(x + 1, y + 1, w - 2, h - 2, 5, on ? c : vg_mix(C_BG2, c, mute || out ? 0.12f : 0.3f));
            if (FL.tr[p].rec)
                vg_frame(x + 1, y + 1, w - 2, h - 2, 2, C_RED);
            vg_text(PART[p], x + w / 2, y + h / 2 - vg_font_height(big ? VG_BIG : VG_BOLD) / 2 - (big ? 8 : 0), big ? VG_BIG : VG_BOLD, on ? C_INK : mute || out ? C_DIM : C_TEXT, VG_CENTER);
            if (big)
                vg_text(mute ? "MUTED" : out ? "QUIET" : fl_seq_stage(p) ? "LOOP" : FL.tr[p].style ? fl_seq_style_name(p) : "EGG",
                        x + w / 2, y + h / 2 + 16, VG_SMALL, on ? C_INK : C_DIM, VG_CENTER);  /* (no loop but a style:
                                                                                                  what plays) */
        } else {
            int k = p - 4, on = (int)(FL.fx_held >> k & 1u), lock = (int)(FL.fx_latch >> k & 1u);
            uint32_t c = FL.fx_slot[k].type < FL_FX_NTAPE ? 0xFF8A3Du : 0x58C8FFu;
            vg_round(x + 1, y + 1, w - 2, h - 2, 5, on ? c : lock ? vg_mix(C_BG2, c, 0.55f) : C_BG2);
            if (FL.fx_focus == k + 1)
                vg_frame(x + 1, y + 1, w - 2, h - 2, 2, C_GOLD);
            label(fl_seq_fx_label(k, b), x + w / 2, y + h / 2, w - 6, big ? VG_MED : VG_SMALL, held >> k & 1u ? C_INK : C_TEXT);
            if (big && lock)
                vg_text("LOCKED", x + w / 2, y + h / 2 + 12, VG_SMALL, C_INK, VG_CENTER);
        }
    }
}
/* the keys that fit: the chord's root bright, its notes half, the scale's notes faint (the FM-1 lights its keys so) */
static void draw_keys(int x0, int y0, int w, int h)
{
    static const int8_t WH[7] = {0, 2, 4, 5, 7, 9, 11};
    uint32_t c = rgb(PARTCOL[FL.part]);
    int kw = w / 15, i, k;
    for (i = 0; i < 15; i++) {           /* the white keys, C4 to C6 */
        int n = i / 7 * 12 + WH[i % 7], fk = fl_key(n), lv = (int)(FL.led_key >> fk & 1u) * 3 + (int)(FL.led_key_mid >> fk & 1u) * 2 + (int)(FL.led_key_dim >> fk & 1u);
        uint32_t col = lv >= 3 ? c : lv == 2 ? vg_mix(0xE8E8E8u, c, 0.55f) : lv == 1 ? vg_mix(0xE8E8E8u, c, 0.2f) : 0x9AA0B0u;
        if (n < VIBE_KEYS && key_on[n]) col = 0xFFFFFFu;
        vg_rect(x0 + i * kw + 1, y0, kw - 2, h, col);
    }
    for (i = 0; i < 14; i++) {           /* the black keys */
        int deg = i % 7, n, fk, lv;
        uint32_t col;
        if (deg == 2 || deg == 6) continue;
        n = i / 7 * 12 + WH[deg] + 1;
        fk = fl_key(n);
        lv = (int)(FL.led_key >> fk & 1u) * 3 + (int)(FL.led_key_mid >> fk & 1u) * 2 + (int)(FL.led_key_dim >> fk & 1u);
        col = lv >= 3 ? c : lv == 2 ? vg_mix(0x202028u, c, 0.6f) : lv == 1 ? vg_mix(0x202028u, c, 0.3f) : 0x1A1C24u;
        if (key_on[n]) col = 0xFFFFFFu;
        k = x0 + (i + 1) * kw - kw / 3;
        vg_rect(k, y0, kw * 2 / 3, h * 3 / 5, col);
    }
}
/* the four values above F1-F4 */
static void draw_values(void)
{
    int c, part = FL.part;
    char b[24], t[8];
    for (c = 0; c < 4; c++) {
        int x = 10 + c * 115;
        const char *nm = "", *val = 0;
        float v = -1.0f;
        if (k3_down) {                   /* K3 held: the TAPE */
            nm = c == 0 ? "TAPE LEVEL" : c == 1 ? "HEAR IN 1" : c == 2 ? "INPUT" : "LOOP";
            if (c == 0) v = TP.level;
            else if (c == 1) v = TP.mon;
            else if (c == 2) val = KIND[TP.kind];
            else {
                char *q = b;
                if (TP.bars) {
                    vg_itoa(TP.bars, q);
                    while (*q) q++;
                    *q++ = ' ';
                    *q++ = 'B'; *q++ = 'A'; *q++ = 'R'; *q++ = 'S';
                    *q = 0;
                } else {
                    q[0] = '-'; q[1] = 0;
                }
                val = b;
            }
        } else if (FL.edit && !FL.setup && !FL.fx_layer) {   /* the note editor: the note, its start, length, pitch */
            nm = fl_seq_edit_name(c);
            val = fl_seq_edit_value(c, b);
        } else if (FL.fx_focus) {        /* an effect pad is held: its three values and its lock */
            int key = FL.fx_focus - 1;
            const fl_fxslot *sl = &FL.fx_slot[key];
            const fl_fxdef *fd = fl_eng_fx_def(sl->type);
            if (c < 3) {
                nm = fd->p[c].name;
                if (fd->p[c].list)
                    val = fl_eng_fx_val(sl->type, c, sl->v[c], t);
                else
                    v = (float)sl->v[c] / (float)(fd->p[c].n - 1);
            } else {
                nm = "LOCK";
                val = FL.fx_latch >> key & 1u ? "LOCKED" : "FREE";
            }
        } else if (FL.style_page) {      /* K4 held: the style's four values (A: the style, B: the row) */
            int eng = fl_seq_style_engine(part), row = fl_seq_style_row(part);
            const uint8_t *sv = fl_seq_style_vals(part);
            if (row != FL_ROW_VALUES) {  /* FEEL or ECHO */
                nm = fl_row_knob(row, c);
                val = fl_row_word(row, c, fl_seq_row_vals(part, row)[c], b);
                if (!val)                /* (an amount: a bar) */
                    v = (float)fl_seq_row_vals(part, row)[c] / (float)(fl_row_n(row, c) - 1);
            } else if (eng) {
                nm = fl_style_knob(eng, c);
                val = fl_style_word(eng, c, sv[c], b);
                if (!val)                /* (DICE, SPICE: an amount, a bar) */
                    v = (float)sv[c] / (float)(fl_style_n(eng, c) - 1);
            } else {
                nm = c ? "" : "STYLE";
                val = c ? "" : fl_seq_style_name(part);
            }
        } else if (FL.setup == 3) {      /* SPACE: the row of four (A), the space (B) */
            int k = FL.space_row * 4 + c;
            nm = fl_seq_set_name(FL_NSET + FL_NDICE + k);
            val = fl_seq_set_value(FL_NSET + FL_NDICE + k, b);
        } else if (FL.setup == 2) {      /* DICE: how far each part improvises (A and B: the row and its value) */
            nm = PART[c];
            v = (float)FL.imp[c] / (float)FL_IMP_MAX;
        } else if (FL.setup || FL.fx_layer) {    /* the setup page, or FX held: the four parts' levels (A and B
                                                    are the setup's row and value, shown in the picture) */
            nm = PART[c];
            v = (float)FL.level[c] / 32.0f;
        } else {
            nm = fl_eng_knob_name(part, c);
            val = fl_eng_knob_word(part, c);
            v = fl_eng_knob_now(part, c);
        }
        vg_round(x + 2, VAL_Y, 111, 38, 5, C_BG2);
        vg_text(nm, x + 9, VAL_Y + 2, VG_SMALL, C_DIM, VG_LEFT);
        if (val)
            vg_text(val, x + 9, VAL_Y + 17, VG_MED, C_TEXT, VG_LEFT);
        else if (v >= 0.0f) {
            uint32_t col = FL.fx_focus ? C_GOLD : FL.fx_layer ? rgb(PARTCOL[c]) : rgb(PARTCOL[part]);
            vg_text(vg_itoa((int)(v * 100.0f + 0.5f), t), x + 104, VAL_Y + 2, VG_SMALL, C_TEXT, VG_RIGHT);
            vg_rect(x + 9, VAL_Y + 22, 95, 8, C_LINE);
            vg_rect(x + 9, VAL_Y + 22, (int)(95.0f * vd_clamp(v, 0.0f, 1.0f)), 8, col);
            vibe_led_ring(VE_1 + c, vd_clamp(v, 0.0f, 1.0f), 0);
        }
        vibe_link_encoder(VE_1 + c, nm, val ? val : v >= 0.0f ? vg_itoa((int)(v * 100.0f + 0.5f), t) : "");
    }
}
static void draw_fkeys(void)
{
    static const char *const SEC[6] = {"A", "B", "C", "FILL", "MUTE", "HELP"};
    int k;
    for (k = 0; k < 6; k++) {
        int x = k * 80, on = 0, next = 0;
        const char *cap = shift && k < 4 ? PART[k] : SEC[k];
        if (!(shift && k < 4)) {
            if (k < 3) {
                on = k == FL.sec;
                next = FL.sec_next == k + 1 && (FL.now_ms >> 7 & 1u);
            } else if (k == 3)
                on = FL.fill;
            else if (k == 4)
                on = FL.tr[FL.part].mute;
        } else
            on = k == FL.part;
        vg_round(x + 3, 285, 74, 31, 5, on ? C_GOLD : next ? vg_mix(C_BG2, C_GOLD, 0.5f) : C_BG2);
        vg_text(cap, x + 40, 293, VG_BOLD, on ? C_INK : C_TEXT, VG_CENTER);
        vibe_label(VB_F1 + k, cap);
        vf_key(VB_F1 + k, x + 3, 285, 74, 31);
    }
}

/* INTENSITY as eight steps, KICK to ALL: lit up to the level, the level itself gold */
static void draw_inten(int x, int y, int w, int h)
{
    int k, lv = fl_seq_intensity(), sw = w / (FL_INTEN_MAX + 1);
    int fh = vg_font_height(VG_SMALL);
    for (k = 0; k <= FL_INTEN_MAX; k++) {
        uint32_t c = k == lv ? C_GOLD : k < lv ? vg_mix(C_BG2, C_GOLD, 0.42f) : C_BG2, ink = k <= lv ? C_INK : C_DIM;
        const char *nm = fl_seq_intensity_name(k);
        int cx = x + k * sw + sw / 2;
        vg_round(x + k * sw + 1, y, sw - 2, h, 6, c);
        if (vg_text_width(nm, VG_SMALL) > sw - 8) {      /* (BASSLINE, too long for its step: BASS over LINE) */
            char a[5] = {nm[0], nm[1], nm[2], nm[3], 0};
            vg_text(a, cx, y + h / 2 - fh + 1, VG_SMALL, ink, VG_CENTER);
            vg_text(nm + 4, cx, y + h / 2 - 1, VG_SMALL, ink, VG_CENTER);
        } else
            vg_text(nm, cx, y + (h - fh) / 2, VG_SMALL, ink, VG_CENTER);
    }
}
static const char *const INTEN_SAY[FL_INTEN_MAX + 1] = {"the kick alone", "+ snare, clap, rim", "+ hats, shaker",
                                                        "+ the bass on the beat", "+ all of the bass", "+ the chords",
                                                        "+ the lead", "all of it"};
static int inten_seen = FL_INTEN_MAX, inten_pop;
static uint32_t inten_t;
static void draw_inten_pop(void)         /* the screen: a moment after INTENSITY moves, over the pads */
{
    int b, x = PADS_X + 8;
    vg_round(x, 56, 224, 116, 8, C_BG2);
    vg_frame(x, 56, 224, 116, 2, C_GOLD);
    vg_text("INTENSITY", x + 112, 62, VG_SMALL, C_DIM, VG_CENTER);
    vg_text(fl_seq_intensity_name(inten_seen), x + 112, 76, VG_BIG, C_GOLD, VG_CENTER);
    for (b = 0; b <= FL_INTEN_MAX; b++)
        vg_rect(x + 16 + b * 24, 108, 20, 12, b <= inten_seen ? C_GOLD : C_LINE);
    vg_text(INTEN_SAY[inten_seen], x + 112, 128, VG_SMALL, C_TEXT, VG_CENTER);
    vg_text("SHIFT + B", x + 112, 148, VG_SMALL, C_DIM, VG_CENTER);
}

/* the first screen's big PLAY, k times as large as on the screen (offer) */
static void draw_offer(int k)
{
    int x = OF_X * k, y = OF_Y * k, w = OF_W * k, h = OF_H * k, f = k > 1 ? VG_BIG | VG_X2 : VG_BIG;
    int fh = vg_font_height(f), tw = vg_text_width("PLAY THE BAND", f), t = fh * 5 / 14, x0, y0 = k > 1 ? y + 8 : y + (h - fh) / 2;
    float cy = (float)y0 + (float)fh * 0.5f;
    x0 = x + (w - tw - 3 * t) / 2;
    vg_round(x, y, w, h, 6 * k, vg_mix(0x1F8F45u, C_GREEN, breath()));
    vg_tri((float)x0, cy - (float)t, (float)x0, cy + (float)t, (float)x0 + (float)t * 1.7f, cy, C_INK);
    vg_text("PLAY THE BAND", x0 + 3 * t, y0, f, C_INK, VG_LEFT);
    if (k > 1)
        vg_text("click, or press SPACE", x + w / 2, y + h - vg_font_height(VG_BIG) - 8, VG_BIG, C_INK, VG_CENTER);
}

/* the TAPE in the corner: what it does now, where it is in its loop, what comes in */
static void draw_tape(int x, int y, int w, int h)
{
    static const char *const ST[6] = {"EMPTY", "ARMED", "REC", "CLOSING", "PLAY", "LAYER"};
    static const char *const SAYS[4] = {"", "UNDONE", "BACK", "NO ROOM"};
    int st = TP.state, blink = (int)(FL.now_ms >> 7 & 1u);
    uint32_t col = st == TAPE_REC || st == TAPE_CLOSING || (st == TAPE_ARMED && blink) ? C_RED : st == TAPE_DUB ? 0xFF8A3Du : st == TAPE_PLAY ? C_GREEN : C_DIM;
    int says = TP.says && FL.now_ms - TP.says_ms < 1500u;
    const char *word = says ? SAYS[TP.says] : TP.mute && st >= TAPE_PLAY ? "MUTED" : ST[st];
    vg_round(x, y, w, h, 5, C_BG2);
    if (vg_text_width("TAPE", VG_SMALL) + vg_text_width(word, VG_SMALL) + 12 <= w)   /* (a long word has the small box to
                                                                                        itself) */
        vg_text("TAPE", x + 5, y + 2, VG_SMALL, C_DIM, VG_LEFT);
    vg_text(word, x + w - 3, y + 2, VG_SMALL, says ? C_GOLD : col, VG_RIGHT);
    vg_rect(x + 6, y + h - 10, w - 12, 4, C_LINE);
    if (st >= TAPE_PLAY)
        vg_rect(x + 6, y + h - 10, (int)((float)(w - 12) * TP.pos01), 4, col);
    else if (st == TAPE_REC || st == TAPE_CLOSING)
        vg_rect(x + 6, y + h - 10, w - 12, 4, col);
    vg_rect(x + 6, y + h - 4, (int)((float)(w - 12) * vd_clamp(TP.in_peak * 2.0f, 0.0f, 1.0f)), 2, C_GOLD);
}

void vibe_on_draw(uint16_t *fb)
{
    uint32_t ms = __atomic_load_n(&eng_ms, __ATOMIC_ACQUIRE);
    int b;
    if (q_empty()) {
        ui_part = FL.part;
        ui_inten = fl_seq_intensity();
    }
    if (FL.run)
        played = 1;
    breath_tick(ms);
    params_out();
    if (fl_seq_intensity() != inten_seen) {     /* INTENSITY moved (a knob, the pedal, the stage, the DAW): shown */
        inten_seen = fl_seq_intensity();
        inten_t = ms;
        inten_pop = 1;
    } else if (inten_pop && ms - inten_t > 1600u)
        inten_pop = 0;
    if (k3_down && !k3_fired && !k3_turned && ms - k3_t0 >= 1000u) {
        k3_fired = 1;                    /* K3 held a second: one step back (tape_cmd) */
        put(Q_TAPE, TAPE_BACK, 0);
    }
    {                                    /* from a sound heard to the same sound back in: the host's, or twice LATENCY */
        int lo = vibe_latency_out(), li = vibe_latency_in();
        TP.lrt = lo > 0 && li > 0 ? lo + li : (int)((float)FL.lat_ms * 2.0f * host_sr / 1000.0f) + (lo > 0 ? lo : 0);
    }
    fl_view_tick(ms);
    for (b = 0; b < FL_NBAND; b++)
        if (fl_view_dirty(b)) {
            fl_view_draw(b, pic + FL_BANDS[b].y * FL_VIEW_W);
            st_dirty |= 1u << b;
        }
    vibe_link_screen(pic);               /* an FM-1 under VIBE FM Link shows FMLOOP as on its own screen */
    vibe_link_page(PART[FL.part]);
    lights();
    if (!FL.run && !FL.keys_down && !sv_checked && ms - sv_touched > 4000u) {
        int t = tape_store(0);           /* stopped and untouched for four seconds: the song is kept, and its TAPE */
        sv_checked = t != 0;
        if (t == 2)
            put(Q_SAY, FL_MSG_SAVED, 0);
        song_store(0);
    } else if (!sv_checked && ms - sv_touched > 1000u)
        bank_store();                    /* (an arp kept while it plays: kept at once, a file of 420 bytes) */
    vg_begin(fb);
    if (help) {
        vg_controls("FMLOOP", HELP, (int)(sizeof HELP / sizeof HELP[0] / 2));
        return;
    }
    vg_clear(C_BG);
    blit_pic(fb, VIBE_SCREEN_W, PIC_X, 0, 1);
    if (offer())
        draw_offer(1);
    /* right: the chosen part and its sound, big; the pad map; the keys that fit the chord */
    vg_text(PART[FL.part], PADS_X + 6, 4, VG_BOLD, rgb(PARTCOL[FL.part]), VG_LEFT);
    vg_text(fl_eng_patch_name(FL.part, fl_eng_patch_now(FL.part)), PADS_X + 6, 15, VG_BIG, C_TEXT, VG_LEFT);
    draw_tape(TAPE_X, 3, 84, 31);
    draw_pads(PADS_X, PADS_Y, TILE_W, TILE_H, 0);
    draw_keys(PADS_X, KEYS_Y, 240, KEYS_H);
    if (inten_seen < FL_INTEN_MAX)       /* the band thinned: a small meter beside the part's name */
        for (b = 0; b <= FL_INTEN_MAX; b++)
            vg_rect(298 + b * 11, 6, 9, 7, b <= inten_seen ? C_GOLD : C_LINE);
    if (inten_pop)
        draw_inten_pop();
    vf_begin();
    draw_values();
    for (b = 0; b < 4; b++)
        vf_encoder(VE_1 + b, 12 + b * 115, VAL_Y, 111, 38);
    draw_fkeys();
    vf_end(C_GOLD);
}

void vibe_on_stage(uint16_t *fbs, int w, int h)
{
    static const char *const BN[3] = {"PLAY", "REC", "STOP"};
    static const char KEYS[] = "SPACE: PLAY   O: REC   Z TO /: KEYS   1-8, Q-I: PADS";
    static const char *const SEC[4] = {"A", "B", "C", "FILL"};
    static int was;                      /* the big PLAY was drawn on the picture */
    int b, y, x, f, now = offer();
    (void)w, (void)h;
    if (was && !now)
        st_dirty |= 1u << FL_BAND_STAGE;
    was = now;
    for (b = 0; b < FL_NBAND; b++)       /* the picture, three times as large: only the bands that changed (the host
                                            keeps the stage between pictures) */
        if (st_dirty >> b & 1u)
            for (y = FL_BANDS[b].y; y < FL_BANDS[b].y + FL_BANDS[b].h; y++) {
                const uint16_t *src = pic + y * FL_VIEW_W;
                uint16_t *d = fbs + y * 3 * STW;
                for (x = 0; x < FL_VIEW_W; x++)
                    d[3 * x] = d[3 * x + 1] = d[3 * x + 2] = src[x];
                memcpy(d + STW, d, 3 * FL_VIEW_W * 2);
                memcpy(d + 2 * STW, d, 3 * FL_VIEW_W * 2);
            }
    st_dirty = 0;
    if (now)
        draw_offer(3);
    vg_rect(3 * FL_VIEW_W, 0, STW - 3 * FL_VIEW_W, STH, C_BG);
    vg_text("FMLOOP", SG_X, 8, VG_BIG | VG_X2, C_GOLD, VG_LEFT);
    for (b = 0; b < 3; b++) {            /* PLAY lit while the song runs, REC while it records */
        int on = b == 0 ? FL.run != 0 : b == 1 ? FL.rec != 0 : 0;
        uint32_t c = b == 1 ? C_RED : C_GREEN;
        vg_round(SG_BTNX[b], SG_BTNY, SG_BTNW, SG_BTNH, 8, on ? c : C_BG2);
        vg_frame(SG_BTNX[b], SG_BTNY, SG_BTNW, SG_BTNH, 2, on ? c : !b && first_play() ? vg_mix(C_LINE, c, breath()) : C_LINE);
        vg_text(BN[b], SG_BTNX[b] + SG_BTNW / 2, SG_BTNY + (SG_BTNH - vg_font_height(VG_BIG)) / 2, VG_BIG,
                on ? C_INK : C_TEXT, VG_CENTER);
    }
    draw_tape(SG_X, SG_TAPEY, SG_TAPEW, SG_TAPEH);
    draw_pads(SG_X, SG_PADY, SG_PAD, SG_PAD, 1);
    for (b = 0; b < 4; b++) {            /* the sections and the fill, as F1 to F4 */
        int on = b < FL_NSEC ? b == FL.sec : FL.fill, next = b < FL_NSEC && FL.sec_next == b + 1 && (FL.now_ms >> 7 & 1u);
        int fs = b < FL_NSEC ? VG_BIG : VG_BOLD;
        vg_round(SG_SECX + 1, SG_PADY + b * SG_PAD + 1, SG_SECW - 2, SG_PAD - 2, 5, on ? C_GOLD : next ? vg_mix(C_BG2, C_GOLD, 0.5f) : C_BG2);
        vg_text(SEC[b], SG_SECX + SG_SECW / 2, SG_PADY + b * SG_PAD + (SG_PAD - vg_font_height(fs)) / 2, fs, on ? C_INK : C_TEXT, VG_CENTER);
    }
    draw_inten(SG_X, SG_INTY, SG_KEYW, SG_INTH);
    draw_keys(SG_X, SG_KEYY, SG_KEYW, SG_KEYH);
    f = vg_text_width(KEYS, VG_BIG) <= SG_KEYW ? VG_BIG : VG_MED;
    vg_text(KEYS, SG_X + SG_KEYW / 2, SG_KEYY + SG_KEYH + 10, f, C_DIM, VG_CENTER);
}
