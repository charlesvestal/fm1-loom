/* SPDX-License-Identifier: MPL-2.0 */
/* The card's sample folder as a list (docs/card/LIBRARY.md): every WAV under /LOOM, sorted by path, in two files on
 * the card, so the folder can hold any number of files and RAM keeps none of them.
 *
 * /LOOM8/LIST: a 16-byte header (clib_hdr_t: written last, so a list cut short is made again), then a record of
 * CLIB_REC bytes a file, in the folder's own order (clib_rec_t: its path under /LOOM, a hash of the path, its size
 * and date).
 * /LOOM8/ORDER: the files sorted, in 512-byte blocks of CLIB_KB keys (a key: the path's first CLIB_KEY bytes, case
 * folded, and the record's number). Position N is block N / CLIB_KB, key N % CLIB_KB.
 *
 * Made at the card's mount (clib_scan) when the folder changed: a hash over every file's path, size and date tells.
 * Sorted with the 3.8 KB staging buffer (io_buf): runs of CLIB_RUN keys sorted there, then merged pairwise on the
 * card with three block buffers, the run doubling, until one is left. Part of the app's unity build (app.c), the
 * card build's; the main loop's. */

#define CLIB_DIR "/LOOM"
#define CLIB_LIST "/LOOM8/LIST"
#define CLIB_ORDER "/LOOM8/ORDER"
#define CLIB_MAGIC 0x4C424C4Cu                  /* "LLBL" */
#define CLIB_REC 256u
#define CLIB_PATH (CLIB_REC - 16u)              /* a path under /LOOM, with its 0 */
#define CLIB_KEY 32u
#define CLIB_KB 14u                             /* keys a block (36 bytes each: 504 of its 512) */
#define CLIB_RUN_B 7u                           /* blocks a first run */
#define CLIB_RUN (CLIB_RUN_B * CLIB_KB)         /* keys a first run: 98, 3.5 KB of io_buf */
#define CLIB_DEPTH 4                            /* folders inside /LOOM, at most */

typedef struct {
    char path[CLIB_PATH];
    uint32_t hash, size, date, rsv;
} clib_rec_t;
typedef struct { uint8_t k[CLIB_KEY]; uint32_t i; } clib_key_t;
typedef struct { uint32_t n, rsv; clib_key_t k[CLIB_KB]; } clib_blk_t;
typedef struct { uint32_t magic, n, sig, nb; } clib_hdr_t;
typedef char clib_blk_ok[sizeof(clib_blk_t) == 512u ? 1 : -1];
typedef char clib_rec_ok[sizeof(clib_rec_t) == CLIB_REC && CLIB_RUN * 36u + CLIB_REC <= 3840u ? 1 : -1];

static uint32_t clib_n;                         /* files in the list (0: none, or no card) */
#ifdef PLAT_HOST
static uint32_t clib_made;                      /* (the simulator's: lists made) */
#endif

static uint32_t fnv(uint32_t h, const void *p, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

static int is_wav(const char *n, uint32_t k)
{
    if (k < 5)
        return 0;
    n += k - 4;
    return n[0] == '.' && (n[1] | 32) == 'w' && (n[2] | 32) == 'a' && (n[3] | 32) == 'v';
}

static void clib_key(clib_key_t *k, const char *path, uint32_t i)
{
    uint32_t j = 0;
    for (; j < CLIB_KEY && path[j]; j++) {   /* (case folded; "/" low: a folder's files before a longer name) */
        const uint8_t c = (uint8_t)path[j];
        k->k[j] = c >= 'A' && c <= 'Z' ? (uint8_t)(c | 32) : c == '/' ? 1u : c;
    }
    for (; j < CLIB_KEY; j++)
        k->k[j] = 0;
    k->i = i;
}
static int key_lt(const clib_key_t *a, const clib_key_t *b)   /* (the sort and the merge keep equal keys in order) */
{
    return memcmp(a->k, b->k, CLIB_KEY) < 0;
}

static int put_n(FIL *f, const void *p, uint32_t n)
{
    UINT bw;
    return f_write(f, p, n, &bw) != FR_OK || bw != n;
}

/* the run's nk keys (io_buf) sorted and written to o as blocks; the blocks written */
static int run_out(FIL *o, clib_key_t *ks, uint32_t nk, uint32_t *nb)
{
    for (uint32_t i = 1; i < nk; i++) {          /* (insertion: 98 keys at most) */
        clib_key_t t = ks[i];
        uint32_t j = i;
        for (; j && key_lt(&t, &ks[j - 1]); j--)
            ks[j] = ks[j - 1];
        ks[j] = t;
    }
    for (uint32_t j = 0; j < nk; j += CLIB_KB) {
        const uint32_t h[2] = {nk - j < CLIB_KB ? nk - j : CLIB_KB, 0};
        if (put_n(o, h, 8) || put_n(o, &ks[j], CLIB_KB * sizeof(clib_key_t)))
            return 1;
        ++*nb;
    }
    return 0;
}

/* /LOOM walked: each WAV's path, size and date into *sig; with l, its record appended to l and its key into the
 * runs written to o (nb: their blocks). The files */
static uint32_t walk(FIL *l, FIL *o, uint32_t *sig, uint32_t *nb)
{
    DIR d[CLIB_DEPTH];
    uint32_t at[CLIB_DEPTH], n = 0, nk = 0;
    int depth = 0;
    FILINFO fi;
    clib_key_t *ks = (clib_key_t *)(void *)io_buf;
    clib_rec_t *r = (clib_rec_t *)(void *)(io_buf + CLIB_RUN * sizeof(clib_key_t));   /* (past the run) */
    char full[sizeof CLIB_DIR + CLIB_PATH] = CLIB_DIR "/";
    at[0] = 0;
    *sig = 2166136261u;
    if (f_opendir(&d[0], CLIB_DIR) != FR_OK)
        return 0;
    for (;;) {
        if (f_readdir(&d[depth], &fi) != FR_OK || !fi.fname[0]) {   /* (this folder done: back out) */
            f_closedir(&d[depth]);
            if (!depth--)
                break;
            continue;
        }
        const uint32_t a = at[depth], k = len_of(fi.fname);
        if (fi.fname[0] == '.' || a + k + 2u > CLIB_PATH)          /* (hidden, macOS's ._ files; too long) */
            continue;
        memcpy(r->path + a, fi.fname, k + 1u);
        if (fi.fattrib & AM_DIR) {
            if (depth + 1 < CLIB_DEPTH) {
                memcpy(full + sizeof CLIB_DIR, r->path, a + k + 1u);
                r->path[a + k] = '/';
                if (f_opendir(&d[depth + 1], full) == FR_OK)
                    at[++depth] = a + k + 1u;
            }
            continue;
        }
        if (!is_wav(fi.fname, k))
            continue;
        r->size = (uint32_t)fi.fsize;
        r->date = (uint32_t)fi.fdate << 16 | fi.ftime;
        r->hash = fnv(2166136261u, r->path, a + k);
        *sig = fnv(fnv(*sig, r->path, a + k + 1u), &r->size, 8u);
        if (l) {
            memset(r->path + a + k, 0, CLIB_PATH - a - k);
            if (put_n(l, r, CLIB_REC))
                return 0;
            clib_key(&ks[nk], r->path, n);
            if (++nk == CLIB_RUN) {
                if (run_out(o, ks, nk, nb))
                    return 0;
                nk = 0;
            }
        }
        n++;
    }
    if (l && nk && run_out(o, ks, nk, nb))
        return 0;
    return n;
}

typedef struct { FIL f; clib_blk_t *b; uint32_t blk, end, pos; } clib_in_t;
static int in_next(clib_in_t *s)                 /* the stream at its next key (0: it has one) */
{
    UINT br;
    if (s->blk < s->end && s->pos < s->b->n)
        return 0;
    if (s->pos >= s->b->n && ++s->blk >= s->end)
        return 1;
    s->pos = 0;
    return f_lseek(&s->f, s->blk * 512u) != FR_OK || f_read(&s->f, s->b, 512, &br) != FR_OK || br != 512 ||
           !s->b->n;
}
static int in_open(clib_in_t *s, const char *p, clib_blk_t *b, uint32_t from, uint32_t end)
{
    s->b = b;
    s->blk = from - 1u;
    s->end = end;
    s->b->n = 0;
    s->pos = 0;
    return f_open(&s->f, p, FA_READ) != FR_OK || (from < end ? in_next(s) : 0);
}

/* the runs of r blocks in src merged pairwise into dst (nb blocks in all): 0, or 1 */
static int merge_pass(const char *src, const char *dst, uint32_t r, uint32_t nb)
{
    clib_blk_t *bb = (clib_blk_t *)(void *)io_buf, *ob = bb + 2;
    FIL o;
    int bad = f_open(&o, dst, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK;
    for (uint32_t s = 0; !bad && s < nb; s += 2u * r) {
        clib_in_t a, b;
        const uint32_t m = s + r < nb ? s + r : nb, e = s + 2u * r < nb ? s + 2u * r : nb;
        bad = in_open(&a, src, &bb[0], s, m) | in_open(&b, src, &bb[1], m, e);
        int ea = s >= m, eb = m >= e;
        ob->n = 0;
        ob->rsv = 0;
        while (!bad && !(ea && eb)) {
            clib_in_t *t = eb || (!ea && !key_lt(&b.b->k[b.pos], &a.b->k[a.pos])) ? &a : &b;
            ob->k[ob->n++] = t->b->k[t->pos++];
            if (ob->n == CLIB_KB) {
                bad = put_n(&o, ob, 512);
                ob->n = 0;
            }
            if (in_next(t)) {
                if (t == &a)
                    ea = 1;
                else
                    eb = 1;
            }
        }
        if (!bad && ob->n)
            bad = put_n(&o, ob, 512);
        f_close(&a.f);
        f_close(&b.f);
    }
    return f_close(&o) != FR_OK || bad;
}

/* the list made again if the folder changed (the card mounted): its files, or -1 (no folder, or the card failed) */
int clib_scan(void)
{
    FIL l, o;
    clib_hdr_t h = {0, 0, 0, 0};
    uint32_t sig, nb = 0, n;
    UINT br;
    clib_n = 0;
    n = walk(0, 0, &sig, &nb);
    if (f_open(&l, CLIB_LIST, FA_READ) == FR_OK) {
        if (f_read(&l, &h, sizeof h, &br) != FR_OK || br != sizeof h)
            h.magic = 0;
        f_close(&l);
    }
    if (h.magic == CLIB_MAGIC && h.sig == sig && h.n == n)
        return (int)(clib_n = n);                 /* (as it was) */
    f_mkdir("/LOOM8");
    if (f_open(&l, CLIB_LIST, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    int bad = f_open(&o, CLIB_ORDER, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK || put_n(&l, &h, sizeof h);
    if (!bad) {                                   /* (the header 0 until the end: a list cut short is made again) */
        n = walk(&l, &o, &sig, &nb);
        bad = f_close(&o) != FR_OK;
    }
    for (uint32_t r = CLIB_RUN_B; !bad && r < nb; r *= 2u) {   /* (each pass ORDER into ORDER_T, then back) */
        bad = merge_pass(CLIB_ORDER, CLIB_ORDER "_T", r, nb);
        f_unlink(CLIB_ORDER);
        bad = bad || f_rename(CLIB_ORDER "_T", CLIB_ORDER) != FR_OK;
    }
    if (!bad) {
        const clib_hdr_t w = {CLIB_MAGIC, n, sig, nb};
        bad = f_lseek(&l, 0) != FR_OK || put_n(&l, &w, sizeof w);
    }
    bad |= f_close(&l) != FR_OK;
    if (bad)
        return -1;
#ifdef PLAT_HOST
    clib_made++;
#endif
    return (int)(clib_n = n);
}

uint32_t clib_count(void) { return clib_n; }

/* the file at sorted position i into r: 0, or 1 */
int clib_get(uint32_t i, clib_rec_t *r)
{
    FIL f;
    clib_key_t k;
    UINT br;
    if (i >= clib_n || f_open(&f, CLIB_ORDER, FA_READ) != FR_OK)
        return 1;
    int bad = f_lseek(&f, i / CLIB_KB * 512u + 8u + i % CLIB_KB * sizeof k) != FR_OK ||
              f_read(&f, &k, sizeof k, &br) != FR_OK || br != sizeof k;
    f_close(&f);
    if (bad || f_open(&f, CLIB_LIST, FA_READ) != FR_OK)
        return 1;
    bad = f_lseek(&f, sizeof(clib_hdr_t) + k.i * CLIB_REC) != FR_OK || f_read(&f, r, CLIB_REC, &br) != FR_OK || br != CLIB_REC;
    f_close(&f);
    return bad;
}
