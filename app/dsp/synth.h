/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 synth: a pool of voices playing eight engines (knit, rayon, jacquard, bellows, cane, voile, sample and slice),
 * each voice with two ADSRs, a state-variable filter, a character stage, an LFO and sends. (The kit, EG_DRUMLINE, is
 * dsp/drumline.c's.)
 *
 * A track's sound is a flat byte array par[NTP] (four modules, four knobs each: engine, envelope, filter,
 * LFO; plus the play page, sends, the character stage, player and mix). Continuous values are 0..127, switches small integers (ranges in
 * tp_info()). The same index space addresses parameter locks (seq/pattern.h lane_t.param), LFO
 * destinations and MIDI CCs. The drum engine's 11 sounds take TP_DRUM0 + sound * DP_N + DP_*.
 *
 * Threads: synth_render() runs in the audio interrupt; the main loop only writes par[] bytes and
 * calls synth_note_* through the engine's command queue (app/engine.c). Float, no libm: fastmath.h. */
#pragma once
#include <stdint.h>
#include "efx.h"
#include "sample.h"

#define SY_SR 44100.0f
#define NTRK 8                        /* instrument tracks (seq/pattern.h agrees) */
#define SY_CHUNK 64                   /* control rate: envelopes, LFO, glides, locks */
#define NVOICE 16                     /* synth voices, all tracks */
#ifndef NVOICE_TRK
#define NVOICE_TRK 6                  /* the most one track takes (LOOM_TRK_VOICES=N ./build.sh --card: N, to measure) */
#endif
#ifndef NVOICE_LIGHT
#define NVOICE_LIGHT 8                /* and of a light sound (synth.c trk_light: knit at one or two voices of unison, rayon
                                       * without its ops, jacquard, bellows) */
#endif
#define TT_VOICES 2                   /* tartan's voices a track: the chord playing and the last one ringing out
                                       * (each note a chord of four oscillators; a third takes the oldest) */

/* the engines (2026-10-19: knit the subtractive voice, rayon FM, jacquard the wavetables, bellows the organ; weft,
 * stack, sync, swarm, brocade, gingham and tines gone); the kit (EG_DRUMLINE) is the drum engine, EG_SAMPLE plays a
 * sample of the bank (dsp/sample.h) pitched by the note: sample, start, length, mode (one-shot,
 * loop, reverse, pingpong). EG_SLICE plays a loop (a break) cut into even slices or at its own points, a
 * note picking one: sample, slices (4, 8, 16, 32, custom: TP_E2 0..4; custom is the sample's own points, 8 even slices
 * if it has none, and only the knob or its lock selects it), pitch (+-24 semitones about 64, TP_E3
 * 40..88), gate (how much of the slice plays). The note at the sample's root plays slice 1, the next note slice 2 ..., wrapping:
 * slice = (note - root) mod slices. A sample that states its bars (sample.h smp_t.bars) plays at the
 * tempo (its bars last as many bars of the song), the pitch knob on top; one that does not, at its own rate */
/* EG_MIDI plays nothing here: the track's notes go out on its own channel (always: its MIDI OUT does not apply),
 * and its eight knobs (TP_E1..E4, TP_X1..X4) each send a CC on that channel when they move (by hand, a lock,
 * automation); the knobs' CC numbers in TP_A..TP_R and TP_FA..TP_FR (no envelope on such a track): MIDI_CC_P */
/* EG_ACID (2026-10-30): a TB-303, X0X's (dsp/bass303.c, GPL-3.0-only: Open303 by Robin Schmidt, MIT, with jc303's
 * Devilfish ranges and dm-Rat's RAT drive), whole: its own oscillator, filter, envelopes, accent and slide. One voice a
 * track (mono whatever the Play page says), at most NACID of them (each a bass303_t in RAM). Its track's Filter page is
 * the 303's cutoff, resonance, env mod and decay (TP_CUT, TP_RES, TP_FENV, TP_KTRK), the Engine page wave, accent,
 * slide time, accent decay, the second page drive and its type (off, soft, rat); the voice's own filter and
 * envelopes are left out (the character stage, the LFO, the sends and the mix are as on any track). A note of
 * velocity ACID_ACCENT or more is accented; a note that starts while the last one is still held slides to it, and so
 * does a note with a glide (a step's glide trick, the arp's glide) after a short one: on the same pitch, a tie. */
enum { EG_KNIT, EG_RAYON, EG_JACQUARD, EG_BELLOWS, EG_CANE, EG_VOILE, EG_SAMPLE, EG_SLICE, EG_DRUMLINE, EG_MIDI,
       EG_ACID, EG_TULLE, EG_LACE, EG_TARTAN, EG_MULTI, NENGINE };                           /* (saved by number: PROJ_FORMAT 10 renumbered them; a new one
                                                      * goes last) */
/* EG_MULTI (the card build, 2026-12-08): a multisample, an SFZ file on the card (app/lmulti.c, app/sfz.c). E1 the
 * instrument (the project's MS_NINST, 1.., 0 none: its file's name; the knob goes through the card's .sfz files), E2
 * velocity (0: the note's, else this one: which layer plays), E3 tune (+-50 cents about 64), E4 mod (the file's
 * amplitude_oncc1, pitch_oncc1, cutoff_oncc1: as CC 1 at this value). Each note plays the region its key and velocity
 * fall in (none: the nearest by key), at the region's root and tune, with its loop; each region a card number of its
 * own (MS_NREG of them, lean: fm1-base cards CS_NLEAN), streamed as the sample engine's card samples */
#define MS_VOICES 10                                 /* a multi track's notes at once (others: NVOICE_TRK) */
#define MS_NINST 8                                   /* instruments a project */
#ifndef MS_NREG
#define MS_NREG 48                                   /* regions loaded at once, all instruments (card numbers; 40 until
                                                      * 2026-12-10, the code's spare sectors to the start cache) */
#endif
typedef struct {
    const void *e;                                   /* its entry (fm1-base cards cs_ent_t), 0: silent (not loaded) */
    uint8_t inst;                                    /* its instrument, 1..MS_NINST; 0: a free region */
    uint8_t lokey, hikey, lovel, hivel, root;
    uint8_t loop;                                    /* sfz.h SFZ_LOOP_* */
    int8_t vol;                                      /* dB */
    int16_t cents;                                   /* tune and transpose */
    uint16_t offs;                                   /* frames into its sample it starts (offset; its start in flash
                                                      * from there: fm1-base cse_load_bg_from) */
    uint32_t ls, le;                                 /* the file's loop said in the .sfz (le 0xFFFFFFFF: the WAV's) */
    uint8_t seq_len, seq_pos;                        /* a round robin: its turn of seq_len (1, 1: none) */
    uint8_t rel;                                     /* 1: played when the key is let go (trigger=release) */
    uint8_t rsv;
} ms_reg_t;
#define MS_REL_TAG 0x80000000u                       /* a release region's note (its tag; the seq's never have it) */
typedef struct { int16_t amp, cc1_amp, cc1_pitch, cc1_cut, veltrack; uint16_t rr; } ms_inst_t;   /* (rr: its notes so far, the
                                                     * round robins' turn) */   /* amplitude (%), the mod's (%,
                                                     * cents), amp_veltrack (%: how much velocity moves the level) */
extern ms_reg_t synth_ms[MS_NREG];                   /* the render's; the main loop writes them under plat_lock */
extern ms_inst_t synth_ms_inst[MS_NINST];
const char *ms_inst_name(int v);                     /* instrument v's name (app/lmulti.c; "-" none) */
#define NACID 2
#define ACID_ACCENT 112
/* EG_TULLE (2026-11-23): grains of a sample of the bank. Its Engine page the playhead: E1 the sample, E2 position (where
 * in it), E3 spray (each grain's position jittered, and its start in time: regular at 0, random at the top), E4 scan
 * (the position moving on its own: 0 frozen); its Sub page (TP_X1..X4) the grains: size (a grain's length, 10 .. 500
 * ms), density (grains a second, 2 .. 60), pitch (each grain detuned at random, up to an octave), width (the grains
 * across the stereo field). At most CN_SLOTS of its voices (cane's slots: a cap), their grains from one pool of
 * TL_POOL, each with its own decode window */
#define TL_POOL (8 * CN_SLOTS)                      /* each core takes grains from its own half (synth.c tl_spawn) */
#define TL_VOICE_MAX 16                              /* a note's grains at most (its voice on one core: the FM-1's budget;
                                                    * 8 until 2026-12-20, each note's own eighth of the pool) */
/* EG_LACE (2026-11-23): a modal resonator: LC_MODES tuned two-pole resonators, struck, blown or bowed. Its Engine page
 * E1 the material (the modes' ratios and how long each rings: NLACE of them), E2 bright (the higher modes' share), E3
 * damp (how fast they die; the higher sooner), E4 position (where it is struck: a comb on the modes); its Exciter page
 * (TP_X1..X4) the exciter (LX_*), stretch (the modes' spacing, about 64), spread (the modes across the stereo field),
 * hardness (the mallet's, the noise's color, the bow's pressure). At most CN_SLOTS of its voices (cane's slots: their
 * resonators' state in lc_mem) */
#define NLACE 9
#define LC_MODES 12
enum { LX_MALLET, LX_NOISE, LX_BOW, NLX };
/* EG_TARTAN (2026-11-23): Chordism (schwung-chordism, the user's, MIT) as an engine: each note a chord of four
 * oscillators, each its own wave, level and place in the stereo field. Its Engine page E1 the chord (TT_NCHORD types),
 * E2 spread (the intervals scaled, 64 as the type has them), E3 rotation (the inversions, 0..3), E4 detune (each voice
 * on, up to 50 cents); its Sub page (TP_X1..X4) the waves (TT_NWAVES sets of four), shape, width, FM (voice 1 on the
 * others' phase); its Morph page (TP_KSYNC..TP_KSUB, knit's Mod page's bytes) morph (the voices' levels, Chordism's
 * sixteen), its amount, pan morph (their places, its sixteen), sway (each voice's shape swept, a quarter cycle on: Chordism's
 * shape LFO) */
#define TT_NCHORD 18                         /* Chordism's 16, then "in key" (thirds stacked in the conductor's scale on
                                              * the note) and "conductor" (its chord now, voiced from the note up) */
#define TT_INKEY 16
#define TT_COND 17
#define TT_NWAVES 12
/* the conductor, for tartan's "in key" and "conductor" (the engine's, each block): its key (0..11), its scale (a
 * 12-bit mask from the key), its chord now (up to four MIDI notes in a word's bytes, 0 none: seq.h brain_chord) */
void synth_conductor(int key, uint16_t scale_mask, uint32_t chord);
void tartan_voices(const uint8_t *par, float *semis, float *lvl, float *pan);   /* its chord's voices (the picture) */
/* the Braids engines (dsp/braids.h, after Mutable Instruments Braids, MIT): E1 the model, E2 Braids' timbre, E3 its
 * color, E4 cane's damp, voile's breath. cane: pluck, bow, reed, flute, bell, drum, at most CN_SLOTS of its voices
 * (each a slot of CN_LEN int16 for its lines); voile: vosim, vowel, choir, whisper */
#define NCANE 6
#define NVOILE 4
#define CN_SLOTS 5                                   /* (4 until 2026-11-27: three lace tracks stole a note a step) */
#define CN_LEN 1536
static inline int eg_synth(int e) { return e >= 0 && e < NENGINE && e != EG_DRUMLINE && e != EG_MIDI; }   /* a voice
                                                                                                         * engine */
enum { SM_ONESHOT, SM_LOOP, SM_REVERSE, SM_PINGPONG, NSM };   /* the sample engine's modes (TP_E4) */
#define SL_CUSTOM 4                                  /* TP_E2: the sample's own points (none: SL_NONE even slices) */
#define SL_NCOUNT 5                                  /* the slice engine's choices: 4 << TP_E2, then custom */
#define SL_NONE 8
static inline int sl_count(int v) { return 4 << (v < 0 ? 0 : v >= SL_CUSTOM ? SL_CUSTOM - 1 : v); }   /* the even ones
                                                      * (a leftover value above custom: 32) */
static inline int sl_slices(smp_pts_t pt, int v)   /* how many slices at this choice, pt its points at custom */
{
    return v != SL_CUSTOM ? sl_count(v) : pt.n ? (int)pt.n : SL_NONE;
}
NAMES_EXT(EG_NAME, NENGINE);                       /* "knit", "rayon", ... "slice", "kit" */
NAMES_EXT(EG_KNOB, NENGINE * 4);                   /* engine e's knob k (0..3): e * 4 + k */

/* a drumline key: its model (drumline.h DM_*), the model's four knobs (names per model: DM_KNOB), then
 * random / pan / volume (-30..+20 dB, 0..127, 76 = 0 dB) and the play mode (drumline.h PM_*); then its own
 * envelope (the kit's Envelope page): attack, hold, decay (127 = off: the model's own length), lag (a delay
 * of 0..60 ms); and its own filter (the Filter page): cutoff (50 Hz .. 20 kHz), resonance, the envelope's
 * reach on the cutoff (64 = none), drive, and the type (DF_*, off by default). Neutral, the key sounds as
 * the model alone: attack 0, hold 0, decay off, lag 0, the filter off, drive 0.
 * On a drumline track TP_A..TP_R are the kit's envelope (the Kit env page): lag (a delay before every hit),
 * attack, random (randomise every model's knobs per hit, the kick's pitch excepted), length (a scale on
 * every model's length); TP_FTYPE / TP_CUT..TP_KTRK the kit's bus filter (Kit Filter: FT_DYNAMIC). */
enum { DP_MODEL, DP_K1, DP_K2, DP_K3, DP_K4, DP_RANDOM, DP_PAN, DP_VOLUME, DP_MODE,
       DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG, DP_CUT, DP_RES, DP_FENV, DP_DRIVE, DP_FTYPE,
       DP_SEND1, DP_SEND2, DP_N };                  /* (the key's own sends: a kit has no track sends) */
enum { DF_OFF, DF_LP, DF_HP, DF_BP, NDF };        /* a key's filter: off, 12 dB low-pass, high-pass, band-pass */
enum {
    TP_ENGINE, TP_E1, TP_E2, TP_E3, TP_E4,         /* Engine page: the engine and its four knobs */
    TP_VMODE, TP_PORTA, TP_BEND, TP_VOLUME,        /* Play page: poly / mono / legato, glide (0 = off), bend range
                                                     * (0 off, 1..7 semitones, 8 = an octave: tp_bend_semi); volume
                                                     * (Play 2; knit's on Levels) */
    TP_A, TP_D, TP_S, TP_R,                         /* amp ADSR */
    TP_FA, TP_FD, TP_FS, TP_FR,                     /* filter ADSR */
    TP_CUT, TP_RES, TP_FENV, TP_KTRK, TP_FTYPE,     /* Filter page (cutoff 50 Hz .. 20 kHz) and the type (FT_*); on a
                                                     * drumline track low cut / compression / drive / hi cut */
    TP_SEND1, TP_SEND2,                             /* sends: fx 1, fx 2 */
    TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST, TP_LX,  /* LFO: type (off, wave, wobble, drift, pump), then its four
                                                     * knobs as the comment below the enum says */
    TP_LX2,                                         /* a fifth LFO value: shape (wave, wobble) or envelope (drift) */
    TP_CTYPE, TP_CAMT, TP_CTONE, TP_CMIX,           /* the track's slot 1 (the slots: below): its effect (dsp/efx.h
                                                     * EF_*: the character was its first types), knobs 1 and 2, mix */
    TP_X1, TP_X2, TP_X3, TP_X4,                     /* the engine's second page (its names per engine: tp_info; "-"
                                                     * where unused): knit's interval (its Osc 2 page), osc 2's
                                                     * level, sub, noise (Levels); rayon's fall, floor, keyscale */
    TP_OCT,                                         /* Play's fourth (MIDI's Play 2): the sound's octave, 0..4 = -2..+2
                                                     * (2: as played); a preset's by its role (a bass -2). Moves the
                                                     * notes, sequenced too */
    TP_PLAYER, TP_P1, TP_P2, TP_P3, TP_P4,          /* Players: off / arp / strum / hold and its four knobs */
    TP_AP1, TP_AP2, TP_AP3, TP_AP4,                 /* the arp's second page: length, style, glide, stereo */
    TP_LEVEL, TP_PAN,                               /* Mix */
    TP_BRAIN,                                       /* follows the brain: BM_* (0 no, 1 diatonic, 2 transpose only,
                                                     * 3 harmony, 4 chord degree) */
    TP_CHAN,                                        /* MIDI: bit 0 MIDI OUT on; bits 1..5 the channel + 1, 0 the
                                                     * track's own (T1 on 1 ... T8 on 8): tp_midi_ch */
    TP_DRUM0,                                       /* the drum kit: NDRUM keys * DP_N */
    TP_DRUMX0 = TP_DRUM0 + 11 * DP_N,               /* the keys' second page of model knobs (a model with eight:
                                                     * drumline.h DM_KNOB2): NDRUM keys * DPX_N; after the
                                                     * keys, so format 14's indices (locks, CCs) stay as they were */
    TP_O2FINE = TP_DRUMX0 + 11 * 4,                 /* knit's osc 2, fine: cents about 64 (14..114 = -50..+50; its Osc 2
                                                     * page). Last, so format 15's indices stay (format 16) */
    TP_RUP,                                         /* the random player's octaves up, 0..3 (TP_P4 its octaves down).
                                                     * Last, so format 18's indices stay (format 19). On an arp its
                                                     * HITS, 0 (off) .. ARP_STEPS */
    TP_O2WAVE,                                      /* knit's osc 2, its wave (O2W_*: same, osc 1's, by default) and */
    TP_O2SHAPE,                                     /* its own saw .. square .. pulse (as osc 1's wave knob: saw, square,
                                                     * pulse only). Last, so format 21's indices stay (format 22) */
    TP_KSYNC, TP_KSWEEP, TP_KCROSS, TP_KSUB,        /* (tulle's Grain page: TP_KSYNC its grains' shape 0 smooth .. 127
                                                     * percussive, TP_KSWEEP the chance a grain plays backwards; the
                                                     * rest unused) knit's Mod page: osc 2 hard-synced to osc 1 (0 off, 1 on); the
                                                     * filter envelope on osc 2's pitch (0..48 semitones at its top);
                                                     * osc 2 on osc 1's frequency (FM, 0..127); the sub's type (KS_*).
                                                     * 0 each: as before. Last, so format 22's indices stay (format 23) */
    TP_ROPS, TP_RRATIO, TP_RDEPTH, TP_RFB,          /* rayon's Ops page: how ops 3 and 4 join its pair (RO_*), op 3's
                                                     * ratio (RO_NRATIO steps), their depth, op 4's feedback.
                                                     * 0 (off): rayon as before. Last, so format 23's indices stay
                                                     * (format 24) */
    TP_KANALOG,                                     /* knit's analog (its Levels page): drift, each note a little off,
                                                     * softer edges and some saturation (0: knit as before). Last, so
                                                     * format 24's indices stay (format 25) */
    TP_ITYPE, TP_I1, TP_I2, TP_I3,                  /* the track's slot 2 (was its insert): its effect (EF_*) and its
                                                     * knobs 1..3. Last, so format 25's indices stay (format 26) */
    TP_HPF,                                         /* its low cut (Play 2): 0 off, 1..127 a 12 dB high-pass at 20 Hz ..
                                                     * 2 kHz on each voice before its filter (the Juno-106's HPF) */
    TP_S1K3, TP_S1X1, TP_S1X2, TP_S1X3, TP_S1X4,    /* slot 1's knob 3 and extras, */
    TP_S2MIX, TP_S2X1, TP_S2X2, TP_S2X3, TP_S2X4,   /* slot 2's mix and extras (format 28: the one effects list). Last,
                                                     * so format 27's indices stay */
    TP_ME0,                                         /* the two mod envelopes (format 35): TP_ME(e, ME_*), below */
    TP_DFE0 = TP_ME0 + 14,                          /* each drum's filter envelope (format 39): TP_DFE(s, DFE_*), below.
                                                     * Last, so format 38's indices stay */
    NTP = TP_DFE0 + 11 * 2
};
/* knit's extras (its SEL list, 2026-11-27: the Prophet's), in rayon's Ops page's bytes (an engine change resets them;
 * 0 on any other engine's, so old projects and presets are knit as before): osc 1 turned down (0 full .. 127 silent: a
 * synced patch's master quiet), the sweep (TP_KSWEEP) on osc 1's pulse width instead of osc 2's pitch (0 / 1) */
enum { TP_K1CUT = TP_RDEPTH, TP_KSWTO = TP_RFB };
/* slice's PLAY MODE (its SEL list, 2026-12-12; in the same bytes): 0 one-shot, the slice plays its length whatever the
 * key does, as before; 1 gated: the key let go (a step's note ended) releases it, by the amp's release */
enum { TP_SLGATED = TP_RDEPTH };
/* a kit's FIRST NOTE (EDIT's SEL list, 2026-12-16, #81): its sounds' MIDI notes, in and out, start there (sound i on
 * the first + i), stored as a signed offset from C1 (KIT_NOTE0) in rayon's feedback byte: 0, C1, on every track
 * sound_default made (old projects too). -36..81: notes 0..117, the eleventh at most 127 */
enum { TP_KNOTE = TP_RFB };
#define KNOTE_LO (-36)
#define KNOTE_HI 81
static inline int kit_note0(const uint8_t *par) { return 36 + (int8_t)par[TP_KNOTE]; }
/* the mod envelopes (ENV's Mod Env 1 and 2; docs/superpowers/specs/2026-11-27-mod-envelopes-design.md): on each voice
 * from its note, each moving one target (ME_TGT: 0 off, else 1 + an index of ME_TARGET[], synth.c) by AMOUNT (64 = 0,
 * +-100 % of its range; pitch +-12 semitones); LOOP: attack and decay again while the key is held */
enum { ME_TGT, ME_A, ME_D, ME_S, ME_R, ME_AMT, ME_LOOP, ME_N };
#define TP_ME(e, f) (TP_ME0 + (e) * ME_N + (f))
_Static_assert(TP_ME(1, ME_N) == TP_DFE0, "two mod envelopes of ME_N");
int menv_targets(void);                          /* ME_TARGET[]'s length (TGT's values 1..this) */
int menv_target_ok(int engine, int i);           /* the engine has target i (0-based), a continuous one */
int menv_target_par(int i);                      /* its TP_* (-2: pitch) */
void menv_defaults(uint8_t *par);                /* par's mod envelopes off, at their defaults */
int menv_def(int f);                             /* the default of a mod envelope's value f (0..13) */
enum { TP_S1TYPE = TP_CTYPE, TP_S1K1 = TP_CAMT, TP_S1K2 = TP_CTONE, TP_S1MIX = TP_CMIX,
       TP_S2TYPE = TP_ITYPE, TP_S2K1 = TP_I1, TP_S2K2 = TP_I2, TP_S2K3 = TP_I3 };
/* a track's two slots (the one effects list: docs/superpowers/specs/2026-11-25-one-effects-list-design.md), each any
 * effect of the catalog (dsp/efx.h EFX[]) with its three knobs, its mix (dry 0 .. wet 127; 0 skips it) and its extras
 * (the SEL list's): TP_SLOT[slot][SL_*]. On a synth track slot 1 then slot 2 run on the track's bus, before its fader
 * and its sends; ring and tape run on each voice first (ring's sine follows each note; tape's wow bends the voices'
 * pitch, its saturation on the bus), so a voice's effects come before the bus's whatever the slots' order. (A second
 * ring on the bus, at a ratio of C4.) On a kit both on the kit's pair after its bus filter (ring at a ratio of C4, tape
 * without its wow: no pitch to bend; rumble hears the kicks alone). Effects with memory (dsp/efx.h efx_need: chorus,
 * lofi, juno a 2 KB block, rumble two, a delay or a reverb many) take it from the one pool (efx_pool) where no other
 * holds it; a slot that finds none passes dry (synth_slot_wait) */
enum { SL_EF, SL_K1, SL_K2, SL_K3, SL_MIX, SL_X1, SL_X2, SL_X3, SL_X4, SL_N };
extern const uint16_t TP_SLOT[2][SL_N];
int tp_slot_of(int p, int *j);                   /* the slot a parameter is in (0, 1; -1 none), and which (SL_*) */
_Static_assert(NTP <= 511, "a parameter's index: nine bits in the engine's queue (engine.c cq_put); a lane's is 16");
/* knit's osc 2 wave (TP_O2WAVE): osc 1's (its wave knob and the LFO on it), or its own: saw, square and pulse are
 * points of its shape's sweep (TP_O2SHAPE: turning the wave sets the shape there), triangle and sine */
enum { O2W_SAME, O2W_SAW, O2W_SQUARE, O2W_PULSE, O2W_TRI, O2W_SINE, NO2W };
/* knit's sub (TP_KSUB): a sine an octave down (as before), a square an octave down, a square two octaves down, a narrow
 * pulse two octaves down (the SH-101's three) */
enum { KS_SINE, KS_SQUARE, KS_LOW_SQUARE, KS_LOW_PULSE, NKS };
#define KSWEEP_MAX 48                                /* TP_KSWEEP: semitones */
/* rayon's ops 3 and 4 (TP_ROPS): off (its pair alone, as before); stack (4 -> 3 -> its modulator: growls, metal, digital
 * leads); layer (4 -> 3, a second pair added: a bell over a body). (No organ: bellows is the organ) */
enum { RO_OFF, RO_STACK, RO_LAYER, NRO };
#define RO_NRATIO 24
extern const float RO_RATIO[RO_NRATIO];            /* op 3's ratios (op 4 at op 3's frequency) */
static inline int o2w_shaped(int w) { return w >= O2W_SAW && w <= O2W_PULSE; }   /* the shape knob counts */
static inline int o2_shape_default(int wave)
{
    return wave == O2W_SQUARE ? 64 : wave == O2W_PULSE ? 127 : 0;
}
static inline int o2_shape_base(const uint8_t *par, int wave)
{
    return wave == par[TP_O2WAVE] ? par[TP_O2SHAPE] : o2_shape_default(wave);
}
/* the random player's octave range: how many octaves below (TP_P4, "oct down") and above (TP_RUP, "oct up") the
 * step's own a note may land, each 0..3 (0 and 0: the step's own octave only) */
static inline int rand_oct_lo(int v) { return v < 0 ? 0 : v > 3 ? 3 : v; }
static inline int rand_oct_hi(int v) { return v < 0 ? 0 : v > 3 ? 3 : v; }
/* how a track follows the conductor (TP_BRAIN): 0 and 1..2 are saved before harmony and keep their meaning;
 * 3 and 4 are appended (append only: a project stores the byte). 3 "harmony" takes each note to the nearest tone of
 * the active chord; 4 "degree" takes the note's place in the scale to pick a chord tone. See seq.c brain_note */
enum { BM_NO, BM_DIATONIC, BM_TRANSPOSE, BM_HARMONY, BM_DEGREE, NBM };
#define TP_DRUM(s, k) (TP_DRUM0 + (s) * DP_N + (k))
#define DPX_N 4                                      /* knobs 5..8 of a key's model */
#define TP_DRUMX(s, j) (TP_DRUMX0 + (s) * DPX_N + (j))
/* a drum's filter envelope, its reach DP_FENV: attack (a rise, 0 none), decay (a fall from the attack's end, 127: as the
 * amp envelope's, which it all was before 2026-12-14) */
enum { DFE_A, DFE_D, DFE_N };
#define TP_DFE(s, j) (TP_DFE0 + (s) * DFE_N + (j))
static inline int tp_is_dfe(int p) { return p >= TP_DFE0 && p < TP_DFE0 + 11 * DFE_N; }
void dfe_defaults(uint8_t *par);                     /* par's: none of their own, as the amp envelopes */
static inline int tp_is_dkey(int p) { return p >= TP_DRUM0 && p < TP_DRUMX0; }   /* a key's DP_* */
static inline int tp_is_dknob2(int p) { return p >= TP_DRUMX0 && p < TP_O2FINE; }   /* a key's knob 5..8 */
static inline int tp_dkey(int p)                     /* the kit's key (0..10) a parameter is of, -1 none */
{
    return tp_is_dkey(p) ? (p - TP_DRUM0) / DP_N : tp_is_dknob2(p) ? (p - TP_DRUMX0) / DPX_N
         : tp_is_dfe(p) ? (p - TP_DFE0) / DFE_N : -1;
}
/* the MIDI engine (EG_MIDI): its knob k 0..7 (TP_E1..E4, TP_X1..X4) from a parameter, -1 none; the parameter
 * holding knob k's CC number (TP_A..TP_R, TP_FA..TP_FR) */
static inline int midi_knob(int p)
{
    return p >= TP_E1 && p <= TP_E4 ? p - TP_E1 : p >= TP_X1 && p <= TP_X4 ? 4 + p - TP_X1 : -1;
}
static inline int midi_cc_par(int k) { return k < 4 ? TP_A + k : TP_FA + k - 4; }
static inline int midi_cc_of(int p) { return p >= TP_A && p <= TP_R ? p - TP_A : p >= TP_FA && p <= TP_FR ? 4 + p - TP_FA : -1; }
#define NMIDI_CC 120                                 /* a knob's CC: 0..119 (120..127 are the channel modes) */
#define NTP_SOUND TP_PLAYER                          /* a preset keeps par[0..TP_PLAYER): the character, the engine's
                                                      * second page (TP_X1..X4) too */

enum { VM_POLY, VM_MONO, VM_LEGATO, VM_RETRIG };   /* (retrig: mono, its envelopes from zero at every key) */
/* filter types: lp24 (two state-variable stages, 24 dB, aggressive), ladder (Moog-like, saturating feedback),
 * lp12 (one resonant stage, gentle 12 dB), hp12 (its high-pass), dynamic (drum tracks: low cut, compression,
 * drive, hi cut on the Filter page's four knobs instead of cutoff / res / env / keytrack; on a synth voice a
 * bypass), bp12 (the lp12 stage's band-pass, its peak at unity) */
enum { FT_LP24, FT_LADDER, FT_LP12, FT_HP12, FT_BP12, FT_DYNAMIC, NFT };   /* (format 14 moved FT_DYNAMIC
                                                                           * last, past bp12: project.c migrates
                                                                           * an older project's TP_FTYPE) */
/* the LFO: TP_LSPEED is one knob: 0..7 synced 2/1, 1, 1/2, 1/4, 1/8, 1/16, 1/32, 1/64
 * (counter-clockwise), 8..127 free (clockwise, 0.1..30 Hz). Per type the five values TP_LSPEED / TP_LAMT /
 * TP_LDEST / TP_LX / TP_LX2 mean:
 *   wave:    speed, amount -100..100 % (64 = 0), destination (LD_*: the module synth / envelope / filter / voice,
 *            + LD_FREE for the free-running version), parameter (TP_LX: the module's knob
 *            0..3: the engine's four, attack / decay / sustain / release, cutoff / reso / env / keytrack, volume /
 *            pitch / pan / character (its amount)), shape (TP_LX2: square, sine, ramp, saw).
 *            100 % = the destination knob's whole range; pitch = +-12 semitones.
 *   drift:   speed, amount 0..100 % (unipolar: the offset only adds), destination (LD_*), parameter (TP_LX),
 *            envelope (TP_LX2: fade in / fade out, below)
 *   wobble:  rate, vibrato amount -100..100 % (64 = 0, 100 % = +-1 semitone), volume amount -100..100 % (TP_LDEST,
 *            64 = 0), envelope (TP_LX), shape (TP_LX2: sine, saw, exponential, square, blip)
 *   pump:    source (TP_LSPEED: 0..7 tracks 1-8, 8..9 brain / punch, 10 metronome: DUCK_METRO, 11 a kit's kick: DUCK_KICK), amount 0..100 %,
 *            hold (TP_LDEST, ms), release (TP_LX, ms)
 * Regular (not free): the LFO's phase restarts on every note of the track (drift draws a fresh value too).
 * The envelope knob: 64 = none; below, the LFO fades in from the note over up to 3 s (0 = 3 s, 63 = at once);
 * above, it fades out over up to 3 s (65 = 3 s, 127 = 50 ms). */
enum { LT_OFF, LT_WAVE, LT_WOBBLE, LT_DRIFT, LT_PUMP, NLT };
/* the shared LFO (GLO's LFO page): one for the project, moving the tracks it is routed to. Its knobs live in the
 * conductor track's (AUX_BRAIN's) own LFO slots, unused by it: TP_LTYPE the shape (0 off, 1 + GS_*), TP_LSPEED the
 * rate (0..GL_SYNC_N-1 synced 16 bars .. 1/16, then free 0.02 .. 10 Hz), TP_LAMT the amount (64 = 0, -100..100 % of
 * the destination's range), TP_LDEST the destination (GD_*), TP_LX / TP_LX2 the tracks it moves (T1-T4, T5-T8: a bit
 * each), TP_P1 a kit's sound it moves (0 every one, 1..11 that key: engine.c glfo_kits). It restarts when the
 * transport starts. */
enum { GS_SINE, GS_TRI, GS_UP, GS_DOWN, GS_SQUARE, GS_RANDOM, GS_PUMP, NGS };   /* GS_PUMP (2026-12-15): it ducks the
                                                  * tracks it moves on its source's hits, as a track's pump does:
                                                  * TP_LSPEED the source (DUCK_*), TP_LAMT the depth (0..127), TP_LDEST
                                                  * the release (as the track pump's); the volume its destination */
enum { GD_CUT, GD_RES, GD_PITCH, GD_PAN, GD_VOL, GD_SEND1, GD_SEND2, GD_CHAR, NGD };
static inline int glfo_dest(const uint8_t *g)     /* the shared LFO's destination: a pump's is the volume */
{
    return g[TP_LTYPE] == 1 + GS_PUMP ? GD_VOL : g[TP_LDEST] % NGD;
}
#define GL_SYNC_N 9
#define TP_BSNAP TP_X1                           /* the conductor's SNAP (Engine's knob 4): 1 = a diatonic
                                                  * follower's notes go into the scale at degree 0 too; 0 (the
                                                  * default) they play as written until the degree moves */
#define SY_GLFO_TRK NTRK                         /* the track holding its knobs: the conductor (pattern.h AUX_BRAIN) */
enum { LD_SYNTH, LD_ENV, LD_FILTER, LD_AMP, LD_FREE = 4, NLD = 8 };   /* TP_LDEST: module (LD_AMP: "voice"), + LD_FREE = free-running */
#define LS_SYNC_N 8                                /* TP_LSPEED values below this are synced divisions */
enum { PL_OFF, PL_ARP, PL_STRUM, PL_HOLD, PL_RAND, PL_ECHO, PL_HARM, NPL };
#define NARPSPD 12
#define ARP_1_16 7                                 /* the arp's speed 1/16 (its default) */
#define ARP_STEPS 16                               /* the arp's STEPS, the most (and a new arp's): HITS spread over them */
#define ARP_GATE_LO 1                              /* the arp's shortest gate: 1/127 of its period, ~1 % (TP_AP1 / 127;
                                                    * 5 % was not short enough: the user, 2026-12-05) */
#define ARP_RANGE_DEF 1
#define ARP_GATE_DEF 64                            /* about half the arp's period */
#define STRUM_ROLL_DEF 30
#define RAND_DENSITY_DEF 64
#define RAND_NOTE_DEF 32
#define RAND_BEAT_DEF 32
#define RAND_LENGTH_DEF 16
/* arp: P1 speed (1/4D 1/4 1/8D 1/4T 1/8 1/16D 1/8T 1/16 1/16T 1/32 1/32T 1/64; before project
 * format 21 no dotted ones, before 33 no 1/4D: project.c migrates), P2 pattern (up, down, bounce (up and down, the
 * ends once), bounce+ (the ends repeated), as played, random, converge (the outer notes inward), diverge (the middle
 * outward)), P3 range 1..4 octaves, P4 hold; its page 2 is
 * TP_AP1..AP4 = gate (ARP_GATE_LO..127: the note's share of the period, ~1..100 %; before project format 38
 * short / medium / long, 0..2: project.c arp_gate), style (off, pedal, thirds, double, skip, swap, hi pedal (pedal on the
 * last note): seq.c arp_style_pos), glide (off low high), stereo (mono narrow wide). strum: P1 roll 0..63 (63 = a note per sequencer step of the
 * track), P2 pattern (up down up-down random), P3 -, P4 hold. random: P1 note %, P2 pitch %, P3 rhythm %,
 * P4 octave span; page 2 is TP_AP1..AP4 = late, length, velocity, gate (seq.c rand_notes). echo: P1 times, P2 every
 * (pattern.h EC_TICKS), P3 fade 0..EC_FADE_MAX / 127, P4 pitch (semitones a repeat, about 64); page 2 speed (% about 64),
 * gate and chance (/ 127) (seq.c echo_now). harmony: P1..P3 an interval each (HARM_IV, 0 off), P4 level / 127 (seq.c
 * harm_notes) */
#define EC_FADE_MAX 121
#define EC_TIMES_DEF 3
#define EC_EVERY_DEF 5                             /* 1/8 */
#define EC_FADE_DEF 38                             /* 30 % */
#define NHARM 14
#define HARM_3RD 6
#define HARM_5TH 8
#define HARM_LEVEL_DEF 89                          /* 70 % */
extern const int8_t HARM_IV[NHARM][2];             /* (seq.c) scale steps, and semitones in a scale that has not seven notes */

/* how a value is shown: a number, a percentage, bipolar (64 = 0), a name from the list, semitones, on / off,
 * milliseconds / seconds, the LFO speed (a division or Hz), 00..99 (the engine knobs),
 * Hz / kHz (cutoff), an LFO fade ("in 50 %" / "off" / "out 50 %"), dB */
enum { PK_NUM, PK_PCT, PK_BIP, PK_NAMES, PK_SEMI, PK_SWITCH, PK_MS, PK_HZ_SYNC, PK_NN, PK_HZ, PK_FADE, PK_DB,
       PK_SAMPLE,                                  /* a sample of the bank: its name (dsp/sample.h smp_name) */
       PK_BIPST,                                   /* semitones about 64: "+3 st" */
       PK_DMS,                                     /* a drum key's time: 0 = 0 ms, else as PK_MS */
       PK_DECAY,                                   /* the same, 127 = "off" */
       PK_LAGMS,                                   /* 0..127 = 0..60 ms */
       PK_FADER,                                   /* a track's level: dB by tp_level_gain, 0 = "off" */
       PK_CENT,                                    /* cents about 64: "+12 ct" */
       PK_LOWCUT,                                  /* the low cut: 0 = "off", else 20 Hz .. 2 kHz */
       PK_INST };                                  /* a multisample's instrument: its name (ms_inst_name) */
static inline int pk_is_choice(int kind)
{
    return kind == PK_NAMES || kind == PK_SWITCH || kind == PK_SAMPLE || kind == PK_INST;
}
typedef struct {
    name_t name;                      /* short, as on the knob row (<= 60 px) */
    uint8_t lo, hi, def;
    uint8_t kind;                     /* PK_* */
    names_t names;                    /* PK_NAMES */
} tp_info_t;
const tp_info_t *tp_info(int p, int engine);        /* engine: the track's (TP_E1..E4 names depend on it) */
int tp_auto_hi(int p, int engine);                  /* the top an LFO's range, a MOD lane's and a leftover lock's value
                                                     * keep: the parameter's hi, but slices' is 32 (never custom) */
void tp_text(int p, int v, int engine, char *num, char *unit);   /* the value as the screen shows it (<= 11, <= 4) */
/* the same, knowing the whole track: the player's knobs (TP_P1..P4) and the LFO's fields (TP_LAMT, TP_LDEST,
 * TP_LX) take their names, ranges and kinds from TP_PLAYER / TP_LTYPE */
const tp_info_t *tp_info_par(int p, const uint8_t *par);
static inline int tp_is_player_control(int p)
{
    return (p >= TP_P1 && p <= TP_AP4) || p == TP_RUP;
}
/* p is a Player control and player is a valid PL_* value. */
static inline int tp_player_default(int p, int player)
{
    static const uint8_t defaults[NPL][TP_AP4 - TP_P1 + 1] = {
        [PL_ARP] = {ARP_1_16, 0, ARP_RANGE_DEF, 0, ARP_GATE_DEF},
        [PL_STRUM] = {STRUM_ROLL_DEF},
        [PL_RAND] = {RAND_DENSITY_DEF, RAND_NOTE_DEF, RAND_BEAT_DEF, 0, 0, RAND_LENGTH_DEF},
        [PL_ECHO] = {EC_TIMES_DEF, EC_EVERY_DEF, EC_FADE_DEF, 64, 64, 64, 127},
        [PL_HARM] = {HARM_3RD, HARM_5TH, 0, HARM_LEVEL_DEF},
    };
    return p == TP_RUP ? 0 : defaults[player][p - TP_P1];
}
/* An unset Player control inherits the track's knob only when it belongs to the same Player. */
static inline int tp_player_base(const uint8_t *par, int p, int player)
{
    return par[TP_PLAYER] == player ? par[p] : tp_player_default(p, player);
}
/* p is a Player control (see tp_is_player_control). player is the selected PL_* value. */
const tp_info_t *tp_player_info(int p, int player);
/* The track's value or the effective LFO type's default. p is TP_LSPEED..TP_LX2. */
int tp_lfo_base(const uint8_t *par, int p, int type);
/* Whether p (TP_LSPEED..TP_LX2) controls the same setting for both LFO types. */
int tp_lfo_same_control(int p, int engine, int type, int other);
static inline int tp_lfo_aims(int type)
{
    return type == LT_WAVE || type == LT_DRIFT;
}
void tp_text_par(int p, int v, const uint8_t *par, char *num, char *unit);
/* the LFO's targets (wave, drift) in the order KNOB 4 turns through them: place i's module and control (TP_LDEST's
 * LD_*, TP_LX) and its name, 0 when the track has none there */
#define NLFO_TARGET 30
const char *lfo_target_at(const uint8_t *par, int i, int *mod, int *lx);
void sound_default(uint8_t *par, int engine);       /* par[NTP] for a fresh track of this engine */
/* the slot pages' picture of slot q's dirt or color (dsp/efx.h efx_char_picture: no state): drive, tape and fold the
 * transfer at u (-1..1); crush and sampler a cycle of a sine (u 0..1) held and quantised; ring two cycles of a sine
 * ring-modulated (its peak at 1); tilt the response in dB / 6 from 50 Hz (u 0) to 20 kHz (u 1). The mix is in it; mix:
 * -1 the slot's, else this one (0: the dry curve) */
float slot_picture(const uint8_t *par, int q, int mix, float u);
/* the Engine page's picture of the organ: the six drawbars' levels (16' 8' 4' 2 2/3' 2' 1 1/3', 0..1, the loudest 1) that
 * stops and pedal set (organ_prep's registration) */
void organ_bars(const uint8_t *par, float bars[6]);
/* jacquard's table t (0..8) at scan 0..1 and phase 0..1, -1..1, as a voice reads it (the engine's picture) */
float wt_value(int t, float scan, float ph);
/* its nine tables, read in place from the resource region: synth_wt_len bytes, set by the app; 0 while they are missing
 * (a sine that scan turns into a triangle plays instead). wt_missing: table t is one of them, and they are */
extern const int8_t *volatile synth_wt;
extern const uint32_t synth_wt_len;
int wt_missing(int t);
#define WT_FRAMES 8                               /* (wavetables.h's WT_NFRAME) */
/* a track's level (TP_LEVEL) as a gain: a fader's law, cubic (60 dB over 0..100: half way -18 dB), 100 = 0 dB,
 * 127 = +6.2 dB, 0 = off. The drums and the FX returns take it as is; the synth's voices with 100/127 under it
 * (their headroom: synth.c) */
static inline float tp_level_gain(int v)
{
    float x = (float)v * 0.01f;
    return x * x * x;
}
/* a pan of -64 .. 63 (TP_PAN less its middle, and what moves it) as -1 .. 1: both ends all the way (#170) */
static inline float tp_pan_pos(float p)
{
    p *= p < 0.0f ? 1.0f / 64.0f : 1.0f / 63.0f;
    return p < -1.0f ? -1.0f : p > 1.0f ? 1.0f : p;
}
static inline int tp_bend_semi(int v) { return v >= 8 ? 12 : v; }   /* TP_BEND as semitones */

/* factory presets: the sound part of par[], and its role (what it is for: the PRESETS message says it, "PAD 3/16",
 * and tools/render_presets.sh --roles plays each as it is used). Sixteen an engine, in their engine's order */
enum { RL_BASS, RL_LEAD, RL_PAD, RL_KEYS, RL_PLUCK, RL_BELL, RL_STAB, RL_STRINGS, RL_BRASS, RL_VOICE, RL_CHORD, RL_FX,
       RL_DRUM, RL_LOOP, NRL };
NAMES_EXT(RL_NAME, NRL);                          /* "bass", "lead", ... */
/* a preset's sound is its fields (PS_N: par[0..NTP_SOUND), then knit's Osc 2 and Mod pages, rayon's Ops page, knit's
 * analog), kept as canonical Huffman (gap, value) deltas from a global base and each engine's template
 * (tools/gen_presets.py) */
#define PS_N (NTP_SOUND + 41)
extern const int NPRESETS;
const char *preset_nm(int k);                   /* preset k's name (names.h) */
int preset_eng(int k);                          /* preset k's engine (EG_*) */
int preset_role(int k);                         /* preset k's role (RL_*) */
int preset_first(int engine);                   /* the first preset of an engine, -1 */
void preset_sound(uint8_t *par, int k);         /* preset k's sound into a track's par[NTP]: par[0..NTP_SOUND)
                                                 * and the sound's fields past it (PS_X) */
int huf_get(const uint8_t *buf, uint32_t *pos, const uint8_t *tab);   /* canonical Huffman decoder (presets, kits) */
extern const uint16_t PS_X[PS_N - NTP_SOUND];       /* the sound's fields past par[0..NTP_SOUND): knit's Osc 2 and Mod
                                                     * pages, rayon's Ops page, knit's analog, slot 2, the low cut, the
                                                     * slots' third knob, mix and extras (TP_O2FINE .. TP_S2X4) */

/* --------------------------------------------------------------- voices --- */
/* performance state per track, written by the sequencer / punch-in FX, read by the voices each chunk */
typedef struct {
    int16_t pitch_c;                  /* cents, from bends, ramps, punch octave */
    int16_t cut;                      /* filter cutoff offset, -127..127 */
    int8_t pan;                       /* pan offset */
    uint8_t mute;                     /* bit 0 silent (the punch's mute, the Mix page's: the voices keep running, their
                                       * sends off too); bit 1 wet only (the Mix page's: the dry off on its bus, the
                                       * sends on) */
    uint8_t send1, send2;             /* send offsets 0..127 (punch delay / reverb up) */
    uint8_t long_tail;                /* drums: decay x4 */
    uint8_t hp;                       /* high-pass 0..127 (the punch filter on drums; the engine also tells the
                                       * drumline's dynamic filter); the synth may ignore it */
} perf_t;

typedef struct synth synth_t;         /* opaque: dsp/synth.c */
void synth_glfo_restart(synth_t *s);              /* the shared LFO from its start (the transport started) */
float synth_glfo_now(const synth_t *s);            /* its value now, -1..1 (the page's picture) */
float synth_duck_now(const synth_t *s, int trk);     /* a track's pump: how far it ducks now, 0..1 (its LFO page) */
/* a MIDI track's own LFO now (engine.c sends it as CCs, pitch bend and CC 7): its type (LT_*), destination (a knob,
 * TP_E1..E4 / TP_X1..X4, LD_PITCH for the bend, LD_NONE), offset (knob units, +-127), vibrato (cents), gain (wobble's
 * or the pump's, 1 = none), and its fade's seconds in and out from a note (0 none) */
#define LD_PITCH (-2)                         /* the LFO destination "pitch" (no TP_* holds it) */
#define LD_NONE (-1)
typedef struct { int16_t type, dest; float off, cents, gain, lf_in, lf_out; } synth_mlfo_t;
void synth_midi_lfo(const synth_t *s, int trk, synth_mlfo_t *o);
static inline int midi_lfo_knob(int lx) { return lx < 4 ? TP_E1 + lx : lx < 8 ? TP_X1 + lx - 4 : LD_PITCH; }   /* (TP_LX) */
#ifdef PLAT_HOST
#define SYNTH_BYTES 16816             /* (the host's pointers are wider) */
#else
#define SYNTH_BYTES 16748             /* room for the struct (checked in synth.c: 2026-11-28, the mod envelopes) */
#endif

extern const uint8_t (*synth_kpar)[NTP];         /* the kits' values as the engine plays them, its locks, MOD lanes and
                                                  * LFOs in (engine.c epar): a kit's slots read them (0: par) */
void synth_init(synth_t *s, uint8_t (*par)[NTP]);   /* par: the tracks' parameter arrays, NTRK + 1 of them (the conductor's, SY_GLFO_TRK: the shared LFO) */
void synth_tempo(synth_t *s, float bpm);
/* notes: tag identifies a note for its off (the sequencer uses the step, the keys the key) */
void synth_note_on(synth_t *s, int trk, int note, int vel, int glide_ms, uint32_t tag);
void synth_note_off(synth_t *s, int trk, uint32_t tag);
#ifdef PLAT_HOST
int synth_held_trk(const synth_t *s, int trk);
#endif
void synth_all_off(synth_t *s, int trk);            /* -1: every track */
void synth_choke_all(synth_t *s);                   /* every voice let go and gone in ~8 ms, its release whatever it
                                                     * is (the panic: SEL + PLAY, ALL NOTES OFF) */
void synth_cut(synth_t *s);                         /* every voice silent at once, its state cleared (the engine's
                                                     * recovery from a NaN in the mix) */
void synth_bend(synth_t *s, int trk, int cents);    /* performance bend (the bend component, MIDI) */
perf_t *synth_perf(synth_t *s, int trk);            /* the track's performance state (write from the interrupt) */
#ifndef LOCK_NONE
#define LOCK_NONE 0xFFu               /* seq/pattern.h's: no lock */
#endif
#define ENV_HI 146                    /* the envelopes' attack, decay and release (amp, filter): to ~40 s (127: 10 s, as
                                       * before; past it by hand: a CC and the dice reach 127) */
void synth_lock(synth_t *s, int trk, int param, int val);   /* a parameter lock in effect (LOCK_NONE: the knob's) */
#define DUCK_METRO 10                 /* the pump's source numbers: 0..7 tracks, 8 brain, 9 punch, 10 the metronome */
#define DUCK_KICK 11                  /* 11 any kit's kick (its first key, or a key on the kick model: the master's
                                       * PB_KICK; #53) */
void synth_duck_trigger(synth_t *s, int src);      /* a hit on a duck source (0..7 tracks, 8..9 brain / punch,
                                                    * DUCK_METRO the metronome): duck LFOs listening to it drop */
/* a block: synth_prepare(n) once (the tracks' LFO, tremolo and duck values for every chunk boundary inside
 * the next n frames, n <= 512, and the meters), then synth_render(n) for each voice range, on any core: a
 * render touches only its voices' state, so 0..8 on one core and 8..16 on the other may run at once.
 * Notes, locks, bends and perf writes happen between blocks (the command queue), never during a render.
 * Every voice range must be rendered each block, with the n given to prepare. */
void synth_prepare(synth_t *s, uint32_t n);
/* render n frames (any n; chunks inside): dry L/R and the two sends (mono), added into the buffers.
 * v0..v1 is the range of voices to render (the two cores split the pool) */
void synth_render(synth_t *s, int v0, int v1, float *l, float *r, float *s1, float *s2, uint32_t n);
/* a track's character on its bus, split across the cores (synth.c bus_prepare): allowed by synth_split(s, 1) (the engine's;
 * off, a bus runs on one core and a block renders as it always did, in any ranges and frame splits); then each block,
 * after every range is rendered, synth_bus_join(n: the prepare's): the second core's share in and each such bus's
 * stage, gains and sends into the first's l, r, s1, s2. synth_bus_reset: a core's shares cleared (its render failed:
 * rendered again) */
void synth_split(synth_t *s, int on);
/* the synth tracks in the drums group (bit t; the engine's, each block before synth_prepare): never split across the
 * cores, the engine renders their voices into the drums' sum (synth_voice_trk: a voice's track) */
void synth_drum_tracks(synth_t *s, uint32_t mask);
int synth_voice_trk(const synth_t *s, int vi);
int synth_tap_trk(const synth_t *s, int vi);        /* the track a voice's render adds to (a bus's: its slots' tail rings on
                                                    * a voice of any track) */
void synth_sound_new(int trk);        /* a preset loaded on trk: its voices' next notes start afresh (lace's resonators) */         /* the modes lace runs, 4..12 (12: all; fewer: the highest left out, the level kept) */
/* the first core's own buses' buffers, free from synth_prepare until it renders its voices: synth_kit_scratch(k), five
 * of BUS_N (256) floats each (k 0..4: its pair for a bus on one core, then its pairs for the split buses), for the
 * kits' scratch (engine.c render_drums). With synth_split(s, 2) synth_prepare leaves the first core's split pairs to
 * synth_split_ready(s, n), called once the kits are done, before the first core's voices */
void synth_split_ready(synth_t *s, uint32_t n);
float *synth_kit_scratch(int k);
/* a kit's slots on its pair (engine.c, after its bus filter; the keys' sends taken before): this block's effects, knobs
 * and mixes (synth_prepare); a rumble hears kick, its kicks alone (drumline_render_kick), when given */
void synth_kit_slots(synth_t *s, int trk, float *l, float *r, const float *kick, uint32_t n);
int synth_slots_ring(synth_t *s, int trk, int sounding, uint32_t n);   /* a kit's: 1 while it sounds or a slot rings on
                                                  * after it (rumble), counted in calls of n frames */
int synth_slot_nb(const synth_t *s, int trk, int q);
int synth_slot_wait(const synth_t *s, int i);   /* the blocks slot i (track * 2 + slot) waits for (0: it has them, or
                                                 * needs none) */
#if FM1B_SD
void synth_cs_mark(efx_mask_t *m);               /* the card streams' rings' blocks into m */
int synth_cs_lend(const synth_t *s, int nb);      /* nb pool blocks held out of the audio path: the first, -1 */
void synth_cs_unlend(int at, int nb);             /* (and given back) */
void synth_cs_rings_new(synth_t *s);             /* (the render, after the voices) a ring for each card voice begun this block */
/* the card streams (synth.c smp_cs): one per synth voice, then one per kit sample cache (engine.c's NDL kits, drumline.c's
 * NDSC caches each: a cache's stream goes with it to the voice that holds it) */
#define CS_NKIT 12
#define NCS (NVOICE + CS_NKIT)
extern uint8_t cs_kit_live[CS_NKIT];             /* (a kit voice playing from kit stream k this block: its ring kept) */
int synth_cs_kit(int k, const smp_t *sm, int32_t at, float inc);   /* kit stream k for a new hit of sm from its frame at
                                                 * (forward; -1: reversed, none): the stream + 1 for its cache's st, 0 none
                                                 * (sm in flash, or kept whole) */
#endif
void synth_slots_mark(const synth_t *s, efx_mask_t *m, int skip);   /* the blocks the tracks' slots hold into m, but
                                                 * slot skip's (track * 2 + slot) */
/* part -1: every such bus; 0 or 1: every second one, from the first or the second, so the two cores may do a part each at
 * the same time (their own l, r, s1, s2; without the USB audio input's tracks: synth_tap off). synth_bus_joins: how many */
void synth_bus_join(synth_t *s, int part, float *l, float *r, float *s1, float *s2, uint32_t n);
int synth_bus_joins(const synth_t *s, uint32_t n);
void synth_share(synth_t *s, float ticks);       /* (the FM-1) after a stretch: how long the kits and the voices took, both
                                                  * cores' time halved, clock ticks a frame: which bus stays whole */
void synth_bus_reset(synth_t *s, int core);
/* the same, saying which core renders (0 the first, 1 the second: the profiler's halves) */
void synth_render_on(synth_t *s, int core, int v0, int v1, float *l, float *r, float *s1, float *s2, uint32_t n);
/* each core's track sink (the USB audio input's track channels, engine.c): while p is set, each voice that core renders
 * also adds its output, mono and before its pan (the bus's L + R it added, over its pan's two gains), times k, into
 * the 16-bit sample of its track: frame f of the render's n at p + f * stride (f < run), else p2 + (f - run) * stride,
 * plus the track. One sink a core, so one writer a sample.
 * The browser's build (PLAT_WEB, the export page's stems) keeps each track's pair instead, TAP_W 2: its left and right
 * as they went to the bus (after its pan and its sound's width), on channels 2 * track and 2 * track + 1 of a frame.
 * The device's USB audio has the ten channels of fm1.toml alone, so there it stays one mono channel a track */
#ifdef PLAT_WEB
#define TAP_W 2
#else
#define TAP_W 1
#endif
typedef struct { int16_t *p, *p2; uint32_t run, stride; float k; } synth_tap_t;
extern synth_tap_t synth_tap[2];
int synth_order(const synth_t *s, int8_t *ord);   /* the cores' queue (engine.c): the sounding voices by cost, how many
                                                     * (the simulator: all NVOICE in order) */
void synth_idle(synth_t *s, const int8_t *ord, int nord, uint32_t n);   /* the voices not in it moved n frames on */
int synth_sounding(const synth_t *s, int v0, int v1);          /* a voice in the range is sounding */
int synth_voices_used(const synth_t *s);
/* the slice engine's newest playing voice on a track (the picture): its slice (0-based) and the position in
 * the sample; 0 when none plays. Called from the main loop: a racy read of the voices, for the screen only */
int synth_slice_now(const synth_t *s, int trk, int *slice, int32_t *pos);
/* the same, with its sample and where what it plays starts and ends (a, b): an edit since may have given the slice
 * another number, or cut it elsewhere */
typedef struct { int smp; int32_t pos, a, b; } synth_slice_t;
#ifdef PLAT_HOST
int synth_held(const synth_t *s);                 /* the voices whose key is down (the simulator's) */
#endif
int synth_slice_at(const synth_t *s, int trk, synth_slice_t *q);
extern const uint8_t *synth_cuts[NTRK + 1];           /* each track's own slice points (sample.h cuts_t: a lane's values), 0
                                                    * none (the last always: no track's). Changed, and what they point at, only
                                                    * while no render runs on either core (cuts.c); a voice reads them as it
                                                    * starts a slice */
/* tulle's grains sounding on a track (the picture): each one's place in the sample and its level now (its window times
 * the voice's envelope, 0..255), at most max; how many */
int synth_tulle_grains(const synth_t *s, int trk, int32_t *pos, uint8_t *lvl, int max);
void synth_limit(synth_t *s, int max_voices);                  /* the overload guard: fewer voices */
void synth_acid_lite(synth_t *s, int on);                      /* and before it: the 303s without oversampling, tulle's grains fewer */
int synth_lock_value(const synth_t *s, int trk, int param);   /* a lock's value now, -1 none (the UI's dot) */
/* MOD VIEW (pages.c): the modulation inside one track's newest sounding voice, for the screen. The UI names the
 * track (trk; 0xFF none: nothing is written), synth_prepare writes the rest once a block, of the track it was
 * written for (of; none of its voices sounding: the free-running LFO and the shared LFO alone, stages 0). No lock:
 * a torn read draws one odd frame. cut: what the
 * filter envelope and the LFOs add to the cutoff now, in the knob's units; lp / gp: the parameter the
 * track's LFO / the shared LFO moves (-1 none, or not now), by loff / goff now (the knob's units); ast / fst:
 * the amp / filter envelope's stage (0 off, 1 attack, 2 decay, 3 sustain, 4 release), alv / flv their levels 0..1;
 * mp / moff: the parameter each mod envelope moves (-1 none, pitch, or a cutoff: cut has it) and by how much now;
 * mst / mlv: each mod envelope's stage and level, as ast / alv (stage 0: off, or no target) */
typedef struct {
    float cut, loff, goff, alv, flv, moff[2], mlv[2];
    int16_t lp, gp, mp[2];
    uint8_t trk, of, ast, fst, mst[2];
} synth_mod_t;
extern volatile synth_mod_t synth_mod;
void synth_load_hint(synth_t *s, uint32_t pct, int bt);      /* the last block's load, %: the note-start check (bt: while
                                                              * Bluetooth audio plays, a lower limit) */
extern uint32_t synth_load_steals;
enum { SC_TRACK, SC_ALL, SC_CARD, SC_RING };       /* (SC_RING: no room in the pool for its ring) */                  /* synth_notes_cut: a track's NVOICE_TRK, all NVOICE (or the load), the card's */
extern volatile uint16_t synth_notes_cut[4];               /* notes cut for a new one, by what was full */
#ifndef CS_CARD_BUDGET
#define CS_CARD_BUDGET 14                            /* the card voices that may stream at once, in channels (synth.c) */
#endif
void synth_trk_notes(const synth_t *s, int trk, uint32_t m[4]);   /* the card build's: the keys track trk sounds */
void synth_trk_held(const synth_t *s, int trk, uint32_t m[4]);    /* pitches a held voice still owns (no release tails) */
float synth_card_load(void);
extern volatile float synth_card_budget;             /* the card build: the budget now, in channels: CS_CARD_BUDGET, less
                                                      * while streams run dry (app.c card_budget_tick) */                         /* the card build: the card's load in channels (of CS_CARD_BUDGET) */                            /* notes that took a sounding voice by the load check */
/* what voice vi costs to render, in rough units for the cores' split (engine.c split_at): 0 silent, 4 an
 * ordinary voice (bellows 5), knit 3 + its unison (+ 1 osc 2, + 1 sub or noise); the Braids engines by their model
 * (braids.h: 3 .. 8, cane's bell the most) */
int synth_voice_cost(const synth_t *s, int vi);
extern volatile uint16_t synth_peak[NTRK];                     /* per track meters, Q14, decaying (UI) */
/* the profiler (samples.c SB_PROF, tools/perf_read.py): the time each voice took, by its engine, in synth_clock's
 * units (engine.c sets it: plat_cycles; none, no timing), running totals (wrapping) for each half of the pool: [0] the
 * first core's voices, [1] the second core's; [.][NENGINE] every voice's control-rate work (voice_chunk) */
extern uint32_t (*synth_clock)(void);
#if FM1B_SD
#define SY_NPROF (NENGINE + 1)                       /* synth_prof's slots: each engine's, then the chunks' (SY_NPROF - 1) */
#else
#define SY_NPROF NENGINE                             /* (the standard build: multi never plays, its slot the chunks') */
#endif
extern volatile uint32_t synth_prof[2][SY_NPROF];
extern volatile uint32_t synth_vworst[3];
extern volatile uint32_t synth_vblk[NVOICE];
extern volatile uint8_t synth_vinfo[NVOICE];
/* a track's MIDI channel (0..15) from its TP_CHAN: notes and CCs go out on it, and come in on it */
#define TP_CHAN_MAX 33                                   /* (channel 16, on) */
static inline int tp_midi_ch(const uint8_t *par, int t)
{
    int c = par[TP_CHAN] >> 1;
    return (c ? c - 1 : t) & 15;
}

#ifdef PLAT_HOST
extern uint16_t synth_host_solo;              /* the host's stems (host.c LOOM_SOLO): bits 0-7 tracks, 8 / 9 FX 1 / 2 */
#endif
