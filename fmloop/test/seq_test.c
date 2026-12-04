/* Plays FMLOOP the way a person would, against a model of the FM-1's timing, and checks what it did.
 *
 * The model: the audio interrupt asks for a block of BLOCK frames at a time; that block is heard one block later
 * (the two halves of the I2S buffer). A key is seen by the 1 kHz timer at the next whole millisecond. So when the
 * test says "press on beat 2", it means: at the moment beat 2 comes out of the speaker. What the looper stored is
 * then compared with what was meant. A host program. SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/fl_seq.h"

#define BLOCK 256
void fl_eng_dump(void);
static int32_t out[BLOCK * 2];
static double world;                    /* samples since the start: the time at the player's ear */
static long blocks;
static int fails, checks;
static double first_sound = -1;         /* the world time the output first left silence since it was last cleared */

/* things the player will do, by world time */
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
static void block(void)
{
    uint32_t now_ms = (uint32_t)(world * 1000.0 / FL_SR);
    int i, n = 0;
    while (n < nact && acts[n].t <= world) {     /* what the timer interrupt has seen by now */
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
    for (i = 0; i < BLOCK && first_sound < 0; i++)
        if (abs(out[2 * i]) > 2000)
            first_sound = world + BLOCK + i;     /* heard a block after it was asked for */
    world += BLOCK;
    blocks++;
}
static void run_ms(double ms)
{
    double end = world + ms * FL_SR / 1000.0;
    while (world < end)
        block();
}
static double spt(void) { return FL_SR * 60.0 / (FL.tempo * 960.0); }
/* the world time at which the song's tick t is heard (the song must be running) */
static double when(int32_t t)
{
    /* after a render call the clock stands at the end of the block just made, which is heard from world + BLOCK on */
    return world + BLOCK + (t - FL.tick) * spt();
}
static void run_to(int32_t t)
{
    while (FL.run && when(t) > world + 2 * BLOCK)
        block();
}
static void key_at(int32_t t, int k, int dur_ticks)
{
    double w = when(t);
    add(w, 0, k, 1);
    add(w + dur_ticks * spt(), 0, k, 0);
}
static void tap_at(int32_t t, int b)
{
    double w = when(t);
    add(w, 1, b, 1);
    add(w + 0.05 * FL_SR, 1, b, 0);
}
static void key_now(int k, int down) { add(world, 0, k, down); }
static void tap(int b)
{
    add(world, 1, b, 1);
    add(world + 0.05 * FL_SR, 1, b, 0);
    run_ms(80);
}
static void hold(int b, double ms)
{
    add(world, 1, b, 1);
    add(world + ms * FL_SR / 1000.0, 1, b, 0);
    run_ms(ms + 40);
}
static void turn(int e, int n)
{
    add(world, 2, e, n);
    run_ms(12);
}
static void ok(int cond, const char *what, long got, long want)
{
    checks++;
    if (!cond) {
        fails++;
        printf("  FAIL %s: got %ld, wanted %ld\n", what, got, want);
    }
}
static void near(const char *what, long got, long want, long tol)
{
    ok(labs(got - want) <= tol, what, got, want);
}
static void is(const char *what, const char *got, const char *want)
{
    checks++;
    if (strcmp(got, want)) {
        fails++;
        printf("  FAIL %s: got \"%s\", wanted \"%s\"\n", what, got, want);
    }
}
static void fresh(void)
{
    fl_eng_init();
    fl_seq_init();
    nact = 0;
    run_ms(30);
}
static const fl_ev *ev(int part, int i)
{
    const fl_track *T = &FL.tr[part];
    int k, n = 0;
    static const fl_ev none = {65535, 0, 255, 0, 0, 0};
    for (k = 0; k < T->n; k++)
        if (!(T->ev[k].flags & FL_EV_HIDE) && n++ == i)
            return &T->ev[k];
    return &none;                        /* not there: no check on it can pass */
}
static void sorted(const char *what)
{
    int p, i;
    for (p = 0; p < FL_NPART; p++) {
        const fl_track *T = &FL.tr[p];
        ok(T->n <= FL_NOTES, what, T->n, FL_NOTES);
        for (i = 1; i < T->n; i++)
            if (T->ev[i].at < T->ev[i - 1].at) {
                ok(0, what, i, -1);
                break;
            }
        if (T->bars)
            for (i = 0; i < T->n; i++)
                if (T->ev[i].at >= T->bars * FL_BAR) {
                    ok(0, "a note past the loop's end", T->ev[i].at, T->bars * FL_BAR);
                    break;
                }
    }
}
#define TOL 5                            /* ticks: 2.6 ms at 120 */

/* the keys: F3 is key 0; the white keys F G A B C D E F G A B C D E F G */
enum { K_F3 = 0, K_G3 = 2, K_A3 = 4, K_B3 = 6, K_C4 = 7, K_CS4 = 8, K_D4 = 9, K_DS4 = 10, K_E4 = 11, K_F4 = 12, K_FS4 = 13,
       K_G4 = 14, K_GS4 = 15, K_A4 = 16, K_AS4 = 17, K_B4 = 18, K_C5 = 19 };

static void t_latency(void)
{
    int i;
    double lo = 1e9, hi = 0;
    printf("key to sound\n");
    for (i = 0; i < 24; i++) {
        double press, d;
        fresh();
        run_ms(40 + i * 0.77);           /* a different place in the block and in the millisecond each time */
        press = world + (i * 37 % BLOCK);
        add(press, 0, K_C4, 1);
        first_sound = -1;
        run_ms(60);
        d = (first_sound - press) * 1000.0 / FL_SR;
        if (d < lo) lo = d;
        if (d > hi) hi = d;
    }
    printf("  from %.1f to %.1f ms after the press (the model's two blocks are %.1f ms)\n", lo, hi, 2000.0 * BLOCK / FL_SR);
    ok(lo > 10.5 && hi < 14.5, "key to sound, ms x10", (long)(hi * 10), 130);
    ok(hi - lo < 2.6, "its spread, ms x10", (long)((hi - lo) * 10), 26);
}

static void t_first_loop(void)
{
    int i;
    printf("count-in, a first loop, REC a little late\n");
    fresh();
    tap(FL_B_SEL);                       /* the drums */
    ok(FL.part == FL_DRUMS, "part", FL.part, FL_DRUMS);
    tap(FL_B_REC);
    ok(FL.run == 1, "counting in", FL.run, 1);
    ok(fl_seq_countin() >= 3, "beats of count left", fl_seq_countin(), 4);
    for (i = 0; i < 8; i++)              /* a kick on every beat of two bars, as heard */
        key_at(i * 960, K_F3, 100);
    key_at(8 * 960 + 20, K_G3, 100);     /* and one a hair after the bar line: it belongs at the loop's top */
    tap_at(2 * FL_BAR + 140, FL_B_REC);  /* REC let go late */
    run_to(2 * FL_BAR + 600);
    run_ms(100);
    ok(FL.tr[FL_DRUMS].bars == 2, "the loop's bars", FL.tr[FL_DRUMS].bars, 2);
    ok(FL.rec == 0 && FL.run == 2, "REC off and playing", FL.rec * 10 + FL.run, 2);
    ok(fl_seq_notes(FL_DRUMS) == 9, "notes", fl_seq_notes(FL_DRUMS), 9);
    near("the late note's place", ev(FL_DRUMS, 0)->at < 100 ? ev(FL_DRUMS, 0)->note == 0 ? ev(FL_DRUMS, 1)->at : ev(FL_DRUMS, 0)->at : -1, 20, TOL);
    {
        int k, n = 0;
        long worst = 0;
        for (k = 0; k < 9; k++) {
            const fl_ev *e = ev(FL_DRUMS, k);
            if (e->note != 0)
                continue;
            if (labs((long)e->at - n * 960) > worst)
                worst = labs((long)e->at - n * 960);
            n++;
        }
        printf("  eight kicks played on the beat as heard: stored within %ld ticks (%.1f ms) of the beat\n", worst,
               worst * spt() * 1000.0 / FL_SR);
        ok(worst <= TOL, "where the kicks landed, ticks off", worst, 0);
    }
    ok(fl_seq_stage(FL_DRUMS) == 1, "the creature hatched", fl_seq_stage(FL_DRUMS), 1);
    sorted("in order");
}

static void t_early(void)
{
    printf("REC let go early: the loop still closes on the bar\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_REC);                       /* on the lead */
    ok(FL.run == 2 && FL.rec, "recording at once", FL.run, 2);
    key_at(960, K_C4, 400);
    key_at(2 * FL_BAR + 960, K_E4, 400);
    key_at(3 * FL_BAR + 3000, K_G4, 300);        /* played after REC was let go, before the bar line: still taken */
    tap_at(3 * FL_BAR + 2400, FL_B_REC);         /* 3.6 bars in */
    run_to(3 * FL_BAR + 2700);
    ok(FL.tr[FL_LEAD].bars == 4, "bars", FL.tr[FL_LEAD].bars, 4);
    ok(FL.rec && FL.closing, "still recording to the bar line", FL.rec + FL.closing, 2);
    run_to(4 * FL_BAR + 500);
    ok(!FL.rec && !FL.closing, "REC went off at the bar line", FL.rec, 0);
    ok(fl_seq_notes(FL_LEAD) == 3, "notes", fl_seq_notes(FL_LEAD), 3);
    near("first note", ev(FL_LEAD, 0)->at, 960, TOL);
    near("its length", ev(FL_LEAD, 0)->len, 400, 2 * TOL);
    near("the last note", ev(FL_LEAD, 2)->at, 3 * FL_BAR + 3000, TOL);
    sorted("in order");
}

static void t_overdub(void)
{
    printf("overdub, take back, bring back, wipe, bring the loop back\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_ENV);                       /* the bass */
    tap(FL_B_REC);
    key_at(0, K_C4, 800);
    key_at(1920, K_G3, 800);
    tap_at(FL_BAR - 100, FL_B_REC);
    run_to(FL_BAR + 400);
    ok(FL.tr[FL_BASS].bars == 1 && FL.tr[FL_BASS].takes == 1, "one bar, one take", FL.tr[FL_BASS].bars, 1);
    tap_at(FL_BAR + 1000, FL_B_REC);     /* REC on again: a layer */
    key_at(FL_BAR + 2880, K_E4, 300);
    key_at(2 * FL_BAR + 960, K_F4, 300); /* round the loop: a second layer */
    tap_at(2 * FL_BAR + 2000, FL_B_REC);
    run_to(2 * FL_BAR + 2600);
    ok(FL.tr[FL_BASS].takes == 3, "takes", FL.tr[FL_BASS].takes, 3);
    ok(fl_seq_notes(FL_BASS) == 4, "notes", fl_seq_notes(FL_BASS), 4);
    near("the layer's note", ev(FL_BASS, 3)->at, 2880, TOL);
    ok(fl_seq_stage(FL_BASS) == 2, "the creature grew", fl_seq_stage(FL_BASS), 2);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_BASS].takes == 2 && fl_seq_notes(FL_BASS) == 3, "taken back", fl_seq_notes(FL_BASS), 3);
    ok(!FL.rec, "holding REC did not switch it on", FL.rec, 0);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_BASS].takes == 3 && fl_seq_notes(FL_BASS) == 4, "brought back", fl_seq_notes(FL_BASS), 4);
    hold(FL_B_ENV, 900);
    ok(FL.tr[FL_BASS].bars == 0 && fl_seq_stage(FL_BASS) == 0, "wiped: an egg again", FL.tr[FL_BASS].bars, 0);
    ok(!FL.tr[FL_BASS].mute, "holding the part's button did not put it to sleep", FL.tr[FL_BASS].mute, 0);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_BASS].bars == 1 && fl_seq_notes(FL_BASS) == 4, "the loop is back", fl_seq_notes(FL_BASS), 4);
    tap(FL_B_ENV);
    ok(FL.tr[FL_BASS].mute == 1, "the chosen part's button again: asleep", FL.tr[FL_BASS].mute, 1);
    tap(FL_B_ENV);
    ok(FL.tr[FL_BASS].mute == 0, "and awake", FL.tr[FL_BASS].mute, 0);
    sorted("in order");
}

static void t_keep(void)
{
    printf("KEEP: what was played without REC becomes a layer\n");
    fresh();
    tap(FL_B_PLAY);
    tap(FL_B_EDIT);                      /* the lead, nothing recorded, the click running */
    key_at(2 * FL_BAR, K_C4, 400);
    key_at(2 * FL_BAR + 1440, K_E4, 400);
    key_at(3 * FL_BAR + 960, K_G4, 400);
    tap_at(4 * FL_BAR + 100, FL_B_SAVE);
    run_to(4 * FL_BAR + 500);
    ok(FL.tr[FL_LEAD].bars == 2, "a two-bar loop out of what was played", FL.tr[FL_LEAD].bars, 2);
    ok(fl_seq_notes(FL_LEAD) == 3, "notes", fl_seq_notes(FL_LEAD), 3);
    near("first", ev(FL_LEAD, 0)->at, 0, TOL);
    near("second", ev(FL_LEAD, 1)->at, 1440, TOL);
    near("third", ev(FL_LEAD, 2)->at, FL_BAR + 960, TOL);
    /* and over a loop that exists: the last pass */
    key_at(6 * FL_BAR + 480, K_A4, 300);
    key_at(7 * FL_BAR + 2880, K_B4, 300);
    tap_at(8 * FL_BAR + 60, FL_B_SAVE);
    run_to(8 * FL_BAR + 400);
    ok(fl_seq_notes(FL_LEAD) == 5 && FL.tr[FL_LEAD].takes == 2, "a second layer kept", fl_seq_notes(FL_LEAD), 5);
    tap(FL_B_SAVE);
    ok(fl_seq_notes(FL_LEAD) == 5, "KEEP twice keeps once", fl_seq_notes(FL_LEAD), 5);
    sorted("in order");
}

static void t_chords(void)
{
    char buf[32];
    printf("the chord keys and what the black keys do\n");
    fresh();
    tap(FL_B_LFO);
    key_now(K_C4, 1); run_ms(30);
    is("C key", FL.chord.name, "C");
    key_now(K_DS4, 1); run_ms(30);
    is("with 7TH held", FL.chord.name, "Cmaj7");
    key_now(K_DS4, 0); key_now(K_CS4, 1); run_ms(30);
    is("with FLIP held", FL.chord.name, "Cm");
    key_now(K_CS4, 0); key_now(K_C4, 0); run_ms(30);
    key_now(K_A3, 1); run_ms(30);
    is("A key", FL.chord.name, "Am");
    key_now(K_AS4, 1); run_ms(30);
    is("with FLAT held", FL.chord.name, "Ab");
    key_now(K_AS4, 0); key_now(K_A3, 0); run_ms(30);
    key_now(K_G4, 1); run_ms(30);
    is("G key", FL.chord.name, "G");
    key_now(K_G4, 0); run_ms(400);
    key_now(K_FS4, 1); run_ms(60); key_now(K_FS4, 0); run_ms(60);    /* SUS tapped twice: it stays */
    key_now(K_FS4, 1); run_ms(60); key_now(K_FS4, 0); run_ms(60);
    ok(FL.mods_latch == FL_M_SUS, "SUS latched", FL.mods_latch, FL_M_SUS);
    key_now(K_D4, 1); run_ms(30);
    is("D key with SUS latched", FL.chord.name, "Dsus");
    key_now(K_D4, 0); run_ms(30);
    tap(FL_B_HOME);
    ok(FL.mods_latch == 0, "HOME lets it go", FL.mods_latch, 0);
    key_now(K_B3, 1); run_ms(30);
    is("B key", FL.chord.name, "Bdim");
    key_now(K_B3, 0); run_ms(30);
    /* the lights over a chord: on the lead, after F major, the F A C keys are lit, B (which rubs) is not */
    key_now(K_F4, 1); run_ms(30); key_now(K_F4, 0);
    tap(FL_B_EDIT);
    ok(FL.tr[FL_LEAD].oct == 1, "lead's octave", FL.tr[FL_LEAD].oct, 1);
    ok((FL.led_key >> K_F3 & 1) && (FL.led_key >> K_F4 & 1), "F keys bright (the root)", FL.led_key, 0);
    ok((FL.led_key_mid >> K_A3 & 1) && (FL.led_key_mid >> K_C4 & 1), "A and C keys lit (the chord)", FL.led_key_mid, 0);
    ok(FL.led_key_dim >> K_G3 & 1, "G dim (fits)", FL.led_key_dim, 0);
    ok(!((FL.led_key | FL.led_key_mid | FL.led_key_dim) >> K_AS4 & 1), "a black key outside the key is dark", 0, 0);
    /* a song in D: the C key is the first chord of the key */
    FL.key = 2;
    tap(FL_B_LFO);
    key_now(K_C4, 1); run_ms(30);
    is("C key in D major", FL.chord.name, "D");
    key_now(K_C4, 0); key_now(K_E4, 1); run_ms(30);
    is("E key in D major", FL.chord.name, "F#m");
    key_now(K_E4, 0); run_ms(30);
    (void)buf;
}

static void t_prog(void)
{
    static const char *WANT[4] = {"C", "E", "F", "Fm"};
    int i, n;
    printf("a progression that plays by itself, the band behind it\n");
    fresh();
    for (n = 0; n < fl_nprog(); n++)
        if (!strcmp(fl_prog_get(n)->name, "CREEPER"))
            break;
    turn(FL_E_ALGO, n);
    is("ALGORITHM chose", fl_prog_get(FL.prog)->name, "CREEPER");
    tap(FL_B_SEL); tap(FL_B_ARP);        /* a beat */
    tap(FL_B_ENV); tap(FL_B_ARP); tap(FL_B_ARP);   /* a bass line */
    is("the bass line", fl_seq_style_name(FL_BASS), "EIGHTHS");
    tap(FL_B_PLAY);
    for (i = 0; i < 4; i++) {
        run_to(i * FL_BAR + 1900);
        is("the chord of the bar", FL.chord.name, WANT[i]);
        ok(FL.prog_step == i, "step", FL.prog_step, i);
        ok(fl_eng_voices() >= 4, "voices sounding (chords, bass, drums)", fl_eng_voices(), 4);
    }
    run_to(4 * FL_BAR + 200);
    is("round again", FL.chord.name, "C");
    hold(FL_B_ARP, 700);
    ok(FL.tr[FL_BASS].style == 0, "ARP held: the bass line off", FL.tr[FL_BASS].style, 0);
    hold(FL_B_HOME, 2100);
    ok(FL.prog == 0 && FL.tr[FL_DRUMS].style == 0, "HOME held: a new song", FL.prog, 0);
    tap(FL_B_PLAY);
    ok(FL.run == 0, "stopped", FL.run, 0);
    run_ms(6000);
    ok(fl_eng_voices() == 0, "silence after the stop", fl_eng_voices(), 0);
    fl_eng_dump();
}

static void t_fx(void)
{
    static const int WKEY[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    static uint8_t song[FL_SONG_MAX];
    char nb[12], mb[32];
    int n, tempo, k;
    float knob;
    printf("effects: a key's effect, its three knobs, the lock, another effect for the key, as new, the song\n");
    fresh();
    add(world, 1, FL_B_FX, 1); run_ms(30);
    key_now(K_C4, 1); run_ms(30);        /* the fifth white key: HALF */
    ok(fl_eng_fx_mask() == 1u << FL_FX_HALF, "HALF while its key is down", fl_eng_fx_mask(), 1u << FL_FX_HALF);
    ok(FL.fx_focus == 5, "the knobs are that key's", FL.fx_focus, 5);
    key_now(K_C4, 0); run_ms(30);
    ok(fl_eng_fx_mask() == 0, "off with the key", fl_eng_fx_mask(), 0);
    ok(FL.fx_focus == 0, "and the knobs are nobody's", FL.fx_focus, 0);
    /* two keys with the same effect: the one pressed last gives it its values */
    key_now(WKEY[0], 1); run_ms(30);
    ok(fl_eng_fx_mask() == 1u << FL_FX_REPEAT && fl_eng_fx_par_now(FL_FX_REPEAT, 0) == 1, "REPEAT 4: a quarter",
       fl_eng_fx_par_now(FL_FX_REPEAT, 0), 1);
    key_now(WKEY[1], 1); run_ms(30);
    ok(fl_eng_fx_par_now(FL_FX_REPEAT, 0) == 3, "REPEAT 8 pressed over it: an eighth", fl_eng_fx_par_now(FL_FX_REPEAT, 0), 3);
    ok(!strcmp(fl_seq_fx_label(1, nb), "REPEAT 8"), "it is called REPEAT 8", nb[7], '8');
    key_now(WKEY[1], 0); run_ms(30);
    ok(fl_eng_fx_par_now(FL_FX_REPEAT, 0) == 1 && FL.fx_focus == 1, "let go: the quarter again, and its knobs",
       fl_eng_fx_par_now(FL_FX_REPEAT, 0), 1);
    key_now(WKEY[0], 0); run_ms(30);
    /* the three knobs of the key held */
    knob = fl_eng_knob_now(FL.part, 0);
    key_now(WKEY[8], 1); run_ms(30);     /* LOW PASS */
    turn(FL_E_K1, 4);
    ok(FL.fx_slot[8].v[0] == 10 && fl_eng_fx_par_now(FL_FX_LOWPASS, 0) == 10, "knob 1: its CUTOFF", FL.fx_slot[8].v[0], 10);
    turn(FL_E_K1, -100);
    ok(FL.fx_slot[8].v[0] == 0, "which stops at its end", FL.fx_slot[8].v[0], 0);
    turn(FL_E_K2, 5);
    ok(fl_eng_fx_par_now(FL_FX_LOWPASS, 1) == 15, "knob 2: its RESONANCE", fl_eng_fx_par_now(FL_FX_LOWPASS, 1), 15);
    turn(FL_E_K3, 10);
    ok(fl_eng_fx_par_now(FL_FX_LOWPASS, 2) == 5, "knob 3: its SWEEP, a list of six", fl_eng_fx_par_now(FL_FX_LOWPASS, 2), 5);
    ok(fl_eng_knob_now(FL.part, 0) == knob && FL.level[0] == 22, "the part's own knob and the levels stay", FL.level[0], 22);
    /* knob 4: right locks, left frees */
    turn(FL_E_K4, 1);
    ok(FL.fx_latch == 1u << 8 && FL.msg == FL_MSG_LOCK, "knob 4 to the right: locked", FL.fx_latch, 1 << 8);
    turn(FL_E_K4, 3);
    ok(FL.fx_latch == 1u << 8, "further right: still locked", FL.fx_latch, 1 << 8);
    key_now(WKEY[8], 0); run_ms(30);
    add(world, 1, FL_B_FX, 0); run_ms(30);
    ok(fl_eng_fx_mask() == 1u << FL_FX_LOWPASS, "on with the key and FX let go", fl_eng_fx_mask(), 1u << FL_FX_LOWPASS);
    turn(FL_E_K4, -1);
    ok(FL.fx_latch == 1u << 8, "no key held: knob 4 is the part's own again", FL.fx_latch, 1 << 8);
    add(world, 1, FL_B_FX, 1); run_ms(30);
    key_now(WKEY[8], 1); run_ms(30);
    ok(fl_eng_fx_mask() == 1u << FL_FX_LOWPASS, "its key again: it stays on (now its knobs can be turned)", fl_eng_fx_mask(), 0);
    turn(FL_E_K4, -1);
    ok(FL.fx_latch == 0 && FL.msg == FL_MSG_FREE, "knob 4 to the left: free", FL.fx_latch, 0);
    ok(fl_eng_fx_mask() == 1u << FL_FX_LOWPASS, "on while the key is down", fl_eng_fx_mask(), 1u << FL_FX_LOWPASS);
    key_now(WKEY[8], 0); run_ms(30);
    ok(fl_eng_fx_mask() == 0, "and off with it", fl_eng_fx_mask(), 0);
    key_now(WKEY[9], 1); run_ms(30);     /* another key's knob while that word is still on the screen */
    turn(FL_E_K1, 1);
    turn(FL_E_K1, -1);
    ok(FL.msg == FL_MSG_FREE && !strcmp(fl_seq_msg_text(mb), "LOW PASS FREE"), "the word on the screen keeps its own key",
       FL.msg_fx, 8);
    key_now(WKEY[9], 0); run_ms(30);
    /* SELECT: another effect for the key, round the pool */
    tempo = FL.tempo;
    key_now(WKEY[15], 1); run_ms(30);    /* SOLO */
    ok(fl_eng_fx_mask() == 1u << FL_FX_SOLO, "the last key: SOLO", fl_eng_fx_mask(), 1u << FL_FX_SOLO);
    turn(FL_E_K1, 2);
    turn(FL_E_SELECT, 1);
    ok(FL.fx_slot[15].type == FL_FX_HARMONY && fl_eng_fx_mask() == 1u << FL_FX_HARMONY, "SELECT: the next effect, on at once",
       FL.fx_slot[15].type, FL_FX_HARMONY);
    ok(FL.fx_slot[15].v[0] == fl_eng_fx_def(FL_FX_HARMONY)->p[0].def, "with its own first values", FL.fx_slot[15].v[0], 7);
    ok(FL.tempo == tempo && FL.msg == FL_MSG_FXSWAP, "the tempo is left alone", FL.tempo, tempo);
    turn(FL_E_SELECT, 1);
    ok(FL.fx_slot[15].type == FL_FX_REPEAT, "round to the first", FL.fx_slot[15].type, FL_FX_REPEAT);
    turn(FL_E_SELECT, -2);
    ok(FL.fx_slot[15].type == FL_FX_SOLO && FL.fx_slot[15].v[0] == 0, "and back: SOLO as it starts", FL.fx_slot[15].type, FL_FX_SOLO);
    turn(FL_E_SELECT, -4);
    ok(FL.fx_slot[15].type == FL_FX_ROBOT, "four back: ROBOT", FL.fx_slot[15].type, FL_FX_ROBOT);
    turn(FL_E_K2, 7);
    turn(FL_E_K4, 1);
    /* HOME with a key held: that key as it came, and only that */
    tap(FL_B_HOME);
    ok(FL.fx_slot[15].type == FL_FX_SOLO && FL.msg == FL_MSG_ASNEW, "HOME with the key held: the key as it came",
       FL.fx_slot[15].type, FL_FX_SOLO);
    ok(FL.fx_latch == 1u << 15 && fl_eng_fx_mask() == 1u << FL_FX_SOLO, "still locked, now as SOLO", FL.fx_latch, 1 << 15);
    key_now(WKEY[15], 0); run_ms(30);
    /* no key held: the knobs are the levels, SELECT the tempo, HOME lets all go */
    turn(FL_E_K2, -6);
    ok(FL.level[FL_BASS] == 16, "FX held, no key: knob 2 is the bass level", FL.level[FL_BASS], 16);
    turn(FL_E_SELECT, 3);
    ok(FL.tempo == tempo + 3, "and SELECT the tempo", FL.tempo, tempo + 3);
    add(world, 1, FL_B_FX, 0); run_ms(30);
    ok(fl_eng_fx_mask() == 1u << FL_FX_SOLO, "the locked one is on with FX let go", fl_eng_fx_mask(), 1u << FL_FX_SOLO);
    tap(FL_B_HOME);
    ok(fl_eng_fx_mask() == 0 && FL.fx_latch == 0, "HOME lets everything go", fl_eng_fx_mask(), 0);
    /* the song keeps what each key holds; a song of version 1.0 (it ends before the keys) gives the keys as they come */
    add(world, 1, FL_B_FX, 1); run_ms(30);
    key_now(WKEY[3], 1); run_ms(30);
    turn(FL_E_SELECT, 2);                /* BOUNCE -> DOUBLE */
    turn(FL_E_K1, 2);
    key_now(WKEY[3], 0); run_ms(30);
    add(world, 1, FL_B_FX, 0); run_ms(30);
    ok(FL.fx_slot[3].type == FL_FX_DOUBLE && FL.fx_slot[3].v[0] == 3, "a key changed", FL.fx_slot[3].type, FL_FX_DOUBLE);
    n = fl_seq_save(song, (int)sizeof song);
    ok(n > 0 && n <= FL_SONG_MAX, "the song fits", n, FL_SONG_MAX);
    fresh();
    ok(FL.fx_slot[3].type == FL_FX_BOUNCE, "a new song: the keys as they come", FL.fx_slot[3].type, FL_FX_BOUNCE);
    ok(fl_seq_load(song, n) > 0 && FL.fx_slot[3].type == FL_FX_DOUBLE && FL.fx_slot[3].v[0] == 3 && FL.fx_slot[3].v[1] == 2,
       "loaded: the key as it was left", FL.fx_slot[3].type, FL_FX_DOUBLE);
    for (k = 0; k < 3; k++)
        ok(FL.fx_slot[k].type == FL_FX_REPEAT && FL.fx_slot[k].v[0] == 1 + 2 * k, "the three REPEATs", FL.fx_slot[k].v[0], 1 + 2 * k);
    ok(fl_seq_load(song, n - 3 - 4 * FL_NFXKEY) > 0 && FL.fx_slot[3].type == FL_FX_BOUNCE, "a song of version 1.0: the keys as they come",
       FL.fx_slot[3].type, FL_FX_BOUNCE);
    song[n - 4 * FL_NFXKEY] = 200;       /* an effect this version does not know, a value past its list's end */
    song[n - 4 * FL_NFXKEY + 4 + 1] = 99;
    ok(fl_seq_load(song, n) > 0 && FL.fx_slot[0].type == FL_FX_REPEAT && FL.fx_slot[1].v[0] == 3, "a song with nonsense in it: those keys as they come",
       FL.fx_slot[1].v[0], 3);
    /* HOME held with FX: all sixteen keys as they came, the loops left alone */
    fl_seq_load(song, n - 4 * FL_NFXKEY + 8);    /* (two keys read, the rest as they come) */
    add(world, 1, FL_B_FX, 1); run_ms(30);
    key_now(WKEY[5], 1); run_ms(30);
    turn(FL_E_SELECT, 5);
    key_now(WKEY[5], 0); run_ms(30);
    ok(FL.fx_slot[5].type != FL_FX_SCRATCH, "a key changed", FL.fx_slot[5].type, FL_FX_SCRATCH);
    hold(FL_B_HOME, 2100);
    ok(FL.fx_slot[5].type == FL_FX_SCRATCH && FL.msg == FL_MSG_FXNEW, "FX and HOME held: every key as it came",
       FL.fx_slot[5].type, FL_FX_SCRATCH);
    add(world, 1, FL_B_FX, 0); run_ms(30);
}

static void t_roll_and_song(void)
{
    static uint8_t song[FL_SONG_MAX];
    int n, notes, i;
    printf("a roll written into the loop, and the song saved and loaded\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 200);
    key_at(1900, K_A3, 1800);            /* the snare held ... */
    {
        double w = when(1930);
        add(w, 0, K_DS4, 1);             /* ... and D#: it rolls in sixteenths */
        add(w + 1700 * spt(), 0, K_DS4, 0);
    }
    tap_at(FL_BAR + 30, FL_B_REC);
    run_to(FL_BAR + 600);
    notes = fl_seq_notes(FL_DRUMS);
    ok(notes >= 8 && notes <= 10, "kick, snare and the roll's hits", notes, 9);
    for (i = 2; i < notes; i++)
        ok(ev(FL_DRUMS, i)->at % 240 == 0, "a roll's hit is on the grid", ev(FL_DRUMS, i)->at, 0);
    turn(FL_E_SELECT, 20);
    ok(FL.tempo == 140, "tempo", FL.tempo, 140);
    turn(FL_E_PRESET, 2);
    n = fl_seq_save(song, sizeof song);
    ok(n > 0, "saved bytes", n, 1);
    fresh();
    ok(fl_seq_load(song, n) == n, "loaded", 0, 0);
    ok(FL.tempo == 140 && fl_seq_notes(FL_DRUMS) == notes && FL.tr[FL_DRUMS].bars == 1, "the same song", FL.tempo, 140);
    ok(fl_eng_patch_now(FL_DRUMS) == 2, "the same kit", fl_eng_patch_now(FL_DRUMS), 2);
    sorted("in order");
    fresh();                             /* the song as 1.1 wrote it (no sections' block), and as 1.0 did (no effect keys) */
    ok(fl_seq_load(song, n - 8) == n - 8, "a song of version 1.1 loaded", 0, 0);
    ok(FL.tempo == 140 && fl_seq_notes(FL_DRUMS) == notes && FL.sec_own == 1, "the same song, in section A", FL.sec_own, 1);
    fresh();
    ok(fl_seq_load(song, n - 8 - 3 - 4 * FL_NFXKEY) == n - 8 - 3 - 4 * FL_NFXKEY, "a song of version 1.0 loaded", 0, 0);
    ok(FL.tempo == 140 && fl_seq_notes(FL_DRUMS) == notes, "the same song", FL.tempo, 140);
}

/* SEQ held, another button tapped, SEQ let go */
static void seq_with(int b)
{
    add(world, 1, FL_B_SEQ, 1);
    add(world + 0.03 * FL_SR, 1, b, 1);
    add(world + 0.08 * FL_SR, 1, b, 0);
    add(world + 0.12 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(160);
}
static uint32_t seen;                   /* the drums that sounded on the way */
/* on until the next bar line is `past` ticks behind (the clock may start again at the line) */
static void to_line(int32_t past)
{
    int32_t line = (FL.tick / FL_BAR + 1) * FL_BAR, prev = FL.tick;
    int again = 0;
    seen = 0;
    while (FL.run) {
        block();
        seen |= FL.drum_lit;
        if (FL.tick < prev)
            again = 1;
        prev = FL.tick;
        if (again ? FL.tick >= past : FL.tick >= line + past)
            break;
    }
}
static void t_sections(void)
{
    static uint8_t song[FL_SONG_MAX];
    char buf[32];
    int n, i;
    printf("sections: A, B and C, the change at the bar line, the fill, what each keeps for itself\n");
    fresh();
    FL.countin = 0;
    ok(FL.sec == 0 && FL.sec_own == 1 && fl_seq_sec_src() == 0, "a new song is in A, the only section of its own", FL.sec_own, 1);
    tap(FL_B_SEL);                       /* the drums: a loop of one bar */
    tap(FL_B_REC);
    ok(fl_seq_click_on(), "no drums yet: the click sounds", fl_seq_click_on(), 1);
    key_at(0, K_F3, 200);
    key_at(1920, K_A3, 200);
    tap_at(FL_BAR - 100, FL_B_REC);
    run_to(FL_BAR + 300);
    ok(FL.tr[FL_DRUMS].bars == 1 && fl_seq_notes(FL_DRUMS) == 2, "the drums' loop", fl_seq_notes(FL_DRUMS), 2);
    ok(!fl_seq_click_on(), "the drums give the time: the click is quiet", fl_seq_click_on(), 0);
    tap(FL_B_SEL);                       /* asleep: the click is back; awake again */
    ok(fl_seq_click_on(), "drums asleep: the click again", fl_seq_click_on(), 1);
    tap(FL_B_SEL);
    FL.click = FL_CLICK_ON;
    ok(fl_seq_click_on(), "CLICK ON: always", fl_seq_click_on(), 1);
    FL.click = FL_CLICK_OFF;
    ok(!fl_seq_click_on(), "CLICK OFF: never while it plays", fl_seq_click_on(), 0);
    FL.click = FL_CLICK_AUTO;

    run_to(FL_BAR + 1700);               /* SEQ tapped in the middle of a bar */
    tap(FL_B_SEQ);
    ok(FL.sec == 0 && FL.sec_next == 2, "SEQ: B waits for the bar line", FL.sec_next, 2);
    ok(FL.fill == 1, "and the drums fill up to it", FL.fill, 1);
    is("the word", fl_seq_msg_text(buf), "NEXT BAR: B");
    to_line(150);
    ok(FL.sec == 1 && FL.sec_next == 0, "at the line: B", FL.sec, 1);
    ok(FL.tick < 300, "which starts from its top", FL.tick, 150);
    ok(FL.fill == 0, "the fill is over", FL.fill, 0);
    ok((seen & 0x700u) && (seen & 0x800u), "the fill went down the toms and ended in a crash", seen, 0xF00);
    ok(fl_seq_sec_src() == 0 && FL.sec_own == 1, "B has nothing of its own: it plays A's loops", FL.sec_own, 1);
    ok(FL.tr[FL_DRUMS].bars == 1 && fl_seq_notes(FL_DRUMS) == 2, "so nothing dropped out", fl_seq_notes(FL_DRUMS), 2);
    is("the word", fl_seq_msg_text(buf), "B, SAME AS A");

    tap(FL_B_ARP);                       /* a beat for B's drums: now B is its own */
    ok(FL.sec_own == 3 && fl_seq_sec_src() == 1, "something changed in B: it has loops of its own", FL.sec_own, 3);
    ok(FL.tr[FL_DRUMS].style == 1 && fl_seq_notes(FL_DRUMS) == 2, "with A's loop in them, and the beat", FL.tr[FL_DRUMS].style, 1);
    turn(FL_E_ALGO, 3);
    ok(FL.prog == 3, "and a progression", FL.prog, 3);
    tap(FL_B_SEQ);                       /* back to A */
    ok(FL.sec_next == 1 && FL.fill == 1, "SEQ again: A waits, a fill plays", FL.sec_next, 1);
    to_line(150);
    ok(FL.sec == 0 && fl_seq_sec_src() == 0, "A", FL.sec, 0);
    ok(FL.tr[FL_DRUMS].style == 0 && FL.prog == 0, "A kept its own: no beat, no progression", FL.prog, 0);
    is("the word", fl_seq_msg_text(buf), "SECTION A");

    tap(FL_B_SEQ);                       /* a change called off */
    tap(FL_B_SEQ);
    ok(FL.sec_next == 0, "SEQ twice: called off", FL.sec_next, 0);
    is("the word", fl_seq_msg_text(buf), "STAYS IN A");
    to_line(150);
    ok(FL.sec == 0 && FL.tick > FL_BAR, "it stayed in A and the clock went on", FL.sec, 0);

    seq_with(FL_B_ENV);                  /* SEQ held, ENV: B, with no fill */
    ok(FL.sec_next == 2 && FL.fill == 0, "SEQ with ENV: B waits, no fill", FL.fill, 0);
    ok(FL.part == FL_DRUMS && !FL.tr[FL_DRUMS].mute, "the part button did not choose or mute a part", FL.part, 0);
    to_line(150);
    ok(FL.sec == 1 && FL.prog == 3 && FL.tr[FL_DRUMS].style == 1, "B again: its beat and its progression", FL.prog, 3);
    ok(!(seen & 0x800u), "no crash without a fill", seen, 0);

    n = FL.tick;
    seq_with(FL_B_EDIT);                 /* SEQ held, EDIT: a fill, and the song stays */
    ok(FL.fill == 1 && FL.sec_next == 0, "SEQ with EDIT: a fill alone", FL.fill, 1);
    to_line(150);
    ok(FL.sec == 1 && FL.fill == 0 && FL.tick > n, "it stayed in B, the clock went on", FL.sec, 1);
    ok(seen & 0x800u, "the crash on the line", seen, 0x800);

    add(world, 1, FL_B_SEQ, 1);          /* SEQ held long and let go: only a look */
    add(world + 0.8 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(100);
    ok(FL.seq_held == 1, "SEQ is held", FL.seq_held, 1);
    run_ms(800);
    ok(FL.seq_held == 0 && FL.sec_next == 0 && FL.fill == 0, "held and let go: nothing", FL.sec_next, 0);

    tap(FL_B_EDIT);                      /* the lead; REC goes with the hand into C */
    tap(FL_B_OCTUP);
    tap(FL_B_REC);
    run_ms(60);
    key_now(K_C4, 1);
    run_ms(200);
    key_now(K_C4, 0);
    run_ms(100);
    ok(fl_seq_notes(FL_LEAD) == 1 && FL.tr[FL_LEAD].rec == 2, "a first take on B's lead", fl_seq_notes(FL_LEAD), 1);
    seq_with(FL_B_LFO);
    to_line(150);
    ok(FL.sec == 2 && fl_seq_sec_src() == 1, "C, the same as B", FL.sec, 2);
    ok(FL.tr[FL_LEAD].bars >= 1, "the take ended at the line: a loop", FL.tr[FL_LEAD].bars, 1);
    ok(FL.rec == 1 && FL.tr[FL_LEAD].rec == 3, "REC is still on, for a layer", FL.tr[FL_LEAD].rec, 3);
    ok(FL.sec_own == 3, "C has nothing of its own yet", FL.sec_own, 3);
    run_ms(300);
    key_now(K_E4, 1);
    run_ms(200);
    key_now(K_E4, 0);
    run_ms(100);
    ok(FL.sec_own == 7 && fl_seq_sec_src() == 2, "a note recorded in C: C is its own", FL.sec_own, 7);
    ok(fl_seq_notes(FL_LEAD) == 2, "B's note and the new one", fl_seq_notes(FL_LEAD), 2);
    tap(FL_B_REC);
    tap(FL_B_ENV);                       /* the bass asleep in C only */
    tap(FL_B_ENV);
    ok(FL.tr[FL_BASS].mute == 1, "the bass asleep in C", FL.tr[FL_BASS].mute, 1);
    seq_with(FL_B_ENV);
    to_line(150);
    ok(FL.sec == 1 && fl_seq_notes(FL_LEAD) == 1 && !FL.tr[FL_BASS].mute, "B: its one note, its bass awake", fl_seq_notes(FL_LEAD), 1);
    ok(FL.tr[FL_LEAD].oct == 2, "the octave belongs to the whole song", FL.tr[FL_LEAD].oct, 2);

    tap(FL_B_PLAY);                      /* stopped: a change is made at once */
    ok(FL.run == 0, "stopped", FL.run, 0);
    tap(FL_B_SEQ);
    ok(FL.sec == 2 && FL.fill == 0, "stopped, SEQ: C at once (it was there before), no fill", FL.sec, 2);
    seq_with(FL_B_SEL);
    ok(FL.sec == 0, "stopped, SEQ with SEL: A at once", FL.sec, 0);

    n = fl_seq_save(song, sizeof song);  /* the song with its sections */
    ok(n > 0 && n <= FL_SONG_MAX, "saved bytes", n, 1);
    fresh();
    ok(fl_seq_load(song, n) == n, "loaded", 0, 0);
    ok(FL.sec == 0 && FL.sec_own == 7, "three sections of their own, the song opens in A", FL.sec_own, 7);
    ok(FL.prog == 0 && FL.tr[FL_DRUMS].style == 0 && fl_seq_notes(FL_DRUMS) == 2 && fl_seq_notes(FL_LEAD) == 0, "A as it was", FL.prog, 0);
    seq_with(FL_B_ENV);
    ok(FL.sec == 1 && FL.prog == 3 && FL.tr[FL_DRUMS].style == 1 && fl_seq_notes(FL_LEAD) == 1, "B as it was", FL.prog, 3);
    seq_with(FL_B_LFO);
    ok(FL.sec == 2 && FL.tr[FL_BASS].mute == 1 && fl_seq_notes(FL_LEAD) == 2, "C as it was", fl_seq_notes(FL_LEAD), 2);
    sorted("in order");
    for (i = 4; i < n; i += 97) {        /* a song cut short anywhere is refused or read, never run past */
        fresh();
        fl_seq_load(song, i);
    }
    fresh();
    ok(fl_seq_load(song, n) == n, "loaded again", 0, 0);

    seq_with(FL_B_ENV);                  /* SEQ and HOME held: only this section keeps its loops */
    add(world, 1, FL_B_SEQ, 1);
    add(world + 0.05 * FL_SR, 1, FL_B_HOME, 1);
    add(world + 2.2 * FL_SR, 1, FL_B_HOME, 0);
    add(world + 2.3 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(2400);
    ok(FL.sec == 1 && FL.sec_own == 2, "only B kept", FL.sec_own, 2);
    is("the word", fl_seq_msg_text(buf), "ONLY B KEPT");
    ok(FL.tr[FL_DRUMS].bars == 1, "the loops were not wiped (HOME alone held does that)", FL.tr[FL_DRUMS].bars, 1);
    add(world, 1, FL_B_SEQ, 1);          /* the same again, with nothing changed since: the others have theirs back */
    add(world + 0.05 * FL_SR, 1, FL_B_HOME, 1);
    add(world + 2.2 * FL_SR, 1, FL_B_HOME, 0);
    add(world + 2.3 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(2400);
    ok(FL.sec == 1 && FL.sec_own == 7, "taken back: all three have their own again", FL.sec_own, 7);
    is("the word", fl_seq_msg_text(buf), "OTHERS BACK");
    seq_with(FL_B_LFO);
    ok(FL.sec == 2 && fl_seq_sec_src() == 2 && FL.tr[FL_BASS].mute == 1 && fl_seq_notes(FL_LEAD) == 2, "C as it was before",
       fl_seq_notes(FL_LEAD), 2);
    seq_with(FL_B_ENV);
    add(world, 1, FL_B_SEQ, 1);          /* and given up once more */
    add(world + 0.05 * FL_SR, 1, FL_B_HOME, 1);
    add(world + 2.2 * FL_SR, 1, FL_B_HOME, 0);
    add(world + 2.3 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(2400);
    ok(FL.sec == 1 && FL.sec_own == 2, "only B kept again", FL.sec_own, 2);
    seq_with(FL_B_SEL);
    ok(FL.sec == 0 && fl_seq_sec_src() == 1 && FL.prog == 3, "A is the same as B again", FL.prog, 3);
    n = fl_seq_save(song, sizeof song);  /* a song whose A is not its own */
    fresh();
    ok(fl_seq_load(song, n) == n, "loaded", 0, 0);
    ok(FL.sec == 1 && FL.sec_own == 2 && FL.prog == 3 && fl_seq_notes(FL_LEAD) == 1, "it opens in B, its only section", FL.sec_own, 2);

    tap(FL_B_SEQ);                       /* C, which has nothing of its own: a loop wiped there is not wiped in B */
    ok(FL.sec == 2 && fl_seq_sec_src() == 1, "C, the same as B", FL.sec, 2);
    tap(FL_B_SEL);
    hold(FL_B_SEL, 900);
    ok(FL.sec_own == 6 && !FL.tr[FL_DRUMS].bars, "the drums wiped in C: C is its own", FL.sec_own, 6);
    ok(fl_seq_notes(FL_LEAD) == 1, "with the lead it had from B", fl_seq_notes(FL_LEAD), 1);
    tap(FL_B_SEQ);
    ok(FL.sec == 1 && FL.tr[FL_DRUMS].bars == 1, "B still has its drums", FL.tr[FL_DRUMS].bars, 1);

    hold(FL_B_HOME, 2100);               /* a new song: A alone */
    ok(FL.sec == 0 && FL.sec_own == 1 && fl_seq_sec_src() == 0, "a new song is in A", FL.sec, 0);
    ok(!FL.tr[FL_DRUMS].bars && !FL.prog, "with nothing in it", FL.tr[FL_DRUMS].bars, 0);
    tap(FL_B_SEL);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_DRUMS].bars == 1, "REC held brings the drums' loop back", FL.tr[FL_DRUMS].bars, 1);
    fl_eng_dump();
}

static void t_monkey(void)
{
    uint32_t r = 12345u;
    int i, p, peak = 0;
    printf("ten minutes of random presses\n");
    fresh();
    for (i = 0; i < 30000; i++) {
        r = r * 1664525u + 1013904223u;
        switch ((r >> 24) % 10) {
        case 0: case 1: case 2: case 3: case 4:
            add(world + (r >> 8 & 1023), 0, (int)((r >> 16) % FL_NKEY), (int)(r >> 3 & 1));
            break;
        case 5: case 6: case 7:
            add(world + (r >> 8 & 1023), 1, (int)((r >> 16) % FL_NB), (int)(r >> 3 & 1));
            break;
        default:
            add(world, 2, (int)((r >> 16) % FL_NE), (int)((r >> 4) % 5) - 2);
            break;
        }
        run_ms(20);
        if (fl_eng_voices() > peak)
            peak = fl_eng_voices();
        for (p = 0; p < BLOCK * 2; p++)
            if (out[p] > 8388607 || out[p] < -8388608) {
                ok(0, "output past full scale", out[p], 0);
                p = BLOCK * 2;
            }
        if ((i & 1023) == 0)
            sorted("in order after random presses");
    }
    sorted("in order at the end");
    for (i = 0; i < FL_NKEY; i++)
        key_now(i, 0);
    for (i = 0; i < FL_NB; i++)
        add(world, 1, i, 0);
    run_ms(200);
    if (FL.run)
        tap(FL_B_PLAY);
    tap(FL_B_HOME);
    run_ms(8000);
    printf("  most voices at once: %d; voices left 8 s after everything was let go and stopped: %d\n", peak, fl_eng_voices());
    ok(fl_eng_voices() == 0, "voices left sounding", fl_eng_voices(), 0);
    fl_eng_dump();
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    t_latency();
    t_first_loop();
    t_early();
    t_overdub();
    t_keep();
    t_chords();
    t_prog();
    t_fx();
    t_roll_and_song();
    t_sections();
    t_monkey();
    if (fails)
        printf("player: %d of %d checks FAILED\n", fails, checks);
    else
        printf("player: all %d checks passed\n", checks);
    return fails ? 1 : 0;
}
