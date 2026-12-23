/* SPDX-License-Identifier: MPL-2.0 */
/* Chord masks and Strum's saved TP_P3 values. */
#include <stdio.h>
#include <string.h>
#include "chords.h"

static int fails;
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const SUF[] = {"", "m", "7", "maj7", "m7", "dim", "aug", "sus2", "sus4", "dim7", "m7b5",
                                  "6", "m6", "add9", "madd9", "7sus4", "mMaj7", "5", "9", "m9"};

static void fail(const char *what)
{
    printf("FAIL %s\n", what);
    fails++;
}
#define CHECK(c) do { if (!(c)) fail(#c); } while (0)

static void name_of(const uint8_t *n, int k, char *b)
{
    int root = 0, sh = chord_find(n, k, &root);
    b[0] = 0;
    if (k < 3 || sh < 1 || sh > 17)
        return;
    strcpy(b, NOTE_NAME[root]);
    strcat(b, SUF[sh - 1]);
}

int main(void)
{
    uint8_t nts[8];
    char nm[16];
    int i, r, root, sh;

    CHECK(CH_HELD == 0 && CH_TRIAD == 1 && CH_7TH == 2 && CH_9TH == 3 && CH_SSUS2 == 4 && CH_SSUS4 == 5);
    CHECK(CH_FIXED == 6 && CH_COND == 19 && NCHORD == 20);
    CHECK(!strcmp(CHORD_N[0], "held") && !strcmp(CHORD_N[6], "maj") && !strcmp(CHORD_N[8], "5"));
    CHECK(!strcmp(CHORD_N[18], "add9") && !strcmp(CHORD_N[19], "cond"));
    CHECK(CH_STEPS[3][2] == 1 && CH_STEPS[4][2] == 3);
    CHECK(CH_SEMI[12][4] == 14 && CHORD_MASK[13] == (1u | 1u << 2 | 1u << 4 | 1u << 7));
    CHECK(CHORD_NM == 20 && sizeof SUF / sizeof SUF[0] == 20);

    for (i = 0; i < CH_COND - CH_FIXED; i++)
        for (r = 0; r < 12; r++) {
            int n = CH_SEMI[i][0], k;
            for (k = 0; k < n; k++)
                nts[k] = (uint8_t)(48 + r + CH_SEMI[i][1 + k]);
            sh = chord_find(nts, n, &root);
            CHECK(sh && root == r);
        }

    {
        static const uint8_t C6[4] = {60, 64, 67, 69}, Am7[4] = {57, 60, 64, 67};
        static const uint8_t H[4] = {60, 63, 66, 70}, INV[3] = {64, 67, 72};
        static const uint8_t DIM7[4] = {60, 63, 66, 69}, FIFTH[2] = {60, 67};
        static const uint8_t UNK[3] = {60, 61, 62}, EXT[3] = {127, 120, 124};
        static const uint8_t CM[3] = {60, 63, 67}, SHUF[4] = {69, 60, 67, 64};
        static const uint8_t DUP[5] = {60, 72, 64, 67, 60};
        CHECK(chord_find(C6, 4, &root) == 12 && root == 0);     /* 6 */
        CHECK(chord_find(Am7, 4, &root) == 5 && root == 9);     /* m7 */
        CHECK(chord_find(H, 4, &root) == 11 && root == 0);      /* m7b5 */
        CHECK(chord_find(INV, 3, &root) == 1 && root == 0);     /* C, bass E */
        CHECK(chord_find(DIM7, 4, &root) == 10 && root == 0);
        CHECK(chord_find(FIFTH, 2, &root) == 18 && root == 0);  /* 5 */
        CHECK(chord_find(UNK, 3, &root) == 0);
        CHECK(chord_find(0, 0, &root) == 0);
        CHECK(chord_find(EXT, 3, &root) == 1 && root == 0);
        CHECK(chord_find(SHUF, 4, &root) == 12 && root == 0);
        CHECK(chord_find(DUP, 5, &root) == 1 && root == 0);
        name_of(C6, 4, nm); CHECK(!strcmp(nm, "C6"));
        name_of(Am7, 4, nm); CHECK(!strcmp(nm, "Am7"));
        name_of(H, 4, nm); CHECK(!strcmp(nm, "Cm7b5"));
        name_of(DIM7, 4, nm); CHECK(!strcmp(nm, "Cdim7"));
        name_of(INV, 3, nm); CHECK(!strcmp(nm, "C"));
        name_of(CM, 3, nm); CHECK(!strcmp(nm, "Cm"));
        name_of(FIFTH, 2, nm); CHECK(nm[0] == 0);
        name_of(UNK, 3, nm); CHECK(nm[0] == 0);
    }
    {
        static const uint8_t N4[4] = {60, 64, 67, 71}, N5[5] = {60, 64, 67, 70, 74};
        static const uint8_t N8[8] = {48, 52, 55, 60, 64, 67, 72, 76};
        CHECK(chord_find(N4, 4, &root) == 4 && root == 0);      /* maj7 */
        CHECK(chord_find(N5, 5, &root) == 19 && root == 0);     /* 9 */
        CHECK(chord_find(N8, 8, &root) == 1 && root == 0);
    }

    if (fails) {
        printf("%d chord checks failed\n", fails);
        return 1;
    }
    printf("ok chords\n");
    return 0;
}
