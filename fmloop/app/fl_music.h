/* FMLOOP's harmony: scales, the chords the white keys play and what the black keys do to them, how a chord is laid
 * out for the hands, which notes go well over it, and the lists the band plays from (chord progressions, drum
 * beats, bass lines). Tables and small pure functions; the one state is the two WANDER walks (fl_prog_walk). SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky). */
#pragma once
#include <stdint.h>

/* what a black key does to a chord: each of the eleven black keys does its own thing, and held together they add up
 * (7TH and INV 1: the seventh chord with its third in the bass) */
#define FL_M_FLIP 1u                    /* major to minor and back */
#define FL_M_7TH 2u
#define FL_M_SUS 4u                     /* SUS4: the fourth in place of the third */
#define FL_M_ADD9 8u
#define FL_M_FLAT 16u                   /* the major chord a half step lower: the borrowed chords */
#define FL_M_13TH 32u                   /* 6TH: a sixth on top (C6; with a seventh, a thirteenth) */
#define FL_M_SUS2 64u                   /* the second in place of the third */
#define FL_M_DIM 128u                   /* a small third and a small fifth (with 7TH: the diminished seventh) */
#define FL_M_INV1 256u                  /* the third in the bass and at the bottom of the hands: the first inversion */
#define FL_M_INV2 512u                  /* the fifth there: the second inversion (with INV 1: the seventh, the third) */
#define FL_M_WIDE 1024u                 /* an open voicing: the bass an octave down, the hands spread over two octaves */
#define FL_M_PED 2048u                  /* the key's first note in the bass, whatever the chord: a pedal (progressions only) */
#define FL_NMOD 11

#define FL_NSCALE 17                    /* the seven modes, then the pentatonics, the blues and the far ones */
#define FL_CHORD_MAX 6                  /* a bass note and up to five above it */

typedef struct {
    uint8_t root;                       /* 0..11, C = 0 */
    uint8_t n;                          /* how many of iv[] count */
    uint8_t iv[5];                      /* semitones above the root: 0, the third (or fourth), the fifth, then 7th, 9th, 13th */
    uint8_t sev, elev;                  /* the seventh and the eleventh a bass line may reach for, sounded by the chord or
                                           not (where an eleventh would rub against a major third: the fifth above it) */
    uint16_t pcs;                       /* its notes as twelve bits, C = bit 0 */
    uint8_t inv;                        /* which note is at the bottom: 0 the root, 1 the third, 2 the fifth, 3 the seventh */
    uint8_t bass;                       /* the note at the bottom, 0..11: the root, the inversion's, or the pedal */
    uint8_t wide;                       /* spread over two octaves */
    char name[12];                      /* "C", "Am7", "Bbmaj7", "C/E" */
} fl_chord;

const char *fl_scale_name(int scale);
const char *fl_key_name(int key);
const char *fl_mod_name(int bit);       /* 0..10: FLIP 7TH SUS4 ADD9 FLAT 6TH SUS2 DIM INV 1 INV 2 WIDE */
unsigned fl_black_mod(int black);       /* black key 0..10 of the FM-1's (F#3 .. F#5): the FL_M_* bit it holds */
/* KEYS = CHORD: the black keys of BASS and LEAD are moves, from the left (F#3 .. F#5) in this order */
enum { FL_MV_GRACE, FL_MV_SLIDE, FL_MV_3RD, FL_MV_6TH, FL_MV_OCT, FL_MV_HOP, FL_MV_TRILL, FL_MV_FALL, FL_MV_ECHO,
       FL_MV_PEDAL, FL_MV_FLAT, FL_NMOVE };
const char *fl_move_name(int m);
const char *fl_move_what(int m);        /* what it does, a few words */
/* the notes a melody keeps to (five in a pentatonic), and the seven the chords are built from (a pentatonic's parent) */
uint16_t fl_scale_pcs(int key, int scale);
uint16_t fl_scale7_pcs(int key, int scale);
/* the chord on a step of the scale (degree 0 = the first), changed by FL_M_* */
void fl_chord_build(fl_chord *c, int key, int scale, int degree, unsigned mods);
/* its notes for the chord part around `centre` (a MIDI note): the bass note first, then the rest going up; the count */
int fl_chord_voice(const fl_chord *c, int centre, uint8_t *notes);
/* which of the twelve notes to light over a chord: its root, its other notes, and the scale's notes that do not rub */
void fl_guide(const fl_chord *c, int key, int scale, uint16_t *root, uint16_t *tones, uint16_t *safe);
/* KEYS = CHORD: a note of the scale (as fl_map_note gives it) as the chord spells it. Each of the chord's notes has a
 * step of the scale by its name (the third two steps up from the root, the seventh six, a root not in the scale the
 * step it flattens, or else sharpens); a step whose note the chord changes plays the chord's (C major under an E
 * chord: G plays G#, under Bb: B plays Bb, under Fm: A plays Ab). Other notes, and every note without a chord, stay */
int fl_chord_alter(const fl_chord *c, int key, int scale, int note);
/* a key as played (a MIDI note on the FM-1's own keys) to the note that sounds: in_key moves the white keys onto the
 * scale, so the C key is always the first note of the key; otherwise the note as it is */
int fl_map_note(int note, int key, int scale, int in_key);

/* ---- the meter: how long a bar is and how it is counted ---- */
/* Everything the band plays is written for sixteen sixteenths a bar. A meter says how many sixteenths its bar has,
 * which of them are counted (the click, the count-in, the beat boxes), where a bar divides in two, and which step of
 * a sixteen-step pattern each of its sixteenths plays: 7/8 is 4/4 with the fourth eighth left out, so that what is
 * left falls in groups of 3 + 2 + 2. */
#define FL_NMETER 4
#define FL_STEP 240                     /* a sixteenth, in ticks */
typedef struct {
    const char *name;                   /* "4/4" */
    uint8_t steps;                      /* sixteenths a bar */
    uint8_t npulse, pulse[5];           /* the counted beats: how many, and the sixteenth each begins on */
    uint8_t half;                       /* the sixteenth where a chord that lasts half a bar gives way to the next */
    uint8_t map[20];                    /* each sixteenth's step of a sixteen-step pattern */
} fl_meter;
const fl_meter *fl_meter_get(int i);    /* 0 is 4/4 */

/* ---- what the band plays from ---- */
typedef struct { uint8_t deg; uint16_t mods; uint8_t beats; } fl_pstep;      /* beats: 4 a bar, 2 half of one, in any meter */
typedef struct {
    const char *name;
    uint8_t n;                          /* steps; 0: FREE, no progression */
    fl_pstep s[12];
} fl_prog;
int fl_nprog(void);
const fl_prog *fl_prog_get(int i);
/* the last two progressions, WANDER and WANDER FAR, are walks the dice lay out (1, 2; 0: a written one) */
int fl_prog_wander(int i);
/* lay both walks out afresh for this key and scale: the same lane and var, the same walks */
void fl_prog_walk(int key, int scale, uint32_t lane, uint32_t var);
int32_t fl_prog_pos(int meter, int beats);      /* the ticks from a progression's start to `beats` into it */
int32_t fl_prog_ticks(const fl_prog *p, int meter);     /* its length in ticks */
/* the step that plays `at` ticks into the progression (0 .. its length), and the tick that step ends at */
int fl_prog_step(const fl_prog *p, int meter, int32_t at, int32_t *end);

typedef struct {
    const char *name;
    uint8_t swing;                      /* ticks the off sixteenths come late */
    struct { int8_t drum; const char *steps; } row[5];    /* sixteen steps a bar: X loud, x, o soft, . nothing */
    /* (1.9) the beat's turn: its last four sixteenths of every fourth bar, over the beat (none: the snare's three) */
    struct { int8_t drum; const char *steps; } turn[2];
    int8_t land;                        /* what lands on the next bar's one: 0 the crash, -1 nothing, else that drum */
} fl_beat;
int fl_nbeat(void);                     /* 0 is OFF */
const fl_beat *fl_beat_get(int i);
int fl_nfill(void);                     /* the drums' fills: a bar each, played from where one is asked for */
const fl_beat *fl_fill_get(int i);

typedef struct {
    const char *name;
    uint16_t gate;                      /* how long a note is held, ticks */
    char steps[17];                     /* sixteen steps: R root, O the octave, F fifth, T third, S seventh or sixth;
                                           7 the seventh, 9 the ninth, t the tenth, e the eleventh, v the seventh an
                                           octave up (the wide figures); P the key's first note (a pedal);
                                           A the root, or a half step under the next chord's root on the last eighth
                                           before it comes; . nothing. R and O follow a slash chord's bass */
} fl_line;
int fl_nline(void);                     /* 0 is OFF */
const fl_line *fl_line_get(int i);

/* ---- how the chords and the lead play: the styles (ARP: the next one; ARP held: its page) ---- */
/* A style is played by one of two players. STRUM and STAB play a RHYTHM of strokes across the chord's notes, as a
 * guitarist's hand does (down from the bass up, up across the top strings, a muted chuck, a stop): STROKE is the time
 * from string to string (0: all at once, a keyboard's stab), FEEL where the strokes fall against the grid. PICK, ARP
 * and CHIP play an arpeggio: ORDER, RATE, RANGE (octaves). CHIP's rates are a game console's frames: one voice that
 * changes its note sixty or thirty times a second, the chords of an 8-bit soundtrack. DICE varies what each plays,
 * by the DICE page's ROLL, HOLD and RETURN. Each style keeps its own four values, with the song. */
/* SHAPES plays a figure that knows where it is in its phrase (1, 2 or 4 bars): it builds, waits, resolves. EUCLID
 * spreads HITS as evenly as it can over STEPS (any number, the bar or not) and moves up the notes on each hit. PATTERN
 * plays a run of the notes rolled by the dice, the lowest twice as often (the MiniFreak's rule), kept as places in
 * the chord so the figure keeps its shape when the chord changes; SPICE adds rests, octave jumps and note lengths */
enum { FL_CS_BLOCK, FL_CS_STRUM, FL_CS_PICK, FL_CS_STAB, FL_CS_ARP, FL_CS_CHIP, FL_CS_SHAPES, FL_CS_EUCLID,
       FL_CS_PATTERN, FL_NCSTYLE };
const char *fl_cstyle_name(int i);
enum { FL_LS_OFF, FL_LS_ARP, FL_LS_CHIP, FL_LS_TWINKLE, FL_LS_SHAPES, FL_LS_EUCLID, FL_LS_PATTERN, FL_NLSTYLE };
const char *fl_lstyle_name(int i);
#define FL_NSTYLE_MAX 9                 /* the most styles a part has (CHORDS) */
/* who plays a style: nobody (BLOCK, OFF), the strokes, the arpeggio, and three kinds of arpeggio that choose their
 * notes their own way (SHAPES, EUCLID, PATTERN: the arpeggio's clock, gate, swing, echo) */
enum { FL_SE_NONE, FL_SE_RHYTHM, FL_SE_ARP, FL_SE_SHAPE, FL_SE_EUCLID, FL_SE_PATTERN, FL_NSE };
#define FL_SE_ARPLIKE(e) ((e) >= FL_SE_ARP)
int fl_style_rate(int engine, const uint8_t *v);        /* the RATE value of a style's four (-1: it has none) */
int fl_style_engine(int chords, int style);     /* chords: 1 the CHORDS' styles, 0 the LEAD's */
void fl_style_home(int chords, int style, uint8_t *v);  /* its four values as they come */
const char *fl_style_knob(int engine, int k);   /* knob k's name: RHYTHM STROKE FEEL DICE, ORDER RATE RANGE DICE */
int fl_style_n(int engine, int k);              /* how many values it has */
/* value v of knob k as the screen shows it (8 letters at most); 0: an amount, shown as a bar. buf: 12 bytes */
const char *fl_style_word(int engine, int k, int v, char *buf);
enum { FL_SK_RHYTHM, FL_SK_STROKE, FL_SK_FEEL, FL_SK_DICE };        /* (the arpeggio's: ORDER, RATE, RANGE, DICE) */
#define FL_DICE_MAX 10

/* a rhythm of strokes, sixteen sixteenths of a 4/4 bar: D down (loud), d down (soft), U up (loud), u up (soft),
 * x a muted chuck, - a stop (the hand damps the strings), . the strings ring on */
typedef struct {
    const char *name;
    char steps[17];
} fl_rhythm;
int fl_nrhythm(void);
const fl_rhythm *fl_rhythm_get(int i);
/* where the strokes fall: swing (65536ths of a beat at which its second eighth falls: 32768 straight), late or early
 * (ms), how far each stroke strays (ms), whether a strum is centred on the beat (its middle string on it, as a
 * guitarist's is) and how hard the hand plays (of 256) */
typedef struct {
    const char *name;
    uint16_t swing;
    int8_t late, stray;
    uint8_t centre, force;
} fl_feel;
#define FL_NFEEL 6
const fl_feel *fl_feel_get(int i);
#define FL_NORDER 13
enum { FL_OR_UP, FL_OR_DOWN, FL_OR_UPDOWN, FL_OR_DOWNUP, FL_OR_IN, FL_OR_OUT, FL_OR_THUMB, FL_OR_PINKY, FL_OR_ALBERTI,
       FL_OR_STAIRS, FL_OR_TRAVIS, FL_OR_RANDOM, FL_OR_WALK };
/* WALK (the MiniFreak's): from the note before, the next one half the time, the same or the one before a quarter each;
 * fl_order_pick does not know the note before: the player asks fl_walk_step */
int fl_walk_step(int prev, int n, uint32_t roll);

/* ---- SHAPES: the figures (the design doc's section 3) ---- */
enum { FL_SH_SHOUT, FL_SH_HOP, FL_SH_BUILD, FL_SH_ARROW, FL_SH_ARROW2, FL_SH_WAIT, FL_SH_BUMP, FL_SH_HORROR,
       FL_SH_PRELUDE, FL_SH_PEDAL, FL_SH_SEQUENCE, FL_NSHAPE };
const char *fl_shape_name(int shape);
/* the note of step p of a phrase of P steps among n notes (low to high, two octaves of the chord or the keys): its
 * index, or -1 for a rest; *semi: semitones to add to it (a rub a half step above, the open second); *twice: the step
 * plays twice (a figure that speeds up) */
int fl_shape_pick(int shape, int n, int32_t p, int32_t P, int *semi, int *twice);
/* does step i of a Euclidean rhythm of `hits` over `steps`, turned by `turn`, strike */
int fl_euclid_hit(int hits, int steps, int turn, int32_t i);

/* ---- the two rows of knobs every arpeggio style of a part shares (ARP held, PRESET: VALUES, FEEL, ECHO) ---- */
enum { FL_ROW_VALUES, FL_ROW_FEEL, FL_ROW_ECHO, FL_NROW };
enum { FL_AF_GATE, FL_AF_SWING, FL_AF_MUTATE, FL_AF_ACCENT };     /* FEEL */
enum { FL_AE_DELAY, FL_AE_LEVEL, FL_AE_PITCH, FL_AE_REPEATS };    /* ECHO: the NES echo voice */
const char *fl_row_name(int row);
const char *fl_row_knob(int row, int k);
int fl_row_n(int row, int k);
const char *fl_row_word(int row, int k, int v, char *buf);       /* 0: an amount, shown as a bar */
void fl_row_home(int row, uint8_t *v);
float fl_echo_steps(int v);             /* ECHO DELAY's value in steps of the arpeggio (0: off) */
int fl_echo_level(int v);               /* ECHO LEVEL's value: the echo's level, % of the note's (4 to 100) */
/* MUTATE (the MiniFreak's odds): what one note does once round, by a 16-bit roll and MUTATE's amount 0..10 (10: the
 * MiniFreak's own, 75 % it stays): FL_MU_KEEP, a fifth up, a fourth down, an octave up or down, swaps with the next
 * note or the one after */
enum { FL_MU_KEEP, FL_MU_FIFTH, FL_MU_FOURTH, FL_MU_OCTUP, FL_MU_OCTDN, FL_MU_SWAP1, FL_MU_SWAP2 };
int fl_mutate_kind(uint32_t roll, int amount);
/* PATTERN's choice among n notes by a 16-bit roll: the lowest twice as likely as each of the others */
int fl_pattern_pick(uint32_t roll, int n);
const char *fl_order_name(int o);
/* the i-th note of an order among n notes (low to high), 0..n-1; roll: a dice roll for RANDOM (16 bits) */
int fl_order_pick(int order, int n, uint32_t i, uint32_t roll);
#define FL_NRATE 8
int fl_rate_ticks(int r);               /* ticks from note to note; below 0: frames of a console's 60 a second (-1, -2) */
const char *fl_rate_name(int r);
