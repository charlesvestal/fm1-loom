/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 card streams, the main loop's side (card.h). In the unity build with the card (FM1B_SD); on its own in
 * tests/host/cstream_test.c, which gives it FatFs on a volume in memory and the plat_* it calls. */
#ifdef PLAT_HOST
#include <string.h>                                /* (on the FM-1: felucca-bsp's chip/libc.c, in the unity build) */
#endif
#include "card.h"
#include "plat.h"
#include "fatfs/ff.h"

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

/* ---- the WAV header ---- */
int cs_wav_parse(cs_rd_fn rd, void *ctx, uint32_t size, cs_src_t *s)
{
    uint8_t h[40];
    uint32_t off = 12, tag = 0, bits = 0, align = 0, dlen = 0;
    int have_fmt = 0, have_data = 0;
    memset(s, 0, sizeof *s);
    if (size >= 512 && rd(ctx, 0, h, 24) == 0 && !memcmp(h, "L8S1", 4)) {   /* LOOM-8's packed copy */
        s->ch = h[5];
        s->rate = le32(h + 8);
        s->frames = le32(h + 12);
        s->ls = le32(h + 16);
        s->le = le32(h + 20);
        s->data = 512;
        if (s->ch < 1 || s->ch > 2 || !s->rate || (h[4] != L8S_PCM && h[4] != L8S_ADP))
            return CS_E_FMT;
        if (h[4] == L8S_PCM) {
            s->fmt = CS_S16;
            s->bpf = (uint8_t)(2u * s->ch);
            if (s->frames > (size - 512u) / s->bpf)
                return CS_E_FMT;
        } else {
            s->fmt = CS_ADP;
            s->fps = (uint16_t)CS_ADP_FPS(s->ch);
            if ((s->frames + s->fps - 1u) / s->fps > (size - 512u) / 512u)
                return CS_E_FMT;
        }
        if (!s->frames)
            return CS_E_EMPTY;
        if (!(s->ls < s->le && s->le <= s->frames))
            s->ls = s->le = CS_NO_LOOP;
        return 0;
    }
    if (size < 12 || rd(ctx, 0, h, 12) || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4))
        return CS_E_FMT;
    for (int chunks = 0; off + 8 <= size && chunks < 64; chunks++) {
        if (rd(ctx, off, h, 8))
            return CS_E_IO;
        const uint32_t len = le32(h + 4), body = off + 8;
        const uint32_t room = size - body;
        if (!memcmp(h, "fmt ", 4)) {
            if (len < 16 || len > room || rd(ctx, body, h, len < 40 ? len : 40))
                return CS_E_FMT;
            tag = le16(h);
            if (tag == 0xFFFEu && len >= 40)
                tag = le16(h + 24);         /* WAVE_FORMAT_EXTENSIBLE: its subformat's first two bytes */
            s->ch = (uint8_t)le16(h + 2);
            s->rate = le32(h + 4);
            align = le16(h + 12);
            bits = le16(h + 14);
            have_fmt = 1;
        } else if (!memcmp(h, "data", 4)) {
            s->data = body;
            dlen = len > room ? room : len;   /* (a recording cut short, or a streaming writer's 0xFFFFFFFF) */
            have_data = 1;
        } else if (!memcmp(h, "smpl", 4) && len >= 36 + 24 && len <= room) {
            uint8_t lp[24];
            if (rd(ctx, body + 28, h, 4) == 0 && le32(h) > 0 && rd(ctx, body + 36, lp, 24) == 0) {
                s->ls = le32(lp + 8);
                s->le = le32(lp + 12) + 1u;   /* (the WAV's end is the loop's last frame) */
            }
        }
        if (len > room)
            break;
        off = body + len + (len & 1u);
    }
    if (!have_fmt || !have_data)
        return CS_E_FMT;
    if (s->ch < 1 || s->ch > 8 || s->rate == 0)
        return CS_E_FMT;
    if (s->ch > 2)
        return CS_E_CH;
    if (tag == 1u && (bits == 8 || bits == 16 || bits == 24 || bits == 32))
        s->fmt = (uint8_t)(bits == 8 ? CS_U8 : bits == 16 ? CS_S16 : bits == 24 ? CS_S24 : CS_S32);
    else if (tag == 3u && bits == 32)
        s->fmt = CS_F32;
    else
        return CS_E_CODEC;
    s->bpf = (uint8_t)(s->ch * bits / 8u);
    if (align != s->bpf)
        return CS_E_FMT;
    s->frames = dlen / s->bpf;
    if (!s->frames)
        return CS_E_EMPTY;
    if (!(s->ls < s->le && s->le <= s->frames))
        s->ls = s->le = CS_NO_LOOP;
    return 0;
}

void cs_conv(const uint8_t *b, int fmt, int ch, int16_t *o)
{
    for (int c = 0; c < ch; c++) {
        switch (fmt) {
        case CS_U8:
            o[c] = (int16_t)(((int)b[0] - 128) * 256);
            b += 1;
            break;
        case CS_S16:
            o[c] = (int16_t)le16(b);
            b += 2;
            break;
        case CS_S24:
            o[c] = (int16_t)le16(b + 1);
            b += 3;
            break;
        case CS_S32:
            o[c] = (int16_t)le16(b + 2);
            b += 4;
            break;
        default: {                          /* CS_F32 */
            union { uint32_t u; float f; } v;
            v.u = le32(b);
            float x = v.f * 32768.0f;
            if (!(x == x))                  /* (a NaN: silence) */
                x = 0.0f;
            x = x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x;
            o[c] = (int16_t)(x + (x < 0.0f ? -0.5f : 0.5f));
            b += 4;
            break;
        }
        }
    }
}

/* ---- IMA ADPCM, a sector at a time ---- */
static const int16_t ADP_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
static const int8_t ADP_IDX[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

static inline int adp_dec(int nib, int *pred, int *idx)
{
    const int step = ADP_STEP[*idx];
    int d = step >> 3;
    if (nib & 4)
        d += step;
    if (nib & 2)
        d += step >> 1;
    if (nib & 1)
        d += step >> 2;
    int p = *pred + (nib & 8 ? -d : d);
    *pred = p > 32767 ? 32767 : p < -32768 ? -32768 : p;
    const int i = *idx + ADP_IDX[nib];
    *idx = i < 0 ? 0 : i > 88 ? 88 : i;
    return *pred;
}

/* frames [skip, skip + n) of the ADPCM sector b (ch channels) as the frames base, base + 1 ... of dst (& mask) */
static void adp_sector(const uint8_t *b, int ch, uint32_t skip, uint32_t n, int16_t *dst, uint32_t base,
                       uint32_t mask)
{
    int p0 = (int16_t)le16(b), i0 = b[2] > 88 ? 88 : b[2], p1 = 0, i1 = 0;
    const uint8_t *d = b + 4 * ch;
    if (ch == 2) {
        p1 = (int16_t)le16(b + 4);
        i1 = b[6] > 88 ? 88 : b[6];
        for (uint32_t j = 0; j < skip + n; j++) {
            const int a = adp_dec(d[j] & 15, &p0, &i0), c = adp_dec(d[j] >> 4, &p1, &i1);
            if (j >= skip) {
                int16_t *o = dst + ((base + j - skip) & mask) * 2u;
                o[0] = (int16_t)a;
                o[1] = (int16_t)c;
            }
        }
    } else {
        for (uint32_t j = 0; j < skip + n; j++) {
            const int a = adp_dec(j & 1u ? d[j >> 1] >> 4 : d[j >> 1] & 15, &p0, &i0);
            if (j >= skip)
                dst[(base + j - skip) & mask] = (int16_t)a;
        }
    }
}

static int adp_enc(int x, int *pred, int *idx)   /* one sample: its nibble, the state moved as the decoder will */
{
    int step = ADP_STEP[*idx], diff = x - *pred, nib = 0;
    if (diff < 0) {
        nib = 8;
        diff = -diff;
    }
    if (diff >= step) {
        nib |= 4;
        diff -= step;
    }
    step >>= 1;
    if (diff >= step) {
        nib |= 2;
        diff -= step;
    }
    step >>= 1;
    if (diff >= step)
        nib |= 1;
    adp_dec(nib, pred, idx);
    return nib;
}

/* frames x[0..n) (ch interleaved; n <= fps, the rest of the sector silence) as one ADPCM sector o, from the states
 * pred / idx (each channel's: moved on) */
static void adp_put(const int16_t *x, uint32_t n, int ch, int *pred, int *idx, uint8_t *o)
{
    const uint32_t fps = CS_ADP_FPS(ch);
    uint8_t *d = o + 4 * ch;
    for (int c = 0; c < ch; c++) {
        o[4 * c] = (uint8_t)pred[c];
        o[4 * c + 1] = (uint8_t)(pred[c] >> 8);
        o[4 * c + 2] = (uint8_t)idx[c];
        o[4 * c + 3] = 0;
    }
    for (uint32_t j = 0; j < fps; j++) {
        if (ch == 2) {
            const int a = adp_enc(j < n ? x[2 * j] : 0, &pred[0], &idx[0]);
            const int b = adp_enc(j < n ? x[2 * j + 1] : 0, &pred[1], &idx[1]);
            d[j] = (uint8_t)(a | b << 4);
        } else {
            const int a = adp_enc(j < n ? x[j] : 0, &pred[0], &idx[0]);
            if (j & 1u)
                d[j >> 1] = (uint8_t)(d[j >> 1] | a << 4);
            else
                d[j >> 1] = (uint8_t)a;
        }
    }
}

/* ---- opening a file ---- */
cs_stat_t cs_stat;
static uint8_t cs_buf[CS_BOUNCE * 512] __attribute__((aligned(4)));   /* the pump's reads (DMA: aligned, main RAM) */
static int fil_rd(void *ctx, uint32_t off, void *buf, uint32_t n)
{
    FIL *f = (FIL *)ctx;
    UINT got = 0;
    if (f_lseek(f, off) != FR_OK || f_read(f, buf, n, &got) != FR_OK || got != n)
        return -1;
    return 0;
}


int cs_open(const char *path, cs_src_t *s, FIL *keep)
{
    FIL f, *fp = keep ? keep : &f;
    DWORD tbl[2 * CS_RUNS + 2];
    int rc;
    if (f_open(fp, path, FA_READ) != FR_OK)
        return CS_E_IO;
    rc = cs_wav_parse(fil_rd, fp, (uint32_t)f_size(fp), s);
    if (rc)
        goto out;
    /* its sectors: FatFs's link map (fast seek), as runs of the card's sectors */
    fp->cltbl = tbl;
    tbl[0] = sizeof tbl / sizeof tbl[0];
    if (f_lseek(fp, CREATE_LINKMAP) != FR_OK) {
        rc = tbl[0] > sizeof tbl / sizeof tbl[0] ? CS_E_FRAG : CS_E_IO;
        fp->cltbl = 0;
        goto out;
    }
    {
        const FATFS *fs = fp->obj.fs;
        uint32_t fsec = 0;
        s->nrun = 0;
        for (const DWORD *t = tbl + 1; t[0]; t += 2) {
            if (s->nrun == CS_RUNS) {
                rc = CS_E_FRAG;
                break;
            }
            cs_run_t *r = &s->run[s->nrun++];
            r->fsec = fsec;
            r->lba = (uint32_t)(fs->database + (LBA_t)fs->csize * (t[1] - 2u));
            r->n = (uint32_t)t[0] * fs->csize;
            fsec += r->n;
        }
    }
    fp->cltbl = 0;
out:
    if (rc || !keep)
        f_close(fp);
    return rc;
}

int cs_read(FIL *f, const cs_src_t *s, uint32_t f0, uint32_t n, int16_t *out)
{
    if (f0 > s->frames || n > s->frames - f0)
        return CS_E_IO;
    if (s->fmt == CS_ADP) {
        while (n) {
            const uint32_t sec = f0 / s->fps, off = f0 % s->fps, k = s->fps - off < n ? s->fps - off : n;
            UINT got = 0;
            if (f_lseek(f, s->data + sec * 512u) != FR_OK || f_read(f, cs_buf, 512, &got) != FR_OK || got != 512)
                return CS_E_IO;
            adp_sector(cs_buf, s->ch, off, k, out, 0, 0xFFFFFFFFu);
            out += k * s->ch;
            f0 += k;
            n -= k;
        }
        return 0;
    }
    if (f_lseek(f, s->data + f0 * s->bpf) != FR_OK)
        return CS_E_IO;
    while (n) {
        uint32_t k = (uint32_t)sizeof cs_buf / s->bpf;
        UINT got = 0;
        if (k > n)
            k = n;
        if (f_read(f, cs_buf, k * s->bpf, &got) != FR_OK || got != k * s->bpf)
            return CS_E_IO;
        for (uint32_t j = 0; j < k; j++, out += s->ch)
            cs_conv(cs_buf + j * s->bpf, s->fmt, s->ch, out);
        n -= k;
    }
    return 0;
}

/* ---- packed copies ---- */
int cs_pack(const char *src, const char *dst, int codec, uint8_t *work)
{
    static FIL fi, fo;                   /* (FatFs's objects: main loop only, one pack at a time) */
    cs_src_t s;
    int16_t *x = (int16_t *)(void *)work;            /* a sector's frames, int16 (2032 B at most) */
    uint8_t *o = work + 2048;                         /* the sector written */
    int pred[2] = {0, 0}, idx[2] = {0, 0}, rc;
    UINT put;
    if ((rc = cs_open(src, &s, &fi)) != 0)
        return rc;
    const uint32_t per = codec == L8S_ADP ? CS_ADP_FPS(s.ch) : 256u / s.ch;   /* frames a sector */
    const uint32_t nsec = (s.frames + per - 1u) / per;
    rc = CS_E_PACK;
    if (f_open(&fo, dst, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        goto out_in;
    if (f_expand(&fo, (FSIZE_t)(nsec + 1u) * 512u, 1) != FR_OK)   /* (contiguous: one run to stream) */
        goto out;
    memset(o, 0, 512);
    memcpy(o, "L8S1", 4);
    o[4] = (uint8_t)codec;
    o[5] = s.ch;
    for (int i = 0; i < 4; i++) {
        o[8 + i] = (uint8_t)(s.rate >> (8 * i));
        o[12 + i] = (uint8_t)(s.frames >> (8 * i));
        o[16 + i] = (uint8_t)(s.ls >> (8 * i));
        o[20 + i] = (uint8_t)(s.le >> (8 * i));
    }
    if (f_write(&fo, o, 512, &put) != FR_OK || put != 512)
        goto out;
    for (uint32_t f0 = 0; f0 < s.frames; f0 += per) {
        const uint32_t n = s.frames - f0 < per ? s.frames - f0 : per;
        if ((rc = cs_read(&fi, &s, f0, n, x)) != 0)
            goto out;
        rc = CS_E_PACK;
        if (codec == L8S_ADP) {
            adp_put(x, n, s.ch, pred, idx, o);
        } else {
            memset(o, 0, 512);
            memcpy(o, x, n * 2u * s.ch);
        }
        if (f_write(&fo, o, 512, &put) != FR_OK || put != 512)
            goto out;
    }
    rc = 0;
out:
    if (f_close(&fo) != FR_OK && !rc)
        rc = CS_E_PACK;
    if (rc)
        f_unlink(dst);
out_in:
    f_close(&fi);
    return rc;
}

/* ---- the pump ---- */
static int cs_lba(const cs_src_t *s, uint32_t fsec, uint32_t *lba, uint32_t *room)
{
    for (int i = 0; i < s->nrun; i++)
        if (fsec - s->run[i].fsec < s->run[i].n) {
            *lba = s->run[i].lba + (fsec - s->run[i].fsec);
            *room = s->run[i].n - (fsec - s->run[i].fsec);
            return 0;
        }
    return -1;
}

/* the frame after `at` that the card must give: past the head (a start in it), else at */
static uint32_t past_head(const cs_stream_t *st, uint32_t at)
{
    uint32_t h = st->head_n < cs_way_end(st) ? st->head_n : cs_way_end(st);
    if (at < h && (st->le == CS_NO_LOOP || h <= st->le))
        return h;
    return at;
}

/* a read planned for a stream: the start it is for, where the ring stood, and what its bytes still owe */
typedef struct {
    uint32_t gen, hi, cap;               /* the start, the ring's end and size it was planned against */
    uint32_t want;                       /* frames it may still put in the ring */
    uint32_t seg;                        /* frames to the file's segment end (a loop's end, or the file's) */
    uint32_t skip;                       /* bytes of the first sector before the next frame's */
} cs_plan_t;

/* the next read for st, up to kmax sectors: their count (0: nothing to do now) and the first's lba, or CS_E_IO */
static int plan(cs_stream_t *st, uint32_t kmax, uint32_t *lba, cs_plan_t *pl)
{
    uint32_t f0 = plat_lock();
    const cs_src_t *s = st->src;
    const uint32_t gen = st->gen, rd = st->rd, base = st->base, cap = st->cap;
    uint32_t hi = st->hi;
    plat_unlock(f0);
    if (!s)
        return 0;
    if (st->p_gen != gen || st->p_at != hi || rd > hi) {   /* a new start, or the voice ran past: begin again here */
        uint32_t at = hi > rd ? hi : rd;
        if (at == base)
            at = past_head(st, at);
        if (at != hi) {
            f0 = plat_lock();
            if (st->gen == gen && st->hi == hi)
                st->hi = at;
            plat_unlock(f0);
            hi = at;
        }
        st->p_gen = gen;
        st->p_at = hi;
        st->p_nc = 0;
    }
    const uint32_t end = cs_way_end(st);
    if (s->fmt == CS_ADP) {              /* tiles: whole sectors, as many as the voice is past */
        if (hi >= end || !cap || !st->ring)
            return 0;
        const cs_tiles_t *t = cs_tiles(st);
        const uint32_t wq = st->wq;
        uint32_t q = wq > cap ? wq - cap : 0u, room;
        while (q < wq && t->L0[q % cap] + t->n[q % cap] <= rd)
            q++;                         /* (the oldest tile the voice still needs) */
        const uint32_t freet = cap - (wq - q);
        const uint32_t f = cs_file_frame(st, hi);
        const uint32_t seg = (st->le != CS_NO_LOOP ? st->le : st->end) - f;
        const uint32_t skip = f % s->fps, all = (skip + seg + s->fps - 1u) / s->fps;
        uint32_t k = all < freet ? all : freet;
        /* a few sectors at a time (a read's cost is mostly its command), unless short (CS_URGENT_MS left) */
        if (k < all && k < CS_BOUNCE && (float)(hi - (rd < hi ? rd : hi)) * 1000.0f > CS_URGENT_MS * st->fps)
            return 0;
        if (k > kmax)
            k = kmax;
        if (!k)
            return 0;
        if (cs_lba(s, s->data / 512u + f / s->fps, lba, &room))
            return CS_E_IO;
        if (k > room)
            k = room;
        pl->gen = gen;
        pl->hi = hi;
        pl->cap = cap;
        pl->want = seg;
        pl->seg = seg;
        pl->skip = skip;
        return (int)k;
    }
    if (hi >= end || rd + cap <= hi || !cap)
        return 0;
    const uint32_t f = cs_file_frame(st, hi);
    const uint32_t seg = (st->le != CS_NO_LOOP ? st->le : st->end) - f;   /* frames to the file's segment end */
    const uint32_t space = rd + cap - hi;
    const uint32_t want = space < seg ? space : seg;
    const uint32_t nb = s->data + f * s->bpf + st->p_nc;                  /* the next byte to read */
    const uint32_t need = want * s->bpf - st->p_nc, fsec = nb >> 9, skip = nb & 511u;
    uint32_t k = want == seg ? (need + skip + 511u) / 512u : (need + skip) / 512u, room;
    /* a whole read at a time (a read's cost is mostly its command): less only near the segment's end, or when the
     * stream is short (CS_URGENT_MS left) */
    if (k < CS_BOUNCE && want != seg && (float)(hi - (rd < hi ? rd : hi)) * 1000.0f > CS_URGENT_MS * st->fps)
        return 0;
    if (k > kmax)
        k = kmax;
    if (!k)
        return 0;
    if (cs_lba(s, fsec, lba, &room))
        return CS_E_IO;
    if (k > room)
        k = room;
    pl->gen = gen;
    pl->hi = hi;
    pl->cap = cap;
    pl->want = want;
    pl->seg = seg;
    pl->skip = skip;
    return (int)k;
}

/* n bytes read for pl (whole sectors; the first's from pl->skip) into st's ring, under the lock, and only for the
 * start they were read for: the ring is the voice's memory, which a stop meanwhile gave back to the pool (gen moved).
 * 0, or 1: stale (restarted or stopped meanwhile: what was read is the old start's) */
static int take(cs_stream_t *st, cs_plan_t *pl, const uint8_t *b, uint32_t n)
{
    const cs_src_t *s = st->src;
    const uint32_t f0 = plat_lock();
    if (st->gen != pl->gen || st->hi != pl->hi || st->cap != pl->cap || !s) {
        st->p_gen = pl->gen - 1u;
        plat_unlock(f0);
        return 1;
    }
    if (s->fmt == CS_ADP) {              /* whole sectors into the ring's tiles, with their places */
        cs_tiles_t *t = cs_tiles(st);
        uint32_t hi = pl->hi;
        for (uint32_t o = 0; o < n && pl->seg; o += 512u) {
            const uint32_t sl = st->wq % pl->cap;
            uint32_t nf = s->fps - pl->skip;
            if (nf > pl->seg)
                nf = pl->seg;
            memcpy((uint8_t *)st->ring + sl * 512u, b + o, 512);
            t->L0[sl] = hi;
            t->skip[sl] = (uint16_t)pl->skip;
            t->n[sl] = (uint16_t)nf;
            st->wq++;
            hi += nf;
            pl->want -= nf;
            pl->seg -= nf;
            pl->skip = 0;
        }
        st->p_nc = 0;
        st->hi = hi;
        st->p_at = hi;
        plat_unlock(f0);
        pl->hi = hi;
        return 0;
    }
    const uint32_t hi = pl->hi, total = st->p_nc + n - pl->skip;   /* the carried bytes, then the sectors' from skip */
    uint32_t nf = total / s->bpf, j = 0;
    const uint8_t *p = b + pl->skip;
    const uint32_t mask = pl->cap - 1u;
    int16_t *const ring = st->ring;
    if (nf > pl->want)
        nf = pl->want;
    if (st->p_nc && nf) {
        uint8_t fr[8];
        const uint32_t rest = s->bpf - st->p_nc;
        memcpy(fr, st->p_carry, st->p_nc);
        memcpy(fr + st->p_nc, p, rest);
        cs_conv(fr, s->fmt, s->ch, ring + (hi & mask) * s->ch);
        p += rest;
        j = 1;
    }
    for (; j < nf; j++, p += s->bpf)
        cs_conv(p, s->fmt, s->ch, ring + ((hi + j) & mask) * s->ch);
    if (nf == pl->seg) {
        st->p_nc = 0;                        /* the segment's end: a loop goes on at its start, a byte of its own */
    } else if (nf == 0) {                    /* (the carry and one sector still short of a frame: carry them all) */
        memcpy(st->p_carry + st->p_nc, b + pl->skip, n - pl->skip);
        st->p_nc = (uint8_t)(st->p_nc + n - pl->skip);
    } else {
        const uint32_t left = (uint32_t)(b + n - p);   /* (< bpf: a frame's first bytes) */
        memcpy(st->p_carry, p, left);
        st->p_nc = (uint8_t)left;
    }
    st->hi = hi + nf;
    st->p_at = hi + nf;
    plat_unlock(f0);
    pl->hi = hi + nf;
    pl->want -= nf;
    pl->seg -= nf;
    pl->skip = 0;
    return 0;
}

static void read_t(uint32_t t0, uint32_t k)   /* (cs_stat: a read's time) */
{
    const uint32_t dt = plat_cycles() - t0;
    cs_stat.reads++;
    cs_stat.secs += k;
    cs_stat.rd_sum += dt;
    if (dt > cs_stat.rd_worst)
        cs_stat.rd_worst = dt;
}

/* the most urgent stream not tried yet (the least time to its ring's end at the speed it plays): its index, or -1 */
static int urgent(cs_stream_t *const *st, int n, uint32_t tried)
{
    int best = -1;
    float bt = 0.0f;
    for (int i = 0; i < n; i++) {
        const cs_stream_t *t = st[i];
        if (!t->src || (tried >> i & 1u))
            continue;
        const uint32_t ahead = t->hi > t->rd ? t->hi - t->rd : 0u;
        const float fps = t->fps > 1.0f ? t->fps : 1.0f;
        /* a stream already dry (its ring empty past its head) last: past the card's speed the ones that can still
         * be kept go first, so that one voice runs dry and not all of them in turn */
        const float left = ahead == 0u && t->dry ? 1e6f + (float)t->dry : (float)ahead / fps;
        if (best < 0 || left < bt) {
            best = i;
            bt = left;
        }
    }
    return best;
}

#if FM1B_SD_AHEAD
/* Read ahead (fm1.toml sd_read_ahead: fm1-base's stream, its blocks taken in SPI1's interrupt while the main loop does
 * other work): one read open at a time, for the most urgent stream, CS_RUN sectors at most; each call takes the
 * blocks that came in meanwhile, never waiting for one. The LCD ends the card's side of a read between calls;
 * fm1-base opens it again where it was */
#ifndef CS_RUN
#define CS_RUN 32u
#endif
static struct {
    cs_stream_t *st;                     /* the stream the open read is for (0: none open) */
    cs_plan_t pl;
    uint32_t left;                       /* its sectors still to come */
    uint32_t t0, k;                      /* (cs_stat: when it opened, its sectors) */
} cs_run;
static uint8_t cs_blk[512] __attribute__((aligned(4)));

static void run_end(void)
{
    plat_sd_close();
    if (cs_run.st)
        read_t(cs_run.t0, cs_run.k - cs_run.left);
    cs_run.st = 0;
}

int cs_pump(cs_stream_t *const *st, int n, uint32_t max_sec)
{
    uint32_t done = 0, tried = 0;
    int rc = 0;
    if (n > 32)
        n = 32;
    while (done < max_sec) {
        if (!cs_run.st) {
            uint32_t lba;
            const int best = urgent(st, n, tried);
            if (best < 0)
                break;
            const int k = plan(st[best], CS_RUN, &lba, &cs_run.pl);
            if (k <= 0) {
                if (k < 0)
                    rc = CS_E_IO;
                tried |= 1u << best;
                continue;
            }
            if (plat_sd_read_open(lba, (uint32_t)k)) {
                rc = CS_E_IO;
                tried |= 1u << best;
                continue;
            }
            cs_run.st = st[best];
            cs_run.left = cs_run.k = (uint32_t)k;
            cs_run.t0 = plat_cycles();
        }
        const int r = plat_sd_read_next(cs_blk, 0);
        if (r == SD_E_BUSY || r == SD_E_CRC)     /* (not in yet; a damaged block: the same block at the next call) */
            break;
        if (r) {
            run_end();
            rc = CS_E_IO;
            break;
        }
        done++;
        cs_run.left--;
        if (take(cs_run.st, &cs_run.pl, cs_blk, 512u) || !cs_run.left)
            run_end();
    }
    return done ? (int)done : rc;
}
#else
/* one read for st, up to kmax sectors: the sectors read (0: nothing to do now), or CS_E_IO */
static int fill(cs_stream_t *st, uint32_t kmax)
{
    cs_plan_t pl;
    uint32_t lba;
    int k = plan(st, kmax < CS_BOUNCE ? kmax : CS_BOUNCE, &lba, &pl);
    if (k <= 0)
        return k;
    const uint32_t t0 = plat_cycles();
    const int bad = plat_sd_read(lba, cs_buf, (uint32_t)k);
    read_t(t0, (uint32_t)k);
    if (bad)
        return CS_E_IO;
    take(st, &pl, cs_buf, (uint32_t)k * 512u);
    return k;
}

int cs_pump(cs_stream_t *const *st, int n, uint32_t max_sec)
{
    uint32_t done = 0, tried = 0;          /* tried: the streams with nothing to do this call (a bit each) */
    int rc = 0;
    if (n > 32)
        n = 32;
    while (done < max_sec) {
        const int best = urgent(st, n, tried);
        if (best < 0)
            break;
        const int k = fill(st[best], max_sec - done);
        if (k < 0) {
            rc = CS_E_IO;
            tried |= 1u << best;
        } else if (k == 0) {
            tried |= 1u << best;
        } else {
            done += (uint32_t)k;
        }
    }
    return done ? (int)done : rc;
}
#endif

float cs_lead(cs_stream_t *const *st, int n)
{
    float best = 1e9f;
    for (int i = 0; i < n; i++) {
        const cs_stream_t *t = st[i];
        if (!t->src || t->hi >= cs_way_end(t))
            continue;
        const uint32_t ahead = t->hi > t->rd ? t->hi - t->rd : 0u;
        const float left = (float)ahead / (t->fps > 1.0f ? t->fps : 1.0f);
        if (left < best)
            best = left;
    }
    return best;
}
