/* LOOPTRON – shared declarations between the control flow (events, draw, chop analysis) and the audio flow (engine).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Two flows (README "Two flows"): every shared value says who writes it. 32-bit values with one writer are safe as they
 * are; everything bigger goes through the command ring (control -> audio) or a counter hand-shake. */
#ifndef LT_SHARED_H
#define LT_SHARED_H
#include "vibe.h"

#define LT_TRACKS   4
#define LT_MAXF     2000000           /* frames per track buffer (41.6 s at 48 kHz, 20.8 s at 96 kHz), int16 mono */
#define LT_SLICES   16
#define LT_FX       12
#define LT_SOUNDS   12

/* ---- parameters ---------------------------------------------------------------------------------------------- */
enum {                                                      /* per track (instrument + tape) */
  TK_SOUND, TK_WAVE, TK_GLIDE, TK_VDLY, TK_VDEP, TK_VRATE, TK_ATK, TK_DEC, TK_SUS, TK_REL,
  TK_ARP, TK_ARPSPD, TK_SWEEP, TK_ECHO, TK_FB, TK_AGE, TK_COUNT
};
enum {
  P_FXPICK, P_FXDEPTH, P_DRIVE, P_INPUT, P_MONITOR, P_AFTER, P_FXBUS, P_VOLUME,
  P_CHSENS, P_CHSLICES, P_CHTUNE, P_CHDECAY, P_KEYSL,
  P_MIX,                                                    /* mix_<n>_level, _pan, _mute for n = 1..4 (SDK 11) */
  P_SELECT = P_MIX + 3 * LT_TRACKS,                         /* mix_select 1..4 */
  P_TRACK0,                                                 /* then TK_COUNT per track */
  P_COUNT = P_TRACK0 + TK_COUNT * LT_TRACKS
};
#define PT(t, k) (P_TRACK0 + (t) * TK_COUNT + (k))
#define PM_LEVEL(t) (P_MIX + (t) * 3)
#define PM_PAN(t)   (P_MIX + (t) * 3 + 1)
#define PM_MUTE(t)  (P_MIX + (t) * 3 + 2)

enum { W_P12, W_P25, W_P50, W_TRI, W_NOISE, W_METAL, W_WAVEA, W_WAVEB, W_DRUMS, W_COUNT };
enum { ARP_OFF, ARP_HELD, ARP_MAJ, ARP_MIN, ARP_OCT, ARP_FIFTH, ARP_COUNT };

/* ---- control -> audio --------------------------------------------------------------------------------------- */
enum { C_NOTE_ON = 1, C_NOTE_OFF, C_TRACK, C_SLICE_ON, C_SLICE_OFF, C_INSTR, C_PLAY_ALL, C_STOP_ALL, C_CLEAR_ALL,
       C_SLICES, C_CAPTURE };
enum { TA_CYCLE, TA_UNDO, TA_CLEAR, TA_REV, TA_SPEED, TA_DUB };
typedef struct { uint8_t cmd, a, b, pad_; float v; uint32_t lo, hi; } lt_cmd;   /* lo/hi: the frame heard (0 = now) */
void lt_send(int cmd, int a, int b, float v);                /* control flow only (the frame heard: vibe_event_heard) */
void lt_send_at(int cmd, int a, int b, float v, int has, uint64_t heard);   /* … with a frame heard of its own */

extern volatile uint32_t lt_fx_mask;                         /* control: bit i = punch-in effect i held */
extern volatile int32_t  lt_sel;                             /* control: the selected track 0..3 */
extern volatile int32_t  lt_input_on;                        /* control: 1 = the audio input is switched on */
extern volatile float    lt_bend, lt_modw;                    /* control: MIDI pitch bend (semitones), mod wheel 0..1 */

/* the slice table (auto-cut): control fills slice_tab[n ^ 1] and then publishes slice_gen = n + 1 */
typedef struct { int32_t track, count, start[LT_SLICES + 1]; } lt_slices;
extern lt_slices lt_slice_tab[2];
extern volatile uint32_t lt_slice_gen;

/* ---- audio -> control (the display) ------------------------------------------------------------------------- */
enum { TS_EMPTY, TS_REC, TS_PLAY, TS_DUB };
typedef struct {
  volatile int32_t state[LT_TRACKS], len[LT_TRACKS], pos[LT_TRACKS], cur[LT_TRACKS], undo[LT_TRACKS], target[LT_TRACKS],
                   master_len, running, beats, slice_on, note, fx_active, rec_frames[LT_TRACKS],
                   speed[LT_TRACKS], rev[LT_TRACKS], capturing;
  volatile float peak[LT_TRACKS], out_peak, in_peak, bpm, fx_level;
  volatile uint32_t blocks;
} lt_state_t;
extern lt_state_t lt_st;
extern int16_t lt_buf[LT_TRACKS][2][LT_MAXF];                /* the loops (audio writes; control only reads to chop) */

void lt_engine_init(float sr);
void lt_engine_audio(const float *in, float *l, float *r, int frames);
const char *lt_sound_name(int s);
void lt_sound_preset(int s, float *tk);                      /* fills TK_WAVE .. TK_ECHO */
extern const char *const LT_FX_NAME[LT_FX];
extern const char *const LT_WAVE_NAME[W_COUNT];
extern const char *const LT_ARP_NAME[ARP_COUNT];

#endif
