/* SPDX-License-Identifier: MPL-2.0 */
/* Does the sequencer play as an older one did, event for event? Random projects (every engine kind, player, trick, condition,
 * lock, MOD lane, scene, song, weave, meter) played with random hands on them (keys, throws, pedal, knobs, edits, cues,
 * recording, a clock in that wanders), block by block as engine.c does it, the look-ahead too. Every call to the sink with its
 * frame, every stretch seq_until_event gives, what the pages ask, the generators' states and what recording wrote go into one
 * hash a seed. tests/host/seq_same.sh builds this twice, against this tree's app/seq and an older commit's, and compares.
 *   seq_same FIRST COUNT [-v]      a line a seed: its hash and its events (-v: every event as text) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"

static patterns_t P;
static uint8_t par[NALLTRK][NTP], mst[32];
static seq_t S;
static int verbose;
static uint64_t h;
static uint32_t nev, now, blk, kinds[16];
uint32_t pat_lock(void) { return 0; }
void pat_unlock(uint32_t f) { (void)f; }

static void mix(uint32_t v) { h = (h ^ v) * 1099511628211ULL; h ^= h >> 29; }
static void ev(const char *k, int n, int a, int b, int c, int d, uint32_t e)
{
    nev++;
    kinds[n]++;
    mix((uint32_t)n), mix(now), mix((uint32_t)a), mix((uint32_t)b), mix((uint32_t)c), mix((uint32_t)d), mix(e);
    if (verbose)
        printf("%u.%u %s %d %d %d %d %x\n", (unsigned)blk, (unsigned)now, k, a, b, c, d, (unsigned)e);
}
static void s_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; ev("on", 0, t, n, v, g, tag); }
static void s_off(void *x, int t, uint32_t tag) { (void)x; ev("off", 1, t, 0, 0, 0, tag); }
static void s_drum(void *x, int t, int s, int v, int p, int sh, int lg) { (void)x; ev("drum", 2, t, s, v, p, (uint32_t)(sh | lg << 1)); }
static void s_lock(void *x, int t, int p, int v) { (void)x; ev("lock", 3, t, p, v, 0, 0); }
static void s_bend(void *x, int t, int c) { (void)x; ev("bend", 4, t, c, 0, 0, 0); }
static void s_punch(void *x, uint32_t d, uint32_t m) { (void)x; ev("punch", 5, (int)d, (int)m, 0, 0, 0); }
static void s_midi(void *x, uint8_t a, uint8_t b, uint8_t c) { (void)x; ev("midi", 6, a, b, c, 0, 0); }
static void s_step(void *x, int t, int p) { (void)x; ev("step", 7, t, p, 0, 0, 0); }
static void s_scene(void *x, int k) { (void)x; ev("scene", 8, k, 0, 0, 0, 0); }
static void s_metro(void *x, int a) { (void)x; ev("metro", 9, a, 0, 0, 0, 0); }
static void s_pan(void *x, int t, int p) { (void)x; ev("pan", 10, t, p, 0, 0, 0); }
static void s_doff(void *x, int t, int s) { (void)x; ev("drumoff", 11, t, s, 0, 0, 0); }
static void s_ghost(void *x, int t, int s, int v) { (void)x; ev("ghost", 12, t, s, v, 0, 0); }
static int s_base(const uint8_t *p, int param, int sel) { return (p[param] + sel) & 127; }
static const seq_sink_t SINK = {.note_on = s_on, .note_off = s_off, .drum = s_drum, .lock = s_lock, .bend = s_bend,
    .punch = s_punch, .midi = s_midi, .step = s_step, .scene = s_scene, .metro = s_metro, .pan = s_pan, .drum_off = s_doff,
    .ghost = s_ghost, .ctx = 0, .mod_base = s_base};

/* -------------------------------------------------------------- chance --- */
static uint32_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int R(int n) { return (int)(rnd() % (uint32_t)n); }           /* 0..n-1 */
static int one(int n) { return !R(n); }                              /* one in n */
static int pick(int a, int b) { return a + R(b - a + 1); }           /* a..b */

/* ------------------------------------------------------------ a project --- */
static const uint8_t ENG[] = {EG_KNIT, EG_KNIT, EG_ACID, EG_SLICE, EG_SAMPLE, EG_DRUMLINE, EG_DRUMLINE, EG_MIDI, EG_CANE};
static int lock_param(int t)
{
    static const uint16_t PL[] = {TP_PLAYER, TP_P1, TP_P2, TP_P3, TP_P4, TP_AP1, TP_AP2, TP_AP3, TP_AP4, TP_RUP};
    static const uint16_t SY[] = {TP_CUT, TP_RES, TP_E1, TP_E2, TP_E3, TP_LSPEED, TP_LAMT, TP_LTYPE, TP_O2SHAPE, TP_O2WAVE, TP_VOLUME};
    if (t < NTRK && one(3))
        return PL[R((int)(sizeof PL / sizeof PL[0]))];
    if (t < NTRK && par[t][TP_ENGINE] == EG_DRUMLINE && one(2))
        return TP_DRUM(R(NDRUM), R(4));
    return SY[R((int)(sizeof SY / sizeof SY[0]))];
}
static int rnd_cond(void)
{
    return one(2) ? 0 : one(3) ? pick(1, 99) : pick(COND_AB, COND_END - 1);
}
static void rnd_comp(uint8_t *c, uint8_t *v, int few)
{
    *c = *v = 0;
    if (!one(few))
        return;
    *c = (uint8_t)(pick(1, NSC - 1) | (one(5) ? R(8) << 5 : 0));
    *v = (uint8_t)(SC_OF(*c) == SC_JUMP ? pick(0, one(3) ? JUMP_LAST : 9) : sc_is_skip((int)SC_OF(*c)) ? SK_VAL(R(10), R(3)) : R(10));
}
static void rnd_step(int t, step_t *st, int few)
{
    if (t < NTRK && par[t][TP_ENGINE] == EG_DRUMLINE) {
        kit_set(st, rnd() & rnd() & KIT_ALL);
    } else if (t == AUX_PUNCH) {
        for (int i = 0, n = pick(1, 2); i < n; i++)
            st->note[i] = (uint8_t)(1 + R(12) + (one(2) ? 16 : 0));
    } else
        for (int i = 0, n = one(3) ? pick(2, 4) : 1; i < n; i++)
            st->note[i] = (uint8_t)pick(30, 90);
    st->vel = (uint8_t)pick(1, 127);
    st->len = (uint8_t)(one(3) ? 0 : one(6) ? pick(1, LEN_MAX) : pick(1, 12));
    st->nudge = (int8_t)(one(3) ? pick(-12, 12) : 0);
    st->cond = (uint8_t)rnd_cond();
    if (!one(3))
        st->cond = 0;
    rnd_comp(&st->comp, &st->cval, few);
    rnd_comp(&st->comp2, &st->cval2, few + 2);
}
static void rnd_pattern(int t, int k)
{
    static const uint8_t LEN[] = {16, 16, 16, 12, 8, 7, 5, 3, 1, 2, 32, 24, 64, 80, 130, 0};
    tpat_t *tp = &P.pat[t][k];
    const int dens = pick(1, 6), few = one(4) ? 2 : pick(4, 20);
    tp->nst = LEN[R((int)sizeof LEN)];
    tp->scale = (uint8_t)((one(3) ? R(NTS) : one(4) ? TS_HALF : TS_1) | (one(4) ? R(4) << 4 : 0));
    tp->groove = (int8_t)(one(2) ? pick(-99, 99) : 0);
    tp->quant = (uint8_t)pick(0, 100);
    tp->nlen = (uint8_t)pick(0, 100);
    tp->shape = (uint8_t)(one(3) ? pick(1, 100) : 0);
    if (one(4)) {
        tp->lstart = (uint8_t)R(tp_len(tp));
        tp->lend = (uint8_t)(one(3) ? 0 : R(tp_len(tp)) + 1);
    }
    for (int s = 0; s < tp_len(tp) && s < 256; s++)
        if (one(dens))
            rnd_step(t, pat_stw(&P, tp, s), few);
}
static void rnd_lanes(void)
{
    for (int n = R(50); n > 0; n--) {
        const int t = one(12) ? pick(NTRK, NSEQT - 1) : R(NTRK), pat = R(3), kit = t < NTRK && par[t][TP_ENGINE] == EG_DRUMLINE;
        int param = lock_param(t), k;
        const int len = tp_len(&P.pat[t][pat]);
        if (kit && one(2))
            param = (int)(one(4) ? LANE_DLEN : one(3) ? LANE_HIT0 + (unsigned)R(NDRUM) : one(2) ? LANE_VEL0 + (unsigned)R(NDRUM) :
                          one(2) ? LANE_TUNE0 + (unsigned)R(NDRUM) : LANE_TUNE);
        else if (one(8))
            param = one(2) ? (int)LANE_EUC : (int)LANE_POOL;
        k = lane_alloc(P.lane, t, pat, param, lane_is_pool((unsigned)param) ? 0 : R(len));
        if (k < 0)
            break;
        for (int i = 0; i < 64; i++) {
            int v = LOCK_NONE;
            if (param == (int)LANE_EUC)
                v = i % 4 == EU_PULSES ? R(12) : i % 4 == EU_LEN ? (one(2) ? 0 : pick(1, 24)) : i % 4 == EU_ROT ? R(8) : pick(0, 127);
            else if (param == (int)LANE_DLEN)
                v = one(2) ? pick(1, 24) : LOCK_NONE;
            else if (param == (int)LANE_POOL)
                v = i < 2 ? R(256) : LOCK_NONE;
            else if (one(3))
                v = lane_is_hit((unsigned)param) ? R(NHIT) : param == TP_PLAYER ? R(NPL + 1) : param >= TP_P1 && param <= TP_P4 ? R(14) : R(128);
            P.lane[k].val[i] = (uint8_t)v;
        }
    }
    for (int n = R(12); n > 0; n--) {
        const int tgt = one(5) ? MODT_MST : one(5) ? pick(NTRK, NALLTRK - 1) : R(NTRK), pat = R(3);
        const int k = one(3) ? mod_lane_add(P.lane, pat, 0, TP_CUT, R(NLS)) :   /* (the same target in every pattern) */
                          mod_lane_add(P.lane, pat, tgt, tgt == MODT_MST ? R(25) : lock_param(tgt < NSEQT ? tgt : NTRK), R(NLS));
        if (k >= 0)
            for (int i = 0; i < 64; i++)
                if (one(4))
                    P.lane[k].val[i] = (uint8_t)(one(3) ? 64 : R(128));
    }
}
static void rnd_player(int t)
{
    par[t][TP_PLAYER] = (uint8_t)(one(2) ? 0 : R(NPL));
    par[t][TP_P1] = (uint8_t)(par[t][TP_PLAYER] == PL_ARP ? R(NARPSPD) : R(128));
    par[t][TP_P2] = (uint8_t)(par[t][TP_PLAYER] == PL_RAND ? R(128) : R(8));
    par[t][TP_P3] = (uint8_t)(par[t][TP_PLAYER] == PL_STRUM ? R(20) : par[t][TP_PLAYER] == PL_RAND ? R(128) : R(5));
    par[t][TP_P4] = (uint8_t)R(4);
    par[t][TP_AP1] = (uint8_t)R(128);
    par[t][TP_AP2] = (uint8_t)(par[t][TP_PLAYER] == PL_RAND ? R(40) : R(8));
    par[t][TP_AP3] = (uint8_t)(par[t][TP_PLAYER] == PL_RAND ? R(128) : R(3));
    par[t][TP_AP4] = (uint8_t)(par[t][TP_PLAYER] == PL_RAND ? R(128) : R(3));
    par[t][TP_RUP] = (uint8_t)(one(2) ? 0 : R(par[t][TP_PLAYER] == PL_ARP ? 17 : 4));
    if (par[t][TP_PLAYER] == PL_ECHO) {
        par[t][TP_P1] = (uint8_t)(1 + R(EC_TIMES)), par[t][TP_P2] = (uint8_t)R(NEC_EVERY), par[t][TP_P3] = (uint8_t)R(EC_FADE_MAX + 1);
        par[t][TP_P4] = (uint8_t)(64 - 24 + R(49)), par[t][TP_AP1] = (uint8_t)(one(2) ? 64 : 64 - 50 + R(101));
        par[t][TP_AP2] = (uint8_t)(6 + R(122)), par[t][TP_AP3] = (uint8_t)(one(2) ? 127 : R(128));
    }
    if (par[t][TP_PLAYER] == PL_HARM)
        par[t][TP_P1] = (uint8_t)R(NHARM), par[t][TP_P2] = (uint8_t)R(NHARM), par[t][TP_P3] = (uint8_t)R(NHARM), par[t][TP_P4] = (uint8_t)R(128);
}
static void rnd_scene(int k)
{
    scene_t *sc = &P.scene[k];
    sc->used = 1;
    for (int t = 0; t < NSEQT; t++)
        sc->pat[t] = (uint8_t)(t < NTRK && one(9) ? PAT_NONE : one(20) ? 9 : R(3));
    sc->mute = (uint16_t)(one(3) ? rnd() & rnd() & 0x7FFu : 0);
    sc->brain_key = (uint8_t)R(12);
    sc->brain_scale = (uint8_t)R(NBS);
    sc->brain_deg = (uint8_t)(int8_t)pick(-7, 7);
    sc->weave = (uint8_t)R(2);
    for (int i = 0; i < NKITM; i++)
        sc->kmute[i] = (uint16_t)(one(3) ? rnd() & rnd() & KIT_ALL : 0);
    P.scene_mod[k] = (uint8_t)(one(2) ? 0 : pick(1, 3));
}
static void project(int busy)
{
    patterns_init(&P);
    memset(par, 0, sizeof par);
    for (int t = 0; t < NALLTRK; t++)
        for (int k = 0; k < NTP; k++)
            par[t][k] = (uint8_t)(t < NTRK ? R(128) : 0);
    for (int i = 0; i < 32; i++)
        mst[i] = (uint8_t)R(128);
    for (int t = 0; t < NTRK; t++) {
        par[t][TP_ENGINE] = ENG[R((int)sizeof ENG)];
        par[t][TP_BRAIN] = (uint8_t)(one(2) ? 0 : R(NBM));
        par[t][TP_CHAN] = (uint8_t)(one(2) ? 0 : R(34));
        par[t][TP_KNOTE] = (uint8_t)(par[t][TP_ENGINE] == EG_DRUMLINE ? pick(-12, 24) : par[t][TP_KNOTE]);
        par[t][TP_E2] = (uint8_t)(par[t][TP_ENGINE] == EG_SLICE ? R(5) : par[t][TP_E2]);
        rnd_player(t);
    }
    par[AUX_BRAIN][TP_E1] = (uint8_t)(one(2) ? 0 : R(NTRK + 2));
    par[AUX_BRAIN][TP_E2] = (uint8_t)R(12);
    par[AUX_BRAIN][TP_E3] = (uint8_t)R(NBS);
    par[AUX_BRAIN][TP_E4] = (uint8_t)(one(2) ? 0 : R(NTRK + 2));
    par[AUX_BRAIN][TP_BSNAP] = (uint8_t)R(2);
    for (int i = 0; i < NHIT; i++) {
        hit_t *ht = &P.hit[i];
        ht->cond = (uint8_t)rnd_cond();
        rnd_comp(&ht->comp, &ht->cval, 2);
        rnd_comp(&ht->comp2, &ht->cval2, 4);
    }
    for (int i = 0; i < NTCOND; i++)
        P.tcond[i] = (uint8_t)rnd_cond();
    for (int t = 0; t < NSEQT; t++)
        for (int k = 0; k < 3; k++)
            if (t == AUX_PUNCH ? one(3) : t == AUX_BRAIN ? one(2) : R(8) < busy)
                rnd_pattern(t, k);
    rnd_lanes();
    for (int k = 0; k < 3; k++) {
        md_len_set(&P.mod[k], pick(1, 40));
        P.mod[k].scale = (uint8_t)pick(TS_1, one(3) ? NTS - 1 : TS_2);
        P.weave[k].len = (uint8_t)(16 * pick(1, 4));
        for (int i = 0; i < WV_NSTEP; i++)
            if (one(12)) {
                const uint32_t m = rnd() & rnd() & 0x3FFu;
                P.weave[k].st[i].m0 = (uint8_t)m;
                P.weave[k].st[i].m1 = (uint8_t)(m >> 8);
                P.weave[k].st[i].len = (uint8_t)R(8);
            }
    }
    for (int k = 0; k < 6; k++)
        rnd_scene(k);
    P.song.len = (uint8_t)(one(2) ? 0 : pick(1, 6));
    P.song.loop = (uint8_t)!one(4);
    P.song.meter = (uint8_t)(one(3) ? R(NMETER) : 0);
    for (int i = 0; i < P.song.len; i++) {
        song_slot_t *sl = &P.song.slot[i];
        sl->scene = (uint8_t)R(6) & 31u;
        sl->rise = (uint8_t)(one(3) ? R(4) : 0) & 3u;
        sl->rep = (uint8_t)pick(1, 3) & 127u;
        slot_tail_set(sl, one(2) ? R(4) : 0);
    }
    seq_init(&S, &P, par);
    S.mst = mst;
    S.groove_type = (uint8_t)R(NGROOVE);
    S.clock = (uint8_t)R(SEQ_NCLK);
    S.bpm = (float)(one(4) ? pick(20, 300) : pick(80, 180)) + (float)R(10) * 0.1f;
    S.metronome = (uint8_t)R(SEQ_NMETRO);
    S.send_notes = (uint8_t)R(2);
    S.song_on = (uint8_t)one(2);
    S.loop_free = (uint8_t)one(3);
    S.rec_target = (uint8_t)R(NSEQT);
    S.rec_replace = (uint8_t)one(3);
    S.rec_extend = (uint8_t)one(3);
    S.rec_auto = (uint8_t)one(3);
    for (int t = 0; t < NSEQT; t++) {
        S.wv_from[t] = (uint8_t)R(NSEQT + 1);
        S.wv_pat[t] = (uint8_t)R(3);
        S.wv_rule[t] = (uint8_t)R(NWV);
        S.t[t].perc = (uint8_t)(one(3) ? pick(1, 2) : 0);
    }
    S.wv_always = (uint16_t)(one(4) ? rnd() & rnd() & 0x3FFu : 0);
    for (int t = 0; t < NTRK; t++) {
        S.player[t].arp_chords = (uint8_t)one(4);
        S.player[t].arp_steps = (uint8_t)(one(2) ? 0 : pick(1, 16));
    }
}

/* ------------------------------------------------------------- the hands --- */
static uint8_t down[NTRK][8], bdown, pdown[2];
static int8_t paim[2];
static uint32_t tick_at, tick_len;                       /* a clock in: samples to its next tick, between two */
static int clocked;
static void a_key(void)
{
    const int t = R(NTRK), i = R(8), kit = par[t][TP_ENGINE] == EG_DRUMLINE;
    if (down[t][i]) {
        (one(5) ? seq_key_midi : seq_key)(&S, t, down[t][i], 0, 0);
        down[t][i] = 0;
    } else {
        down[t][i] = (uint8_t)(kit ? pick(1, NDRUM) : pick(36, 84));
        (one(5) ? seq_key_midi : seq_key)(&S, t, down[t][i], 1, pick(1, 127));
    }
}
static void a_edit(void)
{
    const int t = R(NSEQT), k = R(3), l = R(NLANE);
    tpat_t *tp = &P.pat[t][k];
    switch (R(12)) {
    case 0: tp_len_set(tp, pick(1, 40)); break;
    case 1: tp->scale = (uint8_t)(R(NTS) | (tp->scale & 0x30)); break;
    case 2: tp->scale = (uint8_t)((tp->scale & 15) | R(4) << 4); break;
    case 3: tp->lstart = (uint8_t)R(tp_len(tp)), tp->lend = (uint8_t)R(tp_len(tp)); break;
    case 4: rnd_step(t, pat_stw(&P, tp, R(tp_len(tp))), 5); break;
    case 5: { step_t *st = pat_stw(&P, tp, R(tp_len(tp))); *st = STEP_NONE; break; }
    case 6: lane_clear(P.lane, l); break;
    case 7: rnd_lanes(); break;
    case 8: if (P.lane[l].used) P.lane[l].val[R(64)] = (uint8_t)R(128); break;
    case 9: tp->groove = (int8_t)pick(-99, 99), tp->shape = (uint8_t)R(101); break;
    case 10: pattern_clear_locks(P.lane, t, k); break;
    default: P.scene[R(6)].pat[t] = (uint8_t)(t < NTRK && one(4) ? PAT_NONE : R(3)); break;
    }
}
static void a_knob(void)
{
    const int t = R(NTRK), p = lock_param(t);
    switch (R(12)) {
    case 0: case 1: rnd_player(t); break;
    case 2: par[t][TP_P1] = (uint8_t)R(14); break;
    case 3: par[t][TP_P4] = (uint8_t)R(2); break;
    case 4: par[t][TP_BRAIN] = (uint8_t)R(NBM); break;
    case 5: par[AUX_BRAIN][TP_E1 + R(4)] = (uint8_t)R(12); break;
    case 6: S.t[t].perc = (uint8_t)R(3); break;
    case 7: if (one(4)) par[t][TP_ENGINE] = ENG[R((int)sizeof ENG)]; break;
    case 8: S.bpm = (float)pick(40, 240) + (float)R(10) * 0.1f; break;
    case 9: S.groove_type = (uint8_t)R(NGROOVE); break;
    case 10: S.mod_edit = 1; break;
    default: if (p < NTP) { par[t][p] = (uint8_t)R(p == TP_PLAYER ? NPL : 128); seq_mod_hand(&S, t, p); } break;
    }
}
static void hands(void)
{
    if (one(6))
        a_key();
    if (one(20)) {
        const int fx = R(12) + (one(2) ? PX_MEL : 0), w = R(2);
        if (pdown[w]) {
            seq_punch_key(&S, pdown[w] - 1, 0, paim[w]);
            pdown[w] = 0;
        } else {
            pdown[w] = (uint8_t)(fx + 1);
            paim[w] = (int8_t)(one(2) ? -1 : R(NTRK));
            seq_punch_key(&S, fx, 1, paim[w]);
        }
    }
    if (one(400))
        for (int i = 0; i < NPUNCH_FX; i++)
            seq_punch_key(&S, i, 0, -1);
    if (one(40)) {
        seq_brain_key(&S, bdown ? bdown : pick(40, 80), !bdown);
        bdown = bdown ? 0 : 60;
    }
    if (one(60))
        a_knob();
    if (one(80))
        a_edit();
    if (one(90))
        S.mute = (uint16_t)(one(2) ? 0 : S.mute ^ 1u << R(NSEQT + 1));
    if (one(150))
        S.kmute[R(NKITM)] ^= (uint16_t)(1u << R(NDRUM));
    if (one(120))
        seq_pedal(&S, R(NTRK), R(2));
    if (one(150))
        seq_cue_scene(&S, R(6), one(2) ? 0 : one(3) ? 1 : one(2) ? 2 : 4);
    if (one(400))
        seq_set_scene(&S, R(6));
    if (one(150))
        seq_cue_pattern(&S, R(NSEQT), R(3));
    if (one(200))
        seq_bar_go(&S, R(NSEQT), one(3) ? SEQ_GO_ON : R(16), one(2) ? 0 : R(8), one(2) ? 0 : pick(8, 16));
    if (one(250))
        S.wv_live = (uint16_t)(one(2) ? 0 : rnd() & rnd() & 0x3FFu);
    if (one(300)) {
        const int t = R(NTRK);
        one(2) ? seq_key_all_off(&S, t) : seq_keys_let_go(&S, t);
        memset(down[t], 0, sizeof down[t]);
    }
    if (one(900))
        seq_midi_notes_off(&S);
    if (one(500))
        seq_rec(&S, R(3));
    if (one(900))
        S.count_in = (uint8_t)R(3);
    if (S.rec && one(60))
        seq_rec_knob(&S, R(NSEQT), lock_param(0), R(128));
    if (one(300)) {
        uint8_t n[4] = {(uint8_t)pick(40, 50), (uint8_t)pick(51, 60), (uint8_t)pick(61, 70), (uint8_t)pick(71, 80)};
        one(2) ? seq_maestro_record(&S, R(NTRK), n, pick(1, 4)) : (void)seq_step_add_notes(&S, R(NTRK), R(16), n, 1, 90);
    }
    if (one(300))
        (void)seq_step_rec(&S, R(NSEQT), R(16), pick(1, 90), 100);
    if (one(1200))
        S.song_on = (uint8_t)R(2);
    if (one(1500))
        P.song.meter = (uint8_t)R(NMETER);
    if (S.playing ? one(900) : one(60))
        switch (R(8)) {
        case 0: seq_stop(&S); break;
        case 1: seq_continue(&S); break;
        case 2: seq_start(&S, 0); break;
        case 3: seq_start_at(&S, R(NSEQT), R(32)); break;
        case 4: seq_song_position(&S, R(200)); seq_continue(&S); break;
        case 5: if (P.song.len) seq_loop_change(&S, R(P.song.len), 1 << R(3)); break;
        case 6: seq_stop(&S); seq_start(&S, 1); break;
        default: seq_start(&S, 1); break;
        }
}
/* a clock in: it comes, wanders, stops, comes back; Start and Stop with it */
static void clock_in(uint32_t n)
{
    if (one(clocked ? 1500 : 500)) {
        clocked = !clocked;
        tick_len = (uint32_t)(44100.0f * 60.0f / 24.0f / (float)pick(70, 200));
        tick_at = (uint32_t)R(1000);
        if (clocked && one(2)) {
            seq_ext_start(&S);
            seq_start(&S, 1);
        }
    }
    if (!clocked)
        return;
    if (one(300))
        tick_len = tick_len * (uint32_t)pick(97, 103) / 100u;
    for (tick_at += n / 16u ? (uint32_t)R((int)(n / 16u)) : 0u; tick_at < n; tick_at += tick_len)
        if (seq_ext_from(&S, 1, 1))
            seq_ext_clock(&S);
    tick_at -= n;
}

/* ------------------------------------------------------------- the blocks --- */
static void ask(void)                                    /* what the pages and the engine read */
{
    float f = seq_song_six(&S, 64);
    uint32_t u;
    memcpy(&u, &f, 4);
    mix(u);
    for (int t = 0; t < NSEQT; t++) {
        mix((uint32_t)seq_rec_pos(&S, t)), mix(seq_step_q8(&S, t));
        mix(seq_punch_mask(&S, t)), mix((uint32_t)seq_is_perc(&S, t) | (uint32_t)punch_group_of(&S, t) << 1);
    }
    mix((uint32_t)seq_cue_left(&S)), mix((uint32_t)seq_bar_step(&S)), mix((uint32_t)seq_brain_root(&S));
    mix((uint32_t)seq_mod_value(&S, R(NTRK), TP_CUT));
}
#ifdef SEQ_RUN                                           /* (this tree's: its timers wait for run_q8, seq.c count) */
#define RUN S.run_q8
#else
#define RUN 0u
#endif
static uint32_t at(uint32_t v) { return v == 0xFFFFFFFFu ? v : v > RUN ? v - RUN : 0u; }
static void state(void)                                  /* what the next event comes from */
{
    for (int t = 0; t < NSEQT; t++) {
        const seq_trk_t *r = &S.t[t];
        mix(r->pos), mix(r->started), mix(r->stall), mix(r->ratchet), mix(r->loop_on), mix(r->fill_on), mix(r->none), mix(r->off_mask);
        mix(r->pass), mix(r->jump_to), mix(at(r->to_next)), mix(at(r->sub_to_next)), mix(r->step_q8), mix(r->age + RUN), mix((uint32_t)r->off_q8);
        mix(r->origin_h8), mix(r->nstep), mix(r->rng), mix(r->st_seed_pit), mix(r->st_seed_rh), mix(r->grid_h), mix(r->grid_len);
        mix(r->bend_on), mix(r->skip_pos), mix(r->ext_ticks), mix(r->echo_gain), mix(r->loop_from), mix(r->loop_span), mix(r->nfill);
        for (uint32_t m = r->off_mask; m; m &= m - 1u) {
            const seq_off_t *e = &r->off[__builtin_ctz(m)];
            mix(at(e->off_at)), mix(e->tag), mix(e->kind), mix(e->note);
        }
    }
    for (int t = 0; t < NTRK; t++) {
        const player_t *p = &S.player[t];
        mix(at(p->arp_to_next)), mix(at(p->arp_to_off)), mix(at(p->roll_to_next)), mix(at(p->sroll_to_next)), mix(at(p->sq_to_off)), mix(p->arp_i);
        mix(p->nheld), mix(p->arp_note), mix(p->nsounding), mix(p->latched), mix(p->nphys), mix(p->type_seen), mix(p->latch_seen);
        mix(p->arp_sp), mix(p->arp_first), mix(p->arp_free), mix(p->arp_st), mix(p->nsq), mix(p->nsroll), mix(p->sent[1] ^ p->sent[2]);
        for (int i = 0; i < 10; i++)
            mix(S.pl_lock[t][i]);
        for (uint32_t m = S.ksub[t]; m; m &= m - 1u)
            mix(at(S.krt[t][__builtin_ctz(m)].sub));
    }
    for (int i = 0; i < NLANE; i++) {
        mix(S.lrt[i].applied), mix(S.lrt[i].ramp);
        if (S.lrt[i].ramp)
            mix(S.lrt[i].age), mix(S.lrt[i].len), mix(S.lrt[i].hold);
    }
    for (int i = 0; i < 8; i++)
        if (S.rec_note[i])
            mix(S.rec_age[i] + RUN), mix(S.rec_note[i]);
    mix(S.rng), mix(S.six_to_next), mix(S.step_tick), mix((uint32_t)S.clk_to_next), mix(S.playing), mix(S.scene), mix(S.song_pos);
    mix(S.song_rep), mix(S.in_bar), mix(S.bar16), mix(S.brain_deg), mix(S.brain_chord), mix(S.brain_key), mix(S.brain_scale);
    mix(S.brain_route), mix(S.brain_src), mix(S.brain_link), mix(S.punch_keys), mix(S.punch_seq), mix(S.to_change), mix(S.mute);
    mix(S.mod_pos), mix(S.mod_own), mix(S.mod_held), mix(S.mod_n), mix(S.mod_pat), mix(S.wv_rec), mix(S.rise_at), mix(S.rise_kind);
    mix(S.cut), mix(S.ext), mix(S.pll), mix((uint32_t)S.pll_slew), mix(S.ext_since), mix(S.crop_dirty), mix(S.rec_wait), mix(S.count_in);
    for (int t = 0; t < NSEQT; t++)
        mix(S.ppat[t]), mix(S.pcue[t]);
}
static uint32_t stretch(uint32_t left)
{
    uint32_t k = seq_until_event(&S, left);
    mix(k);
    if (verbose)
        printf("%u.%u -- %u\n", (unsigned)blk, (unsigned)now, (unsigned)k);
    return k > left ? left : k ? k : 1u;
}
static void play(void)
{
    const int busy = pick(1, 8), ahead = !one(4), wild = !one(5), ext = one(3), even = one(2), len = one(5) ? 7000 : 1400;
    int la = 0;
    project(busy);
    memset(down, 0, sizeof down);
    bdown = pdown[0] = pdown[1] = 0;
    clocked = 0;
    if (ext)
        S.clock = SEQ_CLK_RECEIVE;
    S.sync_q8 = one(3) ? (int32_t)pick(-4000, 4000) << 4 : 0;
    seq_start(&S, 1);
    for (blk = 0; (int)blk < len; blk++) {
        const uint32_t n = even ? 256u : (uint32_t)pick(1, 256);
        uint32_t done = 0;
        now = 0;
        if (wild)
            hands();
        S.in_lead = la ? S.ahead : 0u;
        if (ext)
            clock_in(n);
        if (la)
            seq_keys_live(&S, n << 8, &SINK);
        else
            seq_advance(&S, 0, &SINK);
        if (!la)
            while (done < n) {
                uint32_t k;
                if (wild && one(60))                      /* (a key waiting: it cuts the stretch) */
                    a_key();
                k = stretch(n - done);
                done += k;
                now = done;
                seq_advance(&S, k, &SINK);
                if (done < n && wild && one(12)) {        /* MIDI in, at its frame */
                    a_key();
                    seq_advance(&S, 0, &SINK);
                }
            }
        else if (wild && one(12)) {
            a_key();
            S.ahead = 100u << 8;
            seq_keys_live(&S, S.ahead, &SINK);
        }
        la = 0;
        if (ahead && S.playing && (!S.ext || S.pll) && !S.ext_pending) {   /* the next block, ahead */
            now = 1000;
            seq_advance(&S, 0, &SINK);
            for (done = 0; done < n; ) {
                const uint32_t k = stretch(n - done);
                done += k;
                now = 1000u + done;
                seq_advance(&S, k, &SINK);
            }
            la = 1;
            S.ahead = n << 8;
        } else
            S.ahead = 0;
        ask();
        state();
        if (verbose)
            printf("%u state %016llx\n", (unsigned)blk, (unsigned long long)h);
    }
    for (size_t i = 0; i < sizeof P; i++)                 /* what the recording wrote */
        mix(((const uint8_t *)&P)[i]);
}
int main(int argc, char **argv)
{
    const uint32_t from = argc > 1 ? (uint32_t)atoi(argv[1]) : 1u, n = argc > 2 ? (uint32_t)atoi(argv[2]) : 100u;
    verbose = argc > 3;
    for (uint32_t i = from; i < from + n; i++) {
        rs = i * 2654435761u | 1u;
        h = 14695981039346656037ULL;
        nev = 0;
        lane_epoch = 0;
        play();
        printf("%u %016llx %u events\n", (unsigned)i, (unsigned long long)h, (unsigned)nev);
    }
    if (!verbose) {
        fprintf(stderr, "events:");
        for (int i = 0; i < 13; i++)
            fprintf(stderr, " %u", (unsigned)kinds[i]);
        fprintf(stderr, "\n");
    }
    return 0;
}
