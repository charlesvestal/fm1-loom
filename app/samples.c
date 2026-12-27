/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* LOOM-8's user sample bank over USB-MIDI SysEx (tools/loom_samples.py): F0 7D 46 4C cmd args.. F7, the
 * the framing X0X's and Felucca's editors also speak, 7-bit bytes, data packed 7 to 8 (a byte of high bits, then up
 * to seven bytes).
 * One bank (slot 0), 200 KB over two flash windows (dsp/sample.h SMP_REG*); an offset is virtual, through the
 * windows end to end: a 2048-byte header (at 0xC1000), then the data.
 *   INFO        1                    -> "LOOM-8 <version>", 0 0 0 0 0 0
 *   SMP_BEGIN  11 slot               -> slot, rc     the bank's user samples vanish, its first sector is erased
 *   SMP_WRITE  12 slot off3 data     -> slot, off3, rc    256 bytes (packed) at off (>= 2048, 256-aligned) of the
 *                                       bank; a 4 KB boundary (a sector of a window) is erased first
 *   SMP_END    13 slot               -> slot, rc     the header staged by SMP_HDR checked (its CRC against the
 *                                       data in flash; no update record in the extra windows), written last:
 *                                       the commit
 *   SMP_ERASE  14 slot               -> slot, rc     the whole bank erased (54 sectors: a few seconds)
 *   SMP_INFO   15 [from]             -> 2, size KB (2 bytes, 7 bits each, low first), used KB (2), count, from, k,
 *                                       then samples from .. from + k - 1: name (0-terminated), rate (3), length
 *                                       in samples (3); k at most SB_INFO_K (ask again from from + k)
 *   SMP_HDR    16 slot part data     -> slot, part, rc    the header in parts of 320 bytes (packed), into RAM:
 *                                       parts 0..4 (the 1344 bytes used: 64 + 32 entries of 40)
 *   SMP_READ   17 slot off3 n2       -> slot, off3, rc, data    n bytes (1..224, 7 bits each, low first) of the bank
 *                                       from virtual offset off, packed: the header and the data as stored (the
 *                                       samples page reads a bank back to keep it as it is: app/web/samples/); rc 1
 *                                       offset, 4 the bank being written (no data)
 *   PING       25                    -> 0
 *   (PROF, SOUND and the card build's tests: development builds only, diag.h LOOM_DIAG; a release does not answer)
 *   PROF       26 part               -> part, count, then count 32-bit values (5 bytes each, 7 bits, low first): the
 *                                       profiler's running totals (tools/perf_read.py takes differences). part 0:
 *                                       the clock, the frames, engine.h's stages, the slowest block's stages, the
 *                                       load, voices, their cap, saws, guard trips, dropouts, the note-start
 *                                       check's steals; part 1: synth.h's synth_prof (each engine's time, both
 *                                       halves); part 2: each drum track's time; part 6: the mix's, the master's
 *                                       and the output's parts (engine.h PD_*: totals, then worst | max << 16 in
 *                                       permille of a block).
 *                                       part | 64: the slowest block starts again after this reply
 *   BENCH      27 k reps             -> k, count, name (0-terminated), runs, then 4 32-bit values (5 bytes each, as PROF):
 *                                       the fastest run, the median, the slowest, the samples a run (dsp/bench.h): the
 *                                       hardware profiler's kernel k timed in plat_cycles() (24 MHz) over reps runs
 *                                       (at most 64, and no longer than ~100 ms); k 127: only the count. A build with
 *                                       XY_BENCH=1 only (tools/hw_bench.py); the audio keeps running meanwhile
 *   SOUND      28 trk pre_lo pre_hi  -> trk, NPRESETS (2 bytes, 7 bits), the preset's engine, its name: factory preset
 *                                       pre (14 bits) put on track trk (0-based), which is selected (USB MIDI in
 *                                       plays it); pre past the table: only the count. tools/preset_prof.py
 *   USER_PUT   29 slot fmt2 data     -> slot, rc     a user preset (U1..U16: slot 0..15) as LOOM-8 saves one, in
 *                                       presets format fmt (2 bytes, 7 bits, low first; any this build loads, an
 *                                       older one made one now as the flash's: project.c user_preset_from), its
 *                                       bytes packed (preset_len(fmt) of them), saved at once. A preset pack is a
 *                                       .syx of these (tools/loom_presets.py). rc 1 slot or size, 5 no sound, 9 a
 *                                       newer format, 3 the save failed
 *   USER_NAMES 30 from              -> from, k, NUSER_PRESETS, then k names (0-terminated; "" an empty slot) of
 *                                       the user presets from .. from + k - 1, k at most 16 (the presets page:
 *                                       app/web/presets/)
 *   KIT_PUT    31 slot fmt2 data     -> slot, rc     a user kit (K1..K8: slot 0..7) as LOOM-8 saves one (KIT_LEN
 *                                       bytes from presets format 17, KIT_LEN16 before), packed; made this format's
 *                                       and saved (project.c kit_put). rc as USER_PUT's; 5 not a kit
 *   USER_GET   32 slot               -> slot, rc, fmt2, data    user preset slot as saved (packed); rc 1 none there
 *   KIT_GET    33 slot               -> slot, rc, fmt2, data    user kit slot the same (the presets page's export)
 *   KIT_NAMES  34                    -> NUSER_KITS, then their names (0-terminated; "" an empty kit)
 * rc: 0 ok, 1 size / offset, 2 erase, 3 write, 4 not begun (the bank is live), 5 header, 6 CRC, 7 no samples,
 * 8 an update record's mark ("AT" at 0xF06 of a sector in PLAT_XDATA1: the loader would erase it).
 * Every frame is answered (the tool waits for each). The erases and writes run with the interrupts off a
 * sector or a page at a time (the audio drops out while a bank is written): fm1-base's plat_data_erase /
 * plat_data_write (the data area and its extra windows); the bank is read in place (plat_data). Part of the app's
 * unity build, after ui.c; fm1-base hands it the SysEx frames it does not take (app_sysex). */
#define SB_HDR0 0x7D
#define SB_HDR1 0x46
#define SB_HDR2 0x4C
#include "dsp/bench.h"
enum { SB_INFO = 1, SB_BEGIN = 11, SB_WRITE, SB_END, SB_ERASE, SB_SINFO, SB_HDR, SB_READ, SB_PING = 25, SB_PROF, SB_BENCH, SB_SOUND,
       SB_UPUT, SB_UNAMES, SB_KPUT, SB_UGET, SB_KGET, SB_KNAMES, SB_CLOAD, SB_CPARAM, SB_CSTAT, SB_CCHECK, SB_CDRY, SB_CCHUNK, SB_CSTALL };
#define SB_PART 320u                                 /* SMP_HDR: a header part, bytes */
#define SB_NPART ((SMP_HDR_USED + SB_PART - 1u) / SB_PART)
#define SB_INFO_K 12u                                /* SMP_INFO: samples a reply (12 x 18 bytes at most) */
#define SB_READ_MAX 224u                             /* SMP_READ: bytes a reply (256 packed) */

/* the reply being made: F0 7D 46 4C cmd, then 7-bit bytes (rp_*), F7 added as it goes out */
static struct { uint8_t b[400]; uint32_t n; } rp;   /* (KIT_GET's: a kit packed, 367 B, and its head) */
/* the staged header (1344 bytes used) and a page of data live in project.c's io_buf (3840 B): a project is
 * never loaded or saved between the frames of an upload (a save in the middle spoils the staged header: the
 * END then fails and the tool says so) */
#define sb_hdr io_buf
#define sb_buf (io_buf + SMP_BANK_HDR)
typedef char sb_fits[(SMP_BANK_HDR + 256u <= sizeof io_buf && SB_NPART * SB_PART <= SMP_BANK_HDR &&
                      SB_INFO_K * (SMP_NAME + 6u) + 16u <= sizeof rp.b &&
                      10u + (SB_READ_MAX + 6u) / 7u * 8u <= sizeof rp.b) ? 1 : -1];
#if XY_BENCH
typedef char sb_bench_fits[BENCH_RAM_BYTES <= sizeof io_buf ? 1 : -1];
#endif
static uint8_t sb_open;                              /* begun: the bank is being written */

static void rp_start(uint32_t cmd)
{
    static const uint8_t head[5] = {0xF0, SB_HDR0, SB_HDR1, SB_HDR2};
    memcpy(rp.b, head, 4);
    rp.b[4] = (uint8_t)cmd;
    rp.n = sizeof head;
}
static void rp_byte(uint32_t v)                      /* one data byte (its low seven bits); room kept for the F7 */
{
    if (rp.n + 1u < sizeof rp.b)
        rp.b[rp.n++] = (uint8_t)(v & 0x7Fu);
}
static void rp_num(uint32_t v, uint32_t groups)      /* v in groups of seven bits, the lowest first */
{
    while (groups--) {
        rp_byte(v);
        v >>= 7;
    }
}
static void rp_text(const char *s, uint32_t max)     /* up to max characters, then a 0 */
{
    char b[TXT_MAX];
    s = txt(s, b);
    while (s && *s && max--)
        rp_byte((uint8_t)*s++);
    rp_byte(0);
}
static void rp_pack(const uint8_t *p, uint32_t n)   /* n bytes packed (rp_unpack's way: a byte of eighth bits first) */
{
    for (uint32_t g = 0; g < n; g += 7u) {
        uint32_t k = n - g < 7u ? n - g : 7u, hb = 0;
        for (uint32_t j = 0; j < k; j++)
            hb |= (uint32_t)(p[g + j] >> 7) << j;
        rp_byte(hb);
        for (uint32_t j = 0; j < k; j++)
            rp_byte(p[g + j]);
    }
}
static void rp_end(void)
{
    rp.b[rp.n++] = 0xF7;
    plat_sysex_send(rp.b, rp.n);
}
/* packed data: groups of up to eight bytes, the first carrying the eighth bits of the rest (bit k: its byte k);
 * returns the bytes made (at most cap) */
static uint32_t rp_unpack(const uint8_t *in, uint32_t nin, uint8_t *out, uint32_t cap)
{
    uint32_t made = 0;
    for (uint32_t g = 0; g < nin && made < cap; g += 8u) {
        uint32_t last = nin - g < 8u ? nin - g : 8u;
        for (uint32_t k = 1; k < last && made < cap; k++)
            out[made++] = (uint8_t)(in[g + k] | (in[g] >> (k - 1u) & 1u) << 7);
    }
    return made;
}
static uint32_t rp_arg(const uint8_t *a, uint32_t groups)   /* a number in groups of seven bits, the lowest first */
{
    uint32_t v = 0;
    for (uint32_t k = groups; k--;)
        v = v << 7 | a[k];
    return v;
}
static int sb_flash(void)                            /* the flash is there (fm1-base's data area and its windows) */
{
    for (int r = 0; r < SMP_NREG; r++)
        if (!plat_data(smp_reg_off(r)) || !plat_data(smp_reg_off(r) + smp_reg_size(r) - 1u))
            return 0;
    return 1;
}
static int sb_erase(uint32_t v)                      /* the 4 KB sector at virtual offset v (the audio silenced) */
{
    uint32_t off;
    return smp_reg_of(v, &off) < 0 ? -1 : plat_data_erase(off);
}
/* plat_data_write from io_buf: the flash programs only from the main RAM (felucca-bsp fm1_flash_policy.h FL_RAM_OK),
 * and io_buf lives in the cache RAM since c8b8558 (app.h LOOM_CR): every page through 256 bytes of main RAM. (Before
 * this, every bank write failed there: an upload, the installer's or the samples page's, erased the bank and left it
 * empty) */
static int sb_data_write(uint32_t off, const uint8_t *p, uint32_t n)
{
    static uint8_t bounce[256] __attribute__((aligned(4)));
    while (n) {
        uint32_t k = n < sizeof bounce ? n : (uint32_t)sizeof bounce;
        memcpy(bounce, p, k);
        if (plat_data_write(off, bounce, k))
            return -1;
        off += k;
        p += k;
        n -= k;
    }
    return 0;
}
static int sb_write(uint32_t v, const uint8_t *p, uint32_t n)   /* n bytes at v, inside one window */
{
    uint32_t off;
    int r = smp_reg_of(v, &off);
    if (r < 0 || n > smp_reg_off(r) + smp_reg_size(r) - off)
        return -1;
    return sb_data_write(off, p, n);
}
/* an update record's mark in the bank's data: "AT" at bytes 0xF06..0xF07 of a sector of the extra window (the
 * update loader erases a sector it takes for a record: base/bsp/loader/ldr_core.c) */
static int sb_record_mark(uint32_t len)
{
    for (int r = 1; r < SMP_NREG; r++)
        for (uint32_t s = 0; s < smp_reg_size(r); s += 0x1000u) {
            uint32_t v = smp_reg_v(r) + s + 0xF06u;
            const uint8_t *p = plat_data(smp_reg_off(r) + s + 0xF06u);
            if (v + 2u <= SMP_BANK_HDR + len && p && p[0] == 'A' && p[1] == 'T')
                return 1;
        }
    return 0;
}
static uint32_t sb_rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t sb_end(void)
{
    uint32_t len = sb_rd32(sb_hdr + 8), cnt = sb_hdr[6], crc;
    if (sb_rd32(sb_hdr) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(sb_hdr[4]) || sb_hdr[5] || !cnt || cnt > SMP_NENT ||
        len > SMP_BANK_SIZE - SMP_BANK_HDR || sb_rd32(sb_hdr + 16) != SMP_BANK_SIZE)
        return 5;
    if (smp_bank_crc(len, &crc) || crc != sb_rd32(sb_hdr + 12))
        return 6;
    if (sb_record_mark(len))
        return 8;
    if (sb_data_write(SMP_BANK_BASE, sb_hdr, SMP_ENT0 + cnt * SMP_ENT))
        return 3;
    sb_open = 0;
    return smp_user_scan() == (int)cnt ? 0u : 7u;
}

/* SMP_WRITE's work: 256 bytes (fewer at the end) at virtual offset off of an open bank -> its rc */
static uint32_t sb_page(uint32_t off, uint32_t len)
{
    if (!len || (off & 0xFFu) || off < SMP_BANK_HDR || off + len > SMP_BANK_SIZE)
        return 1;                                    /* (pages are 256-aligned, after the header, in the bank) */
    if (!sb_open || smp_user_count())
        return 4;                                    /* (not begun: the bank is live) */
    if (!sb_flash())
        return 3;
    if ((off & 0xFFFu) == 0u && sb_erase(off))      /* a sector's first page: the sector goes first. (A page
                                                      * never crosses a window: they are 4 KB aligned) */
        return 2;
    return sb_write(off, sb_buf, len) ? 3u : 0u;
}

/* a frame (between F0 and F7): 1 = ours, answered */
static int smp_frame(const uint8_t *p, uint32_t n)
{
    static const uint8_t ours[3] = {SB_HDR0, SB_HDR1, SB_HDR2};
    uint32_t rc = 0, i, cmd, na;
    const uint8_t *a;
    if (n < 4u || memcmp(p, ours, sizeof ours))
        return 0;
    cmd = p[3], a = p + 4, na = n - 4u;              /* the command, its arguments */
    rp_start(cmd);
    switch (cmd) {
    case SB_INFO: {
#if LOOM_CARD
        const char *nm = "LOOM-8 SD " APP_VERSION;   /* (the samples page sends the card build to its own page) */
#else
        const char *nm = "LOOM-8 " APP_VERSION;
#endif
        for (i = 0; nm[i] && i < 24u; i++)
            rp_byte((uint8_t)nm[i]);
        rp_byte(0);
        for (i = 0; i < 6u; i++)
            rp_byte(0);
        break;
    }
    case SB_PING:
        rp_byte(0);
        break;
#if LOOM_DIAG                                         /* (development builds only: diag.h) */
    case SB_PROF: {
        uint32_t part = na ? a[0] & 63u : 0u, v[2 + 2 * ENG_PROF_N + 7], nv = 0;
        _Static_assert(2 * ENG_PD_N <= 2 + 2 * ENG_PROF_N + 7, "part 6 fits the reply's values");
        if (part == 0u) {
            v[nv++] = plat_cycles();
            v[nv++] = eng_prof_frames;
            for (i = 0; i < ENG_PROF_N; i++)
                v[nv++] = eng_prof[i];
            for (i = 0; i < ENG_PROF_N; i++)
                v[nv++] = eng_prof_worst[i];
            v[nv++] = plat_cpu_pct();
            v[nv++] = eng_voices;
            v[nv++] = eng_voices_max;
            v[nv++] = eng_acid_lite_count;           /* (once brocade's saws under the guard; now the 303s' lite
                                                      * switches: engine.c ACID_LITE_ON) */
            v[nv++] = eng_guard_count;
            v[nv++] = plat_xruns();
            v[nv++] = synth_load_steals;
        } else if (part == 1u) {
            for (i = 0; i < 2u * SY_NPROF; i++)
                v[nv++] = synth_prof[i / SY_NPROF][i % SY_NPROF];
            for (i = 0; i < 3u; i++)
                v[nv++] = synth_vworst[i];
            if (na && (a[0] & 64u))
                synth_vworst[0] = 0;
        } else if (part == 2u) {
            for (i = 0; i < NTRK; i++)
                v[nv++] = eng_prof_drum[i];
        } else if (part == 5u) {                     /* the stacks: each one's bytes never used since the start (plat.h
                                                      * plat_stack_left: main, interrupts, the second core), then the
                                                      * least ever; -1 not measured (fm1.toml crash_history) */
            for (i = 0; i < 3u; i++)
                v[nv++] = (uint32_t)plat_stack_left((int)i);
            for (i = 0; i < 3u; i++)
                v[nv++] = (uint32_t)plat_stack_least_ever((int)i);
#if LOOM_TRACE
        } else if (part == 6u) {                     /* the detail (engine.h PD_*): the running totals, then each part's
                                                      * slowest-block and largest-block permille (worst | max << 16) */
            for (i = 0; i < ENG_PD_N; i++)
                v[nv++] = eng_pd[i];
            for (i = 0; i < ENG_PD_N; i++)
                v[nv++] = (uint32_t)eng_pd_worst[i] | (uint32_t)eng_pd_max[i] << 16;
#endif
        } else if (part == 4u) {                     /* the slowest block's voices (engine.h eng_vworst) */
            for (i = 0; i < NVOICE + 2u; i++)
                v[nv++] = eng_vworst[i];
#if LOOM_TRACE
        } else if (part == 3u) {                     /* the trace up to the slowest block, two values a word */
            for (i = 0; i < TRACE_N * TRACE_K / 2u; i++)
                v[nv++] = (uint32_t)trace_worst[0][2u * i] | (uint32_t)trace_worst[0][2u * i + 1u] << 16;
#endif
        }
        rp_byte(part);
        rp_byte(nv);
        for (i = 0; i < nv; i++)
            rp_num(v[i], 5);
        if (na && (a[0] & 64u))
            eng_prof_reset = 1;
        break;
    }
    case SB_SOUND: {
        uint32_t t = na ? a[0] : 0u, k = na > 2u ? (uint32_t)a[1] | (uint32_t)a[2] << 7 : 0x3FFFu;
        rp_byte(t);
        rp_num((uint32_t)NPRESETS, 2);
        if (t >= NTRK || k >= (uint32_t)NPRESETS) {
            rp_byte(127);
            rp_byte(0);
            break;
        }
        load_preset((int)t, (int)k);
        proj.trk_sel = (uint8_t)t;
        rp_byte(preset_eng((int)k));
        rp_text(preset_nm((int)k), SMP_NAME);
        break;
    }
#endif
    case SB_KPUT: {
        uint8_t b[KIT_LEN];
        const uint32_t k = na ? a[0] : 127u, fmt = na > 2u ? rp_arg(a + 1, 2) : 0u;
        const uint32_t nb = na > 3u ? rp_unpack(a + 3, na - 3u, b, sizeof b) : 0u;
        rc = (uint32_t)kit_put((int)k, b, fmt, nb);
        rp_byte(k);
        rp_byte(rc);
        if (!rc) {
            char t[12] = "K";
            s_cat(num_s(k + 1u, t + 1), T(_SAVED));
            ui_say(t, user_kit_name[k]);
        }
        break;
    }
    case SB_UGET: {
        user_preset_t u;
        const uint32_t k = na ? a[0] : 127u;
        rp_byte(k);
        if (user_preset_get((int)k, &u)) {
            rp_byte(1);
            break;
        }
        rp_byte(0);
        rp_num(PRESETS_FORMAT, 2);
        rp_pack((const uint8_t *)&u, sizeof u);
        break;
    }
    case SB_KGET: {
        uint8_t img[KIT_LEN];
        const uint32_t k = na ? a[0] : 127u;
        rp_byte(k);
        if (kit_load((int)k, img) < 0) {
            rp_byte(1);
            break;
        }
        rp_byte(0);
        rp_num(PRESETS_FORMAT, 2);
        rp_pack(img, KIT_LEN);
        break;
    }
#if LOOM_CARD && LOOM_DIAG
    /* the card build's tests on the FM-1 (tools/card_stat.py): a track's parameter set (track, parameter (two groups),
     * value: the simulator's "param"), the card's counts (cs_stat; argument bit 64 zeroes them after). Samples come
     * from the card's folder (clib.c), not loaded over USB */
    case SB_CSTALL: {                            /* the last main-loop passes past 80 ms (app.c card_stall_log) */
        const uint32_t n = card_stall_n < 4u ? card_stall_n : 4u;
        rp_byte((uint8_t)n);
        rp_num(card_frames_drawn, 5);            /* (the screen frames drawn so far) */
        rp_num(plat_ms(), 5);
        for (uint32_t k = card_stall_n - n; k != card_stall_n; k++) {
            const card_stall_t *g = &card_stall_log[k & 3u];
            const uint32_t v[] = {g->ms, g->gap, g->out, g->in[0], g->in[1], g->in[2], g->in[3]};
            for (i = 0; i < sizeof v / sizeof v[0]; i++)
                rp_num(v[i], 5);
        }
        break;
    }
    case SB_CCHUNK: {                            /* (slot, 0 its starts as stored / 1 as wanted): cse_chunks_dump, a
                                                  * part of 30 values from value 32 * the third argument */
        uint32_t v[4u * 40u + 8u];          /* (the flash use: 4 a slot; on the main loop's stack, 12 KB) */
        const int n = na > 1 && a[1] == 3 ? ms_debug(v)   /* (3: the multi engine's regions, lmulti.c ms_debug) */
                    : cse_chunks_dump(na > 0 ? a[0] : 0, na > 1 ? a[1] : 0, v, (int)(sizeof v / sizeof v[0]));
        const uint32_t from = na > 2 ? 30u * a[2] : 0u;
        uint32_t k = 0;
        rp_byte((uint8_t)n);
        for (uint32_t q = from; q < (uint32_t)n && k < 30u; q++, k++)
            rp_num(v[q], 5);
        break;
    }
    case SB_CDRY: {                              /* the last dry starts (app.c card_dry_log), oldest first */
        const uint32_t n = card_dry_n < 4u ? card_dry_n : 4u;   /* (5 x 14 numbers: the reply's 400 bytes) */
        rp_byte((uint8_t)n);
        for (uint32_t k = card_dry_n - n; k != card_dry_n; k++) {
            const card_dry_t *e = &card_dry_log[k & 3u];
            const uint32_t v[] = {e->stream, e->trk, e->ms, e->dry, e->frames, e->fmt, e->hpk, e->h0, e->head_n,
                                  e->base, e->hi, e->rd, e->fps, e->cap};
            for (i = 0; i < sizeof v / sizeof v[0]; i++)
                rp_num(v[i], 5);
        }
        break;
    }
#if FM1B_SD_CHECK
    case SB_CCHECK: {                            /* (1 start, 0 stop, 2 the counts only) the read stream's check (app.c) */
        uint32_t v[13];
#if FM1B_SD_PROF
        if (na >= 5u && a[0] == 3u) {              /* (3: the bench: random, k, n / 8, hw CRC) */
            extern void ck_bench(uint32_t rnd, uint32_t k, uint32_t n, uint32_t hw, uint32_t *o);
            memset(v, 0, sizeof v);
            ck_bench(a[1], a[2], a[3] * 8u, a[4], v);
            rp_byte(13);
            for (i = 0; i < 13u; i++)
                rp_num(v[i], 5);
            break;
        }
#endif
#if FM1B_SD_PROF && FM1B_USB_DRIVE
        if (na && a[0] == 4u) {                    /* (4: the bench of the last USB drive found: app.c drive_bench) */
            extern uint32_t drive_bench_o[2][13], drive_bench_n;
            rp_byte(27);
            rp_num(drive_bench_n, 5);
            for (i = 0; i < 26u; i++)
                rp_num(drive_bench_o[i / 13u][i % 13u], 5);
            break;
        }
#endif
        if (na && a[0] < 2u)
            ck_start(a[0]);
        ck_counts(v);
        rp_byte(10);
        for (i = 0; i < 10u; i++)
            rp_num(v[i], 5);
        break;
    }
#endif
    case SB_CPARAM: {                            /* (track, parameter in two groups of seven bits, value) */
        const uint32_t pi = na > 2u ? rp_arg(a + 1, 2) : 0u;
        if (na < 4u || a[0] >= NALLTRK || pi >= NTP) {
            rp_byte(1);
            break;
        }
        proj.trk[a[0]].par[pi] = a[3];
        engine_set((int)a[0], (int)pi, a[3]);
        rp_byte(0);
        break;
    }
    case SB_CSTAT: {
        extern volatile uint32_t cs_held_frames;
        efx_mask_t m = {0};
        uint32_t noring = 0, used = 0;
        synth_cs_mark(&m);
        for (i = 0; i < EFX_NW; i++)
            used += (uint32_t)__builtin_popcount(m.w[i] | efx_send_used.w[i]);
        for (i = 0; i < NCS; i++)
            noring += smp_cs[i].src && !smp_cs[i].cap;
        uint32_t cuts = 0;
        plat_sd_info_t si;
        plat_sd_info(&si);
        for (i = 0; i < SMP_NUSER; i++)
            cuts += csc_slot[i] ? csc_slot[i]->n : 0u;
        int32_t jobs[8];
        extern void cse_jobs(int32_t *o);
        cse_jobs(jobs);
        uint32_t pr[8];
        extern void csc_prof(uint32_t *o);
        csc_prof(pr);
        plat_usb_audio_stats_t ua;               /* (USB audio: the computer recording, card_stat's u_ fields) */
        plat_usb_audio_stats(&ua);
        uint32_t ud[10] = {0};                   /* (the card's drive, then the USB drive's counters: card_stat's ud_) */
#if FM1B_USB_DRIVE
        ud[0] = (uint32_t)plat_drive();
#if FM1B_SD_PROF || FM1B_UD_PROF
        plat_drive_stats(ud + 1);
#endif
#endif
        const uint32_t v[] = {plat_cycles(), cs_stat.reads, cs_stat.secs, cs_stat.rd_sum, cs_stat.rd_worst,
                              cs_stat.gap_worst, cs_stat.dry, cs_stat.pumps, (uint32_t)card_streaming(),
                              (uint32_t)plat_xruns(), noring, used, EFX_NB, cs_play_t, cs_play_n, cuts,
                              (uint32_t)(cse_cuts_rc() + 64), (uint32_t)cse_free_sectors(), si.khz, si.crc_errors,
                              si.retries, si.timeouts, cs_stat.shared, cs_stat.frame_worst,
                              si.why[SD_WHY_TOKEN], si.why[SD_WHY_SILENT], si.token, card_dry_start,
                              (uint32_t)jobs[0], (uint32_t)jobs[1], (uint32_t)jobs[2], (uint32_t)jobs[3],
                              pr[1], pr[2], pr[3], pr[4], pr[5], pr[6], pr[7],
                              (uint32_t)jobs[4], (uint32_t)jobs[5], (uint32_t)jobs[6], (uint32_t)jobs[7],
                              plat_flash_held(), ua.in_packets, ua.in_underruns, ua.in_overruns, ua.in_missed,
                              ua.in_stalls, ua.in_alt, (uint32_t)(cse_load_rc() + 1000), cs_held_frames,
                              si.hs, si.slow_us, si.slow_ms, si.lend_us, si.lend_ms, plat_ms(),
                              si.stops, si.stop_late, si.stop_bad, si.stop_raw, si.why[SD_WHY_GARBLED],
                              ud[0], ud[1], ud[2], ud[3], ud[4], ud[5], ud[6], ud[7], ud[8], ud[9]};
        rp_byte(sizeof v / sizeof v[0]);
        for (i = 0; i < sizeof v / sizeof v[0]; i++)
            rp_num(v[i], 5);
        if (na && (a[0] & 64u)) {
            memset(&cs_stat, 0, sizeof cs_stat);
            card_dry_start = 0;
            cs_play_t = cs_play_n = 0;
        }
        break;
    }
#endif
    case SB_KNAMES:
        rp_byte(NUSER_KITS);
        for (i = 0; i < NUSER_KITS; i++)
            rp_text(user_kit_name[i], NAME_LEN - 1);
        break;
    case SB_UNAMES: {
        const uint32_t from = na ? a[0] : 0u, left = from < NUSER_PRESETS ? NUSER_PRESETS - from : 0u;
        const uint32_t k = left < 16u ? left : 16u;
        rp_byte(from);
        rp_byte(k);
        rp_byte(NUSER_PRESETS);
        for (i = 0; i < k; i++)
            rp_text(user_name[from + i], NAME_LEN - 1);
        break;
    }
    case SB_UPUT: {
        uint8_t b[128];
        const uint32_t k = na ? a[0] : 127u, fmt = na > 2u ? rp_arg(a + 1, 2) : 0u;
        const uint32_t nb = na > 3u ? rp_unpack(a + 3, na - 3u, b, sizeof b) : 0u;
        rc = (uint32_t)user_preset_put((int)k, b, fmt, nb);
        rp_byte(k);
        rp_byte(rc);
        if (!rc) {                               /* (said: where it went, its name) */
            char t[12] = "U";
            s_cat(num_s(k + 1u, t + 1), T(_SAVED));
            ui_say(t, user_name[k]);
        }
        break;
    }
#if XY_BENCH
    case SB_BENCH: {   /* (io_buf lent to the kernels: free between frames, as the upload's staging) */
        uint32_t k = na ? a[0] : 127u, reps = na > 1u ? a[1] : 16u, t[64], nr = 0, start, v[4], j;
        volatile float sink;
        rp_byte(k);
        rp_byte((uint32_t)bench_count());
        if (k >= (uint32_t)bench_count())
            break;
        reps = reps < 1u ? 1u : reps > 64u ? 64u : reps;
        bench_prep((int)k, io_buf);
        sink = bench_run((int)k);                    /* (the first run warms the caches; not counted) */
        start = plat_cycles();
        while (nr < reps && plat_cycles() - start < 2400000u) {
            uint32_t t0 = plat_cycles();
            sink = bench_run((int)k);
            t[nr++] = plat_cycles() - t0;
        }
        (void)sink;
        for (i = 1; i < nr; i++)                     /* (sorted: a few dozen) */
            for (j = i; j > 0u && t[j - 1u] > t[j]; j--) {
                uint32_t x = t[j];
                t[j] = t[j - 1u];
                t[j - 1u] = x;
            }
        v[0] = t[0], v[1] = t[nr / 2u], v[2] = t[nr - 1u], v[3] = BENCH_N;
        rp_text(bench_name((int)k), SMP_NAME);
        rp_byte(nr);
        for (i = 0; i < 4u; i++)
            rp_num(v[i], 5);
        break;
    }
#endif
    case SB_SINFO: {
        uint32_t from = na ? a[0] : 0u, used = (smp_user_bytes() + 1023u) / 1024u, cnt = (uint32_t)smp_user_count(), k;
        k = from < cnt ? cnt - from : 0u;
        k = k > SB_INFO_K ? SB_INFO_K : k;
        rp_byte(2);
        rp_num(SMP_BANK_SIZE / 1024u, 2);
        rp_num(used, 2);
        rp_byte(cnt);
        rp_byte(from);
        rp_byte(k);
        for (i = from; i < from + k; i++) {
            const smp_t *sm = smp_entry((int)i);     /* (every entry: the factory set's too) */
            rp_text(sm->name, SMP_NAME);
            rp_num(sm->rate, 3);
            rp_num(sm->n, 3);
        }
        break;
    }
#if LOOM_CARD
    case SB_BEGIN: case SB_ERASE: case SB_WRITE: case SB_READ: case SB_HDR: case SB_END:
        rp_byte(na ? a[0] : 0u);
        rp_byte(4);                                  /* (the card build: the bank holds the card samples' starts) */
        break;
#else
    case SB_BEGIN: case SB_ERASE:
        if (na < 1u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        if (!sb_flash()) {
            rp_byte(2);
            break;
        }
        smp_user_drop();                             /* nothing may read the bank from here */
        sb_open = 1;
        {
            uint32_t sectors = cmd == SB_ERASE ? SMP_BANK_SIZE / 0x1000u : 1u;   /* (BEGIN: the header's) */
            for (uint32_t sec = 0; sec < sectors && rc == 0u; sec++)
                if (sb_erase(sec * 0x1000u))
                    rc = 2;
        }
        if (cmd == SB_ERASE) {
            sb_open = 0;
            ui_say(T(SAMPLES), T(user_bank_erased));
        }
        rp_byte(rc);
        break;
    case SB_WRITE:
        if (na < 5u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        rp_num(rp_arg(a + 1, 3), 3);                 /* (the offset, back as it came) */
        rp_byte(sb_page(rp_arg(a + 1, 3), rp_unpack(a + 4, na - 4u, sb_buf, 256u)));
        break;
    case SB_READ: {
        uint32_t off, len, j;
        if (na < 6u || a[0] != 0u)
            return 1;
        off = rp_arg(a + 1, 3);
        len = rp_arg(a + 4, 2);
        rp_byte(a[0]);
        rp_num(off, 3);
        if (!len || len > SB_READ_MAX || off >= SMP_BANK_SIZE || !sb_flash())
            rc = 1;
        else if (sb_open)
            rc = 4;
        rp_byte(rc);
        if (rc)
            break;
        if (len > SMP_BANK_SIZE - off)
            len = SMP_BANK_SIZE - off;
        for (i = 0; i < len; i += 7u) {              /* packed 7 to 8, as the pages come (a byte at a time through
                                                      * the windows: a run may cross from one into the next) */
            uint8_t g[7], m = 0;
            for (j = 0; j < 7u && i + j < len; j++) {
                uint32_t fo;
                const uint8_t *p = smp_reg_of(off + i + j, &fo) < 0 ? 0 : plat_data(fo);
                g[j] = p ? *p : 0xFFu;
                m |= (uint8_t)((g[j] >> 7) << j);
            }
            rp_byte(m);
            for (uint32_t k = 0; k < j; k++)
                rp_byte(g[k]);
        }
        break;
    }
    case SB_HDR: {
        uint32_t part;
        if (na < 2u || a[0] != 0u || a[1] >= SB_NPART)
            return 1;
        part = a[1];
        if (part == 0u)
            for (i = 0; i < SB_NPART * SB_PART; i++)
                sb_hdr[i] = 0;
        rp_unpack(a + 2, na - 2u, sb_hdr + part * SB_PART, SB_PART);
        rp_byte(a[0]);
        rp_byte(part);
        rp_byte(0);
        break;
    }
    case SB_END:
        if (na < 1u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        rc = !sb_flash() ? 3u : !sb_open ? 4u : sb_end();
        rp_byte(rc);
        if (!rc) {
            char t[16];
            char *e = t;
            int c = smp_user_count();
            if (c >= 10)
                *e++ = (char)('0' + c / 10);
            *e++ = (char)('0' + c % 10);
            for (const char *w = c == 1 ? " sample" : " samples"; *w; w++)
                *e++ = *w;
            *e = 0;
            ui_say(T(LOADED), t);
        }
        break;
#endif
    default:
        return 0;                                    /* not ours */
    }
    rp_end();
    return 1;
}
