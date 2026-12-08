/* FMLOOP's harmony and the band's lists. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "fl_music.h"
#include "db_harm.h"

/* The seven notes each scale's chords are built from. A five- or six-note scale has no chord on every step, so its
 * chords are its parent mode's (MAJOR PENTA: MAJOR's; MINOR PENTA and HIRAJOSHI: MINOR's; BLUES: DORIAN's, the i and
 * the major IV of the blues; IN SEN: PHRYGIAN's), and MEL below says which of the notes a melody keeps to. (A song
 * keeps its scale by its place in the list: new ones go at the end.) */
static const uint8_t SCALES[FL_NSCALE][7] = {
    {0, 2, 4, 5, 7, 9, 11},             /* MAJOR */
    {0, 2, 3, 5, 7, 8, 10},             /* MINOR */
    {0, 2, 3, 5, 7, 9, 10},             /* DORIAN */
    {0, 1, 3, 5, 7, 8, 10},             /* PHRYGIAN */
    {0, 2, 4, 6, 7, 9, 11},             /* LYDIAN */
    {0, 2, 4, 5, 7, 9, 10},             /* MIXOLYDIAN */
    {0, 2, 3, 5, 7, 8, 11},             /* HARMONIC (minor with the raised seventh) */
    {0, 2, 4, 5, 7, 9, 11},             /* MAJ PENTA (MAJOR's chords) */
    {0, 2, 3, 5, 7, 8, 10},             /* MIN PENTA (MINOR's chords) */
    {0, 2, 3, 5, 7, 9, 10},             /* BLUES (DORIAN's chords) */
    {0, 1, 3, 5, 6, 8, 10},             /* LOCRIAN: its own chord is diminished */
    {0, 2, 3, 5, 7, 9, 11},             /* MELODIC (minor, the sixth and seventh raised) */
    {0, 1, 4, 5, 7, 8, 10},             /* PHRYG DOM (Phrygian with a major third: the Spanish scale) */
    {0, 2, 3, 6, 7, 8, 11},             /* HUNGARIAN (harmonic minor with a raised fourth) */
    {0, 1, 4, 5, 7, 8, 11},             /* DOUBLE HARM (two augmented seconds) */
    {0, 2, 3, 5, 7, 8, 10},             /* HIRAJOSHI (MINOR's chords) */
    {0, 1, 3, 5, 7, 8, 10},             /* IN SEN (PHRYGIAN's chords) */
};
/* the notes a melody keeps to, as twelve bits from the scale's first note */
#define B5(a, b, c, d, e) (1u << (a) | 1u << (b) | 1u << (c) | 1u << (d) | 1u << (e))
static const uint16_t MEL[FL_NSCALE] = {
    0, 0, 0, 0, 0, 0, 0,                /* (0: the seven of SCALES) */
    B5(0, 2, 4, 7, 9), B5(0, 3, 5, 7, 10), B5(0, 3, 5, 7, 10) | 1u << 6,
    0, 0, 0, 0, 0,
    B5(0, 2, 3, 7, 8), B5(0, 1, 5, 7, 10),
};
static const char *const SCALE_NAME[FL_NSCALE] = {"MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "HARMONIC",
                                                  "MAJ PENTA", "MIN PENTA", "BLUES", "LOCRIAN", "MELODIC", "PHRYG DOM",
                                                  "HUNGARIAN", "DOUBLE HARM", "HIRAJOSHI", "IN SEN"};
/* from a scale's first note up to the major scale with the same notes (which decides sharps or flats in the names) */
static const uint8_t TO_MAJOR[FL_NSCALE] = {0, 3, 10, 8, 7, 5, 3, 0, 3, 10, 1, 3, 8, 3, 8, 3, 8};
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
static const char *const MOVEN[FL_NMOVE] = {"GRACE", "SLIDE", "3RD", "6TH", "OCTAVE", "HOP", "TRILL", "FALL", "ECHO",
                                            "PEDAL", "FLAT"};
static const char *const MOVEW[FL_NMOVE] = {"A QUICK NOTE UNDER IT FIRST", "SLIDES IN FROM THE LAST NOTE",
                                            "A THIRD ABOVE WITH IT", "A SIXTH ABOVE WITH IT", "AN OCTAVE ABOVE WITH IT",
                                            "HOPS AN OCTAVE EACH EIGHTH", "TRILLS WITH THE NOTE ABOVE",
                                            "FALLS AWAY WHEN LET GO", "THREE ECHOES BEHIND IT",
                                            "TAPS THE KEY NOTE UNDER IT", "A HALF STEP DOWN"};
const char *fl_move_name(int m) { return MOVEN[m < 0 || m >= FL_NMOVE ? 0 : m]; }
const char *fl_move_what(int m) { return MOVEW[m < 0 || m >= FL_NMOVE ? 0 : m]; }

uint16_t fl_scale7_pcs(int key, int scale)
{
    uint16_t m = 0;
    int i;
    scale = scale < 0 || scale >= FL_NSCALE ? 0 : scale;
    key = ((key % 12) + 12) % 12;
    for (i = 0; i < 7; i++)
        m |= (uint16_t)(1u << ((key + SCALES[scale][i]) % 12));
    return m;
}
uint16_t fl_scale_pcs(int key, int scale)
{
    unsigned r;
    scale = scale < 0 || scale >= FL_NSCALE ? 0 : scale;
    if (!MEL[scale])
        return fl_scale7_pcs(key, scale);
    key = ((key % 12) + 12) % 12;
    r = (unsigned)MEL[scale] << key;
    return (uint16_t)((r | r >> 12) & 0xFFFu);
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
    c->bass = (uint8_t)((mods & FL_M_PED) ? key : (root + c->iv[c->inv == 3 ? 3 : c->inv]) % 12);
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
    if (c->bass != root) {               /* a slash chord: the note at the bottom, named as the chord's own */
        int b = c->bass;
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
    b += ((c->bass - b) % 12 + 12) % 12;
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

int fl_chord_alter(const fl_chord *c, int key, int scale, int note)
{
    static const int8_t STEP[12] = {0, 1, 1, 2, 2, 3, 4, 4, 4, 5, 6, 6};  /* an interval's name: the root's step + this */
    const uint8_t *s;
    int i, d, rd = -1, r, pc;
    if (!c || note < 0)
        return note;
    key = ((key % 12) + 12) % 12;
    s = SCALES[scale < 0 || scale >= FL_NSCALE ? 0 : scale];
    r = (c->root - key + 12) % 12;
    pc = ((note - key) % 12 + 12) % 12;
    for (i = 0; i < 7 && rd < 0; i++)    /* the root's step: its own, the one it flattens, the one it sharpens */
        if (s[i] == r)
            rd = i;
    for (i = 0; i < 7 && rd < 0; i++)
        if (s[i] == (r + 1) % 12)
            rd = i;
    for (i = 0; i < 7 && rd < 0; i++)
        if (s[i] == (r + 11) % 12)
            rd = i;
    if (rd < 0)
        return note;
    for (i = 0; i < c->n && i < 5; i++) {
        int iv = c->iv[i] % 12, t = (rd + STEP[iv]) % 7, cn = (r + iv) % 12;
        if (s[t] != pc)
            continue;
        for (d = 0; d < 7 && s[d] != cn; d++)
            ;
        if (d < 7)                       /* the chord's note is one of the scale's own: no accidental to take */
            continue;
        if (c->pcs >> ((key + s[t]) % 12) & 1u)  /* the scale's note is the chord's own too */
            return note;
        d = ((r + iv - s[t]) % 12 + 18) % 12 - 6;
        return d >= -2 && d <= 2 ? note + d : note;
    }
    return note;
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
    scale = scale < 0 || scale >= FL_NSCALE ? 0 : scale;
    out = oct * 12 + key + SCALES[scale][WHITE[pc]] + up;
    if (MEL[scale] && !up && !(fl_scale_pcs(key, scale) >> ((out % 12 + 12) % 12) & 1u)) {             /* a white key on a step a pentatonic leaves out: the nearest note it keeps
                                            (the one above when two are as near) */
        uint16_t m = fl_scale_pcs(key, scale);
        int d;
        for (d = 1; d < 3; d++) {
            if (m >> (((out + d) % 12 + 12) % 12) & 1u) { out += d; break; }
            if (m >> (((out - d) % 12 + 12) % 12) & 1u) { out -= d; break; }
        }
    }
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
#define PD FL_M_PED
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

/* After the walks (a song keeps its progression by its place: these come after WANDER FAR so that songs that use it
 * keep it). The devices of the Mega Man 2 title and of a Gravity Man style verse, each made into a loop */
static const fl_prog PROGS2[] = {
    /* the minor iv over the tonic: Cadd9, then F minor with the D kept (now its sixth) over a C that stays */
    {"MINOR FOUR", 4, {{I_, A9, 4}, {IV, FL | TH | PD, 4}, {I_, A9, 4}, {IV, FL | TH | PD, 4}}},
    /* D, E, F, G major over a C pedal, the last with its fourth: the chords climb, the floor holds */
    {"PEDAL RISE", 4, {{II, FL | PD, 4}, {III, FL | PD, 4}, {IV, PD, 4}, {V_, SU | PD, 4}}},
    /* the bass walks down E, D, C under C/E, Bb/D, Am/C, Ab/C, then Bb and home: bVI, bVII, I */
    {"SLASH WALK", 6, {{I_, N1, 4}, {VII, FT | N1, 4}, {VI, N1, 4}, {VI, FT | N1, 4}, {VII, FT, 4}, {I_, 0, 4}}},
    /* i and VI twice, then VI, VII, i (Am F Am F, F G Am Am in C) */
    {"GRAVITY", 8, {{VI, 0, 4}, {IV, 0, 4}, {VI, 0, 4}, {IV, 0, 4}, {IV, 0, 4}, {V_, 0, 4}, {VI, 0, 4}, {VI, 0, 4}}},
};
#define NNEW ((int)(sizeof PROGS2 / sizeof PROGS2[0]))
int fl_nprog(void) { return NFIXED + 2 + NNEW; }
const fl_prog *fl_prog_get(int i)
{
    if (i >= NFIXED && i < NFIXED + 2)
        return &WANDER[i - NFIXED];
    if (i >= NFIXED + 2 && i < NFIXED + 2 + NNEW)
        return &PROGS2[i - NFIXED - 2];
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
    static const uint8_t MINOR[FL_NSCALE] = {0, 1, 1, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 1, 1};     /* the key's own chord: minor or major */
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
    {"OFF", 0, {{-1, 0}}, {{0, 0}}, 0},
    {"FOUR FLOOR", 0, {{0, "X...X...X...X..."}, {3, "....x.......x..."}, {5, "x.o.x.o.x.o.x.o."}, {6, "..x...x...x...x."}, {-1, 0}},
     {{3, ".xxX"}}, 0},
    {"BACKBEAT", 0, {{0, "X.......x.x....."}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {-1, 0}}, {{0, 0}}, 0},
    {"BOOM BAP", 28, {{0, "X.....x...x....."}, {2, "....X.......X..o"}, {5, "x.x.x.x.x.x.x.x."}, {-1, 0}},
     {{0, "x..x"}, {2, "..x."}}, 6},
    {"BREAK", 0, {{0, "X.x.......x....."}, {2, "....X..o.o..X..."}, {5, "x.x.x.x.x.x.x.x."}, {6, "..............x."}, {-1, 0}},
     {{2, "xoxX"}}, 0},
    {"HALF TIME", 0, {{0, "X.........x....."}, {2, "........X......."}, {5, "x.x.x.x.x.x.xox."}, {-1, 0}},
     {{10, "x..."}, {8, "..xX"}}, 0},
    {"CHIP RUN", 0, {{0, "X...x...X...x..."}, {2, "....X.......X.x."}, {5, "xoxoxoxoxoxoxoxo"}, {-1, 0}},
     {{2, "oxxX"}}, 0},
    {"SHUFFLE", 60, {{0, "X.....x.X......."}, {2, "....X.......X..."}, {5, "x.xxx.xxx.xxx.xx"}, {-1, 0}}, {{0, 0}}, 0},
    {"TRIBAL", 0, {{0, "X..x..x...x.x..."}, {8, "..x.....x......."}, {9, ".....x.......x.."}, {7, "x.x.x.x.x.x.x.x."}, {4, "....x.......x..."}},
     {{10, "xx.."}, {8, "..xX"}}, 0},
    {"DISCO", 0, {{0, "X...X...X...X..."}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {6, "..x...x...x...x."}, {12, "x..x..x.x..x..x."}},
     {{6, "x.x."}, {2, "..xX"}}, 0},
    /* (1.9) nine more, each with its own turn into every fourth bar */
    {"RUSH", 0, {{0, "X.x...x.X.x....."}, {2, "....X..x....X..."}, {5, "x.x.x.x.x.x.x.x."}, {3, "............x..."}, {-1, 0}},
     {{2, "x.xx"}, {3, "...X"}}, 0},
    {"GALLOP", 0, {{0, "X.xX....X.xX...."}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {6, "......x.......x."}, {-1, 0}},
     {{10, "x.x."}, {8, "...X"}}, 0},
    {"NEW JACK", 40, {{0, "X..x..X...X..x.."}, {2, "....X.......X..."}, {3, "....x.......x..."}, {5, "xoxoxoxoxoxoxoxo"}, {-1, 0}},
     {{3, "..xx"}, {0, "x..."}}, 6},
    {"MARCH", 0, {{0, "X.......X......."}, {2, "X.ooX.x.X.ooX.xo"}, {5, "....x.......x..."}, {-1, 0}},
     {{2, "xxxX"}}, 11},
    {"TAIKO", 0, {{8, "X...X.x.X...X.x."}, {4, "..x...x...x...x."}, {0, "X.......X......."}, {10, "......xx......xx"}, {-1, 0}},
     {{9, "xx.."}, {8, "..xX"}}, -1},
    {"BOSS FIGHT", 0, {{0, "X.X.X.X.X.X.X.X."}, {2, "....X.......X..."}, {5, "xoxoxoxoxoxoxoxo"}, {6, "..............x."}, {-1, 0}},
     {{2, "xxxX"}}, 0},
    {"BOSSA", 0, {{0, "X..xX..xX..xX..x"}, {4, "x..x..x...x..x.."}, {7, "xoxoxoxoxoxoxoxo"}, {-1, 0}},
     {{4, "x.xx"}}, -1},
    {"ONE DROP", 20, {{0, "........X......."}, {4, "........X......."}, {5, "..x...x...x...x."}, {7, "o.o.o.o.o.o.o.o."}, {-1, 0}},
     {{9, "x.x."}, {8, "..x."}}, -1},
    {"THUNDER", 0, {{0, "XxXxXxXxXxXxXxXx"}, {2, "....X.......X..."}, {5, "x.x.x.x.x.x.x.x."}, {-1, 0}},
     {{10, "xx.."}, {8, "..xX"}}, 0},
};
int fl_nbeat(void) { return (int)(sizeof BEATS / sizeof BEATS[0]); }
const fl_beat *fl_beat_get(int i) { return &BEATS[i < 0 || i >= fl_nbeat() ? 0 : i]; }

/* fills: what the drums play to the end of the bar when one is asked for. Each is a whole bar that gets busier as it
 * goes, so that it is a fill from wherever in the bar it starts: the snare's roll, down the toms, stops */
static const fl_beat FILLS[] = {
    {"ROLL", 0, {{0, "X.......X......."}, {2, "....o.o.o.ooxxxX"}, {-1, 0}}, {{0, 0}}, 0},
    {"TOMS", 0, {{0, "X.....x........."}, {2, "....X..x........"}, {10, "........xx......"}, {9, "...........xx..."}, {8, "..............xX"}}, {{0, 0}}, 0},
    {"STOPS", 0, {{0, "X.....X...X....."}, {2, "...X.....X..X.xX"}, {6, "......x........."}, {-1, 0}}, {{0, 0}}, 0},
    /* (1.9) four more: the hats open up; the drums drop out and come back in; claps; hits with the band */
    {"LIFT", 0, {{0, "X...X...X...X..."}, {6, "..x...x...x...x."}, {2, "........o.x.xxxX"}, {-1, 0}}, {{0, 0}}, 0},
    {"GAP", 0, {{5, "x.x.x.x.x......."}, {0, "X.............xX"}, {-1, 0}}, {{0, 0}}, 0},
    {"CLAPS", 0, {{0, "X.......X......."}, {3, "....x...x.x.xxxX"}, {5, "x.x.x.x.x.x....."}, {-1, 0}}, {{0, 0}}, 0},
    {"HITS", 0, {{0, "X..X..X...X.X..X"}, {11, "X..X..X........."}, {2, "..........x.x.xX"}, {-1, 0}}, {{0, 0}}, 0},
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
    /* the key's first note in eighths whatever the chord: a pedal under it */
    {"PEDAL", 380, "P.P.P.P.P.P.P.P."},
    /* roots in eighths, and on the last eighth before a chord changes, the note a half step under the next root */
    {"APPROACH", 380, "A.A.A.A.A.A.A.A."},
};
int fl_nline(void) { return (int)(sizeof LINES / sizeof LINES[0]); }
const fl_line *fl_line_get(int i) { return &LINES[i < 0 || i >= fl_nline() ? 0 : i]; }

/* ---- the styles ---- */
static const char *const CSTYLE[FL_NCSTYLE] = {"BLOCK", "STRUM", "PICK", "STAB", "ARP", "CHIP", "SHAPES", "EUCLID", "PATTERN"};
const char *fl_cstyle_name(int i) { return CSTYLE[i < 0 || i >= FL_NCSTYLE ? 0 : i]; }
static const char *const LSTYLE[FL_NLSTYLE] = {"OFF", "ARP", "CHIP", "TWINKLE", "SHAPES", "EUCLID", "PATTERN"};
const char *fl_lstyle_name(int i) { return LSTYLE[i < 0 || i >= FL_NLSTYLE ? 0 : i]; }
/* each style's player and its four values as they come */
static const struct { uint8_t eng, v[4]; } SDEF[2][FL_NSTYLE_MAX] = {
    {   {FL_SE_NONE, {0, 0, 0, 0}},     /* OFF */
        {FL_SE_ARP, {FL_OR_UP, 3, 1, 0}},       /* ARP: up, sixteenths, two octaves */
        {FL_SE_ARP, {FL_OR_UP, 7, 0, 0}},       /* CHIP: up, every frame */
        {FL_SE_ARP, {FL_OR_RANDOM, 3, 1, 9}},   /* TWINKLE: anywhere in two octaves, sixteenths, many left out */
        {FL_SE_SHAPE, {FL_SH_SHOUT, 3, 0, 0}},  /* SHAPES: SHOUT, sixteenths, a bar */
        {FL_SE_EUCLID, {2, 6, 0, 3}},           /* EUCLID: three hits of eight (the tresillo), sixteenths */
        {FL_SE_PATTERN, {6, 3, 1, 0}},          /* PATTERN: eight steps, sixteenths, two octaves */
        {FL_SE_NONE, {0, 0, 0, 0}}, {FL_SE_NONE, {0, 0, 0, 0}}},
    {   {FL_SE_NONE, {0, 0, 0, 0}},     /* BLOCK */
        {FL_SE_RHYTHM, {4, 4, 1, 0}},   /* STRUM: FOLK, 9 ms a string, HUMAN */
        {FL_SE_ARP, {FL_OR_TRAVIS, 1, 0, 0}},   /* PICK: a thumb and two fingers, eighths */
        {FL_SE_RHYTHM, {8, 0, 0, 0}},   /* STAB: PUSH, all at once, STRAIGHT */
        {FL_SE_ARP, {FL_OR_UP, 3, 1, 0}},
        {FL_SE_ARP, {FL_OR_UP, 7, 0, 0}},
        {FL_SE_SHAPE, {FL_SH_PRELUDE, 3, 0, 0}},        /* SHAPES: the prelude figure, sixteenths, a bar */
        {FL_SE_EUCLID, {4, 6, 0, 3}},                   /* EUCLID: five of eight (the cinquillo) */
        {FL_SE_PATTERN, {6, 3, 1, 0}}},
};
int fl_style_engine(int chords, int style)
{
    return style < 0 || style >= FL_NSTYLE_MAX ? FL_SE_NONE : SDEF[chords != 0][style].eng;
}
void fl_style_home(int chords, int style, uint8_t *v)
{
    int k;
    for (k = 0; k < 4; k++)
        v[k] = style < 0 || style >= FL_NSTYLE_MAX ? 0 : SDEF[chords != 0][style].v[k];
}
/* The rhythms. A guitarist's hand goes down on the beat and its eighths and comes up between them; these say which
 * of its passes strike. Measured on real comping (strummed guitar loops): a downstroke crosses the strings in 30 to
 * 55 ms, about 9 ms a string; an upstroke catches the top half of them; the strokes stray some 20 ms from the grid
 * and are centred on the beat rather than starting on it. */
static const fl_rhythm RHY[] = {
    {"ONCE",     "D..............."},
    {"HALVES",   "D.......D......."},
    {"QUARTERS", "D...d...D...d..."},
    {"EIGHTHS",  "D.u.D.u.D.u.D.u."},
    {"FOLK",     "D...D.U...U.D.U."},   /* down, down-up, up-down-up: the campfire one */
    {"POP",      "D..U.UD.D..U.UD."},
    {"FUNK",     "D.xU.UxUD.xU.Ux."},   /* sixteenths, the muted chucks between */
    {"CHUCK",    "D...x...D...x..."},   /* boom-chick: a strum, a muted chuck on two and four */
    {"PUSH",     "D..D..D.D..D..D."},   /* three, three, two */
    {"COMP",     "D-....D-........"},   /* a jazz player's Charleston: one, and the and of two, short */
    {"OFFBEAT",  "..U-..U-..U-..U-"},   /* the and of every beat, chopped: ska, house */
    {"GALLOP",   "D.DDD.DDD.DDD.DD"},
};
int fl_nrhythm(void) { return (int)(sizeof RHY / sizeof RHY[0]); }
const fl_rhythm *fl_rhythm_get(int i) { return &RHY[i < 0 || i >= fl_nrhythm() ? 0 : i]; }
static const fl_feel FEEL[FL_NFEEL] = {
    {"STRAIGHT", 32768u, 0, 0, 0, 255},  /* the grid, exactly */
    {"HUMAN", 32768u, 0, 8, 1, 240},
    {"BEHIND", 32768u, 14, 5, 1, 220},   /* laid back: later, and played softer, as players do */
    {"AHEAD", 32768u, -10, 5, 1, 255},
    {"SWING", 39322u, 0, 5, 1, 240},     /* the second eighth of a beat at 60 % */
    {"SHUFFLE", 43691u, 0, 5, 1, 240},   /* at two thirds: triplets */
};
const fl_feel *fl_feel_get(int i) { return &FEEL[i < 0 || i >= FL_NFEEL ? 0 : i]; }
static const char *const ORDER[FL_NORDER] = {"UP", "DOWN", "UP DOWN", "DOWN UP", "INWARD", "OUTWARD", "THUMB",
                                             "PINKY", "ALBERTI", "STAIRS", "TRAVIS", "RANDOM", "WALK"};
const char *fl_order_name(int o) { return ORDER[o < 0 || o >= FL_NORDER ? 0 : o]; }
int fl_order_pick(int o, int n, uint32_t i, uint32_t roll)
{
    uint32_t c, j, u = (uint32_t)n;
    if (n <= 1)
        return 0;
    switch (o) {
    case FL_OR_DOWN: return n - 1 - (int)(i % u);
    case FL_OR_UPDOWN:                   /* (the ends once each: 0 1 2 3 2 1 0 1 ...) */
    case FL_OR_DOWNUP:
        c = 2u * u - 2u;
        j = i % c;
        j = j < u ? j : c - j;
        return o == FL_OR_UPDOWN ? (int)j : n - 1 - (int)j;
    case FL_OR_IN:                       /* from both ends to the middle: 0 n-1 1 n-2 ... */
    case FL_OR_OUT:                      /* from the middle out */
        j = o == FL_OR_IN ? i % u : u - 1u - i % u;
        return (int)(j & 1u ? u - 1u - j / 2u : j / 2u);
    case FL_OR_THUMB: return i & 1u ? 1 + (int)((i / 2u) % (u - 1u)) : 0;           /* the lowest between each */
    case FL_OR_PINKY: return i & 1u ? n - 1 : (int)((i / 2u) % (u - 1u));           /* the highest between each */
    case FL_OR_ALBERTI: {                /* low, high, middle, high (C G E G), a chord's worth at a time, upward */
        static const uint8_t A[4] = {0, 2, 1, 2};
        if (n < 3)
            return (int)(i & 1u);
        return A[i & 3u] + 3 * (int)((i / 4u) % (u / 3u));
    }
    case FL_OR_STAIRS: return (int)((i / 3u + i % 3u) % u);       /* up two, back one: 0 1 2 1 2 3 2 3 4 */
    case FL_OR_TRAVIS: {                 /* the thumb on the beats, low and a little higher; two fingers between */
        uint32_t b2 = u >= 4u ? 1u : 0u, m = u >= 3u ? u - 2u : u - 1u;
        static const uint8_t T[8] = {0, 3, 1, 2, 0, 3, 1, 2};    /* 0 the bass, 1 the second bass, 2 middle, 3 top */
        switch (T[i & 7u]) {
        case 0: return 0;
        case 1: return (int)b2;
        case 2: return (int)m;
        default: return n - 1;
        }
    }
    case FL_OR_RANDOM: return (int)((roll & 0xFFFFu) * u >> 16);
    default: return (int)(i % u);
    }
}
static const int16_t RATE_T[FL_NRATE] = {960, 480, 320, 240, 160, 120, -2, -1};
static const char *const RATE_N[FL_NRATE] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "CHIP 30", "CHIP 60"};
int fl_rate_ticks(int r) { return RATE_T[r < 0 || r >= FL_NRATE ? 3 : r]; }
const char *fl_rate_name(int r) { return RATE_N[r < 0 || r >= FL_NRATE ? 3 : r]; }
static const char *const SKNOB[FL_NSE][4] = {{"", "", "", ""}, {"RHYTHM", "STROKE", "FEEL", "DICE"},
                                           {"ORDER", "RATE", "RANGE", "DICE"}, {"SHAPE", "RATE", "LENGTH", "DICE"},
                                           {"HITS", "STEPS", "TURN", "RATE"}, {"LENGTH", "RATE", "RANGE", "SPICE"}};
const char *fl_style_knob(int e, int k) { return SKNOB[e < 0 || e >= FL_NSE ? 0 : e][k & 3]; }
int fl_style_n(int e, int k)
{
    static const uint8_t N[FL_NSE][4] = {{1, 1, 1, 1}, {0, 11, FL_NFEEL, FL_DICE_MAX + 1},
                                         {FL_NORDER, FL_NRATE, 4, FL_DICE_MAX + 1}, {FL_NSHAPE, FL_NRATE, 3, FL_DICE_MAX + 1},
                                         {16, 15, 16, FL_NRATE}, {15, FL_NRATE, 4, FL_DICE_MAX + 1}};
    if (e == FL_SE_RHYTHM && k == 0)
        return fl_nrhythm();
    return N[e < 0 || e >= FL_NSE ? 0 : e][k & 3];
}
int fl_style_rate(int e, const uint8_t *v)
{
    return e == FL_SE_ARP || e == FL_SE_SHAPE || e == FL_SE_PATTERN ? v[1] : e == FL_SE_EUCLID ? v[3] : -1;
}
static char *num(char *d, int v)         /* 0..999 */
{
    if (v >= 100)
        *d++ = (char)('0' + v / 100 % 10);
    if (v >= 10)
        *d++ = (char)('0' + v / 10 % 10);
    *d++ = (char)('0' + v % 10);
    *d = 0;
    return d;
}
const char *fl_style_word(int e, int k, int v, char *buf)
{
    static const char *const BARS[3] = {"1 BAR", "2 BARS", "4 BARS"};
    k &= 3;
    if (e == FL_SE_NONE)
        return 0;
    if (e == FL_SE_EUCLID) {             /* HITS, STEPS, TURN as numbers; RATE */
        if (k == 3)
            return fl_rate_name(v);
        num(buf, k == 0 ? v + 1 : k == 1 ? v + 2 : v);
        return buf;
    }
    if (k == 3)
        return 0;
    if (e == FL_SE_RHYTHM) {
        if (k == 0)
            return fl_rhythm_get(v)->name;
        if (k == 2)
            return fl_feel_get(v)->name;
        if (v <= 0)
            return "TOGETHER";
        v = (v * 9 + 2) / 4;             /* (the milliseconds a string: 4 is 9, as measured) */
        buf[0] = (char)(v >= 10 ? '0' + v / 10 : ' ');
        buf[1] = (char)('0' + v % 10);
        buf[2] = ' '; buf[3] = 'M'; buf[4] = 'S'; buf[5] = 0;
        return buf[0] == ' ' ? buf + 1 : buf;
    }
    if (k == 1)
        return fl_rate_name(v);
    if (e == FL_SE_SHAPE)
        return k == 0 ? fl_shape_name(v) : BARS[v < 0 || v > 2 ? 0 : v];
    if (e == FL_SE_PATTERN && k == 0) {
        char *d = num(buf, v + 2);
        d[0] = ' '; d[1] = 'S'; d[2] = 'T'; d[3] = 'E'; d[4] = 'P'; d[5] = 'S'; d[6] = 0;
        return buf;
    }
    if (k == 0)
        return fl_order_name(v);
    buf[0] = (char)('1' + (v & 3));
    buf[1] = ' '; buf[2] = 'O'; buf[3] = 'C'; buf[4] = 'T'; buf[5] = 0;
    return buf;
}

int fl_walk_step(int prev, int n, uint32_t roll)
{
    if (n <= 1)
        return 0;
    prev = prev < 0 || prev >= n ? 0 : prev;
    switch (roll & 3u) {
    case 2: return prev;                 /* a quarter: the same */
    case 3: return (prev + n - 1) % n;   /* a quarter: the one before */
    default: return (prev + 1) % n;      /* half: the next */
    }
}

/* ---- SHAPES ---- */
static const char *const SHAPE_N[FL_NSHAPE] = {"SHOUT", "HOP", "BUILD", "ARROW", "ARROW 2", "WAIT", "BUMP", "HORROR",
                                               "PRELUDE", "PEDAL", "SEQUENCE"};
const char *fl_shape_name(int s) { return SHAPE_N[s < 0 || s >= FL_NSHAPE ? 0 : s]; }
int fl_shape_pick(int shape, int n, int32_t p, int32_t P, int *semi, int *twice)
{
    int32_t h, q, seg, rep, len;
    int up, lo_n, k, top;
    *semi = 0;
    *twice = 0;
    if (n <= 0)
        return -1;
    if (P < 2)
        P = 2;
    p %= P;
    if (p < 0)
        p += P;
    up = n - n / 2;                      /* the upper half of the notes (the higher octave of two) */
    lo_n = n / 2 > 0 ? n / 2 : 1;
    switch (shape) {
    case FL_SH_SHOUT:                    /* the first half climbs through the upper notes, the second falls through the
                                            lower ones */
        h = P / 2;
        if (p < h)
            return n - up + (int)(p % up);
        return lo_n - 1 - (int)((p - h) % lo_n);
    case FL_SH_HOP:                      /* one note (the fifth) again and again, and between, a melody an octave up */
        if (!(p & 1))
            return n > 2 ? 2 : 0;
        return n - up + (int)((p / 2) % up);
    case FL_SH_BUILD:                    /* four rising, again and again, each time from one note higher; the last
                                            quarter of the phrase twice as fast */
        top = n > 3 ? n - 3 : 1;
        *twice = p >= P - P / 4;
        k = (int)((p / 4) % top + p % 4);
        return k < n ? k : n - 1;
    case FL_SH_ARROW:                    /* up, down, up a little less, down a little less: an arrowhead */
    case FL_SH_ARROW2: {
        int idx = 0, dir = 1, lo = 0, hi = n - 1;
        if (p == P - 1) {                /* its last note: the third (it settles), or the second (it stays open) */
            if (shape == FL_SH_ARROW)
                return n > 1 ? 1 : 0;
            *semi = 2;
            return 0;
        }
        for (q = 0; q < p && n > 1; q++) {
            if (dir > 0) {
                if (idx < hi)
                    idx++;
                else {
                    dir = -1;
                    hi--;
                    lo++;
                    idx--;
                }
            } else if (idx > lo)
                idx--;
            else {
                dir = 1;
                idx++;
            }
            if (hi - lo < 1) {           /* the head reached: from the bottom again */
                idx = 0;
                dir = 1;
                lo = 0;
                hi = n - 1;
            }
        }
        return idx < 0 ? 0 : idx >= n ? n - 1 : idx;
    }
    case FL_SH_WAIT:                     /* the root all phrase long; only the last two steps move */
        if (p == P - 2)
            return n / 2 < n ? n / 2 : n - 1;
        if (p == P - 1)
            return n / 2 + 1 < n ? n / 2 + 1 : n - 1;
        return 0;
    case FL_SH_BUMP:                     /* the root, then a run; each quarter of the phrase the run comes sooner */
        len = P / 4 > 0 ? P / 4 : 1;
        seg = p / len;
        if (seg > 3)
            seg = 3;
        q = p - seg * len;
        rep = len * (3 - seg) / 4;
        if (q < rep || n < 2)
            return 0;
        return 1 + (int)((q - rep) % (n - 1));
    case FL_SH_HORROR:                   /* the fifth and the half step above it, again and again; the last two steps
                                            resolve: the third, then the root above */
        if (p == P - 2)
            return n > 1 ? 1 : 0;
        if (p == P - 1)
            return n / 2;
        *semi = (int)(p & 1);
        return n > 2 ? 2 : 0;
    case FL_SH_PRELUDE: {                /* the bass, then three upper notes rising, those three again: 1 3 5 8 10 5 8 10 */
        static const uint8_t F[8] = {0, 1, 2, 3, 4, 2, 3, 4};
        k = F[p & 7];
        return k < n ? k : n - 1;
    }
    case FL_SH_PEDAL: {                  /* the lowest note between each: P a P b P c, the others up and back down */
        int m = n - 1, c2;
        if (!(p & 1) || m < 1)
            return 0;
        if (m == 1)
            return 1;
        c2 = 2 * m - 2;
        k = (int)((p / 2) % c2);
        return 1 + (k < m ? k : c2 - k);
    }
    case FL_SH_SEQUENCE: {               /* a falling cell of four, each beat from one note lower: the Baroque sequence */
        static const uint8_t C[4] = {0, 1, 2, 1};
        int span = n > 2 ? n - 2 : 1;
        top = n - 1 - (int)((p / 4) % span);
        k = top - C[p & 3];
        return k < 0 ? 0 : k;
    }
    default:
        return (int)(p % n);
    }
}

int fl_euclid_hit(int hits, int steps, int turn, int32_t i)
{
    int32_t j;
    if (steps < 1 || hits >= steps)
        return 1;
    if (hits <= 0)
        return 0;
    j = (i + turn) % steps;
    if (j < 0)
        j += steps;
    return (int)(j * hits % steps) < hits;
}

/* ---- the rows every arpeggio style of a part shares ---- */
static const char *const ROWN[FL_NROW] = {"VALUES", "FEEL", "ECHO"};
static const char *const ROWK[FL_NROW][4] = {{"", "", "", ""}, {"GATE", "SWING", "MUTATE", "ACCENT"},
                                            {"DELAY", "LEVEL", "PITCH", "REPEATS"}};
const char *fl_row_name(int r) { return ROWN[r < 0 || r >= FL_NROW ? 0 : r]; }
const char *fl_row_knob(int r, int k) { return ROWK[r < 0 || r >= FL_NROW ? 0 : r][k & 3]; }
int fl_row_n(int r, int k)
{
    static const uint8_t N[FL_NROW][4] = {{1, 1, 1, 1}, {11, 11, 11, 11}, {7, 11, 4, 3}};
    return N[r < 0 || r >= FL_NROW ? 0 : r][k & 3];
}
void fl_row_home(int r, uint8_t *v)
{
    static const uint8_t H[FL_NROW][4] = {{0, 0, 0, 0}, {6, 0, 0, 0}, {0, 6, 0, 0}};
    int k;
    for (k = 0; k < 4; k++)
        v[k] = H[r < 0 || r >= FL_NROW ? 0 : r][k];
}
static const float ECHO_ST[7] = {0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f};
float fl_echo_steps(int v) { return ECHO_ST[v < 0 || v > 6 ? 0 : v]; }
int fl_echo_level(int v) { return v < 0 ? 4 : v > 9 ? 100 : 4 + 10 * v; }    /* (at the top as loud as the note) */
int fl_mutate_kind(uint32_t roll, int amount)
{
    static const uint8_t AT[6] = {5, 10, 15, 20, 23, 25};        /* (of the 25 in 100 that move, at MUTATE 10) */
    uint32_t t = (uint32_t)(amount < 0 ? 0 : amount > 10 ? 10 : amount) * 16384u / 10u, x;
    int i;
    roll &= 0xFFFFu;
    if (roll >= t)
        return FL_MU_KEEP;
    x = roll * 25u / t;                  /* where in the 25 it falls */
    for (i = 0; i < 6 && x >= AT[i]; i++)
        ;
    return 1 + (i < 6 ? i : 5);
}
int fl_pattern_pick(uint32_t roll, int n)
{
    int k;
    if (n <= 1)
        return 0;
    k = (int)(((roll & 0xFFFFu) * (uint32_t)(n + 1)) >> 16);    /* n + 1 shares: the lowest has two */
    return k ? k - 1 : 0;
}
const char *fl_row_word(int r, int k, int v, char *buf)
{
    static const char *const DL[7] = {"OFF", "1/2 STEP", "1 STEP", "1.5 STEP", "2 STEPS", "3 STEPS", "4 STEPS"};
    static const char *const PI[4] = {"SAME", "3RD UP", "OCT UP", "OCT DOWN"};
    static const char *const RP[3] = {"1 TIME", "2 TIMES", "3 TIMES"};
    char *d;
    k &= 3;
    if (r == FL_ROW_FEEL) {
        if (k >= 2)
            return 0;
        d = num(buf, k == 0 ? 10 + 11 * v : 50 + (v * 5 + 1) / 3);   /* GATE: of the step; SWING: where the second falls */
        d[0] = ' '; d[1] = '%'; d[2] = 0;
        return buf;
    }
    if (r == FL_ROW_ECHO) {
        if (k == 0)
            return DL[v < 0 || v > 6 ? 0 : v];
        if (k == 2)
            return PI[v & 3];
        if (k == 3)
            return RP[v < 0 || v > 2 ? 0 : v];
        d = num(buf, fl_echo_level(v));
        d[0] = ' '; d[1] = '%'; d[2] = 0;
        return buf;
    }
    return 0;
}
