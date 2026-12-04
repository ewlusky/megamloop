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
    {"HERO",      W_PULSE,  W_PULSE, 0.25f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.30f, 0.75f, 0.06f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.28f, 0.22f, 0.0f, 0, 0,    NOARP,         0.221f, 0.0f, 0.22f, T_PW},
    {"SWEEP",     W_PULSE,  W_PULSE, 0.30f, 1, 0,  0,    0, 0,   0.9f, 0.20f, 0.002f, 0.40f, 0.80f, 0.08f, 1, F_OFF, 0, 0, 0, 0, 0, 5.5f, 0.18f, 0.30f, 0.0f, 0, 0,    NOARP,         0.192f, 0.0f, 0.20f, T_PW},
    {"SQUARE",    W_PULSE,  W_PULSE, 0.50f, 1, 0,  0,    0, 0,   0, 0,     0.002f, 0.25f, 0.70f, 0.05f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.20f, 0.25f, 0.0f, 0, 0,    NOARP,         0.195f, 0.0f, 0.15f, T_PW},
    {"BLEND",     W_PULSE,  W_TRI,   0.25f, 1, 0,  0.9f, 0, 0,   0, 0,     0.003f, 0.35f, 0.80f, 0.07f, 1, F_OFF, 0, 0, 0, 0, 0,   5.6f, 0.22f, 0.24f, 0.0f, 0, 0,    NOARP,         0.222f, 0.0f, 0.20f, T_MIX},
    {"TRIANGLE",  W_TRI,    W_PULSE, 0.25f, 2, 0,  0.0f, 0, 0,   0, 0,     0.004f, 0.40f, 0.90f, 0.08f, 0, F_OFF, 0, 0, 0, 0, 0,   5.4f, 0.24f, 0.20f, 0.0f, 0, 0,    NOARP,         0.249f, 0.0f, 0.25f, T_MIX},
    {"FOUR BIT",  W_TRI4,   W_PULSE, 0.12f, 2, 0,  0.0f, 0, 0,   0, 0,     0.001f, 0.20f, 1.00f, 0.03f, 0, F_OFF, 0, 0, 0, 0, 0,   6.0f, 0.20f, 0.26f, 0.0f, 0, 0,    NOARP,         0.244f, 0.0f, 0.12f, T_MIX},
    {"ARPY",      W_PULSE,  W_PULSE, 0.12f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.25f, 0.70f, 0.06f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.0f,  0.25f, 0.0f, 0, 0,    {0, 7, 12}, 22, 0.321f, 0.0f, 0.25f, T_PW},
    {"ECHOES",    W_PULSE,  W_PULSE, 0.50f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.14f, 0.25f, 0.10f, 1, F_OFF, 0, 0, 0, 0, 0,   5.8f, 0.10f, 0.20f, 0.0f, 0, 0,    NOARP,         0.211f, 0.0f, 0.60f, T_PW},
    {"SAWTOOTH",  W_SAW,    W_SAW,   0.50f, 1, 9,  0.8f, 0, 0,   0, 0,     0.004f, 0.50f, 0.70f, 0.12f, 0, F_LP, 86, 0.25f, 18, 0.35f, 0.5f, 5.5f, 0.20f, 0.28f, 0.04f, 0, 0, NOARP,       0.324f, 0.30f, 0.25f, T_CUT},
    {"BELL",      W_FM,     W_SINE,  0.50f, 3.5f, 0, 0,  2.6f, 0.9f, 0, 0, 0.001f, 1.40f, 0.00f, 0.50f, 0, F_OFF, 0, 0, 0, 0, 0,   5.0f, 0.0f,  0.30f, 0.0f, 0, 0,    NOARP,         0.270f, 0.0f, 0.35f, T_FM},
    {"WHISTLE",   W_SINE,   W_SINE,  0.50f, 2, 0,  0.06f, 0, 0,  0, 0,     0.025f, 0.30f, 0.85f, 0.10f, 0, F_OFF, 0, 0, 0, 0, 0,   6.2f, 0.35f, 0.14f, 0.05f, 0, 0,   NOARP,         0.234f, 0.35f, 0.30f, T_MIX},
    {"ZAPPER",    W_PULSE,  W_PULSE, 0.33f, 1, 0,  0,    0, 0,   0, 0,     0.001f, 0.20f, 0.65f, 0.05f, 1, F_OFF, 0, 0, 0, 0, 0,   6.5f, 0.22f, 0.20f, 0.0f, 12, 0.035f, NOARP,       0.213f, 0.0f, 0.20f, T_PW},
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

static const char *const FX_NAME[FL_NFX] = {
    "REPEAT 4", "REPEAT 8", "REPEAT 16", "BUZZ", "HALF", "DOUBLE", "REVERSE", "TAPE STOP",
    "LOW PASS", "HIGH PASS", "CRUSH", "GATE", "PUMP", "ECHO", "ROBOT", "WOBBLE"};

/* ----------------------------------------------------------------- state --- */
typedef struct {
    uint8_t on;                          /* 0 free, 1 held, 2 let go */
    uint8_t part, note, src;
    uint8_t stage;                       /* 0 attack, 1 decay to the sustain, 2 release */
    uint8_t fast;                        /* a quick fade: cut by another note */
    const fl_patch *p;
    float vel;
    float pitch, target;
    float pha, phb, lfo, vibph, vibg;
    float env, eout;
    float fenv, fmenv, sweep;
    float ic1, ic2;
    uint32_t age;                        /* chunks since the note began */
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
    float tone, len, vib, glide, drive, tune;
    float send_echo, send_verb, chorus;
    float last[FL_NSRC];
    int8_t mono[FL_NSRC];
    float peak;
    uint8_t first, cap;
    uint8_t dirty;
} fl_part;

static fl_voice V[NV];
static fl_dvoice DV[ND];
static fl_part P[FL_NPART];
static uint32_t serial;
static float tempo_bpm = 120.0f;
static float beat_pos, beat_inc;         /* the clock, in beats, and its step a sample */
static float bus[FL_NPART][CH];
static float drum_lp, drum_lpc;
static float out_l[CH], out_r[CH];      /* the chunk being given out, and how much of it is left */
static uint32_t out_have, out_at;
static float dc_l, dc_r, wob_ph;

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
static int16_t tape[TAPE_N];
static struct {
    uint32_t mask;
    uint32_t w;                          /* the tape's write place */
    int mode;                            /* the tape effect running: an FL_FX_* below FL_FX_LOWPASS, or -1 */
    float rd, speed, mix;                /* where it reads, how fast, how much of it is heard */
    float seg, seg_len;                  /* samples into the piece being repeated, its length */
    float anchor;                        /* where the piece starts */
    float lp, hp;                        /* the two filters' cutoffs now, as note numbers */
    float lic1[2], lic2[2], hic1[2], hic2[2];
    float hold[2];
    int hold_n;
    float gate, pump, robot;
    float wob;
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
const char *fl_eng_fx_name(int f) { return FX_NAME[f & 15]; }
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
        pp->vib = k[1] * 0.9f;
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
    float want;
    tempo_bpm = fl_clamp(bpm, 30.0f, 300.0f);
    beat_inc = tempo_bpm / (60.0f * SRF);
    want = 0.75f * 60.0f * SRF / tempo_bpm;              /* three sixteenths */
    while (want > (float)(ECHO_N - 64u))
        want *= 0.5f;
    echo_len_to = want;
}
void fl_eng_sync(float beat) { beat_pos = beat - (float)(int32_t)beat; }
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
    dc_l = dc_r = wob_ph = 0.0f;
    echo_w = cho_w = 0;
    cho_ph = 0.0f;
    rvi0 = rvi1 = rvi2 = rvi3 = api0 = api1 = 0;
    rng_state = 0x1234567u;
    fx.mode = -1;
    fx.lp = 135.0f;
    fx.hp = 0.0f;
    fx.gate = fx.pump = 1.0f;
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
    if (v->on) {
        v->on = 2;
        v->stage = 2;
        v->gate = 0;
        if (fast)
            v->fast = 1;
    }
}
void fl_eng_note_on(int part, int note, float vel, int src, int gate)
{
    fl_part *pp = &P[part];
    fl_voice *v = 0;
    const fl_patch *p = pp->p;
    float from = (float)note;
    int i, best = -1;
    uint32_t oldest = 0xFFFFFFFFu;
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
            pp->last[src] = (float)note;
            return;
        }
        if (pp->last[src] >= 0.0f)
            from = pp->last[src];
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
    pp->mono[src] = (int8_t)best;
    pp->last[src] = (float)note;
}
void fl_eng_note_off(int part, int note, int src)
{
    fl_part *pp = &P[part];
    int i;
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
void fl_eng_drum(int drum, float vel)
{
    const fl_drum *d;
    fl_dvoice *v = 0;
    int i, best = 0;
    uint32_t oldest = 0xFFFFFFFFu;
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
    click_inc = (accent ? 1976.0f : 1319.0f) / SRF;
    click_env = accent ? 1.0f : 0.7f;
    click_ph = 0.0f;
}
void fl_eng_fx(int f, int on)
{
    if (f < 0 || f >= FL_NFX)
        return;
    if (on) {
        if (!(fx.mask >> f & 1u) && f < FL_FX_LOWPASS) {     /* a tape effect: the newest one runs */
            fx.mode = f;
            fx.seg = 0.0f;
            fx.seg_len = 0.0f;
            fx.speed = 1.0f;
            fx.anchor = (float)fx.w;
            fx.rd = (float)fx.w;
        }
        fx.mask |= 1u << f;
    } else {
        fx.mask &= ~(1u << f);
        if (fx.mode == f) {
            int k;
            fx.mode = -1;
            for (k = FL_FX_LOWPASS - 1; k >= 0; k--)      /* another tape effect still held takes over */
                if (fx.mask >> k & 1u) {
                    fx.mode = k;
                    fx.seg = 0.0f;
                    fx.seg_len = 0.0f;
                    fx.speed = 1.0f;
                    fx.anchor = (float)fx.w;
                    fx.rd = (float)fx.w;
                    break;
                }
        }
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
        if (depth > 0.001f) {
            float t = (float)v->age * (1.0f / CTL_RATE) - p->vib_delay;
            if (t > 0.0f) {
                v->vibg = t > 0.18f ? 1.0f : t * (1.0f / 0.18f);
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
    e0 *= g;
    e1 *= g;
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

static void chunk(float *l, float *r)
{
    float verb_in[CH], echo_in[CH];
    int i, p;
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

    /* each part: its own treatment, its level, its sends */
    for (p = 0; p < FL_NPART; p++) {
        fl_part *pp = &P[p];
        float *b = bus[p];
        float want = pp->level * pp->level * 2.0f * pp->mute, g0 = pp->lvl_now, dg = (want - g0) * (1.0f / CHF);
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

    /* the echo */
    {
        float throw_to = (fx.mask >> FL_FX_ECHO & 1u) ? 1.0f : 0.0f;
        for (i = 0; i < CH; i++) {
            float rp, f, d, in;
            int32_t k;
            echo_len += (echo_len_to - echo_len) * 0.0004f;
            echo_throw += (throw_to - echo_throw) * 0.01f;
            rp = (float)echo_w - echo_len;
            if (rp < 0.0f)
                rp += (float)ECHO_N;
            k = (int32_t)rp;
            f = rp - (float)k;
            k &= (int32_t)(ECHO_N - 1u);
            d = ((float)echo_buf[k] + f * (float)(echo_buf[(k + 1) & (ECHO_N - 1u)] - echo_buf[k])) * (1.0f / 16384.0f);
            echo_lp += 0.35f * (d - echo_lp);
            in = echo_in[i] + echo_throw * 0.5f * (l[i] + r[i]) + echo_lp * (0.45f + 0.2f * echo_throw);
            echo_buf[echo_w] = to16(in);
            echo_w = (echo_w + 1u) & (ECHO_N - 1u);
            l[i] += d;
            r[i] += d;
            verb_in[i] += d * 0.15f;
        }
        if (fl_abs(echo_lp) < 1e-12f)
            echo_lp = 0.0f;
    }

    /* the reverb */
    for (i = 0; i < CH; i++) {
        float x = verb_in[i], y, a, b2, c, d2, s;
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
        rvd0 += 0.45f * (a - rvd0); rvd1 += 0.45f * (b2 - rvd1);     /* the highs die first */
        rvd2 += 0.45f * (c - rvd2); rvd3 += 0.45f * (d2 - rvd3);
        a = rvd0; b2 = rvd1; c = rvd2; d2 = rvd3;
        s = 0.5f * (a + b2 + c + d2);
        rv0[rvi0] = x + 0.86f * (a - s);
        rv1[rvi1] = x + 0.86f * (b2 - s);
        rv2[rvi2] = x + 0.86f * (c - s);
        rv3[rvi3] = x + 0.86f * (d2 - s);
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

    /* ---- the punch-in effects ---- */
    {
        float beat_len = 60.0f * SRF / tempo_bpm;        /* samples a beat */
        int mode = fx.mode;
        float mix_to = mode >= 0 ? 1.0f : 0.0f;
        for (i = 0; i < CH; i++) {
            float x = 0.5f * (l[i] + r[i]), y = 0.0f, w = 1.0f;
            int frozen = mode >= FL_FX_STUT4 && mode <= FL_FX_STUT32;
            if (!frozen) {
                tape[fx.w] = to16(x);
                fx.w = (fx.w + 1u) & (TAPE_N - 1u);
            }
            if (mode >= 0 || fx.mix > 0.0005f) {
                if (mode >= 0) {
                    if (fx.seg_len == 0.0f) {            /* a new piece */
                        float n = mode == FL_FX_STUT4 ? beat_len : mode == FL_FX_STUT8 ? beat_len * 0.5f :
                                  mode == FL_FX_STUT16 ? beat_len * 0.25f : mode == FL_FX_STUT32 ? beat_len * 0.125f :
                                  beat_len;
                        while (n > (float)(TAPE_N - 256u))
                            n *= 0.5f;
                        fx.seg_len = n;
                        fx.seg = 0.0f;
                        if (frozen) {
                            fx.anchor = (float)fx.w - n;
                            fx.speed = 1.0f;
                        } else if (mode == FL_FX_HALF) {
                            fx.anchor = (float)fx.w;
                            fx.speed = 0.5f;
                        } else if (mode == FL_FX_DOUBLE) {
                            fx.anchor = (float)fx.w - n;
                            fx.speed = 2.0f;
                        } else if (mode == FL_FX_REVERSE) {
                            fx.anchor = (float)fx.w - 1.0f;
                            fx.speed = -1.0f;
                        } else {                         /* FL_FX_STOP: slows to nothing, once */
                            fx.anchor = (float)fx.w;
                            fx.speed = 1.0f;
                            fx.seg_len = 1e9f;
                        }
                    }
                    if (mode == FL_FX_STOP) {
                        fx.speed *= 0.99992f - 0.00006f * (1.0f - fx.speed);
                        fx.speed -= 0.000035f;
                        if (fx.speed < 0.0f)
                            fx.speed = 0.0f;
                        fx.anchor += fx.speed;
                        y = tape_at(fx.anchor) * (fx.speed > 0.25f ? 1.0f : fx.speed * 4.0f);
                    } else {
                        float pos = fx.anchor + fx.seg * fx.speed, edge;
                        y = tape_at(pos);
                        edge = fx.seg < fx.seg_len - fx.seg ? fx.seg : fx.seg_len - fx.seg;   /* fade each piece's ends */
                        if (edge < 96.0f)
                            w = edge * (1.0f / 96.0f);
                        y *= w;
                        fx.seg += 1.0f;
                        if (fx.seg >= fx.seg_len) {
                            fx.seg = 0.0f;
                            if (!frozen)
                                fx.seg_len = 0.0f;       /* the next piece starts from where the music is now */
                        }
                    }
                }
                fx.mix += (mix_to - fx.mix) * 0.02f;
                l[i] = l[i] * (1.0f - fx.mix) + y * fx.mix;
                r[i] = r[i] * (1.0f - fx.mix) + y * fx.mix;
            }
        }
        /* WOBBLE: the tape read a little late, the delay swaying */
        if ((fx.mask >> FL_FX_WOBBLE & 1u) || fx.wob > 0.001f) {
            float to = (fx.mask >> FL_FX_WOBBLE & 1u) ? 1.0f : 0.0f, wph = wob_ph;
            for (i = 0; i < CH; i++) {
                float dly, y;
                fx.wob += (to - fx.wob) * 0.002f;
                wph += 3.1f / SRF;
                if (wph >= 1.0f)
                    wph -= 1.0f;
                dly = 600.0f + 380.0f * sin01(wph) + 90.0f * sin01(wph * 3.7f);
                y = tape_at((float)fx.w - (float)(CH - i) - dly * fx.wob - 2.0f);
                l[i] = l[i] * (1.0f - fx.wob) + y * fx.wob;
                r[i] = r[i] * (1.0f - fx.wob) + y * fx.wob;
            }
            wob_ph = wph;
        }
        /* the two filters: they sweep while held and spring back */
        {
            int lp_on = (int)(fx.mask >> FL_FX_LOWPASS & 1u), hp_on = (int)(fx.mask >> FL_FX_HIPASS & 1u);
            fx.lp += ((lp_on ? 52.0f : 135.0f) - fx.lp) * (lp_on ? 0.004f : 0.03f);
            fx.hp += ((hp_on ? 98.0f : 0.0f) - fx.hp) * (hp_on ? 0.004f : 0.03f);
            if (fx.lp < 133.0f) {
                float gg = tan_pi(fl_clamp(pitch_hz(fl_clamp(fx.lp, 20.0f, 126.0f)), 30.0f, 15000.0f) * (1.0f / SRF));
                float k = 0.55f, a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
                int c;
                for (c = 0; c < 2; c++) {
                    float *s = c ? r : l, ic1 = fx.lic1[c], ic2 = fx.lic2[c];
                    for (i = 0; i < CH; i++) {
                        float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                        ic1 = v1 + v1 - ic1;
                        ic2 = v2 + v2 - ic2;
                        s[i] = v2;
                    }
                    fx.lic1[c] = fl_abs(ic1) < 1e-12f ? 0.0f : ic1;
                    fx.lic2[c] = fl_abs(ic2) < 1e-12f ? 0.0f : ic2;
                }
            }
            if (fx.hp > 2.0f) {
                float gg = tan_pi(fl_clamp(pitch_hz(fl_clamp(fx.hp, 4.0f, 126.0f)), 10.0f, 15000.0f) * (1.0f / SRF));
                float k = 0.6f, a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
                int c;
                for (c = 0; c < 2; c++) {
                    float *s = c ? r : l, ic1 = fx.hic1[c], ic2 = fx.hic2[c];
                    for (i = 0; i < CH; i++) {
                        float v3 = s[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                        ic1 = v1 + v1 - ic1;
                        ic2 = v2 + v2 - ic2;
                        s[i] = s[i] - k * v1 - v2;
                    }
                    fx.hic1[c] = fl_abs(ic1) < 1e-12f ? 0.0f : ic1;
                    fx.hic2[c] = fl_abs(ic2) < 1e-12f ? 0.0f : ic2;
                }
            }
        }
        if (fx.mask >> FL_FX_CRUSH & 1u)
            for (i = 0; i < CH; i++) {
                if (--fx.hold_n <= 0) {
                    fx.hold_n = 6;
                    fx.hold[0] = (float)(int32_t)(l[i] * 12.0f + (l[i] < 0.0f ? -0.5f : 0.5f)) * (1.0f / 12.0f);
                    fx.hold[1] = (float)(int32_t)(r[i] * 12.0f + (r[i] < 0.0f ? -0.5f : 0.5f)) * (1.0f / 12.0f);
                }
                l[i] = fx.hold[0];
                r[i] = fx.hold[1];
            }
        if (fx.mask >> FL_FX_ROBOT & 1u)
            for (i = 0; i < CH; i++) {
                float m;
                fx.robot += 233.0f / SRF;
                if (fx.robot >= 1.0f)
                    fx.robot -= 1.0f;
                m = 0.15f + 0.85f * sin01(fx.robot);
                l[i] *= m;
                r[i] *= m;
            }
        {
            int gate_on = (int)(fx.mask >> FL_FX_GATE & 1u), pump_on = (int)(fx.mask >> FL_FX_PUMP & 1u);
            float bp = beat_pos;
            for (i = 0; i < CH; i++) {
                float g = 1.0f, t;
                bp += beat_inc;
                if (bp >= 1.0f)
                    bp -= 1.0f;
                if (gate_on) {
                    t = bp * 4.0f;
                    t -= (float)(int32_t)t;
                    g = t < 0.5f ? 1.0f : 0.0f;
                }
                fx.gate += (g - fx.gate) * 0.06f;
                g = 1.0f;
                if (pump_on) {
                    t = bp * 1.7f;
                    g = t > 1.0f ? 1.0f : t * t;
                }
                fx.pump += (g - fx.pump) * 0.03f;
                if (fx.gate < 0.999f || fx.pump < 0.999f) {
                    l[i] *= fx.gate * fx.pump;
                    r[i] *= fx.gate * fx.pump;
                }
            }
            beat_pos = bp;
        }
    }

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
