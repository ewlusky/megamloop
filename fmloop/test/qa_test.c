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

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    (void)seq_test_main;
    q_top_notes();
    if (fails)
        printf("qa: %d of %d checks FAILED\n", fails, checks);
    else
        printf("qa: all %d checks passed\n", checks);
    return fails ? 1 : 0;
}
