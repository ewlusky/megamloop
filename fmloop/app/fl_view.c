/* FMLOOP's picture. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   HEAD    0..21    play / record, the bar's beats, the tempo, the section, the key, the progression
 *   STAGE   22..121  the four creatures, the chord that sounds, the count-in, what was just done
 *   LANES   122..185 the four loops as notes, a playhead through each where the sound is
 *   KNOBS   186..239 the chosen part's sound and what its four knobs do
 * While FX is held LANES shows the sixteen effect keys and KNOBS the four levels; while an effect key is held KNOBS
 * shows that effect: its three values and its lock. While SEQ is held KNOBS shows the three sections and the fill.
 * The setup page takes STAGE and LANES, and KNOBS shows the four levels; the DICE page (GLO again) the same with
 * the four parts' IMPROVISE, and LANES says what each part plays now; the SPACE page (GLO once more) its eight
 * settings, a picture of the echo and the room, and the row of four the knobs turn. */
#include "fl_view.h"
#include "fl_seq.h"
#include "fl_art.h"
#include "fl_ctl_gen.h"

const fl_band FL_BANDS[FL_NBAND] = {{0, 22}, {22, 100}, {122, 64}, {186, 54}};
#define W FL_VIEW_W
static const char *const PART_NAME[FL_NPART] = {"DRUMS", "BASS", "CHORDS", "LEAD"};
/* the controls as the hints name them: the FM-1's, or the VIBE FM edition's (vibe/build.sh defines FL_VIBE) */
#ifdef FL_VIBE
#define HINT_SETUP "A: ROW     B: CHANGE"
#define HINT_BACK "SETUP: DICE   RETURN: BACK"
#define HINT_FX "A: OTHER EFFECT  RETURN: AS NEW"
#define HINT_SECBTN {"F1", "F2", "F3", "F4"}
#define HINT_SECBACK "RETURN 2 S: THE OTHERS BACK"
#define HINT_SECONLY "RETURN 2 S: ONLY THIS ONE KEPT"
#define HINT_SECTIP "TAP TWO OR MORE: A CHAIN"
#define HINT_EDIT "K1 OR RETURN: DONE"
#define HINT_EDITDEL "REC: DELETE IT   REC HELD: BACK"
#define HINT_DICE "RETURN 2 S: ALL AS PLAYED"
#define HINT_SPACE "A: ROW  B: SPACE  RETURN 2 S: AS MADE"
#define HINT_STYLE "A: STYLE    RETURN: OFF"
#define HINT_ROW "B: FEEL AND ECHO KNOBS"
#define HINT_LAST "RETURN HELD: YOUR LAST SONG"
#else
#define HINT_SETUP "SELECT: ROW   PRESETS: CHANGE"
#define HINT_BACK "GLO: DICE   HOME: BACK"
#define HINT_FX "SELECT: OTHER EFFECT  HOME: AS NEW"
#define HINT_SECBTN {"SEL", "ENV", "LFO", "EDIT"}
#define HINT_SECBACK "HOME 2 S: THE OTHERS BACK"
#define HINT_SECONLY "HOME 2 S: ONLY THIS ONE KEPT"
#define HINT_SECTIP "TAP 2+: A CHAIN   SELECT: INTENSITY"
#define HINT_EDIT "KEEP OR HOME: DONE"
#define HINT_EDITDEL "REC: DELETE IT   REC HELD: BACK"
#define HINT_DICE "HOME 2 S: ALL AS PLAYED"
#define HINT_SPACE "SELECT: ROW   HOME 2 S: AS MADE"     /* (PRESETS: in the header; with it, 275 px) */
#define HINT_STYLE "SELECT: STYLE    HOME: OFF"
#define HINT_ROW "PRESETS: FEEL AND ECHO KNOBS"
#define HINT_LAST "HOME HELD: YOUR LAST SONG"
#endif
/* (FM-1 2.1) a part INTENSITY has taken out (fl_seq_inten_out): it waits with its eyes shut, its name and lane dim. The
 * VIBE FM edition's pads say QUIET instead, its picture as it was */
#ifdef FL_VIBE
#define QUIET(p) 0
#else
#define QUIET(p) fl_seq_inten_out(p)
#endif

/* ---------------------------------------------------------------- drawing --- */
static uint16_t *B;
static int BH;

static void fill(int x, int y, int w, int h, uint16_t c)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > BH) h = BH - y;
    for (j = 0; j < h; j++) {
        uint16_t *p = B + (y + j) * W + x;
        for (i = 0; i < w; i++)
            p[i] = c;
    }
}
static int text_w(const char *s, int sc)
{
    int n = 0;
    while (s[n])
        n++;
    return n ? n * 6 * sc - sc : 0;
}
static void glyph(int x, int y, int ch, uint16_t c, int sc)
{
    const uint8_t *g = FL_FONT[ch < 0 || ch > 126 ? '?' : ch];
    int r, k;
    for (r = 0; r < 7; r++)
        for (k = 0; k < 5; k++)
            if (g[r] >> (4 - k) & 1)
                fill(x + k * sc, y + r * sc, sc, sc, c);
}
static int text(int x, int y, const char *s, uint16_t c, int sc)
{
    for (; *s; s++, x += 6 * sc)
        glyph(x, y, (unsigned char)*s, c, sc);
    return x;
}
static void text_mid(int cx, int y, const char *s, uint16_t c, int sc) { text(cx - text_w(s, sc) / 2, y, s, c, sc); }
static void text_right(int xr, int y, const char *s, uint16_t c, int sc) { text(xr - text_w(s, sc), y, s, c, sc); }
/* a box with its corners cut */
static void pill(int x, int y, int w, int h, uint16_t c)
{
    fill(x + 2, y, w - 4, h, c);
    fill(x + 1, y + 1, w - 2, h - 2, c);
    fill(x, y + 2, w, h - 4, c);
}
enum { MOOD_SING = 1, MOOD_SHUT = 2, MOOD_EGG = 4, MOOD_GREY = 8, MOOD_GHOST = 16, MOOD_FIERCE = 32 };
/* two colours mixed, t of 16 parts the second (the screen's byte order kept) */
static uint16_t mix565(uint16_t a, uint16_t b, int t)
{
    uint32_t r, g, bl;
#ifdef FL_LCD_SWAP
    a = (uint16_t)(a << 8 | a >> 8);
    b = (uint16_t)(b << 8 | b >> 8);
#endif
    r = ((uint32_t)(a >> 11) * (uint32_t)(16 - t) + (uint32_t)(b >> 11) * (uint32_t)t) >> 4;
    g = ((uint32_t)(a >> 5 & 63) * (uint32_t)(16 - t) + (uint32_t)(b >> 5 & 63) * (uint32_t)t) >> 4;
    bl = ((uint32_t)(a & 31) * (uint32_t)(16 - t) + (uint32_t)(b & 31) * (uint32_t)t) >> 4;
    a = (uint16_t)(r << 11 | g << 5 | bl);
#ifdef FL_LCD_SWAP
    a = (uint16_t)(a << 8 | a >> 8);
#endif
    return a;
}
static int tint;                         /* the body's colour, -16 (its shade) .. 16 (its light): a knob's doing */
/* each sound its own creature: a colour, a thing on its head, a thing on its face (each part's first sound: as drawn).
 * Where its eyes and mouth are, and the middle of its head, are found in its drawing */
enum { FACE_NONE, FACE_BLUSH, FACE_SHADES, FACE_TASH, FL_NFACE };
#define NPAL 8
typedef struct { int8_t ex0, ex1, ey0, ey1, mx0, mx1, my0, top; } fl_geo;
static uint16_t pal[FL_NPART][NPAL][5];
static fl_geo geo[FL_NPART][3];
static const fl_geo *sg;                 /* the creature being drawn: its eyes and mouth, for the face */
static int sface, stop;                  /* its face; the first of its rows drawn (what it wears on its head instead) */
/* the rows on top of a creature that a thing on its head takes the place of: the lead's tuft, the big chords' crowns */
static const uint8_t DROP[FL_NPART][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 3}, {2, 3, 3}};
/* a sprite at sc2 half pixels a pixel (4: twice its size, 5: two and a half times), in the colours pc */
static void sprite(int x, int y, const uint8_t *s, int sc2, const uint16_t *pc, int mood)
{
    int w = s[0], h = s[1], i, j;
    const uint8_t *p = s + 2 + stop * w;
    uint16_t body = tint > 0 ? mix565(pc[0], pc[2], tint) : tint < 0 ? mix565(pc[0], pc[1], -tint) : pc[0];
    int face = (mood & (MOOD_GHOST | MOOD_EGG)) || !sg ? FACE_NONE : sface;
    for (j = stop; j < h; j++)
        for (i = 0; i < w; i++) {
            uint16_t c;
            int x0, y0, t = *p++;
            switch (t) {
            case FL_PX_NONE: continue;
            case FL_PX_INK: c = FL_COL_INK; break;
            case FL_PX_BODY: c = body; break;
            case FL_PX_SHADE: c = (mood & MOOD_EGG) ? FL_COL_SHELL2 : pc[1]; break;
            case FL_PX_LIGHT: c = (mood & MOOD_EGG) ? FL_COL_SHELL : pc[2]; break;
            case FL_PX_EYE: c = (mood & MOOD_SHUT) ? pc[0] : FL_COL_WHITE; break;
            case FL_PX_PUPIL: c = (mood & MOOD_FIERCE) ? FL_COL_RED : FL_COL_INK; break;
            case FL_PX_MOUTH: c = (mood & MOOD_SING) ? FL_COL_MOUTH : pc[0]; break;
            case FL_PX_LIP: c = (mood & MOOD_SING) ? FL_COL_MOUTH : FL_COL_INK; break;
            case FL_PX_WHITE: c = FL_COL_WHITE; break;
            case FL_PX_ACC1: c = pc[3]; break;
            case FL_PX_ACC2: c = pc[4]; break;
            case FL_PX_TEETH: c = (mood & MOOD_SING) ? FL_COL_WHITE : pc[0]; break;
            case FL_PX_GOLD: c = FL_COL_HATGOLD; break;
            case FL_PX_RED: c = FL_COL_HATRED; break;
            case FL_PX_FELT: c = FL_COL_FELT; break;
            case FL_PX_LEAF: c = FL_COL_LEAF; break;
            case FL_PX_PINK: c = FL_COL_PINK; break;
            default: c = (mood & MOOD_SING) ? pc[3] : pc[0]; break;      /* FL_PX_BEAK */
            }
            switch (face) {              /* its face: rosy cheeks, dark glasses, a moustache */
            case FACE_BLUSH:
                if (t == FL_PX_BODY && j == sg->ey1 + 1 && (i == sg->ex0 - 1 || i == sg->ex0 - 2 || i == sg->ex1 + 1 || i == sg->ex1 + 2))
                    c = FL_COL_PINK;
                break;
            case FACE_SHADES:
                if (j >= sg->ey0 && j <= sg->ey1 && i >= sg->ex0 - 1 && i <= sg->ex1 + 1 &&
                    (t == FL_PX_BODY || t == FL_PX_EYE || t == FL_PX_PUPIL || t == FL_PX_SHADE || t == FL_PX_LIGHT))
                    c = i == sg->ex0 && j == sg->ey0 ? FL_COL_WHITE : FL_COL_INK;
                break;
            case FACE_TASH:
                if (t == FL_PX_BODY && ((j == sg->my0 - 1 && i >= sg->mx0 - 1 && i <= sg->mx1 + 1) ||
                                        (j == sg->my0 && (i == sg->mx0 - 2 || i == sg->mx1 + 2))))
                    c = FL_COL_INK;
                break;
            default: break;
            }
            if (mood & MOOD_GHOST) {     /* its echo: a see-through shadow of it */
                if ((i + j) & 1)
                    continue;
                c = pc[1];
            } else if ((mood & MOOD_GREY) && c != FL_COL_INK)
                c = ((i + j) & 1) ? c : pc[1];           /* asleep: dimmed by a checker of its shade */
            x0 = i * sc2 / 2;
            y0 = j * sc2 / 2;
            fill(x + x0, y + y0, (i + 1) * sc2 / 2 - x0, (j + 1) * sc2 / 2 - y0, c);
        }
}

/* ------------------------------------------------------- what moves, kept --- */
#define NSPARK 28
typedef struct {
    int16_t x, y, vx, vy;               /* 12.4 fixed point, in the stage */
    uint8_t life, ch;
    uint16_t col;
} fl_spark;
static fl_spark sp[NSPARK];
static uint32_t now, frame, seed = 7;
static uint8_t was_stage[FL_NPART], hatch[FL_NPART], was_mute[FL_NPART];
static uint16_t was_notes[FL_NPART];
static float lvl[FL_NPART];
static uint8_t pop;                     /* frames since the chord changed: its name jumps */
static char was_chord[12];
static uint8_t was_msg;
static uint32_t was_msg_ms;
static uint8_t beat_glow, beats;
#ifdef FL_VIBE
static uint8_t nb_known;                /* NEW BAND: a new band has been asked for since the start */
#endif
static uint8_t was_imp[FL_NPART];       /* the variation each part played at the last look (fl_seq_imp_now) */
static int cpu_pct, xruns;
/* how each creature looks this frame, worked out once so that the drawing and "has it changed" agree */
typedef struct { uint8_t st, jump, mood; int8_t dx; int8_t tint; uint8_t ghost, trail, tier; } fl_look;
static fl_look look[FL_NPART];
static uint32_t shown[FL_NBAND];
/* the creatures' lives: each earns points by sounding (a second a point; twice that under an effect) and by growing,
 * glitters at XP_GLITTER and wears its hat from XP_HAT on; an egg again starts from nothing */
#ifndef XP_HAT
#define XP_GLITTER 40.0f
#define XP_HAT 100.0f
#endif
static float xp[FL_NPART];
static uint32_t was_ms;

static uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
static void spark(int x, int y, int vx, int vy, int life, int ch, uint16_t col)
{
    int i, best = 0;
    for (i = 0; i < NSPARK; i++) {
        if (!sp[i].life) {
            best = i;
            break;
        }
        if (sp[i].life < sp[best].life)
            best = i;
    }
    sp[best].x = (int16_t)(x << 4);
    sp[best].y = (int16_t)(y << 4);
    sp[best].vx = (int16_t)vx;
    sp[best].vy = (int16_t)vy;
    sp[best].life = (uint8_t)life;
    sp[best].ch = (uint8_t)ch;
    sp[best].col = col;
}
static void burst(int p, int n, int ch, uint16_t col)
{
    int i, cx = 30 + 60 * p;
    for (i = 0; i < n; i++)
        spark(cx + (int)(rnd() % 21) - 10, 60 + (int)(rnd() % 14), (int)(rnd() % 49) - 24, -(int)(rnd() % 40) - 14,
              22 + (int)(rnd() % 14), ch, col);
}
/* which creature a sound is: its colour, what it wears on its head, its face. No two of a part's first 48 alike */
typedef struct { uint8_t pal, orn, face; } fl_kind;
static fl_kind kind_of(int p)
{
    fl_kind k;
    int i = fl_eng_patch_now(p), o = i ? p : 0;      /* (the parts' first sounds as drawn; the rest differ part to part) */
    k.pal = (uint8_t)((i + 3 * o) % NPAL);
    k.orn = (uint8_t)((i * 3 + i / 8 + 2 * o) % FL_NORN);
    k.face = (uint8_t)((i / 2 + i / 16 + o) % FL_NFACE);
    return k;
}
static void kinds_init(void)
{
    static const uint16_t HUE[NPAL] = {0, FL_C(0xFB76u), FL_C(0x6EADu), FL_C(0x4D3Fu), FL_C(0xFACBu), FL_C(0xB47Fu),
                                       FL_C(0x2E36u), FL_C(0xFE87u)};     /* pink, green, sky, red, lilac, sea, sun */
    int p, k, st;
    for (p = 0; p < FL_NPART; p++) {
        for (k = 0; k < NPAL; k++) {
            uint16_t *c = pal[p][k];
            for (st = 0; st < 5; st++)
                c[st] = FL_PARTCOL[p][st];
            if (k) {
                c[0] = mix565(FL_PARTCOL[p][0], HUE[k], 10);
                c[1] = mix565(c[0], FL_COL_INK, 5);
                c[2] = mix565(c[0], FL_COL_WHITE, 9);
            }
        }
        for (st = 0; st < 3; st++) {     /* where its eyes and mouth are, and where its head's middle begins */
            const uint8_t *s = FL_CREATURE[p][st];
            int w = s[0], h = s[1], i, j;
            fl_geo *g = &geo[p][st];
            g->ex0 = g->mx0 = 99;
            g->ex1 = g->ey1 = g->mx1 = -1;
            g->ey0 = g->my0 = 99;
            g->top = -1;
            for (j = 0; j < h; j++)
                for (i = 0; i < w; i++) {
                    int t = s[2 + j * w + i];
                    if (t == FL_PX_EYE || t == FL_PX_PUPIL) {
                        if (i < g->ex0) g->ex0 = (int8_t)i;
                        if (i > g->ex1) g->ex1 = (int8_t)i;
                        if (j < g->ey0) g->ey0 = (int8_t)j;
                        if (j > g->ey1) g->ey1 = (int8_t)j;
                    } else if (t == FL_PX_MOUTH || t == FL_PX_LIP || t == FL_PX_TEETH || t == FL_PX_BEAK) {
                        if (i < g->mx0) g->mx0 = (int8_t)i;
                        if (i > g->mx1) g->mx1 = (int8_t)i;
                        if (j < g->my0) g->my0 = (int8_t)j;
                    }
                    if (g->top < 0 && j >= DROP[p][st] && t != FL_PX_NONE && (i == w / 2 || i == (w - 1) / 2))
                        g->top = (int8_t)j;
                }
            if (g->top < 0)
                g->top = 0;
        }
    }
}
/* the part plays by itself: its creature is out of the egg whether or not it has a loop */
static int plays(int p) { return p == FL_CHORDS ? fl_prog_get(FL.prog)->n != 0 : FL.tr[p].style != 0; }
static uint32_t was_fxm;
static uint32_t fx_since[FL_NFXT];       /* when each effect came on */
static uint32_t party_ms;                /* when the hat party began (see below) */
static uint8_t party_armed = 1;
static void party_check(uint32_t ms);
void fl_view_stats(int c, int x)
{
    cpu_pct = c;
    xruns = x;
}
void fl_view_init(void)
{
    int i;
    for (i = 0; i < NSPARK; i++)
        sp[i].life = 0;
    for (i = 0; i < FL_NPART; i++) {
        was_stage[i] = 0;
        hatch[i] = 0;
        was_mute[i] = 0;
        was_notes[i] = 0;
        lvl[i] = 0.0f;
        look[i].st = 0;
        look[i].jump = 0;
        look[i].mood = MOOD_EGG;
        look[i].dx = 0;
        look[i].tint = 0;
        look[i].ghost = look[i].trail = look[i].tier = 0;
        xp[i] = 0.0f;
    }
    was_ms = 0;
    was_fxm = 0;
    party_ms = 0;
    party_armed = 1;
    kinds_init();
    for (i = 0; i < FL_NBAND; i++)
        shown[i] = 0xFFFFFFFFu;
    was_chord[0] = 0;
    was_msg = 0;
    was_msg_ms = 0;
    pop = 99;
    frame = 0;
    beat_glow = beats = 0;
    for (i = 0; i < FL_NPART; i++)
        was_imp[i] = 0;
}
void fl_view_tick(uint32_t ms)
{
    int p, i;
    uint32_t dt = ms - was_ms, fxm = fl_eng_fx_mask();
    if (dt > 250u)
        dt = was_ms ? 250u : 0u;
    was_ms = ms;
    now = ms;
    frame++;
    for (i = 0; i < FL_NFXT; i++)
        if ((fxm & ~was_fxm) >> i & 1u)
            fx_since[i] = ms;
    was_fxm = fxm;
    for (p = 0; p < FL_NPART; p++) {
        int st = fl_seq_stage(p), n = fl_seq_notes(p), mute = FL.tr[p].mute, quiet = QUIET(p), jump, mood = 0, dx = 0, k, tier;
        int sway = 0, hop = 16, tn = 0, gh = 0, tr = 0, fierce = 0, seen_col = 0, impv;
        float pk = fl_eng_peak(p);
        if (!st && plays(p))
            st = 1;
        lvl[p] = pk > lvl[p] ? pk : lvl[p] * 0.82f;
        if (st != was_stage[p]) {
            if (!was_stage[p] && st) {           /* it hatches */
                hatch[p] = 22;
                burst(p, 10, FL_ICON_SPARK, FL_COL_GOLD);
            } else if (st > was_stage[p]) {      /* it grows */
                burst(p, 8, FL_ICON_STAR, FL_PARTCOL[p][3]);
                xp[p] += 12.0f;
            } else                               /* it shrinks, or is an egg again */
                burst(p, 8, FL_ICON_BIT, FL_COL_DIM);
            was_stage[p] = (uint8_t)st;
        }
        /* what it has earned */
        if (!st)
            xp[p] = 0.0f;
        else if (!mute && lvl[p] > 0.04f)
            xp[p] += (float)dt * ((FL.fx_held | FL.fx_latch) ? 0.002f : 0.001f);
        tier = xp[p] >= XP_HAT ? 2 : xp[p] >= XP_GLITTER ? 1 : 0;
        if (tier > look[p].tier && st) {         /* a new honour: a shower of gold (and, for the hat, of hearts) */
            burst(p, 12, tier == 2 ? FL_ICON_HEART : FL_ICON_STAR, FL_COL_GOLD);
        }
        look[p].tier = (uint8_t)tier;
        if (tier && st && !mute && lvl[p] > 0.04f && frame % 29u == (uint32_t)p * 7u)
            spark(30 + 60 * p + (int)(rnd() % 41) - 20, 40 + (int)(rnd() % 30), 0, -6, 14, FL_ICON_STAR, FL_COL_GOLD);
        /* its four knobs show on it: each knob's job has a place (the sound's own four, whichever they are) */
        for (k = 0; k < 4; k++) {
            int v = (int)(fl_eng_knob_now(p, k) * 16.0f + 0.5f);   /* 0..16 */
            switch (fl_eng_knob_look(p, k)) {
            case FL_LOOK_COLOUR:                 /* the first colour knob: dark to light */
                if (!seen_col++)
                    tn = (v - 8) * 3 / 2;
                break;
            case FL_LOOK_SWAY: sway = v; break;  /* a wobble: it sways as it sings */
            case FL_LOOK_GHOST: gh = v; break;   /* echo and room: a shadow behind it */
            case FL_LOOK_GRIT: fierce = v > 7; break;   /* drive and crush: red eyes */
            case FL_LOOK_HOP: hop = 8 + v; break;      /* how long a note is: how high it jumps */
            default: tr = v; break;              /* a slide or an arpeggio: speed lines behind it */
            }
        }
        if (fxm >> FL_FX_DRIVE & 1u)             /* DRIVE: every eye red */
            fierce = 1;
        if ((fxm >> FL_FX_HARMONY & 1u) && st && frame % 7u == (uint32_t)p * 2u)   /* HARMONY: notes from all four */
            spark(30 + 60 * p + (int)(rnd() % 13) - 6, 52, (int)(rnd() % 17) - 8, -20, 24, FL_ICON_NOTE, FL_PARTCOL[p][2]);
        if (n > was_notes[p] && FL.tr[p].rec)    /* a note went into the loop: one rises from the creature */
            spark(30 + 60 * p + (int)(rnd() % 13) - 6, 56, (int)(rnd() % 17) - 8, -22, 26, FL_ICON_NOTE, FL_PARTCOL[p][0]);
        was_notes[p] = (uint16_t)n;
        if (mute && st && frame % 40 == (uint32_t)p * 9)
            spark(30 + 60 * p + 8, 58, 4, -9, 44, FL_ICON_ZED, FL_COL_DIM);
        was_mute[p] = (uint8_t)mute;
        if (hatch[p])
            hatch[p]--;
        {                                /* improvising: a new variation throws dice; while it plays, now and then one */
            int v = fl_seq_imp_now(p);
            if (v && v != was_imp[p] && st)
                burst(p, 5, FL_ICON_DICE, FL_PARTCOL[p][2]);
            else if (v && st && !mute && lvl[p] > 0.05f && frame % 23u == (uint32_t)p * 5u)
                spark(30 + 60 * p + (int)(rnd() % 13) - 6, 50, (int)(rnd() % 17) - 8, -16, 22, FL_ICON_DICE, FL_PARTCOL[p][2]);
            was_imp[p] = (uint8_t)v;
            impv = v;
        }
        if (p == FL_DRUMS && FL.fill && frame % 3 == 0)  /* a fill: bits fly off the drummer */
            spark(30 + (int)(rnd() % 25) - 12, 54, (int)(rnd() % 41) - 20, -(int)(rnd() % 30) - 16, 16, FL_ICON_BIT, FL_COL_GOLD);
        jump = mute ? 0 : (int)(lvl[p] * 34.0f) * hop / 16;
        if (jump > 9)
            jump = 9;
        if (!st || hatch[p] > 12) {              /* an egg: it stirs when its part sounds, it shakes before it hatches */
            mood = MOOD_EGG;
            jump = 0;
            dx = hatch[p] > 12 ? ((frame & 1) ? 2 : -2) : lvl[p] > 0.05f ? ((frame >> 2 & 1) ? 1 : -1) : 0;
        } else {
            if (lvl[p] > 0.06f && !mute)
                mood |= MOOD_SING;
            if (mute || (quiet && lvl[p] <= 0.06f) || (ms + (uint32_t)p * 730u) % 3100u < 130u)
                mood |= MOOD_SHUT;       /* (INTENSITY's quiet: eyes shut until the hands play it) */
            if (mute)
                mood |= MOOD_GREY;
            if (fierce)
                mood |= MOOD_FIERCE;
            if (hatch[p])
                jump = hatch[p] > 6 ? 12 - hatch[p] : hatch[p];      /* it jumps out */
            if (impv && sway <= 2 && !mute && lvl[p] > 0.04f)  /* improvising: a step to each side on the beat */
                dx = (beats & 1) ? 3 : -3;
            if (sway > 2 && !mute && lvl[p] > 0.04f) {       /* a to and fro, wider as the knob turns */
                int ph = (int)(frame % 16u);
                ph = ph < 8 ? ph - 4 : 12 - ph;  /* -4 .. 4 .. -4 */
                dx = ph * sway / 16;
            }
            if (fierce && !mute && lvl[p] > 0.1f && frame % 9u == (uint32_t)p)
                spark(30 + 60 * p + (int)(rnd() % 21) - 10, 62, (int)(rnd() % 31) - 15, -18, 12, FL_ICON_BIT, FL_COL_RED);
        }
        if (fxm >> FL_FX_FREEZE & 1u)            /* FREEZE: they stand as they were */
            continue;
        look[p].st = (uint8_t)st;
        look[p].jump = (uint8_t)jump;
        look[p].mood = (uint8_t)mood;
        look[p].dx = (int8_t)dx;
        look[p].tint = (int8_t)(mood & MOOD_EGG ? 0 : tn);
        look[p].ghost = (uint8_t)(mood & MOOD_EGG ? 0 : gh);
        look[p].trail = (uint8_t)(mood & MOOD_EGG || mute || lvl[p] < 0.04f ? 0 : tr);
    }
    party_check(ms);
    if (FL.msg != was_msg || FL.msg_ms != was_msg_ms) {
        was_msg = FL.msg;
        was_msg_ms = FL.msg_ms;
        if (FL.msg == FL_MSG_KEPT)
            burst(FL.msg_part, 12, FL_ICON_NOTE, FL_COL_GOLD);
        else if (FL.msg == FL_MSG_LOOP)
            burst(FL.msg_part, 6, FL_ICON_HEART, FL_COL_RED);
        else if (FL.msg == FL_MSG_SEC)           /* another section: stars from all four */
            for (p = 0; p < FL_NPART; p++)
                burst(p, 5, FL_ICON_STAR, FL_PARTCOL[p][3]);
#ifdef FL_VIBE
        else if (FL.msg == FL_MSG_NEWBAND)       /* (its button need not call any more) */
            nb_known = 1;
#endif
    }
    for (i = 0; i < 12 && FL.chord.name[i] == was_chord[i]; i++)
        if (!was_chord[i])
            break;
    if (i < 12 && FL.chord.name[i] != was_chord[i]) {
        for (i = 0; i < 12; i++)
            was_chord[i] = FL.chord.name[i];
        pop = 0;
    } else if (pop < 99)
        pop++;
    if (FL.beat_flash) {
        beat_glow = FL.beat_flash == 2 ? 8 : 5;
        beats++;
        FL.beat_flash = 0;
    } else if (beat_glow)
        beat_glow--;
    for (i = 0; i < NSPARK; i++)
        if (sp[i].life) {
            sp[i].x = (int16_t)(sp[i].x + sp[i].vx);
            sp[i].y = (int16_t)(sp[i].y + sp[i].vy);
            if (sp[i].ch != FL_ICON_NOTE && sp[i].ch != FL_ICON_ZED)
                sp[i].vy = (int16_t)(sp[i].vy + 3);      /* what bursts falls again; notes and sleep rise */
            sp[i].life--;
        }
}

/* ------------------------------------------------------------------ bands --- */
static char *put(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}
static char *putn(char *d, int v)
{
    char t[8];
    int n = 0;
    if (v < 0) {
        *d++ = '-';
        v = -v;
    }
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *d++ = t[--n];
    *d = 0;
    return d;
}
static int msg_live(void)                /* (the band's word, once, stays long enough to read what to do) */
{
#ifdef FL_VIBE
    return FL.msg && now - FL.msg_ms < (FL.msg == FL_MSG_BAND || FL.msg == FL_MSG_NEWBAND ? 3000u : 1100u);
#else
    return FL.msg && now - FL.msg_ms < (FL.msg == FL_MSG_BAND ? 4000u : FL.msg == FL_MSG_NEWBAND ? 3000u : 1100u);
#endif
}

static void draw_head(void)
{
    char buf[24], *d;
    int i, beat = fl_seq_pulse(), cnt = fl_seq_countin();
    const fl_prog *pr = fl_prog_get(FL.prog);
    const fl_meter *mt = fl_meter_get(FL.meter);
    fill(0, 0, W, BH, FL_COL_BG2);
    fill(0, BH - 1, W, 1, FL_COL_LINE);
    if (FL.rec && FL.run != 1)
        glyph(4, 4, FL_ICON_DOT, (now >> 8 & 1) || !FL.closing ? FL_COL_RED : FL_COL_LINE, 2);
    else if (FL.run == 1) {              /* (two bars of 5/4 are counted from ten: small, to fit) */
        putn(buf, cnt);
        if (cnt > 9)
            text(4, 8, buf, FL_COL_RED, 1);
        else
            text(5, 4, buf, FL_COL_RED, 2);
    } else if (FL.run)
        glyph(5, 4, FL_ICON_PLAY, FL_COL_GREEN, 2);
    else
        glyph(4, 4, FL_ICON_STOP, FL_COL_DIM, 2);
    for (i = 0; i < mt->npulse; i++) {   /* a box for each counted beat, as wide as the beat is long: 7/8 is one long, two short */
        int x0 = 22 + mt->pulse[i] * 36 / mt->steps, x1 = 22 + (i + 1 < mt->npulse ? mt->pulse[i + 1] : mt->steps) * 36 / mt->steps;
        fill(x0, 7, x1 - x0 - 2, 7, i == beat ? (i == 0 ? FL_COL_GOLD : FL_COL_TEXT) : FL_COL_LINE);
    }
    putn(buf, FL.tempo);
    i = text(64, 4, buf, FL_COL_TEXT, 2);
    text(i + 1, 11, "BPM", FL.click ? FL_COL_DIM : FL_COL_LINE, 1);
    {                                    /* the section: its letter, on white when it has loops of its own; else
                                            whose loops it plays. A change that waits for the bar line blinks */
        int src = fl_seq_sec_src(), own = src == FL.sec;
        pill(123, 3, 15, 16, own ? FL_COL_TEXT : FL_COL_LINE);
        buf[0] = (char)('A' + FL.sec);
        buf[1] = 0;
        text(126, 4, buf, own ? FL_COL_INK : FL_COL_TEXT, 2);
        if (FL.chain_n) {                /* a chain: where it is, and the two places after */
            for (i = 0; i < 3; i++) {
                buf[0] = (char)('A' + FL.chain[(FL.chain_at + i) % FL.chain_n]);
                buf[1] = 0;
                text(141 + i * 6, 3, buf, i ? FL_COL_DIM : FL_COL_GOLD, 1);
            }
            d = putn(buf, FL.chain_at + 1);
            d = put(d, "/");
            putn(d, FL.chain_n);
            text(141, 12, buf, FL_COL_LINE, 1);
        } else if (FL.sec_next) {
            uint16_t c = (now >> 7 & 1) ? FL_COL_GOLD : FL_COL_DIM;
            glyph(140, 8, FL_ICON_PLAY, c, 1);
            buf[0] = (char)('A' + FL.sec_next - 1);
            text(147, 8, buf, c, 1);
        } else if (!own) {
            buf[0] = '=';
            buf[1] = (char)('A' + src);
            buf[2] = 0;
            text(140, 8, buf, FL_COL_DIM, 1);
        }
    }
    put(put(put(buf, fl_key_name(FL.key)), " "), fl_scale_name(FL.scale));
    text_right(W - 4, 2, buf, FL_COL_DIM, 1);
    text_right(W - 4, 12, pr->name, pr->n ? FL_COL_GOLD : FL_COL_LINE, 1);
}

/* SPACE: the space PRESETS chose, and its eight settings, the four the knobs turn now marked */
static void draw_space_rows(void)
{
    char buf[24], *d;
    int k;
    fill(0, 0, W, BH, FL_COL_BG);
    text(8, 3, "SPACE", FL_COL_GOLD, 1);
    if (msg_live() && FL.msg == FL_MSG_SPACENEW)
        text_right(W - 8, 3, fl_seq_msg_text(buf), FL_COL_GOLD, 1);
    else {
        d = put(buf, "PRESETS: ");
        put(d, fl_seq_space_pre(FL.space_pre));
        text_right(W - 8, 3, buf, FL.space_pre < FL_NSPPRE ? FL_COL_TEXT : FL_COL_DIM, 1);
    }
    pill(4, 13 + (FL.space_row & 1) * 36, W - 8, 34, FL_COL_GROUND);
    for (k = (FL.space_row & 2) * 4; k < (FL.space_row & 2) * 4 + 8; k++) {   /* (the two rows the chosen one is with) */
        int y = 15 + (k / 4 & 1) * 36 + (k % 4) * 8, on = k / 4 == FL.space_row;
        if (on) {
            char kb[3] = {'K', (char)('1' + k % 4), 0};
            text(10, y, kb, FL_COL_DIM, 1);
        }
        text(28, y, fl_seq_set_name(FL_NSET + FL_NDICE + k), on ? FL_COL_TEXT : FL_COL_DIM, 1);
        text_right(W - 10, y, fl_seq_set_value(FL_NSET + FL_NDICE + k, buf),
                   on ? (k == FL.space_k ? FL_COL_GOLD : FL_COL_TEXT) : FL_COL_LINE, 1);
    }
    text_mid(120, 88, HINT_SPACE, FL_COL_LINE, 1);
}
static void draw_setup_rows(void)
{
    /* the DICE page in a few words, under its three rows */
    static const char *const DICE_SAYS[6] = {
        "THE FOUR KNOBS: HOW FAR EACH PART", "IMPROVISES ON ITS OWN LOOP, ITS OWN",
        "NOTES IN ITS OWN ORDER. 0: AS PLAYED.", "ROLL: OTHER DICE. HOLD: HOW LONG A",
        "VARIATION STAYS. RETURN: HOW OFTEN", "THE LOOP COMES BACK AS IT WAS PLAYED."};
    char buf[16];
    int r, dice = FL.setup == 2, nrow = dice ? FL_NDICE : FL_NSET, base = dice ? FL_NSET : 0;
    int row = dice ? FL.dice_row : FL.setup_row;
    if (FL.setup == 3) {
        draw_space_rows();
        return;
    }
    fill(0, 0, W, BH, FL_COL_BG);
    text(8, 3, dice ? "DICE" : "SETUP", FL_COL_GOLD, 1);
    if (msg_live() && FL.msg == FL_MSG_NOMETER && !dice)     /* (the words the player says on these pages: why */
        text_right(W - 8, 3, fl_seq_msg_text(buf), FL_COL_RED, 1);      /*  the meter stays, all as played) */
    else if (msg_live() && FL.msg == FL_MSG_ASPLAYED && dice)
        text_right(W - 8, 3, fl_seq_msg_text(buf), FL_COL_GOLD, 1);
    else
        text_right(W - 8, 3, HINT_SETUP, FL_COL_DIM, 1);
#ifndef FL_VIBE
    {                                    /* (FM-1 2.3: twelve rows; eleven fit, and the list moves with the row) */
        int top = row > 10 ? row - 10 : 0;
        for (r = top; r < nrow && r < top + 11; r++) {
            int y = 13 + (r - top) * 8, on = r == row;
            if (on)
                pill(4, y - 1, W - 8, 9, FL_COL_GROUND);
            text(10, y, fl_seq_set_name(base + r), on ? FL_COL_TEXT : FL_COL_DIM, 1);
            text_right(W - 10, y, fl_seq_set_value(base + r, buf), on ? FL_COL_GOLD : FL_COL_TEXT, 1);
        }
    }
#else
    for (r = 0; r < nrow; r++) {
        int y = 13 + r * 8, on = r == row;
        if (on)
            pill(4, y - 1, W - 8, 9, FL_COL_GROUND);
        text(10, y, fl_seq_set_name(base + r), on ? FL_COL_TEXT : FL_COL_DIM, 1);
        text_right(W - 10, y, fl_seq_set_value(base + r, buf), on ? FL_COL_GOLD : FL_COL_TEXT, 1);
    }
#endif
    if (dice)
        for (r = 0; r < 6; r++)
            text(10, 44 + r * 9, DICE_SAYS[r], FL_COL_DIM, 1);
}

/* the scene behind the creatures: each section its own. A: NIGHT, B: DUSK, C: SEA */
static int scene(void) { return FL.sec % FL_NSCENE; }
static void draw_scene(void)
{
    static const uint8_t STAR[14][2] = {{12, 8}, {40, 30}, {66, 12}, {95, 40}, {110, 6}, {133, 26}, {160, 10}, {185, 36},
                                        {206, 14}, {228, 28}, {22, 50}, {78, 58}, {146, 52}, {214, 56}};
    static const uint8_t HILL[8][2] = {{0, 10}, {34, 24}, {70, 9}, {104, 19}, {140, 7}, {178, 22}, {214, 11}, {240, 16}};
    static const uint8_t WEED[5] = {12, 56, 100, 166, 224};
    const uint16_t *c = FL_SCENE[scene()];
    int i, sc = scene();
    for (i = 0; i < 6; i++)              /* the sky, in six bands */
        fill(0, i * 14, W, 14, c[i]);
    for (i = 0; i < 14; i++) {           /* the stars: some light on each beat (under the sea: none) */
        int lit = beat_glow && (i + beats) % 3 == 0, big = lit && beat_glow > 3;
        if (sc == 2 || (sc == 1 && STAR[i][1] > 40))
            continue;
        fill(STAR[i][0], STAR[i][1], 1 + big, 1 + big, lit ? FL_COL_TEXT : c[7]);
    }
    if (sc == 1) {                       /* DUSK: the sun going down behind the hills, a little lower each bar */
        int r = 22, y, cxs = 120, set = (int)(beats / 4u % 8u);
        for (y = -r; y <= 0; y++) {
            int hw = 0;
            while ((hw + 1) * (hw + 1) + y * y <= r * r)
                hw++;
            fill(cxs - hw, 84 + set + y, 2 * hw + 1, 1, y > -6 ? mix565(c[8], c[5], 6) : c[8]);
        }
        for (i = 0; i + 1 < 8; i++) {    /* the hills, as a line from peak to peak, two pixels a column */
            int x;
            for (x = HILL[i][0]; x < HILL[i + 1][0]; x += 2) {
                int h = HILL[i][1] + (HILL[i + 1][1] - HILL[i][1]) * (x - HILL[i][0]) / (HILL[i + 1][0] - HILL[i][0]);
                fill(x, 84 - h, 2, h, c[9]);
            }
        }
    } else if (sc == 2) {                /* SEA: weed that sways with the beat, bubbles that rise a step a beat */
        for (i = 0; i < 5; i++) {
            int j, x = WEED[i];
            for (j = 0; j < 6; j++)
                fill(x + (((j + (int)beats + i) & 2) ? 1 : -1) * (j > 1), 80 - j * 5, 3, 5, c[9]);
        }
        for (i = 0; i < 8; i++) {
            int x = 18 + i * 29 + (i & 1) * 7, y = 82 - (int)(((uint32_t)i * 23u + beats * 5u) % 78u), r = 1 + (i % 3);
            fill(x - r, y, 2 * r + 1, 1, c[8]);
            fill(x - r, y + 2 * r, 2 * r + 1, 1, c[8]);
            fill(x - r - 1, y + 1, 1, 2 * r - 1, c[8]);
            fill(x + r + 1, y + 1, 1, 2 * r - 1, c[8]);
        }
    }
}

/* where the song is in its beat, 0..255 (stopped: a beat that goes on at the tempo) */
static int beat_phase(void)
{
    if (FL.run == 2 && FL.tick >= 0)
        return (int)(FL.tick % FL_PPQ * 256 / FL_PPQ);
    return (int)((uint32_t)((uint64_t)now * FL.tempo % 60000u) * 256u / 60000u);
}

/* ------------------------------------------------------------- the hat party --- */
/* when all four wear their hats (and HAT PARTY is ON on the setup page): four bars of disco, and a fanfare. Again
 * only once one of them has lost its hat */
static uint32_t party_len(void)
{
    uint32_t l = 16u * 60000u / (FL.tempo ? FL.tempo : 120u);
    return l < 5000u ? 5000u : l > 12000u ? 12000u : l;
}
static int partying(void) { return party_ms && now - party_ms < party_len(); }
static const uint16_t DISCO[6] = {FL_C(0xFB76u), FL_C(0xFE87u), FL_C(0x6EADu), FL_C(0x4D3Fu), FL_C(0xB47Fu), FL_C(0xFACBu)};
static void party_check(uint32_t ms)
{
    int p, all = 1;
    for (p = 0; p < FL_NPART; p++)
        if (look[p].tier < 2 || !look[p].st || (look[p].mood & MOOD_EGG))
            all = 0;
    if (!all)
        party_armed = 1;
    else if (party_armed && FL.party) {
        party_armed = 0;
        party_ms = ms | 1u;
        fl_seq_party();
    }
    if (partying() && (frame & 1u))      /* confetti */
        spark((int)(rnd() % W), 0, (int)(rnd() % 33) - 16, 4, 30, (rnd() & 1u) ? FL_ICON_BIT : FL_ICON_STAR, DISCO[rnd() % 6u]);
}
static void party_lights(void)
{
    int i, k, cx = 120, cy = 16, r = 10;
    for (i = 0; i < 6; i++)              /* the sky goes round the colours, a band a beat */
        fill(0, i * 14, W, 14, mix565(FL_COL_BG, DISCO[(i + beats) % 6], 5));
    for (k = 0; k < 12; k++) {           /* the spots the ball throws, going round */
        int x = (int)((uint32_t)(k * 47) + now / 18u) % W, y = (int)((uint32_t)(k * 29) + now / 31u) % 80;
        fill(x, y, 4, 3, DISCO[(k + beats) % 6]);
    }
    fill(cx, 0, 1, cy - r, FL_COL_DIM);  /* the mirror ball on its string, its squares turning */
    for (i = -r; i <= r; i++)
        for (k = -r; k <= r; k++)
            if (i * i + k * k <= r * r)
                fill(cx + k, cy + i, 1, 1, (((k + r + (int)(now / 90u)) / 3 + (i + r) / 3) & 1) ? FL_COL_WHITE : FL_COL_DIM);
}

/* ------------------------------------------------------- what the effects do --- */
static uint16_t rowbuf[W];
static const int8_t SIN16[16] = {0, 49, 90, 117, 127, 117, 90, 49, 0, -49, -90, -117, -127, -117, -90, -49};
#ifdef FL_LCD_SWAP
#define RAW(c) ((uint16_t)((c) << 8 | (c) >> 8))
#else
#define RAW(c) ((uint16_t)(c))
#endif
static void shift_row(int y, int d)      /* a row moved right by d, round */
{
    uint16_t *r = B + y * W;
    int x;
    d = ((d % W) + W) % W;
    if (!d)
        return;
    for (x = 0; x < W; x++)
        rowbuf[(x + d) % W] = r[x];
    for (x = 0; x < W; x++)
        r[x] = rowbuf[x];
}
static void tone_all(uint16_t to, int t, int skip_ink)       /* every pixel t sixteenths of the way to `to` */
{
    int i;
    for (i = 0; i < W * BH; i++)
        if (!skip_ink || B[i] != FL_COL_INK)
            B[i] = mix565(B[i], to, t);
}
static void fx_picture(uint32_t m, int bp)
{
    int x, y, i, k, tri = bp < 128 ? bp : 255 - bp;
    for (k = 0; k < FL_NFXT; k++) {
        uint32_t el;
        if (!(m >> k & 1u))
            continue;
        el = now - fx_since[k];
        switch (k) {
        case FL_FX_REPEAT:               /* the chosen one, over and over */
            for (y = 0; y < BH; y++) {
                uint16_t *r = B + y * W;
                for (i = 0; i < 4; i++)
                    if (i != FL.part)
                        for (x = 0; x < 60; x++)
                            r[i * 60 + x] = r[FL.part * 60 + x];
            }
            break;
        case FL_FX_HALF:                 /* slow motion: a tape's lines */
            for (y = 0; y < BH; y += 3)
                for (x = 0; x < W; x++)
                    B[y * W + x] = mix565(B[y * W + x], FL_COL_BG, 9);
            break;
        case FL_FX_DOUBLE:               /* twice as fast: lines rush past */
            for (i = 0; i < 12; i++) {
                int ly = (i * 37 + 11) % 84, lx = W - (int)(((uint32_t)i * 53u + now / 2u) % (uint32_t)(W + 60));
                fill(lx, ly, 26 + (i % 3) * 8, 1, FL_COL_TEXT);
            }
            break;
        case FL_FX_REVERSE:              /* backwards: the picture the other way round */
            for (y = 0; y < BH; y++) {
                uint16_t *r = B + y * W, t;
                for (x = 0; x < W / 2; x++) {
                    t = r[x];
                    r[x] = r[W - 1 - x];
                    r[W - 1 - x] = t;
                }
            }
            break;
        case FL_FX_STOP: {               /* the tape stops: the picture sinks and goes dark */
            int d = (int)(el / 28u), t = (int)(el / 160u);
            if (d > 48) d = 48;
            if (t > 9) t = 9;
            for (x = 0; x < W; x++) {
                int off = d * (8 + (x * 13) % 9) / 16;
                for (y = BH - 1; y >= 0; y--)
                    B[y * W + x] = y >= off ? B[(y - off) * W + x] : FL_COL_BG;
            }
            if (t)
                tone_all(FL_COL_INK, t, 1);
            break;
        }
        case FL_FX_SCRATCH:              /* scratched: back and forth */
            for (y = 0; y < BH; y++)
                shift_row(y, SIN16[(now / 25u + (uint32_t)(y / 10)) & 15u] * 10 / 127);
            break;
        case FL_FX_SHUFFLE: {            /* shuffled: they swap places each beat */
            static const uint8_t PERM[6][4] = {{1, 0, 3, 2}, {2, 3, 0, 1}, {3, 2, 1, 0}, {1, 2, 3, 0}, {3, 0, 1, 2}, {2, 0, 3, 1}};
            const uint8_t *pm = PERM[beats % 6u];
            for (y = 0; y < BH; y++) {
                uint16_t *r = B + y * W;
                for (x = 0; x < W; x++)
                    rowbuf[x] = r[x];
                for (i = 0; i < 4; i++)
                    for (x = 0; x < 60; x++)
                        r[i * 60 + x] = rowbuf[pm[i] * 60 + x];
            }
            break;
        }
        case FL_FX_FREEZE:               /* frozen: ice, and icicles from the top (they stand still, too) */
            tone_all(FL_C(0xAF3Fu), 5, 1);
            for (i = 0; i < 12; i++)
                fill(i * 20 + 6, 0, 2 + (i & 1), 3 + (i * 7) % 9, FL_COL_WHITE);
            break;
        case FL_FX_LOWPASS:              /* muffled: under water */
            tone_all(FL_C(0x08C7u), 8, 0);
            break;
        case FL_FX_HIPASS:               /* thin: washed out, the lines kept */
            tone_all(FL_COL_WHITE, 8, 1);
            break;
        case FL_FX_SWEEP: {              /* a sweep: a light goes over */
            int sx = tri * W / 127;
            for (x = sx - 14; x <= sx + 14; x++) {
                int t = 10 - 10 * (x > sx ? x - sx : sx - x) / 15;
                if (x < 0 || x >= W || t <= 0)
                    continue;
                for (y = 0; y < BH; y++)
                    B[y * W + x] = mix565(B[y * W + x], FL_COL_WHITE, t);
            }
            break;
        }
        case FL_FX_CRUSH:                /* crushed: big pixels */
            for (y = 0; y < BH; y += 5)
                for (x = 0; x < W; x += 5) {
                    uint16_t c = B[y * W + x];
                    fill(x, y, 5, 5, c);
                }
            break;
        case FL_FX_DRIVE:                /* driven: red hot, the air shimmers (and their eyes go red) */
            tone_all(FL_COL_RED, 5, 1);
            for (y = 1; y < BH; y += 2)
                shift_row(y, (int)((now / 40u + (uint32_t)(y / 3)) & 1u) * 2 - 1);
            break;
        case FL_FX_GATE: {               /* the gate: blinds that open and shut in sixteenths */
            int st = FL.run == 2 && FL.tick >= 0 ? (int)(FL.tick / (FL_PPQ / 4) & 1) : (int)(now / 125u & 1u);
            for (y = 0; y < BH; y++)
                if (((y / 6) & 1) ^ st)
                    for (x = 0; x < W; x++)
                        B[y * W + x] = mix565(B[y * W + x], FL_COL_INK, 12);
            break;
        }
        case FL_FX_PUMP:                 /* pumped: dark on the beat, the light coming back after */
            tone_all(FL_COL_INK, (255 - bp) * 11 / 256, 0);
            break;
        case FL_FX_ECHO:                 /* echoes: a copy of the picture behind it */
            for (y = 0; y + 3 < BH; y++)
                for (x = W - 1; x >= 6; x--)
                    B[y * W + x] = mix565(B[y * W + x], B[(y + 3) * W + x - 6], 6);
            break;
        case FL_FX_WASH:                 /* washed in the room: fog */
            for (y = 0; y < BH; y++)
                for (x = y & 1; x < W; x += 2)
                    B[y * W + x] = mix565(B[y * W + x], FL_SCENE[scene()][8], 8);
            break;
        case FL_FX_ROBOT:                /* a robot's eyes: green, in lines */
            for (y = 0; y < BH; y++)
                for (x = 0; x < W; x++) {
                    uint16_t c = RAW(B[y * W + x]);
                    int l = (int)((c >> 11) * 2u + (c >> 5 & 63u) + (c & 31u)) * 63 / 156;
                    if (y & 1)
                        l = l * 5 / 8;
                    B[y * W + x] = RAW((uint16_t)((l >> 3) << 11 | l << 5 | (l >> 2)));
                }
            break;
        case FL_FX_WOBBLE:               /* wobbling: the picture waves */
            for (y = 0; y < BH; y++)
                shift_row(y, SIN16[((uint32_t)(y / 4) + now / 40u) & 15u] * 6 / 127);
            break;
        case FL_FX_FLANGE: {             /* the flanger: the colours go round */
            int st = (int)(now / 150u % 3u);
            if (!st)
                break;
            for (i = 0; i < W * BH; i++) {
                uint16_t c = RAW(B[i]);
                uint16_t r5 = c >> 11, g5 = c >> 6 & 31u, b5 = c & 31u, t;
                if (st == 1) { t = r5; r5 = g5; g5 = b5; b5 = t; }
                else { t = b5; b5 = g5; g5 = r5; r5 = t; }
                B[i] = RAW((uint16_t)(r5 << 11 | g5 << 6 | b5));
            }
            break;
        }
        case FL_FX_BUILD: {              /* a build: lines rise, and the light grows */
            int t = (int)(el / 500u);
            if (t > 6) t = 6;
            if (t)
                tone_all(FL_COL_WHITE, t, 1);
            for (i = 0; i < 4; i++) {
                y = BH - 1 - (int)((now / 6u + (uint32_t)i * 25u) % (uint32_t)BH);
                for (x = 0; x < W; x++)
                    B[y * W + x] = mix565(B[y * W + x], FL_COL_GOLD, 9);
            }
            break;
        }
        case FL_FX_SOLO: {               /* solo: the light on those it keeps */
            int keep = fl_eng_fx_solo();
            for (y = 0; y < BH; y++)
                for (x = 0; x < W; x++)
                    if (!(keep >> (x / 60) & 1))
                        B[y * W + x] = mix565(B[y * W + x], FL_COL_INK, 11);
            break;
        }
        case FL_FX_HARMONY:              /* harmony: a rainbow over them (and notes from all four) */
            for (y = 0; y < BH; y++)
                for (x = 0; x < W; x++)
                    B[y * W + x] = mix565(B[y * W + x], DISCO[((uint32_t)(x / 20) + now / 200u) % 6u], 3);
            break;
#ifndef FL_VIBE
        case FL_FX_SSG: {                /* (FM-1 2.4) SSG-EG: the light follows the chip's envelope, its shape and pace */
            static const uint16_t RT[8] = {FL_PPQ / 4, 8 * FL_PPQ, 4 * FL_PPQ, 2 * FL_PPQ, FL_PPQ, FL_PPQ / 2,
                                           FL_PPQ / 4, FL_PPQ / 8};
            int mode = fl_eng_fx_par_now(FL_FX_SSG, 0) & 7, len = RT[fl_eng_fx_par_now(FL_FX_SSG, 1) & 7], t, a;
            if (mode & 1)                /* once: over half a second from when it came on, then as it stays */
                t = el >= 500u ? 256 : (int)(el * 256u / 500u);
            else if (FL.run == 2 && FL.tick >= 0)
                t = (int)((uint32_t)FL.tick % (uint32_t)len * 256u / (uint32_t)len);
            else
                t = (int)(now % 250u * 256u / 250u);
            switch (mode) {
            case 0: a = t; break;
            case 2: a = t < 128 ? 2 * t : 2 * (256 - t); break;
            case 4: a = 256 - t; break;
            case 6: a = t < 128 ? 256 - 2 * t : 2 * t - 256; break;
            case 1: a = t < 256 ? t : 384; break;
            case 3: a = t < 256 ? t : 0; break;
            case 5: a = t < 256 ? 256 - t : 0; break;
            default: a = t < 256 ? 256 - t : 384; break;
            }
            tone_all(FL_COL_INK, a * 10 / 256, 0);
            break;
        }
        case FL_FX_CHIPLFO: {            /* (FM-1 2.4) BAND LFO: the whole picture sways (its vibrato), quicker at the
                                            chip's faster speeds, and dims and brightens with its tremolo */
            int sp = fl_eng_fx_par_now(FL_FX_CHIPLFO, 0) & 7, dep = fl_eng_fx_par_now(FL_FX_CHIPLFO, 1) & 7;
            int am = fl_eng_fx_par_now(FL_FX_CHIPLFO, 2), d;
            uint32_t ph = now / (uint32_t)(sp >= 6 ? 8 : 24 - 2 * sp);
            d = SIN16[ph & 15u] * (dep < 5 ? dep : dep - 1) / 127;
            for (y = 0; y < BH; y++)
                shift_row(y, d);
            if (am > 0) {
                int sv = SIN16[ph & 15u] < 0 ? -SIN16[ph & 15u] : SIN16[ph & 15u];
                tone_all(FL_COL_INK, (8 - sv / 16) * (am > 3 ? am - 3 : am) / 3, 0);
            }
            break;
        }
#endif
        default: break;                  /* (BOUNCE: they bounce) */
        }
    }
}

#ifdef FL_VIBE
/* (VIBE 2.10) NEW BAND: a button in the sky while the band plays, with the name of the one that plays under it. A click
 * deals another, as PLAY held does, a drag goes through the eighteen by name (vibe/main.c asks fl_view_band_btn what is
 * under the pointer). It lights up on the first beat of each bar until a band has been asked for once, and while one waits
 * for its line. Something else that was just done takes its place for a moment; the chord's bubble keeps off it */
#define NB_X 3
#define NB_Y 2
#define NB_W 67                          /* (the longest name, BOSS FIGHT, fits) */
#define NB_H 23
static int nb_there(void)
{
    int p, any = 0;
    if (FL.run != 2 || FL.rec || FL.setup || fl_seq_countin())
        return 0;
    for (p = 0; p < FL_NPART; p++)
        any |= plays(p);
    return any;
}
static int nb_lit(void) { return fl_seq_band_waits() || (!nb_known && fl_seq_pulse() == 0); }
static int nb_h(void) { return fl_seq_band_now() < 0 ? 13 : NB_H; }   /* (a band made by hand has no name) */
static void nb_draw(void)
{
    int lit = nb_lit(), r = fl_seq_band_now();
    pill(NB_X, NB_Y, NB_W, nb_h(), lit ? FL_COL_GOLD : FL_COL_LINE);
    glyph(NB_X + 4, NB_Y + 3, FL_ICON_DICE, lit ? FL_COL_INK : FL_COL_GOLD, 1);
    text(NB_X + 12, NB_Y + 3, "NEW BAND", lit ? FL_COL_INK : FL_COL_GOLD, 1);
    if (r >= 0)
        text(NB_X + 4, NB_Y + 13, fl_seq_band_name(r), lit ? FL_COL_INK : FL_COL_TEXT, 1);
}
int fl_view_band_btn(int x, int y)       /* (a little more than what is drawn: a finger's) */
{
    y -= FL_BANDS[FL_BAND_STAGE].y;
    return x >= 0 && x < NB_X + NB_W + 4 && y >= 0 && y < NB_Y + nb_h() + 5 && nb_there();
}
#define BUB_X (nb_there() ? NB_X + NB_W + 5 : 4)   /* how far to the left the chord's bubble may go */
#define BAND_HINT "KEYS PLAY OVER IT, REC LOOPS IT"
#else
#define BUB_X 4
#define BAND_HINT (now - FL.msg_ms < 2000u ? "KEYS PLAY OVER IT, REC LOOPS IT" : "HOLD PLAY: ANOTHER BAND")
#endif

static void draw_stage(void)
{
    char buf[24];
    int p, i, cnt = fl_seq_countin(), bp = beat_phase(), tri = bp < 128 ? bp : 255 - bp;
    uint32_t fxm = fl_eng_fx_mask();
    if (FL.setup) {
        draw_setup_rows();
        return;
    }
    draw_scene();
    if (partying())
        party_lights();
    fill(0, 84, W, 16, FL_SCENE[scene()][6]);
    fill(0, 84, W, 1, FL.rec ? FL_COL_RED : beat_glow > 2 ? FL_COL_DIM : FL_COL_LINE);
    for (p = 0; p < FL_NPART; p++) {
        int cx = 30 + 60 * p, sel = p == FL.part, mute = FL.tr[p].mute || QUIET(p), bounce = 0;
        if (fxm >> FL_FX_BOUNCE & 1u)    /* BOUNCE: they all bounce on the beat */
            bounce = tri * 14 / 128;
        if (partying())                  /* the party: they dance, two on the beat and two off it */
            bounce += ((p & 1) ? 127 - tri : tri) * 9 / 128;
        if (sel)                         /* the chosen one stands in a light: red while what it plays is kept */
            pill(cx - 28, 78, 56, 6, FL.rec ? FL_COL_REDDIM : FL_COL_LINE);
        tint = 0;
        if (look[p].mood & MOOD_EGG)     /* (two and a half times its drawing: the FM-1's screen is small) */
            sprite(cx - 15 + look[p].dx, 84 - 35, hatch[p] > 12 ? FL_SPR_EGG_CRACK : FL_SPR_EGG, 5, FL_PARTCOL[p], MOOD_EGG);
        else {
            const uint8_t *s = FL_CREATURE[p][look[p].st - 1], *orn;
            const fl_geo *g = &geo[p][look[p].st - 1];
            fl_kind kd = kind_of(p);
            const uint16_t *pc = pal[p][kd.pal];
            int x = cx - s[0] * 5 / 4 + look[p].dx, y = 84 - s[1] * 5 / 2 - look[p].jump - bounce;
            orn = FL_ORN[kd.orn];
            stop = orn ? DROP[p][look[p].st - 1] : 0;
            if (look[p].ghost > 2)       /* echo and room: its shadow behind it, further as they turn */
                sprite(x + 2 + look[p].ghost / 2, y - 1 - look[p].ghost / 5, s, 5, pc, MOOD_GHOST);
            if (look[p].trail > 2)       /* a slide, an arpeggio: speed lines behind it */
                for (i = 0; i < 3; i++)
                    fill(x - 3 - look[p].trail / 2 - i * 2, y + s[1] * 5 / 4 - 6 + i * 6, look[p].trail / 2 + 2, 1, pc[2]);
            tint = look[p].tint;
            sg = g;
            sface = kd.face;
            sprite(x, y, s, 5, pc, look[p].mood);
            sg = 0;
            stop = 0;
            tint = 0;
            if (orn)                     /* what this sound's creature wears on its head (the halo floats) */
                sprite(cx - orn[0] * 5 / 4 + look[p].dx, y + g->top * 5 / 2 - orn[1] * 5 / 2 - (kd.orn == FL_NORN - 1 ? 4 : 0), orn, 5,
                       pc, look[p].mood & MOOD_GREY);
            if (look[p].tier >= 2) {     /* played long enough: its hat */
                const uint8_t *h = FL_HAT[p];
                sprite(cx - h[0] * 5 / 4 + look[p].dx, y + FL_HAT_Y[p][look[p].st - 1] * 5 / 2 - (h[1] - 1) * 5 / 2, h, 5, pc,
                       look[p].mood & MOOD_GREY);
            }
        }
        text_mid(cx, 89, PART_NAME[p], sel ? FL_PARTCOL[p][0] : mute ? FL_COL_LINE : FL_COL_DIM, 1);
        if (FL.rec && sel && (FL.run != 1 || (now >> 7 & 1)))
            fill(cx - 27, 90, 5, 5, FL_COL_RED);
        if (plays(p) && !mute)           /* it plays by itself: a small note beside its name */
            glyph(cx + 22, 89, FL_ICON_NOTE, FL_COL_GOLD, 1);
        if (fl_seq_imp_now(p) && !mute)  /* it improvises on its loop now: a die on the other side */
            glyph(cx - 28, 89, FL_ICON_DICE, FL_PARTCOL[p][2], 1);
    }
    for (i = 0; i < NSPARK; i++)
        if (sp[i].life)
            glyph((sp[i].x >> 4) - 2, (sp[i].y >> 4) - 3, sp[i].ch, sp[i].life < 6 ? FL_COL_DIM : sp[i].col, 1);
    if (fxm)                             /* each effect does something of its own to the picture */
        fx_picture(fxm, bp);

    /* above them: the count, or the chord that sounds with those that follow, and what was just done */
    if (cnt) {
        putn(buf, cnt);
        text_mid(120 + 3, 8 + 3, buf, FL_COL_INK, 6);
        text_mid(120, 8 - (beat_glow > 4 ? 3 : 0), buf, FL_COL_GOLD, 6);
    } else {
        const char *m = msg_live() ? fl_seq_msg_text(buf) : 0;
        int nx = 5, ly = 5, nb = m && FL.msg == FL_MSG_NEWBAND;
        int more = m && FL.msg == FL_MSG_STYLE && !FL.style_page && FL_SE_ARPLIKE(fl_seq_style_engine(FL.msg_part));
        char wb[32];
#ifdef FL_VIBE
        int nbt = nb_there(), nb_free = 0;   /* NEW BAND's button; what is said keeps off its place */
#endif
        /* a few words under it: a style's page is there to be found; what a move does; the band's first PLAY: what to
         * do with it, then (2.2) that PLAY held brings another (the VIBE's button says so, and stays); what a new band
         * brought, or that it waits for its line */
        const char *sub = more ? "HOLD ARP FOR MORE" : m && FL.msg == FL_MSG_MOVE ? fl_move_what(FL.msg_fx)
                        : m && FL.msg == FL_MSG_BAND ? BAND_HINT
                        : nb ? (fl_seq_band_waits() ? "FROM THE NEXT BAR" : fl_seq_band_what(wb)) : 0;
        if (m && FL.chord_on) {          /* (the chord keeps its place: what was just done is said small beside it,
                                            and what will not fit beside it goes under it) */
            int left = BUB_X, bw = text_w(FL.chord.name, text_w(FL.chord.name, 3) + 14 > 236 - left ? 2 : 3) + 14, bx = 150 - bw / 2;
            int my = 2;
            if (bx + bw > 236)
                bx = 236 - bw;           /* (where the chord's bubble is: as it is placed below) */
            if (bx < left)
                bx = left;
            if (3 + text_w(m, 1) + 8 + 3 > bx)
                my = 35;
#ifdef FL_VIBE
            nb_free = my == 35;
            if (nbt && nb) {             /* (a band's name: the button has it) */
                nb_free = 1;
                my = NB_Y + NB_H - 13;
            } else
#endif
            {
            pill(3, my, text_w(m, 1) + 8, 13, FL_COL_GOLD);
            text(7, my + 3, m, FL_COL_INK, 1);
            }
            ly = my + 17;
            if (sub) {
                if (my < 35 && 7 + text_w(sub, 1) + 3 > bx)
                    ly = 35;             /* (the first PLAY's hint: whole, under the bubble) */
                text(7, ly, sub, FL_COL_DIM, 1);
                ly += 11;
            }
        } else if (m)
            ly = sub ? 40 : 30;
#ifdef FL_VIBE
        if (nbt && (!m || nb_free)) {
            nb_draw();
            if (!m)
                ly = NB_Y + nb_h() + 4;
        }
#endif
#ifndef FL_VIBE
        if (fl_seq_intensity() < FL_INTEN_MAX && !(m && FL.msg == FL_MSG_INTEN) &&
            (FL.run || FL.tr[0].bars || FL.tr[1].bars || FL.tr[2].bars || FL.tr[3].bars)) {
            char ib[24];                 /* (2.1) the band thinned: INTENSITY's level, until SEQ + SELECT bring it back
                                            (stopped with nothing kept, the first hints have this place) */
            put(put(ib, "INTENSITY "), fl_seq_intensity_name(fl_seq_intensity()));
            if (FL.chord_on && ly < 35) {        /* (not under the chord's bubble: below it when they would meet) */
                int bw = text_w(FL.chord.name, text_w(FL.chord.name, 3) + 14 > 232 ? 2 : 3) + 14, bx = 150 - bw / 2;
                if (bx + bw > 236)
                    bx = 236 - bw;
                if (5 + text_w(ib, 1) + 3 > bx)
                    ly = 35;
            }
            text(5, ly, ib, FL_COL_GOLD, 1);
            ly += 11;
        }
#endif
        /* what stays on until HOME is pressed, named: the chord changes, then the effects */
        if (FL.mods_latch) {
            for (i = 0; i < FL_NMOD; i++)
                if (FL.mods_latch >> i & 1)
                    nx = text(nx, ly, fl_mod_name(i), FL_COL_GOLD, 1) + 5;
            ly += 11;
            nx = 5;
        }
        if (FL.moves_latch) {            /* (and KEYS = CHORD's moves) */
            for (i = 0; i < FL_NMOVE; i++)
                if (FL.moves_latch >> i & 1)
                    nx = text(nx, ly, fl_move_name(i), FL_COL_GOLD, 1) + 5;
            ly += 11;
            nx = 5;
        }
        for (i = 0; i < FL_NFXKEY; i++)
            if (FL.fx_latch >> i & 1) {
                char nb[12];
                const char *nm = fl_seq_fx_label(i, nb);
                if (nx + text_w(nm, 1) > 110) {
                    ly += 10;
                    nx = 5;
                }
                nx = text(nx, ly, nm, FL_COL_RED, 1) + 5;
            }
        if (FL.chord_on) {
            const fl_prog *pr = fl_prog_get(FL.prog);
            int left = BUB_X, sc = text_w(FL.chord.name, 3) + 14 > 236 - left ? 2 : 3;     /* (a long slash chord: a size down) */
            int w = text_w(FL.chord.name, sc) + 14, x = 150 - w / 2, y = pop < 3 ? 0 : 2, tail = 150;
            if (x + w > 236)
                x = 236 - w;
            if (x < left)
                x = left;
            pill(x - 2, y, w + 4, 27, FL_COL_BG);
            pill(x, y, w, 27, FL_COL_TEXT);
            if (tail > x + w - 9)
                tail = x + w - 9;
            fill(tail - 3, y + 27, 6, 2, FL_COL_TEXT);
            fill(tail - 1, y + 29, 3, 2, FL_COL_TEXT);
            text(x + 7, y + (sc == 3 ? 3 : 7), FL.chord.name, FL_COL_INK, sc);
            nx = x + w + 6;
            if (pr->n && FL.prog_step >= 0)      /* what comes next */
                for (i = 1; i <= 3; i++) {
                    fl_chord c;
                    const fl_pstep *s = &pr->s[(FL.prog_step + i) % pr->n];
                    fl_chord_build(&c, FL.key, FL.scale, s->deg, s->mods);
                    if (nx + text_w(c.name, 1) > 238)
                        break;
                    nx = text(nx, y + 10, c.name, i == 1 ? FL_COL_TEXT : FL_COL_DIM, 1) + 5;
                }
        } else if (m) {
            int sc = text_w(m, 2) < 220 ? 2 : 1, w = text_w(m, sc) + 14;
            pill(120 - w / 2, 3, w, 7 * sc + 8, FL_COL_GOLD);
            text_mid(120, 7, m, FL_COL_INK, sc);
            if (sub)
                text_mid(120, 28, sub, FL_COL_DIM, 1);
        } else if (!FL.run && !FL.tr[0].bars && !FL.tr[1].bars && !FL.tr[2].bars && !FL.tr[3].bars) {
            if (fl_seq_band_offered()) { /* (a new machine: the band is a press away) */
                text_mid(120, 6, "PLAY: THE BAND", FL_COL_TEXT, 1);
                text_mid(120, 17, "REC: LOOP WHAT YOU PLAY", FL_COL_DIM, 1);
            } else {
                text_mid(120, 6, "PRESS REC, WAIT FOR THE COUNT,", FL_COL_DIM, 1);
                text_mid(120, 17, "PLAY, THEN PRESS REC AGAIN", FL_COL_DIM, 1);
#ifdef FL_VIBE
                text_mid(120, 30, "HOLD PLAY: A NEW BAND", FL_COL_GOLD, 1);
#endif
            }
            if (FL.last_song && !fl_seq_has_loops())  /* (a new song at power-on: the last one is a press away; not
                                                           once another section has loops, when HOME held is a new song) */
                text_mid(120, 30, HINT_LAST, FL_COL_GOLD, 1);
        }
    }
}

static void draw_fx_grid(void)
{
    int i;
    fill(0, 0, W, BH, FL_COL_BG);
    for (i = 0; i < FL_NFXKEY; i++) {    /* the key whose knobs the knobs are: white; another held: pale; locked: gold */
        int x = (i & 3) * 60, y = (i >> 2) * 16, on = (FL.fx_held | FL.fx_latch) >> i & 1, lat = FL.fx_latch >> i & 1;
        char nb[12];
        if (on)
            pill(x + 1, y + 1, 58, 14, FL.fx_focus == i + 1 ? FL_COL_WHITE : lat ? FL_COL_GOLD : FL_COL_TEXT);
        text_mid(x + 30, y + 5, fl_seq_fx_label(i, nb), on ? FL_COL_INK : FL_COL_DIM, 1);
        if (lat && FL.fx_focus == i + 1)                 /* (held and locked: a gold line under the white) */
            fill(x + 4, y + 13, 52, 2, FL_COL_GOLD);
    }
}
/* the drums by height in their lane: kicks lowest, then snares, toms, hats, cymbals, the game sounds on top */
static const uint8_t DROW[16] = {0, 0, 1, 1, 1, 3, 3, 3, 2, 2, 2, 4, 4, 5, 5, 5};
/* how long what lane p shows is, in ticks: its loop, or once through what it plays by itself; 0 when it shows neither */
static int32_t lane_len(int p)
{
    const fl_track *T = &FL.tr[p];
    if (T->bars)
        return (int32_t)T->bars * FL.bar;
    if (T->rec == 2 && FL.run == 2) {            /* a first take: the lane grows a bar at a time */
        int32_t bars = (FL.tick - T->origin) / FL.bar + 1;
        return bars >= 1 && bars <= FL_MAXBARS ? bars * FL.bar : 0;
    }
    if (!plays(p) || p == FL_LEAD)
        return 0;
    return p == FL_CHORDS ? fl_prog_ticks(fl_prog_get(FL.prog), FL.meter) : FL.bar;
}
/* a bass line's letter as semitones above the root, near enough for the picture */
static int line_semis(char ch)
{
    switch (ch) {
    case 'T': return 4;
    case 'F': return 7;
    case 'S': case '7': return 10;
    case 'O': return 12;
    case '9': return 14;
    case 't': return 16;
    case 'e': return 17;
    case 'v': return 22;
    default: return 0;
    }
}
/* a part with no loop that plays by itself: what it plays, once through, in its darker colour */
static void lane_plays(int p, int y0, int32_t len)
{
    uint16_t c = FL.tr[p].mute || QUIET(p) ? FL_COL_LINE : FL_PARTCOL[p][1];
    const fl_meter *mt = fl_meter_get(FL.meter);
    int i, r;
    if (p == FL_DRUMS) {                 /* (a bar of the song's meter: the steps of the pattern that it plays) */
        const fl_beat *bt = fl_beat_get(FL.tr[p].style);
        for (r = 0; r < 5 && bt->row[r].drum >= 0; r++)
            for (i = 0; i < mt->steps; i++) {
                char ch = bt->row[r].steps[mt->map[i]];
                if (ch != '.')
                    fill(6 + i * 232 / mt->steps, y0 + 13 - 2 * DROW[bt->row[r].drum & 15], ch == 'o' ? 2 : 4, 2, c);
            }
    } else if (p == FL_BASS) {
        const fl_line *ln = fl_line_get(FL.tr[p].style);
        int top = 12;                    /* the line's highest note: an octave fills the lane, a wider line is squeezed */
        for (i = 0; i < 16; i++)
            if (line_semis(ln->steps[i]) > top)
                top = line_semis(ln->steps[i]);
        for (i = 0; i < mt->steps; i++) {
            char ch = ln->steps[mt->map[i]];
            int w = (int)((int32_t)ln->gate * 232 / FL.bar), x = 6 + i * 232 / mt->steps;
            if (ch == '.' || !ch)
                continue;
            if (w < 4)
                w = 4;
            if (x + w > 238)
                w = 238 - x;
            fill(x, y0 + 12 - line_semis(ch) * 10 / top, w, 2, c);
        }
    } else {
        const fl_prog *pr = fl_prog_get(FL.prog);
        int acc = 0;
        for (i = 0; i < pr->n; i++) {
            int32_t a0 = fl_prog_pos(FL.meter, acc), a1 = fl_prog_pos(FL.meter, acc + pr->s[i].beats);
            int x0 = 6 + (int)(a0 * 232 / len), x1 = 6 + (int)(a1 * 232 / len), on = i == FL.prog_step, k, room;
            fl_chord ch;
            fl_chord_build(&ch, FL.key, FL.scale, pr->s[i].deg, pr->s[i].mods);
            pill(x0 + 1, y0 + 2, x1 - x0 - 1, 13, on ? (FL.tr[p].mute || QUIET(p) ? FL_COL_DIM : FL_PARTCOL[p][0]) : FL_COL_GROUND);
            room = (x1 - x0 - 4) / 6;            /* as much of its name as its box holds */
            for (k = 0; ch.name[k] && k < room; k++)
                glyph(x0 + 4 + k * 6, y0 + 5, (unsigned char)ch.name[k], on ? FL_COL_INK : FL_COL_DIM, 1);
            acc += pr->s[i].beats;
        }
    }
}
/* the style page (ARP held): a bar of what the style plays. Strokes: down from the top, up from the bottom (to the
 * middle: the top strings only), a chuck as a cross, a stop as a dash. An arpeggio: its first sixteen notes as steps
 * from low to high, over a chord of four notes in its range. The song's place, while it runs */
static void draw_style(void)
{
    int p = FL.part, e = fl_seq_style_engine(p), i;
    const uint8_t *v = fl_seq_style_vals(p);
    uint16_t c0 = FL_PARTCOL[p][0], c1 = FL_PARTCOL[p][1];
    fill(0, 0, W, BH, FL_COL_BG);
    fill(0, 0, W, 1, FL_COL_LINE);
    text(6, 5, fl_seq_style_name(p), FL_COL_GOLD, 1);
    if (e == FL_SE_NONE) {
        text_mid(120, 26, p == FL_CHORDS ? "THE CHORD, HELD" : p == FL_LEAD ? "THE LEAD AS PLAYED" :
                 FL.tr[p].style ? "IT PLAYS BY ITSELF" : "AS PLAYED", FL_COL_TEXT, 1);
        text_mid(120, 50, HINT_STYLE, FL_COL_LINE, 1);
        return;
    }
    text_right(W - 6, 5, HINT_STYLE, FL_COL_LINE, 1);
    for (i = 0; i < 16; i++) {           /* (the beats: a tick under each) */
        int x = 8 + i * 14;
        fill(x + 2, 57, 10, 1, i % 4 ? FL_COL_GROUND : FL_COL_DIM);
    }
    if (FL.run == 2)
        fill(8 + (int)((fl_seq_heard() / FL_STEP) % 16) * 14, 18, 14, 38, FL_COL_BG2);
    if (e == FL_SE_RHYTHM) {
        const char *st = fl_rhythm_get(v[FL_SK_RHYTHM])->steps;
        for (i = 0; i < 16; i++) {
            int x = 8 + i * 14 + 5;
            switch (st[i]) {
            case 'D': fill(x, 20, 4, 34, c0); fill(x - 2, 50, 8, 4, c0); break;
            case 'd': fill(x, 30, 4, 24, c1); fill(x - 2, 50, 8, 4, c1); break;
            case 'U': fill(x, 37, 4, 17, c0); fill(x - 2, 37, 8, 4, c0); break;
            case 'u': fill(x, 43, 4, 11, c1); fill(x - 2, 43, 8, 4, c1); break;
            case 'x': glyph(x - 1, 40, 'X', FL_COL_DIM, 1); break;
            case '-': fill(x - 3, 46, 10, 2, FL_COL_DIM); break;
            default: fill(x + 1, 47, 2, 2, FL_COL_GROUND); break;
            }
        }
    } else {                             /* the arpeggio and its kin: sixteen steps of the figure (a rest: a dot) */
        int n, r = fl_rate_ticks(fl_style_rate(e, v));
        for (i = 0; i < 16; i++) {
            int k = fl_seq_style_step(p, i, &n), h = 3 + (k < 0 ? 0 : k) * 30 / (n > 1 ? n - 1 : 1);
            int x = 8 + i * 14 + 2;
            if (k < 0) {
                fill(x + 4, 52, 2, 2, FL_COL_DIM);
                continue;
            }
            fill(x, 54 - h, 10, 3, r < 0 ? FL_COL_GOLD : c0);
            fill(x + 4, 57 - h, 2, h - 3, c1);
        }
    }
}
static void draw_lanes(void)
{
    int p, i;
    if (FL.fx_layer || FL.fx_focus) {
        draw_fx_grid();
        return;
    }
    if (FL.style_page && !FL.setup) {
        draw_style();
        return;
    }
    if (FL.setup == 3 && FL.space_row >= 2) {    /* SPACE, the sends: each part's ECHO and ROOM as two bars */
        int p;
        fill(0, 0, W, BH, FL_COL_BG);
        fill(0, 0, W, 1, FL_COL_LINE);
        text(6, 6, "WHAT EACH PART SENDS", FL_COL_GOLD, 1);
        for (p = 0; p < FL_NPART; p++) {
            int x = 8 + p * 58, e = FL.space[FL_NSPACE + p], r = FL.space[FL_NSPACE + FL_NPART + p];
            int he = e * 30 / 10, hr = (r > 10 ? 10 : r) * 30 / 10;
            fill(x, 52 - he, 12, he, FL_PARTCOL[p][0]);
            fill(x + 16, 52 - hr, 12, hr, r >= FL_SP_ROOMONLY ? FL_COL_GOLD : FL_COL_DIM);
            fill(x - 2, 52 - FL_SP_SEND_HOME * 3, 32, 1, FL_COL_LINE);      /* (as the sound was made) */
            text(x, 56, r >= FL_SP_ROOMONLY ? "ONLY" : "E  R", r >= FL_SP_ROOMONLY ? FL_COL_GOLD : FL_COL_DIM, 1);
        }
        return;
    }
    if (FL.setup == 3) {                 /* SPACE: the echo's repeats as bars (TIME apart, each REPEATS as tall as the
                                            last), the room as a cloud as wide as its SIZE, sparks over it for SHIMMER */
        static const uint8_t TW[6] = {6, 8, 12, 18, 24, 36};      /* (a 16th, an 8th triplet .. a dotted quarter, in pixels) */
        int x, i, h = 40, gap = TW[FL.space[FL_SP_TIME] % 6], rep = FL.space[FL_SP_REPEATS];
        int sz = 30 + FL.space[FL_SP_SIZE] * 9, tone = FL.space[FL_SP_TONE], wob = FL.space[FL_SP_WOBBLE];
        fill(0, 0, W, BH, FL_COL_BG);
        fill(0, 0, W, 1, FL_COL_LINE);
        text(6, 6, "ECHO", FL_COL_GOLD, 1);
        text(130, 6, "ROOM", FL_COL_GOLD, 1);
        fill(10, 56 - h, 3, h, FL_COL_TEXT);                    /* the note */
        for (i = 1, x = 10 + gap; i < 12 && x < 116 && h > 1; i++, x += gap) {
            int dy = wob ? ((i * 7) % 5 - 2) * wob / 5 : 0;     /* (WOBBLE: the repeats a little out of line) */
            h = h * (10 + 7 * rep) / 100 + (rep ? 1 : 0);
            if (h > 40)
                h = 40;
            fill(x, 56 - h + dy, 2, h, tone >= 5 ? FL_COL_TEXT : tone >= 2 ? FL_COL_DIM : FL_COL_LINE);
        }
        for (i = 0; i < sz / 6; i++) {                           /* the room: a cloud of dots, denser in the middle */
            int px = 130 + (i * 37) % sz, py = 22 + (i * 23) % 32;
            if (px < W - 4)
                fill(px, py, 2, 2, FL.space[FL_SP_RTONE] >= 5 ? FL_COL_TEXT : FL_COL_DIM);
        }
        for (i = 0; i < FL.space[FL_SP_SHIMMER] * 2; i++) {      /* SHIMMER: sparks climbing over it */
            int px = 134 + (i * 29) % (sz > 100 ? 100 : sz), py = 18 - (i * 5) % 10;
            fill(px, py, 1, 1, FL_COL_GOLD);
        }
        if (FL.space[FL_SP_DUCK])
            text(6, 58, "DIPS UNDER THE LEAD", FL_COL_DIM, 1);
        return;
    }
    if (FL.setup == 2) {                 /* DICE: what each part plays now */
        char buf[16];
        fill(0, 0, W, BH, FL_COL_BG);
        fill(0, 0, W, 1, FL_COL_LINE);
        text(6, 6, "NOW", FL_COL_GOLD, 1);
        for (p = 0; p < FL_NPART; p++) {
            int x = p * 60, v = fl_seq_imp_now(p);
            uint16_t col = FL_COL_TEXT;
            const char *say = "AS PLAYED";
            if (!FL.tr[p].bars) {
                say = "NO LOOP";
                col = FL_COL_LINE;
            } else if (!FL.imp[p])
                col = FL_COL_DIM;
            else if (v) {
                buf[0] = FL_ICON_DICE;   /* the die, and the variation's number */
                buf[1] = ' ';
                putn(buf + 2, v);
                say = buf;
                col = FL_COL_GOLD;
            } else if (FL.run != 2)
                say = "READY";
            text_mid(x + 30, 18, PART_NAME[p], FL_PARTCOL[p][0], 1);
            text_mid(x + 30, 30, say, col, 1);
        }
        text_mid(120, 47, HINT_DICE, FL_COL_LINE, 1);
        return;
    }
    if (FL.setup) {
        char buf[40], *d;
        fill(0, 0, W, BH, FL_COL_BG);
        fill(0, 0, W, 1, FL_COL_LINE);
        d = put(buf, "LOAD ");
        d = putn(d, cpu_pct);
        d = put(d, "%   VOICES ");
        d = putn(d, fl_eng_voices());
        text(8, 8, buf, FL_COL_TEXT, 1);
        d = put(buf, "LATE BLOCKS ");
        putn(d, xruns);
        text(8, 22, buf, xruns ? FL_COL_RED : FL_COL_DIM, 1);
        text(8, 40, HINT_BACK, FL_COL_DIM, 1);
        text(8, 52, "THE KEYS GO ON PLAYING", FL_COL_LINE, 1);
        return;
    }
    fill(0, 0, W, BH, FL_COL_BG);
    for (p = 0; p < FL_NPART; p++) {
        const fl_track *T = &FL.tr[p];
        int y0 = p * 16, sel = p == FL.part, lo = 127, hi = 0, bars;
        int32_t len = lane_len(p), pos = fl_seq_heard();
        uint16_t col = T->mute || QUIET(p) ? FL_COL_LINE : FL_PARTCOL[p][0];
        if (sel)
            fill(0, y0, W, 16, FL_COL_BG2);
        fill(0, y0, W, 1, FL_COL_GROUND);
        fill(0, y0 + 1, 3, 15, T->mute || QUIET(p) ? FL_COL_LINE : FL_PARTCOL[p][sel ? 0 : 1]);
        if (!len) {
            if (plays(p))
                text(9, y0 + 5, fl_seq_style_name(p), FL_COL_DIM, 1);
            else if (sel && FL.rec)
                text(9, y0 + 5, FL.run == 1 ? "GET READY" : "PLAY: THE LOOP STARTS WITH YOU", FL_COL_RED, 1);
            else
                for (i = 0; i < 12; i++)
                    fill(12 + i * 19, y0 + 8, 6, 1, FL_COL_GROUND);
            continue;
        }
        if (!T->bars && T->rec != 2)
            lane_plays(p, y0, len);
        else {
            bars = (int)(len / FL.bar);
            for (i = 1; i < bars; i++)
                fill(6 + i * 232 / bars, y0 + 1, 1, 15, FL_COL_GROUND);
            if (p == FL_BASS || p == FL_LEAD) {
                for (i = 0; i < T->n; i++)
                    if (!(T->ev[i].flags & FL_EV_HIDE)) {
                        if ((T->ev[i].note & 127) < lo) lo = T->ev[i].note & 127;
                        if ((T->ev[i].note & 127) > hi) hi = T->ev[i].note & 127;
                    }
                if (hi - lo < 11)
                    hi = lo + 11;
            } else {
                lo = 0;
                hi = 15;
            }
#ifndef FL_VIBE
            static uint8_t shade[256];   /* (FM-1 2.3) FADE: the layers further back, darker; those gone, not there */
            int faded = fl_seq_fade_shade(p, shade);
#endif
            for (i = 0; i < T->n; i++) {
                const fl_ev *e = &T->ev[i];
                int x, w, y;
                if (e->flags & FL_EV_HIDE)
                    continue;
#ifndef FL_VIBE
                if (faded && shade[e->take] == 3)
                    continue;
#endif
                x = 6 + (int)((int32_t)e->at * 232 / len);
                w = p == FL_DRUMS ? 2 : (int)((int32_t)(e->len ? e->len : 120) * 232 / len);
                if (w < 2) w = 2;
                if (x + w > 238) w = 238 - x;
                y = p == FL_DRUMS ? y0 + 13 - 2 * DROW[e->note & 15] :
                    p == FL_CHORDS ? y0 + 13 - (e->note & 15) * 11 / 15 : y0 + 13 - ((e->note & 127) - lo) * 11 / (hi - lo);
#ifndef FL_VIBE
                if (faded && shade[e->take] && !(T->rec && e->take == T->take && !T->fresh) && col != FL_COL_LINE) {
                    fill(x, y, w, 2, shade[e->take] == 1 ? FL_PARTCOL[p][1] : FL_COL_DIM);
                    continue;
                }
#endif
                fill(x, y, w, 2, T->rec && e->take == T->take && !T->fresh ? FL_COL_WHITE : col);
            }
            if (FL.edit && sel && FL.edit_i >= 0 && FL.edit_i < T->n) {     /* the note being edited, marked */
                const fl_ev *e = &T->ev[FL.edit_i];
                int x = 6 + (int)((int32_t)e->at * 232 / len), w, y;
                w = p == FL_DRUMS ? 3 : (int)((int32_t)(e->len ? e->len : 120) * 232 / len);
                if (w < 3) w = 3;
                if (x + w > 238) w = 238 - x;
                y = p == FL_DRUMS ? y0 + 13 - 2 * DROW[e->note & 15] :
                    p == FL_CHORDS ? y0 + 13 - (e->note & 15) * 11 / 15 : y0 + 13 - ((e->note & 127) - lo) * 11 / (hi - lo);
                fill(x, y0 + 1, 1, 15, FL_COL_GOLD);
                fill(x, y - 1, w, 4, FL_COL_GOLD);
            }
        }
        if (FL.run == 2) {               /* the playhead: where the sound is */
            pos = ((pos % len) + len) % len;
            fill(6 + (int)(pos * 232 / len), y0 + 1, 1, 15, sel ? FL_COL_WHITE : FL_COL_DIM);
        }
        if (T->full)
            text_right(236, y0 + 5, "FULL", FL_COL_RED, 1);
    }
}

static void draw_knobs(void)
{
    char buf[40], *d;
    int p = FL.part, i;
    fill(0, 0, W, BH, FL_COL_BG2);
    fill(0, 0, W, 1, FL_COL_LINE);
    if (FL.fx_focus) {                   /* an effect key is held: the effect, its three values, its lock */
        int key = FL.fx_focus - 1, lat = FL.fx_latch >> key & 1;
        const fl_fxslot *sl = &FL.fx_slot[key];
        const fl_fxdef *fd = fl_eng_fx_def(sl->type);
        text(6, 4, fl_seq_fx_label(key, buf), FL_COL_GOLD, 1);
        d = put(buf, "EFFECT ");
        d = putn(d, sl->type + 1);
        d = put(d, " OF ");
        putn(d, FL_NFXT);
        text_right(W - 6, 4, buf, FL_COL_DIM, 1);
        for (i = 0; i < FL_NFXP; i++) {
            int x = i * 60;
            text_mid(x + 30, 17, fd->p[i].name, FL_COL_DIM, 1);
            if (fd->p[i].list)
                text_mid(x + 30, 29, fl_eng_fx_val(sl->type, i, sl->v[i], buf), FL_COL_TEXT, 1);
            else {
                int v = sl->v[i] * 48 / (fd->p[i].n - 1);
                fill(x + 6, 29, 48, 7, FL_COL_GROUND);
                fill(x + 6, 29, v, 7, FL_COL_GOLD);
                fill(x + 6 + (v > 46 ? 46 : v), 27, 2, 11, FL_COL_TEXT);
            }
        }
        text_mid(210, 17, FL_FXKEY_LABEL[3], FL_COL_DIM, 1);
        if (lat) {
            pill(186, 26, 48, 13, FL_COL_GOLD);
            text_mid(210, 29, "LOCKED", FL_COL_INK, 1);
        } else
            text_mid(210, 29, "FREE", FL_COL_TEXT, 1);
        text_mid(120, 43, HINT_FX, FL_COL_LINE, 1);
        return;
    }
    if (FL.style_page && !FL.setup) {    /* ARP held: the style and its four values, or the FEEL or ECHO row */
        int e = fl_seq_style_engine(p), n = 0, row = fl_seq_style_row(p), x;
        const uint8_t *v = row ? fl_seq_row_vals(p, row) : fl_seq_style_vals(p);
        d = put(buf, "STYLE ");
        d = put(d, PART_NAME[p]);
        d = put(d, " ");
        if ((p == FL_CHORDS || p == FL_LEAD) && FL.tr[p].style >= FL_USTYLE) {     /* a kept arp: its slot, U1..U8 */
            d[0] = 'U';
            d[1] = (char)('1' + FL.tr[p].style - FL_USTYLE);
            d[2] = 0;
        } else {
            d = putn(d, FL.tr[p].style + 1);
            d = put(d, "/");
            putn(d, p == FL_DRUMS ? fl_nbeat() : p == FL_BASS ? fl_nline() : p == FL_CHORDS ? FL_NCSTYLE : FL_NLSTYLE);
        }
        text(6, 4, buf, FL_PARTCOL[p][0], 1);
        if (FL_SE_ARPLIKE(e))            /* its rows of knobs, the one shown lit */
            for (i = FL_NROW - 1, x = W - 6; i >= 0; i--) {
                const char *rn = fl_row_name(i);
                x -= text_w(rn, 1);
                text(x, 4, rn, i == row ? FL_COL_GOLD : FL_COL_LINE, 1);
                x -= 8;
            }
        if (e == FL_SE_NONE) {
            text_mid(120, 25, fl_seq_style_name(p), FL_COL_TEXT, 1);
            text_mid(120, 43, p == FL_CHORDS || p == FL_LEAD ? "THE KNOBS: A STYLE'S OWN VALUES" : "", FL_COL_LINE, 1);
            return;
        }
        for (i = 0; i < 4; i++) {
            const char *w = row ? fl_row_word(row, i, v[i], buf) : fl_style_word(e, i, v[i], buf);
            x = i * 60;
            text_mid(x + 30, 17, row ? fl_row_knob(row, i) : fl_style_knob(e, i), FL_COL_DIM, 1);
            if (w) {
                pill(x + 4, 27, 52, 11, FL_PARTCOL[p][0]);
                text_mid(x + 30, 29, w, FL_COL_INK, 1);
            } else {
                int top = row ? fl_row_n(row, i) - 1 : FL_DICE_MAX, b = v[i] * 48 / (top > 0 ? top : 1);
                fill(x + 6, 29, 48, 7, FL_COL_GROUND);
                fill(x + 6, 29, b, 7, v[i] ? FL_COL_GOLD : FL_COL_GROUND);
                fill(x + 6 + (b > 46 ? 46 : b), 27, 2, 11, FL_COL_TEXT);
                if (v[i])
                    n = i + 1;
            }
        }
        text_mid(120, 43, row == FL_ROW_FEEL ? (n == 3 ? "MUTATE: IT DRIFTS EACH TIME ROUND" : n == 4 ? "ACCENT: EACH TIME ROUND, LOUD FIRST" :
                                                "HOME: THIS ROW AS IT CAME") :
                 row == FL_ROW_ECHO ? (v[FL_AE_DELAY] ? "A SECOND VOICE PLAYS EACH NOTE LATE" : "K1: DELAY, AND THE ECHO VOICE PLAYS") :
                 n == 4 && e == FL_SE_PATTERN ? "SPICE: RESTS, OCTAVE JUMPS, LENGTHS" :
                 n == 4 ? "DICE: A VARIATION EVERY TWO BARS" : FL_SE_ARPLIKE(e) ? HINT_ROW : "K1 TO K4: ITS OWN VALUES",
                 FL_COL_LINE, 1);
        return;
    }
    if (FL.setup == 3) {                 /* SPACE: the row of four the knobs turn */
        static const char *const ROWN[4] = {"ECHO AND ROOM", "TONE AND MOTION", "ECHO SENDS", "ROOM SENDS"};
        text(6, 4, ROWN[FL.space_row & 3], FL_COL_GOLD, 1);
        text_right(W - 6, 4, "SELECT: 4 ROWS", FL_COL_DIM, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60, k = FL.space_row * 4 + i, n = fl_seq_space_n(k), v = FL.space[k] * 48 / (n - 1);
            char nb[12];
            if (k < FL_NSPACE)
                text_mid(x + 30, 17, fl_seq_set_name(FL_NSET + FL_NDICE + k), FL_COL_TEXT, 1);
            else {                       /* a part's send: its name in its colour, a mark where the sound was made */
                text_mid(x + 30, 17, PART_NAME[i], FL_PARTCOL[i][0], 1);
                fill(x + 6 + FL_SP_SEND_HOME * 48 / (n - 1), 37, 1, 3, FL_COL_DIM);
            }
            fill(x + 6, 29, 48, 7, FL_COL_GROUND);
            fill(x + 6, 29, v, 7, FL_COL_GOLD);
            fill(x + 6 + (v > 46 ? 46 : v), 27, 2, 11, FL_COL_TEXT);
            text_mid(x + 30, 41, fl_seq_set_value(FL_NSET + FL_NDICE + k, nb), FL.space[k] ? FL_COL_TEXT : FL_COL_LINE, 1);
        }
        return;
    }
    if (FL.setup == 2) {                 /* DICE: the four knobs are how far the four parts improvise */
        text(6, 4, "IMPROVISE", FL_COL_GOLD, 1);
        text_right(W - 6, 4, "0: THE LOOP AS PLAYED", FL_COL_DIM, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60, v = FL.imp[i] * 48 / FL_IMP_MAX;
            char nb[4];
            text_mid(x + 30, 17, PART_NAME[i], FL_PARTCOL[i][0], 1);
            fill(x + 6, 29, 48, 7, FL_COL_GROUND);
            fill(x + 6, 29, v, 7, FL_PARTCOL[i][0]);
            fill(x + 6 + (v > 46 ? 46 : v), 27, 2, 11, FL_COL_TEXT);
            putn(nb, FL.imp[i]);
            text_mid(x + 30, 41, nb, FL.imp[i] ? FL_COL_TEXT : FL_COL_LINE, 1);
        }
        return;
    }
    if (FL.setup) {                      /* the setup page: the four knobs are the four parts' levels */
        text(6, 4, "MIX", FL_COL_GOLD, 1);
        text_right(W - 6, 4, "THE FOUR KNOBS: THE FOUR LEVELS", FL_COL_DIM, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60, v = FL.level[i] * 48 / 32;
            text_mid(x + 30, 17, PART_NAME[i], FL_PARTCOL[i][0], 1);
            fill(x + 6, 29, 48, 7, FL_COL_GROUND);
            fill(x + 6, 29, v, 7, FL_PARTCOL[i][0]);
            fill(x + 6 + (v > 46 ? 46 : v), 27, 2, 11, FL_COL_TEXT);
        }
        text_mid(120, 43, "KEPT WITH THE SONG", FL_COL_LINE, 1);
        return;
    }
    if (FL.seq_held) {                   /* SEQ is held: the four part buttons are the three sections and the fill */
        static const char *const BN[4] = HINT_SECBTN;
        int src = fl_seq_sec_src();
        text(6, 4, "SECTIONS", FL_COL_GOLD, 1);
        text_right(W - 6, 4, fl_seq_sec_back() ? HINT_SECBACK : HINT_SECONLY, FL_COL_LINE, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60, on = i < FL_NSEC ? i == FL.sec : FL.fill, next = i < FL_NSEC && FL.sec_next == i + 1;
            text_mid(x + 30, 17, BN[i], FL_COL_DIM, 1);
            if (on || next)
                pill(x + 8, 26, 44, 13, on ? FL_COL_TEXT : FL_COL_GOLD);
            if (i == 3)
                put(buf, "FILL");
            else {
                buf[0] = (char)('A' + i);
                buf[1] = 0;
                if (!(FL.sec_own >> i & 1)) {    /* nothing of its own yet: the same as the one that plays */
                    buf[1] = '=';
                    buf[2] = (char)('A' + src);
                    buf[3] = 0;
                }
            }
            text_mid(x + 30, 29, buf, on || next ? FL_COL_INK : FL_COL_TEXT, 1);
        }
        if (fl_seq_chain_building() > 1 || FL.chain_n) {     /* the chain being made, or the one that plays */
            int nb = fl_seq_chain_building() > 1 ? fl_seq_chain_building() : FL.chain_n;
            const uint8_t *ch = fl_seq_chain_building() > 1 ? fl_seq_chain_new() : FL.chain;
            d = put(buf, "CHAIN ");
            for (i = 0; i < nb && i < FL_CHAIN; i++)
                *d++ = (char)('A' + ch[i]);
            *d = 0;
            text_mid(120, 43, buf, fl_seq_chain_building() > 1 ? FL_COL_GOLD : FL_COL_TEXT, 1);
        } else
            text_mid(120, 43, HINT_SECTIP, FL_COL_LINE, 1);
        return;
    }
    if (FL.edit) {                       /* the note editor: the chosen note's four values */
        d = put(buf, "EDIT ");
        put(d, PART_NAME[p]);
        text(6, 4, buf, FL_COL_GOLD, 1);
        text_right(W - 6, 4, HINT_EDIT, FL_COL_DIM, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60;
            text_mid(x + 30, 17, fl_seq_edit_name(i), FL_COL_DIM, 1);
            pill(x + 4, 26, 52, 13, i ? FL_COL_GROUND : FL_PARTCOL[p][1]);
            text_mid(x + 30, 29, fl_seq_edit_value(i, buf), FL_COL_TEXT, 1);
        }
        text_mid(120, 43, HINT_EDITDEL, FL_COL_LINE, 1);
        return;
    }
    if (FL.fx_layer) {
        text(6, 4, "EFFECTS", FL_COL_GOLD, 1);
        text_right(W - 6, 4, "HOLD A KEY: ITS OWN KNOBS", FL_COL_DIM, 1);
        for (i = 0; i < 4; i++) {
            int x = i * 60;
            text_mid(x + 30, 17, FL_FXKNOB_LABEL[i], FL_PARTCOL[i][0], 1);
            fill(x + 6, 29, 48, 7, FL_COL_GROUND);
            fill(x + 6, 29, FL.level[i] * 48 / 32, 7, FL_PARTCOL[i][0]);
        }
        text_mid(120, 42, "THE FOUR KNOBS: THE FOUR LEVELS", FL_COL_DIM, 1);
        return;
    }
    d = put(buf, PART_NAME[p]);
    i = text(6, 4, buf, FL_PARTCOL[p][0], 1);
    text(i + 6, 4, fl_eng_patch_name(p, fl_eng_patch_now(p)), FL_COL_TEXT, 1);
    if (FL.tr[p].style || p == FL_CHORDS) {
        glyph(W - 6 - text_w(fl_seq_style_name(p), 1) - 8, 4, FL_ICON_NOTE, FL_COL_GOLD, 1);
        text_right(W - 6, 4, fl_seq_style_name(p), FL_COL_GOLD, 1);
    }
    for (i = 0; i < 4; i++) {
        int x = i * 60, v = (int)(fl_eng_knob_now(p, i) * 48.0f + 0.5f);
        const char *w = fl_eng_knob_word(p, i);
        text_mid(x + 30, 17, fl_eng_knob_name(p, i), FL_COL_DIM, 1);
        if (w) {                         /* a value from a list (an arpeggio, a ratio): its name */
            pill(x + 6, 27, 48, 11, FL_PARTCOL[p][0]);
            text_mid(x + 30, 29, w, FL_COL_INK, 1);
            continue;
        }
        fill(x + 6, 29, 48, 7, FL_COL_GROUND);
        fill(x + 6, 29, v, 7, FL_PARTCOL[p][0]);
        fill(x + 6 + (v > 46 ? 46 : v), 27, 2, 11, FL_COL_TEXT);
    }
    /* the line under the knobs: what the chosen part's keys do */
    if (p == FL_CHORDS) {
        int x = 6;
        for (i = 0; i < FL_NMOD; i++) {  /* the changes on now (held: white, stays on: gold), as many as fit */
            int w = text_w(fl_mod_name(i), 1) + 6;
            if (!((FL.mods_held | FL.mods_latch) >> i & 1) || x + w > W - 4)
                continue;
            pill(x, 41, w, 11, FL.mods_latch >> i & 1 ? FL_COL_GOLD : FL_COL_TEXT);
            text(x + 3, 43, fl_mod_name(i), FL_COL_INK, 1);
            x += w + 4;
        }
        if (x == 6)
            text(6, 43, "BLACK KEYS: INV WIDE 7TH SUS 9 6 DIM", FL_COL_LINE, 1);
    } else if (p == FL_DRUMS) {
        d = put(buf, "PAD ");
        put(d, fl_eng_drum_name(FL.last_drum));
        text(6, 43, buf, FL_COL_DIM, 1);
        text_right(W - 6, 43, "BLACK KEYS ROLL IT", FL_COL_LINE, 1);
    } else {
        int o = FL.tr[p].oct - (p == FL_BASS ? -2 : 1);
        d = put(buf, "OCTAVE ");
        if (o > 0)
            *d++ = '+';
        putn(d, o);
        text(6, 43, buf, o ? FL_COL_TEXT : FL_COL_DIM, 1);
        if (FL.in_key == 2 && (FL.moves_held | FL.moves_latch)) {    /* the moves on (held: white, stay on: gold), from the
                                                                    right, as many as fit */
            int x = W - 4;
            for (i = FL_NMOVE - 1; i >= 0; i--) {
                int w = text_w(fl_move_name(i), 1) + 6;
                if (!((FL.moves_held | FL.moves_latch) >> i & 1) || x - w < 70)
                    continue;
                x -= w;
                pill(x, 41, w, 11, FL.moves_latch >> i & 1 ? FL_COL_GOLD : FL_COL_TEXT);
                text(x + 3, 43, fl_move_name(i), FL_COL_INK, 1);
                x -= 4;
            }
        } else
            text_right(W - 6, 43, FL.in_key == 2 ? "BLACK KEYS ARE MOVES" : FL.in_key ? "LIT KEYS FIT THE CHORD" :
                       "PIANO KEYS", FL_COL_LINE, 1);
    }
}

/* what a band shows, boiled down to a number: when it changes the band is drawn again */
static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t sum_of(int band)
{
    uint32_t h = 2166136261u;
    int p, i;
    switch (band) {
    case FL_BAND_HEAD:
        h = mix(h, FL.run); h = mix(h, FL.rec); h = mix(h, FL.closing ? now >> 8 : 0);
        h = mix(h, (uint32_t)(fl_seq_pulse() + 1)); h = mix(h, FL.meter); h = mix(h, (uint32_t)fl_seq_countin());
        h = mix(h, FL.tempo); h = mix(h, FL.key); h = mix(h, FL.scale); h = mix(h, FL.prog); h = mix(h, FL.click);
        h = mix(h, FL.sec); h = mix(h, (uint32_t)fl_seq_sec_src()); h = mix(h, FL.sec_next);
        h = mix(h, FL.sec_next ? now >> 7 : 0);
        h = mix(h, FL.chain_n); h = mix(h, FL.chain_at);
        for (i = 0; i < FL.chain_n; i++)
            h = mix(h, FL.chain[i]);
        break;
    case FL_BAND_STAGE:
        if (FL.setup) {
            h = mix(h, FL.setup); h = mix(h, FL.dice_row); h = mix(h, FL.dice); h = mix(h, FL.hold); h = mix(h, FL.ret);
            for (i = 0; i < FL_NSPV; i++)
                h = mix(h, FL.space[i]);
            h = mix(h, FL.space_row); h = mix(h, FL.space_k); h = mix(h, FL.space_pre);
            h = mix(h, msg_live() && FL.msg == FL_MSG_SPACENEW);
            h = mix(h, msg_live() && FL.msg == FL_MSG_ASPLAYED);
            h = mix(h, FL.setup_row); h = mix(h, FL.key); h = mix(h, FL.scale); h = mix(h, FL.in_key); h = mix(h, FL.quant); h = mix(h, FL.loop_len);
            h = mix(h, FL.meter); h = mix(h, msg_live() && FL.msg == FL_MSG_NOMETER);
            h = mix(h, FL.countin); h = mix(h, FL.click); h = mix(h, FL.click_lvl); h = mix(h, FL.lat_ms); h = mix(h, FL.party);
            break;
        }
        if (fl_eng_fx_mask() || partying())
            return frame;                /* an effect or the party moves the picture: every frame differs */
        for (i = 0; i < NSPARK; i++)
            if (sp[i].life)
                return frame;            /* something flies */
        h = mix(h, FL.part); h = mix(h, FL.rec); h = mix(h, FL.run); h = mix(h, FL.rec && FL.run == 1 ? now >> 7 : 0);
        h = mix(h, (uint32_t)fl_seq_countin()); h = mix(h, beat_glow); h = mix(h, beat_glow ? beats : 0);
        h = mix(h, FL.chord_on); h = mix(h, pop < 4 ? pop : 4); h = mix(h, FL.prog); h = mix(h, (uint32_t)FL.prog_step);
        h = mix(h, FL.mods_latch); h = mix(h, FL.moves_latch); h = mix(h, FL.key); h = mix(h, FL.scale); h = mix(h, FL.style_page); h = mix(h, FL.last_song && !fl_seq_has_loops());
#ifndef FL_VIBE
        h = mix(h, (uint32_t)fl_seq_intensity());       /* (2.1: its line, the quiet ones' names) */
#else
        h = mix(h, nb_there() ? 1u + (uint32_t)nb_lit() : 0u); h = mix(h, (uint32_t)(fl_seq_band_now() + 1));
#endif
        for (i = 0; i < 10 && FL.chord.name[i]; i++)
            h = mix(h, (uint8_t)FL.chord.name[i]);
        if (msg_live()) {
            char buf[24];
            const char *m = fl_seq_msg_text(buf);
            while (*m)
                h = mix(h, (uint8_t)*m++);
            h = mix(h, FL.msg == FL_MSG_BAND && now - FL.msg_ms >= 2000u);     /* (its second words) */
            h = mix(h, (uint32_t)fl_seq_band_waits());                        /* (2.2: a new band waits, then is in) */
        }
        for (p = 0; p < FL_NPART; p++) {
            h = mix(h, look[p].st); h = mix(h, look[p].jump); h = mix(h, look[p].mood); h = mix(h, (uint32_t)look[p].dx);
            h = mix(h, hatch[p] > 12); h = mix(h, FL.tr[p].mute); h = mix(h, (uint32_t)plays(p)); h = mix(h, FL.tr[p].bars != 0);
            h = mix(h, (uint32_t)look[p].tint); h = mix(h, look[p].ghost); h = mix(h, look[p].trail); h = mix(h, look[p].tier);
            h = mix(h, (uint32_t)fl_eng_patch_now(p)); h = mix(h, (uint32_t)fl_seq_imp_now(p));
        }
        h = mix(h, (uint32_t)scene()); h = mix(h, scene() ? beats : 0);
        break;
    case FL_BAND_LANES:
        h = mix(h, FL.fx_layer); h = mix(h, FL.setup); h = mix(h, FL.fx_focus); h = mix(h, FL.style_page);
        if (FL.style_page && !FL.setup) {
            const uint8_t *v = fl_seq_style_vals(FL.part);
            h = mix(h, FL.part); h = mix(h, FL.tr[FL.part].style); h = mix(h, FL.run);
            for (i = 0; i < 4; i++)
                h = mix(h, v[i]);
            if (FL.run == 2)
                h = mix(h, (uint32_t)((fl_seq_heard() / FL_STEP) % 16));
            break;
        }
        if (FL.fx_layer || FL.fx_focus) {
            h = mix(h, FL.fx_held); h = mix(h, FL.fx_latch);
            for (i = 0; i < FL_NFXKEY; i++) {
                h = mix(h, FL.fx_slot[i].type); h = mix(h, FL.fx_slot[i].v[0]);
            }
            break;
        }
        if (FL.setup == 3) {
            for (i = 0; i < FL_NSPV; i++)
                h = mix(h, FL.space[i]);
            h = mix(h, FL.space_row >= 2);
            break;
        }
        if (FL.setup == 2) {
            h = mix(h, FL.run);
            for (p = 0; p < FL_NPART; p++) {
                h = mix(h, FL.tr[p].bars); h = mix(h, FL.imp[p]); h = mix(h, (uint32_t)fl_seq_imp_now(p));
            }
            break;
        }
        if (FL.setup) {
            h = mix(h, (uint32_t)cpu_pct); h = mix(h, (uint32_t)xruns); h = mix(h, (uint32_t)fl_eng_voices());
            break;
        }
        h = mix(h, FL.part); h = mix(h, FL.rec); h = mix(h, FL.run); h = mix(h, FL.prog); h = mix(h, (uint32_t)FL.prog_step);
        h = mix(h, FL.key); h = mix(h, FL.scale); h = mix(h, FL.meter);
        h = mix(h, FL.edit); h = mix(h, (uint32_t)FL.edit_i);
#ifndef FL_VIBE
        h = mix(h, (uint32_t)fl_seq_intensity());       /* (2.1: the quiet parts' lanes are dim) */
        h = mix(h, FL.fade);                             /* (2.3: FADE shades the layers further back) */
#endif
        if (FL.edit && FL.edit_i >= 0 && FL.edit_i < FL.tr[FL.part].n) {
            const fl_ev *e = &FL.tr[FL.part].ev[FL.edit_i];
            h = mix(h, e->at); h = mix(h, e->len); h = mix(h, e->note); h = mix(h, e->vel);
        }
        for (p = 0; p < FL_NPART; p++) {
            const fl_track *T = &FL.tr[p];
            int32_t len = lane_len(p), pos = fl_seq_heard();
            h = mix(h, T->n); h = mix(h, T->bars); h = mix(h, T->mute); h = mix(h, T->style); h = mix(h, T->rec);
            h = mix(h, T->takes); h = mix(h, T->undo); h = mix(h, T->full); h = mix(h, T->fresh); h = mix(h, (uint32_t)len);
            if (FL.run == 2 && len)
                h = mix(h, (uint32_t)((((pos % len) + len) % len) * 232 / len));
            for (i = 0; i < T->n; i += 7)        /* (lengths arrive after the note: a few are enough to notice) */
                h = mix(h, T->ev[i].len);
            if (T->n)
                h = mix(h, T->ev[T->n - 1].len);
        }
        break;
    default:
        h = mix(h, FL.part); h = mix(h, FL.fx_layer); h = mix(h, (uint32_t)fl_eng_patch_now(FL.part));
        h = mix(h, FL.fx_focus); h = mix(h, FL.seq_held); h = mix(h, FL.edit); h = mix(h, FL.setup);
        h = mix(h, FL.style_page);
        if (FL.style_page) {
            const uint8_t *v = fl_seq_style_vals(FL.part);
            for (i = 0; i < 4; i++)
                h = mix(h, v[i]);
            h = mix(h, (uint32_t)fl_seq_style_row(FL.part));
            for (i = 0; i < 8; i++)
                h = mix(h, fl_seq_row_vals(FL.part, i < 4 ? FL_ROW_FEEL : FL_ROW_ECHO)[i & 3]);
        }
        if (FL.seq_held) {
            const uint8_t *ch = fl_seq_chain_new();
            h = mix(h, (uint32_t)fl_seq_chain_building()); h = mix(h, FL.chain_n);
            for (i = 0; i < fl_seq_chain_building() && i < FL_CHAIN; i++)
                h = mix(h, ch[i]);
            for (i = 0; i < FL.chain_n; i++)
                h = mix(h, FL.chain[i]);
        }
        if (FL.edit) {
            char buf[16];
            const char *v;
            for (i = 0; i < 4; i++)
                for (v = fl_seq_edit_value(i, buf); *v; v++)
                    h = mix(h, (uint8_t)*v);
        }
        if (FL.seq_held) {
            h = mix(h, FL.sec); h = mix(h, FL.sec_own); h = mix(h, FL.sec_next); h = mix(h, FL.fill);
            h = mix(h, (uint32_t)fl_seq_sec_src()); h = mix(h, (uint32_t)fl_seq_sec_back());
        }
        if (FL.fx_focus) {
            const fl_fxslot *sl = &FL.fx_slot[FL.fx_focus - 1];
            h = mix(h, sl->type); h = mix(h, sl->v[0]); h = mix(h, sl->v[1]); h = mix(h, sl->v[2]);
            h = mix(h, FL.fx_latch);
        }
        h = mix(h, FL.tr[FL.part].style); h = mix(h, (uint32_t)FL.tr[FL.part].oct); h = mix(h, FL.mods_held);
        h = mix(h, FL.mods_latch); h = mix(h, FL.last_drum); h = mix(h, FL.in_key);
        h = mix(h, FL.moves_held); h = mix(h, FL.moves_latch);
        for (i = 0; i < FL_NSPV; i++)
            h = mix(h, FL.space[i]);
        h = mix(h, FL.space_row); h = mix(h, FL.space_k);
        for (i = 0; i < 4; i++) {
            h = mix(h, (uint32_t)(fl_eng_knob_now(FL.part, i) * 48.0f + 0.5f));
            h = mix(h, FL.level[i]);
            h = mix(h, FL.imp[i]);
        }
        break;
    }
    return h;
}
int fl_view_dirty(int band) { return sum_of(band) != shown[band]; }
void fl_view_draw(int band, uint16_t *px)
{
    B = px;
    BH = FL_BANDS[band].h;
    shown[band] = sum_of(band);
    switch (band) {
    case FL_BAND_HEAD: draw_head(); break;
    case FL_BAND_STAGE: draw_stage(); break;
    case FL_BAND_LANES: draw_lanes(); break;
    default: draw_knobs(); break;
    }
}
