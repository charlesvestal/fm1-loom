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
/* recognized masks, root at bit 0: the page names, then 5 / 9 / m9 for a held chord. add9's +14 is bit 2 */
static const uint16_t CHORD_MASK[] = {
    0x091, 0x089, 0x491, 0x891, 0x489, 0x049, 0x111, 0x085, 0x0A1, 0x249, 0x449, 0x291, 0x289, 0x095,
    0x08D, 0x4A1, 0x889, 0x081, 0x495, 0x48D};
#define CHORD_NM ((int)(sizeof CHORD_MASK / sizeof CHORD_MASK[0]))
/* the shape (1..; 0 none) and root pitch class. Lowest note first, then the other notes. Octave duplicates ignored */
static inline int chord_find(const uint8_t *notes, int n, int *root)
{
    uint16_t pcs = 0;
    int i, pass, lo = 0;
    if (n < 2)
        return 0;
    for (i = 0; i < n; i++) {
        pcs |= (uint16_t)(1u << (notes[i] % 12));
        if (notes[i] < notes[lo])
            lo = i;
    }
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < n; i++) {
            int r = notes[pass ? i : lo] % 12, k;
            uint16_t rot = (uint16_t)((r ? (pcs >> r) | (pcs << (12 - r)) : pcs) & 0xFFFu);
            for (k = 0; k < CHORD_NM; k++)
                if (rot == CHORD_MASK[k]) {
                    *root = r;
                    return k + 1;
                }
            if (!pass)
                break;
        }
    return 0;
}
#endif
