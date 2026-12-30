/* FMLOOP for the FM-1: SYNC (test build) - two FM-1s in time with no computer, over Bluetooth MIDI, and any MIDI clock
 * that comes in (USB, the TRS jack). The shared clock code is midi_clock.h (the same file in all four firmwares); this is
 * FMLOOP's glue, included once by app.c. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * THE LINK. With Bluetooth on (fm1.toml ble = true on fm1-base's own stack, ble_central = 3), an FM-1 with no link looks
 * for another FM-1 now and then (a 2 s scan, then 3 s seen by the others) and connects to one named "FM-1 XXXX" whose
 * four digits are above its own (after 10 s alone, to any: a unit that cannot connect out still gets linked). One link
 * at a time (the own stack's): a computer connected over Bluetooth takes it instead. It looks only while its song is
 * stopped: playing, it is seen all the time and the other one, stopped, finds it (two that both play have nothing to
 * say to each other until one stops). That is for being found, not for the sound: a look stops the advertising, so one
 * that looked while it played would be unseen a third of the time, and the radio costs a block of sound nothing that
 * can be measured, whether it is off, seen or looking (22 Dec 2026, an FM-1, each for a minute). After two minutes
 * alone with its song stopped it looks once in half a minute: the one switched on later does the finding. A song that
 * has played makes it look as often as at first again (someone is at it).
 *
 * FOLLOWING (midi_clock.h's rule for two FM-1s). Stopped, FMLOOP starts with a clock's START (or CONTINUE) and stops
 * with its STOP; PLAY while that clock plays joins it in its bar; playing on its own, it ignores another's START (two
 * leaders). Following, the tempo and the place in the bar are the leader's (fl_seq_follow, as the VIBE edition follows a
 * DAW); the place is asked for the moment this block is heard. The clock is taken from one place at a time (the first
 * that sends one; a START elsewhere moves it). Its STOP, PLAY pressed, or a clock gone for a second (the song plays on)
 * ends it, the leader's tempo kept. A START reaches this FM-1 some milliseconds after the leader's song began (12 over
 * USB, 20 to 45 over Bluetooth): close to the bar's top still, what stands between the top and the leader's place is
 * played at once (fl_seq_follow_top), so the first beat is heard, that much late, and the song is in its place from
 * there on (measured 22 Dec 2026 on an FM-1: closing that gap gently instead took a second).
 *
 * LEADING. Whenever it does not follow, FMLOOP sends its clock over the link: stopped, the ticks at its tempo; playing,
 * START from the top (or SONG POSITION + CONTINUE when the link comes mid-song), the ticks on the song's grid, STOP.
 * Each is stamped with the moment its sound is heard and sent then (the 1 kHz tick, half a millisecond early, so the
 * Bluetooth time stamp is the moment itself). USB's own MIDI out (notes and clock) is as 2.2 made it. */
#include "midi_clock.h"

#define FA_SY_T24_FRAME 544u             /* timer ticks a frame: 24 MHz / 44117.647 Hz, the FM-1's own rate */
#if defined(PLAT_HOST) && !defined(FA_STANDIN)
/* fm1-base's host simulator: the song runs on simulated milliseconds (blocks at 44100 Hz) while plat_ticks24 and the
 * MIDI stamps are the computer's own clock, far faster; the sync's times there are the simulated millisecond (a clock's
 * stamp: the block that read it, so within a block's 2.9 ms) */
#define FA_SY_SIM 1
#define FA_SY_NOW24() (plat_ms() * 24000u)
#define FA_SY_IN24() (plat_ms() * 24000u)
#define FA_SY_TEMPO_K 1.0f
#else
#define FA_SY_SIM 0
#define FA_SY_NOW24() plat_ticks24()
#define FA_SY_IN24() plat_midi_in_t24()
#define FA_SY_TEMPO_K 0.99960f           /* the player counts 44100 frames a second; the FM-1 plays 44117.647 */
#endif
/* A tick that came over Bluetooth carries the moment the other FM-1 handed it to its Bluetooth stack, put on this
 * FM-1's clock by the least delay any message had lately (fm1-base ble_in_time). So the stamps are even, but each is
 * late by that least delay, which is never nothing (fm1-base hands MIDI to the link once a connection event, and two
 * FM-1s meet every 11.25 ms): a message is packed at the end of the event it was queued in and loaded for the radio
 * in the next one. The FM-1 that was connected to answers in that same event, so its clock comes one interval late;
 * the one that connected has sent already and sends it in the event after, two intervals late. Measured 23 Dec 2026
 * on two FM-1s whose clocks a computer read over USB, the two swapping which one connects (so that what the two USB
 * ports add falls out; they differ by 0.1 ms): 12.25 ms when the follower had connected (120 and 100 BPM agree
 * within 0.8 ms) and 23.2 ms when it was connected to. The second is the level the follower rests at: now and then a
 * message there leaves one interval early (its connection event went on), which fm1-base's clock took for the least
 * delay each time, and the follower's place wandered by 11 ms for most of a minute; fmloop/patches has the change to
 * fm1-base that keeps it out. Taken off a Bluetooth clock's stamps, in microseconds: */
#ifndef FA_SY_LAG_DEV_US
#define FA_SY_LAG_DEV_US 12250u          /* the clock of the FM-1 this one connected to (TO_BLE_DEV) */
#endif
#ifndef FA_SY_LAG_HOST_US
#define FA_SY_LAG_HOST_US 23150u         /* the clock of the one that connected to this FM-1 (TO_BLE_HOST) */
#endif
/* FA_SY_MEASURE 1 (a measuring build only, never a release): the computer that reads the FM-1's clock can ask two
 * things of it, by controller 119 on channel 16 (BF 77 nn: no MIDI controller of that number is defined, and FMLOOP
 * hears no other on that channel; USB brings the FM-1 channel messages and the clock's only, no SONG POSITION), so
 * that one package measures what took several:
 *   BF 77 00  Bluetooth as released              BF 77 01  it never looks for another FM-1 (it is only seen)
 *   BF 77 02  it looks while the song plays too, and as often after two minutes (as the first SYNC build did)
 *   BF 77 03  Bluetooth off (a link ends)
 *   BF 77 10  the lower ID connects out (as released)        BF 77 11  the HIGHER ID connects out
 *   BF 77 20  fm1-base's Bluetooth clock as patched           BF 77 21  it does not look at "later in its event"
 *   BF 77 22  it follows every quicker message at once        BF 77 23  both: the clock as fm1-base has it
 * The first four tell what the radio costs a block of sound, and which of its jobs costs it (22 Dec 2026, one FM-1:
 * none of them anything that can be measured, 3,069 to 3,092 us a playing block in all four). The last swaps the two
 * directions of the link between the same two FM-1s on the same two USB ports, which tells each direction's delay
 * apart from what the two USB ports add when a computer reads both units' clocks (no cable has to be swapped; off and
 * on again ends the link so that the other one makes the next). Once either of the two was asked, only the one named
 * connects out (no "any after 10 s alone"), so the direction is the one asked for. The readout's sixth line says what
 * was asked. The third pair compares the patched clock with the one before on the same link. After the six lines the
 * readout tells what fm1-base's clock made of the messages that came over Bluetooth (the patch counts them): "sync bt n
 * .. quick .. cont .. took .. anew .. plain .." (messages; those more than 1.5 ms quicker than the offset, an event's
 * first packets and later ones; the times the offset went down that far at once; the times it was taken anew; what
 * was asked), then since the last readout each message's delay against the offset, counted in half milliseconds
 * ("sync b-22 1 b0 480 b1 97": one message 11 ms quicker, 480 within half a millisecond over it), and the last eight
 * quick ones ("sync q 5120 -1105 1": 5,120 ms after the last readout, 11.05 ms quicker, later in its event). */
#ifndef FA_SY_MEASURE
#define FA_SY_MEASURE 1
#endif
#if FA_SY_MEASURE
static volatile uint8_t fa_ms_radio, fa_ms_flip, fa_ms_strict;
static uint8_t fa_ms_off;
#if !(defined(PLAT_HOST) && !defined(FA_STANDIN))
/* the patched fm1-base's (fmloop/patches, bt/ble/ble_time.h): what its Bluetooth clock made of the last message */
#ifndef BLE_TIME_H                       /* (the FM-1's build has that header in this same unit already) */
struct ble_time_seen {
    volatile uint32_t n;
    volatile int32_t d;
    volatile uint8_t cont;
    uint32_t quick, quick_cont, took, anew;
};
#endif
#ifdef FA_STANDIN
struct ble_time_seen ble_time_seen;      /* (the stand-in FM-1 has no fm1-base: the test writes them) */
uint8_t ble_time_plain;
#else
extern struct ble_time_seen ble_time_seen;
extern uint8_t ble_time_plain;
#endif
#define FA_SY_BT 1
#define FA_BT_BINS 80                    /* half milliseconds: from 13 ms quicker than the offset to 27 ms over it */
static uint16_t fa_bt_h[FA_BT_BINS + 2]; /* (the first and the last: beyond those) */
static struct { uint32_t ms; int16_t d; uint8_t cont; } fa_bt_q[8];   /* the last quick ones: when, by how much (10 us) */
static uint32_t fa_bt_n, fa_bt_qn, fa_bt_ms;
static void fa_bt_poll(void)             /* the 1 kHz tick, above the Bluetooth stack's interrupts: n is written last */
{
    uint32_t n = ble_time_seen.n;
    int32_t us = ble_time_seen.d / 24;
    uint8_t c = ble_time_seen.cont;
    int b;
    fa_bt_ms++;
    if (n == fa_bt_n)
        return;
    fa_bt_n = n;
    b = us < -13000 ? 0 : us >= 27000 ? FA_BT_BINS + 1 : 1 + (us + 13000) / 500;
    if (fa_bt_h[b] < 65535u)
        fa_bt_h[b]++;
    if (us < -1500) {
        fa_bt_q[fa_bt_qn & 7u].ms = fa_bt_ms;
        fa_bt_q[fa_bt_qn & 7u].d = (int16_t)(us < -320000 ? -32000 : us / 10);
        fa_bt_q[fa_bt_qn & 7u].cont = c;
        fa_bt_qn++;
    }
}
#endif
#define FA_SY_RADIO() fa_ms_radio
#define FA_SY_OUT(id, me) (fa_ms_flip ? (id) < (me) : (id) > (me))
#else
#define FA_SY_RADIO() 0u
#define FA_SY_OUT(id, me) ((id) > (me))  /* the lower ID connects to the higher */
#endif
#ifndef FA_SY_BT
#define FA_SY_BT 0
#endif
#define FA_SY_TOP_MS 80.0f               /* a START this close to the bar's top: the song plays from its top (a
                                            START over Bluetooth came 25 to 54 ms after the leader's, 23 Dec 2026; a
                                            block more until it is heard). Under a sixteenth at any tempo: one step's
                                            notes at once, never two */
#define FA_SY_SETTLE 22059u              /* frames after a START before the song's place is measured (half a second:
                                            the clock's first ticks still set its line) */
#define FA_SY_LOOK_MS 2000u              /* a look for the other FM-1 (a scan: it is not seen meanwhile) */
#define FA_SY_SEEN_MS 3000u              /* then seen for this long (and up to 1.5 s more: two do not keep step) */
#define FA_SY_FRESH_MS 120000u           /* alone, its song stopped, for this long: it looks less often */
#define FA_SY_REST_MS 28000u             /* seen for this long between two looks then */
#define FA_SY_NONE 0xFFu                 /* no clock's place yet */
#define FA_SY_LQ 64u                     /* the link's messages on their way (a power of two) */

static mck_in fa_ck;                     /* the clock that comes in */
static uint8_t fa_ck_src = FA_SY_NONE;   /* where from: plat_midi_in_from()'s TO_USB, TO_BLE_HOST, TO_BLE_DEV, 0 the jack */
static uint32_t fa_ck_lag;               /* taken off its stamps (timer ticks): Bluetooth's least delay */
static uint8_t fa_fol_top;               /* the follow that begins now began with the leader's START */
static uint8_t fa_fol_jump;              /* this block's start plays the song's first ticks at once (fl_seq_follow_top):
                                            MIDI out sends their clock ticks at once too (app.c fa_mo_chunk) */
static uint32_t fa_sy_settle;            /* frames still to go before the song's place is measured */
static uint8_t fa_fol;                   /* 1: the song follows that clock */
static uint8_t fa_fol_want;              /* its START came while there was no tempo yet: start once there is */
static uint8_t fa_sy_was_run;            /* FL.run at the block before */
static float fa_sy_bpm;                  /* the leader's tempo at the last block followed (kept when it goes) */
static volatile uint32_t fa_link_to;     /* the Bluetooth link to send on (TO_BLE_HOST or TO_BLE_DEV), 0 none */
static mck_out fa_lo;                    /* the clock this FM-1 leads with, on the link */
static int32_t fa_lk_tick, fa_lk_ft;     /* the song's place for the link (counts on from START); the free tick before */
static unsigned fa_lk_starts;
static uint32_t fa_lk_t0, fa_lk_n;       /* the block being made: when it began (timer), its frames */
static struct { uint32_t pkt, due; } fa_lq[FA_SY_LQ];
static volatile uint32_t fa_lq_w, fa_lq_r;
static struct {                          /* for the readout (app_log) and the host's checks */
    uint32_t sent, dropped, follows, joins, stops, lost, tries, links, scans;
    float err_max, err_sum;              /* the song's place against the leader's while following, ms */
    uint32_t err_n;
    uint32_t tops, gap_us;               /* starts played from the song's top; how far in the leader was at the last, us */
} fa_sy;

static void fa_sy_init(void)
{
    mck_in_init(&fa_ck);
    mck_out_init(&fa_lo, 1);             /* (stopped: the ticks go on, the tempo for the other FM-1) */
    fa_ck_src = FA_SY_NONE;
    fa_ck_lag = 0;
    fa_fol = fa_fol_want = fa_fol_top = 0;
    fa_sy_settle = 0;
    fa_lq_r = fa_lq_w;
}

/* the clock comes from here now: how fine its stamps are, and what to take off them */
static void fa_sy_from(uint32_t from)
{
    fa_ck_src = (uint8_t)from;
    fa_ck_lag = from == TO_BLE_DEV ? FA_SY_LAG_DEV_US * 24u : from == TO_BLE_HOST ? FA_SY_LAG_HOST_US * 24u : 0u;
#if FA_SY_SIM
    mck_in_jitter(&fa_ck, 1500.0f);      /* (the simulator's stamps: the block that read the tick) */
#else
    mck_in_jitter(&fa_ck, fa_ck_lag ? MCK_JIT_BLE_US : MCK_JIT_US);
#endif
}

/* the render's MIDI in: 1 = a clock message, taken */
static int fa_sy_in(uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xFFu, from;
#if FA_SY_MEASURE
    if (st == 0xBFu && ((pkt >> 16) & 0x7Fu) == 119u) {      /* (a measuring build's asks: FA_SY_MEASURE) */
        uint32_t a = (pkt >> 24) & 0x7Fu;
        if (a <= 3u)
            fa_ms_radio = (uint8_t)a;
        else if ((a & 0x7Eu) == 0x10u) {
            fa_ms_flip = (uint8_t)(a & 1u);
            fa_ms_strict = 1;
        }
#if FA_SY_BT
        else if ((a & 0x7Cu) == 0x20u)
            ble_time_plain = (uint8_t)(a & 3u);
#endif
        return 1;
    }
#endif
    if (st != 0xF8u && st != 0xFAu && st != 0xFBu && st != 0xFCu && st != 0xF2u)
        return 0;
    from = plat_midi_in_from();
    if (fa_ck_src == FA_SY_NONE || !fa_ck.live) {
        if (from != fa_ck_src)
            fa_sy_from(from);            /* (no clock ticks yet: from wherever one comes) */
    } else if (from != fa_ck_src) {
        if (st != 0xFAu && st != 0xFBu)
            return 1;                    /* (another clock: not the one followed) */
        mck_in_init(&fa_ck);             /* a START from elsewhere: that one leads now */
        fa_sy_from(from);
    }
    mck_in_midi(&fa_ck, pkt, FA_SY_IN24() - fa_ck_lag);
    return 1;
}

/* the song is the FM-1's own again: stopped too when `stop`; the leader's tempo kept */
static void fa_sy_release(int stop)
{
    fa_fol = 0;
    fa_fol_top = 0;
    fa_sy_settle = 0;
    if (stop && FL.run)
        fl_seq_follow(0, fa_sy_bpm, -1, 0);          /* (the song stops, as the leader did) */
    fl_seq_follow(0, 0.0f, -1, 0);
    if (fa_sy_bpm >= 40.0f && fa_sy_bpm <= 240.0f) {
        FL.tempo = (uint16_t)(fa_sy_bpm + 0.5f);
        fl_seq_latency(FL.lat_ms);       /* (which applies the tempo) */
    }
}

/* the render, each block, before the song plays it: follow, or not */
static void fa_sy_block(uint32_t t0, uint32_t n)
{
    mck_view v;
    uint32_t ev;
    float bpm;
#if FA_SY_SIM
    t0 = FA_SY_NOW24();                  /* (the host simulator: the simulated millisecond, as the stamps) */
#endif
    fa_lk_t0 = t0;
    fa_lk_n = n;
    fa_fol_jump = 0;
    mck_in_poll(&fa_ck, t0);
    ev = mck_in_take(&fa_ck);
    mck_in_view(&fa_ck, &v);
    if (ev & MCK_EV_LOST) {
        fa_ck_src = FA_SY_NONE;
        if (fa_fol) {
            fa_sy.lost++;
            fa_sy_release(0);            /* (the song plays on at the leader's tempo) */
        }
        fa_fol_want = 0;
    }
    bpm = mck_view_bpm(&v) * FA_SY_TEMPO_K;
    if ((ev & (MCK_EV_START | MCK_EV_CONT)) && !FL.run && !fa_fol)
        fa_fol_want = 1;
    if (ev & MCK_EV_STOP)
        fa_fol_want = 0;
    if (!fa_fol && v.run == MCK_RUNNING && bpm > 0.0f) {
        if (fa_fol_want && !FL.run) {    /* its START: the song starts with it */
            fa_fol = 1;
            fa_fol_top = 1;
            fa_sy.follows++;
        } else if (FL.run && !fa_sy_was_run) {      /* PLAY pressed while it plays: joins it, at its place at once
                                                     * (under a sixteenth off, the song closed the gap over a
                                                     * second instead: 143 ms at first, two FM-1s, 23 Dec 2026) */
            fa_fol = 1;
            fa_sy.joins++;
            fl_seq_follow_join();
        }
        fa_fol_want = 0;
    }
    if (fa_fol) {
        if (v.run == MCK_STOPPED || !(bpm > 0.0f)) {
            fa_sy.stops++;
            fa_sy_release(v.run == MCK_STOPPED);   /* its STOP: the song stops too */
        } else if (!FL.run && fa_sy_was_run)
            fa_sy_release(0);            /* PLAY pressed while following: this one alone stops */
        else if (v.run == MCK_RUNNING) { /* (armed: its START or CONTINUE came, the first tick not yet: wait for it) */
            int32_t bar = FL.bar, per = bar / 40;   /* (FL_PPQ / 24: 40 of the song's ticks a clock) */
            float ph = mck_view_phase(&v, t0 + n * FA_SY_T24_FRAME, per);
            int32_t pos = (int32_t)(ph * 40.0f + 0.5f);
            if (pos >= bar)
                pos -= bar;
            fa_sy_bpm = bpm;
            if (fa_fol_top) {            /* the song starts now, with the leader's START */
                /* The leader is already a little way in (its START took that long to come, and a block to be read).
                 * Going straight to its place skipped whatever stands on the first beat: the kick, the bass, the
                 * chord. Within FA_SY_TOP_MS of the top, what stands between the top and that place is played now,
                 * at once, and the song goes on from the leader's place (fl_seq_follow_top) */
                int32_t top = (int32_t)(bpm * (FA_SY_TOP_MS * (float)FL_PPQ / 60000.0f));
                if (top > FL_PPQ / 4 - 1)
                    top = FL_PPQ / 4 - 1;
                fa_fol_top = 0;
                if (pos <= top) {
                    fa_sy.tops++;
                    fa_sy.gap_us = (uint32_t)((float)pos * 6.0e7f / ((float)FL_PPQ * bpm));
                    fl_seq_follow_top(top);
                    fa_fol_jump = 1;
                }
                fa_sy_settle = FA_SY_SETTLE;
            }
            if (fa_sy_settle)            /* (a START's first ticks: not the place's error yet) */
                fa_sy_settle = fa_sy_settle > n ? fa_sy_settle - n : 0u;
            else if (FL.run == 2 && fa_sy_was_run == 2) {  /* how far the song is from the leader's place, ms */
                int32_t e = ((FL.tick % bar) + bar) % bar - pos;
                float ms;
                if (e > bar / 2)
                    e -= bar;
                else if (e < -bar / 2)
                    e += bar;
                ms = (float)(e < 0 ? -e : e) * 60000.0f / ((float)FL_PPQ * bpm);
                if (ms > fa_sy.err_max)
                    fa_sy.err_max = ms;
                fa_sy.err_sum += ms;
                fa_sy.err_n++;
            }
            /* (A leader at the song's fastest or slowest tempo, 240 or 40, reads a hair over or under it in half the
             * blocks, by the noise and the two crystals' difference; fl_seq_follow holds the place only at a tempo
             * the song can play, so within half a BPM of either it is given that tempo, and its place is held.) */
            fl_seq_follow(1, bpm > 240.0f && bpm < 240.5f ? 240.0f : bpm < 40.0f && bpm > 39.5f ? 40.0f : bpm, pos, bar);
        }
    }
    fa_sy_was_run = FL.run;
}

static void fa_lk_emit(void *ctx, uint32_t pkt, uint32_t due)
{
    uint32_t w = fa_lq_w;
    (void)ctx;
    if (w - fa_lq_r >= FA_SY_LQ) {
        fa_sy.dropped++;
        return;
    }
    fa_lq[w % FA_SY_LQ].pkt = pkt;
    fa_lq[w % FA_SY_LQ].due = due;
    FA_PUBLISH();
    fa_lq_w = w + 1u;
}

/* the render, after each 32 frames (fl_seq_chunk, from fa_mo_chunk): the link's clock while this FM-1 leads */
static void fa_sy_chunk(uint32_t off)
{
    int32_t d = (fl_seq_free_tick() - fa_lk_ft) & 0x3FFFFFFF;
    int playing = FL.run == 2, restarted = 0;
    unsigned s = fl_seq_starts();
    fa_lk_ft = fl_seq_free_tick();
    if (d > 4096)                        /* (as fa_mo_chunk since 2.5.1) not the clock gone on: another song in place of
                                            this one, its clock begun again at nothing (HOME held brings the last song
                                            back, a song comes from the computer). No tick for that: taken as a clock
                                            gone all the way round it was 26 million ticks to send to the other FM-1 */
        d = 0;
    if (playing && s != fa_lk_starts) {  /* from its top */
        restarted = 1;
        fa_lk_tick = FL.tick - d < 0 ? 0 : FL.tick - d;
        fa_lk_starts = s;
    }
    if (!fa_link_to || fa_fol) {         /* nobody to lead: the place is the song's own (on its bar lines) */
        fa_lo.run = 0;
        fa_lo.wait = 0;
        fa_lo.acc = 0.0f;
        fa_lk_tick = FL.tick < 0 ? 0 : FL.tick;
        return;
    }
    mck_out_chunk(&fa_lo, playing, restarted, (float)fa_lk_tick * (1.0f / 40.0f), (float)d * (1.0f / 40.0f),
                  fa_lk_t0 + (fa_lk_n + off) * FA_SY_T24_FRAME, 32u * FA_SY_T24_FRAME, fa_lk_emit, 0);
    if (playing) {
        fa_lk_tick += d;
        if (fa_lk_tick >= FL.bar * 256)  /* (whole bars: the follower's place in the bar is the same) */
            fa_lk_tick -= FL.bar * 256;
    }
}

/* the 1 kHz tick: what is due goes out on the link */
static void fa_sy_tick(void)
{
    uint32_t now = FA_SY_NOW24(), to = fa_link_to;
#if FA_SY_BT
    fa_bt_poll();
#endif
    while (fa_lq_r != fa_lq_w) {
        uint32_t r = fa_lq_r;
        FA_PUBLISH();
        if ((int32_t)(now + 12000u - fa_lq[r % FA_SY_LQ].due) < 0)   /* (due within half a millisecond: now) */
            break;
        fa_lq_r = r + 1u;
        if (to && !fa_fol && plat_midi_out_room(to)) {
            plat_midi_send(fa_lq[r % FA_SY_LQ].pkt, to);
            fa_sy.sent++;
        }
    }
}

#if defined(FM1B_BLE) && FM1B_BLE
#if defined(FM1B_BLE_CENTRAL) && FM1B_BLE_CENTRAL
static uint32_t fa_bl_t, fa_bl_alone, fa_bl_idle, fa_bl_jit;   /* (alone: since a link; idle: and since its song played) */
static int fa_bl_id(const char *nm)      /* the four hex digits an FM-1's name ends in; -1 none */
{
    int n = 0, i, v = 0;
    while (nm[n])
        n++;
    if (n < 4)
        return -1;
    for (i = n - 4; i < n; i++) {
        int c = nm[i], h = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (h < 0)
            return -1;
        v = v << 4 | h;
    }
    return v;
}
#endif
/* the main loop: the link, and finding the other FM-1 */
static void fa_sy_frame(uint32_t now)
{
    int dev = plat_ble_device();
    uint32_t to = 0;
    if (plat_ble_state() == BLE_READY) {
        if (dev == BLE_DEV_READY)
            to = TO_BLE_DEV;
        else if (plat_ble_connected())
            to = TO_BLE_HOST;
    }
    if (to && !fa_link_to)
        fa_sy.links++;
    fa_link_to = to;
#if FA_SY_MEASURE
    if ((fa_ms_radio == 3u) != (fa_ms_off != 0u)) {     /* (a measuring build) Bluetooth off, or on again */
        fa_ms_off = fa_ms_radio == 3u;
        plat_ble_enable(!fa_ms_off);
    }
#endif
#if defined(FM1B_BLE_CENTRAL) && FM1B_BLE_CENTRAL
    if (to || plat_ble_state() != BLE_READY || plat_ble_linked() || dev == BLE_DEV_CONNECTING || dev == BLE_DEV_SEARCHING) {
        if (dev == BLE_DEV_SCANNING)
            plat_ble_scan(0);
        fa_bl_t = now;
        if (to || plat_ble_linked())
            fa_bl_alone = fa_bl_idle = now;
        return;
    }
    if (FA_SY_RADIO() == 1u || (FL.run && FA_SY_RADIO() != 2u)) {   /* the song plays: seen, not looking */
        if (dev == BLE_DEV_SCANNING)
            plat_ble_scan(0);
        fa_bl_t = fa_bl_idle = now;      /* (the next look: the usual while after the song has stopped) */
        return;
    }
    if (dev == BLE_DEV_SCANNING) {
        char nm[24];
        int rs, i, me = plat_dev_id(), late = now - fa_bl_alone > 10000u;
#if FA_SY_MEASURE
        if (fa_ms_strict)
            late = 0;
#endif
        for (i = 0; plat_ble_found(i, nm, &rs); i++) {
            int id = fa_bl_id(nm);
            if (mck_is_fm1(nm) && id >= 0 && id != me && (FA_SY_OUT(id, me) || late) && plat_ble_connect(i) == 0) {
                fa_sy.tries++;
                fa_bl_t = now;
                return;
            }
        }
        if (now - fa_bl_t >= FA_SY_LOOK_MS) {            /* then seen again (a scan stops the advertising) */
            plat_ble_scan(0);
            fa_bl_t = now;
            fa_bl_jit = (plat_ticks24() >> 4) % 1500u;
        }
    } else if (now - fa_bl_t >= (now - fa_bl_idle > FA_SY_FRESH_MS && FA_SY_RADIO() != 2u ? FA_SY_REST_MS : FA_SY_SEEN_MS)
                                + fa_bl_jit) {
        plat_ble_scan(1);
        fa_sy.scans++;
        fa_bl_t = now;
    }
#else
    (void)now;
#endif
}
/* (APP_BLE_STORE) Bluetooth keeps nothing: no pairing, and the address is made from this FM-1's own ID at each start */
int app_ble_load(struct plat_ble_rec *r)
{
    (void)r;
    return 0;
}
int app_ble_save(const struct plat_ble_rec *r)
{
    (void)r;
    return 0;
}
#else
static void fa_sy_frame(uint32_t now) { (void)now; }
#endif

/* the readout's six lines (app_log: 40 characters at most each): the link (the out it sends on: 2 the computer's
 * side, 8 the device's), following, where the clock comes from (1 USB, 2 and 8 Bluetooth, 0 the jack), its tempo; its
 * transport, ticks, new tempos (a tempo jump), the times its line moved with the tempo kept (a START on a grid of its
 * own, a step: a START may count two, its first tick and then the three behind it), outliers; how far the song was
 * from the leader's place while following (us, the most and the mean since the last readout, over n blocks; not the
 * half second after a START); what went to the other FM-1; what happened; the looks for another FM-1 so far (in a
 * measuring build also what was asked of the radio, and which ID connects out) */
static char fa_sy_t[48];
static uint32_t fa_sy_tn;
static void fa_sy_add(void (*line)(const char *t), const char *k, long v, int hundredths)
{
    char b[24], *d = b;
    unsigned long u = (unsigned long)(v < 0 ? -v : v);
    char dg[12];
    int n = 0, i;
    *d++ = ' ';
    for (i = 0; k[i]; i++)
        *d++ = k[i];
    *d++ = ' ';
    if (v < 0)
        *d++ = '-';
    do
        dg[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) != 0u);
    if (hundredths)
        while (n < 3)
            dg[n++] = '0';
    while (n) {
        *d++ = dg[--n];
        if (hundredths && n == 2)
            *d++ = '.';
    }
    *d = 0;
    if (fa_sy_tn + (uint32_t)(d - b) > 40u) {        /* (a new line) */
        line(fa_sy_t);
        fa_sy_tn = 4u;
    }
    for (i = 0; b[i]; i++)
        fa_sy_t[fa_sy_tn++] = b[i];
    fa_sy_t[fa_sy_tn] = 0;
}
static void fa_sy_nl(void (*line)(const char *t))   /* (the line so far out, a new one begun) */
{
    if (fa_sy_tn > 4u)
        line(fa_sy_t);
    fa_sy_t[0] = 's', fa_sy_t[1] = 'y', fa_sy_t[2] = 'n', fa_sy_t[3] = 'c', fa_sy_t[4] = 0;
    fa_sy_tn = 4u;
}
static long fa_sy_cap(uint32_t v, uint32_t most) { return (long)(v > most ? most : v); }
static void fa_sy_log(void (*line)(const char *t))
{
    mck_view v;
    float avg = fa_sy.err_n ? fa_sy.err_sum / (float)fa_sy.err_n : 0.0f;
    mck_in_view(&fa_ck, &v);
    fa_sy_tn = 0u;
    fa_sy_nl(line);                      /* "sync link 8 fol 1 src 8 bpm 120.00" */
    fa_sy_add(line, "link", (long)fa_link_to, 0);
    fa_sy_add(line, "fol", fa_fol, 0);
    fa_sy_add(line, "src", fa_ck_src == FA_SY_NONE ? -1L : (long)fa_ck_src, 0);
    fa_sy_add(line, "bpm", fa_sy_cap((uint32_t)(mck_view_bpm(&v) * 100.0f + 0.5f), 99999u), 1);
    fa_sy_nl(line);                      /* "sync run 2 tk 4810 new 1 mv 2 out 3" */
    fa_sy_add(line, "run", v.run, 0);
    fa_sy_add(line, "tk", (long)(fa_ck.ticks % 100000u), 0);
    fa_sy_add(line, "new", fa_sy_cap(fa_ck.jumps, 99u), 0);
    fa_sy_add(line, "mv", fa_sy_cap(fa_ck.steps, 99u), 0);
    fa_sy_add(line, "out", fa_sy_cap(fa_ck.outl, 9999u), 0);
    fa_sy_nl(line);                      /* "sync err us 210 avg 50 n 1700" */
    fa_sy_add(line, "err us", fa_sy_cap((uint32_t)(fa_sy.err_max * 1000.0f), 999999u), 0);
    fa_sy_add(line, "avg", fa_sy_cap((uint32_t)(avg * 1000.0f), 999999u), 0);
    fa_sy_add(line, "n", fa_sy_cap(fa_sy.err_n, 999999u), 0);
    fa_sy_nl(line);                      /* "sync sent 4810 drop 0 links 1 try 1" */
    fa_sy_add(line, "sent", (long)(fa_sy.sent % 1000000u), 0);
    fa_sy_add(line, "drop", fa_sy_cap(fa_sy.dropped, 9u), 0);
    fa_sy_add(line, "links", fa_sy_cap(fa_sy.links, 99u), 0);
    fa_sy_add(line, "try", fa_sy_cap(fa_sy.tries, 99u), 0);
    fa_sy_nl(line);                      /* "sync fol 1 join 0 stop 0 lost 0" */
    fa_sy_add(line, "fol", fa_sy_cap(fa_sy.follows, 999u), 0);
    fa_sy_add(line, "join", fa_sy_cap(fa_sy.joins, 999u), 0);
    fa_sy_add(line, "stop", fa_sy_cap(fa_sy.stops, 999u), 0);
    fa_sy_add(line, "lost", fa_sy_cap(fa_sy.lost, 999u), 0);
    fa_sy_nl(line);                      /* "sync looks 12" (a measuring build: "sync looks 12 radio 0 flip 0") */
    fa_sy_add(line, "looks", fa_sy_cap(fa_sy.scans, 99999u), 0);
#if FA_SY_MEASURE
    fa_sy_add(line, "radio", fa_ms_radio, 0);
    fa_sy_add(line, "flip", fa_ms_flip, 0);
#endif
#if FA_SY_BT
    {
        uint32_t i, k;
        fa_sy_nl(line);                  /* "sync bt n 5210 quick 3 cont 2 took 0" / "sync anew 1 plain 0" */
        fa_sy_add(line, "bt n", (long)(ble_time_seen.n % 1000000u), 0);
        fa_sy_add(line, "quick", fa_sy_cap(ble_time_seen.quick, 9999u), 0);
        fa_sy_add(line, "cont", fa_sy_cap(ble_time_seen.quick_cont, 9999u), 0);
        fa_sy_add(line, "took", fa_sy_cap(ble_time_seen.took, 999u), 0);
        fa_sy_add(line, "anew", fa_sy_cap(ble_time_seen.anew, 999u), 0);
        fa_sy_add(line, "plain", ble_time_plain, 0);
        fa_sy_nl(line);                  /* "sync b-22 1 b0 480 b1 97 ..." */
        for (i = 0; i < FA_BT_BINS + 2u; i++)
            if (fa_bt_h[i]) {
                char key[8], *d = key;
                int v = (int)i - 27, a = v < 0 ? -v : v;   /* (bin 27: the offset to half a millisecond over it) */
                *d++ = 'b';
                if (v < 0)
                    *d++ = '-';
                if (a >= 10)
                    *d++ = (char)('0' + a / 10);
                *d++ = (char)('0' + a % 10);
                *d = 0;
                fa_sy_add(line, key, fa_bt_h[i], 0);
                fa_bt_h[i] = 0;
            }
        for (k = fa_bt_qn > 8u ? fa_bt_qn - 8u : 0u; k < fa_bt_qn; k++) {
            fa_sy_nl(line);              /* "sync q 5120 -1105 1" */
            fa_sy_add(line, "q", (long)(fa_bt_q[k & 7u].ms % 10000000u), 0);
            fa_sy_add(line, "", fa_bt_q[k & 7u].d, 0);
            fa_sy_add(line, "", fa_bt_q[k & 7u].cont, 0);
        }
        fa_bt_qn = 0;
        fa_bt_ms = 0;
    }
#endif
    line(fa_sy_t);
    fa_sy.err_max = fa_sy.err_sum = 0.0f;
    fa_sy.err_n = 0;
}
