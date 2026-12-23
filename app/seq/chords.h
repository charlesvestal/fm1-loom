/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* Strum's CHORD knob (TP_P3, docs/superpowers/2026-12-15-strum-chord.md): held (the chord the keys last held, as
 * before), then shapes that follow the conductor's scale (built on the key a step of the scale at a time: triad 1 3 5,
 * 7th, 9th, sus2 1 2 5, sus4 1 4 5), then fixed shapes (the same semitones on every key), then cond (the
 * conductor's chord of the moment, voiced from the key; last, so the saved values before it keep their shapes). A
 * held chord is named by the shapes it matches (chord_find: the page shows it on "held") */
#ifndef LOOM_CHORDS_H
#define LOOM_CHORDS_H
#include <stdint.h>

enum { CH_HELD, CH_TRIAD, CH_7TH, CH_9TH, CH_SSUS2, CH_SSUS4, CH_FIXED, CH_COND = CH_FIXED + 13, NCHORD };
#define CH_MAX 5                                     /* a shape's notes, at most */
/* the knob's names (synth.c STRUM_P: PK_NAMES): words follow the scale, chord symbols are fixed */
static const char *const CHORD_N[NCHORD] = {"held", "triad", "7th", "9th", "sus2", "sus4",
                                            "maj", "m", "5", "6", "m6", "7", "maj7", "m7", "dim", "aug", "9", "m9", "add9",
                                            "cond"};
/* the scale shapes: steps of the scale above the root */
static const uint8_t CH_STEPS[CH_FIXED - 1][CH_MAX + 1] = {   /* (n, then the steps) */
    {3, 0, 2, 4}, {4, 0, 2, 4, 6}, {5, 0, 2, 4, 6, 8}, {3, 0, 1, 4}, {3, 0, 3, 4}};
/* the fixed shapes: semitones above the root */
static const uint8_t CH_SEMI[CH_COND - CH_FIXED][CH_MAX + 1] = {
    {3, 0, 4, 7}, {3, 0, 3, 7}, {2, 0, 7}, {4, 0, 4, 7, 9}, {4, 0, 3, 7, 9}, {4, 0, 4, 7, 10}, {4, 0, 4, 7, 11},
    {4, 0, 3, 7, 10}, {3, 0, 3, 6}, {3, 0, 4, 8}, {5, 0, 4, 7, 10, 14}, {5, 0, 3, 7, 10, 14}, {4, 0, 4, 7, 14}};
/* the pitch classes of fixed shape i (bit p: p semitones above its root) */
static inline uint16_t ch_pcs(int i)
{
    uint16_t m = 0;
    for (int k = 1; k <= CH_SEMI[i][0]; k++)
        m |= (uint16_t)(1u << (CH_SEMI[i][k] % 12));
    return m;
}
/* recognized qualities: page names, then 5 / 9 / m9. Saved TP_P3 indices stay on CH_N / CH_SEMI */
enum { CQ_NONE, CQ_MAJ, CQ_MIN, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_SUS2, CQ_SUS4, CQ_DIM7, CQ_M7B5,
       CQ_6, CQ_M6, CQ_ADD9, CQ_MADD9, CQ_7SUS4, CQ_MMAJ7, CQ_5, CQ_9, CQ_M9, CQ_N };
static const uint8_t CH_OFF[CQ_N - 1][CH_MAX + 1] = {   /* n, then semitones; add9's +14 is pitch class 2 */
    {3, 0, 4, 7}, {3, 0, 3, 7}, {4, 0, 4, 7, 10}, {4, 0, 4, 7, 11}, {4, 0, 3, 7, 10}, {3, 0, 3, 6}, {3, 0, 4, 8},
    {3, 0, 2, 7}, {3, 0, 5, 7}, {4, 0, 3, 6, 9}, {4, 0, 3, 6, 10}, {4, 0, 4, 7, 9}, {4, 0, 3, 7, 9},
    {4, 0, 4, 7, 14}, {4, 0, 3, 7, 14}, {4, 0, 5, 7, 10}, {4, 0, 3, 7, 11}, {2, 0, 7},
    {5, 0, 4, 7, 10, 14}, {5, 0, 3, 7, 10, 14}};
static const char *const CH_SUF[CQ_N - 1] = {"", "m", "7", "maj7", "m7", "dim", "aug", "sus2", "sus4", "dim7",
                                             "m7b5", "6", "m6", "add9", "madd9", "7sus4", "mMaj7", "5", "9", "m9"};
static const char *const CH_SHORT[CQ_N - 1] = {"", "m", "7", "M7", "m7", "o", "+", "s2", "s4", "o7",
                                               "m7b5", "6", "m6", "add9", "madd9", "7s4", "mM7", "5", "9", "m9"};
/* knob fixed shape i (TP_P3 = CH_FIXED + i) to its quality; display-only names stay off the knob */
static const uint8_t CH_FIXED_Q[CH_COND - CH_FIXED] = {
    CQ_MAJ, CQ_MIN, CQ_5, CQ_6, CQ_M6, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_9, CQ_M9, CQ_ADD9};
static inline uint16_t chord_mask(int q)
{
    uint16_t m = 0;
    int k;
    if (q <= CQ_NONE || q >= CQ_N)
        return 0;
    for (k = 1; k <= CH_OFF[q - 1][0]; k++)
        m |= (uint16_t)(1u << (CH_OFF[q - 1][k] % 12));
    return m;
}
static inline int chord_full(int q) { return q > CQ_NONE && q != CQ_5; }   /* fifths stay pitches: "C5" is a note */
/* quality and root. Lowest pitch first, then the other notes in ascending pitch; a pitch class is tried once */
static inline int chord_find(const uint8_t *notes, int n, int *root)
{
    uint16_t pcs = 0, seen = 0;
    uint8_t s[8];
    int i, j, m = 0;
    if (n < 2)
        return 0;
    if (n > 8)
        n = 8;
    for (i = 0; i < n; i++) {
        uint8_t v = notes[i];
        pcs |= (uint16_t)(1u << (v % 12));
        for (j = m; j > 0 && s[j - 1] > v; j--)
            s[j] = s[j - 1];
        s[j] = v;
        m++;
    }
    for (i = 0; i < m; i++) {
        int r = s[i] % 12, q;
        uint16_t rot;
        if (seen >> r & 1u)
            continue;
        seen |= (uint16_t)(1u << r);
        rot = (uint16_t)((r ? (pcs >> r) | (pcs << (12 - r)) : pcs) & 0xFFFu);
        for (q = 1; q < CQ_N; q++)
            if (rot == chord_mask(q)) {
                *root = r;
                return q;
            }
    }
    return 0;
}
#endif
