/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 card streams, the main loop's side (dsp/cstream.h has the whole picture): a WAV on the card opened as a
 * cs_src_t, its head read, and the rings filled from the card (cs_pump), between the screen's transfers. */
#pragma once
#include <stdint.h>
#include "dsp/cstream.h"

enum { CS_E_IO = -1,                     /* the card or the file system failed */
       CS_E_FMT = -2,                    /* not a WAV (RIFF ... WAVE), or its chunks don't hold together */
       CS_E_CODEC = -3,                  /* a WAV this doesn't play (ADPCM, A-law, 12-bit ...) */
       CS_E_CH = -4,                     /* more than two channels */
       CS_E_FRAG = -5,                   /* in more than CS_RUNS pieces on the card */
       CS_E_EMPTY = -6,                  /* no frames */
       CS_E_PACK = -7 };                 /* the packed copy could not be written (the card full or read-only) */
#ifndef CS_BOUNCE
#define CS_BOUNCE 4                      /* sectors the pump reads at once at most (its buffer: 512 B each) */
#endif
#ifndef CS_URGENT_MS
#define CS_RUN_MIN 16                    /* sectors a stream waits to have room for before its next read */
#define CS_URGENT_MS 30.0f               /* a stream with less than this left is read for in any size */
#endif

/* a WAV's header through rd (n bytes at offset off into buf: 0, or < 0), the file size bytes: fills s's format, data,
 * frames, rate and loop (the first of a smpl chunk's). 0 or CS_E_* */
typedef int (*cs_rd_fn)(void *ctx, uint32_t off, void *buf, uint32_t n);
int cs_wav_parse(cs_rd_fn rd, void *ctx, uint32_t size, cs_src_t *s);
/* frame bytes b of format fmt and ch channels as int16 o[0..ch-1] */
void cs_conv(const uint8_t *b, int fmt, int ch, int16_t *o);

/* (FatFs mounted: plat_sd_start) the file at path as s: its header and its sectors. With keep, the file is left
 * open there (for cs_read; the caller closes it), else closed. 0 or CS_E_* (keep then closed) */
#include "fatfs/ff.h"
int cs_open(const char *path, cs_src_t *s, FIL *keep);
/* n of the file's frames from f0, as int16 (ch each), into out: 0 or CS_E_IO */
int cs_read(FIL *f, const cs_src_t *s, uint32_t f0, uint32_t n, int16_t *out);

/* a head kept in flash (cstream.h cs_head_bytes): the frames `bytes` of it hold (the file's at most), and its bytes
 * [off, off + n) read into out (DD4: the file's sectors as they are, so off and n whole sectors; else int16 frames,
 * so whole frames). 0 or CS_E_IO */
/* frames x[0..n) (ch interleaved; n <= CS_DD4_FPS(ch), the rest silence) as one DD4 sector o (512 bytes) */
void cs_dd_put(const int16_t *x, uint32_t n, int ch, uint8_t *o);
/* frames [f0, f0 + n) of the file (n <= CS_DD4_FPS(ch), f0 a multiple of 32) as one packed sector sec (cs_pk_bytes's
 * layout): a DD4 file's blocks copied as they are, any other's frames encoded; work: 2048 bytes. 0 or CS_E_IO */
int cs_pk_sector(FIL *f, const cs_src_t *s, uint32_t f0, uint32_t n, uint8_t *work, uint8_t *sec);
uint32_t cs_head_frames(const cs_src_t *s, uint32_t bytes);
int cs_head_get(FIL *f, const cs_src_t *s, uint32_t off, uint32_t n, void *out);

/* fill the rings: the most urgent stream first (the least time to its ring's end at the speed it plays), up to
 * max_sec sectors read in all. The sectors read, or CS_E_IO (a stream's read failed: it runs dry, the others go on
 * at the next call) */
int cs_pump(cs_stream_t *const *st, int n, uint32_t max_sec);
/* LOOM-8's own copy of a sample on the card (a packed file, "L8S1"): its first sector a header, its frames from the
 * second, 16-bit (L8S_PCM) or DDPCM 4-bit (L8S_DD4: cstream.h, blocks of 32 that each decode alone), so
 * any sector decodes alone. cs_open reads it as it reads a WAV. cs_pack writes one from the file at src (any WAV
 * cs_open plays) to dst, made contiguous; work: 2560 bytes, 4-aligned. 0 or CS_E_* (dst removed) */
enum { L8S_PCM = 1, L8S_DD4 = 3 };   /* (2 was IMA ADPCM, before 2026-12-05: such copies made again) */
int cs_pack(const char *src, const char *dst, int codec, uint8_t *work);
/* the same a step at a time (the card build's background copies: cstore.c csm_tick): begun (dst opened, its header
 * written: 0 or CS_E_*), then a step from the main loop: sectors until ticks (plat_cycles) have passed, one at least
 * (src opened again each step; work as cs_pack's, nothing kept in it between steps): 1 more to do, 0 all written and dst closed, or CS_E_* (dst closed, the
 * caller's to remove). Aborted: dst closed (the caller's to remove) */
int cs_pack_begin(const char *src, const char *dst, int codec, uint8_t *work);
int cs_pack_step(const char *src, int codec, uint8_t *work, uint32_t ticks);
void cs_pack_abort(void);
/* a file's copies at half and a quarter of its rate (docs/card/MIPS.md), filtered, 16-bit, as L8S_PCM files at dh and
 * dq: begun (0 or CS_E_*), then a step at a time from the main loop (work: 3840 bytes, io_buf; nothing kept in it
 * between steps): 1 more to do, 0 both made, or CS_E_* (both removed). Aborted: both removed. One at a time; the card's
 * bus taken by each step, so no step while a card sample sounds. L8S_HALF, L8S_QUARTER: their codecs in the packed
 * name's hash only (6, 7 since the outline: copies made before, 4 and 5, are made again). The half copy's header also
 * holds the source's outline for the sample pictures: CS_OL_N columns, each its lowest and highest (int8, the frames'
 * top bytes over every channel), from byte CS_OL_AT */
enum { L8S_HALF = 6, L8S_QUARTER = 7 };
#define CS_OL_N 240
#define CS_OL_AT 32
int cs_mip_begin(const char *src, const char *dh, const char *dq);
int cs_mip_step(uint8_t *work);
void cs_mip_abort(void);

/* the least time, in seconds, before a stream with a ring runs out of what its head and ring hold for it (1e9: none
 * plays): the main loop puts the screen off while it is short (app.c app_frame: the card first) */
float cs_lead(cs_stream_t *const *st, int n, float lead);   /* < 0: a stream short of lead */

/* what the card did, for measuring on the FM-1 (samples.c SMP_CSTAT; tools/card_stat.py): reads and sectors, the
 * reads' time in plat_cycles (sum, slowest), the main loop's longest pass between pumps while a stream played, the
 * frames the voices found missing (dry), the sectors a read also gave other streams (shared), and the longest screen
 * frame and input-only pass while a stream played (plat_cycles) */
typedef struct { uint32_t reads, secs, rd_sum, rd_worst, gap_worst, dry, pumps, shared, frame_worst, input_worst; } cs_stat_t;
extern cs_stat_t cs_stat;
