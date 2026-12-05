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
#define CSE_E_FULL -8                           /* no room in the windows for the start */
#define CSE_E_RATE -9                           /* its rate outside 4000 .. 65535 Hz */
#define CSE_E_FLASH -10                         /* a flash erase or write failed */
#define CSE_E_PATH -11                          /* the path too long */

static uint8_t cse_live[(CSE_NSEC + 7) / 8];   /* the sectors live entries hold */
static const cs_ent_t *cse_slot[SMP_NUSER];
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

static void kill(const cs_ent_t *e, int k)
{
    static const uint32_t zero = 0;
    plat_data_write(sec_off(k) + 4u, &zero, 4);
    live_set(k, e->nsec, 0);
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
    memcpy(t.name, e->name, SMP_NAME);
    t.name[SMP_NAME - 1] = 0;
    f0 = plat_lock();
    smp_card_put(j, &t);
    plat_unlock(f0);
}

void cse_scan(void)
{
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
    for (int j = 0; j < SMP_NUSER; j++)
        put(j);
}

/* the streams playing from sectors k .. k + n - 1 stopped (they are to be erased) */
static void streams_off(int k, int n)
{
    const uint8_t *a = plat_data(sec_off(k)), *b = a + (uint32_t)n * CSE_SEC;
    uint32_t f0 = plat_lock();
    for (int i = 0; i < NVOICE; i++) {
        const uint8_t *p = (const uint8_t *)smp_cs[i].src;
        if (p && p >= a && p < b)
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

/* the packed copy's path for the file at src (as codec): /LOOM8/PACK/NAME_HASH.L8S, the hash of src's path, size,
 * date and the codec (a changed file packs again) */
static int pack_path(const char *src, int codec, char *o)
{
    FILINFO fi;
    char nm[SMP_NAME];
    uint32_t h = 2166136261u;
    static const char HX[] = "0123456789ABCDEF";
    if (f_stat(src, &fi) != FR_OK)
        return CS_E_IO;
    for (const char *p = src; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    const uint32_t v[3] = {(uint32_t)fi.fsize, (uint32_t)fi.fdate << 16 | fi.ftime, (uint32_t)codec};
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
    return 0;
}

/* (main loop, the card started) the WAV at path into user slot j: its start into the flash, its sectors noted; with
 * codec (L8S_PCM, L8S_DD4) a packed copy made first (or found: made before from the same file), which the slot then
 * plays. 0, or CS_E_* / CSE_E_*: the slot as it was */
int cse_load(int j, const char *path, int codec)
{
    static cs_ent_t h;                          /* (the header, staged: RAM for the flash write) */
    static char packed[64];
    const char *orig = path;
    static uint8_t buf[512] __attribute__((aligned(4)));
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
        const uint32_t per = h.src.fmt == CS_DD4 ? 512u : 512u / (2u * h.src.ch) * (2u * h.src.ch);
        uint32_t at = sec_off(k) + CS_ENT_HEAD;
        for (uint32_t b0 = 0; b0 < hb; b0 += per) {
            const uint32_t bytes = hb - b0 < per ? hb - b0 : per;
            if ((rc = cs_head_get(&f, &h.src, b0, bytes, buf)) != 0) {
                f_close(&f);
                return rc;
            }
            for (uint32_t b = 0; b + 1u < bytes; b++)   /* (no update record's mark: plat.h; DD4: one code a step) */
                if (((at + b) & (CSE_SEC - 1u)) == 0xF06u && buf[b] == 0x41 && buf[b + 1] == 0x54)
                    buf[b] = 0x40;
            if (plat_data_write(at, buf, bytes)) {
                f_close(&f);
                return CSE_E_FLASH;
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
    cse_here &= ~(1u << j);
    put(j);
}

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
                static char path[CS_PATH];      /* (the entry goes as its successor is written) */
                memcpy(path, e->path, CS_PATH);
                here = cse_load(j, path, 0) == 0;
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
