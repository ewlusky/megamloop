/* FMLOOP for the FM-1: the app's half of the contract with the fm1-base platform.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "FMLOOP"
#define APP_SPLASH_RGB RGB(255, 209, 102)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_CANVAS_PX (240u * 64u)       /* (2.5.1) fm1-base's own canvas: FMLOOP draws on its own (fa_px) and uses this one
                                          * only for the name at the start and the system's lines of text, 64 rows at
                                          * the most. The 80 rows given back (38,400 bytes) hold the sound's code in RAM */
#define APP_TICK                         /* 1 kHz, in the timer interrupt: the keys and the buttons are read there, each
                                          * press with its millisecond, so drawing never delays or smears a note */
void app_tick(void);
#define APP_OVERLOAD                     /* a block that took over 90 % of its time: counted, shown on the setup page */
void app_overload(void);
#define APP_LOG                          /* the development readout over USB-MIDI (F0 7D 4C 47 F7): the bench's lines,
                                          * what this FM-1 really does (see "The bench" in app.c) */
void app_log(void (*line)(const char *t));

/* the store: only the panel calibration (the platform's). The song is kept in the data area by the app itself */
enum { OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u}
/* (SYNC test build) Bluetooth keeps nothing (no pairing; its address made from this FM-1's own ID): no store object of
 * its own (app_ble_load and app_ble_save in fa_sync.h) */
#define APP_BLE_STORE

/* (2.2) the companion services (fm1.toml companion = true; fm1-base docs/COMPANION.md): a computer keeps the song and
 * the user arps as files ("song", "arps": fm1-base's companion page, tools/fm1_companion.py), and puts them back */
#define APP_FILES
int app_file(uint32_t i, plat_file_info_t *f);
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n);
int app_file_begin(uint32_t i, uint32_t size);
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n);
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc);
int app_file_delete(uint32_t i);
int app_file_busy(void);

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator: the app's own checks (the "expect" of the scripts in tests/), and what its "reboot" forgets */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_HOST_REBOOT
void app_host_reboot(void);
