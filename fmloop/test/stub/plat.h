/* A stand-in for fm1-base's plat.h, for test/app_test.c only: the few platform calls FMLOOP's app.c uses, with a
 * flash made of memory (erased to FF, written by AND, as NOR flash) and a clock the test moves. The real build
 * uses fm1-base's own header. SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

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
static inline int plat_midi_in(uint32_t *pkt, int *port) { (void)pkt, (void)port; return 0; }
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
static inline uint32_t plat_cpu_pct(void) { return 0; }
static inline uint32_t plat_xruns(void) { return 0; }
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
