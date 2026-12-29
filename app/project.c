/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 project: the settings (tempo, tracks' sounds and mix, master), the patterns, lanes, scenes
 * and song, and the user presets; three slots in flash.
 *
 * The settings are one storage object, stored raw (small, validated on load). The patterns, lanes,
 * scenes and song (~64 KB, mostly empty steps) are one stream packed with lz.c across the slot's
 * other six objects (X0X's project.c). The first carries the raw length and a CRC of the raw bytes,
 * so a stream torn by a power cut between two objects, or one that does not unpack, is never loaded
 * as garbage: the objects' previous copies (storage.c keeps two) are tried instead, which give the
 * save before; only when no mix of copies checks out, the defaults. A save packs once to measure
 * (nothing is written if it would not fit: "MEMORY FULL") and once to write; an object whose bytes
 * did not change is not written again.
 *
 * Aux tracks keep their settings in the same par[] as the instruments: FX 1 / 2: a track's slot 1 (synth.h
 * TP_SLOT[0]: TP_CTYPE the effect, TP_CAMT, TP_CTONE, TP_S1K3 its knobs, TP_CMIX the return, TP_S1X1..X4 its
 * extras: since format 29), TP_FENV its high-pass, TP_CUT its low-pass, TP_SEND2 of FX 1 its feed into FX 2; BRAIN:
 * TP_E1..E4 mode, key, scale, degree; PUNCH: TP_E1 latch.
 * Part of the unity build, after app.h and engine.h. */
#include <stddef.h>
#include "app.h"
#include "engine.h"
#include "dsp/drumline.h"
#include "lz.c"

settings_t proj LOOM_CR;
uint8_t proj_par[NALLTRK][NTP] PLAT_POOL;
patterns_t pats PLAT_POOL;
uint32_t pat_lock(void) { return plat_lock(); }   /* (pattern.c's page allocator: the interrupt's recording takes pages too) */
void pat_unlock(uint32_t f) { plat_unlock(f); }
char user_name[NUSER_PRESETS][NAME_LEN];     /* the user presets' names ("" none) and engines, in RAM; the presets
                                                  * in the flash (OBJ_UP0, OBJ_UP1: user_preset_get) */
uint8_t user_engine[NUSER_PRESETS];
char user_kit_name[NUSER_KITS][NAME_LEN];
uint8_t proj_slot;

#define PROJ_STREAM 2u                  /* the format word of the packed objects */
#define NSTREAM (PROJ_NOBJ - 1)
#define STREAM_HDR 16u                  /* in the first object: format, raw length, raw CRC, packed length */
#define STREAM_CAP ((uint32_t)NSTREAM * (PLAT_STORE_MAX - 4u) - (STREAM_HDR - 4u))
#define RAW_LEN sizeof(patterns_t)
/* formats 32..39: the store without the tricks' conditions (pats.tcond, last: none then) */
#define RAW_LEN39 ((uint32_t)offsetof(patterns_t, tcond))
/* formats 18..31: the store without the MOD track (pats.mod, pats.scene_mod, last: an empty MOD track then) */
#define RAW_LEN31 ((uint32_t)offsetof(patterns_t, mod))
/* formats 12..17: without the kits' hit settings too (pats.hit, before them: none then) */
#define RAW_LEN17 (RAW_LEN31 - sizeof pats.hit)
/* format 10 (0.5-beta): the same store but 16 scenes of scene10_t, the song after them */
#define RAW_LEN10 (RAW_LEN17 - sizeof pats.scene + NSCENE10 * sizeof(scene10_t))
/* format 11: 32 scenes of scene11_t (one kit mute mask for every kit) */
#define RAW_LEN11 (RAW_LEN17 - sizeof pats.scene + NSCENE * sizeof(scene11_t))
/* before format 37 every pattern held its 64 steps (776 bytes: the steps, then the settings): the store then was this
 * one's less the page lists (every older length above, less PAT_GROW). load_stream moves it to pages (pages_from_old) */
#define OLD_TPAT 776u
#define OLD_PATS ((uint32_t)NSEQT * NPATT * OLD_TPAT)
#define PAT_GROW ((uint32_t)offsetof(patterns_t, weave) - OLD_PATS)
typedef char pats_then[(offsetof(patterns_t, page) == sizeof pats.pat && sizeof pats.page == NPAGE * 768u &&
                        PAT_GROW == NSEQT * NPATT * NQUART && TPAT_SET == 8u) ? 1 : -1];
typedef char scene_sizes[(sizeof(scene10_t) == 18 && sizeof(scene11_t) == 20 && sizeof(scene_t) == 26) ? 1 : -1];
typedef char songs_apart[(NSCENE10 * sizeof(scene10_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t) &&
                          NSCENE * sizeof(scene11_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t)) ? 1 : -1];   /* (an
                                                   * old song's bytes end before the new song's start) */
static uint8_t load_format;                       /* the format of the project being loaded (10, 11: migrated) */
static uint8_t migrated = 0xFF;                   /* the slot loaded from an older format and not saved since (0xFF
                                                   * none): its next touch saves it whole, never its settings alone
                                                   * beside the old format's patterns */
#define FORMAT_OK(f) ((f) >= 10u && (f) <= PROJ_FORMAT)   /* the formats a slot loads (migrate_old, before 13 glfo_defaults) */
typedef char raw_fits[(RAW_LEN < 0x100000u) ? 1 : -1];
typedef char mod_last[(RAW_LEN31 + sizeof pats.mod + sizeof pats.scene_mod == RAW_LEN39 &&
                       RAW_LEN39 + sizeof pats.tcond == RAW_LEN &&
                       offsetof(patterns_t, hit) + sizeof pats.hit == RAW_LEN31) ? 1 : -1];   /* (the MOD track after the
                                                   * hits, nothing between: an older store is its prefix) */   /* (lz.c packs up to 16 MB; the header's length is a u32) */
/* the settings object (format 15 on): the settings before the tracks as they are (SET_HDR), the packed tracks' length,
 * then the tracks packed (lz.c: a synth track's kit keys and an aux track's sound are mostly defaults). Formats 10..14
 * stored them raw, each track's par[] TP_DRUMX0 long (the keys' knobs 5..8 came in 15): SET_OLD bytes in all */
#define SET_HDR ((uint32_t)offsetof(settings_t, trk))
#define SET_TRK ((uint32_t)(sizeof proj.trk + sizeof proj.mixm + sizeof proj.mixk))   /* (packed: the tracks, then the
                                                  * Mix page's mutes, format 34; before it the tracks alone) */
_Static_assert(offsetof(settings_t, mixm) == offsetof(settings_t, trk) + sizeof(((settings_t *)0)->trk) &&
               offsetof(settings_t, mixk) == offsetof(settings_t, mixm) + NTRK, "the mutes follow the tracks");
#define SET_HDR30 (SET_HDR - (uint32_t)(NMS - MS_NMS30))   /* (format 30's: before the master filter's four) */
#define SET_HDR29 (SET_HDR - (uint32_t)(NMS - MS_NMS29))   /* (formats 10..29's: the master's sixteen values, before
                                                            * its slot's knob 3 and extras) */
#define NTP14 ((uint32_t)TP_DRUMX0)
#define TRK14 (NTP14 + NAME_LEN + 4u)
#define SET_OLD ((SET_HDR29 + NALLTRK * TRK14 + 3u) & ~3u)   /* (the struct padded to its 4-byte alignment) */
#define NTP15 ((uint32_t)TP_O2FINE)                       /* format 15's par[]: up to the keys' knobs 5..8 */
#define TRK15 (NTP15 + NAME_LEN + 4u)
#define NTP18 ((uint32_t)TP_RUP)                          /* formats 16..18's: up to knit's osc 2 fine */
#define NTP21 ((uint32_t)TP_O2WAVE)                       /* formats 19..21's: up to the random player's octaves up */
#define NTP22 ((uint32_t)TP_KSYNC)                        /* format 22's: up to knit's osc 2 shape */
#define NTP23 ((uint32_t)TP_ROPS)                         /* format 23's: up to knit's Mod page */
#define NTP24 ((uint32_t)TP_KANALOG)                      /* format 24's: up to rayon's Ops page */
#define NTP25 ((uint32_t)TP_ITYPE)                        /* format 25's: up to knit's analog */
#define NTP27 ((uint32_t)TP_S1K3)                         /* formats 26..27's: up to the insert and the low cut */
#define NTP38 ((uint32_t)TP_DFE0)                         /* formats 36..38's: up to the mod envelopes */
#define NTP35 ((uint32_t)TP_ME0)                          /* formats 28..35's: up to the slots' extras */
/* before 29 an FX track's effect was TP_ENGINE's pick, its knobs TP_E1..E4, the delay's PING WIDTH, WOBBLE and SMEAR
 * TP_X1..X3, the return TP_LEVEL: its slot 1 now (fx.h fx_pick_slot: the delay's time, repeats, tone, its fine, width,
 * wobble, smear the extras; the reverb's size, decay or motion, tone, its mode and damp (shimmer's amount) the extras;
 * the chorus's, lofi's and phaser's fourth knob their extra); TP_LEVEL 100, unused */
#define TP_FX_WIDTH TP_X1
#define TP_FX_WOBBLE TP_X2
#define TP_FX_SMEAR TP_X3
static void fx_old(uint8_t *p)
{
    uint8_t o[SL_N];
    fx_pick_slot(p[TP_ENGINE] % NFXPICK, p + TP_E1, p[TP_FX_WIDTH], p[TP_FX_WOBBLE], p[TP_FX_SMEAR], o);
    o[SL_MIX] = p[TP_LEVEL];
    for (int j = 0; j < SL_N; j++)
        p[TP_SLOT[0][j]] = o[j];
    for (int k = TP_ENGINE; k <= TP_E4; k++)
        p[k] = 0;
    for (int k = TP_X1; k <= TP_X4; k++)
        p[k] = 0;
    p[TP_LEVEL] = 100;
}
/* the random player's one octave knob before 19 (TP_P4, 0..24: PR #13's path about its centre) as down * 4 + up */
/* before 21: the arp's speeds without the dotted ones (1/4 1/4T 1/8 1/8T 1/16 1/16T 1/32 1/32T 1/64: old_arp, to
 * synth.h's order), the delay's times 1/32 1/32D 1/16 1/16D 1/8 1/8D 1/4 1/2 (the knob in eighths; now fx.h's, in tenths: 1/2,
 * which the line always halved, to 1/4: each the knob at the middle of its new tenth) */
static const uint8_t OLD_DLY[8] = {6, 32, 44, 70, 83, 108, 121, 121};
static uint8_t old_repeats(uint8_t v)            /* a delay's REPEATS before 27 (0.95 v / 127) as the knob now */
{
    float fb = 0.95f * (float)(v > 127 ? 127 : v) * (1.0f / 127.0f), best = 2.0f;
    uint8_t r = 0;
    for (int k = 0; k < 127; k++) {
        float d = fx_delay_fb(k) - fb;
        if (d < 0.0f)
            d = -d;
        if (d < best)
            best = d, r = (uint8_t)k;
    }
    return r;
}
static uint8_t old_arp(uint8_t v) { return v == LOCK_NONE ? v : v > 8u ? 10u : (uint8_t)(v + (v > 0u) + (v > 2u)); }
/* before 35 (presets 18) the delay's TIME had no 1/4D: its top, 122..127, was 1/4 (now 1/4D): as it was, 121 */
static uint8_t dl_old(uint8_t v) { return v >= FX_DL_14D && v <= 127u ? (uint8_t)(FX_DL_14D - 1) : v; }
static void kit_dl_old(uint8_t *img)             /* a kit's slots (ui.c kit_pack's order) */
{
    uint8_t *k = img + KIT_LEN16;
    if (img[NAME_LEN + TP_CTYPE] == EF_DELAY)
        img[NAME_LEN + TP_CAMT] = dl_old(img[NAME_LEN + TP_CAMT]);
    if (k[0] == EF_DELAY)
        k[1] = dl_old(k[1]);
}
/* is (t, p) a delay's TIME in the project as loaded (t a track, or MODT_MST: the master's) */
static int dl_time(int t, int p)
{
    if (t == MODT_MST)
        return p == MS_CAMT && proj.master[MS_CTYPE] == EF_DELAY;
    if (t < 0 || t >= NALLTRK || (t >= NTRK && t != AUX_FX1 && t != AUX_FX2))
        return 0;                                /* (the tracks' slots, and the sends': theirs since 29) */
    return (p == TP_CAMT && proj.trk[t].par[TP_CTYPE] == EF_DELAY) ||
           (p == TP_I1 && proj.trk[t].par[TP_ITYPE] == EF_DELAY);
}
/* before 33: no 1/4D, the slowest now (every speed one further) */
/* before 38 the arp's length was short / medium / long (0..2: 25, 50, 90 % of its period): the gate nearest each */
static uint8_t arp_gate(uint8_t v) { return v == LOCK_NONE ? v : v >= 2u ? 114u : v == 1u ? 64u : 32u; }
static uint8_t arp_up(uint8_t v) { return v == LOCK_NONE ? v : v >= NARPSPD - 1u ? (uint8_t)(NARPSPD - 1u) : (uint8_t)(v + 1u); }
/* before 28 (presets 17) a track had a character (slot 1 now: its types the catalog's first, numbered as there) and an
 * insert (slot 2: tremolo, univibe, rat, autowah as they were, wet: mix 127; juno and rumble with their mix the slot's;
 * the phaser and the chorus the sends' (their rate the send's knob nearest the LFO's at the tempo; the phaser's centre
 * the send's default, its feedback an extra; the chorus's feedback the send's default, fully wide); the echo the delay
 * (its time the nearest division, its feedback the repeats, its mix the slot's: no memory on a track yet) */
static const uint8_t OLD_CT[8] = {EF_OFF, EF_DRIVE, EF_FOLD, EF_CRUSH, EF_RING, EF_TILT, EF_TAPE, EF_SAMPLER};
enum { OI_OFF, OI_TREMOLO, OI_PHASER, OI_UNIVIBE, OI_RAT, OI_AUTOWAH, OI_CHORUS, OI_ECHO, OI_JUNO, OI_RUMBLE, NOI };
static const uint8_t OLD_IT[NOI] = {EF_OFF, EF_TREMOLO, EF_PHASER, EF_UNIVIBE, EF_RAT, EF_AUTOWAH, EF_CHORUS, EF_DELAY,
                                    EF_JUNO, EF_RUMBLE};
static const uint8_t OLD_ECHO_T[8] = {6, 19, 44, 58, 70, 83, 108, 121};   /* (the echo's 1/32 .. 1/4: the delay's time) */
static uint8_t old_rate(int ef, uint8_t v, float bpm)   /* an insert's LFO rate as the send's phaser or chorus rate */
{
    static const float SB[8] = {8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f};   /* (synth.c SYNC_BEATS) */
    float hz = v < 8u ? bpm * (1.0f / 60.0f) / SB[v] : 0.1f * fm_exp2f((float)(v - 8u) * (8.22881869f / 119.0f)), best = 1e9f;
    uint8_t r = 0;
    for (int k = 0; k < 128; k++) {
        float d = (ef == EF_PHASER ? 0.03f * fm_exp2f((float)k * (8.06f / 127.0f))
                                   : 0.05f * fm_exp2f((float)k * (6.9f / 127.0f))) - hz;
        d = d < 0.0f ? -d : d;
        if (d < best)
            best = d, r = (uint8_t)k;
    }
    return r;
}
/* an old insert (its type, its knobs) as slot 2's nine values (synth.h SL_*) */
static void old_insert(uint8_t it, const uint8_t *k, float bpm, uint8_t *o)
{
    o[SL_EF] = it < NOI ? OLD_IT[it] : EF_OFF;
    o[SL_K1] = k[0], o[SL_K2] = k[1], o[SL_K3] = k[2], o[SL_MIX] = 127;
    o[SL_X1] = o[SL_X2] = o[SL_X3] = o[SL_X4] = 0;
    switch (it < NOI ? it : OI_OFF) {
    case OI_OFF: o[SL_K1] = o[SL_K2] = o[SL_K3] = 0; break;
    case OI_PHASER: o[SL_K1] = 50, o[SL_K3] = old_rate(EF_PHASER, k[0], bpm), o[SL_X1] = k[2]; break;
    case OI_CHORUS: o[SL_K1] = old_rate(EF_CHORUS, k[0], bpm), o[SL_K3] = 20, o[SL_MIX] = k[2], o[SL_X1] = 127; break;
    case OI_ECHO:
        o[SL_K1] = OLD_ECHO_T[k[0] & 7u], o[SL_K2] = old_repeats(k[1]), o[SL_K3] = 64, o[SL_MIX] = k[2];
        o[SL_X1] = 64, o[SL_X2] = 127;
        break;
    case OI_JUNO: o[SL_K2] = k[2], o[SL_K3] = 0, o[SL_MIX] = k[1]; break;
    case OI_RUMBLE: o[SL_K3] = 0, o[SL_MIX] = k[2]; break;
    default: break;
    }
}
static void slots_fresh(uint8_t *p)                /* the slots' values past the character and the insert, as new */
{
    p[TP_S1K3] = 0;
    p[TP_S2MIX] = 127;
    for (int j = 0; j < 4; j++)
        p[TP_S1X1 + j] = p[TP_S2X1 + j] = 0;
}
static void old_slots(uint8_t *p, float bpm)       /* a track's character and insert as its slots */
{
    uint8_t o[SL_N], k[3] = {p[TP_I1], p[TP_I2], p[TP_I3]};
    p[TP_CTYPE] = p[TP_CTYPE] < 8u ? OLD_CT[p[TP_CTYPE]] : EF_OFF;
    old_insert(p[TP_ITYPE], k, bpm, o);
    for (int j = 0; j < SL_N; j++)
        p[TP_SLOT[1][j]] = o[j];
}
/* a lock or motion lane on them: the type's values as the catalog's, a knob's values (and its parameter, where it moved:
 * an insert's mix to the slot's, the phaser's feedback to its extra, the juno's tone) as old_insert's, by the track's
 * insert */
static void old_slot_lane(lane_t *L, uint8_t it, float bpm)
{
    int j = L->param == TP_I1 ? 0 : L->param == TP_I2 ? 1 : L->param == TP_I3 ? 2 : -1, i;
    for (i = 0; i < PAGE_STEPS; i++) {
        uint8_t v = L->val[i], k[3], o[SL_N];
        if (v == LOCK_NONE)
            continue;
        if (L->param == TP_CTYPE)
            L->val[i] = v < 8u ? OLD_CT[v] : EF_OFF;
        else if (L->param == TP_ITYPE)
            L->val[i] = v < NOI ? OLD_IT[v] : EF_OFF;
        else if (j == 0 && (it == OI_PHASER || it == OI_CHORUS || it == OI_ECHO)) {   /* (a rate, the echo's time) */
            k[0] = v, k[1] = k[2] = 0;
            old_insert(it, k, bpm, o);
            L->val[i] = o[it == OI_PHASER ? SL_K3 : SL_K1];
        } else if (j == 1 && it == OI_ECHO)
            L->val[i] = old_repeats(v);
    }
    if (j < 0)
        return;
    if (it == OI_PHASER && j != 1)               /* (its rate to knob 3, its feedback to its extra) */
        L->param = j ? TP_S2X1 : TP_I3;
    else if ((it == OI_CHORUS || it == OI_ECHO || it == OI_RUMBLE) && j == 2)
        L->param = TP_S2MIX;
    else if (it == OI_JUNO && j)                 /* (its mix to the slot's, its tone to knob 2) */
        L->param = j == 1 ? TP_S2MIX : TP_I2;
}
static const uint8_t OLD_OCT[25] = {15, 11, 7, 14, 10, 6, 13, 9, 5, 12, 8, 4, 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15};
typedef char settings_head_fits[(SET_HDR + 4u + 64u <= PLAT_STORE_MAX && SET_OLD == 3804u) ? 1 : -1];   /* (format 14's size) */
typedef char trk_layout[(offsetof(trk_t, name) == NTP && sizeof(trk_t) == NTP + NAME_LEN + 4u) ? 1 : -1];
typedef char preset_packed[(sizeof(user_preset_t) == NAME_LEN + 42u + NTP_SOUND &&
                            offsetof(user_preset_t, me) + 14u - offsetof(user_preset_t, o2fine) == PS_N - NTP_SOUND) ? 1 : -1];   /* (no
                                                  * padding; the fields past par[] in PS_X's order: ui.c copies them so) */
#define PRESET_OLD (NAME_LEN + 1u + NTP_SOUND)                    /* formats 6..8: a user preset without its fine */
#define PRESET_V11 (NAME_LEN + 2u + NTP_SOUND)                    /* 9..11: without osc 2's wave and shape */
#define PRESET_V12 (NAME_LEN + 4u + NTP_SOUND)                    /* 12: without knit's Mod page */
#define PRESET_V13 (NAME_LEN + 8u + NTP_SOUND)                    /* 13: without rayon's Ops page */
#define PRESET_V14 (NAME_LEN + 12u + NTP_SOUND)                   /* 14: without knit's analog */
#define PRESET_V15 (NAME_LEN + 13u + NTP_SOUND)                   /* 15: without the insert */
#define PRESET_V16 (NAME_LEN + 18u + NTP_SOUND)                   /* 16: without the slots' third knob, mix, extras */
#define PRESETS_OLD_N 16u                                          /* (presets formats 6 .. 18 held 16) */
#define PRESETS_V7 (4u + PRESETS_OLD_N * PRESET_OLD)              /* 6, 7: the user presets alone */
#define OLD_KITS 4u                                               /* formats 8..10: four user kits */
#define PRESETS_V8 (PRESETS_V7 + OLD_KITS * KIT_LEN16)            /* 8: the user kits after them */
#define PRESETS_KITS11 (4u + PRESETS_OLD_N * PRESET_V11)          /* 9..11: where the kits start */
#define PRESETS_V10 (PRESETS_KITS11 + OLD_KITS * KIT_LEN16)      /* 9, 10: four kits */
#define PRESETS_V11 (PRESETS_KITS11 + NUSER_KITS * KIT_LEN16)    /* 11: eight */
#define PRESETS_KITS12 (4u + PRESETS_OLD_N * PRESET_V12)          /* 12: where the kits start */
#define PRESETS_V12 (PRESETS_KITS12 + NUSER_KITS * KIT_LEN16)
#define PRESETS_KITS13 (4u + PRESETS_OLD_N * PRESET_V13)          /* 13: where the kits start */
#define PRESETS_V13 (PRESETS_KITS13 + NUSER_KITS * KIT_LEN16)
#define PRESETS_KITS14 (4u + PRESETS_OLD_N * PRESET_V14)          /* 14: where the kits start */
#define PRESETS_V14 (PRESETS_KITS14 + NUSER_KITS * KIT_LEN16)
#define PRESETS_KITS15 (4u + PRESETS_OLD_N * PRESET_V15)          /* 15: where the kits start */
#define PRESETS_V15 (PRESETS_KITS15 + NUSER_KITS * KIT_LEN16)
#define PRESETS_KITS16 (4u + PRESETS_OLD_N * PRESET_V16)          /* 16: where the kits start */
#define PRESETS_V16 (PRESETS_KITS16 + NUSER_KITS * KIT_LEN16)
#define PRESET_V19 ((uint32_t)sizeof(user_preset_t) - 14u)       /* 17 .. 19: without the mod envelopes */
#define PRESETS_KITS18 (4u + 16u * PRESET_V19)                     /* 17, 18: where the kits start (16 presets) */
#define PRESETS_LEN18 (PRESETS_KITS18 + NUSER_KITS * KIT_LEN17)
#define PRESETS_KITS 4u                                            /* 19: the kits alone (the presets: OBJ_UP0, 1) */
#define PRESETS_LEN20 (PRESETS_KITS + NUSER_KITS * KIT_LEN17)      /* 19, 20: without the drums' filter envelopes */
#define PRESETS_LEN (PRESETS_KITS + NUSER_KITS * KIT_LEN)
#define UP_PER 32                                                  /* user presets an object (OBJ_UP0, OBJ_UP1) */
#define UP_LEN (4u + UP_PER * (uint32_t)sizeof(user_preset_t))
typedef char presets_fit[(PRESETS_LEN <= PLAT_STORE_MAX && PRESETS_LEN18 <= PLAT_STORE_MAX && UP_LEN <= PLAT_STORE_MAX && PRESETS_V7 == 836u &&
                          NUSER_PRESETS == 2 * UP_PER && OBJ_UP1 == OBJ_UP0 + 1) ? 1 : -1];
#define PRESETS_FORMAT 21u               /* 21: a kit's drums' filter envelopes (KIT_LEN; older: as their amp envelopes);
                                          * 20: the mod envelopes (user_preset_t me; older: off);
                                          * 19: 64 user presets, 32 an object of their own in the pool (OBJ_UP0, OBJ_UP1:
                                          *     the presets object the kits alone; 17, 18 moved there at boot);
                                          * 18: the delay's 1/4D (as 17; a delay TIME's 122..127 as 121: dl_old);
                                          * 17: the one effects list: the slots' third knob, mix and extras (user_preset_t
                                          *     s1k3 .. s2x), a kit's slot 2 and slot 1's third knob (KIT_LEN); the
                                          *     character's and the insert's values as the slots' (project.c old_slots);
                                          * 16: the insert (user_preset_t itype, i1, i2, i3);
                                          * 15: knit's analog (user_preset_t kanalog);
                                          * 14: rayon's Ops page (user_preset_t rops, rratio, rdepth, rfb);
                                          * 13: knit's Mod page (user_preset_t ksync, ksweep, kcross, ksub);
                                          * 12: knit's osc 2 wave and shape (user_preset_t o2wave, o2shape);
                                          * 11: eight user kits (10 and 9 held four, loaded as K1..K4);
                                          * 10: as 9, its kits' keys on the new models (11..20: keys_fix leaves them);
                                          * 9: knit's osc 2 fine (user_preset_t o2fine), the kits after; 8: the user kits;
                                          * 7: the filter type off (FT_DYNAMIC) moved past bp12 (TP_FTYPE 4/5 swap, below);
                                          * 6: the octave (TP_OCT); 5: the engine's second page (TP_X1..X4); 4: no tape send (TP_SENDT);
                                          * 3: the character stage; 2: engine 0 is weft */

static uint32_t packed_len;             /* the last save's (or load's) packed stream, bytes */
int project_mem_pct(void) { return (int)((packed_len * 100u + STREAM_CAP - 1u) / STREAM_CAP); }

/* ---- defaults ------------------------------------------------------------------------------- */

static void apply_preset(trk_t *t, int k)
{
    char b[TXT_MAX];
    const char *n;
    int i;
    if (k < 0 || k >= NPRESETS)
        return;
    preset_sound(t->par, k);
    n = txt(preset_nm(k), b);
    for (i = 0; i < NAME_LEN - 1 && n[i]; i++)
        t->name[i] = n[i];
    t->name[i] = 0;
}

static int preset_named(int engine, const char *word)   /* the engine's first preset whose name has the word */
{
    int k, first = preset_first(engine);
    for (k = 0; k < NPRESETS; k++) {
        char b[TXT_MAX];
        const char *n, *w;
        int j;
        if (preset_eng(k) != engine)
            continue;
        n = txt(preset_nm(k), b);
        for (j = 0; n[j]; j++) {
            int m = 0;
            for (w = word; w[m] && n[j + m]; m++) {
                char a = n[j + m], b = w[m];
                if (a >= 'A' && a <= 'Z')
                    a = (char)(a + 32);
                if (a != b)
                    break;
            }
            if (!w[m])
                return k;
        }
    }
    return first;
}

static void set_name(trk_t *t, const char *s)
{
    char b[TXT_MAX];
    int i;
    s = txt(s, b);
    for (i = 0; i < NAME_LEN - 1 && s[i]; i++)
        t->name[i] = s[i];
    t->name[i] = 0;
}

/* the shared LFO's knobs (synth.h: the conductor's LFO slots) at their start: off, 1 bar, no amount, the cutoff,
 * no track, on a kit every sound */
static void glfo_defaults(uint8_t *p)
{
    p[TP_LTYPE] = 0;
    p[TP_LSPEED] = 4;
    p[TP_LAMT] = 64;
    p[TP_LDEST] = GD_CUT;
    p[TP_LX] = p[TP_LX2] = 0;
    p[TP_P1] = 0;                                         /* (on a kit: every sound) */
}
static void aux_defaults(void)
{
    int t, k;
    for (t = NTRK; t < NALLTRK; t++) {
        uint8_t *p = proj.trk[t].par;
        sound_default(p, EG_KNIT);                       /* mix and sends at their defaults */
        for (k = TP_ENGINE; k <= TP_E4; k++)
            p[k] = 0;
        p[TP_LEVEL] = 100;
        p[TP_PAN] = 64;
        p[TP_SEND1] = p[TP_SEND2] = 0;
        p[TP_CHAN] = 0;
        p[TP_BRAIN] = 0;
    }
    glfo_defaults(proj.trk[AUX_BRAIN].par);
    set_name(&proj.trk[AUX_BRAIN], T(conductor));
    set_name(&proj.trk[AUX_PUNCH], T(throws));
    set_name(&proj.trk[AUX_FX1], T(delay));
    set_name(&proj.trk[AUX_FX2], T(reverb));
    /* the notebook's default project: FX 1 a delay at its defaults (1/8, ~4 repeats, 4 kHz, the bounce full), FX 2
     * the lush S reverb (size 64, decay 64, a little darker, damp 48: the user's choice 2026-11-27; lush until then),
     * returns at unity; the FX 1 track's second send feeds its return into FX 2 */
    for (k = AUX_FX1; k <= AUX_FX2; k++) {
        uint8_t *p = proj.trk[k].par;
        static const uint8_t LUSH[SL_N] = {EF_REVERB, 64, 64, 56, 100, RV_LUSH_S, 48, 0, 0};
        for (int j = 0; j < SL_N; j++)
            p[TP_SLOT[0][j]] = k == AUX_FX2 ? LUSH[j] : j == SL_EF ? EF_DELAY : j == SL_MIX ? 100
                             : j <= SL_K3 ? EFX[EF_DELAY].def[j - SL_K1] : EFX[EF_DELAY].xdef[j - SL_X1];
        p[TP_CUT] = 127;                                 /* low-pass open */
    }
    proj.trk[AUX_FX1].par[TP_FENV] = 40;                 /* the high-pass: the echoes from 130 Hz (no mud) */
    proj.trk[AUX_FX2].par[TP_FENV] = 52;                 /* the reverb from 230 Hz: the kick and the bass stay dry */
}

/* a new band: T2-T8 each a random factory preset of a part, so a project starts as one: a bass, a polyphonic synth,
 * a pad, a mono lead, keys, an effect, a pluck or bell. Sample, slice and tulle presets are left out (they need the bank's
 * sounds); the kit (T1) stays. The tracks keep their mix, player and following (a preset is the sound part) */
void project_random_sounds(uint32_t seed)
{
    static const uint8_t ROLES[NTRK - 1][3] = {
        {RL_BASS, RL_BASS, RL_BASS}, {RL_CHORD, RL_STAB, RL_BRASS}, {RL_PAD, RL_PAD, RL_STRINGS},
        {RL_LEAD, RL_LEAD, RL_LEAD}, {RL_KEYS, RL_KEYS, RL_KEYS}, {RL_FX, RL_FX, RL_FX}, {RL_PLUCK, RL_BELL, RL_VOICE}};
    static const uint8_t VMODE[NTRK - 1] = {VM_MONO, VM_POLY, VM_POLY, VM_MONO, VM_POLY, 0xFF, 0xFF};   /* 0xFF: its own */
    uint32_t r = seed ? seed : 0x9E3779B9u;
    for (int t = 1; t < NTRK; t++) {
        int n = 0, k, pick = -1;
        const uint8_t *rl;
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        rl = ROLES[t - 1];
        for (k = 0; k < NPRESETS; k++) {                 /* reservoir: one of the matching presets, evenly */
            int eg = preset_eng(k), role = preset_role(k);
            if (eg == EG_SAMPLE || eg == EG_SLICE || eg == EG_TULLE || eg == EG_DRUMLINE ||
                (role != rl[0] && role != rl[1] && role != rl[2]))
                continue;
            n++;
            r ^= r << 13, r ^= r >> 17, r ^= r << 5;
            if (r % (uint32_t)n == 0)
                pick = k;
        }
        if (pick < 0)
            continue;
        apply_preset(&proj.trk[t], pick);
        if (VMODE[t - 1] != 0xFF && preset_eng(pick) != EG_ACID)   /* (acid: its one mode) */
            proj.trk[t].par[TP_VMODE] = VMODE[t - 1];
    }
}

/* the FM-1's own settings, not a project's: Setup's list (the lights, the clock, MIDI notes, USB audio, the autosave,
 * loop throws, CC OUT, SCENES OUT, MOD VIEW, Bluetooth) and the theme. A new project starts with them and a project
 * loaded takes them (app.h project_device_get / put around the load) */
#define DEV_BITS (4u | 8u | 16u | 32u | 64u | 128u)   /* rsv[2]: pages.c AUTOSAVE_OFF, LOOP_FREE, CC_OUT_OFF, SCENES_OUT,
                                                        * bt.c BT_AUDIO_ON, BT_MIDI_OFF */
#define CPU_396 4u                                     /* rsv[3]: the CPU at 396 MHz from the next start (Setup's CPU:
                                                        * app_cpu_396 below; 360 by default) */
#define DEV_BITS3 (1u | 2u | CPU_396 | 128u)                 /* rsv[3]: pages.c CC_IN_ENDLESS, MOD_VIEW_OFF, CPU_396, OTHER_CH_OFF (8, 16:
                                                        * the project's, SCENES_AT_2 and _4) */
#ifndef DRIVE_USB
#define DRIVE_USB 0u                                   /* (a build without the card) */
#endif
#ifndef USB_HOST_ON
#define USB_HOST_ON 0u
#endif
#define DEV_BITS9 (DRIVE_USB | USB_HOST_ON | AUD_ALWAYS | AUD_NEVER | 15u * SYNC_AT)   /* rsv[9]: app.h DRIVE_USB, USB_HOST_ON,
                                                       * AUDITION, SYNC */
static struct { uint8_t theme, bits, bits3, bits9, lights, clock, notes, usb; } dev;
void project_device_get(void)
{
    dev.theme = proj.rsv[1];
    dev.bits = (uint8_t)(proj.rsv[2] & DEV_BITS);
    dev.bits3 = (uint8_t)(proj.rsv[3] & DEV_BITS3);
    dev.bits9 = (uint8_t)(proj.rsv[9] & DEV_BITS9);
    dev.lights = proj.lights;
    dev.clock = proj.clock;                               /* (Setup sets them and seq's together) */
    dev.notes = proj.send_notes;
    dev.usb = proj.usb_full;
}
void project_device_put(void)
{
    proj.rsv[1] = dev.theme;
    proj.rsv[2] = (uint8_t)((proj.rsv[2] & ~DEV_BITS) | dev.bits);
    proj.rsv[3] = (uint8_t)((proj.rsv[3] & ~DEV_BITS3) | dev.bits3);
    proj.rsv[9] = (uint8_t)((proj.rsv[9] & ~DEV_BITS9) | dev.bits9);
    proj.lights = dev.lights;
    proj.clock = dev.clock;
    proj.send_notes = dev.notes;
    proj.usb_full = dev.usb;
}

/* the master's values in a new project (and a knob's reset: HOME held): the EQ flat, CLIP off, its effect off (amount
 * 40, tone 64, all wet: tape's, as the color's were), the groups at unity, a touch of compression, the pump off (when
 * on: by the kick, X0X's release, accented hits deeper), the master filter off (a project before 31 too) */
static const uint8_t MS_DEF[NMS] = {64, 64, 64, 0, EF_OFF, 40, 64, 127, 100, 100, 30, 0, PB_KICK, MS_PUMP_REL_DEF, 1, 100,
                                    0, 0, 0, 0, 0, MS_FILT_OFF, MS_FILT_OFF, MS_FILT_OFF, 0};
_Static_assert(NMS == 25, "a new master value: its default here");
int project_master_def(int m) { return m >= 0 && m < NMS ? MS_DEF[m] : 0; }
void project_defaults(void)
{
    static const uint8_t ORDER[NTRK] = {EG_DRUMLINE, EG_KNIT, EG_RAYON, EG_JACQUARD, EG_KNIT, EG_BELLOWS, EG_CANE,
                                        EG_VOILE};
    int t, k;
    uint8_t *z = (uint8_t *)&proj, keep = proj.magic == PROJ_MAGIC;   /* (a project before it: the FM-1's settings
                                                                     * carried over; at the first start, none) */
    engine_cuts_refs(0);                                  /* (the lanes are about to go: project_apply finds the new ones) */
    if (keep)
        project_device_get();
    for (k = 0; k < (int)sizeof proj; k++)
        z[k] = 0;
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    proj.name[0] = 'N';
    proj.name[1] = 'E';
    proj.name[2] = 'W';
    proj.name[3] = 0;
    proj.tempo_x10 = 1200;
    proj.swing = 0;                                       /* unused (a reserved byte) */
    proj.groove = GR_SWING;                               /* the project's groove type; each track's amount is 0 */
    proj.metronome = SEQ_METRO_REC;                       /* while recording */
    proj.lights = 1;
    proj.clock = SEQ_CLK_RECEIVE;                         /* follows a MIDI clock in (0.7: sent clock, followed one) */
    proj.send_notes = 1;                                  /* MIDI notes out (each track on its channel: below) */
    proj.one_core = 0;
    proj.usb_full = 0;
    if (keep)
        project_device_put();
    proj.scene = 0;
    proj.trk_sel = 0;
    for (t = 0; t < NTRK; t++) {
        trk_t *tr = &proj.trk[t];
        sound_default(tr->par, ORDER[t]);
        if (ORDER[t] == EG_DRUMLINE) {
            for (k = 0; k < DL_NSOUND; k++) {
                int j;
                for (j = 0; j < DP_N; j++)
                    tr->par[TP_DRUM(k, j)] = DL_DEFAULT_KIT[k][j];
            }
            tr->par[TP_A] = 0;                            /* the track-wide drum envelope, neutral (drumline.c): */
            tr->par[TP_D] = 0;                            /* funk 0, attack 0, random 0, length 64 */
            tr->par[TP_S] = 0;
            tr->par[TP_R] = 64;
            set_name(tr, T(kit));
        } else if (t == 1) {
            apply_preset(tr, preset_named(EG_KNIT, "sub"));     /* knit's round sub under everything */
        } else {
            apply_preset(tr, preset_first(ORDER[t]));
        }
        if (!tr->name[0])
            set_name(tr, nm_at(EG_NAME, ORDER[t]));
        tr->par[TP_ENGINE] = ORDER[t];                    /* (a preset carries its engine; the kit keeps its own) */
        tr->par[TP_BRAIN] = t ? 1 : 0;                    /* the melodic tracks follow the brain from the start
                                                           * (the notebook: "several tracks are routed by default") */
        tr->par[TP_CHAN] = 1;                             /* MIDI OUT on: track N's notes on channel N
                                                           * (with Setup's NOTES) */
    }
    aux_defaults();
    for (k = 0; k < NMS; k++)
        proj.master[k] = MS_DEF[k];
    patterns_init(&pats);
}

/* ---- validation ----------------------------------------------------------------------------- */

/* the settings came whole (CRC): what the engine indexes with is checked, a knob out of its range
 * (a build whose ranges moved) is clamped, not a reason to lose the project */
/* development builds had 21 more kit models (11..31, removed 2026-10-23): a key saved with one, in a project before format
 * 17 or a kit before presets format 10 (dev: those numbers are now the x models, sophie and clang), gets the built-in model
 * for its part, from its defaults (an open hat's long). Any other number past the models: a kick */
static void keys_fix(uint8_t *p, int dev)
{
    static const uint8_t PART[21] = {DM_KICK, DM_TOM, DM_CONGA, DM_FM, DM_SNARE, DM_CLAP, DM_KICK, DM_HIHAT,
                                     DM_HIHAT, DM_HIHAT, DM_CLAP, DM_SHAKER, DM_RESO, DM_KICK, DM_SNARE, DM_TOM,
                                     DM_CLAP, DM_CLAP, DM_FM, DM_HIHAT, DM_HIHAT};
    for (int key = 0; key < DL_NSOUND; key++) {
        int m = p[TP_DRUM(key, DP_MODEL)];
        if (m < (dev ? DM_SAMPLE + 1 : NDM))
            continue;
        p[TP_DRUM(key, DP_MODEL)] = dev && m - (DM_SAMPLE + 1) < 21 ? PART[m - (DM_SAMPLE + 1)] : DM_KICK;
        for (int k = 0; k < 4; k++) {
            p[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[p[TP_DRUM(key, DP_MODEL)]][k];
            p[TP_DRUMX(key, k)] = 0;
        }
        if (dev && (m == 19 || m == 20 || m == 31))   /* (the open hat and the cymbals) */
            p[TP_DRUM(key, DP_K2)] = 88;
    }
}

static int settings_valid(settings_t *s)
{
    int t, k;
    if (s->magic != PROJ_MAGIC || !FORMAT_OK(s->format))
        return 0;
    if (s->tempo_x10 < 400u || s->tempo_x10 > 3000u || s->scene >= NSCENE)
        return 0;
    if (s->trk_sel > AUX_MOD)                    /* (AUX_MOD: the MOD track picked when it was saved) */
        s->trk_sel = 0;
    if (s->groove >= NGROOVE)
        s->groove = GR_SWING;
    s->name[NAME_LEN - 1] = 0;
    for (t = 0; t < NALLTRK; t++) {
        uint8_t *p = s->trk[t].par;
        s->trk[t].name[NAME_LEN - 1] = 0;
        if (t < NTRK && p[TP_ENGINE] >= NENGINE)
            return 0;
        if ((t == AUX_FX1 || t == AUX_FX2) && (s->format < 29u ? p[TP_ENGINE] >= NFXPICK : p[TP_CTYPE] >= NEF))
            return 0;                                    /* (an FX track: its pick before 29, its slot's effect since) */
        if (t > AUX_FX2 && p[TP_ENGINE] >= NFXPICK)
            return 0;
        if (t < NTRK)
            keys_fix(p, s->format < 17u);
        if (t < NTRK)
            for (k = 0; k < NTP; k++) {
                const tp_info_t *i = tp_info_par(k, p);   /* the ranges depend on the player and LFO type */
                if (k == TP_AP1 && s->format < 38u && p[TP_PLAYER] == PL_ARP)
                    continue;                             /* (the arp's length before its gate: project_load's arp_gate) */
                if (i && (p[k] < i->lo || p[k] > i->hi))
                    p[k] = i->def;
            }
    }
    for (k = 0; k < NMS; k++)
        if (s->master[k] > master_max(k))
            s->master[k] = (uint8_t)master_max(k);
    for (t = 0; t < NTRK; t++) {                 /* (the mixer's: a state it knows, the kit's eleven keys) */
        if (s->mixm[t] > MIX_WET)
            s->mixm[t] = MIX_ON;
        s->mixk[t][1] &= (uint8_t)((1u << (NDRUM - 8)) - 1u);
    }
    return 1;
}

/* the most a lane's value on track trk's parameter p is set to when it is past the range (slices: 32, never custom) */
static int lane_top(int trk, int p)
{
    const uint8_t *par = proj.trk[trk].par;
    return trk < NTRK && p == TP_E2 ? tp_auto_hi(p, par[TP_ENGINE])   /* (an FX track's TP_ENGINE is no engine) */
                                    : tp_info_par(p, par)->hi;
}

/* The saved value may be used by any Player that has this control. */
static int player_control_top(int p)
{
    int hi = 0;
    for (int player = PL_ARP; player < NPL; player++) {
        const int top = tp_player_info(p, player)->hi;
        if (top > hi)
            hi = top;
    }
    return hi;
}

/* A lock or MOD lane can reach another Player, LFO type or destination. */
static int player_lfo_control_top(int p)
{
    if (tp_is_player_control(p))
        return player_control_top(p);
    if (p >= TP_LSPEED && p <= TP_LX2)
        return 127;
    return -1;
}

static int mod_lane_top(int trk, int p)
{
    if (trk == MODT_MST)
        return master_max(p);
    const int hi = trk < NTRK ? player_lfo_control_top(p) : -1;
    return hi >= 0 ? hi : lane_top(trk, p);
}

/* the patterns came from the flash whole (CRC): only the fields the sequencer indexes with are
 * clamped, so a stray value never reaches past an array */
/* a song saved before 0.44: a slot's riser led into it; now it is at the end of the slot before. The first slot's (heard
 * only in a looping song) goes to the last; a tail left without a riser goes, or it would be a cut */
static void song_ends(song_t *sg)
{
    const song_slot_t first = sg->slot[0];
    if (sg->ends == SONG_ENDS)
        return;
    sg->ends = SONG_ENDS;
    for (int k = 0; k < sg->len; k++) {
        song_slot_t from = k + 1 < sg->len ? sg->slot[k + 1] : first;
        if (k + 1 == sg->len && !sg->loop)
            from.rise = 0;
        sg->slot[k].rise = from.rise;
        slot_tail_set(&sg->slot[k], from.rise ? slot_tail(&from) : 0);
    }
}
static void patterns_clamp(void)
{
    uint32_t cuts = 0, pg_seen[3] = {0, 0, 0};       /* the tracks with slice points (bits); the pages named */
    int t, p, k;
    for (k = 0; k < NQUART; k++)                      /* (the undo's pages: another project's) */
        pat_held[k] = 0;
    for (t = 0; t < NSEQT; t++)                       /* a page past the pool, or named twice: none */
        for (p = 0; p < NPATT; p++)
            for (k = 0; k < NQUART; k++) {
                uint8_t *g = &pats.pat[t][p].pg[k];
                if (*g > NPAGE || (*g && (pg_seen[(*g - 1) / 32] >> ((*g - 1) % 32) & 1u)))
                    *g = 0;
                else if (*g)
                    pg_seen[(*g - 1) / 32] |= 1u << ((*g - 1) % 32);
            }
    for (t = 0; t < NSEQT; t++)
        for (p = 0; p < NPATT; p++) {
            tpat_t *tp = &pats.pat[t][p];
            if (tp_len(tp) < 1 || tp_len(tp) > NSTEP)
                tp_len_set(tp, 16);
            if (TP_SC(tp) >= NTS || tp->scale >> 6)   /* (the scale, and the direction in bits 4-5: pattern.h) */
                tp->scale = (uint8_t)(TP_SC(tp) >= NTS ? TS_1 : TP_SC(tp)) | (uint8_t)(TP_DIR(tp) << 4);
            tp->lstart = tp->lend = 0;                    /* (a loop of bars: the Bar page's, gone 2026-12-04; nothing
                                                           * sets or clears one now, so none is kept) */
            if (tp->groove < -99 || tp->groove > 99)      /* the track's groove amount */
                tp->groove = 0;
            if (tp->nlen > 100)                           /* the note length, % of a step */
                tp->nlen = 50;
            if (tp->quant > 100)
                tp->quant = 100;
            for (k = 0; k < NSTEP; k++) {
                if (!pat_has(tp, k))
                    continue;
                step_t *s = pat_stw(&pats, tp, k);
                if (t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE)
                    kit_set(s, kit_mask(s));              /* a kit step: its sounds' bits only */
                else if (step_word(s) & NOTES_WIDE) {     /* five notes or more: only ones that can be played */
                    uint8_t nt[SNOTES];
                    const int nn = step_notes(s, nt);
                    step_put(s, nt, nn);
                }
                if (SC_OF(s->comp) >= NSC || !SC_OF(s->comp))
                    s->comp = SC_NONE;
                if (SC_OF(s->comp2) >= NSC || !SC_OF(s->comp2))
                    s->comp2 = SC_NONE;
                if (s->cond >= COND_END)
                    s->cond = 0;
            }
        }
    for (k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (l->used && lane_is_cuts(l)) {            /* a track's slice points: one lane a track, points some sample can
                                                      * use (the bank may change: any sample) */
            smp_pts_t pt = {l->val, l->val[0]};
            if ((cuts >> (l->trk - LANE_CUTS) & 1u) || !cuts_valid(pt, SMP_NMAX))
                l->used = 0;
            else
                cuts |= 1u << (l->trk - LANE_CUTS);
            continue;
        }
        if (l->used && lane_is_mod(l)) {             /* a MOD lane: its target a track's parameter or the master's */
            int tg = lane_mod_tgt(l), st;
            if ((tg == MODT_MST ? l->param >= NMS : l->param >= NTP) || (l->pat & ~(LANE_GLIDE | LANE_SHAPE | 7u)))
                l->used = 0;
            else {
                const int hi = mod_lane_top(tg, l->param);
                for (st = 0; st < PAGE_STEPS; st++) {
                    if (l->val[st] != LOCK_NONE && l->val[st] > hi)
                        l->val[st] = (uint8_t)hi;
                }
            }
            continue;
        }
        if (l->used && (l->trk >= NALLTRK || l->pat >= NPATT || (l->param >= NTP && !lane_is_note(l->param))))
            l->used = 0;                  /* (a drum step's tune lane is no parameter: kept; it was dropped before 10) */
        if (l->used && lane_is_hit(l->param))                   /* a kit hit's settings: an index into pats.hit */
            for (int st = 0; st < PAGE_STEPS; st++)
                if (l->val[st] >= NHIT)
                    l->val[st] = LOCK_NONE;
        if (l->used && !lane_is_note(l->param)) {
            const int hi = l->trk < NTRK ? player_lfo_control_top(l->param) : -1;
            if (hi >= 0) {
                for (int st = 0; st < PAGE_STEPS; st++)
                    if (l->val[st] != LOCK_NONE && l->val[st] > hi)
                        l->val[st] = (uint8_t)hi;
                continue;
            }
            /* a value past the parameter's range would reach the voices unclamped */
            const tp_info_t *i = tp_info_par(l->param, proj.trk[l->trk].par);
            int st;
            if (i)
                for (st = 0; st < PAGE_STEPS; st++)
                    if (l->val[st] != LOCK_NONE && l->val[st] > i->hi)
                        l->val[st] = (uint8_t)lane_top(l->trk, l->param);   /* (slices past custom: 32) */
        }
    }
    for (k = 0; k < NHIT; k++) {
        hit_t *h = &pats.hit[k];
        if (SC_OF(h->comp) >= NSC || !SC_OF(h->comp))
            h->comp = SC_NONE;
        if (SC_OF(h->comp2) >= NSC || !SC_OF(h->comp2))
            h->comp2 = SC_NONE;
        if (h->cond >= COND_END)
            h->cond = 0;
    }
    for (k = 0; k < NTCOND + 1; k++)              /* (the tricks' conditions: as a step's) */
        if (pats.tcond[k] >= COND_END || k == NTCOND)
            pats.tcond[k] = 0;
    for (k = 0; k < NSCENE; k++) {
        scene_t *sc = &pats.scene[k];
        for (t = 0; t < NSEQT; t++)
            if (sc->pat[t] >= NPATT && !(t < NTRK && sc->pat[t] == PAT_NONE))   /* ("-": tracks 1..8 only) */
                sc->pat[t] = 0;
        if (sc->brain_scale >= NBS)
            sc->brain_scale = 0;
        if (sc->brain_key >= 12)
            sc->brain_key = 0;
    }
    if (pats.song.meter >= NMETER)
        pats.song.meter = MET_44;
    for (k = 0; k < NPATT; k++) {                     /* the MOD track: 1..64 steps, a sixteenth .. a bar each */
        if (md_len(&pats.mod[k]) < 1 || md_len(&pats.mod[k]) > MOD_STEPS)
            md_len_set(&pats.mod[k], 16);
        if (pats.mod[k].scale < TS_1 || pats.mod[k].scale >= NTS)
            pats.mod[k].scale = TS_1;
    }
    for (k = 0; k < NSCENE; k++)
        if (pats.scene_mod[k] > NPATT)
            pats.scene_mod[k] = 0;
    if (pats.song.len > NSONG)
        pats.song.len = NSONG;
    for (k = 0; k < NSONG; k++) {
        if (pats.song.slot[k].rep < 1)
            pats.song.slot[k].rep = 1;
        if (pats.song.slot[k].rep > SONG_BARS)
            pats.song.slot[k].rep = SONG_BARS;
    }
    song_ends(&pats.song);
}

/* ---- objects -------------------------------------------------------------------------------- */

uint8_t loom_io_buf[PLAT_STORE_MAX] __attribute__((aligned(4))) LOOM_CR;   /* (lent to a restore: app.h) */
#define io_buf loom_io_buf

/* what each object last held on the flash (a hash of its payload), so a save writes only the
 * objects that changed: a save of a tweaked pattern usually erases one or two sectors, not seven */
static uint32_t stored_hash[OBJ_NOBJ];
static uint8_t stored_known[OBJ_NOBJ];
/* which slots hold a project, as project_exists last read them (a bit a slot): HOME's list asks every frame (LOAD
 * PROJECT, SAVE TO on another slot), and a store read keeps interrupts off a while, so the LED scan stalls (the black
 * keys' mid level flickered). Forgotten at every write and a restore */
static uint16_t slot_known, slot_have;
_Static_assert(NPROJ <= 16, "a bit a slot");
char *slot_num(char *p, int slot)
{
    if (slot >= 9)
        *p++ = (char)('0' + (slot + 1) / 10);
    *p++ = (char)('0' + (slot + 1) % 10);
    *p = 0;
    return p;
}
static uint32_t hash_of(const uint8_t *p, uint32_t n)        /* FNV-1a */
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static uint32_t crc32_of(const uint8_t *p, uint32_t n)       /* zlib CRC-32, 4 bits per step */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}

/* the object is the n bytes of io_buf; written only if they changed. Not while a backup streams (app_backup_hold:
 * it reads the objects one by one) */
static uint8_t store_held;
/* why the last save failed, for the screen's "flash error N" (N = -store_err): the store's own codes (storage.c,
 * felucca-bsp's FL_ERR_*: 7 written but not read back, 8 the pool full, 9 a flash part not known), or the app's:
 * 10 the patterns do not fit, 11 no room in the pool, 12 the settings, 13 held by a backup */
static int store_err;
int project_store_err(void) { return -store_err; }
/* the projects' objects this save has written (bit: past OBJ_PROJ0), taken back if it fails before the patterns are whole:
 * the flash holds the last whole save again, whatever cuts off the next one (project_write, project_load) */
static uint32_t save_wrote;
static void save_back(void)
{
    for (uint32_t k = 0; k < 32u; k++)
        if (save_wrote >> k & 1u) {
            stored_known[OBJ_PROJ0 + k] = 0;
            plat_store_revert(OBJ_PROJ0 + k);
        }
}
static int save_buf(uint32_t obj, uint32_t n)
{
    uint32_t h = hash_of(io_buf, n);
    int rc;
    if (stored_known[obj] && stored_hash[obj] == h)
        return 0;                                    /* the flash already holds exactly this */
    if (store_held)
        return store_err = -13, -2;
    rc = loom_store_save(obj, io_buf, n);
    if (rc)
        store_err = rc;
    else if (obj - OBJ_PROJ0 < 32u)
        save_wrote |= 1u << (obj - OBJ_PROJ0);
    slot_known = 0;
    stored_known[obj] = rc == 0;
    stored_hash[obj] = h;
    return rc;
}

/* ---- the packed stream ---------------------------------------------------------------------- */

static uint8_t stream_obj[NSTREAM];                   /* the slot's stream objects, OBJ_SLOT(slot, 1..) */

/* the writer: fills io_buf after the object's header and writes it when full (measure: counts only) */
typedef struct {
    int measure, k, err;
    uint32_t fill, total;
} st_out_t;

static int st_flush(st_out_t *o)
{
    int rc = save_buf(stream_obj[o->k], o->fill);
    o->k++;
    o->fill = 4u;
    put32(io_buf, PROJ_STREAM);
    return rc;
}

static int st_put(void *ctx, const uint8_t *p, uint32_t n)
{
    st_out_t *o = ctx;
    o->total += n;
    if (o->measure)
        return o->total > STREAM_CAP ? -1 : 0;
    while (n) {
        if (o->fill == PLAT_STORE_MAX) {
            if (o->k + 1 >= NSTREAM || st_flush(o)) {
                o->err = 1;
                return -1;
            }
        }
        io_buf[o->fill++] = *p++;
        n--;
    }
    return 0;
}

/* the packed stream's length (packed_len); -7: over STREAM_CAP */
static int stream_measure(void)
{
    st_out_t o = {1, 0, 0, 0, 0};
    lz_sink_t sink = {st_put, &o};
    if (lz_compress((const uint8_t *)&pats, RAW_LEN, &sink))
        return -7;
    packed_len = o.total;
    return 0;
}
/* the objects a save of the settings and a stream of packed_len writes: the pool's room it needs */
static int save_objects(void)
{
    uint32_t first = PLAT_STORE_MAX - STREAM_HDR, rest = PLAT_STORE_MAX - 4u;
    return 2 + (packed_len > first ? (int)((packed_len - first + rest - 1u) / rest) : 0);
}
/* the stream written (stream_measure first: packed_len) */
static int save_stream(void)
{
    const uint8_t *raw = (const uint8_t *)&pats;
    uint32_t crc = crc32_of(raw, RAW_LEN);
    st_out_t o = {0, 0, 0, 0, 0};
    lz_sink_t sink = {st_put, &o};
    o.total = 0;
    o.fill = STREAM_HDR;
    put32(io_buf, PROJ_STREAM);
    put32(io_buf + 4, RAW_LEN);
    put32(io_buf + 8, crc);
    put32(io_buf + 12, packed_len);
    if (lz_compress(raw, RAW_LEN, &sink) || o.err || st_flush(&o)) {
        save_back();
        return -3;
    }
    while (o.k < NSTREAM)                             /* the objects past the stream: empty (none: in a pooled store
                                                       * they take no sector; nothing reads past the packed length) */
        if (save_buf(stream_obj[o.k++], 0))
            return -3;
    return 0;
}

/* the reader: the objects in turn, from io_buf */
typedef struct {
    int k, n;
    uint32_t pos, left, prev;                         /* prev: bit k, object k from its previous copy */
} st_in_t;

static int stream_obj_load(int k, uint32_t prev)      /* object k of the stream into io_buf, its copy per prev */
{
    return (prev >> k) & 1u ? plat_store_load_prev(stream_obj[k], io_buf, sizeof io_buf)
                            : plat_store_load(stream_obj[k], io_buf, sizeof io_buf);
}

static int st_get(void *ctx)
{
    st_in_t *s = ctx;
    if (!s->left)
        return -1;
    while (s->pos >= (uint32_t)s->n) {
        if (++s->k >= NSTREAM)
            return -1;
        s->n = stream_obj_load(s->k, s->prev);
        if (s->n < 4 || get32(io_buf) != PROJ_STREAM)
            return -1;
        stored_known[stream_obj[s->k]] = !((s->prev >> s->k) & 1u);   /* a previous copy: written again next save */
        stored_hash[stream_obj[s->k]] = hash_of(io_buf, (uint32_t)s->n);
        s->pos = 4u;
    }
    s->left--;
    return io_buf[s->pos++];
}

/* an older format's store (10: 16 scenes of scene10_t; 11: 32 of scene11_t), unpacked at the start of pats, made
 * this format's: its scenes spread to their new size (format 10's other 16 unused; its kits' sounds unmuted;
 * format 11's one mask for every kit, each kit's), the song moved after them */
static void migrate_old(int fmt)
{
    uint8_t *sc = (uint8_t *)pats.scene;
    const uint32_t osz = fmt == 10 ? sizeof(scene10_t) : sizeof(scene11_t), on = fmt == 10 ? NSCENE10 : NSCENE;
    memcpy(&pats.song, sc + on * osz, sizeof pats.song);   /* (apart: songs_apart) */
    for (int i = (int)on - 1; i >= 0; i--) {             /* (from the last: each moves up, over none not yet read) */
        scene11_t o;
        memset(&o, 0, sizeof o);
        memcpy(&o, sc + (uint32_t)i * osz, osz);          /* (format 10's: the same fields, no kmute) */
        memset(&pats.scene[i], 0, sizeof pats.scene[i]);
        memcpy(pats.scene[i].pat, o.pat, NSEQT);
        pats.scene[i].used = o.used;
        pats.scene[i].mute = o.mute;
        pats.scene[i].brain_key = o.brain_key;
        pats.scene[i].brain_scale = o.brain_scale;
        pats.scene[i].brain_deg = o.brain_deg;
        pats.scene[i].weave = o.weave;
        for (int k = 0; k < NKITM; k++)
            pats.scene[i].kmute[k] = o.kmute;
    }
    if (on < NSCENE)
        memset(&pats.scene[on], 0, (NSCENE - on) * sizeof pats.scene[0]);
}

/* a byte copy that may overlap (no memmove in the firmware) */
static void move_bytes(uint8_t *d, const uint8_t *s, uint32_t n)
{
    if (d < s)
        while (n--)
            *d++ = *s++;
    else
        for (d += n, s += n; n--;)
            *--d = *--s;
}
/* a store of before format 37 (len bytes in pats, its patterns 776 bytes each) to pages: pattern k's steps onto page k
 * (its first quarter; steps with no notes or tricks anywhere: no page), its settings into its header, the rest of the
 * store PAT_GROW further on. io_buf (its stream read) keeps the settings meanwhile */
static void pages_from_old(uint32_t len)
{
    uint8_t *raw = (uint8_t *)&pats;
    move_bytes(raw + OLD_PATS + PAT_GROW, raw + OLD_PATS, len - OLD_PATS);
    for (uint32_t k = 0; k < NSEQT * NPATT; k++)
        for (uint32_t i = 0; i < TPAT_SET; i++)
            io_buf[k * TPAT_SET + i] = raw[k * OLD_TPAT + 768u + i];
    for (int k = NSEQT * NPATT - 1; k >= 0; k--)  /* (from the last: each page lands past what is still to move) */
        move_bytes((uint8_t *)pats.page[k].st, raw + (uint32_t)k * OLD_TPAT, 768u);
    for (int k = 0; k < NSEQT * NPATT; k++) {
        tpat_t *tp = &pats.pat[k / NPATT][k % NPATT];
        int any = 0;
        for (uint32_t i = 0; i < TPAT_SET; i++)
            ((uint8_t *)tp)[i] = io_buf[(uint32_t)k * TPAT_SET + i];
        for (int i = 0; i < PAGE_STEPS && !any; i++) {
            const step_t *st = &pats.page[k].st[i];
            any = !step_empty(st) || st->comp || st->comp2 || st->cond;
        }
        for (int q = 0; q < NQUART; q++)
            tp->pg[q] = 0;
        tp->pg[0] = (uint8_t)(any ? k + 1 : 0);
    }
}

/* 0 = loaded; -1 = not there or not good (pats then holds garbage). An older format's (load_format) as it was
 * saved, then migrated */
static int load_stream(int n, uint32_t prev)
{
    uint8_t *raw = (uint8_t *)&pats;
    uint32_t crc = get32(io_buf + 8), plen = get32(io_buf + 12), len = get32(io_buf + 4);
    st_in_t s = {0, n, STREAM_HDR, plen, prev};
    lz_src_t src = {st_get, &s};
    uint32_t then = len + PAT_GROW;                /* (a store of before format 37: its length now) */
    if (n < (int)STREAM_HDR || (len != RAW_LEN && len != RAW_LEN39 && then != RAW_LEN39 && then != RAW_LEN31 && then != RAW_LEN17 &&
                                then != RAW_LEN10 && then != RAW_LEN11) || plen > STREAM_CAP)
        return -1;                                /* (its own length says its format: settings saved alone, as
                                                   * this format's, before a power cut beside format 10's patterns) */
    stored_known[stream_obj[0]] = !(prev & 1u);
    stored_hash[stream_obj[0]] = hash_of(io_buf, (uint32_t)n);
    if (len != RAW_LEN)                           /* (an older store: no tricks' conditions, every trick always) */
        memset(pats.tcond, 0, sizeof pats.tcond);
    if (lz_decompress(&src, raw, len) || crc32_of(raw, len) != crc)
        return -1;
    if (len != RAW_LEN && len != RAW_LEN39) {     /* (before format 37: to pages) */
        pages_from_old(len);
        len = then;
        if (load_format > 36u)
            load_format = 36u;
    }
    if (len == RAW_LEN39) {                       /* (formats 32..39: all but the tricks' conditions) */
        len = RAW_LEN;
        if (load_format > 39u)
            load_format = 39u;
    }
    if (len != RAW_LEN)                           /* (an older store: no MOD track) */
        modpats_init(&pats);
    if (len != RAW_LEN && len != RAW_LEN31)       /* (an older one: no hit settings) */
        memset(pats.hit, 0, sizeof pats.hit);
    if (len == RAW_LEN31 && load_format > 31u)
        load_format = 31u;
    if (len == RAW_LEN17 && load_format > 17u)
        load_format = 17u;
    else if (len == RAW_LEN10 || len == RAW_LEN11) {
        load_format = len == RAW_LEN10 ? 10u : 11u;
        migrate_old(load_format);
    }
    packed_len = plen;
    return 0;
}

/* ---- the settings object ------------------------------------------------------------------- */

typedef struct { uint32_t fill; } set_out_t;
static int set_put(void *ctx, const uint8_t *p, uint32_t n)
{
    set_out_t *o = ctx;
    if (n > PLAT_STORE_MAX - o->fill)
        return -1;                                    /* (it would not fit: nothing written) */
    while (n--)
        io_buf[o->fill++] = *p++;
    return 0;
}
/* proj into io_buf as the settings object: its size, or -1 (the tracks do not pack into one object: never seen;
 * a project of eight kits with every knob of every key random packs into about two thirds of it) */
static int settings_pack(void)
{
    set_out_t o = {SET_HDR + 4u};
    lz_sink_t sink = {set_put, &o};
    for (uint32_t i = 0; i < SET_HDR; i++)
        io_buf[i] = ((const uint8_t *)&proj)[i];
    if (lz_compress((const uint8_t *)proj.trk, SET_TRK, &sink))
        return -1;
    put32(io_buf + SET_HDR, o.fill - SET_HDR - 4u);
    return (int)o.fill;
}
typedef struct { const uint8_t *p; uint32_t left; } set_in_t;
static int set_get(void *ctx)
{
    set_in_t *s = ctx;
    if (!s->left)
        return -1;
    s->left--;
    return *s->p++;
}
/* the settings object in io_buf (n bytes) into proj: this format's packed, or format 10..14's raw (each key's knobs
 * 5..8 then its model's defaults); 0 = done (proj then needs settings_valid), -1 = not one */
static int settings_unpack(int n)
{
    uint32_t fmt, i;
    if (n < (int)(SET_HDR + 4u) || get32(io_buf) != PROJ_MAGIC)
        return -1;
    fmt = get32(io_buf + 4);
    if (fmt >= 15u && fmt <= PROJ_FORMAT) {
        const uint32_t hdr = fmt >= 31u ? SET_HDR : fmt >= 30u ? SET_HDR30 : SET_HDR29;   /* (before 31: the master
                                                  * filter's values not there, off; before 30: the master's slot's knob
                                                  * 3 and extras, at their defaults) */
        set_in_t in = {io_buf + hdr + 4u, get32(io_buf + hdr)};
        lz_src_t src = {set_get, &in};
        if (in.left > (uint32_t)n - hdr - 4u)
            return -1;
        for (i = 0; i < hdr; i++)
            ((uint8_t *)&proj)[i] = io_buf[i];
        uint32_t ntp = fmt >= 39u ? (uint32_t)NTP : fmt >= 36u ? NTP38 : fmt >= 28u ? NTP35 : fmt >= 26u ? NTP27 : fmt >= 25u ? NTP25
                     : fmt >= 24u ? NTP24 : fmt >= 23u ? NTP23 : fmt >= 22u ? NTP22 : fmt >= 19u ? NTP21
                     : fmt >= 16u ? NTP18 : NTP15;
        uint32_t tl = ntp + NAME_LEN + 4u, mu = fmt >= 34u ? (uint32_t)(sizeof proj.mixm + sizeof proj.mixk) : 0u;
        if (fmt >= 39u)                          /* (before 34 no mutes at the mixer: all on, project_defaults) */
            return lz_decompress(&src, (uint8_t *)proj.trk, SET_TRK) ? -1 : 0;
        if (lz_decompress(&src, (uint8_t *)proj.trk, NALLTRK * tl + mu))   /* formats 15..35: their tracks shorter, */
            return -1;
        for (i = 0; i < mu; i++)                 /* (34's mutes after its tracks: to their place first) */
            ((uint8_t *)&proj)[offsetof(settings_t, mixm) + i] = ((const uint8_t *)proj.trk)[NALLTRK * tl + i];
        for (int t = NALLTRK - 1; t >= 0; t--) {  /* spread from the last (each moves up: copied from its end) */
            const uint8_t *o = (const uint8_t *)proj.trk + (uint32_t)t * tl;
            uint8_t *d = (uint8_t *)&proj.trk[t];
            uint8_t *par = proj.trk[t].par;
            for (i = tl; i-- > ntp;)            /* the name and rsv after the new parameters */
                d[i + (NTP - ntp)] = o[i];
            for (i = ntp; i-- > 0;)
                d[i] = o[i];
            dfe_defaults(par);                   /* (no filter envelopes of the drums' own) */
            if (ntp >= NTP38)
                continue;
            menv_defaults(par);                  /* (no mod envelopes: off) */
            if (ntp >= NTP35)
                continue;
            if (ntp <= (uint32_t)TP_O2FINE)
                par[TP_O2FINE] = 64;
            slots_fresh(par);                    /* (the slots' values past the character and the insert: old_slots) */
            if (ntp > (uint32_t)TP_HPF)
                continue;
            par[TP_ITYPE] = par[TP_I1] = par[TP_I2] = par[TP_I3] = 0;   /* (no insert) */
            par[TP_HPF] = 0;                     /* (no low cut) */
            if (ntp > (uint32_t)TP_KANALOG)
                continue;
            par[TP_KANALOG] = 0;                 /* (no analog: knit as it was) */
            if (ntp > (uint32_t)TP_RFB)
                continue;
            par[TP_ROPS] = RO_OFF;               /* (no Ops page: rayon as it was) */
            par[TP_RRATIO] = 1;
            par[TP_RDEPTH] = par[TP_RFB] = 0;
            if (ntp > (uint32_t)TP_KSUB)
                continue;
            par[TP_KSYNC] = par[TP_KSWEEP] = par[TP_KCROSS] = par[TP_KSUB] = 0;   /* (no Mod page: as it was) */
            if (ntp > (uint32_t)TP_O2SHAPE)
                continue;
            par[TP_O2WAVE] = O2W_SAME;           /* (osc 2 on osc 1's wave, as it was) */
            par[TP_O2SHAPE] = 0;
            if (ntp > (uint32_t)TP_RUP)
                continue;
            par[TP_RUP] = 0;
            if (t < NTRK && par[TP_PLAYER] % NPL == PL_RAND) {   /* (the octave knob: down and up) */
                uint8_t v = OLD_OCT[par[TP_P4] < 25u ? par[TP_P4] : 12u];
                par[TP_P4] = (uint8_t)(v >> 2);
                par[TP_RUP] = (uint8_t)(v & 3u);
            }
        }
        return 0;
    }
    if (n != (int)SET_OLD || !FORMAT_OK(fmt))
        return -1;
    for (i = 0; i < SET_HDR29; i++)
        ((uint8_t *)&proj)[i] = io_buf[i];
    for (int t = 0; t < NALLTRK; t++) {
        const uint8_t *o = io_buf + SET_HDR29 + (uint32_t)t * TRK14;
        trk_t *tr = &proj.trk[t];
        memcpy(tr->par, o, NTP14);
        memcpy(tr->name, o + NTP14, NAME_LEN);
        memcpy(tr->rsv, o + NTP14 + NAME_LEN, 4);
        for (int k = 0; k < DL_NSOUND; k++)
            for (int j = 0; j < DPX_N; j++)
                tr->par[TP_DRUMX(k, j)] = DM_DEFAULT2[tr->par[TP_DRUM(k, DP_MODEL)] % NDM][j];
        tr->par[TP_O2FINE] = 64;
        tr->par[TP_RUP] = 0;
        tr->par[TP_O2WAVE] = O2W_SAME;
        tr->par[TP_O2SHAPE] = 0;
        tr->par[TP_KSYNC] = tr->par[TP_KSWEEP] = tr->par[TP_KCROSS] = tr->par[TP_KSUB] = 0;
        tr->par[TP_ROPS] = RO_OFF;
        tr->par[TP_RRATIO] = 1;
        tr->par[TP_RDEPTH] = tr->par[TP_RFB] = 0;
        tr->par[TP_KANALOG] = 0;
        tr->par[TP_ITYPE] = tr->par[TP_I1] = tr->par[TP_I2] = tr->par[TP_I3] = 0;
        tr->par[TP_HPF] = 0;
        slots_fresh(tr->par);
        dfe_defaults(tr->par);
    }
    return 0;
}

#include "lproj.c"                                    /* the card build's projects on the card */

/* ---- load, save ----------------------------------------------------------------------------- */

static void slot_objects(int slot)
{
    int k;
    for (k = 0; k < NSTREAM; k++)
        stream_obj[k] = (uint8_t)OBJ_SLOT(slot, k + 1);
}

/* the defaults, then each object into its place: a load copies only what checks out */
int project_load(int slot)
{
    int bad = 0, n, here = 1;
    if (slot < 0 || slot >= NPROJ)
        slot = 0;
#if LOOM_CARD
    lproj_open(slot);                                 /* (in the flash, the other projects out; not there: defaults) */
    here = lp_in_flash(slot);                         /* (its place perhaps another slot's: nothing of that read) */
#endif
    proj_slot = (uint8_t)slot;
    slot_objects(slot);
    project_defaults();
    packed_len = 0;
    load_format = PROJ_FORMAT;
    n = here ? plat_store_load(OBJ_SLOT(slot, 0), io_buf, sizeof io_buf) : -1;
    if (n > 0)
        stored_hash[OBJ_SLOT(slot, 0)] = hash_of(io_buf, (uint32_t)n);
    if (settings_unpack(n) == 0 && settings_valid(&proj)) {
        load_format = (uint8_t)proj.format;
        proj.format = PROJ_FORMAT;                    /* (an older one migrated: saved as this format next) */
        if (load_format < 13u)                        /* (before 13 the conductor's LFO slots held a knit's defaults:
                                                       * the shared LFO from its start) */
            glfo_defaults(proj.trk[AUX_BRAIN].par);
        if (load_format < 20u)                        /* (before 20 no PING WIDTH: the full bounce they had) */
            proj.trk[AUX_FX1].par[TP_FX_WIDTH] = proj.trk[AUX_FX2].par[TP_FX_WIDTH] = 127;
        if (load_format < 21u) {                      /* (before 21 no dotted arp speeds, the delay's times fewer) */
            for (int t = 0; t < NTRK; t++)
                if (proj.trk[t].par[TP_PLAYER] % NPL == PL_ARP)
                    proj.trk[t].par[TP_P1] = old_arp(proj.trk[t].par[TP_P1]);
            for (int t = AUX_FX1; t <= AUX_FX2; t++)
                if (fx_pick_type(proj.trk[t].par[TP_ENGINE] % NFXPICK) == FXT_DELAY)
                    proj.trk[t].par[TP_E1] = OLD_DLY[(proj.trk[t].par[TP_E1] & 127u) >> 4];
        }
        for (int t = 0; t < NTRK; t++)                /* (an arp from before its hits: what a random player left there) */
            if (proj.trk[t].par[TP_PLAYER] == PL_ARP && !(proj.trk[t].rsv[3] >> 4))
                proj.trk[t].par[TP_RUP] = 0;
        if (load_format < 33u)                        /* (31..32: the master filter's second value was the drums'
                                                       * resonance, now the melodic filter: off; the fourth, the mix's
                                                       * resonance, now the three's) */
            proj.master[MS_MELF] = MS_FILT_OFF;
        if (load_format < 35u) {                      /* (before 35 the delay's TIME had no 1/4D: dl_old) */
            for (int t = 0; t < NALLTRK; t++)
                for (int p = 0; p < NTP; p++)
                    if (dl_time(t, p))
                        proj.trk[t].par[p] = dl_old(proj.trk[t].par[p]);
            if (dl_time(MODT_MST, MS_CAMT))
                proj.master[MS_CAMT] = dl_old(proj.master[MS_CAMT]);
        }
        if (load_format < 38u)                        /* (before 38 the arp's length one of three: settings_valid
                                                       * left it) */
            for (int t = 0; t < NTRK; t++)
                if (proj.trk[t].par[TP_PLAYER] % NPL == PL_ARP)
                    proj.trk[t].par[TP_AP1] = arp_gate(proj.trk[t].par[TP_AP1]);
        if (load_format < 33u)                        /* (before 33 no 1/4D: every speed one further) */
            for (int t = 0; t < NTRK; t++)
                if (proj.trk[t].par[TP_PLAYER] % NPL == PL_ARP)
                    proj.trk[t].par[TP_P1] = arp_up(proj.trk[t].par[TP_P1]);
        if (load_format < 27u)                        /* (before 27 no WOBBLE or SMEAR, and REPEATS was the feedback
                                                       * 0.95 x / 127: the value now nearest it, as it sounded) */
            for (int t = AUX_FX1; t <= AUX_FX2; t++) {
                proj.trk[t].par[TP_FX_WOBBLE] = proj.trk[t].par[TP_FX_SMEAR] = 0;
                if (fx_pick_type(proj.trk[t].par[TP_ENGINE] % NFXPICK) == FXT_DELAY)
                    proj.trk[t].par[TP_E3] = old_repeats(proj.trk[t].par[TP_E3]);
            }
        if (load_format < 14u)                        /* (before 14, off (FT_DYNAMIC) sat at 4 and bp12 at 5: swap) */
            for (int t = 0; t < NTRK; t++) {
                uint8_t ft = proj.trk[t].par[TP_FTYPE];
                if (ft == 4u || ft == 5u)
                    proj.trk[t].par[TP_FTYPE] = (uint8_t)(9u - ft);
            }
        if (load_format == 10u) {                     /* 0.5-beta had no way to set a track's MIDI channel: they are
                                                       * all off there. As a new project's: notes out, MIDI OUT on */
            proj.send_notes = 1;
            for (int t = 0; t < NTRK; t++)
                if (!proj.trk[t].par[TP_CHAN])
                    proj.trk[t].par[TP_CHAN] = 1;
        }
        for (int t = 0; t < NTRK; t++)                /* TP_CHAN: MIDI OUT in bit 0, the channel above it (tp_midi_ch,
                                                       * format 36 on); before 36 only on or off (a number there is
                                                       * from before C3, when it held the channel: on, its own) */
            if (proj.trk[t].par[TP_CHAN] > TP_CHAN_MAX || (load_format < 36u && proj.trk[t].par[TP_CHAN]))
                proj.trk[t].par[TP_CHAN] = 1;
        stored_known[OBJ_SLOT(slot, 0)] = 1;
    } else {
        project_defaults();                           /* (an unpack may have left part of it) */
        bad = 1;
        if (n >= 8 && get32(io_buf) == PROJ_MAGIC && !FORMAT_OK(get32(io_buf + 4)))
            proj_slot = NPROJ;            /* another format's project there: no slot, so nothing (autosave, SAVE)
                                           * writes over it unasked (it took a song once, 2026-10-19); SAVE TO
                                           * chooses a slot */
    }
    n = here ? plat_store_load(stream_obj[0], io_buf, sizeof io_buf) : -1;
    if (n >= 4 && get32(io_buf) == PROJ_STREAM) {
        if (load_stream(n, 0)) {                      /* torn (a power cut mid-save) or broken: the previous
                                                       * copies, fewest first (the newest save that checks out) */
            uint32_t prev;
            int ok = 0, b;
            for (b = 1; b <= NSTREAM && !ok; b++)
                for (prev = 1; prev < (1u << NSTREAM) && !ok; prev++) {
                    if (__builtin_popcount(prev) != b)
                        continue;
                    n = stream_obj_load(0, prev);
                    ok = n >= 4 && get32(io_buf) == PROJ_STREAM && load_stream(n, prev) == 0;
                    for (int k = 0; ok && !store_held && k < NSTREAM; k++)   /* the torn save's parts away: these
                                                       * copies are the current ones, safe from the next save */
                        if (prev >> k & 1u)
                            plat_store_revert(stream_obj[k]);
                }
            if (!ok) {                                /* nothing checks out: the defaults, not garbage */
                patterns_init(&pats);
                bad = 1;
            }
        }
        patterns_clamp();
    } else {
        bad = 1;
    }
    if (load_format < 35u)                            /* (the delay times' locks and motion too: above; a MOD lane's
                                                       * target its track less LANE_MOD) */
        for (int k = 0; k < NLANE; k++) {
            lane_t *L = &pats.lane[k];
            const int t = L->trk >= LANE_MOD && L->trk <= LANE_MOD + MODT_MST ? L->trk - (int)LANE_MOD : L->trk;
            if (L->used && L->param < NTP && dl_time(t, L->param))
                for (int i = 0; i < PAGE_STEPS; i++)
                    L->val[i] = L->val[i] == LOCK_NONE ? L->val[i] : dl_old(L->val[i]);
        }
    if (load_format < 38u)                            /* (the arp's length's locks and motion too: above) */
        for (int k = 0; k < NLANE; k++) {
            lane_t *L = &pats.lane[k];
            if (L->used && L->param == TP_AP1 && L->trk < NTRK && proj.trk[L->trk].par[TP_PLAYER] % NPL == PL_ARP)
                for (int i = 0; i < PAGE_STEPS; i++)
                    L->val[i] = arp_gate(L->val[i]);
        }
    if (load_format < 33u)                            /* (the arp speeds' locks and motion too: above) */
        for (int k = 0; k < NLANE; k++) {
            lane_t *L = &pats.lane[k];
            if (L->used && L->param == TP_P1 && L->trk < NTRK && proj.trk[L->trk].par[TP_PLAYER] % NPL == PL_ARP)
                for (int i = 0; i < PAGE_STEPS; i++)
                    L->val[i] = arp_up(load_format < 21u ? old_arp(L->val[i]) : L->val[i]);
        }
    if (load_format < 30u) {                          /* (the master color: its slot, the catalog's tape and sampler;
                                                       * amount, tone and mix in their places) */
        static const uint8_t MC_EF[3] = {EF_OFF, EF_TAPE, EF_SAMPLER};
        proj.master[MS_CTYPE] = MC_EF[proj.master[MS_CTYPE] < 3u ? proj.master[MS_CTYPE] : 0];
    }
    if (load_format < 29u)                            /* (the FX tracks' pick and knobs: their slot) */
        for (int t = AUX_FX1; t <= AUX_FX2; t++)
            fx_old(proj.trk[t].par);
    if (load_format < 28u) {                          /* (a character and an insert: the track's slots, their locks) */
        const float bpm = (float)proj.tempo_x10 * 0.1f;
        for (int k = 0; k < NLANE; k++) {
            lane_t *L = &pats.lane[k];
            if (L->used && L->trk < NTRK)
                old_slot_lane(L, proj.trk[L->trk].par[TP_ITYPE], bpm);
        }
        for (int t = 0; t < NTRK; t++)
            old_slots(proj.trk[t].par, bpm);
    }
    migrated = !bad && load_format != PROJ_FORMAT ? (uint8_t)slot : 0xFF;
    return bad ? -1 : 0;
}

static void count_next(void);                         /* (below: the save count) */
/* 0 = saved and verified; -1 = the settings failed; -7 = the patterns do not fit (nothing written) */
static int project_write(int slot);
static void project_live(void)                    /* the sequencer's live values into proj */
{
    proj.tempo_x10 = (uint16_t)(seq_tempo(&seq) * 10.0f + 0.5f);
    proj.clock = seq.clock;
    proj.send_notes = seq.send_notes;
    proj.metronome = seq.metronome;
    proj.scene = seq.scene;
}
int project_save(int slot)
{
    uint32_t i;
    if (slot < 0 || slot >= NPROJ)
        return -1;
#if LOOM_CARD
    if (lproj_saving(slot))                           /* (the other projects to the card first: the pool's room) */
        return -1;                                    /* (its place another slot's, the card out: nothing over it) */
#endif
    if (slot != proj_slot) {                          /* a new slot: nothing known about its flash */
        for (i = 0; i < PROJ_NOBJ; i++)
            stored_known[OBJ_SLOT(slot, i)] = 0;
    }
    proj_slot = (uint8_t)slot;
    slot_objects(slot);
    project_live();
#if LOOM_CARD
    const int rc = project_write(slot);
    if (rc == 0) {
        lcard_saved(slot);                         /* (which files its samples are: a table on the card) */
        lproj_saved(slot);                         /* (and a copy of it there, soon: lproj.c) */
    }                         /* (which files its samples are: a table on the card) */
    return rc;
#else
    return project_write(slot);
#endif
}
/* the project as it is in proj and pats, into its slot (project_save takes the sequencer's live values first; a
 * migrated project's first touch does not: just loaded, they are not the sequencer's yet) */
static int project_write(int slot)
{
    int rc, n;
    count_next();
#if LOOM_CARD
    proj.rsv[0] = (uint8_t)((proj.rsv[0] & 15u) | (uint32_t)slot << 4);   /* (PROJ_TAG: lproj.c lp_in_flash) */
#endif
    if ((n = settings_pack()) < 0)
        return store_err = -12, -1;
    if (stream_measure())
        return store_err = -10, -7;                   /* would not fit: nothing written (MEMORY FULL) */
    {   /* the store's pool (app.h APP_STORE_POOL): room for every object it writes, else nothing written (MEMORY
         * FULL): the three slots' projects share it */
        int room = plat_store_room();
        if (room >= 0 && room < save_objects())
            return store_err = -11, -7;
    }
    save_wrote = 0;
    if ((rc = save_buf(OBJ_SLOT(slot, 0), (uint32_t)n)) != 0)
        return rc < 0 ? -1 : rc;
    rc = save_stream();
    if (rc == 0 && migrated == slot)
        migrated = 0xFF;                          /* (saved whole: this format now) */
    return rc;
}

/* the slot emptied: its settings go first, so one cut off by the power is no project either */
int project_delete(int slot)
{
    if (slot < 0 || slot >= NPROJ || store_held)
        return -1;
#if LOOM_CARD
    if (lproj_delete(slot))
        return -1;
    if (lp_due == slot + 1)
        lp_due = 0;
    slot_known = 0;
    if (!lp_in_flash(slot))                       /* (its place perhaps another slot's: not touched) */
        return 0;
#endif
    for (int k = 0; k < PROJ_NOBJ; k++) {
        stored_known[OBJ_SLOT(slot, k)] = 0;
        if (loom_store_save(OBJ_SLOT(slot, k), io_buf, 0) && !k) {
#if LOOM_CARD
            lproj_saved(slot);                    /* (still in the flash: its copy on the card again) */
#endif
            return -1;
        }
    }
    slot_known = 0;
    return 0;
}

/* the save count (settings rsv[4..7]): every save and every load takes the next, so the highest is the slot used
 * last; app_init opens it */
#define COUNT_AT offsetof(settings_t, rsv) + 4u
static uint32_t count_max;
static uint32_t slot_count(int slot)
{
#if LOOM_CARD
    int n = lproj_head(slot, io_buf, (uint32_t)(COUNT_AT + 4u));
#else
    int n = plat_store_load(OBJ_SLOT(slot, 0), io_buf, (uint32_t)(COUNT_AT + 4u));
#endif
    if (n < (int)(COUNT_AT + 4u) || get32(io_buf) != PROJ_MAGIC || !FORMAT_OK(get32(io_buf + 4)))
        return 0;
    return get32(io_buf + COUNT_AT);
}
static void count_next(void)
{
    uint32_t c = ++count_max;
    uint8_t ns = 0;
    for (uint32_t i = 0; i < 4u; i++)
        proj.rsv[4 + i] = (uint8_t)(c >> (8u * i));
    for (int s = 0; s < NSCENE; s++)              /* (GLO's list reads it from the header: RSV_SCENES) */
        ns = (uint8_t)(ns + (pats.scene[s].used != 0));
    proj.rsv[RSV_SCENES] = ns;
}
int project_last_slot(void)
{
    int best = 0;
    count_max = 0;
    for (int s = 0; s < NPROJ; s++) {
        uint32_t c = slot_count(s);
        if (c > count_max) {
            count_max = c;
            best = s;
        }
    }
    return best;
}
/* fm1-base's start (app.h APP_CPU_396), before anything of LOOM-8's: the CPU at 396 MHz when Setup's CPU says so in the
 * project that opens at power-on (the slot saved last: its header's save count, read raw as project_last_slot does) */
int app_cpu_396(void)                             /* a debug build's choice only: a release runs at 360 MHz, whatever
                                                   * an earlier release saved (2026-12-12) */
{
    uint8_t h[COUNT_AT + 4u];
    uint32_t best = 0, c;
    int on = 0;
    if (!DEBUG_BUILD)
        return 0;
    for (int s = 0; s < NPLACE; s++)
        if (plat_store_head(OBJ_PROJ(s, 0), h, sizeof h) == (int)sizeof h && get32(h) == PROJ_MAGIC &&
            FORMAT_OK(get32(h + 4)) && (c = get32(h + COUNT_AT)) > best) {
            best = c;
            on = (h[offsetof(settings_t, rsv) + 3u] & CPU_396) != 0;
        }
    return on;
}
int project_touch(int slot)                       /* (only the settings change: the patterns' objects stay) */
{
    int n;
    if (slot < 0 || slot >= NPROJ)
        return -1;
#if LOOM_CARD
    if (lp_taken(slot))                           /* (its place another slot's: the card out when it opened) */
        return -1;
#endif
    if (migrated == slot)                         /* (an older format's patterns there: the whole project, now) */
        return project_write(slot) == 0 ? 0 : -1;
    count_next();
#if LOOM_CARD
    proj.rsv[0] = (uint8_t)((proj.rsv[0] & 15u) | (uint32_t)slot << 4);
#endif
    n = settings_pack();
    if (n < 0 || save_buf(OBJ_SLOT(slot, 0), (uint32_t)n) < 0)
        return -1;
#if LOOM_CARD
    lproj_saved(slot);
#endif
    return 0;
}

#if FM1B_MAPPS
/* the open project kept on the card while an m-app runs in the firmware's place (ui.c sampler_open), and back at the
 * next start as it was, unsaved changes and all: proj and pats as they are in RAM, and which files its samples are (the
 * tables of a slot past the last). No slot is written. The save count says whether it is stale: something saved since
 * (a start with the card out) is newer */
#define AWAY_FILE LP_DIR "/AWAY"
typedef struct { uint32_t magic, set, pat, count, crc_set, crc_pat; uint8_t slot, dirty, format, z; } away_t;
#define AWAY_MAGIC 0x59415741u                    /* "AWAY" */
static int away_same(FIL *f, const uint8_t *p, uint32_t n)   /* the file's next n bytes are p's */
{
    UINT got;
    while (n) {
        const uint32_t m = n < PLAT_STORE_MAX ? n : PLAT_STORE_MAX;
        if (f_read(f, io_buf, m, &got) != FR_OK || got != m || memcmp(io_buf, p, m))
            return 0;
        p += m, n -= m;
    }
    return 1;
}
void project_away_drop(void) { f_unlink(AWAY_FILE); }
int project_leave(int dirty)                      /* 0 = kept, and read back */
{
    away_t h = {AWAY_MAGIC, sizeof proj, sizeof pats, count_max, 0, 0, proj_slot, (uint8_t)dirty, PROJ_FORMAT, 0};
    FIL f;
    UINT a = 0, b = 0, c = 0;
    int ok;
    project_live();
    h.crc_set = crc32_of((const uint8_t *)&proj, sizeof proj);
    h.crc_pat = crc32_of((const uint8_t *)&pats, sizeof pats);
    if (!lp_card || f_open(&f, AWAY_FILE, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return -1;
    ok = f_write(&f, &h, sizeof h, &a) == FR_OK && f_write(&f, &proj, sizeof proj, &b) == FR_OK &&
         f_write(&f, &pats, sizeof pats, &c) == FR_OK && a == sizeof h && b == sizeof proj && c == sizeof pats;
    ok &= f_close(&f) == FR_OK;
    if (ok && f_open(&f, AWAY_FILE, FA_READ) == FR_OK) {
        ok = away_same(&f, (const uint8_t *)&h, sizeof h) && away_same(&f, (const uint8_t *)&proj, sizeof proj) &&
             away_same(&f, (const uint8_t *)&pats, sizeof pats);
        f_close(&f);
    } else
        ok = 0;
    if (!ok) {
        project_away_drop();
        return -1;
    }
    lcard_saved(NPROJ);
    return 0;
}
int project_return(void)                          /* at the start, the card read: -1 nothing kept; else dirty as it was */
{
    away_t h;
    FIL f;
    UINT n = 0;
    int ok = -1;
    if (!lp_card || f_open(&f, AWAY_FILE, FA_READ) != FR_OK)
        return -1;
    if (f_read(&f, &h, sizeof h, &n) == FR_OK && n == sizeof h && h.magic == AWAY_MAGIC && h.set == sizeof proj &&
        h.pat == sizeof pats && h.format == PROJ_FORMAT && count_max <= h.count) {
        ok = f_read(&f, &proj, sizeof proj, &n) == FR_OK && n == sizeof proj &&
             crc32_of((const uint8_t *)&proj, sizeof proj) == h.crc_set &&
             f_read(&f, &pats, sizeof pats, &n) == FR_OK && n == sizeof pats &&
             crc32_of((const uint8_t *)&pats, sizeof pats) == h.crc_pat && settings_valid(&proj);
        if (ok) {
            proj_slot = h.slot;
            count_max = h.count;
            lcard_project(NPROJ);
        } else
            project_load(proj_slot);              /* (a bad file: as it was saved) */
        project_apply();
    }
    f_close(&f);
    project_away_drop();
    return ok > 0 ? h.dirty : -1;
}
#endif

#ifdef PLAT_HOST
static uint32_t slot_reads;                           /* (the simulator's count: expect slot_reads) */
#endif
#define SLOT_HEAD ((uint32_t)offsetof(settings_t, master))   /* the raw header: magic .. rsv */
static uint16_t slot_tempo[NPROJ];
static uint8_t slot_scenes[NPROJ];
int project_exists(int slot)
{
    int n;
    if (slot < 0 || slot >= NPROJ)
        return 0;
    if (slot_known >> slot & 1u)
        return slot_have >> slot & 1u;
#ifdef PLAT_HOST
    slot_reads++;
#endif
#if LOOM_CARD
    n = lproj_head(slot, io_buf, SLOT_HEAD);
#else
    n = plat_store_load(OBJ_SLOT(slot, 0), io_buf, SLOT_HEAD);
#endif
    n = n >= (int)SLOT_HEAD && get32(io_buf) == PROJ_MAGIC && FORMAT_OK(get32(io_buf + 4));
    if (n) {                                      /* (the tempo and scenes for GLO's list, read with it) */
        const uint8_t *t = io_buf + offsetof(settings_t, tempo_x10);
        slot_tempo[slot] = (uint16_t)(t[0] | t[1] << 8);
        slot_scenes[slot] = io_buf[offsetof(settings_t, rsv) + RSV_SCENES];
    }
    slot_known |= (uint16_t)(1u << slot);
    slot_have = (uint16_t)(n ? slot_have | 1u << slot : slot_have & ~(1u << slot));
    return n;
}
int project_slot_info(int slot, uint16_t *tempo_x10, uint8_t *scenes)
{
    if (!project_exists(slot))
        return 0;
    *tempo_x10 = slot_tempo[slot];
    *scenes = slot_scenes[slot];
    return 1;
}

/* where a presets object's kits are (fmt, n: its format and size): their place (0: none), how many, each one's length */
static uint32_t kits_at(uint32_t fmt, int n, uint32_t *cnt, uint32_t *len)
{
    *len = fmt >= 21u ? KIT_LEN : fmt >= 17u ? KIT_LEN17 : KIT_LEN16;
    *cnt = NUSER_KITS;
    if (fmt >= 19u && fmt <= PRESETS_FORMAT && n == (int)(fmt >= 21u ? PRESETS_LEN : PRESETS_LEN20))   /* (the kits alone) */
        return PRESETS_KITS;
    if ((fmt == 17u || fmt == 18u) && n == (int)PRESETS_LEN18)
        return PRESETS_KITS18;
    if (fmt == 16u && n == (int)PRESETS_V16)
        return PRESETS_KITS16;
    if (fmt == 15u && n == (int)PRESETS_V15)
        return PRESETS_KITS15;
    if (fmt == 14u && n == (int)PRESETS_V14)
        return PRESETS_KITS14;
    if (fmt == 13u && n == (int)PRESETS_V13)
        return PRESETS_KITS13;
    if (fmt == 12u && n == (int)PRESETS_V12)
        return PRESETS_KITS12;
    if (fmt == 11u && n == (int)PRESETS_V11)
        return PRESETS_KITS11;
    *cnt = OLD_KITS;
    if ((fmt == 10u || fmt == 9u) && n == (int)PRESETS_V10)
        return PRESETS_KITS11;
    if (fmt == 8u && n == (int)PRESETS_V8)
        return PRESETS_V7;
    *cnt = 0;
    return 0;
}
static void kit_old(uint8_t *img)                /* a kit from before 17 (KIT_LEN16) as one now: its character slot 1, its
                                                  * slot 2 off (ui.c kit_pack's order) */
{
    uint8_t *k = img + KIT_LEN16, ct = img[NAME_LEN + TP_CTYPE];
    img[NAME_LEN + TP_CTYPE] = ct < 8u ? OLD_CT[ct] : EF_OFF;
    k[0] = k[1] = k[2] = k[3] = k[4] = 0;
    k[5] = 127;
}
static void kit_old20(uint8_t *img)              /* from before 21: its drums' filter envelopes as their amp envelopes */
{
    for (int i = 0; i < DL_NSOUND; i++)
        img[KIT_LEN17 + i * DFE_N + DFE_A] = 0, img[KIT_LEN17 + i * DFE_N + DFE_D] = 127;
}
static void kit_now(uint8_t *img, uint32_t fmt, uint32_t len)   /* a kit of presets format fmt, len bytes, made one now */
{
    if (len < KIT_LEN17)
        kit_old(img);
    if (fmt < 18u)
        kit_dl_old(img);
    if (len < KIT_LEN)
        kit_old20(img);
}

/* a user preset's bytes in presets format fmt (6 .. PRESETS_FORMAT) */
uint32_t preset_len(uint32_t fmt)
{
    return fmt >= 20u ? (uint32_t)sizeof(user_preset_t) : fmt >= 17u ? PRESET_V19 : fmt >= 16u ? PRESET_V16 : fmt >= 15u ? PRESET_V15
         : fmt >= 14u ? PRESET_V14 : fmt >= 13u ? PRESET_V13 : fmt >= 12u ? PRESET_V12 : fmt >= 9u ? PRESET_V11
         : PRESET_OLD;
}
/* one user preset as saved in presets format fmt (src: preset_len(fmt) bytes) made one now: the values it lacks at
 * their defaults (before 13 without the Mod page, before 12 without osc 2's wave, before 9 its fine too), each
 * format's change since (the migrations), the values out of range reset. 0, or -1 (no sound: its engine; its name
 * cleared). The flash's presets (presets_load) and a preset sent over USB (USER_PUT, samples.c: preset packs) */
int user_preset_from(user_preset_t *u, const uint8_t *src, uint32_t fmt)
{
    const uint32_t len = preset_len(fmt);
    uint32_t i;
    int bad;
    u->o2fine = 64;
    u->o2wave = O2W_SAME;
    u->o2shape = 0;
    u->ksync = u->ksweep = u->kcross = u->ksub = 0;
    u->rops = RO_OFF;
    u->rratio = 1;
    u->rdepth = u->rfb = 0;
    u->kanalog = 0;
    u->itype = u->i1 = u->i2 = u->i3 = 0;
    u->hpf = 0;
    for (i = 0; i < 14u; i++)                    /* (before 20 no mod envelopes: off) */
        u->me[i] = (uint8_t)menv_def((int)i);
    for (i = 0; i < len; i++)
        ((uint8_t *)u)[i] = src[i];
    if (fmt < 17u) {                             /* (the character and the insert as the slots: old_slots) */
        uint8_t o[SL_N], kn[3] = {u->i1, u->i2, u->i3};
        u->par[TP_CTYPE] = u->par[TP_CTYPE] < 8u ? OLD_CT[u->par[TP_CTYPE]] : EF_OFF;
        old_insert(u->itype, kn, 120.0f, o);
        u->itype = o[SL_EF], u->i1 = o[SL_K1], u->i2 = o[SL_K2], u->i3 = o[SL_K3];
        u->s1k3 = 0, u->s2mix = o[SL_MIX];
        for (i = 0; i < 4; i++)
            u->s1x[i] = 0, u->s2x[i] = o[SL_X1 + i];
    }
    bad = u->s1k3 > 127u || u->s2mix > 127u;
    if (u->o2fine < 14u || u->o2fine > 114u)
        u->o2fine = 64;
    if (u->o2wave >= NO2W || u->o2shape > 127u)
        u->o2wave = O2W_SAME, u->o2shape = 0;
    if (u->ksync > 1u || u->ksweep > KSWEEP_MAX || u->kcross > 127u || u->ksub >= NKS)
        u->ksync = u->ksweep = u->kcross = u->ksub = 0;
    if (u->rops >= NRO || u->rratio >= RO_NRATIO || u->rdepth > 127u || u->rfb > 127u)
        u->rops = RO_OFF, u->rratio = 1, u->rdepth = u->rfb = 0;
    if (u->kanalog > 127u)
        u->kanalog = 0;
    if (u->itype >= NEF || u->i1 > 127u || u->i2 > 127u || u->i3 > 127u)
        u->itype = u->i1 = u->i2 = u->i3 = 0;
    if (u->hpf > 127u)
        u->hpf = 0;
    for (i = 0; i < 14u; i++)                    /* (the mod envelopes' values in their ranges) */
        if (u->me[i] > tp_info(TP_ME0 + (int)i, EG_KNIT)->hi)
            u->me[i] = (uint8_t)menv_def((int)i);
    for (i = 0; i < 4; i++)
        bad |= u->s1x[i] > 127u || u->s2x[i] > 127u;
    if (bad) {
        u->s1k3 = 0, u->s2mix = 127;
        for (i = 0; i < 4; i++)
            u->s1x[i] = u->s2x[i] = 0;
    }
    if (fmt < 18u) {                             /* (before 18 no 1/4D: dl_old) */
        if (u->par[TP_CTYPE] == EF_DELAY)
            u->par[TP_CAMT] = dl_old(u->par[TP_CAMT]);
        if (u->itype == EF_DELAY)
            u->i1 = dl_old(u->i1);
    }
    if (fmt < 7u && (u->par[TP_FTYPE] == 4u || u->par[TP_FTYPE] == 5u))   /* (before 7, off (FT_DYNAMIC) sat at 4
                                                  * and bp12 at 5: swap) */
        u->par[TP_FTYPE] = (uint8_t)(9u - u->par[TP_FTYPE]);
    u->name[NAME_LEN - 1] = 0;
    if (u->engine >= NENGINE) {
        u->name[0] = 0;
        return -1;
    }
    return 0;
}
/* a user preset sent over USB (samples.c USER_PUT: tools/loom_presets.py, preset packs) into slot k (0..15), saved at
 * once: 0, 1 slot or size, 5 no sound (its engine), 9 a format this build does not know (newer), 3 the save failed */
int user_preset_put(int k, const uint8_t *src, uint32_t fmt, uint32_t len)
{
    user_preset_t u;
    if (fmt > PRESETS_FORMAT || fmt < 6u)
        return 9;
    if (k < 0 || k >= NUSER_PRESETS || len != preset_len(fmt))
        return 1;
    if (user_preset_from(&u, src, fmt) || !u.name[0])
        return 5;
    return user_preset_set(k, &u) ? 3 : 0;
}
/* an OBJ_UP object into io_buf: its format, or 0 (none, or not one this build reads) */
static uint32_t up_load(uint32_t obj)
{
    int n = plat_store_load(obj, io_buf, sizeof io_buf);
    uint32_t fmt = n >= 4 ? get32(io_buf) : 0u;
    return fmt >= 19u && fmt <= PRESETS_FORMAT && n == (int)(4u + UP_PER * preset_len(fmt)) ? fmt : 0u;
}
static void up_empty(user_preset_t *u)
{
    memset(u, 0, sizeof *u);
    u->engine = 0xFFu;
}
/* io_buf as OBJ_UP object obj will be saved: its presets made this format's in place (the last first: a preset is
 * never shorter in a later format), fmt the format io_buf holds (0: none: all empty); n of them from io_buf + at
 * (the rest empty) */
static void up_image(uint32_t fmt, uint32_t at, uint32_t n)
{
    const uint32_t lo = fmt ? preset_len(fmt) : 0u;
    for (int k = UP_PER; k-- > 0;) {
        user_preset_t u;
        if (!fmt || (uint32_t)k >= n || user_preset_from(&u, io_buf + at + (uint32_t)k * lo, fmt))
            up_empty(&u);
        memcpy(io_buf + 4u + (uint32_t)k * sizeof u, &u, sizeof u);
    }
    put32(io_buf, PRESETS_FORMAT);
}
/* user preset k (0 .. NUSER_PRESETS - 1) from the flash: 0, or -1 (none) */
int user_preset_get(int k, user_preset_t *u)
{
    uint32_t fmt;
    if (k < 0 || k >= NUSER_PRESETS || !user_name[k][0] || !(fmt = up_load(OBJ_UP0 + (uint32_t)k / UP_PER)))
        return -1;
    return user_preset_from(u, io_buf + 4u + (uint32_t)(k % UP_PER) * preset_len(fmt), fmt) || !u->name[0] ? -1 : 0;
}
/* user preset k saved (its object rewritten); its name and engine kept in RAM: 0, or the store's error */
int user_preset_set(int k, const user_preset_t *u)
{
    const uint32_t obj = OBJ_UP0 + (uint32_t)k / UP_PER, fmt = up_load(obj);
    int rc;
    if (k < 0 || k >= NUSER_PRESETS)
        return -1;
    if (fmt != PRESETS_FORMAT)
        up_image(fmt, 4u, UP_PER);
    memcpy(io_buf + 4u + (uint32_t)(k % UP_PER) * sizeof *u, u, sizeof *u);
    rc = save_buf(obj, UP_LEN);
    if (rc == 0) {
        memcpy(user_name[k], u->name, NAME_LEN);
        user_name[k][NAME_LEN - 1] = 0;
        user_engine[k] = u->engine;
    }
    return rc;
}

int presets_load(void)
{
    int n, k;
    uint32_t i, fmt, cnt, klen, kat, ob;
    for (k = 0; k < NUSER_KITS; k++)
        user_kit_name[k][0] = 0;
    stored_known[OBJ_PRESETS] = stored_known[OBJ_UP0] = stored_known[OBJ_UP1] = 0;   /* (what the flash holds read
                                                  * again: a restore, the simulator's storeload) */
    n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    fmt = n >= 4 ? get32(io_buf) : 0u;
    if (fmt < 19u && (kits_at(fmt, n, &cnt, &klen) || ((fmt == 6u || fmt == 7u) && n == (int)PRESETS_V7))) {
        /* (before 19 the presets object held 16 presets, the kits after: the presets to OBJ_UP0's first 16 (the
         * object made in io_buf, over the old one), then the kits moved down (presets_image reads the old object
         * again); cut short between, the next boot does it again, the same) */
        up_image(fmt, 4u, 16u);
        if (save_buf(OBJ_UP0, UP_LEN) == 0)
            presets_save();
    }
    for (ob = 0; ob < 2u; ob++) {                /* the names and engines */
        const uint32_t f = up_load(OBJ_UP0 + ob), lo = f ? preset_len(f) : 0u;
        for (i = 0; i < UP_PER; i++) {
            user_preset_t u;
            const uint32_t j = ob * UP_PER + i;
            if (!f || user_preset_from(&u, io_buf + 4u + i * lo, f))
                up_empty(&u);
            memcpy(user_name[j], u.name, NAME_LEN);
            user_name[j][NAME_LEN - 1] = 0;
            user_engine[j] = u.engine;
        }
    }
    n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    fmt = n >= 4 ? get32(io_buf) : 0u;
    kat = kits_at(fmt, n, &cnt, &klen);
    if (!kat)
        return -1;
    for (k = 0; k < (int)cnt; k++) {
        const uint8_t *img = io_buf + kat + (uint32_t)k * klen;
        for (i = 0; i < NAME_LEN; i++)
            user_kit_name[k][i] = (char)img[i];
        user_kit_name[k][NAME_LEN - 1] = 0;
        if (img[NAME_LEN + TP_ENGINE] != EG_DRUMLINE)
            user_kit_name[k][0] = 0;
    }
    stored_known[OBJ_PRESETS] = 1;
    stored_hash[OBJ_PRESETS] = hash_of(io_buf, (uint32_t)n);
    return 0;
}

/* a development build's kit (presets format before 10): its keys' models as kit_load's callers fixed them (keys_fix);
 * stored this format's, it is not told again */
static void kit_keys_dev(uint8_t *img)
{
    uint8_t kp[NTP];                             /* (on the stack: a migration, a kit sent) */
    memcpy(kp + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
    keys_fix(kp, 1);
    memcpy(img + NAME_LEN + NTP_SOUND, kp + TP_DRUM0, KIT_KEYS);
}
/* the presets object in io_buf as it will be saved (19: the kits alone): the kits as the flash holds them, moved down
 * from an older format's place (after its presets), each made this format's; none, from an unknown one. (Down, the
 * first first: a kit grown by kit_old ends before the next one's start, the old presets' room between) */
static void presets_image(void)
{
    int n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    const uint32_t fmt = n >= 4 ? get32(io_buf) : 0u;
    uint32_t i, k, cnt, len, from = kits_at(fmt, n, &cnt, &len);
    const int up = from == PRESETS_KITS;         /* (19, 20: from the same place, each longer now: the last first) */
    for (uint32_t j = 0; from && j < cnt; j++) {
        k = up ? cnt - 1u - j : j;
        const uint32_t dst = PRESETS_KITS + k * KIT_LEN;
        for (i = 0; i < len; i++) {              /* (up: from its end, as it moves over itself) */
            const uint32_t q = up ? len - 1u - i : i;
            io_buf[dst + q] = io_buf[from + k * len + q];
        }
        kit_now(io_buf + dst, fmt, len);
        if (fmt < 10u)
            kit_keys_dev(io_buf + dst);
    }
    for (i = PRESETS_KITS + (from ? cnt : 0u) * KIT_LEN; i < PRESETS_LEN; i++)
        io_buf[i] = 0;
    put32(io_buf, PRESETS_FORMAT);
}

int presets_save(void)
{
    presets_image();
    return save_buf(OBJ_PRESETS, PRESETS_LEN);
}

int kit_load(int slot, uint8_t *img)
{
    int n;
    uint32_t i, at, fmt, cnt, len;
    if (slot < 0 || slot >= NUSER_KITS || !user_kit_name[slot][0])
        return -1;
    n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    fmt = get32(io_buf);
    at = kits_at(fmt, n, &cnt, &len);
    if (!at || slot >= (int)cnt)
        return -1;
    for (i = 0; i < len; i++)
        img[i] = io_buf[at + (uint32_t)slot * len + i];
    kit_now(img, fmt, len);
    img[NAME_LEN - 1] = 0;
    return img[NAME_LEN + TP_ENGINE] != EG_DRUMLINE ? -1 : fmt >= 10u ? 0 : 1;
}

int kit_save(int slot, const uint8_t *img)
{
    uint32_t i;
    int rc;
    if (slot < 0 || slot >= NUSER_KITS)
        return -1;
    presets_image();
    for (i = 0; i < KIT_LEN; i++)
        io_buf[PRESETS_KITS + (uint32_t)slot * KIT_LEN + i] = img[i];
    rc = save_buf(OBJ_PRESETS, PRESETS_LEN);
    if (rc == 0) {
        for (i = 0; i < NAME_LEN; i++)
            user_kit_name[slot][i] = (char)img[i];
        user_kit_name[slot][NAME_LEN - 1] = 0;
    }
    return rc;
}

/* a kit sent over USB (samples.c KIT_PUT: preset packs, a backup's kits) into user kit k (0 .. NUSER_KITS - 1), in
 * presets format fmt (KIT_LEN bytes from 17, KIT_LEN16 from 8), made this format's as the flash's are (kit_old, the
 * 1/4D, a development build's models), saved at once: 0, 1 slot or size, 5 not a kit, 9 a newer format, 3 not saved */
int kit_put(int k, const uint8_t *src, uint32_t fmt, uint32_t len)
{
    uint8_t img[KIT_LEN];
    if (fmt > PRESETS_FORMAT || fmt < 8u)
        return 9;
    if (k < 0 || k >= NUSER_KITS || len != (fmt >= 21u ? KIT_LEN : fmt >= 17u ? KIT_LEN17 : KIT_LEN16))
        return 1;
    memcpy(img, src, len);
    kit_now(img, fmt, len);
    if (fmt < 10u)
        kit_keys_dev(img);
    img[NAME_LEN - 1] = 0;
    if (!img[0] || img[NAME_LEN + TP_ENGINE] != EG_DRUMLINE)
        return 5;
    return kit_save(k, img) ? 3 : 0;
}

/* every value to the engine (boot, load): the tracks, the FX, the master, the transport */
void project_apply(void)
{
    int t, k;
    engine_cuts_refs(1);
    for (t = 0; t < NALLTRK; t++)
        engine_set_all(t);
    for (k = 0; k < NMS; k++)
        engine_master(k, proj.master[k]);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;               /* at once (a save right after reads it back) */
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
    seq.clock = proj.clock < SEQ_NCLK ? proj.clock : SEQ_CLK_RECEIVE;
    seq.send_notes = proj.send_notes;
    seq.loop_free = (uint8_t)((proj.rsv[2] & 8u) != 0);   /* (pages.c LOOP_FREE: a loop throw let go drifts) */
    seq.metronome = proj.metronome < SEQ_NMETRO ? proj.metronome : SEQ_METRO_REC;
    engine_scene(proj.scene < NSCENE ? proj.scene : 0, 0);
    engine_metronome(seq.metronome);
    engine_pool_fresh();                                  /* (what fitted when it was saved fits again) */
}
