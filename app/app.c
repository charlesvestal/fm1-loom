/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 on fm1-base: the app's unity build (compiled into fm1-base's device/unity.c after the platform, and into its
 * simulator host/plat_host.c) and the glue between fm1-base's contract (app.h) and LOOM-8's parts: its drawing
 * (gfx_loom.c), the engine (engine.c, cuts.c; the DSP and the sequencer in dsp/ and seq/, their own -O2 units), the project
 * (project.c), the pages (pages.c), the input (ui.c), the user sample bank over USB (samples.c), and on the FM-1 its
 * platform extras (plat_loom.c: the second core, the profiler's clock, the supplies). */
#include "res.c"                                    /* the resource region's sections (fm1-base plat_res) */
#include "gfx_loom.c"
#include "engine.c"
#include "cuts.c"
#include "project.c"
#include "pages.c"
#include "ui.c"
#include "midicc.c"
#if LOOM_CARD
extern cs_stream_t smp_cs[NCS];                       /* (dsp/synth.c: the voices' and the kits' streams) */
extern volatile uint32_t cs_play_t, cs_play_n;        /* (dsp/synth.c: measuring) */
#include "lcard.c"                                    /* the card build: fm1-base's card samples (lib/cards) as LOOM-8's */
#endif
#include "samples.c"
#ifdef PLAT_WEB
#include "render.c"                                   /* the WAV export page's render (the browser build only) */
#endif
#ifndef PLAT_HOST
#include "plat_loom.c"
#else
static uint32_t render_t0(void);
static uint32_t render_pct(uint32_t t0, uint32_t n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void work_begin(void);
static int work_end(uint32_t n);
#endif
static int load_force = -1;             /* the script's "load N": the guard sees N %, -1 measured (host.c) */
#endif

_Static_assert(OBJ_NOBJ == 26 && OBJ_PROJ0 == 2, "the store map lists every object (APP_STORE_MAP)");
_Static_assert(SMP_REG0 >= 0xC1000u && SMP_REG0 + SMP_REG0_SIZE <= 0xDC000u && SMP_REG0 >= PLAT_DATA_LO,
               "the user sample bank's first window between the project slots and the panel calibration");
_Static_assert(SMP_REG1 == PLAT_XDATA1_LO && SMP_REG1 + SMP_REG1_SIZE == PLAT_XDATA1_HI,
               "the user sample bank's other window: fm1-base's extra window XDATA1, whole (plat.h)");
_Static_assert(PLAT_XDATA0_LO == PLAT_XDATA0_HI, "no XDATA0: the app area reaches 0x97000 (fm1.toml app_end)");
_Static_assert(SMP_HDR_USED <= SMP_BANK_HDR, "the bank's entries fit its header");

/* no store object (the calibration, the presets, the projects: APP_STORE_MAP, two sectors each) in a window of the
 * sample bank: nothing else writes there (checked at every start; the store's own checks are fm1-base's) */
static int store_clear_of_bank(void)
{
    static const uint32_t map[OBJ_NOBJ] = APP_STORE_MAP;
    for (int o = 0; o < OBJ_NOBJ; o++)
        for (int r = 0; r < SMP_NREG; r++)
            if (map[o] + 0x2000u > smp_reg_off(r) && map[o] < smp_reg_off(r) + smp_reg_size(r))
                return 0;
    return 1;
}

/* the lights: LOOM-8's (the unlit buttons glowing, keys dim, PLAY green or red) on fm1-base's plat_lights */
void loom_lights(uint32_t buttons, uint32_t keys, int glow, uint32_t dim_keys, int red)
{
    uint32_t play = 1u << B_PLAY, b = buttons, dim = glow ? ((1u << NB) - 1u) & ~buttons : 0u;
    if (!red) {                                     /* PLAY's green LED, unless recording */
        b = (b & ~play) | (buttons & play ? LED_PLAY_GREEN : 0u);
        dim = (dim & ~play) | (dim & play ? LED_PLAY_GREEN : 0u);
    }
    plat_lights(b, keys, dim, dim_keys & ~keys, glow || dim_keys ? 2 : 0);
}

/* what the resource region holds (res.c), found again: before the splash, and by app_ui_init (the installer may have
 * written the region since: it stops the sound first, and starts the screen again after) */
static void res_load(void)
{
    loom_l = res_data(RES_TAG('L', 'F', 'L', '1'), LFONT_L_LEN);
    synth_wt = (const int8_t *)res_data(RES_TAG('W', 'T', 'B', '1'), synth_wt_len);
}

/* ---- the contract */
#if LOOM_CARD
static uint8_t boot_none;                           /* the flash had no project at power-on (card_up) */
#endif
void app_init(void)
{
#ifndef PLAT_HOST
    plat_loom_init();
    if (plat_cache_ram()->status != PLAT_CR_OK)    /* its test failed: the objects there (app.h LOOM_CR) are not RAM.
                                                    * A crash (its record says where): two of them start safe mode */
        __builtin_trap();
#endif
#if LOOM_CARD
    lcard_init();                                   /* the card build: the slots' starts in the bank's windows (silent
                                                     * until the card is read: app_ui_init) */
#else
    {   /* the user bank, read in place through its windows (none without the flash, or over a store object) */
        const uint8_t *reg[SMP_NREG];
        int ok = store_clear_of_bank();
        for (int r = 0; r < SMP_NREG; r++)
            reg[r] = ok ? plat_data(smp_reg_off(r)) : 0;
        smp_user_attach(reg);
#ifdef PLAT_HOST
        if (!ok) {
            printf("the sample bank's windows overlap a store object (APP_STORE_MAP)\n");
            exit(2);
        }
#endif
    }
    smp_user_scan();                                /* (an empty or torn bank: no user samples) */
#endif
#if FM1B_SD
    d909_card_get = lcard_909;                      /* the 909 cymbals: packed files on the card, kept whole (lcard.c) */
#else
    d909_res_get = res_samples;                     /* the 909 cymbals' samples: the resource region (fm1.toml) */
#endif
    project_load(project_last_slot());              /* the slot used last; defaults when nothing (or another format) is saved */
#if LOOM_CARD
    boot_none = !project_exists(proj_slot);         /* (nothing in the flash: the card may have it, card_up) */
#endif
    presets_load();
    engine_init(&pats, proj_par);
    project_apply();
#ifndef PLAT_HOST
    if (!DEBUG_BUILD)                               /* a release: two cores, unless the second was given up */
        proj.one_core = (uint8_t)(plat_cpu2_barred() != 0);
    else if (plat_cpu2_barred() && !proj.one_core) {     /* it crashed (or was given up) with two cores: one from now on */
        proj.one_core = 1;
        project_save(proj_slot);                    /* written now, on one core, the project as it loaded;
                                                     * Setup > 2nd core turns it back on */
    }
    if (!proj.one_core && plat_cpu2_set(1) == 0)  /* the second core: at power-on, before the audio and the timers */
        engine_set_core2(plat_cpu2_run, plat_cpu2_wait);   /* (fm1-base's: a failure of it restarts the FM-1) */
#else
    engine_set_core2(plat_cpu2_run, plat_cpu2_wait);
#endif
}

void app_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t t0 = render_t0(), pct;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    int wl;
    work_begin();                                   /* (the simulator's count of the block's work: host.c) */
#endif
    engine_render(lr, n, gain_q12);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    wl = work_end(n);
#endif
    pct = render_pct(t0, n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (wl >= 0)
        pct = (uint32_t)wl;
#endif
#ifdef PLAT_HOST
#ifdef PLAT_WEB
    pct = load_force >= 0 ? (uint32_t)load_force : 0u;   /* a browser's timing is not the FM-1's */
#else
    pct = load_force >= 0 ? (uint32_t)load_force : pct;
#endif
#endif
    engine_load(pct);                               /* the overload guard's input */
}

void app_panic(void)
{
    engine_transport(0);
    engine_panic();
}
#if LOOM_CARD
#define CARD_CACHE_NB 2                             /* pool blocks lent to the card's sector cache while it starts (4 KB:
                                                     * 7 sectors and their tags; its start's reads 3,008 -> ~700 with
                                                     * 8, 2026-12-11) */
/* a computer reading the card's files (the export page: a project's samples; base files.c): the card's sector cache
 * lent pool blocks while it does (its folders and the FAT read once, not for every file: ~30 ms a file before), taken
 * back two seconds after its last request (card_files_unlend, the main loop) */
#define CF_CACHE_NB 5                               /* (16 sectors and their tags: fm1-base sd_fs.c SDC_MAX) */
static int8_t cf_lent = -1;
static uint32_t cf_lent_t;
void app_card_files_lend(void)
{
    uint32_t f;
    cf_lent_t = plat_ms();
    if (cf_lent >= 0 || seq.playing)
        return;
    f = plat_lock();
    cf_lent = (int8_t)synth_cs_lend(SY, CF_CACHE_NB);
    plat_unlock(f);
    if (cf_lent >= 0)
        plat_sd_cache(efx_pool[cf_lent], CF_CACHE_NB * sizeof efx_pool[0]);
}
static void card_files_unlend(void)
{
    uint32_t f;
    if (cf_lent < 0 || (plat_ms() - cf_lent_t < 2000u && !seq.playing))
        return;
    plat_sd_cache(0, 0);
    f = plat_lock();
    synth_cs_unlend(cf_lent, CF_CACHE_NB);
    plat_unlock(f);
    cf_lent = -1;
}
static void card_up(void)                           /* the card (or the USB drive) started: its files read, as at boot */
{
    uint32_t f = plat_lock();
    const int lent = synth_cs_lend(SY, CARD_CACHE_NB);   /* (none free: the start as before, uncached) */
    plat_unlock(f);
    if (lent >= 0)
        plat_sd_cache(efx_pool[lent], CARD_CACHE_NB * sizeof efx_pool[0]);
    theme_card_clear();
    k_th = 0;
    if (plat_sd_start() == 0)                       /* the card: the slots' files (main loop from here: docs/SD.md) */
    {
        if (lproj_mount() && boot_none && !ui_dirty()) {   /* the flash held no project (an install of the other build
                                                     * erases its data), the card does: the one saved last, as at
                                                     * power-on, while nothing has been changed since */
            engine_transport(0);
            engine_panic();
            project_load(project_last_slot());
            after_load();
        }
        boot_none = 0;
        cse_check();
        clib_scan();
        lcard_boot();                               /* (the project's samples: its table) */
        theme_card_mount();
    } else
        cse_gone();
    plat_sd_cache(0, 0);
    if (lent >= 0) {
        f = plat_lock();
        synth_cs_unlend(lent, CARD_CACHE_NB);
        plat_unlock(f);
    }
}
static void card_theme_tick(uint32_t now)                   /* (the knob at rest, with the drive free) */
{
    if (card_theme_pending && plat_sd_state() == 1 && !seq.playing && !card_streaming() &&
        now - card_theme_turn >= THEME_SETTLE_MS) {
        theme_t next = {0};
        card_theme_pending = 0;
        if (!theme_card_file(card_theme_cursor, &next))
            say_no("BAD THEME", "Check file");        /* (the next turn can pass this name) */
        else {
            const int saved = theme_card_save_id(card_theme_cursor);
            theme_card_apply(card_theme_cursor, &next);
            card_theme_cursor[0] = 0;
            k_th = 0;                                /* (the same address, another palette) */
            if (saved) {
                theme_set(THEME_CARD);
                mark_dirty();
            } else {
                card_theme_unsaved = 1;
                say_no("THEME", "Loaded, not saved"); /* (the project and the saved name are left as they were) */
            }
        }
    }
}
static void card_down(void)                         /* the card gone (the USB drive pulled, the drive changed) */
{
    theme_card_clear();
    k_th = 0;
    lproj_gone();
    cse_gone();
    plat_sd_stop();
}
#endif
#if FM1B_USB_DRIVE
/* SETTINGS' USB PORT (standard: a computer's device; host) and, with host, CARD: the m-card (the port hosts a USB-MIDI
 * device) or a USB drive (the card; fm1.toml usb_drive, base plat_drive_*). The FM-1 starts as a computer's device all
 * the same (the installer, the card files): the host starts DRIVE_GRACE_MS later if no computer set it up meanwhile. A
 * drive found, its files are read as a card's at boot; pulled, its samples go silent */
#define DRIVE_GRACE_MS 3000u
static uint32_t drive_wait;                         /* plat_ms | 1 of the start, while the grace runs */
static int want_host(void) { return (proj.rsv[9] & (USB_HOST_ON | DRIVE_USB)) != 0; }
static int want_drive(void) { return (proj.rsv[9] & DRIVE_USB) != 0; }
static void port_host(void)                         /* the port a host now: the drive's, or the MIDI devices' */
{
    if (want_drive())
        plat_drive_select(PLAT_DRIVE_USB);
    else
        plat_usb_host(1);
}
static void drive_found(void);
void app_usb_port(void)                             /* USB PORT or CARD changed (ui.c): applied at once */
{
    drive_wait = 0;
    if (want_drive() != (plat_drive() == PLAT_DRIVE_USB)) {
        card_down();
        plat_drive_select(want_drive() ? PLAT_DRIVE_USB : PLAT_DRIVE_MCARD);   /* (the m-card's: the host off) */
        if (!want_drive())
            card_up();
        else if (plat_drive_usb())
            drive_found();                          /* (a drive the host found while CARD was the m-card: no second
                                                     * message comes for it) */
    } else if (!want_drive() && plat_sd_state() != 1)
        card_up();                                  /* (CARD was the drive, never looked for: a computer on the port since
                                                     * the start; the m-card not read yet) */
    if (!want_drive())
        plat_usb_host(want_host());
}
#if FM1B_SD_PROF && FM1B_SD_CHECK
/* a test build's bench of each USB drive found (no computer on the port meanwhile): 64 reads of 16 blocks in a row,
 * then 64 single blocks at random places; card_stat.py drivebench reads them once the port is a computer's again */
uint32_t drive_bench_o[2][13], drive_bench_n;
void ck_bench(uint32_t rnd, uint32_t k, uint32_t n, uint32_t hw, uint32_t *o);
/* and on the drive itself, /usbbench.txt (card_stat.py drivebench --file F): the bench, then the drive's counters
 * (plat_drive_stats), the file written again every 10 s while nothing plays. Raw numbers, fm1_ticks (24 a us) */
static char *db_num(char *p, uint32_t v)
{
    char t[10];
    int n = 0;
    do
        t[n++] = (char)('0' + v % 10u);
    while ((v /= 10u) != 0 && n < 10);
    *p++ = ' ';
    while (n)
        *p++ = t[--n];
    return p;
}
static void drive_file(void)
{
    static char b[400];
    uint32_t st[9];
    char *p = b;
    FIL f;
    UINT w;
    plat_drive_stats(st);
    for (int r = 0; r < 3; r++) {
        static const char *const NAME[3] = {"seq16", "rand1", "stats"};
        for (const char *s = NAME[r]; *s; s++)
            *p++ = *s;
        for (int i = 0; i < (r < 2 ? 13 : 9); i++)
            p = db_num(p, r < 2 ? drive_bench_o[r][i] : st[i]);
        *p++ = '\n';
    }
    if (f_open(&f, "/usbbench.txt", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
        f_write(&f, b, (UINT)(p - b), &w);
        f_close(&f);
    }
}
static void drive_bench(void)
{
    memset(drive_bench_o, 0, sizeof drive_bench_o);
    ck_bench(0, 16, 64, 0, drive_bench_o[0]);
    ck_bench(1, 1, 64, 0, drive_bench_o[1]);
    drive_bench_n++;
    drive_file();
}
#endif
static void drive_found(void)                       /* a USB drive on the host, CARD the drive: the card */
{
    card_up();
#if FM1B_SD_PROF && FM1B_SD_CHECK
    if (plat_sd_state() == 1)
        drive_bench();                      /* (a test build: the USB port the drive's, card_stat.py reads them later) */
#endif
    if (plat_sd_state() == 1)
        say_bb(S_USB_DRIVE, S_READY);
    else
        say_no_bs(S_USB_DRIVE, plat_sd_what(plat_sd_state()));
}
static void drive_poll(void)
{
    static uint32_t no_pc;                          /* plat_ms | 1 since no computer is on the port (CARD on USB drive,
                                                     * the port still a device) */
    int m;
    if (drive_wait && plat_ms() - drive_wait >= DRIVE_GRACE_MS) {
        drive_wait = 0;
        if (!plat_usb_session())
            port_host();
        else
            say_no_bb(S_USB_HOST, S_ON_A_COMPUTER);   /* (the computer unplugged: the host started, below) */
    }
    if (!drive_wait && want_host() && plat_drive() != PLAT_DRIVE_USB && plat_usb_host_state() == USBH_OFF) {
        if (plat_usb_alive())                    /* (a computer at boot, then unplugged: the drive looked for once */
            no_pc = 0;                              /* none has been on the port for the grace; 2026-12-11: CARD had */
        else if (!no_pc)                            /* to be set to m-card and back) */
            no_pc = plat_ms() | 1u;
        else if (plat_ms() - no_pc >= DRIVE_GRACE_MS) {
            no_pc = 0;
            port_host();
        }
    }
#if FM1B_SD_PROF && FM1B_SD_CHECK
    {   /* (a test build: the counters to the drive's file every 10 s while nothing plays) */
        static uint32_t last;
        if (plat_drive() == PLAT_DRIVE_USB && plat_sd_state() == 1 && drive_bench_n && !seq.playing &&
            !card_streaming() && plat_ms() - last >= 10000u) {
            last = plat_ms();
            drive_file();
        }
    }
#endif
    m = plat_usb_host_msg();
    if (plat_usb_lost())                            /* (a MIDI device's session over: the notes its keys held) */
        for (int t = 0; t < NTRK; t++)
            engine_keys_off(t);
    {
        extern volatile uint8_t synth_cs_big;   /* (synth.c: the pump's 16-sector buffer, the drive's only) */
        synth_cs_big = plat_drive() == PLAT_DRIVE_USB;
    }
    {   /* the host's messages, CARD either way: a MIDI device plays (one device at a time); CARD the USB drive, a drive
         * found is the card and a session lost with the card up is the drive's */
        static const uint16_t MSG[][2] = {{BPE_NULL, BPE_NULL}, {S_USB_HOST, S_PLUG_IN_A_DEVICE}, {BPE_NULL, BPE_NULL}, {S_USB_MIDI, S_CONNECTED}, {S_NOT_SUPPORTED, S_NOT_MIDI_OR_A_DRIVE}, {S_NOT_SUPPORTED, S_A_LOW_SPEED_DEVICE}, {S_USB_MIDI, S_LOST}, {S_USB_DRIVE, S_SET_CARD_TO_USB_DRIVE}};
        const int drv = plat_drive() == PLAT_DRIVE_USB;
        if (drv && m == USBH_MSG_DRIVE) {
            drive_found();
        } else if (drv && m == USBH_MSG_LOST && plat_sd_state() == 1) {
            card_down();
            say_no_bb(S_USB_DRIVE, S_LOST);
        } else if (m > USBH_MSG_NONE && m <= USBH_MSG_DRIVE && MSG[m][0] != BPE_NULL) {
            if (m == USBH_MSG_MIDI || m == USBH_MSG_ON)
                say_bb(MSG[m][0], MSG[m][1]);
            else
                say_no_bb(MSG[m][0], MSG[m][1]);
        }
    }
}
#endif
void app_ui_init(void)                              /* boot; again after an update that did not happen, a restore */
{
    res_load();
#if FM1B_USB_DRIVE
    if (want_drive()) {                             /* the USB drive: looked for after the grace (drive_poll) */
        if (plat_drive() == PLAT_DRIVE_USB)
            card_up();                              /* (again after a restore: the drive already the card) */
        else {
            card_down();
            drive_wait = plat_ms() | 1u;
        }
    } else {
        card_up();
        if (want_host() && plat_usb_host_state() == USBH_OFF)
            drive_wait = plat_ms() | 1u;            /* (the m-card, and the host for MIDI devices after the grace) */
    }
#elif LOOM_CARD
    card_up();
#endif
#if FM1B_MAPPS
    const int was = project_return();               /* (back from an m-app: the project as it was left) */
    ui_init();
    if (was >= 0)
        ui.dirty = (uint8_t)was;
#else
    ui_init();
#endif
}
#if LOOM_CARD
/* every pass of the main loop: the voices' streams filled from the card, the most urgent first (card.c), a few reads
 * at a time (the screen's transfers between) */
#ifndef CS_PUMP_SEC
#define CS_PUMP_SEC 16u
#endif
#define CS_SCREEN_LEAD 0.06f                        /* a stream with less than this ready puts the screen off (s) */
#define CS_SCREEN_OFF_MS 250u                       /* for this long at most */
#ifndef CS_SCREEN_EVERY_MS
#define CS_SCREEN_EVERY_MS 33u                      /* while a card sample sounds, the screen draws this often at most: each
                                                     * frame holds the card off for 15 to 35 ms, and ends its open read
                                                     * (100 until 2026-12-08: 5.5 frames a second; 33 after the night's
                                                     * fixes: 20 a second, the user's project still clean) */
#endif
#ifndef CS_SCREEN_SHARE
#define CS_SCREEN_SHARE 2u                          /* ... and at least this many times the last frame's time apart: under
                                                     * a heavy render a frame takes 70 ms, and ten a second left the card
                                                     * a third of the main loop (six DD4 slices: 270 KB/s, short); 2 since 2026-12-08 */
#endif
uint32_t card_dry_start;                            /* dry frames in a start's first 100 ms (card_stat) */
/* (measuring) main-loop passes past 50 ms: the gap, the part outside app_loop (screen, keys, the rest), and app_loop's
 * parts in the pass before (pump, cse_tick, lcard_fixed_tick, clib_tick), us; at ms */
card_stall_t card_stall_log[4];
uint32_t card_stall_n;
static uint32_t card_loop_part[4], card_loop_end, card_frame_us;
uint32_t card_frames_drawn;                       /* (measuring: the screen frames drawn) */
static uint8_t redraw_due;                         /* (a full redraw asked for while card samples sounded) */
#if LOOM_DIAG
card_dry_t card_dry_log[4];                         /* the last dry starts (card_stat dry; development builds) */
uint32_t card_dry_n;
#endif
static uint32_t cs_frame_ms;                        /* the last frame's time, while streaming */
#if FM1B_SD_CHECK
/* a test build's check of the card's read stream (FM1B_SD_CHECK=1; tools/card_stat.py check): /samples/sdck.wav, each
 * 512-byte block from the second on starting "SDCK" and its number in the file, read on and on (round its runs) by
 * plat_sd_read_next as the pump reads, a few ms a pass, while no card sample plays; every block checked against the
 * one asked for. A block given in another's place with its CRC right is what a pop with nothing counted would be */
static struct {
    uint8_t on, open;
    cs_src_t src;
    uint32_t fs, left;                              /* the file's next sector; the run's sectors left */
    uint32_t ok, bad, errs, busy, opens;
    int32_t delta;                                  /* the last wrong one: its number less the one asked for */
} ck;
static uint8_t ck_buf[512] __attribute__((aligned(4)));
static uint32_t ck_lba(uint32_t fs, uint32_t *left)   /* file sector fs's card sector and the sectors left in its run */
{
    for (int r = 0; r < ck.src.nrun; r++) {
        const cs_run_t *u = &ck.src.run[r];
        if (fs >= u->fsec && fs < u->fsec + u->n) {
            *left = u->fsec + u->n - fs;
            return u->lba + fs - u->fsec;
        }
    }
    *left = 0;
    return 0;
}
void ck_start(int on)
{
    if (ck.open)
        plat_sd_close();
    memset(&ck, 0, sizeof ck);
    if (on && cs_open("/samples/sdck.wav", &ck.src, 0) == 0 && ck.src.nrun)
        ck.on = 1;
}
#if FM1B_SD_PROF
/* the bench (tools/card_stat.py bench): n reads of k sectors, one after another from sector 1 << 18 or at random places in
 * the 1 << 20 sectors from there (512 MB; within a smaller drive), each timed, on the drive selected (Setup's CARD); o[] plat_sd_bench's, then 10 all their time, 11 the longest,
 * 12 errors */
void ck_bench(uint32_t rnd, uint32_t k, uint32_t n, uint32_t hw, uint32_t *o)
{
    uint32_t x = 12345u;
    for (uint32_t i = 0; i < n; i++) {
        x = x * 1664525u + 1013904223u;
        uint32_t lba = (1u << 18) + (rnd ? (x >> 12) % ((1u << 20) - k) : i * k);
        const uint32_t end = plat_sd_sectors();
        if (end > k && lba > end - k)            /* (a drive smaller than 640 MB: its own sectors) */
            lba %= end - k;
        const uint32_t t0 = plat_cycles();
        const int rc = plat_sd_bench(lba, k, (int)hw, o);
        const uint32_t dt = plat_cycles() - t0;
        o[10] += dt;
        if (dt > o[11])
            o[11] = dt;
        o[12] += rc != 0;
    }
}
#endif
void ck_counts(uint32_t *v)
{
    uint32_t a[5] = {0};
#if FM1B_SD_AHEAD
    plat_sd_ahead(a);
#endif
    const uint32_t c[10] = {ck.on, ck.ok, ck.bad, ck.errs, ck.busy, ck.opens, (uint32_t)ck.delta, ck.src.nrun, a[3], a[4]};
    memcpy(v, c, sizeof c);
}
static void ck_tick(void)
{
    if (!ck.on || (card_streaming() && FM1B_SD_CHECK < 2))   /* (FM1B_SD_CHECK=2: on while samples play too) */
        return;
    const uint32_t t0 = plat_cycles(), nsec = (ck.src.data + ck.src.frames * ck.src.bpf) / 512u;   /* (whole sectors:
                                                     * the last part one and the cluster's rest unmarked) */
    while (plat_cycles() - t0 < 3u * 24000u) {       /* (3 ms a pass: the screen and the keys go on) */
        if (!ck.open) {
            if (ck.fs < 1u || ck.fs >= nsec)
                ck.fs = 1;
            const uint32_t lba = ck_lba(ck.fs, &ck.left);
            if (ck.left > nsec - ck.fs)
                ck.left = nsec - ck.fs;
            if (!ck.left || plat_sd_read_open(lba, ck.left)) {
                ck.errs++;
                ck.fs = 1;
                return;
            }
            ck.open = 1;
            ck.opens++;
        }
        const int rc = plat_sd_read_next(ck_buf, 0);
        if (rc == SD_E_BUSY) {
            ck.busy++;
            return;
        }
        if (rc == SD_E_CRC)
            continue;                                /* (the same block again) */
        if (rc) {
            ck.errs++;
            ck.open = 0;
            plat_sd_close();
            return;
        }
        const uint8_t *b = ck_buf;
        const uint32_t idx = b[4] | (uint32_t)b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24;
        if (b[0] == 'S' && b[1] == 'D' && b[2] == 'C' && b[3] == 'K' && idx == ck.fs)
            ck.ok++;
        else {
            ck.bad++;
            ck.delta = b[0] == 'S' && b[3] == 'K' ? (int32_t)(idx - ck.fs) : 0x7FFFFFFF;
        }
        ck.fs++;
        if (!--ck.left) {
            plat_sd_close();
            ck.open = 0;
        }
    }
}
#endif
static cs_stream_t *card_list[NCS + 1];         /* (the last: AUDITION's file, engine.c aud_st) */
/* (fm1-base gfx.c, after each strip of a frame) a stream short of frames refilled before the next strip: a frame of
 * 50 ms (keys played: lights, steps) held every read off for all of it, and new notes started dry (2026-12-08) */
#define CS_STRIP_LEAD 0.06f
void app_blit_gap(void)
{
    if (card_list[0] && plat_sd_state() == 1 && card_streaming() && cs_lead(card_list, NCS + 1, CS_STRIP_LEAD) < 0.0f)
        cs_pump(card_list, NCS + 1, 4u);
}
static void card_gap_pump(void)                  /* (in a flash erase's or write's pauses: a stream short of frames kept
                                                  * up; not at every pause: they come every 0.2 ms, and pumping each one
                                                  * made a write of 1 KB take ~38 ms, the main loop held up, 2026-12-09) */
{
    if (plat_sd_state() == 1 && card_streaming() && cs_lead(card_list, NCS + 1, CS_STRIP_LEAD) < 0.0f)
        cs_pump(card_list, NCS + 1, 2u);
}
/* the card's budget fitted to what it gives now: a stream dry past its start in the last second (the card, or the main
 * loop under a heavy render, too slow for the voices) a stereo voice less, down to three; five seconds clean, half a
 * voice back, up to CS_CARD_BUDGET. Past the budget the oldest card note is cut, not every one starved (a buzz) */
static void card_budget_tick(void)
{
    static uint32_t at, clean, dry0, start0;
    const uint32_t now = plat_ms();
    if (now - at < 1000u)
        return;
    at = now;
    const uint32_t mid = (cs_stat.dry - dry0) - (card_dry_start - start0);
    dry0 = cs_stat.dry;
    start0 = card_dry_start;
    float b = synth_card_budget;
    if (mid > 2205u) {                           /* (50 ms of frames, past their starts) */
        b = b - 2.0f < 6.0f ? 6.0f : b - 2.0f;
        clean = now;
    } else if (now - clean >= 5000u) {
        b = b + 1.0f > (float)CS_CARD_BUDGET ? (float)CS_CARD_BUDGET : b + 1.0f;
        clean = now;
    }
    synth_card_budget = b;
}
void app_loop(void)
{
    cs_stream_t **const list = card_list;
    if (!list[0]) {
        for (int i = 0; i < NCS; i++)
            list[i] = &smp_cs[i];
        list[NCS] = &aud_st;
        plat_erase_gap(card_gap_pump);
    }
    static uint32_t last, seen_gen[NCS], seen_dry[NCS], t_gen[NCS];
    const uint32_t now = plat_cycles();
    if (card_streaming() && last && now - last > cs_stat.gap_worst)
        cs_stat.gap_worst = now - last;
    if (last && now - last > 50u * 24000u) {     /* (a pass past 50 ms: where its time went, card_stall_log) */
        card_stall_t *g = &card_stall_log[card_stall_n++ & 3u];
        g->gap = (now - last) / 24u;
        g->out = (now - card_loop_end) / 24u;
        for (int q = 0; q < 3; q++)
            g->in[q] = card_loop_part[q] / 24u;
        g->in[3] = card_frame_us;                /* (the last screen frame's) */
        g->ms = plat_ms();
    }
    last = now;
    for (int i = 0; i < NCS; i++) {               /* (the voices' dry frames added up, across their starts) */
        const uint32_t g = smp_cs[i].gen, d = smp_cs[i].dry;
        if (g != seen_gen[i]) {
            seen_gen[i] = g;
            seen_dry[i] = 0;
            t_gen[i] = plat_ms();
        }
        if (d > seen_dry[i]) {
            if (plat_ms() - t_gen[i] < 100u)        /* (dry in its first 100 ms: a start the flash had no frames for) */
                card_dry_start += d - seen_dry[i];
            {                                       /* (every dry one logged: its track, where it read, how far the
                                                     * ring had come) */
#if LOOM_DIAG
                const cs_stream_t *c = &smp_cs[i];
                const cs_src_t *sr = c->src;
                card_dry_t *e = &card_dry_log[card_dry_n++ & 3u];
                e->stream = (uint8_t)i;
                e->trk = (uint8_t)(i < NVOICE ? synth_voice_trk(SY, i) + 1 : 100 + i - NVOICE);
                e->rd = c->rd;
                e->ms = (uint16_t)(plat_ms() - t_gen[i] < 65535u ? plat_ms() - t_gen[i] : 65535u);
                e->dry = d - seen_dry[i];
                e->frames = sr ? sr->frames : 0u;
                e->fmt = sr ? sr->fmt : 0u;
                e->hpk = c->hpk;
                e->h0 = c->h0;
                e->head_n = c->head_n;
                e->base = c->base;
                e->hi = c->hi;
                e->fps = (uint32_t)c->fps;
                e->cap = c->cap;
#endif
            }
            cs_stat.dry += d - seen_dry[i];
            seen_dry[i] = d;
        }
    }
    card_budget_tick();
    cs_stat.pumps++;
    uint32_t t0 = plat_cycles(), t1;
    if (plat_sd_state() == 1)
        cs_pump(list, NCS + 1, CS_PUMP_SEC);
    t1 = plat_cycles();
    card_loop_part[0] = t1 - t0;
    cse_tick();                                     /* (the slots' slice starts kept as the slice tracks want them) */
#if FM1B_SD_CHECK
    ck_tick();
#endif
    t0 = plat_cycles();
    card_loop_part[1] = t0 - t1;
    card_files_unlend();                            /* (the card's sector cache, lent while a computer read files) */
    lcard_fixed_tick();                             /* (the factory rows the project uses: their files) */
    t1 = plat_cycles();
    card_loop_part[2] = t1 - t0;
    clib_tick();                                    /* (a sample taken in the background: its table entry once in) */
    card_loop_end = plat_cycles();
    card_loop_part[3] = card_loop_end - t1;
}
/* a card sample sounding (autosave waits: a flash write would hold the pump up and run the streams dry) */
int card_streaming(void)
{
    return cs_streaming() || aud.on;     /* (one still waiting for its ring too, so a packed copy never replaces a
                                          * slot under a note just begun: 2026-12-06) */
}
#endif
#if FM1B_USB_HOST && !FM1B_USB_DRIVE
/* the USB MIDI host (SETTINGS' USB PORT; again since 2026-12-23, off from 0.19 for the engines' flash): kept as LOOM-8
 * SD's is (drive_poll, above). The FM-1 starts as a computer's device all the same (the installer): the host starts once
 * no computer has been on the port for PORT_GRACE_MS */
#define PORT_GRACE_MS 3000u
static uint32_t no_pc;                              /* plat_ms | 1 since no computer is on the port, host wanted */
void app_usb_port(void)                             /* USB PORT changed (ui.c): applied at once */
{
    no_pc = 0;
    plat_usb_host((proj.rsv[9] & USB_HOST_ON) != 0);
}
/* what changed, said; a session's end releases the notes its keys held */
static void usb_host_poll(void)
{
    static const uint16_t MSG[][2] = {{BPE_NULL, BPE_NULL}, {S_USB_HOST, S_PLUG_IN_A_DEVICE}, {BPE_NULL, BPE_NULL}, {S_USB_MIDI, S_CONNECTED}, {S_NO_USB_MIDI, S_ON_THAT_DEVICE}, {S_NOT_SUPPORTED, S_A_LOW_SPEED_DEVICE}, {S_USB_MIDI, S_LOST}};
    const int m = plat_usb_host_msg();
    if (!(proj.rsv[9] & USB_HOST_ON) || plat_usb_host_state() != USBH_OFF || plat_usb_alive())
        no_pc = 0;
    else if (!no_pc)
        no_pc = plat_ms() | 1u;
    else if (plat_ms() - no_pc >= PORT_GRACE_MS)
        app_usb_port();
    if (plat_usb_lost())
        for (int t = 0; t < NTRK; t++)
            engine_keys_off(t);
    if (m > USBH_MSG_NONE && m <= USBH_MSG_LOST && MSG[m][0] != BPE_NULL) {
        if (m == USBH_MSG_MIDI || m == USBH_MSG_ON)
            say_bb(MSG[m][0], MSG[m][1]);
        else
            say_no_bb(MSG[m][0], MSG[m][1]);
    }
}
#endif
void app_frame(void)
{
#if LOOM_CARD
    {   /* a card stream short of frames: no drawing (the screen shares the card's bus), the input still read, for
         * CS_SCREEN_OFF_MS at most */
        static uint32_t off_since, drawn;
        const uint32_t now = plat_ms();
        uint32_t every = CS_SCREEN_EVERY_MS;
        if (card_list[0] && cs_lead(card_list, NCS + 1, CS_SCREEN_LEAD) < 0.0f) {
            if (!off_since)
                off_since = now | 1u;
            if (now - off_since < CS_SCREEN_OFF_MS) {
                ui_input_only();
                return;
            }
        }
        off_since = 0;
        drawn = now;
    }
#endif
#if LOOM_CARD
    if (redraw_due && !card_streaming() && !seq.playing) {
        redraw_due = 0;
        ui_redraw();
    }
    lproj_tick(seq.playing || card_streaming());    /* (the open project's copy on the card, after a save) */
#endif
    plat_usb_audio_full(proj.usb_full != 0);        /* Setup's USB AUDIO: follows the knob, full, or stereo (full,
                                                     * the master alone) */
    eng_usb_stereo = proj.usb_full == 2;
#if FM1B_USB_HOST && !FM1B_USB_DRIVE
    usb_host_poll();
#endif
#if FM1B_USB_DRIVE
    drive_poll();
#endif
#if LOOM_CARD
    card_theme_tick(plat_ms());
    const uint32_t t0 = plat_cycles();
    ui_frame();
    const uint32_t dt = plat_cycles() - t0;
    card_frame_us = dt / 24u;
    card_frames_drawn++;
    cs_frame_ms = card_streaming() ? dt / 24000u : 0u;   /* (plat_cycles: 24 MHz) */
    if (card_streaming() && dt > cs_stat.frame_worst)
        cs_stat.frame_worst = dt;
#else
    ui_frame();
#endif
}
void app_input_only(void)
{
    ui_input_only();
}
void app_say(const char *a, const char *b) { ui_say(a, b); }
#if LOOM_CARD
/* a full redraw asked for (the mirror's refresh): not while card samples sound, as a whole screen holds the card's bus
 * 130-170 ms and every stream ran dry (2026-12-08, the dev build's mirror page asking after 4 s of quiet); at the stop.
 * The mirror gets the screen's changes meanwhile */
void app_redraw(void)
{
    if (card_streaming() || seq.playing)
        redraw_due = 1;
    else
        ui_redraw();
}
#else
void app_redraw(void) { ui_redraw(); }
#endif
int app_sysex(const uint8_t *p, uint32_t n) { return smp_frame(p, n); }

/* the name, the eight tracks' inks woven as threads and the version, in the default theme (pages.c THEME_BW: the splash comes
 * before the project, so before the theme picked) */
void app_splash(void)
{
    const theme_t *t = &THEMES[THEME_BW];
    res_load();
    lcd_fill(0, 0, 240, 240, t->bg);
    for (int32_t r0 = 0; r0 < 112; r0 += CV_ROWS) {   /* (taller than the canvas: in strips) */
        strip_begin(112, r0, t->bg);
#if LOOM_CARD
        const char *nm = "LOOM-8 SD";                /* (the card build's name: LOOM-8 SD) */
#else
        const char *nm = "LOOM-8";
#endif
        int32_t w = text_w(&FONT_L, nm);
        cv_text((240 - w) / 2, 0, &FONT_L, nm, t->text);
        for (int i = 0; i < 8; i++)                  /* the warp: eight threads, each over and under the weft */
            for (int j = 0; j < 12; j++)
                cv_rect(56 + i * 16, 44 + j * 3, 8, (i + j) & 1 ? 3 : 2, (i + j) & 1 ? t->ink[i] : t->panel2);
        cv_text((240 - text_w(&FONT_S, APP_VERSION)) / 2, 88, &FONT_S, APP_VERSION, t->dim);
        cv_blit(0, (uint32_t)(76 + r0));
    }
}

#if LOOM_CARD
/* (fm1-base clib_scan, as it goes) the card's samples folder being read or its list sorted: the screen says so, five
 * times a second at most, in the splash's colours (at boot the theme is not read yet); the page drawn again after */
void app_card_scanning(uint32_t files, int sorting)
{
    static uint32_t last;
    const uint32_t now = plat_ms();
    const theme_t *t = &THEMES[THEME_BW];
    char b[32];
    if (last && now - last < 200u)
        return;
    if (!last || now - last > 2000u)                /* (a scan begun: the screen cleared once) */
        lcd_fill(0, 0, 240, 240, t->bg);
    last = now;
    for (int32_t r0 = 0; r0 < 64; r0 += CV_ROWS) {   /* (taller than the canvas: in strips) */
        int32_t w;
        strip_begin(64, r0, t->bg);
        text_c_b(120, 4, &FONT_B, S_READING_THE_CARD, t->text);
        s_cat(num_s(files, bpe_cat(b, sorting ? S_SORTING : S_EMPTY_5)), files == 1 ? " file" : " files");
        w = text_w(&FONT_S, b);
        cv_text((240 - w) / 2, 34, &FONT_S, b, t->dim);
        cv_blit(0, (uint32_t)(88 + r0));
    }
    ui_redraw();                                    /* (the page whole again once the scan ends) */
}
#endif

/* backup and restore over USB (fm1-base's backup.c): the slots and the presets as saved (LOOM-8 saves when asked:
 * what is not saved stays so); no saving while a backup streams; a restore: everything from the flash again */
int app_backup_playing(void) { return seq.playing != 0; }
void app_backup_flush(void) {}
void app_backup_hold(int on)
{
#if LOOM_CARD
    if (on)
        lproj_flush();                              /* (the open project's copy on the card first: a restore's commit
                                                     * erases the flash's projects, and a slot past 3 isn't in it) */
#endif
    store_held = (uint8_t)(on != 0);
}
void app_backup_restored(void)
{
#if LOOM_CARD
    if (lp_card)
        lp_staged(1);                               /* (the projects it staged on the card: current, lproj.c) */
#endif
    memset(stored_known, 0, sizeof stored_known);  /* (what project.c knew of the flash is stale) */
    slot_known = 0;
    if (project_load(proj_slot) != 0)
        proj_slot = 0;
    presets_load();
    after_load();
    ui.dirty = 0;
}

#ifdef PLAT_HOST
#include "host.c"                                   /* the host simulator's part: LOOM-8's checks and commands */
#endif

/* the platform's own code after this (fm1-base's main_fm1.c) draws with its own fonts again */
#undef felucca_font_t
#undef FONT_XS
#undef FONT_S
#undef FONT_B
#undef FONT_M
#undef FONT_L
#undef cv_begin
#undef cv_line
#undef cv_text
#undef text_w
#undef draw_text_box
