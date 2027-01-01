/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 samples: the factory bank compiled into the image (build/gen/samples.h, tools/gen_samples.py, mono IMA
 * ADPCM at 22050 Hz) and the user bank in flash (200 KB over two windows, uploaded over USB with
 * tools/loom_samples.py), mono IMA ADPCM at each sample's own rate (4000..48000 Hz: the tool offers 11025, 16000,
 * 22050 and 32000), read in place (the user bank through the XIP plaintext window). One index space:
 * 0..SMP_NFACT-1 the factory samples, then SMP_NUSER user slots (empty ones play nothing).
 *
 * Every SMP_BLK samples a checkpoint holds the decoder's state, so a voice reads any sample through a
 * small cache (smp_cache_t, 80 bytes: a window of SMP_WIN + 1 decoded samples and the decoder's state after
 * it). Forward, the next window carries on from that state (32 IMA steps per 32 samples); backward or after
 * a jump (a loop, a start anywhere) it starts again from the window's checkpoint (33 to SMP_BLK + 1 steps). The
 * format and the user bank's layout: tools/sampleio.py.
 *
 * The user bank's windows (SMP_REG*): the data area from the projects' end to the panel calibration, and
 * fm1-base's extra window PLAT_XDATA1, in that order (until 0.19 a third, PLAT_XDATA0 0x93000..0x96FFF: the app's
 * since fm1.toml app_end = 0x97000; a bank made for the three windows, 216 KB, still plays when its data lies in
 * the first two: SMP_BANK_SIZE_OLD). An offset in the bank is
 * virtual: it runs through the windows end to end (0 = the header, at 0xC1000). A sample's checkpoints lie
 * in one window; its ADPCM may run on from one window into the next (once: smp_t adp2 / split). In the extra
 * window no sector holds an update record at 0xF00 (plat.h; tools/sampleio.py keeps "AT" from bytes
 * 0xF06..0xF07, the commit refuses a bank that has it there).
 *
 * Threads: smp_get / smp_at run in the audio interrupt; smp_user_drop / smp_user_scan in the main loop
 * (the upload). A drop makes every user sample vanish at once (smp_get returns 0 from then on: a voice
 * reading one stops) before the flash under them is erased. */
#pragma once
#include <stdint.h>

#define SMP_RATE 22050                    /* the factory samples' rate (a user sample states its own) */
#define SMP_RATE_MIN 4000u                /* a user sample's rate, Hz */
#define SMP_RATE_MAX 48000u
#ifndef SMP_BLK
#define SMP_BLK 128                       /* samples per checkpoint (a power of two): the factory set's, and a bank's
                                           * since version 3 (0.8; 64 before: the checkpoints' 11 % of the bytes
                                           * halved, a jump or a step backwards decoding up to 129 samples, not 65) */
#endif
#define SMP_BLK_V2 64                     /* a version 2 bank's (still read) */
#define SMP_WIN 32                        /* samples a cache window holds (and the next one's first) */
#define SMP_NUSER 32                      /* the user bank's slots (user 1 is index SMP_NFACT, as before) */
#define SMP_NFENT 13                      /* the bank's entries for the factory set (since 0.8: SMP_E_FACTORY; 13 since 0.19:
                                           * the texture after the breaks) */
#define SMP_NENT (SMP_NUSER + SMP_NFENT)  /* the bank's entries: the user slots and the factory set's */
#define SMP_NAME 12
#define SMP_NREG 2                        /* the bank's windows, in the order it fills them */
#define SMP_REG0 0xC1000u                 /* the data area after the projects, up to the calibration: 108 KB */
#define SMP_REG0_SIZE 0x1B000u
#define SMP_REG1 0xE5000u                 /* PLAT_XDATA1: 92 KB */
#define SMP_REG1_SIZE 0x17000u
#define SMP_BANK_SIZE (SMP_REG0_SIZE + SMP_REG1_SIZE)   /* 200 KB */
#define SMP_BANK_SIZE_OLD (SMP_BANK_SIZE + 0x4000u)     /* the size a bank before 0.19 was made for (216 KB: with
                                                         * PLAT_XDATA0), read when its data fits SMP_BANK_SIZE */
#define SMP_BANK_BASE SMP_REG0            /* flash offset of the bank's header */
#define SMP_BANK_HDR 2048u                /* the header; the data follows */
#define SMP_BANK_MAGIC 0x504D534Cu        /* "LSMP" */
#define SMP_BANK_VER 3u                   /* 3: a checkpoint every SMP_BLK (0.8); 2: every 64 (still read); 1: one
                                           * window at 0xCF000, 16 slots, 22050 Hz (no longer read) */
#define SMP_BANK_VER_OK(v) ((v) == 2u || (v) == 3u)
#define SMP_ENT0 64u                      /* the header's first entry */
#define SMP_ENT 40u                       /* bytes an entry */
#define SMP_HDR_USED (SMP_ENT0 + SMP_NENT * SMP_ENT)    /* 1824: what an upload stages */
#define SMP_E_FACTORY 0x01u               /* an entry's flags (byte 33): one of the factory set, installed in the bank
                                           * (the installer, the samples page): its factory row plays it, and it is
                                           * no user slot */
#define SMP_E_WT 0x02u                    /* an entry's flags: a wavetable (2026-11-27), not a sample: its data raw int8
                                           * frames of SMP_WT_N, 2..SMP_WT_FMAX of them (n: their bytes), no checkpoints;
                                           * jacquard's user tables (smp_wt), no user slot */
#define SMP_NWT 16                        /* the user wavetables jacquard lists (the bank's first SMP_NWT) */
#define SMP_WT_N 128                      /* a frame's samples (jacquard's own: wavetables.h WT_N) */
#define SMP_WT_FMAX 32
#define SMP_BREAK 12                      /* the factory break (tools/gen_samples.py): the slice engine's default */
#define SMP_NBREAK 4                      /* the breaks (the pack's: rows SMP_BREAK ..) */
#define SMP_TEXTURE 16                    /* tulle's texture (the bowl), after the breaks: the factory set's */
#define SMP_NFROWS (SMP_TEXTURE + 1)      /* the factory rows (samples.h SMP_NFACT) */
#define SMP_BARS_MAX 16                   /* a user entry's bars above this: not stated */

typedef struct {
    const uint8_t *adp;                   /* IMA ADPCM, the low nibble first */
    const uint8_t *adp2;                  /* from sample split on (a user sample running into the next window):
                                           * sample split + i is adp2's nibble i */
    const uint32_t *ck;                   /* a checkpoint a block: (predictor & 0xFFFF) | index << 16 */
    uint32_t n;                           /* samples */
    uint32_t split;                       /* where adp2 takes over (even; n: never) */
    uint32_t ls;                          /* its loop (le 0: none) */
    uint32_t le : 26, ncut : 6;           /* ncut: its own slices (0 none, else 2..SMP_NCUT: smp_cuts) */
    uint16_t rate;                        /* Hz: its root plays it at this rate */
    uint8_t root;                         /* the MIDI note it plays at its own rate (the slice engine: slice 1's) */
    uint8_t bars;                         /* a loop of this many bars (the slice engine follows the tempo with
                                           * it), 0: not stated */
    char name[SMP_NAME];
} smp_t;

typedef struct {
    int32_t w;                            /* the window's first sample (a multiple of SMP_WIN), -1 none */
    const smp_t *s;                       /* of this sample */
    int16_t pred;                         /* the decoder after the window's last sample (b[SMP_WIN]) */
    uint8_t idx;
    uint8_t st;                           /* the card build: its card stream + 1 (synth.c smp_cs: a voice's, a kit cache's), 0 none: a card
                                           * sample's frames past its start in flash come from it, when it plays this
                                           * sample */
    int16_t b[SMP_WIN + 1];               /* its samples and the next window's first */
} smp_cache_t;

/* a sample's own slice points (2026-11-30): an entry's byte 35 says how many slices (0: none), and their starts,
 * u16 fractions of the length (of 65536, little-endian, the first 0, then zeros to 4 bytes), lie right before its
 * checkpoints, in their window. Each slice is at least SMP_CUT_MIN samples, or smp_user_scan leaves them all out.
 * A version 2 bank and a wavetable have none; firmware before this ignores them */
#define SMP_NCUT 32u
#define SMP_CUT_MIN 64u
static inline const uint8_t *smp_cuts(const uint32_t *ck, uint32_t ncut)
{
    return (const uint8_t *)ck - ((2u * ncut + 3u) & ~3u);
}
/* slice points as they play: slice k's start at p[2k], p[2k + 1], n of them (slice 1's: a sample's
 * own is 0, a track's is in cuts_t's last place); n 0: none, even cuts */
typedef struct { const uint8_t *p; uint32_t n; } smp_pts_t;
/* where slice k of ns starts (k = ns: the end) in a length n, the sample's (s->n) or its picture's width: at its point
 * (read by the points' own count, whatever ns says), or even cuts. In 32 bits: floor(f * n / 65536) in two parts */
uint32_t smp_cut_at(smp_pts_t pt, uint32_t n, int ns, int k);
int cuts_valid(smp_pts_t pt, uint32_t n);        /* 2..SMP_NCUT of them, each slice SMP_CUT_MIN samples or more */

/* a track's own slice points (2026-11-30), in the project: a lane's values (pattern.h LANE_CUTS). v[0] the count, v[1]
 * the check of the sample they were made for (smp_check), then the starts as above, 0xFF past the last; slice
 * 1's in the last place with 31 slices or fewer (0xFFFF there, or 32 slices: 0). What is before it does not play */
typedef struct { uint8_t v[2 * SMP_NCUT]; } cuts_t;
#define SMP_NMAX (2u * SMP_BANK_SIZE)            /* no sample is longer: points not valid for this are for none */
uint8_t smp_check(const smp_t *s);               /* a hash of its name, length, rate, root and bars (projects hold it) */
/* which points a track plays at custom: its own (trk: its lane's values, 0 none) when they are made for the sample and
 * valid for it, else the sample's, else none (SL_NONE even slices). The one rule, for the voices and the pages */
enum { CUTS_EVEN, CUTS_SMP, CUTS_TRK };
int smp_from(const smp_t *s, const uint8_t *trk);
const uint8_t *smp_card_cuts(const smp_t *s);   /* a card sample's own points (its entry's: cstream.h cs_src_t cut) */
static inline smp_pts_t smp_pts(const smp_t *s, const uint8_t *trk, int from)
{
    smp_pts_t p = {0, 0};
    if (from == CUTS_TRK && trk) {
        p.p = trk;
        p.n = trk[0];
    } else if (from == CUTS_SMP && s->ncut) {
        p.p = s->ck ? smp_cuts(s->ck, s->ncut) : smp_card_cuts(s);   /* (a card sample: its file's cue markers) */
        p.n = s->ncut;
    }
    return p;
}
extern volatile uint16_t smp_gen;         /* moves with each bank read (smp_user_scan): other samples may have the same
                                           * numbers */
#ifdef PLAT_HOST
uint16_t smp_rev(int i);                  /* sample i's: smp_gen, 0 for one built in (none on the FM-1), which stays */
#else
static inline uint16_t smp_rev(int i) { (void)i; return smp_gen; }
#endif
/* an edit (the samples page's: loom_samples.js addCut, moveCut, removeCut, evenCuts) of c's slice k (from 0), for a
 * sample of n: split in half (ADD), its start moved by d of 65,536 as far as its neighbors let it (MOVE), joined to the
 * one before (REMOVE), or all d even slices (START). CE_OK, or why not (c is then not to be used) */
enum { CE_ADD = 1, CE_REMOVE, CE_MOVE, CE_START, CE_CLEAR, CE_RESET };   /* (CLEAR, RESET: ui.c cuts_change) */
enum { CE_OK, CE_SAME, CE_FIRST, CE_MIN, CE_MAX, CE_SHORT, CE_NOSMP, CE_LANES, CE_COUNT, CE_ROOM };
                                         /* nothing to change, slice 1 (not removed; not moved with 32 slices), two
                                          * slices, 32 (31 with slice 1 moved), too short; (ui.c) no sample, no
                                          * lane; RESET: another count than the points copied, no room there */
int cuts_edit(cuts_t *c, int what, int k, int d, uint32_t n);

extern const uint16_t smp_nslots;
int smp_dup(int i);                          /* (sample.c: a user slot a factory place shows) */
static inline int smp_slots(void) { return smp_nslots; }   /* factory + user slots: a knob's range (inline: the
                                                            * note-start code in RAM reads it: size_fns.py) */
int smp_factory(void);                    /* the factory samples */
int smp_wt_count(void);                  /* the bank's wavetables (0 while it is written) */
const int8_t *smp_wt(int k, int *frames, const char **name);   /* wavetable k's frames (SMP_WT_N each), 0: none */
const smp_t *smp_get(int i);              /* 0: nothing there (an empty user slot, the bank being written) */
extern const smp_t *(*volatile smp_get_far)(int i);   /* the same through a pointer: for the note-start code in
                                                         * RAM, which cannot call the flash directly (size_fns.py) */
const char *smp_name(int i);              /* "kick", an upload's name, "user 3" for an empty slot */
void smp_fill(smp_cache_t *c, const smp_t *s, int32_t w);     /* decode the window from sample w (a multiple of
                                                                 * SMP_WIN) into the cache */
static inline void smp_cache_reset(smp_cache_t *c)
{
    c->w = -1;
    c->s = 0;
    c->st = 0;
}
/* sample i (0 outside the sample), as a float -1..1 */
static inline float smp_one(smp_cache_t *c, const smp_t *s, int32_t i)
{
    if (i < 0 || (uint32_t)i >= s->n)
        return 0.0f;
    if (i - c->w >= SMP_WIN || i < c->w || c->s != s)
        smp_fill(c, s, i & ~(SMP_WIN - 1));
    return (float)c->b[i - c->w] * (1.0f / 32768.0f);
}
/* play: up to m samples into out[], linearly interpolated, from the position *pos + *fr stepping inc a
 * sample (dir +1 forward, -1 backward) while the position stays in [lo, hi) (clipped to the sample); returns
 * how many it wrote: fewer than m when the position left the range (the caller loops, bounces or ends).
 * *pos and *fr are left where it stopped */
static inline int smp_play(smp_cache_t *c, const smp_t *s, int32_t *pos, float *fr, float inc, int dir, int32_t lo,
                           int32_t hi, float *out, int m);
/* smp_play and smp_fill with h, a reader's own decoder history (6 int16, its validity in c->pred): a card sample's
 * windows read one after another carry on from it, stereo too (fm1-base cs_win_on: tulle's grains); 0 as without */
int smp_play_h(smp_cache_t *c, int16_t *h, const smp_t *s, int32_t *pos, float *fr, float inc, int dir, int32_t lo,
               int32_t hi, float *out, int m);
void smp_fill_h(smp_cache_t *c, const smp_t *s, int32_t w, int16_t *h);
static inline int smp_play(smp_cache_t *c, const smp_t *s, int32_t *pos, float *fr, float inc, int dir, int32_t lo,
                           int32_t hi, float *out, int m)
{
    return smp_play_h(c, 0, s, pos, fr, inc, dir, lo, hi, out, m);
}

#if FM1B_SD
/* the card build (docs/card/STREAMING.md): the user slots are samples on the SD card, played from their start in flash
 * and the rest streamed (dsp/cstream.h); such a slot's smp_t has no checkpoints (ck 0) and its cache entry in adp2
 * (fm1-base cards cs_ent_t: the file's cs_src_t, then its start: DD4 sectors or int16). smp_play and smp_fill (the kit, slice
 * and tulle) play that start, mono, and silence past it: a short sample is there whole */
#define SMP_CARD(s) ((s)->ck == 0 && (s)->adp2 != 0)
/* (main loop) user slot j as t, a card sample (t->n 0: silent, its name kept: the file missing), or empty (t 0) */
void smp_card_put(int j, const smp_t *t);
const void *smp_card_mips_of(int j);       /* slot j's copies at lower rates (fm1-base cards cse_mips_of), the render's */
#endif

/* the user bank's windows: flash offset, size and first virtual offset of window r */
static inline uint32_t smp_reg_off(int r) { return r == 0 ? SMP_REG0 : SMP_REG1; }
static inline uint32_t smp_reg_size(int r) { return r == 0 ? SMP_REG0_SIZE : SMP_REG1_SIZE; }
static inline uint32_t smp_reg_v(int r) { return r == 0 ? 0u : SMP_REG0_SIZE; }
/* the window of virtual offset v (-1: past the bank), *off its flash offset */
static inline int smp_reg_of(uint32_t v, uint32_t *off)
{
    for (int r = 0; r < SMP_NREG; r++)
        if (v - smp_reg_v(r) < smp_reg_size(r)) {
            *off = smp_reg_off(r) + (v - smp_reg_v(r));
            return r;
        }
    return -1;
}

/* the user bank */
void smp_user_attach(const uint8_t *const *reg);   /* where it reads: each window's first byte (the XIP window, RAM
                                                     * on the host; 0: none) */
int smp_user_scan(void);                  /* (re)read its header: the samples it holds, 0 = none / not valid */
void smp_user_drop(void);                 /* about to be rewritten: the user samples vanish now */
int smp_user_count(void);                 /* the bank's entries (the factory set's too) */
int smp_user_slots(void);                 /* the user slots filled (the entries not the factory set's) */
const smp_t *smp_entry(int i);            /* entry i, 0 .. smp_user_count() - 1 (0: none) */
uint32_t smp_user_bytes(void);            /* its data, bytes */
uint32_t smp_crc32(const uint8_t *p, uint32_t n);
uint32_t smp_crc32_more(uint32_t c, const uint8_t *p, uint32_t n);   /* on from c (start: 0) */
int smp_bank_crc(uint32_t len, uint32_t *crc);   /* the CRC of the bank's data, len bytes from SMP_BANK_HDR through
                                                  * the windows attached; 0 = done */
