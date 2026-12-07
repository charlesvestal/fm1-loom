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
        if (fi.fname[0] == '.' || a + k + 8u > CLIB_PATH)          /* (hidden, macOS's ._ files; too long for a
                                                                    * table's whole path) */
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


/* n bytes at off of a file read (wr 0) or written (wr 1; a file shorter than off is filled with zeros up to it, a
 * file not there made): 0, or 1 (a read: p zeros) */
static int file_at(const char *path, uint32_t off, void *p, uint32_t n, int wr)
{
    FIL f;
    UINT k = 0;
    int bad = f_open(&f, path, wr ? FA_WRITE | FA_OPEN_ALWAYS : FA_READ) != FR_OK;
    if (!bad) {
        if (wr && f_size(&f) < off) {             /* (zeros to off: io_buf's first 512 bytes, never p) */
            memset(io_buf, 0, 512);
            bad = f_lseek(&f, f_size(&f)) != FR_OK;
            for (uint32_t z = (uint32_t)f_size(&f); !bad && z < off; z += k)
                bad = f_write(&f, io_buf, off - z < 512u ? off - z : 512u, &k) != FR_OK || !k;
        }
        bad = bad || f_lseek(&f, off) != FR_OK ||
              (wr ? f_write(&f, p, n, &k) : f_read(&f, p, n, &k)) != FR_OK || k != n;
        bad |= f_close(&f) != FR_OK;
    }
    if (bad && !wr)
        memset(p, 0, n);
    return bad;
}
/* a table copied (whole: io_buf's) */
static void clib_copy(const char *src, const char *dst)
{
    FIL a, b;
    UINT n = 0, w;
    if (f_open(&a, src, FA_READ) != FR_OK)
        return;
    if (f_open(&b, dst, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
        do
            if (f_read(&a, io_buf, 3584u, &n) != FR_OK || f_write(&b, io_buf, n, &w) != FR_OK)
                n = 0;
        while (n == 3584u);
        f_close(&b);
    }
    f_close(&a);
}
static int key_at(uint32_t i, clib_key_t *k)
{
    return file_at(CLIB_ORDER, i / CLIB_KB * 512u + 8u + i % CLIB_KB * sizeof *k, k, sizeof *k, 0);
}

/* the file at sorted position i into r: 0, or 1 */
int clib_get(uint32_t i, clib_rec_t *r)
{
    clib_key_t k;
    return i >= clib_n || key_at(i, &k) || file_at(CLIB_LIST, sizeof(clib_hdr_t) + k.i * CLIB_REC, r, CLIB_REC, 0);
}

/* ---- the project's samples (docs/card/LIBRARY.md) ----
 * A project's card samples are its user slots (dsp/sample.h: the values smp_factory() + j), the flash's starts its
 * own. Which file each slot holds is a table on the card, a record (clib_rec_t, the file's whole path) a slot:
 * /LOOM8/CUR the project open, /LOOM8/PROJ1 .. 3 each project as saved (project_save: CUR copied). A project loaded:
 * its table becomes CUR, the slots nothing in it uses emptied (their starts, slice starts and copies freed), the others
 * made to hold their files (a file gone: one of the same size and date in the list, renamed, else silent).
 * Presets and kits keep their card samples' paths in /LOOM8/PRESETS (CLIB_G records a preset, a kit, by the order of
 * their sample knobs), found again in whatever project loads them. */
#define CLIB_CUR "/LOOM8/CUR"
#define CLIB_KEEP "/LOOM8/PRESETS"
#define CLIB_G (1 + NDRUM)                       /* a sound's sample knobs at most: a synth's one, a kit's keys */
#define CLIB_E_FULL -12                          /* every slot in use */
#define CLIB_R ((clib_rec_t *)(void *)(io_buf + 1024))   /* (two records, staged in io_buf: free between frames) */
static char clib_proj[] = "/LOOM8/PROJ1";

static int tab(const char *t, int j, clib_rec_t *r, int wr) { return file_at(t, (uint32_t)j * CLIB_REC, r, CLIB_REC, wr); }
static const char *proj_tab(int slot)
{
    clib_proj[sizeof clib_proj - 2] = (char)('1' + slot);
    return clib_proj;
}
static void in_dir(char *p)                      /* a path in the list made whole: /LOOM/ before it */
{
    for (int i = (int)CLIB_PATH - 7; i >= 0; i--)
        p[i + 6] = p[i];
    memcpy(p, CLIB_DIR "/", 6);
}
static int same(const char *a, const char *b) { return !memcmp(a, b, len_of(a) + 1u); }
static uint32_t used_bit(int v) { return (unsigned)(v - smp_factory()) < SMP_NUSER ? 1u << (v - smp_factory()) : 0u; }
/* the slots the project uses: its tracks' sample knobs and their locks */
static uint32_t clib_used(void)
{
    uint32_t m = 0;
    for (int t = 0; t < NTRK; t++)
        for (int p = 0; p < NTP; p++)
            if (tp_info_par(p, proj.trk[t].par)->kind == PK_SAMPLE)
                m |= used_bit(proj.trk[t].par[p]);
    for (int l = 0; l < NLANE; l++) {
        const lane_t *ln = &pats.lane[l];
        if (ln->used && ln->trk < NTRK && ln->param < NTP && tp_info_par(ln->param, proj.trk[ln->trk].par)->kind == PK_SAMPLE)
            for (int i = 0; i < PAGE_STEPS; i++)
                m |= used_bit(ln->val[i]);
    }
    return m;
}
/* slot j's entry is the file at path (or its packed copy) */
static int slot_holds(int j, const char *path)
{
    char pk[64];
    const cs_ent_t *e = cse_slot[j];
    return e && path[0] && (same(path, e->path) || (pack_path(path, L8S_DD4, pk) == 0 && same(pk, e->path)));
}
/* the file r names (a whole path) in a slot of the project: its value (smp_factory() + slot), or CS_E_* / CSE_E_* /
 * CLIB_E_FULL. A slot holding it already, else an empty one, else one nothing uses (every one nothing uses emptied
 * when the flash has no room) */
static int clib_take_rec(clib_rec_t *r)
{
    clib_rec_t *t = r + 1;
    const uint32_t used = clib_used();
    int j, rc, k = -1;
    for (j = 0; j < SMP_NUSER; j++) {
        tab(CLIB_CUR, j, t, 0);
        if (same(r->path, t->path) && cse_slot[j])
            return smp_factory() + j;
        if (!(used >> j & 1u) && (k < 0 || (cse_slot[k] && !cse_slot[j])))
            k = j;
    }
    if (k < 0)
        return CLIB_E_FULL;
    rc = cse_load(k, r->path, 0);
    if (rc == CSE_E_FULL) {
        for (j = 0; j < SMP_NUSER; j++)
            if (!(used >> j & 1u) && j != k)
                cse_clear(j);
        rc = cse_load(k, r->path, 0);
    }
    if (rc)
        return rc;
    tab(CLIB_CUR, k, r, 1);
    return smp_factory() + k;
}
/* the list's file i in a slot of the project (clib_take_rec) */
int clib_take(uint32_t i)
{
    clib_rec_t *r = CLIB_R;
    if (clib_get(i, r) || len_of(r->path) + 7u > CLIB_PATH)
        return CS_E_IO;
    in_dir(r->path);
    return clib_take_rec(r);
}
/* the sample knob's place for value v: the factory samples, then the list's files (a slot's file not in the list:
 * the list's first) */
uint32_t clib_pos(int v)
{
    clib_rec_t *r = CLIB_R;
    clib_key_t k, m;
    uint32_t lo = 0, hi = clib_n;
    if (!used_bit(v) || !clib_n)
        return v < smp_factory() ? (uint32_t)v : smp_factory();
    tab(CLIB_CUR, v - smp_factory(), r, 0);
    if (memcmp(r->path, CLIB_DIR "/", 6))
        return smp_factory();
    clib_key(&k, r->path + 6, 0);
    while (lo < hi) {                            /* (the first key not before it) */
        const uint32_t mid = (lo + hi) / 2u;
        if (key_at(mid, &m))
            return smp_factory();
        if (key_lt(&m, &k))
            lo = mid + 1u;
        else
            hi = mid;
    }
    for (hi = lo; hi < clib_n && !key_at(hi, &m) && !memcmp(m.k, k.k, CLIB_KEY); hi++)   /* (the same key: by path) */
        if (!clib_get(hi, r + 1) && same(r[1].path, r->path + 6))
            return smp_factory() + hi;
    return smp_factory() + (lo < clib_n ? lo : clib_n - 1u);
}

uint32_t clib_count(void) { return clib_n; }
int clib_name(uint32_t i, char *o)
{
    if (clib_get(i, CLIB_R))
        return 1;
    name_of(CLIB_R->path, o);
    return 0;
}

/* a file missing (r: its path, size and date): one of the same size and date in the list (renamed or moved), its
 * path into r. 0 found */
static int moved_to(clib_rec_t *r)
{
    clib_rec_t *t = r + 1;
    for (uint32_t i = 0; i < clib_n; i++)
        if (!file_at(CLIB_LIST, sizeof(clib_hdr_t) + i * CLIB_REC, t, CLIB_REC, 0) && t->size == r->size &&
            t->date == r->date && len_of(t->path) + 7u <= CLIB_PATH) {
            memcpy(r->path, t->path, CLIB_PATH);
            in_dir(r->path);
            return 0;
        }
    return 1;
}
/* a file gone for good (r: its path, size, date): its packed copy and that one's copies at lower rates deleted */
static void unpack(const clib_rec_t *r)
{
    char pk[64], m[64];
    pack_name(r->path, r->size, r->date, L8S_DD4, pk);
    for (int c = L8S_HALF; c <= L8S_QUARTER; c++)
        if (pack_path(pk, c, m) == 0)
            f_unlink(m);
    f_unlink(pk);
}
/* the project in proj (slot: its table, from 0; -1 none: CUR as it is) made the slots': each slot nothing in it uses
 * emptied, each one it uses holding its file */
void clib_project(int slot)
{
    clib_rec_t *r = CLIB_R;
    FILINFO fi;
    if (plat_sd_state() != 1)
        return;
    if (slot >= 0 && f_stat(proj_tab(slot), &fi) == FR_OK)
        clib_copy(proj_tab(slot), CLIB_CUR);
    const uint32_t used = clib_used();
    for (int j = 0; j < SMP_NUSER; j++)          /* (those it doesn't use first: their room) */
        if (!(used >> j & 1u)) {
            cse_clear(j);
            tab(CLIB_CUR, j, r, 0);
            if (r->path[0]) {
                memset(r, 0, CLIB_REC);
                tab(CLIB_CUR, j, r, 1);
            }
        }
    for (int j = 0; j < SMP_NUSER; j++) {
        if (!(used >> j & 1u) || tab(CLIB_CUR, j, r, 0) || !r->path[0] || slot_holds(j, r->path))
            continue;
        if (f_stat(r->path, &fi) != FR_OK) {
            if (moved_to(r)) {
                unpack(r);                       /* (gone: the slot silent, cse_check's) */
                continue;
            }
            tab(CLIB_CUR, j, r, 1);              /* (renamed: its new path kept, in the project's own table too) */
            if (slot >= 0)
                tab(proj_tab(slot), j, r, 1);
        }
        if (cse_load(j, r->path, 0))
            cse_clear(j);                        /* (not another file's sound) */
    }
}
/* a project saved in slot (from 0): its table kept */
void clib_saved(int slot)
{
    if (plat_sd_state() == 1)
        clib_copy(CLIB_CUR, proj_tab(slot));
}

/* the card read at boot: the tables made from the slots if there are none (the slots then shared by every project:
 * each one's table a copy), then the project open's */
void clib_boot(void)
{
    clib_rec_t *r = CLIB_R;
    FILINFO fi;
    char pk[64];
    if (f_stat(CLIB_CUR, &fi) != FR_OK) {
        for (int j = 0; j < SMP_NUSER; j++) {
            const cs_ent_t *e = cse_slot[j];
            memset(r, 0, CLIB_REC);
            if (e) {                             /* (its packed copy's: the file it was made from, from the list) */
                memcpy(r->path, e->path, len_of(e->path) + 1u);
                r->size = e->fsize;
                r->date = e->fdate;
                for (uint32_t i = 0; !memcmp(e->path, "/LOOM8/PACK/", 12) && i < clib_n; i++)
                    if (!file_at(CLIB_LIST, sizeof(clib_hdr_t) + i * CLIB_REC, r + 1, CLIB_REC, 0) &&
                        len_of(r[1].path) + 7u <= CLIB_PATH) {
                        in_dir(r[1].path);
                        if (pack_name(r[1].path, r[1].size, r[1].date, L8S_DD4, pk), same(pk, e->path)) {
                            memcpy(r, r + 1, CLIB_REC);
                            break;
                        }
                    }
            }
            tab(CLIB_CUR, j, r, 1);
        }
        for (int s = 0; s < NPROJ; s++)
            if (f_stat(proj_tab(s), &fi) != FR_OK)
                clib_copy(CLIB_CUR, proj_tab(s));
    }
    if (proj_slot < NPROJ)
        clib_project(proj_slot);
}

/* a track's card samples kept for a preset or kit (g: its group: a user preset k, NUSER_PRESETS + a kit) */
void clib_keep(int g, int trk)
{
    clib_rec_t *r = CLIB_R;
    int q = 0;
    if (plat_sd_state() != 1)
        return;
    for (int p = 0; p < NTP && q < CLIB_G; p++)
        if (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE) {
            const int v = proj.trk[trk].par[p];
            memset(r, 0, CLIB_REC);
            if (used_bit(v))
                tab(CLIB_CUR, v - smp_factory(), r, 0);
            file_at(CLIB_KEEP, (uint32_t)(g * CLIB_G + q++) * CLIB_REC, r, CLIB_REC, 1);
        }
}
/* ... and found again: a preset or kit just loaded on trk, its card samples in this project's slots (one kept
 * without its path: as it is) */
void clib_bring(int g, int trk)
{
    clib_rec_t *r = CLIB_R;
    int q = 0;
    if (plat_sd_state() != 1)
        return;
    for (int p = 0; p < NTP && q < CLIB_G; p++)
        if (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE) {
            if (file_at(CLIB_KEEP, (uint32_t)(g * CLIB_G + q++) * CLIB_REC, r, CLIB_REC, 0) || !r->path[0])
                continue;
            const int v = clib_take_rec(r);
            proj.trk[trk].par[p] = (uint8_t)(v >= 0 ? v : 0);
        }
}
