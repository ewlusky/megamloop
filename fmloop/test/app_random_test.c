/* Random hands on the FM-1 edition: what nobody thought of asking. FMLOOP's app.c as it is, on the stand-in FM-1
 * (test/stub), with the sanitizers under it. A seed is one player, who presses, holds and turns whatever there is, three
 * to twenty things a second, and knows some of the manual: locks an effect, holds ARP and turns, makes a chain, edits a
 * note, latches an arp, records, asks for a new band. Around the player the world changes too: headphones in and out, a
 * computer that listens, records, sends MIDI or the song back (now and then a damaged one), a screen reader, a flash that
 * refuses, a second core that is gone, blocks that took too long, the power going. Then everything is let go, and PLAY is
 * pressed if the song runs, HOME if an arp is latched.
 *
 *   app_random_test <first seed> <how many> <seconds each plays>
 *
 * It fails when a sanitizer finds something; when a player takes longer than two minutes (a hang); when PLAY does not
 * stop the song; when STOP is not silence: when anything still sounds 15 seconds later, and 15 seconds after HOME too;
 * when a note is still on at the computer then; when the flash is written while anything sounds; when the song that comes
 * back after the power went is not the one that was there. It also says how many heard nothing in the eight seconds after
 * the next PLAY: that can be right (every part turned down), so it is only told.
 *
 * A seed plays the same every time. An odd one starts with the flash the even one before it left, as an FM-1 that is
 * switched on again: to see 17 fail once more, play 16 and 17. SAY=17 prints what it does.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#define _GNU_SOURCE                      /* (fork, mmap) */
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "stub/harness.h"

/* what a player leaves behind, in memory the players share (each is a process of its own) */
static struct shared {
    uint8_t flash[sizeof st_flash];
    double after_play;
    long writes, songs, rang;
} *S;

/* ---- the dice (mulberry32) ---- */
static uint32_t dice;
static double roll(void)                 /* 0 to 1 */
{
    uint32_t t;
    dice += 0x6D2B79F5u;
    t = (dice ^ dice >> 15) * (1u | dice);
    t = (t + (t ^ t >> 7) * (61u | t)) ^ t;
    return (double)(t ^ t >> 14) / 4294967296.0;
}
static int upto(int n) { return (int)(roll() * n); }     /* 0 to n - 1 */
#define ONE_OF(...) (((const int[]){__VA_ARGS__})[upto((int)(sizeof((const int[]){__VA_ARGS__}) / sizeof(int)))])

/* ---- the player ---- */
static int seed, say_it;
static uint32_t key_until[NKEYS], btn_until[NB];         /* when it comes up again by itself; 0: held, or up */
static uint8_t mheld[NPORTS][16][128];                   /* the notes a computer or a keyboard holds */
static struct { int there, reads; uint32_t n, q[128]; } mout = {1, 1, 0, {0}};   /* MIDI out: the computer, and what it has not read yet */
static uint8_t heard_on[16][128];                        /* the notes on there */
static float loud[64];                                   /* the loudest of each of the last blocks */
static unsigned nloud;
static const char *const BTN[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};
static const char *const ENC[NE] = {"SELECT", "ALGO", "PRESETS", "K1", "K2", "K3", "K4"};
#define SAY(...) do { if (say_it) { printf("%9.3f s  ", st_ms * 0.001); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static void bad(const char *what)
{
    printf("seed %d: %s at %.3f s\n", seed, what, st_ms * 0.001);
    printf("  run %d rec %d closing %d setup %d edit %d; latched: arp %d, effects %04x (held %04x, on in the engine %06x), moves %03x, "
           "changes %03x; voices %d, keys down %d\n", FL.run, FL.rec, FL.closing, FL.setup, FL.edit, FL.latch, FL.fx_latch, FL.fx_held,
           (unsigned)fl_eng_fx_mask(), FL.moves_latch, FL.mods_latch, fl_eng_voices(), FL.keys_down);
    exit(1);
}
static void block(const int32_t *lr, uint32_t n)
{
    float p = 0.0f;
    uint32_t i;
    for (i = 0; i < 2u * n; i++) {
        float v = (float)fabs((double)lr[i] / 8388608.0);
        p = v > p ? v : p;
    }
    loud[nloud++ % 64u] = p;
}
static void listen(void)                 /* MIDI out, a millisecond of it, as the platform has it: a queue of 64, read by the
                                            computer sixteen at a time, or not at all while no program has the port open */
{
    uint32_t i, k = 0;
    for (i = 0; i < (uint32_t)st_mout_n; i++) {
        if (mout.n >= 64u)
            bad("more MIDI is sent than there is room for");
        mout.q[mout.n++] = st_mout[i];
    }
    st_mout_n = 0;
    if (mout.reads)
        for (; k < mout.n && k < 16u; k++) {
            int st = mout.q[k] >> 8 & 0xFF, n = mout.q[k] >> 16 & 0x7F, v = mout.q[k] >> 24 & 0x7F;
            if (st < 0xF0)
                SAY("  at the computer: %02x %02x %02x", st, n, v);
            if ((st & 0xF0) == 0x90)
                heard_on[st & 15][n] = v != 0;
            else if ((st & 0xF0) == 0x80)
                heard_on[st & 15][n] = 0;
        }
    mout.n -= k;
    memmove(mout.q, mout.q + k, mout.n * sizeof mout.q[0]);
    st_mroom = mout.there ? 64u - mout.n : 0u;
}
static void plug(int there)              /* the cable to the computer: what was on there is gone with the connection */
{
    SAY("the computer is %s", there ? "there" : "gone");
    st_mlink += (uint32_t)(there && !mout.there);
    mout.there = there;
    mout.n = 0;
    st_mroom = there ? 64u : 0u;
    memset(heard_on, 0, sizeof heard_on);
}
static void run(uint32_t ms)             /* time goes by; what was only tapped comes up */
{
    while (ms--) {
        long wrote = st_erases + st_writes;
        int i;
        for (i = 0; i < NKEYS; i++)
            if (key_until[i] && st_ms >= key_until[i]) {
                key_until[i] = 0;
                st_keys &= ~(1u << i);
                SAY("key %d up", i);
            }
        for (i = 0; i < NB; i++)
            if (btn_until[i] && st_ms >= btn_until[i]) {
                btn_until[i] = 0;
                st_btn &= ~(1u << i);
                SAY("%s up", BTN[i]);
            }
        ms1();
        listen();
        if (st_erases + st_writes != wrote) {
            SAY("the flash is written");
            for (i = 0; i < 8; i++)
                if (loud[(nloud - 1u - (unsigned)i) % 64u] > 0.004f)
                    bad("the flash is written while something sounds");
        }
        st_said[0] = 0;
    }
}
static void key(int k, int down)
{
    SAY("key %d %s", k, down ? "down" : "up");
    key_until[k] = 0;
    st_keys = down ? st_keys | 1u << k : st_keys & ~(1u << k);
}
static void btn(int b, int down)
{
    SAY("%s %s", BTN[b], down ? "down" : "up");
    btn_until[b] = 0;
    st_btn = down ? st_btn | 1u << b : st_btn & ~(1u << b);
}
static void turn_it(int e, int clicks)
{
    SAY("%s %+d", ENC[e], clicks);
    st_enc[e] += clicks;
}
static uint32_t a_while(void)            /* how long a finger stays, in ms: mostly a tap; 0: until something lets it go */
{
    double r = roll();
    return r < 0.35 ? 3u + (uint32_t)upto(60) : r < 0.75 ? 60u + (uint32_t)upto(500) : r < 0.9 ? 600u + (uint32_t)upto(2500) : 0u;
}
static void midi(int port, int st, int d1, int d2)
{
    if (st_midi_n >= 32)
        return;
    SAY("MIDI %d: %02x %02x %02x", port, st, d1, d2);
    st_midi[st_midi_n] = (uint32_t)(st >= 0xF0 ? 0xF : st >> 4) | (uint32_t)st << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24;
    st_midi_port[st_midi_n++] = port;
    if ((st & 0xF0) == 0x90)
        mheld[port][st & 15][d1] = d2 != 0;
    else if ((st & 0xF0) == 0x80)
        mheld[port][st & 15][d1] = 0;
}
static void all_up(void)
{
    int i, c, n;
    for (i = 0; i < NKEYS; i++)
        if (st_keys >> i & 1u)
            key(i, 0);
    for (i = 0; i < NB; i++)
        if (st_btn >> i & 1u)
            btn(i, 0);
    for (i = 0; i < NPORTS; i++)
        for (c = 0; c < 16; c++)
            for (n = 0; n < 128; n++)
                if (mheld[i][c][n]) {
                    midi(i, 0x80 | c, n, 0);
                    if (st_midi_n >= 32)
                        run(7);
                }
}
static void tap(int b, uint32_t ms)
{
    btn(b, 1);
    run(ms);
    btn(b, 0);
    run(30);
}
static void power(void)                  /* off and on: what was in RAM is gone, what is in the flash is there */
{
    SAY("the power goes and comes back");
    app_host_reboot();
    st_keys = st_btn = 0;
    memset(key_until, 0, sizeof key_until);
    memset(btn_until, 0, sizeof btn_until);
    memset(mheld, 0, sizeof mheld);
    st_midi_n = 0;
    plug(0);
    plug(1);
    app_init();
    app_ui_init();
}

/* ---- the computer's copy of a file: read, and written back as it was, damaged, or another one altogether ---- */
static uint8_t pc[2][FL_SONG_MAX];
static uint32_t pc_n[2];
static void files(void)
{
    int f = roll() < 0.25, i;
    uint32_t at, n;
    plat_file_info_t info;
    if (FL.run)
        tap(B_PLAY, 60);
    run(3000);
    if (app_file_busy())                 /* (the platform asks first, and tells the computer to wait) */
        return;
    if (app_file((uint32_t)f, &info))
        bad("a file that is not there");
    if (info.size > sizeof pc[f])
        bad("a file larger than its room");
    if (info.size && roll() < 0.7) {     /* back it up */
        for (at = 0; at < info.size; at += n) {
            n = info.size - at < 200u ? info.size - at : 200u;
            if (app_file_read((uint32_t)f, at, pc[f] + at, n))
                bad("a file that cannot be read to its end");
        }
        pc_n[f] = info.size;
        SAY("%s backed up: %u bytes", info.name, (unsigned)info.size);
        if (roll() < 0.4)
            return;
    }
    if (!pc_n[f])
        return;
    if (roll() < 0.6)                    /* a damaged one, which its sum does not tell */
        for (i = 1 + upto(12); i--;)
            pc[f][(f ? 2 : 4) + upto((int)pc_n[f] - 4)] = (uint8_t)upto(256);
    n = roll() < 0.2 ? (uint32_t)(16 + upto((int)pc_n[f] - 15)) : pc_n[f];      /* or a part of it */
    if (n > pc_n[f])
        n = pc_n[f];
    SAY("%s sent: %u bytes", info.name, (unsigned)n);
    if (app_file_begin((uint32_t)f, n))
        return;
    for (at = 0; at < n; at += 200u) {
        if (app_file_write((uint32_t)f, at, pc[f] + at, n - at < 200u ? n - at : 200u))
            return;
        run(2);
        if (roll() < 0.002)              /* (the cable) */
            return;
    }
    app_file_commit((uint32_t)f, n, fa_crc(pc[f], n));
}

/* ---- what the manual says ---- */
static void gesture(void)
{
    static const uint8_t PART[4] = {B_SEL, B_ENV, B_LFO, B_EDIT};
    uint32_t t = 20u + (uint32_t)upto(200);
    int i, k = upto(NKEYS);
    switch (upto(13)) {
    case 0:
    case 1:                              /* an effect: its knobs, another one on its key, locked or let go */
        btn(B_FX, 1);
        run(t);
        key(k, 1);
        run(t);
        for (i = upto(4); i--;) {
            turn_it(EN_K1 + upto(3), ONE_OF(-3, -1, 1, 3));
            run(30);
        }
        if (roll() < 0.3)
            turn_it(EN_SELECT, ONE_OF(-5, -2, -1, 1, 2, 5));
        run(20);
        if (roll() < 0.7)
            turn_it(EN_K4, ONE_OF(1, 1, 1, -1));
        run(t);
        key(k, 0);
        run(20);
        btn(B_FX, 0);
        break;
    case 2:                              /* the style page */
        btn(B_ARP, 1);
        run(t);
        for (i = 1 + upto(5); i--;) {
            turn_it(upto(NE), ONE_OF(-7, -2, -1, 1, 2, 7));
            run(40);
        }
        if (roll() < 0.2)
            tap(B_SAVE, 60);
        btn(B_ARP, 0);
        break;
    case 3:                              /* sections, a chain, a fill, INTENSITY, only this one */
        btn(B_SEQ, 1);
        run(t);
        for (i = 1 + upto(4); i--;)
            tap(PART[upto(4)], 40);
        if (roll() < 0.3)
            turn_it(EN_SELECT, ONE_OF(-7, -2, -1, 1, 2, 7));
        if (roll() < 0.1)
            tap(B_HOME, 2200);
        btn(B_SEQ, 0);
        break;
    case 4:                              /* a new band, or one by name */
        btn(B_PLAY, 1);
        run(900);
        if (roll() < 0.4)
            turn_it(EN_SELECT, ONE_OF(-3, -1, 1, 3));
        run(60);
        btn(B_PLAY, 0);
        break;
    case 5:                              /* the settings, IMPROVISE, SPACE */
        for (i = 1 + upto(3); i--;)
            tap(B_GLO, 60);
        for (i = 1 + upto(6); i--;) {
            turn_it(ONE_OF(EN_SELECT, EN_PRESET, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4), ONE_OF(-9, -2, -1, 1, 2, 9));
            run(40);
        }
        if (roll() < 0.7)
            tap(B_HOME, 60);
        break;
    case 6:                              /* a new song; on an empty one, the last one back */
        if (roll() < 0.4)
            tap(B_HOME, 2200);
        break;
    case 7:                              /* the note editor */
        tap(B_SAVE, 900);
        for (i = 1 + upto(8); i--;) {
            if (roll() < 0.15)
                tap(B_REC, roll() < 0.3 ? 700 : 60);
            turn_it(EN_K1 + upto(4), ONE_OF(-5, -1, 1, 5));
            run(40);
        }
        tap(B_SAVE, 60);
        break;
    case 8:                              /* an arp on the lead, latched */
        tap(B_EDIT, 60);
        if (FL.part != FL_LEAD)
            tap(B_EDIT, 60);
        for (i = 0; i < 3; i++)
            key((k + 4 * i) % NKEYS, 1);
        run(t);
        tap(B_ARP, 60);
        for (i = 0; i < 3; i++)
            key((k + 4 * i) % NKEYS, 0);
        break;
    case 9:                              /* a black key twice: a chord change that stays */
        for (i = 0; i < 2; i++) {
            key(k, 1);
            run(50);
            key(k, 0);
            run(60);
        }
        break;
    case 10:                             /* a loop of some notes */
        tap(PART[upto(4)], 60);
        tap(B_REC, 60);
        for (i = 2 + upto(14); i--;) {
            key(k, 1);
            run(20u + (uint32_t)upto(200));
            key(k, 0);
            run(20u + (uint32_t)upto(200));
            k = upto(NKEYS);
        }
        tap(roll() < 0.8 ? B_REC : B_PLAY, 60);
        break;
    case 11:                             /* taken back, or a loop wiped */
        tap(roll() < 0.6 ? B_REC : PART[upto(4)], 900);
        break;
    default:
        files();
        break;
    }
}
static void world(void)
{
    static const uint8_t CC[] = {11, 11, 11, 1, 64, 7, 120, 121, 123, 74};
    int port = upto(NPORTS), ch = roll() < 0.4 ? 0 : upto(16), n = 41 + upto(27);
    double r = roll();
    if (r < 0.5) {
        if (mheld[port][ch][n])
            midi(port, (roll() < 0.5 ? 0x80 : 0x90) | ch, n, 0);
        else
            midi(port, 0x90 | ch, n, 1 + upto(127));
    } else if (r < 0.6)
        midi(port, 0xB0 | ch, CC[upto((int)sizeof CC)], upto(128));
    else if (r < 0.65)
        midi(port, ONE_OF(0xE0, 0xD0, 0xC0, 0xA0, 0xF8, 0xFA, 0xFC, 0xF2), upto(128), upto(128));
    else if (r < 0.73) {
        st_jack = ONE_OF(-1, 0, 1);
        SAY("the jack: %d", st_jack);
    } else if (r < 0.77) {
        st_usb_rec = !st_usb_rec;
        SAY("a computer records: %d", st_usb_rec);
    } else if (r < 0.83) {
        if (roll() < 0.5)
            plug(!mout.there);
        else
            mout.reads = !mout.reads;
    } else if (r < 0.88) {
        st_cpu_pct = (uint32_t)upto(100);
        for (n = upto(8); n--;)
            app_overload();
        SAY("the load: %u, voices %d", (unsigned)st_cpu_pct, fl_eng_voice_cap_now());
    } else if (r < 0.9)
        st_cpu2 = !st_cpu2;
    else if (r < 0.95) {
        st_ann_on = roll() < 0.6;
        st_ann_where = roll() < 0.5;
        SAY("a screen reader: %d", st_ann_on);
    } else if (r < 0.97)
        st_flash_fail = !st_flash_fail && roll() < 0.4;
    else if (r < 0.98)
        power();
    else
        all_up();
}
static void something(void)
{
    double r = roll();
    uint32_t t;
    int i;
    if (r < 0.42) {
        i = upto(NKEYS);
        key(i, !(st_keys >> i & 1u));
        t = a_while();
        if ((st_keys >> i & 1u) && t)
            key_until[i] = st_ms + t;
    } else if (r < 0.62) {
        i = upto(NB);
        btn(i, !(st_btn >> i & 1u));
        t = a_while();
        if ((st_btn >> i & 1u) && t)
            btn_until[i] = st_ms + t;
    } else if (r < 0.8)
        turn_it(upto(NE), ONE_OF(-1, 1, -3, 3, 12, -12));
    else if (r < 0.9)
        world();
    else
        gesture();
}
static void play(double seconds, int hands)
{
    uint32_t end = st_ms + (uint32_t)(seconds * 1000.0);
    while ((int32_t)(end - st_ms) > 0) {
        if (roll() < hands * 0.001)
            something();
        run(1);
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-10); }
static uint8_t was[FL_SONG_MAX], is[FL_SONG_MAX];
static void visit(double seconds)
{
    int i, n, m;
    alarm(120);
    dice = (uint32_t)seed;
    memcpy(st_flash, S->flash, sizeof st_flash);
    st_block = block;
    app_init();
    app_ui_init();
    for (i = 0; i < 4; i++)
        play(seconds / 4, ONE_OF(3, 8, 20));
    SAY("hands off");
    all_up();
    st_jack = 1;                         /* (in headphones, and a computer listens) */
    if (!mout.there)
        plug(1);
    mout.reads = 1;
    st_flash_fail = 0;
    run(200);
    for (i = 0; FL.run && i < 4; i++)
        tap(B_PLAY, 60);
    if (FL.run)
        bad("PLAY does not stop the song");
    for (i = 0; FL.latch && i < 4; i++)
        tap(B_HOME, 60);
    if (FL.latch)
        bad("HOME does not let the arp go");
    run(14500);
    st_peak = 0.0f;
    run(1000);
    if (db(st_peak) > -60.0) {           /* (a locked ECHO with much FEEDBACK is long: HOME lets it go) */
        S->rang++;
        tap(B_HOME, 60);
        run(14500);
        st_peak = 0.0f;
        run(1000);
        if (db(st_peak) > -60.0) {
            printf("seed %d: %.0f dB still sounds 15 s after STOP and HOME\n", seed, db(st_peak));
            bad("STOP is not silence");
        }
    }
    for (i = 0; i < 16 * 128; i++)
        if (heard_on[i / 128][i % 128]) {
            printf("seed %d: note %d on channel %d\n", seed, i % 128, i / 128 + 1);
            bad("a note is still on at the computer");
        }
    /* the power goes: the song that comes back is the one that was there (one with a loop in it is kept) */
    run(6000);
    n = fl_seq_save(was, (int)sizeof was);
    if (n && fl_seq_has_loops()) {
        S->songs++;
        power();
        run(100);
        tap(B_HOME, 2200);
        m = fl_seq_save(is, (int)sizeof is);
        if (m != n || memcmp(was, is, (size_t)n)) {
            for (i = 0; i < n && i < m && was[i] == is[i]; i++)
                ;
            printf("seed %d: %d bytes were, %d are; they differ at %d\n", seed, n, m, i);
            bad("the song that comes back is another one");
        }
    }
    S->writes += st_erases;
    tap(B_PLAY, 60);
    st_peak = 0.0f;
    run(8000);
    S->after_play = db(st_peak);
    memcpy(S->flash, st_flash, sizeof st_flash);
}

int main(int argc, char **argv)
{
    int first, n, failed = 0, quiet = 0;
    double seconds;
    const char *s = getenv("SAY");
    if (argc != 4) {
        fprintf(stderr, "usage: app_random_test <first seed> <how many> <seconds each plays>\n");
        return 2;
    }
    first = atoi(argv[1]);
    n = atoi(argv[2]);
    seconds = atof(argv[3]);
    S = mmap(0, sizeof *S, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (S == MAP_FAILED) {
        perror("mmap");
        return 2;
    }
    for (seed = first; seed < first + n; seed++) {
        int status = 0;
        pid_t p;
        if (seed == first || seed % 2 == 0)
            memset(S->flash, 0xFF, sizeof S->flash);
        S->after_play = 0.0;
        fflush(stdout);
        p = fork();
        if (p == 0) {
            say_it = s && atoi(s) == seed;
            visit(seconds);
            exit(0);
        }
        if (p < 0 || waitpid(p, &status, 0) < 0) {
            perror("fork");
            return 2;
        }
        if (status) {
            failed++;
            printf("seed %d: FAILED%s\n", seed, WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM ? " (it hangs)" : "");
        } else if (S->after_play < -50.0) {
            quiet++;
            printf("seed %d: PLAY gives no sound afterwards (%.0f dB)\n", seed, S->after_play);
        }
    }
    printf("random hands on the FM-1 edition, seeds %d to %d, %g s each: %d failed; %ld songs came back, %ld sectors "
           "erased; %ld rang on till HOME; %d without sound after the last PLAY\n", first, first + n - 1, seconds, failed, S->songs,
           S->writes, S->rang, quiet);
    return failed != 0;
}
