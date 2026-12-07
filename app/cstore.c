/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* LOOM-8's card build: the user slots are samples on the SD card, and the user bank's flash (its two windows, 50
 * sectors) holds each one's start, which the audio reads at any time, so a note starts at once while the card
 * delivers the rest (dsp/cstream.h, card.c; docs/card/STREAMING.md).
 *
 * An entry (cstream.h cs_ent_t) a slot, in whole sectors of one window: its header (the file's path, its identity, its
 * cs_src_t: where its frames lie on the card) in the first 512 bytes, then its start, CSE_HEAD_MS or more (to its
 * sectors' end), as the packed file's DD4 sectors or as int16 frames; a sample of CSE_WHOLE_KB or less whole, room
 * allowing. Written in order: the sectors erased, the start, the header, its magic last
 * (the commit); an entry replaced is marked dead (a word programmed to 0, no erase) once its successor is committed.
 * No sector of the second window may carry an update record's mark ("AT" at 0xF06, plat.h): a frame that would put it
 * there is changed by one step (inaudible).
 *
 * At boot the windows are read (cse_scan: the slots, silent), then, with the card started, each slot's file is opened
 * again (cse_check): the same file, the slot plays; changed, its entry is made again; gone, the slot keeps its name
 * and is silent. Main loop only (part of the unity build, after card.c). */

#define CSE_MAGIC 0x4553434Cu                  /* "LCSE" */
#define CSE_SEC 4096u
#define CSE_NSEC0 (SMP_REG0_SIZE / CSE_SEC)    /* the first window's sectors (27), then the second's (23) */
#define CSE_NSEC (SMP_BANK_SIZE / CSE_SEC)
#ifndef CSE_HEAD_MS
#define CSE_HEAD_MS 30u                         /* a start's length at least (docs/card/STREAMING.md) */
#endif
#ifndef CSE_WHOLE_KB
#define CSE_WHOLE_KB 48u                        /* a sample this short kept whole (a kit's hit: 1.9 s mono in DD4, 0.96 s
                                                 * stereo; 0.27 s stereo 16-bit), so the kit, slice and tulle play it all
                                                 * from flash */
#endif
#ifndef CSE_SLICE_MS
#define CSE_SLICE_MS 80u                        /* a slice's start kept (cs_chunks_t) */
#define CSE_SLICE_MIN_MS 40u                    /* ... or this, when the longer ones find no room */
#endif
#define CSC_MAGIC 0x3253434Cu                  /* "LCS2": a slot's slice starts (packed as DD4 since 2026-12-06: those
                                                 * before, "LCSC", are not read, their sectors free) */
#define CSM_MAGIC 0x4D53434Cu                  /* "LCSM": a slot's copies at lower rates (docs/card/MIPS.md) */
#define CSM_NSEC 3u                             /* their starts' sectors (2: 29 ms of the quarter copy at 8 times
                                                 * its file's rate, shorter than a screen frame; 3: 43 ms) */
#define CSE_E_FULL -8                           /* no room in the windows for the start */
#define CSE_E_RATE -9                           /* its rate outside 4000 .. 65535 Hz */
#define CSE_E_FLASH -10                         /* a flash erase or write failed */
#define CSE_E_PATH -11                          /* the path too long */

static uint8_t cse_live[(CSE_NSEC + 7) / 8];   /* the sectors live entries hold */
static const cs_ent_t *cse_slot[SMP_NUSER];
static const cs_chunks_t *csc_slot[SMP_NUSER]; /* each slot's slice starts (for its entry: hseq) */
#define csm_slot(j) ((const cs_mips_t *)smp_card_mips_of(j))   /* each slot's copies at lower rates (for its entry:
                                                                * hseq): the render's table (sample.c) */
/* (staged for the flash, main RAM: one entry header at a time) */
static union { cs_chunks_t c; cs_mips_t m; } cse_stage;
static uint32_t csm_fail;                       /* the slots whose copies could not be made (a bit each; tried again
                                                 * once the slot changes) */
static uint32_t cse_seq;
static uint32_t cse_here;                       /* the slots whose files are on the card, as the entries say (a bit each) */

static uint32_t sec_off(int k) { return k < (int)CSE_NSEC0 ? SMP_REG0 + (uint32_t)k * CSE_SEC : SMP_REG1 + (uint32_t)(k - (int)CSE_NSEC0) * CSE_SEC; }
static int sec_win(int k) { return k >= (int)CSE_NSEC0; }
static int live_get(int k) { return cse_live[k / 8] >> (k % 8) & 1; }
static void live_set(int k, int nsec, int on)
{
    for (int j = k; j < k + nsec; j++)
        cse_live[j / 8] = (uint8_t)(on ? cse_live[j / 8] | 1u << (j % 8) : cse_live[j / 8] & ~(1u << (j % 8)));
}

/* an entry at sector k that is whole and makes sense (its magic aside) */
static int ent_ok(const cs_ent_t *e, int k)
{
    const cs_src_t *s = &e->src;
    if (e->nsec < 1 || k + e->nsec > (int)CSE_NSEC || sec_win(k) != sec_win(k + e->nsec - 1) || e->slot >= SMP_NUSER)
        return 0;
    if (s->ch < 1 || s->ch > 2 || s->fmt < CS_U8 || s->fmt > CS_DD4 || (s->fmt == CS_DD4 && s->fps != CS_DD4_FPS(s->ch)) || s->nrun < 1 || s->nrun > CS_RUNS ||
        s->rate < SMP_RATE_MIN || s->rate > 65535u || !s->frames || e->head_n > s->frames ||
        CS_ENT_HEAD + cs_head_bytes(s, e->head_n) > (uint32_t)e->nsec * CSE_SEC ||
        (s->fmt == CS_DD4 && e->head_n % s->fps && e->head_n != s->frames))
        return 0;
    for (int j = 0; j < CS_PATH; j++)
        if (!e->path[j])
            return j > 0;
    return 0;
}

static void kill(const cs_ent_t *e, int k)   /* (a cs_chunks_t too: the same first words) */
{
    static const uint32_t zero = 0;
    plat_data_write(sec_off(k) + 4u, &zero, 4);
    live_set(k, e->nsec, 0);
}
static int ent_sec(const cs_ent_t *e);
/* slot j's slice starts gone (its sample changed or emptied) */
static void csc_abort(void);
static int8_t csc_job_slot(void);
static void csc_drop(int j)
{
    if (csc_job_slot() == j)
        csc_abort();
    const cs_chunks_t *c = csc_slot[j];
    if (!c)
        return;
    csc_slot[j] = 0;
    {
        uint32_t f0 = plat_lock();
        smp_card_chunks(j, 0);
        plat_unlock(f0);
    }
    kill((const cs_ent_t *)(const void *)c, ent_sec((const cs_ent_t *)(const void *)c));
}
/* a slice starts entry at sector k that is whole and makes sense (its magic aside) */
static int csc_ok(const cs_chunks_t *c, int k)
{
    if (c->nsec < 1 || k + c->nsec > (int)CSE_NSEC || sec_win(k) != sec_win(k + c->nsec - 1) || c->slot >= SMP_NUSER ||
        c->n > CS_NCH)
        return 0;
    for (int i = 0; i < c->n; i++)
        if (!c->c[i].nf || CS_ENT_HEAD + (uint32_t)c->c[i].off * 4u > (uint32_t)c->nsec * CSE_SEC)
            return 0;
    return 1;
}
/* slot j's copies at lower rates gone (its sample changed or emptied) */
static void csm_drop(int j)
{
    const cs_mips_t *m = csm_slot(j);
    csm_fail &= ~(1u << j);
    if (!m)
        return;
    {
        uint32_t f0 = plat_lock();
        smp_card_mips(j, 0);
        plat_unlock(f0);
    }
    kill((const cs_ent_t *)(const void *)m, ent_sec((const cs_ent_t *)(const void *)m));
}
/* a copies entry at sector k that is whole and makes sense (its magic aside) */
static int csm_ok(const cs_mips_t *m, int k)
{
    if (m->nsec < 1 || k + m->nsec > (int)CSE_NSEC || sec_win(k) != sec_win(k + m->nsec - 1) || m->slot >= SMP_NUSER ||
        m->n != 2 || m->rsv != 1)                /* (rsv 0: made before the outline: made again) */
        return 0;
    for (int i = 0; i < 2; i++) {
        const cs_src_t *s = &m->src[i];
        if (s->ch < 1 || s->ch > 2 || s->fmt != CS_S16 || s->nrun < 1 || s->nrun > CS_RUNS || !s->frames ||
            m->head_n[i] > s->frames || m->off[i] < CS_ENT_HEAD ||
            m->off[i] + cs_head_bytes(s, m->head_n[i]) > (uint32_t)m->nsec * CSE_SEC)
            return 0;
    }
    return 1;
}
static int ent_sec(const cs_ent_t *e)
{
    for (int k = 0; k < (int)CSE_NSEC; k++)
        if (plat_data(sec_off(k)) == (const uint8_t *)e)
            return k;
    return -1;
}

/* slot j's sample as the entry says (here: its file is on the card; else silent, its name shown) */
static void put(int j)
{
    const cs_ent_t *e = cse_slot[j];
    smp_t t;
    uint32_t f0;
    if (!e) {
        f0 = plat_lock();
        smp_card_put(j, 0);
        plat_unlock(f0);
        return;
    }
    memset(&t, 0, sizeof t);
    t.adp2 = (const uint8_t *)e;
    t.n = cse_here >> j & 1u || e->head_n >= e->src.frames ? e->src.frames : 0u;   /* (one kept whole plays without the
                                                                                     * card) */
    t.split = t.n;
    if (e->src.le != CS_NO_LOOP) {
        t.ls = e->src.ls;
        t.le = e->src.le;
    }
    t.rate = (uint16_t)e->src.rate;
    t.root = e->root;
    t.adp = csc_slot[j] && csc_slot[j]->hseq == e->seq ? (const uint8_t *)csc_slot[j] : 0;
    memcpy(t.name, e->name, SMP_NAME);
    t.name[SMP_NAME - 1] = 0;
    f0 = plat_lock();
    smp_card_put(j, &t);
    plat_unlock(f0);
}

void cse_scan(void)
{
    csc_abort();
    memset(cse_live, 0, sizeof cse_live);
    memset(cse_slot, 0, sizeof cse_slot);
    cse_here = 0;
    cse_seq = 1;
    for (int k = 0; k < (int)CSE_NSEC; k++) {
        const cs_ent_t *e = (const cs_ent_t *)(const void *)plat_data(sec_off(k));
        if (!e || e->magic != CSE_MAGIC || !ent_ok(e, k))
            continue;
        if (e->seq >= cse_seq)
            cse_seq = e->seq + 1u;
        if (e->dead != 0xFFFFFFFFu)
            continue;                           /* (its sectors free: a later entry may lie in them) */
        const cs_ent_t *o = cse_slot[e->slot];
        if (o) {                                /* two for one slot (a replace cut short): the later stays */
            if (o->seq > e->seq) {
                kill(e, k);
                continue;
            }
            kill(o, ent_sec(o));
        }
        cse_slot[e->slot] = e;
        live_set(k, e->nsec, 1);
        k += e->nsec - 1;
    }
    memset(csc_slot, 0, sizeof csc_slot);
    for (int k = 0; k < (int)CSE_NSEC; k++) {  /* the slice starts: for a live entry, in sectors no entry holds */
        const cs_chunks_t *c = (const cs_chunks_t *)(const void *)plat_data(sec_off(k));
        if (!c || c->magic != CSC_MAGIC || live_get(k) || !csc_ok(c, k))
            continue;
        for (int j = 0; j < c->nsec; j++)
            if (live_get(k + j))
                goto next;
        if (c->seq >= cse_seq)
            cse_seq = c->seq + 1u;
        if (c->dead != 0xFFFFFFFFu)
            continue;
        if (!cse_slot[c->slot] || cse_slot[c->slot]->seq != c->hseq) {
            kill((const cs_ent_t *)(const void *)c, k);   /* (for a sample no longer there) */
            continue;
        }
        if (csc_slot[c->slot]) {
            const cs_chunks_t *o = csc_slot[c->slot];
            if (o->seq > c->seq) {
                kill((const cs_ent_t *)(const void *)c, k);
                continue;
            }
            kill((const cs_ent_t *)(const void *)o, ent_sec((const cs_ent_t *)(const void *)o));
        }
        csc_slot[c->slot] = c;
        live_set(k, c->nsec, 1);
        k += c->nsec - 1;
    next:;
    }
    csm_fail = 0;
    for (int j = 0; j < SMP_NUSER; j++)
        smp_card_mips(j, 0);                    /* (at boot, before the audio: no lock needed) */
    for (int k = 0; k < (int)CSE_NSEC; k++) {  /* the copies' starts: as the slice starts */
        const cs_mips_t *c = (const cs_mips_t *)(const void *)plat_data(sec_off(k));
        if (!c || c->magic != CSM_MAGIC || live_get(k) || !csm_ok(c, k))
            continue;
        for (int j = 0; j < c->nsec; j++)
            if (live_get(k + j))
                goto next_m;
        if (c->seq >= cse_seq)
            cse_seq = c->seq + 1u;
        if (c->dead != 0xFFFFFFFFu)
            continue;
        if (!cse_slot[c->slot] || cse_slot[c->slot]->seq != c->hseq) {
            kill((const cs_ent_t *)(const void *)c, k);
            continue;
        }
        if (csm_slot(c->slot)) {
            const cs_mips_t *o = csm_slot(c->slot);
            if (o->seq > c->seq) {
                kill((const cs_ent_t *)(const void *)c, k);
                continue;
            }
            kill((const cs_ent_t *)(const void *)o, ent_sec((const cs_ent_t *)(const void *)o));
        }
        {
            uint32_t f0 = plat_lock();
            smp_card_mips(c->slot, c);
            plat_unlock(f0);
        }
        live_set(k, c->nsec, 1);
        k += c->nsec - 1;
    next_m:;
    }
    for (int j = 0; j < SMP_NUSER; j++)
        put(j);
}

/* the streams playing from sectors k .. k + n - 1 stopped (they are to be erased) */
/* buf (nb bytes) written to the flash at at, no update record's mark in it (plat.h: "AT" at a sector's 0xF06 would read
 * as one): 0 or CSE_E_FLASH */
static __attribute__((noinline)) int put_flash(uint32_t at, uint8_t *buf, uint32_t nb)
{
    for (uint32_t b = 0; b + 1u < nb; b++)
        if (((at + b) & (CSE_SEC - 1u)) == 0xF06u && buf[b] == 0x41 && buf[b + 1] == 0x54)
            buf[b] = 0x40;
    return plat_data_write(at, buf, nb) ? CSE_E_FLASH : 0;
}
/* nb bytes of a file's kept form from off (cs_head_get) written to the flash at at, through buf: 0 or CS_E_* / CSE_E_* */
static __attribute__((noinline)) int head_put(FIL *f, const cs_src_t *s, uint32_t off, uint32_t nb, uint8_t *buf,
                                              uint32_t at)
{
    const int rc = cs_head_get(f, s, off, nb, buf);
    return rc ? rc : put_flash(at, buf, nb);
}
static void streams_off(int k, int n)
{
    const uint8_t *a = plat_data(sec_off(k)), *b = a + (uint32_t)n * CSE_SEC;
    uint32_t f0 = plat_lock();
    for (int i = 0; i < NCS; i++) {               /* (the voices' and the kits') */
        const uint8_t *p = (const uint8_t *)smp_cs[i].src, *h = (const uint8_t *)smp_cs[i].head;
        if (p && ((p >= a && p < b) || (h >= a && h < b)))
            cs_stop(&smp_cs[i]);
    }
    plat_unlock(f0);
}

/* n free sectors in one window: the first, or -1 */
static int alloc(int n)
{
    for (int k = 0; k + n <= (int)CSE_NSEC; k++) {
        int j = 0;
        while (j < n && !live_get(k + j) && sec_win(k + j) == sec_win(k))
            j++;
        if (j == n)
            return k;
        k += j;
    }
    return -1;
}

static uint32_t len_of(const char *p)
{
    uint32_t n = 0;
    while (p[n])
        n++;
    return n;
}
static void name_of(const char *path, char *o)
{
    const char *b = path, *p;
    int k = 0;
    for (p = path; *p; p++)
        if (*p == '/')
            b = p + 1;
    for (p = b; *p && *p != '.' && k < SMP_NAME - 1; p++)
        o[k++] = *p >= 32 && *p < 127 ? *p : '?';  /* (the screen's font: ASCII) */
    if (!k)
        o[k++] = '?';
    o[k] = 0;
}

/* the packed copy's path for the file at src (size, date: its own) as codec: /LOOM8/PACK/NAME_HASH.L8S, the hash of
 * src's path, size, date and the codec (a changed file packs again) */
static void pack_name(const char *src, uint32_t size, uint32_t date, int codec, char *o)
{
    char nm[SMP_NAME];
    uint32_t h = 2166136261u;
    static const char HX[] = "0123456789ABCDEF";
    for (const char *p = src; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    const uint32_t v[3] = {size, date, (uint32_t)codec};
    for (int i = 0; i < 12; i++)
        h = (h ^ (uint8_t)(v[i / 4] >> (8 * (i % 4)))) * 16777619u;
    name_of(src, nm);
    char *q = o;
    for (const char *p = "/LOOM8/PACK/"; *p; p++)
        *q++ = *p;
    for (const char *p = nm; *p; p++)
        *q++ = (*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ? *p : '_';
    *q++ = '_';
    for (int i = 7; i >= 0; i--)
        *q++ = HX[h >> (4 * i) & 15u];
    for (const char *p = ".L8S"; *p; p++)
        *q++ = *p;
    *q = 0;
}
static int pack_path(const char *src, int codec, char *o)
{
    FILINFO fi;
    if (f_stat(src, &fi) != FR_OK)
        return CS_E_IO;
    pack_name(src, (uint32_t)fi.fsize, (uint32_t)fi.fdate << 16 | fi.ftime, codec, o);
    return 0;
}

static void csm_halt(void);
/* (main loop, the card started) the WAV at path into user slot j: its start into the flash, its sectors noted; with
 * codec (L8S_PCM, L8S_DD4) a packed copy made first (or found: made before from the same file), which the slot then
 * plays. 0, or CS_E_* / CSE_E_*: the slot as it was */
int cse_load(int j, const char *path, int codec)
{
    static cs_ent_t h;                          /* (the header, staged: RAM for the flash write) */
    static char packed[64];
    const char *orig = path;
    uint8_t buf[256] __attribute__((aligned(4)));   /* (main RAM: a flash write's source never in the cache RAM) */
    FIL f;
    FILINFO fi;
    int rc, k;
    uint32_t want, nsec, nmin, head_n, hb;
    if (j < 0 || j >= SMP_NUSER)
        return CS_E_IO;
    if (len_of(path) >= CS_PATH)
        return CSE_E_PATH;
    if (codec) {
        FILINFO pi;
        csm_halt();                             /* (a packed copy being made in the background shares cs_pack's file) */
        if ((rc = pack_path(path, codec, packed)) != 0)
            return rc;
        if (f_stat(packed, &pi) != FR_OK) {     /* (not made yet) */
            f_mkdir("/LOOM8");
            f_mkdir("/LOOM8/PACK");
            if ((rc = cs_pack(path, packed, codec, (uint8_t *)io_buf)) != 0)
                return rc;
        }
        path = packed;
    }
    memset(&h, 0xFF, sizeof h);                 /* (the magic and the dead word stay erased) */
    memset(&h.src, 0, sizeof h.src);
    rc = cs_open(path, &h.src, &f);
    if (rc)
        return rc;
    if (h.src.rate < SMP_RATE_MIN || h.src.rate > 65535u) {
        f_close(&f);
        return CSE_E_RATE;
    }
    if (f_stat(path, &fi) != FR_OK) {
        f_close(&f);
        return CS_E_IO;
    }
    want = h.src.rate * CSE_HEAD_MS / 1000u;
    if (want > h.src.frames)
        want = h.src.frames;
    nmin = (CS_ENT_HEAD + cs_head_bytes(&h.src, want) + CSE_SEC - 1u) / CSE_SEC;
    nsec = (CS_ENT_HEAD + cs_head_bytes(&h.src, h.src.frames) + CSE_SEC - 1u) / CSE_SEC;
    if (cs_head_bytes(&h.src, h.src.frames) > CSE_WHOLE_KB * 1024u)
        nsec = nmin;                            /* (a long one: its start) */
    k = alloc((int)nsec);
    if (k < 0 && cse_slot[j]) {                 /* (no room beside the slot's own: it goes first) */
        kill(cse_slot[j], ent_sec(cse_slot[j]));
        cse_slot[j] = 0;
        csc_drop(j);
        csm_drop(j);
        put(j);
        k = alloc((int)nsec);
    }
    if (k < 0 && nsec > nmin)                   /* (no room for it whole: its start) */
        k = alloc((int)(nsec = nmin));
    if (k < 0) {
        f_close(&f);
        return CSE_E_FULL;
    }
    head_n = cs_head_frames(&h.src, nsec * CSE_SEC - CS_ENT_HEAD);   /* (to the sectors' end) */
    hb = cs_head_bytes(&h.src, head_n);
    streams_off(k, (int)nsec);
    for (uint32_t s = 0; s < nsec; s++)
        if (plat_data_erase(sec_off(k + (int)s))) {
            f_close(&f);
            return CSE_E_FLASH;
        }
    /* the start, a buffer at a time (DD4: a sector, as the file has it; else int16 frames) */
    {
        const uint32_t per = h.src.fmt == CS_DD4 ? 256u : 256u / (2u * h.src.ch) * (2u * h.src.ch);
        uint32_t at = sec_off(k) + CS_ENT_HEAD;
        for (uint32_t b0 = 0; b0 < hb; b0 += per) {
            const uint32_t bytes = hb - b0 < per ? hb - b0 : per;
            if ((rc = head_put(&f, &h.src, b0, bytes, buf, at)) != 0) {   /* (DD4: one code a step) */
                f_close(&f);
                return rc;
            }
            at += bytes;
        }
    }
    f_close(&f);
    h.seq = cse_seq++;
    h.slot = (uint8_t)j;
    h.nsec = (uint8_t)nsec;
    h.root = 60;
    h.rsv = 0;
    h.fsize = (uint32_t)fi.fsize;
    h.fdate = (uint32_t)fi.fdate << 16 | fi.ftime;
    h.head_n = head_n;
    name_of(orig, h.name);
    memset(h.path, 0, sizeof h.path);
    memcpy(h.path, path, len_of(path));
    if (plat_data_write(sec_off(k) + 4u, (const uint8_t *)&h + 4, sizeof h - 4u))
        return CSE_E_FLASH;
    {
        const uint32_t magic = CSE_MAGIC;
        if (plat_data_write(sec_off(k), &magic, 4))
            return CSE_E_FLASH;
    }
    {
        const cs_ent_t *e = (const cs_ent_t *)(const void *)plat_data(sec_off(k));
        if (!e || e->magic != CSE_MAGIC || !ent_ok(e, k))
            return CSE_E_FLASH;
        if (cse_slot[j])
            kill(cse_slot[j], ent_sec(cse_slot[j]));
        csc_drop(j);
        csm_drop(j);
        live_set(k, (int)nsec, 1);
        cse_slot[j] = e;
        cse_here |= 1u << j;
        put(j);
    }
    return 0;
}

/* user slot j emptied */
void cse_clear(int j)
{
    if (j < 0 || j >= SMP_NUSER || !cse_slot[j])
        return;
    kill(cse_slot[j], ent_sec(cse_slot[j]));
    cse_slot[j] = 0;
    csc_drop(j);
    csm_drop(j);
    cse_here &= ~(1u << j);
    put(j);
}

/* a slot's path while cse_load writes its successor (the entry, and its path, go): cse_check's and csm_use_packed's */
static char cse_again[CS_PATH];
/* (the card started) each slot's file: the same, it plays; changed, made again; gone, silent */
void cse_check(void)
{
    for (int j = 0; j < SMP_NUSER; j++) {
        const cs_ent_t *e = cse_slot[j];
        FILINFO fi;
        static cs_src_t s;
        int here = 0;
        if (!e)
            continue;
        if (f_stat(e->path, &fi) == FR_OK) {
            memset(&s, 0, sizeof s);
            if ((uint32_t)fi.fsize == e->fsize && ((uint32_t)fi.fdate << 16 | fi.ftime) == e->fdate &&
                cs_open(e->path, &s, 0) == 0 && !memcmp(&s, &e->src, sizeof s))
                here = 1;
            else {
                memcpy(cse_again, e->path, CS_PATH);
                here = cse_load(j, cse_again, 0) == 0;
            }
        }
        cse_here = here ? cse_here | 1u << j : cse_here & ~(1u << j);
        put(j);
    }
}

/* the card gone: every slot silent (cse_check when it is back) */
void cse_gone(void)
{
    cse_here = 0;
    for (int j = 0; j < SMP_NUSER; j++)
        put(j);
}
const char *cse_path(int j) { return j >= 0 && j < SMP_NUSER && cse_slot[j] ? cse_slot[j]->path : 0; }
int cse_free_sectors(void)
{
    int n = 0;
    for (int k = 0; k < (int)CSE_NSEC; k++)
        n += !live_get(k);
    return n;
}

/* ---- slice starts (cs_chunks_t) ---- */
typedef struct { uint32_t f0, nf; } csc_want_t;
static int csc_rc;                               /* the last write's answer (measuring: SMP_CSTAT) */
int cse_cuts_rc(void) { return csc_rc; }
/* the slice starts slot j wants kept, from the slice tracks playing it now and the kits' keys starting in it: their frames
 * into w (sorted, those its start or one before already holds left out), how many */
static int csc_wants(int j, csc_want_t *w, uint32_t ms)
{
    const cs_ent_t *e = cse_slot[j];
    const smp_t *sm = smp_get(smp_factory() + j);
    uint32_t a[CS_NCH];
    int na = 0, n = 0;
    if (!e || !sm || !SMP_CARD(sm) || e->head_n >= e->src.frames)
        return 0;
    const cs_src_t *s = &e->src;
    const uint32_t len = s->rate * ms / 1000u;
    for (int t = 0; t < NTRK; t++) {
        const uint8_t *p = proj.trk[t].par;
        if (p[TP_ENGINE] != EG_SLICE || p[TP_E1] != smp_factory() + j)
            continue;
        const uint8_t *own = synth_cuts[t];
        smp_pts_t pt = {0, 0};
        int ns = sl_count(p[TP_E2]);
        if (p[TP_E2] == SL_CUSTOM) {
            pt = smp_pts(sm, own, smp_from(sm, own));
            ns = sl_slices(pt, SL_CUSTOM);
        }
        for (int k = 0; k < ns && na < CS_NCH; k++)
            a[na++] = smp_cut_at(pt, sm->n, ns, k) & ~31u;
    }
    for (int t = 0; t < NTRK; t++) {             /* (and the kits' keys playing it forward from their start knob: as
                                                  * drumline_hit's start, without its random) */
        const uint8_t *p = proj.trk[t].par;
        if (p[TP_ENGINE] != EG_DRUMLINE)
            continue;
        for (int k = 0; k < NDRUM && na < CS_NCH; k++)
            if (p[TP_DRUM(k, DP_MODEL)] == DM_SAMPLE && p[TP_DRUM(k, DP_K1)] == smp_factory() + j &&
                !(p[TP_DRUM(k, DP_K4)] & 1u)) {
                const float k3 = fm_minf((float)p[TP_DRUM(k, DP_K3)] * (1.0f / 127.0f), 0.99f);
                a[na++] = (uint32_t)(int32_t)(k3 * (float)sm->n) & ~31u;
            }
    }
    for (int i = 0; i < na; i++) {               /* (as chunks) */
        const uint32_t f0 = a[i];
        uint32_t nf = len;
        if (nf > s->frames - f0)
            nf = s->frames - f0;
        w[n].f0 = f0;
        w[n++].nf = nf;
    }
    for (int i = 1; i < n; i++)                  /* (in order) */
        for (int q = i; q > 0 && w[q - 1].f0 > w[q].f0; q--) {
            const csc_want_t x = w[q];
            w[q] = w[q - 1];
            w[q - 1] = x;
        }
    {                                            /* (those held already: by the start, or by the chunk before) */
        int m = 0;
        uint32_t held = e->head_n;
        for (int i = 0; i < n; i++) {
            const uint32_t need = w[i].f0 + w[i].nf;
            if (need <= held)
                continue;
            w[m++] = w[i];
            held = need;
        }
        n = m;
    }
    return n;
}
/* the length of a slice's start kept (ms) and CSC_PART (fewer kept than wanted: no room for all), in the entry's rsv */
#define CSC_PART 0x80u
/* slot j's slice starts written as w (n of them; none: the entry dropped), how (rsv: the ms and CSC_PART): begun here
 * (the old ones dropped, the sectors taken, the table in cse_stage), written by csc_step a little each main loop pass,
 * so the keys and the screen never wait on it (13 sectors at once held the main loop up for about a second, the user
 * turning the sample knob, 2026-12-06). 0 (begun, or dropped) or CSE_E_FULL */
static struct { int8_t j; uint8_t q, i; int16_t k; uint32_t b0; } cj = {-1, 0, 0, 0, 0};
/* a slice start of n frames as kept: packed (cs_pk_bytes, card.c cs_pk_sector: a DD4 file's blocks from the slice's
 * own, any other's encoded), 3.5 times the frames of 16-bit stereo in the same room (2026-12-06: 20 ms each of 32
 * slices did not cover the card's slow reads, up to 50 ms on the user's card) */
static uint32_t csc_bytes(const cs_src_t *s, uint32_t n) { return cs_pk_bytes(s->ch, n); }
static int csc_write(int j, const csc_want_t *w, int n, unsigned how)
{
    cs_chunks_t *const hp = &cse_stage.c;
    const cs_ent_t *e = cse_slot[j];
    const cs_src_t *s = &e->src;
    uint32_t bytes = 0;
    int k;
    if (!n) {
        csc_drop(j);
        return 0;
    }
    memset(hp, 0xFF, sizeof *hp);
    memset(hp->c, 0, sizeof hp->c);
    for (int i = 0; i < n; i++) {
        hp->c[i].f0 = w[i].f0;
        hp->c[i].nf = (uint16_t)w[i].nf;
        hp->c[i].off = (uint16_t)(bytes / 4u);
        bytes += (csc_bytes(s, w[i].nf) + 3u) & ~3u;
    }
    const uint32_t nsec = (CS_ENT_HEAD + bytes + CSE_SEC - 1u) / CSE_SEC;
    csc_drop(j);                                 /* (the old ones first: room, and no voice reads them meanwhile) */
    if ((k = alloc((int)nsec)) < 0)
        return CSE_E_FULL;
    hp->slot = (uint8_t)j;
    hp->nsec = (uint8_t)nsec;
    hp->n = (uint8_t)n;
    hp->rsv = (uint8_t)how;
    hp->hseq = e->seq;
    live_set(k, (int)nsec, 1);                   /* (taken: no other entry is given them meanwhile; a restart finds no
                                                  * entry in them, and they are free again) */
    streams_off(k, (int)nsec);
    cj.j = (int8_t)j;
    cj.k = (int16_t)k;
    cj.q = cj.i = 0;
    cj.b0 = 0;
    return 0;
}
static int8_t csc_job_slot(void) { return cj.j; }
static void csc_abort(void)                      /* the slice starts being written given up: their sectors free */
{
    if (cj.j < 0)
        return;
    live_set(cj.k, cse_stage.c.nsec, 0);
    cj.j = -1;
}
/* the slice starts being written, a step: one sector erased, or up to 2 KB of the file copied in, or the table
 * written (the entry then found by the voices). Not while a card sample sounds (the card is theirs, and an erase holds
 * the main loop up 40 ms or so) */
static void csc_step(void)
{
    cs_chunks_t *const hp = &cse_stage.c;
    if (cj.j < 0)
        return;
    const cs_ent_t *e = cse_slot[cj.j];
    if (plat_sd_state() != 1 || !e || e->seq != hp->hseq) {   /* (the card out, or the slot's sample changed) */
        csc_abort();
        return;
    }
    if (card_streaming())
        return;
    const int k = cj.k;
    int rc = 0;
    if (cj.q < hp->nsec) {
        if (plat_data_erase(sec_off(k + cj.q)))
            rc = CSE_E_FLASH;
        cj.q++;
    } else if (cj.i < hp->n) {
        static cs_src_t o;
        const cs_src_t *s = &e->src;
        uint8_t buf[256] __attribute__((aligned(4)));
        FIL f;
        uint32_t budget = 2048u;
        if ((rc = cs_open(e->path, &o, &f)) == 0) {
            while (rc == 0 && budget && cj.i < hp->n) {
                const cs_chunk_t *ch = &hp->c[cj.i];
                const uint32_t cb = csc_bytes(s, ch->nf);
                const uint32_t at = sec_off(k) + CS_ENT_HEAD + (uint32_t)ch->off * 4u + cj.b0;
                /* (a sector packed in io_buf, then written from buf: main RAM) */
                const uint32_t fps = CS_DD4_FPS(s->ch), f1 = cj.b0 / 512u * fps,
                               nf = ch->nf - f1 < fps ? ch->nf - f1 : fps;
                uint8_t *const sec = io_buf + 2048;
                const uint32_t nb = cb - cj.b0 < 512u ? cb - cj.b0 : 512u;
                if ((rc = cs_pk_sector(&f, &o, ch->f0 + f1, nf, io_buf, sec)) != 0)
                    break;
                for (uint32_t b = 0; rc == 0 && b < nb; b += 256u) {
                    const uint32_t m = nb - b < 256u ? nb - b : 256u;
                    memcpy(buf, sec + b, m);
                    rc = put_flash(at + b, buf, m);
                }
                if (rc)
                    break;
                budget = budget > 1024u ? budget - 1024u : 0u;   /* (two sectors a pass: packing takes time) */
                budget = budget > nb ? budget - nb : 0u;
                if ((cj.b0 += nb) >= cb) {
                    cj.b0 = 0;
                    cj.i++;
                }
            }
            f_close(&f);
        }
    } else {
        hp->seq = cse_seq++;
        if (plat_data_write(sec_off(k) + 4u, (const uint8_t *)hp + 4, sizeof *hp - 4u))
            rc = CSE_E_FLASH;
        else {
            const uint32_t magic = CSC_MAGIC;
            if (plat_data_write(sec_off(k), &magic, 4))
                rc = CSE_E_FLASH;
        }
        const cs_chunks_t *c = (const cs_chunks_t *)(const void *)plat_data(sec_off(k));
        if (!rc && (!c || c->magic != CSC_MAGIC || !csc_ok(c, k)))
            rc = CSE_E_FLASH;
        if (!rc) {
            const int j = cj.j;
            cj.j = -1;                           /* (done: its sectors stay taken) */
            csc_slot[j] = c;
            uint32_t f0 = plat_lock();
            smp_card_chunks(j, c);
            plat_unlock(f0);
            csc_rc = 0;
            return;
        }
    }
    if (rc) {
        csc_rc = rc;
        csc_abort();
    }
}
/* slot j's slice starts as its slice tracks want them now: 1 already, 0 not (w, n: what they want, at the entry's
 * length; an entry with fewer than they want, for want of room, the same while it holds the first of them) */
static int csc_same(int j, const csc_want_t *w, int n)
{
    const cs_chunks_t *c = csc_slot[j];
    if (!c)
        return n == 0;
    if (c->rsv & CSC_PART ? c->n >= n : c->n != n)
        return 0;
    for (int i = 0; i < (int)c->n; i++)
        if (c->c[i].f0 != w[i].f0 || c->c[i].nf != w[i].nf)
            return 0;
    return 1;
}
/* ---- copies at lower rates (cs_mips_t; docs/card/MIPS.md) ---- */
static int8_t csm_job = -1;                      /* the slot whose copies are being made (-1: none; | CSM_PACK: its
                                                  * packed copy first) */
#define CSM_PACK 0x40
static uint32_t csm_hseq;                        /* (its entry's seq when begun: a change stops the job) */
static char csm_p[2][64];                        /* the copies' paths (pack_path) */

/* a slot whose copies are worth making: a file the card streams (not kept whole). One that is not DD4 gets a packed
 * (DD4) copy first, which the slot then plays (2026-12-06, the user: a voice's ring 6 KB, not 16, and a third of the
 * card's reads, so poly from a long file fits; the user heard no difference on their own mixes, 31 to 55 dB); then the
 * copies at lower rates and the outline, made from the packed copy */
static int csm_wants(int j)
{
    const cs_ent_t *e = cse_slot[j];
    return e && (cse_here >> j & 1u) && e->head_n < e->src.frames &&
           (e->src.fmt != CS_DD4 || !(csm_slot(j) && csm_slot(j)->hseq == e->seq));
}
/* the packed copy being made given up (begun again later, or found made) */
static void csm_halt(void)
{
    if (csm_job >= 0 && (csm_job & CSM_PACK)) {
        cs_pack_abort();
        f_unlink(csm_p[1]);
        csm_job = -1;
    }
}
/* slot j to its packed copy (made): the slot's entry made again from it (its slice starts and copies again too) */
static int csm_use_packed(int j)
{
    memcpy(cse_again, cse_slot[j]->path, CS_PATH);
    return cse_load(j, cse_again, L8S_DD4);
}

/* slot j's copies (made, at csm_p) entered: their starts into CSM_NSEC sectors, two thirds the half copy's. 0 or
 * CS_E_* / CSE_E_* */
static int csm_write(int j)
{
    cs_mips_t *const hp = &cse_stage.m;
#define hd (*hp)
    uint8_t buf[256] __attribute__((aligned(4)));
    const cs_ent_t *e = cse_slot[j];
    FIL f;
    int k, rc;
    memset(&hd, 0xFF, sizeof hd);
    memset(hd.src, 0, sizeof hd.src);
    for (int i = 0; i < 2; i++)
        if ((rc = cs_open(csm_p[i], &hd.src[i], 0)) != 0)
            return rc;
    const uint32_t room = CSM_NSEC * CSE_SEC - CS_ENT_HEAD - 2u * CS_OL_N - 4u, bpf = 2u * hd.src[0].ch;
    uint32_t n0 = room * 2u / 3u / bpf, n1;
    if (n0 > hd.src[0].frames)
        n0 = hd.src[0].frames;
    n1 = (room - n0 * bpf) / bpf;
    if (n1 > hd.src[1].frames)
        n1 = hd.src[1].frames;
    hd.head_n[0] = n0;
    hd.head_n[1] = n1;
    hd.off[0] = CS_ENT_HEAD;
    hd.off[1] = CS_ENT_HEAD + ((n0 * bpf + 3u) & ~3u);
    const uint32_t ol = (hd.off[1] + n1 * bpf + 3u) & ~3u;   /* (the outline after: cs_mips_outline) */
    const uint32_t nsec = (ol + 2u * CS_OL_N + CSE_SEC - 1u) / CSE_SEC;
    csm_drop(j);
    if ((k = alloc((int)nsec)) < 0)
        return CSE_E_FULL;
    streams_off(k, (int)nsec);
    for (uint32_t q = 0; q < nsec; q++)
        if (plat_data_erase(sec_off(k + (int)q)))
            return CSE_E_FLASH;
    for (int i = 0; i < 2; i++) {
        const uint32_t hb = hd.head_n[i] * bpf, per = 256u / bpf * bpf;
        uint32_t at = sec_off(k) + hd.off[i];
        if ((rc = cs_open(csm_p[i], &hd.src[i], &f)) != 0)   /* (the same again: its file open) */
            return rc;
        for (uint32_t b0 = 0; b0 < hb; b0 += per) {
            const uint32_t nb = hb - b0 < per ? hb - b0 : per;
            if ((rc = head_put(&f, &hd.src[i], b0, nb, buf, at)) != 0) {
                f_close(&f);
                return rc;
            }
            at += nb;
        }
        f_close(&f);
    }
    {                                            /* the outline, from the half copy's header */
        UINT got;
        if ((rc = cs_open(csm_p[0], &hd.src[0], &f)) != 0)
            return rc;
        for (uint32_t b0 = 0; b0 < 2u * CS_OL_N; b0 += 240u) {
            if (f_lseek(&f, CS_OL_AT + b0) != FR_OK || f_read(&f, buf, 240u, &got) != FR_OK || got != 240u) {
                f_close(&f);
                return CS_E_IO;
            }
            if ((rc = put_flash(sec_off(k) + ol + b0, buf, 240u)) != 0) {
                f_close(&f);
                return rc;
            }
        }
        f_close(&f);
    }
    hd.seq = cse_seq++;
    hd.slot = (uint8_t)j;
    hd.nsec = (uint8_t)nsec;
    hd.n = 2;
    hd.rsv = 1;                                  /* (an outline: cs_mips_outline) */
    hd.hseq = e->seq;
    if (plat_data_write(sec_off(k) + 4u, (const uint8_t *)&hd + 4, sizeof hd - 4u))
        return CSE_E_FLASH;
    {
        const uint32_t magic = CSM_MAGIC;
        if (plat_data_write(sec_off(k), &magic, 4))
            return CSE_E_FLASH;
    }
    const cs_mips_t *m = (const cs_mips_t *)(const void *)plat_data(sec_off(k));
    if (!m || m->magic != CSM_MAGIC || !csm_ok(m, k))
        return CSE_E_FLASH;
    live_set(k, (int)nsec, 1);
    {
        uint32_t f0 = plat_lock();
        smp_card_mips(j, m);
        plat_unlock(f0);
    }
    return 0;
#undef hd
}

/* (main loop, every pass) the long slots' copies made, one slot at a time, a step (2 KB of the file) a pass, only
 * while no card sample sounds (the bus is the streams'); found on the card already (made before, for this file),
 * only entered */
static void csm_tick(void)
{
    int rc;
    if (plat_sd_state() != 1) {
        if (csm_job >= 0) {
            if (csm_job & CSM_PACK)
                cs_pack_abort();                 /* (its .L8_ left: never found as made, written over next time) */
            else
                cs_mip_abort();
            csm_job = -1;
        }
        return;
    }
    if (card_streaming() || cj.j >= 0)          /* (a slice job shares cse_stage: first) */
        return;
    if (csm_job >= 0 && (csm_job & CSM_PACK)) {  /* (the packed copy, written as .L8_, renamed once whole) */
        const int j = csm_job & ~CSM_PACK;
        const cs_ent_t *e = cse_slot[j];
        if (!e || e->seq != csm_hseq) {
            cs_pack_abort();
            f_unlink(csm_p[1]);
            csm_job = -1;
            return;
        }
        rc = cs_pack_step(e->path, L8S_DD4, (uint8_t *)io_buf, 8u * 24000u);   /* (8 ms a pass: the keys and screen
                                                                                 * hardly wait; a sector took ~17 ms
                                                                                 * a pass, two at a time) */
        if (rc == 1)
            return;
        csm_job = -1;
        f_unlink(csm_p[0]);
        if (rc || f_rename(csm_p[1], csm_p[0]) != FR_OK || csm_use_packed(j)) {
            f_unlink(csm_p[1]);
            csm_fail |= 1u << j;
        }
        return;
    }
    if (csm_job >= 0) {
        const cs_ent_t *e = cse_slot[csm_job];
        if (!e || e->seq != csm_hseq) {          /* (the slot changed meanwhile) */
            cs_mip_abort();
            csm_job = -1;
            return;
        }
        rc = cs_mip_step((uint8_t *)io_buf);
        if (rc == 1)
            return;
        if (rc == 0)
            rc = csm_write(csm_job);
        if (rc)
            csm_fail |= 1u << csm_job;
        csm_job = -1;
        return;
    }
    for (int j = 0; j < SMP_NUSER; j++) {
        if (!csm_wants(j) || (csm_fail >> j & 1u))
            continue;
        const cs_ent_t *e = cse_slot[j];
        FILINFO fi;
        if (e->src.fmt != CS_DD4) {              /* (its packed copy first: found, or begun) */
            if (pack_path(e->path, L8S_DD4, csm_p[0])) {
                csm_fail |= 1u << j;
                return;
            }
            if (f_stat(csm_p[0], &fi) == FR_OK) {
                if (csm_use_packed(j))
                    csm_fail |= 1u << j;
                return;
            }
            f_mkdir("/LOOM8");
            f_mkdir("/LOOM8/PACK");
            memcpy(csm_p[1], csm_p[0], sizeof csm_p[0]);
            csm_p[1][len_of(csm_p[1]) - 1] = '_';
            if (cs_pack_begin(e->path, csm_p[1], L8S_DD4, (uint8_t *)io_buf))
                csm_fail |= 1u << j;
            else {
                csm_job = (int8_t)(j | CSM_PACK);
                csm_hseq = e->seq;
            }
            return;
        }
        if (pack_path(e->path, L8S_HALF, csm_p[0]) || pack_path(e->path, L8S_QUARTER, csm_p[1])) {
            csm_fail |= 1u << j;
            return;
        }
        if (f_stat(csm_p[0], &fi) == FR_OK && f_stat(csm_p[1], &fi) == FR_OK) {
            if (csm_write(j))
                csm_fail |= 1u << j;
            return;
        }
        f_mkdir("/LOOM8");
        f_mkdir("/LOOM8/PACK");
        if (cs_mip_begin(e->path, csm_p[0], csm_p[1]))
            csm_fail |= 1u << j;
        else {
            csm_job = (int8_t)j;
            csm_hseq = e->seq;
        }
        return;
    }
}
/* slot j's copies still to come (the page says "Preparing sample") */
int cse_preparing(int j)
{
    return j >= 0 && j < SMP_NUSER && csm_wants(j) && !(csm_fail >> j & 1u) && plat_sd_state() == 1;
}
/* (main loop, every pass) the slots' slice starts kept as the slice tracks want them: looked at every 250 ms; a change
 * written once it has stood for a second and no card sample sounds (a flash write holds the pump up, as autosave's) */
void cse_tick(void)
{
    static uint32_t last, since;
    static int8_t which = -1;                    /* the first slot whose starts differ, since `since` */
    csc_want_t *const w = (csc_want_t *)(void *)io_buf;   /* (main loop's, free now; read only, never a flash write's
                                                           * source) */
    const uint32_t now = plat_ms();
    csc_step();                                  /* (the slice starts being written: a step a pass) */
    csm_tick();                                  /* (the copies at lower rates: every pass) */
    if (now - last < 250u || plat_sd_state() != 1 || cj.j >= 0)
        return;
    last = now;
    for (int j = 0; j < SMP_NUSER; j++) {
        if (!cse_slot[j] || !(cse_here >> j & 1u))
            continue;
        const unsigned ms = csc_slot[j] ? csc_slot[j]->rsv & ~CSC_PART : 0u;
        int n;
        if (ms) {                                /* (the length it was written at) */
            n = csc_wants(j, w, ms);
            if (csc_same(j, w, n))
                continue;
        } else {                                 /* (none yet, or written before the length was kept) */
            n = csc_wants(j, w, CSE_SLICE_MIN_MS);
            if (csc_same(j, w, n))
                continue;
            n = csc_wants(j, w, CSE_SLICE_MS);
            if (csc_same(j, w, n))
                continue;
        }
        if (which != j) {
            which = (int8_t)j;
            since = now;
        } else if (now - since >= 1000u && !card_streaming()) {
            /* the longest starts that find room; at the shortest, as many as do. A window is 27 sectors at most: a
             * long stereo file's 16 slices at 40 ms are 113 KB, past it (none were kept: every slice from the card,
             * 2026-12-06). 10 ms still covers a read's first block at a new place (1.5 to 5 ms) */
            static const uint8_t MS[] = {CSE_SLICE_MS, 60, 50, CSE_SLICE_MIN_MS, 32, 26, 20, 16, 12, 10};
            for (unsigned k = 0; k < sizeof MS; k++) {
                n = csc_wants(j, w, MS[k]);
                if ((csc_rc = csc_write(j, w, n, MS[k])) != CSE_E_FULL)
                    break;
            }
            while (csc_rc == CSE_E_FULL && n > 1) {
                n = n * 3 / 4;
                csc_rc = csc_write(j, w, n, 10u | CSC_PART);
            }
            which = -1;
        }
        return;                                  /* (one slot at a time) */
    }
    which = -1;
}
