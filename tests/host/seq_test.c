/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer tests: a recording sink logs every event with its sample time; each test builds a
 * pattern, runs the sequencer the way the engine does (seq_until_event / seq_advance) and checks the
 * log. Prints "ok name" per test; exits 1 on the first failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "chords.h"
#include "fx.h"                      /* (MS_DFILT: a MOD lane on the master's drums filter) */

enum { E_ON, E_OFF, E_DRUM, E_LOCK, E_BEND, E_PUNCH, E_MIDI, E_STEP, E_SCENE, E_METRO, E_PAN, E_DOFF, E_GHOST };
typedef struct {
    int kind;
    uint32_t t;
    int trk, a, b, c;
    uint32_t tag;
} ev_t;
#define NEV 60000
static ev_t ev[NEV];
static int nev;
static uint32_t now;
uint32_t pat_lock(void) { return 0; }   /* (pattern.c's page lock: no interrupt here) */
void pat_unlock(uint32_t f) { (void)f; }
static patterns_t P;
static uint8_t par[NALLTRK][NTP];
static seq_t S;
static const char *cur = "";

static void log_ev(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    if (nev < NEV) {
        ev_t *e = &ev[nev++];
        e->kind = kind;
        e->t = now;
        e->trk = trk;
        e->a = a;
        e->b = b;
        e->c = c;
        e->tag = tag;
    }
}
static void s_on(void *x, int trk, int note, int vel, int glide, uint32_t tag) { (void)x; log_ev(E_ON, trk, note, vel, glide, tag); }
static void s_off(void *x, int trk, uint32_t tag) { (void)x; log_ev(E_OFF, trk, 0, 0, 0, tag); }
static void s_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x;
    log_ev(E_DRUM, trk, sound, vel, pitch, (uint32_t)(sh | lg << 1));
}
static void s_lock(void *x, int trk, int param, int val) { (void)x; log_ev(E_LOCK, trk, param, val, 0, 0); }
static void s_bend(void *x, int trk, int cents) { (void)x; log_ev(E_BEND, trk, cents, 0, 0, 0); }
static void s_punch(void *x, uint32_t d, uint32_t m) { (void)x; log_ev(E_PUNCH, -1, (int)d, (int)m, 0, 0); }
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2) { (void)x; log_ev(E_MIDI, -1, st, d1, d2, 0); }
static void s_step(void *x, int trk, int step) { (void)x; log_ev(E_STEP, trk, step, 0, 0, 0); }
static void s_scene(void *x, int sc) { (void)x; log_ev(E_SCENE, -1, sc, 0, 0, 0); }
static void s_metro(void *x, int acc) { (void)x; log_ev(E_METRO, -1, acc, 0, 0, 0); }
static void s_pan(void *x, int trk, int pan) { (void)x; log_ev(E_PAN, trk, pan, 0, 0, 0); }
static void s_drum_off(void *x, int trk, int sound) { (void)x; log_ev(E_DOFF, trk, sound, 0, 0, 0); }
static void s_ghost(void *x, int trk, int sound, int vel) { (void)x; log_ev(E_GHOST, trk, sound, vel, 0, 0); }
static const seq_sink_t sink = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0};

static void fail(const char *what)
{
    int i;
    printf("FAIL %s: %s\n", cur, what);
    for (i = 0; i < nev && i < 400; i++)
        if (ev[i].kind != E_STEP)
        printf("  %6u kind %d trk %d a %d b %d c %d tag %x\n", ev[i].t, ev[i].kind, ev[i].trk, ev[i].a, ev[i].b, ev[i].c,
               ev[i].tag);
    exit(1);
}
#define CHECK(c) do { if (!(c)) fail(#c); } while (0)

static void reset(void)
{
    int t;
    patterns_init(&P);
    memset(par, 0, sizeof par);
    for (t = 0; t < NTRK; t++)
        par[t][TP_ENGINE] = EG_KNIT;
    seq_init(&S, &P, par);
    S.clock = SEQ_CLK_INTERNAL;
    nev = 0;
    now = 0;
}

static void run(uint32_t n)
{
    while (n) {
        uint32_t k = seq_until_event(&S, n);
        now += k;
        seq_advance(&S, k, &sink);
        n -= k;
    }
}
static void run_to(uint32_t t) { run(t > now ? t - now : 0); }
static void mrun(uint32_t n);
static void run_blocks(uint32_t n)    /* as engine_render: a block (256) at a time, each split at its events */
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        run(b);
        n -= b;
    }
}
static void start(void)
{
    now = 0;
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
}
static void stop(void)
{
    seq_stop(&S);
    seq_advance(&S, 0, &sink);
}
#define L16 5512u                     /* a sixteenth at 120 BPM: 5512.5 samples */
static int near(uint32_t t, uint32_t want, uint32_t tol) { return t + tol >= want && t <= want + tol; }
static step_t *st(int trk, int step) { return pat_stw(&P, &P.pat[trk][0], step); }
static void note(int trk, int step, int n, int vel)   /* (a kit track's: sound n added to the step's) */
{
    if (trk < NTRK && par[trk][TP_ENGINE] == EG_DRUMLINE)
        kit_add(st(trk, step), n);
    else
        st(trk, step)->note[0] = (uint8_t)n;
    st(trk, step)->vel = (uint8_t)vel;
}
static int count(int kind, int trk)
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == kind && (trk < 0 || ev[i].trk == trk);
    return n;
}
static ev_t *nth(int kind, int trk, int k)
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == kind && (trk < 0 || ev[i].trk == trk) && k-- == 0)
            return &ev[i];
    return 0;
}
static ev_t *on_n(int k) { return nth(E_ON, 0, k); }
static int midi_n(int status)         /* the MIDI messages with this status byte (0x90 | ch, 0x80 | ch) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_MIDI && ev[i].a == status;
    return n;
}
static ev_t *off_of(const ev_t *on)   /* the off of this note on (the first off with its tag after it) */
{
    int i;
    for (i = (int)(on - ev) + 1; i < nev; i++)
        if (ev[i].kind == E_OFF && ev[i].trk == on->trk && ev[i].tag == on->tag)
            return &ev[i];
    return 0;
}
static int in_major(int n) { return (0x0AB5 >> (n % 12)) & 1; }

/* ------------------------------------------------------------- the tests --- */
static void t_timing(void)
{
    cur = "timing";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(on_n(0) && on_n(0)->t == 0 && on_n(0)->a == 60);
    CHECK(on_n(1) && near(on_n(1)->t, L16, 1) && on_n(1)->a == 62);
    CHECK(nth(E_STEP, 0, 0)->t == 0 && nth(E_STEP, 0, 1)->a == 1);
    /* the next pass: step 1 again at 16 sixteenths, exact to the sample (Q8 carries) */
    run(14 * L16 + 40);
    CHECK(on_n(2) && near(on_n(2)->t, 16 * 5512 + 8, 1));
    printf("ok %s\n", cur);
}

static void t_scale(void)
{
    cur = "scale";
    reset();
    P.pat[0][0].scale = TS_2;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(on_n(1) && near(on_n(1)->t, 2 * L16 + 1, 1));
    reset();
    P.pat[0][0].scale = TS_HALF;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(L16);
    CHECK(on_n(1) && near(on_n(1)->t, L16 / 2, 1));
    printf("ok %s\n", cur);
}

/* grooves: the project's type, the pattern's signed amount */
static void t_groove(void)
{
    int i, ons;
    cur = "groove";
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = 99;          /* the upbeats half a sixteenth late */
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    note(0, 2, 64, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 + L16 / 2, 2));
    CHECK(near(on_n(2)->t, 2 * L16 + 1, 1));
    /* +50: a quarter sixteenth, the old swing 75 % */
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = 50;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 + L16 / 4, 24) && on_n(1)->b == 100);   /* swing leaves the velocity */
    /* -50: the same, early */
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = -50;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 - L16 / 4, 24));
    /* stretch at the full amount: beat 2 two ticks early, beat 4 four ticks late, both 10 louder; -99 mirrors
     * the timing, the velocity stays */
    reset();
    S.groove_type = GR_STRETCH;
    P.pat[0][0].groove = 99;
    note(0, 4, 60, 100);
    note(0, 8, 62, 100);
    note(0, 12, 64, 100);
    start();
    run(13 * L16);
    CHECK(near(on_n(0)->t, 4 * L16 + 2 - 2 * (L16 / 24), 3) && on_n(0)->b == 110);
    CHECK(near(on_n(1)->t, 8 * L16 + 4, 3) && on_n(1)->b == 100);
    CHECK(near(on_n(2)->t, 12 * L16 + 6 + 4 * (L16 / 24), 3) && on_n(2)->b == 110);
    reset();
    S.groove_type = GR_STRETCH;
    P.pat[0][0].groove = -99;
    note(0, 4, 60, 100);
    note(0, 12, 64, 100);
    start();
    run(13 * L16);
    CHECK(near(on_n(0)->t, 4 * L16 + 2 + 2 * (L16 / 24), 3) && on_n(0)->b == 110);
    CHECK(near(on_n(1)->t, 12 * L16 + 6 - 4 * (L16 / 24), 3) && on_n(1)->b == 110);
    /* weave, not random: the "and" of 1 and 3 eight ticks late and 6 louder, of 2 and 4 four ticks early and 6
     * softer, the rest on the grid; -99 swaps early and late, the velocity stays; two runs agree */
    for (i = 0; i < 2; i++) {
        int k, amt = i ? -99 : 99;
        static const int ST[6] = {0, 2, 4, 6, 10, 14}, TK[6] = {0, 8, 0, -4, 8, -4}, VE[6] = {100, 106, 100, 94, 106, 94};
        int pass;
        for (pass = 0; pass < 2; pass++) {
            reset();
            S.groove_type = GR_WEAVE;
            P.pat[0][0].groove = (int8_t)amt;
            for (k = 0; k < 6; k++)
                note(0, ST[k], 60 + k, 100);
            start();
            run(16 * L16);
            CHECK(count(E_ON, 0) == 6);
            for (k = 0; k < 6; k++) {
                int tk = amt > 0 ? TK[k] : -TK[k];
                CHECK(near(on_n(k)->t, (uint32_t)((int32_t)(ST[k] * L16) + ST[k] / 2 + tk * (int32_t)L16 / 24), 3));
                CHECK(on_n(k)->b == VE[k]);
            }
        }
    }
    /* accent: the velocity table scaled by the amount */
    reset();
    S.groove_type = GR_ACCENT;
    P.pat[0][0].groove = 50;
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    start();
    run(2 * L16);
    CHECK(on_n(0)->b == 110 && on_n(1)->b == 97);
    /* a random type rolls per hit within its range: drunk at 99 lands within +-6 ticks and +-20 velocity */
    reset();
    S.groove_type = GR_DRUNK;
    P.pat[0][0].groove = 99;
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    start();
    run(40 * L16);
    ons = count(E_ON, 0);
    CHECK(ons >= 39 && ons <= 41);
    for (i = 1; i < ons; i++) {
        uint32_t want = (uint32_t)i * L16 + (uint32_t)i / 2u;
        CHECK(near(on_n(i)->t, want, 6 * (L16 / 24) + 3));
        CHECK(on_n(i)->b >= 80 && on_n(i)->b <= 120);
    }
    /* no amount: straight, whatever the type */
    reset();
    S.groove_type = GR_DRUNK;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(near(on_n(1)->t, L16, 1) && on_n(1)->b == 100);
    /* a nudge: +12 ticks = half a step late */
    reset();
    note(0, 1, 60, 100);
    st(0, 1)->nudge = 12;
    start();
    run(2 * L16);
    CHECK(near(on_n(0)->t, L16 + L16 / 2, 2));
    printf("ok %s\n", cur);
}

static void t_length(void)
{
    cur = "length";
    reset();
    note(0, 0, 60, 100);
    note(0, 4, 62, 100);
    st(0, 4)->len = 2;
    note(0, 8, 64, 100);
    st(0, 8)->len = 8;
    start();
    run(12 * L16);
    CHECK(nth(E_OFF, 0, 0) && near(nth(E_OFF, 0, 0)->t, L16 / 2, 1));              /* the pattern's: 50 % of a step */
    CHECK(near(nth(E_OFF, 0, 1)->t, 4 * L16 + L16 / 2, 2));                        /* half a step */
    CHECK(near(nth(E_OFF, 0, 2)->t, 10 * L16 + 5, 2) && nth(E_OFF, 0, 2)->tag == on_n(2)->tag);   /* two steps */
    /* the pattern's note length as a percentage: 100 = a whole step, 25 = a quarter */
    P.pat[0][0].nlen = 100;
    stop();
    nev = 0;
    start();
    run(2 * L16);
    CHECK(near(nth(E_OFF, 0, 0)->t, L16, 1));
    P.pat[0][0].nlen = 25;
    stop();
    nev = 0;
    start();
    run(2 * L16);
    CHECK(near(nth(E_OFF, 0, 0)->t, L16 / 4, 1));
    printf("ok %s\n", cur);
}

/* patterns past 64 steps (format 37): their steps on pages from the pool, a page for each quarter with steps; locks on
 * pages too (a lane each), handed on at a page's end; a full pool, and a page past a pattern's length taken back */
static void t_pages(void)
{
    ev_t *on, *lk;
    tpat_t *tp = &P.pat[0][0];
    int k, i, n20 = 0, n90 = 0, nfree = 0;
    cur = "pages";
    reset();
    tp_len_set(tp, 256);
    CHECK(tp_len(tp) == 256 && tp->nst == 0);
    note(0, 0, 60, 100);
    note(0, 10, 61, 100);
    note(0, 100, 62, 100);
    note(0, 200, 63, 100);
    note(0, 255, 64, 100);
    CHECK(pat_pages_free(&P) == NPAGE - 3 && pat_has(tp, 0) && pat_has(tp, 64) && !pat_has(tp, 128) && pat_has(tp, 192));
    k = lane_alloc(P.lane, 0, 0, TP_CUT, 10);    /* a lock on step 11 (page 1) and one on step 201 (page 4) */
    P.lane[k].val[LV(10)] = 20;
    k = lane_alloc(P.lane, 0, 0, TP_CUT, 200);
    P.lane[k].val[LV(200)] = 90;
    CHECK(lane_count(P.lane) == 2 && step_has_lock(P.lane, 0, 0, 200) && !step_has_lock(P.lane, 0, 0, 72) &&
          lane_find(P.lane, 0, 0, TP_CUT, 200) == k && lane_find(P.lane, 0, 0, TP_CUT, 130) < 0);
    start();
    run(257 * L16);
    CHECK(count(E_ON, 0) == 6);
    on = on_n(2);
    CHECK(on && on->a == 62 && near(on->t, 100 * L16 + 50, 4));
    on = on_n(4);
    CHECK(on && on->a == 64 && near(on->t, 255 * L16 + 127, 4));
    on = on_n(5);                                /* round to step 1 */
    CHECK(on && on->a == 60 && near(on->t, 256 * L16 + 128, 4));
    for (i = 0; i < nev; i++) {
        lk = &ev[i];
        if (lk->kind != E_LOCK || lk->a != TP_CUT)
            continue;
        n20 += lk->b == 20 && near(lk->t, 10 * L16 + 5, 2);
        n90 += lk->b == 90 && near(lk->t, 200 * L16 + 100, 2);
        nfree += lk->b == LOCK_NONE;             /* (steps 101 and 256 play unlocked: the knob's value back) */
    }
    CHECK(n20 == 1 && n90 == 1 && nfree == 2);
    stop();
    /* a jump to beat 51 (step 201): value 56 */
    reset();
    tp_len_set(tp, 256);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_JUMP;
    st(0, 0)->cval = 56;
    note(0, 200, 70, 100);
    start();
    run(3 * L16);
    on = on_n(1);
    CHECK(on && on->a == 70 && near(on->t, L16, 4));
    stop();
    /* a copy: its own pages; freeing the first leaves it whole */
    reset();
    tp_len_set(&P.pat[1][0], 192);
    pat_stw(&P, &P.pat[1][0], 150)->note[0] = 70;
    CHECK(pat_copy(&P, &P.pat[1][1], &P.pat[1][0]) == 0 && tp_len(&P.pat[1][1]) == 192 &&
          pat_st(&P, &P.pat[1][1], 150)->note[0] == 70 && P.pat[1][1].pg[2] && P.pat[1][1].pg[2] != P.pat[1][0].pg[2]);
    pat_free(&P.pat[1][0]);
    CHECK(pat_st(&P, &P.pat[1][1], 150)->note[0] == 70 && step_empty(pat_st(&P, &P.pat[1][0], 150)) &&
          pat_pages_free(&P) == NPAGE - 1);
    /* the pool full: a write goes nowhere (pat_no_room) till a page past some pattern's length can be taken back */
    reset();
    for (k = 0; k < NSEQT * NPATT - 1; k++)
        pat_stw(&P, &P.pat[k / NPATT][k % NPATT], 0)->note[0] = 60;
    tp_len_set(&P.pat[9][7], 128);
    pat_stw(&P, &P.pat[9][7], 70)->note[0] = 61;
    CHECK(pat_pages_free(&P) == 0 && !pat_no_room);
    pat_stw(&P, tp, 64)->note[0] = 62;
    CHECK(pat_no_room && !pat_has(tp, 64) && step_empty(pat_st(&P, tp, 64)));
    pat_no_room = 0;
    tp_len_set(&P.pat[9][7], 64);                /* its second page past its length: kept, till needed */
    CHECK(pat_has(&P.pat[9][7], 70));
    pat_stw(&P, tp, 64)->note[0] = 62;
    CHECK(!pat_no_room && pat_has(tp, 64) && !pat_has(&P.pat[9][7], 70) && pat_st(&P, tp, 64)->note[0] == 62 &&
          step_empty(pat_st(&P, tp, 70)));
    printf("ok %s\n", cur);
}

static void t_long_page(void)          /* a note held past its page: step 16 to 20 of a 32-step pattern */
{
    ev_t *on;
    cur = "long_page";
    reset();
    tp_len_set(&P.pat[0][0], 32);
    note(0, 15, 60, 100);
    st(0, 15)->len = 20;              /* five steps */
    start();
    run(24 * L16);
    on = on_n(0);
    CHECK(on && near(on->t, 15 * L16 + 7, 4));
    CHECK(off_of(on) && near(off_of(on)->t, 20 * L16 + 10, 6));
    /* longer than sixteen steps (whole steps past them), and round from the pattern's end to its start */
    CHECK(step_len_q(step_len_code(20 * 4)) == 80 && step_len_code(64 * 4) == 112 && step_len_q(112) == 256);
    /* past 64 steps, whole beats up to 256 (format 37): 65 steps round up to 68, 256 is the longest */
    CHECK(step_len_q(step_len_code(65 * 4)) == 68 * 4 && step_len_code(256 * 4) == LEN_MAX && step_len_q(LEN_MAX) == 1024);
    CHECK(step_len_code(2000 * 4) == LEN_MAX && step_len_q(step_len_code(200 * 4)) == 200 * 4);
    stop();
    reset();
    tp_len_set(&P.pat[0][0], 32);
    note(0, 0, 60, 100);
    st(0, 0)->len = (uint8_t)step_len_code(20 * 4);
    note(0, 28, 62, 100);
    st(0, 28)->len = (uint8_t)step_len_code(8 * 4);
    start();
    run(40 * L16);
    on = on_n(0);
    CHECK(on && on->a == 60 && off_of(on) && near(off_of(on)->t, 20 * L16 + 10, 8));
    on = on_n(1);
    CHECK(on && on->a == 62 && off_of(on) && near(off_of(on)->t, 36 * L16 + 18, 10));
    printf("ok %s\n", cur);
}

static void t_chord(void)
{
    cur = "chord";
    reset();
    st(0, 0)->note[0] = 60;
    st(0, 0)->note[1] = 64;
    st(0, 0)->note[2] = 67;
    st(0, 0)->note[3] = 71;
    st(0, 0)->vel = 90;
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 4 && count(E_OFF, 0) == 4);
    CHECK(on_n(3)->a == 71 && on_n(3)->b == 90 && on_n(0)->tag != on_n(3)->tag);
    printf("ok %s\n", cur);
}

static void t_pulse(void)
{
    cur = "pulse";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 1;               /* two repeats: the step plays three times, over steps 2 and 3 */
    note(0, 1, 62, 100);              /* (covered: it gives way) */
    note(0, 3, 64, 100);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_ON, 0) == 4);
    CHECK(on_n(1)->a == 60 && near(on_n(1)->t, L16, 1));
    CHECK(on_n(2)->a == 60 && near(on_n(2)->t, 2 * L16 + 1, 1));
    CHECK(on_n(3)->a == 64 && near(on_n(3)->t, 3 * L16 + 1, 2));   /* in time: step 4 where it was */
    printf("ok %s\n", cur);
}

static void t_pulse_kit(void)          /* a kit's pulse: only the trick's sounds repeat, the others play on */
{
    int kicks = 0, hats = 0, k2 = 0, i;
    cur = "pulse_kit";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 100);               /* the kick on step 1, pulsed over steps 2-3 */
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 1;
    for (i = 0; i < 4; i++)
        note(0, i, 3, 80);            /* hats on every step (on step 1 too: they repeat with the kick) */
    note(0, 2, 1, 100);               /* a kick on step 3 too: covered, the pulse's stands for it */
    note(0, 4, 1, 100);               /* and on 5: after the pulse, where it was */
    start();
    run(5 * L16 + 10);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].trk == 0) {
            kicks += ev[i].a == 0;
            hats += ev[i].a == 2;
            k2 += ev[i].a == 0 && near(ev[i].t, L16, 2);
        }
    CHECK(kicks == 4 && hats == 4 && k2 == 1);   /* kicks on 1, 2, 3, 5 (3's own not twice); a hat a step */
    printf("ok %s\n", cur);
}

static void t_hold(void)
{
    cur = "hold";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_HOLD;
    st(0, 0)->cval = 1;               /* sounds three steps */
    note(0, 1, 62, 100);              /* (covered) */
    note(0, 3, 64, 100);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_ON, 0) == 2);
    CHECK(near(nth(E_OFF, 0, 0)->t, 3 * L16 + 1, 2));
    CHECK(on_n(1)->a == 64 && near(on_n(1)->t, 3 * L16 + 1, 2));   /* in time */
    printf("ok %s\n", cur);
}

static void t_multiply(void)
{
    cur = "multiply";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 3;               /* four hits */
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) >= 4);
    CHECK(near(on_n(1)->t, L16 / 4, 2) && near(on_n(2)->t, L16 / 2, 2) && near(on_n(3)->t, 3 * L16 / 4, 2));
    CHECK(on_n(0)->tag != on_n(1)->tag && on_n(4)->a == 62);
    printf("ok %s\n", cur);
}

/* flam: a grace hit on the step, a little over half its velocity, then the step's own 4/32 of a step later */
static void t_flam(void)
{
    cur = "flam";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_FLAM;
    st(0, 0)->cval = 3;               /* 4/32 of a step */
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 3);
    CHECK(near(on_n(0)->t, 0, 2) && on_n(0)->b == 55 && on_n(0)->a == 60);
    CHECK(near(on_n(1)->t, L16 / 8, 2) && on_n(1)->b == 100 && on_n(1)->a == 60);
    CHECK(on_n(2)->a == 62 && near(on_n(2)->t, L16, 2));
    printf("ok %s\n", cur);
}

static void t_velocity(void)
{
    cur = "velocity";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_VELOCITY;
    st(0, 0)->cval = 5;               /* 100 */
    note(0, 1, 60, 50);
    st(0, 1)->comp = SC_VELOCITY;
    st(0, 1)->cval = 0;               /* 4 */
    note(0, 2, 60, 50);
    st(0, 2)->comp = SC_VELOCITY;
    st(0, 2)->cval = 8;               /* 0: silent */
    start();
    run(4 * L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->b == 100 && on_n(1)->b == 4);
    printf("ok %s\n", cur);
}

static void t_ramp(void)
{
    cur = "ramp";
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_UP;
    st(0, 0)->cval = 3;               /* five iterations over an octave: degrees 0 1 2 4 5, then back */
    start();
    run(7 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 62 && on_n(2)->a == 64 && on_n(3)->a == 67 && on_n(4)->a == 69 &&
          on_n(5)->a == 60 && on_n(6)->a == 62);
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_UP;
    st(0, 0)->cval = 0;               /* two iterations: the tonic and the middle of the octave */
    start();
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 65 && on_n(2)->a == 60);
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_DOWN;
    st(0, 0)->cval = 5;               /* two iterations over three octaves: 0 and -10 degrees */
    start();
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 43 && on_n(2)->a == 60);
    printf("ok %s\n", cur);
}

static void t_random(void)
{
    int i, spread = 0;
    cur = "random";
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RANDOM;
    st(0, 0)->cval = 2;               /* one of four positions within the octave */
    start();
    run(60 * L16);
    CHECK(count(E_ON, 0) == 60);
    for (i = 0; i < 60; i++) {
        CHECK(in_major(on_n(i)->a) && on_n(i)->a >= 60 && on_n(i)->a <= 72);
        spread |= on_n(i)->a != 60;
    }
    CHECK(spread);
    printf("ok %s\n", cur);
}

static void t_portamento(void)
{
    cur = "portamento";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PORTAMENTO;
    st(0, 0)->cval = 4;               /* 50 % of a 125 ms step */
    start();
    run(L16);
    CHECK(on_n(0)->c >= 61 && on_n(0)->c <= 63);
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PORTAMENTO;
    st(0, 0)->cval = 8;               /* off */
    start();
    run(L16);
    CHECK(on_n(0)->c == 0);
    printf("ok %s\n", cur);
}

static void t_bend(void)
{
    int i, max = 0, min = 0, last = 1;
    cur = "bend";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_BEND;
    st(0, 0)->cval = 1;               /* up-down */
    start();
    run_blocks(2 * L16);              /* (a bend moves once a stretch: the synth glides it across the chunks) */
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_BEND) {
            if (ev[i].a > max)
                max = ev[i].a;
            last = ev[i].a;
        }
    CHECK(max >= 190 && last == 0 && count(E_BEND, 0) > 20);
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_BEND;
    st(0, 0)->cval = 0;               /* down-up */
    start();
    run(2 * L16);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_BEND && ev[i].a < min)
            min = ev[i].a;
    CHECK(min <= -190);
    printf("ok %s\n", cur);
}

/* a pattern's saved loop: it starts at the loop's first step and wraps at its end, the rest of the pattern kept */
static void t_loop(void)
{
    int i;
    cur = "loop";
    reset();
    tp_len_set(&P.pat[0][0], 64);
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    P.pat[0][0].lstart = 48;                         /* bar 4 */
    P.pat[0][0].lend = 0;
    start();
    run(20 * L16);
    CHECK(on_n(0)->a == 30 + 48 && on_n(1)->a == 30 + 49);
    CHECK(on_n(15)->a == 30 + 63 && on_n(16)->a == 30 + 48);
    P.pat[0][0].lstart = 8;                          /* steps 9 to 12 */
    P.pat[0][0].lend = 12;
    stop();
    nev = 0;
    start();
    run(10 * L16);
    CHECK(on_n(0)->a == 30 + 8 && on_n(3)->a == 30 + 11 && on_n(4)->a == 30 + 8 && on_n(9)->a == 30 + 9);
    /* a bar jump queued while playing: at the next bar line (every 16 steps) it jumps and sets the loop */
    reset();
    tp_len_set(&P.pat[0][0], 64);
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    start();
    run(2 * L16);
    seq_bar_go(&S, 0, 48, 48, 0);
    run(16 * L16);
    CHECK(on_n(14)->a == 30 + 14 && on_n(15)->a == 30 + 15 && on_n(16)->a == 30 + 48);
    CHECK(P.pat[0][0].lstart == 48 && S.crop_dirty);
    /* one bar key: jump to that bar at the bar line and play on through the pattern, the loop cleared */
    reset();
    tp_len_set(&P.pat[0][0], 64);
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    P.pat[0][0].lstart = 16;
    P.pat[0][0].lend = 32;
    start();
    run(2 * L16);
    seq_bar_go(&S, 0, 48, 0, 0);
    run(36 * L16);
    CHECK(on_n(14)->a == 30 + 30 && on_n(15)->a == 30 + 31 && on_n(16)->a == 30 + 48 && on_n(31)->a == 30 + 63);
    CHECK(on_n(32)->a == 30 && on_n(33)->a == 30 + 1);
    CHECK(P.pat[0][0].lstart == 0 && P.pat[0][0].lend == 0);
    /* LOOP BAR (SEQ_GO_ON): bar 3 looped from the bar line after bar 1, three times; let go: the step it would be on,
     * the 65th = step 1 again, and on through the pattern; let go after twice more: in bar 4 */
    for (int reps = 2; reps <= 3; reps++) {
        const int at = 16 + 16 * reps;               /* (steps played when the whole pattern is back) */
        reset();
        tp_len_set(&P.pat[0][0], 64);
        for (i = 0; i < 64; i++)
            note(0, i, 30 + i, 100);
        start();
        run(2 * L16);
        seq_bar_go(&S, 0, 32, 32, 48);
        run((16 * reps + 2) * L16);
        seq_bar_go(&S, 0, SEQ_GO_ON, 0, 0);
        run(40 * L16);
        CHECK(on_n(15)->a == 30 + 15 && on_n(16)->a == 30 + 32 && on_n(31)->a == 30 + 47 && on_n(32)->a == 30 + 32);
        CHECK(on_n(at - 1)->a == 30 + 47 && on_n(at)->a == 30 + at % 64 && on_n(at + 17)->a == 30 + (at + 17) % 64);
        CHECK(P.pat[0][0].lstart == 0 && P.pat[0][0].lend == 0);
    }
    printf("ok %s\n", cur);
}

static void t_jump(void)
{
    int i;
    cur = "jump";
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 0;               /* to step 1 */
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 60 && on_n(3)->a == 61);
    st(0, 1)->cval = 3;               /* to step 13 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 72 && on_n(3)->a == 73);
    st(0, 1)->cval = 5;               /* one back */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 60 && on_n(3)->a == 61);
    st(0, 1)->cval = 7;               /* stay */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(1)->a == 61 && on_n(2)->a == 61 && on_n(3)->a == 61);
    st(0, 1)->cval = 4;               /* one forward: skips step 3 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 63 && on_n(3)->a == 64);
    /* a four-bar pattern: the beats past step 16 (values 10..21: to 17 .. 61) */
    reset();
    tp_len_set(&P.pat[0][0], 64);
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 10;              /* to step 17 */
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 16 && on_n(3)->a == 30 + 17);
    st(0, 1)->cval = 21;              /* to step 61 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 60 && on_n(3)->a == 30 + 61);
    st(0, 1)->cval = 13;              /* to step 29 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 28);
    printf("ok %s\n", cur);
}

/* a pattern's play direction (#76; pattern.h DIR_*, seq.c dir_after): reverse from the last step down; ping-pong up and
 * back, each end once; turned on halfway, where it would be by then (the track's count of steps) */
static void t_direction(void)
{
    static const int REV[8] = {65, 64, 62, 60, 65, 64, 62, 60}, PING[8] = {60, 62, 64, 65, 64, 62, 60, 62};
    static const int NOTE[4] = {60, 62, 64, 65};
    int i, ok;
    cur = "direction";
    reset();
    tp_len_set(&P.pat[0][0], 4);
    for (i = 0; i < 4; i++)
        note(0, i, NOTE[i], 100);
    P.pat[0][0].scale = (uint8_t)(TS_1 | DIR_REV << 4);
    start();
    run(8 * L16);
    for (i = 0, ok = 1; i < 8; i++)
        ok &= on_n(i)->a == REV[i];
    CHECK(ok);
    stop();
    nev = 0;
    P.pat[0][0].scale = (uint8_t)(TS_1 | DIR_PING << 4);
    start();
    run(8 * L16);
    for (i = 0, ok = 1; i < 8; i++)
        ok &= on_n(i)->a == PING[i];
    CHECK(ok);
    stop();
    nev = 0;
    P.pat[0][0].scale = TS_1;                 /* forward two steps, then reverse: D (reverse's third), C, F */
    start();
    run(2 * L16 - L16 / 2);                   /* (halfway through the second step: the sequencer fires a step a little
                                               * ahead of its time) */
    P.pat[0][0].scale = (uint8_t)(TS_1 | DIR_REV << 4);
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 62 && on_n(2)->a == 62 && on_n(3)->a == 60 && on_n(4)->a == 65);
    stop();
    printf("ok %s\n", cur);
}
/* a step's chance and its pass tricks decide whether the step happens, its jump included; a jump back (or stay)
 * starts a new pass, so the pass tricks keep counting inside a jump loop */
static void t_jump_chance(void)
{
    int i, visits = 0, jumps = 0, prev = -1;
    static const int want_ab[] = {60, 61, 60, 62, 63, 60, 61, 60, 62, 63};
    static const int want_sk[] = {60, 60, 61, 62, 63, 60, 60, 61, 62, 63};
    cur = "jump chance";
    reset();
    tp_len_set(&P.pat[0][0], 4);              /* empty steps (a jump works on one): the log keeps only the steps */
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 5;               /* one back */
    st(0, 1)->cond = 25;
    S.t[0].rng = 0x12345678u;         /* a fixed seed */
    start();
    run(1600 * L16);
    CHECK(nev < NEV);
    for (i = 0; i < nev; i++) {
        if (ev[i].kind != E_STEP || ev[i].trk != 0)
            continue;
        if (prev == 1) {
            visits++;
            jumps += ev[i].a == 0;
        }
        prev = ev[i].a;
    }
    CHECK(visits > 300 && jumps * 100 > visits * 18 && jumps * 100 < visits * 32);
    /* a condition inside the loop: step 2 plays (and jumps back) on the first of every two passes */
    stop();
    reset();
    tp_len_set(&P.pat[0][0], 4);
    for (i = 0; i < 4; i++)
        note(0, i, 60 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 5;
    st(0, 1)->cond = COND_AB + 0;     /* 1:2 */
    start();
    run(16 * L16);   /* a step that does not happen still takes its time */
    CHECK(count(E_ON, 0) >= 10);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == want_ab[i]);
    /* skip trigger inside a stay loop: step 1 stays twice in every three passes, then the pattern goes on */
    stop();
    reset();
    tp_len_set(&P.pat[0][0], 4);
    for (i = 0; i < 4; i++)
        note(0, i, 60 + i, 100);
    st(0, 0)->comp = SC_JUMP;
    st(0, 0)->cval = 7;               /* stay */
    st(0, 0)->comp2 = SC_SKIP;
    st(0, 0)->cval2 = SK_VAL(2, 1);   /* a cycle of three, skipping its last pass */
    start();
    run(16 * L16);   /* a step that does not happen still takes its time */
    CHECK(count(E_ON, 0) >= 10);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == want_sk[i]);
    printf("ok %s\n", cur);
}

static void t_skip(void)
{
    int k;
    cur = "skip";
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP;
    st(0, 0)->cval = SK_VAL(1, 0);    /* a cycle of two, playing on its last pass: every second pass */
    start();
    run(6 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, L16, 1) && near(on_n(1)->t, 3 * L16 + 1, 2));
    st(0, 0)->cval = SK_VAL(2, 0);    /* every third */
    stop();
    nev = 0;
    start();
    run(9 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, 2 * L16 + 1, 2));
    st(0, 0)->cval = SK_VAL(3, 1);    /* a cycle of four, skipping its last pass */
    stop();
    nev = 0;
    start();
    run(8 * L16 - L16 / 2);           /* (mid-step: a step due at the window's end may fire a few samples early) */
    CHECK(count(E_ON, 0) == 6 && on_n(0)->t == 0 && near(on_n(3)->t, 4 * L16 + 2, 2));
    st(0, 0)->cval = SK_VAL(3, 2);    /* only the first of four */
    stop();
    nev = 0;
    start();
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->t == 0 && near(on_n(1)->t, 4 * L16 + 2, 2));
    st(0, 0)->cval = SK_VAL(9, 0);    /* a random cycle length: some passes play */
    stop();
    nev = 0;
    start();
    run(60 * L16);
    CHECK(count(E_ON, 0) > 5 && count(E_ON, 0) < 55);
    /* skip the parameter lock: the lock is applied on the cycle's last pass only; the note plays every pass */
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP_LOCK;
    st(0, 0)->cval = SK_VAL(1, 0);
    k = lane_alloc(P.lane, 0, 0, TP_CUT, 0);
    P.lane[k].val[0] = 40;
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && count(E_LOCK, 0) == 1 && near(nth(E_LOCK, 0, 0)->t, L16, 1));
    /* skip the step component: the velocity component in comp2 runs on the cycle's last pass only */
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP_COMP;
    st(0, 0)->cval = SK_VAL(1, 0);
    st(0, 0)->comp2 = SC_VELOCITY;
    st(0, 0)->cval2 = 0;              /* 4 */
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->b == 100 && on_n(1)->b == 4 && on_n(2)->b == 100 && on_n(3)->b == 4);
    /* the skip in comp2 gates the component in comp the same way */
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 1;               /* two hits */
    st(0, 0)->comp2 = SC_SKIP_COMP;
    st(0, 0)->cval2 = SK_VAL(1, 0);
    stop();
    nev = 0;
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 6);
    printf("ok %s\n", cur);
}

/* two components on one step, and the tonality component's ten options */
static void t_components(void)
{
    int i, lo = 0, hi = 0;
    cur = "components";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 1;               /* two hits */
    st(0, 0)->comp2 = SC_VELOCITY;
    st(0, 0)->cval2 = 7;              /* 127 */
    start();
    run(L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->b == 127 && on_n(1)->b == 127 && near(on_n(1)->t, L16 / 2, 2));
    CHECK(SC_DEFAULT[SC_PULSE] == 3 && SC_DEFAULT[SC_PORTAMENTO] == 3 && SK_N(SC_DEFAULT[SC_SKIP]) == 1 &&
          SK_MODE(SC_DEFAULT[SC_SKIP]) == 0);
    /* tonality: the fixed intervals in C major */
    reset();
    for (i = 0; i < 7; i++) {
        note(0, i, 60, 100);
        st(0, i)->comp = SC_TONALITY;
        st(0, i)->cval = (uint8_t)i;
    }
    start();
    run(7 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60);                       /* ignore / transpose only: no brain shift */
    CHECK(on_n(2)->a == 72 && on_n(3)->a == 67 && on_n(4)->a == 64);   /* octave, fifth, third (major) */
    CHECK(on_n(5)->a == 61 && on_n(6)->a == 59);                       /* chromatic up, down */
    /* the third by the scale: minor from D, a minor key's third from its tonic */
    reset();
    note(0, 0, 62, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 4;
    start();
    run(L16);
    CHECK(on_n(0)->a == 65);
    reset();
    S.brain_key = 9;
    S.brain_scale = BS_MINOR;
    par[AUX_BRAIN][TP_E2] = 9;
    par[AUX_BRAIN][TP_E3] = BS_MINOR;
    note(0, 0, 57, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 4;
    start();
    run(L16);
    CHECK(on_n(0)->a == 60);
    /* quantize: 100 % snaps C# to C (ties go down), 33 % some of the time */
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 61, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 9;
    start();
    run(10 * L16);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == 60);
    st(0, 0)->cval = 7;
    stop();
    nev = 0;
    start();
    run(100 * L16);
    for (i = 0; i < 100; i++) {
        lo += on_n(i)->a == 60;
        hi += on_n(i)->a == 61;
    }
    CHECK(lo > 10 && lo < 60 && lo + hi == 100);
    /* with the brain: ignore sits the step out, transpose only moves it chromatically */
    reset();
    par[0][TP_BRAIN] = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 0;
    note(0, 1, 62, 100);
    st(0, 1)->comp = SC_TONALITY;
    st(0, 1)->cval = 1;
    note(0, 2, 62, 100);
    start();
    seq_brain_key(&S, 64, 1);         /* +2 degrees */
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 66 && on_n(2)->a == 65);
    printf("ok %s\n", cur);
}

static void t_cond(void)
{
    cur = "cond";
    reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 60, 100);
    st(0, 0)->cond = 0;
    start();
    run(100 * L16);
    CHECK(count(E_ON, 0) == 100);
    st(0, 0)->cond = 1;
    stop();
    nev = 0;
    start();
    run(200 * L16);
    CHECK(count(E_ON, 0) <= 12);
    st(0, 0)->cond = 99;
    stop();
    nev = 0;
    start();
    run(200 * L16);
    CHECK(count(E_ON, 0) >= 188);
    st(0, 0)->cond = 50;
    stop();
    nev = 0;
    start();
    run(400 * L16);
    CHECK(count(E_ON, 0) > 150 && count(E_ON, 0) < 250);
    st(0, 0)->cond = COND_AB + 0;     /* 1:2 */
    stop();
    nev = 0;
    start();
    run(6 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 3 && on_n(1)->t > 2 * L16 - 2);
    st(0, 0)->cond = COND_AB + 1;     /* 2:2 */
    stop();
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, L16, 1));
    printf("ok %s\n", cur);
}

static void t_locks(void)
{
    int k, i, prev, seen = 0;
    cur = "locks";
    reset();
    note(0, 0, 60, 100);
    note(0, 2, 62, 100);
    k = lane_alloc(P.lane, 0, 0, TP_CUT, 0);
    CHECK(k >= 0 && lane_find(P.lane, 0, 0, TP_CUT, 0) == k && lane_count(P.lane) == 1);
    P.lane[k].val[0] = 10;
    P.lane[k].val[2] = 50;
    CHECK(step_has_lock(P.lane, 0, 0, 2) && !step_has_lock(P.lane, 0, 0, 1));
    start();
    run(4 * L16);
    CHECK(count(E_LOCK, 0) == 2);
    CHECK(nth(E_LOCK, 0, 0)->t == 0 && nth(E_LOCK, 0, 0)->a == TP_CUT && nth(E_LOCK, 0, 0)->b == 10);
    CHECK(nth(E_LOCK, 0, 0) < on_n(0));                                 /* the lock before the note */
    CHECK(near(nth(E_LOCK, 0, 1)->t, 2 * L16 + 1, 1) && nth(E_LOCK, 0, 1)->b == 50);
    /* the pattern wraps: 50 holds to the end (nothing restores the knob), then step 1's 10 again */
    run(14 * L16);
    CHECK(count(E_LOCK, 0) == 3 && nth(E_LOCK, 0, 2)->b == 10 && near(nth(E_LOCK, 0, 2)->t, 16 * L16 + 8, 1));
    stop();
    CHECK(nth(E_LOCK, 0, 3) && nth(E_LOCK, 0, 3)->b == LOCK_NONE);     /* stop: the knob again */
    /* a step that plays without a lock gets the knob back; the empty steps before it kept the lock */
    note(0, 5, 64, 100);
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_LOCK, 0) == 3 && nth(E_LOCK, 0, 1)->b == 50 && nth(E_LOCK, 0, 2)->b == LOCK_NONE &&
          near(nth(E_LOCK, 0, 2)->t, 5 * L16 + 1, 1));
    stop();
    memset(pat_stw(&P, &P.pat[0][0], 5), 0, sizeof *pat_stw(&P, &P.pat[0][0], 5));
    /* shape: the value walks from 10 to 50 across the two steps (once a block, at its start: as the engine calls) */
    P.pat[0][0].shape = 100;
    nev = 0;
    start();
    mrun(2 * L16);
    prev = 10;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_LOCK) {
            CHECK(ev[i].b >= prev && ev[i].b <= 50);
            prev = ev[i].b;
            seen++;
        }
    CHECK(seen > 10 && prev == 50);
    printf("ok %s\n", cur);
}

static void t_scene(void)
{
    cur = "scene";
    reset();
    note(0, 0, 60, 100);
    pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72;
    pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    start();
    run(L16);
    seq_cue_scene(&S, 1, 0);
    run(20 * L16);
    CHECK(count(E_SCENE, -1) == 1 && nth(E_SCENE, -1, 0)->a == 1 && near(nth(E_SCENE, -1, 0)->t, 16 * L16 + 8, 1));
    CHECK(on_n(1)->a == 72 && near(on_n(1)->t, 16 * L16 + 8, 1) && S.scene == 1 && S.ppat[0] == 1);
    /* at once */
    seq_set_scene(&S, 0);
    run(L16);
    CHECK(S.scene == 0 && S.ppat[0] == 0);
    printf("ok %s\n", cur);
}

static void t_song(void)
{
    cur = "song";
    reset();
    note(0, 0, 60, 100);
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72;
    pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    S.song_on = 1;
    start();
    run(49 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60 && on_n(2)->a == 72 && on_n(3)->a == 60);
    CHECK(near(on_n(2)->t, 32 * L16 + 16, 1));
    printf("ok %s\n", cur);
}

/* a Song Position Pointer inside a bar: the scene changes at the song's bar line, not a whole bar after the start; with
 * no song, the metronome's downbeat and a scene cued to the bar come on the bar line too */
static void t_song_position(void)
{
    cur = "song-position";
    for (int six = 0; six < 32; six += 5) {
        reset();
        P.scene[1].used = 1;
        P.scene[1].pat[0] = 1;
        pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72;
        pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
        P.song.len = 2;
        P.song.loop = 1;
        P.song.slot[0].scene = 0;
        P.song.slot[0].rep = 2;
        P.song.slot[1].scene = 1;
        P.song.slot[1].rep = 1;
        S.song_on = 1;
        seq_song_position(&S, six);
        seq_continue(&S);
        run(40 * L16);
        CHECK(count(E_ON, 0) >= 1 && on_n(0)->a == 72 && near(on_n(0)->t, (uint32_t)(32 - six) * L16, 32));
    }
    for (int cue = 0; cue < 2; cue++) {
        reset();
        P.scene[1].used = 1;
        P.scene[1].pat[0] = 1;
        pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72;
        pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
        S.metronome = SEQ_METRO_ON;
        seq_song_position(&S, 20);    /* bar 2's fifth sixteenth */
        seq_continue(&S);
        run(2 * L16);
        if (cue)
            seq_cue_scene(&S, 1, 0);
        run(20 * L16);
        CHECK(count(E_METRO, -1) >= 4 && nth(E_METRO, -1, 0)->a == 0 && nth(E_METRO, -1, 3)->a == 1);
        CHECK(near(nth(E_METRO, -1, 3)->t, 12 * L16, 32));
        CHECK(!cue || (count(E_ON, 0) >= 1 && on_n(0)->a == 72 && near(on_n(0)->t, 12 * L16, 32)));
    }
    printf("ok %s\n", cur);
}

/* a song slot counts bars of 16 sixteenths, whatever track 1's length: a 64-step pattern on track 1 plays two
 * bars of it under repeats 2, then the next slot (its pattern from the top); a track whose pattern stays goes on */
static void t_song_bars(void)
{
    cur = "song-bars";
    reset();
    tp_len_set(&P.pat[0][0], 64);
    note(0, 0, 60, 100);
    note(0, 32, 61, 100);             /* bar 3 of track 1's pattern: never reached */
    tp_len_set(&P.pat[1][0], 64);
    note(1, 0, 40, 100);
    note(1, 16, 41, 100);
    note(1, 32, 42, 100);
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72;
    pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    S.song_on = 1;
    start();
    run(49 * L16);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 60 && on_n(1)->a == 72 && on_n(2)->a == 60);
    CHECK(near(on_n(1)->t, 32 * L16 + 16, 1) && near(on_n(2)->t, 48 * L16 + 24, 1));
    CHECK(count(E_ON, 1) == 3 && nth(E_ON, 1, 2)->a == 42 && near(nth(E_ON, 1, 2)->t, 32 * L16 + 16, 1));
    /* (track 2, the same pattern in both scenes, runs on through the slots: its bar 3 in slot 2) */
    printf("ok %s\n", cur);
}

/* a song with its loop off ends at its last bar line: the next bar's downbeat doesn't sound, and the clock out
 * stops there (a bar's 96 ticks, no 97th at the line, then the stop) */
static void t_song_end(void)
{
    int i, clocks = 0;
    cur = "song-end";
    reset();
    S.clock = SEQ_CLK_SEND;
    note(0, 0, 60, 100);
    note(0, 8, 62, 100);
    P.song.len = 1;
    P.song.loop = 0;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 1;
    S.song_on = 1;
    start();
    run_blocks(3 * 16 * L16);         /* (as engine_render: the clock goes at a stretch's end) */
    CHECK(!S.playing && count(E_ON, 0) == 2 && on_n(0)->a == 60 && on_n(1)->a == 62);
    for (i = 0; i < nev; i++)
        clocks += ev[i].kind == E_MIDI && ev[i].a == 0xF8;
    CHECK(clocks == 96 && midi_n(0xFC) == 1);
    /* (the stop after the start and the 96, at the bar line) */
    CHECK(nth(E_MIDI, -1, 97)->a == 0xFC && near(nth(E_MIDI, -1, 97)->t, 16 * L16 + 8, 1));
    printf("ok %s\n", cur);
}

static void t_brain(void)
{
    cur = "brain";
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 1, 0) == 64 && brain_shift(62, 0, BS_MAJOR, 2, 1, 0) == 65 &&
          brain_shift(64, 0, BS_MAJOR, 2, 1, 0) == 67);
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 2, 0) == 64 && brain_shift(62, 0, BS_MAJOR, 2, 2, 0) == 66);
    CHECK(brain_shift(60, 0, BS_MAJOR, -1, 1, 0) == 59 && brain_shift(60, 0, BS_MAJOR, 7, 1, 0) == 72);
    CHECK(brain_shift(61, 0, BS_MAJOR, 1, 1, 0) == 63);          /* C# keeps its sharp: D# */
    CHECK(brain_shift(61, 0, BS_MAJOR, 1, 1, 1) == 62);          /* with SNAP it goes to C first: D */
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 0, 0) == 60);
    /* degree 0: the notes as played (C# stays C#), unless the conductor's SNAP is on: then diatonic puts them in the
     * scale (issue #49); transpose and no leave them either way */
    CHECK(brain_shift(61, 0, BS_MAJOR, 0, 1, 0) == 61 && brain_shift(65, 9, BS_LYDIAN, 0, 1, 0) == 65);
    CHECK(brain_shift(61, 0, BS_MAJOR, 0, 1, 1) == 60 && brain_shift(66, 9, BS_LYDIAN, 0, 1, 1) == 66 &&
          brain_shift(65, 9, BS_LYDIAN, 0, 1, 1) == 64);
    CHECK(brain_shift(61, 0, BS_MAJOR, 0, 2, 1) == 61 && brain_shift(61, 0, BS_MAJOR, 0, 0, 1) == 61);
    CHECK(scale_step(60, 0, BS_CHROMATIC, 3) == 63 && scale_step(60, 9, BS_MINOR, 1) == 62);
    /* in the sequence: a diatonic follower's C# step at degree 0 plays C#; with the conductor's SNAP on, C. A live key
     * the same, and it records as pressed */
    for (int sn = 0; sn < 2; sn++) {
        reset();
        note(0, 0, 61, 100);
        par[0][TP_BRAIN] = 1;
        par[AUX_BRAIN][TP_BSNAP] = (uint8_t)sn;
        start();
        run(L16);
        CHECK(on_n(0)->a == (sn ? 60 : 61));
        stop();
    }
    par[AUX_BRAIN][TP_BSNAP] = 0;
    /* the brain in the sequence: the BRAIN track's key sets the degree, routed tracks follow */
    reset();
    note(0, 0, 60, 100);
    note(1, 0, 60, 100);
    par[0][TP_BRAIN] = 1;
    start();
    seq_brain_key(&S, 64, 1);         /* E over C major: +2 degrees */
    run(17 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64);
    CHECK(nth(E_ON, 1, 1)->a == 60);  /* not routed */
    /* a brain step: a chord whose lowest note is A3 (57), two degrees under C: the C goes to A */
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 60;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[1] = 57;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[2] = 64;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->vel = 100;
    stop();
    nev = 0;
    start();
    run(L16);
    CHECK(on_n(0)->a == 57);
    /* a chord on the brain's keys: the lowest key held is the root */
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[1] = pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[2] = 0;
    stop();
    nev = 0;
    seq_brain_key(&S, 64, 0);         /* the E from above goes */
    seq_brain_key(&S, 71, 1);         /* B, then G under it: a G chord, +4 degrees */
    seq_brain_key(&S, 67, 1);
    start();
    run(L16);
    CHECK(on_n(0)->a == 67);
    seq_brain_key(&S, 71, 0);
    seq_brain_key(&S, 67, 0);
    run(10);
    /* the link track plays the brain's keys as pressed, in parallel */
    par[AUX_BRAIN][TP_E4] = 2;        /* track 2 */
    par[1][TP_BRAIN] = 0;
    nev = 0;
    seq_brain_key(&S, 62, 1);
    run(10);
    CHECK(count(E_ON, 1) == 1 && nth(E_ON, 1, 0)->a == 62 && S.brain_link == 2);
    seq_brain_key(&S, 62, 0);
    run(10);
    CHECK(count(E_OFF, 1) == 1);
    par[AUX_BRAIN][TP_E4] = 0;
    stop();
    nev = 0;
    start();
    /* a scene carries the brain's state */
    P.scene[1].used = 1;
    P.scene[1].brain_deg = (uint8_t)(int8_t)4;
    P.scene[1].brain_key = 0;
    P.scene[1].brain_scale = BS_MAJOR;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 0;
    seq_set_scene(&S, 1);
    run(17 * L16);
    CHECK(on_n(1)->a == 67);
    printf("ok %s\n", cur);
}

static void t_follow(void)             /* the conductor's FOLLOW track: its lowest note sets the chord */
{
    cur = "follow";
    reset();
    par[AUX_BRAIN][TP_E1] = 3;        /* T3's notes */
    st(2, 0)->note[0] = 67;           /* G under B, D: G is +4 degrees, the nearer way -3 */
    st(2, 0)->note[1] = 71;
    st(2, 0)->note[2] = 74;
    st(2, 0)->vel = 100;
    note(2, 4, 41, 100);              /* F2, a bass note: +3 whatever its octave */
    note(0, 0, 60, 100);              /* T1 follows: the same step hears the chord (T3 fires first) */
    note(0, 4, 60, 100);
    note(1, 0, 60, 100);              /* T2 does not */
    par[0][TP_BRAIN] = 1;
    par[2][TP_BRAIN] = 1;             /* (routed, but the chords' track follows nothing) */
    start();
    run(5 * L16 + 10);
    CHECK(on_n(0)->a == 55 && on_n(1)->a == 65);   /* C down to G (-3), then up to F (+3) */
    CHECK(nth(E_ON, 1, 0)->a == 60);
    CHECK(nth(E_ON, 2, 0)->a == 67 && nth(E_ON, 2, 3)->a == 41);   /* T3 plays as written */
    /* the conductor's own steps give way to the FOLLOW track */
    stop();
    nev = 0;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 62;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->vel = 100;
    st(2, 0)->note[0] = 60;           /* C: degree 0 */
    st(2, 0)->note[1] = st(2, 0)->note[2] = 0;
    start();
    run(L16);
    CHECK(on_n(0)->a == 60);
    /* its keys too: the lowest held */
    stop();
    nev = 0;
    memset(st(2, 0), 0, sizeof(step_t));
    memset(st(2, 4), 0, sizeof(step_t));
    seq_key(&S, 2, 69, 1, 100);       /* A: -2 */
    run(10);
    start();
    run(L16);
    CHECK(on_n(0)->a == 57);
    seq_key(&S, 2, 69, 0, 0);
    par[AUX_BRAIN][TP_E1] = 0;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 0;
    printf("ok %s\n", cur);
}

static void t_harmony(void)            /* harmony: the conductor's chord sets the followers' pitches */
{
    cur = "harmony";
    /* the conductor's step holds a C major triad; "harmony" takes each note to the nearest tone */
    reset();
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 60;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[1] = 64;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[2] = 67;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);              /* C#: up to C */
    note(0, 1, 62, 100);              /* D: a tie between C and E, down */
    note(0, 2, 66, 100);              /* F#: up to G */
    note(0, 3, 72, 100);              /* C5: already a tone, its register kept */
    start();
    run(4 * L16 + 40);
    CHECK(on_n(0) && on_n(0)->a == 60);
    CHECK(on_n(1) && on_n(1)->a == 60);
    CHECK(on_n(2) && on_n(2)->a == 67);
    CHECK(on_n(3) && on_n(3)->a == 72);
    stop();
    /* "chord deg": the note's place in the scale picks a chord tone (C E G, cycled) */
    reset();
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 60;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[1] = 64;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[2] = 67;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->vel = 100;
    par[0][TP_BRAIN] = BM_DEGREE;
    note(0, 0, 60, 100);              /* C: the root */
    note(0, 1, 62, 100);              /* D: the third */
    note(0, 2, 64, 100);              /* E: the fifth */
    note(0, 3, 65, 100);              /* F: back to the root */
    note(0, 4, 67, 100);              /* G: the third */
    note(0, 5, 69, 100);              /* A: the fifth */
    note(0, 6, 71, 100);              /* B: the root, an octave up */
    start();
    run(7 * L16 + 40);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(on_n(4)->a == 64 && on_n(5)->a == 67 && on_n(6)->a == 72);
    stop();
    /* a lone conductor note is its diatonic triad (G: G B D) */
    reset();
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 67;
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 62, 100);              /* D: the triad's fifth an octave down */
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 62);
    stop();
    /* the FOLLOW track's step: all of its notes are the chord */
    reset();
    par[AUX_BRAIN][TP_E1] = 3;        /* T3 */
    st(2, 0)->note[0] = 60;           /* C E G, not just the C */
    st(2, 0)->note[1] = 64;
    st(2, 0)->note[2] = 67;
    st(2, 0)->vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);              /* C#: to C, not to the scale's D */
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 60);
    stop();
    /* the FOLLOW track's held keys are the chord too */
    reset();
    par[AUX_BRAIN][TP_E1] = 3;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);
    seq_key(&S, 2, 60, 1, 100);
    seq_key(&S, 2, 64, 1, 100);
    seq_key(&S, 2, 67, 1, 100);
    run(10);
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 60);
    seq_key(&S, 2, 60, 0, 0);
    seq_key(&S, 2, 64, 0, 0);
    seq_key(&S, 2, 67, 0, 0);
    stop();
    /* no chord at all: mode 3 falls back to diatonic (a degree of 0 leaves the note) */
    reset();
    par[0][TP_BRAIN] = BM_HARMONY;
    start();
    S.brain_chord = 0;                /* (an empty chord: as before harmony) */
    seq_key(&S, 0, 62, 1, 100);       /* D: C E G would take it down to C */
    seq_keys_live(&S, 0, &sink);
    CHECK(on_n(0) && on_n(0)->a == 62);
    seq_key(&S, 0, 62, 0, 0);
    seq_keys_live(&S, 0, &sink);
    stop();
    printf("ok %s\n", cur);
}

static void t_arp(void)
{
    cur = "arp";
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_AP1] = 32;                             /* (gate 25 %) */
    par[0][TP_P1] = 7;                /* 1/16 */
    par[0][TP_P2] = 0;                /* up */
    par[0][TP_P3] = 1;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(near(on_n(1)->t, L16 + 1, 2) && near(on_n(2)->t, 2 * L16 + 1, 2));
    CHECK(nth(E_OFF, 0, 0) && near(nth(E_OFF, 0, 0)->t, L16 * 32 / 127 + 1, 2));   /* gate 32: a quarter period */
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    seq_key(&S, 0, 67, 0, 0);
    run(2 * L16);
    CHECK(count(E_ON, 0) == 4 && count(E_OFF, 0) == 4);
    /* down, two octaves, 1/8 */
    nev = 0;
    par[0][TP_P1] = 4;
    par[0][TP_P2] = 1;
    par[0][TP_P3] = 2;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 76 && on_n(1)->a == 72 && on_n(2)->a == 64 && on_n(3)->a == 60);
    CHECK(near(on_n(1)->t - on_n(0)->t, 2 * L16 + 1, 2));
    /* hold: the keys may go */
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(4 * L16);
    CHECK(count(E_ON, 0) == 6);
    /* up-down 1: the ends once */
    nev = 0;
    par[0][TP_P4] = 0;
    par[0][TP_P2] = 2;
    par[0][TP_P3] = 1;
    par[0][TP_P1] = 7;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(6 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 64 && on_n(4)->a == 60 &&
          on_n(5)->a == 64);
    /* up-down 2: the ends repeated */
    nev = 0;
    par[0][TP_P2] = 3;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(8 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 67 && on_n(4)->a == 64 &&
          on_n(5)->a == 60 && on_n(6)->a == 60 && on_n(7)->a == 64);
    /* 1/64: four notes a sixteenth, the key's velocity */
    nev = 0;
    par[0][TP_P1] = 11;
    par[0][TP_P2] = 0;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 77);
    run(L16 + 10);
    CHECK(count(E_ON, 0) == 5 && near(on_n(1)->t - on_n(0)->t, L16 / 4, 2) && on_n(0)->b == 77);
    /* 1/4T: three notes a quarter */
    nev = 0;
    par[0][TP_P1] = 3;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(8 * L16 + 10);
    CHECK(count(E_ON, 0) == 4 && near(on_n(1)->t - on_n(0)->t, 8 * L16 / 3, 3));
    /* 1/8D: a note every three sixteenths */
    nev = 0;
    par[0][TP_P1] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(9 * L16 + 10);
    CHECK(count(E_ON, 0) == 4 && near(on_n(1)->t - on_n(0)->t, 3 * L16, 2) && near(on_n(3)->t - on_n(0)->t, 9 * L16, 6));   /* (L16 rounded down) */
    /* 1/4D, the slowest: a note every six sixteenths */
    nev = 0;
    par[0][TP_P1] = 0;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(18 * L16 + 10);
    CHECK(count(E_ON, 0) == 4 && near(on_n(1)->t - on_n(0)->t, 6 * L16, 4) && near(on_n(3)->t - on_n(0)->t, 18 * L16, 12));   /* (L16 rounded down) */
    /* the styles over an up arp of 60 64 67 71: A 1 2 1 3 1 4, B 1 3 2 4 3 1, C 1 1 2 2, D 1 3 2 4, E 2 1 4 3 */
    nev = 0;
    par[0][TP_P1] = 7;
    par[0][TP_AP2] = 1;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(6 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 60 && on_n(3)->a == 67 && on_n(4)->a == 60 &&
          on_n(5)->a == 71);
    nev = 0;
    par[0][TP_AP2] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(6 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 71 && on_n(4)->a == 67 &&
          on_n(5)->a == 60);
    nev = 0;
    par[0][TP_AP2] = 3;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60 && on_n(2)->a == 64 && on_n(3)->a == 64);
    nev = 0;
    par[0][TP_AP2] = 4;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 71);
    nev = 0;
    par[0][TP_AP2] = 5;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 64 && on_n(1)->a == 60 && on_n(2)->a == 71 && on_n(3)->a == 67);
    /* F (hi pedal): the top note between the others, 71 60 71 64 71 67 (#104) */
    nev = 0;
    par[0][TP_AP2] = 6;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(6 * L16 + 10);
    CHECK(on_n(0)->a == 71 && on_n(1)->a == 60 && on_n(2)->a == 71 && on_n(3)->a == 64 && on_n(4)->a == 71 &&
          on_n(5)->a == 67);
    /* converge 60 71 64 67, diverge 67 64 71 60 (#104) */
    par[0][TP_AP2] = 0;
    for (int pt = 6; pt <= 7; pt++) {
        static const uint8_t WANT[2][4] = {{60, 71, 64, 67}, {67, 64, 71, 60}};
        nev = 0;
        par[0][TP_P2] = (uint8_t)pt;
        seq_key_all_off(&S, 0);
        seq_key(&S, 0, 64, 1, 100);
        seq_key(&S, 0, 71, 1, 100);
        seq_key(&S, 0, 60, 1, 100);
        seq_key(&S, 0, 67, 1, 100);
        run(4 * L16 + 10);
        CHECK(on_n(0)->a == WANT[pt - 6][0] && on_n(1)->a == WANT[pt - 6][1] && on_n(2)->a == WANT[pt - 6][2] &&
              on_n(3)->a == WANT[pt - 6][3]);
    }
    par[0][TP_P2] = 0;
    /* page 2: gate 114 = 90 % of the period, glide high = 120 ms, stereo wide = +-60 alternating */
    nev = 0;
    par[0][TP_AP2] = 0;
    par[0][TP_AP1] = 114;
    par[0][TP_AP3] = 2;
    par[0][TP_AP4] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(2 * L16 + 10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->c == 120 && off_of(on_n(0)) && near(off_of(on_n(0))->t - on_n(0)->t, L16 * 114 / 127, 3));
    CHECK(count(E_PAN, 0) >= 2 && nth(E_PAN, 0, 0)->a == 60 && nth(E_PAN, 0, 1)->a == -60);
    par[0][TP_AP1] = 32;                             /* (25 %) */
    nev = 0;
    run(2 * L16);
    CHECK(off_of(on_n(0)) && near(off_of(on_n(0))->t - on_n(0)->t, L16 * 32 / 127, 3));
    par[0][TP_AP1] = 0;                              /* (below the shortest: 1/127, never no note) */
    nev = 0;
    run(2 * L16);
    CHECK(off_of(on_n(0)) && near(off_of(on_n(0))->t - on_n(0)->t, L16 * ARP_GATE_LO / 127, 3) &&
          off_of(on_n(0))->t - on_n(0)->t < L16 / 50);   /* (shorter than 2 %) */
    par[0][TP_AP1] = 32;
    par[0][TP_AP3] = par[0][TP_AP4] = 0;
    /* KEYS chords (#50): one key gives the arp the strum's chord on it, in the key (C major: D is D minor); two keys
     * their chords' notes, each once; off again, the key's one note */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_AP1] = 32;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    S.player[0].arp_chords = 1;
    seq_key(&S, 0, 62, 1, 100);
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69 && on_n(3)->a == 62);
    seq_key(&S, 0, 62, 0, 0);
    run(2 * L16);
    nev = 0;
    seq_key(&S, 0, 60, 1, 100);       /* C E G and E G B: C E G B */
    seq_key(&S, 0, 64, 1, 100);
    run(5 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 5 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 71 &&
          on_n(4)->a == 60);
    seq_key_all_off(&S, 0);
    run(2 * L16);
    nev = 0;
    S.player[0].arp_chords = 0;
    seq_key(&S, 0, 62, 1, 100);
    run(2 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == 62 && on_n(1)->a == 62);
    seq_key(&S, 0, 62, 0, 0);
    /* HITS over STEPS: 3 over 8 plays x..x..x. and the order waits at a rest: C E G, then C on step 9; a new key starts
     * the rhythm again; as many hits as steps, or none, is every step */
    for (int c = 0; c < 4; c++) {
        static const uint8_t AT[6] = {0, 3, 6, 8, 11, 14}, NT[3] = {60, 64, 67};
        const int all = c == 1 || c == 2;
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_AP1] = 127;             /* (the longest gate: a rest is still silent) */
        par[0][TP_P1] = 7;
        par[0][TP_P3] = 1;
        par[0][TP_RUP] = c == 1 ? 0 : c == 2 ? 8 : 3;
        S.player[0].arp_steps = 8;
        if (c == 3)                       /* (playing: on the grid too) */
            start();
        nev = 0;
        for (int i = 0; i < 3; i++)
            seq_key(&S, 0, NT[i], 1, 100);
        run(16 * L16 - L16 / 2);
        CHECK(count(E_ON, 0) == (all ? 16 : 6));
        for (int i = 0; i < (all ? 16 : 6) && i < count(E_ON, 0); i++)
            CHECK(on_n(i)->a == NT[i % 3] && near(on_n(i)->t - on_n(0)->t, (all ? i : AT[i]) * L16, 8));
        CHECK(count(E_OFF, 0) >= count(E_ON, 0) - (all ? 1 : 0));
        for (int i = 0; i < 3; i++)
            seq_key(&S, 0, NT[i], 0, 0);
        run(2 * L16);
        nev = 0;
        seq_key(&S, 0, 60, 1, 100);
        run(3 * L16 + L16 / 2);
        CHECK(all || count(E_ON, 0) == (c == 3 ? 1 : 2));
        seq_key(&S, 0, 60, 0, 0);
    }
    /* a chord on a step: the rhythm counts from the step */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    par[0][TP_RUP] = 3;
    S.player[0].arp_steps = 8;
    note(0, 4, 60, 100);
    pat_stw(&P, &P.pat[0][0], 4)->note[1] = 64;
    pat_stw(&P, &P.pat[0][0], 4)->len = 32;    /* 8 steps */
    start();
    run(15 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, 3 * L16, 8) && near(on_n(2)->t - on_n(0)->t, 6 * L16, 8));
    /* a random track's octaves up are no hits on a step locked to the arp */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_RUP] = 2;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    P.lane[0].used = 1;
    P.lane[0].trk = 0;
    P.lane[0].pat = 0;
    P.lane[0].param = TP_PLAYER;
    memset(P.lane[0].val, PL_ARP, sizeof P.lane[0].val);
    note(0, 0, 60, 100);
    pat_stw(&P, &P.pat[0][0], 0)->len = 32;
    start();
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 8);
    /* while playing, the first note waits for the grid */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    start();
    run(L16 / 2);
    seq_key(&S, 0, 60, 1, 100);
    run(2 * L16);
    CHECK(on_n(0) && near(on_n(0)->t, L16, 2));
    printf("ok %s\n", cur);
}

/* playing, the arp's notes fall on the beat's grid whatever is done to it: a key pressed anywhere, early or late, the
 * rate changed (at any moment, again and again), PLAY with an arp latched, MIDI clock. Each note from the second on is
 * on a line of its rate, counted from the start (a user's, 2026-12-12: a change of rate left it off the beat for good) */
/* a chord rolled by hand: its first key alone started the arp, so E a moment before C and G played E E G C (as SHRUB
 * found, 2026-12-13). A key within 50 ms of the first note has the first step chosen again: its note replaces the one
 * sounding, the next steps where they were */
static void arp_roll(int playing, uint32_t gap)
{
    static const uint8_t K[3] = {64, 60, 67};
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 4;                /* 1/8 */
    par[0][TP_P3] = 1;
    par[0][TP_AP1] = 100;
    if (playing) {
        start();
        run_to(2 * L16);
    }
    for (int i = 0; i < 3; i++) {
        seq_key(&S, 0, K[i], 1, 100);
        run_blocks(gap);
    }
    run_blocks(7 * L16);
}
static void t_arp_roll(void)
{
    cur = "arp rolled chord";
    for (int playing = 0; playing < 2; playing++) {
        uint32_t t0;
        arp_roll(playing, 441);       /* 10 ms apart: E, then C in its place, E, G, C */
        CHECK(on_n(0)->a == 64 && on_n(1)->a == 60 && on_n(2)->a == 64 && on_n(3)->a == 67 && on_n(4)->a == 60);
        t0 = on_n(0)->t;
        CHECK(near(on_n(1)->t - t0, 441, 256) && near(on_n(2)->t - t0, 2 * L16, 6) && near(on_n(3)->t - t0, 4 * L16, 8));
        CHECK(count(E_OFF, 0) >= 3 && nth(E_OFF, 0, 0)->t == on_n(1)->t);   /* (the E's end, then the C's, in time) */
        CHECK(near(nth(E_OFF, 0, 1)->t - t0, 2 * L16 * 100 / 127, 8));
        arp_roll(playing, 3000);      /* 68 ms apart: played so, the steps go on */
        CHECK(on_n(0)->a == 64 && on_n(1)->a == 64 && near(on_n(1)->t - on_n(0)->t, 2 * L16, 6));
    }
    arp_roll(0, 0);                   /* together: once */
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67);
    reset();                          /* as played: the first key is the first step */
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 4;
    par[0][TP_P2] = 4;
    par[0][TP_P3] = 1;
    par[0][TP_AP1] = 100;
    seq_key(&S, 0, 64, 1, 100);
    run_blocks(441);
    seq_key(&S, 0, 60, 1, 100);
    run_blocks(3 * L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == 64 && on_n(1)->a == 60);
    printf("ok %s\n", cur);
}

static int on_grid(const ev_t *e, int num, int den)      /* e on a line of num / den sixteenths (the sequencer's sixteenths
                                                          * are rounded down: 5 samples late or early a bar, and 4) */
{
    const double P = 5512.5 * num / den, k = (double)e->t / P;
    const double off = (k - (double)(long)(k + 0.5)) * P;
    const double tol = 4.0 + (double)e->t / 17000.0;
    return off > -tol && off < tol;
}
static int all_on_grid(int from, int num, int den)
{
    int n = 0;
    for (int i = from; on_n(i); i++, n++)
        if (!on_grid(on_n(i), num, den)) {
            printf("  note %d at %.3f sixteenths, not on %d/%d\n", i, on_n(i)->t / 5512.5, num, den);
            return 0;
        }
    return n;
}
static void arp_held(int sp)
{
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_AP1] = 32;
    par[0][TP_P1] = (uint8_t)sp;
    par[0][TP_P3] = 1;
}
static void t_arp_grid(void)
{
    static const uint8_t NUM[NARPSPD] = {6, 4, 3, 8, 2, 3, 4, 1, 2, 1, 1, 1}, DEN[NARPSPD] = {1, 1, 1, 3, 1, 2, 3, 1, 3, 2, 3, 4};
    cur = "arp grid";
    for (int sp = 0; sp < NARPSPD; sp++)                 /* a key pressed anywhere in a bar: every note on the grid, but */
        for (uint32_t at = 700; at < 16u * L16; at += 7001u) {   /* the first when it came just before its line */
            arp_held(sp);
            start();
            run(at);
            seq_key(&S, 0, 60, 1, 100);
            run(40 * L16);
            CHECK(all_on_grid(1, NUM[sp], DEN[sp]) >= 5);
        }
    for (int a = 0; a < NARPSPD; a++)                    /* the rate changed from each to each, at any moment */
        for (int b = 0; b < NARPSPD; b++)
            for (uint32_t at = 5u * L16 + 100u; at < 12u * L16; at += 9341u) {
                int n;
                arp_held(a);
                start();
                run(L16 / 2);
                seq_key(&S, 0, 60, 1, 100);
                run_to(at);
                par[0][TP_P1] = (uint8_t)b;
                n = count(E_ON, 0);
                run(30 * L16);
                CHECK(all_on_grid(n + 1, NUM[b], DEN[b]) >= 3);
                for (int i = n > 0 ? n - 1 : 0; on_n(i + 1); i++)    /* never two at once */
                    CHECK(on_n(i + 1)->t - on_n(i)->t > 100u);
                CHECK(on_n(n)->t - at <= (uint32_t)(5513 * NUM[b] / DEN[b]) + 200u);   /* (the new rate at once: not after
                                                                                          * the old one's long note) */
            }
    /* a knob swept through the rates and back to 1/16 */
    arp_held(7);
    start();
    seq_key(&S, 0, 60, 1, 100);
    for (int i = 0; i < 40; i++) {
        par[0][TP_P1] = (uint8_t)(i % NARPSPD);
        run(1237);
    }
    par[0][TP_P1] = 4;
    { int n = count(E_ON, 0); run(32 * L16); CHECK(all_on_grid(n + 1, 2, 1) >= 10); }
    /* latched while stopped, then PLAY: on the beat from the downbeat */
    arp_held(4);
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 60, 0, 0);
    run(3 * L16 + 999);
    nev = 0;
    start();
    run(16 * L16);
    CHECK(all_on_grid(0, 2, 1) >= 7);
    /* MIDI clock in (120 BPM, in blocks of 256): 1/16, then 1/8 after an odd sixteenth: each note with a step of the
     * pattern, an even one, within two blocks of it */
    {
        double at = 0;
        int n0;
        arp_held(7);
        S.clock = SEQ_CLK_RECEIVE;
        for (int b = 0; b < 12 * 44100 / 256; b++) {
            if (b == 200)                             /* (PLAY with the clock running) */
                seq_start(&S, 1);
            now += 256;
            for (; at <= now; at += 44100.0 * 60.0 / (120.0 * 24.0))
                seq_ext_clock(&S);
            seq_advance(&S, 256, &sink);
            if (b == 400)
                seq_key(&S, 0, 60, 1, 100);
            if (b == 1023) {                          /* (2 s of notes later, anywhere) */
                par[0][TP_P1] = 4;
                n0 = count(E_ON, 0);
            }
        }
        CHECK(S.ext == 1 && count(E_ON, 0) - n0 >= 20);
        for (int i = n0 + 1; on_n(i); i++) {
            uint32_t d = 1u << 30;
            for (int k = 0; nth(E_STEP, 0, k); k++)
                if (!(nth(E_STEP, 0, k)->a & 1)) {
                    const uint32_t e = nth(E_STEP, 0, k)->t, x = on_n(i)->t;
                    d = (x > e ? x - e : e - x) < d ? (x > e ? x - e : e - x) : d;
                }
            CHECK(d <= 512u);
        }
    }
    printf("ok %s\n", cur);
}

static void t_maestro(void)
{
    static const uint8_t chord[3] = {60, 64, 67};
    cur = "maestro";
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    seq_key(&S, 0, 62, 1, 90);            /* a fresh strum: its triad (C E G) on the key, in the scale: D minor */
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(1)->a == 65 && on_n(2)->a == 69);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    nev = 0;
    /* keys held together: the chord (as held: the first key's strum stops), then one key plays it from there */
    seq_key(&S, 0, 57, 1, 90);
    seq_key(&S, 0, 60, 1, 90);
    seq_key(&S, 0, 64, 1, 90);
    run(10);
    CHECK(S.player[0].nchord == 3 && S.player[0].chord[0] == 57 && S.player[0].chord[2] == 64);
    seq_key(&S, 0, 57, 0, 0);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    nev = 0;
    seq_key(&S, 0, 62, 1, 90);            /* a minor triad from D */
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    nev = 0;
    seq_maestro_record(&S, 0, chord, 3);
    seq_key(&S, 0, 62, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69 && on_n(0)->b == 90);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    {                                             /* the harmonic field of C major from C E G: F major, B diminished;
                                                   * a key outside the scale, the chord in parallel (C#: C# F G#) */
        static const struct { int key, n1, n2; } HF[3] = {{65, 69, 72}, {71, 74, 77}, {61, 65, 68}};
        for (int k = 0; k < 3; k++) {
            nev = 0;
            seq_key(&S, 0, HF[k].key, 1, 90);
            run(10);
            CHECK(count(E_ON, 0) == 3 && on_n(0)->a == HF[k].key && on_n(1)->a == HF[k].n1 && on_n(2)->a == HF[k].n2);
            seq_key(&S, 0, HF[k].key, 0, 0);
            run(10);
        }
        nev = 0;                                  /* a learned C7 (C E G Bb): G gives G7 (G B D F), the Bb's flat kept */
        {
            static const uint8_t C7[4] = {60, 64, 67, 70};
            seq_maestro_record(&S, 0, C7, 4);
        }
        seq_key(&S, 0, 67, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == 4 && on_n(1)->a == 71 && on_n(2)->a == 74 && on_n(3)->a == 77);
        seq_key(&S, 0, 67, 0, 0);
        run(10);
        seq_maestro_record(&S, 0, chord, 3);
    }
    /* roll 63: a note per sequencer step of the track (a sixteenth at scale 1), 21 = a third of that */
    nev = 0;
    par[0][TP_P1] = 63;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, L16, 2) && near(on_n(2)->t - on_n(1)->t, L16, 2));
    seq_key(&S, 0, 60, 0, 0);
    nev = 0;
    par[0][TP_P1] = 21;
    P.pat[0][0].scale = TS_2;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, 2 * L16 / 3, 3));
    P.pat[0][0].scale = TS_1;
    seq_key(&S, 0, 60, 0, 0);
    /* down, and up-down alternating per strum */
    nev = 0;
    par[0][TP_P2] = 1;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(on_n(0)->a == 67 && on_n(1)->a == 64 && on_n(2)->a == 60);
    seq_key(&S, 0, 60, 0, 0);
    nev = 0;
    par[0][TP_P2] = 2;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(2)->a == 67 && on_n(3)->a == 67 && on_n(5)->a == 60);
    seq_key(&S, 0, 60, 0, 0);
    /* eight notes in the buffer */
    nev = 0;
    par[0][TP_P1] = 0;
    par[0][TP_P2] = 0;
    {
        static const uint8_t eight[8] = {48, 52, 55, 59, 60, 64, 67, 71};
        seq_maestro_record(&S, 0, eight, 8);
    }
    seq_key(&S, 0, 48, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 8 && on_n(7)->a == 71);
    seq_key(&S, 0, 48, 0, 0);
    run(10);
    seq_maestro_record(&S, 0, chord, 3);
    nev = 0;
    par[0][TP_P1] = 63;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    /* hold: the chord stays after the key */
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 0);
    seq_key(&S, 0, 65, 1, 90);
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    printf("ok %s\n", cur);
}

static void t_strum_shapes(void)      /* every saved TP_P3 shape still plays the same pitches from C and D */
{
    static const uint8_t CFIX[13][5] = {
        {60, 64, 67}, {60, 63, 67}, {60, 67}, {60, 64, 67, 69}, {60, 63, 67, 69}, {60, 64, 67, 70},
        {60, 64, 67, 71}, {60, 63, 67, 70}, {60, 63, 66}, {60, 64, 68}, {60, 64, 67, 70, 74},
        {60, 63, 67, 70, 74}, {60, 64, 67, 74}};
    static const int CN[13] = {3, 3, 2, 4, 4, 4, 4, 4, 3, 3, 5, 5, 4};
    static const uint8_t CSCALE[5][5] = {{60, 64, 67}, {60, 64, 67, 71}, {60, 64, 67, 71, 74}, {60, 62, 67}, {60, 65, 67}};
    static const int CSN[5] = {3, 4, 5, 3, 3};
    int sh, i;
    cur = "strum_shapes";
    CHECK(CH_HELD == 0 && CH_FIXED == 6 && CH_COND == 19 && NCHORD == 20);
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 0;
    S.brain_key = 0;
    S.brain_scale = BS_MAJOR;
    for (sh = CH_TRIAD; sh < CH_FIXED; sh++) {
        nev = 0;
        par[0][TP_P3] = (uint8_t)sh;
        seq_key(&S, 0, 60, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == CSN[sh - CH_TRIAD]);
        for (i = 0; i < CSN[sh - CH_TRIAD]; i++)
            CHECK(on_n(i)->a == CSCALE[sh - CH_TRIAD][i]);
        seq_key(&S, 0, 60, 0, 0);
        run(10);
    }
    for (sh = 0; sh < 13; sh++) {
        nev = 0;
        par[0][TP_P3] = (uint8_t)(CH_FIXED + sh);
        seq_key(&S, 0, 60, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == CN[sh]);
        for (i = 0; i < CN[sh]; i++)
            CHECK(on_n(i)->a == CFIX[sh][i]);
        seq_key(&S, 0, 60, 0, 0);
        run(10);
        nev = 0;                                  /* the same shape a fifth up: every pitch +7, clamped */
        seq_key(&S, 0, 67, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == CN[sh]);
        for (i = 0; i < CN[sh]; i++)
            CHECK(on_n(i)->a == CFIX[sh][i] + 7);
        seq_key(&S, 0, 67, 0, 0);
        run(10);
    }
    /* cond with no chord yet: the scale triad; a held Cdim7 still plays those four notes */
    nev = 0;
    par[0][TP_P3] = CH_COND;
    seq_key(&S, 0, 60, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    par[0][TP_P3] = CH_HELD;
    {
        static const uint8_t DIM7[4] = {60, 63, 66, 69};
        seq_maestro_record(&S, 0, DIM7, 4);
    }
    nev = 0;
    seq_key(&S, 0, 60, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 60 && on_n(1)->a == 63 && on_n(2)->a == 66 && on_n(3)->a == 69);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    printf("ok %s\n", cur);
}

static void t_player_switch(void)     /* the player changed while its notes sound: they go */
{
    cur = "player_switch";
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    seq_key(&S, 0, 60, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 3 && count(E_OFF, 0) == 0);
    par[0][TP_PLAYER] = PL_OFF;
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    /* direct keys, then an arp: the key's note goes */
    nev = 0;
    seq_key(&S, 0, 62, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 1);
    par[0][TP_PLAYER] = PL_ARP;
    run(10);
    CHECK(count(E_OFF, 0) == 1);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    /* a latched arp, latch turned off with no key down: it stops */
    nev = 0;
    par[0][TP_P1] = 7;
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 64, 1, 90);
    seq_key(&S, 0, 64, 0, 0);
    run(3 * L16);
    CHECK(count(E_ON, 0) >= 2);
    par[0][TP_P4] = 0;
    run(10);
    nev = 0;
    run(3 * L16);
    CHECK(count(E_ON, 0) == 0);
    printf("ok %s\n", cur);
}

static void t_step_players(void)      /* the arp and the strum play the steps' notes too */
{
    ev_t *a, *b, *c;
    cur = "step_players";
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;                /* 1/16 */
    par[0][TP_P3] = 1;
    st(0, 0)->note[0] = 60;
    st(0, 0)->note[1] = 64;
    st(0, 0)->note[2] = 67;
    st(0, 0)->vel = 100;
    st(0, 0)->len = 16;               /* four steps */
    start();
    run(8 * L16);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(near(on_n(0)->t, 0, 2) && near(on_n(3)->t, 3 * L16 + 2, 4));
    CHECK(count(E_OFF, 0) == 4);
    stop();
    /* a key held joins the step's notes */
    nev = 0;
    start();
    seq_key(&S, 0, 72, 1, 100);
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(3)->a == 72);
    seq_key(&S, 0, 72, 0, 0);
    stop();
    /* strum: a step's chord rolled, all ending together; one note: the strum's chord from it */
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 21;               /* a third of a step between the notes */
    st(0, 0)->note[0] = 67;
    st(0, 0)->note[1] = 60;
    st(0, 0)->note[2] = 64;
    st(0, 0)->vel = 100;
    st(0, 0)->len = 8;                /* two steps */
    st(0, 4)->note[0] = 62;
    st(0, 4)->vel = 100;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3);
    a = on_n(0), b = on_n(1), c = on_n(2);
    CHECK(a->a == 60 && b->a == 64 && c->a == 67);
    CHECK(near(b->t - a->t, L16 / 3u, 4) && near(c->t - b->t, L16 / 3u, 4));
    CHECK(off_of(a) && off_of(c) && near(off_of(a)->t, 2 * L16 + 2, 6) && near(off_of(c)->t, 2 * L16 + 2, 6));
    nev = 0;
    run(3 * L16);                                 /* (step 5's D: the chord on it, in the scale: D minor) */
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69);
    printf("ok %s\n", cur);
}

/* ---- five to eight notes on a step (pattern.h NOTES_WIDE): packed in its four note bytes */
static int same_notes(const step_t *a, const uint8_t *want, int n)
{
    uint8_t nt[SNOTES];
    return step_notes(a, nt) == n && !memcmp(nt, want, (size_t)n);
}
static void t_wide_notes(void)
{
    static const uint8_t C9[5] = {60, 64, 67, 71, 74}, MIX[5] = {74, 60, 71, 64, 67};
    static const uint8_t FOUR[4] = {67, 60, 71, 64};
    /* 9, m9, maj9, m11 without its ninth, 6/9, m6/9, 9sus4 */
    static const uint8_t SHAPE[7][5] = {{0, 4, 7, 10, 14}, {0, 3, 7, 10, 14}, {0, 4, 7, 11, 14}, {0, 3, 7, 10, 17},
                                        {0, 4, 7, 9, 14}, {0, 3, 7, 9, 14}, {0, 5, 7, 10, 14}};
    uint8_t nt[SNOTES + 1];
    step_t a, b;
    int i, k, n, r;
    uint32_t rnd = 1;
    cur = "wide_notes";
    memset(&a, 0, sizeof a);
    /* up to four: the bytes are the notes in the order given, as they always were */
    step_set_notes(&a, FOUR, 4, 100);
    CHECK(!memcmp(a.note, FOUR, 4) && same_notes(&a, FOUR, 4) && !(step_word(&a) & NOTES_WIDE));
    /* five: the bytes pattern.h names, read from the lowest up whatever the order given */
    step_set_notes(&a, C9, 5, 100);
    CHECK(a.note[0] == 0x48 && a.note[1] == 0x24 && a.note[2] == 0 && a.note[3] == 0xBC && !step_empty(&a));
    step_set_notes(&b, MIX, 5, 100);
    CHECK(!memcmp(a.note, b.note, 4) && same_notes(&b, C9, 5));
    /* a fifth note onto four packs them, one off five unpacks them; eight is the most, and two octaves */
    step_set_notes(&a, FOUR, 4, 100);
    CHECK(step_add_note(&a, 64, SNOTES) == 0 && step_add_note(&a, 74, SN) == -1 && same_notes(&a, FOUR, 4));
    CHECK(step_add_note(&a, 74, SNOTES) == 1 && same_notes(&a, C9, 5));
    CHECK(step_add_note(&a, 85, SNOTES) == -1 && step_add_note(&a, 49, SNOTES) == -1 && same_notes(&a, C9, 5));
    CHECK(step_add_note(&a, 84, SNOTES) == 1 && step_add_note(&a, 59, SNOTES) == -1);
    CHECK(step_add_note(&a, 61, SNOTES) == 1 && step_add_note(&a, 62, SNOTES) == 1 && step_add_note(&a, 63, SNOTES) == -1);
    CHECK(step_notes(&a, nt) == 8 && nt[0] == 60 && nt[7] == 84);
    step_toggle_note(&a, 84);
    step_toggle_note(&a, 61);
    step_toggle_note(&a, 62);
    CHECK(same_notes(&a, C9, 5));
    step_toggle_note(&a, 60);
    CHECK(same_notes(&a, C9 + 1, 4) && !(step_word(&a) & NOTES_WIDE) && a.note[0] == 64);
    /* notes that can't all be held: the ones that can, in the order given */
    {
        static const uint8_t WIDE[6] = {36, 60, 64, 67, 71, 48};
        step_set_notes(&a, WIDE, 6, 100);
        CHECK(same_notes(&a, WIDE, 4));              /* (71 and 48: past two octaves with 36 and 67) */
        step_set_notes(&a, WIDE, 3, 100);
        CHECK(step_add_note(&a, 48, SNOTES) == 1 && step_add_note(&a, 67, SNOTES) == -1);
    }
    /* moved together, or not at all */
    step_set_notes(&a, C9, 5, 100);
    b = a;
    CHECK(step_shift(&a, 53, 0) && !memcmp(&a, &b, sizeof a) && !step_shift(&a, 54, 1) && !memcmp(&a, &b, sizeof a));
    CHECK(step_shift(&a, 53, 1) && step_notes(&a, nt) == 5 && nt[0] == 113 && nt[4] == 127);
    CHECK(step_shift(&a, -112, 1) && step_notes(&a, nt) == 5 && nt[0] == 1 && nt[4] == 15 && !step_shift(&a, -1, 1));
    /* every shape on every root and inversion comes back as it went in */
    for (k = 0; k < 7; k++)
        for (r = 0; r < 12; r++)
            for (int inv = 0; inv < 5; inv++) {
                for (i = 0; i < 5; i++)
                    nt[i] = (uint8_t)(48 + r + SHAPE[k][i] + (i < inv ? 12 : 0));
                for (i = 1; i < 5; i++)
                    for (int j = i; j > 0 && nt[j - 1] > nt[j]; j--) {
                        const uint8_t v = nt[j];
                        nt[j] = nt[j - 1], nt[j - 1] = v;
                    }
                CHECK(notes_pack(nt, 5) && step_put(&a, nt, 5) && same_notes(&a, nt, 5));
            }
    /* any one to eight different notes that fit, too */
    for (k = 0; k < 20000; k++) {
        uint32_t set = 0;
        int lo;
        rnd = rnd * 1103515245u + 12345u;
        n = 1 + (int)(rnd >> 16) % 8;
        rnd = rnd * 1103515245u + 12345u;
        lo = 1 + (int)(rnd >> 16) % 103;
        for (i = 0; i < n; ) {
            rnd = rnd * 1103515245u + 12345u;
            r = (int)(rnd >> 16) % 25;
            if (!(set >> r & 1u))
                set |= 1u << r, i++;
        }
        for (r = i = 0; r < 25; r++)
            if (set >> r & 1u)
                nt[i++] = (uint8_t)(lo + r);
        CHECK(step_put(&a, nt, n) && same_notes(&a, nt, n));
        CHECK(!!(step_word(&a) & NOTES_WIDE) == (n > SN));
    }
    /* any word at all is safe to read: eight notes at most, each 1..127 */
    for (k = 0; k < 200000; k++) {
        rnd = rnd * 1664525u + 1013904223u;
        n = notes_unpack(rnd | NOTES_WIDE, nt);
        CHECK(n >= 0 && n <= SNOTES);
        for (i = 0; i < n; i++)
            CHECK(nt[i] >= 1 && nt[i] <= 127 && (!i || nt[i] > nt[i - 1]));
    }
    CHECK(notes_unpack(0, nt) == 0 && notes_unpack(NOTES_WIDE | 5u, nt) == 0 && notes_unpack(0xFFFFFFFFu, nt) == 1);
    CHECK(!notes_pack(nt, 0) && !notes_pack(nt, 9));
    printf("ok %s\n", cur);
}
static void t_wide_play(void)
{
    static const uint8_t C9[5] = {60, 64, 67, 71, 74}, E8[8] = {48, 52, 55, 59, 62, 65, 69, 72};
    int i;
    cur = "wide_play";
    /* the step sounds every note, each let go */
    reset();
    step_set_notes(st(0, 0), C9, 5, 100);
    step_set_notes(st(0, 4), E8, 8, 90);
    start();
    run(4 * L16 - 100);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 5);
    for (i = 0; i < 5; i++)
        CHECK(on_n(i)->a == C9[i] && on_n(i)->t == 0 && on_n(i)->b == 100 && off_of(on_n(i)));
    nev = 0;
    run(4 * L16);
    CHECK(count(E_ON, 0) == 8 && count(E_OFF, 0) == 8);
    for (i = 0; i < 8; i++)           /* (past a track's voices the lowest last: the notes before it make room) */
        CHECK(on_n(i)->a == E8[(i + 1) % 8] && off_of(on_n(i)));
    /* a pulse and a ratchet replay them all */
    reset();
    step_set_notes(st(0, 0), C9, 5, 100);
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 1;
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 10 && count(E_OFF, 0) == 10);
    /* the arp runs through the five, the strum rolls them */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    step_set_notes(st(0, 0), C9, 5, 100);
    st(0, 0)->len = 24;               /* six steps */
    start();
    run(6 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 6);
    for (i = 0; i < 6; i++)
        CHECK(on_n(i)->a == C9[i % 5]);
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;
    par[0][TP_P2] = 4;                /* "played": the order given: five and more, from the lowest */
    par[0][TP_P3] = 1;
    step_set_notes(st(0, 0), E8, 8, 100);
    st(0, 0)->len = 36;
    start();
    run(9 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 9);
    for (i = 0; i < 9; i++)
        CHECK(on_n(i)->a == E8[i % 8]);
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 10;
    step_set_notes(st(0, 0), C9, 5, 100);
    st(0, 0)->len = 16;
    start();
    run(6 * L16);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 5);
    for (i = 0; i < 5; i++)
        CHECK(on_n(i)->a == C9[i] && (!i || on_n(i)->t > on_n(i - 1)->t));
    /* the random player: the lowest note sets the register */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    step_set_notes(st(0, 0), C9, 5, 100);
    start();
    run(L16);
    CHECK(count(E_ON, 0) == 1 && on_n(0)->a == 60);
    printf("ok %s\n", cur);
}
static void t_wide_record(void)
{
    static const uint8_t C9[5] = {60, 64, 67, 71, 74};
    int i;
    cur = "wide_record";
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    for (i = 4; i >= 0; i--)          /* a chord played from the top down */
        seq_key(&S, 0, C9[i], 1, 99);
    run(L16 / 2);
    for (i = 0; i < 5; i++)
        seq_key(&S, 0, C9[i], 0, 0);
    run(10);
    CHECK(same_notes(st(0, 1), C9, 5) && st(0, 1)->vel == 99 && st(0, 1)->len == 2);
    /* the next pass plays them; one more key over two octaves from them is heard and not written */
    nev = 0;
    run_to(17 * L16 + 200);
    CHECK(count(E_ON, 0) == 5);
    run_to(32 * L16 + L16 * 6 / 10);
    seq_key(&S, 0, 90, 1, 99);
    run(10);
    seq_key(&S, 0, 90, 0, 0);
    run(10);
    CHECK(same_notes(st(0, 1), C9, 5));
    stop();
    /* step record, and a step held + keys */
    for (i = 0; i < 5; i++)
        CHECK(seq_step_rec(&S, 0, 5, C9[i], 100) == 1);
    CHECK(same_notes(st(0, 5), C9, 5) && !seq_step_rec(&S, 0, 5, 64, 100) && !seq_step_rec(&S, 0, 5, 100, 100));
    CHECK(seq_step_add_notes(&S, 0, 6, C9, 5, 90) == 5 && same_notes(st(0, 6), C9, 5) && st(0, 6)->vel == 90);
    printf("ok %s\n", cur);
}
static void t_wide_cond(void)
{
    static const uint8_t C9[5] = {60, 64, 67, 71, 74}, AM9[5] = {57, 60, 64, 67, 71};
    uint8_t nt[SNOTES];
    int i;
    cur = "wide_cond";
    /* a conductor step of five notes: the chord is all five, its lowest the root; harmony's nearest tone among them */
    reset();
    step_set_notes(pat_stw(&P, &P.pat[AUX_BRAIN][0], 0), C9, 5, 100);
    note(0, 0, 62, 100);                             /* D: the ninth, a tone of the chord (it went to C before) */
    par[0][TP_BRAIN] = BM_HARMONY;
    start();
    run(L16);
    CHECK(notes_unpack(S.brain_chord, nt) == 5 && !memcmp(nt, C9, 5));
    CHECK(on_n(0)->a == 62);
    /* the strum's conductor chord: the five from the key up */
    reset();
    step_set_notes(pat_stw(&P, &P.pat[AUX_BRAIN][0], 0), AM9, 5, 100);
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 0;
    par[0][TP_P3] = CH_COND;
    note(0, 4, 60, 100);
    start();
    run(5 * L16);
    CHECK(count(E_ON, 0) == 5);
    {
        static const uint8_t ON_C[5] = {60, 64, 67, 69, 71};
        for (i = 0; i < 5; i++)
            CHECK(on_n(i)->a == ON_C[i]);
    }
    stop();
    /* its keys: five held are the chord; more than two octaves of them: without the highest */
    reset();
    for (i = 0; i < 5; i++)
        seq_brain_key(&S, AM9[i], 1);
    run(10);
    CHECK(notes_unpack(S.brain_chord, nt) == 5 && !memcmp(nt, AM9, 5));
    seq_brain_key(&S, 84, 1);
    run(10);
    CHECK(notes_unpack(S.brain_chord, nt) == 5 && !memcmp(nt, AM9, 5));
    for (i = 0; i < 5; i++)
        seq_brain_key(&S, AM9[i], 0);
    seq_brain_key(&S, 84, 0);
    printf("ok %s\n", cur);
}

/* a chord pressed as one (seq.h KEY_CHORD, KEY_MORE: a chord pad), and its release */
static void pad_keys(int trk, const uint8_t *nt, int n, int on)
{
    for (int i = 0; i < n; i++) {
        const int how = !on ? 0 : KEY_ON | KEY_CHORD | (i + 1 < n ? KEY_MORE : 0);
        if (trk == AUX_BRAIN)
            seq_brain_key(&S, nt[i], how);
        else
            seq_key(&S, trk, nt[i], how, 100);
    }
}
/* "chord": any note is the conductor's whole chord from it up, a step's lowest one, in every player */
static int ons_are(int from, int n, int a, int b, int c)   /* the notes on from the from-th: these three, in any order; n in all */
{
    int got = 0;
    for (int k = 0; k < 3; k++) {
        const ev_t *e = on_n(from + k);
        got |= !e ? 0 : e->a == a ? 1 : e->a == b ? 2 : e->a == c ? 4 : 8;
    }
    return got == 7 && count(E_ON, 0) == n;
}
static int all_ended(void)                       /* every note on has its off after it */
{
    for (int k = 0; k < count(E_ON, 0); k++)
        if (!off_of(on_n(k)))
            return 0;
    return 1;
}
static void cond3(int step, int a, int b, int c)
{
    step_t *q = pat_stw(&P, &P.pat[AUX_BRAIN][0], step);
    q->note[0] = (uint8_t)a, q->note[1] = (uint8_t)b, q->note[2] = (uint8_t)c;
    q->vel = 100;
}
static void whole_reset(int player)
{
    reset();
    cond3(0, 60, 64, 67);                        /* C, then G a beat on (step 5) */
    cond3(1, 55, 59, 62);
    par[0][TP_BRAIN] = BM_CHORD;
    par[0][TP_PLAYER] = (uint8_t)player;
}
static uint32_t rnd_t(uint32_t *r) { return (*r = *r * 1664525u + 1013904223u) >> 8; }
static void key1(int n, int on) { seq_key(&S, 0, n, on, 100); seq_keys_live(&S, 0, &sink); }
static void t_whole(void)
{
    cur = "whole chord";
    static const int PLS[3] = {PL_OFF, PL_STRUM, PL_HOLD};
    for (int i = 0; i < 3; i++) {
        /* steps: D is E G C (the first C at or above it), then G B D from it; of several notes the lowest; one that ignores
         * the progression, as written */
        whole_reset(PLS[i]);
        note(0, 0, 62, 100);
        note(0, 4, 62, 100);
        note(0, 5, 60, 100);
        st(0, 5)->note[1] = 65, st(0, 5)->note[2] = 69;
        note(0, 6, 61, 100);
        st(0, 6)->comp = SC_TONALITY, st(0, 6)->cval = 0;
        start();
        run(L16 - 200);
        CHECK(ons_are(0, 3, 64, 67, 72));
        run(4 * L16);
        CHECK(ons_are(3, 6, 67, 71, 62));
        run(L16);
        CHECK(ons_are(6, 9, 67, 71, 62));
        run(L16);
        CHECK(on_n(9) && on_n(9)->a == 61 && (PLS[i] == PL_STRUM || count(E_ON, 0) == 10));   /* (the strum: its own chord) */
        run(L16);
        stop();
        CHECK(all_ended());
        /* a key: the chord, all of it let go with it though the conductor plays another by then; a second key: its own, the
         * first's ended */
        whole_reset(PLS[i]);
        start();
        key1(62, 1);
        CHECK(ons_are(0, 3, 64, 67, 72));
        run(5 * L16);
        CHECK(count(E_OFF, 0) == 0);
        if (PLS[i] != PL_HOLD) {
            key1(62, 0);
            CHECK(count(E_OFF, 0) >= 3 && all_ended());
        }
        key1(60, 1);
        CHECK(ons_are(3, 6, 67, 71, 62));
        key1(64, 1);
        CHECK(ons_are(6, 9, 67, 71, 74));
        CHECK(off_of(on_n(3)) && off_of(on_n(4)) && off_of(on_n(5)));
        key1(60, 0);
        CHECK(!off_of(on_n(6)));
        key1(64, 0);
        CHECK((off_of(on_n(6)) != 0) == (PLS[i] != PL_HOLD));
        stop();
        /* the mode turned off while a key is held: its chord still ends with it */
        if (PLS[i] != PL_HOLD) {
            whole_reset(PLS[i]);
            start();
            key1(62, 1);
            par[0][TP_BRAIN] = BM_NO;
            key1(62, 0);
            CHECK(count(E_ON, 0) == 3 && all_ended());
        }
        /* a chord key on it: from its lowest, once */
        whole_reset(PLS[i]);
        start();
        {
            static const int D7[4] = {62, 65, 69, 72};
            for (int k = 0; k < 4; k++)
                seq_key(&S, 0, D7[k], KEY_ON | KEY_CHORD | (k < 3 ? KEY_MORE : 0), 100);
            seq_keys_live(&S, 0, &sink);
        }
        CHECK(ons_are(0, 3, 64, 67, 72));
        stop();
    }
    /* the pedal holds it */
    whole_reset(PL_OFF);
    start();
    seq_pedal(&S, 0, 1);
    key1(62, 1);
    key1(62, 0);
    CHECK(count(E_ON, 0) == 3 && count(E_OFF, 0) == 0);
    seq_pedal(&S, 0, 0);
    seq_keys_live(&S, 0, &sink);
    CHECK(all_ended());
    /* MIDI out: each of its notes on and off once */
    whole_reset(PL_OFF);
    par[0][TP_ENGINE] = EG_MIDI;
    start();
    key1(64, 1);
    key1(65, 1);
    key1(64, 0);
    CHECK(midi_n(0x90) == 6 && midi_n(0x80) == 3);   /* (E's still down in it: from F's key) */
    key1(65, 0);
    CHECK(midi_n(0x80) == 6);
    /* the arp: the chord on the key, note by note as the conductor plays; a step's, the chord as it fires (as in the other
     * modes); a step that ignores the progression, its note as written */
    for (int step = 0; step < 2; step++) {
        whole_reset(PL_ARP);
        par[0][TP_P1] = 7;                       /* (sixteenths) */
        par[0][TP_P3] = 1;
        par[0][TP_AP1] = 60;
        if (step) {
            note(0, 0, 62, 100);
            st(0, 0)->note[1] = 65;
            st(0, 0)->len = 32;                  /* (eight steps) */
        }
        start();
        if (!step)
            key1(62, 1);
        run(4 * L16 - 200);
        const int n = count(E_ON, 0);
        CHECK(n >= 3);
        for (int k = 0; k < n; k++)
            CHECK(on_n(k)->a == 64 || on_n(k)->a == 67 || on_n(k)->a == 72);
        run(3 * L16);
        CHECK(count(E_ON, 0) >= n + 3);
        for (int k = n; k < count(E_ON, 0); k++)
            CHECK(step ? on_n(k)->a == 64 || on_n(k)->a == 67 || on_n(k)->a == 72
                       : on_n(k)->a == 62 || on_n(k)->a == 67 || on_n(k)->a == 71);
        if (!step)
            key1(62, 0);
        run(3 * L16);
        CHECK(all_ended());
    }
    whole_reset(PL_ARP);
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    note(0, 0, 61, 100);
    st(0, 0)->len = 16;
    st(0, 0)->comp = SC_TONALITY, st(0, 0)->cval = 0;
    start();
    run(4 * L16 - 200);
    CHECK(count(E_ON, 0) >= 3);
    for (int k = 0; k < count(E_ON, 0); k++)
        CHECK(on_n(k)->a == 61);
    stop();
    CHECK(all_ended());
    /* the random player: one note at a time, of the chord; no chord yet: the key's triad */
    whole_reset(PL_RAND);
    par[0][TP_P1] = 127;
    note(0, 0, 60, 100);
    start();
    run(L16);
    CHECK(count(E_ON, 0) <= 1 && (!on_n(0) || on_n(0)->a % 12 == 0 || on_n(0)->a % 12 == 4 || on_n(0)->a % 12 == 7));
    whole_reset(PL_OFF);
    pat_stw(&P, &P.pat[AUX_BRAIN][0], 0)->note[0] = 0;
    start();
    S.brain_chord = 0;
    key1(62, 1);
    CHECK(ons_are(0, 3, 62, 65, 69));
    /* anything in any order: every note ends */
    {
        uint32_t r = 7;
        for (int go = 0; go < 300; go++) {
            uint32_t down[4] = {0};
            int nd = 0;                          /* (the hold player remembers 16 notes: a key at a time) */
            whole_reset(go % 5);
            for (int k = 0; k < 6; k++)
                note(0, (int)(rnd_t(&r) % 16u), 48 + (int)(rnd_t(&r) % 24u), 100);
            par[0][TP_P1] = (uint8_t)(rnd_t(&r) % 20u);
            start();
            for (int k = 0; k < 40 && nev < 1500; k++) {
                const int n = 48 + (int)(rnd_t(&r) % 24u);
                switch (rnd_t(&r) % 8u) {
                case 0: par[0][TP_BRAIN] = (uint8_t)(rnd_t(&r) % NBM); break;
                case 1: seq_pedal(&S, 0, (int)(rnd_t(&r) & 1u)); break;
                case 2: S.brain_chord = 0; break;
                default:
                    if (!(down[n >> 5] >> (n & 31) & 1u) && nd >= (go % 5 == PL_HOLD ? 1 : 8))
                        break;
                    down[n >> 5] ^= 1u << (n & 31);
                    nd += down[n >> 5] >> (n & 31) & 1u ? 1 : -1;
                    key1(n, (int)(down[n >> 5] >> (n & 31) & 1u));
                }
                run(rnd_t(&r) % L16);
            }
            seq_pedal(&S, 0, 0);
            for (int n = 1; n < 128; n++)
                if (down[n >> 5] >> (n & 31) & 1u)
                    key1(n, 0);
            stop();
            seq_key_all_off(&S, 0);
            seq_keys_live(&S, 0, &sink);
            CHECK(nev < 4000 && all_ended());
        }
    }
    printf("ok %s\n", cur);
}
static void t_pad(void)
{
    static const uint8_t AM9[5] = {57, 60, 64, 67, 71}, F[3] = {53, 57, 60}, G[3] = {55, 59, 62};
    uint8_t nt[SNOTES];
    int i, k;
    cur = "pad";
    /* no player: its notes, once each, and their release */
    reset();
    pad_keys(0, AM9, 5, 1);
    run(10);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 0);
    for (i = 0; i < 5; i++)
        CHECK(on_n(i)->a == AM9[i]);
    pad_keys(0, AM9, 5, 0);
    run(10);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 5);
    /* the arp with KEYS chords: a pad's notes are the chord, played as they are; a key after it brings its own again */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 7;
    par[0][TP_P3] = 1;
    S.player[0].arp_chords = 1;
    seq_maestro_record(&S, 0, G, 3);
    pad_keys(0, F, 3, 1);
    run(6 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 6);
    for (i = 0; i < 6; i++)
        CHECK(on_n(i)->a == F[i % 3]);
    pad_keys(0, F, 3, 0);
    run(L16);
    nev = 0;
    seq_key(&S, 0, 60, 1, 100);
    run(3 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67);
    seq_key(&S, 0, 60, 0, 0);
    run(L16);
    /* strum: one strum of its notes as they are, its last note's, spread by ROLL in PATTERN's direction; then a key plays
     * the chord it left */
    for (k = 0; k < 2; k++) {
        static const uint8_t TWICE[2][5] = {{57, 60, 64, 67, 71}, {71, 67, 64, 60, 57}};
        reset();
        par[0][TP_PLAYER] = PL_STRUM;
        par[0][TP_P1] = 10;
        par[0][TP_P2] = (uint8_t)k;                  /* up, down */
        pad_keys(0, AM9, 5, 1);
        run(5 * L16);
        CHECK(count(E_ON, 0) == 5);
        for (i = 0; i < 5; i++)
            CHECK(on_n(i)->a == TWICE[k][i] && (!i || on_n(i)->t > on_n(i - 1)->t));
        CHECK(S.player[0].nchord == 5 && S.player[0].chord[0] == 57);
        pad_keys(0, AM9, 5, 0);
        run(10);
        CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 5);
    }
    /* the conductor: the chord set once, by all of it; the linked track plays it */
    reset();
    par[AUX_BRAIN][TP_E4] = 1;
    pad_keys(AUX_BRAIN, AM9, 5, 1);
    run(10);
    CHECK(notes_unpack(S.brain_chord, nt) == 5 && !memcmp(nt, AM9, 5) && count(E_ON, 0) == 5);
    /* the link turned with the chord held: the next key, or the release, ends its notes where they sound */
    par[AUX_BRAIN][TP_E4] = 2;
    pad_keys(AUX_BRAIN, AM9, 5, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 5 && count(E_ON, 1) == 0);
    nev = 0;
    pad_keys(AUX_BRAIN, F, 3, 1);
    run(10);
    CHECK(count(E_ON, 0) == 0 && count(E_ON, 1) == 3 && count(E_OFF, 1) == 0);
    pad_keys(AUX_BRAIN, F, 3, 0);
    run(10);
    CHECK(count(E_OFF, 1) == 3);
    /* a track leads the chords (FOLLOW): a pad is heard, and the chord stays that track's; a key takes it, as before */
    reset();
    par[AUX_BRAIN][TP_E1] = 3;
    par[AUX_BRAIN][TP_E4] = 1;
    step_set_notes(st(2, 0), G, 3, 100);
    start();
    run(L16 / 2);
    CHECK(notes_unpack(S.brain_chord, nt) == 3 && !memcmp(nt, G, 3));
    pad_keys(AUX_BRAIN, F, 3, 1);
    run(L16 / 4);
    CHECK(notes_unpack(S.brain_chord, nt) == 3 && !memcmp(nt, G, 3) && count(E_ON, 0) == 3);
    pad_keys(AUX_BRAIN, F, 3, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    stop();
    /* a pad on the track that leads: the chord is all of it */
    reset();
    par[AUX_BRAIN][TP_E1] = 1;
    pad_keys(0, AM9, 5, 1);
    run(10);
    CHECK(notes_unpack(S.brain_chord, nt) == 5 && !memcmp(nt, AM9, 5));
    pad_keys(0, AM9, 5, 0);
    /* recorded: the conductor's step has it, the track that is heard nothing; a take that waits for a note starts with it,
     * all of it on step 1; an instrument's too */
    for (k = 0; k < 4; k++) {
        const int t = k & 1 ? 0 : AUX_BRAIN, wait = k >> 1;
        reset();
        par[AUX_BRAIN][TP_E4] = 1;
        P.pat[AUX_BRAIN][0].scale = TS_1;
        seq_rec(&S, wait ? 2 : 1);
        S.rec_target = (uint8_t)t;
        start();
        run(4 * L16);
        CHECK(S.rec_wait == wait);
        pad_keys(t, AM9, 5, 1);
        run(L16 / 2);
        CHECK(!S.rec_wait && count(E_ON, 0) == 5);
        pad_keys(t, AM9, 5, 0);
        run(L16);
        for (i = 0; i < 16; i++) {
            CHECK(i == (wait ? 0 : 4) ? same_notes(st(t, i), AM9, 5) : step_empty(st(t, i)));
            CHECK(!t || step_empty(st(0, i)));
        }
        CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) == 5);
        stop();
    }
    printf("ok %s\n", cur);
}

static void t_random_player(void)     /* the random player: the grid's active slots, the pool, the phrase knobs */
{
    cur = "random-player";
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;                          /* every step sounds */
    par[0][TP_P2] = par[0][TP_P3] = 0;            /* the phrase locked */
    par[0][TP_P4] = 0;              /* the step's own octave */
    par[0][TP_AP2] = 8;
    tp_len_set(&P.pat[0][0], 8);
    lane_pool_set(P.lane, 0, 0, 1u << 0);         /* C only */
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 8);                   /* no slot set: every step of the grid plays */
    for (int i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60);
    stop();
    /* active slots: only the steps set play (a step's note only marks it on) */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    tp_len_set(&P.pat[0][0], 8);
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    st(0, 1)->note[0] = 60;
    st(0, 1)->vel = 100;
    st(0, 4)->note[0] = 60;
    st(0, 4)->vel = 100;
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 2);
    stop();
    /* the phrase is the same in the next cycle: pitch and rhythm locked */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    tp_len_set(&P.pat[0][0], 8);
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    start();
    run(15 * L16 + 100);
    CHECK(count(E_ON, 0) == 16);
    for (int i = 0; i < 8; i++) {
        CHECK(on_n(i)->a == on_n(i + 8)->a);
        CHECK(on_n(i)->b == on_n(i + 8)->b);
    }
    stop();
    /* pitch 100 %: the next cycle's pitches move on */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_P2] = 127;
    par[0][TP_AP2] = 8;
    tp_len_set(&P.pat[0][0], 8);
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    start();
    run(15 * L16 + 100);
    {
        int moved = 0;
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < 8; i++)
            moved |= on_n(i)->a != on_n(i + 8)->a;
        CHECK(moved);
    }
    stop();
    /* note % 0: silence; octave range +1: two registers only */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 0;
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 0);
    stop();
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;
    par[0][TP_P4] = 0;                            /* 0/+1: two registers */
    par[0][TP_RUP] = 1;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(15 * L16 + 100);
    CHECK(count(E_ON, 0) == 16);
    for (int i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60 || on_n(i)->a == 72);
    stop();
    /* octave range, by the two knobs (down, up): 0/0 keeps the step's own; -1/+1 is three registers, both outer ones
     * heard; -1/0 only below; 0/+3 up to three above */
    for (int r = 0; r < 4; r++) {
        static const uint8_t DN[4] = {0, 1, 1, 0}, UP[4] = {0, 1, 0, 3};
        static const int LO[4] = {60, 48, 48, 60}, HI[4] = {60, 72, 60, 96};
        int seen_lo = 0, seen_hi = 0;
        reset();
        par[0][TP_PLAYER] = PL_RAND;
        par[0][TP_P1] = 127;
        par[0][TP_P4] = DN[r];
        par[0][TP_RUP] = UP[r];
        par[0][TP_AP2] = 16;                      /* a 16-step phrase: each step draws its own octave */
        lane_pool_set(P.lane, 0, 0, 1u << 0);
        start();
        run(15 * L16 + 100);
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < count(E_ON, 0); i++) {
            CHECK(on_n(i)->a >= LO[r] && on_n(i)->a <= HI[r] && on_n(i)->a % 12 == 0);
            seen_lo |= on_n(i)->a == LO[r];
            seen_hi |= on_n(i)->a == HI[r];
        }
        CHECK(seen_lo || r == 3);                 /* (0/+3: four registers, 16 draws: not every one need sound) */
        CHECK(seen_hi || r == 3);
        stop();
    }
    /* velocity and gate: scaled when their knobs ask, within their bands */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 16;
    par[0][TP_AP3] = 127;
    par[0][TP_AP4] = 127;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(15 * L16 + 100);
    {
        int varied = 0;
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < count(E_ON, 0); i++) {
            CHECK(on_n(i)->b >= 50 && on_n(i)->b <= 127);
            varied |= on_n(i)->b != 100;
        }
        CHECK(varied);
    }
    stop();
    /* a pulse over a random step repeats that note (it does not draw another) */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 0;                           /* one repeat */
    start();
    run(L16 + 100);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == on_n(1)->a);
    stop();
    /* the conductor still moves the generated pitches */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_BRAIN] = BM_DIATONIC;
    S.brain_key = 0;
    S.brain_scale = BS_MAJOR;
    S.brain_deg = 1;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(L16 / 2);
    CHECK(count(E_ON, 0) == 1 && on_n(0)->a == 62);   /* C, one scale degree along: D */
    stop();
    /* a step's own tonality option applies to its generated note, as to a written one: "ignore the progression"
     * (0) sits it out of the conductor, "transpose only" (1) moves it chromatically */
    for (int tv = 0; tv < 2; tv++) {
        reset();
        par[0][TP_PLAYER] = PL_RAND;
        par[0][TP_P4] = 0;
        par[0][TP_P1] = 127;
        par[0][TP_BRAIN] = BM_DIATONIC;
        S.brain_key = 0;
        S.brain_scale = BS_MAJOR;
        S.brain_deg = 1;
        lane_pool_set(P.lane, 0, 0, 1u << 0);
        note(0, 0, 60, 100);
        st(0, 0)->comp = SC_TONALITY;
        st(0, 0)->cval = (uint8_t)tv;
        start();
        run(L16 / 2);
        CHECK(count(E_ON, 0) == 1 && on_n(0)->a == (tv ? 62 : 60));   /* (C: ignored; +1 degree as 2 semitones) */
        stop();
    }
    printf("ok %s\n", cur);
}

static void t_hold_player(void)
{
    cur = "hold-player";
    reset();
    par[0][TP_PLAYER] = PL_HOLD;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 0);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    CHECK(count(E_ON, 0) == 2 && count(E_OFF, 0) == 1 && nth(E_OFF, 0, 0)->tag == on_n(0)->tag);
    stop();                           /* the transport stops: everything held goes */
    CHECK(count(E_OFF, 0) == 2);
    printf("ok %s\n", cur);
}

/* ------------------------------------------------------------ punch-in --- */
static void t_punch_keys(void)
{
    int k;
    cur = "punch-keys";
    CHECK(punch_of_key(0) == PX_MUTE && punch_of_key(1) == PX_WARBLE && punch_of_key(2) == PX_STUTTER &&
          punch_of_key(4) == PX_REPEAT && punch_of_key(6) == PX_ECHO && punch_of_key(7) == PX_BUILD &&
          punch_of_key(9) == PX_FLOOR && punch_of_key(11) == PX_JUMBLE);
    CHECK(punch_of_key(3) == PX_PAN && punch_of_key(5) == PX_OCTAVE && punch_of_key(8) == PX_CHOP &&
          punch_of_key(10) == PX_RING);
    CHECK(punch_of_key(12) == PX_MEL + PX_MUTE && punch_of_key(23) == PX_MEL + PX_JUMBLE);
    CHECK(punch_of_key(24) == -1 && punch_of_key(26) == -1 && punch_of_key(-1) == -1);
    for (k = 0; k < 24; k++)
        CHECK(punch_key_of(punch_of_key(k)) == k);
    CHECK(punch_key_of(12) == -1 && punch_key_of(15) == -1 && PX_VALID(27) && !PX_VALID(28) && !PX_VALID(12));
    CHECK(strcmp(PUNCH_NAME[PX_MUTE], "mute") == 0 && strcmp(PUNCH_NAME[PX_RING], "ring") == 0);
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    CHECK(punch_group_of(&S, 0) == 1 && punch_group_of(&S, 1) == 0);
    printf("ok %s\n", cur);
}

static void t_duck(void)
{
    int i;
    cur = "duck";
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    for (i = 0; i < 16; i++) {
        note(0, i, 60, 100);
        note(1, i, 1, 100);
        note(2, i, 60, 100);
    }
    start();
    run(10);
    seq_punch_key(&S, PX_MEL + PX_MUTE, 1, -1);     /* the melodic group: the drums go on */
    run(2 * L16);
    CHECK(count(E_ON, 0) == 1 && count(E_DRUM, 1) == 3);
    CHECK(count(E_PUNCH, -1) == 1 && nth(E_PUNCH, -1, 0)->a == 0 && nth(E_PUNCH, -1, 0)->b == (1 << PX_MUTE));
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_MUTE) && seq_punch_mask(&S, 1) == 0);
    seq_punch_key(&S, PX_MEL + PX_MUTE, 0, -1);
    seq_punch_key(&S, PX_MUTE, 1, -1);              /* the percussive group */
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 2 && count(E_DRUM, 1) == 0 && nth(E_PUNCH, -1, 0)->a == 1 && nth(E_PUNCH, -1, 0)->b == 0);
    seq_punch_key(&S, PX_MUTE, 0, -1);
    /* aimed at one track: the lower octave's bit on a synth track reaches that track only */
    seq_punch_key(&S, PX_MUTE, 1, 0);
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 0 && count(E_ON, 2) == 2 && count(E_DRUM, 1) == 2);
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_MUTE) && seq_punch_mask(&S, 2) == 0);
    seq_punch_key(&S, PX_MUTE, 0, 0);
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 2);
    /* the keys play through it: a held key on a ducked track is silent, the hold player too */
    seq_punch_key(&S, PX_MEL + PX_MUTE, 1, -1);
    run(10);
    stop();
    printf("ok %s\n", cur);
}

static void t_loops(void)
{
    int i;
    cur = "loops";
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    start();
    run(5 * L16 + 10);                /* on step 6 (index 5): loop 1 repeats steps 6 and 7 */
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, -1);
    run(6 * L16);
    CHECK(on_n(6)->a == 66 && on_n(7)->a == 65 && on_n(8)->a == 66 && on_n(9)->a == 65 && on_n(10)->a == 66);
    CHECK(near(on_n(7)->t, 7 * L16 + 3, 2));
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, -1);
    run(2 * L16);
    CHECK(on_n(12)->a == 72 && on_n(13)->a == 73);   /* released after the loop's step at 12: on at the grid's steps 13, 14 */
    /* loop 2: a beat */
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    start();
    run(5 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_REPEAT, 1, -1);
    run(8 * L16);
    CHECK(on_n(6)->a == 66 && on_n(7)->a == 67 && on_n(8)->a == 68 && on_n(9)->a == 65 && on_n(10)->a == 66 &&
          on_n(13)->a == 65);
    seq_punch_key(&S, PX_MEL + PX_REPEAT, 0, -1);
    /* a drum track loops the same way, with the span in its own steps (scale 1/2: four steps) */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    P.pat[0][0].scale = TS_HALF;
    for (i = 0; i < 16; i++)
        note(0, i, 1 + i % 11, 100);
    start();
    run(4 * L16 + 10);                /* step 9 (index 8) */
    seq_punch_key(&S, PX_STUTTER, 1, -1);
    run(4 * L16);
    CHECK(nth(E_DRUM, 0, 9)->a == 9 && nth(E_DRUM, 0, 12)->a == 8 && nth(E_DRUM, 0, 16)->a == 8);
    printf("ok %s\n", cur);
}

static int last_step(int trk)
{
    int i;
    for (i = nev - 1; i >= 0; i--)
        if (ev[i].kind == E_STEP && ev[i].trk == trk)
            return ev[i].a;
    return -1;
}
/* a loop throw let go: the track goes on at the step it would be at had it never looped (a track beside it, with the
 * same pattern, shows where), and its passes count on from there (conditions, weaves) */
static void t_loop_release(void)
{
    static const int fxs[3] = {PX_STUTTER, PX_REPEAT, PX_ECHO};
    static const struct { int len, scale; } cfg[4] = {{16, TS_1}, {12, TS_1}, {16, TS_2}, {20, TS_HALF}};
    int c, f, h, r, i;
    cur = "loop release";
    for (c = 0; c < 4; c++)
        for (f = 0; f < 3; f++)
            for (h = 0; h < 5; h++) {
                uint32_t punch_at = (uint32_t)(3 * c + 5) * L16 + 10u, hold = (uint32_t)(5 + 2 * h) * L16 / 2u + 40u * (uint32_t)h;
                reset();
                for (i = 0; i < 2; i++) {
                    tp_len_set(&P.pat[i][0], cfg[c].len);
                    P.pat[i][0].scale = (uint8_t)cfg[c].scale;
                }
                start();
                run_to(punch_at);
                seq_punch_key(&S, PX_MEL + fxs[f], 1, 0);
                run(hold);
                seq_punch_key(&S, PX_MEL + fxs[f], 0, 0);
                run(2u * L16 + 100u);          /* (it steps on its own grid from the next step: from there it agrees) */
                for (r = 0; r < 12; r++) {
                    run(L16 / 3u + 7u);
                    if (last_step(0) != last_step(1) || S.t[0].pass != S.t[1].pass) {
                        printf("cfg %d fx %d hold %d at %d: steps %d / %d, pass %d / %d\n", c, f, h, r, last_step(0),
                               last_step(1), S.t[0].pass, S.t[1].pass);
                        fail("a released loop is out of step");
                    }
                }
            }
    {                                             /* LOOP THROWS "drift": it goes on from where the loop left it */
        int apart = 0;
        reset();
        S.loop_free = 1;
        for (i = 0; i < 2; i++)
            tp_len_set(&P.pat[i][0], 16);
        start();
        run_to(5u * L16 + 10u);
        seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, 0);
        run(5u * L16 + L16 / 2u);
        seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, 0);
        run(2u * L16 + 100u);
        for (r = 0; r < 12; r++) {
            run(L16 / 3u + 7u);
            apart |= last_step(0) != last_step(1);
        }
        CHECK(apart);
    }
    printf("ok %s\n", cur);
}

/* the same on an external clock (120 BPM, a block of 256 at a time): the track steps on its ticks, and comes back in
 * step after the loop all the same, on a drum track too */
static double xat;
static void xrun(uint32_t n)
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u, end = now + b;
        for (; xat <= end; xat += 44100.0 * 60.0 / (120.0 * 24.0)) {
            if ((uint32_t)xat > now)
                run((uint32_t)xat - now);
            seq_ext_clock(&S);
        }
        run(end - now);
        n -= b;
    }
}
static void t_loop_release_ext(void)
{
    static const int fxs[3] = {PX_STUTTER, PX_REPEAT, PX_ECHO};
    static const struct { int len, scale; } cfg[4] = {{16, TS_1}, {12, TS_1}, {16, TS_2}, {20, TS_HALF}};
    int c, k, f, h, r, i;
    cur = "loop release ext";
    for (c = 0; c < 4; c++)
        for (k = 0; k < 2; k++)       /* (melodic, kit) */
            for (f = 0; f < 3; f++)
                for (h = 0; h < 5; h++) {
                    int fx = (k ? 0 : PX_MEL) + fxs[f];
                    reset();
                    S.clock = SEQ_CLK_RECEIVE;
                    xat = 0;
                    for (i = 0; i < 2; i++) {
                        tp_len_set(&P.pat[i][0], cfg[c].len);
                        P.pat[i][0].scale = (uint8_t)cfg[c].scale;
                        if (k)
                            par[i][TP_ENGINE] = EG_DRUMLINE;
                    }
                    for (i = 0; k && i < 16; i++) {
                        note(0, i, 1 + i % 11, 100);
                        note(1, i, 1 + i % 11, 100);
                    }
                    xrun(2000);
                    seq_start(&S, 1);
                    xrun((uint32_t)(3 * c + 5) * L16 + 10u);
                    seq_punch_key(&S, fx, 1, 0);
                    xrun((uint32_t)(5 + 2 * h) * L16 / 2u + 40u * (uint32_t)h);
                    seq_punch_key(&S, fx, 0, 0);
                    xrun(2u * L16 + 100u);
                    for (r = 0; r < 12; r++) {
                        xrun(L16 / 3u + 7u);
                        if (last_step(0) != last_step(1) || S.t[0].pass != S.t[1].pass) {
                            printf("cfg %d kit %d fx %d hold %d at %d: steps %d / %d, pass %d / %d\n", c, k, f, h, r,
                                   last_step(0), last_step(1), S.t[0].pass, S.t[1].pass);
                            fail("a released loop is out of step on an external clock");
                        }
                    }
                }
    printf("ok %s\n", cur);
}

static void t_echo(void)
{
    cur = "echo";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(10);
    seq_punch_key(&S, PX_MEL + PX_ECHO, 1, -1);     /* steps 1 and 2 repeat, each pass 70 % as loud */
    run(6 * L16);
    CHECK(count(E_ON, 0) >= 6 && on_n(0)->b == 100 && on_n(1)->b == 100 && on_n(2)->b == 69 && on_n(3)->b == 69);
    CHECK(on_n(4)->b == 48 && on_n(5)->b == 48 && on_n(6)->b == 33);
    seq_punch_key(&S, PX_MEL + PX_ECHO, 0, -1);
    nev = 0;
    run(17 * L16);
    CHECK(count(E_ON, 0) >= 2 && on_n(0)->b == 100 && on_n(0)->a == 60 && on_n(1)->a == 62);   /* the grid's step 1 again, at full velocity */
    /* drums too */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 100);
    seq_punch_key(&S, PX_ECHO, 1, -1);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_DRUM, 0) == 3 && nth(E_DRUM, 0, 0)->b == 100 && nth(E_DRUM, 0, 1)->b == 69 &&
          nth(E_DRUM, 0, 2)->b == 48);
    printf("ok %s\n", cur);
}

static void t_fills(void)
{
    int i, kicks = 0, snares = 0, hats = 0;
    cur = "fills";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 5, 100);               /* the pattern's own hits are replaced while the fill runs */
    seq_punch_key(&S, PX_BUILD, 1, -1);
    start();
    run(16 * L16);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM) {
            kicks += ev[i].a == 0;
            snares += ev[i].a == 1;
            hats += ev[i].a == 2;
        }
    CHECK(count(E_DRUM, 0) == 12 && snares == 12 && kicks == 0);
    CHECK(near(nth(E_DRUM, 0, 1)->t, 2 * L16 + 1, 2) && near(nth(E_DRUM, 0, 4)->t, 8 * L16 + 4, 2) &&
          near(nth(E_DRUM, 0, 5)->t, 9 * L16 + 4, 2) && nth(E_DRUM, 0, 5)->b == 110);
    seq_punch_key(&S, PX_BUILD, 0, -1);
    nev = 0;
    run(16 * L16);
    CHECK(count(E_DRUM, 0) == 1 && nth(E_DRUM, 0, 0)->a == 4);
    /* fill 2: a kick on the beats, hats in sixteenths */
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    nev = 0;
    run(16 * L16);
    kicks = snares = hats = 0;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM) {
            kicks += ev[i].a == 0;
            snares += ev[i].a == 1;
            hats += ev[i].a == 2;
        }
    CHECK(kicks == 4 && hats == 16 && snares == 0);
    seq_punch_key(&S, PX_FLOOR, 0, -1);
    /* the random fill: sounds 1..3 on most sixteenths */
    seq_punch_key(&S, PX_JUMBLE, 1, -1);
    nev = 0;
    run(32 * L16);
    CHECK(count(E_DRUM, 0) > 12 && count(E_DRUM, 0) < 32);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM)
            CHECK(ev[i].a <= 2 && ev[i].b >= 70 && ev[i].b <= 110);
    seq_punch_key(&S, PX_JUMBLE, 0, -1);
    /* a synth track: its pattern's notes (60 67 64, distinct and sorted: 60 64 67) in a new rhythm */
    reset();
    note(0, 0, 60, 100);
    note(0, 2, 67, 100);
    note(0, 4, 64, 100);
    note(0, 6, 60, 100);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, -1);
    start();
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 8 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60 &&
          near(on_n(1)->t, L16, 1) && near(nth(E_OFF, 0, 0)->t, L16 / 2, 1));
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_FLOOR, 1, -1);
    nev = 0;
    run(8 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 60 && on_n(4)->a == 67);
    seq_punch_key(&S, PX_MEL + PX_FLOOR, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_JUMBLE, 1, -1);
    nev = 0;
    run(32 * L16);
    CHECK(count(E_ON, 0) > 12 && count(E_ON, 0) < 32);
    for (i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60 || on_n(i)->a == 64 || on_n(i)->a == 67);
    seq_punch_key(&S, PX_MEL + PX_JUMBLE, 0, -1);
    /* the fill's notes go through the brain of a routed track, and pitch takes them down an octave */
    par[0][TP_BRAIN] = 1;
    seq_brain_key(&S, 62, 1);         /* +1 degree */
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    nev = 0;
    run(3 * L16);
    CHECK(on_n(0)->a == 62 - 12 && on_n(1)->a == 65 - 12 && on_n(2)->a == 69 - 12);
    printf("ok %s\n", cur);
}

/* a slice track is percussive for the throws: the drums' octave of keys, the drum fills on its own slices (the
 * downbeat's for the kick, the backbeat's for the snare, an off-beat's for the hat), its notes kept under the
 * octave throw (the engine raises its pitch); a sample track stays melodic */
static void t_slice_throws(void)
{
    int i, k = 0, sn = 0, h = 0;
    cur = "slice-throws";
    reset();
    par[0][TP_ENGINE] = EG_SLICE;
    par[1][TP_ENGINE] = EG_SAMPLE;
    for (i = 0; i < 8; i++)
        note(0, 2 * i, 60 + i, 100);  /* a break's eight slices in eighths */
    note(1, 0, 60, 100);
    CHECK(punch_group_of(&S, 0) == 0 && punch_group_of(&S, 1) == 1);
    seq_punch_key(&S, PX_OCTAVE, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    start();
    run(10);
    CHECK(on_n(0)->a == 60 && nth(E_ON, 1, 0)->a == 48);   /* the slice's note stays, the sample's goes down */
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_OCTAVE) && seq_punch_mask(&S, 1) == (1u << PX_OCTAVE));
    seq_punch_key(&S, PX_OCTAVE, 0, -1);
    run(10);
    CHECK(seq_punch_mask(&S, 0) == 0);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 0, -1);
    stop();
    /* build: the snare's slice (the backbeat's, 62) in eighths, then sixteenths */
    seq_punch_key(&S, PX_BUILD, 1, -1);
    nev = 0;
    start();
    run(16 * L16);
    CHECK(count(E_ON, 0) == 12 && count(E_ON, 1) == 1);
    for (i = 0; i < 12; i++)
        CHECK(on_n(i)->a == 62);
    CHECK(near(off_of(on_n(0))->t - on_n(0)->t, L16 / 2, 1));
    seq_punch_key(&S, PX_BUILD, 0, -1);
    /* floor: the kick's slice (60) on the beats, the hat's (61) on the other sixteenths */
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    nev = 0;
    run(16 * L16);
    for (i = 0; i < count(E_ON, 0); i++) {
        k += on_n(i)->a == 60;
        h += on_n(i)->a == 61;
        sn += on_n(i)->a == 62;
    }
    CHECK(k == 4 && h == 12 && sn == 0 && count(E_ON, 0) == 16);
    seq_punch_key(&S, PX_FLOOR, 0, -1);
    /* jumble: the three slices */
    seq_punch_key(&S, PX_JUMBLE, 1, -1);
    nev = 0;
    run(32 * L16);
    CHECK(count(E_ON, 0) > 12 && count(E_ON, 0) < 32);
    for (i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a >= 60 && on_n(i)->a <= 62);
    seq_punch_key(&S, PX_JUMBLE, 0, -1);
    /* the melodic group's build leaves it alone; a live throw aimed at it (an upper key from its page) is its own */
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, -1);
    nev = 0;
    run(16 * L16);
    CHECK(count(E_ON, 0) == 8 && on_n(1)->a == 61);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, 0);
    nev = 0;
    run(16 * L16);
    CHECK(count(E_ON, 0) == 12 && on_n(0)->a == 62);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, 0);
    /* an empty slice pattern's fills are silent */
    stop();
    reset();
    par[0][TP_ENGINE] = EG_SLICE;
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    start();
    run(16 * L16);
    CHECK(count(E_ON, 0) == 0);
    printf("ok %s\n", cur);
}

/* drum offs: the gated and loop play modes end with the step's length, the key's release, or stop */
static void t_drum_off(void)
{
    cur = "drum-off";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 3, 100);               /* the pattern's 50 %: half a step */
    note(0, 4, 1, 100);
    st(0, 4)->len = 8;                /* two steps */
    note(0, 8, 2, 100);
    st(0, 8)->comp = SC_MULTIPLY;
    st(0, 8)->cval = 1;               /* two hits: each a half step */
    start();
    run(10 * L16);
    CHECK(count(E_DOFF, 0) == 4);
    CHECK(nth(E_DOFF, 0, 0)->a == 2 && near(nth(E_DOFF, 0, 0)->t, L16 / 2, 1));
    CHECK(nth(E_DOFF, 0, 1)->a == 0 && near(nth(E_DOFF, 0, 1)->t, 6 * L16 + 3, 2));
    CHECK(nth(E_DOFF, 0, 2)->a == 1 && near(nth(E_DOFF, 0, 2)->t, 8 * L16 + L16 / 2 + 4, 2) &&
          nth(E_DOFF, 0, 3)->a == 1 && near(nth(E_DOFF, 0, 3)->t, 9 * L16 + 4, 2));
    /* a key holds its sound until released; stop lets go of what is down */
    nev = 0;
    seq_key(&S, 0, 5, 1, 100);
    run(3 * L16);
    CHECK(count(E_DRUM, 0) == 1 && count(E_DOFF, 0) == 0);
    seq_key(&S, 0, 5, 0, 0);
    run(10);
    CHECK(count(E_DOFF, 0) == 1 && nth(E_DOFF, 0, 0)->a == 4);
    seq_key(&S, 0, 7, 1, 100);
    seq_key(&S, 0, 8, 1, 100);
    run(10);
    nev = 0;
    stop();
    CHECK(count(E_DOFF, 0) == 2 && nth(E_DOFF, 0, 0)->a == 6 && nth(E_DOFF, 0, 1)->a == 7);
    /* fills get offs too: a hat every sixteenth, off half a sixteenth later */
    nev = 0;
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    start();
    run(2 * L16);
    CHECK(count(E_DOFF, 0) >= 3 && nth(E_DOFF, 0, 0)->a == 0 && near(nth(E_DOFF, 0, 1)->t, L16 / 2, 1));
    printf("ok %s\n", cur);
}

static void t_pitch_short_long(void)
{
    cur = "pitch-short-long";
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 60, 100);
    note(1, 0, 3, 100);
    seq_punch_key(&S, PX_OCTAVE, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    start();
    run(10);
    CHECK(on_n(0)->a == 48 && nth(E_DRUM, 1, 0)->c == 12);   /* synths down, drums up */
    seq_punch_key(&S, PX_OCTAVE, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 0, -1);
    seq_punch_key(&S, PX_CHOP, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_CHOP, 1, -1);
    nev = 0;
    run_to(16 * L16 + 20);
    run(L16);
    CHECK(on_n(0)->a == 60 && near(off_of(on_n(0))->t - on_n(0)->t, L16 / 4, 2));   /* a quarter step */
    CHECK((nth(E_DRUM, 1, 0)->tag & 1u) == 1u && nth(E_DRUM, 1, 0)->c == 0);
    seq_punch_key(&S, PX_CHOP, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_CHOP, 0, -1);
    seq_punch_key(&S, PX_RING, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_RING, 1, -1);
    nev = 0;
    run_to(32 * L16 + 20);
    run(3 * L16);
    CHECK(near(off_of(on_n(0))->t - on_n(0)->t, 2 * L16, 2));                        /* two steps */
    CHECK((nth(E_DRUM, 1, 0)->tag & 2u) == 2u);
    /* filter / vibrato and stereo only reach the engine's masks */
    seq_punch_key(&S, PX_WARBLE, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_PAN, 1, -1);
    run(10);
    CHECK(nth(E_PUNCH, -1, count(E_PUNCH, -1) - 1)->a == ((1 << PX_RING) | (1 << PX_WARBLE)) &&
          nth(E_PUNCH, -1, count(E_PUNCH, -1) - 1)->b == ((1 << PX_RING) | (1 << PX_PAN)));
    printf("ok %s\n", cur);
}

/* sequenced punch-ins, and recording held punch keys into the PUNCH track */
/* a muted track's steps: nothing plays, each would-be hit goes to the sink's ghost (the master's pump) at the
 * step's velocity; a playing track sends none */
static void t_kit11(void)            /* a kit step holds all eleven sounds, and plays them in key order */
{
    cur = "kit11";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    for (int k = 1; k <= NDRUM; k++)
        note(0, 0, k, 100);
    CHECK(kit_mask(st(0, 0)) == KIT_ALL && !step_empty(st(0, 0)) && kit_first(st(0, 0)) == 1);
    start();
    run(10);
    CHECK(count(E_DRUM, 0) == NDRUM && nth(E_DRUM, 0, 0)->a == 0 && nth(E_DRUM, 0, NDRUM - 1)->a == NDRUM - 1);
    stop();
    kit_toggle(st(0, 0), 11);
    CHECK(!kit_has(st(0, 0), 11) && kit_has(st(0, 0), 10) && st(0, 0)->note[2] == 0 && st(0, 0)->note[3] == 0);
    {                                             /* a sound's own velocity (LANE_VEL0 + k): the snare at 50, the rest
                                                   * the step's 100; the scene's kit mutes: the hat silent */
        int ln = lane_alloc(P.lane, 0, 0, (int)(LANE_VEL0 + 1u), 0);
        P.lane[ln].val[0] = 50;
        S.kmute[0] = 1u << 2;
        nev = 0;
        start();
        run(10);
        CHECK(count(E_DRUM, 0) == NDRUM - 2 && nth(E_DRUM, 0, 0)->a == 0 && nth(E_DRUM, 0, 0)->b == 100);
        CHECK(nth(E_DRUM, 0, 1)->a == 1 && nth(E_DRUM, 0, 1)->b == 50 && nth(E_DRUM, 0, 2)->a == 3);
        stop();
        S.kmute[0] = 0;
    }
    {                                             /* a sound's own pitch (LANE_TUNE0 + k): the snare 5 down, the rest
                                                   * the step's 3 up (fm1-loom#43) */
        int ln = lane_alloc(P.lane, 0, 0, (int)LANE_TUNE, 0), lo = lane_alloc(P.lane, 0, 0, (int)(LANE_TUNE0 + 1u), 0);
        P.lane[ln].val[0] = TUNE_0 + 3;
        P.lane[lo].val[0] = TUNE_0 - 5;
        nev = 0;
        start();
        run(10);
        CHECK(nth(E_DRUM, 0, 0)->a == 0 && nth(E_DRUM, 0, 0)->c == 3);
        CHECK(nth(E_DRUM, 0, 1)->a == 1 && nth(E_DRUM, 0, 1)->c == -5);
        CHECK(nth(E_DRUM, 0, 2)->a == 2 && nth(E_DRUM, 0, 2)->c == 3);
        stop();
    }
    printf("ok %s\n", cur);
}

static void t_weave_live(void)        /* the sequencer weaves live: T1's P1 with T2's P1 by rhythm, and back */
{
    cur = "weave-live";
    reset();
    note(0, 0, 60, 100);                          /* T1: hits on 1 and 3 */
    note(0, 2, 60, 100);
    note(1, 1, 72, 100);                          /* T2 (the one woven in): 72 then 74 */
    note(1, 5, 74, 100);
    S.mute = 1u << 1;                             /* (T2 itself silent) */
    S.wv_from[0] = 2;                             /* T1 weaves with T2's P1, by rhythm */
    S.wv_pat[0] = 0;
    S.wv_rule[0] = WV_RHYTHM;
    S.wv_live = 1u;
    start();
    run(4 * L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == 72 && nth(E_ON, 0, 1)->a == 74);
    stop();
    S.wv_live = 0;                                /* let go: its own notes */
    nev = 0;
    start();
    run(4 * L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == 60);
    stop();
    printf("ok %s\n", cur);
}

static void t_ghost(void)
{
    cur = "ghost";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 120);                           /* the kick (sound 0) */
    note(0, 4, 2, 90);                            /* snare and kick */
    note(0, 4, 1, 90);
    note(1, 0, 60, 70);                           /* a melodic chord on track 2 */
    st(1, 0)->note[1] = 64;
    S.mute = 3;
    start();
    run(6 * L16);
    CHECK(count(E_DRUM, 0) == 0 && count(E_ON, 1) == 0);
    CHECK(count(E_GHOST, 0) == 3 && nth(E_GHOST, 0, 0)->a == 0 && nth(E_GHOST, 0, 0)->b == 120);
    CHECK(nth(E_GHOST, 0, 1)->a == 0 && nth(E_GHOST, 0, 2)->a == 1 && nth(E_GHOST, 0, 2)->b == 90);   /* by key */
    CHECK(near(nth(E_GHOST, 0, 1)->t, 4 * L16 + 2, 3));
    CHECK(count(E_GHOST, 1) == 1 && nth(E_GHOST, 1, 0)->a == -1 && nth(E_GHOST, 1, 0)->b == 70);
    stop();
    S.mute = 0;
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_GHOST, -1) == 0 && count(E_DRUM, 0) == 3 && count(E_ON, 1) == 2);
    /* a mute throw (the punch track's) ghosts too */
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->note[0] = 1 + PX_MEL + PX_MUTE;
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->vel = 100;
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->len = 4;
    start();
    run(2 * L16 + 100);
    CHECK(count(E_ON, 0) == 1 && count(E_GHOST, 0) == 1);
    printf("ok %s\n", cur);
}

static void t_punch_seq(void)
{
    cur = "punch-seq";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    note(0, 2, 60, 100);
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->note[0] = 1 + PX_MEL + PX_MUTE;   /* the melodic duck on step 2, a step long */
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->vel = 100;
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->len = 4;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 2 && near(on_n(1)->t, 2 * L16 + 1, 2));
    CHECK(nth(E_PUNCH, -1, 0) && nth(E_PUNCH, -1, 0)->b == (1 << PX_MUTE) && nth(E_PUNCH, -1, 1)->b == 0);
    /* an invalid value (an idle bit) does nothing */
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->note[0] = 1 + 13;
    stop();
    nev = 0;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && count(E_PUNCH, -1) == 0);
    /* recording: a punch key held two steps lands on the step it started with that length */
    reset();
    S.rec = 1;
    start();
    run(4 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, -1);
    run(2 * L16);
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, -1);
    run(10);
    CHECK(pat_st(&P, &P.pat[AUX_PUNCH][0], 4)->note[0] == 1 + PX_MEL + PX_STUTTER && pat_st(&P, &P.pat[AUX_PUNCH][0], 4)->len == 8);
    /* a per-track one records the same way, in the track's octave */
    par[1][TP_ENGINE] = EG_DRUMLINE;
    run_to(8 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, 1);     /* aimed at the drum track: the percussive bit */
    run(L16);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, 1);
    run(10);
    CHECK(pat_st(&P, &P.pat[AUX_PUNCH][0], 8)->note[0] == 1 + PX_BUILD && pat_st(&P, &P.pat[AUX_PUNCH][0], 8)->len == 4);
    printf("ok %s\n", cur);
}

static void t_record(void)
{
    cur = "record";
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);                /* 60 % into step 1: nearer step 2 */
    seq_key(&S, 0, 60, 1, 99);
    CHECK(seq_rec_pos(&S, 0) == 1);
    run(L16 * 5 / 10);                /* held for half a step: a quarter-step pair */
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->vel == 99 && st(0, 1)->nudge == 0 && st(0, 1)->len == 2);
    /* overdub: a second note on the same step, the next pass (60 % into step 1 again) */
    run_to(16 * L16 + L16 * 6 / 10);
    seq_key(&S, 0, 64, 1, 80);
    run(10);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->note[1] == 64);
    /* quant 0 keeps the timing as a nudge */
    P.pat[0][0].quant = 0;
    run_to(32 * L16 + L16 + L16 * 3 / 10);   /* 30 % into step 2 (index 1) */
    seq_key(&S, 0, 67, 1, 80);
    run(10);
    CHECK(st(0, 1)->note[2] == 67);
    run_to(32 * L16 + 2 * L16 + L16 * 3 / 10);
    seq_key(&S, 0, 62, 1, 80);        /* 30 % into step 3: a fresh step, nudged +7 ticks */
    run(10);
    CHECK(st(0, 2)->note[0] == 62 && st(0, 2)->nudge == 7);
    /* a knob while recording: a lock on the playing step */
    seq_rec_knob(&S, 0, TP_RES, 77);
    CHECK(lane_find(P.lane, 0, 0, TP_RES, 0) >= 0 && P.lane[lane_find(P.lane, 0, 0, TP_RES, 0)].val[2] == 77);
    /* step record */
    stop();
    CHECK(seq_step_rec(&S, 0, 5, 72, 100) == 1 && st(0, 5)->note[0] == 72);
    CHECK(seq_step_rec(&S, 0, 5, 72, 100) == 0 && seq_step_rec(&S, 0, 5, 76, 100) == 1 && st(0, 5)->note[1] == 76);
    /* a step held + keys: the notes toggled */
    {
        static const uint8_t add[2] = {72, 79};
        CHECK(seq_step_add_notes(&S, 0, 5, add, 2, 90) == 2 && st(0, 5)->note[0] == 76 && st(0, 5)->note[1] == 79 &&
              st(0, 5)->vel == 90);
        CHECK(seq_step_add_notes(&S, 0, 9, add, 2, 0) == 2 && st(0, 9)->note[0] == 72 && st(0, 9)->vel == 100);
    }
    /* momentary: rec goes off while a key is held: its length is still written */
    reset();
    start();
    run(L16 * 2);
    seq_rec(&S, 1);
    seq_key(&S, 0, 60, 1, 100);
    run(L16 / 2);
    seq_rec(&S, 0);
    run(L16 / 2);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    seq_key(&S, 0, 64, 1, 100);       /* rec is off: not recorded */
    run(10);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    CHECK(st(0, 2)->note[0] == 60 && st(0, 2)->len == 4 && st(0, 2)->note[1] == 0 && st(0, 3)->note[0] == 0);
    /* the sustain pedal (MIDI CC 64): a key let go while it is down keeps its note, and its recorded length runs on,
     * till the pedal comes up */
    reset();
    start();
    run(L16 * 2);
    seq_rec(&S, 1);
    seq_pedal(&S, 0, 1);
    seq_key_midi(&S, 0, 60, 1, 100);
    run(L16 / 2);
    seq_key_midi(&S, 0, 60, 0, 0);
    run(L16 * 3 / 2);
    CHECK(count(E_OFF, 0) == 0);
    seq_pedal(&S, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 1 && st(0, 2)->note[0] == 60 && st(0, 2)->len == step_len_code(8));
    seq_rec(&S, 0);
    /* a key still down when the pedal comes up sounds on; let go after, it ends then */
    reset();
    seq_pedal(&S, 0, 1);
    seq_key_midi(&S, 0, 60, 1, 100);
    seq_key_midi(&S, 0, 64, 1, 100);
    seq_key_midi(&S, 0, 60, 0, 0);
    run(100);
    seq_pedal(&S, 0, 0);
    run(100);
    CHECK(count(E_ON, 0) == 2 && count(E_OFF, 0) == 1);
    seq_key_midi(&S, 0, 64, 0, 0);
    run(100);
    CHECK(count(E_OFF, 0) == 2);
    /* an arp's keys let go under the pedal play on, and stop when it comes up */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 5;
    start();
    seq_pedal(&S, 0, 1);
    seq_key_midi(&S, 0, 60, 1, 100);
    seq_key_midi(&S, 0, 64, 1, 100);
    run(L16);
    seq_key_midi(&S, 0, 60, 0, 0);
    seq_key_midi(&S, 0, 64, 0, 0);
    nev = 0;
    run(4 * L16);
    CHECK(count(E_ON, 0) >= 3);
    seq_pedal(&S, 0, 0);
    run(L16);
    nev = 0;
    run(4 * L16);
    CHECK(count(E_ON, 0) == 0);
    printf("ok %s\n", cur);
}

/* live recording the OP-XY way: the transport waits for the first key, which lands on step 1 */
static void t_rec_wait(void)
{
    cur = "rec-wait";
    reset();
    note(1, 0, 67, 100);
    seq_rec(&S, 2);
    start();
    run(3 * L16);
    CHECK(S.playing && S.rec_wait && count(E_ON, -1) == 0 && count(E_STEP, -1) == 0);
    seq_key(&S, 0, 60, 1, 100);
    run(L16 / 2);
    CHECK(S.rec_wait == 0 && count(E_ON, 0) == 1 && on_n(0)->tag == (0x100u | 60u));   /* the key itself, once */
    CHECK(count(E_ON, 1) == 1 && near(nth(E_ON, 1, 0)->t, 3 * L16 + 1, 2));            /* the others start now */
    CHECK(st(0, 0)->note[0] == 60 && st(0, 0)->vel == 100 && st(0, 0)->nudge == 0);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(st(0, 0)->len == 2);
    run_to(3 * L16 + 1 + 16 * L16);  /* the next pass plays the recorded note */
    run(10);
    CHECK(count(E_ON, 0) == 2 && on_n(1)->a == 60 && (on_n(1)->tag & 0x10000u));
    /* a drum key the same way, with the metronome silent while waiting */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.metronome = 2;
    seq_rec(&S, 2);
    start();
    run(2 * L16);
    CHECK(count(E_METRO, -1) == 0);
    seq_key(&S, 0, 3, 1, 100);
    run(10);
    CHECK(count(E_DRUM, 0) == 1 && count(E_METRO, -1) == 1 && kit_mask(st(0, 0)) == 1u << 2);   /* the hat (sound 3) */
    /* seq_rec(2) while playing is a plain rec */
    stop();
    seq_rec(&S, 0);
    start();
    seq_rec(&S, 2);
    run(L16);
    CHECK(S.rec == 1 && S.rec_wait == 0 && count(E_STEP, 0) >= 1);
    printf("ok %s\n", cur);
}

/* a note played just before a step lands on that step: heard once (the key), not again when the step comes */
static void t_rec_early(void)
{
    cur = "rec-early";
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);                /* 60 % into step 1: nearer step 2 */
    seq_key(&S, 0, 60, 1, 99);
    run(L16 * 5 / 10);
    seq_key(&S, 0, 60, 0, 0);
    run(L16 * 2);
    CHECK(st(0, 1)->note[0] == 60);
    CHECK(count(E_ON, 0) == 1);       /* the key's own sound only */
    /* a chord of two early keys, and a kit's two sounds */
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 64, 1, 99);
    run(L16);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(L16 * 2);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->note[1] == 64 && count(E_ON, 0) == 2);
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 1, 1, 99);
    seq_key(&S, 0, 3, 1, 99);
    run(L16 * 3);
    CHECK(kit_mask(st(0, 1)) == 5u && count(E_DRUM, 0) == 2);
    /* the recorded step does sound on the next pass, and a note on the current step still records late */
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + 2 * L16);
    CHECK(count(E_ON, 0) == 2);
    printf("ok %s\n", cur);
}

/* a drum's own length (LANE_DLEN): it goes round its own steps while the pattern goes round its own. The hits of sound
 * (1..) in order, as the steps they sounded in */
static int hit_steps(int sound, int *out, int max)
{
    int n = 0;
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].trk == 0 && ev[i].a == sound - 1 && n < max)
            out[n++] = (int)((ev[i].t + L16 / 2) / L16);
    return n;
}
static void dlen(int sound, int len)
{
    int k = lane_alloc(P.lane, 0, 0, LANE_DLEN, 0);
    P.lane[k].val[sound - 1] = (uint8_t)(len ? len : (int)LOCK_NONE);
}
static void kit16(void)
{
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    for (int i = 0; i < 16; i += 4)
        note(0, i, 1, 100);                          /* a kick a beat */
    note(0, 0, 3, 100);                              /* a hat on step 1 */
}
#define HITS(sound, ...) do { static const int W[] = {__VA_ARGS__}; int g[64], n_ = hit_steps(sound, g, 64);      \
        if (n_ != (int)(sizeof W / sizeof W[0])) { printf("line %d:", __LINE__); for (int i_ = 0; i_ < n_; i_++) printf(" %d", g[i_]); puts(""); } CHECK(n_ == (int)(sizeof W / sizeof W[0]));                                                               \
        for (int i_ = 0; i_ < n_; i_++) CHECK(g[i_] == W[i_]); } while (0)
static void t_drum_len(void)
{
    cur = "drum-len";
    kit16();                          /* the hat 12 steps, the kick the pattern's */
    dlen(3, 12);
    start();
    run(48 * L16 - 200);
    HITS(3, 0, 12, 24, 36);
    HITS(1, 0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44);
    kit16();                          /* the user's: the kick set to 16, the pattern made 17: the kick stays at 16 and the hat
                                       * (the pattern's) comes round after 17 */
    dlen(1, 16);
    tp_len_set(&P.pat[0][0], 17);
    start();
    run(34 * L16 - 200);
    HITS(1, 0, 4, 8, 12, 16, 20, 24, 28, 32);
    HITS(3, 0, 17);
    kit16();                          /* longer than the pattern: the pattern's, and its own again when that is longer */
    dlen(3, 16);
    tp_len_set(&P.pat[0][0], 8);
    start();
    run(16 * L16 - 200);
    HITS(3, 0, 8);
    tp_len_set(&P.pat[0][0], 32);     /* (while it plays: on from where it is) */
    run(34 * L16);
    HITS(3, 0, 8, 16, 32, 48);
    kit16();                          /* its chance 1:2 by its own passes, its velocity and pitch those of its step */
    dlen(3, 6);
    P.hit[0].cond = COND_AB;          /* 1:2 */
    P.lane[lane_alloc(P.lane, 0, 0, LANE_HIT0 + 2, 0)].val[0] = 0;
    P.lane[lane_alloc(P.lane, 0, 0, LANE_VEL0 + 2, 0)].val[0] = 33;
    P.lane[lane_alloc(P.lane, 0, 0, LANE_TUNE0 + 2, 0)].val[0] = TUNE_0 + 5;
    start();
    run(36 * L16 - 200);
    HITS(3, 0, 12, 24);
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].a == 2)
            CHECK(ev[i].b == 33 && ev[i].c == 5);
    kit16();                          /* a lock on its key goes with it; one on the kick's key with the pattern */
    dlen(3, 6);
    P.lane[lane_alloc(P.lane, 0, 0, TP_DRUM(2, DP_DECAY), 0)].val[0] = 99;
    P.lane[lane_alloc(P.lane, 0, 0, TP_DRUM(0, DP_DECAY), 0)].val[0] = 11;
    note(0, 3, 3, 100);
    start();
    run(16 * L16 - 200);
    {
        int at[8], n = 0, k = 0;
        for (int i = 0; i < nev; i++)
            if (ev[i].kind == E_LOCK && ev[i].a == TP_DRUM(2, DP_DECAY) && ev[i].b == 99 && n < 8)
                at[n++] = (int)((ev[i].t + L16 / 2) / L16);
            else if (ev[i].kind == E_LOCK && ev[i].a == TP_DRUM(0, DP_DECAY) && ev[i].b == 11)
                k++;
        CHECK(n == 3 && at[0] == 0 && at[1] == 6 && at[2] == 12 && k == 1);
    }
    kit16();                          /* ratchets: its own step's, each at its velocity */
    dlen(3, 6);
    P.hit[0].comp = SC_MULTIPLY;
    P.hit[0].cval = 1;                /* two */
    P.lane[lane_alloc(P.lane, 0, 0, LANE_HIT0 + 2, 0)].val[0] = 0;
    P.lane[lane_alloc(P.lane, 0, 0, LANE_VEL0 + 2, 0)].val[0] = 33;
    start();
    run(12 * L16 - 200);
    {
        int n = 0;
        for (int i = 0; i < nev; i++)
            if (ev[i].kind == E_DRUM && ev[i].a == 2) {
                CHECK(ev[i].b == 33);
                n++;
            }
        CHECK(n == 4);
    }
    kit16();                          /* a throw's loop let go: where it would have been */
    dlen(3, 12);
    start();
    run(2 * L16 + 100);
    seq_punch_key(&S, PX_STUTTER, 1, -1);
    run(5 * L16);
    seq_punch_key(&S, PX_STUTTER, 0, -1);
    nev = 0;
    run(40 * L16);
    HITS(3, 12, 24, 36);
    kit16();                          /* from bar 2 on: each where it would be there */
    tp_len_set(&P.pat[0][0], 32);
    dlen(3, 12);
    now = 0;
    seq_start_at(&S, 0, 16);
    seq_advance(&S, 0, &sink);
    run(24 * L16 - 200);
    HITS(3, 8, 20);
    kit16();                          /* recorded live: onto the step of its own that plays then */
    dlen(3, 12);
    start();
    run(16 * L16 + 200);
    seq_rec(&S, 1);
    seq_key(&S, 0, 3, 1, 100);        /* step 17 of the sound: its step 5 */
    run(L16);
    seq_key(&S, 0, 3, 0, 0);
    seq_rec(&S, 0);
    CHECK(kit_has(st(0, 4), 3) && !kit_has(st(0, 16), 3));
    CHECK(kit_mask(st(0, 0)) == 5u && kit_mask(st(0, 1)) == 0);
    printf("ok %s\n", cur);
}

static void t_ext_clock(void)
{
    int i;
    cur = "ext-clock";
    reset();
    seq_ext_clock(&S);                /* internal (and send): a clock in is not followed */
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 0 && S.ext_pending == 0);
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    seq_ext_clock(&S);
    start();
    CHECK(S.ext == 1 && count(E_ON, 0) == 1 && on_n(0)->t == 0);
    for (i = 0; i < 12; i++) {        /* 24 ppqn at 100 BPM: a tick every 1102.5 samples */
        run(1102);
        seq_ext_clock(&S);
        seq_advance(&S, 0, &sink);
    }
    CHECK(count(E_ON, 0) == 2 && on_n(1)->a == 62 && near(on_n(1)->t, 6 * 1102, 1));
    CHECK(seq_tempo(&S) > 95.0f && seq_tempo(&S) < 105.0f);
    run(SEQ_FS);                      /* the clock stops: internal again after half a second */
    CHECK(S.ext == 0 && count(E_STEP, 0) >= 3 && nth(E_STEP, 0, 2)->a == 2);
    seq_ext_clock(&S);                /* following, then set to send: its own tempo at once */
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 1);
    S.clock = SEQ_CLK_SEND;
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 0);
    printf("ok %s\n", cur);
}

/* a Start in with no clock running before it (the clock starts with the transport, a tick after Start, as some DAWs
 * and the clk test on the FM-1 send it): step 1 on the first tick, step 2 on the seventh, as with the clock running.
 * They played on the FM-1's own timer, a tick early (23 ms at 120, measured 2026-12-18). No tick at all: it starts
 * on its own after half a second */
static void t_ext_cold_start(void)
{
    const double tick = 44100.0 * 60.0 / (120.0 * 24.0);
    double at = tick;
    cur = "ext-cold-start";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    note(0, 2, 64, 100);
    now = 0;
    seq_ext_start(&S);                /* (engine.c: a Start in) */
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
    while (now < 20u * (uint32_t)tick) {
        uint32_t to = (uint32_t)at;
        run(to - now);
        seq_ext_clock(&S);
        seq_advance(&S, 0, &sink);
        at += tick;
    }
    CHECK(count(E_ON, 0) >= 3);
    CHECK(on_n(0) && near(on_n(0)->t, (uint32_t)tick, 2));
    CHECK(on_n(1) && on_n(1)->a == 62 && near(on_n(1)->t, (uint32_t)(7 * tick), 2));
    CHECK(on_n(2) && on_n(2)->a == 64 && near(on_n(2)->t, (uint32_t)(13 * tick), 2));
    {                                 /* a Start on another port than the clock followed before: its ticks heard */
        reset();
        S.clock = SEQ_CLK_RECEIVE;
        note(0, 0, 60, 100);
        CHECK(seq_ext_from(&S, 1, 1));
        seq_ext_clock(&S);
        seq_advance(&S, 64, &sink);
        for (int b = 0; b < (int)SEQ_FS / 256; b++)   /* (that clock stops) */
            run(256);
        CHECK(S.ext == 0 && seq_ext_from(&S, 0, 0));   /* Start on port 0 */
        seq_ext_start(&S);
        seq_start(&S, 1);
        seq_advance(&S, 0, &sink);
        CHECK(seq_ext_from(&S, 0, 1));
    }
    reset();                          /* a Start alone: its own time after half a second */
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    now = 0;
    seq_ext_start(&S);
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
    for (int b = 0; b < (int)SEQ_FS / 256; b++)   /* (in blocks, as the FM-1) */
        run(256);
    CHECK(S.ext == 0 && count(E_ON, 0) >= 1 && on_n(0)->t > SEQ_FS / 2u - 300u && on_n(0)->t < SEQ_FS / 2u + 300u);
    reset();                          /* PLAY on the FM-1 (no Start in): at once */
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    start();
    CHECK(count(E_ON, 0) == 1 && on_n(0)->t == 0);
    printf("ok %s\n", cur);
}

/* the clock in's loop (seq.c pll_*): ticks that come in unevenly (a sender's jitter, USB's 1 ms frames, the 32-frame
 * grid MIDI in plays on) time steps steadier than each tick would; the clock running before Start, step 1 on its first
 * tick; a tempo change followed within a second; ten minutes with no step slipped; SYNC puts the steps before it */
static double d_abs(double x) { return x < 0.0 ? -x : x; }
static double d_sqrt(double x) { double r = x > 1.0 ? x : 1.0; for (int i = 0; i < 60; i++) r = 0.5 * (r + x / r); return r; }
static uint32_t pll_rng = 12345u;
static double pll_rand(void) { pll_rng = pll_rng * 1664525u + 1013904223u; return (double)(pll_rng >> 8) / 16777216.0; }
static double pll_bpm_at;             /* (pll_play: the tempo from this time on, 0: none) */
static int32_t pll_sync;              /* (pll_play: SYNC, samples Q8, as the engine sets it) */
static int pll_same;                  /* (pll_play: Start in the same frame as its first tick, handled before it) */
/* the clock at bpm (and 140 from pll_bpm_at), jitter ms either way, for secs; Start after 2 s. Fills tk[] with each tick's
 * ideal time; returns how many */
static int pll_play(double bpm, double jit, double secs, double *tk, int ntk)
{
    double t = 0.0, a, last = 0.0;
    int i = 0, started = 0, down = -1;
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    S.sync_q8 = pll_sync;
    for (int k = 0; k < 16; k++)
        note(0, k, 60, 100);
    while (t < secs * 44100.0) {
        a = t + (pll_rand() * 2.0 - 1.0) * jit * 44.1 + pll_rand() * 44.1;   /* (the sender's jitter, USB's frame) */
        a = (double)(((uint32_t)a + 31u) & ~31u);                              /* (the 32-frame grid) */
        if (a < last)
            a = last;
        last = a;
        if (!started && t > 2.0 * 44100.0 - 300.0) {   /* Start, a little before this tick: its downbeat */
            run_to((uint32_t)a > 200u ? (uint32_t)a - (pll_same ? 0u : 200u) : 0u);
            if (pll_same)
                seq_start(&S, 1), seq_ext_clock(&S);   /* (both in one midi_due: the tick before the start is done) */
            nev = 0;
            seq_start(&S, 1);
            seq_advance(&S, 0, &sink);
            started = 1;
            down = i;
        }
        run_to((uint32_t)a);
        if (!(pll_same && down == i))
            seq_ext_clock(&S);
        seq_advance(&S, 0, &sink);
        if (down >= 0 && i - down < ntk)
            tk[i - down] = t;
        i++;
        t += 44100.0 * 60.0 / (((pll_bpm_at > 0.0 && t >= pll_bpm_at) ? 140.0 : bpm) * 24.0);
    }
    return down >= 0 ? i - down : 0;
}
/* the steps' errors against the ideal ticks (ms), from step `from`: their spread (std, peak to peak) and median */
static void pll_err_ms(const double *tk, int n, int from, int to, double *sd, double *pp, double *med)
{
    double e[6000], m = 0.0, v = 0.0, lo = 1e9, hi = -1e9;
    int k, c = 0;
    for (k = from; k < to && 6 * k < n && on_n(k) && c < 6000; k++)
        e[c++] = ((double)on_n(k)->t - tk[6 * k]) / 44.1;
    for (k = 0; k < c; k++)
        m += e[k];
    m /= c ? c : 1;
    for (k = 0; k < c; k++) {
        v += (e[k] - m) * (e[k] - m);
        lo = e[k] < lo ? e[k] : lo;
        hi = e[k] > hi ? e[k] : hi;
    }
    *sd = c ? d_sqrt(v / c) : 99.0;
    *pp = hi - lo;
    *med = m;
}
static double pll_tk[30000];
static void t_ext_loop(void)
{
    double sd, pp, med;
    int n;
    cur = "ext-loop";
    pll_bpm_at = 0.0;
    n = pll_play(120.0, 0.0, 30.0, pll_tk, 30000);        /* a steady sender */
    CHECK(S.pll == 1 && S.ext == 1);
    CHECK(on_n(0) && near(on_n(0)->t, (uint32_t)pll_tk[0], 90));   /* step 1 on the first tick after Start (2 ms) */
    pll_err_ms(pll_tk, n, 8, 9999, &sd, &pp, &med);
    printf("  steady: std %.2f p-p %.2f ms, median %.2f\n", sd, pp, med);
    CHECK(sd < 0.2 && pp < 1.2 && med > -0.5 && med < 2.0);
    n = pll_play(120.0, 1.5, 30.0, pll_tk, 30000);        /* +-1.5 ms: the FM-1 had 0.96 ms std, 6 ms peak to peak */
    pll_err_ms(pll_tk, n, 8, 9999, &sd, &pp, &med);
    printf("  +-1.5 ms: std %.2f p-p %.2f ms, median %.2f\n", sd, pp, med);
    CHECK(sd < 0.45 && pp < 2.6);
    pll_bpm_at = 12.0 * 44100.0;                           /* 120, then 140 from 12 s */
    n = pll_play(120.0, 0.5, 20.0, pll_tk, 30000);
    {
        int k, first = -1, bad = 0;
        double worst = 0.0;
        for (k = 8; 6 * k < n && on_n(k); k++) {
            double e = ((double)on_n(k)->t - pll_tk[6 * k]) / 44.1, t = pll_tk[6 * k] / 44100.0;
            if (t < 12.0)
                continue;
            if (first < 0)
                first = k;
            worst = d_abs(e) > worst ? d_abs(e) : worst;
            if (t > 13.0 && d_abs(e) > 1.5)
                bad++;
        }
        printf("  120 -> 140: worst %.1f ms, %d steps over 1.5 ms a second on\n", worst, bad);
        CHECK(first > 0 && worst < 12.0 && bad == 0);
    }
    pll_bpm_at = 0.0;
    n = pll_play(120.0, 1.5, 600.0, pll_tk, 30000);       /* ten minutes: every step, none slipped */
    CHECK(count(E_ON, 0) >= n / 6 - 1 && count(E_ON, 0) <= n / 6 + 1);
    pll_err_ms(pll_tk, n, n / 6 - 200, n / 6, &sd, &pp, &med);
    printf("  10 min: last steps std %.2f, median %.2f ms\n", sd, med);
    CHECK(med > -1.0 && med < 2.0 && sd < 0.45);
    pll_same = 1;                                           /* Start and its first tick in one frame */
    n = pll_play(120.0, 0.0, 10.0, pll_tk, 30000);
    pll_same = 0;
    pll_err_ms(pll_tk, n, 0, 9999, &sd, &pp, &med);
    printf("  Start with its tick: std %.2f, median %.2f ms\n", sd, med);
    CHECK(on_n(0) && near(on_n(0)->t, (uint32_t)pll_tk[0], 90) && sd < 0.2);
    pll_sync = 10 * 11290;                                  /* SYNC 10 ms: the steps that much before the clock */
    n = pll_play(120.0, 0.0, 20.0, pll_tk, 30000);
    pll_sync = 0;
    pll_err_ms(pll_tk, n, 8, 9999, &sd, &pp, &med);
    printf("  SYNC 10 ms: std %.2f, median %.2f ms\n", sd, med);
    CHECK(sd < 0.2 && med > -10.5 && med < -8.0);
    printf("ok %s\n", cur);
}

/* the clock in's tempo, ticks seen at the start of 256-sample blocks (as the FM-1 sees them): steady at 89 BPM (it
 * swung 88-90, and the delay bent with it), then 120 followed */
static void t_ext_tempo(void)
{
    double at = 0.0, now = 0.0;
    float lo = 999.0f, hi = 0.0f;
    int b;
    cur = "ext-tempo";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    start();
    for (b = 0; b < 40 * 44100 / 256; b++) {          /* 40 s */
        double tick = 44100.0 * 60.0 / ((now < 30 * 44100.0 ? 89.0 : 120.0) * 24.0);
        now += 256.0;
        while (at <= now) {
            seq_ext_clock(&S);
            at += tick;
        }
        seq_advance(&S, 256, &sink);
        if (now > 5 * 44100.0 && now < 30 * 44100.0) {
            float t = seq_tempo(&S);
            lo = t < lo ? t : lo;
            hi = t > hi ? t : hi;
        }
    }
    CHECK(S.ext == 1 && lo == hi && lo > 88.7f && lo < 89.3f);
    CHECK(seq_tempo(&S) > 119.6f && seq_tempo(&S) < 120.4f);
    printf("ok %s\n", cur);
}

/* two clocks in at once (USB's and the TRS jack's, both at 120): the first is followed alone (they added up to 240,
 * 2026-12-13); the other's transport is not heard meanwhile, and it takes over half a second after the first stops */
static void t_ext_two(void)
{
    uint32_t a = 0, b = 300, end;
    cur = "ext-two-clocks";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    CHECK(seq_ext_from(&S, 1, 0));    /* no clock yet: a Start from either port is heard */
    CHECK(seq_ext_from(&S, 0, 0));
    start();
    for (int part = 0; part < 2; part++) {
        for (end = now + 4u * SEQ_FS; now < end; ) {
            uint32_t nx = a < b ? a : b;
            if (nx > now)
                run(nx - now);
            if (nx == a) {
                if (part == 0 && seq_ext_from(&S, 1, 1))
                    seq_ext_clock(&S);
                a += 919;
            } else {
                if (seq_ext_from(&S, 0, 1))
                    seq_ext_clock(&S);
                b += 919;
            }
            seq_advance(&S, 0, &sink);
        }
        CHECK(seq_tempo(&S) > 119.0f && seq_tempo(&S) < 121.0f);
        CHECK(seq_ext_from(&S, part == 0, 0) && !seq_ext_from(&S, part == 1, 0));
    }
    CHECK(count(E_STEP, 0) >= 62 && count(E_STEP, 0) <= 68);      /* 8 s of sixteenths at 120: 64 */
    printf("ok %s\n", cur);
}

/* A host loop seek can deliver Stop, SPP and Continue before one audio update.
 * A later Continue/Start must survive Stop cleanup; a final Stop must win. */
static void t_transport_batch(void)
{
    cur = "transport-batch";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    start();
    CHECK(S.playing);
    seq_stop(&S); seq_continue(&S);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    seq_continue(&S); seq_stop(&S);
    seq_advance(&S, 0, &sink);
    CHECK(!S.playing);
    seq_stop(&S); seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    seq_start(&S, 1); seq_stop(&S);
    seq_advance(&S, 0, &sink);
    CHECK(!S.playing);
    seq_continue(&S); seq_stop(&S); seq_continue(&S);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    stop();
    CHECK(!S.playing);
    seq_continue(&S); seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    printf("ok %s\n", cur);
}

static void t_midi_out(void)
{
    int i, clocks = 0, starts = 0, ons = 0;
    cur = "midi-out";
    reset();
    S.clock = SEQ_CLK_SEND;
    S.send_notes = 1;
    par[2][TP_CHAN] = 1;              /* MIDI OUT on; the note goes out on the track's own channel (2 for T3) */
    note(2, 0, 60, 100);
    start();
    run_blocks(4 * L16 + 1);          /* (the clock waits for a stretch's end: at most a block late, never early) */
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_MIDI) {
            clocks += ev[i].a == 0xF8;
            starts += ev[i].a == 0xFA;
            ons += ev[i].a == 0x92 && ev[i].b == 60;
        }
    CHECK(clocks >= 24 && clocks <= 25 && starts == 1 && ons == 1);
    CHECK(nth(E_MIDI, -1, 3)->t >= 918 && nth(E_MIDI, -1, 3)->t < 918 + 256);   /* start, note on, clock, clock at
                                                                                * 1/24 of a quarter (by a block) */
    stop();
    CHECK(ev[nev - 1].kind == E_MIDI && ev[nev - 1].a == 0xFC);
    {                                             /* a kit's hit: its GM note, the off at its step's end (not at once) */
        uint32_t on_t = 0, off_t = 0;
        reset();
        S.send_notes = 1;
        par[3][TP_ENGINE] = EG_DRUMLINE;
        par[3][TP_CHAN] = 1;                      /* MIDI OUT on; the note goes out on T4's own channel (3) */
        note(3, 0, 1, 100);                       /* the kick */
        start();
        run(L16 + 10u);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 36) {
                if (ev[i].a == 0x93 && !on_t)
                    on_t = ev[i].t + 1u;
                if (ev[i].a == 0x83 && !off_t)
                    off_t = ev[i].t + 1u;
            }
        CHECK(on_t && off_t && off_t > on_t + L16 / 4u);
    }
    {                                             /* a note still on when the same note comes again: off, then on (never
                                                   * two ons, the first's off ending the second) */
        int last = 0, twice = 0, offs = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        note(0, 0, 60, 100);
        st(0, 0)->len = 8;                        /* two steps long */
        note(0, 1, 60, 100);
        start();
        run(4u * L16);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 60 && (ev[i].a & 0xF0) != 0xF0) {
                int on = (ev[i].a & 0xF0) == 0x90;
                twice |= on && last == 1;
                offs += !on;
                last = on ? 1 : 2;
            }
        CHECK(!twice && offs >= 2);
    }
    {                                             /* MIDI OUT off (TP_CHAN 0): no note out at all */
        int any = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 0;
        note(0, 0, 60, 100);
        start();
        run(2u * L16);
        for (i = 0; i < nev; i++)
            any |= ev[i].kind == E_MIDI && (ev[i].a & 0xF0) == 0x90;
        CHECK(!any);
    }
    {                                             /* a key from MIDI in plays (and records) but nothing of it goes back
                                                   * out: its note, or what its arp makes of it; the FM-1's own key
                                                   * does, and the arp it drives */
        int ons = 0, offs = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        seq_key_midi(&S, 0, 60, 1, 100);
        run(100);
        seq_key_midi(&S, 0, 60, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 1 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 62, 1, 100);
        run(100);
        seq_key(&S, 0, 62, 0, 0);
        run(100);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 62) {
                ons += ev[i].a == 0x90;
                offs += ev[i].a == 0x80;
            }
        CHECK(ons == 1 && offs == 1);
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 5;
        par[0][TP_P3] = 1;
        seq_key_midi(&S, 0, 60, 1, 100);
        seq_key_midi(&S, 0, 64, 1, 100);
        run(4 * L16);
        CHECK(count(E_ON, 0) >= 3 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 67, 1, 100);   /* the FM-1's own key joins: the arp is its playing now, out it goes */
        run(4 * L16);
        ons = 0;
        for (i = 0; i < nev; i++)
            ons += ev[i].kind == E_MIDI && ev[i].a == 0x90;
        CHECK(ons >= 3);
        seq_key(&S, 0, 60, 0, 0);
        seq_key(&S, 0, 64, 0, 0);
        seq_key(&S, 0, 67, 0, 0);
        run(2 * L16);
        CHECK(midi_n(0x90) == midi_n(0x80));
    }
    {                                             /* hold, and the strum rolled (roll > 0), from MIDI in: quiet; the
                                                   * FM-1's own key turns them back on, every on with its off */
        static const uint8_t chord[3] = {60, 64, 67};
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_HOLD;
        seq_key_midi(&S, 0, 60, 1, 100);
        seq_key_midi(&S, 0, 60, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 1 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 62, 1, 100);
        seq_key(&S, 0, 62, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1);
        seq_key_all_off(&S, 0);
        run(100);
        CHECK(midi_n(0x80) == 1);
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_STRUM;
        par[0][TP_P1] = 20;                       /* rolled */
        seq_maestro_record(&S, 0, chord, 3);
        seq_key_midi(&S, 0, 62, 1, 100);
        run(2 * L16);
        seq_key_midi(&S, 0, 62, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 3 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 64, 1, 100);
        run(2 * L16);
        seq_key(&S, 0, 64, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 3 && midi_n(0x80) == 3);
    }
    for (int order = 0; order < 2; order++) {     /* MIDI in and the FM-1's key on one note, either way round: the one
                                                   * on out has its one off */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        if (order)
            seq_key_midi(&S, 0, 60, 1, 100);
        seq_key(&S, 0, 60, 1, 100);
        if (!order)
            seq_key_midi(&S, 0, 60, 1, 100);
        run(100);
        if (order)
            seq_key(&S, 0, 60, 0, 0);
        seq_key_midi(&S, 0, 60, 0, 0);
        if (!order)
            seq_key(&S, 0, 60, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1 && midi_n(0x80) == 1);
    }
    {                                             /* a key held while a step plays its note: two ons out, two offs (an
                                                   * off before the second on, so the receiver hears both) */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        note(0, 0, 60, 100);
        seq_key(&S, 0, 60, 1, 100);
        run(100);
        start();
        run(L16 / 2);
        seq_key(&S, 0, 60, 0, 0);
        run(2u * L16);
        stop();
        CHECK(midi_n(0x90) == 2 && midi_n(0x80) == 2);
    }
    {                                             /* a kit key held when the keys let go (another track selected): its
                                                   * GM note's off goes out with it */
        reset();
        S.send_notes = 1;
        par[0][TP_ENGINE] = EG_DRUMLINE;
        par[0][TP_CHAN] = 1;
        seq_key(&S, 0, 1, 1, 100);                /* the kick: note 36 */
        run(100);
        seq_key_all_off(&S, 0);
        run(100);
        seq_key(&S, 0, 1, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1 && midi_n(0x80) == 1);
        for (i = 0; i < nev; i++)                 /* a kit's sounds go out on 36 up (C1): the kick on 36 */
            if (ev[i].kind == E_MIDI && (ev[i].a & 0xE0) == 0x80)
                CHECK(ev[i].b == 36);
        reset();
        S.send_notes = 1;
        par[0][TP_ENGINE] = EG_DRUMLINE;
        par[0][TP_CHAN] = 1;
        seq_key(&S, 0, 11, 1, 100);               /* the last sound: 46 (A#1) */
        run(100);
        CHECK(midi_n(0x90) == 1);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].a == 0x90)
                CHECK(ev[i].b == 46);
    }
    {                                             /* ALL NOTES OFF: every note still on out there gets its off, even one
                                                   * nothing else remembers (hold keeps sixteen: the seventeenth) */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_HOLD;
        for (i = 0; i < 17; i++)
            seq_key(&S, 0, 40 + i, 1, 100);
        run(100);
        for (i = 0; i < 17; i++)
            seq_key(&S, 0, 40 + i, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 17 && midi_n(0x80) == 0);
        seq_key_all_off(&S, 0);
        seq_midi_notes_off(&S);
        run(100);
        CHECK(midi_n(0x80) == 17);
        seq_midi_notes_off(&S);                   /* (once only) */
        run(100);
        CHECK(midi_n(0x80) == 17);
    }
    printf("ok %s\n", cur);
}

static void t_count_in(void)
{
    cur = "count-in";
    reset();
    note(0, 0, 60, 100);
    S.rec = 1;
    S.metronome = 1;
    S.count_in = 1;
    start();
    run(17 * L16);
    CHECK(count(E_METRO, -1) >= 5 && nth(E_METRO, -1, 0)->t == 0 && nth(E_METRO, -1, 0)->a == 1 &&
          near(nth(E_METRO, -1, 1)->t, 4 * L16 + 2, 2) && nth(E_METRO, -1, 1)->a == 0);
    CHECK(count(E_ON, 0) == 1 && near(on_n(0)->t, 16 * L16 + 8, 1) && S.count_in == 0 && S.rec == 1);
    /* keys in the count-in: the last half step before the downbeat lands on step 1, sounding once; earlier ones
     * are only heard */
    reset();
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 3 / 10);
    seq_key(&S, 0, 60, 1, 99);
    run(10);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + L16);
    CHECK(S.count_in == 0 && st(0, 0)->note[0] == 60 && st(0, 0)->vel == 99);
    CHECK(count(E_ON, 0) == 1);
    reset();
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 7 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + L16);
    CHECK(st(0, 0)->note[0] == 0 && count(E_ON, 0) == 1);
    reset();
    S.rec = 1;
    S.count_in = 2;
    start();
    run_to(16 * L16 - L16 * 3 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(32 * L16 + L16);
    CHECK(st(0, 0)->note[0] == 0);
    /* a kit key, and the second pass plays it */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 2 / 10);
    seq_key(&S, 0, 3, 1, 99);
    run_to(16 * L16 + L16);
    CHECK(kit_mask(st(0, 0)) == 1u << 2 && count(E_DRUM, 0) == 1);
    run_to(32 * L16 + L16);
    CHECK(count(E_DRUM, 0) == 2);
    /* the metronome off while playing without rec */
    reset();
    S.metronome = SEQ_METRO_REC;
    start();
    run(16 * L16);
    CHECK(count(E_METRO, -1) == 0);
    /* count only (SEQ_METRO_COUNT): clicks on every count-in beat, then silent on the downbeat and while recording */
    reset();
    S.rec = 1;
    S.metronome = SEQ_METRO_COUNT;
    S.count_in = 1;
    start();
    run(33 * L16);
    CHECK(count(E_METRO, -1) == 4 && nth(E_METRO, -1, 0)->t == 0 && nth(E_METRO, -1, 0)->a == 1 &&
          near(nth(E_METRO, -1, 1)->t, 4 * L16 + 2, 2) && nth(E_METRO, -1, 1)->a == 0 &&
          near(nth(E_METRO, -1, 3)->t, 12 * L16 + 6, 2) && nth(E_METRO, -1, 3)->a == 0 &&
          S.count_in == 0 && S.rec == 1);
    /* 2-bar count-in: 8 clicks, then silent */
    reset();
    S.rec = 1;
    S.metronome = SEQ_METRO_COUNT;
    S.count_in = 2;
    start();
    run(49 * L16);
    CHECK(count(E_METRO, -1) == 8 && nth(E_METRO, -1, 4)->a == 1 && S.count_in == 0);
    /* 3/4 meter: 3 clicks in a 1-bar count-in, then silent */
    reset();
    P.song.meter = MET_34;
    S.rec = 1;
    S.metronome = SEQ_METRO_COUNT;
    S.count_in = 1;
    start();
    run(25 * L16);
    CHECK(count(E_METRO, -1) == 3 && S.count_in == 0);
    /* count only with no count-in: silent whether recording or playing */
    reset();
    S.rec = 1;
    S.metronome = SEQ_METRO_COUNT;
    start();
    run(16 * L16);
    CHECK(count(E_METRO, -1) == 0);
    reset();
    S.metronome = SEQ_METRO_COUNT;
    start();
    run(16 * L16);
    CHECK(count(E_METRO, -1) == 0);
    printf("ok %s\n", cur);
}

static void t_aux_tracks(void)
{
    cur = "aux-tracks";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->note[0] = 1 + PX_MEL + PX_MUTE;   /* the melodic duck on step 2, a step long */
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->vel = 100;
    pat_stw(&P, &P.pat[AUX_PUNCH][0], 1)->len = 4;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 1);       /* step 2 muted by the sequenced FX */
    CHECK(nth(E_PUNCH, -1, 0) && nth(E_PUNCH, -1, 0)->b == 1);
    /* ten sequenced tracks (1-8, the conductor, the throws), then the two FX tracks: no tape */
    CHECK(NSEQT == 10 && AUX_PUNCH == NSEQT - 1 && AUX_FX1 == NSEQT && AUX_FX2 == NSEQT + 1 && AUX_WEAVE == NSEQT + 2 && NALLTRK == 13);
    printf("ok %s\n", cur);
}

static void t_pattern_helpers(void)
{
    step_t s;
    int a, b;
    cur = "pattern-helpers";
    reset();
    memset(&s, 0, sizeof s);
    CHECK(step_empty(&s));
    step_toggle_note(&s, 60);
    step_toggle_note(&s, 64);
    CHECK(!step_empty(&s) && s.note[0] == 60 && s.note[1] == 64 && s.vel == 100);
    step_toggle_note(&s, 60);
    CHECK(s.note[0] == 64 && s.note[1] == 0);
    cond_ab(0, &a, &b);
    CHECK(a == 1 && b == 2);
    cond_ab(2, &a, &b);
    CHECK(a == 1 && b == 3);
    cond_ab(COND_NAB - 1, &a, &b);
    CHECK(a == 8 && b == 8);
    CHECK(P.pat[AUX_BRAIN][0].scale == TS_4 && tp_len(&P.pat[0][0]) == 16 && P.scene[0].used);
    printf("ok %s\n", cur);
}

static void t_weave(void)
{
    tpat_t *a = &P.pat[0][4], *b = &P.pat[0][5], *o = &P.pat[0][6];   /* (in the store: their steps on its pages) */
    cur = "weave";
    pattern_init(a);
    pattern_init(b);
    tp_len_set(a, 32);                                    /* a: notes 60 on steps 1, 5, 9 ... over two bars */
    for (int i = 0; i < 32; i += 4)
        pat_stw(&P, a, i)->note[0] = 60, pat_stw(&P, a, i)->vel = 90;
    a->scale = TS_2;
    tp_len_set(b, 16);                                    /* b: 72, 74, 76 on steps 3, 4, 8 of one bar */
    pat_stw(&P, b, 2)->note[0] = 72, pat_stw(&P, b, 3)->note[0] = 74, pat_stw(&P, b, 7)->note[0] = 76;
    pat_stw(&P, b, 2)->vel = pat_stw(&P, b, 3)->vel = pat_stw(&P, b, 7)->vel = 50;
    pattern_woven(&P, o, a, WK_MEL, b, WK_MEL, WV_BARS);   /* bar 1 a's, bar 2 b's */
    CHECK(tp_len(o) == 32 && o->scale == TS_2);
    CHECK(pat_st(&P, o, 0)->note[0] == 60 && pat_st(&P, o, 4)->note[0] == 60 && pat_st(&P, o, 2)->note[0] == 0);
    CHECK(pat_st(&P, o, 16)->note[0] == 0 && pat_st(&P, o, 18)->note[0] == 72 && pat_st(&P, o, 23)->note[0] == 76 && pat_st(&P, o, 20)->note[0] == 0);
    pattern_woven(&P, o, b, WK_MEL, a, WK_MEL, WV_BARS);   /* b (one bar) twice as long: bar 1 b's, bar 2 a's */
    CHECK(tp_len(o) == 32 && pat_st(&P, o, 2)->note[0] == 72 && pat_st(&P, o, 16)->note[0] == 60 && pat_st(&P, o, 18)->note[0] == 0);
    pattern_woven(&P, o, a, WK_MEL, b, WK_MEL, WV_STEPS);  /* odd steps a's, even b's */
    CHECK(pat_st(&P, o, 0)->note[0] == 60 && pat_st(&P, o, 2)->note[0] == 0 && pat_st(&P, o, 3)->note[0] == 74 && pat_st(&P, o, 7)->note[0] == 76);
    CHECK(pat_st(&P, o, 19)->note[0] == 74);                 /* b looped: step 20 is b's step 4 */
    pattern_woven(&P, o, a, WK_MEL, b, WK_MEL, WV_RHYTHM); /* a's hits, b's notes in turn, a's velocity */
    CHECK(tp_len(o) == 32 && pat_st(&P, o, 0)->note[0] == 72 && pat_st(&P, o, 4)->note[0] == 74 && pat_st(&P, o, 8)->note[0] == 76);
    CHECK(pat_st(&P, o, 12)->note[0] == 72 && pat_st(&P, o, 0)->vel == 90 && pat_st(&P, o, 1)->note[0] == 0);
    pattern_woven(&P, o, a, WK_MEL, b, WK_MEL, WV_NOTES);  /* b's hits (looped to 32), a's notes; a's settings */
    CHECK(tp_len(o) == 32 && o->scale == TS_2 && pat_st(&P, o, 2)->note[0] == 60 && pat_st(&P, o, 3)->note[0] == 60);
    CHECK(pat_st(&P, o, 2)->vel == 50 && pat_st(&P, o, 0)->note[0] == 0 && pat_st(&P, o, 18)->note[0] == 60);
    {   /* live: the weave carries on across passes: a one-bar a by bars plays b on its second pass */
        step_t w;
        weave_step(&P, b, WK_MEL, a, WK_MEL, WV_BARS, 16 + 2, &w);
        CHECK(w.note[0] == 0);
        weave_step(&P, b, WK_MEL, a, WK_MEL, WV_BARS, 2, &w);
        CHECK(w.note[0] == 72);
        weave_step(&P, b, WK_MEL, a, WK_MEL, WV_RHYTHM, 16 + 2, &w);   /* b's 4th hit (pass 2's first) a's 4th note */
        CHECK(w.note[0] == 60);
    }
    {   /* across kinds: a kit's sounds on a melodic rhythm as the pentatonic ladder; notes onto a kit as sounds */
        tpat_t *k = &P.pat[0][7];
        step_t w;
        pattern_init(k);
        kit_add(pat_stw(&P, k, 0), 1);
        kit_add(pat_stw(&P, k, 4), 3);
        pat_stw(&P, k, 0)->vel = pat_stw(&P, k, 4)->vel = 100;
        weave_step(&P, a, WK_MEL, k, WK_KIT, WV_RHYTHM, 4, &w);   /* a's 2nd hit: the kit's 2nd (sound 3): F3 */
        CHECK(w.note[0] == 53 && w.vel == 90);
        weave_step(&P, k, WK_KIT, a, WK_MEL, WV_RHYTHM, 0, &w);   /* the kit's 1st hit: a's 1st note (60) as a sound */
        CHECK(kit_mask(&w) == 1u << (60 % NDRUM) && w.note[2] == 0);
        weave_step(&P, a, WK_MEL, k, WK_FX, WV_STEPS, 1, &w);     /* a throw's step onto notes: nothing taken */
        CHECK(step_empty(&w));
    }
    pattern_init(b);                              /* no notes to take: the rhythm stays as it was */
    pattern_woven(&P, o, a, WK_MEL, b, WK_MEL, WV_RHYTHM);
    CHECK(pat_st(&P, o, 0)->note[0] == 60 && pat_st(&P, o, 4)->note[0] == 60);
    printf("ok %s\n", cur);
}

/* phase: a track's position comes from the time since its step 1, so a scale or length change while it plays
 * lands where it would be had it always run so; PLAY after STOP starts every track from step 1 */
static ev_t *step_after(int trk, uint32_t t0)
{
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == E_STEP && ev[i].trk == trk && ev[i].t >= t0)
            return &ev[i];
    return 0;
}
#define T16(n) ((uint32_t)(n) * 11025u / 2u)   /* n sixteenths at 120 BPM, exactly */
static void t_phase(void)
{
    ev_t *e;
    uint32_t t0;
    cur = "phase";
    reset();
    for (int i = 0; i < 16; i++)
        note(0, i, 60, 100), note(1, i, 62, 100);
    start();
    run_to(5 * L16 + 100);                       /* step 6 (index 5) is playing */
    P.pat[0][0].scale = TS_2;                    /* two sixteenths a step from now */
    t0 = now;
    run(4 * L16);
    e = step_after(0, t0);                       /* on its new grid: at 6 sixteenths, index 3 */
    CHECK(e && near(e->t, T16(6), 3) && e->a == 3);
    P.pat[0][0].scale = TS_4;                    /* a beat a step, set between two of its steps (at ~9.x) */
    run_to(9 * L16 + 2000);
    t0 = now;
    run(6 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(12), 3) && e->a == 3);
    P.pat[0][0].scale = TS_1;                    /* back to a sixteenth a step, at ~15.4: the next sixteenth */
    t0 = now;
    run(2 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    e = step_after(1, t0);                       /* the other track never moved: with it */
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    run_to(T16(17) + 2500);
    tp_len_set(&P.pat[0][0], 12);                        /* a shorter pattern at ~17.5: at 18, where 12 steps would be */
    t0 = now;
    run(2 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(18), 3) && e->a == 18 % 12);
    /* stop, start: from step 1 */
    stop();
    nev = 0;
    start();
    run(L16 / 2);
    e = step_after(0, 0);
    CHECK(e && e->a == 0);
    e = step_after(1, 0);
    CHECK(e && e->a == 0);
    printf("ok %s\n", cur);
}

/* a pattern cued on a track switches at the next bar line (16 sixteenths), even when track 1's pattern is
 * longer (its span is the "bar" for scenes and the song) */
static void t_cue_bar(void)
{
    ev_t *e;
    cur = "cue-bar";
    reset();
    tp_len_set(&P.pat[0][0], 64);                        /* track 1: four bars */
    for (int i = 0; i < 16; i++)
        note(1, i, 60, 100);
    pat_stw(&P, &P.pat[1][1], 0)->note[0] = 72, pat_stw(&P, &P.pat[1][1], 0)->vel = 100;   /* track 2, pattern 2: one note on step 1 */
    start();
    run_to(T16(5) + 100);
    seq_cue_pattern(&S, 1, 1);
    run_to(T16(15) + 100);
    CHECK(S.ppat[1] == 0 && S.pcue[1] == 1);     /* still waiting */
    run_to(T16(16) + 100);
    CHECK(S.ppat[1] == 1 && S.pcue[1] == 0xFF);  /* switched at the bar line, from its step 1 */
    e = step_after(1, T16(16) - 10);
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    printf("ok %s\n", cur);
}

/* a pattern's length changed just after one of its steps played (or before, or between): that step is not played again,
 * and the pattern comes round on its new length's grid (a step late from there until 2026-12-14) */
static void t_len_live(void)
{
    static const uint32_t O[] = {20, 100, 160, 300, 2000, 5400};
    cur = "len-live";
    for (int i = 0; i < 6; i++) {
        reset();
        note(0, 0, 60, 100);
        note(0, 5, 62, 100);
        start();
        run_to(T16(5) + O[i]);
        tp_len_set(&P.pat[0][0], 12);
        run_to(T16(13));
        CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t, T16(5), 3) && near(on_n(2)->t, T16(12), 3));
    }
    printf("ok %s\n", cur);
}

/* the time signature: the patterns of whole bars resized with it and back, the others left; a song slot's bars, a cue
 * and a looped change count it, so scenes change where the patterns end; changed while playing, the bars count on */
static void t_meter(void)
{
    static const uint32_t AT[] = {0, 24, 36, 48};    /* S1 twice (12), S2 once, S1, S2 */
    lens_t l;
    cur = "meter";
    reset();
    CHECK(sizeof(scene_t) == 26 && sizeof(song_t) == 4 + 2 * NSONG);
    tp_len_set(&P.pat[0][1], 32);
    tp_len_set(&P.pat[1][0], 12);                    /* (an odd one: left) */
    tp_len_set(&P.pat[2][0], 256);
    P.pat[3][0].scale = TS_4;                        /* (16 beats: four bars) */
    tp_len_set(&P.pat[4][0], 64);
    lens_get(&P, &l);
    meter_fit(&P, &l, MET_44, MET_74, 1);
    CHECK(tp_len(&P.pat[0][0]) == 28 && tp_len(&P.pat[0][1]) == 56 && tp_len(&P.pat[1][0]) == 12);
    CHECK(tp_len(&P.pat[2][0]) == 252 && tp_len(&P.pat[3][0]) == 28 && tp_len(&P.pat[4][0]) == 112);
    CHECK(md_len(&P.mod[0]) == 28 && P.weave[0].len == 28);
    meter_fit(&P, &l, MET_44, MET_34, 1);            /* (from the lengths it began with) */
    CHECK(tp_len(&P.pat[0][0]) == 12 && tp_len(&P.pat[0][1]) == 24 && tp_len(&P.pat[1][0]) == 12);
    CHECK(tp_len(&P.pat[2][0]) == 192 && tp_len(&P.pat[3][0]) == 12 && P.weave[0].len == 12);
    meter_fit(&P, &l, MET_44, MET_44, 1);
    CHECK(tp_len(&P.pat[0][0]) == 16 && tp_len(&P.pat[2][0]) == 256 && P.pat[2][0].nst == 0);
    /* a song in 3/4 */
    reset();
    lens_get(&P, &l);
    P.song.meter = MET_34;
    meter_fit(&P, &l, MET_44, MET_34, 1);
    note(0, 0, 60, 100);
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.song.len = 4;
    P.song.loop = 0;
    for (int k = 0; k < 4; k++)
        P.song.slot[k].scene = k & 1, P.song.slot[k].rep = k ? 1 : 2;
    P.song.slot[0].rise = 1;
    S.song_on = 1;
    start();
    run_to(T16(12) + 100);
    CHECK(S.song_pos == 0 && S.rise_kind == 1 && S.rise_len == 12 && S.rise_at == 0 && S.to_change == 12);
    CHECK(count(E_ON, 0) == 2 && near(on_n(1)->t, T16(12), 3));   /* (the pattern again at 12) */
    for (int k = 1; k < 4; k++) {
        run_to(T16(AT[k] - 1) + 100);
        CHECK(S.song_pos == k - 1 && S.to_change == 1);
        run_to(T16(AT[k]) + 100);
        CHECK(S.song_pos == k && S.scene == (k & 1) && seq_bar_step(&S) == 0);
    }
    run_to(T16(59) + 100);
    CHECK(S.playing);
    run_to(T16(60) + 100);
    CHECK(!S.playing);
    /* cued to the next bar of 28, though track 1's pattern (kept at 16) comes round before it */
    reset();
    P.song.meter = MET_74;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    start();
    run_to(T16(5) + 100);
    seq_cue_scene(&S, 1, 0);
    CHECK(seq_cue_left(&S) == 22);
    run_to(T16(27) + 100);
    CHECK(S.scene == 0 && seq_cue_left(&S) == 0);
    run_to(T16(28) + 100);
    CHECK(S.scene == 1);
    /* changed while playing: 4/4 to 3/4 in sixteenth 5, the next bar line at 12, the pattern's step 1 with it */
    reset();
    note(0, 0, 60, 100);
    start();
    run_to(T16(5) + 100);
    lens_get(&P, &l);
    P.song.meter = MET_34;
    meter_fit(&P, &l, MET_44, MET_34, 1);
    run_to(T16(11) + 100);
    CHECK(seq_bar_step(&S) == 11 && count(E_ON, 0) == 1);
    run_to(T16(12) + 100);

    CHECK(seq_bar_step(&S) == 0 && count(E_ON, 0) == 2 && near(on_n(1)->t, T16(12), 3));
    /* a change looped: a bar of S1, then S2's and S1's, back */
    reset();
    P.song.meter = MET_34;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.song.len = 3;
    for (int k = 0; k < 3; k++)
        P.song.slot[k].scene = k & 1, P.song.slot[k].rep = k == 0 ? 2 : 1;
    seq_loop_change(&S, 1, 1);
    run_to(T16(12) + 100);
    CHECK(S.song_pos == 1 && S.scene == 1);
    run_to(T16(35) + 100);
    CHECK(S.song_pos == 2);
    run_to(T16(36) + 100);
    CHECK(S.song_pos == 0);
    printf("ok %s\n", cur);
}

/* a scene cued while playing starts at the next bar line, or (cued to the end) when track 1's pattern ends; the
 * scene playing cued takes the cue off; seq_cue_left counts the sixteenths before it */
static void t_cue_scene(void)
{
    cur = "cue-scene";
    reset();
    tp_len_set(&P.pat[0][0], 32);                        /* track 1: two bars, in both scenes */
    tp_len_set(&P.pat[0][1], 32);
    note(0, 0, 60, 100);
    pat_stw(&P, &P.pat[0][1], 0)->note[0] = 72, pat_stw(&P, &P.pat[0][1], 0)->vel = 100;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.scene[2].used = 1;
    P.scene[2].pat[0] = 1;
    start();
    run_to(T16(5) + 100);
    CHECK(seq_cue_left(&S) == -1);
    seq_cue_scene(&S, 1, 0);                     /* at the bar */
    CHECK(seq_cue_left(&S) == 10);               /* sixteenths 6..15 before the bar line's */
    run_to(T16(15) + 100);
    CHECK(S.scene == 0 && S.cue == 1 && seq_cue_left(&S) == 0);
    run_to(T16(16) + 100);
    CHECK(S.scene == 1 && S.cue == 0xFF && S.ppat[0] == 1 && seq_cue_left(&S) == -1);
    CHECK(near(on_n(1)->t, T16(16), 3) && on_n(1)->a == 72);    /* track 1 from step 1, on the bar line */
    /* to the end: track 1's pattern, 32 steps from the bar line */
    seq_cue_scene(&S, 0, 1);
    run_to(T16(20) + 100);
    CHECK(S.cue == 0 && seq_cue_left(&S) == 27);
    run_to(T16(32) + 100);
    CHECK(S.scene == 1 && S.cue == 0);           /* the bar line passes: still waiting */
    run_to(T16(48) + 100);
    CHECK(S.scene == 0 && S.cue == 0xFF);        /* track 1's end */
    /* the scene playing: the cue is off */
    seq_cue_scene(&S, 2, 0);
    seq_cue_scene(&S, 0, 0);
    CHECK(S.cue == 0xFF);
    run_to(T16(64) + 100);
    CHECK(S.scene == 0);
    printf("ok %s\n", cur);
}

/* a scene cued to every 2 or 4 bars: at the next bar line whose count from the start divides by it, whatever track 1's
 * length; a cue on that line's last sixteenth still makes it; in 3/4 the bars are 12 sixteenths; the song playing, the
 * next bar */
static void t_cue_bars(void)
{
    static const struct { uint8_t meter, t1, bars, at, land; } C[] = {
        {MET_44, 16, 2, 5, 32},  {MET_44, 16, 2, 20, 32}, {MET_44, 16, 2, 31, 32}, {MET_44, 16, 2, 32, 64},
        {MET_44, 16, 4, 5, 64},  {MET_44, 16, 4, 40, 64}, {MET_44, 16, 4, 63, 64}, {MET_44, 16, 4, 64, 128},
        {MET_44, 48, 4, 5, 64},  {MET_44, 12, 2, 5, 32},  {MET_44, 64, 2, 5, 32},  {MET_34, 16, 4, 5, 48},
        {MET_34, 12, 2, 13, 24}, {MET_74, 16, 2, 5, 56},
    };
    cur = "cue-bars";
    for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) {
        reset();
        tp_len_set(&P.pat[0][0], C[i].t1);
        note(0, 0, 60, 100);
        P.song.meter = C[i].meter;
        P.scene[1].used = 1;
        P.scene[1].pat[0] = 1;
        start();
        run_to(T16(C[i].at) + 100);
        seq_cue_scene(&S, 1, C[i].bars);
        CHECK(seq_cue_left(&S) == C[i].land - C[i].at - 1);
        run_to(T16(C[i].land - 1) + 100);
        CHECK(S.scene == 0 && S.cue == 1 && seq_cue_left(&S) == 0);
        CHECK(C[i].at == C[i].land - 1 || S.to_change == 1);   /* (FILL, LAST: worked out as a sixteenth starts) */
        run_to(T16(C[i].land) + 100);
        CHECK(S.scene == 1 && S.cue == 0xFF && S.ppat[0] == 1);
        stop();
    }
    reset();                                             /* over the song: the bar */
    P.scene[1].used = 1;
    P.song.len = 1;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 8;
    S.song_on = 1;
    start();
    run_to(T16(5) + 100);
    seq_cue_scene(&S, 1, 4);
    run_to(T16(16) + 100);
    CHECK(S.scene == 1);
    stop();
    printf("ok %s\n", cur);
}

/* ---------------------------------------------------------------- a kit's hits: each sound its own chance and
 * tricks (LANE_HIT0 lanes into P.hit[]); the sounds without their own play by the step's, together */
static int nhit_used;
static void hit_set(int trk, int step, int sound, int cond, int comp, int cval, int comp2, int cval2)
{
    int ln = lane_alloc(P.lane, trk, 0, (int)(LANE_HIT0 + (unsigned)(sound - 1)), 0);
    hit_t *h = &P.hit[nhit_used];
    h->cond = (uint8_t)cond;
    h->comp = (uint8_t)comp;
    h->cval = (uint8_t)cval;
    h->comp2 = (uint8_t)comp2;
    h->cval2 = (uint8_t)cval2;
    P.lane[ln].val[step] = (uint8_t)nhit_used++;
}
static int hits_of(int sound, uint32_t from, uint32_t to)   /* track 1's drum hits of sound (1..) in [from, to) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_DRUM && ev[i].trk == 0 && ev[i].a == sound - 1 && ev[i].t >= from && ev[i].t < to;
    return n;
}
static ev_t *hit_n(int sound, int k)
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].trk == 0 && ev[i].a == sound - 1 && k-- == 0)
            return &ev[i];
    return 0;
}
static void kit_reset(void)
{
    reset();
    nhit_used = 0;
    par[0][TP_ENGINE] = EG_DRUMLINE;
}

/* FILL, LAST, NOT FILL: the bar before a scene change (the song's, a cue), the pattern's last pass before it */
static int ons_in(int trk, int note, uint32_t a, uint32_t b)   /* track trk's notes (0: any) in sixteenths [a, b) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_ON && ev[i].trk == trk && (!note || ev[i].a == note) &&
             ev[i].t + L16 / 2 >= T16(a) && ev[i].t + L16 / 2 < T16(b);
    return n;
}
/* looping a change (seq_loop_change): the song from LEAD bars before a slot to 2 bars after it, again and again.
 * Scenes 0, 1, 2 play notes 60, 61, 62 on each bar's step 1; track 2's 2-bar pattern (70, 71) in scene 0 only */
static int bars_ok(const int *want, int n)       /* track 1's note on each bar's first sixteenth */
{
    int b;
    for (b = 0; b < n; b++)
        if (ons_in(0, want[b], (uint32_t)b * 16u, (uint32_t)b * 16u + 1u) != 1 || ons_in(0, 0, (uint32_t)b * 16u,
                                                                                    (uint32_t)b * 16u + 16u) != 1)
            return 0;
    return 1;
}
static void loop_song(int loop)
{
    int k;
    reset();
    for (k = 0; k < 3; k++) {
        pat_stw(&P, &P.pat[0][k], 0)->note[0] = (uint8_t)(60 + k);
        pat_stw(&P, &P.pat[0][k], 0)->vel = 100;
        P.scene[k].used = 1;
        P.scene[k].pat[0] = (uint8_t)k;
        P.scene[k].pat[1] = (uint8_t)(k ? 3 : 0);
    }
    tp_len_set(&P.pat[1][0], 32);
    note(1, 0, 70, 100);
    note(1, 16, 71, 100);
    P.song.len = 3;
    P.song.loop = (uint8_t)loop;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 4;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 2;
    P.song.slot[2].scene = 2;
    P.song.slot[2].rep = 4;
}
static void loop_go(int k, int lead)
{
    now = 0;
    seq_loop_change(&S, k, lead);
    seq_advance(&S, 0, &sink);
}
static void t_loop_change(void)
{
    static const int A[18] = {60, 60, 61, 61, 62, 62, 60, 60, 61, 61, 62, 62, 60, 60, 61, 61, 62, 62};
    static const int B[8] = {60, 60, 60, 60, 60, 60, 60, 60};
    static const int C[8] = {62, 62, 60, 60, 62, 62, 60, 60};
    static const int D[16] = {60, 60, 60, 60, 61, 61, 62, 62, 60, 60, 60, 60, 61, 61, 62, 62};
    cur = "loop change";
    /* into slot 3 (scene 2), 4 bars before: scene 0's last 2 bars, scene 1's 2, scene 2's first 2; each pass the
     * same, track 2 where it would be (its 2-bar pattern from its third bar: 70, then 71) */
    loop_song(0);
    loop_go(2, 4);
    run_to(T16(18 * 16) - L16 / 2);
    CHECK(bars_ok(A, 18));
    CHECK(ons_in(1, 70, 0, 1) == 1 && ons_in(1, 71, 16, 17) == 1 && ons_in(1, 70, 96, 97) == 1 &&
          ons_in(1, 71, 112, 113) == 1 && ons_in(1, 0, 32, 96) == 0);
    CHECK(S.cl_on && S.song_on);
    stop();
    CHECK(!S.cl_on);
    /* the first slot of a song that ends: no lead-in, its first 2 bars over and over (track 2 from its step 1) */
    loop_song(0);
    loop_go(0, 4);
    run_to(T16(8 * 16) - L16 / 2);
    CHECK(bars_ok(B, 8));
    CHECK(ons_in(1, 70, 0, 1) == 1 && ons_in(1, 71, 16, 17) == 1 && ons_in(1, 70, 32, 33) == 1);
    stop();
    /* the first slot of a looping song: the lead-in from its end (scene 2's last 2 bars) */
    loop_song(1);
    loop_go(0, 2);
    run_to(T16(8 * 16) - L16 / 2);
    CHECK(bars_ok(C, 8));
    stop();
    /* 8 bars asked, 6 there (the song's start): from its top */
    loop_song(0);
    loop_go(2, 8);
    run_to(T16(16 * 16) - L16 / 2);
    CHECK(bars_ok(D, 16));
    stop();
    /* a plain start after it: the song from its top, no loop */
    loop_song(0);
    S.song_on = 1;
    S.song_pos = 0;
    start();
    run_to(T16(12 * 16) - L16 / 2);
    CHECK(!S.cl_on && ons_in(0, 61, 64, 96) == 2 && ons_in(0, 62, 96, 192) == 4 && ons_in(0, 60, 96, 192) == 0);
    stop();
    printf("ok %s\n", cur);
}

/* the riser (riser_plan): a slot's RISE ends at its start, its TAIL runs from there; a rise reaches back across
 * slots; none when nothing is ahead */
static int rise_is(uint32_t six, int kind, int at, int len)
{
    run_to(T16(six) + L16 / 4);
    return S.rise_kind == kind && (!kind || (S.rise_at == at && S.rise_len == len));
}
static void t_riser(void)
{
    cur = "riser";
    reset();
    P.scene[1].used = 1;
    P.song.len = 3;
    P.song.loop = 0;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 4;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    P.song.slot[2].scene = 0;
    P.song.slot[2].rep = 4;
    P.song.slot[0].rise = 2;          /* 2 bars into slot 2, its tail a bar */
    slot_tail_set(&P.song.slot[0], 2);
    P.song.slot[1].rise = 3;          /* 4 bars into slot 3 (back across slot 2, into slot 1), its tail cut */
    S.song_on = 1;
    start();
    CHECK(rise_is(0, 0, 0, 0) && rise_is(15, 0, 0, 0));
    /* the rise into slot 3 reaches back 4 bars (slot 2 is one): from sixteenth 16; the nearer one, into slot 2,
     * takes over at its own start */
    CHECK(rise_is(16, 1, 0, 64) && rise_is(31, 1, 15, 64));
    CHECK(rise_is(32, 1, 0, 32) && rise_is(63, 1, 31, 32));
    /* slot 2 (a bar): its tail would run, but the rise into slot 3 goes on: the rise wins */
    CHECK(rise_is(64, 1, 48, 64) && rise_is(79, 1, 63, 64));
    CHECK(rise_is(80, 0, 0, 0) && rise_is(140, 0, 0, 0));   /* slot 3: cut, then nothing ahead (the song ends) */
    stop();
    CHECK(S.rise_kind == 0);
    /* a tail: slot 2 longer now, a bar of tail from its start */
    P.song.slot[1].rep = 8;
    P.song.slot[1].rise = 0;
    S.song_pos = 0;
    start();
    CHECK(rise_is(64, 2, 0, 16) && rise_is(79, 2, 15, 16) && rise_is(80, 0, 0, 0));
    stop();
    printf("ok %s\n", cur);
}

static void t_fill(void)
{
    int n, i;
    cur = "fill";
    /* the song: scene 0 for two bars and one more (the same scene: no change), then scene 1. NOT FILL plays bars
     * 1 and 2, FILL bar 3 alone; track 2's 2-bar pattern plays LAST on its second pass (bar 3, cut short) */
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->cond = COND_NFILL;
    note(0, 12, 62, 100);
    st(0, 12)->cond = COND_FILL;
    tp_len_set(&P.pat[1][0], 32);
    note(1, 0, 50, 100);
    st(1, 0)->cond = COND_LAST;
    note(1, 16, 51, 100);
    st(1, 16)->cond = COND_LAST;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.scene[1].pat[1] = 1;
    P.song.len = 3;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 0;
    P.song.slot[1].rep = 1;
    P.song.slot[2].scene = 1;
    P.song.slot[2].rep = 1;
    S.song_on = 1;
    start();
    run_to(T16(48) - L16 / 2);
    CHECK(ons_in(0, 60, 0, 48) == 2 && ons_in(0, 60, 32, 48) == 0);
    CHECK(ons_in(0, 62, 0, 48) == 1 && ons_in(0, 62, 44, 45) == 1);
    CHECK(ons_in(1, 0, 0, 48) == 1 && ons_in(1, 50, 32, 33) == 1);
    /* the song's loop back to scene 0 is a change too: bar 4 (scene 1, empty) is its fill bar; bar 5 is scene 0's
     * first again */
    run_to(T16(80) - L16 / 2);
    CHECK(ons_in(0, 60, 64, 80) == 1);
    stop();
    /* a scene cued to the bar line: FILL from the cue to the bar line (step 5 is before it, step 13 after) */
    reset();
    note(0, 4, 60, 100);
    st(0, 4)->cond = COND_FILL;
    note(0, 12, 62, 100);
    st(0, 12)->cond = COND_FILL;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    start();
    run_to(T16(6) + L16 / 2);
    seq_cue_scene(&S, 1, 0);
    run_to(T16(16) - L16 / 2);
    CHECK(ons_in(0, 60, 0, 16) == 0 && ons_in(0, 62, 12, 13) == 1);
    stop();
    /* cued to the pattern's end (32 steps): the last 16 sixteenths */
    reset();
    tp_len_set(&P.pat[0][0], 32);
    note(0, 8, 60, 100);
    st(0, 8)->cond = COND_FILL;
    note(0, 24, 62, 100);
    st(0, 24)->cond = COND_FILL;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    start();
    run_to(T16(2) + L16 / 2);
    seq_cue_scene(&S, 1, 1);
    run_to(T16(32) - L16 / 2);
    CHECK(ons_in(0, 60, 0, 32) == 0 && ons_in(0, 62, 24, 25) == 1);
    stop();
    /* no change coming: FILL and LAST never, NOT FILL always */
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->cond = COND_FILL;
    note(0, 4, 61, 100);
    st(0, 4)->cond = COND_LAST;
    note(0, 8, 62, 100);
    st(0, 8)->cond = COND_NFILL;
    start();
    run_to(T16(64) - L16 / 2);
    CHECK(ons_in(0, 60, 0, 64) == 0 && ons_in(0, 61, 0, 64) == 0 && ons_in(0, 62, 0, 64) == 4);
    stop();
    /* FILL 50 %: a change every bar (two scenes on the same pattern), about half of them */
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->cond = COND_FILL + 2;
    P.scene[1].used = 1;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 1;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    S.song_on = 1;
    start();
    for (n = 0, i = 0; i < 300; i++) {           /* (a bar at a time: the log would fill) */
        run_to(T16(16 * i + 16) - L16 / 2);
        n += ons_in(0, 60, 16 * (uint32_t)i, 16 * (uint32_t)i + 16);
        nev = 0;
    }
    CHECK(n > 110 && n < 190);
    stop();
    printf("ok %s\n", cur);
}
/* a kit sound's own FILL: the hat only in the bar before the change, the kick every bar */
static void t_hit_fill(void)
{
    cur = "hit fill";
    kit_reset();
    note(0, 12, 1, 100);
    note(0, 12, 3, 100);
    hit_set(0, 12, 3, COND_FILL, 0, 0, 0, 0);
    P.scene[1].used = 1;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 2;
    S.song_on = 1;
    start();
    run_to(T16(64) - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 2);
    CHECK(hits_of(3, T16(28) - L16 / 2, T16(29)) == 1 && hits_of(3, T16(60) - L16 / 2, T16(61)) == 1);
    printf("ok %s\n", cur);
}

static void t_hit_cond(void)
{
    int i, together = 1;
    cur = "hit cond";
    kit_reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 1, 100);                           /* the kick on 1:2, the hat always */
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, COND_AB + 0, 0, 0, 0, 0);
    start();
    run(8 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 8);
    CHECK(near(hit_n(1, 1)->t, 2 * L16, 2));
    /* a chance on the hat alone, the kick plain: the kick every pass, the hat about half */
    stop();
    kit_reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 50, 0, 0, 0, 0);
    start();
    run(400 * L16);
    CHECK(hits_of(1, 0, ~0u) >= 399 && hits_of(3, 0, ~0u) > 150 && hits_of(3, 0, ~0u) < 250);
    /* the step's own chance (no hit of its own): its sounds together, as before */
    stop();
    kit_reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    st(0, 0)->cond = 50;
    start();
    run(400 * L16);
    CHECK(hits_of(1, 0, ~0u) > 150 && hits_of(1, 0, ~0u) < 250);
    for (i = 0; i < 400; i++)
        together &= hits_of(1, (uint32_t)i * L16 + L16 / 2, (uint32_t)(i + 1) * L16 + L16 / 2) ==
                    hits_of(3, (uint32_t)i * L16 + L16 / 2, (uint32_t)(i + 1) * L16 + L16 / 2);
    CHECK(together);
    /* a sound with its own beside the step's chance: the step's leaves it alone */
    stop();
    kit_reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    st(0, 0)->cond = COND_AB + 1;                 /* 2:2: the hat on the second of two */
    hit_set(0, 0, 1, COND_AB + 0, 0, 0, 0, 0);    /* the kick on the first */
    start();
    run(8 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 4 && hit_n(1, 0)->t < 4 && near(hit_n(3, 0)->t, L16, 2));
    /* a skip trigger of its own */
    stop();
    kit_reset();
    tp_len_set(&P.pat[0][0], 1);
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 0, SC_SKIP, SK_VAL(2, 0), 0, 0);   /* the hat every third pass */
    start();
    run(9 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 9 && hits_of(3, 0, ~0u) == 3 && near(hit_n(3, 0)->t, 2 * L16 + 1, 2));
    printf("ok %s\n", cur);
}

static void t_hit_flam(void)                      /* the snare flams, the kick beside it hits once, on the step */
{
    cur = "hit flam";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 2, 100);
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);        /* 4/32 of a step */
    start();
    run(L16 - L16 / 4);
    CHECK(hits_of(1, 0, ~0u) == 1 && hit_n(1, 0)->t < 4 && hit_n(1, 0)->b == 100);
    CHECK(hits_of(2, 0, ~0u) == 2 && hit_n(2, 0)->t < 4 && hit_n(2, 0)->b == 55);
    CHECK(near(hit_n(2, 1)->t, L16 / 8, 2) && hit_n(2, 1)->b == 100);
    printf("ok %s\n", cur);
}

static void t_hit_multiply(void)                  /* the hat in four, the snare flams, the kick once: on one step */
{
    cur = "hit multiply";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 2, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 0, SC_MULTIPLY, 3, 0, 0);
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);
    note(0, 1, 3, 100);                           /* the next step's hat: once */
    start();
    run(2 * L16 - L16 / 4);
    CHECK(hits_of(1, 0, ~0u) == 1 && hits_of(2, 0, ~0u) == 2);
    CHECK(hits_of(3, 0, L16 - 4) == 4 && hits_of(3, L16 - 4, ~0u) == 1);
    CHECK(near(hit_n(3, 1)->t, L16 / 4, 2) && near(hit_n(3, 2)->t, L16 / 2, 2) && near(hit_n(3, 3)->t, 3 * L16 / 4, 2));
    CHECK(near(hit_n(2, 1)->t, L16 / 8, 2));
    printf("ok %s\n", cur);
}

static void t_hit_pulse(void)                     /* the kick's own pulse: it repeats, the hat on the step does not */
{
    cur = "hit pulse";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 80);
    hit_set(0, 0, 1, 0, SC_PULSE, 1, 0, 0);       /* three: steps 1-3 */
    note(0, 1, 2, 90);                            /* a snare on step 2: plays */
    note(0, 2, 1, 100);                           /* a kick on step 3: covered, the pulse's stands for it */
    note(0, 4, 1, 100);                           /* and on 5: where it was */
    start();
    run(5 * L16 + 10);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 1 && hits_of(2, 0, ~0u) == 1);
    CHECK(near(hit_n(1, 1)->t, L16, 2) && near(hit_n(1, 2)->t, 2 * L16 + 1, 2) && near(hit_n(1, 3)->t, 4 * L16 + 2, 2));
    /* a hold of its own: the kick's gate over the steps it covers, the hat's its own */
    stop();
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, 0, SC_HOLD, 1, 0, 0);
    note(0, 1, 1, 100);                           /* covered */
    start();
    run(4 * L16);
    CHECK(hits_of(1, 0, ~0u) == 1 && hits_of(3, 0, ~0u) == 1);
    printf("ok %s\n", cur);
}

static void t_hit_velocity(void)                  /* a velocity trick on the kick alone */
{
    cur = "hit velocity";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, 0, SC_VELOCITY, 0, 0, 0);    /* 4 */
    start();
    run(L16 / 2);
    CHECK(hit_n(1, 0)->b == 4 && hit_n(3, 0)->b == 100);
    /* the jump on a hit: when the hit plays (its 1:2), the track jumps */
    stop();
    kit_reset();
    tp_len_set(&P.pat[0][0], 4);
    note(0, 0, 3, 100);
    note(0, 1, 1, 100);
    note(0, 1, 3, 100);
    note(0, 2, 3, 100);
    note(0, 3, 3, 100);
    hit_set(0, 1, 1, COND_AB + 0, SC_JUMP, 5, 0, 0);   /* the kick on step 2 jumps back, on the first of two passes */
    start();
    run(10 * L16 - L16 / 2);
    /* steps 1 2 (jump) 1 2 (no: pass 2) 3 4 | 1 2 (pass 3: jump) 1 2 = kicks on 2 at steps 0..9: the first, the third */
    CHECK(hits_of(1, 0, ~0u) == 2 && hits_of(3, 0, ~0u) == 10);
    printf("ok %s\n", cur);
}

static void t_hit_rec(void)                       /* a sound recorded back onto a step: none of its old settings there */
{
    int lh, lv;
    cur = "hit rec";
    kit_reset();
    tp_len_set(&P.pat[0][0], 4);
    note(0, 0, 3, 100);                           /* the hat on step 1; the kick taken off it, its flam and velocity left */
    hit_set(0, 0, 1, 0, SC_FLAM, 3, 0, 0);
    lh = lane_find(P.lane, 0, 0, (int)LANE_HIT0, 0);
    lv = lane_alloc(P.lane, 0, 0, (int)LANE_VEL0, 0);
    P.lane[lv].val[0] = 30;
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);        /* the snare's (not on the step either), left alone */
    S.rec = 1;
    start();
    run(4 * L16 + 50);                            /* step 1 again, just past */
    seq_key(&S, 0, 1, 1, 90);
    run(10);
    seq_key(&S, 0, 1, 0, 0);
    run(10);
    CHECK(kit_has(st(0, 0), 1) && P.lane[lh].val[0] == LOCK_NONE && P.lane[lv].val[0] == LOCK_NONE);
    CHECK(step_hit(&P, 0, 0, 0, 1) != 0);
    /* a sound already on the step keeps its own */
    hit_set(0, 0, 3, COND_AB, 0, 0, 0, 0);
    run(4 * L16 - 70);
    seq_key(&S, 0, 3, 1, 90);
    run(10);
    seq_key(&S, 0, 3, 0, 0);
    run(10);
    CHECK(step_hit(&P, 0, 0, 0, 2) && step_hit(&P, 0, 0, 0, 2)->cond == COND_AB);
    printf("ok %s\n", cur);
}


/* ------------------------------------------------------- the MOD track --- */
#define BAR (16u * L16)
static int lock_val(int trk, int param, uint32_t t)   /* the last lock sent to (trk, param) by time t, -1 none */
{
    int v = -1;
    for (int i = 0; i < nev && ev[i].t <= t; i++)
        if (ev[i].kind == E_LOCK && ev[i].trk == trk && ev[i].a == param)
            v = ev[i].b;
    return v;
}
static int locks_in(int trk, int param, uint32_t from, uint32_t to)   /* locks sent to (trk, param) in [from, to) */
{
    int n = 0;
    for (int i = 0; i < nev; i++)
        n += ev[i].kind == E_LOCK && ev[i].trk == trk && ev[i].a == param && ev[i].t >= from && ev[i].t < to;
    return n;
}
/* as engine_render: each block's first call (k 0: the MOD glides' values are sent there), then its stretches */
static void mrun(uint32_t n)
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        seq_advance(&S, 0, &sink);
        run(b);
        n -= b;
    }
}
static void mrun_to(uint32_t t) { mrun(t > now ? t - now : 0); }
/* MOD pattern pat: len steps of scale; scene sc plays it */
static int mod_lane(int pat, int len, int scale, int sc, int tgt, int param, int glide)
{
    int k;
    md_len_set(&P.mod[pat], len);
    P.mod[pat].scale = (uint8_t)scale;
    P.scene_mod[sc] = (uint8_t)(pat + 1);
    k = mod_lane_add(P.lane, pat, tgt, param, glide);
    if (k < 0)
        fail("mod_lane_add");
    return k;
}
/* a MOD pattern past 64 steps (format 37): its values past step 64 in its later pages' lanes; a glide across a page */
static void t_mod_pages(void)
{
    int k, j;
    cur = "mod pages";
    reset();
    par[0][TP_CUT] = 64;
    k = mod_lane(0, 256, TS_1, 0, 0, TP_CUT, 1);     /* 256 sixteenths: 20 on step 1, 100 on step 129, 40 on 201 */
    P.lane[k].val[0] = 20;
    j = mod_lane_pgw(P.lane, k, 128);
    CHECK(j >= 0 && j != k && lane_page(&P.lane[j]) == 2 && mod_lane_pgw(P.lane, k, 150) == j);
    P.lane[j].val[LV(128)] = 100;
    P.lane[mod_lane_pgw(P.lane, k, 200)].val[LV(200)] = 40;
    {
        uint8_t ix[NMODL];
        CHECK(mod_lanes(P.lane, 0, ix) == 1 && ix[0] == k && mod_val_at(P.lane, k, 128) == 100 &&
              mod_val_at(P.lane, k, 64) == LOCK_NONE && lane_count(P.lane) == 3);
    }
    start();
    mrun(257 * L16 + 100);
    CHECK(lock_val(0, TP_CUT, 0) == 20);
    CHECK(abs(lock_val(0, TP_CUT, 64 * L16 + 32) - 60) <= 1);   /* half way to step 129 (across the second page) */
    CHECK(lock_val(0, TP_CUT, 128 * L16 + 100) == 100);
    CHECK(lock_val(0, TP_CUT, 200 * L16 + 150) == 40);
    CHECK(lock_val(0, TP_CUT, 256 * L16 + 200) == 20);          /* the next pass */
    stop();
    mod_lane_drop(P.lane, k, 0);                                /* removed: every page's lane */
    CHECK(lane_count(P.lane) == 0);
    printf("ok %s\n", cur);
}
/* a track's group (Play 2's GROUP, seq_trk_t perc): a kit drums; a slice track drums by its engine; set, either way */
static void t_groups(void)
{
    cur = "groups";
    reset();
    par[1][TP_ENGINE] = EG_SLICE;
    par[2][TP_ENGINE] = EG_DRUMLINE;
    CHECK(!seq_is_perc(&S, 0) && seq_is_perc(&S, 1) && seq_is_perc(&S, 2));
    CHECK(punch_group_of(&S, 1) == 0 && punch_group_of(&S, 0) == 1);
    S.t[1].perc = 2;                                 /* the slice track melodic, a knit drums */
    S.t[0].perc = 1;
    CHECK(seq_is_perc(&S, 0) && !seq_is_perc(&S, 1) && punch_group_of(&S, 1) == 1);
    S.t[2].perc = 2;                                 /* (a kit stays drums) */
    CHECK(seq_is_perc(&S, 2));
    printf("ok %s\n", cur);
}
static void t_mod_glide(void)
{
    int k;
    cur = "mod glide";
    reset();
    par[0][TP_CUT] = 64;
    /* four steps of a bar each: 20 on the first, 100 on the third, a glide */
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 1);
    P.lane[k].val[0] = 20;
    P.lane[k].val[2] = 100;
    start();
    mrun(5 * BAR + 100);
    CHECK(lock_val(0, TP_CUT, 0) == 20);
    CHECK(abs(lock_val(0, TP_CUT, BAR / 2) - 40) <= 1);   /* a quarter of the way: 20 + 80 / 4 */
    CHECK(abs(lock_val(0, TP_CUT, BAR) - 60) <= 1);       /* the bar between: half way */
    CHECK(abs(lock_val(0, TP_CUT, 3 * BAR / 2) - 80) <= 1);
    CHECK(lock_val(0, TP_CUT, 2 * BAR + 100) == 100);
    CHECK(locks_in(0, TP_CUT, 2 * BAR + 100, 4 * BAR) == 0);   /* past the last value: it holds */
    CHECK(lock_val(0, TP_CUT, 4 * BAR + 100) == 20);       /* the next pass */
    /* every value of the ramp on the way, one at a time (a glide, not a jump) */
    {
        int last = 20, ok = 1;
        for (int i = 0; i < nev && ev[i].t < 2 * BAR + 10; i++)
            if (ev[i].kind == E_LOCK && ev[i].trk == 0 && ev[i].a == TP_CUT) {
                ok &= ev[i].b >= last && ev[i].b <= last + 1;
                last = ev[i].b;
            }
        CHECK(ok && last == 100);
    }
    printf("ok %s\n", cur);
}
/* a slice track's slices: custom only from the knob or a step's own lock. Lanes left from another engine's KNOB 2:
 * a MOD lane on or gliding past its value (4) and a shaped pattern's ramp past it send 32's (3); a lock of custom, and
 * a ramp from or to one, and any other engine, send 4 */
static int locks_of(int trk, int param, int v)
{
    int n = 0;
    for (int i = 0; i < nev; i++)
        n += ev[i].kind == E_LOCK && ev[i].trk == trk && ev[i].a == param && ev[i].b == v;
    return n;
}
static void t_slice_custom_lanes(void)
{
    int k, e, at4 = 0;
    cur = "slice custom lanes";
    for (e = 1; e >= 0; e--) {                   /* 1 knit, then 0 slice */
        reset();
        par[0][TP_ENGINE] = e ? EG_KNIT : EG_SLICE;
        k = mod_lane(0, 4, TS_16, 0, 0, TP_E2, 1);
        P.lane[k].val[0] = 0;
        P.lane[k].val[1] = 20;
        P.lane[k].val[2] = SL_CUSTOM;
        start();
        mrun(3 * BAR);
        CHECK(locks_of(0, TP_E2, 5) >= 1 && (locks_of(0, TP_E2, SL_CUSTOM) > 0) == e);
        stop();
        reset();                                 /* a pattern's lanes: a ramp 0 to 20 and back */
        par[0][TP_ENGINE] = e ? EG_KNIT : EG_SLICE;
        P.pat[0][0].shape = 100;
        k = lane_alloc(P.lane, 0, 0, TP_E2, 0);
        P.lane[k].val[0] = 0;
        P.lane[k].val[8] = 20;
        start();
        mrun(2 * BAR);
        CHECK(locks_of(0, TP_E2, 5) >= 1 && (locks_of(0, TP_E2, SL_CUSTOM) > 0) == e);
        at4 = 0;                                 /* (each engine's own moment: the first lock at custom's number or past it;
                                                  * the sequencer sends the ramp as it is, the synth clamps it) */
        for (k = 0; k < nev && !at4; k++)
            if (ev[k].kind == E_LOCK && ev[k].trk == 0 && ev[k].a == TP_E2 && ev[k].b >= SL_CUSTOM)
                at4 = (int)ev[k].t;
        CHECK(at4 > 0 && lock_val(0, TP_E2, (uint32_t)at4 - 1u) == SL_CUSTOM - 1 &&   /* (3 until then) */
              lock_val(0, TP_E2, (uint32_t)at4) >= SL_CUSTOM && (e ? lock_val(0, TP_E2, (uint32_t)at4) == SL_CUSTOM : 1));
        stop();
        reset();                                 /* a ramp that ends on custom's lock: it arrives there, not before */
        par[0][TP_ENGINE] = e ? EG_KNIT : EG_SLICE;
        P.pat[0][0].shape = 100;
        k = lane_alloc(P.lane, 0, 0, TP_E2, 0);
        P.lane[k].val[0] = 0;
        P.lane[k].val[8] = SL_CUSTOM;
        st(0, 8)->comp = SC_SKIP_LOCK;           /* (its locks skipped on the first pass: the ramp's end sends it) */
        st(0, 8)->cval = SK_VAL(1, 0);
        start();
        mrun_to(BAR / 2 - 600);
        CHECK(lock_val(0, TP_E2, now) == SL_CUSTOM - 1 && !locks_of(0, TP_E2, SL_CUSTOM));
        mrun_to(BAR / 2 + 600);              /* (a ramp moves at a block's start) */
        CHECK(lock_val(0, TP_E2, now) == SL_CUSTOM);
        stop();
        reset();                                 /* custom's own lock, shaped: as it was */
        par[0][TP_ENGINE] = e ? EG_KNIT : EG_SLICE;
        P.pat[0][0].shape = 100;
        k = lane_alloc(P.lane, 0, 0, TP_E2, 0);
        P.lane[k].val[0] = SL_CUSTOM;
        P.lane[k].val[8] = 0;
        start();
        mrun(BAR / 2);
        CHECK(lock_val(0, TP_E2, 0) == SL_CUSTOM && lock_val(0, TP_E2, BAR / 16) == SL_CUSTOM);
        mrun_to(BAR + 100);
        CHECK(lock_val(0, TP_E2, BAR + 100) == SL_CUSTOM);
        stop();
    }
    printf("ok %s\n", cur);
}
/* a track's slice points (pattern.h LANE_CUTS) are in the pool and nothing here plays or edits them: every lane helper
 * over every track, pattern, step and MOD pattern; the sequencer with them beside locks and a MOD lane; a slot going
 * from a lock to points and back, with another generation and (a project loaded) with the same one */
static int cuts_lane(int trk, uint8_t v)
{
    int k = lane_alloc(P.lane, (int)LANE_CUTS + trk, 0, LANE_CUT, 0);
    for (int i = 0; i < PAGE_STEPS; i++)
        P.lane[k].val[i] = (uint8_t)(v + i);
    return k;
}
static int far_locks(void)                       /* locks sent to no parameter of no track */
{
    int n = 0;
    for (int i = 0; i < nev; i++)
        n += ev[i].kind == E_LOCK && (ev[i].trk > MODT_MST || ev[i].a >= NTP);
    return n;
}
static void t_cuts_lanes(void)
{
    static lane_t was[NLANE];
    uint8_t ix[NMODL];
    int k, n;
    cur = "slice points' lanes";
    reset();
    for (k = 0; k < NTRK; k++)
        CHECK(cuts_lane(k, (uint8_t)k) == k && lane_is_cuts(&P.lane[k]) && !lane_is_mod(&P.lane[k]));
    CHECK(lane_count(P.lane) == NTRK && lane_alloc(P.lane, (int)LANE_CUTS + 3, 0, LANE_CUT, 0) == 3);
    P.lane[NTRK].trk = LANE_CUTS + NTRK;         /* past the tracks, another pattern, another parameter: none */
    P.lane[NTRK].param = LANE_CUT;
    CHECK(!lane_is_cuts(&P.lane[NTRK]));
    P.lane[NTRK].trk = LANE_CUTS, P.lane[NTRK].pat = 1;
    CHECK(!lane_is_cuts(&P.lane[NTRK]));
    P.lane[NTRK].pat = 0, P.lane[NTRK].param = LANE_POOL;
    CHECK(!lane_is_cuts(&P.lane[NTRK]));
    for (k = 0; k < NLANE; k++)
        was[k] = P.lane[k];
    for (int t = 0; t < NALLTRK + 2; t++)
        for (int pt = 0; pt < NPATT; pt++) {
            for (int s = 0; s < NSTEP; s++) {
                CHECK(!step_has_lock(P.lane, t, pt, s) && !step_tune(P.lane, t, pt, s));
                for (int snd = 0; snd < NDRUM; snd++)
                    CHECK(step_tune_own(P.lane, t, pt, s, snd) == LOCK_NONE && !step_vel(P.lane, t, pt, s, snd) &&
                          !step_hit(&P, t, pt, s, snd));
                step_clear_locks(P.lane, t, pt, s);
            }
            CHECK(!lane_pool_get(P.lane, t, pt) && lane_find(P.lane, t, pt, LANE_CUT, 0) < 0);
            pattern_clear_locks(P.lane, t, pt);
            lane_pool_set(P.lane, t, pt, 0);
            lane_pool_free(P.lane, t);
            CHECK(!mod_lanes(P.lane, pt, ix));
            for (int p = 0; p < NTP; p++)
                CHECK(mod_lane_find(P.lane, pt, t, p) < 0);
            CHECK(mod_lane_find(P.lane, pt, t, LANE_CUT) < 0);
        }
    CHECK(!memcmp(was, P.lane, sizeof was));
    for (k = 8; k < NLANE; k++)
        lane_alloc(P.lane, 0, k & 7, k, 0);
    CHECK(lane_count(P.lane) == NLANE && lane_alloc(P.lane, 1, 0, TP_CUT, 0) < 0);
    patterns_init(&P);
    CHECK(!lane_count(P.lane));

    reset();                                     /* playing: points on every track, a lock and a MOD lane */
    for (k = 0; k < NTRK; k++) {
        cuts_lane(k, (uint8_t)(k + 1));
        st(k, 0)->note[0] = 60;
        st(k, 0)->vel = 100;
    }
    P.pat[0][0].shape = 100;
    k = lane_alloc(P.lane, 0, 0, TP_CUT, 0);
    P.lane[k].val[0] = 30;
    P.lane[k].val[8] = 90;
    k = mod_lane(0, 4, TS_16, 1, 1, TP_RES, 1);
    P.lane[k].val[0] = 10;
    P.lane[k].val[2] = 90;
    for (k = 0; k < NLANE; k++)
        was[k] = P.lane[k];
    start();
    mrun(2 * BAR);
    seq_mod_hand(&S, 1, TP_RES);
    mrun(BAR);
    stop();
    mrun(BAR / 16);
    for (k = n = 0; k < nev; k++)
        n += ev[k].kind == E_LOCK;
    CHECK(n > 8 && !far_locks() && !memcmp(was, P.lane, sizeof was));
    for (k = 0; k < NTRK; k++)
        CHECK(S.lrt[k].applied == LOCK_NONE && !S.lrt[k].ramp);

    for (int same = 0; same < 2; same++)         /* a lock's slot becomes points: 0 cleared and allocated between two
                                                  * blocks, 1 replaced with the same generation (a project loaded) */
        for (int how = 0; how < 2; how++) {      /* 0 found while playing, 1 at the stop */
            reset();
            k = lane_alloc(P.lane, 2, 0, TP_CUT, 0);
            P.lane[k].val[0] = 30;
            st(2, 0)->note[0] = 60;
            st(2, 0)->vel = 100;
            start();
            mrun(BAR / 4);
            CHECK(lock_val(2, TP_CUT, now) == 30);
            n = P.lane[k].gen;
            lane_clear(P.lane, k);
            CHECK(cuts_lane(2, 1) == k && P.lane[k].gen != (uint8_t)n);
            if (same)
                P.lane[k].gen = (uint8_t)n;
            if (how)
                stop();
            mrun(BAR / 4);
            CHECK(lock_val(2, TP_CUT, now) == LOCK_NONE && !far_locks() && S.lrt[k].applied == LOCK_NONE);
            if (!how) {                          /* and back: the slot's new lock plays */
                n = P.lane[k].gen;
                lane_clear(P.lane, k);
                CHECK(lane_alloc(P.lane, 2, 0, TP_RES, 0) == k && P.lane[k].gen != (uint8_t)n);
                P.lane[k].val[0] = 44;
                mrun(BAR);
                CHECK(lock_val(2, TP_RES, now) == 44 && !far_locks());
                stop();
            }
        }
    printf("ok %s\n", cur);
}
static void t_mod_step(void)
{
    int k;
    cur = "mod step";
    reset();
    k = mod_lane(0, 4, TS_4, 0, 0, TP_RES, 0);
    P.lane[k].val[1] = 90;
    P.lane[k].val[3] = 30;
    start();
    mrun(16 * L16 + 100);
    CHECK(locks_in(0, TP_RES, 0, 4 * L16) == 0);          /* before the first value: nothing */
    CHECK(lock_val(0, TP_RES, 4 * L16 + 100) == 90);
    CHECK(locks_in(0, TP_RES, 4 * L16 + 100, 12 * L16) == 0);   /* a step lane jumps, then holds */
    CHECK(lock_val(0, TP_RES, 12 * L16 + 100) == 30);
    CHECK(locks_in(0, TP_RES, 12 * L16 + 100, 16 * L16 + 100) == 0);   /* the next pass: held till step 2 */
    printf("ok %s\n", cur);
}
static void t_mod_before_first(void)
{
    int k;
    cur = "mod before first";
    reset();
    par[0][TP_CUT] = 40;
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 1);           /* a glide whose first value is on step 3: from the knob */
    P.lane[k].val[2] = 100;
    start();
    mrun(3 * BAR);
    CHECK(lock_val(0, TP_CUT, 10) == 40);
    CHECK(abs(lock_val(0, TP_CUT, BAR) - 70) <= 1);
    CHECK(lock_val(0, TP_CUT, 2 * BAR + 100) == 100);
    printf("ok %s\n", cur);
}
static void t_mod_hand(void)
{
    int k;
    cur = "mod hand";
    reset();
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 1);
    P.lane[k].val[0] = 20;
    P.lane[k].val[2] = 100;
    start();
    mrun(BAR / 2);
    seq_mod_hand(&S, 0, TP_CUT);                          /* the knob turned: the knob's value, at once */
    mrun(10);
    CHECK(lock_val(0, TP_CUT, BAR / 2 + 100) == LOCK_NONE);
    CHECK(locks_in(0, TP_CUT, BAR / 2 + 100, 2 * BAR) == 0);   /* the hand has it until the next value */
    mrun(2 * BAR);
    CHECK(lock_val(0, TP_CUT, 2 * BAR + 100) == 100);
    printf("ok %s\n", cur);
}
static void t_mod_over_lock(void)
{
    int k, l;
    cur = "mod over lock";
    reset();
    for (int i = 0; i < 16; i++)
        note(0, i, 60, 100);
    l = lane_alloc(P.lane, 0, 0, TP_CUT, 0);                  /* the pattern's own lock on every step: 10 */
    for (int i = 0; i < 16; i++)
        P.lane[l].val[i] = 10;
    k = mod_lane(0, 4, TS_4, 0, 0, TP_CUT, 0);
    P.lane[k].val[0] = 70;
    start();
    mrun(8 * L16);
    CHECK(lock_val(0, TP_CUT, 8 * L16) == 70);            /* the MOD lane wins over the lock */
    CHECK(locks_in(0, TP_CUT, 10, 8 * L16) == 0);
    S.mute |= 1u << MOD_BIT;                               /* muted: the pattern's lock plays again */
    mrun(8 * L16);
    CHECK(lock_val(0, TP_CUT, 16 * L16) == 10);
    CHECK(P.lane[l].val[3] == 10);                         /* (the pattern's lane is as it was) */
    printf("ok %s\n", cur);
}
static void t_mod_scene(void)
{
    int k, k2;
    cur = "mod scene";
    reset();
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 0);           /* 10 20 30 40, a bar each, in scenes 1 and 2 */
    for (int i = 0; i < 4; i++)
        P.lane[k].val[i] = (uint8_t)(10 * (i + 1));
    P.scene[1] = P.scene[0];
    P.scene_mod[1] = 1;
    k2 = mod_lane(1, 4, TS_16, 2, 1, TP_RES, 0);          /* scene 3: another pattern, another target */
    P.lane[k2].val[0] = 77;
    P.scene[2] = P.scene[0];
    P.song.len = 3;
    P.song.slot[0].scene = 0, P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1, P.song.slot[1].rep = 2;
    P.song.slot[2].scene = 2, P.song.slot[2].rep = 2;
    S.song_on = 1;
    start();
    mrun(6 * BAR + 100);
    CHECK(lock_val(0, TP_CUT, BAR + 100) == 20);
    CHECK(lock_val(0, TP_CUT, 2 * BAR + 100) == 30);       /* the next slot, the same MOD pattern: it carries on */
    CHECK(lock_val(0, TP_CUT, 3 * BAR + 100) == 40);
    CHECK(lock_val(1, TP_RES, 4 * BAR + 100) == 77);       /* scene 3's pattern, from its step 1 */
    CHECK(lock_val(0, TP_CUT, 4 * BAR + 300) == LOCK_NONE);   /* what it doesn't target: the knob's again */
    CHECK(locks_in(0, TP_CUT, 4 * BAR + 300, 6 * BAR - 100) == 0);
    CHECK(lock_val(1, TP_RES, 6 * BAR + 300) == LOCK_NONE);   /* the song round again: scene 1's from its step 1 */
    CHECK(lock_val(0, TP_CUT, 6 * BAR + 100) == 10);
    /* a scene cued with the same MOD pattern: no restart; with another (the same target): carries on from the value */
    reset();
    k = mod_lane(0, 8, TS_16, 0, 0, TP_CUT, 1);           /* P1: 0 .. 80 over 8 bars */
    P.lane[k].val[0] = 0;
    P.lane[k].val[7] = 70;
    P.scene[1] = P.scene[0];
    P.scene_mod[1] = 1;
    k2 = mod_lane(1, 4, TS_16, 2, 0, TP_CUT, 1);          /* P2 on the same target: its first value on step 3 */
    P.lane[k2].val[2] = 120;
    P.scene[2] = P.scene[0];
    start();
    mrun(2 * BAR + 100);
    seq_cue_scene(&S, 1, 0);
    mrun_to(4 * BAR + 100);
    CHECK(abs(lock_val(0, TP_CUT, 4 * BAR + 100) - 40) <= 1);   /* scene 2 at bar 3: P1 went on (4 bars of 7) */
    seq_cue_scene(&S, 2, 0);
    mrun_to(5 * BAR + 300);
    CHECK(abs(lock_val(0, TP_CUT, 5 * BAR + 300) - 50) <= 2);   /* P2: from P1's value (50), no jump */
    CHECK(locks_in(0, TP_CUT, 5 * BAR - 300, 5 * BAR + 300) <= 2);
    mrun_to(7 * BAR + 100);
    CHECK(lock_val(0, TP_CUT, 7 * BAR + 100) == 120);      /* to P2's first value */
    printf("ok %s\n", cur);
}
static void t_mod_mute_none(void)
{
    int k, v;
    cur = "mod mute none";
    reset();
    par[0][TP_CUT] = 50;
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 1);
    P.lane[k].val[0] = 20;
    P.lane[k].val[2] = 100;
    start();
    mrun(BAR);
    v = seq_mod_value(&S, 0, TP_CUT);                      /* (the value playing: the UI's) */
    CHECK(v >= 58 && v <= 62 && v == lock_val(0, TP_CUT, now));
    S.mute |= 1u << MOD_BIT;                               /* muted half way up: the knob's value again */
    mrun(300);
    CHECK(lock_val(0, TP_CUT, now) == LOCK_NONE && seq_mod_value(&S, 0, TP_CUT) == -1);
    mrun_to(BAR + BAR / 2);
    CHECK(locks_in(0, TP_CUT, BAR + 300, BAR + BAR / 2) == 0);
    S.mute &= ~(1u << MOD_BIT);                            /* unmuted: from the knob's value on to the next value */
    mrun(300);
    CHECK(abs(lock_val(0, TP_CUT, now) - 50) <= 1);
    mrun_to(BAR + 3 * BAR / 4);
    CHECK(abs(lock_val(0, TP_CUT, now) - 75) <= 2);        /* half way from 50 to 100 */
    mrun_to(2 * BAR + 300);
    CHECK(lock_val(0, TP_CUT, now) == 100);
    /* "-": a scene with no MOD pattern; the knob's value again */
    reset();
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 0);
    P.lane[k].val[0] = 33;
    P.scene[1] = P.scene[0];
    P.scene_mod[1] = 0;
    start();
    mrun(BAR);
    CHECK(lock_val(0, TP_CUT, BAR) == 33);
    seq_cue_scene(&S, 1, 0);
    mrun(3 * BAR);
    CHECK(lock_val(0, TP_CUT, 2 * BAR + 300) == LOCK_NONE);
    CHECK(locks_in(0, TP_CUT, 2 * BAR + 300, 4 * BAR) == 0);
    stop();
    /* a lane removed while it plays: the knob's value again */
    reset();
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 0);
    P.lane[k].val[0] = 33;
    start();
    mrun(BAR);
    lane_clear(P.lane, k);
    mrun(300);
    CHECK(lock_val(0, TP_CUT, now) == LOCK_NONE);
    stop();                                                /* stopped: the knob's own again */
    CHECK(lock_val(0, TP_CUT, now) == LOCK_NONE);
    printf("ok %s\n", cur);
}
/* an edit while it plays: the glide planned again at once, from the value now to the new next value; a glide never
 * cuts the blocks (its value once a block, at the block's start) */
static void t_mod_edit(void)
{
    int k, v;
    uint32_t cuts = 0;
    cur = "mod edit";
    reset();
    k = mod_lane(0, 4, TS_16, 0, 0, TP_CUT, 1);
    P.lane[k].val[0] = 20;
    P.lane[k].val[2] = 100;
    start();
    while (now < BAR / 2) {                                /* (no notes: a block is one stretch but at a sixteenth) */
        uint32_t k2 = seq_until_event(&S, 256u);
        cuts += k2 < 256u && S.six_to_next >> 8 > k2 + 2u;
        mrun(256);
    }
    CHECK(cuts == 0);
    v = lock_val(0, TP_CUT, now);
    CHECK(abs(v - 40) <= 1);
    P.lane[k].val[2] = 30;                                 /* the next value now 30 */
    S.mod_edit = 1;
    mrun(300);
    CHECK(abs(lock_val(0, TP_CUT, now) - v) <= 1);         /* from where it was */
    mrun_to(BAR + BAR / 4);
    CHECK(abs(lock_val(0, TP_CUT, now) - (v + (30 - v) / 2)) <= 2);   /* half way to 30 */
    mrun_to(2 * BAR + 300);
    CHECK(lock_val(0, TP_CUT, now) == 30);
    P.lane[k].val[3] = 90;                                 /* a value added past it, on a step lane now */
    P.lane[k].pat &= (uint8_t)~LANE_GLIDE;
    S.mod_edit = 1;
    mrun(300);
    CHECK(lock_val(0, TP_CUT, now) == 30);
    mrun_to(3 * BAR + 300);
    CHECK(lock_val(0, TP_CUT, now) == 90);
    P.lane[k].val[0] = P.lane[k].val[2] = P.lane[k].val[3] = LOCK_NONE;   /* every value off: the knob's */
    S.mod_edit = 1;
    mrun(300);
    CHECK(lock_val(0, TP_CUT, now) == LOCK_NONE);
    printf("ok %s\n", cur);
}
/* a scene whose MOD pattern has no lane on a target, or none ("-"): the target back to its knob, and it stays there
 * (the user heard the drums' filter move in a scene whose pattern does not move it) */
static void t_mod_leave(void)
{
    int k, k2;
    cur = "mod leave";
    reset();
    k = mod_lane(0, 4, TS_16, 0, MODT_MST, MS_DFILT, 1);  /* scene 1: the drums' filter 61 -> 20 over 2 bars */
    P.lane[k].val[0] = 61;
    P.lane[k].val[2] = 20;
    P.scene[1] = P.scene[0];
    k2 = mod_lane(1, 4, TS_16, 1, 0, TP_CUT, 1);           /* scene 2: another pattern, on T1's cutoff only */
    P.lane[k2].val[0] = 30;
    P.lane[k2].val[3] = 90;
    P.scene[2] = P.scene[0];
    P.scene_mod[2] = 0;                                    /* scene 3: none */
    start();
    mrun(BAR);
    CHECK(abs(lock_val(MODT_MST, MS_DFILT, now) - 40) <= 2);
    seq_cue_scene(&S, 1, 0);
    mrun_to(2 * BAR + 300);
    CHECK(lock_val(MODT_MST, MS_DFILT, now) == LOCK_NONE);   /* the knob's at the switch */
    mrun_to(6 * BAR);
    CHECK(locks_in(MODT_MST, MS_DFILT, 2 * BAR + 300, 6 * BAR) == 0);   /* and it stays */
    CHECK(lock_val(0, TP_CUT, 6 * BAR) >= 30);
    mrun_to(6 * BAR + 300);
    seq_cue_scene(&S, 0, 0);                               /* scene 1 again (at bar 8): its glide from its step 1 */
    mrun_to(7 * BAR + 300);
    CHECK(lock_val(MODT_MST, MS_DFILT, now) == 61 && lock_val(0, TP_CUT, now) == LOCK_NONE);
    seq_cue_scene(&S, 2, 0);                               /* "-" (at bar 9): both the knobs' */
    mrun_to(8 * BAR + 300);
    CHECK(lock_val(MODT_MST, MS_DFILT, now) == LOCK_NONE);
    mrun_to(12 * BAR);
    CHECK(locks_in(MODT_MST, MS_DFILT, 8 * BAR + 300, 12 * BAR) == 0 && locks_in(0, TP_CUT, 8 * BAR + 300, 12 * BAR) == 0);
    printf("ok %s\n", cur);
}
static void t_mod_master(void)
{
    int k;
    cur = "mod master";
    reset();
    k = mod_lane(0, 4, TS_1, 0, MODT_MST, 5, 0);
    P.lane[k].val[1] = 99;
    start();
    mrun(3 * L16);
    CHECK(lock_val(MODT_MST, 5, 2 * L16) == 99);
    CHECK(mod_lane_add(P.lane, 0, MODT_MST, 5, 1) == k);   /* the same target again: the same lane */
    for (int i = 0; i < NMODL - 1; i++)
        CHECK(mod_lane_add(P.lane, 0, 1, TP_CUT + i, 0) >= 0);
    CHECK(mod_lane_add(P.lane, 0, 2, TP_CUT, 0) == -2);   /* eight a pattern */
    printf("ok %s\n", cur);
}

static int midi_ev_note(int status, int k)
{
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == E_MIDI && ev[i].a == status && !k--)
            return ev[i].b;
    return -1;
}

/* the cut at a song slot's end (#126): a held note ends as it starts, an arp stops, a key still plays, the next slot starts
 * on time */
static void t_song_cut(void)
{
    cur = "song-cut";
    for (int c = 0; c < 4; c++) {                 /* no cut; 1 beat; a bar; 1 beat on an arp */
        const int cut = c == 0 ? 0 : c == 2 ? 3 : 1, from = c == 0 ? 32 : c == 2 ? 16 : 28;
        int late = 0;
        reset();
        P.scene[1] = P.scene[0];
        P.scene[1].used = 1;
        if (c == 3) {
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_AP1] = 64;
            par[0][TP_P1] = 7;
            par[0][TP_P3] = 1;
        }
        note(0, 0, 60, 100);
        pat_stw(&P, &P.pat[0][0], 0)->len = 60;   /* (held for the whole bar) */
        P.song.len = 2;
        P.song.slot[0].rep = 2;
        P.song.slot[1].scene = 1;
        P.song.slot[1].rep = 1;
        slot_tail_set(&P.song.slot[0], cut);
        S.song_on = 1;
        start();
        run(33 * L16);
        for (int i = 0; i < nev; i++)
            if (ev[i].kind == E_ON && ev[i].t > ev[0].t + (uint32_t)from * L16 - 100 && ev[i].t < ev[0].t + 32u * L16 - 100)
                late++;
        CHECK(late == 0 || c == 0);
        CHECK(count(E_ON, 0) >= (c == 2 ? 2 : 3));
        CHECK(near(on_n(count(E_ON, 0) - 1)->t - on_n(0)->t, 32 * L16, 300));   /* the next slot, on time */
        if (c == 1)                               /* the note held through the bar: off as the cut starts */
            CHECK(near(nth(E_OFF, 0, 1)->t - on_n(0)->t, 28 * L16, 300));
    }
    printf("ok %s\n", cur);
}

static void t_heard_octave(void)
{
    cur = "heard-octave";
    /* MIDI 54 and 86 share (note & 31) == 22; both release cleanly in either order */
    for (int low_first = 0; low_first < 2; low_first++) {
        reset();
        par[0][TP_ENGINE] = EG_MIDI;
        par[0][TP_PLAYER] = PL_OFF;
        par[0][TP_BRAIN] = 0;
        seq_key(&S, 0, 54, 1, 100);
        seq_key(&S, 0, 86, 1, 100);
        run(10);
        CHECK(count(E_ON, 0) == 2 && on_n(0)->a == 54 && on_n(1)->a == 86);
        CHECK(midi_ev_note(0x90, 0) == 54 && midi_ev_note(0x90, 1) == 86);
        if (low_first) {
            seq_key(&S, 0, 54, 0, 0);
            run(10);
            CHECK(count(E_OFF, 0) == 1 && nth(E_OFF, 0, 0)->tag == on_n(0)->tag && midi_ev_note(0x80, 0) == 54);
            seq_key(&S, 0, 86, 0, 0);
            run(10);
            CHECK(count(E_OFF, 0) == 2 && nth(E_OFF, 0, 1)->tag == on_n(1)->tag && midi_ev_note(0x80, 1) == 86);
        } else {
            seq_key(&S, 0, 86, 0, 0);
            run(10);
            CHECK(count(E_OFF, 0) == 1 && nth(E_OFF, 0, 0)->tag == on_n(1)->tag && midi_ev_note(0x80, 0) == 86);
            seq_key(&S, 0, 54, 0, 0);
            run(10);
            CHECK(count(E_OFF, 0) == 2 && nth(E_OFF, 0, 1)->tag == on_n(0)->tag && midi_ev_note(0x80, 1) == 54);
        }
    }
    /* Conductor shifts while key 54 is held; key 86 pressed & released must not overwrite 54's heard note */
    reset();
    par[0][TP_ENGINE] = EG_MIDI;
    par[0][TP_PLAYER] = PL_OFF;
    par[0][TP_BRAIN] = 1;
    start();
    seq_key(&S, 0, 54, 1, 100);
    run(10);
    CHECK(count(E_ON, 0) == 1);
    const int p54 = on_n(0)->a;
    seq_brain_key(&S, 64, 1);         /* +2 degrees while 54 is held */
    run(10);
    seq_key(&S, 0, 86, 1, 100);
    run(10);
    CHECK(count(E_ON, 0) == 2);
    const int p86 = on_n(1)->a;
    CHECK(p54 != p86);
    seq_key(&S, 0, 86, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 1 && nth(E_OFF, 0, 0)->tag == on_n(1)->tag && midi_ev_note(0x80, 0) == p86);
    seq_key(&S, 0, 54, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 2 && nth(E_OFF, 0, 1)->tag == on_n(0)->tag && midi_ev_note(0x80, 1) == p54);
    printf("ok %s\n", cur);
}

/* MIDI note 0 is a note: a step moved down to it and an arp on it send its off (0 was "none" in both, and the note hung
 * on whatever the track plays, STOP or not) */
static void t_note_zero(void)
{
    cur = "note-zero";
    for (int again = 0; again < 2; again++) {     /* a step an octave down from 5; its off pending when it plays again */
        reset();
        par[0][TP_ENGINE] = EG_MIDI;
        note(0, 1, 5, 100);
        st(0, 1)->len = again ? 8 : 2;
        if (again) {
            note(0, 2, 5, 100);
            st(0, 2)->len = 2;
        }
        start();
        run(10);
        seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
        run(6 * L16);
        stop();
        run(L16);
        CHECK(count(E_ON, 0) == again + 1 && on_n(0)->a == 0);
        CHECK(midi_n(0x90) == again + 1 && midi_n(0x80) == again + 1);
    }
    for (int engine = 0; engine < 2; engine++) {  /* the arp, moved down to it, on a MIDI track and a synth */
        reset();
        par[0][TP_ENGINE] = engine ? EG_KNIT : EG_MIDI;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_AP1] = 32;
        par[0][TP_P1] = 7;
        par[0][TP_P3] = 1;
        par[0][TP_BRAIN] = 1;                     /* (the conductor three degrees down: key 5, F, sounds as 0) */
        S.brain_scale = BS_MAJOR;
        S.brain_deg = (uint8_t)-3;
        seq_key(&S, 0, 5, 1, 100);
        run(3 * L16 - L16 / 2);
        seq_key(&S, 0, 5, 0, 0);
        run(2 * L16);
        CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 0 && count(E_OFF, 0) == 3);
        CHECK(midi_n(0x90) == (engine ? 0 : 3) && midi_n(0x80) == midi_n(0x90));
    }
    printf("ok %s\n", cur);
}

int main(void)
{
    t_note_zero();
    t_heard_octave();
    t_song_cut();
    t_mod_glide();
    t_groups();
    t_mod_pages();
    t_slice_custom_lanes();
    t_cuts_lanes();
    t_mod_step();
    t_mod_before_first();
    t_mod_hand();
    t_mod_over_lock();
    t_mod_scene();
    t_mod_mute_none();
    t_mod_edit();
    t_mod_leave();
    t_mod_master();
    t_pattern_helpers();
    t_phase();
    t_cue_bar();
    t_flam();
    t_cue_scene();
    t_cue_bars();
    t_len_live();
    t_meter();
    t_weave();
    t_timing();
    t_scale();
    t_groove();
    t_length();
    t_long_page();
    t_pages();
    t_chord();
    t_pulse();
    t_pulse_kit();
    t_follow();
    t_harmony();
    t_whole();
    t_hold();
    t_multiply();
    t_velocity();
    t_ramp();
    t_random();
    t_portamento();
    t_bend();
    t_jump();
    t_direction();
    t_loop();
    t_jump_chance();
    t_skip();
    t_components();
    t_cond();
    t_fill();
    t_loop_change();
    t_riser();
    t_locks();
    t_kit11();
    t_hit_cond();
    t_hit_fill();
    t_hit_flam();
    t_hit_multiply();
    t_hit_pulse();
    t_hit_velocity();
    t_hit_rec();
    t_weave_live();
    t_scene();
    t_ghost();
    t_song();
    t_song_position();
    t_song_bars();
    t_song_end();
    t_brain();
    t_arp();
    t_arp_roll();
    t_arp_grid();
    t_maestro();
    t_strum_shapes();
    t_player_switch();
    t_step_players();
    t_wide_notes();
    t_wide_play();
    t_wide_record();
    t_wide_cond();
    t_pad();
    t_hold_player();
    t_random_player();
    t_punch_keys();
    t_duck();
    t_loops();
    t_echo();
    t_loop_release();
    t_fills();
    t_slice_throws();
    t_pitch_short_long();
    t_drum_off();
    t_punch_seq();
    t_record();
    t_rec_wait();
    t_rec_early();
    t_drum_len();
    t_ext_clock();
    t_loop_release_ext();
    t_ext_tempo();
    t_ext_cold_start();
    t_ext_loop();
    t_ext_two();
    t_transport_batch();
    t_midi_out();
    t_count_in();
    t_aux_tracks();
    printf("all sequencer tests passed\n");
    return 0;
}
