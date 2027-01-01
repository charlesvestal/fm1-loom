/* SPDX-License-Identifier: MPL-2.0 */
/* The release of a recorded note belongs to its original
 * pattern even if the scene switches to a different pattern or to PAT_NONE. */
#define main sequencer_tests
#include "seq_test.c"
#undef main

static int record_across_scene(int from, int to, int other)
{
    cur = "record-across-scene";
    reset();
    const int t = 2;  /* T3 */
    P.scene[0].pat[t] = from;
    P.scene[1].used = 1;
    P.scene[1].pat[t] = to;
    const int target = to == PAT_NONE ? 0 : to;
    if (from != target) {
        step_t *p = pat_stw(&P, &P.pat[t][target], 15);
        p->note[0] = other;
        p->vel = 94;
        p->len = 3;
    }
    seq_init(&S, &P, par);
    S.clock = SEQ_CLK_INTERNAL;
    S.rec_target = t;
    S.rec = 1;
    start();
    run(14 * L16);
    seq_cue_scene(&S, 1, 0);
    run(L16);
    CHECK(S.scene == 0 && S.ppat[t] == from && seq_rec_pos(&S, t) == 15);
    seq_key(&S, t, 60, 1, 99);
    run(2 * L16);
    CHECK(S.scene == 1 && S.rec && S.rec_note[0] == 60);
    step_t *src = pat_stw(&P, &P.pat[t][from], 15);
    step_t *dst = pat_stw(&P, &P.pat[t][target], 15);
    CHECK(src->note[0] == 60 && src->len == 0);
    CHECK(src == dst || (dst->note[0] == other && dst->len == 3));
    seq_key(&S, t, 60, 0, 0);
    run(256);
    int ok = src->len == 8 && (src == dst || dst->len == 3);
    printf("%s T3 P%d to %s, other note %d: source length %d, target length %d\n",
           ok ? "ok" : "FAIL", from + 1, to == PAT_NONE ? "-" : to ? "P2" : "P1",
           other, src->len, dst->len);
    stop();
    return !ok;
}

/* Pattern cue alone. The sustain pedal holds the recorded MIDI note across
 * the switch. P2's grid and Replace must not change its duration in P1. */
static void record_across_pattern(void)
{
    cur = "record-across-pattern";
    reset();
    const int t = 2;
    P.pat[t][1].scale = TS_2;
    S.rec_target = t;
    S.rec_replace = S.rec = 1;
    start();
    run(15 * L16);
    seq_key_midi(&S, t, 60, 1, 100);
    seq_pedal(&S, t, 1);
    run(L16 / 2);
    seq_key_midi(&S, t, 60, 0, 0);
    seq_cue_pattern(&S, t, 1);
    run(2 * L16 - L16 / 2);
    CHECK(S.scene == 0 && S.ppat[t] == 1 && S.rec_note[0] == 60);
    CHECK(!pat_has(&P.pat[t][1], 15));
    seq_pedal(&S, t, 0);
    run(256);
    CHECK(!S.rec_note[0] && st(t, 15)->note[0] == 60 && st(t, 15)->len == 8);
    CHECK(!pat_has(&P.pat[t][1], 15));
    stop();
    printf("ok %s, MIDI sustain, Replace and different grids\n", cur);
}

/* First-key start and a key near the end of a count-in both write step one.
 * Neither may write through "-" to its hidden P1, even in Replace. */
static void record_first(int countin, int off)
{
    cur = countin ? "record-count-in" : "record-first-key";
    reset();
    const int t = NTRK - 1;
    P.scene[0].pat[t] = off ? PAT_NONE : NPATT - 1;
    P.scene[1].used = 1;
    P.scene[1].pat[t] = 0;
    step_t *other = st(t, 0);
    other->note[0] = 60;
    other->len = 3;
    seq_init(&S, &P, par);
    S.clock = SEQ_CLK_INTERNAL;
    S.rec_target = t;
    S.rec_replace = off;
    S.count_in = countin;
    seq_rec(&S, countin ? 1 : 2);
    start();
    run(countin ? 16 * L16 - L16 / 4 : L16);
    seq_key(&S, t, 60, 1, 99);
    run(L16);
    CHECK(S.playing && !S.rec_wait && !S.count_in);
    CHECK(S.rec_note[0] == (off ? 0 : 60));
    if (!off)
        seq_set_scene(&S, 1);
    run(L16);
    CHECK(S.scene == (off ? 0 : 1));
    seq_key(&S, t, 60, 0, 0);
    run(256);
    CHECK(!S.rec_note[0] && other->note[0] == 60 && other->len == 3);
    if (!off)
        CHECK(pat_st(&P, &P.pat[t][NPATT - 1], 0)->len == 8);
    stop();
    printf("ok %s, %s\n", cur, off ? "no pattern" : "scene switch");
}

/* A take that grows its pattern: a note a little ahead of a new bar goes on that bar's step 1, not the pattern's, and
 * sounds once. The take's first note, just ahead of the pattern's start, goes on step 1 and the pattern stays a bar. */
static void record_early_bar(int mode)
{
    cur = "record-early-bar";
    reset();
    S.rec_target = 0;
    S.rec_auto = mode == 0;
    S.rec_extend = mode == 1;
    seq_rec(&S, 1);
    start();
    for (int i = 0; i < 16; i++) {                /* quarter notes, four bars, each a quarter step early */
        run_to((uint32_t)(i * 4 * 11025 / 2) - (i ? L16 / 4 : 0));
        seq_key(&S, 0, 48 + i, 1, 100);
        run(L16);
        seq_key(&S, 0, 48 + i, 0, 0);
    }
    run(L16);
    CHECK(count(E_ON, 0) == 16);
    stop();
    CHECK(tp_len(&P.pat[0][0]) == 64);
    for (int i = 0; i < 64; i++)
        CHECK(st(0, i)->note[0] == (i % 4 ? 0 : 48 + i / 4) && !st(0, i)->note[1]);
    reset();
    S.rec_target = 0;
    S.rec_auto = mode == 0;
    S.rec_extend = mode == 1;
    seq_rec(&S, 1);
    start();
    run(16 * L16 - L16 / 4);
    seq_key(&S, 0, 60, 1, 100);
    run(L16);
    seq_key(&S, 0, 60, 0, 0);
    run(L16);
    CHECK(count(E_ON, 0) == 1 && st(0, 0)->note[0] == 60 && tp_len(&P.pat[0][0]) == 16);
    stop();
    CHECK(st(0, 0)->note[0] == 60 && tp_len(&P.pat[0][0]) == 16);
    printf("ok %s, %s\n", cur, mode ? "extend" : "auto");
}

int main(void)
{
    int failed = record_across_scene(0, 0, 60);
    failed |= record_across_scene(0, 1, 60);
    failed |= record_across_scene(0, 1, 62);
    failed |= record_across_scene(1, PAT_NONE, 60);
    record_across_pattern();
    record_early_bar(0);
    record_early_bar(1);
    for (int countin = 0; countin < 2; countin++)
        for (int off = 0; off < 2; off++)
            record_first(countin, off);
    return failed;
}
