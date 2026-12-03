/* LOOPTRON – the audio flow: a chiptune voice, four loop tracks on tape, auto-cut slices and punch-in effects.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Everything in this file runs in vibe_on_audio (the audio flow) except lt_send / lt_engine_init and the tables.
 * The control flow talks to it only through the command ring, lt_fx_mask / lt_sel / lt_input_on, the slice table and
 * the parameters (read once per block). */
#include "lt_shared.h"
#include "vibe_dsp.h"

int16_t lt_buf[LT_TRACKS][2][LT_MAXF];
lt_state_t lt_st;
lt_slices lt_slice_tab[2];
volatile uint32_t lt_slice_gen;
volatile uint32_t lt_fx_mask;
volatile int32_t lt_sel, lt_input_on;
volatile float lt_bend, lt_modw;

static float SR;

/* One-pole factors of our own. The SDK's vd_coef goes through vd_exp2, whose series is 8.6e-5 too low just under a
   whole number - exactly where a factor close to 1 lives - so no decay, release, glide or smoothing could be longer
   than about a quarter of a second (0.7 s asked gave 0.18 s at 48 kHz, 0.10 s at 96 kHz). This 2^x rounds to the
   nearest whole number and runs the series over -0.5 .. 0.5 with two more terms: right to 3e-7. */
static float lt_exp2(float x)
{
  if (x < -100.0f) return 0.0f;
  if (x > 100.0f) x = 100.0f;
  int i = (int)(x + 100.5f) - 100;
  float f = x - (float)i;
  float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.00015404f)))));
  union { float f; uint32_t u; } e; e.u = (uint32_t)(i + 127) << 23;
  return p * e.f;
}
static float lt_coef(float seconds, float sr) { return seconds <= 0 ? 0.0f : lt_exp2(-1.442695f / (seconds * sr)); }   /* 1/e of the way in `seconds` */

/* ================================================================ tables ========================================= */
const char *const LT_FX_NAME[LT_FX] = { "REPEAT 1", "REPEAT 1/2", "REPEAT 1/4", "RISE", "REVERSE", "TAPE STOP", "HALF",
  "WOBBLE", "CRUSH", "LOWPASS", "GATE", "ECHO" };
const char *const LT_WAVE_NAME[W_COUNT] = { "PULSE 12", "PULSE 25", "PULSE 50", "TRIANGLE", "NOISE", "METAL", "WAVE A",
  "WAVE B", "DRUMS" };
const char *const LT_ARP_NAME[ARP_COUNT] = { "OFF", "HELD", "MAJOR", "MINOR", "OCTAVE", "FIFTH" };

/* the sounds: wave, glide, vib delay, vib depth, vib rate, attack, decay, sustain, release, arp, arp speed, sweep, echo */
typedef struct { const char *name; float v[13]; } sound;
static const sound SOUNDS[LT_SOUNDS] = {
  { "HERO LEAD",   { W_P25,  0.05f, 0.25f, 0.45f, 6.5f, 0.0f,  0.40f, 0.70f, 0.08f, ARP_OFF,  2, 0,   0.25f } },
  { "PULSE LEAD",  { W_P50,  0.03f, 0.35f, 0.30f, 5.5f, 0.0f,  0.30f, 0.80f, 0.10f, ARP_OFF,  2, 0,   0.15f } },
  { "THIN LEAD",   { W_P12,  0.08f, 0.20f, 0.50f, 7.0f, 0.0f,  0.50f, 0.60f, 0.10f, ARP_OFF,  2, 0,   0.30f } },
  { "TRI BASS",    { W_TRI,  0.02f, 0.00f, 0.00f, 6.0f, 0.0f,  0.30f, 0.90f, 0.04f, ARP_OFF,  2, 0,   0.00f } },
  { "PULSE BASS",  { W_P50,  0.00f, 0.00f, 0.00f, 6.0f, 0.0f,  0.15f, 0.35f, 0.03f, ARP_OFF,  2, 0,   0.00f } },
  { "CHORD ARP",   { W_P25,  0.00f, 0.30f, 0.15f, 6.0f, 0.0f,  0.25f, 0.60f, 0.10f, ARP_HELD, 2, 0,   0.20f } },
  { "OCTAVE ARP",  { W_P12,  0.00f, 0.00f, 0.00f, 6.0f, 0.0f,  0.30f, 0.50f, 0.08f, ARP_OCT,  1, 0,   0.20f } },
  { "WAVE PAD",    { W_WAVEA,0.00f, 0.50f, 0.20f, 5.0f, 0.25f, 0.60f, 0.70f, 0.60f, ARP_OFF,  2, 0,   0.35f } },
  { "WAVE BELL",   { W_WAVEB,0.00f, 0.30f, 0.15f, 5.0f, 0.0f,  0.80f, 0.00f, 0.50f, ARP_OFF,  2, 0,   0.30f } },
  { "PEW ZAP",     { W_P50,  0.00f, 0.00f, 0.00f, 6.0f, 0.0f,  0.18f, 0.00f, 0.05f, ARP_OFF,  2, 24,  0.00f } },
  { "NOISE FX",    { W_NOISE,0.00f, 0.00f, 0.00f, 6.0f, 0.0f,  0.35f, 0.00f, 0.10f, ARP_OFF,  2, 12,  0.20f } },
  { "CHIP DRUMS",  { W_DRUMS,0.00f, 0.00f, 0.00f, 6.0f, 0.0f,  0.30f, 0.00f, 0.10f, ARP_OFF,  2, 0,   0.00f } },
};
const char *lt_sound_name(int s) { return SOUNDS[s < 0 ? 0 : s >= LT_SOUNDS ? LT_SOUNDS - 1 : s].name; }
void lt_sound_preset(int s, float *tk)
{
  const sound *d = &SOUNDS[s < 0 ? 0 : s >= LT_SOUNDS ? LT_SOUNDS - 1 : s];
  for (int i = 0; i < 13; i++) tk[TK_WAVE + i] = d->v[i];
}

/* ================================================================ command ring =================================== */
#define QN 256
static lt_cmd q[QN];
static volatile uint32_t qw, qr;
void lt_send(int cmd, int a, int b, float v)
{
  uint64_t h = 0;
  int has = vibe_event_heard(&h);
  lt_send_at(cmd, a, b, v, has, h);
}
void lt_send_at(int cmd, int a, int b, float v, int has, uint64_t h)
{
  uint32_t w = qw;
  if (w - qr >= QN) return;
  lt_cmd *c = &q[w % QN];
  c->cmd = (uint8_t)cmd; c->a = (uint8_t)a; c->b = (uint8_t)b; c->v = v;
  c->pad_ = (uint8_t)(has ? 1 : 0);
  c->lo = (uint32_t)h; c->hi = (uint32_t)(h >> 32);
  VIBE_RELEASE();
  qw = w + 1;
}

/* ================================================================ the chip voice ================================= */
#define NV 4
typedef struct {
  int note, gate, stage, held_note;
  float pitch, target, phase, nph, t, env, vel, vph, swp;
  uint32_t lfsr; unsigned age;
  /* drums */
  int drum; float dt_tone, dt_noise, tone_env, noise_env, tone_p0, tone_p1, tone_sweep;
} voice;
static voice V[NV];
static unsigned vage;
static int held[16], nheld;                     /* the mono voice's note stack (in order of pressing) */
static int arp_i; float arp_cnt;
static float bend, modw;                         /* MIDI bend (semitones) and mod wheel 0..1 (a copy a block) */
static float wave_a[32], wave_b[32];
static float tk[TK_COUNT];                       /* the selected track's sound, read once a block */
static int cur_instr;                            /* the track whose sound the keys play */

static float syn_echo[1 << 17]; static int syn_echo_w;

static void voice_start(voice *v, int note, float vel)
{
  v->note = note; v->gate = 1; v->stage = 1; v->vel = vel; v->t = 0; v->vph = 0; v->age = ++vage;
  v->target = (float)note;
  if (!(tk[TK_GLIDE] > 0.001f && v->env > 0.01f && v->held_note)) v->pitch = (float)note;
  v->held_note = 1;
  if (!v->lfsr) v->lfsr = 1;
}

/* the drums: what each key of the octave is (tone from -> to in semitones of the note, sweep s, tone and noise decay) */
typedef struct { float p0, p1, sweep, tdec, ndec, tone, noise; int metal; } drumdef;
static const drumdef DRUM[12] = {
  { 36, 12, 0.05f, 0.22f, 0.010f, 1.0f, 0.25f, 0 },   /* C  kick */
  { 72, 72, 0.01f, 0.02f, 0.015f, 0.6f, 0.50f, 1 },   /* C# rim */
  { 52, 45, 0.04f, 0.06f, 0.160f, 0.6f, 0.80f, 0 },   /* D  snare */
  { 60, 60, 0.01f, 0.00f, 0.120f, 0.0f, 0.90f, 0 },   /* D# clap / noise burst */
  { 45, 33, 0.12f, 0.25f, 0.020f, 1.0f, 0.15f, 0 },   /* E  low tom */
  { 52, 40, 0.10f, 0.22f, 0.020f, 1.0f, 0.15f, 0 },   /* F  mid tom */
  { 96, 96, 0.01f, 0.00f, 0.035f, 0.0f, 0.60f, 1 },   /* F# closed hat */
  { 59, 47, 0.09f, 0.20f, 0.020f, 1.0f, 0.15f, 0 },   /* G  high tom */
  { 96, 96, 0.01f, 0.00f, 0.060f, 0.0f, 0.55f, 1 },   /* G# pedal hat */
  { 84, 84, 0.01f, 0.00f, 0.700f, 0.0f, 0.70f, 0 },   /* A  crash */
  { 96, 96, 0.01f, 0.00f, 0.250f, 0.0f, 0.60f, 1 },   /* A# open hat */
  { 96, 36, 0.25f, 0.30f, 0.000f, 0.9f, 0.00f, 0 },   /* B  laser */
};

static void drum_start(int note, float vel)
{
  int pick = 0;
  for (int i = 0; i < NV; i++) { if (!V[i].stage) { pick = i; break; } if (V[i].age < V[pick].age) pick = i; }
  voice *v = &V[pick];
  const drumdef *d = &DRUM[note % 12];
  int oct = note / 12 - 4;                        /* the octave transposes the toms and the laser a little */
  v->drum = note % 12; v->stage = 1; v->gate = 0; v->vel = vel; v->t = 0; v->age = ++vage; v->note = note;
  v->tone_p0 = d->p0 + oct * 3; v->tone_p1 = d->p1 + oct * 3; v->tone_sweep = d->sweep;
  v->tone_env = d->tone; v->noise_env = d->noise;
  v->dt_tone = d->tdec > 0 ? lt_coef(d->tdec, SR) : 0; v->dt_noise = d->ndec > 0 ? lt_coef(d->ndec, SR) : 0;
  v->phase = 0; if (!v->lfsr) v->lfsr = 0x4321;
}

static int is_mono(void) { int w = (int)tk[TK_WAVE]; return !((w == W_WAVEA || w == W_WAVEB) && (int)tk[TK_ARP] == ARP_OFF); }

static void synth_note_on(int note, float vel)
{
  if ((int)tk[TK_WAVE] == W_DRUMS) { drum_start(note, vel); return; }
  if (is_mono()) {
    for (int i = 0; i < nheld; i++) if (held[i] == note) { for (int k = i; k < nheld - 1; k++) held[k] = held[k + 1]; nheld--; break; }
    if (nheld >= 16) { for (int k = 0; k < 15; k++) held[k] = held[k + 1]; nheld = 15; }
    held[nheld++] = note;
    voice *v = &V[0];
    if (nheld > 1 && v->gate) {                   /* legato: glide to it, the vibrato starts again (as the old games do) */
      v->target = (float)note; v->note = note; v->t = 0; v->vph = 0; v->vel = vel;
      if (tk[TK_GLIDE] <= 0.001f) v->pitch = (float)note;
      if ((int)tk[TK_ARP] != ARP_OFF) arp_cnt = 0;
    } else { v->held_note = v->gate; voice_start(v, note, vel); arp_i = 0; arp_cnt = 0; }
    return;
  }
  int pick = 0;
  for (int i = 0; i < NV; i++) { if (!V[i].stage) { pick = i; break; } if (V[i].age < V[pick].age) pick = i; }
  V[pick].held_note = 0; V[pick].env = 0; voice_start(&V[pick], note, vel);
}

static void synth_note_off(int note)
{
  if ((int)tk[TK_WAVE] == W_DRUMS) return;
  if (is_mono()) {
    for (int i = 0; i < nheld; i++) if (held[i] == note) { for (int k = i; k < nheld - 1; k++) held[k] = held[k + 1]; nheld--; break; }
    voice *v = &V[0];
    if (nheld > 0) { if (v->note != held[nheld - 1] && (int)tk[TK_ARP] == ARP_OFF) { v->note = held[nheld - 1]; v->target = (float)v->note; v->t = 0; v->vph = 0; if (tk[TK_GLIDE] <= 0.001f) v->pitch = v->target; } }
    else if (v->gate) { v->gate = 0; v->stage = 4; }
    return;
  }
  for (int i = 0; i < NV; i++) if (V[i].note == note && V[i].gate) { V[i].gate = 0; V[i].stage = 4; }
}

static void synth_all_off(void)
{
  nheld = 0;
  for (int i = 0; i < NV; i++) if (V[i].stage && V[i].stage != 4) { V[i].gate = 0; V[i].stage = 4; }
}

static inline float pulse(float p, float dt, float duty)
{
  float y = p < duty ? 1.0f : -1.0f;
  y += vd_blep(p, dt);
  float q2 = p - duty; if (q2 < 0) q2 += 1.0f;
  y -= vd_blep(q2, dt);
  return y;
}

static inline float tri32(float p)               /* the 2A03's 32-step triangle */
{
  int i = (int)(p * 32.0f) & 31;
  int s = i < 16 ? 15 - i : i - 16;
  return (s - 7.5f) / 7.5f;
}

static float beat_len = 24000;                   /* frames a beat: from the loop (or 120 BPM) */

/* one sample of the chip voice: the sum of the voices (mono) */
static float synth_tick(float *cv_note)
{
  float out = 0;
  int w = (int)tk[TK_WAVE];
  float atk = tk[TK_ATK], sus = tk[TK_SUS];
  float dcoef = lt_coef(tk[TK_DEC] * 0.35f + 0.001f, SR), rcoef = lt_coef(tk[TK_REL] * 0.35f + 0.001f, SR);
  float ainc = atk > 0.0005f ? 1.0f / (atk * SR) : 1.0f;
  float gcoef = tk[TK_GLIDE] > 0.001f ? lt_coef(tk[TK_GLIDE] * 0.5f, SR) : 0.0f;
  float vdly = tk[TK_VDLY], vdep = tk[TK_VDEP] + modw * 0.8f, vrate = tk[TK_VRATE] / SR;
  float sweep = tk[TK_SWEEP];
  int arp = (int)tk[TK_ARP];
  float inv = 1.0f / SR;
  for (int i = 0; i < NV; i++) {
    voice *v = &V[i];
    if (!v->stage) continue;
    if (v->drum >= 0 && w == W_DRUMS) {
      /* a drum: a triangle with a falling pitch and a burst of LFSR noise */
      float tt = v->t / v->tone_sweep; if (tt > 1) tt = 1;
      float pn = v->tone_p0 + (v->tone_p1 - v->tone_p0) * (1.0f - (1.0f - tt) * (1.0f - tt));
      float f = vd_mtof(pn);
      v->phase += f * inv; if (v->phase >= 1) v->phase -= 1;
      float s = tri32(v->phase) * v->tone_env;
      v->nph += (DRUM[v->drum].metal ? 0.9f : 0.45f);
      while (v->nph >= 1) { v->nph -= 1; uint32_t b = ((v->lfsr >> 0) ^ (v->lfsr >> (DRUM[v->drum].metal ? 6 : 1))) & 1; v->lfsr = (v->lfsr >> 1) | (b << 14); }
      s += ((v->lfsr & 1) ? 1.0f : -1.0f) * v->noise_env;
      v->tone_env *= v->dt_tone; v->noise_env *= v->dt_noise;
      v->t += inv;
      out += s * 0.45f * (0.4f + 0.6f * v->vel);
      if (v->tone_env < 0.0005f && v->noise_env < 0.0005f) v->stage = 0;
      continue;
    }
    if (w == W_DRUMS) { v->stage = 0; continue; }
    v->drum = -1;
    /* envelope (16 steps, as the old sound chips) */
    if (v->stage == 1) { v->env += ainc; if (v->env >= 1) { v->env = 1; v->stage = 2; } }
    else if (v->stage == 2) { v->env = sus + (v->env - sus) * dcoef; if (vd_absf(v->env - sus) < 0.001f) { v->env = sus; v->stage = 3; } if (sus <= 0.001f && v->env < 0.002f) { v->stage = 0; v->env = 0; v->held_note = 0; } }
    else if (v->stage == 4) { v->env *= rcoef; if (v->env < 0.002f) { v->env = 0; v->stage = 0; v->held_note = 0; continue; } }
    float envq = (float)(int)(v->env * 15.0f + 0.5f) * (1.0f / 15.0f);
    /* pitch: glide, the arpeggio, the delayed vibrato, the sweep, the bend */
    float note = v->target;
    if (arp != ARP_OFF && i == 0 && is_mono()) {
      static const int IV[ARP_COUNT][4] = { {0}, {0, 4, 7, 4}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 12, 0, 12}, {0, 7, 12, 7} };
      static const int IVN[ARP_COUNT] = { 1, 3, 4, 4, 2, 3 };
      arp_cnt += 60.0f * inv;
      if (arp_cnt >= tk[TK_ARPSPD]) { arp_cnt -= tk[TK_ARPSPD]; arp_i++; }
      if (arp == ARP_HELD && nheld > 1) {
        int s[16], n = nheld; for (int k = 0; k < n; k++) s[k] = held[k];
        for (int a = 1; a < n; a++) for (int b = a; b > 0 && s[b] < s[b - 1]; b--) { int x = s[b]; s[b] = s[b - 1]; s[b - 1] = x; }
        note = (float)s[arp_i % n];
      } else note = v->target + IV[arp][arp_i % IVN[arp]];
      v->pitch = note;
    } else {
      v->pitch = v->target + (v->pitch - v->target) * gcoef;
      note = v->pitch;
    }
    float ramp = (v->t - vdly) / 0.15f; ramp = ramp < 0 ? 0 : ramp > 1 ? 1 : ramp;
    v->vph += vrate; if (v->vph >= 1) v->vph -= 1;
    float vib = vdep * ramp * vd_sin(v->vph);
    float sw = 0; if (sweep != 0 && v->t < 0.15f) { float k = 1.0f - v->t / 0.15f; sw = sweep * k * k; }
    float f = vd_mtof(note + vib + sw + bend);
    float dt = f * inv; if (dt > 0.45f) dt = 0.45f;
    v->t += inv;
    float s;
    switch (w) {
    case W_P12: s = pulse(v->phase, dt, 0.125f) * 0.55f; break;
    case W_P25: s = pulse(v->phase, dt, 0.25f) * 0.50f; break;
    case W_P50: s = pulse(v->phase, dt, 0.50f) * 0.42f; break;
    case W_TRI: s = tri32(v->phase) * 0.75f; break;
    case W_NOISE: case W_METAL: {
      v->nph += dt * 16.0f > 1.0f ? 1.0f : dt * 16.0f;
      while (v->nph >= 1) { v->nph -= 1; uint32_t b = (v->lfsr ^ (v->lfsr >> (w == W_METAL ? 6 : 1))) & 1; v->lfsr = (v->lfsr >> 1) | (b << 14); }
      s = ((v->lfsr & 1) ? 0.45f : -0.45f); break; }
    case W_WAVEA: s = wave_a[(int)(v->phase * 32.0f) & 31] * 0.5f; break;
    default: s = wave_b[(int)(v->phase * 32.0f) & 31] * 0.5f; break;
    }
    v->phase += dt; if (v->phase >= 1) v->phase -= 1;
    float velq = (float)(int)((0.35f + 0.65f * v->vel) * 15.0f + 0.5f) * (1.0f / 15.0f);
    out += s * envq * velq;
    if (i == 0 || v->age == vage) *cv_note = note;
  }
  /* the chip echo: the old trick of a second, quieter copy a dotted eighth later */
  float e = tk[TK_ECHO];
  int dl = (int)(beat_len * 0.75f); if (dl > (1 << 17) - 2) dl = (1 << 17) - 2; if (dl < 64) dl = 64;
  float d = syn_echo[(syn_echo_w - dl) & ((1 << 17) - 1)];
  syn_echo[syn_echo_w & ((1 << 17) - 1)] = out + d * 0.35f;
  syn_echo_w++;
  return out + d * e;
}

/* ================================================================ the loop tracks ================================ */
typedef struct {
  int state, cur, len, target, has_undo, saving, save_n, save_dir, save_pos, save_src;
  int64_t start;
  float peak, lp, wph, fph;
  int speed, rev;                                /* speed 0 half, 1 normal, 2 double */
  int cap_n;                                     /* retro capture: frames copied so far (state stays EMPTY till done) */
  int64_t cap_r, cap_c;                          /* … the first ring frame to copy, and the loop clock it was heard at */
} track;
static track T[LT_TRACKS];
static int64_t clk;                              /* the loop clock: runs while playing */
static int64_t tl;                               /* the timeline: frames since the start (vibe_frames) */
static int running, M;                           /* M = the master length (the first loop) */
#define PRN 65536
static float pr_syn[PRN], pr_in[PRN];            /* the last frames of what is played live: rec starts where it was heard */
/* retro capture: everything played live goes on this ring all the time, latency-compensated like a take, so a loop you
   just played can still become a track after the fact (no REC pressed first) */
#define RN (1 << 21)
static int16_t retro[RN];
static vd_noise hiss;

static inline int imod(int64_t x, int m) { int r = (int)(x % m); return r < 0 ? r + m : r; }

static inline float s16(int16_t v) { return v * (1.0f / 32767.0f); }
static inline int16_t to16(float x)
{
  float a = x < 0 ? -x : x;
  if (a > 0.8f) { a = 0.8f + 0.2f * vd_tanh((a - 0.8f) * 5.0f); x = x < 0 ? -a : a; }   /* soft tape saturation on the way in */
  int v = (int)(x * 32767.0f);
  return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
}

/* the play head of track k at loop clock c (frac: the half-speed's in-between) */
static inline int tpos(const track *k, int64_t c, float *frac)
{
  int64_t rel = c - k->start;
  int p; *frac = 0;
  if (k->speed == 0) { int r2 = imod(rel, 2 * k->len); p = r2 >> 1; *frac = (r2 & 1) ? 0.5f : 0.0f; }
  else if (k->speed == 2) p = imod(rel * 2, k->len);
  else p = imod(rel, k->len);
  if (k->rev) { p = k->len - 1 - p; }
  return p;
}

static void save_finish(int t)                   /* the undo copy: finish it at once (before a jump of the play head) */
{
  track *k = &T[t];
  if (!k->saving) return;
  int16_t *src = lt_buf[t][k->save_src], *dst = lt_buf[t][k->save_src ^ 1];
  int p = k->save_pos;
  for (int n = k->save_n; n < k->len; n++) { dst[p] = src[p]; p += k->save_dir; if (p >= k->len) p -= k->len; if (p < 0) p += k->len; }
  k->saving = 0; k->save_n = k->len;
}

static int lat_s, lat_i;                         /* latency compensation: synth (out) and input (in + out), frames */

static void save_begin(int t, int back)            /* back: the dub began that many frames ago (as heard) */
{
  track *k = &T[t];
  if (k->saving && k->cur != k->save_src) save_finish(t);   /* (after an undo the buffer ahead still waits for its copy) */
  float fr; int p = tpos(k, clk, &fr);
  int16_t *src = lt_buf[t][k->cur], *dst = lt_buf[t][k->cur ^ 1];
  int W = (lat_i > lat_s ? lat_i : lat_s) + back;
  if (W > k->len / 2) W = k->len / 2;
  k->save_dir = k->rev ? -1 : 1; k->save_src = k->cur;
  int s = p - k->save_dir * W;                   /* the frames just behind the head: the latency-compensated writes land there */
  for (int n = 0; n < W; n++) { int x = imod(s + k->save_dir * n, k->len); dst[x] = src[x]; }
  k->save_pos = p; k->save_n = W; k->saving = 1; k->has_undo = 1;
}

static int any_loop(void) { for (int t = 0; t < LT_TRACKS; t++) if (T[t].state != TS_EMPTY) return 1; return 0; }

static void track_clear(int t)
{
  track *k = &T[t];
  k->state = TS_EMPTY; k->len = 0; k->target = 0; k->has_undo = 0; k->saving = 0; k->speed = 1; k->rev = 0; k->cap_n = -1;
  if (!any_loop()) { M = 0; }
}

static void rec_begin(int t, int64_t heard_tl)
{
  track *k = &T[t];
  int d = heard_tl > 0 ? (int)(tl - heard_tl) : 0;
  if (d < 0) d = 0; if (d > PRN - 1024) d = PRN - 1024;
  if (!running) running = 1;
  k->state = TS_REC; k->cur = 0; k->start = clk - d; k->len = 0; k->target = 0; k->has_undo = 0; k->saving = 0;
  k->speed = 1; k->rev = 0;
  int16_t *b = lt_buf[t][0];
  /* the frames between the press (as heard) and now: from the pre-roll, by the same rule as the live writes */
  for (int n = 0; n < d; n++) b[n] = 0;
  for (int n = 0; n < d; n++) {
    int64_t f = tl - d + n;                       /* the timeline frame; its track index is n */
    float sy = pr_syn[f & (PRN - 1)], in = pr_in[f & (PRN - 1)];
    int is = n - lat_s, ii = n - lat_i;
    if (is >= 0) b[is] = to16(s16(b[is]) + sy);
    if (ii >= 0) b[ii] = to16(s16(b[ii]) + in);
  }
}

static void rec_close(int t, int len, int idx)   /* the recording is long enough: len frames; idx frames were written */
{
  track *k = &T[t];
  int16_t *b = lt_buf[t][k->cur];
  if (len < 64) len = 64;
  for (int i = idx < 0 ? 0 : idx; i < len && i < LT_MAXF; i++) b[i] = 0;   /* closed early (STOP): the rest is silence */
  for (int i = len; i < idx; i++) { int x = i % len; b[x] = to16(s16(b[x]) + s16(b[i])); }   /* the tail wraps to the top */
  k->len = len; k->target = 0;
  if (!M) M = len;
  k->state = vibe_param_get(P_AFTER) > 0.5f ? TS_DUB : TS_PLAY;
  if (k->state == TS_DUB) save_begin(t, 0);
}

static void rec_stop(int t, int64_t heard_tl)
{
  track *k = &T[t];
  int idx = (int)(clk - k->start);               /* frames recorded until now */
  int d = heard_tl > 0 ? (int)(tl - heard_tl) : 0;
  if (d < 0) d = 0; if (d > idx / 2) d = idx / 2;
  int rl = idx - d;
  int minl = (int)(SR * 0.25f);
  int Tg;
  if (!M) Tg = rl < minl ? minl : rl;            /* the first loop: as long as it was played */
  else {                                         /* the others: a quarter, half, one or several times the first */
    static const float R[] = { 0.25f, 0.5f, 1, 2, 3, 4, 6, 8, 12, 16 };
    Tg = M; float best = 1e9f;
    for (int i = 0; i < 10; i++) { float L = M * R[i]; if (L > LT_MAXF - 1) break; float e = vd_absf(L - rl); if (e < best) { best = e; Tg = (int)L; } }
  }
  if (Tg <= idx) rec_close(t, Tg, idx); else k->target = Tg;   /* else: record on until it is full */
}

static void track_cycle(int t, int64_t heard_tl)
{
  track *k = &T[t];
  switch (k->state) {
  case TS_EMPTY: rec_begin(t, heard_tl); break;
  case TS_REC: if (!k->target) rec_stop(t, heard_tl); break;
  case TS_PLAY:
    if (!running) { running = 1; break; }
    if (k->speed != 1) { save_finish(t); k->speed = 1; }
    {
      /* the dub starts where the press was heard: the frames since then are dubbed from the pre-roll now */
      int d = heard_tl > 0 ? (int)(tl - heard_tl) : 0;
      if (d < 0) d = 0; if (d > PRN - 1024) d = PRN - 1024; if (d > k->len / 4) d = k->len / 4;
      k->state = TS_DUB; save_begin(t, d);
      if (d) {
        float fr; int p = tpos(k, clk, &fr), dir = k->rev ? -1 : 1;
        int16_t *b = lt_buf[t][k->cur];
        float fbk = vibe_param_get(PT(t, TK_FB));
        for (int n = 0; n < d; n++) {
          int64_t f = tl - d + n;
          int pf = imod(p - dir * (d - n), k->len);
          b[pf] = to16(s16(b[pf]) * fbk);
          int is = imod(pf - dir * lat_s, k->len), ii = imod(pf - dir * lat_i, k->len);
          b[is] = to16(s16(b[is]) + pr_syn[f & (PRN - 1)]);
          if (pr_in[f & (PRN - 1)] != 0) b[ii] = to16(s16(b[ii]) + pr_in[f & (PRN - 1)]);
        }
      }
    }
    break;
  case TS_DUB: k->state = TS_PLAY; break;
  }
}

/* CAPTURE: an empty track takes the last loop-length of what was played live (as long as the longest loop) */
static void capture_begin(int t)
{
  track *k = &T[t];
  if (k->state != TS_EMPTY || k->cap_n >= 0 || !running || !M) return;
  int L = 0;
  for (int i = 0; i < LT_TRACKS; i++) if (T[i].state == TS_PLAY || T[i].state == TS_DUB) if (T[i].len > L) L = T[i].len;
  if (L <= 0) return;
  while (L > LT_MAXF - 1 || L > RN - (1 << 18)) L /= 2;
  int64_t r_end = tl - lat_i;                     /* the ring is complete up to here (the late writes of latency land later) */
  k->cap_r = r_end - L; k->cap_c = clk - lat_i - L; k->cap_n = 0;
  k->len = L; k->start = clk; k->cur = 0; k->target = 0; k->has_undo = 0; k->saving = 0; k->speed = 1; k->rev = 0;
}
static void capture_step(int t)                  /* a piece per block, the oldest first (the ring overwrites the oldest) */
{
  track *k = &T[t];
  int16_t *b = lt_buf[t][0];
  int end = k->cap_n + 65536; if (end > k->len) end = k->len;
  for (int n = k->cap_n; n < end; n++) b[imod(k->cap_c + n - k->start, k->len)] = retro[(k->cap_r + n) & (RN - 1)];
  k->cap_n = end;
  if (end >= k->len) { k->cap_n = -1; k->state = TS_PLAY; }
}

static void track_undo(int t)
{
  track *k = &T[t];
  if (k->state == TS_REC) { track_clear(t); return; }
  if (k->state == TS_DUB) k->state = TS_PLAY;
  if (!k->has_undo) return;
  k->cur ^= 1;   /* (a copy still running goes on with the head: it fills what is ahead from the other buffer) */                                   /* the layer before; again = the layer back (redo) */
}

static void play_all(void)
{
  for (int t = 0; t < LT_TRACKS; t++) if (T[t].state == TS_REC && !T[t].target) rec_stop(t, 0);
  running = 1;
  int ref = -1;
  for (int t = 0; t < LT_TRACKS; t++) if (T[t].state != TS_EMPTY && T[t].state != TS_REC && T[t].len == M) { ref = t; break; }
  if (ref < 0) return;
  int k0 = imod(clk - T[ref].start, M);
  for (int t = 0; t < LT_TRACKS; t++) { save_finish(t); T[t].start += k0; }   /* every head moves by the same: they stay together */
}

static void stop_all(void)
{
  for (int t = 0; t < LT_TRACKS; t++) {
    if (T[t].state == TS_REC) { if (!T[t].target) rec_stop(t, 0); if (T[t].state == TS_REC) rec_close(t, T[t].target, (int)(clk - T[t].start)); }
    if (T[t].state == TS_DUB) T[t].state = TS_PLAY;
  }
  running = 0;
}

/* ================================================================ slices (auto-cut) ============================== */
#define NS 4
typedef struct { int on, track, start, end; float pos, rate, env, fade; } slicev;
static slicev S[NS];
static unsigned slice_age[NS], sage;

static void slice_on(int i, float vel)
{
  uint32_t g = lt_slice_gen;
  VIBE_ACQUIRE();
  if (!g) return;
  const lt_slices *tab = &lt_slice_tab[(g - 1) & 1];
  int t = tab->track;
  if (t < 0 || t >= LT_TRACKS || T[t].state == TS_EMPTY || T[t].state == TS_REC || i >= tab->count) return;
  int st = tab->start[i], en = tab->start[i + 1];
  if (en > T[t].len) en = T[t].len; if (st >= en) return;
  float dec = vibe_param_get(P_CHDECAY);
  en = st + (int)((en - st) * dec); if (en - st < 256) en = st + 256 < T[t].len ? st + 256 : T[t].len;
  int pick = 0;
  for (int k = 0; k < NS; k++) { if (!S[k].on) { pick = k; break; } if (slice_age[k] < slice_age[pick]) pick = k; }
  slicev *s = &S[pick];
  s->on = 1; s->track = t; s->start = st; s->end = en; s->pos = (float)st; s->env = 0.3f + 0.7f * vel; s->fade = 0;
  s->rate = vd_exp2(vibe_param_get(P_CHTUNE) / 12.0f);
  slice_age[pick] = ++sage;
  lt_st.slice_on = i;
}

static float slice_tick(void)
{
  float out = 0;
  for (int k = 0; k < NS; k++) {
    slicev *s = &S[k];
    if (!s->on) continue;
    track *tr = &T[s->track];
    if (tr->state == TS_EMPTY || tr->state == TS_REC) { s->on = 0; continue; }
    int i = (int)s->pos; float fr = s->pos - i;
    const int16_t *b = lt_buf[s->track][tr->cur];
    int i2 = i + 1 < tr->len ? i + 1 : i;
    float v = s16(b[i]) + (s16(b[i2]) - s16(b[i])) * fr;
    float g = s->fade < 1 ? s->fade : 1; s->fade += 1.0f / 48.0f;
    float left = (s->end - s->pos) / (SR * 0.004f); if (left < 1) g *= left < 0 ? 0 : left;
    out += v * g * s->env;
    s->pos += s->rate;
    if (s->pos >= s->end - 1) s->on = 0;
  }
  return out;
}

/* ================================================================ punch-in effects =============================== */
#define HN (1 << 19)
static float hist[2][HN];
static int64_t hw;                                /* frames written to hist */
typedef struct { int mode; double base, pos, rate; int L; } reader;
enum { RM_LIVE, RM_RPT, RM_RISE, RM_REV, RM_STOP, RM_HALF };
static reader rd_cur, rd_old;
static float xf = 1;                              /* the cross-fade between the old and the new reader */
static int cur_tm = -1;
static float wob_buf[2][4096]; static int wob_w; static float wob_mix, wob_ph, wob_ph2;
static float crush_mix, crush_hold[2], crush_cnt;
static vd_svf lpf[2]; static vd_svf_c lpc; static float lp_cut = 18000, lp_mix;
static float gate_g = 1;
#define EN (1 << 17)
static float echo_buf[2][EN]; static int echo_w; static float echo_send;

static inline float hread(int c, double p)
{
  int64_t i = (int64_t)p; float fr = (float)(p - (double)i);
  float a = hist[c][i & (HN - 1)], b = hist[c][(i + 1) & (HN - 1)];
  return a + (b - a) * fr;
}

static void reader_init(reader *r, int m)
{
  r->mode = m; r->rate = 1; r->pos = (double)(hw - 1);
  int bl = (int)beat_len;
  switch (m) {
  case 0: r->mode = RM_RPT; r->L = bl; break;
  case 1: r->mode = RM_RPT; r->L = bl / 2; break;
  case 2: r->mode = RM_RPT; r->L = bl / 4; break;
  case 3: r->mode = RM_RISE; r->L = bl / 4; break;
  case 4: r->mode = RM_REV; r->rate = -1; break;
  case 5: r->mode = RM_STOP; break;
  case 6: r->mode = RM_HALF; r->rate = 0.5; break;
  default: r->mode = RM_LIVE; break;
  }
  if (r->mode == RM_RPT || r->mode == RM_RISE) { if (r->L < 64) r->L = 64; if (r->L > HN / 2) r->L = HN / 2; r->base = (double)(hw - r->L); r->pos = 0; }
}

static inline void reader_read(reader *r, float *l, float *rr, float depth)
{
  switch (r->mode) {
  case RM_LIVE: *l = hist[0][(hw - 1) & (HN - 1)]; *rr = hist[1][(hw - 1) & (HN - 1)]; return;
  case RM_RPT: case RM_RISE: {
    double p = r->base + r->pos;
    *l = hread(0, p); *rr = hread(1, p);
    /* a few frames' fade at the seam */
    float e = (float)(r->L - r->pos); float g = e < 64 ? e / 64.0f : 1; if (r->pos < 32) g *= (float)r->pos / 32.0f + 0.0f;
    *l *= g; *rr *= g;
    r->pos += r->rate; if (r->pos >= r->L) r->pos -= r->L;
    if (r->mode == RM_RISE) { r->rate *= 1.0f + (0.35f + depth) / (beat_len * 2.0f); if (r->rate > 4) r->rate = 4; }
    return; }
  case RM_STOP: {
    *l = hread(0, r->pos) * (float)r->rate; *rr = hread(1, r->pos) * (float)r->rate;
    r->pos += r->rate; r->rate -= 1.0 / ((0.25 + 1.2 * depth) * SR); if (r->rate < 0) r->rate = 0;
    return; }
  default: {                                     /* REV, HALF: a head of its own through the history */
    if (hw - r->pos > HN - 4096) r->rate = 0;
    *l = hread(0, r->pos); *rr = hread(1, r->pos);
    r->pos += r->rate; if (r->pos > hw - 1) r->pos = (double)(hw - 1);
    return; }
  }
}

/* ================================================================ init + the block ================================ */
void lt_engine_init(float sr)
{
  SR = sr;
  for (int i = 0; i < 32; i++) {
    float p = i / 32.0f;
    float a = 0.65f * vd_sin(p) + 0.35f * (p < 0.5f ? 4 * p - 1 : 3 - 4 * p);   /* a soft, hollow pad wave */
    float b = 0.7f * vd_sin(p) + 0.3f * vd_sin(3 * p + 0.25f);                  /* a bell-ish wave */
    wave_a[i] = (float)(int)((a * 0.5f + 0.5f) * 15.0f + 0.5f) / 7.5f - 1.0f;      /* 4 bit, as a wave channel */
    wave_b[i] = (float)(int)((b * 0.5f + 0.5f) * 15.0f + 0.5f) / 7.5f - 1.0f;
  }
  for (int i = 0; i < NV; i++) { V[i].lfsr = 1 + i; V[i].drum = -1; }
  for (int t = 0; t < LT_TRACKS; t++) { T[t].speed = 1; T[t].cap_n = -1; }
  beat_len = SR * 0.5f;
  hiss.s = 0x1234567;
  vd_svf_set(&lpc, 18000, 0.7f, SR);
}

static float smooth_lvl[LT_TRACKS], smooth_pan[LT_TRACKS];
static int gate_on_frames;

void lt_engine_audio(const float *in, float *out_l, float *out_r, int frames)
{
  /* ---- what the control flow asked for -------------------------------------------------------------------- */
  tl = (int64_t)vibe_frames();
  int sel = lt_sel; if (sel < 0 || sel >= LT_TRACKS) sel = 0;
  if (sel != cur_instr) { synth_all_off(); cur_instr = sel; }
  for (int i = 0; i < TK_COUNT; i++) tk[i] = vibe_param_get(PT(cur_instr, i));
  bend = lt_bend; modw = lt_modw;
  lat_s = vibe_latency_out(); if (lat_s < 0) lat_s = 0; if (lat_s > 2048) lat_s = 2048;
  lat_i = lat_s + (lt_input_on ? vibe_latency_in() : 0); if (lat_i > 4096) lat_i = 4096;
  uint32_t w = qw;
  VIBE_ACQUIRE();
  for (uint32_t k = qr; k != w; k++) {
    lt_cmd *c = &q[k % QN];
    int64_t h = c->pad_ ? (int64_t)(((uint64_t)c->hi << 32) | c->lo) : 0;
    switch (c->cmd) {
    case C_NOTE_ON: synth_note_on(c->a, c->v); break;
    case C_NOTE_OFF: synth_note_off(c->a); break;
    case C_SLICE_ON: slice_on(c->a, c->v); break;
    case C_TRACK: {
      int t = c->a & 3;
      switch (c->b) {
      case TA_CYCLE: track_cycle(t, h); break;
      case TA_UNDO: track_undo(t); break;
      case TA_CLEAR: track_clear(t); break;
      case TA_REV: if (T[t].state == TS_PLAY || T[t].state == TS_DUB) { if (T[t].state == TS_DUB) T[t].state = TS_PLAY; save_finish(t); T[t].rev ^= 1; } break;
      case TA_SPEED: if (T[t].state == TS_PLAY || T[t].state == TS_DUB) { if (T[t].state == TS_DUB) T[t].state = TS_PLAY; save_finish(t); T[t].speed = (T[t].speed + 1) % 3; } break;
      case TA_DUB: if (T[t].state == TS_PLAY) track_cycle(t, h); else if (T[t].state == TS_DUB) T[t].state = TS_PLAY; break;
      }
      break; }
    case C_PLAY_ALL: play_all(); break;
    case C_STOP_ALL: stop_all(); synth_all_off(); break;
    case C_CLEAR_ALL: for (int t = 0; t < LT_TRACKS; t++) track_clear(t); running = 0; clk = 0; break;
    case C_CAPTURE: capture_begin(c->a & 3); break;
    case C_INSTR: synth_all_off(); break;
    default: break;
    }
  }
  VIBE_RELEASE(); qr = w;

  /* ---- per block -------------------------------------------------------------------------------------------- */
  int capt = 0;
  for (int t = 0; t < LT_TRACKS; t++) if (T[t].cap_n >= 0) { capture_step(t); capt |= 1 << t; }
  if (M > 0) {
    int b = 1; float bpm = 60.0f * SR / M;
    while (bpm < 80.0f && b < 64) { b *= 2; bpm *= 2; }
    beat_len = (float)M / b; lt_st.beats = b; lt_st.bpm = bpm;
  } else { beat_len = SR * 0.5f; lt_st.beats = 0; lt_st.bpm = 120; }
  float depth = vibe_param_get(P_FXDEPTH);
  uint32_t mask = lt_fx_mask;
  int tm = -1;                                     /* the time effect wins in this order */
  static const int ORDER[7] = { 3, 2, 1, 0, 5, 4, 6 };
  for (int i = 0; i < 7; i++) if (mask & (1u << ORDER[i])) { tm = ORDER[i]; break; }
  if (tm != cur_tm) { rd_old = rd_cur; reader_init(&rd_cur, tm); cur_tm = tm; xf = 0; }
  int fx_all = vibe_param_get(P_FXBUS) > 0.5f;
  float monitor = vibe_param_get(P_MONITOR), vol = vibe_param_get(P_VOLUME), drive = vibe_param_get(P_DRIVE);
  float lvl[LT_TRACKS], pan[LT_TRACKS], fb[LT_TRACKS], age[LT_TRACKS];
  for (int t = 0; t < LT_TRACKS; t++) {
    lvl[t] = vibe_param_get(PM_MUTE(t)) > 0.5f ? 0.0f : vibe_param_get(PM_LEVEL(t));
    pan[t] = vibe_param_get(PM_PAN(t));
    fb[t] = vibe_param_get(PT(t, TK_FB)); age[t] = vibe_param_get(PT(t, TK_AGE));
  }
  const float *in2 = vibe_input(1);
  const float *in1 = in ? in : vibe_input(0);
  float pk[LT_TRACKS] = { 0 }, opk = 0, ipk = 0, cvn = -1;
  float sm = lt_coef(0.02f, SR);
  float lpk = 0;
  int lp_on = (mask >> 9) & 1;
  float lp_target = lp_on ? 200.0f + (1.0f - depth) * 1400.0f : 18000.0f;
  float lpcoef = lt_coef(lp_on ? 0.35f : 0.08f, SR);
  int crush_on = (mask >> 8) & 1, gate_fx = (mask >> 10) & 1, echo_on = (mask >> 11) & 1, wob_on = (mask >> 7) & 1;

  for (int n = 0; n < frames; n++) {
    /* the live sound: the chip voice, the slices, the input */
    float syn = synth_tick(&cvn) + slice_tick();
    float inp = 0;
    if (lt_input_on) { if (in1) inp += in1[n]; if (in2) inp += in2[n]; }
    if (vd_absf(inp) > ipk) ipk = vd_absf(inp);
    pr_syn[(tl + n) & (PRN - 1)] = syn; pr_in[(tl + n) & (PRN - 1)] = inp;
    {
      int64_t f = tl + n;
      retro[f & (RN - 1)] = 0;                    /* (its own sound arrives lat_s / lat_i later, as in a take) */
      int16_t *rs = &retro[(f - lat_s) & (RN - 1)]; *rs = to16(s16(*rs) + syn);
      if (inp != 0) { int16_t *ri = &retro[(f - lat_i) & (RN - 1)]; *ri = to16(s16(*ri) + inp); }
    }
    float live = syn + inp * monitor;

    /* the loops */
    float ll = 0, lr = 0;
    for (int t = 0; t < LT_TRACKS; t++) {
      track *k = &T[t];
      smooth_lvl[t] = lvl[t] + (smooth_lvl[t] - lvl[t]) * sm;
      smooth_pan[t] = pan[t] + (smooth_pan[t] - pan[t]) * sm;
      if (k->state == TS_EMPTY || !running) continue;
      int16_t *b = lt_buf[t][k->cur];
      if (k->state == TS_REC) {
        int idx = (int)(clk - k->start);
        if (idx >= LT_MAXF - 1 || (k->target && idx >= k->target)) { rec_close(t, k->target ? k->target : idx, idx); continue; }
        b[idx] = 0;
        int is = idx - lat_s, ii = idx - lat_i;
        if (is >= 0) b[is] = to16(s16(b[is]) + syn);
        if (ii >= 0 && inp != 0) b[ii] = to16(s16(b[ii]) + inp);
        continue;
      }
      float fr; int p = tpos(k, clk, &fr);
      /* the undo copy runs with the head until a whole lap is kept (before the head reads or dubs there) */
      if (k->saving) {
        if (k->save_n < k->len) { lt_buf[t][k->save_src ^ 1][p] = lt_buf[t][k->save_src][p]; k->save_n++; k->save_pos = p + k->save_dir; if (k->save_pos >= k->len) k->save_pos = 0; if (k->save_pos < 0) k->save_pos = k->len - 1; }
        else k->saving = 0;
      }
      /* tape age: a slow wow and a fast flutter on the play head, a darker and hissier tape */
      float a = age[t], x;
      if (a > 0.01f && k->state != TS_DUB) {
        k->wph += 0.55f / SR; if (k->wph >= 1) k->wph -= 1;
        k->fph += 6.3f / SR; if (k->fph >= 1) k->fph -= 1;
        float off = a * (28.0f * (vd_sin(k->wph) + 1.0f) + 3.0f * vd_sin(k->fph));
        float rp = p - off; while (rp < 0) rp += k->len;
        int i0 = (int)rp; float f2 = rp - i0; int i1 = i0 + 1 >= k->len ? 0 : i0 + 1;
        x = s16(b[i0]) + (s16(b[i1]) - s16(b[i0])) * f2;
        float c = 1.0f - a * 0.85f;
        k->lp += (x - k->lp) * c; x = k->lp + vd_noise_next(&hiss) * a * 0.004f;
      } else {
        x = s16(b[p]);
        if (fr > 0) { int p2 = k->rev ? p - 1 : p + 1; if (p2 >= k->len) p2 = 0; if (p2 < 0) p2 = k->len - 1; x += (s16(b[p2]) - x) * fr; }
        k->lp = x;
      }
      if (k->state == TS_DUB) {
        b[p] = to16(s16(b[p]) * fb[t]);
        int dir = k->rev ? -1 : 1;
        int is = imod(p - dir * lat_s, k->len), ii = imod(p - dir * lat_i, k->len);
        b[is] = to16(s16(b[is]) + syn);
        if (inp != 0) b[ii] = to16(s16(b[ii]) + inp);
      }
      float g = smooth_lvl[t];
      float pl = 0.5f - 0.5f * smooth_pan[t], pr = 0.5f + 0.5f * smooth_pan[t];
      ll += x * g * pl * 2.5f; lr += x * g * pr * 2.5f;   /* level 0.8 in the middle = as loud as it was played */
      if (vd_absf(x * g) > pk[t]) pk[t] = vd_absf(x * g);
    }
    if (running) clk++;

    /* the punch-in effects: the history and its heads */
    float fl = ll, fr2 = lr;
    if (fx_all) { fl += live; fr2 += live; }
    hist[0][hw & (HN - 1)] = fl; hist[1][hw & (HN - 1)] = fr2; hw++;
    float yl, yr;
    reader_read(&rd_cur, &yl, &yr, depth);
    if (xf < 1) { float ol, orr; reader_read(&rd_old, &ol, &orr, depth); yl = ol + (yl - ol) * xf; yr = orr + (yr - orr) * xf; xf += 1.0f / (SR * 0.006f); }
    /* WOBBLE: a warbling tape */
    wob_mix += ((wob_on ? 1.0f : 0.0f) - wob_mix) * 0.001f;
    wob_buf[0][wob_w & 4095] = yl; wob_buf[1][wob_w & 4095] = yr;
    if (wob_mix > 0.001f) {
      wob_ph += (1.2f + 3.0f * depth) / SR; if (wob_ph >= 1) wob_ph -= 1;
      wob_ph2 += 9.0f / SR; if (wob_ph2 >= 1) wob_ph2 -= 1;
      float dly = 400.0f + (250.0f + 900.0f * depth) * (1.0f + vd_sin(wob_ph)) * 0.5f + 12.0f * vd_sin(wob_ph2);
      float rp = wob_w - dly; int i0 = (int)rp; float f2 = rp - i0; if (f2 < 0) { f2 += 1; i0--; }
      float wl = wob_buf[0][i0 & 4095] + (wob_buf[0][(i0 + 1) & 4095] - wob_buf[0][i0 & 4095]) * f2;
      float wr = wob_buf[1][i0 & 4095] + (wob_buf[1][(i0 + 1) & 4095] - wob_buf[1][i0 & 4095]) * f2;
      yl += (wl - yl) * wob_mix; yr += (wr - yr) * wob_mix;
    }
    wob_w++;
    /* CRUSH: fewer bits, a lower rate */
    crush_mix += ((crush_on ? 1.0f : 0.0f) - crush_mix) * 0.002f;
    if (crush_mix > 0.001f) {
      float rate = 1.0f / (2.0f + 14.0f * depth);
      crush_cnt += rate; if (crush_cnt >= 1) { crush_cnt -= 1; float bits = 6.0f - 3.5f * depth, qn = vd_exp2(bits);
        crush_hold[0] = (float)(int)(yl * qn) / qn; crush_hold[1] = (float)(int)(yr * qn) / qn; }
      yl += (crush_hold[0] - yl) * crush_mix; yr += (crush_hold[1] - yr) * crush_mix;
    }
    /* LOWPASS: it closes while held */
    lp_cut = lp_target + (lp_cut - lp_target) * lpcoef;
    if ((n & 31) == 0 && (lp_cut < 17000 || lp_on)) vd_svf_set(&lpc, lp_cut, 2.2f, SR);
    lp_mix += ((lp_cut < 16500 ? 1.0f : 0.0f) - lp_mix) * 0.002f;
    if (lp_mix > 0.001f) { float a2 = vd_svf_tick(&lpf[0], &lpc, yl).lp, b2 = vd_svf_tick(&lpf[1], &lpc, yr).lp; yl += (a2 - yl) * lp_mix; yr += (b2 - yr) * lp_mix; }
    else { lpf[0].ic1 = lpf[0].ic2 = lpf[1].ic1 = lpf[1].ic2 = 0; }
    /* GATE: sixteenths, on the loop's grid */
    float gt = 1;
    if (gate_fx) { double ph = (double)clk / (beat_len * (depth > 0.5f ? 0.125f : 0.25f)); ph -= (int64_t)ph; gt = ph < 0.5 ? 1.0f : 0.0f; }
    gate_g += (gt - gate_g) * 0.01f; yl *= gate_g; yr *= gate_g;
    /* ECHO: a throw into a ping-pong delay – the tail rings on after the pad is let go */
    echo_send += ((echo_on ? 1.0f : 0.0f) - echo_send) * 0.003f;
    int edl = (int)(beat_len * 0.75f); if (edl > EN - 2) edl = EN - 2; if (edl < 64) edl = 64;
    float el = echo_buf[0][(echo_w - edl) & (EN - 1)], er = echo_buf[1][(echo_w - edl) & (EN - 1)];
    float efb = 0.45f + 0.4f * depth;
    echo_buf[0][echo_w & (EN - 1)] = (yr * echo_send) * 0.8f + er * efb + 1e-20f;
    echo_buf[1][echo_w & (EN - 1)] = el * efb + 1e-20f;
    echo_w++;
    yl += el; yr += er;

    /* the master: the live sound beside the effects (unless it goes through them), a little tape drive */
    if (!fx_all) { yl += live; yr += live; }
    float g = 0.8f + 3.0f * drive;
    float ol = vd_tanh(yl * g) / g * (1.0f + drive) * vol, orr = vd_tanh(yr * g) / g * (1.0f + drive) * vol;
    ol = vd_clamp(ol, -1, 1); orr = vd_clamp(orr, -1, 1);
    out_l[n] = ol; out_r[n] = orr;
    if (vd_absf(ol) > opk) opk = vd_absf(ol);
    if (vd_absf(fl) > lpk) lpk = vd_absf(fl);

    /* GATE OUT: a pulse on every beat of the loop */
    if (M > 0 && running) {
      double bp = (double)imod(clk, M) / beat_len;
      if (bp - (int)bp < (SR * 0.01) / beat_len) { if (!gate_on_frames) vibe_gate_out(1); gate_on_frames = 1; }
      else if (gate_on_frames) { vibe_gate_out(0); gate_on_frames = 0; }
    }
  }
  (void)lpk;
  if (cvn >= 0) vibe_cv_out(vd_clamp((cvn - 36.0f) / 12.0f, 0, 5));

  /* ---- to the display ------------------------------------------------------------------------------------ */
  for (int t = 0; t < LT_TRACKS; t++) {
    track *k = &T[t];
    lt_st.state[t] = k->state; lt_st.len[t] = k->len; lt_st.cur[t] = k->cur; lt_st.undo[t] = k->has_undo; lt_st.target[t] = k->target;
    lt_st.speed[t] = k->speed; lt_st.rev[t] = k->rev;
    float fr; lt_st.pos[t] = (k->state != TS_EMPTY && k->state != TS_REC && k->len) ? tpos(k, clk, &fr) : 0;
    lt_st.rec_frames[t] = k->state == TS_REC ? (int)(clk - k->start) : 0;
    lt_st.peak[t] = pk[t] > lt_st.peak[t] ? pk[t] : lt_st.peak[t] * 0.9f;
  }
  lt_st.capturing = capt;
  lt_st.master_len = M; lt_st.running = running; lt_st.fx_active = (int)mask;
  lt_st.out_peak = opk > lt_st.out_peak ? opk : lt_st.out_peak * 0.9f;
  lt_st.in_peak = ipk > lt_st.in_peak ? ipk : lt_st.in_peak * 0.9f;
  lt_st.note = (int)cvn;
  VIBE_RELEASE();
  lt_st.blocks++;
}
