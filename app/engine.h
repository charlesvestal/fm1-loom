/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 audio engine: the sequencer, the voices (synth + drumline per track), the sends, the two FX
 * tracks, the master; the two cores and the overload guard. engine_render() runs in the
 * audio interrupt; everything else is called from the main loop and reaches the interrupt through
 * the command queue (one 32-bit word a command, single producer / consumer), so the engines' state
 * is only ever touched by one context.
 *
 * Parameters: track t's par[NTP] (dsp/synth.h) lives in the project (proj.trk[t].par) and is
 * mirrored into the engine with engine_set(); the interrupt reads the engine's copy. */
#pragma once
#include <stdint.h>
#include "seq/seq.h"
#include "dsp/synth.h"
#include "dsp/drumline.h"
#include "dsp/d909.h"                 /* d909_res_get, d909_res_ok: the 909 cymbals' samples (the resource region) */
#include "dsp/fx.h"

extern seq_t seq;
void engine_sound_new(int trk);                  /* a preset loaded: the track's next notes start afresh (synth.h) */
#ifdef PLAT_HOST
void engine_lookahead(int on);                   /* the look-ahead on (the default) or off: LOOM_LOOKAHEAD=0 */
uint32_t engine_lookahead_most(void);            /* the most calls a block queued */
uint32_t engine_lookahead_lost(void);            /* calls that found the queue full */
#endif                      /* the sequencer (its pattern pointer is the project's) */
/* the profiler's stages (samples.c SB_PROF, tools/perf_read.py), in plat_cycles() units: the sequencer and the queue,
 * the synth's voices on the first core and the second core's job (timed where it ran), the drum tracks, FX 1, FX 2
 * (with the returns), the master, the first core waiting for the second, a stretch's set-up (the buffers, the
 * performance state, the synth's prepare, the split), the halves' sum and meters, the output's conversion, the whole
 * render; PR_SUBS counts the stretches; PR_NOTE: the notes, hits and locks the sequencer sends (inside PR_SEQ). eng_prof_worst: the stages of the slowest block since eng_prof_reset was set */
enum { PR_SEQ, PR_SYNTH0, PR_SYNTH1, PR_DRUM, PR_FX, PR_MST, PR_WAIT, PR_FX2, PR_PREP, PR_MIX, PR_OUT, PR_ALL, PR_SUBS,
       PR_NOTE, PR_SIX, PR_STEP, PR_SUB, PR_COMP, PR_LOCKS, PR_NOTES, PR_FIRE, PR_DRAIN, PR_FXJ, ENG_PROF_N };
extern volatile uint32_t eng_prof[ENG_PROF_N], eng_prof_frames, eng_prof_worst[ENG_PROF_N];
extern volatile uint8_t eng_prof_reset;
/* the slowest block's voices: [i] its time in permille of the block | (engine | 32 started | 64 core 1 | 128 sounded) << 16;
 * [NVOICE] the first stretch's split k | the first core's units << 8 | the second's << 16 | stretches << 24 */
extern volatile uint32_t eng_vworst[NVOICE + 2];
/* the blocks around the slowest one since eng_prof_reset (the oldest first; it is the 8th, 4 follow): each its whole render, the synth on each
 * core, the sequencer, the drums, the notes (permille of the block's budget), its stretches, its voices */
#define TRACE_N 12
#define TRACE_K 8
extern uint16_t trace_worst[TRACE_N][TRACE_K];
extern volatile uint32_t eng_prof_drum[NTRK];          /* each drum track's time (in PR_DRUM) */
/* the profiler's detail (samples.c SB_PROF part 6, tools/perf_read.py --detail): the parts of the mix, the master and the
 * output, and what no stage times, running totals as eng_prof's. In PR_MIX: the second core's pair and sends added in,
 * synth_bus_join (the split buses: the second core's share in, the bus's two slots, its gains and sends), the melodic
 * group's filter with the kits' sends joining after it, the synth's meters. PD_DGRPF: the drums' group filter (the DJ
 * filter on the kits, in PR_DRUM). Untimed by the stages: PD_MSTWAIT, the first core waiting for the last stretch's master
 * on the second (mst_finish); PD_GAPS, render_sub's set-up past PR_PREP, the split pairs' clearing and the sends'
 * gathering for the next block. PD_M*: master_process's parts (fx.h MP_*, in this order; on either core), PD_MC2 the
 * master's time on the second core (in PR_MST). In PR_OUT: the NaN check, the conversion (the rest: the meters).
 * eng_pd_worst: each part in the slowest block, eng_pd_max: each part's largest block, both permille of the block's
 * budget, since eng_prof_reset */
enum { PD_C2SUM, PD_JOIN, PD_MELF, PD_MMETER, PD_DGRPF, PD_MSTWAIT, PD_GAPS, PD_MGROUPS, PD_MEQ, PD_MSLOT, PD_MTAIL,
       PD_MFILT, PD_MC2, PD_OCHK, PD_OCONV, ENG_PD_N };
extern volatile uint32_t eng_pd[ENG_PD_N];
extern volatile uint16_t eng_pd_worst[ENG_PD_N], eng_pd_max[ENG_PD_N];

void engine_init(patterns_t *P, uint8_t (*par)[NTP]);    /* par: NALLTRK arrays (the project's) */
void engine_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);   /* ISR: n stereo frames, 24-bit in int32 */
int engine_live(int trk, int param);                     /* a lock's value now on a parameter, -1 none */
void engine_load(uint32_t pct);                          /* ISR, after a block: the overload guard's input */
void engine_set_core2(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void));   /* 0, 0 = one core */

/* main loop -> interrupt (queued) */
void engine_set(int trk, int param, int val);            /* a knob: the engine's par copy + the voices */
void engine_set_all(int trk);                            /* every parameter of a track (load, preset) */
void engine_key(int trk, int note, int on, int vel);     /* a key through the sequencer's player and brain */
int engine_key_heard(int note);                          /* the note that key's last press played (through the conductor), -1
                                                          * not played yet: the main loop can be ahead of the render */
void engine_keys_off(int trk);
void engine_punch(int fx, int on, int target_trk);
void engine_brain_key(int note, int on);
void engine_chord(int trk, const uint8_t *nt, int n, int on);   /* a chord pressed as one (a pad), on an instrument or COND */
void engine_master(int p, int val);
int engine_fx_room(int slot);                            /* the send's memory holds its effect (fx.h fx_room) */
int engine_master_room(void);                            /* the master's slot's memory holds its effect (fx.h) */
int32_t engine_delay_len(int trk, int q);              /* a delay's line a side in that slot (0 none) */
int engine_fits(int trk, int q, int need);               /* need blocks would find room in track trk's slot q (an FX
                                                          * track: its send; -1 the master) as the pool is now, its
                                                          * own counted free */
void engine_pool_fresh(void);                            /* the pool starts over: FX 1, FX 2, Master FX, then the
                                                          * tracks in order (a project loaded) */
void engine_panic(void);
/* the Mix page's audio mutes (the UI's, every frame): track trk's channel on (0), muted (1: its dry and sends off) or
 * wet only (2: its dry off, its sends on), and its kit keys muted (bit k: key k); faded ~5 ms. The notes play on */
enum { AMIX_ON, AMIX_MUTE, AMIX_WET };
void engine_amix(int trk, int st, int keys);
extern volatile uint8_t eng_amix[NTRK];
void engine_transport(int what);                         /* 0 stop, 1 start, 2 continue, 3 start from the top */
void engine_metronome(int mode);
void engine_tempo(int bpm_x10);                          /* the tempo in tenths of a BPM (400..3000) */
void engine_groove(int type);                            /* the project's groove type (pattern.h GR_*) */
enum { SCENE_NOW, SCENE_BAR, SCENE_END, SCENE_BARS2, SCENE_BARS4 = 5 };   /* (less one: seq.h cue_end) */

void engine_scene(int scene, int when);                  /* a scene: now (seq_set_scene), at the next bar line or at
                                                          * the end of track 1's pattern (seq_cue_scene) */

/* drum tracks (engine drumline): the Filter page's five values reach drumline_filter(). With TP_FTYPE
 * FT_DYNAMIC the knobs mean low cut = TP_CUT, compression = TP_RES, drive = TP_FENV, hi cut = TP_KTRK; any
 * other type turns the dynamic filter off. The warble throw (PX_WARBLE) on a drum track forces the dynamic
 * filter on with its low cut raised (PUNCH_HP), the other three as the knobs (or neutral when the track's
 * type is not dynamic), and sets perf_t.hp for the synth's sake. */
#define PUNCH_HP 90

/* MIDI's channels (from 0): each track on its own (TP_CHAN, tp_midi_ch: T1 on 0 ... T8 on 7 unless set); FX 1 and
 * FX 2 on 8 and 9, the master and the scenes on 10, while no track is set to them; any other channel no track is
 * set to plays the track playing (eng_midi_trk, the main loop's inst_trk()), or nothing with Setup's OTHER CHANS
 * on ignore (eng_midi_trk 0xFF) */
enum { CH_FX1 = NTRK, CH_FX2, CH_MASTER };
#define CC_THROW0 72                  /* CH_MASTER: notes 72-83 hold the drums' throws, 84-95 the melodic tracks' */
#define CC_STEP0 96                   /* CH_MASTER: notes 96-111 are the 16 step keys (ui.c pads_in) */
int engine_ch_tracks(int ch);                            /* the tracks a channel plays (bit t), 0 none */
extern volatile uint8_t eng_midi_trk;                    /* the unset channels' track: set once a frame (ui_frame,
                                                          * before cc_in_drain) from inst_trk() */

/* state for the screen (written by the interrupt) */
extern volatile uint8_t eng_step[NSEQT];                 /* playheads */
float engine_duck_now(int trk);                           /* a track's pump: how far it ducks now, 0..1 (LFO page) */
float engine_glfo_now(void);                             /* the shared LFO's value now, -1..1 (GLO's LFO page) */
int engine_cc_take(uint32_t *pkt);                       /* the main loop: the next CC / Program Change / master-channel
                                                          * note-on from MIDI in (a USB-MIDI packet), 0 none */
extern volatile uint16_t eng_peak[NALLTRK];              /* meters after the faders, Q14 (to +6 dB): the loudest
                                                          * since the UI took it (and set it to 0) */
extern volatile uint8_t eng_kit_silent;                  /* bit t: track t is a kit with no drum unit (three at once) */
extern volatile uint8_t eng_drum_hit[NDRUM];             /* eng_hit_trk's last hits (255 = full) */
extern volatile int8_t eng_hit_trk;                      /* the kit whose hits flash: the selected track, or the kit
                                                          * whose black key is held on Arrange or Mix (ui.c leds) */
extern volatile uint8_t eng_midi_hit[NTRK];              /* a note on gone out on track t's channel (255, eased out) */
extern volatile uint8_t eng_ghost[NTRK];                 /* a muted track's step that would have played: its velocity
                                                          * (the loudest since the UI took it, and set it to 0) */
void engine_trk_notes(int trk, uint32_t m[4]);         /* the card build: the keys track trk sounds (bit n: note n) */
void engine_trk_held(int trk, uint32_t m[4]);          /* pitches track trk still holds (MIDI tracks: notes sent) */
extern volatile uint8_t eng_voices, eng_voices_max;      /* sounding, and the guard's cap */
extern volatile uint16_t eng_quiet;                      /* blocks in a row the output stayed under -60 dB (to 65535) */
extern volatile uint32_t eng_guard_count;
extern volatile uint8_t eng_usb_stereo;            /* Setup's USB AUDIO stereo: tracks 1..8 not sent (no taps) */
extern volatile uint32_t eng_acid_lite_count;      /* the 303s switched to lite (engine.c ACID_LITE_ON) */
extern volatile uint16_t eng_heals;                      /* NaNs caught in the mix: the states cleared */
extern volatile uint32_t eng_punch_drum, eng_punch_mel;  /* the FX in effect */
extern volatile float eng_pump_db;                       /* the master's pump: its duck now, dB (the Master Out page) */
extern volatile float eng_clip;                          /* the master's CLIP: how deep into its knee now, 0..1 (Master EQ) */
extern volatile uint8_t eng_scene_now, eng_scene_cue;
#define SCOPE_N 256u
extern int16_t eng_scope[SCOPE_N];                       /* the last output samples, for the screen */
extern volatile uint32_t eng_scope_w;
int engine_core2_state(void);
int engine_tulle_grains(int trk, int32_t *pos, uint8_t *lvl, int max);   /* tulle's grains sounding (synth.h) */
/* a track's own slice points (dsp/sample.h cuts_t, pattern.h LANE_CUTS; the main loop's; any trk: past the tracks,
 * none). pts: the points in effect at custom with sample s (n 0: even cuts), what the voices play: *from (or 0) CUTS_*.
 * get: the ones stored, whether or not s could use them (v[0] 0: none). room: they can be stored, a lane theirs or free.
 * set: stored (v[0] 0: freed), heard from the next slice started: 0, -1 no lane free (nothing changes). refs: 0 before the project in RAM is
 * replaced (none plays till then), 1 after: as its lanes are */
smp_pts_t engine_cuts_pts(int trk, const smp_t *s, int *from);
void engine_cuts_get(int trk, cuts_t *c);
int engine_cuts_room(int trk);
int engine_cuts_set(int trk, const cuts_t *c);
void engine_cuts_refs(int on);
int engine_slot_room(int trk, int q);               /* its slot q has its memory (synth.h synth_slot_wait) */
int engine_slice_at(int trk, synth_slice_t *q);     /* what the slice engine plays on a track (synth.h; the picture) */                            /* 0 one core (never had), 1 two, 2 lost, 3 barred */
