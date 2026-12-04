/* FMLOOP for the FM-1: the app. It joins the player (fl_seq.c), the sound (fl_engine.c) and the picture (fl_view.c),
 * none of which know the FM-1, to fm1-base. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Part of fm1-base's one compilation unit (device/unity.c, host/plat_host.c), after the platform: its screen calls
 * (lcd_blit, lcd_sync, lcd_fill) are in scope.
 *
 * Who does what:
 *   the 1 kHz timer interrupt (app_tick)   reads the keys and the buttons and hands each change to the player with the
 *                                          millisecond it happened in. It also runs while the screen is being drawn
 *                                          and inside the audio interrupt, so a press is never late and never lost
 *   the audio interrupt (app_render)       the player acts on each press a fixed time after it was made, moves the
 *                                          clock, plays the loops and the band, and renders the sound
 *   the main loop (app_frame)              the knobs, the lights, the picture, and the song's place in the flash */
#include "fl_seq.h"
#include "fl_view.h"

#define FA_SAME(a, b) ((int)(a) == (int)(b))
_Static_assert(FA_SAME(NB, FL_NB) && FA_SAME(NE, FL_NE) && FA_SAME(NKEYS, FL_NKEY), "the panel as the player counts it");
_Static_assert(FA_SAME(B_FX, FL_B_FX) && FA_SAME(B_SEL, FL_B_SEL) && FA_SAME(B_ENV, FL_B_ENV) && FA_SAME(B_LFO, FL_B_LFO) &&
               FA_SAME(B_EDIT, FL_B_EDIT) && FA_SAME(B_GLO, FL_B_GLO) && FA_SAME(B_HOME, FL_B_HOME) &&
               FA_SAME(B_SAVE, FL_B_SAVE) && FA_SAME(B_ARP, FL_B_ARP) && FA_SAME(B_SEQ, FL_B_SEQ) &&
               FA_SAME(B_PLAY, FL_B_PLAY) && FA_SAME(B_REC, FL_B_REC) && FA_SAME(B_OCTDN, FL_B_OCTDN) &&
               FA_SAME(B_OCTUP, FL_B_OCTUP), "the buttons in the player's order");
_Static_assert(FA_SAME(EN_SELECT, FL_E_SELECT) && FA_SAME(EN_ALGO, FL_E_ALGO) && FA_SAME(EN_PRESET, FL_E_PRESET) &&
               FA_SAME(EN_K1, FL_E_K1) && FA_SAME(EN_K4, FL_E_K4), "the knobs in the player's order");
_Static_assert(APP_BLOCK % 32u == 0u, "the engine works in chunks of 32 frames");
_Static_assert(FL_SR == 44100, "the FM-1 plays at 44.1 kHz");

/* key to ear on the FM-1, for where a recorded note is stored: the keys' debounce (1.1 to 2.2 ms), the wait for the
 * next millisecond, one block until the player acts and one block until that block is heard */
#define FA_LATENCY_MS 14

static volatile uint8_t fa_ready;        /* the player is set up: the tick may hand it presses */
static uint32_t fa_keys_was, fa_btn_was; /* the panel as the tick last saw it */
static volatile uint32_t fa_over_n;      /* blocks that took too long */
static uint16_t fa_px[FL_VIEW_W * FL_BAND_MAXH];     /* one band of the picture: drawn, sent, drawn again */

/* ----------------------------------------------------------------- the panel --- */
void app_tick(void)                      /* timer interrupt, every millisecond */
{
    uint32_t ms, keys, btn, ch, k;
    if (!fa_ready)
        return;
    ms = plat_ms();
    keys = plat_keys();
    btn = plat_buttons() & ((1u << NB) - 1u);
    for (ch = btn ^ fa_btn_was, k = 0; ch; ch >>= 1, k++)        /* (a button first: FX held before its key) */
        if (ch & 1u)
            fl_seq_button((int)k, (int)(btn >> k & 1u), ms);
    for (ch = keys ^ fa_keys_was, k = 0; ch; ch >>= 1, k++)
        if (ch & 1u)
            fl_seq_key((int)k, (int)(keys >> k & 1u), ms);
    fa_btn_was = btn;
    fa_keys_was = keys;
}

/* ----------------------------------------------------------------- the sound --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, now = plat_ms();
    int port;
    while (plat_midi_in(&pkt, &port)) {  /* a keyboard on USB or the MIDI jack plays the FM-1's own keys, F3 to G5 */
        uint32_t st = (pkt >> 8) & 0xF0u, note = (pkt >> 16) & 0x7Fu, vel = (pkt >> 24) & 0x7Fu;
        if ((st == 0x90u || st == 0x80u) && note >= FL_KEY0 && note < FL_KEY0 + FL_NKEY) {
            uint32_t f = plat_lock();    /* (the tick writes the same queue) */
            fl_seq_key((int)note - FL_KEY0, st == 0x90u && vel != 0u, now);
            plat_unlock(f);
        }
    }
    fl_seq_render(lr, n, (float)master_q12 * (1.0f / 4096.0f), now);
}

void app_overload(void) { fa_over_n = fa_over_n + 1u; }
void app_panic(void) { fl_eng_all_off(-1); }

/* ------------------------------------------------------------------ the song --- */
/* The song (settings, sounds, knobs, the four loops) lives in the flash's data area as two copies; the newer whole one
 * counts. It is written by itself a few seconds after the song stops and all is quiet, and only when it differs from
 * what is there: an erase stops the sound for 8 to 17 ms, so nothing is written while anything sounds. A write is
 * spread over frames (a sector or a kilobyte each) and given up the moment a key or a button is touched; the copy it
 * was writing has no heading yet, so the older one still counts. */
#define FA_SONG_A 0x97000u
#define FA_SONG_B 0x9C000u
#define FA_SONG_SECTORS 5u
#define FA_SONG_MAGIC 0x31534C46u        /* "FLS1" */
#define FA_QUIET_MS 4000u
typedef struct {
    uint32_t magic, seq, len, crc;
} fa_head;
_Static_assert(FL_SONG_MAX + sizeof(fa_head) <= FA_SONG_SECTORS * 4096u, "a song fits its place in the flash");
_Static_assert(FA_SONG_B == FA_SONG_A + FA_SONG_SECTORS * 4096u && FA_SONG_B + FA_SONG_SECTORS * 4096u <= 0xDC000u,
               "the two copies side by side, below the store");

enum { SV_IDLE, SV_ERASE, SV_WRITE, SV_HEAD };
static uint8_t fa_song[FL_SONG_MAX];     /* the song as bytes while it is written */
static struct {
    uint8_t state, checked, have;
    uint32_t cur, seq, crc_saved;        /* the copy that counts (have): where, its number, its sum */
    uint32_t dst, len, crc, at;          /* the copy being written; how far */
    uint32_t touched;                    /* when the panel was last touched */
    uint32_t saves, fails;
} fa_sv;

static uint32_t fa_crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu, k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8u; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static int fa_song_at(uint32_t base, fa_head *h)     /* 1: a whole song is there */
{
    const uint8_t *p = plat_data(base);
    if (!p)
        return 0;
    memcpy(h, p, sizeof *h);
    return h->magic == FA_SONG_MAGIC && h->len >= 16u && h->len <= FL_SONG_MAX && fa_crc(p + sizeof *h, h->len) == h->crc;
}
static void fa_song_load(void)
{
    fa_head a, b, *h;
    int va = fa_song_at(FA_SONG_A, &a), vb = fa_song_at(FA_SONG_B, &b);
    uint32_t base;
    if (!va && !vb)
        return;
    base = va && (!vb || (int32_t)(a.seq - b.seq) > 0) ? FA_SONG_A : FA_SONG_B;
    h = base == FA_SONG_A ? &a : &b;
    if (fl_seq_load(plat_data(base) + sizeof *h, (int)h->len) <= 0) {     /* not a song this version reads: a new one */
        fl_eng_init();
        fl_seq_init();
        fl_seq_latency(FA_LATENCY_MS);
        return;
    }
    fa_sv.have = 1;
    fa_sv.cur = base;
    fa_sv.seq = h->seq;
    fa_sv.crc_saved = h->crc;
}
static void fa_song_step(uint32_t now, uint32_t held)
{
    fa_head h;
    uint32_t n;
    if (held || FL.run) {                /* touched or playing: not now */
        fa_sv.state = SV_IDLE;
        fa_sv.checked = 0;
        fa_sv.touched = now;
        return;
    }
    switch (fa_sv.state) {
    case SV_IDLE:
        if (fa_sv.checked || now - fa_sv.touched < FA_QUIET_MS || fl_eng_voices())
            return;
        fa_sv.checked = 1;
        n = (uint32_t)fl_seq_save(fa_song, (int)sizeof fa_song);
        if (!n)
            return;
        fa_sv.len = n;
        fa_sv.crc = fa_crc(fa_song, n);
        if (fa_sv.have && fa_sv.crc == fa_sv.crc_saved)
            return;                      /* the flash has this song already */
        if (!fa_sv.have && !FL.tr[0].bars && !FL.tr[1].bars && !FL.tr[2].bars && !FL.tr[3].bars)
            return;                      /* (a first song with no loop yet: nothing worth a write) */
        fa_sv.dst = fa_sv.have && fa_sv.cur == FA_SONG_A ? FA_SONG_B : FA_SONG_A;      /* never the copy that counts */
        fa_sv.at = 0;
        fa_sv.state = SV_ERASE;
        return;
    case SV_ERASE:
        lcd_sync();                      /* (the screen's transfer has ended) */
        if (plat_data_erase(fa_sv.dst + fa_sv.at)) {
            fa_sv.state = SV_IDLE;
            fa_sv.fails++;
            return;
        }
        fa_sv.at += 4096u;
        if (fa_sv.at >= sizeof h + fa_sv.len) {
            fa_sv.at = 0;
            fa_sv.state = SV_WRITE;
        }
        return;
    case SV_WRITE:
        n = fa_sv.len - fa_sv.at > 1024u ? 1024u : fa_sv.len - fa_sv.at;
        lcd_sync();
        if (plat_data_write(fa_sv.dst + sizeof h + fa_sv.at, fa_song + fa_sv.at, n)) {
            fa_sv.state = SV_IDLE;
            fa_sv.fails++;
            return;
        }
        fa_sv.at += n;
        if (fa_sv.at >= fa_sv.len)
            fa_sv.state = SV_HEAD;
        return;
    default:                             /* the heading last: from here on this copy is the song */
        h.magic = FA_SONG_MAGIC;
        h.seq = fa_sv.seq + 1u;
        h.len = fa_sv.len;
        h.crc = fa_sv.crc;
        fa_sv.state = SV_IDLE;
        lcd_sync();
        if (plat_data_write(fa_sv.dst, &h, sizeof h) || !fa_song_at(fa_sv.dst, &h)) {
            fa_sv.fails++;
            return;
        }
        fa_sv.have = 1;
        fa_sv.cur = fa_sv.dst;
        fa_sv.seq = h.seq;
        fa_sv.crc_saved = h.crc;
        fa_sv.saves++;
        fl_seq_say(FL_MSG_SAVED);
        return;
    }
}

/* ------------------------------------------------------------------ the start --- */
void app_init(void)
{
    fa_ready = 0;
    fl_eng_init();
    fl_seq_init();
    fl_seq_latency(FA_LATENCY_MS);
    fa_song_load();                      /* the song as it was left, or a new one */
    fa_keys_was = fa_btn_was = 0;
    fa_ready = 1;
}

void app_say(const char *a, const char *b) { (void)a, (void)b; }

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    fl_view_init();
    fa_sv.touched = plat_ms();
}

/* ------------------------------------------------------------ the main loop --- */
static void fa_lights(void)
{
    uint32_t btn = FL.led_btn, dim = FL.led_btn_dim;
    if (FL.led_play & FL_LED_RED)
        btn |= 1u << B_PLAY;             /* PLAY has two lights: the button's own is red, the second green */
    if (FL.led_play & FL_LED_GREEN)
        btn |= LED_PLAY_GREEN;
    if (FL.led_play & FL_LED_GREEN_DIM)
        dim |= LED_PLAY_GREEN;
    plat_lights(btn, FL.led_key, dim, FL.led_key_dim, 2);
    plat_lights_mid(0, FL.led_key_mid);
}

void app_input_only(void) {}             /* (the keys and the buttons are the tick's; the knobs keep their count) */

void app_frame(void)
{
    uint32_t now = plat_ms(), held = plat_keys() | plat_buttons(), b;
    int e;
    for (e = 0; e < NE; e++) {
        int32_t d = plat_enc(e);
        if (d) {
            uint32_t f = plat_lock();    /* (the audio interrupt takes the count) */
            fl_seq_turn(e, (int)d);
            plat_unlock(f);
            held |= 1u;
        }
    }
    fa_lights();
    fl_view_stats((int)plat_cpu_pct(), (int)(plat_xruns() + fa_over_n));
    fl_view_tick(now);
    for (b = 0; b < FL_NBAND; b++)
        if (fl_view_dirty((int)b)) {
            lcd_sync();                  /* the band sent last has left the buffer */
            fl_view_draw((int)b, fa_px);
            lcd_blit(0, FL_BANDS[b].y, FL_VIEW_W, FL_BANDS[b].h, fa_px);
        }
    fa_song_step(now, held);
}

/* ------------------------------------------------------- the host's checks --- */
#ifdef PLAT_HOST
void app_host_reboot(void)               /* the script's "reboot": what was in RAM is forgotten */
{
    fa_ready = 0;
    memset(&fa_sv, 0, sizeof fa_sv);
    fa_over_n = 0;
}

int app_expect(const char *what, int *got)
{
    size_t len = strlen(what);
    int p = len && what[len - 1] >= '0' && what[len - 1] <= '3' ? what[len - 1] - '0' : 0, i, n;
    if (!strcmp(what, "run"))
        *got = FL.run;
    else if (!strcmp(what, "rec"))
        *got = FL.rec;
    else if (!strcmp(what, "part"))
        *got = FL.part;
    else if (!strcmp(what, "bar"))
        *got = FL.tick < 0 ? -1 : (int)(FL.tick / FL_BAR);
    else if (!strcmp(what, "countin"))
        *got = fl_seq_countin();
    else if (!strcmp(what, "tempo"))
        *got = FL.tempo;
    else if (!strcmp(what, "key"))
        *got = FL.key;
    else if (!strcmp(what, "scale"))
        *got = FL.scale;
    else if (!strcmp(what, "prog"))
        *got = FL.prog;
    else if (!strcmp(what, "click"))
        *got = FL.click;
    else if (!strcmp(what, "setup"))
        *got = FL.setup;
    else if (!strcmp(what, "latency"))
        *got = FL.lat_ms;
    else if (!strcmp(what, "chord"))                 /* the chord that sounds: its root's note 0..11, -1 none yet */
        *got = FL.chord_on ? FL.chord.root % 12 : -1;
    else if (!strcmp(what, "chordn"))
        *got = FL.chord_on ? FL.chord.n : 0;
    else if (!strcmp(what, "mods"))
        *got = FL.mods_held | FL.mods_latch;
    else if (!strcmp(what, "modlatch"))
        *got = FL.mods_latch;
    else if (!strcmp(what, "fx"))
        *got = FL.fx_held | FL.fx_latch;
    else if (!strcmp(what, "fxlatch"))
        *got = FL.fx_latch;
    else if (!strcmp(what, "voices"))
        *got = fl_eng_voices();
    else if (!strcmp(what, "saves"))
        *got = (int)fa_sv.saves;
    else if (!strcmp(what, "savefails"))
        *got = (int)fa_sv.fails;
    else if (!strcmp(what, "msg"))
        *got = FL.msg;
    else if (!strcmp(what, "litkeys")) {             /* keys lit bright, at the middle level, dim */
        for (i = 0, n = 0; i < NKEYS; i++)
            n += (int)(FL.led_key >> i & 1u);
        *got = n;
    } else if (!strcmp(what, "midkeys")) {
        for (i = 0, n = 0; i < NKEYS; i++)
            n += (int)(FL.led_key_mid >> i & 1u);
        *got = n;
    } else if (!strcmp(what, "dimkeys")) {
        for (i = 0, n = 0; i < NKEYS; i++)
            n += (int)(FL.led_key_dim >> i & 1u);
        *got = n;
    } else if (!strncmp(what, "bars", 4))            /* a name that ends in a part's number: bars0 .. bars3 */
        *got = FL.tr[p].bars;
    else if (!strncmp(what, "notes", 5))
        *got = fl_seq_notes(p);
    else if (!strncmp(what, "stage", 5))
        *got = fl_seq_stage(p);
    else if (!strncmp(what, "takes", 5))
        *got = FL.tr[p].takes;
    else if (!strncmp(what, "mute", 4))
        *got = FL.tr[p].mute;
    else if (!strncmp(what, "style", 5))
        *got = FL.tr[p].style;
    else if (!strncmp(what, "sound", 5))
        *got = fl_eng_patch_now(p);
    else if (!strncmp(what, "level", 5))
        *got = FL.level[p];
    else if (!strncmp(what, "oct", 3))
        *got = FL.tr[p].oct;
    else if (!strncmp(what, "knob", 4))              /* the chosen part's knob 0..3, in 32nds */
        *got = (int)(fl_eng_knob_now(FL.part, p) * 32.0f + 0.5f);
    else
        return 0;
    return 1;
}
#endif
