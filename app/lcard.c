/* SPDX-License-Identifier: MPL-2.0 */
/* The card build's samples: fm1-base's card samples (base/lib/cards, docs/CARD-SAMPLES.md) as LOOM-8's. A number below
 * CS_NTAB is a user slot: the sample knob's value smp_factory() + j; the numbers after it (fm1.toml card_fixed) are
 * the factory rows, files CS_DIR/FACTORY/<name>.wav (tools/factory_files.py), loaded while the project uses them
 * (lcard_fixed). Base keeps which file each number holds and its start in
 * the user bank's flash windows; here, what a number means to the tracks: which numbers the project uses (its tracks'
 * sample knobs and their locks), where its notes start (slice tracks, kit keys), its smp_t for the voices, and the
 * project's table (PROJ1..3) and the presets' and kits' kept samples. Part of the app's unity build (app.c). */

/* the bank's windows: the start store's flash */
void lcard_init(void)
{
    static const cs_win_t w[2] = {{SMP_REG0, SMP_REG0_SIZE / 4096u}, {SMP_REG1, SMP_REG1_SIZE / 4096u}};
    cse_init(w, 2, loom_io_buf, smp_cs, NCS);
    cse_scan();
}

/* number j as base has it, for the voices (silent while its file is not on the card, its name kept) */
void app_card_slot(int j)
{
    const cs_ent_t *e = cse_ent(j);
    const cs_chunks_t *c = cse_chunks(j);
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
    t.n = cse_plays(j) && cse_ready(j) ? e->src.frames : 0u;   /* (a long file not packed yet: silent, "preparing",
                                                                 * till its packed copy is in use: cse_ready) */
    t.split = t.n;
    if (e->src.le != CS_NO_LOOP) {
        t.ls = e->src.ls;
        t.le = e->src.le;
    }
    t.rate = (uint16_t)e->src.rate;
    t.root = e->root;
    t.ncut = e->src.ncut;                         /* (its cue markers: the sample's own slices, smp_card_cuts) */
    t.adp = (const uint8_t *)c;
    memcpy(t.name, e->name, SMP_NAME);
    t.name[SMP_NAME - 1] = 0;
    f0 = plat_lock();
    smp_card_put(j, &t);
    plat_unlock(f0);
}

/* the 909 cymbals (tools/factory_files.py CYMBALS: 9hh.csp, 9ride.csp, 9crash.csp): three numbers after the factory
 * rows that no sample knob reaches, loaded while a kit has a 909 cymbal model, kept whole in the flash (packed: 62 KB
 * the three) and played in place by dsp/d909.c */
#define LC_909 (CS_NTAB + SMP_NFROWS)
#define LC_N909 3
_Static_assert(CS_NTAB == SMP_NUSER && CS_NFIX == SMP_NFROWS + LC_N909,
               "the card's numbers: the user slots, the factory rows, the 909 cymbals");
static int lc_num(int v) { return v < smp_factory() ? CS_NTAB + v : v - smp_factory(); }   /* a sample value's number */
static int lc_val(int j) { return j >= CS_NTAB ? j - CS_NTAB : smp_factory() + j; }      /* ... and back */
static void used_bit(uint32_t *m, int v)
{
    const int j = lc_num(v);
    if (j >= 0 && j < CS_NSLOT)
        m[j >> 5] |= 1u << (j & 31);
}
/* the 909 cymbal s's packed samples kept whole in the flash and its length, 0 while not (d909.c d909_card_get) */
static const uint8_t *lcard_909(int s, uint32_t *n)
{
    const cs_ent_t *e = s >= 0 && s < LC_N909 ? cse_ent(LC_909 + s) : 0;
    if (!e || e->src.fmt != CS_DD4 || e->src.ch != 1 || e->head_n < e->src.frames) {
        *n = 0;
        return 0;
    }
    *n = e->src.frames;
    return (const uint8_t *)cs_ent_head(e);
}
static uint32_t lc_tried;                         /* the factory rows tried since they came into use (a missing file
                                                   * not tried again every tick) */
/* the 909 cymbals there, or not tried yet (loaded once no card sample plays): 0 once a file was missing (ui.c) */
static int lcard_909_ok(void)
{
    for (int s = 0; s < LC_N909; s++)
        if ((lc_tried >> (SMP_NFROWS + s) & 1u) && !cse_ent(LC_909 + s) && !cse_loading(LC_909 + s))
            return 0;
    return 1;
}
/* the sequencer running: a card sample may start any moment (base's store then never blocks the main loop) */
int app_card_soon(void) { return seq.playing; }
/* the numbers the project uses: its tracks' sample knobs and their locks, and the 909 cymbals its kits play */
void app_card_used(uint32_t *m)
{
    for (int t = 0; t < NTRK; t++)
        for (int p = 0; p < NTP; p++)
            if (tp_info_par(p, proj.trk[t].par)->kind == PK_SAMPLE)
                used_bit(m, proj.trk[t].par[p]);
    for (int t = 0; t < NTRK; t++)
        if (proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE)
            for (int k = 0; k < NDRUM; k++) {
                const int md = proj.trk[t].par[TP_DRUM(k, DP_MODEL)];
                const int c = md == DM_909CH || md == DM_909OH ? 0 : md == DM_909RIDE ? 1 : md == DM_909CRASH ? 2 : -1;
                if (c >= 0)
                    m[(LC_909 + c) >> 5] |= 1u << ((LC_909 + c) & 31);
            }
    for (int l = 0; l < NLANE; l++) {
        const lane_t *ln = &pats.lane[l];
        if (ln->used && ln->trk < NTRK && ln->param < NTP && tp_info_par(ln->param, proj.trk[ln->trk].par)->kind == PK_SAMPLE)
            for (int i = 0; i < PAGE_STEPS; i++)
                used_bit(m, ln->val[i]);
    }
}

/* where notes start in number j's sample: the slice tracks playing it, and the kits' keys playing it forward from
 * their start knob (as drumline_hit's start, without its random) */
int app_card_cuts(int j, uint32_t *a, int max)
{
    const smp_t *sm = j < LC_909 ? smp_get(lc_val(j)) : 0;
    int na = 0;
    if (!sm || !SMP_CARD(sm))
        return 0;
    for (int t = 0; t < NTRK; t++) {
        const uint8_t *p = proj.trk[t].par;
        if (p[TP_ENGINE] != EG_SLICE || p[TP_E1] != lc_val(j))
            continue;
        const uint8_t *own = synth_cuts[t];
        smp_pts_t pt = {0, 0};
        int ns = sl_count(p[TP_E2]);
        if (p[TP_E2] == SL_CUSTOM) {
            pt = smp_pts(sm, own, smp_from(sm, own));
            ns = sl_slices(pt, SL_CUSTOM);
        }
        for (int k = 0; k < ns && na < max; k++)
            a[na++] = smp_cut_at(pt, sm->n, ns, k);
    }
    for (int t = 0; t < NTRK; t++) {             /* the sample engine's start knob (synth.c smp_prep: its region from
                                                  * start x length; reversed, back from the region's end), the knob as
                                                  * set (a lock on it moves the start: from the card then) */
        const uint8_t *p = proj.trk[t].par;
        if (p[TP_ENGINE] != EG_SAMPLE || p[TP_E1] != lc_val(j) || na >= max)
            continue;
        const float n = (float)sm->n, s0 = fm_floorf(fm_minf((float)p[TP_E2] * (1.0f / 127.0f), 0.99f) * n);
        if (p[TP_E4] == SM_REVERSE) {
            const float s1 = fm_minf(s0 + fm_maxf(fm_floorf((float)p[TP_E3] * (1.0f / 127.0f) * (n - s0) + 0.5f), 32.0f), n),
                        back = (float)sm->rate * 0.08f - 64.0f;   /* (a start's length, 80 ms, before the end, less two
                                                  * of its 32-frame steps: its start is rounded down to one, and it must
                                                  * reach the end, 2026-12-08) */
            a[na++] = (uint32_t)(s1 > back ? s1 - back : 0.0f);
        } else if (s0 > 0.0f)
            a[na++] = (uint32_t)s0;
    }
    for (int t = 0; t < NTRK; t++) {
        const uint8_t *p = proj.trk[t].par;
        if (p[TP_ENGINE] != EG_DRUMLINE)
            continue;
        for (int k = 0; k < NDRUM && na < max; k++)
            if (p[TP_DRUM(k, DP_MODEL)] == DM_SAMPLE && p[TP_DRUM(k, DP_K1)] == lc_val(j) &&
                !(p[TP_DRUM(k, DP_K4)] & 1u)) {
                const float k3 = fm_minf((float)p[TP_DRUM(k, DP_K3)] * (1.0f / 127.0f), 0.99f);
                a[na++] = (uint32_t)(int32_t)(k3 * (float)sm->n);
            }
    }
    return na;
}

/* a card sample's outline for the pictures when its copies are not in the flash (no room for them: the outline is
 * kept with them, cs_mips_outline): read once from the half copy's file on the card, which holds it at CS_OL_AT
 * (card.h), and kept in RAM for one sample; 0 while there is none (the picture then shows its start alone).
 * Main loop only (the pages): one 480-byte read when another sample is asked for */
static struct { int16_t j; uint32_t seq; uint8_t ok; int8_t ol[2 * CS_OL_N]; } lc_ol = {-1, 0, 0, {0}};
const int8_t *lcard_outline(int j)
{
    const cs_ent_t *e = j >= 0 && j < CS_NSLOT ? cse_slot[j] : 0;
    char p[64];
    FIL f;
    UINT got = 0;
    if (!e)
        return 0;
    if (lc_ol.j == j && lc_ol.seq == e->seq)
        return lc_ol.ok ? lc_ol.ol : 0;
    lc_ol.j = (int16_t)j;
    lc_ol.seq = e->seq;
    lc_ol.ok = 0;
    if (plat_sd_state() == 1 && !pack_path(e->path, CSP_HALF, p) && f_open(&f, p, FA_READ) == FR_OK) {
        lc_ol.ok = f_lseek(&f, CS_OL_AT) == FR_OK && f_read(&f, lc_ol.ol, sizeof lc_ol.ol, &got) == FR_OK &&
                   got == sizeof lc_ol.ol;
        f_close(&f);
    }
    return lc_ol.ok ? lc_ol.ol : 0;
}

/* ---- the factory rows: their files loaded while the project uses them ---- */
#define LC_FACT_DIR CS_DIR "/FACTORY/"
static uint32_t lc_seen;                          /* plat_ms() of the last look */
static uint32_t lc_have = ~0u;                    /* the factory rows whose files the card has (lcard_boot's look; all
                                                   * until the card is read) */
static void lc_path(char *path, int i)            /* factory row i's file */
{
    static const char *const C909[LC_N909] = {"9hh", "9ride", "9crash"};
    const char *n = i < SMP_NFROWS ? smp_name(i) : C909[i - SMP_NFROWS];
    uint32_t k = 0;
    for (const char *d = LC_FACT_DIR; *d; d++)
        path[k++] = *d;
    for (; *n && k < sizeof LC_FACT_DIR + SMP_NAME - 1u; n++)
        path[k++] = *n;
    memcpy(path + k, i < SMP_NFROWS ? ".wav" : ".csp", 5);
}
/* which factory files the card has (the rest left off the knob): at boot, a project opened, files written over USB
 * (lcard_fixed_tick) */
static void lc_scan(void)
{
    char path[sizeof LC_FACT_DIR + SMP_NAME + 4];
    FILINFO fi;
    if (plat_sd_state() != 1)
        return;
    lc_have = 0;
    for (int i = 0; i < SMP_NFROWS + LC_N909; i++) {
        lc_path(path, i);
        if (f_stat(path, &fi) == FR_OK)
            lc_have |= 1u << i;
    }
}
int lcard_fact_have(int i) { return i < 0 || i >= SMP_NFROWS + LC_N909 || (lc_have >> i & 1u); }
int lcard_fact_loading(int i) { return i >= 0 && i < SMP_NFROWS && (lc_have >> i & 1u) && !cse_ent(CS_NTAB + i); }
/* every factory row the project uses and the flash has no start for: its file loaded. A row the project stops using
 * is freed by clib_open (a project opened) or when the room is needed (clib_take) */
static void lcard_fixed(void)
{
    static int8_t pend = -1;                      /* the row loading (in the background: cstore.c cse_load_bg) */
    static uint8_t fails[SMP_NFROWS + LC_N909];   /* its loads that ended without it (another load begun drops one) */
    uint32_t used[(CS_NSLOT + 31) / 32];
    char path[sizeof LC_FACT_DIR + SMP_NAME + 4];
    if (plat_sd_state() != 1 || (!CS_BG && cs_streaming()))
        return;
    if (pend >= 0) {
        if (cse_loading(CS_NTAB + pend))
            return;
        if (!cse_ent(CS_NTAB + pend) && ++fails[pend] < 3u)
            lc_tried &= ~(1u << pend);            /* (dropped by a take, say: tried again) */
        pend = -1;
    }
    if (cse_loading(-1))                          /* (one load at a time: a sample being taken first) */
        return;
    memset(used, 0, sizeof used);
    app_card_used(used);
    for (int i = 0; i < SMP_NFROWS + LC_N909; i++) {
        const int j = CS_NTAB + i;
        if (!(used[j >> 5] & (1u << (j & 31)))) {
            lc_tried &= ~(1u << i);
            fails[i] = 0;
            continue;
        }
        if (cse_ent(j) || (lc_tried & (1u << i)))
            continue;
        lc_tried |= 1u << i;
        if (!(lc_have >> i & 1u))
            continue;                             /* (not on the card: nothing to load) */
        lc_path(path, i);
        if (cse_load_bg(j, path) == 0) {          /* (a step a pass in cse_tick: the streams play on) */
            pend = (int8_t)i;
            return;
        }
    }
}
/* the main loop's: a look four times a second (a knob turned, a preset or kit loaded, an engine changed); and once
 * files written over USB (a page's, the installer's) rest a second with nothing playing: the card looked at again, the
 * new files on the knob and LOOM-8's own sounds loaded without a restart */
static void lcard_fixed_tick(void)
{
    static uint32_t seen, at;
    static uint8_t pend;
    const uint32_t c = plat_card_files_changed();
    if (c != seen) {
        seen = c;
        at = plat_ms();
        pend = 1;
    }
    if (pend && plat_ms() - at >= 1000u && !seq.playing && !cs_streaming() && !cse_loading(-1) &&
        plat_sd_state() == 1) {
        pend = 0;
        cse_check();                              /* (a slot's file replaced: made again; gone: silent) */
        clib_scan();                              /* (the folder's list, made again if it changed) */
        lc_tried = 0;
        lc_scan();
    }
    if (plat_ms() - lc_seen < 250u)
        return;
    lc_seen = plat_ms();
    lcard_fixed();
}

/* ---- the project's table (PROJ1 .. PROJ3: each project as saved) ---- */
static const char *proj_tab(int slot)
{
    static char n[] = "PROJ1";
    n[4] = (char)('1' + slot);
    return n;
}
/* the project in proj (slot: its table, from 0; -1 a new one: the numbers as they are) made the numbers' */
void lcard_project(int slot)
{
    clib_open(slot >= 0 ? proj_tab(slot) : 0);
    lc_scan();
    lcard_fixed();
}
/* a project saved in slot (from 0): its table kept */
void lcard_saved(int slot) { clib_save(proj_tab(slot)); }
/* the card read at boot: no tables yet, the slots as they were made every project's (each one's table a copy); then
 * the project open's */
void lcard_boot(void)
{
    lc_tried = 0;
    lc_scan();
    if (clib_boot())
        for (int s = 0; s < NPROJ; s++)
            if (!clib_exists(proj_tab(s)))
                clib_save(proj_tab(s));
    if (proj_slot < NPROJ)
        lcard_project(proj_slot);
}

/* ---- the sample knob: the factory samples, then the list's files ---- */
/* value v's place on the knob (a slot's file not in the list: the list's first) */
uint32_t lcard_pos(int v)
{
    if (v < smp_factory())
        return (uint32_t)v;
    const int i = clib_pos(v - smp_factory());
    return smp_factory() + (uint32_t)(i < 0 ? 0 : i);
}
/* the list's file i in a slot of the project: its value, or < 0 (CS_E_*, CSE_E_*, CLIB_E_FULL) */
int lcard_take(uint32_t i)
{
#if CS_BG
    const int j = clib_take_bg(i);
#else
    const int j = clib_take(i);
#endif              /* (loaded a step a pass: the streams play on; silent until in) */
    return j < 0 ? j : smp_factory() + j;
}

/* ---- presets and kits: a track's card samples kept by group (a user preset k, NUSER_PRESETS + a kit), in the order
 * of its sample knobs ---- */
void lcard_keep(int g, int trk)
{
    int q = 0;
    for (int p = 0; p < NTP && q < CS_KEEP_G; p++)
        if (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE) {
            const int v = proj.trk[trk].par[p];
            clib_keep(g, q++, v >= smp_factory() ? v - smp_factory() : -1);
        }
}
/* ... found again: a preset or kit just loaded on trk, its card samples in this project's slots (one kept without
 * its file: as it is) */
void lcard_bring(int g, int trk)
{
    int q = 0;
    for (int p = 0; p < NTP && q < CS_KEEP_G; p++)
        if (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE) {
            const int j = clib_bring(g, q++);
            if (j == CLIB_E_NONE)
                continue;
            proj.trk[trk].par[p] = (uint8_t)(j >= 0 ? smp_factory() + j : 0);
        }
}
