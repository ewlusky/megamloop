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
static char bn_lines[8][64];             /* the bench's lines, as the development readout would send them */
static int bn_n, bn_long;
static void bn_line(const char *t)
{
    if (strlen(t) > 40u)
        bn_long++;
    if (bn_n < 8)
        snprintf(bn_lines[bn_n++], sizeof bn_lines[0], "%s", t);
}
static void restart(void)
{
    app_host_reboot();
    st_keys = st_btn = 0;
    app_init();
    app_ui_init();
}
static void home_held(void)              /* HOME held two seconds: a new song, or, with no loops, the kept one back */
{
    st_btn |= 1u << B_HOME;
    run(2300);
    st_btn = 0;
    run(100);
}
static long gold_hint(void)              /* the stage's third line of words in gold (FL_COL_GOLD): HOME HELD: YOUR LAST SONG */
{
    long n = 0;
    int i;
    for (i = 50 * 240; i < 62 * 240; i++)
        n += st_screen[i] == 0xFE8Cu;
    return n;
}
static void restart_back(void)           /* off and on, and the song left brought back */
{
    restart();
    run(50);
    home_held();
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

/* the first effect key made this effect and locked, as by hand: FX held, the key, SELECT round the pool, KNOB 4 right */
static void lock(int type)
{
    int i;
    st_btn |= 1u << B_FX;
    run(60);
    st_keys |= 1u;
    run(60);
    for (i = 0; i < FL_NFXT && FL.fx_slot[0].type != type; i++) {
        st_enc[EN_SELECT] = 1;
        run(20);
    }
    st_enc[EN_K4] = 1;
    run(20);
    st_keys = 0;
    run(20);
    st_btn = 0;
    run(60);
}
static double loudest(uint32_t ms)       /* of the next so many milliseconds, in dB */
{
    st_peak = 0.0f;
    run(ms);
    return 20.0 * log10((double)st_peak + 1e-10);
}

static double sp_lo, sp_all, sp_side; /* the speaker's voice: energy under ~150 Hz, all of it, left minus right */
static float sp_lp[3];
static long sp_n;
static void sp_block(const int32_t *lr, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float l = (float)lr[2u * i] * (1.0f / 8388000.0f), r = (float)lr[2u * i + 1u] * (1.0f / 8388000.0f);
        sp_lp[0] += 0.0211f * (l - sp_lp[0]);    /* (three one-pole low-passes at 150 Hz: 18 dB an octave) */
        sp_lp[1] += 0.0211f * (sp_lp[0] - sp_lp[1]);
        sp_lp[2] += 0.0211f * (sp_lp[1] - sp_lp[2]);
        sp_lo += (double)sp_lp[2] * sp_lp[2];
        sp_all += (double)l * l;
        sp_side += (double)(l - r) * (l - r);
        sp_n++;
    }
}
static void sp_measure(uint32_t ms)
{
    sp_lo = sp_all = sp_side = 0.0;
    sp_n = 0;
    st_block = sp_block;
    run(ms);
    st_block = 0;
}
static int held_voices(void)             /* the synth's voices a note holds (not those ringing out) */
{
    int i, n = 0, p, k;
    uint32_t id;
    float v;
    for (i = 0; i < fl_eng_nvoice(); i++)
        n += fl_eng_voice(i, &p, &k, &id, &v);
    return n;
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

    printf("off and on again: a new song; HOME held brings the loop back\n");
    seq0 = fa_sv.seq;
    restart();
    run(50);
    ok(fa_sv.have && fa_sv.seq == seq0, "the song found", fa_sv.seq, seq0);
    ok(FL.tr[0].bars == 0 && FL.part == FL_LEAD && FL.tempo == 120, "but a new song plays: nothing left on the parts",
       FL.tr[0].bars, 0);
    ok(FL.last_song == 1, "and the screen says HOME held brings the last one", FL.last_song, 1);
    seq0 = (uint32_t)st_erases;
    run(8000);
    ok(st_erases == (long)seq0 && fa_sv.saves == 0, "the new song, with nothing in it, is not written over it", st_erases, (long)seq0);
    seq0 = fa_sv.seq;
    home_held();
    ok(FL.tr[0].bars == 2 && fl_seq_notes(0) == 8, "HOME held: the loop as it was", fl_seq_notes(0), 8);
    ok(FL.msg == FL_MSG_LASTBACK, "it says so", FL.msg, FL_MSG_LASTBACK);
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
    restart_back();
    ok(FL.tempo == 130 && FL.tr[0].bars == 2, "the newer song after a restart", FL.tempo, 130);

    printf("the newer copy damaged: the older one counts\n");
    st_flash[fa_sv.cur + 40] ^= 0x55;
    restart_back();
    ok(fa_sv.have && fa_sv.seq == seq0 && FL.tempo == 120, "the older song", FL.tempo, 120);
    ok(FL.tr[0].bars == 2, "with its loop", FL.tr[0].bars, 2);

    printf("a flash that refuses: nothing breaks, it is not asked again and again\n");
    st_enc[EN_SELECT] = 5;
    st_flash_fail = 1;
    run(15000);
    ok(fa_sv.fails == 1 && fa_sv.saves == 0, "one try", fa_sv.fails, 1);
    st_flash_fail = 0;

    printf("a new song (HOME held): not written; HOME held again brings the song back\n");
    home_held();
    ok(FL.tr[0].bars == 0, "the loop is gone", FL.tr[0].bars, 0);
    seq0 = fa_sv.saves;
    run(10000);
    ok(fa_sv.saves == seq0, "a song with no loops is not written", fa_sv.saves, seq0);
    home_held();
    ok(FL.tr[0].bars == 2, "HOME held again: the song kept, back", FL.tr[0].bars, 2);
    home_held();
    ok(FL.tr[0].bars == 0, "and once more: a new song", FL.tr[0].bars, 0);

    printf("a song that version 1.1 left in its second place: found, and not written over while it counts\n");
    {
        static uint8_t old[FL_SONG_MAX];
        fa_head h;
        uint32_t n;
        make_loop();
        tap(B_PLAY);
        n = (uint32_t)fl_seq_save(old, (int)sizeof old) - 8u;   /* (without the sections' block: as 1.1 wrote it) */
        h.magic = FA_SONG_MAGIC;
        h.seq = fa_sv.seq + 5u;
        h.len = n;
        h.crc = fa_crc(old, n);
        memcpy(st_flash + FA_SONG_OLD_B, &h, sizeof h);
        memcpy(st_flash + FA_SONG_OLD_B + sizeof h, old, n);
        st_btn |= 1u << B_HOME;          /* (what is in RAM now is not what is found) */
        run(2300);
        st_btn = 0;
        restart_back();
        ok(fa_sv.have && fa_sv.cur == FA_SONG_OLD_B, "found where 1.1 kept it", fa_sv.cur, FA_SONG_OLD_B);
        ok(FL.tr[0].bars == 2 && FL.sec == 0 && FL.sec_own == 1, "its loop, in section A", FL.tr[0].bars, 2);
        st_enc[EN_SELECT] = 3;
        run(12000);
        ok(fa_sv.saves == 1 && fa_sv.cur == FA_SONG_B, "the next write goes beside it", fa_sv.cur, FA_SONG_B);
        ok(fa_song_at(FA_SONG_OLD_B, &h), "and the old copy was whole all the while", 0, 0);
        st_enc[EN_SELECT] = 3;
        run(12000);
        ok(fa_sv.saves == 2 && fa_sv.cur == FA_SONG_A, "the one after that to the first place", fa_sv.cur, FA_SONG_A);
        restart_back();
        ok(fa_sv.cur == FA_SONG_A && FL.tr[0].bars == 2, "the newest counts after a restart", fa_sv.cur, FA_SONG_A);
        restart();                       /* (a new song again for what follows) */
    }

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
    st_btn |= 1u << B_GLO;               /* the setup page: its load, voices and late blocks are said too */
    run(40);
    st_btn = 0;
    run(100);
    st_cpu_pct = 31;
    st_said[0] = 0;
    st_ann_where = 1;
    run(60);
    ok(strstr(st_said, "SETUP. LOAD 31 PERCENT, 0 VOICES, 0 LATE BLOCKS. KEY C") != 0, "the setup page's load said", st_said_n, 0);
    st_btn |= 1u << B_GLO;
    run(40);
    st_btn = 0;
    st_ann_on = 0;
    run(100);

    printf("the bench: what the development readout is told\n");
    app_log(bn_line);                    /* (the first readout ends what was counted since the start) */
    bn_n = 0;
    run(1000);                           /* a second of blocks: 172 or 173 of them, each 700 us by the stand-in's timer */
    app_log(bn_line);
    ok(bn_n == 6 && !bn_long, "six lines, none over 40 characters", bn_n, 6);
    ok(strstr(bn_lines[0], "fmloop") == bn_lines[0] && strstr(bn_lines[0], " load 31 peak 31") != 0, "the load", 0, 0);
    ok(strstr(bn_lines[1], "block us avg 700 max 700 n 17") == bn_lines[1], "a block's making", 0, 0);
    ok(!strcmp(bn_lines[2], "gap us min 1400 max 1400"), "from block to block", 0, 0);
    ok(!strcmp(bn_lines[3], "voices 0 peak 0 late 0 over 0"), "voices and late blocks", 0, 0);
    ok(!strcmp(bn_lines[4], "cores 2 cap 19 off 0 bad 0 stack 1024"), "the second core", 0, 0);
    ok(strstr(bn_lines[5], "song saves ") == bn_lines[5] && strstr(bn_lines[5], " run 0 lat 14") != 0, "the song's writes", 0, 0);
    app_overload();                      /* (2.0) a block that took too long: a voice fewer, back when there is room */
    app_overload();
    ok(fl_eng_voice_cap_now() == 17, "two late blocks: two voices fewer may sound", fl_eng_voice_cap_now(), 17);
    st_cpu_pct = 80;
    run(3500);
    ok(fl_eng_voice_cap_now() == 17, "none back while the load is high", fl_eng_voice_cap_now(), 17);
    st_cpu_pct = 31;
    run(6500);
    ok(fl_eng_voice_cap_now() == 19, "one back every 3 s once it is low", fl_eng_voice_cap_now(), 19);
    fa_over_n = 0;
    st_jack = 1;                         /* (2.0) the stereo: all of it in headphones, none on the speaker */
    run(50);
    ok(fl_eng_width_now() == 1.0f, "headphones in: the full width", (long)(fl_eng_width_now() * 100), 100);
    st_jack = 0;
    run(50);
    ok(fl_eng_width_now() == 0.0f, "the speaker: the mix as 1.9 had it", (long)(fl_eng_width_now() * 100), 0);
    st_jack = -1;
    run(50);
    ok(fl_eng_width_now() == 1.0f, "the jack not read yet: the full width", (long)(fl_eng_width_now() * 100), 100);
    if (fails)
        for (bn_long = 0; bn_long < bn_n; bn_long++)
            printf("    %s\n", bn_lines[bn_long]);

    printf("the user arps: kept with ARP held and SAVE, written when quiet, back after a restart, the older if damaged\n");
    {
        fa_head h;
        uint32_t e0;
        restart();
        run(50);
        ok(!fa_bk.have && !fl_bank[0].used, "none yet", fa_bk.have, 0);
        while (FL.part != FL_LEAD)
            tap(B_EDIT);
        st_btn |= 1u << B_ARP;
        run(400);
        st_enc[EN_SELECT] = 1;           /* the lead's ARP */
        run(30);
        tap(B_SAVE);
        st_btn |= 1u << B_ARP;           /* (tap let ARP go too) */
        run(30);
        st_btn = 0;
        run(60);
        ok(fl_bank[0].used && FL.msg == FL_MSG_ARPKEPT, "U1 kept", fl_bank[0].used, 1);
        e0 = (uint32_t)st_erases;
        run(1000);
        ok(fa_bk.saves == 0, "not written while the panel was just touched", fa_bk.saves, 0);
        run(6000);
        ok(fa_bk.saves == 1 && fa_bk.cur == FA_BANK_A && st_erases == (long)e0 + 1, "then written, one sector", st_erases, (long)e0 + 1);
        run(6000);
        ok(fa_bk.saves == 1, "and not again", fa_bk.saves, 1);
        ok(fa_song_at(FA_SONG_A, &h) || fa_song_at(FA_SONG_B, &h), "the song's copies untouched", 0, 0);
        restart();
        run(50);
        ok(fa_bk.have && fl_bank[0].used && fl_bank[0].base == FL_LS_ARP, "after a restart: U1 is there", fl_bank[0].base, FL_LS_ARP);
        fl_bank[1] = fl_bank[0];         /* (a second slot, as ARP held and SAVE would) */
        fl_bank_gen++;
        run(6000);
        ok(fa_bk.saves == 1 && fa_bk.cur == FA_BANK_B, "a change: written to the other copy", fa_bk.cur, FA_BANK_B);
        st_flash[FA_BANK_B + 30] ^= 0x55;
        restart();
        run(50);
        ok(fa_bk.cur == FA_BANK_A && fl_bank[0].used && !fl_bank[1].used, "the newer damaged: the older counts", fa_bk.cur, FA_BANK_A);
        {                                /* a newer whole bank that a later version wrote: not read, but numbered after */
            static uint8_t later[FL_BANK_MAX];
            fl_uslot u1 = fl_bank[0];
            uint32_t n = (uint32_t)fl_seq_bank_save(later, (int)sizeof later);
            later[2] = 2;
            h.magic = FA_BANK_MAGIC;
            h.seq = fa_bk.seq + 5u;
            h.len = n;
            h.crc = fa_crc(later, n);
            memcpy(st_flash + FA_BANK_B, &h, sizeof h);
            memcpy(st_flash + FA_BANK_B + sizeof h, later, n);
            restart();
            run(50);
            ok(fa_bk.cur == FA_BANK_B && !fl_bank[0].used, "a later version's bank, the newest: not read", fa_bk.cur, FA_BANK_B);
            fl_bank[0] = u1;             /* (U1 kept again) */
            fl_bank_gen++;
            run(6000);
            ok(fa_bk.saves == 1 && fa_bk.cur == FA_BANK_A && fa_bk.seq == h.seq + 1u, "written beside it, numbered after it",
               (long)fa_bk.seq, (long)h.seq + 1);
            restart();
            run(50);
            ok(fa_bk.cur == FA_BANK_A && fl_bank[0].used, "so it counts after a restart", fa_bk.cur, FA_BANK_A);
        }
    }

    printf("written only when all is quiet: not while the echo rings on, nor while a latched arp plays\n");
    {
        long e0;
        int t, hush = 0, hush_at = -1;
        restart();
        run(50);
        make_loop();
        st_btn |= 1u << B_FX;            /* the ECHO key (the fourteenth white key) locked, its FEEDBACK at the top */
        run(60);
        st_keys |= 1u << 23;
        run(60);
        st_enc[EN_K2] = 40;
        run(30);
        st_enc[EN_K4] = 1;
        run(30);
        st_keys = st_btn = 0;
        run(2000);
        ok(FL.fx_latch == 1u << 13, "the ECHO key locked", FL.fx_latch, 1 << 13);
        tap(B_PLAY);
        e0 = st_erases;
        run(15000);
        ok(st_erases == e0 && fa_sv.saves == 0, "stopped, no voice, but its repeats ring: not written", st_erases - e0, 0);
        ok(fl_eng_voices() == 0 && fl_eng_loud() > 0.001f, "(no voice, and they still ring)", (long)(fl_eng_loud() * 1e6), 1000);
        tap(B_HOME);                     /* every lock let go: the echo is the song's again, and dies away */
        for (t = 0; t < 30000 && st_erases == e0; t++) {
            st_peak = 0;
            ms1();
            hush = st_peak < 0.001f ? hush + 1 : 0;
            hush_at = hush;
        }
        ok(st_erases > e0, "then written", st_erases - e0, 1);
        ok(hush_at >= 400, "under -60 dBFS for half a second before the erase (ms)", hush_at, 400);

        e0 = st_erases;
        while (FL.part != FL_LEAD)       /* the lead's ARP at its slowest, the shortest GATE, three keys latched */
            tap(B_EDIT);
        st_btn |= 1u << B_ARP;
        run(400);
        st_enc[EN_SELECT] = 1;
        run(30);
        st_enc[EN_K2] = -20;
        run(30);
        st_enc[EN_PRESET] = 1;
        run(30);
        st_enc[EN_K1] = -20;
        run(30);
        st_btn = 0;
        run(100);
        st_keys = 1u << 0 | 1u << 4 | 1u << 7;
        run(200);
        tap(B_ARP);
        st_keys = 0;
        run(200);
        ok(FL.latch == 1 && FL.run == 0, "latched, the song stopped", FL.latch, 1);
        run(15000);
        ok(st_erases == e0, "the arp plays on by itself: nothing written in its gaps", st_erases - e0, 0);
        tap(B_HOME);                     /* HOME: what was latched goes */
        hush = hush_at = 0;
        for (t = 0; t < 30000 && st_erases == e0; t++) {
            st_peak = 0;
            ms1();
            hush = st_peak < 0.001f ? hush + 1 : 0;
            hush_at = hush;
        }
        ok(FL.latch == 0 && st_erases > e0, "let go: then written", st_erases - e0, 1);
        ok(hush_at >= 400, "quiet for half a second before it (ms)", hush_at, 400);
    }

    printf("HOME held brings the last song back: the screen shows LAST SONG BACK and the reader says it\n");
    restart();
    run(50);
    st_ann_on = 1;
    run(100);
    st_said[0] = 0;
    home_held();
    ok(FL.tr[0].bars > 0 && FL.msg == FL_MSG_LASTBACK, "the song back", FL.msg, FL_MSG_LASTBACK);
    ok(FL.msg_ms != 0 && FL.now_ms - FL.msg_ms < 1100u, "its word stamped now, so the screen shows it", (long)(FL.now_ms - FL.msg_ms), 0);
    ok(strstr(st_said, "LAST SONG BACK") != 0, "and the reader says it", st_said_n, 0);
    st_ann_on = 0;
    run(100);

    printf("the sound that plays with its knobs turned: brought back with HOME held, not written again\n");
    {
        int k;
        restart();
        run(50);
        make_loop();
        while (FL.part != FL_LEAD)
            tap(B_EDIT);
        for (k = 0; k < 4; k++) {
            st_enc[EN_K1 + k] = k & 1 ? -3 : 3;
            run(30);
        }
        tap(B_PLAY);
        run(12000);
        ok(fa_sv.saves == 1, "written", fa_sv.saves, 1);
        restart();
        run(50);
        home_held();
        ok(FL.tr[0].bars == 2, "back", FL.tr[0].bars, 2);
        run(12000);
        ok(fa_sv.saves == 0, "the same song: nothing to write", fa_sv.saves, 0);
    }

    printf("HOME HELD: YOUR LAST SONG shown while HOME held would bring it, not in an empty section of a song with loops\n");
    {
        restart();
        run(1500);
        ok(FL.last_song && gold_hint() > 0, "a new song: the hint", gold_hint(), 1);
        home_held();
        st_btn |= 1u << B_SEQ;           /* to section B (stopped: at once), then its drum loop wiped: B empty, A not */
        run(80);
        st_btn |= 1u << B_ENV;
        run(80);
        st_btn = 0;
        run(80);
        st_btn |= 1u << B_SEL;
        run(900);
        st_btn = 0;
        run(1500);
        ok(FL.sec == 1 && !FL.tr[0].bars && fl_seq_has_loops() && FL.last_song, "(in B, empty; A has its loop)", FL.sec, 1);
        ok(gold_hint() == 0, "no hint: HOME held here is a new song", gold_hint(), 0);
    }

    printf("SPACE heard: the space PRESETS chose, the row SELECT chose, and first what the page is for\n");
    {
        size_t len;
        int i;
        restart();
        run(50);
        st_ann_on = 1;
        run(100);
        for (i = 0; i < 6 && FL.setup != 3; i++)
            tap(B_GLO);
        run(300);
        ok(FL.setup == 3 && strstr(st_said, "\nSPACE AS MADE. ECHO AND ROOM: ECHO TIME ") != 0, "the page: its space, the row the knobs turn",
           FL.setup, 3);
        st_said[0] = 0;
        st_enc[EN_PRESET] = 1;
        run(400);
        ok(!strcmp(st_said, "SPACE SLAPBACK\n"), "PRESETS: the space", st_said_n, 0);
        st_said[0] = 0;
        st_enc[EN_SELECT] = 1;
        run(400);
        ok(strstr(st_said, "TONE AND MOTION: ECHO TONE ") == st_said && strstr(st_said, ", ROOM TONE "), "SELECT: the row, its four",
           st_said_n, 0);
        st_said[0] = 0;
        st_enc[EN_K2] = 1;
        run(400);
        ok(strstr(st_said, "WOBBLE ") == st_said && !strchr(st_said, ','), "a knob: its value", st_said_n, 0);
        st_enc[EN_SELECT] = 2;
        run(400);
        st_said[0] = 0;
        st_ann_where = 1;
        run(60);
        len = strcspn(st_said, "\n");
        ok(strstr(st_said, "FMLOOP. SPACE OWN. ROOM SENDS: DRUMS ROOM ") == st_said, "where things stand: the space, the row first",
           st_said_n, 0);
        ok(strstr(st_said, ". ECHO AND ROOM: ECHO TIME ") && strstr(st_said, ". TONE AND MOTION: ECHO TONE "), "then the rest of its eight",
           st_said_n, 0);
        ok(len > 199 && len <= 240 && st_said[len - 1] != ' ', "as much as a SAY holds, to a word", (long)len, 240);
        if (fails)
            printf("    %s", st_said);
        st_ann_on = 0;
        run(100);
    }

    printf("MIDI out (2.2): the band as heard, on its channels, the clock, START and STOP, every note let go\n");
    {
        static int8_t on[16][128];
        int i, starts = 0, stops = 0, clocks = 0, bad = 0, hung = 0, gap_min = 99, gap_max = 0, last = -1, ch_seen = 0;
        int kicks = 0, kick_off_grid = 0, since = -1, echo_voices, key_voices;
        restart();
        run(100);
        st_mout_n = 0;
        run(2000);                       /* stopped: the clock goes on, at 120, 48 ticks a second */
        for (i = 0; i < st_mout_n; i++)
            clocks += (st_mout[i] >> 8 & 0xFFu) == 0xF8u;
        ok(clocks >= 94 && clocks <= 98, "stopped: the clock at the tempo", clocks, 96);
        ok(st_mout_n == clocks, "and nothing else", st_mout_n, clocks);
        st_mout_n = 0;
        tap(B_PLAY);
        run(8000 - 120);                 /* four bars */
        tap(B_PLAY);
        run(600);
        memset(on, 0, sizeof on);
        for (i = 0, clocks = 0; i < st_mout_n; i++) {
            uint32_t m = st_mout[i], st = m >> 8 & 0xFFu, n = m >> 16 & 0x7Fu, v = m >> 24;
            if (st == 0xF8u) {
                int t = (int)st_mout_ms[i];
                if (last >= 0 && starts && !stops) {
                    gap_min = t - last < gap_min ? t - last : gap_min;
                    gap_max = t - last > gap_max ? t - last : gap_max;
                }
                last = t;
                clocks++;
                if (since >= 0)
                    since++;
            } else if (st == 0xFAu) {
                starts++;
                since = 0;
                last = -1;               /* (from its START: the free clock's tick before it may be close) */
                ok(i + 1 < st_mout_n && (st_mout[i + 1] >> 8 & 0xFFu) == 0xF8u && st_mout_ms[i + 1] == st_mout_ms[i],
                   "START, and the clock's tick on the one with it", i, 0);
            } else if (st == 0xFCu)
                stops++;
            else if ((st & 0xF0u) == 0x90u && v) {
                ch_seen |= 1 << (st & 15u);
                if (on[st & 15u][n])
                    bad++;               /* (on twice without an off between) */
                on[st & 15u][n] = 1;
                if (st == 0x99u && n == 36u) {
                    kicks++;
                    kick_off_grid += since < 1 || (since - 1) % 24 != 0;   /* (on a beat: the tick on the one is 1) */
                }
            } else if ((st & 0xF0u) == 0x80u) {
                if (!on[st & 15u][n])
                    bad++;               /* (an off for a note not on) */
                on[st & 15u][n] = 0;
            } else
                bad++;
        }
        for (i = 0; i < 16 * 128; i++)
            hung += on[i >> 7][i & 127];
        ok(starts == 1 && stops == 1, "one START, one STOP", starts * 10 + stops, 11);
        ok(ch_seen == (1 << 9 | 1 << 1 | 1 << 2), "the drums on 10, the bass on 2, the chords on 3", ch_seen, 1 << 9 | 1 << 1 | 1 << 2);
        ok(kicks >= 4 && !kick_off_grid, "each kick on a beat of the clock", kick_off_grid, 0);
        ok(gap_min >= 19 && gap_max <= 22, "the clock's ticks 20.8 ms apart, to a millisecond (not in a block's bursts)",
           gap_max * 100 + gap_min, 2119);
        ok(!bad && !hung, "every note on let go once, nothing else", bad * 1000 + hung, 0);
        ok(fa_mo_owe == 0, "the computer holds nothing", (long)fa_mo_owe, 0);
        printf("    (%d messages, %d clock ticks, %d kicks, ticks %d to %d ms apart)\n", st_mout_n, clocks, kicks, gap_min, gap_max);

        st_mout_n = 0;                   /* a key played by hand: the lead, on 4 */
        key(14, 300);
        run(200);
        for (i = 0, ch_seen = 0; i < st_mout_n; i++)
            if ((st_mout[i] >> 8 & 0xF0u) == 0x90u)
                ch_seen |= 1 << (st_mout[i] >> 8 & 15u);
        ok(ch_seen == 1 << 3, "a key: the lead, on 4", ch_seen, 1 << 3);
        ok(fa_mo_owe == 0, "let go", (long)fa_mo_owe, 0);
        run(3000);                       /* (all of it rung out) */

        st_midi_port[0] = PORT_USB;      /* the band's own notes coming back from a DAW: not the keys */
        st_midi[0] = 0x09u | 0x92u << 8 | 60u << 16 | 100u << 24;
        st_midi_n = 1;
        run(200);
        echo_voices = held_voices();
        st_midi_port[0] = PORT_USB;
        st_midi[0] = 0x08u | 0x82u << 8 | 60u << 16;
        st_midi_n = 1;
        run(300);
        st_midi_port[0] = PORT_USB;      /* a keyboard on 1: the keys */
        st_midi[0] = 0x09u | 0x90u << 8 | 60u << 16 | 100u << 24;
        st_midi_n = 1;
        run(200);
        key_voices = held_voices();
        st_midi_port[0] = PORT_USB;
        st_midi[0] = 0x08u | 0x80u << 8 | 60u << 16;
        st_midi_n = 1;
        run(400);
        ok(echo_voices == 0 && key_voices >= 1, "a note on 3 from the computer is MIDI out's echo; on 1, a key",
           echo_voices * 10 + key_voices, 1);

        st_mroom = 0;                    /* no computer: nothing read, nothing sent */
        st_mout_n = 0;
        tap(B_PLAY);
        run(2000);
        ok(st_mout_n == 0 && fa_mo_owe == 0, "no computer: nothing", st_mout_n, 0);
        st_mroom = 64;                   /* one comes, the song under way: its notes from now, no START */
        st_mlink++;
        run(2000);
        for (i = 0, starts = 0, clocks = 0, ch_seen = 0; i < st_mout_n; i++) {
            uint32_t st = st_mout[i] >> 8 & 0xFFu;
            starts += st == 0xFAu;
            clocks += st == 0xF8u;
            if ((st & 0xF0u) == 0x90u)
                ch_seen |= 1 << (st & 15u);
        }
        ok(!starts && clocks >= 94 && ch_seen == (1 << 9 | 1 << 1 | 1 << 2), "a computer mid-song: the clock and the notes, no START",
           starts * 1000 + clocks, 96);
        tap(B_PLAY);
        run(600);
        ok(fa_mo_owe == 0, "stopped: all let go", (long)fa_mo_owe, 0);
        st_mroom = 3;                    /* the queue nearly full: a note on only with room for the offs owed */
        st_mout_n = 0;
        tap(B_PLAY);
        run(3000);
        tap(B_PLAY);
        run(600);
        memset(on, 0, sizeof on);
        for (i = 0, bad = 0, hung = 0; i < st_mout_n; i++) {
            uint32_t m = st_mout[i], st = m >> 8 & 0xFFu, n = m >> 16 & 0x7Fu;
            if ((st & 0xF0u) == 0x90u) {
                bad += on[st & 15u][n];
                on[st & 15u][n] = 1;
            } else if ((st & 0xF0u) == 0x80u) {
                bad += !on[st & 15u][n];
                on[st & 15u][n] = 0;
            }
        }
        for (i = 0; i < 16 * 128; i++)
            hung += on[i >> 7][i & 127];
        ok(!bad && !hung && fa_mo_owe == 0, "little room: fewer notes, none left on", bad * 1000 + hung, 0);
        st_mroom = 64;
    }

    printf("MIDI out (2.5.1): a song brought back with a computer listening: the clock goes on as it was (before, the\n"
           "new song's clock, begun again at nothing, was taken for one gone all the way round: twenty-six million ticks\n"
           "to send, and the FM-1 stood still for five seconds)\n");
    {
        int i, clocks = 0;
        restart();
        run(3000);
        ok(FL.last_song == 1, "a song is kept", FL.last_song, 1);
        st_mout_n = 0;
        home_held();                     /* 2,400 ms at 120: 115 ticks */
        for (i = 0; i < st_mout_n; i++)
            clocks += (st_mout[i] >> 8 & 0xFFu) == 0xF8u;
        ok(FL.msg == FL_MSG_LASTBACK, "HOME held: the song back", FL.msg, FL_MSG_LASTBACK);
        ok(clocks >= 112 && clocks <= 118, "the clock at the tempo across it: no burst of ticks", clocks, 115);
        ok(st_mout_n == clocks, "and nothing else sent", st_mout_n, clocks);
    }

    printf("the speaker's voice (2.2): the jack empty, the sound under 270 Hz out, limited only where MASTER would clip;\n"
           "headphones and a USB recording as 2.1 made them\n");
    {
        double lo_hp, all_hp, lo_sp, all_sp;
        uint32_t m = st_master;
        restart();
        st_jack = 1;
        run(100);
        st_master = 4096;
        tap(B_PLAY);
        run(1000);
        sp_measure(4000);
        lo_hp = sp_lo;
        all_hp = sp_all;
        ok(!fl_spk_on(), "headphones: no voice (the render as 2.1 made it)", fl_spk_on(), 0);
        st_jack = 0;
        run(300);
        ok(fl_spk_on() && fl_spk_mix() == 1.0f, "the jack empty: the voice, all of it (one pass a block)", (long)(fl_spk_mix() * 100), 100);
        st_peak = 0.0f;
        sp_measure(4000);
        lo_sp = sp_lo;
        all_sp = sp_all;
        printf("    (under 150 Hz: %.1f%% of it in headphones, %.1f%% on the speaker; the whole %.1f dB; peak %.3f)\n",
               100.0 * lo_hp / all_hp, 100.0 * lo_sp / all_sp, 10.0 * log10(all_sp / all_hp), (double)st_peak);
        ok(lo_sp / all_sp < 0.25 * lo_hp / all_hp, "the bass the speaker cannot play taken out", (long)(1000 * lo_sp / all_sp),
           (long)(250 * lo_hp / all_hp));
        ok(st_peak <= 0.891f * 8388000.0f / 8388608.0f, "full MASTER: no sample over -1 dB (the limiter)", (long)(st_peak * 1000),
           891);
        ok(sp_side < 1e-6 * sp_all, "one channel's sound on both (the speaker plays the left)", (long)(1e9 * sp_side / sp_all), 0);
        st_usb_rec = 1;                  /* a computer records: the sound as it is */
        run(300);
        ok(!fl_spk_on(), "a USB recording: no voice", fl_spk_on(), 0);
        st_usb_rec = 0;
        st_master = 1024;                /* a quarter: the voice's +7 dB, nothing limited */
        run(300);
        st_peak = 0.0f;
        sp_measure(4000);
        ok(fl_spk_on() && st_peak > 0.891f * 0.25f, "at a quarter: louder than the mix's own peak there, not limited to it",
           (long)(st_peak * 1000), 223);
        tap(B_PLAY);
        st_master = m;
        st_jack = 0;
    }

    printf("every effect locked: STOP is silence, PLAY is music (after 2.5.1; before, the last beat played on under REPEAT,\n"
           "BOUNCE and SCRATCH, BUILD hissed, and PLAY held the silence from before it)\n");
    {
        int e, loud = 0, dumb = 0, first = 0, stuck;
        st_jack = 1;
        for (e = 0; e < FL_NFXT; e++) {
            double stop, go, on, before;
            restart();
            run(50);
            tap(B_PLAY);
            run(1500);
            lock(e);
            run(1200);
            ok(FL.run == 2 && FL.fx_latch == 1u && FL.fx_slot[0].type == e, "playing, the effect locked", FL.fx_slot[0].type, e);
            tap(B_PLAY);
            run(e == FL_FX_ECHO ? 10000 : 5000);         /* (ECHO's repeats die away: 16 dB in five seconds, as it comes) */
            stop = loudest(500);
            tap(B_PLAY);
            go = loudest(1000);
            on = loudest(2500);
            tap(B_PLAY);
            restart();                   /* locked before anything has played */
            run(50);
            lock(e);
            before = loudest(500);
            tap(B_PLAY);
            if (stop > -60.0 || go < -30.0 || (on < -30.0 && e != FL_FX_STOP) || before > -60.0 || loudest(3000) < -30.0)
                printf("    %s: %.0f dB after STOP; PLAY: %.0f dB, then %.0f; locked first: %.0f dB before PLAY\n",
                       fl_eng_fx_name(e), stop, go, on, before);
            loud += stop > -60.0;
            dumb += go < -30.0 || (on < -30.0 && e != FL_FX_STOP);
            first += before > -60.0 || st_peak < 0.03f;
            tap(B_PLAY);
        }
        ok(!loud, "STOP is silence, whichever effect is locked (those it is not with)", loud, 0);
        ok(!dumb, "and PLAY is music at once (those it is not with)", dumb, 0);
        ok(!first, "locked before the first PLAY: silence, then music (those it is not so with)", first, 0);

        restart();                       /* another song in place of this one: what was locked is off in the engine too */
        run(50);
        make_loop();
        tap(B_PLAY);
        run(12000);
        ok(fa_sv.saves == 1, "a song kept", fa_sv.saves, 1);
        restart();
        run(50);
        lock(FL_FX_CRUSH);
        stuck = (int)fl_eng_fx_mask();
        home_held();
        ok(stuck == 1 << FL_FX_CRUSH && FL.msg == FL_MSG_LASTBACK && fl_eng_fx_mask() == 0 && FL.fx_latch == 0,
           "CRUSH locked, then LAST SONG BACK: no effect is left on (it stayed for good, whatever HOME was asked)",
           (long)fl_eng_fx_mask(), 0);
        st_jack = 0;
    }

    printf("the computer's files (2.2): the song and the arps read as the flash has them, written back whole or not at all\n");
    {
        static uint8_t a[FL_SONG_MAX], b[FL_SONG_MAX], buf[FL_SONG_MAX];
        plat_file_info_t fi;
        uint32_t na, nb, off, crc, cur0, seq0;
        int i, r;
        memset(st_flash, 0xFF, sizeof st_flash);
        restart();
        run(100);
        ok(app_file(0, &fi) == 0 && !strcmp(fi.name, "song") && fi.kind == PLAT_FK_PROJECT && fi.size == 0 &&
           fi.room == FL_SONG_MAX && fi.flags == (PLAT_FF_READ | PLAT_FF_WRITE), "a new FM-1: the song file, empty", fi.size, 0);
        ok(app_file(1, &fi) == 0 && !strcmp(fi.name, "arps") && fi.kind == PLAT_FK_BANK && fi.size == 0, "the arps file, empty",
           fi.size, 0);
        ok(app_file(2, &fi) == -1, "two files", 2, 2);
        make_loop();                     /* song A: a drum loop, kept */
        tap(B_PLAY);
        run(15000);
        ok(fa_sv.saves == 1 && app_file(0, &fi) == 0 && fi.size > 100, "song A kept: its file", fi.size, 100);
        na = fi.size;
        for (off = 0; off < na; off += 256)     /* read as the companion does: 256 bytes at most a time */
            r = app_file_read(0, off, a + off, na - off > 256 ? 256 : na - off), ok(r == 0, "read", r, 0);
        ok(!memcmp(a, "FLS1", 4) && !memcmp(a, plat_data(fa_sv.cur) + sizeof(fa_head), na), "the bytes the flash holds", na, na);
        ok(app_file_read(0, na - 4, buf, 8) == -1, "nothing past its end", 0, 0);
        tap(B_PLAY);
        ok(app_file_busy() == 1, "playing: busy (no write)", app_file_busy(), 1);
        tap(B_PLAY);
        run(200);
        st_enc[EN_SELECT] = 5;           /* song B: the tempo up */
        run(15000);
        ok(fa_sv.saves == 2 && app_file(0, &fi) == 0 && FL.tempo == 125, "song B kept", fa_sv.saves, 2);
        nb = fi.size;
        app_file_read(0, 0, b, nb);
        ok(app_file_busy() == 0, "stopped and quiet: not busy", app_file_busy(), 0);

        cur0 = fa_sv.cur;                /* song A back from the computer, half of it, then nothing more */
        seq0 = fa_sv.seq;
        ok(app_file_begin(0, na) == 0 && app_file_write(0, 0, a, na / 2) == 0, "a write begun", 0, 0);
        run(FA_CF_GIVE_UP_MS + 2000);
        ok(!fa_cf.on && fa_sv.cur == cur0 && fa_sv.seq == seq0 && FL.tempo == 125, "left half way: given up, song B still counts",
           fa_sv.seq, seq0);
        crc = fa_crc(a, na);             /* a wrong sum: refused */
        ok(app_file_begin(0, na) == 0 && app_file_write(0, 0, a, na) == 0 && app_file_commit(0, na, crc ^ 1u) == -1 &&
           fa_sv.cur == cur0 && FL.tempo == 125, "a wrong sum: refused, B still counts", fa_sv.seq, seq0);
        memcpy(buf, a, na);              /* not FMLOOP's song: refused */
        buf[0] = 'X';
        ok(app_file_begin(0, na) == 0 && app_file_write(0, 0, buf, na) == 0 &&
           app_file_commit(0, na, fa_crc(buf, na)) == -1 && fa_sv.cur == cur0, "not a song: refused", 0, 0);
        ok(app_file_begin(0, 8) == -1 && app_file_begin(0, FL_SONG_MAX + 1u) == -1 && app_file_begin(2, 100) == -1,
           "too short, too long, no such file: refused", 0, 0);
        r = app_file_begin(0, na);       /* whole, as the companion sends it: 512 bytes at most a time */
        for (off = 0; off < na && r == 0; off += 512)
            r = app_file_write(0, off, a + off, na - off > 512 ? 512 : na - off);
        ok(r == 0 && app_file_commit(0, na, crc) == 0, "song A whole: taken", r, 0);
        ok(fa_sv.cur != cur0 && fa_sv.seq == seq0 + 1u && FL.tempo == 120 && FL.tr[0].bars == 2 && fl_seq_notes(0) == 8,
           "song A counts, and plays", FL.tempo, 120);
        ok(FL.msg == FL_MSG_FROMPC && FL.msg_fx == 0, "the screen says so", FL.msg, FL_MSG_FROMPC);
        ok(app_file(0, &fi) == 0 && fi.size == na && app_file_read(0, 0, buf, na) == 0 && !memcmp(buf, a, na),
           "read back: the same bytes", fi.size, na);
        i = (int)fa_sv.saves;
        run(15000);
        ok((int)fa_sv.saves == i, "and not written again (the flash has it)", fa_sv.saves, i);
        restart();                       /* off and on: HOME held brings song A */
        run(50);
        home_held();
        ok(FL.tempo == 120 && FL.tr[0].bars == 2, "after a restart, HOME held: song A", FL.tempo, 120);

        na = (uint32_t)fl_seq_bank_save(a, FL_BANK_MAX);  /* the arps: U1..U8 as they are (empty), back whole */
        r = app_file_begin(1, na);
        for (off = 0; off < na && r == 0; off += 512)
            r = app_file_write(1, off, a + off, na - off > 512 ? 512 : na - off);
        ok(r == 0 && app_file_commit(1, na, fa_crc(a, na)) == 0 && fa_bk.have, "the arps: taken", r, 0);
        ok(app_file(1, &fi) == 0 && fi.size == na && app_file_read(1, 0, buf, na) == 0 && !memcmp(buf, a, na),
           "and read back", fi.size, na);
        ok(FL.msg == FL_MSG_FROMPC && FL.msg_fx == 1, "the screen says so", FL.msg_fx, 1);
        ok(app_file_delete(0) == -1, "nothing deleted", 0, 0);
    }

    printf("the screen: %ld frames, %.0f rows sent a frame of 240\n", frames, (double)st_rows / (double)frames);
    if (fails)
        printf("app: %d of %d checks FAILED\n", fails, checks);
    else
        printf("app: all %d checks passed\n", checks);
    return fails != 0;
}
