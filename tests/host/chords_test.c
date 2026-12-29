/* SPDX-License-Identifier: MPL-2.0 */
/* Shared chord qualities: saved TP_P3, masks from offsets, names that do not depend on key order. */
#include <stdio.h>
#include <string.h>
#include "chords.h"
#include "pattern.h"
#include "padsets.h"
uint32_t pat_lock(void) { return 0; }   /* (pattern.c's page lock: no interrupt here) */
void pat_unlock(uint32_t f) { (void)f; }

static int fails;
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const SUF[CQ_N - 1] = {"", "m", "7", "maj7", "m7", "dim", "aug", "sus2", "sus4", "dim7",
                                          "m7b5", "6", "m6", "add9", "madd9", "7sus4", "mMaj7", "5", "9", "m9",
                                          "maj9", "m11"};
/* the fixed shapes of strum's CHORD, as main had them: how many notes, then semitones above the root */
static const uint8_t SEMI[CH_COND - CH_FIXED][6] = {
    {3, 0, 4, 7}, {3, 0, 3, 7}, {2, 0, 7}, {4, 0, 4, 7, 9}, {4, 0, 3, 7, 9}, {4, 0, 4, 7, 10}, {4, 0, 4, 7, 11},
    {4, 0, 3, 7, 10}, {3, 0, 3, 6}, {3, 0, 4, 8}, {5, 0, 4, 7, 10, 14}, {5, 0, 3, 7, 10, 14}, {4, 0, 4, 7, 14}};
static const uint8_t FIXED_Q[CH_COND - CH_FIXED] = {
    CQ_MAJ, CQ_MIN, CQ_5, CQ_6, CQ_M6, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_9, CQ_M9, CQ_ADD9};

static void fail(const char *what)
{
    printf("FAIL %s\n", what);
    fails++;
}
#define CHECK(c) do { if (!(c)) fail(#c); } while (0)

static unsigned pcs_of(int q)                        /* a quality's pitch classes, its root at bit 0 */
{
    uint8_t nt[SNOTES];
    unsigned m = 0;
    for (int i = notes_unpack(chord_of(q, 60), nt); i-- > 0; )
        m |= 1u << (nt[i] % 12);
    return m;
}
static void full_name(const uint8_t *n, int k, char *b)
{
    int root = 0, sh;
    b[0] = 0;
    if (k < 3)
        return;
    sh = chord_find(n, k, &root);
    if (!chord_full(sh))
        return;
    strcpy(b, NOTE_NAME[root]);
    strcat(b, SUF[sh - 1]);
}

static void held_name(const uint8_t *n, int k, char *b)
{
    int root = 0, sh = chord_find(n, k, &root);
    b[0] = 0;
    if (!sh)
        return;
    strcpy(b, sh == CQ_MAJ ? "maj" : SUF[sh - 1]);
}

static void permute(uint8_t *a, int i, int n, int *same)
{
    int j, root, sh;
    if (i == n) {
        sh = chord_find(a, n, &root);
        if (sh != CQ_M7 || root != 9)
            *same = 0;
        return;
    }
    for (j = i; j < n; j++) {
        uint8_t t = a[i];
        a[i] = a[j];
        a[j] = t;
        permute(a, i + 1, n, same);
        t = a[i];
        a[i] = a[j];
        a[j] = t;
    }
}

int main(void)
{
    uint8_t nts[8], voic[4] = {64, 67, 72, 69};
    char nm[16], kn[16];
    int i, r, root, sh, same = 1;

    CHECK(CH_HELD == 0 && CH_TRIAD == 1 && CH_7TH == 2 && CH_9TH == 3 && CH_SSUS2 == 4 && CH_SSUS4 == 5);
    CHECK(CH_FIXED == 6 && CH_COND == 19 && NCHORD == 20);
    CHECK(CH_STEPS[3][2] == 1 && CH_STEPS[4][2] == 3);
    CHECK(CQ_MAJ == 1 && CQ_MIN == 2 && CQ_5 == 18 && CQ_9 == 19 && CQ_M9 == 20 && CQ_MAJ9 == 21 && CQ_M11 == 22);
    CHECK(!chord_full(CQ_5) && chord_full(CQ_9) && chord_full(CQ_M9) && chord_full(CQ_DIM7));

    for (i = 0; i < CH_COND - CH_FIXED; i++) {
        int q = FIXED_Q[i], n = SEMI[i][0], k;
        CHECK(q > CQ_NONE && q < CQ_N);
        CHECK(CH_QUAL[i] == q && notes_unpack(chord_of(q, 60), nts) == n);
        for (k = 0; k < n; k++)
            CHECK(nts[k] == 60 + SEMI[i][1 + k]);
        for (r = 0; r < 12; r++) {
            for (k = 0; k < n; k++)
                nts[k] = (uint8_t)(48 + r + SEMI[i][1 + k]);
            sh = chord_find(nts, n, &root);
            if (sh != q || root != r) {
                printf("FAIL fixed %d root %d -> q %d root %d\n", i, r, sh, root);
                fails++;
            }
        }
    }
    CHECK(FIXED_Q[0] == CQ_MAJ && FIXED_Q[2] == CQ_5 && FIXED_Q[10] == CQ_9 && FIXED_Q[12] == CQ_ADD9);

    permute(voic, 0, 4, &same);
    CHECK(same);                                     /* all 24 orders of E G C A: Am7 */
    {
        static const uint8_t C6[4] = {60, 64, 67, 69}, Am7[4] = {57, 60, 64, 67};
        static const uint8_t H[4] = {60, 63, 66, 70}, INV[3] = {64, 67, 72};
        static const uint8_t DIM7[4] = {60, 63, 66, 69}, FIFTH[2] = {60, 67}, FIFTH8[3] = {60, 67, 72};
        static const uint8_t UNK[3] = {60, 61, 62}, EXT[3] = {127, 120, 124};
        static const uint8_t CM[3] = {60, 63, 67}, DUP[5] = {60, 72, 64, 67, 60};
        static const uint8_t C9[5] = {60, 64, 67, 70, 74}, CM9[5] = {60, 63, 67, 70, 74};
        CHECK(chord_find(C6, 4, &root) == CQ_6 && root == 0);
        CHECK(chord_find(Am7, 4, &root) == CQ_M7 && root == 9);
        CHECK(chord_find(H, 4, &root) == CQ_M7B5 && root == 0);
        CHECK(chord_find(INV, 3, &root) == CQ_MAJ && root == 0);
        CHECK(chord_find(DIM7, 4, &root) == CQ_DIM7 && root == 0);
        CHECK(chord_find(FIFTH, 2, &root) == CQ_5 && root == 0);
        CHECK(chord_find(FIFTH8, 3, &root) == CQ_5 && root == 0);
        CHECK(chord_find(UNK, 3, &root) == CQ_NONE);
        CHECK(chord_find(0, 0, &root) == CQ_NONE);
        CHECK(chord_find(EXT, 3, &root) == CQ_MAJ && root == 0);
        CHECK(chord_find(DUP, 5, &root) == CQ_MAJ && root == 0);
        CHECK(chord_find(C9, 5, &root) == CQ_9 && root == 0);
        CHECK(chord_find(CM9, 5, &root) == CQ_M9 && root == 0);
        full_name(C6, 4, nm); CHECK(!strcmp(nm, "C6"));
        full_name(Am7, 4, nm); CHECK(!strcmp(nm, "Am7"));
        full_name(H, 4, nm); CHECK(!strcmp(nm, "Cm7b5"));
        full_name(DIM7, 4, nm); CHECK(!strcmp(nm, "Cdim7"));
        full_name(INV, 3, nm); CHECK(!strcmp(nm, "C"));
        full_name(CM, 3, nm); CHECK(!strcmp(nm, "Cm"));
        full_name(C9, 5, nm); CHECK(!strcmp(nm, "C9"));
        full_name(CM9, 5, nm); CHECK(!strcmp(nm, "Cm9"));
        full_name(FIFTH, 2, nm); CHECK(nm[0] == 0);
        full_name(FIFTH8, 3, nm); CHECK(nm[0] == 0);
        full_name(UNK, 3, nm); CHECK(nm[0] == 0);
        held_name(DIM7, 4, kn); CHECK(!strcmp(kn, "dim7"));
        held_name(C9, 5, kn); CHECK(!strcmp(kn, "9"));
        held_name(CM9, 5, kn); CHECK(!strcmp(kn, "m9"));
        held_name(FIFTH, 2, kn); CHECK(!strcmp(kn, "5"));
        held_name(UNK, 3, kn); CHECK(kn[0] == 0);
        held_name(C6, 4, kn); CHECK(!strcmp(kn, "6"));
    }
    {
        static const uint8_t N4[4] = {60, 64, 67, 71}, N8[8] = {48, 52, 55, 60, 64, 67, 72, 76};
        CHECK(chord_find(N4, 4, &root) == CQ_MAJ7 && root == 0);
        CHECK(chord_find(N8, 8, &root) == CQ_MAJ && root == 0);
    }
    {
        static const uint8_t eight[8] = {36, 40, 43, 48, 52, 55, 60, 64};
        static const uint8_t nine_last[9] = {36, 40, 43, 48, 52, 55, 60, 64, 70};
        static const uint8_t nine_first[9] = {70, 36, 40, 43, 48, 52, 55, 60, 64};
        static const uint8_t sixteen[16] = {36, 40, 43, 48, 52, 55, 60, 64, 36, 40, 43, 48, 52, 55, 60, 70};
        static const uint8_t ten_fs[10] = {36, 40, 43, 48, 52, 55, 60, 64, 70, 66};
        uint8_t keep[9];
        int k;
        for (k = 0; k < 9; k++)
            keep[k] = nine_last[k];
        CHECK(chord_find(eight, 8, &root) == CQ_MAJ && root == 0);
        CHECK(chord_find(nine_last, 9, &root) == CQ_7 && root == 0);
        CHECK(chord_find(nine_first, 9, &root) == CQ_7 && root == 0);
        CHECK(chord_find(sixteen, 16, &root) == CQ_7 && root == 0);
        CHECK(chord_find(ten_fs, 10, &root) == CQ_NONE);
        CHECK(chord_find(nine_last, 9, &root) == CQ_7 && root == 0);
        for (k = 0; k < 9; k++)
            CHECK(nine_last[k] == keep[k]);           /* input order stays */
        full_name(nine_last, 9, nm); CHECK(!strcmp(nm, "C7"));
        full_name(eight, 8, nm); CHECK(!strcmp(nm, "C"));
        full_name(ten_fs, 10, nm); CHECK(nm[0] == 0);
    }

    {                                                /* five-note shapes at every root; no other shape taken for one */
        static const uint8_t MAJ9[5] = {60, 64, 67, 71, 74}, M11[5] = {60, 63, 67, 70, 77};
        int q, o;
        for (r = 0; r < 12; r++) {
            for (i = 0; i < 5; i++)
                nts[i] = (uint8_t)(MAJ9[i] + r);
            CHECK(chord_find(nts, 5, &root) == CQ_MAJ9 && root == r);
            for (i = 0; i < 5; i++)
                nts[i] = (uint8_t)(M11[i] + r);
            CHECK(chord_find(nts, 5, &root) == CQ_M11 && root == r);
        }
        full_name(MAJ9, 5, nm); CHECK(!strcmp(nm, "Cmaj9"));
        full_name(M11, 5, nm); CHECK(!strcmp(nm, "Cm11"));
        for (q = CQ_MAJ9; q < CQ_N; q++)
            for (o = 1; o < CQ_N; o++)
                for (r = 0; r < 12; r++) {
                    unsigned m = pcs_of(o);
                    CHECK(o == q || ((m << r | m >> (12 - r)) & 0xFFFu) != pcs_of(q));
                }
    }

    {                                                /* the chord pads (padsets.h) are A22's sets, note for note: its types
                                                      * and its sets as its own table has them (core/chordsets.c, MIT) */
        enum { MAJ, MIN, DIM, AUG, SUS2, SUS4, DOM7, MAJ7, MIN7, MIN7B5, DIM7, SIX, MIN6, ADD9, MINADD9, MAJ9, MIN9, DOM9,
               SUS7, MIN11 };
        static const signed char TYPE[20][5] = {
            {0, 4, 7, -1, -1}, {0, 3, 7, -1, -1}, {0, 3, 6, -1, -1}, {0, 4, 8, -1, -1}, {0, 2, 7, -1, -1},
            {0, 5, 7, -1, -1}, {0, 4, 7, 10, -1}, {0, 4, 7, 11, -1}, {0, 3, 7, 10, -1}, {0, 3, 6, 10, -1},
            {0, 3, 6, 9, -1}, {0, 4, 7, 9, -1}, {0, 3, 7, 9, -1}, {0, 4, 7, 14, -1}, {0, 3, 7, 14, -1},
            {0, 4, 7, 11, 14}, {0, 3, 7, 10, 14}, {0, 4, 7, 10, 14}, {0, 5, 7, 10, -1}, {0, 3, 7, 10, 17}};
        static const unsigned char SETS[24][8][2] = {
            {{0, MAJ}, {7, MAJ}, {9, MIN}, {5, MAJ}, {2, MIN}, {4, MIN}, {5, ADD9}, {7, SUS4}},
            {{0, ADD9}, {4, MIN7}, {9, MIN7}, {5, ADD9}, {2, MIN7}, {7, SUS4}, {7, MAJ}, {10, MAJ}},
            {{0, MIN}, {8, MAJ}, {3, MAJ}, {10, MAJ}, {5, MIN}, {7, MIN}, {8, ADD9}, {10, SUS4}},
            {{0, MAJ}, {4, MIN}, {5, MAJ7}, {7, SUS4}, {9, MIN7}, {2, MIN7}, {5, MIN6}, {7, MAJ}},
            {{0, ADD9}, {9, MINADD9}, {5, MAJ9}, {7, SUS7}, {4, MIN7}, {4, DOM7}, {2, MIN9}, {5, SIX}},
            {{0, MINADD9}, {3, MAJ7}, {8, MAJ7}, {10, SUS4}, {5, MIN7}, {7, SUS7}, {7, DOM7}, {8, ADD9}},
            {{0, MAJ7}, {4, MIN7}, {9, MIN7}, {2, MIN9}, {5, MAJ7}, {7, DOM9}, {4, DOM7}, {8, MAJ7}},
            {{0, SIX}, {9, DOM7}, {2, MIN7}, {7, DOM9}, {5, MAJ9}, {6, DIM7}, {4, MIN7}, {5, MIN6}},
            {{0, MIN7}, {5, DOM9}, {8, MAJ7}, {7, DOM7}, {3, MAJ9}, {10, SIX}, {2, MIN7B5}, {5, MIN9}},
            {{0, MAJ9}, {2, MIN9}, {4, MIN7}, {5, MAJ9}, {9, MIN9}, {7, SUS7}, {9, DOM7}, {5, MIN6}},
            {{0, MIN9}, {5, MIN7}, {8, MAJ7}, {10, DOM7}, {3, MAJ7}, {2, MIN7B5}, {7, DOM7}, {1, MAJ7}},
            {{0, MIN11}, {10, SIX}, {8, MAJ9}, {7, MIN7}, {5, MIN9}, {3, MAJ9}, {2, MIN7}, {1, MAJ9}},
            {{2, MIN7}, {7, DOM9}, {0, MAJ9}, {9, DOM7}, {5, MAJ7}, {11, MIN7B5}, {4, DOM7}, {9, MIN7}},
            {{0, MAJ7}, {3, DIM7}, {2, MIN9}, {1, DOM7}, {4, MIN7}, {10, DOM9}, {5, MIN6}, {8, MAJ7}},
            {{2, MIN7B5}, {7, DOM7}, {0, MIN6}, {5, MIN7}, {10, DOM9}, {3, MAJ7}, {8, MAJ7}, {11, DIM7}},
            {{0, MIN}, {8, MAJ}, {5, MIN}, {7, MAJ}, {3, MAJ}, {10, MAJ}, {1, MAJ}, {0, SUS2}},
            {{0, SUS2}, {8, MAJ}, {10, MAJ}, {0, MAJ}, {5, MIN}, {3, MAJ}, {7, SUS4}, {2, MAJ}},
            {{0, MINADD9}, {4, MAJ}, {8, MAJ7}, {3, AUG}, {5, MINADD9}, {1, MAJ7}, {6, MIN}, {7, SUS4}},
            {{0, MIN7}, {3, MAJ7}, {5, MIN7}, {7, MIN7}, {8, MAJ7}, {10, SIX}, {0, MIN9}, {5, DOM9}},
            {{0, MIN9}, {10, MIN9}, {8, MAJ9}, {7, MIN9}, {5, MIN9}, {3, MAJ9}, {2, MIN7}, {10, SUS7}},
            {{0, MAJ7}, {2, MIN7}, {4, MIN7}, {5, MAJ7}, {7, SUS7}, {9, MIN7}, {5, SIX}, {10, MAJ7}},
            {{0, MIN}, {1, MAJ}, {5, MIN}, {7, DIM}, {8, MAJ}, {3, MIN}, {6, MAJ}, {0, SUS2}},
            {{0, MINADD9}, {6, DIM}, {8, MIN}, {1, MAJ7}, {5, MIN6}, {7, DOM7}, {11, DIM7}, {3, AUG}},
            {{0, MIN7}, {10, MIN7}, {8, MAJ7}, {1, MAJ7}, {5, MIN11}, {6, MAJ7}, {3, MIN}, {7, SUS7}}};
        int set, pad, key, low, k, n;
        for (set = 0; set < NPADSET; set++)
            for (pad = 0; pad < NPAD; pad++)
                for (key = 0; key < 12; key++)
                    for (low = 5; low <= 101; low += 12) {     /* the keys' first note, at each octave */
                        const signed char *ty = TYPE[SETS[set][pad][1]];
                        const int pc = (key + SETS[set][pad][0]) % 12;
                        uint8_t nt[PAD_MAX];
                        n = pad_notes(pad_code(set, pad), key, low, nt);
                        CHECK(pad_root(pad_code(set, pad), key) == pc && nt[0] % 12 == pc && nt[0] >= low && nt[0] < low + 12);
                        for (k = 0; k < 5 && ty[k] >= 0 && nt[0] + ty[k] < 128; k++)
                            CHECK(k < n && nt[k] == nt[0] + ty[k]);
                        CHECK(k == n);
                        if (k == 5 || ty[k] < 0) {   /* (whole: its name is the one its notes give, but where two chords
                                                      * are the same notes: from the lowest, chord_find takes that root) */
                            const int q = chord_find(nt, n, &root);
                            CHECK(q == pad_quality(pad_code(set, pad)) && root == pc);
                        }
                    }
        {                                            /* borrowed: a root outside the set's key, major or minor as that table
                                                      * has it, whatever the inversions */
            static const unsigned char MINOR[24] = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1};
            static const int OUT[2] = {1 << 1 | 1 << 3 | 1 << 6 | 1 << 8 | 1 << 10, 1 << 1 | 1 << 4 | 1 << 6 | 1 << 9 | 1 << 11};
            uint16_t c[NPAD];
            int all = 0;
            for (set = 0; set < NPADSET; set++) {
                uint32_t want = 0, got;
                for (pad = 0; pad < NPAD; pad++) {
                    c[pad] = (uint16_t)(pad_code(set, pad) + PAD_INV * (pad % 3));
                    want |= (uint32_t)(OUT[MINOR[set]] >> SETS[set][pad][0] & 1) << pad;
                }
                got = pads_marks(c, 0) & 0xFFu;
                CHECK(got == want);
                all += __builtin_popcount(got);
                for (pad = 0; pad < NPAD; pad++)     /* a chord off the key moved anywhere else: the others stay as they were */
                    for (k = 1; SETS[set][pad][0] && k < 12; k++) {
                        const uint16_t was = c[pad];
                        c[pad] = (uint16_t)(was - was % 12 + k);
                        CHECK(!((pads_marks(c, 0) ^ got) & 0xFFu & ~(1u << pad)));
                        c[pad] = was;
                    }
            }
            CHECK(all == 25);
            /* lofi 2 with its chord on the key moved away, a step at a time: still minor, the others as they were */
            for (pad = 0; pad < NPAD; pad++)
                c[pad] = (uint16_t)pad_code(10, pad);
            for (k = 0; k < 12; k++) {
                c[0] = (uint16_t)(pad_code(10, 0) + k);
                CHECK((pads_marks(c, 0) & 0xFEu) == 0x80u);
            }
        }
        for (set = 0; set < NPADSET; set++)          /* what goes well after each: as that player ranks them (core/ui.c), three
                                                      * of its first eight moves in every set */
            for (int sel = 0; sel < NPAD; sel++) {
                static const unsigned char RANK[11] = {5, 7, 9, 2, 10, 3, 8, 4, 1, 11, 6};
                uint16_t c[NPAD];
                uint32_t want = 0;
                n = 0;
                for (k = 0; k < 11 && n < 3; k++)
                    for (pad = 0; pad < NPAD; pad++)
                        if ((SETS[set][pad][0] - SETS[set][sel][0] + 12) % 12 == RANK[k]) {
                            want |= 1u << pad;
                            n++;
                            break;
                        }
                for (pad = 0; pad < NPAD; pad++)
                    c[pad] = (uint16_t)(pad_code(set, pad) + PAD_INV * ((pad + sel) % 3));
                CHECK(n == 3 && pads_marks(c, sel) >> 8 == want);
            }
    }

    {                                                /* every chord a track can keep of its own, in every inversion: the same
                                                      * pitch classes, its lowest note the one the inversion names, in the
                                                      * first octave above the root's place, close together */
        for (int c = 0; c < PAD_CODES; c++)
            for (int key = 0; key < 12; key++)
                for (int low = 5; low <= 101; low += 12) {
                    const int q = pad_quality(c), base = c % PAD_INV, inv = c / PAD_INV;
                    uint8_t a[PAD_MAX + 1], b[PAD_MAX + 1], full[PAD_MAX + 1];
                    const int size = pad_notes(base, key, 5, full), na = pad_notes(base, key, low, a), nb = pad_notes(c, key, low, b);
                    unsigned pa = 0, pb = 0;
                    CHECK(q >= CQ_MAJ && q < CQ_N && size >= 2 && size <= PAD_MAX && na <= size && nb <= size);
                    CHECK(base == (q - 1) * 12 + pad_root(c, 0));
                    for (int i = 0; i < nb; i++)
                        CHECK(b[i] < 128 && (!i || b[i] > b[i - 1]) && b[i] - b[0] <= 24);
                    if (inv >= size || !inv) {       /* (none such: as it stands) */
                        CHECK(na == nb && !memcmp(a, b, (size_t)na));
                        continue;
                    }
                    CHECK(b[0] % 12 == full[inv] % 12 && b[0] > a[0] && b[0] < a[0] + 12);
                    if (na == size && nb == size) {
                        for (int i = 0; i < size; i++) {
                            pa |= 1u << a[i] % 12;
                            pb |= 1u << b[i] % 12;
                        }
                        CHECK(pa == pb);
                    }
                }
    }

    if (fails) {
        printf("%d chord checks failed\n", fails);
        return 1;
    }
    printf("ok chords\n");
    return 0;
}
