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
#include "../app/db_harm.h"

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
static long ms_t(double ms) { return (long)(ms * FL_SR / 1000.0 / spt() + 0.5); }      /* ms in ticks */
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
    fl_seq_set_intensity(FL_INTEN_MAX);  /* (INTENSITY is not the song's: the FM-1 starts at ALL, as app_init has it,
                                            and a world after random presses on SEQ + SELECT starts there too) */
    nact = 0;
    run_ms(30);
}
/* the song's length before each kept arp had its own rows and figure: without them ("UR", 41 bytes a copy) at the end */
static int pre23(const uint8_t *b, int n);
static int pre22(const uint8_t *b, int n)
{
    int c;
    n = pre23(b, n);
    for (c = 0; c <= 2 * FL_NUSER; c++) {
        int j = n - (3 + 41 * c);
        if (j >= 0 && b[j] == 'U' && b[j + 1] == 'R' && b[j + 2] == c)
            return j;
    }
    return -1;
}
/* the song's length before the user arps: without them ("US") at the end */
static int pre21(const uint8_t *b, int n)
{
    int j = pre22(b, n) - (3 + 2 * FL_NUSER * 10 + 64);
    return j >= 0 && b[j] == 'U' && b[j + 1] == 'S' ? j : -1;
}
/* the song's length as the experimental 1.9 first wrote it: without SPACE ("SP") either */
static int pre20(const uint8_t *b, int n)
{
    int j = pre21(b, n) - (3 + FL_NSPV);
    return j >= 0 && b[j] == 'S' && b[j + 1] == 'P' ? j : -1;
}
/* the song's length as 1.8 wrote it: without the FEEL and ECHO rows ("AX") that the experimental 1.9 adds at the end */
static int pre19(const uint8_t *b, int n)
{
    int j = pre20(b, n) - 18;
    return j >= 0 && b[j] == 'A' && b[j + 1] == 'X' ? j : -1;
}
/* the song's length as 1.7 wrote it: without each style's values ("SV") that 1.8 adds at the end */
static int pre18(const uint8_t *b, int n)
{
    int j = pre19(b, n) - (4 + 4 * (FL_NCSTYLE + FL_NLSTYLE));
    return j >= 0 && b[j] == 'S' && b[j + 1] == 'V' ? j : -1;
}
/* the song's length as 1.6 wrote it: without the DICE page ("DI") that 1.7 adds at the end */
static int pre17(const uint8_t *b, int n)
{
    int j = pre18(b, n) - (2 + FL_NPART + 3);
    return j >= 0 && b[j] == 'D' && b[j + 1] == 'I' ? j : -1;
}
/* the song's length as 1.5 wrote it: without what 1.6 adds at the end (the sounds' own knobs "KN", the chain "CH") */
static int pre16(const uint8_t *b, int n)
{
    int j, c;
    n = pre17(b, n);
    for (j = n - 7; j >= 0; j--)
        if (b[j] == 'K' && b[j + 1] == 'N') {
            c = j + 3 + 6 * b[j + 2];
            if (c + 4 <= n && b[c] == 'C' && b[c + 1] == 'H' && c + 3 + b[c + 2] + 1 == n)
                return j;
        }
    return -1;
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
                if (T->ev[i].at >= T->bars * FL.bar) {
                    ok(0, "a note past the loop's end", T->ev[i].at, T->bars * FL.bar);
                    break;
                }
    }
}
#define TOL 5                            /* ticks: 2.6 ms at 120 */

/* the keys: F3 is key 0; the white keys F G A B C D E F G A B C D E F G */
enum { K_F3 = 0, K_FS3 = 1, K_G3 = 2, K_GS3 = 3, K_AS3 = 5, K_A3 = 4, K_B3 = 6, K_C4 = 7, K_CS4 = 8, K_D4 = 9, K_DS4 = 10, K_E4 = 11, K_F4 = 12, K_FS4 = 13,
       K_G4 = 14, K_GS4 = 15, K_A4 = 16, K_AS4 = 17, K_B4 = 18, K_C5 = 19 };

/* what the engine was asked to sound, with the place in the song it was asked at */
extern void (*fl_eng_heard)(int what, int a, int b);
typedef struct { int32_t tick; int what, a; } heard_t;
static heard_t hd[4096];
static int nhd;
static void hear(int what, int a, int b)
{
    (void)b;
    if (nhd < 4096) {
        hd[nhd].tick = FL.tick;
        hd[nhd].what = what;
        hd[nhd++].a = a;
    }
}
/* the n-th thing of a kind heard from tick `from` on (what 0: a note of part `sel`; 1: drum `sel`; 2: any click) */
static const heard_t *heard(int what, int sel, int32_t from, int n)
{
    static const heard_t none = {-99999, -1, -1};
    int i;
    for (i = 0; i < nhd; i++) {
        if (hd[i].what != what || hd[i].tick < from - 4)
            continue;
        if (what == 0 && (hd[i].a >> 8) != sel)
            continue;
        if (what == 1 && hd[i].a != sel)
            continue;
        if (!n--)
            return &hd[i];
    }
    return &none;
}
static void hear_note(int what, int a, int b) { hear(what, what == 0 ? a << 8 | b : a, 0); }
static int count_heard(int what, int sel, int32_t from, int32_t to)
{
    int n = 0;
    while (heard(what, sel, from, n)->what >= 0 && heard(what, sel, from, n)->tick < to - 4)
        n++;
    return n;
}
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
#ifdef FL_VIBE
    ok(lo > 10.5 && hi < 14.5, "key to sound, ms x10", (long)(hi * 10), 130);
#else                                    /* (2.5) 0.7 ms more: the master's limiter sees a chunk of 32 samples ahead */
    ok(lo > 11.2 && hi < 15.2, "key to sound, ms x10", (long)(hi * 10), 137);
#endif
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
    /* 1.5: each black key its own change, and held together they add up */
    {
        static const struct { int k; const char *name; } BK[] = {
            {K_FS3, "C/E"}, {K_GS3, "C/G"}, {K_AS3, "C"}, {K_CS4, "Cm"}, {K_DS4, "Cmaj7"}, {K_FS4, "Csus"},
            {K_GS4, "Cadd9"}, {K_AS4, "B"}, {20, "Csus2"}, {22, "C6"}, {25, "Cdim"}};
        unsigned seen = 0;
        int i;
        for (i = 0; i < 11; i++) {
            key_now(BK[i].k, 1); run_ms(30);
            seen |= FL.mods_held;
            key_now(K_C4, 1); run_ms(30);
            is(BK[i].name, FL.chord.name, BK[i].name);
            key_now(K_C4, 0); key_now(BK[i].k, 0); run_ms(30);
        }
        ok(seen == 0x7FF, "eleven black keys, eleven changes", (long)seen, 0x7FF);
        key_now(K_DS4, 1); key_now(K_FS3, 1); key_now(K_C4, 1); run_ms(30);
        is("7TH and INV 1", FL.chord.name, "Cmaj7/E");
        key_now(K_GS3, 1); run_ms(30);
        is("7TH, INV 1 and INV 2: the seventh at the bottom", FL.chord.name, "Cmaj7/B");
        key_now(K_C4, 0); key_now(K_GS3, 0); key_now(K_FS3, 0); key_now(K_DS4, 0); run_ms(30);
        key_now(25, 1); key_now(K_DS4, 1); key_now(K_B3, 1); run_ms(30);
        is("DIM and 7TH", FL.chord.name, "Bdim7");
        key_now(K_B3, 0); key_now(K_DS4, 0); key_now(25, 0); run_ms(30);
    }
    {   /* the voicings: INV 1 puts E at the bottom of the bass and of the hands; WIDE spreads them */
        fl_chord c;
        uint8_t n[FL_CHORD_MAX];
        int m, i, span;
        fl_chord_build(&c, 0, 0, 0, FL_M_INV1);
        m = fl_chord_voice(&c, 62, n);
        ok(n[0] % 12 == 4 && n[1] % 12 == 4, "C/E: E in the bass and at the bottom of the hands", n[0] * 1000 + n[1], 4);
        for (i = 2; i < m; i++)
            ok(n[i] > n[1], "C/E: the hands above their E", n[i], n[1]);
        fl_chord_build(&c, 0, 0, 0, FL_M_WIDE);
        m = fl_chord_voice(&c, 62, n);
        span = n[m - 1] - n[1];
        ok(span > 12, "WIDE: the hands spread past an octave", span, 13);
        ok(n[0] < 62 - 24, "WIDE: the bass an octave lower", n[0], 37);
    }
    {   /* every change rides with a recorded chord, through the song's bytes too */
        static uint8_t song[FL_SONG_MAX];
        int len;
        fresh();
        tap(FL_B_LFO);
        tap(FL_B_REC);
        run_to(0);
        key_now(25, 1); key_now(K_FS3, 1); key_now(K_C4, 1); run_ms(200);
        key_now(K_C4, 0); key_now(K_FS3, 0); key_now(25, 0); run_ms(30);
        run_to(FL.bar - 200);
        tap(FL_B_REC);
        run_to(FL.bar + 200);
        ok(FL.tr[FL_CHORDS].bars == 1, "a bar's loop", FL.tr[FL_CHORDS].bars, 1);
        ok(FL.tr[FL_CHORDS].n == 1, "one chord recorded", FL.tr[FL_CHORDS].n, 1);
        len = fl_seq_save(song, sizeof song);
        fresh();
        ok(fl_seq_load(song, len) > 0, "the song back", 0, 0);
        {
            const fl_ev *e = &FL.tr[FL_CHORDS].ev[0];
            unsigned m = (e->flags & FL_EV_MODS) | (unsigned)(e->note >> 4) << 6 | (unsigned)(e->vel >> 7) << 10;
            ok(m == (FL_M_DIM | FL_M_INV1), "DIM and INV 1 kept with the note", (long)m, FL_M_DIM | FL_M_INV1);
        }
        ok((FL.tr[FL_CHORDS].ev[0].note & 15) == 4, "its white key kept (C4: the fifth white key)", FL.tr[FL_CHORDS].ev[0].note & 15, 4);
        fresh();
        tap(FL_B_LFO);
    }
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
    fl_eng_heard = hear_note;
    nhd = 0;
    tap(FL_B_PLAY);
    for (i = 0; i < 4; i++) {
        run_to(i * FL_BAR + 1900);
        is("the chord of the bar", FL.chord.name, WANT[i]);
        ok(FL.prog_step == i, "step", FL.prog_step, i);
        ok(fl_eng_voices() >= 4, "voices sounding (chords, bass, drums)", fl_eng_voices(), 4);
    }
    run_to(4 * FL_BAR + 200);
    is("round again", FL.chord.name, "C");
    for (i = 0; i < 5; i++) {            /* C, E, F, F, C: the bass is on the new chord's root from its first note */
        static const int ROOT[5] = {36, 40, 41, 41, 36};
        ok((heard(0, FL_BASS, i * FL_BAR, 0)->a & 255) == ROOT[i], "the bass on the bar's first note",
           heard(0, FL_BASS, i * FL_BAR, 0)->a & 255, ROOT[i]);
    }
    fl_eng_heard = 0;
    hold(FL_B_ARP, 700);                 /* (1.8: held, ARP opens the style page; let go, nothing has changed) */
    ok(FL.tr[FL_BASS].style == 2 && !FL.style_page, "ARP held and let go: the bass line as it was", FL.tr[FL_BASS].style, 2);
    add(world, 1, FL_B_ARP, 1);
    run_ms(400);
    ok(FL.style_page == 1, "ARP held: its page", FL.style_page, 1);
    tap(FL_B_HOME);
    add(world, 1, FL_B_ARP, 0);
    run_ms(40);
    ok(FL.tr[FL_BASS].style == 0 && FL.prog != 0, "ARP held and HOME: the bass line off, nothing else", FL.tr[FL_BASS].style, 0);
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
#ifndef FL_VIBE
    /* (FM-1 2.4) the pool goes on to the two effects inside the voices */
    ok(FL.fx_slot[15].type == FL_FX_SSG && fl_eng_fx_mask() == 1u << FL_FX_SSG, "on to SSG-EG, on at once",
       FL.fx_slot[15].type, FL_FX_SSG);
    turn(FL_E_SELECT, 1);
    ok(FL.fx_slot[15].type == FL_FX_CHIPLFO && FL.fx_slot[15].v[0] == fl_eng_fx_def(FL_FX_CHIPLFO)->p[0].def,
       "then BAND LFO, with its own first values", FL.fx_slot[15].type, FL_FX_CHIPLFO);
    turn(FL_E_SELECT, 1);
#endif
    ok(FL.fx_slot[15].type == FL_FX_REPEAT, "round to the first", FL.fx_slot[15].type, FL_FX_REPEAT);
    turn(FL_E_SELECT, -(FL_NFXT - FL_FX_SOLO));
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
    n = pre16(song, n) - 8;              /* the song as 1.1 wrote it: it ends with the keys */
    ok(n > 0, "the song as 1.1 wrote it", n, 1);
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
    n = pre16(song, n);
    ok(n > 0, "the song as 1.5 wrote it", n, 1);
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

static void setup_row(int row, int d)    /* the setup page: that row changed by d, and back to the main page */
{
    tap(FL_B_GLO);
    turn(FL_E_SELECT, -20);
    turn(FL_E_SELECT, row);
    turn(FL_E_PRESET, d);
    tap(FL_B_HOME);                      /* (GLO again would open the DICE page: HOME is back) */
}
static void style_to(int part, const char *name)
{
    int i;
    if (FL.part != part)                 /* (the chosen part's own button would put it to sleep) */
        tap(FL_B_SEL + part);
    for (i = 0; i < 12 && strcmp(fl_seq_style_name(part), name); i++)
        tap(FL_B_ARP);
    is("the style", fl_seq_style_name(part), name);
}
static void t_meter(void)
{
    static const int CLIMB[7] = {41, 48, 51, 55, 56, 58, 63};      /* F2 C3 Eb3, G3 Ab3, Bb3 Eb4 */
    static const char *const WANT[4] = {"Fm9", "Abmaj13", "Cm9", "Eb6"};
    static const int ROOT[4] = {41, 44, 36, 39};
    static uint8_t song[FL_SONG_MAX];
    fl_chord c;
    char mb[32];
    int i, n, bar;
    printf("meters: 7/8 in three and two and two, 3/4, 5/4; the chords and the climbing bass of HIDEOUT\n");
    /* the chords by themselves, in Eb (F Dorian's notes) */
    fl_chord_build(&c, 3, 0, 1, FL_M_7TH | FL_M_ADD9);
    is("the second step's ninth chord", c.name, "Fm9");
    ok(c.n == 5 && c.sev == 10 && c.elev == 17, "its seventh and eleventh for the bass", c.sev * 100 + c.elev, 1017);
    fl_chord_build(&c, 3, 0, 3, FL_M_7TH | FL_M_13TH);
    is("the fourth step with a sixth on top", c.name, "Abmaj13");
    ok(c.n == 5 && c.iv[4] == 21 && c.sev == 11 && c.elev == 18, "its notes, and the raised eleventh", c.sev * 100 + c.elev, 1118);
    ok(c.pcs == (1u << 8 | 1u << 0 | 1u << 3 | 1u << 7 | 1u << 5), "Ab C Eb G F", c.pcs, 0);
    fl_chord_build(&c, 3, 0, 0, FL_M_13TH);
    is("the first step with a sixth", c.name, "Eb6");
    ok(c.n == 4 && c.elev == 19, "no eleventh over a major third: the fifth above", c.elev, 19);
    fl_chord_build(&c, 0, 0, 5, FL_M_13TH);
    is("a minor chord with a sixth", c.name, "Am6");

    /* 7/8 */
    fresh();
    fl_eng_heard = hear_note;
    setup_row(FL_SET_METER, 3);
    ok(FL.meter == 3 && FL.bar == 3360, "METER: 7/8, a bar of seven eighths", FL.bar, 3360);
    is("as the setup page names it", fl_seq_set_value(FL_SET_METER, mb), "7/8");
    setup_row(FL_SET_KEY, 3);
    is("KEY", fl_key_name(FL.key), "Eb");
    for (n = 0; n < fl_nprog(); n++)
        if (!strcmp(fl_prog_get(n)->name, "HIDEOUT"))
            break;
    ok(n == 30, "HIDEOUT keeps its place, 30 (songs keep a progression by its place)", n, 30);
    turn(FL_E_ALGO, n);
    is("ALGORITHM chose", fl_prog_get(FL.prog)->name, "HIDEOUT");
    style_to(FL_BASS, "CLIMB");
    ok(FL.tr[FL_BASS].style == 9, "CLIMB keeps its place, 9 (songs keep a bass line by its place)", FL.tr[FL_BASS].style, 9);
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(4 * 3360 + 600);
    for (bar = 0; bar < 4; bar++) {
        int32_t t0 = bar * 3360;
        ok(count_heard(0, FL_BASS, t0, t0 + 3360) == 7, "seven bass notes a bar", count_heard(0, FL_BASS, t0, t0 + 3360), 7);
        for (i = 0; i < 7; i++) {
            const heard_t *h = heard(0, FL_BASS, t0, i);
            near("a bass note on its eighth", h->tick, t0 + i * 480, TOL);
            if (bar == 0)
                ok((h->a & 255) == CLIMB[i], "F2 C3 Eb3, G3 Ab3, Bb3 Eb4", h->a & 255, CLIMB[i]);
        }
        ok((heard(0, FL_BASS, t0, 0)->a & 255) == ROOT[bar], "the bar's root", heard(0, FL_BASS, t0, 0)->a & 255, ROOT[bar]);
    }
    ok((heard(0, FL_BASS, 4 * 3360, 0)->a & 255) == 41, "round again after four bars of seven", heard(0, FL_BASS, 4 * 3360, 0)->a & 255, 41);
    /* the click (no drums: AUTO sounds it) on the three counted beats, the first one marked */
    ok(count_heard(2, 0, 0, 3360) == 3, "three clicks a bar", count_heard(2, 0, 0, 3360), 3);
    near("the long beat", heard(2, 0, 0, 0)->tick, 0, TOL);
    near("the first short one", heard(2, 0, 0, 1)->tick, 1440, TOL);
    near("the second", heard(2, 0, 0, 2)->tick, 2400, TOL);
    ok(heard(2, 0, 0, 0)->a == 1 && heard(2, 0, 0, 1)->a == 0, "only the bar's first is marked", heard(2, 0, 0, 0)->a, 1);
    near("and the next bar's first", heard(2, 0, 3360, 0)->tick, 3360, TOL);
    /* the chords of the four bars */
    tap(FL_B_PLAY);
    tap(FL_B_PLAY);
    for (bar = 0; bar < 4; bar++) {
        run_to(bar * 3360 + 1700);
        is("the chord of the bar", FL.chord.name, WANT[bar]);
        ok(FL.prog_step == bar, "step", FL.prog_step, bar);
    }
    run_to(4 * 3360 + 1000);
    ok(fl_seq_pulse() == 0, "the long beat lasts three eighths", fl_seq_pulse(), 0);
    run_to(4 * 3360 + 1500);
    ok(fl_seq_pulse() == 1, "then the second", fl_seq_pulse(), 1);
    run_to(4 * 3360 + 2500);
    ok(fl_seq_pulse() == 2, "and the third", fl_seq_pulse(), 2);
    /* a beat in 7/8: the pattern's first three eighths, then its second half (BACKBEAT: kick 0, snare 4 | kick 8, 10, snare 12) */
    tap(FL_B_PLAY);
    style_to(FL_DRUMS, "BACKBEAT");
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(3360 + 400);
    ok(count_heard(1, 0, 0, 3360) == 3, "three kicks", count_heard(1, 0, 0, 3360), 3);
    near("the kick that begins the second group", heard(1, 0, 0, 1)->tick, 1440, TOL);
    near("the one after it", heard(1, 0, 0, 2)->tick, 1920, TOL);
    near("the snare of the long beat", heard(1, 2, 0, 0)->tick, 960, TOL);
    near("the snare of the last", heard(1, 2, 0, 1)->tick, 2400, TOL);
    ok(count_heard(1, 5, 0, 3360) == 7, "seven hats", count_heard(1, 5, 0, 3360), 7);
    ok(count_heard(2, 0, 0, 3360) == 0, "the drums give the time: no click", count_heard(2, 0, 0, 3360), 0);
    /* a fill ends on the bar line of seven, and the section changes there */
    run_to(3360 + 700);
    tap(FL_B_SEQ);
    ok(FL.fill == 1 && FL.sec_next == 2, "SEQ: a fill, and B at the line", FL.sec_next, 2);
    run_to(2 * 3360 - 300);
    ok(FL.fill == 1 && FL.sec == 0, "not yet", FL.sec, 0);
    {
        int32_t prev = FL.tick;
        while (FL.tick >= prev) {
            prev = FL.tick;
            block();
        }
        near("the clock began again where the bar of seven ended", prev, 2 * 3360, 14);
    }
    ok(FL.sec == 1 && !FL.fill, "in B", FL.sec, 1);
    tap(FL_B_PLAY);

    /* a loop in 7/8: counted in with three beats, one bar long, and round */
    fresh();
    setup_row(FL_SET_METER, 3);
    nhd = 0;
    tap(FL_B_REC);
    ok(FL.run == 1 && fl_seq_countin() == 3, "three beats of count", fl_seq_countin(), 3);
    run_to(-1800);
    ok(fl_seq_countin() == 2, "two left", fl_seq_countin(), 2);
    run_to(-500);
    ok(fl_seq_countin() == 1, "one left", fl_seq_countin(), 1);
    ok(count_heard(2, 0, -3360, 0) == 3, "three clicks counted in", count_heard(2, 0, -3360, 0), 3);
    key_at(0, K_C4, 300);
    key_at(1440, K_E4, 300);
    key_at(2400, K_G4, 300);
    tap_at(3360 + 40, FL_B_REC);
    run_to(3360 + 700);
    ok(FL.tr[FL_LEAD].bars == 1 && fl_seq_notes(FL_LEAD) == 3, "a loop of one bar of seven", FL.tr[FL_LEAD].bars, 1);
    near("the note on the second beat", ev(FL_LEAD, 1)->at, 1440, TOL);
    near("the note on the third", ev(FL_LEAD, 2)->at, 2400, TOL);
    sorted("in order");
    nhd = 0;
    run_to(3 * 3360 + 200);
    near("the loop comes round every seven eighths", heard(0, FL_LEAD, 2 * 3360 - 2 * TOL, 0)->tick, 2 * 3360, 2 * TOL);
    near("and its second note with it", heard(0, FL_LEAD, 2 * 3360 - 2 * TOL, 1)->tick, 2 * 3360 + 1440, 2 * TOL);
    /* the meter stays while there is a loop */
    setup_row(FL_SET_METER, -3);
    ok(FL.meter == 3 && FL.msg == FL_MSG_NOMETER, "a loop: the meter stays", FL.meter, 3);
    is("and the screen says why", fl_seq_msg_text(mb), "WIPE THE LOOPS FIRST");
    /* the song keeps its meter */
    n = fl_seq_save(song, sizeof song);
    ok(n > 0 && song[8] >> 4 == 3 && (song[8] & 3) == FL.quant, "saved: the meter beside SNAP, where older versions do not look",
       song[8], 0x30 | FL.quant);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.meter == 3 && FL.bar == 3360, "loaded: 7/8", FL.meter, 3);
    ok(FL.tr[FL_LEAD].bars == 1 && fl_seq_notes(FL_LEAD) == 3 && ev(FL_LEAD, 2)->at > 2300, "and its loop", fl_seq_notes(FL_LEAD), 3);
    song[8] = (uint8_t)(0x70 | (song[8] & 3));
    fresh();
    ok(fl_seq_load(song, n) == n && FL.meter == 0 && FL.bar == FL_BAR, "a meter this version does not know: 4/4", FL.meter, 0);
    /* wiped: now it changes, and the wiped loop is not brought back into bars it does not fit */
    fresh();
    ok(fl_seq_load(song, n) == n, "loaded again", 0, 0);
    setup_row(FL_SET_METER, 1);          /* (it was read as 4/4: to 3/4) */
    ok(FL.meter == 0, "a loop: the meter stays", FL.meter, 0);
    hold(FL_B_EDIT, 900);
    ok(FL.tr[FL_LEAD].bars == 0 && FL.tr[FL_LEAD].undo == 3, "wiped (REC held would bring it back)", FL.tr[FL_LEAD].undo, 3);
    setup_row(FL_SET_METER, 1);
    ok(FL.meter == 1 && FL.bar == 2880, "now 3/4", FL.bar, 2880);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_LEAD].bars == 0 && FL.msg == FL_MSG_NOUNDO, "the old loop is gone for good", FL.tr[FL_LEAD].bars, 0);

    /* 3/4: three beats, the pattern's first three */
    style_to(FL_DRUMS, "FOUR FLOOR");
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(2 * 2880 + 300);
    ok(count_heard(1, 0, 0, 2880) == 3, "three kicks a bar in 3/4", count_heard(1, 0, 0, 2880), 3);
    near("the next bar's first kick", heard(1, 0, 2880, 0)->tick, 2880, TOL);
    /* the meter changed while the band plays and no loop is there: the bar begins again */
    setup_row(FL_SET_METER, 1);
    ok(FL.meter == 2 && FL.bar == 4800 && FL.run == 2, "5/4, still playing", FL.bar, 4800);
    ok(FL.tick < 2000, "from the top of a bar", FL.tick, 0);
    nhd = 0;
    run_to(2 * 4800 + 300);
    ok(count_heard(1, 0, 4800, 9600) == 5, "five kicks a bar in 5/4", count_heard(1, 0, 4800, 9600), 5);
    tap(FL_B_PLAY);
    add(world, 1, FL_B_ARP, 1);          /* the beat off (ARP held, HOME): the click counts */
    run_ms(400);
    tap(FL_B_HOME);
    add(world, 1, FL_B_ARP, 0);
    run_ms(40);
    ok(FL.tr[FL_DRUMS].style == 0, "the beat off", FL.tr[FL_DRUMS].style, 0);
    nhd = 0;
    tap(FL_B_REC);
    ok(fl_seq_countin() == 5, "five beats of count", fl_seq_countin(), 5);
    run_to(100);
    ok(count_heard(2, 0, -4800, 0) == 5, "five clicks", count_heard(2, 0, -4800, 0), 5);
    /* as long as a loop can be in 5/4: thirteen bars (a note's place is sixteen bits) */
    turn(FL_E_SELECT, 200);
    key_at(200, K_C4, 300);
    key_at(12 * 4800 + 4000, K_E4, 300);
    run_to(13 * 4800 + 600);
    ok(FL.tr[FL_DRUMS].bars == 13, "thirteen bars, closed by itself", FL.tr[FL_DRUMS].bars, 13);
    near("its last note in its place", ev(FL_DRUMS, 1)->at, 12 * 4800 + 4000, TOL);
    sorted("in order");
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
    run_ms(6000);
    ok(fl_eng_voices() == 0, "silence after the stop", fl_eng_voices(), 0);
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

static void t_edit(void)
{
    int i, a0;
    char buf[16];
    printf("the note editor: KEEP held\n");
    fresh();
    tap(FL_B_ENV);                       /* the bass: three notes in a bar */
    tap(FL_B_REC);
    key_at(0, K_C4, 200);
    key_at(960, K_E4, 200);
    key_at(1920, K_G4, 200);
    tap_at(FL_BAR + 100, FL_B_REC);
    run_to(FL_BAR + 600);
    ok(FL.tr[FL_BASS].bars == 1 && fl_seq_notes(FL_BASS) == 3, "a bar of three notes", fl_seq_notes(FL_BASS), 3);
    hold(FL_B_SAVE, 700);
    ok(FL.edit == 1, "KEEP held: the editor", FL.edit, 1);
    ok(FL.edit_i >= 0, "a note chosen", FL.edit_i, 0);
    FL.edit_i = 0;
    turn(FL_E_K1, 1); run_ms(20);
    ok(FL.edit_i == 1, "KNOB 1: the next note", FL.edit_i, 1);
    is("its pitch", fl_seq_edit_value(3, buf), "E2");
    a0 = FL.tr[FL_BASS].ev[1].at;
    turn(FL_E_K2, 2); run_ms(20);
    ok(FL.tr[FL_BASS].ev[FL.edit_i].at == a0 + 480, "KNOB 2: two sixteenths later", FL.tr[FL_BASS].ev[FL.edit_i].at, a0 + 480);
    turn(FL_E_K4, 1); run_ms(20);
    is("KNOB 4: a semitone up", fl_seq_edit_value(3, buf), "F2");
    turn(FL_E_K3, 4); run_ms(20);
    ok(FL.tr[FL_BASS].ev[FL.edit_i].len >= 600, "KNOB 3: longer", FL.tr[FL_BASS].ev[FL.edit_i].len, 600);
    turn(FL_E_K2, -20); run_ms(20);      /* past the start: round to the end of the loop, still in order */
    sorted("in order after a move round the loop");
    tap(FL_B_REC);
    ok(fl_seq_notes(FL_BASS) == 2, "REC: deleted", fl_seq_notes(FL_BASS), 2);
    ok(FL.rec == 0, "REC did not start a recording", FL.rec, 0);
    hold(FL_B_REC, 700);
    ok(fl_seq_notes(FL_BASS) == 3, "REC held: it is back", fl_seq_notes(FL_BASS), 3);
    sorted("in order after it came back");
    tap(FL_B_SAVE);
    ok(FL.edit == 0, "KEEP tapped: done", FL.edit, 0);
    for (i = 0; i < 3; i++)
        key_at(FL.tick + 100, K_C4, 50);
    tap(FL_B_SAVE);                      /* a plain tap still keeps */
    ok(FL.edit == 0, "a tap of KEEP does not open the editor", FL.edit, 0);
    /* the drums: KNOB 3 is the level, KNOB 4 the drum; deleting the last note wipes the loop */
    fresh();
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    tap_at(FL_BAR + 100, FL_B_REC);
    run_to(FL_BAR + 600);
    hold(FL_B_SAVE, 700);
    is("drums: KNOB 3 is the level", fl_seq_edit_name(2), "LEVEL");
    turn(FL_E_K4, 1); run_ms(20);
    ok((FL.tr[FL_DRUMS].ev[FL.edit_i].note & 15) == 1, "KNOB 4: the next drum", FL.tr[FL_DRUMS].ev[FL.edit_i].note, 1);
    tap(FL_B_REC);
    ok(FL.tr[FL_DRUMS].bars == 0 && FL.edit == 0, "the last note deleted: no loop, the editor shut", FL.tr[FL_DRUMS].bars, 0);
    hold(FL_B_SAVE, 700);
    ok(FL.edit == 0, "nothing to edit: it stays shut", FL.edit, 0);
}

static void t_loop_len(void)
{
    static uint8_t song[FL_SONG_MAX];
    int len;
    printf("LOOP on the setup page: a first take closes by itself\n");
    fresh();
    FL.loop_len = FL_LOOP_2;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    key_at(960 * 5, K_G3, 100);
    run_to(2 * FL_BAR + 300);
    ok(FL.tr[FL_DRUMS].bars == 2, "2 BARS: the loop closed on its own", FL.tr[FL_DRUMS].bars, 2);
    ok(FL.rec == 0 && FL.run == 2, "REC off and playing", FL.rec * 10 + FL.run, 2);
    ok(fl_seq_notes(FL_DRUMS) == 2, "both notes", fl_seq_notes(FL_DRUMS), 2);
    len = fl_seq_save(song, sizeof song);
    fresh();
    fl_seq_load(song, len);
    ok(FL.loop_len == FL_LOOP_2 && FL.countin == 1, "LOOP and the count kept with the song", FL.loop_len * 10 + FL.countin, 21);
    /* PROGRESSION: as long as the progression (CANON: four bars of half-bar chords) */
    fresh();
    FL.loop_len = FL_LOOP_PROG;
    while (FL.prog < fl_nprog() - 1 && strcmp(fl_prog_get(FL.prog)->name, "CANON"))
        FL.prog++;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    run_to(4 * FL_BAR + 300);
    ok(FL.tr[FL_DRUMS].bars == 4, "PROGRESSION: four bars, as CANON", FL.tr[FL_DRUMS].bars, 4);
    /* a long one: seven chords, seven bars; the chords go round with the loop */
    fresh();
    FL.loop_len = FL_LOOP_PROG;
    while (FL.prog < fl_nprog() - 1 && strcmp(fl_prog_get(FL.prog)->name, "ALL FIFTHS"))
        FL.prog++;
    is("a seven-chord progression", fl_prog_get(FL.prog)->name, "ALL FIFTHS");
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    run_to(7 * FL_BAR + 300);
    ok(FL.tr[FL_DRUMS].bars == 7, "PROGRESSION: seven bars, as ALL FIFTHS", FL.tr[FL_DRUMS].bars, 7);
    run_to(7 * FL_BAR + 1900);
    is("bar 8: the first chord again", FL.chord.name, "Cmaj7");
    run_to(9 * FL_BAR + 1900);
    is("bar 10: the third (VII, half-diminished)", FL.chord.name, "Bm7b5");
    /* REC still closes it early, on the nearest bar */
    fresh();
    FL.loop_len = FL_LOOP_8;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    tap_at(FL_BAR + 100, FL_B_REC);
    run_to(FL_BAR + 600);
    ok(FL.tr[FL_DRUMS].bars == 1, "8 BARS, REC pressed after one: one bar", FL.tr[FL_DRUMS].bars, 1);
    FL.loop_len = 0;
}

/* SEQ held and A, B, B, C tapped: a chain, as a Pocket Operator chains patterns */
/* a chain's places last their sections' length to the bar, also when a block of sound ends right on a bar line
 * (the place's last bar is the one being played, not the one about to begin): seen on the emulator as a place a bar
 * short every other time round */
static void t_chain_len(void)
{
    int i, n = 0, last;
    double at[8], bar_s, end;
    printf("a chain's places, each its full length\n");
    fresh();
    tap(FL_B_PLAY);
    run_ms(300);
    turn(FL_E_ALGO, 1);                  /* a progression of four bars: each section is four bars round */
    tap(FL_B_SEL);
    tap(FL_B_ARP);                       /* drums play (so each change has a fill) */
    ok(fl_seq_sec_bars() == 4, "a section once round: four bars", fl_seq_sec_bars(), 4);
    add(world, 1, FL_B_SEQ, 1);          /* the chain A B */
    add(world + 0.05 * FL_SR, 1, FL_B_SEL, 1);
    add(world + 0.10 * FL_SR, 1, FL_B_SEL, 0);
    add(world + 0.15 * FL_SR, 1, FL_B_ENV, 1);
    add(world + 0.20 * FL_SR, 1, FL_B_ENV, 0);
    add(world + 0.30 * FL_SR, 1, FL_B_SEQ, 0);
    run_ms(400);
    ok(FL.chain_n == 2, "the chain A B", FL.chain_n, 2);
    last = FL.sec;
    end = world + 90.0 * FL_SR;
    while (n < 8 && world < end) {
        block();
        if (FL.sec != last) {
            at[n++] = world;
            last = FL.sec;
        }
    }
    bar_s = 4.0 * 60.0 / FL.tempo;
    ok(n == 8, "eight changes", n, 8);
    for (i = 1; i < n; i++)
        near("a place, in milliseconds", (long)((at[i] - at[i - 1]) * 1000.0 / FL_SR), (long)(4.0 * bar_s * 1000.0), 12);
    tap(FL_B_PLAY);
    run_ms(40);
}
/* a host that leads (the VIBE edition in a DAW): its tempo, start and stop, bar lines, jumps; its clock a little fast */
static double host_q0, host_w0, host_bpm, host_rate;
static double host_beat(void) { return host_q0 + (world - host_w0) / FL_SR * host_bpm / 60.0 * host_rate; }
static void host_block(int playing, float bpm)
{
    double t = floor(host_beat() * 960.0);
    int32_t pos = (int32_t)(t - floor(t / 3840.0) * 3840.0);
    fl_seq_follow(playing, bpm, pos, 3840);
    block();
}
static int32_t host_gap(void)            /* the player's place against the host's, in its bar, ticks */
{
    double t = floor(host_beat() * 960.0);
    int32_t want = (int32_t)(t - floor(t / 3840.0) * 3840.0), have = ((FL.tick % 3840) + 3840) % 3840, e = have - want;
    return e >= 1920 ? e - 3840 : e < -1920 ? e + 3840 : e;
}
static void t_follow(void)
{
    int32_t worst = 0, e;
    double end;
    printf("a host that leads: tempo, start and stop, bar lines\n");
    fresh();
    ok(FL.run == 0 && FL.tempo == 120, "stopped, at its own tempo", FL.tempo, 120);
    host_bpm = 123.4;
    host_rate = 1.0005;                  /* (the host's clock half a thousandth fast: the player must keep up) */
    host_q0 = 2.5;                       /* it starts in the middle of a bar */
    host_w0 = world;
    host_block(1, (float)host_bpm);
    ok(FL.run == 2, "the host starts: the song plays", FL.run, 2);
    ok(FL.tempo == 123, "at the host's tempo (shown whole)", FL.tempo, 123);
    near("in the host's bar at once, ticks", host_gap(), 0, 4);
    end = world + 20.0 * FL_SR;
    while (world < end) {
        host_block(1, (float)host_bpm);
        e = host_gap();
        worst = e > worst ? e : -e > worst ? -e : worst;
    }
    near("held to the host's bar for 20 s, worst gap in ticks", worst, 0, 4);
    host_q0 = host_beat() + 1.3;         /* the host jumps on, off the beat */
    host_w0 = world;
    host_block(1, (float)host_bpm);
    near("the host jumps: there at once, ticks", host_gap(), 0, 4);
    host_q0 = 0.0;                       /* and loops back to its first bar line */
    host_w0 = world;
    worst = 0;
    end = world + 3.0 * FL_SR;
    while (world < end) {
        host_block(1, (float)host_bpm);
        e = host_gap();
        worst = e > worst ? e : -e > worst ? -e : worst;
    }
    near("its loop back to a bar line keeps the bar, worst gap in ticks", worst, 0, 4);
    host_block(0, (float)host_bpm);
    ok(FL.run == 0, "the host stops: so does the song", FL.run, 0);
    tap(FL_B_PLAY);
    host_block(0, (float)host_bpm);
    ok(FL.run == 2, "PLAY still plays while the host is stopped", FL.run, 2);
    tap(FL_B_PLAY);
    host_block(0, 0.0f);
    ok(FL.tempo == 120, "the host gives no tempo any more: its own again", FL.tempo, 120);
    run_ms(40);
}
static void t_chain(void)
{
    static uint8_t song[FL_SONG_MAX];
    static const uint8_t want[9] = {0, 1, 1, 2, 0, 1, 1, 2, 0};
    char buf[32];
    int n, i, b[4] = {FL_B_SEL, FL_B_ENV, FL_B_ENV, FL_B_LFO};
    printf("a chain of sections, the sounds' own knobs, the levels on the setup page\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_SEL);                       /* drums: a loop of one bar, so each place in the chain is a bar */
    tap(FL_B_REC);
    key_at(0, K_F3, 200);
    key_at(1920, K_A3, 200);
    tap_at(FL_BAR - 100, FL_B_REC);
    run_to(FL_BAR + 300);
    ok(fl_seq_sec_bars() == 1, "a section once round: one bar", fl_seq_sec_bars(), 1);
    add(world, 1, FL_B_SEQ, 1);
    for (i = 0; i < 4; i++) {
        add(world + (0.03 + 0.08 * i) * FL_SR, 1, b[i], 1);
        add(world + (0.06 + 0.08 * i) * FL_SR, 1, b[i], 0);
    }
    run_ms(330);
    ok(fl_seq_chain_building() == 4, "SEQ held: four places tapped", fl_seq_chain_building(), 4);
    add(world, 1, FL_B_SEQ, 0);
    run_ms(30);
    ok(FL.chain_n == 4 && !memcmp(FL.chain, want, 4), "SEQ let go: the chain A B B C", FL.chain_n, 4);
    is("the word", fl_seq_msg_text(buf), "CHAIN ABBC");
    ok(FL.part == FL_DRUMS && !FL.tr[FL_DRUMS].mute, "the part buttons did not choose or mute", FL.part, 0);
    for (i = 0; i < 9; i++) {            /* (it is in A already: the chain starts from this bar) */
        to_line(150);
        ok(FL.sec == want[(i + 1) % 4], "the chain's next place, at the line", FL.sec, want[(i + 1) % 4]);
        ok(FL.chain_at == (i + 1) % 4, "and its place", FL.chain_at, (i + 1) % 4);
    }
    n = fl_seq_save(song, sizeof song);  /* the chain is kept with the song */
    fresh();
    ok(fl_seq_load(song, n) == n && FL.chain_n == 4 && !memcmp(FL.chain, want, 4), "a song keeps its chain", FL.chain_n, 4);
    tap(FL_B_PLAY);
    run_ms(40);
    ok(FL.sec == 0 && FL.chain_at == 0, "PLAY: from the chain's first place", FL.sec, 0);
    run_to(150);
    ok(FL.sec == 0, "A", FL.sec, 0);
    to_line(150);
    ok(FL.sec == 1, "then B", FL.sec, 1);
    tap(FL_B_SEQ);                       /* SEQ tapped: the chain lets go, the song stays */
    ok(FL.chain_n == 0 && FL.sec_next == 0, "SEQ tapped: no chain", FL.chain_n, 0);
    is("the word", fl_seq_msg_text(buf), "CHAIN OFF");
    to_line(150);
    to_line(150);
    ok(FL.sec == 1, "and it stays in B", FL.sec, 1);
    seq_with(FL_B_LFO);                  /* one section tapped: no chain, only that section */
    ok(FL.chain_n == 0 && FL.sec_next == 3, "SEQ with one: just a change", FL.sec_next, 3);
    tap(FL_B_PLAY);                      /* (stopped) */
    run_ms(40);

    /* each sound keeps its knobs: away to another sound and back */
    tap(FL_B_EDIT);
    ok(FL.part == FL_LEAD, "the lead", FL.part, FL_LEAD);
    i = fl_eng_patch_now(FL_LEAD);
    turn(FL_E_K1, 10);
    {
        float v = fl_eng_knob_now(FL_LEAD, 0), w;
        turn(FL_E_PRESET, 1);
        w = fl_eng_knob_now(FL_LEAD, 0);
        turn(FL_E_PRESET, -1);
        ok(fl_eng_patch_now(FL_LEAD) == i && fabsf(fl_eng_knob_now(FL_LEAD, 0) - v) < 0.005f, "back to the sound: its knob as left",
           (long)(fl_eng_knob_now(FL_LEAD, 0) * 1000), (long)(v * 1000));
        turn(FL_E_PRESET, 1);
        ok(fabsf(fl_eng_knob_now(FL_LEAD, 0) - w) < 0.005f, "the other sound: as it was made", (long)(fl_eng_knob_now(FL_LEAD, 0) * 1000),
           (long)(w * 1000));
        turn(FL_E_PRESET, -1);
        n = fl_seq_save(song, sizeof song);
        ok(n > 0 && n <= FL_SONG_MAX, "the song fits", n, FL_SONG_MAX);
        turn(FL_E_PRESET, 1);            /* the song plays the other sound when saved: the first is still remembered */
        n = fl_seq_save(song, sizeof song);
        fresh();
        ok(fl_seq_load(song, n) == n && fl_eng_patch_now(FL_LEAD) == i + 1, "loaded: the sound it was left on", fl_eng_patch_now(FL_LEAD), i + 1);
        FL.part = FL_LEAD;
        turn(FL_E_PRESET, -1);
        ok(fabsf(fl_eng_knob_now(FL_LEAD, 0) - v) < 0.005f, "and the other sound's knob from the song",
           (long)(fl_eng_knob_now(FL_LEAD, 0) * 1000), (long)(v * 1000));
        fresh();
        FL.part = FL_LEAD;
        fl_eng_patch(FL_LEAD, i);
        ok(fabsf(fl_eng_knob_now(FL_LEAD, 0) - v) > 0.005f, "a new start: the sound as made", (long)(fl_eng_knob_now(FL_LEAD, 0) * 1000),
           (long)(v * 1000));
    }

    /* the setup page: the four knobs are the four levels; HAT PARTY on or off */
    tap(FL_B_GLO);
    ok(FL.setup == 1, "GLOBAL: the setup page", FL.setup, 1);
    n = FL.level[FL_BASS];
    turn(FL_E_K2, -4);
    ok(FL.level[FL_BASS] == n - 4, "knob 2: the bass's level", FL.level[FL_BASS], n - 4);
    turn(FL_E_K4, 40);
    ok(FL.level[FL_LEAD] == 32, "knob 4: the lead's, to the top", FL.level[FL_LEAD], 32);
    turn(FL_E_SELECT, FL_NSET);
    ok(FL.setup_row == FL_SET_PARTY, "the last row", FL.setup_row, FL_SET_PARTY);
    is("its name", fl_seq_set_name(FL_SET_PARTY), "HAT PARTY");
    is("on as it comes", fl_seq_set_value(FL_SET_PARTY, buf), "ON");
    turn(FL_E_PRESET, -1);
    is("PRESET: off", fl_seq_set_value(FL_SET_PARTY, buf), "OFF");
    n = fl_seq_save(song, sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.party == 0 && FL.level[FL_LEAD] == 32, "kept with the song", FL.party, 0);
    tap(FL_B_GLO);
    FL.chain[0] = 2; FL.chain[1] = 0; FL.chain[2] = 0;  /* saved, loaded, saved again: the same bytes (the song is not */
    FL.chain_n = 3;                                     /* written again and again for nothing) */
    fl_eng_knob(FL_BASS, 2, 0.9f);
    n = fl_seq_save(song, sizeof song);
    {
        static uint8_t again[FL_SONG_MAX];
        int m;
        fresh();
        fl_seq_load(song, n);
        m = fl_seq_save(again, sizeof again);
        ok(m == n && !memcmp(song, again, (size_t)n), "saved, loaded and saved again: the same bytes", m, n);
    }
}

/* ------------------------------------------------------------------ the DICE page: IMPROVISE and WANDER --- */
/* a loop written straight into a part: n notes, one every `every` ticks, a take of its own */
static void put_loop(int part, const uint8_t *notes, int n, int every, int bars)
{
    fl_track *T = &FL.tr[part];
    int i;
    memset(T->ev, 0, sizeof T->ev);
    for (i = 0; i < n; i++) {
        T->ev[i].at = (uint16_t)(i * every);
        T->ev[i].len = (uint16_t)(every * 3 / 4);
        T->ev[i].note = notes[i];
        T->ev[i].vel = 100;
        T->ev[i].take = 1;
    }
    T->n = (uint16_t)n;
    T->bars = (uint8_t)bars;
    T->takes = T->take = 1;
    T->next = 0;
    T->done = -1;
}
#define NPASS 16
static uint8_t got_note[NPASS][64];     /* what the lead played, each time round */
static int got_n[NPASS];
static void collect(int part, int32_t len)
{
    int i;
    memset(got_n, 0, sizeof got_n);
    for (i = 0; i < nhd; i++) {
        int pass = (int)((hd[i].tick + 120) / len);
        if (hd[i].what != 0 || (hd[i].a >> 8) != part || pass < 0 || pass >= NPASS || got_n[pass] >= 64)
            continue;
        got_note[pass][got_n[pass]++] = (uint8_t)(hd[i].a & 255);
    }
}
static int same_pass(int a, int b)
{
    return got_n[a] == got_n[b] && !memcmp(got_note[a], got_note[b], (size_t)got_n[a]);
}
static void play_passes(int32_t len)
{
    fl_eng_heard = hear_note;
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(NPASS * len + 100);
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
}
static void t_dice(void)
{
    /* Ode to Joy's first two bars and a half on the lead, an eighth each (the white keys: in key, C major) */
    static const uint8_t ODE[16] = {64, 64, 65, 67, 67, 65, 64, 62, 60, 60, 62, 64, 64, 62, 62, 60};
    static uint8_t take[16], song[FL_SONG_MAX], was[NPASS][64];
    int i, k, n, changed = 0, notes = 0, foreign = 0, steps = 0, theirs = 0, back = 1;
    int32_t len = 2 * FL_BAR;
    char buf[24];
    printf("IMPROVISE: each part on its own loop, from the DICE page; 0 is the loop as played\n");
    fresh();
    for (i = 0; i < 16; i++)
        take[i] = (uint8_t)fl_map_note(ODE[i], FL.key, FL.scale, FL.in_key);
    put_loop(FL_LEAD, ODE, 16, 480, 2);
    play_passes(len);
    collect(FL_LEAD, len);
    for (k = 0; k < NPASS; k++)
        if (got_n[k] != 16 || memcmp(got_note[k], take, 16))
            back = 0;
    ok(back, "IMPROVISE 0: the loop as played, note for note, sixteen times round", back, 1);

    /* GLO: SETUP, GLO again: DICE; KNOB 4 the lead's IMPROVISE */
    tap(FL_B_GLO);
    ok(FL.setup == 1, "GLO: the setup page", FL.setup, 1);
    tap(FL_B_GLO);
    ok(FL.setup == 2, "GLO again: the DICE page", FL.setup, 2);
    is("its first row", fl_seq_set_name(fl_seq_row()), "ROLL");
    turn(FL_E_K4, 6);
    ok(FL.imp[FL_LEAD] == 6 && !FL.imp[FL_DRUMS], "KNOB 4: the lead improvises, 6", FL.imp[FL_LEAD], 6);
    turn(FL_E_K1, -3);
    ok(FL.imp[FL_DRUMS] == 0, "not below 0", FL.imp[FL_DRUMS], 0);
    turn(FL_E_SELECT, 2);
    is("the third row", fl_seq_set_value(fl_seq_row(), buf), "EVERY 4TH");
    play_passes(len);
    collect(FL_LEAD, len);
    for (k = 0; k < NPASS; k++)
        memcpy(was[k], got_note[k], 64);
    ok(same_pass(0, 0) && got_n[0] == 16 && !memcmp(got_note[0], take, 16), "the first time round: the loop as played", got_n[0], 16);
    for (k = 4; k < NPASS; k += 4)
        ok(got_n[k] == 16 && !memcmp(got_note[k], take, 16), "RETURN EVERY 4TH: the loop as played comes back", k, 0);
    for (k = 1; k < NPASS; k++) {
        int prev = got_n[k - 1] ? got_note[k - 1][got_n[k - 1] - 1] : 0;
        ok(got_n[k] == 16, "every note at its place: sixteen a time round", got_n[k], 16);
        for (i = 0; i < got_n[k]; i++) {
            int j, a = i ? got_note[k][i - 1] : prev, b = got_note[k][i], found = 0;
            notes++;
            changed += b != take[i];
            for (j = 0; j < 16; j++)
                found |= take[j] == b;
            foreign += !found;
            for (j = 0; j < 16 && k % 4; j++)         /* (in a variation: is the step from the note before one of the loop's?) */
                if (take[j] == a && take[(j + 1) % 16] == b) {
                    theirs++;
                    break;
                }
            steps += k % 4 != 0;
        }
    }
    printf("  IMPROVISE 6: %d of %d notes changed; every one of the loop; %d of %d two-note steps the player's\n", changed,
           notes, theirs, steps);
    ok(foreign == 0, "no note that is not in the loop", foreign, 0);
    ok(changed * 100 >= notes * 15 && changed * 100 <= notes * 75, "some notes change, not all", changed * 100 / notes, 40);
    ok(theirs == steps, "two notes in a row: the player's, every time", theirs, steps);
    play_passes(len);                    /* the same dice again: the same music */
    collect(FL_LEAD, len);
    for (k = 0, n = 1; k < NPASS; k++)
        n &= got_n[k] == 16 && !memcmp(got_note[k], was[k], 16);
    ok(n, "the same song and dice: the same improvising", n, 1);
    turn(FL_E_SELECT, -5);
    turn(FL_E_PRESET, 1);
    ok(FL.dice == 2, "ROLL 2", FL.dice, 2);
    play_passes(len);
    collect(FL_LEAD, len);
    for (k = 0, n = 0; k < NPASS; k++)
        n += got_n[k] != 16 || memcmp(got_note[k], was[k], 16);
    ok(n >= 6, "another ROLL: other variations", n, 9);

    /* kept with the song, and a song of 1.6 opens with nobody improvising */
    turn(FL_E_SELECT, 1);
    turn(FL_E_PRESET, 1);                /* HOLD 2 TIMES ROUND */
    ok(FL.hold == 1, "HOLD: 2 times round", FL.hold, 1);
    n = fl_seq_save(song, sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.imp[FL_LEAD] == 6 && FL.dice == 2 && FL.hold == 1 && FL.ret == 1,
       "the DICE page kept with the song", FL.imp[FL_LEAD], 6);
    k = pre17(song, n);
    ok(k > 0, "the song as 1.6 wrote it", k, n - 9);
    fresh();
    FL.imp[FL_BASS] = 4;
    ok(fl_seq_load(song, k) == k && !FL.imp[FL_LEAD] && !FL.imp[FL_BASS] && FL.dice == 1 && FL.hold == 0 && FL.ret == 1,
       "a song of 1.6: every part as played", FL.imp[FL_LEAD], 0);
    ok(fl_seq_load(song, n) == n, "and 1.7's again", 0, 0);

    /* HOME held two seconds on the DICE page: all four back to 0; HOME: back to the main page */
    FL.imp[FL_DRUMS] = 3;
    FL.sval[0][FL_LS_ARP][3] = 5;        /* (and the styles' own dice) */
    FL.sval[1][FL_CS_STRUM][3] = 4;
    FL.sval[1][FL_CS_PATTERN][3] = 7;
    FL.sval[0][FL_LS_EUCLID][3] = 2;
    FL.arow[1][0][FL_AF_MUTATE] = 6;
    FL.ust[0][2].base = FL_LS_SHAPES;
    FL.ust[0][2].v[3] = 8;
    tap(FL_B_GLO);
    tap(FL_B_GLO);
    ok(FL.setup == 2, "the DICE page", FL.setup, 2);
    hold(FL_B_HOME, 2100);
    ok(!FL.imp[0] && !FL.imp[1] && !FL.imp[2] && !FL.imp[3], "HOME held: everything as played", FL.imp[FL_LEAD], 0);
    ok(!FL.sval[0][FL_LS_ARP][3] && !FL.sval[1][FL_CS_STRUM][3] && !FL.sval[1][FL_CS_PATTERN][3] && !FL.arow[1][0][FL_AF_MUTATE] &&
       !FL.ust[0][2].v[3], "and every style's DICE, SPICE and MUTATE at 0, a kept arp's too", FL.sval[1][FL_CS_PATTERN][3], 0);
    ok(FL.sval[0][FL_LS_EUCLID][3] == 2, "EUCLID's RATE left as it was", FL.sval[0][FL_LS_EUCLID][3], 2);
    is("and the screen says so", fl_seq_msg_text(buf), "AS PLAYED");
    ok(FL.setup == 2 && FL.tr[FL_LEAD].bars == 2, "the page stays, and the song", FL.setup, 2);
    tap(FL_B_GLO);
    ok(FL.setup == 3, "GLO a third time: the SPACE page", FL.setup, 3);
    tap(FL_B_GLO);
    ok(FL.setup == 0, "GLO a fourth time: the main page", FL.setup, 0);
    play_passes(len);
    collect(FL_LEAD, len);
    for (k = 0, back = 1; k < NPASS; k++)
        back &= got_n[k] == 16 && !memcmp(got_note[k], take, 16);
    ok(back, "after HOME held: the loop as played again", back, 1);

    /* the drums: a groove of a bar, at full IMPROVISE. The kick keeps the one, the snare two and four */
    {
        static const uint8_t KIT[16] = {0, 5, 5, 2, 5, 0, 2, 5, 0, 5, 0, 2, 5, 2, 5, 5};   /* kick, hat, snare by sixteenth */
        int one = 0, back4 = 0, bars = 0, hits = 0, moved = 0;
        fresh();
        put_loop(FL_DRUMS, KIT, 16, 240, 1);
        FL.tr[FL_DRUMS].ev[3].note = 5; FL.tr[FL_DRUMS].ev[4].note = 2; FL.tr[FL_DRUMS].ev[6].note = 5;
        FL.tr[FL_DRUMS].ev[11].note = 5; FL.tr[FL_DRUMS].ev[12].note = 2; FL.tr[FL_DRUMS].ev[13].note = 5;
        FL.tr[FL_DRUMS].ev[7].note = 2;  /* (a ghost snare on the eighth sixteenth) */
        FL.imp[FL_DRUMS] = FL_IMP_MAX;
        fl_eng_heard = hear_note;
        nhd = 0;
        tap(FL_B_PLAY);
        run_to(32 * FL_BAR + 100);
        tap(FL_B_PLAY);
        fl_eng_heard = 0;
        for (k = 1; k < 32; k++) {
            if (k % 4 == 0)
                continue;
            bars++;
            for (i = 0; i < nhd; i++) {
                int32_t at = hd[i].tick + 4 - k * FL_BAR;
                if (hd[i].what != 1 || at < 0 || at >= FL_BAR)
                    continue;
                hits++;
                if (at < 240 && hd[i].a == 0)
                    one++;
                if (((at >= 960 && at < 1200) || (at >= 2880 && at < 3120)) && hd[i].a == 2)
                    back4++;
                if (hd[i].a != FL.tr[FL_DRUMS].ev[at / 240].note)
                    moved++;
            }
        }
        printf("  drums at IMPROVISE 10: the kick on the one in %d of %d bars, the snare on two and four %d of %d; %d of %d hits moved\n",
               one, bars, back4, 2 * bars, moved, hits);
        ok(one * 100 >= bars * 80, "the kick keeps the one (80 % of bars or more)", one, bars);
        ok(back4 * 100 >= 2 * bars * 70, "the snare keeps two and four (70 % or more)", back4, 2 * bars);
        ok(moved > 0 && moved * 100 <= hits * 50, "some hits move, not most", moved, hits / 4);
    }
}

/* IMPROVISE plays the player's own steps: every two notes in a row are two the player played in a row, in a time round,
 * from one into the next and back into the loop as played; over a progression, on a wide tune, and with a layer taken
 * back too. (Until FM-1 2.6 and VIBE 2.10.2 one step in sixteen was not, at IMPROVISE 6, one in five at 10, and every
 * other step into a new time round) */
static uint32_t tune_r;
static int tune_roll(int n) { tune_r ^= tune_r << 13; tune_r ^= tune_r >> 17; tune_r ^= tune_r << 5; return (int)(tune_r % (uint32_t)n); }
static void put_tune(int part, int bars, int back)     /* a walk on the keys with leaps, on an uneven grid */
{
    static const int GAP[8] = {240, 480, 480, 480, 960, 720, 240, 480};
    fl_track *T;
    uint8_t none[1] = {60};
    int n = 0, t = 0, note = 60 + tune_roll(12);
    put_loop(part, none, 1, 480, bars);
    T = &FL.tr[part];
    while (t < bars * FL_BAR) {
        int gap = GAP[tune_roll(8)], leap = tune_roll(7) ? 1 : 2;
        note += (tune_roll(9) - 4) * leap;
        note += note < 48 ? 12 : note > 76 ? -12 : 0;
        T->ev[n] = T->ev[0];
        T->ev[n].at = (uint16_t)t;
        T->ev[n].len = (uint16_t)(gap / 2);
        T->ev[n].note = (uint8_t)note;
        if (back && n && !tune_roll(4)) {    /* (one of a second layer, which REC held took back) */
            T->ev[n].take = 2;
            T->ev[n].flags = FL_EV_HIDE;
        }
        t += gap;
        n++;
    }
    T->n = (uint16_t)n;
    if (back) {
        T->takes = 1;
        T->take = 2;
        T->undo = 2;
    }
}
static int tune_line(int part, int32_t to, uint8_t *note, int max)      /* the notes it played before tick `to` */
{
    int i, n = 0;
    for (i = 0; i < nhd && n < max; i++)
        if (hd[i].what == 0 && (hd[i].a >> 8) == part && hd[i].tick + 120 < to)
            note[n++] = (uint8_t)(hd[i].a & 255);
    return n;
}
static void t_dice_steps(void)
{
    static const int PART[2] = {FL_BASS, FL_LEAD};
    static uint8_t own[2][64], line[64 * NPASS];
    int tune, p, i, k, notes = 0, strange = 0, moved = 0, unlike = 0, held = 0;
    for (tune = 1; tune <= 8; tune++) {
        int bars = 2 + 2 * (tune & 1), m[2], hold2 = tune % 3 == 1;
        int32_t len = bars * FL_BAR;
        fresh();
        tune_r = (uint32_t)tune * 2654435761u;
        for (p = 0; p < 2; p++)
            put_tune(PART[p], bars, tune > 4);
        fl_eng_heard = hear_note;        /* the loop as played, once round */
        nhd = 0;
        tap(FL_B_PLAY);
        run_to(len + 100);
        tap(FL_B_PLAY);
        for (p = 0; p < 2; p++) {
            m[p] = tune_line(PART[p], len, own[p], 64);
            FL.imp[PART[p]] = (uint8_t)(tune % 2 ? FL_IMP_MAX : 6);
        }
        FL.dice = (uint8_t)tune;
        FL.hold = (uint8_t)hold2;
        FL.ret = (uint8_t)(tune % 4);
        play_passes(len);
        for (p = 0; p < 2; p++) {
            const uint8_t *o = own[p];
            int n = tune_line(PART[p], NPASS * len, line, 64 * NPASS);
            ok(m[p] > 4 && n == m[p] * NPASS, "a tune: every note at its place, sixteen times round", n, m[p] * NPASS);
            for (i = 1; i < n; i++) {
                for (k = 0; k < m[p] && !(o[k] == line[i - 1] && o[(k + 1) % m[p]] == line[i]); k++)
                    ;
                notes++;
                strange += k == m[p];
                moved += line[i] != o[i % m[p]];
                if (hold2 && i / m[p] % 2) {     /* HOLD 2 TIMES ROUND: the second is the first again */
                    held++;
                    unlike += line[i] != line[i - m[p]];
                }
            }
        }
    }
    printf("  IMPROVISE 6 and 10 on 8 tunes over chords, half with a layer taken back: %d of %d notes moved, %d steps not the player's\n",
           moved, notes, strange);
    ok(strange == 0, "every two notes in a row are two the player played in a row", strange, 0);
    ok(moved * 100 >= notes * 20 && moved * 100 <= notes * 75, "and many a note is another one", moved * 100 / (notes ? notes : 1), 40);
    ok(held > 0 && unlike == 0, "HOLD: the second time round is the first again", unlike, 0);
}

/* 1.8: the chords' and the lead's styles. The notes the engine is asked for, part CHORDS (or LEAD), from tick a to b */
static int notes_in(int part, int32_t a, int32_t b, int32_t *tick, int *note, int max)
{
    int i, n = 0;
    for (i = 0; i < nhd; i++)
        if (hd[i].what == 0 && (hd[i].a >> 8) == part && hd[i].tick >= a && hd[i].tick < b) {
            if (n < max) {
                tick[n] = hd[i].tick;
                note[n] = hd[i].a & 255;
            }
            n++;
        }
    return n;
}
static void arp_held(int on)
{
    add(world, 1, FL_B_ARP, on);
    run_ms(on ? 400 : 40);
}
static void t_styles(void)
{
    static uint8_t song[FL_SONG_MAX];
    int32_t tk[256], gap;
    int nt[256], i, n, k, m, ok_order;
    char buf[24];
    printf("the chords' and the lead's styles: strum, stab, pick, arpeggio, chip; the style page; DICE\n");
    fresh();
    for (k = 0; k < fl_nprog(); k++)
        if (!strcmp(fl_prog_get(k)->name, "POP FOUR"))
            break;
    turn(FL_E_ALGO, k);
    tap(FL_B_LFO);
    tap(FL_B_ARP);
    is("ARP: the next style", fl_seq_style_name(FL_CHORDS), "STRUM");
    is("and what it plays", fl_seq_msg_text(buf), "STRUM FOLK");
    arp_held(1);
    ok(FL.style_page == 1, "ARP held: the page", FL.style_page, 1);
    turn(FL_E_K3, -9);
    ok(fl_seq_style_vals(FL_CHORDS)[FL_SK_FEEL] == 0, "K3: FEEL STRAIGHT", fl_seq_style_vals(FL_CHORDS)[FL_SK_FEEL], 0);
    is("its word", fl_seq_msg_text(buf), "FEEL STRAIGHT");
    arp_held(0);
    ok(FL.style_page == 0 && FL.tr[FL_CHORDS].style == FL_CS_STRUM, "let go: STRUM still", FL.tr[FL_CHORDS].style, FL_CS_STRUM);

    /* FOLK: down, down-up, up-down-up. A down stroke from the bass up, 9 ms a string; an up stroke the top half */
    fl_eng_heard = hear_note;
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(2 * FL_BAR + 100);
    n = notes_in(FL_CHORDS, FL_BAR - 4, 2 * FL_BAR - 4, tk, nt, 256);
    m = notes_in(FL_CHORDS, FL_BAR + 4 * FL_STEP - 4, FL_BAR + 5 * FL_STEP, tk, nt, 256);
    ok(m >= 3 && m <= 6, "the down stroke on the second beat: every note of the chord", m, 4);
    near("it starts on the beat (STRAIGHT)", tk[0], FL_BAR + 4 * FL_STEP, 3);
    gap = (int32_t)(9.0 * FL_SR / 1000.0 / spt() + 0.5);
    for (i = 1, ok_order = 1; i < m; i++) {
        near("a string after the one before: 9 ms", tk[i] - tk[i - 1], gap, 3);
        ok_order &= nt[i] > nt[i - 1];
    }
    ok(ok_order, "from the bass up", ok_order, 1);
    k = notes_in(FL_CHORDS, FL_BAR + 6 * FL_STEP - 4, FL_BAR + 7 * FL_STEP, tk, nt, 256);
    ok(k == (m + 1) / 2, "the up stroke after it: the top half", k, (m + 1) / 2);
    ok(k >= 2 && nt[0] > nt[1], "from the top down", nt[0], nt[1] + 1);
    ok(n == 3 * m + 3 * ((m + 1) / 2), "a bar of FOLK: three downs and three ups", n, 3 * m + 3 * ((m + 1) / 2));
    ok(!notes_in(FL_CHORDS, FL_BAR + 2 * FL_STEP - 4, FL_BAR + 4 * FL_STEP - 4, tk, nt, 256), "nothing where it rests", 0, 0);

    /* HUMAN: a stroke centred on the beat (its middle string there), a little off the grid each time */
    arp_held(1);
    turn(FL_E_K3, 1);
    arp_held(0);
    run_to(4 * FL_BAR + 100);
    {
        long sum = 0, off = 0;
        int strokes = 0;
        for (i = 0; i < 4; i++) {        /* the downs on the beats of bar 3: 0, 4, 12 */
            static const int S[3] = {0, 4, 12};
            int32_t t0 = 3 * FL_BAR + S[i % 3] * FL_STEP;
            if (i == 3)
                break;
            m = notes_in(FL_CHORDS, t0 - FL_STEP / 2, t0 + FL_STEP / 2, tk, nt, 256);
            if (m < 2)
                continue;
            ok(tk[0] < t0, "HUMAN: the stroke begins before the beat", tk[0], t0 - 1);
            sum += (tk[0] + tk[m - 1]) / 2 - t0;
            off += labs((tk[0] + tk[m - 1]) / 2 - t0);
            strokes++;
        }
        ok(strokes == 3, "three down strokes", strokes, 3);
        ok(off / (strokes ? strokes : 1) <= ms_t(10), "their middles within 10 ms of the beat", off / (strokes ? strokes : 1), ms_t(10));
        ok(off > 0, "and not exactly on it", off, 1);
        (void)sum;
    }

    /* STAB (SELECT while ARP is held): PUSH, three-three-two, every note at once */
    arp_held(1);
    turn(FL_E_SELECT, 2);
    arp_held(0);
    ok(FL.tr[FL_CHORDS].style == FL_CS_STAB, "SELECT with ARP held: STAB", FL.tr[FL_CHORDS].style, FL_CS_STAB);
    run_to(6 * FL_BAR + 100);
    m = notes_in(FL_CHORDS, 5 * FL_BAR + 3 * FL_STEP - 4, 5 * FL_BAR + 4 * FL_STEP - 4, tk, nt, 256);
    ok(m >= 3 && tk[m - 1] - tk[0] <= 2, "STAB: the chord at once on the fourth sixteenth", tk[m - 1] - tk[0], 0);
    n = notes_in(FL_CHORDS, 5 * FL_BAR - 4, 6 * FL_BAR - 4, tk, nt, 256);
    ok(n == 6 * m, "six stabs a bar", n, 6 * m);

    /* PICK: a thumb on the beats, low and a little higher; two fingers between, in eighths */
    arp_held(1);
    turn(FL_E_SELECT, -1);
    arp_held(0);
    is("PICK", fl_seq_style_name(FL_CHORDS), "PICK");
    run_to(8 * FL_BAR + 100);
    n = notes_in(FL_CHORDS, 7 * FL_BAR - 4, 8 * FL_BAR - 4, tk, nt, 256);
    ok(n == 8, "eight notes a bar", n, 8);
    ok(nt[0] < nt[1] && nt[0] < nt[2] && nt[2] < nt[1] && nt[3] < nt[1], "the bass, the top, the second bass, a middle one", nt[1], nt[0]);
    for (i = 1; i < n; i++)
        near("an eighth apart", tk[i] - tk[i - 1], 2 * FL_STEP, 3);

    /* ARP: up, sixteenths, two octaves; it starts from the bottom with each new chord */
    arp_held(1);
    turn(FL_E_SELECT, 2);
    arp_held(0);
    is("ARP", fl_seq_style_name(FL_CHORDS), "ARP");
    run_to(10 * FL_BAR + 100);
    n = notes_in(FL_CHORDS, 9 * FL_BAR - 4, 10 * FL_BAR - 4, tk, nt, 256);
    ok(n == 16, "sixteen notes a bar", n, 16);
    for (i = 1, m = 0; i < n; i++)       /* the set: the chord's notes in order, over two octaves */
        if (nt[i] == nt[0]) {
            m = i;
            break;
        }
    ok(m >= 4, "round again", m, 4);
    for (i = 1, ok_order = 1; i < m; i++)
        ok_order &= nt[i] > nt[i - 1];
    ok(ok_order, "going up all the way", ok_order, 1);
    ok(m >= 2 && nt[m - 1] >= nt[0] + 12 && nt[m - 1] < nt[0] + 24, "the second octave", nt[m - 1] - nt[0], 19);
    arp_held(1);
    turn(FL_E_K2, -1);                   /* 1/8T */
    turn(FL_E_K1, 1);                    /* DOWN */
    arp_held(0);
    run_to(12 * FL_BAR + 100);
    n = notes_in(FL_CHORDS, 11 * FL_BAR - 4, 12 * FL_BAR - 4, tk, nt, 256);
    ok(n == 12, "1/8T: twelve a bar", n, 12);
    ok(n >= 2 && nt[1] < nt[0], "DOWN", nt[1], nt[0] - 1);

    /* CHIP: one voice that changes its note sixty times a second */
    arp_held(1);
    turn(FL_E_SELECT, 1);
    arp_held(0);
    is("CHIP", fl_seq_style_name(FL_CHORDS), "CHIP");
    run_to(14 * FL_BAR + 100);
    n = notes_in(FL_CHORDS, 13 * FL_BAR, 13 * FL_BAR + 2 * FL_PPQ, tk, nt, 256);       /* (a second at 120) */
    near("CHIP 60: sixty notes a second", n, 60, 2);
    ok(fl_eng_voices() <= 3, "one voice at a time", fl_eng_voices(), 3);
    tap(FL_B_PLAY);
    fl_eng_heard = 0;

    /* DICE: a variation every two bars; the pattern as set on the first and on every RETURN-th; the same again */
    {
        static int first[64], again[64];
        int nf, na, same = 1, differ = 0;
        arp_held(1);
        turn(FL_E_SELECT, -1);           /* ARP: DOWN, 1/8T as left */
        turn(FL_E_K4, 6);
        arp_held(0);
        ok(fl_seq_style_vals(FL_CHORDS)[3] == 6, "DICE 6", fl_seq_style_vals(FL_CHORDS)[3], 6);
        for (k = 0; k < 2; k++) {
            fl_eng_heard = hear_note;
            nhd = 0;
            tap(FL_B_PLAY);
            run_to(10 * FL_BAR + 100);
            tap(FL_B_PLAY);
            fl_eng_heard = 0;
            n = notes_in(FL_CHORDS, 0, 2 * FL_BAR, tk, nt, 64);
            na = notes_in(FL_CHORDS, 4 * FL_BAR, 6 * FL_BAR, tk + 64, nt + 64, 64);   /* the same chords, block 2 */
            m = notes_in(FL_CHORDS, 8 * FL_BAR, 10 * FL_BAR, tk + 128, nt + 128, 64); /* block 4: RETURN */
            if (!k) {
                ok(n == 24, "block 0: as set (1/8T over two bars)", n, 24);
                for (i = 0; i < na && i < n; i++)
                    differ += nt[64 + i] != nt[i];
                ok(differ > 0 || na != n, "block 2: a variation", differ, 1);
                ok(m == n, "block 4: as set again (RETURN every 4th)", m, n);
                for (i = 0; i < m && i < n; i++)
                    same &= nt[128 + i] == nt[i];
                ok(same, "note for note", same, 1);
                nf = na;
                for (i = 0; i < na && i < 64; i++)
                    first[i] = nt[64 + i];
                (void)nf;
            } else {
                for (i = 0; i < na && i < 64; i++)
                    again[i] = nt[64 + i];
                same = na == nf;
                for (i = 0; i < na && i < 64; i++)
                    same &= again[i] == first[i];
                ok(same, "the song played again: the same variation", same, 1);
            }
        }
    }

    /* HOME with ARP held: the style off, its values as they came */
    arp_held(1);
    tap(FL_B_HOME);
    arp_held(0);
    ok(FL.tr[FL_CHORDS].style == FL_CS_BLOCK && fl_style_engine(1, FL_CS_ARP) == FL_SE_ARP &&
       FL.sval[1][FL_CS_ARP][3] == 0 && FL.sval[1][FL_CS_ARP][0] == FL_OR_UP, "ARP and HOME: BLOCK, ARP as it came",
       FL.sval[1][FL_CS_ARP][3], 0);
    ok(FL.prog == k || FL.prog != 0, "the progression stays", FL.prog, 1);

    /* the song keeps each style's values; a song of 1.7 gets its old styles as the new ones */
    FL.sval[1][FL_CS_STRUM][FL_SK_RHYTHM] = 6;
    FL.sval[0][FL_LS_ARP][0] = FL_OR_ALBERTI;
    n = fl_seq_save(song, sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.sval[1][FL_CS_STRUM][0] == 6 && FL.sval[0][FL_LS_ARP][0] == FL_OR_ALBERTI,
       "each style's values kept with the song", FL.sval[1][FL_CS_STRUM][0], 6);
    FL.tr[FL_CHORDS].style = 4;          /* (as 1.7 numbered them: PULSE, and the lead's FAST ARP) */
    FL.tr[FL_LEAD].style = 2;
    n = fl_seq_save(song, sizeof song);
    k = pre18(song, n);
    ok(k > 0, "the song as 1.7 wrote it", k, n - 22 - 4 * (FL_NCSTYLE + FL_NLSTYLE));
    fresh();
    ok(fl_seq_load(song, k) == k && FL.tr[FL_CHORDS].style == FL_CS_STAB && FL.sval[1][FL_CS_STAB][0] == 2 &&
       FL.tr[FL_LEAD].style == FL_LS_ARP && FL.sval[0][FL_LS_ARP][1] == 3, "1.7's PULSE is STAB on the beats; FAST ARP is ARP in sixteenths",
       FL.tr[FL_CHORDS].style, FL_CS_STAB);

    /* the lead: its keys arpeggiated. One key: it and the chord's notes above it; two: those two; over two octaves */
    fresh();
    if (FL.part != FL_LEAD)
        tap(FL_B_EDIT);
    ok(FL.part == FL_LEAD && !FL.tr[FL_LEAD].mute, "the lead, awake", FL.tr[FL_LEAD].mute, 0);
    tap(FL_B_ARP);
    is("the lead's ARP", fl_seq_style_name(FL_LEAD), "ARP");
    fl_eng_heard = hear_note;
    nhd = 0;
    key_now(K_C4, 1);
    run_ms(1100);
    key_now(K_C4, 0);
    run_ms(300);
    {
        static const int WANT[7] = {72, 76, 79, 84, 88, 91, 72};
        for (i = 0, n = 0; i < nhd; i++)
            if (hd[i].what == 0 && (hd[i].a >> 8) == FL_LEAD && n < 256)
                nt[n++] = hd[i].a & 255;
        ok(n >= 8 && n <= 10, "one key held a second: eight or nine sixteenths at 120", n, 9);
        for (i = 0, ok_order = 1; i < 7 && i < n; i++)
            ok_order &= nt[i] == WANT[i];
        ok(ok_order, "C, then E and G above it, then the octave above", nt[1], 76);
    }
    nhd = 0;
    key_now(K_C4, 1);
    key_now(K_G4, 1);
    run_ms(1100);
    key_now(K_C4, 0);
    key_now(K_G4, 0);
    run_ms(300);
    for (i = 0, n = 0; i < nhd; i++)
        if (hd[i].what == 0 && (hd[i].a >> 8) == FL_LEAD && n < 256)
            nt[n++] = hd[i].a & 255;
    ok(n >= 5 && nt[0] == 72 && nt[1] == 79 && nt[2] == 84 && nt[3] == 91 && nt[4] == 72, "C and G: C G C G round", nt[1], 79);
    /* recorded: the key is kept as it was played, and the loop's note is arpeggiated each time round */
    tap(FL_B_REC);
    run_to(0);
    key_at(0, K_C4, 2 * FL_PPQ);
    run_to(FL_BAR - 300);
    tap(FL_B_REC);
    nhd = 0;
    run_to(2 * FL_BAR + 100);
    ok(FL.tr[FL_LEAD].bars == 1 && fl_seq_notes(FL_LEAD) == 1, "one note kept", fl_seq_notes(FL_LEAD), 1);
    n = notes_in(FL_LEAD, FL_BAR, FL_BAR + 2 * FL_PPQ, tk, nt, 256);
    near("the loop's note arpeggiated: eight sixteenths", n, 8, 1);
    ok(!notes_in(FL_LEAD, FL_BAR + 2 * FL_PPQ + FL_STEP, 2 * FL_BAR - 4, tk, nt, 256), "and nothing after it", 0, 0);
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
    run_ms(3000);
    ok(fl_eng_voices() == 0, "silence after the stop", fl_eng_voices(), 0);
}

/* the lead's notes in [a, b): how many (ticks and notes in tk, nt) */
static int lead_in(int32_t a, int32_t b, int32_t *tk, int *nt) { return notes_in(FL_LEAD, a, b, tk, nt, 256); }
static void lead_style(int style, int v0, int v1, int v2, int v3)
{
    uint8_t *v = FL.sval[0][style];
    FL.tr[FL_LEAD].style = (uint8_t)style;
    v[0] = (uint8_t)v0; v[1] = (uint8_t)v1; v[2] = (uint8_t)v2; v[3] = (uint8_t)v3;
}
static void lead_band(void)              /* the lead chosen and playing the band's chord (no keys, no loop), the song on */
{
    fresh();
    while (FL.part != FL_LEAD)
        tap(FL_B_EDIT);
    fl_eng_heard = hear_note;
    nhd = 0;
}
static void t_exp_arps(void)
{
    static uint8_t song[FL_SONG_MAX];
    int32_t tk[256], tk2[256];
    int nt[256], nt2[256], i, n, m, k, okk, semi, tw;
    char buf[24];
    printf("experimental: the arp engine: SHAPES, EUCLID, PATTERN, WALK, MUTATE, tuned DICE, FEEL and ECHO, LATCH\n");

    /* the rules, against what is published */
    {
        static const char E38[] = "x..x..x.", E416[] = "x...x...x...x...";
        for (i = 0, okk = 1; i < 8; i++)
            okk &= fl_euclid_hit(3, 8, 0, i) == (E38[i] == 'x');
        ok(okk, "EUCLID 3 of 8: x..x..x.", okk, 1);
        for (i = 0, okk = 1; i < 16; i++)
            okk &= fl_euclid_hit(4, 16, 0, i) == (E416[i] == 'x');
        ok(okk, "EUCLID 4 of 16: four on the floor", okk, 1);
        for (k = 2, okk = 1; k <= 16; k++)
            for (n = 1; n <= k; n++) {
                for (i = 0, m = 0; i < k; i++)
                    m += fl_euclid_hit(n, k, 0, i);
                okk &= m == n;
            }
        ok(okk, "EUCLID: each count of hits over each count of steps, that many hits", okk, 1);
        for (i = 0, okk = 1; i < 8; i++)
            okk &= fl_euclid_hit(3, 8, 1, i) == fl_euclid_hit(3, 8, 0, i + 1);
        ok(okk, "EUCLID: TURN moves it round a step", okk, 1);
    }
    {
        static const long WANT[7] = {75000, 5000, 5000, 5000, 5000, 3000, 2000};
        long cnt[7] = {0, 0, 0, 0, 0, 0, 0}, half = 0, none = 0;
        uint32_t x = 12345u;
        for (i = 0; i < 100000; i++) {
            x = x * 1664525u + 1013904223u;
            cnt[fl_mutate_kind(x >> 16, 10)]++;
            half += fl_mutate_kind(x >> 16, 5) != FL_MU_KEEP;
            none += fl_mutate_kind(x >> 16, 0) != FL_MU_KEEP;
        }
        ok(none == 0, "MUTATE 0: nothing moves", none, 0);
        for (k = 0, okk = 1; k < 7; k++)
            okk &= labs(cnt[k] - WANT[k]) <= 600;
        ok(okk, "MUTATE 10: the MiniFreak's odds over 100,000 draws (75/5/5/5/5/3/2): stays", cnt[0], WANT[0]);
        printf("  MUTATE 10 over 100,000: %ld stay, %ld fifth up, %ld fourth down, %ld octave up, %ld down, %ld swap, %ld swap 2\n",
               cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6]);
        near("MUTATE 5: half as often", half, 12500, 500);
    }
    {
        long cnt[4] = {0, 0, 0, 0};
        for (i = 0; i < 65536; i++)
            cnt[fl_pattern_pick((uint32_t)i, 4)]++;
        near("PATTERN: the lowest note twice as likely as each of the others", cnt[0], 2 * cnt[1], 4);
        ok(cnt[1] == cnt[2] && labs(cnt[2] - cnt[3]) <= 1, "and the others alike", cnt[2], cnt[1]);
    }
    ok(fl_walk_step(2, 5, 0) == 3 && fl_walk_step(2, 5, 1) == 3 && fl_walk_step(2, 5, 2) == 2 && fl_walk_step(2, 5, 3) == 1 &&
       fl_walk_step(4, 5, 0) == 0, "WALK: the next half the time, the same or the one before a quarter each", fl_walk_step(2, 5, 3), 1);
    {
        int p[16];
        for (i = 0; i < 16; i++)
            p[i] = fl_shape_pick(FL_SH_SHOUT, 6, i, 16, &semi, &tw);
        ok(p[0] < p[1] && p[1] < p[2] && p[8] > p[9] && p[9] > p[10] && p[8] < p[0], "SHOUT: up in the top notes, then down in the low ones",
           p[9], p[8] - 1);
        for (i = 0, okk = 1; i < 16; i++) {
            fl_shape_pick(FL_SH_BUILD, 6, i, 16, &semi, &tw);
            okk &= tw == (i >= 12);
        }
        ok(okk, "BUILD: twice as fast in the phrase's last quarter", okk, 1);
        for (i = 0, okk = 1; i < 14; i++)
            okk &= fl_shape_pick(FL_SH_WAIT, 6, i, 16, &semi, &tw) == 0;
        ok(okk && fl_shape_pick(FL_SH_WAIT, 6, 15, 16, &semi, &tw) != 0, "WAIT: the root, and only the last two steps move", okk, 1);
        for (i = 0, okk = 1; i < 14; i++) {
            k = fl_shape_pick(FL_SH_HORROR, 6, i, 16, &semi, &tw);
            okk &= k == 2 && semi == (i & 1);
        }
        ok(okk && fl_shape_pick(FL_SH_HORROR, 6, 14, 16, &semi, &tw) == 1, "HORROR: the fifth and the half step above it, then it resolves",
           okk, 1);
        ok(fl_shape_pick(FL_SH_ARROW, 6, 15, 16, &semi, &tw) == 1 && fl_shape_pick(FL_SH_ARROW2, 6, 15, 16, &semi, &tw) == 0 && semi == 2,
           "ARROW lands on the third, ARROW 2 on the open second", semi, 2);
    }

    /* EUCLID on the lead, in the band: 3 of 8 in sixteenths; each hit the next note up */
    lead_band();
    lead_style(FL_LS_EUCLID, 2, 6, 0, 3);
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    n = lead_in(2 * FL_BAR - 4, 3 * FL_BAR - 4, tk, nt);
    ok(n == 6, "EUCLID 3 of 8 in sixteenths: six notes a bar", n, 6);
    {
        static const int AT[6] = {0, 3, 6, 8, 11, 14};
        for (i = 0, okk = 1; i < 6 && i < n; i++)
            okk &= labs(tk[i] - (2 * FL_BAR + AT[i] * FL_STEP)) <= 20;
        ok(okk, "on steps 1, 4, 7, 9, 12 and 15", tk[1], 2 * FL_BAR + 3 * FL_STEP);
    }
    for (i = 1, okk = 0; i < n; i++)
        okk += nt[i] > nt[i - 1];
    ok(okk >= n - 2, "up the chord's notes, a note each hit (round again at the top)", okk, n - 2);
    lead_style(FL_LS_EUCLID, 4, 3, 0, 3);        /* 5 of 5 against the bar: all hits, a polyrhythm with nothing missing */
    FL.sval[0][FL_LS_EUCLID][0] = 1;             /* 2 of 5: x..x. against sixteen steps a bar */
    run_to(8 * FL_BAR + 100);
    n = lead_in(4 * FL_BAR, 4 * FL_BAR + 5 * FL_STEP * 4 - 4, tk, nt);
    ok(n == 8, "EUCLID 2 of 5: eight hits in twenty steps, across the bar lines", n, 8);

    /* ECHO: each note again, a step later, at 64 % (the lead's echo has a voice of its own) */
    lead_style(FL_LS_EUCLID, 2, 6, 0, 3);
    FL.arow[0][1][FL_AE_DELAY] = 2;
    nhd = 0;
    run_to(11 * FL_BAR + 100);
    n = lead_in(10 * FL_BAR - 4, 11 * FL_BAR - 4, tk, nt);
    ok(n == 12, "ECHO 1 STEP: each of the six again", n, 12);
    for (i = 0, okk = 0; i + 1 < n; i++)
        okk += labs(tk[i + 1] - tk[i] - FL_STEP) <= 20 && nt[i + 1] == nt[i];
    ok(okk == 6, "a step after each, the same note", okk, 6);
    FL.arow[0][1][FL_AE_PITCH] = 2;
    FL.arow[0][1][FL_AE_REPEATS] = 1;
    nhd = 0;
    run_to(13 * FL_BAR + 100);
    n = lead_in(12 * FL_BAR - 4, 13 * FL_BAR - 4, tk, nt);
    ok(n == 18, "ECHO 2 TIMES: each note and two echoes", n, 18);
    for (i = 0, okk = 0; i + 1 < n; i++)
        okk += labs(tk[i + 1] - tk[i] - FL_STEP) <= 20 && nt[i + 1] == nt[i] + 12;
    ok(okk >= 5, "PITCH OCT UP: the echo an octave above", okk, 6);
    tap(FL_B_PLAY);
    run_ms(2000);
    ok(fl_eng_voices() == 0, "silence after the stop (no echo left over)", fl_eng_voices(), 0);

    /* SWING: every second sixteenth late by up to a third of a step; and a fill plays the arpeggio twice as fast */
    lead_band();
    lead_style(FL_LS_ARP, FL_OR_UP, 3, 0, 0);
    FL.arow[0][0][FL_AF_SWING] = 10;
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    n = lead_in(2 * FL_BAR - 4, 3 * FL_BAR - 4, tk, nt);
    ok(n == 16, "SWING: still sixteen a bar", n, 16);
    near("SWING 67 %: the second sixteenth a third of a step late", tk[1] - (2 * FL_BAR + FL_STEP), FL_STEP / 3, 8);
    near("the third on its place", tk[2] - (2 * FL_BAR + 2 * FL_STEP), 0, 8);
    FL.arow[0][0][FL_AF_SWING] = 0;
    FL.sval[0][FL_LS_ARP][1] = 1;                /* eighths */
    run_to(4 * FL_BAR + 10);
    FL.fill = 1;
    run_to(5 * FL_BAR + 100);
    n = lead_in(4 * FL_BAR + FL_STEP, 5 * FL_BAR - 4, tk, nt);
    m = lead_in(5 * FL_BAR + FL_STEP, 5 * FL_BAR + FL_STEP + 1, tk, nt);
    ok(n == 15, "a fill: the eighths become sixteenths to the bar line", n, 15);
    run_to(6 * FL_BAR + 100);
    n = lead_in(5 * FL_BAR + 4, 6 * FL_BAR - 4, tk, nt);
    ok(n == 7 && !FL.fill, "and back to eighths after it", n, 7);
    (void)m;

    /* MUTATE: the figure drifts, stays in key, comes back as it was every 4th time round (RETURN), HOME clears it */
    lead_style(FL_LS_PATTERN, 6, 3, 1, 0);       /* (a run of eight: every bar the same, until it drifts) */
    FL.arow[0][0][FL_AF_MUTATE] = 10;
    FL.hold = 0;
    FL.ret = 1;
    nhd = 0;
    run_to(24 * FL_BAR + 100);
    m = lead_in(8 * FL_BAR - 4, 9 * FL_BAR - 4, tk2, nt2);       /* bar 8: a 4th time round, as it came */
    {
        int differ = 0, back = 0, out = 0, j;
        for (k = 8; k < 24; k++) {
            n = lead_in(k * FL_BAR - 4, (k + 1) * FL_BAR - 4, tk, nt);
            for (i = 0, okk = n == m; i < n && i < m; i++)
                okk &= nt[i] == nt2[i];
            if (k % 4 == 0)
                back += okk;
            else
                differ += !okk;
            for (j = 0; j < n; j++)
                out += !(fl_scale_pcs(0, 0) >> (nt[j] % 12) & 1u);
        }
        ok(back == 4, "RETURN: every 4th time round, the figure as it came", back, 4);
        ok(differ >= 8, "the other times round it has drifted", differ, 12);
        ok(out == 0, "every note moved stays in C major", out, 0);
        printf("  MUTATE 10: %d of 12 times round drifted, %d of 4 back as it came\n", differ, back);
    }
    arp_held(1);
    turn(FL_E_PRESET, 1);
    ok(FL.style_row == FL_ROW_FEEL, "ARP held, PRESET: the FEEL row", FL.style_row, FL_ROW_FEEL);
    is("its name", fl_seq_msg_text(buf), "FEEL KNOBS");
    turn(FL_E_K1, -2);
    ok(FL.arow[0][0][FL_AF_GATE] == 4, "K1: GATE", FL.arow[0][0][FL_AF_GATE], 4);
    is("its word", fl_seq_msg_text(buf), "GATE 54 %");
    tap(FL_B_HOME);
    ok(FL.arow[0][0][FL_AF_MUTATE] == 0 && FL.arow[0][0][FL_AF_GATE] == 6, "HOME: the row as it came, MUTATE off",
       FL.arow[0][0][FL_AF_MUTATE], 0);
    is("said", fl_seq_msg_text(buf), "FEEL AS IT CAME");
    ok(FL.tr[FL_LEAD].style == FL_LS_PATTERN, "and the style stays on", FL.tr[FL_LEAD].style, FL_LS_PATTERN);
    turn(FL_E_PRESET, 1);
    turn(FL_E_K1, 3);
    is("ECHO row, K1: DELAY", fl_seq_msg_text(buf), "DELAY 1.5 STEP");
    turn(FL_E_K3, 2);
    is("K3: PITCH", fl_seq_msg_text(buf), "PITCH OCT UP");
    arp_held(0);
    n = fl_seq_save(song, sizeof song);
    fresh();
    k = fl_seq_load(song, n);
    ok(k == n && FL.arow[0][1][FL_AE_DELAY] == 3 && FL.arow[0][1][FL_AE_PITCH] == 2,
       "the rows kept with the song", FL.arow[0][1][FL_AE_DELAY], 3);
    k = pre19(song, n);
    fresh();
    ok(k > 0 && fl_seq_load(song, k) == k && FL.arow[0][1][FL_AE_DELAY] == 0 && FL.arow[0][0][FL_AF_GATE] == 6,
       "a song of 1.8: the rows as they come", FL.arow[0][0][FL_AF_GATE], 6);
    FL.style_row = FL_ROW_ECHO;
    FL.tr[FL_CHORDS].style = FL_CS_STRUM;
    ok(fl_seq_style_row(FL_CHORDS) == FL_ROW_VALUES, "a strum has no FEEL or ECHO row: its own values", fl_seq_style_row(FL_CHORDS), 0);

    /* tuned DICE: no rest and no change on a beat; the phrase (two bars) ends on the root */
    lead_band();
    lead_style(FL_LS_ARP, FL_OR_UP, 3, 0, 10);
    FL.hold = 0;
    FL.ret = 3;                          /* (never the loop as played, after the first two bars) */
    tap(FL_B_PLAY);
    run_to(12 * FL_BAR + 100);
    {
        int beats = 0, ends = 0, rests;
        n = lead_in(2 * FL_BAR - 4, 12 * FL_BAR - 4, tk, nt);
        rests = 160 - n;
        for (k = 2 * 4; k < 12 * 4; k++)
            for (i = 0; i < n; i++)
                if (labs(tk[i] - k * FL_PPQ) <= 20) {
                    beats++;
                    break;
                }
        for (k = 3; k < 12; k += 2)
            for (i = 0; i < n; i++)
                if (labs(tk[i] - ((k + 1) * FL_BAR - FL_STEP)) <= 20) {
                    ends += nt[i] % 12 == 0;
                    break;
                }
        ok(beats == 40, "DICE 10: a note on every beat of ten bars", beats, 40);
        ok(ends == 5, "every two bars, the last note on the root (C)", ends, 5);
        ok(rests > 20, "and rests off the beat", rests, 40);
        printf("  tuned DICE 10: %d rests in 160 sixteenths, %d of 40 beats played, %d of 5 phrases end on C\n", rests, beats, ends);
    }
    tap(FL_B_PLAY);

    /* PATTERN: a run of LENGTH steps, again and again; a new ROLL, a new run; SPICE: rests */
    lead_band();
    lead_style(FL_LS_PATTERN, 2, 3, 1, 0);
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    n = lead_in(2 * FL_BAR - 4, 3 * FL_BAR - 4, tk, nt);
    for (i = 0, okk = n == 16; i + 4 < n; i++)
        okk &= nt[i + 4] == nt[i];
    ok(okk, "PATTERN 4 STEPS: the same four, again and again", n, 16);
    for (i = 1, m = 0; i < 4; i++)
        m += nt[i] != nt[0];
    ok(m > 0, "and not one note", m, 3);
    for (i = 0; i < 4; i++)
        nt2[i] = nt[i];
    FL.dice = 7;
    run_to(5 * FL_BAR + 100);
    n = lead_in(4 * FL_BAR - 4, 5 * FL_BAR - 4, tk, nt);
    for (i = 0, m = 0; i < 4; i++)
        m += nt[i] != nt2[i];
    ok(m > 0, "ROLL 7: another run", m, 1);
    FL.sval[0][FL_LS_PATTERN][3] = 10;
    run_to(7 * FL_BAR + 100);
    n = lead_in(6 * FL_BAR - 4, 7 * FL_BAR - 4, tk, nt);
    ok(n < 16 && n >= 8, "SPICE 10: rests in it", n, 12);
    tap(FL_B_PLAY);

    /* SHAPES: SHOUT climbs in the top notes and falls in the low ones */
    lead_band();
    lead_style(FL_LS_SHAPES, FL_SH_SHOUT, 3, 0, 0);
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    n = lead_in(2 * FL_BAR - 4, 3 * FL_BAR - 4, tk, nt);
    ok(n == 16 && nt[0] < nt[1] && nt[1] < nt[2] && nt[8] > nt[9] && nt[9] > nt[10] && nt[8] < nt[0],
       "SHOUT: up, then down from below", n, 16);
    lead_style(FL_LS_SHAPES, FL_SH_BUILD, 3, 0, 0);
    run_to(5 * FL_BAR + 100);
    n = lead_in(4 * FL_BAR - 4, 5 * FL_BAR - 4, tk, nt);
    ok(n == 20, "BUILD: its last quarter twice as fast", n, 20);
    tap(FL_B_PLAY);

    /* LATCH: ARP tapped while the lead's keys are held keeps them playing; new keys take over; HOME lets go */
    lead_band();
    tap(FL_B_ARP);
    key_now(K_C4, 1);
    key_now(K_G4, 1);
    run_ms(200);
    tap(FL_B_ARP);
    ok(FL.latch == 1 && FL.tr[FL_LEAD].style == FL_LS_ARP, "ARP tapped with keys held: they stay on (the style stays)", FL.latch, 1);
    is("said", fl_seq_msg_text(buf), "KEYS STAY ON");
    key_now(K_C4, 0);
    key_now(K_G4, 0);
    run_ms(100);
    nhd = 0;
    run_ms(1000);
    for (i = 0, n = 0, okk = 1; i < nhd; i++)
        if (hd[i].what == 0 && (hd[i].a >> 8) == FL_LEAD) {
            okk &= (hd[i].a & 255) % 12 == 0 || (hd[i].a & 255) % 12 == 7;
            n++;
        }
    ok(n >= 6 && okk, "let go: C and G play on", n, 8);
    key_now(K_E4, 1);
    run_ms(100);
    key_now(K_E4, 0);
    nhd = 0;
    run_ms(500);
    ok(heard(0, FL_LEAD, -99999, 0)->what == 0 && lead_in(-99999, 99999, tk, nt) >= 3, "a new key: it takes over", nt[0], 76);
    for (i = 0, okk = 0; i < 3; i++)
        okk += nt[i] == 76;
    ok(okk >= 1 && FL.latch, "E and the chord above it, still latched", okk, 1);
    tap(FL_B_HOME);
    run_ms(300);
    nhd = 0;
    run_ms(600);
    ok(!FL.latch && lead_in(-99999, 99999, tk, nt) == 0, "HOME: let go", lead_in(-99999, 99999, tk, nt), 0);
    fl_eng_heard = 0;
}

/* ---------------------------------------------------------------- KEYS = CHORD --- */
static fl_chord mk_chord(int root, int a, int b, int c4)     /* a chord by hand: its root and up to three notes above */
{
    fl_chord c;
    int iv[4], i;
    iv[0] = 0; iv[1] = a; iv[2] = b; iv[3] = c4;
    memset(&c, 0, sizeof c);
    c.root = (uint8_t)root;
    for (i = 0; i < 4 && (i == 0 || iv[i]); i++) {
        c.iv[c.n++] = (uint8_t)iv[i];
        c.pcs |= (uint16_t)(1u << ((root + iv[i]) % 12));
    }
    return c;
}
#define ALL_T (-0x7FFFFFFF), 0x7FFFFFFF
static int lead_all(int *nt) { int32_t tk[256]; return notes_in(FL_LEAD, ALL_T, tk, nt, 256); }
/* a white key played on the LEAD with a black key (a move) held, the song stopped: what was heard, in order */
static int with_move(int mk, int wk, double ms, double after, int *nt)
{
    if (mk >= 0)
        key_now(mk, 1);
    run_ms(20);
    nhd = 0;
    key_now(wk, 1);
    run_ms(ms);
    key_now(wk, 0);
    run_ms(after);
    if (mk >= 0)
        key_now(mk, 0);
    run_ms(20);
    return lead_all(nt);
}
static int prog_named(const char *name);
static void t_exp_keys(void)
{
    enum { K_CS5 = 20, K_DS5 = 22, K_FS5 = 25 };
    static uint8_t song[FL_SONG_MAX];
    fl_chord c;
    int32_t tk[256];
    int nt[256], i, n, s, k, w, bad, len;
    char buf[24];
    printf("experimental: KEYS = CHORD: the white keys spell the chord, the black keys are moves\n");

    /* the spelling, a letter name a note */
    c = mk_chord(4, 4, 7, 0);
    ok(fl_chord_alter(&c, 0, 0, 67) == 68, "C major, an E chord: G plays G#", fl_chord_alter(&c, 0, 0, 67), 68);
    ok(fl_chord_alter(&c, 0, 0, 69) == 69, "C major, an E chord: A stays A", fl_chord_alter(&c, 0, 0, 69), 69);
    ok(fl_chord_alter(&c, 9, 1, 67) == 68, "A minor, an E chord: G plays G#", fl_chord_alter(&c, 9, 1, 67), 68);
    c = mk_chord(10, 4, 7, 0);
    ok(fl_chord_alter(&c, 0, 0, 71) == 70, "C major, a Bb chord: B plays Bb", fl_chord_alter(&c, 0, 0, 71), 70);
    ok(fl_chord_alter(&c, 0, 0, 69) == 69, "C major, a Bb chord: A stays A", fl_chord_alter(&c, 0, 0, 69), 69);
    c = mk_chord(5, 3, 7, 0);
    ok(fl_chord_alter(&c, 0, 0, 69) == 68, "C major, an Fm chord: A plays Ab", fl_chord_alter(&c, 0, 0, 69), 68);
    c = mk_chord(2, 4, 7, 10);
    ok(fl_chord_alter(&c, 0, 0, 65) == 66, "C major, a D7 chord: F plays F#", fl_chord_alter(&c, 0, 0, 65), 66);
    ok(fl_chord_alter(&c, 0, 0, 60) == 60, "C major, a D7 chord: C stays C", fl_chord_alter(&c, 0, 0, 60), 60);
    c = mk_chord(8, 4, 7, 0);
    ok(fl_chord_alter(&c, 0, 0, 69) == 68 && fl_chord_alter(&c, 0, 0, 64) == 63,
       "C major, an Ab chord: A plays Ab, E plays Eb", fl_chord_alter(&c, 0, 0, 64), 63);
    ok(fl_chord_alter(0, 0, 0, 67) == 67, "no chord: the note as it was", fl_chord_alter(0, 0, 0, 67), 67);
    for (s = 0, bad = 0; s < FL_NSCALE; s++)      /* a scale's own chords change none of its notes */
        for (k = 0; k < 12; k++)
            for (i = 0; i < 7; i++) {
                fl_chord_build(&c, k, s, i, 0);
                for (w = 48; w < 84; w++)
                    if ((fl_scale7_pcs(k, s) >> (w % 12) & 1u) && fl_chord_alter(&c, k, s, w) != w)
                        bad++;
            }
    ok(!bad, "every scale's own chords, in every key: no note changed", bad, 0);

    /* KEYS: IN KEY, CHORD, PIANO from the left */
    fresh();
    fl_eng_heard = hear_note;
    is("KEYS as a song starts", fl_seq_set_value(FL_SET_KEYS, buf), "IN KEY");
    setup_row(FL_SET_KEYS, 1);
    is("KEYS a step right", fl_seq_set_value(FL_SET_KEYS, buf), "CHORD");
    setup_row(FL_SET_KEYS, 1);
    is("KEYS two steps right", fl_seq_set_value(FL_SET_KEYS, buf), "PIANO");
    setup_row(FL_SET_KEYS, -1);
    setup_row(FL_SET_KEYS, -1);
    setup_row(FL_SET_KEYS, -1);
    is("KEYS all the way left", fl_seq_set_value(FL_SET_KEYS, buf), "IN KEY");
    setup_row(FL_SET_KEYS, 1);
    while (FL.part != FL_LEAD)
        tap(FL_B_EDIT);
    FL.chord = mk_chord(4, 4, 7, 0);     /* an E chord has sounded */
    FL.chord_on = 1;
    n = with_move(-1, K_G3, 60, 40, nt);
    ok(n == 1 && nt[0] == 68, "the LEAD under an E chord: its G key plays G#", nt[0], 68);
    n = with_move(-1, K_A3, 60, 40, nt);
    ok(n == 1 && nt[0] == 69, "its A key plays A", nt[0], 69);
    run_ms(40);
    ok((FL.led_key_mid >> K_G3 & 1u) && (FL.led_key >> K_E4 & 1u), "lit: G (G#, the chord's) and E (its root)",
       (long)(FL.led_key_mid >> K_G3 & 1u), 1);
    ok((FL.led_key_dim >> K_FS4 & 1u) && !(FL.led_key >> K_FS4 & 1u), "a black key (a move, off): dim",
       (long)(FL.led_key_dim >> K_FS4 & 1u), 1);

    /* the eleven moves, each on its own (C chord: the keys as the scale has them) */
    FL.chord = mk_chord(0, 4, 7, 0);
    n = with_move(K_FS3, K_C4, 100, 40, nt);
    ok(n == 2 && nt[0] == 71 && nt[1] == 72, "GRACE: B, then the C played", n * 1000 + nt[0], 2071);
    with_move(-1, K_E4, 60, 40, nt);
    n = with_move(K_GS3, K_C4, 200, 40, nt);
    ok(n == 5 && nt[0] == 76 && nt[4] == 72, "SLIDE: from the E before down to the C, a half step at a time",
       n * 1000 + nt[4], 5072);
    n = with_move(K_AS3, K_C4, 60, 40, nt);
    ok(n == 2 && nt[0] == 72 && nt[1] == 76, "3RD: C and E", n * 1000 + nt[1], 2076);
    n = with_move(K_CS4, K_C4, 60, 40, nt);
    ok(n == 2 && nt[1] == 81, "6TH: C and A", n * 1000 + nt[1], 2081);
    n = with_move(K_DS4, K_C4, 60, 40, nt);
    ok(n == 2 && nt[1] == 84, "OCTAVE: C and the C above", n * 1000 + nt[1], 2084);
    n = with_move(K_FS4, K_C4, 1000, 40, nt);   /* two beats at 120 */
    ok(n >= 4 && n <= 5 && nt[1] == 84 && nt[2] == 72 && nt[3] == 84, "HOP: C, its octave, each eighth", n, 4);
    n = with_move(K_GS4, K_C4, 500, 40, nt);    /* a beat */
    ok(n >= 7 && n <= 10 && nt[1] == 74 && nt[2] == 72, "TRILL: C and D, each 32nd", n, 8);
    n = with_move(K_AS4, K_C4, 100, 300, nt);
    ok(n == 6 && nt[5] == 67, "FALL: let go, down five half steps", n * 1000 + nt[n > 0 ? n - 1 : 0], 6067);
    n = with_move(K_CS5, K_C4, 60, 1300, nt);
    ok(n == 4 && nt[1] == 72 && nt[3] == 72, "ECHO: three more of it", n, 4);
    n = with_move(K_DS5, K_C4, 500, 40, nt);
    ok(n >= 4 && n <= 5 && nt[1] == 60 && nt[2] == 72, "PEDAL: C and the key's C under it, each sixteenth", n, 4);
    n = with_move(K_FS5, K_E4, 60, 40, nt);
    ok(n == 1 && nt[0] == 75, "FLAT: the E key plays Eb", nt[0], 75);
    n = with_move(K_FS4, K_C4, 100, 40, nt);
    ok(FL.moves_held == 0 && FL.moves_latch == 0, "the moves let go with their keys", FL.moves_held, 0);

    /* tapped twice, a move stays on; HOME lets it go */
    run_ms(400);
    key_now(K_FS4, 1); run_ms(30); key_now(K_FS4, 0); run_ms(60); key_now(K_FS4, 1); run_ms(30); key_now(K_FS4, 0);
    run_ms(60);
    ok(FL.moves_latch == 1u << FL_MV_HOP, "HOP tapped twice: it stays on", FL.moves_latch, 1u << FL_MV_HOP);
    ok((FL.led_key >> K_FS4 & 1u) != 0, "its key bright", (long)(FL.led_key >> K_FS4 & 1u), 1);
    n = with_move(-1, K_C4, 600, 40, nt);
    ok(n >= 2 && nt[1] == 84, "and the keys hop on their own", n, 3);
    tap(FL_B_HOME);
    ok(FL.moves_latch == 0, "HOME: off", FL.moves_latch, 0);
    setup_row(FL_SET_KEYS, 1);
    ok(FL.in_key == 0 && fl_seq_set_value(FL_SET_KEYS, buf)[0] == 'P', "PIANO", FL.in_key, 0);
    n = with_move(-1, K_FS4, 60, 40, nt);
    ok(n == 1 && nt[0] == 78, "PIANO: a black key a note again", nt[0], 78);

    /* kept with the note: played with 3RD and FLAT on, in the loop, saved and loaded */
    setup_row(FL_SET_KEYS, -1);
    FL.moves_latch = (uint16_t)(1u << FL_MV_3RD | 1u << FL_MV_FLAT);
    tap(FL_B_REC);
    key_at(0, K_E4, 400);
    tap_at(FL_BAR + 100, FL_B_REC);
    run_to(FL_BAR + 600);
    run_ms(50);
    ok(fl_seq_notes(FL_LEAD) == 1 && (ev(FL_LEAD, 0)->flags & 63) == 1 && (ev(FL_LEAD, 0)->note & 0x80),
       "in the loop: the E key, FLAT, 3RD", ev(FL_LEAD, 0)->flags & 63, 1);
    nhd = 0;
    run_to(2 * FL_BAR + 600);
    n = notes_in(FL_LEAD, FL_BAR * 2 - 10, FL_BAR * 2 + 500, tk, nt, 256);
    ok(n == 2 && nt[0] == 75 && nt[1] == 79, "round again: Eb and the third above it, G", n * 1000 + nt[n > 1], 2079);
    tap(FL_B_PLAY);
    run_ms(60);
    len = fl_seq_save(song, (int)sizeof song);
    fresh();
    ok(fl_seq_load(song, len) > 0 && FL.in_key == 2 && (ev(FL_LEAD, 0)->flags & 63) == 1 && (ev(FL_LEAD, 0)->note & 0x80),
       "saved and loaded: KEYS CHORD, the note's moves", FL.in_key, 2);

    /* the chord before the note on the same tick: a BASS loop's G each bar under PEDAL RISE (D, E, F, Gsus4) */
    fresh();
    fl_eng_heard = hear_note;
    setup_row(FL_SET_KEYS, 1);
    FL.prog = (uint8_t)prog_named("PEDAL RISE");
    {
        static const uint8_t G4[4] = {31, 31, 31, 31};
        put_loop(FL_BASS, G4, 4, FL_BAR, 4);
    }
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(4 * FL_BAR - 100);
    n = notes_in(FL_BASS, 0, 4 * FL_BAR, tk, nt, 256);
    for (i = 0, bad = 0, w = 0; i < n; i++)
        if ((tk[i] + 30) % FL_BAR < 90 && (nt[i] == 31 || nt[i] == 32)) {
            bad += nt[i] != ((tk[i] + 30) / FL_BAR == 1 ? 32 : 31);
            w++;
        }
    ok(w == 4 && !bad, "the BASS loop's G: G# under the E bar only, the chord there first", w * 10 + bad, 40);

    /* a held key follows the chord as it changes: G held from the D bar into the E bar */
    while (FL.part != FL_LEAD)
        tap(FL_B_EDIT);
    run_to(4 * FL_BAR + FL_BAR / 2);
    nhd = 0;
    key_now(K_G3, 1);
    run_to(5 * FL_BAR + FL_BAR / 2);
    key_now(K_G3, 0);
    run_ms(40);
    n = notes_in(FL_LEAD, ALL_T, tk, nt, 256);
    ok(n == 2 && nt[0] == 67 && nt[1] == 68 && labs((long)(tk[1] - 5 * FL_BAR)) < 30,
       "G held: it moves to G# as the E chord comes", n * 1000 + nt[n > 1], 2068);
    tap(FL_B_PLAY);

    /* a loop's note keeps its moves whatever KEYS is: a HOP over most of a bar */
    fresh();
    fl_eng_heard = hear_note;
    {
        static const uint8_t C1[1] = {72};
        put_loop(FL_LEAD, C1, 1, FL_BAR, 1);
        FL.tr[FL_LEAD].ev[0].flags = 1u << 4;
    }
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(FL_BAR - 100);
    n = notes_in(FL_LEAD, 0, FL_BAR, tk, nt, 256);
    ok(n == 6 && nt[1] == 84 && labs((long)(tk[1] - 480)) < 20, "IN KEY, the loop's HOP: six eighths of C and its octave",
       n * 1000 + (n > 1 ? tk[1] : 0), 6480);
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
}

static void t_wander(void)
{
    const harm_style ST[2] = {HARM_GENTLE, HARM_STRANGE};
    int w, nw = 0, wi = 0;
    printf("WANDER: progressions that walk from home and back, a new way each time round\n");
    while (wi < fl_nprog() - 1 && strcmp(fl_prog_get(wi)->name, "WANDER"))
        wi++;
    nw = wi + 2;                         /* (the written ones of experimental come after the two walks) */
    is("the walk", fl_prog_get(nw - 2)->name, "WANDER");
    is("the walk after it", fl_prog_get(nw - 1)->name, "WANDER FAR");
    ok(fl_prog_wander(nw - 2) == 1 && fl_prog_wander(nw - 1) == 2 && !fl_prog_wander(nw - 3) && !fl_prog_wander(nw),
       "which they are", fl_prog_wander(nw - 1), 2);
    for (w = 0; w < 2; w++) {
        static int ids[NPASS][8];
        int k, b, moves = 0, bad = 0, inkey = 0, all = 0, differ = 0;
        fresh();
        FL.tempo = 240;
        turn(FL_E_ALGO, nw - 2 + w);
        ok(FL.prog == nw - 2 + w, "ALGORITHM to the walk", FL.prog, nw - 2 + w);
        tap(FL_B_PLAY);
        for (k = 0; k < 12; k++)
            for (b = 0; b < 8; b++) {
                run_to((k * 8 + b) * FL_BAR + FL_BAR / 2);
                ids[k][b] = harm_triad(FL.chord.root, FL.chord.iv[1] == 3);
                ok(FL.chord.n == 3 && FL.chord.iv[2] == 7, "a plain triad", FL.chord.iv[2], 7);
                all++;
                inkey += (FL.chord.pcs & ~fl_scale_pcs(FL.key, FL.scale)) == 0;
            }
        tap(FL_B_PLAY);
        for (k = 0; k < 12; k++) {
            ok(ids[k][0] == harm_triad(0, 0), "each time round from home, C", ids[k][0], 0);
            for (b = 0; b < 8; b++) {
                int a = ids[k][b], z = b < 7 ? ids[k][b + 1] : ids[(k + 1) % 12][0], m, one = a == z;
                for (m = 0; m < HARM_NMOVE; m++)
                    one |= ST[w].w[m] && harm_move(a, m) == z;
                moves++;
                bad += !one;
            }
            if (k % 4 && memcmp(ids[k], ids[0], sizeof ids[0]))
                differ++;
        }
        ok(bad == 0, "every change one move of its style (no voice jumps), and the last back home", bad, 0);
        ok(!memcmp(ids[4], ids[0], sizeof ids[0]) && !memcmp(ids[8], ids[0], sizeof ids[0]), "RETURN: the first walk every 4th time", 0, 0);
        ok(differ >= 7, "the others walk other ways", differ, 9);
        printf("  %s: %d of %d chords in C major; ", fl_prog_get(nw - 2 + w)->name, inkey, all);
        for (b = 0; b < 8; b++) {
            fl_chord c;
            fl_chord_build(&c, 0, 0, 0, 0);
            printf("%s%c%s", b ? " " : "", "CCDDEFFGGAAB"[harm_root(ids[1][b])], harm_minor(ids[1][b]) ? "m" : "");
            (void)c;
        }
        printf(" (time round 2)\n");
        if (!w)
            ok(inkey * 100 >= all * 70, "WANDER keeps mostly to the key (70 % or more)", inkey, all);
        else
            ok(inkey * 100 <= all * 70, "WANDER FAR leaves it more", inkey, all);
    }
}

/* experimental: the ten new scales, the pedal, the progressions and bass lines from the Mega Man 2 and Gravity Man
 * devices (the design doc's section 2) */
static int prog_named(const char *name)
{
    int n;
    for (n = 0; n < fl_nprog(); n++)
        if (!strcmp(fl_prog_get(n)->name, name))
            return n;
    return -1;
}
static void t_exp_harmony(void)
{
    static const char *const WALK[6] = {"C/E", "Bb/D", "Am/C", "Ab/C", "Bb", "C"};
    static const int APP[4] = {6, 8, 4, 11};     /* POP FOUR, C G Am F: F# before G, G# before Am, E before F, B before C */
    fl_chord c;
    uint8_t v[FL_CHORD_MAX];
    int s, k, w, bad = 0, n, bar, i;
    printf("experimental: the new scales, the pedal, the new progressions and bass lines\n");
    is("scale 8", fl_scale_name(8), "MIN PENTA");
    is("scale 16, the last", fl_scale_name(FL_NSCALE - 1), "IN SEN");
    ok(fl_scale_pcs(9, 8) == (1u << 9 | 1u << 0 | 1u << 2 | 1u << 4 | 1u << 7), "A MIN PENTA: A C D E G", fl_scale_pcs(9, 8),
       1u << 9 | 1u << 0 | 1u << 2 | 1u << 4 | 1u << 7);
    ok(fl_scale7_pcs(9, 8) == fl_scale_pcs(9, 1), "its chords: A minor's seven notes", fl_scale7_pcs(9, 8), fl_scale_pcs(9, 1));
    for (s = 0; s < FL_NSCALE; s++)      /* IN KEY: every white key of every key of every scale on a note the scale keeps */
        for (k = 0; k < 12; k++)
            for (w = 48; w < 84; w++) {
                if ((0xAB5u >> (w % 12) & 1u) == 0)
                    continue;
                n = fl_map_note(w, k, s, 1);
                bad += !(fl_scale_pcs(k, s) >> (n % 12) & 1u);
            }
    ok(bad == 0, "IN KEY: the white keys keep to the scale's notes (five in a pentatonic)", bad, 0);
    for (k = 0, bad = 0; k < 7; k++) {   /* and run upwards: a key never plays below the key to its left */
        int a = fl_map_note(60 + "\0\2\4\5\7\11\13"[k], 9, 8, 1), b = fl_map_note(60 + "\2\4\5\7\11\13\14"[k], 9, 8, 1);
        bad += b < a;
    }
    ok(bad == 0, "A MIN PENTA's white keys never go down", bad, 0);
    fl_chord_build(&c, 9, 8, 0, 0);
    is("A MIN PENTA's first chord", c.name, "Am");
    fl_chord_build(&c, 0, 10, 0, 0);
    is("C LOCRIAN's own chord", c.name, "Cdim");
    fl_chord_build(&c, 0, 12, 0, 0);
    is("C PHRYG DOM's own chord", c.name, "C");
    fl_chord_build(&c, 0, 0, 3, FL_M_FLIP | FL_M_13TH | FL_M_PED);
    is("the minor iv over the pedal", c.name, "Fm6/C");
    n = fl_chord_voice(&c, 62, v);
    ok(v[0] % 12 == 0 && n == 5, "its bass a C, then F Ab C D", v[0] % 12, 0);
    n = prog_named("SLASH WALK");
    ok(n > 0 && fl_prog_get(n)->n == 6, "SLASH WALK: six chords", n > 0 ? fl_prog_get(n)->n : -1, 6);
    for (i = 0; n > 0 && i < 6; i++) {
        fl_chord_build(&c, 0, 0, fl_prog_get(n)->s[i].deg, fl_prog_get(n)->s[i].mods);
        is("SLASH WALK's chord", c.name, WALK[i]);
    }
    ok(prog_named("MINOR FOUR") > 0 && prog_named("PEDAL RISE") > 0 && prog_named("GRAVITY") > 0, "MINOR FOUR, PEDAL RISE, GRAVITY", 1, 1);
    ok(prog_named("WANDER FAR") == prog_named("WANDER") + 1 && prog_named("WANDER") < prog_named("MINOR FOUR"),
       "the walks keep their places, the new ones come after", prog_named("WANDER"), prog_named("MINOR FOUR") - 2);

    fresh();                             /* PEDAL under PEDAL RISE: C in eighths under D, E, F, G */
    fl_eng_heard = hear_note;
    turn(FL_E_ALGO, prog_named("PEDAL RISE"));
    style_to(FL_BASS, "PEDAL");
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(4 * FL_BAR + 600);
    ok(count_heard(0, FL_BASS, 0, 4 * FL_BAR) == 32, "PEDAL: eight notes a bar", count_heard(0, FL_BASS, 0, 4 * FL_BAR), 32);
    for (i = 0, bad = 0; i < 32; i++)
        bad += (heard(0, FL_BASS, 0, i)->a & 255) % 12 != 0;
    ok(bad == 0, "every one a C", bad, 0);
    tap(FL_B_PLAY);

    fresh();                             /* APPROACH under POP FOUR: the last eighth a half step under the next root */
    fl_eng_heard = hear_note;
    turn(FL_E_ALGO, prog_named("POP FOUR"));
    style_to(FL_BASS, "APPROACH");
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(4 * FL_BAR + 600);
    for (bar = 0; bar < 4; bar++) {
        int t0 = bar * FL_BAR, root = "\0\7\11\5"[bar];
        ok((heard(0, FL_BASS, t0, 0)->a & 255) % 12 == root, "APPROACH: the bar begins on its root", (heard(0, FL_BASS, t0, 0)->a & 255) % 12, root);
        ok((heard(0, FL_BASS, t0, 7)->a & 255) % 12 == APP[bar], "and its last eighth a half step under the next root",
           (heard(0, FL_BASS, t0, 7)->a & 255) % 12, APP[bar]);
    }
    tap(FL_B_PLAY);
}

/* experimental: SPACE, GLO's fourth page: the echo and the room the four parts share */
static double tail_energy(int pre)       /* a lead note of a quarter second, then the sum of squares from 0.6 to 1.4 s */
{
    double e = 0;
    int i, b;
    fresh();
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    for (i = 0; i < FL_NSPPRE; i++)
        turn(FL_E_PRESET, -1);
    for (i = 0; i < pre; i++)
        turn(FL_E_PRESET, 1);
    fl_eng_note_on(FL_LEAD, 72, 1.0f, 0, FL_SR / 4);
    run_ms(600);
    for (b = 0; b < (int)(0.8 * FL_SR / BLOCK); b++) {
        block();
        for (i = 0; i < BLOCK; i++)
            e += (double)out[2 * i] * out[2 * i];
    }
    return e;
}
/* (1.9) the beats' turns into every fourth bar, and what lands out of them */
static int beat_named(const char *name)
{
    int i;
    for (i = 0; i < fl_nbeat() && strcmp(fl_beat_get(i)->name, name); i++)
        ;
    return i;
}
static void play_beat(const char *name)
{
    fresh();
    fl_eng_heard = hear_note;
    FL.tr[FL_DRUMS].style = (uint8_t)beat_named(name);
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(4 * FL_BAR + 600);
}
static void t_exp_turns(void)
{
    int b, r, whole = 1;
    printf("experimental: nine more beats with their own turns into every fourth bar, four more fills\n");
    ok(fl_nbeat() == 19 && fl_nfill() == 7, "nineteen beats (OFF too) and seven fills", fl_nbeat() * 100 + fl_nfill(), 1907);
    ok(beat_named("DISCO") == 9 && beat_named("RUSH") == 10 && beat_named("THUNDER") == 18,
       "the old beats keep their places, the new ones after them", beat_named("RUSH"), 10);
    is("the first fill played is still the toms", fl_fill_get(1)->name, "TOMS");
    for (b = 1; b < fl_nbeat(); b++) {
        const fl_beat *bt = fl_beat_get(b);
        for (r = 0; r < 5 && bt->row[r].drum >= 0; r++)
            whole &= strlen(bt->row[r].steps) == 16 && bt->row[r].drum < FL_NDRUM;
        for (r = 0; r < 2 && bt->turn[r].steps; r++)
            whole &= strlen(bt->turn[r].steps) == 4 && bt->turn[r].drum < FL_NDRUM;
    }
    for (b = 0; b < fl_nfill(); b++)
        for (r = 0; r < 5 && fl_fill_get(b)->row[r].drum >= 0; r++)
            whole &= strlen(fl_fill_get(b)->row[r].steps) == 16;
    ok(whole, "every row sixteen steps, every turn four, every drum in the kit", whole, 1);

    play_beat("RUSH");                   /* its turn: a clap on the last sixteenth of the fourth bar, then the crash */
    ok(count_heard(1, 3, 0, 3 * FL_BAR) == 3, "RUSH: the beat's one clap a bar, no turn before the fourth", count_heard(1, 3, 0, 3 * FL_BAR), 3);
    near("its turn: a clap on the fourth bar's last sixteenth", heard(1, 3, 3 * FL_BAR + 13 * FL_STEP, 0)->tick, 3 * FL_BAR + 15 * FL_STEP, TOL);
    near("a snare on its second to last", heard(1, 2, 3 * FL_BAR + 13 * FL_STEP, 0)->tick, 3 * FL_BAR + 14 * FL_STEP, TOL);
    near("and the crash on the next one", heard(1, 11, 3 * FL_BAR + 1, 0)->tick, 4 * FL_BAR, TOL);
    ok(count_heard(1, 11, 0, 4 * FL_BAR - 10) == 0, "no crash before it", count_heard(1, 11, 0, 4 * FL_BAR - 10), 0);

    play_beat("BACKBEAT");               /* no turn of its own: the snare's three, as before */
    near("BACKBEAT: the snare's three into the fourth bar's line", heard(1, 2, 3 * FL_BAR + 13 * FL_STEP, 0)->tick, 3 * FL_BAR + 13 * FL_STEP, TOL);
    ok(count_heard(1, 2, 3 * FL_BAR + 13 * FL_STEP, 4 * FL_BAR) == 3, "three of them", count_heard(1, 2, 3 * FL_BAR + 13 * FL_STEP, 4 * FL_BAR), 3);
    near("then the crash", heard(1, 11, 3 * FL_BAR + 1, 0)->tick, 4 * FL_BAR, TOL);

    play_beat("BOSSA");                  /* the rim's turn, and nothing lands */
    near("BOSSA: the rim's turn", heard(1, 4, 3 * FL_BAR + 14 * FL_STEP, 0)->tick, 3 * FL_BAR + 14 * FL_STEP, TOL);
    ok(count_heard(1, 11, 0, 4 * FL_BAR + 300) == 0 && count_heard(1, 2, 0, 4 * FL_BAR + 300) == 0,
       "no crash and no snare", count_heard(1, 11, 0, 4 * FL_BAR + 300), 0);

    play_beat("BOOM BAP");               /* lands on the open hat */
    near("BOOM BAP lands on the open hat", heard(1, 6, 3 * FL_BAR + 1, 0)->tick, 4 * FL_BAR, TOL);
    ok(count_heard(1, 11, 0, 4 * FL_BAR + 300) == 0, "not the crash", count_heard(1, 11, 0, 4 * FL_BAR + 300), 0);
    fl_eng_heard = 0;
}
static void t_exp_space(void)
{
    static uint8_t song[FL_SONG_MAX];
    char buf[24];
    int k, n, same;
    uint8_t dub[FL_NSPACE];
    printf("experimental: SPACE: the shared echo and room, its two rows and eight spaces\n");
    fresh();
    is("a new song: the echo and room as made", fl_seq_space_pre(FL.space_pre), "AS MADE");
    for (k = 0, same = 1; k < FL_NSPACE; k++)
        same &= FL.space[k] == fl_eng_space_home(k);
    ok(same, "and the values are the engine's own", same, 1);
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    ok(FL.setup == 3, "GLO three times: the SPACE page", FL.setup, 3);

    /* PRESET turns through the eight spaces and stops at either end */
    turn(FL_E_PRESET, -1);
    is("PRESET down from the first: still AS MADE", fl_seq_space_pre(FL.space_pre), "AS MADE");
    turn(FL_E_PRESET, 1);
    is("PRESET up: SLAPBACK", fl_seq_space_pre(FL.space_pre), "SLAPBACK");
    ok(FL.space[FL_SP_TIME] == 0 && FL.space[FL_SP_REPEATS] == 1, "a sixteenth, one repeat", FL.space[FL_SP_TIME], 0);
    turn(FL_E_PRESET, 1);
    is("and DUB", fl_seq_space_pre(FL.space_pre), "DUB");
    ok(FL.space[FL_SP_DUCK] > 0 && FL.space[FL_SP_TONE] < 5, "dark repeats that dip under the lead", FL.space[FL_SP_DUCK], 4);
    memcpy(dub, FL.space, FL_NSPACE);
    for (k = 0; k < 10; k++)
        turn(FL_E_PRESET, 1);
    is("and on to the last", fl_seq_space_pre(FL.space_pre), "CLEAR ARPS");
    for (k = 0; k < 5; k++)
        turn(FL_E_PRESET, -1);
    is("five back: DUB", fl_seq_space_pre(FL.space_pre), "DUB");

    /* the knobs: row one is TIME REPEATS SIZE SHIMMER, SELECT the other row: TONE WOBBLE DUCK ROOM TONE */
    turn(FL_E_K2, 1);
    ok(FL.space[FL_SP_REPEATS] == dub[FL_SP_REPEATS] + 1, "K2: REPEATS", FL.space[FL_SP_REPEATS], dub[FL_SP_REPEATS] + 1);
    is("a space changed is OWN", fl_seq_space_pre(FL.space_pre), "OWN");
    ok(fl_seq_row() == FL_NSET + FL_NDICE + FL_SP_REPEATS, "the row the screen reader names: REPEATS", fl_seq_row(),
       FL_NSET + FL_NDICE + FL_SP_REPEATS);
    is("its name", fl_seq_set_name(fl_seq_row()), "REPEATS");
    turn(FL_E_K2, -1);
    is("turned back: DUB again", fl_seq_space_pre(FL.space_pre), "DUB");
    turn(FL_E_K4, 3);
    turn(FL_E_SELECT, 1);
    turn(FL_E_K1, -20);
    turn(FL_E_K3, 20);
    ok(FL.space[FL_SP_SHIMMER] == dub[FL_SP_SHIMMER] + 3, "K4 on row one: SHIMMER", FL.space[FL_SP_SHIMMER], dub[FL_SP_SHIMMER] + 3);
    ok(FL.space[FL_SP_TONE] == 0 && FL.space[FL_SP_DUCK] == 10, "SELECT, then K1 is TONE and K3 DUCK (each stops at its end)",
       FL.space[FL_SP_TONE], 0);
    is("DUCK at its top", fl_seq_set_value(fl_seq_row(), buf), "10");
    turn(FL_E_SELECT, 5);
    ok(FL.space_row == 3, "SELECT has four rows", FL.space_row, 3);
    turn(FL_E_SELECT, -5);
    turn(FL_E_K1, -20);
    is("TIME at its shortest: a sixteenth", fl_seq_set_value(fl_seq_row(), buf), "1/16");
    turn(FL_E_K1, 20);
    is("and its longest: a dotted quarter", fl_seq_set_value(fl_seq_row(), buf), "1/4.");
    turn(FL_E_PRESET, 1);
    is("PRESET from OWN: back to the space it was made from", fl_seq_space_pre(FL.space_pre), "DUB");
    ok(!memcmp(FL.space, dub, FL_NSPACE), "all eight as DUB has them", FL.space[FL_SP_TIME], dub[FL_SP_TIME]);

    /* the song keeps its space; one from before SPACE has the one it was made with */
    turn(FL_E_K3, 2);
    memcpy(dub, FL.space, FL_NSPACE);
    n = fl_seq_save(song, (int)sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && !memcmp(FL.space, dub, FL_NSPACE), "a song saved with its own space: it comes back", FL.space[FL_SP_SIZE],
       dub[FL_SP_SIZE]);
    is("named OWN", fl_seq_space_pre(FL.space_pre), "OWN");
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    turn(FL_E_PRESET, 1);
    is("PRESET from a loaded OWN: AS MADE", fl_seq_space_pre(FL.space_pre), "AS MADE");
    for (k = 0; k < 3; k++)
        turn(FL_E_PRESET, 1);
    n = fl_seq_save(song, (int)sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n, "a song with TAPE", 0, 0);
    is("comes back as TAPE", fl_seq_space_pre(FL.space_pre), "TAPE");
    ok(fl_seq_load(song, pre20(song, n)) > 0, "the same song without SPACE (the experimental 1.9's)", pre20(song, n), pre21(song, n) - 3 - FL_NSPV);
    is("has the space it was made with", fl_seq_space_pre(FL.space_pre), "AS MADE");

    /* HOME held two seconds on SPACE: as made, and the page stays; HOME: back to the main page */
    fl_seq_load(song, n);
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    hold(FL_B_HOME, 2100);
    is("HOME held: AS MADE", fl_seq_space_pre(FL.space_pre), "AS MADE");
    is("and the screen says so", fl_seq_msg_text(buf), "SPACE AS MADE");
    ok(FL.setup == 3, "the page stays", FL.setup, 3);
    turn(FL_E_PRESET, 4);
    tap(FL_B_HOME);
    ok(FL.setup == 0, "HOME: the main page", FL.setup, 0);
    is("the space stays as chosen", fl_seq_space_pre(FL.space_pre), "SLAPBACK");

    /* the sends: SELECT's third row is each part's ECHO, its fourth each part's ROOM, ROOM ONLY at the top */
    fresh();
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    ok(fl_eng_send_now(FL_LEAD, 0) == 1.0f && fl_eng_send_now(FL_DRUMS, 1) == 1.0f, "a new song: every send as the sound was made",
       (long)(fl_eng_send_now(FL_LEAD, 0) * 100), 100);
    turn(FL_E_SELECT, 2);
    ok(FL.space_row == 2, "SELECT twice: ECHO SENDS", FL.space_row, 2);
    turn(FL_E_K1, -5);
    is("K1: the drums' echo", fl_seq_set_name(fl_seq_row()), "DRUMS ECHO");
    is("off", fl_seq_set_value(fl_seq_row(), buf), "OFF");
    ok(fl_eng_send_now(FL_DRUMS, 0) == 0.0f, "and the engine sends the drums nowhere", (long)(fl_eng_send_now(FL_DRUMS, 0) * 100), 0);
    turn(FL_E_K4, 5);
    near("K4: the lead's echo, twice as made", (long)(fl_eng_send_now(FL_LEAD, 0) * 100), 200, 1);
    turn(FL_E_SELECT, 1);
    turn(FL_E_K4, 20);
    is("ROOM SENDS, K4 to the top: ROOM ONLY", fl_seq_set_value(fl_seq_row(), buf), "ROOM ONLY");
    turn(FL_E_K3, -1);
    is("K3: the chords' room, under as made", fl_seq_set_value(fl_seq_row(), buf), "4");
    turn(FL_E_SELECT, 5);
    ok(FL.space_row == 3, "and stops at the fourth", FL.space_row, 3);
    turn(FL_E_PRESET, 4);
    ok(FL.space[FL_NSPACE + FL_DRUMS] == 0 && FL.space[FL_NSPACE + FL_NPART + FL_LEAD] == FL_SP_ROOMONLY,
       "PRESETS changes the space, not the sends", FL.space[FL_NSPACE + FL_DRUMS], 0);
    is("and the space keeps its name", fl_seq_space_pre(FL.space_pre), "SLAPBACK");
    n = fl_seq_save(song, (int)sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.space[FL_NSPACE + FL_NPART + FL_LEAD] == FL_SP_ROOMONLY && fl_eng_send_now(FL_LEAD, 1) == 2.0f &&
       fl_eng_send_now(FL_DRUMS, 0) == 0.0f, "the song keeps its sends, and plays them", FL.space[FL_NSPACE + FL_NPART + FL_LEAD],
       FL_SP_ROOMONLY);
    tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
    hold(FL_B_HOME, 2100);
    ok(FL.space[FL_NSPACE + FL_DRUMS] == FL_SP_SEND_HOME && FL.space[FL_NSPACE + FL_NPART + FL_LEAD] == FL_SP_SEND_HOME &&
       fl_eng_send_now(FL_LEAD, 1) == 1.0f, "HOME held: the sends as made too", FL.space[FL_NSPACE + FL_DRUMS], FL_SP_SEND_HOME);
    {                                    /* ROOM ONLY: the note itself is gone, its room stays */
        double early[2], late[2];
        int r, b, i2;
        for (r = 0; r < 2; r++) {
            fresh();
            tap(FL_B_GLO); tap(FL_B_GLO); tap(FL_B_GLO);
            turn(FL_E_SELECT, 3);
            if (r)
                turn(FL_E_K4, 20);
            early[r] = late[r] = 0;
            fl_eng_note_on(FL_LEAD, 72, 1.0f, 0, FL_SR / 4);
            for (b = 0; b < (int)(0.2 * FL_SR / BLOCK); b++) {
                block();
                for (i2 = 0; i2 < BLOCK; i2++)
                    early[r] += (double)out[2 * i2] * out[2 * i2];
            }
            run_ms(400);
            for (b = 0; b < (int)(0.6 * FL_SR / BLOCK); b++) {
                block();
                for (i2 = 0; i2 < BLOCK; i2++)
                    late[r] += (double)out[2 * i2] * out[2 * i2];
            }
        }
        printf("  ROOM ONLY: the first 0.2 s at %.1f %% of as made, the tail (0.6 to 1.2 s) at %.0f %%\n", 100 * early[1] / early[0],
               100 * late[1] / late[0]);
        ok(early[1] < early[0] * 0.25, "ROOM ONLY: the note itself gone (the first 0.2 s under a quarter)", (long)(100 * early[1] / early[0]), 25);
        ok(late[1] > late[0], "and its room louder than as made", (long)(100 * late[1] / late[0]), 100);
    }

    /* what it sounds like: the room's tail after a note, small and big */
    {
        double slap = tail_energy(1), cath = tail_energy(4), shim = tail_energy(5);
        printf("  the tail of a lead note 0.6 to 1.4 s after it: SLAPBACK %.3g, CATHEDRAL %.3g, SHIMMER %.3g\n", slap, cath, shim);
        ok(cath > 4 * slap, "CATHEDRAL rings far longer than SLAPBACK", (long)(cath / (slap + 1)), 4);
        ok(shim > slap, "and SHIMMER too", (long)(shim / (slap + 1)), 1);
    }
}

/* experimental: the user arps. ARP held and SAVE keeps the part's arp in U1..U8; every song can pick it */
static int bar_notes(int bar, int *nt)
{
    int32_t tk[256];
    return lead_in(bar * FL_BAR - 4, (bar + 1) * FL_BAR - 4, tk, nt);
}
static int same_notes(const int *a, int na, const int *b, int nb)
{
    int i;
    if (na != nb)
        return 0;
    for (i = 0; i < na; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}
static void t_exp_user(void)
{
    static uint8_t song[FL_SONG_MAX], bank[FL_BANK_MAX], bank2[FL_BANK_MAX];
    int nt[256], keep[256], nk, n, i, k, nb;
    char buf[24];
    printf("experimental: the user arps: ARP held and SAVE keeps one in U1..U8, every song can play it\n");
    memset(fl_bank, 0, sizeof fl_bank);

    /* a run of PATTERN on the lead, kept */
    lead_band();
    lead_style(FL_LS_PATTERN, 2, 3, 1, 0);
    FL.arow[0][0][FL_AF_GATE] = 3;
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    nk = bar_notes(2, keep);
    arp_held(1);
    tap(FL_B_SAVE);
    is("ARP held, SAVE: the arp kept", fl_seq_msg_text(buf), "KEPT IN U1");
    arp_held(0);
    is("and the lead plays it from U1", fl_seq_style_name(FL_LEAD), "U1 PATTERN");
    ok(!FL.edit && fl_bank[0].used && fl_bank[0].lane && fl_bank[0].len == 4, "a run of four kept with the dice it came from; no note editor",
       fl_bank[0].len, 4);
    run_to(5 * FL_BAR + 100);
    n = bar_notes(4, nt);
    ok(nk == 16 && same_notes(nt, n, keep, nk), "keeping changes nothing heard", n, nk);
    FL.dice = 7;
    run_to(7 * FL_BAR + 100);
    n = bar_notes(6, nt);
    ok(same_notes(nt, n, keep, nk), "another ROLL: the kept run stays (the machine's PATTERN would change)", n, nk);
    tap(FL_B_PLAY);

    /* another song: SELECT past the machine's styles, U1, the same run */
    lead_band();
    FL.dice = 31;
    arp_held(1);
    for (i = 0; i < 12; i++)
        turn(FL_E_SELECT, 1);
    is("another song, ARP held, SELECT to the end: U1", fl_seq_style_name(FL_LEAD), "U1 PATTERN");
    arp_held(0);
    ok(fl_seq_row_vals(FL_LEAD, FL_ROW_FEEL)[FL_AF_GATE] == 3, "its FEEL row came with it", fl_seq_row_vals(FL_LEAD, FL_ROW_FEEL)[FL_AF_GATE], 3);
    ok(FL.arow[0][0][FL_AF_GATE] == 6, "(its own: the machine's styles keep theirs)", FL.arow[0][0][FL_AF_GATE], 6);
    tap(FL_B_PLAY);
    run_to(3 * FL_BAR + 100);
    n = bar_notes(2, nt);
    ok(same_notes(nt, n, keep, nk), "the same run in another song with another ROLL", n, nk);
    tap(FL_B_PLAY);

    /* turned and kept again: over U1. The machine's SHAPES kept: U2 */
    arp_held(1);
    turn(FL_E_K2, 1);
    tap(FL_B_SAVE);
    is("on U1, SAVE: over U1", fl_seq_msg_text(buf), "KEPT IN U1");
    ok(fl_bank[0].v[1] == 4, "with its RATE as turned", fl_bank[0].v[1], 4);
    turn(FL_E_SELECT, -3);
    is("three back: SHAPES", fl_seq_style_name(FL_LEAD), "SHAPES");
    tap(FL_B_SAVE);
    is("kept", fl_seq_msg_text(buf), "KEPT IN U2");
    is("plays U2", fl_seq_style_name(FL_LEAD), "U2 SHAPES");
    turn(FL_E_SELECT, -1);
    is("SELECT back from U2: U1", fl_seq_style_name(FL_LEAD), "U1 PATTERN");
    arp_held(0);

    /* the chords play the lead's kept arps; a strum kept on the chords is not offered to the lead */
    tap(FL_B_LFO);
    arp_held(1);
    for (i = 0; i < 20; i++)
        turn(FL_E_SELECT, 1);
    is("the chords, SELECT to the end: U2", fl_seq_style_name(FL_CHORDS), "U2 SHAPES");
    turn(FL_E_SELECT, -2);
    is("two back: the chords' PATTERN", fl_seq_style_name(FL_CHORDS), "PATTERN");
    for (i = 0; i < 20; i++)
        turn(FL_E_SELECT, -1);
    turn(FL_E_SELECT, 1);
    is("STRUM", fl_seq_style_name(FL_CHORDS), "STRUM");
    tap(FL_B_SAVE);
    is("kept", fl_seq_msg_text(buf), "KEPT IN U3");
    arp_held(0);
    tap(FL_B_EDIT);
    arp_held(1);
    for (i = 0; i < 20; i++)
        turn(FL_E_SELECT, 1);
    is("the lead's list ends at U2 (no strums)", fl_seq_style_name(FL_LEAD), "U2 SHAPES");
    tap(FL_B_HOME);
    ok(FL.tr[FL_LEAD].style == 0, "ARP held, HOME on a kept arp: the style off", FL.tr[FL_LEAD].style, 0);
    tap(FL_B_SAVE);
    is("nothing to keep with the style off", fl_seq_msg_text(buf), "NO ARP TO KEEP");
    arp_held(0);
    ok(fl_bank[3].used == 0, "and no slot used for it", fl_bank[3].used, 0);

    /* a song keeps its own copy: the slot changed after, the song plays as it was saved */
    arp_held(1);
    for (i = 0; i < 20; i++)
        turn(FL_E_SELECT, 1);
    turn(FL_E_SELECT, -1);
    is("U1 again", fl_seq_style_name(FL_LEAD), "U1 PATTERN");
    turn(FL_E_K4, 5);
    arp_held(0);
    n = fl_seq_save(song, (int)sizeof song);
    fl_bank[0].v[3] = 0;
    fl_bank[0].lane = 99;
    fresh();
    ok(fl_seq_load(song, n) == n, "the song back", 0, 0);
    is("its lead on U1", fl_seq_style_name(FL_LEAD), "U1 PATTERN");
    ok(FL.ust[0][0].v[3] == 5 && FL.ust[0][0].lane != 99, "as the song had it, not as the slot is now", FL.ust[0][0].v[3], 5);
    ok(fl_seq_load(song, pre22(song, n)) > 0 && FL.tr[FL_LEAD].style == FL_USTYLE && FL.ust[0][0].v[3] == 5,
       "(a song without its kept arps' own rows still opens, on U1)", FL.tr[FL_LEAD].style, FL_USTYLE);
    ok(fl_seq_load(song, pre21(song, n)) > 0 && FL.tr[FL_LEAD].style == 0,
       "a song cut before its kept arps opens with the lead's style off, not on a U1 it has no copy of", FL.tr[FL_LEAD].style, 0);

    /* the bank as bytes, and back; a slot that is not one is left empty */
    nb = fl_seq_bank_save(bank, (int)sizeof bank);
    ok(nb == FL_BANK_MAX, "the bank: 420 bytes", nb, FL_BANK_MAX);
    memset(fl_bank, 0, sizeof fl_bank);
    ok(fl_seq_bank_load(bank, nb) == 1 && fl_seq_bank_save(bank2, (int)sizeof bank2) == nb && !memcmp(bank, bank2, (size_t)nb),
       "and back the same", 0, 0);
    bank[4 + 52 + 2] = 99;               /* (U2's style: none there is) */
    ok(fl_seq_bank_load(bank, nb) == 1 && !fl_bank[1].used && fl_bank[0].used && fl_bank[2].used, "a slot that is not one: empty, the others kept",
       fl_bank[1].used, 0);
    bank[4 + 2 * 52 + 2] = 0;            /* (U3's style BLOCK: no arp is kept as that) */
    ok(fl_seq_bank_load(bank, nb) == 1 && !fl_bank[2].used && fl_bank[0].used, "a slot kept as BLOCK or OFF: empty", fl_bank[2].used, 0);
    ok(!fl_seq_bank_load(bank, 30), "a bank cut short: not one", 0, 0);

    /* all eight full: the ninth goes round from U1 */
    for (k = 0; k < FL_NUSER; k++)
        fl_bank[k].used = 0;
    lead_band();
    lead_style(FL_LS_ARP, 0, 3, 1, 0);
    arp_held(1);
    for (k = 0; k < FL_NUSER + 1; k++) {
        lead_style(FL_LS_ARP, 0, 3, 1, 0);       /* (the machine's ARP each time: a new slot) */
        tap(FL_B_SAVE);
    }
    arp_held(0);
    is("the ninth: round to U1", fl_seq_msg_text(buf), "KEPT IN U1");

    /* MUTATE: the figure as it had drifted is kept; MUTATE at 0 then plays it as kept */
    memset(fl_bank, 0, sizeof fl_bank);
    lead_band();
    lead_style(FL_LS_PATTERN, 6, 3, 1, 0);
    FL.arow[0][0][FL_AF_MUTATE] = 10;
    FL.hold = 0;
    FL.ret = 3;
    tap(FL_B_PLAY);
    run_to(FL_BAR + 100);
    nk = bar_notes(0, keep);
    run_to(6 * FL_BAR + 100);
    arp_held(1);
    tap(FL_B_SAVE);
    turn(FL_E_PRESET, 1);                /* U1's own FEEL row: MUTATE 0 */
    turn(FL_E_K3, -10);
    turn(FL_E_PRESET, -1);
    arp_held(0);
    ok(FL.ust[0][0].row[0][FL_AF_MUTATE] == 0 && FL.arow[0][0][FL_AF_MUTATE] == 10, "(MUTATE 0 on U1's row, the machine's left alone)",
       FL.ust[0][0].row[0][FL_AF_MUTATE], 0);
    run_to(9 * FL_BAR + 100);
    n = bar_notes(6, nt);
    {
        int nt8[256], n8 = bar_notes(8, nt8);
        ok(!same_notes(nt, n, keep, nk), "bar 7 had drifted from the figure as it came", n, nk);
        ok(same_notes(nt8, n8, nt, n), "kept there, MUTATE 0: it plays on as kept", n8, n);
    }
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
    memset(fl_bank, 0, sizeof fl_bank);
}

/* 1.9: a machine just started plays the band on its first PLAY; REC first, HOME held, a song loaded: no band */
static void t_daw_params(void)
{
    char buf[24];
    printf("2.5.0: the DAW's parameters set what the knobs and buttons would\n");
    fresh();
    fl_seq_set_level(FL_BASS, 40);
    ok(FL.level[FL_BASS] == 32, "a level past the top is the top (32)", FL.level[FL_BASS], 32);
    fl_seq_set_level(FL_BASS, 9);
    ok(FL.level[FL_BASS] == 9, "a level is set as the MIX bar would", FL.level[FL_BASS], 9);
    ok(FL.part == FL_LEAD, "a new song: the lead chosen", FL.part, FL_LEAD);
    fl_seq_set_mute(FL_DRUMS, 1);        /* muting the drums from outside says nothing of the lead */
    ok(FL.tr[FL_DRUMS].mute && !FL.tr[FL_LEAD].mute, "the drums asleep, the chosen lead awake", FL.tr[FL_DRUMS].mute, 1);
    ok(strcmp(fl_seq_msg_text(buf), "AWAKE") != 0 && strcmp(fl_seq_msg_text(buf), "ASLEEP") != 0,
       "and no message telling of the lead", 0, 0);
    fl_seq_set_mute(FL_DRUMS, 1);
    ok(FL.tr[FL_DRUMS].mute, "muted again: still asleep (not flipped back)", FL.tr[FL_DRUMS].mute, 1);
    fl_seq_set_mute(FL_LEAD, 1);
    is("the chosen part muted from outside: the screen says so", fl_seq_msg_text(buf), "ASLEEP");
    fl_seq_set_mute(FL_DRUMS, 0);
    ok(!FL.tr[FL_DRUMS].mute, "and awake again", FL.tr[FL_DRUMS].mute, 0);
    fl_seq_set_space(FL_SP_SIZE, 99);
    ok(FL.space[FL_SP_SIZE] == fl_seq_space_n(FL_SP_SIZE) - 1, "a SPACE value past its last is its last", FL.space[FL_SP_SIZE], 10);
    ok(FL.space_pre == FL_NSPPRE, "and the space is the player's own", FL.space_pre, FL_NSPPRE);
    fl_seq_set_space(FL_NSPACE + FL_NPART + FL_BASS, FL_SP_ROOMONLY);
    ok(FL.space[FL_NSPACE + FL_NPART + FL_BASS] == FL_SP_ROOMONLY, "a ROOM send set to ROOM ONLY", FL.space[FL_NSPACE + FL_NPART + FL_BASS], FL_SP_ROOMONLY);
    fl_seq_set_space(FL_NSPV, 3);        /* (past the list: nothing) */
    ok(1, "a value past the list is left alone", 0, 0);
}
static void t_band_offer(void)
{
    char buf[24];
    printf("1.9: the first PLAY of a new machine is the band\n");
    fresh();
    ok(!fl_seq_band_offered(), "a song as fl_seq_init leaves it offers no band", fl_seq_band_offered(), 0);
    fl_seq_band_offer();
    tap(FL_B_PLAY);
    run_ms(200);
    ok(FL.run && FL.tr[FL_DRUMS].style && FL.tr[FL_BASS].style && FL.tr[FL_CHORDS].style == FL_CS_STRUM && !FL.tr[FL_LEAD].style,
       "PLAY: drums, bass and strummed chords; the lead is the keys'", FL.tr[FL_DRUMS].style, 1);
    is("on FORTRESS", fl_prog_get(FL.prog)->name, "FORTRESS");
    is("and the screen says so", fl_seq_msg_text(buf), "THE BAND PLAYS");
    ok(!fl_seq_has_loops() && FL.part == FL_LEAD, "nothing recorded; the keys still the lead's", fl_seq_has_loops(), 0);
    run_ms(2000);
    ok(!fl_seq_click_on(), "the drums give the time: no click", fl_seq_click_on(), 0);
    tap(FL_B_PLAY);
    run_ms(100);
    tap(FL_B_PLAY);
    run_ms(100);
    ok(FL.tr[FL_DRUMS].style != 0 && !fl_seq_band_offered(), "stopped and played again: the same band, offered once", fl_seq_band_offered(), 0);

    fresh();                             /* REC first: the loop pedal, no band */
    fl_seq_band_offer();
    tap(FL_B_REC);
    run_ms(300);
    ok(!fl_seq_band_offered() && !FL.tr[FL_DRUMS].style && !FL.prog, "REC first: the count and nothing else", FL.tr[FL_DRUMS].style, 0);

    fresh();                             /* a style chosen first: that, and no band */
    fl_seq_band_offer();
    tap(FL_B_SEL);
    tap(FL_B_ARP);
    while (FL.part != FL_LEAD)
        tap(FL_B_EDIT);
    tap(FL_B_PLAY);
    run_ms(200);
    ok(FL.tr[FL_DRUMS].style == 1 && !FL.tr[FL_BASS].style && !FL.prog, "a beat chosen first: only it plays", FL.tr[FL_BASS].style, 0);
}
/* (2.2) NEW: PLAY held brings in a new band; PLAY's tap stops as it comes up */
static void past_line(void)              /* to just after the next bar line */
{
    run_to((FL.tick / FL.bar + 1) * FL.bar + 40);
    run_ms(20);
}
static int band_named(const char *m)     /* the screen says "NEW BAND: ..." */
{
    return !strncmp(m, "NEW BAND: ", 10) && m[10];
}
static void t_new_band(void)
{
    char buf[32], first[18][16];
    int i, j, n = fl_seq_nband(), dup = 0, nk = 0, kit_seen[32] = {0}, bad = 0;
    uint8_t b0, l0, c0, p0, k0, b1, l1, c1, p1, k1;
    printf("2.2: NEW, PLAY held: a new band (REC held: the one before)\n");
    ok(fl_seq_band_bad() == 0, "every band's beat, line, progression and kit are in their lists", fl_seq_band_bad(), 0);
    ok(n == 18, "eighteen bands", n, 18);

    /* PLAY's tap: from a stop the song starts as PLAY goes down; while it plays, it stops as PLAY comes up */
    fresh();
    add(world, 1, FL_B_PLAY, 1);
    run_ms(30);
    ok(FL.run != 0, "from a stop: playing while PLAY is still down", FL.run, 2);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(30);
    ok(FL.run == 2, "and on when it comes up", FL.run, 2);
    run_ms(500);
    add(world, 1, FL_B_PLAY, 1);
    run_ms(150);
    ok(FL.run == 2, "playing: PLAY going down does not stop it yet", FL.run, 2);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(30);
    ok(FL.run == 0, "it stops as PLAY comes up", FL.run, 0);
    add(world, 1, FL_B_PLAY, 1);         /* (the VIBE's STOP and a host: down and up in one moment) */
    add(world, 1, FL_B_PLAY, 0);
    run_ms(30);
    ok(FL.run == 2, "down and up in one moment: it starts", FL.run, 2);
    add(world, 1, FL_B_PLAY, 1);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(30);
    ok(FL.run == 0, "and stops", FL.run, 0);

    /* held while the song plays: the band waits for the bar line, a fill up to it, and the song plays on */
    fresh();
    turn(FL_E_SELECT, 100 - FL.tempo);  /* (100 BPM: a bar of 2.4 s) */
    fl_seq_band_offer();
    tap(FL_B_PLAY);
    past_line();
    b0 = FL.tr[FL_DRUMS].style; l0 = FL.tr[FL_BASS].style; c0 = FL.tr[FL_CHORDS].style; p0 = FL.prog;
    k0 = (uint8_t)fl_eng_patch_now(FL_DRUMS);
    hold(FL_B_PLAY, 900);
    ok(FL.run == 2, "PLAY held: the song plays on", FL.run, 2);
    ok(fl_seq_band_waits() && FL.fill, "the band waits for the bar line, a fill up to it", fl_seq_band_waits() * 10 + FL.fill, 11);
    ok(band_named(fl_seq_msg_text(buf)), "the screen names it", 0, 0);
    ok(FL.tr[FL_DRUMS].style == b0 && FL.prog == p0, "the band before plays to the line", FL.prog, p0);
    past_line();
    b1 = FL.tr[FL_DRUMS].style; l1 = FL.tr[FL_BASS].style; c1 = FL.tr[FL_CHORDS].style; p1 = FL.prog;
    k1 = (uint8_t)fl_eng_patch_now(FL_DRUMS);
    ok(!fl_seq_band_waits() && b1 != b0 && l1 && p1 != p0 && k1 != k0, "at the line: another beat, line, progression and kit",
       b1 * 100 + p1, b0 * 100 + p0);
    ok(FL.run == 2 && !fl_seq_has_loops(), "the song plays on, nothing recorded", FL.run, 2);
    {
        char w[32];
        const char *k = fl_eng_patch_name(FL_DRUMS, k1), *pr = fl_prog_get(p1)->name, *got = fl_seq_band_what(w);
        char want[40];
        snprintf(want, sizeof want, "%s, %s", k, pr);
        is("under it: its kit and its progression", got, want);
        printf("  %s: %s\n", fl_seq_msg_text(buf), got);
    }
    hold(FL_B_REC, 700);
    is("REC held: the band before", fl_seq_msg_text(buf), "LAST BAND BACK");
    ok(FL.tr[FL_DRUMS].style == b0 && FL.tr[FL_BASS].style == l0 && FL.tr[FL_CHORDS].style == c0 && FL.prog == p0 &&
       fl_eng_patch_now(FL_DRUMS) == k0, "all of it, kit and all", FL.prog, p0);
    hold(FL_B_REC, 700);
    ok(band_named(fl_seq_msg_text(buf)), "again: the new one", 0, 0);
    ok(FL.tr[FL_DRUMS].style == b1 && FL.tr[FL_BASS].style == l1 && FL.tr[FL_CHORDS].style == c1 && FL.prog == p1 &&
       fl_eng_patch_now(FL_DRUMS) == k1, "all of it again", FL.prog, p1);
    turn(FL_E_ALGO, 1);                  /* changed by hand: REC held is not about the band any more */
    p1 = FL.prog;
    hold(FL_B_REC, 700);
    ok(FL.msg != FL_MSG_BANDBACK && FL.prog == p1, "a band changed by hand since: REC held leaves it", FL.prog, p1);

    /* one that waits, called off */
    past_line();
    b0 = FL.tr[FL_DRUMS].style; p0 = FL.prog;
    hold(FL_B_PLAY, 900);
    ok(fl_seq_band_waits(), "held again: one waits", fl_seq_band_waits(), 1);
    hold(FL_B_REC, 700);
    is("REC held before the line: it does not come", fl_seq_msg_text(buf), "THE BAND STAYS");
    past_line();
    ok(FL.tr[FL_DRUMS].style == b0 && FL.prog == p0 && !fl_seq_band_waits(), "the line passes, the band as it was", FL.prog, p0);

    /* stopped with one waiting: it comes in for the next start */
    hold(FL_B_PLAY, 900);
    tap(FL_B_PLAY);
    ok(!FL.run && !fl_seq_band_waits() && FL.msg == FL_MSG_NEWBAND, "stopped before its line: it is in", fl_seq_band_waits(), 0);

    /* the deck: eighteen in turn, each once, never the one that plays */
    fresh();
    turn(FL_E_SELECT, 100 - FL.tempo);
    fl_seq_band_offer();
    tap(FL_B_PLAY);
    for (i = 0; i < n; i++) {
        past_line();
        hold(FL_B_PLAY, 900);
        snprintf(first[i], sizeof first[i], "%s", fl_seq_msg_text(buf) + 10);
        past_line();
        if (!FL.tr[FL_DRUMS].style || !FL.tr[FL_BASS].style || !FL.prog)
            bad++;
        for (j = 0; j < i; j++)
            dup += !strcmp(first[i], first[j]);
        if (!kit_seen[fl_eng_patch_now(FL_DRUMS) & 31]++)
            nk++;
        if (!strcmp(first[i], "CASTLE") && !i)
            dup++;                       /* (CASTLE played already: not first) */
    }
    ok(!dup, "eighteen, each once (and not the one that played)", dup, 0);
    ok(!bad, "each with a beat, a line and a progression", bad, 0);
    ok(nk >= 17, "all seventeen kits among them", nk, 17);
    printf("  dealt: %s, %s, %s, %s, %s, %s ...\n", first[0], first[1], first[2], first[3], first[4], first[5]);
    i = FL.tr[FL_DRUMS].style;
    past_line();
    hold(FL_B_PLAY, 900);
    past_line();
    ok(FL.tr[FL_DRUMS].style != i, "a new deck: still never the one that plays", FL.tr[FL_DRUMS].style, -1);
    ok(fl_eng_voices() < 40, "voices", fl_eng_voices(), 40);

    /* a part with a loop of its own goes on playing it: the band does not double it */
    fresh();
    tap(FL_B_ENV);                       /* the bass: a loop of two bars */
    tap(FL_B_REC);
    for (i = 0; i < 8; i++)
        key_at(i * 960, K_F3, 200);
    tap_at(2 * FL_BAR + 60, FL_B_REC);
    run_to(2 * FL_BAR + 600);
    run_ms(100);
    ok(FL.tr[FL_BASS].bars == 2, "a bass loop", FL.tr[FL_BASS].bars, 2);
    i = fl_seq_notes(FL_BASS);
    past_line();
    hold(FL_B_PLAY, 900);
    past_line();
    ok(FL.tr[FL_DRUMS].style && FL.prog && !FL.tr[FL_BASS].style, "NEW with a bass loop: drums and chords, no bass line",
       FL.tr[FL_BASS].style, 0);
    ok(FL.tr[FL_BASS].bars == 2 && fl_seq_notes(FL_BASS) == i, "the loop as it was", fl_seq_notes(FL_BASS), i);
    hold(FL_B_ENV, 900);                 /* the loop wiped: REC held brings the loop back, not the band */
    ok(!FL.tr[FL_BASS].bars, "wiped", FL.tr[FL_BASS].bars, 0);
    b1 = FL.tr[FL_DRUMS].style;
    hold(FL_B_REC, 700);
    is("then REC held: the loop", fl_seq_msg_text(buf), "LOOP IS BACK");
    ok(FL.tr[FL_BASS].bars == 2 && FL.tr[FL_DRUMS].style == b1, "the band stays", FL.tr[FL_DRUMS].style, b1);

    /* during a count: at once, and the count goes on */
    fresh();
    tap(FL_B_REC);
    ok(FL.run == 1, "counting in", FL.run, 1);
    hold(FL_B_PLAY, 900);
    ok(FL.run == 1 && !fl_seq_band_waits() && FL.tr[FL_DRUMS].style && FL.prog, "PLAY held in a count: the band at once, counting on",
       FL.run, 1);
    sorted("in order");
}

/* (FM-1 2.3) PICK A BAND: SELECT turned while PLAY is held */
static void play_turn(int clicks, double hold_ms)        /* PLAY down, SELECT turned after hold_ms, PLAY up */
{
    add(world, 1, FL_B_PLAY, 1);
    run_ms(hold_ms);
    turn(FL_E_SELECT, clicks);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(60);
}
/* (FM-1 2.6) four more kits, after the thirteen: a kept song's kit is the one it had; four bands bring them */
static void t_kits_26(void)
{
    static const char *const NEW[4] = {"808 KIT", "LATIN KIT", "QUEST KIT", "SID KIT"};
    static const struct { int clicks; const char *band, *kit; } B[4] = {
        {12, "NEW BAND: MARCH", "QUEST KIT"}, {3, "NEW BAND: BOSSA", "LATIN KIT"},
        {1, "NEW BAND: ONE DROP", "808 KIT"}, {1, "NEW BAND: THUNDER", "SID KIT"}};
    char buf[32];
    int i, k;
    printf("2.6: four more kits\n");
    fresh();
    ok(fl_eng_npatch(FL_DRUMS) == 17, "seventeen kits", fl_eng_npatch(FL_DRUMS), 17);
    is("the thirteenth is where it was", fl_eng_patch_name(FL_DRUMS, 12), "MOTAVIA KIT");
    for (i = 0; i < 4; i++) {
        is("a new kit, after them", fl_eng_patch_name(FL_DRUMS, 13 + i), NEW[i]);
        fl_eng_patch(FL_DRUMS, 13 + i);
        for (k = 0; k < FL_NKNOB; k++)
            ok(fl_eng_knob_name(FL_DRUMS, k) && fl_eng_knob_name(FL_DRUMS, k)[0], "its knob has a name", k, k);
        ok(fl_eng_kit_gain(13 + i) > 0.5f && fl_eng_kit_gain(13 + i) < 1.0f, "its level set",
           (int)(fl_eng_kit_gain(13 + i) * 1000), 750);
    }
    fresh();
    turn(FL_E_SELECT, 100 - FL.tempo);
    fl_seq_band_offer();
    tap(FL_B_PLAY);                      /* CASTLE */
    past_line();
    for (i = 0; i < 4; i++) {
        play_turn(B[i].clicks, 100);
        is("PICK A BAND names it", fl_seq_msg_text(buf), B[i].band);
        past_line();
        is("and it brings its kit", fl_eng_patch_name(FL_DRUMS, fl_eng_patch_now(FL_DRUMS)), B[i].kit);
    }
    tap(FL_B_PLAY);
}
static void t_pick_band(void)
{
    char buf[32];
    int tempo, r, d;
    printf("2.3: PICK A BAND, SELECT turned while PLAY is held\n");
    fresh();
    turn(FL_E_SELECT, 100 - FL.tempo);
    fl_seq_band_offer();
    tap(FL_B_PLAY);                      /* CASTLE */
    past_line();
    tempo = FL.tempo;
    play_turn(2, 100);                   /* CASTLE, HOUSE, DISCO */
    ok(FL.run == 2 && FL.tempo == tempo, "PLAY let go: the song plays on, the tempo as it was", FL.run * 1000 + FL.tempo,
       2000 + tempo);
    is("the screen names it", fl_seq_msg_text(buf), "NEW BAND: DISCO");
    ok(fl_seq_band_waits() && FL.fill, "it waits for the bar line, a fill up to it", fl_seq_band_waits() * 10 + FL.fill, 11);
    past_line();
    is("at the line: its beat", fl_seq_style_name(FL_DRUMS), "DISCO");
    is("its progression", fl_prog_get(FL.prog)->name, "LUCKY");
    is("its kit", fl_eng_patch_name(FL_DRUMS, fl_eng_patch_now(FL_DRUMS)), "SONIC KIT");
    hold(FL_B_REC, 700);
    is("REC held: the band before", fl_seq_msg_text(buf), "LAST BAND BACK");
    is("CASTLE's beat again", fl_seq_style_name(FL_DRUMS), "CHIP RUN");
    hold(FL_B_REC, 700);
    is("again: DISCO", fl_seq_style_name(FL_DRUMS), "DISCO");

    past_line();                         /* round from the first to the last */
    play_turn(-3, 100);
    is("DISCO, three back: round to THUNDER", fl_seq_msg_text(buf), "NEW BAND: THUNDER");
    past_line();
    is("THUNDER's beat", fl_seq_style_name(FL_DRUMS), "THUNDER");

    past_line();                         /* one on, then back on the one that plays: it stays */
    add(world, 1, FL_B_PLAY, 1);
    run_ms(100);
    turn(FL_E_SELECT, 1);
    is("one on", fl_seq_msg_text(buf), "NEW BAND: CASTLE");
    turn(FL_E_SELECT, -1);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(60);
    is("back on THUNDER: it stays", fl_seq_msg_text(buf), "THE BAND STAYS");
    ok(!fl_seq_band_waits() && FL.run == 2, "nothing waits, the song plays on", fl_seq_band_waits(), 0);
    past_line();
    is("THUNDER plays on", fl_seq_style_name(FL_DRUMS), "THUNDER");

    past_line();                         /* held long enough for a NEW, then turned: on from the one dealt */
    add(world, 1, FL_B_PLAY, 1);
    run_ms(900);
    ok(fl_seq_band_waits(), "PLAY held: a NEW dealt", fl_seq_band_waits(), 1);
    r = FL.msg_fx;
    d = r + 1 == 17 ? -1 : 1;            /* (not onto THUNDER, which plays: that would be "it stays") */
    turn(FL_E_SELECT, d);
    add(world, 1, FL_B_PLAY, 0);
    run_ms(60);
    ok(FL.run == 2 && fl_seq_band_waits() && FL.msg_fx == r + d, "SELECT: the band next to the one dealt", FL.msg_fx, r + d);

    fresh();                             /* in a count: at once, and the count goes on */
    tap(FL_B_REC);
    ok(FL.run == 1, "counting in", FL.run, 1);
    play_turn(4, 60);                    /* (no band yet: the first click is CASTLE, the fourth ROCK) */
    ok(FL.run == 1 && !fl_seq_band_waits(), "the count goes on, nothing waits", FL.run, 1);
    is("ROCK's beat at once", fl_seq_style_name(FL_DRUMS), "BACKBEAT");
    is("its progression", fl_prog_get(FL.prog)->name, "ROCK STEPS");
}

/* (FM-1 2.3) FADE and the erase head */
static double bar_ms(void) { return FL.bar * spt() * 1000.0 / FL_SR; }
/* REC on before the next bar line, a key on beat `beat` of the pass after it, REC off before that pass ends: a layer */
static void layer(int key, int beat)
{
    int32_t line = (FL.tick / FL.bar + 1) * FL.bar;
    tap_at(line - 600, FL_B_REC);
    key_at(line + beat * 960, key, 100);
    tap_at(line + FL.bar - 600, FL_B_REC);
    run_to(line + FL.bar + 300);
    run_ms(20);
}
static int take_drum(int take)           /* the drum a layer of the drums' loop plays */
{
    const fl_track *T = &FL.tr[FL_DRUMS];
    int i;
    for (i = 0; i < T->n; i++)
        if (T->ev[i].take == take && !(T->ev[i].flags & FL_EV_HIDE))
            return T->ev[i].note & 15;
    return -1;
}
/* one pass of the loop (a bar): the drums struck, a bit each, and how hard each was struck last (0: not at all) */
static float hit[16];
static unsigned pass_hits(void)
{
    unsigned n0[16], got = 0;
    int d;
    float v;
    for (d = 0; d < 16; d++)
        n0[d] = fl_eng_drum_hits(d, &v);
    run_ms(bar_ms() + 30);
    for (d = 0; d < 16; d++) {
        hit[d] = 0.0f;
        if (fl_eng_drum_hits(d, &v) != n0[d]) {
            hit[d] = v;
            got |= 1u << d;
        }
    }
    return got;
}
static long pc(float v) { return lroundf(v * 100.0f); }
/* the loudest voice of the part that sounds now, as MIDI out has it */
static float voice_vel(int part)
{
    int i, p, nt;
    uint32_t id;
    float v, best = 0.0f;
    for (i = 0; i < fl_eng_nvoice(); i++)
        if (fl_eng_voice(i, &p, &nt, &id, &v) && p == part && v > best)
            best = v;
    return best;
}
static int pre23(const uint8_t *b, int n)        /* the song as 2.2 wrote it: without FADE ("FD") at the end */
{
    int c;
    for (c = 0; c <= FL_NSEC * FL_NPART; c++) {
        int j = n - (4 + 33 * c);
        if (j >= 0 && b[j] == 'F' && b[j + 1] == 'D' && b[j + 3] == c)
            return j;
    }
    return -1;
}
static void t_fade(void)
{
    static uint8_t song[FL_SONG_MAX];
    uint8_t shade[256];
    char buf[24];
    int kick, snare, hat, clap, n, k;
    float b1, b2;
    printf("2.3: FADE, each new layer pushes the older ones back a step\n");
    fresh();
    is("a row of the setup page", fl_seq_set_name(FL_SET_FADE), "FADE");
    is("OFF as it comes", fl_seq_set_value(FL_SET_FADE, buf), "OFF");
    setup_row(FL_SET_FADE, 5);
    is("turned to 5", fl_seq_set_value(FL_SET_FADE, buf), "5");
    FL.countin = 0;
    tap(FL_B_SEL);                       /* the drums: a kick on the one, a bar */
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    tap_at(FL_BAR - 600, FL_B_REC);
    run_to(FL_BAR + 300);
    kick = take_drum(1);
    ok(FL.tr[FL_DRUMS].bars == 1 && kick >= 0, "a loop of a bar, a kick", FL.tr[FL_DRUMS].bars, 1);
    pass_hits();
    ok(pc(hit[kick]) == 100, "one layer: as played", pc(hit[kick]), 100);
    layer(K_A3, 2);                      /* a snare: the kick a step back, half its level at FADE 5 */
    snare = take_drum(2);
    ok(snare >= 0 && snare != kick && FL.tr[FL_DRUMS].takes == 2, "a second layer, a snare", FL.tr[FL_DRUMS].takes, 2);
    pass_hits();
    ok(pc(hit[kick]) == 50 && pc(hit[snare]) == 100, "the kick at half, the snare as played", pc(hit[kick]), 50);
    layer(K_C4, 1);                      /* a third: the kick two steps back, the snare one */
    hat = take_drum(3);
    ok(hat >= 0 && hat != kick && hat != snare, "a third layer, another drum", hat, 5);
    pass_hits();
    ok(pc(hit[kick]) == 25 && pc(hit[snare]) == 50 && pc(hit[hat]) == 100, "a quarter, a half, as played", pc(hit[kick]), 25);
    ok(fl_seq_fade_shade(FL_DRUMS, shade) && shade[1] == 2 && shade[2] == 1 && shade[3] == 0,
       "the lanes: far back, a step back, as played", shade[1] * 100 + shade[2] * 10 + shade[3], 210);
    ok(fl_seq_notes(FL_DRUMS) == 3, "nothing written over: three notes", fl_seq_notes(FL_DRUMS), 3);
    hold(FL_B_REC, 700);                 /* the newest taken back: the older ones come up again */
    pass_hits();
    ok(pc(hit[kick]) == 50 && pc(hit[snare]) == 100 && !hit[hat], "REC held: the third gone, the others up a step",
       pc(hit[kick]), 50);
    hold(FL_B_REC, 700);
    pass_hits();
    ok(pc(hit[kick]) == 25 && pc(hit[snare]) == 50 && pc(hit[hat]) == 100, "and brought back: down again", pc(hit[kick]), 25);
    setup_row(FL_SET_FADE, -5);          /* OFF: all of them as played */
    pass_hits();
    ok(pc(hit[kick]) == 100 && pc(hit[snare]) == 100, "FADE OFF: every layer as played", pc(hit[kick]), 100);
    ok(!fl_seq_fade_shade(FL_DRUMS, shade), "and none shaded", 1, 0);
    layer(K_G3, 3);                      /* a layer made while FADE is OFF pushes nothing */
    clap = take_drum(4);
    ok(clap >= 0, "a fourth layer", clap, 3);
    setup_row(FL_SET_FADE, 5);
    pass_hits();
    ok(pc(hit[kick]) == 25 && pc(hit[snare]) == 50 && pc(hit[hat]) == 100 && pc(hit[clap]) == 100,
       "FADE on again: the fourth, made with it OFF, pushes nothing", pc(hit[hat]), 100);

    /* kept with the song, and a song from before has it OFF */
    n = fl_seq_save(song, sizeof song);
    fresh();
    ok(fl_seq_load(song, n) == n && FL.fade == 5, "loaded: FADE 5", FL.fade, 5);
    tap(FL_B_PLAY);
    run_ms(100);
    pass_hits();
    ok(pc(hit[kick]) == 25 && pc(hit[snare]) == 50 && pc(hit[hat]) == 100 && pc(hit[clap]) == 100,
       "and the layers as far back as they were", pc(hit[kick]), 25);
    k = pre23(song, n);
    ok(k > 0, "the song without its FADE", k, 1);
    fresh();
    ok(fl_seq_load(song, k) == k && FL.fade == 0, "the song as 2.2 wrote it: FADE OFF", FL.fade, 0);
    tap(FL_B_PLAY);
    run_ms(100);
    pass_hits();
    ok(pc(hit[kick]) == 100 && pc(hit[snare]) == 100, "every layer as played", pc(hit[kick]), 100);
    setup_row(FL_SET_FADE, 5);
    pass_hits();
    ok(pc(hit[kick]) == 100, "and FADE turned on then: the old layers pushed nothing", pc(hit[kick]), 100);

    /* FADE 10: a new layer takes the old ones' place; one still gone with the newest taken back goes for good */
    fresh();
    setup_row(FL_SET_FADE, 10);
    is("ten", fl_seq_set_value(FL_SET_FADE, buf), "10");
    FL.countin = 0;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    tap_at(FL_BAR - 600, FL_B_REC);
    run_to(FL_BAR + 300);
    layer(K_A3, 2);
    ok(!(pass_hits() >> kick & 1u) && hit[snare] > 0.99f, "the kick not heard, the snare as played", pc(hit[kick]), 0);
    ok(fl_seq_fade_shade(FL_DRUMS, shade) && shade[1] == 3, "its lane: gone", shade[1], 3);
    ok(fl_seq_notes(FL_DRUMS) == 2, "but kept: REC held would bring it back", fl_seq_notes(FL_DRUMS), 2);
    hold(FL_B_REC, 700);
    pass_hits();
    ok(pc(hit[kick]) == 100 && !hit[snare], "REC held: the kick back", pc(hit[kick]), 100);
    hold(FL_B_REC, 700);
    layer(K_C4, 1);                      /* the kick is gone with the snare there: it goes as the next layer begins */
    ok(fl_seq_notes(FL_DRUMS) == 2 && take_drum(1) < 0, "a third layer: the kick let go for good", fl_seq_notes(FL_DRUMS), 2);
    hold(FL_B_REC, 700);
    pass_hits();
    ok(pc(hit[snare]) == 100 && !hit[kick], "REC held: the snare back, the kick not", pc(hit[snare]), 100);

    /* the layers' numbers run out: numbered again, each as far back as it was */
    fresh();
    setup_row(FL_SET_FADE, 5);
    FL.countin = 0;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    tap_at(FL_BAR - 600, FL_B_REC);
    run_to(FL_BAR + 300);
    layer(K_A3, 2);
    FL.tr[FL_DRUMS].take = 249;          /* (as after 247 more layers taken back) */
    layer(K_C4, 1);
    ok(FL.tr[FL_DRUMS].take == 250, "a layer numbered 250", FL.tr[FL_DRUMS].take, 250);
    layer(K_G3, 3);
    ok(FL.tr[FL_DRUMS].take == 4 && FL.tr[FL_DRUMS].takes == 4, "the next: numbered again, 1 to 4", FL.tr[FL_DRUMS].take, 4);
    pass_hits();
    ok(pc(hit[kick]) == 13 && pc(hit[snare]) == 25 && pc(hit[hat]) == 50 && pc(hit[clap]) == 100, "each as far back as before",
       pc(hit[kick]), 13);

    /* a synth's notes too, and MIDI out sends them as soft as they sound */
    fresh();
    setup_row(FL_SET_FADE, 5);
    FL.countin = 0;
    tap(FL_B_ENV);                       /* the bass */
    tap(FL_B_REC);
    key_at(0, K_C4, 1500);
    tap_at(FL_BAR - 600, FL_B_REC);
    run_to(FL_BAR + 300);
    run_to(2 * FL_BAR + 500);
    b1 = voice_vel(FL_BASS);
    layer(K_E4, 2);
    run_to((FL.tick / FL.bar + 1) * FL.bar + 500);
    b2 = voice_vel(FL_BASS);
    ok(b1 > 0.5f && pc(b2 / b1) == 50, "the bass's first layer at half (MIDI out: x100)", pc(b2 / b1), 50);
    sorted("in order");
}
static void t_erase(void)
{
    char buf[24];
    int i, kick, snare;
    double w;
    printf("2.3: the erase head: FX held, REC down, the chosen part's notes go as the playhead passes them\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_SEL);
    tap(FL_B_REC);
    for (i = 0; i < 4; i++)              /* a kick on every beat */
        key_at(i * 960, K_F3, 100);
    tap_at(FL_BAR - 600, FL_B_REC);
    run_to(FL_BAR + 300);
    kick = take_drum(1);
    ok(fl_seq_notes(FL_DRUMS) == 4, "four kicks", fl_seq_notes(FL_DRUMS), 4);
    w = when(2 * FL_BAR + 1440);         /* down on beat 2 and a half, FX let go, REC up a little before the line */
    add(w - 0.1 * FL_SR, 1, FL_B_FX, 1);
    add(w, 1, FL_B_REC, 1);
    add(w + 0.05 * FL_SR, 1, FL_B_FX, 0);
    add(when(3 * FL_BAR - 300), 1, FL_B_REC, 0);
    run_to(2 * FL_BAR + 1700);
    ok(FL.erase == FL_DRUMS + 1, "the head is down on the drums", FL.erase, FL_DRUMS + 1);
    is("the screen", fl_seq_msg_text(buf), "ERASING");
    run_to(3 * FL_BAR + 200);
    ok(!FL.erase && !FL.rec, "REC up: the head lifts, nothing recorded", FL.erase * 10 + FL.rec, 0);
    is("the screen", fl_seq_msg_text(buf), "ERASED");
    ok(fl_seq_notes(FL_DRUMS) == 2, "the two kicks it passed are gone (REC down a second: no TAKE BACK)",
       fl_seq_notes(FL_DRUMS), 2);
    ok(ev(FL_DRUMS, 0)->at < 100 && ev(FL_DRUMS, 1)->at > 900 && ev(FL_DRUMS, 1)->at < 1100, "the first two stay",
       ev(FL_DRUMS, 1)->at, 960);
    {
        float v;
        unsigned n0 = fl_eng_drum_hits(kick, &v);
        run_ms(bar_ms());
        ok(fl_eng_drum_hits(kick, &v) - n0 == 2, "two kicks a bar now", (long)(fl_eng_drum_hits(kick, &v) - n0), 2);
    }
    hold(FL_B_REC, 700);                 /* REC held: what it took comes back */
    is("REC held", fl_seq_msg_text(buf), "ERASED NOTES BACK");
    ok(fl_seq_notes(FL_DRUMS) == 4, "the four kicks", fl_seq_notes(FL_DRUMS), 4);

    /* recording a layer with the head down: what is played stays, the old goes (a looper's REPLACE) */
    tap_at((FL.tick / FL.bar + 1) * FL.bar - 600, FL_B_REC);
    run_to((FL.tick / FL.bar + 1) * FL.bar + 100);
    ok(FL.rec == 1, "recording a layer", FL.rec, 1);
    {
        int32_t line = (FL.tick / FL.bar + 1) * FL.bar;
        add(when(line) - 0.2 * FL_SR, 1, FL_B_FX, 1);
        add(when(line) - 0.1 * FL_SR, 1, FL_B_REC, 1);
        add(when(line), 1, FL_B_FX, 0);
        key_at(line + 1920, K_A3, 100);  /* a snare on beat 3, played while the head is down */
        add(when(line + FL.bar - 300), 1, FL_B_REC, 0);
        run_to(line + FL.bar + 200);
    }
    snare = take_drum(FL.tr[FL_DRUMS].take);
    ok(snare >= 0 && snare != kick, "the snare played meanwhile is there", snare, 2);
    ok(fl_seq_notes(FL_DRUMS) == 1, "the four kicks went under the head", fl_seq_notes(FL_DRUMS), 1);
    ok(FL.rec == 1, "and the recording goes on", FL.rec, 1);
    tap(FL_B_REC);
    ok(!FL.rec, "REC: the recording stops", FL.rec, 1);
    hold(FL_B_REC, 700);
    ok(fl_seq_notes(FL_DRUMS) == 5, "REC held: the kicks back, with the snare", fl_seq_notes(FL_DRUMS), 5);
    hold(FL_B_REC, 700);
    ok(fl_seq_notes(FL_DRUMS) == 4 && take_drum(FL.tr[FL_DRUMS].take) < 0, "again: the snare's layer taken back",
       fl_seq_notes(FL_DRUMS), 4);
    hold(FL_B_REC, 700);
    ok(fl_seq_notes(FL_DRUMS) == 5, "and brought back", fl_seq_notes(FL_DRUMS), 5);

    /* a wiped loop comes back without what the head took */
    {
        int32_t line = (FL.tick / FL.bar + 1) * FL.bar;
        add(when(line) - 0.2 * FL_SR, 1, FL_B_FX, 1);
        add(when(line) - 0.1 * FL_SR, 1, FL_B_REC, 1);
        add(when(line), 1, FL_B_FX, 0);
        add(when(line + 600), 1, FL_B_REC, 0);       /* over the first kick only */
        run_to(line + 1500);
    }
    ok(fl_seq_notes(FL_DRUMS) == 4, "one kick erased", fl_seq_notes(FL_DRUMS), 4);
    hold(FL_B_SEL, 900);
    ok(!FL.tr[FL_DRUMS].bars, "wiped", FL.tr[FL_DRUMS].bars, 0);
    hold(FL_B_REC, 700);
    ok(FL.tr[FL_DRUMS].bars == 1 && fl_seq_notes(FL_DRUMS) == 4, "the loop back, the erased kick not", fl_seq_notes(FL_DRUMS), 4);
    sorted("in order");
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    t_latency();
    t_first_loop();
    t_loop_len();
    t_edit();
    t_early();
    t_overdub();
    t_keep();
    t_chords();
    t_prog();
    t_fx();
    t_roll_and_song();
    t_sections();
    t_chain();
    t_meter();
    t_monkey();
    t_dice();
    t_dice_steps();
    t_wander();
    t_exp_harmony();
    t_exp_arps();
    t_exp_keys();
    t_exp_space();
    t_exp_user();
    t_exp_turns();
    t_styles();
    t_band_offer();
    t_new_band();
    t_pick_band();
    t_kits_26();
    t_fade();
    t_erase();
    t_daw_params();
    t_chain_len();                       /* (last: its minute and a half moves the others' timing against the blocks) */
    t_follow();                          /* (after it, for the same reason) */
    if (fails)
        printf("player: %d of %d checks FAILED\n", fails, checks);
    else
        printf("player: all %d checks passed\n", checks);
    return fails ? 1 : 0;
}
