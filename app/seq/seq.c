/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer; see seq.h for the model.
 *
 * Time. Every timer is a count of samples left in Q8 (a 24.8 fixed point: the fraction keeps the
 * tempo exact across steps, X0X's trick), counted down by seq_advance and due when under SEQ_DUE. NEVER
 * means no event. The sixteenth timer is the master: it drives the metronome, the count-in, the bar
 * (scene cues, the song) and the punch fills; the tracks run their own step timers from the same
 * tempo, so they stay in phase with it. A track's step fires on its grid plus an offset (the groove
 * and the step's nudge); the offset is folded into the time to the next step, as X0X folds swing,
 * so no event needs a look-ahead.
 *
 * Keys. The main loop's keys (seq_key and friends, the punch keys too) go into a small ring and are
 * played inside the interrupt at the next seq_advance, so the players, the brain, the punch state
 * and the recording all run in one context and the sink is only ever called from the interrupt.
 *
 * Components. A step's two components both run; the three skips gate the trigger, the step's locks or
 * the step's other component by the pass count. The step's condition (a chance, A:B) and its skip trigger
 * decide whether the step happens at all, its jump included; a jump back or stay starts a new pass. The components in force on a step are resolved once
 * when the step is reached (tr->act) and reused by its pulse repeats and ratchets.
 *
 * Locks. A lane's value at a step is sent before the step's notes; it lasts until the next step that plays
 * without a lock of its own on the lane, which gets the knob back (LOCK_NONE): a lock is its step's (and the
 * empty steps' after it). With shape > 0 the lane is a line instead: the value holds until the lane's next
 * locked step and moves toward it across the gap, flat for (100 - shape) % of the gap, then a straight line
 * (a pattern start does not restore the knob then). The knob gets its lane back too when the track leaves the
 * pattern, and when the transport stops.
 *
 * Grooves. The project's type (seq.groove_type) picks a timing table (ticks a sixteenth) and a
 * velocity table over the bar's sixteenths; a pattern's signed amount scales them (a negative amount
 * mirrors the timing: early instead of late, narrow instead of wide). The random types roll each hit
 * within their table's range.
 *
 * Throws (punch-in FX) that change the sequence run here (mute, stutter, repeat, fade, the fills, octave,
 * chop and ring); the engine gets the union of held and sequenced FX through the sink (and seq_punch_mask per
 * track) and does the rest (wobble, pan). */
#include "seq.h"
#include "chords.h"
#include "../diag.h"

#define NEVER 0xFFFFFFFFu
/* due: an event fires when its timer is under SEQ_DUE, so the events of the next few samples fire together at the
 * first one's sample, up to SEQ_NEAR samples early (a timer's successor still counts from its exact time: the carry is
 * the whole remainder). One stretch for them all, not one each (the steps, the sixteenth and a note's off often fall a
 * sample or two apart: each stretch costs the render ~6 % of a block on the FM-1) */
#ifndef SEQ_NEAR
#define SEQ_NEAR 8u
#endif
#define SEQ_DUE (SEQ_NEAR << 8)
#define TAG_KEY 0x100u                /* live keys: TAG_KEY | note */
#define TAG_ARP 0x200u
#define ARP_ARMED 0xFFFFu          /* player_t arp_first */
#define TAG_PLAYER 0x300u             /* maestro / hold: TAG_PLAYER | note */
#define TAG_FILL 0x400u               /* punch fills: TAG_FILL | note */
#define TAG_SCALE 0x600u              /* the conductor's scale, heard (seq_scale_key): TAG_SCALE | note */
#define TAG_STEP (1u << 16)            /* steps: TAG_STEP | step * 16 + note index + ratchet * 1024 */
#define TAG_CHORD (1u << 17)           /* on a step's tag: a note of the conductor's chord, on HEAR's track (chord_plays) */
#define FILL_VEL 100
#define RAMP_MAX 8                    /* lock lanes ramping at once, per track */
#define ECHO_DECAY 179                /* the echo loop's velocity each pass, Q8 (x 0.7) */

/* a track scale in half sixteenths: TS_HALF .. TS_16 */
static const uint8_t TS_HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};
static const uint8_t SC_VEL[9] = {4, 8, 16, 32, 64, 100, 112, 127, 0};
/* grooves: for each type a timing offset in ticks (PPS = 24 a sixteenth, late when positive) and a velocity
 * offset for each sixteenth of the bar (0-based: 0 = beat 1, 2 = its "and", 4 = beat 2 ...), at the full amount
 * (99). For the types in GROOVE_RND_T / GROOVE_RND_V the table entry is a range: the hit rolls a value in -x..x.
 * Swing at +50 puts the upbeats a quarter sixteenth late (the old swing 75 %); at +99 half a sixteenth. */
/* every row repeats every 8 sixteenths (except stretch's timing: -2 on 4, +4 on 12) */
static const int8_t GROOVE_T[NGROOVE][8] = {
    {0, 12, 0, 12, 0, 12, 0, 12},        /* swing: every upbeat */
    {0, 6, 0, 4, 0, 6, 0, 4},            /* lilt: lighter */
    {0, 0, 8, 0, 0, 0, -4, 0},           /* weave: the "and" of 1 and 3 late, of 2 and 4 early */
    {0, 0, 0, 0, -2, 0, 0, 0},           /* stretch: 2 a touch early, 4 (+4, six == 12) later */
    {4, 6, 4, 6, 4, 6, 4, 6},            /* drunk: random, every beat */
    {2, 3, 2, 3, 2, 3, 2, 3},            /* jitter: a subtle random wobble */
    {0, 1, 1, 1, 0, 1, 1, 1},            /* accent: subtle off grid */
    {0, 1, 0, 1, 2, 1, 0, 1},            /* lazy: 2 and 4 laid back */
    {0, -2, 5, -2, 0, -2, 5, -2},        /* push pull: the "e" pushed, the "and" pulled */
    {5, 5, 5, 5, 5, 5, 5, 5},            /* sway: random push and pull */
    {0, 4, 0, 4, 0, 4, 0, 4},            /* swell: a subtle swing */
};
static const int8_t GROOVE_V[NGROOVE][8] = {
    {0},                                 /* swing: velocity unchanged */
    {4, 4, 4, 4, 4, 4, 4, 4},            /* lilt: variable */
    {0, 0, 6, 0, 0, 0, -6, 0},           /* weave: the late ones over, the early ones under */
    {0, 0, 0, 0, 10, 0, 0, 0},           /* stretch: 2 and 4 louder */
    {20, 20, 20, 20, 20, 20, 20, 20},    /* drunk: aggressive random */
    {24, 24, 24, 24, 24, 24, 24, 24},    /* jitter: a wide random range */
    {20, -6, -6, -6, 10, -6, -6, -6},    /* accent: the key beats */
    {-10, -16, -10, -16, -10, -16, -10, -16}, /* lazy: low */
    {16, 16, 16, 16, 16, 16, 16, 16},    /* push pull: high random variation */
    {8, 8, 8, 8, 8, 8, 8, 8},            /* sway: some random variation */
    {-20, -7, 7, 20, -20, -7, 7, 20},    /* swell: ramps across the beat */
};
#define GROOVE_RND_T ((1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_SWAY))
#define GROOVE_RND_V ((1u << GR_LILT) | (1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_PUSHPULL) | (1u << GR_SWAY))
static const int8_t SIN32[32] = {0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
                                 0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25};
/* the arp's speeds: the period in sixteenths as NUM / DEN */
static const uint8_t ARP_NUM[NARPSPD] = {6, 4, 3, 8, 2, 3, 4, 1, 2, 1, 1, 1},
                     ARP_DEN[NARPSPD] = {1, 1, 1, 3, 1, 2, 3, 1, 3, 2, 3, 4};

NAMES(PUNCH_NAME, NPUNCH, "mute", "stutter", "repeat", "fade", "build", "floor", "jumble",
                          "warble", "pan", "octave", "chop", "ring");
/* an octave's keys in chromatic order (F F# G G# A A# B C C# D D# E) to their effect */
static const uint8_t KEY2PX[12] = {PX_MUTE, PX_WARBLE, PX_STUTTER, PX_PAN, PX_REPEAT, PX_OCTAVE, PX_ECHO,
                                   PX_BUILD, PX_CHOP, PX_FLOOR, PX_RING, PX_JUMBLE};
NAMES(BS_NAME, NBS, "major", "minor", "dorian", "mixolyd", "lydian", "phrygian", "harm min",
                    "penta", "penta min", "chrom");
const uint16_t BRAIN_SCALE[NBS] = {
    0x0AB5, /* major      C D E F G A B  */
    0x05AD, /* minor      C D Eb F G Ab Bb */
    0x06AD, /* dorian     C D Eb F G A Bb */
    0x06B5, /* mixolydian C D E F G A Bb */
    0x0AD5, /* lydian     C D E F# G A B */
    0x05AB, /* phrygian   C Db Eb F G Ab Bb */
    0x09AD, /* harm minor C D Eb F G Ab B */
    0x0295, /* penta      C D E G A */
    0x04A9, /* penta min  C Eb F G Bb */
    0x0FFF, /* chromatic */
};

int punch_of_key(int key)
{
    if (key < 0 || key >= 24)
        return -1;
    return KEY2PX[key % 12] + (key >= 12 ? PX_MEL : 0);
}

int punch_key_of(int fx)
{
    int k;
    if (!PX_VALID(fx))
        return -1;
    for (k = 0; k < 12; k++)
        if (KEY2PX[k] == (fx & 15))
            return k + (fx >= PX_MEL ? 12 : 0);
    return -1;
}

/* ------------------------------------------------------------- scales --- */
static int mask_len(uint16_t m)
{
    int n = 0;
    while (m) {
        n += m & 1u;
        m >>= 1;
    }
    return n;
}

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
/* a division by 12 out of line (the scales', every few notes): a compiler that makes it a 64-bit multiply (the open
 * pi32v2 LLVM does; JieLi's divides) must not inline that among 16-bit loads (the scale masks): felucca-bsp
 * docs/CPU.md, a register now and then a bit off */
static __attribute__((noinline)) int mod12(int x) { return (x % 12 + 12) % 12; }
static __attribute__((noinline)) int fdiv12(int x) { return floor_div(x, 12); }

/* the note's degree (octave * scale length + index) from the key's tonic, snapping a note outside the
 * scale to the nearest scale note (ties go down) */
static int note_to_deg(int note, int key, uint16_t mask)
{
    int pc = mod12(note - key), d, idx = 0, i, oct;
    if (!(mask >> pc & 1u)) {
        for (d = 1; d < 12; d++) {
            if (mask >> mod12(pc - d) & 1u) {
                note -= d;
                break;
            }
            if (mask >> mod12(pc + d) & 1u) {
                note += d;
                break;
            }
        }
        pc = mod12(note - key);
    }
    for (i = 0; i < pc; i++)
        idx += mask >> i & 1u;
    oct = fdiv12(note - key);
    return oct * mask_len(mask) + idx;
}

static int deg_to_note(int deg, int key, uint16_t mask)
{
    int len = mask_len(mask), oct = floor_div(deg, len), idx = deg - oct * len, pc = 0, i;
    for (i = 0; i < 12; i++)
        if (mask >> i & 1u) {
            if (idx == 0) {
                pc = i;
                break;
            }
            idx--;
        }
    return key + oct * 12 + pc;
}

static int clamp_note(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }
static uint16_t scale_mask(int scale) { return BRAIN_SCALE[scale >= 0 && scale < NBS ? scale : BS_CHROMATIC]; }
static int in_scale(int note, int key, uint16_t mask) { return mask >> mod12(note - key) & 1u; }

int scale_step(int note, int key, int scale, int steps)
{
    uint16_t mask = scale_mask(scale);
    key = mod12(key);
    return clamp_note(deg_to_note(note_to_deg(note, key, mask) + steps, key, mask));
}

int scale_snap(int note, int key, int scale) { return scale_step(note, key, scale, 0); }

int brain_shift(int note, int key, int scale, int degree, int mode, int snap)
{
    uint16_t mask;
    int d0;
    if (mode == 0)
        return note;
    if (mode == 1) {                          /* diatonic: by the scale's steps. A note off the scale keeps its
                                               * distance from its scale note (C# in C major, +1: D#), so what is
                                               * played is what sounds at degree 0; the conductor's SNAP puts it in the
                                               * scale instead (C# -> C, +1: D; issue #49) */
        int in = scale_snap(note, key, scale);
        return snap ? scale_step(in, key, scale, degree) : clamp_note(scale_step(in, key, scale, degree) + note - in);
    }
    if (degree == 0)
        return note;
    mask = scale_mask(scale);
    key = mod12(key);
    d0 = note_to_deg(60 + key, key, mask);    /* transpose only: the degree's distance from the tonic, in semitones */
    return clamp_note(note + deg_to_note(d0 + degree, key, mask) - deg_to_note(d0, key, mask));
}

/* ------------------------------------------------------------ helpers --- */
static uint32_t rng_next(uint32_t *r)
{
    uint32_t x = *r ? *r : 1;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *r = x;
}

static void midi(const seq_sink_t *o, uint8_t st, uint8_t d1, uint8_t d2)
{
    if (o->midi)
        o->midi(o->ctx, st, d1, d2);
}

/* the scene playing has no pattern for track t ("-" on Arrange): the track stands still, nothing underneath */
static int trk_off(const seq_t *s, int t) { return t < NTRK && s->P->scene[s->scene % NSCENE].pat[t] == PAT_NONE; }
static tpat_t *tpat(const seq_t *s, int t) { return &s->P->pat[t][s->ppat[t] < NPATT ? s->ppat[t] : 0]; }
static int pat_len(const tpat_t *p) { return tp_len(p) < 1 ? 1 : tp_len(p) > NSTEP ? NSTEP : tp_len(p); }
/* the pattern's loop (a crop of it: pat_loop): its steps, and the one after p (wrapping at the loop's end) */
static int loop_len(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return e - f;
}
static int loop_after(const tpat_t *p, int pos, int *wrapped)
{
    int f, e, n = pos + 1;
    pat_loop(p, &f, &e);
    if (n >= e || n < f) {
        n = f;
        if (wrapped)
            *wrapped = 1;
    }
    return n;
}
static int loop_before(const tpat_t *p, int pos)   /* the step before pos in the loop (wrapping at its start) */
{
    int f, e;
    pat_loop(p, &f, &e);
    return pos <= f || pos >= e ? e - 1 : pos - 1;
}
/* the step after pos as the pattern's direction has it (#76; pattern.h DIR_*): reverse, ping-pong and random from the
 * track's count of steps since it started (tr->nstep), so a direction turned on halfway plays where it would be had it
 * been on all along: reverse from the loop's last step down, ping-pong up and back (each end once), random any step;
 * forward steps on as ever (jumps, a loop moved), and from the count when it comes back from another. *wrapped: a pass
 * done. dir_start: the first step */
static int dir_after(seq_t *s, int t, const tpat_t *tp, int pos, int *wrapped, int commit)
{
    seq_trk_t *tr = &s->t[t];
    const int d = (int)TP_DIR(tp);
    int f, e, n, len;
    uint32_t k, c;
    if (d == DIR_FWD && tr->dir_was == DIR_FWD)
        return loop_after(tp, pos, wrapped);
    if (commit)
        tr->dir_was = (uint8_t)d;
    pat_loop(tp, &f, &e);
    len = e - f;
    k = tr->nstep + 1u;               /* (this step's count: nstep counts the steps played before it) */
    if (len < 2) {
        if (wrapped)
            *wrapped = 1;
        return f;
    }
    c = k % (uint32_t)len;
    if (d == DIR_PING) {
        const uint32_t per = 2u * (uint32_t)len - 2u;
        c = k % per;
        n = c < (uint32_t)len ? f + (int)c : f + (int)(per - c);
    } else if (d == DIR_RAND)
        n = f + (int)(commit ? rng_next(&tr->rng) % (uint32_t)len : 0u);
    else
        n = d == DIR_REV ? e - 1 - (int)c : f + (int)c;
    if (wrapped && !c)
        *wrapped = 1;
    return n;
}
static int dir_start(const seq_t *s, int t)       /* where a track starts: reverse at its loop's last step */
{
    int f, e;
    pat_loop(tpat(s, t), &f, &e);
    return TP_DIR(tpat(s, t)) == DIR_REV ? e - 1 : f;
}
static int loop_from(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return f;
}
static int step_kind(const seq_t *s, int t) { return t == AUX_PUNCH ? WK_FX : t < NTRK && s->par[t][TP_ENGINE] == EG_DRUMLINE ? WK_KIT : WK_MEL; }
/* the step the track plays at p: its own, or (weaving) its pattern crossed with the one it weaves with */
static const step_t *weave_at(seq_t *s, int t, const tpat_t *tp, int p)
{
    seq_trk_t *tr = &s->t[t];
    int f = s->wv_from[t] - 1, wp = s->wv_pat[t] % NPATT;
    tr->wv_on = 0;
    if (!((s->wv_live | s->wv_rec | s->wv_always) >> t & 1u) || f < 0 || f >= NSEQT || (f == t && wp == s->ppat[t]))
        return pat_st(s->P, tp, p);
    tr->wv_on = 1;
    weave_step(s->P, tp, step_kind(s, t), &s->P->pat[f][wp], step_kind(s, f), s->wv_rule[t] % NWV,
               (uint32_t)tr->pass * (uint32_t)loop_len(tp) + (uint32_t)(p > loop_from(tp) ? p - loop_from(tp) : 0), &tr->wv_st);
    return &tr->wv_st;
}
static int is_drum(const seq_t *s, int t) { return t < NTRK && s->par[t][TP_ENGINE] == EG_DRUMLINE; }
static int is_slice(const seq_t *s, int t) { return t < NTRK && s->par[t][TP_ENGINE] == EG_SLICE; }
/* a percussive track for the throws: the kit, or a synth track in the drums group (Play 2's GROUP; a slice track's
 * default: a break's parts). It plays notes (a slice track's pick slices) but takes the drums' throws: their octave
 * (the engine raises its pitch: a note moved would pick another slice), the drum fills (a slice track's on its own
 * slices: fill_slices) */
int seq_is_perc(const seq_t *s, int t)   /* (asked for every track in every block) */
{
    int e, g;
    if (t >= NTRK)
        return 0;
    e = s->par[t][TP_ENGINE];
    g = s->t[t].perc;
    return e == EG_DRUMLINE || g == 1 || (g != 2 && e == EG_SLICE);
}
static int is_perc(const seq_t *s, int t) { return seq_is_perc(s, t); }
static int ts_halves(const tpat_t *p) { return TS_HALVES[TP_SC(p) < NTS ? TP_SC(p) : TS_1]; }
static int bar_steps(const seq_t *s, const tpat_t *p)   /* a bar in a sixteenth's steps (another scale: 16, a page's) */
{
    return ts_halves(p) == 2 ? (int)METER_SIX[meter_of(s->P->song.meter)] : 16;
}

float seq_tempo(const seq_t *s) { return s->ext ? s->ext_bpm : s->bpm; }
#define TICKS(s) ((s)->ext && !(s)->pll)   /* a clock followed, its loop not yet holding: each tick steps the tracks */

/* samples per sixteenth, Q8 (a clock's loop: six of its ticks) */
static uint32_t six_q8(const seq_t *s)
{
    float bpm = seq_tempo(s), q;
    if (s->ext && s->pll)
        return 6u * s->pll_p;
    if (bpm < 20.0f)
        bpm = 20.0f;
    if (bpm > 300.0f)
        bpm = 300.0f;
    q = (float)SEQ_FS * 60.0f / bpm / 4.0f;
    return (uint32_t)(q * 256.0f);
}

uint32_t seq_step_q8(const seq_t *s, int trk)
{
    int sc = trk >= 0 && trk < NSEQT ? TP_SC(tpat(s, trk)) : TS_1;
    if (sc >= NTS)
        sc = TS_1;
    return six_q8(s) / 2u * TS_HALVES[sc];
}

int seq_bar_step(const seq_t *s) { return s->bar16; }

/* ------------------------------------------------------- the clock's loop --- */
/* MIDI clock in through a loop of its own (docs/superpowers/2026-12-18-midi-clock-pll.md): a tick clock whose period
 * is the mean of the last PLL_N intervals, nudged an eighth of the way to each tick that comes in (half a tick off or
 * more: onto it). Once it holds, the steps run on their timers at its tempo, as on the FM-1's own clock, and each tick
 * moves the whole sequencer onto it (slew): steady where ticks come unevenly (USB's frames, Bluetooth's connection
 * events), a step's offset can be early, the engine can run a block ahead, and SYNC can put the steps before the
 * clock. Until it holds (a clock's first ticks), each tick steps the tracks (TICKS) */
#define PLL_N 24u
#define PLL_READY 6u                  /* intervals before the loop holds */
#define PLL_KP 3                      /* the nudge: 1/8 of the error */

static inline __attribute__((always_inline)) uint32_t less_q8(uint32_t v, uint32_t dq) { return v == NEVER ? v : v > dq ? v - dq : 0; }
/* one of the two count() found, as it stands now: seq_advance lets the time since then add up in run_q8 */
static uint32_t timer_now(const seq_t *s, uint32_t v) { return less_q8(v, s->run_q8); }

/* how far the steps are ahead of the loop's last tick (samples Q8; < 0 behind) */
static int32_t pll_err(const seq_t *s)
{
    int32_t d = (int32_t)(6u * s->pll_six - s->pll_r);   /* (ticks: the sequencer's sixteenth past the tick's place) */
    if (d > 1000)
        d = 1000;
    if (d < -1000)
        d = -1000;
    return d * (int32_t)s->pll_p - (int32_t)s->six_to_next - (int32_t)(s->pll_now - s->pll_phi) - s->sync_q8;
}

/* the transport starts (or a take's first key): its first step on the clock's next tick, the downbeat (one in
 * already, since the start was asked: that one's) */
static void pll_start(seq_t *s)
{
    int32_t w;
    int t;
    s->pll_six = 0;
    s->pll_slew = 0;
    s->pll_go = 1;
    if (TICKS(s) || !s->ext) {
        s->pll_tk = 0;
        return;
    }
    if (s->pll_tk) {                  /* (Start and its first tick in the same frame: that tick was the downbeat) */
        s->pll_go = 0;
        s->pll_r = s->pll_tk - 1u;
        w = (int32_t)(s->pll_phi - s->pll_r * s->pll_p - s->pll_now) - s->sync_q8;
    } else
        w = (int32_t)(s->pll_phi + s->pll_p - s->pll_now) - s->sync_q8;
    s->pll_tk = 0;
    if (w <= 0)                       /* (its time gone: now, and the next tick moves the rest onto it) */
        return;
    if (s->six_to_next != NEVER)
        s->six_to_next += (uint32_t)w;
    for (t = 0; t < NSEQT; t++)
        if (s->t[t].to_next != NEVER)
            s->t[t].to_next += (uint32_t)w;
}

/* a tick in, at the sound's time (in_lead before the sequencer's); returns the samples since the last */
static uint32_t pll_tick(seq_t *s)
{
    const uint32_t a = s->pll_now - s->in_lead, d = (a - s->pll_last) >> 8;
    s->pll_last = a;
    if (!s->pll_on || d >= SEQ_FS / 2u) {   /* a new clock (or one back after a gap): from this tick */
        s->pll_on = 1;
        s->pll_n = s->pll_i = 0;
        s->pll_sum = 0;
        s->pll_phi = a;
        s->pll = 0;
        return SEQ_FS;
    }
    if (!s->pll_n) {
        s->pll_phi = a;
        s->pll_p = d << 8;
    } else {
        const uint32_t pred = s->pll_phi + s->pll_p;
        const int32_t e = (int32_t)(a - pred);
        s->pll_phi = (e > 0 ? e : -e) > (int32_t)(s->pll_p >> 1) ? a : pred + (uint32_t)(e >> PLL_KP);
    }
    if (s->pll_n == PLL_N)
        s->pll_sum -= s->pll_d[s->pll_i];
    else
        s->pll_n++;
    s->pll_d[s->pll_i] = (uint16_t)d;
    s->pll_sum += d;
    s->pll_i = (uint8_t)((s->pll_i + 1u) % PLL_N);
    s->pll_p = (s->pll_sum << 8) / s->pll_n;
    if (s->pll && s->playing && !s->rec_wait && s->six_to_next != NEVER) {   /* the steps onto it */
        s->pll_r = s->pll_go ? 0u : s->pll_r + 1u;
        s->pll_go = 0;
        s->pll_slew = pll_err(s);
    }
    return d;
}

/* the loop holds: the tracks waiting for ticks go on timers (from the tick just in, at the steps' places) */
static void pll_lock(seq_t *s)
{
    const uint32_t P = s->pll_p;
    int t;
    s->pll = 1;
    s->pll_go = 0;
    s->pll_slew = 0;
    if (!s->playing || s->rec_wait)
        return;
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        if (tr->to_next == NEVER && !tr->none && !s->count_in) {
            int32_t at = (int32_t)((uint32_t)(3 * ts_halves(tpat(s, t)) - tr->ext_ticks) * P) + tr->off_q8;
            tr->to_next = at > 0 ? (uint32_t)at : 0u;
        }
    }
    if (s->six_to_next == NEVER)
        s->six_to_next = (6u - (s->ext_six < 6u ? s->ext_six : 5u)) * P;
    s->pll_r = 6u * s->pll_six - (s->six_to_next + P / 2u) / P;
}
uint32_t seq_bar_six(const patterns_t *P) { return METER_SIX[meter_of(P->song.meter)]; }
static uint32_t bar_now(const seq_t *s) { return seq_bar_six(s->P); }

/* ----------------------------------------------------------- punch-in --- */
int punch_group_of(const seq_t *s, int trk) { return is_perc(s, trk) ? 0 : 1; }
static int grp_oct(const seq_t *s, int t) { return is_perc(s, t) ? 0 : PX_MEL; }

/* a punch-in effect in force on track t: sequenced ones reach the whole group, held ones the group or
 * the track they are aimed at */
static int fx_look(const seq_t *s, int t, int px)
{
    int bit;
    uint32_t b;
    if (t >= NTRK)
        return 0;
    bit = px + grp_oct(s, t);
    b = 1u << bit;
    if (s->punch_seq & b)
        return 1;
    if (!(s->punch_keys & b))
        return 0;
    return s->punch_tgt[bit] == 0xFF || s->punch_tgt[bit] == t;
}
static int fx_on(const seq_t *s, int t, int px) { return (s->punch_keys | s->punch_seq) && fx_look(s, t, px); }   /* (mostly none) */

/* all twelve at once (fx_look's rules, the group's octave looked up once) */
uint32_t seq_punch_look(const seq_t *s, int t)
{
    int oct, tgt;
    uint32_t m, k;
    if (t < 0 || t >= NTRK)
        return 0;
    oct = grp_oct(s, t);
    m = s->punch_seq >> oct & ((1u << NPUNCH) - 1u);
    for (k = s->punch_keys >> oct & ((1u << NPUNCH) - 1u) & ~m; k; k &= k - 1u) {
        tgt = s->punch_tgt[oct + __builtin_ctz(k)];
        if (tgt == 0xFF || tgt == t)
            m |= k & (0u - k);
    }
    return m;
}

static int punch_muted(const seq_t *s, int t) { return fx_on(s, t, PX_MUTE); }
/* track t's steps make no sound now: the scene mutes it, the mute throw, or the song's cut before a slot */
static int trk_quiet(const seq_t *s, int t) { return (s->mute >> t & 1u) || punch_muted(s, t) || (s->cut && t < NTRK); }

/* the sixteenth of the bar a step of track t falls on (its scale), or -1 between sixteenths */
static int step_six(const tpat_t *p, int step)
{
    int h = ts_halves(p) * step;
    return (h & 1) ? -1 : (h >> 1) & 15;
}

/* ------------------------------------------------------------- grooves --- */
static int groove_amount(const tpat_t *tp)
{
    int a = tp->groove;
    return a < -99 ? -99 : a > 99 ? 99 : a;
}

static int groove_roll(seq_t *s, int t, int range)   /* -range .. range */
{
    if (range <= 0)
        return 0;
    return (int)(rng_next(&s->t[t].rng) % (uint32_t)(2 * range + 1)) - range;
}

/* the step's timing offset, Q8: the groove's ticks on its sixteenth scaled by the pattern's amount, plus its nudge */
static int32_t step_off(seq_t *s, int t, const tpat_t *tp, int p, uint32_t L)
{
    const step_t *st = pat_st(s->P, tp, p);
    int32_t off = (int32_t)(L / PPS) * st->nudge;
    int six, amt, g = s->groove_type < NGROOVE ? s->groove_type : 0, tk;
    if (ts_halves(tp) == 1)
        off /= 2;                     /* a half-sixteenth step: a full nudge would swallow it */
    six = step_six(tp, p);
    amt = groove_amount(tp);
    if (six < 0 || !amt)
        return off;
    tk = g == GR_STRETCH && six == 12 ? 4 : GROOVE_T[g][six & 7];
    if (GROOVE_RND_T >> g & 1u)
        tk = groove_roll(s, t, tk);
    off += (int32_t)(six_q8(s) / PPS) * tk * amt / 99;
    return off;
}

static int groove_vel(seq_t *s, int t, int p, int vel)
{
    const tpat_t *tp = tpat(s, t);
    int six = step_six(tp, p), amt = groove_amount(tp), g = s->groove_type < NGROOVE ? s->groove_type : 0, v;
    if (six >= 0 && amt) {
        v = GROOVE_V[g][six & 7];
        if (GROOVE_RND_V >> g & 1u)
            v = groove_roll(s, t, v);
        vel += v * (amt < 0 ? -amt : amt) / 99;
    }
    return vel < 1 ? 1 : vel > 127 ? 127 : vel;
}

/* ------------------------------------------------------------ MIDI notes --- */
/* a note on out on the track's channel, with MIDI OUT on (NOTES and the track's; a MIDI track's always: its notes
 * sound nowhere else), unless a key from MIDI in (or its player) is playing it: s->quiet */
static void midi_off(seq_t *s, int t, int note, const seq_sink_t *o);
static void midi_on(seq_t *s, int t, int note, int vel, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    int ch;
    if (t >= NTRK || s->quiet ||
        (s->par[t][TP_ENGINE] != EG_MIDI && (!s->send_notes || !(s->par[t][TP_CHAN] & 1u))))
        return;
    ch = tp_midi_ch(s->par[t], t);
    if (ch != s->player[t].sent_ch) {            /* another channel now: what is still on ends on the old one */
        for (int i = 0; i < 128; i++)
            midi_off(s, t, i, o);
        s->player[t].sent_ch = (uint8_t)ch;
    }
    for (int i = 0; i < SEQ_PENDING; i++) {      /* the same note's off pending: it no longer ends the new one */
        seq_off_t *e = &s->t[t].off[i];
        if (e->used && e->kind == OFF_NOTE && e->note == note)
            e->note = OFF_NO_MIDI;               /* (its off still ends the voice; no MIDI off from it) */
    }
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b)                                  /* still on out there (a key, a step, a ratchet): off first, so a
                                                  * receiver hears two notes and each on has its off */
        midi(o, (uint8_t)(0x80 | ch), (uint8_t)note, 0);
    *w |= b;
    midi(o, (uint8_t)(0x90 | ch), (uint8_t)note, (uint8_t)vel);
}

/* its off: if its on went out (whatever MIDI OUT says now: a receiver never keeps a note hanging) */
static void midi_off(seq_t *s, int t, int note, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    if (t >= NTRK)
        return;
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b) {
        *w &= ~b;
        midi(o, (uint8_t)(0x80 | s->player[t].sent_ch), (uint8_t)note, 0);
    }
}

/* --------------------------------------------------------- note offs --- */
static void fire_off(seq_t *s, int t, seq_off_t *e, const seq_sink_t *o)
{
    e->used = 0;
    s->t[t].off_mask &= (uint16_t)~(1u << (e - s->t[t].off));
    switch (e->kind) {
    case OFF_PUNCH:
        s->punch_seq &= ~(1u << e->tag);
        break;
    case OFF_DRUM:
        if (o->drum_off)
            o->drum_off(o->ctx, t, (int)e->note - 1);
        if (e->note >= 1 && e->note <= NDRUM)   /* its MIDI note ends with it (midi_off: if it went out) */
            midi_off(s, t, kit_note0(s->par[t]) + e->note - 1, o);
        break;
    default:
        if (o->note_off)
            o->note_off(o->ctx, t, e->tag);
        if (e->note != OFF_NO_MIDI)
            midi_off(s, t, e->note, o);
        break;
    }
}

static void add_off(seq_t *s, int t, uint32_t tag, int kind, int note, uint32_t at_q8, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    seq_off_t *e = 0, *soon = 0;
    uint32_t m;
    for (m = tr->off_mask; m; m &= m - 1u) {   /* the pending ones (off_mask: their used flags) */
        seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->tag == tag && c->kind == kind) {   /* the same note again: its off moves */
            e = c;
            break;
        }
        if (!soon || c->off_at < soon->off_at)
            soon = c;
    }
    if (!e && (~(uint32_t)tr->off_mask & ((1u << SEQ_PENDING) - 1u)))   /* else the first free one */
        e = &tr->off[__builtin_ctz(~(uint32_t)tr->off_mask)];
    if (!e) {                         /* full: the soonest goes now */
        fire_off(s, t, soon, o);
        e = soon;
    }
    e->off_at = at_q8 < SEQ_DUE ? SEQ_DUE : at_q8;
    e->tag = tag;
    e->kind = (uint8_t)kind;
    e->note = (uint8_t)note;
    e->used = 1;
    tr->off_mask |= (uint16_t)(1u << (e - tr->off));
}

static void cancel_offs(seq_t *s, int t, const seq_sink_t *o)   /* everything pending goes off now */
{
    uint32_t m;
    while ((m = s->t[t].off_mask) != 0u)      /* (lowest first, as they were scanned) */
        fire_off(s, t, &s->t[t].off[__builtin_ctz(m)], o);
}

/* ----------------------------------------------------------- the brain --- */
static int brain_deg(const seq_t *s) { return (int8_t)s->brain_deg; }

static int low_note(const uint8_t *nt, int n)   /* the lowest of n notes (0s skipped), 0 none */
{
    int lo = 0;
    for (int i = 0; i < n; i++)
        if (nt[i] && (!lo || nt[i] < lo))
            lo = nt[i];
    return lo;
}
/* the track the conductor takes its chords from (FOLLOW), -1 none */
static int brain_src(const seq_t *s) { return s->brain_src >= 1 && s->brain_src <= NTRK ? s->brain_src - 1 : -1; }
/* a track follows: routed, and not the track the chords come from (it would move itself) */
static int brain_follows(const seq_t *s, int t) { return t < NTRK && s->par[t][TP_BRAIN] && t != brain_src(s); }

/* ------------------------------------------------------- the chord --- */
/* the active chord is up to SN notes packed in one word, ascending, 0 = none (seq.h brain_chord) */
static int chord_n(uint32_t w)
{
    int n = 0;
    for (int i = 0; i < SN; i++)
        n += (w >> (8 * i) & 0xFFu) != 0u;
    return n;
}
static uint32_t chord_word(const uint8_t *nt, int n)   /* ascending, no duplicates, packed (a write's whole value) */
{
    uint8_t t[SN];
    int m = 0, k = 0;
    uint32_t w = 0;
    for (int i = 0; i < n && m < SN; i++)
        if (nt[i])
            t[m++] = nt[i];
    for (int i = 1; i < m; i++) {
        uint8_t v = t[i];
        int j = i;
        while (j > 0 && t[j - 1] > v)
            t[j] = t[j - 1], j--;
        t[j] = v;
    }
    for (int i = 0; i < m; i++)
        if (!k || t[i] != t[k - 1])
            t[k++] = t[i];
    for (int i = 0; i < k; i++)
        w |= (uint32_t)t[i] << (8 * i);
    return w;
}
/* the chord a single root sets: the root and its third and fifth in the conductor's scale (a diatonic triad) */
static void brain_chord_of_root(seq_t *s, int root)
{
    uint8_t t[3];
    if (root < 1 || root > 127) {
        s->brain_chord = 0;
        return;
    }
    t[0] = (uint8_t)root;
    t[1] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 2);
    t[2] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 4);
    s->brain_chord = chord_word(t, 3);
}
/* the chord the conductor's own state implies (a scene stores no chord): the triad on its degree */
static void brain_chord_from_deg(seq_t *s)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int key = s->brain_key % 12, base = note_to_deg(60 + key, key, mask);
    brain_chord_of_root(s, deg_to_note(base + brain_deg(s), key, mask));
}
/* the chord an event sets: 2..SN notes are the chord as played; one note is its diatonic triad */
static void brain_set_chord(seq_t *s, const uint8_t *nt, int n)
{
    int m = 0, root = 0;
    for (int i = 0; i < n && i < SN; i++)
        if (nt[i]) {
            if (!m)
                root = nt[i];
            m++;
        }
    if (!m)
        return;                          /* (a rest keeps the chord it heard: as the degree does) */
    if (m == 1)
        brain_chord_of_root(s, root);
    else
        s->brain_chord = chord_word(nt, n);
}

/* harmony: a note onto the active chord */
static int chord_snap(int note, uint32_t w)          /* the nearest tone, register kept, ties down */
{
    int best = note, bd = 128;
    for (int i = 0; i < SN; i++) {
        int t = (int)(w >> (8 * i) & 0xFFu), c;
        if (!t)
            continue;
        c = note - mod12(note - t);      /* the tone at or under the note */
        for (int k = 0; k < 2; k++, c += 12) {
            int d = c > note ? c - note : note - c;
            if (d < bd || (d == bd && c < best))
                best = c, bd = d;
        }
    }
    return clamp_note(best);
}
static int chord_deg(int note, uint32_t w, int key, int scale)   /* the scale's degree picks a chord tone */
{
    uint16_t mask = scale_mask(scale);
    int n = chord_n(w), len = mask_len(mask), idx, tone;
    if (n < 1)
        return note;
    if (len < 1)
        len = 1;
    idx = note_to_deg(note, key % 12, mask) % len;
    if (idx < 0)
        idx += len;
    tone = (int)(w >> (8 * (idx % n)) & 0xFFu);
    return clamp_note(tone + 12 * fdiv12(note - tone + 6));   /* the octave nearest the note */
}

/* a routed track's note through the brain (steps and live keys alike) */
static int brain_note(const seq_t *s, int t, int note)
{
    int mode = brain_follows(s, t) ? s->par[t][TP_BRAIN] : 0;
    if (!mode)
        return note;
    if (mode >= BM_HARMONY) {
        uint32_t w = s->brain_chord;                  /* (one read: a chord never changes halfway through) */
        if (w)
            return mode == BM_HARMONY ? chord_snap(note, w)
                                      : chord_deg(note, w, s->brain_key, s->brain_scale);
        mode = BM_DIATONIC;                           /* no chord yet: as before harmony */
    }
    return brain_shift(note, s->brain_key, s->brain_scale, brain_deg(s), mode, s->par[AUX_BRAIN][TP_BSNAP] & 1);
}

/* the degree a chord root sets: its distance in scale degrees from the tonic in middle C's octave */
static void brain_set_root(seq_t *s, int root)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int d = note_to_deg(root, s->brain_key, mask) - note_to_deg(60 + s->brain_key, s->brain_key, mask);
    d = d < -64 ? -64 : d > 63 ? 63 : d;
    s->brain_deg = (uint8_t)(int8_t)d;
}

/* the root note the degree stands for (what pressing it on the conductor's keys sets): brain_set_root undone */
int seq_brain_root(const seq_t *s)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int key = s->brain_key % 12;
    return deg_to_note(note_to_deg(60 + key, key, mask) + brain_deg(s), key, mask);
}

/* the degree a FOLLOW track's note sets: its place in the scale whatever its octave, the nearer way (in C major a
 * G is 4 down, an F 3 up), so a bass line moves the others as little as a chord would */
static void brain_set_near(seq_t *s, int root)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int n = mask_len(mask), d = note_to_deg(root, s->brain_key, mask) - note_to_deg(60 + s->brain_key, s->brain_key, mask);
    if (n < 1)
        n = 7;
    d = ((d % n) + n) % n;
    if (d > n / 2)
        d -= n;
    s->brain_deg = (uint8_t)(int8_t)d;
}

/* the lowest SN keys of a held set (bit note), ascending: what a held chord plays */
static int held_notes(const uint32_t *phys, uint8_t *out)
{
    int n = 0;
    for (int w = 0; w < 4 && n < SN; w++)
        for (int i = 0; i < 32 && n < SN; i++)
            if (phys[w] >> i & 1u)
                out[n++] = (uint8_t)(w * 32 + i);
    return n;
}

/* an event that sets the chord from a root or from the notes played: the degree stays the lowest note's */
static void brain_set_root_notes(seq_t *s, const uint8_t *nt, int n)
{
    int lo = low_note(nt, n);
    if (!lo)
        return;
    brain_set_root(s, lo);
    brain_set_chord(s, nt, n);
}
static void brain_set_near_notes(seq_t *s, const uint8_t *nt, int n)
{
    int lo = low_note(nt, n);
    if (!lo)
        return;
    brain_set_near(s, lo);
    brain_set_chord(s, nt, n);
}

/* the BRAIN track's knobs: key / scale taken when they change (a scene may have set the sequencer's own); E1 the
 * FOLLOW track (0 off, 1..8: its notes set the chords), E4 the link track (0 off, 1..8) */
static void brain_follow_par(seq_t *s)
{
    const uint8_t *e = &s->par[AUX_BRAIN][TP_E1];
    uint16_t route = 0;
    int t;
    s->brain_src = e[0] <= NTRK ? e[0] : 0;
    s->brain_link = e[3] <= NTRK ? e[3] : 0;
    if (e[1] != s->brain_seen[1])
        s->brain_key = (uint8_t)(e[1] % 12);
    if (e[2] != s->brain_seen[2])
        s->brain_scale = e[2] < NBS ? e[2] : BS_MAJOR;
    if (e[1] != s->brain_seen[1] || e[2] != s->brain_seen[2] || !s->brain_chord)
        brain_chord_from_deg(s);              /* a key or scale change moves the harmony with it */
    for (t = 0; t < 4; t++)
        s->brain_seen[t] = e[t];
    for (t = 0; t < NTRK; t++)
        if (brain_follows(s, t) && !is_drum(s, t))
            route |= (uint16_t)(1u << t);
    s->brain_route = route;
}

/* the tonality component on a note (tv = the option 0..9; 0 and 1 are the brain's business, see fire_notes) */
static int tonal(seq_t *s, int t, int note, int tv)
{
    int key = s->brain_key, sc = s->brain_scale < NBS ? s->brain_scale : BS_MAJOR, n;
    uint16_t mask = scale_mask(sc);
    switch (tv) {
    case 2: return note + 12;                                           /* octave up */
    case 3: return in_scale(note + 7, key, mask) ? note + 7 : scale_snap(note + 7, key, sc);   /* fifth up */
    case 4:                                                             /* third up: 4 or 3 by the scale */
        if (in_scale(note + 4, key, mask))
            return note + 4;
        if (in_scale(note + 3, key, mask))
            return note + 3;
        return scale_snap(note + 4, key, sc);
    case 5: return note + 1;
    case 6: return note - 1;
    case 7: case 8: case 9:                                             /* quantize 33 / 66 / 100 % */
        n = tv == 9 ? 100 : tv == 8 ? 66 : 33;
        if ((int)(rng_next(&s->t[t].rng) % 100u) < n)
            return scale_snap(note, key, sc);
        return note;
    default: return note;
    }
}

/* ------------------------------------------------------------- emitting --- */
/* ALL NOTES OFF: every note still on out there ends (a key let go on a track that turned into a kit, an off the key
 * ring dropped: nothing else would end them) */
static void midi_flush(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK; t++)
        for (int w = 0; w < 4; w++)
            for (int i = 0; s->player[t].sent[w] && i < 32; i++)
                if (s->player[t].sent[w] >> i & 1u)
                    midi_off(s, t, w * 32 + i, o);
}

/* ------------------------------------------------------------- the echo --- */
const uint8_t EC_TICKS[NEC_EVERY] = {6, 8, 12, 16, 18, 24, 32, 36, 48, 72, 96};   /* 1/32 1/16T 1/16 1/8T 1/16. 1/8 1/4T 1/8. 1/4 1/4. 1/2 */
#define TAG_ECHO 0x500u               /* | note */
#define ECHO_GAP_MAX 0x10000000u      /* (23 s: a slowing one grows no further) */
static int s_pp(const seq_t *s, int t, int p);
static int s_player(const seq_t *s, int t);
static int pct127(int v) { return (v * 100 + 63) / 127; }
/* the echo of track t now, in e: e->on 0 none, 1 the track's knobs, 2 a step's own */
static void echo_now(const seq_t *s, int t, echo_set_t *e)
{
    e->on = 0;
    if (t >= NTRK || s_player(s, t) != PL_ECHO)
        return;
    e->on = 1;
    for (uint32_t i = 0; i < sizeof s->pl_lock[0]; i++)
        if (s->pl_lock[t][i] != LOCK_NONE)
            e->on = 2;
    e->times = (uint8_t)s_pp(s, t, TP_P1), e->every = (uint8_t)s_pp(s, t, TP_P2);
    e->fade = (uint8_t)pct127(s_pp(s, t, TP_P3)), e->pitch = (int8_t)(s_pp(s, t, TP_P4) - 64);
    e->speed = (int8_t)(s_pp(s, t, TP_AP1) - 64);
    e->gate = (uint8_t)pct127(s_pp(s, t, TP_AP2)), e->chance = (uint8_t)pct127(s_pp(s, t, TP_AP3));
}
static int echo_vel_next(const echo_set_t *e, int vel) { return vel * (100 - e->fade) / 100; }
/* a note just played: its repeats wait here. Full: the one with the fewest left makes room */
static void echo_add(seq_t *s, int t, int note, int vel)
{
    echo_set_t e;
    int i, at = 0;
    uint32_t gap;
    if (s->echoing)
        return;
    echo_now(s, t, &e);
    if (!e.on || !e.times || (vel = echo_vel_next(&e, vel)) < 1)
        return;
    for (i = 0; i < SEQ_ECHOES && s->echo[i].left; i++)
        if (s->echo[i].left < s->echo[at].left)
            at = i;
    if (i < SEQ_ECHOES)
        at = i;
    if (at >= s->echo_hi)
        s->echo_hi = (uint8_t)(at + 1);
    gap = six_q8(s) / 12u * EC_TICKS[e.every % NEC_EVERY];
    s->echo[at].gap = gap;
    s->echo[at].at = gap > s->live_lead ? gap - s->live_lead : 0;   /* (a live key's: from the sound's now) */
    s->echo[at].trk = (uint8_t)t, s->echo[at].left = e.times, s->echo[at].quiet = s->quiet;
    s->echo[at].note = (uint8_t)clamp_note(note + e.pitch);
    s->echo[at].vel = (uint8_t)vel;
    s->echo[at].e = e;
}
static void echo_clear(seq_t *s, int t)   /* a track's (-1: all) */
{
    for (int i = 0; i < s->echo_hi; i++)
        if (t < 0 || s->echo[i].trk == t)
            s->echo[i].left = 0;
    if (t < 0)
        s->echo_hi = 0;
}

/* ---------------------------------------------------------- the harmony --- */
#define TAG_HARM(k) ((uint32_t)((k) + 1) << 20)   /* on the note's own tag: its k-th harmony */
const int8_t HARM_IV[NHARM][2] = {{0, 0}, {-7, -12}, {-5, -9}, {-4, -7}, {-3, -5}, {-2, -4}, {2, 4}, {3, 5}, {4, 7}, {5, 9}, {6, 11}, {7, 12}, {8, 14}, {9, 16}};
/* interval iv (synth.h HARM_IV) from note in the conductor's scale (chromatic: its major): a scale of seven notes by its
 * steps; another by semitones, a half tone less where only that is in it (a minor third), else the nearest in it. 0: none */
static int harm_note(const seq_t *s, int note, int iv)
{
    const int key = s->brain_key % 12, sc = s->brain_scale < NBS && s->brain_scale != BS_CHROMATIC ? s->brain_scale : BS_MAJOR;
    const uint16_t mask = scale_mask(sc);
    int n;
    if (iv < 1 || iv >= NHARM)
        return 0;
    n = note + HARM_IV[iv][1];
    if (HARM_IV[iv][1] % 12) {
        if (mask_len(mask) == 7)
            n = scale_step(note, key, sc, HARM_IV[iv][0]);
        else if (!in_scale(n, key, mask))
            n = in_scale(n - 1, key, mask) ? n - 1 : scale_snap(n, key, sc);
    }
    return n < 1 || n > 127 || n == note ? 0 : n;
}
/* the notes track t's harmony adds to one (0: none in that place), and how hard */
static int harm_notes(seq_t *s, int t, int note, int vel, uint8_t h[3])
{
    const int v = (vel * s_pp(s, t, TP_P4) + 63) / 127;
    for (int k = 0; k < 3; k++) {
        const int n = harm_note(s, note, s_pp(s, t, TP_P1 + k));
        h[k] = 0;
        if (!n || (k > 0 && n == h[0]) || (k > 1 && n == h[1]))
            continue;
        if (s->harm_step) {
            if (s->harm_seen[n >> 5] >> (n & 31) & 1u)
                continue;
            s->harm_seen[n >> 5] |= 1u << (n & 31);
        }
        h[k] = (uint8_t)n;
    }
    return v;
}
int seq_one_voice(const seq_t *s, int t)     /* a mono sound plays one note at a time: the melody stays, with no harmony */
{
    return s->par[t][TP_ENGINE] == EG_ACID || (s->par[t][TP_ENGINE] != EG_MIDI && s->par[t][TP_VMODE] != VM_POLY);
}
static int harmonized(const seq_t *s, int t)
{
    return !s->harming && !s->echoing && t < NTRK && s_player(s, t) == PL_HARM && !seq_one_voice(s, t);
}

/* a note of a synth track with a scheduled off */
static void emit_note(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, uint32_t len_q8,
                      const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
    add_off(s, t, tag, OFF_NOTE, note, len_q8, o);
    echo_add(s, t, note, vel);
    if (harmonized(s, t)) {
        uint8_t h[3];
        const int v = harm_notes(s, t, note, vel, h);
        s->harming = 1;
        for (int k = 0; k < 3; k++)
            if (h[k] && v)
                emit_note(s, t, h[k], v, glide_ms, tag | TAG_HARM(k), len_q8, o);
        s->harming = 0;
    }
}

/* ---------------------------------------------------------------- random --- */
/* a player setting's place in pl_lock (TP_PLAYER, TP_P1..P4, TP_AP1..AP4, TP_RUP), -1 another parameter */
static int plp_index(int p)
{
    return p >= TP_PLAYER && p <= TP_P4 ? p - TP_PLAYER : p >= TP_AP1 && p <= TP_AP4 ? 5 + p - TP_AP1 : p == TP_RUP ? 9 : -1;
}
/* a Player setting: a lock or MOD lane, else the track's knob or the active Player's default */
static int s_pp(const seq_t *s, int t, int p)
{
    const int i = plp_index(p);
    if (t >= 0 && t < NTRK && i >= 0) {
        const uint8_t *lock = s->pl_lock[t];
        if (lock[i] != LOCK_NONE)
            return lock[i];
        if (i && lock[0] != LOCK_NONE)
            return tp_player_base(s->par[t], p, lock[0]);
    }
    return s->par[t][p];
}
static int s_player(const seq_t *s, int t) { return s_pp(s, t, TP_PLAYER); }
/* a track whose player is PL_RAND (its steps generate notes; seq.c rand_notes) */
static int rand_track(const seq_t *s, int t) { return t >= 0 && t < NTRK && !is_drum(s, t) && s_player(s, t) % NPL == PL_RAND; }
/* streams of a step's draws: independent numbers from the same seed and step */
enum { ST_NOTE, ST_PITCH, ST_OCT, ST_TIME, ST_TIME2, ST_VEL, ST_VEL2, ST_GATE, ST_GATE2 };
static uint32_t st_hash(uint32_t x)              /* a 32-bit avalanche (splitmix's) */
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
/* the phrase is a function of the seed and the generator step only: a frozen seed repeats exactly */
static uint32_t st_rand(uint32_t seed, uint8_t step, int stream)
{
    return st_hash(seed ^ st_hash((uint32_t)step * 0x9E3779B9u + (uint32_t)stream * 0x85EBCA6Bu));
}
/* a 0..100 chance (the knobs are 0..127: the same reading as PK_PCT's display) */
static int st_pct(int v) { return (v * 100 + 63) / 127; }
/* the pool a random track's pattern picks its pitches from (pattern.h LANE_POOL), cached by lane_epoch */
static uint16_t rand_pool(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int pat = s->ppat[t] < NPATT ? s->ppat[t] : 0;
    if (tr->st_pool_lane != 0xFF && tr->st_pool_epoch == lane_epoch) {
        const lane_t *l = &s->P->lane[tr->st_pool_lane];
        if (l->used && l->param == LANE_POOL && l->trk == t && l->pat == pat)
            return (uint16_t)(l->val[0] | (uint16_t)(l->val[1] & 0x0Fu) << 8);
    }
    {
        int k = lane_find(s->P->lane, t, pat, LANE_POOL, 0);
        tr->st_pool_lane = (uint8_t)(k < 0 ? 0xFF : k);
        tr->st_pool_epoch = lane_epoch;
        return k < 0 ? 0u : lane_pool_get(s->P->lane, t, pat);
    }
}
/* a generator cycle ends: the phrase seeds move on, each at its knob's chance; 0 % keeps them, so it repeats */
static void rand_wrap(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    tr->st_cyc = 0;
    tr->st_cycle++;
    if (st_hash(tr->st_seed_pit + tr->st_cycle * 0x9E3779B9u) % 100u < (uint32_t)st_pct(s_pp(s, t, TP_P2)))
        tr->st_seed_pit = st_hash(tr->st_seed_pit ^ 0xA5A5A5A5u ^ tr->st_cycle);
    if (st_hash(tr->st_seed_rh + tr->st_cycle * 0x85EBCA6Bu) % 100u < (uint32_t)st_pct(s_pp(s, t, TP_P3)))
        tr->st_seed_rh = st_hash(tr->st_seed_rh ^ 0x5A5A5A5Au ^ tr->st_cycle);
}
/* the generator's step: begin is before the step fires, end after it (rests and mutes move it too) */
static void rand_begin(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int len = s_pp(s, t, TP_AP2);
    if (len < 1) len = 1;
    if (len > NSTEP) len = NSTEP;
    if (tr->st_cyc >= len)                    /* (the length may have been turned down while it played) */
        rand_wrap(s, t);
    tr->st_step = tr->st_cyc;
}
static void rand_end(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int len = s_pp(s, t, TP_AP2);
    if (len < 1) len = 1;
    if (len > NSTEP) len = NSTEP;
    if (++tr->st_cyc >= len)
        rand_wrap(s, t);
}
/* a random step's note: one pitch class from the pool, an octave in the range, the knobs' velocity and gate */
/* a step's note as it plays: its ramp, the step's tonality option tv (0 ignores the progression, 1 transposes only,
 * 2.. the brain then a move by the scale), the octave throw; a written note and a random step's the same way */
static int step_note(seq_t *s, int t, int note, int tv)
{
    const seq_trk_t *tr = &s->t[t];
    if (tr->ramp_deg)
        note = scale_step(note, s->brain_key, s->brain_scale, tr->ramp_deg);
    if (tv == 1)                      /* transpose only: chromatic by the brain's degree (a routed track) */
        note = brain_follows(s, t) ? brain_shift(note, s->brain_key, s->brain_scale, brain_deg(s), 2, 0) : note;
    else if (tv != 0)                 /* 0 = ignore the progression: this step sits out the brain */
        note = brain_note(s, t, note);
    if (tv >= 2)
        note = tonal(s, t, note, tv);
    if (fx_on(s, t, PX_OCTAVE) && !is_slice(s, t) && !is_perc(s, t))   /* (a slice track, a drums group track: the
                                                      * engine's pitch: up in the drums, a slice track down in the melodic) */
        note -= 12;
    return clamp_note(note);
}
static void rand_notes(seq_t *s, int t, const step_t *st, int p, int ratchet, int vel, uint32_t len_q8, int glide,
                       int tv, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int src = st->note[0] ? st->note[0] : 60, pc = -1, lo, oct, note;
    uint32_t tag;
    if (tr->st_cover) {                       /* a pulse's covered step: the note that fired stays */
        if (!tr->st_last_note)
            return;
        note = tr->st_last_note;
        vel = tr->st_last_vel;
        len_q8 = tr->st_last_len;
    } else {
        uint16_t pool = rand_pool(s, t);
        if (st_hash(tr->st_seed_rh + (uint32_t)tr->st_step * 0x9E3779B9u) % 100u >= (uint32_t)st_pct(s_pp(s, t, TP_P1))) {
            tr->st_last_note = 0;             /* a rest: a pulse over it stays silent */
            return;
        }
        if (!pool)
            pool = 0x0FFFu;                   /* no pool picked: every pitch class */
        {
            int n = __builtin_popcount(pool & 0x0FFFu);
            uint32_t idx = st_rand(tr->st_seed_pit, tr->st_step, ST_PITCH) % (uint32_t)(n ? n : 1);
            for (int b = 0; b < 12; b++)
                if (pool >> b & 1u) {
                    if (!idx--) {
                        pc = b;
                        break;
                    }
                }
        }
        if (pc < 0)
            pc = src % 12;
        lo = rand_oct_lo(s_pp(s, t, TP_P4));
        oct = (int)(st_rand(tr->st_seed_pit, tr->st_step, ST_OCT) % (uint32_t)(lo + rand_oct_hi(s_pp(s, t, TP_RUP)) + 1)) - lo;
        note = clamp_note((src / 12 + oct) * 12 + pc);   /* the slot's note sets the register (C4 for an implicit one) */
        note = step_note(s, t, note, tv);     /* the step's options, as a written note's */
        if (vel < 1)
            vel = 100;
        if (!len_q8)
            len_q8 = tr->step_q8 / 2u;
        if (st_rand(tr->st_seed_rh, tr->st_step, ST_VEL) % 100u < (uint32_t)st_pct(s_pp(s, t, TP_AP3))) {
            vel = vel * (int)(50u + st_rand(tr->st_seed_rh, tr->st_step, ST_VEL2) % 101u) / 100;
            vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
        }
        if (st_rand(tr->st_seed_rh, tr->st_step, ST_GATE) % 100u < (uint32_t)st_pct(s_pp(s, t, TP_AP4))) {
            len_q8 = len_q8 / 100u * (10u + st_rand(tr->st_seed_rh, tr->st_step, ST_GATE2) % 191u);
            if (!len_q8)
                len_q8 = 1;
        }
        if (!len_q8)
            len_q8 = 1;
        tr->st_last_note = (uint8_t)note;     /* a pulse's covered steps repeat these */
        tr->st_last_vel = (uint8_t)vel;
        tr->st_last_len = len_q8;
    }
    tag = TAG_STEP | (uint32_t)(p * 16 + ratchet * 1024);
    emit_note(s, t, note, vel, glide, tag, len_q8, o);
    tr->last_note[0] = (uint8_t)note;
    tr->last_step = (uint8_t)p;
    tr->last_vel = (uint8_t)vel;
    tr->last_glide = (uint8_t)(glide > 255 ? 255 : glide);
    if (!ratchet && t == brain_src(s))
        brain_set_near_notes(s, tr->last_note, 1);   /* a random FOLLOW source still sets the chords */
}

/* a drum hit semi semitones from its key's pitch (a step's note), through the drum punch-in FX (pitch, short, long); len_q8 > 0 schedules its drum_off (the gated and
 * loop play modes end with it; a hit of the same sound under the same tag moves the off), 0 = the key holds it */
/* a kit track's place among the kits (its scene mutes: kmute[kit_slot]), -1 past NKITM */
static int kit_slot(const seq_t *s, int t)
{
    int k = 0;
    for (int i = 0; i < t; i++)
        k += is_drum(s, i);
    return k < NKITM ? k : -1;
}
static int kit_muted(const seq_t *s, int t, int sound)
{
    int k = kit_slot(s, t);
    return k >= 0 && (s->kmute[k] >> sound & 1u);
}
static void emit_drum(seq_t *s, int t, int sound, int vel, int semi, uint32_t tag, uint32_t len_q8, const seq_sink_t *o)
{
    if (sound < 0 || sound >= NDRUM)
        return;
    if (tag != TAG_KEY && kit_muted(s, t, sound)) {   /* a kit sound the scene mutes: the pump hears it, nothing sounds */
        if (o->ghost)
            o->ghost(o->ctx, t, sound, vel);
        return;
    }
    if (o->drum)
        o->drum(o->ctx, t, sound, vel, semi + (fx_on(s, t, PX_OCTAVE) ? 12 : 0), fx_on(s, t, PX_CHOP), fx_on(s, t, PX_RING));
    midi_on(s, t, kit_note0(s->par[t]) + sound, vel, o);   /* the MIDI note: off with the hit's (fire_off), or with its key */
    if (!len_q8 && tag != TAG_KEY)
        midi_off(s, t, kit_note0(s->par[t]) + sound, o);
    if (len_q8)
        add_off(s, t, tag | (uint32_t)sound, OFF_DRUM, sound + 1, len_q8, o);
}

/* the echo loop's velocity */
static int echo_vel(const seq_t *s, int t, int vel)
{
    const seq_trk_t *tr = &s->t[t];
    if (tr->loop_on && fx_on(s, t, PX_ECHO)) {
        vel = vel * tr->echo_gain >> 8;
        if (vel < 1)
            vel = 1;
    }
    return vel;
}

/* live recording put a note on a step that has not played yet (a key just before it): the key sounded it, so that
 * step skips it once */
static void skip_clear(seq_trk_t *tr)
{
    for (int i = 0; i < SN; i++)
        tr->skip_note[i] = 0;
    tr->skip_kit = 0;
    tr->skip_pos = 0xFFFF;
}
static int skip_has(const seq_trk_t *tr, int p, int note)
{
    if (tr->skip_pos != p)
        return 0;
    for (int i = 0; i < SN; i++)
        if (tr->skip_note[i] == note)
            return 1;
    return 0;
}
static void skip_add(seq_trk_t *tr, int pos, int note, int kit)
{
    if (tr->skip_pos != pos)
        skip_clear(tr);
    tr->skip_pos = (uint16_t)pos;
    if (kit) {
        tr->skip_kit |= (uint16_t)(1u << (note - 1));
        return;
    }
    for (int i = 0; i < SN; i++)
        if (!tr->skip_note[i] || tr->skip_note[i] == note) {
            tr->skip_note[i] = (uint8_t)note;
            return;
        }
}

/* ------------------------------------------------------------ the step --- */
static uint32_t len_of(uint32_t L, int len)   /* a step's len in samples Q8 (stopping short of overflowing) */
{
    uint32_t q = (uint32_t)step_len_q(len), l4 = L / 4u;
    return l4 && q > 0xF0000000u / l4 ? 0xF0000000u : l4 * q;
}
static void step_arp(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8);
static void step_strum(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8, uint32_t tag,
                       const seq_sink_t *o);
/* the step's notes (synth) or hits (drums), with the components in tr->act; ratchet = the hit's index */
/* each track's lanes (bit k: lane k used, on that track), made once a seq_advance call (lane_masks_make) instead of
 * every firing track scanning all NLANE (8 tracks firing at once were ~800 lanes looked at, the sequencer's dearest
 * part at a busy step); the lanes change only between calls (the main loop's edits) */
#define LANE_W ((NLANE + 31) / 32)
static uint32_t lane_mask[NSEQT][LANE_W];
static uint8_t lane_masks_ok, lane_in_call;
static uint16_t lane_dlens, lane_eucs, lane_kpls;    /* bit t: a lane of track t's is drum lengths, Euclid's (most have none: no scan) */
_Static_assert(NSEQT <= 16, "lane_dlens: a bit a track");
static void lane_masks_make(const seq_t *s)
{
    lane_masks_ok = lane_in_call;             /* (kept to the call's end; outside a call made at every use) */
    int k, t;
    for (t = 0; t < NSEQT; t++)
        for (k = 0; k < LANE_W; k++)
            lane_mask[t][k] = 0;
    lane_dlens = lane_eucs = lane_kpls = 0;
    for (k = 0; k < NLANE; k++) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->trk < NSEQT) {
            lane_mask[l->trk][k >> 5] |= 1u << (k & 31);
            if (l->param == LANE_DLEN)
                lane_dlens |= (uint16_t)(1u << l->trk);
            else if (l->param == LANE_EUC)
                lane_eucs |= (uint16_t)(1u << l->trk);
            else if (l->param == LANE_KPL)
                lane_kpls |= (uint16_t)(1u << l->trk);
        }
    }
}
/* the next lane of track t from k on (-1 none) */
static inline int lane_next(int t, int k)
{
    while (k < NLANE) {
        uint32_t m = lane_mask[t][k >> 5] >> (k & 31);
        if (m) {
            k += __builtin_ctz(m);
            return k < NLANE ? k : -1;
        }
        k = (k | 31) + 1;
    }
    return -1;
}
/* where sound i (0..) of kit track t is, when it has a length of its own in the pattern playing: its step and (len) how
 * many it has; -1: it goes with the pattern. Not while the track weaves */
static int drum_at(const seq_t *s, int t, int i, int *len)
{
    if (s->t[t].wv_on || i < 0)
        return -1;
    if (!lane_masks_ok)
        lane_masks_make(s);
    if (!(lane_dlens >> t & 1u))
        return -1;
    for (int k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->param == LANE_DLEN && l->trk == t && l->pat == s->ppat[t]) {
            const int n = l->val[i] == LOCK_NONE ? 0 : drum_len_plays(l->val[i], tpat(s, t));
            if (!n)
                return -1;
            *len = n;
            return (int)(s->t[t].nstep % (uint32_t)n);
        }
    }
    return -1;
}
/* the pattern's Euclid (pattern.h LANE_EUC), 0 none */
static const lane_t *eu_lane(const seq_t *s, int t)
{
    if (!lane_masks_ok)
        lane_masks_make(s);
    if (!(lane_eucs >> t & 1u))
        return 0;
    for (int k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->param == LANE_EUC && l->trk == t && l->pat == s->ppat[t])
            return l;
    }
    return 0;
}
static int eu_v(const lane_t *l, int i) { return l->val[i] == LOCK_NONE ? 0 : l->val[i]; }
/* entry e's hit on step p: by its own length, counted as a drum length is (the steps since the pattern started), else by
 * the step's place in the pattern's loop */
static int eu_on(const seq_t *s, int t, const tpat_t *tp, const lane_t *l, int e, int p)
{
    const int k = eu_v(l, EU_AT(e) + EU_PULSES), own = eu_v(l, EU_AT(e) + EU_LEN);
    const int n = own ? own : loop_len(tp), i = own ? (int)(s->t[t].nstep % (uint32_t)own) : p - loop_from(tp);
    return k && eu_hit(k, n, eu_v(l, EU_AT(e) + EU_ROT), i);
}
/* step p as it plays with Euclid's hits (tr->eu_st): a kit's sounds added that the step does not have, a synth track's
 * note on a step with none (its velocity Euclid's); else st itself */
static const step_t *eu_at(seq_t *s, int t, const tpat_t *tp, int p, const step_t *st)
{
    seq_trk_t *tr = &s->t[t];
    const lane_t *l = eu_lane(s, t);
    uint32_t m = 0;
    tr->eu_mask = 0;
    if (!l)
        return st;
    if (is_drum(s, t)) {
        for (int i = 0; i < NDRUM; i++)
            if (!kit_has(st, i + 1) && eu_on(s, t, tp, l, i, p))
                m |= 1u << i;
        if (!m)
            return st;
        tr->eu_st = *st;
        for (uint32_t b = m; b; b &= b - 1u)
            kit_toggle(&tr->eu_st, (int)__builtin_ctz(b) + 1);
        tr->eu_mask = (uint16_t)m;
        return &tr->eu_st;
    }
    if (!step_empty(st) || !eu_on(s, t, tp, l, 0, p))
        return st;
    tr->eu_st = STEP_NONE;
    tr->eu_st.note[0] = (uint8_t)(eu_v(l, EU_NOTE) ? eu_v(l, EU_NOTE) : 60);
    tr->eu_st.vel = (uint8_t)(eu_v(l, EU_AT(0) + EU_VEL) ? eu_v(l, EU_AT(0) + EU_VEL) : 100);
    return &tr->eu_st;
}
/* ----------------------------------------------------------- the drift --- */
enum { DR_WHEN = 32, DR_WAY, DR_FAR, DR_VEL, DR_HAT, DR_SHAKER, DR_CONGA, DR_GHOST };   /* (st_rand's streams, past ST_*) */
int seq_drift_can(const seq_t *s, int t)
{
    return t >= 0 && t < NTRK && !is_slice(s, t) && !rand_track(s, t) && t != brain_src(s);
}
/* the pitch classes a track's notes may move to: the conductor's scale when the whole pattern is in it, else (a pattern
 * in a key of its own) the pattern's own notes. Bit k: k semitones above the conductor's key */
static uint16_t drift_palette(const seq_t *s, const tpat_t *tp)
{
    const uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    uint16_t own = 0;
    int f, e;
    pat_loop(tp, &f, &e);
    for (int p = f; p < e; p++)
        for (int i = 0; i < SN; i++)
            if (pat_st(s->P, tp, p)->note[i])
                own |= (uint16_t)(1u << mod12(pat_st(s->P, tp, p)->note[i] - s->brain_key));
    return own & (uint16_t)~mask ? own : mask;
}
/* the chord's pitch classes, as the pattern is written: a track that follows is moved to the chord after this, so its
 * chord is the key's own triad; one that does not plays against the chord of the moment */
static uint16_t drift_chord(const seq_t *s, int t)
{
    const int key = s->brain_key % 12, sc = s->brain_scale < NBS ? s->brain_scale : BS_MAJOR;
    uint32_t w = s->brain_chord;
    uint16_t m = 0;
    if (brain_follows(s, t) || !w)
        return (uint16_t)(1u | 1u << mod12(scale_step(60 + key, key, sc, 2) - key) | 1u << mod12(scale_step(60 + key, key, sc, 4) - key));
    for (; w; w >>= 8)
        m |= (uint16_t)(1u << mod12((int)(w & 0xFFu) - key));
    return m;
}
/* what the whole pattern says: a kit's sounds in use, else the pitch classes to move to */
static uint32_t drift_look(const seq_t *s, int t, const tpat_t *tp)
{
    uint32_t used = 0;
    int f, e;
    if (!is_drum(s, t))
        return drift_palette(s, tp);
    pat_loop(tp, &f, &e);
    for (int i = f; i < e; i++)
        used |= kit_mask(pat_st(s->P, tp, i));
    return used;
}
/* step p of track t as it drifts now, into *d (st itself when it stays as written); look: drift_look's */
static const step_t *drift_step(const seq_t *s, int t, const tpat_t *tp, int p, const step_t *st, uint32_t look, step_t *d)
{
    const int amt = s->drift[t] > 100 ? 100 : s->drift[t], ev = s->drift_every[t], at = p - loop_from(tp);
    const uint32_t seed = s->drift_seed[t] + 0x9E3779B9u * (ev >= DRIFT_HOLD ? 0u : (uint32_t)s->t[t].pass >> ev);
    const int beat = at % 4 == 0;
#define DR(k) ((int)(st_rand(seed, (uint8_t)p, (k)) >> 8 & 0xFFFFu))   /* 0..65535 */
#define DR_PCT(k, pct) (DR(k) % 10000 < (pct))                         /* pct: hundredths of a percent */
    if (!amt || !seq_drift_can(s, t))
        return st;
    if (is_drum(s, t)) {
        static const uint8_t SND[3] = {3, 9, 8}, STREAM[3] = {DR_HAT, DR_SHAKER, DR_CONGA};
        const uint32_t was = kit_mask(st), backbone = 1u | 2u | 16u;      /* kick, snare, clap */
        const uint32_t used = look;
        uint32_t m = was;
        int v;
        *d = *st;
        for (int k = 0; k < 3; k++) {     /* only sounds the pattern has: more often one comes than one goes */
            const uint32_t b = 1u << (SND[k] - 1);
            if ((used & b) && DR_PCT(STREAM[k], was & b ? (beat ? 0 : amt * 15) : amt * (at & 1 ? 25 : 15)))
                m ^= b;
        }
        if (!m && (at & 1) && (used & 2u) && DR_PCT(DR_GHOST, amt * 15)) {   /* a ghost snare, alone between the beats */
            kit_set(d, 2u);
            d->vel = (uint8_t)(24 + DR(DR_VEL) % 16);
            return d;
        }
        if (m != was)
            kit_set(d, m);
        v = st->vel ? st->vel : 100;
        if (!was)
            v = 50 + DR(DR_VEL) % 25;     /* a hit that was not there: softer */
        else if (!(m & backbone))
            v += (DR(DR_VEL) % 61 - 30) * amt / 100;
        d->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
        return d;
    }
    {
        int n = 0, top = -1, low = -1, note, way, found = 0;
        uint16_t to;
        for (int i = 0; i < SN; i++)
            if (st->note[i]) {
                n++;
                if (top < 0 || st->note[i] > st->note[top])
                    top = i;
                if (low < 0 || st->note[i] < st->note[low])
                    low = i;
            }
        if (!n || !at || !DR_PCT(DR_WHEN, amt * (beat ? 18 : 33)))   /* at most about a third of the notes */
            return st;
        to = (uint16_t)look;
        if (beat && (to & drift_chord(s, t)))
            to &= drift_chord(s, t);
        way = DR(DR_WAY) & 1 ? 1 : -1;
        note = st->note[top];                 /* a chord: its top note alone moves */
        for (int tries = 0; tries < 2 && !found; tries++, way = -way) {
            int far = !beat && n == 1 && amt > 50 && (DR(DR_FAR) & 1) ? 2 : 1;
            for (int c = note + way; c >= 1 && c <= 127 && (c - note) * way <= 7; c += way) {
                int ok = to >> mod12(c - s->brain_key) & 1;
                for (int i = 0; i < SN && ok; i++)
                    if (st->note[i] && i != top) {        /* never on, under or a semitone from another note of the chord */
                        const int iv = mod12(c - st->note[i]);
                        ok = c > st->note[i] && iv != 0 && iv != 1 && iv != 11;
                    }
                if (ok) {
                    found = c;
                    if (!--far)
                        break;
                }
            }
        }
        if (!found)
            return st;
        *d = *st;
        d->note[top] = (uint8_t)found;
        return d;
    }
#undef DR
#undef DR_PCT
}
/* (a step just recorded over, or being recorded, plays as it is) */
static const step_t *drift_at(seq_t *s, int t, const tpat_t *tp, int p, const step_t *st)
{
    return t >= NTRK || !s->drift[t] || (s->rec && t == s->rec_target) ? st
        : drift_step(s, t, tp, p, st, drift_look(s, t, tp), &s->drift_st);
}
int seq_drift_keep(seq_t *s, int t)
{
    tpat_t *tp;
    step_t d;
    uint32_t look;                                /* (looked at once, before a step changes) */
    int f, e, n = 0;
    if (!seq_drift_can(s, t) || !s->drift[t])
        return 0;
    tp = &s->P->pat[t][s->ppat[t] % NPATT];
    pat_loop(tp, &f, &e);
    look = drift_look(s, t, tp);
    for (int p = f; p < e; p++) {
        const step_t *o = pat_st(s->P, tp, p);
        int same;
        d = *drift_step(s, t, tp, p, o, look, &d);
        same = step_empty(&d) || o->vel == d.vel;     /* (a rest's velocity is nothing) */
        for (int i = 0; i < SN; i++)
            same &= o->note[i] == d.note[i];
        if (!same) {
            *pat_stw(s->P, tp, p) = d;
            n++;
        }
    }
    s->drift[t] = 0;
    return n;
}

static void fire_notes(seq_t *s, int t, const step_t *st, int p, uint32_t L, int ratchet, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    const uint8_t *act = tr->act;
    int vel = groove_vel(s, t, p, st->vel ? st->vel : 100), i, glide = 0, n = 0, tv = (int)act[SC_TONALITY] - 1, pl;
    uint32_t len_q8;
    if (act[SC_VELOCITY]) {
        int k = act[SC_VELOCITY] - 1;
        if (k == SC_RANDOM_VAL)
            k = (int)(rng_next(&tr->rng) % 9u);
        vel = SC_VEL[k < 9 ? k : 8];
        if (!vel)
            return;                   /* velocity 0: a silent step */
    }
    vel = echo_vel(s, t, vel);
    if (tr->flam_gap && !ratchet)                 /* a flam's grace: a little over half, short */
        vel = vel * 11 / 20 > 0 ? vel * 11 / 20 : 1;
    if (st->len)
        len_q8 = len_of(L, st->len);
    else
        len_q8 = L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    if (tr->flam_gap && !ratchet && len_q8 > L / 32u * tr->flam_gap)
        len_q8 = L / 32u * tr->flam_gap;
    if (fx_on(s, t, PX_CHOP))
        len_q8 = L / 4u;
    else if (fx_on(s, t, PX_RING))
        len_q8 = L * 2u;
    if (act[SC_HOLD])
        len_q8 = len_q8 > L * (tr->stall + 1u) ? len_q8 : L * (tr->stall + 1u);
    if (act[SC_MULTIPLY] && tr->ratchets > 1) {
        uint32_t sp = L / tr->ratchets;
        if (len_q8 > sp)
            len_q8 = sp;
    }
    if (act[SC_PORTAMENTO]) {
        int pv = act[SC_PORTAMENTO] - 1;
        if (pv == SC_RANDOM_VAL)
            pv = (int)(rng_next(&tr->rng) % 8u);
        if (pv < 8)                   /* 8 = off */
            glide = (int)((L >> 8) * (uint32_t)(pv * 10 + 10) / 4410u);   /* ms: samples * pct / 100 / 44.1 */
    }
    if (rand_track(s, t)) {          /* the random player generates the step's note */
        if (!skip_has(tr, p, st->note[0] ? st->note[0] : 60))   /* (a slot just recorded live: played already) */
            rand_notes(s, t, st, p, ratchet, vel, len_q8, glide, tv, o);
        return;
    }
    uint8_t nt[SN];
    if ((s->harm_step = (uint8_t)harmonized(s, t)))
        s->harm_seen[0] = s->harm_seen[1] = s->harm_seen[2] = s->harm_seen[3] = 0;
    for (i = 0; i < SN; i++) {
        nt[i] = 0;
        if (!st->note[i] || skip_has(tr, p, st->note[i]))
            continue;
        nt[i] = (uint8_t)(1 + step_note(s, t, st->note[i], tv));
        s->harm_seen[(nt[i] - 1) >> 5 & 3] |= 1u << ((nt[i] - 1) & 31);
    }
    for (i = 0; i < SN; i++) {
        int note = nt[i] - 1;
        uint32_t tag;
        if (note < 0)
            continue;
        tag = TAG_STEP | (uint32_t)(p * 16 + i + ratchet * 1024);
        pl = s_player(s, t);
        if (pl != PL_ARP && pl != PL_STRUM)   /* (the arp and the strum play the step's notes: below) */
            emit_note(s, t, note, vel, glide, tag, len_q8, o);
        tr->last_note[n++] = (uint8_t)note;
    }
    s->harm_step = 0;
    if (n && !ratchet && t == brain_src(s))   /* the FOLLOW track: its notes set the chord */
        brain_set_near_notes(s, tr->last_note, n);
    pl = s_player(s, t);
    if (n && pl == PL_ARP)
        step_arp(s, t, tr->last_note, n, vel, len_q8);
    else if (n && pl == PL_STRUM)
        step_strum(s, t, tr->last_note, n, vel, len_q8, TAG_STEP | (uint32_t)(p * 16 + ratchet * 1024), o);
    tr->nlast = (uint8_t)n;
    tr->last_step = (uint8_t)p;
    tr->last_vel = (uint8_t)vel;
    tr->last_glide = (uint8_t)(glide > 255 ? 255 : glide);
}

/* a muted track's step: what it would have hit, to the sink's ghost (the master's pump), nothing sounding */
static void ghost_notes(seq_t *s, int t, const step_t *st, const seq_sink_t *o)
{
    int vel = st->vel ? st->vel : 100, i;   /* (the step's own: a groove's random velocity would draw from the
                                             * track's generator and change what it plays when unmuted) */
    if (!is_drum(s, t)) {
        o->ghost(o->ctx, t, -1, vel);
        return;
    }
    for (i = 1; i <= NDRUM; i++)
        if (kit_has(st, i))
            o->ghost(o->ctx, t, i - 1, vel);
}

/* the conductor's step p on HEAR's track: its chord as written (the track's own follow does not move it), through the
 * track's player; silent where the track's own steps would be */
static void chord_plays(seq_t *s, const step_t *st, int p, uint32_t len_q8, const seq_sink_t *o)
{
    const int t = s->brain_link - 1, vel = st->vel ? st->vel : 100;
    const uint32_t tag = TAG_STEP | TAG_CHORD | (uint32_t)(p * 16);
    uint8_t nt[SN];
    int n = 0, pl;
    if (t < 0 || t >= NTRK || is_drum(s, t) || trk_quiet(s, t) || s->t[t].fill_on)
        return;
    for (int i = 0; i < SN; i++)
        if (st->note[i] && !skip_has(&s->t[AUX_BRAIN], p, st->note[i]))   /* (one just played live has sounded) */
            nt[n++] = st->note[i];
    if (!n)
        return;
    pl = s_player(s, t);
    if (pl == PL_ARP) {
        step_arp(s, t, nt, n, vel, len_q8);
        return;
    }
    if (pl == PL_STRUM) {
        step_strum(s, t, nt, n, vel, len_q8, tag, o);
        return;
    }
    if ((s->harm_step = (uint8_t)harmonized(s, t))) {
        s->harm_seen[0] = s->harm_seen[1] = s->harm_seen[2] = s->harm_seen[3] = 0;
        for (int i = 0; i < n; i++)
            s->harm_seen[nt[i] >> 5 & 3] |= 1u << (nt[i] & 31);
    }
    for (int i = 0; i < n; i++)
        emit_note(s, t, nt[i], vel, 0, tag + (uint32_t)i, len_q8, o);
    s->harm_step = 0;
}

/* the aux tracks' steps: brain chords, punch-in bits */
static void fire_aux(seq_t *s, int t, const step_t *st, int p, uint32_t L, const seq_sink_t *o)
{
    const tpat_t *tp = tpat(s, t);
    uint32_t len_q8 = st->len ? len_of(L, st->len) : L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    int i;
    if (t == AUX_BRAIN) {             /* the step's notes are the chord; the lowest is its root */
        if (brain_src(s) < 0) {
            brain_set_root_notes(s, st->note, SN);
            chord_plays(s, st, p, len_q8, o);
        }
        return;
    }
    for (i = 0; i < SN; i++) {
        int v = (int)st->note[i] - 1;
        if (v < 0)
            continue;
        if (t == AUX_PUNCH && PX_VALID(v)) {
            s->punch_seq |= 1u << v;
            add_off(s, t, (uint32_t)v, OFF_PUNCH, 0, len_q8, o);
        }
    }
}

/* a step's (or a kit hit's) condition c: does it play on this pass? FILL: the change is within a bar;
 * LAST: it comes before the track's pass ends (the steps left in its loop, on its scale) */
static int cond_plays(seq_t *s, int t, int c)
{
    seq_trk_t *tr = &s->t[t];
    uint32_t left = s->to_change;
    if (c > 0 && c < COND_AB) {
        if (rng_next(&tr->rng) % 100u >= (uint32_t)c)
            return 0;
    } else if (c >= COND_AB && c < COND_AB + COND_NAB) {
        int a, b;
        cond_ab(c - COND_AB, &a, &b);
        if ((int)(tr->pass % (uint32_t)b) != a - 1)
            return 0;
    } else if (c == COND_NFILL) {
        return !left || left > bar_now(s);
    } else if (c >= COND_FILL && c < COND_NFILL) {
        uint32_t span = bar_now(s);
        if (c >= COND_LAST) {
            int f, e;
            pat_loop(tpat(s, t), &f, &e);
            span = ((uint32_t)(tr->pos < e ? e - tr->pos : 1) * tr->grid_h + 1u) / 2u;
        }
        if (!left || left > span)
            return 0;
        if ((c - COND_FILL) & 3)
            return rng_next(&tr->rng) % 100u < 100u - 25u * (uint32_t)((c - COND_FILL) & 3);
    }
    return 1;
}

/* a skip component's verdict for this pass: a cycle of n passes (SK_N 9 = a random length each pass); mode 0
 * plays on the cycle's last pass, 1 skips the last pass and plays the others, 2 plays only the first */
static int skip_plays(seq_t *s, int t, int v)
{
    seq_trk_t *tr = &s->t[t];
    int n = SK_N(v), k;
    n = n >= 9 ? 1 + (int)(rng_next(&tr->rng) % 9u) : n + 1;
    k = (int)(tr->pass % (uint32_t)n);
    switch (SK_MODE(v)) {
    case 1: return k != n - 1;
    case 2: return k == 0;
    default: return k == n - 1;
    }
}

/* the components in force on a fresh step (or a kit hit: c0 / v0, c1 / v1): act[SC_x] = value + 1; the skips are
 * applied here (SC_SKIP_COMP gates the other component), their own verdicts come back as flags */
static void resolve_set(seq_t *s, int t, int c0, int v0, int c1, int v1, uint8_t *act, int *trig_ok, int *lock_ok)
{
    int k, c[2] = {(int)SC_OF(c0), (int)SC_OF(c1)}, v[2] = {v0, v1}, other_ok[2] = {1, 1};
    const int tc[2] = {(int)TC_OF(c0), (int)TC_OF(c1)};
    *trig_ok = *lock_ok = 1;
    for (k = 0; k < NSC; k++)
        act[k] = 0;
    if (!(c0 | c1))
        return;                                  /* (no trick: most steps) */
    for (k = 0; k < 2; k++)                      /* (a trick's own chance, #75: not this pass, as if it were none) */
        if (tc[k] && c[k] && !cond_plays(s, t, s->P->tcond[tc[k] - 1]))
            c[k] = SC_NONE;
    for (k = 0; k < 2; k++) {
        if (c[k] == SC_SKIP)
            *trig_ok &= skip_plays(s, t, v[k]);
        else if (c[k] == SC_SKIP_LOCK)
            *lock_ok &= skip_plays(s, t, v[k]);
        else if (c[k] == SC_SKIP_COMP)
            other_ok[1 - k] &= skip_plays(s, t, v[k]);
    }
    for (k = 0; k < 2; k++)
        if (c[k] > SC_NONE && !sc_is_skip(c[k]) && c[k] < NSC && other_ok[k])
            act[c[k]] = (uint8_t)(v[k] + 1);
}
static void resolve_comps(seq_t *s, int t, const step_t *st, int *trig_ok, int *lock_ok)
{
    resolve_set(s, t, st->comp, st->cval, st->comp2, st->cval2, s->t[t].act, trig_ok, lock_ok);
}

/* ramps and random: the degree offset for this pass. N = 2..6 iterations spread evenly over an octave (values
 * 0..4) or three octaves (5..8) of the brain's scale; the ramp resets after N passes, random picks one of the
 * N positions */
static int ramp_degree(seq_t *s, int t, int cv, int kind)
{
    seq_trk_t *tr = &s->t[t];
    int n, span, i;
    if (cv == SC_RANDOM_VAL)
        cv = (int)(rng_next(&tr->rng) % 9u);
    if (cv > 8)
        cv = 8;
    n = cv % 5 + 2;
    span = mask_len(scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR)) * (cv < 5 ? 1 : 3);
    if (kind == SC_RANDOM)
        i = (int)(rng_next(&tr->rng) % (uint32_t)n);
    else
        i = (int)(tr->pass % (uint32_t)n);
    i = i * span / n;
    return kind == SC_RAMP_DOWN ? -i : i;
}

/* ------------------------------------------------------------ the locks --- */
/* the MOD lane holding target (trk, param) now, -1 none (a pattern's lock on it waits) */
static int mod_owner(const seq_t *s, int trk, int param)
{
    uint16_t key = (uint16_t)(trk << 9 | param);
    for (int i = 0; i < s->mod_n; i++)
        if ((s->mod_own >> i & 1u) && s->mod_tgt[i] == key)
            return i;
    return -1;
}
#define RT_MOD 0x80u                  /* lane_rt_t trk: a MOD lane's runtime (the rest its target's track) */
/* a lock's value to the engine; the player's kept here too (s_player: the sequencer plays it, the engine never sees
 * it): a change lets the old player's notes go (players_follow_par, as KNOB 1 turned) */
static void player_switch(seq_t *s, int t, int ty, const seq_sink_t *o);
static void count(seq_t *s);
static void lock_send(seq_t *s, int t, int param, int v, const seq_sink_t *o)
{
    if (plp_index(param) >= 0) {      /* a player setting: the sequencer's (a new player: the switch at once, before the
                                       * step's notes go through it) */
        if (t >= 0 && t < NTRK) {
            s->steady = 0;
            s->pl_lock[t][plp_index(param)] = (uint8_t)(v == LOCK_NONE || (param == TP_PLAYER && v >= NPL) ? LOCK_NONE : (unsigned)v);
            if (param == TP_PLAYER && s_player(s, t) != s->player[t].type_seen) {
                count(s);             /* (a ramp's or a MOD lane's comes after the events, their count done) */
                player_switch(s, t, s_player(s, t), o);
                s->counted = 0;
            }
        }
        return;
    }
    if (o->lock)
        o->lock(o->ctx, t, param, v);
}
/* lane runtime r holds a value or a ramp from here (every write that gives it one says so): locks_tick looks at it */
static void lane_live(seq_t *s, const lane_rt_t *r)
{
    const unsigned i = (unsigned)(r - s->lrt);
    s->lanes_live[i >> 5] |= 1u << (i & 31u);
}
static void lock_put(seq_t *s, int t, const lane_t *l, lane_rt_t *r, int v, const seq_sink_t *o)
{
    if (v == SL_CUSTOM && l->param == TP_E2 && is_slice(s, l->trk & (LANE_MOD - 1u)) &&
        (l->trk >= LANE_MOD || (r->ramp && r->from != v && r->to != v)))
        v = SL_CUSTOM - 1;            /* (slices: custom only from a step's own lock. A lane left from another engine's
                                       * knob, a MOD lane or a ramp passing custom's value: 32, as it was) */
    if (r->applied == v)
        return;
    r->applied = (uint8_t)v;
    if (v != LOCK_NONE)
        lane_live(s, r);
    if (l->trk >= LANE_MOD)           /* a MOD lane: its target's */
        t = l->trk - (int)LANE_MOD;
    else if (s->mod_own && mod_owner(s, t, l->param) >= 0)
        return;                       /* (a MOD lane holds it: the value waits in applied till it lets go) */
    lock_send(s, t, l->param, v, o);
}

/* a lane that is gone (cleared, or its slot reused) still had a value on the engine: send it back to the knob */
static void lane_forget(seq_t *s, lane_rt_t *r, const seq_sink_t *o)
{
    int t = r->trk & ~RT_MOD;
    r->ramp = 0;
    if (r->applied != LOCK_NONE) {
        r->applied = LOCK_NONE;
        if ((r->trk & RT_MOD) || !s->mod_own || mod_owner(s, t, r->param) < 0)
            lock_send(s, t, r->param, LOCK_NONE, o);
    }
}

/* r's lane is gone: cleared, its slot reused, or a track's slice points (with the old lane's generation when another
 * project was loaded) */
static int lane_gone(const lane_t *l, const lane_rt_t *r) { return !l->used || r->gen != l->gen || lane_is_cuts(l); }

/* l's lane for step q's page (the same track, pattern and parameter; l itself on its own page): its index, -1 none */
static int lane_sib(const seq_t *s, int t, const lane_t *l, int q)
{
    for (int k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {
        const lane_t *o = &s->P->lane[k];
        if (lane_on(o, q) && o->trk == l->trk && o->pat == l->pat && o->param == l->param)
            return k;
    }
    return -1;
}
static int lock_step(const seq_t *s, int t, const lane_t *l, int p, int *len)   /* the step lane l is at: a drum's own */
{
    const int q = is_drum(s, t) ? drum_at(s, t, tp_dkey(l->param), len) : -1;
    return q < 0 ? p : q;
}
static void apply_locks(seq_t *s, int t, int p0, uint32_t L, const seq_sink_t *o)
{
    const tpat_t *tp = tpat(s, t);
    int k, p, len = pat_len(tp), nramp = 0;
    if (!lane_masks_ok)
        lane_masks_make(s);
    for (k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {   /* a new page: what another page's lane holds (a lock,
                                                      * a ramp) goes to this page's lane of the same parameter, first */
        const lane_t *l = &s->P->lane[k];
        lane_rt_t *r = &s->lrt[k], *n;
        int j;
        if (!l->used || l->trk != t || l->pat != s->ppat[t] || r->gen != l->gen ||
            (r->applied == LOCK_NONE && !r->ramp) || lane_is_note(l->param))
            continue;
        p = lock_step(s, t, l, p0, &len);
        if (lane_on(l, p) || (j = lane_sib(s, t, l, p)) < 0)
            continue;
        n = &s->lrt[j];
        if (n->gen != s->P->lane[j].gen) {   /* (as the loop below would: a fresh runtime) */
            lane_forget(s, n, o);
            n->gen = s->P->lane[j].gen;
            n->trk = l->trk;
            n->param = l->param;
        }
        n->applied = r->applied, n->ramp = r->ramp, n->from = r->from, n->to = r->to;
        n->len = r->len, n->hold = r->hold, n->age = r->age;
        lane_live(s, n);
        s->ramps |= n->ramp;
        r->applied = LOCK_NONE, r->ramp = 0;
    }
    for (k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {   /* (the track's lanes: lane_mask) */
        const lane_t *l = &s->P->lane[k];
        lane_rt_t *r = &s->lrt[k];
        int v, q, d;
        if (!l->used || l->trk != t)
            continue;
        len = pat_len(tp);
        p = lock_step(s, t, l, p0, &len);
        if (r->gen != l->gen) {
            lane_forget(s, r, o);     /* the slot was reused: the old lane's value goes back to the knob */
            r->gen = l->gen;
            r->trk = l->trk;
            r->param = l->param;
        }
        if (lane_is_note(l->param))
            continue;                 /* (a drum step's note and its sounds' velocities: fire_notes reads them) */
        if (l->pat != s->ppat[t]) {   /* another pattern's lane: the knob has it */
            lock_put(s, t, l, r, LOCK_NONE, o);
            r->ramp = 0;
            continue;
        }
        v = lane_on(l, p) ? l->val[LV(p)] : LOCK_NONE;   /* (another page's lane: none here, as an unlocked step) */
        if (v == LOCK_NONE) {
            if (!tp->shape && !step_empty(pat_st(s->P, tp, p)))
                lock_put(s, t, l, r, LOCK_NONE, o);   /* a step that plays, unlocked: the knob's value */
            continue;                 /* (shape: holds, or keeps ramping toward the next lock) */
        }
        r->ramp = 0;
        lock_put(s, t, l, r, v, o);
        if (!tp->shape || nramp >= RAMP_MAX)
            continue;
        {
            int sib[NQUART], w = LOCK_NONE;          /* (the lanes of the pattern's pages, found once) */
            for (int g = 0; g < NQUART; g++)
                sib[g] = g == lane_page(l) ? k : g * PAGE_STEPS < len ? lane_sib(s, t, l, g * PAGE_STEPS) : -1;
            for (d = 1; d < len; d++) {   /* the next locked step */
                q = (p + d) % len;
                if (sib[q / PAGE_STEPS] >= 0 && (w = s->P->lane[sib[q / PAGE_STEPS]].val[LV(q)]) != LOCK_NONE)
                    break;
            }
            if (d >= len || w == v)
                continue;
            q = w;                    /* (its value) */
        }
        r->from = (uint8_t)v;
        r->to = (uint8_t)q;
        r->len = (L >> 8) * (uint32_t)d;
        r->hold = r->len / 100u * (100u - (tp->shape > 100 ? 100u : tp->shape));
        r->age = 0;
        r->ramp = 1;                  /* (live: it holds v) */
        s->ramps = 1;
        nramp++;
    }
}

/* the lock ramps, a pattern's (shape) and a MOD lane's glide (RT_MOD): once a block, at its start (k 0: engine.c's
 * first call), never cutting the block. Their targets glide between: a synth's cutoff, resonance, engine knobs and
 * gains (~10 ms), the effects' knobs, the master's values and filters. (A pattern's ramps cut the stretches at
 * SY_CHUNK until 2026-11-26, four a block: rendered both ways, a ramp on a knit's cutoff, resonance, volume, level,
 * pan, a send, its wave, a kit's dynamic filter (low cut, compressor, drive, high cut), level and pan: the worst 2 ms
 * of the 8 kHz high-passed sound within 0.6 dB of the chunks', the two within -40 dB on a synth) */
static void ramp_send(seq_t *s, const lane_t *l, lane_rt_t *r, const seq_sink_t *o)
{
    if (r->age >= r->len) {
        lock_put(s, l->trk, l, r, r->to, o);
        r->ramp = 0;
    } else if (r->age > r->hold && r->len > r->hold) {
        int num = (int)((r->age - r->hold) >> 4), den = (int)((r->len - r->hold) >> 4);   /* samples >> 4: the product stays in an int */
        const int sh = lane_is_mod(l) ? lane_shape(l) : LS_LINEAR;
        int v;
        if (den < 1)
            den = 1;
        if (sh <= LS_LINEAR)
            v = (int)r->from + ((int)r->to - (int)r->from) * num / den;
        else                          /* a MOD lane's curve over the time left (lane_curve) */
            v = (int)r->from + (int)((float)((int)r->to - (int)r->from) * lane_curve(sh, (float)num / (float)den));
        lock_put(s, l->trk, l, r, v, o);
    }
}
/* each call: the ramps' time on (k 0: their values), and the lanes that are gone let go */
static void locks_tick(seq_t *s, uint32_t k, const seq_sink_t *o)
{
    unsigned i = 0;
    uint32_t m = s->lanes_live[0];
    s->ramps = 0;
    for (;; m &= m - 1u) {            /* (those with a value or a ramp, from the first on: most of the 96 have none) */
        lane_rt_t *r;
        const lane_t *l;
        while (!m) {
            if ((i = (i | 31u) + 1u) >= NLANE)
                return;
            m = s->lanes_live[i >> 5];
        }
        i = (i & ~31u) + (unsigned)__builtin_ctz(m);
        r = &s->lrt[i];
        if (!r->ramp && r->applied == LOCK_NONE) {
            s->lanes_live[i >> 5] &= ~(1u << (i & 31u));
            continue;                 /* (at rest: forgetting it, or a ramp, would do nothing) */
        }
        l = &s->P->lane[i];
        if (!l->used || r->gen != l->gen || (l->trk >= LANE_CUTS && lane_gone(l, r))) {   /* (lane_gone, most without the call) */
            lane_forget(s, r, o);
            continue;
        }
        if (!r->ramp)
            continue;
        s->ramps = 1;
        r->age += k;
        if (!k)
            ramp_send(s, l, r, o);
    }
}

static void locks_release(seq_t *s, const seq_sink_t *o)
{
    int i;
    for (i = 0; i < NLANE; i++) {
        lane_rt_t *r = &s->lrt[i];
        const lane_t *l = &s->P->lane[i];
        if (!lane_gone(l, r)) {
            r->ramp = 0;
            lock_put(s, l->trk, l, r, LOCK_NONE, o);
        } else
            lane_forget(s, r, o);
    }
}

/* ------------------------------------------------------- the MOD track --- */
static uint32_t adv_k;                /* seq_advance's stretch (samples): a glide starting at its end counts from there */
static uint8_t mod_deferred;           /* fresh glides waiting for the track's locks at this tick */
/* (seq.h seq_mod_hand, pattern.h AUX_MOD) its lanes are pool lanes on the MOD pattern the scene picks; mod_tick steps
 * them on the sixteenths, mod_step applies a step, locks_tick runs their glides with the locks' ramps */
static int mod_active(const seq_t *s, int k)       /* lane k's place among the lanes playing, -1 none */
{
    for (int i = 0; i < s->mod_n; i++)
        if (s->mod_lane[i] == k)
            return i;
    return -1;
}
/* what the pattern's own lanes hold on target (trk, param) now (a lock in force, waiting while a MOD lane holds it),
 * LOCK_NONE: the knob's */
static int mod_under(const seq_t *s, int trk, int param)
{
    if (trk >= NSEQT)
        return LOCK_NONE;
    for (int k = 0; k < NLANE; k++) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->trk == trk && l->param == param && s->lrt[k].gen == l->gen && s->lrt[k].applied != LOCK_NONE)
            return s->lrt[k].applied;
    }
    return LOCK_NONE;
}
/* lane i lets go of its target (a hand on its knob, a mute, "-", a pattern without it, the lane gone): the pattern's
 * lock in force, or the knob's value, back (the target glides there: its own slew) */
static void mod_let_go(seq_t *s, int i, const seq_sink_t *o)
{
    lane_rt_t *r = &s->lrt[s->mod_lane[i]];
    int trk = s->mod_tgt[i] >> 9, param = s->mod_tgt[i] & 511, u;
    s->mod_own &= (uint8_t)~(1u << i);
    r->ramp = 0;
    u = mod_under(s, trk, param);
    if (r->applied != LOCK_NONE || u != LOCK_NONE) {
        r->applied = LOCK_NONE;
        lock_send(s, trk, param, u, o);
    }
}
static int mod_selector(int param)
{
    return param == TP_O2SHAPE ? TP_O2WAVE : param >= TP_LSPEED && param <= TP_LX2 ? TP_LTYPE : -1;
}
/* the value lane i's target has now: its own, the pattern's lock, or the effective unlocked value */
static int mod_now(const seq_t *s, int i, const seq_sink_t *o)
{
    const lane_rt_t *r = &s->lrt[s->mod_lane[i]];
    int trk = s->mod_tgt[i] >> 9, param = s->mod_tgt[i] & 511, u;
    if (r->applied != LOCK_NONE)
        return r->applied;
    if ((u = mod_under(s, trk, param)) != LOCK_NONE)
        return u;
    if (trk == MODT_MST)
        return s->mst && param < 32 ? s->mst[param] : 64;
    if (trk < NTRK && tp_is_player_control(param))
        return s_pp(s, trk, param);
    if (trk < NTRK && o->mod_base && !is_drum(s, trk)) {
        const int p = mod_selector(param);
        if (p >= 0) {
            /* Lookahead can have queued the selector's lock ahead of the synth. */
            int selector = seq_mod_value(s, trk, p);
            if (selector < 0)
                selector = mod_under(s, trk, p);
            if (selector == LOCK_NONE)
                selector = s->par[trk][p];
            return o->mod_base(s->par[trk], param, selector);
        }
    }
    return trk < NALLTRK && param < NTP ? s->par[trk][param] : 0;
}
int seq_mod_value(const seq_t *s, int trk, int param)
{
    int i = mod_owner(s, trk, param);
    return i < 0 || s->lrt[s->mod_lane[i]].applied == LOCK_NONE ? -1 : s->lrt[s->mod_lane[i]].applied;
}
/* the lanes of MOD pattern np (-1 none) read: the ones staying keep their state; the others let go, unless a lane of
 * the new pattern has the same target: that one carries on from the value (it holds it till its own values) */
static void mod_read(seq_t *s, int np, const seq_sink_t *o)
{
    uint8_t ix[NMODL], own = 0, held = 0;
    uint16_t tg[NMODL];
    int n = np >= 0 && np < NPATT ? mod_lanes(s->P->lane, np, ix) : 0, i, j, k;
    for (j = 0; j < n; j++)
        tg[j] = (uint16_t)(lane_mod_tgt(&s->P->lane[ix[j]]) << 9 | s->P->lane[ix[j]].param);
    for (i = 0; i < s->mod_n; i++) {
        for (j = 0; j < n && ix[j] != s->mod_lane[i]; j++)
            ;
        if (j < n) {
            own |= (uint8_t)((s->mod_own >> i & 1u) << j);
            held |= (uint8_t)((s->mod_held >> i & 1u) << j);
            continue;
        }
        for (j = 0; j < n && tg[j] != s->mod_tgt[i]; j++)
            ;
        if (j == n && (s->mod_own >> i & 1u))
            mod_let_go(s, i, o);
    }
    for (j = 0; j < n; j++) {
        const lane_t *l = &s->P->lane[ix[j]];
        lane_rt_t *r = &s->lrt[ix[j]];
        if (r->gen != l->gen || r->trk != (RT_MOD | (uint8_t)lane_mod_tgt(l)) || r->param != l->param) {
            lane_forget(s, r, o);     /* (the slot's last use let go) */
            r->gen = l->gen;
            r->trk = (uint8_t)(RT_MOD | lane_mod_tgt(l));
            r->param = l->param;
        }
        for (k = 0; k < NLANE; k++) {  /* another MOD lane's value on the target: this one's now (it carries on) */
            lane_rt_t *q = &s->lrt[k];
            if (k != ix[j] && (q->trk & RT_MOD) && q->applied != LOCK_NONE &&
                ((q->trk & ~RT_MOD) << 9 | q->param) == tg[j]) {
                if (r->applied == LOCK_NONE) {
                    r->applied = q->applied;
                    lane_live(s, r);
                }
                q->applied = LOCK_NONE;
                q->ramp = 0;
                own |= (uint8_t)(1u << j);
            }
        }
    }
    for (j = 0; j < n; j++) {
        s->mod_lane[j] = ix[j];
        s->mod_tgt[j] = tg[j];
    }
    s->mod_n = (uint8_t)n;
    s->mod_own = own;
    s->mod_held = held;
    s->mod_pat = (uint8_t)(np >= 0 && np < NPATT ? np : 0xFF);
    s->mod_epoch = lane_epoch;
}
/* lane i from where the pattern is (its step mod_pos, el samples into it): its last value at or before the step (pv)
 * and its next (q). A glide with a next value ramps from the value now (at a value's own step, from it) to the next
 * over the time left; a step lane, or a glide past its last value, sets the last; before the first a glide ramps from
 * where the target is, a step lane lets go (none: the knob's). Its ramp's value is sent once a block (locks_tick) */
static void mod_plan(seq_t *s, int i, uint32_t el, int defer, const seq_sink_t *o)
{
    const modpat_t *mp = &s->P->mod[s->mod_pat % NPATT];
    const int p = s->mod_pos, len = md_len(mp) < 1 ? 1 : md_len(mp) > MOD_STEPS ? MOD_STEPS : md_len(mp), k = s->mod_lane[i];
    const lane_t *l = &s->P->lane[k];
    lane_rt_t *r = &s->lrt[k];
    uint32_t L = (six_q8(s) >> 8) * (uint32_t)mod_scale_six(mp->scale), left;   /* a step, samples */
    int pv, q, gl, v, sib[NQUART];
    if (!l->used || r->gen != l->gen || p >= len)
        return;
    for (int g = 0; g < NQUART; g++)                /* (its pages' lanes: the first is l) */
        sib[g] = g * PAGE_STEPS < len ? mod_lane_pg(s->P->lane, k, g * PAGE_STEPS) : -1;
#define MV(x) (sib[(x) / PAGE_STEPS] < 0 ? (int)LOCK_NONE : (int)s->P->lane[sib[(x) / PAGE_STEPS]].val[LV(x)])
    for (pv = p; pv >= 0 && MV(pv) == LOCK_NONE; pv--)
        ;
    for (q = p + 1; q < len && MV(q) == LOCK_NONE; q++)   /* its next value in this pass */
        ;
    gl = lane_glide(l) && q < len;
    if (pv < 0 && !gl) {              /* (a step lane before its first value) */
        if (s->mod_own >> i & 1u)
            mod_let_go(s, i, o);
        return;
    }
    const int trk = s->mod_tgt[i] >> 9;
    if (defer && gl && pv < 0 && r->applied == LOCK_NONE && trk < NTRK && !is_drum(s, trk) &&
        (tp_is_player_control(l->param) || (o->mod_base && mod_selector(l->param) >= 0))) {
        mod_deferred |= (uint8_t)(1u << i);
        return;
    }
    v = gl && (pv < p || el) ? mod_now(s, i, o) : MV(pv);
    if (!(s->mod_own >> i & 1u)) {
        s->mod_own |= (uint8_t)(1u << i);   /* (it holds it from here: sent, whatever was there) */
        r->applied = LOCK_NONE;
    }
    r->ramp = 0;
    lock_put(s, l->trk, l, r, v, o);
    left = L * (uint32_t)(q - p);
    left = left > el + 1u ? left - el : 1u;
    if (!gl || MV(q) == v)
        return;
    r->from = (uint8_t)v;
    r->to = (uint8_t)MV(q);
#undef MV
    r->len = left;
    r->hold = 0;
    r->age = 0u - adv_k;              /* (locks_tick adds this call's stretch, which ended here: from 0) */
    r->ramp = 1;
    s->ramps = 1;
    lane_live(s, r);
}
/* Start the glides after same-tick locks, before the track sounds its notes.
 * t is -1 for any remaining lanes whose tracks did not step on this tick. */
static void mod_finish(seq_t *s, int t, const seq_sink_t *o)
{
    for (unsigned pending = mod_deferred; pending; pending &= pending - 1u) {
        const int i = __builtin_ctz(pending);
        if (t >= 0 && (s->mod_tgt[i] >> 9) != t)
            continue;
        mod_deferred &= (uint8_t)~(1u << i);
        mod_plan(s, i, 0, 0, o);
    }
}
/* the step mod_pos begins: each lane with a value there (it takes its target back from a hand), and at step 1 a glide
 * to its first value from where the target is */
static void mod_step(seq_t *s, const seq_sink_t *o)
{
    for (int i = 0; i < s->mod_n; i++) {
        const lane_t *l = &s->P->lane[s->mod_lane[i]];
        if (mod_val_at(s->P->lane, s->mod_lane[i], s->mod_pos) != LOCK_NONE)
            s->mod_held &= (uint8_t)~(1u << i);
        else if (s->mod_pos || !lane_glide(l) || (s->mod_held >> i & 1u))
            continue;
        mod_plan(s, i, 0, 1, o);
    }
}
static int mod_want(const seq_t *s, int sc)          /* scene sc's MOD pattern, -1 none */
{
    int w = (int)s->P->scene_mod[sc % NSCENE] - 1;
    return w >= NPATT ? -1 : w;
}
static int mod_cur(const seq_t *s) { return s->mod_pat < NPATT ? s->mod_pat : -1; }
/* a sixteenth (six_tick; line: a bar line): a restart (a start, a scene with another MOD pattern) or the scene's MOD
 * pattern picked anew at the bar line from step 1, else the next step when the step's sixteenths are done */
static void mod_tick(seq_t *s, int line, const seq_sink_t *o)
{
    int want = mod_want(s, s->scene), len;
    if (s->mod_new || (line && want != mod_cur(s))) {
        s->mod_new = 0;
        mod_read(s, want, o);
        s->mod_pos = 0;
        s->mod_six = 0;
    } else {
        if (s->mod_pat >= NPATT)
            return;
        if (++s->mod_six < mod_scale_six(s->P->mod[s->mod_pat].scale))
            return;
        s->mod_six = 0;
        s->mod_pos++;
    }
    if (s->mod_pat >= NPATT)
        return;
    len = md_len(&s->P->mod[s->mod_pat]);
    if (s->mod_pos >= (len < 1 ? 1 : len > MOD_STEPS ? MOD_STEPS : len))
        s->mod_pos = 0;
    if (!(s->mute >> MOD_BIT & 1u))
        mod_step(s, o);
}
/* each call (seq_advance, after the steps): lanes added or removed read again; the mute lets go (reverting), its end
 * and an edit (seq.h mod_edit) plan the lanes again from where the pattern is */
static void mod_change(seq_t *s, const seq_sink_t *o)
{
    int m = s->mute >> MOD_BIT & 1u, i;
    count(s);
    if (s->mod_pat < NPATT && s->mod_epoch != lane_epoch) {   /* (lanes added or removed) */
        mod_read(s, s->mod_pat, o);
        s->mod_edit = 1;
    }
    if (m) {
        for (i = 0; i < s->mod_n; i++)
            if (s->mod_own >> i & 1u)
                mod_let_go(s, i, o);
    } else if (s->mod_muted)
        s->mod_edit = 1;
    s->mod_muted = (uint8_t)m;
    if (s->mod_edit && !m && s->playing && !s->mod_new && s->mod_pat < NPATT) {
        uint32_t six = six_q8(s) >> 8, to = s->six_to_next >> 8,
                 el = (uint32_t)s->mod_six * six + (to < six ? six - to : 0);
        for (i = 0; i < s->mod_n; i++)
            if (!(s->mod_held >> i & 1u))
                mod_plan(s, i, el, 0, o);
    }
    s->mod_edit = 0;
}
static inline __attribute__((always_inline)) void mod_update(seq_t *s, const seq_sink_t *o)
{
    if ((s->mute >> MOD_BIT & 1u) | s->mod_muted | s->mod_edit || (s->mod_pat < NPATT && s->mod_epoch != lane_epoch))
        mod_change(s, o);             /* (else it would change nothing) */
}
/* the knobs turned by hand (seq_mod_hand): a lane playing lets go until its next value; a lane not playing lets go */
static void mod_hands(seq_t *s, const seq_sink_t *o)
{
    for (int h = 0; h < s->mod_hn; h++)
        for (int k = 0; k < NLANE; k++) {
            lane_rt_t *r = &s->lrt[k];
            int i, trk = r->trk & ~RT_MOD;
            if (!(r->trk & RT_MOD) || (trk << 9 | r->param) != s->mod_hq[h])
                continue;
            if ((i = mod_active(s, k)) >= 0) {
                s->mod_held |= (uint8_t)(1u << i);
                mod_let_go(s, i, o);
            } else if (r->applied != LOCK_NONE) {
                r->applied = LOCK_NONE;
                r->ramp = 0;
                lock_send(s, trk, r->param, mod_under(s, trk, r->param), o);
            }
        }
    s->mod_hn = 0;
}
void seq_mod_hand(seq_t *s, int trk, int param)
{
    uint16_t key = (uint16_t)(trk << 9 | param);
    for (int i = 0; i < s->mod_hn; i++)
        if (s->mod_hq[i] == key)
            return;
    if (s->mod_hn < 4)
        s->mod_hq[s->mod_hn++] = key;
}

/* ------------------------------------------------------------- the bend --- */
static void bend_start(seq_t *s, int t, int sh, uint32_t L)
{
    seq_trk_t *tr = &s->t[t];
    tr->bend_amp = 200;
    if (sh == 8)
        sh = (int)(rng_next(&tr->rng) % 8u);
    else if (sh >= 9) {
        sh = 0;
        tr->bend_amp = (int16_t)((int)(rng_next(&tr->rng) % 401u) - 200);
    }
    tr->bend_shape = (uint8_t)sh;
    tr->bend_t = 0;
    tr->bend_len = L >> 8;
    tr->bend_on = 1;
    s->bends |= (uint16_t)(1u << t);
}

static int bend_cents(const seq_trk_t *tr)
{
    uint32_t x = tr->bend_len ? tr->bend_t * 256u / tr->bend_len : 255u;
    int tri, amp = tr->bend_amp, c = 0;
    if (x > 255u)
        x = 255u;
    tri = x < 128u ? (int)x * 2 : (int)(255u - x) * 2;
    switch (tr->bend_shape) {
    case 0: c = -amp * tri / 256; break;                      /* down-up */
    case 1: c = amp * tri / 256; break;                       /* up-down */
    case 2: c = -amp * (tri * tri / 256) / 256; break;        /* bump down */
    case 3: c = amp * (tri * tri / 256) / 256; break;         /* bump up */
    case 4: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)x / (127 * 256); break;            /* spring out */
    case 5: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)(255u - x) / (127 * 256); break;   /* spring in */
    case 6: c = -amp * (int)x / 256; break;                   /* fade down */
    default: c = amp * (int)x / 256; break;                   /* fade up */
    }
    return c;
}

static void bends_tick(seq_t *s, uint32_t k, const seq_sink_t *o)
{
    for (uint32_t m = s->bends; m; m &= m - 1u) {   /* (the tracks one was started on) */
        const int t = __builtin_ctz(m);
        seq_trk_t *tr = &s->t[t];
        int c;
        if (!tr->bend_on) {
            s->bends &= (uint16_t)~(1u << t);
            continue;
        }
        tr->bend_t += k;
        if (tr->bend_t >= tr->bend_len) {
            tr->bend_on = 0;
            c = 0;
        } else
            c = bend_cents(tr);
        if (c != tr->bend_last || !tr->bend_last_set) {
            tr->bend_last = (int16_t)c;
            tr->bend_last_set = 1;
            if (o->bend)
                o->bend(o->ctx, t, c);
        }
    }
}

/* ------------------------------------------------------------ the bar --- */
/* scene k's patterns and mutes; with harmony, its key, scale and chord too */
static void scene_read(seq_t *s, int k, uint8_t *next, int harmony)
{
    const scene_t *sc = &s->P->scene[k];
    int t;
    for (t = 0; t < NSEQT; t++)
        next[t] = sc->pat[t] < NPATT ? sc->pat[t] : 0;
    s->mute = sc->mute;
    for (t = 0; t < NKITM; t++)
        s->kmute[t] = sc->kmute[t];
    if (harmony) {
        s->brain_key = (uint8_t)(sc->brain_key % 12);
        s->brain_scale = sc->brain_scale < NBS ? sc->brain_scale : BS_MAJOR;
        s->brain_deg = sc->brain_deg;
        brain_chord_from_deg(s);          /* a scene stores the degree, not the chord: the triad on it */
    }
    s->wv_ppat = (uint8_t)(sc->weave % NPATT);
    s->scene = (uint8_t)k;
}

static int song_plays(const seq_t *s) { return s->song_on && s->P->song.len > 0; }

/* a scene cued to every 2 or 4 bars (cue_end): the sixteenths from the bar line at sixteenth AT (counted from the start)
 * to the one it lands on; 0: that one, as for the next bar */
static uint32_t cue_more(const seq_t *s, uint32_t at)
{
    const uint32_t n = s->cue_end > 1 ? s->cue_end : 1u, bar = bar_now(s), past = at / bar % n;
    return past ? (n - past) * bar : 0u;
}

/* sixteenths to the next scene change, the one starting now counted (0: none known). The song's: the end of the
 * slots playing this scene (a slot with the same scene after it carries on; the song's end, unlooped, is one); a
 * scene cued: its bar line, or track 1's span's end */
static uint32_t to_change(const seq_t *s)
{
    uint32_t in_bar = bar_now(s) - s->in_bar;
    if (song_plays(s) && s->cue < NSCENE && s->cue != s->scene)   /* a scene cued over the song: its bar line */
        return in_bar;
    if (song_plays(s)) {
        const song_t *sg = &s->P->song;
        int k = s->song_pos < sg->len ? s->song_pos : 0, n, sc = sg->slot[k].scene;
        uint32_t left = (s->song_rep > 1 ? s->song_rep - 1u : 0u) * bar_now(s) + in_bar;
        for (n = 0; n < sg->len; n++) {
            if (++k >= sg->len) {
                if (!sg->loop)
                    return left;
                k = 0;
            }
            if (sg->slot[k].scene != sc)
                return left;
            left += (sg->slot[k].rep ? sg->slot[k].rep : 1u) * bar_now(s);
        }
        return 0;
    }
    if (s->cue < NSCENE && s->cue != s->scene)
        return s->cue_end != 1 ? in_bar + cue_more(s, s->step_tick + in_bar) : s->bar_len > s->bar_six ? s->bar_len - s->bar_six : 1u;
    return 0;
}

static void step_arp_end(seq_t *s, int t, const seq_sink_t *o);
static void cut_start(seq_t *s, const seq_sink_t *o)   /* the song's cut: the steps' notes, rolls and arps end */
{
    for (int t = 0; t < NTRK; t++) {
        cancel_offs(s, t, o);
        s->player[t].nsroll = 0;
        if (s->player[t].nsq)
            step_arp_end(s, t, o);
    }
}
/* the song's cut and the riser, once a sixteenth: the cut at the end of the slot playing; rising to the nearest slot's
 * end ahead with a RISE whose bars reach here, else the tail of the slot before (from the start of the one playing) */
static void riser_plan(seq_t *s, const seq_sink_t *o)
{
    const uint8_t was = s->cut;
    static const uint8_t RISE_BARS[NRISE] = {0, 1, 2, 4};
    const song_t *sg = &s->P->song;
    int k, j, n;
    uint32_t left, rep, gone, bar = bar_now(s), tail;
    s->rise_kind = 0;
    s->cut = 0;
    if (!song_plays(s))
        return;
    k = s->song_pos < sg->len ? s->song_pos : 0;
    rep = sg->slot[k].rep ? sg->slot[k].rep : 1u;
    left = (s->song_rep > 1 ? s->song_rep - 1u : 0u) * bar + bar - s->in_bar;   /* (to slot k's end, this one counted) */
    gone = rep * bar > left ? rep * bar - left : 0u;                  /* (since its start, before this one) */
    n = slot_cut(&sg->slot[k]);       /* the cut: what the steps hold ends as it starts */
    if (n && left <= (n == 3 ? bar : (uint32_t)n * (uint32_t)meter_beat(meter_of(sg->meter)))) {
        s->cut = 1;
        if (!was)
            cut_start(s, o);
    }
    for (j = k, n = 0; n < sg->len; n++) {
        uint32_t len = RISE_BARS[sg->slot[j].rise] * bar, r;
        if (len && left <= len) {
            s->rise_at = (uint16_t)(len - left);
            s->rise_len = (uint16_t)len;
            s->rise_kind = 1;
            return;
        }
        if (++j >= sg->len) {
            if (!sg->loop)
                break;
            j = 0;
        }
        r = sg->slot[j].rep ? sg->slot[j].rep : 1u;
        if (left + r * bar > 4u * METER_MAX)
            break;
        left += r * bar;
    }
    if (!k && !sg->loop)
        return;
    k = (k ? k : sg->len) - 1;        /* the slot before: its riser's tail */
    n = slot_tail(&sg->slot[k]);
    tail = n < 2 ? (uint32_t)n * 4u : (uint32_t)(n - 1) * bar_now(s);   /* (cut, a beat, a bar, 2 bars) */
    if (sg->slot[k].rise && gone < tail) {
        s->rise_at = (uint16_t)gone;
        s->rise_len = (uint16_t)tail;
        s->rise_kind = 2;
    }
}

/* looping a change: the slot the loop starts in and the bars already gone in it (*from, *bars_in); its length in bars
 * (0: nothing to loop). The lead-in counts back across slots (past the first: from the song's end, if it loops);
 * the bars after the change end with the song, if it ends first */
static int cl_plan(const seq_t *s, int *from, int *bars_in)
{
    const song_t *sg = &s->P->song;
    int k = s->cl_slot, need = s->cl_lead, i = k, n, after = 0;
    if (k >= sg->len)
        return 0;
    *from = k;
    *bars_in = 0;
    for (n = 0; need > 0 && n < sg->len; n++) {
        int r;
        if (--i < 0) {
            if (!sg->loop)
                break;
            i = sg->len - 1;
        }
        if (i == k)
            break;
        r = sg->slot[i].rep ? sg->slot[i].rep : 1;
        *from = i;
        if (r >= need) {
            *bars_in = r - need;
            need = 0;
        } else
            need -= r;
    }
    n = s->cl_lead - need;            /* (the lead-in there is) */
    for (i = k, need = CL_AFTER; need > 0 && i < sg->len; i++) {
        int r = sg->slot[i].rep ? sg->slot[i].rep : 1;
        after += r < need ? r : need;
        need -= r;
    }
    if (need > 0 && sg->loop)
        after += need;
    return n + after;
}

/* the start, or the bar's end: the song, a cued scene or cued patterns decide each track's next
 * pattern. Returns the tracks whose pattern changed (bit t); *end = the song (its loop off) is over */
static uint32_t bar_end(seq_t *s, int start, const seq_sink_t *o, int *end)
{
    uint8_t next[NSEQT];
    uint32_t changed = 0;
    int t, scene_now = -1;
    for (t = 0; t < NSEQT; t++)
        next[t] = s->ppat[t];
    if (!start && s->cue < NSCENE && s->cue != s->scene && song_plays(s)) {   /* a scene's key while the song plays:
                                                  * the scene, as cued, and the song stops following its slots */
        scene_now = s->cue;
        s->cue = 0xFF;
        s->song_on = 0;
    } else if (song_plays(s)) {
        const song_t *sg = &s->P->song;
        int k = s->song_pos < sg->len ? s->song_pos : 0;   /* (a start: the slot song_pos names, the UI's pick) */
        if (start) {
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        } else if (s->song_rep > 1) {
            s->song_rep--;
        } else {
            k = s->song_pos + 1;
            if (k >= sg->len) {
                if (!sg->loop) {
                    *end = 1;
                    k = s->song_pos;
                } else
                    k = 0;
            }
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        }
        s->song_pos = (uint8_t)k;
        scene_now = sg->slot[k].scene;               /* (5 bits: always a scene) */
        s->cue = 0xFF;
    } else if (s->cue < NSCENE) {
        scene_now = s->cue;
        s->cue = 0xFF;
    }
    if (scene_now >= 0 && mod_want(s, scene_now) != mod_cur(s))   /* (the same MOD pattern: it carries on) */
        s->mod_new = 1;
    if (scene_now >= 0 && (start || scene_now != s->scene || song_plays(s))) {
        /* a song reads its scene every bar: the chord playing stays until the scene changes */
        scene_read(s, scene_now, next, start || scene_now != s->scene);
        if (o->scene)
            o->scene(o->ctx, scene_now);
    }
    for (t = 0; t < NSEQT; t++)
        if (s->pcue[t] < NPATT) {
            next[t] = s->pcue[t];
            s->pcue[t] = 0xFF;
        }
    for (t = 0; t < NSEQT; t++)
        if (next[t] != s->ppat[t] || s->t[t].none != trk_off(s, t)) {   /* (into or out of "-": from step 1, or still) */
            s->ppat[t] = next[t];
            changed |= 1u << t;
        }
    return changed;
}

static void bar_len_update(seq_t *s)
{
    const tpat_t *p = tpat(s, 0);
    uint32_t span = (uint32_t)loop_len(p) * (uint32_t)ts_halves(p) / 2u;
    s->bar_len = span < bar_now(s) ? bar_now(s) : span;
}

static int ext_tps(const seq_t *s, int t)   /* external clock ticks a step of track t */
{
    return 3 * ts_halves(tpat(s, t));
}

static void ext_arm(seq_t *s, int t) { s->t[t].ext_ticks = (uint8_t)(ext_tps(s, t) - 1); }   /* the next tick fires */

/* now, in half-sixteenths since the start, Q8: the clock every track's phase is counted on */
float seq_song_six(const seq_t *s, uint32_t round)
{
    float p;
    if (!s->playing || TICKS(s) || s->count_in || s->six_to_next == NEVER)
        return -1.0f;
    p = (float)(s->step_tick % round) - (float)s->six_to_next / (float)six_q8(s);   /* (step_tick: the next one's) */
    return p < 0.0f ? p + (float)round : p;
}
static uint32_t now_h8(const seq_t *s)
{
    uint32_t six = six_q8(s) >> 9, frac = 0;            /* (six: samples a 1/512 of a sixteenth, Q8) */
    if (s->six_to_next != NEVER && six)
        frac = s->six_to_next / six;
    if (frac > 512u)
        frac = 512u;
    return (s->step_tick << 9) - frac;
}
/* half-sixteenths (Q8) to samples (Q8), without overflowing */
static uint32_t h8_to_q8(const seq_t *s, uint32_t h8)
{
    uint32_t six = six_q8(s), hi = six >> 9, lo = six & 511u;
    return h8 * hi + (h8 * lo >> 9);
}
static void origins_zero(seq_t *s)                       /* the transport (re)starts: every track's step 1 is now */
{
    for (int t = 0; t < NSEQT; t++)
        s->t[t].origin_h8 = 0;
}

static void kit_rt_clear(seq_t *s, int t)    /* no pulse, hold or ratchet running (a stop, a reset) */
{
    if (t >= NTRK)
        return;
    for (int i = 0; i < NDRUM; i++) {
        s->krt[t][i].stall = 0;
        s->krt[t][i].n = 0;
        s->krt[t][i].flam = 0;
    }
    s->ksub[t] = 0;
}
/* the next step is at, the kth since the track's step 1 (nstep counts on to it: fire_step adds how far the pattern goes) */
static void grid_go(seq_t *s, int t, uint32_t at, uint32_t k)
{
    seq_trk_t *tr = &s->t[t];
    tr->jump_to = (uint16_t)at;
    tr->nstep = k - (loop_after(tpat(s, t), tr->pos, 0) == (int)at ? 1u : at - tr->pos);
}
/* the scale or the length changed under a running track: put it where it would be had it always run so since
 * its step 1. On that grid now: that step plays now; between two of its steps: the next one, on time. */
static void resync(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    uint32_t h = (uint32_t)ts_halves(tp), len = (uint32_t)loop_len(tp), d = h << 8, e, g, rem, k, was_h;
    if (!tr->started || !tr->grid_h || (tr->grid_h == h && tr->grid_len == len - 1u))
        return;
    was_h = tr->grid_h;
    tr->grid_h = (uint8_t)h;
    tr->grid_len = (uint8_t)(len - 1u);
    if (TICKS(s) || tr->to_next == NEVER)
        return;
    e = now_h8(s) - tr->origin_h8;
    g = e / d;
    rem = e - g * d;
    if (rem < 16u && was_h == h && tr->to_next > six_q8(s) >> 2)
        rem = 16u;                           /* (that step has played, its length alone changed: the next one; played
                                              * twice, the track ran a step late from there) */
    k = rem < 16u ? g : g + 1u;              /* (just past one of its steps, by a block or so: that step, now) */
    tr->stall = 0;
    kit_rt_clear(s, t);
    tr->loop_on = 0;
    tr->off_q8 = 0;
    grid_go(s, t, (uint32_t)loop_from(tp) + k % len, k);
    {   /* timed from the next sixteenth, whose time is exact (a track's step 1 is always on a sixteenth) */
        uint32_t target = tr->origin_h8 + k * d, b6 = s->step_tick << 9, half = six_q8(s) >> 1;
        if (target >= b6)
            tr->to_next = s->six_to_next + h8_to_q8(s, target - b6);
        else
            tr->to_next = s->six_to_next > half ? s->six_to_next - half : 0u;   /* the half before it */
        if (rem < 16u)
            tr->to_next = 0;
    }
}

static void track_reset(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int k;
    tr->started = 0;
    tr->dir_was = DIR_FWD;
    tr->start_at = 0;
    tr->pos = 0;
    tr->nstep = 0;
    tr->grid_h = tr->grid_len = 0;
    tr->origin_h8 = now_h8(s);
    tr->pass = 0;
    tr->st_seed_pit = st_hash(0x1234567u ^ (uint32_t)(t + 1) * 0x9E3779B9u);
    tr->st_seed_rh = st_hash(0x89ABCDEFu ^ (uint32_t)(t + 1) * 0x85EBCA6Bu);
    tr->st_cycle = 0;
    tr->st_cyc = 0;
    tr->st_step = 0;
    tr->st_pool_epoch = 0;
    tr->st_pool_lane = 0xFF;
    tr->st_cover = 0;
    tr->st_last_note = 0;
    tr->stall = 0;
    tr->ratchet = tr->ratchets = 0;
    kit_rt_clear(s, t);
    tr->jump_to = 0xFFFF;
    tr->bq_go = 0xFF;
    tr->loop_on = 0;
    tr->ramp_deg = 0;
    skip_clear(tr);
    tr->sub_to_next = NEVER;
    ext_arm(s, t);                    /* the first clock is the downbeat */
    tr->off_q8 = 0;
    tr->age = 0;
    for (k = 0; k < NSC; k++)
        tr->act[k] = 0;
}

static void restart(seq_t *s, uint32_t tracks)   /* tracks whose pattern switched: from step 1 */
{
    int t;
    for (t = 0; t < NSEQT; t++) {
        if (!(tracks >> t & 1u))
            continue;
        track_reset(s, t);
        s->t[t].none = (uint8_t)trk_off(s, t);
        s->t[t].to_next = TICKS(s) || s->t[t].none ? NEVER : 0;
    }
    if (tracks & 1u) {
        bar_len_update(s);
        s->bar_six = 0;
        s->bar_fresh = 1;
    }
}

/* ------------------------------------------------------------- a step --- */
/* extend: a take at step p, the last of its pattern (not of a crop of it): a bar more (0: the pattern doesn't grow) */
static int ext_grow(seq_t *s, int t, int p, int commit)
{
    tpat_t *tp = tpat(s, t);
    const int len = pat_len(tp);
    int f, e;
    if (!((s->rec_extend || s->ext_ok) && s->ext_noted && s->rec && s->playing && !s->count_in && !s->rec_wait &&
          t == s->rec_target && !(t < NTRK && s->t[t].loop_on)))
        return 0;
    pat_loop(tp, &f, &e);
    if (f != 0 || e != len || p + 1 != len || len >= NSTEP)
        return 0;
    if (commit) {
        const int b = bar_steps(s, tp), n = len / b * b + b;
        if (!s->ext_len0) {
            s->ext_len0 = (uint8_t)len;
            s->ext_trk = (uint8_t)t;
            s->ext_pat = s->ppat[t];
        }
        tp_len_set(tp, n > NSTEP ? NSTEP : n);
    }
    return 1;
}
/* the next step: a jump, the punch loop's span, or the next one; wrapped = a new pass begins (the
 * pattern's end, the loop going back to its start, or a jump back or stay: a jump loop counts its passes, so
 * the conditions, skips and ramps keep moving inside it) */
static int next_pos(seq_t *s, int t, tpat_t *tp, int *wrapped, int commit)
{
    seq_trk_t *tr = &s->t[t];
    int len = pat_len(tp), p = tr->pos, n;
    *wrapped = 0;
    if (tr->bq_go != 0xFF) {                          /* a bar jump or loop waits for the bar line (every 16 steps, the loop's or the pattern's end) */
        int f, e;
        pat_loop(tp, &f, &e);
        if ((p + 1) % 16 == 0 || p + 1 >= e) {
            n = (int)((tr->bq_go == SEQ_GO_ON ? tr->nstep + 1u : tr->bq_go) % (uint32_t)len);
            *wrapped = n <= p;
            if (!commit)
                return n;
            if (tp->lstart != tr->bq_f || tp->lend != tr->bq_e)
                s->crop_dirty = 1;
            tp->lstart = tr->bq_f;
            tp->lend = tr->bq_e;
            tr->grid_len = (uint8_t)(loop_len(tp) - 1);
            tr->bq_go = 0xFF;
            tr->jump_to = 0xFFFF;
            return n;
        }
    }
    if (tr->jump_to != 0xFFFF) {
        n = tr->jump_to % len;
        tr->jump_to = 0xFFFF;
        *wrapped = n <= p;
        return n;
    }
    if (ext_grow(s, t, p, commit))
        return p + 1;
    if (t < NTRK && tr->loop_on) {
        int from = tr->loop_from % len, end = from + (tr->loop_span ? tr->loop_span : 1);
        n = p + 1;
        if (n >= len || n >= end || n <= from) {
            n = from;
            *wrapped = 1;
        }
        return n;
    }
    return dir_after(s, t, tp, p, wrapped, commit);
}

static void jump_set(seq_t *s, int t, int cv, int p)
{
    seq_trk_t *tr = &s->t[t];
    int len = loop_len(tpat(s, t)), from = loop_from(tpat(s, t)), n, beats = (len + 3) / 4;
    if (cv == SC_RANDOM_VAL) {                                /* any beat of the pattern, or one of the five moves */
        int r = (int)(rng_next(&tr->rng) % (uint32_t)(beats + 5));
        cv = r < beats ? (r < 4 ? r : r + 6) : r - beats + 4;
    }
    switch (cv) {
    case 0: case 1: case 2: case 3: n = from + cv * 4; break;
    case 4: n = p + 2; break;                                 /* one forward: skip the next */
    case 5: n = p - 1; break;                                 /* one back */
    case 6: n = (rng_next(&tr->rng) & 1u) ? p + 2 : p - 1; break;
    case 7: n = p; break;                                     /* stay */
    case 8: {                                                 /* align: where the bar says the track would be */
        int h = ts_halves(tpat(s, t));
        n = from + (int)(((s->bar_six + 1u) * 2u) / (uint32_t)h);
        break;
    }
    default: n = from + (cv - 6) * 4; break;                         /* 10..21: to 17, 21 .. 61 */
    }
    tr->jump_to = (uint16_t)(from + (((n - from) % len) + len) % len);
}

/* a sound recorded onto a kit step it was not on: none of the settings it had there before it was taken off (its own
 * hit settings, velocity and pitch: it plays as played, by the step's). A byte a lane, written whole */
static void kit_rec_fresh(seq_t *s, int t, int p, int sound)
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &s->P->lane[k];
        if (lane_on(l, p) && l->trk == t && l->pat == s->ppat[t] &&
            (l->param == LANE_HIT0 + (unsigned)(sound - 1) || l->param == LANE_VEL0 + (unsigned)(sound - 1) ||
             l->param == LANE_TUNE0 + (unsigned)(sound - 1)))
            l->val[LV(p)] = LOCK_NONE;
    }
}

/* ------------------------------------------------------------ a kit's hits --- */
/* Each sound of a kit plays by its own condition and tricks when it has hit settings of its own (a LANE_HIT0 lane);
 * the step's sounds without them play by the step's, rolled once for them all (as one hit: together). A sound's
 * ratchets, flam, pulse or hold and velocity trick run in s->krt; a jump moves the track, a bend bends the kit (the
 * first of the step's to play has them); ramps, random, glide and tonality do nothing on a kit */
typedef struct { uint8_t ok, pulse, hold, mul, vel, bend, jump, flam; } kit_g_t;   /* a hit's tricks: value + 1 */
static void kit_g_of(const uint8_t *act, int ok, kit_g_t *g)
{
    g->ok = (uint8_t)ok;
    g->pulse = act[SC_PULSE];
    g->hold = act[SC_HOLD];
    g->mul = act[SC_MULTIPLY];
    g->vel = act[SC_VELOCITY];
    g->bend = act[SC_BEND];
    g->jump = act[SC_JUMP];
    g->flam = act[SC_FLAM];
}
/* the track's kit lanes on its pattern: each sound's own velocity and pitch lanes (vl, tl: -1 none) and hit settings
 * at step p (hs, 0 none), found in one pass (lane_mask) */
static void kit_lanes(seq_t *s, int t, int p, int8_t *vl, int8_t *tl, const hit_t **hs)
{
    int i;
    for (i = 0; i < NDRUM; i++) {
        vl[i] = -1;
        if (tl)
            tl[i] = -1;
        if (hs)
            hs[i] = 0;
    }
    if (!lane_masks_ok)
        lane_masks_make(s);
    for (i = lane_next(t, 0); i >= 0; i = lane_next(t, i + 1)) {
        const lane_t *l = &s->P->lane[i];
        if (!lane_on(l, p) || l->trk != t || l->pat != s->ppat[t])
            continue;
        if (l->param >= LANE_VEL0 && l->param < LANE_VEL0 + NDRUM)
            vl[l->param - LANE_VEL0] = (int8_t)i;
        else if (tl && l->param >= LANE_TUNE0 && l->param < LANE_TUNE0 + NDRUM)
            tl[l->param - LANE_TUNE0] = (int8_t)i;
        else if (hs && lane_is_hit(l->param) && l->val[LV(p)] < NHIT && !hit_plain(&s->P->hit[l->val[LV(p)]]))
            hs[l->param - LANE_HIT0] = &s->P->hit[l->val[LV(p)]];
    }
}
static int kit_tune(seq_t *s, int t, int p, int sound)   /* a sound's pitch on step p: its own, else the step's */
{
    int own = step_tune_own(s->P->lane, t, s->ppat[t], p, sound);
    return own != LOCK_NONE ? own - TUNE_0 : step_tune(s->P->lane, t, s->ppat[t], p);
}
/* the hits of the sounds in m on step p, each with its tricks in krt (its ratchet krt.i: 0 the step's own) */
static void kit_emit(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t m, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    kit_rt_t *R = s->krt[t];
    int base = st->vel ? st->vel : 100, g = groove_vel(s, t, p, base), semi = step_tune(s->P->lane, t, s->ppat[t], p);
    int rv = -1, i;
    int8_t vl[NDRUM], tl[NDRUM];
    uint32_t len0 = st->len ? len_of(L, st->len) : L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    kit_lanes(s, t, p, vl, tl, 0);
    for (; m; m &= m - 1u) {
        kit_rt_t *r;
        int v = g, own;
        uint32_t len_q8 = len0;
        i = __builtin_ctz(m);
        r = &R[i];
        if (tr->skip_pos == tr->pos && (tr->skip_kit >> i & 1u))
            continue;                 /* (live recording just sounded it) */
        if (r->velk) {
            int k = r->velk - 1;
            if (k == SC_RANDOM_VAL) {
                if (rv < 0)
                    rv = (int)(rng_next(&tr->rng) % 9u);
                k = rv;
            }
            v = SC_VEL[k < 9 ? k : 8];
            if (!v) {                 /* velocity 0: a silent hit */
                if (!r->i)
                    r->svel = 0;
                continue;
            }
        }
        v = echo_vel(s, t, v);
        if (r->flam && !r->i) {       /* a flam's grace: a little over half, short */
            v = v * 11 / 20 > 0 ? v * 11 / 20 : 1;
            if (len_q8 > L / 32u * r->flam)
                len_q8 = L / 32u * r->flam;
        }
        if (r->kind == SC_HOLD && r->stall && r->sp == p)   /* (a gated sound rings over the steps it covers) */
            len_q8 = len_q8 > L * (r->stall + 1u) ? len_q8 : L * (r->stall + 1u);
        if (r->n > 1 && !r->flam && len_q8 > L / r->n)
            len_q8 = L / r->n;
        own = vl[i] >= 0 ? s->P->lane[vl[i]].val[LV(p)] : LOCK_NONE;
        if (own == LOCK_NONE && (tr->eu_mask >> i & 1u)) {   /* (Euclid's sound: its velocity) */
            const lane_t *el = eu_lane(s, t);
            own = el && eu_v(el, EU_AT(i) + EU_VEL) ? (unsigned)eu_v(el, EU_AT(i) + EU_VEL) : LOCK_NONE;
        }
        if (own != LOCK_NONE)         /* its own velocity: the step's groove, tricks and echo scale it alike */
            v = v * own / base;
        v = v < 1 ? 1 : v > 127 ? 127 : v;
        if (!r->i)
            r->svel = (uint8_t)v;
        own = tl[i] >= 0 ? s->P->lane[tl[i]].val[LV(p)] : LOCK_NONE;   /* its own pitch, else the step's */
        emit_drum(s, t, i, v, own != LOCK_NONE ? own - TUNE_0 : semi, TAG_STEP | (uint32_t)(r->i * 1024), len_q8, o);
    }
    tr->last_vel = (uint8_t)g;
}
static void kit_sub_next(seq_t *s, int t)   /* the track's next ratchet: the soonest of its sounds' */
{
    uint32_t m = s->ksub[t], e = NEVER;
    for (; m; m &= m - 1u)
        if (s->krt[t][__builtin_ctz(m)].sub < e)
            e = s->krt[t][__builtin_ctz(m)].sub;
    s->t[t].sub_to_next = e;
}
/* one hit's sounds m (the step's sounds without settings of their own, or one with its own) by its tricks g, when it
 * happens; the jump and the bend once a step (*jumped, *bent) */
static void kit_group(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t carry, uint32_t m,
                      const kit_g_t *g, int happens, int *jumped, int *bent, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    kit_rt_t *R = s->krt[t];
    uint32_t b;
    int n;
    if (!happens)
        return;
    if (g->jump && !*jumped) {        /* (a jump works on an empty or muted step, which happens without playing) */
        jump_set(s, t, g->jump - 1, p);
        *jumped = 1;
    }
    if (!m || tr->fill_on)
        return;
    if (trk_quiet(s, t)) {
        if (o->ghost && !s->cut)
            for (b = m; b; b &= b - 1u)
                o->ghost(o->ctx, t, __builtin_ctz(b), st->vel ? st->vel : 100);
        return;
    }
    if (g->pulse || g->hold) {        /* the trick's step: it covers the next n steps (these sounds of them) */
        int kind = g->pulse ? SC_PULSE : SC_HOLD, cv = (g->pulse ? g->pulse : g->hold) - 1;
        n = cv == SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1;
        for (b = m; b; b &= b - 1u) {
            kit_rt_t *r = &R[__builtin_ctz(b)];
            r->stall = (uint8_t)n;
            r->kind = (uint8_t)kind;
            r->sp = (uint8_t)p;
        }
    }
    n = 1;
    if (g->mul) {
        int cv = g->mul - 1;
        n = cv == SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1;
    }
    for (b = m; b; b &= b - 1u) {
        kit_rt_t *r = &R[__builtin_ctz(b)];
        r->i = 0;
        r->n = (uint8_t)n;
        r->flam = 0;
        r->velk = g->vel;
        if (n > 1)
            r->sub = carry + L / (uint32_t)n;
    }
    if (n > 1)
        s->ksub[t] |= (uint16_t)m;
    else if (g->flam) {               /* the grace now, the sound's own hit a little later */
        int cv = g->flam - 1, gap = cv >= SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1;
        for (b = m; b; b &= b - 1u) {
            kit_rt_t *r = &R[__builtin_ctz(b)];
            r->flam = (uint8_t)gap;
            r->n = 2;
            r->sub = carry + L / 32u * (uint32_t)gap;
        }
        s->ksub[t] |= (uint16_t)m;
    }
    if (g->bend && !*bent) {
        bend_start(s, t, g->bend - 1, L);
        *bent = 1;
    }
    kit_emit(s, t, st, p, L, m, o);
}
/* a kit track's step: the sounds a pulse or hold of their own covers give way (a pulse plays them again), the others
 * play by their hits */
/* the hits the drums' players (pattern.h LANE_KPL) add on this step, where a drum has none of its own (all: the step as it
 * plays, cov: the sounds a pulse or a hold covers) */
static __attribute__((noinline)) void kit_players(seq_t *s, int t, const step_t *all, int p, uint32_t cov, uint32_t L, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    const lane_t *const eu = eu_lane(s, t), *l = 0;
    for (int k = lane_next(t, 0); k >= 0 && !l; k = lane_next(t, k + 1))
        if (s->P->lane[k].used && s->P->lane[k].param == LANE_KPL && s->P->lane[k].trk == t)
            l = &s->P->lane[k];
    for (int i = 0; l && i < NDRUM; i++) {
        kp_t e;
        const step_t *st = all;
        int n, sp, lo = 0, v, ref;
        if ((cov | tr->eu_mask) >> i & 1u)
            continue;
        kp_of(l, i, &e);
        if (!e.type)
            continue;
        if ((sp = drum_at(s, t, i, &n)) >= 0)
            st = pat_st(s->P, tp, sp);           /* (a length of its own: its own step) */
        else
            sp = p, lo = loop_from(tp), n = loop_len(tp);
        if (kit_has(st, i + 1) || n < 1)
            continue;
        ref = s->krt[t][i].svel ? s->krt[t][i].svel : 100;
        if (e.type == KP_GHOST) {
            const int at = sp - lo, k = eu ? eu_v(eu, EU_AT(i) + EU_PULSES) : 0, own = eu ? eu_v(eu, EU_AT(i) + EU_LEN) : 0;
#define DHIT(q) (kit_has(pat_st(s->P, tp, lo + (q)), i + 1) || (k && eu_hit(k, own ? own : n, eu_v(eu, EU_AT(i) + EU_ROT), own ? (q) % own : (q))))
            int any = 0, was, is, next;
            uint32_t ok = 0;
            if (at < 0 || at >= n || !ghost_ok(&e, at, DHIT(at), DHIT((at + n - 1) % n), DHIT((at + 1) % n)))
                continue;
            for (int q = 0; q < n && !any; q++)      /* (a drum with no hits has no ghosts) */
                any = DHIT(q);
            if (!any)
                continue;
            was = DHIT(((at & ~15) + n - 1) % n), is = DHIT(at & ~15);
            for (int q = at & ~15; q < n && q < (at & ~15) + 16; q++) {
                next = DHIT((q + 1) % n);
                ok |= (uint32_t)ghost_ok(&e, q, is, was, next) << (q & 15);
                was = is, is = next;
            }
#undef DHIT
            if (!(kp_share(ok, i, e.amount, e.where == GW_ALL) >> (at & 15) & 1u))
                continue;
            v = ref * (e.level * 5 + 5) / 100;
        } else {                                 /* (this sixteenth: step_tick counts it already) */
            const uint32_t bar = bar_now(s), now = s->step_tick ? s->step_tick - 1u : 0;
            const uint32_t left = e.every == KF_SCENE ? s->to_change : (bar << e.every) - now % (bar << e.every);
            if (!(v = fill_at(&e, i, fill_len(&e, meter_beat(meter_of(s->P->song.meter)), (int)bar), left > 999u ? 999 : (int)left, ref)))
                continue;
        }
        emit_drum(s, t, i, echo_vel(s, t, v < 1 ? 1 : v), 0, TAG_STEP, L / 100u * (tp->nlen > 100 ? 100u : tp->nlen), o);
    }
}
static void kit_step(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t carry, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    kit_rt_t *R = s->krt[t];
    const hit_t *hs[NDRUM];
    int8_t vl[NDRUM];
    kit_g_t gs, gi[NDRUM];
    uint8_t act[NSC];
    uint32_t mask = kit_mask(st), cov = 0, mine = 0, own = 0, b;
    int i, trig_ok, lock_ok, ok2, lk2, jumped = 0, bent = 0, quiet;
    for (i = 0; i < NDRUM; i++)
        if (R[i].stall) {
            R[i].stall--;
            cov |= 1u << i;
        }
    for (i = 0; i < NDRUM; i++)       /* (the drums with a length of their own: below) */
        if (drum_at(s, t, i, &ok2) >= 0)
            own |= 1u << i;
    mask &= ~(cov | own);
    mask |= tr->eu_mask & ~cov;       /* (Euclid's: by its own count, a drum length or not) */
    s->ksub[t] = 0;
    kit_lanes(s, t, p, vl, 0, hs);
    for (b = mask; b; b &= b - 1u)
        if (hs[__builtin_ctz(b)])
            mine |= 1u << __builtin_ctz(b);
    resolve_comps(s, t, st, &trig_ok, &lock_ok);   /* the step's own (an empty step's too: its jump) */
    kit_g_of(tr->act, trig_ok, &gs);
    for (b = mine; b; b &= b - 1u) {
        const hit_t *h = hs[i = __builtin_ctz(b)];
        resolve_set(s, t, h->comp, h->cval, h->comp2, h->cval2, act, &ok2, &lk2);
        kit_g_of(act, ok2, &gi[i]);
        lock_ok &= lk2;               /* (the locks are the step's: a hit's skip lock skips them) */
    }
    if (lock_ok)
        apply_locks(s, t, p, L, o);
    if (o->step)
        o->step(o->ctx, t, p);
    kit_group(s, t, st, p, L, carry, mask & ~mine, &gs, trig_ok && cond_plays(s, t, st->cond), &jumped, &bent, o);
    for (b = mine; b; b &= b - 1u) {
        i = __builtin_ctz(b);
        kit_group(s, t, st, p, L, carry, 1u << i, &gi[i], gi[i].ok && cond_plays(s, t, hs[i]->cond), &jumped, &bent, o);
    }
    for (b = own & ~cov; b; b &= b - 1u) {   /* a drum with a length of its own: its step, its passes, its own settings there */
        const int sp = drum_at(s, t, i = __builtin_ctz(b), &ok2);
        const step_t *a = pat_st(s->P, tpat(s, t), sp);
        const hit_t *h = step_hit(s->P, t, s->ppat[t], sp, i);
        const uint16_t pass = tr->pass;
        if (!kit_has(a, i + 1))
            continue;
        tr->pass = (uint16_t)(tr->nstep / (uint32_t)ok2);
        if (h)
            resolve_set(s, t, h->comp, h->cval, h->comp2, h->cval2, act, &ok2, &lk2);
        else
            resolve_set(s, t, a->comp, a->cval, a->comp2, a->cval2, act, &ok2, &lk2);
        kit_g_of(act, ok2, &gi[i]);
        gi[i].jump = 0;               /* (a jump is the pattern's) */
        kit_group(s, t, a, sp, L, carry, 1u << i, &gi[i], gi[i].ok && cond_plays(s, t, h ? h->cond : a->cond), &jumped, &bent, o);
        tr->pass = pass;
    }
    tr->ramp_deg = 0;
    quiet = trk_quiet(s, t) || tr->fill_on;
    if (!quiet)                       /* the pulses: their sounds again, on this step */
        for (b = cov; b; b &= b - 1u) {
            kit_rt_t *r = &R[i = __builtin_ctz(b)];
            if (r->kind == SC_PULSE && r->svel)
                emit_drum(s, t, i, r->svel, kit_tune(s, t, r->sp, i), TAG_STEP,
                          L / 100u * (tpat(s, t)->nlen > 100 ? 100u : tpat(s, t)->nlen), o);
        }
    if (!quiet && lane_kpls >> t & 1u)   /* (up to date: drum_at, above) */
        kit_players(s, t, st, p, cov, L, o);
    kit_sub_next(s, t);
}

uint32_t (*seq_clock)(void);
volatile uint32_t *seq_prof;                 /* the profiler (engine.c: eng_prof PR_SIX..): [0] six_tick, [1] fire_step, [2] fire_sub */
#if LOOM_DIAG
#define SQ_T(v) uint32_t v = seq_prof ? seq_clock() : 0
#define SQ_ADD(k, v) do { if (seq_prof) seq_prof[k] += seq_clock() - (v); } while (0)
#else
#define SQ_T(v) uint32_t v = 0                   /* (a release: not timed, diag.h) */
#define SQ_ADD(k, v) ((void)(v))
#endif
/* a kit's drifted step: a hit the drift put there (softer, a ghost) leaves the drum's own loudness as it was, which its
 * Ghost and Fill players go by (kit_players: svel); a pulse's keeps its own */
static __attribute__((noinline)) void drift_kit(seq_t *s, int t, const step_t *wr, const step_t *st, int p, uint32_t L,
                                                uint32_t carry, const seq_sink_t *o)
{
    kit_rt_t *R = s->krt[t];
    uint32_t added = kit_mask(st) & ~kit_mask(wr);
    uint8_t was[NDRUM];
    for (int i = 0; i < NDRUM; i++)
        was[i] = R[i].svel;
    kit_step(s, t, st, p, L, carry, o);
    for (; added; added &= added - 1u) {
        const int i = __builtin_ctz(added);
        if (!R[i].stall)
            R[i].svel = was[i];
    }
}
static void fire_step(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    tpat_t *const tp = tpat(s, t);    /* (a step changes no track's pattern) */
    const step_t *st, *wr;            /* (wr: as written, before the drift) */
    uint32_t L, carry = tr->to_next < SEQ_DUE ? tr->to_next : 0, nL;
    int p, wrapped = 0, retrig = 1, happens = 0, plays, np, dummy, trig_ok = 1, lock_ok = 1, kind, cover = 0, rep = 0,
        lp, drum = t < NTRK && is_drum(s, t), rnd = rand_track(s, t);
    int32_t off, noff;
    if (!tr->started) {
        tr->started = 1;
        p = tr->start_at ? tr->start_at - 1 : dir_start(s, t);
        tr->dir_was = (uint8_t)TP_DIR(tp);
        tr->nstep = tr->start_at ? (uint32_t)p : 0;
        tr->start_at = 0;
        tr->stall = 0;
    } else {
        const int on = loop_after(tp, tr->pos, 0), was = tr->dir_was, bq = tr->bq_go != 0xFF;
        p = next_pos(s, t, tp, &wrapped, 1);
        tr->nstep += (bq && tr->bq_go == 0xFF) || p == on || TP_DIR(tp) != DIR_FWD || was != DIR_FWD ? 1u : (uint32_t)(p - tr->pos);   /* (a jump or a throw's
                                                      * loop: as far as the pattern goes; another direction, a bar's loop set or
                                                      * let go: a step) */
        if (wrapped) {
            tr->pass++;
            if (tr->loop_on && fx_on(s, t, PX_ECHO))
                tr->echo_gain = (uint16_t)(tr->echo_gain * ECHO_DECAY >> 8);
        }
    }
    if (tr->stall) {                  /* pulse / hold covers this step: the playhead goes on, in time */
        tr->stall--;
        cover = 1;
    }
    if (s->rec && s->playing && !s->count_in && s->rec_replace && t == s->rec_target &&
        !(s->rec_written[t][p >> 5 & 1] >> (p & 31) & 1u) && pat_has(&s->P->pat[t][s->ppat[t] % NPATT], p)) {
        step_t *cl = pat_stw(s->P, &s->P->pat[t][s->ppat[t] % NPATT], p);   /* replace: what the playhead passes goes, but
                                                      * not what was just played (no page: nothing there to clear) */
        for (int j = 0; j < SN; j++)
            cl->note[j] = 0;
    }
    s->rec_written[t][p >> 5 & 1] &= ~(1u << (p & 31));
    if (cover && !drum) {             /* the step's own notes give way: a pulse plays the trick's step again, a hold
                                       * lets its note ring on */
        rep = tr->stall_kind == SC_PULSE;
        retrig = rep;
        lp = tr->stall_p;
        st = weave_at(s, t, tp, lp);
    } else {                          /* (a kit's pulses and holds are its sounds': kit_step) */
        lp = p;
        st = weave_at(s, t, tp, p);
    }
    st = eu_at(s, t, tp, lp, st);     /* (Euclid's hits with the steps: pattern.h LANE_EUC) */
    wr = st;
    st = drift_at(s, t, tp, lp, st);
    if (tr->skip_pos != p)
        skip_clear(tr);
    tr->pos = (uint8_t)p;
    tr->grid_h = (uint8_t)ts_halves(tp);
    tr->grid_len = (uint8_t)(loop_len(tp) - 1);
    tr->age = 0;
    L = seq_step_q8(s, t);
    tr->step_q8 = L;
    tr->ratchet = 0;
    tr->ratchets = 1;
    tr->flam_gap = 0;
    tr->sub_to_next = NEVER;
    if (drum) {
        SQ_T(qc);
        if (st == wr)
            kit_step(s, t, st, p, L, carry, o);
        else
            drift_kit(s, t, wr, st, p, L, carry, o);
        SQ_ADD(5, qc);
        goto next;
    }
    {
        SQ_T(qa);
        if (retrig)
            resolve_comps(s, t, st, &trig_ok, &lock_ok);
        SQ_ADD(3, qa);
    }
    {
        SQ_T(qb);
        if (retrig && lock_ok)
            apply_locks(s, t, lp, L, o);
        if (mod_deferred)
            mod_finish(s, t, o);
        SQ_ADD(4, qb);
    }
    if (o->step)
        o->step(o->ctx, t, p);
    /* the step happens when its chance (or A:B) and its skip trigger say so: then its tricks run, the jump too
     * (a jump works on an empty or muted step, which happens without playing) */
    if (retrig && trig_ok)
        happens = cond_plays(s, t, st->cond);
    plays = happens && !trk_quiet(s, t) && !tr->fill_on &&
            (rnd ? step_slot_on(s->P, tp, cover ? lp : p) : !step_empty(st));
    if (happens && !plays && !drum && t == brain_src(s))
        brain_set_near_notes(s, st->note, SN);   /* (a FOLLOW track muted still sets the chords) */
    if (happens && !rep && tr->act[SC_JUMP])
        jump_set(s, t, tr->act[SC_JUMP] - 1, p);
    kind = tr->act[SC_PULSE] ? SC_PULSE : tr->act[SC_HOLD] ? SC_HOLD : 0;
    if (rnd) {
        tr->st_cover = (uint8_t)cover;   /* a pulse's covered steps repeat the note that fired */
        rand_begin(s, t);               /* the generator's step: the same for its ratchets */
    }
    if (plays) {
        if (kind && !rep) {           /* the trick's step: it covers the next n steps (a kit: its own sounds) */
            int cv = tr->act[kind] - 1, n = cv == SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1;
            tr->stall = (uint8_t)n;
            tr->stall_kind = (uint8_t)kind;
            tr->stall_p = (uint8_t)p;
        }
        if (tr->act[SC_MULTIPLY]) {
            int cv = tr->act[SC_MULTIPLY] - 1;
            tr->ratchets = (uint8_t)(cv == SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1);
            if (tr->ratchets > 1)
                tr->sub_to_next = carry + L / tr->ratchets;
        } else if (tr->act[SC_FLAM]) {        /* the grace now, the step's own hit a little later */
            int cv = tr->act[SC_FLAM] - 1;
            tr->flam_gap = (uint8_t)(cv >= SC_RANDOM_VAL ? 1 + (int)(rng_next(&tr->rng) % 9u) : cv + 1);
            tr->ratchets = 2;
            tr->sub_to_next = carry + L / 32u * tr->flam_gap;
        }
        if (tr->act[SC_RAMP_UP])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RAMP_UP] - 1, SC_RAMP_UP);
        else if (tr->act[SC_RAMP_DOWN])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RAMP_DOWN] - 1, SC_RAMP_DOWN);
        else if (tr->act[SC_RANDOM])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RANDOM] - 1, SC_RANDOM);
        else
            tr->ramp_deg = 0;
        if (tr->act[SC_BEND])
            bend_start(s, t, tr->act[SC_BEND] - 1, L);
        SQ_T(qc);
        if (t < NTRK)
            fire_notes(s, t, st, p, L, 0, o);
        else
            fire_aux(s, t, st, p, L, o);
        SQ_ADD(5, qc);
    } else {
        tr->ramp_deg = 0;
        if (happens && t < NTRK && o->ghost && !tr->fill_on && !step_empty(st) &&
            trk_quiet(s, t) && !s->cut)
            ghost_notes(s, t, st, o);
    }
next:
    if (rnd)
        rand_end(s, t);              /* the generator moves on even through a rest or a mute */
    s->rec_early = (uint16_t)((s->rec_early & ~(1u << t)) | (uint32_t)(tr->skip_pos == p) << t);
    skip_clear(tr);
    if (!tr->stall)
        tr->stall_kind = 0;
    /* the next step: its grid plus its offset, less this step's */
    off = tr->off_q8;
    {
        uint16_t save_j = tr->jump_to;
        np = next_pos(s, t, tp, &dummy, 0);  /* a peek: undo what it may have changed */
        tr->jump_to = save_j;
    }
    noff = step_off(s, t, tp, np, L);
    if (rnd && st_rand(tr->st_seed_rh, tr->st_step, ST_TIME) % 100u < (uint32_t)st_pct(s_pp(s, t, TP_AP1)))
        noff += (int32_t)(L / 100u) * (int32_t)(st_rand(tr->st_seed_rh, tr->st_step, ST_TIME2) % 51u);
    tr->off_q8 = noff;
    if (TICKS(s)) {
        tr->to_next = NEVER;          /* the clock arms the next one */
        return;
    }
    nL = L;
    if ((int32_t)nL + noff - off < (int32_t)SEQ_DUE)
        nL = SEQ_DUE;
    else
        nL = (uint32_t)((int32_t)nL + noff - off);
    tr->to_next = carry + nL;
}

/* a ratchet hit */
static void fire_sub(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const step_t *st = tr->wv_on ? &tr->wv_st : pat_st(s->P, tpat(s, t), tr->pos);
    uint32_t carry = tr->sub_to_next < SEQ_DUE ? tr->sub_to_next : 0;
    if (t < NTRK && is_drum(s, t)) {  /* a kit: the sounds whose ratchet is due, each by its own count */
        uint32_t due = 0, alone = 0, m;
        int n;
        for (m = s->ksub[t]; m; m &= m - 1u)
            if (s->krt[t][__builtin_ctz(m)].sub < SEQ_DUE) {
                due |= 1u << __builtin_ctz(m);
                s->krt[t][__builtin_ctz(m)].i++;
            }
        for (m = due; m; m &= m - 1u) {   /* (a drum with a length of its own: its step's) */
            int sp = drum_at(s, t, __builtin_ctz(m), &n);
            if (sp >= 0) {
                kit_emit(s, t, pat_st(s->P, tpat(s, t), sp), sp, tr->step_q8, m & -m, o);
                alone |= m & -m;
            }
        }
        kit_emit(s, t, st, tr->pos, tr->step_q8, due & ~alone, o);
        for (m = due; m; m &= m - 1u) {
            kit_rt_t *r = &s->krt[t][__builtin_ctz(m)];
            uint32_t c = r->sub < SEQ_DUE ? r->sub : 0;
            if (!r->flam && r->i + 1 < r->n)
                r->sub = c + tr->step_q8 / r->n;
            else
                s->ksub[t] &= (uint16_t)~(1u << __builtin_ctz(m));
        }
        kit_sub_next(s, t);
        return;
    }
    tr->ratchet++;
    st = drift_at(s, t, tpat(s, t), tr->pos, st);   /* (the same variation as the step's first hit) */
    if (t < NTRK && (tr->act[SC_MULTIPLY] || tr->flam_gap))
        fire_notes(s, t, st, tr->pos, tr->step_q8, tr->ratchet, o);
    tr->sub_to_next = !tr->flam_gap && tr->ratchet + 1 < tr->ratchets ? carry + tr->step_q8 / tr->ratchets : NEVER;
}

/* ----------------------------------------------------------- the fills --- */
/* a synth track's fill notes: every distinct note of its pattern, sorted (up to 16) */
static void fill_collect(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    int len = pat_len(tp), p, i, j, k;
    tr->nfill = 0;
    for (p = 0; p < len; p++)
        for (i = 0; i < SN; i++) {
            int n = pat_st(s->P, tp, p)->note[i];
            if (!n)
                continue;
            for (j = 0; j < tr->nfill && tr->fill_notes[j] < n; j++)
                ;
            if (j < tr->nfill && tr->fill_notes[j] == n)
                continue;
            if (tr->nfill >= 16)
                continue;
            for (k = tr->nfill; k > j; k--)
                tr->fill_notes[k] = tr->fill_notes[k - 1];
            tr->fill_notes[j] = (uint8_t)n;
            tr->nfill++;
        }
}

/* a slice track's fill sounds: its pattern's own slices in the kit's places, fill_notes[0] the kick (the note on
 * a downbeat: sixteenth 0 or 8 of the bar), [1] the snare (a backbeat: 4 or 12), [2] the hat (an off-beat eighth:
 * 2, 6, 10, 14); a place the pattern leaves empty takes its lowest, middle or highest note. nfill 0: an empty
 * pattern (its fills are silent) */
static void fill_slices(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    uint8_t got[3] = {0, 0, 0};
    int len = pat_len(tp), p, i, n;
    fill_collect(s, t);
    if (!tr->nfill)
        return;
    for (p = 0; p < len; p++) {
        int six = step_six(tp, p), k, lo = 0;
        if (six < 0 || (six & 1))
            continue;
        k = (six & 7) == 0 ? 0 : (six & 7) == 4 ? 1 : 2;
        if (got[k])
            continue;
        for (i = 0; i < SN; i++)
            if ((n = pat_st(s->P, tp, p)->note[i]) && (!lo || n < lo))
                lo = n;
        got[k] = (uint8_t)lo;
    }
    n = tr->nfill;
    tr->fill_notes[0] = got[0] ? got[0] : tr->fill_notes[0];
    tr->fill_notes[1] = got[1] ? got[1] : tr->fill_notes[n / 2];
    tr->fill_notes[2] = got[2] ? got[2] : tr->fill_notes[n - 1];
    tr->nfill = 3;
}

/* a drum fill's hit: the kit's sound (0 kick, 1 snare, 2 hat), or a slice track's slice in its place */
static void fill_hit(seq_t *s, int t, int sound, int vel, const seq_sink_t *o)
{
    uint32_t half = six_q8(s) / 2u;
    if (is_drum(s, t))
        emit_drum(s, t, sound, vel, 0, TAG_FILL, half, o);
    else if (s->t[t].nfill == 3) {
        int note = s->t[t].fill_notes[sound];
        emit_note(s, t, note, vel, 0, TAG_FILL | (uint32_t)note, half, o);
    }
}

/* the punch fills on this sixteenth of the bar, for every track in a fill */
static void fire_fills(seq_t *s, const seq_sink_t *o)
{
    int t, b = s->bar16 % 16;
    for (t = 0; t < NTRK; t++) {
        seq_trk_t *tr = &s->t[t];
        uint32_t r;
        int note, vel;
        if (!tr->fill_on || trk_quiet(s, t))
            continue;
        if (is_perc(s, t)) {
            if (fx_on(s, t, PX_BUILD)) {              /* snares: eighths, then sixteenths */
                if (b >= 8 || !(b & 1))
                    fill_hit(s, t, 1, echo_vel(s, t, b >= 8 ? 110 : 100), o);
            } else if (fx_on(s, t, PX_FLOOR)) {       /* a kick on the beats, hats in sixteenths (a slice track:
                                                       * the kick alone on the beats, one slice at a time) */
                if (!(b & 3))
                    fill_hit(s, t, 0, echo_vel(s, t, 110), o);
                if ((b & 3) || is_drum(s, t))
                    fill_hit(s, t, 2, echo_vel(s, t, 90), o);
            } else {
                r = rng_next(&tr->rng);
                if (r % 4u)
                    fill_hit(s, t, (int)(r >> 2 & 0xFFu) % 3, echo_vel(s, t, 70 + (int)(r >> 10) % 41), o);
            }
            continue;
        }
        if (!tr->nfill)
            continue;
        vel = FILL_VEL;
        if (fx_on(s, t, PX_BUILD)) {                  /* climbing */
            note = tr->fill_notes[tr->fill_i++ % tr->nfill];
        } else if (fx_on(s, t, PX_FLOOR)) {           /* low, high, next low, next high ... */
            int i = tr->fill_i++ % tr->nfill;
            note = (i & 1) ? tr->fill_notes[tr->nfill - 1 - i / 2] : tr->fill_notes[i / 2];
        } else {
            r = rng_next(&tr->rng);
            if (!(r % 4u))
                continue;
            note = tr->fill_notes[(r >> 2) % tr->nfill];
            vel = 70 + (int)(r >> 10) % 41;
        }
        note = brain_note(s, t, note);
        if (!brain_follows(s, t) || s->par[t][TP_BRAIN] < BM_HARMONY || !s->brain_chord)
            note = scale_snap(note, s->brain_key, s->brain_scale);   /* (a chord tone is no scale note) */
        if (fx_on(s, t, PX_OCTAVE))
            note -= 12;
        note = clamp_note(note);
        emit_note(s, t, note, echo_vel(s, t, vel), 0, TAG_FILL | (uint32_t)note, six_q8(s) / 2u, o);
    }
}

/* the repeats due. Silent on a muted track, but they go on in time; the echo turned off
 * ends them; its knobs are read at each one */
static void echo_fire(seq_t *s, const seq_sink_t *o)
{
    for (int i = 0; i < s->echo_hi; i++) {
        if (!s->echo[i].left || s->echo[i].at >= SEQ_DUE)
            continue;
        const int t = s->echo[i].trk, v = s->echo[i].note, vel = s->echo[i].vel;
        echo_set_t *const e = &s->echo[i].e;
        uint32_t gap = s->echo[i].gap, len;
        if (e->on == 1) {             /* (the track's: its knobs as they are; a step's own rings on whatever plays now) */
            echo_set_t now;
            echo_now(s, t, &now);
            if (now.on == 1)
                *e = now;
            else if (s->par[t][TP_PLAYER] != PL_ECHO)
                e->on = 0;
        }
        len = gap / 100u * (e->gate < 1 ? 1u : e->gate);
        if (!e->on || is_drum(s, t)) {
            s->echo[i].left = 0;
            continue;
        }
        if (e->speed)
            gap = gap / 100u * (uint32_t)(100 - e->speed);
        if (gap < 256u * 64u)
            gap = 256u * 64u;
        s->echo[i].gap = s->echo[i].at = gap > ECHO_GAP_MAX ? ECHO_GAP_MAX : gap;
        s->echo[i].left--;
        if (!(s->echo[i].vel = (uint8_t)echo_vel_next(e, vel)))
            s->echo[i].left = 0;
        s->echo[i].note = (uint8_t)clamp_note(v + e->pitch);
        if ((s->mute >> t & 1u) || punch_muted(s, t) || rng_next(&s->t[t].rng) % 100u >= e->chance)
            continue;
        s->echoing = 1, s->quiet = s->echo[i].quiet;
        emit_note(s, t, v, vel, 0, TAG_ECHO | (uint32_t)v, len, o);
        s->echoing = s->quiet = 0;
    }
    while (s->echo_hi && !s->echo[s->echo_hi - 1].left)
        s->echo_hi--;
}

/* ---------------------------------------------------------- the players --- */
static void player_note_on(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
}

static void player_note_off(seq_t *s, int t, int note, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_off)
        o->note_off(o->ctx, t, tag);
    midi_off(s, t, note, o);
}

/* the players that leave the keys their own notes (the others play for them) */
static int pl_direct(int player) { return player == PL_OFF || player >= PL_RAND; }
/* a key of a direct player let go, and pressed: note as it plays, with its harmony */
static void key_direct_off(seq_t *s, int t, int key, int note, const seq_sink_t *o)
{
    player_note_off(s, t, note, TAG_KEY | (uint32_t)key, o);
    for (int i = 0; i < SEQ_HARM_KEYS; i++)
        if (s->harm_key[i].key == key && s->harm_key[i].trk == t) {
            for (int k = 0; k < 3; k++)
                if (s->harm_key[i].note[k])
                    player_note_off(s, t, s->harm_key[i].note[k], TAG_KEY | (uint32_t)key | TAG_HARM(k), o);
            s->harm_key[i].key = 0;
        }
}
static void key_direct_on(seq_t *s, int t, int key, int note, int vel, const seq_sink_t *o)
{
    uint8_t h[3];
    int v, i, at = -1;
    player_note_on(s, t, note, vel, 0, TAG_KEY | (uint32_t)key, o);
    if (!harmonized(s, t))
        return;
    for (i = 0; i < SEQ_HARM_KEYS; i++) {
        if (s->harm_key[i].key == key && s->harm_key[i].trk == t)   /* (pressed again before it was let go) */
            return;
        if (at < 0 && !s->harm_key[i].key)
            at = i;
    }
    v = harm_notes(s, t, note, vel, h);
    if (at < 0 || !v)
        return;
    s->harm_key[at].trk = (uint8_t)t, s->harm_key[at].key = (uint8_t)key;
    for (int k = 0; k < 3; k++)
        if ((s->harm_key[at].note[k] = h[k]))
            player_note_on(s, t, h[k], v, 0, TAG_KEY | (uint32_t)key | TAG_HARM(k), o);
}

static void sounding_add(player_t *pl, int note)
{
    if (pl->nsounding < 16)
        pl->sounding[pl->nsounding++] = (uint8_t)note;
}

static void sounding_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i;
    for (i = 0; i < pl->nsounding; i++)
        player_note_off(s, t, pl->sounding[i], TAG_PLAYER | pl->sounding[i], o);
    pl->nsounding = 0;
    pl->roll_to_next = NEVER;
    pl->nroll = 0;
    pl->maestro_root = 0;
}

static void arp_pan(seq_t *s, int t, int pan, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pan == pl->pan_sent)
        return;
    pl->pan_sent = (int8_t)pan;
    if (o->pan)
        o->pan(o->ctx, t, pan);
}

/* a countdown a live key sets (seq_keys_live), from the sound's now: the sequencer's is live_lead later (one due
 * sooner than that: at once, the next time it looks) */
static uint32_t live_less(const seq_t *s, uint32_t v)
{
    if (v == NEVER || !s->live_lead)
        return v;
    return v > s->live_lead ? v - s->live_lead : 0;
}

static void arp_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pl->arp_note) {
        const int note = pl->arp_note - 1;
        player_note_off(s, t, note, TAG_ARP | (uint32_t)note, o);
        pl->arp_note = 0;
    }
    pl->arp_to_off = NEVER;
}

static void arp_stop(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    arp_off(s, t, o);
    pl->arp_to_next = NEVER;
    pl->arp_first = 0;
    pl->arp_i = 0;
    pl->arp_st = 0;
    pl->arp_free = 0;
    pl->arp_dir = 0;
    pl->arp_side = 0;
    pl->nheld = 0;
    pl->latched = 0;
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    arp_pan(s, t, 0, o);
}

static void held_add(player_t *pl, int note)
{
    int i;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note)
            return;
    if (pl->nheld < 16)
        pl->held[pl->nheld++] = (uint8_t)note;
}

static void held_remove(player_t *pl, int note)
{
    int i, j;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note) {
            for (j = i; j < pl->nheld - 1; j++)
                pl->held[j] = pl->held[j + 1];
            pl->nheld--;
            return;
        }
}

/* the arp's rate (P1) */
static int arp_speed(const seq_t *s, int t)
{
    const int sp = s_pp(s, t, TP_P1);
    return sp > NARPSPD - 1 ? NARPSPD - 1 : sp;
}
/* the arp's period in samples Q8 */
static uint32_t arp_period(const seq_t *s, int t)
{
    const int sp = arp_speed(s, t);
    return six_q8(s) / ARP_DEN[sp] * ARP_NUM[sp];
}

/* while playing: samples (Q8) to the first line of the arp's rate at least `least` away. The lines count from the start:
 * ARP_DEN of them every ARP_NUM sixteenths */
static uint32_t arp_line(const seq_t *s, int t, uint32_t least)
{
    const int sp = arp_speed(s, t);
    const uint32_t six = six_q8(s), P = arp_period(s, t), num = ARP_NUM[sp], den = ARP_DEN[sp];
    uint32_t T = s->step_tick % num * six, left = s->six_to_next, k;   /* now, in this round of num sixteenths */
    if (TICKS(s) && left == NEVER) {                /* (MIDI clock: the sixteenth's ticks, then the time since the last) */
        const uint32_t tk = six / 6u, in = s->ext_since < tk >> 8 ? s->ext_since << 8 : tk;
        left = six - (s->ext_six < 6u ? s->ext_six : 5u) * tk - in;
    }
    if (left > six)
        left = six;
    if (!T && s->step_tick)
        T = num * six;
    T = T > left ? T - left : 0;
    k = (T + least + P - 1u) / P;
    return k / den * (num * six) + k % den * P - T;
}
/* a key starts the arp: samples to its first note. Playing, the next line; just before one: at once */
static uint32_t arp_align(const seq_t *s, int t)
{
    const uint32_t d = s->playing ? arp_line(s, t, 0) : 0;
    return d < arp_period(s, t) / 8u ? 0 : d;
}

/* the arp's base cycle: position k of the pattern's order over `total` notes (up, down, the two up-downs, as
 * played, converge: lowest, highest, second lowest, ..; diverge: that backwards, from the middle out) */
static int arp_base(int pat, int k, int total)
{
    switch (pat) {
    case 1: return total - 1 - k;                                  /* down */
    case 2: return k < total ? k : 2 * total - 2 - k;              /* up-down 1: the ends once */
    case 3: return k < total ? k : 2 * total - 1 - k;              /* up-down 2: the ends repeated */
    case 6: return k & 1 ? total - 1 - k / 2 : k / 2;              /* converge */
    case 7: k = total - 1 - k;                                     /* diverge */
            return k & 1 ? total - 1 - k / 2 : k / 2;
    default: return k;                                             /* up, as played */
    }
}

static int arp_cycle(int pat, int total)
{
    if (pat == 2)
        return total <= 1 ? 1 : 2 * total - 2;
    if (pat == 3)
        return 2 * total;
    return total;
}

/* the styles (TP_AP2, "a pattern within a pattern"): where in the base cycle the j-th note comes from.
 *   A: 1 2 1 3 1 4 ..  (the first note between every other)
 *   B: 1 3 2 4 3 5 ..  (pairs a third apart, climbing)
 *   C: 1 1 2 2 3 3 ..  (each note twice)
 *   D: 1 3 5 .. 2 4 6  (every other, then the ones skipped)
 *   E: 2 1 4 3 6 5 ..  (pairs reversed)
 *   F: 4 1 4 2 4 3 ..  (the last note between every other: a pedal on top with up) */
static int arp_style_pos(int style, uint32_t j, int cyc)
{
    int k = (int)(j % (uint32_t)cyc), h;
    if (cyc <= 1)
        return 0;
    switch (style) {
    case 1: return (j & 1u) ? 1 + (int)((j >> 1) % (uint32_t)(cyc - 1)) : 0;
    case 2: return (int)(((j >> 1) + (j & 1u) * 2u) % (uint32_t)cyc);
    case 3: return (int)((j >> 1) % (uint32_t)cyc);
    case 4:
        h = (cyc + 1) / 2;
        return k < h ? 2 * k : 2 * (k - h) + 1;
    case 5: return (k ^ 1) < cyc ? k ^ 1 : k;
    case 6: return (j & 1u) ? (int)((j >> 1) % (uint32_t)(cyc - 1)) : cyc - 1;
    default: return k;
    }
}

/* the arp's HITS (TP_RUP, 0 off: every step) spread over its STEPS, the first on the step it starts: 1 = the step due
 * plays. A step without one is a rest: the order waits there, so every note of the chord still has its turn */
static int arp_hit(seq_t *s, int t)
{
    player_t *pl = &s->player[t];
    const int hits = s_pp(s, t, TP_RUP), n = pl->arp_steps ? pl->arp_steps : ARP_STEPS, i = pl->arp_st % n;
    pl->arp_st = (uint8_t)((i + 1) % n);
    return !hits || eu_hit(hits, n, 0, i);
}
static int chord_at(const seq_t *s, const uint8_t *ch, int n, int key, uint8_t *out);
/* again: the first step chosen once more (arp_again), its note replaced where another is chosen now; its end, the next
 * step's time and the rest stay as they were */
static void arp_fire(seq_t *s, int t, int again, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t P = arp_period(s, t), carry = pl->arp_to_next < SEQ_DUE ? pl->arp_to_next : 0, gate;
    uint8_t list[32], ch[SN * 2];
    const uint32_t to_off = pl->arp_to_off;
    int n = 0, i, j, oct = s_pp(s, t, TP_P3), range, pat = s_pp(s, t, TP_P2), idx, note, total, cyc, style,
        len = s_pp(s, t, TP_AP1), glide = s_pp(s, t, TP_AP3), stereo = s_pp(s, t, TP_AP4);
    for (i = 0; i < pl->nheld + pl->nsq; i++) {   /* the keys through the brain, then the step's notes (through it
                                                   * already); KEYS chords: the strum's chord on each key, and on a
                                                   * step's one note (as a strum track's step). A note once */
        const int key = i < pl->nheld, own = key ? pl->held[i] : pl->sq[i - pl->nheld];
        int m = 1, k;
        ch[0] = (uint8_t)own;
        if (pl->arp_chords && pl->nchord && (key || pl->nsq == 1))
            m = chord_at(s, pl->chord, pl->nchord, own, ch);
        for (k = 0; k < m; k++) {
            const uint8_t v = key ? (uint8_t)clamp_note(brain_note(s, t, ch[k])) : ch[k];
            for (j = 0; j < n && (list[j] != v || (key && !pl->arp_chords)); j++)
                ;                     /* (plain keys: each its own turn, as ever) */
            if (j == n && n < (int)sizeof list)
                list[n++] = v;
        }
    }
    if (!n) {
        arp_off(s, t, o);
        pl->arp_to_next = NEVER;
        return;
    }
    if (!again && !arp_hit(s, t)) {   /* (a rest) */
        arp_off(s, t, o);
        goto next;
    }
    range = oct < 1 ? 1 : oct > 4 ? 4 : oct;
    if (pat != 4)                     /* sorted, unless as played */
        for (i = 1; i < n; i++) {
            uint8_t v = list[i];
            for (j = i; j > 0 && list[j - 1] > v; j--)
                list[j] = list[j - 1];
            list[j] = v;
        }
    total = n * range;
    style = s_pp(s, t, TP_AP2) > 6 ? 0 : s_pp(s, t, TP_AP2);
    if (pat == 5)                     /* random: the style has nothing to reorder */
        idx = (int)(rng_next(&s->rng) % (uint32_t)total);
    else {
        cyc = arp_cycle(pat, total);
        idx = arp_base(pat, arp_style_pos(style, again ? 0 : pl->arp_i, cyc), total);
        if (!again)
            pl->arp_i++;
    }
    note = clamp_note(list[idx % n] + 12 * (idx / n));
    if (again && note + 1 == pl->arp_note)
        return;
    arp_off(s, t, o);
    if (again) {                      /* (on the side it is on) */
    } else if (stereo) {                     /* ping-pong: narrow +-20, wide +-60 */
        arp_pan(s, t, (pl->arp_side ? -1 : 1) * (stereo >= 2 ? 60 : 20), o);
        pl->arp_side ^= 1;
    } else
        arp_pan(s, t, 0, o);
    player_note_on(s, t, note, pl->arp_vel ? pl->arp_vel : 100, glide >= 2 ? 120 : glide == 1 ? 30 : 0,
                   TAG_ARP | (uint32_t)note, o);
    pl->arp_note = (uint8_t)(note + 1);
    if (again) {
        pl->arp_to_off = to_off;
        return;
    }
    gate = P / 127u * (uint32_t)(len < ARP_GATE_LO ? ARP_GATE_LO : len > 127 ? 127 : len);   /* ~1..100 % of the period */
    pl->arp_to_off = live_less(s, carry + gate);
next:
    pl->arp_to_next = s->playing && !pl->arp_free ? arp_line(s, t, P / 2u) : live_less(s, carry + P);   /* (playing: the
                                               * next line, so an early key, a tempo or a rate changed leaves no offset) */
    pl->arp_first = pl->arp_first == ARP_ARMED ? (uint16_t)((pl->arp_to_next >> 16) + 1u) : 0;
}
/* a key joined the arp just after the first note a key started (a chord's keys never land together: E a moment before
 * C and G played E E G C): that step again with all of them, within 50 ms and while it sounds. Random has no first note
 * to put right */
static void arp_again(seq_t *s, int t, const seq_sink_t *o)
{
    const player_t *pl = &s->player[t];
    if (pl->arp_first && pl->arp_first != ARP_ARMED && pl->arp_note && s_pp(s, t, TP_P2) != 5 &&
        pl->arp_first - 1u - (pl->arp_to_next >> 16) <= SEQ_FS / 20u / 256u)
        arp_fire(s, t, 1, o);
}

/* the maestro: the chord moved so its lowest note is the key, in musical order (or reversed, or alternating,
 * or a random direction per strum), rolled: roll 63 = a note per sequencer step of the track, 0 = at once */
/* the remembered chord on KEY: its lowest note moved to the key and the rest by as many of the conductor's scale steps
 * (the harmonic field: a C triad gives C Dm Em F G Am Bdim on the C major keys; a note of it outside the scale keeps
 * its offset, so a learned C7 gives each degree's chord with a flat seventh); a key outside the scale, or the
 * chromatic scale: the chord as learned, moved in parallel. Returns the notes written to out (n) */
static int chord_at(const seq_t *s, const uint8_t *ch, int n, int key, uint8_t *out)
{
    int sc = s->brain_scale < NBS ? s->brain_scale : BS_MAJOR, k = s->brain_key % 12, lo = 128, i;
    uint16_t mask = scale_mask(sc);
    for (i = 0; i < n; i++)
        if (ch[i] < lo)
            lo = ch[i];
    if (sc != BS_CHROMATIC && in_scale(key, k, mask) && in_scale(lo, k, mask)) {
        int steps = note_to_deg(key, k, mask) - note_to_deg(lo, k, mask);
        for (i = 0; i < n; i++) {
            int d = note_to_deg(ch[i], k, mask);
            out[i] = (uint8_t)clamp_note(deg_to_note(d + steps, k, mask) + ch[i] - deg_to_note(d, k, mask));
        }
    } else
        for (i = 0; i < n; i++)
            out[i] = (uint8_t)clamp_note(ch[i] - lo + key);
    return n;
}
/* strum's CHORD shape (chords.h) on key: a scale shape a step of the conductor's scale at a time from the key (a key off
 * the scale: from its nearest step, moved back onto the key), a fixed one by semitones; conductor, the conductor's
 * chord, each note at its first place at or above the key (the key picks the voicing, as tartan's conductor chord;
 * no chord yet: the triad). Its notes into at */
static int chord_shape(const seq_t *s, int shape, int key, uint8_t *at)
{
    if (shape == CH_COND) {
        const uint32_t w = s->brain_chord;        /* (one read: a chord never changes halfway through) */
        int n = 0;
        for (int i = 0; i < SN; i++) {
            const int c = (int)(w >> (8 * i) & 0xFFu);
            if (c)
                at[n++] = (uint8_t)clamp_note(key + mod12(c - key));
        }
        if (n)
            return n;
        shape = CH_TRIAD;
    }
    if (shape >= CH_FIXED && shape < CH_COND) {
        const uint8_t *c = CH_SEMI[shape - CH_FIXED];
        for (int i = 0; i < c[0]; i++)
            at[i] = (uint8_t)clamp_note(key + c[1 + i]);
        return c[0];
    }
    {
        const int sc = s->brain_scale < NBS && s->brain_scale != BS_CHROMATIC ? s->brain_scale : BS_MAJOR, k = s->brain_key % 12;
        const uint16_t mask = scale_mask(sc);
        const uint8_t *c = CH_STEPS[(shape - CH_TRIAD) % (CH_FIXED - 1)];
        const int d = note_to_deg(key, k, mask), sh = key - deg_to_note(d, k, mask);
        for (int i = 0; i < c[0]; i++)
            at[i] = (uint8_t)clamp_note(deg_to_note(d + c[1 + i], k, mask) + sh);
        return c[0];
    }
}
static void maestro_play(seq_t *s, int t, int key, int vel, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    const int shape = s_pp(s, t, TP_P3);
    int n = pl->nchord, i, j, pat = s_pp(s, t, TP_P2), roll = s_pp(s, t, TP_P1), down;
    uint8_t list[SN * 2], at[SN * 2];
    sounding_off(s, t, o);
    if (shape > CH_HELD && shape < NCHORD)      /* (CHORD turned to a shape: it, whatever was held) */
        n = chord_shape(s, shape, key, at);
    else {
        if (!n)
            return;
        chord_at(s, pl->chord, n, key, at);
    }
    for (i = 0; i < n; i++) {         /* the chord on the key (chord_at), sorted up */
        uint8_t v = at[i];
        for (j = i; j > 0 && list[j - 1] > v; j--)
            list[j] = list[j - 1];
        list[j] = v;
    }
    down = pat == 1 || (pat == 2 && !(pl->arp_dir ^= 1)) || (pat == 3 && (rng_next(&s->rng) & 1u));   /* up-down: up first */
    if (down)
        for (i = 0; i < n / 2; i++) {
            uint8_t v = list[i];
            list[i] = list[n - 1 - i];
            list[n - 1 - i] = v;
        }
    for (i = 0; i < n; i++)
        pl->roll[i] = list[i];
    pl->nroll = (uint8_t)n;
    pl->roll_i = 0;
    pl->roll_vel = (uint8_t)vel;
    pl->maestro_root = (uint8_t)key;
    if (!roll) {
        for (i = 0; i < n; i++) {
            player_note_on(s, t, list[i], vel, 0, TAG_PLAYER | list[i], o);
            sounding_add(pl, list[i]);
        }
        pl->nroll = 0;
        pl->roll_to_next = NEVER;
    } else
        pl->roll_to_next = 0;         /* the first note now, the rest spaced by the roll */
}

/* strum: keys held together become its chord (the lowest eight, from the bottom) and sound as held: the strum
 * the first key started stops, the held keys play */
static void strum_learn(seq_t *s, int t, int raw, int vel, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int n = 0, note;
    sounding_off(s, t, o);
    for (note = 0; note < 128 && n < SN * 2; note++)
        if (pl->phys[note >> 5] >> (note & 31) & 1u)
            pl->chord[n++] = (uint8_t)note;
    pl->nchord = (uint8_t)n;
    for (int i = 0; i < n; i++) {
        int sh = raw ? pl->chord[i] : clamp_note(brain_note(s, t, pl->chord[i]));
        player_note_on(s, t, sh, vel, 0, TAG_PLAYER | (uint32_t)sh, o);
        sounding_add(pl, sh);
    }
    pl->maestro_root = pl->chord[0];
}

static void roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->roll_to_next < SEQ_DUE ? pl->roll_to_next : 0;
    int roll = s_pp(s, t, TP_P1), note;
    if (roll > 63)
        roll = 63;
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
        return;
    }
    note = pl->roll[pl->roll_i++];
    player_note_on(s, t, note, pl->roll_vel, 0, TAG_PLAYER | (uint32_t)note, o);
    sounding_add(pl, note);
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
    } else                            /* roll / 63 of the track's step between the notes */
        pl->roll_to_next = live_less(s, carry + seq_step_q8(s, t) / 63u * (uint32_t)roll);
}

/* a step on an arp track: its notes join the keys held, for the step's length (the next step's replace them) */
static void step_arp(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8)
{
    player_t *pl = &s->player[t];
    int i;
    for (i = 0; i < n && i < SN; i++)
        pl->sq[i] = nt[i];
    pl->nsq = (uint8_t)i;
    pl->sq_to_off = len_q8 < SEQ_DUE ? SEQ_DUE : len_q8;
    if (!pl->nheld)
        pl->arp_vel = (uint8_t)vel;
    if (pl->arp_to_next == NEVER) {   /* the arp starts on the step */
        pl->arp_i = 0;
        pl->arp_st = 0;
        pl->arp_free = 1;
        pl->arp_first = 0;
        pl->arp_to_next = 0;
    }
}

static void step_arp_end(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    if (!pl->nheld) {
        arp_off(s, t, o);
        pl->arp_to_next = NEVER;
        pl->arp_i = 0;
    }
}

/* a step on a strum track: its chord strummed (one note: the strum's chord from it, as a key plays it), in the
 * strum's direction, rolled by its roll; every note ends with the step's length */
static void step_strum(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8, uint32_t tag,
                       const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i, j, m = 0, pat = s_pp(s, t, TP_P2), roll = s_pp(s, t, TP_P1), down;
    uint8_t list[SN * 2];
    const int shape = s_pp(s, t, TP_P3);
    if (n == 1 && shape > CH_HELD && shape < NCHORD)   /* a step's one note: KNOB 4's shape on it, as a key plays it */
        m = chord_shape(s, shape, nt[0], list);
    else if (n == 1 && pl->nchord)                /* (held: the chord held, on it: chord_at) */
        m = chord_at(s, pl->chord, pl->nchord, nt[0], list);
    else
        for (i = 0; i < n && m < SN * 2; i++)
            list[m++] = nt[i];
    for (i = 1; i < m; i++) {         /* sorted up */
        uint8_t v = list[i];
        for (j = i; j > 0 && list[j - 1] > v; j--)
            list[j] = list[j - 1];
        list[j] = v;
    }
    down = pat == 1 || (pat == 2 && !(pl->arp_dir ^= 1)) || (pat == 3 && (rng_next(&s->rng) & 1u));
    if (down)
        for (i = 0; i < m / 2; i++) {
            uint8_t v = list[i];
            list[i] = list[m - 1 - i];
            list[m - 1 - i] = v;
        }
    if (roll <= 0) {
        for (i = 0; i < m; i++)
            emit_note(s, t, list[i], vel, 0, tag + (uint32_t)i, len_q8, o);
        pl->nsroll = 0;
        pl->sroll_to_next = NEVER;
        return;
    }
    for (i = 0; i < m; i++)
        pl->sroll[i] = list[i];
    pl->nsroll = (uint8_t)m;
    pl->sroll_i = 0;
    pl->sroll_vel = (uint8_t)vel;
    pl->sroll_left = len_q8;
    pl->sroll_tag = tag;
    pl->sroll_to_next = 0;            /* the first note now (the players run right after the steps) */
}

static void step_roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->sroll_to_next < SEQ_DUE ? pl->sroll_to_next : 0, L = seq_step_q8(s, t), left;
    int roll = s_pp(s, t, TP_P1) > 63 ? 63 : s_pp(s, t, TP_P1);
    if (pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
        return;
    }
    left = pl->sroll_left > L / 4u ? pl->sroll_left : L / 4u;   /* (a note rolled past the chord's end: short) */
    emit_note(s, t, pl->sroll[pl->sroll_i], pl->sroll_vel, 0, pl->sroll_tag + pl->sroll_i, left, o);
    if (++pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
    } else
        pl->sroll_to_next = carry + L / 63u * (uint32_t)roll;
}

/* the keys down of a player that plays them itself (off, random: the others' notes are in sounding[]) let go: each the
 * note its press played, whatever the conductor plays now */
static void keys_direct_off(seq_t *s, int t, int player, const seq_sink_t *o)
{
    if (pl_direct(player))
        for (int n = 0; n < 128; n++)
            if (s->player[t].phys[n >> 5] >> (n & 31) & 1u)
                key_direct_off(s, t, n, s->heard[n & 127], o);
}
static void pedal_set(seq_t *s, int t, int on, int player, const seq_sink_t *o);
/* track t's player is ty now (KNOB 1, or a lock as its step starts: lock_send): the old player's notes go, the new
 * one starts fresh */
static void player_switch(seq_t *s, int t, int ty, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pl_direct(ty) && pl_direct(pl->type_seen) && ty != PL_RAND && pl->type_seen != PL_RAND) {   /* (off, echo, harmony:
                                       * the keys held sound on; a step's own echo cuts none) */
        pl->type_seen = (uint8_t)ty;
        return;
    }
    if (pl->pedal) {                  /* (the old player's pedal notes go; the pedal stays down) */
        pedal_set(s, t, 0, pl->type_seen, o);
        pl->pedal = 1;
    }
    keys_direct_off(s, t, pl->type_seen, o);
    sounding_off(s, t, o);
    arp_stop(s, t, o);
    pl->nsroll = 0;
    pl->sroll_to_next = NEVER;
    s->t[t].st_seed_pit = st_hash(0x1234567u ^ (uint32_t)(t + 1) * 0x9E3779B9u);
    s->t[t].st_seed_rh = st_hash(0x89ABCDEFu ^ (uint32_t)(t + 1) * 0x85EBCA6Bu);
    s->t[t].st_cycle = s->t[t].st_cyc = s->t[t].st_step = 0;
    s->t[t].st_pool_epoch = 0;
    s->t[t].st_pool_lane = 0xFF;
    pl->type_seen = (uint8_t)ty;
}
/* a track's player changed (or its latch turned off, no key down) while its notes sound: they go */
static void players_follow_par(seq_t *s, const seq_sink_t *o)
{
    int t;
    for (t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        int ty = s_player(s, t), la = s_pp(s, t, TP_P4) != 0;
        const uint8_t sp = (uint8_t)(arp_speed(s, t) + 1);
        if (sp != pl->arp_sp) {           /* the arp's rate changed (or the transport started): on from the new rate's next
                                           * line. A note due in the next 3 ms plays first, and none follows it sooner */
            pl->arp_sp = sp;
            if (s->playing && pl->arp_to_next != NEVER && pl->arp_to_next > (128u << 8)) {
                pl->arp_free = 0;
                pl->arp_first = 0;
                pl->arp_to_next = arp_line(s, t, s->step_tick ? 128u << 8 : 0);
            }
        }
        if (ty != pl->type_seen) {
            player_switch(s, t, ty, o);
            pl->latch_seen = (uint8_t)la;
        } else if (la != pl->latch_seen) {
            pl->latch_seen = (uint8_t)la;
            if (la || pl->nphys)
                continue;
            if (ty == PL_ARP && pl->latched) {
                pl->latched = 0;
                pl->nheld = 0;
                if (!pl->nsq)
                    arp_stop(s, t, o);
            } else if (ty == PL_STRUM)
                sounding_off(s, t, o);
        }
    }
}

static void phys_set(uint32_t *phys, uint8_t *nphys, int note, int on)
{
    uint32_t b = 1u << (note & 31);
    int had = (phys[note >> 5] & b) != 0;
    if (on && !had) {
        phys[note >> 5] |= b;
        if (nphys)
            (*nphys)++;
    } else if (!on && had) {
        phys[note >> 5] &= ~b;
        if (nphys)
            (*nphys)--;
    }
}

/* ----------------------------------------------------------- recording --- */
/* Keep the write destination until release, even across a scene or pattern change.
 * A pattern's page can move, so keep its index rather than a step pointer. */
_Static_assert(NSEQT * NPATT <= 256, "a recording destination must fit in one byte");
static void rec_hold(seq_t *s, int t, int note, int step)
{
    for (int i = 0; i < 8; i++)
        if (!s->rec_note[i]) {
            s->rec_note[i] = (uint8_t)note;
            s->rec_dest[i] = (uint8_t)(t * NPATT + s->ppat[t]);
            s->rec_step[i] = (uint8_t)step;
            s->rec_age[i] = 0;
            break;
        }
}

static void rec_step1(seq_t *s, int t, int note, int vel, int nudge);
/* live recording: the key into the track's pattern at the quantised step */
static void rec_key_on(seq_t *s, int t, int note, int vel)
{
    if (trk_off(s, t))
        return;
    tpat_t *tp = tpat(s, t);
    const int first = t == s->rec_target && !s->ext_noted;
    if (t == s->rec_target)
        s->ext_noted = 1;              /* (the take has a note: from here a pattern may grow, extend and auto) */
    seq_trk_t *tr = &s->t[t];
    uint32_t L = tr->step_q8 ? tr->step_q8 : seq_step_q8(s, t);
    int p = tr->pos, i, q = tp->quant > 100 ? 100 : tp->quant;
    int32_t age = (int32_t)(tr->age > L ? L : tr->age) - (int32_t)s->ahead, ticks;
    int early = 0, own = 0, own_p = -1, chord;
    step_t *st;
    if (!tr->started) {               /* (a take just begun: the rest of the chord that began it, on step 1 too) */
        if (!tr->to_next)
            rec_step1(s, t, note, vel, 0);
        return;
    }
    if (age < 0) {                    /* (the look-ahead: this step has not sounded yet; the key came in the one
                                       * before, which is what the player heard) */
        p = loop_before(tp, p);
        age += (int32_t)L;
        if (age < 0)
            age = 0;
    }
    if ((uint32_t)age > L / 2u) {     /* nearer the next step */
        if (first && p + 1 == pat_len(tp))
            s->ext_noted = 0;         /* (the take's first note, just ahead of step 1: there, and it goes round once more) */
        if (ext_grow(s, t, p, 1))     /* (a take that grows the pattern: into the bar to come, not back on step 1) */
            p++;
        else
            p = loop_after(tp, p, 0);
        age -= (int32_t)L;
        early = 1;
    }
    ticks = age * PPS / (int32_t)L;
    ticks = ticks * (100 - q) / 100;
    ticks = ticks < -12 ? -12 : ticks > 12 ? 12 : ticks;
    if (is_drum(s, t)) {              /* (a drum with a length of its own: the step of its own that plays then) */
        const int at = drum_at(s, t, note - 1, &own);
        if (at >= 0)
            own_p = (at + (p == tr->pos ? 0 : early ? 1 : own - 1)) % own;
    }
    chord = (s->rec_early >> t & 1u) && p == tr->pos;   /* (this chord's first notes came just ahead of the step: they stay) */
    if (early && (t < NTRK || t == AUX_BRAIN))   /* (the key sounds now: the step, still to come, leaves it out) */
        skip_add(tr, p, note, is_drum(s, t));
    if (own_p >= 0)
        p = own_p;
    st = pat_stw(s->P, tp, p);
    if (own_p < 0 && !chord && !(s->rec_written[t][p >> 5 & 1] >> (p & 31) & 1u) && (t == AUX_BRAIN || (s->rec_replace && t == s->rec_target))) {
        for (i = 0; i < SN; i++)      /* a new chord on the conductor (or replace): the step's old notes go */
            st->note[i] = 0;
    }
    s->rec_written[t][p >> 5 & 1] |= 1u << (p & 31);
    if (is_drum(s, t)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)vel;
            st->len = 0;
            st->nudge = (int8_t)ticks;
        }
        if (kit_add(st, note))
            kit_rec_fresh(s, t, p, note);
    } else if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)vel;
        st->len = 0;
        st->nudge = (int8_t)ticks;
    } else {
        for (i = 0; i < SN; i++)
            if (st->note[i] == note)
                break;
        if (i == SN)
            for (i = 0; i < SN; i++)
                if (!st->note[i]) {
                    st->note[i] = (uint8_t)note;
                    break;
                }
    }
    rec_hold(s, t, note, p);
}

static void rec_key_off(seq_t *s, int t, int note)
{
    int i, j;
    for (i = 0; i < 8; i++) {
        if (s->rec_note[i] != note || s->rec_dest[i] / NPATT != t)
            continue;
        s->rec_note[i] = 0;
        {                                         /* (rec_step: a step 0..255, always one) */
            int pat = s->rec_dest[i] % NPATT;
            tpat_t *tp = &s->P->pat[t][pat];
            if (!pat_has(tp, s->rec_step[i]))
                return;                          /* a cleared page must stay free */
            step_t *st = pat_stw(s->P, tp, s->rec_step[i]);
            uint32_t L = s->ppat[t] == pat && s->t[t].step_q8 ? s->t[t].step_q8 : six_q8(s) / 2u * ts_halves(tp);
            int len = (int)((s->rec_age[i] + L / 8u) / (L / 4u)), most = pat_len(tp) * 4;   /* quarter steps, rounded */
            len = step_len_code(len > most ? most : len);   /* (as long as the pattern at most) */
            if (is_drum(s, t)) {
                if (kit_has(st, note))
                    st->len = (uint8_t)len;
            } else
                for (j = 0; j < SN; j++)
                    if (st->note[j] == note)
                        st->len = (uint8_t)len;
        }
        return;
    }
}

static void tracks_go(seq_t *s)
{
    int t;
    for (t = 0; t < NSEQT; t++) {
        s->t[t].none = (uint8_t)trk_off(s, t);
        s->t[t].to_next = TICKS(s) || s->t[t].none ? NEVER : 0;
    }
    for (t = 0; t < NTRK; t++)
        s->player[t].arp_sp = 0;       /* (an arp held: onto the beat that starts here) */
}

/* the first key after REC + PLAY: the transport starts now, with the key on step 1 of its track (the step
 * fires right after and skips this note: the key itself is its sound) */
static void rec_step1(seq_t *s, int t, int note, int vel, int nudge)   /* the note onto step 1, sounding once */
{
    tpat_t *tp = tpat(s, t);
    if (t == s->rec_target)
        s->ext_noted = 1;              /* (the take has a note: rec_key_on) */
    step_t *st = pat_stw(s->P, tp, 0);
    int i;
    if (is_drum(s, t)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)vel;
            st->len = 0;
            st->nudge = (int8_t)nudge;
        }
        if (kit_add(st, note))
            kit_rec_fresh(s, t, 0, note);
    } else if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)vel;
        st->len = 0;
        st->nudge = (int8_t)nudge;
    } else {
        for (i = 0; i < SN; i++)
            if (st->note[i] == note)
                break;
        if (i == SN)
            for (i = 0; i < SN; i++)
                if (!st->note[i]) {
                    st->note[i] = (uint8_t)note;
                    break;
                }
    }
    rec_hold(s, t, note, 0);
    skip_add(&s->t[t], 0, note, is_drum(s, t));
}

/* a take's first note on step 1: on the conductor (a new chord), or to replace, the step's old notes go, once */
static void rec_fresh1(seq_t *s, int t)
{
    step_t *st = pat_stw(s->P, tpat(s, t), 0);
    if (!(s->rec_written[t][0] & 1u) && (t == AUX_BRAIN || (s->rec_replace && t == s->rec_target)))
        for (int i = 0; i < SN; i++)
            st->note[i] = 0;
    s->rec_written[t][0] |= 1u;
}
static void rec_go(seq_t *s, int t, int note, int vel, const seq_sink_t *o)
{
    int i;
    s->rec_wait = 0;
    tracks_go(s);
    for (i = 0; i < NSEQT; i++)
        ext_arm(s, i);
    s->six_to_next = TICKS(s) ? NEVER : 0;
    s->bar_six = 0;
    s->bar16 = 0;
    s->in_bar = 0;
    s->bar_fresh = 1;
    s->step_tick = 0;
    origins_zero(s);
    pll_start(s);
    if (!trk_off(s, t)) {
        s->rec_written[t][0] &= ~1u;
        rec_fresh1(s, t);
        rec_step1(s, t, note, vel, 0);
    }
    if (!s->ext && s->clock == SEQ_CLK_SEND)
        midi(o, 0xFA, 0, 0);
}

/* a key in the count-in's last bar, within half a step of the downbeat: it belongs to step 1 (nudged early, as
 * the quantise leaves it); the key sounds, the step skips it. Earlier keys are only heard. */
static void rec_count_in(seq_t *s, int t, int note, int vel)
{
    tpat_t *tp = tpat(s, t);
    uint32_t L = seq_step_q8(s, t), six = six_q8(s), left, q = tp->quant > 100 ? 100u : tp->quant;
    int32_t ticks;
    if (s->count_in != 1 || s->countin_six > bar_now(s) || TICKS(s) || trk_off(s, t))
        return;
    left = (s->six_to_next < SEQ_DUE ? 0u : s->six_to_next) + (bar_now(s) - s->countin_six) * six;
    if (left > L / 2u)
        return;
    rec_fresh1(s, t);
    ticks = -(int32_t)(left * PPS / L);
    ticks = ticks * (int32_t)(100u - q) / 100;
    rec_step1(s, t, note, vel, ticks < -12 ? -12 : ticks);
}

/* a key on an instrument track, inside the interrupt; raw = not through the brain (the link track) */
static void key_in(seq_t *s, int t, int note, int on, int vel, int raw, const seq_sink_t *o)
{
    player_t *pl;
    int player, had_phys, shifted;
    if (t < 0 || t >= NTRK || note < 1 || note > 127)
        return;
    pl = &s->player[t];
    player = s_player(s, t);
    had_phys = pl->nphys;
    if (!on && pl->pedal && !is_drum(s, t) && (pl->phys[note >> 5] >> (note & 31) & 1u) &&
        (player == PL_ARP || (pl_direct(player) && pl->nheld < 16))) {
        if (player != PL_ARP)         /* (the pedal holds it: its note and its recording go on till it is up) */
            held_add(pl, note);
        phys_set(pl->phys, &pl->nphys, note, 0);
        return;
    }
    if (raw) {                        /* (the conductor's chord: on its own steps alone, brain_key_in) */
    } else if (on && s->rec && s->playing && !s->count_in) {
        if (s->rec_wait)
            rec_go(s, t, note, vel, o);
        else
            rec_key_on(s, t, note, vel);
    } else if (on && s->rec && s->playing && s->count_in && !s->rec_wait) {
        rec_count_in(s, t, note, vel);
    } else if (!on)
        rec_key_off(s, t, note);      /* (a no-op unless the key was recorded) */
    if (on ? is_drum(s, t) : !(pl->phys[note >> 5] >> (note & 31) & 1u) &&
                             (is_drum(s, t) || (note <= NDRUM && pl->drums_down >> (note - 1) & 1u))) {
                                      /* a sound is held while its key is down, and let go as it was pressed: a kit's
                                       * key after its engine turned synth here, a synth's after it turned kit below */
        if (note > NDRUM)
            return;
        if (on) {
            pl->drums_down |= (uint16_t)(1u << (note - 1));
            emit_drum(s, t, note - 1, vel, 0, TAG_KEY, 0, o);
        } else if (pl->drums_down >> (note - 1) & 1u) {
            pl->drums_down &= (uint16_t)~(1u << (note - 1));
            if (o->drum_off)
                o->drum_off(o->ctx, t, note - 1);
            midi_off(s, t, kit_note0(s->par[t]) + note - 1, o);
        }
        return;
    }
    phys_set(pl->phys, &pl->nphys, note, on);
    shifted = raw ? note : clamp_note(brain_note(s, t, note));
    if (on && !s->quiet)
        s->heard[note & 127] = (uint8_t)shifted;
    else if (!on && !s->quiet)        /* (its MIDI note's off: the one its press sent) */
        shifted = s->heard[note & 127];
    switch (player) {
    case PL_ARP:
        if (on) {
            if (!had_phys && pl->latched) {   /* a new phrase replaces the latched one */
                pl->nheld = 0;
                pl->latched = 0;
            }
            held_add(pl, note);
            pl->arp_vel = (uint8_t)vel;
            if (pl->arp_to_next == NEVER) {
                pl->arp_i = 0;
                pl->arp_st = 0;
                pl->arp_free = 0;
                pl->arp_first = ARP_ARMED;
                pl->arp_to_next = arp_align(s, t);
            } else
                arp_again(s, t, o);
        } else {
            if (s_pp(s, t, TP_P4))
                pl->latched = 1;
            else {
                held_remove(pl, note);
                if (!pl->nheld && !pl->nsq)   /* (a step's notes keep it going) */
                    arp_stop(s, t, o);
            }
        }
        break;
    case PL_STRUM:
        if (on && had_phys)           /* a second key held and more: the keys held are the chord, as they are */
            strum_learn(s, t, raw, vel, o);
        else if (on)
            maestro_play(s, t, shifted, vel, o);
        else if (!s_pp(s, t, TP_P4) && !pl->nphys)
            sounding_off(s, t, o);
        break;
    case PL_HOLD:
        if (on) {
            if (!had_phys)
                sounding_off(s, t, o);
            player_note_on(s, t, shifted, vel, 0, TAG_PLAYER | (uint32_t)shifted, o);
            sounding_add(pl, shifted);
        }
        break;
    default:
        if (on)
            key_direct_on(s, t, note, shifted, vel, o);
        else
            key_direct_off(s, t, note, shifted, o);
        break;
    }
    if (on && t == brain_src(s)) {                    /* the FOLLOW track: its held keys are the chord */
        uint8_t nt[SN];
        int n = held_notes(pl->phys, nt);
        if (n)
            brain_set_near_notes(s, nt, n);
    }
}

/* the sustain pedal on track t (player: the track's player then): up, the notes it held whose keys are up let go
 * (and their recording ends there); also when the track's keys are all let go or its player changes */
static void pedal_set(seq_t *s, int t, int on, int player, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    pl->pedal = (uint8_t)(on != 0);
    if (on)
        return;
    if (player == PL_ARP) {
        for (int i = pl->nheld - 1; i >= 0; i--)
            if (!(pl->phys[pl->held[i] >> 5] >> (pl->held[i] & 31) & 1u) && !s_pp(s, t, TP_P4))
                held_remove(pl, pl->held[i]);
        if (!pl->nheld && !pl->nsq)
            arp_stop(s, t, o);
    } else if (pl_direct(player)) {
        for (int i = 0; i < pl->nheld; i++) {
            const int n = pl->held[i];
            if (pl->phys[n >> 5] >> (n & 31) & 1u)
                continue;             /* (pressed again meanwhile: its own off lets it go) */
            rec_key_off(s, t, n);
            key_direct_off(s, t, n, s->quiet ? clamp_note(brain_note(s, t, n)) : s->heard[n & 127], o);
        }
        pl->nheld = 0;
    }
}
static void keys_all_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i, w;
    echo_clear(s, t);
    pedal_set(s, t, 0, s_player(s, t), o);   /* (the pedal's notes too) */
    for (i = 0; i < NDRUM; i++)       /* a drum track's held sounds let go, their MIDI notes too */
        if (pl->drums_down >> i & 1u) {
            if (o->drum_off)
                o->drum_off(o->ctx, t, i);
            midi_off(s, t, kit_note0(s->par[t]) + i, o);
        }
    pl->drums_down = 0;
    keys_direct_off(s, t, s_player(s, t), o);
    for (w = 0; w < 4; w++)
        pl->phys[w] = 0;
    pl->nphys = 0;
    sounding_off(s, t, o);
    arp_stop(s, t, o);
    pl->nsroll = 0;
    pl->sroll_to_next = NEVER;
}
/* the keys held on track t let go as if lifted (a track left, a USB keyboard gone; KQ_LETGO): a held arp plays on,
 * and an arp on the steps; the rest end as a key's release ends them (keys_all_off, the transport's stop, ended every
 * arp: a tester's, at a turn of ALGORITHM, 2026-12-04) */
static void keys_let_go(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    pl->pedal = 0;                    /* (a keyboard gone: its pedal too; the keys below let go as lifted) */
    for (int i = 0; i < NDRUM; i++)
        if (pl->drums_down >> i & 1u) {
            if (o->drum_off)
                o->drum_off(o->ctx, t, i);
            midi_off(s, t, kit_note0(s->par[t]) + i, o);
        }
    pl->drums_down = 0;
    for (int n = 1; n < 128; n++)
        if (pl->phys[n >> 5] >> (n & 31) & 1u)
            key_in(s, t, n, 0, 1, 0, o);
    for (int w = 0; w < 4; w++)
        pl->phys[w] = 0;
    pl->nphys = 0;
}

/* a key on the BRAIN track: the keys held are the chord (the lowest its root); the link track plays the key as
 * pressed */
static void brain_key_in(seq_t *s, int note, int on, const seq_sink_t *o)
{
    if (note < 1 || note > 127)
        return;
    phys_set(s->brain_phys, 0, note, on);
    if (!on)
        rec_key_off(s, AUX_BRAIN, note);      /* (a no-op unless the key was recorded) */
    else if (s->rec && s->playing && !s->count_in && s->rec_wait)    /* the key that starts the take */
        rec_go(s, AUX_BRAIN, note, 100, o);
    else if (s->rec && s->playing && s->count_in && !s->rec_wait)
        rec_count_in(s, AUX_BRAIN, note, 100);
    else if (s->rec && s->playing && !s->count_in)   /* live record: the chords go on its steps */
        rec_key_on(s, AUX_BRAIN, note, 100);
    if (on) {
        uint8_t nt[SN];
        int n = held_notes(s->brain_phys, nt);
        brain_set_root(s, n ? nt[0] : note);
        brain_set_chord(s, nt, n);    /* (one key: its diatonic triad) */
    }
    if (s->brain_link >= 1 && s->brain_link <= NTRK)
        key_in(s, s->brain_link - 1, note, on, 100, 1, o);
}

/* a punch key: the bit moved to its target's octave; recorded into the PUNCH track while rec is on */
static void punch_in(seq_t *s, int fx, int on, int tgt)
{
    if (tgt >= 0 && tgt < NTRK)
        fx = (fx & 15) + grp_oct(s, tgt);
    if (!PX_VALID(fx))
        return;
    if (on) {
        s->punch_keys |= 1u << fx;
        s->punch_tgt[fx] = (uint8_t)(tgt >= 0 && tgt < NTRK ? tgt : 0xFF);
        if (s->rec && s->playing && !s->count_in && !s->rec_wait)
            rec_key_on(s, AUX_PUNCH, 1 + fx, 100);
    } else {
        s->punch_keys &= ~(1u << fx);
        rec_key_off(s, AUX_PUNCH, 1 + fx);
    }
}

/* the main loop's keys, played here */
enum { KQ_KEY, KQ_ALLOFF, KQ_BRAIN, KQ_PUNCH, KQ_MIDI, KQ_FLUSH, KQ_LETGO, KQ_PEDAL, KQ_SCALE };
static void key_queue(seq_t *s, int kind, int trk, int note, int on, int vel)
{
    uint8_t w = s->kq_w, n = (uint8_t)((w + 1) & 31);
    if (n == s->kq_r)
        return;                       /* full: the key is lost */
    s->kq[w] = (uint32_t)kind << 28 | (uint32_t)(trk & 15) << 20 | (uint32_t)(note & 127) << 8 |
               (uint32_t)(on ? 0x80 : 0) | (uint32_t)(vel & 127);
    s->kq_w = n;
}

static void keys_play(seq_t *s, const seq_sink_t *o)
{
    while (s->kq_r != s->kq_w) {
        uint32_t e = s->kq[s->kq_r];
        int kind = (int)(e >> 28), trk = (int)(e >> 20 & 15), note = (int)(e >> 8 & 127), on = (e & 0x80) != 0,
            vel = (int)(e & 127);
        s->kq_r = (uint8_t)((s->kq_r + 1) & 31);
        switch (kind) {
        case KQ_KEY: case KQ_MIDI:    /* (a key from MIDI in: quiet, and its player too till the FM-1's own key) */
            if (on && trk < NTRK)
                s->player[trk].quiet = kind == KQ_MIDI;
            s->quiet = kind == KQ_MIDI;
            key_in(s, trk, note, on, vel ? vel : 1, 0, o);
            s->quiet = 0;
            break;
        case KQ_ALLOFF: if (trk < NTRK) keys_all_off(s, trk, o); break;
        case KQ_LETGO: if (trk < NTRK) keys_let_go(s, trk, o); break;
        case KQ_PEDAL:                /* (MIDI's: quiet) */
            if (trk < NTRK) {
                s->quiet = 1;
                pedal_set(s, trk, on, s_player(s, trk), o);
                s->quiet = 0;
            }
            break;
        case KQ_BRAIN: brain_key_in(s, note, on, o); break;
        case KQ_SCALE:                /* (as it is: not through the player, the conductor or a recording) */
            if (trk < NTRK && !is_drum(s, trk)) {
                if (on)
                    player_note_on(s, trk, note, 100, 0, TAG_SCALE | (uint32_t)note, o);
                else
                    player_note_off(s, trk, note, TAG_SCALE | (uint32_t)note, o);
            }
            break;
        case KQ_PUNCH: punch_in(s, note, on, trk == 15 ? -1 : trk); break;
        case KQ_FLUSH: midi_flush(s, o); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------ transport --- */
/* where track t's grid is, as a step count since its step 1: the step playing now (cur) or the one due next */
static uint32_t grid_index(const seq_t *s, int t, int next)
{
    const seq_trk_t *tr = &s->t[t];
    uint32_t d = (uint32_t)ts_halves(tpat(s, t)) << 8, e = now_h8(s) - tr->origin_h8, six = six_q8(s) >> 9;
    if (!next)
        return (e + d / 2u) / d;
    if (!TICKS(s) && tr->to_next != NEVER && six)      /* (the next step's time, its offset in: the nearest grid step) */
        return (e + tr->to_next / six + d / 2u) / d;
    e += (uint32_t)s->ext_six * 512u / 6u;           /* (an external clock steps on its ticks: from the sixteenth */
    return (e < 512u ? 0u : (e - 512u) / d) + 1u;  /*  that played and its ticks since, the grid's next) */
}
/* a punch loop let go: the track goes on at the step it would be at had it never looped (its timer ran on), and
 * its passes count on from the grid's (the loop counted its own) */
static void loop_release(seq_t *s, int t)
{
    if (s->loop_free)                 /* (Setup's LOOP THROWS "drift": it goes on from where the loop left it) */
        return;
    seq_trk_t *tr = &s->t[t];
    uint32_t len = (uint32_t)loop_len(tpat(s, t)), kn, pass, at;
    if (!tr->started || (!TICKS(s) && tr->to_next == NEVER))   /* (an external clock steps it on its ticks: no timer) */
        return;
    kn = grid_index(s, t, 1);
    at = (uint32_t)loop_from(tpat(s, t)) + kn % len;
    pass = (uint32_t)tr->loop_pass + kn / len - tr->loop_grid_pass;
    if (at <= tr->pos && pass)                    /* (the step after wraps: the pass counts on its own) */
        pass--;
    tr->pass = (uint16_t)pass;
    grid_go(s, t, at, kn);
}

/* the punch state: the engine's masks, and the loops and fills starting or ending on each track */
static void punch_look(seq_t *s, const seq_sink_t *o)
{
    uint32_t u = s->punch_keys | s->punch_seq, d = u & 0xFFFu, m = u >> 16 & 0xFFFu;
    int t;
    if (d != s->punch_sent_d || m != s->punch_sent_m) {
        s->punch_sent_d = d;
        s->punch_sent_m = m;
        if (o->punch)
            o->punch(o->ctx, d, m);
    }
    if (!s->punch_keys && !s->punch_seq) {   /* no throw at all (fx_on is 0 for every one): what the loop would do */
        for (t = 0; t < NTRK; t++) {
            if (s->t[t].loop_on) {
                s->t[t].loop_on = 0;
                loop_release(s, t);
            }
            s->t[t].fill_on = 0;
        }
        return;
    }
    for (t = 0; t < NTRK; t++) {
        seq_trk_t *tr = &s->t[t];
        const uint32_t on = seq_punch_look(s, t), lp = on & (1u << PX_STUTTER | 1u << PX_REPEAT | 1u << PX_ECHO);
        if (lp) {
            int six = lp == 1u << PX_REPEAT ? 4 : 2, steps;
            if (!tr->loop_on) {       /* the punch-in point: the step playing */
                tr->loop_on = 1;
                tr->loop_from = tr->started ? tr->pos : 0;
                tr->echo_gain = 256;
                tr->loop_pass = tr->pass;
                tr->loop_grid_pass = (uint16_t)(grid_index(s, t, 0) / (uint32_t)loop_len(tpat(s, t)));
            }
            steps = six * 2 / ts_halves(tpat(s, t));
            tr->loop_span = (uint8_t)(steps < 1 ? 1 : steps);
        } else if (tr->loop_on) {
            tr->loop_on = 0;
            loop_release(s, t);
        }
        if (on & (1u << PX_BUILD | 1u << PX_FLOOR | 1u << PX_JUMBLE)) {
            int kind = on >> PX_BUILD & 1u ? 1 : on >> PX_FLOOR & 1u ? 2 : 3;
            if (!tr->fill_on && is_slice(s, t) && is_perc(s, t))   /* (a slice track in the melodic group: its notes) */
                fill_slices(s, t);
            else if (!tr->fill_on && !is_drum(s, t))
                fill_collect(s, t);
            if (!tr->fill_on || kind != tr->fill_kind)
                tr->fill_i = 0;
            tr->fill_on = 1;
            tr->fill_kind = (uint8_t)kind;
        } else
            tr->fill_on = 0;
    }
}

/* no throw now and none at the last look: nothing to do. The masks sent are 0 already, and no track has a loop or a fill
 * on: only a look with a throw's bit starts one, that look sends a mask that isn't 0, and the first look without a bit
 * after it ends them all and sends the 0 */
static inline __attribute__((always_inline)) void punch_update(seq_t *s, const seq_sink_t *o)
{
    if (s->punch_keys | s->punch_seq | s->punch_sent_d | s->punch_sent_m) {
        count(s);                     /* (a loop starts and ends at a place on the grid) */
        punch_look(s, o);
    }
}

static void do_start(seq_t *s, int from_top, const seq_sink_t *o)
{
    int t;
    if (from_top) {
        int at = s->req_at, end = 0, bars_in = 0, spp = s->req_spp - 1, rest = 0, spp_six = 0;
        s->req_spp = 0;
        if (spp >= 0 && !s->cl_on) {  /* Song Position Pointer: the song's slot and bars into it, the sixteenths
                                       * after; no song: every track at the step it would be on */
            const int bar = (int)bar_now(s);
            if (song_plays(s) && bar > 0) {
                const song_t *sg = &s->P->song;
                int bars = spp / bar, k = 0;
                rest = spp % bar;
                for (int n = 0; n < 4 * NSONG && bars > 0; n++) {   /* (a looped song: round again) */
                    const int r = sg->slot[k].rep ? sg->slot[k].rep : 1;
                    if (bars < r)
                        break;
                    bars -= r;
                    if (++k >= sg->len) {
                        if (!sg->loop) {
                            k = sg->len - 1, bars = 0, rest = 0;
                            break;
                        }
                        k = 0;
                    }
                }
                s->song_pos = (uint8_t)k;
                bars_in = bars;
                spp_six = spp / bar * bar + rest;
            } else
                rest = spp_six = spp;
        }
        if (s->cl_on) {               /* looping a change: from its start (the slot, the bars gone in it) */
            int f, n = song_plays(s) ? cl_plan(s, &f, &bars_in) : 0;
            if (n > 0) {
                s->song_pos = (uint8_t)f;
                s->cl_left = (uint8_t)n;
                at = 0;
            } else
                s->cl_on = 0, bars_in = 0;
        }
        bar_end(s, 1, o, &end);
        if (bars_in)
            s->song_rep = (uint8_t)(s->song_rep - bars_in);
        for (t = 0; t < NSEQT; t++)
            track_reset(s, t);
        s->req_at = 0;
        if (at > 0 || bars_in > 0 || rest > 0) {  /* from a page: each track from the step it would be on, that many
                                       * steps of the track asked for in (its scale: others at other speeds, at the
                                       * same time); a loop, that many bars into its slot; a Song Position Pointer,
                                       * its bars and sixteenths (halves of a sixteenth: 2 each) */
            int32_t h = bars_in ? (int32_t)bars_in * 2 * (int32_t)bar_now(s) : (int32_t)at * ts_halves(tpat(s, s->req_at_trk % NSEQT));
            h += (int32_t)rest * 2;
            for (t = 0; t < NSEQT; t++) {
                const tpat_t *tp = tpat(s, t);
                int f, e, p = (int)(h / ts_halves(tp)) % pat_len(tp);
                pat_loop(tp, &f, &e);
                if (p < f || p >= e)
                    p = f + (p - f + (e - f) * NSTEP) % (e - f);
                s->t[t].start_at = (uint16_t)(p + 1);
            }
        }
        bar_len_update(s);
        s->meter = s->P->song.meter;
        s->step_tick = (uint32_t)spp_six;  /* (a Song Position Pointer inside a bar: that far into it, so the next
                                       * bar line comes on time) */
        s->in_bar = (uint8_t)(s->step_tick % bar_now(s));
        s->bar16 = s->in_bar;
        s->bar_six = s->step_tick % s->bar_len;
        for (t = 0; t < NSEQT; t++)
            s->t[t].origin_h8 = s->step_tick << 9;   /* (now_h8's count) */
    }
    bar_len_update(s);
    for (t = 0; t < NSEQT; t++)
        ext_arm(s, t);
    s->mod_new = 1;                   /* (the MOD pattern from its step 1) */
    s->six_to_next = TICKS(s) ? NEVER : 0;
    s->ext_six = 5;
    s->bar_fresh = 1;
    s->clk_to_next = 0;
    s->playing = 1;
    s->countin_six = 0;
    if (!s->rec) {
        s->count_in = 0;
        s->rec_wait = 0;
    }
    if (s->count_in || s->rec_wait) {   /* nothing moves until the count-in is over / the first key comes */
        for (t = 0; t < NSEQT; t++)
            s->t[t].to_next = NEVER;
        if (s->rec_wait)
            s->six_to_next = NEVER;
    } else {
        tracks_go(s);
        if (!s->ext && s->clock == SEQ_CLK_SEND && from_top != 2)   /* (a loop's jump: the clock runs on) */
            midi(o, from_top ? 0xFA : 0xFB, 0, 0);
    }
    if (from_top != 2)
        pll_start(s);
}

/* a take that extended (rec_extend) ends, with REC or the transport: the pattern cut back to its last bar with notes,
 * never below the length it had before */
static void ext_trim(seq_t *s)
{
    tpat_t *tp;
    int last = -1, keep;
    if (!s->ext_len0)
        return;
    tp = &s->P->pat[s->ext_trk % NSEQT][s->ext_pat % NPATT];
    for (int i = 0; i < pat_len(tp); i++)
        if (!step_empty(pat_st(s->P, tp, i)))
            last = i;
    keep = bar_steps(s, tp);
    keep = (last / keep + 1) * keep;
    if (keep < s->ext_len0)
        keep = s->ext_len0;
    if (keep < tp_len(tp))
        tp_len_set(tp, keep);
    s->ext_len0 = 0;
}

static void do_stop(seq_t *s, const seq_sink_t *o)
{
    int t;
    s->playing = 0;
    ext_trim(s);
    s->cl_on = 0;
    s->rise_kind = 0;
    s->cut = 0;
    s->count_in = 0;
    s->rec_wait = 0;
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        cancel_offs(s, t, o);
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->stall = 0;
        tr->loop_on = 0;
        tr->fill_on = 0;
        kit_rt_clear(s, t);
        if (tr->bend_on) {
            tr->bend_on = 0;
            if (o->bend)
                o->bend(o->ctx, t, 0);
            tr->bend_last = 0;
        }
    }
    for (t = 0; t < NTRK; t++)
        keys_all_off(s, t, o);
    for (t = 0; t < 8; t++)
        s->rec_note[t] = 0;
    s->punch_seq = 0;
    punch_update(s, o);
    s->mod_own = s->mod_held = s->mod_n = 0;   /* (the MOD lanes let go with the locks: the knobs' values back) */
    s->mod_pat = 0xFF;
    locks_release(s, o);
    s->six_to_next = NEVER;
    if (s->scene < NSCENE) {          /* the chord back to the scene's, where PLAY starts it: stopped, a following
                                       * track's keys play as written, not in the last chord heard (#103) */
        s->brain_deg = s->P->scene[s->scene].brain_deg;
        brain_chord_from_deg(s);
    }
    if (!s->ext && s->clock == SEQ_CLK_SEND)
        midi(o, 0xFC, 0, 0);
}

/* a stop (STOP, MIDI's, the song's end); stopped already: the players let go (hold, latched arps) */
static void stop_now(seq_t *s, const seq_sink_t *o)
{
    int t;
    s->wv_rec = 0;                    /* (the recorded weaves end with the transport) */
    echo_clear(s, -1);
    for (t = 0; t < NSEQT; t++)
        s->wv_left[t] = 0, s->wv_rec_at[t] = 0xFF;
    if (s->playing)
        do_stop(s, o);
    else
        for (t = 0; t < NTRK; t++)
            keys_all_off(s, t, o);
}

/* the sixteenth: the metronome, the count-in, the bar, the fills */
/* the WEAVE track, a sixteenth: its step's tracks weave for the step's length (wv_rec); recording, what is held or
 * latched (wv_live) is written: a weave starting marks this step, one going on lengthens the step it started on */
static void weave_tick(seq_t *s)
{
    wvpat_t *wp = &s->P->weave[s->wv_ppat % NPATT];
    int len = wp->len < 1 ? 16 : wp->len > WV_NSTEP ? WV_NSTEP : wp->len, pos = (int)(s->step_tick % (uint32_t)len), t;
    wv_step_t *st = &wp->st[pos];
    uint32_t m = wv_mask(st), rec = 0;
    int writing = s->rec && s->playing && !s->count_in && !s->rec_wait;
    for (t = 0; t < NSEQT; t++) {
        if (s->wv_left[t])
            s->wv_left[t]--;
        if (m >> t & 1u) {
            int l = st->len ? st->len : 1;
            if (l > s->wv_left[t])
                s->wv_left[t] = (uint8_t)l;
        }
        if (s->wv_left[t])
            rec |= 1u << t;
        if (writing && (s->wv_live >> t & 1u)) {
            if (s->wv_rec_at[t] >= WV_NSTEP) {
                s->wv_rec_at[t] = (uint8_t)pos;
                m |= 1u << t;
                st->m1 = (uint8_t)(m >> 8);
                st->m0 = (uint8_t)m;
                if (!st->len)
                    st->len = 1;
            } else {
                wv_step_t *s0 = &wp->st[s->wv_rec_at[t]];
                if (s0->len < len)
                    s0->len++;
            }
        } else
            s->wv_rec_at[t] = 0xFF;
    }
    s->wv_rec = (uint16_t)rec;
}

static void six_tick(seq_t *s, const seq_sink_t *o)
{
    uint32_t carry = s->six_to_next < SEQ_DUE ? s->six_to_next : 0;
    int line, beat = meter_beat(meter_of(s->P->song.meter));
    if (s->count_in) {
        if (s->countin_six >= bar_now(s)) {
            s->countin_six = 0;
            s->count_in--;
        }
        if (s->count_in) {
            if (s->metronome && s->countin_six % beat == 0 && o->metro)
                o->metro(o->ctx, s->countin_six == 0);
            s->countin_six++;
            s->bar16 = (uint8_t)(s->countin_six % bar_now(s));
            s->six_to_next = TICKS(s) ? NEVER : carry + six_q8(s);
            s->pll_six++;
            return;
        }
        tracks_go(s);                 /* the count-in is over: this sixteenth is the downbeat, recording begins */
        s->bar_six = 0;
        s->bar_fresh = 1;
        s->step_tick = 0;
        s->in_bar = 0;
        origins_zero(s);
        if (!s->ext && s->clock == SEQ_CLK_SEND)
            midi(o, 0xFA, 0, 0);
    }
    if (s->meter != s->P->song.meter) {                  /* it changed: the bars as if counted so from the start */
        s->meter = s->P->song.meter;
        s->in_bar = (uint8_t)(s->step_tick % bar_now(s));
        if (!s->in_bar)
            s->in_bar = (uint8_t)bar_now(s);              /* (a bar line now) */
    }
    line = s->step_tick && s->in_bar >= bar_now(s);       /* a bar line (the time signature) */
    if (s->in_bar >= bar_now(s))
        s->in_bar = 0;
    if (s->cl_on && line && !s->bar_fresh && (s->cl_left <= 1 || !song_plays(s))) {
        int t;                        /* looping a change: its last bar is over, back to its start (the notes
                                       * held end; the tails ring on) */
        for (t = 0; t < NSEQT; t++) {
            seq_trk_t *tr = &s->t[t];
            cancel_offs(s, t, o);
            tr->loop_on = 0;
            tr->fill_on = 0;
            kit_rt_clear(s, t);
        }
        do_start(s, 2, o);
        if (s->playing) {
            s->six_to_next = carry;
            six_tick(s, o);           /* (this sixteenth, from the loop's start: bar_fresh, no jump again) */
        }
        return;
    }
    if (s->cl_on && line && !s->bar_fresh)
        s->cl_left--;
    if (s->bar_six >= s->bar_len)
        s->bar_six = 0;
    {
        int top = s->bar_six == 0 && !s->bar_fresh;           /* track 1's span came round */
        int grid = s->cue < NSCENE && s->cue_end != 1, due = grid && line && !cue_more(s, s->step_tick);
        int wait = grid && !due;                              /* a scene cued to a bar line: not before it */
        uint32_t ch = 0;
        int end = 0;
        if (song_plays(s) ? line && !s->bar_fresh : top && !wait)   /* the bar: cues, the song (its slots
                                                               * count bars, whatever track 1's length) */
            ch = bar_end(s, 0, o, &end);
        else if (due)                 /* a bar line inside a longer pattern: a scene cued
                                       * to the bar starts here */
            ch = bar_end(s, 0, o, &end);
        else if (line)                /* the patterns cued per track switch here, not later */
            for (int t = 0; t < NSEQT; t++)
                if (s->pcue[t] < NPATT) {
                    if (s->pcue[t] != s->ppat[t]) {
                        s->ppat[t] = s->pcue[t];
                        ch |= 1u << t;
                    }
                    s->pcue[t] = 0xFF;
                }
        if (end) {                    /* the song's over: stopped at its bar line, before this sixteenth's steps (the
                                       * sixteenth first in seq_advance) and its clock */
            stop_now(s, o);
            return;
        }
        if (ch)
            restart(s, ch);
    }
    {
        uint32_t tc = to_change(s);
        s->to_change = (uint16_t)(tc > 0xFFFFu ? 0xFFFFu : tc);
    }
    riser_plan(s, o);
    mod_tick(s, line, o);
    s->bar_fresh = 0;
    s->bar16 = s->in_bar;
    if ((s->metronome == SEQ_METRO_ON || (s->metronome == SEQ_METRO_REC && s->rec)) &&
        s->bar16 % beat == 0 && o->metro)
        o->metro(o->ctx, s->bar16 == 0);
    fire_fills(s, o);
    weave_tick(s);
    s->bar_six++;
    s->in_bar++;
    s->step_tick++;
    s->pll_six++;
    s->six_to_next = TICKS(s) ? NEVER : carry + six_q8(s);
}

/* the clock in's tempo, from one tick more (D samples after the last). A tick is seen at its block's start, so one
 * tick's time is out by up to a block (5.8 ms, a fifth of a tick at 89 BPM): the tempo is the ticks over the time
 * since the clock came (or changed tempo), halved past 8 s so a slow drift is followed, and it moves only when that
 * leaves it by 0.3 %, to a tenth of a BPM. Tick by tick it swung 88-90 BPM, and the delay, timed by it, bent its
 * echoes (up to 4 semitones). A beat 3 % off the tempo is a new tempo, from that beat */
static void ext_tempo(seq_t *s, uint32_t d)
{
    float est, raw;
    if (d >= SEQ_FS / 2u || !s->ext_lock) {  /* a new clock (or one back after a gap): count from this tick */
        s->ext_t = s->ext_beat = 0;
        s->ext_n = 0;
        s->ext_bn = 0;
        s->ext_lock = 1;
        return;
    }
    s->ext_t += d;
    s->ext_beat += d;
    s->ext_n++;
    if (!s->ext_t)
        return;
    est = (float)SEQ_FS * 60.0f * (float)s->ext_n / (24.0f * (float)s->ext_t);
    if (++s->ext_bn < 24) {
        if (s->ext_lock == 1)             /* the first beat: the tempo so far */
            s->ext_bpm = est;
        return;
    }
    raw = (float)SEQ_FS * 60.0f / (float)s->ext_beat;
    if (raw > est * 1.03f || raw < est * 0.97f) {
        s->ext_t = s->ext_beat;
        s->ext_n = 24;
        est = raw;
    }
    if (s->ext_t > 8u * SEQ_FS) {
        s->ext_t >>= 1;
        s->ext_n >>= 1;
    }
    s->ext_beat = 0;
    s->ext_bn = 0;
    if (s->ext_lock == 1 || est > s->ext_bpm * 1.003f || est < s->ext_bpm * 0.997f)
        s->ext_bpm = (float)(int32_t)(est * 10.0f + 0.5f) * 0.1f;
    s->ext_lock = 2;
}

/* external clock ticks: arm the sixteenth and the steps they complete */
static void ext_ticks(seq_t *s)
{
    uint32_t n = s->ext_pending;
    int t;
    s->ext_pending = 0;
    for (; n; n--) {
        ext_tempo(s, s->ext_since);
        s->ext_since = 0;
        if (!s->playing || s->rec_wait)
            continue;
        if (++s->ext_six >= 6) {
            s->ext_six = 0;
            s->six_to_next = 0;
        }
        if (s->count_in)
            continue;
        for (t = 0; t < NSEQT; t++) {
            seq_trk_t *tr = &s->t[t];
            if (++tr->ext_ticks < ext_tps(s, t))
                continue;
            tr->ext_ticks = 0;
            if (tr->to_next == NEVER && !tr->none) {
                int32_t off = tr->off_q8;   /* this step's own offset, never early */
                tr->to_next = off > 0 ? (uint32_t)off : 0;
            }
        }
    }
    if (s->ext && s->pll_n >= PLL_READY)
        pll_lock(s);
}

/* ------------------------------------------------------------- the API --- */
void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL])
{
    uint32_t i;
    uint8_t *z = (uint8_t *)s;
    int t;
    for (i = 0; i < sizeof *s; i++)
        z[i] = 0;
    s->P = P;
    s->par = par;
    for (t = 0; t < NTRK; t++)
        for (i = 0; i < sizeof s->pl_lock[0]; i++)
            s->pl_lock[t][i] = LOCK_NONE;
    s->bpm = 120.0f;
    s->ext_bpm = 120.0f;
    s->clock = SEQ_CLK_RECEIVE;
    s->cue = 0xFF;
    s->req_scene = 0xFF;
    s->rng = 0x2545F491u;
    for (i = 0; i < NPUNCH_FX; i++)
        s->punch_tgt[i] = 0xFF;
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        tr->rng = 0x9E3779B9u * (uint32_t)(t + 1);
        if (t < NTRK) {
            s->drift_seed[t] = st_hash((uint32_t)t + 77u);
            s->drift_every[t] = 2;        /* a new variation every 4 passes */
        }
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->st_pool_lane = 0xFF;
        tr->jump_to = 0xFFFF;
        tr->bq_go = 0xFF;
        s->ppat[t] = P->scene[0].pat[t] < NPATT ? P->scene[0].pat[t] : 0;
        s->pcue[t] = 0xFF;
        s->wv_rec_at[t] = 0xFF;
    }
    for (t = 0; t < NTRK; t++) {
        s->player[t].arp_to_next = NEVER;
        s->player[t].arp_to_off = NEVER;
        s->player[t].sent_ch = (uint8_t)t;
        s->player[t].roll_to_next = NEVER;
        s->player[t].sroll_to_next = NEVER;
        s->player[t].sq_to_off = NEVER;
        s->player[t].chord[0] = 60;   /* strum's chord until keys held together set one: a major triad */
        s->player[t].chord[1] = 64;
        s->player[t].chord[2] = 67;
        s->player[t].nchord = 3;
    }
    for (i = 0; i < NLANE; i++)
        s->lrt[i].applied = LOCK_NONE;
    s->mod_pat = 0xFF;
    s->mute = P->scene[0].mute;
    for (int k = 0; k < NKITM; k++)
        s->kmute[k] = P->scene[0].kmute[k];
    s->brain_scale = BS_MAJOR;
    s->wv_ppat = (uint8_t)(P->scene[0].weave % NPATT);
    s->six_to_next = NEVER;
    s->clk_to_next = 0;
    bar_len_update(s);
}

/* the timers counted down by the time since the last count (run_q8), and what comes first found: the next event (ev_q8),
 * the next note-off (off_q8, apart: seq_until_event), the tracks whose arp runs (arps). The tracks' steps and the
 * sixteenth count down with the transport stopped too, but are no event then. A Player's timer is mostly NEVER, all ones:
 * so are the five of a Player at rest and-ed (its roll's time left, sroll_left, is read only while the roll runs) */
static void count(seq_t *s)
{
    const uint32_t dq = s->run_q8, on = s->playing ? 0u : NEVER;
    uint32_t ev, off = NEVER, m, v;
    int t;
    s->run_q8 = 0;
    ev = s->six_to_next | on;         /* (counted down in every call: the song's place is read from it) */
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        v = tr->to_next = less_q8(tr->to_next, dq);
        v |= on;
        ev = v < ev ? v : ev;
        v = tr->sub_to_next = less_q8(tr->sub_to_next, dq);
        v |= on;
        ev = v < ev ? v : ev;
        tr->age += dq;
        for (m = tr->off_mask; m; m &= m - 1u) {   /* (the pending ones: off_mask) */
            seq_off_t *e = &tr->off[__builtin_ctz(m)];
            v = e->off_at = less_q8(e->off_at, dq);
            off = v < off ? v : off;
        }
    }
    s->arps = 0;
    for (t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        for (m = s->ksub[t]; m; m &= m - 1u) {
            kit_rt_t *r = &s->krt[t][__builtin_ctz(m)];
            r->sub = less_q8(r->sub, dq);
        }
        if ((pl->arp_to_next & pl->arp_to_off & pl->roll_to_next & pl->sroll_to_next & pl->sq_to_off) == NEVER)
            continue;
        v = pl->arp_to_next = less_q8(pl->arp_to_next, dq);
        ev = v < ev ? v : ev;
        if (v != NEVER)
            s->arps |= (uint8_t)(1u << t);
        v = pl->roll_to_next = less_q8(pl->roll_to_next, dq);
        ev = v < ev ? v : ev;
        v = pl->sroll_to_next = less_q8(pl->sroll_to_next, dq);
        ev = v < ev ? v : ev;
        pl->sroll_left = pl->sroll_left > dq ? pl->sroll_left - dq : 0;
        v = pl->arp_to_off = less_q8(pl->arp_to_off, dq);
        off = v < off ? v : off;
        v = pl->sq_to_off = less_q8(pl->sq_to_off, dq);
        off = v < off ? v : off;
    }
    for (t = 0; t < 8; t++)
        if (s->rec_note[t])
            s->rec_age[t] += dq;
    for (t = 0; t < s->echo_hi; t++)
        if (s->echo[t].left) {
            v = s->echo[t].at = less_q8(s->echo[t].at, dq);
            ev = v < ev ? v : ev;
        }
    s->ev_q8 = ev;
    s->off_q8 = off;
    s->counted = 1;
}

uint32_t seq_until_event(seq_t *s, uint32_t n)
{
    uint32_t m = n, mo, e;            /* the next event; the next off (an off may wait for an event just after it) */
    if (s->kq_r != s->kq_w || s->req_start || s->req_cont || s->req_stop || s->req_scene != 0xFF)
        return 1;                     /* keys or requests wait: play them now */
    if (!s->counted)
        count(s);
    for (e = s->arps; e; e &= e - 1u) {
        const int t = __builtin_ctz(e);
        if (s->player[t].arp_sp != arp_speed(s, t) + 1)
            return 1;                 /* its rate changed: its next note moves now (players_follow_par) */
    }
    if (s->ev_q8 != NEVER && (e = timer_now(s, s->ev_q8) >> 8) < m)
        m = e;
    if (s->off_q8 != NEVER && (mo = timer_now(s, s->off_q8) >> 8) + SEQ_NEAR < m)
        m = mo;                       /* an off on its own: on time; else it joins the event after it */
    if (s->pll_slew > 0 && s->pll && s->playing) {   /* (the clock's loop: the time it waits, or skips) */
        m += (uint32_t)s->pll_slew >> 8;
        m = m > n ? n : m;
    }
    else if (s->pll_slew < 0 && s->pll && s->playing)
        m = m > ((uint32_t)-s->pll_slew >> 8) ? m - ((uint32_t)-s->pll_slew >> 8) : 1u;
    return m ? m : 1;
}

/* fire what is due: over again while something is (an event may make another due at once), a pass in this order: the
 * sixteenth, the tracks (their offs, their step, its next ratchet), the players, the echoes. Nothing due, no pass: it would find
 * each timer over SEQ_DUE. (mod_deferred is set by a sixteenth's, and done with by its pass's end) */
static void fire_due(seq_t *s, const seq_sink_t *o)
{
    int t, i, i2, guard;
    uint32_t m;
    count(s);
    for (guard = 0; guard < 8 && (s->ev_q8 < SEQ_DUE || s->off_q8 < SEQ_DUE); guard++) {
        s->steady = 0;                /* (a lock may set a Player, a scene bring other patterns) */
        if (s->playing && s->six_to_next < SEQ_DUE) {   /* the sixteenth first: its bar may restart tracks */
            SQ_T(q0);
            six_tick(s, o);
            SQ_ADD(0, q0);
        }
        for (i2 = 0; i2 < NSEQT; i2++) {       /* the aux tracks first, then the FOLLOW track: their steps set what
                                                * the others hear */
            seq_trk_t *tr;
            int src = brain_src(s), k = i2 - (NSEQT - NTRK);
            t = k < 0 ? NTRK + i2 : src < 0 ? k : k == 0 ? src : k <= src ? k - 1 : k;
            tr = &s->t[t];
            for (m = tr->off_mask; m; ) {      /* note-offs before a new step at the same time (the pending ones,
                                                * lowest first; the mask read again past each: as the scan was) */
                i = __builtin_ctz(m);
                if (tr->off[i].off_at < SEQ_DUE)
                    fire_off(s, t, &tr->off[i], o);
                m = tr->off_mask & ~((2u << i) - 1u);
            }
            if (!s->playing)
                continue;
            if (tr->to_next < SEQ_DUE) {
                SQ_T(q1);
                fire_step(s, t, o);
                SQ_ADD(1, q1);
            }
            if (tr->sub_to_next < SEQ_DUE) {
                SQ_T(q2);
                fire_sub(s, t, o);
                SQ_ADD(2, q2);
            }
        }
        if (mod_deferred)
            mod_finish(s, -1, o);
        for (t = 0; t < NTRK; t++) {
            player_t *pl = &s->player[t];
            if (pl->arp_to_off < SEQ_DUE)
                arp_off(s, t, o);
            if (pl->sq_to_off < SEQ_DUE)       /* a step's notes end (before the arp's next note) */
                step_arp_end(s, t, o);
            if (pl->arp_to_next < SEQ_DUE) {
                s->quiet = pl->quiet && pl->nheld;   /* keys from MIDI in: the arp's notes stay in (a step's go out) */
                arp_fire(s, t, 0, o);
                s->quiet = 0;
            }
            if (pl->roll_to_next < SEQ_DUE) {
                s->quiet = pl->quiet;        /* (the maestro's roll: always a key's) */
                roll_fire(s, t, o);
                s->quiet = 0;
            }
            if (pl->sroll_to_next < SEQ_DUE)
                step_roll_fire(s, t, o);
        }
        echo_fire(s, o);
        count(s);
    }
}

/* something was asked for: a start, a stop, a scene, a key, a hand on a MOD lane's knob; or a clock in ticks, or is gone */
static inline __attribute__((always_inline)) int asked(const seq_t *s)
{
    return (s->req_stop | s->req_start | s->req_cont | s->mod_hn | (s->req_scene ^ 0xFF) | (s->kq_r ^ s->kq_w)) || s->ext_pending ||
           (s->ext && (s->ext_since > SEQ_FS / 2u || s->clock != SEQ_CLK_RECEIVE));
}
/* the settings a call follows are as the last one left them: BRAIN's, the Players', the patterns' scales and lengths. Then
 * brain_follow_par, players_follow_par and resync would change nothing (what each compares, in one look). Asked in a
 * render's first call (k 0), and after anything ran (steady 0): the main loop, which sets them, does not run in between */
static int settings_same(const seq_t *s)
{
    const uint8_t *e = &s->par[AUX_BRAIN][TP_E1];
    const unsigned src = e[0] <= NTRK ? e[0] : 0u;
    uint32_t route = 0;
    int t;
    if (s->brain_src != src || s->brain_link != (e[3] <= NTRK ? e[3] : 0) || e[1] != s->brain_seen[1] || e[2] != s->brain_seen[2] ||
        !s->brain_chord)
        return 0;
    for (t = 0; t < NTRK; t++) {
        const uint8_t *p = s->par[t], *lock = s->pl_lock[t];
        const player_t *pl = &s->player[t];
        int ty = p[TP_PLAYER], la = p[TP_P4], sp = p[TP_P1];
        if (p[TP_BRAIN] && t + 1u != src && p[TP_ENGINE] != EG_DRUMLINE)
            route |= 1u << t;
        if ((lock[0] & lock[TP_P1 - TP_PLAYER] & lock[TP_P4 - TP_PLAYER]) != LOCK_NONE)   /* (one is locked) */
            ty = s_player(s, t), la = s_pp(s, t, TP_P4), sp = s_pp(s, t, TP_P1);
        if (ty != pl->type_seen || (la != 0) != pl->latch_seen || (sp > NARPSPD - 1 ? NARPSPD - 1 : sp) + 1 != pl->arp_sp)
            return 0;
    }
    if (route != s->brain_route)
        return 0;
    for (t = 0; s->playing && t < NSEQT; t++) {
        const seq_trk_t *tr = &s->t[t];
        const unsigned pt = s->ppat[t];
        const tpat_t *tp = &s->P->pat[t][pt < NPATT ? pt : 0];
        int len, f, e, sc;
        if (!tr->started || !tr->grid_h)
            continue;
        len = tp->nst ? tp->nst : PAT_STEPS;   /* (tp_len, pat_loop, ts_halves: here no call leaves the RAM) */
        f = tp->lstart, e = tp->lend, sc = TP_SC(tp);
        if (e > f && e < len)
            len = e;
        if (f < len)
            len -= f;
        if (tr->grid_len != len - 1 || tr->grid_h != (sc >= NTS ? 2 : sc > TS_6 ? 16 << (sc - TS_8) : sc ? 2 * sc : 1))
            return 0;
    }
    return 1;
}

/* what was asked for since the last call, and what the settings changed */
static void take_asked(seq_t *s, const seq_sink_t *o)
{
    int t;
    count(s);                         /* (what follows reads and sets timers) */
    if (s->ext_pending)
        s->ext = 1;
    else if (s->ext && (s->ext_since > SEQ_FS / 2u || s->clock != SEQ_CLK_RECEIVE)) {   /* the clock gone for 0.5 s
                                                                                          (or not followed): internal */
        s->ext = 0;
        s->pll = s->pll_on = 0;
        s->pll_slew = 0;
        if (s->playing && !s->rec_wait) {
            for (t = 0; t < NSEQT; t++)
                if (s->t[t].to_next == NEVER && !s->count_in && !s->t[t].none)
                    s->t[t].to_next = 0;
            if (s->six_to_next == NEVER)
                s->six_to_next = 0;
        }
    }
    brain_follow_par(s);
    if (s->req_stop) {
        s->req_stop = 0;
        stop_now(s, o);
    }
    if (s->req_start) {
        s->req_start = 0;
        do_start(s, 1, o);
    }
    if (s->req_cont) {
        s->req_cont = 0;
        do_start(s, 0, o);
    }
    if (s->req_scene != 0xFF) {       /* a scene now */
        uint8_t next[NSEQT];
        uint32_t ch = 0;
        int k2 = s->req_scene;
        s->req_scene = 0xFF;
        if (k2 < NSCENE) {
            scene_read(s, k2, next, 1);
            if (mod_want(s, k2) != mod_cur(s))
                s->mod_new = 1;
            if (o->scene)
                o->scene(o->ctx, k2);
            for (t = 0; t < NSEQT; t++)
                if (next[t] != s->ppat[t] || s->t[t].none != trk_off(s, t)) {
                    s->ppat[t] = next[t];
                    ch |= 1u << t;
                }
            if (ch && s->playing)
                restart(s, ch);
            else if (ch)
                bar_len_update(s);
        }
    }
    if (s->ext_pending)
        ext_ticks(s);
    if (s->mod_hn)
        mod_hands(s, o);
    punch_update(s, o);
    players_follow_par(s, o);
    if (s->kq_r != s->kq_w) {
        keys_play(s, o);
        punch_update(s, o);           /* the keys just played may have started a loop or a fill (none played: nothing
                                       * it looks at has changed since the look above) */
    }
    if (s->playing)                   /* a scale or length changed: back in phase */
        for (t = 0; t < NSEQT; t++)
            resync(s, t);
}

void seq_advance(seq_t *s, uint32_t k, const seq_sink_t *o)
{
    uint32_t dq = k << 8, run, due = 0;   /* (due: something may be, whatever the count says) */
    adv_k = k;
    mod_deferred = 0;
    lane_in_call = 1;                         /* (each track's lanes made at their first use in this call: lane_mask) */
    s->ext_since += k;
    s->pll_now += dq;
    if (asked(s) || (!(k && s->steady) && !settings_same(s))) {
        take_asked(s, o);
        due = 1;
        s->steady = 0;
    } else if (!(k && s->steady)) {
        punch_update(s, o);           /* (a throw's group or loop length may have been set; steady: as it was found) */
        s->steady = 1;
    }
    /* move time (onto the clock's loop: a little less, or more) */
    if (!s->pll || !s->playing)
        s->pll_slew = 0;
    else if (s->pll_slew > 0) {
        const uint32_t w = (uint32_t)s->pll_slew < dq ? (uint32_t)s->pll_slew : dq;
        dq -= w;
        s->pll_slew -= (int32_t)w;
    } else if (s->pll_slew < 0) {
        dq += (uint32_t)-s->pll_slew;
        s->pll_slew = 0;
    }
    run = s->run_q8 + dq;
    s->run_q8 = run;
    s->six_to_next = less_q8(s->six_to_next, dq);
    if (!s->ext && s->clock == SEQ_CLK_SEND)     /* the clock waits for a stretch's end (its byte leaves after the render anyway):
                                       * not clamped, so a late tick keeps its lateness and the next is on time */
        s->clk_to_next -= (int32_t)dq;
    SQ_T(qf);
    if (due || !s->counted || run + SEQ_DUE > s->ev_q8 || run + SEQ_DUE > s->off_q8 || run >> 28)
        fire_due(s, o);               /* (else nothing is due; run_q8 is counted down before it runs over) */
    SQ_ADD(6, qf);
    if (s->playing && !s->ext && s->clock == SEQ_CLK_SEND && s->clk_to_next < (int32_t)SEQ_DUE) {
        midi(o, 0xF8, 0, 0);
        s->clk_to_next += (int32_t)(six_q8(s) / 6u);   /* 24 ppqn */
    }
    /* the smooth things: bends (each stretch: the synth glides them across its chunks) and lock ramps (once a block) */
    if (s->bends)
        bends_tick(s, k, o);
    if (!(k && s->steady)) {
        mod_update(s, o);
        locks_tick(s, k, o);
    } else if (s->ramps)              /* (steady: no lane was edited or has gone since the last look) */
        locks_tick(s, k, o);
    lane_masks_ok = lane_in_call = 0;
    if (!s->steady)                   /* (nothing ran: the throws are as the look above found them) */
        punch_update(s, o);
    if (!s->playing && !s->ext)
        s->clk_to_next = 0;
}

/* the players' notes due now (a key's first: an arp aligned to now, a roll's first note): seq_advance's own loop,
 * the players only */
static void players_due(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        if (pl->arp_to_off < SEQ_DUE)
            arp_off(s, t, o);
        if (pl->sq_to_off < SEQ_DUE)
            step_arp_end(s, t, o);
        if (pl->arp_to_next < SEQ_DUE) {
            s->quiet = pl->quiet && pl->nheld;
            arp_fire(s, t, 0, o);
            s->quiet = 0;
        }
        if (pl->roll_to_next < SEQ_DUE) {
            s->quiet = pl->quiet;
            roll_fire(s, t, o);
            s->quiet = 0;
        }
        if (pl->sroll_to_next < SEQ_DUE)
            step_roll_fire(s, t, o);
    }
}

void seq_keys_live(seq_t *s, uint32_t lead, const seq_sink_t *o)
{
    if (s->kq_r == s->kq_w)
        return;
    s->live_lead = lead;
    count(s);
    punch_update(s, o);
    keys_play(s, o);
    punch_update(s, o);               /* (as seq_advance: the keys may have started a loop or a fill) */
    players_due(s, o);
    s->counted = s->steady = 0;       /* (notes started: their offs, a player's next) */
    s->live_lead = 0;
}

void seq_start_at(seq_t *s, int trk, int step)
{
    s->req_at_trk = (uint8_t)(trk >= 0 && trk < NSEQT ? trk : 0);
    s->req_at = (int16_t)(step > 0 && step < NSTEP ? step : 0);
    s->req_start = 1;
}
void seq_start(seq_t *s, int from_start)
{
    s->req_at = 0;
    if (from_start)
        s->req_start = 1, s->req_spp = 0;
    else
        s->req_cont = 1;
}
void seq_song_position(seq_t *s, int six)
{
    if (!s->playing)
        s->req_spp = six > 0 ? six + 1 : 1;
}
void seq_loop_change(seq_t *s, int k, int lead)
{
    s->cl_slot = (uint8_t)(k < 0 ? 0 : k);
    s->cl_lead = (uint8_t)(lead < 1 ? 1 : lead);
    s->cl_on = 1;
    s->song_on = 1;
    s->req_at = 0;
    s->req_start = 1;
}
void seq_stop(seq_t *s)
{
    /* Cancel only requests older than this Stop. A subsequent Start/Continue
     * queued before seq_advance must survive the deferred Stop cleanup. */
    s->req_start = s->req_cont = 0;
    s->req_stop = 1;
}
void seq_continue(seq_t *s)
{
    if (s->req_spp)                   /* (a place given: from there, as a start; Song Position Pointer) */
        s->req_at = 0, s->req_start = 1;
    else
        s->req_cont = 1;
}
int seq_ext_from(seq_t *s, int src, int tick)
{
    if (!s->ext && !s->ext_pending) {              /* (no clock followed, or gone for half a second: this port's,
                                                    * a Start's too, whose clock seq_ext_start waits for) */
        (void)tick;
        s->ext_src = (uint8_t)src;
        return 1;
    }
    return s->ext_src == (uint8_t)src;
}

/* a Start or Continue in with no clock running (the clock starts with the transport): the steps wait for its first
 * tick, as with the clock running, not the FM-1's own timer (a tick early, 2026-12-18); the tempo counted afresh, its
 * own until then. No tick in half a second: its own time (seq_advance) */
void seq_ext_start(seq_t *s)
{
    if (s->clock != SEQ_CLK_RECEIVE || s->ext || s->ext_pending)
        return;
    s->ext = 1;
    s->ext_since = 0;
    s->ext_lock = 0;
    s->ext_bpm = s->bpm;
}

void seq_ext_clock(seq_t *s)
{
    uint32_t d;
    if (s->clock != SEQ_CLK_RECEIVE)
        return;
    if (s->req_start || s->req_cont)
        s->pll_tk++;
    d = pll_tick(s);
    if (s->pll && s->ext) {           /* (the loop holds: the tick is its) */
        ext_tempo(s, d);
        s->ext_since = 0;
        return;
    }
    s->ext_pending++;
}

void seq_cue_scene(seq_t *s, int scene, int at)
{
    if (scene < 0 || scene >= NSCENE)
        return;
    if (s->playing) {
        s->cue_end = (uint8_t)(song_plays(s) ? 0 : at);   /* (the song counts bars: a cue over it, the bar) */
        s->cue = scene == s->scene ? 0xFF : (uint8_t)scene;   /* the scene playing: no cue */
    } else
        s->req_scene = (uint8_t)scene;
}

int seq_cue_left(const seq_t *s)
{
    if (!s->playing || s->cue >= NSCENE || s->cue == s->scene)
        return -1;
    if (s->cue_end != 1) {                            /* the sixteenths fired before the bar line's */
        const uint32_t left = (bar_now(s) - s->in_bar) % bar_now(s);
        return (int)(left + cue_more(s, s->step_tick + left));
    }
    return s->bar_six >= s->bar_len ? 0 : (int)(s->bar_len - s->bar_six);
}

void seq_set_scene(seq_t *s, int scene)
{
    if (scene >= 0 && scene < NSCENE)
        s->req_scene = (uint8_t)scene;
}

void seq_cue_pattern(seq_t *s, int trk, int pat)
{
    if (trk < 0 || trk >= NSEQT || pat < 0 || pat >= NPATT)
        return;
    if (s->playing)
        s->pcue[trk] = (uint8_t)pat;
    else {
        s->ppat[trk] = (uint8_t)pat;
        if (trk == 0)
            bar_len_update(s);
    }
}

void seq_key(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_KEY, trk, note, on, vel); }
void seq_key_midi(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_MIDI, trk, note, on, vel); }
void seq_key_all_off(seq_t *s, int trk) { key_queue(s, KQ_ALLOFF, trk, 0, 0, 0); }
void seq_pedal(seq_t *s, int trk, int on) { key_queue(s, KQ_PEDAL, trk, 0, on, 0); }
void seq_keys_let_go(seq_t *s, int trk) { key_queue(s, KQ_LETGO, trk, 0, 0, 0); }
void seq_midi_notes_off(seq_t *s) { key_queue(s, KQ_FLUSH, 0, 0, 0, 0); }
void seq_scale_key(seq_t *s, int trk, int note, int on) { key_queue(s, KQ_SCALE, trk, note, on, 0); }
void seq_brain_key(seq_t *s, int note, int on) { key_queue(s, KQ_BRAIN, AUX_BRAIN, note, on, 0); }

void seq_punch_key(seq_t *s, int fx, int on, int target_trk)
{
    if (!PX_VALID(fx))
        return;
    key_queue(s, KQ_PUNCH, target_trk >= 0 && target_trk < NTRK ? target_trk : 15, fx, on, 0);
}

void seq_maestro_record(seq_t *s, int trk, const uint8_t *notes, int n)
{
    player_t *pl;
    int i;
    if (trk < 0 || trk >= NTRK)
        return;
    pl = &s->player[trk];
    if (n > SN * 2)
        n = SN * 2;
    pl->nchord = 0;
    for (i = 0; i < n; i++)
        pl->chord[i] = notes[i];
    pl->nchord = (uint8_t)n;
}

void seq_rec(seq_t *s, int on)
{
    s->rec = (uint8_t)(on != 0);
    s->rec_wait = (uint8_t)(on == 2 && !s->playing);
    if (on) {                                         /* auto: a take on an empty pattern finds its length */
        const tpat_t *tp = s->rec_target < NSEQT ? tpat(s, s->rec_target) : 0;
        int empty = tp != 0;
        for (int i = 0; empty && i < NSTEP; i++)
            empty = step_empty(pat_st(s->P, tp, i));
        s->ext_ok = (uint8_t)(s->rec_auto && empty);
    } else
        s->ext_ok = 0;
    s->ext_noted = 0;
    if (!on)
        ext_trim(s);
}

int seq_rec_pos(const seq_t *s, int trk)
{
    const seq_trk_t *tr;
    const tpat_t *tp;
    uint32_t L, run, since;
    if (trk < 0 || trk >= NSEQT)
        return 0;
    tr = &s->t[trk];
    tp = tpat(s, trk);
    if (!s->playing || !tr->started)
        return 0;
    L = tr->step_q8 ? tr->step_q8 : seq_step_q8(s, trk);
    do {                              /* (the main loop: a render between the two reads moves time from one to the other) */
        run = s->run_q8;
        since = *(const volatile uint32_t *)&tr->age;
    } while (run != s->run_q8);
    since += run;
    if (since < s->ahead) {           /* (the look-ahead: the step has not sounded yet; the one before is heard) */
        uint32_t age = since + L - s->ahead;
        return age > L / 2u ? tr->pos : loop_before(tp, tr->pos);
    }
    return since - s->ahead > L / 2u ? loop_after(tp, tr->pos, 0) : tr->pos;
}

void seq_rec_knob(seq_t *s, int trk, int param, int val)
{
    int k;
    if (trk < 0 || trk >= NSEQT || trk_off(s, trk))   /* ("-" in this scene: no lane into the P1 behind it) */
        return;
    int p = seq_rec_pos(s, trk);
    k = lane_alloc(s->P->lane, trk, s->ppat[trk], param, p);
    if (k < 0)
        return;
    s->P->lane[k].val[LV(p)] = (uint8_t)(val > 254 ? 254 : val < 0 ? 0 : val);
}

int seq_step_rec(seq_t *s, int trk, int step, int note, int vel)
{
    step_t *st;
    int i;
    if (trk < 0 || trk >= NSEQT || step < 0 || step >= NSTEP || note < 1 || note > 127)
        return 0;
    st = pat_stw(s->P, tpat(s, trk), step);
    if (is_drum(s, trk)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
            st->len = 0;
        }
        if (!kit_add(st, note))
            return 0;
        kit_rec_fresh(s, trk, step, note);
        return 1;
    }
    if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
        st->len = 0;
        return 1;
    }
    for (i = 0; i < SN; i++)
        if (st->note[i] == note)
            return 0;
    for (i = 0; i < SN; i++)
        if (!st->note[i]) {
            st->note[i] = (uint8_t)note;
            return 1;
        }
    return 0;
}

int seq_step_add_notes(seq_t *s, int trk, int step, const uint8_t *notes, int n, int vel)
{
    step_t *st;
    int i, k = 0;
    if (trk < 0 || trk >= NSEQT || step < 0 || step >= NSTEP)
        return 0;
    st = pat_stw(s->P, tpat(s, trk), step);
    for (i = 0; i < n; i++)
        if (is_drum(s, trk))
            kit_toggle(st, notes[i]);
        else
            step_toggle_note(st, notes[i]);
    if (vel > 0 && !step_empty(st))
        st->vel = (uint8_t)(vel > 127 ? 127 : vel);
    if (is_drum(s, trk))
        return __builtin_popcount(kit_mask(st));
    for (i = 0; i < SN; i++)
        k += st->note[i] != 0;
    return k;
}

void seq_bar_go(seq_t *s, int trk, int go, int from, int to)
{
    seq_trk_t *tr = &s->t[trk];
    tpat_t *tp = tpat(s, trk);
    if (!tr->started || tr->to_next == NEVER) {       /* stopped: the loop now */
        tr->bq_go = 0xFF;
        tp->lstart = (uint8_t)from;
        tp->lend = (uint8_t)to;
        return;
    }
    tr->bq_f = (uint8_t)from;
    tr->bq_e = (uint8_t)to;
    tr->bq_go = (uint8_t)go;
}
