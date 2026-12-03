/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOPTRON FM-1 edition - the chip voice (it runs in the audio interrupt).
 * Copyright (C) 2026 Evan (ewlusky)
 *
 * The voice of LOOPTRON for VIBE FM in whole numbers: pulse waves at 12.5, 25 and 50 % (band-limited where they
 * jump), the 32-step triangle, a 15-bit noise register (long and metal), two 4-bit wave tables, a 16-step volume
 * envelope, glide between legato notes, a vibrato that comes in late, arpeggios at 60 steps a second, a pitch sweep,
 * and twelve drums made of a falling triangle and a burst of noise.
 *
 * A PART is three voices and the keys that hold them. There are five: one for each of the four tracks (the loop
 * plays it) and one for the keys (what you play now, with the sound of the selected track). A sound that plays one
 * note at a time (every sound but the pads and bells) keeps one voice and one stack of held keys for each of three
 * layers of a loop, so a second and a third layer on a track do not cut the first. The pads, the bells and the
 * drums share the three voices.
 *
 * Every LT_TICK frames (0.7 ms) a voice works out its envelope and its pitch; in between the oscillator runs with a
 * gain that moves in a straight line, so a step of the envelope never clicks. */
#pragma once

#define LT_TICK 32u                              /* frames a control step */
#define LT_NV 3u                                 /* voices a part */
#define LT_NPART 5u                              /* the four tracks and the keys */
#define LT_LIVE 4u                               /* the part of the keys */

enum { W_P12, W_P25, W_P50, W_TRI, W_NOISE, W_METAL, W_WAVEA, W_WAVEB, W_DRUMS, W_COUNT };
enum { ARP_OFF, ARP_HELD, ARP_MAJ, ARP_MIN, ARP_OCT, ARP_FIFTH, ARP_COUNT };
/* a sound: sixteen values, in the order of the knobs of the pages SOUND, ENV, ARP and VIBRATO */
enum { SN_WAVE, SN_GLIDE, SN_SWEEP, SN_ECHO, SN_ATK, SN_DEC, SN_SUS, SN_REL, SN_ARP, SN_ARPSPD, SN_OCT, SN_X1,
       SN_VDLY, SN_VDEP, SN_VRATE, SN_PRESET, SN_N };
enum { ST_OFF, ST_ATK, ST_DEC, ST_SUS, ST_REL, ST_DRUM, ST_DIE };

/* the main loop writes, the interrupt reads */
static volatile uint8_t lt_snd[4][SN_N];         /* the sound of each track */
static volatile uint8_t lt_level[4];             /* its level, 0..100 */

typedef struct {
    uint8_t stage, gate, note, vel, kind, metal, drum, pad_;   /* kind: 0 a note, 1 a drum */
    uint32_t ph, inc, nph, ninc, lfsr, age, t, vph;            /* t: control steps since the note began */
    int32_t pitch, target;                       /* semitones, Q12 */
    int32_t env;                                 /* 0..32768 */
    int32_t g, gs, ng, ngs;                      /* the gain now (x256) and its step a frame; the same for a drum's noise */
    int32_t tenv, nenv, tk, nk, p0, p1, swt;     /* a drum: levels (Q22), decay factors (Q16), the tone's fall, its steps */
} lt_voice;

typedef struct {
    lt_voice v[LT_NV];
    uint8_t held[LT_NV][8], nheld[LT_NV], arp_i[LT_NV];        /* keys held, in the order they went down: a stack a layer */
    uint32_t arp_cnt[LT_NV];
    uint32_t age, active;
    uint32_t src;                                /* whose sound and level it has: a track, 0..3 */
    int32_t bend, mod;                           /* the keys only: pitch bend (Q12 semitones), the mod wheel 0..127 */
} lt_part;
static lt_part lt_pt[LT_NPART];

static inline int32_t lt_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t lt_inc_of(int32_t pt)            /* a pitch (MIDI semitones, Q12) as the phase a frame */
{
    uint32_t n, k, o, f, a, inc;
    if (pt < 0) pt = 0;
    if (pt > 131 * 4096) pt = 131 * 4096;
    n = (uint32_t)pt >> 12; f = (uint32_t)pt & 4095u; o = n / 12u; k = n % 12u;
    a = LT_INC[k];
    inc = (a + (uint32_t)(((uint64_t)(LT_INC[k + 1u] - a) * f) >> 12)) >> (10u - o);
    return inc > 1932735283u ? 1932735283u : inc;   /* (at most 0.45 of a turn a frame) */
}

static int lt_mono(const volatile uint8_t *s)    /* one note at a time? (everything but a wave table without an arpeggio) */
{
    uint32_t w = s[SN_WAVE];
    return !((w == W_WAVEA || w == W_WAVEB) && s[SN_ARP] == ARP_OFF);
}

static void lt_voice_start(lt_part *p, lt_voice *v, uint32_t note, uint32_t vel)
{
    v->note = (uint8_t)note; v->gate = 1; v->stage = ST_ATK; v->vel = (uint8_t)vel; v->kind = 0;
    v->t = 0; v->vph = 0; v->age = ++p->age;
    v->target = (int32_t)note * 4096; v->pitch = v->target;
    v->ng = 0; v->ngs = 0;
    if (!v->lfsr) v->lfsr = 1;
}

static void lt_drum_start(lt_part *p, uint32_t note, uint32_t vel)
{
    uint32_t dn = note % 12u, i, pick = LT_NV;
    const lt_drum_t *d = &LT_DRUM[dn];
    int32_t oct = (int32_t)(note / 12u) - 4;     /* the octave tunes the drums a little */
    lt_voice *v;
    for (i = 0; i < LT_NV; i++) {                /* the same drum again takes its own voice; a closed hat chokes an open one */
        const lt_voice *u = &p->v[i];
        if (u->stage && u->kind && (u->drum == dn || (u->drum == 10u && (dn == 6u || dn == 8u)))) { pick = i; break; }
    }
    if (pick == LT_NV)
        for (i = 0, pick = 0; i < LT_NV; i++) {
            if (!p->v[i].stage) { pick = i; break; }
            if (p->v[i].age < p->v[pick].age) pick = i;
        }
    v = &p->v[pick];
    v->kind = 1; v->drum = (uint8_t)dn; v->stage = ST_DRUM; v->gate = 0; v->vel = (uint8_t)vel; v->note = (uint8_t)note;
    v->t = 0; v->age = ++p->age;
    v->p0 = ((int32_t)d->p0 + oct * 3) * 4096; v->p1 = ((int32_t)d->p1 + oct * 3) * 4096; v->swt = d->swt;
    v->tenv = d->tone; v->nenv = d->noise; v->tk = d->tk; v->nk = d->nk; v->metal = d->metal;
    v->ph = 0; v->nph = 0;
    if (!v->lfsr) v->lfsr = 0x4321u;
}

/* a key goes down on a part. slot: the layer's voice and stack, for a sound that plays one note at a time */
static void lt_part_on(lt_part *p, uint32_t slot, uint32_t note, uint32_t vel)
{
    const volatile uint8_t *s = lt_snd[p->src & 3u];
    uint32_t i, k, n, pick;
    lt_voice *v;
    note &= 127u; slot %= LT_NV;
    if (s[SN_WAVE] == W_DRUMS || !lt_mono(s)) p->nheld[0] = p->nheld[1] = p->nheld[2] = 0;   /* (no stacks there) */
    if (s[SN_WAVE] == W_DRUMS) { lt_drum_start(p, note, vel); return; }
    if (lt_mono(s)) {
        uint8_t *h = p->held[slot];
        n = p->nheld[slot];
        if (n > 8u) n = 8u;
        for (i = 0; i < n; i++)
            if (h[i] == note) { for (k = i; k + 1u < n; k++) h[k] = h[k + 1u]; n--; break; }
        if (n >= 8u) { for (k = 0; k < 7u; k++) h[k] = h[k + 1u]; n = 7u; }
        h[n++] = (uint8_t)note;
        p->nheld[slot] = (uint8_t)n;
        v = &p->v[slot];
        if (n > 1u && v->gate && v->stage >= ST_ATK && v->stage <= ST_SUS && !v->kind) {
            /* legato: it glides there, and the vibrato starts again (as the old games do) */
            v->target = (int32_t)note * 4096; v->note = (uint8_t)note; v->t = 0; v->vph = 0; v->vel = (uint8_t)vel;
            if (!s[SN_GLIDE]) v->pitch = v->target;
            if (s[SN_ARP] != ARP_OFF) p->arp_cnt[slot] = 0;
        } else {
            lt_voice_start(p, v, note, vel);
            p->arp_i[slot] = 0; p->arp_cnt[slot] = 0;
        }
        return;
    }
    pick = LT_NV;
    for (i = 0; i < LT_NV; i++)                  /* the same note again: the voice that has it */
        if (p->v[i].stage && !p->v[i].kind && p->v[i].note == note) { pick = i; break; }
    if (pick == LT_NV)
        for (i = 0, pick = 0; i < LT_NV; i++) {
            if (!p->v[i].stage) { pick = i; break; }
            if (p->v[i].age < p->v[pick].age) pick = i;
        }
    lt_voice_start(p, &p->v[pick], note, vel);
}

static void lt_part_off(lt_part *p, uint32_t slot, uint32_t note)
{
    const volatile uint8_t *s = lt_snd[p->src & 3u];
    uint32_t i, k, n;
    lt_voice *v;
    note &= 127u; slot %= LT_NV;
    if (s[SN_WAVE] == W_DRUMS) return;
    if (lt_mono(s)) {
        uint8_t *h = p->held[slot];
        n = p->nheld[slot];
        if (n > 8u) n = 8u;
        for (i = 0; i < n; i++)
            if (h[i] == note) { for (k = i; k + 1u < n; k++) h[k] = h[k + 1u]; n--; break; }
        p->nheld[slot] = (uint8_t)n;
        v = &p->v[slot];
        if (n > 0u) {                            /* another key is still down: back to the one pressed last */
            if (v->note != h[n - 1u] && s[SN_ARP] == ARP_OFF && v->gate) {
                v->note = h[n - 1u]; v->target = (int32_t)v->note * 4096; v->t = 0; v->vph = 0;
                if (!s[SN_GLIDE]) v->pitch = v->target;
            }
        } else if (v->gate) { v->gate = 0; if (v->stage && v->stage <= ST_SUS) v->stage = ST_REL; }
        return;
    }
    for (i = 0; i < LT_NV; i++) {
        v = &p->v[i];
        if (v->note == note && v->gate) { v->gate = 0; if (v->stage && v->stage <= ST_SUS) v->stage = ST_REL; }
    }
}

static void lt_part_all_off(lt_part *p)          /* every key up: the notes die away as their sound says (drums ring out) */
{
    uint32_t i;
    for (i = 0; i < LT_NV; i++) {
        lt_voice *v = &p->v[i];
        p->nheld[i] = 0;
        v->gate = 0;
        if (v->stage && v->stage <= ST_SUS) v->stage = ST_REL;
    }
}

/* ---- a control step */
typedef struct {
    uint32_t w, mono, arp, arpspd, vinc;
    int32_t amp, ainc, sus, dk, rk, gk, vdly, vdep, sweep, level;
} lt_sp;
static const int16_t LT_AMP[W_COUNT] = {8000, 8400, 7560, 13500, 8100, 8100, 7200, 7200, 8100};
static const uint8_t LT_ARP_IV[ARP_COUNT][4] = {{0, 0, 0, 0}, {0, 4, 7, 4}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 12, 0, 12}, {0, 7, 12, 7}};
static const uint8_t LT_ARP_IVN[ARP_COUNT] = {1, 3, 4, 4, 2, 3};

static void lt_sp_get(const lt_part *p, lt_sp *sp)   /* what the sound's knobs mean, for this step */
{
    const volatile uint8_t *s = lt_snd[p->src & 3u];
    uint32_t v;
    sp->w = s[SN_WAVE] < W_COUNT ? s[SN_WAVE] : (uint32_t)W_P50;
    sp->arp = s[SN_ARP] < ARP_COUNT ? s[SN_ARP] : (uint32_t)ARP_OFF;
    sp->mono = !((sp->w == W_WAVEA || sp->w == W_WAVEB) && sp->arp == ARP_OFF);
    v = s[SN_ARPSPD]; sp->arpspd = v < 1u ? 1u : v > 8u ? 8u : v;
    v = s[SN_ATK]; sp->ainc = v ? (int32_t)(2378u / v) : 32768;                 /* ATTACK: v / 100 seconds */
    v = s[SN_SUS]; sp->sus = (int32_t)(v > 100u ? 100u : v) * 32768 / 100;
    v = s[SN_DEC]; sp->dk = LT_KDEC[v > 100u ? 100u : v];
    v = s[SN_REL]; sp->rk = LT_KDEC[v > 100u ? 100u : v];
    v = s[SN_GLIDE]; sp->gk = LT_KGLD[v > 100u ? 100u : v];
    sp->vdly = (int32_t)s[SN_VDLY] * 441 / 32;                                  /* v / 100 seconds, in steps */
    sp->vdep = (int32_t)s[SN_VDEP] * 4096 / 100 + p->mod * 26;                  /* a semitone at 100; the wheel adds 0.8 */
    sp->vinc = (uint32_t)s[SN_VRATE] * 311653u;                                 /* tenths of a hertz */
    sp->sweep = s[SN_SWEEP] > 48u ? 48 : (int32_t)s[SN_SWEEP];
    sp->level = lt_level[p->src & 3u] > 100u ? 100 : (int32_t)lt_level[p->src & 3u];
    sp->amp = LT_AMP[sp->w];
}

static int lt_tick_tone(lt_part *p, uint32_t slot, lt_voice *v, const lt_sp *sp)   /* 1: it ends with this step */
{
    int32_t d, pt, gt;
    uint32_t envq, velq;
    int end = 0;
    /* one note at a time: a voice sounds for the keys of its stack (the sound may have been another when it began) */
    if (sp->mono && v->gate && !p->nheld[slot]) { v->gate = 0; if (v->stage <= ST_SUS) v->stage = ST_REL; }
    switch (v->stage) {
    case ST_ATK:
        v->env += sp->ainc;
        if (v->env >= 32768) { v->env = 32768; v->stage = ST_DEC; }
        break;
    case ST_DEC:
        d = ((v->env - sp->sus) * sp->dk) / 65536;
        v->env = sp->sus + d;
        if (d < 33 && d > -33) { v->env = sp->sus; v->stage = ST_SUS; }
        break;
    case ST_SUS: v->env = sp->sus; break;
    default: v->env = (v->env * sp->rk) / 65536; break;
    }
    if (v->stage >= ST_DEC && v->env < 66 && (v->stage == ST_REL || sp->sus < 66)) end = 1;
    envq = ((uint32_t)v->env * 15u + 16384u) >> 15;                             /* sixteen steps, as the old sound chips */
    velq = ((4445u + 65u * v->vel) * 15u + 6350u) / 12700u;
    gt = end ? 0 : sp->amp * (int32_t)(envq * velq) / 225 * sp->level * 64 / 25;
    v->gs = (gt - v->g) / (int32_t)LT_TICK;

    /* the pitch: the arpeggio or the glide, then the late vibrato, the sweep, the bend */
    if (sp->arp != ARP_OFF && sp->mono) {
        if (v->gate) {
            uint32_t n = p->nheld[slot], note, a, b;
            if (n > 8u) n = 8u;
            p->arp_cnt[slot] += 2853u;           /* 60 steps a second, divided by the speed */
            if (p->arp_cnt[slot] >= sp->arpspd << 16) {
                p->arp_cnt[slot] -= sp->arpspd << 16;
                if (++p->arp_i[slot] >= 240u) p->arp_i[slot] = 0;
            }
            if (sp->arp == ARP_HELD && n > 1u) { /* the keys that are held, upwards */
                uint8_t o[8];
                for (a = 0; a < n; a++) o[a] = p->held[slot][a];
                for (a = 1; a < n; a++)
                    for (b = a; b > 0u && o[b] < o[b - 1u]; b--) { uint8_t x = o[b]; o[b] = o[b - 1u]; o[b - 1u] = x; }
                note = o[p->arp_i[slot] % n];
            } else note = ((uint32_t)v->target >> 12) + LT_ARP_IV[sp->arp][p->arp_i[slot] % LT_ARP_IVN[sp->arp]];
            v->pitch = (int32_t)note * 4096;
        }
        pt = v->pitch;
    } else {
        d = v->pitch - v->target;
        if (d) {
            d = sp->gk ? (int32_t)(((int64_t)d * sp->gk) >> 16) : 0;
            v->pitch = v->target + d;
        }
        pt = v->pitch;
    }
    if (sp->vdep) {
        int32_t tt = (int32_t)v->t - sp->vdly, ramp = tt <= 0 ? 0 : tt >= 207 ? 256 : tt * 256 / 207;
        v->vph += sp->vinc;
        if (ramp) {
            uint32_t i = v->vph >> 26, f = (v->vph >> 18) & 255u;
            int32_t s0 = LT_SIN[i], sv = s0 + ((LT_SIN[i + 1u] - s0) * (int32_t)f) / 256;
            pt += (sp->vdep * ramp / 256) * sv / 32768;
        }
    }
    if (sp->sweep && v->t < 207u) {              /* it starts that many semitones up and falls in 0.15 s */
        int32_t k = 256 - (int32_t)v->t * 256 / 207;
        pt += sp->sweep * k * k / 16;
    }
    pt += p->bend;
    v->inc = lt_inc_of(pt);
    v->ninc = (v->inc >> 12) > 65536u ? 65536u : v->inc >> 12;
    if (v->t < 0x7FFFFFFFu) v->t++;
    return end;
}

static int lt_tick_drum(lt_voice *v, int32_t level)
{
    int32_t f, u, pn, vg, gt, ngt;
    int end = 0;
    if (v->swt <= 0 || v->t >= (uint32_t)v->swt) f = 4096;
    else { u = 4096 - (int32_t)(v->t * 4096u / (uint32_t)v->swt); f = 4096 - u * u / 4096; }
    pn = v->p0 + (int32_t)(((int64_t)(v->p1 - v->p0) * f) >> 12);
    v->inc = lt_inc_of(pn);
    v->ninc = v->metal ? 58982u : 29491u;        /* the noise register steps 0.9 or 0.45 times a frame */
    vg = 8100 * (5080 + 60 * (int32_t)v->vel) / 12700;
    gt = (v->tenv / 128) * vg / 32768 * level * 64 / 25;
    ngt = (v->nenv / 128) * vg / 32768 * level * 64 / 25;
    v->tenv = (int32_t)(((int64_t)v->tenv * v->tk) >> 16);
    v->nenv = (int32_t)(((int64_t)v->nenv * v->nk) >> 16);
    if (v->t < 0x7FFFFFFFu) v->t++;
    if (v->tenv < 2100 && v->nenv < 2100) { gt = 0; ngt = 0; end = 1; }
    v->gs = (gt - v->g) / (int32_t)LT_TICK;
    v->ngs = (ngt - v->ng) / (int32_t)LT_TICK;
    return end;
}

/* ---- the oscillators: LT_TICK frames each, added to out */
static void lt_r_pulse(lt_voice *v, int32_t *out, uint32_t duty)
{
    uint32_t ph = v->ph, inc = v->inc, top = 0u - inc, is = inc >> 12, i;
    int32_t g = v->g, gs = v->gs;
    /* high for `duty` of the turn, low for the rest, and no offset: a narrow pulse stands high and sits low */
    int32_t lo = -(int32_t)(((uint64_t)65534u * duty) >> 32), hi = 65534 + lo;
    if (!is) is = 1u;
    for (i = 0; i < LT_TICK; i++) {
        int32_t y = ph < duty ? hi : lo, t;
        uint32_t q = ph - duty;
        /* where it jumps, the two frames around the jump are bent to meet it (polyBLEP): no aliasing whistle */
        if (ph < inc) { t = (int32_t)(((ph >> 12) << 12) / is); y += (2 * t - t * t / 4096 - 4096) * 8; }
        else if (ph >= top) { t = (int32_t)((((0u - ph) >> 12) << 12) / is); y += (t * t / 4096 - 2 * t + 4096) * 8; }
        if (q < inc) { t = (int32_t)(((q >> 12) << 12) / is); y -= (2 * t - t * t / 4096 - 4096) * 8; }
        else if (q >= top) { t = (int32_t)((((0u - q) >> 12) << 12) / is); y -= (t * t / 4096 - 2 * t + 4096) * 8; }
        out[i] += (y * (g >> 8)) >> 15;
        g += gs; ph += inc;
    }
    v->ph = ph; v->g = g;
}

static void lt_r_tri(lt_voice *v, int32_t *out)  /* the 2A03's triangle: 32 steps */
{
    uint32_t ph = v->ph, inc = v->inc, i;
    int32_t g = v->g, gs = v->gs;
    for (i = 0; i < LT_TICK; i++) {
        uint32_t s = ph >> 27;
        int32_t y = (int32_t)(s < 16u ? 15u - s : s - 16u) * 2 - 15;
        out[i] += (y * 2184 * (g >> 8)) >> 15;
        g += gs; ph += inc;
    }
    v->ph = ph; v->g = g;
}

static void lt_r_wave(lt_voice *v, int32_t *out, const int8_t *tab)
{
    uint32_t ph = v->ph, inc = v->inc, i;
    int32_t g = v->g, gs = v->gs;
    for (i = 0; i < LT_TICK; i++) {
        out[i] += ((int32_t)tab[ph >> 27] * 2184 * (g >> 8)) >> 15;
        g += gs; ph += inc;
    }
    v->ph = ph; v->g = g;
}

static void lt_r_noise(lt_voice *v, int32_t *out, uint32_t tap)
{
    uint32_t nph = v->nph, ninc = v->ninc, l = v->lfsr, i;
    int32_t g = v->g, gs = v->gs;
    for (i = 0; i < LT_TICK; i++) {
        int32_t a = g >> 8;
        nph += ninc;
        if (nph >= 65536u) { nph -= 65536u; l = (l >> 1) | (((l ^ (l >> tap)) & 1u) << 14); }
        out[i] += l & 1u ? a : -a;
        g += gs;
    }
    v->nph = nph; v->lfsr = l; v->g = g;
}

static void lt_r_drum(lt_voice *v, int32_t *out) /* a triangle that falls and a burst of noise */
{
    uint32_t ph = v->ph, inc = v->inc, nph = v->nph, ninc = v->ninc, l = v->lfsr, tap = v->metal ? 6u : 1u, i;
    int32_t g = v->g, gs = v->gs, ng = v->ng, ngs = v->ngs;
    for (i = 0; i < LT_TICK; i++) {
        uint32_t s = ph >> 27;
        int32_t y = (int32_t)(s < 16u ? 15u - s : s - 16u) * 2 - 15, a = ng >> 8;
        nph += ninc;
        if (nph >= 65536u) { nph -= 65536u; l = (l >> 1) | (((l ^ (l >> tap)) & 1u) << 14); }
        out[i] += ((y * 2184 * (g >> 8)) >> 15) + (l & 1u ? a : -a);
        g += gs; ng += ngs; ph += inc;
    }
    v->ph = ph; v->nph = nph; v->lfsr = l; v->g = g; v->ng = ng;
}

/* a part for LT_TICK frames, added to out. Returns how many of its voices sounded */
static uint32_t lt_part_render(lt_part *p, int32_t *out)
{
    lt_sp sp;
    uint32_t i, n = 0;
    for (i = 0; i < LT_NV; i++) if (p->v[i].stage) break;
    if (i == LT_NV) { p->active = 0; return 0; }
    lt_sp_get(p, &sp);
    for (i = 0; i < LT_NV; i++) {
        lt_voice *v = &p->v[i];
        int end;
        if (!v->stage) continue;
        n++;
        /* the sound was changed under it (a drum that is no drum any more, or the other way): it fades in one step */
        if (v->stage != ST_DIE && (v->kind != 0u) != (sp.w == W_DRUMS)) v->stage = ST_DIE;
        if (v->stage == ST_DIE) { v->gs = -(v->g / (int32_t)LT_TICK); v->ngs = -(v->ng / (int32_t)LT_TICK); end = 1; }
        else if (v->kind) end = lt_tick_drum(v, sp.level);
        else end = lt_tick_tone(p, i, v, &sp);
        if (v->kind) lt_r_drum(v, out);
        else
            switch (sp.w) {
            case W_P12: lt_r_pulse(v, out, 536870912u); break;
            case W_P25: lt_r_pulse(v, out, 1073741824u); break;
            case W_TRI: lt_r_tri(v, out); break;
            case W_NOISE: lt_r_noise(v, out, 1u); break;
            case W_METAL: lt_r_noise(v, out, 6u); break;
            case W_WAVEA: lt_r_wave(v, out, LT_WAVE_A); break;
            case W_WAVEB: lt_r_wave(v, out, LT_WAVE_B); break;
            default: lt_r_pulse(v, out, 2147483648u); break;
            }
        if (end) { v->stage = ST_OFF; v->gate = 0; v->g = 0; v->ng = 0; v->env = 0; }
    }
    p->active = n;
    return n;
}
