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
 *   the main loop (app_frame)              the knobs, the lights, the picture, the screen reader's words, and the
 *                                          song's place in the flash */
#include "fl_seq.h"
#include "fl_view.h"
#include "fl_ctl_gen.h"                  /* the knobs' names, from the control map */
#include "fl_spk.h"                      /* (2.2) the built-in speaker's voice, PIKOVIBE's (fl_spk.c) */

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
/* (2.0) the stereo's width on the FM-1's own speaker: none (one speaker has no sides to give; left and right added up
 * are the same at any width, and the mix as 1.9 had it is safe whether it plays their sum or one of them). All of it
 * with headphones in (and over USB while they are) */
#define FA_SPEAKER_WIDTH 0.0f

static volatile uint8_t fa_ready;        /* the player is set up: the tick may hand it presses */
static uint32_t fa_keys_was, fa_btn_was; /* the panel as the tick last saw it */
static volatile uint32_t fa_over_n;      /* blocks that took too long */
static uint8_t fa_two;                   /* (2.0) the second core runs: it makes the chords' voices and the room */
static uint32_t fa_calm_t;               /* when the voice cap last looked for room to come back up */
/* the bench: what this FM-1 really does, for the development readout (app_log). Kept by the audio interrupt in the
 * timer's own ticks (24 a microsecond): two reads of a register a block */
static struct {
    uint32_t t0, live;                   /* when the block before began; there was one */
    uint32_t n, sum32, max;              /* blocks since the last readout; their making: the sum in 32s of a tick */
    uint32_t gap_min, gap_max;           /* from one block's beginning to the next's */
    uint32_t voices_max, pct_max;        /* (the main loop's: the most it saw) */
} fa_bn;
static uint16_t fa_px[FL_VIEW_W * FL_BAND_MAXH];     /* one band of the picture: drawn, sent, drawn again */
/* (2.2) The built-in speaker's voice: fl_spk.c (PIKOVIBE's spk_voice.h) with the jack empty and no USB recording */
static volatile uint8_t fa_spk;          /* the jack is empty: the speaker plays (the main loop reads the jack) */

/* ------------------------------------------------------------ MIDI out (2.2) --- */
/* What the band plays, as it is heard, to a computer over USB, as the VIBE edition sends it: the drums on channel 10 as
 * General MIDI notes, the bass on 2, the chords on 3, the lead on 4; and the clock, 24 ticks a beat at the song's tempo
 * (always, stopped too), with START as the song starts from its top and STOP as it stops. The render reads the engine
 * after each 32 frames (a voice held: its note on; let go, stolen or slid to another note: off; a drum struck: its note
 * for 50 ms), so a note never hangs, whatever played it (a loop, the band, the keys), and stamps each message with the
 * millisecond its sound comes out: one block after the render, and its place in the block. The 1 kHz tick sends what is
 * due, so the messages keep the band's time to a millisecond, not to a block. A note on waits for room in the out queue
 * for the note offs owed first. Nothing is read or sent while no computer listens */
#define FA_MQN 128u                      /* messages on their way (a power of two): the render's, the tick sends them */
#define FA_NV 24                         /* the engine's voices followed (fl_eng_nvoice: 19) */
#define FA_PUBLISH() __asm__ volatile("" ::: "memory")
static const uint8_t FA_MCH[FL_NPART] = {9, 1, 2, 3};
static const uint8_t FA_GM[FL_NDRUM] = {36, 35, 38, 39, 37, 42, 46, 82, 45, 47, 50, 49, 56, 75, 81, 57};
static struct { uint32_t due; uint8_t st, d1, d2, pad; } fa_mq[FA_MQN];
static volatile uint32_t fa_mq_w, fa_mq_r;
/* the render's: what it read last */
static uint8_t fa_mo_live, fa_mo_run;    /* a computer listened at the block before; START went out (the song plays) */
static unsigned fa_mo_starts;            /* fl_seq_starts at that START */
static uint32_t fa_mo_rlink;             /* the connection it listened on */
static int32_t fa_mo_ft, fa_mo_acc;      /* the clock: fl_seq_free_tick as last read; ticks since its last tick */
static uint32_t fa_mo_ms0, fa_mo_blk, fa_mo_fr;     /* the block: its millisecond, its frames; frames counted on */
static uint8_t fa_vh[FA_NV], fa_vp[FA_NV], fa_vn[FA_NV];
static uint32_t fa_vid[FA_NV];
static uint8_t fa_nref[FL_NPART][128];   /* the voices of a part that hold a note */
static unsigned fa_dseen[FL_NDRUM];
static uint32_t fa_doff[FL_NDRUM];       /* a drum's note off: when, on fa_mo_fr */
static uint16_t fa_dheld;                /* the drums whose note off is owed */
/* the tick's: what the computer holds */
static uint8_t fa_mo_on[4][16];          /* the notes on there, a bit each (channels 10, 2, 3, 4) */
static uint32_t fa_mo_owe, fa_mo_link;   /* the note offs owed; the connection they are owed on */
#include "fa_sync.h"                     /* (SYNC test build) another FM-1's clock over Bluetooth, or any MIDI clock */

static void fa_mpush(uint32_t due, int st, int d1, int d2)  /* (the render) */
{
    uint32_t w = fa_mq_w, used = w - fa_mq_r;
    if (used >= FA_MQN || (used >= FA_MQN - 32u && (st & 0xF0) != 0x80))  /* (nearly full: a note off still goes in) */
        return;
    fa_mq[w % FA_MQN].due = due;
    fa_mq[w % FA_MQN].st = (uint8_t)st;
    fa_mq[w % FA_MQN].d1 = (uint8_t)d1;
    fa_mq[w % FA_MQN].d2 = (uint8_t)d2;
    FA_PUBLISH();
    fa_mq_w = w + 1u;
}
static void fa_msend(int st, int d1, int d2)
{
    plat_midi_send((uint32_t)(st >= 0xF0 ? 0x0F : st >> 4) | (uint32_t)st << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24,
                   TO_USB);
}
static void fa_mo_tick(uint32_t now)     /* (the tick) what is due goes out */
{
    uint32_t room, link;
    if (fa_mq_r == fa_mq_w)
        return;
    room = plat_midi_out_room(TO_USB);   /* (0: nobody listens, and what was on there is gone with the connection) */
    link = plat_midi_out_link();
    if (link != fa_mo_link || !room) {
        memset(fa_mo_on, 0, sizeof fa_mo_on);
        fa_mo_owe = 0;
        fa_mo_link = link;
    }
    while (fa_mq_r != fa_mq_w) {
        uint32_t r = fa_mq_r, bit;
        int st, d1, d2, ch;
        uint8_t *on;
        FA_PUBLISH();
        if ((int32_t)(now - fa_mq[r % FA_MQN].due) < 0)
            break;
        st = fa_mq[r % FA_MQN].st;
        d1 = fa_mq[r % FA_MQN].d1 & 0x7F;
        d2 = fa_mq[r % FA_MQN].d2 & 0x7F;
        fa_mq_r = r + 1u;
        if (st >= 0xF8) {                /* the clock, START, STOP: with room for the note offs owed, and one */
            if (room > fa_mo_owe + 1u) {
                fa_msend(st, 0, 0);
                room--;
            }
            continue;
        }
        ch = st & 15;
        on = &fa_mo_on[ch == 9 ? 0 : ch & 3][d1 >> 3];
        bit = 1u << (d1 & 7);
        if (*on & bit) {                 /* on there: off (a drum struck again before its 50 ms; a note let go) */
            if (room) {
                fa_msend(0x80 | ch, d1, 0);
                room--;
            }
            *on &= (uint8_t)~bit;
            fa_mo_owe--;
        }
        if ((st & 0xF0) == 0x90 && room > fa_mo_owe + 2u) {
            fa_msend(st, d1, d2);
            room--;
            *on |= (uint8_t)bit;
            fa_mo_owe++;
        }
    }
}
static int fa_mod40(int32_t t)
{
    t %= 40;
    return t < 0 ? t + 40 : t;
}
static int fa_mvel(float v) { return 1 + (int)((v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) * 126.0f + 0.5f); }
static void fa_mo_block(uint32_t now, uint32_t n)   /* (the render, before the player) a computer, and from what */
{
    int i, live = plat_midi_out_room(TO_USB) != 0u;
    uint32_t link = plat_midi_out_link();
    float v;
    if (live && (!fa_mo_live || link != fa_mo_rlink)) {     /* it listens again: from what plays now, as new */
        memset(fa_vh, 0, sizeof fa_vh);
        memset(fa_nref, 0, sizeof fa_nref);
        for (i = 0; i < FL_NDRUM; i++)
            fa_dseen[i] = fl_eng_drum_hits(i, &v);
        fa_dheld = 0;
        fa_mo_run = FL.run == 2;         /* (a song already under way: no START, it was not heard from its top) */
        fa_mo_starts = fl_seq_starts();
        fa_mo_ft = fl_seq_free_tick();
        fa_mo_acc = FL.run ? fa_mod40(FL.tick) : 0;
        fa_mo_rlink = link;
    }
    fa_mo_live = (uint8_t)live;
    fa_mo_ms0 = now;
    fa_mo_blk = n;
}
static void fa_mo_chunk(uint32_t off)   /* (the render, after each 32 frames of it) what they played */
{
    uint32_t due;
    int32_t d;
    unsigned s;
    int i, nv;
    fa_sy_chunk(off);                    /* (SYNC) the other FM-1's clock, while this one leads */
    if (!fa_mo_live)
        return;
    due = fa_mo_ms0 + ((fa_mo_blk + off) * 1000u + 22050u) / 44100u;    /* (when these 32 frames are heard) */
    fa_mo_fr += 32u;
    d = (fl_seq_free_tick() - fa_mo_ft) & 0x3FFFFFFF;
    if (d > 4096)                        /* (2.5.1) not the clock gone on, which is a few ticks a chunk: another song in
                                            place of this one, its clock begun again at nothing (fl_seq_init: HOME held
                                            brings the last song back, a song comes from the computer). No tick for
                                            that. Before, it was a clock gone all the way round, 2^30 ticks less the
                                            old one's: 26 million passes of the loop below, and the FM-1 stood still
                                            for five seconds, the computer's port gone with it */
        d = 0;
    fa_mo_ft = fl_seq_free_tick();
    s = fl_seq_starts();
    if (FL.run == 2 && (!fa_mo_run || s != fa_mo_starts)) {     /* from the top: START, and a clock tick on its one */
        if (fa_mo_run)
            fa_mpush(due, 0xFC, 0, 0);
        fa_mpush(due, 0xFA, 0, 0);
        fa_mpush(due, 0xF8, 0, 0);
        if (fa_fol_jump) {               /* (SYNC) a follow that began a little behind the leader's START played the
                                            song's first ticks at once: their clock ticks go out at once too, or what
                                            is clocked from this FM-1 stays that many ticks behind it */
            int32_t k;
            for (k = FL.tick / 40; k > 0; k--)
                fa_mpush(due, 0xF8, 0, 0);
            fa_fol_jump = 0;
        }
        fa_mo_run = 1;
        fa_mo_starts = s;
        fa_mo_acc = fa_mod40(FL.tick);
    } else {
        if (FL.run != 2 && fa_mo_run) {
            fa_mpush(due, 0xFC, 0, 0);
            fa_mo_run = 0;
        }
        for (fa_mo_acc += d; fa_mo_acc >= 40; fa_mo_acc -= 40)  /* (FL_PPQ / 24: a tick every 40 of the song's) */
            fa_mpush(due, 0xF8, 0, 0);
        if (FL.run)                      /* (on the song's grid: its bar lines are on 40s) */
            fa_mo_acc = fa_mod40(FL.tick);
    }
    for (i = 0; i < FL_NDRUM; i++) {
        float v;
        unsigned h = fl_eng_drum_hits(i, &v);
        if (h != fa_dseen[i]) {
            fa_dseen[i] = h;
            fa_mpush(due, 0x99, FA_GM[i], fa_mvel(v));
            fa_doff[i] = fa_mo_fr + 2205u;              /* (50 ms) */
            fa_dheld |= (uint16_t)(1u << i);
        } else if ((fa_dheld >> i & 1u) && (int32_t)(fa_mo_fr - fa_doff[i]) >= 0) {
            fa_mpush(due, 0x89, FA_GM[i], 0);
            fa_dheld &= (uint16_t)~(1u << i);
        }
    }
    nv = fl_eng_nvoice();
    for (i = 0; i < nv && i < FA_NV; i++) {
        int p = 0, n = 0, held;
        uint32_t id = 0;
        float v = 0.0f;
        held = fl_eng_voice(i, &p, &n, &id, &v) && n >= 0 && n < 128;
        if (fa_vh[i] && (!held || p != fa_vp[i] || n != fa_vn[i] || id != fa_vid[i]) && fa_nref[fa_vp[i]][fa_vn[i]] &&
            --fa_nref[fa_vp[i]][fa_vn[i]] == 0)
            fa_mpush(due, 0x80 | FA_MCH[fa_vp[i]], fa_vn[i], 0);
        if (held && (!fa_vh[i] || p != fa_vp[i] || n != fa_vn[i] || id != fa_vid[i])) {
            if (fa_nref[p][n]++ == 0)
                fa_mpush(due, 0x90 | FA_MCH[p], n, fa_mvel(v));
            fa_vp[i] = (uint8_t)p;
            fa_vn[i] = (uint8_t)n;
            fa_vid[i] = id;
        }
        fa_vh[i] = (uint8_t)held;
    }
}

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
    fa_mo_tick(ms);                      /* (2.2) MIDI out: what is due */
    fa_sy_tick();                        /* (SYNC) the clock to the other FM-1: what is due */
}

/* ----------------------------------------------------------------- the sound --- */
#if FA_SY_MEASURE                        /* a measuring build on a real FM-1 makes NO sound, whatever MASTER says or
                                          * the knob is at: its runs are silent ones, and that is not left to a
                                          * volume set from the computer. MASTER 0 is not enough: for the speaker the
                                          * block is made at full level in the very half the chip plays next and
                                          * MASTER comes after, so a block that is late is heard unfinished, at full
                                          * level (FMLOOP 2.6.1's run, 29 Dec). So here the half the chip plays
                                          * next gets nothing but zeros, first of all, and the block is made and
                                          * timed as ever in a buffer nothing plays (app_render below) */
#ifdef PLAT_HOST
static uint8_t fa_mute;                  /* (on a computer the tests hear the sound; one of them sets this) */
#else
#define fa_mute 1
#endif
static void app_render_(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static int32_t aside[2u * FL_SPK_MAXN];
    uint32_t i;
    if (!fa_mute) {
        app_render_(lr, n, master_q12);
        return;
    }
    for (i = 0; i < 2u * n; i++)
        lr[i] = 0;
    if (n <= FL_SPK_MAXN)                /* (the FM-1's block: 256 frames) */
        app_render_(aside, n, master_q12);
}
#define app_render app_render_
static
#endif
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, now = plat_ms(), t0 = plat_ticks24(), d;
    int port, sv;
    float g;
    if (fa_bn.live) {                    /* the bench: are the blocks asked for evenly? */
        d = t0 - fa_bn.t0;
        if (d < fa_bn.gap_min || !fa_bn.gap_min)
            fa_bn.gap_min = d;
        if (d > fa_bn.gap_max)
            fa_bn.gap_max = d;
    }
    fa_bn.t0 = t0;
    fa_bn.live = 1;
    fa_mo_block(now, n);                 /* (2.2) MIDI out: does a computer listen */
    while (plat_midi_in(&pkt, &port)) {  /* a keyboard on USB or the MIDI jack plays the FM-1's own keys, F3 to G5 */
        static uint32_t held;            /* the keys a MIDI note holds down */
        uint32_t st = (pkt >> 8) & 0xF0u, note = (pkt >> 16) & 0x7Fu, vel = (pkt >> 24) & 0x7Fu, ch = (pkt >> 8) & 15u;
        int echo = port == PORT_USB && (ch == 9u || (ch >= 1u && ch <= 3u));   /* (2.2) the band's own channels from
                    the computer: what MIDI out sent coming back (a DAW's track thru), not a keyboard. Keys: 1, 5..16 */
        if (fa_sy_in(pkt))               /* (SYNC) a clock, START, STOP, CONTINUE or SONG POSITION */
            continue;
        if ((st == 0x90u || st == 0x80u) && !echo && note >= FL_KEY0 && note < FL_KEY0 + FL_NKEY) {
            uint32_t f = plat_lock();    /* (the tick writes the same queue) */
            int down = st == 0x90u && vel != 0u;
            fl_seq_key((int)note - FL_KEY0, down, now);
            plat_unlock(f);
            if (down)
                held |= 1u << (note - FL_KEY0);
            else
                held &= ~(1u << (note - FL_KEY0));
        } else if (st == 0xB0u && (note == 120u || note == 123u) && held) {   /* ALL SOUND / NOTES OFF (a DAW's
                                                                             * stop): what MIDI holds is let go */
            uint32_t f = plat_lock(), k;
            for (k = 0; k < FL_NKEY; k++)
                if (held >> k & 1u)
                    fl_seq_key((int)k, 0, now);
            plat_unlock(f);
            held = 0;
        } else if (st == 0xB0u && (note == 11u || note == 121u)) {   /* (2.1) an expression pedal (CC 11) is
                    INTENSITY, as on the VIBE FM: heel the kick alone, toe all of it. RESET ALL CONTROLLERS: all */
            int lv = note == 121u ? FL_INTEN_MAX : (int)((vel * (uint32_t)FL_INTEN_MAX + 63u) / 127u);
            if (lv != fl_seq_intensity()) {      /* (this is the audio flow, as SELECT's turns are) */
                fl_seq_set_intensity(lv);
                fl_seq_say(FL_MSG_INTEN);
            }
        }
    }
    fa_sy_block(t0, n);                  /* (SYNC) follow the clock that came in, or lead */
    g = (float)master_q12 * (1.0f / 4096.0f);
    sv = fa_spk && !plat_usb_audio_rec();
    if ((!sv && !fl_spk_on()) || n > FL_SPK_MAXN)
        fl_seq_render(lr, n, g, now);    /* headphones, a computer recording: as 2.1 made it */
    else {                               /* (2.2) the speaker: its voice, MASTER after it (fl_spk.c) */
        fl_seq_render(lr, n, 1.0f, now);
        fl_spk_block(lr, n, g, sv);
    }
    d = plat_ticks24() - t0;             /* the bench: how long the block took to make */
    if (d > fa_bn.max)
        fa_bn.max = d;
    if (fa_bn.n >> 20)                   /* (nobody has read for a hundred minutes: a new average, the same maxima) */
        fa_bn.n = fa_bn.sum32 = 0;
    fa_bn.sum32 += d >> 5;
    fa_bn.n++;
}
#if FA_SY_MEASURE
#undef app_render
#endif

/* the second core (fl_eng_cores): each chunk of the render hands it the chords' voices and the room */
static int fa_kick(void (*fn)(uint32_t)) { return plat_cpu2_on() && plat_cpu2_run(fn, 0u); }
static int fa_join(void) { return plat_cpu2_wait(); }

void app_overload(void)                  /* audio interrupt: a block took over 90 % of its time */
{
    fa_over_n = fa_over_n + 1u;
    fl_eng_voice_cap(fl_eng_voice_cap_now() - 1);   /* a voice fewer may sound (the oldest let go is cut short) */
}
void app_panic(void) { fl_eng_all_off(-1); }

/* ------------------------------------------------------------------ the song --- */
/* The song (settings, sounds, knobs, the loops of its sections) lives in the flash's data area as two copies; the
 * newer whole one counts. It is written by itself a few seconds after the song stops and all is quiet, and only when it differs from
 * what is there: an erase stops the sound for 8 to 17 ms, so nothing is written while anything sounds. A write is
 * spread over frames (a sector or a kilobyte each) and given up the moment a key or a button is touched; the copy it
 * was writing has no heading yet, so the older one still counts. */
#define FA_SONG_A 0x97000u
#define FA_SONG_B 0xA4000u
#define FA_SONG_OLD_B 0x9C000u           /* where versions 1.0 and 1.1 kept their second copy (their songs were shorter) */
#define FA_SONG_SECTORS 13u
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

/* Quiet, for a write: no voice, no latched arp waiting for its next note, and all that is given out (the echo's repeats
 * and the room's tail too) under -60 dBFS for half a second. Asked every frame */
#define FA_HUSH_MS 500u
static uint32_t fa_heard;                /* when something was last heard */
static int fa_hushed(uint32_t now)
{
    if (fl_eng_voices() || FL.latch || fl_eng_loud() > 0.001f)
        fa_heard = now;
    return now - fa_heard >= FA_HUSH_MS;
}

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
/* The FM-1 starts with a new song (what was played last, by whoever, is not sprung on the player); the newest song in
 * the flash is kept and comes back with HOME held while the song has no loops (FL.want_last). A song with no loops is
 * never written, so the kept one stays until something new is played */
static void fa_song_find(void)
{
    static const uint32_t AT[3] = {FA_SONG_A, FA_SONG_B, FA_SONG_OLD_B};
    fa_head h, best = {0, 0, 0, 0};
    uint32_t base = 0;
    int i;
    for (i = 0; i < 3; i++)              /* the newest whole one, wherever it is */
        if (fa_song_at(AT[i], &h) && (!base || (int32_t)(h.seq - best.seq) > 0)) {
            base = AT[i];
            best = h;
        }
    if (!base)
        return;
    fa_sv.have = 1;                      /* (the next write goes beside it, numbered after it) */
    fa_sv.cur = base;
    fa_sv.seq = best.seq;
    fa_sv.crc_saved = best.crc;
}
static int fa_song_load(void)            /* the kept song in place of the one that plays (HOME held, nothing in it) */
{
    fa_head h;
    uint32_t f, now = FL.now_ms;
    int ok;
    if (!fa_sv.have || !fa_song_at(fa_sv.cur, &h))
        return 0;
    f = plat_lock();                     /* (the audio interrupt plays the song) */
    fl_eng_all_off(-1);
    fl_seq_init();
    fl_seq_latency(FA_LATENCY_MS);
    ok = fl_seq_load(plat_data(fa_sv.cur) + sizeof h, (int)h.len) > 0;
    if (!ok) {                           /* not a song this version reads: a new one */
        fl_seq_init();
        fl_seq_latency(FA_LATENCY_MS);
    }
    FL.now_ms = now;                     /* (the clock goes on: LAST SONG BACK is stamped now, not at 0, so the
                                            screen shows it and the reader says it) */
    plat_unlock(f);
    return ok;
}
static void fa_song_step(uint32_t now, uint32_t held, int hushed)
{
    fa_head h;
    uint32_t n;
    if (held || FL.run || FL.keys_down || (fa_sv.state != SV_IDLE && fl_eng_voices())) {
                                         /* touched or playing: not now. (A key from MIDI is not on the panel: what the
                                            player holds, and anything sounding once a write has begun, count too) */
        fa_sv.state = SV_IDLE;
        fa_sv.checked = 0;
        fa_sv.touched = now;
        return;
    }
    switch (fa_sv.state) {
    case SV_IDLE:                        /* (still sounding: the next frame asks again) */
        if (fa_sv.checked || now - fa_sv.touched < FA_QUIET_MS || !hushed)
            return;
        fa_sv.checked = 1;
        n = (uint32_t)fl_seq_save(fa_song, (int)sizeof fa_song);
        if (!n)
            return;
        fa_sv.len = n;
        fa_sv.crc = fa_crc(fa_song, n);
        if (fa_sv.have && fa_sv.crc == fa_sv.crc_saved)
            return;                      /* the flash has this song already */
        if (!fl_seq_has_loops())
            return;                      /* (a song with no loops: nothing worth a write, and the kept one stays) */
        /* never the copy that counts, nor over it: a song at A can reach as far as the old second copy */
        fa_sv.dst = fa_sv.have && fa_sv.cur != FA_SONG_B ? FA_SONG_B : FA_SONG_A;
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

/* ------------------------------------------------------------- the user arps --- */
/* U1..U8 (ARP held, SAVE: fl_seq.h) are the machine's, shared by every song: beside the song, two copies of a sector
 * each, the newer whole one counting. Written as the song is: when all has been quiet a while (an erase stops the
 * sound), only when they changed, a step a frame, given up when the panel is touched */
#define FA_BANK_A 0xB1000u
#define FA_BANK_B 0xB2000u
#define FA_BANK_MAGIC 0x31424C46u        /* "FLB1" */
_Static_assert(FA_BANK_A == FA_SONG_B + FA_SONG_SECTORS * 4096u && FA_BANK_B + 4096u <= 0xDC000u,
               "the user arps beside the song, below the store");
_Static_assert(FL_BANK_MAX + sizeof(fa_head) <= 4096u, "the user arps fit a sector");
static uint8_t fa_bank[FL_BANK_MAX];
static struct {
    uint8_t state, have;
    uint32_t cur, seq, gen, wgen;        /* the copy that counts; the bank's count of changes it holds, and the one
                                            being written */
    uint32_t dst, len, crc;
    uint32_t saves, fails;
} fa_bk;
static int fa_bank_at(uint32_t base, fa_head *h)
{
    const uint8_t *p = plat_data(base);
    if (!p)
        return 0;
    memcpy(h, p, sizeof *h);
    return h->magic == FA_BANK_MAGIC && h->len >= 4u && h->len <= FL_BANK_MAX && fa_crc(p + sizeof *h, h->len) == h->crc;
}
static void fa_bank_find(void)           /* the newest whole bank, into the player's (none: empty slots) */
{
    static const uint32_t AT[2] = {FA_BANK_A, FA_BANK_B};
    fa_head h, best = {0, 0, 0, 0};
    uint32_t base = 0;
    int i;
    fa_bk.gen = fl_bank_gen;
    for (i = 0; i < 2; i++)
        if (fa_bank_at(AT[i], &h) && (!base || (int32_t)(h.seq - best.seq) > 0)) {
            base = AT[i];
            best = h;
        }
    if (!base)
        return;
    fa_bk.have = 1;                      /* (the next write goes beside it, numbered after it, even when this version
                                            cannot read it: numbered below it, it would count again after a restart) */
    fa_bk.cur = base;
    fa_bk.seq = best.seq;
    fl_seq_bank_load(plat_data(base) + sizeof h, (int)best.len);
}
static void fa_bank_step(uint32_t now, uint32_t held, int hushed)
{
    fa_head h;
    if (held || FL.run || FL.keys_down || fa_sv.state != SV_IDLE || now - fa_sv.touched < FA_QUIET_MS || !hushed) {
        fa_bk.state = SV_IDLE;           /* (the song first; then quiet, as for it) */
        return;
    }
    switch (fa_bk.state) {
    case SV_IDLE:
        if (fa_bk.gen == fl_bank_gen)
            return;
        fa_bk.wgen = fl_bank_gen;        /* (what is written: the bank as it is now) */
        fa_bk.len = (uint32_t)fl_seq_bank_save(fa_bank, (int)sizeof fa_bank);
        if (!fa_bk.len)
            return;
        fa_bk.crc = fa_crc(fa_bank, fa_bk.len);
        fa_bk.dst = fa_bk.have && fa_bk.cur == FA_BANK_A ? FA_BANK_B : FA_BANK_A;
        fa_bk.state = SV_ERASE;
        return;
    case SV_ERASE:
        lcd_sync();
        if (plat_data_erase(fa_bk.dst)) {
            fa_bk.state = SV_IDLE;
            fa_bk.fails++;
            return;
        }
        fa_bk.state = SV_WRITE;
        return;
    case SV_WRITE:
        lcd_sync();
        if (plat_data_write(fa_bk.dst + sizeof h, fa_bank, fa_bk.len)) {
            fa_bk.state = SV_IDLE;
            fa_bk.fails++;
            return;
        }
        fa_bk.state = SV_HEAD;
        return;
    default:
        h.magic = FA_BANK_MAGIC;
        h.seq = fa_bk.seq + 1u;
        h.len = fa_bk.len;
        h.crc = fa_bk.crc;
        fa_bk.state = SV_IDLE;
        lcd_sync();
        if (plat_data_write(fa_bk.dst, &h, sizeof h) || !fa_bank_at(fa_bk.dst, &h)) {
            fa_bk.fails++;
            return;
        }
        fa_bk.have = 1;
        fa_bk.cur = fa_bk.dst;
        fa_bk.seq = h.seq;
        fa_bk.gen = fa_bk.wgen;
        fa_bk.saves++;
        return;
    }
}

/* -------------------------------------------------- the computer's files (2.2) --- */
/* With fm1-base's companion services (fm1.toml companion = true) a computer keeps the song and the user arps as files
 * (the companion page's "Back up all", tools/fm1_companion.py get / put): "song" is the kept song as the flash holds it
 * (what HOME held brings back: written by itself a few seconds after the song stops and all is quiet), "arps" is
 * U1..U8. Each is the bytes after its copy's head (a song begins FLS1, the arps UB). A file from the computer goes into
 * the copy that does not count, as a save does (each sector erased as the data reaches it, the head written last,
 * after the data was read back and checked), so a cable pulled half way leaves the old one counting; then it is what
 * plays (the song in place of the one that played, as with HOME held; the arps in the slots) and the screen says
 * so. Written only while nothing plays or sounds (an erase stops the sound for a moment); read any time */
#define FA_CF_GIVE_UP_MS 20000u          /* a write that stopped coming this long: given up */
static struct {
    uint8_t on, file;                    /* a computer's write under way; its file (0 the song, 1 the arps) */
    uint32_t dst, end, size, t;          /* the copy written; erased up to; its bytes; when the last of it came */
} fa_cf;
static uint32_t fa_cf_len(int file)      /* the file's bytes as the copy that counts has them (0: none) */
{
    const uint8_t *p = plat_data(file ? fa_bk.cur : fa_sv.cur);
    fa_head h;
    if (!(file ? fa_bk.have : fa_sv.have) || !p)
        return 0;
    memcpy(&h, p, sizeof h);
    return h.len <= (file ? FL_BANK_MAX : FL_SONG_MAX) ? h.len : 0u;
}
int app_file(uint32_t i, plat_file_info_t *f)
{
    if (i > 1u)
        return -1;
    f->name = i ? "arps" : "song";
    f->kind = i ? PLAT_FK_BANK : PLAT_FK_PROJECT;
    f->flags = PLAT_FF_READ | PLAT_FF_WRITE;
    f->size = fa_cf_len((int)i);
    f->room = i ? FL_BANK_MAX : FL_SONG_MAX;
    return 0;
}
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    uint32_t len = i <= 1u ? fa_cf_len((int)i) : 0u;
    const uint8_t *p = len ? plat_data((i ? fa_bk.cur : fa_sv.cur) + sizeof(fa_head)) : 0;
    if (!p || off > len || n > len - off)
        return -1;
    memcpy(dst, p + off, n);
    return 0;
}
int app_file_busy(void) { return FL.run || FL.keys_down || !fa_hushed(plat_ms()); }
int app_file_begin(uint32_t i, uint32_t size)
{
    fa_cf.on = 0;
    if (i > 1u || size < (i ? 4u : 16u) || size > (i ? FL_BANK_MAX : FL_SONG_MAX))
        return -1;
    fa_sv.state = fa_bk.state = SV_IDLE; /* (the app's own write gives way, and starts again later) */
    fa_sv.checked = 0;
    fa_cf.dst = i ? (fa_bk.have && fa_bk.cur == FA_BANK_A ? FA_BANK_B : FA_BANK_A)
                  : (fa_sv.have && fa_sv.cur != FA_SONG_B ? FA_SONG_B : FA_SONG_A);   /* (never the one that counts) */
    lcd_sync();                          /* (the screen's transfer has ended) */
    if (plat_data_erase(fa_cf.dst))      /* its first sector (the head's) now, the others as the data reaches them */
        return -1;
    fa_cf.end = fa_cf.dst + 4096u;
    fa_cf.file = (uint8_t)i;
    fa_cf.size = size;
    fa_cf.t = plat_ms();
    fa_cf.on = 1;
    return 0;
}
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n)
{
    uint32_t at = fa_cf.dst + sizeof(fa_head) + off;
    if (!fa_cf.on || i != fa_cf.file || off > fa_cf.size || n > fa_cf.size - off)
        return -1;
    while (fa_cf.end < at + n) {
        lcd_sync();
        if (plat_data_erase(fa_cf.end)) {
            fa_cf.on = 0;
            return -1;
        }
        fa_cf.end += 4096u;
    }
    lcd_sync();
    if (n && plat_data_write(at, src, n)) {
        fa_cf.on = 0;
        return -1;
    }
    fa_cf.t = plat_ms();
    return 0;
}
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc)
{
    fa_head h;
    const uint8_t *p = plat_data(fa_cf.dst + sizeof h);
    uint32_t f;
    int ok;
    if (!fa_cf.on || i != fa_cf.file || size != fa_cf.size || !p)
        return -1;
    fa_cf.on = 0;
    if (fa_crc(p, size) != crc ||        /* (what the flash holds; and FMLOOP's) */
        (i ? p[0] != 'U' || p[1] != 'B' : p[0] != 'F' || p[1] != 'L' || p[2] != 'S' || p[3] != '1'))
        return -1;
    h.magic = i ? FA_BANK_MAGIC : FA_SONG_MAGIC;
    h.seq = (i ? fa_bk.seq : fa_sv.seq) + 1u;
    h.len = size;
    h.crc = crc;
    lcd_sync();
    if (plat_data_write(fa_cf.dst, &h, sizeof h) || !(i ? fa_bank_at(fa_cf.dst, &h) : fa_song_at(fa_cf.dst, &h)))
        return -1;
    if (i) {                             /* the arps: in the slots */
        fa_bk.have = 1;
        fa_bk.cur = fa_cf.dst;
        fa_bk.seq = h.seq;
        f = plat_lock();
        fl_seq_bank_load(p, (int)size);
        plat_unlock(f);
        fa_bk.gen = fl_bank_gen;         /* (the slots are what the flash holds: nothing to write) */
        ok = 1;
    } else {                             /* the song: in place of the one that played */
        fa_sv.have = 1;
        fa_sv.cur = fa_cf.dst;
        fa_sv.seq = h.seq;
        fa_sv.crc_saved = h.crc;
        fa_sv.checked = 0;
        ok = fa_song_load();
        FL.last_song = 1;
    }
    FL.msg_fx = (uint8_t)i;
    fl_seq_say(ok ? FL_MSG_FROMPC : FL_MSG_NOUNDO);
    return 0;
}
int app_file_delete(uint32_t i) { (void)i; return -1; }   /* (neither may be deleted: the flags say so) */

/* ------------------------------------------------------------------ the start --- */
void app_init(void)
{
    fa_ready = 0;
    fl_eng_init();
    if (plat_cpu2_set(1) == 0) {         /* the second core: else one core makes it all, the same sound */
        fa_two = 1;
        fl_eng_cores(fa_kick, fa_join);
    }
    fl_seq_init();
    fa_mo_live = 0;                      /* (2.2) MIDI out: from nothing, at the first block */
    fa_mq_r = fa_mq_w;
    fl_seq_chunk = fa_mo_chunk;
    fa_sy_init();                        /* (SYNC) no clock followed yet */
    fl_seq_latency(FA_LATENCY_MS);
    fl_seq_set_intensity(FL_INTEN_MAX);  /* (2.1) all of the band at power-on: INTENSITY is not kept with the song */
    fl_seq_band_offer();                 /* its first PLAY: the band */
    fa_song_find();                      /* a new song; the one left kept, to be brought back */
    fa_bank_find();                      /* the user arps */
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

/* ------------------------------------------------------- the screen reader --- */
/* A screen reader on the computer (fm1-reader) says what the screen says. FMLOOP's screen is a picture, so the words
 * are made here: each word the player puts on the screen, the part that is chosen, a recording as it starts and
 * stops, a knob as it settles, an effect, a chord played by hand, the setup page's row; and where everything stands
 * when a reader starts to listen or asks. Nothing is built while no reader listens. */
static const char *const FA_PART[FL_NPART] = {"DRUMS", "BASS", "CHORDS", "LEAD"};
typedef struct {
    char t[242];                         /* (a SAY is 240 characters at most, fm1-base's ANN_MAX: one more, and a text
                                            too long is cut there at a word) */
    uint32_t n;
} fa_txt;
static void fa_ts(fa_txt *t, const char *s)
{
    while (s && *s && t->n + 1u < sizeof t->t)
        t->t[t->n++] = *s++;
    t->t[t->n] = 0;
}
static void fa_ti(fa_txt *t, int v)
{
    char d[12];
    int n = 0;
    if (v < 0) {
        fa_ts(t, "-");
        v = -v;
    }
    do {
        d[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n && t->n + 1u < sizeof t->t)
        t->t[t->n++] = d[--n];
    t->t[t->n] = 0;
}
static int fa_knob32(int part, int k) { return (int)(fl_eng_knob_now(part, k) * 32.0f + 0.5f); }
static uint32_t fa_text_sum(const char *s)
{
    uint32_t h = 5381u;
    while (*s)
        h = h * 33u + (uint8_t)*s++;
    return h;
}
static struct {
    uint8_t known, part, run, rec, setup, row, knob[4], level[FL_NPART], imp[FL_NPART];
    uint8_t fx_focus, fx_type, fx_v[FL_NFXP];    /* the effect key held, what it holds, its three values */
    uint8_t space_row, space_pre, space[FL_NSPV];   /* SPACE: the row, the space, the values, as said */
    uint16_t fx;
    uint32_t msg_ms, set_sum, chord_sum;
    uint32_t ed_sum[4];                 /* the note editor's four values, as said */
} fa_sp;
static void fa_speak_part(fa_txt *t, int part)       /* "BASS, TRI BASS" */
{
    fa_ts(t, FA_PART[part]);
    fa_ts(t, ", ");
    fa_ts(t, fl_eng_patch_name(part, fl_eng_patch_now(part)));
    if (FL.tr[part].mute)
        fa_ts(t, ", ASLEEP");
}
static void fa_speak_row(fa_txt *t)                  /* "SCALE MINOR" (on the DICE page "HOLD 2 TIMES ROUND") */
{
    char buf[24];
    fa_ts(t, fl_seq_set_name(fl_seq_row()));
    fa_ts(t, " ");
    fa_ts(t, fl_seq_set_value(fl_seq_row(), buf));
}
static void fa_speak_sprow(fa_txt *t, int r)         /* "TONE AND MOTION: ECHO TONE 5, WOBBLE 0, DUCK 0, ROOM TONE 5" */
{
    static const char *const ROW[4] = {"ECHO AND ROOM", "TONE AND MOTION", "ECHO SENDS", "ROOM SENDS"};   /* (as on
                                                                                                    the screen) */
    char buf[16];
    int i;
    fa_ts(t, ROW[r & 3]);
    for (i = 0; i < 4; i++) {
        fa_ts(t, i ? ", " : ": ");
        fa_ts(t, fl_seq_set_name(FL_NSET + FL_NDICE + (r & 3) * 4 + i));
        fa_ts(t, " ");
        fa_ts(t, fl_seq_set_value(FL_NSET + FL_NDICE + (r & 3) * 4 + i, buf));
    }
}
static void fa_speak_all(fa_txt *t)                  /* where everything stands */
{
    int p, any = 0;
    fa_ts(t, APP_NAME ". ");
    if (FL.setup == 3) {                 /* SPACE: the space, the row the knobs turn, the rest of its eight settings
                                            (all of it is more than a SAY holds: what this page is for, first) */
        fa_ts(t, "SPACE ");
        fa_ts(t, fl_seq_space_pre(FL.space_pre));
        fa_ts(t, ". ");
        fa_speak_sprow(t, FL.space_row);
        fa_ts(t, ". ");
        for (p = 0; p < FL_NSPACE / 4; p++)
            if (p != FL.space_row) {
                fa_speak_sprow(t, p);
                fa_ts(t, ". ");
            }
    } else if (FL.setup == 2) {          /* DICE: the row, and how far each part improvises */
        fa_ts(t, "DICE. ");
        fa_speak_row(t);
        fa_ts(t, ". IMPROVISE");
        for (p = 0; p < FL_NPART; p++) {
            fa_ts(t, p ? ", " : " ");
            fa_ts(t, FA_PART[p]);
            fa_ts(t, " ");
            fa_ti(t, FL.imp[p]);
        }
        fa_ts(t, ". ");
    } else if (FL.setup) {               /* (the setup page's own two lines too: the load is on no other page) */
        fa_ts(t, "SETUP. LOAD ");
        fa_ti(t, (int)plat_cpu_pct());
        fa_ts(t, " PERCENT, ");
        fa_ti(t, fl_eng_voices());
        fa_ts(t, " VOICES, ");
        fa_ti(t, (int)(plat_xruns() + fa_over_n));
        fa_ts(t, " LATE BLOCKS. ");
        fa_speak_row(t);
        fa_ts(t, ". ");
    }
    fa_speak_part(t, FL.part);
    fa_ts(t, ". ");
    fa_ts(t, FL.rec ? (FL.run == 1 ? "COUNTING IN" : "RECORDING") : FL.run ? "PLAYING" : "STOPPED");
    fa_ts(t, ". SECTION ");
    {
        char sec[2] = {(char)('A' + FL.sec), 0}, src[2] = {(char)('A' + fl_seq_sec_src()), 0};
        fa_ts(t, sec);
        if (sec[0] != src[0]) {
            fa_ts(t, ", THE SAME AS ");
            fa_ts(t, src);
        }
    }
    fa_ts(t, ". ");
    fa_ti(t, FL.tempo);
    fa_ts(t, " BPM");
    if (FL.meter) {                      /* (said only when it is not four in a bar) */
        fa_ts(t, ", IN ");
        fa_ts(t, fl_meter_get(FL.meter)->name);
    }
    if (fl_seq_intensity() < FL_INTEN_MAX) {     /* (said only when the band is thinned) */
        fa_ts(t, ", INTENSITY ");
        fa_ts(t, fl_seq_intensity_name(fl_seq_intensity()));
    }
    fa_ts(t, ". KEY ");
    fa_ts(t, fl_key_name(FL.key));
    fa_ts(t, " ");
    fa_ts(t, fl_scale_name(FL.scale));
    fa_ts(t, ". ");
    if (fl_prog_get(FL.prog)->n) {
        fa_ts(t, "PROGRESSION ");
        fa_ts(t, fl_prog_get(FL.prog)->name);
        fa_ts(t, ". ");
    }
    for (p = 0; p < FL_NPART; p++)
        if (FL.tr[p].bars) {
            fa_ts(t, any++ ? ", " : "LOOPS: ");
            fa_ts(t, FA_PART[p]);
            fa_ts(t, " ");
            fa_ti(t, FL.tr[p].bars);
            fa_ts(t, FL.tr[p].bars == 1 ? " BAR" : " BARS");
        }
    fa_ts(t, any ? "." : "NO LOOPS YET.");
    for (p = 0, any = 0; p < FL_NFXKEY; p++)             /* the effects that are locked on */
        if (FL.fx_latch >> p & 1u) {
            char nb[12];
            fa_ts(t, any++ ? ", " : " LOCKED: ");
            fa_ts(t, fl_seq_fx_label(p, nb));
        }
    if (any)
        fa_ts(t, ".");
}
/* two of SOLO's values are written short to fit the screen: said, they are whole */
static const char *fa_fx_word(int type, int k, int v, char *buf)
{
    if (type == FL_FX_SOLO && k == 0 && v == 4)
        return "DRUMS AND BASS";
    if (type == FL_FX_SOLO && k == 0 && v == 5)
        return "CHORDS AND LEAD";
    return fl_eng_fx_val(type, k, v, buf);
}
static void fa_speak(uint32_t now)
{
    fa_txt t;
    char buf[24];
    int i, part = FL.part, said = 0, all;
    uint16_t fx = (uint16_t)(FL.fx_held | FL.fx_latch);
    uint32_t sum;
    t.n = 0;
    t.t[0] = 0;
    if (!ann_on()) {
        fa_sp.known = 0;
        ann_tick(now);
        return;
    }
    all = ann_where() || !fa_sp.known;
    if (all) {
        fa_speak_all(&t);
        ann_say(t.t, 0, ANN_NOW);
    } else {
        if (FL.msg && FL.msg_ms != fa_sp.msg_ms) {   /* a word the player has just put on the screen */
            const char *m = fl_seq_msg_text(buf);
            if (FL.msg == FL_MSG_SOUND || FL.msg == FL_MSG_STYLE || FL.msg == FL_MSG_SVAL || FL.msg == FL_MSG_MUTE ||
                FL.msg == FL_MSG_LOOP || FL.msg == FL_MSG_WIPED) {              /* (the screen shows which part: the reader is told) */
                fa_ts(&t, FA_PART[FL.msg_part & 3]);
                fa_ts(&t, " ");
            }
            fa_ts(&t, m);
            if (FL.msg == FL_MSG_NEWBAND) {      /* (2.2) and what it brought, or that it waits for its bar line */
                char wb[32];
                fa_ts(&t, fl_seq_band_waits() ? ", FROM THE NEXT BAR" : ". ");
                if (!fl_seq_band_waits())
                    fa_ts(&t, fl_seq_band_what(wb));
            }
            if (FL.msg == FL_MSG_TEMPO || FL.msg == FL_MSG_SOUND || FL.msg == FL_MSG_PROG || FL.msg == FL_MSG_FXSWAP ||
                FL.msg == FL_MSG_STYLE || FL.msg == FL_MSG_SVAL || FL.msg == FL_MSG_INTEN)
                ann_later(t.t, ANN_NOW, 250u, now);  /* (a knob being turned: the value it settles on) */
            else
                ann_say(t.t, 0, ANN_NOW);
            said = 1;
        }
        if (part != fa_sp.part && !said) {
            fa_speak_part(&t, part);
            ann_say(t.t, 0, ANN_NOW);
            said = 1;
        }
        if ((FL.rec != fa_sp.rec || FL.run != fa_sp.run) && !said) {
            if (FL.rec && !fa_sp.rec) {
                fa_ts(&t, FL.run == 1 ? "COUNT IN, THEN RECORD " : "RECORD ");
                fa_ts(&t, FA_PART[part]);
            } else if (!FL.rec && fa_sp.rec && FL.run)
                fa_ts(&t, "RECORD OFF");
            else if (!FL.run)
                fa_ts(&t, "STOPPED");
            else if (!fa_sp.run)
                fa_ts(&t, "PLAYING");
            ann_say(t.t, 0, ANN_NOW);                /* (nothing to say: ann_say leaves an empty text alone) */
            said = 1;
        }
        if (FL.setup != fa_sp.setup && !said) {
            if (FL.setup == 3) {
                fa_ts(&t, "SPACE ");
                fa_ts(&t, fl_seq_space_pre(FL.space_pre));
                fa_ts(&t, ". ");
                fa_speak_sprow(&t, FL.space_row);
            } else if (FL.setup) {
                fa_ts(&t, FL.setup == 2 ? "DICE. " : "SETUP. ");
                fa_speak_row(&t);
            } else
                fa_ts(&t, "MAIN PAGE");
            ann_say(t.t, 0, ANN_NOW);
            said = 1;
        }
        if (FL.setup == 3 && !said) {    /* SPACE: SELECT a row, PRESETS a space, a knob its value */
            int n = 0;
            for (i = 0; i < FL_NSPV; i++)
                n += FL.space[i] != fa_sp.space[i];
            if (FL.space_row != fa_sp.space_row)
                fa_speak_sprow(&t, FL.space_row);
            else if (n == 1 && FL.space[FL.space_k] != fa_sp.space[FL.space_k]) {
                fa_speak_row(&t);
                if (FL.space_pre != fa_sp.space_pre && FL.space_pre < FL_NSPPRE) {  /* (turned back to a space) */
                    fa_ts(&t, ", SPACE ");
                    fa_ts(&t, fl_seq_space_pre(FL.space_pre));
                }
            } else if (n || FL.space_pre != fa_sp.space_pre) {
                fa_ts(&t, "SPACE ");
                fa_ts(&t, fl_seq_space_pre(FL.space_pre));
            }
            if (t.n) {
                ann_later(t.t, ANN_NOW, 200u, now);
                said = 1;
            }
        }
        if (FL.setup && FL.setup != 3 && !said) {
            sum = fa_text_sum(fl_seq_set_value(fl_seq_row(), buf));
            if (fl_seq_row() != fa_sp.row || sum != fa_sp.set_sum) {
                fa_speak_row(&t);
                ann_later(t.t, ANN_NOW, 200u, now);
                said = 1;
            }
        }
        if ((fx & ~fa_sp.fx) && !said) {             /* an effect that has just come on */
            for (i = 0; i < FL_NFXKEY; i++)
                if ((fx & ~fa_sp.fx) >> i & 1u) {
                    fa_ts(&t, t.n ? ", " : "");
                    fa_ts(&t, fl_seq_fx_label(i, buf));
                }
            ann_say(t.t, 0, ANN_NOW);
            said = 1;
        }
        if (FL.fx_focus && FL.fx_focus == fa_sp.fx_focus && FL.fx_slot[FL.fx_focus - 1].type == fa_sp.fx_type && !said) {
            const fl_fxslot *sl = &FL.fx_slot[FL.fx_focus - 1];      /* a knob of the effect key held: "CUTOFF 12" */
            for (i = 0; i < FL_NFXP && !said; i++)
                if (sl->v[i] != fa_sp.fx_v[i]) {
                    fa_ts(&t, fl_eng_fx_def(sl->type)->p[i].name);
                    fa_ts(&t, " ");
                    fa_ts(&t, fa_fx_word(sl->type, i, sl->v[i], buf));
                    ann_later(t.t, ANN_NOW, 250u, now);
                    said = 1;
                }
        }
        if (FL.edit && !FL.setup)                    /* the note editor: the value that moved, "START 2.3.1" */
            for (i = 0; i < 4 && !said; i++) {
                uint32_t es = fa_text_sum(fl_seq_edit_value(i, buf));
                if (es != fa_sp.ed_sum[i]) {
                    fa_sp.ed_sum[i] = es;
                    fa_ts(&t, fl_seq_edit_name(i));
                    fa_ts(&t, " ");
                    fa_ts(&t, fl_seq_edit_value(i, buf));
                    ann_later(t.t, ANN_NOW, 250u, now);
                    said = 1;
                }
            }
        if (part == fa_sp.part && !said)             /* a knob: the value it settles on */
            for (i = 0; i < 4 && !said; i++) {
                if (FL.setup == 2 && FL.imp[i] != fa_sp.imp[i]) {    /* DICE: "LEAD IMPROVISE 3" */
                    fa_ts(&t, FA_PART[i]);
                    fa_ts(&t, " IMPROVISE ");
                    fa_ti(&t, FL.imp[i]);
                    ann_later(t.t, ANN_NOW, 250u, now);
                    said = 1;
                } else if ((FL.fx_layer || FL.setup == 1) && !FL.fx_focus && FL.level[i] != fa_sp.level[i]) {
                    fa_ts(&t, FA_PART[i]);
                    fa_ts(&t, " LEVEL ");
                    fa_ti(&t, FL.level[i]);
                    ann_later(t.t, ANN_NOW, 250u, now);
                    said = 1;
                } else if (!FL.fx_layer && !FL.setup && fa_knob32(part, i) != fa_sp.knob[i]) {
                    fa_ts(&t, fl_eng_knob_name(part, i));
                    fa_ts(&t, " ");
                    if (fl_eng_knob_word(part, i))
                        fa_ts(&t, fl_eng_knob_word(part, i));
                    else
                        fa_ti(&t, fa_knob32(part, i));
                    ann_later(t.t, ANN_NOW, 250u, now);
                    said = 1;
                }
            }
        sum = FL.chord_on && FL.chord_live ? fa_text_sum(FL.chord.name) : 0u;
        if (sum && sum != fa_sp.chord_sum && !said)  /* a chord played by hand (the progression's are not read out) */
            ann_later(FL.chord.name, ANN_NOW, 120u, now);
        fa_sp.chord_sum = sum;
    }
    fa_sp.known = 1;
    fa_sp.part = (uint8_t)part;
    fa_sp.run = FL.run;
    fa_sp.rec = FL.rec;
    fa_sp.setup = FL.setup;
    fa_sp.row = (uint8_t)fl_seq_row();
    fa_sp.set_sum = FL.setup ? fa_text_sum(fl_seq_set_value(fl_seq_row(), buf)) : 0u;
    fa_sp.space_row = FL.space_row;
    fa_sp.space_pre = FL.space_pre;
    memcpy(fa_sp.space, FL.space, sizeof fa_sp.space);
    fa_sp.msg_ms = FL.msg_ms;
    fa_sp.fx = fx;
    fa_sp.fx_focus = FL.fx_focus;
    if (FL.fx_focus) {
        fa_sp.fx_type = FL.fx_slot[FL.fx_focus - 1].type;
        for (i = 0; i < FL_NFXP; i++)
            fa_sp.fx_v[i] = FL.fx_slot[FL.fx_focus - 1].v[i];
    }
    for (i = 0; i < 4; i++) {
        fa_sp.knob[i] = (uint8_t)fa_knob32(part, i);
        fa_sp.level[i] = FL.level[i];
        fa_sp.imp[i] = FL.imp[i];
    }
    ann_tick(now);
}

/* ----------------------------------------------------------------- the bench --- */
/* The development readout (fm1-base: F0 7D 4C 47 F7 over USB-MIDI is answered a line a frame) ends with these lines,
 * 40 characters at most each. They are measurements of this FM-1, not of a model: how long a block of sound takes to
 * make against the 5805 microseconds it has, how evenly the blocks are asked for, and what went wrong. The averages
 * and the extremes start again with every readout, so "play something, then read" measures that something. */
void app_log(void (*line)(const char *t))
{
    fa_txt t;
    uint32_t f = plat_lock(), n = fa_bn.n, sum32 = fa_bn.sum32, mx = fa_bn.max, g0 = fa_bn.gap_min, g1 = fa_bn.gap_max;
    uint32_t vmax = fa_bn.voices_max, pmax = fa_bn.pct_max;
    fa_bn.n = fa_bn.sum32 = fa_bn.max = fa_bn.gap_min = fa_bn.gap_max = fa_bn.voices_max = fa_bn.pct_max = 0;
    plat_unlock(f);
    t.n = 0;
    fa_ts(&t, "fmloop ");
#ifdef APP_VERSION
    fa_ts(&t, APP_VERSION);
#endif
    fa_ts(&t, " load ");
    fa_ti(&t, (int)plat_cpu_pct());
    fa_ts(&t, " peak ");
    fa_ti(&t, (int)pmax);
    fa_ts(&t, " lim ");                              /* (2.5) the lowest the master's limiter went, in thousandths */
    fa_ti(&t, fl_eng_limit());
    line(t.t);
    t.n = 0;
    fa_ts(&t, "block us avg ");                      /* (a 32nd of a tick is 4/3 of a microsecond) */
    fa_ti(&t, n ? (int)(sum32 / n * 4u / 3u) : 0);
    fa_ts(&t, " max ");
    fa_ti(&t, (int)(mx / PLAT_TICKS_PER_US));
    fa_ts(&t, " n ");
    fa_ti(&t, (int)n);
    line(t.t);
    t.n = 0;
    fa_ts(&t, "gap us min ");
    fa_ti(&t, (int)(g0 / PLAT_TICKS_PER_US));
    fa_ts(&t, " max ");
    fa_ti(&t, (int)(g1 / PLAT_TICKS_PER_US));
    line(t.t);
    t.n = 0;
    fa_ts(&t, "voices ");
    fa_ti(&t, fl_eng_voices());
    fa_ts(&t, " peak ");
    fa_ti(&t, (int)vmax);
    fa_ts(&t, " late ");
    fa_ti(&t, (int)plat_xruns());
    fa_ts(&t, " over ");
    fa_ti(&t, (int)fa_over_n);
    line(t.t);
    t.n = 0;
    fa_ts(&t, "cores ");
    fa_ti(&t, fa_two && plat_cpu2_on() ? 2 : 1);
    fa_ts(&t, " cap ");                              /* the voices that may sound (fewer: some were shed) */
    fa_ti(&t, fl_eng_voice_cap_now());
    fa_ts(&t, " off ");                              /* why the second core stopped (0: it runs, or never ran) */
    fa_ti(&t, plat_cpu2_gave_up());
    fa_ts(&t, " bad ");
    fa_ti(&t, (int)plat_cpu2_bad());
    fa_ts(&t, " stack ");
    fa_ti(&t, (int)plat_cpu2_stack());
    line(t.t);
    t.n = 0;
    fa_ts(&t, "song saves ");
    fa_ti(&t, (int)fa_sv.saves);
    fa_ts(&t, " fails ");
    fa_ti(&t, (int)fa_sv.fails);
    fa_ts(&t, " run ");
    fa_ti(&t, FL.run);
    fa_ts(&t, " lat ");
    fa_ti(&t, FL.lat_ms);
    line(t.t);
    fa_sy_log(line);                     /* (SYNC) the link, the clock followed, how close */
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
    int e, hushed;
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
    b = plat_cpu_pct();
    if (b > fa_bn.pct_max)
        fa_bn.pct_max = b;
    if ((uint32_t)fl_eng_voices() > fa_bn.voices_max)
        fa_bn.voices_max = (uint32_t)fl_eng_voices();
    fl_view_stats((int)b, (int)(plat_xruns() + fa_over_n));
    fl_eng_width(plat_headphones() == 0 ? FA_SPEAKER_WIDTH : 1.0f);   /* the sides: all of them in headphones */
    fa_spk = (uint8_t)(plat_headphones() == 0);   /* (2.2) the speaker's voice (not before the jack is read) */
    if (now - fa_calm_t >= 3000u) {      /* voices shed under load come back, one every 3 s, when there is room */
        fa_calm_t = now;
        if (fl_eng_voice_cap_now() < fl_eng_nvoice() && b < 65u) {
            uint32_t f = plat_lock();    /* (app_overload lowers it in the audio interrupt) */
            fl_eng_voice_cap(fl_eng_voice_cap_now() + 1);
            plat_unlock(f);
        }
    }
    fl_view_tick(now);
    for (b = 0; b < FL_NBAND; b++)
        if (fl_view_dirty((int)b)) {
            lcd_sync();                  /* the band sent last has left the buffer */
            fl_view_draw((int)b, fa_px);
            lcd_blit(0, FL_BANDS[b].y, FL_VIEW_W, FL_BANDS[b].h, fa_px);
        }
    fa_speak(now);
    fa_sy_frame(now);                    /* (SYNC) the Bluetooth link to another FM-1 */
    FL.last_song = fa_sv.have;
    if (FL.want_last) {
        FL.want_last = 0;
        if (fa_song_load())
            fl_seq_say(FL_MSG_LASTBACK);
        FL.last_song = fa_sv.have;
    }
    hushed = fa_hushed(now);
    if (fa_cf.on && now - fa_cf.t > FA_CF_GIVE_UP_MS)
        fa_cf.on = 0;                    /* (2.2) a computer's write left half way: the copy it was writing never counts */
    if (!fa_cf.on) {                     /* (one write at a time: the computer's first) */
        fa_song_step(now, held, hushed);
        fa_bank_step(now, held, hushed);
    }
}

/* ------------------------------------------------------- the host's checks --- */
#ifdef PLAT_HOST
void app_host_reboot(void)               /* the script's "reboot": what was in RAM is forgotten */
{
    fa_ready = 0;
    fa_heard = 0;
    memset(&fa_sv, 0, sizeof fa_sv);
    memset(&fa_bk, 0, sizeof fa_bk);
    memset(fl_bank, 0, sizeof fl_bank);
    memset(&fa_sp, 0, sizeof fa_sp);
    fa_over_n = 0;
    fa_calm_t = 0;
    fl_eng_voice_cap(fl_eng_nvoice());
    memset(&fa_bn, 0, sizeof fa_bn);
    memset(fa_mo_on, 0, sizeof fa_mo_on);
    fa_mo_owe = 0;
    fa_spk = 0;
    fl_spk_reset();
    memset(&fa_cf, 0, sizeof fa_cf);
}

int app_expect(const char *what, int *got)
{
    size_t len = strlen(what);
    int p = len && what[len - 1] >= '0' && what[len - 1] <= '3' ? what[len - 1] - '0' : 0, i, n;
    if (!strcmp(what, "run"))
        *got = FL.run;
    else if (!strcmp(what, "rec"))
        *got = FL.rec;
    else if (!strcmp(what, "closing"))              /* REC let go early: the first loop records on to its line */
        *got = FL.closing;
    else if (!strcmp(what, "part"))
        *got = FL.part;
    else if (!strcmp(what, "bar"))
        *got = FL.tick < 0 ? -1 : (int)(FL.tick / FL.bar);
    else if (!strcmp(what, "countin"))
        *got = fl_seq_countin();
    else if (!strcmp(what, "tempo"))
        *got = FL.tempo;
    else if (!strcmp(what, "inten"))                 /* INTENSITY: 0 the kick alone .. 7 all of it */
        *got = fl_seq_intensity();
    else if (!strcmp(what, "key"))
        *got = FL.key;
    else if (!strcmp(what, "scale"))
        *got = FL.scale;
    else if (!strcmp(what, "meter"))                 /* 0 4/4, 1 3/4, 2 5/4, 3 7/8 */
        *got = FL.meter;
    else if (!strcmp(what, "pulse"))                 /* the counted beat of the bar the song is in; -1 stopped */
        *got = fl_seq_pulse();
    else if (!strcmp(what, "prog"))
        *got = FL.prog;
    else if (!strcmp(what, "click"))
        *got = FL.click;
    else if (!strcmp(what, "setup"))                 /* 0 the main page, 1 SETUP, 2 DICE */
        *got = FL.setup;
    else if (!strncmp(what, "imp", 3) && what[3] >= '0' && what[3] < '0' + FL_NPART && !what[4])
        *got = FL.imp[what[3] - '0'];                /* IMPROVISE of a part, 0..10 */
    else if (!strcmp(what, "dice"))                  /* ROLL */
        *got = FL.dice;
    else if (!strcmp(what, "sec"))                   /* the section the song is in, 0..2 */
        *got = FL.sec;
    else if (!strcmp(what, "secnext"))               /* the one it goes to at the next bar line, 1..3; 0: it stays */
        *got = FL.sec_next;
    else if (!strcmp(what, "secown"))                /* the sections with loops of their own, a bit each */
        *got = FL.sec_own;
    else if (!strcmp(what, "secsrc"))                /* the section whose loops play */
        *got = fl_seq_sec_src();
    else if (!strcmp(what, "fill"))
        *got = FL.fill;
    else if (!strcmp(what, "midi_held"))             /* (2.2) MIDI out: the notes on at the computer */
        *got = (int)fa_mo_owe;
    else if (!strcmp(what, "sync_fol"))              /* (SYNC) the song follows a clock that came in */
        *got = fa_fol;
    else if (!strcmp(what, "sync_run")) {            /* that clock's transport: 0 stopped, 1 START waits for its tick, 2 plays */
        mck_view v;
        mck_in_view(&fa_ck, &v);
        *got = v.run;
    } else if (!strcmp(what, "sync_bpm")) {          /* its tempo, BPM (0: none yet) */
        mck_view v;
        mck_in_view(&fa_ck, &v);
        *got = (int)(mck_view_bpm(&v) + 0.5f);
    } else if (!strcmp(what, "sync_joins"))          /* PLAY pressed while it played: joined */
        *got = (int)fa_sy.joins;
    else if (!strcmp(what, "sync_err_us")) {         /* following: the song's place off the leader's, the most since
                                                        asked, microseconds */
        *got = (int)(fa_sy.err_max * 1000.0f);
        fa_sy.err_max = 0.0f;
    } else if (!strcmp(what, "sync_link"))           /* the link the clock goes out on: 0 none, 2 a central linked to this
                                                        FM-1, 8 the FM-1 this one connected to */
        *got = (int)fa_link_to;
    else if (!strcmp(what, "sync_sent")) {           /* what went out on it since asked (the ticks, START, STOP...) */
        *got = (int)fa_sy.sent;
        fa_sy.sent = 0;
    } else if (!strcmp(what, "sync_tries"))          /* connections tried to another FM-1 */
        *got = (int)fa_sy.tries;
    else if (!strcmp(what, "sync_looks")) {          /* looks for another FM-1 begun since asked (Bluetooth scans) */
        static uint32_t was;
        *got = (int)(fa_sy.scans - was);
        was = fa_sy.scans;
    } else if (!strcmp(what, "sync_tops"))           /* follows that played from the song's top with the leader's START */
        *got = (int)fa_sy.tops;
    else if (!strcmp(what, "sync_gap_us"))           /* how far in the leader was at the last of those, microseconds */
        *got = (int)fa_sy.gap_us;
    else if (!strcmp(what, "sync_new"))              /* the clock's tempo began again (a jump) */
        *got = (int)fa_ck.jumps;
    else if (!strcmp(what, "sync_moves"))            /* its line moved, the tempo kept (START on a new grid, a step) */
        *got = (int)fa_ck.steps;
    else if (!strcmp(what, "held")) {                 /* the synth's voices a note holds (not those ringing out) */
        int k, pp, nn;
        uint32_t id;
        float v;
        for (*got = 0, k = 0; k < fl_eng_nvoice(); k++)
            *got += fl_eng_voice(k, &pp, &nn, &id, &v);
    }
    else if (!strcmp(what, "bandwait"))              /* (2.2) a new band waits for the bar line */
        *got = fl_seq_band_waits();
    else if (!strcmp(what, "fade"))                  /* (2.3) FADE: 0 OFF, 1..10 */
        *got = FL.fade;
    else if (!strcmp(what, "erase"))                 /* (2.3) the erase head is down: on the part + 1; 0 not */
        *got = FL.erase;
    else if (!strcmp(what, "kickvel")) {             /* (2.3) the kick's last hit, how hard, in hundredths (FADE) */
        float v;
        fl_eng_drum_hits(0, &v);
        *got = (int)(v * 100.0f + 0.5f);
    }
    else if (!strcmp(what, "clickon"))               /* the metronome sounds */
        *got = fl_seq_click_on();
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
    else if (!strcmp(what, "fxon"))                  /* the effects sounding, a bit each of the pool's twenty-four */
        *got = (int)fl_eng_fx_mask();
    else if (!strcmp(what, "fxkey"))                 /* the effect key whose knobs the knobs are, 1..16; 0: none */
        *got = FL.fx_focus;
    else if (!strcmp(what, "fxtype"))                /* what that key holds, its place in the pool; -1: no key held */
        *got = FL.fx_focus ? FL.fx_slot[FL.fx_focus - 1].type : -1;
    else if (!strncmp(what, "fxval", 5))             /* fxval0..2: that key's three values */
        *got = FL.fx_focus && p < FL_NFXP ? FL.fx_slot[FL.fx_focus - 1].v[p] : -1;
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
