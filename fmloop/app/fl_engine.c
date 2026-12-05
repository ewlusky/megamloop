/* FMLOOP's sound engine. Hardware-free C99, single-precision floats only: no double, no libm, no 64-bit maths.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Four parts. DRUMS is a kit of sixteen synthesised drums (pulse, triangle, shift-register noise, as the old
 * consoles made them, and a rounder sine kit). BASS, CHORDS and LEAD share one voice: two oscillators (pulse with
 * a movable width, saw, triangle, the 4-bit triangle, sine, two-operator FM), a filter, an envelope that can step in
 * sixteen levels, glide, a pitch sweep, a vibrato that arrives late, a chip arpeggio. The parts go through their
 * own drive / chorus and two sends (a tempo echo, a reverb), then the punch-in effects, then a soft limit.
 *
 * Everything is worked out in chunks of 32 samples: pitch, envelopes and filters move once a chunk and ramp inside
 * it, so the loops that run every sample stay short. */
#include "fl_engine.h"

void *memset(void *, int, size_t);

#define CH 32                            /* samples a chunk */
#define CHF 32.0f
#define SRF 44100.0f
#define CTL_RATE (SRF / CHF)             /* chunks a second: 1378 */
#define NV 19                            /* synth voices: 3 bass, 10 chords, 6 lead */
#define ND 6                             /* drum voices */

/* ------------------------------------------------------------------ maths --- */
static float sin_tab[1025];
static float note_hz[128];
static uint32_t rng_state = 0x1234567u;

static inline float fl_abs(float x) { return x < 0.0f ? -x : x; }
static inline float fl_clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline uint32_t rng(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state; }

/* sin(2 pi x), x in cycles, any sign up to a few thousand */
static inline float sin01(float x)
{
    float f;
    int32_t i;
    x += 4096.0f;
    x -= (float)(int32_t)x;
    f = x * 1024.0f;
    i = (int32_t)f;
    f -= (float)i;
    return sin_tab[i] + f * (sin_tab[i + 1] - sin_tab[i]);
}

/* e^-x for x >= 0, to about 1e-6: a series for small x, squared up for the rest */
static float exp_neg(float x)
{
    float y;
    int k = 0;
    if (x > 40.0f)
        return 0.0f;
    while (x > 0.05f) {
        x *= 0.5f;
        k++;
    }
    y = 1.0f - x + x * x * 0.5f - x * x * x * (1.0f / 6.0f);
    while (k--)
        y *= y;
    return y;
}
/* the factor a one-pole takes each step to fall to 1/e in t seconds at rate steps a second */
static float coef(float t, float rate)
{
    if (t < 0.0002f)
        return 0.0f;
    return exp_neg(1.0f / (t * rate));
}
/* 2^(x / 12): x in semitones, -128 .. 128 */
static float semi_ratio(float x)
{
    float r = 1.0f, f;
    int32_t n = (int32_t)x;
    if ((float)n > x)
        n--;
    f = x - (float)n;                    /* 0 .. 1 */
    while (n >= 12) { r *= 2.0f; n -= 12; }
    while (n < 0) { r *= 0.5f; n += 12; }
    while (n > 0) { r *= 1.0594630944f; n--; }
    return r * (1.0f + f * (0.057762265f + f * (0.0016682f + f * 0.0000321f)));
}
static float pitch_hz(float p)           /* a MIDI note with a fraction, in Hz */
{
    int32_t n;
    float f;
    p = fl_clamp(p, 0.0f, 126.9f);
    n = (int32_t)p;
    f = p - (float)n;
    return note_hz[n] * (1.0f + f * (0.057762265f + f * (0.0016682f + f * 0.0000321f)));
}
static inline float soft(float x)        /* a soft limit: straight near 0, never past +-1 */
{
    float x2;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline float tan_pi(float x)      /* tan(pi x) for x up to 0.36 (16 kHz), Pade: within 0.3 % */
{
    float y = 3.14159265f * x, y2 = y * y;
    return y * (15.0f - y2) / (15.0f - 6.0f * y2);
}

/* ---------------------------------------------------------------- patches --- */
enum { W_PULSE, W_SAW, W_TRI, W_TRI4, W_SINE, W_FM };
enum { T_PW, T_CUT, T_FM, T_MIX };       /* what TONE moves */
enum { F_OFF, F_LP, F_HP, F_BP };

typedef struct {
    const char *name;
    uint8_t wa, wb;                      /* the two oscillators' waves (W_FM: b modulates a) */
    float pw;                            /* pulse width of a (b: the same) */
    float ratio;                         /* b's frequency over a's */
    float detune;                        /* b's detune, cents */
    float mix;                           /* b's level, a's is 1 */
    float fm, fm_dec;                    /* FM: index in radians, the seconds it takes to die (0: it stays) */
    float pwm_rate, pwm_depth;
    float att, dec, sus, rel;            /* seconds, level, seconds */
    uint8_t steps;                       /* the envelope in sixteen steps, as a console's volume register */
    uint8_t filt;
    float cut, reso, fenv, fdec, ktrack; /* cutoff as a note number, 0..1, semitones of envelope, its seconds, 0..1 */
    float vib_rate, vib, vib_delay;      /* Hz, semitones, seconds before it arrives */
    float glide;                         /* seconds */
    float sweep, sweep_t;                /* a pitch sweep at the start: semitones, seconds */
    uint8_t arp[3];                      /* a chip arpeggio's semitones (all 0: none) */
    float arp_rate;
    float level;
    float k3, k4;                        /* where knobs 3 and 4 start for this sound, 0..1 */
    uint8_t tone;                        /* T_* */
} fl_patch;

#define NOARP {0, 0, 0}, 0
static const fl_patch LEADS[] = {
    /* name       wa        wb       pw     ratio det  mix   fm  fmd   pwm      att     dec    sus   rel   st filt   cut  reso fenv fdec  kt   vibr  vib   vdel  glide sweep     arp            lvl   k3    k4    tone */
    {"HERO",      W_PULSE,  W_PULSE, 0.25f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.30f, 0.75f, 0.06f, 1, F_OFF, 0, 0, 0, 0, 0,   6.5f, 0.45f, 0.16f, 0.0f, 0, 0,    NOARP,         0.221f, 0.35f, 0.22f, T_PW},
    {"SWEEP",     W_PULSE,  W_PULSE, 0.30f, 1, 0,  0,    0, 0,   0.9f, 0.20f, 0.002f, 0.40f, 0.80f, 0.08f, 1, F_OFF, 0, 0, 0, 0, 0, 6.0f, 0.32f, 0.22f, 0.0f, 0, 0,    NOARP,         0.192f, 0.30f, 0.20f, T_PW},
    {"SQUARE",    W_PULSE,  W_PULSE, 0.50f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.25f, 0.70f, 0.05f, 1, F_OFF, 0, 0, 0, 0, 0,   6.5f, 0.36f, 0.18f, 0.0f, 0, 0,    NOARP,         0.195f, 0.30f, 0.15f, T_PW},
    {"BLEND",     W_PULSE,  W_TRI,   0.25f, 1, 0,  0.9f, 0, 0,   0, 0,     0.003f, 0.35f, 0.80f, 0.07f, 1, F_OFF, 0, 0, 0, 0, 0,   6.2f, 0.36f, 0.20f, 0.0f, 0, 0,    NOARP,         0.222f, 0.25f, 0.20f, T_MIX},
    {"TRIANGLE",  W_TRI,    W_PULSE, 0.25f, 2, 0,  0.0f, 0, 0,   0, 0,     0.004f, 0.40f, 0.90f, 0.08f, 0, F_OFF, 0, 0, 0, 0, 0,   6.0f, 0.36f, 0.18f, 0.0f, 0, 0,    NOARP,         0.249f, 0.30f, 0.25f, T_MIX},
    {"FOUR BIT",  W_TRI4,   W_PULSE, 0.12f, 2, 0,  0.0f, 0, 0,   0, 0,     0.001f, 0.20f, 1.00f, 0.03f, 0, F_OFF, 0, 0, 0, 0, 0,   6.5f, 0.32f, 0.20f, 0.0f, 0, 0,    NOARP,         0.244f, 0.25f, 0.12f, T_MIX},
    {"ARPY",      W_PULSE,  W_PULSE, 0.12f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.25f, 0.70f, 0.06f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.0f,  0.25f, 0.0f, 0, 0,    {0, 7, 12}, 22, 0.321f, 0.0f, 0.25f, T_PW},
    {"ECHOES",    W_PULSE,  W_PULSE, 0.50f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.14f, 0.25f, 0.10f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.10f, 0.20f, 0.0f, 0, 0,    NOARP,         0.211f, 0.0f, 0.60f, T_PW},
    {"SAWTOOTH",  W_SAW,    W_SAW,   0.50f, 1, 9,  0.8f, 0, 0,   0, 0,     0.004f, 0.50f, 0.70f, 0.12f, 0, F_LP, 86, 0.25f, 18, 0.35f, 0.5f, 5.5f, 0.20f, 0.28f, 0.04f, 0, 0, NOARP,       0.324f, 0.30f, 0.25f, T_CUT},
    {"BELL",      W_FM,     W_SINE,  0.50f, 3.5f, 0, 0,  2.6f, 0.9f, 0, 0, 0.001f, 1.40f, 0.00f, 0.50f, 0, F_OFF, 0, 0, 0, 0, 0,   5.0f, 0.0f,  0.30f, 0.0f, 0, 0,    NOARP,         0.270f, 0.0f, 0.35f, T_FM},
    {"WHISTLE",   W_SINE,   W_SINE,  0.50f, 2, 0,  0.06f, 0, 0,  0, 0,     0.025f, 0.30f, 0.85f, 0.10f, 0, F_OFF, 0, 0, 0, 0, 0,   6.2f, 0.54f, 0.14f, 0.05f, 0, 0,   NOARP,         0.234f, 0.35f, 0.30f, T_MIX},
    {"ZAPPER",    W_PULSE,  W_PULSE, 0.33f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.20f, 0.65f, 0.05f, 1, F_OFF, 0, 0, 0, 0, 0,   6.5f, 0.30f, 0.20f, 0.0f, 12, 0.035f, NOARP,       0.213f, 0.0f, 0.20f, T_PW},
};
static const fl_patch BASSES[] = {
    {"TRI BASS",  W_TRI4,   W_PULSE, 0.25f, 2, 0,  0.0f, 0, 0,   0, 0,     0.001f, 1.00f, 1.00f, 0.04f, 0, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0.0f, 0, 0,               NOARP,         0.347f, 0.0f, 0.0f, T_MIX},
    {"PULSE BASS",W_PULSE,  W_PULSE, 0.25f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.30f, 0.55f, 0.04f, 1, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0.0f, 0, 0,               NOARP,         0.256f, 0.0f, 0.0f, T_PW},
    {"SUB",       W_SINE,   W_TRI,   0.50f, 2, 0,  0.25f, 0, 0,  0, 0,     0.004f, 0.80f, 0.90f, 0.06f, 0, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0.0f, 0, 0,               NOARP,         0.261f, 0.0f, 0.10f, T_MIX},
    {"SAW BASS",  W_SAW,    W_PULSE, 0.50f, 0.5f, 0, 0.5f, 0, 0, 0, 0,     0.002f, 0.60f, 0.70f, 0.06f, 0, F_LP, 62, 0.30f, 26, 0.20f, 0.3f, 5, 0, 0, 0.0f, 0, 0, NOARP,         0.271f, 0.0f, 0.20f, T_CUT},
    {"ACID",      W_SAW,    W_SAW,   0.50f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.40f, 0.60f, 0.05f, 0, F_LP, 58, 0.78f, 34, 0.14f, 0.3f, 5, 0, 0, 0.06f, 0, 0, NOARP,        0.208f, 0.35f, 0.30f, T_CUT},
    {"FM BASS",   W_FM,     W_SINE,  0.50f, 1, 0,  0,    3.2f, 0.12f, 0, 0, 0.001f, 0.50f, 0.60f, 0.05f, 0, F_OFF, 0, 0, 0, 0, 0,  5, 0, 0, 0.0f, 0, 0,               NOARP,         0.306f, 0.0f, 0.0f, T_FM},
    {"OCTAVE",    W_PULSE,  W_PULSE, 0.50f, 2, 0,  0.5f, 0, 0,   0, 0,     0.001f, 0.35f, 0.65f, 0.04f, 1, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0.0f, 0, 0,               NOARP,         0.252f, 0.0f, 0.0f, T_MIX},
    {"PLUCK",     W_PULSE,  W_SAW,   0.30f, 1, 5,  0.6f, 0, 0,   0, 0,     0.001f, 0.35f, 0.00f, 0.10f, 0, F_LP, 60, 0.35f, 40, 0.10f, 0.4f, 5, 0, 0, 0.0f, 0, 0, NOARP,         0.357f, 0.0f, 0.10f, T_CUT},
};
static const fl_patch CHORDS[] = {
    {"SOFT PAD",  W_SAW,    W_SAW,   0.50f, 1, 12, 1.0f, 0, 0,   0, 0,     0.22f,  1.20f, 0.80f, 0.30f, 0, F_LP, 82, 0.10f, 8, 1.2f, 0.4f, 5, 0, 0, 0, 0, 0,     NOARP,         0.103f, 0.60f, 0.45f, T_CUT},
    {"PULSE PAD", W_PULSE,  W_PULSE, 0.32f, 1, 9,  0.9f, 0, 0,   0.45f, 0.16f, 0.10f, 1.00f, 0.80f, 0.25f, 0, F_LP, 92, 0.10f, 6, 1.0f, 0.4f, 5, 0, 0, 0, 0, 0, NOARP,         0.066f, 0.45f, 0.40f, T_CUT},
    {"E PIANO",   W_FM,     W_SINE,  0.50f, 1, 0,  0,    1.7f, 0.55f, 0, 0, 0.002f, 1.80f, 0.00f, 0.18f, 0, F_OFF, 0, 0, 0, 0, 0,  5, 0, 0, 0, 0, 0,              NOARP,         0.119f, 0.55f, 0.35f, T_FM},
    {"ORGAN",     W_SINE,   W_TRI,   0.50f, 2, 0,  0.5f, 0, 0,   0, 0,     0.006f, 0.30f, 1.00f, 0.07f, 0, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0, 0, 0,              NOARP,         0.096f, 0.75f, 0.30f, T_MIX},
    {"GLASS",     W_FM,     W_SINE,  0.50f, 2, 0,  0,    2.2f, 1.3f, 0, 0, 0.003f, 2.50f, 0.00f, 0.45f, 0, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0, 0, 0,              NOARP,         0.071f, 0.40f, 0.60f, T_FM},
    {"CHIP CHORD",W_PULSE,  W_PULSE, 0.12f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.45f, 0.55f, 0.10f, 1, F_OFF, 0, 0, 0, 0, 0,   5, 0, 0, 0, 0, 0,              NOARP,         0.117f, 0.0f, 0.15f, T_PW},
    {"STRINGS",   W_SAW,    W_SAW,   0.50f, 1, 16, 1.0f, 0, 0,   0, 0,     0.40f,  1.50f, 0.85f, 0.35f, 0, F_LP, 92, 0.05f, 4, 1.5f, 0.5f, 5, 0, 0, 0, 0, 0,     NOARP,         0.082f, 0.80f, 0.50f, T_CUT},
    {"PLUCKS",    W_SAW,    W_PULSE, 0.25f, 1, 7,  0.7f, 0, 0,   0, 0,     0.002f, 0.70f, 0.00f, 0.20f, 0, F_LP, 72, 0.25f, 30, 0.22f, 0.4f, 5, 0, 0, 0, 0, 0,   NOARP,         0.144f, 0.35f, 0.40f, T_CUT},
};
#define NLEAD ((int)(sizeof LEADS / sizeof LEADS[0]))
#define NBASS ((int)(sizeof BASSES / sizeof BASSES[0]))
#define NCHORD ((int)(sizeof CHORDS / sizeof CHORDS[0]))

/* a drum: a tone that falls in pitch, and a burst of shift-register noise */
typedef struct {
    const char *name;
    uint8_t wave;                        /* W_TRI, W_SINE, W_PULSE */
    float f0, f1, ft;                    /* Hz at the start, at the end, the seconds between */
    float tdec, tlev;
    float f2;                            /* a second pulse beside the first, as a ratio (a cowbell's); 0 none */
    float jump_t, jump;                  /* after jump_t seconds the pitch times jump (a coin's two notes); 0 none */
    float nf0, nf1, nft;                 /* the noise's clock in Hz at the start, at the end, the seconds between */
    float ndec, nlev, nhp;               /* its decay, level, and a high-pass in Hz */
    float natt;                          /* its attack in seconds (a shaker's) */
    uint8_t burst;                       /* extra bursts before the tail (a clap's) */
    uint8_t choke;                       /* drums of one group cut each other (the hats) */
} fl_drum;

static const fl_drum KIT_CHIP[FL_NDRUM] = {
    {"KICK", W_TRI, 190, 46, 0.045f, 0.16f, 0.385f, 0, 0, 0, 4000, 4000, 0, 0.008f, 0.096f, 0, 0, 0, 0},
    {"BOOM", W_SINE, 140, 38, 0.070f, 0.38f, 0.402f, 0, 0, 0, 3000, 3000, 0, 0.006f, 0.061f, 0, 0, 0, 0},
    {"SNARE", W_TRI, 240, 170, 0.030f, 0.07f, 0.121f, 0, 0, 0, 9000, 9000, 0, 0.130f, 0.193f, 600, 0, 0, 0},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 5200, 5200, 0, 0.110f, 0.229f, 900, 0, 3, 0},
    {"RIM", W_PULSE, 900, 820, 0.010f, 0.018f, 0.179f, 0, 0, 0, 7000, 7000, 0, 0.012f, 0.077f, 1500, 0, 0, 0},
    {"HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 22050, 22050, 0, 0.028f, 0.532f, 6000, 0, 0, 1},
    {"OPEN HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 22050, 22050, 0, 0.280f, 0.355f, 5500, 0, 0, 1},
    {"SHAKER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 14000, 14000, 0, 0.060f, 0.170f, 4000, 0.008f, 0, 0},
    {"LOW TOM", W_TRI, 130, 88, 0.090f, 0.22f, 0.307f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.034f, 0, 0, 0, 0},
    {"MID TOM", W_TRI, 185, 125, 0.090f, 0.20f, 0.317f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.035f, 0, 0, 0, 0},
    {"HIGH TOM", W_TRI, 250, 170, 0.080f, 0.18f, 0.308f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.034f, 0, 0, 0, 0},
    {"CRASH", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 20000, 20000, 0, 0.900f, 0.216f, 3500, 0, 0, 0},
    {"COWBELL", W_PULSE, 800, 800, 0, 0.14f, 0.145f, 0.675f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"ZAP", W_PULSE, 2400, 120, 0.090f, 0.16f, 0.220f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"COIN", W_PULSE, 988, 988, 0, 0.35f, 0.210f, 0, 0.07f, 1.3348f, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"BLAST", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 9000, 500, 0.50f, 0.600f, 0.272f, 0, 0, 0, 0},
};
static const fl_drum KIT_SYNTH[FL_NDRUM] = {
    {"KICK", W_SINE, 120, 45, 0.050f, 0.50f, 0.410f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.075f, 0, 0, 0, 0},
    {"PUNCH", W_SINE, 200, 55, 0.030f, 0.20f, 0.324f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.074f, 0, 0, 0, 0},
    {"SNARE", W_SINE, 190, 170, 0.020f, 0.10f, 0.138f, 0, 0, 0, 16000, 16000, 0, 0.160f, 0.174f, 1200, 0, 0, 0},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 9000, 9000, 0, 0.160f, 0.233f, 1000, 0, 3, 0},
    {"RIM", W_SINE, 1700, 1600, 0.010f, 0.012f, 0.250f, 0, 0, 0, 9000, 9000, 0, 0.008f, 0.071f, 2000, 0, 0, 0},
    {"HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.035f, 1.544f, 8000, 0, 0, 1},
    {"OPEN HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.320f, 1.536f, 7500, 0, 0, 1},
    {"MARACA", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.040f, 0.492f, 6000, 0.004f, 0, 0},
    {"LOW TOM", W_SINE, 95, 70, 0.090f, 0.30f, 0.322f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"MID TOM", W_SINE, 135, 100, 0.090f, 0.28f, 0.315f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HIGH TOM", W_SINE, 190, 145, 0.080f, 0.25f, 0.307f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"CYMBAL", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 1.100f, 0.347f, 5000, 0, 0, 0},
    {"COWBELL", W_PULSE, 800, 800, 0, 0.20f, 0.148f, 0.675f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"LASER", W_SINE, 3000, 200, 0.110f, 0.18f, 0.217f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"BLIP", W_SINE, 1760, 1760, 0, 0.08f, 0.220f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"RISER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 600, 14000, 0.40f, 0.450f, 0.251f, 0, 0, 0, 0},
};
typedef struct {
    const char *name;
    const fl_drum *d;
    float pitch, len;                    /* the whole kit tuned (semitones) and shortened */
    float crush;                         /* its bus quantised to this many levels a side (0: clean) */
    float k4;
} fl_kit;
static const fl_kit KITS[] = {
    {"CHIP KIT",  KIT_CHIP,  0, 1.0f, 0, 0.10f},
    {"MICRO KIT", KIT_CHIP,  5, 0.6f, 12, 0.0f},
    {"SYNTH KIT", KIT_SYNTH, 0, 1.0f, 0, 0.18f},
    {"DUST KIT",  KIT_SYNTH, -3, 0.8f, 24, 0.25f},
};
#define NKIT ((int)(sizeof KITS / sizeof KITS[0]))

/* ---- the punch-in effects: what each is called and what its three knobs turn ----
 * A value is a place on a list (LENGTH: 1/2 .. 1/64 of a bar) or a plain amount 0..32. The names are what the
 * screen and the screen reader say; the manual's table is printed from this one (test/eng_test.c). */
static const char *const L_LEN[] = {"1/2", "1/4", "1/6", "1/8", "1/12", "1/16", "1/24", "1/32", "1/64"};
static const float B_LEN[] = {2.0f, 1.0f, 0.6666667f, 0.5f, 0.3333333f, 0.25f, 0.1666667f, 0.125f, 0.0625f};   /* beats */
static const char *const L_PIECE[] = {"BAR", "1/2", "1/4", "1/8", "1/16"};
static const float B_PIECE[] = {4.0f, 2.0f, 1.0f, 0.5f, 0.25f};
static const char *const L_SLOW[] = {"3/4", "2/3", "1/2", "1/3", "1/4"};
static const float R_SLOW[] = {0.75f, 0.6666667f, 0.5f, 0.3333333f, 0.25f};
static const char *const L_FAST[] = {"X 1.5", "X 2", "X 3", "X 4"};
static const float R_FAST[] = {1.5f, 2.0f, 3.0f, 4.0f};
static const char *const L_REVSPD[] = {"HALF", "PLAIN", "DOUBLE"};
static const float R_REVSPD[] = {0.5f, 1.0f, 2.0f};
static const char *const L_STEP[] = {"-6", "-5", "-4", "-3", "-2", "-1", "0", "+1", "+2", "+3", "+4", "+5", "+6"};
static const char *const L_STOPT[] = {"1/8", "1/4", "1/2", "BAR", "2 BARS"};
static const float B_STOPT[] = {0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
static const char *const L_SPIN[] = {"OFF", "1/16", "1/8", "1/4", "1/2"};
static const float B_SPIN[] = {0.0f, 0.25f, 0.5f, 1.0f, 2.0f};
static const char *const L_AGAIN[] = {"OFF", "2 BARS", "BAR", "1/2"};
static const float B_AGAIN[] = {0.0f, 8.0f, 4.0f, 2.0f};
static const char *const L_RATE[] = {"1/4", "1/8", "1/12", "1/16", "1/24", "1/32"};
static const uint8_t N_RATE[] = {1, 2, 3, 4, 6, 8};                  /* a beat */
static const char *const L_SLICE[] = {"1/8", "1/16", "1/32"};
static const float B_SLICE[] = {0.5f, 0.25f, 0.125f};
static const char *const L_SEMI[] = {"-12", "-7", "-5", "0", "+5", "+7", "+12"};
static const float S_SEMI[] = {-12.0f, -7.0f, -5.0f, 0.0f, 5.0f, 7.0f, 12.0f};
static const char *const L_HARM[] = {"-12", "-7", "-5", "0", "+3", "+4", "+5", "+7", "+12"};
static const float S_HARM[] = {-12.0f, -7.0f, -5.0f, 0.0f, 3.0f, 4.0f, 5.0f, 7.0f, 12.0f};
static const char *const L_SWEEPT[] = {"AT ONCE", "1/4", "1/2", "BAR", "2 BARS", "4 BARS"};
static const float B_SWEEPT[] = {0.0f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f};
static const char *const L_LFO[] = {"4 BARS", "2 BARS", "BAR", "1/2", "1/4", "1/8", "1/16"};
static const float B_LFO[] = {16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f};
static const char *const L_PAT[] = {"ALL", "OFFBEAT", "3 3 2", "GALLOP", "SKIP", "SPARSE"};
static const uint8_t PAT[] = {0xFF, 0xAA, 0x49, 0xDD, 0xBB, 0x51};   /* eight steps, the first in bit 0 */
static const char *const L_PUMP[] = {"1/2", "1/4", "1/8"};
static const char *const L_ECHOT[] = {"1/16", "1/12", "1/8", "3/16", "1/4", "3/8"};
static const float B_ECHOT[] = {0.25f, 0.3333333f, 0.5f, 0.75f, 1.0f, 1.5f};
static const char *const L_BUILD[] = {"1 BAR", "2 BARS", "4 BARS", "8 BARS"};
static const float B_BUILD[] = {4.0f, 8.0f, 16.0f, 32.0f};
static const char *const L_SOLO[] = {"DRUMS", "BASS", "CHORDS", "LEAD", "DRUM+BASS", "CHRD+LEAD"};
static const uint8_t M_SOLO[] = {1, 2, 4, 8, 3, 12};

static const fl_fxdef FXDEF[FL_NFXT] = {
    {"REPEAT",    {{"LENGTH", 9, 3, L_LEN},     {"FADE", 33, 0, 0},            {"PITCH", 13, 6, L_STEP}}},
    {"BOUNCE",    {{"LENGTH", 9, 1, L_LEN},     {"SHRINK", 33, 12, 0},         {"RISE", 33, 0, 0}}},
    {"HALF",      {{"SPEED", 5, 2, L_SLOW},     {"PIECE", 5, 2, L_PIECE},      {"DARK", 33, 0, 0}}},
    {"DOUBLE",    {{"SPEED", 4, 1, L_FAST},     {"PIECE", 5, 2, L_PIECE},      {"MIX", 33, 32, 0}}},
    {"REVERSE",   {{"PIECE", 5, 2, L_PIECE},    {"SPEED", 3, 1, L_REVSPD},     {"MIX", 33, 32, 0}}},
    {"TAPE STOP", {{"TIME", 5, 2, L_STOPT},     {"SPIN UP", 5, 0, L_SPIN},     {"AGAIN", 4, 0, L_AGAIN}}},
    {"SCRATCH",   {{"RATE", 6, 1, L_RATE},      {"DEPTH", 33, 16, 0},          {"CUT", 33, 0, 0}}},
    {"SHUFFLE",   {{"SLICE", 3, 1, L_SLICE},    {"JUMPS", 33, 20, 0},          {"BACKWARD", 33, 8, 0}}},
    {"FREEZE",    {{"SIZE", 33, 12, 0},         {"SPRAY", 33, 8, 0},           {"PITCH", 7, 3, L_SEMI}}},
    {"LOW PASS",  {{"CUTOFF", 33, 6, 0},        {"RESONANCE", 33, 10, 0},      {"SWEEP", 6, 1, L_SWEEPT}}},
    {"HIGH PASS", {{"CUTOFF", 33, 26, 0},       {"RESONANCE", 33, 10, 0},      {"SWEEP", 6, 1, L_SWEEPT}}},
    {"SWEEP",     {{"RATE", 7, 2, L_LFO},       {"RANGE", 33, 24, 0},          {"RESONANCE", 33, 16, 0}}},
    {"CRUSH",     {{"GRIT", 33, 8, 0},          {"RATE", 33, 5, 0},            {"MIX", 33, 32, 0}}},
    {"DRIVE",     {{"GAIN", 33, 16, 0},         {"TONE", 33, 20, 0},           {"BIAS", 33, 0, 0}}},
    {"GATE",      {{"RATE", 6, 3, L_RATE},      {"WIDTH", 33, 16, 0},          {"PATTERN", 6, 0, L_PAT}}},
    {"PUMP",      {{"DEPTH", 33, 32, 0},        {"RATE", 3, 1, L_PUMP},        {"SHAPE", 33, 24, 0}}},
    {"ECHO",      {{"TIME", 6, 3, L_ECHOT},     {"FEEDBACK", 33, 16, 0},       {"TONE", 33, 10, 0}}},
    {"WASH",      {{"SIZE", 33, 20, 0},         {"AMOUNT", 33, 20, 0},         {"TONE", 33, 14, 0}}},
    {"ROBOT",     {{"PITCH", 33, 24, 0},        {"DEPTH", 33, 27, 0},          {"SHAPE", 33, 0, 0}}},
    {"WOBBLE",    {{"RATE", 33, 19, 0},         {"DEPTH", 33, 16, 0},          {"MIX", 33, 32, 0}}},
    {"FLANGE",    {{"RATE", 33, 8, 0},          {"DEPTH", 33, 24, 0},          {"FEEDBACK", 33, 22, 0}}},
    {"BUILD",     {{"LENGTH", 4, 1, L_BUILD},   {"NOISE", 33, 16, 0},          {"CUT", 33, 20, 0}}},
    {"SOLO",      {{"PART", 6, 0, L_SOLO},      {"REST", 33, 0, 0},            {"FADE", 33, 2, 0}}},
    {"HARMONY",   {{"INTERVAL", 9, 7, L_HARM},  {"MIX", 33, 16, 0},            {"DETUNE", 33, 4, 0}}},
};

/* ----------------------------------------------------------------- state --- */
typedef struct {
    uint8_t on;                          /* 0 free, 1 held, 2 let go */
    uint8_t part, note, src;
    uint8_t stage;                       /* 0 attack, 1 decay to the sustain, 2 release */
    uint8_t fast;                        /* a quick fade: cut by another note */
    const fl_patch *p;
    float vel;
    float pitch, target;
    float pha, phb, lfo, vibph, vibg, tg; /* tg: the tremolo's gain at the end of the last chunk */
    float env, eout;
    float fenv, fmenv, sweep;
    float ic1, ic2;
    uint32_t age;                        /* chunks since the note began */
    uint32_t vib0;                       /* the chunk the late vibrato counts from: a slide restarts it */
    int32_t gate;
    uint32_t serial;
} fl_voice;

typedef struct {
    uint8_t on, drum, choke;
    uint8_t burst;
    const fl_drum *d;
    float vel;
    float ph, ph2, fe, te, ne, nfe, natt;
    float nph, hp;
    uint32_t lfsr;
    uint32_t age;
    uint32_t serial;
} fl_dvoice;

typedef struct {
    int patch;
    const fl_patch *p;
    float knob[FL_NKNOB];
    float level, lvl_now, mute;
    /* worked out from the knobs */
    float tone, len, vib, trem, glide, drive, tune;
    float send_echo, send_verb, chorus;
    float last[FL_NSRC];
    uint32_t last_at[FL_NSRC];           /* the chunk each player's last note began, or let go */
    int8_t mono[FL_NSRC];
    float peak;
    uint8_t first, cap;
    uint8_t dirty;
} fl_part;

static fl_voice V[NV];
static uint32_t now_chunk;               /* chunks since the start: how long ago a note began or ended */
static fl_dvoice DV[ND];
static fl_part P[FL_NPART];
static uint32_t serial;
static float tempo_bpm = 120.0f;
static float beat_pos, beat_inc;         /* the clock, in beats, and its step a sample */
static float bus[FL_NPART][CH];
static float drum_lp, drum_lpc;
static float out_l[CH], out_r[CH];      /* the chunk being given out, and how much of it is left */
static uint32_t out_have, out_at;
static float dc_l, dc_r;

/* the echo: a mono line of 16-bit samples, read at 3/16 of a bar, fed back through a low-pass */
#define ECHO_N 32768u
static int16_t echo_buf[ECHO_N];
static uint32_t echo_w;
static float echo_len, echo_len_to, echo_lp, echo_throw;
/* the reverb: two all-pass diffusers into four delay lines that feed each other */
#define RV0 1117u
#define RV1 1423u
#define RV2 1777u
#define RV3 2063u
#define AP0 347u
#define AP1 113u
static float rv0[RV0], rv1[RV1], rv2[RV2], rv3[RV3], ap0[AP0], ap1[AP1];
static uint32_t rvi0, rvi1, rvi2, rvi3, api0, api1;
static float rvd0, rvd1, rvd2, rvd3;
/* the chords' chorus */
#define CHO_N 2048u
static float cho_buf[CHO_N];
static uint32_t cho_w;
static float cho_ph;
/* the click */
static float click_ph, click_inc, click_env, click_lvl = 0.5f;
/* the punch-in effects */
#define TAPE_N 32768u
static int16_t tape[TAPE_N];             /* the music, before any of them: three quarters of a second */
#define LINE_N 4096u
static int16_t line[LINE_N];             /* what has just sounded, after the tape's effects: for those that bend it */
#define FLG_N 1024u
static float flg_buf[FLG_N];             /* FLANGE's own line: it feeds itself */
static int beat_no;                      /* the beat of the bar, 0..3 */
static struct {
    uint32_t mask;
    uint8_t par[FL_NFXT][FL_NFXP];
    /* the tape, and whichever effect runs on it */
    uint32_t w;                          /* where the tape is written next */
    int mode;                            /* that effect, or -1 */
    uint8_t frozen;                      /* TAPE STOP has fallen as far behind as the tape is long: it stands still */
    uint8_t tailing;                     /* TAPE STOP let go: the tape runs up to speed */
    uint8_t out;                         /* let go: the effect plays on while the music comes back over it */
    uint8_t lp_prime;                    /* LOW PASS has just come on */
    float mix;                           /* how much of the tape is heard in place of the music */
    float seg, seg_len, anchor, speed, gain;     /* the piece being played: samples in, its length, where it starts */
    float n0;                            /* BOUNCE: the first piece's length */
    int32_t pass;                        /* REPEAT has faded out: samples of music let by before a new piece is taken */
    float dark;                          /* HALF's dulling */
    float st_t, st_inv, st_pos, st_dist; /* TAPE STOP: samples since it began, 1 / the time it takes, where it reads,
                                            how far that is behind the music */
    float tail, tail_inv;
    float sc_ph, sc_g, sc_d;             /* SCRATCH: the hand's place in its to and fro, the cut, how far it goes */
    float g_ph[2], g_at[2], g_len[2], g_rat[2];  /* FREEZE: two grains, half a grain apart */
    /* the short line's */
    uint32_t lw;
    float wob, wob_ph;
    float harm, h_ph;
    uint32_t flw;
    float flg, flg_ph;
    /* the filters */
    float lp, lp_from, lp_to, lp_ramp;   /* cutoffs as note numbers; a sweep runs from where it was to its CUTOFF */
    float hp, hp_from, hp_to, hp_ramp;
    float lic1[2], lic2[2], hic1[2], hic2[2];
    float swp, sw_ph, sic1[2], sic2[2];
    float bd, bic1[2], bic2[2], nic1, nic2;      /* BUILD: how far it has risen, its two filters */
    /* the rest */
    float hold[2], crush;
    int hold_n;
    float drv, dlp[2];
    float gate, pump, rob, rob_ph;
    /* those that work earlier in the chain */
    float echo_fb, echo_c, echo_beats;   /* the echo's feedback and tone now; the time ECHO last gave it */
    int32_t echo_keep;                   /* chunks that time is kept after ECHO is let go (its tail rings in it) */
    float wash, rv_fb, rv_damp;
    float solo[FL_NPART];
} fx;

/* ------------------------------------------------------------------ setup --- */
static const fl_patch *patch_of(int part, int idx)
{
    switch (part) {
    case FL_BASS: return &BASSES[idx];
    case FL_CHORDS: return &CHORDS[idx];
    default: return &LEADS[idx];
    }
}
int fl_eng_npatch(int part)
{
    switch (part) {
    case FL_DRUMS: return NKIT;
    case FL_BASS: return NBASS;
    case FL_CHORDS: return NCHORD;
    default: return NLEAD;
    }
}
const char *fl_eng_patch_name(int part, int idx)
{
    if (idx < 0 || idx >= fl_eng_npatch(part))
        return "";
    return part == FL_DRUMS ? KITS[idx].name : patch_of(part, idx)->name;
}
const char *fl_eng_drum_name(int drum) { return KITS[P[FL_DRUMS].patch].d[drum & 15].name; }
const fl_fxdef *fl_eng_fx_def(int type) { return &FXDEF[type < 0 || type >= FL_NFXT ? 0 : type]; }
const char *fl_eng_fx_name(int type) { return fl_eng_fx_def(type)->name; }
const char *fl_eng_fx_val(int type, int k, int v, char *buf)
{
    const fl_fxpar *pd = &fl_eng_fx_def(type)->p[k < 0 || k >= FL_NFXP ? 0 : k];
    v = v < 0 ? 0 : v >= pd->n ? pd->n - 1 : v;
    if (pd->list)
        return pd->list[v];
    buf[0] = (char)(v >= 10 ? '0' + v / 10 : '0' + v);
    buf[1] = (char)(v >= 10 ? '0' + v % 10 : 0);
    buf[2] = 0;
    return buf;
}
void fl_eng_fx_par(int type, int k, int v)
{
    if (type < 0 || type >= FL_NFXT || k < 0 || k >= FL_NFXP)
        return;
    fx.par[type][k] = (uint8_t)(v < 0 ? 0 : v >= FXDEF[type].p[k].n ? FXDEF[type].p[k].n - 1 : v);
}
int fl_eng_fx_par_now(int type, int k)
{
    return type < 0 || type >= FL_NFXT || k < 0 || k >= FL_NFXP ? 0 : fx.par[type][k];
}
int fl_eng_patch_now(int part) { return P[part].patch; }
float fl_eng_knob_now(int part, int k) { return P[part].knob[k]; }
uint32_t fl_eng_fx_mask(void) { return fx.mask; }
float fl_eng_peak(int part) { return P[part].peak; }

/* a part's knobs into what the voices read */
static void part_apply(fl_part *pp, int part)
{
    const float *k = pp->knob;
    pp->tone = k[0];
    switch (part) {
    case FL_DRUMS:
        pp->len = KITS[pp->patch].len * semi_ratio((k[1] - 0.5f) * 36.0f);    /* an eighth to eight times */
        pp->tune = KITS[pp->patch].pitch + (k[2] - 0.5f) * 24.0f;
        pp->send_verb = k[3] * 0.6f;
        pp->send_echo = 0.0f;
        drum_lpc = 1.0f - exp_neg(6.2832f * fl_clamp(1800.0f * semi_ratio(k[0] * 84.0f), 1800.0f, 40000.0f) / SRF);
        if (drum_lpc > 1.0f)
            drum_lpc = 1.0f;
        break;
    case FL_BASS:
        pp->len = semi_ratio((k[1] - 0.5f) * 48.0f);
        pp->glide = k[2] * k[2] * 0.35f;
        pp->drive = k[3];
        pp->send_verb = 0.0f;
        pp->send_echo = 0.0f;
        break;
    case FL_CHORDS:
        pp->len = semi_ratio((k[1] - 0.5f) * 48.0f);
        pp->chorus = k[2];
        pp->send_verb = k[3] * 0.8f;
        pp->send_echo = 0.0f;
        pp->glide = 0.0f;
        break;
    default:
        pp->len = 1.0f;
        pp->vib = k[1] * 0.9f;                                /* semitones: 0.45 halfway, as a Mega Man lead */
        pp->trem = k[1] > 0.5f ? (k[1] - 0.5f) * 1.2f : 0.0f; /* past halfway the level wobbles too, up to 60 % */
        pp->glide = k[2] * k[2] * 0.4f;
        pp->send_echo = k[3] * 0.75f;
        pp->send_verb = 0.06f + k[3] * 0.1f;
        break;
    }
}
static float knob_default(int part, int idx, int k)
{
    const fl_patch *p;
    if (part == FL_DRUMS)
        return k == 3 ? KITS[idx].k4 : 0.5f;
    p = patch_of(part, idx);
    switch (k) {
    case 0:
        if (p->tone == T_PW)
            return fl_clamp((p->pw - 0.06f) / 0.44f, 0.0f, 1.0f);
        if (p->tone == T_MIX)
            return fl_clamp(p->mix, 0.0f, 1.0f);
        return 0.5f;
    case 1:
        return part == FL_LEAD ? fl_clamp(p->vib / 0.9f, 0.0f, 1.0f) : 0.5f;
    case 2:
        return p->k3;
    default:
        return p->k4;
    }
}
void fl_eng_patch(int part, int idx)
{
    fl_part *pp = &P[part];
    int k, n = fl_eng_npatch(part);
    idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
    pp->patch = idx;
    pp->p = part == FL_DRUMS ? 0 : patch_of(part, idx);
    for (k = 0; k < FL_NKNOB; k++)
        pp->knob[k] = knob_default(part, idx, k);
    part_apply(pp, part);
}
void fl_eng_knob(int part, int k, float v)
{
    P[part].knob[k] = fl_clamp(v, 0.0f, 1.0f);
    part_apply(&P[part], part);
}
void fl_eng_level(int part, float v) { P[part].level = fl_clamp(v, 0.0f, 1.0f); }
void fl_eng_mute(int part, int on) { P[part].mute = on ? 0.0f : 1.0f; }
void fl_eng_tempo(float bpm)
{
    tempo_bpm = fl_clamp(bpm, 30.0f, 300.0f);
    beat_inc = tempo_bpm / (60.0f * SRF);
}
void fl_eng_sync(float beat)
{
    int32_t b = (int32_t)beat;
    if ((float)b > beat)
        b--;
    beat_pos = beat - (float)b;
    beat_no = (int)(b & 3);
}
void fl_eng_click_level(float v) { click_lvl = fl_clamp(v, 0.0f, 1.0f); }

void fl_eng_init(void)
{
    int i;
    /* a sine table from the odd series on a quarter wave (no libm) */
    for (i = 0; i <= 256; i++) {
        float x = (float)i * (1.5707963f / 256.0f), x2 = x * x;
        float s = x * (1.0f - x2 * (1.0f / 6.0f) * (1.0f - x2 * (1.0f / 20.0f) * (1.0f - x2 * (1.0f / 42.0f) *
                  (1.0f - x2 * (1.0f / 72.0f)))));
        sin_tab[i] = s;
        sin_tab[512 - i] = s;
        sin_tab[512 + i] = -s;
        sin_tab[1024 - i] = -s;
    }
    for (i = 0; i < 128; i++) {          /* each note from the A below it (those are exact), so no error adds up */
        int oct = (i + 3) / 12, d = i + 3 - 12 * oct;      /* A0 is note 21: oct 2, d 0 */
        float hz = 6.875f;                                 /* the A of oct 0 (note -3) */
        while (oct--) hz *= 2.0f;
        while (d--) hz *= 1.0594630944f;
        note_hz[i] = hz;
    }
    memset(V, 0, sizeof V);
    memset(DV, 0, sizeof DV);
    memset(P, 0, sizeof P);
    memset(&fx, 0, sizeof fx);
    memset(echo_buf, 0, sizeof echo_buf);
    memset(tape, 0, sizeof tape);
    memset(rv0, 0, sizeof rv0); memset(rv1, 0, sizeof rv1); memset(rv2, 0, sizeof rv2); memset(rv3, 0, sizeof rv3);
    memset(ap0, 0, sizeof ap0); memset(ap1, 0, sizeof ap1);
    memset(cho_buf, 0, sizeof cho_buf);
    rvd0 = rvd1 = rvd2 = rvd3 = 0.0f;
    echo_lp = echo_throw = 0.0f;
    drum_lp = 0.0f;
    out_have = out_at = 0;
    dc_l = dc_r = 0.0f;
    echo_w = cho_w = 0;
    cho_ph = 0.0f;
    rvi0 = rvi1 = rvi2 = rvi3 = api0 = api1 = 0;
    rng_state = 0x1234567u;
    memset(line, 0, sizeof line);
    memset(flg_buf, 0, sizeof flg_buf);
    fx.mode = -1;
    fx.lp = 135.0f;
    fx.hp = 0.0f;
    fx.gate = fx.pump = 1.0f;
    fx.echo_fb = 0.45f;
    fx.echo_c = 0.35f;
    fx.echo_beats = 0.75f;
    fx.rv_fb = 0.86f;
    fx.rv_damp = 0.45f;
    beat_no = 0;
    for (i = 0; i < FL_NFXT; i++) {
        int k;
        for (k = 0; k < FL_NFXP; k++)
            fx.par[i][k] = FXDEF[i].p[k].def;
    }
    for (i = 0; i < FL_NPART; i++)
        fx.solo[i] = 1.0f;
    P[FL_DRUMS].first = 0; P[FL_DRUMS].cap = 0;
    P[FL_BASS].first = 0; P[FL_BASS].cap = 3;
    P[FL_CHORDS].first = 3; P[FL_CHORDS].cap = 10;
    P[FL_LEAD].first = 13; P[FL_LEAD].cap = 6;
    for (i = 0; i < FL_NPART; i++) {
        int s;
        P[i].level = 0.7f;
        P[i].lvl_now = 0.7f;
        P[i].mute = 1.0f;
        for (s = 0; s < FL_NSRC; s++) {
            P[i].mono[s] = -1;
            P[i].last[s] = -1.0f;
        }
        fl_eng_patch(i, 0);
    }
    fl_eng_tempo(120.0f);
    echo_len = echo_len_to;
    click_env = 0.0f;
    serial = 0;
}

/* ------------------------------------------------------------------ notes --- */
static void voice_release(fl_voice *v, int fast)
{
    if (v->on == 1 && v->part < FL_NPART)
        P[v->part].last_at[v->src] = now_chunk;   /* a slide waits from the end of the last note, not its start */
    if (v->on) {
        v->on = 2;
        v->stage = 2;
        v->gate = 0;
        if (fast)
            v->fast = 1;
    }
}
#ifdef FL_DEBUG
void (*fl_eng_heard)(int what, int a, int b);    /* a test's ear: 0 a note (part, note), 1 a drum, 2 a click (accented) */
#define HEARD(w, a, b) do { if (fl_eng_heard) fl_eng_heard(w, a, b); } while (0)
#else
#define HEARD(w, a, b) do { } while (0)
#endif
void fl_eng_note_on(int part, int note, float vel, int src, int gate)
{
    fl_part *pp = &P[part];
    fl_voice *v = 0;
    const fl_patch *p = pp->p;
    float from = (float)note;
    int i, best = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    HEARD(0, part, note);
    if (part == FL_DRUMS || !p)
        return;
    src &= FL_NSRC - 1;
    note = note < 0 ? 0 : note > 120 ? 120 : note;
    if (pp->glide > 0.001f) {
        int vi = pp->mono[src];
        if (vi >= 0 && V[vi].on == 1 && V[vi].part == part && V[vi].src == src) {   /* legato: the same voice slides on */
            V[vi].target = (float)note;
            V[vi].note = (uint8_t)note;
            V[vi].gate = gate;
            V[vi].vib0 = V[vi].age;      /* and its late vibrato waits again, as on a new note */
            V[vi].vibg = 0.0f;
            pp->last[src] = (float)note;
            pp->last_at[src] = now_chunk;
            return;
        }
        if (pp->last[src] >= 0.0f && now_chunk - pp->last_at[src] < (uint32_t)(1.5f * CTL_RATE))
            from = pp->last[src];        /* a note after a long rest starts clean */
    }
    if (part == FL_BASS)                 /* one bass note at a time from each player */
        for (i = pp->first; i < pp->first + pp->cap; i++)
            if (V[i].on && V[i].src == src)
                voice_release(&V[i], 1);
    for (i = pp->first; i < pp->first + pp->cap; i++)      /* the same note again from the same player: that voice */
        if (V[i].on == 1 && V[i].note == note && V[i].src == src)
            voice_release(&V[i], 1);
    for (i = pp->first; i < pp->first + pp->cap; i++) {
        if (!V[i].on) {
            best = i;
            break;
        }
        if (V[i].on == 2 && V[i].serial < oldest) {
            oldest = V[i].serial;
            best = i;
        }
    }
    if (best < 0) {
        oldest = 0xFFFFFFFFu;
        for (i = pp->first; i < pp->first + pp->cap; i++)
            if (V[i].serial < oldest) {
                oldest = V[i].serial;
                best = i;
            }
    }
    v = &V[best];
    {
        float keep = v->on ? v->eout : 0.0f;       /* a stolen voice starts from where it was: no click */
        memset(v, 0, sizeof *v);
        v->eout = keep;
        v->env = keep;
    }
    v->on = 1;
    v->part = (uint8_t)part;
    v->note = (uint8_t)note;
    v->src = (uint8_t)src;
    v->p = p;
    v->vel = fl_clamp(vel, 0.05f, 1.0f);
    v->pitch = from;
    v->target = (float)note;
    v->fenv = 1.0f;
    v->fmenv = 1.0f;
    v->sweep = p->sweep;
    v->gate = gate;
    v->serial = ++serial;
    v->pha = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f) * (p->wa == W_SAW ? 1.0f : 0.0f);
    v->phb = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f) * (p->wb == W_SAW ? 1.0f : 0.0f);
    v->lfo = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f);
    v->tg = 1.0f;
    pp->mono[src] = (int8_t)best;
    pp->last[src] = (float)note;
    pp->last_at[src] = now_chunk;
}
void fl_eng_note_off(int part, int note, int src)
{
    fl_part *pp = &P[part];
    int i;
    note = note < 0 ? 0 : note > 120 ? 120 : note;  /* as fl_eng_note_on clamps it, or a note above 120 never stops */
    src &= FL_NSRC - 1;
    for (i = pp->first; i < pp->first + pp->cap; i++)
        if (V[i].on == 1 && V[i].note == note && V[i].src == src && V[i].part == part)
            voice_release(&V[i], 0);
}
void fl_eng_all_off(int part)
{
    int i;
    for (i = 0; i < NV; i++)
        if (V[i].on && (part < 0 || V[i].part == part))
            voice_release(&V[i], 1);
    if (part < 0 || part == FL_DRUMS)
        for (i = 0; i < ND; i++)
            if (DV[i].on)
                DV[i].on = 2;            /* a quick fade */
}
void fl_eng_release(int part, int src)   /* what one player holds, let go as a key let go would be */
{
    int i;
    src &= FL_NSRC - 1;
    for (i = 0; i < NV; i++)
        if (V[i].on == 1 && V[i].src == src && (part < 0 || V[i].part == part))
            voice_release(&V[i], 0);
}
void fl_eng_drum(int drum, float vel)
{
    const fl_drum *d;
    fl_dvoice *v = 0;
    int i, best = 0;
    uint32_t oldest = 0xFFFFFFFFu;
    HEARD(1, drum, 0);
    drum &= 15;
    d = &KITS[P[FL_DRUMS].patch].d[drum];
    for (i = 0; i < ND; i++) {
        if (DV[i].on && d->choke && DV[i].choke == d->choke)
            DV[i].on = 2;
        if (DV[i].on && DV[i].drum == drum)
            v = &DV[i];
    }
    if (!v) {
        for (i = 0; i < ND; i++) {
            if (!DV[i].on) {
                best = i;
                oldest = 0;
                break;
            }
            if (DV[i].serial < oldest) {
                oldest = DV[i].serial;
                best = i;
            }
        }
        v = &DV[best];
    }
    {
        float ph = v->on ? v->ph : 0.0f;
        uint32_t l = v->lfsr ? v->lfsr : 0x4001u;
        memset(v, 0, sizeof *v);
        v->ph = ph;
        v->lfsr = l;
    }
    v->on = 1;
    v->drum = (uint8_t)drum;
    v->choke = d->choke;
    v->d = d;
    v->vel = fl_clamp(vel, 0.05f, 1.0f);
    v->fe = 1.0f;
    v->nfe = 1.0f;
    v->te = d->tlev > 0.0f ? 1.0f : 0.0f;
    v->ne = d->nlev > 0.0f ? 1.0f : 0.0f;
    v->natt = d->natt > 0.0f ? 0.0f : 1.0f;
    v->burst = d->burst;
    v->serial = ++serial;
}
void fl_eng_click(int accent)
{
    HEARD(2, accent, 0);
    click_inc = (accent ? 1976.0f : 1319.0f) / SRF;
    click_env = accent ? 1.0f : 0.7f;
    click_ph = 0.0f;
}
static void tape_begin(int f)
{
    fx.mode = f;
    fx.out = fx.tailing = fx.frozen = 0;
    fx.pass = 0;
    fx.seg = fx.seg_len = 0.0f;          /* (no piece yet: the effect takes its first when it next runs) */
    fx.speed = fx.gain = 1.0f;
}
void fl_eng_fx(int f, int on)
{
    uint32_t bit;
    int k;
    if (f < 0 || f >= FL_NFXT)
        return;
    bit = 1u << f;
    if (on) {
        if (fx.mask & bit)
            return;
        fx.mask |= bit;
        if (f < FL_FX_NTAPE) {           /* a tape effect: the newest one runs */
            tape_begin(f);
            return;
        }
        switch (f) {
        case FL_FX_LOWPASS:              /* a sweep starts from where the filter is: wide open, or on its way back */
            if (fx.lp > 124.0f) {
                fx.lp = 124.0f;
                fx.lp_prime = 1;
            }
            fx.lp_from = fx.lp;
            fx.lp_to = 36.0f + (float)fx.par[f][0] * 2.5f;
            fx.lp_ramp = 0.0f;
            break;
        case FL_FX_HIPASS:
            if (fx.hp < 8.0f) {
                fx.hp = 8.0f;
                fx.hic1[0] = fx.hic1[1] = fx.hic2[0] = fx.hic2[1] = 0.0f;
            }
            fx.hp_from = fx.hp;
            fx.hp_to = 30.0f + (float)fx.par[f][0] * 2.6f;
            fx.hp_ramp = 0.0f;
            break;
        case FL_FX_SWEEP:                /* from the bottom, upwards */
            if (fx.swp < 0.001f) {
                fx.sw_ph = 0.0f;
                fx.sic1[0] = fx.sic1[1] = fx.sic2[0] = fx.sic2[1] = 0.0f;
            }
            break;
        case FL_FX_FLANGE:
            if (fx.flg < 0.001f) {
                memset(flg_buf, 0, sizeof flg_buf);
                fx.flg_ph = 0.0f;
            }
            break;
        case FL_FX_BUILD:
            if (fx.bd < 0.001f) {
                fx.bd = 0.0f;
                fx.bic1[0] = fx.bic1[1] = fx.bic2[0] = fx.bic2[1] = fx.nic1 = fx.nic2 = 0.0f;
            }
            break;
        case FL_FX_ECHO:
            fx.echo_keep = 0;
            break;
        default:
            break;
        }
    } else {
        if (!(fx.mask & bit))
            return;
        fx.mask &= ~bit;
        if (f == FL_FX_ECHO)
            fx.echo_keep = (int32_t)(3.0f * CTL_RATE);
        if (fx.mode != f || fx.out || fx.tailing)
            return;
        for (k = FL_FX_NTAPE - 1; k >= 0; k--)   /* another tape effect still held takes over */
            if (fx.mask >> k & 1u) {
                tape_begin(k);
                return;
            }
        if (f == FL_FX_STOP && fx.par[f][1]) {   /* SPIN UP: the tape starts again from where the music is */
            float T = 60.0f * SRF / tempo_bpm * B_SPIN[fx.par[f][1]];
            if (T > 60000.0f)
                T = 60000.0f;
            fx.tailing = 1;
            fx.tail = T;
            fx.tail_inv = 1.0f / T;
            fx.st_pos = (float)((fx.w - 1u) & (TAPE_N - 1u));
        } else
            fx.out = 1;
    }
}
#ifdef FL_DEBUG
#include <stdio.h>
void fl_eng_dump(void)
{
    int i;
    for (i = 0; i < NV; i++)
        if (V[i].on)
            printf("  voice %d: on %d part %d note %d src %d stage %d env %.5f gate %d age %u %s\n", i, V[i].on, V[i].part,
                   V[i].note, V[i].src, V[i].stage, (double)V[i].env, (int)V[i].gate, (unsigned)V[i].age, V[i].p->name);
    for (i = 0; i < ND; i++)
        if (DV[i].on)
            printf("  drum %d: on %d %s te %.5f ne %.5f burst %d age %u\n", i, DV[i].on, DV[i].d->name, (double)DV[i].te,
                   (double)DV[i].ne, DV[i].burst, (unsigned)DV[i].age);
}
#endif
int fl_eng_voices(void)
{
    int i, n = 0;
    for (i = 0; i < NV; i++)
        n += V[i].on != 0;
    for (i = 0; i < ND; i++)
        n += DV[i].on != 0;
    return n;
}

/* ------------------------------------------------------------ oscillators --- */
static inline float blep(float t, float d, float inv)
{
    if (t < d) {
        t *= inv;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - d) {
        t = (t - 1.0f) * inv;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
/* CH samples of one oscillator into out; ph is kept in 0..1 */
static float osc_run(int wave, float ph, float d, float pw, float *out)
{
    int i;
    float inv = 1.0f / d;
    switch (wave) {
    case W_PULSE: {
        float dc = pw + pw - 1.0f, off = 1.0f - pw;
        for (i = 0; i < CH; i++) {
            float s, t2;
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            s = ph < pw ? 1.0f : -1.0f;
            s += blep(ph, d, inv);
            t2 = ph + off;
            if (t2 >= 1.0f)
                t2 -= 1.0f;
            s -= blep(t2, d, inv);
            out[i] = s - dc;
        }
        break;
    }
    case W_SAW:
        for (i = 0; i < CH; i++) {
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            out[i] = ph + ph - 1.0f - blep(ph, d, inv);
        }
        break;
    case W_TRI:
        for (i = 0; i < CH; i++) {
            float t;
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            t = ph - 0.5f;
            out[i] = 4.0f * (t < 0.0f ? -t : t) - 1.0f;
        }
        break;
    case W_TRI4:                         /* the console's triangle: sixteen levels, its steps left as they are */
        for (i = 0; i < CH; i++) {
            float t;
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            t = ph - 0.5f;
            t = (t < 0.0f ? -t : t) * 31.99f;
            out[i] = (float)(int32_t)t * (2.0f / 15.0f) - 1.0f;
        }
        break;
    default:                             /* W_SINE */
        for (i = 0; i < CH; i++) {
            float f;
            int32_t k;
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            f = ph * 1024.0f;
            k = (int32_t)f;
            f -= (float)k;
            out[i] = sin_tab[k] + f * (sin_tab[k + 1] - sin_tab[k]);
        }
        break;
    }
    return ph;
}

/* one voice's chunk, added to its part's bus */
static void voice_run(fl_voice *v)
{
    const fl_patch *p = v->p;
    fl_part *pp = &P[v->part];
    float a[CH], b[CH];
    float pitch, hz, da, db, pw, e0, e1, de, g, mix = p->mix, len = pp->len;
    int i;

    /* the gate: a loop's note lets go by itself */
    if (v->gate > 0) {
        v->gate -= CH;
        if (v->gate <= 0 && v->on == 1)
            voice_release(v, 0);
    }
    /* pitch: the glide, the sweep, the arpeggio, the vibrato */
    if (pp->glide > 0.001f) {
        float gc = coef(pp->glide * 0.35f, CTL_RATE);
        v->pitch = v->target + (v->pitch - v->target) * gc;
    } else
        v->pitch = v->target;
    pitch = v->pitch;
    if (v->sweep != 0.0f) {
        pitch += v->sweep;
        v->sweep *= coef(p->sweep_t, CTL_RATE);
        if (fl_abs(v->sweep) < 0.01f)
            v->sweep = 0.0f;
    }
    if (p->arp_rate > 0.0f)
        pitch += (float)p->arp[((uint32_t)((float)v->age * (p->arp_rate / CTL_RATE))) % 3u];
    {
        float depth = v->part == FL_LEAD ? pp->vib : p->vib;
        if (depth > 0.001f || (v->part == FL_LEAD && pp->trem > 0.001f)) {
            float t = (float)(v->age - v->vib0) * (1.0f / CTL_RATE) - p->vib_delay;
            if (t > 0.0f) {
                v->vibg = t > 0.1f ? 1.0f : t * 10.0f;
                pitch += depth * v->vibg * sin01(v->vibph);
                v->vibph += p->vib_rate / CTL_RATE;
                if (v->vibph >= 1.0f)
                    v->vibph -= 1.0f;
            }
        }
    }
    hz = pitch_hz(pitch);
    da = hz * (1.0f / SRF);
    if (da > 0.24f)
        da = 0.24f;
    db = da * p->ratio * (p->detune != 0.0f ? 1.0f + p->detune * 0.00057779f : 1.0f);
    if (db > 0.24f)
        db = 0.24f;

    /* TONE */
    pw = p->pw;
    g = 1.0f;
    if (p->tone == T_PW)
        pw = 0.06f + 0.44f * pp->tone;
    else if (p->tone == T_MIX)
        mix = pp->tone;
    if (p->pwm_depth > 0.0f) {
        v->lfo += p->pwm_rate / CTL_RATE;
        if (v->lfo >= 1.0f)
            v->lfo -= 1.0f;
        pw += p->pwm_depth * sin01(v->lfo) * (v->part == FL_CHORDS ? 0.4f + pp->chorus : 1.0f);
    }
    pw = fl_clamp(pw, 0.04f, 0.96f);

    /* the oscillators */
    if (p->wa == W_FM) {
        float idx = p->fm * 0.159155f * v->fmenv * (p->tone == T_FM ? semi_ratio((pp->tone - 0.5f) * 48.0f) : 1.0f);
        float pa = v->pha, pb = v->phb;
        if (p->fm_dec > 0.0f)
            v->fmenv *= coef(p->fm_dec * (v->part == FL_LEAD ? 1.0f : len), CTL_RATE);
        for (i = 0; i < CH; i++) {
            pa += da;
            if (pa >= 1.0f)
                pa -= 1.0f;
            pb += db;
            if (pb >= 1.0f)
                pb -= 1.0f;
            a[i] = sin01(pa + idx * sin01(pb));
        }
        v->pha = pa;
        v->phb = pb;
    } else {
        v->pha = osc_run(p->wa, v->pha, da, pw, a);
        if (mix > 0.001f) {
            v->phb = osc_run(p->wb, v->phb, db, pw, b);
            for (i = 0; i < CH; i++)
                a[i] += mix * b[i];
            g = 1.0f / (1.0f + 0.6f * mix);
        }
    }

    /* the filter */
    if (p->filt != F_OFF) {
        float cut = p->cut + (p->tone == T_CUT ? (pp->tone - 0.5f) * 60.0f : 0.0f) + p->ktrack * (pitch - 60.0f) +
                    p->fenv * v->fenv * (0.5f + 0.5f * v->vel);
        float f = pitch_hz(fl_clamp(cut, 16.0f, 132.0f)), gg, k, a1, a2, a3, ic1 = v->ic1, ic2 = v->ic2;
        if (f > 15000.0f)
            f = 15000.0f;
        v->fenv *= coef(p->fdec * len, CTL_RATE);
        gg = tan_pi(f * (1.0f / SRF));
        k = 2.0f - 1.9f * p->reso;
        a1 = 1.0f / (1.0f + gg * (gg + k));
        a2 = gg * a1;
        a3 = gg * a2;
        for (i = 0; i < CH; i++) {
            float v3 = a[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = v1 + v1 - ic1;
            ic2 = v2 + v2 - ic2;
            a[i] = p->filt == F_LP ? v2 : p->filt == F_BP ? v1 : a[i] - k * v1 - v2;
        }
        v->ic1 = ic1;
        v->ic2 = ic2;
    }

    /* the envelope: worked out once, ramped across the chunk */
    e0 = v->eout;
    if (v->stage == 0) {
        float att = p->att * (v->part == FL_CHORDS ? fl_clamp(len, 0.25f, 4.0f) : 1.0f);
        v->env += 1.0f / (att * CTL_RATE + 0.5f);
        if (v->env >= 1.0f) {
            v->env = 1.0f;
            v->stage = 1;
        }
    } else if (v->stage == 1) {
        v->env = p->sus + (v->env - p->sus) * coef(p->dec * len, CTL_RATE);
    } else {
        v->env *= coef(v->fast ? 0.004f : p->rel * (v->part == FL_LEAD ? 1.0f : fl_clamp(len, 0.3f, 4.0f)), CTL_RATE);
        if (v->env < 0.0008f)
            v->env = 0.0f;
    }
    e1 = v->env;
    if (p->steps && !v->fast)
        e1 = (float)(int32_t)(e1 * 15.0f + 0.5f) * (1.0f / 15.0f);
    v->eout = e1;
    g *= p->level * (0.35f + 0.65f * v->vel);
    {
        float tg = 1.0f;                 /* the lead's late tremolo: the level dips with the vibrato's own swing */
        if (v->part == FL_LEAD && pp->trem > 0.001f)
            tg = 1.0f - pp->trem * v->vibg * (0.5f + 0.5f * sin01(v->vibph + 0.25f));
        e0 *= g * v->tg;
        e1 *= g * tg;
        v->tg = tg;
    }
    de = (e1 - e0) * (1.0f / CHF);
    {
        float *o = bus[v->part];
        for (i = 0; i < CH; i++) {
            e0 += de;
            o[i] += a[i] * e0;
        }
    }
    v->age++;
    if (v->stage == 2 && v->env == 0.0f && v->eout == 0.0f)
        v->on = 0;
    else if (v->stage == 1 && p->sus == 0.0f && v->env < 0.0008f) {   /* a sound with no sustain that has died */
        v->env = 0.0f;
        v->stage = 2;
    }
}

/* one drum voice's chunk */
static void drum_run(fl_dvoice *v)
{
    const fl_drum *d = v->d;
    fl_part *pp = &P[FL_DRUMS];
    float *o = bus[FL_DRUMS];
    float len = pp->len, tune = semi_ratio(pp->tune);
    float bright = semi_ratio((pp->tone - 0.5f) * 24.0f);
    int i;
    float t = (float)v->age * (1.0f / CTL_RATE);

    if (v->on == 2) {                    /* cut: a quick fade */
        v->te *= 0.5f;
        v->ne *= 0.5f;
        v->burst = 0;
    }
    if (d->tlev > 0.0f && v->te > 0.002f) {
        float f = d->f1 + (d->f0 - d->f1) * v->fe, dph, e0 = v->te, e1, de, lev = d->tlev * v->vel;
        float tmp[CH];
        if (d->jump_t > 0.0f && t >= d->jump_t)
            f *= d->jump;
        if (d->ft > 0.0f)
            v->fe *= coef(d->ft * 0.45f, CTL_RATE);
        dph = fl_clamp(f * tune * (1.0f / SRF), 0.0f, 0.24f);
        e1 = e0 * coef(d->tdec * len, CTL_RATE);
        v->te = e1;
        de = (e1 - e0) * (1.0f / CHF);
        v->ph = osc_run(d->wave, v->ph, dph, 0.5f, tmp);
        if (d->f2 > 0.0f) {
            float t2[CH];
            v->ph2 = osc_run(W_PULSE, v->ph2, dph * d->f2, 0.5f, t2);
            for (i = 0; i < CH; i++)
                tmp[i] = 0.5f * (tmp[i] + t2[i]);
        }
        for (i = 0; i < CH; i++) {
            e0 += de;
            o[i] += tmp[i] * e0 * lev;
        }
    } else
        v->te = 0.0f;
    if (d->nlev > 0.0f && v->ne > 0.002f) {
        float nf = (d->nf1 + (d->nf0 - d->nf1) * v->nfe) * bright, dn, e0, e1, de, lev = d->nlev * v->vel;
        float hpc = d->nhp > 0.0f ? fl_clamp(6.2832f * d->nhp * bright * (1.0f / SRF), 0.0f, 0.95f) : 0.0f;
        float nph = v->nph, hp = v->hp, cur;
        uint32_t l = v->lfsr;
        if (d->nft > 0.0f)
            v->nfe *= coef(d->nft * 0.45f, CTL_RATE);
        dn = fl_clamp(nf * (1.0f / SRF), 0.0f, 1.0f);
        if (v->natt < 1.0f) {
            v->natt += 1.0f / (d->natt * CTL_RATE + 0.5f);
            if (v->natt > 1.0f)
                v->natt = 1.0f;
        }
        e0 = v->ne * v->natt;
        if (v->burst) {                  /* a clap: the noise starts again every 9 ms before its tail */
            v->ne *= coef(0.006f, CTL_RATE);
            if (t >= 0.009f * (float)(d->burst - v->burst + 1)) {
                v->burst--;
                v->ne = 1.0f;
            }
        } else
            v->ne *= coef(d->ndec * len, CTL_RATE);
        e1 = v->ne * v->natt;
        de = (e1 - e0) * (1.0f / CHF);
        cur = (l & 1u) ? 1.0f : -1.0f;
        for (i = 0; i < CH; i++) {
            float s;
            nph += dn;
            if (nph >= 1.0f) {
                nph -= 1.0f;
                l = (l >> 1) | (((l ^ (l >> 1)) & 1u) << 14);
                cur = (l & 1u) ? 1.0f : -1.0f;
            }
            s = cur;
            if (hpc > 0.0f) {
                hp += hpc * (s - hp);
                s -= hp;
            }
            e0 += de;
            o[i] += s * e0 * lev;
        }
        v->nph = nph;
        v->hp = hp;
        v->lfsr = l;
    } else if (!v->burst)
        v->ne = 0.0f;
    v->age++;
    if (v->te == 0.0f && v->ne == 0.0f)
        v->on = 0;
}

/* --------------------------------------------------------------- the mix --- */
static inline int16_t to16(float x)
{
    x *= 16384.0f;
    return (int16_t)(x > 32767.0f ? 32767.0f : x < -32767.0f ? -32767.0f : x);
}
static inline float tape_at(float pos)
{
    int32_t i;
    float f;
    while (pos < 0.0f)
        pos += (float)TAPE_N;
    while (pos >= (float)TAPE_N)
        pos -= (float)TAPE_N;
    i = (int32_t)pos;
    f = pos - (float)i;
    return ((float)tape[i] + f * (float)(tape[(i + 1) & (TAPE_N - 1u)] - tape[i])) * (1.0f / 16384.0f);
}

/* ------------------------------------------------- the punch-in effects --- */
static inline float line_at(float pos)
{
    int32_t i;
    float f, a;
    if (pos < 0.0f)
        pos += (float)LINE_N;
    i = (int32_t)pos;
    f = pos - (float)i;
    a = (float)line[i & (int32_t)(LINE_N - 1u)];
    return (a + f * ((float)line[(i + 1) & (int32_t)(LINE_N - 1u)] - a)) * (1.0f / 16384.0f);
}
/* a piece's ends faded over f samples (inv: 1 / f), so that no piece begins or ends with a click */
static inline float edge(float seg, float len, float f, float inv)
{
    float e = seg < len - seg ? seg : len - seg;
    return e >= f ? 1.0f : e <= 0.0f ? 0.0f : e * inv;
}
/* a piece no longer than the tape has room for, when a sample of it needs span samples of tape */
static float tape_fit(float n, float span)
{
    while (n * span > (float)(TAPE_N - 512u))
        n *= 0.5f;
    return n < 64.0f ? 64.0f : n;
}

/* The tape's effects. The music is written on the tape all the time (unless an effect holds the tape still); the one
 * effect that runs reads it back its own way, and what it reads takes the music's place. */
static void fx_tape(float *l, float *r)
{
    float y[CH], beat_len = 60.0f * SRF / tempo_bpm, mix_to = 1.0f, wpos;
    int i, mode = fx.mode, still;
    const uint8_t *p = fx.par[mode < 0 ? 0 : mode];

    switch (mode) {
    case FL_FX_REPEAT:
    case FL_FX_BOUNCE: still = fx.pass <= 0; break;
    case FL_FX_SCRATCH:
    case FL_FX_FREEZE: still = 1; break;
    case FL_FX_STOP: still = fx.frozen && !fx.tailing; break;
    default: still = 0; break;
    }
    wpos = (float)fx.w;                  /* (a live effect at sample i: the newest sample on the tape is wpos + i) */
    if (!still)
        for (i = 0; i < CH; i++) {
            tape[fx.w] = to16(0.5f * (l[i] + r[i]));
            fx.w = (fx.w + 1u) & (TAPE_N - 1u);
        }
    if (mode < 0) {
        fx.mix = 0.0f;
        return;
    }

    switch (mode) {
    case FL_FX_REPEAT: {                 /* the last LENGTH of the music, again and again */
        float semis = (float)((int)p[2] - 6);
        for (i = 0; i < CH; i++) {
            float u, f;
            if (fx.pass > 0) {           /* (faded right out: the music plays until a new piece of it is on the tape) */
                fx.pass--;
                y[i] = 0.0f;
                mix_to = 0.0f;
                continue;
            }
            if (fx.seg_len == 0.0f) {
                fx.seg_len = tape_fit(beat_len * B_LEN[p[0]], 1.0f);
                fx.anchor = (float)fx.w - fx.seg_len;
                fx.seg = 0.0f;
                fx.gain = 1.0f;
                fx.speed = 1.0f;
            }
            u = fx.seg * fx.speed;
            while (u >= fx.seg_len)
                u -= fx.seg_len;
            f = edge(fx.seg, fx.seg_len, 96.0f, 1.0f / 96.0f);
            if (fx.speed > 1.0f)
                f *= edge(u, fx.seg_len, 96.0f, 1.0f / 96.0f);
            y[i] = tape_at(fx.anchor + u) * f * fx.gain;
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len) {  /* once round: FADE and PITCH work on the next one; a new LENGTH takes hold */
                float n = tape_fit(beat_len * B_LEN[p[0]], 1.0f);
                fx.seg = 0.0f;
                fx.gain *= 1.0f - (float)p[1] * (1.0f / 64.0f);
                fx.speed = fl_clamp(fx.speed * semi_ratio(semis), 0.25f, 4.0f);
                if (n != fx.seg_len) {
                    fx.seg_len = n;
                    fx.anchor = (float)fx.w - n;
                }
                if (fx.gain < 0.03f) {
                    fx.pass = (int32_t)fx.seg_len;
                    fx.seg_len = 0.0f;
                }
            }
        }
        break;
    }
    case FL_FX_BOUNCE: {                 /* a ball let fall: each piece shorter than the one before */
        float k = 0.96f - (float)p[1] * (0.36f / 32.0f), rise = (float)p[2] * (1.0f / 32.0f);
        for (i = 0; i < CH; i++) {
            float fl;
            if (fx.seg_len == 0.0f) {
                fx.n0 = tape_fit(beat_len * B_LEN[p[0]], 1.0f);
                fx.seg_len = fx.n0;
                fx.anchor = (float)fx.w - fx.n0;
                fx.seg = 0.0f;
                fx.speed = 1.0f;
            }
            fl = fx.seg_len * 0.25f;
            if (fl > 96.0f)
                fl = 96.0f;
            y[i] = tape_at(fx.anchor + fx.seg * fx.speed) * edge(fx.seg, fx.seg_len, fl, 1.0f / fl);
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len) {
                fx.seg = 0.0f;
                fx.seg_len *= k;
                if (fx.seg_len < 200.0f)
                    fx.seg_len = 0.0f;   /* it lies still: let fall again */
                else
                    fx.speed = 1.0f + rise * (1.0f - fx.seg_len / fx.n0);     /* (never past the piece's end) */
            }
        }
        break;
    }
    case FL_FX_HALF: {                   /* the tape slowed: a piece of the music at SPEED, then on from where it is now */
        float c = 1.0f - (float)p[2] * (0.93f / 32.0f);
        for (i = 0; i < CH; i++) {
            float v;
            if (fx.seg_len == 0.0f) {
                fx.speed = R_SLOW[p[0]];
                fx.seg_len = tape_fit(beat_len * B_PIECE[p[1]], 1.0f - fx.speed);
                fx.anchor = wpos + (float)i - 1.0f;
                fx.seg = 0.0f;
            }
            v = tape_at(fx.anchor + fx.seg * fx.speed) * edge(fx.seg, fx.seg_len, 96.0f, 1.0f / 96.0f);
            fx.dark += c * (v - fx.dark);
            y[i] = fx.dark;
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len)
                fx.seg_len = 0.0f;
        }
        if (fl_abs(fx.dark) < 1e-12f)
            fx.dark = 0.0f;
        break;
    }
    case FL_FX_DOUBLE:                   /* the tape sped up: it starts as far back as it will have caught up by the end */
        mix_to = (float)p[2] * (1.0f / 32.0f);
        for (i = 0; i < CH; i++) {
            if (fx.seg_len == 0.0f) {
                fx.speed = R_FAST[p[0]];
                fx.seg_len = tape_fit(beat_len * B_PIECE[p[1]], fx.speed - 1.0f);
                fx.anchor = wpos + (float)i - 1.0f - fx.seg_len * (fx.speed - 1.0f);
                fx.seg = 0.0f;
            }
            y[i] = tape_at(fx.anchor + fx.seg * fx.speed) * edge(fx.seg, fx.seg_len, 96.0f, 1.0f / 96.0f);
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len)
                fx.seg_len = 0.0f;
        }
        break;
    case FL_FX_REVERSE:                  /* backwards from now, a piece at a time */
        mix_to = (float)p[2] * (1.0f / 32.0f);
        for (i = 0; i < CH; i++) {
            if (fx.seg_len == 0.0f) {
                fx.speed = R_REVSPD[p[1]];
                fx.seg_len = tape_fit(beat_len * B_PIECE[p[0]], 1.0f + fx.speed);
                fx.anchor = wpos + (float)i - 1.0f;
                fx.seg = 0.0f;
            }
            y[i] = tape_at(fx.anchor - fx.seg * fx.speed) * edge(fx.seg, fx.seg_len, 96.0f, 1.0f / 96.0f);
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len)
                fx.seg_len = 0.0f;
        }
        break;
    case FL_FX_STOP:
        if (fx.tailing) {                /* let go with SPIN UP: from a standstill up to speed, then the music itself */
            for (i = 0; i < CH; i++) {
                float s = fx.tail > 0.0f ? 1.0f - fx.tail * fx.tail_inv : 1.0f;
                y[i] = tape_at(fx.st_pos) * (s > 0.25f ? 1.0f : s * 4.0f);
                fx.st_pos += s;
                if (fx.st_pos >= (float)TAPE_N)
                    fx.st_pos -= (float)TAPE_N;
                fx.tail -= 1.0f;
            }
            if (fx.tail <= 0.0f) {
                fx.tailing = 0;
                fx.out = 1;
            }
        } else {                         /* the tape slows to a stop over TIME */
            float lim = (float)(TAPE_N - 700u), again = beat_len * B_AGAIN[p[2]];
            if (fx.seg_len == 0.0f) {
                float T = beat_len * B_STOPT[p[0]];
                if (T > 8.0f * lim)      /* (as long a stop as the tape has music for) */
                    T = 8.0f * lim;
                fx.st_inv = 1.0f / T;
                fx.st_t = 0.0f;
                fx.st_pos = wpos - 1.0f;
                fx.st_dist = 1.0f;
                fx.seg_len = 1.0f;
            }
            for (i = 0; i < CH; i++) {
                float s = 1.0f - fx.st_t * fx.st_inv;
                if (s < 0.0f || fx.st_dist < 1.0f)
                    s = 0.0f;
                y[i] = tape_at(fx.st_pos) * (s > 0.25f ? 1.0f : s * 4.0f);
                fx.st_pos += s;
                if (fx.st_pos >= (float)TAPE_N)
                    fx.st_pos -= (float)TAPE_N;
                fx.st_dist += still ? -s : 1.0f - s;
                fx.st_t += 1.0f;
            }
            if (!still && fx.st_dist > lim)
                fx.frozen = 1;           /* it has fallen a tape's length behind: no more goes on the tape */
            if (again > 0.0f && fx.st_t >= again) {      /* AGAIN: it starts up and stops once more */
                fx.seg_len = 0.0f;
                fx.frozen = 0;
            }
        }
        break;
    case FL_FX_SCRATCH: {                /* the tape held and pushed to and fro under the head */
        float d = (0.1f + (float)p[1] * (0.9f / 32.0f)) * 0.5f * beat_len, inc = (float)N_RATE[p[0]] * beat_inc;
        float open = 1.0f - (float)p[2] * (0.75f / 32.0f);
        if (d > 0.6f * (float)TAPE_N)
            d = 0.6f * (float)TAPE_N;
        if (fx.seg_len == 0.0f) {
            fx.seg_len = 1.0f;
            fx.sc_ph = 0.0f;
            fx.sc_g = 1.0f;
            fx.sc_d = d;
            fx.anchor = (float)fx.w - 2.0f;
        }
        for (i = 0; i < CH; i++) {
            float t;
            fx.sc_ph += inc;
            if (fx.sc_ph >= 1.0f)
                fx.sc_ph -= 1.0f;
            fx.sc_d += (d - fx.sc_d) * 0.001f;
            t = fx.sc_ph * 2.0f + 0.25f;                 /* CUT: the sound chopped twice a stroke */
            t -= (float)(int32_t)t;
            fx.sc_g += ((t < open ? 1.0f : 0.0f) - fx.sc_g) * 0.05f;
            y[i] = tape_at(fx.anchor - fx.sc_d * (0.5f - 0.5f * sin01(fx.sc_ph + 0.25f))) * fx.sc_g;
        }
        break;
    }
    case FL_FX_SHUFFLE:                  /* slice by slice: this one, an earlier one (JUMPS), or one played backwards */
        for (i = 0; i < CH; i++) {
            if (fx.seg_len == 0.0f) {
                float n = tape_fit(beat_len * B_SLICE[p[0]], 2.0f), now = wpos + (float)i - 1.0f;
                uint32_t rn = rng() >> 8;
                int K = (int)((float)(TAPE_N - 512u) / n) - 1, k = 0;
                if (K > 7)
                    K = 7;
                if ((int)(rn & 31u) < (int)p[1] && K > 0)
                    k = 1 + (int)((rn >> 5) % (uint32_t)K);
                if ((int)((rn >> 10) & 31u) < (int)p[2]) {
                    fx.speed = -1.0f;
                    fx.anchor = now - (float)(k ? k - 1 : 0) * n;
                } else {
                    fx.speed = 1.0f;
                    fx.anchor = now - (float)k * n;
                }
                fx.seg_len = n;
                fx.seg = 0.0f;
            }
            y[i] = tape_at(fx.anchor + fx.seg * fx.speed) * edge(fx.seg, fx.seg_len, 64.0f, 1.0f / 64.0f);
            fx.seg += 1.0f;
            if (fx.seg >= fx.seg_len)
                fx.seg_len = 0.0f;
        }
        break;
    default: {                           /* FL_FX_FREEZE: the moment held as a cloud of grains */
        float size = 882.0f + (float)p[0] * 220.0f, ratio = semi_ratio(S_SEMI[p[2]]);
        float spray = (float)p[1] * ((float)(TAPE_N / 2u) / 32.0f);
        int g;
        if (fx.seg_len == 0.0f) {
            fx.seg_len = 1.0f;
            fx.g_ph[0] = 1.0f;
            fx.g_ph[1] = 0.5f;
            fx.g_len[1] = size;
            fx.g_rat[1] = ratio;
            fx.g_at[1] = (float)fx.w - size * (ratio > 1.0f ? ratio : 1.0f) - 4.0f;
        }
        for (i = 0; i < CH; i++) {
            float v = 0.0f;
            for (g = 0; g < 2; g++) {
                float ph = fx.g_ph[g];
                if (ph >= 1.0f) {        /* a new grain: SIZE and PITCH as they are now, from somewhere SPRAY allows */
                    ph -= 1.0f;
                    fx.g_len[g] = size;
                    fx.g_rat[g] = ratio;
                    fx.g_at[g] = (float)fx.w - size * (ratio > 1.0f ? ratio : 1.0f) - 4.0f -
                                 spray * (float)(rng() >> 8) * (1.0f / 16777216.0f);
                }
                v += tape_at(fx.g_at[g] + ph * fx.g_len[g] * fx.g_rat[g]) * (ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f);
                fx.g_ph[g] = ph + 1.0f / fx.g_len[g];
            }
            y[i] = v;
        }
        break;
    }
    }
    if (fx.out)
        mix_to = 0.0f;
    for (i = 0; i < CH; i++) {
        fx.mix += (mix_to - fx.mix) * 0.02f;
        l[i] += (y[i] - l[i]) * fx.mix;
        r[i] += (y[i] - r[i]) * fx.mix;
    }
    if (fx.out && fx.mix < 0.0005f) {
        fx.mode = -1;
        fx.out = 0;
        fx.mix = 0.0f;
    }
}

/* a filter's two states brought to nothing when they have all but died */
static inline void svf_rest(float *a, float *b)
{
    if (fl_abs(*a) < 1e-12f) *a = 0.0f;
    if (fl_abs(*b) < 1e-12f) *b = 0.0f;
}

/* The effects that can all be on together, in this order: WOBBLE, HARMONY, FLANGE, SWEEP, LOW PASS, HIGH PASS,
 * BUILD, DRIVE, CRUSH, ROBOT, GATE, PUMP. One that is off costs nothing but the look at its switch. */
static void fx_chain(float *l, float *r)
{
    uint32_t m = fx.mask, lw0 = fx.lw;
    float beat_len = 60.0f * SRF / tempo_bpm;
    int i, c;

    for (i = 0; i < CH; i++) {
        line[fx.lw] = to16(0.5f * (l[i] + r[i]));
        fx.lw = (fx.lw + 1u) & (LINE_N - 1u);
    }
    /* WOBBLE: read a little late, the lateness swaying */
    if ((m >> FL_FX_WOBBLE & 1u) || fx.wob > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_WOBBLE];
        float to = (m >> FL_FX_WOBBLE & 1u) ? 1.0f : 0.0f, k = (float)p[1] * (1.0f / 16.0f), ph = fx.wob_ph;
        float inc = 0.3f * semi_ratio((float)p[0] * 2.1f) * (1.0f / SRF), wet = (float)p[2] * (1.0f / 32.0f);
        for (i = 0; i < CH; i++) {
            float dly, y, a;
            fx.wob += (to - fx.wob) * 0.002f;
            ph += inc;
            if (ph >= 10.0f)             /* (ten turns: the second sway, 3.7 times as fast, comes round whole too) */
                ph -= 10.0f;
            dly = 20.0f + k * (480.0f + 380.0f * sin01(ph) + 90.0f * sin01(ph * 3.7f));
            y = line_at((float)(lw0 + (uint32_t)i) - dly * fx.wob - 1.0f);
            a = fx.wob * wet;
            l[i] += (y - l[i]) * a;
            r[i] += (y - r[i]) * a;
        }
        fx.wob_ph = ph;
    }
    /* HARMONY: the same music a few notes higher or lower beside it (two windows that slide along the line) */
    if ((m >> FL_FX_HARMONY & 1u) || fx.harm > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_HARMONY];
        float to = (m >> FL_FX_HARMONY & 1u) ? 1.0f : 0.0f, ph = fx.h_ph, wet = (float)p[1] * (1.0f / 32.0f);
        float inc = (1.0f - semi_ratio(S_HARM[p[0]] + (float)p[2] * (0.5f / 32.0f))) * (1.0f / 2205.0f);
        for (i = 0; i < CH; i++) {
            float pb, y, a, at = (float)(lw0 + (uint32_t)i) - 2.0f;
            fx.harm += (to - fx.harm) * 0.003f;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            else if (ph < 0.0f)
                ph += 1.0f;
            pb = ph + 0.5f;
            if (pb >= 1.0f)
                pb -= 1.0f;
            y = line_at(at - ph * 2205.0f) * (ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f) +
                line_at(at - pb * 2205.0f) * (pb < 0.5f ? pb * 2.0f : 2.0f - pb * 2.0f);
            a = fx.harm * wet;
            l[i] = l[i] * (1.0f - 0.35f * a) + y * a;
            r[i] = r[i] * (1.0f - 0.35f * a) + y * a;
        }
        fx.h_ph = ph;
    }
    /* FLANGE: a very short echo that feeds itself, its length swept */
    if ((m >> FL_FX_FLANGE & 1u) || fx.flg > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_FLANGE];
        int on = (int)(m >> FL_FX_FLANGE & 1u);
        float to = on ? 1.0f : 0.0f, ph = fx.flg_ph, depth = (float)p[1] * (300.0f / 32.0f);
        float inc = 0.05f * semi_ratio((float)p[0] * 2.25f) * (1.0f / SRF), fb = on ? (float)p[2] * (0.88f / 32.0f) : 0.0f;
        for (i = 0; i < CH; i++) {
            float pos, f, y, a;
            int32_t k;
            fx.flg += (to - fx.flg) * 0.002f;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            pos = (float)fx.flw - 8.0f - (0.5f - 0.5f * sin01(ph + 0.25f)) * depth;
            if (pos < 0.0f)
                pos += (float)FLG_N;
            k = (int32_t)pos;
            f = pos - (float)k;
            a = flg_buf[k & (int32_t)(FLG_N - 1u)];
            y = a + f * (flg_buf[(k + 1) & (int32_t)(FLG_N - 1u)] - a);
            flg_buf[fx.flw] = soft(0.5f * (l[i] + r[i]) + y * fb) + 1e-18f;
            fx.flw = (fx.flw + 1u) & (FLG_N - 1u);
            l[i] += y * 0.8f * fx.flg;
            r[i] += y * 0.8f * fx.flg;
        }
        fx.flg_ph = ph;
    }
    /* SWEEP: a ringing band that climbs and falls in time */
    if ((m >> FL_FX_SWEEP & 1u) || fx.swp > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_SWEEP];
        int on = (int)(m >> FL_FX_SWEEP & 1u);
        float tri, gg, q = 1.5f + (float)p[2] * (10.5f / 32.0f), k = 1.0f / q, a1, a2, a3, gain = k * (1.2f + 0.12f * q);
        float m0 = fx.swp, dm;
        if (on) {
            fx.sw_ph += CHF * beat_inc / B_LFO[p[0]];
            if (fx.sw_ph >= 1.0f)
                fx.sw_ph -= 1.0f;
        }
        fx.swp += ((on ? 1.0f : 0.0f) - fx.swp) * 0.08f;
        dm = (fx.swp - m0) * (1.0f / CHF);
        tri = fx.sw_ph < 0.5f ? fx.sw_ph * 2.0f : 2.0f - fx.sw_ph * 2.0f;
        gg = tan_pi(fl_clamp(pitch_hz(fl_clamp(78.0f + (tri * 2.0f - 1.0f) * (float)p[1] * (36.0f / 32.0f), 20.0f, 126.0f)),
                             30.0f, 15000.0f) * (1.0f / SRF));
        a1 = 1.0f / (1.0f + gg * (gg + k));
        a2 = gg * a1;
        a3 = gg * a2;
        for (c = 0; c < 2; c++) {
            float *s = c ? r : l, ic1 = fx.sic1[c], ic2 = fx.sic2[c], mm = m0;
            for (i = 0; i < CH; i++) {
                float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = v1 + v1 - ic1;
                ic2 = v2 + v2 - ic2;
                mm += dm;
                s[i] = s[i] * (1.0f - 0.65f * mm) + v1 * gain * mm;
            }
            svf_rest(&ic1, &ic2);
            fx.sic1[c] = ic1;
            fx.sic2[c] = ic2;
        }
    }
    /* LOW PASS, HIGH PASS: each sweeps from open to its CUTOFF in SWEEP's time, and springs back when let go */
    {
        int lp_on = (int)(m >> FL_FX_LOWPASS & 1u), hp_on = (int)(m >> FL_FX_HIPASS & 1u);
        if (lp_on) {
            const uint8_t *p = fx.par[FL_FX_LOWPASS];
            float T = beat_len * B_SWEEPT[p[2]] * (1.0f / CHF);
            fx.lp_to += (36.0f + (float)p[0] * 2.5f - fx.lp_to) * 0.05f;
            fx.lp_ramp += 1.0f / (T < 14.0f ? 14.0f : T);
            if (fx.lp_ramp > 1.0f)
                fx.lp_ramp = 1.0f;
            fx.lp = fx.lp_from + (fx.lp_to - fx.lp_from) * fx.lp_ramp;
        } else
            fx.lp += (135.0f - fx.lp) * 0.03f;
        if (hp_on) {
            const uint8_t *p = fx.par[FL_FX_HIPASS];
            float T = beat_len * B_SWEEPT[p[2]] * (1.0f / CHF);
            fx.hp_to += (30.0f + (float)p[0] * 2.6f - fx.hp_to) * 0.05f;
            fx.hp_ramp += 1.0f / (T < 14.0f ? 14.0f : T);
            if (fx.hp_ramp > 1.0f)
                fx.hp_ramp = 1.0f;
            fx.hp = fx.hp_from + (fx.hp_to - fx.hp_from) * fx.hp_ramp;
        } else
            fx.hp = fx.hp < 0.5f ? 0.0f : fx.hp * 0.97f;
        if (fx.lp < 133.0f) {
            float pr = (float)fx.par[FL_FX_LOWPASS][1] * (1.0f / 32.0f);
            float gg = tan_pi(fl_clamp(pitch_hz(fl_clamp(fx.lp, 20.0f, 126.0f)), 30.0f, 15000.0f) * (1.0f / SRF));
            float k = 1.0f / (0.7f + pr * pr * 11.0f), a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
            for (c = 0; c < 2; c++) {
                float *s = c ? r : l, ic1 = fx.lic1[c], ic2 = fx.lic2[c];
                if (fx.lp_prime) {       /* it has just come on: it begins where the music is, without a click */
                    ic1 = 0.0f;
                    ic2 = s[0];
                }
                for (i = 0; i < CH; i++) {
                    float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = v1 + v1 - ic1;
                    ic2 = v2 + v2 - ic2;
                    s[i] = v2;
                }
                svf_rest(&ic1, &ic2);
                fx.lic1[c] = ic1;
                fx.lic2[c] = ic2;
            }
            fx.lp_prime = 0;
        }
        if (fx.hp > 2.0f) {
            float pr = (float)fx.par[FL_FX_HIPASS][1] * (1.0f / 32.0f);
            float gg = tan_pi(fl_clamp(pitch_hz(fl_clamp(fx.hp, 4.0f, 126.0f)), 10.0f, 15000.0f) * (1.0f / SRF));
            float k = 1.0f / (0.7f + pr * pr * 11.0f), a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
            for (c = 0; c < 2; c++) {
                float *s = c ? r : l, ic1 = fx.hic1[c], ic2 = fx.hic2[c];
                for (i = 0; i < CH; i++) {
                    float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = v1 + v1 - ic1;
                    ic2 = v2 + v2 - ic2;
                    s[i] = s[i] - k * v1 - v2;
                }
                svf_rest(&ic1, &ic2);
                fx.hic1[c] = ic1;
                fx.hic2[c] = ic2;
            }
        }
    }
    /* BUILD: over LENGTH the lows are taken away and a noise climbs; let go, and everything is back at once */
    if ((m >> FL_FX_BUILD & 1u) || fx.bd > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_BUILD];
        float gg, k = 0.8f, a1, a2, a3, amp, ic1, ic2;
        if (m >> FL_FX_BUILD & 1u) {
            fx.bd += CHF * beat_inc / B_BUILD[p[0]];
            if (fx.bd > 1.0f)
                fx.bd = 1.0f;
        } else
            fx.bd *= 0.6f;
        gg = tan_pi(fl_clamp(pitch_hz(16.0f + fx.bd * (44.0f + (float)p[2] * 1.4f)), 10.0f, 15000.0f) * (1.0f / SRF));
        a1 = 1.0f / (1.0f + gg * (gg + k));
        a2 = gg * a1;
        a3 = gg * a2;
        for (c = 0; c < 2; c++) {
            float *s = c ? r : l;
            ic1 = fx.bic1[c];
            ic2 = fx.bic2[c];
            for (i = 0; i < CH; i++) {
                float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = v1 + v1 - ic1;
                ic2 = v2 + v2 - ic2;
                s[i] = s[i] - k * v1 - v2;
            }
            svf_rest(&ic1, &ic2);
            fx.bic1[c] = ic1;
            fx.bic2[c] = ic2;
        }
        amp = fx.bd * fx.bd * (float)p[1] * (0.9f / 32.0f);
        if (amp > 0.0002f) {
            gg = tan_pi(fl_clamp(pitch_hz(72.0f + fx.bd * 44.0f), 30.0f, 15000.0f) * (1.0f / SRF));
            k = 0.5f;
            a1 = 1.0f / (1.0f + gg * (gg + k));
            a2 = gg * a1;
            a3 = gg * a2;
            ic1 = fx.nic1;
            ic2 = fx.nic2;
            for (i = 0; i < CH; i++) {
                float v3 = ((float)(rng() >> 8) * (1.0f / 8388608.0f) - 1.0f) - ic2, v1 = a1 * ic1 + a2 * v3;
                float v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = v1 + v1 - ic1;
                ic2 = v2 + v2 - ic2;
                l[i] += v1 * k * amp;
                r[i] += v1 * k * amp;
            }
            svf_rest(&ic1, &ic2);
            fx.nic1 = ic1;
            fx.nic2 = ic2;
        }
    }
    /* DRIVE */
    if ((m >> FL_FX_DRIVE & 1u) || fx.drv > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_DRIVE];
        float to = (m >> FL_FX_DRIVE & 1u) ? 1.0f : 0.0f, pg = (float)p[0] * (1.0f / 32.0f), g = 1.0f + pg * pg * 40.0f;
        float b = (float)p[2] * (0.6f / 32.0f), sb = soft(b), comp = 1.0f / (1.0f + 0.07f * (g - 1.0f));
        float pt = (float)p[1] * (1.0f / 32.0f), c1 = 0.04f + pt * pt * 0.96f, d0 = fx.dlp[0], d1 = fx.dlp[1];
        for (i = 0; i < CH; i++) {
            fx.drv += (to - fx.drv) * 0.01f;
            d0 += c1 * ((soft(l[i] * g + b) - sb) * comp - d0);
            d1 += c1 * ((soft(r[i] * g + b) - sb) * comp - d1);
            l[i] += (d0 - l[i]) * fx.drv;
            r[i] += (d1 - r[i]) * fx.drv;
        }
        fx.dlp[0] = fl_abs(d0) < 1e-12f ? 0.0f : d0;
        fx.dlp[1] = fl_abs(d1) < 1e-12f ? 0.0f : d1;
    }
    /* CRUSH: fewer levels (GRIT), fewer samples a second (RATE) */
    if ((m >> FL_FX_CRUSH & 1u) || fx.crush > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_CRUSH];
        float to = (m >> FL_FX_CRUSH & 1u) ? (float)p[2] * (1.0f / 32.0f) : 0.0f;
        float lv = 64.0f / (1.0f + (float)p[0] * 0.6f), inv = 1.0f / lv;
        int every = 1 + (int)p[1];
        for (i = 0; i < CH; i++) {
            fx.crush += (to - fx.crush) * 0.01f;
            if (--fx.hold_n <= 0) {
                fx.hold_n = every;
                fx.hold[0] = (float)(int32_t)(l[i] * lv + (l[i] < 0.0f ? -0.5f : 0.5f)) * inv;
                fx.hold[1] = (float)(int32_t)(r[i] * lv + (r[i] < 0.0f ? -0.5f : 0.5f)) * inv;
            }
            l[i] += (fx.hold[0] - l[i]) * fx.crush;
            r[i] += (fx.hold[1] - r[i]) * fx.crush;
        }
    }
    /* ROBOT: the music multiplied by a tone */
    if ((m >> FL_FX_ROBOT & 1u) || fx.rob > 0.001f) {
        const uint8_t *p = fx.par[FL_FX_ROBOT];
        float to = (m >> FL_FX_ROBOT & 1u) ? 1.0f : 0.0f, inc = pitch_hz(34.0f + (float)p[0]) * (1.0f / SRF);
        float d = (float)p[1] * (1.0f / 32.0f), sh = 1.0f + (float)p[2] * 0.5f, ph = fx.rob_ph;
        for (i = 0; i < CH; i++) {
            float g;
            fx.rob += (to - fx.rob) * 0.01f;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            g = 1.0f + d * (fl_clamp(sin01(ph) * sh, -1.0f, 1.0f) - 1.0f) * fx.rob;
            l[i] *= g;
            r[i] *= g;
        }
        fx.rob_ph = ph;
    }
    /* GATE and PUMP keep time with the song (the clock runs here whether they are on or not) */
    {
        const uint8_t *pg = fx.par[FL_FX_GATE], *pp = fx.par[FL_FX_PUMP];
        int gate_on = (int)(m >> FL_FX_GATE & 1u), pump_on = (int)(m >> FL_FX_PUMP & 1u), bn = beat_no;
        int rate = N_RATE[pg[0]], pat = PAT[pg[2]], pr = pp[1];
        float duty = 0.08f + (float)pg[1] * (0.84f / 32.0f), depth = (float)pp[0] * (1.0f / 32.0f);
        float mult = 4.0f - (float)pp[2] * (3.0f / 32.0f), bp = beat_pos;
        for (i = 0; i < CH; i++) {
            float g = 1.0f, t;
            bp += beat_inc;
            if (bp >= 1.0f) {
                bp -= 1.0f;
                bn = (bn + 1) & 3;
            }
            if (gate_on) {
                int st;
                t = bp * (float)rate;
                st = (int)t;
                t -= (float)st;
                g = (pat >> ((bn * rate + st) & 7) & 1) && t < duty ? 1.0f : 0.0f;
            }
            fx.gate += (g - fx.gate) * 0.06f;
            if (fx.gate < 0.0001f)
                fx.gate = 0.0f;
            g = 1.0f;
            if (pump_on) {
                t = pr == 0 ? ((float)(bn & 1) + bp) * 0.5f : pr == 1 ? bp : bp * 2.0f - (float)(int32_t)(bp * 2.0f);
                t *= mult;
                g = 1.0f - depth * (t > 1.0f ? 0.0f : 1.0f - t * t);
            }
            fx.pump += (g - fx.pump) * 0.03f;
            if (fx.gate < 0.999f || fx.pump < 0.999f) {
                l[i] *= fx.gate * fx.pump;
                r[i] *= fx.gate * fx.pump;
            }
        }
        beat_pos = bp;
        beat_no = bn;
    }
}

#ifdef FL_VIBE
void fl_vibe_tape(float *l, float *r, float *verb_in, int n);
#endif
static void chunk(float *l, float *r)
{
    float verb_in[CH], echo_in[CH];
    int i, p;
    now_chunk++;
    for (p = 0; p < FL_NPART; p++)
        for (i = 0; i < CH; i++)
            bus[p][i] = 0.0f;
    for (i = 0; i < ND; i++)
        if (DV[i].on)
            drum_run(&DV[i]);
    for (i = 0; i < NV; i++)
        if (V[i].on)
            voice_run(&V[i]);
    for (i = 0; i < CH; i++) {
        l[i] = r[i] = 0.0f;
        verb_in[i] = 1e-18f;
        echo_in[i] = 0.0f;
    }

    /* SOLO: the parts it does not name step back (to REST), as fast as FADE says */
    {
        const uint8_t *sp = fx.par[FL_FX_SOLO];
        int on = (int)(fx.mask >> FL_FX_SOLO & 1u);
        float rest = (float)sp[1] * (0.6f / 32.0f), c = on ? 1.0f / (1.0f + (float)sp[2] * (float)sp[2] * 2.0f) : 0.2f;
        for (p = 0; p < FL_NPART; p++) {
            float to = on && !(M_SOLO[sp[0]] >> p & 1) ? rest : 1.0f, d = to - fx.solo[p];
            fx.solo[p] = d < 0.0005f && d > -0.0005f ? to : fx.solo[p] + d * c;      /* (it arrives: no creeping for ever) */
        }
    }
    /* each part: its own treatment, its level, its sends */
    for (p = 0; p < FL_NPART; p++) {
        fl_part *pp = &P[p];
        float *b = bus[p];
        float want = pp->level * pp->level * 2.0f * pp->mute * fx.solo[p], g0 = pp->lvl_now, dg = (want - g0) * (1.0f / CHF);
        float pk = 0.0f, se = pp->send_echo, sv = pp->send_verb;
        if (p == FL_DRUMS) {
            float q = KITS[pp->patch].crush, lp = drum_lp, c = drum_lpc;
            for (i = 0; i < CH; i++) {
                float s = b[i];
                if (q > 0.0f)
                    s = (float)(int32_t)(s * q + (s < 0.0f ? -0.5f : 0.5f)) / q;
                lp += c * (s - lp);
                b[i] = lp;
            }
            drum_lp = fl_abs(lp) < 1e-12f ? 0.0f : lp;
        } else if (p == FL_BASS) {
            float dr = 1.0f + pp->drive * pp->drive * 9.0f, comp = 1.0f / (1.0f + pp->drive * 1.6f);
            if (pp->drive > 0.005f)
                for (i = 0; i < CH; i++)
                    b[i] = soft(b[i] * dr) * comp * 1.4f;
        }
        if (p == FL_CHORDS) {            /* the chorus: two swept taps, one a side */
            float depth = pp->chorus, wet = 0.75f * depth, ph = cho_ph;
            for (i = 0; i < CH; i++) {
                float s = b[i], d1, d2, x1, x2, f1, f2, o1, o2, gn;
                int32_t i1, i2;
                cho_buf[cho_w] = s;
                d1 = 420.0f + 180.0f * depth * sin01(ph);
                d2 = 520.0f + 200.0f * depth * sin01(ph * 1.31f + 0.25f);
                x1 = (float)cho_w - d1;
                x2 = (float)cho_w - d2;
                if (x1 < 0.0f) x1 += (float)CHO_N;
                if (x2 < 0.0f) x2 += (float)CHO_N;
                i1 = (int32_t)x1; f1 = x1 - (float)i1;
                i2 = (int32_t)x2; f2 = x2 - (float)i2;
                i1 &= (int32_t)(CHO_N - 1u);             /* (a float just under the line's end rounds up to it) */
                i2 &= (int32_t)(CHO_N - 1u);
                o1 = cho_buf[i1] + f1 * (cho_buf[(i1 + 1) & (CHO_N - 1u)] - cho_buf[i1]);
                o2 = cho_buf[i2] + f2 * (cho_buf[(i2 + 1) & (CHO_N - 1u)] - cho_buf[i2]);
                cho_w = (cho_w + 1u) & (CHO_N - 1u);
                ph += 0.55f / SRF;
                g0 += dg;
                gn = g0;
                l[i] += (s + wet * o1) * gn;
                r[i] += (s + wet * o2) * gn;
                verb_in[i] += s * gn * sv;
                s = s < 0.0f ? -s : s;
                if (s > pk) pk = s;
            }
            if (ph >= 64.0f)
                ph -= 64.0f;
            cho_ph = ph;
        } else {
            for (i = 0; i < CH; i++) {
                float s;
                g0 += dg;
                s = b[i] * g0;
                l[i] += s;
                r[i] += s;
                verb_in[i] += s * sv;
                echo_in[i] += s * se;
                s = b[i] < 0.0f ? -b[i] : b[i];
                if (s > pk) pk = s;
            }
        }
        pp->lvl_now = want;
        pp->peak = pk > pp->peak ? pk : pp->peak * 0.93f;
        if (pp->peak < 0.0005f)
            pp->peak = 0.0f;
    }
#ifdef FL_VIBE
    fl_vibe_tape(l, r, verb_in, CH);    /* the VIBE FM edition's fifth part: an audio loop of what came in at IN 1, played
                                           here so that the room, the echo and the punch-in effects take it too */
#endif

    /* the echo. ECHO throws the whole music into it, with a TIME, a FEEDBACK and a TONE of its own; let go, the
     * echo keeps that time for three seconds (the tail rings in it), then it is the lead's three sixteenths again */
    {
        const uint8_t *ep = fx.par[FL_FX_ECHO];
        int on = (int)(fx.mask >> FL_FX_ECHO & 1u);
        float throw_to = on ? 1.0f : 0.0f, want, fb, ec;
        if (on)
            fx.echo_beats = B_ECHOT[ep[0]];
        else if (fx.echo_keep > 0 && !--fx.echo_keep)
            fx.echo_beats = 0.75f;
        want = fx.echo_beats * 60.0f * SRF / tempo_bpm;
        while (want > (float)(ECHO_N - 64u))
            want *= 0.5f;
        echo_len_to = want;
        fx.echo_fb += ((on ? 0.3f + (float)ep[1] * (0.68f / 32.0f) : 0.45f) - fx.echo_fb) * 0.05f;
        fx.echo_c += ((on ? 0.08f + (float)ep[2] * (0.9f / 32.0f) : 0.35f) - fx.echo_c) * 0.05f;
        fb = fx.echo_fb;
        ec = fx.echo_c;
        for (i = 0; i < CH; i++) {
            float rp, f, d, in;
            int32_t k;
            echo_len += (echo_len_to - echo_len) * 0.0004f;
            echo_throw += (throw_to - echo_throw) * 0.01f;
            if (echo_throw < 0.0001f)
                echo_throw = 0.0f;
            rp = (float)echo_w - echo_len;
            if (rp < 0.0f)
                rp += (float)ECHO_N;
            k = (int32_t)rp;
            f = rp - (float)k;
            k &= (int32_t)(ECHO_N - 1u);
            d = ((float)echo_buf[k] + f * (float)(echo_buf[(k + 1) & (ECHO_N - 1u)] - echo_buf[k])) * (1.0f / 16384.0f);
            echo_lp += ec * (d - echo_lp);
            in = echo_in[i] + echo_throw * 0.5f * (l[i] + r[i]) + echo_lp * fb;
            echo_buf[echo_w] = to16(in);
            echo_w = (echo_w + 1u) & (ECHO_N - 1u);
            l[i] += d;
            r[i] += d;
            verb_in[i] += d * 0.15f;
        }
        if (fl_abs(echo_lp) < 1e-12f)
            echo_lp = 0.0f;
    }

    /* the reverb. WASH sends the whole music into it and makes the room bigger (SIZE) and brighter or darker (TONE);
     * let go, what is in the room rings on while the room slowly becomes itself again */
    {
        const uint8_t *wp = fx.par[FL_FX_WASH];
        int on = (int)(fx.mask >> FL_FX_WASH & 1u);
        float c = on ? 0.05f : 0.0006f, f2;
        fx.rv_fb += ((on ? 0.86f + (float)wp[0] * (0.125f / 32.0f) : 0.86f) - fx.rv_fb) * c;
        fx.rv_damp += ((on ? 0.15f + (float)wp[2] * (0.7f / 32.0f) : 0.45f) - fx.rv_damp) * c;
        f2 = (1.0f - fx.rv_fb * fx.rv_fb) * (1.0f / 0.2604f);     /* (a bigger room is fed less: it gives as much back) */
        fx.wash += ((on ? (float)wp[1] * (0.8f / 32.0f) * (f2 > 0.5f ? 0.5f + 0.5f * f2 : f2 + 0.25f) : 0.0f) - fx.wash) * 0.05f;
        if (fx.wash < 0.0005f)
            fx.wash = 0.0f;
    }
    for (i = 0; i < CH; i++) {
        float x = verb_in[i] + fx.wash * 0.5f * (l[i] + r[i]), y, a, b2, c, d2, s;
        y = ap0[api0];                                   /* two all-passes smear the input */
        s = x + 0.6f * y;
        ap0[api0] = s;
        x = y - 0.6f * s;
        if (++api0 >= AP0) api0 = 0;
        y = ap1[api1];
        s = x + 0.6f * y;
        ap1[api1] = s;
        x = y - 0.6f * s;
        if (++api1 >= AP1) api1 = 0;
        a = rv0[rvi0]; b2 = rv1[rvi1]; c = rv2[rvi2]; d2 = rv3[rvi3];
        rvd0 += fx.rv_damp * (a - rvd0); rvd1 += fx.rv_damp * (b2 - rvd1);     /* the highs die first */
        rvd2 += fx.rv_damp * (c - rvd2); rvd3 += fx.rv_damp * (d2 - rvd3);
        a = rvd0; b2 = rvd1; c = rvd2; d2 = rvd3;
        s = 0.5f * (a + b2 + c + d2);
        rv0[rvi0] = x + fx.rv_fb * (a - s);
        rv1[rvi1] = x + fx.rv_fb * (b2 - s);
        rv2[rvi2] = x + fx.rv_fb * (c - s);
        rv3[rvi3] = x + fx.rv_fb * (d2 - s);
        if (++rvi0 >= RV0) rvi0 = 0;
        if (++rvi1 >= RV1) rvi1 = 0;
        if (++rvi2 >= RV2) rvi2 = 0;
        if (++rvi3 >= RV3) rvi3 = 0;
        l[i] += 0.7f * (a + c);
        r[i] += 0.7f * (b2 + d2);
    }
    if (fl_abs(rvd0) < 1e-12f) rvd0 = 0.0f;
    if (fl_abs(rvd1) < 1e-12f) rvd1 = 0.0f;
    if (fl_abs(rvd2) < 1e-12f) rvd2 = 0.0f;
    if (fl_abs(rvd3) < 1e-12f) rvd3 = 0.0f;

    /* the punch-in effects: those of the tape, then the rest */
    fx_tape(l, r);
    fx_chain(l, r);

    /* the click, on top of everything */
    if (click_env > 0.0005f) {
        for (i = 0; i < CH; i++) {
            float s;
            click_ph += click_inc;
            if (click_ph >= 1.0f)
                click_ph -= 1.0f;
            s = (click_ph < 0.5f ? 1.0f : -1.0f) * click_env * click_lvl * 0.35f;
            click_env *= 0.9982f;
            l[i] += s;
            r[i] += s;
        }
    } else
        click_env = 0.0f;
}

void fl_eng_render(int32_t *lr, uint32_t n, float gain)
{
    uint32_t k = 0;
    float g = gain * 8388000.0f;        /* (a hair under full scale: the limit's 1.0 may round a bit up) */
    while (k < n) {
        if (!out_have) {
            chunk(out_l, out_r);
            out_have = CH;
            out_at = 0;
        }
        while (out_have && k < n) {
            float a, b;
            dc_l += 0.0015f * (out_l[out_at] - dc_l);    /* what does not move (a driven bass leaves some) is taken out */
            dc_r += 0.0015f * (out_r[out_at] - dc_r);
            a = soft(out_l[out_at] - dc_l);
            b = soft(out_r[out_at] - dc_r);
            lr[2u * k] = (int32_t)(a * g);
            lr[2u * k + 1u] = (int32_t)(b * g);
            out_at++;
            out_have--;
            k++;
        }
    }
}
