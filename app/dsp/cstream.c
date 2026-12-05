/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 card streams, the audio render's side (cstream.h): a voice's frames from the head or the ring. */
#include "cstream.h"

void cs_start(cs_stream_t *st, const cs_src_t *src, const int16_t *head, uint32_t head_n, uint32_t at, uint32_t end,
              uint32_t ls, uint32_t le)
{
    st->src = 0;                          /* (the pump sees no source while the rest changes) */
    st->gen++;
    if (end > src->frames)
        end = src->frames;
    if (!(ls < le && le <= src->frames))
        ls = le = CS_NO_LOOP;
    if (head_n > src->frames)
        head_n = src->frames;
    st->head = head;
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
    if (f < st->head_n)
        p = st->head + f * st->ch;
    else if (L < hi && L >= st->base && hi - L <= st->cap)
        p = st->ring + (L & (st->cap - 1u)) * st->ch;
    else
        return 0;
    o[0] = p[0];
    o[1] = st->ch == 2 ? p[1] : p[0];
    return 1;
}

/* IMA ADPCM's tables (in RAM: the render never reads the flash) */
static int16_t ADP_STEP_R[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
static int8_t ADP_IDX_R[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

static inline int16_t adp_r(int nib, int16_t *pred, uint8_t *idx)
{
    const int step = ADP_STEP_R[*idx];
    int d = step >> 3;
    if (nib & 4)
        d += step;
    if (nib & 2)
        d += step >> 1;
    if (nib & 1)
        d += step >> 2;
    const int p = *pred + (nib & 8 ? -d : d);
    *pred = (int16_t)(p > 32767 ? 32767 : p < -32768 ? -32768 : p);
    const int i = *idx + ADP_IDX_R[nib];
    *idx = (uint8_t)(i < 0 ? 0 : i > 88 ? 88 : i);
    return *pred;
}

/* a CS_ADP stream's frame L, decoded from its tile (cs_tiles_t): 1, or 0 not there */
static int cs_get_adp(cs_stream_t *st, uint32_t L, uint32_t hi, int16_t *o)
{
    const uint32_t f = cs_file_frame(st, L);
    if (f < st->head_n) {
        const int16_t *p = st->head + f * st->ch;
        o[0] = p[0];
        o[1] = st->ch == 2 ? p[1] : p[0];
        return 1;
    }
    if (L >= hi || L < st->base || !st->ring || !st->cap)
        return 0;
    cs_tiles_t *t = cs_tiles(st);
    const uint32_t wq = st->wq, ns = st->cap;
    uint32_t q = t->cq;
    int ok = t->cgen == st->gen;
    if (!ok || q >= wq || q + ns < wq || L < t->L0[q % ns]) {   /* (the oldest tile kept, then forward) */
        q = wq > ns ? wq - ns : 0u;
        ok = 0;
    }
    while (q < wq && L - t->L0[q % ns] >= t->n[q % ns]) {
        q++;
        ok = 0;
    }
    if (q >= wq || L < t->L0[q % ns])
        return 0;
    const uint32_t sl = q % ns, j = t->skip[sl] + (L - t->L0[sl]);   /* the sector's frame wanted */
    const uint8_t *b = (const uint8_t *)st->ring + sl * 512u;
    if (ok && j + 2u == t->cj) {
        o[0] = t->cm[0];
        o[1] = t->cm[1];
        return 1;
    }
    if (!ok || j + 1u < t->cj) {         /* (another tile, or further behind: from the sector's own states) */
        t->cp[0] = (int16_t)(b[0] | b[1] << 8);
        t->ci[0] = b[2] > 88 ? 88 : b[2];
        t->cp[1] = (int16_t)(b[4] | b[5] << 8);
        t->ci[1] = b[6] > 88 ? 88 : b[6];
        t->cj = 0;
        t->cq = q;
        t->cgen = st->gen;
    }
    const uint8_t *d = b + 4u * st->ch;
    while (t->cj <= j) {
        const uint32_t k = t->cj++;
        t->cm[0] = t->cl[0];
        t->cm[1] = t->cl[1];
        t->steps++;
        if (st->ch == 2) {
            t->cl[0] = adp_r(d[k] & 15, &t->cp[0], &t->ci[0]);
            t->cl[1] = adp_r(d[k] >> 4, &t->cp[1], &t->ci[1]);
        } else {
            t->cl[0] = t->cl[1] = adp_r(k & 1u ? d[k >> 1] >> 4 : d[k >> 1] & 15, &t->cp[0], &t->ci[0]);
        }
    }
    o[0] = t->cl[0];
    o[1] = t->cl[1];
    return 1;
}

int cs_play(cs_stream_t *st, uint32_t *pos, float *fr, float inc, float *l, float *r, int m, int peek)
{
    if (!st->src || !(inc > 0.0f))
        return 0;
    const uint32_t end = cs_way_end(st), hi = st->hi;
    uint32_t p = *pos, dry = 0;
    float f = *fr;
    int k = 0;
    int16_t a[2] = {0, 0}, b[2] = {0, 0};
    uint32_t have = 0xFFFFFFFFu;          /* the frame now in b, when it was there (a step of one reuses it as a) */
    uint32_t ap = 0xFFFFFFFFu;            /* the frame a and b are for (a step of none keeps both) */
    int adry = 0;
    const int adp = st->src->fmt == CS_ADP;
    for (; k < m && p < end; k++) {
        if (ap != p) {
            adry = 0;
            if (have == p) {
                a[0] = b[0];
                a[1] = b[1];
            } else if (!(adp ? cs_get_adp(st, p, hi, a) : cs_get(st, p, hi, a))) {
                a[0] = a[1] = 0;
                adry = 1;
            }
            ap = p;
            have = p + 1u;
            if (p + 1u >= end) {
                b[0] = b[1] = 0;
            } else if (!(adp ? cs_get_adp(st, p + 1u, hi, b) : cs_get(st, p + 1u, hi, b))) {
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
    }
    *pos = p;
    *fr = f;
    return k;
}
