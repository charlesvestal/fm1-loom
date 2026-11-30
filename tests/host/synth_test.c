/* SPDX-License-Identifier: MPL-2.0 */
/* The voices (dsp/synth.c) on their own: the parameter tables and their texts (the engines' plain
 * defaults, "2:1", "809Hz", the organ's eight models, the nine tables, the LFO's knobs per type, the
 * names of the filters, the LFO types and the arp); every engine and preset renders a note that stays
 * finite and at a sensible level and dies in its release; weft's knobs each move its spectrum; the six
 * filter types; the voice modes' retrigger rules; the pool's limit and stealing; locks; the LFO
 * (regular vs free, the wobble's envelope and shapes, the drift's unipolar amount, the pump's hold and
 * release); the character stage (every type bounded and finite, drive and fold keep the level, crush
 * quantises, ring makes sidebands, mix 0 is a bypass, locks and the LFO reach the amount); the sample
 * engine (a sample at its root note plays at its own rate, an octave up twice as fast; one-shot, loop,
 * reverse, pingpong; start and length; an empty slot is silent; bounded everywhere; a user bank built in
 * RAM is read, a bad one refused, a dropped one stops its voices); the slice engine (each note its slice,
 * wrapping; 4 to 32 slices; the gate; pitch; the tempo with the break's bar; no click at a slice's ends, a mono
 * retrigger or a legato move; poly; bounded everywhere); and that
 * splitting a block by voices or by frames changes no sample. Then a benchmark: instructions per sample
 * per voice, 16 voices of each engine and of each character type (macOS: the task's own instruction count,
 * as fm1-sph's sophie_bench.c; elsewhere clock()).
 *   build/host/synth_test            (tests/host/synth_test.sh builds it) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include "synth.h"
#include "drumline.h"
#include "sample.h"
#include "bass303.h"                          /* bass303_cutoff_hz */
#include "efx.h"                              /* the catalog: the slots' effects */
#define slot_room(s, t, q) (!synth_slot_wait(s, (t) * 2 + (q)))   /* track t's slot q has its memory */
/* the character's types (slot 1's dirt and color, the catalog's numbers: CT_EF) */
enum { CT_OFF, CT_DRIVE, CT_FOLD, CT_CRUSH, CT_RING, CT_TILT, CT_TAPE, CT_SAMPLER, NCT };
static const uint8_t CT_EF[NCT] = {EF_OFF, EF_DRIVE, EF_FOLD, EF_CRUSH, EF_RING, EF_TILT, EF_TAPE, EF_SAMPLER};

static int bad;
static void check(const char *what, int ok)
{
    printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

#define N 256
static uint8_t par[NTRK + 1][NTP];          /* (+ the conductor's row: the shared LFO, off) */
static _Alignas(16) uint8_t mem[SYNTH_BYTES];
static synth_t *S = (synth_t *)mem;
static float L[N], R[N], S1[N], S2[N];
static float last_rms;                           /* the last block's RMS (left) */

static int finite_f(float x) { return x == x && x < 1e30f && x > -1e30f; }
static float fm_fabs_t(float x) { return x < 0.0f ? -x : x; }
static float fabs_f(float x) { return x < 0.0f ? -x : x; }
static float fm_fmaxf_t(float a, float b) { return a > b ? a : b; }

/* the stack below here filled with NaN: what a render leaves unwritten on it then shows */
__attribute__((noinline)) static void stack_nan(void)
{
    volatile float junk[8192];
    for (int i = 0; i < 8192; i++)
        junk[i] = 0.0f / 0.0f;
    (void)junk[8191];                            /* (read: gcc's set-but-not-used) */
}
/* render n frames in one range, return the block's peak and whether all was finite */
static float block(uint32_t n, int *finite)
{
    uint32_t i;
    float pk = 0.0f;
    memset(L, 0, sizeof L);
    memset(R, 0, sizeof R);
    memset(S1, 0, sizeof S1);
    memset(S2, 0, sizeof S2);
    synth_prepare(S, n);
    synth_render(S, 0, NVOICE, L, R, S1, S2, n);
    last_rms = 0.0f;
    for (i = 0; i < n; i++) {
        if (!finite_f(L[i]) || !finite_f(R[i]) || !finite_f(S1[i]))
            *finite = 0;
        if (fabs_f(L[i]) > pk)
            pk = fabs_f(L[i]);
        if (fabs_f(R[i]) > pk)
            pk = fabs_f(R[i]);
        last_rms += L[i] * L[i];
    }
    last_rms = (float)sqrt((double)(last_rms / (float)n));
    return pk;
}

static void reset(void)
{
    int t;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_KNIT);
    synth_init(S, par);
    synth_tempo(S, 120.0f);
}

static void load_preset(int t, int k)
{
    preset_sound(par[t], &PRESETS[k]);
}

static float db(float x) { return x > 0.0f ? 20.0f * (float)log10((double)x) : -200.0f; }

/* a one-second note, then its release: peak in range, finite, silent at the end */
static int note_test(const char *name, int t, float *peak_out, int level_check)
{
    int finite = 1, b, ok;
    float pk = 0.0f, tail = 0.0f;
    synth_all_off(S, -1);
    for (b = 0; b < 20; b++)
        block(N, &finite);                       /* let any old release die */
    synth_note_on(S, t, 60, 100, 0, 1);
    for (b = 0; b < 172; b++) {                  /* 1 s */
        float p = block(N, &finite);
        if (p > pk)
            pk = p;
    }
    synth_note_off(S, t, 1);
    for (b = 0; b < 172 * 12; b++) {             /* up to 12 s of release (10 s is the longest) */
        int i;
        block(N, &finite);
        if (!synth_sounding(S, 0, NVOICE)) {     /* the end of the last block: silence by then (a track's character on
                                                  * its bus rings out a little longer: a block on, no step at its start) */
            float lastl = L[N - 1];
            block(N, &finite);
            if (fabs_f(L[0] - lastl) > 0.01f)
                tail = 1.0f;
            else {                               /* (an insert's tail, the echo's or the rumble's: rung out by 10 s) */
                for (int b2 = 0, lp = 1; b2 < 20 || (b2 < 172 * 10 && lp); b2++)
                    lp = block(N, &finite) > 1e-3f;
                tail = 0.0f;
                for (i = N - 16; i < N; i++)
                    if (fabs_f(L[i]) > tail)
                        tail = fabs_f(L[i]);
            }
            break;
        }
    }
    ok = finite && (pk > 0.0316f || !level_check) && pk <= 1.0f && !synth_sounding(S, 0, NVOICE) && tail < 1e-3f;
    if (!ok || getenv("PRESET_PEAKS"))
        printf("    %s: peak %.1f dBFS finite %d sounding %d tail %g\n", name, (double)db(pk), finite,
               synth_sounding(S, 0, NVOICE), (double)tail);
    *peak_out = pk;
    return ok;
}

/* the level swing (max / min block RMS) over nblocks of a held note, after skipping some */
static float swing(int skip, int nblocks, int *finite)
{
    int b;
    float mn = 1e9f, mx = 0.0f;
    for (b = 0; b < skip; b++)
        block(N, finite);
    for (b = 0; b < nblocks; b++) {
        float p;
        block(N, finite);
        p = last_rms;
        if (p < mn)
            mn = p;
        if (p > mx)
            mx = p;
    }
    return mn > 0.0f ? mx / mn : 1e9f;
}

/* the first block's samples of a one-note render into out[N] (a fingerprint of the sound) */
static void fingerprint(int t, float *out)
{
    int finite = 1, b;
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    synth_note_on(S, t, 60, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    memcpy(out, L, sizeof L);
    synth_note_off(S, t, 1);
}
static int differ(const float *a, const float *b)
{
    int i;
    for (i = 0; i < N; i++)
        if (fabs_f(a[i] - b[i]) > 1e-4f)
            return 1;
    return 0;
}

#include "instr_count.h"                       /* instr_now, ns_now */

/* 16 voices of weft, mono (spread 0): variant 1 saw .. pulse, 2 the resonant half; mean instructions per
 * sample per voice after 20 blocks, and the worst block's */
static double bench_weft(int variant, double *worst_out)
{
    int t, b, finite = 1;
    uint64_t total = 0, worst = 0;
    reset();
    for (t = 0; t < NTRK; t++) {
        sound_default(par[t], EG_KNIT);
        par[t][TP_FTYPE] = FT_LP24;
        par[t][TP_E1] = 90;
        par[t][TP_E2] = (uint8_t)(variant == 1 ? 40 : 110);
        par[t][TP_E3] = 60;
        par[t][TP_E4] = 0;
        par[t][TP_LTYPE] = LT_WAVE;
        par[t][TP_LDEST] = LD_FILTER;
        par[t][TP_LX] = 0;
    }
    for (t = 0; t < NVOICE; t++)
        synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
    for (b = 0; b < 400; b++) {
        uint64_t i0 = instr_now(), di;
        block(N, &finite);
        di = instr_now() - i0;
        if (b >= 20) {
            total += di;
            if (di > worst)
                worst = di;
        }
    }
    *worst_out = (double)worst / (double)(N * NVOICE);
    return (double)total / (380.0 * N * NVOICE);
}



/* ---- the sample engine ---- */
static float sbuf[44100 * 3];
/* track 0 plays note for up to secs, held: the mono output into sbuf; returns the frames until its voices stopped
 * (-1: still sounding at the end) */
static int sample_run(int note, float secs, int *n_out)
{
    int finite = 1, n = 0, stop = -1, b, i, nb = (int)(secs * 44100.0f) / 32;
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(32, &finite);
    synth_note_on(S, 0, note, 100, 0, 77);
    for (b = 0; b < nb; b++) {
        block(32, &finite);
        for (i = 0; i < 32; i++)
            sbuf[n++] = (L[i] + R[i]) * 0.5f;
        if (stop < 0 && !synth_sounding(S, 0, NVOICE))
            stop = n;
    }
    synth_note_off(S, 0, 77);
    if (!finite)
        stop = -2;
    *n_out = n;
    return stop;
}
static float rms_d(const float *x, int n)
{
    double s = 0.0;
    int i;
    for (i = 0; i < n; i++)
        s += (double)x[i] * (double)x[i];
    return n ? (float)sqrt(s / n) : 0.0f;
}
static int period_of(const float *x, int n, int lo, int hi)   /* the autocorrelation's best lag in lo..hi */
{
    int lag, best = lo, i;
    double bv = -1e30;
    for (lag = lo; lag <= hi; lag++) {
        double s = 0.0;
        for (i = 0; i + lag < n; i++)
            s += (double)x[i] * (double)x[i + lag];
        if (s > bv) {
            bv = s;
            best = lag;
        }
    }
    return best;
}
#include "bank.h"                                /* a user bank built in RAM, its windows apart */
static float gen_hz;
static int gen_rate = SMP_RATE;
static float gen_sine(int i) { return (float)(20000.0 * sin(6.283185307179586 * (double)gen_hz * i / gen_rate)); }
/* one sample (gen(i): its values, int16 scale), as the bank's only entry, its bars stated, at SMP_RATE */
static void bank_gen(float (*gen)(int), int n, int root, int bars)
{
    bank_reset();
    bank_add("sine", gen, n, root, bars, SMP_RATE);
    bank_seal();
    bank_attach();
}
static void bank_sine(float hz, int n, int root)       /* one sample, a sine, as the bank's only entry */
{
    gen_hz = hz;
    gen_rate = SMP_RATE;
    bank_gen(gen_sine, n, root, 0);
}

static int smp_ix(const char *name)                  /* a factory sample by its name */
{
    int i;
    for (i = 0; i < smp_factory(); i++)
        if (!strcmp(smp_name(i), name))
            return i;
    printf("    no factory sample \"%s\"\n", name);
    return 0;
}
static int smp_frames(int i)                          /* its length played at its root, frames at 44.1 kHz */
{
    return (int)((float)smp_get(i)->n * 44100.0f / (float)smp_get(i)->rate);
}

static void sample_tests(void)
{
    int n, stop, stop2, p1, p2, ok, sm, md, nt;
    float e0, e1;
    char what[120];
    printf("-- the sample engine\n");
    reset();
    sound_default(par[0], EG_SAMPLE);
    par[0][TP_A] = 0;
    par[0][TP_S] = 127;                           /* held: the sample's own length decides */
    par[0][TP_R] = 20;
    par[0][TP_CUT] = 127;
    par[0][TP_RES] = 0;
    {
    int kick = smp_ix("kick"), piano = smp_ix("piano"), brass = smp_ix("brass"), sweep = smp_ix("sweep");
    par[0][TP_E1] = (uint8_t)kick;                /* the kick, one-shot: 0.3 s at its root */
    par[0][TP_E4] = SM_ONESHOT;
    stop = sample_run(60, 1.0f, &n);
    stop2 = sample_run(72, 1.0f, &n);
    sprintf(what, "a sample at its root plays at its rate: the kick ends after %d frames (%d), an octave up %d",
            stop, smp_frames(kick), stop2);
    check(what, abs(stop - smp_frames(kick)) < 200 && abs(stop2 * 2 - stop) < 300);
    par[0][TP_E1] = (uint8_t)piano;               /* the piano (16 kHz): C4 at its root, looped */
    par[0][TP_E4] = SM_LOOP;
    stop = sample_run(60, 1.5f, &n);
    p1 = period_of(sbuf + 13230, 8192, 140, 200);
    sample_run(72, 0.6f, &n);
    p2 = period_of(sbuf + 8820, 8192, 70, 100);
    sprintf(what, "the piano's period at its root %d frames (169: C4), an octave up %d (84); looped held 1.5 s: still on (%d)",
            p1, p2, stop);
    check(what, abs(p1 - 169) <= 2 && abs(p2 * 2 - p1) <= 2 && stop == -1);
    par[0][TP_E1] = (uint8_t)brass;               /* the brass section: its loop holds its level */
    stop = sample_run(62, 1.6f, &n);
    e0 = rms_d(sbuf + 39690, 4410);
    e1 = rms_d(sbuf + n - 4410, 4410);
    sprintf(what, "loop: the brass as loud at 1.5 s as at 0.9 s (RMS %.3f, %.3f), still on (%d)", (double)e0, (double)e1,
            stop);
    check(what, e1 > e0 * 0.7f && e1 < e0 * 1.4f && stop == -1);
    {                                             /* mono, a note over a note: the one playing fades, no click (a
                                                   * click: a step, which the second difference shows) */
        int flute = smp_ix("flute"), finite = 1, b, i, keep_e1 = par[0][TP_E1], keep_vm = par[0][TP_VMODE];
        float before = 0.0f, after = 0.0f, x1 = 0.0f, x2 = 0.0f;
        par[0][TP_E1] = (uint8_t)flute;
        par[0][TP_VMODE] = VM_MONO;
        synth_all_off(S, -1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(32, &finite);
        synth_note_on(S, 0, 72, 100, 0, 81);
        for (b = 0; b < 608; b++) {               /* 0.44 s: into the flute's loop; its last 0.1 s, the most it bends */
            block(32, &finite);
            for (i = 0; i < 32; i++) {
                float x = (L[i] + R[i]) * 0.5f, d2 = fabsf(x - 2.0f * x1 + x2);
                if (b >= 470)
                    before = d2 > before ? d2 : before;
                x2 = x1;
                x1 = x;
            }
        }
        synth_note_on(S, 0, 74, 100, 0, 82);      /* (key 72 still held) */
        for (b = 0; b < 8; b++) {
            block(32, &finite);
            for (i = 0; i < 32; i++) {
                float x = (L[i] + R[i]) * 0.5f, d2 = fabsf(x - 2.0f * x1 + x2);
                after = d2 > after ? d2 : after;
                x2 = x1;
                x1 = x;
            }
        }
        synth_note_off(S, 0, 81);
        synth_note_off(S, 0, 82);
        par[0][TP_E1] = (uint8_t)keep_e1;
        par[0][TP_VMODE] = (uint8_t)keep_vm;
        sprintf(what, "mono: the flute retriggered over itself bends at most %.4f a sample (playing: %.4f): no click",
                (double)after, (double)before);
        check(what, finite && after < before * 1.5f);
    }
    par[0][TP_E4] = SM_ONESHOT;
    stop = sample_run(62, 1.6f, &n);
    sprintf(what, "one-shot: the same brass ends with its sample (%d frames, %d)", stop, smp_frames(brass));
    check(what, abs(stop - smp_frames(brass)) < 200);
    par[0][TP_E1] = (uint8_t)piano;               /* the piano reversed: it swells */
    par[0][TP_E4] = SM_REVERSE;
    stop = sample_run(60, 1.8f, &n);
    e0 = rms_d(sbuf + 2205, 8820);
    e1 = rms_d(sbuf + smp_frames(piano) - 8820, 8820 - 441);
    sprintf(what, "reverse: the piano swells into its attack (RMS %.4f -> %.4f), ends with it (%d)", (double)e0, (double)e1, stop);
    check(what, e1 > e0 * 1.8f && abs(stop - smp_frames(piano)) < 300);
    par[0][TP_E1] = (uint8_t)sweep;               /* the sweep, pingpong: on past its 0.6 s, forth and back */
    par[0][TP_E4] = SM_PINGPONG;
    stop = sample_run(60, 2.0f, &n);
    e1 = rms_d(sbuf + 66150, 4410);
    sprintf(what, "pingpong: the sweep still sounds at 1.5 s, held (RMS %.4f)", (double)e1);
    check(what, stop == -1 && e1 > 0.01f);
    par[0][TP_E1] = (uint8_t)piano;               /* start and length: the piano from 50 %, a quarter of the rest */
    par[0][TP_E2] = 64;
    par[0][TP_E3] = 32;
    par[0][TP_E4] = SM_ONESHOT;
    stop = sample_run(60, 1.0f, &n);
    {
        int want = (int)((float)(smp_get(piano)->n - smp_get(piano)->n * 64u / 127u) * 32.0f / 127.0f * 44100.0f /
                         (float)smp_get(piano)->rate);
        sprintf(what, "start 64, length 32: a region of %d frames plays (%d)", stop, want);
        check(what, abs(stop - want) < 300);
    }
    }
    par[0][TP_E2] = 0;
    par[0][TP_E3] = 127;
    par[0][TP_E1] = (uint8_t)(smp_factory() + smp_user_count());   /* the first empty user slot (after the breaks) */
    stop = sample_run(60, 0.2f, &n);
    check("an empty user slot: silent, the voice ends at once", stop >= 0 && stop < 200 && rms_d(sbuf, n) == 0.0f);
    {   /* every factory sample in every mode, notes from 0 to 127, the region's corners: finite, bounded */
        static const uint8_t ST[3][2] = {{0, 127}, {127, 127}, {64, 0}};
        float pk = 0.0f;
        int c, i;
        ok = 1;
        for (sm = 0; sm < smp_factory(); sm++)
            for (md = 0; md < NSM; md++)
                for (c = 0; c < 3; c++)
                    for (nt = 0; nt <= 127; nt += 127) {
                        par[0][TP_E1] = (uint8_t)sm;
                        par[0][TP_E4] = (uint8_t)md;
                        par[0][TP_E2] = ST[c][0];
                        par[0][TP_E3] = ST[c][1];
                        stop = sample_run(nt, 0.3f, &n);
                        for (i = 0; i < n; i++)
                            pk = fm_fabs_t(sbuf[i]) > pk ? fm_fabs_t(sbuf[i]) : pk;
                        if (stop == -2 || pk > 1.0f) {
                            printf("    %s mode %d corner %d note %d: peak %.2f\n", smp_name(sm), md, c, nt, (double)pk);
                            ok = 0;
                        }
                    }
        sprintf(what, "every sample x mode x region corner x note 0 / 127: finite, peak %.2f", (double)pk);
        check(what, ok);
    }
    {   /* a user bank in RAM: a 441 Hz sine, its root A4 */
        bank_sine(441.0f, 8000, 69);
        check("a user bank: read, one sample, named", smp_user_scan() == 1 && !strcmp(smp_name(smp_factory()), "sine") &&
                                                       smp_get(smp_factory()) != 0);
        par[0][TP_E1] = (uint8_t)smp_factory();
        par[0][TP_E2] = 0;
        par[0][TP_E3] = 127;
        par[0][TP_E4] = SM_LOOP;
        stop = sample_run(69, 0.5f, &n);
        p1 = period_of(sbuf + 4410, 4096, 80, 120);
        sprintf(what, "the user sine at its root: a period of %d frames (100), looped on (%d)", p1, stop);
        check(what, abs(p1 - 100) <= 1 && stop == -1);
        {   /* a voice playing it when the bank is dropped (an upload begins) stops */
            int finite = 1, b;
            synth_note_on(S, 0, 69, 100, 0, 78);
            for (b = 0; b < 20; b++)
                block(64, &finite);
            smp_user_drop();
            for (b = 0; b < 4; b++)
                block(64, &finite);
            check("a dropped bank: its voices stop at once", !synth_sounding(S, 0, NVOICE) && finite);
            synth_note_off(S, 0, 78);
        }
        bank[SMP_BANK_HDR + 100] ^= 0x55;          /* a flipped byte: the CRC refuses it */
        bank_attach();
        check("a bank whose data does not match its CRC is refused", smp_user_scan() == 0 && !smp_get(smp_factory()));
        bank[SMP_BANK_HDR + 100] ^= 0x55;
        bank[SMP_ENT0 + 20] = 0xFF;                /* a sample longer than the data */
        bank[SMP_ENT0 + 21] = 0xFF;
        bank[SMP_ENT0 + 22] = 0x01;
        bank_attach();
        check("an entry pointing past the data is refused", smp_user_scan() == 0);
        bank_detach();
    }
    {   /* each sample its own rate: a 441 Hz sine at its root A4 is a period of 100 frames, its length its own */
        static const int RT[4] = {11025, 16000, 22050, 32000};
        int k;
        ok = 1;
        for (k = 0; k < 4; k++) {
            int ns = RT[k] * 2 / 5, want = (int)((float)ns * 44100.0f / (float)RT[k]);
            gen_hz = 441.0f;
            gen_rate = RT[k];
            bank_reset();
            bank_add("sine", gen_sine, ns, 69, 0, RT[k]);
            bank_seal();
            bank_attach();
            if (smp_user_scan() != 1 || smp_get(smp_factory())->rate != RT[k]) {
                printf("    %d Hz: not read\n", RT[k]);
                ok = 0;
                continue;
            }
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E4] = SM_LOOP;
            sample_run(69, 0.3f, &n);
            p1 = period_of(sbuf + 2205, 4096, 80, 120);
            sample_run(81, 0.2f, &n);
            p2 = period_of(sbuf + 2205, 4096, 40, 60);
            par[0][TP_E4] = SM_ONESHOT;
            stop = sample_run(69, 0.6f, &n);
            if (abs(p1 - 100) > 1 || abs(p2 - 50) > 1 || abs(stop - want) > 200) {
                printf("    %d Hz: period %d (100), an octave up %d (50), ends %d (%d)\n", RT[k], p1, p2, stop, want);
                ok = 0;
            }
        }
        check("11025 / 16000 / 22050 / 32000 Hz: the root's pitch and the sample's length at each", ok);
        gen_rate = SMP_RATE;
        bank_detach();
    }
    {   /* the windows: a sample running from the first into the second, one at the end of the last; every sample decoded as
         * encoded, forwards and through the voice's reads backwards */
        static float fwd[40000];
        int i, ok2 = 1;
        uint32_t at = smp_reg_v(1) - 4096u;          /* its checkpoints 4 KB before the seam: its ADPCM across it */
        const smp_t *sm;
        smp_cache_t c;
        gen_hz = 300.0f;
        gen_rate = 16000;
        bank_reset();
        bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
        for (i = 0; i < 30000; i++)
            fwd[i] = (float)bank_pcm[i] * (1.0f / 32768.0f);
        gen_hz = 500.0f;
        bank_add_at("last", gen_sine, 8000, 60, 0, 11025, SMP_BANK_SIZE - 8192u);   /* (the bank's last 8 KB) */
        bank_seal();
        bank_attach();
        check("a bank over the two windows: read, two samples", smp_user_scan() == 2);
        sm = smp_get(smp_factory());
        sprintf(what, "the seam's sample runs on into the next window (split at %u of %u)", sm ? sm->split : 0u,
                sm ? sm->n : 0u);
        check(what, sm && sm->adp2 && sm->split > 0u && sm->split < sm->n && !(sm->split & 1u));
        smp_cache_reset(&c);
        for (i = 0; sm && i < 30000; i++)
            if (smp_one(&c, sm, i) != fwd[i]) {
                printf("    sample %d: %f, encoded %f\n", i, (double)smp_one(&c, sm, i), (double)fwd[i]);
                ok2 = 0;
                break;
            }
        smp_cache_reset(&c);
        for (i = 29999; sm && ok2 && i >= 0; i--)    /* backwards: each window again from its checkpoint */
            if (smp_one(&c, sm, i) != fwd[i]) {
                printf("    backwards, sample %d differs\n", i);
                ok2 = 0;
            }
        check("across the seam: every sample as encoded, forwards and backwards", ok2);
        {   /* a version 2 bank (a checkpoint every 64, before 0.8): read as it is, backwards too */
            int ok3 = 1;
            const smp_t *s2;
            smp_cache_t c2;
            bank_blk = SMP_BLK_V2;
            gen_hz = 300.0f;
            bank_reset();
            bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
            bank_seal();
            bank_attach();
            s2 = smp_user_scan() == 1 ? smp_get(smp_factory()) : 0;
            smp_cache_reset(&c2);
            for (i = 29999; i >= 0 && s2; i--)
                if (smp_one(&c2, s2, i) != fwd[i]) {
                    printf("    version 2, backwards, sample %d differs\n", i);
                    ok3 = 0;
                    break;
                }
            check("a version 2 bank (a checkpoint every 64): every sample as encoded, backwards", s2 && ok3);
            bank_blk = SMP_BLK;
            gen_hz = 500.0f;
            bank_reset();
            gen_hz = 300.0f;
            bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
            gen_hz = 500.0f;
            bank_add_at("last", gen_sine, 8000, 60, 0, 11025, SMP_BANK_SIZE - 8192u);   /* (the bank's last 8 KB) */
            bank_seal();
            bank_attach();
            smp_user_scan();
        }
        par[0][TP_E1] = (uint8_t)smp_factory();
        par[0][TP_E4] = SM_ONESHOT;
        stop = sample_run(60, 2.5f, &n);
        sprintf(what, "and the engine plays it whole at 16 kHz: %d frames (%d)", stop, 30000 * 44100 / 16000);
        check(what, abs(stop - 30000 * 44100 / 16000) < 200);
        sm = smp_get(smp_factory() + 1);
        check("a sample at the end of the last window (PLAT_XDATA1) at 11025 Hz", sm && sm->rate == 11025 && sm->n == 8000 &&
                                                                   !sm->adp2);
        /* bounds: checkpoints across a seam, a sample past the last window, too long, the wrong size or version */
        bank_reset();
        bank_add_at("x", gen_sine, 8000, 60, 0, 16000, smp_reg_v(1) - 64u);   /* 500 B of checkpoints, 64 left */
        bank_seal();
        bank_attach();
        check("a sample whose checkpoints cross a window's end is refused", smp_user_scan() == 0);
        bank_reset();
        /* (its 6 KB of checkpoints before the seam, its ADPCM on past the second window's end: the bank's) */
        bank_add_at("x", gen_sine, 2 * (int)SMP_REG1_SIZE + 4096, 60, 0, 16000,
                    smp_reg_v(1) - 1000u - (uint32_t)((2 * SMP_REG1_SIZE + 4096 + SMP_BLK - 1) / SMP_BLK) * 4u);
        bank_seal();
        bank_attach();
        check("a sample running on past the last window is refused", smp_user_scan() == 0);
        bank_reset();
        bank_add("x", gen_sine, 8000, 60, 0, 16000);
        bank_seal();
        put32(bank + 8, SMP_BANK_SIZE - SMP_BANK_HDR + 4u);
        bank_attach();
        check("a bank longer than its windows is refused", smp_user_scan() == 0);
        bank_seal();
        put32(bank + 16, 0xD000u);
        bank_attach();
        check("a bank made for other windows is refused", smp_user_scan() == 0);
        bank_seal();
        put32(bank + 16, SMP_BANK_SIZE_OLD);
        bank_attach();
        check("a bank made for 0.18's three windows (216 KB) whose data fits the two is read", smp_user_scan() == 1);
        bank_seal();
        bank[4] = 1;
        bank_attach();
        check("a version 1 bank is refused", smp_user_scan() == 0);
        bank_seal();
        bank[SMP_ENT0 + 36] = 0;
        bank[SMP_ENT0 + 37] = 0;
        bank_attach();
        check("a sample with no rate is refused", smp_user_scan() == 0);
        bank[SMP_ENT0 + 36] = 0x60;                 /* 60000 Hz */
        bank[SMP_ENT0 + 37] = 0xEA;
        bank_attach();
        check("a sample at 60 kHz is refused", smp_user_scan() == 0);
        bank[SMP_ENT0 + 36] = (uint8_t)16000;
        bank[SMP_ENT0 + 37] = (uint8_t)(16000 >> 8);
        bank[6] = SMP_NUSER + 1;
        bank_attach();
        check("33 samples are refused", smp_user_scan() == 0);
        bank[6] = 1;
        bank_attach();
        check("and the same bank, put right, is read", smp_user_scan() == 1);
        gen_rate = SMP_RATE;
        bank_detach();
    }
    reset();
}

/* ---- the slice engine ---- */
#define SL_SEC 2048                              /* the test loop: 8 sections of 2048 samples, section k a sine of */
static int sl_per(int k) { return 20 + 6 * k; } /* period 20 + 6k samples (at the native rate: twice that in frames) */
static float gen_sections(int i)
{
    int k = i / SL_SEC, p = sl_per(k);
    return (float)(20000.0 * sin(6.283185307179586 * (double)(i % p) / p));
}
static int sl_slice_seen;                        /* synth_slice_now's slice a few blocks in (-1 none) */
static int32_t sl_pos_seen;
/* as sample_run, a note held up to secs on track 0 (others may already play); also what synth_slice_now says
 * 10 blocks in */
static int slice_run(int note, float secs, int *n_out, int fresh)
{
    int finite = 1, n = 0, stop = -1, b, i, nb = (int)(secs * 44100.0f) / 32;
    if (fresh) {
        synth_all_off(S, -1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(32, &finite);
    }
    synth_note_on(S, 0, note, 100, 0, 77);
    sl_slice_seen = -1;
    for (b = 0; b < nb; b++) {
        block(32, &finite);
        for (i = 0; i < 32; i++)
            sbuf[n++] = (L[i] + R[i]) * 0.5f;
        if (b == 10 && !synth_slice_now(S, 0, &sl_slice_seen, &sl_pos_seen))
            sl_slice_seen = -1;
        if (stop < 0 && !synth_sounding(S, 0, NVOICE))
            stop = n;
    }
    synth_note_off(S, 0, 77);
    if (!finite)
        stop = -2;
    *n_out = n;
    return stop;
}
static float max_step(const float *x, int n)    /* the largest jump from a sample to the next */
{
    float m = 0.0f;
    int i;
    for (i = 1; i < n; i++)
        m = fabs_f(x[i] - x[i - 1]) > m ? fabs_f(x[i] - x[i - 1]) : m;
    return m;
}
static float peak_of(const float *x, int n)
{
    float m = 0.0f;
    int i;
    for (i = 0; i < n; i++)
        m = fabs_f(x[i]) > m ? fabs_f(x[i]) : m;
    return m;
}
static void cuts_set(const uint16_t *f, int n)
{
    bank_ncut = n;
    for (int i = 0; i < n && i < 40; i++)
        bank_cut[i] = f[i];
}
static void custom_slice_tests(void)
{
    static const uint16_t F[5] = {0, 8192, 24576, 32768, 49152};   /* sections 0, 1, 3, 4, 6 of eight */
    static const int SEC[6] = {0, 1, 3, 4, 6, 8};
    static float ref[22050];
    const int root = 60;
    int n, m, k, ok, stop;
    const smp_t *sm;
    char num[16], unit[8];
    printf("-- custom slices\n");
    reset();
    sound_default(par[0], EG_SLICE);
    par[0][TP_A] = 0;
    par[0][TP_S] = par[0][TP_R] = par[0][TP_CUT] = 127;
    par[0][TP_RES] = par[0][TP_KTRK] = 0;
    par[0][TP_FTYPE] = FT_LP12;
    par[0][TP_E1] = (uint8_t)smp_factory();
    par[0][TP_E2] = SL_CUSTOM;
    tp_text(TP_E2, SL_CUSTOM, EG_SLICE, num, unit);
    check("slices 4 shows custom", !strcmp(num, "custom"));
    check("a leftover value is still 32", sl_count(127) == 32 && sl_count(5) == 32);
    cuts_set(F, 5);
    bank_gen(gen_sections, 8 * SL_SEC, root, 0);
    ok = smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && sm->ncut == 5;
    for (k = -2; ok && k < 8; k++) {
        int w = ((k % 5) + 5) % 5, len = 2 * (SEC[w + 1] - SEC[w]) * SL_SEC, p;
        stop = slice_run(root + k, 0.5f, &n, 1);
        p = period_of(sbuf + 200, 600, 30, 140);
        if (abs(stop - len) > 64 || sl_slice_seen != w || abs(p - 2 * sl_per(SEC[w])) > 1) {
            printf("    note root%+d: slice %d (%d), ends %d (%d), period %d\n", k, sl_slice_seen, w, stop, len, p);
            ok = 0;
        }
    }
    check("five uneven slices: each starts and ends at its points, wrapping both ways", ok);
    par[0][TP_E4] = 64;
    stop = slice_run(root + 1, 0.5f, &n, 1);     /* sections 1 and 2 */
    check("gate 64 on an uneven slice: about half of it", abs(stop - 2 * (int)(64.0f / 127.0f * 2 * SL_SEC)) < 64);
    par[0][TP_E4] = 127;
    par[0][TP_VMODE] = VM_LEGATO;                /* past section 3's length, into slice 2 (one section) */
    {
        int finite = 1, b, i, sound = 0, first = 0, per;
        float pk = 0.0f;
        synth_all_off(S, -1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(32, &finite);
        synth_note_on(S, 0, root + 1, 100, 0, 1);
        for (b = 0; b < 170; b++) {              /* 5440 frames: 2720 samples into a slice of 4096 */
            block(32, &finite);
            for (i = 0; i < 32 && b < 32; i++)   /* (the first 1024 frames, to measure the note) */
                sbuf[b * 32 + i] = (L[i] + R[i]) * 0.5f;
        }
        for (i = 0; i < 32; i++)
            first |= L[i] != 0.0f;
        pk = peak_of(sbuf, 1024);
        per = period_of(sbuf + 200, 600, 30, 140);   /* slice 2 (the loop's sections 1 and 2): its sine's period */
        first &= synth_sounding(S, 0, NVOICE) == 1 && pk > 0.05f && abs(per - 2 * sl_per(SEC[1])) <= 1;
        if (!first)
            printf("    legato's first note: peak %.3f, period %d (%d)\n", (double)pk, per, 2 * sl_per(SEC[1]));
        synth_note_on(S, 0, root + 2, 100, 0, 2);
        for (b = 0; b < 20; b++)
            block(32, &finite);
        for (i = 0; i < 32; i++)
            sound |= L[i] != 0.0f;
        check("legato into a slice shorter than the offset: the first note sounds (slice 2's sine, its peak and period), then it ends", first && !sound &&
              !synth_sounding(S, 0, NVOICE) && finite);
        synth_note_off(S, 0, 1);
        synth_note_off(S, 0, 2);
    }
    par[0][TP_VMODE] = VM_POLY;
    ok = 1;
    for (k = 0; k < 5; k++) {                    /* k 0..3: even points as the even choice; 4: none as 8 */
        const int cnt = k < 4 ? 4 << k : 8;
        uint16_t f[32];
        for (int i = 0; i < cnt; i++)
            f[i] = (uint16_t)(i * 65536 / cnt);
        cuts_set(f, k < 4 ? cnt : 0);
        bank_gen(gen_sections, 8 * SL_SEC - 37, root, 0);
        ok &= smp_user_scan() == 1;
        for (int note = 0; note < cnt; note += 3) {
            reset();
            sound_default(par[0], EG_SLICE);
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E2] = (uint8_t)(k < 4 ? k : 1);
            slice_run(root + note, 0.4f, &n, 1);
            memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
            reset();
            sound_default(par[0], EG_SLICE);
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E2] = SL_CUSTOM;
            slice_run(root + note, 0.4f, &m, 1);
            ok &= n == m && peak_of(ref, n) > 0.01f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
        }
    }
    check("even points as 4, 8, 16, 32 and none as 8: the same samples", ok);
    {   /* an LFO on slices, a square (all its depth from the first chunk), up and down: custom stays as with none; an
         * even choice plays a sample with points as one without, and the LFO does move it. Note root+6: another slice
         * at every count */
        static const uint8_t AMT[3] = {64, 127, 0};
        static float none[22050];
        int same = 1, even = 1, moves = 0;
        for (int v = 0; v <= SL_CUSTOM; v++)
            for (int a = 0; a < 3; a++)
                for (int lap = 0; lap < 2; lap++) {   /* 0 with points, 1 without */
                    cuts_set(F, lap ? 0 : 5);
                    bank_gen(gen_sections, 8 * SL_SEC, root, 0);
                    even &= smp_user_scan() == 1;
                    reset();
                    sound_default(par[0], EG_SLICE);
                    par[0][TP_E1] = (uint8_t)smp_factory();
                    par[0][TP_E2] = (uint8_t)v;
                    par[0][TP_LTYPE] = LT_WAVE;
                    par[0][TP_LSPEED] = 30;
                    par[0][TP_LDEST] = LD_SYNTH;
                    par[0][TP_LX] = 1;
                    par[0][TP_LX2] = 0;
                    par[0][TP_LAMT] = AMT[a];
                    slice_run(root + 6, 0.3f, &n, 1);
                    even &= peak_of(sbuf, n) > 0.01f;
                    if (!lap) {
                        memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
                        if (!a)
                            memcpy(none, sbuf, (size_t)n * sizeof none[0]);
                        else if (v == SL_CUSTOM)
                            same &= !memcmp(none, sbuf, (size_t)n * sizeof none[0]);
                        else
                            moves += memcmp(none, sbuf, (size_t)n * sizeof none[0]) != 0;
                    } else if (v < SL_CUSTOM)
                        even &= !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
                    else                         /* (its points do sound: not the 8 it has without) */
                        same &= memcmp(ref, sbuf, (size_t)n * sizeof ref[0]) != 0;
                }
        check("an LFO on slices, up or down, does not change custom's", same);
        check("on 4, 8, 16 and 32 it never reaches custom: points change nothing", even);
        check("(and it does move them: 6 of 8, 4 down and 32 up being at their ends)", moves == 6);
    }
    {   /* a long sample: 32-bit sums, the points at or before their places by at most n / 65536 + 1 */
        static const uint16_t G[3] = {0, 32769, 65000};
        const uint32_t len = 200001u;
        cuts_set(G, 3);
        bank_gen(gen_sections, (int)len, root, 0);
        ok = smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && sm->ncut == 3;
        for (k = 0; ok && k < 3; k++)
            ok = smp_cut_at(smp_pts(sm, 0, CUTS_SMP), sm->n, 3, k) == (uint32_t)((uint64_t)G[k] * len >> 16);
        check("200,001 samples: each point is floor(f * n / 65536), the last end n", ok && smp_cut_at(smp_pts(sm, 0, CUTS_SMP), sm->n, 3, 3) == len);
        for (k = 3, stop = 1; k <= 33; k++)      /* (past its own count, whatever count the caller has: its end) */
            stop &= smp_cut_at(smp_pts(sm, 0, CUTS_SMP), sm->n, 32, k) == len;
        check("a slice past the sample's own count starts at its end", stop);
        reset();
        sound_default(par[0], EG_SLICE);
        par[0][TP_E1] = (uint8_t)smp_factory();
        par[0][TP_E2] = SL_CUSTOM;
        par[0][TP_E3] = 88;                      /* (+24: two samples a frame, 100,000 in 1.1 s) */
        for (k = -1; ok && k < 4; k++) {
            int w = (k + 3) % 3, a = (int)smp_cut_at(smp_pts(sm, 0, CUTS_SMP), sm->n, 3, w), l = (int)smp_cut_at(smp_pts(sm, 0, CUTS_SMP), sm->n, 3, w + 1) - a;
            stop = slice_run(root + k, 1.3f, &n, 1);
            if (abs(stop - l / 2) > 64 || sl_slice_seen != w || abs(sl_pos_seen - a - 2 * 11 * 32) > 64) {
                printf("    note root%+d: slice %d (%d), at %d (from %d), ends %d (%d)\n", k, sl_slice_seen, w,
                       (int)sl_pos_seen, a, stop, l / 2);
                ok = 0;
            }
        }
        check("and its slices start and end there, wrapping both ways", ok);
    }
    {   /* bad points: none of them, and the bank still loads */
        static const struct { const char *what; int n; uint16_t f[4]; uint32_t at; } BAD[] = {
            {"one slice", 1, {0}, 0}, {"33 slices", 33, {0}, 0}, {"the first not 0", 2, {4, 32768}, 0},
            {"out of order", 3, {0, 40000, 30000}, 0}, {"two too close", 3, {0, 32768, 32800}, 0},
            {"the last too short", 2, {0, 65500}, 0}, {"before the data", 2, {0, 32768}, SMP_BANK_HDR},
            {"in another window", 2, {0, 32768}, SMP_REG0_SIZE}};
        for (k = 0; k < (int)(sizeof BAD / sizeof BAD[0]); k++) {
            char what[96];
            memset(bank_cut, 0, sizeof bank_cut);
            cuts_set(BAD[k].f, BAD[k].n < 4 ? BAD[k].n : 4);
            if (BAD[k].n == 33)
                for (int i = 0; i < 33; i++)
                    bank_cut[i] = (uint16_t)(i * 1900);
            bank_ncut = BAD[k].n;
            bank_reset();
            bank_add_at("x", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE, BAD[k].at);
            bank_seal();
            bank_attach();
            sprintf(what, "bad points (%s): ignored, the bank loads", BAD[k].what);
            check(what, smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && !sm->ncut && sm->n == 8 * SL_SEC);
        }
    }
    cuts_set(F, 5);
    bank_blk = SMP_BLK_V2;
    bank_gen(gen_sections, 8 * SL_SEC, root, 0);
    check("a version 2 bank's byte 35 is ignored", smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && !sm->ncut);
    bank_blk = SMP_BLK;
    for (k = 0; k < 2; k++) {                    /* a step's lock: custom (the knob 8), a leftover (the knob custom) */
        cuts_set(F, 5);
        bank_gen(gen_sections, 8 * SL_SEC, root, 0);
        ok = smp_user_scan() == 1;
        for (int lap = 0; lap < 2; lap++) {
            reset();
            sound_default(par[0], EG_SLICE);
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E2] = (uint8_t)(lap ? (k ? 3 : SL_CUSTOM) : k ? SL_CUSTOM : 1);
            par[0][TP_LTYPE] = LT_WAVE;
            par[0][TP_LSPEED] = 60;
            par[0][TP_LDEST] = LD_SYNTH;
            par[0][TP_LX] = 1;
            par[0][TP_LAMT] = (uint8_t)(k ? 64 : 127);
            if (!lap)
                synth_lock(S, 0, TP_E2, k ? 90 : SL_CUSTOM);
            slice_run(root + 1, 0.4f, &n, 1);
            if (!lap)
                memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
            else
                ok &= peak_of(ref, n) > 0.01f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
        }
        check(k ? "a leftover lock of 90 plays as 32" : "a lock of custom with an LFO on slices plays as the knob's custom", ok);
    }
    ok = 1;
    for (k = 0; k < 4; k++) {                    /* a bank sent while a custom slice plays: 32 points, then 2 or none;
                                                  * 2 points, then 32 (the voice's count is then another sample's) */
        static const int FROM[4] = {32, 32, 2, 2}, TO[4] = {2, 0, 32, 0};
        uint16_t f[32];
        int finite = 1, b;
        for (int lap = 0; lap < 2; lap++) {
            const int cnt = lap ? TO[k] : FROM[k];
            for (int i = 0; i < cnt; i++)
                f[i] = (uint16_t)(i * 65536 / cnt);
            cuts_set(f, cnt);
            if (lap)
                smp_user_drop();
            bank_gen(gen_sections, (lap ? 2 : 8) * SL_SEC, root, 0);
            ok &= smp_user_scan() == 1;
            if (!lap) {
                reset();
                sound_default(par[0], EG_SLICE);
                par[0][TP_E1] = (uint8_t)smp_factory();
                par[0][TP_E2] = SL_CUSTOM;
                par[0][TP_VMODE] = VM_LEGATO;
                synth_note_on(S, 0, root + 31, 100, 0, 1);
                for (b = 0; b < 4; b++)
                    block(32, &finite);
            }
        }
        for (b = 0; b < 8; b++)
            block(32, &finite);
        synth_note_on(S, 0, root + 30, 100, 0, 2);
        for (b = 0; b < 1400; b++)
            block(32, &finite);
        ok &= finite && !synth_sounding(S, 0, NVOICE);
    }
    check("the bank changed under a custom slice: finite, and the voice ends", ok);
    bank_ncut = 0;
    breaks_attach();
    reset();
}
/* ---- a track's own slice points (synth_cuts: a lane's values in the project) */
static cuts_t tp_lane[2];
static void trk_cuts(int t, const smp_t *s, const uint16_t *f, int n)   /* as cuts.c engine_cuts_set; n 0: none */
{
    memset(&tp_lane[t], 0xFF, sizeof tp_lane[t]);
    tp_lane[t].v[0] = (uint8_t)n;
    tp_lane[t].v[1] = s ? smp_check(s) : 0;
    for (int k = 1; k < n; k++) {
        tp_lane[t].v[2 * k] = (uint8_t)f[k];
        tp_lane[t].v[2 * k + 1] = (uint8_t)(f[k] >> 8);
    }
    synth_cuts[t] = n ? tp_lane[t].v : 0;
    smp_changed();
}
static void slice_trk(int smp, int v)
{
    reset();
    sound_default(par[0], EG_SLICE);
    par[0][TP_E1] = (uint8_t)smp;
    par[0][TP_E2] = (uint8_t)v;
    par[0][TP_A] = 0;
    par[0][TP_S] = par[0][TP_R] = 127;
}
static float gen_soft(int i) { return (float)(20000.0 * sin(6.283185307179586 * (i % 256) / 256.0)); }
/* what sbuf holds (note's 0.5 s on "x" with G as the track's points): "y", which has them as its own, plays the same? */
static int as_own(int note)
{
    static float ref[22050];
    int a, b;
    memcpy(ref, sbuf, sizeof ref);               /* (what the caller rendered) */
    slice_trk(smp_factory() + 1, SL_CUSTOM);
    a = slice_run(note, 0.5f, &b, 1);
    return a > 0 && peak_of(ref, b) > 0.01f && !memcmp(ref, sbuf, (size_t)b * sizeof ref[0]);
}
/* n more frames of track 0's and 1's sound on to sbuf from *at, in blocks of 1 to 37 */
static int go_on(int *at, int n)
{
    int fin = 1, m, i;
    for (n += *at; *at < n; *at += m) {
        m = n - *at < 37 ? n - *at : 37;
        block((uint32_t)m, &fin);
        for (i = 0; i < m; i++)
            sbuf[*at + i] = L[i];
    }
    return fin;
}
/* a voice stolen (one voice in all) while it plays points of its track's: its fade, then the new note. w: what the
 * thief plays: 0 the sample with no points of its own, 1 with others, 2 with others and the old track's gone or edited
 * before the next render, 3 knit, 4 the same track, 5 8 even slices, 6 another sample */
#define NWHO 7
static float steal_run(int w, int at, int lead, int *slice, int *fin)
{
    static const uint16_t A[3] = {0, 39322, 52429}, B[5] = {0, 8000, 20000, 30000, 60000};   /* (A: 0, .6, .8) */
    const int fa = smp_factory(), thief = w == 4 ? 0 : 1;
    const smp_t *a = smp_get(fa);
    int n = 0, pos = 0;
    int32_t p;
    trk_cuts(0, a, A, 3);
    trk_cuts(1, 0, 0, 0);
    slice_trk(fa, SL_CUSTOM);
    memcpy(par[1], par[0], sizeof par[0]);
    if (w == 1 || w == 2)
        trk_cuts(1, a, B, 5);
    if (w == 3) {
        par[1][TP_ENGINE] = EG_KNIT;
        par[1][TP_E2] = SL_CUSTOM;
        par[1][TP_E1] = 3;
        par[1][TP_A] = 40;
    }
    if (w == 5)
        par[1][TP_E2] = 1;
    if (w == 6)
        par[1][TP_E1] = (uint8_t)(fa + 1);
    synth_limit(S, 1);
    if (lead) {                                  /* (where in a chunk it begins) */
        *fin &= go_on(&n, lead);
    }
    synth_note_on(S, 0, 60 + 1, 127, 0, 1);
    *fin &= go_on(&n, at);
    synth_slice_now(S, 0, slice, &p);
    synth_note_on(S, thief, 60 + 1, 127, 0, 2);
    if (w == 2 && (at & 1))
        trk_cuts(0, 0, 0, 0);
    else if (w == 2)
        trk_cuts(0, a, B, 5);
    pos = n;
    *fin &= go_on(&n, w == 3 ? 200 : 700);       /* (knit: the old note's fade alone) */
    if (!synth_slice_now(S, thief, slice, &p))
        *slice = -1;
    (void)pos;
    return max_step(sbuf, n);
}
static void steal_points_tests(void)
{
    static const uint16_t A[3] = {0, 39322, 52429}, B[5] = {0, 8000, 20000, 30000, 60000};
    static const char *const WHO[NWHO] = {"the sample, no points", "its own points", "its own, the old ones edited or gone",
                                          "knit", "the same track", "8 even slices", "another sample"};
    static const int WANT[NWHO] = {1, 1, 1, -1, 1, 1, 1};
    const int fa = smp_factory();
    char what[160];
    int fin = 1, sl = 0;
    cuts_set(A, 0);
    bank_reset();
    bank_add("soft", gen_soft, 8 * SL_SEC, 60, 0, SMP_RATE);
    bank_add("softer", gen_soft, 8 * SL_SEC, 60, 0, SMP_RATE);
    bank_seal();
    bank_attach();
    smp_user_scan();
    for (int w = 0; w < NWHO; w++) {             /* slice 2 of 3 from 9830: at 11468 (.7) after 3276 frames, and around */
        float worst = 0.0f;
        int ok = 1;
        for (int lead = 0; lead < 64; lead += 9)
            for (int at = 300; at < 6000; at += 331) {
                float j = steal_run(w, at, lead, &sl, &fin);
                worst = j > worst ? j : worst;
                ok &= w == 3 || sl == WANT[w];
            }
        sprintf(what, "a voice with its track's points stolen for %s: no jump (%.4f), the new note's own slice", WHO[w], (double)worst);
        check(what, fin && ok && worst < 0.012f);
    }
    {   /* one without points of its own stolen: its fade is what it was, whether or not the thief has points and
         * whatever points are edited meanwhile (nothing in it may pick them) */
        static float ref[5000];
        int same = 1, n, end = 0, least = 1000;
        const smp_t *a = smp_get(fa);
        for (int old = 0; old < 4; old++)        /* custom with none, 8 even, 16 even; custom again, near its gate's end */
            for (int lead = 0; lead < 64; lead += 7)
                for (int e = 0; e < 3; e++) {    /* (the thief's gate lower: it moves the old note's, as ever) */
                    trk_cuts(0, 0, 0, 0);
                    trk_cuts(1, 0, 0, 0);
                    if (e)
                        trk_cuts(1, a, B, 5);
                    slice_trk(fa, old == 0 || old == 3 ? SL_CUSTOM : old);
                    memcpy(par[1], par[0], sizeof par[0]);
                    par[1][TP_E2] = SL_CUSTOM;
                    par[1][TP_E4] = lead % 2 ? 127 : 24;
                    synth_limit(S, 1);
                    n = 0;
                    fin &= go_on(&n, lead);
                    synth_note_on(S, 0, 61, 127, 0, 1);
                    fin &= go_on(&n, old == 3 ? 4040 - lead : 900);
                    const int at = n;
                    synth_note_on(S, 1, 62, 127, 0, 2);
                    if (e == 2)
                        trk_cuts(1, a, A, 3);
                    if (!e)
                        end = 0;
                    for (int q = 0; q < 200; q++) {   /* (end: where the new note starts, the
                                                  * first run's: up to there it is the old one's fade) */
                        int sl2;
                        int32_t p2;
                        fin &= go_on(&n, 1);
                        if (!e && !end && synth_slice_now(S, 1, &sl2, &p2))
                            end = n - 1;
                    }
                    if (!e) {
                        memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
                        end = end ? end : n;
                        least = end - at < least ? end - at : least;
                    } else
                        same &= peak_of(sbuf + at - 60, 60) > 0.02f && !memcmp(ref, sbuf, (size_t)end * sizeof ref[0]);
                }
        sprintf(what, "(a fade of %d frames or more compared)", least);
        check(what, least >= 30);
        check("one without points stolen fades as it did, the thief's points not in it", same && fin);
    }
    {   /* one that plays its track's points: its fade the same whatever the thief's are, also when a legato note's switch
         * or a mono note's was under way */
        static float ref[4000];
        int same = 1, n, end = 0, least = 1000, ended = 1, quiet = 0;
        const smp_t *a = smp_get(fa);
        for (int how = 0; how < 3; how++)        /* 0 nothing under way, 1 a legato switch, 2 a mono retrigger */
            for (int into = 1; into < 60; into += 5)
                for (int e = 0; e < 2; e++) {
                    trk_cuts(0, a, A, 3);
                    trk_cuts(1, a, B, e ? 5 : 0);
                    slice_trk(fa, SL_CUSTOM);
                    memcpy(par[1], par[0], sizeof par[0]);
                    par[0][TP_VMODE] = how == 1 ? VM_LEGATO : VM_MONO;
                    synth_limit(S, 1);
                    n = 0;
                    synth_note_on(S, 0, 60, 127, 0, 1);
                    fin &= go_on(&n, 1500);
                    if (how)
                        synth_note_on(S, 0, how == 1 ? 61 : 60, 127, 0, 2);
                    fin &= go_on(&n, into);
                    synth_note_on(S, 1, 62, 127, 0, 3);
                    if (!e)
                        end = 0;
                    for (int q = 0; q < 280; q++) {
                        int sl2;
                        int32_t p2;
                        fin &= go_on(&n, 1);
                        if (!e && !end && synth_slice_now(S, 1, &sl2, &p2))
                            end = n - 1;
                    }
                    if (!e) {
                        memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
                        end = end ? end : n;
                        least = how || end - into - 1500 >= least ? least : end - into - 1500;
                        if (how && end > 1600) {   /* (the switch's fade, then silence: no other slice begins) */
                            ended &= peak_of(sbuf + 1584, end - 1584) < 0.0005f;
                            quiet++;
                        }
                    } else
                        same &= !memcmp(ref, sbuf, (size_t)end * sizeof ref[0]) && max_step(sbuf, n) < 0.012f;
                }
        sprintf(what, "one with its track's points: its fade (%d frames or more) the same whatever the thief's, a switch under way or not",
                least);
        check(what, same && fin && least >= 60);
        check("a switch under way when it is stolen: its fade, then silence till the new note", ended && quiet > 10);
    }
    trk_cuts(0, 0, 0, 0);
    trk_cuts(1, 0, 0, 0);
    synth_limit(S, NVOICE);
}
/* a note change (0 a mono note, 1 a legato note, 2 a return to a held note in mono, 3 in legato) and an edit, no render
 * between: order 0 the note first, 1 the edit first, 2 no edit, 3 the note 20 frames into what the edit began */
static int32_t change_at;                        /* where it plays at the end */
static int change_run(int kind, int order, int edit, int at, int *slice, float *jump)
{
    static const uint16_t E[8] = {0, 8192, 16384, 24576, 32768, 40960, 49152, 57344};
    static const uint16_t ED[5][8] = {{0, 8192, 16384, 16384 + 300, 32768, 40960, 49152, 57344},   /* 0 its end behind it */
                                      {0, 8192, 16384, 24576, 32768, 40960, 50000, 57344},         /* 1 another slice's */
                                      {0}, {0},                         /* 2 another track's; 3 another track's gone */
                                      {0, 8192, 17000, 24576, 32768, 40960, 49152, 57344}};       /* 4 its start */
    const smp_t *a = smp_get(smp_factory());
    int n = 0, i, fin = 1;
    int32_t p;
    trk_cuts(0, a, E, 8);
    trk_cuts(1, a, E, 8);
    slice_trk(smp_factory(), SL_CUSTOM);
    par[0][TP_VMODE] = kind & 1 ? VM_LEGATO : VM_MONO;
    if (kind >= 2)
        synth_note_on(S, 0, 60 + 5, 127, 0, 1);  /* (held under it) */
    synth_note_on(S, 0, 60 + 2, 127, 0, 2);
    fin &= go_on(&n, at);
    for (i = 0; i < 2; i++) {
        const int note = order == 0 || order == 2 ? i == 0 : i == 1;
        if (!note && order != 2) {
            if (edit < 2 || edit == 4)
                trk_cuts(0, a, ED[edit], 8);
            else
                trk_cuts(1, a, ED[1], edit == 2 ? 8 : 0);
            if (order == 3)
                fin &= go_on(&n, 20);
        } else if (note) {
            if (kind >= 2)
                synth_note_off(S, 0, 2);
            else
                synth_note_on(S, 0, 60 + 5, 127, 0, 3);
        }
    }
    fin &= go_on(&n, 300);
    if (!synth_slice_now(S, 0, slice, &p))
        *slice = -1;
    change_at = p;
    *jump = max_step(sbuf, n);
    return fin ? n : 0;
}
static void change_points_tests(void)
{
    static const char *const KIND[4] = {"a mono note", "a legato note", "a return to a held note (mono)",
                                        "a return to a held note (legato)"};
    static const char *const ORD[4] = {"then an edit", "after an edit", "", "20 frames into an edit's fade"};
    static const char *const ED[5] = {"its end behind it", "another slice's end", "another track's points",
                                      "another track's points gone", "its start moved"};
    static float ref[4000];
    char what[200];
    uint16_t none = 0;
    cuts_set(&none, 0);
    bank_gen(gen_soft, 8 * SL_SEC, 60, 0);
    smp_user_scan();
    for (int kind = 0; kind < 4; kind++)
        for (int order = 0; order < 4; order++) {
            if (order == 2)
                continue;
            for (int ed = 0; ed < 5; ed++) {
                int ok = 1, same = 1, sl = 0, bad = 0;
                float worst = 0.0f, j;
                for (int at = 400; at < 1800; at += 83) {
                    int n = change_run(kind, 2, 0, at, &sl, &j), m;
                    int32_t was = change_at;
                    ok &= sl == 5;               /* (the note change alone: its slice) */
                    memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
                    m = change_run(kind, order, ed, at, &sl, &j);
                    if (sl != 5)
                        bad++;
                    worst = j > worst ? j : worst;
                    ok &= m > 0 && sl == 5;
                    if (order < 2)               /* (legato: as far into the new slice as it was into the old) */
                        ok &= abs((int)(change_at - was)) <= 1;
                    if ((ed == 2 || ed == 3) && order < 2)    /* nothing of this track's changed: the same samples as with no edit */
                        same &= !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
                }
                sprintf(what, "%s %s (%s): it plays its slice (%d silent), no jump (%.4f)%s", KIND[kind], ORD[order], ED[ed],
                        bad, (double)worst, (ed == 2 || ed == 3) && order < 2 ? ", as without the edit" : "");
                check(what, ok && same && worst < 0.012f);
            }
        }
    {   /* a legato note on the slice that plays (8 up), and another track's edit: nothing to switch to */
        const smp_t *a = smp_get(smp_factory());
        static const uint16_t E[8] = {0, 8192, 16384, 24576, 32768, 40960, 49152, 57344};
        int n = 0;
        for (int lap = 0; lap < 2; lap++) {
            n = 0;
            trk_cuts(0, a, E, 8);
            slice_trk(smp_factory(), SL_CUSTOM);
            par[0][TP_VMODE] = VM_LEGATO;
            synth_note_on(S, 0, 62, 127, 0, 1);
            go_on(&n, 1500);
            synth_note_on(S, 0, 70, 127, 0, 2);
            if (lap)
                trk_cuts(1, a, E, 8);
            go_on(&n, 600);
            if (!lap)
                memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
        }
        check("a legato note on the slice that plays, and another track's edit: no switch",
              peak_of(sbuf, n) > 0.15f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]));
    }
    {   /* what a held note does when the points change and it does not (slice 3 of 8, 16384..24576 of 65,536: 4096
         * frames; at 1500 it is at 19384, at 3000 at 22384): what sounds goes on to where it ended, or to the first cut
         * ahead. It ends only when a cut is put behind it and the next is not where it ended */
        static const uint16_t E[8] = {0, 8192, 16384, 24576, 32768, 40960, 49152, 57344};
        static const struct { const char *what; int at, note, n; uint16_t f[16]; int stop; } H[] = {
            {"an earlier slice split: on to its end", 1500, 2, 9, {0, 4096, 8192, 16384, 24576, 32768, 40960, 49152, 57344}, 4096},
            {"an earlier slice removed: on to its end", 1500, 2, 7, {0, 16384, 24576, 32768, 40960, 49152, 57344}, 4096},
            {"its slice split ahead of it: to the new cut", 1500, 2, 9, {0, 8192, 16384, 20480, 24576, 32768, 40960, 49152, 57344}, 2048},
            {"its slice split behind it: on to its end", 3000, 2, 9, {0, 8192, 16384, 20480, 24576, 32768, 40960, 49152, 57344}, 4096},
            {"its start removed: on to its end", 1500, 2, 7, {0, 8192, 24576, 32768, 40960, 49152, 57344}, 4096},
            {"its start moved past it: on to its end", 1500, 2, 8, {0, 8192, 20000, 24576, 32768, 40960, 49152, 57344}, 4096},
            {"its end removed: on to the next end", 1500, 2, 7, {0, 8192, 16384, 32768, 40960, 49152, 57344}, 8192},
            {"its end moved ahead of it: to it", 1500, 2, 8, {0, 8192, 16384, 22000, 32768, 40960, 49152, 57344}, 2808},
            {"its end moved behind it: the fade, then the end", 1500, 2, 8, {0, 8192, 16384, 18000, 32768, 40960, 49152, 57344}, 1564},
            {"the last slice split, its note past the first 8 (another slice's now): on to its end", 1500, 10, 9,
             {0, 8192, 16384, 24576, 32768, 40960, 49152, 57344, 61440}, 4096},
            {"4 even: on to its end there", 1500, 2, 4, {0, 16384, 32768, 49152}, 8192},
            {"4 even, its number another slice's, to the end of the one it is in", 1500, 3, 4, {0, 16384, 32768, 49152}, 4096},
            {"two slices left: on to the cut ahead", 1500, 2, 2, {0, 40000}, 11808},
            {"none: the 8 even, the same", 1500, 2, 0, {0}, 4096}};
        const smp_t *a = smp_get(smp_factory());
        for (int k = 0; k < (int)(sizeof H / sizeof H[0]); k++)
            for (int mode = 0; mode < 3; mode++) {
                int n = 0, fin, stop;
                trk_cuts(0, a, E, 8);
                slice_trk(smp_factory(), SL_CUSTOM);
                par[0][TP_VMODE] = mode == 0 ? VM_POLY : mode == 1 ? VM_MONO : VM_LEGATO;
                synth_note_on(S, 0, 60 + H[k].note, 127, 0, 1);
                fin = go_on(&n, H[k].at);
                trk_cuts(0, a, H[k].f, H[k].n);
                for (stop = -1; stop < 0 && n < 15000;) {
                    fin &= go_on(&n, 8);
                    if (!synth_sounding(S, 0, NVOICE))
                        stop = n;
                }
                sprintf(what, "held (%s): %s, at %d (%d), no jump (%.4f)", mode == 0 ? "poly" : mode == 1 ? "mono" : "legato",
                        H[k].what, stop, H[k].stop, (double)max_step(sbuf, n));
                check(what, fin && abs(stop - H[k].stop) < 40 && max_step(sbuf, n) < 0.012f);
            }
    }
    trk_cuts(0, 0, 0, 0);
    trk_cuts(1, 0, 0, 0);
}
static void track_points_tests(void)
{
    static const uint16_t F[5] = {0, 8192, 24576, 32768, 49152}, G[3] = {0, 20001, 50003}, E[8] = {0, 8192, 16384, 24576,
                                                                                  32768, 40960, 49152, 57344};
    const int root = 60;
    int n, ok, k, fa = smp_factory();
    const smp_t *a, *b;
    printf("-- a track's own slice points\n");
    cuts_set(F, 5);                              /* "x" with five points of its own, "y" the same audio with G's */
    bank_reset();
    bank_add("x", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE);
    cuts_set(G, 3);
    bank_add("y", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE);
    cuts_set(F, 0);
    bank_add("z", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE);
    bank_seal();
    bank_attach();
    ok = smp_user_scan() == 3;
    a = smp_get(fa);
    b = smp_get(fa + 1);
    ok &= a && b && a->ncut == 5 && b->ncut == 3 && smp_check(a) != smp_check(b);
    for (k = -2; ok && k < 5; k++) {
        trk_cuts(0, a, G, 3);
        slice_trk(fa, SL_CUSTOM);
        slice_run(root + k, 0.5f, &n, 1);
        ok = sl_slice_seen == (k + 3) % 3;
        trk_cuts(0, 0, 0, 0);
        ok &= as_own(root + k);
    }
    check("the track's points play as a sample's own (the same samples), wrapping both ways", ok);
    for (k = 0; k < 4; k++) {                    /* the lane can't be used: the sample's own points, or the 8 */
        static float ref[22050];
        int same;
        slice_trk(fa, SL_CUSTOM);
        trk_cuts(0, 0, 0, 0);
        slice_run(root + 4, 0.5f, &n, 1);
        memcpy(ref, sbuf, sizeof ref);
        slice_trk(fa, SL_CUSTOM);
        trk_cuts(0, k ? a : b, G, 3);            /* 0: another sample's */
        if (k == 1)
            tp_lane[0].v[0] = 33;
        if (k == 2)
            tp_lane[0].v[4] = tp_lane[0].v[2], tp_lane[0].v[5] = tp_lane[0].v[3];
        if (k == 3)
            tp_lane[0].v[1] ^= 0x80;
        slice_run(root + 4, 0.5f, &n, 1);
        same = sl_slice_seen == 4 && peak_of(ref, n) > 0.01f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
        check(k == 0 ? "another sample's points are left alone: the sample's own play" : k == 1 ? "(a bad count too)" :
              k == 2 ? "(two starts the same too)" : "(a check that differs too)", same);
    }
    trk_cuts(0, a, G, 3);                        /* chosen away and back; another track has none */
    slice_trk(fa + 2, SL_CUSTOM);
    slice_run(root + 7, 0.3f, &n, 1);
    ok = sl_slice_seen == 7;
    par[0][TP_E1] = (uint8_t)fa;
    slice_run(root + 7, 0.3f, &n, 1);
    ok &= sl_slice_seen == 1;
    par[0][TP_E1] = (uint8_t)(fa + 2);
    slice_run(root + 7, 0.3f, &n, 1);
    ok &= sl_slice_seen == 7;
    check("another sample plays its 8 even slices, and back on the first one the track's points play again", ok);
    slice_trk(fa, 1);                            /* 8 even slices: a lock of custom, an LFO, neither */
    slice_run(root + 7, 0.3f, &n, 1);
    ok = sl_slice_seen == 7;
    synth_lock(S, 0, TP_E2, SL_CUSTOM);
    slice_run(root + 7, 0.3f, &n, 1);
    ok &= sl_slice_seen == 1;
    synth_lock(S, 0, TP_E2, (int)LOCK_NONE);
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LSPEED] = 30;
    par[0][TP_LDEST] = LD_SYNTH;
    par[0][TP_LX] = 1;
    par[0][TP_LAMT] = 127;
    for (k = 0; ok && k < 2; k++) {              /* custom as with no LFO; 8 with one as a track without points */
        static float ref[22050];
        for (int lap = 0; lap < 2; lap++) {
            uint8_t keep[NTP];
            memcpy(keep, par[0], sizeof keep);
            trk_cuts(0, k && lap ? 0 : a, G, k && lap ? 0 : 3);
            reset();
            memcpy(par[0], keep, sizeof keep);
            par[0][TP_E2] = k ? 1 : SL_CUSTOM;
            par[0][TP_LAMT] = !k && lap ? 64 : 127;
            slice_run(root + 7, 0.3f, &n, 1);
            if (!lap)
                memcpy(ref, sbuf, sizeof ref);
            else
                ok = peak_of(ref, n) > 0.01f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
        }
    }
    check("a step's lock of custom plays them, an LFO on slices neither reaches nor leaves them", ok);
    slice_trk(fa, SL_CUSTOM);                    /* another track's note on the same sample */
    memcpy(par[1], par[0], sizeof par[0]);
    synth_note_on(S, 1, root + 4, 100, 0, 5);
    for (k = 0; k < 11; k++)
        block(32, &ok);
    ok = synth_slice_now(S, 1, &n, &sl_pos_seen) && n == 4;
    synth_note_off(S, 1, 5);
    check("another track with the sample plays the sample's own", ok);
    trk_cuts(0, a, G, 3);                        /* the bank sent again in another order: found by the sample's check; a
                                                  * longer sample of that name: not */
    for (k = 0; k < 2; k++) {
        smp_user_drop();
        cuts_set(F, 0);
        bank_reset();
        bank_add("z", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE);
        bank_add("x", gen_sections, 8 * SL_SEC + k, root, 0, SMP_RATE);
        bank_seal();
        bank_attach();
        ok = smp_user_scan() == 2;
        slice_trk(fa + 1, SL_CUSTOM);
        slice_run(root + 7, 0.3f, &n, 1);
        check(k ? "a sample of its name one sample longer plays its own 8" :
                  "the bank in another order: the track's points still play on their sample", ok && sl_slice_seen == (k ? 7 : 1));
    }
    {   /* the bank replaced while a note plays, the sample in the same place with the same number: none of the old one's */
        int seen[2] = {0, 0}, fin = 1;
        for (k = 0; k < 2; k++) {
            smp_user_drop();
            bank_reset();
            bank_add(k ? "new" : "x", gen_sections, k ? 2000 : 8 * SL_SEC, root, 0, SMP_RATE);
            bank_seal();
            bank_attach();
            smp_user_scan();
            if (!k) {
                slice_trk(fa, SL_CUSTOM);
                trk_cuts(0, smp_get(fa), G, 3);
                par[0][TP_VMODE] = VM_LEGATO;
                synth_note_on(S, 0, root + 7, 100, 0, 1);
            }
            for (int i = 0; i < 9; i++)
                block(32, &fin);
            if (!k)
                synth_slice_now(S, 0, &seen[0], &sl_pos_seen);
        }
        synth_note_on(S, 0, root + 7, 100, 0, 2);
        for (int i = 0; i < 4; i++)
            block(32, &fin);
        if (!synth_slice_now(S, 0, &seen[1], &sl_pos_seen))
            seen[1] = -1;
        check("a bank replaced under a note: the old sample's match is not kept", fin && seen[0] == 1 && (seen[1] == 7 || seen[1] < 0));
        synth_all_off(S, -1);
    }

    /* edits under a note: a smooth sine (no jump of its own: each jump is a cut's), at every place in its slice and every
     * voice mode, in blocks that start anywhere in a chunk. No jump past what the fades make, and the voice ends */
    cuts_set(F, 0);
    bank_gen(gen_soft, 8 * SL_SEC, root, 0);
    ok = smp_user_scan() == 1;
    a = smp_get(fa);
    {
        enum { NED = 14 };
        static const struct { const char *what; uint16_t f[9]; int n; } ED[NED] = {
            {"its end behind it", {0, 8192, 16384, 16384 + 300, 32768, 40960, 49152, 57344}, 8},
            {"its end near", {0, 8192, 16384, 16384 + 2100, 32768, 40960, 49152, 57344}, 8},
            {"its end a little later", {0, 8192, 16384, 24576 + 100, 32768, 40960, 49152, 57344}, 8},
            {"its end a little sooner", {0, 8192, 16384, 24576 - 100, 32768, 40960, 49152, 57344}, 8},
            {"its end far later", {0, 8192, 16384, 32000, 32768, 40960, 49152, 57344}, 8},
            {"its start a little later", {0, 8192, 16384 + 90, 24576, 32768, 40960, 49152, 57344}, 8},
            {"its start past it", {0, 8192, 24000, 24576, 32768, 40960, 49152, 57344}, 8},
            {"its start sooner", {0, 8192, 9000, 24576, 32768, 40960, 49152, 57344}, 8},
            {"a slice before it removed", {0, 16384, 24576, 32768, 40960, 49152, 57344}, 7},
            {"a slice before it added", {0, 4096, 8192, 16384, 24576, 32768, 40960, 49152, 57344}, 9},
            {"its own start removed", {0, 8192, 24576, 32768, 40960, 49152, 57344}, 7},
            {"two slices left", {0, 60000}, 2},
            {"none (USE SAMPLE'S POINTS)", {0}, 0},
            {"another slice's end moved", {0, 8192, 16384, 24576, 32768, 40960, 49152, 58000}, 8}};
        float worst = 0.0f, lim = 0.0f, pk = 0.0f, tail = 0.0f;
        int usable = 1;
        int at, mode, e, gate, ended = 1, inside = 1, whole = 1, cases = 0;
        for (mode = 0; mode < 5; mode++)         /* poly, mono, legato; 3 a mono retrigger just before, 4 a legato switch */
            for (gate = 0; gate < 2; gate++)
                for (e = 0; e < NED * 2; e++)
                    for (at = 0; at < 14; at++) {
                        /* (slice 3, 2048 samples in 4096 frames: frames in, the last ones in its gate's fade) */
                        static const int AT[2][14] = {{0, 10, 40, 96, 170, 400, 1000, 2047, 3000, 3900, 3990, 4040, 4070, 4090},
                                                      {0, 7, 40, 96, 170, 400, 1000, 1500, 1900, 1940, 1968, 2000, 2030, 2058}};
                        int fin = 1, m, stop = -1, total = AT[gate][at], i, sl = 0, pitch = e / NED;
                        float jump;
                        trk_cuts(0, a, E, 8);
                        slice_trk(fa, SL_CUSTOM);
                        par[0][TP_E3] = (uint8_t)(pitch ? 71 : 64);   /* (+7: other places, in fractions) */
                        par[0][TP_E4] = gate ? 64 : 127;
                        par[0][TP_VMODE] = mode == 0 ? VM_POLY : mode == 1 || mode == 3 ? VM_MONO : VM_LEGATO;
                        synth_note_on(S, 0, root + 2, 127, 0, 1);
                        for (n = 0; n < total; n += m) {
                            m = total - n < 37 ? total - n : 37;
                            block(m, &fin);
                            for (i = 0; i < m; i++)
                                sbuf[n + i] = L[i];
                        }
                        if (mode >= 3) {
                            synth_note_on(S, 0, root + (mode == 3 ? 2 : 5), 127, 0, 2);
                            block(20, &fin);
                            for (i = 0; i < 20; i++)
                                sbuf[n++] = L[i];
                        }
                        if (ED[e % NED].n)
                            trk_cuts(0, a, ED[e % NED].f, ED[e % NED].n);
                        else
                            trk_cuts(0, 0, 0, 0);
                        usable &= !ED[e % NED].n || smp_from(a, synth_cuts[0]) == CUTS_TRK;
                        for (; n < 70000; n += m) {
                            m = 29;
                            block(m, &fin);
                            for (i = 0; i < m; i++)
                                sbuf[n + i] = L[i];
                            if (synth_slice_now(S, 0, &sl, &sl_pos_seen))
                                inside &= sl_pos_seen >= 0 && sl_pos_seen <= 8 * SL_SEC + 4;
                            if (stop < 0 && !synth_sounding(S, 0, NVOICE))
                                stop = n;
                        }
                        jump = max_step(sbuf, n);
                        if (jump > worst)
                            worst = jump;
                        if (peak_of(sbuf, n) > pk)
                            pk = peak_of(sbuf, n);
                        if (stop > 0) {          /* (and nothing after it) */
                            float q = peak_of(sbuf + stop + 64, n - stop - 64);
                            tail = q > tail ? q : tail;
                        }
                        if (ended && !(stop > 0 && fin))
                            printf("    %s, %d frames in, mode %d, gate %d, pitch %d: ends at %d\n", ED[e % NED].what, total, mode,
                                   gate, pitch, stop);
                        ended &= stop > 0 && fin;
                        /* another slice's end, or its own start sooner, moved: it plays on, whole, untouched */
                        if (mode == 0 && (e % NED == 13 || (e % NED == 7 && total && !gate)) && !pitch &&
                            abs(stop - (gate ? 2064 : 4096)) > 64) {
                            if (whole)
                                printf("    %s at %d: ends at %d\n", ED[e % NED].what, total, stop);
                            whole = 0;
                        }
                        if (mode == 0 && !gate && !pitch && e % NED == 4 && total < 3900 && abs(stop - 2 * (32000 - 16384) / 4) > 64)
                            whole = 0;           /* its end far later: on to it */
                        if (mode == 3 && !gate && !pitch && e % NED == 4 && total > 100 && total < 3900 &&
                            abs(stop - total - 64 - 2 * (32000 - 16384) / 4) > 96)
                            whole = 0;           /* (struck again just before: the new note, to the new end) */
                        if (mode == 0 && e % NED == 0 && !pitch && total > 200 && stop > total + 64 + 64) {
                            printf("    its end behind it, %d frames in, gate %d: ends at %d\n", total, gate, stop);
                            ended = 0;
                        }           /* its end behind it: gone within the fade */
                        if (jump > 0.012f && lim < jump) {
                            lim = jump;
                            printf("    %s, %d frames in, mode %d, gate %d, pitch %d: a jump of %.3f\n", ED[e % NED].what,
                                   total, mode, gate, pitch, (double)jump);
                        }
                        cases++;
                    }
        printf("    %d edits: peak %.3f, the largest step %.4f\n", cases, (double)pk, (double)worst);
        check("(each edit's points are ones the sample plays)", usable);
        check("edits under a note, anywhere in its slice, in every mode: no jump over 0.012 (what the fades make; peak 0.15 or more)",
              worst < 0.012f && pk > 0.15f);
        check("each voice is finite and ends, silent after, its position in the sample", ended && inside && tail == 0.0f);
        check("a slice whose start moved sooner, or another's end, plays whole; one whose end moved far later plays to it", whole);
    }
    {   /* the gate turned down behind the position (a fade past its end), then the slice's end moved to where it is, its
         * gate's end (32 samples, the least) the same before and after */
        static const uint16_t B[4] = {0, 8192, 16384, 22528};
        float worst = 0.0f;
        int fin = 1, moved = 0, ended = 1;
        for (int d = 0; d < 700; d++) {
            uint16_t f[4] = {0, 8192, 16384, 22528};
            int m, sl = 0, at;
            trk_cuts(0, a, B, 4);
            slice_trk(fa, SL_CUSTOM);
            synth_note_on(S, 0, root + 2, 127, 0, 1);
            for (n = 0; n < 1200 + d; n++) {
                if (n == 1200)
                    par[0][TP_E4] = 0;
                block(1, &fin);
                sbuf[n] = L[0];
            }
            at = synth_slice_now(S, 0, &sl, &sl_pos_seen) ? (int)sl_pos_seen * 4 - 4 : 0;
            if (at > 16384 + 300 && at < 22528) {
                f[3] = (uint16_t)at;
                moved++;
            }
            trk_cuts(0, a, f, 4);
            for (; n < 6000; n += m) {
                m = 32;
                block(m, &fin);
                for (int i = 0; i < m; i++)
                    sbuf[n + i] = L[i];
            }
            ended &= !synth_sounding(S, 0, NVOICE);
            worst = max_step(sbuf, n) > worst ? max_step(sbuf, n) : worst;
        }
        printf("    %d edits about a gate's fade: the largest step %.4f\n", moved, (double)worst);
        check("an end moved to the position while a gate turned down fades: no jump, and it ends", moved > 60 && ended && fin &&
              worst < 0.012f);
    }
    {   /* 400 edits under sixteen notes, at random places: 2 to 32 slices, from any set to any other */
        int fin = 1;
        float worst = 0.0f, pk = 0.0f, last = 0.0f;
        uint32_t r = 5;
        slice_trk(fa, SL_CUSTOM);
        for (k = 0; k < 4000; k++) {
            uint16_t f[32];
            int c;
            r = r * 1103515245u + 12345u;
            if (k % 7 == 0)
                synth_note_on(S, 0, 40 + (int)(r >> 8) % 50, 100, 0, (uint32_t)k + 1u);
            if (k % 10 == 3) {
                c = 2 + (int)(r >> 12) % 31;
                for (int i = 0; i < c; i++)
                    f[i] = (uint16_t)(i * 65536 / c + (i ? (int)(r >> (8 + i % 8)) % 500 : 0));
                if (r >> 30)
                    trk_cuts(0, a, f, c);
                else
                    trk_cuts(0, 0, 0, 0);
            }
            c = 1 + (int)(r >> 20) % 64;
            block(c, &fin);
            for (int i = 0; i < c; i++) {
                worst = fabs_f(L[i] - last) > worst ? fabs_f(L[i] - last) : worst;
                last = L[i];
                pk = fabs_f(last) > pk ? fabs_f(last) : pk;
            }
        }
        synth_all_off(S, -1);
        for (k = 0; k < 1400 && synth_sounding(S, 0, NVOICE); k++)
            block(64, &fin);
        printf("    random edits under many notes: peak %.2f, the largest step %.3f\n", (double)pk, (double)worst);
        check("random edits under many notes: finite, and the voices end", fin && pk > 0.3f && !synth_sounding(S, 0, NVOICE));
    }
    trk_cuts(0, 0, 0, 0);
    bank_ncut = 0;
    breaks_attach();
    reset();
}
static void slice_tests(void)
{
    int n, stop, k, ok, root = 60;
    char what[160], num[16], unit[8];
    const smp_t *brk;
    float pk;
    printf("-- the slice engine\n");
    reset();
    sound_default(par[0], EG_SLICE);
    brk = smp_get(par[0][TP_E1]);
    sprintf(what, "its default: the factory break (%s, %d bar, root %d), 8 slices, pitch 0, gate full",
            brk ? brk->name : "-", brk ? brk->bars : -1, brk ? brk->root : -1);
    check(what, brk && !strcmp(brk->name, "classic") && brk->bars == 1 && brk->root == 53 &&
                    sl_count(par[0][TP_E2]) == 8 && par[0][TP_E3] == 64 && par[0][TP_E4] == 127);
    tp_text(TP_E2, 2, EG_SLICE, num, unit);
    check("slices 2 shows 16", !strcmp(num, "16"));
    tp_text(TP_E3, 76, EG_SLICE, num, unit);
    check("pitch 76 shows +12 st", !strcmp(num, "+12") && !strcmp(unit, "st"));
    check("pitch spans 40..88 (+-24 st)", tp_info(TP_E3, EG_SLICE)->lo == 40 && tp_info(TP_E3, EG_SLICE)->hi == 88);
    par[0][TP_A] = 0;
    par[0][TP_S] = 127;
    par[0][TP_R] = 127;                          /* the gate decides, not the note */
    par[0][TP_CUT] = 127;
    par[0][TP_RES] = 0;
    par[0][TP_KTRK] = 0;
    par[0][TP_FTYPE] = FT_LP12;
    /* a test loop in the user bank: 8 sections, each its own pitch, its own rate (no bars) */
    bank_gen(gen_sections, 8 * SL_SEC, root, 0);
    check("the test loop: read", smp_user_scan() == 1);
    par[0][TP_E1] = (uint8_t)smp_factory();
    par[0][TP_E2] = 1;                           /* 8 slices: a section each */
    ok = 1;
    for (k = -2; k < 11; k++) {                  /* below the root, the root, up, and past the eighth: wrapping */
        int want = ((k % 8) + 8) % 8, p;
        stop = slice_run(root + k, 0.2f, &n, 1);
        p = period_of(sbuf + 600, 2048, 30, 140);
        if (abs(p - 2 * sl_per(want)) > 1 || sl_slice_seen != want || abs(stop - 2 * SL_SEC) > 64) {
            printf("    note root%+d: period %d (%d), slice %d (%d), ends %d (%d)\n", k, p, 2 * sl_per(want),
                   sl_slice_seen, want, stop, 2 * SL_SEC);
            ok = 0;
        }
    }
    check("8 slices: note root+k plays slice k mod 8 (its section's pitch, synth_slice_now), wrapping both ways", ok);
    ok = 1;
    for (k = 0; k < SL_CUSTOM; k++) {            /* 4, 8, 16, 32: a slice of 16384 / count samples */
        int cnt = sl_count(k), len = 8 * SL_SEC / cnt, sl = 3 % cnt, sec = sl * len / SL_SEC, p;
        par[0][TP_E2] = (uint8_t)k;
        stop = slice_run(root + 3, 0.5f, &n, 1);
        p = period_of(sbuf + 200, 600, 30, 140);
        if (abs(stop - 2 * len) > 64 || abs(p - 2 * sl_per(sec)) > 1 || sl_slice_seen != sl) {
            printf("    %d slices: ends %d (%d), period %d (%d), slice %d\n", cnt, stop, 2 * len, p, 2 * sl_per(sec), sl_slice_seen);
            ok = 0;
        }
    }
    check("4 / 8 / 16 / 32 slices: the slice's length and place", ok);
    {                                             /* a short note: the slice plays on to its gate's end */
        int finite = 1, b, at = -1, keep_r = par[0][TP_R];
        par[0][TP_E2] = 1;                        /* 8 slices */
        par[0][TP_R] = 0;                         /* (the shortest release: the key would end it at once) */
        synth_all_off(S, -1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(32, &finite);
        synth_note_on(S, 0, root + 3, 100, 0, 79);
        for (b = 0; b < 700 && at < 0; b++) {
            if (b == 8)
                synth_note_off(S, 0, 79);         /* let go after 6 ms */
            block(32, &finite);
            if (!synth_sounding(S, 0, NVOICE))
                at = (b + 1) * 32;
        }
        par[0][TP_R] = (uint8_t)keep_r;
        sprintf(what, "a slice let go after 6 ms plays on to its end (%d frames, %d)", at, 2 * SL_SEC);
        check(what, finite && abs(at - 2 * SL_SEC) <= 96);
    }
    par[0][TP_E2] = 1;
    par[0][TP_E4] = 64;                          /* the gate: about half the slice */
    stop = slice_run(root + 1, 0.2f, &n, 1);
    sprintf(what, "gate 64: the slice plays %d frames (%d)", stop, (int)(64.0f / 127.0f * SL_SEC) * 2);
    check(what, abs(stop - (int)(64.0f / 127.0f * SL_SEC) * 2) < 64);
    par[0][TP_E4] = 0;
    stop = slice_run(root + 1, 0.2f, &n, 1);
    sprintf(what, "gate 0: still a short slice, %d frames (%d)", stop, (int)(0.02f * SL_SEC) * 2);
    check(what, stop > 0 && abs(stop - (int)(0.02f * SL_SEC) * 2) < 64);
    par[0][TP_E4] = 127;
    par[0][TP_E3] = 76;                          /* +12: twice as fast, an octave up */
    stop = slice_run(root + 2, 0.2f, &n, 1);
    k = period_of(sbuf + 300, 1024, 15, 80);
    sprintf(what, "pitch +12: the slice in %d frames (%d), its period %d (%d)", stop, SL_SEC, k, sl_per(2));
    check(what, abs(stop - SL_SEC) < 64 && abs(k - sl_per(2)) <= 1);
    par[0][TP_E3] = 64;
    {   /* no click: the fades at the gate's end, and the switch of a mono retrigger and of legato */
        float a, jump, tail, head;
        stop = slice_run(root + 0, 0.2f, &n, 1);
        a = peak_of(sbuf + 1000, 2000);
        jump = max_step(sbuf, n);
        tail = peak_of(sbuf + stop - 24, 24);
        head = peak_of(sbuf, 4);
        sprintf(what, "fades: the slice's first frames %.3f, last 24 %.3f of its peak %.3f; no jump over %.3f",
                (double)head, (double)tail, (double)a, (double)jump);
        check(what, a > 0.05f && head < 0.15f * a && tail < 0.3f * a && jump < 0.25f * a);
        par[0][TP_E4] = 50;                      /* cut mid-slice (the sine at full swing there) */
        stop = slice_run(root + 0, 0.2f, &n, 1);
        tail = peak_of(sbuf + stop - 24, 24);
        jump = max_step(sbuf, n);
        sprintf(what, "a gate cutting mid-slice fades out: last 24 frames %.3f, no jump over %.3f", (double)tail, (double)jump);
        check(what, tail < 0.3f * a && jump < 0.25f * a);
        par[0][TP_E4] = 127;
        {   /* the gate turned down behind the playing position: a fade, then the end */
            int finite = 1, b, i, gone = -1;
            synth_all_off(S, -1);
            for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
                block(32, &finite);
            n = 0;
            synth_note_on(S, 0, root + 2, 100, 0, 1);
            for (b = 0; b < 60; b++) {
                if (b == 40)
                    par[0][TP_E4] = 10;
                block(32, &finite);
                for (i = 0; i < 32; i++)
                    sbuf[n++] = L[i];
                if (gone < 0 && !synth_sounding(S, 0, NVOICE))
                    gone = n;
            }
            synth_note_off(S, 0, 1);
            par[0][TP_E4] = 127;
            jump = max_step(sbuf, n);
            sprintf(what, "the gate turned down mid-slice: it fades and ends (%d frames after), no jump over %.3f",
                    gone - 40 * 32, (double)jump);
            check(what, gone > 40 * 32 && gone < 40 * 32 + 200 && jump < 0.25f * a && finite);
        }
        par[0][TP_VMODE] = VM_MONO;
        {
            int finite = 1, b, i;
            synth_all_off(S, -1);
            for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
                block(32, &finite);
            n = 0;
            synth_note_on(S, 0, root + 1, 100, 0, 1);
            for (b = 0; b < 30; b++) {
                block(32, &finite);
                for (i = 0; i < 32; i++)
                    sbuf[n++] = L[i];
            }
            synth_note_on(S, 0, root + 5, 100, 0, 2);   /* mono: the new note's slice, faded across */
            for (b = 0; b < 30; b++) {
                block(32, &finite);
                for (i = 0; i < 32; i++)
                    sbuf[n++] = L[i];
            }
            synth_slice_now(S, 0, &k, &sl_pos_seen);
            jump = max_step(sbuf, n);
            pk = (float)period_of(sbuf + 30 * 32 + 200, 600, 30, 140);
            sprintf(what, "mono retrigger: slice %d (5) from its start (period %d, %d), no jump over %.3f", k, (int)pk,
                    2 * sl_per(5), (double)jump);
            check(what, k == 5 && abs((int)pk - 2 * sl_per(5)) <= 1 && jump < 0.25f * a && finite &&
                            sl_pos_seen >= 5 * SL_SEC && sl_pos_seen < 5 * SL_SEC + 500);
            synth_note_off(S, 0, 1);
            synth_note_off(S, 0, 2);
            par[0][TP_VMODE] = VM_LEGATO;
            synth_all_off(S, -1);
            for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
                block(32, &finite);
            n = 0;
            synth_note_on(S, 0, root + 1, 100, 0, 1);
            for (b = 0; b < 20; b++) {
                block(32, &finite);
                for (i = 0; i < 32; i++)
                    sbuf[n++] = L[i];
            }
            synth_note_on(S, 0, root + 4, 100, 0, 2);   /* legato: slice 4 at the same place, the time running on */
            for (b = 0; b < 10; b++) {
                block(32, &finite);
                for (i = 0; i < 32; i++)
                    sbuf[n++] = L[i];
            }
            synth_slice_now(S, 0, &k, &sl_pos_seen);
            jump = max_step(sbuf, n);
            sprintf(what, "legato: slice %d (4), at %d into it after %d frames (%d), no jump over %.3f", k,
                    (int)(sl_pos_seen - 4 * SL_SEC), n, n / 2, (double)jump);
            check(what, k == 4 && abs((int)(sl_pos_seen - 4 * SL_SEC) - n / 2) < 40 && jump < 0.25f * a && finite);
            synth_note_off(S, 0, 1);
            synth_note_off(S, 0, 2);
            par[0][TP_VMODE] = VM_POLY;
            /* poly: two notes, two slices, each its own */
            synth_all_off(S, -1);
            for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
                block(32, &finite);
            synth_note_on(S, 0, root + 2, 100, 0, 1);
            for (b = 0; b < 10; b++)
                block(32, &finite);
            synth_note_on(S, 0, root + 6, 100, 0, 2);
            for (b = 0; b < 10; b++)
                block(32, &finite);
            synth_slice_now(S, 0, &k, &sl_pos_seen);
            check("poly: two notes play two slices at once (the newest shown)", synth_voices_used(S) == 2 && k == 6);
            synth_note_off(S, 0, 1);
            synth_note_off(S, 0, 2);
        }
    }
    /* the breaks moved out of the image (0.7): without the pack their rows are silent but keep their names; with it,
     * the user bank's samples of those names, a bar each (choke two) */
    smp_user_attach(0);
    smp_user_scan();
    check("a break not installed: silent, still named", !smp_get(SMP_BREAK) && !strcmp(smp_name(SMP_BREAK), "classic") &&
          !strcmp(smp_name(SMP_BREAK + 2), "choke"));
    breaks_attach();
    check("the break pack installed: the breaks found by name", smp_get(SMP_BREAK) && smp_get(SMP_BREAK)->bars == 1 &&
          smp_get(SMP_BREAK + 2) && smp_get(SMP_BREAK + 2)->bars == 2 && smp_get(SMP_BREAK + 3)->n > 0 &&
          smp_get(SMP_BREAK) == smp_get(smp_factory()));
    /* the tempo: the factory break states 1 bar */
    par[0][TP_E1] = SMP_BREAK;
    par[0][TP_E2] = 1;
    brk = smp_get(SMP_BREAK);
    {
        int want120 = 44100 * 2 / 8, /* an eighth of a bar at 120 BPM, whatever the break's rate */
            want90 = (int)((float)want120 * 120.0f / 90.0f), s120, s90, s12;
        synth_tempo(S, 120.0f);
        s120 = slice_run(53 + 2, 0.5f, &n, 1);
        synth_tempo(S, 90.0f);
        s90 = slice_run(53 + 2, 0.5f, &n, 1);
        par[0][TP_E3] = 52;                      /* -12 at 90: twice as long again */
        s12 = slice_run(53 + 2, 0.9f, &n, 1);
        par[0][TP_E3] = 64;
        synth_tempo(S, 120.0f);
        sprintf(what, "tempo: the break's eighth lasts %d frames at 120 BPM (%d), %d at 90 (%d), %d at 90 and -12",
                s120, want120, s90, want90, s12);
        check(what, abs(s120 - want120) < 64 && abs(s90 - want90) < 64 && abs(s12 - 2 * want90) < 128);
    }
    {   /* a user loop at its own rate: 16 kHz, no bars: a slice of n / 8 samples lasts n / 8 / 16000 s; stating
         * 1 bar, an eighth of the bar at the tempo, whatever its rate */
        int s16, sb, want16 = (int)((float)(8 * SL_SEC / 8) * 44100.0f / 16000.0f), wantb = 44100 * 2 / 8;
        bank_reset();
        bank_add("own", gen_sections, 8 * SL_SEC, 53, 0, 16000);
        bank_add("bar", gen_sections, 8 * SL_SEC, 53, 1, 16000);
        bank_seal();
        bank_attach();
        smp_user_scan();
        synth_tempo(S, 120.0f);
        par[0][TP_E1] = (uint8_t)smp_factory();
        s16 = slice_run(53 + 2, 0.5f, &n, 1);
        par[0][TP_E1] = (uint8_t)(smp_factory() + 1);
        sb = slice_run(53 + 2, 0.5f, &n, 1);
        sprintf(what, "a 16 kHz loop: a slice %d frames at its own speed (%d), %d as a bar at 120 (%d)", s16, want16,
                sb, wantb);
        check(what, abs(s16 - want16) < 64 && abs(sb - wantb) < 64);
        bank_detach();
        par[0][TP_E1] = SMP_BREAK;
    }
    {   /* bounded and finite: every factory sample and an empty slot, each count, pitch and gate at the ends,
         * notes 0 and 127 */
        int sm, c, pi, g, nt;
        float m = 0.0f;
        ok = 1;
        for (sm = 0; sm <= smp_factory(); sm++)
            for (c = 0; c < SL_NCOUNT; c++)
                for (pi = 40; pi <= 88; pi += 48)
                    for (g = 0; g <= 127; g += 127)
                        for (nt = 0; nt <= 127; nt += 127) {
                            par[0][TP_E1] = (uint8_t)sm;
                            par[0][TP_E2] = (uint8_t)c;
                            par[0][TP_E3] = (uint8_t)pi;
                            par[0][TP_E4] = (uint8_t)g;
                            stop = slice_run(nt, 0.1f, &n, 1);
                            pk = peak_of(sbuf, n);
                            m = pk > m ? pk : m;
                            if (stop == -2 || pk > 1.0f)
                                ok = 0;
                        }
        sprintf(what, "every sample x count x pitch / gate ends x note 0 / 127: finite, peak %.2f", (double)m);
        check(what, ok);
    }
    reset();
}


/* ---------------------------------------------------------------- acid --- */
/* acid (X0X's 303): one voice a track, at most NACID; accent by velocity, slide by a held note or a glide, a tie on the
 * same pitch; its voice ends once its 303 has gone quiet */
static float acid_buf[44100];
static int acid_render(int n, int *finite)         /* n frames (a multiple of N) into acid_buf */
{
    int i;
    for (i = 0; i + N <= n; i += N) {
        block(N, finite);
        memcpy(acid_buf + i, L, sizeof L);
    }
    return i;
}
static void acid_track(int t, int k)               /* track t plays acid preset k (0: its first), as played (octave 0) */
{
    load_preset(t, preset_first(EG_ACID) + k);
    par[t][TP_OCT] = 2;
}
static void acid_quiet(void)
{
    int finite = 1, b;
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
}
static void acid_tests(void)
{
    int finite = 1, t, n, ok, b, per_slide, per_jump, per_glide, used;
    float pk100, pk127, steady, dip_tie, dip_gap;
    char num[16], unit[8];
    printf("-- acid\n");
    check("acid is an engine with presets", preset_first(EG_ACID) >= 0 && !strcmp(EG_NAME[EG_ACID], "acid"));
    tp_text(TP_CUT, 0, EG_ACID, num, unit);
    check("acid's cutoff 0 shows 60 Hz (below the stock 303's 314)", !strcmp(num, "60") && !strcmp(unit, "Hz"));
    tp_text(TP_CUT, 64, EG_ACID, num, unit);
    check("acid's cutoff 64 shows the stock 303's 874 Hz", !strcmp(num, "874") && !strcmp(unit, "Hz"));
    check("acid's cutoff: the stock 303's from 64 up, continuous at 64",
          fabsf(bass303_cutoff_hz(127) - 2394.0f) < 1.0f && fabsf(bass303_cutoff_hz(100) - 314.0f * exp2f(100.0f / 127.0f * 2.930586688f)) < 0.5f &&
          fabsf(bass303_cutoff_hz(63) - 873.98f) < 0.05f * 873.98f && bass303_cutoff_hz(63) < bass303_cutoff_hz(64));
    tp_text(TP_D, 127, EG_ACID, num, unit);
    check("acid's decay 127 shows 2.0 s", !strcmp(tp_info(TP_D, EG_ACID)->name, "decay") && !strcmp(num, "2.0") &&
                                              !strcmp(unit, "s"));
    tp_text(TP_A, 32, EG_ACID, num, unit);
    check("acid's attack defaults to the stock 3 ms", tp_info(TP_A, EG_ACID)->def == 32 && !strcmp(num, "3") &&
                                                          !strcmp(unit, "ms"));
    tp_text(TP_R, 51, EG_ACID, num, unit);
    check("acid's length defaults to the stock 1.2 s", !strcmp(tp_info(TP_R, EG_ACID)->name, "length") &&
                                                           tp_info(TP_R, EG_ACID)->def == 51 && !strcmp(num, "1.2"));
    tp_text(TP_KTRK, 86, EG_ACID, num, unit);
    check("acid's low cut defaults to the stock 150 Hz", !strcmp(tp_info(TP_KTRK, EG_ACID)->name, "low cut") &&
                                                             !strcmp(num, "150") && !strcmp(unit, "Hz"));
    tp_text(TP_E4, 64, EG_ACID, num, unit);
    check("acid's tune 64 is 0 cents", !strcmp(num, "0") && !strcmp(unit, "ct"));
    tp_text(TP_E4, 127, EG_ACID, num, unit);
    check("acid's tune 127 is +148 cents", !strcmp(num, "+148"));
    tp_text(TP_E1, 1, EG_ACID, num, unit);
    check("acid's wave: saw, square", tp_info(TP_E1, EG_ACID)->hi == 1 && !strcmp(num, "square"));
    tp_text(TP_X2, 2, EG_ACID, num, unit);
    check("acid's drive types: off, soft, rat", tp_info(TP_X2, EG_ACID)->hi == 2 && !strcmp(num, "rat"));
    tp_text(TP_FTYPE, 0, EG_ACID, num, unit);
    check("acid has no filter envelope or glide, its own filter", !strcmp(tp_info(TP_FA, EG_ACID)->name, "-") &&
                                                                !strcmp(tp_info(TP_PORTA, EG_ACID)->name, "-") &&
                                                                !strcmp(num, "303") && tp_info(TP_FTYPE, EG_ACID)->hi == 0);
    {   /* any value a page indexes its names by has one */
        int v, ok = 1;
        for (v = 0; v < NFT; v++)
            ok &= tp_info(TP_FTYPE, EG_ACID)->names[v] != 0;
        for (v = 0; v < 3; v++)
            ok &= tp_info(TP_VMODE, EG_ACID)->names[v] != 0;
        check("acid's mode and filter type are named whatever their value", ok);
    }

    reset();
    acid_track(0, 0);
    acid_quiet();
    /* a note: sounds, stays in range, ends (its 303 quiet for BASS303_IDLE_HOLD) */
    synth_note_on(S, 0, 48, 100, 0, 1);
    acid_render(44100 / 4, &finite);
    pk100 = peak_of(acid_buf, 44100 / 4);
    synth_note_off(S, 0, 1);
    for (b = 0; b < 207 && synth_sounding(S, 0, NVOICE); b++)   /* 1.2 s: the 500 ms hold and the drive's DC blocker */
        block(N, &finite);
    printf("    acid line: a note peaks %.1f dBFS, its voice free after %d ms\n", (double)db(pk100), b * N * 1000 / 44100);
    check("acid: a note sounds, finite, in range", finite && pk100 > 0.0316f && pk100 <= 1.0f);
    check("acid: its voice ends within 1.2 s of the note's end", !synth_sounding(S, 0, NVOICE));
    /* accent */
    synth_note_on(S, 0, 48, 127, 0, 2);
    acid_render(44100 / 4, &finite);
    pk127 = peak_of(acid_buf, 44100 / 4);
    synth_note_off(S, 0, 2);
    acid_quiet();
    printf("    accent: %+.1f dB over a plain note\n", (double)(db(pk127) - db(pk100)));
    check("acid: a note of velocity 112+ is accented (louder)", pk127 > pk100 * 1.25f && pk127 <= 1.0f);
    /* mono: two notes at once, one voice */
    synth_note_on(S, 0, 48, 100, 0, 3);
    synth_note_on(S, 0, 55, 100, 0, 4);
    block(N, &finite);
    check("acid: one voice a track (mono whatever the mode)", synth_voices_used(S) == 1);
    acid_quiet();

    /* slide: 48 held, 60 starts: the pitch still between them 6..17 ms in; after a gap it is at 60 at once (period
     * 168.6 samples) */
    synth_note_on(S, 0, 48, 100, 0, 5);
    acid_render(44100 / 4, &finite);
    synth_note_on(S, 0, 60, 100, 0, 6);
    synth_note_off(S, 0, 5);
    n = acid_render(3 * N, &finite);
    per_slide = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 6);
    acid_quiet();
    synth_note_on(S, 0, 48, 100, 0, 7);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 7);
    acid_render(4 * N, &finite);
    synth_note_on(S, 0, 60, 100, 0, 8);
    n = acid_render(3 * N, &finite);
    per_jump = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 8);
    acid_quiet();
    /* the glide trick after a short note: a slide all the same */
    synth_note_on(S, 0, 48, 100, 0, 9);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 9);
    acid_render(4 * N, &finite);
    synth_note_on(S, 0, 60, 100, 40, 10);
    n = acid_render(3 * N, &finite);
    per_glide = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 10);
    acid_quiet();
    printf("    the period 6..17 ms into C4 from C3: slid %d, after a gap %d, a glide %d samples\n", per_slide, per_jump,
           per_glide);
    check("acid: a note over a held one slides", per_slide > 185);
    check("acid: a note after a gap starts on its pitch", per_jump >= 160 && per_jump <= 178);
    check("acid: a glide (the step's trick) slides after a short note", per_glide > 185);

    /* tie: the same pitch over a held note goes on as it was; struck again (let go first) the envelope starts over,
     * the filter open again: louder than the note had become */
    synth_note_on(S, 0, 48, 100, 0, 11);
    acid_render(44100 / 4, &finite);
    steady = rms_d(acid_buf + 44100 / 4 - 1024 - 674, 674);
    synth_note_on(S, 0, 48, 100, 0, 12);
    synth_note_off(S, 0, 11);
    n = acid_render(8 * N, &finite);
    dip_tie = 0.0f;
    for (b = 0; b + 674 <= n; b += 128)                 /* (two periods of C3) */
        dip_tie = fm_fmaxf_t(dip_tie, rms_d(acid_buf + b, 674));
    synth_note_off(S, 0, 12);
    acid_quiet();
    synth_note_on(S, 0, 48, 100, 0, 13);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 13);
    synth_note_on(S, 0, 48, 100, 0, 14);
    n = acid_render(8 * N, &finite);
    dip_gap = 0.0f;
    for (b = 0; b + 674 <= n; b += 128)
        dip_gap = fm_fmaxf_t(dip_gap, rms_d(acid_buf + b, 674));
    synth_note_off(S, 0, 14);
    acid_quiet();
    printf("    the loudest 45 ms after the second note: tied %.2f, struck again %.2f of the level before\n",
           (double)(dip_tie / steady), (double)(dip_gap / steady));
    check("acid: the same pitch over a held note is a tie (no new attack)", dip_tie < 1.1f * steady &&
                                                                               dip_gap > 1.15f * steady);

    {   /* the Devilfish controls each move the sound (attack, length, low cut, the square's shaper): the difference
         * between two renders, 10 and 120, over the note's first half second, against the first's level */
        static const int PP[4] = {TP_A, TP_R, TP_KTRK, TP_X3};
        static const char *const NM[4] = {"attack", "length", "low cut", "shaper"};
        static float first[44100 / 2];
        int j, k, i, all = 1;
        for (j = 0; j < 4; j++) {
            double dd = 0.0, aa = 0.0;
            for (k = 0; k < 2; k++) {
                acid_track(0, 0);
                par[0][TP_E1] = 1;                       /* (the square: the shaper's) */
                par[0][PP[j]] = (uint8_t)(k ? 120 : 10);
                synth_init(S, par);
                synth_note_on(S, 0, 48, 100, 0, 40);
                n = acid_render(44100 / 2, &finite);
                if (!k)
                    memcpy(first, acid_buf, sizeof first);
                synth_note_off(S, 0, 40);
                acid_quiet();
            }
            for (i = 0; i < n; i++) {
                dd += (double)(acid_buf[i] - first[i]) * (double)(acid_buf[i] - first[i]);
                aa += (double)first[i] * (double)first[i];
            }
            printf("    %-8s 10 -> 120: the difference %.2f of the level\n", NM[j], sqrt(dd / (aa > 0.0 ? aa : 1.0)));
            all &= dd > 0.01 * aa;
        }
        check("acid: attack, length, low cut and shaper each change the sound", all && finite);
        reset();
        acid_track(0, 0);
    }
    {   /* the guard's lite mode (engine.c ACID_LITE_ON): no oversampling, the same note near enough, back again */
        static float full[44100 / 4];
        double dd = 0.0, aa = 0.0;
        int i, ok = 1;
        acid_track(0, 0);
        synth_init(S, par);
        synth_note_on(S, 0, 48, 100, 0, 41);
        n = acid_render(44100 / 4, &finite);
        memcpy(full, acid_buf, sizeof full);
        synth_note_off(S, 0, 41);
        acid_quiet();
        synth_init(S, par);
        synth_acid_lite(S, 1);
        synth_note_on(S, 0, 48, 100, 0, 42);
        acid_render(44100 / 8, &finite);
        synth_acid_lite(S, 0);                   /* (and back mid-note: no jump) */
        acid_render(44100 / 8, &finite);
        synth_note_off(S, 0, 42);
        acid_quiet();
        acid_track(0, 0);
        synth_init(S, par);
        synth_acid_lite(S, 1);
        synth_note_on(S, 0, 48, 100, 0, 43);
        acid_render(44100 / 4, &finite);
        synth_acid_lite(S, 0);
        for (i = 0; i < n; i++) {
            dd += (double)(acid_buf[i] - full[i]) * (double)(acid_buf[i] - full[i]);
            aa += (double)full[i] * (double)full[i];
        }
        synth_note_off(S, 0, 43);
        acid_quiet();
        ok = finite && dd > 0.0 && dd < 0.1 * aa;
        printf("    lite against full: the difference %.3f of the level\n", sqrt(dd / (aa > 0.0 ? aa : 1.0)));
        check("acid: the guard's lite mode plays the same note, cheaper, and switches back", ok);
        reset();
        acid_track(0, 0);
    }
    /* the cap: three acid tracks at once, two 303s */
    reset();
    for (t = 0; t < 3; t++)
        acid_track(t, t);
    for (t = 0; t < 3; t++) {
        synth_note_on(S, t, 48 + t, 100, 0, 20 + (uint32_t)t);
        acid_render(8 * N, &finite);
    }
    used = synth_voices_used(S);
    ok = finite;
    printf("    three acid tracks: %d voices sounding, finite %d\n", used, finite);
    acid_render(44100 / 4, &finite);
    for (t = 0; t < 3; t++)
        synth_note_off(S, t, 20 + (uint32_t)t);
    for (b = 0; b < 800 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    printf("    three acid tracks let go: quiet after %d blocks (%d sounding)\n", b, synth_voices_used(S));
    check("acid: three tracks at once play on two 303s, finite", used <= NACID && ok && finite &&
                                                                    !synth_sounding(S, 0, NVOICE));
    /* a voice that played acid plays knit after it as knit does */
    reset();
    acid_track(0, 0);
    synth_note_on(S, 0, 48, 100, 0, 30);
    acid_render(4 * N, &finite);
    synth_note_off(S, 0, 30);
    acid_quiet();
    sound_default(par[0], EG_KNIT);
    {
        float pk;
        check("a voice that played acid plays knit after it", note_test("knit after acid", 0, &pk, 1));
    }
}

static void bench(void)
{
    int e;
    double m, w, orbit_mean = 0.0;
    printf("\nbenchmark: 16 voices, lp24, instructions per sample per voice (mean / worst block)\n");
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e))
            continue;
        int t, b, finite = 1;
        uint64_t total = 0, worst = 0;
        reset();
        for (t = 0; t < NTRK; t++) {
            sound_default(par[t], e);
            par[t][TP_FTYPE] = FT_LP24;
            par[t][TP_E4] = e == EG_BELLOWS ? 8 : 100;   /* stereo where the engine has it: the dear case */
            par[t][TP_E3] = e == EG_BELLOWS ? 8 : 60;
            if (e == EG_SAMPLE) {                /* the strings, looped: every voice sounds throughout */
                par[t][TP_E1] = (uint8_t)smp_ix("strings");
                par[t][TP_E2] = 0;
                par[t][TP_E3] = 127;
                par[t][TP_E4] = SM_LOOP;
            }
            if (e == EG_SLICE) {                 /* a quarter of the break, two octaves down at 60 BPM: 4 s a voice */
                par[t][TP_E1] = SMP_BREAK;
                par[t][TP_E2] = 0;
                par[t][TP_E3] = 40;
                par[t][TP_E4] = 127;
                par[t][TP_S] = 127;
                synth_tempo(S, 60.0f);
            }
            par[t][TP_LTYPE] = LT_WAVE;
            par[t][TP_LDEST] = LD_FILTER;
            par[t][TP_LX] = 0;
        }
        for (t = 0; t < NVOICE; t++)
            synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
        for (b = 0; b < 400; b++) {
            uint64_t i0 = instr_now(), di;
            block(N, &finite);
            di = instr_now() - i0;
            if (b >= 20) {
                total += di;
                if (di > worst)
                    worst = di;
            }
        }
        if (e == EG_RAYON)
            orbit_mean = (double)total / (380.0 * N * NVOICE);
#ifdef __APPLE__
        printf("  %-10s %6.1f / %6.1f   (%d voices sounding)\n", EG_NAME[e], (double)total / (380.0 * N * NVOICE),
               (double)worst / (double)(N * NVOICE), synth_voices_used(S));
#else
        printf("  %-10s %6.3f us / sample / voice (clock)\n", EG_NAME[e],
               (double)total / (380.0 * N * NVOICE) / (double)CLOCKS_PER_SEC * 1e6);
#endif
    }
    m = bench_weft(1, &w);
    printf("  weft mono  %6.1f / %6.1f   (spread 0, saw .. pulse)\n", m, w);
    {
        double mr, wr, orbit;
        mr = bench_weft(2, &wr);
        printf("  weft reso  %6.1f / %6.1f   (spread 0, the resonant half)\n", mr, wr);
        orbit = orbit_mean;
#ifdef __APPLE__
        check("weft (mono, either half) costs about orbit's (within 1.35x)", m < orbit * 1.35 && mr < orbit * 1.35);
#else
        (void)orbit;
#endif
    }
}

/* ---- the character stage ---- */
static const char *const CT_N[NCT] = {"off", "drive", "fold", "crush", "ring", "tilt", "tape", "sampler"};
/* a held note's RMS (left, blocks 30..90) on track 0 as par[0] stands; its samples into buf when given */
static float held_rms(int note, float *buf, int *finite)
{
    int b, i;
    double e = 0.0;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, note, 100, 0, 1);
    for (b = 0; b < 90; b++) {
        block(N, finite);
        if (b < 30)
            continue;
        for (i = 0; i < N; i++)
            e += (double)L[i] * (double)L[i];
        if (buf)
            memcpy(buf + (b - 30) * N, L, sizeof L);
    }
    return (float)sqrt(e / (60.0 * N));
}
/* a plain held sound for the stage: an engine's default, the filter open, sustain full */
static void char_sound(int engine, int type, int amt, int tone, int mix)
{
    reset();
    sound_default(par[0], engine);
    par[0][TP_FTYPE] = FT_LP12;
    par[0][TP_CUT] = 127;
    par[0][TP_RES] = 0;
    par[0][TP_S] = 127;
    par[0][TP_VOLUME] = 100;
    par[0][TP_CTYPE] = CT_EF[type];
    par[0][TP_CAMT] = (uint8_t)amt;
    par[0][TP_CTONE] = (uint8_t)tone;
    par[0][TP_CMIX] = (uint8_t)mix;
}
/* the energy at hz in n samples (Goertzel), relative to the whole */
static double tone_at(const float *x, int n, double hz)
{
    double w = 2.0 * 3.14159265358979 * hz / 44100.0, c = 2.0 * cos(w), s1 = 0.0, s2 = 0.0, e = 0.0, p;
    int i;
    for (i = 0; i < n; i++) {
        double s0 = (double)x[i] * (0.5 - 0.5 * cos(2.0 * 3.14159265358979 * i / n)) + c * s1 - s2;
        s2 = s1;
        s1 = s0;
        e += (double)x[i] * (double)x[i];
    }
    p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return e > 0.0 ? p / (e * n) : 0.0;
}
static void char_tests(void)
{
    static float buf[60 * N], ref[60 * N];
    char num[16], unit[8], what[96];
    int ty, finite = 1, i, ok;
    float pk, r0, r1;
    uint8_t p[NTP];
    /* texts and tables */
    sound_default(p, EG_KNIT);
    check("character: off by default, mix 100 %", p[TP_CTYPE] == CT_OFF && p[TP_CMIX] == 127);
    check("slot 1's values: effect amount tone mix", !strcmp(tp_info(TP_CTYPE, 0)->name, "effect") &&
                                                     !strcmp(tp_info(TP_CAMT, 0)->name, "amount") &&
                                                     !strcmp(tp_info(TP_CTONE, 0)->name, "tone") &&
                                                     !strcmp(tp_info(TP_CMIX, 0)->name, "mix"));
    for (ty = 0; ty < NCT; ty++) {
        tp_text(TP_CTYPE, CT_EF[ty], EG_KNIT, num, unit);
        if (strcmp(num, CT_N[ty]))
            check("character type names", 0);
    }
    p[TP_CTYPE] = EF_RING;
    tp_text_par(TP_CTONE, 48, p, num, unit);
    check("ring: tone 48 is the ratio 1.5:1", !strcmp(num, "1.5:1"));
    p[TP_CTYPE] = EF_DRIVE;
    tp_text_par(TP_CTONE, 127, p, num, unit);
    check("drive: tone 127 is 20 kHz (open)", !strcmp(num, "20.0") && !strcmp(unit, "kHz"));
    tp_text_par(TP_CTONE, 0, p, num, unit);
    check("drive: tone 0 is a 400 Hz low-pass", !strcmp(num, "400") && !strcmp(unit, "Hz"));
    p[TP_CTYPE] = EF_TILT;
    tp_text_par(TP_CAMT, 127, p, num, unit);
    check("tilt: amount 127 is a 6 kHz pivot", !strcmp(num, "6.0") && !strcmp(unit, "kHz"));
    p[TP_LTYPE] = LT_WAVE;
    p[TP_LDEST] = LD_AMP;
    tp_text_par(TP_LX, 3, p, num, unit);
    check("the LFO's voice module, knob 4: Insert 1's amount", !strcmp(num, "insert 1"));

    /* every type, the knobs at their ends and the middle, a resonant filter and a stereo engine: finite,
     * bounded, silent after the release */
    ok = 1;
    for (ty = 1; ty < NCT; ty++) {
        int a, t, e;
        for (e = 0; e < 2; e++)
            for (a = 0; a <= 127; a += 127)
                for (t = 0; t <= 128; t += 64) {
                    reset();
                    sound_default(par[0], e ? EG_KNIT : EG_KNIT);
                    if (e)
                        par[0][TP_E4] = 100;   /* weft spread: stereo */
                    par[0][TP_RES] = 127;
                    par[0][TP_VOLUME] = 127;
                    par[0][TP_CTYPE] = CT_EF[ty];
                    par[0][TP_CAMT] = (uint8_t)a;
                    par[0][TP_CTONE] = (uint8_t)(t > 127 ? 127 : t);
                    if (!note_test("character", 0, &pk, 0)) {
                        printf("    %s amount %d tone %d: peak %.1f dBFS\n", CT_N[ty], a, t, (double)db(pk));
                        ok = 0;
                    }
                }
    }
    check("character: every type stays finite, bounded, and dies", ok);

    /* drive and fold keep the level (+-3 dB) at mid amount; and they change the sound */
    for (ty = CT_DRIVE; ty <= CT_TILT; ty++) {
        int tone = ty == CT_DRIVE ? 127 : 64;
        char_sound(EG_KNIT, CT_OFF, 64, tone, 127);
        par[0][TP_E1] = 0;                       /* a saw */
        r0 = held_rms(57, ref, &finite);
        char_sound(EG_KNIT, ty, 64, tone, 127);
        par[0][TP_E1] = 0;
        if (ty == CT_TILT)
            par[0][TP_CTONE] = 100;
        r1 = held_rms(57, buf, &finite);
        printf("    %-8s at amount 64: %+.1f dB\n", CT_N[ty], (double)(db(r1) - db(r0)));
        if (ty == CT_DRIVE || ty == CT_FOLD) {
            sprintf(what, "%s at mid amount keeps the level (+-3 dB)", CT_N[ty]);
            check(what, fabs((double)(db(r1) - db(r0))) <= 3.0);
        }
        ok = 0;
        for (i = 0; i < 60 * N; i++)
            ok |= fabs_f(buf[i] - ref[i]) > 1e-3f;
        sprintf(what, "%s changes the sound", CT_N[ty]);
        check(what, ok);
    }
    for (ty = CT_DRIVE; ty <= CT_FOLD; ty++) {   /* and at full amount, a quiet and a loud input */
        float lo0, lo1;
        char_sound(EG_KNIT, CT_OFF, 127, 127, 127);
        par[0][TP_E1] = 0;
        r0 = held_rms(57, 0, &finite);
        par[0][TP_CTYPE] = CT_EF[ty];
        r1 = held_rms(57, 0, &finite);
        char_sound(EG_KNIT, CT_OFF, 127, 127, 127);
        par[0][TP_E1] = 0;
        par[0][TP_CUT] = 40;                     /* (the filter low: a quieter input) */
        lo0 = held_rms(57, 0, &finite);
        par[0][TP_CTYPE] = CT_EF[ty];
        lo1 = held_rms(57, 0, &finite);
        printf("    %-8s at amount 127: %+.1f dB (a quiet input %+.1f dB)\n", CT_N[ty], (double)(db(r1) - db(r0)),
               (double)(db(lo1) - db(lo0)));
        sprintf(what, "%s at full amount stays within 6 dB", CT_N[ty]);
        check(what, fabs((double)(db(r1) - db(r0))) <= 6.0);
    }

    /* crush: the bits (tone 127) leave few levels; the rate (tone 0) holds samples */
    {
        int nl = 0, held = 0;
        float lv[64];
        char_sound(EG_KNIT, CT_CRUSH, 127, 127, 127);
        par[0][TP_E4] = 0;
        held_rms(57, buf, &finite);
        r0 = 0.0f;
        for (i = 0; i < 60 * N; i++)
            if (fabs_f(buf[i]) > r0)
                r0 = fabs_f(buf[i]);
        for (i = 40 * N; i < 60 * N && nl < 64; i++) {   /* (the gain ramps have settled by here) */
            int j, seen = 0;
            for (j = 0; j < nl; j++)
                seen |= fabs_f(lv[j] - buf[i]) < r0 * 0.01f;
            if (!seen)
                lv[nl++] = buf[i];
        }
        printf("    crush bits at amount 127: %d levels\n", nl);
        check("crush (bits) quantises: at most 12 levels", nl <= 12);
        char_sound(EG_KNIT, CT_CRUSH, 127, 0, 127);
        par[0][TP_E4] = 0;
        held_rms(57, buf, &finite);
        for (i = 40 * N + 1; i < 60 * N; i++)
            held += fabs_f(buf[i] - buf[i - 1]) < r0 * 1e-3f;
        printf("    crush rate at amount 127: %.0f %% of samples held\n", 100.0 * held / (20.0 * N));
        check("crush (rate) holds samples: 90 % repeat", held > 18 * N);
    }

    /* ring: a sine (orbit, bright 0) at A3 times one at 1.5 x: sidebands at 0.5 and 2.5 x, the carrier gone */
    {
        double c, lo, hi, f = 220.0;
        char_sound(EG_RAYON, CT_RING, 127, 48, 127);
        par[0][TP_E1] = 0;
        par[0][TP_E4] = 0;
        par[0][TP_FTYPE] = FT_DYNAMIC;
        held_rms(57, buf, &finite);
        c = tone_at(buf + 20 * N, 32 * N, f);
        lo = tone_at(buf + 20 * N, 32 * N, f * 0.5);
        hi = tone_at(buf + 20 * N, 32 * N, f * 2.5);
        printf("    ring x1.5 on 220 Hz: 220 Hz %.4f, 110 Hz %.4f, 550 Hz %.4f\n", c, lo, hi);
        check("ring makes sidebands (0.5 and 2.5 x) and takes the carrier", lo > c * 20.0 && hi > c * 20.0);
    }

    /* a flat tilt (tone 64) passes the voice as it is: the stage's path (filter, stage, outputs) matches the plain
     * one, mono and stereo, every filter type */
    {
        int st, ft;
        float worst = 0.0f;
        for (st = 0; st < 2; st++)
            for (ft = 0; ft < NFT; ft++) {
                char_sound(EG_KNIT, CT_OFF, 64, 64, 127);
                par[0][TP_E4] = (uint8_t)(st ? 100 : 0);
                par[0][TP_FTYPE] = (uint8_t)ft;
                par[0][TP_CUT] = 90;
                held_rms(57, ref, &finite);
                par[0][TP_CTYPE] = EF_TILT;
                held_rms(57, buf, &finite);
                for (i = 0; i < 60 * N; i++)
                    if (fabs_f(buf[i] - ref[i]) > worst)
                        worst = fabs_f(buf[i] - ref[i]);
            }
        printf("    a flat tilt against off: %g at most\n", (double)worst);
        check("a flat tilt matches off (mono, stereo, every filter)", worst < 1e-4f);
    }
    /* mix 0: a bypass, sample for sample; mix 127 is not */
    char_sound(EG_KNIT, CT_OFF, 100, 64, 127);
    held_rms(60, ref, &finite);
    char_sound(EG_KNIT, CT_FOLD, 100, 64, 0);
    held_rms(60, buf, &finite);
    check("character mix 0 is bit-identical to off", !memcmp(buf, ref, sizeof buf));
    char_sound(EG_KNIT, CT_FOLD, 100, 64, 127);
    held_rms(60, buf, &finite);
    check("character mix 100 % differs", memcmp(buf, ref, sizeof buf) != 0);

    /* a lock on the amount and the LFO on it change the sound */
    char_sound(EG_KNIT, CT_DRIVE, 0, 127, 127);
    held_rms(60, ref, &finite);
    synth_init(S, par);
    synth_lock(S, 0, TP_CAMT, 127);
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (i = 0; i < 60; i++)
        block(N, &finite);
    ok = 0;
    for (i = 0; i < N; i++)
        ok |= fabs_f(L[i] - ref[29 * N + i]) > 1e-3f;
    check("a lock on the character's amount changes the sound", ok);
    char_sound(EG_KNIT, CT_DRIVE, 0, 127, 127);
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LSPEED] = 100;
    par[0][TP_LAMT] = 127;
    par[0][TP_LDEST] = LD_AMP + LD_FREE;
    par[0][TP_LX] = 3;
    held_rms(60, buf, &finite);
    check("the LFO on the character's amount changes the sound", memcmp(buf, ref, sizeof buf) != 0);
    check("character renders stay finite", finite);
}

/* 16 voices of stack, stereo (spread up) and mono, lp24, through each character type: instructions per sample
 * per voice */
static void bench_char(void)
{
    int ty, st;
    double off = 0.0;
    for (st = 1; st >= 0; st--)
    for (ty = 0; ty < NCT; ty++) {
        if (ty == 0)
            printf("\nbenchmark: the character stage, 16 voices of stack (%s), lp24 (mean / worst block, + over off)\n",
                   st ? "stereo" : "mono");
        int t, b, finite = 1;
        uint64_t total = 0, worst = 0;
        double m;
        reset();
        for (t = 0; t < NTRK; t++) {
            sound_default(par[t], EG_KNIT);
            par[t][TP_FTYPE] = FT_LP24;
            par[t][TP_E4] = (uint8_t)(st ? 100 : 0);
            par[t][TP_CTYPE] = CT_EF[ty];
            par[t][TP_CAMT] = 90;
            par[t][TP_CTONE] = 100;
        }
        for (t = 0; t < NVOICE; t++)
            synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
        for (b = 0; b < 400; b++) {
            uint64_t i0 = instr_now(), di;
            block(N, &finite);
            di = instr_now() - i0;
            if (b >= 20) {
                total += di;
                if (di > worst)
                    worst = di;
            }
        }
        m = (double)total / (380.0 * N * NVOICE);
        if (ty == 0)
            off = m;
#ifdef __APPLE__
        printf("  %-10s %6.1f / %6.1f   %+6.1f\n", CT_N[ty], m, (double)worst / (double)(N * NVOICE), m - off);
#else
        (void)off;                                   /* (the instruction counts are macOS's: here a clock) */
        printf("  %-10s %6.3f us / sample / voice (clock)\n", CT_N[ty], m / (double)CLOCKS_PER_SEC * 1e6);
#endif
    }
}

/* a kit's character (slot 1, synth_kit_slots): on the kit's summed pair, off by default and at mix 0, every type finite */
/* knit's voices spread evenly about the centre at every count and width: a centred sound's left and right within
 * 0.5 dB (fm1-loom#15: an even count's last voice had no left partner, and leaned right) */
static void knit_balance_tests(void)
{
    static const int W[3] = {0, 64, 127};
    int worst_n = 0, worst_w = 0, finite = 1;
    float worst = 0.0f;
    for (int n = 1; n <= 7; n++)
        for (int j = 0; j < 3; j++) {
            double el = 0.0, er = 0.0;
            float d;
            char_sound(EG_KNIT, CT_OFF, 0, 64, 127);
            par[0][TP_E3] = (uint8_t)n;
            par[0][TP_E4] = (uint8_t)W[j];
            synth_init(S, par);
            synth_tempo(S, 120.0f);
            synth_note_on(S, 0, 57, 100, 0, 1);
            for (int b = 0; b < 1200; b++) {     /* (7 s: the detuned voices beat, and a second's window reads that) */
                block(N, &finite);
                if (b < 30)
                    continue;
                for (int i = 0; i < N; i++)
                    el += (double)L[i] * (double)L[i], er += (double)R[i] * (double)R[i];
            }
            d = (float)(10.0 * log10(er / el));
            if (fabs_f(d) > fabs_f(worst))
                worst = d, worst_n = n, worst_w = W[j];
        }
    printf("    knit's balance: worst %+.2f dB (right over left) at %d voices, width %d\n", (double)worst, worst_n, worst_w);
    check("knit: left and right within 0.5 dB at every voice count and width", finite && fabs_f(worst) <= 0.5f);
}
/* knit's osc 2 wave (TP_O2WAVE, its Osc 2 page): a saw at C4, osc 2 a tritone up at full level (its harmonics clear of
 * the saw's), no detune (no drift). Its
 * own saw at shape 0 is osc 1's saw to the sample ("same" is osc 1's wave: dsp_hash keeps that); the sine and the
 * triangle have no second harmonic (the saw has), the square little; a lock takes the wave over as on any knob */
static double o2_h2(int wave, int shape, int lock, float *buf, int *finite)
{
    const double f2 = 261.6256 * 1.4142136;          /* osc 2: C4 + 6 semitones */
    char_sound(EG_KNIT, CT_OFF, 0, 64, 127);
    par[0][TP_E1] = 0;
    par[0][TP_E2] = 0;
    par[0][TP_E3] = 1;
    par[0][TP_X1] = 64 + 6;
    par[0][TP_X2] = 127;
    par[0][TP_O2WAVE] = (uint8_t)wave;
    par[0][TP_O2SHAPE] = (uint8_t)shape;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    if (lock >= 0)
        synth_lock(S, 0, TP_O2WAVE, lock);
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (int b = 0; b < 60; b++) {
        block(N, finite);
        if (b >= 20)
            memcpy(buf + (b - 20) * N, L, sizeof L);
    }
    return tone_at(buf, 40 * N, 2.0 * f2) / (tone_at(buf, 40 * N, f2) + 1e-12);
}
static void knit_osc2_tests(void)
{
    static float a[40 * N], b[40 * N];
    int finite = 1, same;
    double saw = o2_h2(O2W_SAME, 0, -1, a, &finite), own, sine, tri, sq, lk;
    own = o2_h2(O2W_SAW, 0, -1, b, &finite);
    same = !memcmp(a, b, sizeof a);
    check("knit's osc 2: its own saw at shape 0 is osc 1's saw, to the sample", same && own == saw);
    tri = o2_h2(O2W_TRI, 0, -1, b, &finite);
    sq = o2_h2(O2W_SQUARE, 64, -1, b, &finite);
    lk = o2_h2(O2W_SAW, 0, O2W_SINE, a, &finite);
    sine = o2_h2(O2W_SINE, 0, -1, b, &finite);
    printf("    knit's osc 2, its second harmonic over its first: saw %.3g, square %.3g, triangle %.3g, sine %.3g, "
           "a lock to sine %.3g\n", saw, sq, tri, sine, lk);
    check("knit's osc 2: sine and triangle have no second harmonic, the square little",
          finite && saw > 0.1 && sine < saw * 0.01 && tri < saw * 0.01 && sq < saw * 0.05);
    check("knit's osc 2: a lock on its wave plays that wave", lk == sine && !memcmp(a, b, sizeof a));
    check("knit's osc 2: the wave's names and ranges", tp_info(TP_O2WAVE, EG_KNIT)->hi == NO2W - 1 &&
          !strcmp(tp_info(TP_O2WAVE, EG_KNIT)->names[O2W_TRI], "triangle") && tp_info(TP_O2SHAPE, EG_KNIT)->hi == 127);
    par[0][TP_O2WAVE] = O2W_SINE;
    check("knit's osc 2: shape is \"-\" but for saw, square and pulse", tp_info_par(TP_O2SHAPE, par[0])->hi == 0);
    par[0][TP_O2WAVE] = O2W_PULSE;
    check("knit's osc 2: shape counts for pulse", tp_info_par(TP_O2SHAPE, par[0])->hi == 127);
}
/* knit's Mod page (TP_KSYNC .. TP_KSUB): a saw at C4, osc 2 a tritone up (its harmonics clear of the saw's). Synced,
 * osc 2 starts again with each of osc 1's cycles: the sound repeats at C4, the tritone's own tone gone. Sweep and cross
 * change the sound and stay finite and bounded; the low square's energy sits two octaves down, the square's one. The
 * names and ranges; the LFO's random shape */
static void mod_render(int sync, int sweep, int cross, int sub, int o2lvl, float *buf, int *finite, float *peak)
{
    char_sound(EG_KNIT, CT_OFF, 0, 64, 127);
    par[0][TP_E1] = 0;
    par[0][TP_E2] = 0;
    par[0][TP_E3] = 1;
    par[0][TP_X1] = 64 + 6;
    par[0][TP_X2] = (uint8_t)o2lvl;
    par[0][TP_X3] = sub >= 0 ? 127 : 0;
    par[0][TP_FA] = 0;
    par[0][TP_FD] = 90;
    par[0][TP_FS] = 0;
    par[0][TP_KSYNC] = (uint8_t)sync;
    par[0][TP_KSWEEP] = (uint8_t)sweep;
    par[0][TP_KCROSS] = (uint8_t)cross;
    par[0][TP_KSUB] = (uint8_t)(sub >= 0 ? sub : 0);
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 60, 100, 0, 1);
    *peak = 0.0f;
    for (int b = 0; b < 60; b++) {
        block(N, finite);
        for (int i = 0; i < N; i++)
            if (fabs_f(L[i]) > *peak)
                *peak = fabs_f(L[i]);
        if (b >= 20)
            memcpy(buf + (b - 20) * N, L, sizeof L);
    }
}
static void knit_mod_tests(void)
{
    static float a[40 * N], b[40 * N];
    const double f1 = 261.6256, f2 = f1 * 1.4142136;
    int finite = 1;
    float pk, worst = 0.0f;
    double free2, sync2, syncf, lo, sq, lo1;
    mod_render(0, 0, 0, -1, 127, a, &finite, &pk);
    free2 = tone_at(a, 40 * N, f2);
    mod_render(1, 0, 0, -1, 127, b, &finite, &pk);
    sync2 = tone_at(b, 40 * N, f2);
    syncf = tone_at(b, 40 * N, f1);
    printf("    knit's sync: the tritone's energy free %.3g, synced %.3g (C4's synced %.3g)\n", free2, sync2, syncf);
    check("knit's sync: osc 2 repeats with osc 1 (its own tone gone, C4 there)", finite && sync2 < free2 * 0.05 &&
          syncf > sync2 * 20.0);
    mod_render(1, 24, 0, -1, 127, a, &finite, &pk);
    worst = pk > worst ? pk : worst;
    check("knit's sweep: the sound moves, finite", finite && memcmp(a, b, sizeof a) != 0);
    mod_render(0, 0, 100, -1, 0, a, &finite, &pk);
    worst = pk > worst ? pk : worst;
    mod_render(0, 0, 0, -1, 0, b, &finite, &pk);
    check("knit's cross: a silent osc 2 moves osc 1 (FM), finite", finite && memcmp(a, b, sizeof a) != 0);
    mod_render(1, 48, 127, KS_LOW_PULSE, 127, a, &finite, &pk);
    worst = pk > worst ? pk : worst;
    printf("    knit's Mod page, the loudest peak: %.2f\n", (double)worst);
    check("knit's Mod page at its extremes: finite, no peak past 2", finite && worst < 2.0f);
    mod_render(0, 0, 0, KS_LOW_SQUARE, 0, a, &finite, &pk);
    lo = tone_at(a, 40 * N, f1 / 4.0);
    lo1 = tone_at(a, 40 * N, f1 / 2.0);
    mod_render(0, 0, 0, KS_SQUARE, 0, b, &finite, &pk);
    sq = tone_at(b, 40 * N, f1 / 2.0);
    printf("    knit's sub: low square at C2 %.3g (C3 %.3g), square at C3 %.3g\n", lo, lo1, sq);
    check("knit's sub: the low square two octaves down, the square one", finite && lo > lo1 * 10.0 && sq > 0.05);
    check("knit's Mod page: names and ranges", tp_info(TP_KSYNC, EG_KNIT)->hi == 1 &&
          tp_info(TP_KSWEEP, EG_KNIT)->hi == KSWEEP_MAX && tp_info(TP_KCROSS, EG_KNIT)->hi == 127 &&
          tp_info(TP_KSUB, EG_KNIT)->hi == NKS - 1 && !strcmp(tp_info(TP_KSUB, EG_KNIT)->names[KS_LOW_PULSE], "low pulse"));
    sound_default(par[0], EG_KNIT);
    par[0][TP_LTYPE] = LT_WAVE;
    check("the LFO's wave has a fifth shape, random", tp_info_par(TP_LX2, par[0])->hi == 4 &&
          !strcmp(tp_info_par(TP_LX2, par[0])->names[4], "random"));
}
/* rayon's Ops page (TP_ROPS .. TP_RFB): each mode sounds, changes the pair's sound, stays finite and bounded; off is
 * the pair as it was (dsp_hash) */
static void ops_render(int ro, int ratio, int depth, int fb, int bright, float *buf, int *finite, float *peak)
{
    char_sound(EG_RAYON, CT_OFF, 0, 64, 127);
    par[0][TP_E1] = (uint8_t)bright;
    par[0][TP_E4] = 0;
    par[0][TP_ROPS] = (uint8_t)ro;
    par[0][TP_RRATIO] = (uint8_t)ratio;
    par[0][TP_RDEPTH] = (uint8_t)depth;
    par[0][TP_RFB] = (uint8_t)fb;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 60, 100, 0, 1);
    *peak = 0.0f;
    for (int b = 0; b < 60; b++) {
        block(N, finite);
        for (int i = 0; i < N; i++)
            if (fabs_f(L[i]) > *peak)
                *peak = fabs_f(L[i]);
        if (b >= 20)
            memcpy(buf + (b - 20) * N, L, sizeof L);
    }
}
static void rayon_ops_tests(void)
{
    static float a[40 * N], b[40 * N];
    int finite = 1, differ = 1;
    float pk, worst = 0.0f;
    ops_render(RO_OFF, 1, 0, 0, 60, a, &finite, &pk);
    for (int ro = RO_STACK; ro < NRO; ro++) {
        ops_render(ro, 6, 127, 127, 60, b, &finite, &pk);
        worst = pk > worst ? pk : worst;
        differ &= memcmp(a, b, sizeof a) != 0;
    }
    printf("    rayon's ops 3 and 4, the loudest peak (each mode at full): %.2f\n", (double)worst);
    check("rayon's ops 3 and 4: stack and layer each change the pair's sound, finite, no peak past 2",
          finite && differ && worst < 2.0f);
    {
        char num[12], unit[6];
        tp_text(TP_RRATIO, 6, EG_RAYON, num, unit);
        check("rayon's Ops page: names, ranges, the ratio shown as 3.5:1", !strcmp(num, "3.5:1") &&
              tp_info(TP_ROPS, EG_RAYON)->hi == NRO - 1 && !strcmp(tp_info(TP_ROPS, EG_RAYON)->names[RO_LAYER], "layer") &&
              tp_info(TP_RRATIO, EG_RAYON)->hi == RO_NRATIO - 1);
        tp_text(TP_RRATIO, 18, EG_RAYON, num, unit);
        check("rayon's Ops page: an inharmonic ratio with two decimals (1.41:1)", !strcmp(num, "1.41:1"));
    }
}
/* knit's analog (TP_KANALOG): at its top the same note twice is two notes (the spread), the sound changes, stays finite
 * and bounded; at 0 knit is as it was (dsp_hash) */
static void analog_note(float *buf, int *finite, float *peak)   /* a C4 in the synth as it is, then its release */
{
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (int b = 0; b < 60; b++) {
        block(N, finite);
        for (int i = 0; i < N; i++)
            if (fabs_f(L[i]) > *peak)
                *peak = fabs_f(L[i]);
        if (b >= 20)
            memcpy(buf + (b - 20) * N, L, sizeof L);
    }
    synth_note_off(S, 0, 1);
    for (int b = 0; b < 200; b++)
        block(N, finite);
}
static void knit_analog_tests(void)
{
    static float a[40 * N], b[40 * N], c[40 * N];
    int finite = 1;
    float pk = 0.0f;
    char_sound(EG_KNIT, CT_OFF, 0, 64, 127);
    par[0][TP_E3] = 3;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    analog_note(a, &finite, &pk);
    par[0][TP_KANALOG] = 127;
    analog_note(b, &finite, &pk);
    analog_note(c, &finite, &pk);
    printf("    knit's analog at its top: the loudest peak %.2f\n", (double)pk);
    check("knit's analog: the sound changes, the same note twice is two notes, finite, no peak past 2",
          finite && memcmp(a, b, sizeof a) != 0 && memcmp(b, c, sizeof b) != 0 && pk < 2.0f);
    check("knit's analog: its name and range", tp_info(TP_KANALOG, EG_KNIT)->hi == 127 &&
          !strcmp(tp_info(TP_KANALOG, EG_KNIT)->name, "analog"));
}
/* tulle (EG_TULLE): grains of the strings sample sound, finite and bounded; wide, its left and right differ; frozen
 * (scan 0) and scanning differ; at most CN_SLOTS of its voices at once (cane's slots, its own) */
static void tl_note(int scan, int width, int notes, float *l, float *r, int *finite, float *peak)
{
    char_sound(EG_TULLE, CT_OFF, 0, 64, 127);
    par[0][TP_E1] = (uint8_t)smp_ix("strings");
    par[0][TP_E4] = (uint8_t)scan;
    par[0][TP_X4] = (uint8_t)width;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    for (int k = 0; k < notes; k++)
        synth_note_on(S, 0, 60 + 3 * k, 100, 0, (uint32_t)(1 + k));
    *peak = 0.0f;
    for (int b = 0; b < 80; b++) {
        block(N, finite);
        for (int i = 0; i < N; i++) {
            float a = fabs_f(L[i]) > fabs_f(R[i]) ? fabs_f(L[i]) : fabs_f(R[i]);
            *peak = a > *peak ? a : *peak;
        }
        if (b >= 40) {
            memcpy(l + (b - 40) * N, L, sizeof L);
            memcpy(r + (b - 40) * N, R, sizeof R);
        }
    }
}
static void tulle_tests(void)
{
    static float l[40 * N], r[40 * N], l2[40 * N], r2[40 * N];
    int finite = 1, used;
    float pk, pk2;
    double e = 0.0;
    tl_note(0, 127, 1, l, r, &finite, &pk);
    for (int i = 0; i < 40 * N; i++)
        e += (double)l[i] * (double)l[i];
    tl_note(80, 127, 1, l2, r2, &finite, &pk2);
    printf("    tulle: a note's peak %.2f (frozen), %.2f (scanning)\n", (double)pk, (double)pk2);
    check("tulle: its grains sound, finite, no peak past 1.5", finite && e > 1e-3 && pk < 1.5f && pk2 < 1.5f);
    check("tulle: wide, its left and right differ; frozen and scanning differ",
          memcmp(l, r, sizeof l) != 0 && memcmp(l, l2, sizeof l) != 0);
    tl_note(0, 0, 6, l, r, &finite, &pk);
    used = synth_voices_used(S);
    printf("    tulle: six notes held, %d voices sounding\n", used);
    check("tulle: at most four of its voices at once (its slots)", finite && used <= CN_SLOTS && used >= 1);
    {   /* one note alone, long grains, dense: a cloud from the whole pool */
        int32_t gp[TL_POOL];
        uint8_t gl[TL_POOL];
        int most = 0;
        char_sound(EG_TULLE, CT_OFF, 0, 64, 127);
        par[0][TP_E1] = (uint8_t)smp_ix("strings");
        par[0][TP_X1] = 127;                         /* (size, density at their top, spray too) */
        par[0][TP_X2] = 127;
        par[0][TP_E3] = 127;
        synth_init(S, par);
        synth_tempo(S, 120.0f);
        synth_note_on(S, 0, 60, 100, 0, 1);
        for (int b = 0; b < 120; b++) {
            int n;
            block(N, &finite);
            n = synth_tulle_grains(S, 0, gp, gl, TL_POOL);
            most = n > most ? n : most;
        }
        printf("    tulle: one dense note, at most %d grains at once\n", most);
        check("tulle: one dense note makes a cloud from its own range of the pool (more than four, at most eight), finite",
              finite && most > 4 && most <= TL_VOICE_MAX);
    }
    {   /* the Grain page: reverse and shape change the sound; finite */
        static float l3[40 * N], r3[40 * N], l4[40 * N], r4[40 * N];
        float pk3, pk4;
        int fin = 1;
        tl_note(0, 127, 1, l, r, &fin, &pk);
        par[0][TP_KSWEEP] = 127;                     /* (every grain backwards) */
        synth_init(S, par);
        synth_tempo(S, 120.0f);
        synth_note_on(S, 0, 60, 100, 0, 1);
        for (int b = 0; b < 80; b++) {
            block(N, &fin);
            if (b >= 40)
                memcpy(l3 + (b - 40) * N, L, sizeof L), memcpy(r3 + (b - 40) * N, R, sizeof R);
        }
        par[0][TP_KSWEEP] = 0;
        par[0][TP_KSYNC] = 127;                      /* (a pluck's window) */
        synth_init(S, par);
        synth_tempo(S, 120.0f);
        synth_note_on(S, 0, 60, 100, 0, 1);
        pk4 = 0.0f;
        for (int b = 0; b < 80; b++) {
            block(N, &fin);
            for (int i = 0; i < N; i++)
                pk4 = fabs_f(L[i]) > pk4 ? fabs_f(L[i]) : pk4;
            if (b >= 40)
                memcpy(l4 + (b - 40) * N, L, sizeof L), memcpy(r4 + (b - 40) * N, R, sizeof R);
        }
        pk3 = pk;
        check("tulle: reverse and shape each change the sound, finite, bounded",
              fin && memcmp(l3, l, sizeof l3) != 0 && memcmp(l4, l, sizeof l4) != 0 && pk3 < 1.5f && pk4 < 1.5f);
        check("tulle: its Grain page's names (shape, reverse) on a tulle track, knit's Mod page's elsewhere",
              !strcmp(tp_info(TP_KSYNC, EG_TULLE)->name, "shape") && !strcmp(tp_info(TP_KSWEEP, EG_TULLE)->name, "reverse") &&
              tp_info(TP_KSYNC, EG_TULLE)->hi == 127 && !strcmp(tp_info(TP_KSYNC, EG_KNIT)->name, "sync"));
        par[0][TP_KSYNC] = 0;
        (void)r3; (void)r4;
    }
    check("tulle: its pages' names (the playhead's, the grains')", !strcmp(tp_info(TP_E3, EG_TULLE)->name, "spray") &&
          !strcmp(tp_info(TP_E4, EG_TULLE)->name, "scan") && !strcmp(tp_info(TP_X1, EG_TULLE)->name, "size") &&
          !strcmp(tp_info(TP_X2, EG_TULLE)->name, "density") && !strcmp(tp_info(TP_X4, EG_TULLE)->name, "width"));
}
/* lace (EG_LACE): a note of each material with each exciter, finite and bounded; the mallet's rings down, the bow and the
 * noise hold; spread makes its left and right differ; at most CN_SLOTS of its voices at once (its own slots) */
static float ln_rms(int engine, int e1, int x1, int x3, int blocks, float *late, float *peak, int *finite, float *l, float *r)
{
    double e = 0.0, el = 0.0;
    char_sound(engine, CT_OFF, 0, 64, 127);
    par[0][TP_E1] = (uint8_t)e1;
    par[0][TP_X1] = (uint8_t)x1;
    par[0][TP_X3] = (uint8_t)x3;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 60, 100, 0, 1);
    *peak = 0.0f;
    for (int b = 0; b < blocks; b++) {
        block(N, finite);
        for (int i = 0; i < N; i++) {
            float a = fabs_f(L[i]) > fabs_f(R[i]) ? fabs_f(L[i]) : fabs_f(R[i]);
            *peak = a > *peak ? a : *peak;
            if (b < 20)
                e += (double)L[i] * (double)L[i];
            else if (b >= blocks - 20)
                el += (double)L[i] * (double)L[i];
        }
        if (l && b < 20)
            memcpy(l + b * N, L, sizeof L), memcpy(r + b * N, R, sizeof R);
    }
    *late = (float)el;
    return (float)e;
}
/* the preset table (each engine's template and each preset's differences: tools/gen_presets.py) decodes to every
 * preset's fields whole (gen_presets.py --full) */
#include "presets_full.h"
static void preset_table_tests(void)
{
    const uint16_t *X = PS_X;
    int bad = 0;
    _Static_assert(sizeof PRESET_FULL / sizeof PRESET_FULL[0] > 0, "presets_full.h");
    for (int k = 0; k < NPRESETS; k++) {
        uint8_t p[NTP];
        memset(p, 0xEE, sizeof p);
        preset_sound(p, &PRESETS[k]);
        for (int i = 0; i < PS_N; i++)
            if (p[i < NTP_SOUND ? i : X[i - NTP_SOUND]] != PRESET_FULL[k][i]) {
                if (bad++ < 4)
                    printf("    preset %s: field %d is %d, wants %d\n", PRESETS[k].name, i,
                           p[i < NTP_SOUND ? i : X[i - NTP_SOUND]], PRESET_FULL[k][i]);
            }
        if (p[TP_ENGINE] != PRESETS[k].engine)
            bad++;
    }
    check("the preset table decodes to every preset's fields whole (its engine too)", !bad &&
          (int)(sizeof PRESET_FULL / sizeof PRESET_FULL[0]) == NPRESETS);
}
/* a track's character on its bus, split across the cores (synth_split on): a driven chord's voices in two ranges (as
 * the two cores take them), each into its own pair, then synth_bus_join, sound as the bus on one core within rounding;
 * the first range's own buffers get none of it (its share went to its pair) */
static void bus_split_tests(void)
{
    static float a[40 * N], la[N], ra[N], sa1[N], sa2[N];
    int finite = 1, ok = 1, quiet = 1;
    float top = 0.0f, err = 0.0f;
    for (int pass = 0; pass < 2; pass++) {
        reset();
        par[0][TP_CTYPE] = EF_DRIVE;
        par[0][TP_CAMT] = 110;
        par[0][TP_CMIX] = 127;
        par[0][TP_E3] = 3;                       /* (three saws a voice: some cost) */
        synth_split(S, pass);
        for (int k = 0; k < 4; k++)
            synth_note_on(S, 0, 55 + 4 * k, 100, 0, (uint32_t)(1 + k));
        for (int b = 0; b < 40; b++) {
            if (!pass) {
                block(N, &finite);
                memcpy(a + b * N, L, sizeof L);
                continue;
            }
            memset(L, 0, sizeof L), memset(R, 0, sizeof R), memset(S1, 0, sizeof S1), memset(S2, 0, sizeof S2);
            memset(la, 0, sizeof la), memset(ra, 0, sizeof ra), memset(sa1, 0, sizeof sa1), memset(sa2, 0, sizeof sa2);
            synth_prepare(S, N);
            synth_render(S, 0, 2, la, ra, sa1, sa2, N);          /* (the second core's: two voices) */
            for (int i = 0; i < N; i++)
                quiet &= la[i] == 0.0f && ra[i] == 0.0f;
            synth_render(S, 2, NVOICE, L, R, S1, S2, N);
            synth_bus_join(S, L, R, S1, S2, N);
            for (int i = 0; i < N; i++) {
                float d = fabs_f(L[i] - a[b * N + i]);
                err = d > err ? d : err;
                top = fabs_f(a[b * N + i]) > top ? fabs_f(a[b * N + i]) : top;
                finite &= finite_f(L[i]);
            }
        }
    }
    synth_split(S, 0);
    ok = finite && top > 0.01f && err < 1e-4f * (top > 1.0f ? top : 1.0f);
    printf("    bus split: largest %.3f, the difference %.2g\n", (double)top, (double)err);
    check("a driven chord split across the cores sounds as on one (within rounding); its share in its pairs", ok && quiet);
}
/* the slots (the one effects list): slot 2's tremolo at full depth swings the track's level; at pan 127 its sides
 * swing opposite (an auto-pan); off, the track sounds as it did */
static void slot_set(int t, int q, int ef)          /* slot q of track t: an effect at its knobs' defaults, wet */
{
    par[t][TP_SLOT[q][SL_EF]] = (uint8_t)ef;
    for (int j = SL_K1; j < SL_N; j++)
        if (j != SL_MIX)
            par[t][TP_SLOT[q][j]] = tp_info_par(TP_SLOT[q][j], par[t])->def;
    par[t][TP_SLOT[q][SL_MIX]] = 127;
}
static void insert_tests(void)
{
    float lo[2] = {1e9f, 1e9f}, hi[2] = {0.0f, 0.0f}, corr = 0.0f;
    int finite = 1;
    for (int pass = 1; pass < 3; pass++) {
        double el = 0.0, er = 0.0;
        int acc = 0;
        reset();
        par[0][TP_A] = 0;
        par[0][TP_S] = 127;
        par[0][TP_ITYPE] = (uint8_t)(pass ? EF_TREMOLO : EF_OFF);
        par[0][TP_I1] = 3;                       /* (1/4: 2 Hz at 120) */
        par[0][TP_I2] = 127;
        par[0][TP_I3] = (uint8_t)(pass == 2 ? 127 : 0);
        synth_note_on(S, 0, 60, 100, 0, 1);
        for (int b = 0; b < 60; b++) {
            block(N, &finite);
            for (int i = 0; i < N; i++)
                el += (double)L[i] * (double)L[i], er += (double)R[i] * (double)R[i];
            if (++acc == 2) {                    /* (two blocks: 11.6 ms) */
                float rl = (float)sqrt(el / (2.0 * N)), rr = (float)sqrt(er / (2.0 * N));
                if (b > 10 && pass) {
                    lo[pass - 1] = rl < lo[pass - 1] ? rl : lo[pass - 1];
                    hi[pass - 1] = rl > hi[pass - 1] ? rl : hi[pass - 1];
                    if (pass == 2)
                        corr += (rl - rr) * (rl - rr);
                }
                el = er = 0.0;
                acc = 0;
            }
        }
        synth_note_off(S, 0, 1);
    }
    printf("    tremolo: level %.3f .. %.3f; auto-pan %.3f .. %.3f, sides apart %.3f\n", (double)lo[0], (double)hi[0],
           (double)lo[1], (double)hi[1], (double)corr);
    check("insert tremolo: full depth swings the level; pan at the top swings the sides apart",
          finite && lo[0] < hi[0] * 0.2f && lo[1] < hi[1] * 0.5f && corr > 0.0f);
    {   /* every effect of the catalog in either slot at its knobs' defaults on a chord: it sounds, finite, under 2, not
         * as off (the delay and the reverb too: their memory from the one pool; the delay wet: silent till its echo) */
        static float off[30 * N], flat[30 * N];   /* (off; a flat tilt: on the bus, the bus's gain gliding in) */
        int ok = 1;
        for (int q = 0; q < 2; q++)
            for (int ty = 0; ty < NEF; ty++) {
                float pk = 0.0f;
                double e = 0.0, d = 0.0, dd = 0.0;
                reset();
                slot_set(0, q, ty);
                synth_init(S, par);
                synth_tempo(S, 120.0f);
                for (int k = 0; k < 3; k++)
                    synth_note_on(S, 0, 55 + 4 * k, 100, 0, (uint32_t)(1 + k));
                for (int b = 0; b < 30; b++) {
                    float p = block(N, &finite);
                    pk = p > pk ? p : pk;
                    for (int i = 0; i < N; i++) {
                        e += (double)L[i] * (double)L[i];
                        if (ty)
                            d += (double)(L[i] - off[b * N + i]) * (double)(L[i] - off[b * N + i]);
                        else
                            off[b * N + i] = L[i];
                        if (ty == EF_TILT)
                            flat[b * N + i] = L[i];
                        else if (ty > EF_TILT)
                            dd += (double)(L[i] - flat[b * N + i]) * (double)(L[i] - flat[b * N + i]);
                    }
                }
                printf("    slot %d %s: peak %.2f, level %.1f dB, from off %.1f dB%s\n", q + 1, EFX[ty].name, (double)pk,
                       10.0 * log10(e / (30.0 * N) + 1e-20), 10.0 * log10(d / (e + 1e-20) + 1e-20),
                       slot_room(S, 0, q) ? "" : " (no memory)");
                if (ty == EF_DELAY)              /* (wet: its first echo comes after these blocks, below) */
                    e = d = 1.0;
                if (!(pk < 2.0f && e > 1e-3))
                    ok = 0;
                if ((ty && !(d > e * 1e-3)) || !slot_room(S, 0, q))
                    ok = 0;
                (void)dd;
            }
        check("every effect in either slot sounds, finite, under 2, and changes the sound (the delay and the reverb "
              "too)", ok && finite);
    }
    {   /* an effect alone sounds the same in slot 1 or slot 2 (ring and tape on the voices in either; the rest on the
         * bus), sample for sample; the two slots in order (rat then tremolo is not tremolo then rat) */
        static float a[30 * N];
        static const uint8_t EF[6] = {EF_DRIVE, EF_RING, EF_TAPE, EF_JUNO, EF_PHASER, EF_RUMBLE};
        int same = 1, differ = 0;
        for (int k = 0; k < 7; k++)
            for (int q = 0; q < 2; q++) {
                reset();
                if (k < 6) {
                    slot_set(0, q, EF[k]);
                    par[0][TP_SLOT[q][SL_K1]] = 100;
                    par[0][TP_SLOT[q][SL_MIX]] = 100;
                } else {                         /* (rat into tremolo, then the other way) */
                    slot_set(0, q, EF_RAT);
                    slot_set(0, !q, EF_TREMOLO);
                    par[0][TP_SLOT[!q][SL_K2]] = 127;
                }
                synth_init(S, par);
                synth_tempo(S, 120.0f);
                for (int n = 0; n < 2; n++)
                    synth_note_on(S, 0, 48 + 7 * n, 100, 0, (uint32_t)(1 + n));
                for (int b = 0; b < 30; b++) {
                    block(N, &finite);
                    for (int i = 0; i < N; i++) {
                        if (!q)
                            a[b * N + i] = L[i];
                        else if (k < 6)
                            same &= a[b * N + i] == L[i];
                        else
                            differ |= a[b * N + i] != L[i];
                    }
                }
            }
        check("an effect alone sounds the same in either slot; two in their order", same && differ && finite);
    }
    {   /* a chorus in a slot keeps its lows (a send's wet loses them: at full mix a slot's was thin): a low note's 55 Hz
         * at full mix within 6 dB of the dry's */
        static float a[60 * N];
        double lo[2];
        for (int pass = 0; pass < 2; pass++) {
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_FTYPE] = FT_LP12;
            par[0][TP_CUT] = 40;
            par[0][TP_S] = 127;
            if (pass)
                slot_set(0, 1, EF_CHORUS);
            synth_init(S, par);
            synth_tempo(S, 120.0f);
            synth_note_on(S, 0, 33, 110, 0, 1);
            for (int b = 0; b < 90; b++) {
                block(N, &finite);
                if (b >= 30)
                    memcpy(a + (b - 30) * N, L, sizeof L);
            }
            lo[pass] = tone_at(a, 60 * N, 55.0);
        }
        printf("    chorus in a slot, wet: its 55 Hz %.1f dB from the dry's\n", 10.0 * log10(lo[1] / (lo[0] + 1e-30) + 1e-30));
        check("a chorus in a slot keeps its lows", finite && lo[1] > lo[0] * 0.25);
    }
    {   /* a delay in a slot: its memory from the pool, its echo on the beat after the note has ended (the bus rings on:
         * slot_awake); a reverb in a slot rings on too. The pool: beside the default sends (FX I's delay, FX II's lush:
         * 50 of its blocks), six rumbles and a delay (at its time's size); the sends gone, all; the sends' mask over
         * them: they keep theirs */
        float late = 0.0f;
        int ended = 0, room = 0;
        for (int q = 0; q < 2; q++) {
            float before = 0.0f, echo = 0.0f;
            reset();
            par[0][TP_A] = 0;
            par[0][TP_D] = 20;
            par[0][TP_S] = 0;
            par[0][TP_R] = 5;
            slot_set(0, 1, q ? EF_REVERB : EF_DELAY);
            par[0][TP_SLOT[1][SL_MIX]] = 64;
            synth_init(S, par);
            synth_tempo(S, 120.0f);
            for (int b = 0; b * N < 4410; b++)   /* (0.1 s: its memory cleared, a slice a block) */
                block(N, &finite);
            synth_note_on(S, 0, 60, 110, 0, 1);
            for (int b = 0; b * N < 2 * 44100; b++) {
                block(N, &finite);
                if (b == 4)
                    synth_note_off(S, 0, 1);
                for (int i2 = 0; i2 < (int)N; i2++) {
                    int at = b * (int)N + i2;            /* (1/8 at 120 BPM: 11025 samples) */
                    float v = L[i2] * L[i2];
                    if (at >= 8000 && at < 10500)
                        before += v;
                    else if (at >= 11025 && at < 13500)
                        echo += v;
                }
            }
            printf("    %s in a slot, the note ended: %.1f dB before 1/8, %.1f dB at it\n", q ? "reverb" : "delay",
                   10.0 * log10((double)before + 1e-20), 10.0 * log10((double)echo + 1e-20));
            check(q ? "a reverb in a slot: its memory, its tail after the note" : "a delay in a slot: its memory, its "
                  "echo on the beat after the note", slot_room(S, 0, 1) && finite &&
                  (q ? echo > 1e-6f : echo > before * 30.0f && echo > 1e-4f));
        }
        {   /* rumble: a short low note, then its tail after the voice has ended: low (few zero crossings) */
            int zc = 0, nn = 0;
            float prev = 0.0f;
            late = 0.0f, ended = 0;
            reset();
            par[0][TP_A] = 0;
            par[0][TP_D] = 30;
            par[0][TP_S] = 0;
            par[0][TP_R] = 10;
            slot_set(0, 1, EF_RUMBLE);
            par[0][TP_S2MIX] = 70;
            synth_init(S, par);
            synth_tempo(S, 120.0f);
            synth_note_on(S, 0, 36, 120, 0, 1);
            block(N, &finite);
            synth_note_off(S, 0, 1);
            for (int b = 0; b < 200; b++) {
                float pk = block(N, &finite);
                if (!synth_sounding(S, 0, NVOICE) && !ended)
                    ended = b;
                if (ended && b > ended + 20 && b < ended + 120) {
                    late = pk > late ? pk : late;
                    for (int i = 0; i < N; i++, nn++) {
                        zc += (L[i] > 0.0f) != (prev > 0.0f);
                        prev = L[i];
                    }
                }
            }
            printf("    rumble: its tail up to %.3f, %.0f zero crossings a second\n", (double)late,
                   nn ? (double)zc * 44100.0 / (double)nn : 0.0);
            check("rumble: a low tail goes on after the note's voice has ended",
                  ended > 0 && late > 0.002f && late < 2.0f && nn && zc * 44100 / nn < 1000 && finite);
        }
        {   /* rumble on a kick every beat at 120 (a short low note): between the kicks (0.25 .. 0.45 s on) the rumble
             * is there, under the kick (the producers' balance: a 909 kick's about 5 dB under, a dark one's more); on
             * the hit (its first 20 ms) the duck keeps it out */
            static float buf[86 * N * 2];
            double ehit = 0.0, egap = 0.0, ehit0 = 0.0;
            reset();
            par[0][TP_A] = 0;
            par[0][TP_D] = 40;
            par[0][TP_S] = 0;
            par[0][TP_R] = 10;
            slot_set(0, 1, EF_RUMBLE);
            par[0][TP_S2MIX] = 70;
            for (int pass = 0; pass < 2; pass++) {
                double eh = 0.0, eg = 0.0;
                par[0][TP_ITYPE] = (uint8_t)(pass ? EF_RUMBLE : EF_OFF);
                synth_init(S, par);
                synth_tempo(S, 120.0f);
                for (int beat = 0; beat < 8; beat++) {
                    synth_note_on(S, 0, 36, 120, 0, (uint32_t)(beat + 1));
                    for (int b = 0; b < 86; b++) {   /* (86 blocks of 256: 0.4993 s) */
                        block(N, &finite);
                        if (b == 3)
                            synth_note_off(S, 0, (uint32_t)(beat + 1));
                        for (int i2 = 0; i2 < N; i2++)
                            buf[b * N + i2] = L[i2];
                    }
                    if (beat >= 3)
                        for (int i2 = 0; i2 < 86 * N; i2++) {
                            float tt = (float)i2 / 44100.0f;
                            if (tt < 0.02f)
                                eh += (double)buf[i2] * (double)buf[i2];
                            else if (tt > 0.25f && tt < 0.45f)
                                eg += (double)buf[i2] * (double)buf[i2];
                        }
                }
                if (pass)
                    ehit = eh, egap = eg;
                else
                    ehit0 = eh;
            }
            {
                double hit = 10.0 * log10(ehit / (5.0 * 0.02 * 44100.0) + 1e-20),
                       gap = 10.0 * log10(egap / (5.0 * 0.2 * 44100.0) + 1e-20),
                       hit0 = 10.0 * log10(ehit0 / (5.0 * 0.02 * 44100.0) + 1e-20);
                printf("    rumble on a kick: the hit %.1f dB (dry %.1f), between the kicks %.1f dB\n", hit, hit0, gap);
                check("rumble: between the kicks it stands within 18 dB of the hit, the hit itself as dry",
                      finite && gap > hit - 18.0 && fabs(hit - hit0) < 1.5);
            }
        }
        {   /* rumble's decay at 0 gates it: one kick at 120, the tail 0.6 .. 1 s on at least 30 dB under the default's
             * (the lines alone rang ~0.6 s past the kick at any decay) */
            double e[2] = {0.0, 0.0};
            for (int pass = 0; pass < 2; pass++) {
                reset();
                par[0][TP_A] = 0;
                par[0][TP_D] = 40;
                par[0][TP_S] = 0;
                par[0][TP_R] = 10;
                slot_set(0, 1, EF_RUMBLE);
                par[0][TP_S2MIX] = 70;
                if (pass)
                    par[0][TP_I1] = 0;
                synth_init(S, par);
                synth_tempo(S, 120.0f);
                synth_note_on(S, 0, 36, 120, 0, 1);
                for (int b = 0; b < 180; b++) {     /* (172 blocks: 1 s) */
                    block(N, &finite);
                    if (b == 3)
                        synth_note_off(S, 0, 1);
                    if (b >= 103 && b < 172)
                        for (int i2 = 0; i2 < N; i2++)
                            e[pass] += (double)L[i2] * (double)L[i2];
                }
            }
            printf("    rumble's tail 0.6 .. 1 s: default %.1f dB, decay 0 %.1f dB\n", 10.0 * log10(e[0] + 1e-20),
                   10.0 * log10(e[1] + 1e-20));
            check("rumble: decay 0 gates its tail (30 dB under the default's by 0.6 s)", finite && e[1] < e[0] * 1e-3);
        }
        {
            int got = 0, kept, again;
            reset();
            for (int t = 0; t < 6; t++)
                slot_set(t, 1, EF_RUMBLE);
            slot_set(6, 0, EF_DELAY);
            efx_send_used = (efx_mask_t){{0}};
            efx_mark(&efx_send_used, 0, 50);     /* (the default sends) */
            synth_init(S, par);
            block(N, &finite);
            for (int t = 0; t < 6; t++)
                got += slot_room(S, t, 1);
            room = got * 10 + slot_room(S, 6, 0);
            efx_send_used = (efx_mask_t){{0}};
            block(N, &finite);
            got = 0;
            for (int t = 0; t < 6; t++)
                got += slot_room(S, t, 1);
            room = room * 100 + got * 10 + slot_room(S, 6, 0);
            efx_mark(&efx_send_used, 0, EFX_NB);   /* (the sends' mask over them: whoever holds keeps it) */
            efx_send_wait = 1;
            block(N, &finite);
            kept = slot_room(S, 0, 1) && slot_room(S, 6, 0);
            efx_send_used = (efx_mask_t){{0}};
            efx_send_wait = 2;                   /* (a project loaded: all given back, the tracks' in order again) */
            block(N, &finite);
            efx_send_wait = 0;
            got = 0;
            for (int t = 0; t < 6; t++)
                got += slot_room(S, t, 1);
            again = got == 6 && slot_room(S, 6, 0);
            printf("    the pool: %d (rumbles, a delay: beside the sends, then alone)\n", room);
            check("the slots' memory beside the sends: six rumbles and a delay (its time's 12 blocks: 2026-11-27 a delay "
                  "takes what its time needs, not 24); alone all; none taken from them; given back and taken again",
                  room == 6161 && kept && again && finite);
            {
                efx_mask_t m = {{0}};
                int ok;
                efx_mark(&m, 0, 50);             /* (the default sends: FX I's delay, FX II's lush) */
                ok = efx_fit(&m, 24) == 50 && efx_meets(&m, 49, 1) && !efx_meets(&m, 50, EFX_NB - 50);
                efx_mark(&m, 50, 24);            /* (a track's delay beside them, across the masks' words) */
                ok = ok && m.w[0] == ~0u && m.w[1] == ~0u && m.w[2] == (1u << 10) - 1u && efx_fit(&m, 4) == 74 &&
                     efx_fit(&m, 5) == -1 && efx_meets(&m, 73, 1) && !efx_meets(&m, 74, 4);
                check("the pool's masks: 78 blocks, the default sends and a track's delay beside them, 4 left", ok &&
                      EFX_NB == 78);
            }
            check("a track's memory needs: delay 46 at its longest (1.01 s: 1/4D at 89 BPM), plate 12, lush 27, a chorus 1 "
                  "(a send's 2)",
                  efx_need(EF_DELAY, 0, 0) == 46 && efx_need(EF_REVERB, RV_PLATE, 0) == 12 &&
                  efx_need(EF_REVERB, RV_LUSH, 0) == 27 && efx_need(EF_CHORUS, 0, 0) == 1 && efx_need(EF_CHORUS, 0, 1) == 2);
        }
        (void)late, (void)ended;
    }
    {
        int same = 1;
        for (int k = 0; k < NEF; k++)
            same &= !strcmp(EFX[k].name, tp_info(TP_ITYPE, EG_KNIT)->names[k]);
        check("the slots' effects named as the catalog; their knobs by their effect", same &&
              !strcmp(tp_info(TP_ITYPE, EG_KNIT)->name, "effect") &&
              !strcmp(tp_info_par(TP_I1, (const uint8_t[NTP]){[TP_ITYPE] = EF_TREMOLO})->name, "rate") &&
              !strcmp(tp_info_par(TP_CTONE, (const uint8_t[NTP]){[TP_CTYPE] = EF_FOLD})->name, "bias") &&
              !strcmp(tp_info_par(TP_S1X1, (const uint8_t[NTP]){[TP_CTYPE] = EF_PHASER})->name, "feedback") &&
              tp_info_par(TP_S1X1, (const uint8_t[NTP]){[TP_CTYPE] = EF_PHASER})->def == 80);
    }
}
/* the low cut (TP_HPF): a C2 saw's level falls as it rises (off: as it was), and its top stays */
static void lowcut_tests(void)
{
    float lv[3];
    int finite = 1;
    static const uint8_t HV[3] = {0, 60, 110};
    for (int q = 0; q < 3; q++) {
        double e = 0.0;
        reset();
        par[0][TP_A] = 0;
        par[0][TP_S] = 127;
        par[0][TP_CUT] = 127;
        par[0][TP_HPF] = HV[q];
        synth_init(S, par);
        synth_note_on(S, 0, 36, 100, 0, 1);
        for (int b = 0; b < 40; b++) {
            block(N, &finite);
            if (b >= 10)
                for (int i = 0; i < N; i++)
                    e += (double)L[i] * (double)L[i];
        }
        synth_note_off(S, 0, 1);
        lv[q] = (float)(10.0 * log10(e + 1e-20));
    }
    printf("    low cut: a C2 saw off %.1f dB, at 60 (%.0f Hz) %.1f dB, at 110 (%.0f Hz) %.1f dB\n", (double)lv[0],
           20.0 * pow(2.0, 60 * 6.64 / 127), (double)(lv[1] - lv[0]), 20.0 * pow(2.0, 110 * 6.64 / 127),
           (double)(lv[2] - lv[0]));
    check("low cut: the higher it is, the less of a low note is left", finite && lv[1] < lv[0] - 1.0f && lv[2] < lv[1] - 3.0f);
}
/* tartan (EG_TARTAN): a major chord of sines on C4 sounds C4 E4 G4 C5 (each well above what lies between them); width
 * makes its sides differ; every chord type and wave set finite and under full scale */
static float dft_mag(const float *x, int n, float hz)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < n; i++) {                /* (Hann-windowed: a note's leakage off its neighbours) */
        double a = 6.283185307179586 * (double)hz * (double)i / 44100.0, wn = 0.5 - 0.5 * cos(6.283185307179586 * i / n);
        re += (double)x[i] * wn * cos(a);
        im += (double)x[i] * wn * sin(a);
    }
    return (float)sqrt(re * re + im * im) / (float)n;
}
static void tartan_tests(void)
{
    static float l[16 * N], r[16 * N];
    int finite = 1, ok = 1;
    float top = 0.0f;
    reset();
    sound_default(par[0], EG_TARTAN);
    par[0][TP_E1] = 6;                           /* major: 0 4 7 12 */
    par[0][TP_X1] = 1;                           /* sines */
    par[0][TP_X3] = 0;                           /* (width 0: the sides the same) */
    par[0][TP_E4] = 0;
    par[0][TP_A] = 0;
    par[0][TP_S] = 127;
    par[0][TP_CUT] = 127;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (int b = 0; b < 30; b++) {
        block(N, &finite);
        if (b >= 14)
            memcpy(l + (b - 14) * N, L, sizeof L), memcpy(r + (b - 14) * N, R, sizeof R);
    }
    {
        const float on[4] = {261.63f, 329.63f, 392.0f, 523.25f}, off[3] = {293.66f, 360.0f, 466.16f};
        float lo = 1e9f, hi = 0.0f;
        for (int k = 0; k < 4; k++)
            lo = fminf(lo, dft_mag(l, 16 * N, on[k]));
        for (int k = 0; k < 3; k++)
            hi = fmaxf(hi, dft_mag(l, 16 * N, off[k]));
        printf("    tartan: its major chord's notes at least %.4f, between them at most %.4f\n", (double)lo, (double)hi);
        check("tartan: a major chord of sines on C4 sounds C4 E4 G4 C5, nothing between", finite && lo > hi * 10.0f);
        check("tartan: width 0, its sides the same", !memcmp(l, r, sizeof l));
    }
    par[0][TP_X3] = 127;
    synth_init(S, par);
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (int b = 0; b < 16; b++) {
        block(N, &finite);
        memcpy(l + b * N, L, sizeof L), memcpy(r + b * N, R, sizeof R);
    }
    check("tartan: width at the top, its sides differ", memcmp(l, r, sizeof l) != 0);
    for (int ch = 0; ch < TT_NCHORD; ch++)
        for (int w = 0; w < TT_NWAVES; w += 1) {
            reset();
            sound_default(par[0], EG_TARTAN);
            par[0][TP_E1] = (uint8_t)ch;
            par[0][TP_X1] = (uint8_t)w;
            par[0][TP_X2] = 127;
            par[0][TP_X4] = 127;
            par[0][TP_KSUB] = 127;
            synth_init(S, par);
            synth_note_on(S, 0, 48, 127, 0, 1);
            synth_note_on(S, 0, 67, 127, 0, 2);
            for (int b = 0; b < 6; b++) {
                float pk = block(N, &finite);
                top = pk > top ? pk : top;
            }
            ok &= finite;
        }
    printf("    tartan: every chord, every wave set, shape and FM at the top: loudest %.2f\n", (double)top);
    check("tartan: every chord and wave set finite, under full scale", ok && top < 1.0f);
    {   /* the conductor's chords: in C major, "in key" on D plays D F A C (a minor seventh); "conductor" on a G chord, C
         * played, voices G B D from C up: D G B and D again */
        static const struct { int ch, note; uint32_t chord; float on[4], off; } C[2] = {
            {TT_INKEY, 62, 0, {293.66f, 349.23f, 440.0f, 523.25f}, 369.99f},
            {TT_COND, 60, 67u | 71u << 8 | 74u << 16, {293.66f, 392.0f, 493.88f, 587.33f}, 261.63f}};
        for (int c = 0; c < 2; c++) {
            float lo = 1e9f, off;
            synth_conductor(0, 0xAB5u, C[c].chord);
            reset();
            sound_default(par[0], EG_TARTAN);
            par[0][TP_E1] = (uint8_t)C[c].ch;
            par[0][TP_X1] = 1;                   /* (sines) */
            par[0][TP_E4] = 0;
            par[0][TP_A] = 0;
            par[0][TP_S] = 127;
            par[0][TP_CUT] = 127;
            synth_init(S, par);
            synth_note_on(S, 0, C[c].note, 100, 0, 1);
            for (int b = 0; b < 30; b++) {
                block(N, &finite);
                if (b >= 14)
                    memcpy(l + (b - 14) * N, L, sizeof L);
            }
            for (int k = 0; k < 4; k++)
                lo = fminf(lo, dft_mag(l, 16 * N, C[c].on[k]));
            off = dft_mag(l, 16 * N, C[c].off);
            printf("    tartan %s: its notes at least %.4f, the note not in it %.4f\n", c ? "conductor" : "in key",
                   (double)lo, (double)off);
            check(c ? "tartan conductor: C played on a G chord voices D G B D" : "tartan in key: D in C major plays D F A C",
                  finite && lo > off * 10.0f);
        }
        synth_conductor(0, 0xFFFu, 0);
    }
    check("tartan: its pages' names", !strcmp(tp_info(TP_E1, EG_TARTAN)->name, "chord") &&
          !strcmp(tp_info(TP_X1, EG_TARTAN)->name, "waves") && !strcmp(tp_info(TP_KSYNC, EG_TARTAN)->name, "morph"));
}
static void lace_tests(void)
{
    static float l[20 * N], r[20 * N], l2[20 * N], r2[20 * N];
    int finite = 1, ok = 1, used;
    float pk, late, top = 0.0f;
    for (int m = 0; m < NLACE; m++)
        for (int x = 0; x < NLX; x++) {
            float e = ln_rms(EG_LACE, m, x, 64, 200, &late, &pk, &finite, 0, 0);
            top = pk > top ? pk : top;
            if (!(e > 1e-4f) || pk > 1.0f)
                ok = 0, printf("    lace: material %d exciter %d: energy %g peak %.2f\n", m, x, (double)e, (double)pk);
            if (x == LX_MALLET && m != 7 && m != 8 && m != 2 && late > e * 0.5f)   /* (the bell, the gong, the bowl ring long) */
                ok = 0, printf("    lace: material %d struck does not ring down (%g then %g)\n", m, (double)e, (double)late);
            if (x != LX_MALLET && late < e * 0.1f)
                ok = 0, printf("    lace: material %d exciter %d does not hold (%g then %g)\n", m, x, (double)e, (double)late);
        }
    printf("    lace: the loudest note %.2f\n", (double)top);
    check("lace: every material with every exciter sounds, finite, under full scale; struck rings down, blown and bowed hold",
          ok && finite);
    ln_rms(EG_LACE, 0, LX_MALLET, 127, 20, &late, &pk, &finite, l, r);
    ln_rms(EG_LACE, 0, LX_MALLET, 0, 20, &late, &pk, &finite, l2, r2);
    check("lace: spread makes its left and right differ; none, the same", memcmp(l, r, sizeof l) != 0 &&
          memcmp(l2, r2, sizeof l2) == 0);
    char_sound(EG_LACE, CT_OFF, 0, 64, 127);
    synth_init(S, par);
    for (int k = 0; k < 6; k++)
        synth_note_on(S, 0, 60 + 3 * k, 100, 0, (uint32_t)(1 + k));
    for (int b = 0; b < 10; b++)
        block(N, &finite);
    used = synth_voices_used(S);
    check("lace: at most four of its voices at once (its slots)", finite && used <= CN_SLOTS && used >= 1);
    check("lace: its pages' names", !strcmp(tp_info(TP_E1, EG_LACE)->name, "material") &&
          !strcmp(tp_info(TP_X1, EG_LACE)->name, "exciter") && tp_info(TP_X1, EG_LACE)->hi == NLX - 1 &&
          !strcmp(tp_info(TP_X4, EG_LACE)->name, "hardness"));
}
static void kit_char_tests(void)
{
    static float l[4096], r[4096], l0[4096];
    int i, ty, finite = 1, same;
    sound_default(par[0], EG_DRUMLINE);
    check("kit character: off by default", par[0][TP_CTYPE] == EF_OFF);
    for (ty = 0; ty < NCT; ty++) {
        reset();
        sound_default(par[0], EG_DRUMLINE);
        par[0][TP_CTYPE] = CT_EF[ty];
        par[0][TP_CAMT] = 100;
        par[0][TP_CTONE] = 64;
        par[0][TP_CMIX] = 127;
        synth_init(S, par);
        for (i = 0; i < 4096; i++) {
            l0[i] = 0.6f * sinf((float)i * (6.2831853f * 110.0f / 44100.0f)) * (float)(4096 - i) / 4096.0f;
            l[i] = l0[i];
            r[i] = -l0[i];
        }
        for (i = 0; i < 4096; i += 256) {
            synth_prepare(S, 256);
            synth_kit_slots(S, 0, l + i, r + i, 0, 256);
        }
        same = 1;
        for (i = 0; i < 4096; i++) {
            if (!(l[i] == l[i]) || fabsf(l[i]) > 4.0f || fabsf(r[i]) > 4.0f)
                finite = 0;
            if (l[i] != l0[i] || r[i] != -l0[i])
                same = 0;
        }
        if (ty == CT_OFF)
            check("kit character off: the pair untouched", same);
        else if (same) {
            char w[64];
            snprintf(w, sizeof w, "kit character %d changes the pair", ty);
            check(w, 0);
        }
        if (ty == CT_DRIVE) {                    /* mix 0: untouched too */
            par[0][TP_CMIX] = 0;
            synth_init(S, par);
            for (i = 0; i < 4096; i++)
                l[i] = r[i] = l0[i];
            synth_prepare(S, 256);
            synth_kit_slots(S, 0, l, r, 0, 4096);
            for (i = 0, same = 1; i < 4096; i++)
                same &= l[i] == l0[i];
            check("kit character at mix 0: untouched", same);
        }
    }
    check("kit character: every type finite and bounded", finite);
}

/* the mod envelopes (synth.h TP_ME): a value of TGT for a TP_* (LD_PITCH: -2), 0 none */
static int me_tgt(int p)
{
    for (int i = 0; i < menv_targets(); i++)
        if (menv_target_par(i) == p)
            return i + 1;
    return 0;
}
static int crossings(void)                       /* zero crossings of the left channel in the last block */
{
    int c = 0;
    for (int i = 1; i < N; i++)
        c += (L[i - 1] < 0.0f) != (L[i] < 0.0f);
    return c;
}
/* a held C6 on track 0, its crossings per four blocks over the first 2 s (cr[40]); sum: every sample, for "the same" */
static double me_run(int *cr)
{
    int finite = 1;
    double sum = 0.0;
    synth_init(S, par);                          /* (from the same state each run: its sums compare) */
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 84, 100, 0, 1);
    for (int w = 0; w < 40; w++) {
        cr[w] = 0;
        for (int b = 0; b < 4; b++) {
            block(N, &finite);
            cr[w] += crossings();
            for (int i = 0; i < N; i++)
                sum += (double)L[i] * (double)(i + 1);
        }
    }
    synth_note_off(S, 0, 1);
    return finite ? sum : 1e300;
}
static void mod_env_test(void)
{
    int base[40], on[40], i, lo = 1000, hi = 0;
    double s0, s1;
    reset();
    par[0][TP_E3] = 0;                           /* (knit: one voice, its crossings clean) */
    synth_init(S, par);
    s0 = me_run(base);
    printf("    crossings off: %d %d %d\n", base[0], base[2], base[30]);
    check("mod env: off, the note's pitch steady", base[2] - base[30] <= 1 && base[30] - base[2] <= 1 && base[2] > 20);
    par[0][TP_ME(0, ME_TGT)] = (uint8_t)me_tgt(-2);   /* pitch, +12 semitones falling over ~0.3 s */
    par[0][TP_ME(0, ME_A)] = 0;
    par[0][TP_ME(0, ME_D)] = 80;
    par[0][TP_ME(0, ME_S)] = 0;
    par[0][TP_ME(0, ME_AMT)] = 127;
    me_run(on);
    check("mod env: pitch up an octave at the note's start", on[0] > base[0] * 17 / 10);
    printf("    crossings with pitch: %d %d\n", on[0], on[30]);
    check("mod env: and back to the note by its decay's end", on[30] - base[30] <= 1 && base[30] - on[30] <= 1);
    par[0][TP_ME(0, ME_AMT)] = 64;               /* amount 0: as off, every sample */
    s1 = me_run(on);
    check("mod env: amount at the middle moves nothing", s1 == s0);
    par[0][TP_ME(0, ME_AMT)] = 127;
    par[0][TP_ME(0, ME_D)] = 70;                 /* (~160 ms: a cycle longer than the four blocks counted) */
    par[0][TP_ME(0, ME_LOOP)] = 1;               /* LOOP: up again and again while held */
    me_run(on);
    for (i = 10; i < 40; i++) {
        lo = on[i] < lo ? on[i] : lo;
        hi = on[i] > hi ? on[i] : hi;
    }
    printf("    crossings with LOOP: %d .. %d (off %d)\n", lo, hi, base[30]);
    check("mod env: LOOP keeps rising again while the key is held", hi > base[30] * 13 / 10 && lo < hi);
    par[0][TP_ME(0, ME_LOOP)] = 0;
    par[0][TP_ME(0, ME_TGT)] = (uint8_t)me_tgt(TP_CUT);   /* the cutoff, down from its knob (110: bright) */
    par[0][TP_ME(0, ME_AMT)] = 0;
    par[0][TP_ME(0, ME_D)] = 127;
    par[0][TP_ME(0, ME_S)] = 127;
    s1 = me_run(on);
    check("mod env: the cutoff moved (the sound differs)", s1 != s0);
    par[0][TP_ME(0, ME_TGT)] = (uint8_t)me_tgt(TP_RDEPTH);   /* rayon's: not a knit target, moves nothing */
    s1 = me_run(on);
    check("mod env: a target the engine lacks moves nothing", s1 == s0 && !menv_target_ok(EG_KNIT, me_tgt(TP_RDEPTH) - 1));
    check("mod env: rayon has it", menv_target_ok(EG_RAYON, me_tgt(TP_RDEPTH) - 1));
    menv_defaults(par[0]);
    s1 = me_run(on);
    check("mod env: back to its defaults, as off", s1 == s0);
    reset();
}

int main(void)
{
    breaks_attach();                             /* the breaks installed, as a player has them */
    int e, k, t, finite = 1, b;
    float pk;
    char num[16], unit[8];
    static float fp1[N], fp2[N];

    {
        int synth_sizeof(void);
        printf("synth_t: %d of %d bytes\n", synth_sizeof(), SYNTH_BYTES);
    }
    mod_env_test();
    /* the parameter tables */
    check("every parameter has info and text", 1);
    for (k = 0; k < NTP; k++) {
        const tp_info_t *i = tp_info(k, EG_KNIT);
        int v;
        if (!i->name || i->lo > i->hi || i->def < i->lo || i->def > i->hi) {
            printf("    parameter %d\n", k);
            check("parameter info ranges", 0);
            break;
        }
        for (v = i->lo; v <= i->hi; v++)
            tp_text(k, v, EG_KNIT, num, unit);
    }
    for (e = 0; e < NENGINE; e++)
        for (k = 0; k < 4; k++) {
            const tp_info_t *i = tp_info(TP_E1 + k, e);
            int v;
            if (!i->name[0] && e != EG_DRUMLINE) {
                check("engine knob names", 0);
                break;
            }
            if (i->def < i->lo || i->def > i->hi)
                check("engine knob defaults in range", 0);
            for (v = i->lo; v <= i->hi; v++)
                tp_text(TP_E1 + k, v, e, num, unit);
        }
    tp_text(TP_LSPEED, 3, 0, num, unit);
    check("LFO speed 3 shows 1/4", !strcmp(num, "1/4"));
    tp_text(TP_LSPEED, 0, 0, num, unit);
    check("LFO speed 0 shows 2/1", !strcmp(num, "2/1"));
    tp_text(TP_LSPEED, 8, 0, num, unit);
    check("LFO speed 8 shows 0.1 Hz", !strcmp(num, "0.1") && !strcmp(unit, "Hz"));
    tp_text(TP_LSPEED, 127, 0, num, unit);
    check("LFO speed 127 shows 30.0 Hz", !strcmp(num, "30.0") && !strcmp(unit, "Hz"));
    tp_text(TP_A, 0, 0, num, unit);
    check("attack 0 shows 1 ms", !strcmp(num, "1") && !strcmp(unit, "ms"));
    tp_text(TP_LDEST, LD_FILTER, 0, num, unit);
    check("LFO destination shows the module", !strcmp(num, "filter"));
    tp_text(TP_LDEST, LD_FILTER + LD_FREE, 0, num, unit);
    check("LFO destination's free version", !strcmp(num, "filter free"));
    tp_text(TP_DRUM(2, DP_MODEL), 2, EG_DRUMLINE, num, unit);
    check("drum model text", !strcmp(num, "hat"));
    {
        uint8_t p[NTP];
        sound_default(p, EG_DRUMLINE);
        check("a drum key's knobs take the model's names", !strcmp(tp_info_par(TP_DRUM(4, DP_K3), p)->name, "spread"));
        check("a drum key's default kit", p[TP_DRUM(0, DP_MODEL)] == DM_KICK && p[TP_DRUM(0, DP_VOLUME)] == 76);
        tp_text_par(TP_DRUM(0, DP_VOLUME), 76, p, num, unit);
        check("drum volume 76 is 0 dB", !strcmp(num, "0") && !strcmp(unit, "dB"));
        check("a drum track's filter is dynamic", p[TP_FTYPE] == FT_DYNAMIC && !strcmp(tp_info(TP_CUT, EG_DRUMLINE)->name, "lowcut"));
        check("a drum track's envelope is lag / attack / random / length", !strcmp(tp_info(TP_A, EG_DRUMLINE)->name, "lag"));
    }
    {
        uint8_t p[NTP];
        sound_default(p, EG_KNIT);
        p[TP_PLAYER] = PL_STRUM;
        check("player knob names follow the player", !strcmp(tp_info_par(TP_P1, p)->name, "roll"));
        p[TP_PLAYER] = PL_ARP;
        check("the arp's second page", !strcmp(tp_info_par(TP_AP2, p)->name, "style"));
        tp_text_par(TP_AP2, 1, p, num, unit);
        check("arp style 1 is pedal", !strcmp(num, "pedal"));
        tp_text_par(TP_AP2, 5, p, num, unit);
        check("arp style 5 is swap", !strcmp(num, "swap"));
        tp_text_par(TP_P2, 2, p, num, unit);
        check("arp pattern 2 is bounce", !strcmp(num, "bounce"));
        tp_text_par(TP_P2, 3, p, num, unit);
        check("arp pattern 3 is bounce+", !strcmp(num, "bounce+"));
        p[TP_PLAYER] = PL_RAND;
        check("the random knobs follow the player",
              !strcmp(tp_info_par(TP_P1, p)->name, "note %") && !strcmp(tp_info_par(TP_AP2, p)->name, "length") &&
                  !strcmp(tp_info_par(TP_P4, p)->name, "oct down") && !strcmp(tp_info_par(TP_RUP, p)->name, "oct up"));
        check("the random octaves: down and up 0..3, 0 by default",
              tp_info_par(TP_P4, p)->lo == 0 && tp_info_par(TP_P4, p)->hi == 3 && tp_info_par(TP_P4, p)->def == 0 &&
                  tp_info_par(TP_RUP, p)->lo == 0 && tp_info_par(TP_RUP, p)->hi == 3 && tp_info_par(TP_RUP, p)->def == 0 &&
                  rand_oct_lo(5) == 3 && rand_oct_hi(-1) == 0);
        p[TP_PLAYER] = PL_ARP;
        check("oct up is the random player's alone", tp_info_par(TP_RUP, p)->hi == 0);
        p[TP_PLAYER] = PL_RAND;
        tp_text_par(TP_P2, 127, p, num, unit);
        check("random 127 is 100 %", !strcmp(num, "100") && !strcmp(unit, "%"));
        tp_text_par(TP_LTYPE, LT_WAVE, p, num, unit);
        check("LFO types: wave", !strcmp(num, "wave"));
        tp_text_par(TP_LTYPE, LT_WOBBLE, p, num, unit);
        check("LFO types: wobble", !strcmp(num, "wobble"));
        tp_text_par(TP_LTYPE, LT_DRIFT, p, num, unit);
        check("LFO types: drift", !strcmp(num, "drift"));
        tp_text_par(TP_LTYPE, LT_PUMP, p, num, unit);
        check("LFO types: pump", !strcmp(num, "pump"));
        p[TP_LTYPE] = LT_WAVE;
        p[TP_LDEST] = LD_FILTER;
        tp_text_par(TP_LX, 0, p, num, unit);
        check("wave LFO: the filter module's knob 0 is cutoff", !strcmp(num, "cutoff"));
        p[TP_LDEST] = LD_SYNTH + LD_FREE;
        tp_text_par(TP_LX, 1, p, num, unit);
        check("wave LFO: the synth module's knobs are the engine's", !strcmp(num, "detune"));
        p[TP_LDEST] = LD_AMP;
        tp_text_par(TP_LX, 1, p, num, unit);
        check("wave LFO: the voice module's knob 1 is pitch", !strcmp(num, "pitch"));
        tp_text_par(TP_LX2, 2, p, num, unit);
        check("wave LFO: shape 2 is ramp", !strcmp(num, "ramp") && !strcmp(tp_info_par(TP_LX2, p)->name, "shape"));
        p[TP_LTYPE] = LT_PUMP;
        check("pump: source / amount / hold / release", !strcmp(tp_info_par(TP_LSPEED, p)->name, "source")
                                                             && !strcmp(tp_info_par(TP_LDEST, p)->name, "hold")
                                                             && !strcmp(tp_info_par(TP_LX, p)->name, "release"));
        tp_text_par(TP_LSPEED, DUCK_METRO, p, num, unit);
        check("pump source 10 is the metronome (no tape before it)", DUCK_METRO == 10 && !strcmp(num, "metro") &&
                                                                     tp_info_par(TP_LSPEED, p)->hi == DUCK_METRO);
        tp_text_par(TP_LSPEED, 8, p, num, unit);
        check("pump source 8 is the conductor", !strcmp(num, "conductor"));
        p[TP_LTYPE] = LT_WOBBLE;
        check("wobble: vibrato / volume / envelope / shape", !strcmp(tp_info_par(TP_LAMT, p)->name, "vibrato")
                                                               && !strcmp(tp_info_par(TP_LDEST, p)->name, "volume")
                                                               && !strcmp(tp_info_par(TP_LX, p)->name, "envelope")
                                                               && !strcmp(tp_info_par(TP_LX2, p)->name, "shape"));
        tp_text_par(TP_LX2, 2, p, num, unit);
        check("wobble shape 2 is exponential", !strcmp(num, "expo"));
        tp_text_par(TP_LX, 32, p, num, unit);
        check("envelope 32 shows in 50 %", !strcmp(num, "in 50") && !strcmp(unit, "%"));
        tp_text_par(TP_LX, 64, p, num, unit);
        check("envelope 64 shows off", !strcmp(num, "off"));
        p[TP_LTYPE] = LT_DRIFT;
        check("drift: amount is unipolar, envelope on x2", tp_info_par(TP_LAMT, p)->kind == PK_PCT
                                                               && !strcmp(tp_info_par(TP_LX2, p)->name, "envelope"));
    }
    /* the engines' plain defaults (INIT), names and displays */
    {
        static const uint8_t DEF[EG_DRUMLINE][4] = {{0, 20, 1, 0},  {40, 25, 0, 0}, {0, 40, 0, 0},  {3, 4, 2, 5},
                                                    {0, 64, 64, 0}, {2, 0, 64, 0},  {5, 0, 127, SM_ONESHOT},
                                                    {SMP_BREAK, 1, 64, 127}};
        static const char *const NAMES[EG_DRUMLINE] = {"knit", "rayon", "jacquard", "bellows", "cane", "voile", "sample",
                                                       "slice"};
        static const char *const KNOBS[EG_DRUMLINE][4] = {
            {"wave", "detune", "voices", "width"}, {"bright", "ratio", "edge", "tine"},    {"table", "scan", "bend", "ripple"},
            {"stops", "pedal", "rotor", "rate"},   {"model", "timbre", "color", "damp"},  {"model", "timbre", "color", "breath"},
            {"sample", "start", "length", "mode"}, {"sample", "slices", "pitch", "gate"}};
        int ok = 1, names = 1;
        for (e = 0; e < EG_DRUMLINE; e++) {
            uint8_t p[NTP];
            sound_default(p, e);
            names &= !strcmp(EG_NAME[e], NAMES[e]);
            for (k = 0; k < 4; k++) {
                if (p[TP_E1 + k] != DEF[e][k]) {
                    printf("    %s knob %d defaults to %d, not %d\n", EG_NAME[e], k + 1, p[TP_E1 + k], DEF[e][k]);
                    ok = 0;
                }
                names &= !strcmp(EG_KNOB[e][k], KNOBS[e][k]);
            }
        }
        check("the engines' defaults are their plain sounds", ok);
        check("the engines and their knobs have their names", names && !strcmp(EG_NAME[EG_DRUMLINE], "kit"));
        tp_text(TP_E2, 40, EG_KNIT, num, unit);
        check("knit's detune 40 shows 31", !strcmp(num, "31"));
        tp_text(TP_E1, 51, EG_RAYON, num, unit);
        check("engine knobs show two digits 00..99", !strcmp(num, "40") && !unit[0]);
        tp_text(TP_E1, 0, EG_RAYON, num, unit);
        check("engine knob 0 shows 00", !strcmp(num, "00"));
        tp_text(TP_E2, 110, EG_RAYON, num, unit);
        check("rayon's ratio shows N:1", !strcmp(num, "3.5:1"));
        check("knit's voices are 1..7", tp_info(TP_E3, EG_KNIT)->lo == 1 && tp_info(TP_E3, EG_KNIT)->hi == 7);
        check("organ knobs are discrete 1..8", tp_info(TP_E1, EG_BELLOWS)->lo == 1 && tp_info(TP_E1, EG_BELLOWS)->hi == 8
                                                   && tp_info(TP_E4, EG_BELLOWS)->hi == 8);
        check("nine wavetables", tp_info(TP_E1, EG_JACQUARD)->hi == 8);
        tp_text(TP_E1, 8, EG_JACQUARD, num, unit);
        check("the last table is chirp", !strcmp(num, "chirp"));
        tp_text(TP_E1, 3, EG_JACQUARD, num, unit);
        check("table 3 is vocal", !strcmp(num, "vocal"));
    }
    /* the filter and play page texts */
    tp_text(TP_CUT, 0, 0, num, unit);
    check("cutoff 0 shows 50 Hz", !strcmp(num, "50") && !strcmp(unit, "Hz"));
    tp_text(TP_CUT, 127, 0, num, unit);
    check("cutoff 127 shows 20.0 kHz", !strcmp(num, "20.0") && !strcmp(unit, "kHz"));
    tp_text(TP_CUT, 59, 0, num, unit);
    check("cutoff 59 shows about 800Hz", !strcmp(unit, "Hz") && atoi(num) > 780 && atoi(num) < 840);
    {
        static const char *const FN[6] = {"lp24", "ladder", "lp12", "hp12", "bp12", "off"};
        int ok = NFT == 6;
        for (k = 0; k < NFT && k < 6; k++) {
            tp_text(TP_FTYPE, k, 0, num, unit);
            ok &= !strcmp(num, FN[k]);
        }
        check("filter types: lp24 ladder lp12 hp12 bp12 off", ok);
    }
    tp_text(TP_BEND, 0, 0, num, unit);
    check("bend 0 is off", !strcmp(num, "off"));
    tp_text(TP_BEND, 8, 0, num, unit);
    check("bend 8 is an octave", !strcmp(num, "octave") && tp_bend_semi(8) == 12 && tp_bend_semi(5) == 5);
    tp_text(TP_PORTA, 0, 0, num, unit);
    check("portamento 0 is off", !strcmp(num, "off"));
    tp_text(TP_PORTA, 50, 0, num, unit);
    check("portamento shows 0..127", !strcmp(num, "50") && !unit[0]);

    check("some presets, at most 255 (a byte picks one)", NPRESETS > 0 && NPRESETS <= 255);
    {   /* names: lower case words, at most 11 characters, each its own; stack's first is a bass */
        int ok = 1, j;
        for (k = 0; k < NPRESETS && ok; k++) {
            const char *n = PRESETS[k].name;
            int len = (int)strlen(n);
            if (len < 1 || len > 11 || n[0] == ' ' || n[len - 1] == ' ')
                ok = 0;
            for (j = 0; j < len; j++)
                if (!((n[j] >= 'a' && n[j] <= 'z') || n[j] == ' '))
                    ok = 0;
            for (j = 0; j < k; j++)
                if (!strcmp(PRESETS[j].name, n))
                    ok = 0;
            if (!ok)
                printf("    preset %d \"%s\"\n", k, n);
        }
        check("preset names: lower case, <= 11 characters, unique", ok);
        {
            int sub = 0;                         /* (project.c: a new project's track 2 is knit's sub) */
            for (k = 0; k < NPRESETS; k++)
                sub |= PRESETS[k].engine == EG_KNIT && strstr(PRESETS[k].name, "sub") != 0;
            check("knit has a sub (a new project's track 2)", sub);
        }
    }
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e))
            continue;
        int n = 0;
        for (k = 0; k < NPRESETS; k++)
            n += PRESETS[k].engine == e;
        if (n < 1) {                             /* (the bank by role and genre: as many as each engine earns) */
            printf("    engine %s has no presets\n", EG_NAME[e]);
            check("every engine has presets", 0);
        }
        if (preset_first(e) < 0 || PRESETS[preset_first(e)].engine != e)
            check("preset_first", 0);
        for (k = preset_first(e); k >= 0 && k < preset_first(e) + n; k++)   /* together: PRESETS steps through them */
            if (k >= NPRESETS || PRESETS[k].engine != e) {
                printf("    engine %s's presets are not together\n", EG_NAME[e]);
                check("an engine's presets together", 0);
                break;
            }
    }
    {
        int ok = 1;
        for (k = 0; k < NPRESETS; k++)
            if (PRESETS[k].role >= NRL) {
                printf("    preset %s: role %d\n", PRESETS[k].name, PRESETS[k].role);
                ok = 0;
            }
        check("every preset has a role", ok);
    }
    {
        int ok = 1;
        for (k = 0; k < NPRESETS; k++) {
            uint8_t p[NTP];
            int q;
            memset(p, 0, sizeof p);
            preset_sound(p, &PRESETS[k]);                /* (and knit's Osc 2 page) */
            for (q = 0; q < NTP; q++) {
                const tp_info_t *i;
                if (q >= NTP_SOUND && q != TP_O2FINE && q != TP_O2WAVE && q != TP_O2SHAPE && (q < TP_KSYNC || q > TP_KANALOG))
                    continue;                            /* (past par[]: the Osc 2, Mod and Ops pages' only) */
                i = tp_info_par(q, p);
                if ((i->hi > i->lo || i->kind == PK_NAMES) && (p[q] < i->lo || p[q] > i->hi)) {
                    printf("    preset %s: parameter %d = %d outside %d..%d\n", PRESETS[k].name, q, p[q], i->lo, i->hi);
                    ok = 0;
                }
            }
        }
        check("every preset value is inside its knob's range", ok);
    }

    /* every engine, default sound */
    reset();
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e))
            continue;
        char what[64];
        sound_default(par[0], e);
        sprintf(what, "engine %s renders a note (default sound)", EG_NAME[e]);
        check(what, note_test(what, 0, &pk, 1));
        printf("    %-10s peak %6.1f dBFS\n", EG_NAME[e], (double)db(pk));
    }
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e))
            continue;          /* and with every filter type, resonance up, knobs at the ends */
        int ft, ok = 1;
        for (ft = 0; ft < NFT; ft++) {
            sound_default(par[0], e);
            par[0][TP_FTYPE] = (uint8_t)ft;
            par[0][TP_RES] = 127;
            par[0][TP_CUT] = (uint8_t)(ft == FT_HP12 ? 30 : 110);   /* a high-pass at 8 kHz would leave nothing */
            par[0][TP_E1] = par[0][TP_E2] = par[0][TP_E3] = par[0][TP_E4] = (uint8_t)(ft & 1 ? 127 : 0);
            ok &= note_test(EG_NAME[e], 0, &pk, 0);   /* some corners are quiet by design */
        }
        check(ok ? "engine with every filter type, knobs at the ends" : EG_NAME[e], ok);
    }
    {   /* the filter types behave as their names say, on a saw (stack's) at a low cutoff */
        float lv[NFT];
        int ft;
        for (ft = 0; ft < NFT; ft++) {
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_E4] = 0;
            par[0][TP_FTYPE] = (uint8_t)ft;
            par[0][TP_CUT] = 20;
            par[0][TP_RES] = 0;
            synth_note_on(S, 0, 60, 100, 0, 1);
            for (b = 0; b < 30; b++)
                block(N, &finite);
            lv[ft] = block(N, &finite);
        }
        printf("    saw at cutoff 20: lp24 %.1f ladder %.1f lp12 %.1f hp12 %.1f bp12 %.1f off %.1f dBFS\n",
               (double)db(lv[FT_LP24]), (double)db(lv[FT_LADDER]), (double)db(lv[FT_LP12]), (double)db(lv[FT_HP12]),
               (double)db(lv[FT_BP12]), (double)db(lv[FT_DYNAMIC]));
        check("lp24 is darker than lp12", lv[FT_LP24] < lv[FT_LP12] * 0.8f);
        check("ladder is darker than lp12", lv[FT_LADDER] < lv[FT_LP12] * 0.9f);
        check("off on a synth track is a bypass (louder than any low-pass)", lv[FT_DYNAMIC] > lv[FT_LP12] * 1.5f);
        check("hp12 at a low cutoff keeps most of the saw", lv[FT_HP12] > lv[FT_LP12] * 1.5f);
        check("bp12 passes less than the bypass", lv[FT_BP12] > 0.0f && lv[FT_BP12] < lv[FT_DYNAMIC] * 0.7f);
        check("every filter type stays finite", finite);
        {   /* bp12 is a band: at a high cutoff it drops the saw's low partials (much less than lp12 there) */
            float lp, bp;
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_E4] = 0;
            par[0][TP_CUT] = 90;
            par[0][TP_RES] = 0;
            par[0][TP_FTYPE] = FT_LP12;
            synth_note_on(S, 0, 48, 100, 0, 1);
            for (b = 0; b < 30; b++)
                block(N, &finite);
            block(N, &finite);
            lp = last_rms;
            par[0][TP_FTYPE] = FT_BP12;
            for (b = 0; b < 30; b++)
                block(N, &finite);
            block(N, &finite);
            bp = last_rms;
            printf("    saw at cutoff 90 (3.5 kHz): lp12 rms %.1f, bp12 rms %.1f dBFS\n", (double)db(lp), (double)db(bp));
            check("bp12 at a high cutoff passes much less than lp12", bp < lp * 0.5f && bp > 0.0f && finite);
        }
        reset();                                 /* the ladder with its feedback at full self-limits */
        sound_default(par[0], EG_KNIT);
        par[0][TP_FTYPE] = FT_LADDER;
        par[0][TP_RES] = 127;
        par[0][TP_CUT] = 80;
        synth_note_on(S, 0, 48, 127, 0, 1);
        pk = 0.0f;
        for (b = 0; b < 100; b++) {
            float p = block(N, &finite);
            if (p > pk)
                pk = p;
        }
        check("the ladder at full resonance stays finite and inside full scale", finite && pk <= 1.0f);
    }

    /* every preset */
    {
        int ok = 1, klo = 0, khi = 0;
        float lo = 1.0f, hi = 0.0f;
        for (k = 0; k < NPRESETS; k++) {
            load_preset(0, k);
            if (!note_test(PRESETS[k].name, 0, &pk, 1))
                ok = 0;
            if (pk < lo)
                lo = pk, klo = k;
            if (pk > hi)
                hi = pk, khi = k;
        }
        check("every preset renders a 1 s note: finite, -30..0 dBFS, release ends", ok);
        check("the preset peaks sit within 18 dB of each other", db(hi) - db(lo) < 18.0f);
        printf("    preset peaks %.1f (%s) .. %.1f (%s) dBFS\n", (double)db(lo), PRESETS[klo].name, (double)db(hi),
               PRESETS[khi].name);
    }

    /* the organ's eight models and the nine tables each sound, and differently */
    {
        int ok = 1;
        reset();
        sound_default(par[0], EG_BELLOWS);
        for (k = 1; k <= 8; k++) {
            par[0][TP_E1] = (uint8_t)k;
            fingerprint(0, k & 1 ? fp1 : fp2);
            if (k > 1 && !differ(fp1, fp2))
                ok = 0;
        }
        check("organ: eight models, each its own sound", ok);
        ok = 1;
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_E3] = 8;
        par[0][TP_E4] = 8;
        synth_note_on(S, 0, 60, 100, 0, 1);
        check("organ: rotor 8 at rate 8 moves the level", swing(20, 60, &finite) > 1.3f);
        synth_all_off(S, -1);
        sound_default(par[0], EG_JACQUARD);
        for (k = 0; k < 9; k++) {
            par[0][TP_E1] = (uint8_t)k;
            fingerprint(0, k & 1 ? fp1 : fp2);
            if (k > 0 && !differ(fp1, fp2))
                ok = 0;
        }
        check("wavetable: nine tables, each its own sound", ok);
    }
    {   /* the tables missing (the resource region not yet written): every table is a sine that scan turns into a
         * triangle. A held note: no click; the tables gone and back under it: finite */
        const int8_t *const there = synth_wt;
        float first = wt_value(5, 0.3f, 0.2f), step = 0.0f, last = 0.0f, pk = 0.0f;
        int fin = 1, same = 1, inside = 1;
        check("wavetables there: none missing", !wt_missing(0) && !wt_missing(8));
        synth_wt = 0;
        check("wavetables missing: the nine, not the bank's own", wt_missing(0) && wt_missing(8) && !wt_missing(9));
        for (k = 0; k < 9; k++)
            for (int q = 0; q < 2 * 64; q++) {
                float v = wt_value(k, (float)(q & 1), (float)(q >> 1) / 64.0f);
                inside &= fabs_f(v) <= 1.0f;
                same &= v == wt_value(0, (float)(q & 1), (float)(q >> 1) / 64.0f);
            }
        check("  every table the same, within full scale", same && inside);
        check("  a sine at scan 0", fabs_f(wt_value(4, 0.0f, 0.25f) - 0.976f) < 0.02f && fabs_f(wt_value(4, 0.0f, 0.0f)) < 0.01f);
        reset();
        sound_default(par[0], EG_JACQUARD);
        par[0][TP_E1] = 7;
        par[0][TP_E2] = par[0][TP_E3] = par[0][TP_E4] = 0;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (int b = 0; b < 200; b++) {
            pk = fm_fmaxf_t(pk, block(N, &fin));
            for (uint32_t n = 0; n < N; n++) {
                step = fm_fmaxf_t(step, fabs_f(L[n] - last));
                last = L[n];
            }
        }
        /* (a 131 Hz sine moves by 2 pi 131 / 44100 = 1.9 % of its peak a sample; a click would be most of it) */
        check("  a note sounds, without a click", fin && pk > 0.02f && step < 0.05f * pk);
        for (int b = 0; b < 400; b++) {
            if (b % 10 == 5)
                synth_wt = synth_wt ? 0 : there;
            par[0][TP_E1] = (uint8_t)(b / 7 % 9);
            par[0][TP_E2] = par[0][TP_E3] = par[0][TP_E4] = (uint8_t)(b % 6 < 3 ? 0 : 127);
            (void)block(N, &fin);
        }
        synth_wt = there;
        check("  gone and back under a note, the knobs at their ends: finite, then as before",
              fin && wt_value(5, 0.3f, 0.2f) == first);
        synth_all_off(S, -1);
    }

    /* a six-note chord of the loudest kind stays inside full scale */
    reset();
    sound_default(par[0], EG_BELLOWS);
    par[0][TP_E1] = 8;
    par[0][TP_VOLUME] = 127;
    synth_all_off(S, -1);
    for (k = 0; k < 6; k++)
        synth_note_on(S, 0, 48 + k * 4, 127, 0, (uint32_t)k);
    pk = 0.0f;
    for (b = 0; b < 100; b++) {
        float p = block(N, &finite);
        if (p > pk)
            pk = p;
    }
    printf("    six church organ notes at full velocity and volume: %.1f dBFS\n", (double)db(pk));
    check("a six-note chord at full volume stays finite", finite);

    /* mono / legato */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_VMODE] = VM_MONO;
    par[0][TP_A] = 100;                          /* a slow attack: a retrigger shows as a dip */
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (b = 0; b < 40; b++)
        block(N, &finite);
    check("mono: one voice", synth_voices_used(S) == 1);
    synth_note_on(S, 0, 64, 100, 0, 2);
    check("mono: a second note takes no new voice", synth_voices_used(S) == 1);
    {
        float a = block(N, &finite), c;
        for (b = 0; b < 40; b++)
            c = block(N, &finite);
        check("mono: the new note retriggers (level climbs again)", c > a);
        synth_note_off(S, 0, 2);
        for (b = 0; b < 4; b++)
            block(N, &finite);
        check("mono: releasing the top note returns to the held one", synth_sounding(S, 0, NVOICE));
        synth_note_off(S, 0, 1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(N, &finite);
        check("mono: releasing the last note ends the voice", !synth_sounding(S, 0, NVOICE));
    }
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_VMODE] = VM_LEGATO;
    par[0][TP_A] = 100;
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (b = 0; b < 100; b++)
        block(N, &finite);
    {
        float before = block(N, &finite), after, mn = 1.0f;
        synth_note_on(S, 0, 67, 100, 0, 2);
        for (b = 0; b < 10; b++) {
            after = block(N, &finite);
            if (after < mn)
                mn = after;
        }
        check("legato: a note on a held note does not retrigger", mn > before * 0.7f && synth_voices_used(S) == 1);
    }

    /* the pool: 16 voices, stealing (jacquard: no cap of its own) */
    reset();
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_JACQUARD);
    for (k = 0; k < 16; k++)
        synth_note_on(S, k % NTRK, 40 + k, 100, 0, (uint32_t)k);
    check("16 notes: 16 voices", synth_voices_used(S) == 16);
    synth_note_on(S, 0, 90, 100, 0, 100);
    check("a 17th note steals: still 16 voices", synth_voices_used(S) == 16);
    for (b = 0; b < 10; b++)
        block(N, &finite);
    {
        synth_note_off(S, 0, 100);                 /* the stolen voice plays the new note after its fade */
        for (b = 0; b < 2; b++)
            block(N, &finite);
        check("the stolen voice took the new note and stays finite", finite);
    }
    reset();
    for (k = 0; k < 8; k++)
        synth_note_on(S, 0, 40 + k, 100, 0, (uint32_t)k);
    check("one track takes at most NVOICE_TRK voices (the rest steal its own)", synth_voices_used(S) <= NVOICE_TRK + 1);
    synth_limit(S, 4);
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    for (k = 0; k < 8; k++)
        synth_note_on(S, k, 40 + k, 100, 0, (uint32_t)k);
    check("synth_limit(4): four voices", synth_voices_used(S) == 4);
    synth_limit(S, NVOICE);

    /* locks override the knob and release */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_CUT] = 127;
    par[0][TP_A] = 0;
    par[0][TP_FTYPE] = FT_LP24;
    {
        float open, locked, back;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        open = block(N, &finite);
        synth_lock(S, 0, TP_CUT, 10);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        locked = block(N, &finite);
        synth_lock(S, 0, TP_CUT, LOCK_NONE);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        back = block(N, &finite);
        check("a cutoff lock closes the filter (quieter)", locked < open * 0.5f);
        check("LOCK_NONE returns to the knob", back > locked * 1.5f);
    }

    /* the wave LFO moves a parameter */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_CUT] = 40;
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LSPEED] = 60;                      /* a few Hz */
    par[0][TP_LAMT] = 127;
    par[0][TP_LDEST] = LD_FILTER;
    par[0][TP_LX] = 0;
    par[0][TP_LX2] = 1;
    synth_note_on(S, 0, 48, 100, 0, 1);
    check("a wave LFO on the filter's cutoff moves the level", swing(40, 172, &finite) > 1.3f);
    {   /* on an engine knob with a narrow range: the organ's type sweeps its 1..8 without leaving it */
        int ok = 1;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 60;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_SYNTH;
        par[0][TP_LX] = 0;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 200; b++)
            block(N, &finite);
        ok = finite;
        check("a wave LFO on a discrete knob stays finite", ok);
    }
    {   /* on the pitch: the amp module's knob 1 */
        reset();
        sound_default(par[0], EG_KNIT);
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 40;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_AMP;
        par[0][TP_LX] = 1;
        par[0][TP_LX2] = 1;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        fingerprint(0, fp1);
        par[0][TP_LAMT] = 64;
        fingerprint(0, fp2);
        check("a wave LFO on the pitch changes the sound", differ(fp1, fp2) && finite);
    }
    {   /* regular vs free: a square on the volume, +100 %, from a half-level knob */
        float reg = 0.0f, fre = 0.0f;
        int pass;
        for (pass = 0; pass < 2; pass++) {
            float a, c;
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_VOLUME] = 64;
            par[0][TP_A] = 0;
            par[0][TP_LTYPE] = LT_WAVE;
            par[0][TP_LSPEED] = 12;              /* slow: 0.13 Hz, a half cycle is about 4 s */
            par[0][TP_LAMT] = 127;
            par[0][TP_LDEST] = (uint8_t)(LD_AMP + (pass ? LD_FREE : 0));
            par[0][TP_LX] = 0;
            par[0][TP_LX2] = 0;                  /* square: +1 for the first half cycle */
            synth_note_on(S, 0, 48, 100, 0, 1);
            for (b = 0; b < 20; b++)
                block(N, &finite);
            a = block(N, &finite);
            synth_note_off(S, 0, 1);
            for (b = 0; b < 172 * 5; b++)        /* 5 s on: the LFO is in its low half now */
                block(N, &finite);
            synth_note_on(S, 0, 48, 100, 0, 2);
            for (b = 0; b < 20; b++)
                block(N, &finite);
            c = block(N, &finite);
            if (pass == 0)
                reg = c / a;
            else
                fre = c / a;
        }
        printf("    second note's level over the first's: regular %.2f, free %.2f\n", (double)reg, (double)fre);
        check("regular: the LFO restarts on a note (the same level)", reg > 0.9f && reg < 1.1f);
        check("free: the LFO runs on (a different level)", fre < 0.6f);
    }
    /* wobble: volume, vibrato, envelope, shapes */
    reset();
    sound_default(par[0], EG_BELLOWS);
    par[0][TP_LTYPE] = LT_WOBBLE;
    par[0][TP_LSPEED] = 70;
    par[0][TP_LAMT] = 64;
    par[0][TP_LDEST] = 127;
    par[0][TP_LX] = 64;
    synth_note_on(S, 0, 48, 100, 0, 1);
    check("a wobble's volume amount moves the level", swing(40, 172, &finite) > 1.5f);
    {
        int sh, ok = 1;
        for (sh = 0; sh < 5; sh++) {
            reset();
            sound_default(par[0], EG_BELLOWS);
            par[0][TP_LTYPE] = LT_WOBBLE;
            par[0][TP_LSPEED] = 70;
            par[0][TP_LAMT] = 64;
            par[0][TP_LDEST] = 127;
            par[0][TP_LX] = 64;
            par[0][TP_LX2] = (uint8_t)sh;
            synth_note_on(S, 0, 48, 100, 0, 1);
            if (swing(40, 172, &finite) < 1.3f || !finite)
                ok = 0;
        }
        check("every wobble shape moves the level", ok);
    }
    {
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 127;                   /* vibrato only */
        par[0][TP_LDEST] = 64;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        fingerprint(0, fp1);
        par[0][TP_LAMT] = 64;
        fingerprint(0, fp2);
        check("a wobble's vibrato amount changes the sound", differ(fp1, fp2));
    }
    {
        float early, late;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 64;
        par[0][TP_LDEST] = 127;
        par[0][TP_LX] = 0;                       /* fade in over 3 s */
        synth_note_on(S, 0, 72, 100, 0, 1);
        early = swing(8, 20, &finite);           /* 0.05 .. 0.16 s */
        late = swing(172 * 3, 40, &finite);      /* after 3 s */
        printf("    wobble fade in: swing %.2f early, %.2f late\n", (double)early, (double)late);
        check("wobble envelope: fade in (little early, full late)", early < 1.15f && late > 1.5f);
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 64;
        par[0][TP_LDEST] = 127;
        par[0][TP_LX] = 80;                      /* fade out over about 2.2 s */
        synth_note_on(S, 0, 72, 100, 0, 1);
        early = swing(8, 40, &finite);
        late = swing(172 * 3, 40, &finite);
        printf("    wobble fade out: swing %.2f early, %.2f late\n", (double)early, (double)late);
        check("wobble envelope: fade out (full early, none late)", early > 1.5f && late < 1.15f);
    }
    /* drift: unipolar */
    {
        float quiet, loud;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_VOLUME] = 0;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        quiet = block(N, &finite);
        par[0][TP_LTYPE] = LT_DRIFT;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_AMP + LD_FREE;
        par[0][TP_LX] = 0;
        par[0][TP_LX2] = 64;
        loud = 0.0f;
        for (b = 0; b < 100; b++) {
            float p = block(N, &finite);
            if (p > loud)
                loud = p;
        }
        check("drift: a 100 % amount on a volume of 0 only adds (audible)", quiet < 1e-4f && loud > 0.01f && finite);
        par[0][TP_LAMT] = 0;
        for (b = 0; b < 40; b++)
            block(N, &finite);
        check("drift: amount 0 adds nothing", block(N, &finite) < 1e-4f);
    }
    /* pump: source, hold, release */
    {
        float a, c, held, rel;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_PUMP;
        par[0][TP_LSPEED] = 3;                   /* source: track 4 */
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = 0;                    /* hold 1 ms */
        par[0][TP_LX] = 76;                      /* release about 250 ms */
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 40; b++)
            block(N, &finite);
        a = block(N, &finite);
        synth_duck_trigger(S, 5);
        block(N, &finite);
        c = block(N, &finite);
        check("a pump trigger from another source does nothing", c > a * 0.9f);
        synth_duck_trigger(S, 3);
        block(N, &finite);                       /* the gain ramps down inside this block */
        c = block(N, &finite);
        check("a pump trigger from its source drops the level", c < a * 0.3f);
        for (b = 0; b < 172; b++)
            c = block(N, &finite);
        check("the pump recovers after its release", c > a * 0.8f);
        par[0][TP_LDEST] = 115;                  /* hold about 3 s */
        synth_duck_trigger(S, 3);
        for (b = 0; b < 172; b++)
            held = block(N, &finite);
        check("a long hold keeps the pump down a second later", held < a * 0.3f);
        par[0][TP_LDEST] = 0;
        par[0][TP_LX] = 0;                       /* release 1 ms */
        for (b = 0; b < 172 * 4; b++)
            block(N, &finite);
        synth_duck_trigger(S, 3);
        block(N, &finite);
        for (b = 0; b < 8; b++)
            rel = block(N, &finite);
        check("a short release lets go within 50 ms", rel > a * 0.8f);
        par[0][TP_LSPEED] = DUCK_METRO;
        par[0][TP_LX] = 76;
        synth_duck_trigger(S, DUCK_METRO);
        block(N, &finite);
        c = block(N, &finite);
        check("the metronome (source 10) pumps too", c < a * 0.3f);
    }

    /* perf: mute, pitch */
    reset();
    sound_default(par[0], EG_KNIT);
    synth_note_on(S, 0, 48, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    synth_perf(S, 0)->mute = 1;
    for (b = 0; b < 20; b++)
        block(N, &finite);
    check("perf mute silences the track (voices keep running)", block(N, &finite) < 1e-4f && synth_sounding(S, 0, NVOICE));
    synth_perf(S, 0)->mute = 0;

    /* stereo engines differ between the sides, mono ones do not */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_E3] = 3;                               /* (a unison: a voice is stereo when it has one and a width) */
    par[0][TP_E4] = 100;
    par[0][TP_PAN] = 64;
    synth_note_on(S, 0, 48, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    {
        int i, d = 0;
        block(N, &finite);
        for (i = 0; i < N; i++)
            d |= L[i] != R[i];
        check("knit with width up: the sides differ", d);
        par[0][TP_E4] = 0;
        for (b = 0; b < 20; b++)
            block(N, &finite);
        block(N, &finite);
        d = 0;
        for (i = 0; i < N; i++)
            d |= L[i] != R[i];
        check("knit with width at 0, centred: the sides are the same", !d);
    }

    /* a drumline track takes no synth voice */
    reset();
    sound_default(par[0], EG_DRUMLINE);
    synth_note_on(S, 0, 60, 100, 0, 1);
    check("a drumline track takes no synth voice", synth_voices_used(S) == 0);

    /* splitting by voices and by frames changes nothing */
    {
        static float L2[N], R2[N], S12[N], S22[N];
        static float Lr[N], Rr[N];
        static uint8_t mem2[SYNTH_BYTES];
        int same = 1, i;
        reset();
        for (t = 0; t < NTRK; t++) {
            /* (cane keeps its models' state in slots outside the synth's, which this copies: knit on its track) */
            load_preset(t, preset_first(t == EG_CANE ? EG_KNIT : t) + 3);
            par[t][TP_LTYPE] = (uint8_t)(t & 1 ? LT_WOBBLE : LT_WAVE);
            par[t][TP_LDEST] = (uint8_t)(t & 1 ? 100 : LD_FILTER);
            par[t][TP_LAMT] = 100;
            par[t][TP_LSPEED] = 50;
            par[t][TP_LX] = (uint8_t)(t & 1 ? 20 : 0);
            par[t][TP_FTYPE] = (uint8_t)(t % NFT);
        }
        for (k = 0; k < 16; k++)
            synth_note_on(S, k % NTRK, 40 + k * 2, 90 + k, 0, (uint32_t)k);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        synth_note_on(S, 0, 100, 100, 0, 77);   /* a steal in flight */
        memcpy(mem2, mem, SYNTH_BYTES);          /* the same state twice (par is shared) */
        /* A: one range, one block */
        memset(L, 0, sizeof L);
        memset(R, 0, sizeof R);
        memset(S1, 0, sizeof S1);
        memset(S2, 0, sizeof S2);
            synth_prepare(S, N);
        synth_render(S, 0, NVOICE, L, R, S1, S2, N);
        memcpy(Lr, L, sizeof L);
        memcpy(Rr, R, sizeof R);
        /* B: two voice ranges */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, N);
        synth_render(S, 0, 8, L2, R2, S12, S22, N);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, N);
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("voices 0..8 + 8..16 sum bit-identically to 0..16", same);
        /* the other core's half into its own buffers, added after: the same within float rounding */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(L, 0, sizeof L);
        memset(R, 0, sizeof R);
        synth_prepare(S, N);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, N);
        synth_render(S, 0, 8, L, R, S12, S22, N);
        same = 1;
        for (i = 0; i < N; i++)
            if (fabs_f(L2[i] + L[i] - Lr[i]) > 1e-6f || fabs_f(R2[i] + R[i] - Rr[i]) > 1e-6f)
                same = 0;
        check("the halves in separate buffers, summed, match within 1e-6", same);
        /* C: 100 + 156 frames */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, 100);
        synth_render(S, 0, NVOICE, L2, R2, S12, S22, 100);
        synth_prepare(S, 156);
        synth_render(S, 0, NVOICE, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        same = 1;
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("100 + 156 frames render bit-identically to 256", same);
        /* and the two together, with one prepare for both renders */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, N);
        synth_render(S, 0, 8, L2, R2, S12, S22, 100);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, 100);
        synth_render(S, 0, 8, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        synth_render(S, 8, NVOICE, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        same = 1;
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("ranges and frame splits combined, one prepare", same);
    }

    {   /* the sample engine's loop page: the piano looped from its attack to near its tail, crossfaded at the
         * point (no step: 0.061 without the crossfade) */
        int finite = 1, piano = 0;
        float worst = 0.0f, typ = 0.0f, x1 = 0.0f, x2 = 0.0f;
        for (int k = 0; k < smp_slots(); k++)
            if (smp_get(k) && !strcmp(smp_get(k)->name, "piano"))
                piano = k;
        reset();
        sound_default(par[0], EG_SAMPLE);
        par[0][TP_E1] = (uint8_t)piano;
        par[0][TP_E4] = SM_LOOP;
        par[0][TP_A] = 0;
        par[0][TP_S] = 127;
        par[0][TP_CUT] = 127;
        par[0][TP_X1] = 6;                            /* the loop from the attack ... */
        par[0][TP_X2] = 110;                          /* ... to near the tail: each crossing a jump, quiet to loud */
        synth_note_on(S, 0, 60, 100, 0, 1);
        for (int b = 0; b < 2800; b++) {
            block(32, &finite);
            for (int i = 0; i < 32; i++) {
                float x = (L[i] + R[i]) * 0.5f, d2 = fabsf(x - 2.0f * x1 + x2);
                if (b > 400) {
                    worst = d2 > worst ? d2 : worst;
                    typ += d2;
                }
                x2 = x1;
                x1 = x;
            }
        }
        synth_note_off(S, 0, 1);
        typ /= 2399.0f * 32.0f;
        {
            char what[128];
            sprintf(what, "the sample's loop page: a loop crossfaded, its worst bend %.4f (typical %.5f)",
                    (double)worst, (double)typ);
            check(what, finite && worst < typ * 40.0f);
        }
    }
    {   /* the sample changed while a loop crosses its point (a tester scrolling the samples: all sound gone until a
         * restart): the crossing's other half read from where the old loop's start was, maybe outside the new loop;
         * the stack filled with NaN before each block, so a frame the crossing leaves unwritten shows */
        int finite = 1, ns = smp_factory(), sw = 0;
        float worst = 0.0f;
        reset();
        sound_default(par[0], EG_SAMPLE);
        par[0][TP_E4] = SM_LOOP;
        par[0][TP_A] = 0;
        par[0][TP_S] = 127;
        par[0][TP_CUT] = 127;
        synth_note_on(S, 0, 72, 100, 0, 1);
        for (int b = 0; b < 6000; b++) {
            if (b % 7 == 0) {                         /* scrolled: the next sample, its loop page moved too */
                sw++;
                par[0][TP_E1] = (uint8_t)(sw % ns);
                par[0][TP_X1] = (uint8_t)(sw * 37 % 120);
                par[0][TP_X2] = (uint8_t)(sw * 53 % 128);
            }
            stack_nan();
            float pk = block(32, &finite);
            worst = pk > worst ? pk : worst;
        }
        synth_note_off(S, 0, 1);
        {
            char what[128];
            sprintf(what, "the sample scrolled while it loops: finite (%d), its loudest %.2f", finite, (double)worst);
            check(what, finite && worst < 8.0f);
        }
    }
    {   /* the shared LFO (GLO's LFO page, the conductor's row): a 4 Hz square on T1's volume swings its level;
         * T2, not routed, stays as it is */
        float lo[2] = {1e9f, 1e9f}, hi[2] = {0.0f, 0.0f};
        char what[128];
        int finite = 1;
        for (int pass = 0; pass < 2; pass++) {
            reset();
            par[NTRK][TP_LTYPE] = 1 + GS_SQUARE;
            par[NTRK][TP_LSPEED] = 96;               /* (free: ~3.4 Hz) */
            par[NTRK][TP_LAMT] = 127;
            par[NTRK][TP_LDEST] = GD_VOL;
            par[NTRK][TP_LX] = 1;                    /* T1 only */
            par[pass][TP_A] = 0;                     /* (held flat: only the LFO moves it) */
            par[pass][TP_S] = 127;
            par[pass][TP_LTYPE] = LT_OFF;
            synth_note_on(S, pass, 60, 100, 0, 1);
            for (int b = 0, acc = 0; b < 600; b++) {
                static float e2;                         /* (eight blocks' energy: longer than C4's cycle) */
                block(32, &finite);
                e2 += last_rms * last_rms;
                if (++acc == 8) {
                    float r = sqrtf(e2 / 8.0f);
                    if (b > 100) {
                        lo[pass] = r < lo[pass] ? r : lo[pass];
                        hi[pass] = r > hi[pass] ? r : hi[pass];
                    }
                    e2 = 0.0f;
                    acc = 0;
                }
            }
            synth_note_off(S, pass, 1);
        }
        memset(par[NTRK], 0, NTP);
        sprintf(what, "the shared LFO: T1 routed swings %.3f .. %.3f, T2 not %.3f .. %.3f", (double)lo[0], (double)hi[0],
                (double)lo[1], (double)hi[1]);
        check(what, finite && lo[0] < hi[0] * 0.3f && lo[1] > hi[1] * 0.7f);   /* (T2: knit's own drift) */
    }
    char_tests();
    knit_balance_tests();
    knit_osc2_tests();
    knit_mod_tests();
    rayon_ops_tests();
    knit_analog_tests();
    tulle_tests();
    lace_tests();
    tartan_tests();
    bus_split_tests();
    insert_tests();
    lowcut_tests();
    preset_table_tests();
    kit_char_tests();
    sample_tests();
    slice_tests();
    custom_slice_tests();
    track_points_tests();
    steal_points_tests();
    change_points_tests();
    bank_ncut = 0;
    breaks_attach();
    reset();
    acid_tests();
    bench();
    bench_char();
    printf("%s\n", bad ? "SYNTH TESTS FAILED" : "all synth tests passed");
    return bad != 0;
}
