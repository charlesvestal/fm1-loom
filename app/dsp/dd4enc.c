/* SPDX-License-Identifier: MPL-2.0 */
/* DDPCM 4-bit's encoder (cstream.h CS_DD4; the decoder: card.c, cstream.c), a unit of its own at -O2 (the card build's
 * o2: tools/card_conf.py). Packing a long sample is all encoding: 13 ms a sector at -Oz in the unity build. Its output
 * is the same as before it moved (2026-12-06), byte for byte: a try stops once its error reaches the best (it can no
 * longer win: only a smaller one replaces the best), and the nearest step is found by halves (the map's 8 sizes
 * rise), the nearest maps tried first, and the nearest map found by halves too. */
#include <stdint.h>
#include "cstream.h"

void cs_dd_put(const int16_t *x, uint32_t n, int ch, uint8_t *o);

static inline int dd_c16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

/* x[0..32) (one channel) as the block o with map and predictor pr: its squared error (the decoder's own result), or
 * more than lim once past it (o then unfinished; at lim already when tie is 0: a tie would not win) */
static float dd_try(const int16_t *x, int map, int pr, uint8_t *o, float lim, int tie)
{
    const int16_t *m = cs_dd4_lut[map];
    const int s = x[0], st = ((s >> 3) << 3) | (map >> 3);
    int bst = st;
    for (int k = -8; k <= 8; k += 16) {    /* (the start's 13 bits: the nearest of three) */
        const int v = st + k;
        if (v >= -32768 && v <= 32767 && (v > s ? v - s : s - v) < (bst > s ? bst - s : s - bst))
            bst = v;
    }
    float err = (float)(bst - s) * (float)(bst - s);
    for (int k = 0; k < 18; k++)
        o[k] = 0;
    o[0] = (uint8_t)bst;
    o[1] = (uint8_t)(bst >> 8);
    o[2] = (uint8_t)((map & 7) << 5 | pr << 4);
    int s1 = bst, s2 = bst;
    for (int k = 1; k < 32; k++) {
        const int p = pr ? 2 * s1 - s2 : s1, d = x[k] - p, a = d < 0 ? -d : d;
        int c = 0;                       /* (the nearest of the map's 8 sizes: the last at most a, by halves) */
        if (m[4] <= a)
            c = 4;
        if (m[c + 2] <= a)
            c += 2;
        if (m[c + 1] <= a)
            c += 1;
        if (c < 7 && m[c + 1] - a < a - m[c])
            c++;
        if (d < 0)
            c += 8;
        const int r = dd_c16(p + m[c]), e = x[k] - r;
        err += (float)e * (float)e;
        if (err > lim || (err == lim && !tie))
            return err;
        s2 = s1;
        s1 = r;
        if (k == 1)
            o[2] |= (uint8_t)c;
        else
            o[3 + (k - 2) / 2] |= (uint8_t)((k - 2) & 1 ? c : c << 4);
    }
    return err;
}

/* the map whose top step is nearest mx (the lower of two as near): the top steps rise with the map */
static int dd_nearest(int mx)
{
    int lo = 0, hi = 64;
    while (lo < hi) {                    /* (the first top at least mx) */
        const int m = (lo + hi) >> 1;
        if (cs_dd4_lut[m][7] < mx)
            lo = m + 1;
        else
            hi = m;
    }
    if (lo == 64)
        return 63;
    if (lo == 0)
        return 0;
    return cs_dd4_lut[lo][7] - mx < mx - cs_dd4_lut[lo - 1][7] ? lo : lo - 1;
}

/* x[0..32) as the block o: each predictor with the maps near the one whose top fits the largest step (libsac's pick,
 * from 6 below to 1 above: as good as all 128 tries on the test material). The nearest maps tried first, so the other
 * tries stop early; the least error wins, and of equal ones the first in the order predictor, map (as before) */
static void dd_enc(const int16_t *x, uint8_t *o)
{
    uint8_t t[18];
    int m0[2], bk = 1 << 30;
    float best = 3.4e38f;
    for (int pr = 0; pr < 2; pr++) {
        int mx = 0;
        for (int k = 1; k < 32; k++) {
            const int d = x[k] - (pr && k >= 2 ? 2 * x[k - 1] - x[k - 2] : x[k - 1]), a = d < 0 ? -d : d;
            if (a > mx)
                mx = a;
        }
        m0[pr] = dd_nearest(mx);
    }
    for (int pass = 0; pass < 2; pass++)
        for (int pr = 0; pr < 2; pr++)
            for (int m = m0[pr] - 6 < 0 ? 0 : m0[pr] - 6; m <= m0[pr] + 1 && m < 64; m++) {
                if ((m == m0[pr]) != !pass)
                    continue;                /* (pass 0: the nearest maps; pass 1: the rest) */
                const int key = pr * 64 + m;
                const float e = dd_try(x, m, pr, t, best, key < bk);
                if (e < best || (e == best && key < bk)) {
                    best = e;
                    bk = key;
                    for (int k = 0; k < 18; k++)
                        o[k] = t[k];
                }
            }
}

void cs_dd_put(const int16_t *x, uint32_t n, int ch, uint8_t *o)
{
    int16_t blk[32];
    for (int k = 0; k < 512; k++)
        o[k] = 0;
    for (uint32_t j = 0; j < CS_DD4_FPS(ch); j += 32u)
        for (int c = 0; c < ch; c++) {
            for (uint32_t k = 0; k < 32u; k++)
                blk[k] = j + k < n ? x[(j + k) * (uint32_t)ch + (uint32_t)c] : 0;
            dd_enc(blk, o + ((j >> 5) * (uint32_t)ch + (uint32_t)c) * 18u);
        }
}
