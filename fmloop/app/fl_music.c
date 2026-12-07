/* FMLOOP's harmony and the band's lists. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "fl_music.h"
#include "db_harm.h"

static const uint8_t SCALES[FL_NSCALE][7] = {
    {0, 2, 4, 5, 7, 9, 11},             /* MAJOR */
    {0, 2, 3, 5, 7, 8, 10},             /* MINOR */
    {0, 2, 3, 5, 7, 9, 10},             /* DORIAN */
    {0, 1, 3, 5, 7, 8, 10},             /* PHRYGIAN */
    {0, 2, 4, 6, 7, 9, 11},             /* LYDIAN */
    {0, 2, 4, 5, 7, 9, 10},             /* MIXOLYDIAN */
    {0, 2, 3, 5, 7, 8, 11},             /* HARMONIC (minor with the raised seventh) */
};
static const char *const SCALE_NAME[FL_NSCALE] = {"MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "HARMONIC"};
/* from a scale's first note up to the major scale with the same notes (which decides sharps or flats in the names) */
static const uint8_t TO_MAJOR[FL_NSCALE] = {0, 3, 10, 8, 7, 5, 3};
static const char *const SHARP[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const FLAT[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
static const char *const KEYN[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const MODN[FL_NMOD] = {"FLIP", "7TH", "SUS4", "ADD9", "FLAT", "6TH", "SUS2", "DIM", "INV 1", "INV 2", "WIDE"};
/* the FM-1's black keys from the left (F#3 G#3 A#3, C#4 D#4, F#4 G#4 A#4, C#5 D#5, F#5): the voicing under the left
 * hand, the five changes of 1.0 where they were (C# FLIP .. A# FLAT), the rest on the right */
static const uint16_t BLACKMOD[11] = {FL_M_INV1, FL_M_INV2, FL_M_WIDE, FL_M_FLIP, FL_M_7TH, FL_M_SUS, FL_M_ADD9,
                                      FL_M_FLAT, FL_M_SUS2, FL_M_13TH, FL_M_DIM};

const char *fl_scale_name(int s) { return SCALE_NAME[s < 0 || s >= FL_NSCALE ? 0 : s]; }
const char *fl_key_name(int k) { return KEYN[((k % 12) + 12) % 12]; }
const char *fl_mod_name(int b) { return MODN[b < 0 || b >= FL_NMOD ? 0 : b]; }
unsigned fl_black_mod(int k) { return k < 0 || k >= 11 ? 0u : BLACKMOD[k]; }

uint16_t fl_scale_pcs(int key, int scale)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < 7; i++)
        m |= (uint16_t)(1u << ((key + SCALES[scale][i]) % 12));
    return m;
}

static char *put(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}

void fl_chord_build(fl_chord *c, int key, int scale, int degree, unsigned mods)
{
    const uint8_t *s = SCALES[scale < 0 || scale >= FL_NSCALE ? 0 : scale];
    int d = ((degree % 7) + 7) % 7, root, third, fifth, sev, i, sharp, major_tonic;
    char *nm = c->name;
    const char *q;
    key = ((key % 12) + 12) % 12;
    root = key + s[d];
    third = (s[(d + 2) % 7] + 12 - s[d]) % 12;
    fifth = (s[(d + 4) % 7] + 12 - s[d]) % 12;
    sev = (s[(d + 6) % 7] + 12 - s[d]) % 12;
    if (mods & FL_M_FLAT) {              /* a half step down and major: bVI, bVII, bIII, bII */
        root += 11;
        third = 4;
        fifth = 7;
        sev = 11;
    }
    if (mods & FL_M_FLIP) {
        third = third == 4 ? 3 : 4;
        fifth = 7;
        sev = 10;                        /* a flipped chord's seventh is the small one: E7, Fm7 */
    }
    if (mods & FL_M_DIM) {
        third = 3;
        fifth = 6;
        sev = 9;                         /* a diminished chord's seventh is the diminished one: Bdim7 */
    }
    if (mods & FL_M_SUS2)
        third = 2;
    if (mods & FL_M_SUS)                 /* (both: the fourth wins, and the second stays as a ninth) */
        third = 5;
    root %= 12;
    c->root = (uint8_t)root;
    c->n = 3;
    c->iv[0] = 0;
    c->iv[1] = (uint8_t)third;
    c->iv[2] = (uint8_t)fifth;
    if (mods & FL_M_7TH)
        c->iv[c->n++] = (uint8_t)sev;
    if ((mods & FL_M_ADD9) || ((mods & FL_M_SUS2) && (mods & FL_M_SUS)))
        c->iv[c->n++] = 14;
    if ((mods & FL_M_13TH) && c->n < 5)
        c->iv[c->n++] = 21;
    /* what a bass line may reach for above the chord: its seventh as above, and the scale's own fourth an octave up
     * (a borrowed chord: the raised one) unless that sits a half step over a major third */
    c->sev = (uint8_t)sev;
    c->elev = (uint8_t)((mods & FL_M_FLAT) ? 18 : 12 + (s[(d + 3) % 7] + 12 - s[d]) % 12);
    if (third == 4 && c->elev == 17)
        c->elev = 19;
    c->inv = (uint8_t)(((mods & FL_M_INV1) ? 1 : 0) + ((mods & FL_M_INV2) ? 2 : 0));
    if (c->inv == 3 && !(mods & FL_M_7TH))   /* no seventh to put at the bottom: the fifth */
        c->inv = 2;
    c->wide = (uint8_t)((mods & FL_M_WIDE) != 0);
    c->pcs = 0;
    for (i = 0; i < c->n; i++)
        c->pcs |= (uint16_t)(1u << ((root + c->iv[i]) % 12));

    /* its name: sharps in the sharp keys, flats in the others and for every borrowed chord */
    major_tonic = (key + TO_MAJOR[scale < 0 || scale >= FL_NSCALE ? 0 : scale]) % 12;
    sharp = major_tonic == 7 || major_tonic == 2 || major_tonic == 9 || major_tonic == 4 || major_tonic == 11 ||
            major_tonic == 6;
    nm = put(nm, (sharp && !(mods & FL_M_FLAT)) ? SHARP[root] : FLAT[root]);
    {
        int minor = third == 3, dim = third == 3 && fifth == 6, aug = third == 4 && fifth == 8, sus = third == 5,
            sus2 = third == 2;
        int has7 = (mods & FL_M_7TH) != 0, has9 = (mods & FL_M_ADD9) != 0;
        if ((mods & FL_M_13TH) && !has9)     /* a sixth on top: C6, Cmaj13 (with a ninth too, the ninth names it) */
            q = !has7 ? (minor ? "m6" : "6") : minor ? "m13" : sev == 11 ? "maj13" : "13";
        else if (has7 && has9)
            q = sus ? "9sus" : sus2 ? "7sus2" : dim ? "m9b5" : minor ? (sev == 11 ? "mM9" : "m9") : sev == 11 ? "maj9" : "9";
        else if (has7)
            q = sus ? "7sus" : sus2 ? "7sus2" : dim ? (sev == 9 ? "dim7" : "m7b5") : minor ? (sev == 11 ? "mM7" : "m7") :
                aug ? "aug7" : sev == 11 ? "maj7" : "7";
        else if (has9)
            q = sus ? "sus9" : sus2 ? "sus2" : dim ? "dim9" : minor ? "madd9" : "add9";
        else
            q = sus ? "sus" : sus2 ? "sus2" : dim ? "dim" : minor ? "m" : aug ? "aug" : "";
        nm = put(nm, q);
    }
    if (c->inv) {                        /* a slash chord: the note at the bottom, named as the chord's own */
        int b = (root + c->iv[c->inv == 3 ? 3 : c->inv]) % 12;
        nm = put(nm, "/");
        put(nm, (sharp && !(mods & FL_M_FLAT)) ? SHARP[b] : FLAT[b]);
    }
}

int fl_chord_voice(const fl_chord *c, int centre, uint8_t *notes)
{
    int i, j, n = 0, b, bass_iv = c->iv[c->inv == 3 ? 3 : c->inv], lo, bot;
    /* the bass: the root (or, inverted, the note the inversion puts at the bottom) in the octave that starts a
     * twelfth and a half below the centre; WIDE: an octave lower still */
    b = centre - 19 - (c->wide ? 12 : 0);
    b += ((c->root + bass_iv - b) % 12 + 12) % 12;
    notes[n++] = (uint8_t)(b < 0 ? 0 : b > 127 ? 127 : b);
    /* the hands: closed around the centre, the ninth and the sixth on top; inverted, the bottom note of the hands is
     * the inversion's, and everything else is above it */
    bot = centre - 5 + ((c->root + bass_iv - (centre - 5)) % 12 + 12) % 12;
    for (i = 0; i < c->n; i++) {
        int p;
        lo = c->iv[i] >= 12 ? (c->inv && bot > centre ? bot + 1 : centre + 1) : c->inv ? bot : centre - 5;
        p = lo + (((c->root + c->iv[i]) - lo) % 12 + 12) % 12;
        notes[n++] = (uint8_t)(p < 0 ? 0 : p > 127 ? 127 : p);
    }
    for (i = 2; i < n; i++) {            /* the upper notes in rising order (a strum runs up them) */
        uint8_t v = notes[i];
        for (j = i; j > 1 && notes[j - 1] > v; j--)
            notes[j] = notes[j - 1];
        notes[j] = v;
    }
    if (c->wide)                         /* spread: every second note of the hands an octave up (a drop voicing, turned) */
        for (i = 2; i < n; i += 2)
            if (notes[i] + 12 <= 127)
                notes[i] = (uint8_t)(notes[i] + 12);
    if (c->wide)
        for (i = 2; i < n; i++) {
            uint8_t v = notes[i];
            for (j = i; j > 1 && notes[j - 1] > v; j--)
                notes[j] = notes[j - 1];
            notes[j] = v;
        }
    return n;
}

void fl_guide(const fl_chord *c, int key, int scale, uint16_t *root, uint16_t *tones, uint16_t *safe)
{
    uint16_t sc = fl_scale_pcs(((key % 12) + 12) % 12, scale), rub;
    if (!c) {
        *root = (uint16_t)(1u << (((key % 12) + 12) % 12));
        *tones = 0;
        *safe = (uint16_t)(sc & ~*root);
        return;
    }
    rub = (uint16_t)(((c->pcs << 1) | (c->pcs >> 11)) & 0xFFFu);     /* a half step above a chord note: it rubs */
    *root = (uint16_t)(1u << c->root);
    *tones = (uint16_t)(c->pcs & ~*root);
    *safe = (uint16_t)(sc & ~c->pcs & ~rub);
}

int fl_map_note(int note, int key, int scale, int in_key)
{
    static const int8_t WHITE[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
    int oct, pc, up = 0, out;
    if (!in_key)
        return note < 0 ? 0 : note > 127 ? 127 : note;
    key = ((key % 12) + 12) % 12;
    if (key > 6)                         /* the nearer way round: A is three below C, not nine above */
        key -= 12;
    oct = note / 12;
    pc = note % 12;
    if (WHITE[pc] < 0) {                 /* a black key: the white key under it, a half step up */
        pc--;
        up = 1;
    }
    out = oct * 12 + key + SCALES[scale < 0 || scale >= FL_NSCALE ? 0 : scale][WHITE[pc]] + up;
    return out < 0 ? 0 : out > 127 ? 127 : out;
}

/* ------------------------------------------------------------ progressions --- */
/* degrees: 0 = I .. 6 = VII, as the white keys C D E F G A B play them in a major key */
#define I_ 0
#define II 1
#define III 2
#define IV 3
#define V_ 4
#define VI 5
#define VII 6
#define FL FL_M_FLIP
#define S7 FL_M_7TH
#define SU FL_M_SUS
#define A9 FL_M_ADD9
#define FT FL_M_FLAT
#define TH FL_M_13TH
#define N1 FL_M_INV1
#define N2 FL_M_INV2
#define S2 FL_M_SUS2
/* (a song keeps its progression by its place in this list: new ones go at the end) */
static const fl_prog PROGS[] = {
    {"FREE", 0, {{0, 0, 0}}},
    /* the plain ones */
    {"POP FOUR", 4, {{I_, 0, 4}, {V_, 0, 4}, {VI, 0, 4}, {IV, 0, 4}}},
    {"SAD FOUR", 4, {{VI, 0, 4}, {IV, 0, 4}, {I_, 0, 4}, {V_, 0, 4}}},
    {"FIFTIES", 4, {{I_, 0, 4}, {VI, 0, 4}, {IV, 0, 4}, {V_, 0, 4}}},
    {"CANON", 8, {{I_, 0, 2}, {V_, 0, 2}, {VI, 0, 2}, {III, 0, 2}, {IV, 0, 2}, {I_, 0, 2}, {IV, 0, 2}, {V_, 0, 2}}},
    {"ROYAL ROAD", 4, {{IV, S7, 4}, {V_, S7, 4}, {III, S7, 4}, {VI, S7, 4}}},
    {"CIRCLE", 4, {{VI, S7, 4}, {II, S7, 4}, {V_, S7, 4}, {I_, S7, 4}}},
    {"TWO FIVE", 4, {{II, S7, 4}, {V_, S7, 4}, {I_, S7, 4}, {VI, S7, 4}}},
    {"TWELVE BAR", 12, {{I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, S7 | FL, 4}, {IV, 0, 4}, {IV, 0, 4}, {I_, 0, 4}, {I_, 0, 4},
                        {V_, S7, 4}, {IV, 0, 4}, {I_, 0, 4}, {V_, S7, 4}}},
    /* the old consoles */
    {"BOSS FIGHT", 4, {{VI, 0, 4}, {IV, 0, 4}, {V_, 0, 4}, {VI, 0, 4}}},
    {"FORTRESS", 4, {{VI, 0, 4}, {V_, 0, 4}, {IV, 0, 4}, {V_, 0, 4}}},
    {"VICTORY", 4, {{VI, FT, 4}, {VII, FT, 4}, {I_, 0, 4}, {I_, SU, 4}}},
    {"ANDALUSIA", 4, {{VI, 0, 4}, {V_, 0, 4}, {IV, 0, 4}, {III, FL, 4}}},
    /* in the manner of Radiohead */
    {"CREEPER", 4, {{I_, 0, 4}, {III, FL, 4}, {IV, 0, 4}, {IV, FL, 4}}},
    {"NO ALARMS", 4, {{I_, 0, 4}, {I_, 0, 4}, {IV, FL, 4}, {IV, FL, 4}}},
    {"KARMA", 8, {{II, 0, 4}, {V_, 0, 4}, {VI, 0, 4}, {I_, 0, 4}, {II, 0, 4}, {VII, FT, 4}, {VI, 0, 4}, {I_, 0, 4}}},
    {"RIGHT PLACE", 4, {{I_, 0, 4}, {II, FT, 4}, {III, FT, 4}, {III, FT, 4}}},
    {"EXIT", 4, {{VI, 0, 4}, {III, FL, 4}, {I_, 0, 4}, {II, FL, 4}}},
    {"FISHES", 4, {{II, S7, 4}, {III, S7, 4}, {V_, 0, 4}, {IV, S7, 4}}},
    {"FADE OUT", 4, {{VI, 0, 4}, {VI, SU, 4}, {III, 0, 4}, {I_, 0, 4}}},
    {"JUST SO", 4, {{I_, 0, 4}, {III, FT, 4}, {II, FL, 4}, {IV, 0, 4}}},
    {"PYRAMID", 4, {{I_, 0, 4}, {II, FT | S7, 4}, {III, FT, 4}, {II, FT | S7, 4}}},
    {"HIGH DRY", 4, {{II, S7, 4}, {IV, A9, 4}, {I_, 0, 4}, {I_, 0, 4}}},
    {"LUCKY", 4, {{VI, 0, 4}, {II, 0, 4}, {I_, 0, 4}, {III, 0, 4}}},
    /* film and further out */
    {"STARSHIP", 4, {{I_, 0, 4}, {VI, FT, 4}, {I_, 0, 4}, {III, FT, 4}}},
    {"LYDIAN LIFT", 4, {{I_, A9, 4}, {II, FL, 4}, {I_, A9, 4}, {II, FL, 4}}},
    {"DORIAN VAMP", 4, {{VI, S7, 4}, {II, FL, 4}, {VI, S7, 4}, {II, FL | S7, 4}}},
    {"ROCK STEPS", 4, {{I_, 0, 4}, {VII, FT, 4}, {VI, FT, 4}, {VII, FT, 4}}},
    {"DREAM", 4, {{I_, S7, 4}, {IV, S7, 4}, {I_, S7, 4}, {IV, FL | S7, 4}}},
    {"ICE CAVE", 4, {{VI, A9, 4}, {IV, S7, 4}, {VI, FT | S7, 4}, {III, FL, 4}}},
    /* in the manner of Dorian Concept's "Hide": a Dorian minor ninth, then the major chords a third, a fifth and a
     * seventh above it with their sixths on top (KEY Eb for F Dorian). Made for METER 7/8 and the bass line CLIMB */
    {"HIDEOUT", 4, {{II, S7 | A9, 4}, {IV, S7 | TH, 4}, {VI, S7 | A9, 4}, {I_, TH, 4}}},
    /* the long ones: five to eight chords, a loop of five to eight bars (SETUP LOOP: PROGRESSION records one whole) */
    {"FIVE ALIVE", 5, {{I_, 0, 4}, {V_, N1, 4}, {VI, 0, 4}, {IV, 0, 4}, {V_, SU, 4}}},
    {"DRIFT", 5, {{I_, S2, 4}, {IV, N2, 4}, {VI, S7, 4}, {V_, N1, 4}, {IV, S2, 4}}},
    {"BLUE BOMBER", 6, {{VI, 0, 4}, {IV, 0, 4}, {V_, 0, 4}, {VI, 0, 4}, {II, 0, 4}, {III, FL, 4}}},
    {"SUNSET", 6, {{I_, A9, 4}, {III, S7, 4}, {VI, S7, 4}, {IV, A9, 4}, {II, S7, 4}, {V_, SU, 4}}},
    {"ALL FIFTHS", 7, {{I_, S7, 4}, {IV, S7, 4}, {VII, S7, 4}, {III, S7, 4}, {VI, S7, 4}, {II, S7, 4}, {V_, S7, 4}}},
    {"DESCENT", 8, {{I_, 0, 4}, {V_, N1, 4}, {VI, 0, 4}, {III, N1, 4}, {IV, 0, 4}, {I_, N1, 4}, {II, S7, 4}, {V_, SU, 4}}},
};
#define NFIXED ((int)(sizeof PROGS / sizeof PROGS[0]))

/* The last two are not written down: each is a walk of eight chords, a bar each, that leaves the key's own chord by
 * neighbours sharing two of its three notes (Riemann's P, L and R, and two of them at once: dicebox db_harm.h) and
 * always ends one step from home, so that the loop closes. WANDER keeps mostly to the key; WANDER FAR takes the
 * film-score turns (C to Ab, C to E, C to Eb). fl_seq lays them out with fl_prog_walk, a new walk as its dice say. */
#define W8 {{I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}, {I_, 0, 4}}
static fl_prog WANDER[2] = {{"WANDER", 8, W8}, {"WANDER FAR", 8, W8}};

int fl_nprog(void) { return NFIXED + 2; }
const fl_prog *fl_prog_get(int i)
{
    if (i >= NFIXED && i < NFIXED + 2)
        return &WANDER[i - NFIXED];
    return &PROGS[i < 0 || i >= NFIXED ? 0 : i];
}
int fl_prog_wander(int i) { return i >= NFIXED && i < NFIXED + 2 ? i - NFIXED + 1 : 0; }

/* a triad (db_harm.h's number) as a step of the scale and the black keys' changes: the scale's own chord on its
 * root, FLIP, or FLAT on the step above (the borrowed major chord a half step lower; FLIP with it for its minor).
 * In every scale but HARMONIC that reaches all 24; 0 when it does not */
static int triad_step(int key, int scale, int t, fl_pstep *st)
{
    static const uint16_t TRY[4] = {0, FL_M_FLIP, FL_M_FLAT, FL_M_FLAT | FL_M_FLIP};
    fl_chord c;
    int m, d;
    for (m = 0; m < 4; m++)
        for (d = 0; d < 7; d++) {
            fl_chord_build(&c, key, scale, d, TRY[m]);
            if (c.root == harm_root(t) && c.pcs == harm_triad_pcs(t)) {
                st->deg = (uint8_t)d;
                st->mods = TRY[m];
                return 1;
            }
        }
    return 0;
}
void fl_prog_walk(int key, int scale, uint32_t lane, uint32_t var)
{
    static const uint8_t MINOR[FL_NSCALE] = {0, 1, 1, 1, 0, 0, 1};      /* the key's own chord: minor or major */
    const harm_style st[2] = {HARM_GENTLE, HARM_STRANGE};
    uint8_t w[8];
    int i, j, home;
    scale = scale < 0 || scale >= FL_NSCALE ? 0 : scale;
    home = harm_triad(key, MINOR[scale]);
    for (i = 0; i < 2; i++) {
        harm_walk(lane ^ (uint32_t)i * 0x9E3779B9u, var, home, 8, &st[i], w);
        for (j = 0; j < 8; j++) {
            fl_pstep *s = &WANDER[i].s[j];
            if (!triad_step(key, scale, w[j], s) && !triad_step(key, scale, harm_P(w[j]), s)) {
                s->deg = 0;              /* (HARMONIC has no chord on its sixth's flat: the parallel, or home) */
                s->mods = 0;
            }
            s->beats = 4;
        }
    }
}

/* ------------------------------------------------------------------ meters --- */
static const fl_meter METERS[FL_NMETER] = {
    {"4/4", 16, 4, {0, 4, 8, 12}, 8, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}},
    {"3/4", 12, 3, {0, 4, 8}, 8, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    /* three beats and two: the first three of a pattern, then its first two again */
    {"5/4", 20, 5, {0, 4, 8, 12, 16}, 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7}},
    /* 3 + 2 + 2 eighths: a pattern's first three eighths, then its second half */
    {"7/8", 14, 3, {0, 6, 10}, 6, {0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15}},
};
const fl_meter *fl_meter_get(int i) { return &METERS[i < 0 || i >= FL_NMETER ? 0 : i]; }
int32_t fl_prog_pos(int meter, int beats)
{
    const fl_meter *m = fl_meter_get(meter);
    return ((int32_t)(beats >> 2) * m->steps + ((beats & 2) ? m->half : 0)) * FL_STEP;
}
int32_t fl_prog_ticks(const fl_prog *p, int meter)
{
    int i, b = 0;
    for (i = 0; i < p->n; i++)
        b += p->s[i].beats;
    return fl_prog_pos(meter, b);
}
int fl_prog_step(const fl_prog *p, int meter, int32_t at, int32_t *end)
{
    int i, b = 0;
    for (i = 0; i < p->n; i++) {
        b += p->s[i].beats;
        *end = fl_prog_pos(meter, b);
        if (at < *end)
            return i;
    }
    return p->n ? p->n - 1 : 0;
}

/* ------------------------------------------------------------------ beats --- */
/* drums by their place in the kit: 0 kick, 1 second kick, 2 snare, 3 clap, 4 rim, 5 hat, 6 open hat, 7 shaker,
 * 8..10 toms, 11 crash, 12 cowbell, 13 zap, 14 coin, 15 blast */
static const fl_beat BEATS[] = {
    {"OFF", 0, {{-1, 0}}},
    {"FOUR FLOOR", 0, {{0, "X...X...X...X..."}, {3, "....x.......x..."}, {5, "x.o.x.o.x.o.x.o."}, {6, "..x...x...x...x."}, {-1, 0}}},
    {"BACKBEAT", 0, {{0, "X.......x.x....."}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {-1, 0}}},
    {"BOOM BAP", 28, {{0, "X.....x...x....."}, {2, "....X.......X..o"}, {5, "x.x.x.x.x.x.x.x."}, {-1, 0}}},
    {"BREAK", 0, {{0, "X.x.......x....."}, {2, "....X..o.o..X..."}, {5, "x.x.x.x.x.x.x.x."}, {6, "..............x."}, {-1, 0}}},
    {"HALF TIME", 0, {{0, "X.........x....."}, {2, "........X......."}, {5, "x.x.x.x.x.x.xox."}, {-1, 0}}},
    {"CHIP RUN", 0, {{0, "X...x...X...x..."}, {2, "....X.......X.x."}, {5, "xoxoxoxoxoxoxoxo"}, {-1, 0}}},
    {"SHUFFLE", 60, {{0, "X.....x.X......."}, {2, "....X.......X..."}, {5, "x.xxx.xxx.xxx.xx"}, {-1, 0}}},
    {"TRIBAL", 0, {{0, "X..x..x...x.x..."}, {8, "..x.....x......."}, {9, ".....x.......x.."}, {7, "x.x.x.x.x.x.x.x."}, {4, "....x.......x..."}}},
    {"DISCO", 0, {{0, "X...X...X...X..."}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {6, "..x...x...x...x."}, {12, "x..x..x.x..x..x."}}},
};
int fl_nbeat(void) { return (int)(sizeof BEATS / sizeof BEATS[0]); }
const fl_beat *fl_beat_get(int i) { return &BEATS[i < 0 || i >= fl_nbeat() ? 0 : i]; }

/* fills: what the drums play to the end of the bar when one is asked for. Each is a whole bar that gets busier as it
 * goes, so that it is a fill from wherever in the bar it starts: the snare's roll, down the toms, stops */
static const fl_beat FILLS[] = {
    {"ROLL", 0, {{0, "X.......X......."}, {2, "....o.o.o.ooxxxX"}, {-1, 0}}},
    {"TOMS", 0, {{0, "X.....x........."}, {2, "....X..x........"}, {10, "........xx......"}, {9, "...........xx..."}, {8, "..............xX"}}},
    {"STOPS", 0, {{0, "X.....X...X....."}, {2, "...X.....X..X.xX"}, {6, "......x........."}, {-1, 0}}},
};
int fl_nfill(void) { return (int)(sizeof FILLS / sizeof FILLS[0]); }
const fl_beat *fl_fill_get(int i) { return &FILLS[i < 0 || i >= fl_nfill() ? 0 : i]; }

static const fl_line LINES[] = {
    {"OFF", 0, "................"},
    {"ROOTS", 3600, "R..............."},
    {"EIGHTHS", 380, "R.R.R.R.R.R.R.R."},
    {"OCTAVES", 380, "R.O.R.O.R.O.R.O."},
    {"OFFBEAT", 360, "..R...R...R...R."},
    {"WALK", 860, "R...T...F...S..."},
    {"PUSH", 620, "R.....R.....F..."},
    {"GALLOP", 200, "R.RRR.RRR.RRR.RR"},
    {"CHIP ARP", 200, "ROFOROFOROFOROFO"},
    /* up through the chord and past its octave in eighths, three and two and two: root, fifth, seventh; ninth, tenth;
     * eleventh, seventh. In 7/8 the rest falls away and the figure fills the bar */
    {"CLIMB", 440, "R.F.7...9.t.e.v."},
};
int fl_nline(void) { return (int)(sizeof LINES / sizeof LINES[0]); }
const fl_line *fl_line_get(int i) { return &LINES[i < 0 || i >= fl_nline() ? 0 : i]; }

static const char *const CSTYLE[FL_NCSTYLE] = {"BLOCK", "STRUM", "ARP", "UP DOWN", "PULSE", "PUSH"};
const char *fl_cstyle_name(int i) { return CSTYLE[i < 0 || i >= FL_NCSTYLE ? 0 : i]; }
static const char *const LSTYLE[FL_NLSTYLE] = {"OFF", "ARP", "FAST ARP", "TWINKLE"};
const char *fl_lstyle_name(int i) { return LSTYLE[i < 0 || i >= FL_NLSTYLE ? 0 : i]; }
