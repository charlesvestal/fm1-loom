/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 card streams: samples played from the SD card (the card build, FM1B_SD), any WAV the card holds: 8, 16, 24 or
 * 32-bit PCM or 32-bit float, mono or stereo, any rate (docs/card/STREAMING.md).
 *
 * A sample on the card (cs_src_t) is a file the main loop opened (card.c cs_open): its format, where its frames start,
 * its own loop, and the card's sectors that hold it (a run per fragment, from FatFs's fast seek: a stream never reads
 * the FAT). It holds no pointer, so it can be kept in flash (cstore.c, beside the sample's start).
 *
 * The sample's start (its head: the first frames as int16) is kept where the audio can read it at any time (flash on
 * the FM-1). A note starts at once from it; the card has the head's length to deliver what follows.
 *
 * A stream (cs_stream_t) is a voice's way through a sample: from the frame `at`, to `end`, or round the loop [ls, le)
 * for ever, all in the file's frames; the way's frame L is the file's cs_file_frame(st, L) (a loop's second pass is
 * frames le, le + 1 ... of the way, the file's ls, ls + 1 ...), so the ring simply runs on. Its ring of int16 frames
 * (the sample's channels, interleaved) is filled by the main loop (card.c cs_pump) ahead of where the voice reads.
 * The voice reads forward only (a reverse play is not streamed).
 *
 * Threads: cs_start, cs_stop and cs_play in the audio render (cs_play on either core: a render never runs while the
 * main loop does, cuts.c); cs_pump in the main loop. The ring's frames [base, hi) are the pump's, published by hi
 * under plat_lock (so a restart, which moves gen, never meets a half-published fill); the voice publishes rd, the
 * first frame it still needs, and the pump never writes past rd + cap. A frame the voice wants that is neither in the
 * head nor in the ring yet plays as silence and is counted (dry). */
#pragma once
#include <stdint.h>

enum { CS_U8 = 1, CS_S16, CS_S24, CS_S32, CS_F32,      /* a file's frames */
       CS_DD4 };                         /* DDPCM 4-bit in LOOM-8's packed file (card.c, cs_dd4_lut): fps frames a
                                          * sector, in blocks of 32 that each decode alone */
#ifndef CS_SR
#define CS_SR 44100.0f                   /* the voices' output rate (synth.h SY_SR): their frames a second */
#endif
#define CS_RUNS 12                       /* fragments a streamed file may have (more: CS_E_FRAG) */
#define CS_NO_LOOP 0u

typedef struct {
    uint32_t fsec;                       /* the file's sector this run starts at (from the file's start) */
    uint32_t lba;                        /* the card's sector it is */
    uint32_t n;                          /* sectors */
} cs_run_t;

typedef struct {
    uint32_t frames;                     /* in the file */
    uint32_t data;                       /* the first frame's byte in the file */
    uint32_t rate;                       /* Hz */
    uint32_t ls, le;                     /* its own loop, file frames [ls, le) (le CS_NO_LOOP: none): a WAV's smpl chunk */
    uint8_t ch;                          /* 1 or 2: the ring's and the head's channels too */
    uint8_t fmt;                         /* CS_U8 .. CS_F32 */
    uint8_t bpf;                         /* bytes a frame in the file */
    uint8_t nrun;
    uint16_t fps;                        /* CS_DD4: frames a sector (1016 mono, 504 stereo); else 0 */
    cs_run_t run[CS_RUNS];
} cs_src_t;

typedef struct {
    /* the voice's (set by cs_start; the pump reads them) */
    const cs_src_t *volatile src;        /* 0: idle */
    const int16_t *head;                 /* the file's frames h0 .. h0 + head_n - 1, as cs_head_bytes keeps them */
    uint32_t h0, head_n;
    uint32_t end;                        /* the way's end (no loop) */
    uint32_t ls, le;                     /* the loop it goes round (le CS_NO_LOOP: none) */
    uint8_t ch;
    uint8_t rdv;                         /* 1: the voice moves rd itself (tulle: its grains' earliest frame), cs_win doesn't */
    uint8_t hpk;                         /* 1: the head packed (cs_pk_bytes: DD4 blocks from h0 on): a slice start kept
                                          * (cstore.c), read through the DD4 blocks; the ring as the file's (int16, or
                                          * DD4 tiles) */
    /* the ring */
    int16_t *ring;                       /* cap frames of ch int16 each (cap a power of two) */
    uint32_t cap;
    volatile uint32_t base;              /* the way's first frame the ring was to hold, this start */
    volatile uint32_t hi;                /* the ring holds the way's frames [max(base, hi - cap), hi) */
    volatile uint32_t rd;                /* the first frame the voice still needs */
    volatile uint32_t gen;               /* moves at each start and stop */
    volatile float fps;                  /* the way's frames a second the voice reads now (the pump's urgency) */
    volatile uint32_t dry;               /* frames the voice wanted that were not there (silence), since the start */
    volatile uint32_t wq;                /* CS_DD4: the ring's tiles written since the start (the pump's) */
    /* the pump's own (the main loop's): the start it fills for, the frame it fills next, a frame's first bytes it has
     * (a frame that straddles two reads) */
    uint32_t p_gen, p_at;
    uint8_t p_carry[8], p_nc;
} cs_stream_t;

/* a card sample's entry in the flash cache (cstore.c): sector-aligned, its start (head_n frames of ch int16) at
 * CS_ENT_HEAD. Committed by its magic, written last; dead when `dead` is 0 */
/* a card sample's slice starts in the flash cache (cstore.c): short copies of the file from frames where slices start,
 * as cs_head_bytes keeps them, each from its frame f0 (CS_DD4: a multiple of fps), nf frames, at byte off of the entry.
 * For the slot's entry of sequence hseq only. Sector-aligned, committed by its magic, written last; dead when `dead` is
 * 0. Its data from CS_ENT_HEAD */
#define CS_NCH 48
typedef struct { uint32_t f0; uint16_t nf, off; } cs_chunk_t;   /* (off in 4-byte units) */
typedef struct {
    uint32_t magic;
    uint32_t dead;
    uint32_t seq;
    uint8_t slot, nsec, n, rsv;
    uint32_t hseq;
    cs_chunk_t c[CS_NCH];
} cs_chunks_t;
#define CS_PATH 256
#define CS_ENT_HEAD 512u
typedef struct {
    uint32_t magic;
    uint32_t dead;                       /* 0xFFFFFFFF live, 0 dead */
    uint32_t seq;                        /* the later of two for one slot wins */
    uint8_t slot, nsec, root, rsv;       /* its user slot, its sectors, the note that plays it at its rate */
    uint32_t fsize, fdate;               /* the file it was made from: its size, its date and time (FatFs's) */
    uint32_t head_n;
    cs_src_t src;
    char name[12];
    char path[CS_PATH];                  /* from the card's root, 0-terminated */
} cs_ent_t;
static inline const int16_t *cs_ent_head(const cs_ent_t *e) { return (const int16_t *)(const void *)((const uint8_t *)e + CS_ENT_HEAD); }
/* a card sample's copies at half (0) and a quarter (1) of its rate in the flash cache (cstore.c; docs/card/MIPS.md):
 * each one's file on the card (src) and its start, head_n frames of ch int16 at byte off of the entry, so a note played
 * an octave or two up starts at once from it. For the slot's entry of sequence hseq only. Sector-aligned, committed by
 * its magic, written last; dead when dead is 0 */
typedef struct {
    uint32_t magic;
    uint32_t dead;
    uint32_t seq;
    uint8_t slot, nsec, n, rsv;
    uint32_t hseq;
    uint32_t head_n[2], off[2];
    cs_src_t src[2];
} cs_mips_t;
static inline const int16_t *cs_mips_head(const cs_mips_t *m, int i) { return (const int16_t *)(const void *)((const uint8_t *)m + m->off[i]); }
/* the source's outline kept with the copies (card.h CS_OL_N columns, lowest and highest each), after the quarter
 * copy's start; 0: none (rsv bit 0) */
static inline const int8_t *cs_mips_outline(const cs_mips_t *m)
{
    return m->rsv & 1u ? (const int8_t *)(const void *)((const uint8_t *)m + ((m->off[1] + m->head_n[1] * 2u * m->src[1].ch + 3u) & ~3u)) : 0;
}

/* frame L of the way: the file's frame */
/* DDPCM 4-bit (DD4A, Marcus Geelnard's libsac, zlib licence): a block of 32 samples of one channel is 18 bytes, its
 * first sample (int16, little-endian: its low 3 bits the map's top 3), then a byte (bits 7..5 the map's low 3, bit 4 the
 * predictor: 0 the last sample, 1 twice it less the one before; bits 3..0 the second sample's code), then 15 bytes of
 * two codes each, high nibble first. A sample: the prediction plus cs_dd4_lut[map][code], clamped. A sector holds 14
 * stereo block pairs (448 frames, L then R) or 28 mono blocks (896) */
extern const int16_t cs_dd4_lut[64][16];
#define CS_DD4_FPS(ch) ((ch) == 1 ? 896u : 448u)

/* A CS_DD4 stream's ring holds the DD4 as the card has it: cap tiles of one sector each, then a sector that says
 * where each tile's frames go (written by the pump with the tile) and keeps the voice's decoder (the render's: valid
 * for the start cgen). Tile q (from 0 at the start) sits at q % cap; its n frames are the way's L0 .. L0 + n - 1, the
 * sector's frames skip .. skip + n - 1. The pump writes a tile only once the voice is past the one it replaces. The
 * ring 4 times as long as its frames would be as int16, and every sector read whole */
#define CS_TILES 31
typedef struct {                         /* a DD4 block decoded (from the ring's tiles or the head) */
    uint32_t gen;                        /* the start it is for */
    uint32_t L0;                         /* the way's frames L0 .. L0 + n - 1 are blk[(off ..) * 2] */
    uint16_t n, off;
    int16_t blk[64];                     /* both channels (a mono one twice) */
} cs_blk_t;
typedef struct {
    uint32_t L0[CS_TILES];
    uint16_t skip[CS_TILES], n[CS_TILES];
    cs_blk_t b;                          /* the voice's block */
    uint32_t steps;                      /* (the test's: frames decoded) */
    uint32_t sec0;                       /* the file's sector tile 0 holds (no loop: tile q holds sector sec0 + q) */
} cs_tiles_t;
_Static_assert(sizeof(cs_tiles_t) <= 512, "cs_tiles_t: one sector");
static inline cs_tiles_t *cs_tiles(const cs_stream_t *st)
{
    return (cs_tiles_t *)(void *)((uint8_t *)st->ring + st->cap * 512u);
}
/* a ring of bytes for src: its cap (frames, a power of two; CS_DD4: tiles) */
static inline uint32_t cs_cap_of(const cs_src_t *src, uint32_t bytes)
{
    if (src->fmt == CS_DD4) {
        const uint32_t t = bytes / 512u - 1u;
        return t > CS_TILES ? CS_TILES : t;
    }
    return bytes / 2u / src->ch;
}

/* a head of n frames as it is kept: a DD4 sample's as its sectors (n a multiple of fps, or the file's end), any other's
 * as int16 frames */
static inline uint32_t cs_head_bytes(const cs_src_t *s, uint32_t n)
{
    return s->fmt == CS_DD4 ? (n + s->fps - 1u) / s->fps * 512u : n * 2u * s->ch;
}
/* frames [0, n) of a ch-channel sound packed as DD4 sectors of CS_DD4_FPS(ch) frames, the last cut to the blocks it
 * holds: its bytes (a slice start kept, cstore.c) */
static inline uint32_t cs_pk_bytes(int ch, uint32_t n)
{
    const uint32_t fps = CS_DD4_FPS(ch);
    return n / fps * 512u + (n % fps + 31u) / 32u * (uint32_t)ch * 18u;
}
/* (the audio render) frames [w, w + 33) of a head of head_n frames as one channel (a stereo one's two at half), 0 past
 * it: a sample engine's window (dsp/sample.c smp_fill) */
void cs_head_win(const cs_src_t *s, const int16_t *head, uint32_t head_n, uint32_t w, int16_t *o);

static inline uint32_t cs_file_frame(const cs_stream_t *st, uint32_t L)
{
    if (st->le == CS_NO_LOOP || L < st->le)
        return L;
    return st->ls + (L - st->ls) % (st->le - st->ls);
}
/* the way's end (UINT32_MAX: it loops for ever) */
static inline uint32_t cs_way_end(const cs_stream_t *st) { return st->le == CS_NO_LOOP ? st->end : 0xFFFFFFFFu; }

/* (the audio render) the stream plays src from the file's frame `at`, to `end` (clipped to the file), or round
 * [ls, le) when le > ls (CS_NO_LOOP: no loop); head: the file's frames h0 .. h0 + head_n - 1 kept in flash (its start,
 * h0 0, or a slice's start: CS_DD4 h0 a multiple of fps). A ring (st->ring, st->cap) may be there or not (cap 0: the
 * head alone, the rest dry) */
void cs_start(cs_stream_t *st, const cs_src_t *src, const int16_t *head, uint32_t h0, uint32_t head_n, uint32_t at,
              uint32_t end, uint32_t ls, uint32_t le);
/* (the audio render) the file's frames [w, w + 33) as one channel (a stereo one's two at half) from a stream with no
 * loop, its head or its ring: 0 where not there (counted dry from its start on). The voice needs nothing before w now
 * (rd). A sample engine's window (sample.c smp_fill: slices streamed) */
void cs_win(cs_stream_t *st, uint32_t w, int16_t *o);
void cs_stop(cs_stream_t *st);
/* up to m frames from the way's frame *pos + *fr, inc frames a frame (inc > 0), linearly interpolated, into l and r
 * (a mono sample: the same into both; r 0: l alone, a stereo sample's two channels summed at half). Returns the frames
 * written: fewer than m at the way's end. Silence where a frame is not there yet (st->dry). peek: reads without
 * telling the pump it moved on (a second read position, ahead of the voice's: a loop's crossfade) */
extern uint32_t cs_dry_start, cs_dry_kit, cs_dry_kit_start;  /* (measurements) cs_play's dry frames (the sample engine)
                                             * in the first 200 ms of the file past a start; cs_win's (the slice
                                             * engine, the kit: smp_play's windows), and those in its first 200 ms */
int cs_play(cs_stream_t *st, uint32_t *pos, float *fr, float inc, float *l, float *r, int m, int peek);
