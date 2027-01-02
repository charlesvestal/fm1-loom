/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 voices: sixteen voices playing fifteen engines (synth.h), each with two ADSRs, a filter (six
 * types), a character stage (five types: drive, fold, crush, ring, tilt), a steal fade and sends; per track an LFO, a mono stack, parameter locks and
 * performance offsets.
 *
 * Time runs in SY_CHUNK (64-sample) chunks: at a chunk boundary a voice reads its track's parameters
 * (the knob, or its lock, plus the LFO's offset on the destination) and turns them into the units the
 * sample loop wants (increments, envelope rates, gains); inside the chunk only the per-sample state
 * moves, and the filter's coefficients refresh every 16 samples. A render of any length splits itself
 * at those boundaries, and every voice carries its own position in the chunk, so a block rendered as
 * 100 + 156 frames equals one of 256, and voices 0..8 on one core and 8..16 on the other never share a
 * word that either writes: the track-level values they read (LFO, pump, wobble) are computed into
 * per-chunk slots by synth_prepare() before the block is split. The LFO's fade envelope is the
 * voice's own (it counts from its note), so it scales the track's slot values per voice.
 *
 * Levels: an engine's raw cycle peaks near 1; the amp envelope, velocity (0.25 + 0.75 vel^2), the
 * preset volume ((v/127)^2) and the mix level (v/127) bring a default note to about -9 dBFS, so a
 * chord of six leaves the master's limiter something to do but not much. Float, no libm (fastmath.h),
 * no malloc, no stack buffer over 128 bytes in the render path (the audio interrupt's stack).
 *
 * knit's unison is NuSaw's (the NuSaw plugin, Copyright (c) Charles Vestal, MIT; through its FM-1 port, fm1-nusaw):
 * the detune offsets and curve, the pans, the keytracked high-pass. cane and voile are Mutable Instruments Braids'
 * models (Copyright 2012 Emilie Gillet, MIT), ported in dsp/braids.h (MIT), included below. acid is X0X's TB-303
 * (dsp/bass303.c, GPL-3.0-only: its own unit, so a LOOM-8 built with it is GPL-3.0 as a whole). */
#include "../seq/chords.h"
#include "../seq/pattern.h"
#include "synth.h"
#include "../diag.h"
#include "efx.h"
#include "bass303.h"
#include "fastmath.h"
#include "drumline.h"
#include "sample.h"
#include "wavetables.h"
#if !__has_include("names_at.h")
#include <string.h>
#endif
#if FM1B_SD
#include "cards/cstream.h"
#include "../sfz.h"                              /* (multi: its loop modes) */
#endif

#define SUB 16                                /* filter coefficient refresh, steal fade steps */
#define NCK 8                                 /* chunk slots a prepare may cover (n <= 512) */
#define STEAL_RATE (1.0f / (0.006f * SY_SR))  /* a stolen voice's fade, per sample: 6 ms from full level, less from
                                              * a quieter one (voice_subblock), at least STEAL_MIN */
#define STEAL_MIN 0.25f                        /* (1.5 ms) */
#define INV_SR (1.0f / SY_SR)
#define CHUNK_S ((float)SY_CHUNK / SY_SR)     /* a chunk in seconds */
#define BRIGHT_SLEW 0.13f                    /* a chunk's share of the way: about 10 ms to 1 / e */
#define SLEW_SNAP 0.002f                     /* nearer than this: there (the engine's prep stops being redone) */
/* the engine knobs that glide (~10 ms, BRIGHT_SLEW) rather than step a chunk at a time, bit i = TP_E1 + i: the
 * continuous ones; a choice (a model, a table, a ratio, the voices, the organ's switches, a sample) jumps */
static const uint8_t E_GLIDE[NENGINE] = {
    0xB, /* knit: wave, detune, width (not the voices) */  0xD, /* rayon: bright, edge, tine (not the ratio) */
    0xE, /* jacquard: scan, bend, ripple (not the table) */ 0x0, /* bellows: four switches */
    0xE, /* cane: timbre, color, damp */ 0xE,               /* voile: timbre, color, breath */
    0x0, 0x0, 0x0, 0x0,                                    /* sample, slice (where a note starts), the kit, midi */
    0x0,                                                   /* acid (bass303_set: its own) */
    0xE,                                                   /* tulle: position, spray, scan (not the sample) */
    0xE,                                                   /* lace: not the material */
    0x8};                                                  /* tartan: detune (the chord's steps jump) */
static inline float glide_to(float from, float to)
{
    float d = to - from;
    return d < SLEW_SNAP && d > -SLEW_SNAP ? to : from + d * BRIGHT_SLEW;
}
/* the sample loops must be inlined into their callers (the compiler folds their constant arguments
 * away); left to itself it outlines the bigger ones, at a call with thirty spills a sub-block */
#if defined(__GNUC__) || defined(__clang__)
#define SY_INLINE static inline __attribute__((always_inline))
#else
#define SY_INLINE static inline
#endif
/* a loop unrolled (clang's pragma: the device's compiler and the Mac's; gcc, a Linux host's, goes without): a jump back
 * costs what three multiplies do */
#ifdef __clang__
#define SY_UNROLL4 _Pragma("clang loop unroll_count(4)")
#else
#define SY_UNROLL4
#endif

/* ------------------------------------------------------------------ names --- */
NAMES(RL_NAME, NRL, "bass", "lead", "pad", "keys", "pluck", "bell", "stab", "strings", "brass", "voice",
                    "chord", "fx", "drum", "loop");
NAMES(EG_NAME, NENGINE, "knit", "rayon", "jacquard", "bellows", "cane", "voile", "sample", "slice",
                        "kit", "midi", "acid", "tulle", "lace", "tartan", "multi");
NAMES(EG_KNOB, NENGINE * 4,
    "wave", "detune", "voices", "width",   "bright", "ratio", "edge", "tine",     "table", "scan", "bend", "ripple",
    "stops", "pedal", "rotor", "rate",     "model", "timbre", "color", "damp",    "model", "timbre", "color", "breath",
    "sample", "start", "length", "mode",   "sample", "slices", "pitch", "length", "-", "-", "-", "-",
    "cc", "cc", "cc", "cc",                      /* (midi: each knob named by its CC, tp_info_par) */
    "wave", "accent", "slide", "tune",     "sample", "position", "spray", "scan",
    "material", "bright", "damp", "position",    "chord", "spread", "rotate", "detune",
    "instrument", "vel", "tune", "mod");
/* each engine's plain sound (INIT), 0..127; bellows' four are discrete 1..8, knit's voices 1..7, the Braids engines'
 * models a name each (synth.h NCANE ...) */
static const uint8_t EG_DEF[NENGINE][4] = {{0, 20, 1, 0},  {40, 25, 0, 0}, {0, 40, 0, 0},  {3, 4, 2, 5},
                                           {0, 64, 64, 0}, {2, 0, 64, 0},  {5, 0, 127, SM_ONESHOT}, {SMP_BREAK, 1, 64, 127},
                                           {0, 0, 0, 0}, {64, 64, 64, 64}, {0, 64, 21, 64},   /* (acid: X0X's) */
                                           {SMP_TEXTURE, 40, 30, 0},        /* (tulle: the bowl, its texture) */
                                           {0, 64, 50, 30},                 /* (lace: a bar) */
                                           {6, 64, 0, 10},    /* (tartan: Chordism's major, as it was) */
                                           {0, 0, 64, 0}};    /* (multi: no instrument, the note's velocity) */
NAMES(VMODE_N, 4, "poly", "mono", "legato", "retrig");
NAMES(FTYPE_N, NFT, "lp24", "ladder", "lp12", "hp12", "bp12", "off");   /* FT_DYNAMIC: no
                                                                          * filter on a synth track; the kit's
                                                                          * bus filter (on/off of its own) on a
                                                                          * drum track, never shown by this name */
NAMES(LTYPE_N, NLT, "off", "wave", "wobble", "drift", "pump");
NAMES(VSHAPE_N, 5, "square", "sine", "ramp", "saw", "random");   /* (random: a fresh
                                                                                       * value each cycle, held) */
NAMES(TSHAPE_N, 5, "sine", "saw", "expo", "square", "blip");
NAMES(LDEST_N, NLD, "synth", "envelope", "filter", "voice", "synth free", "env free", "filter free",
                    "voice free");
NAMES(MRUN_N, NLD, "per note", "free", "free", "free", "free", "free", "free", "free");   /* a MIDI
                                                  * track's LFO: TP_LDEST 0 restarts on its notes, any other runs free */
NAMES(DUCK_N, DUCK_KICK + 1, "track 1", "track 2", "track 3", "track 4", "track 5", "track 6", "track 7",
                             "track 8", "cond", "throws", "metro", "kicks");   /* ("cond": as ALGORITHM's COND;
                                       * "conductor" did not fit the knob) */
NAMES(PLAYER_N, NPL, "off", "arp", "strum", "hold", "random", "echo", "harmony");
NAMES(ARPSPD_N, NARPSPD, "1/4D", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32",
                         "1/32T", "1/64");
NAMES(ARPPAT_N, 8, "up", "down", "bounce", "bounce+", "played", "random", "converge", "diverge");
NAMES(ARPSTY_N, 7, "off", "pedal", "thirds", "double", "skip", "swap", "hi pedal");
NAMES(ARPGLD_N, 3, "off", "low", "high");
NAMES(ARPSTE_N, 3, "mono", "narrow", "wide");
NAMES(MPAT_N, 4, "up", "down", "updown", "random");
NAMES(BRAIN_N, NBM, "no", "diatonic", "transp", "harmony", "degree");
NAMES(BEND_N, 9, "off", "1", "2", "3", "4", "5", "6", "7", "octave");
NAMES(WTNAME_N, WT_NTABLE + SMP_NWT, "shapes", "nasal", "grit", "vocal", "spiral", "fold", "octaves",
                                     "glass", "chirp",
    "U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9", "U10", "U11", "U12", "U13", "U14", "U15", "U16");   /* (the
                                                  * user wavetables: the sample bank's, smp_wt) */
NAMES(SYNC_N, LS_SYNC_N, "2/1", "1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64");
NAMES(ENVP_N, 4, "attack", "decay", "sustain", "release");
NAMES(FLTP_N, 5, "cutoff", "reso", "env", "keytrack", "low cut");
NAMES(AMPP_N, 4, "volume", "pitch", "pan", "insert 1");
NAMES(OCT_N, 5, "-2", "-1", "0", "+1", "+2");
NAMES(SMODE_N, NSM, "one-shot", "loop", "reverse", "ping-pong");
NAMES(SLICES_N, SL_NCOUNT, "4", "8", "16", "32", "custom");
NAMES(DFTYPE_N, NDF, "off", "lp", "hp", "bp");
NAMES(CANE_N, NCANE, "pluck", "bow", "reed", "flute", "bell", "drum");   /* (dsp/braids.h) */
NAMES(VOILE_N, NVOILE, "vosim", "vowel", "choir", "whisper");
NAMES(LACE_N, NLACE, "bar", "marimba", "church", "glass", "plate", "string", "wood", "gong", "bowl");
NAMES(LACEX_N, NLX, "mallet", "noise", "bow");
NAMES(TT_CHORD_N, TT_NCHORD, "octaves", "fifth", "minor", "min7", "min9", "min11", "major", "maj7",
                             "maj9", "sus4", "6/9", "min6", "10th", "dom7", "7b9", "half-dim",
                             "in key", "cond");   /* ("cond": the conductor's chord) */
NAMES(TT_WAVES_N, TT_NWAVES, "saws", "sines", "pulses", "squares", "glass", "harmonic", "saw sine",
                             "pls sine", "sine pls", "pls saw", "saw duo", "mixed");
NAMES(ACIDW_N, 2, "saw", "square");
NAMES(ACIDD_N, 3, "off", "soft", "rat");
/* ring: the modulator's ratios to the note, tone / 8 (dsp/efx.c RING_R) */
NAMES(RING_N, 16, "0.25:1", "0.5:1", "0.75:1", "1:1", "1.25:1", "1.41:1", "1.5:1", "1.75:1", "2:1",
                  "2.5:1", "2.76:1", "3:1", "3.5:1", "4:1", "5:1", "7:1");   /* (as stack's ratio) */
/* the LFO's module / knob to a parameter index */
#define LX_EXT 8                      /* the most controls lfo_ext gives an engine (knit) */
/* a track's LFO on a control past its module's four (lfo_ext): [0] it is, [1] [2] the knob's range. Each voice's own
 * value moves, as a mod envelope's (lfo_lock). Beside the knobs' tables, not in synth_t: no room there (SYNTH_BYTES) */
#ifdef PLAT_HOST
static uint8_t lfo_x[NTRK][3];
#else
static uint8_t lfo_x[NTRK][3] __attribute__((section(".spare")));
#endif
static int lfo_ext(int engine, int mod, int n);
/* what each track's LFO was made from (lfo_make: its type, engine, target's module and control, shape and rate, the
 * tempo) and the step it takes a chunk (a pump's: its duck's), so synth_prepare makes them again only when one of those
 * moved: a rate costs an exponential, a target its knob's table */
typedef union {
    uint8_t b[8];                     /* TP_LSPEED, TP_LAMT, TP_LDEST, TP_LX, TP_LX2, the type, the engine, 1 (0: to make) */
    uint32_t w[2];
} lfo_in_t;
_Static_assert(TP_LAMT == TP_LSPEED + 1 && TP_LDEST == TP_LSPEED + 2 && TP_LX == TP_LSPEED + 3 && TP_LX2 == TP_LSPEED + 4,
               "lfo_in_t's first five");
typedef struct {
    const synth_t *of;                /* (whose: a second synth_t, a test's, makes its own) */
    float bpm;
    struct { float step; lfo_in_t in; } t[NTRK];
} lfo_was_t;
#ifdef PLAT_HOST
static lfo_was_t lfo_was;
#else
static lfo_was_t lfo_was;                  /* (in .bss: the spare room holds the crossfade caches) */
#endif
static const int16_t LD_TP[4][4] = {{TP_E1, TP_E2, TP_E3, TP_E4},
                                    {TP_A, TP_D, TP_S, TP_R},
                                    {TP_CUT, TP_RES, TP_FENV, TP_KTRK},
                                    {TP_VOLUME, LD_PITCH, TP_PAN, TP_CAMT}};

/* --------------------------------------------------------------- structs --- */
enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };
typedef struct { uint8_t stage; float level; } env_t;

/* a voice's chunk configuration: the parameters in sample-loop units */
typedef struct {
    float freq;                       /* Hz, after glide, bend, vibrato */
    float amp_ar, amp_dc, amp_sl, amp_rc, flt_ar, flt_dc, flt_sl, flt_rc;
    float cut_oct;                    /* log2(cutoff / 50 Hz) without the envelope */
    float fenv_oct;                   /* the filter envelope's reach, octaves */
    float kq;                         /* 1 / Q */
    float kres;                       /* the ladder's feedback 0..4 */
    float gl, gr;                     /* dry gains (pan, level, volume, velocity, wobble, pump) */
    float g1, g2;                     /* sends, relative to the dry level */
    float pitch_off;                  /* cents added to the note (bend, perf, vibrato, an LFO on pitch) */
    float e[4];                       /* the engine knobs 0..1 */
    float ek[4];                      /* the same, raw (the discrete knobs: 1..8, a table index) */
    float ex[23];                     /* the engine's derived values (eng_prep) */
    float cx[8];                      /* the character stage's values for the chunk (char_prep) */
    float cin[3];                     /* what cx[0..5] were made from (amount, tone, the ring's frequency) */
    uint8_t cin_type;                 /* and the type (0xFF: none yet) */
    uint8_t ftype, stereo, mute, eng;
    uint8_t ctype;                    /* the voice's stage running (efx.h EF_*: a slot's ring, or a dirt or a color off
                                       * the bus; EF_OFF: skipped, also at mix 0) */
    float hpk;                        /* the low cut's one-pole coefficient (TP_HPF; 0 off) */
} cfg_t;

typedef struct {
    /* first what every chunk reads: the words within 56 bytes and the bytes within 15 load with a short instruction */
    uint8_t trk, held, engine, steal_phase;   /* held: the key is down; steal: 1 fading out */
    uint8_t fresh;                    /* configured mid-block: refresh the coefficients before the next sample;
                                       * bit 1: started since the last render, its first configuration due there */
    uint8_t vi;                       /* the voice's index (its sample cache, smp_vc) */
    uint8_t ck;                       /* chunk slot since prepare */
    uint8_t nchunk;                   /* chunks so far (the slow refreshes count on it, not on the block size) */
    uint16_t pos;                     /* sample in the chunk */
    int16_t pend_glide;
    env_t amp, flt;                   /* stepped once a sub-block (SUB samples) */
    float vel, pitch, pitch_cur, glide_k;     /* semitones; glide_k: the chunk's approach fraction */
    float amp_cur, amp_step;          /* the amp level, ramped inside the sub-block */
    float glc, grc, gl_step, gr_step; /* the dry gains, ramped */
    float steal_gain, sg_step;
    uint8_t note, pend_note, pend_vel, pend_held;
    uint32_t tag, pend_tag, age;
    env_t me[2];                      /* the mod envelopes: stepped once a chunk (voice_chunk) */
    float cost_m;                     /* its render's measured time, clock ticks a frame (a running mean; 0 none yet) */
    uint8_t tws, tws_pend;            /* cane, tulle, lace: the slot it plays from, and its pending note's (CN_NONE) */
    uint8_t tws_eng;                  /* the engine of its pending note's slot (cane's slots or tulle's) */
    uint8_t core;                     /* the core rendering it this pass (voice_render: tulle's half of its pool) */
    uint8_t as, as_pend;              /* acid: its 303's slot (acid_mem), and its pending note's (ACID_NONE) */
    float a1, a2, a3, b1, b2, b3;     /* the filter's coefficients (TPT SVF, lp24's second stage; the ladder's g and k) */
    float fhz, fkq, fkres;            /* what they were made from (a held note's are its last sub-block's: kept; fhz 0: to
                                       * make, voice_knobs moved something of theirs) */
    float flv;                        /* and the filter envelope's level then */
    uint8_t fty;
    float f[8];                       /* filter: ic1 ic2 jc1 jc2 of L, then R (the ladder: its four poles a side) */
    float hp[4];                      /* the low cut's two lows, L then R */
    float peak;
    float tsec;                       /* seconds since the note (the LFO's fade envelope counts on it) */
    uint32_t rng;
    cfg_t c;
    float env_in[8];                  /* the envelope knobs the coefficients were made from */
    float pan_in, pan_l, pan_r;       /* the pan the gains were made from, and those gains */
    float pitch_in, e_in[4];          /* the pitch and the knobs the frequency and increments were made from */
    float kp_w;                       /* knit_prep's pitch-free parts were made from: the width and the voices */
    int8_t kp_n;                      /* (0 or -1: none yet; knit_init) */
    uint8_t o2w;                      /* knit's osc 2: 0 osc 1's wave, 1 its own shape (o[9]), 2 triangle, 3 sine */
    uint8_t kanalog;                  /* knit's analog as set (0..127) */
    float kan_p, kan_c, kan_e;        /* its spread, drawn at each note (-1..1): pitch, cutoff, envelope times */
    float kan_w[2];                   /* its drift: two slow random walks (each about -1..1) */
    float kan_lp[2];                  /* its softer edges: a one-pole low-pass's state, L and R */
    uint8_t ksync, ksub, ksweep, kcross;   /* knit's Mod page as set: osc 2 synced to osc 1, the sub's type (KS_*), the
                                       * filter envelope's reach on osc 2 (semitones), osc 2's FM on osc 1 (0..127) */
    uint8_t kswto, k1cut;             /* its extras (SEL): the sweep on osc 1's width instead of osc 2's pitch
                                       * (TP_KSWTO), osc 1 turned down (TP_K1CUT, 0 full .. 127 silent) */
    float o[16];                      /* the engine's state */
    float cz[8];                      /* the character stage's: low-pass / hold L R, DC L R, phase, -, the
                                       * sampler's output filter L R (tape: cz[4..5] its wow's phases; ring:
                                       * cz[6] 1 once its amount glides, 0 a new note) */
} voice_t;
/* the sample engine's decoded windows (dsp/sample.h), a voice each: beside the struct, in RAM (the pool is
 * the scarcer); each is touched only by its own voice's render, on whichever core renders it */
static smp_cache_t smp_vc[NVOICE];
/* the sample engine's loop crossfades: a few caches for a voice's second read position while it crosses its loop
 * point (a voice finding none free jumps, as before): the voice holding each, NVOICE free */
#define SMP_NXF 4
#ifdef PLAT_HOST
#define SY_SPARE
#else
#define SY_SPARE __attribute__((section(".spare")))   /* (NOINIT's spare room, fm1-base plat.h PLAT_SPARE: zeroed at
                                                       * start, outside the SRAM budget) */
#endif
static smp_cache_t smp_xc[SMP_NXF] SY_SPARE;
static uint8_t smp_xo[SMP_NXF] = {NVOICE, NVOICE, NVOICE, NVOICE};

#define NTP_LOCK TP_DRUM0             /* the synth's locks: the kit's own parameters never reach a voice */
#define NTP_LOCK2 (TP_DFE0 - TP_O2FINE)   /* and the ones after the kit's (knit's osc 2: fine, wave, shape), after them */
typedef struct {
    uint8_t lock[NTP_LOCK + NTP_LOCK2];
    perf_t perf;
    int16_t bend_c;
    uint8_t pb_snap;                  /* a note started: the performance pitch jumps to its value, no glide */
    float pb_last, pb_base, pb_step;  /* the performance pitch (cents), glided across a stretch's chunks from the
                                       * last stretch's value: bends and the warble smooth in long stretches */
    uint8_t mono_n, mono_note[8], mono_vel[8];
    uint32_t mono_tag[8];
    int8_t mono_voice;
    float last_pitch;                 /* the previous note: poly glide starts here */
    float cost_m;                     /* its voices' measured time (voice_t cost_m): a new note's first guess */
    float stage_m;                    /* its bus's stage's (bus_out: the slots, the gains, the sends), the same way */
    float lfo_ph, lfo_sh, lfo_sm;     /* the LFO's phase, the drift's target and its slewed value */
    float duck, duck_hold;            /* the pump's level 0..1 and the hold time left, seconds */
    float lf_in, lf_out;              /* the fade envelope: seconds to fade in (or out), 0 = none */
    float lscale;                     /* the destination's range / 127: the offset in the knob's units */
    int16_t ldest;                    /* the resolved destination: a TP_* index, LD_PITCH or LD_NONE */
    int16_t me_p[2];                  /* the mod envelopes' targets (synth_prepare): a TP_* index, LD_PITCH or LD_NONE */
    uint8_t me_loop[2], me_lo[2], me_hi[2];   /* each loops; its target's range */
    uint8_t me_in[2][8];              /* what me_prepare made them from: the engine, its seven values (0xFF: not yet) */
    float me_c[2][4];                 /* its attack's step, decay's and release's multipliers a chunk, sustain */
    float me_amt[2];                  /* its offset at level 1 (the target's units; cents for pitch) */
    uint32_t rng;
    float loff[NCK], lpitch[NCK], lgain[NCK];   /* the chunk slots: offset (param units), cents, gain */
    /* its slots on its bus (bus_prepare's for the block, bus_out's; a kit's synth_kit_slots'), and on its voices */
    efx_slot_t sl[2];
    uint8_t nbus;                     /* its slots on the bus this block (0: no bus) */
    uint8_t nins;                     /* of them, not the dirt or the color (a tail: rumble's) */
    uint8_t wowon;                    /* a tape: its voices' wow (wowc) */
    uint8_t wetq;                     /* wet only's fade: its dry's cut, 0 none .. 255 all (bus_out; perf.mute bit 1) */
    float bus_g, bus_gn;              /* the bus's gain after the slots (the fader, the volume): the last block's, this one's */
    float bus_s1, bus_s2;             /* its sends */
    float wow[2], wowc[NCK];          /* tape's wow on its voices: one for the track (its phases, each chunk's cents) */
    uint16_t ins_tail;                /* blocks its slots ring on once its voices are done (rumble's tail) */
    uint8_t live;                     /* something moves its voices from chunk to chunk this block: its LFO, the shared one,
                                       * a mod envelope, the performance pitch (synth_prepare; the wow: wowon) */
    const float *ins_in;              /* a kit's rumble: its kicks alone, what it hears (synth_kit_slots; 0 the track) */
} trk_t;

struct synth {
    uint8_t (*par)[NTP];
    float bpm;
    uint32_t counter;                 /* voice ages */
    uint16_t pos;                     /* chunk phase at the next prepare */
    uint8_t nck, max_voices;
    float load_pred;                  /* the load this block will reach, %: the last block's (synth_load_hint) and the
                                       * voices started since (find_voice); 0: not known (the host) */
    trk_t t[NTRK];
    voice_t v[NVOICE];
    float goff[NCK];                  /* the shared LFO's offset at each chunk of the block (knob units, +-127) */
    float g_ph, g_sh, g_now;          /* its phase, its random value, its value at the block's end (-1..1); a pump
                                       * (GS_PUMP) has neither: g_ph its hit's hold (s), g_sh its duck (1 at a hit) */
    uint32_t g_rng;                   /* (its random steps' generator)*/
    uint8_t grp[NVOICE];              /* this block: a voice on its track's bus, its track + 1 (bus_prepare; 0: on its own) */
    int8_t lead[NTRK];                /* each track's bus's first voice this block, which renders them all (-1 none) */
    int8_t split[NTRK];               /* a bus split across the cores this block: its pairs' slot (bus_sp), -1 none */
    float share;                      /* a core's part of a stretch's voices and kits, clock ticks a frame (synth_share) */
    uint8_t split_on;                 /* splitting allowed (synth_split: its caller joins, synth_bus_join) */
    volatile uint8_t g_reset;         /* restart at the next prepare (the transport started) */
    volatile uint8_t drum_trk;        /* the synth tracks in the drums group (bit t: a slice track's break), the engine's:
                                       * their voices render on the first core into the drums' sum, their buses whole */
};
uint32_t synth_load_steals;           /* new notes that took a sounding voice to stay inside LOAD_ADMIT (synth.h) */
#if FM1B_SD
volatile uint16_t synth_notes_cut[4]; /* notes cut for a new one: by its track's limit, by all voices busy (or the load), by
                                       * the card's budget, for want of ring room (synth.h SC_*; the Voices page) */
#define SY_CUT(k, n) (synth_notes_cut[k] += (n))
#else
#define SY_CUT(k, n) ((void)0)        /* (the standard build: no Voices page) */
#endif
#define CHOKE_CARD 0xFEu                         /* the same, choked to free its card ring (cs_ring_steal) */
#define CHOKE 0xFFu                              /* pend_note while no steal is pending: the voice choked (a cane string
                                                  * struck again at its pitch, synth_note_on): its release ~8 ms */
#if FM1B_SD
#define SY_MULTI(e) ((e) == EG_MULTI)
#else
#define SY_MULTI(e) 0                 /* (multi: the card build's) */
#endif
_Static_assert(sizeof(struct synth) <= SYNTH_BYTES, "synth_t outgrew SYNTH_BYTES");
#ifdef PLAT_HOST
uint16_t synth_host_solo = 0xFFFFu;           /* the host's stems: bits 0-7 the tracks, 8 / 9 the FX returns */
int synth_sizeof(void) { return (int)sizeof(struct synth); }
#endif

volatile uint16_t synth_peak[NTRK];
const uint8_t *synth_cuts[NTRK + 1];
volatile synth_mod_t synth_mod = {.trk = 0xFFu, .of = NTRK, .mp = {-1, -1}};
uint32_t (*synth_clock)(void);
#if LOOM_DIAG                                         /* (a release leaves the profiler out: diag.h) */
volatile uint32_t synth_prof[2][SY_NPROF];
volatile uint32_t synth_vblk[NVOICE];                 /* each voice's time this block (the profiler; engine.c clears it) */
#endif
volatile uint8_t synth_vinfo[NVOICE];                 /* and what it was: engine | 32 started this block | 64 core 1 | 128 sounded */
#if LOOM_DIAG
volatile uint32_t synth_vworst[3];                   /* the slowest voice render since the reader cleared it: its time, its
                                                      * engine, its frames */
#endif

/* ------------------------------------------------------------ small maths --- */
static inline uint32_t xs(uint32_t *r)
{
    uint32_t x = *r;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *r = x;
    return x;
}
static inline float frand(uint32_t *r) { return (float)(int32_t)xs(r) * (1.0f / 2147483648.0f); }   /* -1..1 */
static inline float blep(float t, float dt, float idt)      /* the PolyBLEP residual at phase t, step dt */
{
    if (t < dt) {
        t *= idt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) * idt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static inline float wrap1(float p) { return p - fm_floorf(p); }
static inline float step1(float p, float d)      /* a phase accumulator: p + d wrapped to [0, 1), d < 1 */
{
    p += d;
    return p >= 1.0f ? p - 1.0f : p;
}
/* step1 for the full loops: p - 1 is below 0 exactly when p is below 1 (and never -0), and its sign is a whole number's
 * compare with no constant, so the 1 of step1's compare needs no register beside the -1 */
static inline float step1s(float p, float d)
{
    fm_bits_t q;
    p += d;
    q.f = p - 1.0f;
    return q.i >= 0 ? q.f : p;
}
static inline float soft3(float x)               /* a cubic soft clip: linear near 0, flat at +-1.5 */
{
    x = fm_minf(fm_maxf(x, -1.5f), 1.5f);        /* (the FPU's max and min: two instructions; fm_clampf takes four) */
    return x - x * x * x * (4.0f / 27.0f);
}
static float env_seconds(float p) { return p < 0.001f ? 0.001f : 0.001f * fm_exp2f(p * 13.2877124f); }  /* 1 ms .. 10 s
                                                  * at 127, the same curve on to ~40 s at ENV_HI (p 146/127) */
/* the envelopes step once a sub-block of SUB samples: the attack's increment, the decay's and the
 * release's multiplier (to 0.1 % in secs) for that step */
static float env_rate(float secs) { return (float)SUB / (secs * SY_SR); }
static float env_coef(float secs) { return fm_expf(-6.9f * (float)SUB / (secs * SY_SR)); }
static float lfo_hz(int v, float bpm) { return efx_lfo_hz(v, bpm); }
static float me_coef(int v, float k)   /* a mod envelope's time v a chunk: exp(-k chunks / its seconds) */
{
    return fm_exp2f(-k * 1.44269504f * (float)SY_CHUNK / (env_seconds((float)v * (1.0f / 127.0f)) * SY_SR));
}   /* (dsp/efx.c: the slots' rates too) */
/* the LFO's fade envelope knob (synth.h): seconds to fade in, or to fade out */
static void fade_secs(int v, float *in, float *out)
{
    *in = *out = 0.0f;
    if (v < 64)
        *in = (float)(64 - v) * (3.0f / 64.0f);
    else if (v > 64)
        *out = fm_maxf((float)(127 - v) * (3.0f / 63.0f), 0.05f);
}

static inline void env_step(env_t *e, float ar, float dc, float sl, float rc)
{
    switch (e->stage) {
    case ENV_ATTACK:
        e->level += ar;
        if (e->level >= 1.0f) {
            e->level = 1.0f;
            e->stage = ENV_DECAY;
        }
        break;
    case ENV_DECAY:
        e->level = sl + (e->level - sl) * dc;
        if (e->level <= sl + 0.0001f) {
            e->level = sl;
            e->stage = ENV_SUSTAIN;
        }
        break;
    case ENV_SUSTAIN: e->level = sl; break;
    case ENV_RELEASE:
        e->level *= rc;
        if (e->level < 0.0001f) {
            e->level = 0.0f;
            e->stage = ENV_OFF;
        }
        break;
    default: e->level = 0.0f; break;
    }
}

/* ----------------------------------------------------------- parameters --- */
static inline int P(const synth_t *s, int trk, int p)      /* the knob, or its lock */
{
    uint8_t l = s->t[trk].lock[p];
    return l != LOCK_NONE ? l : s->par[trk][p];
}
static inline int lfo_value(const synth_t *s, int trk, int p, int type)
{
    const uint8_t *par = s->par[trk];
    const uint8_t lock = s->t[trk].lock[p];
    if (lock != LOCK_NONE)
        return lock;
    return type == par[TP_LTYPE] ? par[p] : tp_lfo_base(par, p, type);
}
static inline int lock_at(int p)                           /* a parameter's place in lock[], -1 none */
{
    return p >= 0 && p < NTP_LOCK ? p : p >= TP_O2FINE && p < TP_DFE0 ? NTP_LOCK + p - TP_O2FINE : -1;
}
static inline int P2(const synth_t *s, int trk, int p)     /* P for one past the kit's (TP_O2FINE on) */
{
    uint8_t l = s->t[trk].lock[NTP_LOCK + p - TP_O2FINE];
    return l != LOCK_NONE ? l : s->par[trk][p];
}
/* P and P2 with the track's locks and knobs at hand: the loops over the tracks each stretch, about 25 reads a
 * track (nl: 0xFF passes the locks by, a kit's in the engine's copy; else 0). A macro: tools/size_fns.py gives a helper
 * of its cold functions a copy of its own, called */
#define LP_AT(p) ((int)(p) < (int)NTP_LOCK ? (int)(p) : NTP_LOCK + (int)(p) - TP_O2FINE)
#define LP(lk, par, p, nl) (((lk)[LP_AT(p)] | (nl)) != LOCK_NONE ? (lk)[LP_AT(p)] : (par)[p])
/* ----------------------------------------------------------- the engines --- */
/* each: eng_prep() turns c.e[] / c.ek[] and c.freq into c.ex[] once a chunk (or after a steal);
 * eng_run() writes m <= SUB raw samples to xl (and xr when c.stereo); the amplitude of a cycle is
 * about 1; eng_chunk() moves the engine's own slow parts every chunk */
static void knit_init(voice_t *v);
static void cn_init(voice_t *v);
static void lc_init(voice_t *v);
static void vo_init(voice_t *v);
static void eng_init(voice_t *v)
{
    int i;
    for (i = 0; i < 16; i++)
        v->o[i] = 0.0f;
    smp_cache_reset(&smp_vc[v->vi % NVOICE]);
    for (i = 0; i < SMP_NXF; i++)                /* (a crossfade it held: free) */
        if (smp_xo[i] == v->vi)
            smp_xo[i] = NVOICE;
    if (v->engine == EG_BELLOWS)
        for (i = 0; i < 6; i++)
            v->o[i * 2] = 1.0f;                  /* the rotating phasors start at 1 + 0i */
    if (v->engine == EG_KNIT)
        knit_init(v);
    if (v->engine == EG_RAYON)
        v->o[5] = v->o[7] = 1.0f;                /* rayon: its fall and its tine start full */
    if (v->engine == EG_BELLOWS)
        v->o[13] = 1.0f, v->o[14] = 0.0f;        /* the rotor's gain and its ramp */
    if (v->engine == EG_CANE)
        cn_init(v);
    else if (v->engine == EG_LACE)
        lc_init(v);
    else if (v->engine == EG_TARTAN)
        for (i = 0; i < 5; i++)                  /* (tartan: its voices, its sway from points of their own) */
            v->o[i] = (float)(xs(&v->rng) >> 8) * (1.0f / 16777216.0f);
    else if (v->engine == EG_VOILE)
        vo_init(v);
    else if (v->engine == EG_ACID)
        v->o[4] = 1.0f;                          /* its 303 set up from scratch on the render's side (acid_chunk) */
}

/* a rising saw crossfading into a pulse that is low first and high after pw: the two in step, so the
 * morph keeps its level (a pulse high first would cancel the saw's fundamental halfway). The pulse's
 * second edge sits at p + 1 - pw in (0.5, 2): its wrap is a compare (the same bits as wrap1's floor) */
/* saw .. pulse by mix (0..1, > 0 here) at width pw, PolyBLEP'd: a pulse is a saw less the saw a width on (q =
 * p + 1 - pw, wrapped), plus 1 - 2 pw, so the blend is 2 p - 2 mix q + (2 mix (1 - pw) - 1), less the saw's residual
 * at p, plus mix the residual at q. k: its constants (saw_pulse_k) */
typedef struct { float a, m2, c, mix; } sawp_t;
static inline sawp_t saw_pulse_k(float pw, float mix)
{
    sawp_t k = {1.0f - pw, 2.0f * mix, 2.0f * mix * (1.0f - pw) - 1.0f, mix};
    return k;
}
SY_INLINE float saw_pulse(float p, float dt, float idt, sawp_t k)
{
    float q = p + k.a;
    q = q >= 1.0f ? q - 1.0f : q;
    return 2.0f * p - k.m2 * q + k.c - blep(p, dt, idt) + k.mix * blep(q, dt, idt);
}
/* wavetable: a frame crossfade (scan) through one of nine tables (or a user wavetable of the sample bank's, past
 * them: 2..32 frames, sample.h SMP_E_WT), bend bends the phase (symmetry), ripple phase-modulates it by a second
 * oscillator that climbs from a slow wobble to the note's own rate */
const int8_t *(*volatile smp_wt_far)(int k, int *frames, const char **name) = smp_wt;   /* (the render's code in RAM
                                                  * reaches the flash through a pointer: size_fns.py) */
/* the nine tables (WT_NTABLE x WT_NFRAME x WT_N), 0 while the FM-1 does not hold them: the app sets it (res_load, main
 * loop), from the resource region. The render reads it on either core, once a chunk (wt_tab), so a chunk reads one
 * table or the other whole */
#if defined FM1B_RES && FM1B_RES
const int8_t *volatile synth_wt;
#else
const int8_t *volatile synth_wt = &WT[0][0][0];
#endif
const uint32_t synth_wt_len = WT_NTABLE * WT_NFRAME * WT_N;
int wt_missing(int t) { return t < WT_NTABLE && !synth_wt; }
static const int8_t *wt_tab(int t, int *nf)      /* table t's frames (WT_N each), *nf how many (2 at least): past the user
                                                  * ones there (none, the bank being written): the last built-in, as any
                                                  * value past the tables was before them. Never 0: without the tables,
                                                  * WT_BASIC's two frames */
{
    const int8_t *w = synth_wt;
    if (t >= WT_NTABLE) {
        const int8_t *u = smp_wt_far(t - WT_NTABLE, nf, 0);
        if (u)
            return u;
        t = WT_NTABLE - 1;
    }
    *nf = w ? WT_NFRAME : 2;
    return w ? w + (t < 0 ? 0 : t) * (WT_NFRAME * WT_N) : WT_BASIC[0];
}
static void wt_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int nf;
    float pos, fr, dr = c->e[3];
    c->ex[1] = fm_clampf(fm_floorf(c->ek[0] + 0.5f), 0.0f, (float)(WT_NTABLE + SMP_NWT - 1));
    (void)wt_tab((int)c->ex[1], &nf);
    pos = c->e[1] * (float)(nf - 1), fr = fm_floorf(pos);
    c->ex[0] = fm_minf(c->freq * INV_SR, 0.45f);
    c->ex[2] = fm_minf(fr, (float)(nf - 2));
    c->ex[3] = pos - c->ex[2];
    c->ex[4] = 0.5f + c->e[2] * 0.45f;           /* the warp point: 0.5 = straight */
    c->ex[5] = dr > 0.001f ? c->freq * fm_exp2f(-7.0f + 8.0f * dr) * INV_SR : 0.0f;   /* 1/128 .. 2x the note */
    c->ex[6] = dr * dr * 0.6f;                   /* depth, turns */
    c->stereo = 0;
}
/* the two frames at phase q, crossfaded (the entries' differences in whole numbers: exact, as the floats' were) */
static inline float wt_at(const int8_t *ta, float q, float fb)
{
    const float s = q * (float)WT_N;
    int k = (int)s, a0, b0;
    const float fa = s - (float)k;
    float a, b;
    k &= WT_N - 1;
    a0 = ta[k];
    b0 = ta[k + WT_N];
    k = (k + 1) & (WT_N - 1);
    a = (float)a0 + (float)(ta[k] - a0) * fa;
    b = (float)b0 + (float)(ta[k + WT_N] - b0) * fa;
    return (a + (b - a) * fb) * (1.0f / 128.0f);
}
static __attribute__((noinline)) void wt_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    int nf, fr = (int)c->ex[2];
    const int8_t *base = wt_tab((int)c->ex[1], &nf);
    const int8_t *ta = base + (fr < nf - 1 ? fr : nf - 2) * WT_N;   /* (a table changed since its prep: within its
                                                  * frames; the next frame follows it) */
    const float d = c->ex[0], md = c->ex[5], fb = c->ex[3], w = c->ex[4], ka = 0.5f / w, kb = 0.5f / (1.0f - w), depth = c->ex[6];
    float p = v->o[0], mp = v->o[1];
    (void)xr;
    if (w == 0.5f && !(md > 0.0f))               /* neither warp (ka and kb 1: the phase itself, to the bit) nor ripple */
        for (; m > 0; m--) {
            p = step1s(p, d);
            *xl++ = wt_at(ta, p, fb);
        }
    for (; m > 0; m--) {
        float q;
        p = step1s(p, d);
        q = p < w ? p * ka : 0.5f + (p - w) * kb;
        if (md > 0.0f) {
            mp = step1s(mp, md);
            q = wrap1(q + depth * fm_sin_turns(mp));
        }
        *xl++ = wt_at(ta, q, fb);
    }
    v->o[0] = p;
    v->o[1] = mp;
}

_Static_assert(WT_FRAMES == WT_NFRAME, "synth.h's WT_FRAMES");
float wt_value(int t, float scan, float ph)
{
    int nf;
    const int8_t *base = wt_tab(t, &nf);
    float pos = fm_clampf(scan, 0.0f, 1.0f) * (float)(nf - 1), fr = fm_minf(fm_floorf(pos), (float)(nf - 2));
    const int8_t *ta = base + (int)fr * WT_N, *tb = ta + WT_N;
    float s = (ph - fm_floorf(ph)) * (float)WT_N, fa, a, b;
    int k = (int)s;
    fa = s - (float)k;
    k &= WT_N - 1;
    a = (float)ta[k] + ((float)ta[(k + 1) & (WT_N - 1)] - (float)ta[k]) * fa;
    b = (float)tb[k] + ((float)tb[(k + 1) & (WT_N - 1)] - (float)tb[k]) * fa;
    return (a + (b - a) * (pos - fr)) * (1.0f / 128.0f);
}

/* rayon (was orbit): two-operator FM, the DX's way, for e-pianos, bells, mallets and basses. bright = the index (velocity
 * sets how much of it a note gets: 0.4 .. 1 of it); ratio from a detuned 1:1 (0..50: slow beating) to the modulator's
 * ratios (51..100: RAYON_RATIO, the bells' inharmonic ones among them); edge = the modulator's feedback (sine toward
 * saw); tine = a 14:1 partial struck with the note and dying in ~0.25 s, by velocity (the e-piano's bark, tines'
 * bell). Its second page (TP_X1..X3, RAYON_X_P): fall, the index falling from the note's start (0 = held; else a time
 * constant 20 ms .. 4 s); floor, what of it remains (0..100 %); keyscale, the index lower for higher notes (0 .. -6 dB
 * an octave above C3). o[0..2] the carrier, the modulator, the feedback; o[5] the fall (1 at the note's start); o[6]
 * the tine's phase, o[7] its envelope. ex[0] / ex[1] the increments, ex[2] the index now (rayon_chunk: the fall),
 * ex[3] the feedback, ex[4] the tine's level at the start, ex[5] its increment, ex[8..10] the second page's
 * (voice_chunk), ex[11] the index before the fall.
 * Its Ops page (TP_ROPS .. TP_RFB; synth.h RO_*): ops 3 and 4 join the pair. Stack: op 4 (its own feedback) moves op 3,
 * op 3 moves the modulator; layer: op 4 moves op 3, a carrier added beside the pair. depth: op 3's and 4's index
 * (velocity and keyscale as the pair's, falling with its fall). o[3], o[4] ops 3 and 4's phases, o[8],
 * o[9] op 4's last two outputs. ex[6], ex[7] their increments, ex[12] the ratio's step, ex[13] depth 0..1, ex[15]
 * feedback 0..1, ex[16] the mode (voice_chunk), ex[14] the depth before the fall, ex[17] now */
const float RO_RATIO[RO_NRATIO] = {0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 3.5f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f,
                                   11.0f, 12.0f, 14.0f, 16.0f, 1.41f, 1.73f, 2.24f, 2.76f, 3.46f, 5.19f};
static const float RAYON_RATIO[16] = {0.5f, 0.6666667f, 0.75f, 1.25f, 1.3333334f, 1.4142135f, 1.5f, 1.75f, 2.0f, 2.5f,
                                      3.0f, 3.5f, 4.0f, 5.0f, 7.0f, 8.0f};
static void rayon_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    float r = c->e[1] * 100.0f, ratio, vs = 0.4f + 0.6f * v->vel;
    if (r <= 50.0f)
        ratio = fm_exp2f(r * 0.6f * (1.0f / 1200.0f));          /* 0 .. 30 cents */
    else {
        int k = (int)((r - 51.0f) * (15.99f / 49.0f));
        ratio = RAYON_RATIO[k < 0 ? 0 : k > 15 ? 15 : k];
    }
    c->ex[0] = fm_minf(c->freq * INV_SR, 0.45f);
    c->ex[1] = fm_minf(c->freq * ratio * INV_SR, 0.45f);
    c->ex[2] = c->e[0] * c->e[0] * 5.0f * vs;                   /* index, turns */
    if (c->ex[10] > 0.0f && c->freq > 130.81f)                  /* keyscale: the index an octave above C3 x 2^-k */
        c->ex[2] *= fm_exp2f(-c->ex[10] * fm_log2f(c->freq * (1.0f / 130.81f)));
    c->ex[11] = c->ex[2];                                        /* (the index before the fall: rayon_chunk) */
    c->ex[3] = c->e[2] * 1.3f;                                  /* feedback */
    c->ex[5] = c->freq * 14.0f * INV_SR;                         /* the tine: 14:1, only while under 0.45 */
    c->ex[4] = c->ex[5] < 0.45f ? c->e[3] * 0.5f * vs : 0.0f;
    if (c->ex[16] > 0.0f) {                                      /* ops 3 and 4 */
        int k = (int)c->ex[12];
        float r3 = RO_RATIO[k < 0 ? 0 : k >= RO_NRATIO ? RO_NRATIO - 1 : k];
        c->ex[6] = c->ex[7] = fm_minf(c->freq * r3 * INV_SR, 0.45f);
        c->ex[14] = c->ex[13] * c->ex[13] * 6.0f * vs;          /* (index: as ex[2]'s, turns x 4) */
        if (c->ex[10] > 0.0f && c->freq > 130.81f)
            c->ex[14] *= fm_exp2f(-c->ex[10] * fm_log2f(c->freq * (1.0f / 130.81f)));
        c->ex[17] = c->ex[14];
    }
    c->stereo = 0;
}
/* rayon's sine, sin(2 pi ph) for any phase: folded to a quarter turn, then a degree-7 polynomial in turns (max error
 * 7.4e-7, -123 dB; fitted on [-1/4, 1/4]). About half the multiplies of fastmath's fm_sin_turns (2 pi, then degree 13),
 * which rayon calls two or three times a sample */
static inline float sin_q7(float ph)
{
#if FM_CX
    return fm_sin_turns(ph);
#else
    float x = ph - fm_floorf(ph + 0.5f), x2;
    if (x > 0.25f)
        x = 0.5f - x;
    else if (x < -0.25f)
        x = -0.5f - x;
    x2 = x * x;
    return x * (((-7.099341583e+01f * x2 + 8.134076691e+01f) * x2 - 4.133714294e+01f) * x2 + 6.283164024e+00f);
#endif
}
/* rayon with its ops 3 and 4 (the Ops page; rayon_run's pair, the tine after it as there) */
static __attribute__((noinline)) void rayon_ops(voice_t *v, float *xl, int m)
{
    const cfg_t *c = &v->c;
    const int stack = (int)c->ex[16] == RO_STACK;
    float cp = v->o[0], mp = v->o[1], fbv = v->o[2], p3 = v->o[3], p4 = v->o[4], y4a = v->o[8], y4b = v->o[9];
    const float dc = c->ex[0], dm = c->ex[1], idx = c->ex[2] * 0.25f, fb = c->ex[3] * 0.25f, d3 = c->ex[6], d4 = c->ex[7];
    const float dep = c->ex[17] * 0.25f, f4 = c->ex[15] * 0.35f * 0.5f;
    for (; m > 0; m--) {
        float y4, y3, x;
        p4 = step1s(p4, d4);
        y4 = sin_q7(p4 + f4 * (y4a + y4b));      /* (op 4: its feedback the mean of its last two, the DX's) */
        y4b = y4a;
        y4a = y4;
        p3 = step1s(p3, d3);
        y3 = sin_q7(p3 + dep * y4);
        mp = step1s(mp, dm);
        cp = step1s(cp, dc);
        fbv = sin_q7(mp + fbv * fb + (stack ? dep * y3 : 0.0f));
        x = sin_q7(cp + fbv * idx);
        *xl++ = stack ? x : 0.7f * x + 0.5f * y3;
    }
    v->o[0] = cp;
    v->o[1] = mp;
    v->o[2] = fbv;
    v->o[3] = p3;
    v->o[4] = p4;
    v->o[8] = y4a;
    v->o[9] = y4b;
}
static __attribute__((noinline)) void rayon_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const float tl = c->ex[4] * v->o[7];
    int i;
    (void)xr;
    if (c->ex[16] > 0.0f)                        /* ops 3 and 4: their own loop */
        rayon_ops(v, xl, m);
    else {
        float cp = v->o[0], mp = v->o[1], fbv = v->o[2];
        const float dc = c->ex[0], dm = c->ex[1], idx = c->ex[2] * 0.25f, fb = c->ex[3] * 0.25f;
        for (i = 0; i < m; i++) {
            mp = step1s(mp, dm);
            cp = step1s(cp, dc);
            fbv = sin_q7(mp + fbv * fb);
            xl[i] = sin_q7(cp + fbv * idx);
        }
        v->o[0] = cp;
        v->o[1] = mp;
        v->o[2] = fbv;
    }
    if (tl > 1e-4f) {                            /* the tine, added */
        float tp = v->o[6];
        const float dt = c->ex[5];
        for (i = 0; i < m; i++) {
            tp = step1s(tp, dt);
            xl[i] += sin_q7(tp) * tl;
        }
        v->o[6] = tp;
    }
}
static void rayon_chunk(voice_t *v)              /* the fall, the tine's decay */
{
    cfg_t *c = &v->c;
    if (c->ex[8] > 0.0f) {                       /* the fall: o[5] 1 at the note's start, toward 0 */
        c->ex[2] = c->ex[11] * (c->ex[9] + (1.0f - c->ex[9]) * v->o[5]);
        if (c->ex[16] > 0.0f)                    /* (ops 3 and 4's index falls with it) */
            c->ex[17] = c->ex[14] * (c->ex[9] + (1.0f - c->ex[9]) * v->o[5]);
        v->o[5] *= c->ex[8];
    }
    v->o[7] *= 0.994f;                           /* the tine: ~0.25 s (tines') */
}

/* organ: six drawbars (16' 8' 4' 2 2/3' 2' 1 1/3') as rotating phasors (a complex multiply a sine:
 * no polynomial). stops picks one of eight registrations, transistor to church; pedal 1..8 is the 16'
 * bar; the rotor's amount and rate are 1..8 (1 = none / slowest) */
static const uint8_t ORGAN_SET[8][4] = {{3, 0, 12, 0},     /* 1 transistor: reedy, hollow */
                                        {12, 0, 8, 4},     /* 2 combo: bright, thin */
                                        {14, 10, 2, 0},    /* 3 jazz */
                                        {18, 14, 14, 10},  /* 4 gospel: all bars out */
                                        {16, 12, 6, 6},    /* 5 rock */
                                        {10, 7, 10, 12},   /* 6 theatre */
                                        {8, 2, 4, 1},      /* 7 pipe: flutes */
                                        {16, 18, 18, 18}}; /* 8 church: the full chorus */
static const float ORGAN_RATIO[6] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f};
static inline int knob8(float raw) { int k = (int)(raw + 0.5f); return k < 1 ? 1 : k > 8 ? 8 : k; }
/* the drawbars the stops and the pedal ask for (bars[0..5]) and the rotor's depth (*amt): organ_chunk glides the
 * voice's toward them (a stop changed while a note sounds: no click); a new note starts at them (organ_prep) */
static void organ_want(const cfg_t *c, float *bars, float *amt)
{
    int k = knob8(c->ek[0]) - 1, j;
    float bass = (float)(knob8(c->ek[1]) - 1) * (1.0f / 7.0f), sum = bass;
    *amt = (float)(knob8(c->ek[2]) - 1) * (1.0f / 7.0f);
    bars[0] = bass * 0.8f;
    bars[1] = 1.0f;
    sum += 1.0f;
    for (j = 2; j < 6; j++) {
        bars[j] = (float)ORGAN_SET[k][j - 2] / 20.0f;
        sum += bars[j];
    }
    sum = 1.4f / (sum + 0.5f);                  /* the bars share a level near the other engines' */
    for (j = 0; j < 6; j++)
        bars[j] *= sum;
}
static void organ_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int j;
    float tr = 0.5f * fm_exp2f((float)(knob8(c->ek[3]) - 1) * (4.0f / 7.0f)) * INV_SR, base, amt;   /* 0.5 .. 8 Hz */
    if (v->fresh) {                             /* (sounding: organ_chunk glides them) */
        float bars[6];
        organ_want(c, bars, &amt);
        for (j = 0; j < 6; j++)
            c->ex[j] = bars[j];
        c->ex[19] = amt;
    }
    amt = c->ex[19];
    c->ex[18] = tr;
    base = c->freq * INV_SR * (1.0f + amt * 0.004f * fm_sin_turns(v->o[12]));   /* the tremolo's pitch wobble */
    for (j = 0; j < 6; j++) {
        float a = fm_minf(base * ORGAN_RATIO[j], 0.45f) * FM_TWO_PI, re = v->o[j * 2], im = v->o[j * 2 + 1], r2;
#if FM_CX
        const fm1_cx_t cs = fm1_cx_sincos(a * (1.0f / FM_PI));   /* both of one instruction (as fm_cosf and fm_sinf each
                                                  * ask it: a is above 0 and below pi, so fm_wrap_pi leaves it) */
        c->ex[6 + j] = cs.f.lo;
        c->ex[12 + j] = cs.f.hi;
#else
        c->ex[6 + j] = fm_cosf(a);
        c->ex[12 + j] = fm_sin_pi(a);            /* (fm_sinf's: the same) */
#endif
        r2 = re * re + im * im;                  /* renormalise the phasor once a chunk */
        if (r2 > 0.5f) {
            float g = fm_rsqrtf(r2);
            v->o[j * 2] = re * g;
            v->o[j * 2 + 1] = im * g;
        } else {
            v->o[j * 2] = 1.0f;
            v->o[j * 2 + 1] = 0.0f;
        }
    }
    c->stereo = 0;
}
void organ_bars(const uint8_t *par, float bars[6])
{
    int k = knob8((float)par[TP_E1]) - 1, j;
    float mx = 0.0f;
    bars[0] = (float)(knob8((float)par[TP_E2]) - 1) * (1.0f / 7.0f) * 0.8f;
    bars[1] = 1.0f;
    for (j = 2; j < 6; j++)
        bars[j] = (float)ORGAN_SET[k][j - 2] / 20.0f;
    for (j = 0; j < 6; j++)
        mx = fm_maxf(mx, bars[j]);
    for (j = 0; j < 6; j++)
        bars[j] /= mx;
}
/* two partials at a time over the call, added in their order (all six in one loop kept their turns, steps and levels
 * on the stack: 34 loads and stores a sample; 2026-12-24). The first pair starts the sum; the last takes the tremolo's gain,
 * which ramps across the chunk (organ_chunk aims it). Two samples to a turn of the loop: the phasors from (re, im) to
 * (rf, im) and back. The first pair's sum starts at its first product, not at 0 + that: it differs only where every product
 * is -0 (then -0, not +0), which a phasor of length 1 at a level above 0 (the 8' bar's) does not give, and which the
 * buses would not show (v_quiet: x + -0 = x) */
#define ORGAN_1(r0, r1, f0, f1)                                                                                        \
    f0 = r0 * cr0 - im0 * ci0;                                                                                         \
    f1 = r1 * cr1 - im1 * ci1;                                                                                         \
    im0 = r0 * ci0 + im0 * cr0;                                                                                        \
    im1 = r1 * ci1 + im1 * cr1;                                                                                        \
    y = (j ? *x + im0 * g0 : im0 * g0) + im1 * g1;                                                                     \
    if (j == 4) {                                                                                                      \
        g += dg;                                                                                                       \
        y *= g;                                                                                                        \
    }                                                                                                                  \
    *x = y;
SY_INLINE void organ_pair(voice_t *v, float *x, int m, const int j)
{
    const cfg_t *c = &v->c;
    const float cr0 = c->ex[6 + j], ci0 = c->ex[12 + j], g0 = c->ex[j], dg = v->o[14];
    const float cr1 = c->ex[7 + j], ci1 = c->ex[13 + j], g1 = c->ex[j + 1];
    float *o = v->o + 2 * j;
    float re0 = o[0], im0 = o[1], re1 = o[2], im1 = o[3], g = v->o[13], rf0, rf1, y;
    for (float *const e = x + m; x != e; x++) {
        ORGAN_1(re0, re1, rf0, rf1)
        if (++x == e) {                          /* (an odd call ends in the middle) */
            re0 = rf0;
            re1 = rf1;
            break;
        }
        ORGAN_1(rf0, rf1, re0, re1)
    }
    o[0] = re0, o[1] = im0, o[2] = re1, o[3] = im1;
    if (j == 4)
        v->o[13] = g;
}
static __attribute__((noinline)) void organ_run(voice_t *v, float *xl, float *xr, int m)
{
    (void)xr;
    organ_pair(v, xl, m, 0);
    organ_pair(v, xl, m, 2);
    organ_pair(v, xl, m, 4);
}
/* the drawbars and the rotor's depth a chunk nearer to what the knobs ask. Once there (glide_to ends on it), ex[20..22]
 * keep the knobs they were reached with (else a value no knob has), and organ_chunk leaves them alone until one moves. A
 * new note starts there (organ_prep), so what an earlier note left in ex[20..22] can only be right */
static __attribute__((noinline)) void organ_glide(cfg_t *c)
{
    float bars[6], amt;
    int j, there = 1;
    organ_want(c, bars, &amt);
    for (j = 0; j < 6; j++) {
        c->ex[j] = glide_to(c->ex[j], bars[j]);
        there &= c->ex[j] == bars[j];
    }
    c->ex[19] = glide_to(c->ex[19], amt);
    there &= c->ex[19] == amt;
    for (j = 0; j < 3; j++)
        c->ex[20 + j] = there ? c->ek[j] : -1e9f;
}
static void organ_chunk(voice_t *v)              /* the drawbars' glide, the tremolo's phase and the chunk's gain ramp */
{
    cfg_t *c = &v->c;
    float g1;
    if (c->ek[0] != c->ex[20] || c->ek[1] != c->ex[21] || c->ek[2] != c->ex[22])
        organ_glide(c);
    v->o[12] = wrap1(v->o[12] + c->ex[18] * (float)SY_CHUNK);
    g1 = 1.0f - c->ex[19] * 0.5f * (0.5f - 0.5f * fm_sin_turns(v->o[12]));
    v->o[14] = (g1 - v->o[13]) * (1.0f / (float)SY_CHUNK);
}

/* knit's unison: the voices' detune offsets by pairs (n / 2), the JP-8000's table at six or seven (after NuSaw,
 * the NuSaw plugin, MIT, and its FM-1 port fm1-nusaw: brocade's, the supersaw this replaces); NuSaw's detune curve
 * (fine at first, wide at the end); and its keytracked high-pass (12 dB at a third of the note, the JP-8000's), which
 * keeps a unison's beating out of the bass */
static const float KNIT_COEF[4][7] = {
    {0.0f},
    {0.0f, 1.0f, -1.0f},
    {0.0f, 1.0f / 3.0f, -1.0f / 3.0f, 1.0f, -1.0f},
    {0.0f, 128.0f / 720.0f, -128.0f / 720.0f, 408.0f / 720.0f, -412.0f / 720.0f, 704.0f / 720.0f, -1.0f}};
static inline float knit_detune(float x)
{
    if (x < 0.1f)
        return x * 0.2f;
    if (x < 0.5f)
        return 0.02f + (x - 0.1f) * 0.575f;
    return 0.25f + (x - 0.5f) * 1.5f;
}
static __attribute__((noinline)) void knit_hp(float *x, float *lo, float *bp, float f, int m)
{
    float l = *lo, b = *bp;
    for (; m; m--) {
        const float h = *x - l - 1.4f * b;
        b += f * h;
        l += f * b;
        *x++ = h;
    }
    *lo = fm_flush(l);
    *bp = fm_flush(b);
}
/* knit: the everyday subtractive voice. wave: saw (0) .. square (the middle) .. a 10 % pulse (saw_pulse:
 * the LFO on it is PWM); voices 1..7: a unison of that wave, detuned by the JP-8000's offsets (KNIT_COEF) as detune opens, each pair across the field as width opens, all at one power (1 / sqrt n); at one voice
 * detune is a drift instead, the pitch wandering slowly (up to +-12 cents, a fresh target every ~0.4 s). Its Osc 2
 * page (TP_X1, TP_O2FINE, TP_O2WAVE, TP_O2SHAPE): osc 2, one more of the wave at an interval (+-24 semitones about
 * 64), its fine tune, its own wave and shape, detune also tuning it up to 20 cents above the interval (two oscillators
 * beating, at any number of voices); its Levels page (TP_X2..X4, KNIT_X_P): osc 2's level (0 off),
 * sub, a sine an octave down; noise. A unison's beating is kept out of the bass by brocade's keytracked high-pass.
 * o[0..6] the voices' phases (random at the start), o[7] osc 2's, o[8] the sub's, o[9] osc 2's own shape (0..1, as
 * voice_chunk read it: voice_t o2w says whether it counts), o[10] the drift (cents) and o[11]
 * its target, o[12..15] the high-pass (low and band, L then R). ex[0] the increment, ex[1] the detune's, ex[2] the
 * voices, ex[3] the pulse's mix, ex[4] its width, ex[5..10] the pairs' L and R gains, ex[11] the high-pass's, ex[12]
 * a voice's gain, ex[13] osc 2's increment, ex[14] its gain, ex[15] the sub's increment, ex[16] its gain, ex[17]
 * the noise's, ex[18..21] the second page's knobs (voice_chunk), ex[22] the drift's factor (knit_chunk). */
#define KNIT_MAX 7
#define KNIT_OSC2_DETUNE (20.0f / 1200.0f)      /* detune at full: osc 2 that many octaves (20 cents) above its interval */
static void knit_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int n = (int)fm_clampf(fm_floorf(c->ek[2] + 0.5f), 1.0f, (float)KNIT_MAX), M = n / 2, k;
    float f = c->freq * INV_SR, w = c->e[3];
    c->ex[0] = fm_minf(f, 0.45f);
    c->ex[1] = n > 1 ? f * 0.1102f * knit_detune(c->e[1]) : 0.0f;
    c->ex[2] = (float)n;
    if (c->e[0] < 0.5f) {                        /* saw .. square */
        c->ex[3] = c->e[0] * 2.0f;
        c->ex[4] = 0.5f;
    } else {                                     /* square .. a 10 % pulse */
        c->ex[3] = 1.0f;
        c->ex[4] = 0.5f - (c->e[0] - 0.5f) * 0.8f;
    }
    const int kp_fresh = v->kp_n <= 0;           /* (no cache yet: knit_init, or a voice never prepared) */
    if (kp_fresh || v->kp_n != n || v->kp_w != w) {   /* (the pairs' gains and a voice's: only when width or voices moved;
                                                  * the tape's wow moves the pitch every chunk) */
        for (k = 1; k <= 3; k++) {               /* pair k: its upper voice towards the right, its lower the left */
            float a = (1.0f + (M ? (float)(k < M ? k : M) / (float)M * w : 0.0f)) * 0.78539816f;
            c->ex[3 + 2 * k] = fm_cosf(a) * 1.41421356f;
            c->ex[4 + 2 * k] = fm_sinf(a) * 1.41421356f;
        }
        c->ex[12] = fm_rsqrtf((float)n);
        v->kp_n = (int8_t)n;
        v->kp_w = w;
    }
    c->ex[11] = fm_minf(2.07345f * f, 0.9f);    /* the high-pass at a third of the note (brocade's) */
    if (c->ex[19] > 0.0f || v->kcross)           /* osc 2's increment: only when it sounds (its level: ex[14]; a
                                                  * level turned up moves a knob, so this runs again) or moves osc 1 */
        c->ex[13] = fm_minf(f * fm_exp2f((c->ex[18] - 64.0f) * (1.0f / 12.0f) + c->e[1] * KNIT_OSC2_DETUNE), 0.45f);
    c->ex[14] = c->ex[19] * (1.0f / 127.0f);
    c->ex[15] = f * 0.5f;
    c->ex[16] = c->ex[20] * (1.0f / 127.0f);
    c->ex[17] = c->ex[21] * (0.5f / 127.0f);
    if (c->ex[22] <= 0.0f)
        c->ex[22] = 1.0f;
    c->stereo = w > 0.001f && n > 1;
}
static void knit_chunk(voice_t *v)                 /* the drift at one voice: toward a fresh target, slowly */
{
    cfg_t *c = &v->c;
    if (v->kanalog)                              /* analog's drift: two random walks pulled back to 0 (~0.5 s, ~0.3 s) */
        for (int j = 0; j < 2; j++)
            v->kan_w[j] += -v->kan_w[j] * (j ? 0.005f : 0.003f) + frand(&v->rng) * (j ? 0.17f : 0.134f);
    float depth = c->ex[2] < 1.5f ? c->e[1] * 12.0f : 0.0f;
    if (depth <= 0.0f) {
        c->ex[22] = 1.0f;
        return;
    }
    if ((v->nchunk & 255) == 0)                  /* (~0.4 s) */
        v->o[11] = (float)(int32_t)xs(&v->rng) * (1.0f / 2147483648.0f) * depth;
    v->o[10] += (v->o[11] - v->o[10]) * 0.01f;
    c->ex[22] = fm_exp2f(v->o[10] * (1.0f / 1200.0f));
}
/* one oscillator's m samples into x, a run at a time: between its edges (the saw's wrap at 1, the pulse's where q =
 * p + 1 - pw wraps) the wave is a plain ramp, and the PolyBLEP's residuals are 0 but on the samples beside an edge (blep:
 * t < dt after it, t > 1 - dt before it). So a run whose samples are all clear of the edges goes without the edge tests and
 * residuals (a pad's note at 110 Hz: 2 such samples in 400), and the samples near an edge take the full path. The same
 * samples: a residual of 0 changes nothing, and a run is found one sample short, so rounding never puts an edge's sample in
 * it. A saw is a pulse at a mix of 0 (every term that adds is 0), so the full path is both's. The levels, the sides and the
 * sum come after (knit_mix), as here they would be more values than there are registers. The loops are short enough for the
 * CPU's own (tools/loops.py: 32 bytes) */
static inline float twice(float x)               /* x + x for x a normal number: an integer addition, half the time */
{
    fm_bits_t b;
    b.f = x;
    b.u += 1u << 23;
    return b.f;
}
static __attribute__((noinline)) void knit_osc(float *ph, float d, float pw, float mix, float *x, int m)
{
    const sawp_t k = saw_pulse_k(pw, fm_maxf(mix, 0.0f));
    const float id = 1.0f / d, top = 1.0f - d;
    /* clear of the edges: d .. lo with q not wrapped, hi .. top with q wrapped (a saw: d .. top) */
    const float lo = k.m2 > 0.0f ? pw - d : top, hi = pw + d;
    float p = *ph, *const e = x + m;
    while (x < e) {
        const float pn = p + d;
        const int wrapped = pn > lo;             /* (q) */
        const float lim = wrapped ? top : lo;
        if (pn >= d && pn <= lim && (!wrapped || pn >= hi)) {
            const int left = (int)(e - x) + 1;
            const float fr = (lim - p) * id;
            int run = (fr > (float)left ? left : (int)fr) - 1;
            if (run > 0) {
                if (k.m2 == 0.0f)
                    for (; run; run--)
                        p += d, *x++ = twice(p) - 1.0f;
                else if (wrapped)
                    for (; run; run--)
                        p += d, *x++ = twice(p) - k.m2 * (p + k.a - 1.0f) + k.c;
                else
                    for (; run; run--)
                        p += d, *x++ = twice(p) - k.m2 * (p + k.a) + k.c;
                if (x == e)
                    break;                       /* (else one more sample before the edge's two: no run in it) */
            }
        }
        p = step1(p, d);                         /* beside an edge: the full path */
        *x++ = saw_pulse(p, d, id, k);
    }
    *ph = p;
}
/* one side of the sum: in[0] at g[0], in[1] at g[2] and, if three, in[2] at g[4], added in that order into o (which may be
 * one of them) */
static __attribute__((noinline)) void knit_mix(float *o, float *const *in, const float *g, int three, int m)
{
    const float *a = in[0], *b = in[1], *c = in[2];
    const float ga = g[0], gb = g[2], gc = g[4];
    if (three)
        for (; m; m--)
            *o++ = *a++ * ga + *b++ * gb + *c++ * gc;
    else
        for (; m; m--)
            *o++ = *a++ * ga + *b++ * gb;
}
/* osc 2's triangle (its corners rounded by the PolyBLAMP: the saw's PolyBLEP integrated; the scale found by measuring the
 * aliasing) or sine (sin_q7), into x */
static inline float blamp(float t, float dt, float idt)
{
    if (t < dt) {
        t = t * idt - 1.0f;
        return -t * t * t * (1.0f / 3.0f);
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) * idt + 1.0f;
        return t * t * t * (1.0f / 3.0f);
    }
    return 0.0f;
}
static __attribute__((noinline)) void knit_osc2_smooth(float *ph, float d, float *x, int m, int sine)
{
    float p = *ph, id = 1.0f / d;
    for (int i = 0; i < m; i++) {
        p = step1(p, d);
        if (sine)
            x[i] = sin_q7(p);
        else {
            float q = p < 0.5f ? p + 0.5f : p - 0.5f;
            x[i] = (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p) + 5.0f * d * (blamp(p, d, id) - blamp(q, d, id));
        }
    }
    *ph = p;
}
/* osc 2 alone into x[] (gain 1): the Mod page's path, synced to osc 1 (sync: its phase reset where osc 1's centre
 * voice wraps, pm its phase and dm its step this call) or not. Its own edges and the sync's jumps are PolyBLEP'd from
 * the wave's plain values (a jump h at t of a sample before sample i: h/2 * (2t - t^2 - 1) on i, h/2 * (t - 1)^2 on
 * i - 1, inside this call); the triangle's corners left as they are */
static float o2_plain(float p, int w, float m2, float a, float c)   /* osc 2's wave at phase p, no BLEP (m2, a, c:
                                                                     * saw_pulse_k's) */
{
    if (w == 3)
        return sin_q7(p);
    if (w == 2)
        return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    {
        float q = p + a;                         /* (the pulse: q = p + 1 - pw, wrapped) */
        if (q >= 1.0f)
            q -= 1.0f;
        return 2.0f * p - m2 * q + c;
    }
}
static inline void blep_at(float *x, int i, float h, float t)   /* a jump h, t of a sample before sample i */
{
    x[i] += h * 0.5f * (2.0f * t - t * t - 1.0f);
    if (i)
        x[i - 1] += h * 0.5f * (t - 1.0f) * (t - 1.0f);
}
static __attribute__((noinline)) void knit_osc2_mod(voice_t *v, float d, float pm, float dm, int sync, float m2,
                                                    float w2, float *x, int m)
{
    const int w = v->o2w > 1 ? v->o2w : 0, edges = w == 0, pulse = edges && m2 > 0.0f;
    const float a = 1.0f - w2, mm = 2.0f * m2, c = mm * (1.0f - w2) - 1.0f, id = 1.0f / d;   /* (saw_pulse_k's) */
    float p = v->o[7];
    for (int i = 0; i < m; i++) {
        float pu = p + d, ts = -1.0f, pe = pu;   /* (unwrapped; ts: since osc 1's wrap, -1 none) */
        if (sync) {
            pm += dm;
            if (pm >= 1.0f) {
                pm -= 1.0f;
                ts = pm / dm;
                pe = pu - ts * d;                /* osc 2's phase (unwrapped) when osc 1 wrapped */
            }
        }
        x[i] = 0.0f;
        if (edges && pe >= 1.0f)                 /* its own wrap (before the sync's, if any) */
            blep_at(x, i, -2.0f, (pu - 1.0f) * id);
        if (pulse) {                             /* its pulse's edge: q = p + 1 - w2 wrapping */
            if (p < w2 && pe >= w2)
                blep_at(x, i, mm, (pu - w2) * id);
            else if (pe >= 1.0f + w2)
                blep_at(x, i, mm, (pu - 1.0f - w2) * id);
        }
        if (ts >= 0.0f) {                        /* the sync: from where it was to the wave's start */
            float pw_ = pe >= 1.0f ? pe - 1.0f : pe;
            blep_at(x, i, o2_plain(0.0f, w, mm, a, c) - o2_plain(pw_, w, mm, a, c), ts);
            p = ts * d;
        } else
            p = pu >= 1.0f ? pu - 1.0f : pu;
        x[i] += o2_plain(p, w, mm, a, c);
    }
    v->o[7] = p;
}
/* one of osc 1's voices with its frequency moved by osc 2 each sample (cross: x2 the FM's source, ix its depth): the
 * full path every sample (the step moves, so no runs) */
static __attribute__((noinline)) void knit_osc_fm(float *ph, float d, float pw, float mix, float *x, int m, const float *x2,
                                                  float ix)
{
    float p = *ph;
    const sawp_t k = saw_pulse_k(pw, fm_maxf(mix, 0.0f));
    for (int i = 0; i < m; i++) {
        float dd = fm_clampf(d * (1.0f + ix * x2[i]), 1e-6f, 0.45f);
        p = step1(p, dd);
        x[i] = saw_pulse(p, dd, 1.0f / dd, k);
    }
    *ph = p;
}
static void knit_shape2(const voice_t *v, float *m2, float *w2)   /* osc 2's own shape, if it has one (as knit_prep
                                                                   * makes osc 1's) */
{
    const float s2 = v->o[9];
    if (v->o2w == 1) {
        *m2 = s2 < 0.5f ? s2 * 2.0f : 1.0f;
        *w2 = s2 < 0.5f ? 0.5f : 0.5f - (s2 - 0.5f) * 0.8f;
    }
}
/* knit's Mod page, out of line: osc 2 alone into x2 (swept, synced to osc 1's centre: p0 its phase at the start); the sub a
 * square an octave or two down or a narrow pulse two down (the SH-101's), with the noise */
static float kan_f(const voice_t *v, int k);
static __attribute__((noinline)) void knit_mod_osc2(voice_t *v, float p0, float mix, float pw, float dr, float *x2, int m)
{
    const cfg_t *c = &v->c;
    float m2 = mix, w2 = pw;
    float d2 = fm_clampf(c->ex[13] * dr * (v->ksweep && !v->kswto ? fm_exp2f((float)v->ksweep * (1.0f / 12.0f) *
                                                                             v->flt.level) : 1.0f), 1e-6f, 0.45f);
    knit_shape2(v, &m2, &w2);
    /* (the centre's step as knit_run has it: its offset in KNIT_COEF is 0) */
    const float d0 = fm_clampf(c->ex[0] * c->ex[22] * (v->kanalog ? kan_f(v, 0) : 1.0f), 1e-6f, 0.45f);
    knit_osc2_mod(v, d2, p0, d0, v->ksync, m2, w2, x2, m);
}
static __attribute__((noinline)) void knit_sub_sq(voice_t *v, float *xl, float *xr, int m, int stereo, float dr)
{
    const cfg_t *c = &v->c;
    const int lo = v->ksub >= KS_LOW_SQUARE;
    float p = v->o[8], d = fm_minf(c->ex[15] * dr * (lo ? 0.5f : 1.0f), 0.45f), id = 1.0f / d;
    float gs = c->ex[16] * 0.7f, gn = c->ex[17];
    sawp_t ks = saw_pulse_k(v->ksub == KS_LOW_PULSE ? 0.25f : 0.5f, 1.0f);
    for (int i = 0; i < m; i++) {
        float x;
        p = step1(p, d);
        x = saw_pulse(p, d, id, ks) * gs + frand(&v->rng) * gn;
        xl[i] += x;
        if (stereo)
            xr[i] += x;
    }
    v->o[8] = p;
}
/* knit's analog (TP_KANALOG), out of line: its drift as each oscillator's factor (the two walks in a mix of its own,
 * up to 6 cents: k 0..6 the unison's voices, 7 osc 2, 8 the sub); its softer edges (a one-pole low-pass, open at 0,
 * about 11 kHz at the top) and its saturation (soft3 at unity gain, its ceiling down to 2.2: knit_analog; mixed in
 * by the knob, so 0 to 1 is no step) */
static const float KAN_W[9][2] = {{0.4f, 0.3f}, {-0.9f, 0.2f}, {0.7f, -0.6f}, {-0.3f, -0.9f}, {1.0f, 0.4f},
                                  {-0.6f, 0.8f}, {0.2f, -1.0f}, {0.8f, 0.6f}, {-0.5f, 0.5f}};
static __attribute__((noinline)) float kan_f(const voice_t *v, int k)   /* (out of line: only with analog up) */
{
    return 1.0f + (float)v->kanalog * (0.003466f / 127.0f) * (KAN_W[k][0] * v->kan_w[0] + KAN_W[k][1] * v->kan_w[1]);
}
static __attribute__((noinline)) void knit_analog(voice_t *v, float *xl, float *xr, int m, int stereo)
{
    /* the saturation: soft3 at unity gain for small signals (the level and the fundamental stay), its ceiling 1 / dv
     * above knit's mix (a voice's saw, osc 2 and sub together peak about 1.65: the ceiling 4 at the knob's bottom, 2.2
     * at its top, where such a peak rounds off by under 1 dB) */
    const float a = (float)v->kanalog * (1.0f / 127.0f), g = 1.0f - 0.2f * a, dv = 0.25f + 0.2f * a;
    const float og = 1.0f / dv;
    for (int ch = 0; ch < (stereo ? 2 : 1); ch++) {
        float *x = ch ? xr : xl, y = v->kan_lp[ch];
        for (int i = 0; i < m; i++) {
            y += (x[i] - y) * g;                 /* (the softer edges: g 0.8 at the top, about 11 kHz) */
            x[i] = y + (soft3(y * dv) * og - y) * a;   /* (the saturation faded in with the knob: no step at 1) */
        }
        v->kan_lp[ch] = fm_flush(y);
    }
}
static __attribute__((noinline)) void knit_sub_sine(voice_t *v, float *xl, float *xr, int m, int stereo, float drs)
{
    const cfg_t *c = &v->c;
    float p = v->o[8], d = c->ex[15] * drs, gs = c->ex[16], gn = c->ex[17];
    for (int i = 0; i < m; i++) {
        float x;
        p = step1(p, d);
        x = fm_sin_pi((p < 0.5f ? p : p - 1.0f) * FM_TWO_PI) * gs + frand(&v->rng) * gn;
        xl[i] += x;
        if (stereo)
            xr[i] += x;
    }
    v->o[8] = p;
}
static __attribute__((noinline)) void knit_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const int stereo = c->stereo, n = (int)c->ex[2];
    const float *co = KNIT_COEF[n / 2], mix = c->ex[3], dr = c->ex[22];
    const float g = c->ex[12] * (1.0f - (float)v->k1cut * (1.0f / 127.0f));   /* (osc 1's level: its extra) */
    const float pw = v->kswto && v->ksweep ? fm_maxf(0.05f, c->ex[4] - (float)v->ksweep * (0.45f / KSWEEP_MAX) *
                                                                      v->flt.level)
                                           : c->ex[4];   /* (the sweep on its width: the Prophet's Poly-Mod on PW) */
    const int mod = v->ksync || v->kcross || v->ksweep;   /* the Mod page: osc 2 by itself */
    const float dr2 = v->kanalog ? dr * kan_f(v, 7) : dr, drs = v->kanalog ? dr * kan_f(v, 8) : dr;   /* (analog) */
    const float p0 = v->o[0], g2 = c->ex[14];
    float x[SY_CHUNK], x2[SY_CHUNK];
    float *in[3] = {x, xl, x2}, gg[6];           /* what knit_mix adds next, and at which levels: up to three voices (one is
                                                  * made in xl itself), then the sum so far and up to two more */
    int at = 0;                                  /* how many of them are there */
    if (v->kcross)                               /* (cross: osc 2 moves osc 1, so it is first, and has x2 from here on) */
        knit_mod_osc2(v, p0, mix, pw, dr2, x2, m);
    for (int k = 0; k < n; k++) {                /* the voices: the centre, then the pairs (upper right, lower left); an
                                                  * even count's last voice has no lower one: the centre is its partner,
                                                  * on the left (fm1-loom#15: it leaned right) */
        const float d = fm_clampf((c->ex[0] + co[k] * c->ex[1]) * dr * (v->kanalog ? kan_f(v, k) : 1.0f), 1e-6f, 0.45f);
        float *const y = n > 1 ? in[at] : xl, *const yg = gg + 2 * at;
        yg[0] = yg[1] = g;
        if ((k || !(n & 1)) && stereo) {
            const float *pn = &c->ex[3 + 2 * (k ? (k + 1) >> 1 : n >> 1)];
            yg[0] = g * pn[~k & 1];
            yg[1] = g * pn[k & 1];
        }
        if (v->kcross)
            knit_osc_fm(&v->o[k], d, pw, mix, y, m, x2,
                        (float)(v->kcross * v->kcross) * (6.0f / (127.0f * 127.0f)));
        else
            knit_osc(&v->o[k], d, pw, mix, y, m);
        if (++at < (v->kcross ? 2 : 3) && k < n - 1)   /* (cross: osc 2 has x2) */
            continue;
        if (n == 1)                              /* (a lone voice is its own sum: below) */
            break;
        for (int s = stereo; s >= 0; s--) {      /* the right side first: xl holds a voice */
            float *const o = s ? xr : xl;
            if (in[1] == x)
                in[0] = o;
            knit_mix(o, in, gg + s, at == 3, m);
        }
        in[1] = x;
        gg[0] = gg[1] = 1.0f;
        at = 1;
    }
    if (n > 1) {
        knit_hp(xl, &v->o[12], &v->o[13], c->ex[11], m);
        if (stereo)
            knit_hp(xr, &v->o[14], &v->o[15], c->ex[11], m);
    }
    if (mod) {                                   /* osc 2, in the middle: made already (cross), or one more now */
        if (!v->kcross)
            knit_mod_osc2(v, p0, mix, pw, dr2, x2, m);
    } else if (g2 > 0.0f) {
        float d = fm_clampf(c->ex[13] * dr2, 1e-6f, 0.45f), m2 = mix, w2 = pw;
        if (v->o2w > 1)
            knit_osc2_smooth(&v->o[7], d, x2, m, v->o2w == 3);
        else {                                   /* osc 1's wave, or its own shape */
            knit_shape2(v, &m2, &w2);
            knit_osc(&v->o[7], d, w2, m2, x2, m);
        }
    }
    if (g2 > 0.0f) {
        gg[0] = n > 1 ? 1.0f : g;
        gg[2] = g2;
        in[1] = x2;
        for (int s = stereo; s >= 0; s--) {
            in[0] = s ? xr : xl;
            knit_mix(in[0], in, gg, 0, m);
        }
    } else if (n == 1)
        for (int i = 0; i < m; i++)
            xl[i] *= g;
    if (v->ksub && c->ex[16] > 0.0f)             /* the sub a square or a narrow pulse (the 101's), and the noise */
        knit_sub_sq(v, xl, xr, m, stereo, drs);
    else if (c->ex[16] > 0.0f || c->ex[17] > 0.0f)   /* the sub (a sine an octave down) and the noise */
        knit_sub_sine(v, xl, xr, m, stereo, drs);
    if (v->kanalog)                              /* analog's softer edges and saturation, last */
        knit_analog(v, xl, xr, m, stereo);
}
static void knit_init(voice_t *v)                  /* the voices from random phases */
{
    int j;
    for (j = 0; j < KNIT_MAX; j++)
        v->o[j] = (float)(xs(&v->rng) >> 8) * (1.0f / 16777216.0f);
    v->c.ex[22] = 1.0f;                          /* (no drift yet: another engine's ex[22] is not a factor) */
    v->kp_n = -1;                                /* (knit_prep's cache: another engine wrote over ex[]) */
}

/* cane, voile and gingham: Braids' models (dsp/braids.h, MIT) */
#define CN_NONE 0xFFu
#include "braids.h"

/* tulle: grains of a sample (synth.h EG_TULLE). At most CN_SLOTS of its voices (cane's slot logic: cn_find, cn_reserve:
 * a cap only); their grains come from one pool of TL_POOL (tl_mem), a slot's range each note's. A grain
 * reads the sample from its start position at the note's pitch (the sample engine's rate, detuned at random by pitch),
 * a block at a time (smp_play, its own decode window: dsp/sample.h smp_cache_t), under a sine-squared window (as
 * (4p(1-p))^2), panned at random by width; a note's grains at most TL_VOICE_MAX (its voice runs on one core). A new
 * grain after an interval (density): regular at spray 0, random (exponential, a cloud: Poisson) at its top, between
 * them a mix; its position the knob's plus the scan's offset plus spray's jitter, kept so the grain ends inside the
 * sample. Their level kept steady by their windows' summed power (tl_run). o[0] samples to the next grain, o[1] the
 * scan's offset (0..1), o[2] 1: a new note (its grains let go at the next run), o[3] its grain clock's rate (+-6 %). ex[0] the rate (the sample engine's), ex[1] the sample's
 * length, ex[2] position, ex[3] a grain's length (output samples), ex[4] the interval, ex[5] spray, ex[6] the sample,
 * ex[7] the scan a sample, ex[8] pitch, ex[9] width, ex[10..13] the Sub page's (voice_chunk), ex[14] the gain, ex[15]
 * the overlap (grains sounding at once, about: its cost) */
#if FM1B_SD
/* tulle on a card sample not kept whole (tl_card): its stream's window: the frames ready [lo, hi), its length win */
typedef struct { uint32_t lo, hi, win, back; uint8_t scat; } tl_cw_t;   /* (scat: grains from anywhere, asked for) */
static int tl_card(voice_t *v, const smp_t *sm, tl_cw_t *cw);
static void tl_card_rd(voice_t *v, uint32_t a);
extern cs_stream_t smp_cs[NCS];
void cs_bounce(uint8_t *b, uint32_t n);          /* (base cards card.c: the pump's read buffer, ours while on the drive) */
int cs_bounce_held(const uint8_t *b);
#else
typedef struct { uint32_t lo, hi, win, back; uint8_t scat; } tl_cw_t;
#endif
#define TL_REL 256                        /* (scat) a release's length at most where a grain's frames run short */
typedef struct {
    smp_cache_t c;
    int32_t pos;                      /* where it reads (a whole sample) */
    float fr, inc;                    /* the fraction, the step */
    float ph, dph;                    /* its window's phase (0..1), the step */
    float gl, gr;                     /* its pan */
    uint8_t on, own;                  /* sounding; its voice (vi) */
    uint8_t dl;                       /* where in the block it starts (a grain begun mid-block) */
    int8_t dir;                       /* forward 1, backwards -1 (reverse) */
    float att;                        /* its window's peak (0.5: the sine-squared; shape moves it toward the start) */
#if FM1B_SD
    uint16_t rl, rn;                  /* (scat) its release: samples left of rn, begun where its frames ran short */
    int16_t h[6];                     /* its decoder's history, both channels (smp_play_h: valid when c.pred) */
#endif
} tl_grain_t;
#if FM1B_SD
#define TL_RN(g) ((g)->rn)
#define TL_RL(g) ((g)->rl)
#else
#define TL_RN(g) 0u                   /* (no card: no releases, and no RAM for them) */
#define TL_RL(g) 0u
#endif
/* a grain's window at phase ph, its peak at att: (4u(1-u))^2 of u, the phase stretched so u = 0.5 at att */
static inline float tl_win(float ph, float att)
{
    float u = ph < att ? 0.5f * ph / att : 0.5f + 0.5f * (ph - att) / (1.0f - att), w = 4.0f * u * (1.0f - u);
    return w * w;
}
#ifdef PLAT_HOST
static tl_grain_t tl_mem[TL_POOL];
#else
static tl_grain_t tl_mem[TL_POOL] __attribute__((section(".pool")));   /* the pool (zeroed at start, as .bss) */
#endif
static const voice_t *tl_voices;                 /* the synth's voices (a grain whose voice no longer plays tulle is free) */
static void tl_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int idx = (int)fm_clampf(fm_floorf(c->ek[0] + 0.5f), 0.0f, (float)(smp_slots() - 1));
    const smp_t *sm = smp_get(idx);
    float size, dens, ov;
    c->stereo = 1;
    c->ex[6] = (float)idx;
    if (!sm) {
        c->ex[0] = 0.0f;
        return;
    }
    c->ex[0] = fm_minf(c->freq / (440.0f * fm_exp2f(((float)sm->root - 69.0f) * (1.0f / 12.0f))) *
                       ((float)sm->rate / SY_SR), 8.0f);
    c->ex[1] = (float)sm->n;
    c->ex[2] = fm_minf(c->e[1], 0.99f);
    size = 0.01f * fm_exp2f(c->ex[10] * (5.643856f / 127.0f));   /* 10 ms .. 500 ms (its Sub page) */
    dens = 2.0f * fm_exp2f(c->ex[11] * (4.906891f / 127.0f));    /* 2 .. 60 a second */
    size = fm_minf(size, (float)TL_VOICE_MAX / dens);   /* (at most as long as keeps density's grains coming with a
                                                  * note's TL_VOICE_MAX at once: long grains at a high density were fewer
                                                  * a second, the cap's, 2026-12-08) */
    c->ex[3] = size * SY_SR;
    c->ex[4] = SY_SR / dens;
    c->ex[5] = c->e[2];                                          /* spray (its Engine page) */
    c->ex[7] = c->e[3] * c->e[3] * 0.5f * INV_SR;                /* scan: up to half the sample a second */
    c->ex[8] = c->ex[12] * c->ex[12] * (12.0f / (127.0f * 127.0f));           /* semitones, at most an octave */
    c->ex[9] = c->ex[13] * (1.0f / 127.0f);
    ov = fm_clampf(size * dens, 1.0f, (float)TL_VOICE_MAX);
    c->ex[14] = fm_rsqrtf(ov);
    c->ex[15] = ov;
}
static inline int tl_free(const tl_grain_t *g)   /* a grain no voice plays (its voice gone to another sound) */
{
    const voice_t *o;
    if (!g->on)
        return 1;
    o = tl_voices ? &tl_voices[g->own % NVOICE] : 0;
    return o && (o->engine != EG_TULLE || o->amp.stage == ENV_OFF);
}
#if FM1B_SD
/* (scat) another note's grain reads stream i (a voice's): its cache kept meanwhile (cs_rings) */
static int tl_reading(int i)
{
    for (int k = 0; k < TL_POOL; k++)
        if (tl_mem[k].on && tl_mem[k].c.st == (uint8_t)(i + 1) && tl_mem[k].own != (uint8_t)i && !tl_free(&tl_mem[k]))
            return 1;
    return 0;
}
#endif
/* the grains a voice may take: the half of the pool of the core rendering it, any note's free ones there. The two
 * cores render voices at once, and each takes only from its own half, so no grain is ever taken by both (a note
 * borrowing an empty slot's range raced a note starting in it on the other core: both took one grain, its decode
 * window written by both: the FM-1 crashed in the decoder, 2026-11-23). A note moved to the other core keeps its
 * grains: only it touches them; notes start and end before the cores' pass (a grain whose note is not sounding is
 * not rendered meanwhile). A taken grain's owner written before its on, read after it (tl_spawn, tl_run) */
#define TL_HALF (TL_POOL / 2)
#define TL_LITE_HALF 8                           /* (lite: a core's grains at most, 40 % of tulle's most: a streamed stereo grain costs ~2.5 % of the budget) */
static volatile uint8_t tl_lite;                 /* the engine's load check (synth_acid_lite): a block over 95 %, and
                                                  * each core sounds TL_LITE_HALF grains at most until a calm second; its
                                                  * grains play out, new ones wait: the cloud thins, its level kept */
static unsigned tl_ranges(const voice_t *v)
{
    return v->core ? TL_HALF : 0u;               /* (its half's first grain) */
}
#if FM1B_SD
/* (scat) the tulle streams of file fs (every note's on it: their places shared) */
static int tl_scat_ok(const cs_stream_t *st, const cs_src_t *fs)
{
    return st->src == fs && fs && fs->fmt == CS_DD4 && st->scat && st->ring && CS_TILES_OK(st->cap);
}
/* (scat) the stream (its index) whose cache holds [at, at + span): the voice's own first, then another note's on the
 * same file; -1 none */
static int tl_scat_find(int own, const cs_src_t *fs, uint32_t at, uint32_t span)
{
    if (tl_scat_ok(&smp_cs[own], fs) && cs_scat_has(&smp_cs[own], at, span))
        return own;
    for (int j = 0; j < NVOICE; j++)
        if (j != own && tl_scat_ok(&smp_cs[j], fs) && cs_scat_has(&smp_cs[j], at, span))
            return j;
    return -1;
}
/* (scat) a place already in some note's cache that holds span frames, anywhere in a run of tiles there (not on a
 * tile's start: a grid), or -1; *si its stream */
static float tl_cached(int own, const cs_src_t *fs, float span, uint32_t *rng, int *si)
{
    int8_t on[NVOICE];
    int non = 0;
    for (int j = 0; j < NVOICE; j++)             /* (the notes on the file: its own and the others) */
        if (tl_scat_ok(&smp_cs[j], fs))
            on[non++] = (int8_t)j;
    for (int k = 0; k < 16 && non; k++) {     /* (the cache in short runs while grains stream: more tries) */
        const int j = k & 1 ? on[xs(rng) % (uint32_t)non] : own;   /* (its own every other try) */
        cs_stream_t *st = &smp_cs[j];
        if (!tl_scat_ok(st, fs))
            continue;
        const uint8_t *const rg = (const uint8_t *)st->ring;   /* (once each: the other core may change them) */
        const uint32_t cp = st->cap, wq = st->wq;
        if (!rg || !CS_TILES_OK(cp))
            continue;
        const cs_tiles_t *t = (const cs_tiles_t *)(const void *)(rg + cp * 512u);
        const uint32_t ns = wq < cp ? wq : cp;
        if (!ns)
            continue;
        const uint32_t r = xs(rng) % ns;
        if (!t->n[r])
            continue;
        const uint32_t run = cs_scat_run(st, t->L0[r], 1, 1u << 20), sp = (uint32_t)span;
        if (run < sp)
            continue;
        *si = j;
        return (float)(t->L0[r] + (run > sp ? xs(rng) % (run - sp + 1u) : 0u));
    }
    return -1.0f;
}
#endif
static __attribute__((noinline)) tl_grain_t *tl_spawn(voice_t *v, unsigned ranges, int mine, const tl_cw_t *cw)
{
    const cfg_t *c = &v->c;
    tl_grain_t *g = 0;
    float span, at, p, len = c->ex[3];
#if FM1B_SD
    int sfrom = -1;                              /* (scat: the stream its place is in) */
#endif
    if (mine >= TL_VOICE_MAX)                    /* (a note's grains at most: its core's budget) */
        return 0;
    if (tl_lite) {                               /* (lite: its core's grains counted; at TL_LITE_HALF, none more) */
        unsigned busy = 0;
        for (unsigned k = ranges; k < ranges + TL_HALF; k++)
            if (!tl_free(&tl_mem[k]))
                busy++;
            else if (!g)
                g = &tl_mem[k];
        if (busy >= TL_LITE_HALF)
            return 0;
    } else
        for (unsigned k = ranges; k < ranges + TL_HALF && !g; k++)   /* (ranges: its core's half's first) */
            if (tl_free(&tl_mem[k]))
                g = &tl_mem[k];
    if (!g)
        return 0;
    g->inc = c->ex[0] * (c->ex[8] > 0.0f ? fm_exp2f(frand(&v->rng) * c->ex[8] * (1.0f / 12.0f)) : 1.0f);
    span = c->ex[3] * g->inc + 2.0f;             /* the sample it reads */
    if (cw)                                      /* (and a window more: its reader may fetch the next) */
        span += 2.0f * SMP_WIN;
    g->dir = (int8_t)(c->ex[17] > 0.0f && (float)(xs(&v->rng) >> 8) * (1.0f / 16777216.0f) < c->ex[17] ? -1 : 1);
    if (cw && !cw->scat && span > 0.75f * (float)cw->win) {   /* (a card sample: no longer than 3/4 of the window;
                                                  * scattered, it streams as it plays: any length) */
        span = 0.75f * (float)cw->win;
        len = (span - 2.0f - 2.0f * SMP_WIN) / g->inc;
    }
    if (cw && !cw->scat && (float)(cw->hi - cw->lo) < span)
        return 0;                                /* (not a grain's frames there yet: the window starting) */
    at = c->ex[2] + v->o[1] + c->ex[5] * 0.5f * frand(&v->rng);
    at -= fm_floorf(at);
    at *= c->ex[1];
    if (at + span > c->ex[1] - 1.0f)
        at = fm_maxf(c->ex[1] - 1.0f - span, 0.0f);
    if (cw && !cw->scat)                         /* (inside the frames ready: spray reaches no further) */
        at = fm_clampf(at, (float)cw->lo, fm_maxf((float)cw->hi - span, (float)cw->lo));
#if FM1B_SD
    if (cw && cw->scat) {                        /* (its place asked of the card first: the grain when it is in) */
        static float pend[NVOICE];
        static uint8_t tries[NVOICE], has_pend[NVOICE];
        const int vi = v->vi % NVOICE;
        cs_stream_t *st = &smp_cs[vi];
        const cs_src_t *fs = st->src;
        /* (only its first frames needed to start: the rest streams in as it plays, tl_run's list) */
        const float lead = fm_minf(span, 2.0f * (float)fs->fps + 2.0f * SMP_WIN + 2.0f);
        const float back = g->dir < 0 ? span - lead : 0.0f;   /* (backwards: its first frames are its stretch's end) */
        int f;
        if (has_pend[vi]) {
            at = pend[vi];
            if (at + span > c->ex[1] - 1.0f)
                at = fm_maxf(c->ex[1] - 1.0f - span, 0.0f);
        }
        if ((f = tl_scat_find(vi, fs, (uint32_t)(at + back), (uint32_t)lead)) >= 0)
            has_pend[vi] = 0;
        else {
            if (!has_pend[vi]) {
                pend[vi] = at;
                has_pend[vi] = 1;
                tries[vi] = 0;
            } else if (++tries[vi] > 64u)        /* (never came: another place) */
                has_pend[vi] = 0;
            if (has_pend[vi] && !st->sw_n) {
                st->sw_at = (uint32_t)(at + back);
                st->sw_n = (uint32_t)lead;
            }
            const float x = tl_cached(vi, fs, lead, &v->rng, &f);   /* (meanwhile a grain from a place already in:
                                                  * the density kept, not one grain a fetch, 2026-12-08) */
            if (x < back || x - back + span > c->ex[1] - 1.0f)   /* (none; or its stretch would begin before the
                                                  * sample's start or end past its end: cut there, a click) */
                return 0;
            at = x - back;
        }
        sfrom = f;
    }
#endif
    smp_cache_reset(&g->c);
    g->c.pred = 0;                               /* (no history yet) */
#if FM1B_SD
    if (cw)
        g->c.st = (uint8_t)((sfrom >= 0 ? sfrom : v->vi % NVOICE) + 1);   /* (its windows from the voice's stream,
                                                  * or another note's on the file holding its place: smp_fill) */
#endif
    g->att = 0.5f - 0.47f * c->ex[16];          /* shape: the peak from the middle to 3 % in (a pluck) */
    if (g->dir < 0)                              /* (backwards: from the stretch's end) */
        at += span - 2.0f;
    g->pos = (int32_t)at;
    g->fr = 0.0f;
    g->ph = 0.0f;
    g->dph = 1.0f / fm_maxf(len, 16.0f);
    p = frand(&v->rng) * c->ex[9];
    g->gl = (1.0f - p) * 0.7071f;                /* (the level: tl_run's, by the grains' windows) */
    g->gr = (1.0f + p) * 0.7071f;
    g->own = v->vi;
    g->dl = 0;
#if FM1B_SD
    g->rl = g->rn = 0;
#endif
    __asm__ volatile("" ::: "memory");          /* (its owner and fields before its on: the other core reads on first) */
    g->on = 1;
    return g;
}
#if FM1B_SD
static __attribute__((noinline)) void tl_scat_mark(const voice_t *v)
{
    cs_stream_t *st = &smp_cs[v->vi % NVOICE];
    const cs_src_t *const ssrc = st->src;    /* (each read once: the other core may stop it meanwhile) */
    void *const sring = st->ring;
    const uint32_t ns = st->cap;
    if (ssrc && ssrc->fmt == CS_DD4 && st->scat && sring && CS_TILES_OK(ns)) {   /* (tiles only on a packed file's ring) */
        cs_tiles_t *t = (cs_tiles_t *)(void *)((uint8_t *)sring + ns * 512u);
        const uint16_t mk = t->clk;   /* (once: the pump may move it meanwhile, on the other core) */
        uint32_t nrq = 0;
        for (int q = 0; q < TL_POOL; q++) {  /* (every grain reading this stream: any note's) */
            const tl_grain_t *g = &tl_mem[q];
            if (!g->on || g->c.st != (uint8_t)(v->vi % NVOICE + 1u))
                continue;
            const float fps = (float)ssrc->fps;
            const float left = (1.0f - g->ph) / fm_maxf(g->dph, 1e-6f) * g->inc + (float)SMP_WIN,
                        ah = fm_minf(left, (4.0f + fm_floorf(g->inc)) * fps);   /* (what it reads next: kept,
                                              * and asked for; tiles further on may go, and come again) */
            const float lo = g->dir < 0 ? (float)g->pos - ah : (float)g->pos - (float)SMP_WIN,
                        hi = g->dir < 0 ? (float)g->pos + (float)SMP_WIN : (float)g->pos + ah;
            const uint32_t a = lo > 0.0f ? (uint32_t)lo : 0u, b = (uint32_t)hi;
            for (uint32_t r = 0; r < ns; r++)
                if (t->n[r] && t->L0[r] < b && t->L0[r] + t->n[r] > a)
                    t->use[r] = mk;
            if (nrq < 8u && b > a && !cs_scat_has(st, a, b - a)) {
                const uint32_t s0 = a / ssrc->fps, s1 = (b - 1u) / ssrc->fps;
                t->rq_sec[nrq] = s0;
                t->rq_n[nrq] = (uint8_t)(s1 - s0 + 1u > 255u ? 255u : s1 - s0 + 1u);
                nrq++;
            }
        }
        t->nrq = (uint8_t)nrq;               /* (the grains' next sectors: the pump reads these first) */
        if (st->sw_n)
            for (uint32_t r = 0; r < ns; r++)
                if (t->n[r] && t->L0[r] < st->sw_at + st->sw_n && t->L0[r] + t->n[r] > st->sw_at)
                    t->use[r] = mk;
        for (uint32_t r = 0; r < ns; r++)    /* (long unread: kept within reach of the 16-bit clock) */
            if ((int16_t)(uint16_t)(mk - t->use[r]) > 8000)
                t->use[r] = (uint16_t)(mk - 8000u);
        t->mk = mk;                          /* (the pass done: tiles not marked now may be replaced) */
    }
}
#endif
/* a grain's n samples (t) under its window (tl_win) and at its pan, added; returns the window's phase after them, 1 or
 * more where it ended (short of n then). Up to the window's peak, then from it: which side is not asked for each sample,
 * and what a side divides by is worked out once */
static __attribute__((noinline)) float tl_add(const float *t, float *xl, float *xr, int n, float ph, float dph, float att,
                                              float gl, float gr)
{
    float w, x;
    for (; n > 0 && ph < att; n--) {
        w = 0.5f * ph / att;
        w = 4.0f * w * (1.0f - w);
        x = *t++ * (w * w);
        *xl++ += x * gl;
        *xr++ += x * gr;
        ph += dph;
    }
    for (const float fall = 1.0f - att; n > 0 && ph < 1.0f; n--) {
        w = 0.5f + 0.5f * (ph - att) / fall;
        w = 4.0f * w * (1.0f - w);
        x = *t++ * (w * w);
        *xl++ += x * gl;
        *xr++ += x * gr;
        ph += dph;
    }
    return ph;
}
/* voice me's grains, in the pool's order (the order they are added in), into own[] (TL_VOICE_MAX at most: tl_spawn);
 * how many. Only its own render starts and ends them */
static __attribute__((noinline)) int tl_mine(uint8_t me, uint8_t *own)
{
    int n = 0;
    for (int k = 0; k < TL_POOL; k++) {
        if (!tl_mem[k].on)
            continue;
        __asm__ volatile("" ::: "memory");      /* (on, then its owner: as tl_spawn wrote them) */
        if (tl_mem[k].own == me && n < TL_VOICE_MAX)
            own[n++] = (uint8_t)k;
    }
    return n;
}
/* a sub-block's m samples of a voice's grains (its mine ones in own[]), added into xl, xr: new grains, the grains, their
 * level. Returns how many it has left, in own[] */
SY_INLINE int tl_block(voice_t *v, const smp_t *sm, const tl_cw_t *cw, unsigned ranges, float ivl, uint8_t *own, int mine,
                       float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const int32_t end = (int32_t)c->ex[1] - 1;
    float tmp[SUB], pw = 0.0f;                   /* (one buffer on the stack: the second core's is small) */
    int i, k, more = 0, left = 0;
    while (v->o[0] < (float)m) {                 /* this block's new grains, each from its sample in the block: the
                                                  * next after an interval, regular or random by spray (exponential) */
        float u = (float)((xs(&v->rng) >> 8) + 1u) * (1.0f / 16777216.0f);
        tl_grain_t *g = tl_spawn(v, ranges, mine, cw);
        if (!g) {                                /* none free: again in a moment, not a whole interval on (a skipped
                                                  * grain at a steady rate is a pulse) */
            v->o[0] += 32.0f;
            continue;
        }
        g->dl = (uint8_t)(v->o[0] > 0.0f ? (int)v->o[0] : 0);
        mine++;
        more = 1;
        v->o[0] += ivl * v->o[3] * ((1.0f - c->ex[5]) + c->ex[5] * -0.6931472f * fm_log2f(u));
    }
    v->o[0] -= (float)m;
    if (more)                                    /* (the new ones among them) */
        mine = tl_mine(v->vi, own);
    for (k = 0; k < mine; k++) {                 /* each grain: its block read at once (the sample engine's reader),
                                                  * then its window (sin^2 as (4p(1-p))^2) and its pan */
        tl_grain_t *g = &tl_mem[own[k]];
        int s, n;
        s = g->dl < m ? g->dl : m;
        g->dl = 0;
        int nb = m - s;                          /* (the samples it plays this block) */
#if FM1B_SD
        if (cw && cw->scat && !g->rn) {          /* (scat: its frames short of this block and 6 ms more: a release
                                                  * over what is there, not a cut, 2026-12-08 clicks) */
            cs_stream_t *gs = &smp_cs[(g->c.st ? g->c.st - 1u : v->vi) % NVOICE];
            const uint32_t want = (uint32_t)((float)(m - s + TL_REL) * g->inc) + 2u * SMP_WIN + 2u;
            const uint32_t run = g->pos < 0 || !tl_scat_ok(gs, smp_cs[v->vi % NVOICE].src) ? 0u   /* (its note's stream gone) */
                                 : cs_scat_run(gs, (uint32_t)g->pos, g->dir, want);
            if (run < want) {
                const float can = (float)(run > 2u * SMP_WIN + 2u ? run - 2u * SMP_WIN - 2u : 0u) / fm_maxf(g->inc, 1e-3f);
                const int r = can > 60000.0f ? 60000 : (int)can;
                if (r < 1) {                     /* (nothing there: no read) */
                    g->on = 0;
                    continue;
                }
                g->rl = g->rn = (uint16_t)r;
            }
        }
#endif
        if (TL_RN(g) && nb > (int)TL_RL(g))
            nb = (int)TL_RL(g);
        {   /* its window's power over the block (the level below), at the block's middle; a release's gain in it */
            float ph = g->ph + g->dph * (float)nb * 0.5f, w = ph < 1.0f ? tl_win(ph, g->att) : 0.0f;
            if (TL_RN(g))
                w *= ((float)TL_RL(g) - 0.5f * (float)nb) / (float)TL_RN(g);
            pw += w * w * (float)nb / (float)m;
        }
#if FM1B_SD
        n = smp_play_h(&g->c, g->h, sm, &g->pos, &g->fr, g->inc, g->dir, 0, end, tmp + s, nb);
#else
        n = smp_play(&g->c, sm, &g->pos, &g->fr, g->inc, g->dir, 0, end, tmp + s, nb);
#endif
        if (!TL_RN(g)) {
            g->ph = tl_add(tmp + s, xl + s, xr + s, n, g->ph, g->dph, g->att, g->gl, g->gr);
            if (g->ph >= 1.0f)
                g->on = 0;
        } else {                                 /* (a release's gain in it) */
            const float rinv = 1.0f / (float)TL_RN(g), att = g->att, dph = g->dph, gl = g->gl, gr = g->gr;
            float rg = (float)TL_RL(g) * rinv, ph = g->ph;
            for (i = s; i < s + n; i++) {
                const float x = tmp[i] * (tl_win(ph, att) * rg);
                xl[i] += x * gl;
                xr[i] += x * gr;
                rg -= rinv;
                ph += dph;
                if (ph >= 1.0f) {
                    g->on = 0;
                    break;
                }
            }
            g->ph = ph;
        }
#if FM1B_SD
        if (g->rn) {
            g->rl = (uint16_t)(g->rl > (uint32_t)n ? g->rl - (uint32_t)n : 0u);
            if (!g->rl)
                g->on = 0;
        }
#endif
        if (n < nb)                              /* (the sample's end) */
            g->on = 0;
        if (g->on)
            own[left++] = own[k];
    }
    if (pw > 1.0f) {                             /* the level: steady however the windows overlap (their power over
                                                  * the block summed: a cloud at one grain's level); a grain alone as it is */
        float n = fm_rsqrtf(pw);
        for (i = 0; i < m; i++) {
            xl[i] *= n;
            xr[i] *= n;
        }
    }
    v->o[1] += c->ex[7] * (float)m;              /* the scan */
    v->o[1] -= fm_floorf(v->o[1]);
    return left;
}
/* a voice's grains, a sub-block at a time, what the call needs once done once (voice_samples: up to 64 samples) */
static __attribute__((noinline)) void tl_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const smp_t *sm = c->ex[0] > 0.0f ? smp_get((int)c->ex[6]) : 0;
    float ivl;
    uint8_t own[TL_VOICE_MAX];
    int i, k, mine, avail;
    unsigned ranges;
    for (i = 0; i < m; i++)
        xl[i] = xr[i] = 0.0f;
    if (!sm || v->tws >= CN_SLOTS)
        return;
    tl_cw_t cwin, *cw = 0;
#if FM1B_SD
    if (tl_card(v, sm, &cwin))
        cw = &cwin;
#else
    (void)cwin;
#endif
    ranges = tl_ranges(v);
    avail = TL_HALF < TL_VOICE_MAX ? TL_HALF : TL_VOICE_MAX;   /* the grains it may have (its core's half: shared) */
    /* the interval: density's, or, when density and size ask for more grains at once than it may have, a grain's
     * length over them: the grains spread evenly (asked more, they bunched: each new one waited for an old one to end, so
     * they began together, a pulse at a few Hz) */
    ivl = fm_maxf(c->ex[4], c->ex[3] / (float)avail);
    mine = tl_mine(v->vi, own);
    if (v->o[2] != 0.0f) {                       /* a new note: its old grains let go (and its grain clock from a point of
                                                  * its own, running a little faster or slower: a chord's notes never
                                                  * start their grains together, which pulsed at the grain rate) */
        while (mine)
            tl_mem[own[--mine]].on = 0;
        v->o[0] = (0.5f + 0.5f * frand(&v->rng)) * ivl * 0.5f;
        v->o[3] = 1.0f + 0.06f * frand(&v->rng);
        v->o[2] = 0.0f;
    }
    for (i = 0; i < m; i += k) {                 /* (to the end of the sub-block v->pos + i is in) */
        k = SUB - ((v->pos + i) & (SUB - 1));
        k = k > m - i ? m - i : k;
        mine = tl_block(v, sm, cw, ranges, ivl, own, mine, xl + i, xr + i, k);
    }
#if FM1B_SD
    if (cw && !cw->scat)
        tl_card_rd(v, cw->back);
    if (cw && cw->scat) {                        /* (the tiles its grains will still read, and the place asked for:
                                                  * once a block, every fourth chunk, not every one. The pump, in the
                                                  * main loop, reads far less often; a tile is replaced only when the
                                                  * last pass left it unmarked, and one read since is kept, so fewer
                                                  * passes free fewer tiles, never one a grain still reads. Each pass
                                                  * looks at every grain on the stream: cold, 30-39 % of the budget) */
        static uint8_t mk_n[NVOICE];
        if (!(mk_n[v->vi % NVOICE]++ & 3u))
            tl_scat_mark(v);
    }
#endif
}

/* a whole call of it, or 0, nothing done: not in the release, whose end frees its grains at its own sub-block (tl_free), and
 * not a card sample's, whose window is looked at each sub-block (tl_card) */
static int tl_ahead(voice_t *v, float *xl, float *xr, int m)
{
    if (v->amp.stage == ENV_RELEASE || v->amp.stage == ENV_OFF)
        return 0;
#if FM1B_SD
    const smp_t *sm = smp_get((int)v->c.ex[6]);
    if (sm && SMP_CARD(sm))
        return 0;
#endif
    tl_run(v, xl, xr, m);
    return 1;
}

/* lace: a modal resonator (synth.h EG_LACE). LC_MODES two-pole resonators (y = a1 y1 - a2 y2 + g x: a mode's impulse
 * response its level times sin((n + 1) w) r^n, its input scaled by sin w), each a mode of the material at its ratio
 * (stretched), its level by bright (a tilt on the ratio) and position (a comb: |sin(pi k pos)|), its decay by damp and
 * the material (the higher modes sooner), the levels' power normalised. The exciters: mallet (a raised-cosine pulse,
 * shorter by hardness and velocity), noise (white noise through a one-pole, brighter by hardness: the modes' inputs
 * scaled by 2 sqrt(1 - r), so a long-ringing mode does not swell above the rest), bow (STK's bow table on the bow's
 * speed less the modes' velocity, their summed output's step: hardness its pressure; the force's DC taken out: a bell's
 * hum took it). The even modes left, the odd right, by spread. At most CN_SLOTS of its voices, the resonators' state
 * and coefficients in their slot (lc_mem), made again only when what makes them moved (key). o[0] samples since the
 * strike, o[1] the noise's low-pass, o[2] the last output, o[3] the one before, o[4] the bow force's mean. ex[0] the
 * mallet's length (samples), ex[1] the noise's coefficient, ex[2] the bow's slope, ex[3] the exciter, ex[4] spread,
 * ex[5] the modes running, ex[6] the bow's feedback scale, ex[10..13] the Exciter page (voice_chunk) */
static const float LC_LRATIO[NLACE][LC_MODES] = {   /* the modes' ratios to the note, as log2 */
    {0.0000f, 1.4626f, 2.4340f, 3.1591f, 3.7377f, 4.2203f, 4.6328f, 4.9941f, 5.3151f, 5.6029f, 5.8654f, 6.1064f},   /* bar (free beam) */
    {0.0000f, 1.9964f, 3.3147f, 4.1375f, 4.7655f, 5.2403f, 5.6294f, 5.9565f, 6.2403f, 6.4919f, 6.7142f, 6.9189f},   /* marimba (tuned) */
    {-2.0000f, -1.0000f, -0.7370f, -0.4150f, 0.0000f, 0.3334f, 0.4114f, 0.5850f, 1.0566f, 1.4436f, 1.7655f, 2.0391f},   /* church (its hum two octaves
                                                                                                    * down) */
    {0.0000f, 1.2141f, 2.0875f, 2.7290f, 3.2296f, 3.6554f, 4.0090f, 4.3219f, 4.5969f, 4.8480f, 5.0747f, 5.2854f},   /* glass */
    {0.0000f, 0.6690f, 1.0976f, 1.2016f, 1.4060f, 1.5460f, 1.6599f, 1.8074f, 1.8480f, 2.0215f, 2.0531f, 2.2079f},   /* plate */
    {0.0000f, 1.0000f, 1.5850f, 2.0000f, 2.3219f, 2.5850f, 2.8074f, 3.0000f, 3.1699f, 3.3219f, 3.4594f, 3.5850f},   /* string */
    {0.0000f, 1.3618f, 2.0738f, 2.5509f, 2.8718f, 3.1538f, 3.4060f, 3.6088f, 3.7970f, 3.9635f, 4.1127f, 4.2479f},   /* wood */
    {0.0000f, 0.2141f, 0.5059f, 0.6135f, 0.8156f, 1.0144f, 1.1110f, 1.3045f, 1.4222f, 1.5558f, 1.7268f, 1.8197f},   /* gong */
    {0.0000f, 0.0043f, 1.4647f, 1.4699f, 2.3785f, 2.3827f, 3.0531f, 3.0566f, 3.5969f, 3.6005f, 4.0531f, 4.0575f}};   /* bowl (a singing bowl: its modes in pairs
                                                                                                    * that beat) */
static const float LC_DEC[NLACE] = {1.0f, 0.35f, 2.0f, 1.5f, 1.2f, 1.0f, 0.12f, 2.5f, 2.2f};   /* how long it rings */
static const float LC_HF[NLACE] = {0.15f, 0.3f, 0.25f, 0.1f, 0.4f, 0.3f, 0.6f, 0.3f, 0.08f};     /* its highs sooner */
static const float LC_GAIN[NLX] = {0.8f, 0.6f, 0.36f};
typedef struct { float y1, y2, a1, a2, g; } lc_mode_t;     /* a mode: its last two samples, its coefficients, its input's gain */
typedef struct {
    lc_mode_t m[LC_MODES];
    float key[8];                     /* what the coefficients were made from (a cleared slot: 0, never a note's) */
} lc_slot_t;
#ifdef PLAT_HOST
static lc_slot_t lc_mem[CN_SLOTS];
#else
static lc_slot_t lc_mem[CN_SLOTS] __attribute__((section(".pool")));   /* the pool (zeroed at start, as .bss) */
#endif
static inline int lc_mat(float k) { int m = (int)(k + 0.5f); return m < 0 ? 0 : m >= NLACE ? NLACE - 1 : m; }
/* mode k's ratio (stretched) and level (bright's tilt, position's comb), before the power's normalising */
static inline float lc_mode(int m, int k, float stretch, float bright, float pos, float *lvl)   /* (log2 of the ratio) */
{
    float lr = LC_LRATIO[m][k] * (1.0f + 0.15f * stretch), p = 2.5f * (1.0f - bright) - 0.3f;
    *lvl = fm_minf(fm_exp2f(-p * lr), 2.0f) *
           (0.15f + 0.85f * fm_fabsf(fm_sin_turns(0.5f * (float)(k + 1) * (0.03f + 0.47f * pos))));
    return lr;
}
static void lc_init(voice_t *v)
{
    int i;
    float *z = v->tws < CN_SLOTS ? (float *)&lc_mem[v->tws] : 0;
    for (i = 0; z && i < (int)(sizeof(lc_slot_t) / sizeof(float)); i++)
        z[i] = 0.0f;
    for (i = 0; i < 6; i++)
        v->o[i] = 0.0f;
}
static void lc_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    lc_slot_t *sl = v->tws < CN_SLOTS ? &lc_mem[v->tws] : 0;
    int m = lc_mat(c->ek[0]), ex = (int)c->ex[10] % NLX, k, top = 0;
    float f = fm_clampf(c->freq, 16.0f, 12000.0f), hard = c->ex[13] * (1.0f / 127.0f), damp = c->e[2], t0, hfd, nrm = 0.0f;
    float stretch = (c->ex[11] - 64.0f) * (1.0f / 64.0f);
    c->stereo = 1;
    c->ex[0] = SY_SR * (0.0002f + 0.012f * (1.0f - hard) * (1.0f - hard) * (1.4f - 0.8f * v->vel));
    c->ex[1] = 0.05f + 0.9f * hard * hard;
    c->ex[2] = 5.0f - 4.0f * hard;
    c->ex[3] = (float)ex;
    c->ex[4] = 1.0f - c->ex[12] * (1.0f / 127.0f);
    c->ex[6] = 3.0f / (FM_TWO_PI * f * fm_exp2f(LC_LRATIO[m][0]) * INV_SR);
    if (!sl)
        return;
    if (sl->key[0] == f && sl->key[1] == (float)(m + 1) && sl->key[2] == c->e[1] && sl->key[3] == damp &&
        sl->key[4] == c->e[3] && sl->key[5] == stretch && sl->key[6] == (float)ex)
        return;
    sl->key[0] = f;
    sl->key[1] = (float)(m + 1);
    sl->key[2] = c->e[1];
    sl->key[3] = damp;
    sl->key[4] = c->e[3];
    sl->key[5] = stretch;
    sl->key[6] = (float)ex;
    t0 = 10.0f * fm_exp2f(-damp * 7.97f) * LC_DEC[m];   /* the lowest mode's ring: 10 s .. 40 ms */
    hfd = LC_HF[m] * (0.25f + 3.0f * damp);
    for (k = 0; k < LC_MODES; k++) {
        lc_mode_t *md = &sl->m[k];
        float lvl, r = fm_exp2f(lc_mode(m, k, stretch, c->e[1], c->e[3], &lvl)), fk = f * r, w, rr, t;
        if (fk > 0.45f * SY_SR) {                /* past the band: silent */
            md->a1 = md->a2 = md->g = 0.0f;
            md->y1 = md->y2 = 0.0f;
            continue;
        }
        w = fk * INV_SR;
        t = fm_maxf(t0 / (1.0f + hfd * (r - 1.0f)), 0.004f);
        rr = fm_expf(-6.9f * INV_SR / t);
        md->a1 = 2.0f * rr * fm_cosf(FM_TWO_PI * w);
        md->a2 = rr * rr;
        md->g = lvl * fm_sin_turns(w) * (ex == LX_NOISE ? 2.0f * fm_sqrtf(1.0f - rr) : 1.0f);
        nrm += lvl * lvl;
        top = k + 1;
    }
    nrm = nrm > 0.0f ? fm_rsqrtf(nrm) : 0.0f;
    for (k = 0; k < top; k++)
        sl->m[k].g *= nrm;
    sl->key[7] = (float)top;
}
/* two of lace's modes, of one side, over m samples into that side's accumulator (read and written once for both, ma's sample
 * added before mb's, as one at a time would). q: the first sub-block's samples, then SUB a sub-block, each ending with its
 * flush. in: the exciter's x[] drives them, a sample a turn (a strike's few milliseconds; the noise); else they ring, four
 * samples a turn, the states trading places instead of moving, and once both are rung out by a sub-block's start they stay
 * silent (their zeros added change nothing: a sum begun at 0 is never -0) */
#define LC_OUT 1e-6f                             /* a mode's last two samples, summed: below it, rung out */
#define LC_STEP(i)                                                                            \
    do {                                                                                      \
        const float ya = a1 * y1 - a2 * y2, za = b1 * z1 - b2 * z2;                           \
        acc[i] = acc[i] + ya + za;                                                            \
        y2 = a1 * ya - a2 * y1;                                                               \
        z2 = b1 * za - b2 * z1;                                                               \
        acc[(i) + 1] = acc[(i) + 1] + y2 + z2;                                                \
        y1 = y2;                                                                              \
        z1 = z2;                                                                              \
        y2 = ya;                                                                              \
        z2 = za;                                                                              \
    } while (0)
SY_INLINE void lc_modes(lc_mode_t *ma, lc_mode_t *mb, const float *x, float *acc, int q, int m, const int in)
{
    float y1 = ma->y1, y2 = ma->y2, z1 = mb->y1, z2 = mb->y2;
    const float a1 = ma->a1, a2 = ma->a2, ga = ma->g, b1 = mb->a1, b2 = mb->a2, gb = mb->g;
    for (;;) {
        int j = q;
        if (!in) {
            const int oa = fm_fabsf(y1) + fm_fabsf(y2) < LC_OUT, ob = fm_fabsf(z1) + fm_fabsf(z2) < LC_OUT;
            if (oa)
                y1 = y2 = 0.0f;
            if (ob)
                z1 = z2 = 0.0f;
            if (oa && ob)
                break;
            for (; j >= 4; j -= 4) {
                LC_STEP(0);
                LC_STEP(2);
                acc += 4;
            }
        }
        for (; j > 0; j--) {
            const float y = in ? a1 * y1 - a2 * y2 + ga * *x : a1 * y1 - a2 * y2;
            const float z = in ? b1 * z1 - b2 * z2 + gb * *x++ : b1 * z1 - b2 * z2;
            y2 = y1;
            y1 = y;
            z2 = z1;
            z1 = z;
            *acc = *acc + y + z;
            acc++;
        }
        y1 = fm_flush(y1);
        y2 = fm_flush(y2);
        z1 = fm_flush(z1);
        z2 = fm_flush(z2);
        m -= q;
        if (m <= 0)
            break;
        q = m < SUB ? m : SUB;
    }
    ma->y1 = y1;
    ma->y2 = y2;
    mb->y1 = z1;
    mb->y2 = z2;
}
static __attribute__((noinline)) void lc_two(lc_mode_t *ma, lc_mode_t *mb, float *acc, int q, int m) { lc_modes(ma, mb, acc, acc, q, m, 0); }
static __attribute__((noinline)) void lc_two_in(lc_mode_t *ma, lc_mode_t *mb, const float *x, float *acc, int q, int m)
{
    lc_modes(ma, mb, x, acc, q, m, 1);
}
/* the bow: the force from the modes' velocity, a sample at a time, every mode's sample before the next's force. np: the modes
 * in pairs, even (into ev) and odd (od; one past the last is silent: its coefficients and state 0) */
static __attribute__((noinline)) void lc_bow(voice_t *v, lc_mode_t *sm, int np, float *ev, float *od, int q, int m)
{
    const float kv = v->c.ex[6], sl = v->c.ex[2];
    float last = v->o[2], prev = v->o[3], xm = v->o[4];
    for (; m > 0; m--) {
        const float d = 0.2f - (last - prev) * kv;
        float b = fm_fabsf(d * sl) + 0.75f, f, e = 0.0f, o = 0.0f;
        lc_mode_t *md = sm;
        int k;
        b *= b;
        f = d * fm_minf(1.0f / (b * b), 1.0f);
        xm += (f - xm) * (FM_TWO_PI * 10.0f * INV_SR);   /* (its DC out: 10 Hz) */
        f -= xm;
        for (k = np; k > 0; k--, md += 2) {
            const float y1 = md[0].y1, z1 = md[1].y1;
            const float y = md[0].a1 * y1 - md[0].a2 * md[0].y2 + md[0].g * f, z = md[1].a1 * z1 - md[1].a2 * md[1].y2 + md[1].g * f;
            md[0].y2 = y1;
            md[0].y1 = y;
            md[1].y2 = z1;
            md[1].y1 = z;
            e += y;
            o += z;
        }
        *ev++ = e;
        *od++ = o;
        prev = last;
        last = e + o;
        if (--q == 0) {                          /* (a sub-block's end) */
            last = fm_flush(last);
            prev = fm_flush(prev);
            xm = fm_flush(xm);
            q = SUB;
        }
    }
    v->o[2] = fm_flush(last);
    v->o[3] = fm_flush(prev);
    v->o[4] = fm_flush(xm);
}
/* the exciter's x[] for m samples: the mallet a raised-cosine pulse of area 1 (2 sin^2 / L), then nothing; or the noise */
static __attribute__((noinline)) void lc_exc(voice_t *v, float *x, int q, int m)
{
    const cfg_t *c = &v->c;
    int i;
    if ((int)c->ex[3] == LX_MALLET) {
        const float n0 = v->o[0], len = c->ex[0], il = 1.0f / len;
        for (i = 0; i < m; i++) {                /* (the sine only while the pulse lasts: after it, nothing) */
            float n = n0 + (float)i, s;
            if (n < len) {
                s = fm_sin_turns(0.5f * n * il);
                x[i] = 2.0f * s * s * il;
            } else
                x[i] = 0.0f;
        }
    } else {
        float lp = v->o[1];
        const float kn = c->ex[1];
        for (i = 0; i < m; i++) {
            lp += (frand(&v->rng) - lp) * kn;
            x[i] = lp;
            if (--q == 0) {                      /* (a sub-block's end) */
                lp = fm_flush(lp);
                q = SUB;
            }
        }
        v->o[1] = fm_flush(lp);
    }
}
static __attribute__((noinline)) void lc_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    lc_slot_t *sl = v->tws < CN_SLOTS ? &lc_mem[v->tws] : 0;
    const int ex = (int)c->ex[3], nm = sl ? (int)sl->key[7] : 0;
    const float sp = c->ex[4], g = LC_GAIN[ex % NLX];
    int i, k, h, q = SUB - (v->pos & (SUB - 1));  /* (q: the first sub-block's samples, then SUB a sub-block) */
    q = q > m ? m : q;
    if (ex == LX_BOW && nm)
        lc_bow(v, sl->m, (nm + 1) >> 1, xl, xr, q, m);      /* (the even modes in xl, the odd in xr, until the end) */
    else {
        for (i = 0; i < m; i++)
            xl[i] = xr[i] = 0.0f;
        if (nm) {
            float x[SY_CHUNK];
            uint8_t on[LC_MODES];
            int in = 1, any = 0;
            if (ex == LX_MALLET)
                in = v->o[0] < c->ex[0];
            if (in)
                lc_exc(v, x, q, m);
            if (ex == LX_MALLET)
                v->o[0] = fm_minf(v->o[0] + (float)m, 1e6f);
            for (h = 0; h < 2; h++) {            /* the even modes left, the odd right, each in its order: two at a time
                                                  * (one pass over the accumulator), the last with a silent one */
                float *acc = h ? xr : xl;
                int n = 0;
                for (k = h; k < nm; k += 2) {
                    lc_mode_t *md = &sl->m[k];
                    if (!in && fm_fabsf(md->y1) + fm_fabsf(md->y2) < LC_OUT)   /* (rung out, nothing coming in: skipped) */
                        md->y1 = md->y2 = 0.0f;
                    else
                        on[n++] = (uint8_t)k;
                }
                any += n;
                for (k = 0; k < n; k += 2) {
                    lc_mode_t none = {0}, *ma = &sl->m[on[k]], *mb = k + 1 < n ? &sl->m[on[k + 1]] : &none;
                    if (in)
                        lc_two_in(ma, mb, x, acc, q, m);
                    else
                        lc_two(ma, mb, acc, q, m);
                }
            }
            if (!any) {                          /* every mode rung out, nothing coming in: silent from here, the voice
                                                  * free (it lived on through the amp's release: 40 % of lace's voice
                                                  * time in the user's song, filter, amp and sends on silence) */
                v->amp.stage = ENV_OFF;
                v->amp.level = 0.0f;
            }
        }
    }
    for (i = 0; i < m; i++) {
        const float e = xl[i], o = xr[i];
        xl[i] = (e + sp * o) * g;
        xr[i] = (o + sp * e) * g;
    }
}
/* may lc_run make the rest of the chunk at once? The voice ends at the sub-block that finds every mode rung out, and the
 * amplitude's ramps go by when: so only where that cannot be before the call's last sub-block has begun. The noise and the
 * bow never end it, nor does the mallet while it strikes; else one mode still sounding is enough. y1^2 - a1 y1 y2 + a2 y2^2
 * shrinks by exactly a2 a sample and is never above (|y1| + |y2|)^2, which LC_OUT is held against: so if it stays above
 * 4 LC_OUT^2 a whole chunk on, the mode does (a factor 4 for the rounding of 64 steps, some 1 % of it for the lowest note) */
static __attribute__((noinline)) int lc_steady(const voice_t *v)
{
    const cfg_t *c = &v->c;
    const lc_slot_t *sl = v->tws < CN_SLOTS ? &lc_mem[v->tws] : 0;
    int k, nm = sl ? (int)sl->key[7] : 0;
    if (!nm || (int)c->ex[3] != LX_MALLET || v->o[0] + (float)SY_CHUNK <= c->ex[0])
        return 1;
    if (v->o[0] < c->ex[0])                      /* (the strike ends inside the chunk) */
        return 0;
    for (k = 0; k < nm; k++) {
        const lc_mode_t *md = &sl->m[k];
        float r = md->a2, e = md->y1 * md->y1 - md->a1 * md->y1 * md->y2 + r * md->y2 * md->y2;
        r *= r;
        r *= r;
        r *= r;
        r *= r;
        r *= r;
        r *= r;                                  /* (a2^64) */
        if (e * r > 4.0f * LC_OUT * LC_OUT)
            return 1;
    }
    return 0;
}

/* tartan: Chordism (schwung-chordism, the user's, MIT: its chords, morphs and oscillators; synth.h EG_TARTAN). A
 * note is a chord of four oscillators in one voice: the chord's intervals (its type's, scaled by spread and rounded
 * to semitones, rotated), each voice detuned on by its place, its wave from the set, its level by the level morph
 * (Chordism's sixteen rows, eased between, by the amount), its place by the width and the pan morph (its sixteen),
 * voice 1 the FM's modulator on the others' phase, the sway a triangle on each voice's shape a quarter cycle on.
 * o[0..3] the voices' phases, o[4] the sway's (turns), o[8..11] the Morph page as it was made from (voice_chunk).
 * ex[0..3] the voices' increments, ex[4] the wave set, ex[5] shape, ex[6] FM, ex[7] the sway's depth, ex[10..13]
 * the Sub page (voice_chunk), ex[14..17] the voices' left gains, ex[18..21] their right */
static const int8_t TT_CHORD[TT_NCHORD][4] = {
    {0, 12, 24, 36}, {0, 7, 12, 19}, {0, 3, 7, 12}, {0, 3, 7, 10}, {0, 3, 7, 14}, {0, 3, 7, 17},
    {0, 4, 7, 12},   {0, 4, 7, 11},  {0, 4, 7, 14}, {0, 5, 7, 12}, {0, 4, 9, 14}, {0, 3, 7, 9},
    {0, 4, 7, 16},   {0, 4, 7, 10},  {0, 4, 7, 13}, {0, 3, 6, 10}};
static const uint8_t TT_LEVEL[16][4] = {     /* (Chordism's LEVEL_MORPH_LUT, in tenths) */
    {10, 10, 10, 10}, {2, 5, 8, 10}, {10, 8, 5, 2}, {10, 0, 0, 0}, {0, 0, 0, 10}, {10, 0, 0, 10}, {0, 10, 10, 0},
    {10, 0, 10, 0},   {0, 10, 0, 10}, {1, 3, 7, 10}, {3, 10, 10, 3}, {10, 3, 3, 10}, {0, 0, 5, 10}, {10, 7, 3, 0},
    {10, 10, 5, 5},   {5, 5, 10, 10}};
static const int8_t TT_PAN[16][4] = {        /* (its PAN_MORPH_LUT, in tenths) */
    {0, 0, 0, 0},     {-10, -3, 3, 10}, {10, 3, -3, -10}, {-10, 10, -10, 10}, {10, -10, 10, -10}, {-10, -10, 10, 10},
    {-10, 0, 0, 10},  {0, -10, 10, 0},  {-5, 5, -5, 5},   {5, -5, 5, -5},     {-10, -5, 5, 10},   {0, -10, 0, 10},
    {0, 10, 0, -10},  {-10, 10, 0, 0},  {0, 0, 10, -10},  {7, -7, -7, 7}};
enum { TW_OFF, TW_SINE, TW_TRI, TW_SAW, TW_SQUARE, TW_PULSE, TW_WT };
static const uint8_t TT_WAVES[TT_NWAVES][4] = {   /* (the sets Chordism's presets use) */
    {TW_SAW, TW_SAW, TW_SAW, TW_SAW},       {TW_SINE, TW_SINE, TW_SINE, TW_SINE},   {TW_PULSE, TW_PULSE, TW_PULSE, TW_PULSE},
    {TW_SQUARE, TW_SQUARE, TW_SQUARE, TW_SQUARE}, {TW_SINE, TW_TRI, TW_TRI, TW_SINE}, {TW_WT, TW_WT, TW_WT, TW_WT},
    {TW_SAW, TW_SAW, TW_SINE, TW_SINE},     {TW_PULSE, TW_PULSE, TW_SINE, TW_SINE}, {TW_SINE, TW_SINE, TW_PULSE, TW_PULSE},
    {TW_PULSE, TW_PULSE, TW_SAW, TW_SAW},   {TW_SAW, TW_SAW, TW_OFF, TW_OFF},       {TW_SINE, TW_PULSE, TW_SQUARE, TW_PULSE}};
/* the conductor as the engine gave it (synth_conductor): read by tt_iv only, written between blocks */
static uint8_t cd_key;
static uint16_t cd_mask = 0xFFFu;
static uint32_t cd_chord;
void synth_conductor(int key, uint16_t scale_mask, uint32_t chord)
{
    cd_key = (uint8_t)(((key % 12) + 12) % 12);
    cd_mask = scale_mask & 0xFFFu ? (uint16_t)(scale_mask & 0xFFFu) : 0xFFFu;
    cd_chord = chord;
}
/* a chord's four intervals above the note n (before spread and rotation): its type's; "in key", thirds stacked in the
 * conductor's scale from the note's degree (the note itself if outside the scale, the scale's notes above it); 
 * "conductor", its chord's notes each at its first place at or above the note, ascending (a triad's root again an
 * octave up; no chord yet: in key) */
static void tt_iv(int ch, int n, int *iv)
{
    int k;
    if (ch < TT_INKEY) {
        for (k = 0; k < 4; k++)
            iv[k] = TT_CHORD[ch][k];
        return;
    }
    if (ch == TT_COND && cd_chord) {
        int pc[4], np = 0;
        for (k = 0; k < 4; k++) {
            int note = (int)(cd_chord >> (8 * k) & 0xFFu);
            if (note)
                pc[np++] = note % 12;
        }
        for (k = 0; k < np; k++)                 /* each above the note, the nearest */
            iv[k] = ((pc[k] - n % 12) % 12 + 12) % 12;
        for (int a = 0; a < np; a++)             /* (ascending) */
            for (int b = a + 1; b < np; b++)
                if (iv[b] < iv[a]) {
                    int t = iv[a];
                    iv[a] = iv[b];
                    iv[b] = t;
                }
        for (k = np; k < 4; k++)                 /* (fewer than four: the lowest again, octaves up) */
            iv[k] = iv[k - np] + 12;
        return;
    }
    {   /* in key: the scale's notes above the note, every other one (thirds) */
        int up = 0, found = 0;
        iv[0] = 0;
        for (int st = 1; found < 3 && st < 48; st++)
            if (cd_mask >> (((n + st - cd_key) % 12 + 12) % 12) & 1u) {
                if (++up % 2 == 0)
                    iv[++found] = st;
            }
        for (k = found + 1; k < 4; k++)
            iv[k] = iv[k - 1] + 12;
    }
}
/* the chord a tartan sound plays (the Engine page's picture): its four voices' intervals (semitones), levels (0..1)
 * and places (0 left .. 1 right), as tt_prep makes them */
void tartan_voices(const uint8_t *par, float *semis, float *lvl, float *pan)
{
    int ch = par[TP_E1] < TT_NCHORD ? par[TP_E1] : TT_NCHORD - 1, rot = par[TP_E3] & 3, base[4];
    float sp = (float)par[TP_E2] / 64.0f, mi = (float)par[TP_KSYNC] * (15.0f / 127.0f), ma = (float)par[TP_KSWEEP] / 127.0f;
    float pi = (float)par[TP_KCROSS] * (15.0f / 127.0f), w = (float)par[TP_X3] / 127.0f;
    int ml = (int)mi, pl = (int)pi;
    tt_iv(ch, 60 + cd_key, base);                /* (the picture's: the chord on the key's tonic) */
    for (int k = 0; k < 4; k++) {
        float lv = 0.1f * ((float)TT_LEVEL[ml][k] + ((float)TT_LEVEL[ml < 15 ? ml + 1 : 15][k] - (float)TT_LEVEL[ml][k]) * (mi - (float)ml));
        float pn = 0.1f * ((float)TT_PAN[pl][k] + ((float)TT_PAN[pl < 15 ? pl + 1 : 15][k] - (float)TT_PAN[pl][k]) * (pi - (float)pl));
        semis[k] = (float)(int)((float)base[(k + rot) & 3] * sp);
        lvl[k] = TT_WAVES[par[TP_X1] < TT_NWAVES ? par[TP_X1] : 0][k] == TW_OFF ? 0.0f : 1.0f + (lv - 1.0f) * ma;
        pan[k] = fm_clampf(0.5f + ((float)k / 3.0f - 0.5f) * w + pn * 0.5f, 0.0f, 1.0f);
    }
}
static void tt_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int ch = (int)(c->ek[0] + 0.5f), rot = (int)(c->ek[2] + 0.5f), k;
    float sp = c->e[1] * (127.0f / 64.0f), mi = v->o[8] * (15.0f / 127.0f), ma = v->o[9] * (1.0f / 127.0f);
    float pi = v->o[10] * (15.0f / 127.0f), w = c->ex[12] * (1.0f / 127.0f);
    int ml = (int)mi, pl = (int)pi;
    float mf = mi - (float)ml, pf = pi - (float)pl, key;
    int base[4];
    ch = ch < 0 ? 0 : ch >= TT_NCHORD ? TT_NCHORD - 1 : ch;
    rot = rot < 0 ? 0 : rot > 3 ? 3 : rot;
    key = (float)(ch * 4 + rot);
    c->stereo = 1;
    c->ex[4] = fm_minf(c->ex[10], (float)(TT_NWAVES - 1));
    c->ex[5] = c->ex[11] * (1.0f / 127.0f);
    c->ex[6] = c->ex[13] * (1.0f / 127.0f);
    c->ex[7] = v->o[11] * (0.5f / 127.0f);
    /* the voices only when what they are made from moved (the prep comes every fourth chunk even when nothing did): kept in
     * places that tartan leaves free (kp_w: a voice that turns to knit makes its own again). The chords that follow the note
     * and the conductor (tt_iv) are made each time */
    if (!v->fresh && ch < TT_INKEY && v->o[15] == key && c->ex[8] == c->freq && c->ex[9] == c->e[1] && c->ex[22] == c->e[3] &&
        v->kp_w == c->ex[12] && v->o[12] == v->o[8] && v->o[13] == v->o[9] && v->o[14] == v->o[10])
        return;
    v->o[15] = key;
    c->ex[8] = c->freq;
    c->ex[9] = c->e[1];
    c->ex[22] = c->e[3];
    v->kp_w = c->ex[12];
    for (k = 0; k < 3; k++)
        v->o[12 + k] = v->o[8 + k];
    tt_iv(ch, (int)(v->pitch + 0.5f), base);
    for (k = 0; k < 4; k++) {
        int iv = (int)((float)base[(k + rot) & 3] * sp);   /* (Chordism's: scaled, then whole semitones) */
        float hz = c->freq * fm_exp2f(((float)iv + (float)k * c->e[3] * 0.5f) * (1.0f / 12.0f));
        float lv = 0.1f * ((float)TT_LEVEL[ml][k] + ((float)TT_LEVEL[ml < 15 ? ml + 1 : 15][k] - (float)TT_LEVEL[ml][k]) * mf);
        float pn = 0.1f * ((float)TT_PAN[pl][k] + ((float)TT_PAN[pl < 15 ? pl + 1 : 15][k] - (float)TT_PAN[pl][k]) * pf);
        float g = 0.35f * (1.0f + (lv - 1.0f) * ma), p = fm_clampf(0.5f + ((float)k / 3.0f - 0.5f) * w + pn * 0.5f, 0.0f, 1.0f);
        c->ex[k] = fm_minf(hz * INV_SR, 0.45f);
        c->ex[14 + k] = g * fm_sqrtf(1.0f - p);
        c->ex[18 + k] = g * fm_sqrtf(p);
    }
}
static const float TT_INV[9] = {0.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 0.2f, 1.0f / 6.0f, 1.0f / 7.0f, 0.125f};
SY_INLINE float tt_osc(const int w, float ph, float dt, float idt, float sh)   /* Chordism's osc_sample, on synth.c's
                                                  * blep (idt: 1 / dt, the voice's; sh a pulse's width: tt_run) */
{
    switch (w) {
    case TW_SINE: {
        float x = (1.0f + sh * 5.0f) * fm_sin_turns(ph);
        for (int i = 0; i < 8 && (x > 1.0f || x < -1.0f); i++)   /* (folded back inside +-1) */
            x = x > 1.0f ? 2.0f - x : -2.0f - x;
        return x;
    }
    case TW_TRI: {
        float pk = fm_maxf(0.5f * (1.0f - sh), 1e-4f);
        return ph < pk ? ph / pk * 2.0f - 1.0f : 1.0f - (ph - pk) / (1.0f - pk) * 2.0f;
    }
    case TW_SAW: {
        float s = 2.0f * ph - 1.0f - blep(ph, dt, idt), p2 = ph * 2.0f;
        p2 -= p2 >= 1.0f ? 1.0f : 0.0f;
        return s + sh * (2.0f * p2 - 1.0f - blep(p2, 2.0f * dt, 0.5f * idt) - s);
    }
    case TW_PULSE: {
        float t2 = ph + 1.0f - sh;
        t2 -= t2 >= 1.0f ? 1.0f : 0.0f;
        return (ph < sh ? 1.0f : -1.0f) + blep(ph, dt, idt) - blep(t2, dt, idt);
    }
    case TW_WT: {                                /* the partials by sin(h t) = 2 cos t sin((h-1) t) - sin((h-2) t) */
        float s1 = fm_sin_turns(ph), s = s1, c2 = 2.0f * fm_sin_turns(ph + 0.25f), a = 0.0f, b = s1;
        const int n = 1 + (int)(sh * 7.0f);
#pragma GCC unroll 8
        for (int h = 2; h <= 8; h++) {           /* (unrolled: the voice's n is met on the way) */
            float x;
            if (h > n)
                break;
            x = c2 * b - a;
            a = b;
            b = x;
            s += x * TT_INV[h];
        }
        return s * 0.5f;
    }
    default:
        return 0.0f;
    }
}
#define TT_PUT(s)                                                                             \
    do {                                                                                      \
        *xl++ += (s) * gl;                                                                    \
        *xr++ += (s) * gr;                                                                    \
    } while (0)
/* a voice of the chord while it is made: where its sound is added (a piece's first sample), its step and 1 / it, its gains,
 * its shape (a pulse's width), the FM (fm of m0, voice 1's) */
typedef struct {
    float *xl, *xr;
    const float *m0;
    float dt, idt, gl, gr, a, fm;
} tt_v_t;
/* its samples at .. at + n - 1, the wave w, every one by tt_osc, whatever edge is there; the phase after them */
static __attribute__((noinline)) float tt_full(const tt_v_t *t, int w, float ph, int at, int n)
{
    const float dt = t->dt, idt = t->idt, gl = t->gl, gr = t->gr, a = t->a, fm = t->fm;
    const float *m0 = t->m0 + at;
    float *xl = t->xl + at, *xr = t->xr + at;
#define TT_LOOP(w)                                                                            \
    case w:                                                                                   \
        for (; n > 0; n--) {                                                                  \
            float pu = ph + *m0++ * fm, s;                                                    \
            pu -= fm_floorf(pu);         /* (without FM: ph as it is) */                      \
            ph = step1s(ph, dt);                                                              \
            s = tt_osc(w, pu, dt, idt, a);                                                    \
            TT_PUT(s);                                                                        \
        }                                                                                     \
        break
    switch (w) {                                 /* (a loop for each: the choice made once) */
    TT_LOOP(TW_SINE);
    TT_LOOP(TW_TRI);
    TT_LOOP(TW_SAW);
    TT_LOOP(TW_PULSE);
    TT_LOOP(TW_WT);
    }
    return ph;
}
/* a saw's or a pulse's m samples, its shape sh[0] for the first q, then the next for each sub-block. Its edges (the jumps,
 * which the PolyBLEP rounds a sample to either side: at 0, and at h) are few: a run of samples clear of them needs no residual
 * and no wrap (as knit's: knit_osc_seg), and beside an edge every sample takes the full path. The same samples: a residual of
 * 0 changes nothing, and a run begins more than a step past an edge and ends two short of the next, so that no rounding puts
 * an edge's sample in it */
static __attribute__((noinline)) float tt_edged(tt_v_t *t, int w, float ph, const float *sh, int q, int m)
{
    const float dt = t->dt, gl = t->gl, gr = t->gr;
    float *xl = t->xl, *xr = t->xr, a = 0.0f, h = 0.5f;
    int at = 0, end = 0;
    while (at < m) {
        int n, k, lo;
        float since;
        if (at == end) {                         /* (the next shape) */
            end = end ? end + SUB : q;
            end = end > m ? m : end;
            t->a = a = *sh++;
            if (w == TW_PULSE)
                h = a;
        }
        lo = ph < h;
        since = lo ? ph : ph - h;                /* (the last edge) */
        n = (int)(((lo ? h : 1.0f - h) - dt - since) * t->idt);
        n = n > end - at ? end - at : n;
        n = n < 0 || since < 1.0625f * dt ? 0 : n;
        at += n;
        if (w == TW_PULSE) {                     /* (flat between its edges) */
            const float s = lo ? 1.0f : -1.0f, l = s * gl, r = s * gr;
            for (k = n; k > 0; k--) {
                ph += dt;
                *xl++ += l;
                *xr++ += r;
            }
        } else {                                 /* (the saw, and toward it an octave up: 2 (2 ph) - 1, and past the half
                                                  * 2 (2 ph - 1) - 1, 2 ph - 1 exact there: 4 ph - 1 and 4 ph - 3, rounded once) */
            const float o = lo ? 1.0f : 3.0f;
            SY_UNROLL4
            for (k = n; k > 0; k--) {
                float p2 = ph + ph, s = p2 - 1.0f;
                s += a * (p2 + p2 - o - s);
                ph += dt;
                TT_PUT(s);
            }
        }
        n = n > 0 ? 3 : 1;                       /* (from a run's end to past its edge) */
        n = n > end - at ? end - at : n;
        if (n > 0)
            ph = tt_full(t, w, ph, at, n);
        at += n;
        xl += n;
        xr += n;
    }
    return ph;
}
/* what a wave's function takes for the shape sh */
static inline float tt_shape(int w, float sh)
{
    return w == TW_SQUARE ? 0.05f + sh * 0.9f : w == TW_PULSE ? 0.02f + sh * 0.28f : sh;
}
/* voice k's shape at the sway sw: a quarter cycle on from the voice before */
static inline float tt_sway(const cfg_t *c, int k, float sw)
{
    float ph = sw + 0.25f * (float)k, tri = 4.0f * fm_fabsf(ph - fm_floorf(ph + 0.5f)) - 1.0f;
    return fm_clampf(c->ex[5] + c->ex[7] * tri, 0.0f, 1.0f);
}
static __attribute__((noinline)) void tt_run(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const uint8_t *ws = TT_WAVES[(int)c->ex[4]];
    const int still = c->ex[7] == 0.0f;
    const float fm = c->ex[6] * 0.5f;
    float m0[SY_CHUNK], sw[SY_CHUNK / SUB + 1], sh[SY_CHUNK / SUB + 1];
    tt_v_t t;
    int at, n, j, i, k, subs, q = SUB - (v->pos & (SUB - 1));   /* (q: the first sub-block's samples, then SUB a sub-block) */
    q = q > m ? m : q;
    for (i = 0; i < m; i++)
        xl[i] = 0.0f;
    for (i = 0; i < m; i++)
        xr[i] = 0.0f;
    for (at = j = 0, n = q; at < m; at += n, n = m - at < SUB ? m - at : SUB) {
        sw[j++] = v->o[4];
        v->o[4] = wrap1(v->o[4] + 0.4f * INV_SR * (float)n);
    }
    subs = still ? 1 : j;
    q = still ? m : q;
    t.xl = xl;
    t.xr = xr;
    for (k = 0; k < 4; k++) {                    /* (a voice at a time: its state in registers) */
        const int first = !k && fm > 0.0f;       /* (the FM: voice 1 alone, then at its place) */
        const int w = ws[k] == TW_SQUARE ? TW_PULSE : ws[k];   /* (a square is a pulse of its width) */
        float ph = v->o[k];
        if (w == TW_OFF)
            continue;
        t.dt = c->ex[k];
        t.idt = 1.0f / t.dt;
        t.gl = first ? 1.0f : c->ex[14 + k];
        t.gr = first ? 0.0f : c->ex[18 + k];
        t.fm = k ? fm : 0.0f;
        t.m0 = t.fm > 0.0f ? m0 : xl;            /* (without FM: any numbers, times 0) */
        for (j = 0; j < subs; j++)               /* its shape sways a step with each sub-block; without, the whole call at once */
            sh[j] = tt_shape(ws[k], tt_sway(c, k, sw[j]));
        if (t.fm > 0.0f || (w != TW_SAW && w != TW_PULSE))
            for (at = j = 0, n = q; at < m; at += n, n = m - at < SUB ? m - at : SUB) {
                t.a = sh[j++];
                ph = tt_full(&t, w, ph, at, n);
            }
        else
            ph = tt_edged(&t, w, ph, sh, q, m);
        v->o[k] = ph;
        for (i = 0; first && i < m; i++) {
            const float s = xl[i];
            m0[i] = s;
            xl[i] = s * c->ex[14] + 0.0f;        /* (+ 0: a sum begun at 0 is never -0) */
            xr[i] = s * c->ex[18] + 0.0f;
        }
    }
}

/* sample: a sample of the bank (dsp/sample.h) at the note's pitch; its root note plays it at its own rate
 * (sm->rate: the factory's 22.05 kHz, half a sample a frame), linearly interpolated. start: where in it
 * (0..99 %); length: how much of the rest (127 = to its end): the region. Modes: one-shot (the region once; then the voice ends), loop
 * (from the region's start, round its loop: the sample's own loop if it lies inside the region, else the
 * region), reverse (the region once, backwards), pingpong (into the loop, then forth and back across it).
 * o[0] the position (a whole sample: exact in a float), o[1] its fraction, o[2] the direction (+-1), o[3]
 * 1 = done, o[4] 1 = started; the block being read is decoded in v->sc. */
static void smp_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    int idx = (int)fm_clampf(fm_floorf(c->ek[0] + 0.5f), 0.0f, (float)(smp_slots() - 1));
    const smp_t *sm = smp_get(idx);
    float n, s0, s1, ls, le;
    c->stereo = 0;
    c->ex[6] = (float)idx;
    c->ex[7] = fm_clampf(fm_floorf(c->ek[3] + 0.5f), 0.0f, (float)(NSM - 1));
    if (!sm) {
        c->ex[0] = 0.0f;
        return;
    }
#if FM1B_SD
    if (SMP_CARD(sm)) {                          /* a card sample: its own channels (smp_card_run, smp_card_back) */
        c->stereo = ((const cs_ent_t *)(const void *)sm->adp2)->src.ch == 2;
    }
#endif
    n = (float)sm->n;
    s0 = fm_floorf(fm_minf(c->e[1], 0.99f) * n);
    s1 = fm_minf(s0 + fm_maxf(fm_floorf(c->e[2] * (n - s0) + 0.5f), 32.0f), n);
    ls = s0;
    le = s1;
    if (sm->le > sm->ls && (float)sm->ls >= s0 && (float)sm->le <= s1) {
        ls = (float)sm->ls;
        le = (float)sm->le;
    }
    if (c->ex[8] > 0.0f || c->ex[9] > 0.0f) {    /* the loop page: its start in the region, its length (0: as above) */
        ls = fm_floorf(s0 + (s1 - s0 - 32.0f) * c->ex[8] * (1.0f / 127.0f));
        if (c->ex[9] > 0.0f)
            le = fm_minf(ls + fm_maxf(fm_floorf((s1 - ls) * c->ex[9] * (1.0f / 127.0f)), 32.0f), s1);
        else if (!(sm->le > sm->ls && (float)sm->ls >= ls && (float)sm->le <= s1))
            le = s1;
        if (le < ls + 32.0f)
            le = fm_minf(ls + 32.0f, s1);
    }
    /* the rate: the note over the root, times the sample's rate over ours (at most 3 octaves above its own) */
    c->ex[0] = fm_minf(c->freq / (440.0f * fm_exp2f(((float)sm->root - 69.0f) * (1.0f / 12.0f))) *
                       ((float)sm->rate / SY_SR), 8.0f);
    c->ex[1] = s0;
    c->ex[2] = s1;
    c->ex[3] = ls;
    c->ex[4] = le;
    /* (smp_on) from where a call may come near what is next: a one-shot's fade, a turn, a loop's crossfade (at any rate,
     * SMP_XF_S is 525 samples at most) */
    c->ex[20] = (c->ex[7] == (float)SM_ONESHOT ? s1 : c->ex[7] == (float)SM_LOOP ? le - 525.0f :
                 c->ex[7] == (float)SM_PINGPONG ? le : 0.0f) - c->ex[0] * 66.0f - 68.0f;
    c->ex[21] = n;
}
#define SMP_FADE 64.0f                           /* a one-shot's fade at its region's end: samples of it (~3 ms) */
#define SMP_SWITCH 64.0f                         /* a mono retrigger's fade of the sound playing (1.5 ms; slice's SL_SWITCH) */
#define SMP_XF_S 0.008f                          /* a loop's crossfade: seconds of the sample (at most a quarter of the loop) */
/* the loop's crossfade (forward loop mode): from xf source samples before the loop's end, the end fades out while the
 * loop's start fades in (read at the same distance into it, a second cache: smp_xc), then the voice goes on from there.
 * o[7] the cache + 1 while crossing (0 none), o[8] / o[9] the start's read position and fraction. Returns the
 * frames written into out (up to m), the crossing done when it reaches the loop's end */
static void smp_xf_free(voice_t *v)             /* the voice's crossing given up: its cache free */
{
    for (int x = 0; x < SMP_NXF; x++)
        if (smp_xo[x] == v->vi)
            smp_xo[x] = NVOICE;
    v->o[7] = 0.0f;
}
static int smp_xfade(voice_t *v, const smp_t *sm, int32_t *pos, float *fr, float inc, int32_t ls, int32_t le,
                     int32_t xf, float *out, int m)
{
    float tb[SUB * 4], p0 = (float)*pos + *fr;
    int32_t pb = (int32_t)v->o[8];
    float fb = v->o[9];
    int k, j, n = m > SUB * 4 ? SUB * 4 : m;
    smp_cache_t *xc = &smp_xc[(int)v->o[7] - 1];
    k = smp_play(&smp_vc[v->vi % NVOICE], sm, pos, fr, inc, 1, ls, le, out, n);
    for (j = smp_play(xc, sm, &pb, &fb, inc, 1, ls, le, tb, k); j < k; j++)
        tb[j] = 0.0f;                            /* (the start's side ended first: silence, not the stack's leftovers) */
    for (j = 0; j < k; j++) {                    /* (equal power: the two halves of a loop are not alike) */
        float t = fm_clampf((p0 + (float)j * inc - (float)(le - xf)) / (float)xf, 0.0f, 1.0f);
        out[j] = out[j] * fm_sin_turns(0.25f - t * 0.25f) + tb[j] * fm_sin_turns(t * 0.25f);
    }
    if (k < n || *pos >= le) {                   /* the end reached: on from the start's side, the cache free */
        *pos = pb;
        *fr = fb;
        smp_xf_free(v);
    } else {
        v->o[8] = (float)pb;
        v->o[9] = fb;
    }
    return k;
}
#if FM1B_SD
/* a card sample (sample.h SMP_CARD): its start from flash, the rest from the card through the voice's stream
 * (dsp/cstream.h), forward only: one-shot and reverse play the region once, loop and pingpong go round the loop (no
 * crossfade). A retrigger starts again at once. The stream's ring, from the pool, comes at the next block
 * (synth_cs_rings): the start plays meanwhile. o[0] the way's frame (its bits: a loop's way runs past a float's
 * whole numbers), o[1] its fraction, o[3] 1 = done, o[4] 1 = started */
cs_stream_t smp_cs[NCS];                         /* (the voices', then the kits': synth.h) */
volatile uint32_t cs_play_t, cs_play_n;          /* (measuring: cs_play's ticks and frames, SMP_CSTAT) */
static int8_t cs_at[NCS] = {[0 ... NCS - 1] = -1};
static uint8_t cs_nb[NCS];                       /* each ring's blocks */
uint8_t cs_kit_live[CS_NKIT];
#ifndef CS_RING_DD4
#define CS_RING_DD4 5                            /* a DD4 ring's blocks: 10 KB, 19 sectors (8512 stereo frames, 193 ms:
                                                  * past a main-loop pass under a heavy render, ~130 ms; 3 till 2026-12-09,
                                                  * 112 ms, ran dry; 6 left room for six card voices, not seven: cap.xy) */
#endif
#ifndef CS_RING_MS
#define CS_RING_MS 190u                          /* a DD4 ring holds this much of its note at the note's speed: a stereo
                                                  * one's 5 blocks at 1x (193 ms) never ran dry, 3 (112 ms) did, at 10 MHz
                                                  * (2026-12-09); a mono one then takes 3, not 5 (2026-12-10) */
#endif
/* a DD4 ring's blocks for a note at speed (its frames a second over CS_SR): the fewest that hold CS_RING_MS of it, 2
 * to 8 (CS_RING_DD4 fixed, when a build sets it: a measuring one's) */
static int cs_ring_dd4(const cs_src_t *sr, float speed)
{
#ifdef CS_RING_DD4_FIXED
    (void)sr, (void)speed;
    return CS_RING_DD4;
#else
    const float need = (float)CS_RING_MS * 0.001f * CS_SR * (speed < 1.0f ? 1.0f : speed);
    for (int nb = 2; nb < 8; nb++)
        if ((float)cs_cap_of(sr, (uint32_t)nb * EFX_INS_N * 2u) * (float)sr->fps >= need)
            return nb;
    return 8;
#endif
}
static efx_mask_t cs_held;                       /* the rings' blocks */
#define CS_RING_NB 4                             /* a ring's blocks: 8 KB (2048 stereo frames, 46 ms; 4096 mono, 93 ms) */
#define CS_RING_ST 8                             /* a stereo 16-bit (or wider) file's: 16 KB, 93 ms like a mono one's (a screen
                                                  * frame holds the card off for up to 35 ms); 4 when the
                                                  * pool has no room for 8 */
#ifndef CS_RING_TL
#define CS_RING_TL 8                             /* tulle's: 16 KB (DD4: 31 sectors, 0.31 s of stereo, 0.63 s of mono;
                                                  * 16-bit: 93 ms of stereo) */
#endif
static inline uint32_t f2u(float f) { uint32_t u; __builtin_memcpy(&u, &f, 4); return u; }
static inline float u2f(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }
static __attribute__((noinline)) void smp_card_run(voice_t *v, const cs_ent_t *e, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    cs_stream_t *st = &smp_cs[v->vi % NVOICE];
    const int mode = (int)c->ex[7], loop = mode == SM_LOOP || mode == SM_PINGPONG;
    const uint32_t s0 = (uint32_t)c->ex[1], s1 = (uint32_t)c->ex[2];
    uint32_t pos = f2u(v->o[0]);
    float fr = v->o[1];
    int i = 0;
    /* the file, or its copy at half (lv 1) or a quarter (lv 2) of its rate for a note two or four times as fast
     * (docs/card/MIPS.md): chosen at the note's start, kept to its end (o[12]); positions in that copy's frames */
    const cs_mips_t *mp = (const cs_mips_t *)smp_card_mips_of(e->slot);
    if (mp && mp->hseq != e->seq)
        mp = 0;
    if (v->o[3] < 0.5f && (v->o[4] < 0.5f || v->o[5] > 0.5f)) {   /* the note's start (a retrigger too) */
        /* (the copies are 16-bit: for a packed file the half one reads twice the file's bytes a second, never taken;
         * the quarter one about the same, and its start in flash covers four times as long: taken from 2.83 times up,
         * where its highs land past ~15.6 kHz. Three notes at 3x ran the card dry on the half one, 2026-12-09) */
        const int lv0 = !mp ? 0 : e->src.fmt == CS_DD4 ? (c->ex[0] >= 2.828f ? 2 : 0)
                                                       : (c->ex[0] >= 4.0f ? 2 : c->ex[0] >= 2.0f ? 1 : 0);
        const cs_src_t *src0 = lv0 ? &mp->src[lv0 - 1] : &e->src;
        v->o[4] = 1.0f;
        v->o[5] = v->o[6] = 0.0f;
        v->o[12] = (float)lv0;
        v->o[14] = 0.0f;
        cs_start(st, src0, lv0 ? cs_mips_head(mp, lv0 - 1) : cs_ent_head(e), lv0 ? 0u : cs_ent_h0(e),
                 lv0 ? mp->head_n[lv0 - 1] : e->head_n,
                 s0 >> lv0, s1 >> lv0, loop ? (uint32_t)c->ex[3] >> lv0 : 0u, loop ? (uint32_t)c->ex[4] >> lv0 : 0u);
        {
            uint8_t *const rg = (uint8_t *)st->ring;   /* (once: the main loop may hand one out meanwhile) */
            const uint32_t cp = rg ? cs_cap_of(src0, (uint32_t)cs_nb[v->vi % NVOICE] * EFX_INS_N * 2u) : 0u;
            st->cap = cp;
            if (src0->fmt == CS_DD4 && rg && CS_TILES_OK(cp))
                ((cs_tiles_t *)(void *)(rg + cp * 512u))->b.gen = st->gen - 1u;   /* (the ring's block: none yet) */
        }
        pos = s0 >> lv0;
        fr = 0.0f;
    }
    v->o[14] = st->cap ? 0.0f : v->o[14] + 1.0f;   /* (render calls since the note began without a ring) */
    if (!st->cap && st->src && v->o[3] < 0.5f && v->pend_note < CHOKE_CARD && !v->steal_phase && v->o[14] > 16.0f &&
        pos + 512u >= st->h0 + st->head_n) {     /* (no ring a while after its start (rings come a block or two
                                                  * late), its start in flash nearly played: the card has no room for
                                                  * it, so it fades out, not a held value, a buzz, until a ring comes,
                                                  * 2026-12-10) */
        v->held = 0;
        v->amp.stage = ENV_RELEASE;
        v->pend_note = CHOKE;
        SY_CUT(SC_CARD, 1);
    }
    const int lv = (int)v->o[12];
    const cs_src_t *src = lv && mp ? &mp->src[lv - 1] : lv ? 0 : &e->src;
    const float inc = c->ex[0] * (lv == 2 ? 0.25f : lv ? 0.5f : 1.0f);
    if (v->o[3] < 0.5f && src && st->src == src) {
        const uint32_t end = cs_way_end(st);
        const float p0 = (float)(end - pos) - fr;   /* (one-shot: the frames left, for the fade) */
        {
            const uint32_t t0 = synth_clock ? synth_clock() : 0u;   /* (cs_play_t: its time, measuring) */
            i = cs_play(st, &pos, &fr, inc, xl, c->stereo ? xr : 0, m, 0);
            if (synth_clock) {
                cs_play_t += synth_clock() - t0;
                cs_play_n += (uint32_t)i;
            }
        }
        if (end != 0xFFFFFFFFu && p0 - inc * (float)i < SMP_FADE)   /* the region's last frames fade out */
            for (int j = 0; j < i; j++) {
                const float rem = p0 - inc * (float)j, g = fm_clampf(rem * (1.0f / SMP_FADE), 0.0f, 1.0f);
                xl[j] *= g;
                if (c->stereo)
                    xr[j] *= g;
            }
    }
    if (i < m) {                                 /* the region played (or the slot changed under it): the voice free */
        for (int j = i; j < m; j++) {
            xl[j] = 0.0f;
            if (c->stereo)
                xr[j] = 0.0f;
        }
        cs_stop(st);
        v->o[3] = 1.0f;
        v->amp.stage = ENV_OFF;
        v->amp.level = 0.0f;
    }
    v->o[0] = u2f(pos);
    v->o[1] = fr;
}
/* multi (synth.h EG_MULTI): the regions and instruments, the main loop's (app/lmulti.c) under plat_lock */
ms_reg_t synth_ms[MS_NREG];
ms_inst_t synth_ms_inst[MS_NINST];
/* the region instrument `in` plays for key and vel (rel: a release region, at the key's release; turn: the round
 * robins' turn): the one they fall in, else the nearest by key, then by velocity (a loaded one before one still
 * loading; the turn's before another round robin); -1 none */
static int ms_pick(int in, int key, int vel, int rel, uint32_t turn)
{
    int best = -1;
    uint32_t bd = 0xFFFFFFFFu;
    for (int r = 0; r < MS_NREG; r++) {
        const ms_reg_t *g = &synth_ms[r];
        if (g->inst != in || g->rel != rel)
            continue;
        const int dk = key < g->lokey ? g->lokey - key : key > g->hikey ? key - g->hikey : 0,
                  dv = vel < g->lovel ? g->lovel - vel : vel > g->hivel ? vel - g->hivel : 0;
        const int rr = g->seq_len > 1 && g->seq_pos != turn % g->seq_len + 1u;
        if (rel && dk)                           /* (a release region: its own keys only) */
            continue;
        const uint32_t d = (g->e ? 0u : 1u << 20) + (rr ? 1u << 19 : 0u) + (uint32_t)dk * 256u + (uint32_t)dv;
        if (d < bd) {
            bd = d;
            best = r;
        }
    }
    return best;
}
/* the note's region chosen at its start (o[13]: it + 1, 0 not yet), then as the sample engine's card samples: ex[0] the
 * rate, ex[1] / ex[2] the whole file, ex[3] / ex[4] its loop, ex[7] the mode; ex[10] its gain */
/* instrument in has a release region for key (loaded) */
static int ms_has_rel(int in, int key)
{
    for (int r = 0; r < MS_NREG; r++) {
        const ms_reg_t *g = &synth_ms[r];
        if (g->inst == in && g->rel && g->e && key >= g->lokey && key <= g->hikey)
            return 1;
    }
    return 0;
}
static void ms_prep(voice_t *v)
{
    cfg_t *c = &v->c;
    const int in = (int)(c->ek[0] + 0.5f);
    int r = (int)v->o[13] - 1;
    c->stereo = 0;
    c->ex[0] = 0.0f;
    if (in < 1 || in > MS_NINST)
        return;
    if (r < 0) {
        const int vel = c->ek[1] >= 0.5f ? (int)(c->ek[1] + 0.5f) : (int)(v->vel * 127.0f + 0.5f);
        const int rel = (v->tag & MS_REL_TAG) != 0;
        r = ms_pick(in, v->note, vel, rel, rel ? 0u : synth_ms_inst[in - 1].rr++);
        v->o[13] = (float)(r + 1);
        if (r < 0)
            return;
    }
    const ms_reg_t *g = &synth_ms[r];
    const cs_ent_t *e = (const cs_ent_t *)g->e;
    if (!e || g->inst != in)
        return;
    const ms_inst_t *im = &synth_ms_inst[in - 1];
    const float mod = c->e[3], n = (float)e->src.frames,
                cents = (float)g->cents + (c->ek[2] - 64.0f) + (float)im->cc1_pitch * mod;
    float ls = 0.0f, le = 0.0f;
    int loop = 0;
    c->stereo = e->src.ch == 2;
    c->ex[0] = fm_minf(c->freq / (440.0f * fm_exp2f(((float)g->root - 69.0f + cents * 0.01f) * (1.0f / 12.0f))) *
                       ((float)e->src.rate / SY_SR), 8.0f);
    if (g->le != 0xFFFFFFFFu && g->le > g->ls) {     /* (the .sfz's loop: its end inclusive) */
        ls = (float)g->ls;
        le = fm_minf((float)g->le + 1.0f, n);
    } else if (e->src.le != CS_NO_LOOP && e->src.le > e->src.ls) {
        ls = (float)e->src.ls;
        le = (float)e->src.le;
    }
    if (le > ls + 32.0f && !g->rel)              /* (a release region plays once, to its end) */
        loop = g->loop == SFZ_LOOP_FILE || g->loop == SFZ_LOOP_CONT || g->loop == SFZ_LOOP_SUSTAIN;
    c->ex[1] = (float)(g->offs < e->src.frames ? g->offs : 0u);   /* (its offset: its start in flash begins there) */
    c->ex[2] = n;
    c->ex[3] = loop ? ls : 0.0f;
    c->ex[4] = loop ? le : n;
    c->ex[7] = (float)(loop ? SM_LOOP : SM_ONESHOT);
    c->ex[11] = loop && g->loop == SFZ_LOOP_SUSTAIN ? 1.0f : 0.0f;   /* (a sustain loop: left when the key is) */
    c->ex[10] = fm_exp2f((float)g->vol * 0.16609640474f) *
                fm_clampf(((float)im->amp + (float)im->cc1_amp * mod) * 0.01f, 0.0f, 4.0f);
    {   /* amp_veltrack: the voice's own velocity curve (0.25 + 0.75 vel^2, voice_chunk) as far as the file wants it */
        const float vg = 0.25f + 0.75f * v->vel * v->vel, t = fm_clampf((float)im->veltrack * 0.01f, 0.0f, 1.0f);
        c->ex[10] *= (1.0f - t + t * vg) / vg;
    }
}
static __attribute__((noinline)) void ms_run(voice_t *v, float *xl, float *xr, int m)
{
    const int r = (int)v->o[13] - 1;
    const cs_ent_t *e = r >= 0 && r < MS_NREG ? (const cs_ent_t *)synth_ms[r].e : 0;
    const float g = v->c.ex[10];
    if (!e || v->c.ex[0] <= 0.0f) {              /* (no region, or not loaded yet: the note silent) */
        cs_stream_t *st = &smp_cs[v->vi % NVOICE];
        for (int j = 0; j < m; j++)
            xl[j] = xr[j] = 0.0f;
        if (st->src)
            cs_stop(st);
        v->o[3] = 1.0f;
        v->amp.stage = ENV_OFF;
        v->amp.level = 0.0f;
        return;
    }
    if (v->c.ex[11] > 0.5f && v->amp.stage == ENV_RELEASE && v->o[3] < 0.5f) {   /* (let go: the rest of the file
                                                  * after the loop, from the end of a pass) */
        cs_stream_t *st = &smp_cs[v->vi % NVOICE];
        if (st->src && !st->lx)
            cs_loop_exit(st, f2u(v->o[0]));
    }
    smp_card_run(v, e, xl, xr, m);
    for (int j = 0; j < m; j++)
        xl[j] *= g;
    if (v->c.stereo)
        for (int j = 0; j < m; j++)
            xr[j] *= g;
}
static void cs_ring_steal(synth_t *s, int i, int why);
volatile float synth_card_budget = CS_CARD_BUDGET;
#ifndef CS_DD4_COST
#define CS_DD4_COST 1.0f                         /* a DD4 note's share of the budget beside a 16-bit one's. Its sector
                                                  * holds 3.5 times the frames, but 0.4 let 2.6 times the data through
                                                  * on the user's FM-1 (a song, 3 min) and ran 140k frames dry: the
                                                  * budget stands for what the pump delivers between the main loop's
                                                  * other work, not the card's speed (2026-12-11) */
#endif
/* a card note's load on the budget: its channels times its speed past 1.3, a DD4 one's at CS_DD4_COST */
static inline float cs_cost(const cs_src_t *sr, float speed)
{
    return (float)sr->ch * (speed < 1.3f ? 1.0f : speed) * (sr->fmt == CS_DD4 ? CS_DD4_COST : 1.0f);
}
/* (the main loop: the Voices page) the card's load now, in channels as the budget counts them (CS_CARD_BUDGET) */
float synth_card_load(void)
{
    float load = 0.0f;
    for (int j = 0; j < NCS; j++) {
        const cs_src_t *const sj = smp_cs[j].src;   /* (once: the render may stop it meanwhile) */
        if (cs_at[j] < 0 || !sj)
            continue;
        const float fj = smp_cs[j].scat ? 1.0f : smp_cs[j].fps * (1.0f / CS_SR);
        load += cs_cost(sj, fj);
    }
    return load;
}
/* (the render, before the voices) a ring for each card voice sounding without one, from the pool's blocks no one
 * holds; a ring given back when its voice is done. No room: the oldest card voice holding one is choked (cs_ring_steal)
 * and its ring goes to the voice at a later block, which plays its start meanwhile; a kit's stream waits (it has no
 * voice to steal for it) */
/* the card voices that may stream at once, in channels: 14, seven stereo or fourteen mono (the user's FM-1 and card,
 * 10 MHz: seven stereo voices clean, eight dry all at once, 2026-12-07). Past it a card voice is cut short (the quietest
 * fading one first, else the oldest) rather than every one running dry */
#ifndef CS_CARD_BUDGET
#define CS_CARD_BUDGET 14
#endif
/* 1: st has no source now, or is a scattered stream on a sample kept whole (from flash, no ring); its source read
 * once (the render may stop it meanwhile) */
static int cs_whole_scat(const cs_stream_t *st)
{
    const cs_src_t *const s = st->src;
    return !s || (st->h0 == 0u && st->head_n >= s->frames);   /* (any note on a sample kept whole in flash: it
                                                  * never reads the card; a ring each took the pool from the sixth
                                                  * note on, 2026-12-10) */
}
static void cs_rings(synth_t *s, int late);
/* The pump's read buffer while the card is the USB drive (synth_cs_big, app.c): 4 blocks of the pool, 8 KB, 16
 * sectors a read, taken once there is room and given back when the drive is no longer the card. On the m-card the
 * pump keeps its own 4 sectors (16 tried 2026-12-09: one stream's long read kept the others waiting, dry). On the
 * drive each command costs ~1.3 ms before its first packet, and its packets came at ~2 ticks each in reads of 4
 * sectors at six places (2026-12-12) */
volatile uint8_t synth_cs_big;
#define CS_GIVEN 0x4000                          /* (big_at: given back, the pump perhaps still reading into it) */
void synth_cs_rings(synth_t *s)
{
    static int16_t big_at = -1;                  /* the buffer's first block (| CS_GIVEN), -1 none */
    const int at = big_at & ~CS_GIVEN;
    uint8_t *const buf = big_at < 0 ? 0 : (uint8_t *)(void *)efx_pool[at];
    const uint32_t n = 4u * EFX_INS_N * 2u / 512u;
    if (synth_cs_big && big_at < 0) {
        efx_mask_t m = cs_held;
        for (int w = 0; w < EFX_NW; w++)
            m.w[w] |= efx_send_used.w[w];
        synth_slots_mark(s, &m, -1);
        const int k = efx_fit(&m, 4);
        if (k >= 0) {
            efx_mark(&cs_held, k, 4);
            big_at = (int16_t)k;
            cs_bounce((uint8_t *)(void *)efx_pool[k], n);
        }
    } else if (synth_cs_big) {                   /* (posted again until the pump has it: the pump's take and a post
                                                  * at the same moment can lose the post) */
        big_at = (int16_t)at;
        if (!cs_bounce_held(buf))
            cs_bounce(buf, n);
    } else if (big_at >= 0) {
        if (!(big_at & CS_GIVEN) || cs_bounce_held(buf)) {
            cs_bounce(0, 0);
            big_at |= CS_GIVEN;
        } else {
            for (int k = at; k < at + 4; k++)
                cs_held.w[k / 32] &= ~(1u << (k % 32));
            big_at = -1;
        }
    }
    cs_rings(s, 0);
}
void synth_cs_rings_new(synth_t *s) { cs_rings(s, 1); }
/* late: after the voices, rings for the voices begun this block only (nothing given back, the kits' left to the next
 * block's pass: their "played since the last block" is read and cleared once a block) */
static void cs_rings(synth_t *s, int late)
{
    for (int i = 0; i < (late ? NVOICE : NCS); i++) {
        voice_t *v = i < NVOICE ? &s->v[i] : 0;
        cs_stream_t *st = &smp_cs[i];
        int want;
        if (v) {
            want = st->src && (v->engine == EG_SAMPLE || v->engine == EG_SLICE || v->engine == EG_TULLE ||
                               v->engine == EG_MULTI) &&
                   (v->amp.stage != ENV_OFF || v->steal_phase != 0);
            if (!want && st->src && st->scat)    /* (a tulle note's cache kept while another note's grains read it:
                                                  * let go, they were cut, a click, 2026-12-08) */
                want = tl_reading(i);
        }
        else {                                   /* (a kit's: while a voice played from it since the last block) */
            want = st->src && cs_kit_live[i - NVOICE];
            cs_kit_live[i - NVOICE] = 0;
        }
        if (late && !want)
            continue;
        if (!want && st->src)
            cs_stop(st);
        if (!want && cs_at[i] >= 0) {
            st->cap = 0;
            st->ring = 0;
            for (int b = 0; b < cs_nb[i]; b++) {
                const int k = cs_at[i] + b;
                cs_held.w[k / 32] &= ~(1u << (k % 32));
            }
            cs_at[i] = -1;
        } else if (want && cs_at[i] < 0 && !cs_whole_scat(st)) {   /* (a
                                                  * scattered stream on a sample kept whole: from flash, no ring) */
            const cs_src_t *const sr = st->src;  /* (once: the render, on either core, may stop it meanwhile: src 0,
                                                  * read again, the null page, 2026-12-09) */
            if (!sr)
                continue;
            efx_mask_t m = cs_held;
            /* (each voice counted by what it reads: its channels times its speed past 1.3; a stereo note at 3x reads
             * as six channels: three such on a long file ran the card dry, 2026-12-09) */
            const float f0 = v && (v->engine == EG_SAMPLE || v->engine == EG_SLICE ||
                                  v->engine == EG_MULTI) ? v->c.ex[0] : 1.0f;
            int k;
            float load = cs_cost(sr, f0);        /* (up to 1.3 times counted as one) */
            for (int j = 0; j < NCS; j++) {      /* the card's budget: what the voices holding rings read (not one
                                                  * done or being cut short: its ring is on its way, 2026-12-07) */
                const voice_t *o = j < NVOICE ? &s->v[j] : 0;
                const cs_src_t *const sj = smp_cs[j].src;   /* (once) */
                if (cs_at[j] < 0 || !sj ||
                    (o && ((o->amp.stage == ENV_OFF && !o->steal_phase) || o->pend_note >= 0xFEu)))   /* (CHOKE or CHOKE_CARD, below) */
                    continue;
                {
                    const float fj = smp_cs[j].scat ? 1.0f : smp_cs[j].fps * (1.0f / CS_SR);
                    load += cs_cost(sj, fj);
                }
            }
            if (load > synth_card_budget + 0.01f) {         /* (past it: a card voice cut short, this one's ring when it's done) */
                if (v)
                    cs_ring_steal(s, i, SC_CARD);
                continue;
            }
            for (int w = 0; w < EFX_NW; w++)
                m.w[w] |= efx_send_used.w[w];
            synth_slots_mark(s, &m, -1);
            const int tl = v && (v->engine == EG_TULLE || st->scat);
            int nb = tl ? CS_RING_TL
                     : sr->fmt == CS_DD4 ? cs_ring_dd4(sr, f0)
                     : sr->ch == 2 ? CS_RING_ST : CS_RING_NB;
            k = efx_fit(&m, nb);
            if (k < 0 && nb == CS_RING_ST)
                k = efx_fit(&m, nb = CS_RING_NB);
            while (k < 0 && !tl && sr->fmt == CS_DD4 && nb > 2)
                k = efx_fit(&m, --nb);           /* (a shorter ring, not a note cut: the effects hold the rest) */
            if (k < 0 && v)
                cs_ring_steal(s, i, SC_RING);
            if (k >= 0) {
                efx_mark(&cs_held, k, nb);
                cs_at[i] = (int8_t)k;
                cs_nb[i] = (uint8_t)nb;
                const cs_src_t *const s0 = st->src;   /* (once: the render may restart it on another file meanwhile,
                                                  * its cap then counted one way and its tiles found the other) */
                if (!s0)
                    continue;
                {
                    uint8_t *const rg = (uint8_t *)(void *)efx_pool[k];
                    const uint32_t cp = cs_cap_of(s0, (uint32_t)nb * EFX_INS_N * 2u);
                    if (s0->fmt == CS_DD4 && CS_TILES_OK(cp))
                        ((cs_tiles_t *)(void *)(rg + cp * 512u))->b.gen = st->gen - 1u;
                    st->ring = (void *)rg;
                    st->cap = cp;
                }
            }
        }
    }
}
/* voice i's stream of the card sample sm (entry e) from the file's frame a (a multiple of 32): from its start in flash or
 * a slice start kept (cstore.c cs_chunks_t) that holds a, the one reaching further; else from the card alone */
static __attribute__((noinline)) void cs_start_from(int i, const smp_t *sm, const cs_ent_t *e, uint32_t a, uint32_t w0);
static void cs_start_at(int i, const smp_t *sm, const cs_ent_t *e, uint32_t a) { cs_start_from(i, sm, e, a, a); }
/* (and its way from w0: a scattered stream reads anywhere in the file, w0 0) */
static __attribute__((noinline)) void cs_start_from(int i, const smp_t *sm, const cs_ent_t *e, uint32_t a, uint32_t w0)
{
    cs_stream_t *st = &smp_cs[i];
    const cs_chunks_t *c = (const cs_chunks_t *)(const void *)sm->adp;
    const int16_t *seg = 0;
    uint32_t h0 = 0, hn = 0;
    int pk = 0;                                  /* (a slice start: packed, cstore.c csc_bytes) */
    if (a + 256u <= e->head_n) {                 /* (its start holds a) */
        seg = cs_ent_head(e);
        hn = e->head_n;
    }
    if (c && c->hseq == e->seq)                  /* (or a slice start kept, reaching further) */
        for (int k = 0; k < c->n && k < CS_NCH; k++)
            if (a - c->c[k].f0 < c->c[k].nf && c->c[k].f0 + c->c[k].nf - a >= 256u && c->c[k].f0 + c->c[k].nf > h0 + hn) {
                seg = (const int16_t *)(const void *)((const uint8_t *)c + CS_ENT_HEAD + (uint32_t)c->c[k].off * 4u);
                h0 = c->c[k].f0;
                hn = c->c[k].nf;
                pk = 1;
            }
    if (!seg)
        cse_miss(e, a);                          /* (no start in flash: the store writes the ones hit first) */
    cs_start(st, &e->src, seg, h0, hn, w0, e->src.frames, 0u, 0u);
    st->hpk = (uint8_t)pk;
    {
        uint8_t *const rg = (uint8_t *)st->ring;   /* (once: the main loop may hand one out meanwhile) */
        const uint32_t cp = rg ? cs_cap_of(&e->src, (uint32_t)cs_nb[i] * EFX_INS_N * 2u) : 0u;
        st->cap = cp;
        if (e->src.fmt == CS_DD4 && rg && CS_TILES_OK(cp))
            ((cs_tiles_t *)(void *)(rg + cp * 512u))->b.gen = st->gen - 1u;
    }
}
/* (the slice engine) voice v's card stream from the file's frame `at` (a slice's start) of sm, at inc frames a frame: from
 * its start in flash or a slice start kept (cstore.c cs_chunks_t), the rest from the card; smp_fill reads it (the
 * voice's cache). A sample kept whole needs none */
static __attribute__((noinline)) void smp_cs_at(voice_t *v, const smp_t *sm, int32_t at, float inc)
{
    const int i = v->vi % NVOICE;
    cs_stream_t *st = &smp_cs[i];
    smp_cache_reset(&smp_vc[i]);                 /* (what it held is from before) */
    smp_vc[i].st = (uint8_t)(i + 1);
    if (!SMP_CARD(sm)) {
        if (st->src)
            cs_stop(st);
        return;
    }
    const cs_ent_t *e = (const cs_ent_t *)(const void *)sm->adp2;
    if (e->head_n >= e->src.frames) {
        if (st->src)
            cs_stop(st);
        return;
    }
    cs_start_at(i, sm, e, (uint32_t)(at > 0 ? at : 0) & ~31u);
    st->fps = inc * CS_SR;
}
/* (tulle) tl_cw_t: the window of the card sample sm for voice v's grains, its stream started again where the grains'
 * place (position plus scan) left it. 1, or 0: not streamed (sm in flash, or kept whole) */
static int tl_card(voice_t *v, const smp_t *sm, tl_cw_t *cw)
{
    const int i = v->vi % NVOICE;
    cs_stream_t *st = &smp_cs[i];
    if (!SMP_CARD(sm) || ((const cs_ent_t *)(const void *)sm->adp2)->head_n >= sm->n) {
        if (st->src)
            cs_stop(st);
        return 0;
    }
    const cs_ent_t *e = (const cs_ent_t *)(const void *)sm->adp2;
    const cs_src_t *s = &e->src;
    const int mine = st->src == s && st->le == CS_NO_LOOP && st->rdv;
    const uint32_t cap = mine && st->ring ? st->cap : cs_cap_of(s, CS_RING_TL * EFX_INS_N * 2u);
    const uint32_t win = s->fmt == CS_DD4 ? (cap > 1u ? (cap - 1u) * s->fps : 0u) : cap;
    cw->scat = 0;
    if (s->fmt == CS_DD4) {                      /* a packed file: the ring a cache of the places the grains ask for,
                                                  * anywhere in it (spray across the whole file; a grain starts once
                                                  * its frames are in, tl_grain: 2026-12-08) */
        if (!mine || !st->scat) {
            cs_start_at(i, sm, e, 0u);
            st->rdv = 1;
            st->scat = 1;
            for (int k = 0; k < TL_POOL; k++)
                if (tl_mem[k].own == v->vi)
                    tl_mem[k].on = 0;
        }
        st->fps = (float)CS_SR;
        cw->lo = 0;
        cw->hi = s->frames;
        cw->win = st->cap > 1u ? (st->cap - 1u) * s->fps : (CS_TILES - 1u) * s->fps;
        cw->back = 0;
        cw->scat = 1;
        return 1;
    }
    float p = v->c.ex[2] + v->o[1];
    p -= fm_floorf(p);
    const uint32_t C = (uint32_t)(p * (float)s->frames);   /* the grains' place */
    const uint32_t a = (C > win / 4u ? C - win / 4u : 0u) & ~31u;
    if (!mine || C < st->rd || C >= st->rd + win) {   /* (a new note's stream, or the place jumped: again from there) */
        cs_start_at(i, sm, e, a);
        st->rdv = 1;
        for (int k = 0; k < TL_POOL; k++)        /* (its grains of the old place let go: their frames are gone) */
            if (tl_mem[k].own == v->vi)
                tl_mem[k].on = 0;
    }
    st->fps = fm_maxf(v->c.ex[7] * (float)s->frames * CS_SR, 0.05f * CS_SR);   /* (the scan's pace: the pump's urgency) */
    uint32_t hi = st->hi;
    const uint32_t he = st->h0 + st->head_n;
    if (st->rd >= st->h0 && st->rd < he && he > hi)
        hi = he;                                 /* (the kept start's frames are there too) */
    cw->lo = st->rd;
    cw->hi = hi > st->rd ? hi : st->rd;
    cw->win = win;
    cw->back = a;
    return 1;
}
/* (tulle, after its grains) the stream's rd: the earliest frame a grain of v's still reads, or a (the window's back),
 * never back */
static void tl_card_rd(voice_t *v, uint32_t a)
{
    cs_stream_t *st = &smp_cs[v->vi % NVOICE];
    uint32_t r = a;
    for (int k = 0; k < TL_POOL; k++) {
        const tl_grain_t *g = &tl_mem[k];
        if (!g->on || g->own != v->vi)
            continue;
        float lo = (float)g->pos;
        if (g->dir < 0)                          /* (backwards: down to where it ends) */
            lo -= (1.0f - g->ph) / g->dph * g->inc + 2.0f;
        const uint32_t l = lo > 0.0f ? (uint32_t)lo : 0u;
        if (l < r)
            r = l;
    }
    r = r > SMP_WIN ? (r - SMP_WIN) & ~(uint32_t)(SMP_WIN - 1) : 0u;
    if (st->rdv && r > st->rd)
        st->rd = r;
}
int synth_cs_kit(int k, const smp_t *sm, int32_t at, float inc)
{
    const int i = NVOICE + k;
    cs_stream_t *st = &smp_cs[i];
    const cs_ent_t *e = SMP_CARD(sm) ? (const cs_ent_t *)(const void *)sm->adp2 : 0;
    if (!e || at < 0 || e->head_n >= e->src.frames || (uint32_t)at >= e->src.frames) {
        if (st->src)
            cs_stop(st);
        return 0;
    }
    cs_start_at(i, sm, e, (uint32_t)at & ~31u);
    st->fps = inc * CS_SR;
    cs_kit_live[k] = 1;
    return i + 1;
}
void synth_cs_mark(efx_mask_t *m)
{
    for (int w = 0; w < EFX_NW; w++)
        m->w[w] |= cs_held.w[w];
}
/* nb of the pool's blocks lent out of the audio path (the card's sector cache while it starts: fm1-base
 * plat_sd_cache), held as the rings' are, so no effect or ring takes them meanwhile: the first, or -1 (none free).
 * Main loop, under plat_lock (the render takes rings) */
int synth_cs_lend(const synth_t *s, int nb)
{
    efx_mask_t m = cs_held;
    for (int w = 0; w < EFX_NW; w++)
        m.w[w] |= efx_send_used.w[w];
    synth_slots_mark(s, &m, -1);
    const int k = efx_fit(&m, nb);
    if (k >= 0)
        efx_mark(&cs_held, k, nb);
    return k;
}
void synth_cs_unlend(int at, int nb)
{
    for (int k = at; k < at + nb; k++)
        cs_held.w[k / 32] &= ~(1u << (k % 32));
}
#else
static void ms_prep(voice_t *v) { v->c.ex[0] = 0.0f; }   /* (multi: the card build's) */
static void ms_run(voice_t *v, float *xl, float *xr, int m)
{
    for (int j = 0; j < m; j++)
        xl[j] = xr[j] = 0.0f;
    v->amp.stage = ENV_OFF;
}
#endif
#if FM1B_SD
/* a card sample played backwards (reverse, ping-pong): smp_card_back over a scattered stream (tulle's: cstream.h
 * scat), its tiles asked for ahead in the way it goes; its start the region's end kept in flash (app_card_cuts: a slice
 * start before it). A sample kept whole: its stream reads flash alone (no ring). 1: smp_card_back plays it; 0:
 * smp_card_run (forward modes; a long file not packed: forward only) */
static __attribute__((noinline)) int smp_card_dir(voice_t *v, const smp_t *sm)
{
    const cfg_t *c = &v->c;
    const int i = v->vi % NVOICE, mode = (int)c->ex[7];
    cs_stream_t *st = &smp_cs[i];
    const cs_ent_t *e = (const cs_ent_t *)(const void *)sm->adp2;
    const int back = mode == SM_REVERSE || mode == SM_PINGPONG;
    if (!back || (e->head_n < sm->n && e->src.fmt != CS_DD4)) {   /* (a long file not packed: forward only) */
        if (st->scat) {                          /* (from backwards to forwards: the note again, smp_card_run's) */
            cs_stop(st);
            st->scat = 0;
            v->o[4] = 0.0f;
        }
        return 0;
    }
    const int fresh = v->o[4] < 0.5f && v->o[5] < 0.5f;   /* (the note's first sample comes this block) */
    if (fresh || st->src != &e->src || !st->scat) {
        if (!fresh && (st->src != &e->src || !st->scat))
            v->o[4] = 0.0f;                      /* (from smp_card_run's: the note again, its position another kind) */
        const uint32_t s0 = (uint32_t)c->ex[1], s1 = (uint32_t)c->ex[2];
        const uint32_t a = e->head_n >= sm->n ? 0u   /* (kept whole: its start in flash holds it all, no ring) */
                           : mode == SM_REVERSE ? (s1 > 320u ? s1 - 320u : 0u) : s0;   /* (reverse: its end's slice
                                                  * start holds a and 256 frames on) */
        cs_start_from(i, sm, e, a & ~31u, 0u);   /* (its way the whole file: read backwards from a) */
        if (e->head_n >= sm->n)
            st->cap = 0;                         /* (kept whole: a ring the voice still holds goes unused; its cap
                                                  * was counted as tiles, past the ring's end: 2026-12-09 a crash) */
        st->scat = 1;
    }
    return 1;
}
/* (scat) the voice at pos going dir: the tiles about it kept, those ahead asked for (the pump reads them first) */
static void smp_scat_pass(cs_stream_t *st, int32_t pos, int dir, float inc)
{
    const cs_src_t *const src = st->src;         /* (each read once: the other core may stop the stream meanwhile, src
                                                  * then 0; read twice, the second core's fault, 2026-12-09) */
    void *const ring = st->ring;
    const uint32_t ns = st->cap;
    if (!st->scat || !src || src->fmt != CS_DD4 || !ring || !CS_TILES_OK(ns))   /* (tiles only on a packed file's ring: a
                                                  * 16-bit one's cap counts frames, 2026-12-09 a crash) */
        return;
    cs_tiles_t *t = (cs_tiles_t *)(void *)((uint8_t *)ring + ns * 512u);
    const uint32_t fps = src->fps, nfr = src->frames;
    const uint16_t mk = t->clk;
    const float ah = (8.0f + fm_floorf(inc)) * (float)fps;   /* (80 ms and more: the screen holds the card up to 35) */
    const float lo = (float)pos - ah, hi = (float)pos + ah;
    const uint32_t a = lo > 0.0f ? (uint32_t)lo : 0u, b = hi < (float)nfr ? (uint32_t)hi : nfr;
    for (uint32_t r = 0; r < ns; r++)            /* (both ways: ping-pong turns back over what it just played) */
        if (t->n[r] && t->L0[r] < b && t->L0[r] + t->n[r] > a)
            t->use[r] = mk;
    const uint32_t p = pos < 0 ? 0u : (uint32_t)pos;
    const uint32_t q0 = dir < 0 ? a : (p > SMP_WIN ? p - SMP_WIN : 0u), q1 = dir < 0 ? (p + SMP_WIN + 1u < nfr ? p + SMP_WIN + 1u : nfr) : b;
    uint32_t nrq = 0;
    if (q1 > q0 && !cs_scat_has(st, q0, q1 - q0)) {
        t->rq_sec[0] = q0 / fps;
        const uint32_t n = (q1 - 1u) / fps - q0 / fps + 1u;
        t->rq_n[0] = (uint8_t)(n > 255u ? 255u : n);
        nrq = 1;
    }
    for (uint32_t r = 0; r < ns; r++)            /* (long unread: within reach of the 16-bit clock) */
        if ((int16_t)(uint16_t)(mk - t->use[r]) > 8000)
            t->use[r] = (uint16_t)(mk - 8000u);
    t->mk = mk;
    t->nrq = (uint8_t)nrq;
}
/* a card sample backwards (smp_card_dir): reverse from the region's end to its start, ping-pong into the loop and back
 * and forth across it, both channels (cs_play forwards, cs_play_back backwards, from the voice's scattered stream); a
 * reverse's last SMP_FADE samples faded, as the flash engine's. A retrigger starts again at once (smp_card_run's) */
static __attribute__((noinline)) void smp_card_back(voice_t *v, const smp_t *sm, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const int mode = (int)c->ex[7];
    const int32_t s0 = (int32_t)c->ex[1], s1 = (int32_t)c->ex[2], ls = (int32_t)c->ex[3], le = (int32_t)c->ex[4];
    const float inc = c->ex[0];
    cs_stream_t *st = &smp_cs[v->vi % NVOICE];
    float *R = c->stereo ? xr : 0;
    int32_t pos = (int32_t)v->o[0];
    float fr = v->o[1];
    int dir = v->o[2] < 0.0f ? -1 : 1, i = 0, turns = 0, done = !sm || inc <= 0.0f || v->o[3] > 0.5f;
    (void)sm;
    if (!done && (v->o[4] < 0.5f || v->o[5] > 0.5f)) {   /* the note's start (a retrigger too): the region's start,
                                                  * reversed its end */
        v->o[4] = 1.0f;
        v->o[5] = v->o[6] = 0.0f;
        pos = mode == SM_REVERSE ? s1 - 1 : s0;
        fr = 0.0f;
        dir = mode == SM_REVERSE ? -1 : 1;
    }
    while (!done && i < m) {
        int got;
        if (dir > 0) {                           /* (ping-pong: into the loop, then up to its end) */
            const float left = ((float)le - (float)pos - fr) / inc;
            int n = left > 0.0f ? (int)left + ((float)(int)left < left) : 0;
            if (n > m - i)
                n = m - i;
            uint32_t up = (uint32_t)pos;
            got = n ? cs_play(st, &up, &fr, inc, xl + i, R ? R + i : 0, n, 0) : 0;
            pos = (int32_t)up;
            if (got < n)
                done = 1;                        /* (the file's end) */
        } else {
            const int32_t bot = mode == SM_PINGPONG ? ls : s0;
            const float p0 = (float)pos - fr;
            got = cs_play_back(st, &pos, &fr, inc, bot, xl + i, R ? R + i : 0, m - i);
            if (mode == SM_REVERSE) {            /* the region's last SMP_FADE samples faded: no click at its start */
                float rem = p0 - (float)s0;
                for (int j = i; j < i + got; j++, rem -= inc)
                    if (rem < SMP_FADE) {
                        const float g = fm_maxf(rem, 0.0f) * (1.0f / SMP_FADE);
                        xl[j] *= g;
                        if (R)
                            R[j] *= g;
                    }
            }
        }
        i += got;
        if (i >= m || done)
            break;
        if (mode == SM_REVERSE || le - ls < 2 || ++turns > 4)
            done = 1;                            /* (a loop shorter than the step: once round is enough) */
        else if (dir > 0) {                      /* back from the loop's end */
            pos = 2 * (le - 1) - pos - (fr > 0.0f);
            fr = fr > 0.0f ? 1.0f - fr : 0.0f;
            dir = -1;
            if (pos < ls)
                pos = ls;
        } else {                                 /* and forth from its start */
            pos = 2 * ls - pos - (fr > 0.0f);
            fr = fr > 0.0f ? 1.0f - fr : 0.0f;
            dir = 1;
            if (pos >= le)
                pos = le - 1;
        }
    }
    if (done) {                                  /* the region has played: silence, the voice free */
        for (; i < m; i++) {
            xl[i] = 0.0f;
            if (R)
                R[i] = 0.0f;
        }
        v->o[3] = 1.0f;
        v->amp.stage = ENV_OFF;
        v->amp.level = 0.0f;
    } else
        smp_scat_pass(st, pos, dir, inc);        /* (what it reads next asked for) */
    v->o[0] = (float)pos;
    v->o[1] = fr;
    v->o[2] = (float)dir;
}
#endif
/* what plays has played: silence, and the voice is free (its amp ramps to 0 over the silence) */
static void smp_over(voice_t *v, float *x, int n)
{
    while (n-- > 0)
        *x++ = 0.0f;
    v->o[3] = 1.0f;
    v->amp.stage = ENV_OFF;
    v->amp.level = 0.0f;
}
static void smp_fade(float *x, int n, float rem, float step)   /* out over the last SMP_FADE, rem of them left, step a frame */
{
    for (; n-- > 0; x++, rem -= step)
        if (rem < SMP_FADE)
            *x *= fm_maxf(rem, 0.0f) * (1.0f / SMP_FADE);
}
static __attribute__((noinline)) void smp_rest(voice_t *v, float *xl, float *xr, int m)
{
    const cfg_t *c = &v->c;
    const smp_t *sm = smp_get((int)c->ex[6]);
#if FM1B_SD
    if (sm && SMP_CARD(sm)) {
        if (smp_card_dir(v, sm))
            smp_card_back(v, sm, xl, xr, m);
        else
            smp_card_run(v, (const cs_ent_t *)(const void *)sm->adp2, xl, xr, m);
        return;
    }
    if (!(sm && SMP_CARD(sm)) && smp_cs[v->vi % NVOICE].src)   /* (another sample now: the card's stream let go) */
        cs_stop(&smp_cs[v->vi % NVOICE]);
#endif
    const int mode = (int)c->ex[7];
    const int32_t s0 = (int32_t)c->ex[1], s1 = (int32_t)c->ex[2], ls = (int32_t)c->ex[3], le = (int32_t)c->ex[4];
    const float inc = c->ex[0];
    float fr = v->o[1];
    int32_t pos = (int32_t)v->o[0], dir = v->o[2] < 0.0f ? -1 : 1;
    int i = 0, done = !sm || inc <= 0.0f || v->o[3] > 0.5f, turns = 0;
    int32_t xf = sm && le - ls >= 64 ? (int32_t)fm_minf((float)sm->rate * SMP_XF_S, (float)(le - ls) * 0.25f) : 0;
    (void)xr;
    if (v->o[7] > 0.5f && (done || v->o[5] > 0.5f || mode != SM_LOOP || xf <= 0 || pos < le - xf || pos >= le ||
                           v->o[8] < (float)ls || v->o[8] >= (float)le))
        smp_xf_free(v);                          /* (a retrigger during a crossing, or the sample, its region or its loop
                                                  * changed under it: the crossing let go, the voice goes on from here) */
    if (!done && v->o[5] > 0.5f) {               /* a mono retrigger: the sound playing fades out over SMP_SWITCH
                                                  * samples, then the note starts (smp_retrigger) */
        float sw = v->o[6];
        int k = (int)((1.0f - sw) * SMP_SWITCH + 0.999f);
        k = k < 1 ? 1 : k > m ? m : k;
        i = smp_play(&smp_vc[v->vi % NVOICE], sm, &pos, &fr, inc, dir, s0, s1, xl, k);   /* (0 outside its region) */
        smp_fade(xl, i, (1.0f - sw) * SMP_SWITCH, SMP_FADE / SMP_SWITCH);
        for (; i < k; i++)
            xl[i] = 0.0f;
        sw += (float)k * (1.0f / SMP_SWITCH);
        if (sw >= 1.0f) {
            v->o[5] = v->o[6] = 0.0f;
            v->o[4] = 0.0f;
        } else
            v->o[6] = sw;
    }
    if (!done && v->o[4] < 0.5f && v->o[5] < 0.5f) {   /* the note's first sample: the region's start (reverse: its end) */
        v->o[4] = 1.0f;
        pos = mode == SM_REVERSE ? s1 - 1 : s0;
        fr = 0.0f;
        dir = mode == SM_REVERSE ? -1 : 1;
    }
    while (!done && i < m && v->o[5] < 0.5f) {
        int32_t lo = s0, hi = s1;
        if (mode == SM_LOOP && v->o[7] > 0.5f) {      /* crossing the loop point */
            i += smp_xfade(v, sm, &pos, &fr, inc, ls, le, xf, xl + i, m - i);
            continue;
        }
        if (mode == SM_LOOP || mode == SM_PINGPONG) {   /* into the loop, then round (or across) it */
            hi = le;
            lo = dir < 0 || pos >= ls ? ls : s0;
            if (mode == SM_LOOP && xf > 0 && pos < le - xf)
                hi = le - xf;                    /* (up to the crossfade's start: smp_xfade from there) */
        }
        {
            int i0 = i;
            float p0 = (float)pos + (dir > 0 ? fr : -fr);
            i += smp_play(&smp_vc[v->vi % NVOICE], sm, &pos, &fr, inc, dir, lo, hi, xl + i, m - i);
            if (mode == SM_ONESHOT || mode == SM_REVERSE)   /* the region's last SMP_FADE samples fade out: a sample cut
                                                             * short (or ending loud) ends without a click */
                smp_fade(xl + i0, i - i0, dir > 0 ? (float)s1 - p0 : p0 - (float)s0, inc);
        }
        if (i >= m)
            break;
        if (mode == SM_ONESHOT || mode == SM_REVERSE || le - ls < 2 || ++turns > 4)
            done = 1;                            /* (a loop shorter than the step: once round is enough) */
        else if (mode == SM_LOOP && xf > 0 && pos >= le - xf && pos < le) {   /* the crossfade's start: a cache for it */
            int x;
            for (x = 0; x < SMP_NXF && smp_xo[x] != NVOICE; x++)
                ;
            if (x < SMP_NXF) {
                smp_xo[x] = (uint8_t)v->vi;
                smp_cache_reset(&smp_xc[x]);
                v->o[7] = (float)(x + 1);
                v->o[8] = (float)(ls + (pos - (le - xf)));
                v->o[9] = fr;
            } else
                xf = 0;                          /* (none free: this turn jumps, as before) */
        } else if (mode == SM_LOOP)
            pos = ls + (pos - le) % (le - ls);
        else if (dir > 0) {                      /* pingpong: back from the loop's end */
            pos = 2 * (le - 1) - pos - (fr > 0.0f);
            fr = fr > 0.0f ? 1.0f - fr : 0.0f;
            dir = -1;
            if (pos < ls)
                pos = ls;
        } else {                                 /* and forth from its start */
            pos = 2 * ls - pos - (fr > 0.0f);
            fr = fr > 0.0f ? 1.0f - fr : 0.0f;
            dir = 1;
            if (pos >= le)
                pos = le - 1;
        }
    }
    if (done)                                    /* the region has played (or nothing to play) */
        smp_over(v, xl + i, m - i);
    v->o[0] = (float)pos;
    v->o[1] = fr;
    v->o[2] = (float)dir;
}

/* slice: a loop cut into slices (synth.h EG_SLICE; sample.h smp_cut_at: where), the note choosing one:
 * (note - root) mod slices. Its rate: a sample that states its bars lasts that many bars at the tempo (n samples in bars * 4 beats, whatever
 * its rate), else its own (sm->rate); the pitch knob (and the bend, an LFO on the pitch) on top, so a slice
 * pitched down plays longer than its place in the bar. The gate is the share of the slice that plays, then the voice
 * ends (as one-shot); every slice fades in over SL_FADE_IN frames and out over the last SL_FADE_OUT before
 * its gate's end, so a cut never clicks. A mono retrigger, or a legato note picking another slice, fades the
 * old one out over SL_SWITCH frames first (one cache window a voice: no second read position to crossfade
 * with); legato then goes on at the same place in the new slice, the time running on.
 * o[0] the position, o[1] its fraction, o[2] the slice playing, o[3] 1 = done, o[4] 1 = started, o[5] frames
 * into the slice (its fade in), o[6] the switch's fade (0 .. 1 = silent), o[7] a switch waiting: 1 the note's
 * slice from its start (a retrigger), 2 the note's slice at the same place (legato), 3 the end (the gate
 * turned down behind the position), o[8] the gate's end the last time (in the sample)
 * Custom's points are read only for a note's slice (slc_find), at its first run: a note, a retrigger, a legato one, back to
 * a held one (o[11]: the last one's number + 1, 0 to look again: a retrigger, another sample or root). Its slice is found
 * then, by the choice and the points that came with it (slc_choice: a step's lock comes with its note, mid chunk): the
 * aim (c.ex[8] its start, ex[9] its end, 0 for an even one, ex[10] its number), which it switches to, or starts at, unless
 * it is the slice that plays. The voice keeps what it starts (o[9], o[10]; 0: none kept) till it starts another, so no
 * edit, undo, SLICES change or steal reaches what sounds, or what it fades to: the gate alone moves in it. Another sample
 * (o[12] its index, o[13] its bank, smp_rev): the new one's slice of the same number at the same position, as an even
 * slice does, then its note's. An even slice is worked out as it plays, as ever (its count follows the knob and its LFO,
 * from a chunk on), but with SLICES at custom, where it keeps the count it had. Stolen by another track (c.ex[5]: its
 * own), a custom voice's settings stay, and its points are its own track's */
#define SL_FADE_IN 32.0f                         /* 0.7 ms */
#define SL_FADE_OUT 96.0f                        /* 2.2 ms */
#define SL_SWITCH 64.0f                          /* 1.5 ms */
static void slc_prep(voice_t *v, const synth_t *s)
{
    cfg_t *c = &v->c;
    c->ex[21] = 0.0f;                            /* (smp_on: the gate's end worked out again) */
    if (v->fresh)
        c->ex[5] = (float)(v->steal_phase ? NTRK : v->trk);   /* (stolen before it was set up: no track's points) */
    else if ((float)v->trk != c->ex[5] && v->o[10] + c->ex[4] > 0.0f)
        return;
    int idx = (int)fm_clampf(fm_floorf(c->ek[0] + 0.5f), 0.0f, (float)(smp_slots() - 1));
    const smp_t *sm = smp_get(idx);
    const int e2 = P(s, v->trk, TP_E2), own = e2 == SL_CUSTOM;   /* custom (a set of points): only the knob or its lock,
                                                  * never an LFO (which leaves it alone; ek[1] has the LFO in) */
    float rate, semi;
    c->stereo = 0;
    c->ex[6] = (float)idx;
    c->ex[4] = (float)own;
    c->ex[11] = c->ek[1] - (float)e2;            /* (its LFO: slc_choice) */
    if (!sm || sm->n < 64u) {
        c->ex[0] = 0.0f;
        return;
    }
    if (!own || v->fresh)
        c->ex[7] = (float)sl_count((int)(c->ek[1] + 0.5f));
    rate = sm->bars ? (float)sm->n * s->bpm * (1.0f / (240.0f * SY_SR)) / (float)sm->bars : (float)sm->rate / SY_SR;
    semi = fm_clampf(c->ek[2], 40.0f, 88.0f) - 64.0f + c->pitch_off * 0.01f;
    c->ex[0] = fm_clampf(rate * fm_exp2f(semi * (1.0f / 12.0f)), 0.01f, 8.0f);
    c->ex[1] = fm_maxf(c->e[3], 0.02f);
    if (c->ex[2] != (float)sm->root)             /* (its slice looked up again) */
        v->o[11] = 0.0f;
    c->ex[2] = (float)sm->root;
    c->ex[3] = 1.0f / (c->ex[0] * SL_FADE_OUT);  /* source samples to the gate's end -> the fade out's gain */
}
/* slice k (-1: the note's): its number, its start a and end b: now, at slc_prep's even count (how 0) or at custom (1: it
 * picks the points, only as a slice starts), or k as it plays (2) (out of line, as slc_bounds: several calls in slc_rest) */
static __attribute__((noinline)) int slc_find(const voice_t *v, const smp_t *sm, int how, int k, int32_t *a, int32_t *b)
{
    const cfg_t *c = &v->c;
    smp_pts_t pt = {0, 0};
    int ns = (int)c->ex[7];
    if (how == 2 && v->o[10] > 0.0f) {
        *a = (int32_t)v->o[9];
        *b = (int32_t)v->o[10];
        return k;
    }
    if (how == 1) {
        const uint8_t *own = synth_cuts[(int)c->ex[5]];
        pt = smp_pts(sm, own, smp_from(sm, own));
        ns = sl_slices(pt, SL_CUSTOM);
    }
    if (k < 0) {
        k = ((int)v->note - (int)c->ex[2]) % ns;
        if (k < 0)
            k += ns;
    }
    *a = (int32_t)smp_cut_at(pt, sm->n, ns, k);
    *b = (int32_t)smp_cut_at(pt, sm->n, ns, k + 1);
    return k;
}
static __attribute__((noinline)) int slc_start(voice_t *v, const smp_t *sm)   /* the aim starts: its number */
{
    int32_t a, b;
    v->o[9] = v->c.ex[8];
    v->o[10] = v->c.ex[9];
    return v->o[10] > 0.0f ? (int)v->c.ex[10] : slc_find(v, sm, 0, -1, &a, &b);
}
/* slice k, which plays: its first sample s0 and the gate's end e */
static __attribute__((noinline)) void slc_bounds(const voice_t *v, const smp_t *sm, int k, float gate, int32_t *s0,
                                                 int32_t *e)
{
    int32_t a, b, g;
    slc_find(v, sm, 2, k, &a, &b);
    g = (int32_t)(gate * (float)(b - a));
    *s0 = a;
    *e = a + (g < 32 ? 32 : g > b - a ? b - a : g);
}
static __attribute__((noinline)) void slc_rest(voice_t *v, float *xl, float *xr, int m)
{
    cfg_t *c = &v->c;
    const smp_t *sm = smp_get((int)c->ex[6]);
    const int ns = (int)c->ex[7];
    const float inc = c->ex[0], gate = c->ex[1];
    smp_cache_t *ca = &smp_vc[v->vi % NVOICE];
    float fr = v->o[1], fin = v->o[5], sw = v->o[6];
    int32_t pos = (int32_t)v->o[0], s0 = 0, e = 0;
    int cur = (int)v->o[2], pend = (int)v->o[7], i = 0;
    int done = !sm || inc <= 0.0f || v->o[3] > 0.5f || ns < 1;
    (void)xr;
    if (!done) {
        const float note = (float)(v->note + 1), rev = (float)smp_rev((int)c->ex[6]);
        int32_t a, b, a1 = 0, b1 = 0;
        int came;
        if (v->o[10] + c->ex[9] > 0.0f && (v->o[12] != c->ex[6] || v->o[13] != rev)) {   /* another sample */
            if (v->o[10] > 0.0f) {
                slc_find(v, sm, 1, cur, &a, &b);
                v->o[9] = (float)a;
                v->o[10] = (float)b;
            }
            v->o[11] = 0.0f;
        }
        came = v->o[11] != note;
        if (came) {                              /* its slice, by the choice and points there are now */
            c->ex[10] = (float)slc_find(v, sm, (int)c->ex[4], -1, &a1, &b1);
            c->ex[8] = (float)a1;
            c->ex[9] = c->ex[4] > 0.0f ? (float)b1 : 0.0f;
            v->o[11] = note;
            v->o[12] = c->ex[6];
            v->o[13] = rev;
        }
        if (v->o[4] < 0.5f) {                    /* the note's first sample: its slice's start */
            v->o[4] = 1.0f;
            cur = slc_start(v, sm);
            pend = 0;
            sw = fin = fr = 0.0f;
            slc_bounds(v, sm, cur, gate, &s0, &e);
            pos = s0;
#if FM1B_SD
            smp_cs_at(v, sm, pos, inc);
#endif
        } else if (!pend && v->o[10] + c->ex[9] <= 0.0f) {   /* even, as it is now (a legato note, the slices turned) */
            if (slc_find(v, sm, 0, -1, &a, &b) != cur)
                pend = 2;
        } else if (!pend && came) {              /* (legato, back to a held note, another root) */
            slc_find(v, sm, 2, cur, &a, &b);
            if (a == a1 && b == b1)
                cur = slc_start(v, sm);          /* (the slice that plays) */
            else
                pend = 2;
        }
    }
    while (!done && i < m) {
        int k, j, req = m - i;
        float lo;
        if (pend == 3 && sw >= 1.0f) {           /* faded out past a gate turned down: the end */
            done = 1;
            break;
        }
        if (pend && sw >= 1.0f) {                /* faded out: the switch */
            int32_t off = 0;
            if (pend == 2 && (v->o[10] > 0.0f ? (uint32_t)v->o[9] < sm->n : cur < ns)) {
                slc_bounds(v, sm, cur, gate, &s0, &e);
                off = pos - s0;
            } else {
                fr = 0.0f;
            }
            cur = slc_start(v, sm);
            slc_bounds(v, sm, cur, gate, &s0, &e);
            pos = s0 + (off > 0 ? off : 0);
#if FM1B_SD
            smp_cs_at(v, sm, pos, inc);
#endif
            pend = 0;
            sw = fin = 0.0f;
            if (pos >= e) {
                done = 1;
                break;
            }
        }
        slc_bounds(v, sm, cur, gate, &s0, &e);
        if (!pend && pos >= e && (v->o[10] > 0.0f || cur < ns)) {     /* at the gate's end: it has played; or the gate was turned
                                                  * down behind the position: a fade, then the end */
            if ((float)e >= v->o[8]) {
                done = 1;
                break;
            }
            pend = 3;
        }
        v->o[8] = (float)e;
        if (pend == 3)                           /* (meanwhile on into the slice, the gate's fade out of it) */
            slc_bounds(v, sm, cur, 1.0f, &s0, &e);
        if (pend) {                              /* up to the switch */
            int left = (int)((1.0f - sw) * SL_SWITCH + 0.999f);
            req = left < 1 ? 1 : left < req ? left : req;
        }
        lo = pend == 3 ? 1e9f : ((float)(e - pos) - fr) * c->ex[3];
        k = smp_play(ca, sm, &pos, &fr, inc, 1, s0, e, xl + i, req);
        for (j = 0; j < k; j++) {                /* the fades: in, out at the gate's end, the switch's */
            float g = fm_minf(fm_minf((fin + (float)j) * (1.0f / SL_FADE_IN), lo - (float)j * (1.0f / SL_FADE_OUT)), 1.0f);
            if (pend)
                g *= 1.0f - fm_minf(sw + (float)j * (1.0f / SL_SWITCH), 1.0f);
            xl[i + j] *= fm_maxf(g, 0.0f);
        }
        fin = fm_minf(fin + (float)k, SL_FADE_IN);
        if (pend)
            sw = fm_minf(sw + (float)k * (1.0f / SL_SWITCH), 1.0f);
        i += k;
        if (k < req) {                           /* the gate's end: the slice has played */
            if (pend)
                sw = 1.0f;                       /* (a switch waiting: now) */
            else
                done = 1;
        }
    }
    if (done)
        smp_over(v, xl + i, m - i);
    v->o[0] = (float)pos;
    v->o[1] = fr;
    v->o[2] = (float)cur;
    v->o[5] = fin;
    v->o[6] = sw;
    v->o[7] = (float)pend;
    c->ex[21] = 0.0f;                            /* (smp_on) */
}
/* the usual call of a sample or a slice, most of them: it has started, goes forwards, no fade is under way, nothing waits,
 * and what comes next is farther than the call goes (64 samples at most): it is below ex[20]. Then all smp_rest or slc_rest
 * would do is play on and keep where it is, however many samples a call has (the position is a whole number below 2^24:
 * exact in o[0]). Else it returns 0, nothing done.
 * It is kept with the sample's length it came from (ex[21]: 0 not known; not in ex[12], ex[13]: a later knit note can play
 * from what is left in them, knit_prep): in another bank it does not count. A sample's is smp_prep's. A slice's is worked
 * out here, 192 outputs before its gate's end (ex[22]), from what slc_prep writes (the gate, the count, the root) and
 * slc_rest (the slice, its own points), which forget it, or what is looked at here each time: the note, the sample, its
 * length, and its bank for a custom slice */
static __attribute__((noinline)) int smp_on(voice_t *v, float *xl, int m)
{
    cfg_t *c = &v->c;
    const int slice = v->engine == EG_SLICE;
    const float inc = c->ex[0];
    const smp_t *sm;
    int32_t pos = (int32_t)v->o[0], s0, e;
    float fr = v->o[1];
    if (v->o[4] < 0.5f || v->o[3] + v->o[7] > 0.0f || inc <= 0.0f || !(sm = smp_get((int)c->ex[6])))
        return 0;
    if (slice) {
        if (v->o[11] != (float)(v->note + 1) || v->o[5] < SL_FADE_IN ||
            (v->o[10] + c->ex[9] > 0.0f && (v->o[12] != c->ex[6] || v->o[13] != (float)smp_rev((int)c->ex[6]))))
            return 0;
        if (c->ex[21] != (float)sm->n) {
            const int cur = (int)v->o[2];
            if (c->ex[7] < 1.0f || (v->o[10] + c->ex[9] <= 0.0f && slc_find(v, sm, 0, -1, &s0, &e) != cur))
                return 0;
            slc_bounds(v, sm, cur, c->ex[1], &s0, &e);
            if (pos < s0 || (uint32_t)e > sm->n || sm->n >= 1u << 24)
                return 0;
            c->ex[22] = (float)e;
            c->ex[20] = (float)e - inc * (2.0f * SL_FADE_OUT) - 2.0f;
            c->ex[21] = (float)sm->n;
        }
    } else if (v->o[5] > 0.0f || v->o[2] < 0.0f || v->o[0] < c->ex[1] || c->ex[21] != (float)sm->n)
        return 0;
#if FM1B_SD
    else if (SMP_CARD(sm) || smp_cs[v->vi % NVOICE].src)
        return 0;
#endif
    if (v->o[0] >= c->ex[20])
        return 0;
    smp_play(&smp_vc[v->vi % NVOICE], sm, &pos, &fr, inc, 1, 0, (int32_t)sm->n, xl, m);
    if (slice)
        v->o[8] = c->ex[22];
    v->o[0] = (float)pos;
    v->o[1] = fr;
    return 1;
}
static __attribute__((noinline)) void smp_run(voice_t *v, float *xl, float *xr, int m)   /* a sample or a slice */
{
    if (smp_on(v, xl, m))                        /* (apart: neither pays for the other's stack) */
        return;
    if (v->engine == EG_SLICE)
        slc_rest(v, xl, xr, m);
    else
        smp_rest(v, xl, xr, m);
}
static void smp_retrigger(voice_t *v)            /* a mono retrigger: what plays fades out first (smp_rest), no click */
{
    if (v->o[4] > 0.5f && v->o[3] < 0.5f) {
        v->o[5] = 1.0f;
        v->o[6] = 0.0f;
    } else
        v->o[3] = v->o[4] = v->o[5] = 0.0f;
}
static void slc_retrigger(voice_t *v)            /* a mono retrigger: the playing slice fades, the note's starts */
{
    v->o[11] = 0.0f;
    if (v->o[4] > 0.5f && v->o[3] < 0.5f)
        v->o[7] = 1.0f;
    else
        v->o[3] = v->o[4] = 0.0f;
}

/* acid: X0X's 303 (dsp/bass303.c) in one of NACID slots (v->as; ACID_NONE: none, then it plays nothing). A note reaches
 * it as a request in o[], which the render applies: o[0] a note to start, o[1] the note, o[2] accented, o[3] a slide;
 * o[4] the slot to be set up first (a fresh voice: eng_init). The gate follows v->held. c.ex[0..NACIDP-1]: the 303's pots this chunk (voice_chunk: ACID_PAR
 * into ACID_POT), ex[NACIDP] the pitch's factor (bend, octave, an LFO). Its pages: Engine wave, accent, slide, tune;
 * Envelope attack, decay, accent dec, length; Filter cutoff, reso, env mod, low cut; Sub drive, its type, shaper. The voice's level is 1 while it sounds; it ends
 * when its 303 has been silent BASS303_IDLE_HOLD samples (the 303 stays warm between notes, as X0X's) */
#define ACID_NONE 0xFFu
#define ACID_VOL 118                              /* the 303's volume pot (-4 dB): its plain note as loud as the engines' */
static bass303_t acid_mem[NACID];
static uint8_t acid_lite;                        /* the overload guard's first step (engine.c ACID_LITE_ON): set between
                                                  * renders, read by every acid render */
#define NACIDP 15
static const uint8_t ACID_PAR[NACIDP] = {TP_CUT, TP_RES, TP_FENV, TP_KTRK, TP_A, TP_D, TP_S, TP_R, TP_E1, TP_E2, TP_E3,
                                         TP_E4, TP_X1, TP_X2, TP_X3};
static const uint8_t ACID_POT[NACIDP] = {BASS303_CUTOFF, BASS303_RESO, BASS303_ENVMOD, BASS303_FBHPF, BASS303_SOFTATK,
                                         BASS303_DECAY, BASS303_ACCDEC, BASS303_AMPDEC, BASS303_WAVE, BASS303_ACCENT,
                                         BASS303_SLIDE, BASS303_TUNE, BASS303_DRIVE, BASS303_DRVTYPE, BASS303_SHAPER};
static const uint8_t ACID_MAX[NACIDP] = {127, 127, 127, 127, 127, 127, 127, 127, 1, 127, 127, 127, 127, 2, 127};
static inline void acid_note(voice_t *v, int note, int vel, int slide)   /* (from synth_note_on) */
{
    v->o[1] = (float)note;
    v->o[2] = vel >= ACID_ACCENT ? 1.0f : 0.0f;
    v->o[3] = slide ? 1.0f : 0.0f;
    v->o[0] = 1.0f;
}
static void acid_chunk(voice_t *v)
{
    bass303_t *b = v->as < NACID ? &acid_mem[v->as] : 0;
    int i;
    if (!b)
        return;
    if (v->o[4] > 0.5f) {
        bass303_init(b);
        bass303_set(b, BASS303_VOLUME, ACID_VOL);
        v->o[4] = 0.0f;
    }
    for (i = 0; i < NACIDP; i++)
        if ((int)v->c.ex[i] != bass303_get(b, ACID_POT[i]))
            bass303_set(b, ACID_POT[i], (int)v->c.ex[i]);
    bass303_pitch(b, v->c.ex[NACIDP]);
}
static __attribute__((noinline)) void acid_run(voice_t *v, float *xl, int m)
{
    bass303_t *b = v->as < NACID && v->o[4] < 0.5f ? &acid_mem[v->as] : 0;
    int i;
    if (!b) {                                    /* no slot (or not set up): silent, the voice free */
        for (i = 0; i < m; i++)
            xl[i] = 0.0f;
        v->amp.stage = ENV_OFF;
        v->amp.level = 0.0f;
        return;
    }
    if (v->o[0] > 0.5f) {
        if (v->o[3] > 0.5f && !b->idle)
            b->gate = 1;                         /* a slide asked for after the last note let go: still a slide */
        bass303_note_on(b, (int)v->o[1], v->o[2] > 0.5f, v->o[3] > 0.5f);
        v->o[0] = 0.0f;
    }
    if (!v->held && b->gate)
        bass303_note_off(b);
    bass303_set_lite(b, acid_lite);
    bass303_render(b, xl, m);
    if (b->idle) {
        v->amp.stage = ENV_OFF;
        v->amp.level = 0.0f;
    }
}

static void eng_chunk(voice_t *v)                /* every chunk: the engines' own slow movements */
{
    switch (v->engine) {
    case EG_RAYON: rayon_chunk(v); break;
    case EG_BELLOWS: organ_chunk(v); break;
    case EG_CANE: cn_chunk(v); break;
    case EG_KNIT: knit_chunk(v); break;
    case EG_VOILE: vo_chunk(v); break;
    case EG_ACID: acid_chunk(v); break;
    default: break;
    }
}
static void eng_prep(voice_t *v, const synth_t *s)
{
    switch (v->engine) {
    case EG_JACQUARD: wt_prep(v); break;
    case EG_RAYON: rayon_prep(v); break;
    case EG_BELLOWS: organ_prep(v); break;
    case EG_SAMPLE: smp_prep(v); break;
    case EG_SLICE: slc_prep(v, s); break;
    case EG_CANE: cn_prep(v); break;
    case EG_VOILE: vo_prep(v); break;
    case EG_ACID: v->c.stereo = 0; break;        /* (its own: acid_chunk) */
    case EG_TULLE: tl_prep(v); break;
    case EG_LACE: lc_prep(v); break;
    case EG_TARTAN: tt_prep(v); break;
    case EG_MULTI: ms_prep(v); break;
    default: knit_prep(v); break;
    }
}
/* (the engines' runs out of line: inlined here, the -O2 build came to 480 B more for the same loops; a call a sub-block) */
static void eng_run(voice_t *v, float *xl, float *xr, int m)
{
    switch (v->engine) {
    case EG_JACQUARD: wt_run(v, xl, xr, m); break;
    case EG_RAYON: rayon_run(v, xl, xr, m); break;
    case EG_BELLOWS: organ_run(v, xl, xr, m); break;
    case EG_SAMPLE:
    case EG_SLICE: smp_run(v, xl, xr, m); break;
    case EG_CANE: cn_run(v, xl, xr, m); break;
    case EG_VOILE: vo_run(v, xl, xr, m); break;
    case EG_ACID: acid_run(v, xl, m); break;
    case EG_TULLE: tl_run(v, xl, xr, m); break;
    case EG_LACE: lc_run(v, xl, xr, m); break;
    case EG_TARTAN: tt_run(v, xl, xr, m); break;
    case EG_MULTI: ms_run(v, xl, xr, m); break;
    default: knit_run(v, xl, xr, m); break;
    }
}

/* the engines whose samples come out the same made m at once (a call's, up to a chunk) as in runs of a sub-block: they follow
 * from the chunk's values and the engine's own state alone. m of them now, the set-up once in place of four times. Lace's
 * only where it cannot end inside the call, tulle's while its envelope cannot, a sample's and a slice's only where nothing
 * is near (smp_on): else 0, nothing done (voice_samples, voice_pieces) */
#define EG_AHEAD (1u << EG_KNIT | 1u << EG_ACID | 1u << EG_BELLOWS | 1u << EG_RAYON | 1u << EG_JACQUARD | 1u << EG_TARTAN | \
                  1u << EG_LACE | 1u << EG_CANE | 1u << EG_VOILE | 1u << EG_SAMPLE | 1u << EG_SLICE | 1u << EG_TULLE)
static int eng_ahead(voice_t *v, float *xl, float *xr, int m)
{
    if (!(EG_AHEAD >> v->engine & 1u))
        return 0;
    if (v->engine == EG_SAMPLE || v->engine == EG_SLICE)
        return smp_on(v, xl, m);
    if (v->engine == EG_TULLE)
        return tl_ahead(v, xl, xr, m);
    if (v->engine == EG_LACE && !lc_steady(v))
        return 0;
    eng_run(v, xl, xr, m);
    return 1;
}

/* ------------------------------------------------------------ the voice --- */
/* (v_on: in line, for the two places that ask it of every voice at every chunk) */
SY_INLINE int v_on(const voice_t *v) { return v->amp.stage != ENV_OFF || v->steal_phase != 0; }
static inline int v_sounding(const voice_t *v) { return v_on(v); }

static float porta_ms(int glide_ms, int porta) { return glide_ms > 0 ? (float)glide_ms : (float)(porta * porta) * 0.125f; }   /* 0 .. 2 s */

/* a preset loaded on a track (synth_sound_new): its voices' next notes start afresh (eng_init: lace's and cane's
 * resonators and lines, ringing on from the last sound, else struck again), the notes ringing left to ring */
static uint8_t trk_sgen[NTRK], voice_sgen[NVOICE];
void synth_sound_new(int trk)
{
    if (trk >= 0 && trk < NTRK)
        trk_sgen[trk]++;
}
static int sound_new(const voice_t *v) { return v->trk < NTRK && voice_sgen[v->vi % NVOICE] != trk_sgen[v->trk]; }
static void voice_start(synth_t *s, voice_t *v, int note, int vel, int glide_ms, uint32_t tag, int held, int in_render)
{
    trk_t *t = &s->t[v->trk];
    float ms = porta_ms(glide_ms, P(s, v->trk, TP_PORTA));
    int eng = P(s, v->trk, TP_ENGINE);
    if (!eg_synth(eng))
        eng = EG_KNIT;
    uint8_t was_as = v->as;
    v->pend_note = 0;                            /* (no choke: CHOKE) */
    v->tws = v->tws_pend;                        /* cane: the slot voice_take kept for this note */
    v->as = v->as_pend;                          /* acid: its 303's */
    v->cost_m = t->cost_m;                       /* (the split's guess: what the track's voices take) */
    if (eng != v->engine || !v_sounding(v) || sound_new(v)) {
        v->engine = (uint8_t)eng;
        eng_init(v);
        voice_sgen[v->vi % NVOICE] = v->trk < NTRK ? trk_sgen[v->trk] : 0;
    } else if (v->engine == EG_ACID && v->as != was_as) {
        v->o[4] = 1.0f;                          /* (another slot: set up afresh) */
    }
    v->note = (uint8_t)note;
    v->tag = tag;
    v->vel = (float)vel * (1.0f / 127.0f);
    v->held = (uint8_t)held;
    v->pitch = (float)note;
    v->pitch_cur = (ms > 0.5f && t->last_pitch > 0.0f) ? t->last_pitch : v->pitch;
    v->glide_k = ms > 0.5f ? 1.0f - fm_expf(-(float)SY_CHUNK * 1000.0f / (ms * SY_SR)) : 1.0f;
    if (!in_render)                              /* a render (the steal) writes nothing the tracks share */
        v->age = s->counter++;
    v->amp.stage = ENV_ATTACK;
    v->flt.stage = ENV_ATTACK;
    v->me[0].stage = v->me[1].stage = ENV_ATTACK;   /* (the mod envelopes from zero) */
    v->me[0].level = v->me[1].level = 0.0f;
    v->tsec = 0.0f;
    if (v->engine == EG_RAYON)                   /* its fall and its tine from the top, every note */
        v->o[5] = v->o[7] = 1.0f;
    if (v->engine == EG_SAMPLE || v->engine == EG_SLICE || v->engine == EG_MULTI) {   /* from the region's (the
                                                  * slice's) start again */
        if (v->engine == EG_SAMPLE)
            smp_xf_free(v);                      /* (a crossing it was in: its cache free) */
        v->o[3] = v->o[4] = 0.0f;
        v->o[6] = v->o[7] = 0.0f;
        if (v->engine == EG_MULTI)
            v->o[13] = 0.0f;                     /* (its region chosen again) */
    }
    if (v->engine == EG_TULLE)                   /* tulle: its grains afresh (tl_run) */
        v->o[2] = 1.0f;
    if (v->engine == EG_LACE)                    /* lace: struck again (its modes ring on: a mallet on a ringing bar) */
        v->o[0] = 0.0f;
    if (v->engine == EG_CANE)                    /* the Braids engines: a strike (Braids' trigger) */
        cn_strike(v, 1);
    else if (v->engine == EG_VOILE)
        vo_strike(v);
    else if (v->engine == EG_ACID)
        acid_note(v, note, vel, glide_ms > 0);
    if (!in_render)
        t->last_pitch = v->pitch;
    v->fresh = 1;
}

static int track_voices(const synth_t *s, int trk)
{
    int i, n = 0;
    for (i = 0; i < s->max_voices; i++)
        n += s->v[i].trk == trk && v_sounding(&s->v[i]);
    return n;
}

/* a track whose voices are cheap (synth_voice_cost: about 3 to 7 units): it may have more of them */
static int trk_light(const synth_t *s, int trk)
{
    switch (P(s, trk, TP_ENGINE)) {
    case EG_KNIT: return P(s, trk, TP_E3) <= 2 && !P2(s, trk, TP_KSYNC) && !P2(s, trk, TP_KSWEEP) &&
                         !P2(s, trk, TP_KCROSS);
    case EG_RAYON: return !P2(s, trk, TP_ROPS);
    case EG_JACQUARD: case EG_BELLOWS: return 1;
    default: return 0;
    }
}
static int trk_cap(const synth_t *s, int trk)     /* the voices one track may have */
{
    int e = P(s, trk, TP_ENGINE);
    return e == EG_TARTAN ? TT_VOICES : SY_MULTI(e) ? MS_VOICES :   /* (tartan: a chord and the last one's tail; each
                                                                     * note four oscillators) */
           trk_light(s, trk) && NVOICE_LIGHT > NVOICE_TRK ? NVOICE_LIGHT : NVOICE_TRK;
}

/* knit's cap (brocade's, whose unison it took): its voices in the pool weigh at most KNIT_POOL, each by its track's
 * unison: ten light ones, six ordinary, five at seven (such a voice costs about two and a half ordinary ones). A voice
 * counts as what it will play (a steal's pending note: its track's engine). */
#define KNIT_POOL 30
static int knit_weight(const synth_t *s, int trk)
{
    return trk_light(s, trk) ? 3 : P(s, trk, TP_E3) >= 7 ? 6 : 5;
}
static int knit_voice(const synth_t *s, const voice_t *v)
{
    if (!v_sounding(v))
        return 0;
    return (v->steal_phase == 1 ? P(s, v->trk, TP_ENGINE) : v->engine) == EG_KNIT;
}
/* and its saws: a voice costs about its unison's count (and one for osc 2), so past KNIT_SAWS in the pool a new note
 * takes the quietest releasing knit voice (a chord change's tails under the new chord: house's pad, four saws a
 * voice, played six voices with them, ~100 % of a core); held notes stay, the voice cap alone takes those */
#define KNIT_SAWS 16
static int knit_saws(const synth_t *s, int trk)
{
    int n = P(s, trk, TP_E3);
    return (n < 1 ? 1 : n > KNIT_MAX ? KNIT_MAX : n) + (P(s, trk, TP_X2) > 0);
}
static int knit_find(const synth_t *s, int trk) /* the knit voice to take when the cap is reached; -1 */
{
    int i, n = 0, saws = 0, best = -1, own = 0, over_cap;
    float quiet = 1e9f;
    uint32_t oldest = 0xFFFFFFFFu;
    for (i = 0; i < s->max_voices; i++)
        if (knit_voice(s, &s->v[i])) {
            n += knit_weight(s, s->v[i].trk);
            saws += knit_saws(s, s->v[i].trk);
        }
    over_cap = n + knit_weight(s, trk) > KNIT_POOL;
    if (!over_cap && saws + knit_saws(s, trk) <= KNIT_SAWS)
        return -1;
    for (i = 0; i < s->max_voices; i++) {        /* releasing first (the quietest), then the track's own oldest */
        const voice_t *v = &s->v[i];
        if (!knit_voice(s, v) || v->steal_phase == 1)
            continue;
        if (v->amp.stage == ENV_RELEASE && v->amp.level < quiet) {
            quiet = v->amp.level;
            best = i;
        }
    }
    if (best >= 0 || !over_cap)                  /* (past the saws alone, none releasing: a free voice after all) */
        return best;
    for (i = 0; i < s->max_voices; i++) {
        const voice_t *v = &s->v[i];
        int mine = v->trk == trk;
        if (!knit_voice(s, v) || v->steal_phase == 1 || (own && !mine))
            continue;
        if ((mine && !own) || v->age < oldest) {
            oldest = v->age;
            best = i;
            own = mine;
        }
    }
    if (best < 0)                                /* all of them fading for a note already: the newest of */
        for (i = 0; i < s->max_voices; i++)      /* those waits for this note instead */
            if (knit_voice(s, &s->v[i]) && (best < 0 || s->v[i].age > s->v[best].age))
                best = i;
    return best;
}

/* cane's cap: its waveguides play from CN_SLOTS line slots (dsp/braids.h cn_mem), so at most CN_SLOTS of its
 * voices: one that plays cane (sounding) or will (a steal's pending note that voice_take kept a slot for). Tulle's the
 * same way, CN_SLOTS slots of its own (tl_mem), and lace (lc_mem): eg says which engine's slots */
static inline int sl_engine(int e) { return e == EG_CANE || e == EG_TULLE || e == EG_LACE; }
static int cn_voice(const voice_t *v, int eg)
{
    return (v->engine == eg && v_sounding(v)) || (v->steal_phase == 1 && v->tws_pend != CN_NONE && v->tws_eng == eg);
}
static int cn_holds(const voice_t *v, int j, int eg)   /* the voice plays from eg's slot j, or will */
{
    return (v->engine == eg && v_sounding(v) && v->tws == j) ||
           (v->steal_phase == 1 && v->tws_pend == j && v->tws_eng == eg);
}
static int cn_find(const synth_t *s, int trk, int eg)   /* the voice of eg to take when its cap is reached; -1 */
{
    int i, n = 0, best = -1, own = 0;
    float quiet = 1e9f;
    uint32_t oldest = 0xFFFFFFFFu;
    for (i = 0; i < NVOICE; i++)
        n += cn_voice(&s->v[i], eg);
    if (n < CN_SLOTS)
        return -1;
    for (i = 0; i < NVOICE; i++) {               /* releasing first (the quietest), then the track's own oldest */
        const voice_t *v = &s->v[i];
        if (!cn_voice(v, eg) || v->steal_phase == 1)
            continue;
        if (v->amp.stage == ENV_RELEASE && v->amp.level < quiet) {
            quiet = v->amp.level;
            best = i;
        }
    }
    if (best >= 0)
        return best;
    for (i = 0; i < NVOICE; i++) {
        const voice_t *v = &s->v[i];
        int mine = v->trk == trk;
        if (!cn_voice(v, eg) || v->steal_phase == 1 || (own && !mine))
            continue;
        if ((mine && !own) || v->age < oldest) {
            oldest = v->age;
            best = i;
            own = mine;
        }
    }
    if (best < 0)                                /* all of them fading for a note already: the newest waits */
        for (i = 0; i < NVOICE; i++)
            if (cn_voice(&s->v[i], eg) && (best < 0 || s->v[i].age > s->v[best].age))
                best = i;
    return best;
}
/* the slot for a cane note on voice vi: its own when it plays cane now (the note follows on its lines), else
 * one no other voice holds (cn_find made sure there is one); CN_NONE when the track is not cane */
static void cn_reserve(synth_t *s, int vi, int trk)
{
    voice_t *v = &s->v[vi];
    int j, i, eg = P(s, trk, TP_ENGINE);
    v->tws_pend = CN_NONE;
    if (!sl_engine(eg))
        return;
    v->tws_eng = (uint8_t)eg;
    if (v->engine == eg && v_sounding(v) && v->tws < CN_SLOTS) {
        v->tws_pend = v->tws;
        return;
    }
    for (j = 0; j < CN_SLOTS; j++) {
        int used = 0;
        for (i = 0; i < NVOICE && !used; i++)
            used = i != vi && cn_holds(&s->v[i], j, eg);
        if (!used) {
            v->tws_pend = (uint8_t)j;
            return;
        }
    }
}

/* acid's cap: NACID 303s (acid_mem), as cane's slots: a voice that plays acid (sounding) or will (a steal's pending note
 * that voice_take kept a slot for) */
static int acid_voice(const voice_t *v)
{
    return (v->engine == EG_ACID && v_sounding(v)) || (v->steal_phase == 1 && v->as_pend != ACID_NONE);
}
static int acid_holds(const voice_t *v, int j)
{
    return (v->engine == EG_ACID && v_sounding(v) && v->as == j) || (v->steal_phase == 1 && v->as_pend == j);
}
static int acid_find(const synth_t *s, int trk)  /* the acid voice to take when every 303 plays; -1 */
{
    int i, n = 0, best = -1, own = 0;
    uint32_t oldest = 0xFFFFFFFFu;
    for (i = 0; i < NVOICE; i++)
        n += acid_voice(&s->v[i]);
    if (n < NACID)
        return -1;
    for (i = 0; i < NVOICE; i++) {               /* let go first (the oldest), then the track's own, then the oldest */
        const voice_t *v = &s->v[i];
        if (acid_voice(v) && v->steal_phase != 1 && v->amp.stage == ENV_RELEASE && v->age < oldest) {
            oldest = v->age;
            best = i;
        }
    }
    if (best >= 0)
        return best;
    for (i = 0; i < NVOICE; i++) {
        const voice_t *v = &s->v[i];
        int mine = v->trk == trk;
        if (!acid_voice(v) || v->steal_phase == 1 || (own && !mine))
            continue;
        if ((mine && !own) || v->age < oldest) {
            oldest = v->age;
            best = i;
            own = mine;
        }
    }
    if (best < 0)                                /* all of them fading for a note already: the newest waits */
        for (i = 0; i < NVOICE; i++)
            if (acid_voice(&s->v[i]) && (best < 0 || s->v[i].age > s->v[best].age))
                best = i;
    return best;
}
static void acid_reserve(synth_t *s, int vi, int trk)   /* the slot for an acid note on voice vi (cn_reserve's way) */
{
    voice_t *v = &s->v[vi];
    int j, i;
    v->as_pend = ACID_NONE;
    if (P(s, trk, TP_ENGINE) != EG_ACID)
        return;
    if (v->engine == EG_ACID && v_sounding(v) && v->as < NACID) {
        v->as_pend = v->as;
        return;
    }
    for (j = 0; j < NACID; j++) {
        int used = 0;
        for (i = 0; i < NVOICE && !used; i++)
            used = i != vi && acid_holds(&s->v[i], j);
        if (!used) {
            v->as_pend = (uint8_t)j;
            return;
        }
    }
}

/* the load check at a note's start (the FM-1's: there each track knows its voices' measured time): a free voice
 * adds the track's cost to this block's predicted load, scaled by LOAD_SHARE (the two cores share the voices); one
 * that would take it past LOAD_ADMIT % takes the quietest release tail instead (find_voice). The overload guard
 * (engine.c) only sees a block once it has overrun: a chord change's new voices could. 80 until 2026-12-14, set when one
 * block over 100 % was a dropout (pop's chord change, 2026-11-14); since then the render runs a block ahead
 * (audio_ahead), and at 80 a song averaging 81 % lost ~25 tails a second. While Bluetooth audio plays it stays 80: its
 * encoder and radio take their share, and at 92 the song missed 129 blocks a minute (made up later: fm1-base
 * bt_catch.c) against 39, and the screen stood still longer */
#define LOAD_ADMIT 92.0f
#define LOAD_ADMIT_BT 80.0f
static float load_admit = LOAD_ADMIT;
#define LOAD_SHARE 0.6f
void synth_load_hint(synth_t *s, uint32_t pct, int bt)
{
    s->load_pred = (float)pct;
    load_admit = bt ? LOAD_ADMIT_BT : LOAD_ADMIT;
}
static float load_add(const synth_t *s, int trk)
{
    return s->t[trk].cost_m * (100.0f / 544.0f) * LOAD_SHARE;   /* (ticks a frame; 544 a frame's budget) */
}

/* a voice for a new note: a free one (inside the load check); else the track's oldest if it holds NVOICE_TRK
 * already; else the quietest releasing; else the oldest of all. A stolen voice fades out first (up to 6 ms). knit and cane
 * first keep to their own caps (knit_find, cn_find). */
#if FM1B_SD
/* voice i (a card voice) found no room for its ring: the quietest fading card voice holding one (else the oldest) choked (~8 ms), its ring then
 * free (synth_cs_rings), unless as many are choking already as voices wait for one (each waiting note gets its ring a
 * block or two later, within its start in flash). A note stolen, never one cut to its start and then silence
 * (2026-12-06, the user) */
static void cs_ring_steal(synth_t *s, int i, int why)
{
    int best = -1, wait = 0, coming = 0, brel = 0;
    for (int j = 0; j < NVOICE; j++) {
        const voice_t *o = &s->v[j];
        if (o->amp.stage == ENV_OFF && !o->steal_phase)
            continue;
        if (cs_at[j] < 0)
            wait += smp_cs[j].src != 0;
        else if (o->pend_note >= CHOKE_CARD)
            coming++;                            /* (a ring on its way) */
        else if (j != i) {                       /* a fading voice first, the quietest of them; else the oldest held */
            const int rel = o->amp.stage == ENV_RELEASE || (o->tag & MS_REL_TAG);   /* (a release region's: first) */
            if (best < 0 || rel > brel ||
                (rel == brel && (rel ? o->amp.level < s->v[best].amp.level : o->age < s->v[best].age))) {
                best = j;
                brel = rel;
            }
        }
    }
    if (best < 0 || coming >= wait)
        return;
    voice_t *o = &s->v[best];
    if (o->steal_phase == 1) {                   /* (fading for a note that waits: that note never starts) */
        o->steal_phase = 0;
        o->sg_step = 0.0f;
    }
    o->held = 0;
    o->amp.stage = ENV_RELEASE;
    o->pend_note = CHOKE_CARD;
    synth_notes_cut[why]++;
}
#endif
static int find_voice(synth_t *s, int trk)
{
    int i, best = -1, over, free = -1;
    float quiet = 1e9f, add;
    uint32_t oldest = 0xFFFFFFFFu;
    if (P(s, trk, TP_ENGINE) == EG_KNIT && (best = knit_find(s, trk)) >= 0)
        return best;
    if (sl_engine(P(s, trk, TP_ENGINE)) && (best = cn_find(s, trk, P(s, trk, TP_ENGINE))) >= 0)
        return best;
    if (P(s, trk, TP_ENGINE) == EG_ACID && (best = acid_find(s, trk)) >= 0)
        return best;
    if (track_voices(s, trk) >= trk_cap(s, trk)) {
        for (i = 0; i < s->max_voices; i++)
            if (s->v[i].trk == trk && v_sounding(&s->v[i]) && s->v[i].steal_phase == 0 && s->v[i].age < oldest) {
                oldest = s->v[i].age;
                best = i;
            }
        if (best >= 0) {
            SY_CUT(SC_TRACK, v_sounding(&s->v[best]));
            return best;
        }
    }
    for (i = 0; i < s->max_voices; i++)          /* (one pass: the first free voice, the quietest tail) */
        if (!v_sounding(&s->v[i])) {
            if (free < 0)
                free = i;
        } else if (s->v[i].amp.stage == ENV_RELEASE && s->v[i].steal_phase == 0 && s->v[i].amp.level < quiet) {
            quiet = s->v[i].amp.level;
            best = i;
        }
    /* a free voice, unless the load check says over and a release tail can make room (a held note is never cut for
     * the load); else the quietest tail, as a full pool does */
    add = load_add(s, trk);
    over = free >= 0 && best >= 0 && add > 0.0f && s->load_pred > 0.0f && s->load_pred + add > load_admit;
    if (free >= 0 && !over) {
        s->load_pred += add;
        return free;
    }
    if (best >= 0) {
        synth_load_steals += (uint32_t)over;
        SY_CUT(SC_ALL, 1);
        return best;
    }
    for (i = 0; i < s->max_voices; i++)
        if (s->v[i].steal_phase == 0 && s->v[i].age < oldest) {
            oldest = s->v[i].age;
            best = i;
        }
    SY_CUT(SC_ALL, 1);
    if (best >= 0)
        return best;
    for (i = 0, oldest = 0xFFFFFFFFu; i < s->max_voices; i++)
        if (s->v[i].age < oldest) {
            oldest = s->v[i].age;
            best = i;
        }
    return best >= 0 ? best : 0;
}

/* voice_chunk's work in parts, and what the chunks of one stretch tell the next (voice_render): the parts still to do. The
 * track's knobs, locks, performance offsets and bus stand still within a stretch (synth_prepare, the sequencer and the
 * notes come between two), so a part done once stands until something else of its own moves: a glide on its way, the LFO
 * or the shared LFO on it (off, g: by_off, by_g the parts they reach), the gain slot (lg). All of them: a stretch's first
 * chunk, a fresh or stolen voice, a mod envelope running. bend, oct: the pitch's part that stands with them, cents; wow:
 * whether the track's bus has the voices' wow. CK_LIVE: something a chunk makes anyway moves (trk_t live, the wow, a glide
 * on its way), so the next may not be passed by. rest: the dry gains are where they go (gains_rest), until voice_knobs runs */
enum { CK_KNOBS = 1, CK_ENVS = 2, CK_FILTER = 4, CK_GAINS = 8, CK_PAGES = 16, CK_ACID = 32, CK_CHAR = 64, CK_ALL = 127,
       CK_LIVE = 128 };
typedef struct { uint32_t todo, by_off, by_g; float off, g, lg, bend, oct; int wow, rest; } chunks_t;
static void voice_chunk(synth_t *s, voice_t *v, chunks_t *ch);
static void voice_config_now(synth_t *s, voice_t *v)   /* a voice started mid-chunk: its parameters now */
{
    chunks_t ch;
    ch.todo = CK_ALL;
    v->ck = (uint8_t)(v->ck - 1);                /* voice_chunk takes the slot the boundary read */
    v->nchunk = (uint8_t)(v->nchunk - 1);
    voice_chunk(s, v, &ch);
}

static void voice_take(synth_t *s, int vi, int trk, int note, int vel, int glide_ms, uint32_t tag)
{
    voice_t *v = &s->v[vi];
    cn_reserve(s, vi, trk);
    acid_reserve(s, vi, trk);
    if (!v_sounding(v)) {
        int i;
        v->trk = (uint8_t)trk;
        v->steal_gain = 1.0f;
        v->steal_phase = 0;
        v->amp.level = v->flt.level = 0.0f;
        for (i = 0; i < 8; i++)
            v->f[i] = 0.0f;
        for (i = 0; i < 8; i++)
            v->cz[i] = 0.0f;
        for (i = 0; i < 4; i++)
            v->hp[i] = 0.0f;
        v->amp_cur = 0.0f;
        v->glc = v->grc = 0.0f;
        voice_start(s, v, note, vel, glide_ms, tag, 1, 0);
        v->fresh |= 2;                           /* configured by its render (synth_render), on its core */
    } else {                                     /* fade the old note out, then start (voice_steal) */
        v->pend_note = (uint8_t)note;
        v->pend_vel = (uint8_t)vel;
        v->pend_tag = tag;
        v->pend_glide = (int16_t)(glide_ms > 32767 ? 32767 : glide_ms);
        v->pend_held = 1;
        v->trk = (uint8_t)trk;                   /* the track's from now: its note off finds it */
        v->steal_phase = 1;
        v->age = s->counter++;
    }
}

/* ---------------------------------------------------------------- notes --- */
static inline int trk_vmode(const synth_t *s, int trk)   /* the Play page's mode; acid: legato, always (one 303) */
{
    return P(s, trk, TP_ENGINE) == EG_ACID ? VM_LEGATO : P(s, trk, TP_VMODE);
}
/* a regular (not free) wave or drift LFO restarts on every note of its track */
static void lfo_retrigger(synth_t *s, int trk)
{
    trk_t *t = &s->t[trk];
    int type = P(s, trk, TP_LTYPE);
    if (!tp_lfo_aims(type) ||
        lfo_value(s, trk, TP_LDEST, type) >= (P(s, trk, TP_ENGINE) == EG_MIDI ? 1 : LD_FREE))
        return;
    t->lfo_ph = 0.0f;
    if (type == LT_DRIFT) {
        t->lfo_sh = frand(&t->rng);
        t->lfo_sm = t->lfo_sh;
    }
}

void synth_note_on(synth_t *s, int trk, int note, int vel, int glide_ms, uint32_t tag)
{
    trk_t *t = 0;
    int mode, vi, set_mono = 0;
    if (trk < 0 || trk >= NTRK || note < 0 || note > 127)
        return;
    if (vel < 1)
        vel = 1;
    if (vel > 127)
        vel = 127;
#if FM1B_SD
    if (tag & MS_REL_TAG)
        goto take;
#endif
    if (!eg_synth(P(s, trk, TP_ENGINE))) {
        if (P(s, trk, TP_ENGINE) == EG_MIDI)
            lfo_retrigger(s, trk);               /* (its LFO: engine.c sends it) */
        return;                                  /* dsp/drumline.c plays a kit's; a MIDI track's go out only */
    }
    t = &s->t[trk];
    mode = trk_vmode(s, trk);
    lfo_retrigger(s, trk);
    t->pb_snap = 1;
    if (mode == VM_POLY) {
        /* cane: a string struck again at its pitch stops ringing first (the user: rapid notes lost their attack, the
         * new pluck under the old one, as loud: a string re-plucked damps what it was doing). slice: a slice hit again
         * cuts its last hit, the others ring on (poly, retriggered: the user, 2026-12-06; one slice's copies piled
         * up). ~8 ms */
        for (int i = 0; i < s->max_voices; i++) {
            voice_t *o = &s->v[i];
            if (o->trk == trk && o->note == note && (o->engine == EG_CANE || o->engine == EG_SLICE) && v_sounding(o) &&
                o->steal_phase == 0) {
                o->held = 0;
                o->amp.stage = ENV_RELEASE;
                o->pend_note = CHOKE;
            }
        }
        goto take;
    }
    {   /* mono / legato: one voice, a stack of held notes */
        int i, k = -1;
        voice_t *v = t->mono_voice >= 0 ? &s->v[t->mono_voice] : 0;
        for (i = 0; i < t->mono_n; i++)
            if (t->mono_note[i] == note)
                k = i;
        if (k < 0 && t->mono_n < 8) {
            t->mono_note[t->mono_n] = (uint8_t)note;
            t->mono_vel[t->mono_n] = (uint8_t)vel;
            t->mono_tag[t->mono_n] = tag;
            t->mono_n++;
        }
        if (v && v->trk == trk && v_sounding(v) && v->steal_phase == 0) {
            int was_held = v->held, was_rel = v->amp.stage == ENV_RELEASE;
            float ms = porta_ms(glide_ms, P(s, trk, TP_PORTA));
            v->note = (uint8_t)note;
            v->tag = tag;
            v->vel = (float)vel * (1.0f / 127.0f);
            v->held = 1;
            v->pitch = (float)note;
            v->glide_k = ms > 0.5f ? 1.0f - fm_expf(-(float)SY_CHUNK * 1000.0f / (ms * SY_SR)) : 1.0f;
            t->last_pitch = v->pitch;
            if (mode != VM_LEGATO || !was_held || v->amp.stage == ENV_RELEASE) {   /* legato: only from silence */
                v->amp.stage = ENV_ATTACK;       /* retrigger from the level now (retrig: from zero, the amp's ramp
                                                  * there over a sub-block) */
                v->flt.stage = ENV_ATTACK;
                v->me[0].stage = v->me[1].stage = ENV_ATTACK;
                if (mode == VM_RETRIG)
                    v->amp.level = v->flt.level = v->me[0].level = v->me[1].level = 0.0f;
                v->tsec = 0.0f;
                if (v->engine == EG_RAYON)
                    v->o[5] = v->o[7] = 1.0f;
                if (v->engine == EG_SAMPLE || v->engine == EG_MULTI)
                    smp_retrigger(v);
                if (v->engine == EG_MULTI)
                    v->o[13] = 0.0f;             /* (its region chosen again, for the new note) */
                if (v->engine == EG_SLICE)
                    slc_retrigger(v);
                if (sound_new(v)) {              /* (another sound since: afresh) */
                    eng_init(v);
                    voice_sgen[v->vi % NVOICE] = trk_sgen[v->trk];
                } else if (v->engine == EG_LACE) /* struck again, its modes ringing on */
                    v->o[0] = 0.0f;
                if (v->engine == EG_CANE)        /* the lines as they are, the exciter again */
                    cn_strike(v, 0);
                else if (v->engine == EG_VOILE)
                    vo_strike(v);
            }
            if (v->engine == EG_ACID)            /* the 303: a note held still slides (its own legato), and one
                                                  * with a glide (the step's trick, the arp's) slides anyway */
                acid_note(v, note, vel, (was_held && !was_rel) || glide_ms > 0);
            return;
        }
        if (v && v->trk == trk && v->steal_phase == 1) {   /* its voice still fading out what it took over: the note
                                                  * it starts is this one (a second voice took it, and the first,
                                                  * its steal done, held its note for good: every chord on a mono
                                                  * track under the load guard's steals, 2026-12-04) */
            v->pend_note = (uint8_t)note;
            v->pend_vel = (uint8_t)vel;
            v->pend_tag = tag;
            v->pend_glide = (int16_t)(glide_ms > 32767 ? 32767 : glide_ms);
            v->pend_held = 1;
            return;
        }
        set_mono = 1;
    }
take:
    vi = find_voice(s, trk);
    if (set_mono)
        t->mono_voice = (int8_t)vi;
    voice_take(s, vi, trk, note, vel, glide_ms, tag);
}

static void voice_release(voice_t *v)
{
    v->held = 0;
    if (v->amp.stage != ENV_OFF && v->amp.stage != ENV_RELEASE) {
        v->amp.stage = ENV_RELEASE;
        v->flt.stage = v->me[0].stage = v->me[1].stage = ENV_RELEASE;
    }
}

/* a key let go: the release; a slice plays on to its gate's end (the LENGTH knob is how much of it plays, whatever the
 * note's length: slices on the steps play through as the break did), but with PLAY MODE gated (TP_SLGATED) */
static void key_release(synth_t *s, voice_t *v)
{
    if (v->engine == EG_SLICE && v->amp.stage != ENV_RELEASE && !s->par[v->trk][TP_SLGATED])
        v->held = 0;
    else
        voice_release(v);
}

void synth_note_off(synth_t *s, int trk, uint32_t tag)
{
    trk_t *t;
    int i;
    if (trk < 0 || trk >= NTRK)
        return;
    t = &s->t[trk];
    for (i = 0; i < t->mono_n; i++)              /* the mono stack (kept in every mode: harmless in poly) */
        if (t->mono_tag[i] == tag) {
            int j;
            for (j = i; j < t->mono_n - 1; j++) {
                t->mono_note[j] = t->mono_note[j + 1];
                t->mono_vel[j] = t->mono_vel[j + 1];
                t->mono_tag[j] = t->mono_tag[j + 1];
            }
            t->mono_n--;
            break;
        }
    if (trk_vmode(s, trk) != VM_POLY && t->mono_voice >= 0) {
        voice_t *v = &s->v[t->mono_voice];
        if (v->trk != trk || v->tag != tag || !v->held || v->steal_phase == 1)
            goto poly;                           /* (a key held since the mode was poly: its own voice's) */
        if (t->mono_n > 0) {                     /* back to the note still held */
            int k = t->mono_n - 1;
            v->note = t->mono_note[k];
            v->tag = t->mono_tag[k];
            v->pitch = (float)v->note;
            t->last_pitch = v->pitch;
            if (v->engine == EG_ACID)            /* (sliding back to it) */
                acid_note(v, v->note, t->mono_vel[k], 1);
        } else {
            key_release(s, v);
        }
        return;
    }
poly:;
    int rn = -1, rv = 0, ri = 0;                 /* (a multi note let go: its release region, if it has one) */
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        if (v->trk != trk)
            continue;
        if (v->held && v->tag == tag && v->steal_phase != 1) {
            key_release(s, v);
            if (SY_MULTI(v->engine) && !(tag & MS_REL_TAG) && rn < 0) {
                rn = v->note;
                rv = (int)(v->vel * 127.0f + 0.5f);
                ri = (int)(v->c.ek[0] + 0.5f);
            }
        }
        if (v->steal_phase == 1 && v->pend_tag == tag)
            v->pend_held = 0;                    /* let go before its steal finished: just its release */
    }
#if FM1B_SD
    if (rn >= 0 && ms_has_rel(ri, rn))
        synth_note_on(s, trk, rn, rv, 0, MS_REL_TAG | tag);
#else
    (void)rv;
    (void)ri;                                    /* (the standard build: no multi engine) */
#endif
}

void synth_cut(synth_t *s)
{
    int i, j;
    synth_all_off(s, -1);
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        v->amp.stage = v->flt.stage = ENV_OFF;
        v->amp.level = v->flt.level = 0.0f;
        v->steal_phase = 0;
        v->steal_gain = 1.0f;
        v->amp_cur = v->amp_step = v->glc = v->grc = v->gl_step = v->gr_step = 0.0f;
        for (j = 0; j < 8; j++)
            v->f[j] = v->cz[j] = 0.0f;
        eng_init(v);                             /* (o[]: the engine's state; a crossfade's cache free) */
    }
}
static void synth_trk_mask(const synth_t *s, int trk, uint32_t m[4], int held)   /* held: no release tails */
{
    m[0] = m[1] = m[2] = m[3] = 0;
    for (int i = 0; i < NVOICE; i++) {
        const voice_t *v = &s->v[i];
        if (v->trk == trk && (!held || (v->held && !(v->tag & MS_REL_TAG))) && v_sounding(v) && v->steal_phase == 0
            && v->pend_note < CHOKE_CARD && v->note < 128)
            m[v->note >> 5] |= 1u << (v->note & 31);
    }
}
#if FM1B_SD
void synth_trk_notes(const synth_t *s, int trk, uint32_t m[4])   /* (the multi page's keyboard) the keys track trk
                                                  * sounds, held or ringing out: bit n of m for note n */
{
    synth_trk_mask(s, trk, m, 0);
}
#endif
void synth_trk_held(const synth_t *s, int trk, uint32_t m[4]) { synth_trk_mask(s, trk, m, 1); }
#ifdef PLAT_HOST
int synth_held_trk(const synth_t *s, int trk)    /* (the simulator's heldT) track trk's voices held: a key or a step
                                                  * down, or waiting to be once a steal ends */
{
    int n = 0;
    for (int i = 0; i < NVOICE; i++) {
        const voice_t *v = &s->v[i];
        n += v->trk == trk && v_sounding(v) && (v->steal_phase == 1 ? v->pend_held : v->held);
    }
    return n;
}
#endif
void synth_all_off(synth_t *s, int trk)
{
    int i;
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        if (trk >= 0 && v->trk != trk)
            continue;
        voice_release(v);
        if (v->steal_phase == 1)
            v->pend_held = 0;
    }
    for (i = 0; i < NTRK; i++)
        if (trk < 0 || i == trk) {
            s->t[i].mono_n = 0;
            s->t[i].mono_voice = -1;
        }
}

void synth_choke_all(synth_t *s)
{
    synth_all_off(s, -1);
    for (int i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        if (!v_sounding(v))
            continue;
        if (v->steal_phase == 1) {               /* (fading for a note that waits: that note never starts) */
            v->steal_phase = 0;
            v->sg_step = 0.0f;
        }
        v->held = 0;
        if (v->amp.stage != ENV_OFF)
            v->amp.stage = ENV_RELEASE;
        v->pend_note = CHOKE;                    /* (its release ~8 ms: voice_config) */
    }
}

void synth_bend(synth_t *s, int trk, int cents)
{
    if (trk >= 0 && trk < NTRK)
        s->t[trk].bend_c = (int16_t)(cents < -32000 ? -32000 : cents > 32000 ? 32000 : cents);
}
perf_t *synth_perf(synth_t *s, int trk) { return &s->t[trk < 0 ? 0 : trk >= NTRK ? NTRK - 1 : trk].perf; }
void synth_lock(synth_t *s, int trk, int param, int val)
{
    int i = lock_at(param);
    if (trk >= 0 && trk < NTRK && i >= 0)
        s->t[trk].lock[i] = (uint8_t)(val < 0 ? 0 : val > 255 ? 255 : val);
}
int synth_lock_value(const synth_t *s, int trk, int param)
{
    int i = lock_at(param);
    if (trk < 0 || trk >= NTRK || i < 0 || s->t[trk].lock[i] == LOCK_NONE)
        return -1;
    return s->t[trk].lock[i];
}
void synth_tempo(synth_t *s, float bpm) { s->bpm = bpm < 20.0f ? 20.0f : bpm > 400.0f ? 400.0f : bpm; }
void synth_acid_lite(synth_t *s, int on)
{
    (void)s;
    acid_lite = (uint8_t)(on != 0);
    tl_lite = (uint8_t)(on != 0);                /* (and tulle's grains, fewer: TL_LITE_HALF a core) */
}
void synth_limit(synth_t *s, int max_voices)
{
    s->max_voices = (uint8_t)(max_voices < 1 ? 1 : max_voices > NVOICE ? NVOICE : max_voices);
}
/* a voice's cost in units of ~1.1 % of a block: on the FM-1 its measured time (or, a note just started, its track's
 * voices' and a unit for its set-up); else, and in the simulator (its samples the same every run), the model below */
#define COST_TICKS_UNIT 5.98f                    /* 1.1 % of 544 clock ticks, a frame's time */
static __attribute__((noinline)) int voice_model(const voice_t *v);
static inline int voice_cost(const voice_t *v)   /* (v sounding) */
{
#ifndef PLAT_HOST
    if (v->cost_m > 0.0f) {
        int u = (int)(v->cost_m * (1.0f / COST_TICKS_UNIT) + 0.5f) + (v->fresh & 2 ? 1 : 0);
        return u < 1 ? 1 : u > 40 ? 40 : u;
    }
#endif
    return voice_model(v);
}
int synth_voice_cost(const synth_t *s, int vi) { return v_sounding(&s->v[vi]) ? voice_cost(&s->v[vi]) : 0; }
static int voice_model(const voice_t *v)
{
    if (v->engine == EG_CANE || v->engine == EG_VOILE) {   /* by the model (braids.h) */
        int md = v->c.ex[19] > 0.0f ? (int)v->c.ex[19] : 0;
        return v->engine == EG_CANE ? CN_COST[md < NCANE ? md : 0] : VO_COST[md < NVOILE ? md : 0];
    }
    if (v->engine == EG_BELLOWS)
        return 5;                                /* (the FM-1, tools/measure_load.sh 2026-10-18: a quarter above the rest) */
    if (v->engine == EG_KNIT)                    /* (the FM-1, tools/preset_prof.py 2026-10-19: 3 and a unit and
                                                  * a half a unison voice, a unit an extra; clamped: a voice started
                                                  * this block holds its last engine's values until its first chunk) */
        return 3 + (int)(1.5f * fm_clampf(v->c.ex[2], 1.0f, (float)KNIT_MAX)) + (v->c.ex[14] > 0.0f) +
               (v->c.ex[16] > 0.0f || v->c.ex[17] > 0.0f) +
               (v->ksync || v->ksweep || v->kcross ? 3 : 0) +   /* (the Mod page: the FM-1, 2026-11-23: a synced
                                                  * voice 7.5 % of a core, plain knit's 3 %; cross 9 %, its unison's
                                                  * voices each the full path) */
               (v->kcross ? 2 + (int)(1.5f * fm_clampf(v->c.ex[2], 1.0f, (float)KNIT_MAX)) : 0) +
               (v->kanalog != 0);                /* (analog: its low-pass and saturation, an estimate) */
    if (v->engine == EG_RAYON)                   /* (the FM-1, 2026-10-19: a quarter above an ordinary voice; with ops
                                                  * 3 and 4, 2026-11-23: 6.5 .. 7 % of a core a voice, the pair's 4.4) */
        return v->c.ex[16] > 0.0f ? 8 : 5;
    if (v->engine == EG_TULLE)                   /* (the FM-1, 2026-11-23: about 2 % of a core a grain, read a block at
                                                  * a time: 3 units each, its overlap sounding) */
        return 2 + 3 * (int)(fm_clampf(v->c.ex[15], 1.0f, (float)TL_VOICE_MAX) + 0.5f);
    if (v->engine == EG_LACE)                    /* (the host's count against rayon's 5, 2026-11-23: struck about 6; the
                                                  * bow's a sample at a time, an estimate; not yet the FM-1's) */
        return (int)v->c.ex[3] == LX_BOW ? 8 : 6;
    if (v->engine == EG_TARTAN) {                /* (the FM-1, 2026-11-23: a chord of four saws 18 % of a block on its
                                                  * core, of sines 15 %, of the harmonic table 24 %: rayon's 7.9 % is 5) */
        const uint8_t *ws = TT_WAVES[(int)v->c.ex[4] < TT_NWAVES ? (int)v->c.ex[4] : 0];
        int n = (ws[0] != TW_OFF) + (ws[1] != TW_OFF) + (ws[2] != TW_OFF) + (ws[3] != TW_OFF);
        return 3 + 2 * n + (ws[0] == TW_WT ? n : 0);
    }
    if (v->engine == EG_ACID)
        return 16;                               /* (the FM-1, 2026-10-30: 17 to 19 % of a core, its 303 oversampled
                                                  * twice: a knit unison voice's) */
    return 4;
}
void synth_duck_trigger(synth_t *s, int src)
{
    int i;
    if (s->par[SY_GLFO_TRK][TP_LTYPE] == 1 + GS_PUMP && s->par[SY_GLFO_TRK][TP_LSPEED] == src)
        s->g_sh = 1.0f, s->g_ph = 0.01f;         /* (the shared LFO's pump: its duck, held 10 ms) */
    for (i = 0; i < NTRK; i++)
        if (P(s, i, TP_LTYPE) == LT_PUMP && lfo_value(s, i, TP_LSPEED, LT_PUMP) == src) {
            s->t[i].duck = 1.0f;
            s->t[i].duck_hold = env_seconds((float)lfo_value(s, i, TP_LDEST, LT_PUMP) * (1.0f / 127.0f));
        }
}

void synth_init(synth_t *s, uint8_t (*par)[NTP])
{
    int i, j;
    uint8_t *b = (uint8_t *)s;
    tl_voices = s->v;                            /* (tulle's grains: whose voice still plays them) */
    lfo_was.of = 0;
    for (i = 0; i < (int)sizeof *s; i++)
        b[i] = 0;
    s->par = par;
    s->bpm = 120.0f;
    s->max_voices = NVOICE;
    for (i = 0; i < NTRK; i++) {
        trk_t *t = &s->t[i];
        t->sl[0].at = t->sl[1].at = -1;          /* (no memory) */
        for (j = 0; j < NTP_LOCK + NTP_LOCK2; j++)
            t->lock[j] = LOCK_NONE;
        t->mono_voice = -1;
        t->rng = 0x9E3779B9u * (uint32_t)(i + 1);
        t->ldest = LD_NONE;
        t->me_p[0] = t->me_p[1] = LD_NONE;
        t->me_in[0][0] = t->me_in[1][0] = 0xFFu;   /* (the mod envelopes: made at the first prepare) */
        for (j = 0; j < NCK; j++)
            t->lgain[j] = 1.0f;
    }
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        v->vi = (uint8_t)i;
        v->rng = 0x2545F491u * (uint32_t)(i + 1) + 1u;
        v->steal_gain = 1.0f;
        v->engine = EG_KNIT;
        v->tws = v->tws_pend = CN_NONE;
        for (j = 0; j < 8; j++)
            v->env_in[j] = -1.0f;                /* the caches: nothing made yet */
        v->pan_in = v->pitch_in = -1.0f;
        eng_init(v);
    }
    for (i = 0; i < NTRK; i++)
        synth_peak[i] = 0;
}

/* -------------------------------------------------------------- prepare --- */
static inline float lfo_wave_value(int shape, float ph)   /* square, sine, ramp, saw */
{
    switch (shape & 3) {
    case 0: return ph < 0.5f ? 1.0f : -1.0f;
    case 1: return fm_sin_turns(ph);
    case 2: return 2.0f * ph - 1.0f;
    default: return 1.0f - 2.0f * ph;
    }
}
static inline float lfo_wave_trem(int shape, float ph)    /* sine, saw, exponential, square, blip */
{
    switch (shape) {
    case 1: return 1.0f - 2.0f * ph;
    case 2: return 2.0f * fm_exp2f(-8.0f * ph) - 1.0f;
    case 3: return ph < 0.5f ? 1.0f : -1.0f;
    case 4: return ph < 0.08f ? 1.0f : -1.0f;
    default: return fm_sin_turns(ph);
    }
}

/* the track-level values of every chunk boundary inside the next n frames: the LFO (wave, drift:
 * an offset on its destination; wobble: a gain and a vibrato; pump: a gain), one slot each. The
 * voices read the slots in order as they cross the boundaries. Also the meters. */
/* the shared LFO's rate in Hz: synced to the beat (16 bars .. 1/16), else free */
static float glfo_hz(int v, float bpm)
{
    static const float BEATS[GL_SYNC_N] = {64.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f};
    if (v < GL_SYNC_N)
        return bpm * (1.0f / 60.0f) / BEATS[v];
    return 0.02f * fm_exp2f((float)(v - GL_SYNC_N) * (8.96578428f / 118.0f));   /* 0.02 .. 10 Hz */
}
static float glfo_shape(int sh, float ph, float rnd)
{
    switch (sh) {
    case GS_TRI: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case GS_UP: return 2.0f * ph - 1.0f;
    case GS_DOWN: return 1.0f - 2.0f * ph;
    case GS_SQUARE: return ph < 0.5f ? 1.0f : -1.0f;
    case GS_RANDOM: return rnd;
    default: return fm_sin_turns(ph);
    }
}
void synth_glfo_restart(synth_t *s) { s->g_reset = 1; }
float synth_glfo_now(const synth_t *s) { return s->g_now; }
float synth_duck_now(const synth_t *s, int trk)
{
    return s->t[trk].duck * (float)lfo_value(s, trk, TP_LAMT, P(s, trk, TP_LTYPE)) * (1.0f / 127.0f);
}
void synth_midi_lfo(const synth_t *s, int trk, synth_mlfo_t *o)
{
    const trk_t *t = &s->t[trk];
    const int k = s->nck ? s->nck - 1 : 0;       /* (the block's last chunk; none yet before the first block: the start
                                                  * values, no offset and a gain of 1) */
    o->type = (int16_t)P(s, trk, TP_LTYPE);
    o->dest = t->ldest;
    o->off = t->loff[k];
    o->cents = t->lpitch[k];
    o->gain = t->lgain[k];
    o->lf_in = t->lf_in;
    o->lf_out = t->lf_out;
}
/* the shared LFO over the block's chunks (synth.h GS_*, GD_*): its offset per chunk, which voice_chunk adds to the
 * routed tracks' destination */
static __attribute__((noinline)) void glfo_prepare(synth_t *s, int type)   /* (on: type 1 .. NGS) */
{
    const uint8_t *g = s->par[SY_GLFO_TRK];
    int k;
    float dph, amt;
    if (type == 1 + GS_PUMP) {                    /* a pump: its duck on the tracks' volume (voice_chunk's GD_VOL:
                                                  * 1 + goff / 127 a gain), down by the depth at a hit */
        const float rel = fm_expf(-6.9f * CHUNK_S / env_seconds((float)g[TP_LDEST] * (1.0f / 127.0f)));
        const float depth = (float)g[TP_LAMT] * (1.0f / 127.0f);
        for (k = 0; k < s->nck; k++) {
            if (s->g_ph > 0.0f)
                s->g_ph -= CHUNK_S;
            else
                s->g_sh = fm_flush(s->g_sh * rel);
            s->g_now = -depth * s->g_sh;
            s->goff[k] = s->g_now * 127.0f;
        }
        return;
    }
    if (!(s->g_ph >= 0.0f && s->g_ph < 1.0f))   /* (after a pump: its hold left behind) */
        s->g_ph = 0.0f;
    dph = glfo_hz(g[TP_LSPEED], s->bpm) * CHUNK_S;
    amt = fm_clampf(((float)g[TP_LAMT] - 64.0f) * (127.0f / 63.0f), -127.0f, 127.0f);
    for (k = 0; k < s->nck; k++) {
        float ph = s->g_ph + dph;
        if (ph >= 1.0f) {
            ph -= 1.0f;
            if (!s->g_rng)
                s->g_rng = 0x9E3779B9u;
            s->g_sh = 2.0f * (float)(xs(&s->g_rng) >> 8) * (1.0f / 16777216.0f) - 1.0f;   /* a fresh step a cycle */
        }
        s->g_ph = ph;
        s->g_now = glfo_shape(type - 1, ph, s->g_sh);
        s->goff[k] = s->g_now * amt;
    }
}
/* MOD VIEW's values (synth.h synth_mod) from voice v of track trk, the block's first chunk's LFOs: what voice_chunk
 * adds, as it adds it (the LFO's fade envelope by the voice's time). None sounding (v 0): what moves the track's sound
 * anyway, the free-running LFO (synth_prepare runs it with or without voices; no fade) and the shared LFO; no
 * envelopes, and a regular LFO nothing (it waits for a note) */
static void mod_publish(const synth_t *s, const voice_t *v, int trk)
{
    static const int8_t GD_TP[NGD] = {TP_CUT, TP_RES, -1, TP_PAN, -1, TP_SEND1, TP_SEND2, TP_CAMT};
    volatile synth_mod_t *m = &synth_mod;
    const trk_t *t = &s->t[trk];
    const uint8_t *gp = s->par[SY_GLFO_TRK];
    int gd = ((gp[TP_LX] & 15) | (gp[TP_LX2] & 15) << 4) >> trk & 1 ? glfo_dest(gp) : -1;
    float lenv = 1.0f, lo, cut;
    m->ast = m->fst = m->mst[0] = m->mst[1] = 0;
    m->mp[0] = m->mp[1] = -1;
    if (!v) {
        if (lfo_value(s, trk, TP_LDEST, P(s, trk, TP_LTYPE)) < LD_FREE)
            lenv = 0.0f;
    } else if (t->lf_in > 0.0f)
        lenv = fm_minf(v->tsec / t->lf_in, 1.0f);
    else if (t->lf_out > 0.0f)
        lenv = fm_maxf(1.0f - v->tsec / t->lf_out, 0.0f);
    lo = t->loff[0] * lenv;
    cut = (t->ldest == TP_CUT ? lo : 0.0f) + (gd == GD_CUT ? s->goff[0] : 0.0f);
    if (v && v->engine != EG_ACID)               /* (the 303's envelope is its own) */
        cut += v->flt.level * v->c.fenv_oct * (127.0f / 8.64385619f);
    for (int k = 0; v && k < 2; k++) {          /* the mod envelopes: what each adds to its knob now (a cutoff's: cut) */
        const float o = v->me[k].level * t->me_amt[k];
        if (t->me_p[k] != LD_NONE) {             /* (the Mod Env pages' dot: only one that runs) */
            m->mst[k] = v->me[k].stage;
            m->mlv[k] = v->me[k].level;
        }
        if (t->me_p[k] == TP_CUT)
            cut += o;
        else if (t->me_p[k] >= 0 && o != 0.0f) {
            m->mp[k] = t->me_p[k];
            m->moff[k] = o;
        }
    }
    m->cut = cut;
    m->loff = lo;
    m->goff = s->goff[0];
    m->lp = (int16_t)(t->ldest >= 0 && lo != 0.0f ? t->ldest : -1);   /* (an LFO off, or of no amount: 0) */
    m->gp = (int16_t)(gd >= 0 && s->goff[0] != 0.0f ? GD_TP[gd] : -1);
    if (v) {
        m->ast = v->amp.stage;
        m->alv = v->amp.level;
        m->fst = v->flt.stage;
        m->flv = v->flt.level;
    }
    m->of = (uint8_t)trk;
}
static void bus_prepare(synth_t *s, uint32_t n);
/* each voice's cost this stretch (bus_prepare; 0: silent), once for the buses' split and the queue's order */
#ifdef PLAT_HOST
static uint8_t voice_units[NVOICE];
#else
static uint8_t voice_units[NVOICE] __attribute__((section(".spare")));
#endif
/* mod envelope k of track i, which has a target, for the block: its target, its steps a chunk (voice_chunk, me_chunk) */
static void me_prepare(synth_t *s, int i, int k, int engine)
{
    trk_t *t = &s->t[i];
    uint8_t *const in1 = t->me_in[k] + 1;        /* (its values, once read) */
    const uint8_t *const par = s->par[i] + TP_ME(k, 0), *const lk = t->lock + LP_AT(TP_ME(k, 0));
    int same = in1[-1] == engine;                /* (the same as the last block's: nothing to make again) */
    in1[-1] = (uint8_t)engine;
    for (int f = 0; f < ME_N; f++) {
        const uint8_t x = lk[f] != LOCK_NONE ? lk[f] : par[f];   /* (P2, its row found once) */
        same &= in1[f] == x;
        in1[f] = x;
    }
    if (same)
        return;
    const int tg = in1[ME_TGT];
    const int d = tg && menv_target_ok(engine, tg - 1) ? menv_target_par(tg - 1) : LD_NONE;
    const float a = (float)(in1[ME_AMT] - 64) * (1.0f / 63.0f);
    t->me_p[k] = (int16_t)d;
    if (d == LD_NONE)
        return;
    if (d == LD_PITCH) {
        t->me_amt[k] = a * 1200.0f;             /* (cents: +-12 semitones, as the LFO) */
    } else {
        const tp_info_t *in = tp_info(d, engine);
        t->me_amt[k] = a * (float)(in->hi - in->lo);
        t->me_lo[k] = in->lo;
        t->me_hi[k] = in->hi;
    }
    t->me_c[k][0] = 1.0f - me_coef(in1[ME_A], 1.0f);   /* (the attack's step: the time's rate) */
    t->me_c[k][1] = me_coef(in1[ME_D], 6.9f);
    t->me_c[k][2] = (float)in1[ME_S] * (1.0f / 127.0f);
    t->me_c[k][3] = me_coef(in1[ME_R], 6.9f);
    t->me_loop[k] = (uint8_t)(in1[ME_LOOP] != 0);
}
/* track i's LFO from these values (synth_prepare's): its step a chunk, where it goes and its scale there, its fade */
static __attribute__((noinline)) void lfo_make(synth_t *s, int i, const lfo_in_t *in)
{
    trk_t *t = &s->t[i];
    const int spd = in->b[0], ld = in->b[2], lx = in->b[3], lx2 = in->b[4], type = in->b[5], engine = in->b[6];
    lfo_was.t[i].in = *in;
    lfo_was.t[i].in.b[7] = engine != EG_JACQUARD;   /* (its first knob's range follows the bank's wavetables) */
    lfo_was.t[i].step = type == LT_PUMP ? fm_expf(-6.9f * CHUNK_S / env_seconds((float)lx * (1.0f / 127.0f)))
                                        : lfo_hz(spd, s->bpm) * CHUNK_S;
    t->ldest = LD_NONE;
    lfo_x[i][0] = 0;
    t->lscale = 0.0f;
    t->lf_in = t->lf_out = 0.0f;
    if (tp_lfo_aims(type)) {
        int d = engine == EG_MIDI ? midi_lfo_knob(lx > 8 ? 8 : lx)   /* (a MIDI track's: its knobs, the bend) */
                : lx < 4 ? LD_TP[ld & 3][lx] : lfo_ext(engine, ld & 3, lx - 4);
        t->ldest = (int16_t)d;
        if (engine == EG_MIDI) {
            t->lscale = 1.0f;                    /* (0..127: as a CC) */
        } else if (d >= 0) {
            const tp_info_t *in = tp_info(d, engine);
            lfo_x[i][0] = (uint8_t)(lx >= 4);
            lfo_x[i][1] = in->lo;
            lfo_x[i][2] = (uint8_t)tp_auto_hi(d, engine);
            t->lscale = (float)(lfo_x[i][2] - in->lo) * (1.0f / 127.0f);
        } else if (d == LD_PITCH) {
            t->lscale = 1.0f;
        }
        if (type == LT_DRIFT)
            fade_secs(lx2, &t->lf_in, &t->lf_out);
    } else if (type == LT_WOBBLE)
        fade_secs(lx, &t->lf_in, &t->lf_out);
}
void synth_prepare(synth_t *s, uint32_t n)
{
    float tpk[NTRK];
    int i, k, nck = 0, mt = synth_mod.trk;
    const voice_t *mv = 0;
    uint32_t off = (SY_CHUNK - s->pos) % SY_CHUNK;
    for (; off < n && nck < NCK; off += SY_CHUNK)
        nck++;
    s->nck = (uint8_t)(nck ? nck : 1);
    if (s->g_reset) {
        s->g_reset = 0;
        s->g_ph = 0.0f;
    }
    {
        const int type = s->par[SY_GLFO_TRK][TP_LTYPE];
        if (type && type <= NGS) {
            glfo_prepare(s, type);
        } else {                                 /* (off) */
            for (k = 0; k < NCK; k++)
                s->goff[k] = 0.0f;
            s->g_now = 0.0f;
        }
    }
    for (i = 0; i < NTRK; i++)
        tpk[i] = 0.0f;
    for (k = 0; k < NVOICE; k++) {               /* each track's loudest voice, the voices' peaks cleared: one pass;
                                                  * and MOD VIEW's track's newest sounding voice */
        voice_t *v = &s->v[k];
        if (v->trk < NTRK) {
            float pk = s->grp[k] ? v->peak * s->t[v->trk].bus_g : v->peak;   /* (on a bus: before its gains) */
            if (pk > tpk[v->trk])
                tpk[v->trk] = pk;
            v->peak = 0.0f;
            if (v->trk == mt && v_on(v) && (!mv || v->age > mv->age))
                mv = v;
        }
    }
    if (lfo_was.of != s || lfo_was.bpm != s->bpm) {   /* (another tempo: every rate again) */
        for (i = 0; i < NTRK; i++)
            lfo_was.t[i].in.b[7] = 0;
        lfo_was.of = s;
        lfo_was.bpm = s->bpm;
    }
    const uint8_t *const gp = s->par[SY_GLFO_TRK];
    const int groute = gp[TP_LTYPE] ? (gp[TP_LX] & 15) | (gp[TP_LX2] & 15) << 4 : 0;
    for (i = 0; i < NTRK; i++) {
        trk_t *t = &s->t[i];
        const uint8_t *const lk = t->lock, *const par = s->par[i];
        const int type = LP(lk, par, TP_LTYPE, 0), engine = LP(lk, par, TP_ENGINE, 0);
        lfo_in_t in = {{0}};                     /* (off: its phase runs on, nothing else of it is read) */
        float dph, pk = 0.0f, vib = 0.0f, vol = 0.0f;
        for (k = 0; k < (type ? 5 : 1); k++)
            in.b[k] = (uint8_t)lfo_value(s, i, TP_LSPEED + k, type);
        in.b[5] = (uint8_t)type;
        in.b[6] = (uint8_t)engine;
        in.b[7] = 1;
        const float amt = (float)in.b[1];
        const int lx2 = in.b[4];
        {   /* the performance pitch: from the last stretch's value to this one's over the chunks (one stretch
             * behind, smooth); a note on the track since: at its value at once */
            float to = (float)t->perf.pitch_c;
            t->pb_base = t->pb_snap ? to : t->pb_last;
            t->pb_step = (to - t->pb_base) / (float)s->nck;
            t->pb_base = to - t->pb_step * (float)s->nck;      /* (the last chunk exactly at the value) */
            t->pb_last = to;
            t->pb_snap = 0;
            t->live = type | (groute >> i & 1) | (t->pb_step != 0.0f);
        }
        {
            const lfo_in_t *w = &lfo_was.t[i].in;
            if (w->w[0] != in.w[0] || w->w[1] != in.w[1])
                lfo_make(s, i, &in);
            dph = type == LT_PUMP ? 0.0f : lfo_was.t[i].step;
        }
        if (type == LT_WOBBLE) {
            vib = (amt - 64.0f) * (100.0f / 63.0f);                 /* cents */
            vol = ((float)in.b[2] - 64.0f) * (1.0f / 63.0f);
        }
        for (k = 0; k < 2; k++)                  /* the mod envelopes: only those with a target (without one none of
                                                  * their other values is read) */
            if (LP(lk, par, TP_ME(k, ME_TGT), 0)) {
                me_prepare(s, i, k, engine);
                t->live = 1;
            } else {
                t->me_p[k] = LD_NONE;
                t->me_in[k][0] = 0xFFu;          /* (made again when it has one) */
            }
        for (k = 0; !type && k < nck; k++) {     /* (off) */
            float ph = t->lfo_ph + dph;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                t->lfo_sh = frand(&t->rng);
            }
            t->lfo_ph = ph;
            t->loff[k] = 0.0f;
            t->lpitch[k] = 0.0f;
            t->lgain[k] = 1.0f;
        }
        for (; k < nck; k++) {
            float ph, val = 0.0f, pitch = 0.0f, gain = 1.0f;
            ph = t->lfo_ph + dph;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                t->lfo_sh = frand(&t->rng);      /* a fresh sample on every cycle */
            }
            t->lfo_ph = ph;
            switch (type) {
            case LT_WAVE:                       /* (shape 4, random: the cycle's sample held, the 101's S&H) */
                val = (lx2 == 4 ? t->lfo_sh : lfo_wave_value(lx2, ph)) * (amt - 64.0f) * (127.0f / 63.0f) * t->lscale;
                break;
            case LT_DRIFT: {                    /* a wander: slews to each cycle's sample within a quarter cycle */
                float sm = fm_minf(4.0f * dph, 1.0f);
                t->lfo_sm += (t->lfo_sh - t->lfo_sm) * sm;
                val = (0.5f + 0.5f * t->lfo_sm) * amt * t->lscale;
                break;
            }
            case LT_WOBBLE: {
                float w = lfo_wave_trem(lx2, ph);
                pitch = w * vib;
                gain = vol >= 0.0f ? 1.0f - vol * (0.5f - 0.5f * w) : 1.0f + vol * (0.5f + 0.5f * w);
                break;
            }
            case LT_PUMP: {
                if (t->duck_hold > 0.0f)
                    t->duck_hold -= CHUNK_S;
                else
                    t->duck *= lfo_was.t[i].step;
                gain = 1.0f - amt * (1.0f / 127.0f) * t->duck;
                break;
            }
            default: break;
            }
            t->loff[k] = val;
            t->lpitch[k] = pitch;
            t->lgain[k] = gain;
        }
        pk = tpk[i];                             /* the meter: the loudest voice of the track (gathered above) */
        {
            uint32_t q = (uint32_t)(fm_minf(pk, 2.0f) * 16383.5f), old = synth_peak[i];
            old = old - (old >> 4);              /* the fall: about 1/16 a block */
            synth_peak[i] = (uint16_t)(q > old ? q : old);
        }
    }
    if (mt < NTRK)
        mod_publish(s, mv, mt);
    for (k = 0; k < NVOICE; k++)
        s->v[k].ck = 0;
    s->pos = (uint16_t)((s->pos + n) % SY_CHUNK);
    bus_prepare(s, n);                           /* (after the LFOs: their values this block) */
}

/* ---------------------------------------------------------- the slots --- */
/* a track's two slots (synth.h TP_SLOT, dsp/efx.c's effects): on its bus (bus_prepare, bus_out; a kit's
 * synth_kit_slots), and the voices' part (char_prep): a ring's sine at each note, a tape's wow on their pitch */
const uint16_t TP_SLOT[2][SL_N] = {
    {TP_CTYPE, TP_CAMT, TP_CTONE, TP_S1K3, TP_CMIX, TP_S1X1, TP_S1X2, TP_S1X3, TP_S1X4},
    {TP_ITYPE, TP_I1, TP_I2, TP_I3, TP_S2MIX, TP_S2X1, TP_S2X2, TP_S2X3, TP_S2X4}};
int tp_slot_of(int p, int *j)
{
    for (int q = 0; q < 2; q++)
        for (int k = 0; k < SL_N; k++)
            if (TP_SLOT[q][k] == p)
                return *j = k, q;
    return -1;
}
static inline int PS(const synth_t *s, int trk, int p) { return p < NTP_LOCK ? P(s, trk, p) : P2(s, trk, p); }
/* voice_chunk's reads (its P, P2, pf): through lk, the track's locks or a copy with the mod envelopes' values in, and
 * par, the track's knobs (found once: s->par[trk] each time was a third of a read) */
static inline int PL(const uint8_t *lk, const uint8_t *par, int at, int p)   /* (at: p's lock's place) */
{
    uint8_t l = lk[at];
    if (l != LOCK_NONE)
        return l;
    if (p == TP_O2SHAPE) {
        const uint8_t wave = lk[NTP_LOCK + TP_O2WAVE - TP_O2FINE];
        if (wave != LOCK_NONE)
            return o2_shape_base(par, wave);
    }
    return par[p];
}
static inline float pfl(const uint8_t *lk, const uint8_t *par, int p, int dest, float off)
{
    float x = (float)PL(lk, par, p, p);
    if (p == dest)
        x = fm_clampf(x + off, 0.0f, 127.0f);
    return x;
}
/* the mod envelopes' step a chunk (synth_prepare's coefficients): their targets' values into a copy of the track's
 * locks (ml; *lk then points at it), as a lock would set them; their pitch's offset returned, cents */
static __attribute__((noinline)) float me_chunk(const synth_t *s, voice_t *v, uint8_t *ml, const uint8_t **lk)
{
    const trk_t *t = &s->t[v->trk];
    float pitch = 0.0f;
    int copied = 0;
#ifdef __clang__
#pragma clang loop unroll(disable)
#endif
    for (int i = 0; i < 2; i++) {
        env_t *e = &v->me[i];
        const int d = t->me_p[i];
        if (d == LD_NONE)
            continue;
        env_step(e, t->me_c[i][0], t->me_c[i][1], t->me_c[i][2], t->me_c[i][3]);
        if (t->me_loop[i] && e->stage == ENV_SUSTAIN && v->held)
            e->stage = ENV_ATTACK;               /* (LOOP: up again from where it is) */
        if (d == LD_PITCH) {
            pitch += e->level * t->me_amt[i];
        } else {
            const int at = lock_at(d);
            if (!copied) {
                for (int j = 0; j < NTP_LOCK + NTP_LOCK2; j++)
                    ml[j] = t->lock[j];
                copied = 1;
                *lk = ml;
            }
            ml[at] = (uint8_t)(int)(fm_clampf((float)PL(ml, s->par[v->trk], at, d) +
                                              e->level * t->me_amt[i], (float)t->me_lo[i], (float)t->me_hi[i]) + 0.5f);
        }
    }
    return pitch;
}
/* the LFO on a control past its module's four (trk_t lext): the value into the voice's copy of the locks, as a mod
 * envelope's (the same copy, when one runs) */
static __attribute__((noinline)) void lfo_lock(const synth_t *s, const trk_t *t, int trk, uint8_t *ml, const uint8_t **lk,
                                               float off)
{
    const int at = lock_at(t->ldest);
    if (*lk != ml) {
        for (int j = 0; j < NTP_LOCK + NTP_LOCK2; j++)
            ml[j] = t->lock[j];
        *lk = ml;
    }
    ml[at] = (uint8_t)(int)(fm_clampf((float)PL(ml, s->par[trk], at, t->ldest) + off,
                                      (float)lfo_x[trk][1], (float)lfo_x[trk][2]) + 0.5f);
}
/* a slot's effective value: the LFO adds to its destination (clamped to the byte) */
static inline float pfs(const synth_t *s, int trk, int p, int dest, float off)
{
    float x = (float)PS(s, trk, p);
    if (p == dest)
        x = fm_clampf(x + off, 0.0f, 127.0f);
    return x;
}
const uint8_t (*synth_kpar)[NTP];
/* slot_ef for a track whose locks and knobs are at hand: in line, with q known only the bytes themselves are read */
SY_INLINE int slot_ef_at(const uint8_t *lock, const uint8_t *par, const int q)
{
    const int pe = TP_SLOT[q][SL_EF], pm = TP_SLOT[q][SL_MIX], ef = PL(lock, par, lock_at(pe), pe);
    return ef < NEF && PL(lock, par, lock_at(pm), pm) ? ef : EF_OFF;
}
/* a voice's stage (c.cx[]) for the chunk from its slot's knobs, the LFO's offset on its first, and the note's frequency
 * (ring): the voices' ring; off its track's bus (a voice not grouped this block), slot 1's dirt or color as the
 * character ran. The state (cz) starts from 0 when the type changes */
static __attribute__((noinline)) void char_make(synth_t *s, voice_t *v, int q, int type, int dest, float off, float gch)
{
    cfg_t *c = &v->c;
    int trk = v->trk, mix, i, dry = 0;
    mix = PS(s, trk, TP_SLOT[q][SL_MIX]);
    if (c->ctype == EF_RING && type != EF_RING && !v->fresh && v->cz[6] != 0.0f && c->cx[7] != 0.0f) {
        type = EF_RING;                          /* (a ring turned off while it sounds: a chunk more, to dry) */
        mix = 0;
    }
    if (type != c->ctype) {
        for (i = 0; i < 8; i++)
            v->cz[i] = 0.0f;
        dry = type == EF_RING && !v->fresh;      /* (a ring turned on while it sounds: from dry) */
        c->ctype = (uint8_t)type;
    }
    if (type == EF_OFF)
        return;
    {   /* (the coefficients cost exps: made again only when what they come from moved) */
        const int pa = TP_SLOT[q][SL_K1], pt = TP_SLOT[q][SL_K2];
        float was[3] = {c->cx[0], c->cx[1], c->cx[7]};
        const int ran = v->cz[6] != 0.0f || dry; /* (cz[6]: 0 a new note or type, so it starts where it is) */
        float a = fm_clampf(pfs(s, trk, pa, dest, off) + (q ? 0.0f : gch), 0.0f, 127.0f) * (1.0f / 127.0f);
        float t = fm_minf((float)PS(s, trk, pt), 127.0f) * (1.0f / 127.0f), f = type == EF_RING ? c->freq : 0.0f;
        c->cx[7] = fm_minf((float)mix, 127.0f) * (1.0f / 127.0f);
        if (type == EF_RING)
            a = efx_ring_glide(a, c->cin[0], &v->cz[6]);
        if (type != c->cin_type || a != c->cin[0] || t != c->cin[1] || f != c->cin[2]) {
            efx_char_coefs(type, a, t, c->freq, c->cx);
            c->cin_type = (uint8_t)type;
            c->cin[0] = a;
            c->cin[1] = t;
            c->cin[2] = f;
        }
        if (type == EF_RING && dry)
            was[0] = c->cx[0], was[1] = c->cx[1], was[2] = 0.0f;
        if (type == EF_RING)                     /* its gains and mix ramped across the chunk from where they were */
            efx_ring_from(c->cx, v->cz, ran ? was : 0, SY_CHUNK);
    }
    if (type == EF_RING)                         /* the phasor back to unit length, once a chunk (or at 1 + 0i) */
        efx_ring_norm(v->cz);
}

static inline void char_prep(synth_t *s, voice_t *v, int dest, float off, float gch)   /* (gch: the shared LFO on slot 1's knob 1) */
{
    const uint8_t *const lock = s->t[v->trk].lock, *const par = s->par[v->trk];
    int q = 0, type = slot_ef_at(lock, par, 0);
    if (type != EF_RING) {
        if (slot_ef_at(lock, par, 1) == EF_RING)
            q = 1, type = EF_RING;
        else if (!efx_is_char(type) || s->grp[v->vi])   /* (no ring: slot 1's, off the bus) */
            type = EF_OFF;
    }
    if (type != EF_OFF || v->c.ctype != EF_OFF)  /* (none, and none ending: nothing to make) */
        char_make(s, v, q, type, dest, off, gch);
}

/* the slot pages' picture (synth.h) */
float slot_picture(const uint8_t *par, int q, int mix, float u)
{
    int ef = par[TP_SLOT[q][SL_EF]];
    return efx_char_picture(efx_is_char(ef) ? ef : EF_OFF, par[TP_SLOT[q][SL_K1]], par[TP_SLOT[q][SL_K2]],
                            mix < 0 ? par[TP_SLOT[q][SL_MIX]] : mix, u);
}

/* ------------------------------------------------------------ the chunk --- */
static void voice_pitch(synth_t *s, voice_t *v)
{
    v->c.freq = 440.0f * fm_exp2f((v->pitch_cur - 69.0f + v->c.pitch_off * 0.01f) * (1.0f / 12.0f));
    if (v->c.freq > 18000.0f)
        v->c.freq = 18000.0f;
    eng_prep(v, s);
}

/* a chunk boundary: the parameters into c */
#define P(s, trk, p) PL(lk, par, p, p)           /* (voice_chunk reads its locks through lk, its track's knobs through par) */
#define P2(s, trk, p) PL(lk, par, NTP_LOCK + (p) - TP_O2FINE, p)
#define pf(s, trk, p, dest, off) pfl(lk, par, p, dest, off)
/* voice_chunk's: the engine's own pages (apart: a voice runs a few of these lines, and voice_chunk is in RAM). Returns
 * whether something the engine's increments come from moved. lk: voice_chunk's locks (P, P2) */
static __attribute__((noinline)) int voice_pages(synth_t *s, voice_t *v, const uint8_t *lk)
{
    cfg_t *c = &v->c;
    const uint8_t *const par = s->par[v->trk];
    int moved = 0, i;
    if (v->engine == EG_RAYON) {             /* its second page (rayon_prep, rayon_chunk) */
        int fl = P(s, trk, TP_X1), fo = P(s, trk, TP_X2), ks = P(s, trk, TP_X3);
        float fall = fl ? fm_expf(-(float)SY_CHUNK / (0.02f * fm_exp2f((float)fl * (7.64f / 127.0f)) * SY_SR)) : 0.0f;
        float fv = (float)fo * (1.0f / 127.0f), kv = (float)ks * (1.0f / 127.0f);
        moved |= fall != c->ex[8] || kv != c->ex[10];
        c->ex[8] = fall;
        c->ex[9] = fv;
        c->ex[10] = kv;
        {   /* its Ops page (rayon_prep, rayon_ops) */
            float ro = (float)(P2(s, trk, TP_ROPS) % NRO), rr = (float)P2(s, trk, TP_RRATIO);
            float rd = (float)P2(s, trk, TP_RDEPTH) * (1.0f / 127.0f), rf = (float)P2(s, trk, TP_RFB) * (1.0f / 127.0f);
            moved |= ro != c->ex[16] || rr != c->ex[12] || rd != c->ex[13];
            c->ex[16] = ro;
            c->ex[12] = rr;
            c->ex[13] = rd;
            c->ex[15] = rf;
        }
    }
    if (v->engine == EG_LACE || v->engine == EG_TARTAN)   /* their Sub page (lc_prep:
                                              * exciter, stretch, spread, hardness;
                                              * tt_prep: waves, shape, width, FM) */
        for (i = 0; i < 4; i++) {
            float xv = (float)P(s, trk, TP_X1 + i);
            if (v->engine == EG_TARTAN && i && !v->fresh)   /* (tartan's shape, width and FM glide as the engine
                                              * knobs do, ~10 ms: a turn stepped them a chunk at a time, the pulse's
                                              * width and the saw's blend zippering; the waves are a choice) */
                xv = glide_to(c->ex[10 + i], xv);
            moved |= xv != c->ex[10 + i];
            c->ex[10 + i] = xv;
        }
    if (v->engine == EG_TARTAN)              /* its Morph page (knit's Mod page's bytes: tt_prep): the voices'
                                              * levels and places glide too */
        for (i = 0; i < 4; i++) {
            float mv = (float)P2(s, trk, TP_KSYNC + i);
            if (!v->fresh)
                mv = glide_to(v->o[8 + i], mv);
            moved |= mv != v->o[8 + i];
            v->o[8 + i] = mv;
        }
    if (v->engine == EG_TULLE) {             /* its Sub page (tl_prep): size, density, pitch, width; its Grain
                                              * page (tl_spawn reads them): shape, reverse */
        for (i = 0; i < 4; i++) {
            float xv = (float)P(s, trk, TP_X1 + i);
            moved |= xv != c->ex[10 + i];
            c->ex[10 + i] = xv;
        }
        c->ex[16] = (float)P2(s, trk, TP_KSYNC) * (1.0f / 127.0f);
        c->ex[17] = (float)P2(s, trk, TP_KSWEEP) * (1.0f / 127.0f);
    }
    if (v->engine == EG_SAMPLE) {          /* its loop page (smp_prep) */
        float a = (float)P(s, trk, TP_X1), b = (float)P(s, trk, TP_X2);
        moved |= a != c->ex[8] || b != c->ex[9];
        c->ex[8] = a;
        c->ex[9] = b;
    }
    if (v->engine == EG_KNIT) {            /* its second page (knit_prep) */
        for (i = 0; i < 4; i++) {
            float xv = (float)P(s, trk, TP_X1 + i);
            if (i == 0)                      /* (osc 2's fine, in cents: TP_O2FINE) */
                xv += (float)(P2(s, trk, TP_O2FINE) - 64) * 0.01f;
            moved |= xv != c->ex[18 + i];
            c->ex[18 + i] = xv;
        }
        {   /* osc 2's wave (knit_run reads it as it is: no increments move) */
            int w = P2(s, trk, TP_O2WAVE);
            v->o2w = (uint8_t)(w >= O2W_TRI && w < NO2W ? w - 2 : o2w_shaped(w));
            v->o[9] = (float)P2(s, trk, TP_O2SHAPE) * (1.0f / 127.0f);
        }
        {   /* the Mod page (knit_run reads them as they are; cross also asks for osc 2's increment) */
            int sw = P2(s, trk, TP_KSWEEP), cr = P2(s, trk, TP_KCROSS);
            moved |= (cr != 0) != (v->kcross != 0);
            v->ksync = (uint8_t)(P2(s, trk, TP_KSYNC) != 0);
            v->ksweep = (uint8_t)(sw > KSWEEP_MAX ? KSWEEP_MAX : sw);
            v->kcross = (uint8_t)(cr > 127 ? 127 : cr);
            v->ksub = (uint8_t)(P2(s, trk, TP_KSUB) % NKS);
            v->kswto = (uint8_t)(P2(s, trk, TP_KSWTO) != 0);
            v->k1cut = (uint8_t)(P2(s, trk, TP_K1CUT) > 127 ? 127 : P2(s, trk, TP_K1CUT));
        }
        {   /* analog (knit_run, knit_chunk read it; its spread drawn at the note: voice_start) */
            int an = P2(s, trk, TP_KANALOG);
            v->kanalog = (uint8_t)(an > 127 ? 127 : an);
        }
    }
    return moved;
}
/* acid's: the 303's pots (acid_chunk). gcut, gres: the shared LFO on them */
static __attribute__((noinline)) void acid_pots(synth_t *s, voice_t *v, const uint8_t *lk, int dest, float off, float gcut, float gres)
{
    const uint8_t *const par = s->par[v->trk];
    for (int i = 0; i < NACIDP; i++) {
        float x = pf(s, v->trk, ACID_PAR[i], dest, off);
        if (i == 0)
            x += (float)s->t[v->trk].perf.cut + gcut;
        else if (i == 1 && gres != 0.0f)
            x += gres;
        v->c.ex[i] = (float)(int)(fm_clampf(x, 0.0f, (float)ACID_MAX[i]) + 0.5f);
    }
}
/* knit's: analog's spread, at the note's first chunk (here, not in the note's start: that runs from RAM): its own pitch,
 * cutoff, envelope times */
static __attribute__((noinline)) void analog_draw(voice_t *v, int an)
{
    v->kanalog = (uint8_t)(an > 127 ? 127 : an);
    if (an) {
        v->kan_p = frand(&v->rng);
        v->kan_c = frand(&v->rng);
        v->kan_e = frand(&v->rng);
        for (int i = 0; i < 8; i++)
            v->env_in[i] = -1.0f;                /* (its times: made again with this note's spread) */
    }
}
/* voice_chunk's parts from the knobs: the engine's four, the envelopes' coefficients, the filter, the gains (todo), apart
 * so that a chunk without them keeps its values in registers. off, g: the LFO's and the shared LFO's offsets (ch), on
 * dest and gd. Returns the parts the next chunk has to do whatever moves */
static __attribute__((noinline)) uint32_t voice_knobs(synth_t *s, voice_t *v, const chunks_t *ch, const uint8_t *lk, uint32_t todo,
                                                      int dest, int gd)
{
    const int trk = v->trk;
    const trk_t *t = &s->t[trk];
    cfg_t *c = &v->c;
    const uint8_t *const par = s->par[trk];
    const float off = ch->off, g = ch->g;
    uint32_t next = 0;
    int i;
    if (todo & CK_KNOBS) {
        int gm = v->fresh ? 0 : E_GLIDE[v->engine < NENGINE ? v->engine : 0];
        for (i = 0; i < 4; i++) {
            float e;
            c->ek[i] = fm_minf(pf(s, trk, TP_E1 + i, dest, off), 127.0f);   /* a foreign lock value stays in range */
            e = c->ek[i] * (1.0f / 127.0f);
            if (gm >> i & 1)
                e = glide_to(c->e[i], e);        /* (a fresh voice: at its values at once) */
            if (e != c->e[i])
                next |= CK_KNOBS;                /* (on its way: once a step leaves it, the next ones do too) */
            c->e[i] = e;
        }
        if (SY_MULTI(v->engine))                 /* (its cutoff follows a knob: below) */
            todo |= CK_FILTER;
    }
    if (todo & CK_ENVS) {   /* the envelopes' coefficients cost an exp each: only for a knob that moved */
        float *const co = &c->amp_ar;            /* (.. flt_rc: in the order of the knobs, TP_A .. TP_FR) */
        _Static_assert(__builtin_offsetof(cfg_t, flt_rc) - __builtin_offsetof(cfg_t, amp_ar) == 7 * sizeof(float) &&
                       TP_FA == TP_A + 4 && TP_FR == TP_A + 7, "the envelopes' numbers and knobs in one order");
        for (i = 0; i < 8; i++) {
            float x = pf(s, trk, TP_A + i, dest, off) * (1.0f / 127.0f);
            if (i == 3 && v->pend_note >= CHOKE_CARD && !v->steal_phase) {   /* (choked: its release ~8 ms, the knob's
                                                  * again at its next note; a card ring's too: the budget leaves a
                                                  * choked voice out, and 20 ms let an eighth stereo voice in, cap.xy) */
                co[3] = env_coef(0.008f);
                v->env_in[3] = -1.0f;
                continue;
            }
            if (x == v->env_in[i])
                continue;
            v->env_in[i] = x;
            {
                float sec = env_seconds(x);
                if (v->engine == EG_KNIT && v->kanalog)   /* (analog: this note's times up to 25 % apart) */
                    sec *= 1.0f + v->kan_e * (float)v->kanalog * (0.25f / 127.0f);
                co[i] = (i & 3) == 0 ? env_rate(sec) : (i & 3) == 2 ? x : env_coef(sec);
            }
        }
    }
    /* the filter: 50 Hz .. 20 kHz over the knob, the performance offset, keytrack, velocity */
    if (todo & CK_FILTER) {   /* the cutoff and the resonance glide too (~10 ms), as the engine knobs */
        float res;
        float co = (pf(s, trk, TP_CUT, dest, off) + (float)t->perf.cut + (gd == GD_CUT ? g : 0.0f)) * (8.64385619f / 127.0f)
                   + pf(s, trk, TP_KTRK, dest, off) * (1.0f / 127.0f) * (v->pitch - 60.0f) * (1.0f / 12.0f);
        if (v->engine == EG_KNIT && v->kanalog)   /* (analog: this note's cutoff up to 0.35 octave apart) */
            co += v->kan_c * (float)v->kanalog * (0.35f / 127.0f);
#if FM1B_SD
        if (v->engine == EG_MULTI && c->ek[0] >= 0.5f && c->ek[0] <= (float)MS_NINST + 0.5f)   /* (cutoff_oncc1) */
            co += (float)synth_ms_inst[(int)(c->ek[0] + 0.5f) - 1].cc1_cut * c->e[3] * (1.0f / 1200.0f);
#endif
        if (!v->fresh)
            co = glide_to(c->cut_oct, co);
        if (co != c->cut_oct) {
            next |= CK_FILTER;
            v->fhz = 0.0f;                       /* (its coefficients again: flt_moved) */
        }
        c->cut_oct = co;
        co = (pf(s, trk, TP_FENV, dest, off) - 64.0f) * (6.0f / 64.0f) * (0.5f + 0.5f * v->vel);
        if (co != c->fenv_oct)
            v->fhz = 0.0f;
        c->fenv_oct = co;
        res = fm_clampf((pf(s, trk, TP_RES, dest, off) + (gd == GD_RES ? g : 0.0f)) * (1.0f / 127.0f), 0.0f, 1.0f);
        if (!v->fresh)
            res = glide_to(c->kres * 0.25f, res);
        if (v->fresh || res * 4.0f != c->kres) {
            next |= CK_FILTER;
            v->fhz = 0.0f;
            todo |= CK_GAINS;                    /* (its make-up) */
            c->kq = 2.0f * fm_exp2f(-res * 4.3f);        /* Q 0.5 .. 10 */
            c->kres = res * 4.0f;                /* the ladder's feedback */
        }
        i = P(s, trk, TP_FTYPE);
        if (i >= NFT)
            i = FT_LP24;
        if (i != c->ftype)
            v->fhz = 0.0f;
        c->ftype = (uint8_t)i;
        {   /* the low cut: 20 Hz .. 2 kHz over 1..127 (0 off) */
            const int hv = P2(s, trk, TP_HPF);
            c->hpk = hv ? 1.0f - fm_expf(-FM_TWO_PI * 20.0f * fm_exp2f((float)hv * (6.64f / 127.0f)) * INV_SR) : 0.0f;
        }
    }
    if (todo & CK_GAINS) {
        float vol, lev, pan, vg;
        const float res = c->kres * 0.25f;       /* (as it was made: times 4 and a quarter change no digit) */
        vol = pf(s, trk, TP_VOLUME, dest, off) * (1.0f / 127.0f);
        lev = tp_level_gain(P(s, trk, TP_LEVEL)) * (100.0f / 127.0f);
        {   /* (acid: the velocity is its accent, the resonance its own: neither here) */
            const int acid = v->engine == EG_ACID;
            vg = (acid ? 1.0f : 0.25f + 0.75f * v->vel * v->vel) * ch->lg *
                 (s->grp[v->vi] ? 1.41421356f : vol * vol * lev * (acid ? 1.0f : 1.0f - 0.6f * res));   /* (on its track's
                                                  * bus: the volume, the fader and the resonance's make-up after the
                                                  * stage, bus_prepare; the pan made up for) */
        }
        if (gd == GD_VOL)                        /* (a tremolo: down to silence, up to +6 dB) */
            vg *= fm_clampf(1.0f + g * (1.0f / 127.0f), 0.0f, 2.0f);
        pan = tp_pan_pos(pf(s, trk, TP_PAN, dest, off) - 64.0f + (float)t->perf.pan + (gd == GD_PAN ? g : 0.0f));
        if (pan != v->pan_in || v->fresh) {      /* the pan's cos / sin: only when it moved */
            v->pan_in = pan;
            v->pan_l = pan == 0.0f ? 0.70710678f : fm_cosf((pan + 1.0f) * 0.78539816f);   /* centre: exactly equal */
            v->pan_r = pan == 0.0f ? 0.70710678f : fm_sinf((pan + 1.0f) * 0.78539816f);
        }
        c->gl = v->pan_l * vg;
        c->gr = v->pan_r * vg;
        c->g1 = fm_clampf((float)(P(s, trk, TP_SEND1) + t->perf.send1) + (gd == GD_SEND1 ? g : 0.0f), 0.0f, 127.0f) * (1.0f / 127.0f);
        c->g2 = fm_clampf((float)(P(s, trk, TP_SEND2) + t->perf.send2) + (gd == GD_SEND2 ? g : 0.0f), 0.0f, 127.0f) * (1.0f / 127.0f);
        if (s->grp[v->vi])                       /* (on its track's bus: the bus sends, after the stage) */
            c->g1 = c->g2 = 0.0f;
        c->mute = t->perf.mute & 1u;
#ifdef PLAT_HOST
        if (!(synth_host_solo >> trk & 1u))      /* the host's stems (LOOM_SOLO): a track left out is muted */
            c->mute = 1;
#endif
    }
    return next;
}
static void voice_chunk(synth_t *s, voice_t *v, chunks_t *ch)
{
    trk_t *t = &s->t[v->trk];
    cfg_t *c = &v->c;
    int trk = v->trk, k = v->ck < s->nck ? v->ck : s->nck - 1, dest = t->ldest, i;
#if FM1B_SD
    if (v->pend_note >= CHOKE_CARD && !v->steal_phase)   /* (smp_card_run may have choked it since the last chunk: its release,
                                                  * voice_knobs) */
        ch->todo |= CK_ENVS;
#endif
    uint32_t todo = ch->todo & CK_ALL, next = 0;   /* (CK_*: this chunk's parts, and those the next has to do whatever moves) */
    float lenv = 1.0f, off = 0.0f, lg, mpitch = 0.0f, was;   /* (off: read only with work in todo; set for gcc) */
    const uint8_t *lk = t->lock;                 /* the locks this voice reads (P, P2, pf below): the track's, or with a mod
                                                  * envelope running theirs and its values (me_chunk) */
    uint8_t mlk[NTP_LOCK + NTP_LOCK2];
    const uint8_t *const par = s->par[trk], *gp = s->par[SY_GLFO_TRK];
    const int groute = (gp[TP_LX] & 15) | (gp[TP_LX2] & 15) << 4;
    const float g = groute >> trk & 1 ? s->goff[k] : 0.0f;   /* the shared LFO on this track (synth.h GD_*) */
    const int gd = g != 0.0f ? glfo_dest(gp) : -1;
    v->ck = (uint8_t)(v->ck + 1);
    v->nchunk = (uint8_t)(v->nchunk + 1);
    if (!v_on(v))
        return;
    if (!ch->todo) {                             /* (nothing but the engine's own steps can move until the stretch ends:
                                                  * all below as the last chunk left it) */
        v->tsec += CHUNK_S;
        if (v->nchunk & 3)
            goto steps;
        goto pitch;
    }
    if (v->fresh && v->engine == EG_KNIT)
        analog_draw(v, P2(s, trk, TP_KANALOG));
    /* the LFO's fade envelope: this voice's time since its note */
    if (t->lf_in > 0.0f)
        lenv = fm_minf(v->tsec / t->lf_in, 1.0f);
    else if (t->lf_out > 0.0f)
        lenv = fm_maxf(1.0f - v->tsec / t->lf_out, 0.0f);
    v->tsec += CHUNK_S;
    off = t->loff[k] * lenv;
    lg = 1.0f - (1.0f - t->lgain[k]) * lenv;
    if (t->me_p[0] != LD_NONE || t->me_p[1] != LD_NONE)
        mpitch = me_chunk(s, v, mlk, &lk);
    if (lfo_x[trk][0] && dest >= 0) {            /* (a control past the module's four: no pf below reads it) */
        lfo_lock(s, t, trk, mlk, &lk, off);
        dest = LD_NONE;
    }
    if (lk == mlk || v->fresh)
        todo = CK_ALL;
    if (todo == CK_ALL) {                        /* what the two LFOs reach (their pitch, and the character's knob: made each
                                                  * chunk anyway) */
        const int gt = groute >> trk & 1 ? glfo_dest(gp) : GD_PITCH;
        ch->by_off = CK_ACID | (dest >= TP_E1 && dest <= TP_E4    ? CK_KNOBS
                                : dest >= TP_A && dest <= TP_FR     ? CK_ENVS
                                : dest >= TP_CUT && dest <= TP_KTRK ? CK_FILTER
                                                                    : CK_GAINS);
        const int oc = P(s, trk, TP_OCT);        /* the sound's octave (Play's fourth knob) */
        ch->by_g = gt == GD_CUT || gt == GD_RES ? CK_ACID | CK_FILTER : gt == GD_PITCH || gt == GD_CHAR ? 0 : CK_GAINS;
        ch->bend = (float)t->bend_c + t->pb_base;
        ch->oct = (float)((oc > 4 ? 4 : oc) - 2) * 1200.0f;
        ch->wow = s->grp[v->vi] && t->wowon;
    } else {
        if (off != ch->off)
            todo |= ch->by_off;
        if (g != ch->g)
            todo |= ch->by_g;
        if (lg != ch->lg)
            todo |= CK_GAINS;
    }
    ch->off = off;
    ch->g = g;
    ch->lg = lg;
    if (todo & (CK_KNOBS | CK_ENVS | CK_FILTER | CK_GAINS)) {
        next = voice_knobs(s, v, ch, lk, todo, dest, gd);
        ch->rest = 0;
    }
    /* pitch: the glide, bend, performance pitch, vibrato, an LFO on the pitch (+-12 semitones at 100 %) */
    was = v->pitch_cur;
    v->pitch_cur += (v->pitch - v->pitch_cur) * v->glide_k;
    if (t->live | t->wowon | (v->pitch_cur != was))
        next |= CK_LIVE;
    c->pitch_off = ch->bend + t->pb_step * (float)(k + 1) + t->lpitch[k] * lenv;
    if (v->engine == EG_KNIT && v->kanalog)      /* (analog: this note up to 8 cents off) */
        c->pitch_off += v->kan_p * (float)v->kanalog * (8.0f / 127.0f);
    if (dest == LD_PITCH)
        c->pitch_off += off * (1200.0f / 127.0f);
    c->pitch_off += mpitch;                      /* (a mod envelope on the pitch: cents) */
    if (gd == GD_PITCH)                          /* (+-12 semitones at 100 %) */
        c->pitch_off += g * (1200.0f / 127.0f);
    c->pitch_off += ch->oct;
    if (ch->wow)                                 /* (on its track's bus: the track's wow, every note's the same) */
        c->pitch_off += t->wowc[k];
    else if (c->ctype == EF_TAPE) {              /* the tape's wow and flutter (efx_char_coefs: cx[3] cents) */
        v->cz[4] = wrap1(v->cz[4] + 0.55f * (float)SY_CHUNK * INV_SR);
        v->cz[5] = wrap1(v->cz[5] + 6.1f * (float)SY_CHUNK * INV_SR);
        c->pitch_off += c->cx[3] * c->cx[7] * (fm_sin_turns(v->cz[4]) + 0.25f * fm_sin_turns(v->cz[5]));
    }
    {   /* the frequency and the engine's increments: when the pitch or a knob moved (or every 4th
         * chunk: the organ's pitch wobble and phasor trim); knit's and rayon's second pages: when they moved */
        float pin = v->pitch_cur + c->pitch_off * 0.01f;
        int moved = pin != v->pitch_in || v->fresh || (v->nchunk & 3) == 0;
        if (todo & CK_PAGES) {
            const uint8_t an = v->kanalog;
            if (voice_pages(s, v, lk)) {
                next |= CK_PAGES;
                moved = 1;
            }
            if (v->kanalog != an)                /* (analog turned: the cutoff follows it from the next chunk) */
                next |= CK_FILTER;
        }
        for (i = 0; i < 4 && !moved; i++)
            moved = c->e[i] != v->e_in[i];
        if (moved) {
            v->pitch_in = pin;
            for (i = 0; i < 4; i++)
                v->e_in[i] = c->e[i];
pitch:
            voice_pitch(s, v);
        }
    }
    if (v->engine == EG_ACID) {                  /* the 303's pots (acid_chunk), its pitch; no voice filter */
        if (todo & CK_ACID)
            acid_pots(s, v, lk, dest, off, gd == GD_CUT ? g : 0.0f, gd == GD_RES ? g : 0.0f);
        c->ex[NACIDP] = fm_exp2f(c->pitch_off * (1.0f / 1200.0f));
        c->ftype = FT_DYNAMIC;
    }
steps:
    eng_chunk(v);
    if (todo & CK_CHAR) {
        char_prep(s, v, dest, off, gd == GD_CHAR ? g : 0.0f);
        if (c->ctype != EF_OFF)
            next |= CK_CHAR;                     /* (off: nothing of it moves within a stretch) */
    }
    ch->todo = next;
}

#undef P
#undef P2
#undef pf

/* the steal's turn: the old note has faded; start the pending one here, mid-chunk */
static void voice_steal(synth_t *s, voice_t *v)
{
    int held = v->pend_held;
    v->amp.stage = ENV_OFF;                      /* so voice_start sees a fresh voice */
    v->amp.level = v->flt.level = 0.0f;
    v->steal_phase = 0;                          /* the new note at once at full gain: its own envelope rises from 0, as
                                                  * a free voice's (a fade-in here softened every attack after a steal:
                                                  * long releases on a busy track, 2026-11-29) */
    v->steal_gain = 1.0f;
    v->amp_cur = 0.0f;
    voice_start(s, v, v->pend_note, v->pend_vel, v->pend_glide, v->pend_tag, held, 1);
    v->pitch_cur = v->pitch;                     /* a stolen voice does not glide from the old note */
    if (!held)
        voice_release(v);
    voice_config_now(s, v);
}

/* a sub-block's envelopes, a step on */
SY_INLINE void voice_envs(voice_t *v)
{
    const cfg_t *c = &v->c;
    if (v->engine == EG_ACID) {                  /* its 303's envelopes: the voice at 1 until acid_run ends it */
        if (v->amp.stage != ENV_OFF)
            v->amp.level = 1.0f;
    } else {
        env_step(&v->amp, c->amp_ar, c->amp_dc, c->amp_sl, c->amp_rc);
        env_step(&v->flt, c->flt_ar, c->flt_dc, c->flt_sl, c->flt_rc);
    }
}
/* are the filter's coefficients to make again: something they come from moved, a knob (voice_knobs: fhz 0) or the envelope
 * (one of no reach moves nothing: its level times 0 added to the cutoff), and there is a filter to make them for */
SY_INLINE int flt_moved(const voice_t *v)
{
    const cfg_t *c = &v->c;
    return (v->fhz == 0.0f || (c->fenv_oct != 0.0f && v->flt.level != v->flv)) && c->ftype != FT_DYNAMIC;
}
/* the filter's coefficients from the cutoff, its envelope and the resonance */
static __attribute__((noinline)) void flt_coefs(voice_t *v)
{
    const cfg_t *c = &v->c;
    const float hk = 1.41421356f;
    float hz = 50.0f * fm_exp2f(c->cut_oct + v->flt.level * c->fenv_oct), g;
    hz = hz > 20000.0f ? 20000.0f : hz < 50.0f ? 50.0f : hz;
    v->flv = v->flt.level;
    if (hz == v->fhz && c->kq == v->fkq && c->kres == v->fkres && c->ftype == v->fty)
        return;                                  /* (at an end of its range) */
    if (c->ftype == FT_LADDER) {                 /* four one-poles: g per pole, k the feedback */
        v->b1 = fm_minf(1.0f - fm_expf(-FM_TWO_PI * hz * INV_SR), 0.9f);
        v->b2 = c->kres;
    } else {
        g = fm_tanf(FM_PI * fm_minf(hz, 0.45f * SY_SR) * INV_SR);
        v->a1 = 1.0f / (1.0f + g * (g + c->kq));
        v->a2 = g * v->a1;
        v->a3 = g * v->a2;
        if (c->ftype == FT_LP24) {
            v->b1 = 1.0f / (1.0f + g * (g + hk));
            v->b2 = g * v->b1;
            v->b3 = g * v->b2;
        }
    }
    v->fhz = hz;
    v->fkq = c->kq;
    v->fkres = c->kres;
    v->fty = c->ftype;
}
/* a sub-block's step of a dry gain on its way to g */
#define GAIN_STEP(g, now) (((g) - (now)) * (0.35f / (float)SUB))
/* no steal under way or fading, and the dry gains where they go (a step too small to move them): for the whole chunk */
SY_INLINE int gains_rest(const voice_t *v)
{
    const cfg_t *c = &v->c;
    const float gl = c->mute ? 0.0f : c->gl, gr = c->mute ? 0.0f : c->gr;
    return v->steal_phase != 1 && v->steal_gain == 1.0f && v->glc + GAIN_STEP(gl, v->glc) == v->glc &&
           v->grc + GAIN_STEP(gr, v->grc) == v->grc;
}
/* a sub-block boundary (SUB samples, aligned in the chunk, or a voice configured mid-block): the
 * envelopes step, the filter's coefficients follow the filter envelope, the ramps aim at their next
 * values. Between boundaries only the per-sample state moves. */
static void voice_subblock(synth_t *s, voice_t *v, int aligned)
{
    if (v->steal_phase == 1 && v->steal_gain <= 0.0f) {   /* the old note has faded: the new one starts */
        int i;
        voice_steal(s, v);
        for (i = 0; i < 8; i++)
            v->f[i] = 0.0f;
        for (i = 0; i < 8; i++)
            v->cz[i] = 0.0f;
        for (i = 0; i < 4; i++)
            v->hp[i] = 0.0f;
    }
    v->fresh = 0;
    if (aligned || v->engine == EG_ACID)
        voice_envs(v);
    if (flt_moved(v))
        flt_coefs(v);
    /* the ramps (the amp level, the steal's fade, the dry gains) aim at their next values */
    v->amp_step = (v->amp.level - v->amp_cur) * (1.0f / (float)SUB);
    v->sg_step = 0.0f;
    if (v->steal_phase == 1) {                   /* the fade's slope as from full level: a quiet tail goes sooner */
        float rate = STEAL_RATE / fm_maxf(v->amp_cur, STEAL_MIN);
        v->sg_step = v->steal_gain > rate * (float)SUB ? -rate : -v->steal_gain * (1.0f / (float)SUB);
    }
    v->gl_step = GAIN_STEP(v->c.mute ? 0.0f : v->c.gl, v->glc);
    v->gr_step = GAIN_STEP(v->c.mute ? 0.0f : v->c.gr, v->grc);
}

/* one sub-block of a voice, in short passes over it: the filter (one of six: flt_channel), the character stage
 * (efx_char_stage), then the amplitude, the pan and the sends (out_voice). Each pass's values fit the CPU's 16
 * registers; one loop with all of them kept 17 of its 22 loads and stores a sample on the stack (2026-12-24).
 *   lp24:    a TPT state-variable low-pass (resonant) into a second, flat one: 24 dB, aggressive
 *   ladder:  four one-poles in series with the last one's output fed back through a soft clip
 *   lp12:    the one resonant TPT stage, 12 dB
 *   hp12:    its high-pass output, 12 dB
 *   bp12:    its band-pass output, scaled by 1 / Q so the peak stays at unity
 *   dynamic: the drum tracks' filter (drumline.c): on a synth voice it is a bypass */
/* a voice's filter, one channel at a time (ch 0: f[0..3], 1: f[4..7]; a mono voice's: 0), its output back into x */
/* what flt_lp has no loop for, over n samples of one channel, a sub-block (or a part of one) at a time: the ladder, the
 * high and the band pass, and the low passes when n is not whole sub-blocks (built for size) */
static __attribute__((noinline)) void flt_channel(voice_t *v, float *x, int n, int ch)
{
    const float a1 = v->a1, a2 = v->a2, a3 = v->a3, b1 = v->b1, b2 = v->b2, b3 = v->b3, kq = v->c.kq;
    const int ftype = v->c.ftype;
    float *f = v->f + 4 * ch;
    for (; n > 0; n -= SUB) {
        float f0 = f[0], f1 = f[1], f2 = f[2], f3 = f[3];
        const float lcomp = 1.0f + b2 * 0.25f;
        for (int k = n < SUB ? n : SUB; k > 0; k--) {
            float y;
            if (ftype == FT_LADDER) {
                float u = *x - b2 * soft3(f3);
                f0 += b1 * (u - f0);
                f1 += b1 * (f0 - f1);
                f2 += b1 * (f1 - f2);
                f3 += b1 * (f2 - f3);
                y = f3 * lcomp;
            } else {
                float t3 = *x - f1, t1 = a1 * f0 + a2 * t3;
                y = f1 + a2 * f0 + a3 * t3;
                f0 = 2.0f * t1 - f0;
                f1 = 2.0f * y - f1;
                if (ftype == FT_HP12) {
                    y = *x - kq * t1 - y;
                } else if (ftype == FT_BP12) {
                    y = kq * t1;
                } else if (ftype == FT_LP24) {
                    float w3 = y - f3, w1 = b1 * f2 + b2 * w3, w2 = f3 + b2 * f2 + b3 * w3;
                    f2 = 2.0f * w1 - f2;
                    f3 = 2.0f * w2 - f3;
                    y = w2;
                }
            }
            *x++ = y;
        }
        f[0] = fm_flush(f0);
        f[1] = fm_flush(f1);
        f[2] = fm_flush(f2);
        f[3] = fm_flush(f3);
    }
}

/* the low-pass filters (LP12, LP24) of one channel over n samples, whole sub-blocks: flt_channel's sums in its order, the
 * state kept in registers from one sub-block to the next (flushed at each one's end as there) and the loop unrolled:
 * its jump back was a sixth of it. The first state is kept at half its value, g0: 2 t1 - f0 is then t1 - g0, an
 * operation less, and the numbers it is multiplied by are doubled. Halves and doubles are exact (a state between two
 * calls is 0 or no smaller than fm_flush's limit), so every product and every sum rounds to the same bits */
SY_INLINE void lp_run(voice_t *v, float *x, int n, const int two, const int ch)
{
    const float a1 = 2.0f * v->a1, a2 = v->a2, a2g = 2.0f * v->a2, a3 = v->a3;
    const float b1 = two ? v->b1 : 0.0f, b2 = two ? v->b2 : 0.0f, b3 = two ? v->b3 : 0.0f;
    float *f = v->f + 4 * ch;
    float g0 = 0.5f * f[0], f1 = f[1], f2 = f[2], f3 = f[3];
    do {
        const float *e = x + SUB;
        do {
#ifdef __clang__
#pragma clang loop unroll(full)
#endif
            for (int j = 0; j < (two ? 2 : 4); j++) {
                float t3 = x[j] - f1, t1 = a1 * g0 + a2 * t3, y = f1 + a2g * g0 + a3 * t3;
                g0 = t1 - g0;
                f1 = 2.0f * y - f1;
                if (two) {
                    float w3 = y - f3, w1 = b1 * f2 + b2 * w3, w2 = f3 + b2 * f2 + b3 * w3;
                    f2 = 2.0f * w1 - f2;
                    f3 = 2.0f * w2 - f3;
                    y = w2;
                }
                x[j] = y;
            }
            x += two ? 2 : 4;
        } while (x != e);
        g0 = 0.5f * fm_flush(2.0f * g0);
        f1 = fm_flush(f1);
        if (two) {
            f2 = fm_flush(f2);
            f3 = fm_flush(f3);
        }
        n -= SUB;
    } while (n > 0);
    f[0] = 2.0f * g0;
    f[1] = f1;
    f[2] = two ? f2 : fm_flush(f2);
    f[3] = two ? f3 : fm_flush(f3);
}
static __attribute__((noinline)) void flt_lp(voice_t *v, float *x, int n, int ch)
{
    if (v->c.ftype == FT_LP24)
        lp_run(v, x, n, 1, ch);
    else
        lp_run(v, x, n, 0, ch);
}

/* the outputs of a sub-block or a part of one: xl (and xr when stereo) through the amplitude, a steal's fade, the pan's
 * gains and the sends, added to the buses. xl and xr are used up. What out_chunk cannot take: a steal, gains that move, a
 * chunk cut short. A send at 0 adds only zeros (v_quiet says why that is exact), a fade at rest and a mono voice's width
 * are x 1.0 */
static __attribute__((noinline)) void out_voice(voice_t *v, float *xl, float *xr, float *l, float *r, float *s1,
                                                float *s2, int k)
{
    const int stereo = v->c.stereo;
    const float es = v->amp_step, sgs = v->sg_step, gls = v->gl_step, grs = v->gr_step, wide = stereo ? 1.41421356f : 1.0f;
    float g1 = v->c.g1, g2 = v->c.g2, glc = v->glc, grc = v->grc, e, sg, pk = 0.0f;
    int j;
    if (g1 == 0.0f) {                                /* (one send: the first) */
        g1 = g2;
        s1 = s2;
        g2 = 0.0f;
    }
    if (v->steal_gain == 1.0f && sgs == 0.0f && !stereo && glc == grc && gls == grs && g2 == 0.0f) {
        e = v->amp_cur;                              /* (a voice in the middle to one send or none: one pass) */
        sg = 1.0f;
        for (j = 0; j < k; j++) {
            const float y = xl[j], a = fm_fabsf(y);
            float o;
            e += es;
            glc += gls;
            o = y * e * glc;
            l[j] += o;
            r[j] += o;
            s1[j] += o * g1;
            if (a > pk)
                pk = a;
        }
        grc = glc;
    } else {
        float *x = stereo ? xr : xl;                 /* (the left last: the meter's peak is its) */
        for (;;) {
            e = v->amp_cur;
            sg = v->steal_gain;
            pk = 0.0f;
            for (j = 0; j < k; j++) {
                const float y = x[j], a = fm_fabsf(y);
                e += es;
                sg += sgs;
                x[j] = y * (e * sg * wide);
                if (a > pk)
                    pk = a;
            }
            if (x == xl)
                break;
            x = xl;
        }
        if (!stereo)
            xr = xl;
        for (j = 0; j < k; j++) {
            float ol, or_, o;
            glc += gls;
            grc += grs;
            ol = xl[j] * glc;
            or_ = xr[j] * grc;
            l[j] += ol;
            r[j] += or_;
            o = (ol + or_) * 0.5f;
            s1[j] += o * g1;
            s2[j] += o * g2;
        }
    }
    v->amp_cur = e;
    v->steal_gain = sg;
    v->glc = glc;
    v->grc = grc;
    pk *= e * sg * wide * (glc > grc ? glc : grc);   /* the meter: this block's loudest, roughly */
    if (pk > v->peak)
        v->peak = pk;
}

/* m samples (inside a chunk) of one voice into the buffers */
static __attribute__((noinline)) void low_cut(float k, float *h, float *x, int n)   /* a 12 dB high-pass: x less its
                                                  * one-pole low, twice. n: whole sub-blocks, or a part of one */
{
    float a = h[0], b = h[1];
    for (; n > 0; n -= SUB) {
        for (int j = n < SUB ? n : SUB; j > 0; j--) {
            float u;
            a += k * (*x - a);
            u = *x - a;
            b += k * (u - b);
            *x++ = u - b;
        }
        a = fm_flush(a);
        b = fm_flush(b);
    }
    h[0] = a;
    h[1] = b;
}
/* a ramp k samples on, a sample at a time as the loops step it (nothing to do when a step is too small to move it) */
static __attribute__((noinline)) float ramp_on(float x, const float step, int k)
{
    if (x + step != x)
        for (; k > 0; k--)
            x += step;
    return x;
}
/* k samples whose engine gave exact silence (xl, and xr when stereo) into a voice at rest (its low cut's and filter's
 * states 0, no character stage: the caller's): what the loops below would do, without them, but for the ramps (ramp_on,
 * the caller's). The
 * filter and the low cut on zeros from zero states give zeros (+0 or -0) and leave their states +0, as written here
 * (a stereo voice's dynamic filter, a bypass, leaves its own as they are); the outputs and the sends then add only
 * zeros, which leave the buses as they are (sums started at +0 by additions alone are never -0, and x + 0 = x for
 * every other x), and the meter's peak 0 changes nothing. Returns 0 (nothing done) if any of it is not so */
static __attribute__((noinline)) int v_quiet(voice_t *v, const float *xl, const float *xr, int k)
{
    const int st = v->c.stereo, ns = st ? 8 : 4, cut = v->c.hpk > 0.0f;
    int j;
    for (j = 0; j < ns; j++)
        if (v->f[j] != 0.0f || (cut && v->hp[j >> 1] != 0.0f))
            return 0;
    if (!st)
        xr = xl;
    for (j = 0; j < k; j++) {
        fm_bits_t a, b;
        a.f = xl[j];
        b.f = xr[j];
        if ((a.u | b.u) << 1)                    /* (all but +0 and -0) */
            return 0;
    }
    for (j = 0; j < ns; j++) {
        if (cut)
            v->hp[j >> 1] = 0.0f;
        if (!st || (v->c.ftype != FT_DYNAMIC && (unsigned)v->c.ftype < NFT))
            v->f[j] = 0.0f;
    }
    return 1;
}
/* the voice's low cut (before the filter: twice the lows taken out) and filter over n samples, whole sub-blocks or a
 * part of one */
static void flt_run(voice_t *v, float *xl, float *xr, int n)
{
    const int st = v->c.stereo;
    if (v->c.hpk > 0.0f) {
        low_cut(v->c.hpk, v->hp, xl, n);
        if (st)
            low_cut(v->c.hpk, v->hp + 2, xr, n);
    }
    if ((v->c.ftype == FT_LP12 || v->c.ftype == FT_LP24) && n % SUB == 0) {
        flt_lp(v, xl, n, 0);
        if (st)
            flt_lp(v, xr, n, 1);
    } else if (v->c.ftype != FT_DYNAMIC && (unsigned)v->c.ftype < NFT) {
        flt_channel(v, xl, n, 0);
        if (st)
            flt_channel(v, xr, n, 1);
    } else if (!st && v->c.ctype == EF_OFF) {
#ifdef __clang__
#pragma clang loop unroll(disable)
#endif
        for (int q = 0; q < 4; q++)
            v->f[q] = fm_flush(v->f[q]);
    }
}
synth_tap_t synth_tap[2];
/* the voice's m samples from frame at into its track's sample of the sink (tp): what it added to the bus (d: L + R after
 * it less L + R before, as the buses rounded them), over its pan's gains (the constant-power pair: a mono source comes
 * back at its level). TAP_W 2: its left and right (d[0..], d[SY_CHUNK..]) as they are, the pan and the width in them */
SY_INLINE void tap_one(const float *d, int16_t *q, const float k)
{
    for (int c = 0; c < TAP_W; c++) {
        const float x = d[c * SY_CHUNK] * k + (float)q[c];
        const int32_t i = (int32_t)x;            /* (toward 0, then its limits: the same number as its limits first) */
        q[c] = (int16_t)(i > 32767 ? 32767 : i < -32768 ? -32768 : i);
    }
}
static __attribute__((noinline)) void tap_add(const synth_tap_t *tp, const voice_t *v, const float *d, uint32_t at, int m)
{
#if TAP_W == 2
    const float k = tp->k;
#else
    const float k = tp->k / (v->pan_l + v->pan_r);
#endif
    const uint32_t st = tp->stride;
    int16_t *q = tp->p + at * st + v->trk * TAP_W;
    int n = at < tp->run ? (int)(tp->run - at) : 0;   /* (to the ring's end, then on) */
    for (;;) {
        n = n < m ? n : m;
        m -= n;
        if (n & 1) {
            tap_one(d, q, k);
            d++;
            q += st;
        }
        for (n >>= 1; n > 0; n--) {
            tap_one(d, q, k);
            tap_one(d + 1, q + st, k);
            d += 2;
            q += 2 * st;
        }
        if (m <= 0)
            return;
        n = m;
        q = tp->p2 + (at > tp->run ? at - tp->run : 0u) * st + v->trk * TAP_W;
    }
}
/* out_voice, and with the tap what it added to the buses into d */
static void out_part(voice_t *v, float *xl, float *xr, float *l, float *r, float *s1, float *s2, int k,
                                               float *d)
{
    float was[TAP_W][SUB];
    int j;
    for (j = 0; d && j < k; j++) {
#if TAP_W == 2
        was[0][j] = l[j];
        was[1][j] = r[j];
#else
        was[0][j] = l[j] + r[j];
#endif
    }
    out_voice(v, xl, xr, l, r, s1, s2, k);
    for (j = 0; d && j < k; j++) {
#if TAP_W == 2
        d[j] = l[j] - was[0][j];
        d[SY_CHUNK + j] = r[j] - was[1][j];
#else
        d[j] = l[j] + r[j] - was[0][j];
#endif
    }
}
/* any m samples (inside a chunk) of a voice, a sub-block or a part of one at a time: voice_samples' when a note, a
 * lock or a block's end cuts the chunk short, or while a steal is under way or its gains move (a note's first ~10 ms, a pan). tp: the sink its
 * track's sample goes to too (0: none), from frame at */
static __attribute__((noinline)) void voice_pieces(synth_t *s, voice_t *v, float *l, float *r, float *s1, float *s2, int m,
                                                   const synth_tap_t *tp, uint32_t at)
{
    float bl[2 * SY_CHUNK], *const br = bl + SY_CHUNK;
    float *const d = tp ? TAP_W == 2 ? bl : br : 0;   /* (what it added, over the samples it was made from) */
    int i = 0, ahead = 0;
    while (i < m) {
        int k = SUB - (v->pos & (SUB - 1));
        if (k > m - i)
            k = m - i;
        if ((v->pos & (SUB - 1)) == 0 || v->fresh)
            voice_subblock(s, v, (v->pos & (SUB - 1)) == 0);
        float *const xl = bl + i, *const xr = br + i;
        if (ahead) {                             /* (made for the whole call already: below) */
        } else if (i == 0 && v->steal_phase != 1 && m <= SY_CHUNK && eng_ahead(v, bl, br, m)) {
            /* (m stays inside a chunk; the filter, the character and the outputs keep their sub-blocks below; a pending
             * steal starts its note at a sub-block's start: then a sub-block at a time) */
            ahead = 1;
        } else {
            eng_run(v, xl, xr, k);
        }
        if (v->c.ctype == EF_OFF && xl[0] == 0.0f && v_quiet(v, xl, xr, k)) {   /* (silence in, the states at rest:
                                                  * silence out) */
            v->amp_cur = ramp_on(v->amp_cur, v->amp_step, k);
            v->steal_gain = ramp_on(v->steal_gain, v->sg_step, k);
            v->glc = ramp_on(v->glc, v->gl_step, k);
            v->grc = ramp_on(v->grc, v->gr_step, k);
            for (int j = 0; d && j < k; j++)
                xl[j] = xr[j] = 0.0f;
            i += k;
            v->pos = (uint16_t)(v->pos + k);
            continue;
        }
        flt_run(v, xl, xr, k);
        if (v->c.ctype != EF_OFF)
            efx_char_stage(v->c.cx, v->cz, v->c.ctype, v->c.stereo, xl, xr, k);
        out_part(v, xl, xr, l + i, r + i, s1 + i, s2 + i, k, d ? d + i : 0);
        i += k;
        v->pos = (uint16_t)(v->pos + k);
    }
    if (tp)
        tap_add(tp, v, d, at, m);
}
/* a whole chunk's outputs, the pan's gains at rest and no steal under way: out_voice's sums in its order, all a sample
 * needs in one loop (no pass over x to scale it first), unrolled. mid: a mono voice in the middle, both sides the same;
 * else its right is in x[SY_CHUNK..] (a mono one's, its left again: its width 1.0 changes nothing).
 * send: the first send too; else the sends' sample goes back into x, for out_sends; tap: what the voice added to L + R,
 * as the buses took it, into x[SY_CHUNK..] (tap_add). amp: each sub-block's amp level. The meter, as out_voice's: each
 * sub-block's peak at its last amplitude (the peak found in the bits: without the sign they order as the values do) */
SY_INLINE void out_run(voice_t *v, const int mid, const int send, const int tap, float *x, float *l, float *r, float *s,
                       const float g, const float *amp)
{
    const float gl = v->glc, gr = v->grc, wide = v->c.stereo ? 1.41421356f : 1.0f;
    float e = v->amp_cur, es = 0.0f, top;
    for (int q = 0; q < SY_CHUNK / SUB; q++) {
        int32_t pk = 0;
        fm_bits_t b;
        es = (amp[q] - e) * (1.0f / (float)SUB);
        for (int n = SUB / 2; n > 0; n--) {
#ifdef __clang__
#pragma clang loop unroll(full)
#endif
            for (int j = 0; j < 2; j++) {
                const float y = *x, l0 = *l, r0 = *r;
                float o, p, l1, r1;
                b.f = y;
                e += es;
                b.i &= 0x7FFFFFFF;
                pk = b.i > pk ? b.i : pk;
                if (mid) {
                    o = p = y * e * gl;
                } else {
                    const float w = e * wide;
                    p = x[SY_CHUNK] * w * gr;
                    o = y * w * gl;
                }
                l1 = l0 + o;
                r1 = r0 + p;
                *l++ = l1;
                *r++ = r1;
                if (tap)
                    x[SY_CHUNK] = (l1 + r1) - (l0 + r0);
                if (!mid)
                    o = (o + p) * 0.5f;
                if (send) {
                    *s = *s + o * g;
                    s++;
                } else {
                    *x = o;
                }
                x++;
            }
        }
        b.i = pk;
        top = b.f * ((mid ? e : e * wide) * (gl > gr ? gl : gr));
        if (top > v->peak)
            v->peak = top;
    }
    v->amp_cur = e;
    v->amp_step = es;
}
/* the sends of a chunk of x: to one, or to both */
static __attribute__((noinline)) void out_sends(const float *x, float *s1, const float g1, float *s2, const float g2)
{
    if (g2 == 0.0f)
        for (int n = SY_CHUNK; n > 0; n--, x++, s1++) {
            const float y = *x, a = *s1;
            *s1 = a + y * g1;
        }
    else
        for (int n = SY_CHUNK; n > 0; n--, x++, s1++, s2++) {
            const float y = *x, a = *s1, b = *s2;       /* (read first: no store between, no wait for a load) */
            *s1 = a + y * g1;
            *s2 = b + y * g2;
        }
}
/* its loops, each in a function of its own (their numbers fill the registers) */
static __attribute__((noinline)) void out_mid(voice_t *v, float *x, float *l, float *r, float *s, const float g, const float *amp)
{
    out_run(v, 1, 1, 0, x, l, r, s, g, amp);
}
static __attribute__((noinline)) void out_two(voice_t *v, float *x, float *l, float *r, const float *amp)
{
    out_run(v, 0, 0, 0, x, l, r, 0, 0.0f, amp);
}
static __attribute__((noinline)) void out_mid_tap(voice_t *v, float *x, float *l, float *r, float *s, const float g, const float *amp)
{
    out_run(v, 1, 1, 1, x, l, r, s, g, amp);
}
static __attribute__((noinline)) void out_two_tap(voice_t *v, float *x, float *l, float *r, const float *amp)
{
    out_run(v, 0, 0, 1, x, l, r, 0, 0.0f, amp);
}
SY_INLINE void out_chunk(voice_t *v, float *x, float *l, float *r, float *s1, float *s2, const float *amp, const int tap)
{
    float g1 = v->c.g1, g2 = v->c.g2;                /* (0..1) */
    int mid;
    if (g1 == 0.0f) {                                /* (one send: the first) */
        g1 = g2;
        s1 = s2;
        g2 = 0.0f;
    }
    mid = !v->c.stereo && v->glc == v->grc && g2 == 0.0f;   /* (to none: a send at 0, which adds only zeros) */
    for (int i = 0; !mid && !v->c.stereo && i < SY_CHUNK; i++)   /* (a mono one to a side, or to both sends: rare) */
        x[SY_CHUNK + i] = x[i];
    if (mid && tap)
        out_mid_tap(v, x, l, r, s1, g1, amp);
    else if (mid)
        out_mid(v, x, l, r, s1, g1, amp);
    else if (tap)
        out_two_tap(v, x, l, r, amp);
    else
        out_two(v, x, l, r, amp);
    if (!mid && g1 != 0.0f)
        out_sends(x, s1, g1, s2, g2);
}
/* a whole chunk of one voice into the buffers, no steal under way and its gains at rest: the envelopes and the
 * engine a sub-block at a time as in voice_pieces, but the filter once for all the sub-blocks its coefficients stand for
 * (most often the chunk), and the outputs at the end, from each sub-block's amp level (amp). Neither the envelopes nor
 * an engine reads what those write, and each voice adds to the buses alone: the same samples for a quarter of the calls */
static void voice_samples(voice_t *v, float *l, float *r, float *s1, float *s2, const synth_tap_t *tp, uint32_t at)
{
    float bl[2 * SY_CHUNK], *const br = bl + SY_CHUNK, amp[SY_CHUNK / SUB];
    const cfg_t *c = &v->c;
    int i, whole = 0, from = 0;                            /* from: the first sample not filtered yet */
    v->fresh = 0;
    for (i = 0; i < SY_CHUNK; i += SUB) {
        voice_envs(v);
        amp[i / SUB] = v->amp.level;             /* (before the engine: it may end the voice) */
        if (i == 0 ? flt_moved(v) : c->fenv_oct != 0.0f && v->flt.level != v->flv && c->ftype != FT_DYNAMIC) {
            if (i > from)                        /* (after the first, only the envelope can have moved them) */
                flt_run(v, bl + from, br + from, i - from);
            from = i;
            flt_coefs(v);
        }
        if (i == 0)
            whole = eng_ahead(v, bl, br, SY_CHUNK);
        if (!whole)
            eng_run(v, bl + i, br + i, SUB);
    }
    if (from == 0 && bl[0] == 0.0f && c->ctype == EF_OFF && v_quiet(v, bl, br, SY_CHUNK)) {   /* (silence in, the states
                                                  * at rest: silence out) */
        for (i = 0; i < SY_CHUNK / SUB; i++)
            v->amp_cur = ramp_on(v->amp_cur, (amp[i] - v->amp_cur) * (1.0f / (float)SUB), SUB);
    } else {
        flt_run(v, bl + from, br + from, SY_CHUNK - from);
        for (i = 0; c->ctype != EF_OFF && i < SY_CHUNK; i += SUB)   /* (the character stage flushes its state a call) */
            efx_char_stage(v->c.cx, v->cz, c->ctype, c->stereo, bl + i, br + i, SUB);
        out_chunk(v, bl, l, r, s1, s2, amp, tp != 0);
        if (tp)
            tap_add(tp, v, br, at, SY_CHUNK);
    }
    v->pos = SY_CHUNK;
}
/* m samples (inside a chunk) of one voice into the buffers */
SY_INLINE void voice_run(synth_t *s, voice_t *v, chunks_t *ch, float *l, float *r, float *s1, float *s2, int m, const synth_tap_t *tp,
                         uint32_t at)
{
    if (m == SY_CHUNK && (ch->rest || (ch->rest = gains_rest(v))) && (TAP_W == 1 || !tp))
        voice_samples(v, l, r, s1, s2, tp, at);
    else
        voice_pieces(s, v, l, r, s1, s2, m, tp, at);
}

/* the queue's order (engine.c ws_take0 / ws_take1: the second core takes from the bottom, the first from the top):
 * the sounding voices by measured cost, the dearest at the bottom and the cheapest at the top: the second core, free
 * first, takes the dear ones; the first, which comes to the queue late (the sequencer, then the kits only it renders),
 * takes cheap ones, so the last taken are small and neither is left with a whole knit voice (~17 % of a block) while
 * the other waits; within a cost an engine's together (its code fetched once). The silent voices are not in it (each
 * take is a sync between the cores): synth_idle moves them on. Returns how many are in it. The simulator keeps every
 * voice in their order (its sums the same split or whole: synth_test) */
int synth_order(const synth_t *s, int8_t *ord)
{
    int vi, j;
#ifndef PLAT_HOST
    int c[NVOICE], n = 0;
    for (vi = 0; vi < NVOICE; vi++) {
        int ck = voice_units[vi];                /* (bus_prepare's, this stretch) */
        if (s->grp[vi] && s->split[s->grp[vi] - 1] < 0) {   /* a track's bus: its first voice alone, at their summed
                                                  * cost (split: each its own) */
            if (s->lead[s->grp[vi] - 1] != vi)
                continue;
            for (j = vi + 1; j < NVOICE; j++)
                ck += s->grp[j] == s->grp[vi] ? voice_units[j] : 0;
            ck += (int)(s->t[s->grp[vi] - 1].stage_m * (1.0f / COST_TICKS_UNIT) + 0.5f);   /* (and its stage) */
            ck = ck < 1 ? 1 : ck;
        }
        if (!ck)
            continue;
        for (j = n; j > 0 && (c[j - 1] < ck || (c[j - 1] == ck && s->v[ord[j - 1]].engine > s->v[vi].engine)); j--) {
            ord[j] = ord[j - 1];
            c[j] = c[j - 1];
        }
        ord[j] = (int8_t)vi;
        c[j] = ck;
        n++;
    }
    return n;
#else
    for (vi = j = 0; vi < NVOICE; vi++)          /* (a bus's others: with its first) */
        if (!s->grp[vi] || s->split[s->grp[vi] - 1] >= 0 || s->lead[s->grp[vi] - 1] == vi)
            ord[j++] = (int8_t)vi;
    return j;
#endif
}
/* the voices left out of the queue (not among ord's first n): n frames on, as synth_render_on moves a silent one (its
 * place in the chunk; at a chunk's start voice_chunk's counts, all it does for a silent voice) */
void synth_idle(synth_t *s, const int8_t *ord, int nord, uint32_t n)
{
    uint32_t in = 0;
    int k, vi;
    for (k = 0; k < nord; k++)
        in |= 1u << ord[k];
    for (vi = 0; vi < NVOICE; vi++)              /* (a bus's voices: rendered with its first) */
        if (s->grp[vi] && s->lead[s->grp[vi] - 1] >= 0 && in >> s->lead[s->grp[vi] - 1] & 1u)
            in |= 1u << vi;
    for (vi = 0; vi < NVOICE; vi++) {
        voice_t *v = &s->v[vi];
        uint32_t i = 0;
        if (in >> vi & 1u)
            continue;
        while (i < n) {
            uint32_t m = SY_CHUNK - v->pos;
            if (m > n - i)
                m = n - i;
            if (v->pos == 0) {
                v->ck = (uint8_t)(v->ck + 1);
                v->nchunk = (uint8_t)(v->nchunk + 1);
            }
            v->pos = (uint16_t)(v->pos + m);
            if (v->pos >= SY_CHUNK)
                v->pos = 0;
            i += m;
        }
    }
}
/* a slice voice's note came since its last run: SLICES as it is now, when it went to or from custom (a lock comes with its
 * note, which the voice's settings have only from its next chunk: between even choices as ever), the even count with the
 * LFO as it was at the last one (c.ex[11]: slc_prep). A voice stolen by another track has no say from it */
static __attribute__((noinline)) void slc_choice(const synth_t *s, voice_t *v)
{
    cfg_t *c = &v->c;
    const int e2 = P(s, v->trk, TP_E2), own = e2 == SL_CUSTOM;
    if ((float)v->trk == c->ex[5] && own != (int)c->ex[4]) {
        c->ex[4] = (float)own;
        if (!own)
            c->ex[7] = (float)sl_count((int)((float)e2 + c->ex[11] + 0.5f));
    }
}
/* one voice's n frames into l, r, s1, s2 (tap: its share of the USB audio input's track too) */
static void voice_render(synth_t *s, int core, int vi, float *l, float *r, float *s1, float *s2, uint32_t n, int tap)
{
    uint32_t (*clk)(void) = synth_clock;
#if LOOM_DIAG
    volatile uint32_t *prof = synth_prof[core != 0];
#endif
    voice_t *v = &s->v[vi];
    uint32_t i = 0, t0 = 0, tc = 0, tk = 0;
    const int timed = clk && (v_on(v) || v->pos == 0);
    chunks_t ch;
    ch.todo = CK_ALL;
    ch.rest = 0;
    v->core = (uint8_t)(core != 0);          /* (tulle: its core's half of the grains) */
    if (timed) {
        t0 = clk();
        synth_vinfo[vi] = (uint8_t)((synth_vinfo[vi] & 32u) | (v->engine & 31u) | (v->fresh & 2 ? 32u : 0u) |
                                    (core != 0 ? 64u : 0u) | 128u);
    }
    if (v->fresh & 2) {                      /* a note started since the last render: its parameters now, from
                                              * this stretch's first slot (at a chunk's start the chunk's own
                                              * configuration below is the first) */
        v->fresh &= (uint8_t)~2u;
        if (v->pos != 0) {
            uint8_t ck = v->ck;
            if (LOOM_DIAG && timed)              /* (the chunks' time: the profiler's alone) */
                tk = clk();
            voice_chunk(s, v, &ch);
            if (LOOM_DIAG && timed)
                tc += clk() - tk;
            v->ck = ck;
            v->nchunk = (uint8_t)(v->nchunk - 1);
        }
    }
    if (v->engine == EG_SLICE && v->o[11] != (float)(v->note + 1) && !v->fresh && v_on(v))
        slc_choice(s, v);
    while (i < n) {
        uint32_t m = SY_CHUNK - v->pos;
        if (m > n - i)
            m = n - i;
        if (v->pos == 0) {
            if (LOOM_DIAG && timed)              /* (the chunks' time: the profiler's alone) */
                tk = clk();
            voice_chunk(s, v, &ch);
            if (LOOM_DIAG && timed)
                tc += clk() - tk;
        }
        if (v->steal_phase == 1)                 /* (its next note may start in these samples) */
            ch.todo = CK_ALL;
        if (v_on(v))                       /* (tap: the USB audio input's tracks) */
            voice_run(s, v, &ch, l + i, r + i, s1 + i, s2 + i, (int)m,
                      tap && synth_tap[core != 0].p && v->trk < NTRK ? &synth_tap[core != 0] : 0, i);
        else
            v->pos = (uint16_t)(v->pos + m);
        if (v->pos >= SY_CHUNK)
            v->pos = 0;
        i += m;
    }
    if (timed) {
        tk = clk() - t0;
#if LOOM_DIAG
        synth_vblk[vi] += tk;
#endif
        if (n >= 32u && !(synth_vinfo[vi] & 32u) && v_on(v)) {   /* the split's costs: a running mean of
                                                                      * the voice's time a frame, not its first
                                                                      * render's (its set-up) */
            float x = (float)tk / (float)n;
            v->cost_m = v->cost_m > 0.0f ? v->cost_m + (x - v->cost_m) * 0.25f : x;
            s->t[v->trk < NTRK ? v->trk : 0].cost_m = v->cost_m;
        }
#if LOOM_DIAG
        prof[SY_NPROF - 1] += tc;
        prof[v->engine < SY_NPROF - 1 ? v->engine : 0] += tk - tc;
        if (tk > synth_vworst[0]) {
            synth_vworst[0] = tk;
            synth_vworst[1] = v->engine;
            synth_vworst[2] = n;
        }
#else
        (void)tc;
#endif
    }
}
/* a track's slots on its bus (the synth tracks'; a kit's on its own pair, synth_kit_slots): the track's whole sound
 * through slot 1 then slot 2 (a ring on each note instead: its modulator follows the note; tape's wow on the voices'
 * pitch, its saturation here). A bus track's voices render one after another on one core (its first voice's turn:
 * synth_order queues it alone, at their summed cost) into that core's own pair, before the fader and the volume (their
 * gains on the slots' output: the fader does not drive them) and with no sends (the slots' output's); the pan's level
 * made up on the way in (x sqrt 2), so a note in the middle drives a slot as it drove the voice's own stage */
#define BUS_N 256                             /* a bus's frames at a time (the engine's block; a longer render in pieces) */
#ifdef PLAT_HOST
static float bus_px[2][2][BUS_N];
#else
static float bus_px[2][2][BUS_N] __attribute__((section(".pool")));   /* each core's pair (4 KB) */
#endif
/* the busiest buses (two voices or more) split across the cores: each voice its own turn on either core, into that
 * core's pair of the bus's slot; the stage once the cores are done (synth_bus_join, on the first). A pair a core a
 * slot: 12 KB for NSPLIT (a bus left over runs on one core, as above) */
#define NSPLIT 3
#ifdef PLAT_HOST
static float bus_sp[2][NSPLIT][2][BUS_N];
#else
static float bus_sp[2][NSPLIT][2][BUS_N] __attribute__((section(".pool")));
#endif
/* the slots' memory (dsp/efx.h efx_need: a chorus, lofi or juno a block, rumble two, a delay or a reverb many), from
 * the one pool, after the sends' (efx_send_used: the engine's): given when a slot asks for it (the first free run of
 * blocks, cleared a slice at a time: slots_clear), kept while its effect (and the reverb's mode) stays, given back when it changes (or its mix goes to
 * 0: the slot off); never taken by another (a send, the master: they find theirs beside it). A project loaded: all given
 * back at once (efx_send_wait 2), then the tracks in order */
static inline int slot_mode(const efx_slot_t *sl) { return sl->ef == EF_REVERB && sl->xt[0] < NRV ? sl->xt[0]
                                                            : sl->ef == EF_PHASER && sl->xt[1] <= 2 ? sl->xt[1] : 0; }   /* (the phaser's STYLE) */
static inline int slot_need(const synth_t *s, const efx_slot_t *sl)   /* (a delay: what its time needs at the tempo,
                                                  * never fewer than it holds: efx_delay_blocks) */
{
    if (sl->ef == EF_DELAY)
        return efx_delay_blocks((int)sl->k[0], sl->xt[0], s->bpm, sl->at >= 0 && sl->mef == EF_DELAY ? sl->nb : 0, 0);
    return sl->ef > EF_OFF && sl->ef < NEF ? efx_need(sl->ef, slot_mode(sl), 0) : 0;
}
/* a delay (track i's slot q) whose time needs more than it holds finds a run that long, its own blocks counted free;
 * else it keeps its own and halves its time (efx_delay_secs) */
static __attribute__((noinline)) int slot_grows(const synth_t *s, int i, int q, int need)
{
    efx_mask_t m = efx_send_used;
#if FM1B_SD
    synth_cs_mark(&m);
#endif
    for (int t = 0; t < NTRK; t++)
        for (int r = 0; r < 2; r++)
            if ((t != i || r != q) && s->t[t].sl[r].at >= 0)
                efx_mark(&m, s->t[t].sl[r].at, s->t[t].sl[r].nb);
    return efx_fit(&m, need) >= 0;
}
/* a run for each slot that needs memory and holds none, in the tracks' order; those it finds none for wait */
static __attribute__((noinline)) void ins_take(synth_t *s)
{
    efx_mask_t used = efx_send_used;
#if FM1B_SD
    synth_cs_mark(&used);
#endif
    synth_slots_mark(s, &used, -1);
    for (int i = 0; i < 2 * NTRK; i++) {
        efx_slot_t *sl = &s->t[i >> 1].sl[i & 1];
        int k, need;
        if (sl->at >= 0 || !(need = slot_need(s, sl)))
            continue;
        if ((k = efx_fit(&used, need)) >= 0) {   /* (the first run free) */
            efx_mark(&used, k, need);
            sl->at = (int8_t)k;
            sl->nb = (uint8_t)need;
            sl->mmd = (uint8_t)(slot_mode(sl) | (sl->ef == EF_DELAY && sl->mef == EF_DELAY ? sl->mmd & EFX_GROWN : 0));
            sl->mef = sl->ef;
            sl->zef = EF_OFF;                    /* (its states cleared: slot_run) */
            sl->clr = (uint8_t)need;             /* (its memory: slots_clear) */
        }
    }
}
/* each stretch: memory given back and taken. The pool is looked through only when a slot waits for some. Returns
 * whether a slot's memory is still to clear (slots_clear) */
static int ins_alloc(synth_t *s)
{
    int i, freed = 0, want = 0, clr = 0;
    for (i = 0; i < 2 * NTRK; i++) {
        efx_slot_t *sl = &s->t[i >> 1].sl[i & 1];
        if (sl->at >= 0) {                       /* (given back: a slot that no longer needs its memory) */
            int grown = 0;
            if (sl->ef == EF_DELAY && sl->mef == EF_DELAY) {   /* a delay whose time needs more: a run for
                                                  * it, a block fading out first (fo; mmd marks it), then its memory
                                                  * let go for the run; no run: it keeps its own (its time halved) */
                const int need = slot_need(s, sl);
                const int c = sl->mmd & ~EFX_GROWN;   /* (mmd: the blocks of the fade left; fo the dip's) */
                if (need > sl->nb && slot_grows(s, i >> 1, i & 1, need)) {
                    if (c == 1 || !sl->live)
                        grown = 1;
                    else
                        sl->fo = (uint8_t)(c ? c - 1 : EFX_GROW), sl->mmd = (uint8_t)(EFX_GROWN | sl->fo);
                } else
                    sl->mmd &= EFX_GROWN;
            }
            if (efx_send_wait > 1 || sl->mef != sl->ef || grown || (sl->ef != EF_DELAY && sl->mmd != slot_mode(sl)))
                sl->at = -1, sl->nb = sl->clr = 0, freed = 1;   /* (another effect, or a delay grown: its memory fresh,
                                                  * cleared; the pool starting over) */
            clr |= sl->clr;
        }
        if (sl->at < 0 && sl->ef != EF_OFF)
            want |= slot_need(s, sl);
    }
    if (!want || (freed && efx_send_wait == 1))  /* (a send or the master waiting: theirs first, the next block) */
        return clr;
    ins_take(s);
    return 1;
}
/* the slots' new memory cleared a slice at a time (efx.h efx_clear_step): a block of the pool for each 64 frames
 * rendered (4 in a 256-frame block, 8 KB), the first slot's first; a slot passes dry till its memory is clear
 * (slot_run). (The frames counted: a block's stretches clear no more than the block would) */
static uint32_t clr_fr;
static __attribute__((noinline)) void slots_clear(synth_t *s, uint32_t n)
{
    int b, more = 0;
    clr_fr += n;
    b = (int)(clr_fr >> 6);
    clr_fr &= 63u;
    for (int i = 0; i < NTRK; i++)
        for (int q = 0; q < 2; q++) {
            efx_slot_t *sl = &s->t[i].sl[q];
            if (sl->at < 0 || !sl->clr)
                continue;
            b -= efx_clear_step(efx_pool[(int)sl->at], sl->nb, &sl->clr, b);
            more |= sl->clr;
        }
    if (!more)
        clr_fr = 0;
}
void synth_slots_mark(const synth_t *s, efx_mask_t *m, int skip)
{
    for (int i = 0; i < 2 * NTRK; i++) {
        const efx_slot_t *sl = &s->t[i >> 1].sl[i & 1];
        if (i != skip && sl->at >= 0)
            efx_mark(m, sl->at, sl->nb);
    }
}
/* a slot's delay or reverb still rings (its memory's states) */
static int slot_awake(const efx_slot_t *sl)
{
    return (sl->ef == EF_DELAY || sl->ef == EF_REVERB) && sl->at >= 0 && sl->zef == sl->ef &&
           efx_big_awake(efx_pool[(int)sl->at], sl->ef);
}
/* how long a track's slots ring on once its sound has ended, in blocks of n (ins_tail): rumble's decay, else 0.1 s (a
 * delay or a reverb: while it rings, slot_awake) */
static void ins_tail_set(const synth_t *s, trk_t *t, uint32_t n)
{
    float sec = 0.1f;
    (void)s;
    for (int q = 0; q < 2; q++)
        if (t->sl[q].ef == EF_RUMBLE)
            sec = fm_maxf(sec, efx_rumble_secs(t->sl[q].k[0]));
    t->ins_tail = (uint16_t)(sec * SY_SR / (float)(n ? n : 256u) + 1.0f);
}
int synth_slot_nb(const synth_t *s, int trk, int q)   /* the blocks track trk's slot q holds (0 none) */
{
    const efx_slot_t *sl = &s->t[trk % NTRK].sl[q & 1];
    return sl->at >= 0 ? sl->nb : 0;
}
int synth_slot_wait(const synth_t *s, int i)
{
    return i >= 0 && i < 2 * NTRK && s->t[i >> 1].sl[i & 1].at < 0 ? slot_need(s, &s->t[i >> 1].sl[i & 1]) : 0;
}
/* this block's buses (synth_prepare): each track's slots (their effects, knobs, mixes), gains and wow; which voices
 * join which bus; the busiest split */
static void bus_prepare(synth_t *s, uint32_t n)
{
    const uint8_t *gp = s->par[SY_GLFO_TRK];
    const int groute = (gp[TP_LX] & 15) | (gp[TP_LX2] & 15) << 4, last = s->nck - 1;
    int i;
    uint32_t snd = 0, had = 0;                   /* the tracks with a voice sounding (an off slot goes live: one pass);
                                                  * a voice on their bus the last stretch */
    for (i = 0; i < NVOICE; i++) {
        if (s->v[i].trk < NTRK && v_on(&s->v[i]))
            snd |= 1u << s->v[i].trk;
        had |= 1u << s->grp[i];
    }
    had >>= 1;                                   /* (grp: the track + 1) */
    for (i = 0; i < NTRK; i++) {
        trk_t *t = &s->t[i];
        const uint8_t *const lk = t->lock, *par = s->par[i];
        const int engine = LP(lk, par, TP_ENGINE, 0), kit = engine == EG_DRUMLINE, nl = kit && synth_kpar ? 0xFF : 0;
        if (nl)                                  /* (a kit's knobs as the engine has them: its LFOs write them) */
            par = synth_kpar[i];
        int ef0 = LP(lk, par, TP_S1TYPE, nl), ef1 = LP(lk, par, TP_S2TYPE, nl);   /* (each slot's effect once: slot_ef) */
        if (ef0 >= NEF || !ef0 || !LP(lk, par, TP_S1MIX, nl))
            ef0 = EF_OFF;
        if (ef1 >= NEF || !ef1 || !LP(lk, par, TP_S2MIX, nl))
            ef1 = EF_OFF;
        const int dest = t->ldest,
                  vr = kit ? 0 : ef0 == EF_RING ? 1 : ef1 == EF_RING ? 2 : 0;
        float off = t->loff[last], g = groute >> i & 1 ? s->goff[last] : 0.0f, vol, lev, ct = 0.0f;
        int gd = g != 0.0f ? glfo_dest(gp) : -1;
        s->lead[i] = -1;
        t->nbus = t->nins = t->wowon = 0;
        for (int q = 0; q < 2; q++) {
            efx_slot_t *sl = &t->sl[q];
            int ef = q + 1 == vr ? EF_OFF : q ? ef1 : ef0;   /* (the voices' ring: not here) */
            const uint16_t *const sp = TP_SLOT[q];
            if (ef == sl->ef && ef != EF_REVERB) {
                sl->fo = 0;                      /* (the same effect: efx_slot_want's answer) */
            } else {
                const int md = LP(lk, par, sp[SL_X1], nl) & 127;
                ef = efx_slot_want(sl, ef, ef == EF_REVERB && md < NRV ? md : 0);   /* (another while it plays: the old
                                                  * one a block more, to dry) */
                sl->ef = (uint8_t)ef;
            }
            if (ef == EF_OFF) {                  /* (off while the track sounds: an effect turned on starts from dry) */
                if (!sl->live)
                    sl->live = (uint8_t)(snd >> i & 1u);
                continue;
            }
            if (!sl->fo) {
                for (int j = 0; j < 3; j++) {
                    const int p = sp[SL_K1 + j], v = LP(lk, par, p, nl);
                    const float add = q == 0 && j == 0 && gd == GD_CHAR ? g : 0.0f;
                    sl->k[j] = kit ? (float)(v & 127)
                               : p != dest && add == 0.0f ? (float)(v > 127 ? 127 : v)
                               : fm_clampf((p == dest ? fm_clampf((float)v + off, 0.0f, 127.0f) : (float)v) + add, 0.0f,
                                           127.0f);
                }
                for (int j = 0; j < 4; j++)
                    sl->xt[j] = (uint8_t)(LP(lk, par, sp[SL_X1 + j], nl) & 127);
                sl->mix = (uint8_t)(LP(lk, par, sp[SL_MIX], nl) & 127);
            }
            t->nbus++;
            t->nins = (uint8_t)(t->nins + !efx_is_char(ef));
            if (ef == EF_TAPE && !kit) {         /* (its wow on the voices' pitch) */
                t->wowon = 1;
                ct += (2.0f + 8.0f * (sl->k[0] * (1.0f / 127.0f))) * (float)sl->mix * (1.0f / 127.0f);
            }
        }
        if (!t->nbus && !kit && ((t->perf.mute & 2u) || t->wetq))
            t->nbus = 1;                         /* (wet only, or fading to or from it: on its bus, where its dry is
                                                  * cut after the sends are taken, bus_out) */
        if (!t->nbus || kit)
            continue;
        vol = (float)LP(lk, par, TP_VOLUME, 0);
        if (dest == TP_VOLUME)
            vol = fm_clampf(vol + off, 0.0f, 127.0f);
        vol *= 1.0f / 127.0f;
        lev = tp_level_gain(LP(lk, par, TP_LEVEL, 0)) * (100.0f / 127.0f);
        t->bus_gn = vol * vol * lev * 0.70710678f;
        if (engine != EG_ACID) {                 /* (the resonance's make-up, as each voice's: voice_chunk) */
            float res = (float)LP(lk, par, TP_RES, 0);
            if (dest == TP_RES)
                res = fm_clampf(res + off, 0.0f, 127.0f);
            t->bus_gn *= 1.0f - 0.6f * fm_clampf(res * (1.0f / 127.0f), 0.0f, 1.0f);
        }
        t->bus_s1 = fm_clampf((float)(LP(lk, par, TP_SEND1, 0) + t->perf.send1) + (gd == GD_SEND1 ? g : 0.0f), 0.0f, 127.0f) * (1.0f / 127.0f);
        t->bus_s2 = fm_clampf((float)(LP(lk, par, TP_SEND2, 0) + t->perf.send2) + (gd == GD_SEND2 ? g : 0.0f), 0.0f, 127.0f) * (1.0f / 127.0f);
        if (t->wowon)                            /* the wow: the voices' pitch, one for the track (voice_chunk) */
            for (int k = 0; k < s->nck; k++) {
                t->wow[0] = wrap1(t->wow[0] + 0.55f * CHUNK_S);
                t->wow[1] = wrap1(t->wow[1] + 6.1f * CHUNK_S);
                t->wowc[k] = ct * (fm_sin_turns(t->wow[0]) + 0.25f * fm_sin_turns(t->wow[1]));
            }
    }
    const int clr = ins_alloc(s);
#if FM1B_SD
    synth_cs_rings(s);
#endif
    if (clr)
        slots_clear(s, n);
    else
        clr_fr = 0;
    /* (a sounding voice onto its track's bus or off it, a slot turned on or off: its gains rescaled by the bus's, so
     * nothing steps; a bus that ran no voice starts at its gain. Before 2026-11-25 the voice's gain glided from the
     * other scale: a jump of the bus's gain, 9 dB at the defaults) */
    int cost[NTRK], cnt[NTRK], many = 0;         /* each bus's voices and their cost; the most one has */
    for (i = 0; i < NTRK; i++)
        cost[i] = cnt[i] = 0;
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &s->v[i];
        const int was = s->grp[i];
        int g = 0;
        s->grp[i] = 0;
        voice_units[i] = 0;
        if (!v_on(v))
            continue;
        voice_units[i] = (uint8_t)voice_cost(v);
        if (v->trk < NTRK && s->t[v->trk].nbus) {
            const int t = v->trk;
            s->grp[i] = (uint8_t)(g = t + 1);
            if (s->lead[t] < 0)
                s->lead[t] = (int8_t)i;
            cost[t] += voice_units[i];
            if (++cnt[t] > many)
                many = cnt[t];
        }
        if (was != g && !v->fresh) {
            trk_t *t = &s->t[v->trk];
            if (was) {
                v->glc *= t->bus_g;
                v->grc *= t->bus_g;
            } else {
                if (!(had >> v->trk & 1u))
                    t->bus_g = t->bus_gn;
                if (t->bus_g > 0.0f) {
                    v->glc /= t->bus_g;
                    v->grc /= t->bus_g;
                }
            }
        }
    }
    uint32_t was_split = 0;
    for (i = 0; i < NTRK; i++) {
        was_split |= (uint32_t)(s->split[i] >= 0) << i;
        s->split[i] = -1;
    }
    if (s->split_on && n <= BUS_N && many >= 2) {   /* the busiest buses of two voices or more: split (by their cost) */
        int k, whole = -1;
#ifndef PLAT_HOST
        /* a split bus's stage waits for both cores, then runs with the other idle: the bus with the dearest stage stays
         * whole, on one core beside the rest, when its voices and its stage together fit in a core's share of the
         * stretch (synth_share). A little less must fit to begin it than to keep it, so it doesn't go to and fro */
        for (i = 0; i < NTRK; i++) {
            const float st = s->t[i].stage_m, b = (float)cost[i] * COST_TICKS_UNIT + st;
            if (cnt[i] >= 2 && st > COST_TICKS_UNIT && (whole < 0 || st > s->t[whole].stage_m) &&
                b <= (was_split >> i & 1u ? s->share * 0.85f + st * 0.5f : s->share * 0.95f))
                whole = i;
        }
#endif
        (void)was_split;
        for (k = 0; k < NSPLIT; k++) {
            int best = -1;
            for (i = 0; i < NTRK; i++)
                if (cnt[i] >= 2 && i != whole && s->split[i] < 0 && !(s->drum_trk >> i & 1u) && (best < 0 || cost[i] > cost[best]))
                    best = i;
            if (best < 0)
                break;
            s->split[best] = (int8_t)k;
            s->lead[best] = -1;                  /* (no group: each voice its own turn) */
            for (int c = s->split_on == 2; c < 2; c++)   /* (2: the first core's pairs by synth_split_ready) */
                for (uint32_t j = 0; j < n; j++)
                    bus_sp[c][k][0][j] = bus_sp[c][k][1][j] = 0.0f;
        }
    }
    for (i = 0; i < NTRK; i++) {                 /* a bus whose voices have ended rings out (a stage's state: the fold's
                                                  * DC blocker, the tape's roll-off; stopped at once it stepped to 0, a
                                                  * click; a slot's tail: rumble's): a silent voice carries its turn, its
                                                  * frames moved on as idle */
        trk_t *t = &s->t[i];
        float e = 0.0f;
        if (!t->nbus || P(s, i, TP_ENGINE) == EG_DRUMLINE)
            continue;                            /* (a kit's slots ring on in the engine: synth_slots_ring) */
        if (s->lead[i] >= 0 || s->split[i] >= 0) {   /* (playing: its slots' tail from here, in blocks) */
            ins_tail_set(s, t, n);
            continue;
        }
        for (int q = 0; q < 2; q++) {
            const efx_slot_t *sl = &t->sl[q];
            const float *z = sl->u.ch.z;
            if (efx_is_char(sl->ef) && sl->zef == sl->ef)
                e += fm_fabsf(z[0]) + fm_fabsf(z[1]) + fm_fabsf(z[2]) + fm_fabsf(z[3]) + fm_fabsf(z[6]) +
                     fm_fabsf(z[7]);             /* (z[4], z[5]: phases, not sound) */
        }
        if (t->ins_tail)
            t->ins_tail--;
        if (e < 1e-5f && !t->ins_tail && !slot_awake(&t->sl[0]) && !slot_awake(&t->sl[1]))
            continue;
        for (int vi = 0; vi < NVOICE; vi++)
            if (!s->grp[vi] && !v_sounding(&s->v[vi])) {
                s->grp[vi] = (uint8_t)(i + 1);
                s->lead[i] = (int8_t)vi;
                break;
            }
    }
}
static void voice_render(synth_t *s, int core, int vi, float *l, float *r, float *s1, float *s2, uint32_t n, int tap);
/* a bus track's voices, its stage, its gains, its sends and its share of the USB audio input's track: n frames, at
 * from frame at of the render (the tap's place) */
static void bus_out(synth_t *s, int core, int trk, float *bl, float *br, float *l, float *r, float *s1, float *s2,
                    uint32_t n, uint32_t at);
static void bus_piece(synth_t *s, int core, int trk, float *l, float *r, float *s1, float *s2, uint32_t n, uint32_t at)
{
    float *bl = bus_px[core != 0][0], *br = bus_px[core != 0][1];
    int i;
    uint32_t j;
    for (j = 0; j < n; j++)
        bl[j] = br[j] = 0.0f;
    for (i = 0; i < NVOICE; i++)
        if (s->grp[i] == trk + 1)
            voice_render(s, core, i, bl, br, s1, s2, n, 0);
    bus_out(s, core, trk, bl, br, l, r, s1, s2, n, at);
}
/* a slot on a pair (a synth track's bus; a kit's, kit 1: its ring at C4, its stage always both sides, as the kit's
 * character ran), in place (dsp/efx.c efx_slot_run; its memory the pool's) */
static void slot_run(synth_t *s, trk_t *t, efx_slot_t *sl, int kit, float *bl, float *br, uint32_t n)
{
    efx_slot_run(sl, kit, s->bpm, t->ins_in, sl->at >= 0 ? efx_pool[(int)sl->at] : 0, bl, br, n);
}
/* a bus's pair (bl, br: its voices' sum) through its slots, its gains and sends into l, r, s1, s2, its share of the
 * USB audio input's track (core's sink) */
static void bus_out(synth_t *s, int core, int trk, float *bl, float *br, float *l, float *r, float *s1, float *s2,
                    uint32_t n, uint32_t at)
{
    trk_t *t = &s->t[trk];
    float g = t->bus_g, dg;
    const float k1 = t->bus_s1, k2 = t->bus_s2;
    uint32_t j;
#ifndef PLAT_HOST
    const uint32_t t0 = synth_clock ? synth_clock() : 0u;
#endif
    slot_run(s, t, &t->sl[0], 0, bl, br, n);
    slot_run(s, t, &t->sl[1], 0, bl, br, n);
    dg = (t->bus_gn - g) / (float)n;             /* (the gain glides across the block) */
    if (!t->wetq && !(t->perf.mute & 2u)) {      /* (the dry as it is) */
        for (j = 0; j < n; j++) {
            float ol = bl[j] * g, or_ = br[j] * g, mono = (ol + or_) * 0.5f;
            g += dg;
            l[j] += ol;
            r[j] += or_;
            s1[j] += mono * k1;
            s2[j] += mono * k2;
#if TAP_W == 2
            bl[j] = ol;                          /* (for the tap: the pair) */
            br[j] = or_;
#else
            bl[j] = ol + or_;                    /* (for the tap) */
#endif
        }
    } else {                                     /* wet only (the Mix page's): the sends as ever, the dry faded out
                                                  * (or back) over ~5 ms, linear across the piece */
        const int q0 = t->wetq, st = (int)((n * 255u + 219u) / 220u), q1 = t->perf.mute & 2u ? (q0 + st > 255 ? 255 : q0 + st)
                                                                                        : (q0 - st < 0 ? 0 : q0 - st);
        float d = (float)(255 - q0) * (1.0f / 255.0f), dd = (float)(q0 - q1) * (1.0f / 255.0f) / (float)n;
        for (j = 0; j < n; j++) {
            float ol = bl[j] * g, or_ = br[j] * g, mono = (ol + or_) * 0.5f;
            g += dg;
            d += dd;
            l[j] += ol * d;
            r[j] += or_ * d;
            s1[j] += mono * k1;
            s2[j] += mono * k2;
#if TAP_W == 2
            bl[j] = ol;
            br[j] = or_;
#else
            bl[j] = ol + or_;
#endif
        }
        t->wetq = (uint8_t)q1;
    }
    t->bus_g = t->bus_gn;
#ifndef PLAT_HOST
    if (n >= 32u && synth_clock)
        t->stage_m += ((float)(synth_clock() - t0) / (float)n - t->stage_m) * 0.25f;
#endif
    if (synth_tap[core != 0].p) {                /* the track's share of the USB audio input (tap_voice's, the pair's
                                                  * sum over the centre's gains) */
        const synth_tap_t *tp = &synth_tap[core != 0];
#if TAP_W == 2
        const float k = tp->k;
#else
        const float k = tp->k * 0.70710678f;
#endif
        const uint32_t st = tp->stride;
        uint32_t e = at < tp->run ? (tp->run - at < n ? tp->run - at : n) : 0u;   /* (to the ring's end, then on) */
        int16_t *q = tp->p + at * st + trk * TAP_W;
        for (j = 0;;) {
            for (; j < e; j++, q += st) {
                float x = fm_clampf(bl[j] * k, -65536.0f, 65536.0f) + (float)q[0];
                q[0] = (int16_t)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int32_t)x);
#if TAP_W == 2
                x = fm_clampf(br[j] * k, -65536.0f, 65536.0f) + (float)q[1];
                q[1] = (int16_t)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int32_t)x);
#endif
            }
            if (j >= n)
                break;
            q = tp->p2 + (at + j - tp->run) * st + trk * TAP_W;
            e = n;
        }
    }
}
static void bus_render(synth_t *s, int core, int trk, float *l, float *r, float *s1, float *s2, uint32_t n)
{
    for (uint32_t at = 0; at < n; at += BUS_N) {
        uint32_t m = n - at < BUS_N ? n - at : BUS_N;
        bus_piece(s, core, trk, l + at, r + at, s1 + at, s2 + at, m, at);
    }
}
void synth_render_on(synth_t *s, int core, int v0, int v1, float *l, float *r, float *s1, float *s2, uint32_t n)
{
    int vi;
    if (v0 < 0)
        v0 = 0;
    if (v1 > NVOICE)
        v1 = NVOICE;
    int8_t ord[NVOICE];
    int no = 0, oi;
    for (vi = v0; vi < v1; vi++) {               /* on the FM-1 the voices grouped by engine (each engine's code
                                                  * fetched from the flash once, then reused from the cache by the
                                                  * next); the simulator keeps their order: its sums the same split
                                                  * or whole (synth_test) */
        int j = no++;
#ifndef PLAT_HOST
        int e = s->v[vi].engine;
        while (j > 0 && s->v[ord[j - 1]].engine > e) {
            ord[j] = ord[j - 1];
            j--;
        }
#endif
        ord[j] = (int8_t)vi;
    }
    for (oi = 0; oi < no; oi++) {
        vi = ord[oi];
        if (s->grp[vi] && s->split[s->grp[vi] - 1] >= 0) {   /* (a split bus: its pair on this core) */
            float (*pr)[BUS_N] = bus_sp[core != 0][(int)s->split[s->grp[vi] - 1]];
            voice_render(s, core, vi, pr[0], pr[1], s1, s2, n, 0);
        } else if (!s->grp[vi])
            voice_render(s, core, vi, l, r, s1, s2, n, 1);
        else if (s->lead[s->grp[vi] - 1] == vi)  /* (a track's character on its bus: its first voice renders them all;
                                                  * the others are rendered with it) */
            bus_render(s, core, s->grp[vi] - 1, l, r, s1, s2, n);
    }
}

void synth_render(synth_t *s, int v0, int v1, float *l, float *r, float *s1, float *s2, uint32_t n)
{
    synth_render_on(s, v0 == 0 && v1 < NVOICE, v0, v1, l, r, s1, s2, n);   /* (the second core's: [0, k), k < 16) */
}
void synth_share(synth_t *s, float ticks) { s->share += (ticks - s->share) * 0.25f; }
int synth_bus_joins(const synth_t *s, uint32_t n)
{
    int c = 0;
    for (int trk = 0; n <= BUS_N && trk < NTRK; trk++)
        c += s->split[trk] >= 0;
    return c;
}
void synth_bus_join(synth_t *s, int part, float *l, float *r, float *s1, float *s2, uint32_t n)
{
    int c = 0;
    for (int trk = 0; trk < NTRK; trk++) {
        int k = s->split[trk];
        if (k < 0 || n > BUS_N || (part >= 0 && (c++ & 1) != part))
            continue;
        float *bl = bus_sp[0][k][0], *br = bus_sp[0][k][1];
        const float *cl = bus_sp[1][k][0], *cr = bus_sp[1][k][1];
        for (uint32_t j = 0; j < n; j++) {       /* the second core's share in, then the stage once */
            bl[j] += cl[j];
            br[j] += cr[j];
        }
        bus_out(s, 0, trk, bl, br, l, r, s1, s2, n, 0);
    }
}
void synth_split(synth_t *s, int on) { s->split_on = (uint8_t)(on == 2 ? 2 : on != 0); }
void synth_drum_tracks(synth_t *s, uint32_t mask) { s->drum_trk = (uint8_t)mask; }
int synth_voice_trk(const synth_t *s, int vi) { return vi >= 0 && vi < NVOICE ? s->v[vi].trk : -1; }
int synth_tap_trk(const synth_t *s, int vi) { return s->grp[vi] ? s->grp[vi] - 1 : s->v[vi].trk; }
void synth_split_ready(synth_t *s, uint32_t n)
{
    if (s->split_on != 2 || n > BUS_N)
        return;
    for (int trk = 0; trk < NTRK; trk++)
        if (s->split[trk] >= 0)
            for (uint32_t j = 0; j < n; j++)
                bus_sp[0][s->split[trk]][0][j] = bus_sp[0][s->split[trk]][1][j] = 0.0f;
}
_Static_assert(NSPLIT >= 2, "synth_kit_scratch: five buffers in the first core's pairs");
float *synth_kit_scratch(int k)
{
    switch (k) {
    case 0: return bus_px[0][0];
    case 1: return bus_px[0][1];
    case 2: return bus_sp[0][0][0];
    case 3: return bus_sp[0][0][1];
    default: return bus_sp[0][1][0];
    }
}
void synth_kit_slots(synth_t *s, int trk, float *l, float *r, const float *kick, uint32_t n)
{
    if (trk < 0 || trk >= NTRK)
        return;
    s->t[trk].ins_in = kick;
    slot_run(s, &s->t[trk], &s->t[trk].sl[0], 1, l, r, n);
    slot_run(s, &s->t[trk], &s->t[trk].sl[1], 1, l, r, n);
    s->t[trk].ins_in = 0;
}
int synth_slots_ring(synth_t *s, int trk, int sounding, uint32_t n)
{
    trk_t *t;
    if (trk < 0 || trk >= NTRK)
        return 0;
    t = &s->t[trk];                              /* (its effects and knobs: bus_prepare's, this block's) */
    if (!t->nins)
        return t->ins_tail = 0, sounding;
    if (sounding) {
        ins_tail_set(s, t, n);
        return 1;
    }
    if (t->ins_tail)
        t->ins_tail--;
    return t->ins_tail != 0 || slot_awake(&t->sl[0]) || slot_awake(&t->sl[1]);
}
void synth_bus_reset(synth_t *s, int core)
{
    for (int trk = 0; trk < NTRK; trk++)
        if (s->split[trk] >= 0)
            for (int j = 0; j < BUS_N; j++)
                bus_sp[core != 0][s->split[trk]][0][j] = bus_sp[core != 0][s->split[trk]][1][j] = 0.0f;
}

int synth_sounding(const synth_t *s, int v0, int v1)
{
    int i;
    for (i = v0 < 0 ? 0 : v0; i < v1 && i < NVOICE; i++)
        if (v_sounding(&s->v[i]))
            return 1;
    return 0;
}
static __attribute__((noinline)) const voice_t *slc_newest(const synth_t *s, int trk)
{
    int i, best = -1;
    for (i = 0; i < NVOICE; i++) {
        const voice_t *v = &s->v[i];
        if (v->trk != trk || v->engine != EG_SLICE || v->amp.stage == ENV_OFF || v->steal_phase == 1 ||
            v->o[4] < 0.5f || v->o[3] > 0.5f)
            continue;
        if (best < 0 || v->age > s->v[best].age)
            best = i;
    }
    return best < 0 ? 0 : &s->v[best];
}
int synth_slice_now(const synth_t *s, int trk, int *slice, int32_t *pos)
{
    const voice_t *v = slc_newest(s, trk);
    if (!v)
        return 0;
    *slice = (int)v->o[2];
    *pos = (int32_t)v->o[0];
    return 1;
}
#ifdef PLAT_HOST
int synth_held(const synth_t *s)                 /* (the simulator's) */
{
    int n = 0;
    for (int i = 0; i < NVOICE; i++)
        n += s->v[i].amp.stage != ENV_OFF && (s->v[i].held || (s->v[i].steal_phase == 1 && s->v[i].pend_held));
    return n;
}
#endif
int synth_slice_at(const synth_t *s, int trk, synth_slice_t *q)
{
    const voice_t *v = slc_newest(s, trk);
    if (!v)
        return 0;
    q->smp = (int)v->c.ex[6];
    q->pos = (int32_t)v->o[0];
    q->a = (int32_t)v->o[9];
    q->b = (int32_t)v->o[10];
    if (q->b <= 0) {                             /* none kept (slc_rest): an even slice, worked out as it plays */
        const int ns = (int)v->c.ex[7], k = (int)v->o[2];
        const smp_t *sm = smp_get(q->smp);
        const smp_pts_t even = {0, 0};
        if (!sm || k < 0 || k >= ns)
            return 0;
        q->a = (int32_t)smp_cut_at(even, sm->n, ns, k);
        q->b = (int32_t)smp_cut_at(even, sm->n, ns, k + 1);
    }
    return 1;
}
int synth_tulle_grains(const synth_t *s, int trk, int32_t *pos, uint8_t *lvl, int max)
{
    int n = 0;
    for (int k = 0; k < TL_POOL && n < max; k++) {
        const tl_grain_t *g = &tl_mem[k];
        const voice_t *v = &s->v[g->own % NVOICE];
        float w;
        if (!g->on || v->trk != trk || v->engine != EG_TULLE || v->amp.stage == ENV_OFF)
            continue;
        w = tl_win(g->ph, g->att);
        pos[n] = g->pos;
        lvl[n] = (uint8_t)(fm_clampf(w * v->amp.level, 0.0f, 1.0f) * 255.0f);
        n++;
    }
    return n;
}
int synth_voices_used(const synth_t *s)
{
    int i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += v_sounding(&s->v[i]);
    return n;
}

/* ------------------------------------------------------- parameter info --- */
static const tp_info_t FIXED[NTP_SOUND + 13] = {
    {NM(engine), 0, NENGINE - 1, 0, PK_NAMES, EG_NAME}, {NM_BLANK, 0, 127, 0, PK_NN, 0}, {NM_BLANK, 0, 127, 0, PK_NN, 0},
    {NM_BLANK, 0, 127, 0, PK_NN, 0},                          {NM_BLANK, 0, 127, 0, PK_NN, 0},
    {NM(mode), 0, 3, VM_POLY, PK_NAMES, VMODE_N},         {NM(glide), 0, 127, 0, PK_NUM, 0},
    {NM(bend), 0, 8, 2, PK_NAMES, BEND_N},                {NM(volume), 0, 127, 100, PK_PCT, 0},
    {NM(attack), 0, ENV_HI, 0, PK_MS, 0},                 {NM(decay), 0, ENV_HI, 60, PK_MS, 0},
    {NM(sustain), 0, 127, 100, PK_PCT, 0},                {NM(release), 0, ENV_HI, 40, PK_MS, 0},
    {NM(attack), 0, ENV_HI, 0, PK_MS, 0},                 {NM(decay), 0, ENV_HI, 60, PK_MS, 0},
    {NM(sustain), 0, 127, 0, PK_PCT, 0},                  {NM(release), 0, ENV_HI, 40, PK_MS, 0},
    {NM(cutoff), 0, 127, 110, PK_HZ, 0},                  {NM(reso), 0, 127, 20, PK_PCT, 0},
    {NM(env), 0, 127, 64, PK_BIP, 0},                     {NM(keytrack), 0, 127, 64, PK_PCT, 0},
    {NM(type), 0, NFT - 1, FT_LP24, PK_NAMES, FTYPE_N},    {NM(fx_1), 0, 127, 0, PK_PCT, 0},
    {NM(fx_2), 0, 127, 0, PK_PCT, 0},
    {NM(type), 0, NLT - 1, LT_OFF, PK_NAMES, LTYPE_N},    {NM(rate), 0, 127, 3, PK_HZ_SYNC, 0},
    {NM(amount), 0, 127, 64, PK_BIP, 0},                  {NM(target), 0, NLD - 1, LD_FILTER, PK_NAMES, LDEST_N},
    {NM(control), 0, 3, 0, PK_NUM, 0},                      {NM(shape), 0, 4, 1, PK_NAMES, VSHAPE_N},
    /* the character stage: its amount and tone print per type (tp_text_par) */
    {NM(effect), 0, NEF - 1, EF_OFF, PK_NAMES, EF_N},     {NM(amount), 0, 127, 64, PK_PCT, 0},
    {NM(tone), 0, 127, 64, PK_BIP, 0},                    {NM(mix), 0, 127, 127, PK_PCT, 0},
    /* TP_X1 .. TP_X4: the engine's second page: none but an engine's own (tp_info: knit's, rayon's) */
    {NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0},
    {NM(octave), 0, 4, 2, PK_NAMES, OCT_N},                /* TP_OCT */
    /* TP_PLAYER .. TP_CHAN */
    {NM(player), 0, NPL - 1, PL_OFF, PK_NAMES, PLAYER_N}, {NM(rate), 0, NARPSPD - 1, ARP_1_16, PK_NAMES, ARPSPD_N},
    {NM(pattern), 0, 7, 0, PK_NAMES, ARPPAT_N},           {NM(range), 1, 4, ARP_RANGE_DEF, PK_NUM, 0},
    {NM(hold), 0, 1, 0, PK_SWITCH, 0},                    {NM(gate), ARP_GATE_LO, 127, ARP_GATE_DEF, PK_PCT, 0},
    {NM(style), 0, 6, 0, PK_NAMES, ARPSTY_N},             {NM(glide), 0, 2, 0, PK_NAMES, ARPGLD_N},
    {NM(stereo), 0, 2, 0, PK_NAMES, ARPSTE_N},            {NM(level), 0, 127, 100, PK_FADER, 0},
    {NM(pan), 0, 127, 64, PK_BIP, 0},                     {NM(follow), 0, NBM - 1, 1, PK_NAMES, BRAIN_N},
    {NM(midi_out), 0, TP_CHAN_MAX, 1, PK_NUM, 0}};
/* a drumline key's values (synth.h DP_*); its model's knobs take their names and defaults from drumline.c
 * (tp_info_par). The key's envelope and filter: its Envelope and Filter pages */
static const tp_info_t DRUMP[DP_N] = {{NM(model), 0, NDM - 1, 0, PK_NAMES, DM_NAME}, {NM(knob_1), 0, 127, 64, PK_NN, 0},
                                      {NM(knob_2), 0, 127, 64, PK_NN, 0}, {NM(knob_3), 0, 127, 64, PK_NN, 0},
                                      {NM(knob_4), 0, 127, 64, PK_NN, 0}, {NM(random), 0, 127, 0, PK_PCT, 0},
                                      {NM(pan), 0, 127, 64, PK_BIP, 0}, {NM(volume), 0, 127, 76, PK_DB, 0},
                                      {NM(mode), 0, NPM - 1, PM_ONESHOT, PK_NAMES, PM_NAME},
                                      {NM(attack), 0, 127, 0, PK_DMS, 0}, {NM(hold), 0, 127, 0, PK_DMS, 0},
                                      {NM(decay), 0, 127, 127, PK_DECAY, 0}, {NM(delay), 0, 127, 0, PK_LAGMS, 0},
                                      {NM(cutoff), 0, 127, 127, PK_HZ, 0}, {NM(reso), 0, 127, 0, PK_PCT, 0},
                                      {NM(env), 0, 127, 64, PK_BIP, 0}, {NM(drive), 0, 127, 0, PK_PCT, 0},
                                      {NM(type), 0, NDF - 1, DF_OFF, PK_NAMES, DFTYPE_N},
                                      {NM(fx_1), 0, 127, 0, PK_PCT, 0}, {NM(fx_2), 0, 127, 0, PK_PCT, 0}};
static const tp_info_t DFE_P[DFE_N] = {{NM(attack), 0, 127, 0, PK_DMS, 0}, {NM(decay), 0, 127, 127, PK_DECAY, 0}};
/* a drumline track's kit values: TP_A..TP_R (the Kit env page until 2026-12-14: played as saved, no page) and Kit Filter
 * (the bus: TP_CUT..TP_KTRK) */
static const tp_info_t DRUMENV[4] = {{NM(delay), 0, 127, 0, PK_PCT, 0}, {NM(attack), 0, 127, 0, PK_PCT, 0},
                                     {NM(random), 0, 127, 0, PK_PCT, 0}, {NM(length), 0, 127, 64, PK_PCT, 0}};
static const tp_info_t DRUMFLT[4] = {{NM(low_cut), 0, 127, 0, PK_HZ, 0}, {NM(comp), 0, 127, 0, PK_PCT, 0},
                                     {NM(drive), 0, 127, 0, PK_PCT, 0}, {NM(high_cut), 0, 127, 127, PK_HZ, 0}};
static const tp_info_t NONE_P = {NM_NONE, 0, 0, 0, PK_NUM, 0};
/* acid's pages (its 303's knobs, bass303.c's ranges and defaults, the stock 303's; tp_text_i): Filter cutoff 314 ..
 * 2394 Hz, resonance, env mod, low cut (the feedback high-pass, 350 .. 100 Hz); Envelope attack (0.3 ms .. 3 s), decay
 * (200 .. 2000 ms), accent decay (30 ms .. 3 s), length (the held note's fade, 30 ms .. 3 s); Sub drive, its type,
 * shaper (the square's); the LFO's filter and envelope knobs name them */
static const tp_info_t ACID_F_P[4] = {{NM(cutoff), 0, 127, 64, PK_NUM, 0}, {NM(reso), 0, 127, 64, PK_PCT, 0},
                                      {NM(env_mod), 0, 127, 64, PK_PCT, 0}, {NM(low_cut), 0, 127, 86, PK_NUM, 0}};
static const tp_info_t ACID_E_P[4] = {{NM(attack), 0, 127, 32, PK_NUM, 0}, {NM(decay), 0, 127, 64, PK_NUM, 0},
                                      {NM(accent_dec), 0, 127, 7, PK_NUM, 0}, {NM(length), 0, 127, 51, PK_NUM, 0}};
static const tp_info_t ACID_X_P[4] = {{NM(drive), 0, 127, 0, PK_PCT, 0}, {NM(type), 0, 2, 1, PK_NAMES, ACIDD_N},
                                      {NM(shaper), 0, 127, 27, PK_PCT, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}};
NAMES(ACIDF_N, 4, "cutoff", "reso", "env mod", "low cut");
NAMES(ACIDE_N, 4, "attack", "decay", "accent dec", "length");
static const tp_info_t LFO_PARAM_ACID = {NM(target), 0, 3, 0, PK_NAMES, ACIDF_N};
static const tp_info_t LFO_PARAM_ACIDE = {NM(target), 0, 3, 0, PK_NAMES, ACIDE_N};
/* its mode and filter type: one each, named (the pages read a type's name by its value, whatever it is) */
NAMES(ACIDVM_N, 3, "legato", "legato", "legato");
NAMES(ACIDFT_N, NFT, "303", "303", "303", "303", "303", "303");
static const tp_info_t ACID_VM_P = {NM(mode), 0, 0, 0, PK_NAMES, ACIDVM_N};
static const tp_info_t ACID_FT_P = {NM(type), 0, 0, 0, PK_NAMES, ACIDFT_N};
/* knit's TP_X1..X4: osc 2's interval (+-24 semitones about 64; on the Osc 2 page) and level, the sub, the noise (on
 * Levels; knit_prep) */
static const tp_info_t KNIT_X_P[4] = {{NM(interval), 40, 88, 64, PK_BIPST, 0}, {NM(osc_2), 0, 127, 0, PK_PCT, 0},
                                    {NM(sub), 0, 127, 0, PK_PCT, 0}, {NM(noise), 0, 127, 0, PK_PCT, 0}};
/* osc 2's own (the Osc 2 page, after its interval): its wave (O2W_*), its own shape (as osc 1's wave knob: "-" but
 * for saw, square, pulse), its fine tune (+-50 cents) */
NAMES(O2WAVE_N, NO2W, "same", "saw", "square", "pulse", "triangle", "sine");
static const tp_info_t O2WAVE_P = {NM(wave), 0, NO2W - 1, O2W_SAME, PK_NAMES, O2WAVE_N};
static const tp_info_t O2SHAPE_P = {NM(shape), 0, 127, 0, PK_NN, 0};
static const tp_info_t O2FINE_P = {NM(fine), 14, 114, 64, PK_CENT, 0};
NAMES(KSUB_N, NKS, "sine", "square", "low square", "low pulse");
NAMES(RO_N, NRO, "off", "stack", "layer");
static const tp_info_t ROPS_P[4] = {{NM(ops), 0, NRO - 1, RO_OFF, PK_NAMES, RO_N}, {NM(ratio), 0, RO_NRATIO - 1, 1, PK_NUM, 0},
                                    {NM(depth), 0, 127, 0, PK_NN, 0}, {NM(feedback), 0, 127, 0, PK_NN, 0}};
static const tp_info_t KANALOG_P = {NM(analog), 0, 127, 0, PK_NN, 0};
static const tp_info_t HPF_P = {NM(low_cut), 0, 127, 0, PK_LOWCUT, 0};
/* the slots (synth.h TP_SLOT): slot 2's effect, a slot's mix; its knobs and extras as its effect names them (slot_info:
 * dsp/efx.c's catalog) */
static const tp_info_t ITYPE_P = {NM(effect), 0, NEF - 1, EF_OFF, PK_NAMES, EF_N};
static const tp_info_t SMIX_P = {NM(mix), 0, 127, 127, PK_PCT, 0};
static const tp_info_t INS_ANY_P = {NM_BLANK, 0, 127, 0, PK_NN, 0};
NAMES(PH_STYLE_N, 3, "phaser", "jet", "deep");   /* (efx.c efx_jet) */
NAMES(PH_SYNC_N, 5, "off", "1 bar", "2 bars", "4 bars", "8 bars");
static const tp_info_t *slot_info(const uint8_t *par, int q, int j)
{
    static tp_info_t ring[8];                    /* (made on asking: a few held at once) */
    static uint8_t at;
    static const uint8_t KIND[7] = {PK_NN, PK_PCT, PK_BIP, PK_HZ_SYNC, PK_NAMES, PK_NUM, PK_NUM};   /* (EK_*) */
    int ef = par[TP_SLOT[q][SL_EF]], k = j <= SL_K3 ? j - SL_K1 : 3 + j - SL_X1;
    const char *nm;
    tp_info_t *i;
    if (j == SL_EF)
        return q ? &ITYPE_P : &FIXED[TP_CTYPE];
    if (j == SL_MIX)
        return q ? &SMIX_P : &FIXED[TP_CMIX];
    ef = ef < NEF ? ef : EF_OFF;
    nm = efx_knob_word(ef, par[TP_SLOT[q][SL_X1]], k);   /* (the reverb's in its mode: the plate's motion) */
    i = &ring[at++ & 7u];
    *i = (tp_info_t){nm && ef ? NAME_OF(nm) : NM_NONE, 0, 127, 0, PK_NUM, 0};
    if (!nm || !ef || txt0(nm) == '-')             /* (none: its value kept as it is) */
        return i;
    if (k < 3) {
        i->def = EFX[ef].def[k];
        i->kind = KIND[EFX[ef].kind[k]];
        if (EFX[ef].kind[k] == EK_LIST)
            i->hi = ef == EF_GATE ? EFX_NGATE - 1 : 2, i->names = ef == EF_GATE ? EFX_GATE_N : JUNO_N;
    } else {
        i->def = EFX[ef].xdef[k - 3];
        i->kind = PK_NN;
        if (ef == EF_REVERB && k == 3)           /* (the reverb's mode) */
            i->hi = NRV - 1, i->kind = PK_NAMES, i->names = RV_NAME;
        if (ef == EF_PHASER && k == 4)           /* (its style; the sweep synced to bars, jet's and deep's) */
            i->hi = 2, i->kind = PK_NAMES, i->names = PH_STYLE_N;
        if (ef == EF_PHASER && k == 5)
            i->hi = 4, i->kind = PK_NAMES, i->names = PH_SYNC_N;
    }
    return i;
}
static const tp_info_t TULLE_G_P[4] = {{NM(shape), 0, 127, 0, PK_NN, 0}, {NM(reverse), 0, 127, 0, PK_PCT, 0},
                                       {NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}};
static const tp_info_t KMOD_P[4] = {{NM(sync), 0, 1, 0, PK_SWITCH, 0}, {NM(sweep), 0, KSWEEP_MAX, 0, PK_SEMI, 0},
                                    {NM(cross), 0, 127, 0, PK_NN, 0}, {NM(sub), 0, NKS - 1, KS_SINE, PK_NAMES, KSUB_N}};
static const tp_info_t RUP_P = {NM(oct_up), 0, 3, 0, PK_NUM, 0};   /* (TP_RUP: the random player's octaves above) */
static const tp_info_t HITS_P = {NM(hits), 0, ARP_STEPS, 0, PK_NUM, 0};   /* (the arp's: seq.c arp_hit) */
/* the sample engine's second page (its loop modes only): where the loop starts in the region that plays, and how much
 * of the rest it loops (0 auto: the sample's own loop, else to the region's end) (smp_prep) */
static const tp_info_t SAMPLE_X_P[4] = {{NM(loop_start), 0, 127, 0, PK_PCT, 0}, {NM(loop_len), 0, 127, 0, PK_PCT, 0},
                                        {NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}};
/* orbit's second page: the index's fall (0 held; 20 ms .. 4 s), its floor, keyscale (rayon_prep) */
/* tulle's Sub page (tl_prep): the grains: size, density, pitch (random, up to an octave), width */
static const tp_info_t TULLE_X_P[4] = {{NM(size), 0, 127, 80, PK_NN, 0}, {NM(density), 0, 127, 70, PK_NN, 0},
                                       {NM(pitch), 0, 127, 0, PK_NN, 0}, {NM(width), 0, 127, 90, PK_PCT, 0}};
/* lace's Exciter page (lc_prep): the exciter, stretch (about 64), spread, hardness */
static const tp_info_t LACE_X_P[4] = {{NM(exciter), 0, NLX - 1, LX_MALLET, PK_NAMES, LACEX_N}, {NM(stretch), 0, 127, 64, PK_BIP, 0},
                                      {NM(spread), 0, 127, 64, PK_PCT, 0}, {NM(hardness), 0, 127, 80, PK_NN, 0}};
/* tartan's Sub page (tt_prep): the waves, shape, width, FM; its Morph page (knit's Mod page's bytes) */
static const tp_info_t TARTAN_X_P[4] = {{NM(waves), 0, TT_NWAVES - 1, 0, PK_NAMES, TT_WAVES_N}, {NM(shape), 0, 127, 0, PK_NN, 0},
                                        {NM(width), 0, 127, 90, PK_PCT, 0}, {NM(fm), 0, 127, 0, PK_NN, 0}};
static const tp_info_t TARTAN_M_P[4] = {{NM(morph), 0, 127, 0, PK_NN, 0}, {NM(amount), 0, 127, 0, PK_PCT, 0},
                                        {NM(pan), 0, 127, 0, PK_NN, 0}, {NM(sway), 0, 127, 0, PK_NN, 0}};
static const tp_info_t RAYON_X_P[4] = {{NM(fm_decay), 0, 127, 0, PK_NUM, 0}, {NM(fm_hold), 0, 127, 0, PK_PCT, 0},
                                       {NM(keyscale), 0, 127, 0, PK_PCT, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}};
/* the MIDI engine (EG_MIDI): its second page's knobs (each named by its CC: tp_info_par), and the eight knobs' CC
 * numbers (TP_A..TP_R, TP_FA..TP_FR; set on the SEL list): cutoff, resonance, attack, release; mod wheel, decay,
 * reverb, chorus */
static const tp_info_t MIDI_X_P[4] = {{NM(cc), 0, 127, 0, PK_NN, 0}, {NM(cc), 0, 127, 64, PK_NN, 0},
                                      {NM(cc), 0, 127, 0, PK_NN, 0}, {NM(cc), 0, 127, 0, PK_NN, 0}};
static const tp_info_t MIDI_CC_P[8] = {{NM(knob_1), 0, NMIDI_CC - 1, 74, PK_NUM, 0}, {NM(knob_2), 0, NMIDI_CC - 1, 71, PK_NUM, 0},
                                       {NM(knob_3), 0, NMIDI_CC - 1, 73, PK_NUM, 0}, {NM(knob_4), 0, NMIDI_CC - 1, 72, PK_NUM, 0},
                                       {NM(knob_5), 0, NMIDI_CC - 1, 1, PK_NUM, 0},  {NM(knob_6), 0, NMIDI_CC - 1, 75, PK_NUM, 0},
                                       {NM(knob_7), 0, NMIDI_CC - 1, 91, PK_NUM, 0}, {NM(knob_8), 0, NMIDI_CC - 1, 93, PK_NUM, 0}};
static const tp_info_t STRUM_P[4] = {{NM(roll), 0, 63, STRUM_ROLL_DEF, PK_NUM, 0}, {NM(pattern), 0, 3, 0, PK_NAMES, MPAT_N},
                                       {NM(chord), 0, NCHORD - 1, CH_HELD, PK_NAMES, CHORD_N}, {NM(hold), 0, 1, 0, PK_SWITCH, 0}};
/* random: P1..P4 page 1 (TP_P1..TP_AP4 are contiguous); AP1..AP4 page 2 (seq.c rand_notes) */
static const tp_info_t RAND_P[8] = {
    {NM(density), 0, 127, RAND_DENSITY_DEF, PK_PCT, 0},   /* P1: chance a grid step sounds */
    {NM(new_note), 0, 127, RAND_NOTE_DEF, PK_PCT, 0},  /* P2: chance the pitch phrase re-rolls each cycle */
    {NM(new_beat), 0, 127, RAND_BEAT_DEF, PK_PCT, 0}, /* P3: chance the rhythm phrase re-rolls each cycle */
    {NM(oct_down), 0, 3, 0, PK_NUM, 0},     /* P4: octaves below the step's (synth.h rand_oct_lo) */
    {NM(late), 0, 127, 0, PK_PCT, 0},   /* AP1: chance the next step is pushed late */
    {NM(length), 1, 64, RAND_LENGTH_DEF, PK_NUM, 0},    /* AP2: the generator cycle in grid steps */
    {NM(vel), 0, 127, 0, PK_PCT, 0},    /* AP3: chance the velocity is scaled */
    {NM(gate), 0, 127, 0, PK_PCT, 0}};  /* AP4: chance the gate is scaled */
NAMES(EVERY_N, NEC_EVERY, "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/4.", "1/2");
NAMES(HARM_N, NHARM, "off", "-octave", "-6th", "-5th", "-4th", "-3rd", "3rd", "4th", "5th", "6th", "7th", "octave", "9th", "10th");
static const tp_info_t ECHO_P[8] = {
    {NM(times), 1, EC_TIMES, EC_TIMES_DEF, PK_NUM, 0}, {NM(every), 0, NEC_EVERY - 1, EC_EVERY_DEF, PK_NAMES, EVERY_N},
    {NM(fade), 0, EC_FADE_MAX, EC_FADE_DEF, PK_PCT, 0}, {NM(pitch), 64 - 24, 64 + 24, 64, PK_BIPST, 0},
    {NM(speed), 64 - 50, 64 + 50, 64, PK_BIP, 0}, {NM(gate), 6, 127, 64, PK_PCT, 0},
    {NM(chance), 0, 127, 127, PK_PCT, 0}, {NM_NONE, 0, 0, 0, PK_NUM, 0}};
static const tp_info_t HARM_P[4] = {{NM(note_1), 0, NHARM - 1, HARM_3RD, PK_NAMES, HARM_N}, {NM(note_2), 0, NHARM - 1, HARM_5TH, PK_NAMES, HARM_N},
                                    {NM(note_3), 0, NHARM - 1, 0, PK_NAMES, HARM_N}, {NM(level), 0, 127, HARM_LEVEL_DEF, PK_PCT, 0}};
/* the LFO's knobs per type (synth.h): speed / amount / dest / x / x2 */
static const tp_info_t LFO_SPEED_DUCK = {NM(source), 0, DUCK_KICK, 0, PK_NAMES, DUCK_N};
static const tp_info_t LFO_AMT[NLT] = {{NM_NONE, 0, 0, 0, PK_NUM, 0}, {NM(amount), 0, 127, 64, PK_BIP, 0},
                                       {NM(vibrato), 0, 127, 64, PK_BIP, 0}, {NM(amount), 0, 127, 64, PK_PCT, 0},
                                       {NM(amount), 0, 127, 80, PK_PCT, 0}};
static const tp_info_t LFO_DEST_TREM = {NM(volume), 0, 127, 96, PK_BIP, 0};
static const tp_info_t LFO_DEST_DUCK = {NM(hold), 0, 127, 54, PK_MS, 0};
static const tp_info_t LFO_X_TREM = {NM(envelope), 0, 127, 64, PK_FADE, 0};
static const tp_info_t LFO_X_DUCK = {NM(release), 0, 127, 76, PK_MS, 0};
static const tp_info_t LFO_X2_TREM = {NM(shape), 0, 4, 0, PK_NAMES, TSHAPE_N};
static const tp_info_t LFO_X2_RAND = {NM(envelope), 0, 127, 64, PK_FADE, 0};
static const tp_info_t LFO_PARAM_ENV = {NM(target), 0, 3, 0, PK_NAMES, ENVP_N};
static const tp_info_t LFO_PARAM_FLT = {NM(target), 0, 4, 0, PK_NAMES, FLTP_N};   /* (4: lfo_ext's low cut) */
static const tp_info_t LFO_PARAM_AMP = {NM(target), 0, 3, 0, PK_NAMES, AMPP_N};
/* the knobs' tables, built when first asked (eknob_init) and read by the UI and synth_prepare (the first core): in NOINIT's
 * spare room (SY_SPARE), beside the kits' units */
static tp_info_t eknob[NENGINE][4] SY_SPARE;
/* the LFO's control knob on the synth module, for the engine asked last (lparam_of: the UI's, the main loop's only, one
 * at a time): the engine's four knobs' names, then lfo_ext's */
static tp_info_t lparam SY_SPARE;
static const char *lpname[4 + LX_EXT] SY_SPARE;
/* a drum model's knobs (four, up to eight): made when asked, into a ring (16: no caller holds
 * more at once; the UI's, the main loop's only). RAM is short: a table of every model's would take 48 bytes a model,
 * 96 with eight knobs */
static tp_info_t dk_ring[16] SY_SPARE;
static uint8_t dk_at;
static const tp_info_t *dknob_of(int m, int k);
static const tp_info_t DRUMX_P = {NM(knob_5), 0, 127, 0, PK_NN, 0};   /* a key's knob 5..8, the model unknown */
static uint8_t eknob_ready;

static void eknob_init(void)
{
    int e, k;
    for (e = 0; e < NENGINE; e++) {
        for (k = 0; k < 4; k++) {
            tp_info_t *i = &eknob[e][k];
            i->name = NAME_OF(nm_at(EG_KNOB, e * 4 + k));
            i->lo = 0;
            i->hi = 127;
            i->def = EG_DEF[e][k];
            i->kind = PK_NN;
            i->names = 0;
            if (e == EG_JACQUARD && k == 0) {
                i->hi = WT_NTABLE - 1;           /* (and the user wavetables there: tp_info_par) */
                i->kind = PK_NAMES;
                i->names = WTNAME_N;
            }
            if (e == EG_BELLOWS) {             /* the discrete 1..8 knobs */
                i->lo = 1;
                i->hi = 8;
                i->kind = PK_NUM;
            }
            if (e == EG_KNIT && k == 2) {      /* the voices, 1..7 */
                i->lo = 1;
                i->hi = KNIT_MAX;
                i->kind = PK_NUM;
            }
            if ((e == EG_CANE || e == EG_VOILE) && k == 0) {   /* the Braids models */
                i->hi = (uint8_t)(e == EG_CANE ? NCANE - 1 : NVOILE - 1);
                i->kind = PK_NAMES;
                i->names = e == EG_CANE ? CANE_N : VOILE_N;
            }
            if (e == EG_SAMPLE) {              /* sample, start, length, mode */
                i->kind = k == 0 ? PK_SAMPLE : k == 3 ? PK_NAMES : PK_PCT;
                i->hi = (uint8_t)(k == 0 ? smp_slots() - 1 : k == 3 ? NSM - 1 : 127);
                i->names = k == 3 ? SMODE_N : 0;
            }
            if (e == EG_ACID) {                /* wave (saw, square), accent, slide (ms), tune (cents) */
                i->kind = k == 0 ? PK_NAMES : k == 1 ? PK_PCT : PK_NUM;
                i->hi = (uint8_t)(k == 0 ? 1 : 127);
                i->names = k == 0 ? ACIDW_N : 0;
            }
            if (e == EG_TARTAN && (k == 0 || k == 2)) {   /* the chord, the rotation */
                i->hi = (uint8_t)(k ? 3 : TT_NCHORD - 1);
                i->kind = k ? PK_NUM : PK_NAMES;
                i->names = k ? 0 : TT_CHORD_N;
            }
            if (e == EG_LACE && k == 0) {      /* the material */
                i->hi = (uint8_t)(NLACE - 1);
                i->kind = PK_NAMES;
                i->names = LACE_N;
            }
            if (e == EG_MULTI) {               /* instrument, velocity (0: the note's), tune (cents), mod */
                i->kind = k == 0 ? PK_INST : k == 2 ? PK_CENT : k == 1 ? PK_NUM : PK_PCT;
                i->hi = (uint8_t)(k == 0 ? MS_NINST : 127);
                if (k == 2) {
                    i->lo = 14;                /* (+-50 cents) */
                    i->hi = 114;
                }
            }
            if (e == EG_TULLE) {               /* sample, position, spray, scan */
                i->kind = k == 0 ? PK_SAMPLE : k == 3 ? PK_NN : PK_PCT;
                i->hi = (uint8_t)(k == 0 ? smp_slots() - 1 : 127);
            }
            if (e == EG_SLICE) {               /* sample, slices (4 8 16 32 custom), pitch (+-24 st), gate */
                static const uint8_t KIND[4] = {PK_SAMPLE, PK_NAMES, PK_BIPST, PK_PCT};
                i->kind = KIND[k];
                i->lo = (uint8_t)(k == 2 ? 40 : 0);
                i->hi = (uint8_t)(k == 0 ? smp_slots() - 1 : k == 1 ? SL_NCOUNT - 1 : k == 2 ? 88 : 127);
                i->names = k == 1 ? SLICES_N : 0;
            }
        }
    }
    eknob_ready = 1;
}
/* the voice controls (LD_AMP): volume, pitch, pan, then the inserts' knobs with their effects' names ("delay time"; #61),
 * at fixed places (insert 1's three, insert 2's three) whatever the effects are (in .bss: the card build's .spare
 * is full) */
static char amp_nm[6][16];                       /* ("chorus feedback") */
static uint8_t amp_ef[6];                         /* the effect each was made of, + 1 (made again only when it changes) */
static const char *amp_names[9];
static tp_info_t amp_p;
static const tp_info_t *lparam_amp(const uint8_t *par, int e)
{
    if (e == EG_DRUMLINE || e == EG_MIDI)
        return &LFO_PARAM_AMP;
    for (int i = 0; i < 3; i++)
        amp_names[i] = nm_at(AMPP_N, i);
    for (int j = 0; j < 6; j++) {
        const int ef = par[j < 3 ? TP_S1TYPE : TP_ITYPE] % NEF;
        if (amp_ef[j] == ef + 1)
            continue;
        amp_ef[j] = (uint8_t)(ef + 1);
        const char *kn = ef ? efx_knob_name(ef, j % 3) : "-", *en = nm_at(EF_N, ef);
        char *o = amp_nm[j], kb[TXT_MAX], eb[TXT_MAX];
        int n = 0;
        if (!kn || txt0(kn) == '-')               /* (no effect, or no such knob: "-") */
            kn = "-", en = "";
        kn = txt(kn, kb), en = txt(en, eb);
        while (*en && n < 14)
            o[n++] = *en++;
        if (n)
            o[n++] = ' ';
        for (int c = 0; kn[c] && n < 15; c++)
            o[n++] = kn[c];
        o[n] = 0;
        amp_names[3 + j] = o;
    }
    amp_p = LFO_PARAM_AMP;
    amp_p.names = NAMES_RAM(1, amp_names);
    amp_p.hi = 8;
    return &amp_p;
}
/* a MIDI track's LFO control (TP_LX): its eight knobs by their CCs ("cc 74"), then the pitch bend */
static const tp_info_t MIDI_RUN = {NM(start), 0, 1, 0, PK_NAMES, MRUN_N};
/* a synth's: TP_LDEST read for its LD_FREE alone (its module is the target's: lfo_target_at) */
NAMES(LSTART_N, NLD, "per note", "per note", "per note", "per note", "free", "free", "free", "free");
static const tp_info_t LFO_START = {NM(start), 0, NLD - 1, LD_FILTER, PK_NAMES, LSTART_N};
static const char *mid_names[9];
static tp_info_t mid_p;
static const tp_info_t *lparam_midi(const uint8_t *par)
{
    for (int k = 0; k < 8; k++)
        mid_names[k] = TXT(NM_CC(par[midi_cc_par(k)] % NMIDI_CC));
    mid_names[8] = TXT(NM(bend));
    mid_p = LFO_PARAM_AMP;
    mid_p.names = NAMES_RAM(2, mid_names);
    mid_p.hi = 8;
    return &mid_p;
}
const char *const *const NAMES_OWN[] = {lpname, amp_names, mid_names};   /* (names.h NAMES_RAM) */
static const tp_info_t *lparam_of(int e)
{
    int n = 0, p;
    for (; n < 4; n++)
        lpname[n] = nm_at(EG_KNOB, e * 4 + n);
    while (n < 4 + LX_EXT && (p = lfo_ext(e, LD_SYNTH, n - 4)) != LD_NONE)
        lpname[n++] = TXT(tp_info(p, e)->name);
    lparam = LFO_PARAM_ENV;
    lparam.names = NAMES_RAM(0, lpname);
    lparam.hi = (uint8_t)(n - 1);
    return &lparam;
}

static const tp_info_t *dknob_of(int m, int k)   /* model m's knob k (0..7) */
{
    tp_info_t *i;
    if (k >= dm_knobs(m))                              /* (a model of three: no fourth; of seven: no eighth) */
        return &NONE_P;
    i = &dk_ring[dk_at++ & 15u];
    *i = k < 4 ? DRUMP[DP_K1 + k] : DRUMX_P;
    i->name = NAME_OF(k < 4 ? nm_at(DM_KNOB, m * 4 + k) : nm_at(DM_KNOB2, (m - DM_XKICK) * 4 + k - 4));
    i->def = k < 4 ? DM_DEFAULT[m][k] : DM_DEFAULT2[m][k - 4];
    if ((m == DM_SOPHIE || m == DM_CLANG) && k == 4) {   /* their MODEL: a list */
        i->kind = PK_NAMES;
        i->hi = (uint8_t)(m == DM_SOPHIE ? 6 : 3);
        i->names = m == DM_SOPHIE ? SPH_MODEL_N : CLANG_MODEL_N;
    }
    if ((m == DM_SOPHIE && k == 6) || (m == DM_CLANG && k == 5))   /* their SWEEP: about the middle */
        i->kind = PK_BIP;
    if (DM_IS909(m) && ((m == DM_909KICK && k == 6) || ((m == DM_909SNARE || m == DM_909TOM) && k == 5) ||
                        (m == DM_909RIM && k == 2) || (m >= DM_909CLAP && k == 3))) {   /* the 909s' shape */
        i->kind = PK_NAMES;
        i->hi = 6;
        i->names = DM9_SHAPE_N;
    }
    if (m == DM_909TOM && k == 3) {                  /* the 909 tom's size */
        i->kind = PK_NAMES;
        i->hi = 2;
        i->names = DM9_SIZE_N;
    }
    if (m == DM_SAMPLE) {                        /* the sample model: sample, pitch (+-24 semitones), start, reverse */
        static const uint8_t KIND[4] = {PK_SAMPLE, PK_BIPST, PK_PCT, PK_SWITCH};
        i->kind = KIND[k];
        i->lo = (uint8_t)(k == 1 ? 40 : 0);
        i->hi = (uint8_t)(k == 0 ? smp_slots() - 1 : k == 1 ? 88 : k == 3 ? 1 : 127);
    }
    return i;
}

#define NME_TARGET 23
/* the mod envelopes' values (synth.h ME_*): the target (0 off, then 1 + ME_TARGET's), the amp envelope's times */
static const tp_info_t ME_P[ME_N] = {{NM(target), 0, NME_TARGET, 0, PK_NUM, 0}, {NM(attack), 0, ENV_HI, 0, PK_MS, 0},
                                     {NM(decay), 0, ENV_HI, 64, PK_MS, 0}, {NM(sustain), 0, 127, 0, PK_PCT, 0},
                                     {NM(release), 0, ENV_HI, 64, PK_MS, 0}, {NM(amount), 0, 127, 64, PK_BIP, 0},
                                     {NM(loop), 0, 1, 0, PK_SWITCH, 0}};
const tp_info_t *tp_info(int p, int engine)
{
    if (!eknob_ready)
        eknob_init();
    if (p >= TP_E1 && p <= TP_E4) {
        if (engine < 0 || engine >= NENGINE)
            engine = EG_KNIT;
        return &eknob[engine][p - TP_E1];
    }
    if (engine == EG_MIDI && midi_cc_of(p) >= 0)
        return &MIDI_CC_P[midi_cc_of(p)];
    if (p >= TP_X1 && p <= TP_X4)                /* the engine's second page: knit's, rayon's, else none */
        return engine == EG_MIDI ? &MIDI_X_P[p - TP_X1] : engine == EG_RAYON ? &RAYON_X_P[p - TP_X1]
             : engine == EG_KNIT ? &KNIT_X_P[p - TP_X1] : engine == EG_SAMPLE ? &SAMPLE_X_P[p - TP_X1]
             : engine == EG_ACID ? &ACID_X_P[p - TP_X1] : engine == EG_TULLE ? &TULLE_X_P[p - TP_X1]
             : engine == EG_LACE ? &LACE_X_P[p - TP_X1]
             : engine == EG_TARTAN ? &TARTAN_X_P[p - TP_X1] : &NONE_P;
    if (engine == EG_ACID) {                     /* its 303's filter and envelope; no glide, one mode, one filter */
        if (p >= TP_CUT && p <= TP_KTRK)
            return &ACID_F_P[p - TP_CUT];
        if (p >= TP_A && p <= TP_R)
            return &ACID_E_P[p - TP_A];
        if (p == TP_VMODE || p == TP_FTYPE)
            return p == TP_VMODE ? &ACID_VM_P : &ACID_FT_P;
        if ((p >= TP_FA && p <= TP_FR) || p == TP_PORTA)
            return &NONE_P;
    }
    if (engine == EG_DRUMLINE) {
        if (p >= TP_A && p <= TP_R)
            return &DRUMENV[p - TP_A];
        if (p >= TP_CUT && p <= TP_KTRK)
            return &DRUMFLT[p - TP_CUT];
    }
    if (tp_is_dkey(p))
        return &DRUMP[(p - TP_DRUM0) % DP_N];
    if (tp_is_dknob2(p))
        return &DRUMX_P;
    if (p == TP_O2FINE || p == TP_O2WAVE || p == TP_O2SHAPE)   /* (their ranges on any engine, so a project's check
                                                  * keeps them; knit's Osc 2 page shows them) */
        return p == TP_O2FINE ? &O2FINE_P : p == TP_O2WAVE ? &O2WAVE_P : &O2SHAPE_P;
    if (p == TP_RUP)
        return &RUP_P;
    if (p >= TP_KSYNC && p <= TP_KSUB)            /* knit's Mod page (their ranges on any engine, as osc 2's); tulle's
                                                  * Grain page on a tulle track */
        return engine == EG_TULLE ? &TULLE_G_P[p - TP_KSYNC] : engine == EG_TARTAN ? &TARTAN_M_P[p - TP_KSYNC]
             : &KMOD_P[p - TP_KSYNC];
    if (p >= TP_ROPS && p <= TP_RFB)              /* rayon's Ops page (the same) */
        return &ROPS_P[p - TP_ROPS];
    if (p == TP_KANALOG)
        return &KANALOG_P;
    if (p == TP_HPF)
        return &HPF_P;
    if (p == TP_ITYPE)
        return &ITYPE_P;
    if (p == TP_S2MIX)
        return &SMIX_P;
    if (tp_is_dfe(p))
        return &DFE_P[(p - TP_DFE0) % DFE_N];
    if (p >= TP_ME0 && p < TP_DFE0)
        return &ME_P[(p - TP_ME0) % ME_N];
    if ((p >= TP_I1 && p <= TP_I3) || p >= TP_S1K3)   /* (a slot's knobs and extras as its effect names them:
                                                  * tp_info_par) */
        return &INS_ANY_P;
    if (p >= 0 && p < (int)(sizeof FIXED / sizeof FIXED[0]))
        return &FIXED[p];
    return &NONE_P;
}

/* the mod envelopes' targets (synth.h ME_TGT): the voice's continuous parameters, read once a chunk (voice_chunk);
 * not the volume (on a bus it is the bus's), the slots, the sends: one for all the track's notes */
static const int16_t ME_TARGET[] = {LD_PITCH, TP_E1, TP_E2, TP_E3, TP_E4, TP_X1, TP_X2, TP_X3, TP_X4, TP_O2FINE,
                                    TP_O2SHAPE, TP_KSYNC, TP_KSWEEP, TP_KCROSS, TP_KSUB, TP_RDEPTH, TP_RFB, TP_CUT,
                                    TP_RES, TP_FENV, TP_KTRK, TP_PAN, TP_HPF};
_Static_assert(sizeof ME_TARGET / sizeof ME_TARGET[0] == NME_TARGET, "ME_P's target range");
/* the LFO's control past a module's four knobs (TP_LX 4 on; #52): the synth module's, the mod envelopes' targets from
 * the engine's second page to rayon's feedback (ME_TARGET's TP_X1 .. TP_RFB), those the engine has (menv_target_ok), in
 * that order; the filter's, the low cut (the 303's fourth already). The n-th: its TP_*, LD_NONE past the last */
static int lfo_ext(int engine, int mod, int n)
{
    static const int16_t AX[5] = {TP_CTONE, TP_S1K3, TP_I1, TP_I2, TP_I3};   /* (voice: insert 1's knobs 2 and 3, insert
                                                  * 2's three, after insert 1's first: #61) */
    if (mod == LD_AMP)
        return engine != EG_DRUMLINE && engine != EG_MIDI && n >= 0 && n < 5 ? AX[n] : LD_NONE;
    if (mod == LD_FILTER)
        return n || engine == EG_ACID ? LD_NONE : TP_HPF;
    if (mod == LD_SYNTH)
        for (int i = 5; i <= 16; i++)
            if (menv_target_ok(engine, i) && !n--)
                return ME_TARGET[i];
    return LD_NONE;
}
_Static_assert(NME_TARGET > 16, "lfo_ext's stretch of ME_TARGET");
int menv_targets(void) { return NME_TARGET; }
int menv_target_par(int i) { return i >= 0 && i < NME_TARGET ? ME_TARGET[i] : LD_NONE; }
int menv_target_ok(int engine, int i)
{
    const int p = menv_target_par(i);
    const tp_info_t *in;
    if (engine < 0 || engine >= NENGINE || engine == EG_DRUMLINE || engine == EG_MIDI || p == LD_NONE)
        return 0;
    if (p == LD_PITCH)
        return 1;
    if ((p == TP_O2FINE || p == TP_O2SHAPE) && engine != EG_KNIT)   /* (pages the engine has: its reads) */
        return 0;
    if (p >= TP_KSYNC && p <= TP_KSUB && engine != EG_KNIT && engine != EG_TULLE && engine != EG_TARTAN)
        return 0;
    if (p >= TP_ROPS && p <= TP_RFB && engine != EG_RAYON)
        return 0;
    if (engine == EG_ACID && p != TP_PAN && p != TP_HPF) {   /* (the 303's pots: ACID_PAR) */
        int k = 0;
        while (k < NACIDP && ACID_PAR[k] != p)
            k++;
        if (k == NACIDP)
            return 0;
    }
    in = tp_info(p, engine);
    return !NM_IS_NONE(in->name) && in->kind != PK_NAMES && in->kind != PK_SWITCH && in->hi - in->lo >= 16;
}

int tp_auto_hi(int p, int engine)
{
    return p == TP_E2 && engine == EG_SLICE ? SL_CUSTOM - 1 : tp_info(p, engine)->hi;
}

/* the LFO's controls in module mod (LD_*): names[0..hi] */
static const tp_info_t *lparam_mod(const uint8_t *par, int engine, int mod)
{
    switch (mod) {
    case LD_SYNTH: return lparam_of(engine < NENGINE ? engine : EG_KNIT);
    case LD_ENV: return engine == EG_ACID ? &LFO_PARAM_ACIDE : &LFO_PARAM_ENV;
    case LD_FILTER: return engine == EG_ACID ? &LFO_PARAM_ACID : &LFO_PARAM_FLT;
    default: return lparam_amp(par, engine);
    }
}
/* the wave's and the drift's target as one list (LFO's KNOB 4, its SEL list): pitch, volume and pan, the engine's knobs,
 * the filter's, the envelope's, the inserts'; a MIDI track's its knobs and the bend */
const char *lfo_target_at(const uint8_t *par, int i, int *mod, int *lx)
{
    static const uint8_t R[6][3] = {{LD_AMP, 1, 1}, {LD_AMP, 0, 1}, {LD_AMP, 2, 1}, {LD_SYNTH, 0, 4 + LX_EXT},
                                    {LD_FILTER, 0, 5}, {LD_ENV, 0, 4}};
    const int engine = par[TP_ENGINE];
    const tp_info_t *in;
    const char *nm;
    int r = 0;
    if (!eknob_ready)
        eknob_init();
    if (engine == EG_MIDI) {
        *mod = 0, *lx = i;
        return i < 9 ? nm_at(lparam_midi(par)->names, i) : 0;
    }
    while (r < 6 && i >= R[r][2])
        i -= R[r++][2];
    *mod = r < 6 ? R[r][0] : LD_AMP;                 /* (past them: the inserts') */
    *lx = (r < 6 ? R[r][1] : 3) + i;
    in = lparam_mod(par, engine, *mod);
    if (*lx > in->hi)
        return 0;
    nm = nm_at(in->names, *lx);
    return txt0(nm) == '-' ? 0 : nm;              /* ("-": no such knob, or no effect in the insert) */
}
_Static_assert(3 + 4 + LX_EXT + 5 + 4 + 6 == NLFO_TARGET, "lfo_target_at's places");

const tp_info_t *tp_player_info(int p, int player)
{
    if (p == TP_RUP)                             /* (the random player's second octave knob, the arp's hits) */
        return player == PL_RAND ? &RUP_P : player == PL_ARP ? &HITS_P : &NONE_P;
    if (player == PL_ARP)
        return &FIXED[p];
    if (player == PL_STRUM && p <= TP_P4)
        return &STRUM_P[p - TP_P1];
    if (player == PL_RAND)
        return &RAND_P[p - TP_P1];
    if (player == PL_ECHO)
        return &ECHO_P[p - TP_P1];
    if (player == PL_HARM && p <= TP_P4)
        return &HARM_P[p - TP_P1];
    return &NONE_P;
}

/* For Wave and Drift, the target's range and names are supplied by its module. */
static const tp_info_t *lfo_info(int p, int engine, int type)
{
    if ((unsigned)type >= NLT)
        type = LT_OFF;
    switch (p) {
    case TP_LSPEED: return type == LT_OFF ? &NONE_P : type == LT_PUMP ? &LFO_SPEED_DUCK : &FIXED[p];
    case TP_LAMT: return &LFO_AMT[type];
    case TP_LDEST:
        if (tp_lfo_aims(type))
            return engine == EG_MIDI ? &MIDI_RUN : &LFO_START;
        return type == LT_WOBBLE ? &LFO_DEST_TREM : type == LT_PUMP ? &LFO_DEST_DUCK : &NONE_P;
    case TP_LX:
        return tp_lfo_aims(type) ? &LFO_PARAM_ENV
             : type == LT_WOBBLE ? &LFO_X_TREM : type == LT_PUMP ? &LFO_X_DUCK : &NONE_P;
    case TP_LX2:
        return type == LT_WAVE ? &FIXED[p] : type == LT_WOBBLE ? &LFO_X2_TREM : type == LT_DRIFT ? &LFO_X2_RAND : &NONE_P;
    default: return &NONE_P;
    }
}

int tp_lfo_same_control(int p, int engine, int type, int other)
{
    const tp_info_t *in = lfo_info(p, engine, type);
    return !NM_IS_NONE(in->name) && in == lfo_info(p, engine, other);
}

int tp_lfo_base(const uint8_t *par, int p, int type)
{
    const int old = par[TP_LTYPE], v = par[p], engine = par[TP_ENGINE];
    if (old == type || (p == TP_LX && tp_lfo_aims(old) && tp_lfo_aims(type)))
        return v;
    if (p == TP_LX2 && ((old == LT_WAVE && type == LT_WOBBLE) || (old == LT_WOBBLE && type == LT_WAVE))) {
        /* the shape of the same name (VSHAPE_N, TSHAPE_N list them in different orders); none: sine (#201) */
        static const uint8_t TO_WOBBLE[5] = {3, 0, 0, 1, 0}, TO_WAVE[5] = {1, 3, 1, 0, 1};
        return (old == LT_WAVE ? TO_WOBBLE : TO_WAVE)[v < 5 ? v : 4];   /* (4: sine) */
    }
    const tp_info_t *from = lfo_info(p, engine, old), *to = lfo_info(p, engine, type);
#if __has_include("names_at.h")
    const int same = from->name == to->name;
#else
    const int same = strcmp(from->name, to->name) == 0;
#endif
    return same && v >= to->lo && v <= to->hi ? v : to->def;
}

const tp_info_t *tp_info_par(int p, const uint8_t *par)
{
    int engine = par[TP_ENGINE], lt = par[TP_LTYPE];
    if (!eknob_ready)
        eknob_init();
    if (tp_is_player_control(p))
        return tp_player_info(p, par[TP_PLAYER]);
    if (p == TP_E1 && engine == EG_JACQUARD)    /* (the table: the built-ins and the bank's wavetables) */
        eknob[EG_JACQUARD][0].hi = (int16_t)(WT_NTABLE - 1 + smp_wt_count());
    if ((p >= TP_CAMT && p <= TP_CTONE) || (p >= TP_I1 && p <= TP_I3) || p >= TP_S1K3) {   /* a slot's knobs and
                                                  * extras, as its effect names them */
        int j, q = tp_slot_of(p, &j);
        if (q >= 0)
            return slot_info(par, q, j);
    }
    if (p == TP_O2SHAPE && !o2w_shaped(par[TP_O2WAVE]))   /* (osc 2's shape: its saw, square and pulse only) */
        return &NONE_P;
    if (tp_is_dkey(p)) {
        int s = (p - TP_DRUM0) / DP_N, k = (p - TP_DRUM0) % DP_N;
        if (k >= DP_K1 && k <= DP_K4)
            return dknob_of(par[TP_DRUM(s, DP_MODEL)] % NDM, k - DP_K1);
        return &DRUMP[k];
    }
    if (tp_is_dknob2(p)) {                       /* knob 5..8: the key's model's, or none */
        int s = (p - TP_DRUMX0) / DPX_N, j = (p - TP_DRUMX0) % DPX_N;
        return dknob_of(par[TP_DRUM(s, DP_MODEL)] % NDM, 4 + j);
    }
    if (engine == EG_MIDI && midi_knob(p) >= 0) {   /* a knob named by its CC: "cc 74" */
        tp_info_t *i = &dk_ring[dk_at++ & 15u];
        *i = *tp_info(p, engine);
        i->name = NM_CC(par[midi_cc_par(midi_knob(p))] % NMIDI_CC);
        return i;
    }
    if (p == TP_LX && tp_lfo_aims(lt))
        return engine == EG_MIDI ? lparam_midi(par) : lparam_mod(par, engine, par[TP_LDEST] & 3);
    if (p >= TP_LSPEED && p <= TP_LX2)
        return lfo_info(p, engine, lt);
    return tp_info(p, engine);
}

/* number formatting without printf (the firmware's libc is small) */
static char *put_s(char *b, const char *s)
{
    char t[TXT_MAX];
    s = txt(s, t);
    while (*s)
        *b++ = *s++;
    *b = 0;
    return b;
}
static char *put_i(char *b, int v)
{
    char tmp[12];
    int n = 0;
    if (v < 0) {
        *b++ = '-';
        v = -v;
    }
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *b++ = tmp[--n];
    *b = 0;
    return b;
}
static char *put_f1(char *b, float x)           /* one decimal */
{
    int t = (int)(x * 10.0f + 0.5f);
    b = put_i(b, t / 10);
    *b++ = '.';
    return put_i(b, t % 10);
}
static void put_decimal(char *b, int v, int scale)    /* nonnegative fixed point, without trailing zeros */
{
    char *e = put_i(b, v / scale);
    int frac = v % scale;
    if (frac) {
        *e++ = '.';
        for (scale /= 10; frac; scale /= 10) {
            *e++ = (char)('0' + frac / scale);
            frac %= scale;
        }
        *e = 0;
    }
}

static void ms_text(float secs, char *num, char *unit)
{
    if (secs < 1.0f) {
        const float ms = secs * 1000.0f;
        const int scale = ms < 2.0f ? 100 : ms < 20.0f ? 10 : 1;
        put_decimal(num, (int)(ms * (float)scale + 0.5f), scale);
        put_s(unit, T(ms));
    } else {
        put_f1(num, secs);
        put_s(unit, "s");
    }
}
static void hz_text(float hz, char *num, char *unit)
{
    if (hz < 1000.0f) {
        put_i(num, (int)(hz + 0.5f));
        put_s(unit, T(Hz));
    } else {
        put_f1(num, hz * 0.001f);
        put_s(unit, T(kHz));
    }
}

static char *put_signed(char *p, int d)
{
    if (d > 0)
        *p++ = '+';
    return put_i(p, d);
}
static void tp_text_i(const tp_info_t *i, int p, int v, int engine, char *num, char *unit)
{
    unit[0] = 0;
    if (p == TP_X2 && engine == EG_SAMPLE && v == 0) {   /* (the loop's length: the sample's own, or the rest) */
        put_s(num, T(auto));
        return;
    }
    if (p == TP_PORTA && v == 0 && engine != EG_ACID) {
        put_s(num, T(off));
        return;
    }
    if (p == TP_E2 && engine == EG_MULTI && v == 0) {   /* (the velocity: the note's own) */
        put_s(num, T(note));
        return;
    }
    if (engine == EG_ACID && (p == TP_CUT || p == TP_KTRK || (p >= TP_A && p <= TP_R) || p == TP_E3 || p == TP_E4)) {
        float n = (float)(v > 127 ? 127 : v) * (1.0f / 127.0f), ms;   /* (bass303.c's ranges) */
        if (p == TP_CUT || p == TP_KTRK) {
            hz_text(p == TP_CUT ? bass303_cutoff_hz(v > 127 ? 127 : v) : 350.0f * fm_exp2f(-n * 1.807354922f), num, unit);
            return;
        }
        if (p == TP_E4) {                        /* the tuning (A4 400 .. 479 Hz) in cents */
            int c = (int)(1200.0f * fm_log2f((440.0f + (float)(v - 64) * 0.625f) * (1.0f / 440.0f)) + (v >= 64 ? 0.5f : -0.5f));
            put_signed(num, c);
            put_s(unit, T(ct));
            return;
        }
        ms = p == TP_A ? 0.3f * fm_exp2f(n * 13.28771238f) : p == TP_D ? 200.0f * fm_exp2f(n * 3.321928095f)
           : p == TP_E3 ? 2.0f + 358.0f * n : 30.0f + 2970.0f * n;
        ms_text(0.001f * ms, num, unit);
        return;
    }
    if (p == TP_RRATIO) {                        /* rayon's op 3: "3.5:1" */
        float q = RO_RATIO[v < 0 ? 0 : v >= RO_NRATIO ? RO_NRATIO - 1 : v];
        int h = (int)(q * 100.0f + 0.5f);
        char *e;
        if (h % 100 == 0)
            e = put_i(num, h / 100);
        else if (h % 10 == 0)
            e = put_f1(num, q);
        else {                                   /* (two decimals: 1.41, 2.76) */
            e = put_s(put_i(num, h / 100), ".");
            *e++ = (char)('0' + h / 10 % 10);
            *e++ = (char)('0' + h % 10);
        }
        put_s(e, ":1");
        return;
    }
    if (p == TP_E2 && engine == EG_RAYON) {       /* the ratio: "1:1 +12c" in the detuned stretch, else "3.5:1" */
        float r = (float)(v > 127 ? 127 : v) * (100.0f / 127.0f);
        if (r <= 50.0f) {
            char *e = put_s(num, "1:1");
            if (r * 0.6f >= 0.5f)
                put_s(put_i(put_s(e, "+"), (int)(r * 0.6f + 0.5f)), "c");
        } else {
            int k = (int)((r - 51.0f) * (15.99f / 49.0f));
            float q = RAYON_RATIO[k < 0 ? 0 : k > 15 ? 15 : k];
            put_s((float)(int)q == q ? put_i(num, (int)q) : put_f1(num, q), ":1");
        }
        return;
    }
    switch (i->kind) {
    case PK_PCT:
        put_i(num, (v * 100 + 63) / 127);
        put_s(unit, "%");
        break;
    case PK_BIP:
        put_signed(num, v - 64);
        break;
    case PK_NAMES:
        if (i->names && v >= i->lo && v <= i->hi)
            put_s(num, nm_at(i->names, v - i->lo));
        else
            put_i(num, v);
        break;
    case PK_SEMI:
        put_i(num, v);
        put_s(unit, T(st));
        break;
    case PK_SWITCH: put_s(num, v ? T(on) : T(off)); break;
    case PK_MS: ms_text(env_seconds((float)v * (1.0f / 127.0f)), num, unit); break;
    case PK_HZ_SYNC:
        if (v < LS_SYNC_N) {
            put_s(num, nm_at(SYNC_N, v));
        } else {
            const float hz = lfo_hz(v, 120.0f);
            if (hz < 9.995f) {                   /* (hundredths below 10 Hz, so a click of the knob shows: #154) */
                const int c = (int)(hz * 100.0f + 0.5f);
                char *e = put_s(put_i(num, c / 100), ".");
                *e++ = (char)('0' + c / 10 % 10);
                put_i(e, c % 10);
            } else
                put_f1(num, hz);
            put_s(unit, T(Hz));
        }
        break;
    case PK_NN: {                                /* two digits, 00..99 */
        int d = (v * 100 + 64) / 128;
        num[0] = (char)('0' + d / 10);
        num[1] = (char)('0' + d % 10);
        num[2] = 0;
        break;
    }
    case PK_HZ: hz_text(50.0f * fm_exp2f((float)v * (8.64385619f / 127.0f)), num, unit); break;
    case PK_LOWCUT:
        if (v == 0)
            put_s(num, T(off));
        else
            hz_text(20.0f * fm_exp2f((float)v * (6.64f / 127.0f)), num, unit);
        break;
    case PK_FADE:
        if (v == 64) {
            put_s(num, T(off));
        } else if (v < 64) {
            put_i(put_s(num, "in "), (64 - v) * 100 / 64);
            put_s(unit, "%");
        } else {
            put_i(put_s(num, "out "), (v - 64) * 100 / 63);
            put_s(unit, "%");
        }
        break;
    case PK_DB:                                  /* -30 .. +20 dB, 76 = 0 */
        put_signed(num, ((v - 76) * 50 + (v >= 76 ? 63 : -63)) / 127);
        put_s(unit, T(dB));
        break;
    case PK_FADER: {                             /* tp_level_gain in dB: 60 log10(v / 100), tenths below 10 */
        int d;
        if (v <= 0) {
            put_s(num, T(off));
            break;
        }
        d = (int)(fm_log2f((float)v * 0.01f) * 180.617997f + (v >= 100 ? 0.5f : -0.5f));   /* tenths */
        if (d > 0)
            *num++ = '+';
        else if (d < 0)
            *num++ = '-';
        d = d < 0 ? -d : d;
        num = put_i(num, d >= 100 ? (d + 5) / 10 : d / 10);
        if (d < 100 && d % 10) {
            *num++ = '.';
            put_i(num, d % 10);
        }
        put_s(unit, T(dB));
        break;
    }
    case PK_SAMPLE: put_s(num, smp_name(v)); break;
#if FM1B_SD
    case PK_INST: put_s(num, ms_inst_name(v)); break;
#else
    case PK_INST: put_s(num, "-"); break;
#endif
    case PK_BIPST: case PK_CENT:
        put_signed(num, v - 64);
        put_s(unit, i->kind == PK_CENT ? T(ct) : T(st));
        break;
    case PK_DMS: case PK_DECAY:
        if (i->kind == PK_DECAY && v >= 127)
            put_s(num, T(off));
        else if (v <= 0 && i->kind == PK_DMS) {
            put_s(num, "0");
            put_s(unit, T(ms));
        } else
            ms_text(env_seconds((float)v * (1.0f / 127.0f)), num, unit);
        break;
    case PK_LAGMS:
        put_decimal(num, (v * 600 + 63) / 127, 10);
        put_s(unit, T(ms));
        break;
    default: put_i(num, v); break;
    }
}
void tp_text(int p, int v, int engine, char *num, char *unit) { tp_text_i(tp_info(p, engine), p, v, engine, num, unit); }
void tp_text_par(int p, int v, const uint8_t *par, char *num, char *unit)
{
    int j = -1, q = tp_slot_of(p, &j), ef = q >= 0 ? par[TP_SLOT[q][SL_EF]] : EF_OFF, hi = tp_info_par(p, par)->hi;
    v = v > (hi > 127 ? hi : 127) ? (hi > 127 ? hi : 127) : v;   /* (the envelopes' times past 127: ENV_HI) */
    if ((j == SL_K1 || j == SL_K2) && efx_is_char(ef)) {   /* a low-pass, the tilt's pivot, the sampler's rate: Hz */
        float hz = efx_char_hz(ef, j == SL_K2, (float)v * (1.0f / 127.0f));
        if (hz > 0.0f) {
            hz_text(hz, num, unit);
            return;
        }
        if (j == SL_K2 && ef == EF_RING) {       /* the ratio */
            put_s(num, nm_at(RING_N, v * 16 / 128));
            unit[0] = 0;
            return;
        }
    }
    if (q >= 0 && ((j == SL_K1 && ef == EF_DELAY) || (j == SL_K2 && ef == EF_GATE))) {   /* a division of the tempo: 1/8, 1/8T, 1/8D */
        int d = fx_delay_div(v);
        char *e = put_i(put_s(num, "1/"), FX_DL_NOTE[d]);
        if (FX_DL_MARK[d])
            *e++ = FX_DL_MARK[d], *e = 0;
        unit[0] = 0;
        return;
    }
    if (p == TP_E1 && par[TP_ENGINE] == EG_JACQUARD && v >= WT_NTABLE) {   /* a user wavetable: "U3 Resonant" */
        const char *nm = 0;
        char *e = put_i(put_s(num, "U"), v - WT_NTABLE + 1);
        if (smp_wt(v - WT_NTABLE, 0, &nm) && nm && nm[0])
            put_s(put_s(e, " "), nm);
        unit[0] = 0;
        return;
    }
    if (p == TP_RUP && !v && par[TP_PLAYER] == PL_ARP) {   /* no hits: every step plays */
        unit[0] = 0;
        put_s(num, T(off));
        return;
    }
    if (tp_is_dfe(p) && (p - TP_DFE0) % DFE_N == DFE_D && v >= 127) {
        unit[0] = 0;
        put_s(num, "as amp");
        return;
    }
    if (p >= TP_ME0 && p < TP_DFE0 && (p - TP_ME0) % ME_N == ME_TGT) {   /* a mod envelope's target: its name ("-": not this
                                                  * engine's) */
        const int t = menv_target_par(v - 1), e = par[TP_ENGINE];
        const char *nm = !v ? T(off) : !menv_target_ok(e, v - 1) ? "-" : t == LD_PITCH ? T(pitch) : TXT(tp_info_par(t, par)->name);
        if (v && txt0(nm) == '-' && menv_target_ok(e, v - 1))   /* a knob idle for now (knit's osc 2 shape on "same"):
                                                  * still its name */
            nm = TXT(tp_info(t, e)->name);
        if (e == EG_ACID && t == TP_HPF)         /* (acid's Filter has its own "low cut", the 303's) */
            nm = "out low cut";
        unit[0] = 0;
        put_s(num, nm);
        return;
    }
    tp_text_i(tp_info_par(p, par), p, v, par[TP_ENGINE], num, unit);
}

void sound_default(uint8_t *par, int engine)
{
    int p, k;
    if (engine < 0 || engine >= NENGINE)
        engine = EG_KNIT;
    for (p = 0; p < TP_DRUM0; p++)
        par[p] = tp_info(p, engine)->def;
    par[TP_ENGINE] = (uint8_t)engine;
    for (k = 0; k < DL_NSOUND; k++) {
        for (p = 0; p < DP_N; p++)
            par[TP_DRUM(k, p)] = DL_DEFAULT_KIT[k][p];
        for (p = 0; p < DPX_N; p++)               /* knobs 5..8: the key's model's (0 for a model with four) */
            par[TP_DRUMX(k, p)] = DM_DEFAULT2[DL_DEFAULT_KIT[k][DP_MODEL] % NDM][p];
    }
    if (engine == EG_DRUMLINE)
        par[TP_FTYPE] = FT_DYNAMIC;
    if (engine == EG_SLICE)                      /* each slice cuts the last, as in the break (poly piled them up:
                                                  * the user, 2026-12-04) */
        par[TP_VMODE] = VM_MONO;
    par[TP_O2FINE] = 64;
    par[TP_RUP] = 0;
    par[TP_O2WAVE] = O2W_SAME;
    par[TP_O2SHAPE] = 0;
    par[TP_KSYNC] = par[TP_KSWEEP] = par[TP_KCROSS] = par[TP_KSUB] = 0;
    par[TP_ROPS] = RO_OFF;
    par[TP_RRATIO] = 1;
    par[TP_RDEPTH] = par[TP_RFB] = 0;
    par[TP_KANALOG] = 0;
    par[TP_ITYPE] = par[TP_I1] = par[TP_I2] = par[TP_I3] = 0;   /* (slot 2 off) */
    par[TP_HPF] = 0;                             /* (no low cut) */
    par[TP_S1K3] = 0;
    par[TP_S2MIX] = 127;
    for (k = 0; k < 4; k++)
        par[TP_S1X1 + k] = par[TP_S2X1 + k] = 0;
    menv_defaults(par);
    dfe_defaults(par);
}
void dfe_defaults(uint8_t *par)
{
    for (int k = 0; k < DL_NSOUND; k++)
        par[TP_DFE(k, DFE_A)] = 0, par[TP_DFE(k, DFE_D)] = 127;
}
void menv_defaults(uint8_t *par)                 /* the mod envelopes off, at their defaults */
{
    for (int p = TP_ME0; p < TP_DFE0; p++)
        par[p] = (uint8_t)menv_def(p - TP_ME0);
}
int menv_def(int f) { return ME_P[f % ME_N].def; }

/* -------------------------------------------------------------- presets --- */
/* the factory presets: recipes in tools/presets/ (tools/presets/lib.py says how one is written), made into this
 * table by tools/gen_presets.py (app/fm1.toml gen; the host tests run it). Each engine's first preset is its sound in
 * a new project (and what choosing the engine loads) */
#include "presets.h"
const int NPRESETS = NPRESETS_N;
const char *preset_nm(int k) { return nm_at(PRESET_NAME, k); }

const uint16_t PS_X[PS_N - NTP_SOUND] = {TP_O2FINE, TP_O2WAVE, TP_O2SHAPE, TP_KSYNC, TP_KSWEEP, TP_KCROSS, TP_KSUB,
                                         TP_ROPS, TP_RRATIO, TP_RDEPTH, TP_RFB, TP_KANALOG, TP_ITYPE, TP_I1, TP_I2,
                                         TP_I3, TP_HPF, TP_S1K3, TP_S1X1, TP_S1X2, TP_S1X3, TP_S1X4, TP_S2MIX,
                                         TP_S2X1, TP_S2X2, TP_S2X3, TP_S2X4, TP_ME0, TP_ME0 + 1, TP_ME0 + 2,
                                         TP_ME0 + 3, TP_ME0 + 4, TP_ME0 + 5, TP_ME0 + 6, TP_ME0 + 7, TP_ME0 + 8,
                                         TP_ME0 + 9, TP_ME0 + 10, TP_ME0 + 11, TP_ME0 + 12, TP_ME0 + 13};
int huf_get(const uint8_t *buf, uint32_t *pos, const uint8_t *tab)
{
    const uint8_t *syms = tab + 1 + tab[0];
    int code = 0, first = 0, idx = 0;
    for (int len = 1; len <= tab[0]; len++) {
        int c = tab[len];
        uint32_t p = *pos;
        *pos = p + 1;
        code = (code << 1) | ((buf[p >> 3] >> (p & 7)) & 1);
        if (code - first < c)
            return syms[idx + code - first];
        idx += c;
        first = (first + c) << 1;
    }
    return 0;
}
static void ps_delta(uint32_t *pos, uint8_t *dst)
{
    int i = -1, g;
    while ((g = huf_get(PRESET_BITS, pos, PS_GAP_TAB)) < PS_N) {
        int v = huf_get(PRESET_BITS, pos, PS_VAL_TAB);
        i += g + 1;
        if (dst)
            dst[i] = (uint8_t)v;
    }
}
int preset_eng(int k)
{
    for (int e = 0; e < NENGINE; e++) {
        if (k < PRESET_ENG_N[e])
            return e;
        k -= PRESET_ENG_N[e];
    }
    return 0;
}
int preset_role(int k)
{
    return (unsigned)k < (unsigned)NPRESETS_N ? (PRESET_ROLE[k >> 1] >> ((k & 1) << 2) & 15) : 0;
}
void preset_sound(uint8_t *par, int k)
{
    uint8_t t[PS_N] = {0};
    uint32_t pos = 0;
    int e = 0, skip = 0;
    if ((unsigned)k >= (unsigned)NPRESETS_N)
        return;
    for (; e < NENGINE && k >= PRESET_ENG_N[e]; e++) {
        if (PRESET_ENG_N[e])
            skip += 1 + PRESET_ENG_N[e];
        k -= PRESET_ENG_N[e];
    }
    ps_delta(&pos, t);                           /* global base */
    while (skip--)
        ps_delta(&pos, 0);
    ps_delta(&pos, t);                           /* engine template */
    while (k--)
        ps_delta(&pos, 0);
    ps_delta(&pos, t);                           /* preset k */
    for (int i = 0; i < PS_N; i++)
        par[i < NTP_SOUND ? i : PS_X[i - NTP_SOUND]] = t[i];
}
int preset_first(int engine)
{
    if (engine < 0 || engine >= NENGINE || !PRESET_ENG_N[engine])
        return -1;
    int first = 0;
    for (int e = 0; e < engine; e++)
        first += PRESET_ENG_N[e];
    return first;
}
