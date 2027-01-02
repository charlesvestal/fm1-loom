/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* The card build's projects (2026-12-07): the open project in the flash's pool, the others on the card, so a project
 * can take its whole slot (six stream objects) while the pool stays small. On the card, CS_DIR/PROJ/SnKk is slot n's
 * object k: the payload's CRC-32 (zlib's), then the payload; an object the project does not have has no file.
 *
 * Opening another project moves the one in the flash out (its files written and read back, then its copies erased,
 * the settings first) and the new one in (its stream objects first, the settings last: a slot is in the flash when its
 * settings are). Saving into another slot moves the open one out first. With the card out, a project only on the card
 * is out of reach (project_away): not opened, not saved over; one saved meanwhile stays in the flash until the card is
 * back (lproj_mount). A restore stages the projects as SnKk.NEW (app_backup_put) and makes them current in
 * app_backup_restored; a restore refused or cut off leaves them, dropped at the next mount (a committed restore leaves
 * no project in the flash: then they are made current). A backup with the card out leaves the projects on it out (each
 * one whole), and a restore of it leaves those as they are. Included by project.c (its io_buf, its object caches). */
#if LOOM_CARD
#define LP_DIR CS_DIR "/PROJ"
#define LP_NAME (sizeof LP_DIR + 11u)
static uint8_t lp_card;                               /* the card in and read (lproj_mount) */

static void lp_name(char *p, int slot, int k, int stg)    /* LP_DIR/S1K0 .. S16K6, or LP_DIR/S1K0.NEW (staged) */
{
    static const char d[] = LP_DIR "/S";
    uint32_t i = 0;
    for (; d[i]; i++)
        p[i] = d[i];
    i = (uint32_t)(slot_num(p + i, slot) - p);
    p[i++] = 'K';
    p[i++] = (char)('0' + k);
    if (stg) {
        p[i++] = '.', p[i++] = 'N', p[i++] = 'E', p[i++] = 'W';
    }
    p[i] = 0;
}
#define TAG_AT ((uint32_t)offsetof(settings_t, rsv))
static int lp_in_flash(int slot)                      /* the slot's settings in the flash (its other objects with them) */
{
    uint8_t h[TAG_AT + 1u];
    if (plat_store_head(OBJ_SLOT(slot, 0), h, sizeof h) != (int)sizeof h || get32(h) != PROJ_MAGIC)
        return 0;
    return PROJ_PLACE(slot) != 0 || h[TAG_AT] >> 4 == slot;   /* (the first place: whichever slot its tag names) */
}
/* object k of the slot's files: up to max bytes of its payload (all of it checked against its CRC), its length; -1 none */
static int lp_file_load(int slot, int k, void *dst, uint32_t max, int stg)
{
    char p[LP_NAME];
    FIL f;
    uint8_t c[4];
    UINT got;
    int n = -1;
    if (!lp_card)
        return -1;
    lp_name(p, slot, k, stg);
    if (f_open(&f, p, FA_READ) != FR_OK)
        return -1;
    const uint32_t len = (uint32_t)f_size(&f);
    if (len >= 4u && len - 4u <= PLAT_STORE_MAX && f_read(&f, c, 4, &got) == FR_OK && got == 4u) {
        const uint32_t all = len - 4u, m = all < max ? all : max;
        if (f_read(&f, dst, m, &got) == FR_OK && got == m && (m < all || crc32_of(dst, m) == get32(c)))
            n = (int)m;
    }
    f_close(&f);
    return n;
}
/* object k into its file (len 0: no file; staged: a 4-byte file, "none") */
static int lp_file_save(int slot, int k, const uint8_t *src, uint32_t len, int stg)
{
    char p[LP_NAME];
    FIL f;
    uint8_t c[4];
    UINT put;
    int rc = -1;
    lp_name(p, slot, k, stg);
    if (!len && !stg) {
        const FRESULT r = f_unlink(p);
        return r == FR_OK || r == FR_NO_FILE ? 0 : -1;
    }
    if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    put32(c, crc32_of(src, len));
    if (f_write(&f, c, 4, &put) == FR_OK && put == 4u && (!len || (f_write(&f, src, len, &put) == FR_OK && put == len)))
        rc = 0;
    if (f_close(&f) != FR_OK)
        rc = -1;
    return rc;
}
static void lp_forget(int slot)                       /* what project.c knew of the slot's flash copies: stale */
{
    for (int k = 0; k < PROJ_NOBJ; k++)
        stored_known[OBJ_SLOT(slot, k)] = 0;
    slot_known = 0;
}
/* the open project's files written from outside (the iOS app replacing a project over USB, files.c): told by their
 * lengths and CRCs, against those of its files as last written or read here. They are taken (lp_take) when a restore is
 * confirmed, which the app asks for next, and when another project opens; a save here after them writes over them */
static uint8_t lp_due;                                /* slot + 1 saved and not yet copied; 0 none */
static uint32_t lp_sig, lp_seen;                      /* the files' mark; plat_card_files_changed() then */
static uint32_t lp_mark(int slot)
{
    uint32_t m = 0;
    for (int k = 0; k < PROJ_NOBJ; k++) {
        char p[LP_NAME];
        FIL f;
        uint8_t c[4] = {0};
        UINT got;
        uint32_t len = 0;
        lp_name(p, slot, k, 0);
        if (f_open(&f, p, FA_READ) == FR_OK) {
            len = (uint32_t)f_size(&f);
            f_read(&f, c, 4, &got);
            f_close(&f);
        }
        m = (m ^ get32(c) ^ len) * 16777619u + 1u;
    }
    return m;
}
static void lp_note(int slot)
{
    lp_sig = lp_mark(slot);
    lp_seen = plat_card_files_changed();
}
static int lp_foreign(int slot)
{
    const uint32_t c = plat_card_files_changed();
    if (c == lp_seen)
        return 0;
    if (lp_mark(slot) != lp_sig)
        return 1;
    lp_seen = c;
    return 0;
}
static int lp_whole(int slot)                         /* its files a project this build loads, none damaged */
{
    for (int k = 0; k < PROJ_NOBJ; k++) {
        char p[LP_NAME];
        FILINFO fi;
        const int n = lp_file_load(slot, k, io_buf, PLAT_STORE_MAX, 0);
        lp_name(p, slot, k, 0);
        if (n < 0 && (!k || f_stat(p, &fi) != FR_NO_FILE))
            return 0;
        if (!k && (n < (int)TAG_AT + 1 || get32(io_buf) != PROJ_MAGIC || !FORMAT_OK(get32(io_buf + 4))))
            return 0;
    }
    return 1;
}
/* the slot's flash copies erased, the settings first: its files are whole, so one cut off by the power is the card's (the
 * settings last left a project without its patterns in the flash, and its next move put that over the files) */
static int lp_drop(int slot)
{
    lp_forget(slot);
    for (int k = 0; k < PROJ_NOBJ; k++)
        if (loom_store_save(OBJ_SLOT(slot, k), io_buf, 0))
            return -1;
    return 0;
}
/* files from outside for the open slot, whole: the flash's copy goes, and project_load reads them */
static void lp_take(int slot)
{
    if (!lp_card || slot >= NPROJ || !lp_in_flash(slot) || !lp_foreign(slot) || !lp_whole(slot))
        return;
    if (lp_due == slot + 1)
        lp_due = 0;
    lp_drop(slot);
}
/* the slot from the flash to the card: every object's file written and read back, then its flash copies erased */
static int lp_out(int slot)
{
    if (slot == proj_slot && lp_due != slot + 1 && lp_foreign(slot) && lp_whole(slot))
        return lp_drop(slot);                         /* (files from outside there: they stay) */
    for (int k = 0; k < PROJ_NOBJ; k++) {
        int n = plat_store_load(OBJ_SLOT(slot, k), io_buf, PLAT_STORE_MAX);
        if (n < 0)
            n = 0;
        const uint32_t c = crc32_of(io_buf, (uint32_t)n);
        if (lp_file_save(slot, k, io_buf, (uint32_t)n, 0))
            return -1;
        if (n && (lp_file_load(slot, k, io_buf, PLAT_STORE_MAX, 0) != n || crc32_of(io_buf, (uint32_t)n) != c))
            return -1;
    }
    return lp_drop(slot);
}
/* the open project copied to the card too, after each save (2026-12-15: it lived in the flash alone, so an install of
 * the standard build and back, which erases the other build's data, lost it; the card kept an older copy). Not while a
 * card sample streams or the song plays (lproj_tick): the card's bus is theirs. The copy is checked as lp_out's */
static int lp_copy(int slot)
{
    for (int k = 0; k < PROJ_NOBJ; k++) {
        int n = plat_store_load(OBJ_SLOT(slot, k), io_buf, PLAT_STORE_MAX);
        if (n < 0)
            n = 0;
        const uint32_t c = crc32_of(io_buf, (uint32_t)n);
        if (lp_file_save(slot, k, io_buf, (uint32_t)n, 0))
            return -1;
        if (n && (lp_file_load(slot, k, io_buf, PLAT_STORE_MAX, 0) != n || crc32_of(io_buf, (uint32_t)n) != c))
            return -1;
    }
    lp_note(slot);
    return 0;
}
static void lproj_saved(int slot) { lp_due = (uint8_t)(slot + 1); }
void lproj_flush(void) { lproj_tick(0); }         /* the copy due, now (a restore erases the flash's projects) */
void lproj_tick(int busy)                             /* the main loop: a copy due, now, unless the card is busy */
{
    static uint32_t seen, at;
    const int s = lp_due - 1;
    const uint32_t c = plat_card_files_changed();
    if (c != seen) {
        seen = c;
        at = plat_ms();
    }
    if (!lp_due || busy || !lp_card)
        return;
    if (s < NPROJ && plat_ms() - at < 10000u && lp_foreign(s))
        return;                                       /* (files for it just came from outside: their question is next) */
    if (s < NPROJ && lp_in_flash(s) && lp_copy(s))
        return;                                       /* (tried again on the next pass) */
    lp_due = 0;
}
/* the slot from the card to the flash (its files stay: lp_out writes them all again) */
static int lp_in(int slot)
{
    lp_forget(slot);
    for (int i = 0; i < PROJ_NOBJ; i++) {             /* (the stream first, the settings last) */
        const int sk = (i + 1) % PROJ_NOBJ;
        int n = lp_file_load(slot, sk, io_buf, PLAT_STORE_MAX, 0);
        if (n < 0)
            n = 0;
        if (!sk && n > (int)TAG_AT)                   /* (the slot it is in now: a restore may have moved it here) */
            io_buf[TAG_AT] = (uint8_t)((io_buf[TAG_AT] & 15u) | (uint32_t)slot << 4);
        if (loom_store_save(OBJ_SLOT(slot, sk), io_buf, (uint32_t)n))
            return -1;
    }
    lp_note(slot);
    return 0;
}
/* what a move cut off by the power left in the flash, patterns whose place has no settings: erased (they are on the card;
 * they took the pool's room, and after two big projects none could come in) */
static void lp_clear(void)
{
    for (int p = 0; p < NPLACE; p++)
        for (int k = 1; k < PROJ_NOBJ && plat_store_size(OBJ_PROJ(p, 0)) <= 0; k++)
            if (plat_store_size(OBJ_PROJ(p, k)) > 0)
                loom_store_save(OBJ_PROJ(p, k), io_buf, 0);
}
/* every slot in the flash but keep to the card (the card in); 0: keep alone is there */
static int lp_settle(int keep)
{
    int rc = 0;
    if (!lp_card)
        return -1;
    lp_clear();
    for (int r = 0; r < NPROJ; r++)
        if (r != keep && lp_in_flash(r) && lp_out(r))
            rc = -1;
    return rc;
}
/* project_load's: the slot into the flash, the others out; -1 the slot is not there to open */
static int lproj_open(int slot)
{
    if (!lp_card)
        return lp_in_flash(slot) ? 0 : -1;
    lp_settle(slot);
    if (lp_in_flash(slot))
        return 0;
    if (lp_file_load(slot, 0, io_buf, 4, 0) != 4)
        return -1;                                    /* (an empty slot: the defaults) */
    return lp_in(slot);
}
/* the slot's place holds another slot's project (the first place: slots 1 and 4..16) */
static int lp_taken(int slot)
{
    uint8_t h[4];
    return !lp_in_flash(slot) && plat_store_head(OBJ_SLOT(slot, 0), h, sizeof h) == (int)sizeof h &&
           get32(h) == PROJ_MAGIC;
}
/* project_save's: the slot about to be saved, the others out first (room in the pool); -1 its place still another's
 * (the card out, or a move failed): not saved */
static int lproj_saving(int slot)
{
    if (lp_card)
        lp_settle(slot);
    return lp_taken(slot) ? -1 : 0;
}
/* project_delete's: the slot's files gone, the settings first (without them it is no project). -1: the card is out (a
 * copy on it would come back), or its settings' file is still there */
static int lproj_delete(int slot)
{
    if (!lp_card || lp_file_save(slot, 0, 0, 0, 0))
        return -1;
    for (int k = 1; k < PROJ_NOBJ; k++)
        lp_file_save(slot, k, 0, 0, 0);
    return 0;
}
/* the first bytes of slot's settings, wherever they are */
static int lproj_head(int slot, void *dst, uint32_t n)
{
    if (lp_in_flash(slot))
        return plat_store_load(OBJ_SLOT(slot, 0), dst, n);
    return lp_file_load(slot, 0, dst, n, 0);
}
int project_away(int slot)                            /* a project out of reach: the card out, the slot not in the flash */
{
    return !lp_card && slot != proj_slot && !lp_in_flash(slot);
}

/* staged restore objects made current (stg 1), or dropped (stg 0) */
static void lp_staged(int commit)
{
    char p[LP_NAME], q[LP_NAME];
    FILINFO fi;
    for (int s = 0; s < NPLACE; s++)                  /* (a backup holds slots 1..3: lp_obj) */
        for (int k = 0; k < PROJ_NOBJ; k++) {
            lp_name(p, s, k, 1);
            if (f_stat(p, &fi) != FR_OK)
                continue;
            if (commit) {
                lp_name(q, s, k, 0);
                f_unlink(q);
                if (fi.fsize > 4u)
                    f_rename(p, q);
            }
            f_unlink(p);
        }
}
int lproj_card(void) { return lp_card; }
void lproj_gone(void)
{
    lp_card = 0;
    slot_known = 0;
}
/* whose folder this is, for somebody looking at the card on a computer: written when it is missing or its length is not
 * this one's (an update's new words) */
static void lp_ident(void)
{
    static const char t[] =
        "LOOM-8 SD\r\n"
        "A groovebox for the M-VAVE FM-1\r\n\r\n"
        "LOOM-8 SD made this folder and keeps your projects in it.\r\n"
        "Please don't rename or delete it. To back up your work, copy the\r\n"
        "FM1 and samples folders to your computer.\r\n\r\n"
        "Website: https://charlesvestal.github.io/fm1-loom/\r\n"
        "Manual:  https://charlesvestal.github.io/fm1-loom/manual/\r\n"
        "GitHub:  https://github.com/charlesvestal/fm1-loom\r\n";
    FILINFO fi;
    FIL f;
    UINT put;
    if (f_stat(CS_DIR "/IDENT.TXT", &fi) == FR_OK && fi.fsize == sizeof t - 1u)
        return;
    if (f_open(&f, CS_DIR "/IDENT.TXT", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return;
    f_write(&f, t, sizeof t - 1u, &put);
    f_close(&f);
}
/* the card read (app_ui_init): a restore's staged projects settled, then any project the flash holds but the open one
 * moved to the card */
int lproj_mount(void)
{
    int any = 0;
    lp_card = 1;
    cs_mkdirs();                                      /* (/FM1, CS_DIR: fm1-base's cards) */
    f_mkdir(LP_DIR);
    lp_ident();
    for (int s = 0; s < NPROJ; s++)
        any |= lp_in_flash(s);
    lp_staged(!any);                                  /* (a committed restore erased the flash's: its projects current) */
    lp_settle(proj_slot);
    if (proj_slot < NPROJ)
        lp_note(proj_slot);
    slot_known = 0;
    for (int s = 0; s < NPROJ && !any; s++)           /* none in the flash, one on the card: app.c opens the newest */
        any = lp_file_load(s, 0, io_buf, 4, 0) == 4 ? 2 : 0;
    return any == 2;
}

/* backup and restore (fm1-base backup.c, APP_BACKUP_ELSEWHERE): a project not in the flash is its files */
static int lp_obj(uint32_t obj, int *slot, int *k)
{
    if (obj < OBJ_PROJ0 || obj >= OBJ_PROJ0 + NPLACE * PROJ_NOBJ)   /* (a backup holds slots 1..3: the others stay on the card) */
        return 0;
    *slot = (int)((obj - OBJ_PROJ0) / PROJ_NOBJ);
    *k = (int)((obj - OBJ_PROJ0) % PROJ_NOBJ);
    return 1;
}
int app_backup_get(uint32_t obj, uint32_t *len, uint32_t *crc)
{
    static uint8_t out;                               /* the slot's project left out, all its objects (a bit a slot) */
    int s, k;
    char p[LP_NAME];
    FIL f;
    uint8_t c[4];
    UINT got;
    if (!lp_obj(obj, &s, &k))
        return 0;
    if (!k) {                                         /* (the card out: the project perhaps on it) */
        const uint32_t was = s ? out : 0u;
        out = (uint8_t)(was | (uint32_t)(!lp_card && !lp_in_flash(s)) << s);
        if (out && !was)
            ui_say("NO CARD", "partial backup");
    }
    if (out >> s & 1u)
        return -1;
    if (lp_in_flash(s))
        return 0;
    if (!lp_card)
        return -2;                                    /* (pulled out meanwhile) */
    *len = 0;
    *crc = 0;                                         /* (zlib's CRC-32 of nothing) */
    lp_name(p, s, k, 0);
    if (f_open(&f, p, FA_READ) != FR_OK)
        return 1;
    const uint32_t n = (uint32_t)f_size(&f);
    int rc = 1;
    if (n < 4u || n - 4u > PLAT_STORE_MAX || f_read(&f, c, 4, &got) != FR_OK || got != 4u)
        rc = -2;
    else
        *len = n - 4u, *crc = get32(c);
    f_close(&f);
    return rc;
}
int app_backup_read(uint32_t obj, uint32_t off, void *dst, uint32_t n)
{
    int s, k;
    char p[LP_NAME];
    FIL f;
    UINT got;
    int rc = -1;
    if (!lp_obj(obj, &s, &k))
        return -1;
    lp_name(p, s, k, 0);
    if (f_open(&f, p, FA_READ) != FR_OK)
        return -1;
    if (f_lseek(&f, 4u + off) == FR_OK && f_read(&f, dst, n, &got) == FR_OK && got == n)
        rc = 0;
    f_close(&f);
    return rc;
}
int app_backup_put(uint32_t obj, const void *src, uint32_t len)
{
    int s, k;
    if (!lp_card || !lp_obj(obj, &s, &k))
        return 0;
    return lp_file_save(s, k, (const uint8_t *)src, len, 1) ? -1 : 1;
}
#else
int project_away(int slot)
{
    (void)slot;
    return 0;
}
#endif
