/* Adversarial checks of FMLOOP's player: the corners a player finds in the first ten minutes that the friendly tests
 * do not walk into. It reuses test/seq_test.c's model of the FM-1's timing (its helpers; its own tests are not run
 * here). A host program, built by build.sh check with the sanitizers on. SPDX-License-Identifier: MIT */
#define main seq_test_main
#include "seq_test.c"
#undef main

/* the voices still sounding after everything was let go and `ms` went by */
static int left_after(double ms)
{
    run_ms(ms);
    return fl_eng_voices();
}

/* A note the keys play is clamped by the engine to 120 when it starts; the key let go must find that voice again.
 * The highest keys, octaves up and a key far from C (IN KEY) pass 120: the voice must not hang on. */
static void q_top_notes(void)
{
    int p;
    printf("the highest notes: let go, they stop\n");
    for (p = FL_BASS; p <= FL_LEAD; p++) {
        if (p == FL_CHORDS)
            continue;
        fresh();
        tap(FL_B_SEL + p);
        tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP);
        setup_row(FL_SET_KEY, 6);        /* F#: the white keys go up to the F# scale's fifth, above G */
        ok(FL.key == 6, "KEY F#", FL.key, 6);
        key_now(26, 1);                  /* G5, the top key */
        run_ms(300);
        key_now(26, 0);
        ok(left_after(3000) == 0, p == FL_BASS ? "bass: the top key let go, a voice left" : "lead: the top key let go, a voice left",
           fl_eng_voices(), 0);
    }
    fresh();                             /* the chords: the top keys three octaves up, with ADD9 on */
    tap(FL_B_LFO);
    tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP);
    ok(FL.tr[FL_CHORDS].oct == 3, "the chords three octaves up", FL.tr[FL_CHORDS].oct, 3);
    key_now(K_GS4, 1); run_ms(60); key_now(K_GS4, 0); run_ms(100);       /* G#4 twice: ADD9 stays on */
    key_now(K_GS4, 1); run_ms(60); key_now(K_GS4, 0); run_ms(200);
    ok(FL.mods_latch == FL_M_ADD9, "ADD9 latched", FL.mods_latch, FL_M_ADD9);
    key_now(K_C5, 1);                    /* C5: Cadd9, its ninth on top */
    run_ms(300);
    key_now(K_C5, 0);
    ok(left_after(4000) == 0, "chords: Cadd9 at the top let go, a voice left", fl_eng_voices(), 0);
    fl_eng_dump();
}

/* REC let go early on a first loop: it closes on the bar and records on until the loop comes round. The part's loop
 * wiped in that time: nothing is left half-closed, and the next first take closes as one should */
static void q_wipe_while_closing(void)
{
    int i;
    printf("a first loop wiped while it closes, then recorded again\n");
    fresh();
    tap(FL_B_SEL);
    tap(FL_B_REC);                       /* one bar counted in */
    while (FL.run != 2)
        block();
    for (i = 0; i < 6; i++)
        key_at(i * FL_PPQ, K_F3, 100);
    tap_at(FL_BAR + FL_BAR / 2, FL_B_REC);       /* in the middle of bar two: a two-bar loop, closing */
    run_to(FL_BAR + FL_BAR / 2 + 200);
    ok(FL.tr[0].bars == 2 && FL.closing, "two bars, closing", FL.tr[0].bars * 10 + FL.closing, 21);
    hold(FL_B_SEL, 900);                 /* wiped before the loop has come round */
    ok(FL.tr[0].bars == 0, "wiped", FL.tr[0].bars, 0);
    ok(!FL.closing, "nothing is closing any more", FL.closing, 0);
    ok(FL.rec && FL.tr[0].rec == 1, "REC still on, waiting for a first note", FL.rec * 10 + FL.tr[0].rec, 11);
    run_to(4 * FL_BAR - 400);
    for (i = 0; i < 4; i++)              /* a new first loop of one bar: four snares */
        key_at(4 * FL_BAR + i * FL_PPQ, K_A3, 100);
    tap_at(5 * FL_BAR - 50, FL_B_REC);
    run_to(5 * FL_BAR + 600);
    ok(FL.tr[0].bars == 1, "the new loop closed: one bar", FL.tr[0].bars, 1);
    ok(fl_seq_notes(0) == 4, "its four notes, none of the wiped ones", fl_seq_notes(0), 4);
    ok(!FL.rec && !FL.closing, "REC off", FL.rec + FL.closing, 0);
    sorted("in order");
}

/* A section that is the same as another records into its own copy. What the copy was taken from must not keep the
 * recording's state: back there, nothing records and no lane grows */
static void q_rec_state_stays(void)
{
    int i;
    printf("a recording in B=A leaves A's parts as they were\n");
    fresh();
    FL.countin = 0;
    tap(FL_B_SEL);                       /* A: a drum loop */
    tap(FL_B_REC);
    key_at(0, K_F3, 100);
    key_at(1920, K_A3, 100);
    tap_at(FL_BAR - 60, FL_B_REC);
    run_to(FL_BAR + 200);
    tap(FL_B_PLAY);
    ok(FL.tr[0].bars == 1, "A's drum loop", FL.tr[0].bars, 1);
    tap(FL_B_SEQ);                       /* stopped: to B at once, the same as A */
    ok(FL.sec == 1 && fl_seq_sec_src() == 0, "in B, the same as A", FL.sec * 10 + fl_seq_sec_src(), 10);
    tap(FL_B_ENV);                       /* the bass, recorded from a stop in B */
    tap(FL_B_REC);
    for (i = 0; i < 4; i++)
        key_at(i * FL_PPQ + 30, K_C4, 200);
    tap_at(FL_BAR - 60, FL_B_REC);
    run_to(FL_BAR + 200);
    ok(FL.sec_own == 3 && FL.tr[FL_BASS].bars == 1, "B is its own, with a bass loop", FL.sec_own * 10 + FL.tr[FL_BASS].bars, 31);
    tap(FL_B_PLAY);
    tap(FL_B_SEQ);                       /* back to A */
    ok(FL.sec == 0 && fl_seq_sec_src() == 0, "back in A", FL.sec, 0);
    for (i = 0; i < FL_NPART; i++)
        ok(FL.tr[i].rec == 0 && FL.tr[i].bars == (i == 0), "A's part: not recording, its loop as it was",
           FL.tr[i].rec * 10 + FL.tr[i].bars, i == 0);
    tap(FL_B_PLAY);
    run_ms(3000);
    ok(FL.tr[FL_BASS].rec == 0 && FL.tr[FL_BASS].bars == 0, "A's bass: no first take of its own", FL.tr[FL_BASS].rec, 0);
    tap(FL_B_PLAY);
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    (void)seq_test_main;
    q_top_notes();
    q_wipe_while_closing();
    q_rec_state_stays();
    if (fails)
        printf("qa: %d of %d checks FAILED\n", fails, checks);
    else
        printf("qa: all %d checks passed\n", checks);
    return fails ? 1 : 0;
}
