/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's card streams (app/card.c, app/dsp/cstream.c) on a FAT volume in memory (base/lib/fatfs), with a model of
 * the FM-1's time: the card's speed and its cost a read, the audio interrupt every 256 frames (which runs inside a
 * read, as on the device: it sees a fill only once the read is done), and the main loop's other work between pumps
 * (the screen, a save). tests/host/cstream_test.sh.
 *   cstream_test          the checks: every WAV format played back exactly, loops, pitch, fragments, a restart in
 *                         the middle of a fill; a few timing cases that must play with no dry frame
 *   cstream_test sweep    the table of dry frames by card speed, voices, ring and head (for the design: no checks) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "fatfs/ff.h"
#include "fatfs/diskio.h"
#include "card.h"

/* ---- the card: a volume in memory, and the time ---- */
#define SECTORS (131072u)                      /* 64 MiB: FAT32 with 512-byte clusters */
static uint8_t *disk;
static uint64_t now_us;                        /* the model's time */
static struct { uint32_t bps, cmd_us; } card = {1350000u, 300u};
static uint64_t card_busy_us;
static void advance(uint64_t us);

DSTATUS disk_status(BYTE pdrv) { return pdrv ? STA_NOINIT : 0; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }
DRESULT disk_read(BYTE pdrv, BYTE *buf, LBA_t sector, UINT n)
{
    if (pdrv || sector + n > SECTORS)
        return RES_PARERR;
    memcpy(buf, disk + (size_t)sector * 512u, n * 512u);
    return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buf, LBA_t sector, UINT n)
{
    if (pdrv || sector + n > SECTORS)
        return RES_PARERR;
    memcpy(disk + (size_t)sector * 512u, buf, n * 512u);
    return RES_OK;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buf)
{
    if (pdrv)
        return RES_PARERR;
    if (cmd == GET_SECTOR_COUNT)
        *(LBA_t *)buf = SECTORS;
    else if (cmd == GET_SECTOR_SIZE)
        *(WORD *)buf = 512;
    else if (cmd == GET_BLOCK_SIZE)
        *(DWORD *)buf = 1;
    return RES_OK;
}
#include "fatfs/ff.c"
#include "fatfs/ffunicode.c"

/* the plat_* card.c calls: the pump's reads take the card's time, and the audio runs meanwhile */
static int read_fail_at = -1, reads;
uint32_t plat_lock(void) { return 0; }
void plat_unlock(uint32_t f) { (void)f; }
int plat_sd_read(uint32_t lba, void *buf, uint32_t n)
{
    if (reads++ == read_fail_at)
        return -4;
    if (lba + n > SECTORS)
        return -8;
    const uint64_t us = card.cmd_us + (uint64_t)n * 512u * 1000000u / card.bps;
    card_busy_us += us;
    advance(us);                               /* (the interrupt runs inside the read: it sees the old ring) */
    memcpy(buf, disk + (size_t)lba * 512u, n * 512u);
    return 0;
}
uint32_t plat_cycles(void) { return (uint32_t)(now_us * 24u); }
#if FM1B_SD_AHEAD
/* fm1-base's read stream with read ahead: after the command, the card's blocks come in at its speed while the main
 * loop does other work, FM1B_SD_AHEAD of them at most waiting to be taken */
#include "plat.h"
static uint32_t rs_lba, rs_left, rs_q;
static uint64_t rs_t;                          /* the time the blocks counted in rs_q reach */
static int rs_open;
static int rs_instant;                         /* (checks that play without the model's time: every block there) */
int plat_sd_read_open(uint32_t sector, uint32_t n)
{
    if (sector + n > SECTORS)
        return -8;
    rs_lba = sector;
    rs_left = n;
    rs_q = 0;
    rs_t = now_us + card.cmd_us;
    rs_open = 1;
    return 0;
}
int plat_sd_read_next(void *buf, uint32_t wait_us)
{
    (void)wait_us;
    if (!rs_open || !rs_left)
        return -1;
    const uint64_t block_us = 512u * 1000000u / card.bps;
    if (rs_instant && !rs_q) {
        rs_q = 1;
        rs_t = now_us;
    }
    while (rs_q < FM1B_SD_AHEAD && rs_q < rs_left && rs_t + block_us <= now_us) {
        rs_t += block_us;
        rs_q++;
        card_busy_us += block_us;
    }
    if (rs_q == FM1B_SD_AHEAD && rs_t < now_us)
        rs_t = now_us;                         /* (full: the card waited) */
    if (!rs_q)
        return SD_E_BUSY;
    if (reads++ == read_fail_at)
        return -4;
    rs_q--;
    rs_left--;
    advance(20);                               /* (a block copied out and its CRC checked) */
    memcpy(buf, disk + (size_t)rs_lba++ * 512u, 512u);
    return 0;
}
int plat_sd_close(void)
{
    rs_open = 0;
    return 0;
}
#endif
#include "../../app/card.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- the voices: the audio interrupt's side, every 256 frames at 44.1 kHz ---- */
#define BLOCK 256u
#define NV 12
typedef struct {
    cs_stream_t st;
    uint32_t pos;
    float fr, inc;
    int on;
    uint32_t every_ms, next_ms, at;            /* retriggered every every_ms (0: never), at the way's frame `at` */
    const cs_src_t *src;
    const int16_t *head;
    uint32_t head_n;
    const int16_t *ref;                        /* to check: the file's frames as int16 (0: not checked) */
    uint32_t checked, wrong, silent;           /* silent: silence where the file has a frame (dry, by design) */
    uint32_t dry_all;                          /* dry frames over every start */
    uint32_t hchecked;                         /* frames from a packed start (hpk), near the file's, not exact: */
    double hse, hsx;                           /* their error's energy and the file's */
} voice_t;
static voice_t vo[NV];
static int nvo;
static uint64_t next_block_us, blocks;
static uint32_t total_frames;

static void render_block(void)
{
    float l[BLOCK], r[BLOCK];
    const uint32_t ms = (uint32_t)(blocks * BLOCK * 1000u / 44100u);
    for (int i = 0; i < nvo; i++) {
        voice_t *v = &vo[i];
        if (v->every_ms && ms >= v->next_ms) {
            v->dry_all += v->st.dry;
            cs_start(&v->st, v->src, v->head, 0u, v->head_n, v->at, v->src->frames, v->src->ls, v->src->le);
            v->pos = v->at;
            v->fr = 0.0f;
            v->on = 1;
            v->next_ms += v->every_ms;
        }
        if (!v->on)
            continue;
        const uint32_t p0 = v->pos;
        const int k = cs_play(&v->st, &v->pos, &v->fr, v->inc, l, r, (int)BLOCK, 0);
        total_frames += (uint32_t)k;
        if (v->ref && v->inc == 1.0f)
            for (int j = 0; j < k; j++) {
                const uint32_t f = cs_file_frame(&v->st, p0 + (uint32_t)j) * v->src->ch;
                const int a = (int)lrintf(l[j] * 32768.0f), b = (int)lrintf(r[j] * 32768.0f);
                const int ea = v->ref[f], eb = v->src->ch == 2 ? v->ref[f + 1] : ea;
                if (v->st.hpk && f / v->src->ch - v->st.h0 < v->st.head_n) {
                    v->hchecked++;
                    v->hse += (double)(a - ea) * (a - ea) + (double)(b - eb) * (b - eb);
                    v->hsx += (double)ea * ea + (double)eb * eb;
                    continue;
                }
                v->checked++;
                if (a == 0 && b == 0 && (ea || eb))
                    v->silent++;
                else if (a != ea || b != eb)
                    v->wrong++;
            }
        if (k < (int)BLOCK)
            v->on = 0;
    }
    blocks++;
}
static void advance(uint64_t us)
{
    const uint64_t end = now_us + us;
    while (next_block_us <= end) {
        now_us = next_block_us;
        render_block();
        next_block_us = (blocks + 1u) * BLOCK * 1000000u / 44100u;
    }
    now_us = end;
}
static void model_reset(void)
{
    now_us = card_busy_us = blocks = 0;
    next_block_us = BLOCK * 1000000u / 44100u;
    total_frames = 0;
    nvo = 0;
    reads = 0;
    read_fail_at = -1;
#if FM1B_SD_AHEAD
    rs_open = rs_instant = 0;
    cs_run.st = 0;
#endif
}

/* ---- WAV files ---- */
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

/* a WAV of n frames: fmt, ch, rate; ref gets each frame as cs_conv should give it. A JUNK chunk of junk bytes
 * before fmt (the data then starts anywhere in a sector), a smpl loop [ls, le) when le */
static uint8_t *make_wav(int fmt, int ch, uint32_t rate, uint32_t n, uint32_t junk, uint32_t ls, uint32_t le,
                         int16_t *ref, uint32_t *size, int extensible)
{
    const int bits = fmt == CS_U8 ? 8 : fmt == CS_S16 ? 16 : fmt == CS_S24 ? 24 : 32;
    const uint32_t bpf = (uint32_t)(ch * bits / 8), flen = extensible ? 40u : 16u;
    const uint32_t dlen = n * bpf, smpl = le ? 8u + 60u : 0u;
    const uint32_t sz = 12u + (junk ? 8u + junk + (junk & 1u) : 0u) + 8u + flen + 8u + dlen + (dlen & 1u) + smpl;
    uint8_t *w = calloc(1, sz), *p = w;
    memcpy(p, "RIFF", 4); put32(p + 4, sz - 8); memcpy(p + 8, "WAVE", 4); p += 12;
    if (junk) { memcpy(p, "JUNK", 4); put32(p + 4, junk); p += 8 + junk + (junk & 1u); }
    memcpy(p, "fmt ", 4); put32(p + 4, flen);
    put16(p + 8, extensible ? 0xFFFEu : fmt == CS_F32 ? 3u : 1u); put16(p + 10, (uint32_t)ch); put32(p + 12, rate);
    put32(p + 16, rate * bpf); put16(p + 20, bpf); put16(p + 22, (uint32_t)bits);
    if (extensible) { put16(p + 24, 22); put16(p + 26, (uint32_t)bits); put32(p + 28, ch == 2 ? 3u : 4u);
                      put16(p + 32, fmt == CS_F32 ? 3u : 1u); }
    p += 8 + flen;
    memcpy(p, "data", 4); put32(p + 4, dlen); p += 8;
    for (uint32_t i = 0; i < n; i++)
        for (int c = 0; c < ch; c++) {
            const uint32_t x = rnd();
            int16_t e;
            switch (fmt) {
            case CS_U8: *p = (uint8_t)x; e = (int16_t)(((int)(uint8_t)x - 128) * 256); p += 1; break;
            case CS_S16: put16(p, x); e = (int16_t)(x & 0xFFFFu); p += 2; break;
            case CS_S24: p[0] = (uint8_t)x; put16(p + 1, x >> 8); e = (int16_t)((x >> 8) & 0xFFFFu); p += 3; break;
            case CS_S32: put32(p, x * 977u); e = (int16_t)((x * 977u) >> 16); p += 4; break;
            default: {
                union { float f; uint32_t u; } v;
                e = (int16_t)(x & 0xFFFFu);
                v.f = (float)e / 32768.0f;
                put32(p, v.u);
                p += 4;
            }
            }
            ref[i * (uint32_t)ch + (uint32_t)c] = e;
        }
    if (dlen & 1u)
        p++;
    if (le) {
        memcpy(p, "smpl", 4); put32(p + 4, 60); put32(p + 8 + 28, 1); put32(p + 8 + 36 + 8, ls); put32(p + 8 + 36 + 12, le - 1u);
    }
    *size = sz;
    return w;
}
static int write_file(const char *name, const uint8_t *w, uint32_t sz)
{
    FIL f;
    UINT n;
    if (f_open(&f, name, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    int rc = f_write(&f, w, sz, &n) != FR_OK || n != sz;
    f_close(&f);
    return rc ? -1 : 0;
}
/* two files written a chunk at a time each in turn: each in pieces of `chunk` bytes on the card */
static int write_two(const char *a, const uint8_t *wa, const char *b, const uint8_t *wb, uint32_t sz, uint32_t chunk)
{
    FIL f1, f2;
    UINT n;
    if (f_open(&f1, a, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK || f_open(&f2, b, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    for (uint32_t o = 0; o < sz; o += chunk) {
        const uint32_t k = sz - o < chunk ? sz - o : chunk;
        if (f_write(&f1, wa + o, k, &n) != FR_OK || f_write(&f2, wb + o, k, &n) != FR_OK)
            return -1;
    }
    f_close(&f1);
    f_close(&f2);
    return 0;
}

/* ---- playing a file through, checked ---- */
#define HEAD_MAX 8820u                         /* 200 ms at 44.1 kHz */
static int16_t heads[NV][HEAD_MAX * 2];
static uint32_t head_ns[NV];
static int16_t rings[NV][16384 * 2];
static cs_src_t srcs[NV];

/* the file as source `slot` (srcs[slot]), its first head_max frames into heads[slot]: 0 or CS_E_* */
static int open_src(const char *name, int slot, uint32_t head_max)
{
    FIL f;
    cs_src_t *s = &srcs[slot];
    int rc = cs_open(name, s, &f);
    if (rc)
        return rc;
    head_ns[slot] = cs_head_frames(s, cs_head_bytes(s, s->frames < head_max ? s->frames : head_max));
    rc = cs_head_get(&f, s, 0, cs_head_bytes(s, head_ns[slot]), heads[slot]);   /* (as the flash keeps it) */
    f_close(&f);
    return rc;
}

/* the main loop: pump, then `work_us` of other work, until every voice ends or `secs` pass */
static void main_loop(uint32_t max_sec, uint32_t work_us, uint32_t secs, uint32_t stall_every_ms, uint32_t stall_us)
{
    cs_stream_t *ps[NV];
    uint64_t next_stall = (uint64_t)stall_every_ms * 1000u;
    for (int i = 0; i < nvo; i++)
        ps[i] = &vo[i].st;
    while (now_us < (uint64_t)secs * 1000000u) {
        int any = 0;
        for (int i = 0; i < nvo; i++)
            any |= vo[i].on || vo[i].every_ms;
        if (!any)
            break;
        if (cs_pump(ps, nvo, max_sec) <= 0)
            advance(200);                      /* (nothing to read: the loop goes round) */
        advance(work_us);
        if (stall_every_ms && now_us >= next_stall) {
            advance(stall_us);
            next_stall += (uint64_t)stall_every_ms * 1000u;
        }
    }
}
static voice_t *voice(int slot, const cs_src_t *s, const int16_t *ref, float inc, uint32_t ring_frames)
{
    voice_t *v = &vo[nvo++];
    memset(v, 0, sizeof *v);
    v->st.ring = rings[slot];
    v->st.cap = s->fmt == CS_DD4 ? cs_cap_of(s, ring_frames * 2u * s->ch) : ring_frames;   /* (the same bytes) */
    v->src = s;
    v->head = heads[s - srcs];
    v->head_n = head_ns[s - srcs];
    v->ref = ref;
    v->inc = inc;
    cs_start(&v->st, s, v->head, 0u, v->head_n, 0, s->frames, s->ls, s->le);
    v->on = 1;
    return v;
}

static void play_check(const char *name, int fmt, int ch, uint32_t n, uint32_t junk, int ext)
{
    static int16_t ref[400000];
    uint32_t sz;
    uint8_t *w = make_wav(fmt, ch, 44100, n, junk, 0, 0, ref, &sz, ext);
    CHECK(write_file(name, w, sz) == 0);
    cs_src_t *s = &srcs[0];
    const int rc = open_src(name, 0, 441);
    CHECK(rc == 0);
    if (rc) { printf("  %s: cs_open %d\n", name, rc); free(w); return; }
    CHECK(s->frames == n && s->ch == ch && s->fmt == fmt && s->rate == 44100);
    model_reset();
    card.bps = 20000000u; card.cmd_us = 10;    /* (a card faster than the audio: correctness alone) */
    voice_t *v = voice(0, s, ref, 1.0f, 4096);
    main_loop(CS_BOUNCE, 100, 60, 0, 0);
    CHECK(v->checked == n && v->wrong == 0 && v->st.dry == 0);
    if (v->checked != n || v->wrong || v->st.dry)
        printf("  %s: %u of %u checked, %u wrong, %u dry\n", name, v->checked, n, v->wrong, v->st.dry);
    free(w);
}

/* a WAV packed (cs_pack) as a 16-bit or DD4 copy: the copy opens as the source's shape, plays from the card as it
 * decodes whole (the ring's frames against cs_read's of the copy), loops included; 16-bit exact, DD4 near */
static void pack_check(const char *name, int fmt, int ch, uint32_t n, uint32_t ls, uint32_t le, int codec, int tones)
{
    static int16_t ref[400000], dec[400000];
    static uint8_t work[2560] __attribute__((aligned(4)));
    uint32_t sz;
    FIL f;
    char dst[64];
    snprintf(dst, sizeof dst, "P%d%s", codec, name);
    uint8_t *w = make_wav(tones ? CS_S16 : fmt, ch, 44100, n, 0, ls, le, ref, &sz, 0);
    if (tones)                                 /* (music, not noise: three partials and a slow swell, at -6 dB) */
        for (uint32_t i = 0; i < n; i++)
            for (int c = 0; c < ch; c++) {
                const double t = i / 44100.0, a = 0.5 * (0.6 + 0.4 * sin(2 * M_PI * 0.7 * t));
                const double x = a * (0.6 * sin(2 * M_PI * (220.0 + 110 * c) * t) + 0.3 * sin(2 * M_PI * 660.0 * t) +
                                      0.1 * sin(2 * M_PI * 2970.0 * t));
                const int16_t e = (int16_t)lrint(x * 32767.0);
                ref[i * ch + c] = e;
                put16(w + 44 + (i * ch + c) * 2u, (uint16_t)e);
            }
    CHECK(write_file(name, w, sz) == 0);
    const int rc = cs_pack(name, dst, codec, work);
    CHECK(rc == 0);
    if (rc) { printf("  pack %s: %d\n", name, rc); free(w); return; }
    cs_src_t *s = &srcs[0];
    CHECK(cs_open(dst, s, &f) == 0);
    CHECK(s->frames == n && s->ch == ch && s->nrun == 1 && s->fmt == (codec == L8S_DD4 ? CS_DD4 : CS_S16));
    CHECK(cs_read(&f, s, 0, n, dec) == 0);
    f_close(&f);
    double se = 0, sx = 0;
    uint32_t diff = 0;
    for (uint32_t i = 0; i < n * ch; i++) {
        const double e = (double)dec[i] - ref[i];
        se += e * e;
        sx += (double)ref[i] * ref[i];
        diff += dec[i] != ref[i];
    }
    const double snr = se > 0 ? 10.0 * log10(sx / se) : 999.0;
    CHECK(codec == L8S_PCM ? diff == 0 : snr > (tones ? 45.0 : 8.0));   /* (full-scale noise: steps past DD4's largest) */
    CHECK(open_src(dst, 0, 441) == 0);
    model_reset();
    card.bps = 20000000u; card.cmd_us = 10;
    voice_t *v = voice(0, s, dec, 1.0f, 4096);
    main_loop(CS_BOUNCE, 100, ls < le ? 4 : 60, 0, 0);
    CHECK(v->wrong == 0 && v->st.dry == 0 && (ls < le ? v->checked > 150000 : v->checked == n));
    printf("  pack %s %s: %u frames checked, %u wrong, %u dry, SNR %.1f dB\n", codec == L8S_DD4 ? "dd4" : "16-bit",
           name, v->checked, v->wrong, v->st.dry, snr > 900 ? 999.0 : snr);
    free(w);
}

/* a slice start kept packed (cstore.c csc_step, card.c cs_pk_sector: a 16-bit file's frames encoded, a DD4 file's
 * blocks copied, the last sector cut to its blocks): played from it (cs_play, and the slice engine's cs_win) near the
 * file (tones: SNR > 40 dB; from a DD4 file exact), then from the card's ring exactly, no frame dry */
static void pk_start_check(int ch, int dd4)
{
    static int16_t ref[200000];
    static uint32_t pk[8192], work[512];
    uint8_t sec[512];
    const uint32_t n = 88200, a = 19968, nf = 2205;   /* (50 ms: two sectors and a cut one, stereo; mono one and a cut) */
    uint32_t sz;
    FIL f;
    char name[16];
    snprintf(name, sizeof name, "PKS%d%d.WAV", ch, dd4);
    uint8_t *w = make_wav(CS_S16, ch, 44100, n, 0, 0, 0, ref, &sz, 0);
    for (uint32_t i = 0; i < n; i++)
        for (int c = 0; c < ch; c++) {
            const double t = i / 44100.0;
            const int16_t e = (int16_t)lrint(16000.0 * (0.7 * sin(2 * M_PI * (220.0 + 110 * c) * t) +
                                                       0.3 * sin(2 * M_PI * 1320.0 * t)));
            ref[i * ch + c] = e;
            put16(w + 44 + (i * ch + c) * 2u, (uint16_t)e);
        }
    CHECK(write_file(name, w, sz) == 0);
    if (dd4) {                                 /* (the file as its DD4 copy, and the copy's frames the reference) */
        CHECK(cs_pack(name, "PKS.L8S", L8S_DD4, (uint8_t *)work) == 0);
        snprintf(name, sizeof name, "PKS.L8S");
        CHECK(cs_open(name, &srcs[1], &f) == 0);
        CHECK(cs_read(&f, &srcs[1], 0, n, ref) == 0);
        f_close(&f);
    }
    cs_src_t *s = &srcs[0];
    CHECK(open_src(name, 0, 441) == 0);
    CHECK(cs_open(name, s, &f) == 0);
    const uint32_t fps = CS_DD4_FPS(ch), nb = cs_pk_bytes(ch, nf);
    CHECK(nb <= sizeof pk && nb < (nf + fps - 1) / fps * 512u);
    for (uint32_t q = 0; q * fps < nf; q++) {   /* (as csc_step writes it) */
        const uint32_t k = nf - q * fps < fps ? nf - q * fps : fps, m = nb - q * 512u < 512u ? nb - q * 512u : 512u;
        CHECK(cs_pk_sector(&f, s, a + q * fps, k, (uint8_t *)work, sec) == 0);
        memcpy((uint8_t *)pk + q * 512u, sec, m);
    }
    f_close(&f);
    /* the slice engine's windows over the start alone (no ring) */
    cs_stream_t st;
    memset(&st, 0, sizeof st);
    cs_start(&st, s, (const int16_t *)(const void *)pk, a, nf, a, n, 0u, 0u);
    st.hpk = 1;
    double se = 0, sx = 0;
    for (uint32_t wf = a; wf + 33u <= a + nf; wf += 32u) {
        int16_t o[33];
        cs_win(&st, wf, o);
        for (int k = 0; k < 33; k++) {
            const uint32_t i = (wf + (uint32_t)k) * (uint32_t)ch;
            const double e = ch == 2 ? (ref[i] + ref[i + 1]) >> 1 : ref[i];   /* (as cs_win: rounded down) */
            se += (o[k] - e) * (o[k] - e);
            sx += e * e;
        }
    }
    const double wsnr = 10.0 * log10(sx / (se + 1e-9));
    CHECK((dd4 ? se == 0 : wsnr > 40.0) && st.dry == 0);
    /* a voice from the start, then the card */
    model_reset();
    card.bps = 20000000u; card.cmd_us = 10;
    voice_t *v = voice(0, s, ref, 1.0f, 4096);
    cs_start(&v->st, s, (const int16_t *)(const void *)pk, a, nf, a, n, 0u, 0u);
    v->st.hpk = 1;
    v->pos = a;
    main_loop(CS_BOUNCE, 100, 60, 0, 0);
    const double psnr = 10.0 * log10(v->hsx / (v->hse + 1e-9));
    CHECK(v->hchecked == nf && (dd4 ? v->hse == 0 : psnr > 40.0) && v->checked == n - a - nf && v->wrong == 0 &&
          v->st.dry == 0);
    printf("  packed slice start, %s, %d ch: %u bytes for %u frames; windows SNR %.1f dB; played SNR %.1f dB, then %u from "
           "the card, %u wrong, %u dry\n", dd4 ? "DD4 file" : "16-bit file", ch, nb, nf, wsnr, psnr, v->checked, v->wrong, v->st.dry);
    free(w);
}

/* six notes on one slice at once (keys mashed on one slice, or one key again and again): the sectors after its start
 * read once and shared (card.c share), every note's frames exact, none dry, on a card that would keep them waiting
 * read one by one */
static void share_check(void)
{
    static int16_t ref[200000];
    uint32_t sz;
    const uint32_t n = 120000;
    uint8_t *w = make_wav(CS_S16, 2, 44100, n, 0, 0, 0, ref, &sz, 0);
    CHECK(write_file("SHARE.WAV", w, sz) == 0);
    CHECK(open_src("SHARE.WAV", 0, 441) == 0);
    model_reset();
    card.bps = 1350000u; card.cmd_us = 5000;   /* (a read's command 5 ms, as the user's card) */
    cs_stat.shared = cs_stat.reads = 0;
    for (int i = 0; i < 6; i++)
        voice(0, &srcs[0], ref, 1.0f, 4096)->st.ring = rings[i];   /* (each its own ring) */
    main_loop(CS_BOUNCE, 100, 4, 0, 0);
    uint32_t dry = 0, wrong = 0;
    for (int i = 0; i < 6; i++) {
        dry += vo[i].st.dry;
        wrong += vo[i].wrong;
    }
    CHECK(cs_stat.shared > 0 && dry == 0 && wrong == 0);
    printf("  six notes on one place: %u reads, %u sectors shared, %u wrong, %u dry\n", cs_stat.reads, cs_stat.shared,
           wrong, dry);
    nvo = 0;
    free(w);
}

static void checks(void)
{
    share_check();
    pk_start_check(2, 0);
    pk_start_check(1, 0);
    pk_start_check(2, 1);
    pk_start_check(1, 1);

    /* every format, frames across every sector edge (odd junk lengths move the data's start) */
    play_check("S16ST.WAV", CS_S16, 2, 100000, 0, 0);
    play_check("S16MONO.WAV", CS_S16, 1, 77777, 31, 0);
    play_check("U8.WAV", CS_U8, 1, 50001, 7, 0);
    play_check("U8ST.WAV", CS_U8, 2, 50001, 0, 0);
    play_check("S24ST.WAV", CS_S24, 2, 60000, 3, 0);
    play_check("S24MONO.WAV", CS_S24, 1, 60000, 1, 0);
    play_check("S32ST.WAV", CS_S32, 2, 40000, 0, 1);
    play_check("F32ST.WAV", CS_F32, 2, 40000, 5, 0);
    play_check("F32EXT.WAV", CS_F32, 1, 40000, 0, 1);
    play_check("A long name for a sample, with spaces.wav", CS_S24, 2, 30000, 0, 1);

    /* packed copies: 16-bit and DD4, mono and stereo, a loop */
    pack_check("PK24ST.WAV", CS_S24, 2, 100003, 0, 0, L8S_PCM, 0);
    pack_check("PKF32M.WAV", CS_F32, 1, 77777, 0, 0, L8S_PCM, 0);
    pack_check("PKADST.WAV", CS_S16, 2, 100003, 0, 0, L8S_DD4, 0);   /* (noise: the worst case) */
    pack_check("PKADM.WAV", CS_S24, 1, 77777, 0, 0, L8S_DD4, 0);
    pack_check("PKADLP.WAV", CS_S16, 2, 60000, 20011, 50000, L8S_DD4, 0);
    pack_check("PKTONE.WAV", CS_S16, 2, 88200, 0, 0, L8S_DD4, 1);
    pack_check("PKTONEM.WAV", CS_S16, 1, 88200, 0, 0, L8S_DD4, 1);

    /* a loop (smpl): the way runs on past le into ls .. and the ring with it */
    {
        static int16_t ref[200000];
        uint32_t sz;
        uint8_t *w = make_wav(CS_S24, 2, 48000, 60000, 9, 20000, 50000, ref, &sz, 0);
        CHECK(write_file("LOOP.WAV", w, sz) == 0);
        cs_src_t *s = &srcs[0];
        CHECK(open_src("LOOP.WAV", 0, 2000) == 0);
        CHECK(s->ls == 20000 && s->le == 50000);
        model_reset();
        card.bps = 20000000u; card.cmd_us = 10;
        voice_t *v = voice(0, s, ref, 1.0f, 4096);
        main_loop(CS_BOUNCE, 100, 4, 0, 0);    /* 4 s: 176,000 frames, the loop five times round */
        CHECK(v->on && v->wrong == 0 && v->st.dry == 0 && v->checked > 150000);
        printf("  loop: %u frames checked, %u wrong, %u dry\n", v->checked, v->wrong, v->st.dry);
        free(w);
    }
    /* a loop inside the head: what the way wraps to is the head's */
    {
        static int16_t ref[20000];
        uint32_t sz;
        uint8_t *w = make_wav(CS_S16, 1, 44100, 10000, 0, 100, 900, ref, &sz, 0);
        CHECK(write_file("SHORTLP.WAV", w, sz) == 0);
        cs_src_t *s = &srcs[0];
        CHECK(open_src("SHORTLP.WAV", 0, 4000) == 0);
        model_reset();
        card.bps = 20000000u; card.cmd_us = 10;
        voice_t *v = voice(0, s, ref, 1.0f, 1024);
        main_loop(CS_BOUNCE, 100, 1, 0, 0);
        CHECK(v->wrong == 0 && v->st.dry == 0 && v->checked > 40000);
        free(w);
    }
    /* pitch: at 1.5 and 0.37 frames a frame, the interpolation of the file's frames */
    {
        static int16_t ref0[200000], refp[200000];
        static uint8_t work[2560] __attribute__((aligned(4)));
        uint32_t sz;
        uint8_t *w = make_wav(CS_S16, 2, 44100, 80000, 0, 0, 0, ref0, &sz, 0);
        CHECK(write_file("PITCH.WAV", w, sz) == 0);
        cs_src_t *s = &srcs[0];
        const float incs[2] = {1.5f, 0.37f};
        for (int u = 0; u < 4; u++) {            /* (the WAV, then its DD4 copy: decoded in the ring's tiles) */
        const int t = u & 1;
        const int16_t *ref = ref0;
        if (u < 2) {
            CHECK(open_src("PITCH.WAV", 0, 441) == 0);
        } else {
            FIL f;
            if (u == 2)
                CHECK(cs_pack("PITCH.WAV", "PITCH.L8S", L8S_DD4, work) == 0);
            CHECK(cs_open("PITCH.L8S", s, &f) == 0 && cs_read(&f, s, 0, s->frames, refp) == 0);
            f_close(&f);
            CHECK(open_src("PITCH.L8S", 0, 441) == 0);
            ref = refp;
        }
        {
            model_reset();
            card.bps = 20000000u; card.cmd_us = 10;
            voice_t *v = voice(0, s, 0, incs[t], 4096);
            cs_stream_t *ps[1] = {&v->st};
            if (u >= 2)
                cs_tiles(&v->st)->steps = 0;
            uint32_t pos = 0, bad = 0, done = 0;
            float fr = 0.0f, l[64], r[64];
            /* the voice is played here, not by the model's interrupt: each step checked against the file */
            v->on = 0;
#if FM1B_SD_AHEAD
            rs_instant = 1;
#endif
            for (int guard = 0; guard < 100000 && pos + 1 < s->frames; guard++) {
                cs_pump(ps, 1, CS_BOUNCE);
                const uint32_t p0 = pos;
                const float f0 = fr;
                const int k = cs_play(&v->st, &pos, &fr, incs[t], l, r, 64, 0);
                uint32_t p = p0;
                float f = f0;
                for (int j = 0; j < k; j++) {
                    const int16_t *a = ref + p * 2, *b = ref + (p + 1 < s->frames ? p + 1 : p) * 2;
                    const float e = ((float)a[0] + (float)(b[0] - a[0]) * f) / 32768.0f;
                    if (p + 1 < s->frames && fabsf(l[j] - e) > 1e-6f)
                        bad++;
                    f += incs[t];
                    p += (uint32_t)f;
                    f -= (float)(uint32_t)f;
                    done++;
                }
                if (k < 64)
                    break;
            }
            CHECK(bad == 0 && v->st.dry == 0 && done > 1000);
            if (u >= 2) {                 /* (each of the file's frames decoded about once, whatever the pitch) */
                const uint32_t steps = cs_tiles(&v->st)->steps;
                printf("  pitch %.2f dd4: %u frames decoded for %u played\n", (double)incs[t], steps, done);
                CHECK(steps < s->frames + s->frames / 8u);
            }
            printf("  pitch %.2f%s: %u frames, %u off, %u dry\n", (double)incs[t], u >= 2 ? " dd4" : "", done, bad,
                   v->st.dry);
        }
        }
        free(w);
    }
    /* a head as the kit, slice and tulle read it (cs_head_win: mono, 0 past it) and as a voice with no ring plays it,
     * for 16-bit and DD4, mono and stereo */
    {
        static int16_t ref[20000], dec[20000];
        static uint8_t work[2560] __attribute__((aligned(4)));
        for (int u = 0; u < 4; u++) {
            const int ch = 1 + (u & 1), dd4 = u >= 2;
            const char *path = dd4 ? "HW.L8S" : "HW.WAV";
            uint32_t sz, bad = 0, badp = 0, n = 0;
            uint8_t *w = make_wav(CS_S16, ch, 44100, 5000, 0, 0, 0, ref, &sz, 0);
            CHECK(write_file("HW.WAV", w, sz) == 0);
            free(w);
            cs_src_t *s = &srcs[0];
            FIL f;
            if (dd4)
                CHECK(cs_pack("HW.WAV", "HW.L8S", L8S_DD4, work) == 0);
            CHECK(cs_open(path, s, &f) == 0 && cs_read(&f, s, 0, s->frames, dec) == 0);
            f_close(&f);
            CHECK(open_src(path, 0, 3000) == 0);
            n = head_ns[0];
            CHECK(n >= 3000 && n < s->frames && (!dd4 || n % s->fps == 0));
            for (uint32_t w0 = 0; w0 < s->frames + 64u; w0 += 32u) {
                int16_t o[33];
                cs_head_win(s, heads[0], n, w0, o);
                for (uint32_t k = 0; k < 33u; k++) {
                    const uint32_t i = w0 + k;
                    const int e = i >= n ? 0 : ch == 2 ? (dec[i * 2] + dec[i * 2 + 1]) >> 1 : dec[i];
                    bad += o[k] != e;
                }
            }
            {                                    /* (no ring: the head alone) */
                cs_stream_t st;
                memset(&st, 0, sizeof st);
                cs_start(&st, s, heads[0], 0u, n, 0, s->frames, 0, 0);
                uint32_t pos = 0, done = 0;
                float fr = 0.0f, l[64], r[64];
                while (pos + 1u < n) {
                    const uint32_t p0 = pos;
                    const int k = cs_play(&st, &pos, &fr, 1.0f, l, r, 64, 0);
                    for (int j = 0; j < k && p0 + (uint32_t)j + 1u < n; j++, done++)
                        badp += fabsf(l[j] - dec[(p0 + (uint32_t)j) * ch] / 32768.0f) > 1e-6f ||
                                fabsf(r[j] - dec[(p0 + (uint32_t)j) * ch + (uint32_t)(ch - 1)] / 32768.0f) > 1e-6f;
                    if (k < 64)
                        break;
                }
                CHECK(done + 1u >= n - 1u);
            }
            printf("  head %s %s: %u frames, window %u wrong, played %u wrong\n", dd4 ? "dd4" : "16-bit",
                   ch == 2 ? "stereo" : "mono", n, bad, badp);
            CHECK(bad == 0 && badp == 0);
        }
    }
    /* a slice: the stream from a frame mid-file, its start a short copy kept from there (h0: DD4 from its sector's
     * start), the rest from the card, read a window at a time (cs_win, as smp_fill does); then with no copy kept (the
     * card's from the first frame: dry until it comes) */
    {
        static int16_t ref[100000], dec[100000], seg[8192];
        static uint8_t work[2560] __attribute__((aligned(4)));
        for (int u = 0; u < 4; u++) {
            const int dd4 = u & 1, kept = u < 2;
            const char *path = dd4 ? "SL.L8S" : "SL.WAV";
            uint32_t sz, bad = 0, checked = 0;
            uint8_t *w = make_wav(CS_S16, 2, 44100, 40000, 0, 0, 0, ref, &sz, 0);
            CHECK(write_file("SL.WAV", w, sz) == 0);
            free(w);
            cs_src_t *s = &srcs[0];
            FIL f;
            if (dd4 && u == 1)
                CHECK(cs_pack("SL.WAV", "SL.L8S", L8S_DD4, work) == 0);
            CHECK(cs_open(path, s, &f) == 0 && cs_read(&f, s, 0, s->frames, dec) == 0);
            const uint32_t a = 21000u & ~31u, h0 = dd4 ? a / s->fps * s->fps : a;
            uint32_t hn = a - h0 + 1764u;
            if (dd4)
                hn = (hn + s->fps - 1u) / s->fps * s->fps;
            CHECK(cs_head_get(&f, s, dd4 ? h0 / s->fps * 512u : h0 * 4u, cs_head_bytes(s, hn), seg) == 0);
            f_close(&f);
            model_reset();
            card.bps = 20000000u; card.cmd_us = 10;
            voice_t *v = &vo[nvo++];
            memset(v, 0, sizeof *v);
            v->st.ring = rings[0];
            v->st.cap = s->fmt == CS_DD4 ? cs_cap_of(s, 4096u * 4u) : 4096u;
            cs_start(&v->st, s, kept ? seg : 0, h0, kept ? hn : 0, a, s->frames, 0, 0);
            if (dd4)
                cs_tiles(&v->st)->b.gen = v->st.gen - 1u;
            v->st.fps = 44100.0f;
            cs_stream_t *ps[1] = {&v->st};
#if FM1B_SD_AHEAD
            rs_instant = 1;
#endif
            for (uint32_t w0 = a; w0 + 33u < s->frames; w0 += 32u) {
                int16_t o[33];
                if (kept || w0 > a + 2048u)
                    cs_pump(ps, 1, CS_BOUNCE);   /* (no copy kept: the first frames read late) */
                cs_win(&v->st, w0, o);
                for (uint32_t k = 0; k < 32u; k++, checked++)
                    bad += o[k] != (int16_t)((dec[(w0 + k) * 2] + dec[(w0 + k) * 2 + 1]) >> 1);
            }
            printf("  slice from %u %s, %s: %u frames, %u wrong, %u dry\n", a, dd4 ? "dd4" : "16-bit",
                   kept ? "its start kept" : "nothing kept", checked, bad, v->st.dry);
            CHECK(kept ? bad == 0 && v->st.dry == 0 : v->st.dry > 0 && bad >= v->st.dry);
            CHECK(checked > 18000);
        }
    }
    /* fragments: two files written in turns are in pieces; few pieces play, too many are refused */
    {
        static int16_t ra[300000], rb[300000];
        uint32_t sz, sz2;
        uint8_t *a = make_wav(CS_S16, 2, 44100, 100000, 0, 0, 0, ra, &sz, 0);
        uint8_t *b = make_wav(CS_S16, 2, 44100, 100000, 0, 0, 0, rb, &sz2, 0);
        CHECK(write_two("FRAGA.WAV", a, "FRAGB.WAV", b, sz, 65536) == 0);
        cs_src_t *s = &srcs[0];
        CHECK(open_src("FRAGA.WAV", 0, 441) == 0);
        CHECK(s->nrun > 1);
        printf("  fragments: FRAGA.WAV in %d pieces\n", s->nrun);
        model_reset();
        card.bps = 20000000u; card.cmd_us = 10;
        voice_t *v = voice(0, s, ra, 1.0f, 2048);
        main_loop(CS_BOUNCE, 100, 60, 0, 0);
        CHECK(v->checked == 100000 && v->wrong == 0 && v->st.dry == 0);
        CHECK(write_two("FRAGC.WAV", a, "FRAGD.WAV", b, sz, 4096) == 0);
        CHECK(open_src("FRAGC.WAV", 0, 441) == CS_E_FRAG);
        free(a);
        free(b);
    }
    /* not WAVs, and WAVs this doesn't play */
    {
        static int16_t ref[1000];
        uint32_t sz;
        uint8_t *w = make_wav(CS_S16, 2, 44100, 100, 0, 0, 0, ref, &sz, 0);
        w[20] = 2;                             /* MS ADPCM */
        CHECK(write_file("ADPCM.WAV", w, sz) == 0);
        CHECK(open_src("ADPCM.WAV", 0, 441) == CS_E_CODEC);
        w[20] = 1; w[22] = 6;                  /* six channels */
        CHECK(write_file("SIX.WAV", w, sz) == 0);
        CHECK(open_src("SIX.WAV", 0, 441) == CS_E_CH);
        memcpy(w + 8, "AVI ", 4);
        CHECK(write_file("NOTWAV.WAV", w, sz) == 0);
        CHECK(open_src("NOTWAV.WAV", 0, 441) == CS_E_FMT);
        CHECK(write_file("TRUNC.WAV", w, 30) == 0);
        CHECK(open_src("TRUNC.WAV", 0, 441) == CS_E_FMT);
        CHECK(open_src("NONE.WAV", 0, 441) == CS_E_IO);
        free(w);
    }
    /* restarts in the middle of fills (the interrupt retriggers inside the pump's reads), and a read that fails: the
     * frames played are still the file's, or silence counted as dry, never another start's */
    {
        static int16_t ref[300000];
        uint32_t sz;
        uint8_t *w = make_wav(CS_S16, 2, 44100, 150000, 13, 0, 0, ref, &sz, 0);
        CHECK(write_file("RETRIG.WAV", w, sz) == 0);
        cs_src_t *s = &srcs[0];
        CHECK(open_src("RETRIG.WAV", 0, 441) == 0);
        model_reset();
        card.bps = 1350000u; card.cmd_us = 300;
        voice_t *v = voice(0, s, ref, 1.0f, 4096);
        v->every_ms = 37;
        v->next_ms = 37;
        voice_t *u = voice(1, s, ref, 1.0f, 4096);
        u->every_ms = 101;
        u->next_ms = 101;
        u->at = 30000;                         /* (past the head: the card's from the first frame) */
        read_fail_at = 40;
        main_loop(CS_BOUNCE, 500, 3, 0, 0);
        v->dry_all += v->st.dry;
        u->dry_all += u->st.dry;
        CHECK(v->wrong == 0 && u->wrong == 0 && v->checked > 100000);
        CHECK(v->silent <= v->dry_all && u->silent <= u->dry_all);
        printf("  retriggers: %u + %u frames checked, wrong %u + %u, dry %u + %u (the second starts past its head)\n",
               v->checked, u->checked, v->wrong, u->wrong, v->dry_all, u->dry_all);
        free(w);
    }
}

/* ---- the timing model ---- */
typedef struct {
    uint32_t bps, cmd_us;                      /* the card */
    int voices;                                /* stereo 16/44 streams, retriggered in turn */
    uint32_t ring_kb, head_ms;
    uint32_t screen_us, screen_every_ms;       /* the screen's drawing (the main loop's other work) */
    uint32_t save_us, save_every_ms;           /* a long stall now and then: a save's flash erase */
} sim_t;
static uint32_t defer_ms;                      /* the card first: the screen waits while a stream has less than this
                                                * (0: never waits), at most 100 ms */
static uint8_t *long_wav;
static uint32_t long_sz;
static int16_t *long_ref;

/* dry frames per million played */
static double simulate(const sim_t *c, double *busy, double *fps)
{
    cs_src_t *s = &srcs[0];
    if (open_src("LONG.WAV", 0, c->head_ms * 441u / 10u) != 0)
        return -1.0;
    model_reset();
    card.bps = c->bps;
    card.cmd_us = c->cmd_us;
    const uint32_t frames = c->ring_kb * 1024u / 4u;
    uint32_t cap = 1;
    while (cap * 2u <= frames)
        cap *= 2u;
    for (int i = 0; i < c->voices; i++) {
        voice_t *v = voice(i, s, 0, 1.0f, cap);
        v->on = 0;
        v->every_ms = 900u + 137u * (uint32_t)i;   /* (each restarts now and then: a head, then the card) */
        v->next_ms = 50u * (uint32_t)i;
    }
    cs_stream_t *ps[NV];
    for (int i = 0; i < nvo; i++)
        ps[i] = &vo[i].st;
    const uint64_t T = 20000000u;
    uint64_t next_screen = 0, next_save = c->save_every_ms ? (uint64_t)c->save_every_ms * 1000u : ~0ull;
    uint32_t dry = 0, draws = 0;
    while (now_us < T) {
        if (cs_pump(ps, nvo, CS_BOUNCE * 2u) <= 0)
            advance(250);
        if (now_us >= next_screen && defer_ms && now_us < next_screen + 100000u &&
            cs_lead(ps, nvo, (float)defer_ms * 0.001f) < 0.0f)
            continue;                          /* (the card first) */
        if (now_us >= next_screen) {
            advance(c->screen_us);
            draws++;
            next_screen = now_us + (uint64_t)c->screen_every_ms * 1000u;
        }
        if (now_us >= next_save) {
            advance(c->save_us);
            next_save += (uint64_t)c->save_every_ms * 1000u;
        }
        for (int i = 0; i < nvo; i++) {        /* (a restart clears dry: count it as it goes) */
            dry += vo[i].st.dry;
            vo[i].st.dry = 0;
        }
    }
    *busy = (double)card_busy_us / (double)T;
    *fps = (double)draws * 1e6 / (double)T;
    return total_frames ? 1e6 * (double)dry / (double)total_frames : 0.0;
}

static void timing(int sweep)
{
    long_ref = malloc(sizeof(int16_t) * 2u * 441000u);
    long_wav = make_wav(CS_S16, 2, 44100, 441000, 0, 0, 0, long_ref, &long_sz, 0);   /* 10 s of 16/44 stereo */
    CHECK(write_file("LONG.WAV", long_wav, long_sz) == 0);
    if (!sweep) {
        /* cases that must play clean: the card's own speed as fm1-base measured it, LOOM-8's screen (a 6 ms draw
         * every 16 ms) and a save (60 ms) every 2 s */
        const sim_t ok[] = {
            {1350000u, 300u, 4, 32, 100, 6000u, 16, 60000u, 2000},
            {1350000u, 300u, 2, 16, 100, 6000u, 16, 60000u, 2000},
            {750000u, 300u, 2, 32, 100, 6000u, 16, 60000u, 2000},
        };
        for (unsigned i = 0; i < sizeof ok / sizeof ok[0]; i++) {
            double busy, fps;
            const double d = simulate(&ok[i], &busy, &fps);
            printf("  %u KB/s, %d voices, ring %u KB, head %u ms: %.0f dry per million, card busy %.0f %%, screen %.0f fps\n",
                   ok[i].bps / 1000u, ok[i].voices, ok[i].ring_kb, ok[i].head_ms, d, 100.0 * busy, fps);
            CHECK(d == 0.0);
        }
        return;
    }
    const uint32_t speeds[] = {750000u, 1100000u, 1350000u};
    const uint32_t cmds[] = {300u, 1000u};
    const int voices[] = {1, 2, 3, 4, 5, 6, 8};
    const uint32_t rings[] = {8, 16, 32};
    const uint32_t heads_ms[] = {20, 50, 100};
    printf("# CS_BOUNCE %d, the screen waits below %u ms\nKB/s cmd_us voices ring_KB head_ms dry_ppm card_busy_%% screen_fps\n",
           CS_BOUNCE, defer_ms);
    for (unsigned a = 0; a < 3; a++)
        for (unsigned b = 0; b < 2; b++)
            for (unsigned v = 0; v < sizeof voices / sizeof voices[0]; v++)
                for (unsigned r = 0; r < 3; r++)
                    for (unsigned h = 0; h < 3; h++) {
                        const sim_t c = {speeds[a], cmds[b], voices[v], rings[r], heads_ms[h], 6000u, 16, 60000u, 2000};
                        double busy, fps;
                        const double d = simulate(&c, &busy, &fps);
                        printf("%u %u %d %u %u %.0f %.0f %.0f\n", speeds[a] / 1000u, cmds[b], voices[v], rings[r],
                               heads_ms[h], d, 100.0 * busy, fps);
                        fflush(stdout);
                    }
}

int main(int argc, char **argv)
{
    static FATFS fs;
    static BYTE work[4096];
    const MKFS_PARM opt = {FM_FAT32, 0, 0, 0, 512};
    disk = calloc(SECTORS, 512u);
    if (f_mkfs("", &opt, work, sizeof work) != FR_OK || f_mount(&fs, "", 1) != FR_OK) {
        printf("FAIL: no volume\n");
        return 1;
    }
    const int sweep = argc > 1 && !strcmp(argv[1], "sweep");
    if (sweep && argc > 2)
        defer_ms = (uint32_t)atoi(argv[2]);
    if (!sweep)
        checks();
    timing(sweep);
    if (!sweep)
        printf(fails ? "cstream: %d FAILED\n" : "cstream: ok\n", fails);
    return fails != 0;
}
