/* FMLOOP for the VIBE FM: the TAPE. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * K3 tapped: armed; it records from the next bar line (from a stop the song starts and one bar is counted in);
 * tapped again it closes at the next bar line and plays round, in whole bars, as the note loops do; then each tap
 * switches adding a layer on and off. Held a second: the last layer is taken back; with none to take back the TAPE is
 * wiped; held once more, what was wiped is there again. With SHIFT: muted. K3 acts when it comes up (so that
 * K3 held with the knobs sets the levels without a tap), but a tap that went down before a bar line and came up
 * just after it (a tenth of a second at most) counts at that line: the take starts there, or the loop closes there.
 *
 * Where the sound is: the engine makes 44.1 kHz in chunks of 32 frames; fl_vibe_tape is called in each chunk after the
 * four parts, so the TAPE goes through the room, the echo and the punch-in effects. IN 1 comes at the host's rate: it
 * is kept in a ring and read at the engine's rate through a windowed sinc, a fixed dh frames late (so that what a
 * chunk needs has always come). What is played in was played to what was heard: it is written TP.lrt + dh host frames
 * and the engine's own delay (FL_ENG_LATE) earlier than it came, so a layer lands where it was played.
 *
 * Where the loop is (2.10.1): the song's ticks since its start say it, in every chunk. A loop knows its length in ticks,
 * so it turns at the song's tempo now over the tempo it was taken at, and that tempo is the one a DAW or a clock gives
 * with its fraction (before, the whole number on the screen: at 97.5 BPM the loop slid 50 ms out of time in ten seconds
 * and jumped back). What is left of a drift is closed by the speed within a second or two, nine cents at most; more than
 * 15 ms away (a start, a DAW's playhead moved) it goes to its place at once, with a crossfade.
 * The loop is read through a windowed sinc too, and a layer is written the same way, for each cell of the tape the
 * moment it passed: at another tempo than the take's a layer had holes, a sixth of its samples at 20 % faster. */
#include "vibe.h"
#include "fl_seq.h"
#include "tape.h"

void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);

tape_t TP;

#define SR 44100
#define TMAX (SR * 150)                 /* two and a half minutes */
#define XF 256                          /* the loop's seam: a crossfade this long; a jump's, and a layer's two ends */
#define TQ 16384.0f                     /* 1.0 on the tape: half of what fits, so that layers have room to add up */
#define IHN 32768u
#define FPT (SR / 16.0)                 /* frames a tick lasts, times the tempo: 60 / FL_PPQ of a second */

/* the file (tape.fl): this, and the loop's sound after it */
typedef struct {
    uint32_t magic, sum;
    int32_t len, ticks, from;           /* the loop's length in frames and in ticks, and the tick since the song's start
                                            that its first frame belongs to (0 .. ticks - 1) */
    uint8_t bars, level, mon, kind, mute, seam, none[2];     /* seam: the two ends are one already */
    uint32_t more;                      /* 0 */
} tape_file;
typedef char tape_file_size[sizeof(tape_file) == 32 ? 1 : -1];
#define MAGIC 0x31504154u               /* "TAP1" */
static struct {
    tape_file h;
    int16_t t[TMAX + XF + 64];
} F;
#define T F.t
static int16_t U[TMAX];                 /* what the last layer was laid over, cell by cell */

static float IH[IHN];
static uint64_t ih_n, ef;               /* host frames that have come in; the engine's next frame */
static int pass, dh = 160;
static double bstep = 1.0, c0;
static float KI[513][32], KT[513][32];  /* the sincs that read IN 1 (at the host's rate) and the tape */

/* the song's place */
static int run_was, skip;
static int32_t tick_was, bar_was, bar_len;
static int64_t sbar, S;                 /* ticks since the song's start: its last bar line, and now */
static uint64_t chunk_e0, bar_e0;
static int bar_ok;                      /* (bar_e0 is the last bar line of the song as it runs now) */
static uint32_t new_ms;
/* the first take */
static uint64_t rec_e0;
static double rec_bpm;                  /* the tempo it was begun at */
static int tail;                        /* closed, and its last frames are still coming in */
static int64_t tail_end;
/* the loop */
static int32_t Ln, Lt;                  /* its length, frames and ticks */
static int64_t S0;                      /* the tick its first frame belongs to */
static int kept;                        /* wiped, and K3 held brings it back: its bars */
static double pos, rate = 1.0, off;     /* the playhead; how fast it goes; how far it is from its place, smoothed */
static float gate, g;                   /* the way in and out (PLAY, STOP), and the level */
static float OLD[XF];                   /* what the playhead's old place would play on: a jump's crossfade */
static int old_n;
/* the layer */
static int dub;                         /* it is being written (until it has faded out) */
static int64_t dub_left;                /* tapped off: what was played before the tap is still coming in for so long */
static float dg;
static int64_t lap, wl, u0;             /* the laps so far in frames; the last cell written; the layer's first cell */
static int32_t un;                      /* and how many cells it covers, one lap at most (0: nothing to take back) */
static int w_ok;                        /* (wl counts from the playhead as it goes now) */
static int32_t back_at, back_n;         /* a layer being taken back: the cells still to go through */

static double dsin(double x)
{
    const double PI = 3.14159265358979323846;
    double x2, t, r;
    int k;
    x -= 2.0 * PI * (double)(int64_t)(x / (2.0 * PI));
    if (x > PI) x -= 2.0 * PI;
    if (x < -PI) x += 2.0 * PI;
    if (x > PI / 2) x = PI - x;
    if (x < -PI / 2) x = -PI - x;
    x2 = x * x;
    t = r = x;
    for (k = 1; k < 12; k++) {
        t *= -x2 / (double)((2 * k) * (2 * k + 1));
        r += t;
    }
    return r;
}
static void sinc(float k[513][32], double fc)       /* 32 taps, Blackman's window, 512 places between two samples */
{
    const double PI = 3.14159265358979323846;
    int p, m;
    for (p = 0; p <= 512; p++) {
        double f = (double)p / 512.0, sum = 0.0, h[32];
        for (m = 0; m < 32; m++) {
            double t = (double)(m - 15) - f, x = 2.0 * fc * t;
            double s = x > -1e-9 && x < 1e-9 ? 1.0 : dsin(PI * x) / (PI * x);
            double w = t <= -16.0 || t >= 16.0 ? 0.0 : 0.42 + 0.5 * dsin(PI * t / 16.0 + PI / 2) + 0.08 * dsin(PI * t / 8.0 + PI / 2);
            h[m] = s * w;
            sum += h[m];
        }
        for (m = 0; m < 32; m++)
            k[p][m] = (float)(h[m] / sum);
    }
}
static tape_file was;                   /* what the file says (no file: the TAPE's home), and the sound's count then */
static uint32_t was_ver;
void tape_init(float host_sr, double step, double c, int ps)
{
    memset(&TP, 0, sizeof TP);          /* (a host may start it anew where it is: at another rate) */
    TP.level = TAPE_LEVEL_HOME;
    TP.mon = TAPE_MON_HOME;
    memset(&was, 0, sizeof was);
    was.magic = MAGIC;
    was.level = 128;
    was.mon = 160;
    memset(IH, 0, sizeof IH);
    ih_n = ef = 0;
    run_was = skip = bar_ok = tail = kept = Ln = Lt = 0;
    dub = un = back_n = old_n = 0;
    gate = g = 0.0f;
    new_ms = was_ver = 0;
    pass = ps;
    bstep = step;
    c0 = c;
    dh = (int)(48.0 / step) + 24;       /* (the engine is up to a chunk and the converter's half ahead of the block) */
    if (dh < 160)
        dh = 160;
    sinc(KI, 0.478 * (host_sr > 44100.0f ? 44100.0 / host_sr : 1.0));
    sinc(KT, 0.478);
}

void tape_input(const float *in, int frames)
{
    int i;
    float pk = TP.in_peak * 0.9f;
    for (i = 0; i < frames; i++) {
        float x = in ? tape_clean(in[i]) : 0.0f;
        IH[(ih_n + (uint64_t)i) & (IHN - 1u)] = x;
        if (x < 0.0f) x = -x;
        if (x > pk) pk = x;
    }
    ih_n += (uint64_t)frames;
    TP.in_peak = pk;
}
static float in_at(double e)            /* IN 1 at engine frame e (or between two), dh host frames late */
{
    double hf = (e - c0) / bstep - (double)dh, f;
    int64_t i = (int64_t)hf;
    int m;
    float s = 0.0f;
    const float *k;
    if (hf < 16.0 || (int64_t)ih_n - i > (int64_t)IHN - 64 || i + 17 > (int64_t)ih_n)
        return 0.0f;                    /* (before the start, gone from the ring, or not there yet) */
    f = hf - (double)i;
    if (pass && f < 1e-7)               /* (44.1 kHz, the take's own tempo: the sample itself) */
        return IH[(uint64_t)i & (IHN - 1u)];
    k = KI[(int)(f * 512.0 + 0.5)];
    for (m = 0; m < 32; m++)
        s += k[m] * IH[(uint64_t)(i - 15 + m) & (IHN - 1u)];
    return s;
}
static int16_t to16(float x)            /* a cell of the tape, from a value in its own steps */
{
    x = x > 32767.0f ? 32767.0f : x < -32767.0f ? -32767.0f : x;
    return (int16_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
}
static float tape_at(double p)          /* the loop at place p (0 <= p < Ln), its end joined to its start */
{
    int32_t k = (int32_t)p;
    const float *h = KT[(int)((p - (double)k) * 512.0 + 0.5)];
    float s = 0.0f;
    int m;
    if (k >= 15 && k + 17 <= Ln) {
        const int16_t *t = T + k - 15;
        for (m = 0; m < 32; m++)
            s += h[m] * (float)t[m];
    } else
        for (m = 0; m < 32; m++) {
            int32_t i = k - 15 + m;
            s += h[m] * (float)T[i < 0 ? i + Ln : i >= Ln ? i - Ln : i];
        }
    return s * (1.0f / TQ);
}

static double tempo_now(void) { return TP.bpm > 0.0f ? (double)TP.bpm : (double)FL.tempo; }
static int64_t wlag_now(void) { return (int64_t)((double)(dh + TP.lrt) * bstep + 0.5) + FL_ENG_LATE; }
static void says(int what)
{
    TP.says = what;
    TP.says_ms = FL.now_ms;
}

/* the playhead goes elsewhere, or what is under it changes: what it would have played goes on for XF frames and fades */
static void old_on(void)
{
    float o[XF];
    double p = pos;
    int i;
    if (!(gate > 0.0f) || Ln <= 0) {
        old_n = 0;
        return;
    }
    for (i = 0; i < XF; i++) {
        float a = old_n > i ? (float)(old_n - i) * (1.0f / XF) : 0.0f;
        o[i] = tape_at(p) * (1.0f - a) + (a > 0.0f ? OLD[XF - old_n + i] * a : 0.0f);
        p += rate;
        while (p >= (double)Ln)
            p -= (double)Ln;
    }
    memcpy(OLD, o, sizeof OLD);
    old_n = XF;
}
static void go(double to)
{
    old_on();
    pos = to;
    off = 0.0;
    w_ok = 0;                           /* (a layer being written goes on from there) */
}

/* The layer taken back: each cell as it was before. A long loop is not gone through in one block: from the playhead on,
 * 16384 cells a chunk, five hundred times as fast as it moves */
static void back_run(int32_t most)
{
    int32_t a = (int32_t)((u0 % Ln + Ln) % Ln), n = back_n < most ? back_n : most, j;
    for (j = 0; j < n; j++) {
        int32_t i = back_at, o = i - a;
        if (o < 0)
            o += Ln;
        if (o < un)
            T[i] = U[i];
        if (++back_at >= Ln)
            back_at = 0;
    }
    back_n -= n;
    if (!back_n)
        un = 0;
}

static void rec_from(uint64_t e)        /* the first take starts at engine frame e (a bar line) */
{
    TP.state = TAPE_REC;
    TP.bars_so_far = 0;
    rec_e0 = e;
    S0 = sbar;
    rec_bpm = tempo_now();
    kept = tail = 0;                    /* (what was wiped is recorded over) */
    un = back_n = 0;
    dub = 0;
    gate = 0.0f;
}
static void close_loop(uint64_t next)   /* at the bar line bar_e0: the take becomes the loop. next: the frame the engine makes
                                            next (what is played in up to it is on the tape) */
{
    int32_t ticks = (int32_t)(sbar - S0);
    double len = (double)ticks * FPT / rec_bpm, took = (double)(int64_t)(bar_e0 - rec_e0), d = took - len;
    int64_t at;
    if (d > 64.0 + len * 2e-5 || d < -64.0 - len * 2e-5)
        len = took;                     /* (the tempo moved while it was taken: as long as those bars were) */
    TP.bars = TP.bars_so_far;
    Lt = ticks;
    Ln = len > (double)TMAX ? TMAX : (int32_t)(len + 0.5);
    pos = 0.0;
    off = 0.0;
    lap = 0;
    old_n = 0;
    TP.state = TAPE_PLAY;
    tail = 1;                           /* what was played up to the bar line is still coming in */
    tail_end = (int64_t)Ln + XF + 2;
    at = (int64_t)(next - rec_e0) - wlag_now();
    for (at = at < 0 ? 0 : at; at < tail_end + 16; at++)
        T[at] = 0;                      /* (an older take's sound beyond it) */
    TP.ver++;
}
#define GRACE 4410u                     /* a tenth of a second at the engine's rate */
static int late(int held_ms)            /* K3 went down before the last bar line and came up just after it */
{
    uint64_t since = ef - bar_e0;
    return FL.run == 2 && bar_ok && since <= GRACE && since <= (uint64_t)(held_ms > 0 ? held_ms : 0) * 441u / 10u + 64u;
}
static void join(void)                  /* the seam: what went past the loop's end fades out over its start */
{
    int j;
    for (j = 0; j < XF; j++) {
        float a = (float)j / XF;
        T[j] = to16((float)T[j] * a + (float)T[Ln + j] * (1.0f - a));
    }
}
static void wipe(void)
{
    if (TP.state >= TAPE_PLAY)
        kept = TP.bars;
    TP.state = TAPE_EMPTY;
    TP.bars = TP.bars_so_far = 0;
    if (!kept)
        tail = 0;
    TP.ver++;
}
void tape_cmd(int cmd, int held_ms)
{
    switch (cmd) {
    case TAPE_TAP:
        switch (TP.state) {
        case TAPE_EMPTY:
            if (late(held_ms)) {         /* the take from that bar line: what came in since is written at once */
                int64_t w = wlag_now(), at;
                uint64_t e;
                rec_from(bar_e0);
                for (e = bar_e0; e < ef; e++)
                    if ((at = (int64_t)(e - rec_e0) - w) >= 0)
                        T[at] = to16(in_at((double)e) * TQ);
            } else {
                TP.state = TAPE_ARMED;
                skip = FL.run != 2;
            }
            break;
        case TAPE_ARMED: TP.state = TAPE_EMPTY; break;
        case TAPE_REC:
            if (late(held_ms) && TP.bars_so_far > 0) {   /* closed at that bar line: it plays from there */
                close_loop(ef);
                pos = (double)(ef - bar_e0);
            } else
                TP.state = TAPE_CLOSING;
            break;
        case TAPE_PLAY: TP.state = TAPE_DUB; break;
        case TAPE_DUB: TP.state = TAPE_PLAY; break;
        default: break;
        }
        break;
    case TAPE_BACK:                      /* one step back: the last layer, then all of it, then all of it again */
        if (TP.state == TAPE_EMPTY) {
            if (kept) {
                TP.state = TAPE_PLAY;
                TP.bars = kept;
                kept = 0;
                TP.ver++;
                says(TAPE_SAYS_BACK);
            }
        } else if (TP.state >= TAPE_PLAY && un && !back_n) {
            old_on();
            TP.state = TAPE_PLAY;
            dub = 0;
            dg = 0.0f;
            back_at = (int32_t)pos;
            back_n = Ln;
            back_run(16384);
            says(TAPE_SAYS_UNDONE);
            TP.ver++;
        } else
            wipe();
        break;
    default:
        TP.mute = !TP.mute;
        break;
    }
}

static void bar_line(void)
{
    bar_e0 = chunk_e0;
    bar_ok = 1;
    if (TP.state == TAPE_ARMED) {
        if (skip)                        /* (from a stop: the first bar is counted in) */
            skip = 0;
        else
            rec_from(chunk_e0);
    } else if (TP.state == TAPE_REC || TP.state == TAPE_CLOSING) {
        TP.bars_so_far++;
        if (TP.state == TAPE_CLOSING || TP.bars_so_far >= 250 ||        /* (or no room for one bar more) */
            (double)(int64_t)(bar_e0 - rec_e0) + (double)FL.bar * FPT / tempo_now() > (double)TMAX)
            close_loop(chunk_e0);
    }
}
static void place(int start)            /* once a chunk: where the song says the loop is, and the speed that brings it there */
{
    double fpt = (double)Ln / (double)Lt, to, d;
    int64_t s = (S - S0) % Lt;
    if (s < 0)
        s += Lt;
    rate = tempo_now() * (double)Ln / ((double)Lt * FPT);
    to = ((double)s + 0.5) * fpt - 16.0 * rate;      /* (between two ticks; and the song's steps are a chunk apart) */
    d = pos - to;
    if (d > 0.5 * Ln) d -= Ln;
    if (d < -0.5 * Ln) d += Ln;
    if (start || d > 661.5 * rate || d < -661.5 * rate) {
        go(to < 0.0 ? 0.0 : to);
        return;
    }
    off += (d - off) * 0.03;
    d = off * (1.0 / 30870.0);
    rate *= 1.0 - (d > 0.005 ? 0.005 : d < -0.005 ? -0.005 : d);
}
static void layer(double e, int64_t wlag, int on)    /* what came in at engine frame e, added where it was played */
{
    double w = (double)lap + pos - (double)wlag * rate;
    int64_t c = (int64_t)w, c1 = (double)c > w ? c - 1 : c;
    dg += on ? 1.0f / XF : -1.0f / XF;
    if (dg > 1.0f)
        dg = 1.0f;
    if (dg <= 0.0f) {                    /* (faded out: the layer is done) */
        dg = 0.0f;
        dub = 0;
        return;
    }
    if (!w_ok || c1 - wl > 4096 || wl - c1 > 4096) {     /* from here (after a jump: what can be taken back, too) */
        w_ok = 1;
        wl = c1 - 1;
        un = 0;
    }
    for (c = wl + 1; c <= c1; c++) {
        int32_t i = (int32_t)((c % Ln + Ln) % Ln);
        if (!un)
            u0 = c;
        if (c - u0 < Ln) {
            U[i] = T[i];
            un = (int32_t)(c - u0) + 1;
        }
        T[i] = to16((float)T[i] + in_at(e - (w - (double)c) / rate) * dg * TQ);
    }
    if (c1 > wl)
        wl = c1;
}

void fl_vibe_tape(float *l, float *r, float *verb_in, int n);
void fl_vibe_tape(float *l, float *r, float *verb_in, int n)
{
    int i, run = FL.run == 2, start = 0, on, wrote;
    int64_t wlag = wlag_now();
    float pk = TP.peak * 0.93f, want_g = TP.mute ? 0.0f : TP.level * TP.level * 1.6f;
    (void)verb_in;
    chunk_e0 = ef;
    ef += (uint64_t)n;
    if (FL.msg == FL_MSG_NEW && FL.msg_ms != new_ms) {   /* RETURN held: a new song, and it has no TAPE */
        new_ms = FL.msg_ms;
        wipe();
    }
    if (back_n)
        back_run(16384);
    if (run) {                          /* the song's place; a bar line: its start, a bar's start, a section's top */
        int32_t bi = FL.tick / FL.bar, in = FL.tick - bi * FL.bar;
        start = !run_was;
        if (start) {
            sbar = 0;
            bar_line();
        } else if (bi != bar_was || FL.tick < tick_was) {
            sbar += bar_len;
            bar_line();
        }
        S = sbar + in;
        bar_len = FL.bar;
        bar_was = bi;
        tick_was = FL.tick;
    } else if (run_was) {               /* the song stopped: a first take is lost, a layer ends, an armed TAPE waits */
        bar_ok = 0;
        if (TP.state == TAPE_REC || TP.state == TAPE_CLOSING) {
            TP.state = TAPE_EMPTY;
            TP.bars_so_far = 0;
        } else if (TP.state == TAPE_DUB)
            TP.state = TAPE_PLAY;
        else if (TP.state == TAPE_ARMED)
            skip = 1;
    }
    run_was = run;
    on = run && TP.state >= TAPE_PLAY && Ln > 0;
    if (on)
        place(start);
    if (on && TP.state == TAPE_DUB && !dub && !tail) {   /* a layer begins */
        if (back_n)
            back_run(back_n);
        dub = 1;
        dg = 0.0f;
        w_ok = 0;
        un = 0;
    }
    wrote = dub;
    for (i = 0; i < n; i++) {
        uint64_t e = chunk_e0 + (uint64_t)i;
        if (TP.state == TAPE_REC || TP.state == TAPE_CLOSING || tail) {      /* the first take, written as it came */
            int64_t at = (int64_t)(e - rec_e0) - wlag;
            if (at >= 0 && at < (int64_t)(sizeof T / sizeof T[0]))
                T[at] = to16(in_at((double)e) * TQ);
            if (tail && at >= tail_end) {   /* all of it is in */
                join();
                tail = 0;
                TP.ver++;
            }
        }
        g += (want_g - g) * 0.002f;
        if (on)                         /* (in within 1.5 ms, out within 9) */
            gate = gate < 1.0f - 1.0f / 64 ? gate + 1.0f / 64 : 1.0f;
        else
            gate = gate > 1.0f / 400 ? gate - 1.0f / 400 : 0.0f;
        if (gate > 0.0f) {
            float y = tape_at(pos);
            if (old_n) {
                float a = (float)old_n * (1.0f / XF);
                y = y * (1.0f - a) + OLD[XF - old_n] * a;
                old_n--;
            }
            y *= g * gate;
            l[i] += y;
            r[i] += y;
            y = y < 0.0f ? -y : y;
            if (y > pk) pk = y;
            if (dub) {
                if (TP.state == TAPE_DUB)
                    dub_left = wlag;
                else if (dub_left > 0)
                    dub_left--;
                layer((double)e, wlag, on && dub_left > 0);
            }
            pos += rate;
            while (pos >= (double)Ln) {
                pos -= (double)Ln;
                lap += Ln;
            }
        }
    }
    if (!(gate > 0.0f)) {
        dub = 0;
        dg = 0.0f;
        old_n = 0;
    }
    TP.peak = pk;
    TP.pos01 = on ? (float)(pos / (double)Ln) : 0.0f;
    if (wrote)
        TP.ver++;
}

/* ================================================================================ kept with the song (tape.fl) === */
static uint32_t sum_of(const int16_t *t, int32_t n)
{
    uint32_t s = 0x9E3779B9u;
    int32_t i;
    for (i = 0; i < n; i++)
        s += (uint32_t)(uint16_t)t[i] * ((uint32_t)i * 2u + 1u);
    return s;
}
int tape_store(int now)
{
    const uint8_t *a = (const uint8_t *)&was, *b;
    tape_file h;
    int32_t n = 0;
    int i;
    if (!now && (tail || dub || back_n))
        return 0;
    memset(&h, 0, sizeof h);
    h.magic = MAGIC;
    h.sum = was.sum;                    /* (its sound is the same as long as ver says so) */
    h.level = (uint8_t)(TP.level * 160.0f + 0.5f);      /* (a knob's step is 5) */
    h.mon = (uint8_t)(TP.mon * 160.0f + 0.5f);
    h.kind = (uint8_t)TP.kind;
    h.mute = TP.mute != 0;
    if (TP.state >= TAPE_PLAY && Ln > 0) {
        h.len = Ln;
        h.ticks = Lt;
        h.from = (int32_t)((S0 % Lt + Lt) % Lt);
        h.bars = (uint8_t)TP.bars;
        h.seam = !tail;
        n = tail ? Ln + XF + 2 : Ln;
    }
    if (TP.ver == was_ver && !tail) {
        for (i = 0, b = (const uint8_t *)&h; i < (int)sizeof h && a[i] == b[i]; i++)
            ;
        if (i == (int)sizeof h)
            return 1;
    }
    if (back_n)
        back_run(back_n);
    h.sum = sum_of(T, n);
    F.h = h;
    if (vibe_store_write("tape.fl", &F, (int)sizeof h + n * 2) != 0) {
        says(TAPE_SAYS_NOROOM);
        return 1;
    }
    was = h;
    was_ver = TP.ver;
    return 2;
}
void tape_load(void)
{
    int bytes = vibe_store_read("tape.fl", &F, (int)sizeof F);
    const tape_file h = F.h;
    int32_t n;
    double bpm;
    if (bytes < (int)sizeof h || h.magic != MAGIC || h.level > 160 || h.mon > 160 || h.kind > 2)
        return;
    TP.level = (float)h.level * (1.0f / 160.0f);
    TP.mon = (float)h.mon * (1.0f / 160.0f);
    TP.kind = h.kind;
    TP.mute = h.mute != 0;
    if (h.len < SR / 4 || h.len > TMAX || !h.bars || h.ticks < FL_PPQ || h.ticks > 250 * 16 * FL_PPQ || h.from < 0 || h.from >= h.ticks)
        return;
    bpm = (double)h.ticks * FPT / (double)h.len;
    n = h.seam ? h.len : h.len + XF + 2;
    if (bpm < 30.0 || bpm > 300.0 || bytes < (int)sizeof h + n * 2 || h.sum != sum_of(T, n))
        return;
    Ln = h.len;
    Lt = h.ticks;
    S0 = h.from;
    if (!h.seam)                        /* (saved while its last frames came in: its ends joined now) */
        join();
    TP.bars = h.bars;
    TP.state = TAPE_PLAY;
    was = h;
}
