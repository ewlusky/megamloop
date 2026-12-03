/* LOOPTRON – a chiptune loop station for VIBE FM: play a chip voice (or your guitar), loop it on four tape tracks,
 * stack layers like on a loop pedal, cut the loops into slices and punch in effects like a pocket operator.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * This file is the control flow: parameters, events, the display, the FM-1's screen (VIBE FM Link), the auto-cut
 * analysis, saving and the WAV export. The sound is in lt_engine.c (the audio flow). */
#include "lt_shared.h"
#include "vibe_dsp.h"
#include "vibe_gfx.h"

VIBE_PARALLEL_AUDIO

static float SR;

/* ================================================================ parameters ===================================== */
static vibe_param PARAMS[P_COUNT];
static const char *GROUPS[P_COUNT];
static char pid[P_COUNT][20], pname[P_COUNT][20];
static const char *const FXN[LT_FX] = { "REPEAT 1", "REPEAT 1/2", "REPEAT 1/4", "RISE", "REVERSE", "TAPE STOP", "HALF",
  "WOBBLE", "CRUSH", "LOWPASS", "GATE", "ECHO" };
static const char *const INPUTS[] = { "OFF", "LINE", "MIC", "GUITAR" };
static const char *const AFTER[] = { "PLAY", "DUB" };
static const char *const FXBUS[] = { "LOOPS", "ALL" };
static const char *const SLICES[] = { "AUTO", "4", "8", "16" };
static const char *const ONOFF[] = { "OFF", "ON" };
static const char *SOUNDN[LT_SOUNDS];
static const char *const TRACK_GROUP[LT_TRACKS] = { "T1 · SOUND", "T2 · SOUND", "T3 · SOUND", "T4 · SOUND" };
static const char *const TRACK_TAPE[LT_TRACKS] = { "T1 · TAPE", "T2 · TAPE", "T3 · TAPE", "T4 · TAPE" };
static const int DEF_SOUND[LT_TRACKS] = { 0, 3, 11, 5 };   /* HERO LEAD, TRI BASS, CHIP DRUMS, CHORD ARP */

static void defp(int i, const char *id, const char *name, float mn, float mx, float df, const char *unit, int steps,
                 const char *const *choices, const char *group)
{
  int k = 0; for (; id[k] && k < 19; k++) pid[i][k] = id[k]; pid[i][k] = 0;
  k = 0; for (; name[k] && k < 19; k++) pname[i][k] = name[k]; pname[i][k] = 0;
  PARAMS[i].id = pid[i]; PARAMS[i].name = pname[i]; PARAMS[i].min = mn; PARAMS[i].max = mx; PARAMS[i].def = df;
  PARAMS[i].unit = unit; PARAMS[i].steps = steps; PARAMS[i].choices = choices; GROUPS[i] = group;
}
static void cat(char *d, const char *a, int n) { int k = 0; while (d[k]) k++; for (int i = 0; a[i] && k < n - 1; i++) d[k++] = a[i]; d[k] = 0; }

static void build_params(void)
{
  defp(P_FXPICK, "fx_pick", "FX", 0, LT_FX - 1, 1, "", LT_FX, FXN, "FX · PUNCH");
  defp(P_FXDEPTH, "fx_depth", "Depth", 0, 1, 0.5f, "", 0, 0, "FX · PUNCH");
  defp(P_DRIVE, "drive", "Drive", 0, 1, 0.25f, "", 0, 0, "OUT · MASTER");
  defp(P_INPUT, "input", "Input", 0, 3, 0, "", 4, INPUTS, "OUT · INPUT");
  defp(P_MONITOR, "monitor", "Monitor", 0, 1, 0.8f, "", 0, 0, "OUT · INPUT");
  defp(P_AFTER, "after_rec", "After rec", 0, 1, 0, "", 2, AFTER, "LOOP · LOOPER");
  defp(P_FXBUS, "fx_bus", "FX on", 0, 1, 0, "", 2, FXBUS, "FX · PUNCH");
  defp(P_VOLUME, "volume", "Volume", 0, 1, 0.8f, "", 0, 0, "OUT · MASTER");
  defp(P_CHSENS, "chop_sens", "Sensitivity", 0, 1, 0.5f, "", 0, 0, "CHOP · CHOP");
  defp(P_CHSLICES, "chop_slices", "Slices", 0, 3, 0, "", 4, SLICES, "CHOP · CHOP");
  defp(P_CHTUNE, "chop_tune", "Tune", -12, 12, 0, "st", 25, 0, "CHOP · CHOP");
  defp(P_CHDECAY, "chop_decay", "Length", 0.1f, 1, 1, "", 0, 0, "CHOP · CHOP");
  defp(P_KEYSL, "keys_slices", "Keys play", 0, 1, 0, "", 2, ONOFF, "CHOP · CHOP");
  for (int t = 0; t < LT_TRACKS; t++) {
    char id[20], nm[20];
    id[0] = 0; cat(id, "mix_", 20); id[4] = (char)('1' + t); id[5] = 0;
    char a[20]; a[0] = 0; cat(a, id, 20); cat(a, "_level", 20); nm[0] = 'T'; nm[1] = (char)('1' + t); nm[2] = 0; cat(nm, " Level", 20);
    defp(PM_LEVEL(t), a, nm, 0, 1, 0.8f, "", 0, 0, "LOOP · MIXER");
    a[0] = 0; cat(a, id, 20); cat(a, "_pan", 20); nm[2] = 0; cat(nm, " Pan", 20);
    defp(PM_PAN(t), a, nm, -1, 1, t == 0 ? 0 : t == 1 ? 0 : t == 2 ? -0.15f : 0.25f, "", 0, 0, "LOOP · MIXER");
    a[0] = 0; cat(a, id, 20); cat(a, "_mute", 20); nm[2] = 0; cat(nm, " Mute", 20);
    defp(PM_MUTE(t), a, nm, 0, 1, 0, "", 2, ONOFF, "LOOP · MIXER");
    float pr[TK_COUNT]; lt_sound_preset(DEF_SOUND[t], pr);
    static const char *const K[TK_COUNT] = { "sound", "wave", "glide", "vib_delay", "vib_depth", "vib_rate", "attack",
      "decay", "sustain", "release", "arp", "arp_speed", "sweep", "echo", "feedback", "age" };
    static const char *const N[TK_COUNT] = { "Sound", "Wave", "Glide", "Vib delay", "Vib depth", "Vib rate", "Attack",
      "Decay", "Sustain", "Release", "Arp", "Arp speed", "Sweep", "Echo", "Feedback", "Tape age" };
    for (int k = 0; k < TK_COUNT; k++) {
      a[0] = 't'; a[1] = (char)('1' + t); a[2] = '_'; a[3] = 0; cat(a, K[k], 20);
      nm[0] = 'T'; nm[1] = (char)('1' + t); nm[2] = ' '; nm[3] = 0; cat(nm, N[k], 20);
      const char *g = k >= TK_FB ? TRACK_TAPE[t] : TRACK_GROUP[t];
      int i = PT(t, k);
      switch (k) {
      case TK_SOUND: defp(i, a, nm, 0, LT_SOUNDS - 1, DEF_SOUND[t], "", LT_SOUNDS, SOUNDN, g); break;
      case TK_WAVE: defp(i, a, nm, 0, W_COUNT - 1, pr[k], "", W_COUNT, LT_WAVE_NAME, g); break;
      case TK_GLIDE: defp(i, a, nm, 0, 0.5f, pr[k], "s", 0, 0, g); break;
      case TK_VDLY: defp(i, a, nm, 0, 1, pr[k], "s", 0, 0, g); break;
      case TK_VDEP: defp(i, a, nm, 0, 2, pr[k], "st", 0, 0, g); break;
      case TK_VRATE: defp(i, a, nm, 2, 12, pr[k], "Hz", 0, 0, g); break;
      case TK_ATK: defp(i, a, nm, 0, 1, pr[k], "s", 0, 0, g); break;
      case TK_DEC: defp(i, a, nm, 0.01f, 2, pr[k], "s", 0, 0, g); break;
      case TK_SUS: defp(i, a, nm, 0, 1, pr[k], "", 0, 0, g); break;
      case TK_REL: defp(i, a, nm, 0.005f, 2, pr[k], "s", 0, 0, g); break;
      case TK_ARP: defp(i, a, nm, 0, ARP_COUNT - 1, pr[k], "", ARP_COUNT, LT_ARP_NAME, g); break;
      case TK_ARPSPD: defp(i, a, nm, 1, 8, pr[k], "", 8, 0, g); break;
      case TK_SWEEP: defp(i, a, nm, -24, 24, pr[k], "st", 49, 0, g); break;
      case TK_ECHO: defp(i, a, nm, 0, 0.8f, pr[k], "", 0, 0, g); break;
      case TK_FB: defp(i, a, nm, 0.5f, 1, 1, "", 0, 0, g); break;
      default: defp(i, a, nm, 0, 1, 0.12f, "", 0, 0, g); break;
      }
    }
  }
  defp(P_SELECT, "mix_select", "Track", 1, LT_TRACKS, 1, "", LT_TRACKS, 0, "LOOP · MIXER");
}

static float pget(int i) { return vibe_param_get(i); }
static void pset(int i, float v)
{
  const vibe_param *d = &PARAMS[i];
  v = vd_clamp(v, d->min, d->max);
  if (d->steps > 1) { float st = (d->max - d->min) / (d->steps - 1); v = d->min + (float)(int)((v - d->min) / st + 0.5f) * st; }
  vibe_param_set(i, v);
}
static void pturn(int i, float det, int fine)
{
  const vibe_param *d = &PARAMS[i];
  if (d->steps > 1) { float st = (d->max - d->min) / (d->steps - 1); static float acc[P_COUNT]; acc[i] += det; int k = (int)acc[i]; if (k) { acc[i] -= k; pset(i, pget(i) + k * st); } return; }
  pset(i, pget(i) + det * (d->max - d->min) / (fine ? 400.0f : 100.0f));
}

static void value_text(int i, char *b)
{
  const vibe_param *d = &PARAMS[i];
  float v = pget(i);
  char t[16];
  b[0] = 0;
  if (d->steps > 1) {
    int k = (int)((v - d->min) / ((d->max - d->min) / (d->steps - 1)) + 0.5f);
    if (d->choices) { cat(b, d->choices[k], 24); return; }
    if (i >= P_TRACK0 && (i - P_TRACK0) % TK_COUNT == TK_SWEEP && v > 0) cat(b, "+", 24);
    cat(b, vg_itoa((int)(v + (v < 0 ? -0.5f : 0.5f)), t), 24); if (d->unit[0]) { cat(b, " ", 24); cat(b, d->unit, 24); } return;
  }
  if (d->unit[0] == 's' && d->unit[1] == 't') { cat(b, vg_ftoa(v, 2, t), 24); cat(b, " st", 24); return; }
  if (d->unit[0] == 's') { if (v < 1) { cat(b, vg_itoa((int)(v * 1000 + 0.5f), t), 24); cat(b, " ms", 24); } else { cat(b, vg_ftoa(v, 2, t), 24); cat(b, " s", 24); } return; }
  if (d->unit[0] == 'H') { cat(b, vg_ftoa(v, 1, t), 24); cat(b, " Hz", 24); return; }
  if (d->unit[0] == 's' && d->unit[1] == 't') { cat(b, vg_ftoa(v, 2, t), 24); cat(b, " st", 24); return; }
  if (d->min < 0) { int pc = (int)(v * 100 + (v < 0 ? -0.5f : 0.5f)); if (!pc) { cat(b, "C", 24); return; } cat(b, pc < 0 ? "L" : "R", 24); cat(b, vg_itoa(pc < 0 ? -pc : pc, t), 24); return; }
  if (d->unit[0] == 's') return;
  if (!(d->unit[0])) { cat(b, vg_itoa((int)((v - d->min) / (d->max - d->min) * 100 + 0.5f), t), 24); cat(b, "%", 24); return; }
  cat(b, vg_ftoa(v, 2, t), 24); cat(b, " ", 24); cat(b, d->unit, 24);
}

/* ================================================================ pages ========================================== */
enum { PG_LOOP, PG_SOUND, PG_ENV, PG_ARP, PG_FX, PG_CHOP, PG_SETUP, PG_COUNT };
static const char *const PAGE_NAME[PG_COUNT] = { "LOOP", "SOUND", "ENV", "ARP", "FX", "CHOP", "SETUP" };
#define BG     0x0C0A1A
#define PANEL  0x1C1934
#define PANEL2 0x2A2650
#define LINE   0x3A3660
#define TEXT   0xF2F0FF
#define DIM    0x8C88B0
#define CYAN   0x38C8F8
#define GREEN  0x58E070
#define YELLOW 0xF8D838
#define PINK   0xF878C8
#define RED    0xF83850
#define ORANGE 0xF89838
static const uint32_t TCOL[LT_TRACKS] = { CYAN, GREEN, YELLOW, PINK };
static const uint32_t PAGE_COL[PG_COUNT] = { CYAN, GREEN, YELLOW, ORANGE, PINK, 0xA088FF, DIM };
static const uint32_t FXCOL[LT_FX] = { CYAN, CYAN, CYAN, CYAN, ORANGE, ORANGE, ORANGE, ORANGE, PINK, PINK, PINK, PINK };

static int page, help, shift, sel;
static char toast[48]; static int toast_t;
static void say(const char *s) { toast[0] = 0; cat(toast, s, 48); toast_t = 90; }

/* the encoders 1-4 of each page: a parameter, -1 none (index: page, shift, column) */
static int enc_param(int pg, int sh, int c)
{
  int s = sel;
  switch (pg) {
  case PG_LOOP: return sh ? PM_PAN(c) : PM_LEVEL(c);
  case PG_SOUND: { static const int K[2][4] = { { TK_WAVE, TK_GLIDE, TK_VDLY, TK_VDEP }, { TK_VRATE, -1, -1, -1 } }; return K[sh][c] < 0 ? -1 : PT(s, K[sh][c]); }
  case PG_ENV: { static const int K[4] = { TK_ATK, TK_DEC, TK_SUS, TK_REL }; return sh ? -1 : PT(s, K[c]); }
  case PG_ARP: { static const int K[4] = { TK_ARP, TK_ARPSPD, TK_SWEEP, TK_ECHO }; return sh ? -1 : PT(s, K[c]); }
  case PG_FX: { if (sh) return c == 0 ? P_DRIVE : c == 1 ? P_FXBUS : -1; static const int K[4] = { P_FXPICK, P_FXDEPTH, -2, -3 }; int k = K[c]; return k == -2 ? PT(s, TK_AGE) : k == -3 ? PT(s, TK_FB) : k; }
  case PG_CHOP: { static const int K[2][4] = { { P_CHSENS, P_CHSLICES, P_CHTUNE, P_CHDECAY }, { P_KEYSL, -1, -1, -1 } }; return K[sh][c]; }
  default: { static const int K[2][4] = { { P_INPUT, P_MONITOR, P_AFTER, P_FXBUS }, { P_DRIVE, P_VOLUME, P_KEYSL, -1 } }; return K[sh][c]; }
  }
}

static const char *const SOFT_MAIN[6] = { "UNDO", "CLEAR", "REVERSE", "SPEED", "PUNCH", "SETUP" };
static const char *const SOFT_FX[6] = { "RPT 1/2", "RPT 1/4", "REVERSE", "TAPESTP", "LOWPASS", "PUNCH" };
static const int SOFT_FX_ID[5] = { 1, 2, 4, 5, 9 };
static const char *const SOFT_CHOP[6] = { "CHOP", "KEYS", "SLICE", "EVEN", "PUNCH", "SETUP" };
static const char *const SOFT_SETUP[6] = { "UNDO", "CLEAR", "EXPORT", "SAVE", "PUNCH", "BACK" };
static const char *const *soft(void) { return page == PG_FX ? SOFT_FX : page == PG_CHOP ? SOFT_CHOP : page == PG_SETUP ? SOFT_SETUP : SOFT_MAIN; }

/* ================================================================ the punch-in effects (control side) ============ */
static uint32_t fx_pads, fx_keys, fx_latch, fx_stage;   /* held by pads, by F keys, on the stage; latched (double tap, DATA push) */
static void fx_publish(void) { lt_fx_mask = fx_pads | fx_keys | fx_latch | fx_stage; }
static int fx_pick(void) { return (int)(pget(P_FXPICK) + 0.5f); }
/* a double tap on an effect (pad, F key, stage) latches it, like a pocket operator's held punch; again: it lets go */
static uint64_t fx_t_dn[LT_FX], fx_t_up[LT_FX];
static void fx_tap(int i, int down)
{
  if (i < 0 || i >= LT_FX) return;
  uint64_t now = vibe_frames(), win = (uint64_t)(SR * 0.3f);
  if (down) {
    if (fx_t_up[i] && now - fx_t_up[i] < win && fx_t_up[i] - fx_t_dn[i] < win) {
      fx_latch ^= 1u << i; say((fx_latch >> i) & 1 ? "LATCHED - DOUBLE TAP TO DROP" : "LATCH OFF");
      fx_t_up[i] = 0; fx_publish();
    }
    fx_t_dn[i] = now;
  } else fx_t_up[i] = now;
}

/* ================================================================ the auto-cut (CHOP) ============================ */
static float envh[LT_MAXF / 256 + 2], odf[LT_MAXF / 256 + 2];
static int slice_track = -1, slice_n, slice_sel, slice_even;
static int chop_track(int t)
{
  int len = lt_st.len[t];
  if (lt_st.state[t] == TS_EMPTY || lt_st.state[t] == TS_REC || len < 2048) { say("RECORD A LOOP FIRST"); return 0; }
  const int16_t *b = lt_buf[t][lt_st.cur[t]];
  int H = 256, nh = len / H;
  for (int k = 0; k < nh; k++) { int s = 0; const int16_t *p = b + k * H; for (int i = 0; i < H; i += 2) s += p[i] < 0 ? -p[i] : p[i]; envh[k] = s / (H * 0.5f * 32767.0f); }
  float mx = 1e-6f;
  for (int k = 0; k < nh; k++) {
    float avg = 0; int c = 0; for (int j = k - 4; j < k; j++) if (j >= 0) { avg += envh[j]; c++; }
    avg = c ? avg / c : 0;
    float d = envh[k] - avg * 1.15f; odf[k] = d > 0 ? d : 0; if (odf[k] > mx) mx = odf[k];
  }
  float sens = pget(P_CHSENS), thr = (0.55f - 0.5f * sens) * mx;
  float beat = lt_st.bpm > 1 ? 60.0f * SR / lt_st.bpm : SR * 0.5f;
  int gap = (int)(vd_maxf(beat / 4.0f, SR * 0.06f) / H);
  int on[256], ns = 0; float st[256];
  for (int k = 1; k < nh - 1 && ns < 256; k++) {
    if (odf[k] < thr) continue;
    int peak = 1; for (int j = k - 2; j <= k + 2; j++) if (j >= 0 && j < nh && odf[j] > odf[k]) peak = 0;
    if (!peak) continue;
    if (ns && k - on[ns - 1] < gap) { if (odf[k] > st[ns - 1]) { on[ns - 1] = k; st[ns - 1] = odf[k]; } continue; }
    on[ns] = k; st[ns] = odf[k]; ns++;
  }
  int mode = (int)(pget(P_CHSLICES) + 0.5f), want = mode == 0 ? 16 : mode == 1 ? 4 : mode == 2 ? 8 : 16;
  int out[LT_SLICES + 1], n = 0;
  if (mode == 0 && !slice_even) {
    /* AUTO: the strongest transients, at most 16, in time order (the loop's start is always one) */
    int use[256] = { 0 };
    for (int pick = 0; pick < LT_SLICES - 1 && pick < ns; pick++) { int bi = -1; for (int i = 0; i < ns; i++) if (!use[i] && (bi < 0 || st[i] > st[bi])) bi = i; if (bi < 0) break; use[bi] = 1; }
    out[n++] = 0;
    for (int i = 0; i < ns && n < LT_SLICES; i++) if (use[i]) { int f = on[i] * H - H / 2; if (f > beat / 8 && f < len - 512) out[n++] = f; }
    if (n < 2) { n = 0; mode = 2; want = 8; }
  }
  if (!n) {
    /* EVEN: a grid of 4 / 8 / 16, each point pulled to a transient nearby (within a third of a slice) */
    for (int i = 0; i < want; i++) {
      int g = (int)((double)len * i / want), best = g; float bs = 0;
      if (i && !slice_even) for (int j = 0; j < ns; j++) { int f = on[j] * H - H / 2; int dd = f - g; if (dd < 0) dd = -dd; if (dd < len / want / 3 && st[j] > bs) { bs = st[j]; best = f; } }
      out[n++] = best < 0 ? 0 : best;
    }
  }
  uint32_t gen = lt_slice_gen;
  lt_slices *tab = &lt_slice_tab[gen & 1];
  tab->track = t; tab->count = n;
  for (int i = 0; i < n; i++) tab->start[i] = out[i];
  tab->start[n] = len;
  VIBE_RELEASE();
  lt_slice_gen = gen + 1;
  slice_track = t; slice_n = n; if (slice_sel >= n) slice_sel = 0;
  char m[48] = ""; char tb[8]; cat(m, "T", 48); cat(m, vg_itoa(t + 1, tb), 48); cat(m, " CUT INTO ", 48); cat(m, vg_itoa(n, tb), 48); cat(m, " SLICES", 48);
  say(m);
  return n;
}
static const lt_slices *slices_now(void) { uint32_t g = lt_slice_gen; return g ? &lt_slice_tab[(g - 1) & 1] : 0; }

/* ================================================================ saving and the export ========================= */
static void save_state(void)
{
  static float v[P_COUNT + 1];
  v[0] = 1;                                      /* version */
  for (int i = 0; i < P_COUNT; i++) v[i + 1] = pget(i);
  vibe_store_write("looptron.state", v, sizeof v);
}
static void load_state(void)
{
  static float v[P_COUNT + 1];
  if (vibe_store_read("looptron.state", v, sizeof v) != (int)sizeof v || v[0] != 1) return;
  for (int i = 0; i < P_COUNT; i++) if (i != P_INPUT) vibe_param_set(i, vd_clamp(v[i + 1], PARAMS[i].min, PARAMS[i].max));
}

static int ex_h, ex_pos, ex_len, ex_hdr, ex_stage;   /* the export: a WAV of the loops' mix, written in pieces */
static int16_t ex_chunk[4096 * 2];
static int ex_chunk_n;
static void wav_header(uint8_t *h, int frames)
{
  int bytes = frames * 4, sr = (int)SR;
  const char *r = "RIFF"; for (int i = 0; i < 4; i++) h[i] = (uint8_t)r[i];
  int v = 36 + bytes; h[4] = v; h[5] = v >> 8; h[6] = v >> 16; h[7] = v >> 24;
  const char *w = "WAVEfmt "; for (int i = 0; i < 8; i++) h[8 + i] = (uint8_t)w[i];
  h[16] = 16; h[17] = h[18] = h[19] = 0; h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;
  h[24] = sr; h[25] = sr >> 8; h[26] = sr >> 16; h[27] = sr >> 24;
  int br = sr * 4; h[28] = br; h[29] = br >> 8; h[30] = br >> 16; h[31] = br >> 24;
  h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
  const char *d = "data"; for (int i = 0; i < 4; i++) h[36 + i] = (uint8_t)d[i];
  h[40] = bytes; h[41] = bytes >> 8; h[42] = bytes >> 16; h[43] = bytes >> 24;
}
static void export_start(void)
{
  if (ex_h > 0) { say("EXPORT RUNS"); return; }
  int L = 0; for (int t = 0; t < LT_TRACKS; t++) if (lt_st.state[t] == TS_PLAY || lt_st.state[t] == TS_DUB) if (lt_st.len[t] > L) L = lt_st.len[t];
  if (!L) { say("NOTHING TO EXPORT"); return; }
  char path[VIBE_MEDIA_PATH];
  int h = vibe_media_create("looptron mix.wav", path, sizeof path);
  if (h <= 0) { say("NO PLACE TO WRITE"); return; }
  ex_h = h; ex_pos = 0; ex_len = L; ex_hdr = 0; ex_chunk_n = 0; ex_stage = 1;
  say("EXPORTING THE MIX");
}
static void export_step(void)                    /* from draw and events: a few pieces at a time, never waits */
{
  for (int rounds = 0; rounds < 8 && ex_h > 0; rounds++) {
    if (!ex_hdr) { uint8_t h[44]; wav_header(h, ex_len); int r = vibe_media_append(ex_h, h, 44); if (r == VIBE_MEDIA_PENDING) return; if (r < 0) { vibe_media_close(ex_h, 0); ex_h = 0; say("EXPORT FAILED"); return; } ex_hdr = 1; }
    if (!ex_chunk_n) {
      if (ex_pos >= ex_len) { vibe_media_close(ex_h, 1); ex_h = 0; say("SAVED: LOOPTRON MIX.WAV"); return; }
      int n = ex_len - ex_pos; if (n > 4096) n = 4096;
      for (int i = 0; i < n; i++) {
        float l = 0, r = 0;
        for (int t = 0; t < LT_TRACKS; t++) {
          int st = lt_st.state[t], len = lt_st.len[t];
          if ((st != TS_PLAY && st != TS_DUB) || !len || pget(PM_MUTE(t)) > 0.5f) continue;
          float x = lt_buf[t][lt_st.cur[t]][(ex_pos + i) % len] * (1.0f / 32767.0f) * pget(PM_LEVEL(t)) * 1.4f, p = pget(PM_PAN(t));
          l += x * (0.5f - 0.5f * p); r += x * (0.5f + 0.5f * p);
        }
        l = vd_tanh(l); r = vd_tanh(r);
        ex_chunk[2 * i] = (int16_t)(l * 32000); ex_chunk[2 * i + 1] = (int16_t)(r * 32000);
      }
      ex_chunk_n = n;
    }
    int r = vibe_media_append(ex_h, ex_chunk, ex_chunk_n * 4);
    if (r == VIBE_MEDIA_PENDING) return;
    if (r < 0) { vibe_media_close(ex_h, 0); ex_h = 0; say("EXPORT FAILED"); return; }
    ex_pos += ex_chunk_n; ex_chunk_n = 0;
  }
}

/* ================================================================ init =========================================== */
#define STW 960
#define STH 540
static uint16_t stage_px[STW * STH];
void vibe_on_init(float sample_rate)
{
  SR = sample_rate;
  for (int i = 0; i < LT_SOUNDS; i++) SOUNDN[i] = lt_sound_name(i);
  build_params();
  vibe_params(PARAMS, P_COUNT);
  vibe_param_groups(GROUPS);
  static const vibe_card CARDS[] = { { "LOOPER", 4, "what REC does after the first pass" }, { "MIXER", 8, 0 },
    { "PUNCH", 6, "hold pads 5-16 to punch in" }, { "MASTER", 3, 0 }, { "INPUT", 3, "line, mic or guitar (Hi-Z)" },
    { "SOUND", 8, "the chip voice the keys play on this track" }, { "TAPE", 4, 0 }, { "CHOP", 12, "cut a loop into slices for the pads" } };
  vibe_editor_cards(CARDS, sizeof CARDS / sizeof CARDS[0]);
  vibe_editor_accent(CYAN);
  vibe_editor_tab_color("LOOP", CYAN); vibe_editor_tab_color("FX", PINK); vibe_editor_tab_color("OUT", DIM); vibe_editor_tab_color("CHOP", 0xA088FF);
  static const char *const TABS[LT_TRACKS] = { "T1", "T2", "T3", "T4" };
  for (int t = 0; t < LT_TRACKS; t++) { vibe_editor_tab_color(TABS[t], TCOL[t]);
    vibe_editor_control(PM_PAN(t), VIBE_CTL_BIPOLAR); vibe_editor_control(PM_MUTE(t), VIBE_CTL_TOGGLE); vibe_editor_control(PT(t, TK_SWEEP), VIBE_CTL_BIPOLAR);
    vibe_editor_control(PT(t, TK_SOUND), VIBE_CTL_MENU); vibe_editor_control(PT(t, TK_WAVE), VIBE_CTL_MENU); vibe_editor_control(PT(t, TK_ARP), VIBE_CTL_MENU); }
  vibe_editor_control(P_FXPICK, VIBE_CTL_MENU); vibe_editor_control(P_INPUT, VIBE_CTL_MENU);
  vibe_param_help(P_AFTER, "PLAY: a new loop plays on after the first pass. DUB: it keeps recording layers on top.");
  vibe_param_help(P_FXBUS, "LOOPS: punch-in effects hit the loops only, you play on clean. ALL: your live playing too.");
  vibe_param_help(P_INPUT, "Record IN 1 / IN 2 into the loops: a guitar, a mic, another synth. GUITAR = Hi-Z on the VIBE.");
  for (int t = 0; t < LT_TRACKS; t++) { vibe_param_help(PT(t, TK_FB), "How much of the loop stays on each overdub pass: 100% keeps all, less fades old layers like a tape loop.");
    vibe_param_help(PT(t, TK_AGE), "Tape age: wow, flutter, a darker top and a little hiss on this track's loop."); }
  vibe_notes(VIBE_NOTES);
  vf_mode(VF_ON_HOLD); vf_clicks(1);
  lt_engine_init(sample_rate);
  vibe_stage(stage_px, STW, STH, BG, 0);         /* the stage: where a host shows one (never needed to play) */
  load_state();
  lt_sel = sel = 0;
  vibe_param_set(P_SELECT, 1);
}

/* ================================================================ events ========================================= */
static void select_track(int t)
{
  if (t < 0) t = 0; if (t >= LT_TRACKS) t = LT_TRACKS - 1;
  if (t == sel) return;
  sel = t; lt_sel = t; vibe_param_set(P_SELECT, (float)(t + 1));
}

static void track_cycle(int t)
{
  if (pget(PM_MUTE(t)) > 0.5f) vibe_param_set(PM_MUTE(t), 0);
  lt_send(C_TRACK, t, TA_CYCLE, 0);
}

static void set_input(void)
{
  int m = (int)(pget(P_INPUT) + 0.5f);
  if (m > 0) {
    static int asked; if (!asked) { vibe_request(VIBE_REQ_AUDIO_INPUT); asked = 1; }
    int mode = m == 1 ? VIBE_IN_LINE : m == 2 ? VIBE_IN_MIC : VIBE_IN_HIZ;
    vibe_input_mode(0, mode); vibe_input_mode(1, mode);
  }
  lt_input_on = m > 0;
}

/* pads, the pedal: held a second = take it back (UNDO), with SHIFT = CLEAR */
typedef struct { int down, fired, shift, defer, has; uint64_t t0, heard; } holdk;
static holdk hold_pad[4], hold_pedal, hold_rec;
static int rec_t, rec_shift;
static void hold_check(holdk *h, int t, int released)
{
  if (!h->down || h->fired) return;
  if (vibe_frames() - h->t0 >= (uint64_t)SR) {
    h->fired = 1;
    if (h->shift) { lt_send(C_TRACK, t, TA_CLEAR, 0); say("TRACK CLEARED"); }
    else { lt_send(C_TRACK, t, TA_UNDO, 0); say("UNDO"); }
  }
  if (released) {
    /* a playing track: the press becomes a dub only now (a hold was an undo), from where the press was heard */
    if (h->defer && !h->fired) { if (pget(PM_MUTE(t)) > 0.5f) vibe_param_set(PM_MUTE(t), 0); lt_send_at(C_TRACK, t, TA_CYCLE, 0, h->has, h->heard); }
    h->down = 0; h->defer = 0;
  }
}
static void hold_press(holdk *h, int t, int sh)
{
  h->down = 1; h->fired = 0; h->shift = sh; h->t0 = vibe_frames();
  h->defer = !sh && lt_st.running && lt_st.state[t] == TS_PLAY;
  h->has = vibe_event_heard(&h->heard);
  if (!h->has) { h->heard = vibe_frames(); h->has = 1; }   /* (a host that cannot say: about now) */
}

static int clear_all_arm;
static int heldkeys[128];

/* a track's loop button (pad 1-4, SHIFT + F1-F4, the stage's reel): tap = rec / play / dub, held 1 s = undo */
static void track_press(int t, int down, int sh)
{
  if (down) {
    hold_press(&hold_pad[t], t, sh);
    if (sh) vibe_param_set(PM_MUTE(t), pget(PM_MUTE(t)) > 0.5f ? 0 : 1);
    else { select_track(t); if (!hold_pad[t].defer) track_cycle(t); }
  } else hold_check(&hold_pad[t], t, 1);
}

/* CAPTURE: the selected track is empty and loops are playing – keep the last loop you played, no REC needed */
static int can_capture(void) { return lt_st.state[sel] == TS_EMPTY && lt_st.master_len && lt_st.running && !((lt_st.capturing >> sel) & 1); }
static void capture(void) { lt_send(C_CAPTURE, sel, 0, 0); say("CAPTURED WHAT YOU JUST PLAYED"); }

static const char *soft_cap(int k)
{
  if (k == 1 && page != PG_FX && page != PG_CHOP && page != PG_SETUP && can_capture()) return "CAPTURE";
  return soft()[k];
}

static int fshift[6], fk_bit[6];
static void soft_key(int k, int down)
{
  if (down) fshift[k] = shift && k < 4;
  if (fshift[k]) { track_press(k, down, 0); if (!down) fshift[k] = 0; return; }   /* SHIFT + F1-F4: the four loop buttons */
  if (page == PG_FX || k == 4) {                  /* effects while held (a double tap latches) */
    if (down) fk_bit[k] = page == PG_FX && k < 5 ? SOFT_FX_ID[k] : fx_pick();
    int i = fk_bit[k];
    if (down) fx_keys |= 1u << i; else fx_keys &= ~(1u << i);
    fx_tap(i, down); fx_publish(); return;
  }
  if (!down) return;
  if (page == PG_CHOP) {
    switch (k) {
    case 0: slice_even = 0; chop_track(sel); break;
    case 1: pset(P_KEYSL, pget(P_KEYSL) > 0.5f ? 0 : 1); say(pget(P_KEYSL) > 0.5f ? "KEYS PLAY SLICES (C3 UP)" : "KEYS PLAY THE SYNTH"); break;
    case 2: lt_send(C_SLICE_ON, slice_sel, 0, 0.9f); break;
    case 3: slice_even = 1; chop_track(sel); slice_even = 0; break;
    case 5: page = PG_SETUP; break;
    }
    return;
  }
  if (page == PG_SETUP) {
    switch (k) {
    case 0: lt_send(C_TRACK, sel, TA_UNDO, 0); say("UNDO"); break;
    case 1: lt_send(C_TRACK, sel, TA_CLEAR, 0); say("TRACK CLEARED"); break;
    case 2: export_start(); break;
    case 3: save_state(); say("SETTINGS SAVED"); break;
    case 5: page = PG_LOOP; break;
    }
    return;
  }
  switch (k) {
  case 0: lt_send(C_TRACK, sel, TA_UNDO, 0); say(lt_st.state[sel] == TS_REC ? "TAKE CANCELLED" : "UNDO / REDO"); break;
  case 1: if (can_capture()) capture(); else { lt_send(C_TRACK, sel, TA_CLEAR, 0); say("TRACK CLEARED"); } break;
  case 2: lt_send(C_TRACK, sel, TA_REV, 0); break;
  case 3: lt_send(C_TRACK, sel, TA_SPEED, 0); break;
  case 5: page = PG_SETUP; break;
  }
}

void apply_sound(int t, int s);
static void open_page(int p) { page = p; help = 0; }

static void tap(int x, int y)
{
  if (y >= 40 && y < 68) { int w = 460 / PG_COUNT, i = (x - 10) / w; if (x >= 10 && i >= 0 && i < PG_COUNT) open_page(i); return; }
  if (y < 40 && x > 150 && x < 330) { select_track((sel + 1) % LT_TRACKS); return; }
  if (y >= 70 && y < 198) {
    if (page == PG_LOOP && x >= 10 && x < 470) { select_track((x - 10) / 115); return; }
    if (page == PG_FX) { int c = (x - 10) / 115, r = (y - 72) / 42; if (c >= 0 && c < 4 && r >= 0 && r < 3) pset(P_FXPICK, (float)(r * 4 + c)); return; }
    if (page == PG_CHOP && slice_n) {           /* a tap on the waveform plays the slice there */
      const lt_slices *s = slices_now(); if (!s) return;
      int len = lt_st.len[s->track]; if (!len) return;
      int f = (int)((double)(x - 16) / 448.0 * len);
      for (int i = 0; i < s->count; i++) if (f >= s->start[i] && f < s->start[i + 1]) { slice_sel = i; lt_send(C_SLICE_ON, i, 0, 0.9f); }
      return;
    }
    if (page == PG_SOUND || page == PG_ENV || page == PG_ARP) { int d = x < 240 ? -1 : 1; int s = (int)(pget(PT(sel, TK_SOUND)) + 0.5f); s = (s + d + LT_SOUNDS) % LT_SOUNDS; apply_sound(sel, s); }
  }
}

void apply_sound(int t, int s)
{
  float pr[TK_COUNT];
  lt_sound_preset(s, pr);
  vibe_param_set(PT(t, TK_SOUND), (float)s);
  for (int k = TK_WAVE; k <= TK_ECHO; k++) vibe_param_set(PT(t, k), pr[k]);
  if (t == sel) lt_send(C_INSTR, t, 0, 0);
}

static void stage_event(const vibe_event *e);
void vibe_on_event(const vibe_event *e)
{
  int id, r = vf_event(e, &id);
  if (r != VF_NO) return;
  switch (e->type) {
  case VIBE_EV_NOTE: {
    int n = e->id;
    if (pget(P_KEYSL) > 0.5f && n >= 48 && n < 48 + LT_SLICES && e->midi[1] != VIBE_NOTE_HOST) {
      if (e->down) { slice_sel = n - 48; lt_send(C_SLICE_ON, n - 48, 0, e->value); }
      return;
    }
    if (e->down) { heldkeys[n] = 1; lt_send(C_NOTE_ON, n, 0, e->value > 0 ? e->value : 0.01f); }
    else { heldkeys[n] = 0; lt_send(C_NOTE_OFF, n, 0, 0); }
    break; }
  case VIBE_EV_MIDI: {
    uint8_t st = e->midi[0] & 0xF0;
    if (st == 0xE0) lt_bend = ((e->midi[1] | (e->midi[2] << 7)) - 8192) / 8192.0f * 2.0f;
    else if (st == 0xB0 && e->midi[1] == 1) lt_modw = e->midi[2] / 127.0f;
    break; }
  case VIBE_EV_PAD: {
    int p = e->id;
    if (p >= 16) break;
    if (page == PG_CHOP) { if (e->down) { slice_sel = p; lt_send(C_SLICE_ON, p, 0, e->value); } break; }
    if (p < 4) track_press(p, e->down, e->down ? shift : hold_pad[p].shift);
    else {
      if (e->down) fx_pads |= 1u << (p - 4); else fx_pads &= ~(1u << (p - 4));
      fx_tap(p - 4, e->down); fx_publish();
    }
    break; }
  case VIBE_EV_PEDAL:
    if (e->id == VIBE_PEDAL_SWITCH) {
      if (e->down) { hold_press(&hold_pedal, sel, 0); if (!hold_pedal.defer) track_cycle(sel); }
      else hold_check(&hold_pedal, sel, 1);
    } else pset(P_FXDEPTH, e->value);
    break;
  case VIBE_EV_ENCODER: {
    float v = e->value;
    if (e->id <= VE_4) { int p = enc_param(page, shift, e->id); if (p >= 0) pturn(p, v, 0); if (page == PG_SETUP && p == P_INPUT) set_input(); }
    else if (e->id == VE_A) { static float acc; acc += v; int k = (int)acc; if (k) { acc -= k; select_track((sel + k + 4 * LT_TRACKS) % LT_TRACKS); } }
    else if (e->id == VE_B) { static float acc; acc += v; int k = (int)acc; if (k) { acc -= k; int s = (int)(pget(PT(sel, TK_SOUND)) + 0.5f); apply_sound(sel, (s + k + LT_SOUNDS * 4) % LT_SOUNDS); } }
    else if (e->id == VE_DATA) {
      static float acc; acc += v; int k = (int)acc; if (!k) break; acc -= k;
      if (page == PG_CHOP) { if (slice_n) slice_sel = (slice_sel + k + slice_n * 4) % slice_n; }
      else {
        uint32_t old = 1u << fx_pick();
        pset(P_FXPICK, (float)((fx_pick() + k + LT_FX * 4) % LT_FX));
        if (fx_latch & old) { fx_latch = (fx_latch & ~old) | (1u << fx_pick()); fx_publish(); }   /* a latched pick walks along */
      }
    }
    break; }
  case VIBE_EV_PARAM:
    if (e->id == P_SELECT) { int t = (int)(e->value + 0.5f) - 1; if (t >= 0 && t < LT_TRACKS) { sel = t; lt_sel = t; } }
    if (e->id == P_INPUT) set_input();
    break;
  case VIBE_EV_TRANSPORT:
    if (e->id == VIBE_TRANSPORT_PLAY) { if (e->down) lt_send(C_PLAY_ALL, 0, 0, 0); else lt_send(C_STOP_ALL, 0, 0, 0); }
    break;
  case VIBE_EV_SAVE: save_state(); break;
  case VIBE_EV_MEDIA: export_step(); break;
  case VIBE_EV_STAGE: stage_event(e); break;
  case VIBE_EV_TOUCH:
    if (e->id == VIBE_TOUCH_DOWN && !help) tap(VIBE_TOUCH_X(e), VIBE_TOUCH_Y(e));
    break;
  case VIBE_EV_BUTTON: {
    int b = e->id;
    if (b == VB_SHIFT) { shift = e->down; if (!e->down) { for (int i = 0; i < 4; i++) hold_pad[i].shift = hold_pad[i].shift; } break; }
    if (b >= VB_F1 && b <= VB_F6) { soft_key(b - VB_F1, e->down); break; }
    if (b == VB_REC) {                            /* REC: tap = rec / play / dub, held 1 s = undo, SHIFT + REC = mute */
      if (e->down && shift) { int m = pget(PM_MUTE(sel)) > 0.5f; vibe_param_set(PM_MUTE(sel), m ? 0 : 1); say(m ? "UNMUTED" : "MUTED"); rec_shift = 1; break; }
      if (!e->down && rec_shift) { rec_shift = 0; break; }
      if (e->down) {
        rec_t = sel; hold_press(&hold_rec, sel, 0); if (!hold_rec.defer) track_cycle(sel);
      } else hold_check(&hold_rec, rec_t, 1);
      break;
    }
    if (!e->down) break;
    if (b == VB_HOME) { help = !help; break; }
    if (b == VB_RETURN) { if (help) help = 0; else open_page(PG_LOOP); break; }
    if (b >= VB_K1 && b <= VB_K6) { open_page(page == b - VB_K1 ? PG_LOOP : b - VB_K1); if (b == VB_K6 && slice_track != sel) {} break; }
    if (b == VB_MENU) { open_page(page == PG_SETUP ? PG_LOOP : PG_SETUP); break; }
    if (b == VB_LEFT) { select_track((sel + LT_TRACKS - 1) % LT_TRACKS); break; }
    if (b == VB_RIGHT) { select_track((sel + 1) % LT_TRACKS); break; }
    if (b == VB_PLAY) { for (int t = 0; t < LT_TRACKS; t++) vibe_param_set(PM_MUTE(t), 0); lt_send(C_PLAY_ALL, 0, 0, 0); break; }
    if (b == VB_STOP) {
      if (shift) { if (clear_all_arm > 0) { lt_send(C_CLEAR_ALL, 0, 0, 0); say("ALL LOOPS CLEARED"); clear_all_arm = 0; } else { clear_all_arm = 120; say("SHIFT+STOP AGAIN: CLEAR ALL"); } }
      else lt_send(C_STOP_ALL, 0, 0, 0);
      break;
    }
    if (b == VB_DATA_PUSH || b == VB_ENTER) {
      if (page == PG_CHOP) { if (slice_n) lt_send(C_SLICE_ON, slice_sel, 0, 0.9f); else chop_track(sel); }
      else { uint32_t m = 1u << fx_pick(); fx_latch ^= m; fx_publish(); say(fx_latch & m ? "FX LATCHED (PRESS AGAIN TO DROP)" : "FX OFF"); }
      break;
    }
    break; }
  default: break;
  }
}

/* ================================================================ drawing ======================================== */
static void ring(float cx, float cy, float r, float frac, uint32_t col, uint32_t bg, float th)
{
  const int N = 48;
  for (int i = 0; i < N; i++) {
    float a0 = (float)i / N, a1 = (float)(i + 1) / N;
    float x0 = cx + r * vd_sin(a0), y0 = cy - r * vd_sin(a0 + 0.25f), x1 = cx + r * vd_sin(a1), y1 = cy - r * vd_sin(a1 + 0.25f);
    vg_line(x0, y0, x1, y1, th, a1 <= frac + 0.0001f ? col : bg);
  }
}

static const char *state_name(int t)
{
  int s = lt_st.state[t];
  if (s == TS_EMPTY) return "EMPTY";
  if (s == TS_REC) return lt_st.target[t] ? "CLOSING" : "REC";
  if (s == TS_DUB) return "DUB";
  if (pget(PM_MUTE(t)) > 0.5f) return "MUTED";
  return lt_st.running ? "PLAY" : "STOPPED";
}
static uint32_t state_col(int t)
{
  int s = lt_st.state[t];
  if (s == TS_REC) return RED;
  if (s == TS_DUB) return ORANGE;
  if (s == TS_EMPTY || pget(PM_MUTE(t)) > 0.5f || !lt_st.running) return DIM;
  return TCOL[t];
}
static float track_frac(int t)
{
  int s = lt_st.state[t];
  if (s == TS_REC) { int tg = lt_st.target[t]; return tg ? (float)lt_st.rec_frames[t] / tg : (lt_st.master_len ? (float)(lt_st.rec_frames[t] % lt_st.master_len) / lt_st.master_len : 1.0f); }
  if (s == TS_EMPTY || !lt_st.len[t]) return 0;
  float f = (float)lt_st.pos[t] / lt_st.len[t];
  return lt_st.rev[t] ? 1.0f - f : f;
}

static void draw_lanes(void)
{
  char b[24];
  for (int t = 0; t < LT_TRACKS; t++) {
    int x = 10 + t * 115;
    if (t == sel) vg_round(x + 2, 72, 109, 126, 8, PANEL2);
    float cx = x + 56, cy = 124;
    uint32_t c = state_col(t);
    if (lt_st.state[t] == TS_REC && ((lt_st.blocks >> 6) & 1)) vg_circle(cx, cy, 33, 0x40101A);
    ring(cx, cy, 40, track_frac(t), c, LINE, lt_st.state[t] == TS_EMPTY ? 2 : 6);
    vg_text(vg_itoa(t + 1, b), (int)cx, (int)cy - 26, VG_BIG, t == sel ? TCOL[t] : TEXT, VG_CENTER);
    vg_text(state_name(t), (int)cx, (int)cy + 2, VG_SMALL, c, VG_CENTER);
    /* how long: in bars of the first loop, or seconds */
    if (lt_st.len[t] && lt_st.master_len) {
      float r = (float)lt_st.len[t] / lt_st.master_len; b[0] = 0;
      if (r < 0.99f) { cat(b, r < 0.3f ? "1/4" : "1/2", 24); } else { char u[8]; cat(b, "x", 24); cat(b, vg_itoa((int)(r + 0.5f), u), 24); }
      if (lt_st.speed[t] == 0) cat(b, " 1/2SPD", 24); else if (lt_st.speed[t] == 2) cat(b, " 2SPD", 24);
      if (lt_st.rev[t]) cat(b, " REV", 24);
      vg_text(b, (int)cx, (int)cy + 18, VG_SMALL, DIM, VG_CENTER);
    }
    /* the level meter */
    int m = (int)(lt_st.peak[t] * 70); if (m > 70) m = 70;
    vg_rect(x + 104, 88, 4, 72, LINE); vg_rect(x + 104, 160 - m, 4, m, m > 62 ? RED : TCOL[t]);
    vg_text(lt_sound_name((int)(pget(PT(t, TK_SOUND)) + 0.5f)), (int)cx, 176, VG_SMALL, t == sel ? TEXT : DIM, VG_CENTER);
  }
}

static void draw_sound(void)
{
  /* left: one cycle of the wave; right: the pitch over time – the glide in, the vibrato coming after its delay */
  int w = (int)(pget(PT(sel, TK_WAVE)) + 0.5f);
  vg_round(12, 74, 200, 120, 8, PANEL);
  vg_text(LT_WAVE_NAME[w], 20, 78, VG_SMALL, DIM, VG_LEFT);
  float px = 0, py = 0;
  for (int i = 0; i <= 64; i++) {
    float p = i / 64.0f, v;
    switch (w) {
    case W_P12: v = p < 0.125f ? 1 : -1; break; case W_P25: v = p < 0.25f ? 1 : -1; break; case W_P50: v = p < 0.5f ? 1 : -1; break;
    case W_TRI: { int k = (int)(p * 32) & 31; v = ((k < 16 ? 15 - k : k - 16) - 7.5f) / 7.5f; break; }
    case W_NOISE: case W_METAL: case W_DRUMS: v = (float)((int)((vd_sin(p * 7.3f) * 9187.0f)) % 16) / 8.0f; v = v > 1 ? 1 : v < -1 ? -1 : v; break;
    case W_WAVEA: v = (float)(int)((0.65f * vd_sin(p) + 0.35f * (p < 0.5f ? 4 * p - 1 : 3 - 4 * p)) * 7.5f) / 7.5f; break;
    default: v = (float)(int)((0.7f * vd_sin(p) + 0.3f * vd_sin(3 * p + 0.25f)) * 7.5f) / 7.5f; break;
    }
    float x = 24 + p * 176, y = 140 - v * 36;
    if (i) { vg_line(px, py, x, py, 2, GREEN); vg_line(x, py, x, y, 2, GREEN); }
    px = x; py = y;
  }
  vg_round(220, 74, 248, 120, 8, PANEL);
  vg_text("PITCH  ·  glide  ·  delayed vibrato", 228, 78, VG_SMALL, DIM, VG_LEFT);
  float gl = pget(PT(sel, TK_GLIDE)), dl = pget(PT(sel, TK_VDLY)), dp = pget(PT(sel, TK_VDEP)), rt = pget(PT(sel, TK_VRATE)), sw = pget(PT(sel, TK_SWEEP));
  float lx = 0, ly = 0;
  for (int i = 0; i <= 120; i++) {
    float t = i / 120.0f * 1.2f;                  /* 1.2 seconds */
    float g = gl > 0.001f ? vd_exp2(-t / (gl * 0.35f + 0.0001f) * 1.44f) : 0;
    float pitch = -5.0f * g;
    float ramp = (t - dl) / 0.15f; ramp = ramp < 0 ? 0 : ramp > 1 ? 1 : ramp;
    pitch += dp * ramp * vd_sin(t * rt);
    if (sw != 0 && t < 0.15f) { float k = 1 - t / 0.15f; pitch += sw * k * k * 0.25f; }
    float x = 230 + i * 1.9f, y = 140 - pitch * 8;
    if (y < 96) y = 96; if (y > 188) y = 188;
    if (i) vg_line(lx, ly, x, y, 2, YELLOW);
    lx = x; ly = y;
  }
  if (dl > 0) { float x = 230 + dl / 1.2f * 228; vg_line(x, 98, x, 188, 1, LINE); vg_text("vib", (int)x + 3, 172, VG_SMALL, DIM, VG_LEFT); }
}

static void draw_env(void)
{
  vg_round(12, 74, 456, 120, 8, PANEL);
  float a = pget(PT(sel, TK_ATK)), d = pget(PT(sel, TK_DEC)), s = pget(PT(sel, TK_SUS)), rl = pget(PT(sel, TK_REL));
  float tot = a + d + 0.4f + rl + 0.001f, sc = 430.0f / tot;
  float lx = 24, ly = 186;
  /* the envelope as the old chips step it: 16 levels */
  for (int i = 0; i <= 215; i++) {
    float t = i / 215.0f * tot, v;
    if (t < a) v = t / (a + 1e-4f);
    else if (t < a + d) v = s + (1 - s) * vd_exp2(-(t - a) / (d * 0.35f + 1e-4f) * 1.44f);
    else if (t < a + d + 0.4f) v = s;
    else v = s * vd_exp2(-(t - a - d - 0.4f) / (rl * 0.35f + 1e-4f) * 1.44f);
    v = (float)(int)(v * 15 + 0.5f) / 15.0f;
    float x = 24 + t * sc, y = 186 - v * 96;
    vg_line(lx, ly, x, ly, 2, YELLOW); vg_line(x, ly, x, y, 2, YELLOW);
    lx = x; ly = y;
  }
  vg_text("16-STEP VOLUME, AS THE OLD SOUND CHIPS", 24, 78, VG_SMALL, DIM, VG_LEFT);
}

static void draw_arp(void)
{
  vg_round(12, 74, 456, 120, 8, PANEL);
  int arp = (int)(pget(PT(sel, TK_ARP)) + 0.5f);
  static const int IV[ARP_COUNT][4] = { {0}, {0, 4, 7, 4}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 12, 0, 12}, {0, 7, 12, 7} };
  static const int IVN[ARP_COUNT] = { 1, 3, 4, 4, 2, 3 };
  vg_text(arp == ARP_OFF ? "ARP OFF – keys play straight" : arp == ARP_HELD ? "HELD: the keys you hold, in turn (one key: major)" : "ARPEGGIO, 60 STEPS A SECOND DIVIDED BY SPEED", 24, 78, VG_SMALL, DIM, VG_LEFT);
  int n = arp == ARP_OFF ? 1 : IVN[arp];
  for (int i = 0; i < 16; i++) {
    int v = IV[arp][i % n];
    int h = 12 + v * 5;
    int x = 24 + i * 27;
    vg_round(x, 180 - h, 22, h, 3, arp == ARP_OFF ? LINE : (i % n == 0 ? ORANGE : 0x8A5A2A));
  }
  float sw = pget(PT(sel, TK_SWEEP)), e = pget(PT(sel, TK_ECHO));
  char b[32], t[8]; b[0] = 0;
  if (sw != 0) { cat(b, "SWEEP ", 32); cat(b, vg_itoa((int)sw, t), 32); cat(b, " ST  ", 32); }
  if (e > 0.01f) { cat(b, "ECHO ", 32); cat(b, vg_itoa((int)(e * 125), t), 32); cat(b, "%", 32); }
  vg_text(b, 456, 78, VG_SMALL, ORANGE, VG_RIGHT);
}

static void draw_fx(void)
{
  int pick = fx_pick(); uint32_t m = (uint32_t)lt_st.fx_active;
  for (int i = 0; i < LT_FX; i++) {
    int c = i % 4, r = i / 4, x = 12 + c * 115, y = 72 + r * 42;
    int on = (m >> i) & 1;
    vg_round(x, y, 109, 38, 6, on ? FXCOL[i] : PANEL);
    if (i == pick) vg_frame(x, y, 109, 38, 2, TEXT);
    char pb[4]; pb[0] = 0; char u[8]; cat(pb, vg_itoa(i + 5, u), 4);
    vg_text(pb, x + 6, y + 3, VG_SMALL, on ? 0x000000 : DIM, VG_LEFT);
    if ((fx_latch >> i) & 1) vg_text("LATCH", x + 103, y + 3, VG_SMALL, on ? 0x000000 : YELLOW, VG_RIGHT);
    vg_text(LT_FX_NAME[i], x + 55, y + 16, VG_BOLD, on ? 0x000000 : TEXT, VG_CENTER);
  }
}

static void draw_chop(void)
{
  int t = slice_track >= 0 ? slice_track : sel;
  int len = lt_st.len[t];
  vg_round(12, 74, 456, 120, 8, PANEL);
  if (!len || lt_st.state[t] == TS_EMPTY || lt_st.state[t] == TS_REC) {
    vg_text("RECORD A LOOP, THEN F1 CHOP CUTS IT AT ITS HITS", 240, 120, VG_MED, DIM, VG_CENTER);
    vg_text("pads 1-16 play the slices · F2: the keys play them too", 240, 146, VG_SMALL, DIM, VG_CENTER);
    return;
  }
  const int16_t *b = lt_buf[t][lt_st.cur[t]];
  uint32_t col = TCOL[t];
  for (int x = 0; x < 448; x++) {
    int s0 = (int)((double)x * len / 448), s1 = (int)((double)(x + 1) * len / 448), mx = 0;
    int step = (s1 - s0) / 24; if (step < 1) step = 1;
    for (int i = s0; i < s1; i += step) { int v = b[i] < 0 ? -b[i] : b[i]; if (v > mx) mx = v; }
    int h = mx * 52 / 32767; if (h < 1) h = 1;
    vg_rect(16 + x, 134 - h, 1, 2 * h, col);
  }
  const lt_slices *s = slices_now();
  if (s && s->track == t) {
    for (int i = 0; i < s->count; i++) {
      int x = 16 + (int)((double)s->start[i] * 448 / len);
      int x2 = 16 + (int)((double)s->start[i + 1] * 448 / len);
      if (i == slice_sel) vg_rect_a(x, 78, x2 - x, 112, PAGE_COL[PG_CHOP], 0.25f);
      vg_line((float)x, 78, (float)x, 190, 1, i == lt_st.slice_on ? TEXT : 0xA088FF);
      char u[8]; vg_text(vg_itoa(i + 1, u), x + 3, 78, VG_SMALL, i == slice_sel ? TEXT : DIM, VG_LEFT);
    }
  }
  int px = 16 + (int)((double)lt_st.pos[t] * 448 / len);
  vg_line((float)px, 78, (float)px, 190, 1, 0xFFFFFF);
  if (pget(P_KEYSL) > 0.5f) vg_text("KEYS: SLICES", 462, 176, VG_SMALL, YELLOW, VG_RIGHT);
}

static void draw_setup(void)
{
  vg_round(12, 74, 456, 120, 8, PANEL);
  char b[96], t[12];
  int m = (int)(pget(P_INPUT) + 0.5f);
  vg_text("INPUT", 24, 82, VG_BOLD, DIM, VG_LEFT);
  vg_text(m ? INPUTS[m] : "OFF – turn encoder 1 to record a guitar, a mic, a synth", 90, 82, VG_SMALL, m ? GREEN : DIM, VG_LEFT);
  if (m) { int w = (int)(lt_st.in_peak * 300); if (w > 300) w = 300; vg_rect(160, 84, 300, 10, LINE); vg_rect(160, 84, w, 10, w > 280 ? RED : GREEN); }
  b[0] = 0; cat(b, "LATENCY  out ", 96); cat(b, vg_itoa(vibe_latency_out(), t), 96); cat(b, "  in ", 96); cat(b, vg_itoa(vibe_latency_in(), t), 96); cat(b, " frames: overdubs land where you heard them", 96);
  vg_text(b, 24, 106, VG_SMALL, DIM, VG_LEFT);
  b[0] = 0; cat(b, "LOOP MEMORY  up to ", 96); cat(b, vg_itoa((int)(LT_MAXF / SR), t), 96); cat(b, " s a track, 4 tracks, one undo each", 96);
  vg_text(b, 24, 126, VG_SMALL, DIM, VG_LEFT);
  vg_text("PEDAL  tap = rec / play / dub · hold 1 s = undo · expression = FX depth", 24, 146, VG_SMALL, DIM, VG_LEFT);
  vg_text("GATE OUT  a pulse every beat · CV OUT  the note you play (1 V/oct)", 24, 166, VG_SMALL, DIM, VG_LEFT);
  vg_text("LOOPTRON 1.0 · MIT · built with the VIBE FM SDK", 456, 182, VG_SMALL, 0x5A5680, VG_RIGHT);
}

/* the FM-1 (VIBE FM Link): a 240 x 240 picture of the four tracks for its screen */
static uint16_t link_px[240 * 240];
static void draw_link(void)
{
  vg_begin_size(link_px, 240, 240);
  vg_clear(BG);
  vg_text("LOOPTRON", 8, 4, VG_BOLD, CYAN, VG_LEFT);
  char b[24], t8[8];
  b[0] = 'T'; b[1] = (char)('1' + sel); b[2] = ' '; b[3] = 0; cat(b, lt_sound_name((int)(pget(PT(sel, TK_SOUND)) + 0.5f)), 24);
  vg_text(b, 232, 4, VG_SMALL, TCOL[sel], VG_RIGHT);
  for (int t = 0; t < LT_TRACKS; t++) {
    int cx = 60 + (t % 2) * 120, cy = 70 + (t / 2) * 100;
    if (t == sel) vg_round(cx - 56, cy - 46, 112, 94, 8, PANEL2);
    uint32_t c = state_col(t);
    ring((float)cx, (float)cy, 34, track_frac(t), c, LINE, lt_st.state[t] == TS_EMPTY ? 2 : 6);
    vg_text(vg_itoa(t + 1, t8), cx, cy - 22, VG_BIG, t == sel ? TCOL[t] : TEXT, VG_CENTER);
    vg_text(state_name(t), cx, cy + 4, VG_SMALL, c, VG_CENTER);
  }
  /* the page and its four knobs */
  vg_rect(0, 218, 240, 22, PANEL);
  b[0] = 0; cat(b, PAGE_NAME[page], 24);
  if (lt_st.fx_active) { int i = 0; while (i < LT_FX && !((lt_st.fx_active >> i) & 1)) i++; if (i < LT_FX) { b[0] = 0; cat(b, LT_FX_NAME[i], 24); } }
  vg_text(b, 8, 222, VG_SMALL, lt_st.fx_active ? PINK : PAGE_COL[page], VG_LEFT);
  if (lt_st.master_len) { b[0] = 0; cat(b, vg_itoa((int)(lt_st.bpm + 0.5f), t8), 24); cat(b, " BPM", 24); vg_text(b, 232, 222, VG_SMALL, DIM, VG_RIGHT); }
  vibe_link_screen(link_px);
}

static const char *const HELP_LOOP[] = {
  "PADS 1-4", "rec · play · dub a track (hold 1 s: undo)", "SHIFT + PADS 1-4", "mute (hold 1 s: clear)",
  "PADS 5-16", "punch-in effects (double tap: latch)", "KEYS", "the chip voice of the selected track",
  "REC", "rec/play/dub (hold: undo · SHIFT: mute)", "PLAY · STOP", "all loops from the top · stop",
  "SHIFT + STOP twice", "clear every loop", "A · B", "select the track · its sound",
  "ENCODERS 1-4", "track levels (SHIFT: pan)", "DATA", "choose the effect for F5 / DATA push",
  "F5 · DATA PUSH", "punch it (hold) · latch it", "F1 F2 F3 F4", "undo · clear or CAPTURE · rev · speed",
  "SHIFT + F1-F4", "the four tracks, without pads",
  "PEDAL", "tap rec/play/dub · hold undo", "K1-K6 · MENU", "pages · setup (input, export, save)" };
static const char *const HELP_CHOP[] = {
  "F1 CHOP", "cut the selected track at its hits", "F4 EVEN", "cut it into an even grid",
  "PADS 1-16", "play the slices", "F2 KEYS", "C3 up plays the slices too",
  "DATA · DATA PUSH", "choose a slice · play it", "ENCODERS", "sensitivity · slices · tune · length",
  "TAP THE WAVE", "play the slice there", "TIP", "record the slices you play into another track" };
static const char *const HELP_PAGE[] = {
  "ENCODERS 1-4", "the values shown (SHIFT: second row)", "A · B", "the track · its sound (B loads a preset)",
  "KEYS", "play the selected track's voice", "PADS", "1-4 tracks · 5-16 punch-in effects",
  "F1-F6", "as written above them", "RETURN", "back to the loops", "TAP", "a tab opens it · left/right half: sound" };

void vibe_on_draw(uint16_t *fb)
{
  (void)fb;
  char b[48], t[16];
  if (toast_t > 0) toast_t--;
  if (clear_all_arm > 0) clear_all_arm--;
  for (int i = 0; i < 4; i++) hold_check(&hold_pad[i], i, 0);
  hold_check(&hold_pedal, sel, 0);
  hold_check(&hold_rec, rec_t, 0);
  if (ex_h > 0) export_step();

  /* lights */
  for (int i = 0; i < 16; i++) {
    if (page == PG_CHOP) { vibe_led_pad(i, i == lt_st.slice_on ? TEXT : 0xA088FF, i < slice_n ? (i == slice_sel ? 1.0f : 0.35f) : 0.03f); continue; }
    if (i < 4) { int s = lt_st.state[i]; vibe_led_pad(i, s == TS_REC ? RED : s == TS_DUB ? ORANGE : TCOL[i], s == TS_EMPTY ? 0.08f : (pget(PM_MUTE(i)) > 0.5f ? 0.15f : 1.0f)); }
    else vibe_led_pad(i, FXCOL[i - 4], ((lt_st.fx_active >> (i - 4)) & 1) ? 1.0f : 0.18f);
  }
  const char *const *sk = soft();
  for (int k = 0; k < 6; k++) { vibe_label(VB_F1 + k, soft_cap(k)); vibe_label(VB_K1 + k, PAGE_NAME[k]); vibe_led_button(VB_K1 + k, PAGE_COL[k], k == page ? 1.0f : 0.15f); }
  int anyrec = 0, anydub = 0; for (int i = 0; i < 4; i++) { anyrec |= lt_st.state[i] == TS_REC; anydub |= lt_st.state[i] == TS_DUB; }
  vibe_led_button(VB_REC, anyrec ? RED : ORANGE, anyrec || anydub ? 1.0f : 0.1f);
  vibe_led_button(VB_PLAY, GREEN, lt_st.running && lt_st.master_len ? 1.0f : 0.1f);

  draw_link();
  vg_begin(fb);

  if (help) {
    if (page == PG_CHOP) vg_controls("LOOPTRON · CHOP", HELP_CHOP, sizeof HELP_CHOP / sizeof HELP_CHOP[0] / 2);
    else if (page == PG_LOOP || page == PG_FX) vg_controls("LOOPTRON", HELP_LOOP, sizeof HELP_LOOP / sizeof HELP_LOOP[0] / 2);
    else vg_controls(PAGE_NAME[page], HELP_PAGE, sizeof HELP_PAGE / sizeof HELP_PAGE[0] / 2);
    return;
  }

  vg_clear(BG);
  /* header: the name, the selected track and its sound (big), the tempo the loop makes */
  vg_text("LOOP", 12, 7, VG_BIG, CYAN, VG_LEFT);
  vg_text("TRON", 12 + vg_text_width("LOOP", VG_BIG), 7, VG_BIG, TEXT, VG_LEFT);
  if (toast_t > 0) vg_text(toast, 290, 11, VG_MED, YELLOW, VG_CENTER);
  else {
    b[0] = 'T'; b[1] = (char)('1' + sel); b[2] = 0; cat(b, "  ", 48); cat(b, lt_sound_name((int)(pget(PT(sel, TK_SOUND)) + 0.5f)), 48);
    vg_text(b, 290, 7, VG_BIG, TCOL[sel], VG_CENTER);
  }
  if (lt_st.master_len) { vg_text(vg_itoa((int)(lt_st.bpm + 0.5f), t), 440, 7, VG_BIG, lt_st.running ? TEXT : DIM, VG_RIGHT); vg_text("BPM", 468, 13, VG_SMALL, DIM, VG_RIGHT); }
  else vg_text("FREE", 468, 11, VG_MED, DIM, VG_RIGHT);
  /* tabs */
  for (int i = 0; i < PG_COUNT; i++) {
    int w = 460 / PG_COUNT, x = 10 + i * w;
    vg_round(x, 41, w - 4, 26, 5, i == page ? PAGE_COL[i] : PANEL);
    vg_text(PAGE_NAME[i], x + (w - 4) / 2, 46, VG_MED, i == page ? 0x000000 : DIM, VG_CENTER);
  }
  /* content */
  switch (page) {
  case PG_LOOP: draw_lanes(); break;
  case PG_SOUND: draw_sound(); break;
  case PG_ENV: draw_env(); break;
  case PG_ARP: draw_arp(); break;
  case PG_FX: draw_fx(); break;
  case PG_CHOP: draw_chop(); break;
  default: draw_setup(); break;
  }
  /* the four values */
  vf_begin();
  for (int c = 0; c < 4; c++) {
    int p = enc_param(page, shift, c), x = 10 + c * 115;
    vg_round(x + 2, 202, 109, 76, 6, PANEL);
    if (p < 0) { vibe_link_encoder(VE_1 + c, "", ""); continue; }
    value_text(p, b);
    const char *nm = PARAMS[p].name;
    if (nm[0] == 'T' && nm[1] >= '1' && nm[1] <= '4' && nm[2] == ' ') nm += 3;
    float v01 = (pget(p) - PARAMS[p].min) / (PARAMS[p].max - PARAMS[p].min);
    uint32_t col = page == PG_LOOP ? TCOL[c] : PAGE_COL[page];
    vg_text(nm, x + 10, 207, VG_SMALL, DIM, VG_LEFT);
    vg_text(b, x + 10, 226, vg_text_width(b, VG_BIG) > 96 ? VG_MED : VG_BIG, TEXT, VG_LEFT);
    int bip = PARAMS[p].min < 0;
    vg_rect(x + 10, 262, 93, 5, LINE);
    if (bip) { int m = x + 56, e = x + 10 + (int)(93 * vd_clamp(v01, 0, 1)); vg_rect(e < m ? e : m, 262, e < m ? m - e : e - m + 1, 5, col); }
    else vg_rect(x + 10, 262, (int)(93 * vd_clamp(v01, 0, 1)), 5, col);
    vibe_led_ring(VE_1 + c, vd_clamp(v01, 0, 1), bip);
    vibe_link_encoder(VE_1 + c, nm, b);
    vf_encoder(VE_1 + c, x + 2, 202, 109, 76);
  }
  if (shift) vg_text("SHIFT", 470, 190, VG_SMALL, YELLOW, VG_RIGHT);
  vibe_link_page(PAGE_NAME[page]);
  b[0] = 'T'; b[1] = (char)('1' + sel); b[2] = 0; vibe_link_encoder(VE_A, "TRACK", b);
  vibe_link_encoder(VE_B, "SOUND", lt_sound_name((int)(pget(PT(sel, TK_SOUND)) + 0.5f)));
  vibe_link_encoder(VE_DATA, page == PG_CHOP ? "SLICE" : "FX", page == PG_CHOP ? vg_itoa(slice_sel + 1, t) : LT_FX_NAME[fx_pick()]);
  vibe_led_ring(VE_A, sel / 3.0f, 0); vibe_led_ring(VE_B, pget(PT(sel, TK_SOUND)) / (LT_SOUNDS - 1), 0);
  vibe_led_ring(VE_DATA, page == PG_CHOP ? (slice_n > 1 ? (float)slice_sel / (slice_n - 1) : 0) : fx_pick() / (float)(LT_FX - 1), 0);
  /* soft keys */
  for (int k = 0; k < 6; k++) {
    int x = k * 80, on = 0;
    if (page == PG_FX) on = k < 5 ? (int)((lt_st.fx_active >> SOFT_FX_ID[k]) & 1) : (int)((lt_st.fx_active >> fx_pick()) & 1);
    else if (k == 4) on = (int)((lt_st.fx_active >> fx_pick()) & 1);
    else if (page == PG_CHOP && k == 1) on = pget(P_KEYSL) > 0.5f;
    else if (page != PG_SETUP && page != PG_CHOP && k == 2) on = lt_st.rev[sel];
    else if (page != PG_SETUP && page != PG_CHOP && k == 3) on = lt_st.speed[sel] != 1;
    vg_round(x + 3, 285, 74, 31, 5, on ? PAGE_COL[page] : PANEL);
    if ((k == 4 && page != PG_FX) || (k == 5 && page == PG_FX)) {   /* the effect it punches, above its name */
      vg_text(LT_FX_NAME[fx_pick()], x + 40, 286, VG_SMALL, on ? 0x000000 : PINK, VG_CENTER);
      vg_text("PUNCH", x + 40, 300, VG_BOLD, on ? 0x000000 : TEXT, VG_CENTER);
    } else if (k == 1 && soft_cap(1)[0] == 'C' && soft_cap(1)[1] == 'A') {   /* CAPTURE: it lights while it can keep what you played */
      vg_round(x + 3, 285, 74, 31, 5, 0x7A2030);
      vg_text("CAPTURE", x + 40, 293, VG_BOLD, TEXT, VG_CENTER);
    } else vg_text(sk[k], x + 40, 293, VG_BOLD, on ? 0x000000 : TEXT, VG_CENTER);
    vf_key(VB_F1 + k, x + 3, 285, 74, 31);
  }
  vf_end(YELLOW);
}

/* ================================================================ the stage (SDK 23) ============================= */
/* A bigger picture beside the device where a host can show it (the plugin, the web player): the four reels and the
   twelve punch-in effects, big enough to play with fingers or a mouse. Every element is one base control and says
   which: a reel = its pad 1-4 (or SHIFT + F1-F4), a tile = its pad 5-16, the sound name = B. Nothing works only here. */
static int st_ptr[10], st_shift[10];             /* what each pointer holds: 1..4 a reel, 5..16 an effect */
static void st_reel_xy(int t, int *cx, int *cy) { *cx = 120 + t * 240; *cy = 205; }
static int st_hit(int x, int y)
{
  for (int t = 0; t < LT_TRACKS; t++) { int cx, cy; st_reel_xy(t, &cx, &cy); int dx = x - cx, dy = y - cy; if (dx * dx + dy * dy < 112 * 112) return 1 + t; }
  if (y >= 345 && y < 535) { int c = (x - 12) / 156, r = (y - 345) / 95; if (x >= 12 && c >= 0 && c < 6 && r >= 0 && r < 2) return 5 + r * 6 + c; }
  return 0;
}
static void stage_event(const vibe_event *e)
{
  int pt = e->midi[0] < 10 ? e->midi[0] : 9, x = VIBE_STAGE_X(e), y = VIBE_STAGE_Y(e);
  if (e->id == VIBE_STAGE_DOWN) {
    int h = st_hit(x, y), sh = (e->midi[1] & VIBE_STAGE_MOD_SHIFT) || shift;
    st_ptr[pt] = h; st_shift[pt] = sh;
    if (h >= 1 && h <= 4) track_press(h - 1, 1, sh);
    else if (h >= 5) { int i = h - 5; fx_stage |= 1u << i; fx_tap(i, 1); fx_publish(); }
    else if (y < 60 && x > 300 && x < 700) { int s = (int)(pget(PT(sel, TK_SOUND)) + 0.5f); apply_sound(sel, (s + 1) % LT_SOUNDS); }
  } else if (e->id == VIBE_STAGE_UP) {
    int h = st_ptr[pt]; st_ptr[pt] = 0;
    if (h >= 1 && h <= 4) track_press(h - 1, 0, st_shift[pt]);
    else if (h >= 5) { int i = h - 5; fx_stage &= ~(1u << i); fx_tap(i, 0); fx_publish(); }
  }
}
void vibe_on_stage(uint16_t *fbs, int w, int h)
{
  (void)fbs; (void)w; (void)h;
  char b[48], u[12];
  vg_clear(BG);
  vg_text("LOOP", 20, 8, VG_BIG | VG_X2, CYAN, VG_LEFT);
  vg_text("TRON", 20 + vg_text_width("LOOP", VG_BIG | VG_X2), 8, VG_BIG | VG_X2, TEXT, VG_LEFT);
  if (toast_t > 0) vg_text(toast, 520, 16, VG_MED | VG_X2, YELLOW, VG_CENTER);
  else {
    b[0] = 'T'; b[1] = (char)('1' + sel); b[2] = 0; cat(b, "  ", 48); cat(b, lt_sound_name((int)(pget(PT(sel, TK_SOUND)) + 0.5f)), 48);
    vg_text(b, 520, 8, VG_BIG | VG_X2, TCOL[sel], VG_CENTER);
  }
  if (lt_st.master_len) { vg_text(vg_itoa((int)(lt_st.bpm + 0.5f), u), 880, 8, VG_BIG | VG_X2, lt_st.running ? TEXT : DIM, VG_RIGHT); vg_text("BPM", 944, 26, VG_BOLD, DIM, VG_RIGHT); }
  else vg_text("FREE", 944, 16, VG_MED | VG_X2, DIM, VG_RIGHT);
  /* the beats of the first loop, the one playing lit */
  int nb = lt_st.beats, M = lt_st.master_len;
  if (nb > 0 && M > 0 && nb <= 32) {
    int ref = -1; for (int t = 0; t < LT_TRACKS; t++) if (lt_st.len[t] == M && lt_st.state[t] >= TS_PLAY) { ref = t; break; }
    int cur = ref >= 0 ? (int)((float)lt_st.pos[ref] / M * nb) : -1; if (ref >= 0 && lt_st.rev[ref]) cur = nb - 1 - cur;
    int dw = 900 / nb;
    for (int i = 0; i < nb; i++) vg_round(30 + i * dw, 76, dw - 6, 10, 3, i == cur && lt_st.running ? TEXT : (i % 4 == 0 ? LINE : PANEL));
  }
  /* the reels */
  for (int t = 0; t < LT_TRACKS; t++) {
    int cx, cy; st_reel_xy(t, &cx, &cy);
    uint32_t c = state_col(t);
    if (t == sel) vg_round(cx - 115, 96, 230, 236, 14, PANEL2);
    if (lt_st.state[t] == TS_REC && ((lt_st.blocks >> 6) & 1)) vg_circle(cx, cy, 78, 0x40101A);
    else vg_circle(cx, cy, 78, PANEL);
    ring((float)cx, (float)cy, 92, track_frac(t), c, LINE, lt_st.state[t] == TS_EMPTY ? 3 : 14);
    /* the spokes of a turning reel */
    float f = track_frac(t) * 4.0f;
    if (lt_st.state[t] != TS_EMPTY) for (int k = 0; k < 3; k++) { float a = f + k / 3.0f; vg_line(cx + 30 * vd_sin(a), cy - 30 * vd_sin(a + 0.25f), cx + 62 * vd_sin(a), cy - 62 * vd_sin(a + 0.25f), 4, LINE); }
    vg_text(vg_itoa(t + 1, u), cx, cy - 40, VG_HUGE, t == sel ? TCOL[t] : TEXT, VG_CENTER);
    vg_text(state_name(t), cx, cy + 22, VG_BOLD, c, VG_CENTER);
    int m = (int)(lt_st.peak[t] * 180); if (m > 180) m = 180;
    vg_rect(cx + 104, 120, 6, 180, LINE); vg_rect(cx + 104, 300 - m, 6, m, m > 160 ? RED : TCOL[t]);
    vg_text(lt_sound_name((int)(pget(PT(t, TK_SOUND)) + 0.5f)), cx, 304, VG_BOLD, t == sel ? TEXT : DIM, VG_CENTER);
    b[0] = 0; cat(b, "PAD ", 48); cat(b, vg_itoa(t + 1, u), 48); cat(b, " / SHIFT+F", 48); cat(b, vg_itoa(t + 1, u), 48);
    vg_text(b, cx, 322, VG_SMALL, DIM, VG_CENTER);
  }
  /* the punch-in effects */
  uint32_t fm = (uint32_t)lt_st.fx_active;
  for (int i = 0; i < LT_FX; i++) {
    int c = i % 6, r = i / 6, x = 12 + c * 156, y = 345 + r * 95, on = (fm >> i) & 1, lat = (fx_latch >> i) & 1;
    vg_round(x, y, 150, 88, 10, on ? FXCOL[i] : PANEL);
    if (i == fx_pick()) vg_frame(x, y, 150, 88, 3, TEXT);
    b[0] = 0; cat(b, "PAD ", 48); cat(b, vg_itoa(i + 5, u), 48);
    vg_text(b, x + 10, y + 6, VG_SMALL, on ? 0x000000 : DIM, VG_LEFT);
    if (lat) vg_text("LATCH", x + 140, y + 6, VG_SMALL, on ? 0x000000 : YELLOW, VG_RIGHT);
    int font = vg_text_width(LT_FX_NAME[i], VG_BOLD | VG_X2) < 140 ? VG_BOLD | VG_X2 : VG_BIG;
    vg_text(LT_FX_NAME[i], x + 75, y + 36, font, on ? 0x000000 : TEXT, VG_CENTER);
  }
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames) { lt_engine_audio(in, out_l, out_r, frames); }
