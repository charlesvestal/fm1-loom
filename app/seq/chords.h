/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* Strum's CHORD knob (TP_P3, docs/superpowers/2026-12-15-strum-chord.md): held (the chord the keys last held, as
 * before), then shapes that follow the conductor's scale (built on the key a step of the scale at a time: triad 1 3 5,
 * 7th, 9th, sus2 1 2 5, sus4 1 4 5), then fixed shapes (the same semitones on every key), then cond (the
 * conductor's chord of the moment, voiced from the key; last, so the saved values before it keep their shapes). A
 * held chord is named by the fixed shapes it matches, any of its notes the root (chord_shape_name: the page shows it on "held") */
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
/* a held chord's name: the fixed shape its pitch classes are, any of its notes taken as the root (an inversion too);
 * else sus2 / sus4 by their own sets; 0 none */
static inline const char *chord_shape_name(const uint8_t *notes, int n)
{
    static const uint16_t SUS2 = 1u | 1u << 2 | 1u << 7, SUS4 = 1u | 1u << 5 | 1u << 7;
    for (int r = 0; r < n; r++) {
        uint16_t m = 0;
        for (int k = 0; k < n; k++)
            m |= (uint16_t)(1u << ((notes[k] - notes[r] + 120) % 12));
        for (int i = 0; i < CH_COND - CH_FIXED; i++)
            if (m == ch_pcs(i))
                return CHORD_N[CH_FIXED + i];
        if (m == SUS2)
            return "sus2";
        if (m == SUS4)
            return "sus4";
    }
    return 0;
}
#endif
