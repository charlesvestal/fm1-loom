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
/* recognized qualities. Masks are the pitch classes, root at bit 0; add9's +14 is bit 2 */
enum { CQ_NONE, CQ_MAJ, CQ_MIN, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_SUS2, CQ_SUS4, CQ_DIM7, CQ_M7B5,
       CQ_6, CQ_M6, CQ_ADD9, CQ_MADD9, CQ_7SUS4, CQ_MMAJ7, CQ_5, CQ_9, CQ_M9, CQ_MAJ9, CQ_M11, CQ_N };   /* (m11: without its ninth) */
/* the fixed shapes: their qualities */
static const uint8_t CH_QUAL[CH_COND - CH_FIXED] = {CQ_MAJ, CQ_MIN, CQ_5, CQ_6, CQ_M6, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG,
                                                    CQ_9, CQ_M9, CQ_ADD9};
static inline int chord_full(int q) { return q > CQ_NONE && q != CQ_5; }   /* fifths stay pitches: "C5" is a note */
/* (pattern.c, the one table of what each quality is) quality and root of notes, 0 none. Every supplied pitch counts. The
 * notes are tried as roots from the lowest upward. Input order is left as it was. */
int chord_find(const uint8_t *notes, int n, int *root);
/* a quality's notes from ROOT (1 to 127) up, packed as a step's (pattern.h NOTES_WIDE): close position, a ninth an octave up,
 * m11's eleventh too */
uint32_t chord_of(int q, int root);
#endif
