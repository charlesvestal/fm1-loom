/* SPDX-License-Identifier: MPL-2.0 */
/* The effects (dsp/fx.c) on their own: every send effect (and every reverb mode) takes an impulse and a
 * noise burst without NaN and stays bounded, at its defaults and at mid knobs; the delay's first echo lands
 * on the beat at 120 BPM (time 1/4 = 0.5 s, dotted 1/8 = 0.375 s) and ping-pongs; the delay and the reverb
 * return only the wet (plain send / return); the delay's tone brightens its repeats, the plate's damp darkens
 * its tail; the reverbs decay (the SPU modes too, each, and grow with size); the lofi's width spreads the
 * sides; the master is bit-transparent with the EQ flat (apart from the
 * limiter's 64-sample lookahead), its limiter never passes 1.0, its compressor pulls loud input down, its
 * EQ moves the bands; its PUMP ducks by its depth on its source's hits and swells back with the release (at 0
 * it changes nothing, sample for sample; accented hits deeper); a send's effect changed for another leaves the old one's
 * last block its own; and the cost of each in instructions a sample (macOS: proc_pid_rusage). Each effect's
 * burst at its defaults is written to build/host/fx_<name>.wav for inspection (nothing here plays audio).
 *   tests/host/fx_test.sh */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "fx.h"
#include "fx_old.h"
#include "fastmath.h"
#include "instr_count.h"                       /* instr_now, ns_now */

#define SR 44100
#define BLK 64
static int bad;
static void check(const char *what, int ok)
{
    printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

static uint8_t fxb[FXSLOT_BYTES] __attribute__((aligned(8)));
static uint8_t msb[MASTER_BYTES] __attribute__((aligned(8)));
static fxslot_t *fx = (fxslot_t *)fxb;
static master_t *ms = (master_t *)msb;
#define MS_INIT() master_init(ms)

static uint32_t rng = 12345;
static float noise(void)
{
    rng = rng * 1664525u + 1013904223u;
    return (float)(int32_t)rng * (1.0f / 2147483648.0f);
}

static void wav_open(FILE **f, const char *name)
{
    static const uint8_t hdr[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,
        0x44,0xAC,0,0,0x10,0xB1,2,0,4,0,16,0,'d','a','t','a',0,0,0,0};
    *f = fopen(name, "wb");
    if (*f)
        fwrite(hdr, 1, 44, *f);
}
static void wav_put(FILE *f, const float *l, const float *r, int n)
{
    int i;
    for (i = 0; f && i < n; i++) {
        int16_t s[2];
        s[0] = (int16_t)fm_clampf(l[i] * 32767.0f, -32767.0f, 32767.0f);
        s[1] = (int16_t)fm_clampf(r[i] * 32767.0f, -32767.0f, 32767.0f);
        fwrite(s, 2, 2, f);
    }
}
static void wav_close(FILE *f)
{
    uint32_t len;
    if (!f)
        return;
    len = (uint32_t)ftell(f);
    fseek(f, 4, SEEK_SET);
    { uint32_t v = len - 8; fwrite(&v, 4, 1, f); }
    fseek(f, 40, SEEK_SET);
    { uint32_t v = len - 44; fwrite(&v, 4, 1, f); }
    fclose(f);
}

/* run an effect on an impulse then 0.2 s of noise at 0.5, 3 s in all: peak, NaN, the RMS of the
 * second after the noise and of the last second, where the left's and right's peaks fall */
typedef struct { float peak, rms, rms_after, rms_end; int nan; int peak_l_at, peak_r_at; } run_t;
static void run_fx(int type, const uint8_t knob[4], run_t *r, const char *wav)
{
    static float in[BLK], ol[BLK], orr[BLK];
    int b, i, nb = 3 * SR / BLK;
    float pl = 0.0f, pr = 0.0f;
    FILE *w = 0;
    memset(r, 0, sizeof *r);
    fxo_init(fx);
    fx_tempo(fx, 120.0f);
    fxo_set(type, knob);
    if (wav)
        wav_open(&w, wav);
    for (b = 0; b < nb; b++) {
        int t0 = b * BLK;
        for (i = 0; i < BLK; i++) {
            int t = t0 + i;
            in[i] = t == 0 ? 1.0f : (t >= 2205 && t < 2205 + SR / 5) ? 0.5f * noise() : 0.0f;
        }
        memset(ol, 0, sizeof ol);
        memset(orr, 0, sizeof orr);
        fx_process(fx, in, ol, orr, BLK);
        wav_put(w, ol, orr, BLK);
        for (i = 0; i < BLK; i++) {
            int t = t0 + i;
            float al = fm_fabsf(ol[i]), ar = fm_fabsf(orr[i]);
            if (ol[i] != ol[i] || orr[i] != orr[i])
                r->nan = 1;
            r->rms += 0.5f * (ol[i] * ol[i] + orr[i] * orr[i]);
            if (al > r->peak) r->peak = al;
            if (ar > r->peak) r->peak = ar;
            if (t >= 1000 && t < 2205) {              /* before the noise: only the impulse's echoes */
                if (al > pl) { pl = al; r->peak_l_at = t; }
                if (ar > pr) { pr = ar; r->peak_r_at = t; }
            }
            if (t >= 2205 + SR / 5 && t < 2205 + SR / 5 + SR)
                r->rms_after += ol[i] * ol[i];
            if (t >= 2 * SR)
                r->rms_end += ol[i] * ol[i];
        }
    }
    wav_close(w);
    r->rms = fm_sqrtf(r->rms / (float)(nb * BLK));
    r->rms_after = fm_sqrtf(r->rms_after / (float)SR);
    r->rms_end = fm_sqrtf(r->rms_end / (float)SR);
}

static float db(float x) { return 20.0f * 0.30103f * fm_log2f(x + 1e-12f); }

/* an impulse into the slot, then n samples of L and R */
static int imp_width = 127;                              /* the delay's PING WIDTH for impulse() */
static void impulse(int type, const uint8_t knob[4], float *l, float *r, int n)
{
    static float in[BLK], ol[BLK], orr[BLK];
    int b, i;
    fxo_init(fx);
    fx_tempo(fx, 120.0f);
    fxo_set(type, knob);
    if (imp_width != 127)
        fxo_width(imp_width);
    for (b = 0; type > FXT_REVERB && b < 40; b++) {       /* an SPU mode clears its area first (silent) */
        memset(in, 0, sizeof in);
        fx_process(fx, in, ol, orr, BLK);
    }
    for (b = 0; b < n / BLK; b++) {
        memset(in, 0, sizeof in);
        if (b == 0)
            in[0] = 1.0f;
        memset(ol, 0, sizeof ol);
        memset(orr, 0, sizeof orr);
        fx_process(fx, in, ol, orr, BLK);
        for (i = 0; i < BLK; i++) {
            l[b * BLK + i] = ol[i];
            r[b * BLK + i] = orr[i];
        }
    }
}
/* brightness: the first difference's energy over the energy, in a window */
static float bright(const float *y, int from, int to)
{
    float e = 0.0f, d = 0.0f;
    int i;
    for (i = from; i < to; i++) {
        e += y[i] * y[i];
        d += (y[i] - y[i - 1]) * (y[i] - y[i - 1]);
    }
    return d / (e + 1e-20f);
}
static float imp_l[3 * SR], imp_r[3 * SR];

/* the SPU mode's impulse response: its energy's centre in time (s) over 4 s */
static float centre_time(int pick, const uint8_t kn[4])
{
    static float in[BLK], ol[BLK], orr[BLK];
    float e = 0.0f, et = 0.0f;
    int b, i;
    fxo_init(fx);
    fxo_set(pick, kn);
    for (b = 0; b < 40; b++) {                           /* its area cleared */
        memset(in, 0, sizeof in);
        fx_process(fx, in, ol, orr, BLK);
    }
    for (b = 0; b < 4 * SR / BLK; b++) {
        memset(in, 0, sizeof in);
        if (b == 0)
            in[0] = 1.0f;
        memset(ol, 0, sizeof ol);
        memset(orr, 0, sizeof orr);
        fx_process(fx, in, ol, orr, BLK);
        for (i = 0; i < BLK; i++) {
            float v = ol[i] * ol[i] + orr[i] * orr[i];
            e += v;
            et += v * (float)(b * BLK + i) / SR;
        }
    }
    return et / (e + 1e-20f);
}

/* the master's PUMP on a steady 0.1 (DC on the melodic group: below the limiter, the EQ out, so the
 * output is 0.1 x the gain, 64 samples late): g[b] = the block's lowest gain in dB, keyed (src, vel) at block k0
 * (and again at k1 if >= 0) */
static void pump_trace(float *g, int nb, int k0, int k1, int src, int vel)
{
    static float z[BLK], dc[BLK], dc2[BLK], ol[BLK], orr[BLK];
    int b, i;
    for (i = 0; i < BLK; i++)
        z[i] = 0.0f;
    for (b = 0; b < nb; b++) {
        float lo = 1e9f;
        if (b == k0 || b == k1)
            master_key(ms, src, vel, src == PB_KICK);
        for (i = 0; i < BLK; i++)
            dc[i] = dc2[i] = 0.1f;
        master_process(ms, z, z, dc, dc2, ol, orr, BLK);
        for (i = 0; i < BLK; i++)
            lo = fm_minf(lo, ol[i]);
        g[b] = 20.0f * 0.30103f * fm_log2f(fm_maxf(lo, 1e-9f) * 10.0f);
    }
}
static float trace_min(const float *g, int a, int b)
{
    float m = 1e9f;
    for (; a < b; a++)
        m = fm_minf(m, g[a]);
    return m;
}

/* the master as the engine runs it (engine.c render_sub): the drums' filter on their pair (and their sends, s1 s2:
 * 0 none), the melodic group's on its pair, then the master */
static void mst_run(float *pl, float *pr, float *ml, float *mr, float *s1, float *s2, float *ol, float *orr, int n)
{
    master_group_filter(ms, MF_DRUMS, pl, pr, s1, s2, (uint32_t)n);
    master_group_filter(ms, MF_MEL, ml, mr, 0, 0, (uint32_t)n);
    master_process(ms, pl, pr, ml, mr, ol, orr, (uint32_t)n);
}
static const uint8_t MF_K[NMF] = {MS_DFILT, MS_MELF, MS_MFILT};
/* the master filter (fx.h MS_DFILT ..): a sine of hz at amplitude amp on the drums (k MF_DRUMS: on their pair, or
 * send 1: on their first send, the output that send) or the melodic group (MF_MEL, MF_MIX), filter k at knob v,
 * resonance r; the output's RMS after 0.3 s (the bus at unity here, the limiter never reached) */
static float mf_tone(int k, int v, int r, float hz, float amp, int send)
{
    static float pl[BLK], pr[BLK], ml[BLK], mr[BLK], ol[BLK], orr[BLK], s1[BLK], s2[BLK];
    float e = 0.0f;
    int b, i, nb = SR / BLK, n = 0;
    MS_INIT();
    master_set(ms, MF_K[k], v);
    master_set(ms, MS_FRES, r);
    for (b = 0; b < nb; b++) {
        for (i = 0; i < BLK; i++) {
            float x = amp * fm_sin_turns((float)(b * BLK + i) * (hz / SR));
            pl[i] = pr[i] = k == MF_DRUMS && !send ? x : 0.0f;
            ml[i] = mr[i] = k != MF_DRUMS ? x : 0.0f;
            s1[i] = send ? x : 0.0f;
            s2[i] = 0.0f;
        }
        mst_run(pl, pr, ml, mr, s1, s2, ol, orr, BLK);
        if (send)
            for (i = 0; i < BLK; i++)
                ol[i] = orr[i] = s1[i];
        if (b * BLK > SR * 3 / 10)
            for (i = 0; i < BLK; i++, n++)
                e += ol[i] * ol[i] + orr[i] * orr[i];
    }
    return 10.0f * 0.30103f * fm_log2f(e / (2.0f * (float)n) + 1e-20f);
}


/* ---- every catalog effect in a track's slot (efx_slot_run, as on its bus) at its knobs' defaults against the dry: pink
 * noise and a held note (a filtered saw at 110 Hz), each at -18 dBFS RMS (a track's level, about), at full mix and at
 * 100 (slot 1's when an effect is picked); the level of the last 2 s of 2.5 against the dry's, dB. The tremolo by its
 * average (its power); rumble adds its tail to the dry (on a held sound it is louder: on a kick the hit is as dry,
 * synth_test) ---- */
static efx_slot_t lm_sl;
static float lm_p[7];
static float lm_pink(void)                     /* Paul Kellet's pink noise filter on the white */
{
    float w = noise(), o;
    lm_p[0] = 0.99886f * lm_p[0] + w * 0.0555179f;
    lm_p[1] = 0.99332f * lm_p[1] + w * 0.0750759f;
    lm_p[2] = 0.96900f * lm_p[2] + w * 0.1538520f;
    lm_p[3] = 0.86650f * lm_p[3] + w * 0.3104856f;
    lm_p[4] = 0.55000f * lm_p[4] + w * 0.5329522f;
    lm_p[5] = -0.7616f * lm_p[5] - w * 0.0168980f;
    o = lm_p[0] + lm_p[1] + lm_p[2] + lm_p[3] + lm_p[4] + lm_p[5] + lm_p[6] + w * 0.5362f;
    lm_p[6] = w * 0.115926f;
    return o * 0.0703f;                        /* (-18 dBFS RMS) */
}
static float level_db(int ef, int note, int mix)
{
    static float L[256], R[256];
    const int nb = (int)(2.5f * SR / 256.0f);
    double e = 0.0, d = 0.0;
    float ph = 0.0f, lp = 0.0f;
    int16_t *mem;
    memset(&lm_sl, 0, sizeof lm_sl);
    memset(efx_pool, 0, sizeof efx_pool);
    memset(lm_p, 0, sizeof lm_p);
    rng = 1;
    lm_sl.ef = (uint8_t)ef;
    lm_sl.mix = (uint8_t)mix;
    for (int j = 0; j < 3; j++)
        lm_sl.k[j] = (float)EFX[ef].def[j];
    for (int j = 0; j < 4; j++)
        lm_sl.xt[j] = EFX[ef].xdef[j];
    mem = efx_need(ef, lm_sl.xt[0], 0) ? efx_pool[0] : 0;
    for (int b = 0; b < nb; b++) {
        float eb = 0.0f, db_ = 0.0f;
        for (int i = 0; i < 256; i++) {
            float x;
            if (!note)
                x = lm_pink();
            else {
                ph += 110.0f / SR;
                ph -= ph >= 1.0f ? 1.0f : 0.0f;
                lp += 0.35f * (2.0f * ph - 1.0f - lp);
                x = lp * 0.2218f;              /* (-18 dBFS RMS) */
            }
            L[i] = R[i] = x;
            db_ += x * x;
        }
        efx_slot_run(&lm_sl, 0, 120.0f, 0, mem, L, R, 256);
        for (int i = 0; i < 256; i++)
            eb += 0.5f * (L[i] * L[i] + R[i] * R[i]);
        if (b >= nb / 5)
            e += (double)eb, d += (double)db_;
    }
    return 3.0103f * fm_log2f((float)(e / d) + 1e-30f);
}
static void level_match(void)
{
    int ok = 1;
    printf("-- every effect in a track's slot at its defaults against the dry, dB (pink noise / a note at -18 dBFS;\n"
           "   full mix, mix 100): within 1.5 dB on average, 3 dB each\n");
    for (int ef = 1; ef < NEF; ef++) {
        float a = level_db(ef, 0, 127), b = level_db(ef, 1, 127), c = level_db(ef, 0, 100), d = level_db(ef, 1, 100);
        int good = fm_fabsf(a + b) <= 3.0f && fm_fabsf(c + d) <= 3.0f && fm_fabsf(a) <= 3.0f && fm_fabsf(b) <= 3.0f &&
                   fm_fabsf(c) <= 3.0f && fm_fabsf(d) <= 3.0f;
        if (ef == EF_GATE)                     /* (it takes steps away) */
            good = 1;
        if (ef == EF_RUMBLE)                   /* (the dry whole and a tail added: its hit as dry, synth_test) */
            good = 1;
        printf("  %-8s %+5.1f %+5.1f  %+5.1f %+5.1f%s\n", EF_N[ef], (double)a, (double)b, (double)c, (double)d,
               ef == EF_RUMBLE ? "  (its tail added to the dry: on a kick, the hit as dry)" : good ? "" : "  <-");
        ok &= good;
    }
    check("every effect at its defaults as loud as the dry (within 1.5 dB)", ok);
}

/* another effect set on a send while one plays (fx.c: the old one runs a block more, fading out): the old one's last
 * block is its own, whatever comes next: the same to the bit as before none (off), by another tempo too. And a reverb
 * left at any block after it was set, its first one with sound above all (it takes its size as it finds it), and taken
 * again a block later: nothing written outside the send's memory, nothing but numbers comes out */
#define SW_AT 65536                               /* (the send's memory in a room of zeros, int16) */
#define SW_ROOM (SW_AT + (1 << 22))
static int16_t sw_room[SW_ROOM] __attribute__((aligned(8)));
static float sw_l[256], sw_r[256];
static int sw_nb;                                 /* (the most blocks given) */
static void sw_block(int ef, int mode, const uint8_t k[3], float bpm, int keep)   /* a block as the engine has it: set,
                                                   * given its memory (keep: as it is), the tempo, run */
{
    const uint8_t x[4] = {(uint8_t)(ef == EF_REVERB ? mode : 100), (uint8_t)(ef == EF_PHASER ? 0 : 64), 40, 40};
    float in[256];
    fx_set(fx, ef, k, x);
    if (!keep) {
        const int nb = fx_need(fx);
        sw_nb = nb > sw_nb ? nb : sw_nb;
        fx_memory(fx, nb ? sw_room + SW_AT : 0, nb);
    }
    fx_tempo(fx, bpm);
    for (int i = 0; i < 256; i++)
        in[i] = 0.5f * noise(), sw_l[i] = sw_r[i] = 0.0f;
    fx_process_lag(fx, in, sw_l, sw_r, 256, 256);
}
static void switch_test(void)
{
    static const uint8_t A[3] = {100, 90, 64}, B[3] = {0, 0, 64};
    static const uint8_t OWN[5] = {EF_CHORUS, EF_LOFI, EF_PHASER, EF_DELAY, EF_REVERB};   /* (the sends' own, on its numbers) */
    static uint8_t was[FXSLOT_BYTES] __attribute__((aligned(8)));
    static int16_t mem[EFX_NB * EFX_INS_N];
    static float l0[256], r0[256];
    int pairs = 0, other = 0, outside = 0, wild = 0, left = 0;
    for (int o = 0; o < 5; o++)
        for (int am = 0; am < (OWN[o] == EF_REVERB ? NRV : 1); am++) {
            uint32_t seed;
            fx_init(fx);
            for (int i = 0; i < 40; i++)
                sw_block(OWN[o], am, A, 120.0f, 0);
            memcpy(was, fxb, sizeof was);
            memcpy(mem, sw_room + SW_AT, sizeof mem);
            seed = rng;
            for (int b = EF_OFF; b < NEF; b++)
                for (int bm = 0; bm < (b == EF_REVERB ? NRV : 1); bm++) {
                    if (b == OWN[o] && bm == am)
                        continue;
                    memcpy(fxb, was, sizeof was);
                    memcpy(sw_room + SW_AT, mem, sizeof mem);
                    rng = seed;
                    sw_block(b, bm, B, 97.0f, 1);
                    if (b == EF_OFF)
                        memcpy(l0, sw_l, sizeof l0), memcpy(r0, sw_r, sizeof r0);
                    other += memcmp(l0, sw_l, sizeof l0) || memcmp(r0, sw_r, sizeof r0);
                    pairs++;
                }
        }
    printf("-- a send's effect changed for another: %d pairs, the old one's last block not its own in %d\n", pairs, other);
    check("another effect set: the old one's last block its own, whatever comes next", !other);
    memset(sw_room, 0, sizeof sw_room);
    for (int am = 0; am < NRV; am++)
        for (int o = 0; o < 5; o++) {
            int out = 0;
            sw_nb = 0;
            for (int d = 1; d < 24; d++, left++) {
                fx_init(fx);
                for (int b = 0; b < 4; b++)
                    sw_block(EF_CHORUS, 0, A, 240.0f, 0);      /* (the send sounds already) */
                for (int b = 0; b < d + 4; b++) {
                    const int to = b == d, rv = !to || OWN[o] == EF_REVERB;
                    sw_block(rv ? EF_REVERB : OWN[o], to ? (am + 1) % NRV : am, to ? B : A, 240.0f, 0);
                    for (int i = 0; i < 256; i++)
                        wild += !(fm_fabsf(sw_l[i]) < 100.0f && fm_fabsf(sw_r[i]) < 100.0f);
                }
            }
            for (int i = 0; i < SW_ROOM; i++)
                out |= (i < SW_AT || i >= SW_AT + sw_nb * EFX_INS_N) && sw_room[i] != 0;
            outside += out;
            memset(sw_room, 0, sizeof sw_room);
        }
    printf("  a reverb left 1 to 23 blocks after it was set, %d times: outside its memory for %d of %d, %d frames wild\n",
           left, outside, NRV * 5, wild);
    check("a reverb left at any block: nothing written outside the send's memory", !outside);
    check("a reverb left at any block: nothing but numbers comes out", !wild);
}

/* a delay set while the old effect's memory (a block) is still there, as the engine leaves it for some blocks while it
 * looks for a delay's: it has no line in it, so it plays nothing and writes nothing outside, on a send and as the master's;
 * and a delay left for another effect keeps its memory till it has faded out, whatever the other's knobs are */
static void delay_mem_test(void)
{
    static const uint8_t OLD[4] = {EF_TAPE, EF_LOFI, EF_CHORUS, EF_JUNO}, A[3] = {100, 90, 64};
    static const uint8_t DX[4] = {64, 100, 0, 127};   /* (fine, width, wobble, smear) */
    static float l[256], r[256];
    int wild = 0, loud = 0, outside = 0, lost = 0;
    for (int o = 0; o < 4; o++) {
        memset(sw_room, 0, sizeof sw_room);
        for (int i = 0; i < SW_ROOM; i++)          /* (what lies beside the memory: not zeros, to hear it if it is played) */
            sw_room[i] = i < SW_AT || i >= SW_AT + EFX_INS_N ? 12345 : 0;
        fx_init(fx);
        for (int b = 0; b < 24; b++) {
            const int dl = b >= 20;
            fx_set(fx, dl ? EF_DELAY : OLD[o], A, DX);
            fx_memory(fx, sw_room + SW_AT, 1);
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
            float in[256];
            for (int i = 0; i < 256; i++)
                in[i] = 0.5f * noise();
            fx_process_lag(fx, in, l, r, 128, 256);
            fx_process_lag(fx, in + 128, l + 128, r + 128, 128, 256);
            for (int i = 0; i < 256; i++) {
                wild += !(fm_fabsf(l[i]) < 4.0f && fm_fabsf(r[i]) < 4.0f);
                loud += b > 20 && (l[i] != 0.0f || r[i] != 0.0f);   /* (b 20: the old one fades out) */
            }
        }
        MS_INIT();
        master_set(ms, MS_CMIX, 127);
        for (int k = 0; k < 4; k++)
            master_set(ms, MS_CX1 + k, DX[k]);
        for (int b = 0; b < 24; b++) {
            static float z[2][256], pl[256], pr[256];
            master_set(ms, MS_CTYPE, b >= 20 ? EF_DELAY : OLD[o]);
            master_memory(ms, sw_room + SW_AT, 1);
            for (int i = 0; i < 256; i++)
                pl[i] = pr[i] = 0.3f * noise(), z[0][i] = z[1][i] = 0.0f;
            master_process(ms, pl, pr, z[0], z[1], l, r, 256);
            for (int i = 0; i < 256; i++)
                wild += !(fm_fabsf(l[i]) < 4.0f && fm_fabsf(r[i]) < 4.0f);
        }
        for (int i = 0; i < SW_ROOM; i++)
            outside += (i < SW_AT || i >= SW_AT + EFX_INS_N) && sw_room[i] != 12345;
    }
    for (int b = EF_OFF + 1; b < NEF; b++)
        for (int k0 = 0; k0 < 128; k0 += 9) {
            const uint8_t d[3] = {20, 90, 64}, k[3] = {(uint8_t)k0, 40, 64};
            if (b == EF_DELAY)
                continue;
            fx_init(fx);
            for (int i = 0; i < 12; i++)
                sw_block(EF_DELAY, 0, d, 120.0f, 0);
            const int held = fx_need(fx);
            fx_set(fx, b, k, DX);
            lost += fx_need(fx) != held;
        }
    printf("-- a delay in the old effect's memory: %d words written outside it, %d frames wild, %d not silent; a delay left\n"
           "   for another effect: its memory not kept for its fade in %d cases\n", outside, wild, loud, lost);
    check("a delay without a line yet: nothing written outside its memory", !outside);
    check("a delay without a line yet: silent, nothing but numbers comes out", !wild && !loud);
    check("a delay left for another effect keeps its memory while it fades", !lost);
}

/* Juno reads its line and nothing beside it: what lies after it is never heard */
static void juno_line_test(void)
{
    static int16_t m[2][2 * EFX_INS_N];
    static float l[2][256], r[2][256];
    int diff = 0;
    float pk = 0.0f;
    for (int jm = 0; jm < 3; jm++) {
        efx_ins_t st[2];
        float ph[2] = {0.0f, 0.0f};
        const float kn[3] = {(float)jm, 127.0f, 64.0f};
        static const uint8_t xt[4] = {0, 0, 0, 0};
        memset(st, 0, sizeof st), memset(m, 0, sizeof m);
        for (int i = EFX_INS_N; i < 2 * EFX_INS_N; i++)
            m[1][i] = 32767;
        for (int b = 0; b < 4 * 60 * SR / 256; b++) {   /* (4 minutes: one such read or more in them) */
            for (int i = 0; i < 256; i++)
                l[0][i] = r[0][i] = l[1][i] = r[1][i] = 0.1f * noise();
            for (int w = 0; w < 2; w++)
                efx_insert(EF_JUNO, &st[w], &ph[w], m[w], 1, kn, xt, 127, 0.0f, 120.0f, 0, l[w], r[w], 256);
            diff += memcmp(l[0], l[1], sizeof l[0]) || memcmp(r[0], r[1], sizeof r[0]);
            for (int i = 0; i < 256; i++)
                pk = fm_maxf(pk, fm_maxf(fm_fabsf(l[0][i]), fm_fabsf(r[0][i])));
        }
    }
    printf("-- Juno, 4 minutes of each mode: %d blocks with a sample from beside its line\n", diff);
    check("Juno reads nothing beside its line", !diff);
    printf("  its peak %.2f (0.1 in)\n", (double)pk);
    check("Juno never spikes where its line wraps", pk < 0.5f);
}

/* the gate (EF_GATE): each open step starts on its place in the song, at any rate and swing, whatever pieces the render
 * comes in; the sound the same cut in pieces or whole; its mix its depth; vary takes steps away and never adds one */
static void gate_test(void)
{
    static float l[2][44100 * 4], r[2][44100 * 4];
    static const float SIX[3] = {1.0f, 2.0f, 4.0f / 3.0f};
    static const uint8_t RATE[3] = {45, 84, 58};   /* 1/16, 1/8, 1/8T */
    const float bpm = 137.3f, inc = bpm / (15.0f * 44100.0f);
    int late = 0, n_open = 0, want = 0, vary_ok = 1;
    float apart = 0.0f;
    for (int c = 0; c < 6; c++) {
        const int rate = c % 3, swing = c >= 3 ? 64 : 0;
        for (int cut = 0; cut < 2; cut++) {
            efx_slot_t s;
            int at = 0, pc = 0;
            float song = 383.5f;                 /* (over the song's round: EFX_SONG) */
            memset(&s, 0, sizeof s);
            s.ef = EF_GATE, s.mix = 127, s.at = -1;
            s.k[0] = 3.0f, s.k[1] = (float)RATE[rate], s.k[2] = 64.0f;
            s.xt[1] = 5, s.xt[2] = (uint8_t)swing;
            for (int i = 0; i < 44100 * 4; i++)
                l[cut][i] = r[cut][i] = 0.5f;
            while (at < 44100 * 4) {
                int m = cut ? 1 + (pc++ * 37) % 256 : 256;
                m = m > 44100 * 4 - at ? 44100 * 4 - at : m;
                efx_song = song;
                efx_slot_run(&s, 0, bpm, 0, 0, l[cut] + at, r[cut] + at, (uint32_t)m);
                song += (float)m * inc;
                song -= song >= (float)EFX_SONG ? (float)EFX_SONG : 0.0f;
                at += m;
            }
        }
        for (int i = 1; i < 44100 * 4; i++) {
            apart = fm_maxf(apart, fm_fabsf(l[0][i] - l[1][i]));
            if (l[0][i - 1] < 0.02f && l[0][i] >= 0.02f) {   /* (an opening: where in the pattern's 32 steps?) */
                double at = 383.5 + (double)i * (double)inc, six, off;
                six = (at - 384.0 * (double)(int)(at / 384.0)) / (double)SIX[rate];
                off = six - 2.0 * (double)(int)(six / 2.0);
                off = off > 1.0 ? 2.0 - off : off;
                late += off * (double)SIX[rate] / (double)inc > 60.0;
                n_open++;
            }
        }
        want += (int)(4.0f * 44100.0f * inc / (2.0f * SIX[rate]));
    }
    check("the gate: every open step within 1.4 ms of its place in the song, all of them", !late && n_open >= want - 6 && n_open <= want + 6);
    printf("  the gate in pieces and whole: %.4f apart at most\n", (double)apart);
    check("the gate: the same in pieces of 1 to 256 frames as in whole blocks (an edge a frame either way)", apart < 0.06f);
    for (int pat = 0; pat < EFX_NGATE; pat++) {
        uint8_t a[16], b[16];
        efx_gate_levels(pat, 0, a);
        for (int v = 1; v < 128; v++) {
            efx_gate_levels(pat, v, b);
            for (int i = 0; i < 16; i++)
                vary_ok &= b[i] <= a[i];
            memcpy(a, b, sizeof a);
        }
        for (int i = 0; i < 16; i++)
            vary_ok &= !b[i];
    }
    check("the gate: vary only ever takes away, all of it at the top, in every pattern", vary_ok);
}


/* the phaser's jet and deep (STYLE, efx.c efx_jet) on a track's insert: noise in, the wet there and bounded, a tail
 * that dies once the input stops, no memory: dry; SYNC: the sweep set by the song's place (two runs from one place
 * the same, from another not) */
static float jet_run(int style, int sync, float song, int16_t *mem, float *tail)
{
    static float l[BLK], r[BLK];
    efx_ins_t st;
    float ph = 0.0f, e = 0.0f, pk = 0.0f;
    const uint8_t xt[4] = {80, (uint8_t)style, (uint8_t)sync, 0};
    const float kn[3] = {50.0f, 90.0f, 23.0f};
    memset(&st, 0, sizeof st);
    if (mem)
        memset(mem, 0, EFX_INS_N * sizeof *mem);
    rng = 777;
    for (int b = 0; b < 3 * SR / BLK; b++) {
        efx_song = song + (float)b * BLK * (170.0f / 15.0f) / SR;
        for (int i = 0; i < BLK; i++)
            l[i] = r[i] = b < SR / BLK ? 0.3f * noise() : 0.0f;
        const float d0 = l[0];
        efx_insert(EF_PHASER, &st, &ph, mem, mem ? 1 : 0, kn, xt, 127, 0.0f, 170.0f, 0, l, r, BLK);
        for (int i = 0; i < BLK; i++) {
            if (!(l[i] == l[i]) || !(r[i] == r[i]))
                return -1.0f;
            pk = fm_maxf(pk, fm_maxf(fm_fabsf(l[i]), fm_fabsf(r[i])));
            if (b >= SR / BLK + SR / BLK / 2 && b < 2 * SR / BLK)
                e += l[i] * l[i];
            if (b >= 2 * SR / BLK)
                *tail = fm_maxf(*tail, fm_fabsf(l[i]));
        }
        (void)d0;
    }
    return pk + 1e-9f * e;
}
static void jet_test(void)
{
    static int16_t mem[EFX_INS_N];
    printf("-- the phaser's jet and deep: wet, bounded, a tail that dies; dry without memory; SYNC from the song\n");
    for (int sty = 1; sty <= 2; sty++) {
        float t0 = 0.0f, t1 = 0.0f, t2 = 0.0f;
        const float pk = jet_run(sty, 0, 0.0f, mem, &t0), pk0 = jet_run(sty, 0, 0.0f, 0, &t1);
        char nm[96];
        snprintf(nm, sizeof nm, "  %s: peak %.2f (dry %.2f), 1 s after: %.1g; no memory: as dry", sty == 1 ? "jet" : "deep",
                 (double)pk, (double)pk0, (double)t0);
        check(nm, pk > 0.0f && pk < 2.5f && pk != pk0 && t0 < 1e-3f && t1 == 0.0f);
        (void)t2;
    }
    {
        static float a[2], tl;
        a[0] = jet_run(1, 2, 0.0f, mem, &tl);
        a[1] = jet_run(1, 2, 0.0f, mem, &tl);
        const float c = jet_run(1, 2, 24.0f, mem, &tl);
        check("  sync 2 bars: the same song place sounds the same, another place not", a[0] == a[1] && c != a[0]);
    }
    check("  jet and deep take a block (track, send), the phaser none", efx_need(EF_PHASER, 1, 0) == 1 &&
          efx_need(EF_PHASER, 2, 1) == 1 && efx_need(EF_PHASER, 0, 0) == 0 && efx_need(EF_PHASER, 80, 0) == 0);
}

int main(void)
{
    static float in[BLK], ol[BLK], orr[BLK];
    int i, b, t;
    char name[160];
    run_t r;

    switch_test();
    delay_mem_test();
    juno_line_test();
    gate_test();
    jet_test();

    printf("-- every effect at its defaults on an impulse and a noise burst (peak, RMS of the 3 s, the second\n"
           "   after the burst, the last second; dBFS), written to build/host/fx_<name>.wav\n");
    for (t = 0; t < NFXPICK; t++) {
        const uint8_t *def = t > FXT_REVERB ? RV_SPU_DEFAULT : FXT_DEFAULT[fx_pick_type(t)];
        snprintf(name, sizeof name, "build/host/fx_%s.wav", fx_pick_name(t));
        for (i = 0; name[i]; i++)
            if (name[i] == ' ')
                name[i] = '_';
        run_fx(t, def, &r, name);
        snprintf(name, sizeof name, "  %-10s %6.1f  %6.1f  %6.1f  %6.1f", fx_pick_name(t), (double)db(r.peak),
                 (double)db(r.rms), (double)db(r.rms_after), (double)db(r.rms_end));
        check(name, !r.nan && r.peak > 0.001f && r.peak < 4.0f);
    }
    printf("-- and at mid knobs (64)\n");
    for (t = 0; t < NFXPICK; t++) {
        static const uint8_t mid[4] = {64, 64, 64, 64};
        run_fx(t, mid, &r, 0);
        snprintf(name, sizeof name, "  %-10s %6.1f  %6.1f  %6.1f  %6.1f", fx_pick_name(t), (double)db(r.peak),
                 (double)db(r.rms), (double)db(r.rms_after), (double)db(r.rms_end));
        check(name, !r.nan && r.peak > 0.001f && r.peak < 4.0f);
    }
    {   /* the defaults and the knobs' names */
        static const uint8_t want[NFXT][4] = {{50, 86, 20, 127}, {83, 64, 56, 64}, {80, 80, 64, 40},
                                              {50, 90, 50, 80},  {100, 40, 44, 72}};
        static const char *const names[NFXT][4] = {
            {"rate", "depth", "feedback", "width"}, {"time", "fine", "repeats", "tone"},
            {"rate", "bits", "smooth", "width"},    {"frequency", "depth", "rate", "feedback"},
            {"size", "motion", "tone", "damp"}};
        static const char *const picks[NFXPICK] = {"chorus", "delay", "lofi", "phaser", "plate", "PSX room",
                                                   "PSX studio S", "PSX studio M", "PSX studio L", "PSX hall",
                                                   "PSX half echo", "PSX space echo", "PSX chaos echo", "PSX one echo",
                                                   "lush", "shimmer", "lush S"};   /* (PSX: the console's, named so
                                                   * 2026-11-27; lush S the same day) */
        int ok = 1, k;
        check("five send effects (no distortion), the reverb with thirteen modes", NFXT == 5 && NRV == 13 && NFXPICK == 17 &&
                                                                              !strcmp(FXT_NAME[FXT_REVERB], "reverb"));
        for (t = 0; t < NFXT; t++)
            for (k = 0; k < 4; k++)
                ok &= FXT_DEFAULT[t][k] == want[t][k];
        check("FXT_DEFAULT: chorus 50 86 20 127, delay 83 64 56 64, ... plate 100 40 44 72", ok);
        ok = 1;
        for (t = 0; t < NFXPICK; t++) {                  /* (a pick's four knobs: where the slot has them, named so) */
            static const uint8_t AT[NFXT][4] = {{0, 1, 2, 3}, {0, 3, 1, 2}, {0, 1, 2, 3}, {0, 1, 2, 3}, {0, 1, 2, 4}};
            const int ty = fx_pick_type(t), ef = ty == FXT_REVERB ? EF_REVERB : ty == FXT_DELAY ? EF_DELAY
                           : ty == FXT_LOFI ? EF_LOFI : ty == FXT_PHASER ? EF_PHASER : EF_CHORUS;
            ok &= !strcmp(fx_pick_name(t), picks[t]);
            for (k = 0; k < 4; k++) {
                const char *w = efx_knob_word(ef, fx_pick_mode(t), AT[ty][k]);
                ok &= w && !strcmp(w, t == FXT_REVERB + RV_SHIMMER && k == 3 ? "shimmer"
                                      : t > FXT_REVERB ? (const char *[]){"size", "decay", "tone", "damp"}[k]
                                                      : names[ty][k]) && strlen(w) <= 9;
            }
        }
        check("picks: chorus .. phaser, plate .. shimmer; their knobs the catalog's, named as before (at most 9 letters)", ok);
    }
    {   /* the memory each needs of the pool on a send (2 KB blocks): the reverb's modes their own */
        static const uint8_t want[NFXPICK] = {2, 46, 2, 0, 12, 5, 4, 10, 14, 22, 4, 31, 32, 32, 26, 28, 11};
        int ok = 1;
        for (t = 0; t < NFXPICK; t++) {
            uint8_t o[9];
            fx_pick_slot(t, FXT_DEFAULT[fx_pick_type(t)], 127, 0, 0, o);
            const int md = o[0] == EF_DELAY ? 0 : o[5];   /* (a delay's mode: the blocks it asks for; 0: its longest) */
            ok &= efx_need(o[0], md, 1) == want[t];
            if (efx_need(o[0], md, 1) != want[t])
                printf("  %s: %d blocks\n", fx_pick_name(t), efx_need(o[0], md, 1));
        }
        check("the pool: delay 46 blocks at its longest, plate 12, room 5 .. chaos echo 32, lush 26, shimmer 28, chorus 2", ok);
        fxo_init(fx);
        fx_memory(fx, 0, 0);
        check("no memory: silent, not awake", !fx_room(fx) && !fx_awake(fx));
    }
    {   /* the knobs at their ends, every effect: still finite and bounded */
        int ok = 1, k;
        for (t = 0; t < NFXPICK && ok; t++)
            for (k = 0; k < 2 && ok; k++) {
                uint8_t kn[4] = {(uint8_t)(k ? 127 : 0), (uint8_t)(k ? 127 : 0), (uint8_t)(k ? 0 : 127), (uint8_t)(k ? 127 : 0)};
                run_fx(t, kn, &r, 0);
                ok = !r.nan && r.peak < 8.0f;
                if (!ok)
                    printf("  %s knobs %d: peak %.2f nan %d\n", fx_pick_name(t), k, (double)r.peak, r.nan);
            }
        check("knobs at their ends: finite, under +18 dBFS", ok);
    }

    printf("-- delay at 120 BPM: time 1/4 = 0.5 s, dotted 1/8 = 0.375 s\n");
    {
        /* time 121: (121 * 10) >> 7 = 9, 1/4; time 108: 8, 1/8D; fine 64 (none); repeats 0.47; tone open.
         * The impulse's echoes are looked for in a run longer than run_fx's window */
        static const uint8_t kn[2][4] = {{121, 64, 64, 127}, {108, 64, 64, 127}};
        static const int at[2] = {22050, 16538};
        int s;
        for (s = 0; s < 2; s++) {
            float pl = 0.0f, pr = 0.0f;
            int at_l = 0, at_r = 0;
            fxo_init(fx);
            fx_tempo(fx, 120.0f);
            fxo_set(FXT_DELAY, kn[s]);
            for (b = 0; b < 50000 / BLK; b++) {
                memset(in, 0, sizeof in);
                if (b == 0)
                    in[0] = 1.0f;
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++) {
                    int tt = b * BLK + i;
                    if (tt > 100 && fm_fabsf(ol[i]) > pl) { pl = fm_fabsf(ol[i]); at_l = tt; }
                    if (tt > 100 && fm_fabsf(orr[i]) > pr) { pr = fm_fabsf(orr[i]); at_r = tt; }
                }
            }
            snprintf(name, sizeof name, "  %s: first echo left at %d (%d), right at %d (%d)", s ? "1/8D" : "1/4 ",
                     at_l, at[s], at_r, 2 * at[s]);
            check(name, at_l >= at[s] - 2 && at_l <= at[s] + 3 && at_r >= 2 * at[s] - 2 && at_r <= 2 * at[s] + 4 &&
                        pl > 0.3f && pr > 0.1f);
        }
        {   /* the times too long for the longest line (1.01 s) halved: 1/4 below 60 BPM, 1/4D below 90, 1/8D below 45,
             * fine counted */
            int ok = fx_delay_halves(121, 64, 60.0f, 0) == 0 && fx_delay_halves(121, 64, 59.0f, 0) == 1 &&
                     fx_delay_halves(121, 64, 29.0f, 0) == 2 && fx_delay_halves(124, 64, 90.0f, 0) == 0 &&
                     fx_delay_halves(124, 64, 89.0f, 0) == 1 && fx_delay_halves(108, 64, 45.0f, 0) == 0 &&
                     fx_delay_halves(108, 64, 44.0f, 0) == 1 && fx_delay_halves(108, 127, 55.0f, 0) == 1 &&
                     fx_delay_halves(6, 0, 30.0f, 0) == 0 && fx_delay_div(121) == 9 && fx_delay_div(122) == 10 &&
                     fx_delay_div(115) == 8;
            for (i = 0; i < 128; i++)                        /* every knob a time, in order */
                ok &= fx_delay_div(i) >= 0 && fx_delay_div(i) < FX_DL_N && (!i || fx_delay_div(i) >= fx_delay_div(i - 1));
            check("delay: 1/4 halved below 60 BPM, 1/4D below 90, 1/8D below 45; the knob's eleven times in order", ok);
        }
        {   /* the delay returns only its echoes: the send itself is not passed through */
            static const uint8_t kd[4] = {100, 64, 127, 127};
            impulse(FXT_DELAY, kd, imp_l, imp_r, 2048);
            check("delay: no dry in the return", imp_l[0] == 0.0f && imp_r[0] == 0.0f);
        }
        {   /* tone: the right's first echo (once through the repeats' low-pass) is brighter at 110 than at 20 (at least
             * 3x: 4.2x before #91, 3.2x with its 10 kHz low-pass on the return, 6.5x since the line is read on its
             * slots, issue 96) */
            static const uint8_t kt[2][4] = {{83, 64, 100, 20}, {83, 64, 100, 110}};
            float br[2];
            int s2;
            for (s2 = 0; s2 < 2; s2++) {                     /* 1/8 at 120 BPM: 11025 samples; right at 22050 */
                impulse(FXT_DELAY, kt[s2], imp_l, imp_r, 24064);
                br[s2] = bright(imp_r, 22050 - 16, 22050 + 2000);
            }
            snprintf(name, sizeof name, "  tone 20 -> 110: the repeats brighter (%.4f -> %.4f)", (double)br[0], (double)br[1]);
            check(name, br[1] > br[0] * 3.0f);
        }
        {   /* PING WIDTH: 127 as fx_init has it (the bounce hard left and right), 0 the echoes centred (left = right),
             * 64 between; the same power at each */
            static const uint8_t kw[4] = {83, 64, 100, 64};
            static float l127[24064], r127[24064];
            static const int ws[3] = {127, 64, 0};
            float e[3], side[3];
            int s2, i, same = 1;
            for (s2 = 0; s2 < 3; s2++) {
                imp_width = ws[s2];
                impulse(FXT_DELAY, kw, imp_l, imp_r, 24064);
                e[s2] = side[s2] = 0.0f;
                for (i = 0; i < 24064; i++) {
                    e[s2] += imp_l[i] * imp_l[i] + imp_r[i] * imp_r[i];
                    side[s2] += (imp_l[i] - imp_r[i]) * (imp_l[i] - imp_r[i]);
                    if (s2 == 0) {
                        l127[i] = imp_l[i];
                        r127[i] = imp_r[i];
                    }
                }
            }
            imp_width = 127;
            {   /* 127 set by fx_width: the same samples as without it */
                fxo_init(fx);
                fxo_width(64);
                fxo_width(127);
                impulse(FXT_DELAY, kw, imp_l, imp_r, 24064);
                for (i = 0; i < 24064; i++)
                    same &= imp_l[i] == l127[i] && imp_r[i] == r127[i];
            }
            snprintf(name, sizeof name, "  width 127 / 64 / 0: power %.4f / %.4f / %.4f, sides %.4f / %.4f / %.4f",
                     (double)e[0], (double)e[1], (double)e[2], (double)side[0], (double)side[1], (double)side[2]);
            check(name, same && side[2] == 0.0f && side[1] > 0.1f * side[0] && side[1] < 0.9f * side[0] &&
                        fm_fabsf(e[1] - e[0]) < 0.02f * e[0] && fm_fabsf(e[2] - e[0]) < 0.02f * e[0]);
        }
    }

    printf("-- reverb decays, and is silent when left alone; no dry; its damp\n");
    {
        static const uint8_t kn[4] = {64, 40, 40, 72};
        int d;
        float br[2];
        for (d = 0; d < 2; d++) {                                /* damp 0 and 127: the send never passes */
            uint8_t kd[4] = {64, 40, 64, (uint8_t)(d ? 127 : 0)};
            impulse(FXT_REVERB, kd, imp_l, imp_r, SR);           /* the combs answer ~550 samples later */
            check(d ? "  reverb damp 127: no dry in the return" : "  reverb damp 0: no dry in the return",
                  imp_l[0] == 0.0f && imp_r[0] == 0.0f);
            br[d] = bright(imp_l, 4410, SR);                     /* the tail from 0.1 s */
        }
        snprintf(name, sizeof name, "  damp 0 -> 127: the tail darker (%.4f -> %.4f)", (double)br[0], (double)br[1]);
        check(name, br[1] < br[0] * 0.5f);
        run_fx(FXT_REVERB, kn, &r, 0);
        snprintf(name, sizeof name, "  after the burst %.1f dB, two seconds on %.1f dB", (double)db(r.rms_after),
                 (double)db(r.rms_end));
        check(name, r.rms_after > 0.001f && r.rms_end < r.rms_after * 0.1f);
        for (b = 0; b < 20 * SR / BLK; b++) {                    /* 20 s of silence: it must empty */
            memset(in, 0, sizeof in);
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
        }
        {
            float pk = 0.0f;
            for (i = 0; i < BLK; i++)
                pk = fm_maxf(pk, fm_fabsf(ol[i]));
            check("reverb tail gone after 20 s", pk < 1e-5f);
        }
    }

    printf("-- the slot's filter page and a change of effect\n");
    {
        static const uint8_t kn[4] = {127, 127, 0, 0};             /* the lofi at 44.1 kHz, 16 bits, unsmoothed: a wire */
        float lo = 0.0f, hi = 0.0f, lo2 = 0.0f, hi2 = 0.0f;
        fxo_init(fx);
        fxo_set(FXT_LOFI, kn);
        fx_filter(fx, 0, 127);
        for (b = 0; b < 40; b++) {
            for (i = 0; i < BLK; i++)
                in[i] = 0.3f * fm_sin_turns((float)(b * BLK + i) * (60.0f / SR)) +
                        0.3f * fm_sin_turns((float)(b * BLK + i) * (8000.0f / SR));
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
        }
        fx_filter(fx, 100, 127);                                 /* a high-pass at ~1.6 kHz */
        for (b = 0; b < 60; b++) {
            for (i = 0; i < BLK; i++)
                in[i] = 0.3f * fm_sin_turns((float)(b * BLK + i) * (60.0f / SR));
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
            if (b >= 40)
                for (i = 0; i < BLK; i++)
                    lo += ol[i] * ol[i];
        }
        for (b = 0; b < 60; b++) {
            for (i = 0; i < BLK; i++)
                in[i] = 0.3f * fm_sin_turns((float)(b * BLK + i) * (8000.0f / SR));
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
            if (b >= 40)
                for (i = 0; i < BLK; i++)
                    hi += ol[i] * ol[i];
        }
        check("high-pass 100: 60 Hz under 8 kHz by 20 dB", lo < hi * 0.01f && hi > 0.01f);
        fx_filter(fx, 0, 40);                                    /* a low-pass at ~165 Hz */
        for (b = 0; b < 60; b++) {
            for (i = 0; i < BLK; i++)
                in[i] = 0.3f * fm_sin_turns((float)(b * BLK + i) * (60.0f / SR));
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
            if (b >= 40)
                for (i = 0; i < BLK; i++)
                    lo2 += ol[i] * ol[i];
        }
        for (b = 0; b < 60; b++) {
            for (i = 0; i < BLK; i++)
                in[i] = 0.3f * fm_sin_turns((float)(b * BLK + i) * (8000.0f / SR));
            memset(ol, 0, sizeof ol);
            memset(orr, 0, sizeof orr);
            fx_process(fx, in, ol, orr, BLK);
            if (b >= 40)
                for (i = 0; i < BLK; i++)
                    hi2 += ol[i] * ol[i];
        }
        check("low-pass 40: 8 kHz under 60 Hz by 20 dB", hi2 < lo2 * 0.01f && lo2 > 0.01f);
        {   /* switch to the reverb mid-stream: no NaN, no leftover */
            static const uint8_t kr[4] = {64, 64, 64, 127};
            int ok = 1;
            fxo_set(FXT_REVERB, kr);
            for (b = 0; b < 100; b++) {
                memset(in, 0, sizeof in);
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++)
                    ok &= ol[i] == ol[i] && fm_fabsf(ol[i]) < 0.01f;
            }
            check("a change of effect starts quiet", ok);
        }
    }

    printf("-- lofi: width spreads the sides\n");
    {
        int c;
        for (c = 0; c < 2; c++) {                                /* width 0: L = R exactly; width 127: they differ */
            uint8_t kn[4] = {64, 93, 78, (uint8_t)(c ? 127 : 0)};
            float diff = 0.0f, e2 = 0.0f;
            int same = 1;
            fxo_init(fx);
            fxo_set(FXT_LOFI, kn);
            for (b = 0; b < 60; b++) {
                for (i = 0; i < BLK; i++)
                    in[i] = 0.3f * noise();
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++) {
                    same &= ol[i] == orr[i];
                    diff += (ol[i] - orr[i]) * (ol[i] - orr[i]);
                    e2 += ol[i] * ol[i];
                }
            }
            snprintf(name, sizeof name, "  lofi width %d: the sides %s (L-R at %.1f dB of L)", c ? 127 : 0,
                     c ? "differ" : "are the same", (double)(10.0f * 0.30103f * fm_log2f(diff / e2 + 1e-12f)));
            check(name, c ? (!same && diff > e2 * 0.5f) : same);
        }
    }

    printf("-- master\n");
    {
        static float pl[BLK], pr[BLK], mll[BLK], mlr[BLK], ol2[BLK], or2[BLK], hist_l[BLK * 4], hist_r[BLK * 4];
        int ok = 1, n = 0;
        MS_INIT();
        memset(hist_l, 0, sizeof hist_l);
        memset(hist_r, 0, sizeof hist_r);
        for (b = 0; b < 200; b++) {
            for (i = 0; i < BLK; i++) {
                pl[i] = 0.3f * noise(); pr[i] = 0.3f * noise(); mll[i] = 0.3f * noise(); mlr[i] = 0.3f * noise();
                hist_l[(n + i) % (BLK * 4)] = pl[i] + mll[i];
                hist_r[(n + i) % (BLK * 4)] = pr[i] + mlr[i];
            }
            master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
            for (i = 0; i < BLK; i++) {
                int t0 = n + i - 64;                               /* the limiter looks 64 samples ahead */
                if (t0 >= 0)
                    ok &= ol2[i] == hist_l[t0 % (BLK * 4)] && or2[i] == hist_r[t0 % (BLK * 4)];
            }
            n += BLK;
        }
        check("EQ flat (64): bit-transparent (drums + melodic, 64 samples late)", ok);
        /* the EQ set: the bands move */
        {
            float lo0 = 0.0f, lo1 = 0.0f, hi0 = 0.0f, hi1 = 0.0f;
            int pass;
            for (pass = 0; pass < 2; pass++) {
                master_set(ms, MS_EQ_LO, pass ? 127 : 64);
                master_set(ms, MS_EQ_HI, pass ? 0 : 64);
                for (b = 0; b < 120; b++) {
                    for (i = 0; i < BLK; i++) {
                        pl[i] = pr[i] = 0.2f * fm_sin_turns((float)(b * BLK + i) * (60.0f / SR));
                        mll[i] = mlr[i] = 0.0f;
                    }
                    master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                    if (b >= 60)
                        for (i = 0; i < BLK; i++)
                            *(pass ? &lo1 : &lo0) += ol2[i] * ol2[i];
                }
                for (b = 0; b < 120; b++) {
                    for (i = 0; i < BLK; i++) {
                        pl[i] = pr[i] = 0.2f * fm_sin_turns((float)(b * BLK + i) * (10000.0f / SR));
                        mll[i] = mlr[i] = 0.0f;
                    }
                    master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                    if (b >= 60)
                        for (i = 0; i < BLK; i++)
                            *(pass ? &hi1 : &hi0) += ol2[i] * ol2[i];
                }
            }
            snprintf(name, sizeof name, "EQ low 127, high 0: low +12 dB (%.1f dB), high -12 dB (%.1f dB)",
                     (double)(10.0f * 0.30103f * fm_log2f(lo1 / lo0)), (double)(10.0f * 0.30103f * fm_log2f(hi1 / hi0)));
            check(name, lo1 > lo0 * 10.0f && lo1 < lo0 * 20.0f && hi1 < hi0 * 0.1f && hi1 > hi0 * 0.05f);
        }
        MS_INIT();
        {   /* the limiter: a signal at 4x full scale never passes 1.0 */
            float pk = 0.0f;
            master_set(ms, MS_LEVEL, 127);
            for (b = 0; b < 400; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 2.0f * noise();
                    mll[i] = mlr[i] = 2.0f * ((b & 8) ? 1.0f : -1.0f);
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                for (i = 0; i < BLK; i++) {
                    ok &= ol2[i] == ol2[i];
                    pk = fm_maxf(pk, fm_maxf(fm_fabsf(ol2[i]), fm_fabsf(or2[i])));
                }
            }
            snprintf(name, sizeof name, "limiter on a 4x signal: peak %.3f, no NaN", (double)pk);
            check(name, ok && pk <= 1.0f);
        }
        MS_INIT();
        {   /* CLIP: a soft clip before the limiter. At 127 a 4x signal still never passes 1.0; a -12 dBFS sine
             * (0.25 peak, this build's bus at unity: MST_HEADROOM=1.0f) comes out louder by more than 6 dB */
            float pk = 0.0f, e0 = 0.0f, e1 = 0.0f;
            int pass;
            master_set(ms, MS_CLIP, 127);
            master_set(ms, MS_LEVEL, 127);
            for (b = 0; b < 400; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 2.0f * noise();
                    mll[i] = mlr[i] = 2.0f * ((b & 8) ? 1.0f : -1.0f);
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                for (i = 0; i < BLK; i++) {
                    ok &= ol2[i] == ol2[i];
                    pk = fm_maxf(pk, fm_maxf(fm_fabsf(ol2[i]), fm_fabsf(or2[i])));
                }
            }
            snprintf(name, sizeof name, "clip 127 on a 4x signal: peak %.3f, no NaN", (double)pk);
            check(name, ok && pk <= 1.0f);
            for (pass = 0; pass < 2; pass++) {
                float ph = 0.0f, *e = pass ? &e1 : &e0;
                MS_INIT();
                master_set(ms, MS_CLIP, pass ? 127 : 0);
                for (b = 0; b < 200; b++) {
                    for (i = 0; i < BLK; i++) {
                        ph += 220.0f / SR;
                        if (ph >= 1.0f) ph -= 1.0f;
                        pl[i] = pr[i] = 0.0f;
                        mll[i] = mlr[i] = 0.25f * fm_sin_turns(ph);    /* 0.25 peak on the bus */
                    }
                    master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                    if (b >= 100)
                        for (i = 0; i < BLK; i++)
                            *e += ol2[i] * ol2[i];
                }
            }
            snprintf(name, sizeof name, "clip 127 on a -12 dB sine: %+.1f dB", (double)(10.0f * 0.30103f * fm_log2f(e1 / e0)));
            check(name, e1 > e0 * 4.0f);
        }
        MS_INIT();
        {   /* the compressor at 100: a loud sine is pulled down, the meter shows it */
            float g0 = 0.0f, g1 = 0.0f;
            master_set(ms, MS_COMP, 100);
            for (b = 0; b < 400; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 0.0f;
                    mll[i] = mlr[i] = 0.5f * fm_sin_turns((float)(b * BLK + i) * (200.0f / SR));
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                if (b >= 300)
                    for (i = 0; i < BLK; i++)
                        g1 += ol2[i] * ol2[i];
            }
            snprintf(name, sizeof name, "compressor 100 on a -6 dB sine: %.1f dB of reduction shown", (double)master_gr_db(ms));
            check(name, master_gr_db(ms) > 3.0f);
            master_set(ms, MS_COMP, 0);
            for (b = 0; b < 400; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 0.0f;
                    mll[i] = mlr[i] = 0.05f * fm_sin_turns((float)(b * BLK + i) * (200.0f / SR));
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                if (b >= 300)
                    for (i = 0; i < BLK; i++)
                        g0 += ol2[i] * ol2[i];
            }
            master_set(ms, MS_COMP, 100);
            g1 = 0.0f;
            for (b = 0; b < 400; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 0.0f;
                    mll[i] = mlr[i] = 0.05f * fm_sin_turns((float)(b * BLK + i) * (200.0f / SR));
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                if (b >= 300)
                    for (i = 0; i < BLK; i++)
                        g1 += ol2[i] * ol2[i];
            }
            check("compressor 100 lifts a quiet signal (makeup)", g1 > g0 * 2.0f);
        }
        {   /* group levels: perc at 0 mutes the percussion group */
            float e = 0.0f;
            MS_INIT();
            master_set(ms, MS_PERC, 0);
            for (b = 0; b < 200; b++) {
                for (i = 0; i < BLK; i++) {
                    pl[i] = pr[i] = 0.3f * noise();
                    mll[i] = mlr[i] = 0.0f;
                }
                master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                if (b >= 150)                                      /* the level glides ~10 ms, then lands */
                    for (i = 0; i < BLK; i++)
                        e += ol2[i] * ol2[i];
            }
            check("perc level 0 silences the percussion group (after its glide)", e == 0.0f);
        }
        {   /* PUMP (X0X's): a kick ducks the mix by the depth and swells back over the release */
            static float g[700], g2[700];
            static float ref_l[200 * BLK], ref_r[200 * BLK];
            int same = 1;
            float d, d2, at;
            /* depth 0 (a new project's): a hit changes nothing, sample for sample, at the compressor's 30 too */
            for (int c = 0; c < 2; c++) {
                MS_INIT();
                master_set(ms, MS_COMP, 30);
                rng = 777;
                for (b = 0; b < 200; b++) {
                    if (c && b % 20 == 3)
                        for (int s2 = 0; s2 < NPB; s2++)
                            master_key(ms, s2, 127, s2 == PB_KICK);
                    for (i = 0; i < BLK; i++) {
                        pl[i] = 0.3f * noise(); pr[i] = 0.3f * noise(); mll[i] = 0.3f * noise(); mlr[i] = 0.3f * noise();
                    }
                    master_process(ms, pl, pr, mll, mlr, ol2, or2, BLK);
                    for (i = 0; i < BLK; i++) {
                        if (!c) {
                            ref_l[b * BLK + i] = ol2[i];
                            ref_r[b * BLK + i] = or2[i];
                        } else
                            same &= ol2[i] == ref_l[b * BLK + i] && or2[i] == ref_r[b * BLK + i];
                    }
                }
            }
            check("pump 0: hits change nothing (bit-identical, compressor at 30)", same);
            /* 24 dB (127), accent off, by the kick, the compressor off: down 24 dB within ~30 ms, back with the
             * release (107 ms: a third of the dip left after one time constant), whole after ~0.7 s */
            MS_INIT();
            master_set(ms, MS_PUMP, 127);
            master_set(ms, MS_PUMP_ACC, 0);
            pump_trace(g, 700, 20, -1, PB_KICK, 64);
            d = trace_min(g, 20, 60);
            for (b = 20; b < 700 && g[b] > -21.6f; b++)    /* (block 0 is the limiter's lookahead: silence) */
                ;
            at = (float)(b - 20) * (float)BLK * 1000.0f / SR;
            snprintf(name, sizeof name, "pump 24 dB: a kick ducks %.1f dB, 90 %% of it in %.0f ms", (double)-d, (double)at);
            check(name, d < -23.0f && d > -24.5f && at < 45.0f && trace_min(g, 2, 20) > -0.01f);
            for (b = 20; b < 700 && g[b] > d + 0.01f; b++)
                ;
            {
                int tb = b + (int)(master_pump_ms(MS_PUMP_REL_DEF) * 0.001f * SR / BLK + 0.5f);
                snprintf(name, sizeof name, "  release 107 ms: %.1f dB of the dip left one time constant on", (double)-g[tb]);
                check(name, g[tb] < -6.5f && g[tb] > -11.0f);
                snprintf(name, sizeof name, "  swelled back: %.2f dB after 0.8 s", (double)-g[20 + (int)(0.8f * SR / BLK)]);
                check(name, g[20 + (int)(0.8f * SR / BLK)] > -0.1f);
            }
            /* a longer release swells back slower */
            MS_INIT();
            master_set(ms, MS_PUMP, 127);
            master_set(ms, MS_PUMP_ACC, 0);
            master_set(ms, MS_PUMP_REL, 100);
            pump_trace(g2, 700, 20, -1, PB_KICK, 64);
            snprintf(name, sizeof name, "  release %.0f ms: %.1f dB left at 300 ms (107 ms: %.1f)", (double)master_pump_ms(100),
                     (double)-g2[20 + (int)(0.3f * SR / BLK)], (double)-g[20 + (int)(0.3f * SR / BLK)]);
            check(name, g2[20 + (int)(0.3f * SR / BLK)] < g[20 + (int)(0.3f * SR / BLK)] - 3.0f);
            /* accent on: a soft hit pumps less than a full one (0.5 .. 1 of the depth) */
            MS_INIT();
            master_set(ms, MS_PUMP, 127);
            pump_trace(g, 100, 10, -1, PB_KICK, 127);
            MS_INIT();
            master_set(ms, MS_PUMP, 127);
            pump_trace(g2, 100, 10, -1, PB_KICK, 40);
            d = trace_min(g, 10, 60);
            d2 = trace_min(g2, 10, 60);
            snprintf(name, sizeof name, "  accent: velocity 127 ducks %.1f dB, 40 ducks %.1f dB", (double)-d, (double)-d2);
            check(name, d < -23.0f && d2 > -17.5f && d2 < -15.0f);
            /* 12 dB (64) by track 3: the kick and track 2 leave it, track 3 ducks it 12 dB, the metronome not */
            MS_INIT();
            master_set(ms, MS_PUMP, 64);
            master_set(ms, MS_PUMP_BY, PB_T1 + 2);
            pump_trace(g, 60, 10, 30, PB_KICK, 127);
            d = trace_min(g, 2, 60);
            pump_trace(g, 60, 10, 30, PB_T1 + 1, 127);
            d = fm_minf(d, trace_min(g, 2, 60));
            pump_trace(g, 60, 10, 30, PB_METRO, 127);
            d = fm_minf(d, trace_min(g, 2, 60));
            pump_trace(g2, 60, 10, -1, PB_T1 + 2, 127);
            d2 = trace_min(g2, 10, 60);
            snprintf(name, sizeof name, "  pump by T3: others %.2f dB, T3 %.1f dB (12.1)", (double)d, (double)d2);
            check(name, d > -0.01f && d2 < -11.5f && d2 > -12.5f);
            check("  the duck shown (master_pump_db)", master_pump_db(ms) > 1.0f);
            {   /* a kit's hit keys it: the drums (the kick itself) not ducked, the melodic group ducked; a melodic
                 * track's note: the drums ducked too */
                static float zz[BLK], dd[BLK], o1[BLK], o2[BLK];
                float lo_k = 1e9f, lo_m = 1e9f;
                for (int pass = 0; pass < 2; pass++) {
                    MS_INIT();
                    master_set(ms, MS_PUMP, 127);
                    master_set(ms, MS_PUMP_ACC, 0);
                    if (pass)
                        master_set(ms, MS_PUMP_BY, PB_T1 + 1);
                    for (b = 0; b < 60; b++) {
                        if (b == 20)
                            master_key(ms, pass ? PB_T1 + 1 : PB_KICK, 127, !pass);
                        for (i = 0; i < BLK; i++)
                            zz[i] = 0.0f, dd[i] = 0.1f;
                        master_process(ms, dd, dd, zz, zz, o1, o2, BLK);
                        for (i = 0; i < BLK; i++)
                            if (b > 20)
                                *(pass ? &lo_m : &lo_k) = fm_minf(pass ? lo_m : lo_k, o1[i]);
                    }
                }
                snprintf(name, sizeof name, "  a kit's hit leaves the drums whole (%.2f), a melodic note ducks them (%.3f)",
                         (double)lo_k, (double)lo_m);
                check(name, lo_k > 0.099f && lo_m < 0.02f);
            }
            /* with the compressor: the pump adds to its reduction */
            MS_INIT();
            master_set(ms, MS_COMP, 60);
            pump_trace(g, 60, -1, -1, PB_KICK, 127);
            master_set(ms, MS_PUMP, 127);
            pump_trace(g2, 60, 10, -1, PB_KICK, 127);
            snprintf(name, sizeof name, "  under the compressor: %.1f dB, with a kick %.1f dB", (double)g[59],
                     (double)trace_min(g2, 10, 60));
            check(name, trace_min(g2, 10, 60) < g[59] - 18.0f);
        }
    }

    printf("-- the master filter (drums, melodic, mix)\n");
    {
        static float pl[BLK], pr[BLK], mll[BLK], mlr[BLK], ol2[BLK], or2[BLK], hl[BLK * 4], hr[BLK * 4];
        int k;
        for (k = 0; k < NMF; k++) {              /* the drums' (MF_DRUMS), the melodic group's, the mix's */
            const int fk = MF_K[k], rk = MS_FRES;
            const char *wh = k == MF_DRUMS ? "drums" : k == MF_MEL ? "melodic" : "mix";
            /* the centre and its dead zone (62..66), any resonance: bit-transparent; on and back: transparent again
             * once it has faded out */
            {
                static const int V[4] = {64, 62, 66, 64};
                int ok = 1, n = 0, j;
                MS_INIT();
                master_set(ms, rk, 127);
                for (b = 0; b < 400; b++) {
                    j = b < 100 ? b / 25 : b < 200 ? -1 : 3;
                    master_set(ms, fk, j < 0 ? 20 : V[j]);     /* (blocks 100..199: a low-pass, then 64) */
                    for (i = 0; i < BLK; i++) {
                        pl[i] = 0.3f * noise(); pr[i] = 0.3f * noise(); mll[i] = 0.3f * noise(); mlr[i] = 0.3f * noise();
                        hl[(n + i) % (BLK * 4)] = pl[i] + mll[i];
                        hr[(n + i) % (BLK * 4)] = pr[i] + mlr[i];
                    }
                    mst_run(pl, pr, mll, mlr, 0, 0, ol2, or2, BLK);
                    for (i = 0; i < BLK; i++) {
                        int t0 = n + i - 64;
                        if (t0 >= 0 && (b < 100 || b >= 260))      /* (60 blocks, 87 ms, to fade out) */
                            ok &= ol2[i] == hl[t0 % (BLK * 4)] && or2[i] == hr[t0 % (BLK * 4)];
                    }
                    n += BLK;
                }
                snprintf(name, sizeof name, "%s filter at 62..66 (res 127): bit-transparent; again once turned back", wh);
                check(name, ok);
            }
            /* a quarter of the way left: a low-pass; a tone an octave above its cutoff ~12 dB down from one three
             * octaves below. A quarter right: a high-pass, an octave below its cutoff likewise */
            {
                float hz = master_filter_hz(48), pass = mf_tone(k, 48, 0, hz * 0.125f, 0.1f, 0), at = mf_tone(k, 48, 0, hz * 2.0f, 0.1f, 0);
                snprintf(name, sizeof name, "%s low-pass at 48 (%.0f Hz): an octave above %.1f dB", wh, (double)hz,
                         (double)(at - pass));
                check(name, at - pass < -10.0f && at - pass > -18.0f);
                hz = -master_filter_hz(80);
                pass = mf_tone(k, 80, 0, hz * 8.0f, 0.1f, 0);
                at = mf_tone(k, 80, 0, hz * 0.5f, 0.1f, 0);
                snprintf(name, sizeof name, "%s high-pass at 80 (%.0f Hz): an octave below %.1f dB", wh, (double)hz,
                         (double)(at - pass));
                check(name, at - pass < -10.0f && at - pass > -18.0f);
                if (k == MF_DRUMS) {             /* their sends through it as their pair (the low-pass at 48) */
                    float h2 = master_filter_hz(48), sp = mf_tone(k, 48, 0, h2 * 0.125f, 0.1f, 1),
                          sa = mf_tone(k, 48, 0, h2 * 2.0f, 0.1f, 1);
                    snprintf(name, sizeof name, "  the drums' sends too: an octave above %.1f dB", (double)(sa - sp));
                    check(name, sa - sp < -10.0f && sa - sp > -18.0f);
                }
                /* the resonance made up for: at the cutoff a peak, the pass band a little lower, never a jump */
                {
                    float p0 = mf_tone(k, 48, 127, master_filter_hz(48) * 0.125f, 0.1f, 0);
                    float pk = mf_tone(k, 48, 127, master_filter_hz(48), 0.1f, 0);
                    snprintf(name, sizeof name, "  res 127: pass band %+.1f dB, the cutoff %+.1f dB", (double)(p0 - pass),
                             (double)(pk - pass));
                    check(name, p0 - pass > -12.0f && p0 - pass < 0.5f && pk - pass < 9.0f && pk - pass > 3.0f);
                }
            }
            /* full resonance on full-scale noise, the knob at its ends and swept across: never past the limiter's
             * ceiling, no NaN */
            {
                float pk = 0.0f;
                int ok = 1;
                MS_INIT();
                master_set(ms, rk, 127);
                master_set(ms, MS_LEVEL, 127);
                for (b = 0; b < 1400; b++) {
                    int v = b < 200 ? 0 : b < 400 ? 127 : (b * 7) % 255;
                    master_set(ms, fk, v > 127 ? 255 - v : v);
                    for (i = 0; i < BLK; i++) {
                        pl[i] = pr[i] = noise();
                        mll[i] = noise();
                        mlr[i] = noise();
                    }
                    mst_run(pl, pr, mll, mlr, 0, 0, ol2, or2, BLK);
                    for (i = 0; i < BLK; i++) {
                        ok &= ol2[i] == ol2[i] && or2[i] == or2[i];
                        pk = fm_maxf(pk, fm_maxf(fm_fabsf(ol2[i]), fm_fabsf(or2[i])));
                    }
                }
                snprintf(name, sizeof name, "  res 127 on full-scale noise, swept: peak %.3f, no NaN", (double)pk);
                check(name, ok && pk <= 1.0f);
            }
        }
    }

    printf("-- the reverb's SPU modes\n");
    {
        int ok = 1;
        for (t = FXT_REVERB + RV_ROOM; t < NFXPICK; t++) {   /* each decays (the chaos echo: at decay 0) */
            uint8_t kn[4] = {RV_SPU_DEFAULT[0], RV_SPU_DEFAULT[1], RV_SPU_DEFAULT[2], RV_SPU_DEFAULT[3]};
            int chaos = t == FXT_REVERB + RV_CHAOS_ECHO;
            float pk = 0.0f;
            if (chaos)
                kn[1] = 0;
            run_fx(t, kn, &r, 0);
            for (b = 0; b < 20 * SR / BLK; b++) {             /* 20 s of silence: it empties */
                memset(in, 0, sizeof in);
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
            }
            for (i = 0; i < BLK; i++)
                pk = fm_maxf(pk, fm_fabsf(ol[i]) + fm_fabsf(orr[i]));
            snprintf(name, sizeof name, "  %-10s after the burst %6.1f dB, a second on %6.1f dB, 20 s on %s", fx_pick_name(t),
                     (double)db(r.rms_after), (double)db(r.rms_end), pk < 1e-5f ? "silent" : "NOT silent");
            check(name, !r.nan && r.peak < 4.0f && r.rms_after > 0.001f && r.rms_end < r.rms_after * (chaos ? 0.5f : 0.9f) &&
                        pk < 1e-5f);
        }
        {   /* the chaos echo at its own decay: almost endless, still bounded */
            static const uint8_t kn[4] = {127, 127, 64, 0};
            float pk = 0.0f;
            fxo_init(fx);
            fxo_set(FXT_REVERB + RV_CHAOS_ECHO, kn);
            for (b = 0; b < 30 * SR / BLK; b++) {
                for (i = 0; i < BLK; i++)
                    in[i] = b * BLK + i < SR ? 0.5f * noise() : 0.0f;
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++) {
                    ok &= ol[i] == ol[i] && orr[i] == orr[i];
                    pk = fm_maxf(pk, fm_maxf(fm_fabsf(ol[i]), fm_fabsf(orr[i])));
                }
            }
            snprintf(name, sizeof name, "  chaos echo at decay 127, 30 s: peak %.2f, no NaN", (double)pk);
            check(name, ok && pk < 4.0f);
        }
        {   /* size: the hall's tail later at x4 (the console's) than at x1 (psxverb's) */
            static const uint8_t k0[4] = {0, 64, 64, 0}, k1[4] = {127, 64, 64, 0};
            float c0 = centre_time(FXT_REVERB + RV_HALL, k0), c1 = centre_time(FXT_REVERB + RV_HALL, k1);
            snprintf(name, sizeof name, "  hall size 0 -> 127: the energy's centre %.3f s -> %.3f s", (double)c0, (double)c1);
            check(name, c1 > c0 * 2.0f);
        }
        {   /* damp darkens the tail */
            static const uint8_t k0[4] = {127, 64, 64, 0}, k1[4] = {127, 64, 64, 127};
            float br[2];
            impulse(FXT_REVERB + RV_STUDIO_L, k0, imp_l, imp_r, SR);
            br[0] = bright(imp_l, 4410, SR);
            impulse(FXT_REVERB + RV_STUDIO_L, k1, imp_l, imp_r, SR);
            br[1] = bright(imp_l, 4410, SR);
            snprintf(name, sizeof name, "  studio L damp 0 -> 127: the tail darker (%.4f -> %.4f)", (double)br[0], (double)br[1]);
            check(name, br[1] < br[0] * 0.7f);
        }
        {   /* another mode mid-tail: the area emptied, the new one starts quiet */
            static const uint8_t kn[4] = {127, 64, 64, 0};
            float pk = 0.0f;
            run_fx(FXT_REVERB + RV_HALL, kn, &r, 0);
            fxo_set(FXT_REVERB + RV_ROOM, kn);
            for (b = 0; b < 100; b++) {
                memset(in, 0, sizeof in);
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++)
                    pk = fm_maxf(pk, fm_fabsf(ol[i]));
            }
            snprintf(name, sizeof name, "  hall -> room mid-tail: the room starts quiet (peak %.6f)", (double)pk);
            check(name, pk < 1e-4f);
        }
    }

    printf("-- cost, instructions a sample\n");
    {
        static float in2[256], a[256], c[256], p1[256], p2[256], m1[256], m2[256];
        uint64_t i0, di;
        for (t = 0; t < NFXPICK; t++) {
            static const uint8_t mid[4] = {64, 64, 64, 64};
            fxo_init(fx);
            fxo_set(t, t > FXT_REVERB ? RV_SPU_DEFAULT : mid);
            for (b = 0; b < 40; b++)                          /* (an SPU mode clears its area first) */
                fx_process(fx, in2, a, c, 256);
            for (b = 0; b < 20; b++) {
                for (i = 0; i < 256; i++)
                    in2[i] = 0.3f * noise();
                fx_process(fx, in2, a, c, 256);
            }
            i0 = instr_now();
            for (b = 0; b < 20; b++)
                fx_process(fx, in2, a, c, 256);
            di = instr_now() - i0;
            printf("  %-11s %5.0f\n", fx_pick_name(t), (double)di / (20.0 * 256.0));
        }
        MS_INIT();
        for (i = 0; i < 256; i++) {
            p1[i] = p2[i] = 0.3f * noise();
            m1[i] = m2[i] = 0.3f * noise();
        }
        for (b = 0; b < 10; b++)
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        i0 = instr_now();
        for (b = 0; b < 20; b++)
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        di = instr_now() - i0;
        printf("  master off  %5.0f  (levels and the limiter)\n", (double)di / (20.0 * 256.0));
        master_set(ms, MS_EQ_LO, 80);
        master_set(ms, MS_COMP, 80);
        for (b = 0; b < 10; b++)
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        i0 = instr_now();
        for (b = 0; b < 20; b++)
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        di = instr_now() - i0;
        printf("  master all  %5.0f  (EQ, compressor, limiter)\n", (double)di / (20.0 * 256.0));
        master_set(ms, MS_PUMP, 64);
        for (b = 0; b < 10; b++)
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        i0 = instr_now();
        for (b = 0; b < 20; b++) {
            if (!(b & 3))
                master_key(ms, PB_KICK, 127, 1);
            master_process(ms, p1, p2, m1, m2, a, c, 256);
        }
        di = instr_now() - i0;
        printf("  master pump %5.0f  (all, and the pump pumping)\n", (double)di / (20.0 * 256.0));
        MS_INIT();
        master_set(ms, MS_COMP, 80);
        master_set(ms, MS_DFILT, 40);
        master_set(ms, MS_MELF, 30);
        master_set(ms, MS_MFILT, 90);
        master_set(ms, MS_FRES, 60);
        for (b = 0; b < 10; b++)
            mst_run(p1, p2, m1, m2, 0, 0, a, c, 256);
        i0 = instr_now();
        for (b = 0; b < 20; b++)
            mst_run(p1, p2, m1, m2, 0, 0, a, c, 256);
        di = instr_now() - i0;
        printf("  master filt %5.0f  (comp, the three filters)\n", (double)di / (20.0 * 256.0));
        for (b = 0; b < 20; b++) {
            master_set(ms, MS_MFILT, 90 + (b & 1));
            mst_run(p1, p2, m1, m2, 0, 0, a, c, 256);
        }
        i0 = instr_now();
        for (b = 0; b < 20; b++) {
            master_set(ms, MS_MFILT, 90 + (b & 1) * 20);
            master_set(ms, MS_DFILT, 40 - (b & 1) * 20);
            master_set(ms, MS_MELF, 30 + (b & 1) * 10);
            mst_run(p1, p2, m1, m2, 0, 0, a, c, 256);
        }
        di = instr_now() - i0;
        printf("  master move %5.0f  (the same, the filters gliding)\n", (double)di / (20.0 * 256.0));
    }
    {   /* the engine runs the chorus, the delay and the plate a block behind (fx_process_lag): their output must be
         * where it was, but for the lines' rounding (a noise burst, then its tail; the send a block late) */
        static float xa[SR * 3], ya_l[SR * 3], ya_r[SR * 3], yb_l[SR * 3], yb_r[SR * 3];
        static const int picks[3] = {FXT_CHORUS, FXT_DELAY, FXT_REVERB};
        static const uint8_t kn[3][4] = {{50, 86, 90, 127}, {40, 64, 86, 100}, {100, 40, 44, 72}};   /* (the
                                                   * delay's repeats 86: 0.82, the 110 of before format 27) */
        const int L = 256, n = SR * 3;
        printf("-- a block behind (fx_process_lag, 256 samples): the same output, but for the lines' rounding\n");
        for (i = 0; i < n; i++)               /* (never silent: a sleeping line would skip a block in one run only) */
            xa[i] = (i < SR / 3 ? 0.4f : 0.001f) * noise();
        for (t = 0; t < 3; t++) {
            float pk = 0.0f, err = 0.0f;
            for (b = 0; b < 2; b++) {
                float *yl = b ? yb_l : ya_l, *yr = b ? yb_r : ya_r;
                fxo_init(fx);
                fxo_set(picks[t], kn[t]);
                fx_tempo(fx, 120.0f);
                for (i = 0; i < n; i++)
                    yl[i] = yr[i] = 0.0f;
                for (i = 0; i + L <= n; i += L) {
                    static float blk[256];
                    int j;
                    for (j = 0; j < L; j++)
                        blk[j] = b ? (i + j >= L ? xa[i + j - L] : 1e-30f) : xa[i + j];   /* (not 0: awake) */
                    fx_process_lag(fx, blk, yl + i, yr + i, (uint32_t)L, b ? L : 0);
                }
            }
            for (i = 0; i < n; i++) {
                pk = fm_maxf(pk, fm_maxf(fm_fabsf(ya_l[i]), fm_fabsf(ya_r[i])));
                err = fm_maxf(err, fm_maxf(fm_fabsf(ya_l[i] - yb_l[i]), fm_fabsf(ya_r[i] - yb_r[i])));
            }
            snprintf(name, sizeof name, "  %-8s peak %6.1f dB, the largest difference %6.1f dB under it", FXT_NAME[picks[t]],
                     (double)db(pk), (double)(db(pk) - db(err)));
            check(name, pk > 0.01f && db(pk) - db(err) > (picks[t] == FXT_REVERB ? 45.0f : 60.0f));   /* (the plate's
                                                   * 12-bit combs: its own rounding, recirculated, is of that size) */
        }
    }
    printf("-- the delay's REPEATS held, WOBBLE, SMEAR (format 27)\n");
    {   /* a pluck (20 ms of noise) into a 1/8 delay at 120 (0.25 s), tone 100: render 16 bars (32 s). env[r]: each
         * repeat's peak (r 1..127, the 0.25 s after it) */
        static float l[SR * 32], r_[SR * 32];
        static float env[4][128];
        static const uint8_t wob[4] = {0, 0, 127, 0}, smr[4] = {0, 0, 0, 127}, rep[4] = {56, 127, 127, 127};
        const int slot = SR / 4, n = SR * 32;
        for (int q = 0; q < 4; q++) {
            uint8_t kn[4] = {83, 64, 0, 100};          /* (83: 1/8) */
            kn[2] = rep[q];
            fxo_init(fx);
            fxo_mod(wob[q], smr[q]);
            fxo_set(FXT_DELAY, kn);
            fx_tempo(fx, 120.0f);
            for (i = 0; i < n; i += BLK) {
                for (int j = 0; j < BLK; j++)
                    in[j] = i + j < SR / 50 ? 0.5f * noise() : 0.0f;
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (int j = 0; j < BLK; j++)
                    l[i + j] = ol[j], r_[i + j] = orr[j];
            }
            for (int k = 0; k < 128; k++) {
                float pk = 0.0f;
                for (i = k * slot; i < (k + 1) * slot && i < n; i++)
                    pk = fm_maxf(pk, fm_maxf(fm_fabsf(l[i]), fm_fabsf(r_[i])));
                env[q][k] = pk;
            }
        }
        snprintf(name, sizeof name, "repeats 56: repeat 8 %.1f dB under the first (7.95 to -60 dB: ~-50)",
                 (double)(db(env[0][1]) - db(env[0][8])));
        check(name, db(env[0][1]) - db(env[0][8]) > 35.0f && db(env[0][1]) - db(env[0][8]) < 65.0f);
        {
            float top = 0.0f;
            for (int k = 2; k < 128; k++)
                top = fm_maxf(top, env[1][k]);
            snprintf(name, sizeof name, "repeats 127 (held): after 16 bars %.1f dB under the first, never above it (%.1f)",
                     (double)(db(env[1][1]) - db(env[1][127])), (double)(db(top) - db(env[1][1])));
            check(name, db(env[1][1]) - db(env[1][127]) < 40.0f && db(top) <= db(env[1][1]) + 1.0f);
        }
        for (int q = 2; q < 4; q++) {
            float dn, top = 0.0f;
            for (int k = 2; k < 128; k++)
                top = fm_maxf(top, env[q][k]);
            dn = db(env[q][64]);
            snprintf(name, sizeof name, "%s 127, held: after 8 bars %.1f dB under the first, never above it (%.1f)",
                     q == 2 ? "wobble" : "smear", (double)(db(env[q][1]) - dn), (double)(db(top) - db(env[q][1])));
            check(name, db(env[q][1]) - dn < 40.0f && db(top) <= db(env[q][1]) + 1.0f);
        }
    }
    {   /* the first repeat: with wobble or smear off it is the plain delay's; smear on keeps it on the beat (its
         * allpasses' delay taken off the time: the first repeat's peak within 2 ms of the plain one's) */
        static float a[SR + BLK], c[SR + BLK];       /* (whole blocks: the last runs past the second) */
        int at[2] = {0, 0};
        for (int q = 0; q < 2; q++) {
            uint8_t kn[4] = {70, 64, 100, 100};
            float *y = q ? c : a, pk = 0.0f;
            fxo_init(fx);
            fxo_mod(0, q ? 127 : 0);
            fxo_set(FXT_DELAY, kn);
            fx_tempo(fx, 120.0f);
            for (i = 0; i < SR; i += BLK) {
                for (int j = 0; j < BLK; j++)
                    in[j] = i + j == 0 ? 0.8f : 0.0f;
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (int j = 0; j < BLK; j++)
                    y[i + j] = ol[j] + orr[j];
            }
            for (i = SR / 8; i < SR * 3 / 8; i++)
                if (fm_fabsf(y[i]) > pk)
                    pk = fm_fabsf(y[i]), at[q] = i;
        }
        snprintf(name, sizeof name, "smear: the first repeat at %.1f ms (plain %.1f)", (double)at[1] * 1000.0 / SR,
                 (double)at[0] * 1000.0 / SR);
        check(name, (at[1] > at[0] ? at[1] - at[0] : at[0] - at[1]) < SR / 500);
    }
    printf("-- shimmer: lush with its output an octave up fed back\n");
    {   /* a 220 Hz tone for half a second into lush and into shimmer (the same knobs, its own at the top): the tail's
         * energy at 440 Hz (the octave) over its 220 Hz grows with shimmer; finite, bounded, it ends */
        static float l[4 * SR], rr[4 * SR];
        static const int modes[2] = {RV_LUSH, RV_SHIMMER};
        (void)rr;
        double oct[2];
        float pk[2] = {0.0f, 0.0f}, end = 0.0f;
        for (int q = 0; q < 2; q++) {
            uint8_t kn[4] = {64, 100, 72, 127};
            int n = 0;
            fxo_init(fx);
            fxo_set(FXT_REVERB + modes[q], kn);
            for (b = 0; b < 30; b++) {                       /* (the line cleared first: a new mode is silent a while) */
                memset(in, 0, sizeof in);
                fx_process(fx, in, ol, orr, BLK);
            }
            for (b = 0; b < 4 * SR / BLK; b++) {
                for (i = 0; i < BLK; i++)
                    in[i] = n + i < SR / 2 ? 0.3f * fm_sinf(6.2831853f * 220.0f * (float)(n + i) / (float)SR) : 0.0f;
                memset(ol, 0, sizeof ol);
                memset(orr, 0, sizeof orr);
                fx_process(fx, in, ol, orr, BLK);
                for (i = 0; i < BLK; i++) {
                    l[n + i] = ol[i];
                    rr[n + i] = orr[i];
                    pk[q] = fm_maxf(pk[q], fm_maxf(fm_fabsf(ol[i]), fm_fabsf(orr[i])));
                }
                n += BLK;
            }
            {   /* the tail, 1 .. 2.5 s: 440 over 220 (Goertzel) */
                double e1 = 0.0, e2 = 0.0;
                for (int f = 0; f < 2; f++) {
                    double w = 6.283185307 * (f ? 440.0 : 220.0) / SR, c = 2.0 * (double)fm_cosf((float)w), s1 = 0.0, s2 = 0.0;
                    for (i = SR; i < 5 * SR / 2; i++) {
                        double s0 = (double)l[i] + c * s1 - s2;
                        s2 = s1;
                        s1 = s0;
                    }
                    *(f ? &e2 : &e1) = s1 * s1 + s2 * s2 - c * s1 * s2;
                }
                oct[q] = e2 / (e1 + 1e-12);
            }
            if (q)
                for (i = 7 * SR / 2; i < 4 * SR; i++)
                    end = fm_maxf(end, fm_fabsf(l[i]));
        }
        snprintf(name, sizeof name, "  the octave over the note in the tail: lush %.3g, shimmer %.3g; peaks %.2f, %.2f",
                 oct[0], oct[1], (double)pk[0], (double)pk[1]);
        check(name, oct[1] > oct[0] * 4.0 && pk[1] < 2.0f && end < pk[1]);
    }
    printf("-- the master's slot (Master FX: the one effects list, its memory the pool's)\n");
    {   /* an impulse on the melodic group through the master's delay (what its time needs of the pool, cleared a slice a call:
         * fx.h master_memory), and the same with no memory (dry, sample for sample as off); tape's wow a block there,
         * none on a track; mix 0 while it sounds: the delay a block more (fading to dry, its memory kept), then off, no
         * memory asked */
        static float pl[BLK], pr[BLK], ml[BLK], mr[BLK], ol2[BLK], or2[BLK], ref[SR + BLK];
        float late[2] = {0.0f, 0.0f};
        int calls = 0, dry_same = 1;
        for (int c = 0; c < 3; c++) {           /* c 0: off; 1: the delay with no memory; 2: with its memory */
            MS_INIT();
            master_tempo(ms, 120.0f);
            if (c) {
                master_set(ms, MS_CTYPE, EF_DELAY);
                master_set(ms, MS_CAMT, EFX[EF_DELAY].def[0]);
                master_set(ms, MS_CTONE, EFX[EF_DELAY].def[1]);
                master_set(ms, MS_CK3, EFX[EF_DELAY].def[2]);
                master_set(ms, MS_CMIX, 64);
            }
            if (c == 2)
                for (calls = 1; master_memory(ms, efx_pool[0], master_need(ms)); calls++)
                    ;
            for (b = 0; b * BLK < SR; b++) {
                for (i = 0; i < BLK; i++)
                    pl[i] = pr[i] = mr[i] = 0.0f, ml[i] = b == 0 && i == 0 ? 0.5f : 0.0f;
                master_process(ms, pl, pr, ml, mr, ol2, or2, BLK);
                for (i = 0; i < BLK; i++) {
                    if (!c)
                        ref[b * BLK + i] = ol2[i];
                    else if (c == 1)
                        dry_same &= ol2[i] == ref[b * BLK + i];
                    if (c && b * BLK + i > SR / 10)
                        late[c - 1] += ol2[i] * ol2[i];
                }
            }
        }
        snprintf(name, sizeof name, "delay on the master: %d blocks, cleared in %d calls; an echo %.2g, none without memory",
                 master_need(ms), calls, (double)late[1]);
        /* (a delay takes what its time needs at the tempo, 2026-11-27: its default time at 120 BPM) */
        const int dneed = efx_delay_blocks(EFX[EF_DELAY].def[0], 0, 120.0f, 0, 2);   /* (its extras left at 0 here:
                                                  * fine -25 %) */
        check(name, master_need(ms) == dneed && dneed < efx_need(EF_DELAY, 0, 0) &&
                    calls == (master_need(ms) + EFX_CLR - 1) / EFX_CLR &&
                    late[1] > 1e-4f && late[0] == 0.0f && dry_same && master_room(ms));
        master_set(ms, MS_CMIX, 0);             /* (while it sounds: the delay a block more, fading to dry, then off) */
        for (b = 0; b < 2; b++) {
            for (i = 0; i < BLK; i++)
                pl[i] = pr[i] = ml[i] = mr[i] = 0.0f;
            if (!b)
                check("  at mix 0: the delay a block more (its fade), its memory kept",
                      master_need(ms) == dneed);
            master_memory(ms, efx_pool[0], master_need(ms));
            master_process(ms, pl, pr, ml, mr, ol2, or2, BLK);
        }
        check("  at mix 0: off, no memory asked", master_need(ms) == 0);
        master_set(ms, MS_CTYPE, EF_TAPE);
        master_set(ms, MS_CMIX, 127);
        master_memory(ms, efx_pool[0], master_need(ms));
        check("  tape: its wow's line a block on the master and a send, none on a track",
              master_need(ms) == 1 && efx_need(EF_TAPE, 0, 1) == 1 && efx_need(EF_TAPE, 0, 0) == 0);
    }
    level_match();
    printf("%s\n", bad ? "FX TESTS FAILED" : "fx tests passed");
    return bad != 0;
}
