/* A stand-in for fm1-base's plat.h, for test/app_test.c only: the few platform calls FMLOOP's app.c uses, with a
 * flash made of memory (erased to FF, written by AND, as NOR flash) and a clock the test moves. The real build
 * uses fm1-base's own header. SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <stdio.h>
#define PLAT_HOST
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };
#define NKEYS 27
#define LED_PLAY_GREEN (1u << NB)
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_BLACK 0x0000u

extern uint32_t st_ms, st_keys, st_btn, st_lit_btn, st_lit_keys, st_dim_btn, st_dim_keys, st_mid_keys;
extern int32_t st_enc[NE];
extern uint8_t st_flash[0x100000];
extern long st_erases, st_writes, st_blits, st_rows;
extern int st_flash_fail;               /* 1: erases and writes refuse */
extern uint16_t st_screen[240 * 240];

static inline uint32_t plat_ms(void) { return st_ms; }
static inline uint32_t plat_keys(void) { return st_keys; }
static inline uint32_t plat_buttons(void) { return st_btn; }
static inline int32_t plat_enc(int role) { int32_t d = st_enc[role]; st_enc[role] = 0; return d; }
enum { PORT_USB, PORT_BLE, PORT_TRS, NPORTS };
#define TO_USB (1u << PORT_USB)
extern uint32_t st_midi[32];             /* MIDI in, as USB-MIDI packets (script_run's "midi [PORT] ss dd dd") */
extern int st_midi_port[32];             /* each one's PORT_* */
extern int st_midi_n;
static inline int plat_midi_in(uint32_t *pkt, int *port)
{
    int i;
    if (!st_midi_n)
        return 0;
    *pkt = st_midi[0];
    *port = st_midi_port[0];
    for (i = 1; i < st_midi_n; i++) {
        st_midi[i - 1] = st_midi[i];
        st_midi_port[i - 1] = st_midi_port[i];
    }
    st_midi_n--;
    return 1;
}
/* MIDI out to the computer (2.2), as fm1-base's simulator keeps it: every message since the script's last "out" (the
 * clock's too), and the counts since the start (expect midi_out, clocks_out). st_mroom: the room plat_midi_out_room
 * gives (0: no computer listens, and nothing goes out); st_mlink: plat_midi_out_link (a new number, a new connection) */
extern uint32_t st_mroom, st_mlink, st_mout[4096], st_mout_ms[4096];   /* (each one's millisecond) */
extern int st_mout_n;
extern long st_mout_all, st_mclocks;
static inline uint32_t plat_midi_out_room(uint32_t to) { return (to & TO_USB) ? st_mroom : 0u; }
static inline uint32_t plat_midi_out_link(void) { return st_mlink; }
static inline void plat_midi_send(uint32_t pkt, uint32_t to)
{
    if (!(to & TO_USB) || !st_mroom)
        return;
    st_mout_all++;
    if (st_mout_n < 4096) {
        st_mout_ms[st_mout_n] = st_ms;
        st_mout[st_mout_n++] = pkt;
    }
    if (((pkt >> 8) & 0xFFu) == 0xF8u)
        st_mclocks++;
}
/* the companion's files (fm1-base plat.h, 2.2): what app_file says of a file */
enum { PLAT_FK_OTHER, PLAT_FK_PROJECT, PLAT_FK_PRESET, PLAT_FK_SAMPLE, PLAT_FK_BANK, PLAT_FK_PATTERN, PLAT_FK_SETTINGS,
       PLAT_FK_TEXT, PLAT_FK_LOG };
#define PLAT_FF_READ 1u
#define PLAT_FF_WRITE 2u
#define PLAT_FF_DELETE 4u
#define PLAT_FF_PLAYING 8u
typedef struct {
    const char *name;
    uint8_t kind, flags;
    uint32_t size, room;
} plat_file_info_t;
static inline uint32_t plat_lock(void) { return 0; }
static inline void plat_unlock(uint32_t f) { (void)f; }
static inline const uint8_t *plat_data(uint32_t off) { return off >= 0x97000u && off < 0xE0000u ? st_flash + off : 0; }
static inline int plat_data_erase(uint32_t off)
{
    if (st_flash_fail || (off & 4095u) || off < 0x97000u || off >= 0xE0000u)
        return -1;
    memset(st_flash + off, 0xFF, 4096);
    st_erases++;
    return 0;
}
static inline int plat_data_write(uint32_t off, const void *src, uint32_t n)
{
    uint32_t i;
    if (st_flash_fail || off < 0x97000u || off + n > 0xE0000u)
        return -1;
    for (i = 0; i < n; i++)
        st_flash[off + i] &= ((const uint8_t *)src)[i];
    st_writes++;
    return 0;
}
static inline void plat_lights(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int glow)
{
    (void)glow;
    st_lit_btn = b; st_lit_keys = k; st_dim_btn = db; st_dim_keys = dk;
}
static inline void plat_lights_mid(uint32_t b, uint32_t k) { (void)b; st_mid_keys = k; }
extern uint32_t st_cpu_pct, st_t24;     /* the load the platform reports; the free-running timer, 24 ticks a microsecond */
#define PLAT_TICKS_PER_US 24u
static inline uint32_t plat_cpu_pct(void) { return st_cpu_pct; }
static inline uint32_t plat_xruns(void) { return 0; }
/* the second core, as fm1-base's host simulator has it: a job runs the moment it is handed over (st_cpu2 0: none) */
extern int st_cpu2;
static inline int plat_cpu2_set(int on) { return on && st_cpu2 ? 0 : -1; }
static inline int plat_cpu2_on(void) { return st_cpu2; }
static inline int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    if (!st_cpu2)
        return 0;
    fn(arg);
    return 1;
}
static inline int plat_cpu2_wait(void) { return 0; }
extern int st_jack;                      /* plat_headphones: 1 headphones in, 0 nothing (the speaker), -1 not read yet */
static inline int plat_headphones(void) { return st_jack; }
extern int st_usb_rec;                   /* plat_usb_audio_rec: a computer records the USB audio */
static inline int plat_usb_audio_rec(void) { return st_usb_rec; }
static inline int plat_cpu2_gave_up(void) { return 0; }
static inline uint32_t plat_cpu2_bad(void) { return 0; }
static inline uint32_t plat_cpu2_stack(void) { return st_cpu2 ? 1024u : 0u; }
static inline uint32_t plat_ticks24(void) { return st_t24 += 24u * 700u; }   /* (every read 700 us after the one before) */
static inline void lcd_sync(void) {}
static inline void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { (void)x, (void)y, (void)w, (void)h, (void)c; }
static inline void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t j;
    for (j = 0; j < h; j++)
        memcpy(st_screen + (y + j) * 240u + x, px + j * w, w * 2u);
    st_blits++;
    st_rows += h;
}

/* the screen reader (fm1-base's device/announce.c), as the app sees it: on while a test says a reader listens, each
 * SAY appended to st_said, "later" said once it has stayed the newest for its quiet time (or four times that) */
#define ANN_NOW 1u
#define ANN_KEEP 2u
extern int st_ann_on, st_ann_where;
extern char st_said[8192];
extern long st_said_n;
extern struct st_later_s { char t[241]; int set; uint32_t at, first, quiet; } st_later;
static inline int ann_on(void) { return st_ann_on; }
static inline void st_ann_out(const char *a, const char *b)
{
    char w[512];
    size_t n = strlen(st_said), k;
    snprintf(w, sizeof w, "%s%s%s", a, b && *b ? " " : "", b && *b ? b : "");
    if ((k = strlen(w)) > 240u) {        /* (as announce.c sends a SAY: 240 characters at most, cut at a word) */
        for (k = 240u; k && w[k - 1] != ' '; k--)
            ;
        while (k && w[k - 1] == ' ')
            k--;
        w[k] = 0;
    }
    snprintf(st_said + n, sizeof st_said - n, "%s\n", w);
    st_said_n++;
}
static inline void ann_say(const char *a, const char *b, uint32_t flags)
{
    if (!st_ann_on || !a || !*a)
        return;
    if (st_later.set && !(flags & ANN_NOW))
        st_ann_out(st_later.t, 0);
    st_later.set = 0;
    st_ann_out(a, b);
}
static inline void ann_later(const char *s, uint32_t flags, uint32_t quiet_ms, uint32_t now)
{
    size_t i;
    (void)flags;
    if (!st_ann_on)
        return;
    for (i = 0; s[i] && i < sizeof st_later.t - 1u; i++)     /* (as announce.c keeps it: 240 characters at most) */
        st_later.t[i] = s[i];
    st_later.t[i] = 0;
    if (!st_later.set)
        st_later.first = now;
    st_later.set = 1;
    st_later.at = now;
    st_later.quiet = quiet_ms;
}
static inline int ann_where(void) { int w = st_ann_where; st_ann_where = 0; return w && st_ann_on; }
static inline void ann_tick(uint32_t now)
{
    if (st_later.set && (now - st_later.at >= st_later.quiet || now - st_later.first >= 4u * st_later.quiet)) {
        st_later.set = 0;
        st_ann_out(st_later.t, 0);
    }
}
