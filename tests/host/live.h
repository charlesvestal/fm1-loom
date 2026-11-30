/* SPDX-License-Identifier: MPL-2.0 */
/* What live_test.c and live_base.c share: slice tracks on a bank of two samples with the same audio, rendered into
 * out[]. -DBASE: for a build before tracks had points of their own (9cd658e) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "synth.h"
#include "sample.h"
#include "bank.h"

#define N 256
#define LEN 14000
#define SL 2048                                  /* the old slices' length, samples: two frames each */
static union { uint8_t b[SYNTH_BYTES]; float f; void *p; } smem;
static synth_t *const S = (synth_t *)(void *)&smem;
static uint8_t par[NTRK + 1][NTP];
static float L[N], R[N], S1[N], S2[N];
static float out[LEN + N];
static int at, fails, checks;
#ifndef BASE
static cuts_t lane[NTRK];
#endif

static void check(const char *what, int ok)
{
    printf("%s %s\n", ok ? "  ok  " : "FAIL  ", what);
    fails += !ok;
    checks++;
}
static float gen(int i)                          /* no two places alike (integers: the same everywhere) */
{
    uint32_t x = (uint32_t)(i / 8) * 2654435761u;
    int a = (int)(x >> 18) - 8192, b = (int)(((uint32_t)(i / 8 + 1) * 2654435761u) >> 18) - 8192;
    return (float)(a + (b - a) * (i % 8) / 8);
}
static void go(int n)                            /* n more frames, in blocks of 37 */
{
    for (; n > 0;) {
        uint32_t m = n < 37 ? (uint32_t)n : 37u;
        memset(L, 0, sizeof L), memset(R, 0, sizeof R), memset(S1, 0, sizeof S1), memset(S2, 0, sizeof S2);
        synth_prepare(S, m);
        synth_render(S, 0, NVOICE, L, R, S1, S2, m);
        for (uint32_t i = 0; i < m; i++)
            out[at++] = L[i];
        n -= (int)m;
    }
}
#ifndef BASE
static void set(int t, const smp_t *s, const uint16_t *f, int n)   /* as cuts.c engine_cuts_set; n 0: none */
{
    memset(&lane[t], 0xFF, sizeof lane[t]);
    lane[t].v[0] = (uint8_t)n;
    lane[t].v[1] = smp_check(s);
    for (int k = 1; k < n; k++) {
        lane[t].v[2 * k] = (uint8_t)f[k];
        lane[t].v[2 * k + 1] = (uint8_t)(f[k] >> 8);
    }
    synth_cuts[t] = n ? lane[t].v : 0;
#ifdef OLDGEN
    smp_changed();
#endif
}
#endif
static void bank_make(int drop)                  /* "none" and "own" (three points of its own), the same audio */
{
    static const uint16_t O[3] = {0, 10000, 49152};
    if (drop)
        smp_user_drop();
    bank_reset();
    bank_ncut = 0;
    bank_add("none", gen, 8 * SL, 60, 0, SMP_RATE);
    bank_ncut = 3;
    memcpy(bank_cut, O, sizeof O);
    bank_add("own", gen, 8 * SL, 60, 0, SMP_RATE);
    bank_ncut = 0;
    bank_seal();
    bank_attach();
    smp_user_scan();
}
static void start(int smp, int mode, int gate)   /* T1 and T2 the same, at custom */
{
    for (int t = 0; t < NTRK + 1; t++)
        sound_default(par[t], EG_KNIT);
    for (int t = 0; t < 3; t++) {
        sound_default(par[t], EG_SLICE);
        par[t][TP_E1] = (uint8_t)(smp_factory() + smp);
        par[t][TP_E2] = SL_CUSTOM;
        par[t][TP_E4] = (uint8_t)gate;
        par[t][TP_A] = 0;
        par[t][TP_S] = par[t][TP_R] = par[t][TP_CUT] = 127;
        par[t][TP_FTYPE] = FT_DYNAMIC;           /* (off) */
        par[t][TP_VMODE] = (uint8_t)mode;
#ifndef BASE
        set(t, smp_get(smp_factory()), 0, 0);
#endif
    }
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    at = 0;
}
static int where(int trk, int32_t *pos)          /* the slice playing, -1 none; *pos its position */
{
    int k = -1;
    *pos = -1;
    return synth_slice_now(S, trk, &k, pos) ? k : -1;
}

