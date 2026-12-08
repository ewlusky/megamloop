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
enum { Q_KEY, Q_BTN, Q_TURN, Q_SAY, Q_TAPE };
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
static void drain(void)                  /* the audio flow */
{
    uint32_t w = __atomic_load_n(&q_w, __ATOMIC_ACQUIRE), r = q_r, ms = eng_ms;
    for (; r != w; r++) {
        const qcmd *c = &Q[r % QN];
        switch (c->t) {
        case Q_KEY: fl_seq_key(c->id, c->v, ms); break;
        case Q_BTN: fl_seq_button(c->id, c->v, ms); break;
        case Q_TURN: fl_seq_turn(c->id, c->v); break;
        case Q_TAPE: tape_cmd(c->id); break;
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
static void eng32(void)                  /* 32 frames more from the engine */
{
    int i;
    if (bn + 32 > RN)
        bn = RN - 32;                    /* (never: what is used is let go after every block) */
    drain();
    fl_seq_render(elr, 32, 1.0f, eng_ms);
    efr += 32;
    __atomic_store_n(&eng_ms, (uint32_t)(efr * 1000u / ESR), __ATOMIC_RELEASE);
    for (i = 0; i < 32; i++) {
        bl[bn + i] = (float)elr[2 * i] * (1.0f / 8388608.0f);
        br[bn + i] = (float)elr[2 * i + 1] * (1.0f / 8388608.0f);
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
static volatile int ev_play;             /* the host's play and tempo as events (VIBE_EV_TRANSPORT: a host that gives no */
static volatile float ev_bpm;            /*  place, vibe_transport().has 0) */
void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
    int n, d;
    float mon = TP.mon * TP.mon;
    {                                    /* a DAW or a MIDI clock leads: its tempo, start and stop, bar lines. Its place is
                                            this block's first frame; the player's next step plays the engine's frames
                                            already made later (and the resampler's middle, 7.5 frames, earlier) */
        const vibe_transport_info *tp = vibe_transport();
        if (tp && tp->has) {
            double ahead = ((double)bn - bpos + (pass ? 0.0 : 7.5)) / ESR, q = tp->beat + ahead * (double)tp->bpm / 60.0;
            double bar = tp->sig_den > 0 ? (double)tp->sig_num * 4.0 / (double)tp->sig_den : 4.0, in, t;
            in = q - (tp->bar_start <= q ? tp->bar_start : 0.0);
            t = in * FL_PPQ;
            t -= (double)(long long)(t / (bar * FL_PPQ)) * bar * FL_PPQ;     /* (a bar line passed since) */
            if (t < 0.0)
                t += bar * FL_PPQ;
            fl_seq_follow(tp->playing, tp->bpm, (int32_t)t, (int32_t)(bar * FL_PPQ + 0.5));
        } else
            fl_seq_follow(ev_play, ev_bpm, -1, 0);
    }
    tape_input(in, frames);
    for (n = 0; n < frames; n++) {
        int i = (int)bpos;
        float l, r;
        if (pass) {
            while (i >= bn)
                eng32();
            l = bl[i];
            r = br[i];
        } else {
            const float *k, *xl, *xr;
            int m;
            while (i + 16 >= bn)
                eng32();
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
            l += in[n] * mon;
            r += in[n] * mon;
        }
        out_l[n] = lim(l);
        out_r[n] = lim(r);
        bpos += bstep;
    }
    d = (int)bpos - (pass ? 0 : 15);     /* what no output needs any more */
    if (d > 0) {
        for (n = 0; n + d < bn; n++) {
            bl[n] = bl[n + d];
            br[n] = br[n + d];
        }
        bn -= d;
        bpos -= d;
    }
}

/* ================================================================== the song (control flow) === */
static uint8_t song[FL_SONG_MAX];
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
    c = crc(song, n);
    if (!now && c == sv_sum)
        return;
    if (vibe_store_write("song.fl", song, n) == 0) {
        if (!now && sv_sum)
            put(Q_SAY, FL_MSG_SAVED, 0);
        sv_sum = c;
    }
}

/* =============================================================== the controls (control flow) === */
static int shift, help, ui_part, k6_down;
static int WK[FL_NFXKEY];                /* effect key 0..15: the FM-1 key it is */
static float acc[VE_COUNT];
static uint8_t pad_on[16], fkind[6], key_on[VIBE_KEYS];
static uint32_t midi_held;
static int touch_pad = -1, touch_col = -1, touch_y;
static void btn(int b, int d) { put(Q_BTN, b, d); }
static void tap(int b) { btn(b, 1); btn(b, 0); }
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
static void k3(int d)                    /* the TAPE: tap = rec / close / layer on, off; held 1 s = wipe; SHIFT = mute */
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
    put(Q_TAPE, TAPE_TAP, 0);
}

static int fl_key(int k)                 /* a VIBE FM key (C to C) as an FM-1 key (F3 to G5): its lowest C is C4 */
{
    int i = k + 7;
    return i < FL_NKEY ? i : i - 12;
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
    if (d) {                             /* an effect key, without holding FX: FX down, the key, FX up (the effect
                                            stays while the key is down) */
        btn(FL_B_FX, 1);
        put(Q_KEY, WK[p - 4], 1);
        btn(FL_B_FX, 0);
    } else
        put(Q_KEY, WK[p - 4], 0);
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
        if (k6_down) {                   /* K6 held: F1-F3 in turn are a chain (SEQ is already down) */
            btn(FL_B_SEL + k, d);
            return;
        }
        if (d) {
            btn(FL_B_SEQ, 1);
            btn(FL_B_SEL + k, 1);
        } else {
            btn(FL_B_SEL + k, 0);
            btn(FL_B_SEQ, 0);
        }
        return;
    }
    if (k == 4 && d)                     /* MUTE: the chosen part's button again */
        tap(FL_B_SEL + ui_part);
    if (k == 5 && d)
        help = !help;
}

/* the screen's places (the same numbers draw and touch) */
#define PIC_X 0
#define PADS_X 240
#define PADS_Y 38
#define TILE_W 60
#define TILE_H 40
#define KEYS_Y 200
#define VAL_Y 242
static int pad_at(int x, int y)
{
    if (x >= PADS_X && y >= PADS_Y && y < PADS_Y + 4 * TILE_H)
        return (y - PADS_Y) / TILE_H * 4 + (x - PADS_X) / TILE_W;
    if (x < 240 && y >= 22 && y < 122)   /* a creature on the picture: its part */
        return x / 60;
    return -1;
}

void vibe_on_event(const vibe_event *e)
{
    int id, r = vf_event(e, &id);
    if (r != VF_NO)
        return;
    sv_touched = eng_ms;
    sv_checked = 0;
    switch (e->type) {
    case VIBE_EV_KEY:
        if (e->id < VIBE_KEYS && key_on[e->id] != (e->down != 0)) {
            key_on[e->id] = (uint8_t)(e->down != 0);
            put(Q_KEY, fl_key(e->id), e->down);
        }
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
        if (k >= VE_COUNT)
            break;
        acc[k] += e->value;
        c = (int)acc[k];
        if (!c)
            break;
        acc[k] -= (float)c;
        if (k3_down && k <= VE_3) {      /* K3 held: the TAPE's level, what comes in heard, the input's kind */
            k3_turned = 1;
            if (k == VE_1) TP.level = vd_clamp(TP.level + (float)c / 32.0f, 0.0f, 1.0f);
            else if (k == VE_2) TP.mon = vd_clamp(TP.mon + (float)c / 32.0f, 0.0f, 1.0f);
            else {
                TP.kind = ((TP.kind + c) % 3 + 3) % 3;
                input_on();
            }
        } else if (k <= VE_4)
            put(Q_TURN, FL_E_K1 + k, c);
        else if (k == VE_B)
            put(Q_TURN, FL_E_PRESET, c);
        else if (k == VE_DATA)
            put(Q_TURN, FL_E_ALGO, c);
        else if (shift || FL.setup || FL.fx_focus || FL.style_page)  /* A: the tempo with SHIFT, the setup's row,
                                                                       * another effect, another style */
            put(Q_TURN, FL_E_SELECT, c);
        else
            part_step(c);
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
        case VB_PLAY: btn(FL_B_PLAY, e->down); break;
        case VB_STOP: if (e->down && FL.run) tap(FL_B_PLAY); break;
        case VB_REC: btn(FL_B_REC, e->down); break;
        case VB_OCT_DOWN: btn(FL_B_OCTDN, e->down); break;
        case VB_OCT_UP: btn(FL_B_OCTUP, e->down); break;
        case VB_K1: btn(FL_B_SAVE, e->down); break;
        case VB_K2: btn(FL_B_GLO, e->down); break;
        case VB_K3: k3(e->down); break;
        case VB_K4: btn(FL_B_ARP, e->down); break;
        case VB_K5: btn(FL_B_FX, e->down); break;
        case VB_K6:
            k6_down = e->down != 0;
            btn(FL_B_SEQ, e->down);
            break;
        default:
            if (e->id >= VB_F1 && e->id <= VB_F6)
                fkey(e->id - VB_F1, e->down);
            break;
        }
        break;
    case VIBE_EV_PEDAL:                  /* the switch is REC: tap to loop, hold to take the last layer back */
        if (e->id == VIBE_PEDAL_SWITCH)
            btn(FL_B_REC, e->down);
        break;
    case VIBE_EV_TOUCH: {
        int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
        if (help) {
            if (e->id == VIBE_TOUCH_DOWN) help = 0;
            break;
        }
        if (e->id == VIBE_TOUCH_DOWN) {
            if (y >= VAL_Y && y < 282) { /* a value: drag up or down */
                touch_col = x < 10 ? 0 : (x - 10) / 115 > 3 ? 3 : (x - 10) / 115;
                touch_y = y;
            } else {
                touch_pad = pad_at(x, y);
                pad(touch_pad, 1);
            }
        } else if (e->id == VIBE_TOUCH_MOVE && touch_col >= 0) {
            int c = (touch_y - y) / 4;
            if (c) {
                put(Q_TURN, FL_E_K1 + touch_col, c);
                touch_y -= c * 4;
            }
        } else if (e->id == VIBE_TOUCH_UP) {
            pad(touch_pad, 0);
            touch_pad = touch_col = -1;
        }
        break;
    }
    case VIBE_EV_STAGE: {                /* the stage: the picture three times as large; a creature is its pad */
        int x = VIBE_STAGE_X(e) / 3, y = VIBE_STAGE_Y(e) / 3;
        if (e->id == VIBE_STAGE_DOWN && x < 240) {
            touch_pad = pad_at(x, y);
            pad(touch_pad, 1);
        } else if (e->id == VIBE_STAGE_DOWN && x >= 240) {   /* the stage's own pad map, right of the picture */
            int sx = VIBE_STAGE_X(e) - 744, sy = VIBE_STAGE_Y(e) - 100;
            if (sx >= 0 && sy >= 0 && sx < 4 * 112 && sy < 4 * 112) {
                touch_pad = sy / 112 * 4 + sx / 112;
                pad(touch_pad, 1);
            }
        } else if (e->id == VIBE_STAGE_UP) {
            pad(touch_pad, 0);
            touch_pad = -1;
        }
        break;
    }
    case VIBE_EV_SAVE:
        song_store(1);
        break;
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
    }
    if (n > 0)
        sv_sum = crc(song, n);
    fl_view_init();
    ui_part = FL.part;
    vf_mode(VF_ON_HOLD);                 /* DATA is the progression: ENTER held is FOCUS */
    vibe_stage(stage_fb, STW, STH, 0x0B1020u, 0);
    for (k = 0; k < 6; k++)
        vibe_label(VB_K1 + k, (const char *const[]){"KEEP", "SETUP", "TAPE", "STYLE", "FX", "SEQ"}[k]);
}

/* ======================================================================= the picture (control flow) === */
static const char *const HELP[] = {      /* (the SDK's overview shows 22 rows, the second column about eighteen
                                            letters: keep to both, or rows are dropped and words cut) */
    "KEYS", "play the part",
    "PADS 1-4", "part; held: wipe",
    "PADS 5-16", "effects; +A: swap",
    "PAD + ENC 1-4", "its values; 4: lock",
    "ENC 1-4", "the part's values",
    "A / B", "the part / its sound",
    "SHIFT + A", "the tempo",
    "DATA", "chord progression",
    "REC", "loop; held: undo",
    "F1 F2 F3", "sections A B C",
    "F4 / F5", "a fill / mute",
    "SHIFT + F1-F4", "the four parts",
    "K1 KEEP", "loop; held: edit",
    "K2 SETUP", "again: DICE, SPACE",
    "K3 TAPE: IN 1", "held: wipe",
    "K3 + ENC 1-3", "level, hear, input",
    "K4 STYLE", "next; held: page",
    "K4 HELD + B / K1", "rows / keep arp",
    "K5 FX HELD", "16 effects on keys",
    "K6 SEQ", "tap: other section",
    "K6 HELD + F1-F3", "a chain, in turn",
    "RETURN", "free; 2 s: new song",
};
static void lights(void)
{
    int p, a = 0;
    uint32_t held = FL.fx_held | FL.fx_latch;
    for (p = 0; p < 16; p++) {
        if (p < 4) {
            float lv = FL.tr[p].mute ? 0.06f : p == FL.part ? 1.0f : fl_seq_stage(p) ? 0.4f : 0.15f;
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
    vibe_led_button(VB_PLAY, FL.led_play & FL_LED_RED ? 0xFF3040u : 0x40FF70u, FL.run ? 1.0f : 0.1f);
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
            int on = p == FL.part, mute = FL.tr[p].mute;
            vg_round(x + 1, y + 1, w - 2, h - 2, 5, on ? c : vg_mix(C_BG2, c, mute ? 0.12f : 0.3f));
            if (FL.tr[p].rec)
                vg_frame(x + 1, y + 1, w - 2, h - 2, 2, C_RED);
            vg_text(PART[p], x + w / 2, y + h / 2 - vg_font_height(big ? VG_BIG : VG_BOLD) / 2 - (big ? 8 : 0), big ? VG_BIG : VG_BOLD, on ? C_INK : mute ? C_DIM : C_TEXT, VG_CENTER);
            if (big)
                vg_text(mute ? "MUTED" : fl_seq_stage(p) ? "LOOP" : "EGG", x + w / 2, y + h / 2 + 16, VG_SMALL, on ? C_INK : C_DIM, VG_CENTER);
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
                val = fl_row_word(row, c, FL.arow[part == FL_CHORDS][row == FL_ROW_ECHO][c], b);
                if (!val)                /* (an amount: a bar) */
                    v = (float)FL.arow[part == FL_CHORDS][row == FL_ROW_ECHO][c] / (float)(fl_row_n(row, c) - 1);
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

/* the TAPE in the corner: what it does now, where it is in its loop, what comes in */
static void draw_tape(int x, int y, int w, int h)
{
    static const char *const ST[6] = {"EMPTY", "ARMED", "REC", "CLOSING", "PLAY", "LAYER"};
    int st = TP.state, blink = (int)(FL.now_ms >> 7 & 1u);
    uint32_t col = st == TAPE_REC || st == TAPE_CLOSING || (st == TAPE_ARMED && blink) ? C_RED : st == TAPE_DUB ? 0xFF8A3Du : st == TAPE_PLAY ? C_GREEN : C_DIM;
    vg_round(x, y, w, h, 5, C_BG2);
    vg_text("TAPE", x + 6, y + 2, VG_SMALL, C_DIM, VG_LEFT);
    vg_text(TP.mute && st >= TAPE_PLAY ? "MUTED" : ST[st], x + w - 5, y + 2, VG_SMALL, col, VG_RIGHT);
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
    if (q_empty())
        ui_part = FL.part;
    if (k3_down && !k3_fired && !k3_turned && ms - k3_t0 >= 1000u) {
        k3_fired = 1;                    /* K3 held a second: the TAPE wiped */
        put(Q_TAPE, TAPE_WIPE, 0);
    }
    {                                    /* from a sound heard to the same sound back in: the host's, or twice LATENCY */
        int lo = vibe_latency_out(), li = vibe_latency_in();
        TP.lrt = lo > 0 && li > 0 ? lo + li : (int)((float)FL.lat_ms * 2.0f * host_sr / 1000.0f) + (lo > 0 ? lo : 0);
    }
    fl_view_tick(ms);
    for (b = 0; b < FL_NBAND; b++)
        if (fl_view_dirty(b))
            fl_view_draw(b, pic + FL_BANDS[b].y * FL_VIEW_W);
    vibe_link_screen(pic);               /* an FM-1 under VIBE FM Link shows FMLOOP as on its own screen */
    vibe_link_page(PART[FL.part]);
    lights();
    if (!FL.run && !FL.keys_down && !sv_checked && ms - sv_touched > 4000u) {
        sv_checked = 1;                  /* stopped and untouched for four seconds: the song is kept */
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
    /* right: the chosen part and its sound, big; the pad map; the keys that fit the chord */
    vg_text(PART[FL.part], PADS_X + 6, 4, VG_BOLD, rgb(PARTCOL[FL.part]), VG_LEFT);
    vg_text(fl_eng_patch_name(FL.part, fl_eng_patch_now(FL.part)), PADS_X + 6, 15, VG_BIG, C_TEXT, VG_LEFT);
    draw_tape(392, 3, 84, 31);
    draw_pads(PADS_X, PADS_Y, TILE_W, TILE_H, 0);
    draw_keys(PADS_X, KEYS_Y, 240, 38);
    vf_begin();
    draw_values();
    for (b = 0; b < 4; b++)
        vf_encoder(VE_1 + b, 12 + b * 115, VAL_Y, 111, 38);
    draw_fkeys();
    vf_end(C_GOLD);
}

void vibe_on_stage(uint16_t *fbs, int w, int h)
{
    (void)w, (void)h;
    vg_clear(C_BG);
    blit_pic(fbs, STW, 0, 0, 3);
    vg_text("FMLOOP", 744, 8, VG_BIG | VG_X2, C_GOLD, VG_LEFT);
    draw_pads(744, 100, 112, 112, 1);
    draw_keys(744, 560, 448, 120);
}
