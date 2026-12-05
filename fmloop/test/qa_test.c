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
static void choose(int part)             /* (the chosen part's own button would put it to sleep) */
{
    if (FL.part != part)
        tap(FL_B_SEL + part);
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
        choose(p);
        tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP); tap(FL_B_OCTUP);
        setup_row(FL_SET_KEY, 6);        /* F#: the white keys go up to the F# scale's fifth, above G */
        ok(FL.key == 6, "KEY F#", FL.key, 6);
        fl_eng_heard = hear_note;
        nhd = 0;
        key_now(26, 1);                  /* G5, the top key */
        run_ms(300);
        key_now(26, 0);
        ok(nhd == 1 && (hd[0].a & 255) <= 120 && (hd[0].a & 255) % 12 == 1, "the top key: C#, the F# scale's fifth",
           hd[0].a & 255, 109);
        fl_eng_heard = 0;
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
    fl_eng_heard = hear_note;
    nhd = 0;
    key_now(K_C5, 1);                    /* C5: Cadd9, its ninth on top */
    run_ms(300);
    key_now(K_C5, 0);
    {
        int i, pcs = 0, out = 0;
        for (i = 0; i < nhd; i++)
            if (hd[i].what == 0 && (hd[i].a >> 8) == FL_CHORDS) {
                pcs |= 1 << ((hd[i].a & 255) % 12);
                out += (hd[i].a & 255) > 120;
            }
        ok(pcs == FL.chord.pcs && !out, "Cadd9 at the top: its notes are the ones lit, D among them", pcs, FL.chord.pcs);
    }
    fl_eng_heard = 0;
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

/* A note held for bars goes into its loop that long. The song stopped, a part put to sleep or wiped: what its loop
 * was sounding stops with it (a key the hand still holds sings on). Before, a long loop note sang on after the stop for
 * as long as it had been held: seconds at 120, more than a minute at 40, and the song could not be written meanwhile */
static void q_long_notes_stop(void)
{
    printf("a long note in a loop stops with the song, the sleep, the wipe\n");
    fresh();
    FL.countin = 0;
    choose(FL_LEAD);                     /* a two-bar lead loop: one note held through both bars */
    tap(FL_B_REC);
    key_at(10, K_C4, 2 * FL_BAR - 120);
    tap_at(2 * FL_BAR - 60, FL_B_REC);
    run_to(2 * FL_BAR + 300);
    ok(FL.tr[FL_LEAD].bars == 2 && fl_seq_notes(FL_LEAD) == 1, "a two-bar loop of one note", FL.tr[FL_LEAD].bars, 2);
    ok(ev(FL_LEAD, 0)->len > FL_BAR, "the note is held for more than a bar", ev(FL_LEAD, 0)->len, FL_BAR);
    run_to(4 * FL_BAR + 500);            /* (its second pass: see q_late_close for the first) */
    ok(fl_eng_voices() >= 1, "it sounds", fl_eng_voices(), 1);
    tap(FL_B_PLAY);
    ok(left_after(800) == 0, "stopped: it has stopped too", fl_eng_voices(), 0);
    tap(FL_B_PLAY);                      /* again, and the lead put to sleep (EDIT tapped: it is the chosen part) */
    run_ms(500);
    ok(fl_eng_voices() >= 1, "it sounds again", fl_eng_voices(), 1);
    tap(FL_B_EDIT);
    ok(FL.tr[FL_LEAD].mute == 1, "the lead asleep", FL.tr[FL_LEAD].mute, 1);
    ok(left_after(800) == 0, "asleep: silent", fl_eng_voices(), 0);
    tap(FL_B_EDIT);
    run_to(4 * FL_BAR + 500);            /* round again: awake, it sounds; wiped, it stops */
    ok(fl_eng_voices() >= 1, "awake: it sounds", fl_eng_voices(), 1);
    hold(FL_B_EDIT, 900);
    ok(FL.tr[FL_LEAD].bars == 0, "wiped", FL.tr[FL_LEAD].bars, 0);
    ok(left_after(800) == 0, "wiped: silent", fl_eng_voices(), 0);
    key_now(K_E4, 1);                    /* a key held through the stop sings on until it is let go */
    run_ms(200);
    tap(FL_B_PLAY);
    ok(fl_eng_voices() == 1, "the held key sings on", fl_eng_voices(), 1);
    key_now(K_E4, 0);
    ok(left_after(800) == 0, "let go: silent", fl_eng_voices(), 0);
}

/* A first loop closed on its line: REC tapped on the "one" acts when it is let go, a moment after the line, when the
 * loop's second pass has begun. Its first notes must still be heard on that pass (a little late), not left out; and
 * nothing twice. The same when another part is chosen on the line (the recording goes with the hand) */
static void q_late_close(void)
{
    static const int AT[5] = {-200, 0, 40, 140, 300};
    int k, i;
    printf("a first loop closed on the line: its downbeat is heard the first time round\n");
    for (k = 0; k < 6; k++) {
        fresh();
        fl_eng_heard = hear_note;
        nhd = 0;
        choose(FL_DRUMS);
        tap(FL_B_REC);                   /* one bar counted in, then a kick on each beat of two bars */
        for (i = 0; i < 8; i++)
            key_at(i * FL_PPQ, K_F3, 100);
        if (k < 5)
            tap_at(2 * FL_BAR + AT[k], FL_B_REC);
        else
            tap_at(2 * FL_BAR + 40, FL_B_ENV);   /* the bass chosen on the line: the drums' loop closes there */
        run_to(4 * FL_BAR + 100);
        ok(FL.tr[FL_DRUMS].bars == 2, "a two-bar loop", FL.tr[FL_DRUMS].bars, 2);
        ok(count_heard(1, 0, 2 * FL_BAR, 4 * FL_BAR) == 8, k < 5 ? "kicks heard on the first pass (REC near the line)"
           : "kicks heard on the first pass (ENV on the line)", count_heard(1, 0, 2 * FL_BAR, 4 * FL_BAR), 8);
        ok(heard(1, 0, 2 * FL_BAR, 0)->tick - 2 * FL_BAR < 600, "the downbeat, at most a little late",
           heard(1, 0, 2 * FL_BAR, 0)->tick - 2 * FL_BAR, 0);
        run_to(6 * FL_BAR - 100);        /* the second pass as it always was */
        ok(count_heard(1, 0, 4 * FL_BAR, 6 * FL_BAR) == 8, "kicks heard on the second pass", count_heard(1, 0, 4 * FL_BAR, 6 * FL_BAR), 8);
        fl_eng_heard = 0;
    }
}

/* A first take that reaches the longest a loop can be closes by itself. Then REC is off, as if it had been pressed:
 * the lights and the screen say so, KEEP takes what is played after, and the next REC starts a layer */
static void q_longest_loop(void)
{
    int i, m;
    static const int METER[2] = {0, 2};
    printf("a first take that reaches the longest loop: closed, and REC off\n");
    for (m = 0; m < 2; m++) {
        fresh();
        FL.countin = 0;
        if (METER[m])
            setup_row(FL_SET_METER, METER[m]);
        choose(FL_DRUMS);
        tap(FL_B_REC);
        for (i = 0; i < 20; i++)
            key_at(i * FL.bar, K_F3, 100);
        run_to((m ? 13 : 16) * FL.bar + 500);
        ok(FL.tr[0].bars == (m ? 13 : 16), "the longest loop", FL.tr[0].bars, m ? 13 : 16);
        ok(!FL.rec && !(FL.led_btn >> FL_B_REC & 1u), "REC off, and its light", FL.rec, 0);
        ok(fl_seq_notes(0) == (m ? 13 : 16), "a kick a bar", fl_seq_notes(0), m ? 13 : 16);
        run_to((m ? 15 : 18) * FL.bar - 300);
        tap(FL_B_SAVE);                  /* KEEP: the two kicks played after it closed */
        ok(FL.msg == FL_MSG_KEPT && fl_seq_notes(0) == (m ? 15 : 18), "KEEP takes what was played after",
           fl_seq_notes(0), m ? 15 : 18);
        tap(FL_B_PLAY);
    }
}

/* A song from the flash is checked by its sum only: what it says about notes, velocities and lengths may be anything
 * a version of FMLOOP never writes. Whatever it says, the player loads it or refuses it, and then plays without a
 * fault (the sanitizers watch), with no voice left hanging and nothing past the loops' ends */
static void q_hostile_songs(void)
{
    static uint8_t song[FL_SONG_MAX], bad[FL_SONG_MAX];
    uint32_t r = 99u;
    int n, i, k, loaded = 0;
    printf("songs that no FMLOOP wrote: loaded or refused, never a fault\n");
    fresh();
    FL.countin = 0;
    choose(FL_CHORDS);                   /* a song with a chords loop and a lead loop */
    tap(FL_B_REC);
    key_at(0, K_C4, 900);
    key_at(1920, K_A4, 900);
    tap_at(FL_BAR - 60, FL_B_REC);
    run_to(FL_BAR + 200);
    choose(FL_LEAD);
    tap(FL_B_REC);
    for (i = 0; i < 8; i++)
        key_at(FL_BAR + i * 480 + 20, K_C4 + (i & 3), 200);
    tap_at(2 * FL_BAR - 60, FL_B_REC);
    run_to(2 * FL_BAR + 300);
    tap(FL_B_PLAY);
    n = fl_seq_save(song, sizeof song);
    ok(n > 100, "a song to spoil", n, 100);
    for (k = 0; k < 300; k++) {
        memcpy(bad, song, (size_t)n);
        for (i = 0; i < 1 + k % 12; i++) {       /* a few bytes anywhere after the magic, to anything */
            r = r * 1664525u + 1013904223u;
            bad[4 + (r >> 8) % (uint32_t)(n - 4)] = (uint8_t)(r >> 24);
        }
        if (k % 3 == 0)                  /* and every note of every loop: notes, velocities, lengths at their worst */
            for (i = 0; i + 8 <= n; i++)
                if (i > 60 && (i % 8) == 3)
                    bad[i] = (uint8_t)(r >> (i & 15));
        fresh();
        if (fl_seq_load(bad, k % 5 == 4 ? n / 2 : n) > 0)
            loaded++;
        else                             /* refused: a new song, as app.c starts one */
            fresh();
        ok(FL.tempo >= 40 && FL.tempo <= 240 && FL.meter < FL_NMETER && FL.part < FL_NPART && FL.prog < fl_nprog(),
           "the settings in their ranges", FL.tempo, 120);
        sorted("a loaded song's notes in order, inside their loops");
        tap(FL_B_PLAY);
        run_ms(1200);
        for (i = 0; i < 2 * BLOCK; i++)
            if (out[i] > 8388607 || out[i] < -8388608) {
                ok(0, "output past full scale", out[i], 0);
                break;
            }
        tap(FL_B_PLAY);
        if (left_after(6000))            /* (a pad's LENGTH at the top: its release takes longer, but it ends) */
            run_ms(40000);
        ok(fl_eng_voices() == 0, "voices left after the stop", fl_eng_voices(), 0);
    }
    printf("  %d of 300 spoiled songs loaded, the rest refused\n", loaded);
}

/* The fill and the change of section: asked for and called off at every place in the bar, the song stopped and
 * started under them. A fill always ends at a bar line, nothing waits once the song has stopped, and no voice hangs */
static void q_sections_everywhere(void)
{
    int i, k;
    printf("fills and section changes asked for anywhere, stopped anywhere\n");
    fresh();
    style_to(FL_DRUMS, "BACKBEAT");
    style_to(FL_BASS, "EIGHTHS");
    turn(FL_E_ALGO, 3);
    tap(FL_B_PLAY);
    for (k = 0; k < 60; k++) {
        run_ms(37 * (k % 11) + 13);
        switch (k % 5) {
        case 0: tap(FL_B_SEQ); break;
        case 1: seq_with(FL_B_EDIT); break;
        case 2: seq_with(FL_B_SEL + (k % 3)); break;
        case 3: tap(FL_B_SEQ); tap(FL_B_SEQ); break;
        default:
            if (k % 10 == 9) {           /* stopped under a waiting change and a fill: neither is left waiting */
                seq_with(FL_B_EDIT);
                tap(FL_B_SEQ);
                tap(FL_B_PLAY);
                ok(!FL.fill && !FL.sec_next, "stopped: no fill, no change waiting", FL.fill * 10 + FL.sec_next, 0);
                tap(FL_B_PLAY);
            }
            break;
        }
        if (FL.fill) {                   /* a fill ends at the next bar line */
            int32_t t0 = FL.tick;
            for (i = 0; i < 400 && FL.fill; i++)
                block();
            ok(!FL.fill, "the fill ended", FL.fill, 0);
            ok(FL.tick < t0 || FL.tick - t0 <= FL.bar + 64, "within a bar", FL.tick - t0, FL.bar);
        }
    }
    tap(FL_B_PLAY);
    ok(left_after(6000) == 0, "voices left after the stop", fl_eng_voices(), 0);
}

/* An overdub from a stop counts a bar in; a note played a hair before the "one" belongs on it. It was heard when it
 * was played, and must not be played again by the loop on that "one" (a flam) */
static void q_count_in_overdub(void)
{
    int i;
    printf("an overdub from a stop: a note just before the one is heard once\n");
    fresh();
    FL.countin = 0;
    choose(FL_DRUMS);
    tap(FL_B_REC);
    for (i = 0; i < 4; i++)              /* kicks off the beat: nothing on the one */
        key_at(i * FL_PPQ + 480, K_F3, 100);
    tap_at(FL_BAR - 60, FL_B_REC);
    run_to(FL_BAR + 300);
    tap(FL_B_PLAY);
    FL.countin = 1;
    fl_eng_heard = hear_note;
    nhd = 0;
    tap(FL_B_REC);
    ok(FL.run == 1 && FL.tr[0].rec == 3, "counting in to an overdub", FL.run * 10 + FL.tr[0].rec, 13);
    key_at(-100, K_A3, 100);             /* a snare a hair before the one */
    run_to(FL_BAR - 200);
    ok(count_heard(1, 2, -400, 400) == 1, "the snare heard once on the one", count_heard(1, 2, -400, 400), 1);
    run_to(2 * FL_BAR - 200);
    ok(count_heard(1, 2, FL_BAR - 200, 2 * FL_BAR - 200) == 1, "and once on the next pass", count_heard(1, 2, FL_BAR - 200, 2 * FL_BAR - 200), 1);
    tap(FL_B_PLAY);
    nhd = 0;
    tap(FL_B_PLAY);                      /* stopped and started: nothing is left out on the first pass */
    run_to(FL_BAR - 200);
    ok(count_heard(1, 2, 0, FL_BAR) == 1 && count_heard(1, 0, 0, FL_BAR) == 4, "all of it on the first pass again",
       count_heard(1, 2, 0, FL_BAR) * 10 + count_heard(1, 0, 0, FL_BAR), 14);
    tap(FL_B_PLAY);
    /* SNAP 1/8: a note played just before a step is moved onto it, ahead of the playhead, and marked as heard. The
     * song stopped before the playhead got there: started again, it is not silent on the first pass */
    setup_row(FL_SET_QUANT, 3);
    ok(FL.quant == 3, "SNAP 1/8", FL.quant, 3);
    tap(FL_B_PLAY);
    run_to(FL_BAR + 200);
    tap(FL_B_REC);                       /* an overdub while it plays */
    key_at(2 * FL_BAR + 900, K_B3, 60);  /* a rim a hair before beat 2: onto it */
    tap_at(2 * FL_BAR + 905, FL_B_PLAY); /* and stopped right then */
    run_to(2 * FL_BAR + 1100);
    run_ms(300);
    ok(FL.run == 0 && fl_seq_notes(0) == 6, "stopped, the rim kept", fl_seq_notes(0), 6);
    nhd = 0;
    tap(FL_B_PLAY);
    run_to(FL_BAR - 200);
    ok(count_heard(1, 3, 0, FL_BAR) == 1, "the rim on the first pass", count_heard(1, 3, 0, FL_BAR), 1);
    tap(FL_B_PLAY);
    fl_eng_heard = 0;
}

/* On every part: a loop, a layer on it, REC held takes the layer back, held again brings it back, and a layer
 * recorded with a key still down when REC is held. What each pass plays is listened to, not only counted */
static int pass_heard(int part, int32_t from)
{
    run_to(from + FL_BAR - 120);
    return part == FL_DRUMS ? count_heard(1, 0, from - 60, from + FL_BAR - 60) + count_heard(1, 2, from - 60, from + FL_BAR - 60)
                            : count_heard(0, part, from - 60, from + FL_BAR - 60);
}
static void q_undo_every_part(void)
{
    static const char *nm[FL_NPART] = {"drums", "bass", "chords", "lead"};
    int p, i, h0, h1, k;
    char what[96];
    printf("a layer taken back and brought back, on every part, listened to\n");
    for (p = 0; p < FL_NPART; p++) {
        int base = p == FL_DRUMS ? K_F3 : K_C4, top = p == FL_DRUMS ? K_A3 : K_G4;
        fresh();
        FL.countin = 0;
        choose(p);
        fl_eng_heard = hear_note;
        nhd = 0;
        tap(FL_B_REC);
        for (i = 0; i < 4; i++)
            key_at(i * FL_PPQ + 10, p == FL_DRUMS ? base : (int[]){K_C4, K_D4, K_E4, K_F4}[i], 200);
        tap_at(FL_BAR - 60, FL_B_REC);
        run_to(FL_BAR + 300);
        snprintf(what, sizeof what, "%s: a loop of four", nm[p]);
        ok(FL.tr[p].bars == 1 && fl_seq_notes(p) == 4, what, fl_seq_notes(p), 4);
        h0 = pass_heard(p, 2 * FL_BAR);
        tap(FL_B_REC);                   /* a layer: two more */
        key_at(3 * FL_BAR + 480, top, 200);
        key_at(3 * FL_BAR + 1440, top, 200);
        tap_at(4 * FL_BAR - 60, FL_B_REC);
        run_to(4 * FL_BAR + 300);
        snprintf(what, sizeof what, "%s: the layer on it", nm[p]);
        ok(fl_seq_notes(p) == 6 && FL.tr[p].takes == 2, what, fl_seq_notes(p) * 10 + FL.tr[p].takes, 62);
        h1 = pass_heard(p, 5 * FL_BAR);
        snprintf(what, sizeof what, "%s: the layer heard", nm[p]);
        ok(h1 > h0, what, h1, h0 + 1);
        hold(FL_B_REC, 700);             /* taken back */
        snprintf(what, sizeof what, "%s: taken back, heard as before it", nm[p]);
        k = pass_heard(p, 7 * FL_BAR);
        ok(fl_seq_notes(p) == 4 && k == h0, what, k, h0);
        hold(FL_B_REC, 700);             /* brought back */
        snprintf(what, sizeof what, "%s: brought back, heard with it", nm[p]);
        k = pass_heard(p, 9 * FL_BAR);
        ok(fl_seq_notes(p) == 6 && k == h1, what, k, h1);
        tap(FL_B_REC);                   /* a layer with a key held down through REC held */
        add(when(10 * FL_BAR + 480), 0, top, 1);
        run_to(10 * FL_BAR + 600);
        hold(FL_B_REC, 700);
        key_now(top, 0);
        run_ms(200);
        snprintf(what, sizeof what, "%s: a layer taken back with a key down", nm[p]);
        ok(!FL.rec && FL.tr[p].rec == 0 && fl_seq_notes(p) == 6, what, fl_seq_notes(p), 6);
        k = pass_heard(p, 12 * FL_BAR);
        snprintf(what, sizeof what, "%s: and heard as before it", nm[p]);
        ok(k == h1, what, k, h1);
        tap(FL_B_PLAY);
        snprintf(what, sizeof what, "%s: stopped, nothing sounds", nm[p]);
        ok(left_after(8000) == 0, what, fl_eng_voices(), 0);
        fl_eng_heard = 0;
    }
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    (void)seq_test_main;
    q_top_notes();
    q_wipe_while_closing();
    q_rec_state_stays();
    q_long_notes_stop();
    q_late_close();
    q_longest_loop();
    q_count_in_overdub();
    q_undo_every_part();
    q_hostile_songs();
    q_sections_everywhere();
    if (fails)
        printf("qa: %d of %d checks FAILED\n", fails, checks);
    else
        printf("qa: all %d checks passed\n", checks);
    return fails ? 1 : 0;
}
