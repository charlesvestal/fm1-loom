/* SPDX-License-Identifier: MIT
 * The chord banks: A22's, by abektes (github.com/abektes/a22, core/chordsets.c at b9ba0b8), which derives from h1:
 * Copyright (c) 2026 Jake Handy, MIT License (LICENSING.md). How they are kept and played here is LOOM-8's own */
/* The chord pads (ARP's Chords page): 24 sets of eight chords, on the first 8 keys. A chord is so many semitones above the
 * scene's key and one of chords.h's qualities, both in a byte, so its notes and its name come from the same table the rest
 * of LOOM-8 names chords by. The root is where the keys have it (the lowest F to E they reach at this octave), the others
 * above it in close position: a ninth an octave up, m11's eleventh too */
#ifndef LOOM_PADSETS_H
#define LOOM_PADSETS_H
#include "chords.h"
#include "pattern.h"

#define NPAD 8                                       /* a set's chords: the first 8 keys */
#define NPADSET 24
#define PAD_MAX 5                                    /* a chord's notes, at most */
#define PAD(r, q) ((uint8_t)((CQ_##q - 1 - (CQ_##q > CQ_5 ? 2 : 0)) * 12 + (r)))   /* (mMaj7 and 5: in no set, and with them a
                                                      * byte would not do) */
/* the sets: eight families of three */
NAMES_H(PADFAM_N, NPADSET / 3, "pop ", "ballad ", "soul ", "lofi ", "jazz ", "cinema ", "house ", "dark ");
static const uint8_t PADSETS[NPADSET][NPAD] = {
    {PAD(0, MAJ), PAD(7, MAJ), PAD(9, MIN), PAD(5, MAJ), PAD(2, MIN), PAD(4, MIN), PAD(5, ADD9), PAD(7, SUS4)},   /* pop 1 */
    {PAD(0, ADD9), PAD(4, M7), PAD(9, M7), PAD(5, ADD9), PAD(2, M7), PAD(7, SUS4), PAD(7, MAJ), PAD(10, MAJ)},   /* pop 2 */
    {PAD(0, MIN), PAD(8, MAJ), PAD(3, MAJ), PAD(10, MAJ), PAD(5, MIN), PAD(7, MIN), PAD(8, ADD9), PAD(10, SUS4)},   /* pop 3 */
    {PAD(0, MAJ), PAD(4, MIN), PAD(5, MAJ7), PAD(7, SUS4), PAD(9, M7), PAD(2, M7), PAD(5, M6), PAD(7, MAJ)},   /* ballad 1 */
    {PAD(0, ADD9), PAD(9, MADD9), PAD(5, MAJ9), PAD(7, 7SUS4), PAD(4, M7), PAD(4, 7), PAD(2, M9), PAD(5, 6)},   /* ballad 2 */
    {PAD(0, MADD9), PAD(3, MAJ7), PAD(8, MAJ7), PAD(10, SUS4), PAD(5, M7), PAD(7, 7SUS4), PAD(7, 7), PAD(8, ADD9)},   /* ballad 3 */
    {PAD(0, MAJ7), PAD(4, M7), PAD(9, M7), PAD(2, M9), PAD(5, MAJ7), PAD(7, 9), PAD(4, 7), PAD(8, MAJ7)},   /* soul 1 */
    {PAD(0, 6), PAD(9, 7), PAD(2, M7), PAD(7, 9), PAD(5, MAJ9), PAD(6, DIM7), PAD(4, M7), PAD(5, M6)},   /* soul 2 */
    {PAD(0, M7), PAD(5, 9), PAD(8, MAJ7), PAD(7, 7), PAD(3, MAJ9), PAD(10, 6), PAD(2, M7B5), PAD(5, M9)},   /* soul 3 */
    {PAD(0, MAJ9), PAD(2, M9), PAD(4, M7), PAD(5, MAJ9), PAD(9, M9), PAD(7, 7SUS4), PAD(9, 7), PAD(5, M6)},   /* lofi 1 */
    {PAD(0, M9), PAD(5, M7), PAD(8, MAJ7), PAD(10, 7), PAD(3, MAJ7), PAD(2, M7B5), PAD(7, 7), PAD(1, MAJ7)},   /* lofi 2 */
    {PAD(0, M11), PAD(10, 6), PAD(8, MAJ9), PAD(7, M7), PAD(5, M9), PAD(3, MAJ9), PAD(2, M7), PAD(1, MAJ9)},   /* lofi 3 */
    {PAD(2, M7), PAD(7, 9), PAD(0, MAJ9), PAD(9, 7), PAD(5, MAJ7), PAD(11, M7B5), PAD(4, 7), PAD(9, M7)},   /* jazz 1 */
    {PAD(0, MAJ7), PAD(3, DIM7), PAD(2, M9), PAD(1, 7), PAD(4, M7), PAD(10, 9), PAD(5, M6), PAD(8, MAJ7)},   /* jazz 2 */
    {PAD(2, M7B5), PAD(7, 7), PAD(0, M6), PAD(5, M7), PAD(10, 9), PAD(3, MAJ7), PAD(8, MAJ7), PAD(11, DIM7)},   /* jazz 3 */
    {PAD(0, MIN), PAD(8, MAJ), PAD(5, MIN), PAD(7, MAJ), PAD(3, MAJ), PAD(10, MAJ), PAD(1, MAJ), PAD(0, SUS2)},   /* cinema 1 */
    {PAD(0, SUS2), PAD(8, MAJ), PAD(10, MAJ), PAD(0, MAJ), PAD(5, MIN), PAD(3, MAJ), PAD(7, SUS4), PAD(2, MAJ)},   /* cinema 2 */
    {PAD(0, MADD9), PAD(4, MAJ), PAD(8, MAJ7), PAD(3, AUG), PAD(5, MADD9), PAD(1, MAJ7), PAD(6, MIN), PAD(7, SUS4)},   /* cinema 3 */
    {PAD(0, M7), PAD(3, MAJ7), PAD(5, M7), PAD(7, M7), PAD(8, MAJ7), PAD(10, 6), PAD(0, M9), PAD(5, 9)},   /* house 1 */
    {PAD(0, M9), PAD(10, M9), PAD(8, MAJ9), PAD(7, M9), PAD(5, M9), PAD(3, MAJ9), PAD(2, M7), PAD(10, 7SUS4)},   /* house 2 */
    {PAD(0, MAJ7), PAD(2, M7), PAD(4, M7), PAD(5, MAJ7), PAD(7, 7SUS4), PAD(9, M7), PAD(5, 6), PAD(10, MAJ7)},   /* house 3 */
    {PAD(0, MIN), PAD(1, MAJ), PAD(5, MIN), PAD(7, DIM), PAD(8, MAJ), PAD(3, MIN), PAD(6, MAJ), PAD(0, SUS2)},   /* dark 1 */
    {PAD(0, MADD9), PAD(6, DIM), PAD(8, MIN), PAD(1, MAJ7), PAD(5, M6), PAD(7, 7), PAD(11, DIM7), PAD(3, AUG)},   /* dark 2 */
    {PAD(0, M7), PAD(10, M7), PAD(8, MAJ7), PAD(1, MAJ7), PAD(5, M11), PAD(6, MAJ7), PAD(3, MIN), PAD(7, 7SUS4)},   /* dark 3 */
};
#undef PAD
/* a chord as one number, a set's (pad_code) and a track's own (pages.c pad_own) alike: its root in semitones above the key, plus
 * 12 a quality (CQ_* less 1), plus PAD_INV an inversion: which of its notes, counted from the root, is the lowest */
#define PAD_INV (12 * (CQ_N - 1))
#define PAD_CODES (PAD_INV * PAD_MAX)
static inline int pad_code(int set, int pad)
{
    const int c = PADSETS[set][pad];
    return c < 12 * (CQ_MMAJ7 - 1) ? c : c + 24;
}
static inline int pad_quality(int c) { return c / 12 % (CQ_N - 1) + 1; }      /* CQ_* */
static inline int pad_root(int c, int key) { return (key + c) % 12; }         /* its pitch class */
/* a chord's notes from the lowest, on keys whose first is LOW (1 to 116); how many (what is past 127 is left out). The root
 * is where the keys have it; an inversion takes the notes below its lowest up an octave, and all of it down one where that
 * leaves the keys' first octave above the root */
static inline int pad_notes(int c, int key, int low, uint8_t *nt)
{
    const int root = low + (pad_root(c, key) + 120 - low) % 12;
    const uint32_t w = chord_of(pad_quality(c), root);
    uint32_t m = (w & 0xFFFFFFu) << 1 | 1u, b = m;   /* (bit n: the note n above the root) */
    for (int i = c / PAD_INV; i > 0; i--)
        b &= b - 1u;
    if (!b)                                          /* (it has no such note) */
        return notes_unpack(w, nt);
    b &= 0u - b;
    while ((m & (0u - m)) != b)
        m += (m & (0u - m)) * 4095u;
    const int up = __builtin_ctz(m);
    return notes_unpack(NOTES_WIDE | (uint32_t)(root + up % 12) << 24 | m >> up >> 1, nt);
}
/* what the page marks of eight chords (their numbers), SEL the one in hand. Bit i: chord i is borrowed, its root outside the
 * set's major or natural minor: the one its chord on the key has the third of, else the one with more to do with its roots
 * (A flat against A, then E flat against E). Bit 8 + i: it goes well after SEL: A22's rule, by how far up the root moves (a
 * nibble each, a fifth down first), three at most, one a root */
static inline uint32_t pads_marks(const uint16_t *c, int sel)
{
    uint32_t key = 0, m = 0;
    uint8_t at[12] = {0};
    int i, n = 0;
    for (i = NPAD; i--;) {                           /* (the roots, and each one's first chord; at 14 and 15 the third) */
        const int r = c[i] % 12;
        at[r] = (uint8_t)(i + 1);
        key |= r ? 1u << r : chord_of(pad_quality(c[i]), 1) << 12 & 0xC000u;
    }
    key = (key & 0x4108u) > (key >> 1 & 0x4108u) ? 0x5ADu : 0xAB5u;
    for (i = 0; i < NPAD; i++)
        m |= (~key >> c[i] % 12 & 1u) << i;
    for (uint32_t up = 0x483A2975u; up && n < 3; up >>= 4)
        if ((i = at[(c[sel] + (up & 15u)) % 12u])) {
            m |= 0x80u << i;
            n++;
        }
    return m;
}
#endif
