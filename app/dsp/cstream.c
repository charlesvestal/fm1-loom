/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 card streams, the audio render's side (cstream.h): a voice's frames from the head or the ring. */
#include "cstream.h"

void cs_start(cs_stream_t *st, const cs_src_t *src, const int16_t *head, uint32_t h0, uint32_t head_n, uint32_t at,
              uint32_t end, uint32_t ls, uint32_t le)
{
    st->src = 0;                          /* (the pump sees no source while the rest changes) */
    st->gen++;
    if (end > src->frames)
        end = src->frames;
    if (!(ls < le && le <= src->frames))
        ls = le = CS_NO_LOOP;
    if (h0 > src->frames)
        h0 = src->frames;
    if (head_n > src->frames - h0)
        head_n = src->frames - h0;
    st->head = head;
    st->h0 = h0;
    st->rdv = 0;
    st->hpk = 0;                          /* (the caller's to set, after) */
    st->head_n = head ? head_n : 0u;
    st->end = end;
    st->ls = ls;
    st->le = le;
    st->ch = src->ch;
    if (at > cs_way_end(st))
        at = cs_way_end(st);
    st->base = at;
    st->hi = at;
    st->rd = at;
    st->dry = 0;
    st->wq = 0;
    st->fps = (float)src->rate;           /* (its rate at its root, until the first play says) */
    st->src = src;
}

void cs_stop(cs_stream_t *st)
{
    st->src = 0;
    st->gen++;
}

/* the way's frame L into o[0..1]: 1, or 0 not there yet */
static inline int cs_get(const cs_stream_t *st, uint32_t L, uint32_t hi, int16_t *o)
{
    const uint32_t f = cs_file_frame(st, L);
    const int16_t *p;
    if (!st->hpk && f - st->h0 < st->head_n)
        p = st->head + (f - st->h0) * st->ch;
    else if (L < hi && L >= st->base && hi - L <= st->cap)
        p = st->ring + (L & (st->cap - 1u)) * st->ch;
    else
        return 0;
    o[0] = p[0];
    o[1] = st->ch == 2 ? p[1] : p[0];
    return 1;
}

/* DDPCM 4-bit's maps: libsac's quant_lut_dd4a.cpp (gitlab.com/mbitsnbites/libsac b7281a6), the values unchanged.
 *
 * Copyright (c) 2014 Marcus Geelnard
 *
 * This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held
 * liable for any damages arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose, including commercial applications, and to
 * alter it and redistribute it freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software.
 *    If you use this software in a product, an acknowledgment in the product documentation would be appreciated but
 *    is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original
 *    software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 * (Altered: the table's type and name; the decoder and encoder around it are LOOM-8's own, after libsac's format.) */
const int16_t cs_dd4_lut[64][16] = {
  // Linear part slope: 1
  {
    1,2,3,4,5,6,7,8,
    -1,-2,-3,-4,-5,-6,-7,-8
  },
  // Linear part slope: 2
  {
    1,3,4,6,9,12,16,22,
    -1,-3,-4,-6,-9,-12,-16,-22
  },
  // Linear part slope: 4.66667
  {
    2,6,10,15,20,26,33,46,
    -2,-6,-10,-15,-20,-26,-33,-46
  },
  // Linear part slope: 8
  {
    3,11,19,27,35,44,55,74,
    -3,-11,-19,-27,-35,-44,-55,-74
  },
  // Linear part slope: 11.3333
  {
    5,17,29,40,51,64,80,106,
    -5,-17,-29,-40,-51,-64,-80,-106
  },
  // Linear part slope: 16
  {
    7,23,39,55,71,88,109,143,
    -7,-23,-39,-55,-71,-88,-109,-143
  },
  // Linear part slope: 20
  {
    10,30,50,70,90,112,137,180,
    -10,-30,-50,-70,-90,-112,-137,-180
  },
  // Linear part slope: 24.3333
  {
    12,35,59,84,108,134,166,217,
    -12,-35,-59,-84,-108,-134,-166,-217
  },
  // Linear part slope: 29
  {
    14,42,71,99,129,160,198,259,
    -14,-42,-71,-99,-129,-160,-198,-259
  },
  // Linear part slope: 34
  {
    16,49,83,117,151,188,232,304,
    -16,-49,-83,-117,-151,-188,-232,-304
  },
  // Linear part slope: 39
  {
    19,56,94,133,173,216,267,349,
    -19,-56,-94,-133,-173,-216,-267,-349
  },
  // Linear part slope: 44.6667
  {
    21,64,108,152,198,248,306,401,
    -21,-64,-108,-152,-198,-248,-306,-401
  },
  // Linear part slope: 50.3333
  {
    24,73,122,172,224,280,346,453,
    -24,-73,-122,-172,-224,-280,-346,-453
  },
  // Linear part slope: 56.3333
  {
    27,81,136,191,250,312,387,506,
    -27,-81,-136,-191,-250,-312,-387,-506
  },
  // Linear part slope: 62.6667
  {
    30,90,151,213,278,348,431,565,
    -30,-90,-151,-213,-278,-348,-431,-565
  },
  // Linear part slope: 69.6667
  {
    33,100,167,236,309,386,479,627,
    -33,-100,-167,-236,-309,-386,-479,-627
  },
  // Linear part slope: 77
  {
    36,110,185,261,341,428,531,696,
    -36,-110,-185,-261,-341,-428,-531,-696
  },
  // Linear part slope: 84.6667
  {
    40,120,202,286,374,470,584,764,
    -40,-120,-202,-286,-374,-470,-584,-764
  },
  // Linear part slope: 92.3333
  {
    43,131,220,312,408,513,639,838,
    -43,-131,-220,-312,-408,-513,-639,-838
  },
  // Linear part slope: 101.667
  {
    48,144,242,342,449,565,703,922,
    -48,-144,-242,-342,-449,-565,-703,-922
  },
  // Linear part slope: 111
  {
    52,157,264,374,490,618,770,1011,
    -52,-157,-264,-374,-490,-618,-770,-1011
  },
  // Linear part slope: 121
  {
    57,171,287,407,534,674,840,1103,
    -57,-171,-287,-407,-534,-674,-840,-1103
  },
  // Linear part slope: 132
  {
    61,185,312,442,581,733,915,1202,
    -61,-185,-312,-442,-581,-733,-915,-1202
  },
  // Linear part slope: 142.667
  {
    66,200,338,478,628,794,992,1305,
    -66,-200,-338,-478,-628,-794,-992,-1305
  },
  // Linear part slope: 154.667
  {
    71,217,365,518,681,861,1076,1416,
    -71,-217,-365,-518,-681,-861,-1076,-1416
  },
  // Linear part slope: 167.667
  {
    77,235,395,561,738,934,1169,1540,
    -77,-235,-395,-561,-738,-934,-1169,-1540
  },
  // Linear part slope: 181.333
  {
    83,253,426,605,797,1010,1265,1668,
    -83,-253,-426,-605,-797,-1010,-1265,-1668
  },
  // Linear part slope: 196
  {
    90,272,459,652,860,1090,1368,1806,
    -90,-272,-459,-652,-860,-1090,-1368,-1806
  },
  // Linear part slope: 212.333
  {
    97,294,496,706,931,1182,1484,1960,
    -97,-294,-496,-706,-931,-1182,-1484,-1960
  },
  // Linear part slope: 229.667
  {
    105,318,537,763,1007,1279,1607,2125,
    -105,-318,-537,-763,-1007,-1279,-1607,-2125
  },
  // Linear part slope: 248.333
  {
    112,342,578,823,1087,1382,1738,2301,
    -112,-342,-578,-823,-1087,-1382,-1738,-2301
  },
  // Linear part slope: 268
  {
    121,369,624,888,1173,1493,1881,2491,
    -121,-369,-624,-888,-1173,-1493,-1881,-2491
  },
  // Linear part slope: 289
  {
    131,398,672,957,1265,1611,2030,2690,
    -131,-398,-672,-957,-1265,-1611,-2030,-2690
  },
  // Linear part slope: 312.333
  {
    141,428,723,1032,1365,1740,2194,2908,
    -141,-428,-723,-1032,-1365,-1740,-2194,-2908
  },
  // Linear part slope: 337.667
  {
    152,463,782,1115,1476,1882,2374,3150,
    -152,-463,-782,-1115,-1476,-1882,-2374,-3150
  },
  // Linear part slope: 365
  {
    164,500,846,1206,1595,2034,2569,3408,
    -164,-500,-846,-1206,-1595,-2034,-2569,-3408
  },
  // Linear part slope: 393.667
  {
    177,539,911,1299,1720,2195,2772,3679,
    -177,-539,-911,-1299,-1720,-2195,-2772,-3679
  },
  // Linear part slope: 424.667
  {
    190,581,982,1401,1855,2367,2991,3972,
    -190,-581,-982,-1401,-1855,-2367,-2991,-3972
  },
  // Linear part slope: 458.667
  {
    205,625,1058,1510,2001,2554,3229,4290,
    -205,-625,-1058,-1510,-2001,-2554,-3229,-4290
  },
  // Linear part slope: 494.667
  {
    221,674,1141,1628,2158,2755,3485,4632,
    -221,-674,-1141,-1628,-2158,-2755,-3485,-4632
  },
  // Linear part slope: 533.333
  {
    237,725,1228,1754,2325,2970,3757,4996,
    -237,-725,-1228,-1754,-2325,-2970,-3757,-4996
  },
  // Linear part slope: 574.667
  {
    255,781,1323,1890,2505,3201,4051,5389,
    -255,-781,-1323,-1890,-2505,-3201,-4051,-5389
  },
  // Linear part slope: 620
  {
    275,842,1426,2037,2702,3452,4369,5814,
    -275,-842,-1426,-2037,-2702,-3452,-4369,-5814
  },
  // Linear part slope: 668
  {
    296,907,1537,2195,2911,3721,4712,6272,
    -296,-907,-1537,-2195,-2911,-3721,-4712,-6272
  },
  // Linear part slope: 720.667
  {
    318,977,1656,2366,3139,4013,5082,6766,
    -318,-977,-1656,-2366,-3139,-4013,-5082,-6766
  },
  // Linear part slope: 777
  {
    343,1053,1785,2551,3384,4328,5482,7299,
    -343,-1053,-1785,-2551,-3384,-4328,-5482,-7299
  },
  // Linear part slope: 839
  {
    369,1135,1925,2752,3652,4670,5916,7880,
    -369,-1135,-1925,-2752,-3652,-4670,-5916,-7880
  },
  // Linear part slope: 905.667
  {
    398,1224,2077,2969,3941,5040,6384,8505,
    -398,-1224,-2077,-2969,-3941,-5040,-6384,-8505
  },
  // Linear part slope: 977.667
  {
    429,1321,2241,3205,4254,5440,6890,9178,
    -429,-1321,-2241,-3205,-4254,-5440,-6890,-9178
  },
  // Linear part slope: 1056.33
  {
    462,1426,2420,3461,4595,5876,7442,9913,
    -462,-1426,-2420,-3461,-4595,-5876,-7442,-9913
  },
  // Linear part slope: 1141
  {
    499,1539,2613,3738,4962,6346,8037,10707,
    -499,-1539,-2613,-3738,-4962,-6346,-8037,-10707
  },
  // Linear part slope: 1233.33
  {
    538,1662,2824,4040,5362,6855,8679,11558,
    -538,-1662,-2824,-4040,-5362,-6855,-8679,-11558
  },
  // Linear part slope: 1332.67
  {
    580,1796,3051,4366,5794,7408,9376,12485,
    -580,-1796,-3051,-4366,-5794,-7408,-9376,-12485
  },
  // Linear part slope: 1442.33
  {
    625,1939,3298,4719,6266,8008,10132,13484,
    -625,-1939,-3298,-4719,-6266,-8008,-10132,-13484
  },
  // Linear part slope: 1560.33
  {
    673,2094,3563,5103,6775,8658,10949,14567,
    -673,-2094,-3563,-5103,-6775,-8658,-10949,-14567
  },
  // Linear part slope: 1689
  {
    727,2267,3859,5525,7334,9366,11834,15729,
    -727,-2267,-3859,-5525,-7334,-9366,-11834,-15729
  },
  // Linear part slope: 1830
  {
    783,2453,4179,5983,7943,10139,12795,16989,
    -783,-2453,-4179,-5983,-7943,-10139,-12795,-16989
  },
  // Linear part slope: 1982.67
  {
    844,2656,4528,6483,8604,10977,13838,18355,
    -844,-2656,-4528,-6483,-8604,-10977,-13838,-18355
  },
  // Linear part slope: 2152
  {
    915,2881,4906,7028,9337,11901,14978,19790,
    -915,-2881,-4906,-7028,-9337,-11901,-14978,-19790
  },
  // Linear part slope: 2331.33
  {
    986,3122,5324,7629,10116,12880,16196,21370,
    -986,-3122,-5324,-7629,-10116,-12880,-16196,-21370
  },
  // Linear part slope: 2526.67
  {
    1075,3393,5784,8282,10973,13964,17524,23011,
    -1075,-3393,-5784,-8282,-10973,-13964,-17524,-23011
  },
  // Linear part slope: 2738.33
  {
    1165,3680,6276,8987,11895,15112,18914,24787,
    -1165,-3680,-6276,-8987,-11895,-15112,-18914,-24787
  },
  // Linear part slope: 2975
  {
    1264,3989,6822,9762,12914,16392,20468,26712,
    -1264,-3989,-6822,-9762,-12914,-16392,-20468,-26712
  },
  // Linear part slope: 3608
  {
    1531,4830,8253,11823,15654,19850,24813,32767,
    -1531,-4830,-8253,-11823,-15654,-19850,-24813,-32767
  }
};

static inline int cs_c16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

/* a DD4 block (one channel's 18 bytes) into o[0], o[2] ... (32 samples) */
static inline void cs_dd4_dec(const uint8_t *in, int16_t *o)
{
    int s1 = (int16_t)(in[0] | in[1] << 8), s2 = s1;
    const int16_t *m = cs_dd4_lut[((s1 << 3) & 0x38) | (in[2] >> 5)];
    const int pr = in[2] >> 4 & 1;
    o[0] = (int16_t)s1;
    int code = in[2] & 15;
    for (int k = 1; k < 32; k++) {
        if (k >= 2)
            code = k & 1 ? in[2 + (k >> 1)] & 15 : in[2 + (k >> 1)] >> 4;
        const int p = pr ? 2 * s1 - s2 : s1;
        s2 = s1;
        s1 = cs_c16(p + m[code]);
        o[k * 2] = (int16_t)s1;
    }
}
/* the block of sector sec's frame j (from the sector's start) into blk, both channels (a mono one twice) */
static void cs_dd4_blk(const uint8_t *sec, uint32_t j, int ch, int16_t *blk)
{
    for (int c = 0; c < ch; c++)
        cs_dd4_dec(sec + ((j >> 5) * (uint32_t)ch + (uint32_t)c) * 18u, blk + c);
    if (ch == 1)
        for (int k = 0; k < 32; k++)
            blk[k * 2 + 1] = blk[k * 2];
}

/* where the way's frame L is: the DD4 sector that holds it (the head's or a ring tile's), L's frame j in it, and the
 * frames of its block there [lo, top) (the head's: from j; no further than the head's, the tile's or the loop's end).
 * 0: not there (the head doesn't hold it, nor the ring yet: L < hi) */
static const uint8_t *cs_dd4_loc(cs_stream_t *st, uint32_t L, uint32_t hi, uint32_t *j, uint32_t *lo, uint32_t *top)
{
    const uint32_t f = cs_file_frame(st, L), fps = st->hpk ? CS_DD4_FPS(st->ch) : st->src->fps;
    if (f - st->h0 < st->head_n) {
        const uint32_t hf = f - st->h0, he = st->h0 + st->head_n;
        *j = hf % fps;
        uint32_t t = f - (*j & 31u) + 32u;       /* (its block's end, as file frames) */
        if (t > he)
            t = he;
        if (st->le != CS_NO_LOOP && t > st->le)
            t = st->le;
        *lo = *j;
        *top = *j + (t - f);
        return (const uint8_t *)(const void *)st->head + hf / fps * 512u;
    }
    if ((st->hpk && st->src->fmt != CS_DD4) || L >= hi || L < st->base || !st->ring || !st->cap)
        return 0;                                /* (a packed start of a file not DD4: an int16 ring, cs_get's) */
    cs_tiles_t *t = cs_tiles(st);
    const uint32_t wq = st->wq, ns = st->cap;
    uint32_t q = wq > ns ? wq - ns : 0u;         /* (the oldest tile kept) */
    const uint32_t qd = f / fps - t->sec0;       /* (no loop: the tile straight away) */
    if (st->le == CS_NO_LOOP && wq && qd >= q && qd < wq && L - t->L0[qd % ns] < t->n[qd % ns])
        q = qd;
    else
        while (q < wq && L - t->L0[q % ns] >= t->n[q % ns])
            q++;
    if (q >= wq || L < t->L0[q % ns])
        return 0;
    const uint32_t sl = q % ns, end = t->skip[sl] + t->n[sl];
    *j = t->skip[sl] + (L - t->L0[sl]);
    const uint32_t j0 = *j & ~31u;
    *lo = j0 > t->skip[sl] ? j0 : t->skip[sl];
    *top = j0 + 32u < end ? j0 + 32u : end;
    return (const uint8_t *)st->ring + sl * 512u;
}

/* the block holding the way's frame L into bc. 1, or 0 not there */
static int cs_dd4_fill(cs_stream_t *st, cs_blk_t *bc, uint32_t L, uint32_t hi)
{
    uint32_t j, lo, top;
    const uint8_t *sec = cs_dd4_loc(st, L, hi, &j, &lo, &top);
    if (!sec)
        return 0;
    const uint32_t j0 = j & ~31u;
    cs_dd4_blk(sec, j0, st->ch, bc->blk);
    if (st->ring && sec >= (const uint8_t *)st->ring && sec < (const uint8_t *)st->ring + st->cap * 512u)
        cs_tiles(st)->steps += 32u;
    bc->L0 = L - (j - lo);
    bc->n = (uint16_t)(top - lo);
    bc->off = (uint16_t)(lo - j0);
    bc->gen = st->gen;
    return 1;
}

/* a CS_DD4 stream's frame L: 1, or 0 not there */
static int cs_get_dd4(cs_stream_t *st, cs_blk_t *bc, uint32_t L, uint32_t hi, int16_t *o)
{
    if (!(bc->gen == st->gen && L - bc->L0 < bc->n) && !cs_dd4_fill(st, bc, L, hi))
        return 0;
    const int16_t *p = bc->blk + (L - bc->L0 + bc->off) * 2u;
    o[0] = p[0];
    o[1] = p[1];
    return 1;
}
/* a stream's frame L, any kind (dd4: the file DD4): 1, or 0 not there */
static inline int cs_get_any(cs_stream_t *st, cs_blk_t *bc, uint32_t L, uint32_t hi, int16_t *o, int dd4)
{
    if (dd4 || (st->hpk && cs_file_frame(st, L) - st->h0 < st->head_n))
        return cs_get_dd4(st, bc, L, hi, o);
    return cs_get(st, L, hi, o);
}

void cs_win(cs_stream_t *st, uint32_t w, int16_t *o)
{
    const uint32_t hi = st->hi, end = cs_way_end(st);
    const int dd4 = st->src && st->src->fmt == CS_DD4;
    cs_blk_t own;
    cs_blk_t *bc = &own;
    uint32_t dry = 0;
    own.gen = st->gen - 1u;
    if (dd4 && st->ring && st->cap)
        bc = &cs_tiles(st)->b;
    for (uint32_t k = 0; k < 33u;) {
        const uint32_t L = w + k;
        int16_t f[2];
        if ((dd4 || (st->hpk && cs_file_frame(st, L) - st->h0 < st->head_n)) && L < end) {   /* (a block's frames at once) */
            if (bc->gen == st->gen && L - bc->L0 < bc->n) {
                const int16_t *p = bc->blk + (L - bc->L0 + bc->off) * 2u;
                uint32_t r = bc->n - (L - bc->L0);
                if (r > 33u - k)
                    r = 33u - k;
                for (const int16_t *e = p + r * 2u; p < e; p += 2)
                    o[k++] = (int16_t)((p[0] + p[1]) >> 1);
                continue;
            }
            uint32_t j, lo, top;
            const uint8_t *sec;
            if (k == 32u && (sec = cs_dd4_loc(st, L, hi, &j, &lo, &top)) != 0 && !(j & 31u)) {
                const uint8_t *in = sec + (j >> 5) * st->ch * 18u;   /* (the next block's first: its own first bytes) */
                int v = (int16_t)(in[0] | in[1] << 8);
                if (st->ch == 2)
                    v = (v + (int16_t)(in[18] | in[19] << 8)) >> 1;
                o[k++] = (int16_t)v;
                continue;
            }
            if (k < 32u && cs_dd4_fill(st, bc, L, hi))
                continue;
        } else if (st->src && L < end && cs_get(st, L, hi, f)) {
            o[k++] = (int16_t)((f[0] + f[1]) >> 1);
            continue;
        }
        o[k] = 0;
        dry += L >= st->base && L < end && k < 32u;
        k++;
    }
    if (!st->rdv && w > st->rd)
        st->rd = w;
    st->dry += dry;
    cs_dry_kit += dry;
    if (dry && st->src && w - st->base < st->src->rate / 5u)
        cs_dry_kit_start += dry;
}

void cs_head_win(const cs_src_t *s, const int16_t *head, uint32_t head_n, uint32_t w, int16_t *o)
{
    uint32_t k = 0;
    if (s->fmt == CS_DD4) {
        int16_t blk[64];
        const uint32_t fps = s->fps;
        if (w < head_n) {
            const uint32_t j = w % fps;
            cs_dd4_blk((const uint8_t *)(const void *)head + w / fps * 512u, j & ~31u, s->ch, blk);
            for (; k < 32u && w + k < head_n; k++)
                o[k] = (int16_t)((blk[k * 2] + blk[k * 2 + 1]) >> 1);
            if (k == 32u && w + 32u < head_n) {  /* (the next block's first: its own first bytes) */
                const uint32_t f = w + 32u, jj = f % fps;
                const uint8_t *in = (const uint8_t *)(const void *)head + f / fps * 512u + (jj >> 5) * s->ch * 18u;
                int v = (int16_t)(in[0] | in[1] << 8);
                if (s->ch == 2)
                    v = (v + (int16_t)(in[18] | in[19] << 8)) >> 1;
                o[k++] = (int16_t)v;
            }
        }
    } else {
        const int16_t *p = head + w * s->ch;
        for (; k < 33u && w + k < head_n; k++, p += s->ch)
            o[k] = s->ch == 2 ? (int16_t)((p[0] + p[1]) >> 1) : p[0];
    }
    for (; k < 33u; k++)
        o[k] = 0;
}

uint32_t cs_dry_start, cs_dry_kit, cs_dry_kit_start;
int cs_play(cs_stream_t *st, uint32_t *pos, float *fr, float inc, float *l, float *r, int m, int peek)
{
    if (!st->src || !(inc > 0.0f))
        return 0;
    const uint32_t end = cs_way_end(st), hi = st->hi;
    uint32_t p = *pos, dry = 0;
    const uint32_t p0 = p;
    float f = *fr;
    int k = 0;
    int16_t a[2] = {0, 0}, b[2] = {0, 0};
    uint32_t have = 0xFFFFFFFFu;          /* the frame now in b, when it was there (a step of one reuses it as a) */
    uint32_t ap = 0xFFFFFFFFu;            /* the frame a and b are for (a step of none keeps both) */
    int adry = 0;
    const int dd4 = st->src->fmt == CS_DD4, blk = dd4 || st->hpk;
    cs_blk_t own;                         /* (no ring: the voice's block for this call, from the head) */
    cs_blk_t *bc = &own;
    own.gen = st->gen - 1u;
    if (dd4 && st->ring && st->cap)
        bc = &cs_tiles(st)->b;
    for (; k < m && p < end; k++) {
        if (blk) {                                       /* (DD4: straight from the block decoded, while it lasts) */
            const cs_blk_t *t = bc;
            if (t->gen == st->gen && p - t->L0 < t->n && p + 1u - t->L0 < t->n && p + 1u < end) {
                const uint32_t lo = t->L0, top = t->L0 + t->n;
                const int16_t *B = t->blk + (uint32_t)t->off * 2u;
                while (k < m && p + 1u < top && p >= lo) {
                    const int16_t *pa = B + (p - lo) * 2u;
                    const float x0 = (float)pa[0] + (float)(pa[2] - pa[0]) * f;
                    const float x1 = (float)pa[1] + (float)(pa[3] - pa[1]) * f;
                    if (r) {
                        l[k] = x0 * (1.0f / 32768.0f);
                        r[k] = x1 * (1.0f / 32768.0f);
                    } else {
                        l[k] = (x0 + x1) * (0.5f / 32768.0f);
                    }
                    f += inc;
                    const uint32_t step = (uint32_t)f;
                    p += step;
                    f -= (float)step;
                    k++;
                }
                ap = have = 0xFFFFFFFFu;
                if (k >= m || p >= end)
                    break;
            }
        }
        if (ap != p) {
            adry = 0;
            if (have == p) {
                a[0] = b[0];
                a[1] = b[1];
            } else if (!cs_get_any(st, bc, p, hi, a, dd4)) {
                a[0] = a[1] = 0;
                adry = 1;
            }
            ap = p;
            have = p + 1u;
            if (p + 1u >= end) {
                b[0] = b[1] = 0;
            } else if (!cs_get_any(st, bc, p + 1u, hi, b, dd4)) {
                b[0] = b[1] = 0;
                have = 0xFFFFFFFFu;
            }
        }
        dry += (uint32_t)adry;
        const float x0 = (float)a[0] + (float)(b[0] - a[0]) * f;
        const float x1 = (float)a[1] + (float)(b[1] - a[1]) * f;
        if (r) {
            l[k] = x0 * (1.0f / 32768.0f);
            r[k] = x1 * (1.0f / 32768.0f);
        } else {
            l[k] = (x0 + x1) * (0.5f / 32768.0f);
        }
        f += inc;
        const uint32_t step = (uint32_t)f;
        p += step;
        f -= (float)step;
    }
    if (!peek) {
        st->fps = inc * CS_SR;            /* (the file's frames a second it takes) */
        st->rd = p;
        st->dry += dry;
        if (dry && p0 - st->base < st->src->rate / 5u)
            cs_dry_start += dry;
    }
    *pos = p;
    *fr = f;
    return k;
}
