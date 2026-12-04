/* FMLOOP's app.c (the part that talks to the FM-1) run against a stand-in for the platform (test/stub/plat.h):
 * the keys through the 1 kHz tick, the lights, and above all the song's place in the flash: written only when the
 * song has stopped and is quiet, given up when the panel is touched, back after a restart, the older copy when the
 * newer is damaged. A host program. SPDX-License-Identifier: MIT */
#include "stub/harness.h"

static int fails, checks;

static void run(uint32_t ms) { while (ms--) ms1(); }
static void tap(int b) { st_btn |= 1u << b; run(60); st_btn &= ~(1u << b); run(60); }
static void key(int k, uint32_t ms) { st_keys |= 1u << k; run(ms); st_keys &= ~(1u << k); run(30); }
static void ok(int cond, const char *what, long got, long want)
{
    checks++;
    if (!cond) {
        fails++;
        printf("  FAIL %s: got %ld, wanted %ld\n", what, got, want);
    }
}
static void restart(void)
{
    app_host_reboot();
    st_keys = st_btn = 0;
    app_init();
    app_ui_init();
}
/* a two-bar drum loop: REC from a stop, one bar counted in, eight hits, REC again */
static void make_loop(void)
{
    int i;
    tap(B_SEL);
    tap(B_REC);
    while (FL.run != 2)
        ms1();
    for (i = 0; i < 8; i++) {
        key(i & 1 ? 4 : 0, 80);
        run(390);
    }
    tap(B_REC);                          /* on the bar line, give or take: the loop is two bars */
    while (FL.rec)
        ms1();
}

int main(void)
{
    uint32_t seq0;
    memset(st_flash, 0xFF, sizeof st_flash);
    app_tick();                          /* (the tick may run before the app is set up) */
    app_init();
    app_ui_init();
    run(300);
    printf("a new FM-1: no song in the flash\n");
    ok(!fa_sv.have, "no song found", fa_sv.have, 0);
    ok(FL.lat_ms == FA_LATENCY_MS, "the FM-1's own latency", FL.lat_ms, FA_LATENCY_MS);
    ok(st_blits >= 4, "the four bands drawn", st_blits, 4);
    run(6000);
    ok(st_erases == 0 && st_writes == 0, "an empty song is not written", st_erases + st_writes, 0);

    printf("a loop, then quiet: the song is written once\n");
    make_loop();
    ok(FL.tr[0].bars == 2, "a two-bar drum loop", FL.tr[0].bars, 2);
    ok(fl_seq_notes(0) == 8, "its eight notes", fl_seq_notes(0), 8);
    ok((st_lit_btn & (LED_PLAY_GREEN | 1u << B_PLAY)) || (st_dim_btn & LED_PLAY_GREEN), "PLAY is lit", st_lit_btn, 1);
    run(8000);
    ok(st_erases == 0, "nothing written while it plays", st_erases, 0);
    tap(B_PLAY);
    ok(FL.run == 0, "stopped", FL.run, 0);
    run(2000);
    ok(st_erases == 0, "nor right after the stop", st_erases, 0);
    run(8000);
    ok(fa_sv.saves == 1, "written once", fa_sv.saves, 1);
    ok(st_erases == 1, "one sector erased for a small song", st_erases, 1);
    ok(FL.msg == FL_MSG_SAVED, "it says so", FL.msg, FL_MSG_SAVED);
    run(20000);
    ok(fa_sv.saves == 1, "and not again while nothing changes", fa_sv.saves, 1);

    printf("off and on again: the loop is back\n");
    seq0 = fa_sv.seq;
    restart();
    ok(fa_sv.have && fa_sv.seq == seq0, "the song found", fa_sv.seq, seq0);
    ok(FL.tr[0].bars == 2 && fl_seq_notes(0) == 8, "the loop as it was", fl_seq_notes(0), 8);
    ok(FL.part == FL_DRUMS, "the chosen part too", FL.part, FL_DRUMS);
    run(10000);
    ok(fa_sv.saves == 0, "nothing to write: the flash has it", fa_sv.saves, 0);

    printf("a change, a write given up half way, then written whole to the other copy\n");
    st_enc[EN_SELECT] = 10;              /* the tempo: 130 */
    run(100);
    ok(FL.tempo == 130, "the tempo turned", FL.tempo, 130);
    while (fa_sv.state != SV_WRITE)
        ms1();
    st_keys |= 1u;                       /* a key during the write */
    run(200);
    st_keys = 0;
    ok(fa_sv.state == SV_IDLE && fa_sv.saves == 0, "the write was given up", fa_sv.state, SV_IDLE);
    {
        fa_head h;
        ok(fa_song_at(fa_sv.cur, &h) && h.seq == seq0, "the copy that counts was not touched", h.seq, seq0);
    }
    run(12000);
    ok(fa_sv.saves == 1 && fa_sv.seq == seq0 + 1u, "then written", fa_sv.seq, seq0 + 1u);
    restart();
    ok(FL.tempo == 130 && FL.tr[0].bars == 2, "the newer song after a restart", FL.tempo, 130);

    printf("the newer copy damaged: the older one counts\n");
    st_flash[fa_sv.cur + 40] ^= 0x55;
    restart();
    ok(fa_sv.have && fa_sv.seq == seq0 && FL.tempo == 120, "the older song", FL.tempo, 120);
    ok(FL.tr[0].bars == 2, "with its loop", FL.tr[0].bars, 2);

    printf("a flash that refuses: nothing breaks, it is not asked again and again\n");
    st_enc[EN_SELECT] = 5;
    st_flash_fail = 1;
    run(15000);
    ok(fa_sv.fails == 1 && fa_sv.saves == 0, "one try", fa_sv.fails, 1);
    st_flash_fail = 0;

    printf("a new song (HOME held): the empty song is written, and is there after a restart\n");
    st_btn |= 1u << B_HOME;
    run(2300);
    st_btn = 0;
    run(100);
    ok(FL.tr[0].bars == 0, "the loop is gone", FL.tr[0].bars, 0);
    run(10000);
    restart();
    ok(fa_sv.have && FL.tr[0].bars == 0, "still gone after a restart", FL.tr[0].bars, 0);

    printf("the screen reader: silent until one listens, then where things stand, then what changes\n");
    ok(st_said_n == 0, "nothing said while no reader listens", st_said_n, 0);
    st_ann_on = 1;
    run(60);
    ok(st_said_n == 1 && strstr(st_said, "FMLOOP. ") == st_said, "where things stand, once", st_said_n, 1);
    run(3000);
    ok(st_said_n == 1, "and nothing more while nothing changes", st_said_n, 1);
    st_btn |= 1u << B_ENV;
    run(40);
    st_btn = 0;
    run(60);
    ok(st_said_n == 2 && strstr(st_said, "\nBASS, ") != 0, "the part chosen", st_said_n, 2);
    st_ann_on = 0;
    run(100);

    printf("the screen: %ld frames, %.0f rows sent a frame of 240\n", frames, (double)st_rows / (double)frames);
    if (fails)
        printf("app: %d of %d checks FAILED\n", fails, checks);
    else
        printf("app: all %d checks passed\n", checks);
    return fails != 0;
}
