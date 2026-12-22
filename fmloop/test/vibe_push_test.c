/* Encoders 1-4 pushed (VIBE 2.9.3), as a host sends it: vibe/main.c on the SDK's own native C, with the address and
 * undefined sanitizers. Built and run by `sh fmloop/vibe/build.sh <sdk> check`.
 *
 * A host sends VB_X1 .. for a push (the web player for a click on a knob, the iPad page for a tap, the VIBE for its
 * encoders' buttons); a firmware that does not take them (vibe_extras_own) gets pads 1-4, which here chose another part
 * and put it to sleep. Asked:
 *
 *   six pushes (1-4, A, B) leave the part, its sleep, its sound and the effects as they are;
 *   every knob of every sound: turned away and pushed, as the sound was made; pushed again, as it was turned;
 *   a double click is one push, a detent that slips in with it moves nothing;
 *   an effect pad held: its values, and 4 its lock, on and off; the style page, the levels, IMPROVISE and SPACE: as a
 *   new song has them; the TAPE's level with K3 held, and K3 let go then is no tap;
 *   the note editor and the controls' page (HOME): nothing;
 *   a finger that holds an effect on the screen while HOME opens the controls, lifted: the effect ends.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "vibe.h"
#include "fl_seq.h"
#include "tape.h"
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
int vibe_wasm_extras(void);
uint16_t *vibe_wasm_draw(void);
uint16_t *vibe_wasm_stage_draw(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }
int vibe_host_store(int op, const char *name, int name_len, void *data, int len) { (void)op; (void)name; (void)name_len; (void)data; (void)len; return -1; }

#define RATE 48000.0
#define BLOCK 128
static int fails;
#define CHECK(c, ...) do { printf((c) ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)
static void run(double s) { long n = (long)(s * RATE / BLOCK + 0.5); while (n-- > 0) vibe_wasm_audio(BLOCK, 0); }
static void ev(int type, int id, int down, float value) { vibe_wasm_event(type, id, down, value, 0); run(0.02); }
static void hold(int b) { ev(VIBE_EV_BUTTON, b, 1, 0); }
static void let(int b) { ev(VIBE_EV_BUTTON, b, 0, 0); }
static void tap(int b) { hold(b); let(b); run(0.05); }
static void turn(int k, int c) { ev(VIBE_EV_ENCODER, k, 0, (float)c); }
static void click(int k)                 /* as the web player sends a click on knob k (4: A, 5: B): down and up at once */
{
    int d;
    for (d = 1; d >= 0; d--) {
        if (vibe_wasm_extras())
            vibe_wasm_event(VIBE_EV_BUTTON, VB_X1 + k, d, 0, 0);
        else if (k < 4)
            vibe_wasm_event(VIBE_EV_PAD, k, d, d ? 0.9f : 0.0f, 0);
    }
    run(0.03);
}
static void push(int k) { click(k); run(0.4); }     /* (and long enough that the next is another push) */
static void part(int p)                  /* choose a part (pressed again, the chosen part's button puts it to sleep) */
{
    if (FL.part != p) {
        hold(VB_SHIFT);
        tap(VB_F1 + p);
        let(VB_SHIFT);
    }
}
static void three(const char *what, const uint8_t *v, int k, int home, int d)   /* turned, pushed, pushed again */
{
    int was = *v, t, a, b;
    turn(k, d);
    t = *v;
    push(k);
    a = *v;
    push(k);
    b = *v;
    CHECK(was == home && t != home && a == home && b == t, "%s: %d, turned to %d, pushed %d, pushed again %d", what, was, t, a, b);
    push(k);
}

int main(void)
{
    int p, i, k, n, bad, mute, snd, st;
    alarm(300);
    vibe_wasm_init((float)RATE);
    run(0.3);
    vibe_wasm_draw();
    p = FL.part;
    snd = fl_eng_patch_now(p);
    for (i = 0; i < 6; i++)
        push(i);
    for (i = 0; i < 6; i++)
        push(i);
    for (i = 0, mute = 0; i < FL_NPART; i++)
        mute |= FL.tr[i].mute;
    CHECK(FL.part == p && !mute && fl_eng_patch_now(p) == snd && !FL.fx_held && !FL.fx_latch,
          "every encoder pushed twice: the part (%d), its sound (%d) and the effects stay, nobody asleep", FL.part, fl_eng_patch_now(p));
    /* every knob of every sound */
    for (p = 0, n = 0, bad = 0; p < FL_NPART; p++) {
        part(p);
        for (i = 0; i < fl_eng_npatch(p); i++) {
            for (k = 0; k < 4; k++, n++) {
                float made = fl_eng_knob_now(p, k), t, a, b;
                turn(k, made > 0.5f ? -9 : 9);
                t = fl_eng_knob_now(p, k);
                push(k);
                a = fl_eng_knob_now(p, k);
                push(k);
                b = fl_eng_knob_now(p, k);
                if (t == made || fabsf(a - made) > 1e-6f || b != t) {
                    bad++;
                    printf("     part %d %s knob %d: made %.3f, turned %.3f, pushed %.3f, again %.3f\n", p, fl_eng_patch_name(p, i),
                           k + 1, (double)made, (double)t, (double)a, (double)b);
                }
                push(k);
            }
            if (i + 1 < fl_eng_npatch(p))
                turn(VE_B, 1);
        }
    }
    CHECK(!bad && n > 200, "%d knobs of every part's sounds: turned and pushed, as made; pushed again, as turned", n);
    /* a double click; a detent that comes with the push */
    {
        float made = fl_eng_knob_now(FL.part, 0), t, a, b;
        turn(VE_1, made > 0.5f ? -5 : 5);
        t = fl_eng_knob_now(FL.part, 0);
        click(0);
        run(0.08);
        push(0);
        a = fl_eng_knob_now(FL.part, 0);
        push(0);
        b = fl_eng_knob_now(FL.part, 0);
        CHECK(a == made && b == t, "a double click is one push (%.2f), the next brings yours (%.2f)", (double)a, (double)b);
        click(0);
        turn(VE_1, 1);
        a = fl_eng_knob_now(FL.part, 0);
        run(0.4);
        turn(VE_1, 1);
        CHECK(a == made && fl_eng_knob_now(FL.part, 0) != made, "a detent that slips in with a push moves nothing, a later one does");
        push(0);
    }
    /* an effect pad held: REPEAT 8 (pad 6), its length and its lock */
    ev(VIBE_EV_PAD, 5, 1, 0.8f);
    k = FL.fx_focus - 1;
    CHECK(k >= 0, "pad 6 holds an effect (key %d)", k);
    if (k >= 0) {
        three("its first value", &FL.fx_slot[k].v[0], 0, FL.fx_slot[k].v[0], 2);
        click(3);
        i = FL.fx_latch >> k & 1;
        run(0.4);
        push(3);
        CHECK(i && !(FL.fx_latch >> k & 1), "encoder 4: locked, and free again");
    }
    ev(VIBE_EV_PAD, 5, 0, 0);
    /* the style page (K4 held), the levels (K2), IMPROVISE (K2 again), SPACE (a third time) */
    part(FL_CHORDS);
    tap(VB_K4);                          /* a style */
    st = FL.tr[FL_CHORDS].style;
    hold(VB_K4);
    {
        const uint8_t *v = fl_seq_style_vals(FL_CHORDS);
        for (k = 0; k < 4 && fl_style_n(fl_seq_style_engine(FL_CHORDS), k) < 3; k++)
            ;
        three("a style's value", &v[k & 3], k & 3, v[k & 3], v[k & 3] ? -1 : 1);
    }
    let(VB_K4);
    run(0.1);
    CHECK(FL.tr[FL_CHORDS].style == st, "K4 let go after it: the style stays (%d)", st);
    tap(VB_K2);
    three("a part's level", &FL.level[1], 1, FL_LEVEL_HOME, -7);
    tap(VB_K2);
    three("IMPROVISE", &FL.imp[2], 2, 0, 3);
    tap(VB_K2);
    three("SPACE's first", &FL.space[0], 0, fl_eng_space_home(0), 1);
    turn(VE_A, 2);
    three("an ECHO send", &FL.space[FL.space_row * 4 + 3], 3, FL_SP_SEND_HOME, 2);
    tap(VB_RETURN);
    /* the TAPE, K3 held */
    hold(VB_K3);
    turn(VE_1, -8);
    {
        float t = TP.level, a;
        push(0);
        a = TP.level;
        push(0);
        CHECK(t < 0.6f && a == TAPE_LEVEL_HOME && TP.level == t, "K3 held: the TAPE's level %.2f, pushed %.2f, pushed again %.2f",
              (double)t, (double)a, (double)TP.level);
        push(0);
    }
    let(VB_K3);
    run(0.2);
    CHECK(TP.state == TAPE_EMPTY && !FL.run, "K3 let go after it is no tap: nothing records");
    /* the controls' page */
    turn(VE_2, 4);
    {
        float t = fl_eng_knob_now(FL.part, 1);
        tap(VB_HOME);
        push(1);
        tap(VB_HOME);
        CHECK(fl_eng_knob_now(FL.part, 1) == t, "under the controls' page a push does nothing");
    }
    /* a finger on the screen's REPEAT 4 as HOME comes (the pad's place: 240 + 30, 38 + 60): lifted, the effect ends */
    ev(VIBE_EV_TOUCH, VIBE_TOUCH_DOWN, 1, (float)(98 * 512 + 270));
    k = FL.fx_held != 0;
    tap(VB_HOME);
    ev(VIBE_EV_TOUCH, VIBE_TOUCH_UP, 0, (float)(98 * 512 + 270));
    run(0.1);
    CHECK(k && !FL.fx_held, "a finger on an effect as the controls' page comes: lifted, the effect ends");
    tap(VB_HOME);
    /* the note editor: a loop of the lead, K1 held */
    part(FL_LEAD);
    tap(VB_PLAY);
    run(0.5);
    tap(VB_REC);
    for (i = 0; i < 8; i++) {
        ev(VIBE_EV_KEY, 12 + i, 1, 0.8f);
        run(0.15);
        ev(VIBE_EV_KEY, 12 + i, 0, 0);
        run(0.1);
    }
    tap(VB_REC);
    run(5.0);
    tap(VB_STOP);
    hold(VB_K1);
    run(1.3);
    let(VB_K1);
    {
        float v[4];
        fl_track was = FL.tr[FL_LEAD];
        for (i = 0; i < 4; i++)
            v[i] = fl_eng_knob_now(FL_LEAD, i);
        for (i = 0; i < 4; i++)
            push(i);
        for (i = 0, bad = 0; i < 4; i++)
            bad += v[i] != fl_eng_knob_now(FL_LEAD, i);
        CHECK(FL.edit && !bad && !memcmp(&was, &FL.tr[FL_LEAD], sizeof was), "in the note editor (%d notes) a push changes nothing",
              FL.tr[FL_LEAD].n);
    }
    vibe_wasm_draw();
    vibe_wasm_stage_draw();
    printf(fails ? "push: %d FAILED\n" : "push: all passed\n", fails);
    return fails != 0;
}
