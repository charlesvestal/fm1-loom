/* SPDX-License-Identifier: MPL-2.0 */
/* The card build's multisample engine (synth.h EG_MULTI), the main loop's side: the card's .sfz files, the project's
 * instruments, their regions as card numbers. Part of the app's unity build (app.c, after lcard.c).
 *
 * - The list: every .sfz under CS_SAMPLES, sorted by path: fm1-base's instruments' list (cards.h cls_*, any number), made
 *   again when the folder may have changed (lcard_fixed_tick's look). The E1 knob goes through it.
 * - Instruments: a project holds MS_NINST, a track's E1 the one it plays (1.., 0 none). Their .sfz paths are a table on
 *   the card, CS_DIR/INST/CUR (the project open) and INST/PROJ1..3 (as saved), as clib's tables.
 * - Regions: an instrument's .sfz read (sfz.c), its regions written to CS_DIR/INST/R1..R8 (each its path and its
 *   ms_reg_t), the ones that fit taken into the render's regions (synth_ms, MS_NREG), each a lean card number
 *   (fm1-base cards CS_NLEAN: MS_J0 + r) loaded in the background, one at a time.
 * - Too many regions (ms_choose): whole velocity layers, the one that holds velocity MS_VEL first, then those furthest
 *   from the ones taken; then release regions, then round robins; one layer too big for the room: spread evenly over it
 *   (a note plays the nearest region when none holds it: synth.c ms_pick).
 * - A region's offset: its start in flash begins there (fm1-base cse_load_bg_from); release regions play when a key is
 *   let go, round robins take turns (synth.c). */
#include "sfz.c"                                  /* (the reader: in the unity build) */

#define MS_J0 (CS_NSLOT - CS_NLEAN)              /* the regions' first card number */
_Static_assert(CS_NLEAN == MS_NREG, "a lean card number a region (fm1.toml card_lean, tools/card_conf.py)");
_Static_assert(MS_J0 == CS_NTAB + SMP_NFROWS + 3, "the regions' numbers after the factory rows and the 909 cymbals");
#define MS_PATH 232u                             /* a region's path, with its 0 (its record: the path, its ms_reg_t) */
#define MS_REC 256u
#define MS_SEEN 256                              /* zones told apart while reading (past it, every one taken) */
#define MS_KEEP 4                                /* the start cache's sectors the regions leave the card samples past
                                                  * what they want (cse_samples_need: starts, slice starts) when the
                                                  * project plays any: a project's 32 slices had one sector when the
                                                  * regions took the rest, every hit late (2026-12-10) */
#define MS_LOOP_WHOLE 4                          /* a looped region whose sample takes this many sectors at most is
                                                  * kept whole in flash: its loop played from there (a short loop,
                                                  * a few hundred frames, was a card read at every pass: held chords
                                                  * ran dry and wavered, 2026-12-10) */
#define MS_FLOOR 8                               /* the regions' sectors however much the card samples want (a multi
                                                  * track never silent) */
#define MS_VEL 100                               /* the velocity whose layer stays when there are too many regions */
#define MS_INST_DIR CS_DIR "/INST"
#define MS_E_NOREG (-20)                         /* (ms_take) every region in use by other instruments */
typedef struct {
    ms_reg_t r;                                  /* (r.e and r.inst not kept) */
    char path[MS_REC - sizeof(ms_reg_t)];
} ms_rec_t;
_Static_assert(sizeof(ms_rec_t) == MS_REC, "a region's record");

static char ms_name[MS_NINST][SMP_NAME];         /* each instrument's name for the screen ("" none) */
static uint16_t ms_rec[MS_NREG];                 /* each region's record in its instrument's file */
static uint64_t ms_ok;                           /* the regions whose card numbers hold their files */
static int8_t ms_pend = -1;                      /* the region loading */
static uint8_t ms_fail[MS_NREG];                 /* its loads that ended without it */
_Static_assert(MS_NREG <= 64, "ms_ok: a bit a region");

static uint32_t ms_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
/* the name for the screen: the file's name without its folders and ".sfz" */
static void ms_short(const char *path, char *o)
{
    const char *b = path;
    for (const char *s = path; *s; s++)
        if (*s == '/')
            b = s + 1;
    uint32_t n = ms_len(b);
    if (n > 4 && b[n - 4] == '.')
        n -= 4;
    if (n > SMP_NAME - 1u)
        n = SMP_NAME - 1u;
    memcpy(o, b, n);
    o[n] = 0;
}
static int ms_rw(const char *path, uint32_t off, void *p, uint32_t n, int wr)   /* a record read or written: 0 */
{
    FIL f;
    UINT got = 0;
    if (f_open(&f, path, wr ? FA_WRITE | FA_OPEN_ALWAYS : FA_READ) != FR_OK)
        return 1;
    int bad = f_lseek(&f, off) != FR_OK || (wr ? f_write(&f, p, n, &got) : f_read(&f, p, n, &got)) != FR_OK || got != n;
    bad |= f_close(&f) != FR_OK;
    return bad;
}
static int ms_cmp_ci(const char *a, const char *b)   /* paths compared, case folded */
{
    for (;; a++, b++) {
        int x = *a, y = *b;
        x += x >= 'A' && x <= 'Z' ? 32 : 0;
        y += y >= 'A' && y <= 'Z' ? 32 : 0;
        if (x != y || !x)
            return x - y;
    }
}

/* ---- the list: fm1-base's instruments' list (cards.h cls_*: every .sfz under CS_SAMPLES, sorted by path, any number
 * of them, made and read on the card as the samples' list) ---- */
static void ms_scan(void)
{
    if (plat_sd_state() == 1)
        cls_scan();
}
void ms_list_done(void) { clib_rows_done(); }
/* the list's file i's whole path into path (MS_PATH): 0, or 1 */
static int ms_list_get(uint32_t i, char *path)
{
    clib_rec_t r;
    if (cls_get(i, &r) || ms_len(r.path) + sizeof CS_SAMPLES + 1u > MS_PATH)
        return 1;
    memcpy(path, CS_SAMPLES "/", sizeof CS_SAMPLES);
    memcpy(path + sizeof CS_SAMPLES, r.path, ms_len(r.path) + 1u);
    return 0;
}
uint32_t ms_count(void) { return cls_count(); }
/* the list's file i, from under the samples folder ("a/b.sfz"), in path (MS_PATH): its start there, or 0 */
static const char *ms_rel(uint32_t i, char *path)
{
    if (ms_list_get(i, path) || memcmp(path, CS_SAMPLES "/", sizeof CS_SAMPLES))
        return 0;
    return path + sizeof CS_SAMPLES;
}
/* a folder of the list for the browser (dir "" or "a/b/", as clib_rows): its rows in order, each a file (fold 0) or a
 * folder (1) at list place pos (a folder: its first file's). The count */
int ms_rows(const char *dir, uint32_t *pos, uint8_t *fold, int max) { return cls_rows(dir, pos, fold, max); }
/* the list's file i's folder, from under the samples folder ("" or "a/b/"), cut to max: 0, or 1 */
int ms_dir_of(uint32_t i, char *dir, uint32_t max)
{
    char path[MS_PATH];
    const char *r = ms_rel(i, path);
    uint32_t e = 0;
    if (!r)
        return 1;
    for (uint32_t k = 0; r[k]; k++)
        if (r[k] == '/')
            e = k + 1u;
    if (e >= max)
        return 1;
    memcpy(dir, r, e);
    dir[e] = 0;
    return 0;
}
/* row (i, fold) of dir: its name (a folder's without its "/", a file's without ".sfz"), cut to max with its 0: 0, or 1 */
int ms_row_name(const char *dir, uint32_t i, int fold, char *o, uint32_t max)
{
    if (cls_row_name(dir, i, fold, o, max))
        return 1;
    const uint32_t k = ms_len(o);
    if (!fold && k > 4 && o[k - 4] == '.')
        o[k - 4] = 0;
    return 0;
}
int ms_list_name(uint32_t i, char *o)
{
    char path[MS_PATH];
    if (ms_list_get(i, path))
        return 1;
    ms_short(path, o);
    return 0;
}

/* ---- the instruments ---- */
static const char *ms_tab(int slot)              /* a table's file: CUR, or PROJ1.. (slot from 0) */
{
    static char p[] = MS_INST_DIR "/PROJ16";
    static const char cur[] = MS_INST_DIR "/CUR";
    if (slot < 0)
        return cur;
    slot_num(p + sizeof MS_INST_DIR + 4u, slot);
    return p;
}
static const char *ms_regs(int in)               /* instrument in's regions (in from 1) */
{
    static char p[] = MS_INST_DIR "/R1";
    p[sizeof p - 2] = (char)('0' + in);
    return p;
}
static int ms_inst_path(int in, char *path)      /* instrument in's .sfz: 0, or 1 (none) */
{
    return in < 1 || in > MS_NINST || ms_rw(ms_tab(-1), (uint32_t)(in - 1) * MS_PATH, path, MS_PATH, 0) || !path[0];
}
const char *ms_inst_name(int v) { return v >= 1 && v <= MS_NINST && ms_name[v - 1][0] ? ms_name[v - 1] : "-"; }

/* the instruments the project's tracks use (a bit each, from bit 1): their E1 and its locks; but track `but`'s knob */
static uint32_t ms_used_but(int but)
{
    uint32_t m = 0;
    for (int t = 0; t < NTRK; t++)
        if (t != but && proj.trk[t].par[TP_ENGINE] == EG_MULTI)
            m |= 1u << proj.trk[t].par[TP_E1];
    for (int l = 0; l < NLANE; l++) {
        const lane_t *ln = &pats.lane[l];
        if (ln->used && ln->trk < NTRK && ln->param == TP_E1 && proj.trk[ln->trk].par[TP_ENGINE] == EG_MULTI)
            for (int i = 0; i < PAGE_STEPS; i++)
                m |= 1u << (ln->val[i] & 31u);
    }
    return m & (((1u << MS_NINST) - 1u) << 1);
}
static uint32_t ms_used_insts(void) { return ms_used_but(-1); }
/* region r silent and free (its card number left to base, freed when wanted) */
static void ms_free_reg(int r)
{
    const uint32_t f0 = plat_lock();
    synth_ms[r].e = 0;
    synth_ms[r].inst = 0;
    plat_unlock(f0);
    ms_ok &= ~(1ull << r);
    if (ms_pend == r)
        ms_pend = -1;
}
static void ms_free_inst(int in)
{
    for (int r = 0; r < MS_NREG; r++)
        if (synth_ms[r].inst == in)
            ms_free_reg(r);
}

/* reading a .sfz: its regions to the instrument's file, the first one's envelope and mod kept */
typedef struct {
    FIL f;
    uint16_t n;                                  /* regions written */
    int8_t sw;                                   /* the keyswitch kept (-1: the default's, or none) */
    uint8_t bad;
    uint16_t nseen;
    sfz_region_t first;
    uint32_t seen[MS_SEEN];                      /* the zones taken (keys and velocities): a layer of the same zone
                                                  * left out (mic mixes: the first in the file plays) */
} ms_rd_t;
static void ms_on_region(void *u, const sfz_region_t *g, const char *path)
{
    ms_rd_t *d = (ms_rd_t *)u;
    ms_rec_t rec;
    UINT w;
    /* (other keyswitches' regions left out, and those muted: a layer whose knob is down) */
    if (d->bad || (g->sw_last >= 0 && d->sw >= 0 && g->sw_last != d->sw) || g->volume <= -60.0f || g->amp <= 0.0f ||
        g->trigger == SFZ_TRIG_FIRST || g->trigger == SFZ_TRIG_LEGATO)
        return;
    if (g->sw_last >= 0 && d->sw < 0)
        d->sw = g->sw_last;                      /* (no default said: the first keyswitch's) */
    {
        const uint32_t z = (uint32_t)(g->lokey & 127u) | (uint32_t)(g->hikey & 127u) << 7 | (uint32_t)(g->lovel & 127u) << 14 |
                           (uint32_t)(g->hivel & 127u) << 21 | (uint32_t)(g->seq_pos & 7u) << 28 |
                           (uint32_t)(g->trigger == SFZ_TRIG_RELEASE) << 31;   /* (a round robin's turn, a release:
                                                  * zones of their own) */
        for (int i = 0; i < d->nseen; i++)
            if (d->seen[i] == z)
                return;
        if (d->nseen < MS_SEEN)
            d->seen[d->nseen++] = z;
    }
    if (ms_len(path) >= sizeof rec.path)
        return;
    memset(&rec, 0, sizeof rec);
    rec.r.lokey = g->lokey;
    rec.r.hikey = g->hikey;
    rec.r.lovel = g->lovel;
    rec.r.hivel = g->hivel;
    rec.r.root = g->root;
    rec.r.loop = g->loop;
    rec.r.vol = (int8_t)(g->volume < -60.0f ? -60 : g->volume > 12.0f ? 12 : (int)g->volume);
    rec.r.cents = g->cents;
    /* The card index stores a 16-bit offset. Larger offsets start at frame zero. */
    rec.r.offs = (uint16_t)(g->offset > 65535u ? 0u : g->offset);
    rec.r.seq_len = (uint8_t)(g->seq_len ? g->seq_len : 1u);
    rec.r.seq_pos = (uint8_t)(g->seq_pos ? g->seq_pos : 1u);
    rec.r.rel = g->trigger == SFZ_TRIG_RELEASE;
    rec.r.ls = g->ls;
    rec.r.le = g->le;
    memcpy(rec.path, path, ms_len(path) + 1u);
    if (!d->n || (d->first.trigger == SFZ_TRIG_RELEASE && g->trigger != SFZ_TRIG_RELEASE))
        d->first = *g;                           /* (the instrument's envelope: its first played region's) */
    if (f_write(&d->f, &rec, sizeof rec, &w) != FR_OK || w != sizeof rec)
        d->bad = 1;
    else
        d->n++;
    app_blit_gap();
}
/* a seconds value as an envelope knob (synth.c env_seconds: 1 ms .. 10 s over 0..127) */
static int ms_env_knob(float sec)
{
    if (sec <= 0.001f)
        return 0;
    const int v = (int)(fm_log2f(sec * 1000.0f) * (127.0f / 13.2877124f) + 0.5f);
    return v < 0 ? 0 : v > 127 ? 127 : v;
}
static uint8_t ms_k(float v) { return (uint8_t)(v < 0.0f ? 0 : v > 127.0f ? 127 : (int)(v + 0.5f)); }
static uint8_t ms_bip(float f) { return ms_k(64.0f + fm_clampf(f, -1.0f, 1.0f) * 63.0f); }   /* -1..1 about 64 */
static uint8_t ms_lfo_speed(float hz)            /* the LFO's free rate (efx_lfo_hz: 8..127 = 0.1 .. 30 Hz) */
{
    return ms_k(8.0f + fm_log2f(fm_maxf(hz, 0.1f) * 10.0f) * (119.0f / 8.22881869f));
}
/* the file's filter, its envelope, one LFO and pan on the track (the first region's: the instrument's); what it doesn't
 * say neutral, so the last sound's filter and LFO don't stay */
static void ms_track_sound(uint8_t *par, const sfz_region_t *g)
{
    if (g->fil != SFZ_FIL_NONE || g->cutoff >= 0.0f) {   /* (a cutoff alone: SFZ's default, a 2-pole low-pass) */
        const float hz = g->cutoff >= 0.0f ? g->cutoff : 20000.0f;
        par[TP_FTYPE] = g->fil == SFZ_FIL_LP24 ? FT_LP24 : g->fil == SFZ_FIL_HP ? FT_HP12 : g->fil == SFZ_FIL_BP ? FT_BP12
                                                                                                         : FT_LP12;
        par[TP_CUT] = ms_k(fm_log2f(fm_maxf(hz, 50.0f) * (1.0f / 50.0f)) * (127.0f / 8.64385619f));
        par[TP_RES] = ms_k(g->res * (127.0f / 24.0f));   /* (0 .. 24 dB over the knob) */
        par[TP_KTRK] = ms_k(g->fil_keytrack * 1.27f);    /* (100 cents a key: the knob's top) */
    } else {
        par[TP_FTYPE] = FT_DYNAMIC;                      /* (a synth track's "off") */
        par[TP_CUT] = 127;
        par[TP_RES] = 0;
        par[TP_KTRK] = 0;
    }
    par[TP_FENV] = ms_bip(g->fil_depth * (1.0f / 1200.0f) * (1.0f / 6.0f));   /* (64 = none; 6 octaves each way) */
    par[TP_FA] = (uint8_t)ms_env_knob(g->fil_a > 0.0f ? g->fil_a : 0.0f);
    par[TP_FD] = (uint8_t)ms_env_knob(g->fil_d > 0.0f ? g->fil_d : 0.0f);
    par[TP_FS] = (uint8_t)(g->fil_s < 0.0f || g->fil_s >= 100.0f ? 127 : (int)(g->fil_s * 1.27f + 0.5f));
    par[TP_FR] = (uint8_t)ms_env_knob(g->fil_r > 0.0f ? g->fil_r : 0.001f);
    if ((g->plfo_hz > 0.0f && g->plfo_depth != 0.0f) || (g->alfo_hz > 0.0f && g->alfo_depth != 0.0f)) {
        par[TP_LTYPE] = LT_WOBBLE;                       /* vibrato (100 % a semitone) and tremolo (100 % taken as 6 dB) */
        par[TP_LSPEED] = ms_lfo_speed(g->plfo_hz > 0.0f ? g->plfo_hz : g->alfo_hz);
        par[TP_LAMT] = ms_bip(g->plfo_hz > 0.0f ? g->plfo_depth * 0.01f : 0.0f);
        par[TP_LDEST] = ms_bip(g->alfo_hz > 0.0f ? g->alfo_depth * (1.0f / 6.0f) : 0.0f);
        par[TP_LX] = g->plfo_delay > 0.0f ? ms_k(63.0f - g->plfo_delay * 21.0f) : 64;   /* (a delay: faded in, 3 s at 0) */
        par[TP_LX2] = 0;                                 /* (sine) */
    } else if (g->flfo_hz > 0.0f && g->flfo_depth != 0.0f) {
        par[TP_LTYPE] = LT_WAVE;                         /* the cutoff (100 % the knob's 8.6 octaves) */
        par[TP_LSPEED] = ms_lfo_speed(g->flfo_hz);
        par[TP_LAMT] = ms_bip(g->flfo_depth * (1.0f / 1200.0f) * (1.0f / 8.64385619f));
        par[TP_LDEST] = LD_FILTER;
        par[TP_LX] = 0;
        par[TP_LX2] = 1;                                 /* (sine) */
    } else
        par[TP_LTYPE] = LT_OFF;
    par[TP_PAN] = ms_bip(g->pan * 0.01f);
}
/* the regions instrument in's file holds (nrec), chosen up to `room`: their records' places in sel; how many. All when
 * they fit; else whole velocity layers of the played regions (not releases, a round robin's first turn): the one that
 * holds MS_VEL first with its own release regions, then the one furthest from those taken that fits, and so on; then
 * the other layers' release regions, then their round robins' other turns, while there is room. The first layer bigger than the room: spread
 * evenly over it */
#define MS_NLAY 16
static int ms_choose(int in, int nrec, uint16_t *sel, int room)
{
    ms_rec_t rec;
    FIL f;
    UINT w;
    uint8_t lo[MS_NLAY], hi[MS_NLAY];
    uint16_t cnt[MS_NLAY];
    uint32_t took = 0;                           /* (the layers taken: a bit each) */
    int nl = 0, k = 0, left = room, base = -1;
    if (nrec <= room) {
        for (int i = 0; i < nrec; i++)
            sel[i] = (uint16_t)i;
        return nrec;
    }
    if (f_open(&f, ms_regs(in), FA_READ) != FR_OK)
        return 0;
    for (int i = 0; i < nrec && f_read(&f, &rec, sizeof rec, &w) == FR_OK && w == sizeof rec; i++) {
        if (rec.r.rel || rec.r.seq_pos > 1)
            continue;
        int l = 0;
        while (l < nl && !(lo[l] == rec.r.lovel && hi[l] == rec.r.hivel))
            l++;
        if (l == nl && nl < MS_NLAY) {
            lo[nl] = rec.r.lovel;
            hi[nl] = rec.r.hivel;
            cnt[nl++] = 0;
        }
        if (l < nl)
            cnt[l]++;
    }
    for (int l = 0; l < nl; l++)                 /* (the layer of MS_VEL; else the biggest) */
        if (base < 0 || (lo[l] <= MS_VEL && hi[l] >= MS_VEL) > (lo[base] <= MS_VEL && hi[base] >= MS_VEL) ||
            ((lo[l] <= MS_VEL && hi[l] >= MS_VEL) == (lo[base] <= MS_VEL && hi[base] >= MS_VEL) && cnt[l] > cnt[base]))
            base = l;
    if (base < 0) {
        f_close(&f);
        return 0;
    }
    if (cnt[base] > room) {                      /* (one layer, spread over the room) */
        int t = 0;
        f_lseek(&f, 0);
        for (int i = 0; i < nrec && k < room && f_read(&f, &rec, sizeof rec, &w) == FR_OK && w == sizeof rec; i++) {
            if (rec.r.rel || rec.r.seq_pos > 1 || rec.r.lovel != lo[base] || rec.r.hivel != hi[base])
                continue;
            if (t == (int)((uint32_t)k * cnt[base] / (uint32_t)room))
                sel[k++] = (uint16_t)i;
            t++;
        }
        f_close(&f);
        return k;
    }
    took = 1u << base;
    left -= cnt[base];
    {   /* (its own release regions kept with it: a key let go sounds; the other layers after) */
        int nrb = 0;
        f_lseek(&f, 0);
        for (int i = 0; i < nrec && f_read(&f, &rec, sizeof rec, &w) == FR_OK && w == sizeof rec; i++)
            nrb += rec.r.rel && rec.r.lovel <= hi[base] && rec.r.hivel >= lo[base];
        left -= nrb < left ? nrb : left;
    }
    for (;;) {                                   /* (then the layer furthest from those taken, that fits) */
        int best = -1, bd = -1;
        for (int l = 0; l < nl; l++) {
            if (took >> l & 1u || cnt[l] > left)
                continue;
            int d = 255;
            for (int m = 0; m < nl; m++)
                if (took >> m & 1u) {
                    const int dm = (lo[l] + hi[l]) / 2 - (lo[m] + hi[m]) / 2;
                    d = (dm < 0 ? -dm : dm) < d ? (dm < 0 ? -dm : dm) : d;
                }
            if (d > bd) {
                bd = d;
                best = l;
            }
        }
        if (best < 0)
            break;
        took |= 1u << best;
        left -= cnt[best];
    }
    for (int pass = 0; pass < 4; pass++) {       /* the layers' played regions; the first layer's releases, the others';
                                                  * their other turns */
        const uint32_t ls = pass == 1 ? 1u << base : took;
        f_lseek(&f, 0);
        for (int i = 0; i < nrec && k < room && f_read(&f, &rec, sizeof rec, &w) == FR_OK && w == sizeof rec; i++) {
            const int isrel = pass == 1 || pass == 2;
            if ((pass == 0) != (!rec.r.rel && rec.r.seq_pos <= 1) || (isrel && !rec.r.rel) ||
                (pass == 3 && (rec.r.rel || rec.r.seq_pos <= 1)))
                continue;
            int l = 0, in_l = 0;
            for (; l < nl; l++)                  /* (a release's velocities: a layer taken that they overlap) */
                if (ls >> l & 1u && (isrel ? rec.r.lovel <= hi[l] && rec.r.hivel >= lo[l]
                                           : lo[l] == rec.r.lovel && hi[l] == rec.r.hivel))
                    in_l = 1;
            if (pass == 2 && rec.r.lovel <= hi[base] && rec.r.hivel >= lo[base])
                in_l = 0;                        /* (taken in pass 1) */
            if (in_l)
                sel[k++] = (uint16_t)i;
        }
    }
    f_close(&f);
    return k;
}
/* instrument in read from its .sfz: its regions to its file (ms_nrec of them), its name, its mod. trk >= 0: the track
 * that picked it gets the file's envelope. Its regions are taken by ms_balance. 0, or CS_E_IO (unreadable) */
static uint16_t ms_nrec[MS_NINST];               /* each instrument's regions in its file (0: none, or not read) */
int ms_inst_regions(int in) { return in >= 1 && in <= MS_NINST ? ms_nrec[in - 1] : 0; }   /* (the Engine page's) */
static int ms_build(int in, int trk)
{
    char path[MS_PATH];
    ms_rd_t rd;
    sfz_t sp, *p = &sp;                          /* (1.5 KB of the main loop's stack while it reads) */
    FIL f;
    UINT got;
    ms_nrec[in - 1] = 0;
    if (ms_inst_path(in, path))
        return CS_E_IO;
    ms_short(path, ms_name[in - 1]);
    f_mkdir(MS_INST_DIR);
    if (f_open(&f, path, FA_READ) != FR_OK)
        return CS_E_IO;
    if (f_open(&rd.f, ms_regs(in), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        f_close(&f);
        return CS_E_IO;
    }
    rd.n = 0;
    rd.bad = 0;
    rd.nseen = 0;
    {
        uint8_t blk[256];
        sfz_begin(p, path, ms_on_region, &rd);
        rd.sw = p->sw_default;
        while (f_read(&f, blk, sizeof blk, &got) == FR_OK && got) {
            if (rd.sw < 0)
                rd.sw = p->sw_default;
            sfz_feed(p, (const char *)blk, got);
            app_blit_gap();
        }
        sfz_end(p);
    }
    f_close(&f);
    f_close(&rd.f);
    if (rd.bad || !rd.n)
        return rd.bad ? CS_E_IO : 0;
    ms_nrec[in - 1] = rd.n;
    {
        const uint32_t f0 = plat_lock();
        ms_inst_t *m = &synth_ms_inst[in - 1];
        m->amp = (int16_t)rd.first.amp;
        m->cc1_amp = (int16_t)rd.first.cc1_amp;
        m->cc1_pitch = (int16_t)rd.first.cc1_pitch;
        m->cc1_cut = (int16_t)rd.first.cc1_cut;
        m->veltrack = (int16_t)rd.first.veltrack;
        plat_unlock(f0);
    }
    if (trk >= 0) {                              /* (the file's amp envelope; what it doesn't say, SFZ's defaults:
                                                  * attack 0, decay 0, sustain 100 %, release 1 ms) */
        uint8_t *par = proj.trk[trk].par;
        const float a = rd.first.amp_a, d = rd.first.amp_d, su = rd.first.amp_s, re = rd.first.amp_r;
        par[TP_A] = (uint8_t)ms_env_knob(a > 0.0f ? a : 0.0f);
        par[TP_D] = (uint8_t)ms_env_knob(d > 0.0f ? d : 0.0f);
        par[TP_S] = (uint8_t)(su < 0.0f || su >= 100.0f ? 127 : (int)(su * 1.27f + 0.5f));
        par[TP_R] = (uint8_t)ms_env_knob(re > 0.0f ? re : 0.001f);
        ms_track_sound(par, &rd.first);
        for (int q = TP_A; q <= TP_LX2; q++)
            engine_set(trk, q, par[q]);
        engine_set(trk, TP_PAN, par[TP_PAN]);
    }
    return 0;
}
/* region r given record rec of instrument in, from the record's place at in its file: its file kept when r's number
 * holds it already (at the same start) */
static void ms_put(int r, int in, uint16_t at, ms_rec_t *rec)
{
    const char *held = cse_path(MS_J0 + r);
    const cs_ent_t *he = cse_ent(MS_J0 + r);
    const int same = held && he && cse_ready(MS_J0 + r) && !ms_cmp_ci(held, rec->path) &&
                     he->h0u == (rec->r.offs / CS_H0_UNIT(&he->src) > 255u ? 255u : rec->r.offs / CS_H0_UNIT(&he->src));
    rec->r.e = same ? he : 0;
    rec->r.inst = (uint8_t)in;
    const uint32_t f0 = plat_lock();
    synth_ms[r] = rec->r;
    plat_unlock(f0);
    ms_rec[r] = at;
    ms_fail[r] = 0;
    if (same)
        ms_ok |= 1ull << r;
    else
        ms_ok &= ~(1ull << r);
    if (ms_pend == r && !same)
        ms_pend = -1;
}
/* the regions shared by the instruments the project uses (and `also`, a bit each from bit 1): as many as the regions
 * and the flash's room hold, each instrument an equal share, the share an instrument doesn't need the others'
 * (ms_choose picks within each share). A region chosen again stays where it is (a note playing it plays on); the
 * others' given up. The instruments not in use give theirs up. 0, or CLIB_E_FULL: `also` got none */
static int ms_last_samples, ms_last_most, ms_last_budget;   /* (measuring: the last share's numbers) */
/* a record of instrument in's file read through one file kept open while a share is made (each open walks CS_DIR's
 * folders: a share of 48 regions held the main loop ~0.2 s, a note's start late, 2026-12-10); in 0 closes it */
typedef struct { FIL f; int in; } ms_rf_t;      /* (ms_balance's, on its stack: in 0 none open) */
static int ms_recf(ms_rf_t *c, int in, uint32_t i, ms_rec_t *rec)
{
    UINT got;
    if (c->in && c->in != in) {
        f_close(&c->f);
        c->in = 0;
    }
    if (!in)
        return 0;
    if (!c->in) {
        if (f_open(&c->f, ms_regs(in), FA_READ) != FR_OK)
            return 1;
        c->in = in;
    }
    return f_lseek(&c->f, (FSIZE_t)i * MS_REC) != FR_OK || f_read(&c->f, rec, sizeof *rec, &got) != FR_OK ||
           got != sizeof *rec;
}
static int ms_balance(uint32_t also)
{
    const uint32_t used = ms_used_insts() | also;
    uint16_t sel[MS_NREG];
    uint8_t own[MS_NREG], q[MS_NINST + 1] = {0};
    ms_rf_t rf = {.in = 0};
    int ns = 0, nu = 0, budget = MS_NREG, held = 0;
    for (int r = 0; r < MS_NREG; r++)            /* (the flash's room: free sectors, and each region's own start) */
        held += cse_ent(MS_J0 + r) != 0;
    int samples;                                 /* (what the card samples the project plays besides want kept: their
                                                  * starts and slice starts whole, and a little over) */
    {
        uint32_t m[(CS_NSLOT + 31) / 32] = {0};
        app_card_used(m);
        for (int j = MS_J0; j < CS_NSLOT; j++)
            m[j >> 5] &= ~(1u << (j & 31));
        samples = cse_samples_need(m);
        samples += samples ? MS_KEEP : 0;
    }
    const int most = cse_sectors() - samples < MS_FLOOR ? MS_FLOOR : cse_sectors() - samples;   /* (never more than
                                                  * the cache less their share; never less than MS_FLOOR) */
    {
        int need = 0;
        for (int in = 1; in <= MS_NINST; in++)
            need += (used >> in & 1u) ? ms_nrec[in - 1] : 0;
        int flash = cse_free_sectors() + held;
        if (flash < need && flash < budget && csm_give_up_all())   /* (too little: the copies at lower rates go first) */
            flash = cse_free_sectors() + held;
        if (flash > most)
            flash = most;
        if (flash < budget)
            budget = flash > 0 ? flash : 0;
    }
    ms_last_samples = samples;
    ms_last_most = most;
    ms_last_budget = budget;
    for (int in = 1; in <= MS_NINST; in++)
        nu += (used >> in & 1u) && ms_nrec[in - 1];
    for (int left = nu; left > 0; left--) {      /* the shares: the smallest need first, each up to an equal part */
        int pick = -1;
        for (int in = 1; in <= MS_NINST; in++)
            if ((used >> in & 1u) && ms_nrec[in - 1] && !q[in] && (pick < 0 || ms_nrec[in - 1] < ms_nrec[pick - 1]))
                pick = in;
        const int part = budget / left, n = ms_nrec[pick - 1] < part ? ms_nrec[pick - 1] : part;
        q[pick] = (uint8_t)(n > 0 ? n : 0);
        budget -= q[pick];
        if (!q[pick])
            q[pick] = 0xFF;                      /* (none: marked as done) */
    }
    for (int in = 1; in <= MS_NINST; in++) {
        if (!(used >> in & 1u) || !ms_nrec[in - 1] || q[in] == 0xFF)
            continue;
        const int k = ms_choose(in, ms_nrec[in - 1], sel + ns, q[in] < MS_NREG - ns ? q[in] : MS_NREG - ns);
        for (int i = 0; i < k; i++)
            own[ns + i] = (uint8_t)in;
        ns += k;
    }
    for (int r = 0; r < MS_NREG; r++) {          /* those chosen again kept; the rest given up */
        const uint8_t in = synth_ms[r].inst;
        int keep = -1;
        for (int i = 0; in && i < ns && keep < 0; i++)
            if (own[i] == in && sel[i] == ms_rec[r])
                keep = i;
        if (keep < 0) {
            if (in)
                ms_free_reg(r);
            continue;
        }
        ms_rec_t rec;                            /* (its record read again: the file may have changed) */
        if (ms_recf(&rf, in, sel[keep], &rec))
            ms_free_reg(r);
        else
            ms_put(r, in, sel[keep], &rec);
        own[keep] = 0;
    }
    int got_also = 0;
    for (int i = 0; i < ns; i++) {               /* the rest placed: in a free region holding its file, else one holding
                                                  * none, else any free one */
        if (!own[i])
            continue;
        ms_rec_t rec;
        if (ms_recf(&rf, own[i], sel[i], &rec))
            continue;
        int r = -1;
        for (int pass = 0; pass < 3 && r < 0; pass++)
            for (int j = 0; j < MS_NREG && r < 0; j++) {
                if (synth_ms[j].inst)
                    continue;
                const char *hp = cse_path(MS_J0 + j);
                if (pass == 2 || (pass == 0 && hp && !ms_cmp_ci(hp, rec.path)) || (pass == 1 && !cse_ent(MS_J0 + j)))
                    r = j;
            }
        if (r < 0)
            break;
        ms_put(r, own[i], sel[i], &rec);
    }
    {   /* the regions' flash no more than their cap: the starts of regions given up dropped, so the card samples get
         * theirs (kept otherwise, for an instrument picked again) */
        int have = 0;                            /* (the regions placed, loaded or to come, and the starts kept of
                                                  * regions given up: those dropped till all fit the cap) */
        for (int r = 0; r < MS_NREG; r++)
            have += synth_ms[r].inst != 0 || cse_ent(MS_J0 + r) != 0;
        for (int r = 0; r < MS_NREG && have > (most > 0 ? most : 0); r++)
            if (!synth_ms[r].inst && cse_ent(MS_J0 + r)) {
                cse_clear(MS_J0 + r);
                have--;
            }
    }
    ms_recf(&rf, 0, 0, 0);                       /* (its file closed) */
    for (int r = 0; r < MS_NREG; r++)
        got_also |= synth_ms[r].inst && (also >> synth_ms[r].inst & 1u);
    return also && !got_also ? CLIB_E_FULL : 0;
}

/* ---- picking: the list's file i as an instrument of the project ---- */
/* its value (1..MS_NINST), or < 0 (CS_E_IO, CLIB_E_FULL: every instrument in use, MS_E_NOREG: every region) */
int ms_take(uint32_t i, int trk)
{
    char path[MS_PATH], have[MS_PATH];
    const uint32_t used = ms_used_but(trk);      /* (the track's own: given up for the new one, unless another uses it) */
    int in = -1, rc;
    if (ms_list_get(i, path))
        return CS_E_IO;
    for (int k = 1; k <= MS_NINST; k++)          /* (one holding it already: read again, its envelope on the track) */
        if (!ms_inst_path(k, have) && !ms_cmp_ci(have, path)) {
            if ((rc = ms_build(k, trk)) < 0)
                return rc;
            return ms_balance(1u << k) ? MS_E_NOREG : k;
        }
    for (int k = 1; k <= MS_NINST && in < 0; k++)
        if (!(used >> k & 1u))
            in = k;
    if (in < 0)
        return CLIB_E_FULL;
    for (int k = 1; k <= MS_NINST; k++)          /* (the regions of instruments no track uses: free for this one) */
        if (!(used >> k & 1u))
            ms_free_inst(k);
    f_mkdir(MS_INST_DIR);
    if (ms_rw(ms_tab(-1), (uint32_t)(in - 1) * MS_PATH, path, MS_PATH, 1))
        return CS_E_IO;
    if ((rc = ms_build(in, trk)) < 0)
        return rc;
    return ms_balance(1u << in) ? MS_E_NOREG : in;   /* (the regions shared again, this one's share among them) */
}
/* the knob's place for value v: 0 none, then the list from 1 (an instrument not in the list: none) */
uint32_t ms_pos(int v)
{
    char path[MS_PATH];
    if (ms_inst_path(v, path))
        return 0;
    if (memcmp(path, CS_SAMPLES "/", sizeof CS_SAMPLES))
        return 0;
    const int i = cls_find(path + sizeof CS_SAMPLES);   /* (a search of the sorted list, not a walk through it) */
    return i < 0 ? 0 : (uint32_t)i + 1u;
}

/* ---- the card numbers (lcard.c's base callbacks) ---- */
static void ms_card_slot(int j)                  /* (app_card_slot) region j - MS_J0's entry changed */
{
    const int r = j - MS_J0;
    const cs_ent_t *e = cse_ent(j);
    const uint32_t f0 = plat_lock();
    synth_ms[r].e = (ms_ok >> r & 1u) && e && cse_plays(j) && cse_ready(j) ? e : 0;
    plat_unlock(f0);
}
static void ms_card_used(uint32_t *m)            /* (app_card_used) the regions of instruments in use */
{
    const uint32_t used = ms_used_insts();
    for (int r = 0; r < MS_NREG; r++)
        if (synth_ms[r].inst && (used >> synth_ms[r].inst & 1u)) {
            const int j = MS_J0 + r;
            m[j >> 5] |= 1u << (j & 31);
        }
}
/* (the main loop, every pass) a region of an instrument in use without its file: loaded, one at a time; `start` 0: the
 * last one's end noted, none begun */
static void ms_tick(int start)
{
    ms_rec_t rec;
    if (plat_sd_state() != 1 || (!CS_BG && cs_streaming()))
        return;
    {   /* (once a second: the card samples the project plays besides changed, their share of the flash with them: the
         * regions shared again) */
        static uint32_t sig, at;
        const uint32_t now = plat_ms();
        if (now - at >= 1000u && ms_pend < 0 && !cs_streaming()) {   /* (not while card notes sound: a share
                                                  * reads the card; the regions catch up once they stop) */
            uint32_t m[(CS_NSLOT + 31) / 32] = {0}, h = 2166136261u;
            at = now;
            app_card_used(m);
            for (int j = 0; j < MS_J0; j++)
                h = (h ^ (m[j >> 5] >> (j & 31) & 1u) ^ (uint32_t)j << 1) * 16777619u;
            if (sig && h != sig && ms_used_insts())
                ms_balance(0);
            sig = h;
        }
    }
    if (ms_pend >= 0) {
        const int j = MS_J0 + ms_pend;
        if (cse_loading(j))
            return;
        if (cse_ent(j) && !cse_load_rc())
            ms_ok |= 1ull << ms_pend;
        else {
            int r2 = 0;                          /* (no room: a region given up gives its start back, and it's tried
                                                  * again; else a try more) */
            while (r2 < MS_NREG && (synth_ms[r2].inst || !cse_ent(MS_J0 + r2)))
                r2++;
            uint32_t um[(CS_NSLOT + 31) / 32] = {0};
            if (cse_load_rc() == CSE_E_FULL && r2 < MS_NREG)
                cse_clear(MS_J0 + r2);
            else if (cse_load_rc() == CSE_E_FULL && (app_card_used(um), cse_make_room(um)))
                ;                                /* (the samples' copies and slice starts the project doesn't use gave
                                                  * room: tried again; a region stuck at "0 of 1", 2026-12-10) */
            else
                ms_fail[ms_pend]++;
        }
        ms_card_slot(j);
        ms_pend = -1;
    }
    if (!start || cse_loading(-1))
        return;
    int want = 0;                                /* (nothing to load: the tracks not looked at, every pass) */
    for (int r = 0; r < MS_NREG && !want; r++)
        want = synth_ms[r].inst && !(ms_ok >> r & 1u) && ms_fail[r] < 3u;
    if (!want)
        return;
    const uint32_t used = ms_used_insts();
    for (int r = 0; r < MS_NREG; r++) {
        const uint8_t in = synth_ms[r].inst;
        if (!in || !(used >> in & 1u) || (ms_ok >> r & 1u) || ms_fail[r] >= 3u)
            continue;
        if (ms_rw(ms_regs(in), (uint32_t)ms_rec[r] * MS_REC, &rec, sizeof rec, 0)) {
            ms_fail[r] = 3;
            continue;
        }
        if (cse_load_bg_from(MS_J0 + r, rec.path, rec.r.offs, rec.r.loop ? MS_LOOP_WHOLE : 0) == 0) {
            ms_pend = (int8_t)r;
            return;
        }
        ms_fail[r]++;
    }
}
/* every instrument the project uses made again from its file (a project opened, the card in) */
static void ms_rebuild(void)
{
    const uint32_t used = ms_used_insts();
    for (int in = 1; in <= MS_NINST; in++) {
        char path[MS_PATH];
        ms_name[in - 1][0] = 0;
        if (!ms_inst_path(in, path))
            ms_short(path, ms_name[in - 1]);
        if (used >> in & 1u)
            ms_build(in, -1);
        else {
            ms_nrec[in - 1] = 0;
            ms_free_inst(in);
        }
    }
    ms_balance(0);
}
/* table src copied to dst (src missing: dst emptied) */
static void ms_copy(const char *src, const char *dst)
{
    char path[MS_PATH];
    f_mkdir(MS_INST_DIR);
    f_unlink(dst);
    for (uint32_t i = 0; i < MS_NINST; i++)
        if (!ms_rw(src, i * MS_PATH, path, MS_PATH, 0) && ms_rw(dst, i * MS_PATH, path, MS_PATH, 1))
            break;
}
/* a project opened (slot from 0; -1 a new one: the instruments as they are) */
static void ms_project(int slot)
{
    if (plat_sd_state() != 1)
        return;
    if (slot >= 0)
        ms_copy(ms_tab(slot), ms_tab(-1));
    ms_rebuild();
}
static void ms_saved(int slot)                   /* a project saved in slot: its instruments' table kept */
{
    if (plat_sd_state() == 1)
        ms_copy(ms_tab(-1), ms_tab(slot));
}
#if LOOM_DIAG
/* (measuring, card_stat regions) the regions placed, loaded, failed (a load given up 3 times), the instruments' counts in
 * their files, the last share's numbers: the card samples' want, the regions' most, their budget */
int ms_debug(uint32_t *o)
{
    int k = 0, placed = 0, failed = 0;
    for (int r = 0; r < MS_NREG; r++) {
        placed += synth_ms[r].inst != 0;
        failed += synth_ms[r].inst && ms_fail[r] >= 3u;
    }
    o[k++] = (uint32_t)placed;
    o[k++] = (uint32_t)__builtin_popcountll(ms_ok);
    o[k++] = (uint32_t)failed;
    o[k++] = (uint32_t)ms_last_samples;
    o[k++] = (uint32_t)ms_last_most;
    o[k++] = (uint32_t)ms_last_budget;
    o[k++] = (uint32_t)(ms_pend + 1);
    o[k++] = (uint32_t)cse_loading(-1);
    for (int in = 1; in <= MS_NINST; in++)
        o[k++] = ms_nrec[in - 1];
    return k;
}
#endif
