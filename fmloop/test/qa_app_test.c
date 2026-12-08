/* Adversarial checks of FMLOOP's app.c against the stand-in FM-1 (test/stub): the song's place in the flash after
 * another firmware has put its own code there, the power cut at every step of a write, a key from MIDI while a song
 * is being written. A host program, built by build.sh check with the sanitizers on. SPDX-License-Identifier: MIT */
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
static void make_loop(int hits)          /* a drum loop: REC from a stop, a bar counted in, the hits, REC again */
{
    int i;
    if (FL.part != FL_DRUMS)
        tap(B_SEL);
    tap(B_REC);
    while (FL.run != 2)
        ms1();
    for (i = 0; i < hits; i++) {
        key(i & 1 ? 4 : 0, 80);
        run(390);
    }
    tap(B_REC);
    while (FL.rec)
        ms1();
}
static uint32_t rnd = 2463534242u;
static uint32_t xs(void) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd; }
static uint8_t panel[4096];

/* PIKOVIBE 3.1 and later put their own code over 0x97000..0xDBFFF. Then FMLOOP is put back: it finds code where its
 * song was, and must start a new song, run, and write its own song there in time, never the panel's sector */
static void q_code_in_the_song_area(void)
{
    static uint8_t song[FL_SONG_MAX];
    fa_head h;
    uint32_t a, n;
    int round;
    printf("another firmware's code where the song was: a new song, then FMLOOP's own\n");
    for (round = 0; round < 4; round++) {
        memset(st_flash, 0xFF, sizeof st_flash);
        for (a = 0x97000u; a < 0xDC000u; a++)   /* code: anything at all */
            st_flash[a] = (uint8_t)(xs() >> 24);
        for (a = 0; a < sizeof panel; a++)
            panel[a] = st_flash[0xDC000u + a] = (uint8_t)(a * 7u);
        if (round == 1) {                /* the code happens to begin with FMLOOP's magic, its length and sum wrong */
            memcpy(st_flash + FA_SONG_A, "FLS1", 4);
            memcpy(st_flash + FA_SONG_B, "FLS1\x00\x00\x00\x00\xff\xff\x00\x00", 12);
        }
        if (round >= 2) {                /* or a heading that is whole and right over bytes that are not a song */
            n = round == 2 ? 2000u : FL_SONG_MAX;
            for (a = 0; a < n; a++)
                song[a] = (uint8_t)(xs() >> 24);
            if (round == 3)
                memcpy(song, "FLS1", 4);         /* (and even FMLOOP's own magic inside) */
            h.magic = FA_SONG_MAGIC;
            h.seq = 7u;
            h.len = n;
            h.crc = fa_crc(song, n);
            memcpy(st_flash + FA_SONG_A, &h, sizeof h);
            memcpy(st_flash + FA_SONG_A + sizeof h, song, n);
        }
        st_erases = st_writes = 0;
        restart();
        run(400);
        ok(FL.tempo >= 40 && FL.tempo <= 240 && FL.part < FL_NPART && FL.meter < FL_NMETER, "it runs, its settings in range",
           FL.tempo, 120);
        ok(fl_seq_notes(0) + fl_seq_notes(1) + fl_seq_notes(2) + fl_seq_notes(3) == 0 || round == 3,
           "a new song: no loops", fl_seq_notes(0), 0);
        run(6000);
        ok(st_erases == 0, "nothing written while nothing was made", st_erases, 0);
        make_loop(8);
        tap(B_PLAY);
        run(9000);
        ok(fa_sv.saves == 1 && fa_sv.fails == 0, "its own song written", fa_sv.saves, 1);
        ok(!memcmp(st_flash + 0xDC000u, panel, sizeof panel), "the panel's calibration untouched", 0, 0);
        restart();
        fa_song_load();                  /* (HOME held on the new song) */
        ok(fa_sv.have && FL.tr[0].bars == 2 && fl_seq_notes(0) == 8, "back after a restart", fl_seq_notes(0), 8);
        tap(B_PLAY);                     /* and it plays */
        run(3000);
        ok(FL.run == 2, "playing", FL.run, 2);
        tap(B_PLAY);
        run(200);
    }
}

/* The power cut at any moment of a write: what comes back is the song before or the song after, never a broken one
 * and never none */
static void q_power_cut_everywhere(void)
{
    static uint8_t snap[64][0xB1000 - 0x97000];
    int nsnap = 0, i, bad = 0, before = 0, after = 0, drums, bass;
    printf("the power cut at every step of a write: the song before or the song after\n");
    memset(st_flash, 0xFF, sizeof st_flash);
    restart();
    run(300);
    make_loop(4);                        /* the song before: a two-bar loop of four hits */
    tap(B_PLAY);
    run(9000);
    ok(fa_sv.saves == 1, "the song before is written", fa_sv.saves, 1);
    drums = FL.tr[0].bars;
    st_enc[EN_SELECT] = 7;               /* the song after: another tempo and a bass loop */
    run(100);
    tap(B_ENV);
    tap(B_REC);
    while (FL.run != 2)
        ms1();
    key(12, 200);
    run(1600);
    tap(B_REC);
    while (FL.rec)
        ms1();
    tap(B_PLAY);
    bass = FL.tr[1].bars;
    ok(drums >= 1 && bass >= 1 && FL.tempo == 127, "two songs to tell apart", bass, 1);
    while (fa_sv.saves < 2 && nsnap < 64) {      /* a picture of the flash after every step of the write */
        uint8_t st = fa_sv.state;
        ms1();
        if (fa_sv.state != st || st != SV_IDLE)
            memcpy(snap[nsnap++], st_flash + 0x97000, sizeof snap[0]);
    }
    ok(fa_sv.saves == 2, "the song after is written", fa_sv.saves, 2);
    for (i = 0; i < nsnap; i++) {
        memcpy(st_flash + 0x97000, snap[i], sizeof snap[0]);
        restart();
        fa_song_load();
        if (FL.tempo == 120 && FL.tr[0].bars == drums && FL.tr[1].bars == 0)
            before++;
        else if (FL.tempo == 127 && FL.tr[0].bars == drums && FL.tr[1].bars == bass)
            after++;
        else {
            bad++;
            if (bad < 4)
                printf("    moment %d: tempo %d, drums %d bars, bass %d bars\n", i, FL.tempo, FL.tr[0].bars, FL.tr[1].bars);
        }
    }
    printf("  %d moments: the song before %d times, the song after %d times\n", nsnap, before, after);
    ok(nsnap >= 4 && bad == 0, "never a broken song, never none", bad, 0);
}

/* A keyboard on USB or the MIDI jack plays the keys (fl_seq_key from the audio interrupt) while the song is being
 * written: the write is given up as for a key of the FM-1's own, since an erase silences the sound */
static void q_midi_during_a_write(void)
{
    long e0;
    printf("a key from MIDI while the song is written: the write waits\n");
    memset(st_flash, 0xFF, sizeof st_flash);
    restart();
    run(300);
    make_loop(4);
    tap(B_PLAY);
    while (fa_sv.state != SV_WRITE)
        ms1();
    fl_seq_key(12, 1, st_ms);            /* (as app_render hands on a note from MIDI) */
    run(40);
    e0 = st_erases;
    ok(fa_sv.state == SV_IDLE && fa_sv.saves == 0, "the write given up while the note is held", fa_sv.saves, 0);
    run(2000);
    ok(st_erases == e0 && fa_sv.saves == 0, "nothing erased while it sounds", st_erases - e0, 0);
    fl_seq_key(12, 0, st_ms);
    run(12000);
    ok(fa_sv.saves == 1, "written once all is quiet again", fa_sv.saves, 1);
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    memset(st_flash, 0xFF, sizeof st_flash);
    q_code_in_the_song_area();
    q_power_cut_everywhere();
    q_midi_during_a_write();
    if (fails)
        printf("qa app: %d of %d checks FAILED\n", fails, checks);
    else
        printf("qa app: all %d checks passed\n", checks);
    return fails != 0;
}
