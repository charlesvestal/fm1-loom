/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 pattern store: the plain-data helpers of pattern.h (main loop side; the sequencer only reads). */
#include "pattern.h"
#include "chords.h"

/* the value a component starts with (the notebook p. 139, 0-based): pulse 4, hold 4, multiply 2, velocity 64,
 * ramps 4 iterations, random 4, portamento 40 %, bend down-up, tonality 4 (fifth up), jump to 13, skips: a
 * cycle of 2 (mode 0: the step plays on the cycle's last pass) */
const uint8_t SC_DEFAULT[NSC] = {0, 3, 3, 1, 4, 3, 3, 3, 3, 0, 3, 3, SK_VAL(1, 0), SK_VAL(1, 0), SK_VAL(1, 0), 3};
NAMES(GR_NAME, NGROOVE, "swing", "lilt", "weave", "stretch", "drunk", "jitter", "accent", "lazy",
                        "push pull", "sway", "swell");

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

/* ----------------------------------------------------------------- pages --- */
const step_t STEP_NONE;
_Static_assert(sizeof(tpat_t) == TPAT_SET + NQUART && sizeof(page_t) == PAGE_STEPS * sizeof(step_t), "a pattern's settings, then its pages");
volatile uint8_t pat_no_room;
static step_t scratch;                /* pat_stw's step with no room: written, never read back */

uint8_t pat_held[NQUART];
static void pages_used(const patterns_t *P, uint32_t *used)   /* a bit a page some pattern (or the undo) names */
{
    used[0] = used[1] = used[2] = 0;
    for (int q = 0; q < NQUART; q++)
        if (pat_held[q] && pat_held[q] <= NPAGE)
            used[(pat_held[q] - 1) / 32] |= 1u << ((pat_held[q] - 1) % 32);
    for (int k = 0; k < NSEQT * NPATT; k++) {
        const tpat_t *tp = &P->pat[k / NPATT][k % NPATT];
        for (int q = 0; q < NQUART; q++) {
            unsigned g = tp->pg[q];
            if (g && g <= NPAGE)
                used[(g - 1) / 32] |= 1u << ((g - 1) % 32);
        }
    }
}
int pat_pages_free(const patterns_t *P)
{
    uint32_t used[3];
    int n = 0;
    pages_used(P, used);
    for (int g = 0; g < NPAGE; g++)
        n += !(used[g / 32] >> (g % 32) & 1u);
    return n;
}
static step_t *pat_page_new(patterns_t *P, tpat_t *tp, int i)
{
    uint32_t used[3], f = pat_lock();
    int q = (int)((unsigned)i / PAGE_STEPS % NQUART), g;
    step_t *st;
    if (tp->pg[q] && tp->pg[q] <= NPAGE) {   /* (taken meanwhile: the interrupt's recording) */
        st = &P->page[tp->pg[q] - 1].st[(unsigned)i % PAGE_STEPS];
        pat_unlock(f);
        return st;
    }
    pages_used(P, used);
    for (g = 0; g < NPAGE && (used[g / 32] >> (g % 32) & 1u); g++)
        ;
    for (int k = 0; k < NSEQT * NPATT && g >= NPAGE; k++) {   /* none free: a page wholly past its pattern's length (the
                                                      * steps a shorter LENGTH kept), with its locks */
        tpat_t *o = &P->pat[k / NPATT][k % NPATT];
        for (int r = NQUART - 1; r > 0 && g >= NPAGE; r--)
            if (o->pg[r] && r * PAGE_STEPS >= tp_len(o)) {
                g = o->pg[r] - 1;
                o->pg[r] = 0;
                for (int j = 0; j < NLANE; j++)
                    if (P->lane[j].used && lane_page(&P->lane[j]) == r && P->lane[j].trk == k / NPATT &&
                        P->lane[j].pat == k % NPATT)
                        lane_clear(P->lane, j);
            }
    }
    if (g >= NPAGE) {
        pat_unlock(f);
        pat_no_room = 1;
        zero(&scratch, sizeof scratch);
        return &scratch;
    }
    zero(&P->page[g], sizeof P->page[g]);
    tp->pg[q] = (uint8_t)(g + 1);     /* (after its steps are clear: the interrupt may read it from here) */
    pat_unlock(f);
    return &P->page[g].st[(unsigned)i % PAGE_STEPS];
}
int pat_hold(patterns_t *P, int q)
{
    uint32_t used[3], f = pat_lock();
    int g;
    pages_used(P, used);
    for (g = 0; g < NPAGE && (used[g / 32] >> (g % 32) & 1u); g++)
        ;
    if (g < NPAGE)
        pat_held[q % NQUART] = (uint8_t)(g + 1);   /* (named before the lock goes: the interrupt's take passes it by) */
    pat_unlock(f);
    return g < NPAGE ? g : -1;
}
step_t *pat_stw(patterns_t *P, tpat_t *tp, int i)
{
    unsigned g = tp->pg[(unsigned)i / PAGE_STEPS % NQUART];
    return g ? &P->page[g - 1].st[(unsigned)i % PAGE_STEPS] : pat_page_new(P, tp, i);
}
void pat_free(tpat_t *tp)
{
    for (int q = 0; q < NQUART; q++)
        tp->pg[q] = 0;
}
int pat_copy(patterns_t *P, tpat_t *dst, const tpat_t *src)
{
    int r = 0;
    if (dst == src)
        return 0;
    for (unsigned k = 0; k < TPAT_SET; k++)
        ((uint8_t *)dst)[k] = ((const uint8_t *)src)[k];
    dst->lstart = dst->lend = 0;                 /* (LOOP BAR stays with the pattern it was set on) */
    for (int q = 0; q < NQUART; q++) {
        unsigned g = src->pg[q];
        if (!g || g > NPAGE) {
            dst->pg[q] = 0;
            continue;
        }
        step_t *d = pat_stw(P, dst, q * PAGE_STEPS);
        if (d == &scratch) {
            r = -1;
            continue;
        }
        const step_t *s = P->page[g - 1].st;
        for (int k = 0; k < PAGE_STEPS; k++)
            d[k] = s[k];              /* (d: the first step of dst's page, the page's steps after it) */
    }
    return r;
}

void pattern_init(tpat_t *p)
{
    zero(p, sizeof *p);
    tp_len_set(p, 16);
    p->scale = TS_1;
    p->groove = 0;                    /* no groove amount */
    p->quant = 100;
    p->nlen = 50;                     /* half a step */
    p->shape = 0;
}

void patterns_init(patterns_t *P)
{
    int t, k;
    zero(P, sizeof *P);
    zero(pat_held, sizeof pat_held);
    for (t = 0; t < NSEQT; t++)
        for (k = 0; k < NPATT; k++) {
            pattern_init(&P->pat[t][k]);
            if (t == AUX_BRAIN)       /* a brain step is a beat: a chord progression at four to the bar */
                P->pat[t][k].scale = TS_4;
        }
    for (k = 0; k < NPATT; k++)
        P->weave[k].len = 16;
    for (k = 0; k < NLANE; k++)
        P->lane[k].used = 0;
    P->scene[0].used = 1;             /* scene 1: pattern 1 on every track (pat[] is already 0) */
    P->song.len = 0;
    P->song.loop = 1;
    P->song.ends = SONG_ENDS;
    modpats_init(P);
}

/* ----------------------------------------------------- the time signature --- */
void lens_get(const patterns_t *P, lens_t *l)
{
    for (int k = 0; k < NPATT; k++) {
        for (int t = 0; t < NSEQT; t++)
            l->pat[t][k] = P->pat[t][k].nst;
        l->mod[k] = P->mod[k].nst;
        l->weave[k] = P->weave[k].len;
    }
}
/* n steps of scale ts, max at most (n as it is when no whole bars) */
static int meter_len(int n, int ts, int from, int to, int max)
{
    static const uint8_t HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};   /* (seq.c TS_HALVES) */
    const int h = HALVES[ts < NTS ? ts : TS_1], a = METER_SIX[meter_of(from)] * 2, b = METER_SIX[meter_of(to)] * 2;
    int bars = n * h / a;
    if (n * h % a)
        return n;
    while (bars > 0 && (bars * b / h > max || bars * b % h))
        bars--;
    return bars > 0 ? bars * b / h : n;
}
void meter_fit(patterns_t *P, const lens_t *l, int from, int to, int weave)
{
    for (int k = 0; k < NPATT; k++) {
        for (int t = 0; t < NSEQT; t++)
            tp_len_set(&P->pat[t][k], meter_len(l->pat[t][k] ? l->pat[t][k] : PAT_STEPS, (int)TP_SC(&P->pat[t][k]), from, to, PAT_STEPS));
        md_len_set(&P->mod[k], meter_len(l->mod[k] ? l->mod[k] : MOD_STEPS, P->mod[k].scale, from, to, MOD_STEPS));
        if (weave)
            P->weave[k].len = (uint8_t)meter_len(l->weave[k], TS_1, from, to, WV_NSTEP);
    }
}

/* ---------------------------------------------------------- the MOD track --- */
void modpats_init(patterns_t *P)
{
    for (int k = 0; k < NPATT; k++) {
        md_len_set(&P->mod[k], 16);
        P->mod[k].scale = TS_1;
    }
    zero(P->scene_mod, sizeof P->scene_mod);
}
int mod_lanes(const lane_t *L, int pat, uint8_t *out)
{
    int n = 0;
    for (int k = 0; k < NLANE && n < NMODL; k++)
        if (L[k].used && lane_is_mod(&L[k]) && lane_mod_pat(&L[k]) == pat && !lane_page(&L[k]))
            out[n++] = (uint8_t)k;
    return n;
}
int mod_lane_find(const lane_t *L, int pat, int tgt, int param)
{
    for (int k = 0; k < NLANE; k++)
        if (L[k].used && lane_is_mod(&L[k]) && lane_mod_pat(&L[k]) == pat && lane_mod_tgt(&L[k]) == tgt &&
            L[k].param == param && !lane_page(&L[k]))
            return k;
    return -1;
}
int mod_lane_pg(const lane_t *L, int k, int step)
{
    if (k < 0 || k >= NLANE || (unsigned)step < PAGE_STEPS)
        return k;
    for (int j = 0; j < NLANE; j++)
        if (lane_on(&L[j], step) && L[j].trk == L[k].trk && lane_mod_pat(&L[j]) == lane_mod_pat(&L[k]) &&
            L[j].param == L[k].param)
            return j;
    return -1;
}
int mod_lane_pgw(lane_t *L, int k, int step)
{
    int j = mod_lane_pg(L, k, step);
    return j >= 0 || k < 0 || k >= NLANE ? j : lane_alloc(L, L[k].trk, L[k].pat, L[k].param, step);
}
void mod_lane_drop(lane_t *L, int k, int wipe)
{
    for (int q = NQUART - 1; q >= 0 && k >= 0 && k < NLANE; q--) {   /* (the first page's last: it names the rest) */
        int j = mod_lane_pg(L, k, q * PAGE_STEPS);
        if (j < 0)
            continue;
        if (wipe)
            for (int i = 0; i < PAGE_STEPS; i++)
                L[j].val[i] = LOCK_NONE;
        else
            lane_clear(L, j);
    }
}
int mod_lane_add(lane_t *L, int pat, int tgt, int param, int shape)
{
    uint8_t ix[NMODL];
    int k = mod_lane_find(L, pat, tgt, param);
    if (k >= 0)
        return k;
    if (mod_lanes(L, pat, ix) >= NMODL)
        return -2;
    return lane_alloc(L, (int)LANE_MOD + tgt, pat | lane_shape_bits(shape), param, 0);
}

int mod_lane_retarget(lane_t *L, int k, int tgt, int param)
{
    const int o = mod_lane_find(L, lane_mod_pat(&L[k]), tgt, param);
    if (o >= 0)
        return o == k ? k : -1;
    for (int q = 1; q < NQUART; q++) {           /* its later pages' lanes first, while they still match it */
        int j = mod_lane_pg(L, k, q * PAGE_STEPS);
        if (j >= 0) {
            L[j].used = 0;
            lane_epoch++;
            L[j].trk = (uint8_t)((int)LANE_MOD + tgt);
            L[j].param = (uint16_t)param;
            L[j].gen++;
            L[j].used = (uint8_t)(1 + q);
        }
    }
    L[k].used = 0;                    /* (gone for the interrupt while it changes) */
    lane_epoch++;
    __asm__ volatile("" ::: "memory");
    L[k].trk = (uint8_t)((int)LANE_MOD + tgt);
    L[k].param = (uint16_t)param;
    L[k].gen++;
    __asm__ volatile("" ::: "memory");
    L[k].used = 1;                    /* (a MOD lane: the first page's) */
    lane_epoch++;
    return k;
}

/* ----------------------------------------------------------------- lanes --- */
int lane_find(const lane_t *L, int trk, int pat, int param, int step)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (lane_on(&L[k], step) && L[k].trk == trk && L[k].pat == pat && L[k].param == param)
            return k;
    return -1;
}

volatile uint16_t lane_epoch;

int lane_alloc(lane_t *L, int trk, int pat, int param, int step)
{
    int k, i;
    k = lane_find(L, trk, pat, param, step);
    if (k >= 0)
        return k;
    for (k = 0; k < NLANE; k++)
        if (!L[k].used)
            break;
    if (k == NLANE)
        return -1;
    L[k].trk = (uint8_t)trk;
    L[k].pat = (uint8_t)pat;
    L[k].param = (uint16_t)param;
    for (i = 0; i < PAGE_STEPS; i++)
        L[k].val[i] = LOCK_NONE;
    L[k].gen++;                       /* the interrupt sees a new generation: a fresh runtime */
    __asm__ volatile("" ::: "memory");
    L[k].used = (uint8_t)(1u + (unsigned)step / PAGE_STEPS % NQUART);
    lane_epoch++;
    return k;
}

void lane_clear(lane_t *L, int k)
{
    if (k >= 0 && k < NLANE) {
        L[k].used = 0;
        lane_epoch++;
    }
}

int lane_count(const lane_t *L)
{
    int k, n = 0;
    for (k = 0; k < NLANE; k++)
        n += L[k].used != 0;
    return n;
}

int step_has_lock(const lane_t *L, int trk, int pat, int step)
{
    int k;
    if (step < 0 || step >= NQUART * PAGE_STEPS)
        return 0;
    for (k = 0; k < NLANE; k++)
        if (lane_on(&L[k], step) && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param) && L[k].val[LV(step)] != LOCK_NONE)
            return 1;
    return 0;
}

int lane_val(const lane_t *L, int n, int trk, int pat, unsigned param, int step)
{
    if (step >= 0 && step < NQUART * PAGE_STEPS)
        for (int k = 0; k < n; k++)
            if (lane_on(&L[k], step) && L[k].param == param && L[k].trk == trk && L[k].pat == pat)
                return L[k].val[LV(step)];
    return LOCK_NONE;
}

int drum_len(const lane_t *L, int trk, int pat, int sound)
{
    int v = lane_val(L, NLANE, trk, pat, LANE_DLEN, sound);
    return v == LOCK_NONE ? 0 : v;
}

int step_tune(const lane_t *L, int trk, int pat, int step)
{
    int v = lane_val(L, NLANE, trk, pat, LANE_TUNE, step);
    return v == LOCK_NONE ? 0 : v - TUNE_0;
}

int step_tune_own(const lane_t *L, int trk, int pat, int step, int sound)
{
    return lane_val(L, NLANE, trk, pat, LANE_TUNE0 + (unsigned)sound, step);
}

int step_vel(const lane_t *L, int trk, int pat, int step, int sound)
{
    int v = lane_val(L, NLANE, trk, pat, LANE_VEL0 + (unsigned)sound, step);
    return v == LOCK_NONE ? 0 : v;
}

const hit_t *step_hit(const patterns_t *P, int trk, int pat, int step, int sound)
{
    int v = sound < 0 || sound >= NDRUM ? (int)LOCK_NONE : lane_val(P->lane, NLANE, trk, pat, LANE_HIT0 + (unsigned)sound, step);
    return v < NHIT && !hit_plain(&P->hit[v]) ? &P->hit[v] : 0;
}

/* a random pattern's pitch-class pool: val[0] the low eight bits, val[1] the top four (one lane for the
 * pattern, not a per-step lane) */
uint16_t lane_pool_get(const lane_t *L, int trk, int pat)
{
    int k = lane_find(L, trk, pat, LANE_POOL, 0);
    return k < 0 ? 0u : (uint16_t)(L[k].val[0] | (uint16_t)(L[k].val[1] & 0x0Fu) << 8);
}

int lane_pool_set(lane_t *L, int trk, int pat, uint16_t mask)
{
    int k = lane_find(L, trk, pat, LANE_POOL, 0);
    mask &= 0x0FFFu;
    if (!mask) {                      /* an empty pool: no lane at all */
        if (k >= 0)
            lane_clear(L, k);
        return 0;
    }
    if (k < 0 && (k = lane_alloc(L, trk, pat, LANE_POOL, 0)) < 0)
        return -1;
    L[k].val[0] = (uint8_t)mask;
    L[k].val[1] = (uint8_t)(mask >> 8);
    return 0;
}

/* a track leaves the random player: its pools (one lane per pattern) go, so no lane stays taken that nothing shows */
void lane_pool_free(lane_t *L, int trk)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].param == LANE_POOL)
            lane_clear(L, k);
}

void step_clear_locks(lane_t *L, int trk, int pat, int step)
{
    int k;
    if (step < 0 || step >= NQUART * PAGE_STEPS)
        return;
    for (k = 0; k < NLANE; k++)
        if (lane_on(&L[k], step) && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param))
            L[k].val[LV(step)] = LOCK_NONE;
}

void pattern_clear_locks(lane_t *L, int trk, int pat)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param))
            L[k].used = 0;
}

/* COND_AB + k -> A:B in the order 1:2 2:2 1:3 2:3 3:3 1:4 ... 8:8 (X0X's) */
void cond_ab(int k, int *a, int *b)
{
    int n = 2;
    if (k < 0)
        k = 0;
    if (k >= COND_NAB)
        k = COND_NAB - 1;
    while (k >= n) {
        k -= n;
        n++;
    }
    *a = k + 1;
    *b = n;
}

/* ----------------------------------------------------------------- steps --- */
int note_at(const uint8_t *nt, int n, int v)
{
    int i = 0;
    while (i < n && nt[i] != v)
        i++;
    return i;
}
int note_once(uint8_t *nt, int n, int v)
{
    if (note_at(nt, n, v) == n)
        nt[n++] = (uint8_t)v;
    return n;
}
int note_del(uint8_t *nt, int n, int v)
{
    int i = note_at(nt, n, v);
    if (i < n)
        for (n--; i < n; i++)
            nt[i] = nt[i + 1];
    return n;
}
int note_list(const uint32_t *m, uint8_t *nt, int max)
{
    int n = 0;
    for (int i = 0; i < 128; i++)
        if (m[i >> 5] >> (i & 31) & 1u) {
            if (n < max)
                nt[n] = (uint8_t)i;
            n++;
        }
    return n;
}
uint32_t notes_pack(const uint8_t *nt, int n)
{
    uint32_t w = 0;
    int i, lo = 127;
    if (n < 1 || n > SNOTES)
        return 0;
    if (n <= SN) {
        for (i = 0; i < n; i++)
            w |= (uint32_t)nt[i] << (8 * i);
        return w & NOTES_WIDE ? 0 : w;
    }
    for (i = 0; i < n; i++)
        if (nt[i] < lo)
            lo = nt[i];
    for (i = 0; i < n; i++) {
        if (!lo || nt[i] > 127 || nt[i] - lo > NOTES_SPAN)
            return 0;
        if (nt[i] != lo)
            w |= 1u << (nt[i] - lo - 1);
    }
    return NOTES_WIDE | (uint32_t)lo << 24 | w;
}
int notes_unpack(uint32_t w, uint8_t *out)
{
    int n = 0;
    if (w & NOTES_WIDE) {
        const int lo = (int)(w >> 24 & 127u);
        if (!lo)                          /* (no such chord) */
            return 0;
        out[n++] = (uint8_t)lo;
        for (uint32_t m = w & 0xFFFFFFu; m && n < SNOTES; m &= m - 1u) {
            const int note = lo + 1 + __builtin_ctz(m);
            if (note <= 127)
                out[n++] = (uint8_t)note;
        }
        return n;
    }
    for (; w; w >>= 8)
        if (w & 0xFFu)
            out[n++] = (uint8_t)w;
    return n;
}
static void step_word_put(step_t *st, uint32_t w)   /* whole: the interrupt never plays half of a packed step */
{
    uint32_t f = pat_lock();
    for (int i = 0; i < SN; i++)
        st->note[i] = (uint8_t)(w >> (8 * i));
    pat_unlock(f);
}
int step_put(step_t *st, const uint8_t *nt, int n)
{
    uint32_t w = notes_pack(nt, n);
    if (!w && n)
        return 0;
    step_word_put(st, w);
    return 1;
}
int step_add_note(step_t *st, int note, int most)
{
    uint8_t nt[SNOTES + 1];
    const uint32_t f = pat_lock();    /* (the interrupt records onto steps too: read and written as one) */
    int was = step_notes(st, nt), n = note_once(nt, was, note), r = 0;
    if (n > was) {
        r = n <= most && step_put(st, nt, n) ? 1 : -1;
    }
    pat_unlock(f);
    return r;
}
int step_shift(step_t *st, int d, int put)
{
    uint8_t nt[SNOTES];
    const uint32_t f = pat_lock();
    int n = step_notes(st, nt), i = 0;
    while (i < n && nt[i] + d >= 1 && nt[i] + d <= 127)
        nt[i] = (uint8_t)(nt[i] + d), i++;
    if (put && n && i == n)
        step_put(st, nt, n);
    pat_unlock(f);
    return i == n;
}

/* (notes that don't fit together, five or more past two octaves: the ones that do, in the order given) */
void step_set_notes(step_t *st, const uint8_t *notes, int n, int vel)
{
    step_t to = STEP_NONE;
    for (int i = 0; i < n; i++)
        if (notes[i])
            step_add_note(&to, notes[i], SNOTES);
    step_word_put(st, step_word(&to));
    st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
}

void step_toggle_note(step_t *st, int note)
{
    uint8_t nt[SNOTES];
    uint32_t f;
    int n;
    if (note <= 0 || note > 127)
        return;
    f = pat_lock();
    if (step_add_note(st, note, SNOTES)) {
        if (!st->vel)
            st->vel = 100;
    } else {                          /* there: remove it, close the gap */
        n = note_del(nt, step_notes(st, nt), note);
        step_put(st, nt, n);
    }
    pat_unlock(f);
}

int step_empty(const step_t *st)
{
    int i;
    for (i = 0; i < SN; i++)
        if (st->note[i])
            return 0;
    return 1;
}

/* the kit's steps (seq.h): the interrupt reads note[0] and note[1] apart, so a change between them plays at
 * most one step half old */
void kit_set(step_t *st, uint32_t mask)
{
    mask &= KIT_ALL;
    st->note[2] = st->note[3] = 0;
    st->note[1] = (uint8_t)(mask >> 8);
    st->note[0] = (uint8_t)(mask & 255u);
}
void kit_toggle(step_t *st, int sound)
{
    if (sound < 1 || sound > NDRUM)
        return;
    kit_set(st, kit_mask(st) ^ 1u << (sound - 1));
    if (!st->vel)
        st->vel = 100;
}
int kit_add(step_t *st, int sound)
{
    if (sound < 1 || sound > NDRUM || kit_has(st, sound))
        return 0;
    kit_set(st, kit_mask(st) | 1u << (sound - 1));
    return 1;
}
int kit_first(const step_t *st)
{
    uint32_t m = kit_mask(st);
    return m ? __builtin_ctz(m) + 1 : 0;
}

/* ----------------------------------------------------------------- weave --- */
static int pat_n(const tpat_t *p) { return tp_len(p) < 1 ? 1 : tp_len(p) > NSTEP ? NSTEP : tp_len(p); }
static int onsets(const patterns_t *P, const tpat_t *p, int upto)     /* the steps with notes before step upto */
{
    int n = 0;
    for (int i = 0; i < upto && i < NSTEP; i++)
        n += !step_empty(pat_st(P, p, i));
    return n;
}
static const step_t *onset_at(const patterns_t *P, const tpat_t *p, int k)   /* the k-th step with notes, cycled (0: none) */
{
    int len = pat_n(p), n = onsets(P, p, len);
    if (!n)
        return 0;
    k %= n;
    for (int i = 0; i < len; i++)
        if (!step_empty(pat_st(P, p, i)) && k-- == 0)
            return pat_st(P, p, i);
    return 0;
}
/* notes from a step of kind fk onto a step of kind tk (WK_*): a kit's sounds as notes on a pentatonic ladder from C3
 * (sound 1 C3, 2 Eb3, 3 F3 ...), notes as a kit's sounds (note mod 11); a throw's effects only onto a throw's step.
 * 0: nothing to take (the step keeps its own) */
static int notes_cross(const step_t *from, int fk, int tk, step_t *out)
{
    static const uint8_t LADDER[NDRUM] = {0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24};
    if (fk == tk) {
        for (int j = 0; j < SN; j++)
            out->note[j] = from->note[j];
        return 1;
    }
    if (fk == WK_FX || tk == WK_FX)
        return 0;
    if (fk == WK_KIT) {                          /* sounds to notes: the first four */
        int n = 0;
        for (int j = 0; j < SN; j++)
            out->note[j] = 0;
        for (int k = 1; k <= NDRUM && n < SN; k++)
            if (kit_has(from, k))
                out->note[n++] = (uint8_t)(48 + LADDER[k - 1]);
        return n > 0;
    }
    {                                            /* notes to sounds */
        uint8_t nt[SNOTES];
        uint32_t m = 0;
        for (int j = step_notes(from, nt); j-- > 0; )
            m |= 1u << (nt[j] % NDRUM);
        kit_set(out, m);
        return m != 0;
    }
}
void weave_step(const patterns_t *P, const tpat_t *a, int ak, const tpat_t *b, int bk, int rule, uint32_t pos, step_t *out)
{
    int la = pat_n(a), lb = pat_n(b), ia = (int)(pos % (uint32_t)la), ib = (int)(pos % (uint32_t)lb);
    const step_t *n;
    switch (rule) {
    case WV_BARS:                     /* the bars in turn, counted from the start: A's, B's, A's ... */
    case WV_STEPS:                    /* the steps in turn */
        *out = *pat_st(P, a, ia);
        if (rule == WV_BARS ? (pos / 16u) & 1u : pos & 1u) {
            step_t keep = *out;
            *out = *pat_st(P, b, ib);         /* B's step, its notes as A's kind (none to take: A's step stays) */
            if (!step_empty(pat_st(P, b, ib)) && !notes_cross(pat_st(P, b, ib), bk, ak, out))
                *out = keep;
        }
        break;
    case WV_RHYTHM:                   /* A's step (its rhythm, velocity, tricks) with B's next notes */
        *out = *pat_st(P, a, ia);
        if (!step_empty(out) && (n = onset_at(P, b, (int)(pos / (uint32_t)la) * onsets(P, a, la) + onsets(P, a, ia))))
            notes_cross(n, bk, ak, out);
        break;
    default:                          /* WV_NOTES: B's step (its rhythm) with A's next notes */
        *out = *pat_st(P, b, ib);
        if (step_empty(out))
            break;
        if (!(n = onset_at(P, a, (int)(pos / (uint32_t)lb) * onsets(P, b, lb) + onsets(P, b, ib))) || !notes_cross(n, ak, ak, out))
            if (!notes_cross(pat_st(P, b, ib), bk, ak, out))
                *out = *pat_st(P, a, ia);     /* (nothing either way: A's step) */
        break;
    }
}

void pattern_woven(patterns_t *P, tpat_t *out, const tpat_t *a, int ak, const tpat_t *b, int bk, int rule)
{
    int la = pat_n(a), lb = pat_n(b), len = la > lb ? la : lb;
    if (rule == WV_BARS && len < 32)             /* (the bars in turn need two of them) */
        len = len * 2 > NSTEP ? NSTEP : len * 2;
    for (unsigned k = 0; k < TPAT_SET; k++)      /* a's settings (out keeps its own pages) */
        ((uint8_t *)out)[k] = ((const uint8_t *)a)[k];
    tp_len_set(out, len);
    for (int i = 0; i < NSTEP; i++) {
        if (i < len)
            weave_step(P, a, ak, b, bk, rule, (uint32_t)i, pat_stw(P, out, i));
        else if (pat_has(out, i))
            zero(pat_stw(P, out, i), sizeof(step_t));
    }
}

/* ------------------------------------------------------------ chords.h --- */
static const uint16_t CH_MASK[CQ_N - 1] = {
    0x091, 0x089, 0x491, 0x891, 0x489, 0x049, 0x111, 0x085, 0x0A1, 0x249,
    0x449, 0x291, 0x289, 0x095, 0x08D, 0x4A1, 0x889, 0x081, 0x495, 0x48D, 0x895, 0x4A9};
int chord_find(const uint8_t *notes, int n, int *root)
{
    uint32_t pcs = 0;
    int i, v, q, last = -1;
    if (n < 2)
        return 0;
    for (i = 0; i < n; i++)
        pcs |= 0x1001u << notes[i] % 12;             /* (twice, an octave apart: any root's twelve in one shift) */
    for (;; last = v) {
        v = 256;
        for (i = 0; i < n; i++)                      /* the next note up */
            if (notes[i] > last && notes[i] < v)
                v = notes[i];
        if (v == 256)
            return 0;
        *root = v % 12;
        for (q = 1; q < CQ_N; q++)
            if ((pcs >> *root & 0xFFFu) == CH_MASK[q - 1])
                return q;
    }
}
uint32_t chord_of(int q, int root)
{
    const uint32_t ninth = 1u << CQ_ADD9 | 1u << CQ_MADD9 | 1u << CQ_9 | 1u << CQ_M9 | 1u << CQ_MAJ9;
    const uint32_t up = q == CQ_M11 ? 1u << 5 : (ninth >> q & 1u) << 2;   /* (what goes up an octave) */
    return NOTES_WIDE | (uint32_t)root << 24 | (CH_MASK[q - 1] ^ up ^ up << 12) >> 1;
}
