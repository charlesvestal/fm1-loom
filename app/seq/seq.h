/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer: runs in the audio interrupt, sample accurate (X0X's shape):
 *
 *     while (n) {
 *         k = seq_until_event(&seq, n);        // samples until the next due event (>= 1)
 *         render k samples;
 *         seq_advance(&seq, k, &sink);         // moves time, fires what is due
 *         n -= k;
 *     }
 *
 * Ten sequenced tracks (1-8, brain, punch), each on its own pattern (the scene's), with its
 * own step counter, length and scale. A cued scene starts at the next bar line (16 sixteenths of the
 * transport) or, cued to the end, when track 1's pattern wraps (or every 16 steps if it is shorter): with the
 * tracks phasing there is no common end, so track 1's pattern is the scene's length. The song counts bars. Time is counted in
 * ticks (PPS a sixteenth) at the tempo, swung and grooved per track.
 *
 * Step components run here: pulse and hold stall the counter, multiply ratchets, velocity fixes,
 * ramps and random move the note along the brain's scale pass by pass, portamento glides, bend writes
 * the track's perf pitch over the step, jump moves the counter, skip (and the condition) decide
 * whether the step fires. Parameter locks: before a step fires, each lane of the pattern sets its
 * value (ramped toward the next lock when the pattern's shape says so) through the sink.
 *
 * Players: the keys reach the engine through seq_key(): arp (clocked here), maestro (the recorded
 * chord, transposed, rolled), hold; the brain shifts routed tracks' notes diatonically (its degree
 * from its keys or its steps; its link track plays its keys in parallel). Punch-in FX are a bit mask
 * per group, from held keys (seq_punch_key, group-wide or aimed at one track) or the punch track's
 * steps; the sequencer runs the ones that change the sequence (mute, stutter, repeat, echo, the fills,
 * octave, chop, ring) and hands the engine the masks for the rest (warble, pan).
 *
 * Clock: internal (BPM) or MIDI clock in (24 ppqn, seq_ext_clock); clock and transport out through
 * the sink. SEQ_CLK_* (the project's byte: 0 and 1 were off and on): internal neither follows nor sends, send sends
 * and ignores a clock in, receive follows one (its own tempo when none comes) and sends none. Everything the main loop changes is a flag or a byte, picked up at the next block. */
#pragma once
#include <stdint.h>
#include "pattern.h"
#include "../dsp/synth.h"
#define NTP_ALL NTP                   /* aux tracks use the same parameter array as the instrument tracks */

#define SEQ_FS 44100u
enum { SEQ_CLK_INTERNAL, SEQ_CLK_SEND, SEQ_CLK_RECEIVE, SEQ_NCLK };
enum { SEQ_METRO_OFF, SEQ_METRO_REC, SEQ_METRO_ON, SEQ_METRO_COUNT, SEQ_NMETRO };
/* throws (punch-in FX): twelve, the same in both octaves. White keys 1..7 of an octave: mute, stutter (a
 * two-sixteenth loop), repeat (a four-sixteenth loop), echo (a fading loop), build, floor, jumble (fills); its
 * black keys 1..5: warble (a vibrato; on drums a high-pass too), pan (an auto-pan), octave (drums up, melodic
 * down), chop (short notes), ring (long notes and tails). The bit order is stored in throw steps: keep it. Bits 0..11 = the lower octave (percussive tracks: the kit and
 * slice tracks), 16..27 = the upper
 * (melodic tracks). On the FM-1 the lower octave is keys F3..E4, the upper F4..E5 (F5, F#5, G5 idle). */
#define NPUNCH_FX 32
#define NPUNCH 12
enum { PX_MUTE, PX_STUTTER, PX_REPEAT, PX_ECHO, PX_BUILD, PX_FLOOR, PX_JUMBLE, PX_WARBLE, PX_PAN, PX_OCTAVE,
       PX_CHOP, PX_RING };
#define PX_MEL 16                     /* + PX_* = the melodic octave's bit */
#define PX_VALID(fx) ((fx) >= 0 && (fx) < NPUNCH_FX && ((fx) & 15) < NPUNCH)   /* a real bit: 0..11, 16..27 */
extern const char *const PUNCH_NAME[NPUNCH];          /* "mute", "stutter", ... */
/* a key number 0..26 (F3 = 0) to its punch bit, -1 for the idle keys; and back */
int punch_of_key(int key);
int punch_key_of(int fx);
/* What each effect does here (the engine does warble and pan from the masks):
 *   mute      the group's (or the track's) steps and keys do not sound (mute wins over everything)
 *   stutter   the step playing at the punch-in and the next ones over two sixteenths repeat while held
 *   repeat    the same over a beat (four sixteenths)
 *   echo      stutter's span, its velocity falling to 70 % every pass
 *   build     drums: snares in eighths over the first half of the bar, sixteenths over the second;
 *             synths: the pattern's own notes (every distinct note it holds, sorted) climbing in sixteenths
 *   floor     drums: a kick on every beat and hats in sixteenths; synths: the notes alternating low / high
 *   jumble    drums: a random one of sounds 1..3 on three sixteenths in four; synths: a random pattern note
 *             on three sixteenths in four. The fills replace the track's own steps while held, and
 *             play on the bar's sixteenths whatever the track's scale (an empty synth pattern is silent).
 *             A slice track plays the drums' fills on its own slices: seq.c fill_slices
 *   octave    drums an octave up (pitch_semi 12 on the drum call; a slice track: the engine's pitch), synths an
 *             octave down (the note)
 *   chop      drums: short_gate on the drum call; synths: the gate is 25 % of the step
 *   ring      drums: long_tail on the drum call; synths: the gate is 200 % of the step
 * The PUNCH track's steps hold an effect as note[0] = 1 + its bit: 1..12 the percussive octave, 17..28 the
 * melodic one (the UI writes the same); a step's length is how long it holds. Live recording writes held
 * punch keys there (seq_punch_key with rec on while playing), per-track ones included. */

/* brain scales (the key's), 12-bit masks in BRAIN_SCALE[] */
enum { BS_MAJOR, BS_MINOR, BS_DORIAN, BS_MIXO, BS_LYDIAN, BS_PHRYGIAN, BS_HARM_MINOR, BS_PENTA, BS_PENTA_MIN,
       BS_CHROMATIC, NBS };
extern const char *const BS_NAME[NBS];
extern const uint16_t BRAIN_SCALE[NBS];
int brain_shift(int note, int key, int scale, int degree, int mode, int snap);   /* the note moved `degree` scale
                                               * steps (mode: TP_BRAIN 1 diatonic, 2 transpose); snap: diatonic at
                                               * degree 0 puts the note in the scale too (the conductor's SNAP) */
int scale_step(int note, int key, int scale, int steps);               /* a note `steps` degrees along the scale */
int scale_snap(int note, int key, int scale);                          /* the nearest scale note (ties go down) */

typedef struct {
    void (*note_on)(void *ctx, int trk, int note, int vel, int glide_ms, uint32_t tag);
    void (*note_off)(void *ctx, int trk, uint32_t tag);
    void (*drum)(void *ctx, int trk, int sound, int vel, int pitch_semi, int short_gate, int long_tail);
    void (*lock)(void *ctx, int trk, int param, int val);          /* LOCK_NONE = back to the knob */
    void (*bend)(void *ctx, int trk, int cents);                   /* the bend component, each chunk */
    void (*punch)(void *ctx, uint32_t drum_mask, uint32_t mel_mask);   /* the live FX state changed */
    void (*midi)(void *ctx, uint8_t status, uint8_t d1, uint8_t d2);
    void (*step)(void *ctx, int trk, int step);                    /* UI playheads */
    void (*scene)(void *ctx, int scene);                           /* a scene started */
    void (*metro)(void *ctx, int accent);                          /* a metronome click (accent: the bar) */
    void (*pan)(void *ctx, int trk, int pan);                      /* the arp's stereo: the track's pan offset
                                                                    * -64..63 for its next notes (0 = centre) */
    void (*drum_off)(void *ctx, int trk, int sound);               /* a drum's key / step ends (gated and loop play
                                                                    * modes stop; the engine's drumline_release) */
    void (*ghost)(void *ctx, int trk, int sound, int vel);         /* a muted track's step that would have played (the
                                                                    * scene's mute or a mute throw): each drum sound of it
                                                                    * (sound 0..), or once for a melodic track (sound -1),
                                                                    * at the step's velocity. Nothing sounds: it keys the
                                                                    * master's pump (a silent kick can drive it) */
    void *ctx;
} seq_sink_t;

#define SEQ_PENDING 16                /* note-offs a track may have waiting */
typedef struct {
    uint32_t off_at;                  /* samples left, Q8 (counted down; due under SEQ_DUE: seq.c) */
    uint32_t tag;
    uint8_t used;
    uint8_t kind;                     /* OFF_NOTE: sink note_off; OFF_PUNCH: clear a punch_seq bit;
                                       * OFF_DRUM: sink drum_off (note = the sound + 1) */
    uint8_t note;                     /* the MIDI note echoed, OFF_NO_MIDI none (0 is a note) */
} seq_off_t;
#define OFF_NO_MIDI 0xFFu
enum { OFF_NOTE, OFF_PUNCH, OFF_DRUM };

typedef struct {                      /* one track's runtime (interrupt only) */
    uint8_t pos;                      /* the step playing */
    uint8_t started;
    uint8_t dir_was;                  /* the direction the last step was found in (seq.c dir_after: another, and the
                                       * position comes from the count) */
    uint8_t grid_h, grid_len;         /* the scale (half-sixteenths a step) and length - 1 it last stepped with */
    uint32_t origin_h8;               /* when its step 1 began: half-sixteenths since start, Q8 (the phase) */
    uint8_t stall;                    /* pulse / hold: steps it still covers (the playhead goes on, in time) */
    uint8_t ratchet, ratchets;        /* multiply: hits done, hits wanted */
    uint8_t flam_gap;                 /* flam: 32nds of a step to the step's own hit after the grace (0 none) */
    uint16_t pass;                    /* passes of the pattern since start (conditions, skips, ramps) */
    /* random (PL_RAND), interrupt only: the phrase seeds, re-rolled at a generator cycle's wrap, and the
     * pool lane's cache (pattern.h LANE_POOL) */
    uint16_t jump_to;                 /* the jump component's next step, 0xFFFF none (a step to 255) */
    uint32_t st_seed_pit, st_seed_rh;
    uint16_t st_cycle, st_pool_epoch;
    uint8_t st_cyc, st_step, st_pool_lane;   /* the generator step, the step firing (ratchets reuse it), cached lane */
    uint8_t st_cover, st_last_note, st_last_vel;   /* a pulse's covered steps repeat the note that fired */
    uint32_t nstep;                   /* the steps played since its step 1: where a drum with a length of its own is
                                       * (pattern.h LANE_DLEN; a throw's loop goes round here too) */
    uint16_t start_at;                /* the first step after a start from a page (seq_start_at): step + 1, 0 none */
    uint32_t st_last_len;
    uint32_t to_next;                 /* samples to the next step, Q8 */
    uint32_t step_q8;                 /* the current step's length (ratchets, bends) */
    uint32_t rng;
    int16_t ramp_deg;                 /* ramp / random: the degree offset this pass */
    uint8_t bend_shape, bend_on;
    uint32_t bend_t, bend_len;        /* samples into the bend, its length */
    seq_off_t off[SEQ_PENDING];
    uint16_t off_mask;                /* bit i: off[i].used (the scans skip a track with none) */
    uint8_t last_note[SN];            /* the notes sounding (step mode: one step at a time) */
    uint8_t act[NSC];                 /* the step's components in force: act[SC_x] = value + 1, 0 = absent */
    uint8_t loop_on;                  /* a punch loop runs: steps loop_from .. loop_from + loop_span - 1 */
    uint8_t loop_from, loop_span;
    volatile uint8_t perc;            /* Play 2's GROUP (the UI's): 0 the engine's (a slice track drums, the rest
                                       * melodic), 1 drums, 2 melodic: seq_is_perc (the throws, fills, the filter) */
    uint16_t skip_pos;                /* the step the skips are for, 0xFFFF none */
    uint16_t loop_pass, loop_grid_pass;   /* at the punch-in: the pass count, and the grid's pass (loop_release) */
    uint16_t echo_gain;               /* the loop's velocity, Q8 (echo: x 0.7 a pass) */
    uint8_t stall_kind;               /* SC_PULSE or SC_HOLD while stall > 0 */
    uint8_t stall_p;                  /* the trick's step (a pulse plays it again) */
    volatile uint8_t bq_go, bq_f, bq_e;   /* a bar jump / loop queued for the next bar line: go to step bq_go (0xFF none), the loop bq_f .. bq_e (0 = all) */
    uint8_t nlast;                    /* notes in last_note[] */
    uint8_t last_step;                /* the step last_note[] came from */
    uint8_t last_vel, last_glide;     /* for retriggers (ratchets) */
    uint8_t ext_ticks;                /* external clock: ticks into this step */
    uint8_t fill_on;                  /* a punch fill runs: the pattern's steps are silent */
    uint8_t fill_i;                   /* the fill's note counter */
    uint8_t fill_kind;                /* 1 build, 2 floor, 3 jumble: the counter restarts when it changes */
    uint8_t nfill;                    /* synth fills: the pattern's distinct notes, sorted */
    uint8_t fill_notes[16];
    uint8_t skip_note[SN];            /* notes live recording put on step skip_pos just before it plays (the key already sounded them):
                                       * that step does not sound them again */
    uint16_t skip_kit;                /* a kit's sounds (bit k: sound k + 1), the same */
    uint8_t bend_last_set;
    int16_t bend_last;                /* cents last sent */
    int16_t bend_amp;                 /* random 2: the amplitude rolled */
    uint32_t sub_to_next;             /* ratchets: samples to the next hit, Q8 (NEVER none) */
    uint32_t age;                     /* samples since the step fired, Q8 (live record quantise) */
    int32_t off_q8;                   /* the current step's timing offset (groove, nudge), Q8 */
    step_t wv_st;                     /* the woven step playing (weave_step), while the track weaves */
    step_t eu_st;                     /* the step playing with Euclid's hits added (seq.c eu_at), when it has some */
    uint16_t eu_mask;                 /* a kit's sounds Euclid adds on the step playing (bit k: sound k + 1) */
    uint8_t wv_on;                    /* 1: the step playing is wv_st (its ratchets repeat it) */
    uint8_t none;                     /* stopped by its scene's "-" (no pattern): from step 1 when it has one again */
} seq_trk_t;

/* a kit sound's tricks as it plays (seq.c kit_step): each sound of a kit its own ratchets or flam, its pulse or hold, its
 * velocity trick (the sounds without hit settings of their own share the step's, rolled once for them all) */
typedef struct {
    uint32_t sub;                     /* samples to its next ratchet (or the flam's own hit), Q8 */
    uint8_t n, i;                     /* ratchets: hits wanted (1 none), done */
    uint8_t flam;                     /* flam: 32nds of a step from the grace to its own hit (0 none) */
    uint8_t velk;                     /* its velocity trick's value + 1 (0 none) */
    uint8_t stall, kind;              /* pulse / hold: steps it still covers, SC_PULSE or SC_HOLD */
    uint8_t svel, sp;                 /* a pulse's repeats: the hit's velocity (0 a silent one), the trick's step */
} kit_rt_t;                           /* 12 bytes */

typedef struct {
    uint8_t gen, applied;             /* lane runtime: the value last applied (LOCK_NONE = none) */
    uint8_t from, to;                 /* the ramp across this step (shape) */
    uint8_t ramp;                     /* ramping toward `to` */
    uint8_t trk;                      /* whose value is applied: a cleared lane is released through them */
    uint16_t param;
    uint32_t age, len, hold;          /* samples into the gap, its length, the part held flat before the ramp */
} lane_rt_t;

typedef struct {                      /* a player (per track; the arp's clock runs here) */
    uint8_t held[16], nheld;          /* the keys down, in order */
    uint8_t latched;                  /* hold: notes stay */
    uint8_t arp_free, arp_dir;        /* arp_free: 1 a step started it: its notes count from the step, not the beat */
    uint32_t arp_i;                   /* the arp's position in its cycle */
    uint8_t arp_note;                 /* sounding arp note + 1, 0 none (MIDI note 0 is a note) */
    uint8_t arp_vel;                  /* the last key's velocity: the arp's */
    uint8_t arp_side;                 /* stereo: the side of the next note */
    int8_t pan_sent;                  /* the pan last sent through the sink */
    uint32_t arp_to_next, arp_to_off; /* Q8 */
    uint8_t chord[SN * 2], nchord;    /* maestro: the recorded chord (up to 8 notes) */
    uint8_t maestro_root;             /* the key playing it, 0 none */
    uint8_t roll_i; uint32_t roll_to_next;
    uint8_t sounding[16], nsounding;  /* notes the player holds on the engine (for their offs) */
    uint16_t arp_first;               /* arp: arp_to_next when a key's first note started, in blocks (>> 16), + 1; 0 the
                                       * first step is done with, ARP_ARMED its note still to come (seq.c arp_again) */
    uint32_t phys[4];                 /* the keys physically down (bit note) */
    uint8_t nphys;
    uint8_t roll[SN * 2], nroll;      /* maestro: the strum in its order */
    uint8_t roll_vel;
    uint8_t arp_sp;                   /* the arp's rate as last looked at, + 1 (players_follow_par; 0: look again) */
    uint16_t drums_down;              /* a drum track: bit sound = its key is down (released through drum_off) */
    uint8_t type_seen, latch_seen;    /* TP_PLAYER and TP_P4 last seen: a change lets the old player's notes go */
    uint8_t quiet;                    /* the last key came in over MIDI: what the player plays from it is not sent */
    uint8_t pedal;                    /* the sustain pedal down (MIDI CC 64 on the track's channel): keys let go keep
                                       * their notes (a direct player's in held[], an arp's stay in it) till it is up */
    volatile uint8_t arp_chords;      /* the arp's KEYS (the UI's): 1 = each key gives it the strum's chord on that key
                                       * (chord_at: in the conductor's key and scale), not its one note (#50) */
    volatile uint8_t arp_steps;       /* the arp's STEPS (the UI's): its HITS (TP_RUP) are spread over so many, 0 = 16 */
    uint8_t arp_st;                   /* where in them its next note is */
    uint8_t sq[SN], nsq;              /* arp: the step's notes, held with the keys for the step's length */
    uint32_t sq_to_off;               /* Q8, NEVER none */
    uint8_t sroll[SN * 2], nsroll;    /* strum: a step's chord in its order, rolled */
    uint8_t sroll_i, sroll_vel;
    uint32_t sroll_to_next, sroll_left;   /* Q8: to the next note; to the chord's end (each note's off) */
    uint32_t sroll_tag;               /* TAG_STEP | the step's: a note's tag adds its index */
    uint32_t sent[4];                 /* the MIDI notes on out on the track's channel (bit note): their offs follow
                                       * them, MIDI OUT turned off meanwhile or not */
    uint8_t sent_ch;                  /* the channel they went out on (a channel changed: they end there first) */
} player_t;

typedef struct {
    patterns_t *P;                    /* the project's patterns, lanes, scenes, song */
    uint8_t (*par)[NTP_ALL];          /* each track's parameters (NALLTRK of them): TP_PLAYER.., TP_BRAIN, mutes */
    volatile uint8_t playing;
    volatile uint8_t scene;           /* the scene playing */
    volatile uint8_t cue;             /* the scene cued, 0xFF none */
    volatile uint8_t cue_end;         /* what it waits for: 0 the next bar line, 1 track 1's pattern's end, 2 or 4
                                       * a bar line that many bars from the last such (counted from the start) */
    volatile uint8_t song_on;         /* the song decides the scenes */
    volatile uint8_t song_pos, song_rep;
    volatile uint8_t ppat[NSEQT];     /* each track's pattern (the scene's, or cued per track) */
    volatile uint16_t mute;           /* bit t */
    volatile uint8_t ext, clock, send_notes;   /* clock: SEQ_CLK_* */
    volatile uint8_t metronome;       /* SEQ_METRO_*: 0 off, 1 while recording, 2 on, 3 count-in only */
    volatile uint8_t rec;             /* live recording: the keys write steps */
    volatile uint8_t rec_wait;        /* seq_rec(2): the transport waits for the first key, which lands on step 1 */
    volatile uint8_t count_in;        /* bars of count-in left before rec */
    volatile uint8_t groove_type;     /* the project's groove GR_* (the UI / engine writes); each pattern's
                                       * signed `groove` is its amount */
    float bpm, ext_bpm;
    /* the brain */
    volatile uint8_t brain_key, brain_scale, brain_deg;
    volatile uint8_t brain_src;       /* 0 off, 1..8 = track t + 1 FOLLOW: its notes set the chords (it follows nothing) */
    volatile uint8_t brain_link;      /* 0 off, 1..8 = instrument track t + 1 played from the brain's keys too */
    volatile uint16_t brain_route;    /* bit t = track t follows */
    uint32_t brain_phys[4];           /* the brain's keys down (bit note): the lowest is the chord's root */
    volatile uint32_t brain_chord;    /* the active chord: up to SN (4) MIDI notes in its bytes, ascending, 0 = none.
                                       * One aligned word, so the interrupt reads it whole (see pattern.h) */
    /* punch-in */
    uint32_t punch_keys;              /* bits NPUNCH_FX: held keys (set from the key ring, in the interrupt) */
    uint8_t punch_tgt[NPUNCH_FX];     /* each held key's target: 0xFF = its octave's group, else one track */
    uint32_t punch_seq;               /* from the punch track's steps */
    /* runtime */
    seq_trk_t t[NSEQT];
    kit_rt_t krt[NTRK][NDRUM];        /* the kit tracks' sounds' tricks (seq.c kit_step) */
    uint16_t ksub[NTRK];              /* bit i: sound i of track t has ratchets to come (krt[t][i].sub) */
    lane_rt_t lrt[NLANE];
    player_t player[NTRK];
    uint8_t pl_lock[NTRK][10];        /* a track's player settings as a lock or a MOD lane sets them (LOCK_NONE: its
                                       * knob's; seq.c s_pp: TP_PLAYER, TP_P1..P4, TP_AP1..AP4, TP_RUP) */
    uint32_t bar_to_next;             /* Q8 */
    int32_t clk_to_next;              /* Q8; the MIDI clock's goes below 0 when it waits for a stretch to end */
    uint32_t ext_since;               /* samples since the last clock tick */
    uint32_t ext_t, ext_beat;         /* the clock in's tempo: samples over ext_n ticks, and this beat's (ext_bn ticks) */
    uint16_t ext_n;
    uint8_t ext_bn, ext_lock;         /* lock: 0 no clock, 1 its first beat, 2 a beat measured */
    volatile uint32_t ext_pending;
    volatile uint8_t req_start, req_stop, req_cont, req_from_start;
    volatile int16_t req_at;          /* seq_start_at: the step the start is from (0: step 1) */
    volatile int32_t req_spp;         /* a MIDI Song Position Pointer while stopped (seq_song_position): sixteenths + 1,
                                       * the next Continue's place; 0 none */
    volatile uint8_t req_at_trk;      /* and the track whose step it is (its scale: the others' steps at that time) */
    uint8_t ext_src;                  /* the port followed while ext is on (seq_ext_from) */
    /* the clock in's loop (seq.c pll_*): a tick clock of its own, which the ticks that come in correct (phi: its last
     * tick, P: its period, the mean of the last PLL_N intervals); while it holds (pll), the steps run on their
     * timers at its tempo and the sequencer is moved onto it (slew), not stepped by each tick */
    uint32_t pll_now;                 /* the sequencer's time, samples Q8 (wraps) */
    uint32_t pll_phi, pll_last, pll_p;    /* the loop's last tick, the last arrival (pll_now's time), the period (Q8) */
    int32_t pll_slew;                 /* samples Q8 the sequencer is still to move by: > 0 it waits, < 0 it skips */
    volatile int32_t sync_q8;         /* SYNC: the steps that much before the clock (Q8; the engine sets it) */
    volatile uint32_t in_lead;        /* how far the sequencer is past the MIDI being handled (Q8; the engine sets it) */
    uint32_t pll_six, pll_r;          /* sixteenths since the start; the place of the loop's last tick, in ticks */
    uint32_t pll_sum;
    uint16_t pll_d[24];               /* the last intervals, samples */
    uint8_t pll, pll_n, pll_i, pll_on, pll_go, pll_tk;   /* steps on the loop; intervals held; the ring's next; an
                                       * arrival held; a start: the next tick is its downbeat; ticks in since a start
                                       * was asked */
    uint32_t rng;
    uint32_t step_tick;               /* sixteenths since start (the metronome, the arp grid) */
    uint8_t metro_beat;
    /* added runtime */
    volatile uint16_t kmute[NKITM];   /* the scene's kit sounds muted, per kit track (pattern.h scene_t) */
    volatile uint8_t loop_free;       /* a loop throw let go: the track goes on from where the loop left it (0: back in
                                       * time, where it would be had it never looped) */
    volatile uint8_t crop_dirty;      /* a queued loop was applied to a pattern: the main loop marks the project unsaved */
    volatile uint8_t pcue[NSEQT];     /* a pattern cued per track, 0xFF none */
    volatile uint8_t req_scene;       /* seq_set_scene: apply now, 0xFF none */
    volatile uint32_t kq[32];         /* the keys from the main loop, played in the interrupt */
    volatile uint8_t kq_w, kq_r;
    uint8_t heard[128];               /* (interrupt) a key of the FM-1's: the note its press played, through the
                                       * conductor (indexed by MIDI note 0..127 so keys held across octave shifts
                                       * don't collide), which its release ends; the Slices page selects by it */
    uint8_t quiet;                    /* (interrupt) a key from MIDI in, or its player, is playing: no MIDI notes on */
    uint32_t six_to_next;             /* samples to the next sixteenth, Q8 */
    uint32_t bar_six;                 /* sixteenths since the bar count started */
    uint32_t bar_len;                 /* the bar in sixteenths (track 1's span, at least 16) */
    uint8_t bar16;                    /* the sixteenth of the bar, from 0 (the time signature's: seq_bar_six) */
    uint8_t meter;                    /* the time signature in_bar counts (changed while playing: counted again) */
    uint8_t in_bar;                   /* the next sixteenth's place in its bar (the bar's length: the bar is over) */
    uint8_t countin_six;
    uint8_t bar_fresh;                /* the bar count just restarted: the next sixteenth is not a bar's end */
    uint16_t to_change;               /* sixteenths to the next scene change, this one counted (0 none): FILL, LAST */
    volatile uint8_t rise_kind;       /* the riser (a song slot's RISE and TAIL): 0 none, 1 rising, 2 its tail */
    volatile uint8_t cut;             /* the song is in the CUT before its next slot: the steps of T1-T8 are quiet */
    volatile uint16_t rise_at, rise_len;   /* the sixteenths of it gone (this one's start) and its length */
    volatile uint8_t cl_on, cl_slot, cl_lead;   /* looping a change (seq_loop_change): on, the song's slot it goes
                                       * into, the bars before it */
    uint8_t cl_left;                  /* the loop's bar lines to come before it jumps back */
    uint8_t ext_six;                  /* external clock: ticks into the sixteenth */
    uint8_t brain_seen[4];            /* the BRAIN track's E1..E4 last read */
    uint32_t punch_sent_d, punch_sent_m;
    uint8_t rec_note[8], rec_dest[8], rec_step[8];   /* live record: key, track * NPATT + pattern, step at note-on */
    volatile uint8_t rec_replace;     /* live record replaces: the steps the playhead passes on rec_target are
                                       * cleared, unless written in this pass (the UI's MODE) */
    volatile uint8_t rec_target;      /* the track the keys record into (the UI's) */
    volatile uint8_t rec_extend;      /* live record extends (the UI's MODE): rec_target's pattern, at its end, grows a bar
                                       * instead of going round (up to 64 steps); when the take ends it is cut back to
                                       * its last bar with notes, never below the length it had (seq_rec) */
    uint8_t ext_len0, ext_trk, ext_pat;   /* the pattern grown: its length before (0: none grown), its track, pattern */
    volatile uint8_t rec_auto;        /* the UI's MODE auto: a take that starts on an empty pattern extends it (ext_ok,
                                       * set when the take starts); on one with notes, it overdubs */
    uint8_t ext_ok, ext_noted;        /* (ext_noted: a note recorded into rec_target in this take: only then does a
                                       * pattern grow, it loops at its length till you play) */
    uint32_t rec_written[NSEQT][2];   /* steps written since the playhead last passed them (by step mod 64: a step 64 on
                                       * shares a bit, at most kept a pass longer)  */
    uint32_t rec_age[8];
    /* the weave (pattern.h weave_step): a track weaving plays its pattern crossed with wv_from's pattern wv_pat by
     * wv_rule; it weaves while its bit is in wv_live (the WEAVE page's keys, held or latched) or wv_rec (the WEAVE
     * track's steps playing). wv_from 0 = no weave set up, else the track + 1. Set by the UI, read here */
    volatile uint8_t wv_from[NSEQT], wv_pat[NSEQT], wv_rule[NSEQT];
    volatile uint16_t wv_live, wv_rec;
    volatile uint16_t wv_always;      /* the tracks whose weave plays always (PLAYS always: set up = on) */
    uint8_t wv_ppat;                  /* the WEAVE track's pattern playing (the scene's) */
    uint8_t wv_left[NSEQT];           /* sixteenths each track's recorded weave still lasts */
    uint8_t wv_rec_at[NSEQT];         /* recording: the step a held weave started on (0xFF none) */
    /* the look-ahead (engine.c): the sequencer run a block ahead of the sound, its calls queued and played at their
     * frames. ahead: how far ahead it is now (samples Q8, 0 when live); live_lead: the same while seq_keys_live plays
     * the keys, which happen at the sound's time: what they set counting from now counts from that much earlier */
    volatile uint32_t ahead;
    uint32_t live_lead;
    /* the MOD track (seq.c mod_*; pattern.h AUX_MOD): the MOD pattern playing (0xFF none), its step, the sixteenths
     * into it; its lanes (pool indexes) and their targets (trk << 9 | param), and bit i: lane i holds its target (own),
     * a knob took it until its next value (held); the knobs turned since (mod_hq: their targets, seq_mod_hand); a
     * restart due at the next sixteenth (a scene, a start); the pool's epoch the lanes were read at; the master's
     * values (proj.master: where a glide on one starts) */
    uint8_t mod_pat, mod_pos, mod_six, mod_n, mod_own, mod_held, mod_hn, mod_new;
    volatile uint8_t mod_edit;        /* (the UI) the MOD lanes' values, glide or the pattern edited: planned again now */
    uint8_t mod_muted;                /* the MOD track's mute as last seen (its end: the lanes planned again) */
    uint8_t mod_lane[NMODL];
    uint16_t mod_tgt[NMODL], mod_hq[4], mod_epoch;
    const uint8_t *mst;
} seq_t;

void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL]);
uint32_t seq_until_event(seq_t *s, uint32_t n);
void seq_advance(seq_t *s, uint32_t k, const seq_sink_t *o);
/* the look-ahead: the keys (and what they make due now: a player's first note) played at once through o, while the
 * sequencer is lead (samples Q8) ahead of the sound; seq_advance then finds none */
void seq_keys_live(seq_t *s, uint32_t lead, const seq_sink_t *o);

/* main loop / MIDI side (flag writes, picked up at the next block) */
void seq_start(seq_t *s, int from_start);
void seq_start_at(seq_t *s, int trk, int step);   /* from the top, but from track trk's step (0..): every track from
                                                  * the step it would be on then, in its loop */
void seq_stop(seq_t *s);
/* MIDI's Song Position Pointer (F2, sixteenths from the start): heard while stopped, the next Continue starts there
 * (the song: its slot and the bars into it; else each track at the step it would be on); Start (FA) is the top */
void seq_song_position(seq_t *s, int six);
/* looping a change: the song from lead bars (2 / 4 / 8) before slot k's start to CL_AFTER bars after it, again and
 * again (each pass a start from there: the notes held end, the effects' tails ring on); seq_stop ends it */
#define CL_AFTER 2
void seq_loop_change(seq_t *s, int k, int lead);
void seq_continue(seq_t *s);
void seq_ext_clock(seq_t *s);                  /* one 24-ppqn tick */
void seq_ext_start(seq_t *s);                  /* a Start or Continue in: wait for the clock's first tick */
int seq_ext_from(seq_t *s, int src, int tick); /* a clock tick (or Start, Continue, Stop: tick 0) came in on port src
                                                * (any number to 254): 1 = follow it, 0 = another port's clock is followed */
void seq_cue_scene(seq_t *s, int scene, int at);   /* at the next bar line (at 0), the end of track 1's pattern (1) or
                                               * every 2 or 4 bars (2, 4): cue_end; stopped: now */
int seq_cue_left(const seq_t *s);              /* sixteenths before the cued scene's (0: the next), -1 none */
void seq_set_scene(seq_t *s, int scene);       /* now: the scene's patterns, mutes, brain */
#define SEQ_GO_ON 0xFE                /* seq_bar_go's GO: the step it would be on had it not been looped */
void seq_bar_go(seq_t *s, int trk, int go, int from, int to);   /* jump to step GO and play the loop FROM .. TO (to 0 = all), at the next bar line (at once while stopped) */
void seq_cue_pattern(seq_t *s, int trk, int pat);   /* one track's pattern at its wrap */
float seq_tempo(const seq_t *s);
float seq_song_six(const seq_t *s, uint32_t round);   /* the song's place now in sixteenths, round and round; -1: stopped, counting
                                                * in, or on another's clock (its place between two ticks is not known) */
uint32_t seq_step_q8(const seq_t *s, int trk);     /* a step of track trk in samples Q8 (its scale, no groove) */
int seq_bar_step(const seq_t *s);                   /* the sixteenth of the bar, from 0 (UI, metronome) */
uint32_t seq_bar_six(const patterns_t *P);          /* the time signature's bar in sixteenths */

/* the keys (main loop): through the track's player and the brain, to the engine; tag = the key */
void seq_key(seq_t *s, int trk, int note, int on, int vel);
/* a key that came in over MIDI: played and recorded as seq_key's, but nothing of it goes back out (its notes, and
 * what a player makes of it: a DAW monitoring the FM-1 would loop) */
void seq_key_midi(seq_t *s, int trk, int note, int on, int vel);
void seq_key_all_off(seq_t *s, int trk);
/* the sustain pedal (MIDI CC 64) on trk: down, keys let go on a synth track keep sounding, and a recorded note lasts,
 * till it comes up (a kit's keys as before) */
void seq_pedal(seq_t *s, int trk, int on);
/* the keys held on trk let go as if lifted (a track left, a USB keyboard gone): a held arp plays on */
void seq_keys_let_go(seq_t *s, int trk);
/* ALL NOTES OFF's last word: an off for every MIDI note still on out there (after the tracks' seq_key_all_off) */
void seq_midi_notes_off(seq_t *s);
void seq_maestro_record(seq_t *s, int trk, const uint8_t *notes, int n);   /* the maestro's chord (up to 8) */
/* a key on the BRAIN track: the lowest key held is the chord's root, its pitch class against the key's tonic
 * (in the octave of middle C) sets the degree; the link track plays the key as pressed, in parallel */
void seq_brain_key(seq_t *s, int note, int on);
int seq_brain_root(const seq_t *s);   /* the note the degree stands for: the key that sets it */
/* a punch-in key: fx = the bit (0..11 the percussive octave, 16..27 the melodic one); target_trk -1 = every
 * track of that octave's group, t = that track only (the bit is moved to the track's own octave). With rec on
 * while playing the key is recorded into the PUNCH track's pattern. The latch (PUNCH track E1) is the UI's:
 * it sends on / off as the latched state changes */
void seq_punch_key(seq_t *s, int fx, int on, int target_trk);
int punch_group_of(const seq_t *s, int trk);        /* 0 percussive (a kit, or a synth track in the drums group), 1 melodic */
int seq_is_perc(const seq_t *s, int trk);           /* a kit, or a synth track in the drums group (seq_trk_t perc) */
uint32_t seq_punch_mask(const seq_t *s, int trk);   /* the 12 PX_* bits in force on track trk now (held keys aimed at
                                                     * it or its group, and the sequenced ones); the engine's per-track
                                                     * view, finer than the two masks the punch sink gets */

/* the MOD track. A lane plays from its first value: at a step with a value a step lane sets it, a glide lane sets it
 * and ramps to the lane's next value (in this pass) over the steps between; past the last value it holds; before the
 * first a glide lane ramps there from the value its target has now (a step lane waits). While a lane holds its
 * target, the pattern's own locks on it wait (they come back when it lets go). A knob turned by hand (the engine's
 * C_PARAM, C_MASTER: seq_mod_hand, in the interrupt) takes its target back until the lane's next value. A scene
 * with another MOD pattern starts it at step 1 (the same: it carries on); a lane letting go (none, "-", a mute, a
 * pattern without its target, the lane removed) gives its target back to the pattern's lock or the knob (it glides
 * there: the targets' slew); a lane of the next pattern on the same target carries on from its value. An edit
 * (mod_edit) plans the lanes again from where they are. A glide's value is sent once a block (never cutting it) */
void seq_mod_hand(seq_t *s, int trk, int param);   /* (the interrupt) a knob turned: trk MODT_MST for the master's */
int seq_mod_value(const seq_t *s, int trk, int param);   /* the value a MOD lane plays on a target now, -1 none */
static inline int mod_scale_six(int scale)         /* a MOD step's sixteenths: TS_1 .. TS_16 */
{
    static const uint8_t SIX[NTS] = {1, 1, 2, 3, 4, 5, 6, 8, 16};
    return SIX[scale < NTS ? scale : TS_1];
}

/* live / step recording (main loop) */
/* on: 0 off; 1 the keys write steps (quantised) while playing (momentary: on while REC is held); 2 the same,
 * and if the transport is started afterwards it waits for the first key, which lands on step 1 (the OP-XY's
 * live recording); count_in (bars) stays as an option on top */
void seq_rec(seq_t *s, int on);
void seq_rec_knob(seq_t *s, int trk, int param, int val);   /* REC held + a knob: a lock on the step playing */
int seq_rec_pos(const seq_t *s, int trk);           /* the step live keys land on now */
int seq_step_rec(seq_t *s, int trk, int step, int note, int vel);   /* step record: the note into the step of the
                                                     * track's pattern (overdubs; the UI moves its cursor); 1 = written */
int seq_step_add_notes(seq_t *s, int trk, int step, const uint8_t *notes, int n, int vel);   /* a step held + keys:
                                                     * each note toggled on the step; returns the notes it holds after */
/* step helpers (main loop) */
void step_set_notes(step_t *st, const uint8_t *notes, int n, int vel);
void step_toggle_note(step_t *st, int note);
int step_empty(const step_t *st);
/* a random track's active slots: the steps holding a note or a trick; when none is set, every step plays */
static inline int step_slot_set(const patterns_t *P, const tpat_t *p, int s)
{
    const step_t *st = pat_st(P, p, s);
    return !step_empty(st) || st->comp || st->comp2 || st->cond;
}
static inline int step_slot_on(const patterns_t *P, const tpat_t *p, int s)
{
    int from, to, any = 0;
    pat_loop(p, &from, &to);
    for (int i = from; i < to && !any; i++)
        any = step_slot_set(P, p, i);
    return !any || step_slot_set(P, p, s);
}
