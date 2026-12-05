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
    for (; k < m && p < end; k++) {
        if (have == p) {
            a[0] = b[0];
            a[1] = b[1];
        } else if (!cs_get(st, p, hi, a)) {
            a[0] = a[1] = 0;
            dry++;
        }
        have = p + 1u;
        if (p + 1u >= end) {
            b[0] = b[1] = 0;
        } else if (!cs_get(st, p + 1u, hi, b)) {
            b[0] = b[1] = 0;
            have = 0xFFFFFFFFu;
        }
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
