/* Plays FMLOOP for a minute as a person would and takes pictures of its screen along the way, so the picture can be
 * looked at without an FM-1. The same timing model as seq_test.c; the screen is drawn 60 times a second, band by
 * band, only the bands that say they changed (so this also counts how much the FM-1 would have to send its screen).
 * A host program: view_shot <directory>. Writes NN-name.ppm there. SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/fl_seq.h"
#include "../app/fl_view.h"

#define BLOCK 256
#define FRAME 735                       /* samples a picture: 60 a second */
static int32_t out[BLOCK * 2];
static double world, next_frame;
static uint16_t band_px[FL_VIEW_W * FL_BAND_MAXH], screen[240 * 240];
static long frames, drawn[FL_NBAND], rows;
static const char *dir = ".";
static int shots;

typedef struct { double t; int kind, id, val; } act;
static act acts[4096];
static int nact;
static void add(double t, int kind, int id, int val)
{
    int i = nact++;
    while (i > 0 && acts[i - 1].t > t) {
        acts[i] = acts[i - 1];
        i--;
    }
    acts[i].t = t; acts[i].kind = kind; acts[i].id = id; acts[i].val = val;
}
static void picture(void)
{
    int b;
    fl_view_tick((uint32_t)(world * 1000.0 / FL_SR));
    for (b = 0; b < FL_NBAND; b++)
        if (fl_view_dirty(b)) {
            fl_view_draw(b, band_px);
            memcpy(screen + FL_BANDS[b].y * 240, band_px, (size_t)FL_BANDS[b].h * 240 * 2);
            drawn[b]++;
            rows += FL_BANDS[b].h;
        }
    frames++;
}
static void block(void)
{
    uint32_t now_ms = (uint32_t)(world * 1000.0 / FL_SR);
    int n = 0;
    while (n < nact && acts[n].t <= world) {
        uint32_t ms = (uint32_t)ceil(acts[n].t * 1000.0 / FL_SR);
        if (acts[n].kind == 0)
            fl_seq_key(acts[n].id, acts[n].val, ms);
        else if (acts[n].kind == 1)
            fl_seq_button(acts[n].id, acts[n].val, ms);
        else
            fl_seq_turn(acts[n].id, acts[n].val);
        n++;
    }
    memmove(acts, acts + n, (size_t)(nact - n) * sizeof(act));
    nact -= n;
    fl_seq_render(out, BLOCK, 1.0f, now_ms);
    world += BLOCK;
    while (next_frame <= world) {
        picture();
        next_frame += FRAME;
    }
}
static void run_ms(double ms)
{
    double end = world + ms * FL_SR / 1000.0;
    while (world < end)
        block();
}
static double spt(void) { return FL_SR * 60.0 / (FL.tempo * 960.0); }
static double when(int32_t t) { return world + BLOCK + (t - FL.tick) * spt(); }
static void run_to(int32_t t)
{
    while (FL.run && when(t) > world + 2 * BLOCK)
        block();
}
static void key_at(int32_t t, int k, int dur)
{
    double w = when(t);
    add(w, 0, k, 1);
    add(w + dur * spt(), 0, k, 0);
}
static void tap_at(int32_t t, int b)
{
    double w = when(t);
    add(w, 1, b, 1);
    add(w + 0.05 * FL_SR, 1, b, 0);
}
static void tap(int b)
{
    add(world, 1, b, 1);
    add(world + 0.05 * FL_SR, 1, b, 0);
    run_ms(80);
}
static void turn(int e, int n)
{
    add(world, 2, e, n);
    run_ms(12);
}
static void shot(const char *name)
{
    char path[512];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s/%02d-%s.ppm", dir, ++shots, name);
    f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240 * 240; i++) {
        unsigned c = screen[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
        fputc((int)(r << 3 | r >> 2), f);
        fputc((int)(g << 2 | g >> 4), f);
        fputc((int)(b << 3 | b >> 2), f);
    }
    fclose(f);
    printf("  %s  (tick %d, part %d, run %d, rec %d)\n", path, (int)FL.tick, FL.part, FL.run, FL.rec);
}

/* white key n (0..15) as a key number */
static int wk(int n)
{
    static const uint8_t WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    return WK[n];
}

int main(int argc, char **argv)
{
    int i, bar;
    int32_t t0;
    if (argc > 1)
        dir = argv[1];
    fl_eng_init();
    fl_seq_init();
    fl_view_init();
    run_ms(400);
    shot("empty");

    /* DRUMS: REC from a stop counts a bar in */
    tap(FL_B_SEL);
    tap(FL_B_REC);
    run_to(-2 * FL_PPQ + 100);
    shot("count-in");
    for (bar = 0; bar < 2; bar++) {
        t0 = bar * FL_BAR;
        key_at(t0, wk(0), 100);
        key_at(t0 + 960, wk(2), 100);
        key_at(t0 + 1920, wk(0), 100);
        key_at(t0 + 2400, wk(0), 100);
        key_at(t0 + 2880, wk(2), 100);
        for (i = 0; i < 8; i++)
            key_at(t0 + i * 480 + 3, wk(4), 60);
    }
    run_to(FL_BAR + 1000);
    shot("first-take");
    tap_at(2 * FL_BAR - 200, FL_B_REC);          /* a little early: it closes on the bar line */
    run_to(2 * FL_BAR + 150);
    shot("hatch");
    run_to(2 * FL_BAR + 700);
    shot("hatched");

    /* BASS plays by itself; CHORDS follow a progression */
    tap(FL_B_ENV);
    tap(FL_B_ARP);
    run_ms(300);
    shot("bass-style");
    tap(FL_B_LFO);
    turn(FL_E_ALGO, 14);
    run_ms(500);
    shot("progression-chosen");
    run_to((FL.tick / FL_BAR + 3) * FL_BAR + 300);
    shot("chords");
    run_to((FL.tick / FL_BAR + 1) * FL_BAR + 1500);
    shot("chords-later");

    /* LEAD: two takes of a tune over it */
    tap(FL_B_EDIT);
    t0 = (FL.tick / FL_BAR + 1) * FL_BAR;
    tap_at(t0 - 900, FL_B_REC);
    for (i = 0; i < 16; i++)
        key_at(t0 + i * 480, wk(7 + (i * 3) % 6), 300);
    run_to(t0 + 2 * FL_BAR - 300);
    shot("lead-first-take");
    tap_at(t0 + 2 * FL_BAR - 100, FL_B_REC);
    run_to(t0 + 2 * FL_BAR + 400);
    tap_at(t0 + 4 * FL_BAR - 700, FL_B_REC);     /* a layer */
    for (i = 0; i < 6; i++)
        key_at(t0 + 4 * FL_BAR + i * 960 + 240, wk(9 + (i * 2) % 5), 400);
    run_to(t0 + 5 * FL_BAR + 1300);
    shot("lead-layer");
    run_to(t0 + 6 * FL_BAR + 200);
    for (i = 0; i < 6; i++)
        key_at(t0 + 6 * FL_BAR + i * 960 + 600, wk(11 + (i * 2) % 4), 200);
    run_to(t0 + 8 * FL_BAR + 200);
    for (i = 0; i < 6; i++)
        key_at(t0 + 8 * FL_BAR + i * 960 + 700, wk(8 + i % 4), 200);
    run_to(t0 + 10 * FL_BAR + 200);
    tap(FL_B_REC);
    run_to(t0 + 10 * FL_BAR + 1300);
    shot("lead-grown");

    /* the effect keys: one locked with knob 4, one held with its own knobs turned, one given another effect; then
       FX alone (the four levels); then what stays when FX is let go */
    add(world, 1, FL_B_FX, 1);
    run_ms(60);
    add(world, 0, wk(3), 1);
    run_ms(200);
    turn(FL_E_K4, 1);
    run_ms(200);
    add(world, 0, wk(3), 0);
    run_ms(200);
    add(world, 0, wk(9), 1);
    run_ms(100);
    turn(FL_E_K1, -8);
    turn(FL_E_K3, 2);
    run_ms(300);
    shot("effects");
    add(world, 0, wk(9), 0);
    run_ms(100);
    add(world, 0, wk(15), 1);
    run_ms(100);
    turn(FL_E_SELECT, -3);
    run_ms(300);
    shot("effect-swapped");
    add(world, 1, FL_B_HOME, 1);                 /* HOME: that key as it came */
    add(world + 0.05 * FL_SR, 1, FL_B_HOME, 0);
    run_ms(200);
    add(world, 0, wk(15), 0);
    run_ms(1300);
    shot("effect-levels");
    add(world, 1, FL_B_FX, 0);
    run_ms(300);
    shot("effect-stays");

    /* DRUMS asleep */
    tap(FL_B_SEL);
    tap(FL_B_SEL);
    run_ms(900);
    shot("drums-asleep");
    run_ms(900);
    shot("drums-asleep-2");
    tap(FL_B_SEL);

    /* CHORDS by hand: a black key held and one that stays */
    tap(FL_B_HOME);
    tap(FL_B_LFO);
    turn(FL_E_ALGO, -30);
    run_ms(1300);
    add(world, 0, 13, 1);
    add(world + 3000, 0, 13, 0);
    add(world + 9000, 0, 13, 1);
    add(world + 12000, 0, 13, 0);
    run_ms(500);
    add(world, 0, 10, 1);
    run_ms(100);
    add(world, 0, wk(5), 1);
    run_ms(700);
    shot("chord-by-hand");
    add(world, 0, wk(5), 0);
    add(world, 0, 10, 0);
    run_ms(200);

    /* the sections: SEQ tapped in the middle of a bar, B waits for the line and the drums fill up to it; then B,
       which is the same as A; then SEQ held: the part buttons as A, B, C and FILL */
    {
        int32_t line = (FL.tick / FL_BAR + 1) * FL_BAR;
        run_to(line + 1500);
        tap(FL_B_SEQ);
        run_to(line + 2900);
        shot("section-waits");
        while (FL.sec != 1)
            run_ms(20);
        run_ms(260);
        shot("section-b");
        add(world, 1, FL_B_SEQ, 1);
        run_ms(700);
        shot("sections-held");
        add(world, 1, FL_B_SEQ, 0);
        run_ms(100);
        add(world, 1, FL_B_SEQ, 1);      /* SEQ held, A B A C tapped: a chain */
        for (i = 0; i < 4; i++) {
            static const int CB[4] = {FL_B_SEL, FL_B_ENV, FL_B_SEL, FL_B_LFO};
            add(world + (0.1 + 0.15 * i) * FL_SR, 1, CB[i], 1);
            add(world + (0.15 + 0.15 * i) * FL_SR, 1, CB[i], 0);
        }
        run_ms(800);
        shot("chain-held");
        add(world, 1, FL_B_SEQ, 0);
        run_ms(100);
        run_to((FL.tick / FL_BAR + 1) * FL_BAR + 600);
        shot("chain");
        tap(FL_B_SEQ);                   /* SEQ tapped: the chain lets go */
    }

    /* each sound its own creature: other sounds for the bass and the chords */
    tap(FL_B_ENV);
    turn(FL_E_PRESET, 5);
    tap(FL_B_LFO);
    turn(FL_E_PRESET, 9);
    run_ms(600);
    shot("other-sounds");
    turn(FL_E_PRESET, -9);
    tap(FL_B_ENV);
    turn(FL_E_PRESET, -5);

    /* the setup page */
    tap(FL_B_GLO);
    turn(FL_E_SELECT, 2);
    turn(FL_E_K2, -3);                   /* the setup page's knobs: the levels */
    fl_view_stats(31, 0);
    run_ms(200);
    shot("setup");
    turn(FL_E_K2, 3);
    /* GLO again: the DICE page. The bass and the lead improvise on their loops; a few bars later, what each plays */
    tap(FL_B_GLO);
    turn(FL_E_K2, 4);
    turn(FL_E_K4, 7);
    run_ms(200);
    shot("dice");
    run_ms(9000);
    shot("dice-now");
    tap(FL_B_GLO);                       /* a third time: the main page, where they dance as they improvise */
    run_ms(1500);
    shot("improvising");

    /* stopped, then a new song */
    tap(FL_B_PLAY);
    run_ms(600);
    shot("stopped");

    /* another meter. With loops there the setup page says why it stays; a new song, then 7/8 with the progression
     * and the bass line made for it: the long beat and the two short ones, the bar of seven in the lanes */
    tap(FL_B_GLO);
    turn(FL_E_SELECT, -20);
    turn(FL_E_SELECT, FL_SET_METER);
    turn(FL_E_PRESET, 3);
    run_ms(200);
    shot("meter-stays");
    tap(FL_B_HOME);
    add(world, 1, FL_B_HOME, 1);
    add(world + 2.2 * FL_SR, 1, FL_B_HOME, 0);
    run_ms(2300);
    tap(FL_B_GLO);
    turn(FL_E_PRESET, 3);
    run_ms(1300);
    shot("meter-seven");
    turn(FL_E_SELECT, -20);
    turn(FL_E_PRESET, 3);                /* KEY Eb: F Dorian's notes */
    tap(FL_B_HOME);
    turn(FL_E_ALGO, -99);                /* HIDEOUT, the thirtieth */
    turn(FL_E_ALGO, 30);
    tap(FL_B_SEL);
    tap(FL_B_ARP); tap(FL_B_ARP);
    tap(FL_B_ENV);
    for (i = 0; i < 12 && strcmp(fl_seq_style_name(FL_BASS), "CLIMB"); i++)
        tap(FL_B_ARP);
    tap(FL_B_PLAY);
    run_to(3360 + 1700);
    shot("seven-eight");
    run_to(3 * 3360 + 2600);
    shot("seven-eight-last-beat");
    tap(FL_B_PLAY);

    /* (FM-1 2.3) FADE at 6: three layers of drums, the older ones darker, the oldest dim; then the erase head going
     * through them, and HAT PARTY, the twelfth row, with the list moved up */
    fl_eng_init();
    fl_seq_init();
    fl_view_init();
    run_ms(100);
    tap(FL_B_GLO);
    turn(FL_E_SELECT, -20);
    turn(FL_E_SELECT, FL_SET_FADE);
    turn(FL_E_PRESET, 6);
    run_ms(200);
    shot("fade-row");
    turn(FL_E_SELECT, 20);
    run_ms(200);
    shot("setup-last-row");
    tap(FL_B_HOME);
    FL.countin = 0;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    for (i = 0; i < 4; i++)
        key_at(i * 960, wk(0), 100);
    tap_at(FL.bar - 600, FL_B_REC);
    run_to(FL.bar + 300);
    for (bar = 1; bar <= 2; bar++) {     /* a layer of snares, then one of hats */
        int32_t line = (FL.tick / FL.bar + 1) * FL.bar;
        tap_at(line - 600, FL_B_REC);
        for (i = 0; i < 4; i++)
            key_at(line + i * 960 + (bar == 1 ? 480 : 240), wk(bar == 1 ? 2 : 5), 100);
        tap_at(line + FL.bar - 600, FL_B_REC);
        run_to(line + FL.bar + 300);
    }
    run_ms(300);
    shot("fade-layers");
    {
        int32_t line = (FL.tick / FL.bar + 1) * FL.bar;
        add(when(line) - 0.2 * FL_SR, 1, FL_B_FX, 1);
        add(when(line) - 0.1 * FL_SR, 1, FL_B_REC, 1);
        add(when(line), 1, FL_B_FX, 0);
        run_to(line + 1800);
        shot("erasing");
        add(world, 1, FL_B_REC, 0);
        run_ms(300);
        shot("erased");
    }
    /* (2.4) the effects inside the voices, on SOLO's key: SSG-EG two on round the pool, BAND LFO one more */
    add(world, 1, FL_B_FX, 1);
    run_ms(60);
    add(world, 0, wk(15), 1);
    run_ms(100);
    turn(FL_E_SELECT, 2);
    run_ms(400);
    shot("ssg-eg");
    turn(FL_E_SELECT, 1);
    run_ms(400);
    shot("band-lfo");
    add(world, 1, FL_B_HOME, 1);                 /* HOME: the key as it came */
    add(world + 0.05 * FL_SR, 1, FL_B_HOME, 0);
    run_ms(200);
    add(world, 0, wk(15), 0);
    add(world, 1, FL_B_FX, 0);
    run_ms(200);
    tap(FL_B_PLAY);
    printf("pictures: %ld frames; bands drawn head %ld, stage %ld, lanes %ld, knobs %ld; %.0f rows a frame of 240\n",
           frames, drawn[0], drawn[1], drawn[2], drawn[3], (double)rows / (double)frames);
    return 0;
}
