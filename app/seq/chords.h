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
#include "../names.h"

enum { CH_HELD, CH_TRIAD, CH_7TH, CH_9TH, CH_SSUS2, CH_SSUS4, CH_FIXED, CH_COND = CH_FIXED + 13, NCHORD };
#define CH_MAX 5                                     /* a shape's notes, at most */
/* the knob's names (synth.c STRUM_P: PK_NAMES): words follow the scale, chord symbols are fixed */
NAMES_H(CHORD_N, NCHORD, "held", "triad", "7th", "9th", "sus2", "sus4",
                         "maj", "m", "5", "6", "m6", "7", "maj7", "m7", "dim", "aug", "9", "m9", "add9",
                         "cond");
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
/* recognized qualities. Masks are the pitch classes, root at bit 0; add9's +14 is bit 2 */
enum { CQ_NONE, CQ_MAJ, CQ_MIN, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_SUS2, CQ_SUS4, CQ_DIM7, CQ_M7B5,
       CQ_6, CQ_M6, CQ_ADD9, CQ_MADD9, CQ_7SUS4, CQ_MMAJ7, CQ_5, CQ_9, CQ_M9, CQ_MAJ9, CQ_M11, CQ_N };   /* (m11: without its ninth) */
static const uint16_t CH_MASK[CQ_N - 1] = {
    0x091, 0x089, 0x491, 0x891, 0x489, 0x049, 0x111, 0x085, 0x0A1, 0x249,
    0x449, 0x291, 0x289, 0x095, 0x08D, 0x4A1, 0x889, 0x081, 0x495, 0x48D, 0x895, 0x4A9};
static inline int chord_full(int q) { return q > CQ_NONE && q != CQ_5; }   /* fifths stay pitches: "C5" is a note */
/* quality and root. Every supplied pitch counts. Each pitch class keeps its lowest MIDI note; those classes
 * are tried as roots from that lowest note upward. Input order is left as it was. */
static inline int chord_find(const uint8_t *notes, int n, int *root)
{
    uint16_t pcs = 0;
    uint8_t lo[12], order[12];
    int i, j, m = 0;
    if (n < 2)
        return 0;
    for (i = 0; i < 12; i++)
        lo[i] = 255;
    for (i = 0; i < n; i++) {
        uint8_t v = notes[i], p = (uint8_t)(v % 12u);
        pcs |= (uint16_t)(1u << p);
        if (v < lo[p])
            lo[p] = v;
    }
    for (i = 0; i < 12; i++)
        if (lo[i] != 255) {
            for (j = m; j > 0 && lo[order[j - 1]] > lo[i]; j--)
                order[j] = order[j - 1];
            order[j] = (uint8_t)i;
            m++;
        }
    for (i = 0; i < m; i++) {
        int r = order[i], q;
        uint16_t rot = (uint16_t)((r ? (pcs >> r) | (pcs << (12 - r)) : pcs) & 0xFFFu);
        for (q = 1; q < CQ_N; q++)
            if (rot == CH_MASK[q - 1]) {
                *root = r;
                return q;
            }
    }
    return 0;
}
#endif
