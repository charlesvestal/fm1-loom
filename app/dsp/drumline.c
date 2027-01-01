/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 drumline (drumline.h): the kit engine's eleven drum models on NDVOICE voices, each key through
 * its own envelope and filter.
 *
 * Ten models are analytic: a few oscillators, a noise source and a filter or two, shaped by exponential
 * envelopes (env *= k a sample): no tables, so they cost nothing in flash and a voice stays well under 80
 * instructions a sample. The eleventh, sample, plays a sample of the bank (dsp/sample.h: IMA ADPCM read in
 * place, a block of 65 decoded into the voice's cache at a time). The kick, snare, hat, clap, conga and tom are
 * simple models after the analogue instruments: the kick's pitch drop and click, the snare's two detuned sines
 * over band-passed noise, the hat's six square waves (at the 808's published oscillator frequencies) through
 * high-passes, the clap's four bursts; the shaker, tambourine, string (Karplus-Strong) and fm the same.
 *
 * Each key of the kit is a model instance: par[TP_DRUM(key, DP_MODEL)] picks the model, DP_K1..K4
 * are the model's own four knobs (drumline.h DM_KNOB, read at the hit), DP_RANDOM varies those four
 * a little differently every hit, DP_PAN and DP_VOLUME (-30..+20 dB) place it, DP_MODE says how it
 * plays (one-shot, gated, loop, choke groups). Then the key's own stage, after the model: its filter (a
 * TPT state-variable section, 12 dB: low-pass, high-pass or band-pass; DP_CUT, DP_RES, the envelope's
 * reach DP_FENV), its drive (a tanh shape, the level made up at a typical drum peak) and its envelope
 * (DP_ATTACK a linear rise, DP_HOLD, DP_DECAY an exponential fall to -60 dB, off at 127: the model's own
 * length; DP_LAG a delay), the envelope as a function of the time since the hit, evaluated once a
 * sub-block (32 samples) and ramped between: a key left neutral costs nothing. The track's
 * par[TP_A..TP_R] are the kit's envelope, lag / attack / random / length: a delay before every hit, a
 * fade-in, a track-wide randomisation (the kick's pitch excepted) and a scale on every model's length.
 *
 * Levels: a balanced gain per key: every model is trimmed (SPEC[].trim) so that its defaults at
 * velocity 127 and volume 0 dB peak between -12 and -6 dBFS, the kick and snare on top (-6), the hats
 * and the shaker under them. The key's DP_VOLUME, DP_PAN and the hit's velocity are applied here;
 * the track's TP_SEND1/2/T scale the three send buffers (mono, pre track fader; through the dynamic filter as the pair,
 * since 2026-11-26). The track's TP_LEVEL and TP_PAN (and the punch-in mute) belong to the
 * engine layer, which applies them to all five buffers after drumline_render. Pan, volume and the
 * sends are re-read every SY_CHUNK samples and ramped across the chunk, so a knob turn is heard
 * without zipper noise. The dynamic filter (drumline_filter, FT_DYNAMIC) runs on the summed dry
 * output of the track and its two sends: a 12 dB low cut and hi cut, a one-knob compressor (keyed by the pair) and a
 * tanh-shaped drive.
 *
 * Threads: drumline_hit / release / choke / filter and drumline_render run in one context (the
 * audio interrupt: the engine queues the keys' hits and the page's knobs). par[] is written by the
 * main loop a byte at a time. */
#include "drumline.h"
#include "synth.h"
#include "fastmath.h"
#include "digisophie.h"
#include "d909.h"

#define SR SY_SR
#define CR SY_CHUNK                   /* pan / volume / sends re-read this often */
#define SUB 32                        /* a voice renders this many at once into a 128 B stack buffer */
#define RESO_LEN 512                  /* a string's delay line, int16: 86 Hz at the longest */
#define NRESO 2                       /* strings: string sounds past two steal the older's line */
_Static_assert((RESO_LEN & (RESO_LEN - 1)) == 0, "a string's line wraps by a mask");

NAMES(DM_NAME, NDM, "kick", "snare", "hat", "clap", "shaker", "tambourine", "string",
                    "conga", "tom", "fm", "sample", "x kick", "x snare", "x hat", "x clap", "x tom",
                    "x rim", "x fm", "x noise", "clang", "sophie", "909 kick", "909 snare", "909 tom",
                    "909 rim", "909 clap", "909 hat", "909 open", "909 ride", "909 crash");
/* each model's knobs 1..4 (a model of three: no fourth, "").
 * 9W9's pots (d909.h): the kick's sweep is its Tune (the drop's time), the snare's tone its wires' decay */
NAMES(DM_KNOB, NDM * 4,
    /* DM_KICK */ "pitch", "length", "punch", "tone",      /* DM_SNARE */ "pitch", "length", "wires", "punch",
    /* DM_HIHAT */ "pitch", "length", "metal", "focus",    /* DM_CLAP */ "tone", "length", "spread", "tail",
    /* DM_SHAKER */ "color", "length", "swell", "return",  /* DM_TAMB */ "tone", "length", "jingle", "hiss",
    /* DM_RESO */ "pitch", "length", "bright", "pluck",    /* DM_CONGA */ "pitch", "length", "slide", "drive",
    /* DM_TOM */ "pitch", "length", "sweep", "rate",       /* DM_FM */ "pitch", "length", "mod", "feedback",
    /* DM_SAMPLE */ "sample", "pitch", "start", "reverse", /* DM_XKICK */ "pitch", "length", "tone", "sweep",
    /* DM_XSNARE */ "pitch", "length", "tone", "snap",     /* DM_XHAT */ "pitch", "length", "tone", "reso",
    /* DM_XCLAP */ "tone", "length", "drive", "",          /* DM_XTOM */ "pitch", "length", "tone", "sweep",
    /* DM_XRIM */ "pitch", "length", "tone", "sweep",      /* DM_XFM */ "pitch", "length", "ratio", "mod decay",
    /* DM_XNOISE */ "tone", "length", "drive", "",         /* DM_CLANG */ "pitch", "length", "color", "metal",
    /* DM_SOPHIE */ "pitch", "length", "color", "metal",   /* DM_909KICK */ "pitch", "decay", "attack", "sweep",
    /* DM_909SNARE */ "pitch", "decay", "snappy", "tone",  /* DM_909TOM */ "pitch", "decay", "attack", "size",
    /* DM_909RIM */ "pitch", "drive", "shape", "",         /* DM_909CLAP */ "tone", "tail", "drive", "shape",
    /* DM_909CH */ "pitch", "decay", "drive", "shape",     /* DM_909OH */ "pitch", "decay", "drive", "shape",
    /* DM_909RIDE */ "pitch", "decay", "drive", "shape",   /* DM_909CRASH */ "pitch", "decay", "drive", "shape");
/* knobs 5..8, of the models from DM_XKICK to DM_909TOM (the rest have four at most) */
NAMES(DM_KNOB2, DM_KNOB2_N * 4,
    /* DM_XKICK */ "click", "harmonics", "drive", "",    /* DM_XSNARE */ "wire", "body", "drive", "",
    /* DM_XHAT */ "noise", "metal", "drive", "",         /* DM_XCLAP */ "", "", "", "",
    /* DM_XTOM */ "noise", "fm", "drive", "",            /* DM_XRIM */ "noise", "drive", "", "",
    /* DM_XFM */ "click", "index", "drive", "",          /* DM_XNOISE */ "", "", "", "",
    /* DM_CLANG */ "model", "sweep", "feedback", "fold", /* DM_SOPHIE */ "model", "feedback", "sweep", "crush",
    /* DM_909KICK */ "depth", "drive", "shape", "",      /* DM_909SNARE */ "drive", "shape", "", "",
    /* DM_909TOM */ "drive", "shape", "", "");
NAMES(SPH_MODEL_N, 7, "fuse", "stack", "split", "shard", "pipe", "boom", "kick");
NAMES(CLANG_MODEL_N, 4, "fuse", "boom", "pipe", "shard");
NAMES(DM9_SHAPE_N, 7, "diode", "clip", "sat", "fuzz", "pdist", "fold", "crush");   /* (9W9's dists) */
NAMES(DM9_SIZE_N, 3, "low", "mid", "high");
const uint8_t DM_NKNOB[] = {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 7, 7, 7, 3, 7, 6, 7, 3, 8, 8, 7, 6, 6, 3, 4, 4, 4, 4, 4};
_Static_assert(sizeof DM_NKNOB == NDM, "a knob count for each model");
/* the kit tuned to C (the pitch knobs, from start()'s mappings; measured by tests/host/drumline_test.c):
 *   kick   82: 16 Hz x 2^(82/127 x 2.5)       = 49.0 Hz  G1      length 42: -60 dB at about 0.17 s
 *   snare  79: 90 Hz x 2^(79/127 x 1.8)       = 195.6 Hz G3      wires 84 (was 64)
 *   hat    93: the 808's six metal oscillators x 2^((93/127 - 0.73) x 2) = x 1.003 (+5 cents)
 *   tom    70: 50 Hz x 2^(70/127 x 2.5)       = 130.0 Hz C3      (100: 195.7 Hz G3, the high tom)
 *   conga 109: 90 Hz x 2^(109/127 x 1.8)      = 262.6 Hz C4
 *   string 36: 60 Hz x 2^(36/127 x 4)         = 131.7 Hz C3      (a knob step is 38 cents here)
 *   fm    103: 55 Hz x 2^(round(103/127 x 48) / 12) = 55 x 2^(39/12) = 523.3 Hz C5
 * Each model's DM_DEFAULT is its key's row below (the tom: the low tom's); the tambourine has no key. */
const uint8_t DM_DEFAULT[NDM][4] = {
    [DM_KICK] = {82, 42, 64, 64},   [DM_SNARE] = {79, 40, 84, 64},  [DM_HIHAT] = {93, 23, 64, 88},
    [DM_CLAP] = {100, 64, 64, 38},  [DM_SHAKER] = {31, 64, 64, 101}, [DM_TAMB] = {80, 34, 72, 56},
    [DM_RESO] = {36, 70, 70, 100},  [DM_CONGA] = {109, 46, 64, 0},  [DM_TOM] = {70, 46, 38, 64},
    [DM_FM] = {103, 100, 46, 15},  [DM_SAMPLE] = {0, 64, 0, 0},
    /* the x models: MACHINEDRUM's factory kit (its 0..100 x 1.27; pitch: the note), its BD, SD, CH, CP, LT, RS,
     * FM1 and NO */
    [DM_XKICK] = {35, 46, 46, 91},  [DM_XSNARE] = {53, 30, 97, 28}, [DM_XHAT] = {82, 10, 97, 28},
    [DM_XCLAP] = {97, 34, 23},      [DM_XTOM] = {43, 43, 97, 28},   [DM_XRIM] = {74, 13, 97, 28},
    [DM_XFM] = {59, 30, 97, 28},    [DM_XNOISE] = {97, 41, 23},
    [DM_CLANG] = {45, 60, 64, 90},                  /* a FUSE clang: A2, 0.3 s */
    [DM_SOPHIE] = {38, 54, 66, 97},                 /* Sophie's factory snare: D2, 0.24 s */
    /* the 909 models: 9W9's pots as it seeds them (the toms: the low tom's) */
    [DM_909KICK] = {45, 90, 13, 34}, [DM_909SNARE] = {64, 41, 64, 68}, [DM_909TOM] = {66, 111, 23, 0},
    [DM_909RIM] = {62, 24, 0},       [DM_909CLAP] = {63, 63, 30, 0},
    [DM_909CH] = {64, 84, 0, 0},     [DM_909OH] = {64, 97, 0, 0},     [DM_909RIDE] = {64, 108, 0, 0},
    [DM_909CRASH] = {64, 108, 0, 0},
};
/* knobs 5..8 (a model with more than four) */
const uint8_t DM_DEFAULT2[NDM][4] = {
    [DM_XKICK] = {13, 15, 23}, [DM_XSNARE] = {97, 15, 23}, [DM_XHAT] = {117, 15, 23},
    [DM_XTOM] = {13, 15, 23},  [DM_XRIM] = {13, 23},       [DM_XFM] = {13, 85, 23},
    [DM_CLANG] = {0, 64, 40, 0},
    [DM_SOPHIE] = {3, 23, 82, 38},                  /* shard, feedback 18, sweep 28, crush 30 */
    [DM_909KICK] = {0, 0, 0}, [DM_909SNARE] = {36, 0}, [DM_909TOM] = {41, 0},
};
NAMES(PM_NAME, NPM, "one-shot", "gated", "loop", "choke 1", "choke 2", "choke 3");
NAMES(DL_SOUND_NAME, DL_NSOUND, "kick", "snare", "hat", "open", "clap", "ltom", "htom", "conga",
                                "shaker", "string", "fm");
/* the default kit up the eleven black keys: kick, snare, closed hat, open hat (the same model with a long
 * length, choke group 1 with the closed), clap, low tom, high tom, conga, shaker, string, fm. The
 * tambourine has no key of its own: turn any key's model knob to it.
 * DP_MODEL, DP_K1..K4, DP_RANDOM, DP_PAN, DP_VOLUME (76 = 0 dB), DP_MODE, then the key's envelope and filter,
 * neutral (KEYN: attack 0, hold 0, decay off, lag 0; cutoff open, no resonance, no envelope, no drive, off), then
 * its sends to FX 1 and FX 2 (a little room on the clap and the fm key; the rest dry) */
#define VOL0 76
#define KEYN 0, 0, 127, 0, 127, 0, 64, 0, DF_OFF
const uint8_t DL_DEFAULT_KIT[DL_NSOUND][DP_N] = {
    {DM_KICK, 82, 42, 64, 64, 0, 64, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_SNARE, 79, 40, 84, 64, 0, 64, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_HIHAT, 93, 23, 64, 88, 0, 74, VOL0, PM_CHOKE1, KEYN, 0, 0},
    {DM_HIHAT, 93, 88, 64, 88, 0, 74, VOL0, PM_CHOKE1, KEYN, 0, 0},
    {DM_CLAP, 100, 64, 64, 38, 0, 54, VOL0, PM_ONESHOT, KEYN, 0, 24},
    {DM_TOM, 70, 46, 38, 64, 0, 44, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_TOM, 100, 46, 38, 64, 0, 84, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_CONGA, 109, 46, 64, 0, 0, 54, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_SHAKER, 31, 64, 64, 101, 0, 80, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_RESO, 36, 70, 70, 100, 0, 50, VOL0, PM_ONESHOT, KEYN, 0, 0},
    {DM_FM, 103, 100, 46, 15, 0, 64, VOL0, PM_ONESHOT, KEYN, 0, 12},
};
volatile uint8_t drumline_hitv[DL_NSOUND];

/* a model's length range, seconds to -60 dB at the length knob's ends, and its trim (the balanced gain) */
typedef struct { float dec_lo, dec_hi, trim; } dm_spec_t;
static const dm_spec_t SPEC[NDM] = {
    [DM_KICK] = {0.05f, 1.5f, 0.7f},    [DM_SNARE] = {0.06f, 1.0f, 0.37f}, [DM_HIHAT] = {0.02f, 2.5f, 1.8f},
    [DM_CLAP] = {0.05f, 1.2f, 0.6f},     [DM_SHAKER] = {0.02f, 0.6f, 0.67f},  [DM_TAMB] = {0.03f, 1.5f, 1.5f},
    [DM_RESO] = {0.05f, 2.5f, 0.585f},  [DM_CONGA] = {0.05f, 0.9f, 0.55f},  [DM_TOM] = {0.08f, 1.5f, 0.47f},
    [DM_FM] = {0.03f, 1.5f, 0.535f},     [DM_SAMPLE] = {0.05f, 1.5f, 0.5f},
    /* the x models' lengths are their own (x_start); clang: 30 ms .. 4 s, as Sophie's DECAY. Trims: kick and snare
     * -6 dBFS, the hat and the noise -12, the rest -9 */
    [DM_XKICK] = {0.05f, 1.5f, 0.70f},  [DM_XSNARE] = {0.05f, 1.5f, 0.75f}, [DM_XHAT] = {0.05f, 1.5f, 0.67f},
    [DM_XCLAP] = {0.05f, 1.5f, 2.14f},  [DM_XTOM] = {0.05f, 1.5f, 2.11f},   [DM_XRIM] = {0.05f, 1.5f, 2.26f},
    [DM_XFM] = {0.05f, 1.5f, 0.54f},    [DM_XNOISE] = {0.05f, 1.5f, 1.46f}, [DM_CLANG] = {0.03f, 4.0f, 2.26f},
    [DM_SOPHIE] = {0.03f, 4.0f, 3.0f},                /* (its default, the snare, at -6 dBFS) */
    /* the 909 models: their lengths are 9W9's (d909.c); trims as the x models' (kick and snare -6 dBFS, the rest
     * -9: tests/host/drumline_test.c) */
    [DM_909KICK] = {0.1f, 4.0f, 0.34f}, [DM_909SNARE] = {0.1f, 1.0f, 0.33f}, [DM_909TOM] = {0.1f, 2.6f, 0.39f},
    [DM_909RIM] = {0.1f, 0.3f, 0.26f},  [DM_909CLAP] = {0.1f, 1.0f, 0.35f},
    [DM_909CH] = {0.1f, 0.3f, 0.35f},   [DM_909OH] = {0.1f, 1.2f, 0.24f},   [DM_909RIDE] = {0.1f, 3.0f, 0.33f},
    [DM_909CRASH] = {0.1f, 3.0f, 0.28f},              /* (the cymbals -12 dBFS, as the hats) */
};
/* the 808's six metal oscillators (sc808: 205.3, 304.4, 369.6, 522.7, 540, 800 Hz) and the tambourine's
 * jingles: six inharmonic partials of a small brass disc */
static const float METAL_HZ[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
static const float JINGLE_HZ[6] = {4120.0f, 5230.0f, 6010.0f, 7340.0f, 8560.0f, 9870.0f};

/* the x models' filter: a TPT state-variable section (Zavalishin), the response of Web Audio's biquads (RBJ's,
 * the same analog prototypes through the same prewarped bilinear transform). g = tan(pi f / SR), gk = g + 1/Q,
 * a1 = 1 / (1 + g (g + 1/Q)) */
typedef struct { float g, gk, a1, s1, s2; } xsvf_t;

typedef struct {
    uint8_t on, sound, model, line;   /* line: the string model's delay line, 0..NRESO-1 */
    uint8_t mode, held, hvel, hflags; /* the play mode; the key is still down; the hit, for a loop's restart */
    int8_t hpitch;
    uint8_t pad[3];
    uint32_t age, rng;
    int32_t cnt, bursts;              /* the clap / shaker: samples to the next burst, bursts left */
    int32_t wait;                     /* lag: samples of silence before the hit starts */
    float att, attk;                  /* attack: the fade-in gain and its step a sample */
    float env, k;                     /* the amplitude envelope and its per-sample multiplier */
    float env2, k2;                   /* a second envelope: click, body, burst, attack, FM index */
    float ph, inc;                    /* the oscillator, phase in turns [-0.5, 0.5) */
    float g;                          /* the model's output gain */
    float gl, gr, gs1, gs2;           /* gains now: left, right, the two sends (set each chunk) */
    float dgl, dgr;                   /* left and right ramp toward the chunk's targets */
    union {                           /* the model's own: the analytic models' and the sample's */
        struct {
            float ph2, inc2;          /* a second oscillator */
            float pd, pdk, pda;       /* pitch drop: inc * (1 + pda * pd), pd decays by pdk */
            float f1, f2, f3, f4;     /* filter states */
            float c1, c2, c3;         /* filter coefficients */
            float a, b;               /* two model amounts */
            uint32_t mp[6], mi[6];    /* the hat's / tambourine's six square phases and increments */
            union {
                struct {
                    int32_t len, w;   /* the string: its length, write position (the sample: position, its start) */
                    float fr, lp, fb, damp, pk;   /* its fractional length, loop filter, feedback, damping, peak (the
                                                   * sample: the position's fraction) */
                };
                struct {
                    uint32_t mn[6];   /* the hat's squares: the samples until each turns, which are high (sq_next) */
                    uint8_t hsq;
                };
            };
        };
        struct {                      /* the x models (x_start), the hat's apart: oscillator 1 is ph / inc, layer 1
                                       * env2 / k2, the attack's samples left cnt; env / k the choke's gate */
            float xph2, xinc2;        /* oscillator 2 */
            float xm1, xm2;           /* the oscillators' pitch glides: multipliers a sample */
            int32_t xn1, xn2;         /* and their samples left (the generic engines: xn2 the time since the hit) */
            float xe[3], xk[3];       /* layers 2..4: gain now, multiplier a sample (the generic engines: xe[0] the
                                       * FM depth, xe[1] the noise's level) */
            xsvf_t xf[3];
            float xsa, xsn;           /* the waveshaper: drive and its normalisation (1 / tanh(drive)) */
            float xdx, xdy;           /* the DC blocker's states */
        };
        struct {                      /* the x hat: six squares (layer 1: env2 / k2), noise (layer 2) */
            uint32_t hp[6], hi[6];
            float he, hk;
            xsvf_t hf[3];             /* the metal's high-pass, its band, the noise's high-pass */
            float hsa, hsn, hdx, hdy;
        };
        struct {                      /* sophie (sophie_start): the carrier is ph / inc (turns), the level env / k */
            float sm1, sm2, sm3;      /* the three modulators' phases, turns [0, 1) */
            float spe, spm, sme, smm; /* the pitch envelope and the brightness (metal) one, their multipliers */
            float sat, sfz, snz;      /* the attack's rise, the feedback's last, the noise's low-pass */
            float sfl, sfb;           /* the filter's states */
            float sch, scl, scs;      /* the crusher: held sample, levels, step */
            float sr1, sr2, sr3;      /* the modulators' ratios */
            float scol, smet, sfbk, ssk;  /* color, metal, feedback (0..1), the sweep in octaves */
            float sbase, sdi;         /* the note's increment; the carrier's step a sample toward the next */
            float slast;              /* the last sample made (the half rate: the output between two is their mean) */
            int16_t scc, scd;         /* the crusher's count, its hold */
            uint8_t smodel, skick, sctl, stog;   /* stog: 1 = the next output sample is the last made, as it is */
        };
        struct {                      /* clang: digisophie's voice and its controls */
            struct ds_voice ds;
            struct ds_params dp;
            uint8_t dtrig, dfold;
        };
        struct {                      /* the 909 models: the slot of d9_slot its hit plays in; how long it has been
                                       * under D9_QUIET (samples, held at its most) */
            uint8_t d9s;
            uint16_t d9q;
        };
    };
    /* the key's own stage (DP_ATTACK..DP_FTYPE) */
    uint32_t ctl;                     /* the key's pan, volume and sends its gains stand at (ctl_key), CTL_NONE on the way */
    float eatt, ehold, edec;          /* the attack's end, the hold's end (samples); the decay's log a sample (0: off) */
    float eg;                         /* the envelope now (at the sub-block's start) */
    float fz1, fz2;                   /* the filter's states */
    uint8_t fea, fed;                 /* the filter's envelope: its attack and decay (TP_DFE, as the hit found them), */
    uint16_t feg;                     /* its level now, 65535 = 1 (unused while it is the key's) */
    uint8_t ftype, sidx, sci, mq;     /* the filter's type (DF_*); the sample model's sample, its cache + 1; the Mix
                                       * page's mute of its key, faded: 0 heard .. 255 silent (control) */
} dvoice_t;


/* the dynamic filter: coefficients from drumline_filter, states per channel */
typedef struct {
    uint8_t on, lo_on, hi_on, drv_on;
    float lc, hc;                     /* one-pole coefficients, two in series each = 12 dB */
    float thr, slope, makeup;         /* the compressor: threshold (linear), dB taken per dB over, gain */
    float drive, dcomp;               /* tanh drive and its level compensation */
    float env, gain;                  /* the follower and the gain it last chose */
    float lo[8], hi[8];               /* low cut L1 L2 R1 R2, then the sends' (S1 two, S2 two), hi cut the same */
} dynf_t;

#define NDSC 4                        /* sample caches: sample keys sounding at once (a fifth takes the oldest's) */
struct drumline {
    const uint8_t *par;
    dvoice_t v[NDVOICE];
    smp_cache_t sc[NDSC];             /* the sample model's decoded windows (dsp/sample.h) */
    int8_t sc_owner[NDSC];            /* the voice holding each, -1 */
    uint16_t amute;                   /* the keys muted at the mixer (bit k: key k; drumline_amute) */
    uint8_t cs0;                      /* the card build: its caches' card streams, kit streams cs0 .. cs0 + NDSC - 1
                                       * (synth.h CS_NKIT; drumline_cs) */
    dynf_t f;
};
/* every kit's strings and 909 voices (2026-10-30: the strings were each kit's own two, 6 KB for three kits; shared,
 * their 4 KB hold the 909 bank): each slot's owner, a kit and its voice (0: free; a voice that has moved on frees it
 * too). The kits all render on the first core, and their hits come between renders: one owner at a time */
#ifdef PLAT_HOST
#define DL_POOL
#define DL_SPARE
#else
#define DL_POOL __attribute__((section(".pool")))   /* (the pool: zeroed at start, as .bss) */
#define DL_SPARE __attribute__((section(".spare")))   /* (NOINIT's spare room, fm1-base plat.h PLAT_SPARE: zeroed at
                                                       * start, outside the SRAM budget) */
#endif
typedef struct { drumline_t *d; int8_t vi; } dl_own_t;
static int16_t dl_line[NRESO][RESO_LEN] DL_SPARE;
static dl_own_t dl_lown[NRESO] DL_POOL;
static d909_t d9_slot[N909] DL_SPARE;
static dl_own_t d9_own[N909] DL_POOL;
_Static_assert(sizeof(struct drumline) <= DRUMLINE_BYTES, "drumline_t does not fit DRUMLINE_BYTES");
#ifdef PLAT_HOST
int drumline_sizeof(void) { return (int)sizeof(struct drumline); }
#endif

#define NOISE_A 1664525u
#define NOISE_C 1013904223u
#define NOISE_1 (1.0f / 2147483648.0f)
static inline float noise(uint32_t *r)
{
    *r = *r * NOISE_A + NOISE_C;
    return (float)(int32_t)*r * NOISE_1;
}
/* a key's envelope time from its knob: 0 = none, else 1 ms .. 10 s (as the synth's envelopes, synth.c
 * env_seconds; the screen prints the same) */
static inline float key_secs(int v) { return v <= 0 ? 0.0f : 0.001f * fm_exp2f((float)v * (13.2877124f / 127.0f)); }
/* the multiplier that takes an envelope to -60 dB in t seconds */
static inline float dec_k(float t) { return fm_expf(-6.9078f / (fm_maxf(t, 0.001f) * SR)); }
/* a one-pole's coefficient for a cutoff in Hz */
static inline float lp_c(float hz) { return 1.0f - fm_expf(-FM_TWO_PI * fm_minf(hz, 18000.0f) / SR); }
/* a two-pole resonator (bandpass) at hz, bandwidth bw: y = x c3 + c1 y1 + c2 y2 */
static void reso_set(dvoice_t *v, float hz, float bw)
{
    float r = fm_expf(-FM_PI * bw / SR);
    hz = fm_minf(hz, 18000.0f);
    v->c1 = 2.0f * r * fm_cosf(FM_TWO_PI * hz / SR);
    v->c2 = -r * r;
    v->c3 = (1.0f - r) * 2.0f;
}
/* a sine of a phase in turns [-0.5, 0.5): the parabola 4x(1 - |x|) with Blinn's correction, harmonics
 * under -60 dB, a third of fm_sin_pi's cost: these are drums */
static inline float sin_t(float ph)
{
#if FM_CX
    return fm_sin_turns(ph);
#else
    float x = ph + ph, y = 4.0f * x * (1.0f - fm_fabsf(x));
    return y + 0.225f * (y * fm_fabsf(y) - y);
#endif
}
static inline float sin_t_any(float ph)                        /* any phase in turns */
{
#if FM_CX
    return fm_sin_turns(ph);
#else
    return sin_t(ph - fm_floorf(ph + 0.5f));
#endif
}
/* a cubic soft clip: x (1.5 - 0.5 x^2) inside +-1, flat outside */
static inline float clip3(float y)
{
    return y > 1.0f ? 1.0f : y < -1.0f ? -1.0f : y * (1.5f - 0.5f * y * y);
}
/* tanh's shape for a few instructions: x (27 + x^2) / (27 + 9 x^2) (a Pade form), flat past +-3 */
static inline float tanh_r(float x)
{
    float x2;
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
#define WRAP(ph) do { if ((ph) >= 0.5f) (ph) -= 1.0f; } while (0)
#define HF_SHORT 1                    /* hflags: the hit's short_gate and long_tail */
#define HF_LONG 2

void drumline_cs(drumline_t *d, int k)
{
    d->cs0 = (uint8_t)(k * NDSC);
}
void drumline_init(drumline_t *d, const uint8_t *par)
{
    uint32_t i;
    uint8_t *z = (uint8_t *)d;
    for (i = 0; i < sizeof *d; i++)
        z[i] = 0;
    d->par = par;
    d->f.gain = 1.0f;
    for (i = 0; i < NDSC; i++)
        d->sc_owner[i] = -1;
    for (i = 0; i < NRESO; i++)                    /* (a kit unit set up again: what it held, free) */
        if (dl_lown[i].d == d)
            dl_lown[i].d = 0;
    for (i = 0; i < N909; i++)
        if (d9_own[i].d == d)
            d9_own[i].d = 0;
    for (i = 0; i < NDVOICE; i++)
        d->v[i].rng = 0x9E3779B9u * (i + 1);
}

/* the shared slots (dl_lown: the strings' lines, d9_own: the 909 voices): voice vi of kit d holds slot i */
static inline int holds(const dl_own_t *o, const drumline_t *d, int vi) { return o->d == d && o->vi == vi; }
static int own_live(const dl_own_t *o, int line, int i)   /* its owner still plays from it */
{
    const dvoice_t *v;
    if (!o->d)
        return 0;
    v = &o->d->v[o->vi];
    return line ? v->on && v->model == DM_RESO && v->line == i : v->on && DM_IS909(v->model) && v->d9s == i;
}
/* a slot of n for voice vi of kit d: a free one, else the oldest owner's (that voice ends) */
static int slot_claim(dl_own_t *own, int n, int line, drumline_t *d, int vi)
{
    int i, best = -1;
    uint32_t age = 0;
    for (i = 0; i < n && best < 0; i++)
        if (!own_live(&own[i], line, i) || holds(&own[i], d, vi))
            best = i;
    if (best < 0) {
        for (i = 0; i < n; i++) {
            const dvoice_t *o = &own[i].d->v[own[i].vi];
            if (best < 0 || o->age >= age) {
                age = o->age;
                best = i;
            }
        }
        own[best].d->v[own[best].vi].on = 0;
    }
    own[best].d = d;
    own[best].vi = (int8_t)vi;
    return best;
}
static void slot_leave(const drumline_t *d, const dvoice_t *v, int vi)   /* the voice is done with its slot */
{
    if (v->model == DM_RESO && v->line < NRESO && holds(&dl_lown[v->line], d, vi))
        dl_lown[v->line].d = 0;
    if (DM_IS909(v->model) && v->d9s < N909 && holds(&d9_own[v->d9s], d, vi))
        d9_own[v->d9s].d = 0;
}

/* a sample cache for voice vi: a free one (or one whose voice has moved on), else the oldest sample voice's
 * (that voice ends). Returns the cache + 1 (dvoice_t.sci) */
static uint8_t sc_claim(drumline_t *d, int vi)
{
    int i, best = -1;
    uint32_t oldest = 0;
    for (i = 0; i < NDSC; i++) {
        int o = d->sc_owner[i];
        if (o < 0 || o == vi || !d->v[o].on || d->v[o].model != DM_SAMPLE || d->v[o].sci != i + 1)
            best = i;
    }
    if (best < 0) {
        for (i = 0; i < NDSC; i++)
            if (d->v[d->sc_owner[i]].age >= oldest) {
                oldest = d->v[d->sc_owner[i]].age;
                best = i;
            }
        /* Only a cache still held by a live voice requires an eviction. */
        d->v[d->sc_owner[best]].on = 0;
    }
    d->sc_owner[best] = (int8_t)vi;
    smp_cache_reset(&d->sc[best]);
    return (uint8_t)(best + 1);
}

/* a voice for the sound: its own (a retrigger), a free one, else the oldest */
static dvoice_t *alloc(drumline_t *d, int sound)
{
    int i, best = -1;
    uint32_t oldest = 0;
    for (i = 0; i < NDVOICE; i++)
        if (d->v[i].on && d->v[i].sound == sound)
            return &d->v[i];
    for (i = 0; i < NDVOICE; i++)
        if (!d->v[i].on)
            return &d->v[i];
    for (i = 0; i < NDVOICE; i++)
        if (d->v[i].age >= oldest) {
            oldest = d->v[i].age;
            best = i;
        }
    return &d->v[best];
}

static void fade_out(dvoice_t *v)                     /* a choke: 5 ms to silence */
{
    float k = dec_k(0.005f);
    v->held = 0;
    if (v->wait > 0) {                                /* not started yet: nothing to fade */
        v->on = 0;
        return;
    }
    v->k = k;
    v->k2 = k;
    v->bursts = 0;
    if (v->model == DM_RESO) {
        v->fb = 0.3f;
        v->env2 = 0.0f;
    }
}

void drumline_choke(drumline_t *d)
{
    int i;
    for (i = 0; i < NDVOICE; i++)
        if (d->v[i].on)
            fade_out(&d->v[i]);
}

void drumline_release(drumline_t *d, int sound)
{
    int i;
    for (i = 0; i < NDVOICE; i++) {
        dvoice_t *v = &d->v[i];
        if (!v->on || v->sound != sound)
            continue;
        v->held = 0;
        if (v->mode == PM_GATED)
            fade_out(v);
    }
}

/* the knob with its random variations: the key's DP_RANDOM and the track's (TP_S), each up to about a
 * third of the range either way; the kick's pitch takes only the key's */
static float knob(const uint8_t *p, int i, float amt, uint32_t *rng)
{
    float x = (float)p[DP_K1 + i] * (1.0f / 127.0f);
    if (amt > 0.0f)
        x = fm_clampf(x + noise(rng) * amt * 0.33f, 0.0f, 1.0f);
    return x;
}


/* ---- the x models: MACHINEDRUM's engines (github.com/Omodaka9375/machinedrum, src/drums.js, src/audio.js voice();
 * Copyright (c) 2026 Branislav Đalić, MIT: LICENSING.md) ----
 * Each is its Web Audio graph in C: oscillators whose pitch glides exponentially from a bend to the note, each layer
 * through its own envelope (a 1 ms rise, then an exponential fall to -100 dB at its length), Web Audio's biquads as
 * state-variable sections (xsvf_t: the same responses; a low- or high-pass's Q is in dB there, a band-pass's
 * linear), the waveshaper (tanh(a x) / tanh(a), unoversampled) and a DC blocker. Its kick, snare, hat and FM run
 * drums.js's drumVoice; its clap, tom, rim and noise audio.js's simpler voice (one low-pass, the shaper, then one
 * envelope with a 2 ms rise). The noise is drums.js's: one buffer of an LCG from seed 785, from its start at every
 * hit (so every hit's noise is the same, as there), shared by the voice's noise layers; the simpler voice's is
 * Math.random's (here the voice's own generator). Its knobs are the page's 0..100 (pitch: the note) at 0..127. */
#define XA_DRUM 44                    /* the layers' rise: 1 ms */
#define XA_SIMPLE 88                  /* the simpler voice's: 2 ms */
#define XQ_DB0 1.12201845f            /* Web Audio's default Q (1) of a low- or high-pass, in dB: 10^(1/20) */
#define XQ_DB07 1.08392691f           /* Q 0.7 dB */
static void xsvf_set(xsvf_t *f, float hz, float q)
{
    float g, k = 1.0f / q;
    hz = fm_clampf(hz, 10.0f, 0.45f * SR);
    g = fm_tanf(FM_PI * hz / SR);
    f->g = g;
    f->gk = g + k;
    f->a1 = 1.0f / (1.0f + g * (g + k));
    f->s1 = f->s2 = 0.0f;
}
/* drums.js's noise buffer: an LCG, x / 2^31 - 1 */
#define XN_A 1664525u
#define XN_C 1013904223u
#define XN_A32 666245249u               /* 32 steps of it at once */
#define XN_C32 95141024u
static inline float xnoise(uint32_t *r)
{
    *r = *r * XN_A + XN_C;
    return (float)*r * (1.0f / 2147483648.0f) - 1.0f;
}
/* a layer: level, then -100 dB (drums.js: 0.00001) len seconds after the hit, from the rise's end (att seconds) */
static __attribute__((noinline)) void x_layer(float *e, float *k, float level, float len, float att, float floor)
{
    *e = level;
    *k = level > 0.0f ? fm_exp2f(fm_log2f(floor / level) / (fm_maxf(len - att, 0.002f) * SR)) : 0.0f;
}
static __attribute__((noinline)) void x_layer0(float *e, float *k, float level, float len)
{
    x_layer(e, k, level, len, 0.001f, 1e-5f);
}
static __attribute__((noinline)) float x_len(float base, float lsc, int flags)
{
    float len = base * lsc;
    if (flags & HF_SHORT)
        len = fm_minf(len, 0.06f);
    if (flags & HF_LONG)
        len *= 4.0f;
    return len;
}
static __attribute__((noinline)) float dl_midi_hz(float note)
{
    return 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f));
}
static __attribute__((noinline)) float dl_pitch_hz(float base, float oct, float semi)
{
    return base * fm_exp2f(oct + semi * (1.0f / 12.0f));
}
/* an oscillator's glide: from f0 to f1 Hz over t seconds (exponentialRampToValueAtTime), then f1 */
static __attribute__((noinline)) void x_glide(float *inc, float *m, int32_t *n, float f0, float f1, float t)
{
    f0 = fm_minf(f0, 0.45f * SR);
    f1 = fm_minf(f1, 0.45f * SR);
    *inc = f0 / SR;
    *n = (int32_t)(t * SR);
    *m = *n > 0 ? fm_exp2f(fm_log2f(f1 / f0) / (float)*n) : 1.0f;
}
static const float XHAT_R[6] = {1.0f, 1.342f, 1.807f, 2.413f, 2.731f, 3.119f};
/* the x models' knobs: which of MACHINEDRUM's PITCH DECAY TONE SWEEP NOISE FM DRIVE (0..6) each drives (-1: none;
 * a value no knob shows keeps the factory kit's: XFIX) */
enum { XP_PITCH, XP_DECAY, XP_TONE, XP_SWEEP, XP_NOISE, XP_FM, XP_DRIVE, NXP };
static const int8_t XMAP[DM_XNOISE - DM_XKICK + 1][8] = {
    {0, 1, 2, 3, 4, 5, 6, -1}, {0, 1, 2, 3, 4, 5, 6, -1}, {0, 1, 2, 3, 4, 5, 6, -1},
    {2, 1, 6, -1, -1, -1, -1, -1},                    /* the clap: TONE, DECAY, DRIVE (its pitch, sweep, FM unused) */
    {0, 1, 2, 3, 4, 5, 6, -1}, {0, 1, 2, 3, 4, 6, -1, -1},   /* the rim: no FM */
    {0, 1, 2, 3, 4, 5, 6, -1}, {2, 1, 6, -1, -1, -1, -1, -1},
};
static const uint8_t XFIX[NXP] = {60, 30, 76, 22, 92, 12, 18};
/* the hit: pitch the note, the rest MACHINEDRUM's 0..100; lsc the length's scale (the kit's length, a short or
 * long step) */
static void x_start(dvoice_t *v, int model, float pitch, float decay, float tone, float sweep, float nz, float fm,
                    float drive, float lsc, int flags)
{
    float hz = dl_midi_hz(pitch), d = decay * 0.01f, len, a;
    uint32_t r0 = v->rng;
    int i;
    v->env = 1.0f;                                    /* the gate: 1 until a choke */
    v->k = 1.0f;
    v->cnt = DM_ISX(model) && model != DM_XCLAP && model != DM_XTOM && model != DM_XRIM && model != DM_XNOISE
                 ? XA_DRUM : XA_SIMPLE;
    v->rng = 785u;                                    /* drums.js's noise, from its start */
    a = 1.0f + drive * (model <= DM_XHAT || model == DM_XFM ? 0.055f : 0.1f);
    switch (model) {
    case DM_XKICK:                                    /* a sine gliding down from bend x the note, a short triangle
                                                       * an octave up (the beater), a burst of high-passed noise */
        len = x_len(0.08f + d * d * 2.0f, lsc, flags);
        x_glide(&v->inc, &v->xm1, &v->xn1, hz * (1.0f + sweep / 9.0f), hz, 0.008f + (100.0f - tone) / 1800.0f);
        x_layer0(&v->env2, &v->k2, 0.9f, len);
        x_glide(&v->xinc2, &v->xm2, &v->xn2, 2.0f * hz * (1.0f + sweep / 18.0f), 2.0f * hz, 0.015f);
        x_layer0(&v->xe[0], &v->xk[0], fm * 0.01f * 0.3f, 0.015f + d * 0.09f);
        x_layer0(&v->xe[1], &v->xk[1], nz * 0.01f * 0.6f, 0.003f + tone / 5000.0f);
        xsvf_set(&v->xf[0], 600.0f + tone * 60.0f, XQ_DB0);             /* the body */
        xsvf_set(&v->xf[1], 1800.0f + tone * 50.0f, XQ_DB07);           /* the click */
        break;
    case DM_XSNARE: {                                 /* a triangle and a sine through a low-pass, the wires (band-
                                                       * passed noise) and a high-passed snap */
        float mix = nz * 0.01f, bl = 0.8f * (1.0f - mix * 0.8f);
        len = x_len(0.055f + d * d * 1.1f, lsc, flags);
        x_glide(&v->inc, &v->xm1, &v->xn1, hz * (1.0f + sweep / 85.0f), hz, 0.014f);
        x_layer0(&v->env2, &v->k2, bl, len * 0.52f);
        x_glide(&v->xinc2, &v->xm2, &v->xn2, hz * (1.48f + fm / 240.0f) * (1.0f + sweep / 130.0f),
                hz * (1.48f + fm / 240.0f), 0.009f);
        x_layer0(&v->xe[0], &v->xk[0], bl * 0.55f, len * 0.32f);
        x_layer0(&v->xe[1], &v->xk[1], mix * 0.9f, len);
        x_layer0(&v->xe[2], &v->xk[2], 0.03f + sweep / 900.0f, 0.009f);
        xsvf_set(&v->xf[0], 1300.0f + tone * 65.0f, XQ_DB0);
        xsvf_set(&v->xf[1], 1100.0f * fm_exp2f(tone / 32.0f), 0.45f + fm / 180.0f);
        xsvf_set(&v->xf[2], 4200.0f, XQ_DB07);
        break;
    }
    case DM_XHAT: {                                   /* six squares (the 808's ratios) through a high-pass and a
                                                       * band, and high-passed noise */
        float f0 = 150.0f + hz * 0.28f, spread = fm * 0.01f;
        len = x_len(0.018f + d * d * 1.55f, lsc, flags);
        for (i = 0; i < 6; i++) {
            v->hp[i] = 0;                             /* (Web Audio's oscillators start together, at phase 0) */
            v->hi[i] = (uint32_t)(fm_minf(f0 * (XHAT_R[i] + spread * (float)i * 0.071f), 0.45f * SR) * (4294967296.0f / SR));
        }
        x_layer0(&v->env2, &v->k2, 0.16f, len);
        x_layer0(&v->he, &v->hk, nz * 0.01f * 0.23f, len * 0.8f);
        xsvf_set(&v->hf[0], 1800.0f + tone * 65.0f, XQ_DB0);
        xsvf_set(&v->hf[1], fm_minf(0.42f * SR, 6500.0f + tone * 38.0f), 0.6f + sweep / 70.0f);
        xsvf_set(&v->hf[2], 4000.0f + tone * 40.0f, XQ_DB07);
        v->hsa = a;
        v->hsn = 1.0f / tanh_r(a);
        v->hdx = v->hdy = 0.0f;
        return;
    }
    case DM_XFM: {                                    /* 2-op FM (the depth in Hz, falling on its own: MOD DECAY),
                                                       * a little high-passed noise */
        float ratio = 0.25f * fm_exp2f(tone / 20.0f), idx = hz * fm * fm * 0.0001f * 12.0f;
        len = x_len(0.04f + d * d * 2.0f, lsc, flags);
        v->inc = fm_minf(hz, 0.45f * SR) / SR;
        v->xn1 = 0;
        x_layer0(&v->env2, &v->k2, 0.78f, len);
        v->xph2 = 0.0f;
        v->xinc2 = fm_minf(hz * ratio, 0.45f * SR) / SR;
        v->xn2 = 0;
        /* the depth from the hit (no rise), in turns a sample */
        x_layer(&v->xe[0], &v->xk[0], idx / SR, 0.008f + sweep * sweep * 0.0001f * len * 1.2f, 0.0f, 1e-5f / SR);
        x_layer0(&v->xe[1], &v->xk[1], nz * 0.01f * 0.15f, 0.012f);
        xsvf_set(&v->xf[0], 14000.0f, XQ_DB0);
        xsvf_set(&v->xf[1], 2500.0f, XQ_DB07);
        break;
    }
    default: {                                        /* audio.js's voice: clap, tom, rim, noise */
        float glide;
        len = x_len(0.025f + d * d * 1.8f, lsc, flags);
        glide = 0.008f + len * 0.16f;
        v->rng = r0 * 0x9E3779B9u + 1u;               /* (Math.random: the voice's generator, on) */
        /* the voice's envelope, after the shaper: from its LEVEL (58 on these tracks of its kit) x 0.42 to an absolute
         * 0.0001, so that LEVEL sets the slope too */
        x_layer(&v->env2, &v->k2, 0.58f * 0.42f, len, 0.002f, 1e-4f);
        v->xn1 = 0;
        v->xn2 = 0;                                   /* the time since the hit (the clap's bursts) */
        v->xe[0] = 0.0f;
        v->xph2 = 0.0f;
        if (model == DM_XTOM) {                       /* a sine, gliding, FM'd by a sine at 1 + tone/16 */
            x_glide(&v->inc, &v->xm1, &v->xn1, fm_maxf(15.0f, hz * (1.0f + sweep / 14.0f)), fm_maxf(15.0f, hz), glide);
            v->xinc2 = fm_minf(hz * (1.0f + tone / 16.0f), 0.45f * SR) / SR;
            x_layer(&v->xe[0], &v->xk[0], hz * (fm / 55.0f) / SR, len, 0.0f, 0.01f / SR);
        } else if (model == DM_XRIM) {                /* a triangle, gliding, and a sine at 2.73 */
            x_glide(&v->inc, &v->xm1, &v->xn1, fm_maxf(15.0f, hz * (1.0f + sweep / 50.0f)), fm_maxf(15.0f, hz), glide);
            v->xinc2 = fm_minf(hz * 2.73f, 0.45f * SR) / SR;
        }
        v->xe[1] = nz * 0.01f * (model == DM_XCLAP || model == DM_XNOISE ? 0.9f : 0.2f);
        xsvf_set(&v->xf[0], fm_minf(19000.0f, 180.0f * fm_exp2f(tone / 15.0f)), XQ_DB07);
        break;
    }
    }
    v->xsa = a;
    v->xsn = 1.0f / tanh_r(a);
    v->xdx = v->xdy = 0.0f;
    v->ph = 0.0f;
}

/* ---- sophie: Sophie's voice (github.com/mestela/schwung-sophie; Copyright (c) 2026 Matt Estela and the digisophie
 * contributors, MIT: LICENSING.md), after SPH-16's port (its
 * render_voice: the original, checked there against Sophie's own C). Per hit (Sophie's Tail: Hit), Raw feedback;
 * its kick architecture is the seventh MODEL (Sophie's pad 1). Not here: the ring delay (its 3 KB a voice), the
 * filter types other than the low-pass (the key's filter does them), METAL DECAY, Smooth feedback, the steal's fade.
 * Its fixed low-pass stays: CUTOFF 100 still closes at about 6.7 kHz (f 0.95, q 1), part of its sound. DRIVE is the
 * factory pads' middle, 58 (the key's own DRIVE adds to it). Phases in turns; drumline's sine (sin_t, -60 dB
 * harmonics) for Sophie's (1e-4); the sweep's pitch exact every 16 samples, ramped between. Made at half the rate
 * (22.05 kHz, as digisophie: the busiest demo on Sophie's kit ran over on the FM-1 at the full rate, 102 %), the low-pass
 * after it at the full rate: about 160 instructions a sample, Sophie's envelopes as they were, its top octave gone. */
enum { SPH_FUSE, SPH_STACK, SPH_SPLIT, SPH_SHARD, SPH_PIPE, SPH_BOOM, SPH_KICK, NSPH };
#define SPH_CTL 16
#define SPH_IT (1.0f / FM_TWO_PI)        /* radians to turns */
static inline float sph_clip(float x) { return x / (1.0f + fm_fabsf(x)); }
static void sophie_start(dvoice_t *v, float note, float dec, const float *kn, const uint8_t *k2)
{
    int model = k2[0] % NSPH, kick = model == SPH_KICK;
    float color = kn[0], metal = kn[1], crush = (float)k2[3] * (1.0f / 127.0f);
    float hz = fm_clampf(dl_midi_hz(note), 20.0f, 10000.0f);
    float sweep = fm_clampf(((float)k2[2] - 64.0f) * (100.0f / 63.0f), -100.0f, 100.0f), r;
    if (kick)
        model = SPH_FUSE;
    v->smodel = (uint8_t)model;
    v->skick = (uint8_t)kick;
    v->scol = color;
    v->smet = metal;
    v->sfbk = (float)k2[1] * (1.0f / 127.0f);
    v->ssk = sweep * 0.01f * (kick ? 2.5f : 4.5f);
    v->env = 1.0f;                                    /* Sophie's level: -78 dB at DECAY */
    v->k = fm_expf(-8.9282f / (fm_clampf(dec, 0.03f, 16.0f) * SR));
    v->spe = 1.0f;
    v->spm = fm_expf(-1.0f / ((kick ? 0.075f : 0.028f) * SR));
    v->sme = 1.0f;
    v->smm = fm_expf(-1.0f / (0.135f * SR));
    v->sr1 = model == SPH_PIPE ? 1.31f + color * 6.0f : model == SPH_BOOM ? 0.60f + color * 4.2f : 0.47f + color * color * 7.6f;
    v->sr2 = 1.31f + color * 11.17f;
    v->sr3 = 2.07f + (1.0f - color) * 15.73f;
    v->sbase = hz / SR;
    v->ph = 0.0f;
    v->sm1 = 0.0f;
    r = noise(&v->rng) * 0.12f * SPH_IT;              /* a little phase variation: no machine gun */
    v->sm2 = r < 0.0f ? r + 1.0f : r;
    r = noise(&v->rng) * 0.08f * SPH_IT;
    v->sm3 = r < 0.0f ? r + 1.0f : r;
    v->sat = v->sfz = v->snz = v->sfl = v->sfb = v->sch = 0.0f;
    v->scd = (int16_t)(1 + (int)(crush * crush * 31.0f));
    v->scc = 0;
    v->scl = crush >= 0.005f ? fm_exp2f(15.0f - crush * 12.0f) : 0.0f;
    v->scs = v->scl > 0.0f ? 1.0f / v->scl : 0.0f;
    v->sctl = 0;
    v->inc = v->sbase * (v->ssk != 0.0f ? fm_clampf(fm_exp2f(v->ssk), 18.0f / hz, 18000.0f / hz) : 1.0f);
    v->sdi = 0.0f;
    v->env2 = 0.0f;
}
/* drive 58: Sophie's curve (its units 66, a gain of 5.95), and the gain that brings a full output back to 1 */
#define SPH_DG 5.95f
#define SPH_DN 1.14600f
static __attribute__((noinline)) void sophie_render(drumline_t *d, dvoice_t *v, float *t, int m)
{
    (void)d;
    const int model = v->smodel, kick = v->skick, shaped = model >= SPH_PIPE;
    const int need_m2 = kick || model <= SPH_SPLIT, need_m3 = !kick && (model == SPH_STACK || model == SPH_SPLIT);
    const float color = v->scol, metal = v->smet, fbk = v->sfbk, sk = v->ssk, r1 = v->sr1, r2 = v->sr2, r3 = v->sr3;
    /* the voice is made at half the rate (22.05 kHz): each step two samples' worth (the envelopes' multipliers
     * squared, the phases two increments), the output between two steps their mean (digisophie's way); the
     * low-pass and the gain at the full rate, after */
    const float base = v->sbase, k = v->k * v->k, pm = v->spm * v->spm, mm = v->smm * v->smm, g = v->g * 0.24f;
    float pm16 = v->spm * v->spm;
    const float fbgain = fbk * (2.0f + metal * 10.0f) * SPH_IT, m2gain = metal * 2.5f * SPH_IT, m2sq = metal * metal * SPH_IT;
    const float crl = v->scl, crs = v->scs;
    float env = v->env, pe = v->spe, me = v->sme, att = v->sat, fz = v->sfz, nz = v->snz, fl = v->sfl, fb = v->sfb;
    float c = v->ph, inc = v->inc, di = v->sdi, m1p = v->sm1, m2p = v->sm2, m3p = v->sm3, ch = v->sch, y = v->slast;
    int i, ctl = v->sctl, cc = v->scc, cd = v->scd > 1 ? (v->scd + 1) / 2 : 1, tog = v->stog;
    uint32_t rng = v->rng;
    pm16 *= pm16;
    pm16 *= pm16;
    pm16 *= pm16;                                     /* (pm^16: 16 samples on) */
    for (i = 0; i < m; i++) {
        float o;
        if (tog) {                                    /* the second sample of the step: the step's own */
            o = y;
            tog = 0;
        } else {
            float bright, m1, m2 = 0.0f, m3 = 0.0f, idx, out, inc2;
            if (ctl == 0) {                           /* the sweep: the pitch 16 samples (8 steps) on, ramped to */
                float target = sk != 0.0f ? base * fm_clampf(fm_exp2f(sk * pe * pm16), 18.0f / (base * SR), 18000.0f / (base * SR)) : base;
                di = (target - inc) * (1.0f / (SPH_CTL / 2));
                ctl = SPH_CTL / 2;
            }
            ctl--;
            env *= k;
            pe *= pm;
            me *= mm;
            att += (1.0f - att) * 0.163775f;          /* (Sophie's 0.085 a sample, two of them) */
            bright = shaped ? me : pe;
            inc += di;
            inc2 = inc + inc;
            c += inc2;
            if (c >= 1.0f) c -= fm_floorf(c);
            m1p += inc2 * r1;
            if (m1p >= 1.0f) m1p -= fm_floorf(m1p);
            m1 = sin_t_any(m1p + fz * fbgain);
            if (need_m2) {
                m2p += inc2 * r2;
                if (m2p >= 1.0f) m2p -= fm_floorf(m2p);
                m2 = sin_t_any(m2p + m1 * m2gain);
            }
            if (need_m3) {
                m3p += inc2 * r3;
                if (m3p >= 1.0f) m3p -= fm_floorf(m3p);
                m3 = sin_t_any(m3p);
            }
            idx = m2sq * (2.0f + 24.0f * (0.25f + bright * 0.75f));   /* the FM depth, turns */
            if (kick) {                               /* a sine body, folded a little, a quiet FM texture */
                float body = sin_t_any(c), folded = sin_t_any(body * (1.0f + color * 2.2f) * SPH_IT);
                float tex = sin_t_any(c + m2 * (0.18f + fbk * 1.35f) * SPH_IT);
                nz += (noise(&rng) - nz) * 0.32f;
                out = body * (0.86f - color * 0.08f) + folded * (0.14f + color * 0.08f) + tex * metal * 0.18f + nz * pe * (0.012f + metal * 0.035f);
            } else
                switch (model) {
                default:                              /* FUSE: two modulators in series */
                    out = sin_t_any(c + idx * (m2 * 0.72f + m1 * 0.28f));
                    break;
                case SPH_STACK:
                    out = (sin_t_any(c + idx * 0.62f * m1) + 0.55f * sin_t_any(c * 0.501f + idx * 0.35f * m2) +
                           0.32f * sin_t_any(c * 1.997f + idx * 0.22f * m3)) * 0.56f;
                    break;
                case SPH_SPLIT:
                    out = 0.62f * sin_t_any(c + idx * m1) + 0.38f * sin_t_any(c * 1.003f - idx * 0.71f * m2) + 0.18f * m3;
                    break;
                case SPH_PIPE: {                      /* an FM carrier and an inharmonic ring */
                    float body = sin_t_any(c + idx * m1), rm = 0.3125f + metal * 0.5f + bright * 0.125f;
                    out = (body * (1.0f - rm) + body * m1 * rm) * 1.25f;
                    break;
                }
                case SPH_BOOM: {                      /* a clean fundamental, a metallic skin */
                    float em = 0.0625f + metal * bright * 0.5f;
                    out = sin_t_any(c) * (1.0f - em) + sin_t_any(c + idx * m1) * em;
                    break;
                }
                case SPH_SHARD:                       /* a 12-bit wavetable (32 steps) and noise */
                    nz += (noise(&rng) - nz) * (0.02f + color * 0.35f);
                    out = sin_t_any(fm_floorf(c * 32.0f) * (1.0f / 32.0f) + idx * 0.55f * m1) * (0.85f - metal * 0.25f) +
                          nz * metal * 0.42f * (shaped ? bright : 1.0f);
                    break;
                }
            fz = sph_clip(out * 1.4f);                /* the feedback (Raw) */
            out *= env * att;
            if (crl > 0.0f) {                         /* sample and hold (its count in steps), then fewer bits */
                if (cc <= 0) {
                    ch = out;
                    cc = cd;
                }
                cc--;
                out = fm_floorf(ch * crl + 0.5f) * crs;
            }
            out = sph_clip(out * SPH_DG) * SPH_DN;
            o = (y + out) * 0.5f;                     /* between the last step and this one */
            y = out;
            tog = 1;
        }
        fl += 0.95f * fb;                             /* the low-pass, last (CUTOFF 100), at the full rate */
        fb += 0.95f * (o - fl - fb);
        t[i] = fl * g;
    }
    v->ph = c;
    v->inc = inc;
    v->sdi = di;
    v->sm1 = m1p;
    v->sm2 = m2p;
    v->sm3 = m3p;
    v->spe = pe;
    v->sme = me < 1e-6f ? 0.0f : me;
    v->sat = att;
    v->sfz = fz;
    v->snz = nz;
    v->sfl = fm_flush(fl);
    v->sfb = fm_flush(fb);
    v->sch = ch;
    v->slast = y;
    v->scc = (int16_t)cc;
    v->sctl = (uint8_t)ctl;
    v->stog = (uint8_t)tog;
    v->rng = rng;
    v->env = env;
}
/* clang: digisophie's core, its controls from the knobs (pitch the note; model, sweep, feedback, fold on the
 * second page) */
static void clang_start(dvoice_t *v, float note, const float *kn, const uint8_t *k2, int vel)
{
    float hz = dl_midi_hz(note);
    v->dp.phase_inc = (uint16_t)fm_clampf(hz * (65536.0f / SR), 8.0f, 24576.0f);   /* (digitakt.c's units) */
    v->dp.color = (uint8_t)(kn[0] * 127.0f + 0.5f);
    v->dp.metal = (uint8_t)(kn[1] * 127.0f + 0.5f);
    v->dp.model = (uint8_t)(k2[0] & 3u);
    v->dp.sweep = (int8_t)((int)k2[1] - 64);
    v->dp.feedback = k2[2];
    v->dp.velocity = (uint8_t)vel;
    v->dfold = k2[3];
    v->dtrig = 1;
    ds_voice_init(&v->ds);
}

static void dl_partials(dvoice_t *v, const float *hz, float ratio, uint32_t bias)
{
    for (int i = 0; i < 6; i++) {
        v->mi[i] = (uint32_t)(hz[i] * ratio * (4294967296.0f / SR));
        v->mp[i] = v->rng * ((uint32_t)i * 0x3C6EF372u + bias);
    }
}
/* the hat's six squares (v->hsq: a bit each, high), each the top bit of its phase: a pitch of a few hundred Hz turns one
 * over every 50 samples or so, so they are counted from turn to turn and not a sample at a time. v->mn: the samples until
 * each turns; v->mp: its phase then */
static inline uint32_t sq_next(uint32_t p, uint32_t inc)   /* steps of inc from phase p to where its top bit turns */
{
    const uint32_t low = p & 0x7FFFFFFFu;
    if (inc - 1u < 0x80000000u)                       /* (1 .. half a turn: past the top of this half, once) */
        return (0x7FFFFFFFu - low) / inc + 1u;
    return inc ? low / (0u - inc) + 1u : 0x7FFFFFFFu;   /* (over half a turn: as many steps back, past its bottom) */
}
#define BITS3 0x32212110u                             /* the bits set in 0 .. 7, a digit each */
static void sq_start(dvoice_t *v)
{
    int i;
    v->hsq = 0;
    for (i = 0; i < 6; i++) {
        const uint32_t n = sq_next(v->mp[i], v->mi[i]);
        v->hsq |= (v->mp[i] >> 31) << i;
        v->mp[i] += n * v->mi[i];
        v->mn[i] = n - 1u;                            /* (the first sample is a step on already) */
    }
}
static void dl_drop(dvoice_t *v, float pda, float pdk_sec)
{
    v->pda = pda;
    v->pd = 1.0f;
    v->pdk = dec_k(pdk_sec);
}
/* the hit itself, on a voice already chosen: with_lag = the envelope's delay applies (not on a loop's
 * restart) */
static void start(drumline_t *d, dvoice_t *v, int sound, int vel, int pitch_semi, int flags, int with_lag)
{
    const uint8_t *par = d->par, *p = par + TP_DRUM(sound, 0);
    const dm_spec_t *sp;
    int model = p[DP_MODEL] % NDM, i;
    float k1, k2, k3, k4, dec, hz = 0.0f, semi = (float)pitch_semi;
    float rnd_key = (float)p[DP_RANDOM] * (1.0f / 127.0f), rnd_trk = (float)par[TP_S] * (1.0f / 127.0f);
    float rnd = fm_minf(1.0f, rnd_key + rnd_trk);
    float lscale = fm_exp2f(((float)par[TP_R] - 64.0f) * (1.0f / 32.0f));   /* length: 0.25x .. 4x */
    sp = &SPEC[model];
    if (v->model != model || !v->on)                  /* it leaves its string or its 909 slot (also one choked while
                                                       * waiting) */
        slot_leave(d, v, (int)(v - d->v));
    {   /* the voice's constant part: the gains start at the chunk's first control read */
        uint32_t rng = v->rng;
        uint8_t line = v->line, d9s = v->d9s;
        const int vi = (int)(v - d->v);
        int keep_line = v->on && v->model == DM_RESO && model == DM_RESO && line < NRESO && holds(&dl_lown[line], d, vi);
        int keep_9 = v->on && v->model == model && DM_IS909(model) && d9s < N909 && holds(&d9_own[d9s], d, vi);
        uint8_t *z = (uint8_t *)v;
        uint32_t n;
        for (n = 0; n < sizeof *v; n++)
            z[n] = 0;
        v->rng = rng;
        v->line = keep_line ? line : 0;
        v->on = 1;
        v->sound = (uint8_t)sound;
        v->model = (uint8_t)model;
        v->mode = (uint8_t)(p[DP_MODE] % NPM);
        v->held = (uint8_t)(v->mode == PM_GATED || v->mode == PM_LOOP);
        v->hvel = (uint8_t)vel;
        v->hpitch = (int8_t)fm_clampf(semi, -127.0f, 127.0f);
        v->hflags = (uint8_t)flags;
        if (!keep_line && model == DM_RESO) {         /* a string: a free one, else the oldest owner's (any kit's) */
            int li = slot_claim(dl_lown, NRESO, 1, d, vi);
            v->line = (uint8_t)li;
            for (i = 0; i < RESO_LEN; i++)
                dl_line[li][i] = 0;
        }
        if (DM_IS909(model))                          /* a 909 hit: its slot again, else a free one, else the oldest */
            v->d9s = (uint8_t)(keep_9 ? d9s : slot_claim(d9_own, N909, 0, d, vi));
    }
    k1 = knob(p, 0, model == DM_KICK ? rnd_key : rnd, &v->rng);
    k2 = knob(p, 1, rnd, &v->rng);
    k3 = knob(p, 2, rnd, &v->rng);
    k4 = knob(p, 3, rnd, &v->rng);
    dec = sp->dec_lo * fm_powf(sp->dec_hi / sp->dec_lo, k2) * lscale;
    if (flags & HF_SHORT)
        dec = fm_minf(dec, 0.06f);
    if (flags & HF_LONG)
        dec *= 4.0f;
    v->env = 1.0f;
    v->k = dec_k(dec);
    v->env2 = 1.0f;
    v->k2 = v->k;
    v->g = (float)vel * (1.0f / 127.0f) * sp->trim;   /* the velocity: a gain; the chunk adds volume / pan */
    /* the track envelope: lag = the start waits 0..60 ms (and the key's own lag, another 0..60), attack = a
     * fade-in of 0..100 ms */
    v->wait = with_lag ? (int32_t)((float)(par[TP_A] + p[DP_LAG]) * (0.060f / 127.0f) * SR) : 0;
    {   /* the key's envelope: attack, hold, decay (off at 127) */
        float a = key_secs(p[DP_ATTACK]) * SR, hd = key_secs(p[DP_HOLD]) * SR;
        float dk = p[DP_DECAY] >= 127 ? 0.0f : fm_maxf(key_secs(p[DP_DECAY]), 0.001f);
        if (model == DM_SAMPLE && (flags & HF_SHORT))
            dk = dk > 0.0f ? fm_minf(dk, 0.06f) : 0.06f;   /* a short step: as the models' 60 ms */
        if (flags & HF_LONG)
            dk *= 4.0f;
        v->eatt = a;
        v->ehold = a + hd;
        v->edec = dk > 0.0f ? -6.9078f / (fm_maxf(dk, 0.001f) * SR) : 0.0f;
        v->eg = a > 0.0f ? 0.0f : 1.0f;
        {   /* the filter's own: a rise, a fall (127: the key's) */
            const uint8_t *q = par + TP_DFE(sound, 0);
            v->fea = q[DFE_A];
            v->fed = q[DFE_D];
            v->feg = v->fea ? 0u : 65535u;
        }
    }
    {
        float at = (float)par[TP_D] * (0.100f / 127.0f) * SR;
        v->att = at < 1.0f ? 1.0f : 0.0f;
        v->attk = at < 1.0f ? 0.0f : 1.0f / at;
    }

    switch (model) {
    case DM_KICK:                                     /* a sine falling from punch x its pitch over ~30 ms;
                                                       * punch = the drop, the click and the drive; tone = the
                                                       * body's low-pass and the click's band (the beater: noise
                                                       * band-passed after the low-pass, so a dark kick still
                                                       * has its attack) */
        hz = dl_pitch_hz(16.0f, k1 * 2.5f, semi);
        dl_drop(v, 1.0f + 5.0f * k3, 0.025f + 0.03f * k3);
        v->k2 = dec_k(0.004f);                        /* the click: a 4 ms noise burst */
        v->a = 1.0f + 2.0f * k3;                      /* drive */
        v->b = 1.0f * k3;                             /* click level */
        v->c1 = lp_c(200.0f * fm_exp2f(6.0f * k4));
        v->c2 = lp_c(800.0f + 1200.0f * k4);          /* the click: noise in a band (the beater: a high-pass, two */
        v->c3 = lp_c(2500.0f + 5000.0f * k4);         /* low-passes, all with tone), after the body's low-pass */
        break;
    case DM_SNARE:                                    /* two sines (1 : 1.58) over band-passed noise: wires =
                                                       * the wires' share, punch = the drop and the drive */
        hz = dl_pitch_hz(90.0f, k1 * 1.8f, semi);
        v->inc2 = hz * 1.58f / SR;
        dl_drop(v, 0.2f + 1.0f * k4, 0.012f);
        v->k2 = dec_k(dec * 0.5f);                    /* the body falls faster than the wires */
        v->a = (1.0f - 0.6f * k3) * (1.0f + 1.5f * k4);   /* body drive */
        v->b = 0.15f + 1.1f * k3;                     /* the wires */
        reso_set(v, 3400.0f, 5000.0f);                /* the wires: bright, wide (they sat at 2 kHz, 2.5 wide: dull) */
        break;
    case DM_HIHAT: {                                  /* metal: noise (left) to the six squares and their
                                                       * ring-mod (right); focus: the high-passed shimmer (left)
                                                       * to a bandpass focus (right) */
        float ratio = fm_exp2f((k1 - 0.73f) * 2.0f + semi * (1.0f / 12.0f));
        dl_partials(v, METAL_HZ, ratio, 0u);
        sq_start(v);
        v->pdk = lp_c(3000.0f * fm_sqrtf(ratio));    /* the high-passes' coefficient (no pitch drop here) */
        v->k2 = dec_k(0.003f);                        /* a touch of click at the start */
        v->a = k3;
        v->b = k4;
        reso_set(v, 7000.0f * fm_sqrtf(ratio), 1500.0f);
        v->g *= 1.0f + 0.5f * k4;
        break;
    }
    case DM_CLAP:                                     /* four bursts, spread = their spacing and their
                                                       * length, then a tail (its level and its band) */
        hz = dl_pitch_hz(400.0f, k1 * 2.3f, semi);
        v->k2 = dec_k(0.005f + 0.015f * k3);
        v->cnt = (int32_t)((0.005f + 0.012f * k3) * SR);
        v->a = (float)v->cnt;
        v->bursts = 3;
        v->b = 0.25f + 0.9f * k4;                     /* the tail's level */
        reso_set(v, hz, 900.0f + 600.0f * k4);
        break;
    case DM_SHAKER:                                   /* differenced noise (no lows) through a broad band high
                                                       * up (color 3.2 .. 9.7 kHz), a short fade-in (swell),
                                                       * then a softer second grain (return = how soon) */
        hz = dl_pitch_hz(3200.0f, k1 * 1.6f, semi);
        v->k2 = dec_k(0.0005f + 0.0145f * k3);        /* the swell: 0.5 .. 15 ms */
        v->cnt = (int32_t)((0.008f + 0.06f * (1.0f - k4)) * SR);   /* the grain back: 8 .. 68 ms */
        v->bursts = 1;
        v->a = 0.0f;                                  /* the last noise sample (the difference) */
        reso_set(v, hz, hz * 1.1f);
        break;
    case DM_TAMB: {                                   /* jingles: six high partials (jingle = how long they
                                                       * ring, their share) and a high-passed noise (hiss = its share and
                                                       * its ring-out); tone = brightness */
        float ratio = fm_exp2f((k1 - 0.73f) * 0.8f + semi * (1.0f / 12.0f));
        dl_partials(v, JINGLE_HZ, ratio, 0x9E3779B9u);
        v->c1 = lp_c(2500.0f * fm_exp2f(1.5f * k1));
        v->k2 = dec_k(fm_maxf(0.01f, dec * (0.15f + 0.85f * k3)));   /* the partials */
        v->k = dec_k(fm_maxf(0.01f, dec * (0.1f + 0.9f * k4)));      /* the noise */
        v->a = 0.35f + 0.65f * k4;                    /* the noise's share */
        v->b = 0.3f + 0.7f * k3;                      /* the partials' share */
        break;
    }
    case DM_RESO: {                                   /* a noise burst into a Karplus-Strong string: bright =
                                                       * the loop's damping, pluck = the burst's length,
                                                       * level and brightness */
        float len;
        hz = dl_pitch_hz(60.0f, k1 * 4.0f, semi);
        len = SR / hz;
        if (len > (float)(RESO_LEN - 2))
            len = (float)(RESO_LEN - 2);
        if (len < 4.0f)
            len = 4.0f;
        v->len = (int32_t)len;
        v->fr = len - (float)v->len;
        v->fb = fm_exp2f(-9.966f / (dec * hz));       /* -60 dB after dec seconds of round trips */
        if (v->fb > 0.999f)
            v->fb = 0.999f;
        v->damp = 0.15f + 0.85f * k3;                 /* the loop's low-pass: bright */
        v->k2 = dec_k(fm_maxf(0.004f, (1.5f + 3.0f * k4) * len / SR));
        v->a = 0.5f + 0.5f * k4;                      /* the burst's level */
        v->c1 = lp_c(2000.0f * fm_exp2f(3.0f * k4));  /* and its brightness */
        v->pk = 1.0f;
        break;
    }
    case DM_CONGA:                                    /* a pitch slide (slide: how far and how fast) with a
                                                       * second partial, through a soft clip (drive) */
        hz = dl_pitch_hz(90.0f, k1 * 1.8f, semi);
        v->inc2 = hz * 2.4f / SR;
        dl_drop(v, 0.1f + 1.4f * k3, 0.004f + 0.02f * k3);
        v->k2 = dec_k(dec * 0.35f);
        v->a = 1.0f + 7.0f * k4;                      /* drive */
        v->b = 0.25f + 0.5f * k3;                     /* the partial's share */
        v->c1 = 1.0f / (1.0f + 0.6f * k4);            /* the drive's level compensation */
        break;
    case DM_TOM:                                      /* a sine sweeping down (sweep = how far, rate = how
                                                       * fast: the syndrum), a little filtered noise */
        hz = dl_pitch_hz(50.0f, k1 * 2.5f, semi);
        dl_drop(v, 3.0f * k3, 0.5f * fm_exp2f(-4.6f * k4));
        v->k2 = dec_k(0.03f);
        v->c1 = lp_c(1500.0f);
        break;
    case DM_SAMPLE: {                                 /* a sample of the bank: pitch about its own rate, start,
                                                       * reverse (from its end back to the start) */
        int idx = p[DP_K1] < smp_slots() ? p[DP_K1] : smp_slots() - 1;
        const smp_t *sm = smp_get_far(idx);   /* (drumline_hit runs from RAM: sample.h) */
        v->sidx = (uint8_t)idx;
        v->sci = sc_claim(d, (int)(v - d->v));
        v->k = v->k2 = 1.0f;                          /* (its length is the sample's: the env only chokes) */
        v->env2 = 0.0f;
        if (!sm) {                                    /* an empty slot: nothing, the voice ends at once */
            v->env = 0.0f;
            break;
        }
        {   /* the pitch knob (40..88: +-24 semitones), its random a fifth of the others', the hit's transpose */
            float st = fm_clampf(knob(p, 1, rnd * 0.2f, &v->rng) * 127.0f - 64.0f, -24.0f, 24.0f) + semi;
            v->inc = fm_minf(((float)sm->rate / SR) * fm_exp2f(st * (1.0f / 12.0f)), 4.0f);
        }
        v->w = (int32_t)(fm_minf(k3, 0.99f) * (float)sm->n);   /* the start */
        v->a = (p[DP_K4] & 1u) ? -1.0f : 1.0f;
        v->len = v->a > 0.0f ? v->w : (int32_t)sm->n - 1;
        v->fr = 0.0f;
        break;
    }
    case DM_XKICK: case DM_XSNARE: case DM_XHAT: case DM_XCLAP: case DM_XTOM: case DM_XRIM: case DM_XFM:
    case DM_XNOISE: {
        const uint8_t *px = par + TP_DRUMX(sound, 0);
        const int8_t *map = XMAP[model - DM_XKICK];
        float xp[NXP], kv[8] = {k1, k2, k3, k4, (float)px[0] * (1.0f / 127.0f), (float)px[1] * (1.0f / 127.0f),
                                (float)px[2] * (1.0f / 127.0f), (float)px[3] * (1.0f / 127.0f)};
        for (i = 0; i < NXP; i++)
            xp[i] = (float)XFIX[i];
        for (i = 0; i < 8; i++)
            if (map[i] >= 0)
                xp[map[i]] = kv[i] * (map[i] == XP_PITCH ? 127.0f : 100.0f);
        x_start(v, model, xp[XP_PITCH] + semi, xp[XP_DECAY], xp[XP_TONE], xp[XP_SWEEP], xp[XP_NOISE], xp[XP_FM],
                xp[XP_DRIVE], lscale, flags);
        break;
    }
    case DM_909KICK: case DM_909SNARE: case DM_909TOM: case DM_909RIM: case DM_909CLAP:
    case DM_909CH: case DM_909OH: case DM_909RIDE: case DM_909CRASH: {
        /* 9W9's 909 (dsp/d909.c) in the voice's slot: its knobs 0..1, a list knob (the tom's size, a shape) as the
         * key holds it, unrandomised; its own lengths; the velocity a gain (v->g), env only the choke's */
        static const uint8_t LIST[ND9] = {0x40, 0x20, 0x28, 0x04, 0x08, 0x08, 0x08, 0x08, 0x08};   /* bit i: a list */
        const uint8_t *px = par + TP_DRUMX(sound, 0);
        const int w = model - DM_909KICK;
        float kn[7];
        for (i = 0; i < 7; i++) {
            int raw = i < 4 ? p[DP_K1 + i] : px[i - 4];
            kn[i] = LIST[w] >> i & 1 ? (float)raw * (1.0f / 127.0f) : i == 0 ? k1 : i == 1 ? k2 : i == 2 ? k3
                  : i == 3 ? k4 : (float)raw * (1.0f / 127.0f);
        }
        d909_start(&d9_slot[v->d9s], w, kn, semi, lscale, (flags & HF_SHORT ? D9_F_SHORT : 0) |
                                                         (flags & HF_LONG ? D9_F_LONG : 0), v->rng);
        v->k = 1.0f;
        v->env2 = 0.0f;
        break;
    }
    case DM_SOPHIE: {
        float kn[2] = {k3, k4};
        sophie_start(v, fm_clampf(k1 * 127.0f + semi, 0.0f, 127.0f), dec, kn, par + TP_DRUMX(sound, 0));
        break;
    }
    case DM_CLANG: {                                  /* the length: the key's envelope (env / k), as the
                                                       * Digitakt's AMP was digisophie's */
        float kn[2] = {k3, k4};
        clang_start(v, fm_clampf(k1 * 127.0f + semi, 0.0f, 127.0f), kn, par + TP_DRUMX(sound, 0), vel);
        v->g = sp->trim;                              /* (the velocity: the core's own, into its soft clip) */
        v->env2 = 0.0f;
        break;
    }
    case DM_FM: {                                     /* 2-op: stepped pitch, mod = the index and the
                                                       * modulator's ratio, feedback = the modulator's
                                                       * self-modulation */
        float steps = fm_floorf(k1 * 48.0f + 0.5f) + semi;
        hz = 55.0f * fm_exp2f(steps * (1.0f / 12.0f));
        v->inc2 = hz * (1.0f + 3.0f * k3) / SR;
        v->pda = 1.2f * k3;                           /* the index in turns, falling with env2 */
        v->k2 = dec_k(dec * 0.4f);
        v->a = 0.4f * k4;
        break;
    }
    }
    if (model < DM_SAMPLE)
        v->inc = hz / SR;
}

#ifdef PLAT_HOST
uint32_t (*drumline_host_clock)(void);           /* (the simulator's profiler: each key's time, drumline.h) */
uint32_t drumline_host_cost[DL_NSOUND][2];
#define DHC_T(v) uint32_t v = drumline_host_clock ? drumline_host_clock() : 0
#define DHC_ADD(k, j, v) do { if (drumline_host_clock) drumline_host_cost[k][j] += drumline_host_clock() - (v); } while (0)
#else
#define DHC_T(v)
#define DHC_ADD(k, j, v)
#endif
void drumline_hit(drumline_t *d, int sound, int vel, int pitch_semi, int short_gate, int long_tail)
{
    const uint8_t *p;
    dvoice_t *v;
    int mode, i;
    if (sound < 0 || sound >= DL_NSOUND)
        return;
    if (vel < 1) vel = 1;
    if (vel > 127) vel = 127;
    drumline_hitv[sound] = (uint8_t)(vel >= 127 ? 255 : vel * 2);
    p = d->par + TP_DRUM(sound, 0);
    mode = p[DP_MODE] % NPM;
    if (mode >= PM_CHOKE1)                            /* a choke group: the others of the group go */
        for (i = 0; i < NDVOICE; i++)
            if (d->v[i].on && d->v[i].mode == mode && d->v[i].sound != sound)
                fade_out(&d->v[i]);
    v = alloc(d, sound);
    {
        DHC_T(t0);
        start(d, v, sound, vel, pitch_semi, (short_gate ? HF_SHORT : 0) | (long_tail ? HF_LONG : 0), 1);
        DHC_ADD(sound, 1, t0);
    }
}


/* the x models' sample loop pieces */
#define XRISE(n, na) ((n) > 0 ? 1.0f - (float)(n) * (1.0f / (float)(na)) : 1.0f)
static inline float x_shape(float x, float a, float nrm)        /* the waveshaper's curve (its input clamped) */
{
    return tanh_r(fm_clampf(x, -1.0f, 1.0f) * a) * nrm;
}
#define XDC_R 0.99786534f             /* the DC blocker: 15 Hz (drums.js: a 15 Hz high-pass) */
static inline float x_tri(float ph)                             /* Web Audio's triangle: from 0, rising */
{
    float q = ph + 0.25f;
    if (q >= 0.5f)
        q -= 1.0f;
    return 4.0f * fm_fabsf(q) - 1.0f;
}
/* a square's polyBLEP at an edge (phase p, increment i, 2^32 a turn) */
static inline float x_blep(uint32_t p, uint32_t i)
{
    if (p < i) {
        float x = (float)p / (float)i;
        return x + x - x * x - 1.0f;
    }
    if (p > 0u - i) {
        float x = -(float)(0u - p) / (float)i;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}
/* a square's band-limiting, added to its naive + 1 or - 1: 0 but on the samples beside its edges (x_squares) */
static __attribute__((noinline)) float x_blep_pair(uint32_t p, uint32_t i)
{
    return x_blep(p, i) - x_blep(p ^ 0x80000000u, i);
}
/* Shared waveshaper + 15 Hz DC blocker + gain stage for x-models (DM_XHAT/XKICK/XSNARE/XFM). */
static __attribute__((noinline)) void x_post(float *t, int m, float sa, float sn, float *dxp, float *dyp, float g)
{
    float dx = *dxp, dy = *dyp;
    for (; m > 0; m--, t++) {
        const float y = x_shape(*t, sa, sn), o = y - dx + XDC_R * dy;
        dx = y;
        dy = o;
        *t = o * g;
    }
    *dxp = dx;
    *dyp = fm_flush(dy);
}
#define XWRAP2(ph) do { if ((ph) >= 0.5f || (ph) < -0.5f) (ph) -= fm_floorf((ph) + 0.5f); } while (0)   /* (an FM'd
                                                                                 * phase may move a turn or more) */

/* ---- the x models, 32 samples at most a call (voice_fn): each part of the sound a pass of its own over t[], few enough
 * values in each to stay in the registers. env / k: the gate (a choke), env2 / k2: layer 1. Each returns with env 0 when its
 * layers have all faded (the voice ends) ---- */
/* a layer's rise at the hit: cnt samples of it left, of 1 / s */
static __attribute__((noinline)) void x_rise(float *t, int m, int32_t cnt, float s)
{
    int i;
    for (i = 0; i < m; i++)
        t[i] *= 1.0f - (float)(cnt - i) * s;
}
static __attribute__((noinline)) float x_gain(float *t, int m, float e, float k)
{
    for (; m > 0; m--, t++) {
        e *= k;
        *t *= e;
    }
    return e;
}
/* how many of m samples come before a glide's end: left of it, its factor mul a sample (then it is held: x 1) */
static inline int x_glide_run(int32_t *left, float *mul, int m)
{
    int n = *left;
    if (n <= 0) {
        *mul = 1.0f;
        return m;
    }
    n = n < m ? n : m;
    *left -= n;
    return n;
}
/* oscillator 1 (o 0: ph, xm1, xn1, at the level env2) or 2 (o 1: xph2, xm2, xn2, xe[0]), its level falling or (stand) not:
 * a sine, written, or a triangle, added */
static __attribute__((noinline)) void x_wave(dvoice_t *v, int o, int tri, float *t, int m, int stand)
{
    float *const osc = o ? &v->xph2 : &v->ph, *const lv = o ? &v->xe[0] : &v->env2;   /* (the phase, then its step) */
    const float k = stand ? 1.0f : o ? v->xk[0] : v->k2;
    float ph = osc[0], inc = osc[1], e = *lv, mul = o ? v->xm2 : v->xm1;
    while (m > 0) {
        int n = x_glide_run(o ? &v->xn2 : &v->xn1, &mul, m);
        m -= n;
#define P(op, wave) do { inc *= mul; ph += inc; WRAP(ph); e *= k; *t++ op wave(ph) * e; } while (--n > 0)
        if (tri)
            P(+=, x_tri);
        else
            P(=, sin_t);
#undef P
    }
    osc[0] = ph;
    osc[1] = inc;
    *lv = e;
}
/* a sine whose frequency a second one moves, by a depth (xe[0]) falling on its own; at a falling level, written */
static __attribute__((noinline)) float x_fm(dvoice_t *v, float *t, int m, float e, float k)
{
    float mul = v->xm1, ph = v->ph, inc = v->inc, ph2 = v->xph2, dep = v->xe[0];
    const float inc2 = v->xinc2, kd = v->xk[0];
    while (m > 0) {
        int n = x_glide_run(&v->xn1, &mul, m);
        m -= n;
        for (; n > 0; n--) {
            const float mo = sin_t(ph2);
            inc *= mul;
            ph2 += inc2;
            WRAP(ph2);
            e *= k;
            *t++ = sin_t(ph) * e;
            ph += inc + dep * mo;                 /* the carrier's frequency, modulated in Hz */
            XWRAP2(ph);
            dep *= kd;
        }
    }
    v->ph = ph;
    v->inc = inc;
    v->xph2 = ph2;
    v->xe[0] = dep;
    return e;
}
/* drums.js's noise, at a level that stands */
static __attribute__((noinline)) void x_noise(float *n, int m, uint32_t *rng, float e)
{
    uint32_t r = *rng;
    for (; m > 0; m--, n++)
        *n = xnoise(&r) * e;
    *rng = r;
}
static uint32_t x_noise_skip(uint32_t r, int m)
{
    if (m == 32)
        return r * XN_A32 + XN_C32;
    for (; m > 0; m--)
        r = r * XN_A + XN_C;
    return r;
}
/* the filters (xsvf_set): the low-pass in place; the high-pass and the band of n[] at a falling level, added to t[] */
#define XSVF_IN(f) const float g = (f)->g, gk = (f)->gk, a1 = (f)->a1; float s1 = (f)->s1, s2 = (f)->s2, hp, bp, lp, v1, v2
#define XSVF(x) do { hp = ((x) - gk * s1 - s2) * a1; v1 = g * hp; bp = v1 + s1; s1 = bp + v1; v2 = g * bp; lp = v2 + s2; \
                     s2 = lp + v2; } while (0)
#define XSVF_OUT(f) do { (f)->s1 = s1; (f)->s2 = s2; } while (0)
static __attribute__((noinline)) void x_lp(xsvf_t *f, float *t, int m)
{
    XSVF_IN(f);
    for (; m > 0; m--, t++) {
        XSVF(*t);
        *t = lp;
    }
    XSVF_OUT(f);
}
static __attribute__((noinline)) float x_add(xsvf_t *f, int band, const float *n, float *t, int m, float e, float k)
{
    XSVF_IN(f);
    const float gb = gk - g;
#define P(y) for (; m > 0; m--, n++, t++) { e *= k; XSVF(*n * e); *t += y; }
    if (band)
        P(bp * gb)
    else
        P(hp)
#undef P
    XSVF_OUT(f);
    return e;
}
/* the hat's metal: a high-pass, then a band */
static __attribute__((noinline)) void x_metal(xsvf_t *f, float *t, int m)
{
    int o;
    for (o = 0; o < 2; o++, f++) {
        XSVF_IN(f);
        const float gb = gk - g;
        int i;
        for (i = 0; i < m; i++) {
            XSVF(t[i]);
            t[i] = o ? bp * gb : hp;
        }
        XSVF_OUT(f);
    }
}
/* a burst of noise long over: can what it still adds to t[] change a sample? Not with a level e under 1e-24, its high-pass's
 * states at 0 (x_flush: they were under 1e-20, and end this call so again: such an input brings them to 1e-22 at most), when
 * each sample is over 1e-12, 2^25 times what is added and more. Then 1, and its level is moved on */
static __attribute__((noinline)) int x_over(const xsvf_t *f, float *e, float k, const float *t, int m)
{
    float x = *e;
    fm_bits_t b, low;                                 /* (sizes compared as bits: the same order) */
    if (!(x < 1e-24f && f->s1 == 0.0f && f->s2 == 0.0f))
        return 0;
    low.f = 1.0f;
    for (; m > 0; m--, t++) {
        b.f = fm_fabsf(*t);
        low.u = b.u < low.u ? b.u : low.u;
        x *= k;
    }
    if (!(low.f > 1e-12f))
        return 0;
    *e = x;
    return 1;
}
static void x_flush(xsvf_t *f, int n)
{
    for (; n > 0; n--, f++) {
        f->s1 = fm_flush(f->s1);
        f->s2 = fm_flush(f->s2);
    }
}
/* the end of an x model: over (its layers under their floor), and a choke: the gate falls (it is 1 otherwise) */
static __attribute__((noinline)) void x_end(dvoice_t *v, float *t, int m, int over)
{
    float env = over ? 0.0f : v->env;
    const float k = v->k;
    int i;
    if (k != 1.0f)
        for (i = 0; i < m; i++) {
            t[i] *= env;
            env *= k;
        }
    v->env = env;
}

/* kick: a sine and a triangle through a low-pass, a high-passed click; snare: the same two the other way round, the wires in a
 * band and the snap high-passed, one noise; FM: a sine moved by a sine, a high-passed click */
static __attribute__((noinline)) void x_drum(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const int model = v->model, snare = model == DM_XSNARE, up = v->cnt < m ? v->cnt : m;
    float n[SUB], *const e = v->xe;
    int at = 0, len;
    (void)d;
    for (; at < m; at += len) {                       /* the rise at the hit (the levels stand), then the fall */
        const int rise = at < up;
        float *const p = t + at, *const q = n + at;
        len = rise ? up : m - at;
        if (model == DM_XFM)
            v->env2 = x_fm(v, p, len, v->env2, rise ? 1.0f : v->k2);
        else {
            x_wave(v, snare, 0, p, len, rise);
            x_wave(v, !snare, 1, p, len, rise);
        }
        if (snare || rise)
            x_noise(q, len, &v->rng, snare ? 1.0f : e[1]);
        if (rise) {
            x_rise(p, len, v->cnt, 1.0f / (float)XA_DRUM);
            x_rise(q, len, v->cnt, 1.0f / (float)XA_DRUM);
            v->cnt -= len;
        }
    }
    x_lp(&v->xf[0], t, m);
    for (at = 0; at < m; at += len) {
        const int rise = at < up;
        float *const p = t + at, *const q = n + at;
        len = rise ? up : m - at;
        if (snare) {
            e[1] = x_add(&v->xf[1], 1, q, p, len, e[1], rise ? 1.0f : v->xk[1]);
            if (rise || !x_over(&v->xf[2], &e[2], v->xk[2], p, len))
                e[2] = x_add(&v->xf[2], 0, q, p, len, e[2], rise ? 1.0f : v->xk[2]);
        } else if (rise)                              /* (its level: before the rise, above) */
            x_add(&v->xf[1], 0, q, p, len, 1.0f, 1.0f);
        else if (x_over(&v->xf[1], &e[1], v->xk[1], p, len))
            v->rng = x_noise_skip(v->rng, len);
        else {
            x_noise(q, len, &v->rng, 1.0f);
            e[1] = x_add(&v->xf[1], 0, q, p, len, e[1], v->xk[1]);
        }
    }
    x_post(t, m, v->xsa, v->xsn, &v->xdx, &v->xdy, v->g);
    x_flush(v->xf, 3);
    x_end(v, t, m, v->cnt == 0 && v->env2 < 2e-5f && e[1] < 2e-5f && (model == DM_XFM || e[0] < 2e-5f) &&
                       (!snare || e[2] < 2e-5f));
}

/* the hat's six squares (their sum: the naive ones counted, + 1 or - 1 each, and each one's band-limiting on the samples
 * beside its edges, added in their order) */
#define XHALF 0x7FFFFFFFu
static __attribute__((noinline)) void x_squares(dvoice_t *v, float *t, int m)
{
    uint8_t turn[6][SUB + 1];                         /* each one's turns: the first samples past them, then 255 */
    int8_t step[SUB + 1];
    int k, j, sum = 6;
    for (j = 0; j <= m; j++)
        step[j] = 0;
    for (k = 0; k < 6; k++) {
        const uint32_t p = v->hp[k], inc = v->hi[k];
        uint8_t *q = turn[k];
        int s = p >> 31 ? 2 : -2;
        uint32_t at = (XHALF - (p & XHALF)) / inc + 1u;
        sum -= (int)(p >> 31) * 2;
        while (at <= (uint32_t)m) {
            *q++ = (uint8_t)at;
            step[at] = (int8_t)(step[at] + s);
            s = -s;
            at += (XHALF - ((p + at * inc) & XHALF)) / inc + 1u;
        }
        *q = 255;
    }
    for (j = 0; j < m; j++) {
        sum += step[j];
        t[j] = (float)sum;
    }
    for (k = 0; k < 6; k++) {
        const uint32_t p = v->hp[k], inc = v->hi[k];
        const uint8_t *q = turn[k];
        int done = -1;
        if ((p ^ (p - inc)) >> 31) {                  /* (it turned at the last call's end) */
            t[0] += x_blep_pair(p, inc);
            done = 0;
        }
        for (; *q != 255; q++) {
            j = *q - 1;
            if (j != done)
                t[j] += x_blep_pair(p + (uint32_t)j * inc, inc);
            if (++j < m)
                t[j] += x_blep_pair(p + (uint32_t)j * inc, inc);
            done = j;
        }
        v->hp[k] = p + (uint32_t)m * inc;
    }
}
/* the hat: the squares through a high-pass and a band, and high-passed noise */
static __attribute__((noinline)) void x_hat(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const int up = v->cnt < m ? v->cnt : m;
    float n[SUB];
    (void)d;
    x_squares(v, t, m);
    if (up > 0) {
        x_gain(t, up, v->env2, 1.0f);
        x_rise(t, up, v->cnt, 1.0f / (float)XA_DRUM);
    }
    v->env2 = x_gain(t + up, m - up, v->env2, v->k2);
    x_metal(v->hf, t, m);
    if (up > 0) {
        x_noise(n, up, &v->rng, v->he);
        x_rise(n, up, v->cnt, 1.0f / (float)XA_DRUM);
        x_add(&v->hf[2], 0, n, t, up, 1.0f, 1.0f);
        v->cnt -= up;
    }
    x_noise(n, m - up, &v->rng, 1.0f);
    v->he = x_add(&v->hf[2], 0, n, t + up, m - up, v->he, v->hk);
    x_post(t, m, v->hsa, v->hsn, &v->hdx, &v->hdy, v->g);
    x_flush(v->hf, 3);
    x_end(v, t, m, v->cnt == 0 && v->env2 < 2e-5f && v->he < 2e-5f);
}

/* audio.js's voice (clap, tom, rim, noise): the sources, the low-pass, the shaper, the envelope */
static __attribute__((noinline)) void x_rim(dvoice_t *v, float *t, int m)   /* a triangle, gliding, and a sine */
{
    float ph = v->ph, inc = v->inc, ph2 = v->xph2;
    int i;
    for (i = 0; i < m; i++) {
        if (v->xn1 > 0) {
            inc *= v->xm1;
            v->xn1--;
        }
        t[i] = x_tri(ph) * 0.65f + sin_t(ph2) * 0.3f;
        ph += inc;
        WRAP(ph);
        ph2 += v->xinc2;
        WRAP(ph2);
    }
    v->ph = ph;
    v->inc = inc;
    v->xph2 = ph2;
}
/* the clap's noise, tt samples after the hit: three bursts 12 ms apart (each a 9 ms fall to 0.01), the tail from 38 ms */
static __attribute__((noinline)) void x_bursts(float *t, int m, uint32_t *rng, float lv, int32_t tt)
{
    int i;
    for (i = 0; i < m; i++, tt++) {
        float nl;
        if (tt >= 1676)
            nl = lv * 0.65f;
        else {
            const int32_t u = tt - (tt >= 1058 ? 1058 : tt >= 529 ? 529 : 0);
            nl = u < 397 ? lv + (0.01f - lv) * (float)u * (1.0f / 397.0f) : 0.01f;
        }
        t[i] = 0.0f + noise(rng) * nl;
    }
}
static __attribute__((noinline)) float x_shape_env(float *t, int m, float sa, float sn, float e, float k, float g)
{
    for (; m > 0; m--, t++) {
        e *= k;
        *t = x_shape(*t, sa, sn) * e * g;
    }
    return e;
}
static __attribute__((noinline)) void x_simple(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const int model = v->model, up = v->cnt < m ? v->cnt : m;
    int i;
    (void)d;
    if (model == DM_XTOM)
        x_fm(v, t, m, 1.0f, 1.0f);
    else if (model == DM_XRIM)
        x_rim(v, t, m);
    if (model == DM_XCLAP && v->xn2 < 1676) {
        x_bursts(t, m, &v->rng, v->xe[1], v->xn2);
        v->xn2 += m;
    } else {
        const float nl = model == DM_XCLAP ? v->xe[1] * 0.65f : v->xe[1];
        uint32_t rng = v->rng;
        if (model == DM_XTOM || model == DM_XRIM)
            for (i = 0; i < m; i++)
                t[i] += noise(&rng) * nl;
        else
            for (i = 0; i < m; i++)
                t[i] = 0.0f + noise(&rng) * nl;       /* (+ 0: a noise at no level is 0, never - 0) */
        v->rng = rng;
    }
    x_lp(&v->xf[0], t, m);
    if (up > 0) {
        x_shape_env(t, up, v->xsa, v->xsn, v->env2, 1.0f, 1.0f);
        x_rise(t, up, v->cnt, 1.0f / (float)XA_SIMPLE);
        x_gain(t, up, v->g, 1.0f);
        v->cnt -= up;
    }
    v->env2 = x_shape_env(t + up, m - up, v->xsa, v->xsn, v->env2, v->k2, v->g);
    x_flush(v->xf, 1);
    x_end(v, t, m, v->cnt == 0 && v->env2 < 1e-4f);
}
/* clang, m samples: digisophie's core (its 24 kHz pairs, its fold), times the key's length (env / k) */
static __attribute__((noinline)) void clang_render(drumline_t *d, dvoice_t *v, float *t, int m)
{
    (void)d;
    int32_t buf[SUB];
    int i;
    float env = v->env, k = v->k, g = v->g * (1.0f / 2147483648.0f);
    ds_voice_render(&v->ds, &v->dp, v->dtrig, buf, (uint32_t)m);
    v->dtrig = 0;
    ds_fold_block(buf, (uint32_t)m, v->dfold);
    for (i = 0; i < m; i++) {
        t[i] = (float)buf[i] * env * g;
        env *= k;
    }
    v->env = env;
}

#define D9_QUIET 1e-5f                                /* (-100 dB) */
#define D9_QUIET_N 1323                               /* (30 ms) */
/* ---- one voice, m samples (<= SUB) of mono into t[]: a function a model, the voice ending (drumline_render_kick)
 * once both its envelopes are under 1e-4 ---- */
typedef void voice_fn(drumline_t *d, dvoice_t *v, float *t, int m);
/* a kick's body, through its low-pass (the tone), x g. 0, and v as it was: a sample of it no larger than least */
static __attribute__((noinline)) int kick_body(dvoice_t *v, float *t, int m, float g, float least)
{
    const float k = v->k, k2 = v->k2, inc = v->inc, drive = v->a, c = v->c1, pdk = v->pdk, pda = v->pda;
    float ph = v->ph, env = v->env, env2 = v->env2, f1 = v->f1, pd = v->pd;
    fm_bits_t b, low;                                 /* (sizes compared as bits: the same order) */
    float *const e = t + m;
    low.u = 0x7F800000u;
    for (; t < e; t++) {
        pd *= pdk;
        ph += inc * (1.0f + pda * pd);
        WRAP(ph);
        f1 += c * (clip3(sin_t(ph) * env * drive) - f1);
        b.f = f1;
        b.u &= 0x7FFFFFFFu;
        low.u = b.u < low.u ? b.u : low.u;
        *t = f1 * g;
        env *= k;
        env2 *= k2;
    }
    if (!(low.f > least))
        return 0;
    v->pd = pd;
    v->f1 = f1;
    v->ph = ph;
    v->env = env;
    v->env2 = env2;
    return 1;
}
static __attribute__((noinline)) void v_kick(drumline_t *d, dvoice_t *v, float *t, int m)
{
    float env2 = v->env2, f2 = v->f2, f3 = v->f3, f4 = v->f4;
    const float g = v->g, k2 = v->k2, click = v->b, ch = v->c2, cl = v->c3, at = env2 * click;
    uint32_t rng = v->rng;
    int i;
    (void)d;
    /* past its click, the body alone: the click's band is at rest and its level is at or less, so each of its states stays
     * under that (and under 1e-20: fm_flush would leave them at 0), and a float stays as it is when what is added is less
     * than 2^-25 of it: unless the body comes nearer to 0 than 1e8 x at (some 1e-12 at most, not met yet) */
    if (f2 == 0.0f && f3 == 0.0f && f4 == 0.0f && at < 0.9e-20f && kick_body(v, t, m, g, at * 1e8f)) {
        if (m == 32)                                  /* (the noise it did not hear: the next hit's goes on from there) */
            rng = rng * XN_A32 + XN_C32;              /* (noise's generator is xnoise's) */
        else
            for (i = 0; i < m; i++)
                rng = rng * NOISE_A + NOISE_C;
        v->rng = rng;
        return;
    }
    kick_body(v, t, m, 1.0f, -1.0f);
    for (i = 0; i < m; i++) {                         /* and the click, in its band */
        const float n = noise(&rng) * env2 * click;
        f3 += cl * (n - f3);
        f4 += cl * (f3 - f4);
        f2 += ch * (f4 - f2);
        t[i] = (t[i] + f4 - f2) * g;
        env2 *= k2;
    }
    v->f2 = fm_flush(f2);
    v->f3 = fm_flush(f3);
    v->f4 = fm_flush(f4);
    v->rng = rng;
}
static __attribute__((noinline)) void v_hat(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const float era = v->a, nz = (1.0f - era) * NOISE_1, mt = era * 0.6f, rm = era * 0.4f;
    uint32_t turn = 0, sq = v->hsq;                   /* turn: bit 31 - i: a square turns at sample i; which: at[i] */
    uint8_t at[SUB];
    int i, o;
    (void)d;
    for (o = 0; o < 6; o++) {
        uint32_t n = v->mn[o];                        /* (up to 2^31, for a step of 1) */
        while (n < (uint32_t)m) {
            const uint32_t b = 0x80000000u >> n, p = v->mp[o], c = sq_next(p, v->mi[o]);
            at[n] = (uint8_t)((turn & b ? at[n] : 0) ^ 1u << o);
            turn |= b;
            v->mp[o] = p + c * v->mi[o];
            n += c;
        }
        v->mn[o] = n - (uint32_t)m;
    }
    {   /* the metal (it stands between two turns) and the noise, through two one-pole high-passes */
        const float c = v->pdk;
        float f1 = v->f1, f2 = v->f2;
        uint32_t rng = v->rng;
        for (i = 0;;) {
            const int e = turn ? __builtin_clz(turn) : m;
            const uint32_t cnt = (BITS3 >> 4 * (sq & 7u) & 7u) + (BITS3 >> 4 * (sq >> 3) & 7u);   /* (how many are high) */
            float x = (float)(int32_t)(6 - 2 * (int32_t)cnt) * (1.0f / 6.0f) * mt;
            x += (float)(int32_t)(1 - 2 * (int32_t)((sq ^ sq >> 3) & 1u)) * rm;   /* the ring-mod of two */
#define HP(j) do { \
        float y; \
        rng = rng * NOISE_A + NOISE_C; \
        y = x + (float)(int32_t)rng * nz; \
        f1 += c * (y - f1); \
        y -= f1; \
        f2 += c * (y - f2); \
        t[j] = y - f2; \
    } while (0)
            for (; i < e; i++)
                HP(i);
#undef HP
            if (!turn)
                break;
            sq ^= at[e];
            turn &= ~(0x80000000u >> e);
        }
        v->f1 = f1;
        v->f2 = f2;
        v->rng = rng;
        v->hsq = (uint8_t)sq;
    }
    {   /* the bandpass focus, the envelope with its click */
        const float c1 = v->c1, c2 = v->c2, c3 = v->c3, tone = v->b, k = v->k, k2 = v->k2, g = v->g;
        float f3 = v->f3, f4 = v->f4, env = v->env, env2 = v->env2;
        if (env2 < env * 1e-12f && k2 <= k)
            env2 = 0.0f;                              /* the click, too low to change the sum, and falling no slower */
#define FOCUS(j, a, b, e) (b = t[j] * c3 + c1 * a + c2 * b, t[j] = (t[j] + (b - t[j]) * tone) * (e) * g, env *= k)
        if (env2 == 0.0f)
            for (; m >= 2; m -= 2, t += 2) {
                FOCUS(0, f3, f4, env);
                FOCUS(1, f4, f3, env);
            }
        for (; m > 0; m--, t++) {
            float n;
            FOCUS(0, f3, f4, env + 0.5f * env2);
            n = f4; f4 = f3; f3 = n;
            env2 *= k2;
        }
#undef FOCUS
        v->f3 = fm_flush(f3);
        v->f4 = fm_flush(f4);
        v->env = env;
        v->env2 = env2;
    }
}
/* noise in a resonator's band (reso_set: c1 .. c3, states f1, f2), m samples into t. The noise's scale is
 * in c3: a power of two, so the products are the same */
#define BAND(j, a, b, x) (rng = rng * NOISE_A + NOISE_C, b = (x) * c3 + c1 * a + c2 * b, t[j] = b)
static __attribute__((noinline)) void noise_band(dvoice_t *v, float *t, int m)
{
    const float c1 = v->c1, c2 = v->c2, c3 = v->c3 * NOISE_1;
    float f1 = v->f1, f2 = v->f2;
    uint32_t rng = v->rng;
    for (; m > 0; m--, t++) {
        const float n = f1;
        BAND(0, f1, f2, (float)(int32_t)rng);
        f1 = f2;
        f2 = n;
    }
    v->f1 = f1;
    v->f2 = f2;
    v->rng = rng;
}
static __attribute__((noinline)) void v_snare(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const float g = v->g, k = v->k, k2 = v->k2, inc = v->inc, inc2 = v->inc2, pdk = v->pdk, pda = v->pda;
    const float body = v->a, snap = v->b;
    float ph = v->ph, ph2 = v->ph2, env = v->env, env2 = v->env2, pd = v->pd;
    float *const e = t + m;
    (void)d;
    noise_band(v, t, m);                              /* the wires */
    for (; t < e; t++) {
        float r = 1.0f + pda * pd, y;
        pd *= pdk;
        ph += inc * r;
        ph2 += inc2 * r;
        WRAP(ph);
        WRAP(ph2);
        y = clip3((sin_t(ph) * 0.6f + sin_t(ph2) * 0.4f) * env2 * body) + *t * env * snap;
        *t = y * g;
        env *= k;
        env2 *= k2;
    }
    v->pd = pd;
    v->ph = ph;
    v->ph2 = ph2;
    v->env = env;
    v->env2 = env2;
}
static __attribute__((noinline)) void v_clap(drumline_t *d, dvoice_t *v, float *t, int m)
{
    const float g = v->g, k = v->k, k2 = v->k2, tail = v->b;
    float env = v->env, env2 = v->env2;
    int32_t cnt = v->cnt, bursts = v->bursts;
    (void)d;
    noise_band(v, t, m);
    if (!bursts && env2 < tail * env * 1e-12f && k2 <= k)
        env2 = 0.0f;                                  /* the last burst, too low to change the sum with the tail, and
                                                       * falling no slower */
#define EV(j, e) (t[j] = t[j] * (e) * 0.45f * g, env *= k)
    if (!bursts && env2 == 0.0f) {
        for (; m > 0; m--, t++)
            EV(0, tail * env);
    } else
        while (m > 0) {
            int i, n = bursts && cnt <= m ? cnt - 1 : m;   /* up to the next burst (cnt >= 1: a gap is 5 ms or more) */
            for (i = 0; i < n; i++) {
                EV(i, env2 + tail * env);
                env2 *= k2;
            }
            t += n;
            m -= n;
            if (bursts)
                cnt -= n;
            if (m > 0) {                              /* the burst, on this sample: the next one a gap after it */
                cnt = (int32_t)v->a + 1;
                bursts--;
                env2 = 1.0f;
            }
        }
#undef EV
    v->cnt = cnt;
    v->bursts = bursts;
    v->env = env;
    v->env2 = env2;
}
static __attribute__((noinline)) void v_tom(drumline_t *d, dvoice_t *v, float *t, int m)
{
    int i;
    const float g = v->g, k = v->k, k2 = v->k2, inc = v->inc;
    float ph = v->ph, env = v->env, env2 = v->env2;
    uint32_t rng = v->rng;
    (void)d;
    float pd = v->pd, pdk = v->pdk, pda = v->pda, c = v->c1, f1 = v->f1;
    for (i = 0; i < m; i++) {
        float y;
        pd *= pdk;
        ph += inc * (1.0f + pda * pd);
        WRAP(ph);
        f1 += c * (noise(&rng) - f1);
        y = sin_t(ph) * env + f1 * env2 * 0.25f;
        t[i] = y * g;
        env *= k;
        env2 *= k2;
    }
    v->pd = pd;
    v->f1 = f1;
    v->ph = ph;
    v->env = env;
    v->env2 = env2;
    v->rng = rng;
}
/* the models that few songs play, one function for them all */
static __attribute__((noinline)) void render_voice(drumline_t *d, dvoice_t *v, float *t, int m)
{
    int i;
    float env = v->env, k = v->k, env2 = v->env2, k2 = v->k2, ph = v->ph, inc = v->inc, g = v->g;
    uint32_t rng = v->rng;
    switch (v->model) {
    case DM_SHAKER: {
        float c1 = v->c1, c2 = v->c2, c3 = v->c3, f1 = v->f1, f2 = v->f2, x1 = v->a;
        int32_t cnt = v->cnt, bursts = v->bursts;
        for (i = 0; i < m; i++) {
            float x = noise(&rng), n = (x - x1) * c3 + c1 * f1 + c2 * f2;
            x1 = x;
            f2 = f1;
            f1 = n;
            if (bursts && --cnt == 0) {               /* the shake back: a second grain, ~10 dB under the
                                                       * first, on top of what still sounds (never a gap) */
                bursts--;
                env = fm_maxf(env, 0.32f);
            }
            t[i] = n * env * (1.0f - env2) * g;
            env *= k;
            env2 *= k2;
        }
        v->cnt = cnt;
        v->bursts = bursts;
        v->f1 = f1;
        v->f2 = f2;
        v->a = x1;
        break;
    }
    case DM_TAMB: {
        uint32_t p0 = v->mp[0], p1 = v->mp[1], p2 = v->mp[2], p3 = v->mp[3], p4 = v->mp[4], p5 = v->mp[5];
        const uint32_t i0 = v->mi[0], i1 = v->mi[1], i2 = v->mi[2], i3 = v->mi[3], i4 = v->mi[4], i5 = v->mi[5];
        float c = v->c1, f1 = v->f1, f2 = v->f2, nz = v->a, mt = v->b;
        for (i = 0; i < m; i++) {
            uint32_t cnt;
            float x, y;
            p0 += i0; p1 += i1; p2 += i2; p3 += i3; p4 += i4; p5 += i5;
            cnt = (p0 >> 31) + (p1 >> 31) + (p2 >> 31) + (p3 >> 31) + (p4 >> 31) + (p5 >> 31);
            x = (float)(int32_t)(6 - 2 * (int32_t)cnt) * (1.0f / 6.0f) * env2 * mt;
            x += noise(&rng) * env * nz;
            f1 += c * (x - f1);                       /* two one-pole high-passes */
            y = x - f1;
            f2 += c * (y - f2);
            y -= f2;
            t[i] = y * g;
            env *= k;
            env2 *= k2;
        }
        v->mp[0] = p0; v->mp[1] = p1; v->mp[2] = p2; v->mp[3] = p3; v->mp[4] = p4; v->mp[5] = p5;
        v->f1 = f1;
        v->f2 = f2;
        break;
    }
    case DM_RESO: {
        int16_t *const line = dl_line[v->line < NRESO ? v->line : 0];
        int32_t w = v->w, len = v->len;
        float fr = v->fr, lp = v->lp, fb = v->fb, damp = v->damp, pk = 0.0f, bl = v->a, c = v->c1, f1 = v->f1;
        if (env2 > 1e-5f) {                           /* the strike still sounding */
            for (i = 0; i < m; i++) {
                int32_t r0 = (w - len) & (RESO_LEN - 1), r1 = (r0 - 1) & (RESO_LEN - 1);
                float a = (float)line[r0], b = (float)line[r1], y, x;
                y = (a + (b - a) * fr) * (1.0f / 16384.0f);
                lp += damp * (y - lp);                /* the loop's low-pass: the string darkens */
                f1 += c * (noise(&rng) - f1);         /* the strike: a burst, bright or soft */
                x = (f1 * env2 * bl + lp * fb) * 16384.0f;
                line[w] = (int16_t)(x > 32767.0f ? 32767.0f : x < -32767.0f ? -32767.0f : x);
                w = (w + 1) & (RESO_LEN - 1);
                t[i] = y * 1.4f * g;
                pk = fm_maxf(pk, fm_fabsf(y));
                env2 *= k2;
            }
        } else {                                      /* past -100 dB: the string rings on its own. The
                                                       * line holds |values| <= 32767, so |y| and the
                                                       * low-pass stay under 2 and lp * fb * 16384 fits an
                                                       * int16 without the clamp */
            for (i = 0; i < m; i++) {
                int32_t r0 = (w - len) & (RESO_LEN - 1), r1 = (r0 - 1) & (RESO_LEN - 1);
                float a = (float)line[r0], b = (float)line[r1], y;
                y = (a + (b - a) * fr) * (1.0f / 16384.0f);
                lp += damp * (y - lp);
                line[w] = (int16_t)(lp * fb * 16384.0f);
                w = (w + 1) & (RESO_LEN - 1);
                t[i] = y * 1.4f * g;
                pk = fm_maxf(pk, fm_fabsf(y));
            }
        }
        v->w = w;
        v->lp = fm_flush(lp);
        v->f1 = f1;
        v->pk = fm_maxf(pk, v->pk * 0.7f);            /* held over a period: a quiet stretch of the
                                                       * string is not its end */
        if (env2 < 1e-3f && v->pk < 1e-4f && v->age + (uint32_t)m > 4u * (uint32_t)v->len)
            v->on = 0;                                /* (its env stays at 1: this is its end) */
        break;
    }
    case DM_CONGA: {
        float pd = v->pd, pdk = v->pdk, pda = v->pda, ph2 = v->ph2, inc2 = v->inc2, p2g = v->b, drive = v->a;
        float comp = v->c1;
        for (i = 0; i < m; i++) {
            float r = 1.0f + pda * pd, y;
            pd *= pdk;
            ph += inc * r;
            ph2 += inc2 * r;
            WRAP(ph);
            WRAP(ph2);
            y = sin_t(ph) * env + sin_t(ph2) * env2 * p2g;
            t[i] = clip3(y * drive) * comp * g;
            env *= k;
            env2 *= k2;
        }
        v->pd = pd;
        v->ph2 = ph2;
        break;
    }
    case DM_FM: {
        float ph2 = v->ph2, inc2 = v->inc2, idx = v->pda, fb = v->a, mo = v->f1;
        for (i = 0; i < m; i++) {
            ph += inc;
            ph2 += inc2;
            WRAP(ph);
            WRAP(ph2);
            mo = sin_t_any(ph2 + mo * fb);               /* the modulator, with its own feedback */
            t[i] = sin_t_any(ph + mo * idx * env2) * env * g;
            env *= k;
            env2 *= k2;
        }
        v->ph2 = ph2;
        v->f1 = mo;
        break;
    }
    case DM_SAMPLE: {                                 /* the sample, interpolated, forward or backward */
        const int vi = (int)(v - d->v), ks = v->sci ? d->cs0 + v->sci - 1 : -1;
        smp_cache_t *const sc = v->sci && d->sc_owner[v->sci - 1] == vi ? &d->sc[v->sci - 1] : 0;
        const smp_t *sm = smp_get(v->sidx);           /* (0: the user bank is being rewritten: the voice stops) */
        int32_t pos = v->len;
        float fr = v->fr;
#if FM1B_SD
        if (sm && sc && ks >= 0) {                    /* a card sample past its start in flash: from its cache's stream */
            if (!sc->s && sc->w < 0)                  /* (a new hit: its cache just taken; forward only) */
                sc->st = (uint8_t)synth_cs_kit(ks, sm, v->a > 0.0f ? v->w : -1, inc);
            if (sc->st)
                cs_kit_live[ks] = 1;
        }
#else
        (void)ks;
#endif
        i = sm && sc && env > 0.0f ? smp_play(sc, sm, &pos, &fr, inc, v->a > 0.0f ? 1 : -1, v->w, (int32_t)sm->n, t, m) : 0;
        if (k == 1.0f) {
            float eg = env * g;
            for (int j = 0; j < i; j++)
                t[j] *= eg;
        } else
            for (int j = 0; j < i; j++) {
                t[j] *= env * g;
                env *= k;
            }
        if (i < m) {                                  /* its end (or its start, reversed): the voice ends */
            for (; i < m; i++)
                t[i] = 0.0f;
            env = 0.0f;
        }
        v->len = pos;
        v->fr = fr;
        env2 = 0.0f;
        break;
    }
    default: {                                        /* the 909's */
        d909_t *const nine = v->d9s < N909 && holds(&d9_own[v->d9s], d, (int)(v - d->v)) ? &d9_slot[v->d9s] : 0;
        float pk = 0.0f;
        if (!nine || !d909_render(nine, t, m))       /* (its slot taken, or the hit done: the voice ends) */
            env = 0.0f;
        for (i = 0; i < m; i++) {                     /* the velocity, and the choke's fade */
            t[i] *= g * env;
            env *= k;
            pk = fm_maxf(pk, fm_fabsf(t[i]));
        }
        v->d9q = pk < D9_QUIET ? (uint16_t)(v->d9q + m < 65535 ? v->d9q + m : 65535) : 0;
        if (v->d9q >= D9_QUIET_N)                     /* under -100 dB for 30 ms: done (9W9's countdown ran on to its
                                                       * end; a clap's gaps are shorter) */
            env = 0.0f;
        break;
    }
    }
    v->env = env;
    v->env2 = env2;
    v->ph = ph;
    v->rng = rng;
}
/* each model's function (render_voice: the rarer ones share it) */
enum { F_REST, F_KICK, F_SNARE, F_HAT, F_CLAP, F_TOM, F_XDRUM, F_XHAT, F_X, F_CLANG, F_SOPHIE };
static voice_fn *const VOICE[] = {
    [F_REST] = render_voice, [F_KICK] = v_kick, [F_SNARE] = v_snare, [F_HAT] = v_hat, [F_CLAP] = v_clap, [F_TOM] = v_tom,
    [F_XDRUM] = x_drum, [F_XHAT] = x_hat, [F_X] = x_simple, [F_CLANG] = clang_render, [F_SOPHIE] = sophie_render,
};
static const uint8_t VOICE_OF[NDM] = {
    [DM_KICK] = F_KICK, [DM_SNARE] = F_SNARE, [DM_HIHAT] = F_HAT, [DM_CLAP] = F_CLAP, [DM_TOM] = F_TOM,
    [DM_XKICK] = F_XDRUM, [DM_XSNARE] = F_XDRUM, [DM_XFM] = F_XDRUM, [DM_XHAT] = F_XHAT, [DM_XCLAP] = F_X, [DM_XTOM] = F_X,
    [DM_XRIM] = F_X, [DM_XNOISE] = F_X, [DM_CLANG] = F_CLANG, [DM_SOPHIE] = F_SOPHIE,
};

/* ---- the key's own stage: filter, drive, envelope, after the model ---- */
/* the key's envelope at t samples after the hit: a linear rise to the attack's end, flat to the hold's end,
 * then an exponential fall (none: decay off) */
static inline float key_env(const dvoice_t *v, float t)
{
    if (t < v->eatt)
        return t / v->eatt;
    if (t < v->ehold || v->edec == 0.0f)
        return 1.0f;
    return fm_expf(v->edec * (t - v->ehold));
}
/* the filter's envelope there, e the key's: its rise times the key's, or its own fall from the rise's end */
static float key_fenv(const dvoice_t *v, float t, float e)
{
    const float a = key_secs(v->fea) * SR;
    if (t < a)
        return t / a * (v->fed < 127 ? 1.0f : e);
    return v->fed < 127 ? fm_expf(-6.9078f * (t - a) / (fm_maxf(key_secs(v->fed), 0.001f) * SR)) : e;
}
/* m samples (<= SUB) of the voice's output in t[], in place (non-neutral keys: filter, drive, or envelope). */
static __attribute__((noinline)) void key_post_run(const uint8_t *p, dvoice_t *v, float *t, int m)
{
    int i, ft = p[DP_FTYPE] % NDF, filt = ft != DF_OFF, drv = p[DP_DRIVE] > 0;
    float e0 = v->eg, e1, de;
    if (ft != v->ftype) {                            /* another type: from rest */
        v->fz1 = v->fz2 = 0.0f;
        v->ftype = (uint8_t)ft;
    }
    const uint32_t t1 = v->age;                      /* (since the hit began, after the lag: these m counted) */
    if (!filt && !drv && v->eatt == 0.0f && v->edec == 0.0f)
        return;
    e1 = key_env(v, (float)t1);
    de = (e1 - e0) * (1.0f / (float)m);
    if (filt) {                                      /* a TPT state-variable section, its cutoff on the envelope */
        /* cutoff 50 Hz .. 20 kHz, the envelope's reach +-6 octaves, Q 0.5 .. 10 */
        const int own = v->fea || v->fed < 127;
        const float f0 = own ? (float)v->feg * (1.0f / 65535.0f) : e0, f1 = own ? key_fenv(v, (float)t1, e1) : e1;
        float oct = (float)p[DP_CUT] * (8.64385619f / 127.0f) + ((float)p[DP_FENV] - 64.0f) * (6.0f / 64.0f) * 0.5f * (f0 + f1);
        float hz = 50.0f * fm_exp2f(oct), g, a1, a2, a3, k = 2.0f * fm_exp2f((float)p[DP_RES] * (-4.3f / 127.0f));
        float z1 = 0.5f * v->fz1, z2 = v->fz2, d1, d2;   /* (z1 at half its value, what it meets doubled: the same
                                                  * numbers, an operation less; synth.c lp_run) */
        hz = hz > 0.45f * SR ? 0.45f * SR : hz < 20.0f ? 20.0f : hz;
        g = fm_tanf(FM_PI * hz / SR);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        d1 = 2.0f * a1;
        d2 = 2.0f * a2;
        for (i = 0; i < m; i++) {
            float x = t[i], v3 = x - z2, v1 = d1 * z1 + a2 * v3, v2 = z2 + d2 * z1 + a3 * v3;
            z1 = v1 - z1;
            z2 = 2.0f * v2 - z2;
            t[i] = ft == DF_LP ? v2 : ft == DF_HP ? x - k * v1 - v2 : k * v1;
        }
        v->fz1 = fm_flush(2.0f * z1);
        v->fz2 = fm_flush(z2);
        v->feg = (uint16_t)(f1 * 65535.0f + 0.5f);
    }
    if (drv) {                                       /* gain 1..16; a peak of 0.5 (a drum's, about) keeps its level */
        float d = (float)p[DP_DRIVE] * (1.0f / 127.0f), dg = 1.0f + 15.0f * d * d, mk = 0.5f / tanh_r(0.5f * dg);
        for (i = 0; i < m; i++)
            t[i] = tanh_r(t[i] * dg) * mk;
    }
    if (e0 != 1.0f || e1 != 1.0f) {
        float e = e0;
        for (i = 0; i < m; i++) {
            e += de;
            t[i] *= e;
        }
    }
    v->eg = e1;
    if (v->edec < 0.0f && (float)t1 > v->ehold && e1 < 1e-4f)
        v->on = 0;                                   /* the key's decay has run out: the voice ends */
}
static inline void key_post(const uint8_t *p, dvoice_t *v, float *t, int m)
{
    int ft = p[DP_FTYPE] % NDF;
    if (ft == DF_OFF && v->ftype == DF_OFF && !p[DP_DRIVE] && v->eatt == 0.0f && v->edec == 0.0f)
        return;
    key_post_run(p, v, t, m);
}

/* the key's volume in dB: 0 silent, 1..76 = -30..0 dB, 76..127 = 0..+20 dB */
static float volume_lin(int v)
{
    if (v <= 0)
        return 0.0f;
    if (v < VOL0)
        return fm_db2lin((float)(v - VOL0) * (30.0f / (float)(VOL0 - 1)));
    return fm_db2lin((float)(v - VOL0) * (20.0f / (float)(127 - VOL0)));
}

/* what a voice's gains are made of, but for its mute: the key's pan, volume and sends (0..127 each) */
static inline uint32_t ctl_key(const uint8_t *p)
{
    return p[DP_PAN] | (uint32_t)p[DP_VOLUME] << 8 | (uint32_t)p[DP_SEND1] << 16 | (uint32_t)p[DP_SEND2] << 24;
}
#define CTL_NONE 0xFFFFFFFFu                          /* (no key's; 0, as start() leaves it, is a volume of 0: gains of 0) */
/* the chunk's targets from the key's knobs p (key: ctl_key's): volume, pan, sends; ramped over m samples. A key muted at
 * the mixer (amute) fades out over ~5 ms, its output and its sends (v->mq: at once on a fresh voice). Once the gains stand
 * at their targets it is not called again until a knob or the mute moves (render: the same numbers, a ramp of 0) */
static __attribute__((noinline)) void control(const uint8_t *p, uint32_t key, dvoice_t *v, int m, uint32_t amute)
{
    float a = (float)p[DP_PAN] * (1.0f / 127.0f), lin, l, r, s1, s2, im;
    const int mt = amute >> v->sound & 1u ? 255 : 0, st = (m * 255 + 219) / 220;
    lin = volume_lin(p[DP_VOLUME]);
    if (v->age == 0)
        v->mq = (uint8_t)mt;
    else if (v->mq != mt)
        v->mq = (uint8_t)(mt ? (v->mq + st > 255 ? 255 : v->mq + st) : (v->mq - st < 0 ? 0 : v->mq - st));
    if (v->mq)
        lin *= (float)(255 - v->mq) * (1.0f / 255.0f);
    l = lin * fm_sin_turns(0.25f * (1.0f - a));       /* constant power: cos, sin of a quarter turn */
    r = lin * fm_sin_turns(0.25f * a);
    s1 = lin * (float)p[DP_SEND1] * (1.0f / 127.0f);
    s2 = lin * (float)p[DP_SEND2] * (1.0f / 127.0f);
    if (v->age == 0) {                                /* a fresh voice starts at its gains */
        v->gl = l; v->gr = r; v->gs1 = s1; v->gs2 = s2;
    }
    v->ctl = l == v->gl && r == v->gr ? key : CTL_NONE;
    im = 1.0f / (float)m;
    v->dgl = (l - v->gl) * im;
    v->dgr = (r - v->gr) * im;
    v->gs1 = s1;                                      /* the sends step: a send's zipper is buried in the effect */
    v->gs2 = s2;
}

/* ---- the dynamic filter ---- */
void drumline_filter(drumline_t *d, int type, int locut, int comp, int drive, int hicut)
{
    dynf_t *f = &d->f;
    float c = fm_clampf((float)comp * (1.0f / 127.0f), 0.0f, 1.0f);
    float dr = fm_clampf((float)drive * (1.0f / 127.0f), 0.0f, 1.0f);
    if (type != FT_DYNAMIC) {
        if (f->on) {                                  /* leaving: the states start clean next time */
            int i;
            for (i = 0; i < 8; i++)
                f->lo[i] = f->hi[i] = 0.0f;
            f->env = 0.0f;
            f->gain = 1.0f;
        }
        f->on = 0;
        return;
    }
    f->on = 1;
    f->lo_on = (uint8_t)(locut > 0);
    f->hi_on = (uint8_t)(hicut < 127);
    f->drv_on = (uint8_t)(drive > 0);
    /* low cut 20 Hz .. 2 kHz, hi cut 300 Hz .. 20 kHz; each one-pole's cutoff is raised a little so that
     * the pair in series is -3 dB at the frequency shown */
    f->lc = lp_c(20.0f * fm_exp2f((float)locut * (6.64f / 127.0f)) * 0.64f);
    f->hc = lp_c(300.0f * fm_exp2f((float)hicut * (6.06f / 127.0f)) * 1.55f);
    /* the compressor: the threshold falls to -24 dB, the ratio rises to 10:1, with make-up gain */
    f->thr = fm_db2lin(-24.0f * c);
    f->slope = 1.0f - 1.0f / (1.0f + 9.0f * c);
    f->makeup = fm_db2lin(18.0f * c);
    /* the drive: a tanh shape on the signal times 1..16 */
    f->drive = 1.0f + 15.0f * dr * dr;
    f->dcomp = 0.6f + 0.4f / f->drive;
}


/* a channel through the low cut (two one-poles' high-passes) or the hi cut (two low-passes), its states st[2] */
static __attribute__((noinline)) void dynf_lo(float c, float *st, float *x, int m)
{
    float a0 = st[0], a1 = st[1], y;
    for (; m > 0; m--, x++) {
        a0 += c * (*x - a0);
        y = *x - a0;
        a1 += c * (y - a1);
        *x = y - a1;
    }
    st[0] = fm_flush(a0);
    st[1] = fm_flush(a1);
}
static __attribute__((noinline)) void dynf_hi(float c, float *st, float *x, int m)
{
    float a0 = st[0], a1 = st[1];
    for (; m > 0; m--, x++) {
        a0 += c * (*x - a0);
        a1 += c * (a0 - a1);
        *x = a1;
    }
    st[0] = fm_flush(a0);
    st[1] = fm_flush(a1);
}
/* the highest |sample| of the pair: the bits without the sign, compared as integers (the same order as the floats') */
static inline float pair_peak(const float *l, const float *r, int m)
{
    fm_bits_t a, b;
    uint32_t p = 0;
#define PK1(j) (a.f = l[j], b.f = r[j], a.u &= 0x7FFFFFFFu, b.u &= 0x7FFFFFFFu, \
                p = a.u > p ? a.u : p, p = b.u > p ? b.u : p)
    for (; m > 0; m--, l++, r++)
        PK1(0);
#undef PK1
    a.u = p;
    return a.f;
}
static inline void gain_ramp(float *a, float *b, float g, float dg, int m)
{
    for (; m > 0; m--, a++, b++) {
        g += dg;
        *a *= g;
        *b *= g;
    }
}
/* the channels of ch (bits: L, R, send 1, send 2) through the cuts that are on */
static __attribute__((noinline)) void dynf_cuts(dynf_t *f, float *const *x, int m, uint32_t ch)
{
    int c;
    for (c = 0; c < 4; c++)
        if (ch >> c & 1u) {
            if (f->lo_on)
                dynf_lo(f->lc, f->lo + 2 * c, x[c], m);
            if (f->hi_on)
                dynf_hi(f->hc, f->hi + 2 * c, x[c], m);
        }
}
/* the compressor's gain (from g0 to g1 over the m samples) and the drive: the pair, then the sends */
static __attribute__((noinline)) void dynf_gain(const dynf_t *f, float *const *x, int m, uint32_t ch, float g0, float g1)
{
    const float dg = (g1 - g0) * (1.0f / (float)m);
    int i, c;
    for (c = 0; c < 4; c += 2) {
        float g = g0, *a = x[c], *b = x[c + 1];
        if (!(ch >> c & 3u))
            continue;
        if (f->drv_on) {
            float dv = f->drive, dc = f->dcomp;
            for (i = 0; i < m; i++) {
                g += dg;
                a[i] = tanh_r(a[i] * g * dv) * dc;
                b[i] = tanh_r(b[i] * g * dv) * dc;
            }
        } else
            gain_ramp(a, b, g, dg, m);
    }
}
static __attribute__((noinline)) void send_clear(float *p, uint32_t n)   /* a send's first writer finds zeros */
{
    for (; n; n--)
        *p++ = 0.0f;
}
#define ANY_S1 (1u << 16)                              /* (dynf_bus's any, past its 8 sub-blocks: a key sent to s1, to s2) */
#define ANY_S2 (1u << 17)
/* the bus of a call: n samples of the dry pair and its two sends (mono) through the filter, in place: the sends as the
 * pair (its cuts, the compressor's gain the pair's, the drive). A sub-block (<= SUB) at a time where a voice sounded
 * (any: a bit each) or the follower still rings. A channel of zeros stays so, a cut at rest and any gain leave it as
 * it is: a send no key wrote to, all four where no voice sounded. Returns the sends with something in them (1, 2) */
static __attribute__((noinline)) uint32_t dynf_bus(dynf_t *f, float *l, float *r, float *s1, float *s2, uint32_t n,
                                                   uint32_t any)
{
    const uint32_t cuts = f->lo_on | f->hi_on;
    uint32_t c, ch = 3u, all, i;
    for (i = 0; i < 2; i++)                           /* (a send with something in it, or in its cuts) */
        if ((any & ANY_S1 << i) || f->lo[4 + 2 * i] != 0.0f || f->lo[5 + 2 * i] != 0.0f || f->hi[4 + 2 * i] != 0.0f
            || f->hi[5 + 2 * i] != 0.0f) {
            ch |= 4u << i;
            if (!(any & ANY_S1 << i))
                send_clear(i ? s2 : s1, n);
        }
    all = ch;
    for (c = 0; c < n; c += SUB, any >>= 1) {
        const int m = (int)(n - c < SUB ? n - c : SUB);
        float pk = 0.0f, g0, g1, *x[4];
        if (!(any & 1u) && !(f->env > 1e-5f))
            continue;
        x[0] = l + c; x[1] = r + c; x[2] = s1 + c; x[3] = s2 + c;
        if (cuts)
            dynf_cuts(f, x, m, ch);
        /* the compressor: a peak follower (instant up, ~100 ms down, stepped per sub-block), the gain
         * ramped across the block */
        if ((any & 1u) || cuts)
            pk = pair_peak(l + c, r + c, m);
        if (pk > f->env)
            f->env = pk;
        else
            f->env += (pk - f->env) * (0.0073f * (float)m * (1.0f / 32.0f));
        g0 = f->gain;
        g1 = f->makeup;
        if (f->env > f->thr)
            g1 *= fm_exp2f(-f->slope * fm_log2f(f->env / f->thr));
        f->gain = g1;
        const int low = !(g1 >= 1e-4f);               /* (a signal gone wild, > +60 dB: the ramp's rounding may end it
                                                       * under 0, and a zero x that is -0: as they are) */
        if ((!((any & 1u) || cuts) && !low) || (!f->drv_on && g0 == 1.0f && g1 == 1.0f))
            continue;                                 /* (zeros, or x 1.0) */
        if (all >> 2 == 1u || all >> 2 == 2u) {       /* (one send: the gain takes the two together) */
            send_clear(all & 4u ? s2 : s1, n);
            all = 15u;
        }
        dynf_gain(f, x, m, all, g0, g1);
    }
    return ch >> 2;
}

/* ---- a sub-block's mix: m samples t (<= SUB) of a voice into the pair and the sends. What few hits need is out of the
 * loop in RAM, a call into the flash ---- */
/* the lag: how many of the m samples the hit still waits, as zeros at the start of t; m: all of them */
static __attribute__((noinline)) int mix_wait(dvoice_t *v, float *t, int m)
{
    int i, from = v->wait;
    if (from >= m) {
        v->wait -= m;
        return m;
    }
    v->wait = 0;
    for (i = 0; i < from; i++)
        t[i] = 0.0f;
    return from;
}
/* the track envelope's attack */
static __attribute__((noinline)) void mix_attack(dvoice_t *v, float *t, int m)
{
    float att = v->att, attk = v->attk;
    int i;
    for (i = 0; i < m; i++) {
        t[i] *= att;
        att += attk;
        if (att > 1.0f)
            att = 1.0f;
    }
    v->att = att;
}
/* the pair, its gains on the way */
static __attribute__((noinline)) void mix_ramp(dvoice_t *v, const float *t, float *pl, float *pr, int m)
{
    float gl = v->gl, gr = v->gr;
    const float dgl = v->dgl, dgr = v->dgr;
    int i;
    for (i = 0; i < m; i++) {
        const float x = t[i];
        gl += dgl;
        gr += dgr;
        pl[i] += x * gl;
        pr[i] += x * gr;
    }
    v->gl = gl;
    v->gr = gr;
}
/* the kicks again, alone (drumline_render_kick) */
static __attribute__((noinline)) void mix_kick(const float *t, float *pk, int m)
{
    int i;
    for (i = 0; i < m; i++)
        pk[i] += t[i] * 0.70710678f;
}
/* a voice that ended in the sub-block just mixed */
static __attribute__((noinline)) void voice_end(drumline_t *d, dvoice_t *v)
{
    slot_leave(d, v, (int)(v - d->v));
    if (v->held && v->mode == PM_LOOP)                /* loop: from the start again while held */
        start(d, v, v->sound, v->hvel, v->hpitch, v->hflags, 0);
}
/* one destination, and two (the pair, or both sends). In RAM: tools/ram_far.py */
static __attribute__((noinline)) void mix_1(const float *t, float *a, float ga, int m)
{
#define MX(j) (a[j] += t[j] * ga)
    for (; m > 0; m--, t++, a++)
        MX(0);
#undef MX
}
static __attribute__((noinline)) void mix_2(const float *t, float *a, float *b, float ga, float gb, int m)
{
    float x;
#define MX(j) (x = t[j], a[j] += x * ga, b[j] += x * gb)
    for (; m > 0; m--, t++, a++, b++)
        MX(0);
#undef MX
}

/* a voice at a time over the whole call, then the bus a sub-block at a time: on the FM-1 the models' code runs from
 * the flash through a small cache, and a sub-block at a time every voice's code came in again for each one (a kit of
 * five models taking turns forty times a block). Each sample's sum is the voices' in the same order as
 * before, the bus sees the same sub-blocks in the same order: the same output. The buffers start at 0 (the bus
 * filters l / r in place) */
uint32_t drumline_render(drumline_t *d, float *l, float *r, float *s1, float *s2, uint32_t n)
{
    return drumline_render_kick(d, l, r, s1, s2, 0, n);
}
uint32_t drumline_render_kick(drumline_t *d, float *l, float *r, float *s1, float *s2, float *kick, uint32_t n)
{
    uint32_t c, any = 0;
    int vi;
    for (vi = 0; vi < NDVOICE; vi++) {
        dvoice_t *v = &d->v[vi];
        for (c = 0; c < n && v->on; c += CR) {
            int m = (int)(n - c < CR ? n - c : CR), o;
            const uint8_t *const p = d->par + TP_DRUM(v->sound, 0);
            const uint32_t key = ctl_key(p);
            if (key != v->ctl || v->mq || (d->amute >> v->sound & 1u))
                control(p, key, v, m, d->amute);
            for (o = 0; o < m && v->on; o += SUB) {
                float t[SUB];
                int mm = m - o < SUB ? m - o : SUB, from = 0;
                float *pl = l + c + o, *pr = r + c + o, *p1 = s1 + c + o, *p2 = s2 + c + o;
                if (v->wait > 0) {                    /* lag: the hit has not started yet */
                    from = mix_wait(v, t, mm);
                    if (from == mm)
                        continue;
                }
                any |= 1u << ((c + (uint32_t)o) / SUB);
                {
                    DHC_T(t0);
                    VOICE[VOICE_OF[v->model]](d, v, t + from, mm - from);
                    v->age += (uint32_t)(mm - from);
                    if (v->env < 1e-4f && v->env2 < 1e-4f)
                        v->on = 0;
                    key_post(p, v, t + from, mm - from);
                    DHC_ADD(v->sound, 0, t0);
                }
                if (!(v->att == 1.0f && v->attk >= 0.0f))   /* (past its attack: x 1.0) */
                    mix_attack(v, t, mm);
                {   /* (a send at 0 adds only zeros; gains that stand: control's ramp is 0) */
                    const int steady = v->dgl == 0.0f && v->dgr == 0.0f;
                    if (v->gs1 != 0.0f && !(any & ANY_S1)) {
                        any |= ANY_S1;
                        send_clear(s1, n);
                    }
                    if (v->gs2 != 0.0f && !(any & ANY_S2)) {
                        any |= ANY_S2;
                        send_clear(s2, n);
                    }
                    if (steady)
                        mix_2(t, pl, pr, v->gl, v->gr, mm);
                    else
                        mix_ramp(v, t, pl, pr, mm);
                    if (v->gs1 != 0.0f && v->gs2 != 0.0f)
                        mix_2(t, p1, p2, v->gs1, v->gs2, mm);
                    else if (v->gs1 != 0.0f)
                        mix_1(t, p1, v->gs1, mm);
                    else if (v->gs2 != 0.0f)
                        mix_1(t, p2, v->gs2, mm);
                }
                if (kick && (v->sound == 0 || v->model == DM_KICK))   /* (the first key or a kick model, as the
                                                       * master's PUMP hears them) */
                    mix_kick(t, kick + c + o, mm);
                if (!v->on)
                    voice_end(d, v);
            }
        }
    }
    if (d->f.on)                                  /* the bus: the dynamic filter */
        return dynf_bus(&d->f, l, r, s1, s2, n, any);
    return any >> 16;
}

void drumline_amute(drumline_t *d, uint32_t keys) { d->amute = (uint16_t)keys; }
int drumline_sounding(const drumline_t *d)
{
    int i;
    for (i = 0; i < NDVOICE; i++)
        if (d->v[i].on)
            return 1;
    return 0;
}
int drumline_voices(const drumline_t *d)
{
    int i, n = 0;
    for (i = 0; i < NDVOICE; i++)
        n += d->v[i].on != 0;
    return n;
}
