/* INTENSITY (VIBE 2.6.0) as a host plays it: vibe/main.c on the SDK's own native C, with the address and undefined
 * sanitizers. Built and run by `sh fmloop/vibe/build.sh <sdk> check`.
 *
 *   the band of the first PLAY at each of the eight levels, set with SHIFT + B: only the drums of the level are
 *   struck (0 the kick; 1 the snare, clap, rim; 2 the hats; 7 all of it), the bass comes in at 3 on the beat alone and
 *   at 4 whole, the chords at 5, a recorded lead loop at 6; nothing is lost at 7 (ALL);
 *   the lead played by hand sounds at 0 too (INTENSITY thins what the loops and the band play, never the hands);
 *   the DAW's parameter, the expression pedal and the stage's strip set it, and the DAW hears every change back;
 *   the screen and the stage draw at every level (the sanitizers watch).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "vibe.h"
#include "fl_seq.h"
float *vibe_wasm_io(void);
void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_audio(int frames, int has_input);
const void *vibe_wasm_param_info(int i);
int vibe_wasm_param_count(void);
float vibe_wasm_param_value(int i);
void vibe_wasm_param_set(int i, float v);
uint16_t *vibe_wasm_draw(void);
uint16_t *vibe_wasm_stage_draw(void);
void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }
int vibe_host_store(int op, const char *name, int name_len, void *data, int len) { (void)op; (void)name; (void)name_len; (void)data; (void)len; return -1; }

#define RATE 48000.0
#define BLOCK 128
static int fails;
#define CHECK(c, ...) do { printf((c) ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)

/* what was heard: each drum's strikes, each part's notes begun (the bass's also off the beat) */
static unsigned dseen[FL_NDRUM], dhits[FL_NDRUM];
static int vh[64], vn[64], vp[64], notes[FL_NPART], bass_off;
static uint32_t vid[64];
static void listen(void)
{
    int i, nv = fl_eng_nvoice();
    for (i = 0; i < FL_NDRUM; i++) {
        float v;
        unsigned h = fl_eng_drum_hits(i, &v);
        dhits[i] += (uint8_t)(h - dseen[i]);     /* (the engine counts in eight bits) */
        dseen[i] = h;
    }
    for (i = 0; i < nv && i < 64; i++) {
        int p, n, held;
        uint32_t id;
        float v;
        held = fl_eng_voice(i, &p, &n, &id, &v);
        if (held && (!vh[i] || id != vid[i] || n != vn[i] || p != vp[i])) {
            notes[p]++;
            if (p == FL_BASS) {          /* (a block is 5 ticks at 120: a note on the beat is near one) */
                int32_t d = FL.tick % FL.bar % 960;
                if (d > 140 && d < 820)
                    bass_off++;
            }
        }
        vh[i] = held;
        vid[i] = id;
        vn[i] = n;
        vp[i] = p;
    }
}
static void blk(void) { vibe_wasm_audio(BLOCK, 0); listen(); }
static void run(double s) { long n = (long)(s * RATE / BLOCK + 0.5); while (n-- > 0) blk(); }
static void draw(void) { vibe_wasm_draw(); vibe_wasm_stage_draw(); }    /* (as a host draws: the SDK's own) */
static void ev(int type, int id, int down, float value, int midi) { vibe_wasm_event(type, id, down, value, midi); run(0.02); }
static void button(int b) { ev(VIBE_EV_BUTTON, b, 1, 0, 0); ev(VIBE_EV_BUTTON, b, 0, 0, 0); }
static void forget(void) { memset(dhits, 0, sizeof dhits); memset(notes, 0, sizeof notes); bass_off = 0; }
static double bars(int n) { return (double)n * (double)FL.bar / 960.0 * 60.0 / (double)FL.tempo; }
static int P;                            /* the parameter "intensity" */
static void shift_b(int c)               /* SHIFT + B, c detents */
{
    ev(VIBE_EV_BUTTON, VB_SHIFT, 1, 0, 0);
    ev(VIBE_EV_ENCODER, VE_B, 0, (float)c, 0);
    ev(VIBE_EV_BUTTON, VB_SHIFT, 0, 0, 0);
    draw();
}
static int struck(int lo, int hi)        /* drums lo..hi struck */
{
    int d, n = 0;
    for (d = lo; d <= hi; d++)
        n += (int)dhits[d];
    return n;
}

int main(void)
{
    static const uint8_t LAYER[FL_NDRUM] = {0, 0, 1, 1, 1, 2, 7, 2, 7, 7, 7, 7, 7, 7, 7, 7};
    int i, lv, full[FL_NPART], d, stray;
    alarm(300);
    vibe_wasm_init((float)RATE);
    for (i = 0; i < vibe_wasm_param_count(); i++)
        if (!strcmp(((const vibe_param *)vibe_wasm_param_info(i))->id, "intensity"))
            P = i;
    CHECK(P > 0 && vibe_wasm_param_value(P) == (float)FL_INTEN_MAX, "the parameter \"intensity\" (%d) starts at ALL", P);
    run(0.3);
    draw();
    button(VB_PLAY);                     /* a first open: the band */
    run(2.0);
    /* a lead loop: LEAD chosen (SHIFT + F4), REC, two bars of notes, REC: it closes on the bar line */
    if (FL.part != FL_LEAD) {            /* (pressed again, the chosen part's button puts it to sleep) */
        ev(VIBE_EV_BUTTON, VB_SHIFT, 1, 0, 0);
        button(VB_F4);
        ev(VIBE_EV_BUTTON, VB_SHIFT, 0, 0, 0);
    }
    button(VB_REC);
    for (i = 0; i < 16; i++) {
        ev(VIBE_EV_MIDI, 0, 0, 0, 0x90 | (72 + (i * 5) % 12) << 8 | 100 << 16);
        run(bars(2) / 16.0 - 0.04);
        ev(VIBE_EV_MIDI, 0, 0, 0, 0x80 | (72 + (i * 5) % 12) << 8);
    }
    button(VB_REC);
    run(bars(2));
    CHECK(fl_seq_stage(FL_LEAD) && !FL.tr[FL_LEAD].mute, "a lead loop was recorded (%d bars, %d notes)", FL.tr[FL_LEAD].bars,
          FL.tr[FL_LEAD].n);
    forget();
    run(bars(4));
    for (i = 0; i < FL_NPART; i++)
        full[i] = notes[i];
    CHECK(struck(0, 1) && struck(2, 4) && struck(5, 7) && full[FL_BASS] && full[FL_CHORDS] && full[FL_LEAD],
          "ALL: kicks %d, snares %d, hats %d; notes: bass %d, chords %d, lead %d", struck(0, 1), struck(2, 4), struck(5, 7),
          full[FL_BASS], full[FL_CHORDS], full[FL_LEAD]);
    for (lv = FL_INTEN_MAX - 1; lv >= 0; lv--) {
        shift_b(-1);
        CHECK(fl_seq_intensity() == lv && vibe_wasm_param_value(P) == (float)lv, "SHIFT + B: level %d (%s), the DAW hears %.0f",
              lv, fl_seq_intensity_name(lv), (double)vibe_wasm_param_value(P));
        run(bars(1));
        forget();
        run(bars(4));
        draw();
        for (d = 0, stray = 0; d < FL_NDRUM; d++)
            if (LAYER[d] > lv)
                stray += (int)dhits[d];
        CHECK(!stray && struck(0, 1) > 0 && (lv < 1 || struck(2, 4) > 0) && (lv < 2 || struck(5, 7) > 0),
              "  drums of level %d only: kicks %d, snares %d, hats %d, others %d", lv, struck(0, 1), struck(2, 4),
              struck(5, 7), stray);
        CHECK((lv >= 3) == (notes[FL_BASS] > 0) && (lv >= 5) == (notes[FL_CHORDS] > 0) && (lv >= 6) == (notes[FL_LEAD] > 0),
              "  notes: bass %d, chords %d, lead %d", notes[FL_BASS], notes[FL_CHORDS], notes[FL_LEAD]);
        if (lv == 3)
            CHECK(!bass_off && notes[FL_BASS] < full[FL_BASS], "  the bass on the beat alone: %d of %d notes, %d off the beat",
                  notes[FL_BASS], full[FL_BASS], bass_off);
        if (lv == 4)
            CHECK(notes[FL_BASS] >= full[FL_BASS] - 2, "  all of the bass: %d notes (%d at ALL)", notes[FL_BASS], full[FL_BASS]);
    }
    shift_b(-3);
    CHECK(fl_seq_intensity() == 0, "SHIFT + B stops at KICK");
    forget();                            /* the hands: the lead's keys at level 0 */
    for (i = 0; i < 4; i++) {
        ev(VIBE_EV_MIDI, 0, 0, 0, 0x90 | (84 + i) << 8 | 100 << 16);
        run(0.2);
        ev(VIBE_EV_MIDI, 0, 0, 0, 0x80 | (84 + i) << 8);
    }
    CHECK(notes[FL_LEAD] >= 4, "KICK: the lead's keys played by hand sound (%d notes)", notes[FL_LEAD]);
    vibe_wasm_param_set(P, 5.0f);        /* the DAW */
    vibe_wasm_event(VIBE_EV_PARAM, P, 0, 5.0f, 0);
    run(0.1);
    draw();
    CHECK(fl_seq_intensity() == 5, "the DAW sets CHORDS (%d)", fl_seq_intensity());
    run(0.5);                            /* (a value the DAW set is not answered for 400 ms: main.c params_out) */
    ev(VIBE_EV_PEDAL, VIBE_PEDAL_EXPR, 0, 0.0f, 0);
    draw();
    CHECK(fl_seq_intensity() == 0 && vibe_wasm_param_value(P) == 0.0f, "an expression pedal at the heel: KICK (%d), the DAW hears %.0f",
          fl_seq_intensity(), (double)vibe_wasm_param_value(P));
    ev(VIBE_EV_PEDAL, VIBE_PEDAL_EXPR, 0, 0.6f, 0);
    draw();
    CHECK(fl_seq_intensity() == 4, "at 60 %%: BASSLINE (%d)", fl_seq_intensity());
    ev(VIBE_EV_STAGE, VIBE_STAGE_DOWN, 1, (float)((506 + 20) * 4096 + 744 + 6 * 56 + 20), 0);   /* LEAD on the strip */
    draw();
    CHECK(fl_seq_intensity() == 6, "the stage's strip: LEAD (%d)", fl_seq_intensity());
    ev(VIBE_EV_STAGE, VIBE_STAGE_MOVE, 1, (float)((506 + 20) * 4096 + 744 + 7 * 56 + 20), 0);   /* along it to ALL */
    ev(VIBE_EV_STAGE, VIBE_STAGE_UP, 0, (float)((506 + 20) * 4096 + 744 + 7 * 56 + 20), 0);
    draw();
    CHECK(fl_seq_intensity() == FL_INTEN_MAX, "dragged along it: ALL (%d)", fl_seq_intensity());
    run(bars(1));
    forget();
    run(bars(4));
    CHECK(notes[FL_BASS] * 10 >= full[FL_BASS] * 9 && notes[FL_CHORDS] * 10 >= full[FL_CHORDS] * 9 &&
          notes[FL_LEAD] * 10 >= full[FL_LEAD] * 9 && notes[FL_LEAD] > 0,
          "ALL again: bass %d, chords %d, lead %d (%d, %d, %d before)", notes[FL_BASS], notes[FL_CHORDS], notes[FL_LEAD],
          full[FL_BASS], full[FL_CHORDS], full[FL_LEAD]);
    /* (2.2) NEW in the VIBE: PLAY held brings in a new band at the next bar line (here a lead loop plays, so the drums,
     * the bass and the progression change and the lead goes on); STOP stops at once; PLAY's tap stops as it comes up */
    {
        uint8_t b0 = FL.tr[FL_DRUMS].style, p0 = FL.prog, l0 = FL.tr[FL_LEAD].bars;
        int k0 = fl_eng_patch_now(FL_DRUMS);
        ev(VIBE_EV_BUTTON, VB_PLAY, 1, 0, 0);
        run(0.9);
        ev(VIBE_EV_BUTTON, VB_PLAY, 0, 0, 0);
        draw();
        CHECK(FL.run == 2 && fl_seq_band_waits(), "PLAY held: the song plays on, a new band waits for the bar line (%d)",
              fl_seq_band_waits());
        run(bars(1) + 0.1);
        draw();
        CHECK(!fl_seq_band_waits() && (FL.tr[FL_DRUMS].style != b0 || FL.prog != p0) && fl_eng_patch_now(FL_DRUMS) != k0 &&
              FL.tr[FL_LEAD].bars == l0, "at the line: beat %d (was %d), progression %d (was %d), kit %d (was %d), the lead loop kept",
              FL.tr[FL_DRUMS].style, b0, FL.prog, p0, fl_eng_patch_now(FL_DRUMS), k0);
        button(VB_STOP);
        CHECK(FL.run == 0, "STOP: stopped at once (%d)", FL.run);
        button(VB_PLAY);
        CHECK(FL.run == 2, "PLAY tapped: playing (%d)", FL.run);
        ev(VIBE_EV_BUTTON, VB_PLAY, 1, 0, 0);
        run(0.1);
        CHECK(FL.run == 2, "PLAY going down while it plays: still playing (%d)", FL.run);
        ev(VIBE_EV_BUTTON, VB_PLAY, 0, 0, 0);
        CHECK(FL.run == 0, "and stopped as it comes up (%d)", FL.run);
    }
    if (fails) {
        printf("intensity: %d failed\n", fails);
        return 1;
    }
    printf("intensity: all passed\n");
    return 0;
}
