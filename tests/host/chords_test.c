/* SPDX-License-Identifier: MPL-2.0 */
/* Shared chord qualities: saved TP_P3, masks from offsets, names that do not depend on key order. */
#include <stdio.h>
#include <string.h>
#include "chords.h"

static int fails;
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const SUF[CQ_N - 1] = {"", "m", "7", "maj7", "m7", "dim", "aug", "sus2", "sus4", "dim7",
                                          "m7b5", "6", "m6", "add9", "madd9", "7sus4", "mMaj7", "5", "9", "m9",
                                          "maj9", "m11"};
static const uint8_t FIXED_Q[CH_COND - CH_FIXED] = {
    CQ_MAJ, CQ_MIN, CQ_5, CQ_6, CQ_M6, CQ_7, CQ_MAJ7, CQ_M7, CQ_DIM, CQ_AUG, CQ_9, CQ_M9, CQ_ADD9};

static void fail(const char *what)
{
    printf("FAIL %s\n", what);
    fails++;
}
#define CHECK(c) do { if (!(c)) fail(#c); } while (0)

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
    CHECK(!strcmp(CHORD_N[0], "held") && !strcmp(CHORD_N[6], "maj") && !strcmp(CHORD_N[8], "5"));
    CHECK(!strcmp(CHORD_N[18], "add9") && !strcmp(CHORD_N[19], "cond"));
    CHECK(CH_STEPS[3][2] == 1 && CH_STEPS[4][2] == 3);
    CHECK(CQ_MAJ == 1 && CQ_MIN == 2 && CQ_5 == 18 && CQ_9 == 19 && CQ_M9 == 20 && CQ_MAJ9 == 21 && CQ_M11 == 22);
    CHECK(CH_SEMI[12][4] == 14 && CH_MASK[CQ_ADD9 - 1] == (1u | 1u << 2 | 1u << 4 | 1u << 7));
    CHECK(!chord_full(CQ_5) && chord_full(CQ_9) && chord_full(CQ_M9) && chord_full(CQ_DIM7));

    for (i = 0; i < CH_COND - CH_FIXED; i++) {
        int q = FIXED_Q[i], n = CH_SEMI[i][0], k;
        CHECK(q > CQ_NONE && q < CQ_N);
        CHECK(ch_pcs(i) == CH_MASK[q - 1]);
        for (r = 0; r < 12; r++) {
            for (k = 0; k < n; k++)
                nts[k] = (uint8_t)(48 + r + CH_SEMI[i][1 + k]);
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
                    unsigned m = CH_MASK[o - 1];
                    CHECK(o == q || ((m << r | m >> (12 - r)) & 0xFFFu) != CH_MASK[q - 1]);
                }
    }

    if (fails) {
        printf("%d chord checks failed\n", fails);
        return 1;
    }
    printf("ok chords\n");
    return 0;
}
