/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 samples (sample.h): the factory bank, the user bank, the IMA ADPCM decoder. The decoder is the
 * standard IMA one (IMA Digital Audio Focus and Technical Working Groups, "Recommended Practices for Enhancing
 * Digital Audio Compatibility in Multimedia Systems", 1992), run a block at a time from the block's checkpoint. */
#include "sample.h"
#include "../names.h"
#if FM1B_SD
#include "cards/cstream.h"
extern cs_stream_t smp_cs[];
int smp_card_loading(int i);                 /* (lcard.c: user slot i's file coming in) */
#endif
/* the factory set built in: the host simulator, the DSP tests and the emulator (no flash to fit); on the FM-1 its
 * rows are empty since 0.8 and play the bank's entries of the factory set (the installer puts them there). The card
 * build's rows (the simulator's too) play files on the card: card numbers CS_NTAB.. (smp_card_put, lcard.c) */
#if defined(PLAT_HOST) && !defined(SMP_FACT_MOVED) && !FM1B_SD
#define SMP_FACT_BUILTIN 1
#else
#define SMP_FACT_BUILTIN 0
#endif
#include "samples.h"                      /* build/gen: tools/gen_samples.py */
_Static_assert(SMP_NFACT == SMP_NFROWS, "the factory rows (sample.h SMP_NFROWS)");
_Static_assert(SMP_FACT_BREAK == SMP_BREAK, "the break's place in the factory bank (sample.h SMP_BREAK)");
_Static_assert(SMP_FACT_NBREAK == SMP_NBREAK && SMP_FACT_TEXTURE == SMP_TEXTURE, "the breaks and the texture (sample.h)");
_Static_assert(SMP_FACT_NSET + SMP_FACT_NEXTRA == SMP_NFENT && SMP_FACT_NSET == SMP_BREAK,
               "the factory set: the rows before the breaks and after them, its entries in the bank (sample.h SMP_NFENT)");

static const int16_t IMA_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767};
static const int8_t IMA_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static smp_t fact[SMP_NFACT];
static uint8_t fact_ready;
#if FM1B_SD
#define SMP_NENT_RAM SMP_NUSER                /* (the card build: its slots only, no bank: 520 B of RAM) */
#else
#define SMP_NENT_RAM SMP_NENT
#endif
static smp_t user[SMP_NENT_RAM];          /* the bank's entries, in its order */
static volatile uint8_t user_n;           /* how many */
static uint8_t vis[SMP_NUSER];            /* user slot j -> its entry (the factory set's entries are no slots) */
static volatile uint8_t vis_n;
static uint8_t wtv[SMP_NWT];              /* user wavetable k -> its entry (SMP_E_WT) */
static volatile uint8_t wt_n;
static uint32_t user_bytes;
static uint32_t user_blk = SMP_BLK;       /* the bank's checkpoints: every SMP_BLK, or SMP_BLK_V2 (a version 2 bank) */
static const uint8_t *user_reg[SMP_NREG];
#if !FM1B_SD
static char empty_name[SMP_NUSER][SMP_NAME];
#endif
/* a moved factory sample (its row empty, n 0: the breaks since 0.7, the rest on the FM-1 since 0.8) -> its entry in
 * the bank (the factory set's entry of its name, else the first entry of its name), -1 none; set by smp_user_scan
 * before user_n, read beside it */
static int8_t moved[SMP_NFACT];

static void fact_init(void)
{
    int i, k;
    for (i = 0; i < SMP_NFACT; i++) {
        smp_t *s = &fact[i];
        char nb[TXT_MAX];
        const char *nm = txt(nm_at(SMP_FACT_NAME, i), nb);
#if SMP_FACT_BUILTIN
        s->adp = SMP_FACT_ADP + SMP_FACT[i].adp;
        s->ck = SMP_FACT_CK + SMP_FACT[i].ck;
        s->n = SMP_FACT[i].n;
#else
        s->adp = 0;
        s->ck = 0;
        s->n = 0;                             /* (in the bank) */
#endif
        s->adp2 = 0;
        s->split = s->n;
        s->rate = SMP_FACT[i].rate;
        s->ls = SMP_FACT[i].ls;
        s->le = SMP_FACT[i].le;
        s->root = SMP_FACT[i].root;
        s->bars = SMP_FACT[i].bars;
        for (k = 0; k < SMP_NAME - 1 && nm[k]; k++)
            s->name[k] = nm[k];
        s->name[k] = 0;
        moved[i] = -1;
#ifdef PLAT_WEB
        if (!s->n && i >= SMP_FACT_BREAK && i < SMP_FACT_BREAK + SMP_FACT_NBREAK) {   /* the emulator: the breaks
                                                                                     * built in (samples.h SMP_WEB) */
            s->adp = SMP_WEB_ADP + SMP_WEB[i - SMP_FACT_BREAK][0];
            s->ck = SMP_WEB_CK + SMP_WEB[i - SMP_FACT_BREAK][1];
            s->n = s->split = SMP_WEB[i - SMP_FACT_BREAK][2];
        }
#endif
    }
#if !FM1B_SD                                    /* (the card build: an empty slot is "no sample") */
    for (i = 0; i < SMP_NUSER; i++) {           /* "user 1" .. "user 32" */
        char *e = empty_name[i];
        const char *w = "user ";
        while (*w)
            *e++ = *w++;
        if (i + 1 >= 10)
            *e++ = (char)('0' + (i + 1) / 10);
        *e++ = (char)('0' + (i + 1) % 10);
        *e = 0;
    }
#endif
    fact_ready = 1;
}

const uint16_t smp_nslots = SMP_NFACT + SMP_NUSER;
int smp_factory(void) { return SMP_NFACT; }
int smp_user_count(void) { return user_n; }
int smp_user_slots(void) { return vis_n; }
int smp_wt_count(void) { return wt_n; }
const int8_t *smp_wt(int k, int *frames, const char **name)
{
    const smp_t *s;
    if (k < 0 || k >= (int)wt_n)
        return 0;
    s = &user[wtv[k]];
    if (frames)
        *frames = (int)(s->n / SMP_WT_N);
    if (name)
        *name = s->name;
    return (const int8_t *)s->adp;
}
const smp_t *smp_entry(int i) { return i >= 0 && i < (int)user_n ? &user[i] : 0; }
uint32_t smp_user_bytes(void) { return user_n ? user_bytes : 0u; }

const smp_t *smp_get(int i)
{
    if (!fact_ready)
        fact_init();
    if (i >= 0 && i < SMP_NFACT) {
        if (fact[i].n)
            return &fact[i];
        i = moved[i];                         /* moved to the user bank: there by its name, or nothing */
        return i >= 0 && i < (int)user_n ? &user[i] : 0;
    }
    i -= SMP_NFACT;
    if (i >= 0 && i < (int)vis_n)
#if FM1B_SD
        return user[vis[i]].n ? &user[vis[i]] : 0;   /* (a card slot whose file is missing: its name, no sound) */
#else
        return &user[vis[i]];
#endif
    return 0;
}

/* user slot i (a knob's value, from SMP_NFACT) is the entry a factory place stands for (the breaks added as a pack:
 * the place shows them; the knob and a random pick pass the slot, so they are not on it twice: issue from a tester,
 * 2026-12-15) */
int smp_dup(int i)
{
    i -= SMP_NFACT;
    if (i < 0 || i >= (int)vis_n)
        return 0;
    for (int f = 0; f < SMP_NFACT; f++)
        if (!fact[f].n && moved[f] == (int8_t)vis[i])
            return 1;
    return 0;
}

const smp_t *(*volatile smp_get_far)(int i) = smp_get;
#ifdef PLAT_HOST
uint16_t smp_rev(int i) { return i >= 0 && i < SMP_NFACT && fact[i].n ? 0 : smp_gen; }
#endif

const char *smp_name(int i)
{
    const smp_t *s = smp_get(i);
    if (s)
        return s->name;
    if (i >= 0 && i < SMP_NFACT)
        return fact[i].name;                  /* a moved one not installed: still its name */
    i -= SMP_NFACT;
#if FM1B_SD
    if (i >= 0 && i < (int)vis_n && user[vis[i]].name[0])
        return user[vis[i]].name;
    if (i >= 0 && i < SMP_NUSER && smp_card_loading(i))
        return "loading";                     /* (its file coming in: not "no sample", 2026-12-09) */
    return i >= 0 && i < SMP_NUSER ? "no sample" : "-";
#else
    return i >= 0 && i < SMP_NUSER ? empty_name[i] : "-";
#endif
}

#if FM1B_SD
const void *smp_card_mips_of(int j) { return j >= 0 && j < CS_NSLOT ? cse_mips_of[j] : 0; }   /* (fm1-base cards) */
void smp_card_put(int j, const smp_t *t)
{
    smp_t *u;
    if (!fact_ready)
        fact_init();
    if (j >= SMP_NUSER && j < SMP_NUSER + SMP_NFACT) {   /* a factory row's file: its data, the row's own name, root,
                                                         * loop and bars (the file is the row's samples) */
        u = &fact[j - SMP_NUSER];
        u->n = 0;
        __asm__ volatile("" ::: "memory");
        u->ck = 0;
        u->adp = t ? t->adp : 0;
        u->adp2 = t ? t->adp2 : 0;
        if (t) {
            u->rate = t->rate;
            u->split = t->n;
            __asm__ volatile("" ::: "memory");
            u->n = t->n;
        }
        smp_gen++;
        return;
    }
    if (j < 0 || j >= SMP_NUSER)
        return;
    u = &user[j];
    u->n = 0;                                 /* (silent first: the audio reads the slot as it changes) */
    __asm__ volatile("" ::: "memory");
    if (t) {
        const uint32_t n = t->n;
        *u = *t;
        u->n = 0;
        __asm__ volatile("" ::: "memory");
        u->n = n;
    } else {
        u->adp = u->adp2 = 0;
        u->ck = 0;
        u->name[0] = 0;
    }
    for (int k = 0; k < SMP_NUSER; k++)       /* (the slots are the entries, in order) */
        vis[k] = (uint8_t)k;
    vis_n = SMP_NUSER;
    user_n = SMP_NUSER;
    smp_gen++;
}
#endif

/* n IMA steps from the state (*pred, *idx) at sample i; the samples into out (0: only the state moves) */
static void ima_run(const uint8_t *a, uint32_t i, uint32_t n, int32_t *ppred, int32_t *pidx, int16_t *out)
{
    int32_t pred = *ppred, idx = *pidx;
    uint32_t half = (i & 1u) * 4u;                   /* (the byte's half: 0 the low one, first, or 4) */
    for (a += i >> 1; n; n--) {
        uint32_t code = (uint32_t)*a >> half;
        a += half >> 2;
        half ^= 4u;
        int32_t step = IMA_STEP[idx], vd = step >> 3;
        if (code & 4u)
            vd += step;
        if (code & 2u)
            vd += step >> 1;
        if (code & 1u)
            vd += step >> 2;
        pred = code & 8u ? pred - vd : pred + vd;
        pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
        idx += IMA_IDX[code & 7u];
        idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
        if (out)
            *out++ = (int16_t)pred;
    }
    *ppred = pred;
    *pidx = idx;
}

/* as ima_run over the sample's ADPCM, which may go on in a second window from sample s->split (even) */
static void ima_span(const smp_t *s, uint32_t i, uint32_t n, int32_t *ppred, int32_t *pidx, int16_t *out)
{
    uint32_t k;
    if (i + n <= s->split) {
        ima_run(s->adp, i, n, ppred, pidx, out);
        return;
    }
    if (i >= s->split) {
        ima_run(s->adp2, i - s->split, n, ppred, pidx, out);
        return;
    }
    k = s->split - i;                                /* across the windows' seam */
    ima_run(s->adp, i, k, ppred, pidx, out);
    ima_run(s->adp2, 0, n - k, ppred, pidx, out ? out + k : 0);
}

void smp_fill(smp_cache_t *c, const smp_t *s, int32_t w) { smp_fill_h(c, s, w, 0); }
void smp_fill_h(smp_cache_t *c, const smp_t *s, int32_t w, int16_t *h)
{
    (void)h;                                         /* (a card sample's: the standard build has none) */
    uint32_t n = s->n > (uint32_t)w ? s->n - (uint32_t)w : 0u, k;
    int32_t pred = 0, idx = 0;
    if (n > SMP_WIN + 1u)
        n = SMP_WIN + 1u;
#if FM1B_SD
    if (!s->ck) {                                    /* no checkpoints: a card sample, from its start in flash (silence
                                                       * past it: a short one is there whole, cstore.c) */
        const cs_ent_t *e = (const cs_ent_t *)(const void *)s->adp2;
        cs_stream_t *st = c->st ? &smp_cs[c->st - 1] : 0;
        if (st && st->src == &e->src && st->le == CS_NO_LOOP) {
            const int on = c->s == s && c->w >= 0 && c->w + (int32_t)SMP_WIN == w;
            if (!on || c->idx)
                c->pred = 0;                         /* (h, a grain's: its history not this window's before) */
            cs_win_on(st, (uint32_t)w, c->b, on ? c->b : 0, on ? h : 0, &c->pred);   /* (the window before, when this
                                                  * one follows it: carried on from; c->pred h's valid flag, a card
                                                  * window's pred otherwise unused) */
            c->idx = 0;                              /* (its frames not the head's: may be held or faded) */
        } else
        {                                            /* (the window before, from the head too: carried on from) */
            const int on = c->s == s && c->w + (int32_t)SMP_WIN == w && c->idx == 1u;
            cs_head_win(&e->src, cs_ent_head(e), e->head_n < s->n ? e->head_n : s->n, (uint32_t)w, c->b, on ? c->b : 0);
            c->idx = 1;
        }
        c->w = w;
        c->s = s;
        return;
    }
#endif
    if (c->s == s && w == c->w + SMP_WIN && n) {     /* the next window: on from where the last one stopped (its
                                                       * last sample is this one's first) */
        pred = c->pred;
        idx = c->idx;
        c->b[0] = c->b[SMP_WIN];
        ima_span(s, (uint32_t)w + 1u, n - 1u, &pred, &idx, c->b + 1);
    } else {                                         /* from the checkpoint before it */
        uint32_t blk = s >= user && s < user + SMP_NENT_RAM ? user_blk : SMP_BLK;   /* (a user sample: its bank's) */
        uint32_t ck = s->ck[(uint32_t)w / blk], skip = (uint32_t)w % blk;
        pred = (int16_t)(ck & 0xFFFFu);
        idx = (int32_t)(ck >> 16);
        if (idx > 88)
            idx = 88;
        if (skip)
            ima_span(s, (uint32_t)w - skip, skip, &pred, &idx, 0);
        ima_span(s, (uint32_t)w, n, &pred, &idx, c->b);
    }
    for (k = n; k < SMP_WIN + 1u; k++)
        c->b[k] = 0;
    c->w = w;
    c->s = s;
    c->pred = (int16_t)pred;
    c->idx = (uint8_t)idx;
}

/* a stretch at a time, inside the window decoded and the region. Forwards below the sample's rate an output passes one of
 * its samples at most: the pair it lies between is read only then (a the first, nx the next, d between them), and most
 * often used twice. Else each output reads its pair, and fr (backwards inc is taken from it) gives it its whole part */
int smp_play_h(smp_cache_t *c, int16_t *h, const smp_t *s, int32_t *ppos, float *pfr, float inc, int dir, int32_t lo,
               int32_t hi, float *out, int m)
{
    int32_t pos = *ppos;
    float fr = *pfr, a, nx, d, *o = out, *const oe = out + m;
    const int slow = dir > 0 && inc < 0.999f;        /* (fr is below 1, or 1 after a turn: its sum below 2) */
    if (hi > (int32_t)s->n)
        hi = (int32_t)s->n;
    if (lo < 0)
        lo = 0;
    if (dir <= 0)
        inc = -inc;
    while (o < oe && pos >= lo && pos < hi) {
        const int16_t *p, *pe;
        if (c->s != s || c->w < 0 || (uint32_t)(pos - c->w) >= SMP_WIN)   /* the next window (b[SMP_WIN] is its first:
                                                                           * the interpolation's) */
            smp_fill_h(c, s, pos & ~(SMP_WIN - 1), h);
        p = c->b + (pos - c->w);
        pe = c->b + (hi - c->w < SMP_WIN ? hi - c->w : SMP_WIN);
        if (slow) {
            a = (float)p[0];
            nx = (float)*++p;                        /* (p at the pair's second: pe one on too) */
            d = nx - a;
            do {
                *o++ = (a + d * fr) * (1.0f / 32768.0f);
                fr += inc;
                if (fr >= 1.0f) {
                    fr -= 1.0f;
                    if (++p > pe)
                        break;
                    a = nx;
                    nx = (float)*p;
                    d = nx - a;
                }
            } while (o < oe);
            p--;
        } else {
            const int16_t *const ps = c->b + (lo > c->w ? lo - c->w : 0);
            do {
                int32_t w;
                a = (float)p[0];
                d = (float)(p[1] - p[0]);
                *o++ = (a + d * fr) * (1.0f / 32768.0f);
                fr += inc;
                w = (int32_t)fr;
                if ((float)w > fr)                   /* (its floor below 0 too) */
                    w--;
                fr -= (float)w;
                p += w;
            } while (o < oe && p >= ps && p < pe);
        }
        pos = c->w + (int32_t)(p - c->b);
    }
    *ppos = pos;
    *pfr = fr;
    return (int)(o - out);
}

/* ---- the user bank ---- */
uint32_t smp_crc32_more(uint32_t c, const uint8_t *p, uint32_t n)   /* zlib CRC-32, 4 bits a step */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    c = ~c;
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}
uint32_t smp_crc32(const uint8_t *p, uint32_t n) { return smp_crc32_more(0u, p, n); }

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void smp_user_attach(const uint8_t *const *reg)
{
    for (int r = 0; r < SMP_NREG; r++)
        user_reg[r] = reg ? reg[r] : 0;
}
void smp_user_drop(void) { vis_n = 0; user_n = 0; }

/* bank bytes from virtual offset v: where they are and how many follow in v's window (0: past the bank, or the
 * window not attached) */
static const uint8_t *vptr(uint32_t v, uint32_t *room)
{
    uint32_t off;
    int r = smp_reg_of(v, &off);
    if (r < 0 || !user_reg[r]) {
        *room = 0;
        return 0;
    }
    *room = smp_reg_off(r) + smp_reg_size(r) - off;
    return user_reg[r] + (off - smp_reg_off(r));
}

int smp_bank_crc(uint32_t len, uint32_t *crc)
{
    uint32_t v = SMP_BANK_HDR, c = 0, room;
    if (len > SMP_BANK_SIZE - SMP_BANK_HDR)
        return -1;
    while (len) {
        const uint8_t *p = vptr(v, &room);
        if (!p)
            return -1;
        if (room > len)
            room = len;
        c = smp_crc32_more(c, p, room);
        v += room;
        len -= room;
    }
    *crc = c;
    return 0;
}

volatile uint16_t smp_gen;

static uint32_t cut_f(const uint8_t *p, int k)   /* (slice 1's: sample.h cuts_t; a sample's own points begin with a 0) */
{
    uint32_t f;
    if (!k && (!p[0] || p[0] >= SMP_NCUT))
        return 0;
    f = (uint32_t)p[k ? 2 * k : 2 * (int)SMP_NCUT - 2] | (uint32_t)p[k ? 2 * k + 1 : 2 * (int)SMP_NCUT - 1] << 8;
    return !k && f == 0xFFFFu ? 0u : f;
}
uint32_t smp_cut_at(smp_pts_t pt, uint32_t n, int ns, int k)
{
    uint32_t f;
    if (!pt.n)
        return (uint32_t)k * n / (uint32_t)ns;
    if (k >= (int)pt.n)
        return n;
    f = cut_f(pt.p, k);
    return (n >> 16) * f + (((n & 0xFFFFu) * f) >> 16);
}
int cuts_valid(smp_pts_t pt, uint32_t n)
{
    uint32_t a, b;
    if (pt.n < 2u || pt.n > SMP_NCUT)
        return 0;
    a = smp_cut_at(pt, n, 1, 0);
    for (int k = 1; k <= (int)pt.n; k++, a = b) {
        b = smp_cut_at(pt, n, 1, k);
        if (b < a + SMP_CUT_MIN)
            return 0;
    }
    return 1;
}

static uint32_t chk(uint32_t h, uint32_t v) { return (h ^ v) * 0x9E3779B1u; }
uint8_t smp_check(const smp_t *s)
{
    uint32_t h = 0;
    for (const char *p = s->name; *p; p++)       /* (it always ends in a 0; a counted loop came out unrolled, 100 B more) */
        h = chk(h, (uint8_t)*p);
    h = chk(chk(chk(chk(h, s->n), s->rate), s->root), s->bars);
    return (uint8_t)(h >> 24);
}
const uint8_t *smp_card_cuts(const smp_t *s)
{
#if FM1B_SD
    return ((const cs_ent_t *)(const void *)s->adp2)->src.cut;
#else
    (void)s;
    return 0;
#endif
}
int smp_from(const smp_t *s, const uint8_t *trk)
{
    if (trk && trk[1] == smp_check(s) && cuts_valid(smp_pts(s, trk, CUTS_TRK), s->n))
        return CUTS_TRK;
    return s->ncut ? CUTS_SMP : CUTS_EVEN;
}

static void cut_put(cuts_t *c, int k, uint32_t f)
{
    c->v[2 * k] = (uint8_t)f;
    c->v[2 * k + 1] = (uint8_t)(f >> 8);
}
int cuts_edit(cuts_t *c, int what, int k, int d, uint32_t n)
{
    int cnt = c->v[0], i;
    int32_t f, to, gap, first = what == CE_START ? 0 : (int32_t)cut_f(c->v, 0);
    if (what == CE_START) {
        if (d < 2 || d > (int)SMP_NCUT)
            return CE_SAME;
        for (i = 0; i < d; i++)
            cut_put(c, i, (uint32_t)i * 65536u / (uint32_t)d);
        cnt = d;
    } else {
        if (k < 0 || k >= cnt)
            return CE_SAME;
        f = (int32_t)cut_f(c->v, k);
        to = k + 1 < cnt ? (int32_t)cut_f(c->v, k + 1) : 65536;
        if (what == CE_ADD) {
            if (cnt + (first != 0) >= (int)SMP_NCUT)   /* (the last one's place is taken) */
                return CE_MAX;
            for (i = cnt++; i > k + 1; i--)
                cut_put(c, i, cut_f(c->v, i - 1));
            cut_put(c, k + 1, (uint32_t)(f + to + 1) >> 1);
        } else if (!k && (what == CE_REMOVE || cnt >= (int)SMP_NCUT)) {
            return CE_FIRST;
        } else if (what == CE_REMOVE) {
            if (cnt <= 2)
                return CE_MIN;
            for (cnt--; k < cnt; k++)
                cut_put(c, k, cut_f(c->v, k + 1));
        } else {                                 /* (as cutRange: a whole sample more than the least, the floors
                                                  * cannot close it; where it is now always allowed) */
            gap = (int32_t)(((SMP_CUT_MIN + 1u) * 65536u + n - 1u) / n);
            to -= gap;
            i = k ? (int32_t)cut_f(c->v, k - 1) + gap : 0;
            to = to < f ? f : to;                /* the most it can be, and the least */
            i = i > f ? f : i;
            d = d > 65536 ? 65536 : d < -65536 ? -65536 : d;   /* (any int: no overflow) */
            to = f + d > to ? to : f + d < i ? i : f + d;
            if (to == f)
                return CE_SAME;
            if (k)
                cut_put(c, k, (uint32_t)to);
            else
                first = to;
        }
    }
    c->v[0] = (uint8_t)cnt;
    for (i = 2 * cnt; i < (int)sizeof c->v; i++)
        c->v[i] = 0xFFu;
    if (first)
        cut_put(c, (int)SMP_NCUT - 1, (uint32_t)first);
    return cuts_valid(smp_pts(0, c->v, CUTS_TRK), n) ? CE_OK : CE_SHORT;
}

/* a sample's slice points, its other fields set: cnt if they are good, else 0 (it plays without them) */
static uint32_t cuts_ok(const smp_t *s, uint32_t cnt, uint32_t ck)
{
    const uint32_t tb = (2u * cnt + 3u) & ~3u;
    uint32_t room;
    smp_pts_t pt;
    if (cnt < 2u || cnt > SMP_NCUT || ck < SMP_BANK_HDR + tb)
        return 0;
    pt.p = vptr(ck - tb, &room);
    pt.n = cnt;
    if (!pt.p || room <= tb || pt.p[0] || pt.p[1])   /* (in the checkpoints' window; the first is 0) */
        return 0;
    return cuts_valid(pt, s->n) ? cnt : 0u;
}

/* the header (tools/sampleio.py user_bank): magic, version 2, count, data length, CRC, the bank's size it was
 * made for, then up to 44 entries of 40 bytes from byte 64: name (12), ADPCM, checkpoints (virtual offsets in
 * the bank), samples, loop start, loop end, root, flags (SMP_E_FACTORY), bars, slices (sample.h smp_cuts: its own
 * points, left out if they are not good), rate (Hz, 16 bits), two spare. Each entry checked against the data (its
 * checkpoints in one window, its ADPCM in one or running on into the next), the data against its CRC */
int smp_user_scan(void)
{
    const uint8_t *h;
    uint32_t cnt, len, i, room, crc, end, blk;
    vis_n = 0;
    wt_n = 0;
    user_n = 0;
    if (!fact_ready)
        fact_init();
    h = vptr(0, &room);
    if (!h || room < SMP_BANK_HDR || rd32(h) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(h[4]) || h[5] != 0 ||
        (rd32(h + 16) != SMP_BANK_SIZE && rd32(h + 16) != SMP_BANK_SIZE_OLD))   /* (an older bank: its data checked
                                                                                  * against the two windows below) */
        return 0;
    blk = h[4] == 2u ? SMP_BLK_V2 : SMP_BLK;
    user_blk = blk;                           /* (no user sample plays meanwhile: user_n is 0) */
    cnt = h[6];
    len = rd32(h + 8);
    if (!cnt || cnt > SMP_NENT_RAM || len > SMP_BANK_SIZE - SMP_BANK_HDR)
        return 0;
    if (smp_bank_crc(len, &crc) || crc != rd32(h + 12))
        return 0;
    end = SMP_BANK_HDR + len;
    for (i = 0; i < cnt; i++) {
        const uint8_t *e = h + SMP_ENT0 + i * SMP_ENT;
        smp_t *s = &user[i];
        uint32_t adp = rd32(e + 12), ck = rd32(e + 16), n = rd32(e + 20), ls = rd32(e + 24), le = rd32(e + 28), k;
        uint32_t nb = (n + 1u) / 2u, nck = ((n + blk - 1u) / blk) * 4u;
        uint32_t rate = (uint32_t)e[36] | (uint32_t)e[37] << 8;
        if (e[33] & SMP_E_WT) {                  /* a wavetable: raw frames in one window */
            if (n % SMP_WT_N || n < 2u * SMP_WT_N || n > SMP_WT_FMAX * SMP_WT_N || adp < SMP_BANK_HDR || adp > end ||
                n > end - adp || !(s->adp = vptr(adp, &room)) || room < n)
                return 0;
            s->ck = 0, s->adp2 = 0, s->split = s->n = n, s->ls = s->le = 0, s->rate = 0, s->root = 60, s->bars = 0;
            s->ncut = 0;
            for (k = 0; k < SMP_NAME - 1 && e[k] >= 32u && e[k] < 127u; k++)
                s->name[k] = (char)e[k];
            s->name[k] = 0;
            continue;
        }
        if (!n || n > 2u * len || adp < SMP_BANK_HDR || adp > end || nb > end - adp || (ck & 3u) ||
            ck < SMP_BANK_HDR || ck > end || nck > end - ck || le > n || ls > le || e[32] > 127u ||
            rate < SMP_RATE_MIN || rate > SMP_RATE_MAX)
            return 0;
        s->ck = (const uint32_t *)(const void *)vptr(ck, &room);
        if (!s->ck || room < nck)                    /* its checkpoints in one window */
            return 0;
        s->adp = vptr(adp, &room);
        if (!s->adp)
            return 0;
        s->split = n;
        s->adp2 = 0;
        if (room < nb) {                             /* on into the next window, once */
            uint32_t r2;
            s->adp2 = vptr(adp + room, &r2);
            if (!s->adp2 || r2 < nb - room)
                return 0;
            s->split = room * 2u;
        }
        s->n = n;
        s->ls = ls;
        s->le = le;
        s->rate = (uint16_t)rate;
        s->root = e[32];
        s->bars = e[34] <= SMP_BARS_MAX ? e[34] : 0u;
        s->ncut = blk == SMP_BLK ? cuts_ok(s, e[35], ck) : 0u;
        for (k = 0; k < SMP_NAME - 1 && e[k] >= 32u && e[k] < 127u; k++)
            s->name[k] = (char)e[k];
        s->name[k] = 0;
        if (!k) {
            s->name[0] = '?';
            s->name[1] = 0;
        }
    }
    {
        uint32_t nv = 0, nw = 0;
        for (i = 0; i < cnt; i++)             /* the user slots: the entries that are not the factory set's (nor
                                               * wavetables: jacquard's, wtv) */
            if (h[SMP_ENT0 + i * SMP_ENT + 33u] & SMP_E_WT) {
                if (nw < SMP_NWT)
                    wtv[nw++] = (uint8_t)i;
            } else if (!(h[SMP_ENT0 + i * SMP_ENT + 33u] & SMP_E_FACTORY)) {
                if (nv >= SMP_NUSER)
                    return 0;
                vis[nv++] = (uint8_t)i;
            }
        for (i = 0; i < SMP_NFACT; i++) {     /* the moved factory samples: the factory set's entry of each one's
                                               * name, else (the breaks) the first entry of it */
            int8_t m = -1;
            if (!fact[i].n)
                for (int pass = 0; pass < 2 && m < 0; pass++)
                    for (uint32_t u = 0; u < cnt && m < 0; u++) {
                        int k = 0;
                        if ((!pass && !(h[SMP_ENT0 + u * SMP_ENT + 33u] & SMP_E_FACTORY)) ||
                            (h[SMP_ENT0 + u * SMP_ENT + 33u] & SMP_E_WT))
                            continue;
                        while (k < SMP_NAME && user[u].name[k] == fact[i].name[k] && fact[i].name[k])
                            k++;
                        if (k < SMP_NAME && user[u].name[k] == fact[i].name[k])
                            m = (int8_t)u;
                    }
            moved[i] = m;
        }
        __asm__ volatile("" ::: "memory");
        smp_gen++;                            /* (the samples written, none seen yet: vis_n, user_n below) */
        vis_n = (uint8_t)nv;
        wt_n = (uint8_t)nw;
    }
    user_bytes = len;
    user_n = (uint8_t)cnt;
    return (int)cnt;
}
