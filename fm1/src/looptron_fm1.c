/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOPTRON, FM-1 edition: the chiptune loop station as a firmware of its own for the M-VAVE FM-1.
 * Copyright (C) 2026 Evan (ewlusky)
 *
 * Built on Dinghy (github.com/zvenson/dinghy, GPL-3.0-only, by zvenson and the firmwares it comes from): this file
 * takes the place of Dinghy's firmware/src/dinghy.c. Everything below it is Dinghy's, unchanged: the updater and the
 * USB rescue, MIDI over USB and the TRS jack, USB audio, the keys, the screen, the flash. fm1/build.sh puts the two
 * together. The chip voice: lt_voice.h. The loop station: lt_loop.h. The punch-in effects: lt_fx.h. The tables are
 * made by fm1/tools/gen_data.py. No samples: every sound is made by the voice.
 *
 * The panel
 *   keys           play the sound of the selected track (27 keys; OCT- OCT+ move them by octaves)
 *   SEL ENV LFO EDIT   the four tracks. A tap selects one (the keys play its sound); a tap on the selected one mutes
 *                  it, another brings it back
 *   REC            on an empty track: READY, and the take starts with your first note. REC again ends it: the first
 *                  loop is as long as you played it, the others are rounded to 1/4, 1/2, 1, 2, 3, 4, 6 or 8 times it
 *                  (a take stopped early records on until that length is full). On a loop: overdub on, off.
 *                  REC held: undo, again: redo. SAVE + REC: the track is empty again
 *   PLAY           every loop from the top / stop
 *   FX held        the keys are the punch-in effects. Black keys: LOOP 1/4 1/8 1/16 1/32, TRIPLET, BUZZ, REVERSE,
 *                  SCRATCH, TAPE STOP, HALF, DOUBLE. White keys 1-5: GATE, LOW-PASS, HI-PASS, CRUSH, ECHO (OCT- and
 *                  OCT+ are the two sweeps as well). A short press latches an effect (press it again to let it go),
 *                  a long one is on while held. FX tapped: the FX page; tapped again there: all latches off
 *   SELECT         the tempo of all the loops (they keep their pitch)
 *   PRESETS        the sound of the selected track (12)          ALGORITHM   the song (8)
 *   HOME           the LOOP page: KNOB 1-4 are the levels of the four tracks. HOME held: the song comes back as kept
 *   SEQ            the SOUND page (wave, glide, sweep, echo), again: ENV (attack, decay, sustain, release)
 *   ARP            the ARP page (arpeggio, its speed, the octave of the keys), again: VIBRATO (delay, depth, rate)
 *   GLO            SETUP
 *   SAVE held      keeps the song: the four loops, their sounds, the tempo (it goes to flash when the loops stand
 *                  and nothing sounds). It is there again at the next power-on
 *   MIDI in        notes play the selected track's sound, with velocity, pitch bend, the mod wheel (vibrato) and
 *                  the sustain pedal; CC 20..34 the knobs of the four sound pages in order, CC 40..43 the levels;
 *                  program change 1..12 the sound
 *
 * The chip's rules (Dinghy docs/RULES.md): integers only, no 64-bit division. */
#include <stdint.h>
static void app_idle(void);
#define APP_NAME "LOOPTRON"
#define STORE_MAGIC 0x314F4F4Cu                  /* "LOO1": never another firmware's settings or songs */
#define LCD_IDLE app_idle
#define LCD_MIRROR 1
#include "platform.c"
#include "lt_data.h"
#include "lt_voice.h"
#include "lt_fx.h"
#include "lt_loop.h"

/* ---- MIDI in (kit_midi.h): the hooks are further down */
static void ui_midi_note(uint32_t on, uint32_t note, uint32_t vel);
static void ui_midi_cc(uint32_t n, uint32_t v);
static void ui_midi_prog(uint32_t n);
static void ui_midi_panic(void);
static void ui_backup_stop(void);
#define MIDI_NOTE(on, note, vel) ui_midi_note(on, note, vel)
#define MIDI_CC(n, v) ui_midi_cc(n, v)
#define MIDI_PROGRAM(n) ui_midi_prog(n)
#define MIDI_PANIC() ui_midi_panic()
#include "kit_midi.h"
#include "kit_mirror.h"                          /* FM-1 Mirror: the screen on a computer */
#define BACKUP_TAG0 'L'
#define BACKUP_TAG1 'T'
#define BACKUP_STOP() ui_backup_stop()
#include "kit_backup.h"                          /* the backup page: songs and settings to a file and back */

/* ---- the sound (the audio interrupt) */
static volatile uint32_t lt_ready;               /* the main loop has set everything up */
static void app_audio(int32_t *out, uint32_t n)
{
    if (!lt_ready) return;
    lt_pt[LT_LIVE].bend = bend_q12();
    lt_pt[LT_LIVE].mod = (int32_t)(midi_mod & 127u);
    lt_block(out, n);
}

/* ---- the sounds */
#define LT_NPRESET 12u
static const char *const PRESET_NAME[LT_NPRESET] = {"HERO LEAD", "PULSE LEAD", "THIN LEAD", "TRI BASS", "PULSE BASS",
    "CHORD ARP", "OCTAVE ARP", "WAVE PAD", "WAVE BELL", "PEW ZAP", "NOISE FX", "CHIP DRUMS"};
/* wave, glide, sweep, echo; attack, decay, sustain, release; arp, its speed, octave (2 = as the keys are), -;
 * vibrato delay, depth, rate (tenths of a hertz) */
static const uint8_t PRESET[LT_NPRESET][15] = {
    {W_P25, 5, 0, 25,    0, 40, 70, 8,    ARP_OFF, 2, 2, 0,   25, 45, 65},
    {W_P50, 3, 0, 15,    0, 30, 80, 10,   ARP_OFF, 2, 2, 0,   35, 30, 55},
    {W_P12, 8, 0, 30,    0, 50, 60, 10,   ARP_OFF, 2, 2, 0,   20, 50, 70},
    {W_TRI, 2, 0, 0,     0, 30, 90, 4,    ARP_OFF, 2, 1, 0,   0, 0, 60},
    {W_P50, 0, 0, 0,     0, 15, 35, 3,    ARP_OFF, 2, 1, 0,   0, 0, 60},
    {W_P25, 0, 0, 20,    0, 25, 60, 10,   ARP_HELD, 2, 2, 0,  30, 15, 60},
    {W_P12, 0, 0, 20,    0, 30, 50, 8,    ARP_OCT, 1, 2, 0,   0, 0, 60},
    {W_WAVEA, 0, 0, 35,  25, 60, 70, 60,  ARP_OFF, 2, 2, 0,   50, 20, 50},
    {W_WAVEB, 0, 0, 30,  0, 80, 0, 50,    ARP_OFF, 2, 2, 0,   30, 15, 50},
    {W_P50, 0, 24, 0,    0, 18, 0, 5,     ARP_OFF, 2, 2, 0,   0, 0, 60},
    {W_NOISE, 0, 12, 20, 0, 35, 0, 10,    ARP_OFF, 2, 2, 0,   0, 0, 60},
    {W_DRUMS, 0, 0, 0,   0, 30, 0, 10,    ARP_OFF, 2, 2, 0,   0, 0, 60},
};
static const char *const WAVE_NAME[W_COUNT] = {"PULSE12", "PULSE25", "PULSE50", "TRI", "NOISE", "METAL", "WAVE A", "WAVE B", "DRUMS"};
static const char *const ARP_NAME[ARP_COUNT] = {"OFF", "HELD", "MAJOR", "MINOR", "OCTAVE", "FIFTH"};
static const char *const FX_NAME[FX_COUNT] = {"LOOP 1/4", "LOOP 1/8", "LOOP 1/16", "LOOP 1/32", "TRIPLET", "BUZZ",
    "REVERSE", "SCRATCH", "TAPE STOP", "HALF", "DOUBLE", "GATE", "LOW-PASS", "HI-PASS", "CRUSH", "ECHO"};

/* ---- the knobs: seven pages of four */
enum { PG_LOOP, PG_SOUND, PG_ENV, PG_ARP, PG_VIB, PG_FX, PG_SETUP, PG_N };
enum { K_NONE, K_PCT, K_WAVE, K_SEMI, K_ARP, K_SPD, K_OCT, K_HZ, K_ETIME, K_SWEEP, K_AFTER, K_FXON, K_CH, K_KOUT };
enum { G_FXECHO, G_FXTIME, G_FXRESO, G_FXSWEEP, G_AFTER, G_FXON, G_MIDICH, G_MIDIOUT, G_N };
typedef struct { const char *name; uint8_t min, max, kind; } ui_cell_t;
static const ui_cell_t CELL[PG_N][4] = {
    {{"TRK 1", 0, 100, K_PCT}, {"TRK 2", 0, 100, K_PCT}, {"TRK 3", 0, 100, K_PCT}, {"TRK 4", 0, 100, K_PCT}},
    {{"WAVE", 0, W_COUNT - 1, K_WAVE}, {"GLIDE", 0, 100, K_PCT}, {"SWEEP", 0, 48, K_SEMI}, {"ECHO", 0, 100, K_PCT}},
    {{"ATTACK", 0, 100, K_PCT}, {"DECAY", 0, 100, K_PCT}, {"SUSTAIN", 0, 100, K_PCT}, {"RELEASE", 0, 100, K_PCT}},
    {{"ARP", 0, ARP_COUNT - 1, K_ARP}, {"SPEED", 1, 8, K_SPD}, {"OCTAVE", 0, 4, K_OCT}, {"", 0, 0, K_NONE}},
    {{"DELAY", 0, 100, K_PCT}, {"DEPTH", 0, 100, K_PCT}, {"RATE", 10, 120, K_HZ}, {"", 0, 0, K_NONE}},
    {{"ECHO", 0, 100, K_PCT}, {"TIME", 0, 3, K_ETIME}, {"RESO", 0, 100, K_PCT}, {"SWEEP", 0, 3, K_SWEEP}},
    {{"AFTER", 0, 1, K_AFTER}, {"FX ON", 0, 1, K_FXON}, {"MIDI", 0, 16, K_CH}, {"OUT", 0, 1, K_KOUT}},
};
static const char *const PAGE_NAME[PG_N] = {"LOOP", "SOUND", "ENV", "ARP", "VIBRATO", "FX", "SETUP"};
static const char *const PAGE_HINT[PG_N] = {
    "REC: LOOP   HOLD REC: UNDO", "PRESETS: THE 12 SOUNDS", "THE SHAPE OF A NOTE", "HOLD KEYS: AN ARPEGGIO",
    "A VIBRATO THAT COMES LATE", "HOLD FX: KEYS = EFFECTS", "SAVE HELD = KEEP THE SONG"};

static uint8_t gv[G_N] = {60, 2, 45, 1, 0, 0, 0, 0};   /* the FX page and SETUP (the instrument's own, not a song's) */
static uint32_t ui_page, ui_sel, ui_song, ui_song_has, ui_edited;
static uint32_t ui_snd_edit;                     /* bit = track: its sound was changed since the preset was loaded */
static uint32_t ui_btn;                          /* buttons held (kept from the edges) */
static uint32_t ui_touch = 255, ui_touch_t;      /* the knob turned last: its value is shown bright for a moment */
static char ui_toast_s[36];
static uint32_t ui_toast_t, ui_toast_gen, ui_toast_on, ui_toast_len;
static uint32_t ui_redraw = 1, ui_force;
static uint8_t ui_role[27];                      /* a key: 0..15 the white key's number, 16 + n the n-th black key */
static uint32_t ui_non[4];                       /* notes that are on (bit = note), from the keys and from MIDI */
static uint32_t ui_set_dirty, ui_set_t, ui_store, ui_store_slot;

/* ---- text */
static char *ui_put(char *p, const char *a) { while (*a) *p++ = *a++; *p = 0; return p; }
static char *ui_put_u(char *p, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}
static void ui_toast(const char *a)              /* a line at the bottom, for a moment */
{
    uint32_t i = 0;
    while (a[i] && i + 1u < sizeof ui_toast_s) { ui_toast_s[i] = a[i]; i++; }
    ui_toast_s[i] = 0;
    ui_toast_t = fm1_ms; ui_toast_on = 1; ui_toast_len = 1800; ui_toast_gen++;
}
static void ui_toast_n(const char *a, uint32_t n, const char *b)
{
    char s[48], *p = ui_put(s, a);
    p = ui_put_u(p, n);
    ui_put(p, b);
    ui_toast(s);
}

/* ---- the knobs */
static void ui_push(void)                        /* the FX page and SETUP, as the interrupt wants them */
{
    ltp[LP_ECHO_FB] = (int32_t)gv[G_FXECHO] * 301; ltp[LP_ECHO_TIME] = gv[G_FXTIME];
    ltp[LP_FX_RESO] = gv[G_FXRESO]; ltp[LP_FX_SWEEP] = gv[G_FXSWEEP];
    lt_after_dub = gv[G_AFTER]; lt_fx_all = gv[G_FXON];
    midi_ch = gv[G_MIDICH];
}

static uint32_t ui_get(uint32_t pg, uint32_t i)
{
    if (pg == PG_LOOP) return lt_level[i & 3u];
    if (pg <= PG_VIB) return lt_snd[ui_sel & 3u][(pg - PG_SOUND) * 4u + (i & 3u)];
    return gv[(pg - PG_FX) * 4u + (i & 3u)];
}

static void ui_set(uint32_t pg, uint32_t i, uint32_t v)   /* a knob gets a value */
{
    const ui_cell_t *c;
    if (pg >= PG_N || i > 3u) return;
    c = &CELL[pg][i];
    if (c->kind == K_NONE) return;
    if (v < c->min) v = c->min;
    if (v > c->max) v = c->max;
    if (pg == PG_LOOP) { lt_level[i] = (uint8_t)v; ui_edited = 1; }
    else if (pg <= PG_VIB) {
        lt_snd[ui_sel & 3u][(pg - PG_SOUND) * 4u + i] = (uint8_t)v;
        if (!(pg == PG_ARP && i == 2u)) ui_snd_edit |= 1u << (ui_sel & 3u);
        ui_edited = 1;
    } else {
        gv[(pg - PG_FX) * 4u + i] = (uint8_t)v;
        ui_set_dirty = 1; ui_set_t = fm1_ms;
        ui_push();
    }
    ui_touch = pg * 4u + i; ui_touch_t = fm1_ms;
}

static void ui_value(char *s, uint32_t pg, uint32_t i)   /* what a knob shows (up to 7 characters) */
{
    static const char *const ETM[4] = {"1/16", "1/8", "3/16", "1/4"};
    static const char *const SWP[4] = {"1/2 BAR", "1 BAR", "2 BARS", "4 BARS"};
    uint32_t v = ui_get(pg, i);
    char *q;
    s[0] = 0;
    switch (CELL[pg][i].kind) {
    case K_PCT: ui_put_u(s, v); break;
    case K_WAVE: ui_put(s, WAVE_NAME[v % W_COUNT]); break;
    case K_SEMI: if (v) { q = ui_put(s, "+"); ui_put_u(q, v); } else ui_put(s, "OFF"); break;
    case K_ARP: ui_put(s, ARP_NAME[v % ARP_COUNT]); break;
    case K_SPD: q = ui_put(s, "1/"); ui_put_u(q, v ? v : 1u); break;
    case K_OCT: if (v == 2u) ui_put(s, "0"); else { q = ui_put(s, v > 2u ? "+" : "-"); ui_put_u(q, v > 2u ? v - 2u : 2u - v); } break;
    case K_HZ: q = ui_put_u(s, v / 10u); *q++ = '.'; *q++ = (char)('0' + v % 10u); ui_put(q, " HZ"); break;
    case K_ETIME: ui_put(s, ETM[v & 3u]); break;
    case K_SWEEP: ui_put(s, SWP[v & 3u]); break;
    case K_AFTER: ui_put(s, v ? "DUB" : "PLAY"); break;
    case K_FXON: ui_put(s, v ? "ALL" : "LOOPS"); break;
    case K_CH: if (v) { q = ui_put(s, "CH "); ui_put_u(q, v); } else ui_put(s, "OMNI"); break;
    case K_KOUT: ui_put(s, v ? "KEYS" : "OFF"); break;
    default: break;
    }
}

static void ui_preset(uint32_t k, uint32_t n)    /* track k gets sound n */
{
    uint32_t i;
    k &= 3u; n %= LT_NPRESET;
    for (i = 0; i < 15u; i++) lt_snd[k][i] = PRESET[n][i];
    lt_snd[k][SN_PRESET] = (uint8_t)n;
    ui_snd_edit &= ~(1u << k);
    ui_edited = 1;
}

/* ---- the tempo */
static uint32_t ui_base10(void)                  /* the tempo the loops were played at, x10 (0: no loop yet) */
{
    uint32_t m = lt_st_M, b = lt_st_beats;
    return m && b ? 26460000u * b / m : 0u;
}
static uint32_t ui_bpm10(void) { return ui_base10() * lt_rate / 4096u; }

/* ---- a song: the four loops with their sounds, in one slot of the flash */
static void ui_song_keep(void)                   /* SAVE held: the song is as things stand now */
{
    lt_song_t *s = &lt_save;
    uint32_t k, i;
    fm1_irq_off();                               /* (the interrupt owns the loops: it waits for these 16 KB) */
    s->ver = LT_SONG_VER; s->sel = (uint8_t)ui_sel; s->pad_[0] = s->pad_[1] = 0;
    for (k = 0; k < 4u; k++) {
        const lt_track *t = &lt_tk[k];
        const uint32_t *e = lt_ev(k);
        uint32_t n = 0;
        for (i = 0; i < SN_N; i++) s->snd[k][i] = lt_snd[k][i];
        s->level[k] = lt_level[k];
        s->len[k] = 0; s->n[k] = 0; s->ofs[k] = 0; s->layer[k] = 0; s->mute[k] = 0;
        if (t->state >= TS_PLAY && t->len) {
            uint32_t lenq = t->len << 8;
            n = t->n > LT_NEV ? LT_NEV : t->n;
            s->len[k] = t->len; s->n[k] = n; s->layer[k] = t->layer; s->mute[k] = (uint8_t)(t->mute & 1u);
            s->ofs[k] = (t->pos % lenq + lenq - lt_mpos % lenq) % lenq;
        }
        for (i = 0; i < LT_NEV; i++) s->ev[k][i] = i < n ? e[i] : 0u;
    }
    s->M = lt_M; s->rate = lt_rate;
    fm1_irq_on();
    ui_store = 1; ui_store_slot = ui_song & 7u;
    ui_edited = 0;
    ui_toast_n("SONG ", ui_song + 1u, lt_st_run ? " KEPT - STOP TO STORE" : " KEPT");
}

static int ui_song_load(uint32_t slot, uint32_t quiet)   /* HOME held, power-on: the song as it was kept */
{
    const lt_song_t *s = &lt_save;
    uint32_t k, i;
    slot &= 7u;
    if (ui_store) { if (!quiet) ui_toast("A SONG WAITS: PRESS STOP"); return -1; }
    if (slot_load(slot, &lt_save, sizeof lt_save) || s->ver != LT_SONG_VER) {
        if (!quiet) ui_toast_n("SONG ", slot + 1u, " IS EMPTY");
        return -1;
    }
    for (k = 0; k < 4u; k++) {
        for (i = 0; i < SN_N; i++) lt_snd[k][i] = s->snd[k][i];
        for (i = 0; i < 15u; i++) {              /* (nothing out of its range, whatever the flash says) */
            const ui_cell_t *c = &CELL[PG_SOUND + i / 4u][i & 3u];
            if (c->kind != K_NONE && (lt_snd[k][i] < c->min || lt_snd[k][i] > c->max)) lt_snd[k][i] = PRESET[0][i];
        }
        if (lt_snd[k][SN_PRESET] >= LT_NPRESET) lt_snd[k][SN_PRESET] = 0;
        lt_level[k] = s->level[k] > 100u ? 100u : s->level[k];
    }
    lt_rate = s->rate < 2048u ? 2048u : s->rate > 8192u ? 8192u : s->rate;
    ui_sel = s->sel & 3u;
    ui_snd_edit = 0; ui_edited = 0;
    lt_send(LC_LOAD, 0, 0);
    if (!quiet) ui_toast_n("SONG ", slot + 1u, " LOADED");
    return 0;
}

#define SET_VER 1u
static struct { uint8_t ver, song, g[G_N], pad_[2]; } ui_cfg;

static void ui_store_poll(void)                  /* each pass: to flash what waits for it, when nothing can hear it */
{
    if (lt_st_run || lt_st_quiet < 60u) return;  /* (an erase stalls the sound: stopped, and silent for 0.35 s) */
    if (ui_store) {
        ui_store = 0;
        if (slot_save(ui_store_slot, &lt_save, sizeof lt_save)) ui_toast("COULD NOT STORE THE SONG");
        else { ui_song_has |= 1u << ui_store_slot; ui_toast_n("SONG ", ui_store_slot + 1u, " STORED"); }
        return;
    }
    if (ui_set_dirty && fm1_ms - ui_set_t > 2000u) {
        uint32_t i;
        ui_cfg.ver = SET_VER; ui_cfg.song = (uint8_t)ui_song;
        for (i = 0; i < G_N; i++) ui_cfg.g[i] = gv[i];
        settings_save(&ui_cfg, sizeof ui_cfg);
        ui_set_dirty = 0;
    }
}

static void ui_boot_load(void)                   /* power-on: the settings, which songs there are, the song used last */
{
    uint32_t i;
    if (!settings_load(&ui_cfg, sizeof ui_cfg) && ui_cfg.ver == SET_VER) {
        for (i = 0; i < G_N; i++) gv[i] = ui_cfg.g[i];
        for (i = 0; i < 8u; i++) {
            const ui_cell_t *c = &CELL[PG_FX + i / 4u][i & 3u];
            if (gv[i] < c->min || gv[i] > c->max) gv[i] = c->min;
        }
        ui_song = ui_cfg.song & 7u;
    }
    for (i = 0; i < 8u; i++)
        if (!slot_load(i, &lt_save, sizeof lt_save) && lt_save.ver == LT_SONG_VER) ui_song_has |= 1u << i;
    ui_push();
}

/* ---- the effects, as the panel holds them */
static uint32_t ufx_hold[2];                     /* held: by a key, by OCT- / OCT+ (bit = FX_...) */
static uint32_t ufx_latch, ufx_cand;             /* latched; pressed just now (a short press will latch) */
static uint32_t ufx_t[FX_COUNT], ufx_ord[FX_COUNT], ufx_count;

static uint32_t ufx_on(void) { return ufx_hold[0] | ufx_hold[1] | ufx_latch; }

static void ufx_down(uint32_t id, uint32_t who)
{
    uint32_t bit;
    if (id >= FX_COUNT) return;
    bit = 1u << id;
    if (ufx_latch & bit) { ufx_latch &= ~bit; return; }   /* latched: this press lets it go */
    ufx_hold[who] |= bit;
    ufx_t[id] = fm1_ms; ufx_ord[id] = ++ufx_count;
    ufx_cand |= bit;
}
static void ufx_up(uint32_t id, uint32_t who)
{
    uint32_t bit;
    if (id >= FX_COUNT) return;
    bit = 1u << id;
    if (!(ufx_hold[who] & bit)) return;
    ufx_hold[who] &= ~bit;
    if ((ufx_cand & bit) && fm1_ms - ufx_t[id] < 350u) ufx_latch |= bit;
    ufx_cand &= ~bit;
}
static void ufx_push(void)                       /* each pass: to the interrupt. Of the time effects the one pressed last leads */
{
    uint32_t on = ufx_on(), i, best = 0;
    int32_t src = -1;
    for (i = FX_LOOP4; i <= FX_DOUBLE; i++)
        if ((on >> i & 1u) && ufx_ord[i] >= best) { best = ufx_ord[i]; src = (int32_t)i; }
    fx_bits = on;
    fx_src = src;
}

/* ---- notes: from the keys and from MIDI, after the pedal (kit_midi.h) */
static void ui_midi_note(uint32_t on, uint32_t note, uint32_t vel)
{
    uint32_t bit, *w;
    if (note > 127u) return;
    bit = 1u << (note & 31u); w = &ui_non[note >> 5 & 3u];
    if (on) {
        if (*w & bit) lt_send(LC_NOTE_OFF, note, 0);   /* (struck again while it sounds: anew) */
        *w |= bit;
        lt_send(LC_NOTE_ON, note, vel ? vel : 1u);
    } else {
        if (!(*w & bit)) return;
        *w &= ~bit;
        lt_send(LC_NOTE_OFF, note, 0);
    }
}
static void ui_key_note(uint32_t on, uint32_t note)   /* a key of the panel */
{
    if (gv[G_MIDIOUT]) midi_send((on ? 0x90u : 0x80u) | midi_out_ch(), note, on ? 100u : 0u);
    mk_note(on, note, 100);
}
static void ui_midi_cc(uint32_t n, uint32_t v)   /* CC 20..34: the knobs of the sound pages in order; 40..43: the levels */
{
    const ui_cell_t *c;
    uint32_t pg, i;
    if (n >= 20u && n < 35u) { pg = PG_SOUND + (n - 20u) / 4u; i = (n - 20u) & 3u; }
    else if (n >= 40u && n < 44u) { pg = PG_LOOP; i = n - 40u; }
    else return;
    c = &CELL[pg][i];
    if (c->kind == K_NONE) return;
    ui_set(pg, i, c->min + ((v & 127u) * (uint32_t)(c->max - c->min) + 63u) / 127u);
}
static void ui_midi_prog(uint32_t n)
{
    ui_preset(ui_sel, n % LT_NPRESET);
    ui_toast(PRESET_NAME[n % LT_NPRESET]);
}
static void ui_midi_panic(void)
{
    ui_non[0] = ui_non[1] = ui_non[2] = ui_non[3] = 0;
    lt_send(LC_PANIC, 0, 0);
}
static void ui_backup_stop(void)                 /* a restore from the backup page begins: everything quiet */
{
    ui_midi_panic();
    ufx_hold[0] = ufx_hold[1] = ufx_latch = 0;
    lt_send(LC_STOP, 0, 0);
}

/* ---- the screen. Nine strips, each drawn again only when what it shows has changed, one a pass */
#define COL_DIM RGB(110, 110, 122)
#define COL_TEXT RGB(236, 236, 239)
#define COL_ACC RGB(255, 90, 31)
#define COL_TEAL RGB(46, 196, 182)
#define COL_YEL RGB(255, 210, 63)
#define COL_PINK RGB(255, 61, 127)
#define COL_VIO RGB(140, 124, 255)
#define COL_GRN RGB(79, 208, 107)
#define COL_SKY RGB(92, 200, 255)
#define COL_RED RGB(255, 64, 64)
#define COL_PANEL RGB(34, 34, 42)
#define COL_LINE RGB(60, 60, 72)
static const uint16_t TRK_COL[4] = {COL_ACC, COL_TEAL, COL_YEL, COL_PINK};
static const uint16_t PAGE_COL[PG_N] = {COL_GRN, COL_ACC, COL_ACC, COL_TEAL, COL_TEAL, COL_VIO, COL_SKY};
enum { RG_HEAD, RG_LANE, RG_FX = RG_LANE + 4, RG_PAGE, RG_CELLS, RG_MSG, RG_N };
static uint32_t ui_sig[RG_N], ui_lane_t[4];
#define ROLL_X 22
#define ROLL_W 172u

static uint32_t ui_mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

static void ui_draw_head(void)                   /* the track and its sound, the song, the tempo, the transport */
{
    char s[24], *p;
    uint32_t k = ui_sel & 3u, b = ui_bpm10();
    int32_t i, x;
    cv_begin(240, 18, C_BLACK);
    cv_rect(2, 1, 16, 16, TRK_COL[k]);
    s[0] = (char)('1' + k); s[1] = 0;
    cv_text(2 + (16 - text_w(&FONT_S, s)) / 2, 1, &FONT_S, s, C_BLACK);
    p = ui_put(s, PRESET_NAME[lt_snd[k][SN_PRESET] % LT_NPRESET]);
    if (ui_snd_edit >> k & 1u) ui_put(p, " *");
    cv_text(26, 1, &FONT_S, s, COL_TEXT);
    if (b) { p = ui_put_u(s, (b + 5u) / 10u); ui_put(p, " BPM"); } else ui_put(s, "--- BPM");
    x = 220 - text_w(&FONT_S, s);
    cv_text(x, 1, &FONT_S, s, lt_st_run ? COL_TEXT : COL_DIM);
    p = ui_put(s, "S"); p = ui_put_u(p, ui_song + 1u);
    if (ui_edited) ui_put(p, "*");
    cv_text(x - 10 - text_w(&FONT_S, s), 1, &FONT_S, s, COL_DIM);
    if (lt_st_run) { for (i = 0; i < 6; i++) cv_rect(227 + i, 3 + i, 1, 12 - 2 * i, COL_GRN); }
    else cv_rect(227, 4, 9, 9, COL_DIM);
    cv_blit(0, 0);
}

static uint8_t ui_onx[128];
static void ui_bar(uint32_t note, uint32_t lo, uint32_t span, uint32_t x0, uint32_t x1, uint16_t col)
{
    int32_t y = 2 + (int32_t)((lo + span - 1u - note) * 16u / span);
    if (x1 >= ROLL_W) x1 = ROLL_W - 1u;
    if (x0 >= ROLL_W) x0 = ROLL_W - 1u;
    if (x1 >= x0) cv_rect(ROLL_X + (int32_t)x0, y, (int32_t)(x1 - x0 < 2u ? 2u : x1 - x0), 2, col);
    else {                                       /* a note held over the end of the loop */
        cv_rect(ROLL_X + (int32_t)x0, y, (int32_t)(ROLL_W - x0), 2, col);
        cv_rect(ROLL_X, y, (int32_t)(x1 < 2u ? 2u : x1), 2, col);
    }
}

static void ui_draw_lane(uint32_t k)             /* a track: its number, its loop as a little piano roll, what it does */
{
    uint32_t st = lt_st_state[k], len = lt_st_len[k], pos = lt_st_pos[k], mute = lt_st_mute[k], sel = k == (ui_sel & 3u);
    uint32_t n = lt_st_n[k], lu, i, lo = 127, hi = 0, span;
    const uint32_t *e = lt_evb[k][lt_tk[k].cur & 1u];
    uint16_t col = TRK_COL[k], ncol = mute ? COL_DIM : col;
    const char *lab = "EMPTY";
    uint16_t lcol = COL_LINE;
    char s[4];
    cv_begin(240, 22, C_BLACK);
    cv_rect(2, 2, 16, 18, sel ? col : COL_PANEL);
    s[0] = (char)('1' + k); s[1] = 0;
    cv_text(2 + (16 - text_w(&FONT_S, s)) / 2, 3, &FONT_S, s, sel ? C_BLACK : col);
    if (n > LT_NEV) n = LT_NEV;
    if (st >= TS_REC) {
        cv_rect(ROLL_X, 2, (int32_t)ROLL_W, 18, COL_PANEL);
        lu = st == TS_REC ? pos >> 10 : len >> 2;
        if (!lu) lu = 1u;
        for (i = 0; i < n; i++)
            if (e[i] >> 29) { uint32_t nt = e[i] >> 20 & 127u; if (nt < lo) lo = nt; if (nt > hi) hi = nt; }
        if (hi < lo) { lo = 60; hi = 60; }
        span = hi - lo + 1u;
        for (i = 0; i < 128u; i++) ui_onx[i] = 0;
        for (i = 0; i < n; i++) {
            uint32_t nt = e[i] >> 20 & 127u, t = lt_ev_t(e[i]), x = t >= lu ? ROLL_W - 1u : t * ROLL_W / lu;
            if (nt < lo || nt > hi) continue;
            if (e[i] >> 29) ui_onx[nt] = (uint8_t)(x + 1u);
            else { ui_bar(nt, lo, span, ui_onx[nt] ? ui_onx[nt] - 1u : 0u, x, ncol); ui_onx[nt] = 0; }
        }
        for (i = lo; i <= hi; i++) if (ui_onx[i]) ui_bar(i, lo, span, ui_onx[i] - 1u, ROLL_W - 1u, ncol);
        if (st == TS_REC && lt_st_target[k]) {   /* it records on to the round length: how far along */
            uint32_t tg = lt_st_target[k] >> 8, x = tg ? (pos >> 8) * ROLL_W / tg : 0u;
            cv_rect(ROLL_X, 19, (int32_t)(x > ROLL_W ? ROLL_W : x), 1, COL_RED);
        } else if (st >= TS_PLAY && len) {
            uint32_t x = (pos >> 8) * (ROLL_W - 1u) / len;
            cv_rect(ROLL_X + (int32_t)(x >= ROLL_W ? ROLL_W - 1u : x), 2, 1, 18, C_WHITE);
        }
    } else {
        cv_rect(ROLL_X, 2, (int32_t)ROLL_W, 1, COL_PANEL); cv_rect(ROLL_X, 19, (int32_t)ROLL_W, 1, COL_PANEL);
        if (st == TS_ARMED) cv_text(ROLL_X + 6, 3, &FONT_S, "PLAY TO START", COL_YEL);
    }
    switch (st) {
    case TS_ARMED: lab = "READY"; lcol = COL_YEL; break;
    case TS_REC: lab = lt_st_target[k] ? "CLOSE" : "REC"; lcol = COL_RED; break;
    case TS_PLAY: lab = mute ? "MUTE" : "PLAY"; lcol = mute ? COL_DIM : COL_GRN; break;
    case TS_DUB: lab = "DUB"; lcol = COL_RED; break;
    default: break;
    }
    cv_text(198, 3, &FONT_S, lab, lcol);
    cv_blit(0, 20 + (int32_t)k * 22);
}

static void ui_draw_fx(void)                     /* the effects that are on (a latched one in yellow) */
{
    uint32_t on = ufx_on(), i;
    int32_t x = 4;
    cv_begin(240, 16, C_BLACK);
    if (!on && (ui_btn >> BTN_FX & 1u)) cv_text(4, 0, &FONT_S, "BLACK: TIME  WHITE 1-5: TONE", COL_VIO);
    else if (!on) cv_text(4, 0, &FONT_S, "HOLD FX: KEYS = EFFECTS", COL_LINE);
    else
        for (i = 0; i < FX_COUNT; i++)
            if (on >> i & 1u) {
                if (x + text_w(&FONT_S, FX_NAME[i]) > 238) break;
                x = cv_text(x, 0, &FONT_S, FX_NAME[i], ufx_latch >> i & 1u ? COL_YEL : COL_TEXT) + 10;
            }
    cv_blit(0, 112);
}

static void ui_draw_page(void)                   /* the page's name, and whose knobs they are */
{
    uint32_t pg = ui_page % PG_N;
    uint16_t col = PAGE_COL[pg];
    char s[12], *p;
    cv_begin(240, 18, C_BLACK);
    cv_text(4, 0, &FONT_S, PAGE_NAME[pg], col);
    if (pg >= PG_SOUND && pg <= PG_VIB) {
        p = ui_put(s, "TRACK "); ui_put_u(p, (ui_sel & 3u) + 1u);
        cv_text(236 - text_w(&FONT_S, s), 0, &FONT_S, s, TRK_COL[ui_sel & 3u]);
    }
    cv_rect(0, 17, 240, 1, col);
    cv_blit(0, 130);
}

static void ui_draw_cells(uint32_t hot)          /* the four knobs of the page: name, value, a bar */
{
    uint32_t pg = ui_page % PG_N, i;
    cv_begin(240, 56, C_BLACK);
    for (i = 0; i < 4u; i++) {
        const ui_cell_t *c = &CELL[pg][i];
        int32_t x = (int32_t)i * 60 + 4;
        uint32_t v;
        char s[16];
        if (c->kind == K_NONE) continue;
        cv_text(x, 2, &FONT_S, c->name, pg == PG_LOOP ? TRK_COL[i] : COL_DIM);
        ui_value(s, pg, i);
        cv_text(x, 21, &FONT_S, s, pg * 4u + i == hot ? C_WHITE : COL_TEXT);
        v = ui_get(pg, i);
        v = v < c->min ? 0u : v > c->max ? (uint32_t)(c->max - c->min) : v - c->min;
        cv_rect(x, 44, 52, 5, COL_LINE);
        cv_rect(x, 44, (int32_t)(v * 52u / (uint32_t)(c->max - c->min)), 5, pg == PG_LOOP ? TRK_COL[i] : PAGE_COL[pg]);
    }
    cv_blit(0, 150);
}

static uint32_t ui_lane_sig(uint32_t k, uint32_t moving)
{
    uint32_t st = lt_st_state[k], sig;
    sig = ui_mix(st | lt_st_mute[k] << 4 | (uint32_t)(k == (ui_sel & 3u)) << 5 | (uint32_t)(lt_st_target[k] != 0u) << 6, lt_st_gen[k]);
    sig = ui_mix(sig, lt_st_n[k]);
    if (moving) {
        if (st >= TS_PLAY && lt_st_len[k]) sig = ui_mix(sig, (lt_st_pos[k] >> 8) * (ROLL_W - 1u) / lt_st_len[k]);
        else if (st == TS_REC) sig = ui_mix(sig, lt_st_pos[k] >> 19);   /* (the roll of a take: every 47 ms) */
    }
    return sig;
}

static void ui_draw(void)
{
    uint32_t sig, i, k, pg = ui_page % PG_N, hot;
    if (ui_redraw) {                             /* everything again (power-on, a new FM-1 Mirror viewer) */
        ui_redraw = 0;
        lcd_fill(0, 0, 240, 240, C_BLACK);
        ui_force = (1u << RG_N) - 1u;
    }
    sig = ui_mix(ui_mix((ui_sel & 3u) | lt_snd[ui_sel & 3u][SN_PRESET] << 2 | (ui_snd_edit >> (ui_sel & 3u) & 1u) << 7 |
                        lt_st_run << 8 | ui_song << 9 | ui_edited << 13, (ui_bpm10() + 5u) / 10u), 0);
    if (sig != ui_sig[RG_HEAD] || (ui_force >> RG_HEAD & 1u)) {
        ui_sig[RG_HEAD] = sig; ui_force &= ~(1u << RG_HEAD);
        ui_draw_head();
        return;
    }
    for (k = 0; k < 4u; k++) {                   /* a lane whose state or notes changed: at once */
        sig = ui_lane_sig(k, 0);
        if (sig != ui_sig[RG_LANE + k] || (ui_force >> (RG_LANE + k) & 1u)) {
            ui_sig[RG_LANE + k] = sig; ui_force &= ~(1u << (RG_LANE + k));
            ui_lane_t[k] = fm1_ms;
            ui_draw_lane(k);
            return;
        }
    }
    sig = ui_mix(ui_mix(ufx_on(), ufx_latch), ui_btn >> BTN_FX & 1u);
    if (sig != ui_sig[RG_FX] || (ui_force >> RG_FX & 1u)) {
        ui_sig[RG_FX] = sig; ui_force &= ~(1u << RG_FX);
        ui_draw_fx();
        return;
    }
    sig = pg | (ui_sel & 3u) << 4;
    if (sig != ui_sig[RG_PAGE] || (ui_force >> RG_PAGE & 1u)) {
        ui_sig[RG_PAGE] = sig; ui_force &= ~(1u << RG_PAGE);
        ui_draw_page();
        return;
    }
    hot = ui_touch < PG_N * 4u && fm1_ms - ui_touch_t < 1200u ? ui_touch : 255u;
    sig = ui_mix(pg | (ui_sel & 3u) << 4, hot);
    for (i = 0; i < 4u; i++) sig = ui_mix(sig, ui_get(pg, i));
    if (sig != ui_sig[RG_CELLS] || (ui_force >> RG_CELLS & 1u)) {
        ui_sig[RG_CELLS] = sig; ui_force &= ~(1u << RG_CELLS);
        ui_draw_cells(hot);
        return;
    }
    if (ui_toast_on && fm1_ms - ui_toast_t > ui_toast_len) ui_toast_on = 0;
    sig = ui_toast_on ? ui_toast_gen : (1u << 30) + pg;
    if (sig != ui_sig[RG_MSG] || (ui_force >> RG_MSG & 1u)) {
        ui_sig[RG_MSG] = sig; ui_force &= ~(1u << RG_MSG);
        draw_text_box(0, 212, 240, &FONT_S, ui_toast_on ? ui_toast_s : PAGE_HINT[pg], ui_toast_on ? COL_TEXT : COL_DIM, 1);
        return;
    }
    {                                            /* where the loops are: one lane a pass, each at most 20 times a second */
        static uint32_t next, moved[4];
        for (i = 0; i < 4u; i++) {
            k = (next + i) & 3u;
            if (fm1_ms - ui_lane_t[k] < 50u) continue;
            sig = ui_lane_sig(k, 1);
            if (sig != moved[k]) {
                moved[k] = sig; ui_lane_t[k] = fm1_ms; next = k + 1u;
                ui_draw_lane(k);
                return;
            }
        }
    }
}

/* ---- the lights */
static int32_t ui_key_base(void) { return 53 + 12 * ((int32_t)lt_snd[ui_sel & 3u][SN_OCT] - 2); }   /* the note of key 0 */

static void ui_leds(void)
{
    static const uint8_t TB[4] = {BTN_SEL, BTN_ENV, BTN_LFO, BTN_EDIT};
    static uint32_t beat_seen, beat_t;
    uint32_t k, on = ufx_on(), fxh = ui_btn >> BTN_FX & 1u, sel = ui_sel & 3u, st = lt_st_state[sel], lit = 0, blink = fm1_ms >> 7 & 1u;
    int32_t base = ui_key_base();
    if (!fxh) {                                  /* the keys that sound: yours, and what the selected track's loop plays */
        const lt_part *p = &lt_pt[sel];
        for (k = 0; k < 27u; k++) {
            uint32_t nt = (uint32_t)(base + (int32_t)k);
            if (nt < 128u && (ui_non[nt >> 5] >> (nt & 31u) & 1u)) lit |= 1u << k;
        }
        for (k = 0; k < LT_NV; k++) {
            int32_t d = (int32_t)p->v[k].note - base;
            if (p->v[k].gate && p->v[k].stage && !lt_st_mute[sel] && d >= 0 && d < 27) lit |= 1u << d;
        }
    }
    for (k = 0; k < 27u; k++) {
        uint32_t r = ui_role[k], l, glow = 0;
        if (fxh) {
            if (r < 16u) { l = r < 5u && (on >> (FX_GATE + r) & 1u); glow = r < 5u; }
            else { l = on >> (r - 16u) & 1u; glow = 1; }
        } else l = lit >> k & 1u;
        fm1_led_key(KEY_LED(k), (int)l);
        fm1_led_key_glow(KEY_LED(k), (int)(glow && !l));
    }
    for (k = 0; k < 4u; k++) {                   /* the tracks: the selected one bright (blinking when muted), a loop glows */
        uint32_t has = lt_st_state[k] >= TS_PLAY, m = lt_st_mute[k];
        fm1_led_key(TB[k], (int)(k == sel && (!m || blink)));
        fm1_led_key_glow(TB[k], (int)(k != sel && has && !m));
    }
    fm1_led_key(BTN_OCT_DOWN, fxh ? (int)(on >> FX_LOWPASS & 1u) : lt_snd[sel][SN_OCT] < 2u);
    fm1_led_key(BTN_OCT_UP, fxh ? (int)(on >> FX_HIPASS & 1u) : lt_snd[sel][SN_OCT] > 2u);
    fm1_led_key(BTN_HOME, ui_page == PG_LOOP);
    fm1_led_key(BTN_SEQ, ui_page == PG_SOUND || ui_page == PG_ENV);
    fm1_led_key(BTN_ARP, ui_page == PG_ARP || ui_page == PG_VIB);
    fm1_led_key(BTN_FX, ui_page == PG_FX || fxh || ufx_latch != 0u);
    fm1_led_key(BTN_GLO, ui_page == PG_SETUP);
    fm1_led_key(BTN_SAVE, ui_store != 0u);
    /* REC: lit while it records (a take, an overdub), blinking while it waits for your first note or records on to
     * the round length; it glows where a take can start */
    fm1_led_key(BTN_REC, (int)(st == TS_DUB || (st == TS_REC && (!lt_st_target[sel] || blink)) || (st == TS_ARMED && blink)));
    fm1_led_key_glow(BTN_REC, (int)(st == TS_EMPTY || st == TS_PLAY));
    k = lt_st_e8 >> 1;
    if (k != beat_seen) { beat_seen = k; beat_t = fm1_ms; }
    fm1_led_key(BTN_PLAY, lt_st_run && fm1_ms - beat_t > 90u);   /* PLAY: out for a moment on each beat */
}

/* ---- the panel */
static uint32_t ui_fx_keys, ui_fx_was, ui_fx_t;

static void ui_buttons(void)
{
    static const uint8_t TB[4] = {BTN_SEL, BTN_ENV, BTN_LFO, BTN_EDIT};
    static uint32_t save_t, save_arm, home_t, home_arm, rec_t, rec_arm;
    uint32_t rel, b = fm1_input_edges(&rel), sv, fxh, k, any = 0;
    sv = (ui_btn | b) >> BTN_SAVE & 1u;          /* SAVE is held: REC means something else */
    fxh = (ui_btn | b) >> BTN_FX & 1u;
    ui_btn = (ui_btn | b) & ~rel;
    for (k = 0; k < 4u; k++) if (lt_st_state[k] >= TS_PLAY) any = 1;
    if (b & (1u << BTN_PLAY)) {
        if (any || lt_st_run) lt_send(LC_PLAY, 0, 0);
        else ui_toast("NO LOOP YET: PRESS REC");
    }
    if (b & (1u << BTN_SAVE)) { save_t = fm1_ms; save_arm = 1; }
    if (b & ~(1u << BTN_SAVE)) save_arm = 0;     /* (SAVE with another button is not "keep the song") */
    if (b & (1u << BTN_REC)) {
        uint32_t st = lt_st_state[ui_sel & 3u];
        if (sv) {                                /* SAVE + REC: the track is empty again */
            lt_send(LC_CLEAR, ui_sel, 0);
            ui_edited = 1;
            ui_toast_n("TRACK ", (ui_sel & 3u) + 1u, " IS EMPTY");
        } else {
            lt_send(LC_REC, ui_sel, 0);
            rec_t = fm1_ms; rec_arm = 1;
            if (st == TS_EMPTY) ui_toast("READY: PLAY YOUR FIRST NOTE");
            else if (st == TS_PLAY) ui_toast("OVERDUB: PLAY ON TOP");
            else if (st == TS_DUB) ui_toast("OVERDUB OFF");
            ui_edited = 1;
        }
    }
    if (rec_arm && (ui_btn >> BTN_REC & 1u) && fm1_ms - rec_t >= 700u) { rec_arm = 0; lt_send(LC_UNDO, ui_sel, 0); }
    if (rel & (1u << BTN_REC)) rec_arm = 0;
    if (save_arm && (ui_btn >> BTN_SAVE & 1u) && fm1_ms - save_t >= 700u) { save_arm = 0; ui_song_keep(); }
    if (rel & (1u << BTN_SAVE)) save_arm = 0;
    for (k = 0; k < 4u; k++)
        if (b & (1u << TB[k])) {
            if (k != (ui_sel & 3u)) { ui_sel = k; lt_send(LC_SEL, k, 0); }
            else {
                lt_send(LC_MUTE, k, 0);
                ui_toast_n("TRACK ", k + 1u, lt_st_mute[k] ? " ON" : " MUTED");
            }
        }
    if (b & (1u << BTN_HOME)) { ui_page = PG_LOOP; home_t = fm1_ms; home_arm = 1; }
    if (home_arm && (ui_btn >> BTN_HOME & 1u) && fm1_ms - home_t >= 700u) {   /* HOME held: the song as it was kept */
        home_arm = 0;
        ui_song_load(ui_song, 0);
    }
    if (rel & (1u << BTN_HOME)) home_arm = 0;
    if (b & (1u << BTN_SEQ)) ui_page = ui_page == PG_SOUND ? PG_ENV : PG_SOUND;
    if (b & (1u << BTN_ARP)) ui_page = ui_page == PG_ARP ? PG_VIB : PG_ARP;
    if (b & (1u << BTN_GLO)) ui_page = PG_SETUP;
    if (b & (1u << BTN_FX)) { ui_fx_was = ui_page == PG_FX; ui_fx_keys = 0; ui_fx_t = fm1_ms; }
    if (rel & (1u << BTN_FX)) {
        if (!ui_fx_keys && fm1_ms - ui_fx_t < 400u) {   /* a tap: the FX page; again there: every latch off */
            if (ui_fx_was && ufx_latch) { ufx_latch = 0; ui_toast("ALL LATCHES OFF"); }
            ui_page = PG_FX;
        }
    }
    if (b & (1u << BTN_OCT_DOWN)) {
        if (fxh) { ufx_down(FX_LOWPASS, 1); ui_fx_keys++; }
        else if (lt_snd[ui_sel & 3u][SN_OCT] > 0u) ui_set(PG_ARP, 2, lt_snd[ui_sel & 3u][SN_OCT] - 1u);
    }
    if (rel & (1u << BTN_OCT_DOWN)) ufx_up(FX_LOWPASS, 1);
    if (b & (1u << BTN_OCT_UP)) {
        if (fxh) { ufx_down(FX_HIPASS, 1); ui_fx_keys++; }
        else ui_set(PG_ARP, 2, lt_snd[ui_sel & 3u][SN_OCT] + 1u);
    }
    if (rel & (1u << BTN_OCT_UP)) ufx_up(FX_HIPASS, 1);
}

static void ui_keys(void)
{
    static uint32_t prev;
    static uint8_t fn[27];                       /* what a held key is doing: 0 nothing, 1 + note, 200 + effect */
    uint32_t keys = fm1_in.notes & 0x7FFFFFFu, down = keys & ~prev, up = prev & ~keys, k;
    uint32_t fxh = ui_btn >> BTN_FX & 1u;
    int32_t base = ui_key_base();
    prev = keys;
    for (k = 0; k < 27u; k++) {
        uint32_t r = ui_role[k];
        if (up >> k & 1u) {
            if (fn[k] >= 200u) ufx_up(fn[k] - 200u, 0);
            else if (fn[k]) ui_key_note(0, fn[k] - 1u);
            fn[k] = 0;
        }
        if (!(down >> k & 1u)) continue;
        if (fxh) {                               /* FX held: black keys the time effects, white 1..5 the tone effects */
            uint32_t id = r >= 16u ? r - 16u : r < 5u ? FX_GATE + r : FX_COUNT;
            if (id > FX_DOUBLE && r >= 16u) id = FX_COUNT;
            if (id < FX_COUNT) { ufx_down(id, 0); fn[k] = (uint8_t)(200u + id); ui_fx_keys++; }
        } else {
            int32_t nt = base + (int32_t)k;
            if (nt < 0 || nt > 127) continue;
            ui_key_note(1, (uint32_t)nt);
            fn[k] = (uint8_t)(1 + nt);
        }
    }
}

static int32_t ui_enc(uint32_t id, uint32_t fast)   /* detents; a knob turned fast goes further */
{
    static uint32_t t[8];
    int32_t e = fm1_enc_take(id);
    uint32_t dt;
    if (!e) return 0;
    dt = fm1_ms - t[id & 7u];
    t[id & 7u] = fm1_ms;
    if (fast && (e == 1 || e == -1)) e *= dt < 25u ? 4 : dt < 60u ? 2 : 1;
    return e;
}

static void ui_encoders(void)
{
    int32_t e, v;
    uint32_t i, pg = ui_page % PG_N;
    if ((e = ui_enc(ENC_SELECT, 1)) != 0) {      /* the tempo of all the loops */
        uint32_t base = ui_base10();
        if (!base) ui_toast("THE FIRST LOOP SETS THE TEMPO");
        else {
            int32_t cur = (int32_t)((ui_bpm10() + 5u) / 10u), lo = (int32_t)((base + 19u) / 20u), hi = (int32_t)(base / 5u);
            uint32_t r;
            v = cur + e;
            v = v < lo ? lo : v > hi ? hi : v;
            r = ((uint32_t)v * 40960u + base / 2u) / base;
            if ((uint32_t)v == (base + 5u) / 10u) r = 4096u;   /* (the tempo it was played at: exactly) */
            lt_rate = r < 2048u ? 2048u : r > 8192u ? 8192u : r;
            ui_edited = 1;
        }
    }
    if ((e = ui_enc(ENC_ALGORITHM, 0)) != 0) {   /* the song (its slot) */
        v = (int32_t)ui_song + e;
        v = v < 0 ? 0 : v > 7 ? 7 : v;
        if ((uint32_t)v != ui_song) {
            ui_song = (uint32_t)v;
            ui_set_dirty = 1; ui_set_t = fm1_ms;
            ui_toast_n("SONG ", ui_song + 1u, ui_song_has >> ui_song & 1u ? ": HOLD HOME TO LOAD" : ": EMPTY");
        }
    }
    if ((e = ui_enc(ENC_PRESETS, 0)) != 0) {     /* the sound of the selected track */
        v = (int32_t)lt_snd[ui_sel & 3u][SN_PRESET] + e;
        v = v < 0 ? 0 : v > (int32_t)LT_NPRESET - 1 ? (int32_t)LT_NPRESET - 1 : v;
        if ((uint32_t)v != lt_snd[ui_sel & 3u][SN_PRESET] || (ui_snd_edit >> (ui_sel & 3u) & 1u)) {
            ui_preset(ui_sel, (uint32_t)v);
            ui_toast(PRESET_NAME[v]);
        }
    }
    for (i = 0; i < 4u; i++) {                   /* the four knobs of the page */
        const ui_cell_t *c = &CELL[pg][i];
        uint32_t cur;
        if ((e = ui_enc(ENC_KNOB1 + i, c->max - c->min >= 64)) == 0 || c->kind == K_NONE) continue;
        cur = ui_get(pg, i);
        v = (int32_t)cur + e;
        v = v < (int32_t)c->min ? (int32_t)c->min : v > (int32_t)c->max ? (int32_t)c->max : v;
        if ((uint32_t)v != cur) ui_set(pg, i, (uint32_t)v);
    }
}

static void ui_events(void)                      /* what the interrupt reports */
{
    static uint32_t msg, fresh, m_was;
    uint32_t v = lt_st_msg, k, q;
    char s[48], *p;
    if (lt_st_fresh != fresh) { fresh = lt_st_fresh; lt_rate = 4096u; }   /* a new first loop: its own tempo */
    if (v != msg) {
        msg = v;
        k = v >> 8 & 3u;
        switch (v & 255u) {
        case LM_KEPT:
            ui_edited = 1;
            if (!m_was || !lt_st_M) {            /* the first loop: how long, and the tempo it makes */
                uint32_t ds = (lt_st_len[k] * 10u + 22050u) / 44100u;
                p = ui_put(s, "LOOP "); p = ui_put_u(p, ds / 10u); *p++ = '.'; *p++ = (char)('0' + ds % 10u);
                p = ui_put(p, " S  "); p = ui_put_u(p, (ui_base10() + 5u) / 10u); ui_put(p, " BPM");
            } else {
                q = lt_st_len[k] * 4u / lt_st_M;
                p = ui_put(s, "TRACK "); p = ui_put_u(p, k + 1u);
                p = ui_put(p, q == 1u ? ": 1/4" : q == 2u ? ": 1/2" : ": ");
                if (q >= 4u) { p = ui_put_u(p, q / 4u); p = ui_put(p, " X"); }
                ui_put(p, " THE FIRST LOOP");
            }
            ui_toast(s);
            break;
        case LM_CLOSING: ui_toast("RECORDS ON TO THE ROUND END"); break;
        case LM_FULL: ui_toast_n("TRACK ", k + 1u, " IS FULL (500 NOTES)"); break;
        case LM_UNDO: ui_toast_n("TRACK ", k + 1u, ": UNDO (HOLD: REDO)"); ui_edited = 1; break;
        case LM_REDO: ui_toast_n("TRACK ", k + 1u, ": REDO"); ui_edited = 1; break;
        case LM_THROWN: ui_toast("TAKE THROWN AWAY"); break;
        default: break;
        }
    }
    m_was = lt_st_M;
}

/* ---- MIDI in, also while the screen draws (LCD_IDLE) */
static uint32_t ui_idle_ok;
static void app_idle(void)
{
    if (ui_idle_ok) midi_poll(1);
}

static void app_main(void)
{
    uint32_t i, w = 0, bk = 0;
    lt_ulaw_init();
    for (i = 0; i < 27u; i++)                    /* key 0 = F3: which keys are black */
        ui_role[i] = (0x54Au >> ((53u + i) % 12u)) & 1u ? (uint8_t)(16u + bk++) : (uint8_t)w++;
    for (i = 0; i < LT_NPART; i++) { lt_pt[i].src = i & 3u; lt_pt[i].v[0].lfsr = 1u + i; lt_pt[i].v[1].lfsr = 77u + i; lt_pt[i].v[2].lfsr = 1234u + i; }
    lt_pt[LT_LIVE].src = 0;
    ui_preset(0, 0); ui_preset(1, 3); ui_preset(2, 11); ui_preset(3, 5);   /* lead, bass, drums, arpeggio */
    for (i = 0; i < 4u; i++) lt_level[i] = 80;
    ui_edited = 0;
    ui_boot_load();
    lt_ready = 1;
    if (ui_song_has >> ui_song & 1u) ui_song_load(ui_song, 1);
    ui_toast(APP_NAME " FM-1  v" APP_VER);
    ui_toast_len = 3000;                         /* (this one stays for three seconds) */

    for (;;) {
        if (mirror_poll()) ui_redraw = 1;        /* FM-1 Mirror opened: everything drawn again */
        if (backup_poll()) { platform_poll(); continue; }   /* a restore from the backup page: nothing else runs */
        platform_poll();
        ui_buttons();
        ui_keys();
        ui_encoders();
        midi_poll(0);
        ufx_push();
        ui_events();
        ui_leds();
        ui_idle_ok = 1;                          /* the drawing may read MIDI meanwhile */
        ui_draw();
        ui_idle_ok = 0;
        ui_store_poll();
    }
}
