/* FMLOOP's harmony: scales, the chords the white keys play and what the black keys do to them, how a chord is laid
 * out for the hands, which notes go well over it, and the lists the band plays from (chord progressions, drum
 * beats, bass lines). Tables and small pure functions: no state. SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>

/* what a black key does to a chord */
#define FL_M_FLIP 1u                    /* major to minor and back */
#define FL_M_7TH 2u
#define FL_M_SUS 4u
#define FL_M_ADD9 8u
#define FL_M_FLAT 16u                   /* the major chord a half step lower: the borrowed chords */
#define FL_NMOD 5

#define FL_NSCALE 7
#define FL_CHORD_MAX 6                  /* a bass note and up to five above it */

typedef struct {
    uint8_t root;                       /* 0..11, C = 0 */
    uint8_t n;                          /* how many of iv[] count */
    uint8_t iv[5];                      /* semitones above the root: 0, the third (or fourth), the fifth, then 7th and 9th */
    uint16_t pcs;                       /* its notes as twelve bits, C = bit 0 */
    char name[10];                      /* "C", "Am7", "Bbmaj7" */
} fl_chord;

const char *fl_scale_name(int scale);
const char *fl_key_name(int key);
const char *fl_mod_name(int bit);       /* 0..4: FLIP 7TH SUS ADD9 FLAT */
uint16_t fl_scale_pcs(int key, int scale);
/* the chord on a step of the scale (degree 0 = the first), changed by FL_M_* */
void fl_chord_build(fl_chord *c, int key, int scale, int degree, unsigned mods);
/* its notes for the chord part around `centre` (a MIDI note): the bass note first, then the rest going up; the count */
int fl_chord_voice(const fl_chord *c, int centre, uint8_t *notes);
/* which of the twelve notes to light over a chord: its root, its other notes, and the scale's notes that do not rub */
void fl_guide(const fl_chord *c, int key, int scale, uint16_t *root, uint16_t *tones, uint16_t *safe);
/* a key as played (a MIDI note on the FM-1's own keys) to the note that sounds: in_key moves the white keys onto the
 * scale, so the C key is always the first note of the key; otherwise the note as it is */
int fl_map_note(int note, int key, int scale, int in_key);

/* ---- what the band plays from ---- */
typedef struct { uint8_t deg, mods, beats; } fl_pstep;
typedef struct {
    const char *name;
    uint8_t n;                          /* steps; 0: FREE, no progression */
    fl_pstep s[12];
} fl_prog;
int fl_nprog(void);
const fl_prog *fl_prog_get(int i);
int fl_prog_ticks(const fl_prog *p);    /* its length in ticks */

typedef struct {
    const char *name;
    uint8_t swing;                      /* ticks the off sixteenths come late */
    struct { int8_t drum; const char *steps; } row[5];    /* sixteen steps a bar: X loud, x, o soft, . nothing */
} fl_beat;
int fl_nbeat(void);                     /* 0 is OFF */
const fl_beat *fl_beat_get(int i);
int fl_nfill(void);                     /* the drums' fills: a bar each, played from where one is asked for */
const fl_beat *fl_fill_get(int i);

typedef struct {
    const char *name;
    uint16_t gate;                      /* how long a note is held, ticks */
    char steps[17];                     /* sixteen steps: R root, O the octave, F fifth, T third, S seventh or sixth, . nothing */
} fl_line;
int fl_nline(void);                     /* 0 is OFF */
const fl_line *fl_line_get(int i);

enum { FL_CS_BLOCK, FL_CS_STRUM, FL_CS_ARP, FL_CS_UPDOWN, FL_CS_PULSE, FL_CS_PUSH, FL_NCSTYLE };
const char *fl_cstyle_name(int i);
enum { FL_LS_OFF, FL_LS_ARP8, FL_LS_ARP16, FL_LS_TWINKLE, FL_NLSTYLE };
const char *fl_lstyle_name(int i);
