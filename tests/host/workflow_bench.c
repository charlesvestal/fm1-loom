/* SPDX-License-Identifier: MPL-2.0 */
/* Rigorous multi-engine, note-burst, 1-vs-2-core, drumline, FX, master, and dense 8-track sequencer
 * bit-exact hash + retired-instruction benchmark suite for safe firmware optimization.
 *
 * Each case prints one tab-separated row:
 *   CASE  <name>  <fnv64_hex>  <energy>  <best_ins_per_unit>  <peak_ins_per_unit>  <best_ns_per_unit>  <unit>
 *
 * Also checks 1-core vs 2-core synth_render split equivalence (bit-exact; exits 1 on mismatch).
 * Nothing here plays audio. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "synth.h"
#include "drumline.h"
#include "fx.h"
#include "fastmath.h"
#include "breaks.h"
#include "bass303.h"
#include "d909.h"
#include "seq.h"
#include "instr_count.h"

#define BN 256
#define PASSES 3

uint32_t pat_lock(void) { return 0; }
void pat_unlock(uint32_t f) { (void)f; }

static uint64_t g_h;
static double g_energy;
static volatile float g_sink;

static void hash_reset(void)
{
    g_h = 1469598103934665603ull;
    g_energy = 0.0;
}

static void hash_u32(uint32_t u)
{
    for (int k = 0; k < 4; k++) {
        g_h ^= (u >> (8 * k)) & 0xFFu;
        g_h *= 1099511628211ull;
    }
}

static void hash_floats(const float *x, int n)
{
    for (int i = 0; i < n; i++) {
        uint32_t u;
        memcpy(&u, &x[i], 4);
        g_energy += (double)x[i] * (double)x[i];
        hash_u32(u);
    }
}

static void report_case(const char *name, uint64_t h, double energy,
                        double best_ins, double peak_ins, double best_ns, const char *unit)
{
    printf("CASE\t%-28s\t%016llx\t%.6g\t%.2f\t%.2f\t%.2f\t%s\n",
           name, (unsigned long long)h, energy, best_ins, peak_ins, best_ns, unit);
}

/* Warm up CPU boost clock (~150 ms) so early cases don't measure cold DVFS clocks */
static void cpu_warmup(void)
{
    volatile uint32_t x = 1u;
    uint64_t t0 = ns_now();
    while (ns_now() - t0 < 150000000ull)
        x = x * 1664525u + 1013904223u;
    g_sink += (float)(x & 1u);
}

/* ---- Synth & 1-vs-2 core verification ---- */
static uint8_t par[NALLTRK][NTP];
static _Alignas(16) uint8_t smem[SYNTH_BYTES];
static synth_t *SY = (synth_t *)smem;
static float L[BN], R[BN], S1[BN], S2[BN];
static float L2[BN], R2[BN], S12[BN], S22[BN];

static void setup_engine_par(int eng)
{
    for (int t = 0; t < NALLTRK; t++)
        memset(par[t], 0, NTP);
    for (int t = 0; t < NTRK; t++)
        sound_default(par[t], eng);
    par[0][TP_VMODE] = (eng == EG_ACID) ? VM_LEGATO : VM_POLY;
    par[0][TP_RES] = 75;
    par[0][TP_FENV] = 85;
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LDEST] = LD_FILTER;
    par[0][TP_LAMT] = 80;
    par[0][TP_CTYPE] = EF_DRIVE;
    par[0][TP_CAMT] = 60;
    par[0][TP_CTONE] = 64;
    par[0][TP_CMIX] = 90;
    par[0][TP_SEND1] = 55;
    par[0][TP_SEND2] = 35;
    if (eng == EG_SAMPLE) {
        par[0][TP_E1] = 4;
        par[0][TP_E2] = 0;
        par[0][TP_E3] = 127;
        par[0][TP_E4] = SM_LOOP;
    }
}

static void bench_synth_engine(int eng)
{
    static const int CHORD[6] = {48, 52, 55, 60, 64, 67};
    char name[48];
    uint64_t saved_h = 0;
    double saved_e = 0.0;
    double best_ins = 1e18, peak_ins = 1e18, best_ns = 1e18;
    const int nblocks = 120;

    snprintf(name, sizeof name, "eng_%s", EG_NAME[eng]);
    for (int pass = 0; pass < PASSES; pass++) {
        uint64_t sum_i = 0, sum_n = 0, pk_i = 0;
        setup_engine_par(eng);
        synth_init(SY, par);
        synth_tempo(SY, 124.0f);
        if (pass == 0)
            hash_reset();
        for (int k = 0; k < 6; k++)
            synth_note_on(SY, 0, CHORD[k], 90 + (k * 5), 0, (uint32_t)(k + 1));
        for (int b = 0; b < nblocks; b++) {
            if (b == 45)
                synth_lock(SY, 0, TP_CUT, 28);
            if (b == 70) {
                synth_lock(SY, 0, TP_CUT, LOCK_NONE);
                synth_note_off(SY, 0, 1);
                synth_note_on(SY, 0, 72, 115, 30, 7);
            }
            if (b == 95) {
                for (int k = 2; k <= 7; k++)
                    synth_note_off(SY, 0, (uint32_t)k);
            }
            memset(L, 0, sizeof L); memset(R, 0, sizeof R);
            memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
            uint64_t i0 = instr_now(), n0 = ns_now();
            synth_prepare(SY, BN);
            synth_render(SY, NVOICE / 2, NVOICE, L, R, S1, S2, BN);
            synth_render(SY, 0, NVOICE / 2, L, R, S1, S2, BN);
            uint64_t di = instr_now() - i0, dn = ns_now() - n0;
            sum_i += di;
            sum_n += dn;
            if (di > pk_i)
                pk_i = di;
            g_sink += L[7] + R[13];
            if (pass == 0) {
                hash_floats(L, BN); hash_floats(R, BN);
                hash_floats(S1, BN); hash_floats(S2, BN);
            }
        }
        if (pass == 0) {
            saved_h = g_h;
            saved_e = g_energy;
        }
        double avg_i = (double)sum_i / ((double)nblocks * BN);
        double pk_is = (double)pk_i / (double)BN;
        double avg_n = (double)sum_n / ((double)nblocks * BN);
        if (avg_i < best_ins) best_ins = avg_i;
        if (pk_is < peak_ins) peak_ins = pk_is;
        if (avg_n < best_ns) best_ns = avg_n;
    }
    report_case(name, saved_h, saved_e, best_ins, peak_ins, best_ns, "ins/samp");
}

/* Stress synth_note_on / synth_note_off / voice stealing / poly + mono + legato paths */
static void bench_note_burst(const char *name, int vmode, int ntracks)
{
    uint64_t saved_h = 0;
    double saved_e = 0.0;
    double best_ins = 1e18, peak_ins = 1e18, best_ns = 1e18;
    const int steps = 160;
    static const int ENGS[4] = {EG_KNIT, EG_RAYON, EG_CANE, EG_ACID};

    for (int pass = 0; pass < PASSES; pass++) {
        uint64_t sum_i = 0, sum_n = 0, pk_i = 0;
        for (int t = 0; t < NALLTRK; t++)
            memset(par[t], 0, NTP);
        for (int t = 0; t < NTRK; t++) {
            sound_default(par[t], ENGS[t % 4]);
            if (ENGS[t % 4] != EG_ACID)
                par[t][TP_VMODE] = (uint8_t)vmode;
        }
        synth_init(SY, par);
        synth_tempo(SY, 140.0f);
        if (pass == 0)
            hash_reset();
        uint32_t tag = 1;
        for (int s = 0; s < steps; s++) {
            memset(L, 0, sizeof L); memset(R, 0, sizeof R);
            memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
            uint64_t i0 = instr_now(), n0 = ns_now();
            for (int t = 0; t < ntracks; t++) {
                int note = 36 + ((s * 7 + t * 5) % 36);
                synth_note_on(SY, t, note, 80 + ((s + t) & 31), (s & 3) ? 0 : 25, tag);
                if (s > 0 && (s & 1))
                    synth_note_off(SY, t, tag - (uint32_t)ntracks);
                tag++;
            }
            synth_prepare(SY, 64);
            synth_render(SY, 0, NVOICE, L, R, S1, S2, 64);
            uint64_t di = instr_now() - i0, dn = ns_now() - n0;
            sum_i += di;
            sum_n += dn;
            if (di > pk_i)
                pk_i = di;
            g_sink += L[3];
            if (pass == 0) {
                hash_floats(L, 64); hash_floats(R, 64);
            }
        }
        if (pass == 0) {
            saved_h = g_h;
            saved_e = g_energy;
        }
        double avg_i = (double)sum_i / (double)steps;
        double pk_is = (double)pk_i;
        double avg_n = (double)sum_n / (double)steps;
        if (avg_i < best_ins) best_ins = avg_i;
        if (pk_is < peak_ins) peak_ins = pk_is;
        if (avg_n < best_ns) best_ns = avg_n;
    }
    report_case(name, saved_h, saved_e, best_ins, peak_ins, best_ns, "ins/burst");
}

/* Verify 1-core vs 2-core split synth_render produces bit-identical float PCM */
static void check_one_vs_two_cores(void)
{
    static _Alignas(16) uint8_t smem2[SYNTH_BYTES];
    synth_t *SY2 = (synth_t *)smem2;
    static const int ENGS[4] = {EG_KNIT, EG_RAYON, EG_JACQUARD, EG_VOILE};

    for (int t = 0; t < NALLTRK; t++)
        memset(par[t], 0, NTP);
    for (int t = 0; t < NTRK; t++)
        sound_default(par[t], ENGS[t % 4]);
    synth_init(SY, par);
    synth_init(SY2, par);
    synth_tempo(SY, 120.0f);
    synth_tempo(SY2, 120.0f);

    for (int t = 0; t < 4; t++) {
        synth_note_on(SY, t, 48 + t * 4, 100, 0, (uint32_t)(t * 2 + 1));
        synth_note_on(SY, t, 55 + t * 4, 95, 0, (uint32_t)(t * 2 + 2));
        synth_note_on(SY2, t, 48 + t * 4, 100, 0, (uint32_t)(t * 2 + 1));
        synth_note_on(SY2, t, 55 + t * 4, 95, 0, (uint32_t)(t * 2 + 2));
    }
    for (int b = 0; b < 40; b++) {
        memset(L, 0, sizeof L); memset(R, 0, sizeof R); memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
        memset(L2, 0, sizeof L2); memset(R2, 0, sizeof R2); memset(S12, 0, sizeof S12); memset(S22, 0, sizeof S22);
        synth_prepare(SY, BN);
        synth_render(SY, 0, NVOICE, L, R, S1, S2, BN);
        synth_prepare(SY2, BN);
        synth_render(SY2, 0, NVOICE / 2, L2, R2, S12, S22, BN);
        synth_render(SY2, NVOICE / 2, NVOICE, L2, R2, S12, S22, BN);
        if (memcmp(L, L2, sizeof L) || memcmp(R, R2, sizeof R) ||
            memcmp(S1, S12, sizeof S1) || memcmp(S2, S22, sizeof S2)) {
            fprintf(stderr, "FAIL cores_split: 1-core vs 2-core audio mismatch at block %d\n", b);
            exit(1);
        }
    }
    printf("CHECK\tcores_split\tOK\n");
}

/* ---- Drumline + 909 ---- */
static uint8_t dpar[NTP];
static _Alignas(8) uint8_t dbuf[DRUMLINE_BYTES];
static drumline_t *DL = (drumline_t *)dbuf;
static uint8_t res909[96 * 1024];
static uint32_t res909_len;
static const uint8_t *get_res909(uint32_t *len)
{
    *len = res909_len;
    return res909_len ? res909 : 0;
}

static void bench_drum_workflow(const char *name, int use_909)
{
    uint64_t saved_h = 0;
    double saved_e = 0.0;
    double best_ins = 1e18, peak_ins = 1e18, best_ns = 1e18;
    const int nblocks = 160;

    for (int pass = 0; pass < PASSES; pass++) {
        uint64_t sum_i = 0, sum_n = 0, pk_i = 0;
        memset(dpar, 0, sizeof dpar);
        for (int s = 0; s < DL_NSOUND; s++)
            for (int k = 0; k < DP_N; k++)
                dpar[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
        if (use_909) {
            static const uint8_t M9[8] = {DM_909KICK, DM_909SNARE, DM_909CH, DM_909OH, DM_909CLAP, DM_909TOM, DM_909RIM, DM_909RIDE};
            for (int s = 0; s < 8; s++) {
                dpar[TP_DRUM(s, DP_MODEL)] = M9[s];
                for (int k = 0; k < 4; k++)
                    dpar[TP_DRUM(s, DP_K1 + k)] = DM_DEFAULT[M9[s]][k];
            }
        }
        dpar[TP_R] = 64;
        dpar[TP_S] = 10;
        drumline_init(DL, dpar);
        drumline_filter(DL, FT_DYNAMIC, 32, 72, 60, 108);
        if (pass == 0)
            hash_reset();
        for (int b = 0; b < nblocks; b++) {
            if ((b & 7) == 0) drumline_hit(DL, 0, 120, 0, 0, 0);
            if ((b & 15) == 8) drumline_hit(DL, 1, 110, 0, 0, 0);
            if ((b & 3) == 0) drumline_hit(DL, 2, 85, 0, 0, 0);
            if ((b & 31) == 20) drumline_hit(DL, 3, 95, 0, 0, 0);
            if ((b & 31) == 12) drumline_hit(DL, 4, 105, 0, 0, 0);
            if ((b & 31) == 28) drumline_hit(DL, 7, 90, 0, 0, 0);
            memset(L, 0, sizeof L); memset(R, 0, sizeof R);
            memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
            uint64_t i0 = instr_now(), n0 = ns_now();
            drumline_render(DL, L, R, S1, S2, 64);
            uint64_t di = instr_now() - i0, dn = ns_now() - n0;
            sum_i += di;
            sum_n += dn;
            if (di > pk_i)
                pk_i = di;
            g_sink += L[5];
            if (pass == 0) {
                hash_floats(L, 64); hash_floats(R, 64);
            }
        }
        if (pass == 0) {
            saved_h = g_h;
            saved_e = g_energy;
        }
        double avg_i = (double)sum_i / ((double)nblocks * 64.0);
        double pk_is = (double)pk_i / 64.0;
        double avg_n = (double)sum_n / ((double)nblocks * 64.0);
        if (avg_i < best_ins) best_ins = avg_i;
        if (pk_is < peak_ins) peak_ins = pk_is;
        if (avg_n < best_ns) best_ns = avg_n;
    }
    report_case(name, saved_h, saved_e, best_ins, peak_ins, best_ns, "ins/samp");
}

/* ---- FX sends + Master bus ---- */
static _Alignas(8) uint8_t fxb1[FXSLOT_BYTES], fxb2[FXSLOT_BYTES], msb[MASTER_BYTES];
static fxslot_t *FX1 = (fxslot_t *)fxb1, *FX2 = (fxslot_t *)fxb2;
static master_t *MS = (master_t *)msb;

static void bench_fx_master_workflow(void)
{
    static float in1[BN], in2[BN], pl[BN], pr[BN], ml[BN], mr[BN];
    uint64_t saved_h = 0;
    double saved_e = 0.0;
    double best_ins = 1e18, peak_ins = 1e18, best_ns = 1e18;
    const int nblocks = 160;

    for (int pass = 0; pass < PASSES; pass++) {
        uint64_t sum_i = 0, sum_n = 0, pk_i = 0;
        uint8_t o1[9], o2[9];
        static const uint8_t kd[4] = {83, 64, 56, 64}, kr[4] = {100, 40, 44, 72};
        fx_init(FX1); fx_init(FX2); master_init(MS);
        fx_pick_slot(FXT_DELAY, kd, 127, 0, 0, o1);
        fx_set(FX1, o1[0], o1 + 1, o1 + 5);
        fx_tempo(FX1, 124.0f);
        int n1 = efx_need(o1[0], 0, 1);
        while (fx_memory(FX1, efx_pool[0], n1)) ;
        fx_pick_slot(FXT_REVERB, kr, 127, 0, 0, o2);
        fx_set(FX2, o2[0], o2 + 1, o2 + 5);
        fx_tempo(FX2, 124.0f);
        int n2 = efx_need(o2[0], o2[5], 1);
        while (fx_memory(FX2, efx_pool[n1], n2)) ;
        master_set(MS, MS_EQ_LO, 80); master_set(MS, MS_EQ_HI, 76);
        master_set(MS, MS_COMP, 70); master_set(MS, MS_CLIP, 40);
        master_set(MS, MS_CTYPE, EF_TAPE); master_set(MS, MS_CAMT, 55); master_set(MS, MS_CMIX, 80);
        while (master_memory(MS, efx_pool[n1 + n2], master_need(MS))) ;
        if (pass == 0)
            hash_reset();
        uint32_t rng = 0x13579BDFu;
        for (int b = 0; b < nblocks; b++) {
            float env = (b < 80) ? 0.35f : 0.05f;
            for (int i = 0; i < BN; i++) {
                rng = rng * 1664525u + 1013904223u;
                float n = (float)(int32_t)rng * (1.0f / 2147483648.0f);
                float t = (float)(b * BN + i) * (1.0f / 44100.0f);
                pl[i] = env * n;
                pr[i] = env * (n * 0.8f);
                ml[i] = env * fm_sin_turns(t * 220.0f);
                mr[i] = env * fm_sin_turns(t * 277.18f);
                in1[i] = (pl[i] + ml[i]) * 0.5f;
                in2[i] = (pr[i] + mr[i]) * 0.5f;
            }
            memset(L, 0, sizeof L); memset(R, 0, sizeof R);
            uint64_t i0 = instr_now(), n0 = ns_now();
            fx_process(FX1, in1, ml, mr, BN);
            fx_process(FX2, in2, ml, mr, BN);
            master_process(MS, pl, pr, ml, mr, L, R, BN);
            uint64_t di = instr_now() - i0, dn = ns_now() - n0;
            sum_i += di;
            sum_n += dn;
            if (di > pk_i)
                pk_i = di;
            g_sink += L[9] + R[11];
            if (pass == 0) {
                hash_floats(L, BN); hash_floats(R, BN);
            }
        }
        if (pass == 0) {
            saved_h = g_h;
            saved_e = g_energy;
        }
        double avg_i = (double)sum_i / ((double)nblocks * BN);
        double pk_is = (double)pk_i / (double)BN;
        double avg_n = (double)sum_n / ((double)nblocks * BN);
        if (avg_i < best_ins) best_ins = avg_i;
        if (pk_is < peak_ins) peak_ins = pk_is;
        if (avg_n < best_ns) best_ns = avg_n;
    }
    report_case("fx_master_chain", saved_h, saved_e, best_ins, peak_ins, best_ns, "ins/samp");
}

/* ---- Dense 8-track multi-bar sequencer workflow (hashes every emitted event!) ---- */
static patterns_t GP;
static seq_t GS;
static uint32_t g_seq_t, g_seq_ev_cnt;

static void q_hash(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    g_seq_ev_cnt++;
    hash_u32((uint32_t)kind);
    hash_u32(g_seq_t);
    hash_u32((uint32_t)trk);
    hash_u32((uint32_t)a);
    hash_u32((uint32_t)b);
    hash_u32((uint32_t)c);
    hash_u32(tag);
}
static void q_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; q_hash(1, t, n, v, g, tag); }
static void q_off(void *x, int t, uint32_t tag) { (void)x; q_hash(2, t, 0, 0, 0, tag); }
static void q_drum(void *x, int t, int s, int v, int p, int sh, int lg) { (void)x; q_hash(3, t, s, v, p, (uint32_t)(sh | lg << 1)); }
static void q_lock(void *x, int t, int p, int v) { (void)x; q_hash(4, t, p, v, 0, 0); }
static void q_bend(void *x, int t, int c) { (void)x; q_hash(5, t, c, 0, 0, 0); }
static void q_punch(void *x, uint32_t d, uint32_t m) { (void)x; q_hash(6, -1, (int)d, (int)m, 0, 0); }
static void q_midi(void *x, uint8_t s, uint8_t d1, uint8_t d2) { (void)x; q_hash(7, -1, s, d1, d2, 0); }
static void q_step(void *x, int t, int s) { (void)x; q_hash(8, t, s, 0, 0, 0); }
static void q_scene(void *x, int sc) { (void)x; q_hash(9, -1, sc, 0, 0, 0); }
static void q_metro(void *x, int a) { (void)x; q_hash(10, -1, a, 0, 0, 0); }
static void q_pan(void *x, int t, int p) { (void)x; q_hash(11, t, p, 0, 0, 0); }
static void q_doff(void *x, int t, int s) { (void)x; q_hash(12, t, s, 0, 0, 0); }
static void q_ghost(void *x, int t, int s, int v) { (void)x; q_hash(13, t, s, v, 0, 0); }
static const seq_sink_t Q_SINK = {q_on, q_off, q_drum, q_lock, q_bend, q_punch, q_midi, q_step,
                                  q_scene, q_metro, q_pan, q_doff, q_ghost, 0};

static void bench_seq_dense_8trk(void)
{
    uint64_t saved_h = 0;
    double saved_ev = 0.0;
    double best_ins = 1e18, peak_ins = 1e18, best_ns = 1e18;
    /* 16 bars at 128 BPM = 16 * 1.875 s = 30 s = 1,323,000 samples (~5168 blocks of 256) */
    const uint32_t total_samp = 1323000u;

    for (int pass = 0; pass < PASSES; pass++) {
        patterns_init(&GP);
        for (int t = 0; t < NALLTRK; t++)
            memset(par[t], 0, NTP);
        par[0][TP_ENGINE] = EG_DRUMLINE;
        for (int t = 1; t < NTRK; t++)
            par[t][TP_ENGINE] = (uint8_t)(t == 2 ? EG_ACID : EG_KNIT);
        par[3][TP_PLAYER] = PL_ARP;
        par[3][TP_P1] = 2; par[3][TP_P2] = 1;

        /* Populate dense patterns on all 8 tracks + parameter locks + tricks */
        for (int s = 0; s < 16; s++) {
            step_t *kd = pat_stw(&GP, &GP.pat[0][0], s);
            if ((s & 3) == 0) kit_add(kd, 1);
            if (s == 4 || s == 12) kit_add(kd, 2);
            if ((s & 1) == 0) kit_add(kd, 3);
            if (s == 14) kit_add(kd, 4);
            kd->vel = (uint8_t)(90 + (s & 3) * 8);
        }
        for (int t = 1; t < NTRK; t++) {
            for (int s = 0; s < 16; s++) {
                if ((s + t) % 2 == 0) {
                    step_t *st = pat_stw(&GP, &GP.pat[t][0], s);
                    uint8_t ns[3] = {(uint8_t)(48 + t * 2 + (s % 5)), (uint8_t)(55 + t * 2), (uint8_t)(60 + t * 2)};
                    step_set_notes(st, ns, (t == 1 || t == 3) ? 3 : 1, 85 + (s * 3) % 35);
                    st->len = (uint8_t)(2 + (s & 3));
                    if (s == 8) {
                        st->comp = SC_MULTIPLY;
                        st->cval = 2;
                    }
                }
            }
            int ln = lane_alloc(GP.lane, t, 0, TP_CUT, 0);
            if (ln >= 0)
                for (int s = 0; s < 16; s++)
                    GP.lane[ln].val[s] = (uint8_t)(20 + s * 6);
        }
        seq_init(&GS, &GP, par);
        GS.clock = SEQ_CLK_INTERNAL;
        GS.bpm = 128.0f;
        seq_start(&GS, 1);

        hash_reset();
        g_seq_t = 0;
        g_seq_ev_cnt = 0;
        uint64_t sum_i = 0, sum_n = 0, pk_i = 0;
        uint32_t rem = total_samp;
        while (rem > 0) {
            uint32_t blk = rem > BN ? BN : rem;
            uint32_t left = blk;
            uint64_t i0 = instr_now(), n0 = ns_now();
            while (left > 0) {
                uint32_t k = seq_until_event(&GS, left);
                g_seq_t += k;
                seq_advance(&GS, k, &Q_SINK);
                left -= k;
            }
            uint64_t di = instr_now() - i0, dn = ns_now() - n0;
            sum_i += di;
            sum_n += dn;
            if (di > pk_i)
                pk_i = di;
            rem -= blk;
        }
        if (pass == 0) {
            saved_h = g_h;
            saved_ev = (double)g_seq_ev_cnt;
        }
        /* Report instructions per audio block (256 frames) */
        double nblks = (double)total_samp / (double)BN;
        double avg_i = (double)sum_i / nblks;
        double pk_ib = (double)pk_i;
        double avg_n = (double)sum_n / nblks;
        if (avg_i < best_ins) best_ins = avg_i;
        if (pk_ib < peak_ins) peak_ins = pk_ib;
        if (avg_n < best_ns) best_ns = avg_n;
    }
    report_case("seq_dense_8trk_16bar", saved_h, saved_ev, best_ins, peak_ins, best_ns, "ins/blk");
}

static void hash_str(const char *s)
{
    if (!s) {
        hash_u32(0xFFFFFFFFu);
        return;
    }
    while (*s)
        g_h = (g_h ^ (uint8_t)*s++) * 1099511628211ULL;
    g_h = (g_h ^ 0xFFu) * 1099511628211ULL;
}

static void check_data_parity(void)
{
    uint8_t p[NTP];
    hash_reset();
    for (int i = 0; i < NPRESETS; i++) {
        memset(p, 0x5A, sizeof p);
        preset_sound(p, &PRESETS[i]);
        hash_str(PRESETS[i].name);
        hash_u32(PRESETS[i].engine);
        hash_u32(PRESETS[i].role);
        for (int j = 0; j < NTP; j++)
            g_h = (g_h ^ p[j]) * 1099511628211ULL;
    }
    printf("PARITY\tpresets_unpacked\t%016llx\t%d\n", (unsigned long long)g_h, NPRESETS);

    hash_reset();
    for (int e = 0; e < NENGINE; e++) {
        hash_str(EG_NAME[e]);
        for (int k = 0; k < 4; k++)
            hash_str(EG_KNOB[e][k]);
    }
    for (int r = 0; r < NRL; r++)
        hash_str(RL_NAME[r]);
    for (int m = 0; m < NDM; m++) {
        hash_str(DM_NAME[m]);
        for (int k = 0; k < 4; k++) {
            hash_str(DM_KNOB[m][k]);
            hash_u32(DM_DEFAULT[m][k]);
            hash_u32(DM_DEFAULT2[m][k]);
        }
    }
    for (int e = 0; e < NEF; e++) {
        hash_str(EFX[e].name);
        hash_u32(EFX[e].group);
        hash_u32(EFX[e].voice);
        for (int k = 0; k < 7; k++)
            hash_str(efx_knob_name(e, k));
        for (int k = 0; k < 3; k++) {
            hash_u32(EFX[e].def[k]);
            hash_u32(EFX[e].kind[k]);
        }
        for (int k = 0; k < 4; k++)
            hash_u32(EFX[e].xdef[k]);
    }
    printf("PARITY\tdsp_tables_strings\t%016llx\t%d\n", (unsigned long long)g_h, NENGINE + NDM + NEF);
}

int main(void)
{
    FILE *f = fopen("build/gen/res909.bin", "rb");
    res909_len = f ? (uint32_t)fread(res909, 1, sizeof res909, f) : 0u;
    if (f)
        fclose(f);
    d909_res_get = get_res909;
    breaks_attach();

    cpu_warmup();
    check_one_vs_two_cores();
    check_data_parity();

    for (int e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || e == EG_MULTI)
            continue;
        bench_synth_engine(e);
    }
    bench_note_burst("note_burst_poly_4trk", VM_POLY, 4);
    bench_note_burst("note_burst_mono_4trk", VM_MONO, 4);
    bench_note_burst("note_burst_legato_4trk", VM_LEGATO, 4);
    bench_drum_workflow("drum_default_kit", 0);
    bench_drum_workflow("drum_909_kit", 1);
    bench_fx_master_workflow();
    bench_seq_dense_8trk();

    d909_res_get = 0;
    return 0;
}
