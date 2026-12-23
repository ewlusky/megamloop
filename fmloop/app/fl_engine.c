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
#define BUSY 14                          /* this many synth voices sounding, and a let-go FM voice ends sooner (at
                                            -48 dB as heard, under a band that hides it): the worst chunk's cost */
static int voices_busy;

/* ------------------------------------------------------------------ maths --- */
static float sin_tab[1025];
static float note_hz[128];
static uint32_t rng_state = 0x1234567u;

static inline FL_SND_RAM float fl_abs(float x) { return x < 0.0f ? -x : x; }
static inline FL_SND_RAM float fl_rsqrt(float x)   /* 1 / sqrt(x), x > 0: the bit trick and two Newton steps */
{
    union { float f; uint32_t u; } c;
    float y;
    c.f = x;
    c.u = 0x5f3759dfu - (c.u >> 1);
    y = c.f;
    y = y * (1.5f - 0.5f * x * y * y);
    return y * (1.5f - 0.5f * x * y * y);
}
static inline FL_SND_RAM float fl_sqrt(float x) { return x > 1e-12f ? x * fl_rsqrt(x) : 0.0f; }
static inline FL_SND_INL float fl_clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline FL_SND_INL uint32_t rng(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state; }

/* sin(2 pi x), x in cycles, any sign up to a few thousand */
static inline FL_SND_RAM float sin01(float x)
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
/* the same for the FM operators, quicker: x from -64 up (a phase that runs on a while, plus what bends it), one
 * conversion where sin01 has two (an offset that leaves eight bits of the step to smooth between) */
static inline FL_SND_RAM float sin_op(float x)
{
    float f = x * 1024.0f + 65536.0f;
    int32_t i = (int32_t)f;
    f -= (float)i;
    i &= 1023;
    return sin_tab[i] + f * (sin_tab[i + 1] - sin_tab[i]);
}

/* e^-x for x >= 0, to about 1e-6: a series for small x, squared up for the rest */
static FL_SND_INL float exp_neg(float x)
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
static FL_SND_RAM float coef(float t, float rate)
{
    if (t < 0.0002f)
        return 0.0f;
    return exp_neg(1.0f / (t * rate));
}
/* 2^(x / 12): x in semitones, -128 .. 128 */
static FL_SND_INL float semi_ratio(float x)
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
static FL_SND_RAM float pitch_hz(float p)           /* a MIDI note with a fraction, in Hz */
{
    int32_t n;
    float f;
    p = fl_clamp(p, 0.0f, 126.9f);
    n = (int32_t)p;
    f = p - (float)n;
    return note_hz[n] * (1.0f + f * (0.057762265f + f * (0.0016682f + f * 0.0000321f)));
}
static inline FL_SND_RAM float soft(float x)        /* a soft limit: straight near 0, never past +-1 */
{
    float x2;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    if (x < 1e-12f && x > -1e-12f) return x;   /* (2.0) what it would give anyway, without squaring a value so small it
                                                 * makes a denormal: the room's 1e-18 floor reaches here) */
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline FL_SND_RAM float tan_pi(float x)      /* tan(pi x) for x up to 0.36 (16 kHz), Pade: within 0.3 % */
{
    float y = 3.14159265f * x, y2 = y * y;
    return y * (15.0f - y2) / (15.0f - 6.0f * y2);
}

/* ---------------------------------------------------------------- patches --- */
enum { W_PULSE, W_SAW, W_TRI, W_TRI4, W_SINE, W_FM, W_OPN, W_WAVE };
/* W_OPN: the Mega Drive's chip, the YM2612. Four operators (sine waves that bend each other's phase) in one of its
 * eight algorithms, the first fed back into itself, each with its own envelope: an attack, a first decay down to the
 * sustain level, a second decay, a release, each counted in the chip's own rates (0..31), faster on higher notes as
 * KS says. A patch is FL_OPN_BYTES bytes: the algorithm, the feedback, then for each operator its multiple, detune
 * (+3), total level, AR, D1R, D2R, RR, SL and KS, as the chip has them. The Mega Synthesis patches Evan found
 * (tools/megasyn.py) are in fl_megasyn.h. */
#define FL_OPN_BYTES 38
enum { O_MUL, O_DT, O_TL, O_AR, O_D1R, O_D2R, O_RR, O_SL, O_KS, O_N };
enum { F_OFF, F_LP, F_HP, F_BP };
/* What a knob does. Each sound names four of these, its own (Evan's rule: no two of a sound's knobs do one thing), so
 * the four knobs of a lead are not the four of the next lead. A knob sets a value outright; where it starts for a
 * sound is worked out from that sound's own value, so a sound untouched sounds as it was made. */
enum { KR_WIDTH, KR_BLEND, KR_SUB, KR_CUTOFF, KR_RESO, KR_BITE, KR_FM, KR_FEEDBACK, KR_HARMONIC, KR_DETUNE,
       KR_LENGTH, KR_ATTACK, KR_RELEASE, KR_VIBRATO, KR_VIBWAIT, KR_TREMOLO, KR_GLIDE, KR_ECHO, KR_ROOM, KR_DRIVE,
       KR_MOTION, KR_SWEEP, KR_ARP, KR_SPEED, KR_PWM, KR_BITS, KR_TONE, KR_PITCH, KR_SNAP, KR_SLIDE, KR_BRIGHT,
       KR_PUNCH, KR_PLUCK, KR_FAT, KR_LFO, KR_GRIT, KR_TIMBRE, KR_WEIGHT, KR_CRUNCH, KR_BREATH, KR_VARY, KR_SHAPE, KR_RATE, KR_N };
static const char *const KR_NAME[KR_N] = {
    "WIDTH", "BLEND", "SUB", "CUTOFF", "RESO", "BITE", "FM", "FEEDBACK", "HARMONIC", "DETUNE",
    "LENGTH", "ATTACK", "RELEASE", "VIBRATO", "VIB WAIT", "TREMOLO", "GLIDE", "ECHO", "ROOM", "DRIVE",
    "MOTION", "SWEEP", "ARP", "SPEED", "PWM", "BITS", "TONE", "PITCH", "SNAP", "SLIDE", "BRIGHT",
    "PUNCH", "PLUCK", "FAT", "CHIP LFO", "GRIT", "TIMBRE", "WEIGHT", "CRUNCH", "BREATH", "VARY", "SHAPE", "RATE"};
static const char *const KR_WHAT[KR_N] = {
    "the pulse's width: thin and nasal to a round square", "the second wave mixed in", "the octave below mixed in",
    "the filter: dark to bright", "the filter's ring", "how far the filter opens on each note",
    "how hard the FM bites: soft to brassy and bright", "the FM wave fed back into itself: smooth to buzzing",
    "the FM's second wave, in whole steps: a half to seven times", "the second wave against the first: wider",
    "short to long", "how slowly a note swells in", "how long a note rings after it is let go",
    "the late vibrato: deeper as it turns, past halfway a tremolo joins in, at the end a wide, fast warble", "how long before the vibrato arrives",
    "the level wobbling, late as the vibrato", "how slowly a note slides to the next", "the echo, in time with the tempo",
    "the room around it", "clean to growling", "still to swirling, at the end a spinning speaker", "each note starts below or above and drops into place",
    "a chip arpeggio on each note: off, octave, fifth, major, minor, power, sus, trill", "the arpeggio's speed",
    "the pulse's width swaying", "fewer bits: grittier", "dark to bright", "the kit tuned down or up",
    "the drums' rattle against their tone",
    "how a note slides: off, a scoop up into every note, a slide only when notes overlap, the same in half steps, a "
    "fall when let go, or a slide into every note",
    "the operators that bend the sound: softer to brighter",
    "the attack: each note starts with a snap of pitch and level, from soft to a kick-drum thump (drums: the hits "
    "stand out of the ring)",
    "how the FM's brightness moves: held steady, as made, then snapping shut after each attack "
    "(a sound already held: as made at the left)",
    "the operators pulled apart in pitch: pure, as made, then wide and beating like a chorus "
    "(a sound already pure: as made at the left)",
    "the chip's own LFO, as the Mega Drive's: a vibrato that grows, then a wobbling tone, then a fast growl",
    "the Mega Drive's DAC: clean as a later model, the first model's crunch on quiet notes, then fewer bits",
    "the bending operator's multiple, a whole step at a time: hollow, as made, then bell and metal",
    "a sine under the note: light to heavy, at the end an octave down",
    "the kit through an old sampler: its rate and its bits come down",
    "air in the tone, as a flute's or a bow's: a breath, a chiff at each start, at the end mostly wind",
    "each note a little different, as played by hand: its pitch, brightness, level and length roll each time",
    "the wave channel's shape, 32 steps of 4 bits: saw, square, sine, triangle, hump, hollow, octave, buzz",
    "the NES delta channel's rate: its fastest, smooth, down to its slowest, a gritty slur"};
/* the slides (SLIDE): OFF; SCOOP, every note starts two half steps below and rises into place; LEGATO, a note played
 * while the last is still held slides to it, one after a gap starts clean (the TB-303's slide, a mono synth's
 * fingered glide); STEPS, the same slide but in half steps, a quick chromatic run (as the PO-128's glide); FALL, a
 * note let go falls away in half steps (the PO-128's glide held on a release); ALWAYS, every note slides from the
 * last one at a steady pace, so a wide leap takes longer (an analogue portamento at a constant rate) */
enum { SL_OFF, SL_SCOOP, SL_LEGATO, SL_STEPS, SL_FALL, SL_ALWAYS, SL_N, SL_OLD = 255 };
static const char *const SLIDE_NAME[SL_N] = {"OFF", "SCOOP", "LEGATO", "STEPS", "FALL", "ALWAYS"};
#define SLIDE(x) (1 + SL_##x)
static const char *const ARP_NAME[8] = {"OFF", "OCTAVE", "FIFTH", "MAJOR", "MINOR", "POWER", "SUS", "TRILL"};
static const int8_t ARPS[8][4] = {{0, 0, 0, 0}, {0, 12, 0, 12}, {0, 7, 0, 7}, {0, 4, 7, 12}, {0, 3, 7, 12},
                                  {0, 7, 12, 7}, {0, 5, 7, 12}, {0, 2, 0, 2}};
static const char *const TMUL_NAME[13] = {"X 1/2", "X 1", "X 2", "X 3", "X 4", "X 5", "X 6", "X 7", "X 8", "X 9",
                                          "X 10", "X 12", "X 14"};
/* the NES delta channel's sixteen rates (NTSC), Hz */
static const float DPCM_HZ[16] = {4181.7f, 4709.9f, 5264.0f, 5593.0f, 6257.9f, 7046.4f, 7919.4f, 8363.4f, 9419.9f,
                                  11186.1f, 12604.0f, 13982.6f, 16884.6f, 21306.8f, 24857.9f, 33143.9f};
static const float TMUL[13] = {0.5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14};
/* W_WAVE: the Game Boy's wave channel, 32 steps of 4 bits (SHAPE picks one): each played as it is, stepped, its mean
 * taken out and its level matched to the saw's */
static const char *const SHAPE_NAME[8] = {"SAW", "SQUARE", "SINE", "TRIANGLE", "HUMP", "HOLLOW", "OCTAVE", "BUZZ"};
static const uint8_t WAVES[8][32] = {
    {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15},
    {15, 15, 15, 15, 15, 15, 15, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {8, 9, 10, 12, 13, 14, 14, 15, 15, 15, 14, 14, 13, 12, 10, 9, 8, 6, 5, 3, 2, 1, 1, 0, 0, 0, 1, 1, 2, 3, 5, 6},
    {15, 14, 13, 12, 11, 10, 9, 8, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14},
    {0, 3, 6, 8, 11, 12, 14, 15, 15, 15, 14, 12, 11, 8, 6, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {8, 10, 12, 13, 14, 15, 15, 14, 13, 12, 11, 10, 9, 8, 8, 8, 8, 7, 7, 7, 6, 5, 4, 3, 2, 1, 0, 0, 1, 2, 3, 5},
    {0, 1, 1, 2, 3, 4, 4, 5, 6, 7, 7, 8, 9, 10, 10, 11, 4, 5, 5, 6, 7, 8, 8, 9, 10, 11, 11, 12, 13, 14, 14, 15},
    {8, 12, 15, 15, 13, 12, 11, 12, 12, 12, 11, 12, 13, 15, 15, 12, 8, 3, 0, 0, 2, 3, 4, 3, 3, 3, 4, 3, 2, 0, 0, 3},
};
static const float WAVE_MEAN[8] = {7.50000f, 3.75000f, 7.53125f, 7.53125f, 4.78125f, 7.53125f, 7.50000f, 7.53125f};
static const float WAVE_GAIN[8] = {0.13333f, 0.09463f, 0.11513f, 0.14589f, 0.10563f, 0.13617f, 0.15487f, 0.11564f};
static const char *const HARM_NAME[8] = {"X 1/2", "X 1", "X 3/2", "X 2", "X 3", "X 7/2", "X 4", "X 7"};
static const float HARM[8] = {0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 3.5f, 4.0f, 7.0f};

typedef struct {
    const char *name;
    uint8_t wa, wb;                      /* the two oscillators' waves (W_FM: b modulates a) */
    float pw;                            /* pulse width of a (b: the same) */
    float pw0, pw_t;                     /* a duty sweep: the width it starts at, the seconds it takes to settle (0 none) */
    float ratio;                         /* b's frequency over a's */
    float detune;                        /* b's detune, cents */
    float mix;                           /* b's level, a's is 1 */
    float fm, fm_dec;                    /* FM: index in radians, the seconds it takes to die (0: it stays) */
    float fb;                            /* FM: the modulator fed back into itself, in cycles (as the Mega Drive's) */
    uint8_t fm_env;                      /* FM: the index follows the level (a brass: brighter as it swells) */
    const uint8_t *opn;                  /* W_OPN: the chip's patch (FL_OPN_BYTES) */
    uint8_t slide;                       /* how a note slides: SLIDE(x); 0 the old way (see part_slide) */
    float pwm_rate, pwm_depth;
    float att, dec, sus, rel;            /* seconds, level, seconds */
    uint8_t steps;                       /* the envelope in sixteen steps, as a console's volume register */
    uint8_t filt;
    float cut, reso, fenv, fdec, ktrack; /* cutoff as a note number, 0..1, semitones of envelope, its seconds, 0..1 */
    float vib_rate, vib, vib_delay, trem;/* Hz, semitones, seconds before it arrives; the level's wobble */
    float glide;                         /* seconds */
    float sweep, sweep_t;                /* a pitch sweep at the start: semitones, seconds */
    uint8_t arp;                         /* a chip arpeggio: ARPS[] (0 none) */
    float arp_rate;
    float echo, verb, drive, chorus, crush;   /* the sends and the part's own treatment */
    float level;
    uint8_t kr[FL_NKNOB];                /* what the four knobs do: KR_* */
    /* (from 1.9) */
    float punch;                         /* PUNCH as made: 0..1 */
    float wob;                           /* WOBBLE as made (the games' own chip vibrato): 0..1 */
    float sub;                           /* WEIGHT as made: the sine an octave below, 0..1 */
    float pres;                          /* bass: the harmonics that let a small speaker hear it (0: the part's own) */
    float grit;                          /* GRIT as made: 0 clean, 1/3 the first model's DAC */
    float breath;                        /* BREATH as made: 0..1 */
    float shape;                         /* W_WAVE: its shape as made, 0..7 */
    float dpcm;                          /* the NES delta channel's rate as made, Hz (0: none) */
} fl_patch;

#define K4(a, b, c, d) {KR_##a, KR_##b, KR_##c, KR_##d}
#include "fl_megasyn.h"                  /* the Mega Drive sounds (Mega Synthesis), each list's last ten */
static const fl_patch LEADS[] = {
    /* as the PO-128's lead: a plain pulse that holds, the vibrato a little over half a second in, quick to come and
     * about 5.7 times a second, 0.42 of a half step each way (measured off a recording); a slide only between notes
     * held together */
    {.name = "HERO", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.25f, .ratio = 1, .slide = SLIDE(LEGATO),
     .att = 0.002f, .dec = 0.30f, .sus = 1.0f, .rel = 0.05f, .steps = 1, .vib_rate = 5.7f, .vib = 0.42f, .vib_delay = 0.55f,
     .glide = 0.045f, .echo = 0.10f, .verb = 0.06f, .level = 0.198f, .kr = K4(VIBWAIT, VIBRATO, SLIDE, WIDTH)},
    {.name = "SWEEP", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.30f, .ratio = 1, .pwm_rate = 0.9f, .pwm_depth = 0.20f,
     .att = 0.002f, .dec = 0.40f, .sus = 0.80f, .rel = 0.08f, .steps = 1, .vib_rate = 6.0f, .vib = 0.32f, .vib_delay = 0.22f,
     .glide = 0.036f, .echo = 0.15f, .verb = 0.08f, .level = 0.192f, .kr = K4(PWM, VIBRATO, VIBWAIT, PUNCH)},
    {.name = "SQUARE", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.50f, .ratio = 1,
     .att = 0.002f, .dec = 0.25f, .sus = 0.70f, .rel = 0.05f, .steps = 1, .vib_rate = 6.5f, .vib = 0.36f, .vib_delay = 0.18f,
     .glide = 0.036f, .echo = 0.1125f, .verb = 0.075f, .level = 0.195f, .kr = K4(WIDTH, VIBRATO, GLIDE, BITS)},
    /* (2.5, FM-1: the pulse a fifth narrower, so that BLEND has further to go from the triangle: its knob did 3.0 dB
     * end to end, at the floor of what is heard, and 3.6 now; as made, nine parts triangle, it sounds the same) */
    {.name = "BLEND", .wa = W_PULSE, .wb = W_TRI, .pw = 0.20f, .ratio = 1, .mix = 0.9f,
     .att = 0.003f, .dec = 0.35f, .sus = 0.80f, .rel = 0.07f, .steps = 1, .vib_rate = 6.2f, .vib = 0.36f, .vib_delay = 0.20f,
     .glide = 0.025f, .echo = 0.15f, .verb = 0.08f, .level = 0.225f, .kr = K4(BLEND, VIBRATO, SLIDE, PUNCH)},
    {.name = "TRIANGLE", .wa = W_TRI, .wb = W_PULSE, .pw = 0.25f, .ratio = 2,
     .att = 0.004f, .dec = 0.40f, .sus = 0.90f, .rel = 0.08f, .vib_rate = 6.0f, .vib = 0.36f, .vib_delay = 0.18f,
     .glide = 0.036f, .echo = 0.1875f, .verb = 0.085f, .level = 0.272f, .kr = K4(VIBRATO, GLIDE, ATTACK, PUNCH)},
    {.name = "FOUR BIT", .wa = W_TRI4, .wb = W_PULSE, .pw = 0.12f, .ratio = 2,
     .att = 0.001f, .dec = 0.20f, .sus = 1.00f, .rel = 0.03f, .vib_rate = 6.5f, .vib = 0.32f, .vib_delay = 0.20f,
     .glide = 0.025f, .arp_rate = 30, .echo = 0.09f, .verb = 0.072f, .level = 0.256f, .kr = K4(BITS, VIBRATO, SWEEP, ARP)},
    {.name = "ARPY", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.12f, .ratio = 1,
     .att = 0.001f, .dec = 0.25f, .sus = 0.70f, .rel = 0.06f, .steps = 1, .vib_rate = 5.8f, .vib_delay = 0.25f,
     .arp = 5, .arp_rate = 22, .echo = 0.1875f, .verb = 0.085f, .level = 0.320f, .kr = K4(ARP, SPEED, WIDTH, LENGTH)},
    {.name = "ECHOES", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.50f, .ratio = 1,
     .att = 0.001f, .dec = 0.14f, .sus = 0.25f, .rel = 0.10f, .steps = 1, .vib_rate = 5.8f, .vib = 0.10f, .vib_delay = 0.20f,
     .echo = 0.45f, .verb = 0.12f, .level = 0.211f, .kr = K4(WIDTH, RELEASE, VIBRATO, SLIDE)},
    {.name = "SAWTOOTH", .wa = W_SAW, .wb = W_SAW, .pw = 0.5f, .ratio = 1, .detune = 9, .mix = 0.8f,
     .att = 0.004f, .dec = 0.50f, .sus = 0.70f, .rel = 0.12f, .filt = F_LP, .cut = 86, .reso = 0.25f, .fenv = 18,
     .fdec = 0.35f, .ktrack = 0.5f, .vib_rate = 5.5f, .vib = 0.20f, .vib_delay = 0.28f,
     .glide = 0.036f, .echo = 0.1875f, .verb = 0.085f, .level = 0.324f, .kr = K4(CUTOFF, RESO, GLIDE, BITE)},
    {.name = "BELL", .wa = W_FM, .wb = W_SINE, .pw = 0.5f, .ratio = 3.5f, .fm = 2.6f, .fm_dec = 0.9f,
     .att = 0.001f, .dec = 1.40f, .sus = 0.0f, .rel = 0.50f, .vib_rate = 5.0f, .vib_delay = 0.30f,
     .echo = 0.2625f, .verb = 0.095f, .level = 0.270f, .kr = K4(FM, HARMONIC, RELEASE, PLUCK)},
    {.name = "WHISTLE", .wa = W_SINE, .wb = W_SINE, .pw = 0.5f, .ratio = 2, .mix = 0.06f,
     .att = 0.025f, .dec = 0.30f, .sus = 0.85f, .rel = 0.10f, .vib_rate = 6.2f, .vib = 0.54f, .vib_delay = 0.14f,
     .glide = 0.049f, .echo = 0.225f, .verb = 0.09f, .level = 0.272f, .kr = K4(VIBRATO, ATTACK, BREATH, BLEND)},
    {.name = "ZAPPER", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.33f, .ratio = 1,
     .att = 0.001f, .dec = 0.20f, .sus = 0.65f, .rel = 0.05f, .steps = 1, .vib_rate = 6.5f, .vib = 0.30f, .vib_delay = 0.20f,
     .sweep = 12, .sweep_t = 0.035f, .echo = 0.15f, .verb = 0.08f, .level = 0.213f, .kr = K4(SWEEP, WIDTH, LENGTH, BITS)},
    /* the Mega Drive's: two operators, the modulator fed back into itself */
    {.name = "FM BRASS", .wa = W_FM, .wb = W_SINE, .ratio = 1, .fm = 2.8f, .fb = 0.10f, .fm_env = 1,
     .att = 0.035f, .dec = 0.60f, .sus = 0.80f, .rel = 0.12f, .vib_rate = 5.5f, .vib = 0.28f, .vib_delay = 0.30f,
     .glide = 0.03f, .echo = 0.12f, .verb = 0.10f, .level = 0.331f, .kr = K4(FM, FEEDBACK, VIBRATO, GLIDE)},
    {.name = "SEGA LEAD", .wa = W_FM, .wb = W_SINE, .ratio = 1, .fm = 1.4f, .fb = 0.22f,
     .att = 0.002f, .dec = 0.40f, .sus = 0.75f, .rel = 0.08f, .vib_rate = 6.0f, .vib = 0.30f, .vib_delay = 0.22f,
     .glide = 0.02f, .echo = 0.20f, .verb = 0.09f, .level = 0.265f, .kr = K4(FEEDBACK, FM, VIBRATO, PLUCK)},
    {.name = "SUPER", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.25f, .ratio = 1, .detune = 16, .mix = 1.0f,
     .att = 0.002f, .dec = 0.35f, .sus = 0.80f, .rel = 0.10f, .vib_rate = 5.8f, .vib = 0.25f, .vib_delay = 0.25f,
     .glide = 0.03f, .echo = 0.15f, .verb = 0.14f, .level = 0.209f, .kr = K4(DETUNE, WIDTH, GLIDE, LFO)},
    FL_MEGASYN_LEADS
};
static const fl_patch BASSES[] = {
    {.name = "TRI BASS", .wa = W_TRI4, .wb = W_PULSE, .pw = 0.25f, .ratio = 2,
     .att = 0.001f, .dec = 1.00f, .sus = 1.00f, .rel = 0.04f, .vib_rate = 5, .pres = 1.83f, .level = 0.394f, .kr = K4(PUNCH, GLIDE, DRIVE, BITS)},
    {.name = "PULSE BASS", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.25f, .ratio = 1,
     .att = 0.001f, .dec = 0.30f, .sus = 0.55f, .rel = 0.04f, .steps = 1, .vib_rate = 5, .level = 0.399f,
     .kr = K4(WIDTH, LENGTH, PWM, DRIVE)},
    {.name = "SUB", .wa = W_SINE, .wb = W_TRI, .pw = 0.5f, .ratio = 2, .mix = 0.25f,
     .att = 0.004f, .dec = 0.80f, .sus = 0.90f, .rel = 0.06f, .vib_rate = 5, .drive = 0.10f, .pres = 2.27f, .level = 0.383f,
     .kr = K4(BLEND, PUNCH, SLIDE, DRIVE)},
    {.name = "SAW BASS", .wa = W_SAW, .wb = W_PULSE, .pw = 0.5f, .ratio = 0.5f, .mix = 0.5f,
     .att = 0.002f, .dec = 0.60f, .sus = 0.70f, .rel = 0.06f, .filt = F_LP, .cut = 62, .reso = 0.30f, .fenv = 26,
     .fdec = 0.20f, .ktrack = 0.3f, .vib_rate = 5, .drive = 0.20f, .pres = 1.49f, .level = 0.358f, .kr = K4(CUTOFF, BITE, PUNCH, DRIVE)},
    {.name = "RUBBER", .wa = W_SAW, .wb = W_PULSE, .pw = 0.5f, .ratio = 1, .mix = 0.4f,
     .att = 0.002f, .dec = 0.40f, .sus = 0.60f, .rel = 0.05f, .filt = F_LP, .cut = 56, .reso = 0.55f, .fenv = 30,
     .fdec = 0.12f, .ktrack = 0.3f, .vib_rate = 5, .glide = 0.043f, .drive = 0.15f, .pres = 1.76f, .level = 0.331f,
     .kr = K4(CUTOFF, BITE, LENGTH, PUNCH)},
    {.name = "FM BASS", .wa = W_FM, .wb = W_SINE, .pw = 0.5f, .ratio = 1, .fm = 3.2f, .fm_dec = 0.12f,
     .att = 0.001f, .dec = 0.50f, .sus = 0.60f, .rel = 0.05f, .vib_rate = 5, .pres = 1.29f, .level = 0.499f, .kr = K4(FM, LENGTH, PLUCK, DRIVE)},
    {.name = "OCTAVE", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.50f, .ratio = 2, .mix = 0.5f,
     .att = 0.001f, .dec = 0.35f, .sus = 0.65f, .rel = 0.04f, .steps = 1, .vib_rate = 5, .pres = 0.33f, .level = 0.398f,
     .kr = K4(BLEND, WIDTH, LENGTH, SLIDE)},
    {.name = "PLUCK", .wa = W_PULSE, .wb = W_SAW, .pw = 0.30f, .ratio = 1, .detune = 5, .mix = 0.6f,
     .att = 0.001f, .dec = 0.35f, .sus = 0.0f, .rel = 0.10f, .filt = F_LP, .cut = 60, .reso = 0.35f, .fenv = 40,
     .fdec = 0.10f, .ktrack = 0.4f, .vib_rate = 5, .drive = 0.10f, .pres = 1.32f, .level = 0.358f, .kr = K4(CUTOFF, BITE, LENGTH, DRIVE)},
    /* (a song keeps a sound by its place in the list: new ones go at the end) */
    {.name = "SLAP", .wa = W_FM, .wb = W_SINE, .ratio = 1, .fm = 4.2f, .fm_dec = 0.07f, .fb = 0.18f,
     .att = 0.001f, .dec = 0.35f, .sus = 0.45f, .rel = 0.05f, .vib_rate = 5, .pres = 1.72f, .level = 0.522f, .kr = K4(FM, FEEDBACK, LENGTH, PUNCH)},
    {.name = "SEGA BASS", .wa = W_FM, .wb = W_SINE, .ratio = 1, .fm = 1.9f, .fm_dec = 0.30f, .fb = 0.30f,
     .att = 0.001f, .dec = 0.60f, .sus = 0.70f, .rel = 0.06f, .vib_rate = 5, .pres = 2.59f, .level = 0.466f, .kr = K4(HARMONIC, FEEDBACK, LENGTH, DRIVE)},
    {.name = "ZAP BASS", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.25f, .ratio = 1,
     .att = 0.001f, .dec = 0.30f, .sus = 0.50f, .rel = 0.04f, .steps = 1, .vib_rate = 5, .punch = 0.68f,
     .level = 0.313f, .kr = K4(PUNCH, WIDTH, LENGTH, DRIVE)},
    FL_MEGASYN_BASSES,
    /* (1.9) the 808's boom: a sine that drops an octave and more into place, a long decay, a little drive; notes held
     * over each other slide (the trap 808's glide) */
    {.name = "808 BOOM", .wa = W_SINE, .wb = W_SINE, .pw = 0.5f, .ratio = 1, .sweep = 14, .sweep_t = 0.045f,
     .att = 0.001f, .dec = 1.10f, .sus = 0.0f, .rel = 0.25f, .vib_rate = 5, .glide = 0.05f, .slide = SLIDE(LEGATO),
     .drive = 0.30f, .pres = 1.85f, .level = 0.211f, .kr = K4(SWEEP, LENGTH, DRIVE, SLIDE)},
    /* the reese: two saws a little apart, beating slowly, under a low-pass */
    {.name = "REESE", .wa = W_SAW, .wb = W_SAW, .pw = 0.5f, .ratio = 1, .detune = 22, .mix = 1.0f,
     .att = 0.004f, .dec = 0.50f, .sus = 0.90f, .rel = 0.08f, .filt = F_LP, .cut = 70, .reso = 0.20f, .fenv = 8,
     .fdec = 0.30f, .ktrack = 0.5f, .vib_rate = 5, .drive = 0.35f, .pres = 1.39f, .level = 0.341f, .kr = K4(DETUNE, CUTOFF, RESO, DRIVE)},
    /* the C64's: a pulse whose width sways, a resonant low-pass snapping shut, notes that slide when held over */
    {.name = "SID BASS", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.30f, .ratio = 1, .pwm_depth = 0.18f, .pwm_rate = 1.6f,
     .att = 0.001f, .dec = 0.40f, .sus = 0.70f, .rel = 0.05f, .filt = F_LP, .cut = 60, .reso = 0.55f, .fenv = 30,
     .fdec = 0.18f, .ktrack = 0.7f, .vib_rate = 5, .glide = 0.03f, .slide = SLIDE(LEGATO), .pres = 1.28f, .level = 0.287f,
     .kr = K4(PWM, CUTOFF, RESO, BITE)},
    /* the NES delta channel's bass (Sunsoft's, Batman's and Journey to Silius's): a dark saw through its 1-bit steps */
    {.name = "DPCM BASS", .wa = W_SAW, .wb = W_SAW, .pw = 0.5f, .ratio = 1,
     .att = 0.001f, .dec = 0.45f, .sus = 0.60f, .rel = 0.05f, .filt = F_LP, .cut = 76, .reso = 0.10f, .fenv = 12,
     .fdec = 0.10f, .ktrack = 0.6f, .vib_rate = 5, .dpcm = 24857.9f, .pres = 1.28f, .level = 0.555f, .kr = K4(RATE, LENGTH, PUNCH, DRIVE)},
    /* the Game Boy's wave channel: 32 steps of 4 bits, no envelope of its own */
    {.name = "WAVE BASS", .wa = W_WAVE, .wb = W_PULSE, .pw = 0.5f, .ratio = 1, .shape = 5,
     .att = 0.001f, .dec = 0.20f, .sus = 1.00f, .rel = 0.03f, .vib_rate = 5, .pres = 1.82f, .level = 0.448f,
     .kr = K4(SHAPE, LENGTH, PUNCH, VARY)}
};
static const fl_patch CHORDS[] = {
    {.name = "SOFT PAD", .wa = W_SAW, .wb = W_SAW, .pw = 0.5f, .ratio = 1, .detune = 12, .mix = 1.0f,
     .att = 0.22f, .dec = 1.20f, .sus = 0.80f, .rel = 0.30f, .filt = F_LP, .cut = 82, .reso = 0.10f, .fenv = 8, .fdec = 1.2f,
     .ktrack = 0.4f, .vib_rate = 5, .chorus = 0.60f, .verb = 0.36f, .level = 0.103f, .kr = K4(CUTOFF, ATTACK, MOTION, BREATH)},
    {.name = "PULSE PAD", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.32f, .ratio = 1, .detune = 9, .mix = 0.9f,
     .pwm_rate = 0.45f, .pwm_depth = 0.136f,
     .att = 0.10f, .dec = 1.00f, .sus = 0.80f, .rel = 0.25f, .filt = F_LP, .cut = 92, .reso = 0.10f, .fenv = 6, .fdec = 1.0f,
     .ktrack = 0.4f, .vib_rate = 5, .chorus = 0.45f, .verb = 0.32f, .level = 0.066f, .kr = K4(PWM, CUTOFF, MOTION, ATTACK)},
    {.name = "E PIANO", .wa = W_FM, .wb = W_SINE, .pw = 0.5f, .ratio = 1, .fm = 1.7f, .fm_dec = 0.55f,
     .att = 0.002f, .dec = 1.80f, .sus = 0.0f, .rel = 0.18f, .vib_rate = 5.5f, .chorus = 0.55f, .verb = 0.28f, .level = 0.119f,
     .kr = K4(FM, LENGTH, TREMOLO, PLUCK)},
    {.name = "ORGAN", .wa = W_SINE, .wb = W_TRI, .pw = 0.5f, .ratio = 2, .mix = 0.5f,
     .att = 0.006f, .dec = 0.30f, .sus = 1.00f, .rel = 0.07f, .vib_rate = 5, .chorus = 0.75f, .verb = 0.24f, .level = 0.096f,
     .kr = K4(BLEND, MOTION, DRIVE, LFO)},
    {.name = "GLASS", .wa = W_FM, .wb = W_SINE, .pw = 0.5f, .ratio = 2, .fm = 2.2f, .fm_dec = 1.3f,
     .att = 0.003f, .dec = 2.50f, .sus = 0.0f, .rel = 0.45f, .vib_rate = 5, .chorus = 0.40f, .verb = 0.48f, .level = 0.071f,
     .kr = K4(FM, HARMONIC, LENGTH, PLUCK)},
    {.name = "CHIP CHORD", .wa = W_PULSE, .wb = W_PULSE, .pw = 0.12f, .ratio = 1,
     .att = 0.002f, .dec = 0.45f, .sus = 0.55f, .rel = 0.10f, .steps = 1, .vib_rate = 5, .verb = 0.12f, .level = 0.117f,
     .kr = K4(WIDTH, LENGTH, BITS, ATTACK)},
    {.name = "STRINGS", .wa = W_SAW, .wb = W_SAW, .pw = 0.5f, .ratio = 1, .detune = 16, .mix = 1.0f,
     .att = 0.40f, .dec = 1.50f, .sus = 0.85f, .rel = 0.35f, .filt = F_LP, .cut = 92, .reso = 0.05f, .fenv = 4, .fdec = 1.5f,
     .ktrack = 0.5f, .vib_rate = 5, .chorus = 0.80f, .verb = 0.40f, .level = 0.082f, .kr = K4(ATTACK, CUTOFF, MOTION, LFO)},
    {.name = "PLUCKS", .wa = W_SAW, .wb = W_PULSE, .pw = 0.25f, .ratio = 1, .detune = 7, .mix = 0.7f,
     .att = 0.002f, .dec = 0.70f, .sus = 0.0f, .rel = 0.20f, .filt = F_LP, .cut = 72, .reso = 0.25f, .fenv = 30, .fdec = 0.22f,
     .ktrack = 0.4f, .vib_rate = 5, .chorus = 0.35f, .verb = 0.32f, .level = 0.144f, .kr = K4(CUTOFF, BITE, LENGTH, RESO)},
    {.name = "FM STAB", .wa = W_FM, .wb = W_SINE, .ratio = 1, .fm = 2.4f, .fb = 0.12f, .fm_env = 1,
     .att = 0.008f, .dec = 0.55f, .sus = 0.35f, .rel = 0.15f, .vib_rate = 5, .chorus = 0.30f, .verb = 0.30f, .level = 0.198f,
     .kr = K4(FM, FEEDBACK, LENGTH, PLUCK)},
    FL_MEGASYN_CHORDS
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
    float fmr, fmi;                      /* a second operator on the tone: its ratio, its index (0: none) */
} fl_drum;

static const fl_drum KIT_CHIP[FL_NDRUM] = {
    {"KICK", W_TRI, 190, 46, 0.045f, 0.16f, 0.385f, 0, 0, 0, 4000, 4000, 0, 0.008f, 0.096f, 0, 0, 0, 0, 0, 0},
    {"BOOM", W_SINE, 140, 38, 0.070f, 0.38f, 0.402f, 0, 0, 0, 3000, 3000, 0, 0.006f, 0.061f, 0, 0, 0, 0, 0, 0},
    {"SNARE", W_TRI, 240, 170, 0.030f, 0.07f, 0.121f, 0, 0, 0, 9000, 9000, 0, 0.130f, 0.193f, 600, 0, 0, 0, 0, 0},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 5200, 5200, 0, 0.110f, 0.229f, 900, 0, 3, 0, 0, 0},
    {"RIM", W_PULSE, 900, 820, 0.010f, 0.018f, 0.179f, 0, 0, 0, 7000, 7000, 0, 0.012f, 0.077f, 1500, 0, 0, 0, 0, 0},
    {"HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 22050, 22050, 0, 0.028f, 0.532f, 6000, 0, 0, 1, 0, 0},
    {"OPEN HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 22050, 22050, 0, 0.280f, 0.355f, 5500, 0, 0, 1, 0, 0},
    {"SHAKER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 14000, 14000, 0, 0.060f, 0.170f, 4000, 0.008f, 0, 0, 0, 0},
    {"LOW TOM", W_TRI, 130, 88, 0.090f, 0.22f, 0.307f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.034f, 0, 0, 0, 0, 0, 0},
    {"MID TOM", W_TRI, 185, 125, 0.090f, 0.20f, 0.317f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.035f, 0, 0, 0, 0, 0, 0},
    {"HIGH TOM", W_TRI, 250, 170, 0.080f, 0.18f, 0.308f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.034f, 0, 0, 0, 0, 0, 0},
    {"CRASH", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 20000, 20000, 0, 0.900f, 0.216f, 3500, 0, 0, 0, 0, 0},
    {"COWBELL", W_PULSE, 800, 800, 0, 0.14f, 0.145f, 0.675f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"ZAP", W_PULSE, 2400, 120, 0.090f, 0.16f, 0.220f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"COIN", W_PULSE, 988, 988, 0, 0.35f, 0.210f, 0, 0.07f, 1.3348f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"BLAST", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 9000, 500, 0.50f, 0.600f, 0.272f, 0, 0, 0, 0, 0, 0},
};
static const fl_drum KIT_SYNTH[FL_NDRUM] = {
    {"KICK", W_SINE, 120, 45, 0.050f, 0.50f, 0.410f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.075f, 0, 0, 0, 0, 0, 0},
    {"PUNCH", W_SINE, 200, 55, 0.030f, 0.20f, 0.324f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.074f, 0, 0, 0, 0, 0, 0},
    {"SNARE", W_SINE, 190, 170, 0.020f, 0.10f, 0.138f, 0, 0, 0, 16000, 16000, 0, 0.160f, 0.174f, 1200, 0, 0, 0, 0, 0},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 9000, 9000, 0, 0.160f, 0.233f, 1000, 0, 3, 0, 0, 0},
    {"RIM", W_SINE, 1700, 1600, 0.010f, 0.012f, 0.238f, 0, 0, 0, 9000, 9000, 0, 0.008f, 0.068f, 2000, 0, 0, 0, 0, 0},
    {"HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.035f, 1.544f, 8000, 0, 0, 1, 0, 0},
    {"OPEN HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.320f, 1.536f, 7500, 0, 0, 1, 0, 0},
    {"MARACA", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.040f, 0.492f, 6000, 0.004f, 0, 0, 0, 0},
    {"LOW TOM", W_SINE, 95, 70, 0.090f, 0.30f, 0.322f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"MID TOM", W_SINE, 135, 100, 0.090f, 0.28f, 0.315f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HIGH TOM", W_SINE, 190, 145, 0.080f, 0.25f, 0.307f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"CYMBAL", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 1.100f, 0.347f, 5000, 0, 0, 0, 0, 0},
    {"COWBELL", W_PULSE, 800, 800, 0, 0.20f, 0.148f, 0.675f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"LASER", W_SINE, 3000, 200, 0.110f, 0.18f, 0.217f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"BLIP", W_SINE, 1760, 1760, 0, 0.08f, 0.220f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"RISER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 600, 14000, 0.40f, 0.450f, 0.251f, 0, 0, 0, 0, 0, 0},
};
/* the Mega Drive's drums: the tones are two operators (a click on the kick, metal on the hats and the crash) */
static const fl_drum KIT_FM[FL_NDRUM] = {
    {"KICK", W_SINE, 165, 42, 0.045f, 0.36f, 0.429f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.054f, 0, 0, 0, 0, 1.0f, 2.4f},
    {"PUNCH", W_SINE, 230, 60, 0.028f, 0.18f, 0.360f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.065f, 0, 0, 0, 0, 1.0f, 1.2f},
    {"SNARE", W_SINE, 210, 180, 0.020f, 0.09f, 0.149f, 0, 0, 0, 12000, 12000, 0, 0.140f, 0.191f, 1000, 0, 0, 0, 1.6f, 1.6f},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 7000, 7000, 0, 0.130f, 0.232f, 950, 0, 3, 0, 0, 0},
    {"RIM", W_SINE, 1250, 1200, 0.010f, 0.025f, 0.241f, 0, 0, 0, 9000, 9000, 0, 0.006f, 0.063f, 2000, 0, 0, 0, 2.3f, 1.1f},
    {"HAT", W_SINE, 3300, 3300, 0, 0.030f, 0.147f, 0, 0, 0, 30000, 30000, 0, 0.022f, 0.147f, 7000, 0, 0, 1, 1.4142f, 3.2f},
    {"OPEN HAT", W_SINE, 3300, 3300, 0, 0.240f, 0.136f, 0, 0, 0, 30000, 30000, 0, 0.200f, 0.150f, 7000, 0, 0, 1, 1.4142f, 3.2f},
    {"SHAKER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 16000, 16000, 0, 0.055f, 0.215f, 4500, 0.010f, 0, 0, 0, 0},
    {"LOW TOM", W_SINE, 120, 85, 0.090f, 0.26f, 0.295f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.5f, 0.9f},
    {"MID TOM", W_SINE, 170, 120, 0.090f, 0.24f, 0.295f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.5f, 0.9f},
    {"HIGH TOM", W_SINE, 235, 165, 0.080f, 0.22f, 0.319f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.5f, 0.9f},
    {"CRASH", W_SINE, 2400, 2300, 0.30f, 0.90f, 0.111f, 0, 0, 0, 22000, 22000, 0, 0.700f, 0.111f, 4000, 0, 0, 0, 1.43f, 4.5f},
    {"COWBELL", W_PULSE, 800, 800, 0, 0.16f, 0.142f, 0.675f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"STAB", W_SINE, 440, 440, 0, 0.30f, 0.238f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.0f, 3.0f},
    {"BELL", W_SINE, 1046, 1046, 0, 0.55f, 0.205f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.5f, 2.0f},
    {"ZAP", W_PULSE, 2400, 120, 0.090f, 0.16f, 0.261f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};
/* (1.9) a tabla and its company: the bayan's bending GE, the dayan's ringing NA, TIT, TE and TUN, dhol and dholak,
 * ghungroo bells, manjira cymbals, a gong (the slots keep their jobs: KICK is GE, SNARE is NA, the toms are drums) */
static const fl_drum KIT_TABLA[FL_NDRUM] = {
    {"GE", W_SINE, 82, 118, 0.10f, 0.45f, 0.409f, 0, 0, 0, 3000, 3000, 0, 0.006f, 0.049f, 200, 0, 0, 0, 0, 0},
    {"KE", W_SINE, 150, 95, 0.012f, 0.05f, 0.311f, 0, 0, 0, 6000, 6000, 0, 0.010f, 0.094f, 500, 0, 0, 0, 0, 0},
    {"NA", W_SINE, 523, 523, 0, 0.30f, 0.247f, 0, 0, 0, 9000, 9000, 0, 0.008f, 0.163f, 2500, 0, 0, 0, 2.0f, 1.1f},
    {"TIT", W_SINE, 740, 700, 0.010f, 0.05f, 0.245f, 0, 0, 0, 12000, 12000, 0, 0.012f, 0.204f, 3000, 0, 0, 0, 1.5f, 1.8f},
    {"TE", W_SINE, 392, 370, 0.010f, 0.07f, 0.194f, 0, 0, 0, 7000, 7000, 0, 0.010f, 0.065f, 1500, 0, 0, 0, 1.0f, 0.6f},
    {"GHUNGROO", W_SINE, 5200, 5200, 0, 0.05f, 0.110f, 0, 0, 0, 30000, 30000, 0, 0.050f, 0.655f, 7000, 0.003f, 2, 1, 1.41f, 2.5f},
    {"MANJIRA", W_SINE, 2960, 2960, 0, 0.90f, 0.102f, 0, 0, 0, 24000, 24000, 0, 0.400f, 0.082f, 5000, 0, 0, 1, 2.76f, 1.8f},
    {"SHAKER", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 15000, 15000, 0, 0.070f, 0.157f, 4500, 0.010f, 0, 0, 0, 0},
    {"DHOL", W_SINE, 95, 72, 0.060f, 0.35f, 0.241f, 0, 0, 0, 4000, 4000, 0, 0.025f, 0.073f, 300, 0, 0, 0, 0, 0},
    {"DHOLAK", W_SINE, 185, 150, 0.050f, 0.22f, 0.271f, 0, 0, 0, 6000, 6000, 0, 0.012f, 0.063f, 800, 0, 0, 0, 1.5f, 0.4f},
    {"TUN", W_SINE, 262, 262, 0, 0.60f, 0.309f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.0f, 0.3f},
    {"GONG", W_SINE, 196, 175, 0.90f, 1.40f, 0.063f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.41f, 2.8f},
    {"BELL", W_SINE, 880, 880, 0, 1.00f, 0.151f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.5f, 1.4f},
    {"GE BEND", W_SINE, 70, 165, 0.22f, 0.60f, 0.183f, 0, 0, 0, 3000, 3000, 0, 0.006f, 0.024f, 200, 0, 0, 0, 0, 0},
    {"CHIME", W_SINE, 1568, 1568, 0, 0.70f, 0.123f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4.0f, 1.0f},
    {"HANDS", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 8000, 8000, 0, 0.090f, 0.196f, 800, 0, 3, 0, 0, 0},
};
/* (1.9) metal struck and scraped: two operators at ratios that are not whole numbers (a pipe's, a sheet's), the
 * kick and the hit driven hard by the index, as a shooter's boss stage */
static const fl_drum KIT_METAL[FL_NDRUM] = {
    {"KICK", W_SINE, 190, 44, 0.035f, 0.32f, 0.305f, 0, 0, 0, 5000, 5000, 0, 0.004f, 0.047f, 0, 0, 0, 0, 1.0f, 4.0f},
    {"STOMP", W_SINE, 130, 40, 0.050f, 0.40f, 0.328f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.5f, 3.0f},
    {"CLANG", W_SINE, 330, 300, 0.020f, 0.20f, 0.123f, 0, 0, 0, 14000, 14000, 0, 0.150f, 0.132f, 1500, 0, 0, 0, 1.73f, 3.5f},
    {"SPARK", W_SINE, 2500, 2500, 0, 0.05f, 0.056f, 0, 0, 0, 9000, 9000, 0, 0.120f, 0.184f, 1200, 0, 3, 0, 1.41f, 2.0f},
    {"PIPE", W_SINE, 800, 800, 0, 0.12f, 0.202f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.76f, 1.0f},
    {"TICK", W_SINE, 6000, 6000, 0, 0.02f, 0.107f, 0, 0, 0, 40000, 40000, 0, 0.020f, 0.128f, 8000, 0, 0, 1, 1.47f, 4.0f},
    {"SIZZLE", W_SINE, 6000, 6000, 0, 0.30f, 0.101f, 0, 0, 0, 40000, 40000, 0, 0.300f, 0.123f, 8000, 0, 0, 1, 1.47f, 4.0f},
    {"CHAIN", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 12000, 12000, 0, 0.060f, 0.087f, 3000, 0, 3, 0, 0, 0},
    {"LOW DRUM", W_SINE, 110, 95, 0.080f, 0.30f, 0.223f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.41f, 1.5f},
    {"MID DRUM", W_SINE, 165, 140, 0.080f, 0.28f, 0.217f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.41f, 1.5f},
    {"HIGH DRUM", W_SINE, 230, 200, 0.070f, 0.25f, 0.226f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.41f, 1.5f},
    {"SHEET", W_SINE, 1800, 1700, 0.50f, 1.20f, 0.074f, 0, 0, 0, 24000, 24000, 0, 1.000f, 0.074f, 3000, 0, 0, 0, 1.43f, 6.0f},
    {"BELL", W_SINE, 1200, 1200, 0, 0.30f, 0.111f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.41f, 1.0f},
    {"HIT", W_SINE, 220, 220, 0, 0.35f, 0.167f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.0f, 5.0f},
    {"TUBE", W_SINE, 523, 523, 0, 1.40f, 0.150f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.5f, 1.6f},
    {"SWEEP", W_PULSE, 4000, 60, 0.20f, 0.25f, 0.163f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};
#ifndef FL_VIBE
/* (2.6) four more kits, on the FM-1 alone (the VIBE edition is as it was entered). They keep the places the beats
 * play (0 kick, 1 second kick, 2 snare, 3 clap, 4 rim, 5 hat, 6 open hat, 7 shaker, 8..10 toms, 11 crash, 12 cowbell)
 * and are after the sampled kits in the list, so a kept song's kit is the one it had.
 * The rhythm box of every early hip hop and electro record: a sine for a kick that goes on, two detuned squares for a
 * cowbell, six squares through a high-pass for the hats (here two operators far from whole numbers, and noise) */
static const fl_drum KIT_808[FL_NDRUM] = {
    {"KICK", W_SINE, 130, 50, 0.030f, 0.26f, 0.410f, 0, 0, 0, 2500, 2500, 0, 0.003f, 0.041f, 0, 0, 0, 0, 0, 0},
    {"LONG KICK", W_SINE, 110, 43, 0.040f, 0.50f, 0.405f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"SNARE", W_SINE, 238, 238, 0, 0.075f, 0.168f, 0, 0, 0, 22000, 22000, 0, 0.110f, 0.178f, 1600, 0, 0, 0, 2.0f, 0.7f},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 11000, 11000, 0, 0.170f, 0.236f, 1100, 0, 3, 0, 0, 0},
    {"RIM", W_TRI, 455, 455, 0, 0.012f, 0.286f, 3.664f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HAT", W_SINE, 7040, 7040, 0, 0.022f, 0.109f, 0, 0, 0, 44100, 44100, 0, 0.024f, 0.498f, 9000, 0, 0, 1, 1.4471f, 2.6f},
    {"OPEN HAT", W_SINE, 7040, 7040, 0, 0.26f, 0.100f, 0, 0, 0, 44100, 44100, 0, 0.240f, 0.504f, 9000, 0, 0, 1, 1.4471f, 2.6f},
    {"MARACAS", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.022f, 1.795f, 7500, 0.006f, 0, 0, 0, 0},
    {"LOW TOM", W_SINE, 105, 82, 0.100f, 0.30f, 0.317f, 0, 0, 0, 2000, 2000, 0, 0.004f, 0.021f, 0, 0, 0, 0, 0, 0},
    {"MID TOM", W_SINE, 150, 120, 0.100f, 0.26f, 0.315f, 0, 0, 0, 2000, 2000, 0, 0.004f, 0.020f, 0, 0, 0, 0, 0, 0},
    {"HIGH TOM", W_SINE, 205, 170, 0.090f, 0.22f, 0.315f, 0, 0, 0, 2000, 2000, 0, 0.004f, 0.021f, 0, 0, 0, 0, 0, 0},
    {"CYMBAL", W_SINE, 6100, 6100, 0, 1.00f, 0.114f, 0, 0, 0, 44100, 44100, 0, 1.100f, 0.344f, 6000, 0, 0, 0, 1.4471f, 4.5f},
    {"COWBELL", W_PULSE, 540, 540, 0, 0.11f, 0.225f, 1.4815f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"CLAVE", W_SINE, 2500, 2500, 0, 0.022f, 0.268f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"LOW CONGA", W_SINE, 185, 170, 0.040f, 0.16f, 0.227f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HI CONGA", W_SINE, 385, 360, 0.030f, 0.10f, 0.327f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};
/* hands on skins and sticks on wood: a surdo under the kick, timbales for a snare, a cabasa and a guiro where the hats
 * are (the guiro's rasp is the clap's bursts, eight of them), congas for toms, two agogo bells and a conga's slap */
static const fl_drum KIT_LATIN[FL_NDRUM] = {
    {"KICK", W_SINE, 125, 58, 0.035f, 0.17f, 0.410f, 0, 0, 0, 3000, 3000, 0, 0.005f, 0.040f, 0, 0, 0, 0, 0, 0},
    {"SURDO", W_SINE, 92, 68, 0.080f, 0.42f, 0.421f, 0, 0, 0, 2500, 2500, 0, 0.008f, 0.032f, 0, 0, 0, 0, 1.0f, 0.8f},
    {"TIMBALE", W_SINE, 300, 300, 0, 0.15f, 0.136f, 0, 0, 0, 16000, 16000, 0, 0.030f, 0.268f, 1800, 0, 0, 0, 2.593f, 1.3f},
    {"CLAP", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 7500, 7500, 0, 0.100f, 0.230f, 900, 0, 3, 0, 0, 0},
    {"CLAVE", W_SINE, 2450, 2450, 0, 0.035f, 0.269f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"CABASA", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 44100, 44100, 0, 0.030f, 1.737f, 8000, 0.004f, 0, 1, 0, 0},
    {"GUIRO", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 18000, 18000, 0, 0.050f, 0.135f, 3000, 0, 8, 1, 0, 0},
    {"MARACAS", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 30000, 30000, 0, 0.045f, 0.536f, 6000, 0.006f, 0, 0, 0, 0},
    {"LOW CONGA", W_SINE, 190, 172, 0.030f, 0.16f, 0.303f, 0, 0, 0, 5000, 5000, 0, 0.006f, 0.058f, 400, 0, 0, 0, 1.5f, 0.5f},
    {"MID CONGA", W_SINE, 255, 235, 0.030f, 0.14f, 0.317f, 0, 0, 0, 5000, 5000, 0, 0.006f, 0.061f, 400, 0, 0, 0, 1.5f, 0.5f},
    {"BONGO", W_SINE, 420, 390, 0.020f, 0.08f, 0.316f, 0, 0, 0, 7000, 7000, 0, 0.005f, 0.076f, 600, 0, 0, 0, 1.5f, 0.5f},
    {"CRASH", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 22050, 22050, 0, 0.800f, 0.253f, 4000, 0, 0, 0, 0, 0},
    {"COWBELL", W_PULSE, 587, 587, 0, 0.16f, 0.226f, 1.5f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"AGOGO HI", W_SINE, 1175, 1175, 0, 0.16f, 0.263f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.76f, 0.9f},
    {"AGOGO LO", W_SINE, 784, 784, 0, 0.18f, 0.228f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.76f, 0.9f},
    {"SLAP", W_SINE, 420, 420, 0, 0.040f, 0.192f, 0, 0, 0, 9000, 9000, 0, 0.012f, 0.142f, 1500, 0, 0, 0, 2.593f, 1.6f},
};
/* an orchestra's percussion, as a quest's overworld and its battles have it: a bass drum and a timpani, a field snare,
 * castanets, a triangle damped and let ring where the hats are, a tambourine, an anvil, a tam-tam, and a cymbal that
 * swells for half a second before it rings (SWELL: hit it early).
 * A second operator at r times the tone adds partials at r - 1 and r + 1 times it: 2.593 for a skin (a drumhead's 1.59
 * and 3.6), 2.5 for the timpani in A (its fifth, as a kettle tunes it), 3.76 for a bar or a bell (2.76 and 4.76) */
static const fl_drum KIT_QUEST[FL_NDRUM] = {
    {"BASS DRUM", W_SINE, 82, 52, 0.060f, 0.32f, 0.337f, 0, 0, 0, 900, 900, 0, 0.030f, 0.083f, 0, 0, 0, 0, 0, 0},
    {"TIMPANI", W_SINE, 110, 110, 0, 0.45f, 0.396f, 0, 0, 0, 3000, 3000, 0, 0.010f, 0.064f, 200, 0, 0, 0, 2.5f, 0.8f},
    {"SNARE", W_SINE, 200, 200, 0, 0.06f, 0.107f, 0, 0, 0, 30000, 30000, 0, 0.150f, 0.204f, 1300, 0, 0, 0, 2.593f, 0.9f},
    {"CASTANET", W_SINE, 1900, 1700, 0.008f, 0.012f, 0.133f, 0, 0, 0, 9000, 9000, 0, 0.018f, 0.269f, 2200, 0, 2, 0, 0, 0},
    {"WOODBLOCK", W_SINE, 1050, 990, 0.010f, 0.030f, 0.263f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.6f, 0.7f},
    {"TRIANGLE", W_SINE, 4400, 4400, 0, 0.05f, 0.145f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2.756f, 1.2f},
    {"TRI OPEN", W_SINE, 4400, 4400, 0, 0.55f, 0.144f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2.756f, 1.2f},
    {"TAMBOURIN", W_SINE, 6300, 6300, 0, 0.05f, 0.090f, 0, 0, 0, 36000, 36000, 0, 0.070f, 0.440f, 6500, 0.004f, 1, 0, 1.41f, 2.5f},
    {"LOW TOM", W_SINE, 98, 85, 0.070f, 0.26f, 0.283f, 0, 0, 0, 3000, 3000, 0, 0.012f, 0.055f, 200, 0, 0, 0, 1.5f, 0.9f},
    {"MID TOM", W_SINE, 130, 116, 0.070f, 0.24f, 0.261f, 0, 0, 0, 3000, 3000, 0, 0.012f, 0.050f, 200, 0, 0, 0, 1.5f, 0.9f},
    {"HIGH TOM", W_SINE, 174, 155, 0.060f, 0.20f, 0.300f, 0, 0, 0, 3000, 3000, 0, 0.012f, 0.059f, 200, 0, 0, 0, 1.5f, 0.9f},
    {"CRASH", W_SINE, 5200, 5200, 0, 1.30f, 0.054f, 0, 0, 0, 30000, 30000, 0, 1.300f, 0.169f, 3500, 0.012f, 0, 0, 1.4471f, 3.8f},
    {"ANVIL", W_SINE, 1480, 1480, 0, 0.12f, 0.172f, 0, 0, 0, 12000, 12000, 0, 0.008f, 0.106f, 3000, 0, 0, 0, 3.76f, 1.7f},
    {"SWELL", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 26000, 26000, 0, 0.550f, 0.770f, 3000, 0.750f, 0, 0, 0, 0},
    {"CHIME", W_SINE, 1319, 1319, 0, 0.90f, 0.205f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.5f, 1.2f},
    {"TAM TAM", W_SINE, 92, 88, 0.90f, 1.60f, 0.202f, 0, 0, 0, 6000, 6000, 0, 0.900f, 0.050f, 800, 0.050f, 0, 0, 1.41f, 3.6f},
};
/* a home computer's one chip: every drum a pulse wave that falls, or its noise, hard-edged, the kick and the toms
 * square (a triangle is the console's, CHIP KIT), the extras its games' own: a laser, a jump, a power-up of two notes */
static const fl_drum KIT_SID[FL_NDRUM] = {
    {"KICK", W_PULSE, 260, 48, 0.035f, 0.13f, 0.335f, 0, 0, 0, 12000, 12000, 0, 0.004f, 0.090f, 0, 0, 0, 0, 0, 0},
    {"THUD", W_PULSE, 150, 36, 0.060f, 0.26f, 0.351f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"SNARE", W_PULSE, 330, 180, 0.040f, 0.05f, 0.088f, 0, 0, 0, 11000, 6000, 0.080f, 0.110f, 0.196f, 400, 0, 0, 0, 0, 0},
    {"CRACK", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 16000, 3000, 0.060f, 0.080f, 0.219f, 700, 0, 2, 0, 0, 0},
    {"TICK", W_PULSE, 1250, 1250, 0, 0.010f, 0.272f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 30000, 30000, 0, 0.018f, 1.606f, 7000, 0, 0, 1, 0, 0},
    {"OPEN HAT", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 30000, 30000, 0, 0.220f, 1.041f, 6500, 0, 0, 1, 0, 0},
    {"FIZZ", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 18000, 18000, 0, 0.050f, 0.280f, 5000, 0.008f, 0, 0, 0, 0},
    {"LOW TOM", W_PULSE, 150, 80, 0.110f, 0.20f, 0.279f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"MID TOM", W_PULSE, 215, 115, 0.110f, 0.18f, 0.292f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"HIGH TOM", W_PULSE, 300, 160, 0.100f, 0.16f, 0.302f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"CRASH", W_TRI, 0, 0, 0, 0, 0, 0, 0, 0, 24000, 9000, 0.600f, 0.800f, 0.190f, 3000, 0, 0, 0, 0, 0},
    {"BELL", W_PULSE, 1047, 1047, 0, 0.16f, 0.230f, 2.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"LASER", W_PULSE, 3200, 180, 0.120f, 0.17f, 0.259f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"POWER UP", W_PULSE, 659, 659, 0, 0.30f, 0.222f, 0, 0.08f, 1.4983f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"JUMP", W_PULSE, 220, 880, 0.180f, 0.14f, 0.294f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};
#endif
/* (1.9) a drum the game itself played: 8-bit samples from its sound driver, at the rate it played them (FM-1 only) */
typedef struct {
    const char *name;                    /* on screen, in place of the slot's synth drum's */
    const int8_t *pcm;                   /* 0: the slot plays the kit's synth drum */
    uint16_t n, rate;                    /* its length, and the rate the game played it at, Hz */
    int8_t semis;                        /* played this many half steps up (three toms from one) */
    float gain;                          /* to the slot's level (tools/dac_kits/gains.json) */
} fl_samp;
/* the sampled kits: app/fl_dacs.h is made by tools/dac_kits/dac_kits.py from VGM rips, in both editions (107 KB) */
#if defined(__has_include)
#if __has_include("fl_dacs.h")
#include "fl_dacs.h"
#endif
#endif
typedef struct {
    const char *name;
    const fl_drum *d;
    float pitch, len;                    /* the whole kit tuned (semitones) and shortened */
    float crush;                         /* its bus quantised to this many levels a side (0: clean) */
    float verb, echo, drive;             /* the sends and the drive with the knobs untouched */
    uint8_t kr[FL_NKNOB];
    const fl_samp *smp;                  /* its sampled slots, or 0 */
} fl_kit;
static const fl_kit KITS[] = {
    {"CHIP KIT",  KIT_CHIP,  0, 1.0f, 0, 0.06f, 0, 0, K4(TONE, LENGTH, PITCH, PUNCH), 0},
    {"MICRO KIT", KIT_CHIP,  5, 0.6f, 12, 0.0f, 0.10f, 0, K4(BITS, LENGTH, PITCH, PUNCH), 0},
    {"SYNTH KIT", KIT_SYNTH, 0, 1.0f, 0, 0.108f, 0, 0, K4(TONE, SNAP, DRIVE, PUNCH), 0},
    {"DUST KIT",  KIT_SYNTH, -3, 0.8f, 24, 0.15f, 0, 0.15f, K4(BITS, LENGTH, TONE, PUNCH), 0},
    {"SEGA KIT",  KIT_FM,    0, 1.0f, 0, 0.08f, 0, 0, K4(TONE, LENGTH, PITCH, CRUNCH), 0},
    {"TABLA KIT", KIT_TABLA, 0, 1.0f, 0, 0.10f, 0, 0, K4(PITCH, LENGTH, SNAP, TONE), 0},
    {"METAL KIT", KIT_METAL, 0, 1.0f, 0, 0.06f, 0, 0.10f, K4(TONE, LENGTH, CRUNCH, DRIVE), 0},
#ifdef FL_DAC_KITS
    FL_DAC_KITS,
#endif
#ifndef FL_VIBE
    {"808 KIT",   KIT_808,   0, 1.0f, 0, 0.06f, 0, 0, K4(LENGTH, TONE, PITCH, DRIVE), 0},
    {"LATIN KIT", KIT_LATIN, 0, 1.0f, 0, 0.10f, 0, 0, K4(PITCH, LENGTH, SNAP, TONE), 0},
    {"QUEST KIT", KIT_QUEST, 0, 1.0f, 0, 0.16f, 0, 0, K4(TONE, LENGTH, PITCH, PUNCH), 0},
    {"SID KIT",   KIT_SID,   0, 1.0f, 0, 0.04f, 0, 0, K4(PITCH, LENGTH, BITS, CRUNCH), 0},
#endif
};
/* (2.5) drums whose level was set while the drum before them still rang: eng_test hit a kit's sixteen drums one
 * after another, three quarters of a second apart, and read each one's peak with the last one's tail under it (and
 * the old room's, which rang on some of them). Heard alone, these were under the peak their place in the kit is
 * meant to have by more than the 1.5 dB the test allows (the tabla's GONG, after its long TUN, by 8 dB; a cowbell
 * after its crash by 3 to 4), and SYNTH KIT's RISER over it. Each to its place, as eng_test now reads it alone
 * (FL_CAL's D lines). A game's own drum in the slot is left as it is */
static const struct { const fl_drum *d; float g; } DRUM_TRIM[] = {
    {&KIT_CHIP[4], 1.262f},  {&KIT_CHIP[12], 1.553f},                              /* RIM, COWBELL */
    {&KIT_SYNTH[12], 1.446f}, {&KIT_SYNTH[15], 0.835f},                             /* COWBELL, RISER */
    {&KIT_FM[12], 1.569f},   {&KIT_FM[15], 1.225f},                                /* COWBELL, ZAP */
    {&KIT_TABLA[7], 1.400f}, {&KIT_TABLA[11], 2.526f}, {&KIT_TABLA[13], 1.311f}, {&KIT_TABLA[14], 1.329f},
                                                                                   /* SHAKER, GONG, GE BEND, CHIME */
    {&KIT_METAL[12], 1.553f}, {&KIT_METAL[15], 1.534f}                              /* BELL, SWEEP */
};
static float drum_trim(const fl_drum *d)
{
    unsigned i;
    for (i = 0; i < sizeof DRUM_TRIM / sizeof DRUM_TRIM[0]; i++)
        if (DRUM_TRIM[i].d == d)
            return DRUM_TRIM[i].g;
    return 1.0f;
}
static const fl_samp *kit_samp(int kit, int drum)
{
    const fl_samp *s = KITS[kit].smp;
    return s && s[drum & 15].pcm ? &s[drum & 15] : 0;
}
#define NKIT ((int)(sizeof KITS / sizeof KITS[0]))
/* (2.0) each kit's level, so that a change of kit keeps the groove as loud: the drums are each set by their peak, and a
 * long kick or a ringing bell at the same peak is far louder than a short one (the kits were 9 LU apart). Matched by
 * eng_test's two standard beats, K-weighted (BS.1770), to CHIP KIT's; a quiet kit comes up 2.5 dB at most (its peaks) */
static const float KIT_GAIN[] = {
    1.0000f, 1.1051f, 0.6596f, 0.5254f, 0.6997f, 0.4877f, 0.7852f,   /* CHIP MICRO SYNTH DUST SEGA TABLA METAL */
    1.3335f, 0.7871f, 1.1511f, 1.3272f, 1.2151f, 1.0179f            /* SONIC RAGE GUNSTAR SHINOBI NINJA MOTAVIA */
#ifndef FL_VIBE
    , 0.7530f, 0.8396f, 0.7015f, 0.7644f                            /* (2.6) 808 LATIN QUEST SID: the FM-1's alone */
#endif
};
typedef char kit_gain_size[NKIT == (int)(sizeof KIT_GAIN / sizeof KIT_GAIN[0]) ? 1 : -1];   /* (a new kit: its level here too) */
float fl_eng_kit_gain(int kit) { return kit >= 0 && kit < NKIT ? KIT_GAIN[kit] : 1.0f; }
/* (2.5) each chord and lead sound's level again, on top of its own: the sounds were each set to their part's loudness
 * by one chord (A minor) or one note (A) through the old room, which rang on just those notes, so a sound with much
 * room in it (the pads) read 2 dB louder than it is in most keys, and a dry one a little quieter. Set by eng_test's
 * mean over the twelve keys (FL_CAL's Q lines), through the new room; on the part's level, after its DRIVE, so no
 * sound's own character moves */
static const float PATCH_TRIM_C[] = {
    1.0691f, 1.1067f, 0.9489f, 1.0194f, 1.1066f, 0.9473f, 1.1822f, 0.8944f, 0.9576f, 0.9867f,
    0.9623f, 1.0480f, 0.9558f, 0.9775f, 1.1463f, 1.0217f, 0.9608f, 0.9950f, 0.9578f
};
static const float PATCH_TRIM_L[] = {
    0.9924f, 1.0006f, 0.9969f, 1.0858f, 1.0504f, 1.0473f, 0.9569f, 1.0190f, 1.0709f, 0.9933f,
    0.9475f, 0.9985f, 0.9927f, 1.1049f, 0.9695f, 1.0038f, 0.9952f, 0.9879f, 0.9782f, 1.1140f,
    1.0678f, 1.0331f, 0.9989f, 1.0100f, 1.0826f
};
typedef char patch_trim_c_size[(int)(sizeof PATCH_TRIM_C / sizeof PATCH_TRIM_C[0]) == NCHORD ? 1 : -1];   /* (a new sound: */
typedef char patch_trim_l_size[(int)(sizeof PATCH_TRIM_L / sizeof PATCH_TRIM_L[0]) == NLEAD ? 1 : -1];    /*  its level here too) */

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
#ifndef FL_VIBE
/* (FM-1 2.4) SSG-EG: the YM2612's eight envelope shapes, in the chip's order (its register's 8 to 15): \\\\ again
 * and again, \___ once, \/\/ swaying, \ then back up and held, //// rising, / and held, /\/\, / then gone. Its
 * RATE: CHIP, each sound's own decay rates four times quicker (as the chip runs them in this mode), or in time */
static const char *const L_SSG[] = {"REPEAT", "ONCE", "SWAY", "ONCE BACK", "RISE", "SWELL", "SWAY UP", "RISE CUT"};
static const char *const L_SSGRATE[] = {"CHIP", "2 BARS", "BAR", "1/2", "1/4", "1/8", "1/16", "1/32"};
static const float B_SSGRATE[] = {0.0f, -2.0f, -1.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f};  /* beats; under 0: bars */
static const char *const L_SSGWHERE[] = {"LEVEL", "TONE", "BOTH"};
/* BAND LFO: the chip's eight LFO speeds, its eight vibrato depths (PMS, cents either way) and its four tremolo depths
 * (AMS: 0, 1.4, 5.9, 11.8 dB), on the carriers (the level) or on the operators that bend them (the tone) */
static const char *const L_CLFO[] = {"3.98 HZ", "5.56 HZ", "6.02 HZ", "6.37 HZ", "6.88 HZ", "9.63 HZ", "48.1 HZ",
                                     "72.2 HZ"};
static const char *const L_PMS[] = {"OFF", "3.4 CENT", "6.7 CENT", "10 CENT", "14 CENT", "20 CENT", "40 CENT",
                                    "80 CENT"};
static const float S_PMS[] = {0.0f, 0.034f, 0.067f, 0.10f, 0.14f, 0.20f, 0.40f, 0.80f};    /* half steps */
static const char *const L_AMS[] = {"OFF", "TONE 1.4", "TONE 5.9", "TONE 11.8", "LVL 1.4", "LVL 5.9", "LVL 11.8"};
static const float U_AMS[] = {0.0f, 15.0f, 63.0f, 126.0f, 15.0f, 63.0f, 126.0f};  /* the chip's 1024ths of 96 dB */
#endif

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
#ifndef FL_VIBE
    {"SSG-EG",    {{"SHAPE", 8, 0, L_SSG},      {"RATE", 8, 5, L_SSGRATE},     {"WHERE", 3, 0, L_SSGWHERE}}},
    {"BAND LFO",  {{"SPEED", 8, 2, L_CLFO},     {"VIBRATO", 8, 5, L_PMS},      {"TREMOLO", 7, 0, L_AMS}}},
#endif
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
    float fb1, fb2;                      /* FM: the modulator's last two samples (its feedback) */
    float dsw;                           /* the duty sweep: how far the width still is from where it settles, 1..0 */
    uint32_t age;                        /* chunks since the note began */
    uint32_t vib0;                       /* the chunk the late vibrato counts from: a slide restarts it */
    int16_t stepc;                       /* SLIDE STEPS and FALL: chunks until the next half step */
    uint8_t falling;                     /* SLIDE FALL: let go, it is falling away */
    /* W_OPN: each operator's phase, its envelope's attenuation in dB (0 loud, 96 gone) and stage (0 attack, 1 the
     * first decay, 2 the second, 3 the release), its level at the end of the last chunk; the first one's last two
     * outputs (its feedback) */
    const uint8_t *opn;
    float oph[4], oatt[4], oamp[4];
    uint8_t ost[4];
    float ofb1, ofb2;
    int32_t gate;
    uint32_t serial;
    float pk, pk2, phs;                  /* PUNCH's pitch and level, fading from 1; WEIGHT's sine */
    float vp, vb, vg, vl;                /* VARY's roll for this note: pitch (half steps), brightness, level, length */
    float nz1, nz2, chf;                 /* BREATH: its band-pass, its chiff */
    uint32_t ns;                         /* BREATH's noise */
    float dac, dacc;                     /* the delta channel: its level, its clock */
    float ce0, ce1;                      /* W_OPN: its carriers' level against their loudest, a chunk ago and now */
    float ylast, xd;                     /* its last sample out; a stolen voice: what is left of the step it took */
    uint8_t xs;                          /* 2: stolen, its first sample not out yet; 1: its step still fading */
#ifndef FL_VIBE
    float dim;                           /* (FM-1 2.3) FADE: how much quieter its layer has become, 0 as played */
    /* (FM-1 2.4) SSG-EG at the chip's own pace, an operator a bit: the ones it has taken, which way each is turned
     * (the chip's "direction"), and the shape it last ran */
    uint8_t ssge, ssgd, ssgm;
#endif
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
    const fl_samp *s;                    /* a sampled drum: its sample, where it is, its smoothing, its level */
    float sp, slp, sx, se;
} fl_dvoice;

typedef struct {
    int patch;
    const fl_patch *p;
    float knob[FL_NKNOB];
    const uint8_t *kr;                   /* what the knobs do: the sound's own four */
    float level, lvl_now, mute;
    /* the sound's values, as its knobs have set them */
    float tone, len, vib, trem, glide, drive, tune;
    float send_echo, send_verb, chorus;
    float pw, mix, ratio, detune, fm, fb, cut, reso, fenv, att, rel, vdel, sweep, arp_rate, pwm, crush, snap;
    float bright, slide_f;               /* W_OPN: the bending operators' level, times; the slide, as a number SL_* */
    float punch, pluck, fat, wob, grit, tmul, sub, crunch;   /* (1.9) PUNCH .. CRUNCH, as their knobs set them */
    float breath, vary;                  /* BREATH, VARY */
    float shape, rate;                   /* SHAPE (W_WAVE), RATE (the delta channel's, Hz) */
    float pres;                          /* the bass's harmonics for a small speaker (its sound's) */
    int tmod;                            /* W_OPN: the operator TIMBRE changes (the strongest that bends), or -1 */
    float wph, wlfo, wpm, wam;           /* WOBBLE now: its phase, the LFO's value, pitch in half steps, level dip */
    float send[2];                       /* how much more or less than the sound's own echo / room (fl_eng_send) */
    float dry, dry_now;                  /* how much of the part itself goes out, not its sends (fl_eng_dry) */
    int arp, slide;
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
/* the FM-1's second core (fl_eng_cores): it makes the chords' voices and the room while the first core makes the rest */
static int (*cpu2_kick)(void (*fn)(uint32_t));
static int (*cpu2_join)(void);
static volatile int vcap = NV;          /* the synth voices allowed to sound at once (fl_eng_voice_cap) */
/* W_OPN: how far each of the chip's 64 envelope rates moves in a chunk. The chip steps its envelopes 17,756 times a
 * second (its 53,267 Hz rate over three), in 1024 steps of 3/32 dB down to 96 dB; rate r = 4q + s moves (4 + s) x 2^(q-14)
 * steps a tick. A decay adds that; an attack takes away a sixteenth of what is left each step, so it falls as a curve.
 * (Measured against Nuked-OPN2, a model of the chip gate by gate: tools/opn_check.) */
#define OPN_TPC (17755.6f / CTL_RATE)    /* the chip's envelope ticks a chunk: 12.9 */
static float opn_dec[64], opn_att[64];
static float opn_exp[65];                /* 2^(-i/64): an attenuation's level, a sixty-fourth of 6 dB at a time */
static float drum_lp, drum_lpc;
/* (2.0) Stereo. Each drum has its place (by its slot: the kick and the snare in the middle, the hats right, the shaker
 * and the low tom left), the chords a little left and the lead a little right, and the echo's repeats go from side to
 * side. A place is a gain of 1 - x on the left and 1 + x on the right, so left and right added up stay what they were
 * in the middle: a speaker that sums the two plays the mix as before. WIDTH (fl_eng_width) scales every x; 0 is mono */
static float st_width = 1.0f, st_wnow = 1.0f;  /* (st_wnow: where the places are this chunk, gliding to st_width) */
static float dbus_r[CH];                 /* the drums' right side (bus[FL_DRUMS] is their left) */
static float drum_lp_r;
static float echo_pan_ph;                /* the echo's sides: a half-cycle a repeat */
static const float DRUM_X[FL_NDRUM] = {
    0.0f, 0.0f, 0.0f, -0.15f, 0.25f, 0.45f, 0.45f, -0.5f,   /* KICK BOOM SNARE CLAP RIM HAT OPEN-HAT SHAKER */
    -0.3f, 0.0f, 0.3f, -0.4f, 0.45f, -0.35f, 0.35f, 0.0f    /* LOW-MID-HIGH TOM CRASH COWBELL ZAP COIN (16) */
};
static const float PART_X[FL_NPART] = {0.0f, 0.0f, -0.25f, 0.25f};   /* (the drums by their own; the bass in the middle) */
static float pres_lp1, pres_lp2, pres_env, pres_hx, pres_hy, pres_lp3;   /* the bass's harmonics for small speakers */
static float dpk_f, dpk_s, crn_hold, crn_hold_r, crn_acc;              /* the drums' PUNCH and CRUNCH */
static float out_l[CH], out_r[CH];      /* the chunk being given out, and how much of it is left */
static uint32_t out_have, out_at;
static float out_loud;                  /* the loudest of what was given out lately (fl_eng_loud) */
static float dc_l, dc_r;
/* (FM-1 2.5) the master. Until 2.4 the whole music went through one soft limit, so a kick bent the bass and the chord
 * held under it (7 % of them for a tenth of a second) and a loud bass bent the chords all the time. Now the bass and
 * the drums are bent each on its own (part_run: the same curve, on the part alone, so each alone sounds as it did),
 * and the music as a whole is only turned down: a limiter that sees a chunk ahead (0.7 ms: the chunk held back here),
 * so its level is already down when a peak comes, holds for 25 ms (longer than a cycle of the lowest bass note, so a
 * held bass does not make it flutter) and comes back up over a tenth of a second */
#ifndef LIM_TOP
#define LIM_TOP 0.97f                    /* what goes out at most */
#endif
#ifndef LIM_UP
#define LIM_UP 1.0f                      /* the music's level into it */
#endif
#ifndef LIM_HOLD
#define LIM_HOLD 35                      /* chunks: 25 ms */
#endif
#ifndef LIM_BACK
#define LIM_BACK 0.009f                  /* a chunk's share of the way back up: 80 ms */
#endif
static float lim_l[CH], lim_r[CH];       /* the chunk held back, as it came */
static float lim_g = 1.0f, lim_need = 1.0f;     /* the level now; what the chunk held back takes at most */
static uint8_t lim_hold;
static float lim_low = 1.0f;             /* the lowest level lately (fl_eng_limit) */

/* the echo: a mono line of 16-bit samples at half the rate (1.48 s), read at 3/16 of a bar, fed back through a
 * low-pass */
#define ECHO_N 32768u
static int16_t echo_buf[ECHO_N];
static uint32_t echo_w;
static float echo_len, echo_len_to, echo_lp, echo_throw;
static float echo_x, echo_x2, echo_d;   /* the last two samples in, the last out (the line takes and gives two a time) */
/* (FM-1 2.5) The room: FINGERPAINT's (fpm_engine.c). Eight lines that feed each other through one mirror (a
 * Householder matrix: each takes back what it gave, less a quarter of what all eight gave), damped in the loop, at
 * half the rate and in 16 bits: 352 ms of line where the four before held 145, so a denser, smoother tail, in 16 KB
 * where those took 27. Two all-passes smear the way in. The same two halves as before: what the lines give back in a
 * chunk was written 30 ms and more before (the shortest line), so the second core works it out first (room_out: the
 * damping, the mirror, the two sides, the shimmer), and this chunk's music goes in after (room_in). SIZE, TONE and
 * SHIMMER mean what they did: a pass round these lines is longer, so the feedback is the four lines' to the power of
 * the two lengths' ratio (rv_mirror), and a SIZE's tail is as long as it was.
 * Each chunk's sixteen steps go into the lines at a scale of their own, the most that holds their loudest in 16 bits
 * (kept in rv_isc, by chunk), so a WASH six times full level fits, and a tail keeps its 16 bits down to nothing: at one
 * fixed scale the last 20 dB of a quiet tail fell faster than they should (FINGERPAINT's 8192, measured here) */
#define RVN 8
#define RVH 16                           /* the half rate's steps in a chunk (CH / 2) */
typedef char rv_chunk_is_two_steps_of_sixteen[CH == 2 * RVH ? 1 : -1];
#define RV_N 7762u
#define RV_NSC 128u                      /* the scales kept: the longest line holds 81 chunks */
#define RV_RATIO 1.2166f                 /* a pass round the eight (1940.5 samples) over one round the four (1595) */
static const uint16_t RV_LEN[RVN] = {653u, 753u, 831u, 919u, 1013u, 1103u, 1203u, 1287u};    /* FINGERPAINT's, at 22.05 kHz */
static const uint16_t RV_OFF[RVN] = {0u, 653u, 1406u, 2237u, 3156u, 4169u, 5272u, 6475u};
#define RA0 65u                          /* its two all-passes: 3 and 8 ms */
#define RA1 174u
static int16_t rv_buf[RV_N];
static float rv_isc[RV_NSC];            /* 1 / the scale each chunk was written at, by its count */
static uint32_t rv_t;                    /* the steps written so far (a chunk's count: rv_t / RVH) */
static uint16_t rv_pos[RVN];             /* where each line is written next (and read: its oldest) */
static float rv_lp[RVN];                 /* each line's damping */
static float ra0[RA0], ra1[RA1];
static uint32_t rai0, rai1;
static float rv_x1, rv_x2;              /* the last two samples in (the half rate takes two a time) */
static float rv_hl[3], rv_hr[3];        /* the last three steps out, each side (the full rate's in-between) */
static float rv_g;                       /* the mirror's feedback this chunk */
static float rv_out_l[CH], rv_out_r[CH], rv_fbt[RVN][RVH], rv_sht[RVH];
static FL_SND_INL float rv_mirror(float fb)         /* fb^RV_RATIO: the four lines' feedback as a pass round the eight */
{
    float u = 1.0f - fb;                 /* -ln(fb) from its series (fb 0.7 and up: to 3e-5) */
    float ln = u * (1.0f + u * (0.5f + u * (0.33333333f + u * (0.25f + u * (0.2f + u * 0.16666667f)))));
    return exp_neg(RV_RATIO * ln);
}
/* SPACE (the page after DICE): what the echo and the room are when no punch-in throws into them, for the song. The
 * echo's time, repeats and tone; WOBBLE, a tape machine's slow drift on its time (two slow sines, so it never quite
 * repeats); DUCK, the echo dipping while the lead plays and swelling in the gaps (an envelope follower on the lead).
 * The room's size and tone, and SHIMMER: an octave up (two read heads on a 40 ms line, crossfading, the classic
 * pitch shifter) fed back into the room, so its tail climbs. Only what goes into the room shimmers */
static struct {
    float fb, c, rfb, rdamp, shim, wob, duck;
    int time;                            /* TIME: its place in B_ECHOT */
} space;
#define SH_N 2048u
#define SH_D 1764.0f                     /* 40 ms: the heads' sweep */
#define SH_D2 882.0f                     /* (FM-1 2.5) the same 40 ms at the room's half rate */
#ifndef SHK
#define SHK 0.8f                         /* SHIMMER 10: this much of the most the room can take (chunk()) */
#endif
static int16_t sh_buf[SH_N];
static uint32_t sh_w;
static float sh_ph, sh_lp, sh_hp, sh_out, sh_now;
static float sh_pk, sh_env, sh_fg;      /* the limiter on what goes into the shifter: the chunk's loudest, held, the gain */
static float wob_c, wob_s, wob_c2, wob_s2, wob_now, duck_env, duck_g;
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
#ifndef FL_VIBE
static uint32_t beat_abs;                /* (FM-1 2.4) the whole beats since two bars began, as the player says */
static float bar_beats = 4.0f;           /* (FM-1 2.4) a bar's length in beats (3.5 in 7/8) */
/* (FM-1 2.4) SSG-EG and BAND LFO, the two effects inside the voices, as they are this chunk */
static struct {
    uint8_t on, mode, where;             /* SSG-EG on; the chip's shape (8..15); LEVEL 0, TONE 1, BOTH 2 */
    float cyc;                           /* its RATE in beats, a bar's made in the meter (0: CHIP, each sound's own) */
    float sh;                            /* a shape that repeats, in time: where it is now (attenuation, 0..512) */
    uint32_t t0;                         /* the chunk it came on */
    uint8_t lfo, amw;                    /* BAND LFO on; its tremolo on the tone (1) or the level (0) */
    float ph, pm, am;                    /* its phase; its vibrato now (half steps); its tremolo now (attenuation) */
} chip;
#endif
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
    float echo_fb, echo_c;               /* the echo's feedback and tone now */
    int echo_t;                          /* the time ECHO last gave it (its place in B_ECHOT) */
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
int fl_eng_drum_sampled(int drum) { return kit_samp(P[FL_DRUMS].patch, drum) != 0; }
const char *fl_eng_drum_name(int drum)
{
    const fl_samp *s = kit_samp(P[FL_DRUMS].patch, drum);
    return s ? s->name : KITS[P[FL_DRUMS].patch].d[drum & 15].name;
}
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
int fl_eng_fx_solo(void) { return fx.mask >> FL_FX_SOLO & 1u ? M_SOLO[fx.par[FL_FX_SOLO][0] % 6u] : 15; }
float fl_eng_peak(int part) { return P[part].peak; }

/* where knob value k (0..1) puts what role r turns */
static float role_map(int r, float k)
{
    switch (r) {
    case KR_WIDTH: return 0.04f + 0.46f * k;
    case KR_BLEND: case KR_SUB: case KR_DRIVE: case KR_MOTION: case KR_TONE: case KR_SNAP: return k;
    case KR_CUTOFF: return (k - 0.5f) * 60.0f;
    case KR_RESO: return k * 0.92f;
    case KR_BITE: return k * 2.0f;
    case KR_FM: return semi_ratio((k - 0.5f) * 48.0f);
    case KR_FEEDBACK: return k * k * 2.0f;
    case KR_HARMONIC: return HARM[(int)(k * 7.99f)];
    case KR_DETUNE: return k * k * 80.0f;
    case KR_LENGTH: return semi_ratio((k - 0.5f) * 48.0f);
    case KR_ATTACK: return 0.001f + k * k * 1.5f;
    case KR_RELEASE: return 0.01f + k * k * 2.0f;
    case KR_VIBRATO: return k <= 0.8f ? k * 0.9f : 0.72f + (k - 0.8f) * 6.4f;  /* last fifth: wide, to 2 half steps */
    case KR_VIBWAIT: return k * 1.2f;
    case KR_SLIDE: return k * ((float)SL_N - 0.01f);
    case KR_BRIGHT: return semi_ratio((k - 0.5f) * 30.0f);
    case KR_TREMOLO: return k * 0.7f;
    case KR_GLIDE: return k * k * 0.4f;
    case KR_ECHO: return k * 0.75f;
    case KR_ROOM: return k * 0.8f;
    case KR_SWEEP: return (k - 0.5f) * 48.0f;
    case KR_ARP: return (float)(int)(k * 7.99f);
    case KR_SPEED: return 6.0f + k * 42.0f;
    case KR_PWM: return k * 0.4f;
    case KR_BITS: return k < 0.03f ? 0.0f : 8.0f * semi_ratio((1.0f - k) * 60.0f);
    case KR_PUNCH: case KR_LFO: case KR_GRIT: case KR_WEIGHT: case KR_CRUNCH: case KR_BREATH: case KR_VARY: return k;
    case KR_PLUCK: case KR_FAT: return (k - 0.5f) * 2.0f;
    case KR_TIMBRE: return TMUL[(int)(k * 12.99f)];
    case KR_SHAPE: return (float)(int)(k * 7.99f);
    case KR_RATE: return DPCM_HZ[15 - (int)(k * 15.99f)];
    default: return (k - 0.5f) * 24.0f;                   /* KR_PITCH */
    }
}
static float *role_slot(fl_part *pp, int r)
{
    switch (r) {
    case KR_WIDTH: return &pp->pw;
    case KR_BLEND: case KR_SUB: return &pp->mix;
    case KR_CUTOFF: return &pp->cut;
    case KR_RESO: return &pp->reso;
    case KR_BITE: return &pp->fenv;
    case KR_FM: return &pp->fm;
    case KR_FEEDBACK: return &pp->fb;
    case KR_HARMONIC: return &pp->ratio;
    case KR_DETUNE: return &pp->detune;
    case KR_LENGTH: return &pp->len;
    case KR_ATTACK: return &pp->att;
    case KR_RELEASE: return &pp->rel;
    case KR_VIBRATO: return &pp->vib;
    case KR_VIBWAIT: return &pp->vdel;
    case KR_TREMOLO: return &pp->trem;
    case KR_GLIDE: return &pp->glide;
    case KR_ECHO: return &pp->send_echo;
    case KR_ROOM: return &pp->send_verb;
    case KR_DRIVE: return &pp->drive;
    case KR_MOTION: return &pp->chorus;
    case KR_SWEEP: return &pp->sweep;
    case KR_SPEED: return &pp->arp_rate;
    case KR_PWM: return &pp->pwm;
    case KR_BITS: return &pp->crush;
    case KR_TONE: return &pp->tone;
    case KR_SNAP: return &pp->snap;
    case KR_PITCH: return &pp->tune;
    case KR_SLIDE: return &pp->slide_f;
    case KR_BRIGHT: return &pp->bright;
    case KR_PUNCH: return &pp->punch;
    case KR_PLUCK: return &pp->pluck;
    case KR_FAT: return &pp->fat;
    case KR_LFO: return &pp->wob;
    case KR_GRIT: return &pp->grit;
    case KR_TIMBRE: return &pp->tmul;
    case KR_WEIGHT: return &pp->sub;
    case KR_CRUNCH: return &pp->crunch;
    case KR_BREATH: return &pp->breath;
    case KR_VARY: return &pp->vary;
    case KR_SHAPE: return &pp->shape;
    case KR_RATE: return &pp->rate;
    default: return 0;                                    /* KR_ARP: a whole number */
    }
}
/* the sound's own values, as it was made: what the knobs start from */
static void part_base(fl_part *pp, int part)
{
    pp->len = 1.0f;
    pp->tone = 0.5f;
    pp->snap = 0.5f;
    pp->tune = 0.0f;
    pp->cut = 0.0f;
    pp->fenv = 1.0f;
    pp->fm = 1.0f;
    pp->bright = 1.0f;
    pp->pluck = pp->fat = pp->crunch = 0.0f;
    pp->tmul = 1.0f;
    pp->punch = pp->wob = pp->grit = pp->sub = pp->breath = pp->vary = pp->pres = 0.0f;
    if (part == FL_DRUMS) {
        const fl_kit *k = &KITS[pp->patch];
        pp->send_verb = k->verb;
        pp->send_echo = k->echo;
        pp->drive = k->drive;
        pp->crush = k->crush;
        pp->chorus = pp->vib = pp->trem = pp->glide = 0.0f;
        pp->slide_f = (float)SL_OFF;
    } else {
        const fl_patch *p = pp->p;
        pp->slide_f = p->slide ? (float)(p->slide - 1) : (float)SL_OLD;
        pp->pw = p->pw;
        pp->mix = p->mix;
        pp->ratio = p->ratio;
        pp->detune = p->detune;
        pp->fb = p->fb;
        pp->reso = p->reso;
        pp->att = p->att;
        pp->rel = p->rel;
        pp->vib = p->vib;
        pp->vdel = p->vib_delay;
        pp->trem = p->trem;
        pp->glide = p->glide;
        pp->sweep = p->sweep;
        pp->arp = p->arp;
        pp->arp_rate = p->arp_rate;
        pp->pwm = p->pwm_depth;
        pp->send_echo = p->echo;
        pp->send_verb = p->verb;
        pp->drive = p->drive;
        pp->chorus = p->chorus;
        pp->crush = p->crush;
        pp->punch = p->punch;
        pp->wob = p->wob;
        pp->grit = p->grit;
        pp->sub = p->sub;
        pp->breath = p->breath;
        pp->pres = p->pres;
        pp->shape = p->shape;
        pp->rate = p->dpcm;
        if (pp->tmod >= 0 && p->opn) {
            int m = p->opn[2 + pp->tmod * O_N + O_MUL];
            pp->tmul = m ? (float)m * 0.5f : 0.5f;
        }
    }
}
/* PLUCK and FAT turn both ways from the sound as made. On a sound where one way is already as far as it goes (FAT: no
 * spread of detunes to take away; PLUCK: a tone whose bending already holds) they turn the other way only, as made at
 * the left:
 * no half of a knob that does nothing (QA, 12-08: six sounds had one) */
static const uint8_t OPN_CAR[8];
static int opn_kc(float note);
static inline int opn_rate(int r5, int ks);
/* a bending operator that falls 4.5 dB or more in a note's first second (at middle C): one PLUCK can hold */
static int opn_falls(const uint8_t *o)
{
    int ks = opn_kc(60.0f) >> (3 - (o[O_KS] & 3));
    float sl = o[O_SL] >= 15 ? 992.0f : (float)o[O_SL] * 32.0f;
    float d1 = opn_dec[opn_rate(o[O_D1R], ks)] * CTL_RATE, d2 = opn_dec[opn_rate(o[O_D2R], ks)] * CTL_RATE;
    return (sl <= 0.0f ? d2 : d1 >= sl ? sl + d2 * (1.0f - sl / d1) : d1) >= 48.0f;
}
static int one_way(const fl_part *pp, int r)
{
    const fl_patch *p = pp->p;
    int k;
    if (!p || (r != KR_FAT && r != KR_PLUCK))
        return 0;
    if (p->wa == W_OPN && p->opn) {
        const uint8_t *pt = p->opn;
        int car = OPN_CAR[pt[0] & 7];
        for (k = 0; k < 4; k++) {
            const uint8_t *o = pt + 2 + k * O_N;
            if (r == KR_FAT && o[O_DT] != pt[2 + O_DT])
                return 0;                /* (one detune on every operator moves them all alike: no beating to take
                                            away, only a pitch a cent off) */
            if (r == KR_PLUCK && !(car >> k & 1) && opn_falls(o))
                return 0;
        }
        return 1;
    }
    return r == KR_PLUCK && p->wa == W_FM && p->fm_dec <= 0.0f;
}
static float role_map_of(const fl_part *pp, int r, float k)
{
    return one_way(pp, r) ? k : role_map(r, k);
}
static void role_put(fl_part *pp, int r, float k)
{
    float v = role_map_of(pp, r, k), *s = role_slot(pp, r);
    if (s)
        *s = v;
    else
        pp->arp = (int)v;
    if (r == KR_VIBRATO)                 /* past halfway the level wobbles too, up to 60 % */
        pp->trem = v > 0.9f ? 0.6f : v > 0.45f ? (v - 0.45f) * 1.3333f : 0.0f;
}
/* how a part's notes slide: the sound's SLIDE (its knob, or as it was made), or, for a sound that has none, the old
 * way (GLIDE above nothing: a slide into every note from the last, and on from a held one) */
static int part_slide(const fl_part *pp)
{
    int s = (int)(pp->slide_f + 0.001f);
    if (s >= SL_N)
        return pp->glide > 0.001f ? SL_OLD : SL_OFF;
    return s;
}
/* a part's knobs into what the voices read */
static void part_apply(fl_part *pp, int part)
{
    int i;
    part_base(pp, part);
    for (i = 0; i < FL_NKNOB; i++)
        role_put(pp, pp->kr[i], pp->knob[i]);
    pp->slide = part == FL_DRUMS ? SL_OFF : part_slide(pp);
    if (part == FL_DRUMS) {
        pp->len *= KITS[pp->patch].len;
        pp->tune += KITS[pp->patch].pitch;
        drum_lpc = 1.0f - exp_neg(6.2832f * fl_clamp(1800.0f * semi_ratio(pp->tone * 84.0f), 1800.0f, 40000.0f) / SRF);
        if (drum_lpc > 1.0f)
            drum_lpc = 1.0f;
    }
}
/* where a knob starts: the place that gives the sound's own value */
static float knob_default(fl_part *pp, int part, int k)
{
    int r = pp->kr[k], i, best = 0;
    float want, d, bd = 1e30f, *s;
    part_base(pp, part);
    s = role_slot(pp, r);
    want = s ? *s : (float)pp->arp;
    if (r == KR_SLIDE && want >= (float)SL_N)
        want = (float)SL_OFF;
    if (r == KR_SLIDE) {                 /* a kind of slide at its left edge, where it is quickest: as made */
        for (i = 0; i < 256 && role_map_of(pp, r, (float)i * (1.0f / 256.0f)) < want - 0.0001f; i++)
            ;
        return (float)i * (1.0f / 256.0f);
    }
    for (i = 0; i <= 256; i++) {
        d = role_map_of(pp, r, (float)i * (1.0f / 256.0f)) - want;
        d = d < 0.0f ? -d : d;
        if (d < bd - 1e-6f) {
            bd = d;
            best = i;
        }
    }
    return (float)best * (1.0f / 256.0f);
}
#ifdef FL_VIBE
float fl_eng_knob_home(int part, int k)
{
    fl_part tmp = P[part];               /* (worked out on a copy: the part plays on as it is) */
    return tmp.kr ? knob_default(&tmp, part, k & 3) : tmp.knob[k & 3];
}
#endif
/* Each sound keeps where its knobs were (Evan, from his second playtest): back to a sound, its knobs are as they
 * were left. A byte a knob, 0 for a knob as the sound was made; the song keeps them too (fl_seq.c, "KN"). */
static uint8_t kmem[FL_NPART][FL_KMEM][FL_NKNOB];
static void knob_keep(fl_part *pp, int part)        /* the part's knobs into its sound's memory */
{
    int k;
    fl_part tmp = *pp;                   /* (worked out on a copy: the part plays on as it is) */
    if (!pp->kr || pp->patch >= FL_KMEM)
        return;
    for (k = 0; k < FL_NKNOB; k++) {
        float d = knob_default(&tmp, part, k), v = pp->knob[k];      /* (as made: the same in the song's steps) */
        kmem[part][pp->patch][k] = (uint8_t)((int)(v * 255.0f + 0.5f) == (int)(d * 255.0f + 0.5f) ? 0 : 1 + (int)(v * 254.0f + 0.5f));
    }
}
static const uint8_t OPN_CAR[8];
static int opn_main_mod(const uint8_t *opn)          /* the modulator that bends the sound most, or -1 */
{
    int k, best = -1, tl = 128;
    if (!opn)
        return -1;
    for (k = 0; k < 4; k++)
        if (!(OPN_CAR[opn[0] & 7] >> k & 1) && opn[2 + k * O_N + O_TL] < tl) {
            tl = opn[2 + k * O_N + O_TL];
            best = k;
        }
    return best;
}
void fl_eng_patch(int part, int idx)
{
    fl_part *pp = &P[part];
    int k, n = fl_eng_npatch(part);
    idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
    knob_keep(pp, part);
    pp->patch = idx;
    pp->p = part == FL_DRUMS ? 0 : patch_of(part, idx);
    pp->tmod = part == FL_DRUMS ? -1 : opn_main_mod(pp->p->opn);
    pp->kr = part == FL_DRUMS ? KITS[idx].kr : pp->p->kr;
    for (k = 0; k < FL_NKNOB; k++) {
        uint8_t m = idx < FL_KMEM ? kmem[part][idx][k] : 0;
        pp->knob[k] = m ? (float)(m - 1) * (1.0f / 254.0f) : knob_default(pp, part, k);
    }
    part_apply(pp, part);
}
int fl_eng_knob_mem(int part, int idx, uint8_t *k4)
{
    int k, any = 0;
    if (part < 0 || part >= FL_NPART || idx < 0 || idx >= FL_KMEM)
        return 0;
    if (idx == P[part].patch)
        knob_keep(&P[part], part);
    for (k = 0; k < FL_NKNOB; k++) {
        k4[k] = kmem[part][idx][k];
        any |= k4[k];
    }
    return any != 0;
}
void fl_eng_knob_mem_set(int part, int idx, const uint8_t *k4)
{
    int k;
    if (part < 0 || part >= FL_NPART || idx < 0 || idx >= FL_KMEM || idx >= fl_eng_npatch(part))
        return;
    for (k = 0; k < FL_NKNOB; k++)
        kmem[part][idx][k] = k4 ? k4[k] : 0;
}
void fl_eng_knob_forget(void) { memset(kmem, 0, sizeof kmem); }
void fl_eng_knob(int part, int k, float v)
{
    P[part].knob[k] = fl_clamp(v, 0.0f, 1.0f);
    part_apply(&P[part], part);
}
int fl_eng_knob_job(int part, int idx, int k)
{
    int n = fl_eng_npatch(part);
    idx = idx < 0 ? 0 : idx >= n ? n - 1 : idx;
    return (part == FL_DRUMS ? KITS[idx].kr : patch_of(part, idx)->kr)[k & 3];
}
const char *fl_eng_job_name(int job) { return job >= 0 && job < KR_N ? KR_NAME[job] : ""; }
const char *fl_eng_job_what(int job) { return job >= 0 && job < KR_N ? KR_WHAT[job] : ""; }
const char *fl_eng_knob_name(int part, int k) { return KR_NAME[P[part].kr[k & 3]]; }
int fl_eng_knob_look(int part, int k)
{
    switch (P[part].kr[k & 3]) {
    case KR_VIBRATO: case KR_TREMOLO: case KR_MOTION: case KR_PWM: case KR_LFO: case KR_VARY: return FL_LOOK_SWAY;
    case KR_ECHO: case KR_ROOM: case KR_FAT: case KR_BREATH: return FL_LOOK_GHOST;
    case KR_DRIVE: case KR_BITS: case KR_FEEDBACK: case KR_RESO: case KR_GRIT: case KR_CRUNCH: case KR_RATE:
        return FL_LOOK_GRIT;
    case KR_LENGTH: case KR_ATTACK: case KR_RELEASE: case KR_SNAP: case KR_PITCH: case KR_PUNCH: case KR_PLUCK:
    case KR_WEIGHT: return FL_LOOK_HOP;
    case KR_GLIDE: case KR_SWEEP: case KR_ARP: case KR_SPEED: case KR_VIBWAIT: case KR_SLIDE: return FL_LOOK_TRAIL;
    default: return FL_LOOK_COLOUR;
    }
}
const char *fl_eng_knob_word(int part, int k)
{
    int r = P[part].kr[k & 3], i = (int)(P[part].knob[k & 3] * 7.99f);
    if (r == KR_SLIDE)
        return SLIDE_NAME[(int)(P[part].knob[k & 3] * ((float)SL_N - 0.01f))];
    if (r == KR_SHAPE)
        return SHAPE_NAME[i];
    if (r == KR_TIMBRE)
        return TMUL_NAME[(int)(P[part].knob[k & 3] * 12.99f)];
    return r == KR_ARP ? ARP_NAME[i] : r == KR_HARMONIC ? HARM_NAME[i] : 0;
}
void fl_eng_level(int part, float v) { P[part].level = fl_clamp(v, 0.0f, 1.0f); }
void fl_eng_send(int part, int which, float amount)
{
    if (part >= 0 && part < FL_NPART && which >= 0 && which < 2)
        P[part].send[which] = fl_clamp(amount, 0.0f, 2.0f);
}
float fl_eng_send_now(int part, int which)
{
    return part >= 0 && part < FL_NPART && which >= 0 && which < 2 ? P[part].send[which] : 1.0f;
}
void fl_eng_dry(int part, float amount)
{
    if (part >= 0 && part < FL_NPART)
        P[part].dry = fl_clamp(amount, 0.0f, 1.0f);
}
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
#ifndef FL_VIBE
    beat_abs = (uint32_t)b;
#endif
}
#ifndef FL_VIBE
void fl_eng_sync_bars(float beat, float bar)
{
    int32_t b = (int32_t)beat;
    if ((float)b > beat)
        b--;
    beat_abs = b < 0 ? 0u : (uint32_t)b;
    bar_beats = bar < 1.0f ? 1.0f : bar;
}
#endif
void fl_eng_click_level(float v) { click_lvl = fl_clamp(v, 0.0f, 1.0f); }

void fl_eng_init(void)
{
    int i;
#ifndef FL_VIBE
    memset(&chip, 0, sizeof chip);       /* (FM-1 2.4) SSG-EG and BAND LFO from the start: the LFO's phase too */
    beat_abs = 0;
    bar_beats = 4.0f;
#endif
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
    for (i = 0; i < 64; i++) {
        float inc = (float)(4 + (i & 3));
        int q = i >> 2;
        for (; q < 14; q++)
            inc *= 0.5f;
        for (; q > 14; q--)
            inc *= 2.0f;
        opn_dec[i] = i < 2 ? 0.0f : inc * OPN_TPC;
        opn_att[i] = i < 2 ? 1.0f : i >= 62 ? 0.0f : exp_neg(inc * 0.064539f * OPN_TPC);   /* (15/16 a step) */
    }
    opn_exp[0] = 1.0f;
    for (i = 1; i <= 64; i++)
        opn_exp[i] = opn_exp[i - 1] * 0.98923f;          /* 2^(-1/64) */
    memset(V, 0, sizeof V);
    memset(DV, 0, sizeof DV);
    memset(P, 0, sizeof P);
    memset(kmem, 0, sizeof kmem);
    memset(&fx, 0, sizeof fx);
    memset(echo_buf, 0, sizeof echo_buf);
    memset(tape, 0, sizeof tape);
    memset(rv_buf, 0, sizeof rv_buf); memset(rv_pos, 0, sizeof rv_pos); memset(rv_lp, 0, sizeof rv_lp);
    memset(rv_isc, 0, sizeof rv_isc);
    rv_t = 0;
    memset(ra0, 0, sizeof ra0); memset(ra1, 0, sizeof ra1);
    rai0 = rai1 = 0;
    rv_x1 = rv_x2 = 0.0f;
    memset(rv_hl, 0, sizeof rv_hl); memset(rv_hr, 0, sizeof rv_hr);
    memset(rv_out_l, 0, sizeof rv_out_l); memset(rv_out_r, 0, sizeof rv_out_r);
    memset(rv_fbt, 0, sizeof rv_fbt); memset(rv_sht, 0, sizeof rv_sht);
    memset(cho_buf, 0, sizeof cho_buf);
    echo_lp = echo_throw = echo_x = echo_x2 = echo_d = 0.0f;
    drum_lp = drum_lp_r = 0.0f;
    echo_pan_ph = 0.0f;
    st_wnow = st_width;
    pres_lp1 = pres_lp2 = pres_env = pres_hx = pres_hy = pres_lp3 = 0.0f;
    dpk_f = dpk_s = crn_hold = crn_hold_r = crn_acc = 0.0f;
    out_have = out_at = 0;
    out_loud = 0.0f;
    dc_l = dc_r = 0.0f;
    memset(lim_l, 0, sizeof lim_l); memset(lim_r, 0, sizeof lim_r);
    lim_g = lim_need = lim_low = 1.0f;
    lim_hold = 0;
    echo_w = cho_w = 0;
    cho_ph = 0.0f;
    rng_state = 0x1234567u;
    memset(line, 0, sizeof line);
    memset(flg_buf, 0, sizeof flg_buf);
    fx.mode = -1;
    fx.lp = 135.0f;
    fx.hp = 0.0f;
    fx.gate = fx.pump = 1.0f;
    for (i = 0; i < FL_NSPACE; i++)
        fl_eng_space(i, fl_eng_space_home(i));
    memset(sh_buf, 0, sizeof sh_buf);
    sh_w = 0;
    sh_ph = SH_D2;
    sh_lp = sh_hp = sh_out = sh_now = 0.0f;
    sh_pk = sh_env = 0.0f;
    sh_fg = 0.35f;
    wob_c = wob_c2 = 1.0f;
    wob_s = wob_s2 = wob_now = duck_env = 0.0f;
    duck_g = 1.0f;
    fx.echo_fb = space.fb;
    fx.echo_c = space.c;
    fx.echo_t = space.time;
    fx.rv_fb = space.rfb;
    fx.rv_damp = space.rdamp;
    rv_g = rv_mirror(fx.rv_fb);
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
        P[i].send[0] = P[i].send[1] = 1.0f;
        P[i].dry = P[i].dry_now = 1.0f;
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
static void opn_key_on(fl_voice *v, const uint8_t *opn);
static FL_SND_INL void voice_release(fl_voice *v, int fast)
{
    if (v->on == 1 && v->part < FL_NPART)
        P[v->part].last_at[v->src] = now_chunk;   /* a slide waits from the end of the last note, not its start */
    if (v->on) {
        if (v->on == 1 && !fast && v->part < FL_NPART && P[v->part].slide == SL_FALL) {
            v->falling = 1;              /* SLIDE FALL: let go, it falls away in half steps */
            v->stepc = 1;
            v->pitch = v->target;
        }
        v->on = 2;
        v->stage = 2;
        v->gate = 0;
        if (fast)
            v->fast = 1;
    }
}
/* the voice cap: one voice cut short (quickly let go) to make room, the oldest let go first, else the oldest held
 * (of part `own` first, -1 any). 1 when one was */
static FL_SND_RAM int voice_shed(int own)
{
    int i, best = -1, pass;
    uint32_t oldest = 0xFFFFFFFFu;
    for (i = 0; i < NV; i++)
        if (V[i].on == 2 && !V[i].fast && V[i].serial < oldest) {
            oldest = V[i].serial;
            best = i;
        }
    for (pass = own >= 0 ? 0 : 1; best < 0 && pass < 2; pass++)
        for (i = 0; i < NV; i++)
            if (V[i].on == 1 && (pass || V[i].part == own) && V[i].serial < oldest) {
                oldest = V[i].serial;
                best = i;
            }
    if (best < 0)
        return 0;
    if (V[best].on == 1)
        voice_release(&V[best], 1);
    else
        V[best].fast = 1;
    return 1;
}
static FL_SND_INL int voices_live(void)            /* the synth voices sounding that are not being cut short */
{
    int i, n = 0;
    for (i = 0; i < NV; i++)
        n += V[i].on && !V[i].fast;
    return n;
}
void fl_eng_width(float w) { st_width = fl_clamp(w, 0.0f, 1.0f); }
float fl_eng_width_now(void) { return st_width; }
void fl_eng_voice_cap(int n) { vcap = n < FL_VOICE_CAP_MIN ? FL_VOICE_CAP_MIN : n > NV ? NV : n; }
int fl_eng_voice_cap_now(void) { return vcap; }
#ifdef FL_DEBUG
void (*fl_eng_heard)(int what, int a, int b);    /* a test's ear: 0 a note (part, note), 1 a drum, 2 a click (accented) */
#define HEARD(w, a, b) do { if (fl_eng_heard) fl_eng_heard(w, a, b); } while (0)
#else
#define HEARD(w, a, b) do { } while (0)
#endif
#ifndef FL_VIBE
static float lv_next = 1.0f;            /* (FM-1 2.3) the level of the next note or drum, 1 as played (fl_eng_lv) */
void fl_eng_lv(float lv) { lv_next = lv; }
#endif
void fl_eng_note_on(int part, int note, float vel, int src, int gate)
{
#ifndef FL_VIBE
    float lv = lv_next;                  /* (taken at once: a note that does not start does not pass it on) */
#endif
    fl_part *pp = &P[part];
    fl_voice *v = 0;
    const fl_patch *p = pp->p;
    float from = (float)note;
    int i, best = -1;
    uint32_t oldest = 0xFFFFFFFFu;
#ifndef FL_VIBE
    lv_next = 1.0f;
#endif
    HEARD(0, part, note);
    if (part == FL_DRUMS || !p)
        return;
    src &= FL_NSRC - 1;
    note = note < 0 ? 0 : note > 120 ? 120 : note;
    if ((pp->slide == SL_OLD && pp->glide > 0.001f) || pp->slide == SL_LEGATO || pp->slide == SL_STEPS ||
        pp->slide == SL_ALWAYS) {
        int vi = pp->mono[src];
        if (vi >= 0 && V[vi].on == 1 && V[vi].part == part && V[vi].src == src) {   /* legato: the same voice slides on */
            V[vi].target = (float)note;
            V[vi].note = (uint8_t)note;
            V[vi].gate = gate;
            V[vi].vib0 = V[vi].age;      /* and its late vibrato waits again, as on a new note */
            V[vi].vibg = 0.0f;
            V[vi].stepc = 0;             /* STEPS: the first half step at once */
            pp->last[src] = (float)note;
            pp->last_at[src] = now_chunk;
            return;
        }
        if ((pp->slide == SL_OLD || pp->slide == SL_ALWAYS) && pp->last[src] >= 0.0f &&
            now_chunk - pp->last_at[src] < (uint32_t)(1.5f * CTL_RATE))
            from = pp->last[src];        /* a note after a long rest starts clean (LEGATO, STEPS: any not held) */
    } else if (pp->slide == SL_SCOOP)
        from = (float)note - 2.0f;       /* up into every note from a whole step below */
    if (part == FL_BASS)                 /* one bass note at a time from each player */
        for (i = pp->first; i < pp->first + pp->cap; i++)
            if (V[i].on && V[i].src == src)
                voice_release(&V[i], 1);
    for (i = pp->first; i < pp->first + pp->cap; i++)      /* the same note again from the same player: that voice */
        if (V[i].on == 1 && V[i].note == note && V[i].src == src)
            voice_release(&V[i], 1);
    if (vcap < NV && voices_live() >= vcap)
        FL_SND_FAR(voice_shed)(part);        /* (the voice cap: room made first) */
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
        float y = v->on ? v->ylast : 0.0f;
        memset(v, 0, sizeof *v);
        v->eout = keep;
        v->env = keep;
        if (y != 0.0f) {                 /* (and its sound from where it was: see voice_run) */
            v->xd = y;
            v->xs = 2;
        }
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
    v->sweep = pp->sweep;
    v->dsw = 1.0f;
    v->gate = gate;
    v->serial = ++serial;
    v->pha = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f) * (p->wa == W_SAW ? 1.0f : 0.0f);
    v->phb = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f) * (p->wb == W_SAW ? 1.0f : 0.0f);
    v->lfo = (float)(rng() & 0xFFFFu) * (1.0f / 65536.0f);
    v->tg = 1.0f;
    v->pk = v->pk2 = 1.0f;
    v->chf = 1.0f;
    v->ns = (v->serial * 2654435761u) | 1u;      /* (not rng(): the saws' phases stay as they were) */
    if (pp->vary > 0.002f) {             /* VARY: this note's roll, wider the further right (the last fifth: wild) */
        float w = pp->vary, wild = w > 0.8f ? (w - 0.8f) * 5.0f : 0.0f;
        float r1 = (float)(rng() >> 8) * (2.0f / 16777216.0f) - 1.0f, r2 = (float)(rng() >> 8) * (2.0f / 16777216.0f) - 1.0f;
        float r3 = (float)(rng() >> 8) * (2.0f / 16777216.0f) - 1.0f, r4 = (float)(rng() >> 8) * (2.0f / 16777216.0f) - 1.0f;
        v->vp = r1 * (0.25f * w + 0.5f * wild);                    /* a quarter tone, wild: three quarters */
        v->vb = semi_ratio(r2 * (9.0f * w + 9.0f * wild));
        v->vg = semi_ratio(r3 * 7.0f * w);                         /* (a level ratio: up to 3.5 dB either way) */
        v->vl = semi_ratio(r4 * (14.0f * w + 10.0f * wild));
        if (wild > 0.0f && (rng() >> 24) < (uint32_t)(wild * 40.0f))
            v->vp += (rng() & 0x100u) ? 12.0f : -12.0f;            /* and now and then an octave out */
    } else {
        v->vp = 0.0f;
        v->vb = v->vg = v->vl = 1.0f;
    }
#ifndef FL_VIBE
    v->vg *= lv;                         /* FADE: a layer further back, quieter */
    v->dim = 1.0f - lv;
#endif
    if (p->wa == W_OPN)
        opn_key_on(v, p->opn);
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
int fl_eng_note_move(int part, int from, int to, int src)
{
    fl_part *pp = &P[part];
    int i;
    from = from < 0 ? 0 : from > 120 ? 120 : from;
    to = to < 0 ? 0 : to > 120 ? 120 : to;
    src &= FL_NSRC - 1;
    for (i = pp->first; i < pp->first + pp->cap; i++)
        if (V[i].on == 1 && V[i].note == from && V[i].src == src && V[i].part == part) {
            HEARD(0, part, to);
            V[i].note = (uint8_t)to;     /* at once: no slide, no new attack (a chip's register written anew) */
            V[i].pitch = V[i].target = (float)to;
            V[i].stepc = 0;
            pp->last[src] = (float)to;
            return 1;
        }
    return 0;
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
#ifdef FL_VIBE
/* (VIBE 2.10.2) what the echo, the room, the chorus and the effects still hold is gone. It cuts, so the app has faded what
 * is heard. What is set stays set, and the voices are fl_eng_all_off's */
void fl_eng_hush(void)
{
    memset(echo_buf, 0, sizeof echo_buf);
    echo_lp = echo_throw = echo_x = echo_x2 = echo_d = 0.0f;
    memset(rv_buf, 0, sizeof rv_buf); memset(rv_lp, 0, sizeof rv_lp);
    memset(ra0, 0, sizeof ra0); memset(ra1, 0, sizeof ra1);
    rv_x1 = rv_x2 = 0.0f;
    memset(rv_hl, 0, sizeof rv_hl); memset(rv_hr, 0, sizeof rv_hr);
    memset(rv_out_l, 0, sizeof rv_out_l); memset(rv_out_r, 0, sizeof rv_out_r);
    memset(rv_fbt, 0, sizeof rv_fbt); memset(rv_sht, 0, sizeof rv_sht);
    memset(sh_buf, 0, sizeof sh_buf);
    sh_lp = sh_hp = sh_out = sh_pk = sh_env = 0.0f;
    memset(cho_buf, 0, sizeof cho_buf);
    memset(tape, 0, sizeof tape);
    memset(line, 0, sizeof line);
    memset(flg_buf, 0, sizeof flg_buf);
}
#endif
void fl_eng_release(int part, int src)   /* what one player holds, let go as a key let go would be */
{
    int i;
    src &= FL_NSRC - 1;
    for (i = 0; i < NV; i++)
        if (V[i].on == 1 && V[i].src == src && (part < 0 || V[i].part == part))
            voice_release(&V[i], 0);
}
/* (VIBE 2.5.0) what sounds, for MIDI out: a voice held (a key down or its gate open) and its note, and how many times
 * each drum has been struck */
static uint8_t dhits[FL_NDRUM];
static float dhvel[FL_NDRUM];
int fl_eng_nvoice(void) { return NV; }
int fl_eng_voice(int i, int *part, int *note, uint32_t *id, float *vel)
{
    const fl_voice *v = &V[i];
    if (i < 0 || i >= NV || v->on != 1 || v->part >= FL_NPART)
        return 0;
    *part = v->part;
    *note = v->note;
    *id = v->serial;
#ifndef FL_VIBE
    *vel = v->vel * (1.0f - v->dim);     /* (MIDI out: a faded layer's notes as soft as they sound) */
#else
    *vel = v->vel;
#endif
    return 1;
}
unsigned fl_eng_drum_hits(int drum, float *vel)
{
    *vel = dhvel[drum & 15];
    return dhits[drum & 15];
}
void fl_eng_drum(int drum, float vel)
{
    const fl_drum *d;
    fl_dvoice *v = 0;
    int i, best = 0;
    uint32_t oldest = 0xFFFFFFFFu;
#ifndef FL_VIBE
    float lv = lv_next;
    lv_next = 1.0f;
#endif
    HEARD(1, drum, 0);
    drum &= 15;
    dhits[drum]++;
#ifndef FL_VIBE
    dhvel[drum] = vel * lv;
#else
    dhvel[drum] = vel;
#endif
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
#ifndef FL_VIBE
    v->vel *= lv;                        /* FADE: a layer further back, quieter (below the floor a hit has) */
#endif
    v->fe = 1.0f;
    v->nfe = 1.0f;
    v->te = d->tlev > 0.0f ? 1.0f : 0.0f;
    v->ne = d->nlev > 0.0f ? 1.0f : 0.0f;
    v->natt = d->natt > 0.0f ? 0.0f : 1.0f;
    v->burst = d->burst;
    v->serial = ++serial;
    v->s = kit_samp(P[FL_DRUMS].patch, drum);
    if (v->s) {                          /* the game's own drum in place of the synth one */
        v->te = v->ne = 0.0f;
        v->burst = 0;
        v->se = 1.0f;
    }
    else
        v->vel *= drum_trim(d);
}
void fl_eng_click(int accent)
{
    HEARD(2, accent, 0);
    click_inc = (accent ? 1976.0f : 1319.0f) / SRF;
    click_env = accent ? 1.0f : 0.7f;
    click_ph = 0.0f;
}
/* the hat party's fanfare: up two octaves of the chord on two pulse waves, a step a 75 ms, then the top note held with
 * a late vibrato. It is nobody's part and goes into no loop */
static struct { int8_t step; uint8_t note[7]; float t, ph1, ph2, env; } fan = {7, {0}, 0, 0, 0, 0};
int fl_eng_space_home(int k)
{
    static const uint8_t HOME[FL_NSPACE] = {3, 5, 6, 0, 5, 0, 0, 5};    /* today's: a dotted eighth, 0.45, 0.86, 0.35, 0.45 */
    return k < 0 || k >= FL_NSPACE ? 0 : HOME[k];
}
int fl_eng_space_n(int k) { return k == FL_SP_TIME ? 6 : 11; }
void fl_eng_space(int k, int v)
{
    static const float TONE[11] = {0.06f, 0.09f, 0.13f, 0.18f, 0.25f, 0.35f, 0.45f, 0.56f, 0.68f, 0.82f, 0.98f};
    v = v < 0 ? 0 : v >= fl_eng_space_n(k) ? fl_eng_space_n(k) - 1 : v;
    switch (k) {
    case FL_SP_TIME: space.time = v; break;
    case FL_SP_REPEATS: space.fb = 0.10f + 0.07f * (float)v; break;
    case FL_SP_SIZE: space.rfb = 0.74f + 0.02f * (float)v; break;
    case FL_SP_SHIMMER: space.shim = 0.1f * (float)v; break;      /* (of the most the room can take: chunk()) */
    case FL_SP_TONE: space.c = TONE[v]; break;
    case FL_SP_WOBBLE: space.wob = 14.0f * (float)v; break;      /* samples the time drifts by, at most */
    case FL_SP_DUCK: space.duck = 0.085f * (float)v; break;
    default: space.rdamp = 0.15f + 0.06f * (float)v; break;
    }
}
const char *fl_eng_space_val(int k, int v, char *buf)
{
    static const char *const T[6] = {"1/16", "1/8T", "1/8", "1/8.", "1/4", "1/4."};
    if (k == FL_SP_TIME)
        return T[v < 0 ? 0 : v > 5 ? 5 : v];
    if (v <= 0 && (k == FL_SP_SHIMMER || k == FL_SP_WOBBLE || k == FL_SP_DUCK))
        return "OFF";
    buf[0] = (char)(v >= 10 ? '1' : '0' + v);
    buf[1] = v >= 10 ? '0' : 0;
    buf[2] = 0;
    return buf;
}

void fl_eng_fanfare(int root, int third, int fifth)
{
    static const int8_t OCT[7] = {0, 0, 0, 12, 12, 12, 24};
    int i;
    HEARD(3, root, 0);
    for (i = 0; i < 7; i++) {
        int n = root + OCT[i] + (i % 3 == 1 ? third : i % 3 == 2 ? fifth : 0);
        fan.note[i] = (uint8_t)(n < 24 ? 24 : n > 108 ? 108 : n);
    }
    fan.step = 0;
    fan.t = 0.0f;
    fan.env = 1.0f;
}
static FL_SND_RAM void fanfare(float *l, float *r)
{
    int i;
    for (i = 0; i < CH && fan.step < 7; i++) {
        float hz, a, b, len = fan.step < 6 ? 0.075f : 0.9f;
        if (fan.step == 6 && fan.t > 0.15f)              /* the top note: its vibrato comes late */
            hz = pitch_hz((float)fan.note[6] + 0.25f * sin01(fan.t * 6.0f));
        else
            hz = note_hz[fan.note[fan.step]];
        fan.ph1 += hz * (1.0f / SRF);
        fan.ph2 += hz * (0.5015f / SRF);                 /* (an octave under, a hair off: wide) */
        if (fan.ph1 >= 1.0f) fan.ph1 -= 1.0f;
        if (fan.ph2 >= 1.0f) fan.ph2 -= 1.0f;
        a = (fan.ph1 < 0.25f ? 1.0f : -0.333f) * fan.env * 0.17f;
        b = (fan.ph2 < 0.5f ? 1.0f : -1.0f) * fan.env * 0.07f;
        l[i] += 0.62f * a + 0.38f * b;
        r[i] += 0.38f * a + 0.62f * b;
        fan.env *= fan.step < 6 ? 0.99985f : 0.99992f;
        fan.t += 1.0f / SRF;
        if (fan.t >= len) {
            fan.t = 0.0f;
            fan.env = fan.step < 5 ? 1.0f : 0.9f;
            fan.step++;
        }
    }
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
int fl_eng_steps(int part) { return part > FL_DRUMS && part < FL_NPART && P[part].p->steps; }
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
static inline FL_SND_RAM float blep(float t, float d, float inv)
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
static FL_SND_RAM float osc_run(int wave, float ph, float d, float pw, float *out)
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
    case W_TRI4: {                       /* the console's triangle: sixteen levels, 32 steps a cycle. (2.0) Each step's
                                          * edge band-limited (polyBLEP, as the pulse's) while the steps are two samples
                                          * or more apart; from there (F5 up) to one sample apart (F6) the steps fade into
                                          * a plain triangle, which is what is left of them under half the sample rate:
                                          * they had folded back as a buzz 25 to 30 dB under the note */
        float ds = d * 32.0f, ids = 1.0f / ds, wst = ds < 0.5f ? 1.0f : ds < 1.0f ? 2.0f - ds - ds : 0.0f;
        for (i = 0; i < CH; i++) {
            float t;
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            t = ph - 0.5f;
            t = 4.0f * (t < 0.0f ? -t : t) - 1.0f;
            if (wst > 0.0f) {
                float sp = ph * 32.0f, fp, s, u;
                int32_t q = (int32_t)sp, q1;
                q = q > 31 ? 31 : q;
                fp = sp - (float)q;
                q1 = (q + 1) & 31;
                s = (float)(q < 16 ? 15 - q : q - 16) * (2.0f / 15.0f) - 1.0f;   /* 15 down to 0, 0 up to 15 */
                if (fp < ds && (q & 15)) {               /* the edge this step began with (a level down, or up) */
                    u = fp * ids;
                    s += (q < 16 ? -1.0f / 15.0f : 1.0f / 15.0f) * (u + u - u * u - 1.0f);
                }
                if (fp > 1.0f - ds && (q1 & 15)) {       /* and the next one's */
                    u = (fp - 1.0f) * ids;
                    s += (q1 < 16 ? -1.0f / 15.0f : 1.0f / 15.0f) * (u * u + u + u + 1.0f);
                }
                t += wst * (s - t);
            }
            out[i] = t;
        }
        break;
    }
    case W_WAVE: {                       /* (pw: the shape) */
        int w = (int)pw & 7;
        const uint8_t *t = WAVES[w];
        float m = WAVE_MEAN[w], gn = WAVE_GAIN[w];
        for (i = 0; i < CH; i++) {
            ph += d;
            if (ph >= 1.0f)
                ph -= 1.0f;
            out[i] = ((float)t[(int32_t)(ph * 32.0f) & 31] - m) * gn;
        }
        break;
    }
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

/* ------------------------------------------------------------- the YM2612 --- */
/* the chip's key code for a note: its octave block times four, and where in the octave it is (C to F, F# to G#, A to
 * A#, B), which the envelope rates speed up by as KS says */
static FL_SND_INL int opn_kc(float note)
{
    static const uint8_t PART[12] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3};
    int n = (int)note, b;
    n = n < 0 ? 0 : n > 120 ? 120 : n;
    b = n / 12 - 1;
    b = b < 0 ? 0 : b > 7 ? 7 : b;
    return b * 4 + PART[n % 12];
}
/* an operator's detune (DT, -3..3) at a key code, as the chip adds it to the note's frequency before the multiple:
 * a fixed number of the chip's frequency steps (53267 / 2^20 Hz), more as the key goes up (Nuked-OPN2's table) */
static FL_SND_RAM float opn_dt_hz(int kc, int dt)
{
    static const uint8_t DET[8] = {16, 17, 19, 20, 22, 24, 27, 29};
    int l = dt < 0 ? -dt : dt, sum, det;
    if (!l)
        return 0.0f;
    kc = kc > 28 ? 28 : kc;
    sum = (kc >> 2) + 9 + ((l == 3) | (l & 2));
    det = DET[((sum & 1) << 2) | (kc & 3)] >> (9 - (sum >> 1));
    return (float)(dt < 0 ? -det : det) * (53267.0f / 1048576.0f);
}
static inline FL_SND_INL int opn_rate(int r5, int ks)
{
    int r = r5 ? r5 + r5 + ks : 0;
    return r > 63 ? 63 : r;
}
/* an attenuation (1024ths of 96 dB) as a level */
static inline FL_SND_RAM float opn_lvl(float u)
{
    int32_t n;
    if (u >= 1023.0f)
        return 0.0f;
    n = (int32_t)u;
    {
        float l = opn_exp[n & 63];
        n >>= 6;
        while (n--)
            l *= 0.5f;
        return l;
    }
}
/* a key on: every operator from silence, its phase from the start, as the chip does */
static void opn_key_on(fl_voice *v, const uint8_t *opn)
{
    int k;
    v->opn = opn;
    for (k = 0; k < 4; k++) {
        v->oph[k] = 0.0f;
        v->oatt[k] = 1023.0f;
        v->ost[k] = 0;
        v->oamp[k] = 0.0f;
    }
    v->ofb1 = v->ofb2 = 0.0f;
#ifndef FL_VIBE
    v->ssge = v->ssgd = 0;
#endif
}
/* the carriers of each algorithm (bit k: operator k + 1 is heard) */
static const uint8_t OPN_CAR[8] = {0x8, 0x8, 0x8, 0x8, 0xA, 0xE, 0xE, 0xF};
/* WOBBLE: the YM2612's LFO speeds (Hz) and its pitch depths (PMS, cents either way), as the chip has them */
static const float LFO_HZ[8] = {3.98f, 5.56f, 6.02f, 6.37f, 6.88f, 9.63f, 48.1f, 72.2f};
#ifndef FL_VIBE
/* (FM-1 2.4) SSG-EG in time. Where a shape that lasts cyc beats is now, 0..1, counted from the start of the player's
 * two bars (so a round of a bar or two starts on a bar line in every meter, and one that does not fit two bars evenly,
 * a half note in 7/8, starts again there) */
static FL_SND_RAM float chip_phase(float cyc)
{
    float t = ((float)(beat_abs & 0xFFFFu) + beat_pos) / cyc;
    t -= (float)(int32_t)t;
    return t < 0.0f ? 0.0f : t > 0.9999f ? 0.9999f : t;
}
/* a shape at t (0..1 of its RATE) as what it takes off the level, in the chip's 1024ths of 96 dB (512: 48 dB down,
 * as far as the chip's SSG-EG goes; 1023: gone). The four that repeat: t is how far through one round, a SWAY being
 * down and up again in one; the four that run once: past 1 it has ended, as it stays */
static FL_SND_RAM float ssg_att(int mode, float t)
{
    switch (mode & 7) {
    case 0: return 512.0f * t;                                                   /* REPEAT */
    case 2: return t < 0.5f ? 1024.0f * t : 1024.0f * (1.0f - t);               /* SWAY */
    case 4: return 512.0f * (1.0f - t);                                          /* RISE */
    case 6: return t < 0.5f ? 512.0f - 1024.0f * t : 1024.0f * t - 512.0f;      /* SWAY UP */
    case 1: return t < 1.0f ? 512.0f * t : 1023.0f;                              /* ONCE */
    case 3: return t < 1.0f ? 512.0f * t : 0.0f;                                 /* ONCE BACK */
    case 5: return t < 1.0f ? 512.0f * (1.0f - t) : 0.0f;                        /* SWELL */
    default: return t < 1.0f ? 512.0f * (1.0f - t) : 1023.0f;                    /* RISE CUT */
    }
}
/* the shape on voice v now. One that repeats in time is the song's, the same on every note; one that runs once
 * counts from the note's start, or from when the effect came on if that was later. At the CHIP pace a sound that is
 * not the chip's takes the pace of its own decay */
static FL_SND_RAM float ssg_voice(const fl_voice *v, const fl_part *pp)
{
    uint32_t from = now_chunk - v->age;
    float t, cyc_ch;
    if (chip.cyc > 0.0f) {
        if (!(chip.mode & 1))
            return chip.sh;
        cyc_ch = chip.cyc / (CHF * beat_inc);
    } else
        cyc_ch = fl_clamp(0.35f * v->p->dec * pp->len, 0.02f, 2.0f) * CTL_RATE;
    if ((int32_t)(chip.t0 - from) > 0)
        from = chip.t0;
    t = (float)(now_chunk - from) / cyc_ch;
    if (!(chip.mode & 1))
        t -= (float)(int32_t)t;
    return ssg_att(chip.mode, t);
}
#endif
/* one chunk of a W_OPN voice into a[]: returns 0 once every carrier has died away */
static FL_SND_RAM int opn_run(fl_voice *v, const fl_part *pp, float da, float *a)
{
    const uint8_t *pt = v->opn;
    int alg = pt[0] & 7, car = OPN_CAR[alg], k, i, alive = 0;
    float cn = 0.0f, cd = 0.0f, fl = v->on == 2 && voices_busy >= BUSY ? 0.004f : 0.0005f;
    int kc = opn_kc(v->target);
    float lv0[4], dl[4], d[4], len = pp->len * v->vl > 0.05f ? pp->len * v->vl : 0.05f, ilen = 1.0f / len;
    float fb = pp->fb, m1 = v->ofb1, m2 = v->ofb2;
    float ph0 = v->oph[0], ph1 = v->oph[1], ph2 = v->oph[2], ph3 = v->oph[3];
    float pl = pp->pluck, fat = pp->fat;
#ifndef FL_VIBE
    float ssh = chip.on && chip.cyc > 0.0f ? ssg_voice(v, pp) : 0.0f;   /* SSG-EG in time: the shape on this voice */
    int rst = 0;                         /* SSG-EG's REPEAT and RISE at the chip's pace: the phases begun again */
#endif
    static const int8_t FAT_DT[4] = {3, -3, 2, -2};
    static const float FAT_C[4] = {0.0f, 11.0f, -8.0f, 15.0f};      /* FAT's cents a side, at its top */
    for (k = 0; k < 4; k++) {            /* each operator's envelope, a chunk on */
        const uint8_t *o = pt + 2 + k * O_N;
        int ks = kc >> (3 - (o[O_KS] & 3)), modr = !(car >> k & 1);
        float u = v->oatt[k], sl = o[O_SL] >= 15 ? 992.0f : (float)o[O_SL] * 32.0f, lvl, hold = 1.0f;
        int d1r = o[O_D1R], d2r = o[O_D2R];
        if (modr && pl != 0.0f) {        /* PLUCK: the bending operators held (left) or snapping shut (right) */
            if (pl > 0.0f) {
                d1r += (int)((float)(31 - d1r) * pl * 0.85f + 0.5f);
                d2r += (int)((float)(28 - (d2r > 28 ? 28 : d2r)) * pl * 0.5f + 0.5f);
                sl += (992.0f - sl) * pl * 0.7f;
            } else {                     /* (slower and shallower all the way, not in the chip's whole steps of
                                            rate, which left a stretch of the knob doing nothing) */
                float q = 1.0f + pl;
                hold = q * q;
                sl *= q;
            }
        }
#ifndef FL_VIBE
        int sg = chip.on && (chip.where == 2 || (chip.where == 1) == modr) ? chip.mode : 0;
        int scyc = sg && chip.cyc <= 0.0f;  /* SSG-EG at the chip's pace: this envelope runs the chip's way */
        float uo;
        if ((v->ssge >> k & 1) && !scyc) {  /* (let go: the envelope goes on from where it is heard) */
            if ((v->ssgd >> k & 1) ^ (v->ssgm >> 2 & 1)) {
                u = 512.0f - u;
                if (u < 0.0f)
                    u += 1024.0f;
            }
            if (v->ost[k] == 4)
                v->ost[k] = 2;
            v->ssge &= (uint8_t)~(1u << k);
        } else if (scyc && !(v->ssge >> k & 1)) {
            v->ssge |= (uint8_t)(1u << k);
            v->ssgd &= (uint8_t)~(1u << k);
        }
        if (scyc) {
            if (v->stage == 2 && v->ost[k] != 3 && ((v->ssgd >> k & 1) ^ (sg >> 2 & 1))) {
                u = 512.0f - u;          /* a key let go: the release starts where the level is heard, as the
                                            chip's (and runs four times quicker, to 48 dB down) */
                if (u < 0.0f)
                    u += 1024.0f;
            }
            v->ssgm = (uint8_t)sg;
        }
#endif
        if (v->stage == 2 && v->ost[k] != 3)
            v->ost[k] = 3;
        switch (v->ost[k]) {
        case 0: {                        /* (the chip rounds each step of an attack up, a whole step at the least:
                                            on average half a step more than a sixteenth, so what falls as a curve
                                            is u + 9, and an attack ends as the chip's does, not crawling at the top) */
            int r = opn_rate(o[O_AR], ks);
            u = (u + 9.0f) * opn_att[r] - 9.0f;
            if (u < 0.5f) {
                u = 0.0f;
                v->ost[k] = 1;
            }
            break;
        }
        case 1:
#ifndef FL_VIBE
            u += opn_dec[opn_rate(d1r, ks)] * ilen * hold * (scyc ? 4.0f : 1.0f);
#else
            u += opn_dec[opn_rate(d1r, ks)] * ilen * hold;
#endif
            if (u >= sl) {
                u = sl;
                v->ost[k] = 2;
            }
            break;
        case 2:
#ifndef FL_VIBE
            u += opn_dec[opn_rate(d2r, ks)] * ilen * hold * (scyc ? 4.0f : 1.0f);
#else
            u += opn_dec[opn_rate(d2r, ks)] * ilen * hold;
#endif
            break;
#ifndef FL_VIBE
        case 4:                          /* SSG-EG's ONCE BACK and SWELL: held at the top until let go */
            break;
#endif
        default: {                       /* (a release no slower than rate 28: about two seconds, not the ten some
                                            of the games' tones ring for, which a loop would pile up) */
            int r = opn_rate(o[O_RR] * 2 + 1, ks);
#ifndef FL_VIBE
            u += opn_dec[r < 28 ? 28 : r] * ilen * (scyc ? 4.0f : 1.0f);
            if (scyc && u >= 512.0f)
                u = 1023.0f;
#else
            u += opn_dec[r < 28 ? 28 : r] * ilen;
#endif
            break;
        }
        }
#ifndef FL_VIBE
        /* SSG-EG at the chip's pace (Nuked-OPN2's): 48 dB down, the shape acts. Its second bit turns the envelope
         * round each time (SWAY), both low bits turn it once (ONCE BACK, RISE CUT); with the first bit clear it begins
         * again with a new attack (and with both clear, the operator's phase from the start: REPEAT, RISE); with it
         * set it is held at the top (ONCE BACK, SWELL) or gone (ONCE, RISE CUT) */
        if (scyc && v->stage != 2 && (v->ost[k] == 1 || v->ost[k] == 2) && u >= 512.0f) {
            int m3 = sg & 3;
            if (m3 == 2)
                v->ssgd ^= (uint8_t)(1u << k);
            else if (m3 == 3)
                v->ssgd |= (uint8_t)(1u << k);
            if (!(sg & 1)) {
                u = 512.0f;
                v->ost[k] = 0;
                if (!m3)
                    rst |= 1 << k;
            } else if ((sg & 7) == 3 || (sg & 7) == 5) {
                u = 512.0f;
                v->ost[k] = 4;
            } else {
                u = 1023.0f;
                v->ost[k] = 3;
            }
        }
#endif
        if (u > 1023.0f)
            u = 1023.0f;
        v->oatt[k] = u;
#ifndef FL_VIBE
        uo = u;                          /* the envelope as heard: turned round while the key is down */
        if (scyc && v->stage != 2 && ((v->ssgd >> k & 1) ^ (sg >> 2 & 1))) {
            uo = 512.0f - u;
            if (uo < 0.0f)
                uo += 1024.0f;
        }
        {
            float sa = sg && !scyc ? ssh : 0.0f;      /* SSG-EG in time, and BAND LFO's tremolo, on top */
            if (chip.am > 0.0f && (chip.amw ? modr : !modr))
                sa += chip.am;
            lvl = opn_lvl(uo + (float)o[O_TL] * 8.0f + sa);
            if (car >> k & 1) {
                float le = sa > 0.0f ? opn_lvl(uo + (float)o[O_TL] * 8.0f) : lvl;
                if (v->ost[k] == 0 || (le > 0.0002f && le * v->p->level > fl) ||
                    (scyc && v->stage != 2 && v->ost[k] != 3))
                    alive = 1;           /* (an effect's dip is not the note's end) */
            }
        }
#else
        lvl = opn_lvl(u + (float)o[O_TL] * 8.0f);
#endif
        if (car >> k & 1) {
            cn += lvl;                   /* (how far down its envelope the tone is: what WEIGHT, BREATH and GRIT
                                            follow, so they die with it) */
            cd += opn_lvl((float)o[O_TL] * 8.0f);
#ifdef FL_VIBE
            if (v->ost[k] == 0 || (lvl > 0.0002f && lvl * v->p->level > fl))
                alive = 1;               /* (gone under -74 dB as made, or -66 dB as heard, or with many voices
                                            sounding -48 dB as heard once let go: it is done) */
#endif
            lvl *= 1.0f - 0.5f * pp->wam;  /* (and half as much on the carriers: a tremolo, at the top a growl) */
        } else                           /* a modulator's full level bends its carrier four whole cycles; WOBBLE's
                                            level swing works here, on the tone (the chip's AMS on a modulator) */
            lvl *= pp->bright * v->vb * 4.0f * (1.0f - pp->wam);
        lv0[k] = v->oamp[k];
        dl[k] = (lvl - lv0[k]) * (1.0f / CHF);
        v->oamp[k] = lvl;
        {
            float mul = k == pp->tmod ? pp->tmul : o[O_MUL] ? (float)o[O_MUL] * 0.5f : 0.5f;
            int dt = (int)o[O_DT] - 3;
            float cents = 0.0f;
            if (fat < 0.0f)              /* FAT: left, the detunes go (a pure tone); right, they spread and beat */
                dt = (int)((float)dt * (1.0f + fat) + (dt < 0 ? -0.5f : 0.5f));
            else if (fat > 0.0f) {
                dt += (int)((float)FAT_DT[k] * fat + (FAT_DT[k] < 0 ? -0.5f : 0.5f));
                dt = dt < -3 ? -3 : dt > 3 ? 3 : dt;
                cents = FAT_C[k] * fat;
            }
            d[k] = fl_clamp((da * (1.0f + cents * 0.00057779f) + opn_dt_hz(kc, dt) * (1.0f / SRF)) * mul, 0.0f, 0.45f);
        }
    }
#ifndef FL_VIBE
    if (rst) {                           /* (SSG-EG's REPEAT and RISE begin each round from the operator's start) */
        if (rst & 1)
            ph0 = 0.0f;
        if (rst & 2)
            ph1 = 0.0f;
        if (rst & 4)
            ph2 = 0.0f;
        if (rst & 8)
            ph3 = 0.0f;
    }
#endif
    v->ce0 = v->ce1;
    v->ce1 = cd > 0.0f ? cn / cd : 0.0f;
    /* the first operator hears the mean of its last two outputs, FEEDBACK cycles at full level (its outputs are kept
     * as they bend: four cycles at full level when it is a modulator) */
    fb = fb > 0.0005f ? fb * 0.5f * ((car & 1) ? 1.0f : 0.25f) : 0.0f;
    /* (the phases run on through the chunk, at most 32 x 0.45 cycles, and come back under 1 after it: no test a
     * sample) */
#define OPN_STEP                                                                                                   \
    ph0 += d[0]; ph1 += d[1]; ph2 += d[2]; ph3 += d[3];                                                           \
    l0 += dl[0]; l1 += dl[1]; l2 += dl[2]; l3 += dl[3];                                                           \
    o0 = l0 * sin_op(ph0 + fb * (m1 + m2)); m2 = m1; m1 = o0
    {
        float l0 = lv0[0], l1 = lv0[1], l2 = lv0[2], l3 = lv0[3], o0, o1, o2, y;
        switch (alg) {
        case 0: for (i = 0; i < CH; i++) { OPN_STEP; o1 = l1 * sin_op(ph1 + o0); o2 = l2 * sin_op(ph2 + o1);
                    a[i] = l3 * sin_op(ph3 + o2); } break;
        case 1: for (i = 0; i < CH; i++) { OPN_STEP; o1 = l1 * sin_op(ph1); o2 = l2 * sin_op(ph2 + o0 + o1);
                    a[i] = l3 * sin_op(ph3 + o2); } break;
        case 2: for (i = 0; i < CH; i++) { OPN_STEP; o1 = l1 * sin_op(ph1); o2 = l2 * sin_op(ph2 + o1);
                    a[i] = l3 * sin_op(ph3 + o0 + o2); } break;
        case 3: for (i = 0; i < CH; i++) { OPN_STEP; o1 = l1 * sin_op(ph1 + o0); o2 = l2 * sin_op(ph2);
                    a[i] = l3 * sin_op(ph3 + o1 + o2); } break;
        case 4: for (i = 0; i < CH; i++) { OPN_STEP; o2 = l2 * sin_op(ph2);
                    a[i] = l1 * sin_op(ph1 + o0) + l3 * sin_op(ph3 + o2); } break;
        case 5: for (i = 0; i < CH; i++) { OPN_STEP;
                    y = l1 * sin_op(ph1 + o0) + l2 * sin_op(ph2 + o0) + l3 * sin_op(ph3 + o0);
                    a[i] = fl_clamp(y, -1.0f, 1.0f); } break;
        case 6: for (i = 0; i < CH; i++) { OPN_STEP;
                    y = l1 * sin_op(ph1 + o0) + l2 * sin_op(ph2) + l3 * sin_op(ph3);
                    a[i] = fl_clamp(y, -1.0f, 1.0f); } break;
        default: for (i = 0; i < CH; i++) { OPN_STEP;
                    y = o0 + l1 * sin_op(ph1) + l2 * sin_op(ph2) + l3 * sin_op(ph3);
                    a[i] = fl_clamp(y, -1.0f, 1.0f); } break;
        }
    }
#undef OPN_STEP
    if (pp->grit > 0.002f) {             /* GRIT: the YM2612's 9-bit DAC and its "ladder": a step either side of 0
                                            (Nuked-OPN2: a channel's out + 4 or out - 3, over 4), past a third of
                                            the way the step grows and the bits go. The steps shrink with the
                                            tone's envelope, three quarters as fast (in dB): a fading note grows
                                            grittier but its grit fades too, never a floor of buzz left when the
                                            tone has gone */
        float g = pp->grit, off = 3.5f * (g < 0.3333f ? g * 3.0f : 1.0f + (g - 0.3333f) * 6.0f);
        float step = g > 0.5f ? semi_ratio((g - 0.5f) * 72.0f) : 1.0f;
        float s0 = fl_sqrt(v->ce0), s1 = fl_sqrt(v->ce1), oc, doc, gs;
        s0 *= fl_sqrt(s0);               /* (ce^0.75) */
        s1 *= fl_sqrt(s1);
        oc = off * s0;                   /* the ladder's step glides across the chunk; the grid of the bits is the
                                            chunk's own (where the envelope ends it) */
        doc = off * (s1 - s0) * (1.0f / CHF);
        gs = step * (s1 > 0.001f ? s1 : 0.001f);
        {
            float igs = 1.0f / gs;
            for (i = 0; i < CH; i++) {
                float x = a[i] * 256.0f, q;
                oc += doc;
                if (x == 0.0f)
                    continue;
                q = (float)(int32_t)(x * igs + (x < 0.0f ? -1.0f : 0.0f)) * gs;    /* (the chip truncates) */
                a[i] = (q + (x > 0.0f ? oc : -oc)) * (1.0f / 256.0f);
            }
        }
    }
    v->oph[0] = ph0 - (float)(int32_t)ph0;
    v->oph[1] = ph1 - (float)(int32_t)ph1;
    v->oph[2] = ph2 - (float)(int32_t)ph2;
    v->oph[3] = ph3 - (float)(int32_t)ph3;
    v->ofb1 = m1;
    v->ofb2 = m2;
    return alive;
}

/* one voice's chunk, added to its part's bus */
static FL_SND_RAM void voice_run(fl_voice *v)
{
    const fl_patch *p = v->p;
    fl_part *pp = &P[v->part];
    float a[CH], b[CH];
    float pitch, hz, da, db, pw, e0, e1, de, g, mix = pp->mix, len = pp->len * v->vl;
    int i;

    /* the gate: a loop's note lets go by itself */
    if (v->gate > 0) {
        v->gate -= CH;
        if (v->gate <= 0 && v->on == 1)
            voice_release(v, 0);
    }
    /* pitch: the slide, the sweep, the arpeggio, the vibrato */
    {
        float gt = pp->glide > 0.004f ? pp->glide : 0.05f;  /* a slide's pace (GLIDE, or the sound's own) */
        if (pp->slide_f < (float)SL_N) { /* SLIDE: further right inside a kind of slide, the slower it goes (to 4x) */
            float fr = pp->slide_f - (float)(int)pp->slide_f;
            gt *= 1.0f + 3.0f * fr * fr;
        }
        switch (pp->slide) {
        case SL_OFF:
            v->pitch = v->target;
            break;
        case SL_STEPS: case SL_FALL:     /* half steps, one at a time */
            if (pp->slide == SL_FALL && !v->falling) {
                v->pitch = v->target;
                break;
            }
            if (--v->stepc <= 0) {
                float dd = v->target - v->pitch;
                v->stepc = (int16_t)(gt * (pp->slide == SL_FALL ? 0.5f : 0.3f) * CTL_RATE + 1.0f);
                if (pp->slide == SL_FALL) {
                    v->target -= 1.0f;   /* let go, it falls away a half step at a time */
                    v->pitch = v->target;
                } else
                    v->pitch = dd > 1.0f ? v->pitch + 1.0f : dd < -1.0f ? v->pitch - 1.0f : v->target;
            }
            break;
        case SL_ALWAYS: {                /* a steady pace: a wide leap takes longer */
            float dd = v->target - v->pitch, st = 2.0f / (gt * CTL_RATE);
            v->pitch = dd > st ? v->pitch + st : dd < -st ? v->pitch - st : v->target;
            break;
        }
        default:                         /* the old way, LEGATO, SCOOP: a curve into the note */
            if (pp->slide != SL_OLD || pp->glide > 0.001f)
                v->pitch = v->target + (v->pitch - v->target) * coef(gt * 0.35f, CTL_RATE);
            else
                v->pitch = v->target;
            break;
        }
    }
    pitch = v->pitch;
    if (v->sweep != 0.0f) {
        pitch += v->sweep;
        v->sweep *= coef(p->sweep_t > 0.0f ? p->sweep_t : 0.035f, CTL_RATE);
        if (fl_abs(v->sweep) < 0.01f)
            v->sweep = 0.0f;
    }
    if (pp->arp > 0 && pp->arp_rate > 0.0f)
        pitch += (float)ARPS[pp->arp & 7][((uint32_t)((float)v->age * (pp->arp_rate / CTL_RATE))) & 3u];
    if (pp->punch > 0.002f && v->pk > 0.001f) {   /* PUNCH: the note drops into place from above, quick as a kick */
        pitch += 48.0f * pp->punch * pp->punch * v->pk;
        v->pk *= coef(0.006f + 0.026f * pp->punch, CTL_RATE);
    }
    pitch += pp->wpm + v->vp;            /* CHIP LFO's vibrato (the part's: one for all its notes, as the chip's), VARY's roll */
#ifndef FL_VIBE
    pitch += chip.pm;                    /* (FM-1 2.4) the BAND LFO effect: the chip's one LFO, on every note */
#endif
    {
        float depth = pp->vib;
        if (depth > 0.001f || pp->trem > 0.001f) {
            float t = (float)(v->age - v->vib0) * (1.0f / CTL_RATE) - pp->vdel;
            if (t > 0.0f) {
                v->vibg = t > 0.05f ? 1.0f : t * 20.0f;   /* in quickly once it comes, as the PO-128's */
                pitch += depth * v->vibg * sin01(v->vibph);
                /* (past 0.72, VIBRATO's last fifth, it quickens too: a warble, up to 1.8x) */
                v->vibph += p->vib_rate * (depth > 0.72f ? 1.0f + (depth - 0.72f) * 0.6f : 1.0f) / CTL_RATE;
                if (v->vibph >= 1.0f)
                    v->vibph -= 1.0f;
            }
        }
    }
    hz = pitch_hz(pitch);
    da = hz * (1.0f / SRF);
    if (da > 0.24f)
        da = 0.24f;
    db = da * pp->ratio * (pp->detune != 0.0f ? 1.0f + pp->detune * 0.00057779f : 1.0f);
    if (db > 0.24f)
        db = 0.24f;

    /* TONE */
    pw = pp->pw;
    g = 1.0f;
    if (p->pw_t > 0.0f) {                /* the duty sweep: a console lead's "bwip" as its width settles */
        pw += (p->pw0 - pw) * v->dsw;
        v->dsw *= coef(p->pw_t, CTL_RATE);
    }
    if (pp->pwm > 0.0f) {
        v->lfo += (p->pwm_rate > 0.0f ? p->pwm_rate : 0.7f) / CTL_RATE;
        if (v->lfo >= 1.0f)
            v->lfo -= 1.0f;
        pw += pp->pwm * sin01(v->lfo);
    }
    pw = fl_clamp(pw, 0.04f, 0.96f);

    /* the oscillators */
    if (p->wa == W_OPN) {
        if (!opn_run(v, pp, da, a)) {
            v->stage = 2;                /* every carrier has died away: done (WEIGHT, BREATH and GRIT died with
                                            them; what is left goes in this chunk) */
            v->env = 0.0f;
        }
    } else if (p->wa == W_FM) {
        float idx = p->fm * 0.159155f * v->fmenv * pp->fm * v->vb * (p->fm_env ? 0.25f + 0.75f * v->env : 1.0f);
        float pa = v->pha, pb = v->phb, fb = pp->fb, m1 = v->fb1, m2 = v->fb2;
        if (p->fm_dec > 0.0f || pp->pluck > 0.0f) {      /* PLUCK: the index falls faster, or holds */
            float fd = p->fm_dec > 0.0f ? p->fm_dec : 1.2f;
            fd *= pp->pluck > 0.0f ? 1.0f - 0.9f * pp->pluck : 1.0f - pp->pluck * 6.0f;
            v->fmenv *= coef(fd * len, CTL_RATE);
        }
        if (fb > 0.0005f)
            for (i = 0; i < CH; i++) {   /* the modulator hears itself: the mean of its last two samples, as the YM2612 */
                float m;
                pa += da;
                if (pa >= 1.0f)
                    pa -= 1.0f;
                pb += db;
                if (pb >= 1.0f)
                    pb -= 1.0f;
                m = sin01(pb + fb * (m1 + m2) * 0.5f);
                m2 = m1;
                m1 = m;
                a[i] = sin01(pa + idx * m);
            }
        else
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
        v->fb1 = m1;
        v->fb2 = m2;
    } else {
        v->pha = osc_run(p->wa, v->pha, da, p->wa == W_WAVE ? pp->shape : pw, a);
        if (mix > 0.001f) {
            v->phb = osc_run(p->wb, v->phb, db, pw, b);
            for (i = 0; i < CH; i++)
                a[i] += mix * b[i];
            g = 1.0f / (1.0f + 0.6f * mix);
        }
    }

    /* the filter */
    if (p->filt != F_OFF) {
        float cut = p->cut + pp->cut + p->ktrack * (pitch - 60.0f) + p->fenv * pp->fenv * v->fenv * (0.5f + 0.5f * v->vel)
                    + (v->vb - 1.0f) * 12.0f;
        float f = pitch_hz(fl_clamp(cut, 16.0f, 132.0f)), gg, k, a1, a2, a3, ic1 = v->ic1, ic2 = v->ic2;
        if (f > 15000.0f)
            f = 15000.0f;
        v->fenv *= coef(p->fdec * len, CTL_RATE);
        gg = tan_pi(f * (1.0f / SRF));
        k = 2.0f - 1.9f * pp->reso;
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

    if (p->dpcm > 0.0f) {                /* the NES delta channel: at each tick of its rate one bit, the 7-bit level up or down
                                            by 2 toward the tone, held between: a slur on every edge, grittier slower */
        float inc = pp->rate * (1.0f / SRF), acc = v->dacc, dac = v->dac, st = 4.0f / 127.0f;
        for (i = 0; i < CH; i++) {
            acc += inc;
            while (acc >= 1.0f) {
                acc -= 1.0f;
                dac += a[i] * 0.9f > dac ? st : -st;
            }
            dac = fl_clamp(dac, -1.0f, 1.0f);
            a[i] = dac;
        }
        v->dac = dac;
        v->dacc = acc;
    }
    if (pp->breath > 0.002f) {           /* BREATH: noise through a band-pass an octave above the note, and a chiff */
        float br = pp->breath, over = br > 0.8f ? (br - 0.8f) * 5.0f : 0.0f, keep = 1.0f - 0.75f * over;
        float fc = fl_clamp(hz * 2.0f, 250.0f, 5000.0f), f = 6.2832f * fc * (1.0f / SRF), lp = v->nz1, bp = v->nz2;
        float amp = br * (1.0f + 2.5f * v->chf) * 0.12f * fl_rsqrt(f) / p->level, damp = 0.0f;
        uint32_t ns = v->ns;
        if (p->wa == W_OPN) {            /* (on an FM sound it follows the carriers down: their release is its own) */
            damp = amp * (v->ce1 - v->ce0) * (1.0f / CHF);
            amp *= v->ce0;
        }
        v->chf *= coef(0.03f, CTL_RATE);
        for (i = 0; i < CH; i++) {
            float n, hp;
            ns = ns * 1664525u + 1013904223u;
            n = (float)(int32_t)ns * (1.0f / 2147483648.0f);
            lp += f * bp;
            hp = n - lp - 0.7f * bp;
            bp += f * hp;
            amp += damp;
            a[i] = a[i] * keep + amp * bp;
        }
        v->ns = ns;
        v->nz1 = fl_abs(lp) < 1e-12f ? 0.0f : lp;
        v->nz2 = fl_abs(bp) < 1e-12f ? 0.0f : bp;
    }
    if (pp->sub > 0.002f) {              /* WEIGHT: a sine under the tone, on the note; its last fifth takes it down an
                                            octave (as loud against the tone whatever the sound: its level undone) */
        float ph = v->phs, dd = da * 0.5f, w = pp->sub, over = w > 0.8f ? (w - 0.8f) * 5.0f : 0.0f;
        float lv = (w > 0.8f ? 0.8f : w) * 1.35f * 0.4f / p->level, a1 = lv * (1.0f - over), a2 = lv * over * 1.3f;
        float c = 1.0f, dc = 0.0f;
        if (p->wa == W_OPN) {            /* (on an FM sound it follows the carriers down: their release is its own) */
            c = v->ce0;
            dc = (v->ce1 - v->ce0) * (1.0f / CHF);
        }
        for (i = 0; i < CH; i++) {
            ph += dd;
            if (ph >= 1.0f)
                ph -= 1.0f;
            c += dc;
            a[i] += c * (a1 * sin01(ph + ph) + a2 * sin01(ph));
        }
        v->phs = ph;
    }
    /* the envelope: worked out once, ramped across the chunk */
    e0 = v->eout;
    if (p->wa == W_OPN) {                /* the operators keep their own envelopes: this only swells (ATTACK) or
                                            cuts a voice quickly */
        if (v->stage == 0 && pp->att > 0.003f) {
            v->env += 1.0f / (pp->att * CTL_RATE + 0.5f);
            if (v->env >= 1.0f) {
                v->env = 1.0f;
                v->stage = 1;
            }
        } else if (v->stage < 2) {
            v->env = 1.0f;
            v->stage = 1;
        } else if (v->fast) {
            v->env *= coef(0.004f, CTL_RATE);
            if (v->env < 0.0008f)
                v->env = 0.0f;
        }                                /* (let go, it rings on its operators' releases until they die) */
    } else if (v->stage == 0) {
        float att = pp->att * (v->part == FL_CHORDS ? fl_clamp(len, 0.25f, 4.0f) : 1.0f);
        v->env += 1.0f / (att * CTL_RATE + 0.5f);
        if (v->env >= 1.0f) {
            v->env = 1.0f;
            v->stage = 1;
        }
    } else if (v->stage == 1) {
        v->env = p->sus + (v->env - p->sus) * coef(p->dec * len, CTL_RATE);
    } else {
        float rel = pp->rel * fl_clamp(len, 0.3f, 4.0f);
        if (v->falling && rel < 0.25f)
            rel = 0.25f;                 /* long enough to hear it fall */
        v->env *= coef(v->fast ? 0.004f : rel, CTL_RATE);
        if (v->env < 0.0008f)
            v->env = 0.0f;
    }
    e1 = v->env;
    if (p->steps && !v->fast)
        e1 = (float)(int32_t)(e1 * 15.0f + 0.5f) * (1.0f / 15.0f);
    v->eout = e1;
    g *= p->level * (0.35f + 0.65f * v->vel) * v->vg;
    if (pp->punch > 0.002f && v->pk2 > 0.001f) {  /* PUNCH: and starts louder, as a hit */
        g *= 1.0f + 1.3f * pp->punch * v->pk2;
        v->pk2 *= coef(0.03f + 0.03f * pp->punch, CTL_RATE);
    }
    {
        float tg = 1.0f;                 /* the late tremolo: the level dips with the vibrato's own swing */
        if (pp->trem > 0.001f)
            tg = 1.0f - pp->trem * v->vibg * (0.5f + 0.5f * sin01(v->vibph + 0.25f));
        if (p->wa != W_OPN)              /* WOBBLE's level swing (an FM sound has it on its tone instead) */
            tg *= 1.0f - pp->wam;
#ifndef FL_VIBE
        if (p->wa != W_OPN && (chip.on || chip.am > 0.0f)) {   /* (FM-1 2.4) SSG-EG and BAND LFO on a sound that is
                                            not the chip's: on its level (half as deep when they are on the tone) */
            float a = chip.on ? ssg_voice(v, pp) * (chip.where == 1 ? 0.5f : 1.0f) : 0.0f;
            a += chip.am * (chip.amw ? 0.5f : 1.0f);
            tg *= opn_lvl(a);
        }
#endif
        e0 *= g * v->tg;
        e1 *= g * tg;
        v->tg = tg;
    }
    de = (e1 - e0) * (1.0f / CHF);
    {
        float *o = bus[v->part];
        if (v->xs) {                     /* a stolen voice: the step from the old note's last sample to this one's
                                            first is taken up and let go over about 2 ms (no click) */
            float d = v->xd, y = 0.0f;
            if (v->xs == 2) {
                d -= a[0] * (e0 + de);
                v->xs = 1;
            }
            for (i = 0; i < CH; i++) {
                e0 += de;
                y = a[i] * e0 + d;
                o[i] += y;
                d *= 1.0f - 1.0f / (0.002f * SRF);
            }
            v->xd = d;
            v->ylast = y;
            if (fl_abs(d) < 1e-5f)
                v->xs = 0;
        } else {
            for (i = 0; i < CH; i++) {
                e0 += de;
                o[i] += a[i] * e0;
            }
            v->ylast = a[CH - 1] * e0;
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

/* a sampled drum's chunk: the sample at its rate (PITCH moves it), held between its points as the DAC held them, a
 * pole above that rounds the steps as the console's output did; TONE past halfway sharpens the steps again */
static FL_SND_RAM void samp_run(fl_dvoice *v)
{
    const fl_samp *s = v->s;
    fl_part *pp = &P[FL_DRUMS];
    float *o = bus[FL_DRUMS], *o2 = dbus_r, xw = DRUM_X[v->drum & (FL_NDRUM - 1)] * st_wnow, gl = 1.0f - xw, gr = 1.0f + xw;
    float inc = (float)s->rate * semi_ratio(pp->tune + (float)s->semis) * (1.0f / SRF);
    float c = 1.0f - exp_neg(6.2832f * fl_clamp(0.45f * inc * SRF, 200.0f, 18000.0f) / SRF);
    float edge = pp->tone > 0.5f ? (pp->tone - 0.5f) * 3.0f : 0.0f;
    float g = s->gain * v->vel * (1.0f / 127.0f), e0 = v->se, e1 = e0, de;
    float sp = v->sp, lp = v->slp, x1 = v->sx, end = (float)s->n;
    int i;
    if (v->on == 2)                      /* cut (a hat by the other): a quick fade */
        e1 = e0 * 0.5f;
    de = (e1 - e0) * (1.0f / CHF);
    for (i = 0; i < CH && sp < end; i++) {
        float x = (float)s->pcm[(int32_t)sp], y;
        sp += inc;
        lp += c * (x - lp);
        y = lp + edge * (x - x1);
        x1 = x;
        e0 += de;
        y = y * g * e0;
        o[i] += y * gl;
        o2[i] += y * gr;
    }
    v->sp = sp;
    v->slp = lp;
    v->sx = x1;
    v->se = e1;
    v->age++;
    if (sp >= end || e1 < 0.002f)
        v->on = 0;
}

/* one drum voice's chunk */
static FL_SND_RAM void drum_run(fl_dvoice *v)
{
    const fl_drum *d = v->d;
    fl_part *pp = &P[FL_DRUMS];
    float *o = bus[FL_DRUMS], *o2 = dbus_r, xw = DRUM_X[v->drum & (FL_NDRUM - 1)] * st_wnow, gl = 1.0f - xw, gr = 1.0f + xw;
    float len = pp->len, tune = semi_ratio(pp->tune);
    float bright = semi_ratio((pp->tone - 0.5f) * 24.0f);
    float tmul = 1.7f - 1.4f * pp->snap, nmul = 0.3f + 1.4f * pp->snap;   /* SNAP: the rattle against the tone */
    int i;
    float t = (float)v->age * (1.0f / CTL_RATE);

    if (v->on == 2) {                    /* cut: a quick fade */
        v->te *= 0.5f;
        v->ne *= 0.5f;
        v->burst = 0;
    }
    if (d->tlev > 0.0f && v->te > 0.002f) {
        float f = d->f1 + (d->f0 - d->f1) * v->fe, dph, e0 = v->te, e1, de, lev = d->tlev * v->vel * tmul;
        float tmp[CH];
        if (d->jump_t > 0.0f && t >= d->jump_t)
            f *= d->jump;
        if (d->ft > 0.0f)
            v->fe *= coef(d->ft * 0.45f, CTL_RATE);
        dph = fl_clamp(f * tune * (1.0f / SRF), 0.0f, 0.24f);
        e1 = e0 * coef(d->tdec * len, CTL_RATE);
        v->te = e1;
        de = (e1 - e0) * (1.0f / CHF);
        if (d->fmi > 0.0f) {             /* two operators: the index falls with the pitch (a kick's click), or stays (metal) */
            float ph = v->ph, pm = v->ph2, dm = fl_clamp(dph * d->fmr, 0.0f, 0.49f);
            float idx = d->fmi * 0.159155f * (d->ft > 0.0f ? v->fe : 1.0f) * bright;
            for (i = 0; i < CH; i++) {
                ph += dph;
                if (ph >= 1.0f)
                    ph -= 1.0f;
                pm += dm;
                if (pm >= 1.0f)
                    pm -= 1.0f;
                tmp[i] = sin01(ph + idx * sin01(pm));
            }
            v->ph = ph;
            v->ph2 = pm;
        } else
            v->ph = osc_run(d->wave, v->ph, dph, 0.5f, tmp);
        if (d->f2 > 0.0f) {
            float t2[CH];
            v->ph2 = osc_run(W_PULSE, v->ph2, dph * d->f2, 0.5f, t2);
            for (i = 0; i < CH; i++)
                tmp[i] = 0.5f * (tmp[i] + t2[i]);
        }
        for (i = 0; i < CH; i++) {
            float y;
            e0 += de;
            y = tmp[i] * e0 * lev;
            o[i] += y * gl;
            o2[i] += y * gr;
        }
    } else
        v->te = 0.0f;
    if (d->nlev > 0.0f && v->ne > 0.002f) {
        float nf = (d->nf1 + (d->nf0 - d->nf1) * v->nfe) * bright, dn, e0, e1, de, lev = d->nlev * v->vel * nmul;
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
            s = s * e0 * lev;
            o[i] += s * gl;
            o2[i] += s * gr;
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
static inline FL_SND_RAM int16_t to16(float x)
{
    x *= 16384.0f;
    return (int16_t)(x > 32767.0f ? 32767.0f : x < -32767.0f ? -32767.0f : x);
}
static inline FL_SND_RAM float tape_at(float pos)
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
static inline FL_SND_RAM float line_at(float pos)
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
static inline FL_SND_RAM float edge(float seg, float len, float f, float inv)
{
    float e = seg < len - seg ? seg : len - seg;
    return e >= f ? 1.0f : e <= 0.0f ? 0.0f : e * inv;
}
/* a piece no longer than the tape has room for, when a sample of it needs span samples of tape */
static FL_SND_RAM float tape_fit(float n, float span)
{
    while (n * span > (float)(TAPE_N - 512u))
        n *= 0.5f;
    return n < 64.0f ? 64.0f : n;
}

/* The tape's effects. The music is written on the tape all the time (unless an effect holds the tape still); the one
 * effect that runs reads it back its own way, and what it reads takes the music's place. */
static FL_SND_RAM void fx_tape(float *l, float *r)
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
static inline FL_SND_RAM void svf_rest(float *a, float *b)
{
    if (fl_abs(*a) < 1e-12f) *a = 0.0f;
    if (fl_abs(*b) < 1e-12f) *b = 0.0f;
}

/* The effects that can all be on together, in this order: WOBBLE, HARMONY, FLANGE, SWEEP, LOW PASS, HIGH PASS,
 * BUILD, DRIVE, CRUSH, ROBOT, GATE, PUMP. One that is off costs nothing but the look at its switch. */
static FL_SND_RAM void fx_chain(float *l, float *r)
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
#ifndef FL_VIBE
                beat_abs++;
#endif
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
#ifndef RV_OUT
#define RV_OUT 0.65f                     /* four lines a side, as loud as the four lines' room was: its share of a band
                                            (chords, lead, bass and drums through four chords) is that room's within
                                            0.1 dB as the mean of the twelve keys, and its answer to a click or to noise
                                            within 0.6 dB of that room's in every octave from 125 Hz to 4 kHz, at every
                                            SIZE and TONE. (Key by key the two differ, as rooms do: the old one rang on
                                            A, C and E, 8 to 12 dB over its middle, so its share swung 5 dB from key to
                                            key; this one's 1.6 dB. The sounds' levels had been set through those notes:
                                            PATCH_TRIM) */
#endif
#ifndef RV_SHQ
#define RV_SHQ 0.6f                      /* what of the eight the shimmer takes: the old room's share of shimmer at SIZE 6 */
#endif
/* (FM-1 2.5) the room's far half, a chunk (the second core's), at half the rate: what the eight lines give back now,
 * damped, through the mirror into what each takes back, out to the two sides (four lines a side, two of them turned
 * over, as FINGERPAINT's) and through the shimmer; kept for room_in */
static FL_SND_RAM void room_out(void)
{
    float g = rv_g, dmp = fx.rv_damp * (2.0f - fx.rv_damp);    /* (TONE at half the rate) */
    float l1 = rv_hl[0], l2 = rv_hl[1], l3 = rv_hl[2], r1 = rv_hr[0], r2 = rv_hr[1], r3 = rv_hr[2];
    int j, a;
    for (a = 0; a < RVN; a++) {          /* each line's oldest sixteen (what room_in writes over), damped */
        const int16_t *ln = rv_buf + RV_OFF[a];
        uint32_t at = rv_pos[a], len = RV_LEN[a], wt = rv_t - len;     /* (wt: when the first was written) */
        float lp = rv_lp[a];
        for (j = 0; j < RVH; j++) {
            lp += dmp * ((float)ln[at] * rv_isc[((wt + (uint32_t)j) / RVH) & (RV_NSC - 1u)] - lp);   /* the highs die first */
            rv_fbt[a][j] = lp;
            if (++at >= len)
                at = 0;
        }
        rv_lp[a] = fl_abs(lp) < 1e-12f ? 0.0f : lp;
    }
    for (j = 0; j < RVH; j++) {
        float s = 0.0f, wl, wr, d[RVN];
        for (a = 0; a < RVN; a++) {
            d[a] = rv_fbt[a][j];
            s += d[a];
        }
        rv_sht[j] = sh_now * sh_out;
        if (sh_now > 0.0f) {             /* SHIMMER: the room's sound an octave up, back into the room */
            float d1 = sh_ph, dd = sh_ph + 0.5f * SH_D2, p1, p2, w1, v1, v2, f1, f2, q = RV_SHQ * s;
            int32_t k1, k2;
            if (dd >= SH_D2)
                dd -= SH_D2;
            if (fl_abs(q) > sh_pk)
                sh_pk = fl_abs(q);
            sh_buf[sh_w] = to16(sh_fg * q);
            p1 = (float)sh_w - d1;
            p2 = (float)sh_w - dd;
            if (p1 < 0.0f) p1 += (float)SH_N;
            if (p2 < 0.0f) p2 += (float)SH_N;
            k1 = (int32_t)p1; f1 = p1 - (float)k1; k1 &= (int32_t)(SH_N - 1u);
            k2 = (int32_t)p2; f2 = p2 - (float)k2; k2 &= (int32_t)(SH_N - 1u);
            v1 = (float)sh_buf[k1] + f1 * (float)(sh_buf[(k1 + 1) & (SH_N - 1u)] - sh_buf[k1]);
            v2 = (float)sh_buf[k2] + f2 * (float)(sh_buf[(k2 + 1) & (SH_N - 1u)] - sh_buf[k2]);
            w1 = 1.0f - fl_abs(2.0f * d1 * (1.0f / SH_D2) - 1.0f);    /* (each head silent where it jumps) */
            sh_lp += 0.70f * ((w1 * v1 + (1.0f - w1) * v2) * (1.0f / 16384.0f) - sh_lp);   /* (above 4 kHz: away) */
            sh_hp += 0.04f * (sh_lp - sh_hp);    /* (below 140 Hz: away, so nothing low goes round and round) */
            sh_out = sh_lp - sh_hp;
            sh_out = sh_out > 0.5f ? 0.5f : sh_out < -0.5f ? -0.5f : sh_out;
            sh_w = (sh_w + 1u) & (SH_N - 1u);
            sh_ph -= 1.0f;               /* (a head reads two samples for each one written: an octave up) */
            if (sh_ph < 0.0f)
                sh_ph += SH_D2;
        } else
            sh_out = 0.0f;
        s *= 0.25f;                      /* the mirror: each line less a quarter of all eight */
        for (a = 0; a < RVN; a++)
            rv_fbt[a][j] = g * (d[a] - s);
        wl = RV_OUT * (d[2] + d[6] - d[0] - d[4]);
        wr = RV_OUT * (d[3] + d[7] - d[1] - d[5]);
        /* back to the full rate, a step late: the step before, and halfway to it from four steps around (-1 9 9 -1:
         * what the half rate mirrors above 11 kHz 28 dB under where it is, as against 18 halfway on a straight line,
         * whose 17 kHz miscounted the pitch of a held note in the tests) */
        rv_out_l[2 * j] = (9.0f * (l2 + l1) - (l3 + wl)) * (1.0f / 16.0f);
        rv_out_r[2 * j] = (9.0f * (r2 + r1) - (r3 + wr)) * (1.0f / 16.0f);
        rv_out_l[2 * j + 1] = l1;
        rv_out_r[2 * j + 1] = r1;
        l3 = l2; l2 = l1; l1 = wl;
        r3 = r2; r2 = r1; r1 = wr;
    }
    rv_hl[0] = l1; rv_hl[1] = l2; rv_hl[2] = l3;
    rv_hr[0] = r1; rv_hr[1] = r2; rv_hr[2] = r3;
}
/* (FM-1 2.5) the room's near half: this chunk in (the sends, and WASH's whole music), at half the rate (1 3 3 1:
 * most of what the half rate cannot hold, away), with the shimmer, through the two all-passes into the eight lines;
 * then what room_out worked out, into the two sides */
static FL_SND_RAM void room_in(float *l, float *r, const float *verb_in)
{
    float x1 = rv_x1, x2 = rv_x2, m = 0.0f, sc;
    int j, a, i;
    for (j = 0; j < RVH; j++) {
        float x0 = verb_in[2 * j] + fx.wash * 0.5f * (l[2 * j] + r[2 * j]);
        float xb = verb_in[2 * j + 1] + fx.wash * 0.5f * (l[2 * j + 1] + r[2 * j + 1]);
        float in = 0.125f * (x2 + 3.0f * (x1 + x0) + xb) + rv_sht[j], y, s;
        x2 = x0;
        x1 = xb;
        y = ra0[rai0];                   /* two all-passes smear the way in */
        s = in + 0.5f * y;
        ra0[rai0] = s;
        in = y - 0.5f * s;
        if (++rai0 >= RA0) rai0 = 0;
        y = ra1[rai1];
        s = in + 0.5f * y;
        ra1[rai1] = s;
        in = y - 0.5f * s;
        if (++rai1 >= RA1) rai1 = 0;
        for (a = 0; a < RVN; a++) {      /* (what each line takes, for now; and the loudest) */
            float v = rv_fbt[a][j] + in;
            rv_fbt[a][j] = v;
            if (fl_abs(v) > m)
                m = fl_abs(v);
        }
    }
    sc = m > 32000.0f / 16777216.0f ? 32000.0f / m : 16777216.0f;   /* (the chunk's scale: at most 2^24, 6e-8 a step) */
    rv_isc[(rv_t / RVH) & (RV_NSC - 1u)] = 1.0f / sc;
    for (a = 0; a < RVN; a++) {          /* into the lines, towards nothing (so a tail ends at nothing) */
        int16_t *ln = rv_buf + RV_OFF[a];
        uint32_t at = rv_pos[a], len = RV_LEN[a];
        for (j = 0; j < RVH; j++) {
            ln[at] = (int16_t)(rv_fbt[a][j] * sc);
            if (++at >= len)
                at = 0;
        }
        rv_pos[a] = (uint16_t)at;
    }
    rv_t += RVH;
    rv_x1 = fl_abs(x1) < 1e-12f ? 0.0f : x1;
    rv_x2 = fl_abs(x2) < 1e-12f ? 0.0f : x2;
    for (i = 0; i < CH; i++) {
        l[i] += rv_out_l[i];
        r[i] += rv_out_r[i];
    }
}

/* (2.0) A part's chunk: its voices into its bus, then its own treatment, its level and its sends, into po (what it
 * adds to the two sides and to the two sends). Either core can make a part: each writes only that part's voices, bus,
 * state and po, and chunk() adds the four parts' po up in their order, the same sums as one loop made */
static float po[FL_NPART][4][CH];
static FL_SND_RAM void part_run(int p)
{
    fl_part *pp = &P[p];
    float *b = bus[p], *br = dbus_r, *ol = po[p][0], *or_ = po[p][1], *ov = po[p][2], *oe = po[p][3];
    float pl = 1.0f - PART_X[p] * st_wnow, pr = 1.0f + PART_X[p] * st_wnow;   /* (its place) */
    float want = pp->level * pp->level * 2.0f * pp->mute * fx.solo[p]
                 * (p == FL_DRUMS ? KIT_GAIN[pp->patch] : p == FL_CHORDS ? PATCH_TRIM_C[pp->patch]
                    : p == FL_LEAD ? PATCH_TRIM_L[pp->patch] : 1.0f);
    float g0 = pp->lvl_now, dg = (want - g0) * (1.0f / CHF);
    float pk = 0.0f, se = pp->send_echo * pp->send[0], sv = pp->send_verb * pp->send[1];
    float dz = pp->dry_now, ddz = (pp->dry - dz) * (1.0f / CHF);   /* (the part itself, its sends untouched) */
    int i;
    if (p == FL_DRUMS) {                 /* its voices */
        for (i = 0; i < ND; i++)
            if (DV[i].on) {
                if (DV[i].s)
                    samp_run(&DV[i]);
                else
                    drum_run(&DV[i]);
            }
    } else
        for (i = pp->first; i < pp->first + pp->cap; i++)
            if (V[i].on)
                voice_run(&V[i]);
    if (p == FL_BASS) {              /* the bass's own harmonics, so that a small speaker (the FM-1's) hears it: the
                                        low end, its level taken out, through Chebyshev's T2 to T5 (exactly the
                                        2nd to 5th harmonics of a sine), its level put back, kept above 200 Hz: the
                                        ear hears the missing fundamental in them */
        float pr = pp->pres;
        if (pr > 0.0f) {
            float l1 = pres_lp1, l2 = pres_lp2, e = pres_env, hx = pres_hx, hy = pres_hy, l3 = pres_lp3;
            for (i = 0; i < CH; i++) {
                float x, xn, h;
                l1 += 0.0211f * (b[i] - l1);
                l2 += 0.0211f * (l1 - l2);
                x = l2 < 0.0f ? -l2 : l2;
                e = x > e ? x : e * 0.99955f;
                xn = l2 / (e + 1e-6f);
                {                    /* T2 to T5: the octave, the twelfth, two octaves, and the third above */
                    float x2 = xn * xn;
                    h = e * (0.30f * (2.0f * x2 - 1.0f) + 0.40f * xn * (4.0f * x2 - 3.0f)
                             + 0.42f * (8.0f * x2 * x2 - 8.0f * x2 + 1.0f) + 0.36f * xn * (16.0f * x2 * x2 - 20.0f * x2 + 5.0f));
                }
                hy = 0.9715f * (hy + h - hx);
                hx = h;
                l3 += 0.27f * (hy - l3);
                b[i] += pr * l3;
            }
            pres_lp1 = fl_abs(l1) < 1e-12f ? 0.0f : l1; pres_lp2 = fl_abs(l2) < 1e-12f ? 0.0f : l2;
            pres_env = e < 1e-9f ? 0.0f : e; pres_hx = hx; pres_hy = fl_abs(hy) < 1e-12f ? 0.0f : hy;
            pres_lp3 = fl_abs(l3) < 1e-12f ? 0.0f : l3;
        }
    }
    if (p == FL_DRUMS && pp->punch > 0.002f) {   /* PUNCH: each hit's front pushed up over its ring */
        float f = dpk_f, sl = dpk_s, amt = pp->punch * 3.5f, top = 1.0f + 3.5f * pp->punch;
        for (i = 0; i < CH; i++) {
            float m = 0.5f * (b[i] + br[i]), x = m < 0.0f ? -m : m, gn;   /* (the two sides' middle) */
            f = x > f ? f + 0.6f * (x - f) : f * 0.9955f;
            sl = x > sl ? sl + 0.0015f * (x - sl) : sl * 0.99981f;
            gn = fl_clamp(1.0f + amt * (f / (sl + 1e-5f) - 1.0f), 1.0f, top) * (1.0f / (1.0f + 1.1f * pp->punch));
            b[i] *= gn;
            br[i] *= gn;
        }
        dpk_f = f < 1e-9f ? 0.0f : f;
        dpk_s = sl < 1e-9f ? 0.0f : sl;
    }
    if (p == FL_DRUMS && pp->crunch > 0.002f) {  /* CRUNCH: an old sampler's rate (down to 5 kHz) and bits (to 4) */
        float inc = 1.0f / (1.0f + pp->crunch * 7.8f), q = 128.0f * semi_ratio(-pp->crunch * 48.0f), iq = 1.0f / q;
        float h = crn_hold, hr = crn_hold_r, acc = crn_acc;
        for (i = 0; i < CH; i++) {
            acc += inc;
            if (acc >= 1.0f) {
                acc -= 1.0f;
                h = (float)(int32_t)(b[i] * q + (b[i] < 0.0f ? -0.5f : 0.5f)) * iq;
                hr = (float)(int32_t)(br[i] * q + (br[i] < 0.0f ? -0.5f : 0.5f)) * iq;
            }
            b[i] = h;
            br[i] = hr;
        }
        crn_hold = h;
        crn_hold_r = hr;
        crn_acc = acc;
    }
    if (pp->crush > 0.0f) {          /* BITS: the part's bus quantised */
        float q = pp->crush, iq = 1.0f / q;
        for (i = 0; i < CH; i++)
            b[i] = (float)(int32_t)(b[i] * q + (b[i] < 0.0f ? -0.5f : 0.5f)) * iq;
        for (i = 0; p == FL_DRUMS && i < CH; i++)
            br[i] = (float)(int32_t)(br[i] * q + (br[i] < 0.0f ? -0.5f : 0.5f)) * iq;
    }
    if (p == FL_DRUMS) {
        float lp = drum_lp, lr = drum_lp_r, c = drum_lpc;
        for (i = 0; i < CH; i++) {
            lp += c * (b[i] - lp);
            b[i] = lp;
            lr += c * (br[i] - lr);
            br[i] = lr;
        }
        drum_lp = fl_abs(lp) < 1e-12f ? 0.0f : lp;
        drum_lp_r = fl_abs(lr) < 1e-12f ? 0.0f : lr;
    }
    if (pp->drive > 0.005f) {        /* DRIVE: a soft clip, the level kept about where it was */
        float dr = 1.0f + pp->drive * pp->drive * 9.0f, comp = 1.0f / (1.0f + pp->drive * 1.6f);
        for (i = 0; i < CH; i++)
            b[i] = soft(b[i] * dr) * comp * 1.4f;
        for (i = 0; p == FL_DRUMS && i < CH; i++)
            br[i] = soft(br[i] * dr) * comp * 1.4f;
    }
    if (p == FL_CHORDS) {            /* the chorus: two swept taps, one a side */
        /* (MOTION's last fifth: faster and deeper, to a warble as a spinning speaker's) */
        float depth = pp->chorus, wet = 0.75f * depth, ph = cho_ph, over = depth > 0.8f ? (depth - 0.8f) * 5.0f : 0.0f;
        float rate = (0.55f + 4.0f * over) / SRF, sw1 = 180.0f + 200.0f * over, sw2 = 200.0f + 220.0f * over;
        for (i = 0; i < CH; i++) {
            float s = b[i], d1, d2, x1, x2, f1, f2, o1, o2, gn;
            int32_t i1, i2;
            cho_buf[cho_w] = s;
            d1 = 420.0f + sw1 * depth * sin01(ph);
            d2 = 520.0f + sw2 * depth * sin01(ph * 1.31f + 0.25f);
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
            ph += rate;
            g0 += dg;
            gn = g0;
            dz += ddz;
            if (over > 0.0f) {       /* and swings side to side, as the horn of a spinning speaker */
                float sw = over * 0.55f;
                ol[i] = (s + wet * o1) * gn * dz * (1.0f + sw * sin01(ph * 0.5f)) * pl;
                or_[i] = (s + wet * o2) * gn * dz * (1.0f + sw * sin01(ph * 0.5f + 0.3f)) * pr;
            } else {
                ol[i] = (s + wet * o1) * gn * dz * pl;
                or_[i] = (s + wet * o2) * gn * dz * pr;
            }
            ov[i] = s * gn * sv;
            oe[i] = s * gn * se;
            s = s < 0.0f ? -s : s;
            if (s > pk) pk = s;
        }
        if (ph >= 64.0f)
            ph -= 64.0f;
        cho_ph = ph;
    } else {
        for (i = 0; i < CH; i++) {
            float s, s2;
            g0 += dg;
            dz += ddz;
            s = b[i] * g0;
            if (p == FL_DRUMS) {         /* (its two sides: the sends take their middle) */
                s2 = br[i] * g0;
                ol[i] = soft(s) * dz;    /* (FM-1 2.5) the drums bent on their own, as the master bent them */
                or_[i] = soft(s2) * dz;
                s = 0.5f * (s + s2);
                s2 = 0.5f * (b[i] + br[i]);
            } else {
                if (p == FL_BASS) {      /* (FM-1 2.5) the bass bent on its own, as the master bent it */
                    float sb = soft(s);
                    ol[i] = sb * dz * pl;
                    or_[i] = sb * dz * pr;
                } else
                {
                    ol[i] = s * dz * pl;
                    or_[i] = s * dz * pr;
                }
                s2 = b[i];
            }
            ov[i] = s * sv;
            oe[i] = s * se;
            s = s2 < 0.0f ? -s2 : s2;
            if (s > pk) pk = s;
        }
    }
    pp->lvl_now = want;
    pp->dry_now = pp->dry;
    pp->peak = pk > pp->peak ? pk : pp->peak * 0.93f;
    if (pp->peak < 0.0005f)
        pp->peak = 0.0f;
}

/* (2.0) who makes what in this chunk: on2[k] 1 for the second core, the four parts and (k = FL_NPART) the room's far
 * half. Set by chunk() before it hands the job over, from what each costs now (a voice of the chip's FM about five of a
 * plain one's two, a sampled drum half a played one, the shimmer as much as the room): the dearest first, each to the
 * core with less to do so far */
static uint8_t on2[FL_NPART + 1];
static FL_SND_RAM void chunk2(uint32_t arg)
{
    int k;
    (void)arg;
    for (k = 0; k < FL_NPART; k++)
        if (on2[k])
            part_run(k);
    if (on2[FL_NPART])
        room_out();
}
static FL_SND_RAM void split_cores(void)
{
    int cost[FL_NPART + 1], done[FL_NPART + 1], k, n, c1 = 0, c2 = 0;
    for (k = 0; k < FL_NPART; k++) {
        const fl_part *pp = &P[k];
        int i, c = k == FL_CHORDS ? 4 : k == FL_DRUMS ? 3 : 1;   /* its treatment (the chords' chorus, the drums' two sides) */
        if (k == FL_BASS && pp->pres > 0.0f)
            c += 2;
        if (k == FL_DRUMS) {
            for (i = 0; i < ND; i++)
                c += DV[i].on ? (DV[i].s ? 1 : 2) : 0;
        } else
            for (i = pp->first; i < pp->first + pp->cap; i++)
                if (V[i].on)
                    c += V[i].p->wa == W_OPN ? 5 : V[i].p->wa == W_FM ? 3 : 2;
        cost[k] = c;
        done[k] = 0;
    }
    cost[FL_NPART] = sh_now > 0.0f ? 6 : 3;
    done[FL_NPART] = 0;
    for (n = 0; n <= FL_NPART; n++) {
        int best = -1;
        for (k = 0; k <= FL_NPART; k++)
            if (!done[k] && (best < 0 || cost[k] > cost[best]))
                best = k;
        done[best] = 1;
        on2[best] = (uint8_t)(c2 <= c1);
        if (on2[best])
            c2 += cost[best];
        else
            c1 += cost[best];
    }
}

void fl_eng_cores(int (*kick)(void (*fn)(uint32_t)), int (*join)(void))
{
    cpu2_kick = kick && join ? kick : 0;
    cpu2_join = kick && join ? join : 0;
}

#ifndef FL_VIBE
static FL_SND_RAM void chip_prep(void)              /* (FM-1 2.4) SSG-EG and BAND LFO for this chunk */
{
    uint32_t m = fx.mask;
    int ssg = (int)(m >> FL_FX_SSG & 1u), lfo = (int)(m >> FL_FX_CHIPLFO & 1u);
    if (ssg && !chip.on)
        chip.t0 = now_chunk;
    chip.on = (uint8_t)ssg;
    if (ssg) {
        const uint8_t *q = fx.par[FL_FX_SSG];
        chip.mode = (uint8_t)(8 + (q[0] & 7));
        chip.cyc = B_SSGRATE[q[1] & 7];
        if (chip.cyc < 0.0f)             /* (BAR, 2 BARS: the meter's bar) */
            chip.cyc *= -bar_beats;
        chip.where = q[2] > 2 ? 2 : q[2];
        chip.sh = chip.cyc > 0.0f && !(chip.mode & 1) ? ssg_att(chip.mode, chip_phase(chip.cyc)) : 0.0f;
    }
    chip.lfo = (uint8_t)lfo;
    if (lfo) {                           /* the chip's one LFO: a sine for the pitch, a triangle for the level */
        const uint8_t *q = fx.par[FL_FX_CHIPLFO];
        float tri;
        chip.ph += LFO_HZ[q[0] & 7] * (1.0f / CTL_RATE);
        if (chip.ph >= 1.0f)
            chip.ph -= 1.0f;
        tri = chip.ph < 0.5f ? 2.0f * chip.ph : 2.0f - 2.0f * chip.ph;
        chip.pm = S_PMS[q[1] & 7] * sin01(chip.ph);
        chip.am = U_AMS[q[2] % 7u] * tri;
        chip.amw = (uint8_t)(q[2] >= 1 && q[2] <= 3);
    } else
        chip.pm = chip.am = 0.0f;
}
#endif
static FL_SND_RAM void chunk(float *l, float *r)
{
    float verb_in[CH], echo_in[CH];
    int i, p, on2c;
    now_chunk++;
#ifndef FL_VIBE
    chip_prep();
#endif
    if (st_wnow != st_width) {           /* (headphones in or out: the places glide there in about 18 ms) */
        float d = st_width - st_wnow;
        st_wnow = d > 0.04f ? st_wnow + 0.04f : d < -0.04f ? st_wnow - 0.04f : st_width;
    }
    for (p = 0; p < FL_NPART; p++) {
        fl_part *pp = &P[p];
        for (i = 0; i < CH; i++)
            bus[p][i] = 0.0f;
        if (p == FL_DRUMS) {
#ifdef FL_VIBE
            memset(dbus_r, 0, sizeof dbus_r);
#else
            for (i = 0; i < CH; i++)     /* (2.5.1: no call: this runs from RAM on the FM-1, memset is in the flash) */
                dbus_r[i] = 0.0f;
#endif
        }
        /* WOBBLE: the chip's LFO, slow and pitch at first, then a wobble on the tone, then fast as a growl */
        if (pp->wob > 0.002f) {
            float w = pp->wob, hz, pm, am;
            if (w < 0.5f) {
                hz = LFO_HZ[2]; pm = w * 0.9f; am = 0.0f;
            } else if (w < 0.8f) {
                float t = (w - 0.5f) * (1.0f / 0.3f);
                hz = LFO_HZ[2] + t * (LFO_HZ[5] - LFO_HZ[2]); pm = 0.45f - 0.2f * t; am = 0.5f * t;
            } else {
                float t = (w - 0.8f) * 5.0f;
                hz = LFO_HZ[6] + t * (LFO_HZ[7] - LFO_HZ[6]); pm = 0.25f - 0.1f * t; am = 0.5f + 0.3f * t;
            }
            pp->wph += hz * (1.0f / CTL_RATE);
            if (pp->wph >= 1.0f)
                pp->wph -= 1.0f;
            pp->wlfo = sin01(pp->wph);
            pp->wpm = pm * pp->wlfo;
            pp->wam = am * (0.5f + 0.5f * sin01(pp->wph + 0.25f));
        } else
            pp->wpm = pp->wam = 0.0f;
    }
    /* the reverb (set here, before the second core takes the room). WASH sends the whole music into it and makes the
     * room bigger (SIZE) and brighter or darker (TONE); let go, what is in the room rings on while the room slowly
     * becomes itself again */
    {
        const uint8_t *wp = fx.par[FL_FX_WASH];
        int on = (int)(fx.mask >> FL_FX_WASH & 1u);
        float c = on ? 0.05f : 0.0006f, f2;
        fx.rv_fb += ((on ? 0.86f + (float)wp[0] * (0.125f / 32.0f) : space.rfb) - fx.rv_fb) * c;
        fx.rv_damp += ((on ? 0.15f + (float)wp[2] * (0.7f / 32.0f) : space.rdamp) - fx.rv_damp) * c;
        rv_g = rv_mirror(fx.rv_fb);     /* (FM-1 2.5) the eight lines' feedback for it */
        /* the most the room can take back before its tail stops falling: ten times what it loses each pass, and
         * 1.7 at most (measured after loud playing, every ROOM TONE, WASH's rooms too: 0.15 at its biggest, 0.65 at
         * SIZE 10, 1.4 at 6, 1.7 at 2 and 0), kept to 80 % of it */
        {
            float x = 1.0f - (fx.rv_fb < 0.99f ? fx.rv_fb : 0.99f);
            /* (FM-1 2.5) the eight lines' room, measured the same way, takes less at the small SIZEs and more at the
             * big: 1.36 at SIZE 0, 1.08 at 6, 0.75 at 10, about 2.67 times the root of what it loses each pass */
            sh_now += (space.shim * 2.67f * SHK * fl_sqrt(x) - sh_now) * 0.05f;
        }
        if (sh_now < 0.0005f)
            sh_now = 0.0f;
        /* and a gentle limiter on what goes into the shifter (the loudest of the chunk before, let go over a tenth
         * of a second): above 0.4 it is turned down to 0.4, so a room fed hard never clips round the loop (as made,
         * played loud, it reaches 0.2) */
        sh_env = sh_pk > sh_env ? sh_pk : sh_env * 0.99f;
        sh_pk = 0.0f;
        sh_fg = 0.35f * sh_env > 0.4f ? 0.4f / sh_env : 0.35f;
        f2 = (1.0f - fx.rv_fb * fx.rv_fb) * (1.0f / 0.2604f);     /* (a bigger room is fed less: it gives as much back) */
        fx.wash += ((on ? (float)wp[1] * (0.8f / 32.0f) * (f2 > 0.5f ? 0.5f + 0.5f * f2 : f2 + 0.25f) : 0.0f) - fx.wash) * 0.05f;
        if (fx.wash < 0.0005f)
            fx.wash = 0.0f;
    }
    if (vcap < NV && voices_live() > vcap)
        voice_shed(-1);                  /* (the cap came down: one a chunk cut short until it holds) */
    voices_busy = 0;
    for (i = 0; i < NV; i++)
        voices_busy += V[i].on != 0;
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
    split_cores();                       /* the second core takes its share of the parts and the room, */
    on2c = cpu2_kick && cpu2_kick(chunk2);
    for (p = 0; p < FL_NPART; p++)       /* the first core the rest */
        if (!on2[p])
            part_run(p);
    if (!on2[FL_NPART])
        room_out();
    if (!on2c || cpu2_join() != 0)
        chunk2(0);                       /* (one core, or it dropped the job: here) */
    for (i = 0; i < CH; i++) {           /* the four parts, added up in their order */
        l[i] = r[i] = 0.0f;
        verb_in[i] = 1e-18f;
        echo_in[i] = 0.0f;
        for (p = 0; p < FL_NPART; p++) {
            l[i] += po[p][0][i];
            r[i] += po[p][1][i];
            verb_in[i] += po[p][2][i];
            echo_in[i] += po[p][3][i];
        }
    }
#ifdef FL_VIBE
    fl_vibe_tape(l, r, verb_in, CH);    /* the VIBE FM edition's fifth part: an audio loop of what came in at IN 1, played
                                           here so that the room, the echo and the punch-in effects take it too */
#endif

    /* the echo. ECHO throws the whole music into it, with a TIME, a FEEDBACK and a TONE of its own; let go, the
     * echo keeps that time for three seconds (the tail rings in it), then it is the lead's three sixteenths again.
     * The line runs at half the rate, so it reaches 1.48 s: what goes in is low-passed a little and one sample of two
     * kept, and what comes out is filled in halfway between */
    {
        const uint8_t *ep = fx.par[FL_FX_ECHO];
        int on = (int)(fx.mask >> FL_FX_ECHO & 1u), t;
        float throw_to = on ? 1.0f : 0.0f, spb = 30.0f * SRF / tempo_bpm, fb, ec, wob_to, duck_to;
        if (on)
            fx.echo_t = ep[0];
        else if (fx.echo_keep > 0) {
            if (!--fx.echo_keep)
                fx.echo_t = space.time;
        } else
            fx.echo_t = space.time;
        echo_len_to = 0.0f;              /* (a time longer than the line is halved, but never below the time before it) */
        for (t = 0; t <= fx.echo_t; t++) {
            float w = B_ECHOT[t] * spb;
            while (w > (float)(ECHO_N - 128u))   /* (room for WOBBLE's drift) */
                w *= 0.5f;
            if (w > echo_len_to)
                echo_len_to = w;
        }
        fx.echo_fb += ((on ? 0.3f + (float)ep[1] * (0.68f / 32.0f) : space.fb) - fx.echo_fb) * 0.05f;
        fx.echo_c += ((on ? 0.08f + (float)ep[2] * (0.9f / 32.0f) : space.c) - fx.echo_c) * 0.05f;
        fb = fx.echo_fb;
        ec = fx.echo_c * (2.0f - fx.echo_c);    /* (the same TONE at half the rate: 1 - (1 - c)^2) */
        {                                /* WOBBLE's two sines (0.5 Hz and 0.13 Hz) a chunk on; DUCK's follower */
            float c1 = wob_c * 0.9999974f - wob_s * 0.0022796f, c2 = wob_c2 * 0.9999998f - wob_s2 * 0.0005927f, pk;
            wob_s = wob_s * 0.9999974f + wob_c * 0.0022796f;
            wob_c = c1;
            wob_s2 = wob_s2 * 0.9999998f + wob_c2 * 0.0005927f;
            wob_c2 = c2;
            if (!(now_chunk & 1023u)) {  /* (kept on the circle) */
                float m = 1.5f - 0.5f * (wob_c * wob_c + wob_s * wob_s), m2 = 1.5f - 0.5f * (wob_c2 * wob_c2 + wob_s2 * wob_s2);
                wob_c *= m; wob_s *= m; wob_c2 *= m2; wob_s2 *= m2;
            }
            wob_to = space.wob * (0.35f * wob_s + 0.15f * wob_s2);   /* (in the line's samples: half) */
            pk = P[FL_LEAD].peak;
            duck_env = pk > duck_env ? duck_env + (pk - duck_env) * 0.3f : duck_env * 0.9971f;
            duck_env = duck_env < 1e-9f ? 0.0f : duck_env;   /* (2.0: no denormals as it dies away) */
            duck_to = 1.0f - space.duck * (duck_env * 4.0f > 1.0f ? 1.0f : duck_env * 4.0f);
        }
        /* (2.0) the repeats go from side to side: a pan that turns half a cycle in the time the line takes (its length
         * and WOBBLE's drift), so each repeat lands on the other side from the one before */
        float pinc = 1.0f / (echo_len + wob_now + 1.0f), ew = 0.8f * st_wnow;
        for (i = 0; i < CH; i += 2) {
            float rp, f, d, in, x0, x1, pv, gl, gr;
            int32_t k;
            echo_pan_ph += pinc;
            if (echo_pan_ph >= 2.0f)
                echo_pan_ph -= 2.0f;
            pv = 2.0f * sin01(0.5f * echo_pan_ph);   /* (flat at each side, crossing quickly) */
            pv = pv > 1.0f ? 1.0f : pv < -1.0f ? -1.0f : pv;
            gl = 1.0f + ew * pv;
            gr = 1.0f - ew * pv;
            echo_len += (echo_len_to - echo_len) * 0.0008f;
            wob_now += (wob_to - wob_now) * (2.0f / CHF);
            duck_g += (duck_to - duck_g) * 0.04f;
            echo_throw += (throw_to - echo_throw) * 0.02f;
            if (echo_throw < 0.0001f)
                echo_throw = 0.0f;
            rp = (float)echo_w - echo_len - wob_now + 0.75f;     /* (the filters in and out are 1.5 samples late) */
            if (rp < 0.0f)
                rp += (float)ECHO_N;
            k = (int32_t)rp;
            f = rp - (float)k;
            k &= (int32_t)(ECHO_N - 1u);
            d = ((float)echo_buf[k] + f * (float)(echo_buf[(k + 1) & (ECHO_N - 1u)] - echo_buf[k])) * (1.0f / 16384.0f);
            echo_lp += ec * (d - echo_lp);
            x0 = echo_in[i] + echo_throw * 0.5f * (l[i] + r[i]);
            x1 = echo_in[i + 1] + echo_throw * 0.5f * (l[i + 1] + r[i + 1]);
            in = 0.125f * (echo_x2 + 3.0f * (echo_x + x0) + x1) + echo_lp * fb;  /* (1 3 3 1: most of what the half
                                                                                rate cannot hold, away) */
            echo_x2 = x0;
            echo_x = x1;
            echo_buf[echo_w] = to16(in);
            echo_w = (echo_w + 1u) & (ECHO_N - 1u);
            d *= duck_g;                 /* (the repeats go round as they were: only what is heard dips) */
            x0 = 0.5f * (echo_d + d);
            echo_d = d;
            l[i] += x0 * gl;
            r[i] += x0 * gr;
            verb_in[i] += x0 * 0.15f;
            l[i + 1] += d * gl;
            r[i + 1] += d * gr;
            verb_in[i + 1] += d * 0.15f;
        }
        if (fl_abs(echo_lp) < 1e-12f)
            echo_lp = 0.0f;
    }

    room_in(l, r, verb_in);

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
    if (fan.step < 7)
        fanfare(l, r);
}

FL_SND_RAM void fl_eng_render(int32_t *lr, uint32_t n, float gain)
{
    uint32_t k = 0;
    float g = gain * 8388000.0f, pk = 0.0f;     /* (a hair under full scale: the limit's 1.0 may round a bit up) */
    while (k < n) {
        if (!out_have) {
            static float nl[CH], nr[CH];     /* (not on the audio interrupt's stack) */
            float top = 0.0f, need, to, g0 = lim_g, dg;
            int i;
            chunk(nl, nr);               /* the chunk after the one that goes out now */
            for (i = 0; i < CH; i++) {
                float a, b;
                dc_l += 0.0015f * (nl[i] - dc_l);    /* what does not move (a driven bass leaves some) is taken out */
                dc_r += 0.0015f * (nr[i] - dc_r);
                a = nl[i] = (nl[i] - dc_l) * LIM_UP;
                b = nr[i] = (nr[i] - dc_r) * LIM_UP;
                a = fl_abs(a) > fl_abs(b) ? fl_abs(a) : fl_abs(b);
                if (a > top)
                    top = a;
            }
            need = top > LIM_TOP ? LIM_TOP / top : 1.0f;
            to = need < lim_need ? need : lim_need;      /* this chunk ends no higher than it and the next can take */
            if (to < g0)
                lim_hold = LIM_HOLD;     /* down, by this chunk's end */
            else if (to < g0 * 1.06f) {
                to = g0;                 /* (a peak about as high as the last: held on) */
                lim_hold = LIM_HOLD;
            } else if (lim_hold) {
                lim_hold--;
                to = g0;
            } else {
                float up = g0 + (1.0f - g0) * LIM_BACK;
                to = up < to ? up : to;
                if (to > 0.9999f)
                    to = 1.0f;
            }
            dg = (to - g0) * (1.0f / CHF);
            for (i = 0; i < CH; i++) {
                g0 += dg;
                out_l[i] = lim_l[i] * g0;
                out_r[i] = lim_r[i] * g0;
                lim_l[i] = nl[i];
                lim_r[i] = nr[i];
            }
            lim_need = need;
            lim_g = to;
            if (to < lim_low)
                lim_low = to;
            out_have = CH;
            out_at = 0;
        }
        while (out_have && k < n) {
            float a, b;
            a = out_l[out_at];
            b = out_r[out_at];
            lr[2u * k] = (int32_t)(a * g);
            lr[2u * k + 1u] = (int32_t)(b * g);
            a = fl_abs(a) > fl_abs(b) ? fl_abs(a) : fl_abs(b);
            if (a > pk)
                pk = a;
            out_at++;
            out_have--;
            k++;
        }
    }
    out_loud = pk > out_loud * 0.7f ? pk : out_loud * 0.7f;
}
float fl_eng_loud(void) { return out_loud; }
int fl_eng_limit(void)
{
    int v = (int)(lim_low * 1000.0f + 0.5f);
    lim_low = lim_g;
    return v;
}
