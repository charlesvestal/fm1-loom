/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 audio engine; see engine.h. The shape is X0X's: a command queue from the main loop, the
 * sequencer stepped sample-accurately between renders, one stretch of frames rendered as the first
 * core's part plus the second core's job, summed in one fixed order so a device with one core and a
 * device with two produce the same samples, then the sends, the two FX tracks, the master.
 *
 * Who owns which bytes: the synth reads the project's par[] arrays directly (synth_init takes the
 * pointer; the main loop writes bytes). The drumlines and the FX tracks read the engine's
 * own copy (epar), so a parameter lock can override a knob without touching the project's value,
 * and the knob's value returns when the lock ends. The sequencer is only ever stepped here. */
#include "engine.h"
#include "miditime.h"
#include "plat.h"
#include "app.h"
#include "fastmath.h"

#define POOL PLAT_POOL
/* the FX and the master run from RAM (tools/size_fns.py RAM_DSP): out of a direct call's reach from the XIP
 * window, so they are called through a pointer the compiler cannot fold */
static inline void *dsp_far(void *p) { void *volatile q = p; return q; }
#define DSP_FAR(fn) ((__typeof__(&fn))dsp_far((void *)&fn))

/* time per stage of the render, in plat_cycles() units: running totals (wrapping; the Status page
 * takes differences) and the frames rendered */
#if LOOM_DIAG                                      /* (a release leaves the profiler out: diag.h) */
volatile uint32_t eng_prof[ENG_PROF_N], eng_prof_frames, eng_prof_worst[ENG_PROF_N];
volatile uint32_t eng_vworst[NVOICE + 2];          /* (engine.h) */
volatile uint8_t eng_prof_reset;
volatile uint32_t eng_prof_drum[NTRK];
static uint32_t prof_block0[ENG_PROF_N];
#if LOOM_TRACE
uint16_t trace[TRACE_N][TRACE_K], trace_worst[TRACE_N][TRACE_K];   /* (engine.h) */
static uint32_t trace_w, trace_take;
#endif
#define PROF_T(v) uint32_t v = plat_cycles()
#define PROF_ADD(k, t0) (eng_prof[k] += plat_cycles() - (t0))
#define PROF_DO(x) x                                /* a profiler-only statement */
#define PROF_NOW() plat_cycles()
/* the detail (engine.h PD_*): a part's time since t, and t moved on to now (one clock read) */
volatile uint32_t eng_pd[ENG_PD_N];
volatile uint16_t eng_pd_worst[ENG_PD_N], eng_pd_max[ENG_PD_N];
static uint32_t pd_block0[ENG_PD_N] PLAT_SPARE;          /* (NOINIT's spare room: outside the SRAM budget) */
_Static_assert(PD_MFILT - PD_MGROUPS == MP_MFILT - MP_GROUPS && PD_MC2 == PD_MGROUPS + MP_N, "the master's parts (fx.h MP_*)");
#if LOOM_TRACE
#define PD_LAP(k, t) do { uint32_t t_ = plat_cycles(); eng_pd[k] += t_ - (t); (t) = t_; } while (0)
#define PD_ADD(k, v) (eng_pd[k] += (v))
#else
#define PD_LAP(k, t) ((void)(t))
#define PD_ADD(k, v) ((void)(v))
#endif
#else
#define PROF_T(v) uint32_t v = 0u
#define PROF_ADD(k, t0) ((void)(t0))
#define PROF_DO(x)
#define PROF_NOW() 0u
#define PD_LAP(k, t) ((void)(t))
#define PD_ADD(k, v) ((void)(v))
#endif

/* ---------------------------------------------------------------- state --- */
seq_t seq LOOM_CR;
volatile uint8_t eng_step[NSEQT];
volatile uint16_t eng_peak[NALLTRK];
volatile uint8_t eng_drum_hit[NDRUM];
volatile int8_t eng_hit_trk;
volatile uint8_t eng_midi_hit[NTRK];
volatile uint8_t eng_voices, eng_voices_max = NVOICE;
volatile uint32_t eng_guard_count;
volatile uint8_t eng_usb_stereo;
volatile uint32_t eng_acid_lite_count;
volatile uint32_t eng_punch_drum, eng_punch_mel;
volatile float eng_pump_db;
volatile float eng_clip;
volatile uint8_t eng_scene_now, eng_scene_cue = 0xFF;
int16_t eng_scope[SCOPE_N];
volatile uint32_t eng_scope_w;
volatile uint16_t eng_quiet;

/* the units, in the pool (their structs are opaque: a byte array each, 8-aligned for their floats) */
static uint8_t synth_mem[SYNTH_BYTES] POOL __attribute__((aligned(8)));
/* drumline units: NDL of them for the pool's sake (three drum tracks at once; a fourth drum track stays silent,
 * eng_kit_silent, until one of the others changes engine: dl_rehome). Three, not four, since step_t grew to twelve
 * bytes. */
#define NDL 3
static uint8_t dl_mem[NDL][DRUMLINE_BYTES] PLAT_SPARE __attribute__((aligned(8)));   /* (the kits: in NOINIT's spare
                                                       * room, outside the SRAM budget) */
static uint8_t dl_slot[NTRK];                              /* the unit a drum track owns, 0xFF none */
static uint8_t dl_owner[NDL];                              /* the track owning each unit, 0xFF free */
static uint8_t fx_mem[2][FXSLOT_BYTES] POOL __attribute__((aligned(8)));
static uint8_t mst_mem[MASTER_BYTES] __attribute__((aligned(8)));
#define SY ((synth_t *)(void *)synth_mem)
#define DL(t) ((drumline_t *)(void *)dl_mem[dl_slot[t]])
static int dl_take(int t)                                  /* a free unit for track t: 1 = got one */
{
    int k;
    if (dl_slot[t] != 0xFFu)
        return 1;
    for (k = 0; k < NDL; k++)
        if (dl_owner[k] == 0xFFu) {
            dl_owner[k] = (uint8_t)t;
            dl_slot[t] = (uint8_t)k;
            return 1;
        }
    return 0;
}
static void dl_drop(int t)
{
    if (dl_slot[t] != 0xFFu) {
        dl_owner[dl_slot[t]] = 0xFF;
        dl_slot[t] = 0xFF;
    }
}
#define FXS(k) ((fxslot_t *)(void *)fx_mem[k])
#define MST ((master_t *)(void *)mst_mem)
/* the sends' memory and the master's: the one pool's (dsp/efx.h efx_pool), first (pool_sends) */
static uint8_t pool_fresh;                        /* blocks the pool starts over (a project loaded: engine_pool_fresh) */

/* the engine's parameter copy (drumlines, FX read it; locks override it) and the project's
 * contiguous array (app.h proj_par: the synth and the sequencer read that one) */
static uint8_t epar[NALLTRK][NTP];
static void dl_init(int t)                                 /* track t's unit set up again for its kit */
{
    drumline_init(DL(t), epar[t]);
    drumline_cs(DL(t), dl_slot[t]);                        /* (its sample caches' card streams: the unit's own) */
}
#if FM1B_SD
_Static_assert(NDL * 4 == CS_NKIT, "synth.h CS_NKIT: a card stream for each kit unit's 4 sample caches (drumline.c NDSC)");
#endif
static uint8_t (*ppar)[NTP];
static uint8_t lock_on[NALLTRK][NTP / 8 + 1];     /* bit: the parameter is under a lock */
static uint8_t eng_drum[NTRK];                     /* the track's engine is the drumline (ISR's view) */
static uint32_t metro_left;                       /* the metronome's click: samples left, phase, rate */
static float metro_ph, metro_inc;
static int16_t bend_c[NTRK];                      /* the bend component's cents, per track */
/* MIDI for the main loop (midicc.c): every CC, Program Change and the master channel's note-ons, and every track's
 * notes for the track on the screen (midicc.c key_midi), raw USB-MIDI
 * packets; the interrupt writes, the main loop reads (engine_cc_take); full, the newest is dropped. 64 is about
 * 17 ms of a busy controller's CCs between two UI frames (longer during a flash write) */
#define CCQ 64u
static volatile uint32_t ccq[CCQ];
static volatile uint8_t ccq_w, ccq_r;
static void ccq_put(uint32_t pkt)
{
    uint8_t w = ccq_w;
    if ((uint8_t)(w - ccq_r) >= ((pkt >> 12 & 15u) == 0xBu ? CCQ - 16u : CCQ))   /* (CCs leave room for notes: an off
                                                     * lost would hold its throw) */
        return;
    ccq[w % CCQ] = pkt;
    ccq_w = (uint8_t)(w + 1u);
}
int engine_cc_take(uint32_t *pkt)
{
    uint8_t r = ccq_r;
    if (r == ccq_w)
        return 0;
    *pkt = ccq[r % CCQ];
    ccq_r = (uint8_t)(r + 1u);
    return 1;
}
static uint8_t perf_tail[NTRK], perf_mute[NTRK];  /* the drum tracks' punch state (the synth's perf_t is the synth's) */
static int8_t perf_pan[NTRK];
static int8_t perf_pan_base[NTRK];                /* the sequencer's pan offset (the arp's stereo), under the LFO */
static uint8_t dl_punch_hp[NTRK];                 /* a drum track under the punch filter (its dynamic filter raised) */
static float pan_lfo_ph;                          /* the punch pan LFO, ~2 Hz */
static float vib_ph;                              /* the punch vibrato, 6 Hz */

/* the second core */
static int (*c2_run)(void (*)(uint32_t), uint32_t);
static int (*c2_wait)(void);
void engine_set_core2(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void))
{
    c2_run = run;
    c2_wait = wait;
    plat_bta_job_keep(1);                                  /* (Bluetooth audio's frames: fx_job_timed's) */
}
int engine_slice_at(int trk, synth_slice_t *q)
{
    return trk >= 0 && trk < NTRK && synth_slice_at(SY, trk, q);
}
int engine_slot_room(int trk, int q) { return !synth_slot_wait(SY, trk * 2 + q); }
int engine_tulle_grains(int trk, int32_t *pos, uint8_t *lvl, int max)
{
    return trk >= 0 && trk < NTRK ? synth_tulle_grains(SY, trk, pos, lvl, max) : 0;
}
void engine_sound_new(int trk) { synth_sound_new(trk); }
int engine_core2_state(void)
{
    if (!c2_run)
        return 0;
    if (plat_cpu2_barred())
        return 3;
    return plat_cpu2_on() ? 1 : 2;
}

/* ------------------------------------------------------- overload guard --- */
/* before the audio is lost the synth plays eight voices instead of sixteen (the quietest end early). fm1-base renders a
 * block ahead: a block past 100 % ends late, the next ones catch up, and a half is lost only once the lateness reaches a
 * whole block. So the guard follows that lateness (the loads past 100 %, summed; a block under it takes its spare off):
 * GUARD_LATE % of a block trips it. A load averaging over GUARD_ON_SLOW % (64 blocks, ~0.4 s) does too: the main loop
 * (the screen, the card's streams) gets what the render leaves. Spikes, and runs of them it can catch up with, do not.
 * (Until 2026-12-22 the average of 16 blocks over 85 % tripped it: a song at 67 %, reaching 84.6 in its busiest tenth
 * of a second, had 15 points left before a loss, measured on an FM-1.) While Bluetooth audio streams that older rule
 * holds: its encoder and radio need the time too.
 * It lets go a step at a time: once the average has stayed under 80 % for a second, two voices more, and so on each
 * further second (8, 10 .. 16: the load the voices bring back is measured on the way); a trip on the way starts again
 * from eight. The platform reports each block's load after rendering it (same context as engine_render); the change is
 * made at the start of the next block. */
#define GUARD_LATE 40u
#define GUARD_ON_SLOW 90u
#define GUARD_ON_BT 85u
#define GUARD_OFF 80u                                     /* (70 until 2026-12-14: a song at 81 % never came back) */
#define GUARD_STEP_FRAMES 44100u
#define GUARD_VOICES 8
static uint8_t guard_on, guard_applied, guard_cap = NVOICE;
static uint32_t guard_avg_q8, guard_slow_q8, guard_late, guard_calm, guard_frames;   /* (guard_late: % of a block) */
/* before it, the acid engine's 303s (dsp/bass303.c, X0X's guard): a block over ACID_LITE_ON % and they render without
 * their oversampling from the next block (about half their cost; some aliasing on bright, resonant notes), until a
 * second has passed with every block under ACID_LITE_OFF %. A single block's spike is enough: the switch costs nothing
 * and is not heard in a mix, where the voice cap would be. Tulle the same: each core 8 grains at most, not 20 (synth.c
 * TL_LITE_HALF: its clouds thinner, at their level; the voice cap leaves a tulle chord's few voices be) */
#define ACID_LITE_ON 95u
#define ACID_LITE_OFF 85u
static uint8_t acid_lite, acid_lite_applied;
static uint32_t acid_calm;
static uint32_t la_pct;                                   /* the last block's look-ahead run, % of its time */
void engine_load(uint32_t pct)
{
    uint32_t frames = guard_frames;
    const int bt = plat_bta_streams();
    guard_frames = 0;
    /* (the note-start check, synth.c find_voice: the last block's load without its look-ahead run, which was the
     * next block's sequencing: else a block before a section change, carrying it, has the chord's notes steal) */
    synth_load_hint(SY, pct > la_pct ? pct - la_pct : 0u, bt);
    if (pct > ACID_LITE_ON) {
        if (!acid_lite)
            eng_acid_lite_count++;
        acid_lite = 1;
        acid_calm = 0;
    } else if (acid_lite && pct >= ACID_LITE_OFF) {
        acid_calm = 0;
    } else if (acid_lite && (acid_calm += frames) >= 44100u) {
        acid_lite = 0;
    }
    guard_avg_q8 = (guard_avg_q8 * 15u + pct * 256u) / 16u;
    guard_slow_q8 = (guard_slow_q8 * 63u + pct * 256u) / 64u;
    const uint32_t late = guard_late + pct > 100u ? guard_late + pct - 100u : 0u, avg = bt ? guard_avg_q8 : guard_slow_q8;
    guard_late = late > 100u ? 0u : late;            /* (past a block: a half lost, the next dropped too: caught up) */
    if (bt ? avg > GUARD_ON_BT * 256u : late >= GUARD_LATE || avg > GUARD_ON_SLOW * 256u) {
        if (!guard_on || guard_cap > GUARD_VOICES)
            eng_guard_count++;                       /* a trip (or one on the way back) */
        guard_on = 1;
        guard_cap = GUARD_VOICES;
        guard_calm = 0;
    } else if (!guard_on) {
        return;
    } else if (avg >= GUARD_OFF * 256u) {
        guard_calm = 0;
    } else if ((guard_calm += frames) >= GUARD_STEP_FRAMES) {
        guard_calm = 0;
        guard_cap = (uint8_t)(guard_cap + 2u);
        if (guard_cap >= NVOICE) {
            guard_cap = NVOICE;
            guard_on = 0;
        }
    }
}
static void guard_apply(void)
{
    if (acid_lite != acid_lite_applied) {
        acid_lite_applied = acid_lite;
        synth_acid_lite(SY, acid_lite);
    }
    {
        uint8_t cap = guard_on ? guard_cap : NVOICE;
        if (cap == guard_applied)
            return;
        guard_applied = cap;
        eng_voices_max = cap;
        synth_limit(SY, eng_voices_max);
    }
}

/* ------------------------------------------------------- command queue --- */
/* uint32 commands, single producer (main loop) / single consumer (audio ISR): type:4 | a:8 | b:8 | c:12 (C_PARAM: b
 * the parameter's low eight bits, c its value and, at bit 8, its ninth: synth.h NTP) */
enum { C_PARAM, C_ALL, C_KEY, C_KEYS_OFF, C_PUNCH, C_BRAIN_KEY, C_MASTER, C_PANIC,
       C_METRO, C_TEMPO, C_GROOVE, C_SCENE, C_POOL, C_NOP };     /* at most sixteen: the type is four bits */
#define CQ 512u
static uint32_t cq[CQ];
static volatile uint32_t cq_w, cq_r;

static __attribute__((noinline)) void cq_put(uint32_t type, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t f = plat_lock();         /* (two writers: the main loop and the keys' tick, ui.c app_tick, which may
                                       * come in between: one at a time) */
    uint32_t w = cq_w;
    if (w - cq_r < CQ) {              /* (full: dropped, a knob flood; the project still has the value) */
        cq[w % CQ] = (type << 28) | ((a & 0xFFu) << 20) | ((b & 0xFFu) << 12) | (c & 0xFFFu);
        __asm__ volatile("" ::: "memory");
        cq_w = w + 1;
    }
    plat_unlock(f);
}

/* the knob's value into the contiguous array the synth and the sequencer read (one byte: safe beside
 * the interrupt), then the command, for what needs doing with it (a kind change, a unit told) */
void engine_set(int trk, int param, int val)
{
    if (trk < 0 || trk >= NALLTRK || param < 0 || param >= NTP)
        return;
    if (val < 0)
        val = 0;
    if (val > 255)
        val = 255;
    ppar[trk][param] = (uint8_t)val;
    cq_put(C_PARAM, (uint32_t)trk, (uint32_t)param & 0xFFu, (uint32_t)val | ((uint32_t)param >> 8) << 8);
}
void engine_set_all(int trk)
{
    int k;
    if (trk < 0 || trk >= NALLTRK)
        return;
    for (k = 0; k < NTP; k++)
        ppar[trk][k] = proj.trk[trk].par[k];
    cq_put(C_ALL, (uint32_t)trk, 0, 0);
}
void engine_key(int trk, int note, int on, int vel)
{
    cq_put(C_KEY, (uint32_t)trk, (uint32_t)note, (uint32_t)((on ? 0x80u : 0u) | ((uint32_t)vel & 0x7Fu)));
}
int engine_key_heard(int note)
{
    return cq_r == cq_w && seq.kq_r == seq.kq_w ? seq.heard[note & 127] : -1;
}
void engine_keys_off(int trk) { cq_put(C_KEYS_OFF, (uint32_t)trk, 0, 0); }
void engine_punch(int fx, int on, int target_trk)
{
    cq_put(C_PUNCH, (uint32_t)fx, (uint32_t)(on != 0), (uint32_t)(target_trk < 0 ? 0xFF : target_trk));
}
void engine_scale_key(int trk, int note, int on)
{
    cq_put(C_KEY, (uint32_t)trk, (uint32_t)note, 0x100u | (on ? 0x80u : 0u));
}
void engine_brain_key(int note, int on) { cq_put(C_BRAIN_KEY, (uint32_t)note, (uint32_t)(on != 0), 0); }
void engine_master(int p, int val)
{
    if (p >= 0 && p < NMS)
        cq_put(C_MASTER, (uint32_t)p, 0, (uint32_t)val);
}
void engine_panic(void) { cq_put(C_PANIC, 0, 0, 0); }
volatile uint8_t eng_amix[NTRK];                  /* (engine.h; bytes and halfwords: written whole, read by the render) */
static volatile uint16_t eng_akeys[NTRK];
void engine_amix(int trk, int st, int keys)
{
    if (trk < 0 || trk >= NTRK)
        return;
    eng_amix[trk] = (uint8_t)st;
    eng_akeys[trk] = (uint16_t)keys;
}
void engine_pool_fresh(void) { cq_put(C_POOL, 0, 0, 0); }
void engine_metronome(int mode) { cq_put(C_METRO, (uint32_t)mode, 0, 0); }
void engine_tempo(int bpm_x10)                  /* 400..3000 fits the command's twelve-bit value */
{
    if (bpm_x10 < 400)
        bpm_x10 = 400;
    if (bpm_x10 > 3000)
        bpm_x10 = 3000;
    cq_put(C_TEMPO, 0, 0, (uint32_t)bpm_x10);
}
void engine_groove(int type)
{
    if (type >= 0 && type < NGROOVE)
        cq_put(C_GROOVE, (uint32_t)type, 0, 0);
}
void engine_scene(int scene, int when)
{
    if (scene >= 0 && scene < NSCENE)
        cq_put(C_SCENE, (uint32_t)scene, (uint32_t)when, 0);
}
void engine_transport(int what)                 /* the sequencer's flags: written from any context */
{
    switch (what) {
    case 0: seq_stop(&seq); break;
    case 1: seq_start(&seq, 0); break;
    case 2: seq_continue(&seq); break;
    default: seq_start(&seq, 1); break;
    }
}

/* --------------------------------------------------------------- mixing --- */
static void glide_set(glide_t *g, float t)
{
    g->tgt = t;
    if (g->cur < 0.0f)
        g->cur = t;
}
/* a balance law: centre is full level on both sides, turning toward a side fades the other out along
 * a quarter cosine; the near side stays at 1 */
static void pan_gains(int pan, float *gl, float *gr)
{
    const float x = tp_pan_pos((float)pan - 64.0f), far = fm_maxf(fm_cosf(fm_fabsf(x) * 1.5707963f), 0.0f);
    *gl = x > 0.0f ? far : 1.0f;
    *gr = x < 0.0f ? far : 1.0f;
}
enum { GL_L, GL_R, GL_SEND, GL_N };
static glide_t trk_glide[NTRK][GL_N];             /* the drum tracks' level and pan (the synth has its own) */
static struct { const float *s; uint32_t pk; glide_t g; } ret[2][2];   /* the FX returns' sides: this stretch's samples, the
                                                   * largest (add_peak), the level */

static float trk_peak[NALLTRK];
static inline uint32_t fmag(float x)                     /* |x|'s bits: in its order (a NaN the largest) */
{
    union { float f; uint32_t u; } v = {x};
    return v.u & 0x7FFFFFFFu;
}
/* fx_add_glide, and src's largest |sample| (its bits: fmag), a NaN passed by: the meters' and the USB audio input's, in the
 * pass that has the samples */
__attribute__((noinline)) static uint32_t add_peak(float *dst, const float *src, glide_t *g, uint32_t n)
{
    const float *const from = src;
    const uint32_t all = n;
    uint32_t p = 0, m;
    const float c = g->cur;
    if (glide_rests(g) && c != 0.0f) {
        for (; n >= 2u; n -= 2u, dst += 2, src += 2) {
            const float a = src[0], b = src[1];
            float x = dst[0], y = dst[1];
            x += a * c;
            y += b * c;
            dst[0] = x;
            dst[1] = y;
            m = fmag(a), p = m > p ? m : p;
            m = fmag(b), p = m > p ? m : p;
        }
        if (n) {
            dst[0] += src[0] * c;
            m = fmag(src[0]), p = m > p ? m : p;
        }
        if (p <= 0x7F800000u)                             /* (no NaN: the largest of all) */
            return p;
    } else                                                /* (on its way, or nothing to add) */
        fx_add_glide(dst, src, g, n);
    for (p = 0, src = from, n = all; n; n--) {
        m = fmag(*src++);
        if (m > p && m <= 0x7F800000u)
            p = m;
    }
    return p;
}
/* a meter after its fader (as the synth's): the louder side's peak (add_peak) times its gain */
static void meter_put(int p, uint32_t pl, uint32_t pr, float gl, float gr)
{
    union { uint32_t u; float f; } a = {pl}, b = {pr};
    a.f = fm_maxf(a.f * gl, b.f * gr);
    if (a.f > trk_peak[p])
        trk_peak[p] = a.f;
}

/* ------------------------------------------------------------- params --- */
/* a drum track's Filter page into its drumline (engine.h: the dynamic filter's four values, forced on
 * with a raised low cut while the punch filter is on it) */
static void dl_filter_update(int t)
{
    const uint8_t *p = epar[t];
    int type = p[TP_FTYPE], locut = p[TP_CUT], comp = p[TP_RES], drive = p[TP_FENV], hicut = p[TP_KTRK];
    if (!eng_drum[t])
        return;
    if (dl_punch_hp[t]) {
        if (type != FT_DYNAMIC) {                           /* neutral: only the low cut acts */
            comp = 0;
            drive = 0;
            hicut = 127;
            locut = 0;
        }
        type = FT_DYNAMIC;
        if (locut < PUNCH_HP)
            locut = PUNCH_HP;
    }
    drumline_filter(DL(t), type, locut, comp, drive, hicut);
}
volatile uint8_t eng_kit_silent;
static void dl_rehome(void)                                /* a freed unit to the first kit track without one; the
                                                            * silent ones for the UI (3 KITS AT MOST, the picture) */
{
    uint8_t m = 0;
    for (int t = 0; t < NTRK; t++)
        if (epar[t][TP_ENGINE] == EG_DRUMLINE && !eng_drum[t]) {
            if (dl_take(t)) {
                eng_drum[t] = 1;
                dl_init(t);
                dl_filter_update(t);
            } else
                m |= (uint8_t)(1u << t);
        }
    eng_kit_silent = m;
}
static int is_filter_param(int param)
{
    return param == TP_FTYPE || param == TP_CUT || param == TP_RES || param == TP_FENV || param == TP_KTRK;
}
/* a lock or a knob reaching a unit that reads epar (the drumline reads it live; the FX are told) */
static uint8_t fx_c2;                                      /* the effects' job runs on the second core (from the
                                                            * block's start): their knobs wait for it (fx_dirty) */
static uint8_t fx_dirty;
/* an FX track's values (epar) to its send: its slot 1 (synth.h TP_SLOT[0]: the effect, its knobs and extras; its mix
 * the return, mixed here), its filter page */
static void fx_apply(int k)
{
    const uint8_t *p = epar[AUX_FX1 + k];
    const uint8_t kn[3] = {p[TP_CAMT], p[TP_CTONE], p[TP_S1K3]}, x[4] = {p[TP_S1X1], p[TP_S1X2], p[TP_S1X3], p[TP_S1X4]};
    fx_set(FXS(k), p[TP_CTYPE], kn, x);
    fx_filter(FXS(k), p[TP_FENV], p[TP_CUT]);
}
static void aux_changed(int trk, int param)
{
    (void)param;
    if (trk == AUX_FX1 || trk == AUX_FX2) {
        if (fx_c2)
            fx_dirty |= (uint8_t)(1u << (trk - AUX_FX1));
        else
            fx_apply(trk - AUX_FX1);
    }
}
static void midi_knob_cc(int trk, int param, int val);
static void midi_cc_forget(int trk);
static void apply_param(int trk, int param, int val)       /* ISR: C_PARAM */
{
    int locked = (lock_on[trk][param >> 3] >> (param & 7)) & 1;
    seq_mod_hand(&seq, trk, param);                         /* (a MOD lane on it lets go: the hand's now) */
    if (!locked)
        epar[trk][param] = (uint8_t)val;
    if (trk < NTRK && epar[trk][TP_ENGINE] == EG_MIDI && synth_lock_value(SY, trk, param) < 0)
        midi_knob_cc(trk, param, val);                      /* (a MIDI track's knob: its CC, unless a lock holds it) */
    if (trk < NTRK && (param == TP_ENGINE || (epar[trk][TP_ENGINE] == EG_MIDI && midi_cc_of(param) >= 0)))
        midi_cc_forget(trk);                                /* (a new engine, a knob's new CC: its next move goes out) */
    if (trk < NTRK && param == TP_ENGINE) {
        int drum = val == EG_DRUMLINE;
        if (drum != eng_drum[trk]) {                        /* the track changes kind: silence, then a fresh unit */
            synth_all_off(SY, trk);
            if (eng_drum[trk])
                drumline_choke(DL(trk));
            dl_drop(trk);
            eng_drum[trk] = (uint8_t)(drum && dl_take(trk));
            if (eng_drum[trk]) {
                dl_init(trk);
                dl_filter_update(trk);
            }
            dl_rehome();
        }
    } else if (trk < NTRK && eng_drum[trk] && is_filter_param(param) && !locked) {
        dl_filter_update(trk);
    } else if (trk == AUX_BRAIN && param == TP_E4) {
        seq.brain_link = (uint8_t)(val > NTRK ? NTRK : val);   /* the linked track 1..8, 0 none */
    } else if (trk >= NTRK && !locked) {
        aux_changed(trk, param);
    }
}
static void apply_all(int trk)                             /* ISR: C_ALL (a load, a preset) */
{
    int p;
    for (p = 0; p < NTP; p++)
        lock_on[trk][p >> 3] = 0;                          /* fresh values: no lock survives */
    for (p = 0; p < NTP; p++)
        epar[trk][p] = ppar[trk][p];
    if (trk < NTRK)
        midi_cc_forget(trk);
    if (trk < NTRK) {
        int drum = ppar[trk][TP_ENGINE] == EG_DRUMLINE;
        synth_all_off(SY, trk);
        if (eng_drum[trk])
            drumline_choke(DL(trk));
        dl_drop(trk);
        eng_drum[trk] = (uint8_t)(drum && dl_take(trk));
        if (eng_drum[trk]) {
            dl_init(trk);
            dl_filter_update(trk);
        }
        dl_rehome();
    } else {
        if (trk == AUX_BRAIN)
            seq.brain_link = (uint8_t)(epar[trk][TP_E4] > NTRK ? NTRK : epar[trk][TP_E4]);
        aux_changed(trk, TP_E1);
    }
}

/* ------------------------------------------------------- sequencer sink --- */
/* the master's PUMP keys while the second core runs the master on a stretch (engine_render: beside the sequencer's
 * next call): held, then given in order once it is done (mst_finish), when the master would have had them anyway */
static uint8_t mst_pend, mk_n;
#ifdef PLAT_HOST
static int16_t host_mst_live[NMS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                     -1, -1, -1, -1, -1};   /* (host.c expect mlive: a MOD lane's master value, -1 none) */
_Static_assert(NMS == 25, "host_mst_live: a -1 each");
#endif
static uint32_t mst_modm;                                 /* the MOD track's master values held meanwhile (bit MS_*) */
static uint8_t mst_modv[NMS];
static struct { uint8_t src, vel, kit; } mk_q[32];
static void mst_finish(void);
static void eng_master_key(int src, int vel, int kit)
{
    if (mst_pend) {
        if (mk_n < sizeof mk_q / sizeof mk_q[0]) {
            mk_q[mk_n].src = (uint8_t)src;
            mk_q[mk_n].vel = (uint8_t)vel;
            mk_q[mk_n].kit = (uint8_t)kit;
            mk_n++;
            return;
        }
        mst_finish();                                     /* (full: wait for it, then directly) */
    }
    master_key(MST, src, vel, kit);
}
/* the master's PUMP keys: a kit's kick (its first key, or a key on the kick model) keys "kick" and its own track's
 * (T1.., a kit's: its kicks, not its hats), any note of a melodic track that track's; the master takes the one it
 * follows (fx.h PB_*). Also from a muted track's steps (s_ghost) */
static void pump_drum(int trk, int sound, int vel)
{
    if (sound == 0 || epar[trk][TP_DRUM(sound, DP_MODEL)] == DM_KICK) {
        eng_master_key(PB_KICK, vel, 1);
        eng_master_key(PB_T1 + trk, vel, 1);
        synth_duck_trigger(SY, DUCK_KICK);             /* the tracks' pump LFOs on "kick" (#53) */
    }
}
#ifdef PLAT_HOST
static uint32_t host_drum_hits, host_note_ons;
#endif
static float mm_t[NTRK];                                 /* a MIDI track: seconds since its last note (its LFO's fade: midi_mods) */
static void s_note_on(void *x, int trk, int note, int vel, int glide_ms, uint32_t tag)
{
    (void)x;
    PROF_T(pn);
    if (trk < 0 || trk >= NTRK || eng_drum[trk])
        return;
    if (epar[trk][TP_ENGINE] == EG_MIDI)
        mm_t[trk] = 0.0f;                              /* (its LFO's fade starts again: midi_mods) */
    DSP_FAR(synth_note_on)(SY, trk, note, vel, glide_ms, tag);   /* (in RAM: tools/size_fns.py RAM_SETS) */
#ifdef PLAT_HOST
    host_note_ons++;                                   /* (the host's load model: a note's set-up) */
#endif
    eng_master_key(PB_T1 + trk, vel, 0);
    PROF_ADD(PR_NOTE, pn);
}
volatile uint8_t eng_ghost[NTRK];
static void s_ghost(void *x, int trk, int sound, int vel)   /* a muted track's step: it keys the pump, silently */
{
    (void)x;
    if (trk < 0 || trk >= NTRK)
        return;
    if ((uint8_t)vel > eng_ghost[trk])             /* (Mix: a muted track's meter shows it in grey) */
        eng_ghost[trk] = (uint8_t)vel;
    if (eng_drum[trk] && sound >= 0 && sound < NDRUM)
        pump_drum(trk, sound, vel);
    else if (!eng_drum[trk])
        eng_master_key(PB_T1 + trk, vel, 0);
}
static void s_note_off(void *x, int trk, uint32_t tag)
{
    (void)x;
    PROF_T(pn);
    if (trk >= 0 && trk < NTRK && !eng_drum[trk])
        synth_note_off(SY, trk, tag);
    PROF_ADD(PR_NOTE, pn);
}
static int glfo_kit_semis(int trk, int sound);
static void s_drum(void *x, int trk, int sound, int vel, int pitch_semi, int short_gate, int long_tail)
{
    (void)x;
    PROF_T(pn);
    if (trk < 0 || trk >= NTRK || !eng_drum[trk] || sound < 0 || sound >= NDRUM)
        return;
    drumline_hit(DL(trk), sound, vel, pitch_semi + glfo_kit_semis(trk, sound), short_gate, long_tail || perf_tail[trk]);
#ifdef PLAT_HOST
    host_drum_hits++;                                  /* (the host's load model: a hit's own cost) */
#endif
    synth_duck_trigger(SY, trk);                       /* duck LFOs listening to this track drop */
    pump_drum(trk, sound, vel);
    if (trk == eng_hit_trk)
        eng_drum_hit[sound] = (uint8_t)(vel >= 127 ? 255 : vel * 2);
    PROF_ADD(PR_NOTE, pn);
}
static void s_drum_off(void *x, int trk, int sound)    /* the key or the step ends: gated and loop modes stop */
{
    (void)x;
    if (trk < 0 || trk >= NTRK || !eng_drum[trk] || sound < 0 || sound >= NDRUM)
        return;
    drumline_release(DL(trk), sound);
}
static void s_pan(void *x, int trk, int pan)           /* the player's pan offset (the arp's stereo), -64..64 */
{
    (void)x;
    if (trk >= 0 && trk < NTRK)
        perf_pan_base[trk] = (int8_t)(pan < -64 ? -64 : pan > 64 ? 64 : pan);
}
static void s_lock(void *x, int trk, int param, int val)
{
    PROF_T(pn);
    (void)x;
    if (trk == MODT_MST) {                             /* a MOD lane on the master: its value, or the knob's again */
        if (param >= 0 && param < NMS) {
            int v = val == LOCK_NONE ? proj.master[param] : val;
#ifdef PLAT_HOST
            host_mst_live[param] = (int16_t)(val == LOCK_NONE ? -1 : val);
#endif
            if (mst_pend) {                            /* (the second core has the master: when it is done) */
                mst_modv[param] = (uint8_t)v;
                mst_modm |= 1u << param;
            } else
                master_set(MST, param, v);
        }
        PROF_ADD(PR_NOTE, pn);
        return;
    }
    if (trk < 0 || trk >= NALLTRK || param < 0 || param >= NTP)
        return;
    if (trk < NTRK && !eng_drum[trk]) {
        synth_lock(SY, trk, param, val);               /* the synth reads the project's par: it overlays itself */
        if (epar[trk][TP_ENGINE] == EG_MIDI)           /* a MIDI track's knob: the lock's value out, or its own again */
            midi_knob_cc(trk, param, val == LOCK_NONE ? epar[trk][param] : val);
        PROF_ADD(PR_NOTE, pn);
        return;
    }
    if (val == LOCK_NONE) {
        lock_on[trk][param >> 3] &= (uint8_t)~(1u << (param & 7));
        epar[trk][param] = ppar[trk][param];
    } else {
        lock_on[trk][param >> 3] |= (uint8_t)(1u << (param & 7));
        epar[trk][param] = (uint8_t)val;
    }
    if (trk >= NTRK)
        aux_changed(trk, param);
    else if (is_filter_param(param))
        dl_filter_update(trk);
    PROF_ADD(PR_NOTE, pn);
}
/* a parameter's value as a lock (a p-lock, a motion recording) holds it now, -1 when none does: the knobs' dot
 * (main loop: a byte read beside the interrupt's write) */
int engine_live(int trk, int param)
{
    if (trk < 0 || trk >= NALLTRK || param < 0 || param >= NTP)
        return -1;
    if (trk < NTRK && !eng_drum[trk])
        return synth_lock_value(SY, trk, param);
    return lock_on[trk][param >> 3] >> (param & 7) & 1u ? epar[trk][param] : -1;
}
static void s_bend(void *x, int trk, int cents)
{
    (void)x;
    if (trk >= 0 && trk < NTRK)
        bend_c[trk] = (int16_t)cents;
}
/* the live FX state: per track, its group's mask (drum tracks the drum FX, the rest the melodic) into
 * the track's performance state (a slice track takes the drums': seq.c is_perc). Both masks arrive as bits PX_*
 * (the sequencer shifts the melodic octave down; eng_punch_mel is the same). Here: mute, wobble (drums: the high-pass and a wobble on what is long;
 * melodic: a short vibrato), pan (the pan LFO), ring (the drums' tails). Stutter, repeat, fade, the fills,
 * octave and the note lengths are the sequencer's own (but a slice track's octave up, here: its pitch). */
static uint32_t punch_d, punch_m;
static void s_punch(void *x, uint32_t drum_mask, uint32_t mel_mask)
{
    (void)x;
    punch_d = drum_mask;
    punch_m = mel_mask;
    eng_punch_drum = drum_mask;
    eng_punch_mel = mel_mask;
}
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void host_midi_out(uint32_t pkt);                  /* (host.c: the simulator's log of it not counted as work) */
#define ENG_MIDI_OUT host_midi_out
#else
static void eng_midi_out(uint32_t pkt) { plat_midi_send(pkt, TO_USB | TO_BLE); }   /* USB and Bluetooth */
#define ENG_MIDI_OUT eng_midi_out
#endif
/* a MIDI track's knob (synth.h EG_MIDI) moved: its CC on the track's channel, if not the value it sent last */
static uint16_t mm_on[NTRK];                             /* what an LFO moves on a MIDI track (midi_mods): its knobs
                                                          * (bits 0..7), the bend (MM_BEND), CC 7 (MM_VOL), CC 10 (MM_PAN) */
static uint8_t midi_cc_sent[NTRK][8];                    /* the value each knob sent last, 0x80 + : none yet */
static void midi_knob_cc(int trk, int param, int val)
{
    int k = midi_knob(param);
    if (k < 0 || (mm_on[trk] >> k & 1))           /* (an LFO on it: midi_mods sends the knob's value and the LFO's) */
        return;
    if (midi_cc_sent[trk][k] == (uint8_t)(val > 127 ? 127 : val))
        return;
    midi_cc_sent[trk][k] = (uint8_t)(val > 127 ? 127 : val);
    ENG_MIDI_OUT(0x0Bu | (uint32_t)(0xB0 | tp_midi_ch(epar[trk], trk)) << 8 | (uint32_t)(epar[trk][midi_cc_par(k)] % NMIDI_CC) << 16 |
                 (uint32_t)midi_cc_sent[trk][k] << 24);
}
static void midi_cc_forget(int trk)                      /* (a load, an engine change: the next move always goes out) */
{
    for (int k = 0; k < 8; k++)
        midi_cc_sent[trk][k] = 0xFF;
}
/* the LFOs on a MIDI track (#83), sent once every 256 frames at most (~6 ms), only what moved: its own LFO (a wave or
 * a drift on a knob or the bend; a wobble's vibrato on the bend and its volume on CC 7; the pump on CC 7) and the
 * shared LFO when it moves the track (cutoff and resonance: knobs 1 and 2; the sends: knobs 7 and 8; pitch: the bend;
 * pan: CC 10; volume: CC 7). A knob's value is its own or a lock's, plus the offsets; CC 7 is the track's VOLUME
 * times the gains; CC 10 its pan. The bend assumes the synth's range is the track's BEND. When an LFO lets go, the
 * plain value goes out once */
enum { MM_BEND = 1 << 8, MM_VOL = 1 << 9, MM_PAN = 1 << 10 };
static int16_t mm_bend[NTRK];
static uint8_t mm_cc7[NTRK], mm_cc10[NTRK];
static void mm_send(int trk, int st, int d1, int d2)
{
    const int ch = tp_midi_ch(epar[trk], trk);
    ENG_MIDI_OUT((uint32_t)(st >> 4) | (uint32_t)(st | ch) << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24);
}
static int mm_cc(float v)
{
    int i = (int)(v + 0.5f);
    return i < 0 ? 0 : i > 127 ? 127 : i;
}
/* (what most blocks don't do, here and below, is its own function, left in the flash: engine_render runs from RAM,
 * tools/ram_far.py) */
static void midi_mods_run(float dt);
static void midi_mods(uint32_t n)
{
    static uint32_t frames;
    int any = 0;
    if ((frames += n) < 256u)
        return;
    for (int t = 0; t < NTRK; t++)
        if (eng_drum[t] || epar[t][TP_ENGINE] != EG_MIDI)
            mm_on[t] = 0;                                /* (another engine now: nothing of ours to put back) */
        else
            any = 1;
    if (any)
        midi_mods_run((float)frames * (1.0f / 44100.0f));
    frames = 0;
}
static __attribute__((noinline)) void midi_mods_run(float dt)
{
    const uint8_t *g = epar[AUX_BRAIN];
    const int gon = g[TP_LTYPE] != 0 && g[TP_LTYPE] <= NGS, route = (g[TP_LX] & 15) | (g[TP_LX2] & 15) << 4;
    const int gd = glfo_dest(g), gpump = g[TP_LTYPE] == 1 + GS_PUMP;
    const float goff = engine_glfo_now() * (gpump ? 127.0f : fm_clampf(((float)g[TP_LAMT] - 64.0f) * (127.0f / 63.0f), -127.0f, 127.0f));
    for (int t = 0; t < NTRK; t++) {
        synth_mlfo_t m;
        float koff[8] = {0}, bend = 0.0f, gain = 1.0f, pan = 0.0f, lenv = 1.0f, range;
        int on = 0;
        if (eng_drum[t] || epar[t][TP_ENGINE] != EG_MIDI)
            continue;
        mm_t[t] += dt;
        range = (float)tp_bend_semi(epar[t][TP_BEND]);
        range = 8192.0f / ((range > 0.0f ? range : 2.0f) * 100.0f);   /* (bend units a cent) */
        synth_midi_lfo(SY, t, &m);
        if (m.lf_in > 0.0f)
            lenv = fm_minf(mm_t[t] / m.lf_in, 1.0f);
        else if (m.lf_out > 0.0f)
            lenv = fm_maxf(1.0f - mm_t[t] / m.lf_out, 0.0f);
        if (m.type == LT_WAVE || m.type == LT_DRIFT) {
            int k = midi_knob(m.dest);
            if (k >= 0)
                koff[k] += m.off * lenv, on |= 1 << k;
            else if (m.dest == LD_PITCH)
                bend += m.off * lenv * (8191.0f / 127.0f), on |= MM_BEND;
        } else if (m.type == LT_WOBBLE) {
            bend += m.cents * lenv * range;
            gain = 1.0f - (1.0f - m.gain) * lenv;
            on |= MM_BEND | MM_VOL;
        } else if (m.type == LT_PUMP) {
            gain = m.gain;
            on |= MM_VOL;
        }
        if (gon && (route >> t & 1)) {
            static const int8_t GK[NGD] = {0, 1, -1, -1, -1, 6, 7, -1};   /* (GD_*: the knob it moves) */
            if (GK[gd] >= 0)
                koff[GK[gd]] += goff, on |= 1 << GK[gd];
            else if (gd == GD_PITCH)
                bend += goff * (1200.0f / 127.0f) * range, on |= MM_BEND;   /* (+-12 semitones at 100 %, as a kit's) */
            else if (gd == GD_PAN)
                pan += goff, on |= MM_PAN;
            else if (gd == GD_VOL)
                gain *= fm_clampf(1.0f + goff * (1.0f / 127.0f), 0.0f, 2.0f), on |= MM_VOL;
        }
        for (int k = 0; k < 8; k++)
            if ((on | mm_on[t]) >> k & 1) {
                const int p = midi_lfo_knob(k), lv = synth_lock_value(SY, t, p);
                const int v = mm_cc((float)(lv >= 0 ? lv : epar[t][p]) + koff[k]);
                if (midi_cc_sent[t][k] != v) {
                    midi_cc_sent[t][k] = (uint8_t)v;
                    mm_send(t, 0xB0, epar[t][midi_cc_par(k)] % NMIDI_CC, v);
                }
            }
        if ((on | mm_on[t]) & MM_BEND) {
            int b = (int)(8192.0f + bend + (bend >= 0.0f ? 0.5f : -0.5f));
            b = b < 0 ? 0 : b > 16383 ? 16383 : b;
            if (!(mm_on[t] & MM_BEND) || mm_bend[t] != b) {
                mm_bend[t] = (int16_t)b;
                mm_send(t, 0xE0, b & 127, b >> 7);
            }
        }
        if ((on | mm_on[t]) & MM_VOL) {
            const int v = mm_cc((float)epar[t][TP_VOLUME] * gain);
            if (!(mm_on[t] & MM_VOL) || mm_cc7[t] != v)
                mm_cc7[t] = (uint8_t)v, mm_send(t, 0xB0, 7, v);
        }
        if ((on | mm_on[t]) & MM_PAN) {
            const int v = mm_cc((float)epar[t][TP_PAN] + pan);
            if (!(mm_on[t] & MM_PAN) || mm_cc10[t] != v)
                mm_cc10[t] = (uint8_t)v, mm_send(t, 0xB0, 10, v);
        }
        mm_on[t] = (uint16_t)on;
    }
}
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2)
{
    uint32_t cin = st >= 0xF0 ? 0x0Fu : (uint32_t)(st >> 4);
    (void)x;
    if ((st & 0xF0) == 0x90 && d2)                   /* (a MIDI track's picture: its port lights; every track on
                                                      * the channel) */
        for (int t = 0; t < NTRK; t++)
            if (tp_midi_ch(epar[t], t) == (st & 15))
                eng_midi_hit[t] = 255;
    ENG_MIDI_OUT(cin | ((uint32_t)st << 8) | ((uint32_t)d1 << 16) | ((uint32_t)d2 << 24));
}
static void s_step(void *x, int trk, int step)
{
    (void)x;
    if (trk >= 0 && trk < NSEQT)
        eng_step[trk] = (uint8_t)step;
}
static void s_scene(void *x, int scene)
{
    (void)x;
    eng_scene_now = (uint8_t)scene;
}
static void s_metro(void *x, int accent)
{
    (void)x;
    metro_left = 1800u;                                  /* 40 ms */
    metro_ph = 0.0f;
    metro_inc = (accent ? 1760.0f : 1320.0f) / 44100.0f;
    synth_duck_trigger(SY, DUCK_METRO);
    eng_master_key(PB_METRO, accent ? 127 : 100, 0);
}
/* ---------------------------------------------------------- the look-ahead --- */
/* The sequencer runs a block ahead of the sound: at the end of each block it moves through the next one, its calls
 * to the sink queued here with their frames, and the next block plays them back at those frames, its stretches cut
 * where the sequencer's were. The total is the same; a step's work lands in the block before the one that sounds it
 * (a section change: the step's work in the light block before it, the voices it starts in their own). Live while
 * stopped and on an external clock (its ticks fire the steps: nothing to see ahead), and on the block that starts
 * the transport (then ahead from the next). The keys stay live: seq_keys_live at the block's start. What the
 * sequencer reads from the main loop (a knob it uses, a stop, a scene now) reaches the sound a block later. */
enum { LA_NOTE_ON, LA_NOTE_OFF, LA_DRUM, LA_LOCK, LA_BEND, LA_PUNCH, LA_MIDI, LA_STEP, LA_SCENE, LA_METRO, LA_PAN,
       LA_DRUM_OFF, LA_GHOST, LA_CUT };
typedef struct { uint16_t at; uint8_t kind, trk; int16_t a, b; uint32_t c; } la_ev_t;
#define LA_N 192                                          /* (the demos: 37..51 a block; stress, every voice busy: 171) */
static la_ev_t la_q[LA_N] POOL;
static uint16_t la_n, la_at, la_frames;                  /* events queued; the frame the next goes at; the block's */
static uint8_t la_ok;                                     /* the queue is this block's: play it back */
static uint8_t la_enable = 1;                             /* (the host: LOOM_LOOKAHEAD=0 for the old way, to compare) */
static uint32_t la_lost, la_most;                         /* events that found the queue full (played at once);
                                                           * the most a block queued */
#ifdef PLAT_HOST
void engine_lookahead(int on) { la_enable = (uint8_t)(on != 0); }   /* (host.c: LOOM_LOOKAHEAD) */
uint32_t engine_lookahead_most(void) { return la_most; }
uint32_t engine_lookahead_lost(void) { return la_lost; }
#endif
static const seq_sink_t SINK;
static la_ev_t *la_put(int kind, int trk)
{
    la_ev_t *e;
    if (la_n >= LA_N) {
        la_lost++;
        return 0;
    }
    e = &la_q[la_n++];
    e->at = la_at;
    e->kind = (uint8_t)kind;
    e->trk = (uint8_t)trk;
    e->a = e->b = 0;
    e->c = 0;
    return e;
}
static void r_note_on(void *x, int trk, int note, int vel, int glide_ms, uint32_t tag)
{
    la_ev_t *e = la_put(LA_NOTE_ON, trk);
    if (!e) { SINK.note_on(x, trk, note, vel, glide_ms, tag); return; }
    e->a = (int16_t)(note | vel << 8);
    e->b = (int16_t)glide_ms;
    e->c = tag;
}
static void r_note_off(void *x, int trk, uint32_t tag)
{
    la_ev_t *e = la_put(LA_NOTE_OFF, trk);
    if (!e) { SINK.note_off(x, trk, tag); return; }
    e->c = tag;
}
static void r_drum(void *x, int trk, int sound, int vel, int pitch_semi, int short_gate, int long_tail)
{
    la_ev_t *e = la_put(LA_DRUM, trk);
    if (!e) { SINK.drum(x, trk, sound, vel, pitch_semi, short_gate, long_tail); return; }
    e->a = (int16_t)(sound | vel << 8);
    e->b = (int16_t)pitch_semi;
    e->c = (uint32_t)(short_gate & 0xFFFF) | (uint32_t)long_tail << 16;
}
static void r_lock(void *x, int trk, int param, int val)
{
    la_ev_t *e = la_put(LA_LOCK, trk);
    if (!e) { SINK.lock(x, trk, param, val); return; }
    e->a = (int16_t)param;
    e->b = (int16_t)val;
}
static void r_bend(void *x, int trk, int cents)
{
    la_ev_t *e = la_put(LA_BEND, trk);
    if (!e) { SINK.bend(x, trk, cents); return; }
    e->b = (int16_t)cents;
}
static void r_punch(void *x, uint32_t drum_mask, uint32_t mel_mask)
{
    la_ev_t *e = la_put(LA_PUNCH, 0);
    if (!e) { SINK.punch(x, drum_mask, mel_mask); return; }
    e->a = (int16_t)(mel_mask & 0xFFFFu);
    e->b = (int16_t)(mel_mask >> 16);
    e->c = drum_mask;
}
static void r_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2)
{
    la_ev_t *e = la_put(LA_MIDI, 0);
    if (!e) { SINK.midi(x, st, d1, d2); return; }
    e->a = (int16_t)(st | d1 << 8);
    e->b = d2;
}
static void r_step(void *x, int trk, int step)
{
    la_ev_t *e = la_put(LA_STEP, trk);
    if (!e) { SINK.step(x, trk, step); return; }
    e->a = (int16_t)step;
}
static void r_scene(void *x, int scene)
{
    la_ev_t *e = la_put(LA_SCENE, 0);
    if (!e) { SINK.scene(x, scene); return; }
    e->a = (int16_t)scene;
}
static void r_metro(void *x, int accent)
{
    la_ev_t *e = la_put(LA_METRO, 0);
    if (!e) { SINK.metro(x, accent); return; }
    e->a = (int16_t)accent;
}
static void r_pan(void *x, int trk, int pan)
{
    la_ev_t *e = la_put(LA_PAN, trk);
    if (!e) { SINK.pan(x, trk, pan); return; }
    e->b = (int16_t)pan;
}
static void r_drum_off(void *x, int trk, int sound)
{
    la_ev_t *e = la_put(LA_DRUM_OFF, trk);
    if (!e) { SINK.drum_off(x, trk, sound); return; }
    e->a = (int16_t)sound;
}
static void r_ghost(void *x, int trk, int sound, int vel)
{
    la_ev_t *e = la_put(LA_GHOST, trk);
    if (!e) { SINK.ghost(x, trk, sound, vel); return; }
    e->a = (int16_t)(sound | vel << 8);
}
static int s_mod_base(const uint8_t *par, int param, int selector)
{
    return param == TP_O2SHAPE ? o2_shape_base(par, selector) : tp_lfo_base(par, param, selector);
}
static const seq_sink_t REC = {
    .note_on = r_note_on, .note_off = r_note_off, .drum = r_drum, .lock = r_lock, .bend = r_bend, .punch = r_punch,
    .midi = r_midi, .step = r_step, .scene = r_scene, .metro = r_metro, .pan = r_pan, .drum_off = r_drum_off,
    .ghost = r_ghost, .ctx = 0, .mod_base = s_mod_base};
/* the queued calls at frame at, from *i on, through the sink */
static void la_play(uint32_t at, uint32_t *i)
{
    for (; *i < la_n && la_q[*i].at == at; (*i)++) {
        const la_ev_t *e = &la_q[*i];
        int t = e->trk;
        switch (e->kind) {
        case LA_NOTE_ON: SINK.note_on(0, t, e->a & 0xFF, (e->a >> 8) & 0xFF, e->b, e->c); break;
        case LA_NOTE_OFF: SINK.note_off(0, t, e->c); break;
        case LA_DRUM: SINK.drum(0, t, e->a & 0xFF, (e->a >> 8) & 0xFF, e->b, (int16_t)(e->c & 0xFFFFu), (int)(e->c >> 16)); break;
        case LA_LOCK: SINK.lock(0, t, e->a, e->b); break;
        case LA_BEND: SINK.bend(0, t, e->b); break;
        case LA_PUNCH: SINK.punch(0, e->c, (uint32_t)(uint16_t)e->a | (uint32_t)(uint16_t)e->b << 16); break;
        case LA_MIDI: SINK.midi(0, (uint8_t)(e->a & 0xFF), (uint8_t)((e->a >> 8) & 0xFF), (uint8_t)e->b); break;
        case LA_STEP: SINK.step(0, t, e->a); break;
        case LA_SCENE: SINK.scene(0, e->a); break;
        case LA_METRO: SINK.metro(0, e->a); break;
        case LA_PAN: SINK.pan(0, t, e->b); break;
        case LA_DRUM_OFF: SINK.drum_off(0, t, e->a); break;
        case LA_GHOST: SINK.ghost(0, t, e->a & 0xFF, (e->a >> 8) & 0xFF); break;
        default: break;                               /* LA_CUT: a stretch's end, nothing to call */
        }
    }
}

/* named members: the sequencer may grow its sink at the end without this changing */
static const seq_sink_t SINK = {
    .note_on = s_note_on, .note_off = s_note_off, .drum = s_drum, .lock = s_lock, .bend = s_bend, .punch = s_punch,
    .midi = s_midi, .step = s_step, .scene = s_scene, .metro = s_metro, .pan = s_pan, .drum_off = s_drum_off,
    .ghost = s_ghost, .ctx = 0, .mod_base = s_mod_base};

/* The keys while the queue plays (seq_keys_live): a key let go ends its notes now, but the sequencer, a block ahead,
 * may already have queued the next note-on of the same note (an arp's next note, issue #92). Played after the off,
 * it would hang: a note-off from the keys drops the queue's note-ons of that note not yet played, each with its MIDI
 * note-on (seq.c player_note_on queues it right after, at the same frame). */
static uint32_t la_from;                                  /* the queue's first event not yet played */
static int la_midi_on(uint32_t i, uint8_t note)           /* the queue's event i: a MIDI note-on of note, any channel */
{
    const la_ev_t *e = &la_q[i];
    return e->kind == LA_MIDI && (e->a & 0xF0) == 0x90 && ((e->a >> 8) & 0xFF) == note && e->b;
}
static void l_note_off(void *x, int trk, uint32_t tag)
{
    for (uint32_t i = la_from; i < la_n; i++)
        if (la_q[i].kind == LA_NOTE_ON && la_q[i].trk == trk && la_q[i].c == tag) {
            la_q[i].kind = LA_CUT;
            for (uint32_t j = i + 1; j < la_n && la_q[j].at == la_q[i].at && la_q[j].kind == LA_MIDI; j++)
                if (la_midi_on(j, (uint8_t)la_q[i].a)) {
                    la_q[j].kind = LA_CUT;
                    break;
                }
        }
    SINK.note_off(x, trk, tag);
}
/* a MIDI note-off from the keys with a note-on of that note still queued (a step's: l_note_off took a player's): it
 * plays after the off, as it should, but the sequencer has just cleared the note as sent, and the step's end would
 * send no off: marked as sent again (unless another track on the channel holds the mark: the note-on is its) */
static void l_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2)
{
    if ((st & 0xF0u) == 0x80u || ((st & 0xF0u) == 0x90u && !d2))
        for (uint32_t i = la_from; i < la_n; i++)
            if (la_midi_on(i, d1) && (la_q[i].a & 0x0F) == (st & 0x0F)) {
                const uint32_t w = d1 >> 5 & 3u, b = 1u << (d1 & 31u);
                int t, held = 0;
                for (t = 0; t < NTRK; t++)
                    held |= seq.player[t].sent_ch == (st & 0x0F) && (seq.player[t].sent[w] & b);
                for (t = 0; t < NTRK && !held; t++)
                    if (seq.player[t].sent_ch == (st & 0x0F))
                        seq.player[t].sent[w] |= b;
                break;
            }
    SINK.midi(x, st, d1, d2);
}
static const seq_sink_t LIVE = {
    .note_on = s_note_on, .note_off = l_note_off, .drum = s_drum, .lock = s_lock, .bend = s_bend, .punch = s_punch,
    .midi = l_midi, .step = s_step, .scene = s_scene, .metro = s_metro, .pan = s_pan, .drum_off = s_drum_off,
    .ghost = s_ghost, .ctx = 0, .mod_base = s_mod_base};

/* the performance state of every instrument track from the punch masks and the bends: once a stretch */
#define PUNCH_VIB_DRUM 30.0f                               /* cents, the wobble under the drums' filter */
#define PUNCH_VIB_MEL 20.0f                                /* the melodic tracks' short vibrato */
/* returns the synth tracks in the drums group (bit t) */
static uint32_t perf_tick(uint32_t n)
{
    int t;
    uint32_t dm = 0;
    float lfo, vib;
    pan_lfo_ph += (float)n * (2.0f / 44100.0f);
    if (pan_lfo_ph >= 1.0f)
        pan_lfo_ph -= 1.0f;
    vib_ph += (float)n * (6.0f / 44100.0f);
    if (vib_ph >= 1.0f)
        vib_ph -= 1.0f;
    lfo = (punch_d | punch_m) >> PX_PAN & 1u ? fm_sin_turns(pan_lfo_ph) : 0.0f;   /* (only while a throw wants them) */
    vib = (punch_d | punch_m) >> PX_WARBLE & 1u ? fm_sin_turns(vib_ph) : 0.0f;
    for (t = 0; t < NTRK; t++) {
        perf_t *p = synth_perf(SY, t);
        const int eg = seq.par[t][TP_ENGINE], pg = seq.t[t].perc;
        int drum = eng_drum[t], slice = epar[t][TP_ENGINE] == EG_SLICE;
        int perc = drum || eg == EG_DRUMLINE || pg == 1 || (pg != 2 && eg == EG_SLICE);   /* (seq_is_perc's, without a
                                                                 * call a track) */
        uint32_t m = perc ? punch_d : punch_m;
        int mute = (int)((m >> PX_MUTE) & 1u), pan_on = (int)((m >> PX_PAN) & 1u);
        int filt = (int)((m >> PX_WARBLE) & 1u), tail = (int)((m >> PX_RING) & 1u), pan;
        int oct = !drum && (perc || slice) && (seq_punch_mask(&seq, t) >> PX_OCTAVE & 1u);   /* the octave by its
                                                                 * pitch: a drums group track up, as the drums; a slice
                                                                 * track in the melodic group down (its note picks the
                                                                 * slice: never moved) */
        p->pitch_c = (int16_t)(bend_c[t] + (oct ? (perc ? 1200 : -1200) : 0) +
                               (filt ? (int)(vib * (perc ? PUNCH_VIB_DRUM : PUNCH_VIB_MEL)) : 0));
        p->cut = 0;
        p->hp = (uint8_t)(drum && filt ? PUNCH_HP : 0);
        pan = perf_pan_base[t] + (pan_on ? (int)(lfo * 60.0f) : 0);
        p->pan = (int8_t)(pan < -127 ? -127 : pan > 127 ? 127 : pan);
        p->mute = (uint8_t)(mute | (eng_amix[t] == AMIX_MUTE) | (eng_amix[t] == AMIX_WET) << 1);   /* (synth.h: the
                                                                 * punch's and the mixer's) */
        p->send1 = 0;
        p->send2 = 0;
        p->long_tail = (uint8_t)tail;
        perf_tail[t] = (uint8_t)tail;
        perf_mute[t] = (uint8_t)mute;
        perf_pan[t] = p->pan;
        if (drum && dl_punch_hp[t] != (uint8_t)filt) {    /* the drumline's filter follows the punch state */
            dl_punch_hp[t] = (uint8_t)filt;
            dl_filter_update(t);
        }
        dm |= (uint32_t)(!drum && perc) << t;
    }
    return dm;
}

/* ---------------------------------------------------------------- MIDI in --- */
volatile uint8_t eng_midi_trk;                      /* the unset channels' track (NO_TRK: none, Setup's OTHER
                                                    * CHANNELS ignore) (the main loop's inst_trk(), set once a
                                                    * frame before cc_in_drain): the keys' instrument, not trk_sel */
int engine_ch_tracks(int ch)                        /* the tracks a channel plays (bit t): those set to it; else none
                                                    * on FX 1's, FX 2's and the master's (9, 10, 11); else the one
                                                    * playing (T1 until the first UI frame). The interrupt's and the
                                                    * main loop's (midicc.c) */
{
    int m = 0;
    for (int t = 0; t < NTRK; t++)
        if (tp_midi_ch(epar[t], t) == ch)
            m |= 1 << t;
    if (m || (ch >= CH_FX1 && ch <= CH_MASTER))
        return m;
    return eng_midi_trk < NTRK ? 1 << eng_midi_trk : 0;
}
static void midi_in(uint32_t pkt, uint32_t src)   /* src: the port it came from (plat_midi_in_from) */
{
    uint8_t st = (uint8_t)(pkt >> 8), d1 = (uint8_t)(pkt >> 16) & 0x7F, d2 = (uint8_t)(pkt >> 24) & 0x7F;
    uint8_t ch = st & 0x0F, ty = st & 0xF0;
    if (st >= 0xF8 && seq.clock != SEQ_CLK_RECEIVE)   /* clock and transport only when Setup's CLOCK receives */
        return;
    if (st >= 0xF8 && st <= 0xFC && !seq_ext_from(&seq, (int)src, st == 0xF8))   /* (two ports' clocks
                                                    * at once added up to twice the tempo: the first one's alone) */
        return;
    if (st == 0xF2) {                               /* Song Position Pointer: where the next Continue starts */
        if (seq.clock == SEQ_CLK_RECEIVE)
            seq_song_position(&seq, d1 | d2 << 7);
        return;
    }
    switch (st) {
    case 0xF8: seq_ext_clock(&seq); return;
    case 0xFA:                                      /* Start: from the top, the song's too (its first slot; the
                                                    * slot it stopped in was where it went on, 0.36) */
        if (seq.song_on)
            seq.song_pos = 0, seq.song_rep = 0;
        seq_ext_start(&seq);
        seq_start(&seq, 1);
        return;
    case 0xFB: seq_ext_start(&seq); seq_continue(&seq); return;
    case 0xFC: seq_stop(&seq); return;
    default: break;
    }
    if (ty == 0x90 && d2 == 0)
        ty = 0x80;
    if (ty == 0x90 || ty == 0x80) {
        int m = engine_ch_tracks(ch);
        if (!m && ch == CH_MASTER) {                /* the master's channel: notes pick scenes, and hold throws and the
                                                     * step keys (these need their offs) (midicc.c) */
            if (ty == 0x90 || d1 >= CC_THROW0)
                ccq_put(pkt);
        } else {                                    /* played and recorded on every track on the channel, not sent
                                                     * back out (seq_key_midi) */
            for (int t = 0; t < NTRK; t++)
                if (m >> t & 1) {
                    int n = d1;
                    if (epar[t][TP_ENGINE] == EG_DRUMLINE) {   /* a kit: sound i on its first note + i, the key i + 1 */
                        n = d1 - kit_note0(epar[t]) + 1;
                        if (n < 1 || n > NDRUM)
                            continue;
                    }
                    seq_key_midi(&seq, t, n, ty == 0x90, d2);
                }
            if (eng_midi_trk < NTRK && (m >> eng_midi_trk & 1))             /* the track on the screen: the main loop's key too (midicc.c
                                                     * key_midi: step record, chord mode, the notes a step writes) */
                ccq_put(pkt);
        }
    } else if (ty == 0xB0 && d1 == 64) {            /* the sustain pedal: the tracks on its channel, as notes */
        int m = engine_ch_tracks(ch);
        for (int t = 0; t < NTRK; t++)
            if (m >> t & 1)
                seq_pedal(&seq, t, d2 >= 64);
    } else if (ty == 0xB0 || ty == 0xC0) {          /* CCs and Program Change: the main loop's (midicc.c) */
        ccq_put(pkt);
    } else if (ty == 0xE0) {                        /* pitch bend: +-2 semitones onto the tracks' bend */
        int m = engine_ch_tracks(ch);
        for (int t = 0; t < NTRK; t++)
            if (m >> t & 1)
                bend_c[t] = (int16_t)((((int)d2 << 7 | d1) - 8192) * 200 / 8192);
    }
}

/* ---------------------------------------------------------------- render --- */
static __attribute__((noinline)) void drain_run(void)
{
    uint32_t r = cq_r;
    while (r != cq_w) {
        uint32_t c = cq[r % CQ], type = c >> 28, a = (c >> 20) & 0xFFu, b = (c >> 12) & 0xFFu, v = c & 0xFFFu;
        r++;
        switch (type) {
        case C_PARAM: apply_param((int)a, (int)(b | (v >> 8 & 1u) << 8), (int)(v & 0xFFu)); break;
        case C_ALL: apply_all((int)a); break;
        case C_KEY:
            if (v & 0x100u) {                    /* (engine_scale_key) */
                seq_scale_key(&seq, (int)a, (int)b, (int)((v >> 7) & 1u));
                break;
            }
            seq_key(&seq, (int)a, (int)b, (int)((v >> 7) & 1u), (int)(v & 0x7Fu)); break;
        case C_KEYS_OFF: seq_keys_let_go(&seq, (int)a); break;   /* (the keys let go: a held arp plays on) */
        case C_PUNCH: seq_punch_key(&seq, (int)a, (int)b, v == 0xFFu ? -1 : (int)v); break;
        case C_BRAIN_KEY: seq_brain_key(&seq, (int)a, (int)b); break;
        case C_MASTER:
            master_set(MST, (int)a, (int)v);
            seq_mod_hand(&seq, MODT_MST, (int)a);
            break;
        case C_PANIC: {                          /* every voice gone in ~8 ms, whatever its release (a long card
                                                  * sample's too), the kits' choked, MIDI's notes off */
            int t;
            synth_choke_all(SY);
            for (t = 0; t < NTRK; t++) {
                seq_key_all_off(&seq, t);
                if (eng_drum[t])
                    drumline_choke(DL(t));
                bend_c[t] = 0;
            }
            seq_midi_notes_off(&seq);                /* (after the keys' offs: whatever is still on out there) */
            break;
        }
        case C_POOL: pool_fresh = 3; break;
        case C_METRO: seq.metronome = (uint8_t)a; break;
        case C_TEMPO: seq.bpm = (float)v * 0.1f; break;
        case C_GROOVE: seq.groove_type = (uint8_t)a; break;
        case C_SCENE:
            if (b)
                seq_cue_scene(&seq, (int)a, (int)b - 1);
            else
                seq_set_scene(&seq, (int)a);
            break;
        default: break;
        }
    }
    cq_r = r;
}
static void drain(void)
{
    if (cq_r != cq_w)
        drain_run();
}
/* MIDI in on time (miditime.h): USB's and the jack's messages wait for their frame, a block after they came in;
 * Bluetooth's play now (no time of their own: the radio bunches them), and the CCs (the main loop's, whenever it looks), but
 * for the pedal */
static miditime_t mt;
/* Setup's SYNC: the steps that many ms before the clock followed (0 auto) */
const int16_t SYNC_MS[16] = {0, -20, -10, -5, 0, 5, 10, 15, 20, 30, 40, 50, 75, 100, 125, 150};
static int32_t eng_sync_q8(void)
{
    const uint32_t i = proj.rsv[9] / SYNC_AT;
    const int32_t ms = i ? SYNC_MS[i] : (seq.ext_src & TO_BLE) ? 75 : 0;
    return ms * 11290;                                    /* (44.1 samples a ms, Q8) */
}
static __attribute__((noinline)) void midi_take(uint32_t pkt, int port, uint32_t n)
{
    if (port == PORT_BLE || ((pkt >> 12 & 15u) == 0xBu && (pkt >> 16 & 127u) != 64u))
        midi_in(pkt, plat_midi_in_from());
    else
        mt_put(&mt, pkt, plat_midi_in_from(), plat_midi_in_t24(), n);
}
static void midi_block(uint32_t n)
{
    uint32_t pkt;
    int port, guard = 64;
    mt_block(&mt, plat_ticks24(), n);
    while (guard-- && mt_room(&mt) && plat_midi_in(&pkt, &port))
        midi_take(pkt, port, n);
}
static int midi_due(uint32_t done)                         /* those due by frame done, in: 1 any */
{
    uint32_t e;
    int any = 0;
    while ((e = mt_take(&mt, done)) != 0) {
        midi_in(e, MT_SRC(e));
        any = 1;
    }
    return any;
}

/* the mix of one stretch between two events: the percussion group, the melodic group, the two
 * sends; the second core's own; the drumlines' and the FX returns' scratch. In .bss, not the pool
 * (the pool is for the lines). STRETCH_MAX frames each, a whole block (128 cost a stretch more a block: 8 points
 * of pop's busiest); mix_l / mix_r the same. In the pool: Bluetooth's RAM. */
#define STRETCH_MAX 256u
static float perc_l[STRETCH_MAX] POOL, perc_r[STRETCH_MAX] POOL, mel_lr[2][STRETCH_MAX] POOL;
static float c2_lr[4][STRETCH_MAX] POOL;                  /* (its pair, its two sends) */
#define mel_l mel_lr[0]
#define mel_r mel_lr[1]
#define c2_l c2_lr[0]
#define c2_r c2_lr[1]
#define c2_s1 c2_lr[2]
#define c2_s2 c2_lr[3]
/* the drum tracks' scratch (each kit's L, R, sends, its kicks alone for its rumble: synth_kit_slots) and, after the
 * voices, the FX returns' (tl, tr): the first core's own buses' buffers in the synth, free while it renders the kits
 * (synth_kit_scratch: its split pairs cleared once they are done, synth_split_ready) and once its voices are in */
_Static_assert(STRETCH_MAX <= 256u, "the kits' scratch is the synth's buses' (BUS_N frames)");
static float *tl, *tr, *ts1, *ts2, *tk;
static float mix_l[256] POOL, mix_r[256] POOL;          /* (a stretch's part free till its master: the kits' sends
                                                         * there while the melodic filter runs, render_sub) */
/* the USB audio input's track channels (fm1.toml usb_audio_channels = 10: fm1-base plat_usb_ch): channels 3..10 are
 * tracks 1..8, each at its level and before its pan, after its sound's own filter and character, without the sends'
 * effects and the master (those are on 1 and 2 alone). The first core's voices and the drum tracks add straight into
 * the platform's frames; the second core's voices into c2_trk, added in once it is done (one writer a sample). Nothing
 * of it runs while no computer records */
#if PLAT_USB_CH >= NTRK
#define TRK_TAP 1
static float tap_k;                                     /* this block's scale: MASTER's gain, as the master's 16 bits */
static int16_t c2_trk[STRETCH_MAX][NTRK * TAP_W] POOL;
#ifdef PLAT_WEB
/* the browser's stems (TAP_W 2: each track's pair): its own block of frames in place of the platform's channels, a
 * track's left and right side by side, cleared at the block's first stretch. web.c's loom_x_tap_block reads it */
static int16_t web_tap[APP_BLOCK][NTRK * TAP_W];
int16_t *engine_tap_block(void) { return &web_tap[0][0]; }
#endif
static void tap_set(uint32_t n, uint32_t at)            /* a stretch's sinks (render_sub, before either core renders) */
{
    uint32_t run;
#ifdef PLAT_WEB
    int16_t *p = tap_k > 0.0f && at < APP_BLOCK ? &web_tap[at][0] : 0;
    if (at == 0)
        for (uint32_t i = 0; i < APP_BLOCK; i++)
            for (uint32_t c = 0; c < NTRK * TAP_W; c++)
                web_tap[i][c] = 0;
    run = APP_BLOCK - at;
#else
    uint32_t run2;
    int16_t *p = tap_k > 0.0f ? plat_usb_ch(at, &run) : 0;
#endif
    synth_tap[0].p = synth_tap[1].p = 0;
    if (!p)
        return;
#ifdef PLAT_WEB
    synth_tap[0] = (synth_tap_t){p, p, run, NTRK * TAP_W, tap_k};
#else
    synth_tap[0] = (synth_tap_t){p, run < n ? plat_usb_ch(at + run, &run2) : p, run, PLAT_USB_CH_STRIDE, tap_k};
#endif
    synth_tap[1] = (synth_tap_t){&c2_trk[0][0], &c2_trk[0][0], n, NTRK * TAP_W, tap_k};
}
static volatile uint32_t c2_tapped;                    /* the tracks the second core rendered into c2_trk this stretch (bits) */
static inline __attribute__((always_inline)) int16_t tap_sat(float x)
{
    return (int16_t)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int32_t)x);
}
/* a drum track: its mono (L + R over 2: the kit's balance keeps a centred sound at its level) at its level, gliding from
 * c0 to c1 over the stretch. TAP_W 2: its pair at its pan's gains gl, gr instead */
static __attribute__((noinline)) void tap_drum(int t, const float *a, const float *b, uint32_t pk, float c0, float c1,
                                               uint32_t n, float gl, float gr)   /* (pk: the pair's largest sample, fmag) */
{
    const synth_tap_t *tp = &synth_tap[0];
#if TAP_W == 1
    const union { uint32_t u; float f; } top = {pk};
    const float kh = tp->k * 0.5f;
    if (c0 == c1 && top.f * 2.0f * c0 * kh < 32000.0f) {   /* the level at rest, and twice the largest
                                                          * sample not past 16 bits, so none is: only converted. Into
                                                          * the frames as they are: silence (the platform's), the kit
                                                          * the first to write this stretch of its channel */
        const uint32_t two = 2u * tp->stride;
        uint32_t m = tp->run < n ? tp->run : n, left = n - m;
        int16_t *o = tp->p + t;
        for (;;) {
            for (; m >= 2u; m -= 2u, a += 2, b += 2, o += two) {
                o[0] = (int16_t)(int32_t)((a[0] + b[0]) * c0 * kh);
                o[two >> 1] = (int16_t)(int32_t)((a[1] + b[1]) * c0 * kh);
            }
            if (m)
                *o = (int16_t)(int32_t)((*a++ + *b++) * c0 * kh);
            if (!left)
                return;
            m = left;
            left = 0;
            o = tp->p2 + t;
        }
    }
#endif
#if TAP_W == 2
    float c = c0, step = (c1 - c0) / (float)n, k = tp->k;  /* (the pair at its pan: the master's own gains) */
#else
    float c = c0, step = (c1 - c0) / (float)n, k = tp->k * 0.5f;
    (void)gl;
    (void)gr;
#endif
    const uint32_t st = tp->stride;
    uint32_t i = 0, e = tp->run < n ? tp->run : n;          /* (to the ring's end, then from its start) */
    int16_t *q = tp->p + t * TAP_W;
    for (;;) {
        for (; i < e; i++, q += st) {
            c += step;
#if TAP_W == 2
            q[0] = tap_sat((float)q[0] + fm_clampf(a[i] * c * gl * k, -65536.0f, 65536.0f));
            q[1] = tap_sat((float)q[1] + fm_clampf(b[i] * c * gr * k, -65536.0f, 65536.0f));
#else
            *q = tap_sat((float)*q + fm_clampf((a[i] + b[i]) * c * k, -65536.0f, 65536.0f));
#endif
        }
        if (i >= n)
            break;
        q = tp->p2 + t * TAP_W;
        e = n;
    }
}
static inline __attribute__((always_inline)) void tap_add(int16_t *q, const int16_t *s)   /* a frame of a track's into the sink's */
{
    for (int c = 0; c < TAP_W; c++) {
        int32_t x = q[c] + s[c];
        q[c] = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
    }
}
static uint32_t tap_due;                               /* a stretch's second core voices wait to be added (its frames) */
static __attribute__((noinline)) void tap_c2(void)     /* the second core's voices, into the first's sink: once the master
                                                        * is on the second core (the first waits for it at the end) */
{
    const synth_tap_t *tp = &synth_tap[0];
    const uint32_t n = tap_due, st = tp->stride;
    uint32_t m = c2_tapped;
    tap_due = 0;
    for (; n && m; m &= m - 1u) {                          /* (the tracks it played alone) */
        const int t = __builtin_ctz(m);
        const int16_t *s = &c2_trk[0][t * TAP_W];
        uint32_t i = 0, e = tp->run < n ? tp->run : n;
        int16_t *q = tp->p + t * TAP_W;
        for (;;) {
            for (; i + 4u <= e; i += 4u, s += 4 * NTRK * TAP_W) {
                tap_add(q, s), q += st;
                tap_add(q, s + NTRK * TAP_W), q += st;
                tap_add(q, s + 2 * NTRK * TAP_W), q += st;
                tap_add(q, s + 3 * NTRK * TAP_W), q += st;
            }
            for (; i < e; i++, q += st, s += NTRK * TAP_W)
                tap_add(q, s);
            if (i >= n)
                break;
            q = tp->p2 + t * TAP_W;
            e = n;
        }
    }
}
#else
#define TRK_TAP 0
#endif

__attribute__((noinline)) static void zerof(float *b, uint32_t n)
{
    for (; n >= 8u; n -= 8u, b += 8)                      /* (eight at a time, here and below: the loop's branch costs
                                                           * the FM-1 as much as the work of a sample) */
        b[0] = b[1] = b[2] = b[3] = b[4] = b[5] = b[6] = b[7] = 0.0f;
    for (; n; n--)
        *b++ = 0.0f;
}

/* the second core's job: the voices it takes (ws_take1, below) into its own buffers; arg: the frames, bit 8 not
 * timed (the cycle counter is the first core's). Nothing here is mixed: the first core does that afterwards, in one
 * core's order. The synth wants every voice rendered each stretch after its prepare (synth.h), sounding or not */
/* the effects a block behind: the sends of each block (both cores' voices and the drums, FX 1's return into FX 2's
 * send included) gathered in snd_buf, and the next block's first job runs the chorus, the delay and the
 * reverb (fx_lags) on them, whole, into fx_ret, which that block's stretches mix in, at their place, as they would
 * have their own returns. The effects take the lag back in their lines (fx.h fx_process_lag: their output where it
 * was, but for the lines' rounding; the SPU modes take it as 5.8 ms more pre-delay), and they leave the first core:
 * the second renders them beside its voices (on one core the same job runs there, in the same order: the same
 * samples). The lofi and the phaser have no line to take a lag back: they run in time, on the first core, as
 * before. */
static float snd_buf[2][2][256] POOL, fx_ret[2][2][256];   /* (two blocks of sends in turn: the stretches write this
                                                            * block's, the job reads the last one's) */
static float (*snd_acc)[256] = snd_buf[0], (*snd_new)[256] = snd_buf[1];   /* (the last block's, this one's) */
static uint8_t fx_lag_on[2];
static uint32_t snd_n;                                     /* the frames in snd_acc: the last block's */
static void fx_job(void)
{
    int k;
    for (k = 0; k < 2; k++)
        if (fx_lag_on[k]) {
            zerof(fx_ret[k][0], 256);
            zerof(fx_ret[k][1], 256);
            if (snd_n)
                DSP_FAR(fx_process_lag)(FXS(k), snd_acc[k], fx_ret[k][0], fx_ret[k][1], snd_n, (int)snd_n);
        }
}
/* the voices' job left for the second core to take straight after the effects' (render_sub, when the voices start
 * while it is still at them: else it would wait for the first core to come back from its drums and start it), and
 * whether it took it */
static volatile uint32_t c2_chain;
static volatile uint8_t c2_chained;
static void core2_job(uint32_t arg);
static void fx_job_timed(uint32_t arg)                     /* the effects' job (on either core; arg 0x100: the second) */
{
    uint32_t a;
    PROF_T(pt);
    fx_job();
    for (int k = 0; k < 2 && plat_bta_job_pending(); k++)  /* Bluetooth audio's frames of the last block (two), here: one
                                                            * core alone runs this job in a block, and the block waits for
                                                            * it (fx_done) before they are sent */
        plat_bta_job();
    PROF_ADD(PR_FXJ, pt);
    if (arg & 0x100u) {
        plat_cpu2_sync();
        a = c2_chain;
        if (a) {
            c2_chain = 0;
            c2_chained = 1;
            plat_cpu2_sync();
            core2_job(a);
        }
    }
}
/* a NaN or an infinity in the mix (a fault in a voice or an effect: it would stay in their states and silence everything
 * until a restart): that block silent, then every state that could hold it cleared, the settings kept. eng_heals: how
 * many times (the Debug page) */
static uint8_t heal_due;
volatile uint16_t eng_heals;
static int finite_bits(float x)
{
    union { float f; uint32_t u; } b = {x};
    return (b.u & 0x7F800000u) != 0x7F800000u;
}
static __attribute__((noinline)) void heal(void)
{
    int t, k;
    heal_due = 0;
    eng_heals++;
    synth_cut(SY);
    for (t = 0; t < NTRK; t++)
        if (eng_drum[t]) {
            dl_init(t);
            dl_filter_update(t);
        }
    for (k = 0; k < 2; k++) {
        fx_clear(FXS(k));
        zerof(snd_buf[0][k], 256);
        zerof(snd_buf[1][k], 256);
        zerof(fx_ret[k][0], 256);
        zerof(fx_ret[k][1], 256);
    }
    snd_n = 0;
    master_clear(MST);
}
/* the effects' job, when it runs on the second core, from the block's start: beside the first core's sequencer.
 * fx_done waits for it (or runs it here, if the second core failed) and sets the knobs locked meanwhile */
static int fx_done(void)
{
    int k, failed;
    if (!fx_c2)
        return 0;
    failed = c2_wait();
    if (failed)
        fx_job_timed(0);
    fx_c2 = 0;
    for (k = 0; k < 2; k++)
        if (fx_dirty >> k & 1u)
            fx_apply(k);
    fx_dirty = 0;
    return failed;
}
/* the sends' memory from the one pool, each block before their job (their effects as set: drain's). Whoever holds
 * memory keeps it (a track's slot, the master's, a send: none takes another's). FX 1 first, then FX 2, each where it
 * is while its effect needs as much, else the first free run beside the others (send_fit); a send left without
 * memory is silent ("memory full, so it's silent"). Then the master's slot (fx.h master_need: its effect, tape's wow a
 * block) the same (none: it passes dry); the tracks' slots after both (synth.c ins_alloc). A project loaded
 * (engine_pool_fresh): every slot gives its memory back and takes it again in that order, a few blocks (the old
 * effects' last block fading out), so what fitted when it was saved fits again. Memory newly given is cleared a slice a
 * block (efx.h EFX_CLR: fx_memory, master_memory) */
static int8_t snd_at[2] = {-1, -1};
static uint8_t snd_nb[2];
static int8_t mpl_at = -1;                                 /* the master's memory: its first block, how many */
static uint8_t mpl_nb;
#ifdef PLAT_HOST
int engine_send_nb(int k) { return k == 2 ? mpl_nb : snd_nb[k & 1]; }   /* (host: expect sendnb1, sendnb2) */
#endif
/* where send k's need blocks go, the others (m: the tracks', the master's) and the other send (where it is, at no)
 * kept: the first free run; else -2 when the two fit at the pool's start, FX 1 then FX 2, clear of the others (the
 * other's lines start over there: the sends' runs never split the pool); else -1 (the pages: engine_fits) */
static int send_fit(int k, int need, int no, const efx_mask_t *m)
{
    efx_mask_t a = *m;
    const int o = !k;
    int at;
    if (snd_at[o] >= 0)
        efx_mark(&a, snd_at[o], no);
    at = efx_fit(&a, need);
    if (at < 0 && snd_at[o] >= 0 && need + no <= EFX_NB && !efx_meets(m, 0, need + no))
        at = -2;
    return at;
}
static __attribute__((noinline)) void pool_take(void)       /* (one of them needs more or fewer blocks than it holds) */
{
    int k, need[2];
    efx_mask_t t = {{0}}, m, s = {{0}};
    const int fresh = pool_fresh != 0;
#if FM1B_SD
    synth_cs_mark(&t);                                     /* (the card streams' rings: theirs while they play) */
#endif
    if (fresh) {                                           /* (the tracks' given back this block: efx_send_wait 2) */
        pool_fresh--;
        snd_at[0] = snd_at[1] = mpl_at = -1;
        for (k = 0; k < 2; k++)                            /* (and the sends' and the master's: a delay asks for what */
            fx_memory(FXS(k), 0, 0);                       /* its time needs, never fewer than it holds, so the last */
        master_memory(MST, 0, 0);                          /* project's longer delay kept the reverb out) */
    } else
        synth_slots_mark(SY, &t, -1);
    m = t;
    if (mpl_at >= 0)
        efx_mark(&m, mpl_at, mpl_nb);
    for (k = 0; k < 2; k++) {
        int md;
        need[k] = fx_need(FXS(k));
        if (snd_at[k] >= 0 && snd_nb[k] != need[k]) {
            if (fx_effect(FXS(k), &md) == EF_DELAY && need[k] > snd_nb[k] &&
                (send_fit(k, need[k], snd_nb[!k], &m) == -1 || fx_regrow(FXS(k))))
                need[k] = snd_nb[k];               /* (a delay's longer time: no run for it, it keeps its own and halves
                                                    * its time, efx_delay_secs; a run, a block fading first) */
            else
                snd_at[k] = -1;
        }
    }
    for (k = 0; k < 2; k++)
        if (need[k] && snd_at[k] < 0) {
            int at = send_fit(k, need[k], need[!k], &m);
            if (at == -2) {                                /* (FX 1 at the start, FX 2 after it) */
                snd_at[0] = 0;
                snd_at[1] = (int8_t)need[0];
            } else
                snd_at[k] = (int8_t)at;
        }
    for (k = 0; k < 2; k++) {
        snd_nb[k] = (uint8_t)(snd_at[k] >= 0 ? need[k] : 0);
        if (snd_at[k] >= 0) {
            efx_mark(&s, snd_at[k], snd_nb[k]);
            efx_mark(&t, snd_at[k], snd_nb[k]);
        }
    }
    {
        int mn = master_need(MST);
        if (mpl_at >= 0 && mpl_nb != mn) {
            if (master_effect(MST) == EF_DELAY && mn > mpl_nb && (efx_fit(&t, mn) < 0 || master_regrow(MST)))
                mn = mpl_nb;                       /* (as a send's delay: it keeps its own, or fades a block first) */
            else
                mpl_at = -1;
        }
        if (mn && mpl_at < 0)
            mpl_at = (int8_t)efx_fit(&t, mn);
        mpl_nb = (uint8_t)(mpl_at >= 0 ? mn : 0);
        if (mpl_at >= 0)
            efx_mark(&s, mpl_at, mpl_nb);
        efx_send_wait = (uint8_t)(fresh ? 2 : (need[0] && snd_at[0] < 0) || (need[1] && snd_at[1] < 0) || (mn && mpl_at < 0));
    }
    efx_send_used = s;
}
static void pool_sends(void)
{
    /* each holds what it needs, almost every block: nobody else's memory is looked at and none moves (pool_take would
     * leave snd_at, mpl_at and efx_send_used as they are) */
    if (pool_fresh || fx_need(FXS(0)) != snd_nb[0] || fx_need(FXS(1)) != snd_nb[1] || master_need(MST) != mpl_nb)
        pool_take();
    else
        efx_send_wait = 0;
    for (int k = 0; k < 2; k++)
        fx_memory(FXS(k), snd_at[k] >= 0 ? efx_pool[(int)snd_at[k]] : 0, snd_nb[k]);
    master_memory(MST, mpl_at >= 0 ? efx_pool[(int)mpl_at] : 0, mpl_nb);
}
/* the voices shared out as the cores go (render_sub): the stretch's voices in ws_ord (grouped by engine: each core
 * fetches an engine's code once), the second core taking from the bottom, the first from the top, until they meet;
 * neither decides the split ahead, so neither waits on the other's misjudged half (a whole knit voice is ~12 % of a
 * block: a split fixed ahead could miss by that, on 2026-10-19's FM-1 by 25 points). No atomics between the cores:
 * each writes its own count, syncs, then reads the other's (Dekker's order: one of two that took the same voice sees
 * it, and gives it back); a voice both gave back the first core renders after the wait. Core 1 checks the index it
 * reads (on some FM-1s its reads come back wrong now and then: loom_cpu1.h) */
static int8_t ws_ord[NVOICE];
static int32_t ws_n = NVOICE;                              /* the queue's length this stretch (synth_order) */
static volatile int32_t ws_a, ws_b;                        /* taken: by the second core (the bottom), the first (the top) */
static int ws_take1(void)                                  /* the second core's next voice, -1 none */
{
    int32_t a = ws_a + 1, vi;
    ws_a = a;
    plat_cpu2_sync();
    if (a + ws_b > ws_n || a > ws_n) {
        ws_a = a - 1;
        plat_cpu2_sync();
        return -1;
    }
    vi = ws_ord[a - 1];
    return vi >= 0 && vi < NVOICE ? vi : -1;
}
static int ws_take0(void)                                  /* the first core's next voice, -1 none */
{
    int32_t b = ws_b + 1;
    ws_b = b;
    plat_cpu2_sync();
    if (ws_a + b > ws_n) {
        ws_b = b - 1;
        plat_cpu2_sync();
        return -1;
    }
    return ws_ord[ws_n - b];
}
static volatile uint32_t c2_ticks;                         /* the second core's voices' time this stretch */
/* what it renders into is silent when it starts: cleared by the first core after each stretch, beside the master
 * (render_after), which the block waits for anyway; else (the second core failed) before the next */
static uint32_t c2_used;                                  /* the frames of them that may hold something */
static void c2_clear(void)
{
    for (int k = 0; k < 4; k++)
        zerof(c2_lr[k], c2_used);
#if TRK_TAP
    if (c2_tapped)
        zerof((float *)(void *)c2_trk, c2_used * (sizeof c2_trk[0] / (sizeof(float))));
    c2_tapped = 0;
#endif
    c2_used = 0;
}
static void core2_job(uint32_t arg)
{
    uint32_t n = arg & 0xFFu ? arg & 0xFFu : 256u;
    const uint32_t t0 = plat_cycles();
    PROF_T(pt);                                           /* (the clock: a timer both cores read) */
    int vi;
    while ((vi = ws_take1()) >= 0) {
#if TRK_TAP
        if (synth_tap[1].p) {
            const int t = synth_tap_trk(SY, vi);
            if (t >= 0 && t < NTRK)
                c2_tapped |= 1u << t;
        }
#endif
        synth_render_on(SY, 1, vi, vi + 1, c2_l, c2_r, c2_s1, c2_s2, n);
    }
    c2_ticks = plat_cycles() - t0;
    PROF_ADD(PR_SYNTH1, pt);
}

/* (the host's load model's estimate of the split, app/host.c load_model; the FM-1 shares the voices out as the cores
 * go: render_sub) where the pool splits between the cores: the second renders voices [0, k), the first [k, NVOICE) and
 * the drum tracks, so k evens the two out. A free voice is the lowest one (synth.c find_voice): with a
 * fixed half, eight voices or fewer all landed on the second core while the first waited (and the
 * overload guard's eight did too). The cost in rough units: a synth voice 4 (brocade's more, by its saws,
 * and cane's bell about one and a quarter: synth_voice_cost), a drum voice 2, a drum track's own filter and mix 1 (tests/host: ~180, ~95 and ~50
 * instructions a sample). Of the k that
 * do best, the one nearest the middle (the old fixed split). The same k with one core or two: the
 * samples stay the same either way (only the order of the halves' sum depends on k). */
static uint8_t split_units[2], split_blk[4], split_last[3];   /* (the profiler: the block's first stretch's voices taken
                                                              * by the second core and the first, late; its last's) */
static uint32_t split_at(int extra2, int top)          /* voices [0, top) shared out: the second core's [0, k) */
{
    int pre[NVOICE + 1], i, k, t, drum = 0, best = top / 2, cost = 1 << 30;
    for (t = 0; t < NTRK; t++)
        if (eng_drum[t]) {
            int nv = drumline_voices(DL(t));
            if (nv)
                drum += 1 + 2 * nv + (epar[t][TP_CTYPE] != EF_OFF && epar[t][TP_CMIX]) +
                        (epar[t][TP_ITYPE] != EF_OFF && epar[t][TP_S2MIX]);   /* (+ its slots) */
        }
    pre[0] = 0;
    for (i = 0; i < top; i++)
        pre[i + 1] = pre[i] + synth_voice_cost(SY, i);
    for (k = 0; k <= top; k++) {
        int a = pre[k] + extra2, b = pre[top] - pre[k] + drum, c = a > b ? a : b;
        int dk = k > top / 2 ? k - top / 2 : top / 2 - k, db = best > top / 2 ? best - top / 2 : top / 2 - best;
        if (c < cost || (c == cost && dk < db)) {
            cost = c;
            best = k;
            split_units[0] = (uint8_t)(b > 255 ? 255 : b);   /* (the profiler: the first core's, the second's) */
            split_units[1] = (uint8_t)(a > 255 ? 255 : a < 0 ? 0 : a);
        }
    }
    return (uint32_t)best;
}

#if TRK_TAP
#define TAPS_ON (synth_tap[0].p != 0)
#else
#define TAPS_ON 0
#endif
/* A stretch's melodic pair ends with the second core's voices, then both returns. When both run a block behind (fx_ret,
 * whole before the block's first stretch: ret_late), render_sub leaves them, and the voices too unless something hears
 * the pair or the sends in between (c2_late_in), to the two cores: the one that runs the master adds the left side
 * before it, the first the right one meanwhile, and then the sends, which the master does not need */
static uint8_t ret_late, c2_late_in;
static volatile uint8_t mst_left, mst_right;              /* the side is in */
static void ret_add(int k, int c, uint32_t n) { ret[k][c].pk = add_peak(mel_lr[c], ret[k][c].s, &ret[k][c].g, n); }
static void ret_meter(int k) { meter_put(AUX_FX1 + k, ret[k][0].pk, ret[k][1].pk, ret[k][0].g.tgt, ret[k][0].g.tgt); }
static __attribute__((noinline)) void c2_in(int k, uint32_t n, uint32_t at)   /* the second core's side k, or its send k - 2 */
{
    fx_add(k < 2 ? mel_lr[k] : snd_new[k - 2] + at, c2_lr[k], n);
}
static __attribute__((noinline)) void mel_side(int c, uint32_t n)
{
    if (c2_late_in)
        c2_in(c, n, 0);
    ret_add(0, c, n);
    ret_add(1, c, n);
}
/* FX 1 into FX 2: the FX 1 track's second send */
static void ret_after(uint32_t n, uint32_t at)
{
    const float *rl = ret[0][0].s, *rr = ret[0][1].s;
    if (epar[AUX_FX1][TP_SEND2]) {
        const float s = (float)epar[AUX_FX1][TP_SEND2] * (1.0f / 127.0f) * 0.5f;
        float *const s2 = snd_new[1] + at;
        for (uint32_t i = 0; i < n; i++)
            s2[i] += (rl[i] + rr[i]) * s;
    }
}
/* the second core's half of the tracks' buses split across the cores (synth_bus_join), beside the first's: into its own
 * buffers, which join the mix after */
static void join_job(uint32_t n) { synth_bus_join(SY, 1, c2_l, c2_r, c2_s1, c2_s2, n); }

/* the metronome: a short sine tick on the beat (higher on the bar), into the percussion group; the
 * sequencer says when (the sink's metro) */
static __attribute__((noinline)) void metro_tick(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n && metro_left; i++, metro_left--) {
        float env = (float)metro_left * (1.0f / 1800.0f), v = fm_sin_turns(metro_ph) * env * env * 0.5f;
        metro_ph += metro_inc;
        if (metro_ph >= 1.0f)
            metro_ph -= 1.0f;
        perc_l[i] += v;
        perc_r[i] += v;
    }
}

/* AUDITION (ui.c hear_*): the sample alone, at its own speed, added to the output after the master: no track, kit key or
 * effect touches it. The card build streams it from its file, its ring lent by the effects pool, nothing in flash and no
 * slot taken: the main loop starts it (AUD_FILL) and, once it is AUD_DONE, takes the ring back; here it waits for its
 * first frames. The standard build plays it from the bank. It ends with the sample, or fades out when told to stop */
#define AUD_GAIN 0.24f                                    /* (about a note of the sample engine at a new track's level) */
enum { AUD_OFF, AUD_FILL, AUD_PLAY, AUD_FADE, AUD_DONE };
#if LOOM_CARD
#define AUD_FIRST 1024u                                   /* frames there before it starts */
static cs_stream_t aud_st;
static struct { volatile uint8_t on; uint32_t pos; float fr, inc; } aud;
#else
static struct { volatile uint8_t on; uint8_t smp; int32_t pos; float fr; } aud;
#endif
static __attribute__((noinline)) void aud_mix(uint32_t n)
{
    uint32_t k;
#if LOOM_CARD
    if (aud.on == AUD_FILL && (aud_st.hi >= aud_st.end || aud_st.hi >= AUD_FIRST))
        aud.on = AUD_PLAY;
    if (aud.on != AUD_PLAY && aud.on != AUD_FADE)
        return;
    k = (uint32_t)cs_play(&aud_st, &aud.pos, &aud.fr, aud.inc, tl, tr, (int)n, 0);
#else
    const smp_t *const s = smp_get(aud.smp);
    smp_cache_t c;                                        /* (its window decoded again each block: no RAM kept) */
    smp_cache_reset(&c);
    k = s ? (uint32_t)smp_play(&c, s, &aud.pos, &aud.fr, (float)s->rate * (1.0f / 44100.0f), 1, 0, (int32_t)s->n, tl,
                               (int)n) : 0u;              /* (none: the bank is being rewritten) */
#endif
    const int fade = aud.on == AUD_FADE;
    float g = AUD_GAIN;
    const float d = fade ? g / (float)n : 0.0f;
    for (uint32_t i = 0; i < k; i++, g -= d) {
        const float x = tl[i] * g;
        mix_l[i] += x;
        mix_r[i] += LOOM_CARD ? tr[i] * g : x;
    }
    if (fade || k < n)
        aud.on = LOOM_CARD ? AUD_DONE : AUD_OFF;
}
#ifdef PLAT_HOST
#define HOST_ON(b) (synth_host_solo >> (b) & 1u)  /* the host's stems (host.c LOOM_SOLO) */
#else
#define HOST_ON(b) 1
#endif
/* one stretch: the upper half of the voices and the drumlines here while the second core renders the
 * lower half; then the halves are summed in the order one core always used, the FX tracks, the master */
/* the drum tracks (the first core's: render_sub), each kit's pair into perc and its sends into d1, d2 (s1, s2: the
 * voices come after; this stretch's master output while the melodic filter runs, the voices' sends filtered apart);
 * the drums' filter on them all (master_group_filter: the pair and the sends, as one); the metronome after it */
static int8_t dg_ord[NVOICE];                      /* the drums group's synth voices this stretch (render_sub), on the
                                                    * first core before the drums' filter: a slice track's break */
static int dg_n;
static void render_drums(uint32_t n, float *d1, float *d2)
{
    int t;
    PROF_T(pd);
    for (t = 0; t < NTRK; t++) {
        float g, gl, gr, dry;
        int rumble;
        uint32_t sent;                                    /* the sends with something in them (1: ts1, 2: ts2) */
        if (!eng_drum[t] || !synth_slots_ring(SY, t, drumline_sounding(DL(t)), n))
            continue;                                     /* (silent, its slots rung out) */
        PROF_T(pt1);
        zerof(tl, n);
        zerof(tr, n);
        drumline_amute(DL(t), eng_akeys[t]);              /* (the keys muted at the mixer: the unit's now) */
        rumble = epar[t][TP_CTYPE] == EF_RUMBLE || epar[t][TP_ITYPE] == EF_RUMBLE;
        if (rumble) {                                     /* (its rumble hears the kicks alone) */
            zerof(tk, n);
            sent = drumline_render_kick(DL(t), tl, tr, ts1, ts2, tk, n);
        } else
            sent = drumline_render(DL(t), tl, tr, ts1, ts2, n);
        synth_kit_slots(SY, t, tl, tr, rumble ? tk : 0, n);   /* its slots, after its bus filter (the keys' sends
                                                          * taken before them, through the filter too) */
        g = perf_mute[t] || eng_amix[t] == AMIX_MUTE || !HOST_ON(t) ? 0.0f : tp_level_gain(epar[t][TP_LEVEL]);
        pan_gains(epar[t][TP_PAN] + perf_pan[t], &gl, &gr);
        dry = eng_amix[t] == AMIX_WET ? 0.0f : g;         /* (wet only: the dry off, the sends on) */
        glide_set(&trk_glide[t][GL_L], dry * gl);
        glide_set(&trk_glide[t][GL_R], dry * gr);
        const uint32_t pl = add_peak(perc_l, tl, &trk_glide[t][GL_L], n), pr = add_peak(perc_r, tr, &trk_glide[t][GL_R], n);
        meter_put(t, pl, pr, g * gl, g * gr);
#if TRK_TAP
        if (synth_tap[0].p)
            tap_drum(t, tl, tr, pl > pr ? pl : pr, trk_glide[t][GL_SEND].cur < 0.0f ? g : trk_glide[t][GL_SEND].cur, g, n,
                     gl, gr);
#endif
        glide_set(&trk_glide[t][GL_SEND], g);
        if (!glide_rests(&trk_glide[t][GL_SEND])) {       /* (on the way, it steps through both) */
            if (!(sent & 1u))
                zerof(ts1, n);
            if (!(sent & 2u))
                zerof(ts2, n);
            sent = 3u;
        }
        if (sent & 1u)                                    /* (an empty send adds only zeros) */
            fx_add_glide(d1, ts1, &trk_glide[t][GL_SEND], n);
        if (sent & 2u)
            fx_add_glide(d2, ts2, &trk_glide[t][GL_SEND], n);
        PROF_DO(eng_prof_drum[t] += plat_cycles() - pt1);
        (void)pt1;
    }
    for (int k = 0; k < dg_n; k++)                        /* the drums group's synth tracks, into the drums' sum */
        synth_render_on(SY, 0, dg_ord[k], dg_ord[k] + 1, perc_l, perc_r, d1, d2, n);
    if (master_group_on(MST, MF_DRUMS)) {
        PROF_T(pg);
        DSP_FAR(master_group_filter)(MST, MF_DRUMS, perc_l, perc_r, d1, d2, n);
        PD_LAP(PD_DGRPF, pg);
    }
    if (metro_left)
        metro_tick(n);
    PROF_ADD(PR_DRUM, pd);
}
/* the second core was still at the effects when the voices started: has it taken them (c2_chain), or is it free
 * without them (then the slot is cleared and its job started here)? -> still late (neither yet) */
static int c2_late(uint32_t arg, int *on2)
{
    plat_cpu2_sync();
    if (c2_chained) {                                     /* it went on to the voices by itself */
        *on2 = 1;
        return 0;
    }
    if (plat_cpu2_busy())
        return 1;
    c2_chain = 0;                                         /* done before it saw the slot (it no longer reads it) */
    plat_cpu2_sync();
    if (c2_chained) {
        *on2 = 1;
        return 0;
    }
    fx_done();
    *on2 = c2_run ? c2_run(core2_job, arg | 0x100u) : 0;
    return 0;
}
/* the master on a stretch, on the second core (mst_at, mst_k: where in the block, how long) */
static uint32_t mst_at, mst_k;
static volatile uint8_t mst_ran;
static void mst_run(void)
{
    if (ret_late) {
        mel_side(0, mst_k);
        plat_cpu2_sync();
        mst_left = 1;
#ifdef PLAT_HOST
        if (!mst_right) {                                 /* (its second core is a call within the first's) */
            mel_side(1, mst_k);
            mst_right = 1;
        }
#endif
        while (!mst_right)
            plat_cpu2_sync();
        ret_meter(0);
        ret_meter(1);
    }
    DSP_FAR(master_process)(MST, perc_l, perc_r, mel_l, mel_r, mix_l + mst_at, mix_r + mst_at, mst_k);
}
static void mst_job(uint32_t arg)
{
    PROF_T(pm);
    (void)arg;
    mst_ran = 1;
    mst_run();
#if LOOM_DIAG
    pm = plat_cycles() - pm;
    eng_prof[PR_MST] += pm;
    eng_pd[PD_MC2] += pm;                                 /* (the detail: the master's time on the second core) */
#endif
    (void)pm;
}
/* (what a block hardly ever runs is a function of its own, left in the flash: the render's own code is in RAM,
 * tools/ram_far.py) the stretch's master on this core: the second did not take it, or failed before it began */
static __attribute__((noinline)) void mst_here(void)
{
    mst_run();
}
static void mst_finish(void)
{
    uint8_t k;
    if (!mst_pend)
        return;
    mst_pend = 0;
    if (c2_wait() && !mst_ran)                            /* (the second core failed before it began: here) */
        mst_here();
    for (k = 0; k < mk_n; k++)                            /* the keys held meanwhile, in order */
        master_key(MST, mk_q[k].src, mk_q[k].vel, mk_q[k].kit);
    mk_n = 0;
    for (; mst_modm; mst_modm &= mst_modm - 1u)           /* and the MOD track's values */
        master_set(MST, __builtin_ctz(mst_modm), mst_modv[__builtin_ctz(mst_modm)]);
}
/* the riser (a song slot's RISE and TAIL, seq.c riser_plan): noise through a band-pass, rising evenly in dB (-40 to 0)
 * and in pitch (250 Hz to 12 kHz) to the slot's start, then its tail falling to silence with the band closing; into the
 * melodic bus (after its filter) and, rising with it, FX 2. Its place in the rise or tail runs on by the samples and
 * is held to the sequencer's sixteenth; the band's coefficients every 16 samples. A tail only after a rise */
#define RS_LEVEL 0.35f                                    /* its top, into the melodic bus */
#define RS_SEND 0.5f                                      /* into FX 2 at its top */
static struct { float p, ic1, ic2, gain; uint32_t rnd; uint8_t kind; } rs;
static __attribute__((noinline)) void riser_run(float *l, float *r, float *snd, uint32_t n)
{
    int kind = seq.playing ? seq.rise_kind : 0;
    uint32_t i, j;
    float len = (float)(seq.rise_len ? seq.rise_len : 1u), six = 44100.0f * 15.0f / seq_tempo(&seq);
    float lo = (float)seq.rise_at / len, hi = ((float)seq.rise_at + 1.0f) / len, dp = 1.0f / (six * len);
    float ic1 = rs.ic1, ic2 = rs.ic2, gain = rs.gain;
    uint32_t rnd = rs.rnd ? rs.rnd : 0x2545F491u;
    if (kind == 2 && rs.kind == 0)                        /* (a tail with no rise before it: none) */
        kind = 0;
    if (!kind && gain < 1e-5f) {
        rs.kind = 0;
        rs.gain = 0.0f;
        rs.ic1 = rs.ic2 = 0.0f;
        return;
    }
    if (kind != rs.kind)                                  /* (a rise, or its tail, from its place now) */
        rs.p = lo;
    rs.kind = (uint8_t)kind;
    for (i = 0; i < n; i += 16) {
        uint32_t m = n - i < 16u ? n - i : 16u;
        float p = rs.p, db, hz, g, k = 0.6f, a1, a2, a3, want, step, send;
        if (p < lo) p = lo;
        if (p > hi) p = hi;
        if (p > 1.0f) p = 1.0f;
        if (kind == 1) {
            db = -40.0f + 40.0f * p;
            hz = 250.0f * fm_exp2f(p * 5.585f);           /* (x48: 12 kHz) */
            send = RS_SEND * p;
        } else {
            db = -60.0f * p;
            hz = 12000.0f * fm_exp2f(-p * 5.585f);
            send = RS_SEND * (1.0f - p);
        }
        want = kind ? RS_LEVEL * fm_db2lin(db) : 0.0f;
        step = (want - gain) / (float)m;
        g = fm_tanf(3.14159265f * hz / 44100.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        for (j = 0; j < m; j++) {
            float x, v1, v2, v3, y;
            rnd = rnd * 1664525u + 1013904223u;
            x = (float)(int32_t)rnd * (1.0f / 2147483648.0f);
            v3 = x - ic2;
            v1 = a1 * ic1 + a2 * v3;
            v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            gain += step;
            y = k * v1 * gain;                            /* (k: the band's peak at unity) */
            l[i + j] += y;
            r[i + j] += y;
            snd[i + j] += y * send;
        }
        rs.p = p + dp * (float)m;
    }
    rs.ic1 = fm_flush(ic1);
    rs.ic2 = fm_flush(ic2);
    rs.gain = gain;
    rs.rnd = rnd;
}

/* the song's place, sixteenths (the gate: dsp/efx.h EFX_SONG), as the block begins and a frame on. The sequencer's while
 * it plays on its own clock (a block ahead with la_ok); else it runs on at the tempo, stepped right at each sixteenth of
 * a clock followed */
static float song_now, song_inc;
static void song_place(uint32_t n)
{
    static float next;
    static uint32_t tick;
    float six = seq_song_six(&seq, EFX_SONG);
    song_inc = seq_tempo(&seq) * (1.0f / (15.0f * 44100.0f));
    if (six >= 0.0f)
        six -= la_ok ? (float)n * song_inc : 0.0f;
    else if (seq.playing && seq.ext && !seq.pll && seq.step_tick != tick)
        six = (float)((seq.step_tick - 1u) % EFX_SONG);
    else
        six = next;
    tick = seq.step_tick;
    song_now = six < 0.0f ? six + (float)EFX_SONG : six;
    next = song_now + (float)n * song_inc;
    next -= next >= (float)EFX_SONG ? (float)EFX_SONG : 0.0f;
}
/* the second core failed: what it took, here (it may not have) */
static __attribute__((noinline)) void c2_again(uint32_t n)
{
    synth_bus_reset(SY, 1);
    c2_clear();
    c2_used = n;
    for (int i = 0; i < ws_a && i < ws_n; i++)
        synth_render_on(SY, 0, ws_ord[i], ws_ord[i] + 1, c2_l, c2_r, c2_s1, c2_s2, n);
}
static void render_sub(uint32_t n, uint32_t at)
{
    uint32_t arg = n & 0xFFu, pt, ps;
    float *const s1 = snd_new[0] + at, *const s2 = snd_new[1] + at;   /* (the stretch's sends) */
    int on2 = 0, k, vi, i, late, late_at0, failed;
    const int melf = master_group_on(MST, MF_MEL);       /* the melodic filter: the kits' sends kept apart till it ran */
    PROF_T(pp);
    PROF_DO(eng_prof[PR_SUBS]++);
    zerof(perc_l, n);
    zerof(perc_r, n);
    zerof(mel_l, n);
    zerof(mel_r, n);
    const uint32_t dm = perf_tick(n);                     /* (the synth tracks in the drums group: seq, a slice track's) */
    efx_song = song_now + (float)at * song_inc;
#if TRK_TAP
    tap_set(n, at);                                       /* the USB audio input's tracks: this stretch's sinks */
#endif
    synth_conductor(seq.brain_key, BRAIN_SCALE[seq.brain_scale % NBS], seq.brain_chord);   /* (tartan's in key and
                                                           * conductor chords) */
    synth_drum_tracks(SY, dm);
    synth_prepare(SY, n);                                 /* the shared per-chunk values, before either core renders */
    ws_n = synth_order(SY, ws_ord);
    synth_idle(SY, ws_ord, ws_n, n);                      /* (the silent voices: moved on here, not taken) */
    dg_n = 0;
    if (dm) {                                             /* the drums group's out of the cores' queue: the first core's */
        for (i = k = 0; i < ws_n; i++) {
            const int vt = synth_voice_trk(SY, ws_ord[i]);
            if (vt >= 0 && vt < NTRK && (dm >> vt & 1u))
                dg_ord[dg_n++] = ws_ord[i];
            else
                ws_ord[k++] = ws_ord[i];
        }
        ws_n = k;
    }
    ws_a = ws_b = 0;
    if (c2_used)
        c2_clear();
    c2_used = n;
    plat_cpu2_sync();
    c2_chained = 0;
    late = late_at0 = fx_c2 && plat_cpu2_busy();          /* the second core still at the effects' job (begun with the
                                                           * block): it takes the voices straight after it (c2_chain),
                                                           * or, past it already, the first starts it (c2_late) */
    if (!late) {
        fx_done();                                        /* (done already, or one core) */
        on2 = c2_run ? c2_run(core2_job, arg | 0x100u) : 0;
    } else {
        c2_chain = arg | 0x100u;
        plat_cpu2_sync();
    }
    PROF_ADD(PR_PREP, pp);
    pp = PROF_NOW();
    if (melf) {
        zerof(mix_l + at, n);
        zerof(mix_r + at, n);
    }
    PD_LAP(PD_GAPS, pp);
    const uint32_t tp = plat_cycles();
    c2_ticks = 0;
    render_drums(n, melf ? mix_l + at : s1, melf ? mix_r + at : s2);   /* the drums first, always: only this core renders them, so
                                                           * the voices both cores can take are left for the end (with
                                                           * the drums last, the second core, late from the effects,
                                                           * found the queue empty and waited while this one did them) */
    pp = PROF_NOW();
    synth_split_ready(SY, n);                             /* (its split pairs, the drums' scratch until now, cleared) */
    ps = PROF_NOW();
    PD_ADD(PD_GAPS, ps - pp);
    if (late)
        late = c2_late(arg, &on2);
    while ((vi = ws_take0()) >= 0) {
        synth_render_on(SY, 0, vi, vi + 1, mel_l, mel_r, s1, s2, n);
        if (late)
            late = c2_late(arg, &on2);
    }
    PROF_ADD(PR_SYNTH0, ps);
    pt = PROF_NOW();
    const uint32_t tv = plat_cycles() - tp;
    /* One wait for the effects and any voices they picked up, even if
     * they took the last voice between c2_late and ws_take0. */
    if (fx_c2) {
        failed = fx_done();
        plat_cpu2_sync();
        on2 = c2_chained;
    } else
        failed = on2 && c2_wait();
    c2_chain = 0;
    if (n >= 128u)
        synth_share(SY, (float)(tv + c2_ticks) * 0.5f / (float)n);
    if (on2 && failed) {
        c2_again(n);
    } else if (on2) {
        PROF_ADD(PR_WAIT, pt);                            /* what the first core waited for the second */
#if TRK_TAP
        if (synth_tap[0].p)
            tap_due = n;                                  /* (its tracks: in c2_trk, whole only when it did not fail) */
#endif
    }
    ps = PROF_NOW();                                      /* (the detail: what follows to the mix, PD_GAPS) */
    for (i = ws_a; i < ws_n - ws_b; i++)                  /* any both gave back */
        synth_render_on(SY, 0, ws_ord[i], ws_ord[i] + 1, mel_l, mel_r, s1, s2, n);
#if LOOM_DIAG
    split_last[0] = (uint8_t)ws_a;                        /* (the profiler: the voices each core took) */
    split_last[1] = (uint8_t)ws_b;
    split_last[2] = (uint8_t)(late_at0 ? 128u : 0u);
    if (at == 0) {
        split_blk[0] = split_last[0];
        split_blk[1] = split_last[1];
        split_blk[2] = split_last[2];
    }
#endif
    (void)late_at0;
    pt = PROF_NOW();
    PD_ADD(PD_GAPS, pt - ps);
    ps = pt;                                              /* (ps: the detail's laps) */
    const int rise = seq.rise_kind || rs.kind || rs.gain != 0.0f;
    ret_late = fx_lag_on[0] && fx_lag_on[1];              /* (a send in time needs the other's return, or its place) */
    c2_late_in = ret_late && !melf && !rise && !synth_bus_joins(SY, n);
    {   /* the buses split across the cores: their stages, once both are in: every second one on the second core, into
         * its buffers before they join (not with the USB audio input's tracks: one writer) */
        const int two = c2_run && !TAPS_ON && synth_bus_joins(SY, n) > 1 && c2_run(join_job, n);
        if (two) {
            synth_bus_join(SY, 0, mel_l, mel_r, s1, s2, n);
            (void)c2_wait();
        }
        PD_LAP(PD_JOIN, ps);
        for (k = 0; !c2_late_in && k < 4; k++)
            c2_in(k, n, at);
        PD_LAP(PD_C2SUM, ps);
        if (!two)
            synth_bus_join(SY, -1, mel_l, mel_r, s1, s2, n);
    }
#if FM1B_SD
    synth_cs_rings_new(SY);                               /* (again, now the notes this block began are in: a new card
                                                           * voice's ring before the main loop's next pump, not a pass
                                                           * later, its start in flash spent meanwhile at a pitch up) */
#endif
    PD_LAP(PD_JOIN, ps);
    if (melf) {                                           /* the melodic filter: the voices' pair and sends, then the
                                                           * kits' sends join (the FX returns after) */
        DSP_FAR(master_group_filter)(MST, MF_MEL, mel_l, mel_r, s1, s2, n);
        fx_add(s1, mix_l + at, n);
        fx_add(s2, mix_r + at, n);
        PD_LAP(PD_MELF, ps);
    }
    if (rise)
        riser_run(mel_l, mel_r, s2, n);                   /* the riser: after the melodic filter, into FX 2 */
    PROF_DO(eng_prof[PR_MIX] += ps - pt);
    {
        for (k = 0; k < 2; k++) {                         /* (timed apart: FX 1, FX 2) */
            PROF_T(pf);                         /* FX 1, then FX 2 (which hears FX 1's return) */
            float g = HOST_ON(8 + k) ? tp_level_gain(epar[AUX_FX1 + k][TP_CMIX]) : 0.0f;   /* (the return: its mix) */
            const float *rl = tl, *rr = tr;
            if (fx_lag_on[k]) {                           /* run a block behind (fx_job): its return for this stretch */
                rl = fx_ret[k][0] + at;
                rr = fx_ret[k][1] + at;
            } else {
                zerof(tl, n);
                zerof(tr, n);
                DSP_FAR(fx_process)(FXS(k), k ? s2 : s1, tl, tr, n);
            }
            glide_set(&ret[k][0].g, g);
            glide_set(&ret[k][1].g, g);
            ret[k][0].s = rl;
            ret[k][1].s = rr;
            if (!ret_late) {
                ret_add(k, 0, n);
                ret_add(k, 1, n);
                ret_meter(k);
            }
            if (k == 0 && !fx_lag_on[1])                  /* (FX 2 in time: it hears FX 1 now, in the same buffers) */
                ret_after(n, at);
            PROF_ADD(k ? PR_FX2 : PR_FX, pf);
        }
    }
}
/* what the master doesn't need of a stretch, beside it (engine_render): FX 1 into FX 2, the synth's meters */
static void render_after(uint32_t n, uint32_t at)
{
    uint32_t k;
    PROF_T(pt);
    for (k = 2; c2_late_in && k < 4; k++)                 /* (the second core's sends) */
        c2_in(k, n, at);
    if (fx_lag_on[1])
        ret_after(n, at);
    for (k = 0; k < NTRK; k++)                            /* the synth's meters, into the common ones */
        if (!eng_drum[k]) {
            float v = (float)synth_peak[k] * (1.0f / 16383.5f);
            if (v > trk_peak[k])
                trk_peak[k] = v;
        }
    PD_LAP(PD_MMETER, pt);
}

#define VOL_SLEW 0.0045f                                 /* MASTER's glide: ~5 ms to most of a turn (1 - e^-1 in 220 samples) */
static float vol_s;                                      /* MASTER's gain as it glides (the render only) */
_Static_assert(SY_GLFO_TRK == AUX_BRAIN, "the shared LFO's knobs are the conductor's");
float engine_glfo_now(void) { return synth_glfo_now(SY); }
float engine_duck_now(int trk) { return trk >= 0 && trk < NTRK ? synth_duck_now(SY, trk) : 0.0f; }
/* the shared LFO on the kits (synth.h GD_*; the synth moves the melodic tracks itself): once a block, over the engine's
 * own copy of the kit's knobs (epar, what drumline reads: at a hit, or each chunk for the filter), each value
 * modulated kept beside its base (the knob's, or a lock's: a write by anyone else since is the new base) and put
 * back when the LFO lets go of it. The conductor's TP_P1 picks the sound: 0 every key, 1..11 that key. Pitch is
 * not here: s_drum adds it to the hit's tuning */
static struct { int16_t p; uint8_t base, last; } gk[NTRK][NDRUM + 1];   /* (the kit's character: slot NDRUM) */
static uint8_t glfo_held;                                /* (a knob may still be the LFO's: one to let go of) */
static __attribute__((noinline)) void glfo_kits_run(int on)
{
    const uint8_t *g = epar[AUX_BRAIN];
    static const uint8_t DPD[NGD] = {DP_CUT, DP_RES, 0xFF, DP_PAN, DP_VOLUME, DP_SEND1, DP_SEND2, 0xFF};
    int route = (g[TP_LX] & 15) | (g[TP_LX2] & 15) << 4, dest = glfo_dest(g), snd = g[TP_P1];
    const float off = synth_glfo_now(SY) * (g[TP_LTYPE] == 1 + GS_PUMP ? 127.0f    /* (a pump's value is its duck, -depth..0) */
                                : fm_clampf(((float)g[TP_LAMT] - 64.0f) * (127.0f / 63.0f), -127.0f, 127.0f));
    for (int t = 0; t < NTRK; t++)
        for (int k = 0; k <= NDRUM; k++) {
            int want = -1;
            if (on && eng_drum[t] && (route >> t & 1)) {
                if (k == NDRUM)
                    want = dest == GD_CHAR ? TP_CAMT : -1;
                else if (DPD[dest] != 0xFF && (!snd || snd == k + 1))
                    want = TP_DRUM(k, DPD[dest]);
            }
            if (gk[t][k].p && gk[t][k].p - 1 != want) {    /* let go (or another destination): the base back */
                int q = gk[t][k].p - 1;
                if (epar[t][q] == gk[t][k].last)
                    epar[t][q] = gk[t][k].base;
                gk[t][k].p = 0;
            }
            if (want < 0)
                continue;
            if (!gk[t][k].p || epar[t][want] != gk[t][k].last) {   /* (fresh, or written since: its new base) */
                gk[t][k].p = (int16_t)(want + 1);
                gk[t][k].base = epar[t][want];
            }
            {
                int v = (int)((float)gk[t][k].base + off + (off >= 0.0f ? 0.5f : -0.5f));
                epar[t][want] = gk[t][k].last = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
            }
        }
}
static void glfo_kits(void)
{
    const uint8_t type = epar[AUX_BRAIN][TP_LTYPE];
    const int on = type != 0 && type <= NGS;
    if (on || glfo_held)                                  /* (off, and nothing to put back: 96 slots not looked through) */
        glfo_kits_run(on);
    glfo_held = (uint8_t)on;
}
static int glfo_kit_semis(int trk, int sound)            /* the shared LFO on a kit's pitch: semitones for a hit */
{
    const uint8_t *g = epar[AUX_BRAIN];
    int route = (g[TP_LX] & 15) | (g[TP_LX2] & 15) << 4, snd = g[TP_P1];
    float off;
    if (!g[TP_LTYPE] || g[TP_LTYPE] > NGS || glfo_dest(g) != GD_PITCH || !(route >> trk & 1) ||
        (snd && snd != sound + 1))
        return 0;
    off = synth_glfo_now(SY) * fm_clampf(((float)g[TP_LAMT] - 64.0f) * (127.0f / 63.0f), -127.0f, 127.0f);
    return (int)(off * (12.0f / 127.0f) + (off >= 0.0f ? 0.5f : -0.5f));   /* (+-12 semitones at 100 %) */
}
/* the mix as the codec's 24 bits: MASTER's gain gliding (a block's step would zipper), Felucca's -6 dBFS ceiling (2^22);
 * the scope; the block's peak and the samples' sum (not finite when one of them isn't). In halves: with MASTER at rest
 * the second core takes the second one */
static struct {
    int32_t *out;
    float vol;
    uint32_t n, rest, pk[2];                              /* (rest: its glide's step rounds to none) */
    float sum[2];
} cv;
static __attribute__((noinline)) void out_moving(int32_t *o, const float *ml, const float *mr, uint32_t n)
{                                                         /* (MASTER gliding, or a sample past 2) */
    const float vol = cv.vol;
    float vs = vol_s;
    for (; n; n--) {
        float l, r;
        vs += (vol - vs) * VOL_SLEW;
        l = *ml++ * vs;
        r = *mr++ * vs;
        l = l > 2.0f ? 2.0f : l < -2.0f ? -2.0f : l;
        r = r > 2.0f ? 2.0f : r < -2.0f ? -2.0f : r;
        *o++ = (int32_t)(l * 4194303.0f);
        *o++ = (int32_t)(r * 4194303.0f);
    }
    vol_s = vs;
}
__attribute__((noinline)) static void out_conv(uint32_t c)   /* half c */
{
    const uint32_t h = cv.n >> 2 << 1, at = c ? h : 0u, n = c ? cv.n - h : h;
    const float *ml = mix_l + at, *mr = mix_r + at;
    int32_t *o = cv.out + 2u * at;
    union { uint32_t u; float f; } pk = {0};
    float chk = 0.0f;
    const float vs = vol_s;
    uint32_t w = eng_scope_w + (at >> 1), i, m;
    for (i = 0; i < n; i++) {
        const float l = *ml++, r = *mr++, s = l + r;
        chk += s;
        m = fmag(l), pk.u = m > pk.u ? m : pk.u;
        m = fmag(r), pk.u = m > pk.u ? m : pk.u;
        *o++ = (int32_t)(l * vs * 4194303.0f);            /* (as if none were past 2, almost always) */
        *o++ = (int32_t)(r * vs * 4194303.0f);
        if (i & 1u)                                       /* every second frame to the scope */
            eng_scope[w++ & (SCOPE_N - 1u)] = (int16_t)(s * 16383.5f);
    }
    cv.pk[c] = pk.u;
    cv.sum[c] = chk;
    if (!cv.rest || !(pk.f * vs <= 2.0f))
        out_moving(o - 2u * n, ml - n, mr - n, n);
}
/* a NaN or infinity anywhere in the mix: the block silent; the states that would keep it (the voices, the effects' lines, the
 * master) cleared next block (heal) */
static __attribute__((noinline)) void out_silent(uint32_t n, float vol0)
{
    zerof(mix_l, n);
    zerof(mix_r, n);
    heal_due = 1;
    vol_s = vol0;
}
void engine_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t done = 0, i;
    float vol = (float)gain_q12 * (1.0f / 4096.0f);
    int p;
    static uint8_t was_playing;
#if TRK_TAP
    tap_k = eng_usb_stereo ? 0.0f : vol * 16384.0f;     /* (the master: 1.0 is 1 << 22 at the codec, 16384 in 16 bits;
                                                          * stereo: no taps, channels 3..10 silent) */
#endif
    PROF_T(pa);
    if (seq.playing && !was_playing)                     /* the transport started: the shared LFO from its start */
        synth_glfo_restart(SY);
    was_playing = seq.playing;
    glfo_kits();
    midi_mods(n);
    if (n > 256u)
        n = 256u;
    PROF_DO(eng_prof_frames += n);
    guard_frames += n;
    for (i = 0; i < NVOICE; i++) {                       /* (the profiler: each voice's time this block) */
        PROF_DO(synth_vblk[i] = 0);
        synth_vinfo[i] = 0;
    }
    guard_apply();
    if (heal_due)                                        /* (here: the second core is done with the last block) */
        heal();
    {
        PROF_T(pt);
        float bpm;
        drain();
        seq.in_lead = la_ok ? seq.ahead : 0u;             /* (a clock tick's time: the sequencer is that far past it) */
        seq.sync_q8 = eng_sync_q8();
        midi_block(n);
        midi_due(0);
        pool_sends();
        PROF_ADD(PR_DRAIN, pt);
        bpm = seq_tempo(&seq);
        synth_tempo(SY, bpm);
        fx_tempo(FXS(0), bpm);
        fx_tempo(FXS(1), bpm);
        master_tempo(MST, bpm);
        master_filters_block(MST, n);                 /* (the master filters' glides: once a block) */
        fx_lag_on[0] = (uint8_t)fx_lags(FXS(0));         /* (the type as set: fx_process takes it at its next call) */
        fx_lag_on[1] = (uint8_t)fx_lags(FXS(1));
        if (fx_lag_on[0] || fx_lag_on[1] || plat_bta_job_pending()) {   /* the effects' job (the last block's sends) now, on the
                                                           * second core beside the sequencer; else here */
            c2_chain = 0;
            if (c2_run && c2_run(fx_job_timed, 0x100u))
                fx_c2 = 1;
            else
                fx_job_timed(0);
        }
        if (la_ok && la_frames != n) {                    /* (a block of another size: the queue at once, then live) */
            uint32_t j = 0;
            while (j < la_n)
                la_play(la_q[j].at, &j);
            la_ok = 0;
            seq.ahead = 0;
        }
        if (la_ok) {
            la_from = 0;
            seq_keys_live(&seq, n << 8, &LIVE);           /* the keys now, at the sound's time */
        }
        else
            seq_advance(&seq, 0, &SINK);
        PROF_ADD(PR_SEQ, pt);
    }
    uint32_t la_i = 0;
    if (la_ok) {
        PROF_T(pt);
        la_play(0, &la_i);
        PROF_ADD(PR_SEQ, pt);
    }
    song_place(n);
    while (done < n) {
        uint32_t k;
        if (la_ok)                                        /* to the next queued frame (the sequencer's next stretch) */
            k = (la_i < la_n ? la_q[la_i].at : n) - done;
        else
            k = seq_until_event(&seq, n - done);
        if (mt.n && MT_AT(mt.q[0]) < done + k)                /* (to the next MIDI message's frame) */
            k = MT_AT(mt.q[0]) - done;
        if (k > n - done)
            k = n - done;
        if (k > STRETCH_MAX)
            k = STRETCH_MAX;
        if (!k)
            k = 1;
        if (mst_pend) {
            PROF_T(pw);
            mst_finish();                                 /* (the last stretch's master: done before this one renders
                                                           * into the same buffers) */
            PD_LAP(PD_MSTWAIT, pw);
        }
        render_sub(k, done);
        mst_at = done;
        mst_k = k;
        mst_ran = 0;
        mst_left = mst_right = !ret_late;
        const int m2 = c2_run && c2_run(mst_job, 0);
        if (!mst_right) {
            mel_side(1, k);
            plat_cpu2_sync();
            mst_right = 1;
        }
        if (m2) {               /* its master on the second core, beside the sequencer's call
                                                           * (which fires the next stretch's steps) and, after the last
                                                           * one, the next block's look-ahead (5 % of the first core) */
            mst_pend = 1;
        } else {
            PROF_T(pm);
            mst_here();
            PROF_ADD(PR_MST, pm);
        }
        render_after(k, done);
#if TRK_TAP
        if (tap_due)
            tap_c2();
#endif
        if (mst_left)                                     /* (the second core has added its side: long ago) */
            c2_clear();
        {
            PROF_T(pt);
            if (la_ok)
                la_play(done + k, &la_i);
            else
                seq_advance(&seq, k, &SINK);
            seq.in_lead = la_ok ? (n - done - k) << 8 : 0u;
            if (done + k < n && midi_due(done + k)) {     /* MIDI in, at its frame */
                if (la_ok) {
                    seq.ahead = (n - done - k) << 8;
                    la_from = la_i;
                    seq_keys_live(&seq, seq.ahead, &LIVE);
                } else
                    seq_advance(&seq, 0, &SINK);
            }
            PROF_ADD(PR_SEQ, pt);
        }
        done += k;
    }
    {   /* the next block, ahead: while playing on its own clock (else live, from where it is) */
        uint32_t pt = plat_cycles();                     /* (la_pct, the guard's hint: in a release too) */
        la_pct = 0;
        la_n = 0;
        la_ok = 0;
        if (la_enable && seq.playing && (!seq.ext || seq.pll) && !seq.ext_pending) {
            uint32_t t = 0;
            la_at = 0;
            la_frames = (uint16_t)n;
            seq_advance(&seq, 0, &REC);
            while (t < n) {
                uint32_t k = seq_until_event(&seq, n - t);
                if (k > n - t)
                    k = n - t;
                if (k > STRETCH_MAX)
                    k = STRETCH_MAX;
                if (!k)
                    k = 1;
                t += k;
                la_at = (uint16_t)t;
                if (t < n) {                              /* (a stretch's end: the render cuts there too) */
                    la_ev_t *e = la_put(LA_CUT, 0);
                    (void)e;
                }
                seq_advance(&seq, k, &REC);
            }
            la_ok = 1;
            seq.ahead = n << 8;
            la_pct = (plat_cycles() - pt) * 100u / (n * 544u);   /* (544 ticks of 24 MHz a frame) */
            if (la_n > la_most)
                la_most = la_n;
        } else
            seq.ahead = 0;
        PROF_ADD(PR_SEQ, pt);
    }
    zerof(snd_acc[0], 512);                              /* (the next block's sends begin silent: the job has read these) */
    if (mst_pend) {
        PROF_T(pw);
        mst_finish();                                    /* (the output needs the last stretch's) */
        PD_LAP(PD_MSTWAIT, pw);
        (void)pw;
    }
    if (aud.on)
        aud_mix(n);
    snd_n = n;                                           /* this block's sends: the next block's effects' */
    snd_new = snd_acc;
    snd_acc = snd_acc == snd_buf[0] ? snd_buf[1] : snd_buf[0];
    eng_scene_cue = seq.cue;
    eng_pump_db = master_pump_db(MST);
    eng_clip = master_clip_depth(MST);
    PROF_T(po);
    uint32_t pc = po;
    const float vol0 = vol_s;
    cv.out = out_lr;
    cv.vol = vol;
    cv.n = n;
    for (;;) {
        cv.rest = vol0 + (vol - vol0) * VOL_SLEW == vol0;
        const int two = cv.rest && c2_run && c2_run(out_conv, 1);
        out_conv(0);
        if (!two || c2_wait())
            out_conv(1);
        if (finite_bits(cv.sum[0] + cv.sum[1]))
            break;
        out_silent(n, vol0);
    }
    eng_scope_w += n >> 1;
    union { uint32_t u; float f; } pk = {cv.pk[0] > cv.pk[1] ? cv.pk[0] : cv.pk[1]};   /* (quiet: every sample under
                                                          * -60 dB; the autosave waits for it, a flash write cuts the
                                                          * audio) */
    PD_LAP(PD_OCONV, pc);
    eng_quiet = pk.f > 0.001f ? 0 : (uint16_t)(eng_quiet < 65535u ? eng_quiet + 1u : 65535u);
    for (p = 0; p < NALLTRK; p++) {                      /* meters: the loudest since the UI took them (Q14, to 2) */
        uint32_t q = (uint32_t)(fm_minf(trk_peak[p], 2.0f) * 16383.5f);
        if (q > eng_peak[p])
            eng_peak[p] = (uint16_t)q;
        trk_peak[p] = 0.0f;
    }
    eng_voices = (uint8_t)synth_voices_used(SY);
    PROF_ADD(PR_OUT, po);
    PROF_ADD(PR_ALL, pa);
#if LOOM_DIAG
    {   /* the slowest block's stages since the reader asked (its whole render the measure) */
        uint32_t d = eng_prof[PR_ALL] - prof_block0[PR_ALL];
        if (eng_prof_reset) {
            eng_prof_reset = 0;
            eng_prof_worst[PR_ALL] = 0;
#if LOOM_TRACE
            for (p = 0; p < ENG_PD_N; p++)
                eng_pd_max[p] = 0;
#endif
        }
#if LOOM_TRACE
        {   /* the detail's parts this block, permille of its budget: each one's largest, and the slowest block's */
            uint32_t bud = n * 544u, q;
            for (p = 0; p < ENG_PD_N; p++) {
                q = (eng_pd[p] - pd_block0[p]) * 1000u / bud;
                q = q > 65535u ? 65535u : q;
                pd_block0[p] = eng_pd[p];
                if (q > eng_pd_max[p])
                    eng_pd_max[p] = (uint16_t)q;
                if (d > eng_prof_worst[PR_ALL])
                    eng_pd_worst[p] = (uint16_t)q;
            }
        }
        {   /* the trace: each block's main stages in permille of its budget, the last TRACE_N */
            static const uint8_t K[TRACE_K - 2] = {PR_ALL, PR_SYNTH0, PR_SYNTH1, PR_SEQ, PR_DRUM, PR_NOTE};
            uint32_t bud = n * 544u, w = trace_w % TRACE_N, j;   /* (24 MHz / 44.1 kHz = 544.2 ticks a frame) */
            for (j = 0; j < TRACE_K - 2; j++)
                trace[w][j] = (uint16_t)((eng_prof[K[j]] - prof_block0[K[j]]) * 1000u / bud);
            trace[w][TRACE_K - 2] = (uint16_t)(eng_prof[PR_SUBS] - prof_block0[PR_SUBS]);
            trace[w][TRACE_K - 1] = (uint16_t)synth_voices_used(SY);
            trace_w++;
            if (d > eng_prof_worst[PR_ALL])          /* the slowest block: the trace around it kept, 4 blocks on */
                trace_take = trace_w + 4u;
            if (trace_w == trace_take)
                for (j = 0; j < TRACE_N; j++)
                    for (p = 0; p < TRACE_K; p++)
                        trace_worst[j][p] = trace[(trace_w + j) % TRACE_N][p];
        }
#endif
        if (d > eng_prof_worst[PR_ALL]) {
            uint32_t bud = n * 544u;
            for (p = 0; p < ENG_PROF_N; p++)
                eng_prof_worst[p] = eng_prof[p] - prof_block0[p];
            for (i = 0; i < NVOICE; i++)                 /* its voices: time (permille), engine and flags */
                eng_vworst[i] = (synth_vblk[i] * 1000u / bud) | (uint32_t)synth_vinfo[i] << 16;
            eng_vworst[NVOICE] = (uint32_t)split_blk[0] | (uint32_t)split_blk[1] << 8 | (uint32_t)split_blk[2] << 16 |
                                 (eng_prof[PR_SUBS] - prof_block0[PR_SUBS]) << 24;
            eng_vworst[NVOICE + 1] = (uint32_t)split_last[0] | (uint32_t)split_last[1] << 8 |
                                     (uint32_t)split_last[2] << 16;
        }
        for (p = 0; p < ENG_PROF_N; p++)
            prof_block0[p] = eng_prof[p];
    }
#endif
}

/* ----------------------------------------------------------------- init --- */
void engine_init(patterns_t *P, uint8_t (*par)[NTP])
{
    int t, k;
    ppar = par;
    for (t = 0; t < NALLTRK; t++) {
        for (k = 0; k < NTP; k++)
            epar[t][k] = par[t][k];
        for (k = 0; k < NTP / 8 + 1; k++)
            lock_on[t][k] = 0;
    }
    synth_clock = plat_cycles;
    {
        extern uint32_t (*seq_clock)(void);
        extern volatile uint32_t *seq_prof;
#if LOOM_DIAG
        seq_clock = plat_cycles;
        seq_prof = &eng_prof[PR_SIX];
#endif
    }
#if LOOM_DIAG
    master_prof = &eng_pd[PD_MGROUPS];                    /* (the master's parts: the detail's) */
    master_clock = plat_cycles;
#endif
    synth_init(SY, par);
    synth_kpar = (const uint8_t (*)[NTP])epar;            /* (a kit's slots follow its locks, MOD lanes and LFOs) */
    synth_split(SY, 2);                                   /* (a big bus track's voices on both cores: synth_bus_join below;
                                                           * the first core's pairs cleared after the drums) */
    tl = synth_kit_scratch(0);
    tr = synth_kit_scratch(1);
    ts1 = synth_kit_scratch(2);
    ts2 = synth_kit_scratch(3);
    tk = synth_kit_scratch(4);
    for (k = 0; k < NDL; k++)
        dl_owner[k] = 0xFF;
    for (t = 0; t < NTRK; t++) {
        dl_slot[t] = 0xFF;
        dl_punch_hp[t] = 0;
        perf_pan_base[t] = 0;
        eng_drum[t] = (uint8_t)(par[t][TP_ENGINE] == EG_DRUMLINE && dl_take(t));
        if (eng_drum[t]) {
            dl_init(t);
            dl_filter_update(t);
        }
        for (k = 0; k < GL_N; k++) {
            trk_glide[t][k].cur = -1.0f;
            trk_glide[t][k].tgt = 0.0f;
        }
        bend_c[t] = 0;
        midi_cc_forget(t);
    }
    dl_rehome();                                          /* (the silent kits: none takes a unit here) */
    for (k = 0; k < 2; k++)
        ret[k][0].g.cur = ret[k][1].g.cur = -1.0f;
    for (k = 0; k < 2; k++) {                             /* (their memory: the first block's pool_sends) */
        fx_init(FXS(k));
        fx_apply(k);
        snd_at[k] = -1;
        snd_nb[k] = 0;
    }
    efx_send_used = (efx_mask_t){{0}};
    mpl_at = -1;
    mpl_nb = 0;
    master_init(MST);
    seq_init(&seq, P, par);
    seq.mst = proj.master;
    seq.groove_type = (uint8_t)(proj.groove < NGROOVE ? proj.groove : GR_SWING);
    seq.brain_link = (uint8_t)(par[AUX_BRAIN][TP_E4] > NTRK ? NTRK : par[AUX_BRAIN][TP_E4]);
    for (t = 0; t < NSEQT; t++)
        eng_step[t] = 0;
    eng_voices_max = NVOICE;
}

/* the pages: the send's memory holds its effect */
int engine_fx_room(int slot) { return fx_room(FXS(slot & 1)); }
int engine_master_room(void) { return master_room(MST); }
/* the pages: need blocks would find room in a slot (its own memory counted free) as the allocator would place them
 * now: the others where they are, those waiting ahead of it (FX 1, FX 2, Master FX, the tracks' slots in order) each
 * in its first free run first. (A send: beside the other, or the two at the start: send_fit) */
/* a delay's line a side (22.05 kHz samples) in slot q of track trk (FX 1, FX 2: theirs; -1: the master's): what its
 * memory gives, 0 none (the pages: what its time plays, efx_delay_secs) */
int32_t engine_delay_len(int trk, int q)
{
    if (trk < 0)
        return mpl_at >= 0 ? efx_delay_len(mpl_nb, 2) : 0;
    if (trk >= NTRK) {
        const int k = trk - AUX_FX1;
        return k >= 0 && k < 2 && snd_at[k] >= 0 ? efx_delay_len(snd_nb[k], 1) : 0;
    }
    return efx_delay_len(synth_slot_nb(SY, trk, q), 0);
}
int engine_fits(int trk, int q, int need)
{
    efx_mask_t m = {{0}};
    const int me = trk < 0 ? 2 : trk >= NTRK ? trk - AUX_FX1 : 3 + trk * 2 + q;   /* (its place in the order) */
    if (!need)
        return 1;
#if FM1B_SD
    synth_cs_mark(&m);
#endif
    synth_slots_mark(SY, &m, me - 3);
    if (mpl_at >= 0 && me != 2)
        efx_mark(&m, mpl_at, mpl_nb);
    if (me < 2)
        return send_fit(me, need, snd_nb[!me], &m) != -1;
    for (int w = 0; w < me; w++) {
        const int n = w < 2 ? (snd_at[w] < 0 ? fx_need(FXS(w)) : 0) : w == 2 ? (mpl_at < 0 ? master_need(MST) : 0)
                    : synth_slot_wait(SY, w - 3), at = efx_fit(&m, n);
        if (w < 2 && snd_at[w] >= 0)
            efx_mark(&m, snd_at[w], snd_nb[w]);
        else if (n && at >= 0)
            efx_mark(&m, at, n);
    }
    return efx_fit(&m, need) >= 0;
}
#if FM1B_SD
void engine_trk_notes(int trk, uint32_t m[4]) { synth_trk_notes(SY, trk, m); }   /* (the multi page's keyboard) */
#endif
void engine_trk_held(int trk, uint32_t m[4])
{
    if (trk >= 0 && trk < NTRK && epar[trk][TP_ENGINE] == EG_MIDI) {
        for (int i = 0; i < 4; i++)
            m[i] = seq.player[trk].sent[i];
        return;
    }
    synth_trk_held(SY, trk, m);
}
