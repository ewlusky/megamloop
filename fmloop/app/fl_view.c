/* FMLOOP's picture. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   HEAD    0..21    play / record, the bar's beats, the tempo, the section, the key, the progression
 *   STAGE   22..121  the four creatures, the chord that sounds, the count-in, what was just done
 *   LANES   122..185 the four loops as notes, a playhead through each where the sound is
 *   KNOBS   186..239 the chosen part's sound and what its four knobs do
 * While FX is held LANES shows the sixteen effect keys and KNOBS the four levels; while an effect key is held KNOBS
 * shows that effect: its three values and its lock. While SEQ is held KNOBS shows the three sections and the fill.
 * The setup page takes STAGE and LANES. */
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
#define HINT_BACK "SETUP OR RETURN: BACK"
#define HINT_FX "A: OTHER EFFECT  RETURN: AS NEW"
#define HINT_SECBTN {"F1", "F2", "F3", "F4"}
#define HINT_SECBACK "RETURN 2 S: THE OTHERS BACK"
#define HINT_SECONLY "RETURN 2 S: ONLY THIS ONE KEPT"
#define HINT_EDIT "K1 OR RETURN: DONE"
#define HINT_EDITDEL "REC: DELETE IT   REC HELD: BACK"
#else
#define HINT_SETUP "SELECT: ROW   PRESETS: CHANGE"
#define HINT_BACK "GLO OR HOME: BACK"
#define HINT_FX "SELECT: OTHER EFFECT  HOME: AS NEW"
#define HINT_SECBTN {"SEL", "ENV", "LFO", "EDIT"}
#define HINT_SECBACK "HOME 2 S: THE OTHERS BACK"
#define HINT_SECONLY "HOME 2 S: ONLY THIS ONE KEPT"
#define HINT_EDIT "KEEP OR HOME: DONE"
#define HINT_EDITDEL "REC: DELETE IT   REC HELD: BACK"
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
/* a sprite at sc2 half pixels a pixel (4: twice its size, 5: two and a half times) */
static void sprite(int x, int y, const uint8_t *s, int sc2, int part, int mood)
{
    int w = s[0], h = s[1], i, j;
    const uint16_t *pc = FL_PARTCOL[part];
    const uint8_t *p = s + 2;
    uint16_t body = tint > 0 ? mix565(pc[0], pc[2], tint) : tint < 0 ? mix565(pc[0], pc[1], -tint) : pc[0];
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            uint16_t c;
            int x0, y0;
            switch (*p++) {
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
            default: c = (mood & MOOD_SING) ? pc[3] : pc[0]; break;      /* FL_PX_BEAK */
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
/* the part plays by itself: its creature is out of the egg whether or not it has a loop */
static int plays(int p) { return p == FL_CHORDS ? fl_prog_get(FL.prog)->n != 0 : FL.tr[p].style != 0; }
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
    for (i = 0; i < FL_NBAND; i++)
        shown[i] = 0xFFFFFFFFu;
    was_chord[0] = 0;
    was_msg = 0;
    was_msg_ms = 0;
    pop = 99;
    frame = 0;
    beat_glow = beats = 0;
}
void fl_view_tick(uint32_t ms)
{
    int p, i;
    uint32_t dt = ms - was_ms;
    if (dt > 250u)
        dt = was_ms ? 250u : 0u;
    was_ms = ms;
    now = ms;
    frame++;
    for (p = 0; p < FL_NPART; p++) {
        int st = fl_seq_stage(p), n = fl_seq_notes(p), mute = FL.tr[p].mute, jump, mood = 0, dx = 0, k, tier;
        int sway = 0, hop = 16, tn = 0, gh = 0, tr = 0, fierce = 0, seen_col = 0;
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
        if (n > was_notes[p] && FL.tr[p].rec)    /* a note went into the loop: one rises from the creature */
            spark(30 + 60 * p + (int)(rnd() % 13) - 6, 56, (int)(rnd() % 17) - 8, -22, 26, FL_ICON_NOTE, FL_PARTCOL[p][0]);
        was_notes[p] = (uint16_t)n;
        if (mute && st && frame % 40 == (uint32_t)p * 9)
            spark(30 + 60 * p + 8, 58, 4, -9, 44, FL_ICON_ZED, FL_COL_DIM);
        was_mute[p] = (uint8_t)mute;
        if (hatch[p])
            hatch[p]--;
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
            if (mute || (ms + (uint32_t)p * 730u) % 3100u < 130u)
                mood |= MOOD_SHUT;
            if (mute)
                mood |= MOOD_GREY;
            if (fierce)
                mood |= MOOD_FIERCE;
            if (hatch[p])
                jump = hatch[p] > 6 ? 12 - hatch[p] : hatch[p];      /* it jumps out */
            if (sway > 2 && !mute && lvl[p] > 0.04f) {       /* a to and fro, wider as the knob turns */
                int ph = (int)(frame % 16u);
                ph = ph < 8 ? ph - 4 : 12 - ph;  /* -4 .. 4 .. -4 */
                dx = ph * sway / 16;
            }
            if (fierce && !mute && lvl[p] > 0.1f && frame % 9u == (uint32_t)p)
                spark(30 + 60 * p + (int)(rnd() % 21) - 10, 62, (int)(rnd() % 31) - 15, -18, 12, FL_ICON_BIT, FL_COL_RED);
        }
        look[p].st = (uint8_t)st;
        look[p].jump = (uint8_t)jump;
        look[p].mood = (uint8_t)mood;
        look[p].dx = (int8_t)dx;
        look[p].tint = (int8_t)(mood & MOOD_EGG ? 0 : tn);
        look[p].ghost = (uint8_t)(mood & MOOD_EGG ? 0 : gh);
        look[p].trail = (uint8_t)(mood & MOOD_EGG || mute || lvl[p] < 0.04f ? 0 : tr);
    }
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
static int msg_live(void) { return FL.msg && now - FL.msg_ms < 1100u; }

static void draw_head(void)
{
    char buf[24];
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
        if (FL.sec_next) {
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

static void draw_setup_rows(void)
{
    char buf[16];
    int r;
    fill(0, 0, W, BH, FL_COL_BG);
    text(8, 3, "SETUP", FL_COL_GOLD, 1);
    if (msg_live() && FL.msg == FL_MSG_NOMETER)  /* (the one word the player says on this page: why the meter stays) */
        text_right(W - 8, 3, fl_seq_msg_text(buf), FL_COL_RED, 1);
    else
        text_right(W - 8, 3, HINT_SETUP, FL_COL_DIM, 1);
    for (r = 0; r < FL_NSET; r++) {
        int y = 13 + r * 8, on = r == FL.setup_row;
        if (on)
            pill(4, y - 1, W - 8, 9, FL_COL_GROUND);
        text(10, y, fl_seq_set_name(r), on ? FL_COL_TEXT : FL_COL_DIM, 1);
        text_right(W - 10, y, fl_seq_set_value(r, buf), on ? FL_COL_GOLD : FL_COL_TEXT, 1);
    }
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

static void draw_stage(void)
{
    char buf[24];
    int p, i, cnt = fl_seq_countin(), fx_on = (FL.fx_held | FL.fx_latch) != 0;
    if (FL.setup) {
        draw_setup_rows();
        return;
    }
    draw_scene();
    if (fx_on)                           /* an effect is on: the picture tears */
        for (i = 0; i < 4; i++) {
            int y = (int)(rnd() % 80u), x = (int)(rnd() % 200u);
            fill(x, y, 30 + (int)(rnd() % 60u), 1 + (i & 1), i == 3 ? FL_COL_STAR : FL_COL_GROUND);
        }
    fill(0, 84, W, 16, FL_SCENE[scene()][6]);
    fill(0, 84, W, 1, FL.rec ? FL_COL_RED : beat_glow > 2 ? FL_COL_DIM : FL_COL_LINE);
    for (p = 0; p < FL_NPART; p++) {
        int cx = 30 + 60 * p + (fx_on ? (int)(rnd() % 3u) - 1 : 0), sel = p == FL.part, mute = FL.tr[p].mute;
        if (sel)                         /* the chosen one stands in a light: red while what it plays is kept */
            pill(cx - 28, 78, 56, 6, FL.rec ? FL_COL_REDDIM : FL_COL_LINE);
        tint = 0;
        if (look[p].mood & MOOD_EGG)     /* (two and a half times its drawing: the FM-1's screen is small) */
            sprite(cx - 15 + look[p].dx, 84 - 35, hatch[p] > 12 ? FL_SPR_EGG_CRACK : FL_SPR_EGG, 5, p, MOOD_EGG);
        else {
            const uint8_t *s = FL_CREATURE[p][look[p].st - 1];
            int x = cx - s[0] * 5 / 4 + look[p].dx, y = 84 - s[1] * 5 / 2 - look[p].jump;
            if (look[p].ghost > 2)       /* echo and room: its shadow behind it, further as they turn */
                sprite(x + 2 + look[p].ghost / 2, y - 1 - look[p].ghost / 5, s, 5, p, MOOD_GHOST);
            if (look[p].trail > 2)       /* a slide, an arpeggio: speed lines behind it */
                for (i = 0; i < 3; i++)
                    fill(x - 3 - look[p].trail / 2 - i * 2, y + s[1] * 5 / 4 - 6 + i * 6, look[p].trail / 2 + 2, 1, FL_PARTCOL[p][2]);
            tint = look[p].tint;
            sprite(x, y, s, 5, p, look[p].mood);
            tint = 0;
            if (look[p].tier >= 2) {     /* played long enough: its hat */
                const uint8_t *h = FL_HAT[p];
                sprite(cx - h[0] * 5 / 4 + look[p].dx, y + FL_HAT_Y[p][look[p].st - 1] * 5 / 2 - (h[1] - 1) * 5 / 2, h, 5, p,
                       look[p].mood & MOOD_GREY);
            }
        }
        text_mid(cx, 89, PART_NAME[p], sel ? FL_PARTCOL[p][0] : mute ? FL_COL_LINE : FL_COL_DIM, 1);
        if (FL.rec && sel && (FL.run != 1 || (now >> 7 & 1)))
            fill(cx - 27, 90, 5, 5, FL_COL_RED);
        if (plays(p) && !mute)           /* it plays by itself: a small note beside its name */
            glyph(cx + 22, 89, FL_ICON_NOTE, FL_COL_GOLD, 1);
    }
    for (i = 0; i < NSPARK; i++)
        if (sp[i].life)
            glyph((sp[i].x >> 4) - 2, (sp[i].y >> 4) - 3, sp[i].ch, sp[i].life < 6 ? FL_COL_DIM : sp[i].col, 1);

    /* above them: the count, or the chord that sounds with those that follow, and what was just done */
    if (cnt) {
        putn(buf, cnt);
        text_mid(120 + 3, 8 + 3, buf, FL_COL_INK, 6);
        text_mid(120, 8 - (beat_glow > 4 ? 3 : 0), buf, FL_COL_GOLD, 6);
    } else {
        const char *m = msg_live() ? fl_seq_msg_text(buf) : 0;
        int nx = 5, ly = 5;
        if (m && FL.chord_on) {          /* (the chord keeps its place: what was just done is said small beside it) */
            pill(3, 2, text_w(m, 1) + 8, 13, FL_COL_GOLD);
            text(7, 5, m, FL_COL_INK, 1);
            ly = 19;
        } else if (m)
            ly = 30;
        /* what stays on until HOME is pressed, named: the chord changes, then the effects */
        if (FL.mods_latch) {
            for (i = 0; i < FL_NMOD; i++)
                if (FL.mods_latch >> i & 1)
                    nx = text(nx, ly, fl_mod_name(i), FL_COL_GOLD, 1) + 5;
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
            int sc = text_w(FL.chord.name, 3) + 14 > 232 ? 2 : 3;     /* (a long slash chord: a size down) */
            int w = text_w(FL.chord.name, sc) + 14, x = 150 - w / 2, y = pop < 3 ? 0 : 2, tail = 150;
            if (x + w > 236)
                x = 236 - w;
            if (x < 4)
                x = 4;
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
        } else if (!FL.run && !FL.tr[0].bars && !FL.tr[1].bars && !FL.tr[2].bars && !FL.tr[3].bars) {
            text_mid(120, 6, "PRESS REC, WAIT FOR THE COUNT,", FL_COL_DIM, 1);
            text_mid(120, 17, "PLAY, THEN PRESS REC AGAIN", FL_COL_DIM, 1);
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
    uint16_t c = FL.tr[p].mute ? FL_COL_LINE : FL_PARTCOL[p][1];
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
            pill(x0 + 1, y0 + 2, x1 - x0 - 1, 13, on ? (FL.tr[p].mute ? FL_COL_DIM : FL_PARTCOL[p][0]) : FL_COL_GROUND);
            room = (x1 - x0 - 4) / 6;            /* as much of its name as its box holds */
            for (k = 0; ch.name[k] && k < room; k++)
                glyph(x0 + 4 + k * 6, y0 + 5, (unsigned char)ch.name[k], on ? FL_COL_INK : FL_COL_DIM, 1);
            acc += pr->s[i].beats;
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
        uint16_t col = T->mute ? FL_COL_LINE : FL_PARTCOL[p][0];
        if (sel)
            fill(0, y0, W, 16, FL_COL_BG2);
        fill(0, y0, W, 1, FL_COL_GROUND);
        fill(0, y0 + 1, 3, 15, T->mute ? FL_COL_LINE : FL_PARTCOL[p][sel ? 0 : 1]);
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
                        if (T->ev[i].note < lo) lo = T->ev[i].note;
                        if (T->ev[i].note > hi) hi = T->ev[i].note;
                    }
                if (hi - lo < 11)
                    hi = lo + 11;
            } else {
                lo = 0;
                hi = 15;
            }
            for (i = 0; i < T->n; i++) {
                const fl_ev *e = &T->ev[i];
                int x, w, y;
                if (e->flags & FL_EV_HIDE)
                    continue;
                x = 6 + (int)((int32_t)e->at * 232 / len);
                w = p == FL_DRUMS ? 2 : (int)((int32_t)(e->len ? e->len : 120) * 232 / len);
                if (w < 2) w = 2;
                if (x + w > 238) w = 238 - x;
                y = p == FL_DRUMS ? y0 + 13 - 2 * DROW[e->note & 15] :
                    p == FL_CHORDS ? y0 + 13 - (e->note & 15) * 11 / 15 : y0 + 13 - (e->note - lo) * 11 / (hi - lo);
                fill(x, y, w, 2, T->rec && e->take == T->take && !T->fresh ? FL_COL_WHITE : col);
            }
            if (FL.edit && sel && FL.edit_i >= 0 && FL.edit_i < T->n) {     /* the note being edited, marked */
                const fl_ev *e = &T->ev[FL.edit_i];
                int x = 6 + (int)((int32_t)e->at * 232 / len), w, y;
                w = p == FL_DRUMS ? 3 : (int)((int32_t)(e->len ? e->len : 120) * 232 / len);
                if (w < 3) w = 3;
                if (x + w > 238) w = 238 - x;
                y = p == FL_DRUMS ? y0 + 13 - 2 * DROW[e->note & 15] :
                    p == FL_CHORDS ? y0 + 13 - (e->note & 15) * 11 / 15 : y0 + 13 - (e->note - lo) * 11 / (hi - lo);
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
        text_mid(120, 43, "TAP SEQ: THE OTHER ONE, WITH A FILL", FL_COL_LINE, 1);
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
        text_right(W - 6, 43, FL.in_key ? "LIT KEYS FIT THE CHORD" : "PIANO KEYS", FL_COL_LINE, 1);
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
        break;
    case FL_BAND_STAGE:
        if (FL.setup) {
            h = mix(h, FL.setup_row); h = mix(h, FL.key); h = mix(h, FL.scale); h = mix(h, FL.in_key); h = mix(h, FL.quant); h = mix(h, FL.loop_len);
            h = mix(h, FL.meter); h = mix(h, msg_live() && FL.msg == FL_MSG_NOMETER);
            h = mix(h, FL.countin); h = mix(h, FL.click); h = mix(h, FL.click_lvl); h = mix(h, FL.lat_ms);
            break;
        }
        if (FL.fx_held | FL.fx_latch)
            return frame;                /* the picture tears: every frame differs */
        for (i = 0; i < NSPARK; i++)
            if (sp[i].life)
                return frame;            /* something flies */
        h = mix(h, FL.part); h = mix(h, FL.rec); h = mix(h, FL.run); h = mix(h, FL.rec && FL.run == 1 ? now >> 7 : 0);
        h = mix(h, (uint32_t)fl_seq_countin()); h = mix(h, beat_glow); h = mix(h, beat_glow ? beats : 0);
        h = mix(h, FL.chord_on); h = mix(h, pop < 4 ? pop : 4); h = mix(h, FL.prog); h = mix(h, (uint32_t)FL.prog_step);
        h = mix(h, FL.mods_latch); h = mix(h, FL.key); h = mix(h, FL.scale);
        for (i = 0; i < 10 && FL.chord.name[i]; i++)
            h = mix(h, (uint8_t)FL.chord.name[i]);
        if (msg_live()) {
            char buf[24];
            const char *m = fl_seq_msg_text(buf);
            while (*m)
                h = mix(h, (uint8_t)*m++);
        }
        for (p = 0; p < FL_NPART; p++) {
            h = mix(h, look[p].st); h = mix(h, look[p].jump); h = mix(h, look[p].mood); h = mix(h, (uint32_t)look[p].dx);
            h = mix(h, hatch[p] > 12); h = mix(h, FL.tr[p].mute); h = mix(h, (uint32_t)plays(p)); h = mix(h, FL.tr[p].bars != 0);
            h = mix(h, (uint32_t)look[p].tint); h = mix(h, look[p].ghost); h = mix(h, look[p].trail); h = mix(h, look[p].tier);
        }
        h = mix(h, (uint32_t)scene()); h = mix(h, scene() ? beats : 0);
        break;
    case FL_BAND_LANES:
        h = mix(h, FL.fx_layer); h = mix(h, FL.setup); h = mix(h, FL.fx_focus);
        if (FL.fx_layer || FL.fx_focus) {
            h = mix(h, FL.fx_held); h = mix(h, FL.fx_latch);
            for (i = 0; i < FL_NFXKEY; i++) {
                h = mix(h, FL.fx_slot[i].type); h = mix(h, FL.fx_slot[i].v[0]);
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
        h = mix(h, FL.fx_focus); h = mix(h, FL.seq_held); h = mix(h, FL.edit);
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
        for (i = 0; i < 4; i++) {
            h = mix(h, (uint32_t)(fl_eng_knob_now(FL.part, i) * 48.0f + 0.5f));
            h = mix(h, FL.level[i]);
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
