/* SPDX-License-Identifier: MPL-2.0 */
/* An SFZ file's regions, read as a stream (sfz_feed: any block size, no whole file in RAM). The opcodes the multisample
 * engine plays: sample, lokey / hikey / key, lovel / hivel, pitch_keycenter, tune, transpose, volume, loop_mode,
 * loop_start / loop_end, offset, trigger, seq_length / seq_position, sw_last (with <control>'s sw_default), ampeg_*,
 * amp_veltrack, amplitude, amplitude_oncc1 / pitch_oncc1 / cutoff_oncc1, and <control>'s default_path; set_ccN and
 * set_hdccN, and through them volume_onccN, cutoff_onccN, amplitude_onccN, ampeg_*_onccN, pitch_onccN and tune_onccN at those values
 * (a converted DecentSampler file's knobs: their defaults); the filter (fil_type, cutoff, resonance, fil_keytrack,
 * fileg_*), the LFOs (pitchlfo_*, amplfo_*, fillfo_*: freq, depth) and pan. Headers <control>, <global>,
 * <master>, <group>, <region>: each scope's opcodes the default of the ones under it. #define and #include are left out
 * (a line starting with # is skipped). Each region is handed to the caller whole (sfz_cb), its sample's path joined
 * to the file's folder and default_path. Plain C, no FatFs: the caller reads the file. */
#pragma once
#include <stdint.h>

#define SFZ_PATH 240                       /* a region's sample path, with its 0 (as clib_rec_t's) */
#define SFZ_LINE 320                       /* the longest line read (a longer one cut there) */
#define SFZ_NO_LOOP 0xFFFFFFFFu

enum { SFZ_LOOP_FILE, SFZ_LOOP_NONE, SFZ_LOOP_ONESHOT, SFZ_LOOP_CONT, SFZ_LOOP_SUSTAIN };   /* loop_mode (FILE: not
                                           * said: the file's loop, if it has one, continuous) */
enum { SFZ_TRIG_ATTACK, SFZ_TRIG_RELEASE, SFZ_TRIG_FIRST, SFZ_TRIG_LEGATO };
enum { SFZ_FIL_NONE, SFZ_FIL_LP12, SFZ_FIL_LP24, SFZ_FIL_HP, SFZ_FIL_BP };   /* fil_type (NONE: not said) */

typedef struct {
    uint8_t lokey, hikey, lovel, hivel;
    uint8_t root;                          /* pitch_keycenter (key= sets it too); 60 by default */
    uint8_t loop;                          /* SFZ_LOOP_* */
    uint8_t trigger;                       /* SFZ_TRIG_* */
    uint8_t seq_len, seq_pos;              /* round robin: 1, 1 when not said */
    int8_t sw_last;                        /* its keyswitch, -1 none */
    int16_t cents;                         /* tune while parsing, tune + transpose * 100 at callback */
    float volume;                          /* dB */
    uint32_t offset;                       /* frames into the sample it starts */
    uint32_t ls, le;                       /* loop_start, loop_end (inclusive, as SFZ says), SFZ_NO_LOOP: the file's */
    float amp_a, amp_d, amp_s, amp_r;      /* ampeg_attack, _decay (s), _sustain (%), _release (s); -1: not said */
    float veltrack;                        /* amp_veltrack, % (100 by default) */
    float amp;                             /* amplitude, % (100 by default) */
    float cc1_amp, cc1_pitch, cc1_cut;     /* amplitude_oncc1 (%), pitch_oncc1 (cents), cutoff_oncc1 (cents) */
    uint8_t fil;                           /* fil_type (SFZ_FIL_*) */
    int16_t transpose;                     /* semitones, in the padding before cutoff */
    float cutoff, res, fil_keytrack;       /* Hz (-1: none said), dB, cents a key */
    float fil_a, fil_d, fil_s, fil_r, fil_depth;   /* fileg_attack, _decay (s), _sustain (%), _release (s), _depth
                                           * (cents); -1: not said (depth 0) */
    float plfo_hz, plfo_depth, plfo_delay; /* pitchlfo_freq, _depth (cents), _delay (s) */
    float alfo_hz, alfo_depth;             /* amplfo_freq, _depth (dB) */
    float flfo_hz, flfo_depth;             /* fillfo_freq, _depth (cents) */
    float pan;                             /* -100 .. 100 */
} sfz_region_t;

/* a region and its sample's whole path (the file's folder, default_path and sample=) */
typedef void (*sfz_cb)(void *u, const sfz_region_t *r, const char *path);
#define SFZ_SAMPLE 160                     /* sample= as written, with its 0 */

typedef struct {
    sfz_region_t sc[4];                    /* the scopes: global, master, group, region */
    int8_t level;                          /* the scope being read (-1: none yet, -2 <control>, -3 another) */
    uint8_t open;                          /* the scopes open (bit per level) */
    uint8_t cc[128];                       /* each CC's value as the file sets it (set_ccN, set_hdccN; 0 not set) */
    uint8_t cc_set[16];                    /* ... the ones it sets (a bit each) */
    int8_t sw_default;                     /* <control>'s / <global>'s sw_default, -1 none */
    char smp[2][SFZ_SAMPLE];               /* sample= of the group and the region scopes */
    uint8_t in_block;                      /* inside a block comment */
    char dir[SFZ_PATH];                    /* the .sfz's folder, with its "/" */
    char defpath[96];                      /* <control> default_path */
    char line[SFZ_LINE];
    char out[SFZ_PATH];                    /* the path handed to the callback */
    uint16_t nl;
    uint32_t regions;                      /* handed to the callback */
    sfz_cb cb;
    void *u;
} sfz_t;

/* p set to read the file at path (its folder taken from it), each region to cb */
void sfz_begin(sfz_t *p, const char *path, sfz_cb cb, void *u);
void sfz_feed(sfz_t *p, const char *b, uint32_t n);
void sfz_end(sfz_t *p);                    /* the last line and region: the regions' count in p->regions */
int sfz_note(const char *s);               /* a key: a number or a note name (c4 = 60, c#4, db4); -1 none */
