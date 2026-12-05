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
       CS_ADP };                         /* IMA ADPCM in LOOM-8's packed file (card.c): fps frames a sector, each sector
                                          * starting its own decoder state */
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
    uint16_t fps;                        /* CS_ADP: frames a sector (1016 mono, 504 stereo); else 0 */
    cs_run_t run[CS_RUNS];
} cs_src_t;

typedef struct {
    /* the voice's (set by cs_start; the pump reads them) */
    const cs_src_t *volatile src;        /* 0: idle */
    const int16_t *head;                 /* the file's first head_n frames (ch interleaved) */
    uint32_t head_n;
    uint32_t end;                        /* the way's end (no loop) */
    uint32_t ls, le;                     /* the loop it goes round (le CS_NO_LOOP: none) */
    uint8_t ch;
    /* the ring */
    int16_t *ring;                       /* cap frames of ch int16 each (cap a power of two) */
    uint32_t cap;
    volatile uint32_t base;              /* the way's first frame the ring was to hold, this start */
    volatile uint32_t hi;                /* the ring holds the way's frames [max(base, hi - cap), hi) */
    volatile uint32_t rd;                /* the first frame the voice still needs */
    volatile uint32_t gen;               /* moves at each start and stop */
    volatile float fps;                  /* the way's frames a second the voice reads now (the pump's urgency) */
    volatile uint32_t dry;               /* frames the voice wanted that were not there (silence), since the start */
    /* the pump's own (the main loop's): the start it fills for, the frame it fills next, a frame's first bytes it has
     * (a frame that straddles two reads) */
    uint32_t p_gen, p_at;
    uint8_t p_carry[8], p_nc;
} cs_stream_t;

/* a card sample's entry in the flash cache (cstore.c): sector-aligned, its start (head_n frames of ch int16) at
 * CS_ENT_HEAD. Committed by its magic, written last; dead when `dead` is 0 */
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

/* frame L of the way: the file's frame */
static inline uint32_t cs_file_frame(const cs_stream_t *st, uint32_t L)
{
    if (st->le == CS_NO_LOOP || L < st->le)
        return L;
    return st->ls + (L - st->ls) % (st->le - st->ls);
}
/* the way's end (UINT32_MAX: it loops for ever) */
static inline uint32_t cs_way_end(const cs_stream_t *st) { return st->le == CS_NO_LOOP ? st->end : 0xFFFFFFFFu; }

/* (the audio render) the stream plays src from the file's frame `at`, to `end` (clipped to the file), or round
 * [ls, le) when le > ls (CS_NO_LOOP: no loop); head: the file's first head_n frames. A ring (st->ring, st->cap) may be
 * there or not (cap 0: the head alone, the rest dry) */
void cs_start(cs_stream_t *st, const cs_src_t *src, const int16_t *head, uint32_t head_n, uint32_t at, uint32_t end,
              uint32_t ls, uint32_t le);
void cs_stop(cs_stream_t *st);
/* up to m frames from the way's frame *pos + *fr, inc frames a frame (inc > 0), linearly interpolated, into l and r
 * (a mono sample: the same into both; r 0: l alone, a stereo sample's two channels summed at half). Returns the frames
 * written: fewer than m at the way's end. Silence where a frame is not there yet (st->dry). peek: reads without
 * telling the pump it moved on (a second read position, ahead of the voice's: a loop's crossfade) */
int cs_play(cs_stream_t *st, uint32_t *pos, float *fr, float inc, float *l, float *r, int m, int peek);
