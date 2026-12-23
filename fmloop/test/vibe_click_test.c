/* What the screen and the stage show answers a click, and whoever comes back finds the band again (VIBE 2.9.4):
 * vibe/main.c on the SDK's own native C, with the address and undefined sanitizers. Built and run by
 * `sh fmloop/vibe/build.sh <sdk> check`.
 *
 *   a first visit that only looks (the untouched song is kept after four seconds), then a second one: its first PLAY is
 *   the band again; the same for an empty song an older version kept; a song emptied by hand stays empty, one with a
 *   band of its own keeps it;
 *   the big PLAY on the screen and on the stage starts the band, and is gone after that; PLAY's light breathes until then;
 *   the picture, on the screen and three times as large on the stage: PLAY, the tempo, the next section, SETUP, DICE,
 *   SPACE and back, the progression, a creature, a lane, the sound, the style, the four values;
 *   a page's rows are chosen by a click, and no click there reaches the creature behind them (it put a part to sleep);
 *   NEW BAND in the picture's sky (2.10): there while the band plays, with its name; a click deals another, a drag goes
 *   through the eighteen by name, the stage's wheel too; PLAY held and DATA; REC held brings back the one before;
 *   the stage's A, B, C and FILL; the screen's small keys, its captions over F1 to F6 and its TAPE box;
 *   a value follows a drag, right or up for more, the bar with the pointer;
 *   the stage put away while a finger holds something: let go, and no click;
 *   a tap as a laptop's trackpad makes it, pressed and let go in one moment (2.10.2): heard, on the keys, the pads' effects,
 *   the stage and the screen; a key held longer, and MIDI, end where they end;
 *   STOP while the song stands (2.10.2): a long crash, the echo, a held chord and the lead's latched keys end, what is
 *   played next sounds as ever, and the first STOP lets the last notes ring;
 *   a thousand random clicks and drags on both.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "vibe.h"
#include "fl_seq.h"
#include "fl_view.h"
#include "tape.h"
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
uint16_t *vibe_wasm_draw(void);
uint16_t *vibe_wasm_stage_draw(void);
void *vibe_wasm_leds(void);
float *vibe_wasm_io(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }

typedef struct {                         /* the lights as the SDK keeps them (vibe_sdk.c vibe_leds) */
    uint32_t pad_rgb[VIBE_PADS];
    float pad_lvl[VIBE_PADS];
    uint32_t btn_rgb[VB_COUNT];
    float btn_lvl[VB_COUNT];
} lights;

/* the host's store, shared by the processes that are one visit each */
typedef struct { int n; uint8_t b[60000]; } kept;
static kept *ST;                         /* 0 song.fl, 1 bank.fl */
int vibe_host_store(int op, const char *name, int name_len, void *data, int len)
{
    kept *k = name_len == 7 && !memcmp(name, "song.fl", 7) ? &ST[0] : name_len == 7 && !memcmp(name, "bank.fl", 7) ? &ST[1] : 0;
    if (!k || op > 1)
        return -1;
    if (op == 1) {
        if (len > (int)sizeof k->b)
            return -1;
        memcpy(k->b, data, (size_t)len);
        k->n = len;
        return 0;
    }
    if (k->n <= 0)
        return -1;
    if (len > k->n)
        len = k->n;
    memcpy(data, k->b, (size_t)len);
    return len;
}

#define RATE 48000.0
#define BLOCK 128
static int fails;
#define CHECK(c, ...) do { int ok_ = (c) != 0; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); fails += !ok_; } while (0)   /* (c once: a visit is a run) */
static int closed;                       /* no pictures: a plugin with its window closed */
static void run(double s)                /* (the pictures as often as a host draws them) */
{
    static int k;
    long n = (long)(s * RATE / BLOCK + 0.5);
    while (n-- > 0) {
        vibe_wasm_audio(BLOCK, 0);
        if (++k % 12 == 0 && !closed) {
            vibe_wasm_draw();
            vibe_wasm_stage_draw();
        }
    }
}
static void ev(int type, int id, int down, float value, int midi) { vibe_wasm_event(type, id, down, value, midi); run(0.04); }
static void tap(int b) { ev(VIBE_EV_BUTTON, b, 1, 0, 0); ev(VIBE_EV_BUTTON, b, 0, 0, 0); }
static int stage;                        /* the clicks below go to the stage (else to the screen) */
static void ptr(int what, int x, int y)  /* 0 down, 1 move, 2 up */
{
    if (stage)
        ev(VIBE_EV_STAGE, what == 0 ? VIBE_STAGE_DOWN : what == 1 ? VIBE_STAGE_MOVE : VIBE_STAGE_UP, what != 2, (float)(y * 4096 + x), 0);
    else
        ev(VIBE_EV_TOUCH, what == 0 ? VIBE_TOUCH_DOWN : what == 1 ? VIBE_TOUCH_MOVE : VIBE_TOUCH_UP, what != 2, (float)(y * 512 + x), 0);
}
static void click(int x, int y) { ptr(0, x, y); ptr(2, x, y); run(0.05); }
static void pic(int x, int y) { int k = stage ? 3 : 1; click(x * k + k / 2, y * k + k / 2); }     /* a point of the picture */
static void drag(int x, int y, int dx, int dy)
{
    int i;
    ptr(0, x, y);
    for (i = 1; i <= 8; i++)
        ptr(1, x + dx * i / 8, y + dy * i / 8);
    ptr(2, x + dx, y + dy);
}
static int asleep(void) { int p, n = 0; for (p = 0; p < FL_NPART; p++) n += FL.tr[p].mute; return n; }
static int band(void) { return FL.run && FL.tr[FL_DRUMS].style && FL.tr[FL_BASS].style && FL.tr[FL_CHORDS].style && FL.prog; }
static int knob(int c) { return (int)(fl_eng_knob_now(FL.part, c) * 32.0f + 0.5f); }

/* one visit in a process of its own (the firmware starts afresh); what it does; 1 when it is as asked */
static int visit(int (*what)(void))
{
    int st = 0;
    pid_t p;
    fflush(stdout);
    p = fork();
    if (!p) {
        int ok;
        vibe_wasm_init((float)RATE);
        run(0.2);
        ok = what();
        fflush(stdout);
        _exit(ok ? 0 : 1);
    }
    waitpid(p, &st, 0);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
static int looks(void) { run(6.0); return !FL.run && fl_seq_band_offered(); }
static int plays(void) { tap(VB_PLAY); run(0.5); return band(); }
static int plays_stops(void) { int ok = plays(); tap(VB_STOP); run(6.0); return ok && !FL.run; }
static int empties(void)                 /* RETURN held two seconds: a new, empty song */
{
    ev(VIBE_EV_BUTTON, VB_RETURN, 1, 0, 0);
    run(2.3);
    ev(VIBE_EV_BUTTON, VB_RETURN, 0, 0, 0);
    run(6.0);
    return !fl_seq_band_offered();
}
static int silent(void) { tap(VB_PLAY); run(0.5); return FL.run && !FL.tr[FL_DRUMS].style && !FL.tr[FL_BASS].style && !FL.prog; }
static int own_band(void)                /* a new band of one's own, stopped: kept */
{
    ev(VIBE_EV_BUTTON, VB_PLAY, 1, 0, 0);
    run(1.2);
    ev(VIBE_EV_BUTTON, VB_PLAY, 0, 0, 0);
    if (FL.run)
        tap(VB_STOP);
    run(6.0);
    ST[1].b[59999] = FL.tr[FL_DRUMS].style;      /* (remembered for the next visit) */
    return FL.tr[FL_DRUMS].style != 0;
}
static int own_again(void) { tap(VB_PLAY); run(0.5); return band() && FL.tr[FL_DRUMS].style == ST[1].b[59999]; }
static int big_play(void)                /* the big PLAY, on the screen or the stage */
{
    int lit, ok, asl;
    float lo = 9.0f, hi = -1.0f, lo0 = 9.0f, hi0 = -1.0f;
    for (lit = 0; lit < 70; lit++) {     /* PLAY's light in pictures alone: a browser before the first click has no sound */
        float v;
        vibe_wasm_draw();
        v = ((const lights *)vibe_wasm_leds())->btn_lvl[VB_PLAY];
        lo0 = v < lo0 ? v : lo0;
        hi0 = v > hi0 ? v : hi0;
    }
    for (lit = 0; lit < 40; lit++) {     /* and two seconds of it with the sound running */
        float v;
        run(0.05);
        v = ((const lights *)vibe_wasm_leds())->btn_lvl[VB_PLAY];
        lo = v < lo ? v : lo;
        hi = v > hi ? v : hi;
    }
    asl = asleep();
    if (stage) click(600, 130); else click(200, 42);     /* (its right end: LEAD's place, the chosen part) */
    run(0.1);
    if (stage) click(600, 130); else click(200, 42);     /* a double click is one */
    run(0.3);
    ok = band() && asleep() == asl && FL.part == FL_LEAD && hi > 0.9f && lo < 0.4f && hi0 > 0.9f && lo0 < 0.4f;
    if (!ok)
        printf("     (light %g to %g, with no sound yet %g to %g, run %d, part %d, asleep %d)\n", (double)lo, (double)hi, (double)lo0, (double)hi0,
               FL.run, FL.part, asleep());
    tap(VB_STOP);
    run(0.6);
    if (stage) click(360, 130); else click(120, 42);     /* gone: the sky over a creature is its pad now */
    return ok && !FL.run;
}

static int twice(void)                   /* PLAY itself pressed twice, as Space or a double click: the band plays on; later it
                                            stops as ever */
{
    int ok;
    tap(VB_PLAY);
    run(0.1);
    tap(VB_PLAY);
    run(1.0);
    ok = band();
    tap(VB_PLAY);
    run(0.3);
    ok &= !FL.run;
    tap(VB_PLAY);
    run(0.1);
    ok &= FL.run != 0;
    tap(VB_PLAY);
    run(0.3);
    return ok && !FL.run;
}

static int in_the_dark(void) { closed = 1; return twice(); }      /* (played from an FM-1 over Link, or the DAW) */

static int touches(void)                 /* the picture, on the screen or on the stage */
{
    const char *w = stage ? "stage: " : "screen: ";
    int i, a, b, c, k = stage ? 3 : 1;
    tap(VB_PLAY);
    run(0.8);                            /* (past the first PLAY's own 0.6 s) */
    pic(20, 10);
    CHECK(!FL.run, "%sthe play mark stops the song", w);
    pic(20, 10);
    CHECK(FL.run, "%sand starts it", w);
    a = FL.tempo;
    drag(90 * k, 10 * k, 30 * k, 0);
    CHECK(FL.tempo == a + 20, "%sthe tempo dragged: %d, then %d", w, a, FL.tempo);
    drag(90 * k, 10 * k, 0, 30 * k);
    CHECK(FL.tempo == a, "%sand back down: %d", w, FL.tempo);
    a = (FL.sec + 1) % FL_NSEC;
    pic(130, 10);
    CHECK(FL.sec_next == a + 1 || FL.sec == a, "%sthe section's letter: the next one waits for its bar line", w);
    run(2.5);
    CHECK(FL.sec == a, "%sand plays", w);
    a = asleep();
    for (i = 1; i <= 4; i++) {
        pic(200, 5);
        CHECK(FL.setup == i % 4, "%sthe key: page %d", w, FL.setup);
        if (FL.setup == 1) {             /* SETUP: every row, on its name; no part falls asleep */
            for (c = 0; c < FL_NSET; c++) {
                pic(30, 34 + 8 * c + 4);
                if (FL.setup_row != c)
                    CHECK(0, "%sSETUP's row %d: %d", w, c, FL.setup_row);
            }
            pic(30, 34 + 4);
            b = FL.key;
            pic(200, 34 + 4);
            CHECK(FL.setup_row == 0 && FL.key == (b + 1) % 12, "%sSETUP: the chosen row's value clicked: the next", w);
            drag(200 * k, 38 * k, -12 * k, 0);
            CHECK(FL.key == b, "%sand dragged to the left: the one before", w);
            pic(200, 34 + 8 * 2 + 4);
            CHECK(FL.setup_row == 2, "%sSETUP: another row's value clicked: chosen", w);
            b = FL.level[1];
            drag(90 * k, 215 * k, -24 * k, 0);
            CHECK(FL.level[1] == b - 16, "%sSETUP: BASS's level dragged half its bar down: %d, then %d", w, b, FL.level[1]);
            drag(90 * k, 215 * k, 24 * k, 0);
        } else if (FL.setup == 2) {
            pic(30, 34 + 8 + 4);
            CHECK(FL.dice_row == 1, "%sDICE's second row", w);
            drag(30 * k, 215 * k, 24 * k, 0);
            CHECK(FL.imp[0] == FL_IMP_MAX / 2, "%sDICE: IMPROVISE of the drums, half its bar: %d", w, FL.imp[0]);
            drag(30 * k, 215 * k, -30 * k, 0);
        } else if (FL.setup == 3) {
            pic(60, 35 + 36 + 8);
            CHECK(FL.space_row == 1, "%sSPACE's second row", w);
            pic(20, 28);
            CHECK(FL.space_row == 3, "%sSPACE's title: the other two", w);
            pic(20, 28);
            b = FL.space_pre;
            for (c = 0; c < FL_NSPPRE; c++)
                pic(200, 28);
            CHECK(FL.space_pre == b, "%sSPACE: eight clicks on PRESETS, once round (%d, then %d)", w, b, FL.space_pre);
        }
    }
    CHECK(asleep() == a, "%sno click on a page put a part to sleep", w);
    a = FL.prog;
    pic(200, 16);
    CHECK(FL.prog == a + 1, "%sthe progression: the next", w);
    drag(200 * k, 16 * k, -12 * k, 0);
    CHECK(FL.prog == a, "%sand dragged back", w);
    for (i = 0; i < fl_nprog(); i++)
        pic(200, 16);
    CHECK(FL.prog == a, "%sand a click for each, once round", w);
    pic(120, 130 + 16 * 3);
    for (i = 0; i < FL_NPART; i++) {
        pic(60 * i + 30, 90);
        CHECK(FL.part == i && !FL.tr[i].mute, "%sa creature is its part", w);
    }
    for (i = 0; i < FL_NPART; i++) {
        pic(120, 130 + 16 * i);
        pic(120, 130 + 16 * i);
        CHECK(FL.part == i && !FL.tr[i].mute, "%sa lane is its part, and clicked again no sleep", w);
        a = fl_eng_patch_now(i);
        pic(30, 192);
        CHECK(fl_eng_patch_now(i) == (a + 1) % fl_eng_npatch(i), "%sits sound's name: the next", w);
        drag(30 * k, 192 * k, -12 * k, 0);
        CHECK(fl_eng_patch_now(i) == (a ? a : 0), "%sand dragged back", w);
        for (c = 0; c < 4; c++) {
            a = knob(c);
            drag((60 * c + 30) * k, 215 * k, a >= 16 ? -12 * k : 12 * k, 0);
            CHECK(knob(c) == a + (a >= 16 ? -8 : 8), "%spart %d, value %d dragged a quarter of its bar: %d, then %d", w, i, c + 1, a, knob(c));
            drag((60 * c + 30) * k, 215 * k, 0, a >= 16 ? -12 * k : 12 * k);
            CHECK(knob(c) == a, "%sand up or down again: %d", w, knob(c));
        }
    }
    pic(120, 130);
    a = FL.tr[FL_DRUMS].style;
    pic(200, 192);
    CHECK(FL.tr[FL_DRUMS].style != a, "%sthe style's name: the next beat", w);
    tap(VB_STOP);
    return 1;
}
static void new_band(void)               /* NEW BAND's button, on the screen or on the stage */
{
    const char *w = stage ? "stage: " : "screen: ";
    int i, a, b, asl, part, n = fl_seq_nband(), k = stage ? 3 : 1;
    CHECK(!fl_view_band_btn(20, 30), "%sstopped: no NEW BAND", w);
    tap(VB_PLAY);
    run(0.8);
    a = fl_seq_band_now();
    CHECK(fl_view_band_btn(20, 30) && a == 0, "%sthe first band plays: NEW BAND is there, and names it (%s)", w, fl_seq_band_name(a));
    asl = asleep();
    part = FL.part;
    for (i = 0; i < 4; i++) {
        a = fl_seq_band_now();
        pic(20, 30);
        b = fl_seq_band_now();
        CHECK(fl_seq_band_waits() && b != a, "%sa click: another one waits for its bar line (%s)", w, fl_seq_band_name(b));
        if (i == 1) {                    /* another click before the line: another one instead */
            pic(20, 30);
            CHECK(fl_seq_band_waits() && fl_seq_band_now() != a && fl_seq_band_now() != b, "%sclicked again: a third (%s)", w, fl_seq_band_name(fl_seq_band_now()));
            b = fl_seq_band_now();
        }
        run(2.3);
        CHECK(!fl_seq_band_waits() && fl_seq_band_now() == b && FL.run == 2 && FL.tr[FL_DRUMS].style, "%sand plays", w);
    }
    a = fl_seq_band_now();
    drag(20 * k, 30 * k, 25 * k, 0);
    CHECK(fl_seq_band_waits() && fl_seq_band_now() == (a + 2) % n, "%sdragged to the right: two on (%s, then %s)", w, fl_seq_band_name(a), fl_seq_band_name(fl_seq_band_now()));
    drag(30 * k, 30 * k, -25 * k, 0);
    CHECK(!fl_seq_band_waits() && fl_seq_band_now() == a, "%sand back to the one that plays: nothing waits", w);
    drag(20 * k, 30 * k, 13 * k, 0);
    run(2.3);
    CHECK(fl_seq_band_now() == (a + 1) % n && !fl_seq_band_waits(), "%sone on, and it plays (%s)", w, fl_seq_band_name(fl_seq_band_now()));
    ev(VIBE_EV_BUTTON, VB_REC, 1, 0, 0);
    run(0.8);
    ev(VIBE_EV_BUTTON, VB_REC, 0, 0, 0);
    CHECK(fl_seq_band_now() == a, "%sREC held: the one before is back (%s)", w, fl_seq_band_name(fl_seq_band_now()));
    b = FL.prog;
    ev(VIBE_EV_BUTTON, VB_PLAY, 1, 0, 0);
    ev(VIBE_EV_ENCODER, VE_DATA, 0, 3, 0);
    CHECK(fl_seq_band_waits() && fl_seq_band_now() == (a + 3) % n && FL.prog == b, "%sPLAY held and DATA: three on, and no other progression yet", w);
    run(1.2);
    ev(VIBE_EV_BUTTON, VB_PLAY, 0, 0, 0);
    run(2.0);
    CHECK(FL.run == 2 && fl_seq_band_now() == (a + 3) % n, "%sPLAY let go: the song goes on, and no other band is dealt", w);
    if (stage) {
        a = fl_seq_band_now();
        pic(20, 30);
        b = fl_seq_band_now();
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, 0.5f, 0);
        CHECK(fl_seq_band_now() == b, "stage: half a step of the wheel: nothing yet");
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, 0.5f, 0);
        CHECK(fl_seq_band_now() == (b + 1) % n, "stage: the wheel after a click on it: the next by name");
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, -1, 0);
        CHECK(fl_seq_band_now() == b, "stage: and back");
        run(2.3);
        i = FL.tempo;
        pic(90, 10);
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, 2, 0);
        CHECK(FL.tempo == i + 2 && fl_seq_band_now() == b, "stage: the wheel after a click on the tempo: the tempo");
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, -2, 0);
        click(790, 250);                 /* (REPEAT 4) */
        ev(VIBE_EV_STAGE, VIBE_STAGE_WHEEL, 0, 2, 0);
        CHECK(FL.tempo == i && fl_seq_band_now() == b && FL.part == part, "stage: after a click on a pad: nothing");
    }
    CHECK(asleep() == asl && FL.part == part, "%sno click there reached the drummer behind it", w);
    a = fl_seq_band_now();
    tap(VB_REC);
    run(0.3);
    CHECK(!fl_view_band_btn(20, 30), "%swhile recording: no NEW BAND", w);
    tap(VB_REC);
    tap(VB_STOP);
    run(0.3);
    CHECK(!FL.run && !fl_view_band_btn(20, 30), "%sstopped: gone", w);
}
static int new_band_ok(void) { int f = fails; new_band(); return fails == f; }      /* (in a visit of its own) */
static int again_named(void)             /* a song that comes back with its band: the button still names it; its bass line
                                            changed by hand: no name any more, and the button is there all the same */
{
    int r;
    tap(VB_PLAY);
    run(1.0);
    r = fl_seq_band_now();
    ev(VIBE_EV_PAD, FL_BASS, 1, 1, 0);
    ev(VIBE_EV_PAD, FL_BASS, 0, 0, 0);
    tap(VB_K4);
    printf("     (%s, then %d)\n", r < 0 ? "no name" : fl_seq_band_name(r), fl_seq_band_now());
    return r >= 0 && fl_seq_band_now() < 0 && fl_view_band_btn(20, 30);
}
static int stage_only(void)
{
    static const char *const S[3] = {"A", "B", "C"};
    int i, a;
    tap(VB_PLAY);
    run(0.2);
    for (i = 2; i >= 0; i--) {
        click(1168, 150 + 100 * i);
        run(2.6);
        CHECK(FL.sec == i, "stage: %s beside the pads", S[i]);
    }
    ptr(0, 1168, 450);
    a = FL.fill;
    ptr(2, 1168, 450);
    CHECK(a, "stage: FILL");
    run(4.2);
    CHECK(!FL.fill && FL.sec == 0, "stage: and it ends in the same section");
    ptr(0, 760, 650);
    a = (int)FL.keys_down;
    ptr(1, 790, 650);
    CHECK(a && FL.keys_down && (int)FL.keys_down != a, "stage: a slide along the keys");
    ev(VIBE_EV_STAGE, VIBE_STAGE_HIDDEN, 0, 0, 0);
    CHECK(!FL.keys_down, "stage: put away with a key held: let go");
    a = FL.prog;
    ptr(0, 600, 50);
    ev(VIBE_EV_STAGE, VIBE_STAGE_HIDDEN, 0, 0, 0);
    ptr(2, 600, 50);
    CHECK(FL.prog == a, "stage: put away with a name held: no click");
    a = FL.part;
    vibe_wasm_event(VIBE_EV_STAGE, VIBE_STAGE_DOWN, 1, (float)(250 * 4096 + 790), 0);     /* a finger on REPEAT 4 */
    run(0.1);
    CHECK(FL.fx_held & 1u, "stage: a pad's effect while a finger holds it");
    vibe_wasm_event(VIBE_EV_STAGE, VIBE_STAGE_DOWN, 1, (float)(450 * 4096 + 270), 1);     /* another on the lanes' grid */
    run(0.1);
    CHECK((FL.fx_held & 0x21u) == 0x21u, "stage: and another on the picture's grid, both");
    vibe_wasm_event(VIBE_EV_STAGE, VIBE_STAGE_UP, 0, (float)(450 * 4096 + 270), 1);
    vibe_wasm_event(VIBE_EV_STAGE, VIBE_STAGE_UP, 0, (float)(250 * 4096 + 790), 0);
    run(0.1);
    CHECK(!FL.fx_held && FL.part == a, "stage: both let go");
    return 1;
}
static int screen_only(void)
{
    int i, a;
    tap(VB_PLAY);
    run(0.2);
    for (i = 0; i < 4; i++) {
        a = knob(i);
        drag(60 + 115 * i, 262, a >= 16 ? -24 : 24, 0);
        CHECK(knob(i) == a + (a >= 16 ? -8 : 8), "screen: value %d's tile dragged a quarter: %d, then %d", i + 1, a, knob(i));
        drag(60 + 115 * i, 262, 0, a >= 16 ? -24 : 24);
        CHECK(knob(i) == a, "screen: and up or down again: %d", knob(i));
    }
    click(120, 300);
    run(2.6);
    CHECK(FL.sec == 1, "screen: B over F2");
    click(40, 300);
    run(2.6);
    CHECK(FL.sec == 0, "screen: A over F1");
    a = FL.part;
    click(360, 300);
    CHECK(FL.tr[a].mute, "screen: MUTE");
    click(360, 300);
    CHECK(!FL.tr[a].mute, "screen: and awake again");
    click(440, 300);
    a = FL.part;
    click(300, 60);
    CHECK(FL.part == a, "screen: HELP, and the tap that closes it presses nothing");
    click(300, 60);
    CHECK(FL.part == FL_BASS || FL.part == FL_DRUMS, "screen: a pad's tile");
    a = fl_eng_patch_now(FL.part);
    click(300, 20);
    CHECK(fl_eng_patch_now(FL.part) == a + 1, "screen: the sound's name: the next");
    ptr(0, 250, 230);
    a = (int)FL.keys_down;
    ptr(1, 268, 230);
    CHECK(a && FL.keys_down && (int)FL.keys_down != a, "screen: a slide along the small keys");
    ptr(2, 268, 230);
    CHECK(!FL.keys_down, "screen: and let go");
    ptr(0, 430, 20);
    ptr(2, 430, 20);
    CHECK(TP.state != TAPE_EMPTY, "screen: the TAPE's box is K3");
    return 1;
}
/* a tap (2.10.2): down and up come between the same two blocks. What it plays, how long, and how loud that is */
enum { T_KEY, T_PAD, T_STAGE, T_SCREEN, T_MIDI };
static void touch(int what, int id, int d)       /* (id: a key, a pad, a note, or y * 4096 + x) */
{
    int x = id & 4095, y = id >> 12;
    if (what == T_KEY || what == T_PAD)
        vibe_wasm_event(what == T_KEY ? VIBE_EV_KEY : VIBE_EV_PAD, id, d, 0.8f, 0);
    else if (what == T_MIDI)
        vibe_wasm_event(VIBE_EV_MIDI, 0, 0, 0, (d ? 0x90 : 0x80) | id << 8 | (d ? 100 : 0) << 16);
    else if (what == T_STAGE)
        vibe_wasm_event(VIBE_EV_STAGE, d ? VIBE_STAGE_DOWN : VIBE_STAGE_UP, d, (float)id, 0);
    else
        vibe_wasm_event(VIBE_EV_TOUCH, d ? VIBE_TOUCH_DOWN : VIBE_TOUCH_UP, d, (float)(y * 512 + x), 0);
}
static const char *const PART[FL_NPART] = {"DRUMS", "BASS", "CHORDS", "LEAD"};
static double ms_on, peak_db;            /* how long something was held, as the sound has it; the loudest sample */
static int n_on;                         /* and how often it began */
static void hear_tap(double s, int fx)
{
    long i, k, n = (long)(s * RATE / BLOCK);
    uint32_t was = 0;
    float p = 0.0f;
    ms_on = 0.0;
    n_on = 0;
    for (k = 0; k < n; k++) {
        uint32_t on;
        const float *l = vibe_wasm_io() + 256;
        vibe_wasm_audio(BLOCK, 0);
        on = fx ? FL.fx_held : FL.keys_down;
        ms_on += on ? 1000.0 * BLOCK / RATE : 0.0;
        n_on += on && !was;
        was = on;
        for (i = 0; i < BLOCK; i++)
            p = fabsf(l[i]) > p ? fabsf(l[i]) : p;
    }
    peak_db = 20.0 * log10((double)p + 1e-9);
}
static int taps(void)
{
    static const struct { const char *name; int what, id; } W[] = {
        {"a key", T_KEY, 7}, {"the stage's piano", T_STAGE, 650 * 4096 + 760}, {"the screen's piano", T_SCREEN, 230 * 4096 + 250}};
    int i, f = fails, part;
    double quiet;
    for (part = 0; part < FL_NPART; part++) {
        ev(VIBE_EV_PAD, part, 1, 1, 0);
        ev(VIBE_EV_PAD, part, 0, 0, 0);
        run(2.0);
        hear_tap(0.2, 0);
        quiet = peak_db;
        for (i = 0; i < 3; i++) {
            touch(W[i].what, W[i].id, 1);
            touch(W[i].what, W[i].id, 0);
            hear_tap(0.3, 0);
            CHECK(n_on == 1 && ms_on > 90.0 && ms_on < 110.0 && peak_db > -40.0 && quiet < -60.0,
                  "%s, %s tapped: %.1f ms, %.1f dB (before it %.1f)", PART[part], W[i].name, ms_on, peak_db, quiet);
            run(2.0);
        }
    }
    touch(T_KEY, 7, 1);                  /* twice within the time the first one is given: two notes */
    touch(T_KEY, 7, 0);
    hear_tap(0.05, 0);
    i = n_on;
    touch(T_KEY, 7, 1);
    touch(T_KEY, 7, 0);
    hear_tap(0.3, 0);
    CHECK(i == 1 && ms_on > 90.0 && ms_on < 110.0, "tapped twice in 50 ms: the second has its own time (%.1f ms)", ms_on);
    touch(T_KEY, 7, 1);
    hear_tap(0.048, 0);
    touch(T_KEY, 7, 0);
    hear_tap(0.3, 0);
    CHECK(ms_on < 6.0, "a key held for 48 ms ends as it is let go (%.1f ms later)", ms_on);
    touch(T_STAGE, 650 * 4096 + 760, 1); /* a slide: each key ends as the next begins, and only the last one is a tap */
    hear_tap(0.011, 0);
    for (i = 1, part = 0; i < 6; i++) {
        vibe_wasm_event(VIBE_EV_STAGE, VIBE_STAGE_MOVE, 1, (float)(650 * 4096 + 760 + 34 * i), 0);
        hear_tap(0.011, 0);
        part += (FL.keys_down & (FL.keys_down - 1u)) != 0;
    }
    touch(T_STAGE, 650 * 4096 + 930, 0);
    hear_tap(0.3, 0);
    CHECK(!part && ms_on > 80.0 && ms_on < 100.0, "a slide over six keys: one at a time, and the last one has its time (%.1f ms)", ms_on);
    touch(T_MIDI, 60, 1);
    hear_tap(0.011, 0);
    touch(T_MIDI, 60, 0);
    quiet = ms_on;
    hear_tap(0.3, 0);
    CHECK(quiet > 5.0 && ms_on < 6.0, "a note of 11 ms on MIDI is one of 11 ms (%.1f and %.1f)", quiet, ms_on);
    tap(VB_PLAY);
    run(1.0);
    touch(T_PAD, 6, 1);
    touch(T_PAD, 6, 0);
    hear_tap(0.3, 1);
    CHECK(n_on == 1 && ms_on > 90.0 && ms_on < 110.0 && !FL.fx_held && !FL.fx_layer, "a pad's effect tapped: on for %.1f ms, then off", ms_on);
    tap(VB_STOP);
    return fails == f;
}
/* STOP while the song stands (2.10.2): what still rings ends within 60 ms, and stays away; the first STOP lets it ring */
#define STOP_AT (34 * 4096 + 1152)           /* the stage's STOP */
static double loud(double s) { hear_tap(s, 0); return peak_db; }
static void sound_of(int part, int key)
{
    ev(VIBE_EV_PAD, part, 1, 1, 0);
    ev(VIBE_EV_PAD, part, 0, 0, 0);
    touch(T_KEY, key, 1);
    loud(0.2);
}
static void stop_ends(const char *what, int on_stage)
{
    double before = loud(0.5), fade, after;
    if (on_stage) {
        touch(T_STAGE, STOP_AT, 1);
        fade = loud(0.06);
        touch(T_STAGE, STOP_AT, 0);
    } else {
        ev(VIBE_EV_BUTTON, VB_STOP, 1, 0, 0);
        fade = loud(0.06);
        ev(VIBE_EV_BUTTON, VB_STOP, 0, 0, 0);
    }
    after = loud(4.0);
    CHECK(before > -50.0 && fade < before + 1.0 && after < -90.0, "STOP ends %s: %.1f dB before it, %.1f while it fades, %.1f after",
          what, before, fade, after);
}
static int stops(void)
{
    int k, f = fails;
    double a, b;
    for (k = 0; k < FL_NKNOB; k++)
        fl_eng_knob(FL_DRUMS, k, 1.0f);
    sound_of(FL_DRUMS, 19);              /* the crash, as long as it gets */
    touch(T_KEY, 19, 0);
    loud(2.0);
    stop_ends("a long crash", 0);
    fl_eng_space(FL_SP_REPEATS, 10);
    fl_eng_space(FL_SP_TIME, 5);
    fl_eng_space(FL_SP_SHIMMER, 10);
    sound_of(FL_LEAD, 7);
    touch(T_KEY, 7, 0);
    loud(3.0);
    stop_ends("the echo with all its repeats", 1);
    sound_of(FL_CHORDS, 7);
    a = loud(1.5);
    stop_ends("a chord that is held", 0);
    touch(T_KEY, 7, 0);
    loud(0.5);
    sound_of(FL_CHORDS, 7);
    b = loud(1.5);
    touch(T_KEY, 7, 0);
    CHECK(fabs(a - b) < 2.0, "and the same key sounds as before (%.1f and %.1f dB)", a, b);
    tap(VB_STOP);
    loud(1.0);
    tap(VB_K4);                          /* the chords' style on: it plays for as long as the key is down */
    sound_of(FL_CHORDS, 7);
    loud(3.0);
    CHECK(FL.tr[FL_CHORDS].style, "the chords' style is on");
    stop_ends("a chord that is held, its style playing it", 0);
    touch(T_KEY, 7, 0);
    loud(0.5);
    sound_of(FL_CHORDS, 7);
    b = loud(1.5);
    touch(T_KEY, 7, 0);
    loud(0.1);
    CHECK(b > -30.0 && !FL.keys_down, "let go and pressed again it plays (%.1f dB)", b);
    tap(VB_STOP);
    loud(1.0);
    ev(VIBE_EV_PAD, FL_LEAD, 1, 1, 0);
    ev(VIBE_EV_PAD, FL_LEAD, 0, 0, 0);
    tap(VB_K4);                          /* the lead's style on, its keys latched */
    touch(T_KEY, 7, 1);
    loud(0.2);
    tap(VB_K4);
    touch(T_KEY, 7, 0);
    loud(3.0);
    CHECK(FL.latch, "the lead's keys are latched");
    stop_ends("the lead's latched keys", 0);
    tap(VB_PLAY);
    a = loud(0.3);
    run(4.0);
    ev(VIBE_EV_BUTTON, VB_STOP, 1, 0, 0);
    b = loud(0.06);
    ev(VIBE_EV_BUTTON, VB_STOP, 0, 0, 0);
    b = loud(0.1);
    CHECK(b > -50.0, "the first STOP lets the last notes ring (%.1f dB)", b);
    tap(VB_STOP);
    loud(1.0);
    ev(VIBE_EV_BUTTON, VB_STOP, 1, 0, 0);
    ev(VIBE_EV_BUTTON, VB_STOP, 0, 0, 0);
    loud(0.01);
    tap(VB_PLAY);
    b = loud(0.3);
    CHECK(fabs(a - b) < 1.0, "PLAY right after STOP: as loud as ever (%.1f and %.1f dB)", a, b);
    tap(VB_STOP);
    return fails == f;
}
static uint32_t rs = 1;
static int rnd(int n) { rs = rs * 1664525u + 1013904223u; return (int)((rs >> 8) % (uint32_t)n); }
static int anywhere(void)                /* a thousand clicks and drags, on both, with pages and holds in between */
{
    int i, j;
    for (i = 0; i < 1000; i++) {
        int x, y;
        stage = rnd(2);
        x = rnd(stage ? 1200 : 480);
        y = rnd(stage ? 720 : 320);
        ptr(0, x, y);
        for (j = rnd(4); j > 0; j--)
            ptr(1, x + rnd(61) - 30 < 0 ? 0 : x + rnd(31), y + rnd(31));
        if (rnd(12))
            ptr(2, x, y);
        if (!rnd(20))
            ev(VIBE_EV_BUTTON, VB_F1 + rnd(24), 1, 0, 0);
        if (!rnd(6))
            for (j = 0; j < 24; j++)
                vibe_wasm_event(VIBE_EV_BUTTON, VB_F1 + j, 0, 0, 0);
    }
    return FL.part < FL_NPART && FL.setup <= 3 && FL.tempo >= 40 && FL.tempo <= 240;
}

static int on_the_screen(void) { int f = fails; stage = 0; touches(); screen_only(); return fails == f; }
static int on_the_stage(void) { int f = fails; stage = 1; touches(); stage_only(); return fails == f; }

/* All of it, or one part, as vibe/build.sh runs them side by side: 1 the visits and the big PLAY, 2 NEW BAND, 3 the screen,
 * 4 the stage, 5 to 7 the clicks anywhere, 8 the taps, 9 STOP while the song stands */
int main(int argc, char **argv)
{
    int i, part = argc > 1 ? atoi(argv[1]) : 0;
    ST = mmap(0, 2 * sizeof *ST, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (!part || part == 1) {
        CHECK(visit(looks) && ST[0].n > 0, "a first visit that only looks: the song is kept (%d bytes)", ST[0].n);
        CHECK(visit(looks), "a second one that only looks");
        CHECK(visit(plays_stops), "the third: PLAY is the band");
        CHECK(visit(plays), "the fourth: and so again");
        memset(ST, 0, 2 * sizeof *ST);
        visit(looks);
        ST[0].b[14] &= 0x7Fu;            /* (as 2.9.3 and before kept it) */
        CHECK(visit(plays), "an older version's untouched song: PLAY is the band");
        memset(ST, 0, 2 * sizeof *ST);
        CHECK(visit(empties) && visit(silent), "a song emptied by hand stays empty");
        memset(ST, 0, 2 * sizeof *ST);
        CHECK(visit(own_band) && visit(own_again), "a song with a band of its own keeps it");
        CHECK(visit(again_named), "and NEW BAND knows its name, until it is changed by hand");
        memset(ST, 0, 2 * sizeof *ST);
        CHECK(visit(twice), "the first PLAY pressed twice in a hurry plays; after that PLAY stops and starts as ever");
        memset(ST, 0, 2 * sizeof *ST);
        CHECK(visit(in_the_dark), "and with the plugin's window closed");
        for (stage = 0; stage < 2; stage++) {
            memset(ST, 0, 2 * sizeof *ST);
            CHECK(visit(big_play), "%s: PLAY's light breathes, the big PLAY starts the band and is gone", stage ? "stage" : "screen");
            memset(ST, 0, 2 * sizeof *ST);
            visit(looks);
            CHECK(visit(big_play), "%s: and for whoever comes back", stage ? "stage" : "screen");
        }
    }
    if (!part || part == 2)
        for (stage = 0; stage < 2; stage++) {
            memset(ST, 0, 2 * sizeof *ST);
            CHECK(visit(new_band_ok), "%s: NEW BAND", stage ? "stage" : "screen");
        }
    memset(ST, 0, 2 * sizeof *ST);
    if (!part || part == 3)
        CHECK(visit(on_the_screen), "the screen");
    memset(ST, 0, 2 * sizeof *ST);
    if (!part || part == 4)
        CHECK(visit(on_the_stage), "the stage");
    for (i = 1; i <= 3; i++)
        if (!part || part == 4 + i) {
            memset(ST, 0, 2 * sizeof *ST);
            rs = (uint32_t)i;
            CHECK(visit(anywhere), "a thousand clicks and drags anywhere, %d", i);
        }
    memset(ST, 0, 2 * sizeof *ST);
    if (!part || part == 8)
        CHECK(visit(taps), "taps");
    memset(ST, 0, 2 * sizeof *ST);
    if (!part || part == 9)
        CHECK(visit(stops), "STOP while the song stands");
    printf(fails ? "click: %d FAILED\n" : "click: all passed\n", fails);
    return fails != 0;
}
