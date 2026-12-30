/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8: the project (everything that is saved), the app's entry points and its half of the contract with fm1-base
 * (base/device/unity.c, base/host/plat_host.c). Included first by fm1-base's unity build and by its simulator. */
#pragma once
#include <stdint.h>
#define GET_SOUNDS "install sounds: bit.ly/fm1-loom8"   /* (our site: its installer adds LOOM-8's own sounds and what
                                                  * the resource region lacks; the hub's writes the package alone. From its
                                                  * ninth letter on, "sounds: ...": jacquard's picture in large type) */
#define SYNC_AT 16u                              /* proj.rsv[9] / SYNC_AT (its high four bits): Setup's SYNC, SYNC_MS's
                                                  * index; 0 auto: 75 ms before a Bluetooth clock (it comes that late), else 0 */
extern const int16_t SYNC_MS[16];
#define AUD_ALWAYS 4u                            /* proj.rsv[9]: AUDITION on, 8: off; neither: when stopped (pages.c audition) */
#define AUD_NEVER 8u
#include "plat.h"
#include "diag.h"                             /* LOOM_DIAG: the diagnostics, development builds only */
#include "seq/pattern.h"
#include "seq/seq.h"
#include "dsp/synth.h"
#include "dsp/fx.h"

#define APP_NAME "LOOM-8"
#define APP_DIM_LEVELS                   /* plat_dim_ns: LIGHTS night's fainter glow (ui.c leds) */
#define APP_BLOCK 256u                  /* frames a render (5.8 ms): fm1-base's USB audio input takes 256-frame halves
                                         * at most (felucca-bsp usb.c); LOOM-8's own platform had 512-frame halves,
                                         * each rendered as two 256-frame calls, which is what the simulator always did */
#define FM1B_UAC_DEEP 1                 /* the USB audio input a half deeper: a song's busy blocks take most of their
                                         * time, which ran fm1-base's ring dry (holds in a recording; base/device/unity.c) */
#define APP_CANVAS_PX (240u * 40u)      /* a third of the main band (240 x 120): taller bands draw in strips (pages.c
                                         * strip_begin). 60 rows until 2026-12-22: the 9.6 KB are the engine's code
                                         * now (tools/ram_far.py), which gives the main loop, the drawing too, more time
                                         * than the third strip takes */
#define APP_SYS_TEXT                    /* fm1-base's own screens (crash, update, restore, calibration) in LOOM-8's faces:
                                         * gfx_loom.c app_sys_*; fm1-base's are then not linked (18 KB) */

/* the store, all in the data area: the panel calibration (the platform's, where every fm1-base firmware keeps it),
 * the user presets at 0xDE000, then NPROJ project slots of PROJ_NOBJ objects each (the settings, then the LZ chunks
 * of the patterns), two 4 KB sectors an object, from 0x97000 up to 0xC1000. The user sample bank is raw flash
 * beside them, 200 KB in two windows (dsp/sample.h SMP_REG*, plat_data): 0xC1000..0xDBFFF (108 KB, after the
 * projects, up to the calibration) and fm1-base's PLAT_XDATA1 0xE5000..0xFBFFF (92 KB, above the update's staging);
 * app.c checks that no store object lies in them. The app area reaches 0x97000 (fm1.toml app_end, since 0.19: what
 * was PLAT_XDATA0, the bank's third window, 16 KB).
 * Nothing of LOOM-8's is left free in the data area; above it, 0xE0000..0xE4FFF is the update's staging and
 * 0xFC000.. Felucca's settings pair (neither LOOM-8's). LOOM-8 was never released, so this map did not have to
 * keep its own platform's (four slots); it does, but for the fourth slot: the same numbers at the same places, so
 * what a development build saved in slots 1 to 3 and the presets carry over (the sample bank moved: upload it
 * again) */
char *slot_num(char *p, int slot);       /* slot (from 0) as its number from 1, "1".."16" at p: the end */
#define NPLACE 3                        /* projects' places in the flash (the store map's); NPROJ, the slots, below */
#define PROJ_NOSLOT 0xFFu                /* proj_slot of a new project when every slot is taken: SAVE TO gives it one */
#define PROJ_NOBJ 7
/* OBJ_UP0, OBJ_UP1: the user presets, 32 each (presets format 19, 2026-11-27: 64 of them; the presets object the kits
 * alone), pooled after the projects' objects; OBJ_BLE after them (its id moved from 23: the radio's pairing kept in
 * Felucca's settings pair under its old id is read as none once, and made again) */
enum { OBJ_PANEL, OBJ_PRESETS, OBJ_PROJ0, OBJ_UP0 = OBJ_PROJ0 + NPLACE * PROJ_NOBJ, OBJ_UP1, OBJ_BLE, OBJ_NOBJ };
#define OBJ_PROJ(place, k) (OBJ_PROJ0 + (place) * PROJ_NOBJ + (k))
/* a slot's place: slots 1..3 their own; the card build's 4..16 the first's (one project in the flash at a time there,
 * the open one; which slot is in the first place: its settings' rsv[0] high nibble, PROJ_TAG) */
#define PROJ_PLACE(slot) ((slot) < NPLACE ? (slot) : 0)
#define OBJ_SLOT(slot, k) OBJ_PROJ(PROJ_PLACE(slot), k)
#define APP_STORE_MAP {0xDC000u, 0xDE000u, \
    0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, \
    0xA5000u, 0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, 0xB1000u, \
    0xB3000u, 0xB5000u, 0xB7000u, 0xB9000u, 0xBB000u, 0xBD000u, 0xBF000u, \
    0x97000u, 0x97000u,                 /* OBJ_UP0, OBJ_UP1: pooled (storage.c: no pair; not read) */ \
    0xFC000u}                          /* OBJ_BLE: the radio's address and pairing, in Felucca's settings pair */
/* the projects' objects pooled (fm1-base storage.c, 2026-10-31): 20 sectors from 0x97000 for the three slots' 21
 * objects, which until 0.12 had a pair each (42 sectors, to 0xC0FFF: the map above, kept for that), so a project of a
 * few KB takes two sectors and the slots share the room; three of 15 KB packed always fit (MEMORY FULL past the room:
 * project.c). The A/B pairs' copies move into the pool at the first boot (st_pool_boot); 0xAB000..0xC0FFF (22
 * sectors, 88 KB) are then free for the 909 samples' resource region */
#define APP_STORE_POOL
#ifndef FM1B_ERASE_SLICED
#define FM1B_ERASE_SLICED 1                      /* flash erases in ~1 ms windows, the sound and the lights on between
                                                  * them. One window each silenced the sound ~20 ms (the card's background
                                                  * writes, 2026-12-07) and blinked the lights at an autosave (#14) */
#endif
#if FM1B_SD
/* the card build (docs/card/STREAMING.md; tools/card_conf.py): the app area to 0xB3000, the resource region's 4
 * sectors after it, then the pool's 10 (0xB7000; 0xA1000 until 2026-12-07 evening, when the 909 cymbals moved to the
 * card: tools/factory_files.py, dsp/d909.c) (the open project and the user presets: the other projects are files on the card, lproj.c; 0x9F000 and 12 until
 * 2026-12-06, 0xA0000 and 11 until 2026-12-07 (fm1-base's card samples): each time a sector more for the card's code,
 * its pool read afresh, back up first). The objects keep
 * their numbers, so either build reads what the other left as what it is; what the standard build kept in
 * 0x97000..0x9EFFF is the card build's code (back up first: the installer asks) */
#define LOOM_CARD 1
#define NPROJ 16                         /* project slots: the open one in the flash, the rest files on the card (lproj.c) */
#define APP_BACKUP_ELSEWHERE                     /* backup and restore: the projects not open are files on the card (lproj.c) */
int lproj_mount(void);                           /* the card read: its projects (lproj.c); 1: the flash holds none, the card one */
void lproj_flush(void);
void lproj_tick(int busy);                       /* the main loop: the open project's copy to the card, when not busy */
int lproj_card(void);                            /* the card in and read */
void lproj_gone(void);                           /* the card gone: its projects out of reach */
#define DRIVE_USB 1u                             /* proj.rsv[9]: CARD is a USB drive (fm1.toml usb_drive: the FM-1's own
                                                  * setting, project.c DEV_BITS9; rsv[3] is full); the port a host */
int app_backup_get(uint32_t obj, uint32_t *len, uint32_t *crc);
int app_backup_read(uint32_t obj, uint32_t off, void *dst, uint32_t n);
int app_backup_put(uint32_t obj, const void *src, uint32_t len);
#if LOOM_CARD
#define APP_USB_HOST_NO_RAW                      /* (the USB drive's host: no raw MIDI input, its 256 B) */
/* (USB-MIDI devices on the host since 0.31: USB PORT host with CARD on the m-card; hubs: a drive or a MIDI device
 * behind a powered hub, one at a time) */
#define APP_USB_STATS 1                          /* (card_stat: USB audio's counters, base plat_usb_audio_stats) */
#define APP_CARD_FILES_LEND 1                    /* (the card's sector cache while a computer reads files: app.c) */
void app_card_files_lend(void);
#endif
#if LOOM_CARD
#define APP_BLIT_GAP                             /* app_blit_gap: the card streams refilled between a frame's strips */
#endif
#define APP_LOOP                                 /* app_loop: the card streams' pump (fm1-base cards cs_pump), every pass */
int card_streaming(void);                        /* a card sample sounding (app.c) */
extern uint32_t card_dry_start;                  /* ... its dry frames at starts (app.c) */
typedef struct { uint8_t stream, fmt, hpk, trk; uint16_t ms; uint32_t dry, frames, h0, head_n, base, hi, rd, fps, cap; } card_dry_t;
typedef struct { uint32_t gap, out, in[4], ms; } card_stall_t;
extern card_stall_t card_stall_log[4];
extern uint32_t card_stall_n;
extern uint32_t card_frames_drawn;
extern card_dry_t card_dry_log[4];               /* ... the last four dry starts */
extern uint32_t card_dry_n;
void ck_start(int on);                           /* a test build's read check (app.c, FM1B_SD_CHECK) */
void ck_counts(uint32_t *v);                     /* ... its 10 counts */
/* the card's sample folder and the project's samples (lcard.c, on fm1-base's card samples: base/docs/CARD-SAMPLES.md) */
static uint32_t lcard_pos(int v);                       /* the sample knob's place for value v (factory, then the files) */
static int lcard_take(uint32_t i);
const int8_t *lcard_outline(int j);
uint32_t lcard_outline_done(void);              /* (its columns so far: the picture drawn again as they come) */              /* card number j's outline, from its half copy's file (lcard.c) */                      /* file i in a slot of the project: its value, or < 0 */
static int lcard_909_ok(void);                          /* the 909 cymbals on the card (or not tried yet) */
/* the multisample engine's instruments (lmulti.c): the card's .sfz files, the project's MS_NINST */
static uint32_t ms_pos(int v);                          /* the instrument knob's place for value v (0 none, then the list) */
static uint32_t ms_count(void);                         /* .sfz files in the list */
static void ms_list_done(void);                         /* the browser shut: the list's file closed */
int ms_debug(uint32_t *o);
int ms_inst_regions(int in);                             /* instrument in's regions in its file (lmulti.c) */                               /* (measuring) the regions' state: card_stat regions */
static int ms_list_name(uint32_t i, char *o);           /* file i's name for the screen (SMP_NAME bytes): 0, or 1 */
static int ms_take(uint32_t i, int trk);                /* file i as an instrument of the project: its value, or < 0 */
static int ms_rows(const char *dir, uint32_t *pos, uint8_t *fold, int max);   /* a folder of them for the browser */
static int ms_row_name(const char *dir, uint32_t i, int fold, char *o, uint32_t max);
static int ms_dir_of(uint32_t i, char *dir, uint32_t max);   /* file i's folder (for the browser) */
static int lcard_fact_have(int i);                      /* factory sample i's file on the card (or the card not read) */
static int lcard_fact_loading(int i);                   /* ... on the card and not loaded yet */
#define CYMBALS_OK() lcard_909_ok()
static void lcard_project(int slot);                    /* a project loaded (its slot, -1 a new one): the slots made its */
static void lcard_saved(int slot);                      /* ... saved */
static void lcard_keep(int g, int trk);                 /* a preset (g) or a kit (NUSER_PRESETS + k) saved from trk */
static void lcard_bring(int g, int trk);                /* ... loaded on trk */
const char *card_pick_name(int trk, int p);      /* the file the sample knob shows while it turns (ui.c), or 0 */
#define APP_STORE_POOL_BASE 0xB7000u
#define APP_STORE_POOL_N 10u
#define APP_STORE_POOL_OLD 10u
#else
#define LOOM_CARD 0
#define NPROJ NPLACE                     /* project slots, each in its place in the flash */
#define APP_STORE_POOL_BASE 0x97000u
#define APP_STORE_POOL_N 20u
#define APP_STORE_POOL_OLD 42u
#endif
#ifndef CYMBALS_OK
#define CYMBALS_OK() d909_res_ok()                /* the 909 cymbals there (the card build's: lcard.c) */
#endif
#define APP_STORE_POOL_OBJ0 OBJ_PROJ0
#define APP_STORE_POOL_OBJN (NPLACE * PROJ_NOBJ + 2)   /* (and OBJ_UP0, OBJ_UP1) */
/* up to 0.12 a save wrote every stream object past the packed stream as its format word alone (project.c st_flush:
 * PROJ_STREAM, 4 bytes): nothing to keep, so not moved into the pool (a stream object holds data after the word) */
/* the resource region (fm1-base device/res.c; fm1.toml resources): the 909 cymbals' samples (tools/gen_909res.py), in
 * the sectors the pool freed */
#if !FM1B_SD                                     /* (the first: base/tools/build.py reads it) */
#define APP_RES_BASE 0xAB000u
#define APP_RES_SECTORS 22u
#else                                            /* the card build: the wavetables and the large letters only (16 KB;
                                                  * tools/card_conf.py resources_base says it) */
#define APP_RES_BASE 0xB3000u
#define APP_RES_SECTORS 4u
#endif
#define APP_STORE_POOL_EMPTY(obj, p, n) \
    ((n) == 4u && ((obj) - OBJ_PROJ0) % PROJ_NOBJ >= 2u && (p)[0] == 2u && !(p)[1] && !(p)[2] && !(p)[3])

/* backup and restore over USB (fm1-base's backup.c; base/tools/fm1_backup.py, base/web/backup): the user presets
 * and the three project slots, all or nothing. Not the user sample bank (raw flash, not store objects: its source is
 * the player's own WAVs, tools/loom_samples.py); a restore writes only the objects listed here, never its windows */
#define APP_BACKUP_OBJS {OBJ_PRESETS, \
    OBJ_PROJ0 + 0, OBJ_PROJ0 + 1, OBJ_PROJ0 + 2, OBJ_PROJ0 + 3, OBJ_PROJ0 + 4, OBJ_PROJ0 + 5, OBJ_PROJ0 + 6, \
    OBJ_PROJ0 + 7, OBJ_PROJ0 + 8, OBJ_PROJ0 + 9, OBJ_PROJ0 + 10, OBJ_PROJ0 + 11, OBJ_PROJ0 + 12, OBJ_PROJ0 + 13, \
    OBJ_PROJ0 + 14, OBJ_PROJ0 + 15, OBJ_PROJ0 + 16, OBJ_PROJ0 + 17, OBJ_PROJ0 + 18, OBJ_PROJ0 + 19, OBJ_PROJ0 + 20, \
    OBJ_UP0, OBJ_UP1}
#define APP_BACKUP_MAGIC 0x42384D4Cu     /* "LM8B" */
#define APP_BACKUP_VERSION 2u            /* 2: the user presets' objects at the end (OBJ_UP0, OBJ_UP1) */
#define APP_BACKUP_VERSION_MIN 1u        /* 1's backups restore too: their presets in the presets object, moved at load */
#define APP_BACKUP_WHAT "replaces projects, presets"
#define APP_BACKUP_BUF loom_io_buf      /* project.c's object buffer, lent to a restore (fm1-base's own: 3.8 KB of the pool) */
extern uint8_t loom_io_buf[];
/* the cache RAM (fm1.toml cache_ram_ways; plat.h plat_cache_ram): what only the first core's code reads, the main loop's
 * and the audio interrupt's (no DMA, nothing the second core's jobs read, no audio buffer): the project, the
 * sequencer, project.c's object buffer, the undo, the SEL list. app_init stops when its test failed. The host:
 * plain memory */
#ifdef PLAT_HOST
#define LOOM_CR
#else
#define LOOM_CR __attribute__((section(".cache_ram")))
#endif
int app_backup_playing(void);
void app_backup_flush(void);
void app_backup_hold(int on);
void app_backup_restored(void);

/* the contract: the platform calls these (app.c) */
void app_init(void);                    /* boot: the user bank, the project, the presets, the engine, the second core */
void app_render(int32_t *lr, uint32_t n, uint32_t gain_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                   /* silence now (before an update rewrites the flash) */
void app_ui_init(void);

void app_frame(void);
void app_input_only(void);
#define APP_TICK                        /* 1 kHz, the timer interrupt: the keys read and their notes played on time (ui.c
                                         * app_tick), whatever the main loop is drawing or waiting for */
void app_tick(void);
void app_say(const char *a, const char *b);
#define APP_UPDATE_BEGIN                 /* an update starts: the lights off first (app.c) */
#define APP_BTDEV                       /* Bluetooth MIDI devices (fm1-base lib/btdev.h): GLO's BT DEVICE list (bt.c) */
#define APP_SPLASH                      /* the name over the eight tracks' inks woven as threads */
void app_splash(void);
#define APP_REDRAW                      /* the screen mirror lost a part (or a viewer came): every band again */
void app_redraw(void);
#define APP_CPU_396                     /* Setup's CPU: 396 MHz from the next start (project.c, the slot opened at power-on) */
int app_cpu_396(void);
#define APP_SYSEX                       /* the user sample bank over USB-MIDI (samples.c: F0 7D 46 4C) */
int app_sysex(const uint8_t *p, uint32_t n);
#define APP_WEB                         /* the browser build's own exports (web.c: the WAV export page's render) */
#ifdef PLAT_WEB
int loom_render_open(int slot);         /* render.c: a slot loaded, its song's slots (-1 empty) */
uint32_t loom_render_scenes(void);      /* the scenes that exist, a bit each */
int loom_render_start(int scene, int loops);   /* the song (scene < 0) or a scene loops times, from the top: its bars */
int loom_render_playing(void);          /* 0 once it has ended */
int16_t *engine_tap_block(void);        /* engine.c: the block's track taps, 2 * NTRK 16-bit channels a frame (stems) */
#endif

/* the host simulator's part (host.c): LOOM-8's checks and commands, the screen reader's dump */
#ifdef PLAT_HOST
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
#define APP_HOST_SPEAKDUMP
void app_speak_dump(void);
#define APP_HOST_REBOOT
void app_host_reboot(void);
#define APP_HOST_FAILS
int app_host_fails(void);
#define APP_HOST_MS                     /* the voices' and the estimated load's peaks (host.c "stats") */
void app_host_ms(void);
#define APP_HOST_CPU2                   /* the second core simulated in host.c (its work counted apart) */
#endif

/* LOOM-8's own platform extras, beyond fm1-base's plat.h (its second core too: fm1.toml cpu2 = true): on the FM-1 in
 * plat_loom.c (felucca-bsp's helpers), in the simulator in host.c */
uint32_t plat_cpu_peak_pct(void);       /* the render's peak load since the last call, % */
uint32_t plat_cycles(void);             /* a cycle counter for the profiler (ISR) */
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max);   /* the copy before the current one (a torn stream) */
int plat_store_revert(uint32_t obj);    /* the current copy taken away, the one before it current again (none: nothing) */
int loom_store_save(uint32_t obj, const void *src, uint32_t len);  /* plat_store_save, the host keeping the copy before */
int plat_vdc14_mv(void);                /* VDC14 as set at start, mV (the Status page) */
int plat_sysvdd_mv(void);
int plat_last_crash(uint32_t v[5]);     /* 1: a crash since power-on (vec, pc, emu, dbg, rets as its red screen) */
/* the lights: lit buttons and keys; glow: the unlit buttons dim (PLAY's green one); dim_keys dim; red: PLAY red */
void loom_lights(uint32_t buttons, uint32_t keys, int glow, uint32_t dim_keys, int red);

/* a debug build (not tools/build.py --release): GLO's last page, Debug, with the load, the voices and CORES */
/* GLO's Debug page: development builds', but for the standard one's (its flash went to the drums' own lengths, 2026-12-13:
 * tools/perf_read.py reads the same over USB). The card build's and the simulator's */
#ifndef LOOM_DEBUGPG
#if defined(PLAT_HOST) || (defined(LOOM_CARD) && LOOM_CARD)
#define LOOM_DEBUGPG LOOM_DIAG
#else
#define LOOM_DEBUGPG 0
#endif
#endif
#define USB_HOST_ON 2u                           /* proj.rsv[9]: USB PORT host (CARD on the m-card: MIDI devices on the
                                                  * port). DRIVE_USB alone (saved before 0.31): host too */
void app_usb_port(void);                         /* USB PORT or CARD changed (app.c) */
#define DEBUG_BUILD (APP_VERSION[0] == 'D' && APP_VERSION[1] == 'E' && APP_VERSION[2] == 'V' && \
                     (!APP_VERSION[3] || APP_VERSION[3] == 'T'))   /* DEV, or the load test's DEVTEST */
#define PROJ_MAGIC 0x384D4F4Cu          /* "LOM8" (was "XXY1": XY-1's projects start fresh) */
#define PROJ_FORMAT 40u                 /* (10, 0.5-beta's, to 12 load too: project.c migrate_old; older ones do not)
                                         * 40: the tricks' chances (patterns_t tcond, comp's top bits: pattern.h TC_OF;
                                         *     older: every trick always);
                                         * 39: each drum's filter envelope (synth.h TP_DFE0: 22 values a track; older: as
                                         *     its amp envelope);
                                         * 38: the arp's gate (TP_AP1 6..127, 5..100 % of its period; older: short /
                                         *     medium / long, 0..2: 25 / 50 / 90 %, its locks and motion too; #50);
                                         * 37: the patterns' steps on pages (pattern.h page_t; older: 64 steps each,
                                         * project.c pages_from_old);
                                         * 36: the two mod envelopes (synth.h TP_ME0: 14 values a track; older: off);
                                         * 35: the delay's 1/4D (its TIME knob's 122..127, 1/4 before: dl_old);
                                         * 34: the Mix page's audio mutes (mixm, mixk after the tracks, packed with
                                         *     them; older: every track on);
                                         * 33: the arp's 1/4D, its slowest (every arp speed, its locks and motion
                                         *     one further); the master filter three (drums, melodic, mix) and one
                                         *     resonance (31..32's drums' resonance: the melodic filter, off);
                                         * 32: the MOD track (pattern.h AUX_MOD: its patterns and the scenes' MOD
                                         *     column after the store's end; its lanes the pool's; older: empty);
                                         * 31: the master filter (Master Filter: the drums' and the mix's, four
                                         *     values after the slot's; older projects: off, 64 / 0);
                                         * 30: the master color is a slot of the one effects list (its type the
                                         *     catalog's tape or sampler; its knob 3 and extras: five more values);
                                         * 29: the FX tracks are slots of the one effects list (their slot 1: the
                                         *     effect, knobs, extras; the return its mix), from their pick, four knobs,
                                         *     PING WIDTH, WOBBLE, SMEAR and level (project.c fx_old);
                                         * 28: the one effects list: a track's two slots (the character slot 1, its
                                         *     types the catalog's; the insert slot 2, its knobs and mix moved),
                                         *     their third knob, mix and extras (TP_S1K3 .. TP_S2X4), the tracks' last
                                         *     parameters (project.c old_slots, old_slot_lane);
                                         * 27: the delay's WOBBLE and SMEAR (TP_FX_WOBBLE, TP_FX_SMEAR: an FX track's
                                         *     TP_X2, TP_X3; older: 0), REPEATS a ring time up to held (older: the
                                         *     feedback 0.95 x / 127, converted: project.c old_repeats);
                                         * 26: the tracks' inserts (TP_ITYPE, TP_I1..I3), their last parameters
                                         *     (older: off);
                                         * 25: knit's analog (TP_KANALOG), the tracks' last parameter (older: 0);
                                         * 24: rayon's Ops page (TP_ROPS, TP_RRATIO, TP_RDEPTH, TP_RFB), the tracks'
                                         *     last parameters (older: off, rayon as before);
                                         * 23: knit's Mod page (TP_KSYNC, TP_KSWEEP, TP_KCROSS, TP_KSUB), the tracks'
                                         *     last parameters (older: 0 each, as before);
                                         * 22: knit's osc 2 wave and shape (TP_O2WAVE, TP_O2SHAPE), the tracks' last
                                         *     parameters (older: osc 1's wave, as before);
                                         * 21: the arp's dotted speeds, the delay's triplet times (project.c OLD_ARP);
                                         * 20: an FX track's PING WIDTH (TP_FX_WIDTH, its TP_X1; older: 127, full);
                                         * 19: the random player's octaves up (TP_RUP), the tracks' last parameter;
                                         *     TP_P4 its octaves down, 0..3 (was one knob: project.c OLD_OCT);
                                         * 18: the kits' hit settings (pats.hit: a sound's own chance and tricks);
                                         * 16: knit's osc 2 fine (TP_O2FINE), the tracks' last parameter;
                                         * 15: a kit key's knobs 5..8 (TP_DRUMX: an eight-knob model's second page), after
                                         * the keys; the settings object's tracks packed (project.c settings_pack);
                                         * 14: the filter type off (FT_DYNAMIC) moved past bp12 (TP_FTYPE 4 and 5 swap);
                                         * 13: the shared LFO (the conductor's LFO slots: glfo_defaults on an older one);
                                         * 12: a scene's kit sound mutes per kit track (scene_t kmute[NKITM]);
                                         * 11: 32 scenes, a scene's kit sound mutes (one mask);
                                         * 10: a kit key's own sends (DP_SEND1/2, the kit's track sends gone), a
                                         *     parameter's index past a byte (a lane's 16 bits, LANE_TUNE moved);
                                         * 9: the sound's octave (TP_OCT) moved TP_PLAYER on;
                                         * 8: the WEAVE track (its patterns, its settings: a track more);
                                         * 7: a kit step's sounds as bits (pattern.h kit_*: any of the 11);
                                         * 6: the engine's second page (TP_X1..X4: brocade's sub) moved TP_PLAYER on
                                         * (and every index after it); 5: the master's pump (master[] 12 -> 16
                                         * bytes, out of rsv[]); 4: no tape (its track and send), the reverb's modes, the master's tape,
                                         * and each drum key its envelope and filter (DP_N 9 -> 18); 2: the character
                                         * stage moved TP_PLAYER on (and every index after it) */
#define NUSER_PRESETS 64                 /* (16 until presets format 19) */
#define NAME_LEN 12

typedef struct {
    uint8_t par[NTP];                   /* dsp/synth.h: the sound, player, mix, brain, channel, the drum kit */
    char name[NAME_LEN];                /* the preset's name, as loaded or saved */
    uint8_t rsv[4];
} trk_t;

/* the settings object: small, stored raw. The patterns (seq/pattern.h patterns_t, in the pool) are
 * an LZ stream across the slot's other objects */
typedef struct {
    uint32_t magic, format;
    char name[NAME_LEN];                /* (unused since projects lost their names: a project is its slot, "Proj 2";
                                         * kept, so format 10's projects load) */
    uint16_t tempo_x10;                 /* 400..3000 */
    uint8_t swing;                      /* unused since the grooves (a reserved byte; the UI may still write it) */
    uint8_t groove;                     /* the project's groove type (pattern.h GR_*); each track has its amount */
    uint8_t metronome;                  /* SEQ_METRO_*: 0 off, 1 while recording, 2 on, 3 count-in only */
    uint8_t lights;                     /* 0 off, 1 keys and glow, 2 keys only, 3 night: 1, and the playing keys glow */
    uint8_t clock, send_notes, one_core, usb_full;
    uint8_t scene;                      /* the scene to start on */
    uint8_t trk_sel;                    /* the track selected */
    uint8_t rsv[10];                    /* (format 4 had 14: its last four are master[0..3] now); rsv[0] the count-in,
                                         * [1] the theme, [2] bits (pages.c): 1 REC's mode, 2 SCENES SWITCH
                                         * (SCENES_AT_END), 4 AUTOSAVE_OFF, 8 LOOP_FREE, 16 CC_OUT_OFF, 32 SCENES_OUT, 64 BT_AUDIO_ON, 128 BT_MIDI_OFF (bt.c);
                                         * [3] bits: 1 CC_IN_ENDLESS, 2 MOD_VIEW_OFF, 8 and 16 SCENES_AT_2, _4, 128 OTHER_CH_OFF;
                                         * [4..7] the save count (project.c: the slot saved or loaded last opens at
                                         * power-on); [8] the scenes used, written by every save (GLO's list shows
                                         * it without unpacking the patterns); [9] bits: 1 DRIVE_USB, 2 USB_HOST_ON,
                                         * 4 AUD_ALWAYS, 8 AUD_NEVER */
    uint8_t master[NMS];                /* fx.h MS_*: format 4's twelve end where these sixteen end (MS_NMS29; the
                                         * slot's five more since 30, MS_NMS30; the filter's four since 31) */
    trk_t trk[NALLTRK];
    uint8_t mixm[NTRK];                 /* the Mix page's audio mutes (format 34; the scenes' are note mutes): a track's
                                         * channel MIX_ON, MIX_MUTE (its dry and sends off) or MIX_WET (its dry off) */
    uint8_t mixk[NTRK][2];              /* a kit's keys muted there (bit k: key k + 1; low byte first) */
} settings_t;
enum { MIX_ON, MIX_MUTE, MIX_WET };
#define RSV_SCENES 8                    /* proj.rsv[RSV_SCENES]: the scenes used when saved (0: saved before 0.15) */

typedef struct {
    char name[NAME_LEN];
    uint8_t engine;
    uint8_t par[NTP_SOUND];
    uint8_t o2fine;                     /* knit's osc 2 fine (TP_O2FINE, past par[]: presets format 9) */
    uint8_t o2wave, o2shape;            /* and its wave and shape (TP_O2WAVE, TP_O2SHAPE: presets format 12) */
    uint8_t ksync, ksweep, kcross, ksub;   /* and its Mod page (TP_KSYNC .. TP_KSUB: presets format 13) */
    uint8_t rops, rratio, rdepth, rfb;  /* rayon's Ops page (TP_ROPS .. TP_RFB: presets format 14) */
    uint8_t kanalog;                    /* knit's analog (TP_KANALOG: presets format 15) */
    uint8_t itype, i1, i2, i3;          /* slot 2, was the insert (TP_ITYPE, TP_I1..I3: presets format 16) */
    uint8_t hpf;                        /* the low cut (TP_HPF: presets format 16 too, before any release) */
    uint8_t s1k3, s1x[4], s2mix, s2x[4];   /* the slots' third knob, mix and extras (TP_S1K3 .. TP_S2X4: presets
                                         * format 17) */
    uint8_t me[14];                     /* the mod envelopes (TP_ME0 ..: presets format 20) */
} user_preset_t;

extern settings_t proj;                 /* the project's settings (RAM) */
extern uint8_t proj_par[NALLTRK][NTP];  /* the tracks' par[] as one contiguous array: what the synth and the
                                         * sequencer read (engine_init gets it); engine_set / engine_set_all
                                         * keep it in step with proj.trk[].par (the UI writes those) */
extern patterns_t pats;                 /* its patterns, lanes, scenes, song (pool) */
extern char user_name[NUSER_PRESETS][NAME_LEN];   /* the user presets' names ("" none), in RAM */
extern uint8_t user_engine[NUSER_PRESETS];        /* and their engines */
int user_preset_get(int k, user_preset_t *u);     /* preset k from the flash: 0, or -1 (none) */
int user_preset_set(int k, const user_preset_t *u);   /* preset k saved: 0, or the store's error */
uint32_t preset_len(uint32_t fmt);       /* a user preset's bytes in presets format fmt */
int user_preset_from(user_preset_t *u, const uint8_t *src, uint32_t fmt);   /* as saved in fmt: one now (0), or -1 */
int user_preset_put(int k, const uint8_t *src, uint32_t fmt, uint32_t len);   /* USER_PUT: into slot k, saved: 0 or rc */
/* the user kits (a kit track's SELECT list: SAVE KIT, KIT): a kit is its name, the track's sound (par[0..NTP_SOUND):
 * the kit's envelope, bus filter, sends, LFO, slot 1, volume), its keys (par[TP_DRUM0..TP_O2FINE)) and slot 2 with
 * slot 1's third knob (KIT_SLOT: presets format 17; the slots' extras not kept, the presets object is full: their
 * effects' defaults); not the mix, the players or MIDI OUT. They live in the presets object after the user presets
 * (PRESETS_FORMAT 9), in flash only: RAM keeps their names */
#define NUSER_KITS 8                     /* (formats 8..10 held four: presets_load) */
#define KIT_KEYS (TP_O2FINE - TP_DRUM0)          /* (the keys and their knobs 5..8: not knit's osc 2 fine after them) */
#define KIT_NSLOT 6                              /* (TP_ITYPE .. TP_I3, TP_S1K3, TP_S2MIX: ui.c kit_pack) */
#define KIT_LEN16 (NAME_LEN + NTP_SOUND + KIT_KEYS)   /* (presets formats 8..16: without them) */
#define KIT_LEN17 (KIT_LEN16 + KIT_NSLOT)        /* (presets formats 17..20: without the drums' filter envelopes) */
#define KIT_LEN (KIT_LEN17 + DL_NSOUND * DFE_N)
extern char user_kit_name[NUSER_KITS][NAME_LEN];   /* "" = an empty slot */
int kit_put(int k, const uint8_t *src, uint32_t fmt, uint32_t len);   /* KIT_PUT: into user kit k, saved: 0 or rc */
int kit_load(int slot, uint8_t *img);  /* img: KIT_LEN bytes; 0 = the slot holds a kit, 1 = one saved before presets
                                        * format 10 (its keys past the sample model: a development build's, keys_fix) */
int kit_save(int slot, const uint8_t *img);   /* 0 = saved (the user presets with it, as they are) */
int project_away(int slot);              /* the card build: a project only on the card, the card out (lproj.c) */
extern uint8_t proj_slot;               /* the slot loaded */

void project_defaults(void);
int project_master_def(int m);              /* a master value's default (fx.h MS_*: a new project's) */
void project_device_get(void);         /* the FM-1's own settings (Setup's, the theme) noted, and put back */
void project_device_put(void);         /* into proj: a project loaded keeps them */
void project_random_sounds(uint32_t seed);   /* T2-T8: a random preset each of a part (bass, poly, pad, lead, keys, fx, pluck) */
int project_mem_pct(void);              /* how full the patterns' room in flash is, % (the last save or load) */
int project_load(int slot);             /* 0 = loaded; else defaults are in place */
int project_save(int slot);             /* 0 = saved and verified; -1 = full / failed */
void project_apply(void);               /* every value to the engine (boot, load) */
int project_exists(int slot);
int project_slot_info(int slot, uint16_t *tempo_x10, uint8_t *scenes);   /* a slot's tempo and scenes (as saved):
                                                                           * 1, or 0 for an empty slot */
int project_delete(int slot);           /* the slot emptied, on the card too: 0; -1: it is still there */
int project_last_slot(void);            /* the slot saved or loaded last (0 when none holds a project) */
int project_touch(int slot);            /* the loaded slot the last: its settings saved again, its count the next */
int presets_load(void);
int presets_save(void);
int project_store_err(void);            /* why the last save failed ("flash error N"): project.c store_err */

void ui_init(void);
void ui_frame(void);
void ui_input_only(void);
uint32_t ui_input_ms(void);                      /* (plat_ms) when a key or button last changed */
void ui_redraw(void);
int ui_dirty(void);
int ui_asking(void);                             /* a question is up (the host's expect ask) */
void ui_say(const char *a, const char *b);
