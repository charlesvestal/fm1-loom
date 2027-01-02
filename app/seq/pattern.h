/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 data model: tracks, patterns, steps, lanes (parameter locks), scenes and the song.
 *
 * Plain data, no pointers, so a pattern copies with an assignment and the project stores the bytes
 * (X0X's rule). The UI edits these in place from the main loop while the sequencer reads them in the
 * audio interrupt: every field the sequencer reads is a single byte or an aligned 32-bit word, so a
 * read never sees half a write. */
#pragma once
#include <stdint.h>
#include "../names.h"

/* The code keeps its first names; the screen and the manual say: AUX_BRAIN the conductor (COND), AUX_PUNCH the
 * throws (THROW), components (SC_*) tricks, the drumline engine the kit, the maestro player strum. */
#define NTRK 8                        /* instrument tracks 1-8 */
enum { AUX_BRAIN = NTRK, AUX_PUNCH, AUX_FX1, AUX_FX2, AUX_WEAVE, NALLTRK };   /* (WEAVE: its own steps, wvpat_t) */
#define NSEQT (AUX_PUNCH + 1)         /* sequenced tracks: 1-8, brain, punch */
#define NPATT 8                       /* patterns per track */
#define PAT_NONE 0xFF                 /* a scene's pattern for tracks 1..8: none, the track stopped (seq.c trk_off) */
#define NSTEP 256                     /* a pattern's most steps: 16 bars of 16 (format 37; before: 64) */
#define NBAR 4                        /* bars shown at once (a group of four: ui.bar / NBAR) */
#define WV_NSTEP 64                   /* the WEAVE track's steps (wvpat_t): 4 bars */
#define MOD_STEPS 256                 /* a MOD pattern's most steps (format 37; before: 64) */
#define SN 4                          /* a step's note bytes */
#define SNOTES 8                      /* notes a step may hold: up to SN are its bytes, more are packed in them (NOTES_WIDE) */
#define NKITM 4                       /* kit tracks a scene keeps sound mutes for (the first four kits) */
#define NSCENE 32                     /* two pages of the 16 white keys (OCT on Arrange and Song) */
#define NSONG 64                      /* scene slots in the song */
#define SONG_BARS 64                  /* the most bars a song slot plays */
#define NLANE 96                      /* parameter lock lanes (the whole project) */
#define NDRUM 11                      /* drumline keys: the black keys (a model instance each) */
#define KIT_NOTE0 36                  /* a kit's sounds over MIDI, in and out: sound i on its first note + i, C1 (36) up
                                       * unless the track sets another (synth.h TP_KNOTE, kit_note0) */
#define PPS 24                        /* ticks a step (a sixteenth at scale 1): nudge and lengths count in these */

/* step components: the OP-XY's 14, in the cheat sheet's order, then LOOM-8's flam (append only: saved with the
 * project); 0 = none. Values 0..8 = the black keys 1-9, 9 = black key 10 (random, where the OP-XY prints rnd). A step
 * carries up to two (comp / comp2). Defaults when a component is added (the notebook p. 139): SC_DEFAULT[]. */
enum { SC_NONE, SC_PULSE, SC_HOLD, SC_MULTIPLY, SC_VELOCITY, SC_RAMP_UP, SC_RAMP_DOWN, SC_RANDOM,
       SC_PORTAMENTO, SC_BEND, SC_TONALITY, SC_JUMP, SC_SKIP_LOCK, SC_SKIP_COMP, SC_SKIP, SC_FLAM, NSC };
static inline int sc_is_skip(int c) { return c >= SC_SKIP_LOCK && c <= SC_SKIP; }   /* (the flam is after them) */
#define SC_RANDOM_VAL 9
/* a trick's chance (#75): comp's and comp2's top three bits, 1..NTCOND one of the project's trick conditions (patterns_t
 * tcond: a step's COND_* each, any number of tricks sharing one), 0 always; the trick itself is SC_OF */
#define SC_OF(c) ((unsigned)(c) & 31u)
#define TC_OF(c) ((unsigned)(c) >> 5)
#define NTCOND 7
#define JUMP_LAST 69                       /* SC_JUMP's values run 0..69 (see below) */
extern const uint8_t SC_DEFAULT[NSC];      /* pulse 3 (= 4), hold 3, multiply 1, velocity 4, ramps 3, random 3,
                                            * portamento 3, bend 0, tonality 3, jump 3, skips 1, flam 3 (0-based
                                            * values) */
/* SC_FLAM: a grace hit on the step (a little over half its velocity, short), then the step's own hit 1..9 32nds of
 * a step later (values 0..8), random */
/* SC_PULSE / SC_HOLD: 1..9 repeats (the total count includes the original trigger), random
 * SC_MULTIPLY: 1..9 ratchets within the step, random
 * SC_VELOCITY: 4 8 16 32 64 100 112 127 0, random
 * SC_RAMP_* / SC_RANDOM: 2..6 pitch iterations across one octave (0..4), across three octaves (5..8), random:
 *   the notes are spread evenly over the span in the brain's scale and the ramp resets after each cycle
 * SC_PORTAMENTO: 10..80 % (0..7), off (8), random
 * SC_BEND: down-up, up-down, bump-down, bump-up, spring-out, spring-in, fade-down, fade-up, random 1, random 2
 * SC_TONALITY: ignore progression, transpose only, octave up, fifth up, third up (by the scale), chromatic up,
 *   chromatic down, quantize 33 %, 66 %, 100 %
 * SC_JUMP: to 1, 5, 9, 13 (0..3), forward (skips the next step), back, forward-or-back, stay, align, random (4..9),
 *   then to 17, 21 .. 253 (10..69: a longer pattern's beats, 22..69 since format 37; the knob turns through the beats
 *   the pattern has first)
 * SC_SKIP_LOCK / SC_SKIP_COMP / SC_SKIP: a cycle of 1..9 passes (random); which passes play is the cycle's
 *   mode in the value's upper bits: SK_MODE(v) 0 = play on the last pass of the cycle, 1 = skip the last pass,
 *   2 = play only on the first; SK_N(v) = the cycle length value 0..9 */
#define SK_N(v) ((v) & 15u)
#define SK_MODE(v) (((v) >> 4) & 3u)
#define SK_VAL(n, mode) ((uint8_t)(((mode) << 4) | (n)))

/* a step's condition: 0 always; 1..99 that chance in %; COND_AB + k = the A:B cycle k (X0X's order
 * 1:2 2:2 1:3 2:3 3:3 1:4 ... 8:8: on the A-th of every B passes of the pattern); COND_FILL + k only in the bar
 * before a scene change (the song's next scene, a scene cued), COND_LAST + k only on the pattern's last pass before
 * it, each at 100 - 25 k % (k 0..3); COND_NFILL every bar but that one. A change is seq.c to_change's */
#define COND_AB 100
#define COND_NAB 35
#define COND_FILL (COND_AB + COND_NAB)
#define COND_LAST (COND_FILL + 4)
#define COND_NFILL (COND_LAST + 4)
#define COND_END (COND_NFILL + 1)     /* past the last */

typedef struct {
    union {
        uint8_t note[SN];             /* MIDI notes, 0 = none; five to eight packed: read them with step_notes (a kit
                                       * track: its sounds as bits, seq.h kit_*) */
        uint32_t notes;               /* the four bytes as one (note[0] the lowest), written at once: the interrupt never
                                       * plays half of a packed step */
    };
    uint8_t vel;                      /* 1..127 */
    uint8_t len;                      /* 0 = the pattern's note length; 1..64 quarter steps; 65..112 = 17..64 whole
                                       * steps; 113..160 = 68..256 steps, a beat each (a note as long as the pattern:
                                       * step_len_q) */
    int8_t nudge;                     /* ticks, -12..12 */
    uint8_t comp;                     /* SC_* */
    uint8_t cval;                     /* the component's value 0..9 (skips: SK_VAL) */
    uint8_t cond;                     /* see COND_* */
    uint8_t comp2, cval2;             /* a second component on the same step (SC_NONE = none) */
} step_t;                             /* 12 bytes */
/* a step's notes in its four bytes. One to four are the notes, in the order they came: every step saved before is one.
 * Five to eight have bit 31 set, which no note sets, the lowest of them in bits 24-30, and in bits 0-23 a bit for each
 * semitone above it that has one (bit 0: +1). So they read from the lowest up, and span two octaves at most. C4 E4 G4 B4
 * D5: 48 24 00 BC. A firmware before this plays those bytes as other notes */
#define NOTES_WIDE 0x80000000u
#define NOTES_SPAN 24
int step_notes(const step_t *st, uint8_t *nt);          /* into nt[SNOTES]: its notes, how many */
int step_put(step_t *st, const uint8_t *nt, int n);     /* its notes are these n now: 1; 0: they don't fit, it keeps its own */
int step_add_note(step_t *st, int note, int most);      /* 1 added, 0 there already, -1 no room (most: step_most) */
static inline int step_most(int trk) { return trk == AUX_PUNCH ? SN : SNOTES; }   /* (a THROW step: four effects) */
/* a kit track's step: any of its NDRUM sounds (1..11), a bit each (bit k: sound k + 1) in note[0] (sounds 1-8) and
 * note[1] (9-11); note[2] and note[3] stay 0, so step_empty holds */
#define KIT_ALL ((1u << NDRUM) - 1u)
#define LEN_MAX 160                   /* a step's longest len: 256 steps (113..160: 68 .. 256, a beat each, format 37) */
static inline int step_len_q(int len)   /* quarter steps */
{
    return len <= 64 ? len : len <= 112 ? (len - 48) * 4 : len <= LEN_MAX ? ((len - 112) * 4 + 64) * 4 : NSTEP * 4;
}
static inline int step_len_code(int q)   /* quarter steps (1..NSTEP * 4) to a len: past 16 steps whole steps up, past 64
                                         * whole beats up */
{
    int st = (q + 3) / 4;
    return q <= 64 ? (q < 1 ? 1 : q) : st <= 64 ? st + 48 : (st - 64 + 3) / 4 + 112 > LEN_MAX ? LEN_MAX : (st - 64 + 3) / 4 + 112;
}
static inline uint32_t kit_mask(const step_t *st) { return st->notes & KIT_ALL; }
static inline int kit_has(const step_t *st, int sound) { return sound >= 1 && sound <= NDRUM && (kit_mask(st) >> (sound - 1) & 1u); }
void kit_set(step_t *st, uint32_t mask);
void kit_toggle(step_t *st, int sound);           /* on or off; a fresh step's velocity 100 */
int kit_add(step_t *st, int sound);               /* 1: added (0: there already, or not a sound) */
int kit_first(const step_t *st);                  /* the lowest sound on the step, 0 none */

enum { TS_HALF, TS_1, TS_2, TS_3, TS_4, TS_5, TS_6, TS_8, TS_16, NTS };   /* track scale: sixteenths a step */
enum { DIR_FWD, DIR_REV, DIR_PING, DIR_RAND, NDIR };   /* a pattern's play direction (tpat_t scale's bits 4-5) */
#define TP_SC(tp) ((tp)->scale & 15u)
#define TP_DIR(tp) ((tp)->scale >> 4 & 3u)
/* groove types (the project's): swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway, swell
 * (the index is saved with the project: append, never reorder); a track's amount -99..99 scales its timing and
 * velocity tables (negative = early / narrow), the random ones roll per hit */
enum { GR_SWING, GR_LILT, GR_WEAVE, GR_STRETCH, GR_DRUNK, GR_JITTER, GR_ACCENT, GR_LAZY, GR_PUSHPULL,
       GR_SWAY, GR_SWELL, NGROOVE };
NAMES_EXT(GR_NAME, NGROOVE);                 /* "swing", "lilt", .. */

/* a pattern's steps come from the project's pool of pages (patterns_t page[]), 64 steps a page, a page for each quarter
 * of the pattern that has steps written (pg[]: the page + 1, 0 none: a zeroed pattern holds none). A page belongs to
 * one pattern; one no pattern names is free (pat_page_new finds them). Steps only through pat_st / pat_stw */
#define PAGE_STEPS 64
#define NQUART 4                      /* pages a pattern may hold: 256 steps */
typedef struct {
    step_t st[PAGE_STEPS];
} page_t;                             /* 768 bytes */
#define NPAGE (NSEQT * NPATT)         /* 80: as many as the patterns (a 64-step store each before format 37) */
#define PAT_STEPS (NQUART * PAGE_STEPS)   /* a pattern's most steps: 256 */
typedef struct {
    uint8_t nst;                      /* its steps 1..255, 0 = 256 (tp_len; a project before format 37: 1..64) */
    uint8_t scale;                    /* TS_* in the low four bits (TP_SC); the play direction in bits 4-5 (TP_DIR, DIR_*:
                                       * #76; 0 forward, so older projects play as they did) */
    int8_t groove;                    /* this track's groove amount -99..99 (the type is the project's) */
    uint8_t quant;                    /* live record quantise 0..100 */
    uint8_t nlen;                     /* note length 0..100 % of a step (50 = half a step, the default) */
    uint8_t shape;                    /* lock smoothing 0..100 */
    uint8_t lstart;                   /* the loop: the first step it plays, 0-based (0 = the first) */
    uint8_t lend;                     /* and where it ends: the last step + 1 (0 = the pattern's end) */
    uint8_t pg[NQUART];               /* its pages, + 1 (0: none, its steps empty); the interrupt reads them as bytes */
} tpat_t;                             /* 12 bytes (format 37; before: 64 steps of its own then these settings, 776) */
#define TPAT_SET 8u                   /* the settings, before pg (what a pattern copies besides its steps) */
static inline int tp_len(const tpat_t *p) { return p->nst ? p->nst : PAT_STEPS; }   /* its steps, 1..256 */
static inline void tp_len_set(tpat_t *p, int n) { p->nst = (uint8_t)(n >= PAT_STEPS ? 0 : n < 1 ? 1 : n); }
/* the loop the pattern plays, cropped to its length: steps from .. to - 1 (a pattern never plays outside it); all of it
 * when the loop starts past its end (the pattern made shorter) */
static inline void pat_loop(const tpat_t *p, int *from, int *to)
{
    int len = tp_len(p), f = p->lstart, e = p->lend;
    if (f >= len)
        f = e = 0;
    *from = f;
    *to = e > f && e < len ? e : len;
}

/* a parameter lock lane: a value for each step of one track pattern, LOCK_NONE = the knob's own */
#define LOCK_NONE 0xFFu
/* a lane that is no parameter: a drum step's note, the semitones its hits play away from the key's pitch (TUNE_0 =
 * none; held step + KNOB 4). It is not a lock: no knob gets it, no red dot shows it, SAVE's clear leaves it */
#define LANE_TUNE 0xFFFEu                     /* (past every parameter: synth.h NTP) */
#define LANE_VEL0 0xFF00u                     /* a kit step's own velocity for sound k: lane LANE_VEL0 + k (k 0..10; none:
                                               * the step's velocity), only where a sound of a step has its own */
/* a kit step's sound with its own chance and tricks: lane LANE_HIT0 + k (sound k + 1, k 0..10) holds an index into the
 * project's hit settings (patterns_t hit[]) for each step; none (LOCK_NONE): the step's own cond and tricks. A sound
 * with its own plays by them alone; the step's sounds without their own play by the step's, together, as before */
#define LANE_HIT0 0xFF10u
/* a kit step's own pitch for sound k: lane LANE_TUNE0 + k (as LANE_TUNE; none: the step's LANE_TUNE), only where a
 * sound of a step has its own: the snare pitched down beside a clap that is not */
#define LANE_TUNE0 0xFF20u
#define LANE_POOL 0xFFFDu                     /* a random track's pattern: its pitch-class pool, val[0] | val[1] << 8
                                               * (12 bits), one lane for the whole pattern (seq.c rand_pool) */
static inline int lane_is_step_note(unsigned param)   /* a lane of a step's notes (a kit's tunes, its sounds' velocities,
                                                       * hit settings and tunes) */
{
    return param == LANE_TUNE || (param >= LANE_VEL0 && param < LANE_TUNE0 + NDRUM);
}
static inline int lane_is_hit(unsigned param) { return param >= LANE_HIT0 && param < LANE_HIT0 + NDRUM; }
#define LANE_DLEN 0xFFFBu                     /* a kit pattern's drum lengths: val[k] the steps sound k + 1 goes round
                                               * after (1..254; none: the pattern's), one lane for the whole pattern. A
                                               * firmware before 2026-12-13 drops it when it loads the project */
#define DLEN_MAX 254
/* a pattern's Euclid (SEQ's Euclid page, 2026-12-15): hits of its own, spread evenly, played with the steps (seq.c
 * eu_at), never written into them; one lane for the whole pattern. A kit's: EU_AT(k) for sound k + 1, a synth track's
 * EU_AT(0), its note at EU_NOTE. Each: pulses (0 or none: off), length (none: the pattern's loop, the hits by its
 * place; else its own, 1..EU_MAX, counted as a drum length is), rotate, velocity (none: 100). A firmware before it
 * drops the lane when it loads the project */
#define LANE_EUC 0xFFFAu
#define EU_AT(k) ((k) * 4)
enum { EU_PULSES, EU_LEN, EU_ROT, EU_VEL };
#define EU_NOTE (EU_AT(NDRUM))
#define EU_MAX 64
/* hit i (0..n-1) of k pulses over n steps, turned rot to the right: the pulses as evenly as they go, the first on 0 */
static inline int eu_hit(int k, int n, int rot, int i)
{
    if (k <= 0 || n <= 0)
        return 0;
    if (k > n)
        k = n;
    i = ((i - rot) % n + n) % n;
    return i * k % n < k;
}
/* a kit track's drum players (2026-01-01): hits of their own on the steps a drum leaves empty, never written into them. One
 * lane for the whole track, its pattern KP_PAT; a firmware before it drops the lane when it loads the project. Sound k + 1's
 * at KP_AT(k): which player, then each player's settings as their knobs' places (none: KP_NEW's), kept while another plays */
#define LANE_KPL 0xFFF9u
#define KP_PAT 0xFFu
#define KP_AT(k) ((k) * KP_N)
enum { KP_TYPE, KP_AMOUNT, KP_LEVEL, KP_EVERY, KP_DENSITY, KP_N };      /* KP_LEVEL: | where << 5; KP_EVERY: | length << 3 */
enum { KP_OFF, KP_GHOST, KP_FILL, NKP };
enum { GW_ALL, GW_BEFORE, GW_AFTER, GW_OFF, NGW };                  /* a ghost's where: before or after a hit, off the beat */
enum { KF_1, KF_2, KF_4, KF_8, KF_16, KF_SCENE, NKF };              /* a fill's every: bars, or before the scene changes */
typedef struct { uint8_t type, amount, level, where, every, len, density; } kp_t;   /* amount, density 0..20 and level 0..19: 5 %
                                                                     * a place (level from 5 %); len: beats - 1, 3 the bar */
uint8_t kp_byte(const kp_t *p, int f);                              /* field f (KP_*) as the lane has it */
/* a ghost may play on place at (0..) of a loop: the drum has no hit there, one before or after it; of a bar's (16) such places
 * kp_share picks: twentieths of them, at least one, the same every time, odd: the sixteenths between the eighths first */
int ghost_ok(const kp_t *p, int at, int hit, int before, int after);
uint32_t kp_share(uint32_t on, int sound, int share, int odd);
/* a fill's sixteenths, a bar being bar of them and a beat beat; its velocity (of ref) left of them before the line, 0 none */
int fill_len(const kp_t *p, int beat, int bar);
int fill_at(const kp_t *p, int sound, int len, int left, int ref);
static inline int lane_is_pool(unsigned param) { return param == LANE_POOL || param == LANE_DLEN || param == LANE_EUC || param == LANE_KPL; }   /* (no steps' values) */
static inline int lane_is_note(unsigned param)   /* a lane of notes, not locks (project keeps these) */
{
    return lane_is_step_note(param) || lane_is_pool(param);
}
#define TUNE_0 64
#define TUNE_MAX 24
typedef struct {
    uint8_t used, gen;                /* used: 0 free, else 1 + the page of the pattern's steps it holds (lane_page: a lane
                                       * covers 64 steps, a pattern's steps 64 .. 127 another lane, format 37; before: 1);
                                       * gen: bumped when the slot is reused (the interrupt resets its runtime) */
    uint8_t trk, pat;                 /* the track and pattern */
    uint16_t param;                   /* the parameter (synth.h TP_*: past a byte, the kit's keys), or LANE_TUNE */
    uint8_t val[64];                  /* (PAGE_STEPS: a page's) */
} lane_t;                             /* 70 bytes */
static inline int lane_page(const lane_t *l) { return (int)((l->used - 1u) & (NQUART - 1u)); }
static inline int lane_on(const lane_t *l, int step) { return l->used && lane_page(l) == (int)((unsigned)step / PAGE_STEPS % NQUART); }
#define LV(step) ((unsigned)(step) % PAGE_STEPS)   /* a step's place in its lane's val[] */

/* the time signature (2026-12-14): a bar's sixteenths, song_t meter (0: 4/4, as every project saved before). Song slots,
 * the next bar, FILL, risers and the metronome count these bars; setting it makes the patterns of whole bars as many of
 * the new ones (meter_fit) */
enum { MET_44, MET_34, MET_54, MET_64, MET_74, MET_68, MET_78, MET_128, NMETER };
static const uint8_t METER_SIX[NMETER] = {16, 12, 20, 24, 28, 12, 14, 24};
#define METER_MAX 28u                 /* the longest */
static inline int meter_of(int m) { return m >= 0 && m < NMETER ? m : MET_44; }
static inline int meter_beat(int m) { return m >= MET_68 ? 2 : 4; }   /* a beat's sixteenths: x/4 a quarter, x/8 an eighth */
typedef struct {
    uint8_t pat[NSEQT];               /* each sequenced track's pattern */
    uint8_t used;                     /* 1 = the scene exists */
    uint16_t mute;                    /* bit t = track t muted (NSEQT bits) */
    uint8_t brain_key, brain_scale, brain_deg;   /* the brain's state in this scene */
    uint8_t weave;                    /* the WEAVE track's pattern */
    uint16_t kmute[NKITM];            /* each kit track's sounds muted (bit k: sound k + 1): the first kit track (by
                                       * track number) in kmute[0], the next in [1] ... (kit_slot) */
} scene_t;                            /* 26 bytes */
/* format 11's scene (one mute mask for every kit), read by project.c's migration */
typedef struct {
    uint8_t pat[NSEQT];
    uint8_t used;
    uint16_t mute;
    uint8_t brain_key, brain_scale, brain_deg;
    uint8_t weave;
    uint16_t kmute;
} scene11_t;                          /* 20 bytes */
/* format 10's scene (0.5-beta's: 16 of them, no kit mutes), read by project.c's migration */
typedef struct {
    uint8_t pat[NSEQT];
    uint8_t used;
    uint16_t mute;
    uint8_t brain_key, brain_scale, brain_deg;
    uint8_t weave;
} scene10_t;                          /* 18 bytes */
#define NSCENE10 16
/* the WEAVE track's step: the tracks it weaves (a bit each: T1-T8, COND, THROW) and for how long, in sixteenths
 * (0 = one); its pattern: steps on the sequencer's sixteenths, len of them (16, 32, 48 or 64) */
typedef struct {
    uint8_t m0, m1, len;
} wv_step_t;
static inline uint32_t wv_mask(const wv_step_t *w) { return (uint32_t)w->m0 | (uint32_t)w->m1 << 8; }
typedef struct {
    uint8_t len, rsv[3];
    wv_step_t st[WV_NSTEP];
} wvpat_t;                            /* 18 bytes */

typedef struct {                      /* (two bytes: the scene and the bars in their low bits, as saved before the riser;
                                       * a project without one has the high bits 0) */
    uint8_t scene : 5;                /* 0..NSCENE-1 */
    uint8_t rise : 2;                 /* a riser at this slot's end: 0 off, 1 bar, 2 bars, 4 bars (RISE_BARS) */
    uint8_t tail_hi : 1;              /* its tail into the next slot (slot_tail): cut, 1 beat, 1 bar, 2 bars */
    uint8_t rep : 7;                  /* 1..SONG_BARS bars (the time signature's, whatever the patterns' lengths; a project
                                       * saved before counted track 1's spans: its value now reads as bars) */
    uint8_t tail_lo : 1;
} song_slot_t;
_Static_assert(sizeof(song_slot_t) == 2, "a song slot is two bytes in the project");
static inline int slot_tail(const song_slot_t *sl) { return sl->tail_hi << 1 | sl->tail_lo; }
static inline void slot_tail_set(song_slot_t *sl, int v) { sl->tail_hi = (uint8_t)(v >> 1 & 1), sl->tail_lo = (uint8_t)(v & 1); }
#define NRISE 4
#define NTAIL 4

typedef struct {
    uint8_t len;                      /* slots used, 0 = empty */
    uint8_t loop;                     /* 1 = loop, 0 = stop at the end */
    uint8_t meter;                    /* the project's time signature (METER_SIX; kept over CLEAR SONG) */
    uint8_t ends;                     /* SONG_ENDS: a slot's riser and cut are at its own end; less: a riser was into the
                                       * slot (before 0.44), turned as the project loads (song_ends) */
    song_slot_t slot[NSONG];
} song_t;
#define SONG_ENDS 2
/* a silence at the end of slot sl (its CUT), only the tails sound: 0 off, 1 beat, 2 beats, 1 bar. It is kept in the
 * tail's bits of a slot without a riser (a slot has one or the other) */
#define NCUT 4
static inline int slot_cut(const song_slot_t *sl) { return sl->rise ? 0 : slot_tail(sl); }
enum { END_NONE, END_RISER, END_CUT, NENDING };   /* how a slot ends (the Song list's ENDING) */
static inline int slot_ending(const song_slot_t *sl) { return sl->rise ? END_RISER : slot_tail(sl) ? END_CUT : END_NONE; }

/* a kit hit's own condition and tricks (as a step's: cond, comp / cval, comp2 / cval2); the project keeps the distinct
 * ones (patterns_t hit[]), the LANE_HIT0 lanes point at them. All zero: a free entry (a hit as plain is no entry) */
typedef struct {
    uint8_t cond, comp, cval, comp2, cval2;
} hit_t;                              /* 5 bytes */
#define NHIT 48
static inline int hit_plain(const hit_t *h) { return !h->cond && !h->comp && !h->comp2; }

/* the MOD track (format 32): an aux track of automation lanes beside COND and THROW, after WEAVE on the screen. It
 * is none of NALLTRK (no sound, no par[]): AUX_MOD is its number in proj.trk_sel only, MOD_BIT its mute's bit (the
 * scene's mute, the sequencer's). Its 8 patterns are a length and a scale each (a step a sixteenth .. a bar: TS_1 ..
 * TS_16); a scene picks one or none (patterns_t scene_mod: 0 none, "-"; 1..8). Its lanes are the pool's (lane_t): trk
 * LANE_MOD + the target's track (0..NALLTRK-1, or MODT_MST: the master's values, fx.h MS_*), pat the MOD pattern |
 * its shape (LANE_GLIDE: it moves to the next value, LANE_SHAPE how; else a step lane), param the target's TP_* (or MS_*), val[] a value a step
 * (LOCK_NONE none). Up to NMODL lanes a pattern, in the pool's order. seq.c plays them (mod_*) */
#define AUX_MOD NALLTRK
#define MOD_BIT NSEQT
#define LANE_MOD 0x40u
#define MODT_MST NALLTRK
#define LANE_GLIDE 0x80u
#define LANE_SHAPE 0x30u              /* a moving lane's shape (LANE_GLIDE set): LS_LINEAR + its two bits (a lane saved
                                       * before shapes: linear, its glide) */
enum { LS_STEP, LS_LINEAR, LS_EASE_IN, LS_EASE_OUT, LS_SMOOTH, NLS };   /* a MOD lane's shape between its values */
#define NMODL 8
typedef struct {
    uint8_t nst;                      /* steps 1..255, 0 = 256 (md_len; before format 37: 1..64) */
    uint8_t scale;                    /* TS_1 .. TS_16 */
} modpat_t;
static inline int md_len(const modpat_t *m) { return m->nst ? m->nst : MOD_STEPS; }
static inline void md_len_set(modpat_t *m, int n) { m->nst = (uint8_t)(n >= MOD_STEPS ? 0 : n < 1 ? 1 : n); }
static inline int lane_is_mod(const lane_t *l) { return l->trk >= LANE_MOD && l->trk <= LANE_MOD + MODT_MST; }
static inline int lane_mod_tgt(const lane_t *l) { return l->trk - (int)LANE_MOD; }   /* its target's track (MODT_MST) */
static inline int lane_mod_pat(const lane_t *l) { return l->pat & 7; }
static inline int lane_glide(const lane_t *l) { return (l->pat & LANE_GLIDE) != 0; }   /* (any shape but step) */
static inline int lane_shape(const lane_t *l) { return lane_glide(l) ? LS_LINEAR + ((l->pat & LANE_SHAPE) >> 4) : LS_STEP; }
/* a track's own slice points (2026-11-30): one lane a track, trk LANE_CUTS + the track (past every track and MOD lane),
 * pat 0, param LANE_CUT (past every parameter and note lane). Its values are no steps': dsp/sample.h cuts_t (the count,
 * the sample's check, the starts). Nothing plays it as a lane, and no pattern's, step's or MOD edit matches it: engine.c
 * engine_cuts_* alone find, write and free it. A firmware before frees it when it loads the project */
#define LANE_CUTS 0x60u
#define LANE_CUT 0xFFFCu
static inline int lane_is_cuts(const lane_t *l)
{
    return l->trk >= LANE_CUTS && l->trk < LANE_CUTS + NTRK && l->param == LANE_CUT && !l->pat;
}
/* a shape over x 0..1 (its share of the way from one value to the next): ease in x^2, ease out 1 - (1 - x)^2, smooth
 * x^2 (3 - 2x), linear x */
static inline float lane_curve(int sh, float x)
{
    return sh == LS_EASE_IN ? x * x : sh == LS_EASE_OUT ? x * (2.0f - x) : sh == LS_SMOOTH ? x * x * (3.0f - 2.0f * x) : x;
}
static inline uint8_t lane_shape_bits(int sh)  /* a shape's bits in pat */
{
    return sh <= LS_STEP || sh >= NLS ? 0u : (uint8_t)(LANE_GLIDE | (unsigned)(sh - LS_LINEAR) << 4);
}

/* the echo player: a note again and again, `times` of them (0: never set up), every
 * EC_TICKS[every] twelfths of a sixteenth; each one quieter by fade %, moved by pitch semitones, coming sooner (speed > 0)
 * or later by speed %, gate % of the time between two long, with chance % of sounding */
typedef struct {
    uint8_t on, times, every, fade;
    int8_t pitch, speed;
    uint8_t gate, chance;
} echo_set_t;
#define NEC_EVERY 11
#define EC_TIMES 16
extern const uint8_t EC_TICKS[NEC_EVERY];

/* the whole pattern store: the project's (in the pool) */
typedef struct {
    tpat_t pat[NSEQT][NPATT];
    page_t page[NPAGE];               /* the patterns' steps (format 37 on) */
    wvpat_t weave[NPATT];             /* the WEAVE track's patterns */
    lane_t lane[NLANE];
    scene_t scene[NSCENE];
    song_t song;
    hit_t hit[NHIT];                  /* the kits' hit settings (format 18 on; an older store: none) */
    modpat_t mod[NPATT];              /* the MOD track's patterns (format 32 on; an older store: empty, 16 steps) */
    uint8_t scene_mod[NSCENE];        /* each scene's MOD pattern + 1, 0 none ("-": a new scene's) */
    uint8_t tcond[NTCOND + 1];        /* the tricks' conditions (TC_OF: entry i + 1), 0 free (format 40 on; an older store:
                                       * none, every trick always); the last unused */
} patterns_t;
/* a track pattern's steps, only ever through these. pat_st reads step i of tp (one of P's patterns): a quarter with
 * no page reads as empty steps (STEP_NONE). pat_stw is for writing it: a quarter with no page takes a free one
 * (zeroed, under plat_lock: the interrupt's live recording takes them too); with none free, a scratch step whose writes
 * go nowhere, and pat_no_room set (the UI says so). Each pointer is good for that one step */
extern const step_t STEP_NONE;
extern volatile uint8_t pat_no_room;
static inline int pat_has(const tpat_t *tp, int i) { return tp->pg[(unsigned)i / PAGE_STEPS % NQUART] != 0; }
static inline const step_t *pat_st(const patterns_t *P, const tpat_t *tp, int i)   /* (pg[] past the pool never: the
                                                      * load clamps it, project.c patterns_clamp) */
{
    unsigned g = tp->pg[(unsigned)i / PAGE_STEPS % NQUART];
    return g ? &P->page[g - 1].st[(unsigned)i % PAGE_STEPS] : &STEP_NONE;
}
step_t *pat_stw(patterns_t *P, tpat_t *tp, int i);
void pat_free(tpat_t *tp);                                  /* its pages free, its steps empty (settings kept) */
/* pages held outside every pattern (+ 1, 0 none): the undo's copies of a pattern's steps 64..255 (ui.c undo_pat), taken
 * as any pattern's are. Cleared with the store (patterns_init, a load) */
extern uint8_t pat_held[NQUART];
int pat_hold(patterns_t *P, int q);                         /* a free page into pat_held[q]: its index, -1 none */
/* dst becomes a copy of src: settings and steps, on pages of its own (0; -1: the pool ran short, the steps that had no
 * page left empty). The caller moves the locks */
int pat_copy(patterns_t *P, tpat_t *dst, const tpat_t *src);
int pat_pages_free(const patterns_t *P);                    /* the pool's free pages */
/* the lock the page allocator takes (the app's plat_lock; a test's own) */
uint32_t pat_lock(void);
void pat_unlock(uint32_t f);
void modpats_init(patterns_t *P);     /* the MOD track empty: 16 steps a sixteenth, no scene playing one */
/* a MOD pattern's lanes (up to NMODL, in the pool's order): their indexes into out, the count */
int mod_lanes(const lane_t *L, int pat, uint8_t *out);
int mod_lane_find(const lane_t *L, int pat, int tgt, int param);   /* -1 none */
/* a MOD lane past 64 steps: the lane mod_lanes names (its first page's) holds steps 1..64 and its runtime; each later
 * page of values its own lane (the same target, MOD pattern and parameter; its shape bits the first's when made).
 * mod_lane_pg: lane k's lane for step's page (k itself on the first), -1 none; mod_lane_pgw makes it (-1: none free) */
int mod_lane_pg(const lane_t *L, int k, int step);
int mod_lane_pgw(lane_t *L, int k, int step);
static inline int mod_val_at(const lane_t *L, int k, int step)   /* lane k's value on step, LOCK_NONE none */
{
    int j = mod_lane_pg(L, k, step);
    return j < 0 ? LOCK_NONE : L[j].val[LV(step)];
}
void mod_lane_drop(lane_t *L, int k, int wipe);   /* lane k and its pages' lanes gone (wipe: their values cleared, kept) */
/* a lane for target (tgt, param) on MOD pattern pat, of shape LS_*: -1 the pool full, -2 the pattern has NMODL already */
int mod_lane_add(lane_t *L, int pat, int tgt, int param, int shape);
/* MOD lane k to another target (its pattern, kind, steps and values kept: the caller clamps them), in its place: the
 * interrupt sees the slot go and come back as a new generation (the old target let go, as a lane removed). -1: its
 * pattern already has a lane on that target */
int mod_lane_retarget(lane_t *L, int k, int tgt, int param);

typedef struct { uint8_t pat[NSEQT][NPATT], mod[NPATT], weave[NPATT]; } lens_t;   /* every pattern's length, as saved */
void lens_get(const patterns_t *P, lens_t *l);
/* the time signature from -> to: every pattern whose length in l is whole bars of from that many bars of to (its steps
 * past the end stay, there again when it is longer; more than 256: the whole bars that fit), the others as in l. WEAVE's
 * too with weave */
void meter_fit(patterns_t *P, const lens_t *l, int from, int to, int weave);
void pattern_init(tpat_t *p);         /* empty, 16 steps, scale 1, no groove, note length half a step */
void patterns_init(patterns_t *P);    /* everything empty, scene 1 used with pattern 1 on every track */
/* lanes */
/* the lane holding step's values (its page: step / 64; its value then val[LV(step)]), -1 none. A lane of no steps (a
 * random pattern's pool, a MOD lane, slice points) is the first page's: step 0 */
int lane_find(const lane_t *L, int trk, int pat, int param, int step);
int lane_alloc(lane_t *L, int trk, int pat, int param, int step);   /* -1 = full */
void lane_clear(lane_t *L, int k);
int lane_count(const lane_t *L);
int step_has_lock(const lane_t *L, int trk, int pat, int step);
void step_clear_locks(lane_t *L, int trk, int pat, int step);
void kp_get(const lane_t *L, int trk, int sound, kp_t *p);          /* sound 0..; no lane: off, the players as new */
void kp_of(const lane_t *l, int sound, kp_t *p);                    /* the same of the lane itself, 0 none */
int lane_val(const lane_t *L, int n, int trk, int pat, unsigned param, int step);   /* a lane's value on a step, of
                                                          * the n lanes at L: LOCK_NONE none */
int step_tune(const lane_t *L, int trk, int pat, int step);       /* a drum step's note: semitones, 0 = none */
int step_tune_own(const lane_t *L, int trk, int pat, int step, int sound);   /* sound's own: TUNE_0-based, LOCK_NONE none */
int step_vel(const lane_t *L, int trk, int pat, int step, int sound);   /* a kit step's sound's own velocity, 0 = none */
/* a kit step's sound (0..10)'s own hit settings, 0 = none (it plays by the step's) */
const hit_t *step_hit(const patterns_t *P, int trk, int pat, int step, int sound);
/* sound's (0..10) own length in pattern pat of kit track trk, as it is set: 0 none (the pattern's); and as it plays, no
 * longer than the pattern */
int drum_len(const lane_t *L, int trk, int pat, int sound);
static inline int drum_len_plays(int own, const tpat_t *tp) { return own > tp_len(tp) ? tp_len(tp) : own; }
uint16_t lane_pool_get(const lane_t *L, int trk, int pat);              /* a random pattern's pool mask, 0 none */
int lane_pool_set(lane_t *L, int trk, int pat, uint16_t mask);          /* -1 = no lane free */
void lane_pool_free(lane_t *L, int trk, unsigned keep);       /* keep: bit per pattern */
extern volatile uint16_t lane_epoch;     /* bumped when a lane is allocated or freed (the ISR's pool cache) */
void pattern_clear_locks(lane_t *L, int trk, int pat);   /* (not the kit tune lane: that is notes) */
void cond_ab(int k, int *a, int *b);  /* COND_AB + k -> A:B */
/* a weave: pattern a (the track's) crossed with b (WITH). weave_step: the step the weave plays at pos, the track's
 * steps since it started (each pattern loops by its own length): WV_BARS the bars in turn (a's, b's, ...), WV_STEPS
 * the steps in turn, WV_RHYTHM a's steps with b's notes in their order, cycled, WV_NOTES b's steps with a's notes.
 * The sequencer plays it live; KEEP AS PATTERN writes it */
enum { WV_BARS, WV_STEPS, WV_RHYTHM, WV_NOTES, NWV };
enum { WK_MEL, WK_KIT, WK_FX };       /* a track's kind of steps: notes (synths, the conductor), a kit's sounds, throws */
/* ak / bk: a's and b's kinds; notes cross between them (pattern.c notes_cross: a kit's sounds as a pentatonic ladder
 * from C3, notes as sounds by note mod 11, throws only with throws) */
void weave_step(const patterns_t *P, const tpat_t *a, int ak, const tpat_t *b, int bk, int rule, uint32_t pos, step_t *out);
/* the weave written whole into out (KEEP AS PATTERN): a's settings, the longer one's length (by bars: two bars at
 * least), each step weave_step's from the start */
void pattern_woven(patterns_t *P, tpat_t *out, const tpat_t *a, int ak, const tpat_t *b, int bk, int rule);
