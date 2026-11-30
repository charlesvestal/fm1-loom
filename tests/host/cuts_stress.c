/* SPDX-License-Identifier: MPL-2.0 */
/* A track's slice points edited (app/cuts.c, as the FM-1 runs it) while both cores play them. Three threads stand for the
 * FM-1's three: the main loop edits; the first core's audio interrupt renders; the second core renders the voices it is
 * handed, and is waited for before the interrupt returns (engine.c, as cuts.c's argument says). plat_lock and the
 * interrupt exclude each other (a mutex: as on one core with the interrupts off, where neither can start inside the
 * other); the job's number is passed as fm1_cpu1_run passes it (its csyncs: release and acquire). Each set of points
 * holds its own checksum in its unused bytes, read by both cores before and after a job, so half of an edit shows even
 * without a thread sanitizer. cuts_stress.sh runs it under ASan and UBSan, and under TSan where that runs.
 *   -DNOLOCK: plat_lock does nothing (the test must then fail)
 *   -DPICTURE: the main loop also reads where the voice plays, as the picture does without a lock (synth_slice_now: on
 *              purpose, a torn read draws one odd frame; TSan reports it) */
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pattern.h"                             /* (before synth.h: its LOCK_NONE) */
#include "sample.h"
#include "synth.h"

int engine_cuts_room(int trk);
smp_pts_t engine_cuts_pts(int trk, const smp_t *s, int *from);
void engine_cuts_get(int trk, cuts_t *c);
int engine_cuts_set(int trk, const cuts_t *c);
void engine_cuts_refs(int on);

static patterns_t pats;
static pthread_mutex_t irq = PTHREAD_MUTEX_INITIALIZER;
static atomic_int waiting;                       /* an edit waits (relaxed: it orders nothing, so it hides no race) */
uint32_t plat_lock(void);
void plat_unlock(uint32_t f);
uint32_t plat_lock(void)
{
#ifndef NOLOCK
    atomic_fetch_add_explicit(&waiting, 1, memory_order_relaxed);
    pthread_mutex_lock(&irq);
    atomic_fetch_sub_explicit(&waiting, 1, memory_order_relaxed);
#endif
    return 1;
}
void plat_unlock(uint32_t f)
{
    (void)f;
#ifndef NOLOCK
    pthread_mutex_unlock(&irq);
#endif
}
#include "../../app/cuts.c"
#include "bank.h"

#define NT 4                                     /* tracks that play slices */
#define N 64
static union { uint8_t b[SYNTH_BYTES]; float f; void *p; } smem;
static synth_t *const S = (synth_t *)(void *)&smem;
static uint8_t par[NTRK + 1][NTP];
static float L0[N], R0[N], A0[N], B0[N], L1[N], R1[N], A1[N], B1[N];
static atomic_uint job, finished, stop, stop1;     /* (stop1: the second core's, once the first has no job out) */
static atomic_int torn, notfinite;
static unsigned blocks, edits, frames_heard;
static unsigned n_job;

static float gen(int i) { return (float)((i * 7919 % 20001) - 10000); }
static void seal(cuts_t *c)                      /* the checksum in the last byte (points of 31 slices at most) */
{
    uint32_t h = 17;
    for (int i = 0; i < 63; i++)
        h = h * 31u + c->v[i];
    c->v[63] = (uint8_t)(h >> 8);
}
static uint32_t look(void)                       /* every track's points whole? -> a sum of them all */
{
    uint32_t all = smp_gen;
    for (int t = 0; t < NT; t++) {
        const uint8_t *v = synth_cuts[t];
        uint32_t h = 17;
        for (int i = 0; v && i < 63; i++)
            h = h * 31u + v[i];
        if (v && (v[63] != (uint8_t)(h >> 8) || v[0] < 2 || v[0] > 31))
            atomic_fetch_add(&torn, 1);
        all = all * 31u + (v ? h : 1u);
    }
    return all;
}
static void *core1(void *x)
{
    unsigned done = 0, r;
    (void)x;
    while (!atomic_load_explicit(&stop1, memory_order_acquire)) {
        uint32_t was;
        r = atomic_load_explicit(&job, memory_order_acquire);
        if (r == done)
            continue;
        was = look();
        synth_render_on(S, 1, 0, NVOICE / 2, L1, R1, A1, B1, n_job);
        if (look() != was)
            atomic_fetch_add(&torn, 1);
        done = r;
        atomic_store_explicit(&finished, r, memory_order_release);
    }
    return 0;
}
static void *core0_irq(void *x)
{
    unsigned k, r = 99, tag = 1;
    (void)x;
    for (k = 1; !atomic_load_explicit(&stop, memory_order_acquire); k++) {
        unsigned n, i;
        uint32_t was;
        while (atomic_load_explicit(&waiting, memory_order_relaxed))
            sched_yield();
        pthread_mutex_lock(&irq);
        r = r * 1103515245u + 12345u;
        n = 1u + (r >> 16) % N;
        memset(L0, 0, sizeof L0), memset(R0, 0, sizeof R0), memset(A0, 0, sizeof A0), memset(B0, 0, sizeof B0);
        memset(L1, 0, sizeof L1), memset(R1, 0, sizeof R1), memset(A1, 0, sizeof A1), memset(B1, 0, sizeof B1);
        if (k % 5 == 0)
            synth_note_on(S, (int)(r >> 8) % NT, 30 + (int)(r >> 12) % 60, 100, 0, tag++);
        synth_prepare(S, n);
        was = look();
        n_job = n;
        atomic_store_explicit(&job, k, memory_order_release);
        synth_render_on(S, 0, NVOICE / 2, NVOICE, L0, R0, A0, B0, n);
        while (atomic_load_explicit(&finished, memory_order_acquire) != k)
            ;
        if (look() != was)
            atomic_fetch_add(&torn, 1);
        for (i = 0; i < n; i++) {
            float y = L0[i] + L1[i];
            if (!(y < 1e3f && y > -1e3f))
                atomic_fetch_add(&notfinite, 1);
            frames_heard += y != 0.0f;
        }
        blocks++;
        pthread_mutex_unlock(&irq);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const unsigned want = argc > 1 ? (unsigned)atoi(argv[1]) : 30000u;
    unsigned r = 1, k;
    const smp_t *sm;
    pthread_t t0, t1;
    bank_reset();
    bank_add("noise", gen, 16384, 60, 0, SMP_RATE);
    bank_seal();
    bank_attach();
    smp_user_scan();
    sm = smp_get(smp_factory());
    for (k = 0; k < NTRK + 1; k++)
        sound_default(par[k], k < NT ? EG_SLICE : EG_KNIT);
    for (k = 0; k < NT; k++) {
        par[k][TP_E1] = (uint8_t)smp_factory();
        par[k][TP_E2] = SL_CUSTOM;
        par[k][TP_VMODE] = (uint8_t)(k % 3);
        par[k][TP_E3] = (uint8_t)(58 + k * 4);
    }
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    patterns_init(&pats);
    if (!sm || sm->n < 4096) {
        printf("FAIL no sample\n");
        return 1;
    }
    pthread_create(&t1, 0, core1, 0);
    pthread_create(&t0, 0, core0_irq, 0);
    for (edits = 0; edits < want; edits++) {     /* the main loop */
        const int t = (int)(r >> 9) % NT;
        cuts_t c;
        r = r * 1103515245u + 12345u;
        if (edits % 97 == 0) {                   /* a project loaded: the lanes gone while nothing points at them */
            engine_cuts_refs(0);
            memset(pats.lane, 0xA5, sizeof pats.lane);
            patterns_init(&pats);
            k = (unsigned)lane_alloc(pats.lane, (int)LANE_CUTS + t, 0, LANE_CUT);
            c.v[0] = 0;
            cuts_edit(&c, CE_START, 0, 8, sm->n);
            c.v[1] = smp_check(sm);
            seal(&c);
            memcpy(pats.lane[k].val, c.v, NSTEP);
            engine_cuts_refs(1);
        } else if (r >> 29 == 0) {
            c.v[0] = 0;
            engine_cuts_set(t, &c);
            for (k = 0; k < NSTEP; k++)          /* (its lane's place taken by a lock, written as a step's is) */
                pats.lane[lane_alloc(pats.lane, 0, 1, TP_CUT)].val[k] = (uint8_t)r;
            lane_clear(pats.lane, lane_find(pats.lane, 0, 1, TP_CUT));
        } else {
            c.v[0] = 0;
            cuts_edit(&c, CE_START, 0, 2 + (int)(r >> 20) % 29, sm->n);
            for (k = 0; k < 4; k++) {
                cuts_t d = c;
                if (cuts_edit(&d, CE_ADD + (int)(r >> (8 + k)) % 3, 1, (int)(r % 4001u) - 2000, sm->n) == CE_OK && d.v[0] < 32)
                    c = d;
            }
            c.v[1] = smp_check(sm);
            seal(&c);
            if (engine_cuts_set(t, &c)) {
                printf("FAIL no lane\n");
                return 1;
            }
        }
#ifdef PICTURE
        {
            int sl;
            int32_t pos;
            synth_slice_now(S, t, &sl, &pos);
        }
#endif
        if (edits % 64 == 0)                     /* (time for a block to come in between) */
            for (volatile int w = 0; w < 3000; w++)
                ;
    }
    atomic_store_explicit(&stop, 1, memory_order_release);
    pthread_join(t0, 0);
    atomic_store_explicit(&stop1, 1, memory_order_release);
    pthread_join(t1, 0);
    printf("%u edits, %u blocks on both cores, %u frames heard; half an edit seen %d times, %d not finite\n", edits, blocks,
           frames_heard, atomic_load(&torn), atomic_load(&notfinite));
    k = atomic_load(&torn) || atomic_load(&notfinite) || blocks < 200 || frames_heard < 1000;
    printf(k ? "FAIL\n" : "all passed\n");
    return (int)k;
}
