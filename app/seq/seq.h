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
 * steps; the sequencer runs the ones that change the sequence (mute, stutter, repeat, fade, the fills,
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
 * two-sixteenth loop), repeat (a four-sixteenth loop), fade (a fading loop), build, floor, jumble (fills); its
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
NAMES_EXT(PUNCH_NAME, NPUNCH);                        /* "mute", "stutter", ... */
/* a key number 0..26 (F3 = 0) to its punch bit, -1 for the idle keys; and back */
int punch_of_key(int key);
int punch_key_of(int fx);
/* What each effect does here (the engine does warble and pan from the masks):
 *   mute      the group's (or the track's) steps and keys do not sound (mute wins over everything)
 *   stutter   the step playing at the punch-in and the next ones over two sixteenths repeat while held
 *   repeat    the same over a beat (four sixteenths)
 *   fade      stutter's span, its velocity falling to 70 % every pass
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
NAMES_EXT(BS_NAME, NBS);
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
    int (*mod_base)(const uint8_t *par, int param, int selector);   /* unlocked LFO or Osc 2 control for the active type or wave */
} seq_sink_t;

#define SEQ_PENDING 16                /* note-offs a track may have waiting */
#define SEQ_ECHOES 20                 /* notes echoing at once */
#define SEQ_HARM_KEYS 8               /* keys held with a harmony */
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

typedef struct {                      /* one track's runtime (interrupt only; scalars first for short [r+N] offsets) */
    uint8_t pos;                      /* the step playing */
    uint8_t started;
    uint8_t dir_was;
    uint8_t grid_h, grid_len;
    uint8_t stall, stall_kind, stall_p;
    uint8_t ratchet, ratchets, flam_gap;
    uint8_t loop_on, loop_from, loop_span;
    volatile uint8_t perc;
    uint8_t none;                     /* stopped by its scene's "-" (no pattern): from step 1 when it has one again */
    uint16_t off_mask;                /* bit i: off[i].used (the scans skip a track with none) */
    uint16_t pass;                    /* passes of the pattern since start (conditions, skips, ramps) */
    uint16_t jump_to;                 /* the jump component's next step, 0xFFFF none (a step to 255) */
    uint16_t skip_pos, skip_kit, eu_mask;
    uint16_t start_at, st_cycle;
    uint32_t to_next;                 /* samples to the next step, Q8 */
    uint32_t sub_to_next;             /* ratchets: samples to the next hit, Q8 (NEVER none) */
    uint32_t step_q8;                 /* the current step's length (ratchets, bends) */
    uint32_t age;                     /* samples since the step fired, Q8 (live record quantise) */
    int32_t off_q8;                   /* the current step's timing offset (groove, nudge), Q8 */
    uint32_t origin_h8;               /* when its step 1 began: half-sixteenths since start, Q8 (the phase) */
    uint32_t nstep;                   /* the steps played since its step 1 */
    uint32_t rng;
    uint32_t st_seed_pit, st_seed_rh, st_last_len;
    uint32_t bend_t, bend_len;        /* samples into the bend, its length */
    uint16_t st_pool_epoch, loop_pass, loop_grid_pass, echo_gain;
    int16_t ramp_deg, bend_last, bend_amp;
    uint8_t st_cyc, st_step, st_pool_lane, st_cover, st_last_note, st_last_vel;
    uint8_t bend_shape, bend_on, bend_last_set;
    volatile uint8_t bq_go, bq_f, bq_e;
    uint8_t nlast, last_step, last_vel, last_glide;
    uint8_t ext_ticks;
    uint8_t fill_on, fill_i, fill_kind, nfill;
    uint8_t wv_on;
    /* arrays and nested structs last */
    uint8_t last_note[SN];
    uint8_t skip_note[SN];
    uint8_t act[NSC];
    uint8_t fill_notes[16];
    step_t wv_st;
    step_t eu_st;
    seq_off_t off[SEQ_PENDING];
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

typedef struct {                      /* a player (per track; scalars first for short [r+N] offsets) */
    uint8_t nheld, latched, arp_free, arp_dir;
    uint8_t arp_note, arp_vel, arp_side; /* arp_note: sounding arp note + 1, 0 none (MIDI note 0 is a note) */
    int8_t pan_sent;
    uint8_t nchord, maestro_root, roll_i, nsounding;
    uint8_t nphys, nroll, roll_vel, arp_sp;
    uint16_t arp_first, drums_down;
    uint8_t type_seen, latch_seen, quiet, pedal;
    volatile uint8_t arp_chords, arp_steps;
    uint8_t arp_st, nsq, nsroll, sroll_i, sroll_vel, sent_ch;
    uint32_t arp_i, arp_to_next, arp_to_off, roll_to_next;
    uint32_t sq_to_off, sroll_to_next, sroll_left, sroll_tag;
    /* arrays last */
    uint8_t held[16];
    uint8_t sounding[16];
    uint8_t chord[SN * 2], roll[SN * 2], sroll[SN * 2], sq[SN];
    uint32_t phys[4], sent[4];
} player_t;

typedef struct {                      /* sequencer state: scalars first so every field fits short [r+N] offsets */
    /* 0..15: hottest byte fields (2-byte b[r+N]) */
    volatile uint8_t playing;
    volatile uint8_t rec;             /* live recording: the keys write steps */
    volatile uint8_t rec_wait;        /* seq_rec(2): the transport waits for the first key, which lands on step 1 */
    volatile uint8_t scene;           /* the scene playing */
    volatile uint8_t cue;             /* the scene cued, 0xFF none */
    volatile uint8_t cue_end;
    volatile uint8_t song_on;         /* the song decides the scenes */
    volatile uint8_t song_pos, song_rep;
    volatile uint8_t count_in;        /* bars of count-in left before rec */
    volatile uint8_t ext, clock, send_notes;
    volatile uint8_t brain_key, brain_scale, brain_deg;
    /* 16..31: hottest 16-bit fields (2-byte h[r+N]) */
    volatile uint16_t mute;           /* bit t */
    volatile uint16_t brain_route;    /* bit t = track t follows */
    volatile uint16_t wv_live, wv_rec, wv_always;
    uint16_t to_change;
    volatile uint16_t rise_at, rise_len;
    /* 32..63: hottest 32-bit/pointer/float fields (2-byte [r+N]) */
    patterns_t *P;                    /* the project's patterns, lanes, scenes, song */
    uint8_t (*par)[NTP_ALL];          /* each track's parameters (NALLTRK of them) */
    float bpm, ext_bpm;
    uint32_t six_to_next;             /* samples to the next sixteenth, Q8 */
    uint32_t step_tick;               /* sixteenths since start (the metronome, the arp grid) */
    uint32_t bar_to_next;             /* Q8 */
    volatile uint32_t ahead;
    /* remaining scalars (all within 4-byte [r+N] offsets) */
    volatile uint8_t metronome, groove_type, brain_src, brain_link;
    uint8_t quiet, bar16, meter, in_bar, countin_six, bar_fresh, metro_beat;
    uint8_t mod_pat, mod_pos, mod_six, mod_n, mod_own, mod_held, mod_hn, mod_new;
    volatile uint8_t mod_edit;
    uint8_t mod_muted;
    volatile uint8_t rise_kind, cut, cl_on, cl_slot, cl_lead;
    uint8_t cl_left, ext_six, ext_bn, ext_lock, ext_src;
    volatile uint8_t req_start, req_stop, req_cont, req_from_start, req_at_trk, req_scene;
    volatile uint8_t loop_free, crop_dirty, kq_w, kq_r;
    volatile uint8_t rec_replace, rec_target, rec_extend, rec_auto;
    uint8_t ext_len0, ext_trk, ext_pat, ext_ok, ext_noted;
    uint8_t pll, pll_n, pll_i, pll_on, pll_go, pll_tk;
    uint8_t wv_ppat;
    uint16_t ext_n, mod_epoch;
    volatile int16_t req_at;
    const uint8_t *mst;
    volatile uint32_t brain_chord;
    uint32_t punch_keys, punch_seq, punch_sent_d, punch_sent_m;
    int32_t clk_to_next, pll_slew;
    uint32_t ext_since, ext_t, ext_beat;
    volatile uint32_t ext_pending;
    volatile int32_t req_spp, sync_q8;
    volatile uint32_t in_lead;
    uint32_t pll_now, pll_phi, pll_last, pll_p, pll_six, pll_r, pll_sum;
    uint32_t rng, bar_six, bar_len, live_lead;
    volatile uint32_t run_q8;         /* time run since the timers were counted down (seq.c count): theirs less this is now */
    uint32_t ev_q8, off_q8;           /* the soonest event and note-off at that count, NEVER none (counted: still so) */
    uint8_t arps, counted;            /* bit t: its arp's next note has a time */
    uint8_t steady;                   /* nothing ran since the settings were last found as they were (seq_advance) */
    uint8_t ramps;                    /* a lane may be ramping */
    uint16_t bends;                   /* bit t: a bend was started on it (and may be over) */
    uint32_t lanes_live[(NLANE + 31) / 32];   /* bit i: lrt[i] may hold a value or a ramp */
    /* small arrays */
    volatile uint8_t ppat[NSEQT];
    volatile uint8_t pcue[NSEQT];
    volatile uint16_t kmute[NKITM];
    uint16_t ksub[NTRK];
    uint8_t mod_lane[NMODL];
    uint16_t mod_tgt[NMODL], mod_hq[4];
    uint8_t brain_seen[4];
    uint32_t brain_phys[4];
    uint8_t punch_tgt[NPUNCH_FX];
    uint16_t pll_d[24];
    uint8_t rec_note[8], rec_dest[8], rec_step[8];
    uint32_t rec_age[8];
    uint32_t rec_written[NSEQT][2];
    uint16_t rec_early;               /* bit t: the step track t is on was played early (live): the rest of its chord adds to it */
    volatile uint8_t wv_from[NSEQT], wv_pat[NSEQT], wv_rule[NSEQT];
    uint8_t wv_left[NSEQT], wv_rec_at[NSEQT];
    uint8_t pl_lock[NTRK][10];
    uint8_t echo_hi, echoing;         /* the echoes past echo_hi are free; a repeat is being played (none of its own) */
    uint8_t harm_step, harming;       /* harm_seen counts; a harmony's note is being played (none of its own) */
    uint32_t harm_seen[4];            /* the notes the step being played has already (a harmony adds none of them) */
    volatile uint32_t kq[32];
    uint8_t heard[128];
    volatile uint8_t drift[NTRK];     /* DRIFT: how much each track varies as it plays, 0 (as written) .. 100 */
    volatile uint8_t drift_every[NTRK];   /* a new variation every 1 << n passes (0..3), 4: only when asked */
    volatile uint32_t drift_seed[NTRK];   /* which variations */
    step_t drift_st;                  /* the step fire_step / fire_sub is playing, varied */
    /* large runtime arrays last */
    seq_trk_t t[NSEQT];
    kit_rt_t krt[NTRK][NDRUM];
    lane_rt_t lrt[NLANE];
    player_t player[NTRK];
    struct { uint8_t trk, key, note[3]; } harm_key[SEQ_HARM_KEYS];   /* the harmony under each key held (key 0: free; note 0:
                                       * none): let go with it, whatever the knobs and the conductor say by then */
    struct { uint32_t at, gap; uint8_t trk, note, vel, left, quiet; echo_set_t e; } echo[SEQ_ECHOES];   /* the
                                       * repeats to come (seq.c echo_*): samples to it and between them, Q8; note and vel: as
                                       * it sounds; left: with this one (0: free); e: its settings,
                                       * e.on 2: a step's own, else the knobs' as they are at each repeat */
} seq_t;

void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL]);
int seq_one_voice(const seq_t *s, int t);      /* track t's sound is mono: no voice for a harmony */
uint32_t seq_until_event(seq_t *s, uint32_t n);
/* k samples on, playing through o what falls due. A render's first call is with k 0: the settings and patterns changed
 * since the last are looked at then */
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
/* a note of the conductor's scale on trk, as it is: past its player, the conductor and a recording */
void seq_scale_key(seq_t *s, int trk, int note, int on);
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
/* the 12 PX_* bits in force on track trk now (held keys aimed at it or its group, and the sequenced ones); the
 * engine's per-track view, finer than the two masks the punch sink gets */
uint32_t seq_punch_look(const seq_t *s, int trk);
static inline uint32_t seq_punch_mask(const seq_t *s, int trk)
{
    return (s->punch_keys | s->punch_seq) ? seq_punch_look(s, trk) : 0u;
}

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
/* DRIFT: a variation of a track's pattern, made as each step fires and always from what is written, so it never wanders
 * off. Notes move by a scale step or two, on the beat to a chord tone; the pattern's first step stays. A kit keeps its
 * kick, snare and clap: its hats, shaker and conga vary, and quiet ghost snares come in. Nothing is written until
 * seq_drift_keep puts the variation playing now into the pattern (returns the steps it changed) */
#define DRIFT_HOLD 4
int seq_drift_can(const seq_t *s, int trk);        /* a kit or a track that plays notes (not slices, not the chords' source) */
int seq_drift_keep(seq_t *s, int trk);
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
