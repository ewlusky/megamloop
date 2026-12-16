/* Runs one of app/tests' scripts (written for fm1-base's host simulator) against the stand-in platform of
 * test/stub, so a script can be tried, and its pictures looked at, without fm1-base: script_run SCRIPT OUTDIR.
 * It knows the commands those scripts use: wait, tap, press, release, key, tapkey, turn, midi, clock, ble (connect, disconnect), master, expect (the
 * app's own names, peak_db_min, peak_db_max, midi_out, clocks_out), peakreset, shot (written as .ppm), wav, wavstop,
 * leds, reboot, MIDI out's out, expect_out and expect_no_out, and the screen reader's listen, where, said, unsaid.
 * The real run is fm1-base's simulator on GitHub; this one is for writing the scripts. SPDX-License-Identifier: MIT */
#include "stub/harness.h"

static const char *const BTN_N[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                      "PLAY", "REC", "OCT-", "OCT+"};
static const char *const ENC_N[NE] = {"SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"};
static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

static void run(uint32_t ms) { while (ms--) ms1(); }
static int find(const char *const *t, int n, const char *s)
{
    int i;
    for (i = 0; i < n; i++)
        if (!strcmp(t[i], s))
            return i;
    return -1;
}
static int key_of(const char *s)
{
    if (s[0] == 'w')
        return WHITE[atoi(s + 1) & 15];
    if (s[0] == 'b')
        return BLACK[atoi(s + 1) % 11];
    return atoi(s);
}
static int expect(const char *what, const char *val)
{
    int got;
    if (!strcmp(what, "peak_db_max") || !strcmp(what, "peak_db_min")) {
        double db = 20.0 * log10(st_peak > 1e-9f ? (double)st_peak : 1e-9);
        int bad = what[9] == 'a' ? db > atof(val) : db < atof(val);
        printf("%s peak %.1f dBFS (%s %s)\n", bad ? "FAIL" : "  ok", db, what + 8, val);
        return bad;
    }
    if (!strcmp(what, "midi_out") || !strcmp(what, "clocks_out"))   /* (fm1-base's simulator's own counts) */
        got = (int)(what[0] == 'm' ? st_mout_all : st_mclocks);
    else if (!app_expect(what, &got)) {
        printf("FAIL unknown expect %s\n", what);
        return 1;
    }
    if (val[0] == '<' || val[0] == '>') {
        int lim = (int)strtol(val + 1, 0, 0);
        if (val[0] == '<' ? got >= lim : got <= lim) {
            printf("FAIL expect %s %s, got %d\n", what, val, got);
            return 1;
        }
        printf("  ok %s == %d (%s)\n", what, got, val);
        return 0;
    }
    if (got != (int)strtol(val, 0, 0)) {
        printf("FAIL expect %s == %s, got %d\n", what, val, got);
        return 1;
    }
    printf("  ok %s == %d\n", what, got);
    return 0;
}
static void shot(const char *dir, const char *name)
{
    char path[600];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (strlen(path) > 4 && !strcmp(path + strlen(path) - 4, ".png"))
        strcpy(path + strlen(path) - 4, ".ppm");
    f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240 * 240; i++) {
        unsigned c = st_screen[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
        fputc((int)(r << 3 | r >> 2), f);
        fputc((int)(g << 2 | g >> 4), f);
        fputc((int)(b << 3 | b >> 2), f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    char line[512];
    const char *dir = argc > 2 ? argv[2] : ".";
    FILE *sc = argc > 1 ? fopen(argv[1], "r") : 0;
    int fails = 0, lineno = 0, i;
    if (!sc) {
        fprintf(stderr, "usage: script_run SCRIPT [OUTDIR]\n");
        return 2;
    }
    memset(st_flash, 0xFF, sizeof st_flash);
    st_master = 2048u * 2048u >> 12;     /* (MASTER at half, as fm1-base's simulator starts: -12 dB) */
    app_init();
    app_ui_init();
    while (fgets(line, sizeof line, sc)) {
        char cmd[32] = {0}, a[256] = {0}, b[64] = {0}, c[64] = {0};
        lineno++;
        if (line[0] == '#' || sscanf(line, "%31s %255s %63s %63s", cmd, a, b, c) < 1)
            continue;
        if (!strcmp(cmd, "wait"))
            run((uint32_t)atoi(a));
        else if (!strcmp(cmd, "press") || !strcmp(cmd, "release") || !strcmp(cmd, "tap")) {
            if ((i = find(BTN_N, NB, a)) < 0) {
                printf("line %d: no button %s\n", lineno, a);
                return 2;
            }
            if (cmd[0] != 'r')
                st_btn |= 1u << i;
            if (cmd[0] == 't')
                run(40);
            if (cmd[0] != 'p')
                st_btn &= ~(1u << i);
            run(cmd[0] == 't' ? 40 : 2);
        } else if (!strcmp(cmd, "key") || !strcmp(cmd, "tapkey")) {
            int k = key_of(a);
            if (cmd[0] == 't' || !strcmp(b, "down"))
                st_keys |= 1u << k;
            else
                st_keys &= ~(1u << k);
            if (cmd[0] == 't') {
                run(60);
                st_keys &= ~(1u << k);
                run(30);
            } else
                run(2);
        } else if (!strcmp(cmd, "turn")) {
            int n = atoi(b), s = n > 0 ? 1 : -1;
            if ((i = find(ENC_N, NE, a)) < 0) {
                printf("line %d: no encoder %s\n", lineno, a);
                return 2;
            }
            for (; n; n -= s) {
                st_enc[i] += s;
                run(c[0] ? (uint32_t)atoi(c) : 80u);
            }
        } else if (!strcmp(cmd, "midi")) {         /* midi [PORT] ss dd dd (hex), as fm1-base's simulator takes it */
            char *w[3] = { a, b, c }, *t;
            unsigned v[3] = { 0, 0, 0 };
            int o = !strcmp(a, "USB") || !strcmp(a, "BLE") || !strcmp(a, "BLE-DEV") || !strcmp(a, "TRS"), j;   /* (a port's
                                                      name first) */
            int port = !o || !strcmp(a, "USB") ? PORT_USB : !strcmp(a, "TRS") ? PORT_TRS : PORT_BLE;
            uint32_t cable = o && !strcmp(a, "BLE-DEV") ? 0x10u : 0u;   /* (the device this FM-1 connected to: cable 1) */
            if (o) {
                char d[64] = {0};
                sscanf(line, "%*s %*s %*s %*s %63s", d);
                strcpy(a, b), strcpy(b, c), strcpy(c, d);
            }
            for (j = 0; j < 3; j++)
                v[j] = (unsigned)strtoul(w[j], &t, 16);
            if (st_midi_n < 32) {
                st_midi_port[st_midi_n] = port;
                st_midi_t[st_midi_n] = st_ms * 24000u;
                st_midi[st_midi_n++] = cable | (v[0] >> 4) | v[0] << 8 | (v[1] & 0x7Fu) << 16 | (v[2] & 0x7Fu) << 24;
            }
            run(2);
        } else if (!strcmp(cmd, "ble")) {          /* (SYNC) ble connect: a central linked and listening; ble disconnect */
            if (!strcmp(a, "connect"))
                st_ble_conn = 1;
            else if (!strcmp(a, "disconnect"))
                st_ble_conn = 0;
            else {
                printf("line %d: ble %s?\n", lineno, a);
                return 2;
            }
            run(2);
        } else if (!strcmp(cmd, "clock")) {        /* clock N [MS]: N MIDI clocks (F8) over USB, MS apart (default 21),
                                                      as fm1-base's simulator takes it */
            int n = atoi(a), ms = b[0] ? atoi(b) : 21, j;
            for (j = 0; j < n; j++) {
                if (st_midi_n < 32) {
                    st_midi_port[st_midi_n] = PORT_USB;
                    st_midi_t[st_midi_n] = st_ms * 24000u;
                    st_midi[st_midi_n++] = 0x0Fu | 0xF8u << 8;
                }
                run((uint32_t)ms);
            }
        } else if (!strcmp(cmd, "out")) {          /* the MIDI sent since the last "out", the clock's not shown; then
                                                      forgotten */
            for (i = 0; i < st_mout_n; i++)
                if ((st_mout[i] >> 8 & 0xFFu) != 0xF8u)
                    printf("  out %02X %02X %02X%s%s\n", st_mout[i] >> 8 & 0xFFu, st_mout[i] >> 16 & 0xFFu, st_mout[i] >> 24,
                           st_mout_to[i] & TO_BLE_HOST ? " -> BLE" : "", st_mout_to[i] & TO_BLE_DEV ? " -> BLE-DEV" : "");
            st_mout_n = 0;
        } else if (!strcmp(cmd, "expect_out") || !strcmp(cmd, "expect_no_out")) {   /* PORT ss dd dd: sent since the
                                                      last "out" to USB, BLE or BLE-DEV, or not */
            char d[64] = {0};
            uint32_t want, sent = 0;
            int j, no = cmd[7] == 'n';
            sscanf(line, "%*s %*s %*s %*s %63s", d);
            want = (uint32_t)strtoul(b, 0, 16) << 8 | (uint32_t)strtoul(c, 0, 16) << 16 | (uint32_t)strtoul(d, 0, 16) << 24;
            uint32_t to = !strcmp(a, "USB") ? TO_USB : !strcmp(a, "BLE") ? TO_BLE_HOST : !strcmp(a, "BLE-DEV") ? TO_BLE_DEV : 0u;
            for (j = 0; j < st_mout_n; j++)
                if (((st_mout[j] ^ want) & 0xFFFFFF00u) == 0 && (st_mout_to[j] & to))
                    sent = 1;
            if ((int)sent == no) {
                printf("FAIL line %d: %s %s %s %s %s: %s\n", lineno, cmd, a, b, c, d, sent ? "sent" : "not sent");
                fails++;
            } else
                printf("  ok %s %s %s %s -> %s\n", no ? "not out" : "out", b, c, d, a);
        } else if (!strcmp(cmd, "master")) {
            uint32_t m = (uint32_t)atoi(a);
            st_master = m * m >> 12;
        } else if (!strcmp(cmd, "peakreset"))
            st_peak = 0.0f;
        else if (!strcmp(cmd, "expect"))
            fails += expect(a, b);
        else if (!strcmp(cmd, "shot"))
            shot(dir, a);
        else if (!strcmp(cmd, "wav") || !strcmp(cmd, "wavstop")) {
            if (st_wav)
                fclose(st_wav);
            st_wav = 0;
            if (cmd[3] == 0) {           /* (raw 16-bit stereo: enough to listen with ffmpeg -f s16le -ar 44100 -ac 2) */
                char path[600];
                snprintf(path, sizeof path, "%s/%s.raw", dir, a);
                st_wav = fopen(path, "wb");
            }
        } else if (!strcmp(cmd, "leds")) {
            printf("  leds: buttons");
            for (i = 0; i < NB; i++)
                if (st_lit_btn >> i & 1u)
                    printf(" %s", BTN_N[i]);
            printf(" | white ");
            for (i = 0; i < 16; i++)
                printf("%c", (st_lit_keys >> WHITE[i] & 1u) ? '#' : ((st_dim_keys | st_mid_keys) >> WHITE[i] & 1u) ? '+' : '.');
            printf(" black ");
            for (i = 0; i < 11; i++)
                printf("%c", (st_lit_keys >> BLACK[i] & 1u) ? '#' : ((st_dim_keys | st_mid_keys) >> BLACK[i] & 1u) ? '+' : '.');
            printf("\n");
        } else if (!strcmp(cmd, "listen")) {         /* a screen reader starts to listen */
            st_ann_on = 1;
            st_ann_where = 1;
            st_said[0] = 0;
            run(40);
        } else if (!strcmp(cmd, "where")) {
            st_ann_where = 1;
            run(40);
        } else if (!strcmp(cmd, "said") || !strcmp(cmd, "unsaid")) {
            int un = cmd[0] == 'u';
            char *t = line + strlen(cmd), *e;
            while (*t == ' ')
                t++;
            e = t + strlen(t);
            while (e > t && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '))
                *--e = 0;
            if ((strstr(st_said, t) == 0) != un) {
                printf("FAIL line %d: %s \"%s\" (since the last check: %s)\n", lineno, un ? "said, not wanted" : "not said",
                       t, st_said[0] ? st_said : "nothing\n");
                fails++;
            } else
                printf("  ok %s \"%s\"\n", cmd, t);
            st_said[0] = 0;
        } else if (!strcmp(cmd, "reboot")) {
            app_host_reboot();
            st_keys = st_btn = 0;
            app_init();
            app_ui_init();
        } else {
            printf("line %d: this runner does not know \"%s\"\n", lineno, cmd);
            return 2;
        }
    }
    if (st_wav)
        fclose(st_wav);
    printf("host: %u ms simulated, %d failed\n", (unsigned)st_ms, fails);
    return fails != 0;
}
