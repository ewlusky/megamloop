/* FMLOOP's player: the clock and its click, the four loops, the chord keys, the band that can play by itself, the
 * buttons' and knobs' jobs, the key lights. Hardware-free: it is given key presses, button presses and turns with
 * the millisecond they happened, and renders sound through fl_engine. SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Evan (ewlusky).
 *
 * Who calls what on the FM-1:
 *   the 1 kHz timer interrupt   fl_seq_key, fl_seq_button      (one queue: presses keep their order)
 *   the main loop               fl_seq_turn, and reads FL to draw
 *   the audio interrupt         fl_seq_render                  (everything that changes the music happens here)
 */
#pragma once
#include <stdint.h>
#include "fl_engine.h"
#include "fl_music.h"

#define FL_PPQ 960                      /* ticks a beat */
#define FL_BAR (4 * FL_PPQ)             /* a bar of 4/4. The song's own bar is FL.bar: the METER of the setup page */
#define FL_MAXBARS 16                   /* (13 in 5/4: a loop's places are counted in sixteen bits) */
#define FL_NOTES 512                    /* notes a loop can hold */
#define FL_NKEY 27                      /* the FM-1's keys, F3 (MIDI 53) to G5 */
#define FL_KEY0 53
#define FL_NFXKEY 16                    /* the white keys: while FX is held each holds an effect */
#define FL_NSEC 3                       /* the song's sections: A, B, C */
#define FL_CHAIN 16                     /* a chain of sections (SEQ held, several tapped): its places */

enum { FL_B_FX, FL_B_SEL, FL_B_ENV, FL_B_LFO, FL_B_EDIT, FL_B_GLO, FL_B_HOME, FL_B_SAVE, FL_B_ARP, FL_B_SEQ,
       FL_B_PLAY, FL_B_REC, FL_B_OCTDN, FL_B_OCTUP, FL_NB };
enum { FL_E_SELECT, FL_E_ALGO, FL_E_PRESET, FL_E_K1, FL_E_K2, FL_E_K3, FL_E_K4, FL_NE };

/* a note of a loop: eight bytes. On DRUMS note is the drum; on CHORDS it is the white key and flags hold what the
 * black keys did to the chord; on BASS and LEAD it is the key as played, mapped to the song's key when it sounds */
typedef struct {
    uint16_t at, len;                   /* ticks from the loop's start; how long */
    uint8_t note, vel, take, flags;
} fl_ev;
#define FL_EV_MODS 0x3Fu                /* the first six chord changes; the other five ride in note's top four bits and
                                           vel's top bit (fl_seq.c: ev_pack) */
#define FL_EV_SKIP 0x40u                /* just played by hand a moment ahead of here: not again this pass */
#define FL_EV_HIDE 0x80u                /* taken back (REC held brings it back) */

typedef struct {
    fl_ev ev[FL_NOTES];
    uint16_t n;                         /* notes held, the hidden ones too */
    uint16_t next;                      /* the next one the playhead meets */
    uint8_t bars;                       /* the loop's length; 0: no loop yet */
    uint8_t takes;                      /* layers that sound */
    uint8_t mute;
    uint8_t style;                      /* how the part plays by itself; 0: it does not (CHORDS: block chords) */
    uint8_t rec;                        /* 0 no, 1 waiting for the first note, 2 recording a first take, 3 adding a layer */
    uint8_t fresh;                      /* the next recorded note starts a new take */
    uint8_t take;                       /* the newest take's number */
    uint8_t undo;                       /* REC held: 0 nothing, 1 takes the newest take back, 2 brings it back, 3 brings a wiped loop back */
    uint8_t bars_was;                   /* the length before it was wiped */
    uint8_t full;
    int8_t oct;                         /* the keys' octave shift */
    int32_t origin;                     /* a first take: the tick its first bar began at */
    int32_t done;                       /* how far the playhead has gone through the loop, ticks */
#ifndef FL_VIBE
    /* (FM-1 2.3) FADE: the takes that sound (a bit each, as recount finds them), and those begun while FADE was on:
     * each of those pushes every older layer back a step (fl_seq.c, "fading layers") */
    uint8_t vis[32], fb[32];
#endif
} fl_track;

enum { FL_MSG_NONE, FL_MSG_KEPT, FL_MSG_NOKEEP, FL_MSG_UNDO, FL_MSG_REDO, FL_MSG_WIPED, FL_MSG_BACK, FL_MSG_FULL,
       FL_MSG_NEW, FL_MSG_RESET, FL_MSG_STYLE, FL_MSG_SOUND, FL_MSG_TEMPO, FL_MSG_PROG, FL_MSG_OCT,
       FL_MSG_MUTE, FL_MSG_LATCH, FL_MSG_NOUNDO, FL_MSG_LOOP, FL_MSG_SAVED,
       FL_MSG_LOCK, FL_MSG_FREE, FL_MSG_FXSWAP, FL_MSG_ASNEW, FL_MSG_FXNEW,
       FL_MSG_SEC, FL_MSG_SECNEXT, FL_MSG_STAY, FL_MSG_FILL, FL_MSG_SECONLY, FL_MSG_SECBACK, FL_MSG_NOMETER,
       FL_MSG_EDIT, FL_MSG_NOEDIT, FL_MSG_DELETED, FL_MSG_UNDELETED, FL_MSG_CHAIN, FL_MSG_UNCHAIN, FL_MSG_PARTY,
       FL_MSG_ASPLAYED, FL_MSG_SVAL, FL_MSG_ROW, FL_MSG_ROWHOME, FL_MSG_KEYSLATCH, FL_MSG_UNLATCH, FL_MSG_LASTBACK,
       FL_MSG_MOVE, FL_MSG_SPACENEW, FL_MSG_ARPKEPT, FL_MSG_ARPNOKEEP, FL_MSG_BAND, FL_MSG_INTEN,
       FL_MSG_NEWBAND, FL_MSG_BANDBACK, FL_MSG_FROMPC
#ifndef FL_VIBE
       , FL_MSG_ERASE, FL_MSG_ERASED, FL_MSG_ERASEBACK  /* (FM-1 2.3) the erase head: down, let go, brought back */
#else
       , FL_MSG_KNOB     /* (VIBE 2.9.3) a knob pushed: its value as it was made, or yours again */
#endif
};
/* the SPACE page's values: the engine's eight (FL_SP_*), then each part's ECHO send and its ROOM send (0..10, 5 as the
 * sound was made; ROOM 11: ROOM ONLY, the part's own sound gone, heard through the room at twice its send and the echo
 * as its ECHO send says). Four rows of four (SELECT) */
#define FL_NSPV (FL_NSPACE + 2 * FL_NPART)
#define FL_SP_SEND_HOME 5
#define FL_LEVEL_HOME 22                /* a part's level in a new song, of 32 */
#define FL_SP_ROOMONLY 11
/* The user arps: ARP held and SAVE keeps the part's style, its four values, its FEEL and ECHO rows, PATTERN's run and
 * MUTATE's figure as they play now, in U1..U8. The eight are the machine's, shared by every song (the app keeps them
 * in the flash beside the song); a song that picks one keeps its own copy, so it plays the same if the slot changes */
#define FL_NUSER 8
#define FL_USTYLE 16                    /* a track's style number for U1 (U8: FL_USTYLE + 7) */
typedef struct {
    uint8_t base;                       /* the style it plays, of the part it is on (0: none, not one a song kept) */
    uint8_t len;                        /* PATTERN: the LENGTH its run was kept at (another LENGTH: a new run) */
    uint8_t v[4];
    uint32_t lane;                      /* PATTERN: the dice its run came from (0: none kept) */
    uint8_t row[2][4];                  /* its own FEEL and ECHO rows (the part's other styles share theirs) */
    int8_t semi[16];                    /* MUTATE's figure as it was kept: where its drift starts from */
    uint8_t from[16];
} fl_ucopy;
typedef struct {
    uint8_t used, chords;               /* kept from CHORDS (1) or LEAD (0) */
    uint8_t base, len, v[4], row[2][4];
    uint32_t lane;
    int8_t semi[16];
    uint8_t from[16];
} fl_uslot;
extern fl_uslot fl_bank[FL_NUSER];
extern uint32_t fl_bank_gen;            /* counts each change: the app writes the bank when it differs */
#define FL_BANK_MAX (4 + FL_NUSER * 52)
int fl_seq_bank_save(uint8_t *buf, int max);    /* the bank as bytes (the count), and back (1: it was one) */
int fl_seq_bank_load(const uint8_t *buf, int n);

/* an effect key: which of the pool's effects it holds, and that effect's three values as this key has them */
typedef struct {
    uint8_t type, v[FL_NFXP];
} fl_fxslot;
enum { FL_LED_GREEN = 1, FL_LED_RED = 2, FL_LED_GREEN_DIM = 4 };
enum { FL_SET_KEY, FL_SET_SCALE, FL_SET_METER, FL_SET_KEYS, FL_SET_QUANT, FL_SET_COUNT, FL_SET_LOOP,
#ifndef FL_VIBE
       FL_SET_FADE,                     /* (FM-1 2.3) FADE: OFF, 1..10 */
#endif
       FL_SET_CLICK, FL_SET_CLICKLVL, FL_SET_LAT, FL_SET_PARTY, FL_NSET };
#define FL_FADE_MAX 10
/* the DICE page (GLO again on the setup page): the four knobs are how far each part improvises on its loop; these
 * rows say with which dice, how long one variation holds, and how often the loop comes back as it was played */
enum { FL_DICE_ROLL, FL_DICE_HOLD, FL_DICE_RETURN, FL_NDICE };
#define FL_IMP_MAX 10
enum { FL_LOOP_AUTO, FL_LOOP_1, FL_LOOP_2, FL_LOOP_4, FL_LOOP_8, FL_LOOP_16, FL_LOOP_PROG, FL_NLOOP };
enum { FL_CLICK_OFF, FL_CLICK_AUTO, FL_CLICK_ON };

typedef struct {
    /* ---- the song (what is saved) ---- */
    uint16_t tempo;                     /* beats a minute, 40..240 */
    uint8_t key, scale;                 /* 0..11, 0..FL_NSCALE-1 */
    uint8_t meter;                      /* 0..FL_NMETER-1: 4/4, 3/4, 5/4, 7/8. It can change only while there are no loops */
    uint8_t in_key;                     /* KEYS: 0 PIANO, 1 IN KEY (the white keys of BASS and LEAD follow the song's
                                           key), 2 CHORD (and the chord's notes; the black keys are moves) */
    uint8_t quant;                      /* 0 off, 1 a 32nd, 2 a 16th, 3 an 8th */
    uint8_t countin;                    /* bars counted in before a recording from a stop, 0..2 */
    uint8_t loop_len;                   /* FL_LOOP_*: a first take closes by itself after that many bars (AUTO: when REC
                                           is pressed; PROG: the progression's length) */
    uint8_t click, click_lvl;           /* FL_CLICK_*: never, until the drums give the time, always; 0..10 */
    uint8_t lat_ms;                     /* key to ear, for where a recorded note lands */
    uint8_t prog;                       /* the progression of the section that plays, 0 FREE */
    uint8_t level[FL_NPART];            /* 0..32 */
    fl_fxslot fx_slot[FL_NFXKEY];       /* what each effect key holds */
    fl_track *tr;                       /* the four loops of the section that plays (see "the sections" in fl_seq.c) */
    uint8_t sec;                        /* the section the song is in, 0..2 = A..C */
    uint8_t sec_own;                    /* the sections that have loops of their own, a bit each; the others are the
                                           same as the one they were come to from, until something is changed in them */
    uint8_t sec_prog[FL_NSEC];          /* the progressions of the sections that do not play */
    uint8_t chain[FL_CHAIN];            /* a chain: the sections in the order they play, each once round (0..2) */
    uint8_t chain_n;                    /* its length; 0: no chain, the section plays on */
    uint8_t chain_at;                   /* the place in it that plays */
    uint8_t party;                      /* PARTY on the setup page: all four creatures in hats throw one */
#ifndef FL_VIBE
    uint8_t fade;                       /* (FM-1 2.3) FADE: 0 OFF; 1..10, how far each new layer pushes the older
                                           ones back (a tenth of their level each, up to all of it) */
#endif
    uint8_t imp[FL_NPART];              /* IMPROVISE (the DICE page's knobs): how far each part plays away from its loop,
                                           0 (the loop as played, note for note) .. FL_IMP_MAX */
    uint8_t dice;                       /* ROLL: the dice the parts improvise and WANDER walks with, 1..99 */
    uint8_t hold;                       /* HOLD: a variation plays 1, 2 or 4 times round (0..2) */
    uint8_t ret;                        /* RETURN: the loop as played comes back every 2nd, 4th or 8th variation, or
                                           never (0..3) */
    uint8_t sval[2][FL_NSTYLE_MAX][4];  /* each style's four values (the LEAD's [0], the CHORDS' [1]): ARP held, K1..K4 */
    uint8_t arow[2][2][4];              /* the FEEL and ECHO rows the machine's arpeggio styles of a part share (LEAD
                                           [0], CHORDS [1]): ARP held, PRESET to the row, K1..K4 (a kept arp has its
                                           own) */
    fl_ucopy ust[2][FL_NUSER];          /* the user arps (U1..U8) as this song has them, LEAD [0], CHORDS [1]: a track
                                           whose style is FL_USTYLE + k plays ust[part][k], with its rows and figure */
    /* ---- now ---- */
    uint8_t part;                       /* the chosen part */
    uint8_t run;                        /* 0 stopped, 1 counting in, 2 playing */
    uint8_t rec;                        /* the REC switch */
    uint8_t closing;                    /* REC was pressed early: it goes off by itself when the loop comes round */
    uint8_t sec_next;                   /* the section the song goes to at the next bar line, 1..3; 0: it stays */
    uint8_t sec_last;                   /* the section it was in before: where a tap of SEQ goes */
    uint8_t fill;                       /* the drums play a fill to the end of the bar */
    uint8_t seq_held;                   /* SEQ is held: the four part buttons are A, B, C and FILL */
    int32_t tick;                       /* the place in the song (negative while counting in) */
    int32_t bar;                        /* a bar of the song's meter, in ticks */
    uint8_t beat_flash;                 /* 1 on a beat, 2 on a bar's first: the view takes it and puts 0 back */
    /* the chord that sounds */
    fl_chord chord;
    uint8_t chord_on;                   /* one has sounded since the start */
    uint8_t chord_deg, chord_live;
    uint16_t chord_mods;
    uint16_t mods_held, mods_latch;
    uint16_t moves_held, moves_latch;   /* KEYS = CHORD: the moves (FL_MV_*) held on black keys, and those that stay on */
    int8_t prog_step;                   /* the progression's step that plays, -1 none */
    /* effects: the keys held, the keys locked; the key whose effect the knobs turn (1..16, 0: none is held) */
    uint16_t fx_held, fx_latch;
    uint8_t fx_focus;
    /* the page */
    uint8_t setup;                      /* a page is open: 1 SETUP, 2 DICE, 3 SPACE (GLO goes round them, HOME back) */
    uint8_t setup_row;
    /* SPACE: the shared echo and room as the song has them (fl_engine.h FL_SP_*), the row of four the knobs turn
     * (SELECT), the one turned last, and the space PRESETS chose last (FL_NSPPRE: the player's own) */
    uint8_t space[FL_NSPV], space_row, space_k, space_pre;
    uint8_t dice_row;
    uint8_t edit;                       /* the note editor is open (KEEP held): the knobs move the chosen note */
    int16_t edit_i;                     /* the chosen note: its place in the chosen part's loop, -1 none */
    uint8_t fx_layer;                   /* FX is held */
#ifndef FL_VIBE
    uint8_t erase;                      /* (FM-1 2.3) the erase head is down (REC pressed while FX was held): the
                                           chosen part's notes go as the playhead passes them, until REC comes up */
#endif
    uint8_t style_page;                 /* ARP is held: SELECT the part's style, K1..K4 its values, HOME off */
    uint8_t style_row;                  /* and which row of knobs: FL_ROW_VALUES, FEEL or ECHO (PRESET) */
    uint8_t latch;                      /* the lead's keys play on after they are let go (ARP tapped while they are held) */
    uint8_t last_song;                  /* the app keeps a song from before (the FM-1 starts with a new one): HOME held
                                           on a song with no loops asks for it back (want_last), and the app loads it */
    uint8_t want_last;
    uint8_t msg, msg_part, msg_fx;      /* a word to show for a moment (about which part, which effect key or section), and when */
    uint32_t msg_ms;
    uint32_t now_ms;
    uint32_t keys_down;
    uint16_t drum_lit;                  /* the drums that have just sounded */
    uint8_t last_drum;                  /* the pad played last (a roll rolls it) */
    /* the lights: keys at three levels, buttons at two */
    uint32_t led_key, led_key_mid, led_key_dim;
    uint32_t led_btn, led_btn_dim;
    uint8_t led_play;                   /* PLAY's two lights: FL_LED_* */
} fl_seq_t;
extern fl_seq_t FL;

void fl_seq_init(void);
void fl_seq_key(int key, int down, uint32_t ms);
void fl_seq_button(int button, int down, uint32_t ms);
void fl_seq_turn(int enc, int clicks);
#ifdef FL_VIBE
void fl_seq_push(int i);                /* (VIBE 2.9.3) knob i (0..3) pushed: the value it turns now goes back to how it
                                           was made; pushed again: to what you had (the audio flow) */
void fl_seq_band_ask(int d);            /* (VIBE 2.10) the picture's NEW BAND: 0 a new one, else so many bands on */
void fl_seq_hush(uint32_t ms);          /* (VIBE 2.10.2) STOP while the song stands: every note and drum that still sounds
                                            ends, the keys that are down let go, and the lead's that were latched; the app
                                            empties the echo and the room (fl_eng_hush). ms: as for fl_seq_key */
int fl_seq_band_now(void);              /* the band that waits for its line, or the one that plays: fl_seq_band_name's; -1 none */
#define FL_E_BAND FL_E_ALGO             /* the knob that picks a band by name while PLAY is held: the VIBE's DATA ... */
#else
#define FL_E_BAND FL_E_SELECT           /* ... the FM-1's SELECT (on the VIBE A, in its place, chooses the part) */
#endif
void fl_seq_latency(int ms);            /* key to ear on this machine, 0..40 ms (the setup page's LATENCY; 12 by default) */
void fl_seq_say(int msg);               /* a word on the screen for a moment (FL_MSG_*): the app's own, as FL_MSG_SAVED */
/* n stereo frames (a multiple of 32), interleaved, 24-bit; gain 0..1; now_ms: the clock the presses were stamped with */
void fl_seq_render(int32_t *lr, uint32_t n, float gain, uint32_t now_ms);
/* (FM-1 2.2, MIDI out) called after each 32 frames fl_seq_render made, with where they begin in its n (0: none). It
 * reads the engine's voices and drums as they were heard, and the clock below; it changes nothing of the player's */
extern void (*fl_seq_chunk)(uint32_t off);
int32_t fl_seq_free_tick(void);         /* a clock that never stops (ticks, FL_PPQ a beat, wraps at 2^30): the tempo's */
unsigned fl_seq_starts(void);           /* counts each start of the song from its top (a count-in's too) */

/* for the picture and the tests */
int fl_seq_stage(int part);             /* 0 an egg (no loop), 1..3 as layers are added */
void fl_seq_band_offer(void);           /* a song as the machine starts it: its first PLAY brings in the band (drums, bass,
                                           chords on a progression); REC first, HOME held, a style or a loop: no band */
int fl_seq_band_offered(void);          /* (the offer stands: the first hint says PLAY: THE BAND) */
/* (2.2) NEW: PLAY held brings in a new band (fl_seq.c says what it changes). While the song runs it waits for the bar
 * line: fl_seq_band_waits. What it brought, for the screen: its kit and progression (its chords' style when the chords
 * play a loop of their own), "SONIC KIT, LUCKY"; buf: 32 bytes. The bands' names, for the tests and the manual */
int fl_seq_band_waits(void);
const char *fl_seq_band_what(char *buf);
int fl_seq_nband(void);
const char *fl_seq_band_name(int i);
int fl_seq_band_bad(void);               /* (the tests) the names in the bands that no list has: 0 */
int fl_seq_has_loops(void);             /* any section has a loop, or one being recorded (a song worth keeping) */
int fl_seq_notes(int part);             /* notes that sound */
int fl_seq_countin(void);               /* beats left of the count-in, 0 when not counting */
int fl_seq_pulse(void);                 /* the counted beat of the bar the song is in, 0 the first; -1 when stopped */
int32_t fl_seq_heard(void);             /* the song's place that is in the air now, ticks: where a playhead belongs */
const char *fl_seq_style_name(int part);
/* the chosen part's style page (ARP held): the engine that plays its style (FL_SE_*), and its values */
int fl_seq_style_engine(int part);
const uint8_t *fl_seq_style_vals(int part);
int fl_seq_style_step(int part, int i, int *n);    /* the page's picture: step i of the figure (-1 a rest) */
int fl_seq_style_row(int part);         /* the row of knobs the page shows: FL_ROW_* (VALUES for a style not of the
                                           arpeggio's kin) */
const uint8_t *fl_seq_row_vals(int part, int row);  /* the FEEL or ECHO row the part's style plays (a kept arp's own) */
/* (VIBE 2.5.0) the DAW's parameters, set as the knobs or buttons would: a part's level 0..32, asleep or awake, a SPACE
 * value (0..FL_NSPV-1, as the SPACE page numbers them) */
void fl_seq_set_level(int p, int v);
void fl_seq_set_mute(int p, int on);
void fl_seq_set_space(int k, int v);
/* INTENSITY (VIBE 2.6.0, FM-1 2.1): the band from the kick alone (0) up to all of it (FL_INTEN_MAX), layer by layer, as
 * the loops and the band play (fl_seq.c says what each level brings in). Set in the audio flow */
#define FL_INTEN_MAX 7
void fl_seq_set_intensity(int v);
int fl_seq_intensity(void);
const char *fl_seq_intensity_name(int v);           /* what the level brings in: "KICK" .. "ALL" */
static inline int fl_seq_inten_out(int part)        /* INTENSITY has taken the part out: none of its notes are heard (the
                                                       bass's on the beat are from level 3; the drums are, the kick) */
{
    int lv = fl_seq_intensity();
    return part == FL_BASS ? lv < 3 : part == FL_CHORDS ? lv < 5 : part == FL_LEAD ? lv < 6 : 0;
}
void fl_seq_follow(int playing, float bpm, int32_t pos, int32_t bar);
                                        /* a host leads: its tempo (0 none), play, place in its bar (VIBE edition) */
#ifndef FL_VIBE
void fl_seq_follow_top(int32_t ticks);  /* (FM-1 SYNC) the start that fl_seq_follow makes next: a host at most this far
                                           into its bar has the span from the top played at once (0: straight there) */
void fl_seq_follow_join(void);          /* (FM-1 SYNC) the follow that fl_seq_follow begins next is PLAY pressed while
                                           the host plays: the song goes to the host's place at once, however close */
#endif
void fl_seq_party(void);                /* the picture: all four wear their hats (the player sounds the fanfare) */
/* the rows of the setup page (0..FL_NSET-1), then of the DICE page (FL_NSET + FL_DICE_*), then SPACE's settings
 * (FL_NSET + FL_NDICE + FL_SP_*) */
#define FL_NSPPRE 8
int fl_seq_space_n(int k);              /* how many values SPACE value k has */                     /* the spaces PRESETS turns through on the SPACE page */
const char *fl_seq_space_pre(int i);    /* a space's name; FL_NSPPRE: "OWN" */
const char *fl_seq_set_name(int row);
const char *fl_seq_set_value(int row, char *buf);
int fl_seq_row(void);                   /* the row chosen on the page that is open, numbered as above */
/* the part plays a variation of its loop now (IMPROVISE above 0, and the dice say this time round is not the loop as
 * played): its number, 0 when it plays its loop as played */
int fl_seq_imp_now(int part);
const char *fl_seq_msg_text(char *buf);
int fl_seq_white(int key);              /* a key's place among the white keys 0..15, or -1 */
int fl_seq_sec_src(void);               /* the section whose loops play: FL.sec itself, or the one it is the same as */
int fl_seq_sec_back(void);              /* SEQ and HOME held would now give the other sections their loops back */
int fl_seq_chain_building(void);        /* SEQ is held and sections tapped in it: how many (the chain being made) */
const uint8_t *fl_seq_chain_new(void);  /* and which */
int fl_seq_sec_bars(void);              /* once round the section that plays, in bars (a chain moves on after it) */
int fl_seq_click_on(void);              /* the metronome sounds now */
/* the note editor's four values as the screen names them (k 0..3: NOTE, START, LENGTH or LEVEL, PITCH or DRUM or
 * CHORD); buf: 16 bytes */
const char *fl_seq_edit_name(int k);
const char *fl_seq_edit_value(int k, char *buf);
const char *fl_seq_fx_label(int fxkey, char *buf);      /* what effect key 0..15 holds, as the screen names it; buf: 12 bytes */
/* the song as bytes (settings, sounds, knobs, loops), and back; the count written, 0 when it does not fit or is not one */
int fl_seq_save(uint8_t *buf, int max);
#ifndef FL_VIBE
int fl_seq_fade_shade(int part, uint8_t *shade);    /* (FM-1 2.3) FADE, for the picture: shade[256] by take, 0..3 */
#endif
int fl_seq_load(const uint8_t *buf, int n);
#ifdef FL_VIBE
#define FL_NOW_MAX (8 + FL_NFXKEY)
int fl_seq_now_save(uint8_t *buf);       /* what is locked and latched as a DAW saves its project, FL_NOW_MAX bytes */
void fl_seq_now_load(const uint8_t *buf, int n);
#endif
#define FL_SONG_MAX (64 + 4 + 4 * FL_NFXKEY + 16 + FL_NSEC * FL_NPART * (16 + FL_NOTES * 8) + 3 + 6 * FL_NPART * FL_KMEM + \
                     4 + FL_CHAIN + 2 + FL_NPART + 3 + 4 + 4 * (FL_NCSTYLE + FL_NLSTYLE) + 2 + 16 + 3 + FL_NSPV + \
                     3 + 2 * FL_NUSER * 10 + 2 * 32 + 3 + 2 * FL_NUSER * 41 + FL_SONG_FD)
#ifndef FL_VIBE
#define FL_SONG_FD (4 + FL_NSEC * FL_NPART * 33)    /* (FM-1 2.3) "FD": FADE, and each loop's layers that push */
#else
#define FL_SONG_FD 0
#endif
