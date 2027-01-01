/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 in fm1-base's host simulator (base/host/plat_host.c, which has the common commands): LOOM-8's platform
 * extras as the simulator has them, its checks and its commands. Included by app.c, inside plat_host.c (its statics:
 * now_ms, enc_acc, store, run_ms ...). Tracks, patterns, steps and scenes count from 1 in a script, as the screen
 * shows them; "expect step" reports the playhead 0-based (eng_step).
 *   param T P V                  parameter P (synth.h TP_*: a number or a knob's name, as the knob command's) of track
 *                                T set to V, as a knob would
 *   load N                       every block costs N % (the overload guard's input); -1 = measured
 *   meter MS                     run MS ms; print the modelled load's mean and peak (the model: load_model below)
 *   steps T PAT                  print track T's pattern PAT: each step's notes, component, condition
 *   step T PAT S NOTE VEL        write one note on step S (NOTE 0 clears the step)
 *   chord T PAT S LEN N1 N2 [N3 [N4]]  notes together on step S, LEN quarter steps long
 *   scene N                      switch to scene N now
 *   punch KEY on|off             a punch-in key (0..26 = F3..G5, or w0../b0..) held or released, on the group
 *   brainkey N on|off            a key on the BRAIN track (MIDI note N)
 *   bpm N                        the project's tempo (a decimal allowed: 0.1 BPM steps)
 *   projnew                      a new project (Setup's NEW PROJECT)
 *   projsave SLOT [NAME]         the project saved into slot SLOT (1..3), named NAME ('_' for a space) if given
 *   projpick SLOT                GLO's list: project SLOT's row picked (opened, or a new one asked; the card build: refused
 *                                when it is on the card and the card is out)
 *   cardout, cardin              (the card build) started without the card, then with it again; expect projat P WHERE: 0
 *                                nowhere, 1 the flash, 2 the card, 3 both, 4 out of reach (lproj.c)
 *   storesave FILE, storeload FILE   the simulated flash's store to a file, and back (an old build's projects)
 *   cores N                      the second core on (1) or off (0): its job then runs in place
 *   chordline                    the Players heading as last drawn
 *   passkey N                    a Bluetooth pairing waits for code N (the header shows it; -1 none)
 *   samples FILE                 the user sample bank from FILE (an image from tools/loom_samples.py build), as an
 *                                upload would leave it (empty at boot)
 *   upload FILE                  an upload's SysEx frames (tools/loom_samples.py syx), each through samples.c as from
 *                                USB; a frame not answered, or answered with an error, fails the run
 *   expect WHAT VALUE            besides fm1-base's: playing, scene, mute (the tracks' bits), songpos, chloop, used (the scenes' bits), voices, drumhits (the kit's hits),
 *                                guard, cores, dirty, ask, mem (the last save's
 *                                share of a project slot, %), model_avg /
 *                                model_peak (the last meter's, %), tempo, trk, user / userbytes / rateN (the user bank's
 *                                samples, its data's bytes, user N's rate), punch_drum / punch_mel (the masks in effect,
 *                                PX_* bits), parT.P (P a number or a name: par2.x1, par1.d3.decay), mst.NAME (a
 *                                master value, the mst command's names), pump (the
 *                                pump's duck now, tenths of a dB), modview (MOD VIEW shows), modcut / envdot (the
 *                                Filter curve's cutoff and the Envelope dot as last drawn: x, -1 none), modticks (the
 *                                knobs with MOD VIEW's tick, a bit each), roomT.Q / fxroomK / mstroom (track T's slot Q,
 *                                FX K, Master FX has its memory in the effects' pool); and with more words: step T VALUE, page NAME, comp T S VALUE (prints
 *                                both components; checks the first), note T PAT S VALUE
 *   cuts T add K, cuts T remove K, cuts T move K D, cuts T even N, cuts T clear   track T's own slice points edited, as
 *                                its page does (ui.c cuts_change): slice K (from 1) split, joined to the one before, its
 *                                start moved by D of 65,536; N even slices (START FROM); its own gone (USE SAMPLE'S
 *                                POINTS). Nothing changed is no failure: expect cutedit says
 *   expect cutedit WHY           the last cuts command: ok, same (nothing to change), first (slice 1), two, 32, short,
 *                                sample (none, too short, not a slice track), lane (none left)
 *   expect cuts T N, expect cut T K SAMPLE, expect cutsrc T even|sample|track   the points in effect on track T at custom
 *                                with its knob's sample: how many slices (0: no sample), where slice K starts, whose
 *   expect cutlane T N           how many slices track T's own points hold, whatever its sample (0: it has none)
 *   expect slicenow T K          the slice track T plays now (0: none)
 *   expect sel K, expect zoom N  the Slices page: the slice selected (from 1; 0: no sample), its picture's zoom (1..16)
 *   expect pages N               the button shown's pages (SELECT's dots)
 *   expect keysheld N            what keys let go may have left: voices held, keys and notes the players have down, MIDI
 *                                notes on without their off, keys up that the panel still has as held (0: nothing)
 *   expect playnotes N1 N2 ..    this frame's Players pitch mask (the selected track's held notes)
 *   expect heldnotes T N1 N2 ..  track T's gated voice targets, or a MIDI track's notes sent
 *   expect ledkey K LEVEL        key K (0..26): 0 off, 1 dim or mid, 2 full
 *   expect playleds              Players: each key's full LED matches the pitch mask in this octave
 *   expect playhi                Players: bright keyboard keys match the held pitches in this octave
 *   expect playline TEXT         Players: the formatted line (exact match, <= 216 px)
 *   rawlane TRK PAT PARAM V..    a lane in the first free place, as a damaged or a later project's may be (numbers as
 *                                stored: TRK from 0; the values from the first, the rest 255)
 *   lanefill N                   lanes on T8 until N are in use; lanefill 0: those gone again
 *   cutsweep                     points on every track, then each action of the lists but PASTE SOUND, Slices' own and those that
 *                                save, load, pair or change the FM-1's settings, on the track picked, with an undo and a
 *                                redo of each: no track's points may change (then they are gone)
 *   bootanim                     the start animation from its first moment, as at a start (the simulator leaves it out at
 *                                its own); expect bootanim 1 while it runs
 *   undo, redo                   as HOME + REC, HOME + PLAY; undosize N fails unless the undo's stage is N bytes
 * The demos' stems and taps (tools/demos/render.sh --stems), from the environment:
 *   LOOM_SOLO=1,3,fx1,fx2        only these tracks (dry and their sends) and FX returns sound
 *   LOOM_MST=raw|eq|comp         the master's output taken after that stage (raw: the groups summed, the level;
 *                                comp: the compressor and the level, no limiter); unset: all of it
 *   LOOM_LOAD=N                  the overload guard sees N % (the host's own timing, which varies with what else
 *                                runs, out of the result: render.sh sets 0)
 *   LOOM_MSTSET=comp=0,pump=0    master knobs held at these values whatever the script sets (at each "mst" and at
 *                                "stats reset", which every song has before its "wav")
 * LOOM_THEME=N: the screenshots in theme N (ui.c). The layout audit (gfx_loom.c): its findings fail the run. */
#include <time.h>

static float meter_avg, meter_peak, host_load;      /* the last "meter", the model's load now (below) */

/* ---- LOOM-8's platform extras (app.h), simulated */
static uint32_t cpu_peak;
uint32_t plat_cpu_peak_pct(void)
{
    uint32_t p = cpu_peak;
    cpu_peak = 0;
    return p;
}
/* the work of each block in executed instructions (LOOM_WORK=1: macOS's count, proc_pid_rusage, less the count's
 * own cost), in the FM-1's timer ticks at LOOM_WORK_K ticks an instruction (default 0.226: the house demos' mean
 * loads on the FM-1, 2026-10-22). The second core's job runs inline here and its queue hands it every
 * item, so the two cores are modelled as sharing the block evenly: the load is half the work. The profiler (eng_prof)
 * counts in the same ticks with LOOM_WORK=2 (each timer's read is a system call whose cost varies: the blocks' totals
 * then vary by ~10 %; with 1 the timers read nothing), and the overload guard and the note-start check see this load (LOOM_LOAD still wins). "work" prints and resets: the mean, the worst and how many blocks went over 92 and 100 %;
 * LOOM_WORK_LOG=FILE every block: s, load %, core 1's job %, voices, the sixteenth (step_tick), then the stages % (seq synth0 synth1 drum fx mst
 * mix prep note out step comp locks notes fire fxj), then each voice's % and synth_vinfo (VOICE%:INFO), then | and each kit key's rendering and
 * hits % (R/H) */
#if !defined(PLAT_WEB)
#include "../tests/host/instr_count.h"          /* instr_now: macOS's count of executed instructions */
static uint64_t host_instr_raw(void) { return instr_now(); }
#else
static uint64_t host_instr_raw(void) { return 0; }
#endif
static int work_on = -1, work_fine;
static double work_k = 0.226;
static uint64_t work_c2, work_ov, work_calls, work_t0, work_c20;
static uint32_t work_blocks, work_over, work_over92, work_prof0[ENG_PROF_N];
static double work_sum, work_worst, work_worst_s, work_s;
static uint64_t work_subs, work_subs0, work_mst, work_prep, work_frames;     /* the stretches (sub-blocks) and, LOOM_WORK=2, the
                                                                 * master's and the stretches' set-up (ticks) */
static FILE *work_log;
static uint64_t work_skip;                                /* the simulator's own work inside the render (its MIDI log) */
static uint64_t host_instr(void)                          /* instructions so far, the counting's own left out */
{
    return host_instr_raw() - work_ov * ++work_calls - work_skip;
}
static int work_enabled(void);
static uint8_t wire_on[16][128];                         /* the notes on at MIDI out's wire (expect wireon) */
static uint32_t wire_ons;                                /* note-ons sent so far (expect wireons) */
static void wire_note(uint32_t pkt)
{
    const uint8_t st = (uint8_t)(pkt >> 8), d1 = (uint8_t)(pkt >> 16) & 127, d2 = (uint8_t)(pkt >> 24);
    if ((st & 0xF0) == 0x90 && d2) {
        wire_ons++;
        wire_on[st & 15][d1] = 1;
    } else if ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90)
        wire_on[st & 15][d1] = 0;                        /* (one off ends the note, however often it was struck) */
}
static void host_midi_out(uint32_t pkt)                   /* MIDI out from the render: the FM-1 queues it, the simulator
                                                           * also writes it to its log, which is not the FM-1's work */
{
    wire_note(pkt);
    if (work_enabled()) {
        uint64_t a = host_instr_raw();
        plat_midi_out(pkt);
        work_skip += host_instr_raw() - a;
    } else {
        plat_midi_out(pkt);
    }
}
static int work_enabled(void)
{
    if (work_on < 0) {
        const char *e = getenv("LOOM_WORK"), *k = getenv("LOOM_WORK_K"), *lg = getenv("LOOM_WORK_LOG");
        work_on = e && *e && *e != '0';
        work_fine = work_on && atoi(e) >= 2;          /* 2: the stages and the voices timed too (noisier) */
        if (k && atof(k) > 0.0)
            work_k = atof(k);
        if (work_on) {
            uint64_t a = host_instr_raw(), m = ~0ull;
            for (int i = 0; i < 64; i++) {             /* the least a count costs */
                uint64_t b = host_instr_raw();
                if (b - a < m)
                    m = b - a;
                a = b;
            }
            work_ov = m;
            drumline_host_clock = work_fine ? plat_cycles : 0;
            if (lg && *lg)
                work_log = fopen(lg, "w");
        }
    }
    return work_on;
}
static void work_begin(void)
{
    if (!work_enabled())
        return;
    work_c20 = work_c2;
    work_t0 = host_instr();
}
static int work_end(uint32_t n)                   /* the block's modelled load, %, the guard's input (-1: not counting) */
{
    static const uint8_t ST[] = {PR_SEQ, PR_SYNTH0, PR_SYNTH1, PR_DRUM, PR_FX, PR_MST, PR_MIX, PR_PREP, PR_NOTE, PR_OUT,
                                 PR_STEP, PR_COMP, PR_LOCKS, PR_NOTES, PR_FIRE, PR_FXJ};
    double bud, w, c1;
    uint64_t tot;
    if (!work_enabled() || !n)
        return -1;
    tot = host_instr() - work_t0;
    bud = (double)n * 544.2 / work_k;                     /* the block's budget, instructions */
    w = 50.0 * (double)tot / bud;
    c1 = 100.0 * (double)(work_c2 - work_c20) / bud;
    work_blocks++;
    work_sum += w;
    work_over += w > 100.0;
    work_over92 += w > 92.0;
    if (w > work_worst) {
        work_worst = w;
        work_worst_s = work_s;
    }
    if (work_log) {
        fprintf(work_log, "%.4f %.1f %.1f %d %u", work_s, w, c1, synth_voices_used(SY), (unsigned)seq.step_tick);
        for (unsigned i = 0; i < sizeof ST; i++)
            fprintf(work_log, " %.1f", 100.0 * (double)(eng_prof[ST[i]] - work_prof0[ST[i]]) / ((double)n * 544.2));
        for (unsigned i = 0; i < NVOICE; i++)              /* each voice: its % and engine | flags (synth.c synth_vinfo) */
            fprintf(work_log, " %.1f:%u", 100.0 * (double)synth_vblk[i] / ((double)n * 544.2), synth_vinfo[i]);
        fputs(" |", work_log);                            /* each kit key (every kit): rendering %, its hits % */
        for (unsigned i = 0; i < DL_NSOUND; i++)
            fprintf(work_log, " %.1f/%.1f", 100.0 * (double)drumline_host_cost[i][0] / ((double)n * 544.2),
                    100.0 * (double)drumline_host_cost[i][1] / ((double)n * 544.2));
        fputc('\n', work_log);
    }
    work_frames += n;
    work_subs += eng_prof[PR_SUBS] - work_subs0;
    work_subs0 = eng_prof[PR_SUBS];
    work_mst += eng_prof[PR_MST] - work_prof0[PR_MST];
    work_prep += eng_prof[PR_PREP] - work_prof0[PR_PREP];
    for (unsigned i = 0; i < ENG_PROF_N; i++)
        work_prof0[i] = eng_prof[i];
    memset(drumline_host_cost, 0, sizeof drumline_host_cost);
    work_s += (double)n / 44100.0;
    return (int)(w + 0.5);
}
static void work_print(void)
{
    if (!work_enabled())
        return;
    printf("work: %u blocks, mean %.1f %%, worst %.1f %% at %.2f s, over 92 %%: %u, over 100 %%: %u (k %.3f ticks an "
           "instruction)\n", work_blocks, work_blocks ? work_sum / work_blocks : 0.0, work_worst, work_worst_s,
           work_over92, work_over, work_k);
    if (work_blocks)                                  /* the stretches a block; the master and the set-up (LOOM_WORK=2) */
        printf("work: %.2f stretches a block%s", (double)work_subs / work_blocks, work_fine ? "" : "\n");
    if (work_blocks && work_fine)
        printf(", master %.1f %%, prep %.1f %% of a block\n", 100.0 * (double)work_mst / ((double)work_frames * 544.2),
               100.0 * (double)work_prep / ((double)work_frames * 544.2));
    work_subs = work_mst = work_prep = work_frames = 0;
    work_blocks = work_over = work_over92 = 0;
    work_sum = work_worst = work_s = 0.0;
}
/* seqbench: a copy of the sequencer as it plays now, run on through BARS bars with every note going nowhere (no
 * engine, no MIDI, no log), its instructions counted per call: each sixteenth's cost (the calls that fired it),
 * averaged over the bars, in the FM-1's ticks (LOOM_WORK_K) and as a share of a 256-sample block. FILE: each call
 * (its sixteenth, its instructions). The sequencer only reads the patterns while it plays (no recording here) */
static void sb_note_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; (void)tag; }
static void sb_note_off(void *x, int t, uint32_t tag) { (void)x; (void)t; (void)tag; }
static void sb_drum(void *x, int t, int s, int v, int p, int a, int b) { (void)x; (void)t; (void)s; (void)v; (void)p; (void)a; (void)b; }
static void sb_lock(void *x, int t, int p, int v) { (void)x; (void)t; (void)p; (void)v; }
static void sb_bend(void *x, int t, int c) { (void)x; (void)t; (void)c; }
static void sb_punch(void *x, uint32_t a, uint32_t b) { (void)x; (void)a; (void)b; }
static void sb_midi(void *x, uint8_t a, uint8_t b, uint8_t c) { (void)x; (void)a; (void)b; (void)c; }
static void sb_step(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_scene(void *x, int s) { (void)x; (void)s; }
static void sb_metro(void *x, int a) { (void)x; (void)a; }
static void sb_pan(void *x, int t, int p) { (void)x; (void)t; (void)p; }
static void sb_drum_off(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_ghost(void *x, int t, int s, int v) { (void)x; (void)t; (void)s; (void)v; }
static void seq_bench(int bars, const char *file)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c;
    double per[16] = {0}, tot = 0.0, worst = 0.0;
    uint32_t start, calls = 0, ws = 0, i;
    uint64_t ov;
    FILE *f = file ? fopen(file, "w") : 0;
    if (!work_enabled()) {
        printf("seqbench: LOOM_WORK=1 needed\n");
        return;
    }
    if (!seq.playing) {
        printf("seqbench: the sequencer is not playing\n");
        return;
    }
    {   /* the count's own cost */
        uint64_t a = host_instr_raw(), m = ~0ull;
        for (i = 0; i < 64; i++) {
            uint64_t b = host_instr_raw();
            if (b - a < m)
                m = b - a;
            a = b;
        }
        ov = m;
    }
    c = seq;
    start = c.step_tick;
    while (c.playing && c.step_tick - start < (uint32_t)bars * 16u) {
        uint32_t k = seq_until_event(&c, 256u), st;
        uint64_t a, b;
        double d;
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        a = host_instr_raw();
        seq_advance(&c, k, &NUL);
        b = host_instr_raw();
        d = (double)(b - a > ov ? b - a - ov : 0);
        st = c.step_tick % 16u;
        per[st] += d;
        tot += d;
        calls++;
        if (d > worst) {
            worst = d;
            ws = st;
        }
        if (f)
            fprintf(f, "%u %.0f\n", c.step_tick, d);
    }
    if (f)
        fclose(f);
    printf("seqbench: %d bars, %u calls, %.0f instructions a bar (%.2f %% of a core); the dearest call %.0f "
           "(sixteenth %u: %.1f %% of a 256-sample block)\n", bars, calls, tot / bars,
           100.0 * tot / bars * work_k / (16.0 * seq_step_q8(&c, 0) / 256.0 * 544.2), worst, ws + 1,
           100.0 * worst * work_k / (256.0 * 544.2));
    printf("seqbench: each sixteenth, %% of a 256-sample block on the FM-1 (a bar's average):");
    for (i = 0; i < 16; i++)
        printf(" %u:%.1f", i + 1, 100.0 * per[i] / bars * work_k / (256.0 * 544.2));
    printf("\n");
}
/* seqfire: the call that fires sixteenth SIX (1..16) of the next bar, taken from a copy of the sequencer and replayed N
 * times from the state before it (for a profiler: nothing but that firing runs); its instructions printed */
static void seq_fire(int reps, int six)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c, c0;
    uint32_t k = 0, guard = 0;
    uint64_t a, b;
    int i;
    c = seq;
    while (guard++ < 200000u) {               /* to the call that crosses into the sixteenth */
        k = seq_until_event(&c, 256u);
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        c0 = c;
        seq_advance(&c, k, &NUL);
        if (c.step_tick != c0.step_tick && (int)(c.step_tick % 16u) == six - 1)
            break;
    }
    a = host_instr_raw();
    for (i = 0; i < reps; i++) {
        c = c0;
        seq_advance(&c, k, &NUL);
    }
    b = host_instr_raw();
    printf("seqfire: sixteenth %d, %d replays, %.0f instructions a call (with the state copy, %u B)\n", six, reps,
           (double)(b - a) / reps, (unsigned)sizeof c);
}
static double host_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}
static uint32_t render_t0(void) { return (uint32_t)(uint64_t)(host_ns() / 10.0); }
static uint32_t render_pct(uint32_t t0, uint32_t n)   /* the block's share of its time on this machine, % */
{
    uint32_t pct = (uint32_t)(100.0 * (double)(render_t0() - t0) * 10.0 / ((double)n * 1e9 / 44100.0));
    if (pct > cpu_peak)
        cpu_peak = pct;
    return pct;
}
uint32_t plat_host_stall_us(void);
uint32_t plat_cycles(void)   /* the profiler's clock: nanoseconds / 10 here (LOOM_WORK: the FM-1's ticks, modelled) */
{
    if (work_enabled())                              /* (LOOM_WORK=1: the blocks alone; their timers read nothing) */
        return work_fine ? (uint32_t)((double)host_instr() * work_k) : 0u;
    return render_t0() + plat_host_stall_us() * 100u;   /* (with the card's and the flash's modelled time: plat_host.c) */
}   /* the profiler's clock: nanoseconds / 10 here */

/* the store's copy before the current one (storage.c keeps two on the FM-1): kept here beside fm1-base's store */
static uint8_t store_prev[OBJ_NOBJ][PLAT_STORE_MAX];
static int store_prev_len[OBJ_NOBJ] = {[0 ... OBJ_NOBJ - 1] = -1};
/* storecut N: the store's writes after the next N are lost, as when the power goes (cut: till storecut -1), or fail with
 * the power still on (storecut N fail: the N + 1st alone) */
static int store_cut = -1, store_cut_fail, store_cut_set;
static int store_lost(void)
{
    if (store_cut < 0)
        return 0;
    if (store_cut) {
        store_cut--;
        return 0;
    }
    if (store_cut_fail)
        store_cut = -1;
    return 1;
}
int plat_store_revert(uint32_t obj)
{
    if (obj >= OBJ_NOBJ || store_prev_len[obj] < 0)
        return 0;
    if (store_lost())
        return -1;
    memcpy(store[obj], store_prev[obj], (size_t)store_prev_len[obj]);
    store_len[obj] = store_prev_len[obj];
    store_prev_len[obj] = -1;
    return 0;
}
int loom_store_save(uint32_t obj, const void *src, uint32_t len)
{
    if (store_lost())
        return -1;
    int n = obj < OBJ_NOBJ ? plat_store_size(obj) : -1, rc;
    if (n > 0) {
        memcpy(store_prev[obj], store[obj], (size_t)n);
        store_prev_len[obj] = n;
    }
    rc = plat_store_save(obj, src, len);
    if (rc && n > 0)
        store_prev_len[obj] = -1;                   /* (a save refused: nothing moved) */
    return rc;
}
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max)
{
    int n;
    if (obj >= OBJ_NOBJ || (n = store_prev_len[obj]) < 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, store_prev[obj], (size_t)n);
    return n;
}

/* the second core, simulated: a job runs at once, in order (the split path, the same sums) */
#ifndef PLAT_WEB
#include "../tests/host/c2_probe.h"
#endif
static int cpu2_on = 1;
int plat_cpu2_set(int on) { cpu2_on = on; return 0; }
int plat_cpu2_on(void) { return cpu2_on; }
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    uint64_t a;
    if (!cpu2_on)
        return 0;
#ifndef PLAT_WEB
    if (hc_mode && hc_run(fn))
        return 1;
#endif
    a = work_enabled() ? host_instr() : 0;
    fn(arg);
    if (work_on > 0)
        work_c2 += host_instr() - a;
    return 1;
}
#ifndef PLAT_WEB                         /* (c2probe: the job taken late, missed or failed; tests/host/c2_probe.h) */
int plat_cpu2_wait(void) { return hc_mode ? hc_wait() : 0; }
void plat_cpu2_sync(void)
{
    if (hc_mode == HC_EARLY && hc_pending && c2_chain)
        hc_pickup();
}
int plat_cpu2_busy(void) { return hc_mode ? hc_busy() : 0; }
#else
int plat_cpu2_wait(void) { return 0; }
void plat_cpu2_sync(void) {}
int plat_cpu2_busy(void) { return 0; }   /* (a job ran at once) */
#endif
int plat_cpu2_gave_up(void) { return 0; }
uint32_t plat_cpu2_bad(void) { return 0; }
int plat_cpu2_barred(void) { return 0; }
int plat_vdc14_mv(void) { return 1600; }
int plat_sysvdd_mv(void) { return 1380; }
int plat_last_crash(uint32_t v[5]) { (void)v; return 0; }

/* ---- the script */
static void run_ms(uint32_t ms);                        /* (plat_host.c's, after this) */
static int host_fails;
static int key_of(const char *s);

static int host_kit(int t) { return t >= 0 && t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE; }   /* 0-based */
static tpat_t *pat_of(int t, int p)             /* track T, pattern P (1-based; P 0 = the one playing) */
{
    if (t < 1 || t > NSEQT)
        return 0;
    if (p == 0)
        p = seq.ppat[t - 1] + 1;
    if (p < 1 || p > NPATT)
        return 0;
    return &pats.pat[t - 1][p - 1];
}

static void steps_print(int t, int p)
{
    tpat_t *tp = pat_of(t, p);
    int s, k;
    if (!tp) {
        printf("steps: no track %d pattern %d\n", t, p);
        return;
    }
    printf("  track %d pattern %d: %d steps, scale %d, nlen %d\n", t, p, tp_len(tp), (int)TP_SC(tp), tp->nlen);
    for (s = 0; s < tp_len(tp); s++) {
        const step_t *st = pat_st(&pats, tp, s);
        if (step_empty(st) && !st->comp && !st->comp2 && !st->cond)
            continue;
        printf("    %2d:", s + 1);
        for (k = 0; k < SN && !host_kit(t - 1); k++)
            if (st->note[k])
                printf(" %d", st->note[k]);
        for (k = 1; k <= NDRUM && host_kit(t - 1); k++)   /* a kit's step: its sounds */
            if (kit_has(st, k))
                printf(" %d", k);
        printf("  vel %d len %d nudge %d comp %d/%d comp2 %d/%d cond %d\n", st->vel, st->len, st->nudge, st->comp,
               st->cval, st->comp2, st->cval2, st->cond);
    }
    for (k = 0; k < NLANE; k++) {                   /* the pattern's lock lanes: each locked step and its value */
        const lane_t *l = &pats.lane[k];
        if (!l->used || l->trk != t - 1 || l->pat != p - 1)
            continue;
        printf("    lane %d param %d:", k, l->param);
        for (s = 0; s < PAGE_STEPS; s++)
            if (l->val[s] != LOCK_NONE)
                printf(" %d=%d", lane_page(l) * PAGE_STEPS + s + 1, l->val[s]);
        printf("\n");
    }
}

static int isnum(const char *s);
static int ieq(const char *a, const char *b);
static const char *plain(const char *s)          /* a name to print (names.h): eight held at once */
{
    static char b[8][TXT_MAX];
    static int at;
    return txt(s, b[at++ & 7]);
}
static int host_row_find(const char *nm, size_t l, int ci, int pick);
static int param_of(const char *s);
static void mod_target(const char *tw, const char *pw, int *tgt, int *param);
static const char *const MN[NMS] = {"lo", "mid", "hi", "clip", "color", "camount", "ctone", "cmix", "perc", "mel",
                                    "comp", "pump", "pumpby", "release", "accent", "level", "ck3", "cx1", "cx2",
                                    "cx3", "cx4", "dfilt", "melf", "mfilt", "fres"};   /* (color .. cmix, ck3 .. cx4:
                                    * the slot, Master FX; dfilt .. fres: Master Filter, the drums', the melodic
                                    * group's, the mix's, their resonance) */
/* fm1-base's expect, for LOOM-8's own state with one value */
/* what a key let go must not leave: the voices still held, the keys, notes and drums the players have down, the notes on
 * out on a track's MIDI channel without their off, and the keys up that the panel still has as held or the tick as
 * sounding (a line each when there is one) */
static int keys_held(void)
{
    int n = 0, v[6] = {synth_held(SY)};
    for (int t = 0; t < NTRK; t++) {
        const player_t *pl = &seq.player[t];
        v[1] += pl->nphys + __builtin_popcount(pl->drums_down);
        v[2] += pl->nsounding + pl->nheld + (pl->arp_note != 0);
        for (int i = 0; i < 4; i++) {
            v[3] += __builtin_popcount(pl->sent[i]);
            v[4] += __builtin_popcount(pl->phys[i]);
        }
    }
    for (int k = 0; k < NKEYS; k++)
        if (!(tk_keys >> k & 1u))
            v[5] += ui.kmode[k] != KM_NONE || (tk_mine >> k & 1u);
    for (int i = 0; i < 6; i++)
        n += v[i];
    if (n)
        printf("  held: %d voices, %d keys, %d players' notes, %d MIDI notes on, %d key bits, %d panel keys\n", v[0], v[1],
               v[2], v[3], v[4], v[5]);
    return n;
}
int app_expect(const char *what, int *got)
{
    sl_t slv;
    if (!strcmp(what, "wireon")) {                   /* notes left on at MIDI out's wire, all channels */
        *got = 0;
        for (int c = 0; c < 16; c++)
            for (int n = 0; n < 128; n++)
                *got += wire_on[c][n];
        return 1;
    }
    if (!strcmp(what, "wireons")) {                  /* note-ons sent at MIDI out so far */
        *got = (int)wire_ons;
        return 1;
    }
    if (!strcmp(what, "keysheld")) {
        *got = keys_held();
        return 1;
    }
    if (!strcmp(what, "sel")) {                     /* Slices: the slice selected (from 1; 0: no sample) */
        *got = sl_now(&slv) ? slv.k + 1 : 0;
        return 1;
    }
    if (!strcmp(what, "zoom")) {
        *got = 1 << ui.sl_zoom;
        return 1;
    }
    if (!strcmp(what, "pages")) {                   /* the pages of the button shown, as SELECT's dots have them */
        *got = group_n(page_group(ui.page));
        return 1;
    }
    if (!strcmp(what, "playing"))
        *got = seq.playing;
    else if (!strcmp(what, "degree"))               /* the conductor's chord: its degree */
        *got = (int8_t)seq.brain_deg;
    else if (!strcmp(what, "glfo"))                 /* the shared LFO now, -100..100 (a pump: -depth at a hit) */
        *got = (int)(engine_glfo_now() * 100.0f);
    else if (!strcmp(what, "lfocyc") || !strcmp(what, "lfocyc0"))   /* the LFO page's curve: cycles gone by since the last ask,
                                                     * x10 (lfocyc0: counted from now, always 0) */
    {
        static float was;
        *got = what[6] ? 0 : (int)((lfo_scroll - was) * 10.0f + 0.5f);
        was = lfo_scroll;
    }
    else if (!strncmp(what, "mixbar", 6))           /* mixbarT: track T's meter on the Mix page, its height in pixels */
        *got = (int)mix_y(mix_db[(atoi(what + 6) - 1) & 7]);
    else if (!strcmp(what, "sounding")) {           /* the selected track's lowest note on, as MIDI out has it (0: none) */
        const int trk = sel_trk();
        *got = 0;
        for (int w = 0; trk < NTRK && w < 4 && !*got; w++)
            if (seq.player[trk].sent[w])
                *got = 32 * w + __builtin_ctz(seq.player[trk].sent[w]);
    }
    else if (!strcmp(what, "rec"))                  /* recording now (live: REC held, latched, or REC + PLAY) */
        *got = seq.rec != 0;
    else if (!strcmp(what, "scene"))
        *got = seq.scene + 1;
    else if (!strcmp(what, "mute"))                 /* the scene's note mutes (bit t-1 for track t) */
        *got = seq.mute;
    else if (!strcmp(what, "amute") || !strcmp(what, "awet")) {   /* the engine's audio mutes (the Mix page's, a
                                                     * solo's others): muted, wet only (bit t-1 for track t) */
        *got = 0;
        for (int t = 0; t < NTRK; t++)
            *got |= (eng_amix[t] == (what[1] == 'm' ? AMIX_MUTE : AMIX_WET)) << t;
    } else if (!strcmp(what, "solo"))               /* Mix: the tracks soloed (bit t-1) */
        *got = ui.solo;
    else if (!strncmp(what, "mixk", 4) && isnum(what + 4))   /* mixkT: kit T's keys muted at the mixer (bit k-1) */
        *got = mix_keys((atoi(what + 4) - 1) & 7);
    else if (!strncmp(what, "mix", 3) && isnum(what + 3))    /* mixT: track T's channel: 0 on, 1 muted, 2 wet only */
        *got = proj.mixm[(atoi(what + 3) - 1) & 7];
    else if (!strncmp(what, "epar", 4) && strchr(what, '.')) {   /* eparT.P: the engine's own value of a parameter
                                                     * (with the locks and the shared LFO on a kit) */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = epar[t][p];
    } else if (!strcmp(what, "large"))              /* large type as it shows: its faces and its bands (not the setting) */
        *got = lt_on && LARGE;
    else if (!strcmp(what, "bootanim"))             /* the start animation runs */
        *got = sting_on != 0;
    else if (!strcmp(what, "bigface"))              /* the biggest face's letters are the resource region's own (0:
                                                     * missing, the 15 px bold face enlarged) */
        *got = loom_src(&LFONT_L) == &LFONT_L;
    else if (!strcmp(what, "hearing"))              /* AUDITION: 0 nothing, 1 a sample to come, 2 it plays (ui.c hear) */
        *got = hear.soon ? 1 : aud.on ? 2 : 0;
    else if (!strcmp(what, "audition"))             /* its setting: 0 off, 1 when stopped, 2 on */
        *got = audition();
    else if (!strcmp(what, "noteons"))              /* notes the synth tracks started, since the start */
        *got = (int)host_note_ons;
    else if (!strcmp(what, "wavetables"))           /* jacquard's nine tables are there (the resource region's) */
        *got = !wt_missing(0);
    else if (!strcmp(what, "modview"))              /* MOD VIEW shows (Setup's on, the load under its guard) */
        *got = mod_view();
    else if (!strcmp(what, "modcut"))               /* the Filter page's curve: its cutoff's x as last drawn */
        *got = mv_fc;
    else if (!strcmp(what, "envdot"))               /* the Envelope page's dot: its x as last drawn, -1 none */
        *got = mv_dot;
    else if (!strcmp(what, "modticks")) {           /* the knobs with MOD VIEW's tick: a bit each */
        knob_t k[4];
        page_knobs(k);
        *got = 0;
        for (int i = 0; i < 4; i++)
            *got |= (k[i].mod != 0) << i;
    } else if (!strcmp(what, "modsel"))             /* the MOD page's lane picked, from 1 (0: none shown) */
        *got = mod_lane_now() < 0 ? 0 : ui.mod_lane + 1;
    else if (!strncmp(what, "knobnum", 7) && isnum(what + 7)) {   /* knobnumK: knob K's value as its bar shows it */
        knob_t k[4];
        page_knobs(k);
        *got = k[(atoi(what + 7) - 1) & 3].num;
    } else if (!strncmp(what, "knobtick", 8) && isnum(what + 8)) {   /* knobtickK: MOD VIEW's tick on knob K, 0 none */
        knob_t k[4];
        page_knobs(k);
        *got = k[(atoi(what + 8) - 1) & 3].mod;
    } else if (!strcmp(what, "sendnotes"))            /* Setup's NOTES: MIDI notes out */
        *got = seq.send_notes;
    else if (!strcmp(what, "clock"))                /* Setup's CLOCK: SEQ_CLK_* (0 internal, 1 send, 2 receive) */
        *got = seq.clock;
    else if (!strcmp(what, "bar"))                  /* the bar Steps shows, from 1 */
        *got = ui.bar + 1;
    else if (!strncmp(what, "plen", 4) && isnum(what + 4)) {   /* plenT: track T's pattern's length in steps */
        int t = atoi(what + 4) - 1;
        if (t < 0 || t >= NSEQT)
            return 0;
        *got = tp_len(tpat(t));
    } else if (!strcmp(what, "pat2"))               /* track 2's pattern in the scene playing, from 1 */
        *got = pats.scene[seq.scene % NSCENE].pat[1] + 1;
    else if (!strncmp(what, "spat", 4) && strchr(what, '.')) {   /* spatS.T: scene S's pattern for track T, both
                                                     * from 1 */
        int sc = atoi(what + 4) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= NSCENE || t < 0 || t >= NSEQT)
            return 0;
        *got = pats.scene[sc].pat[t] + 1;
    } else if (!strcmp(what, "modpat"))             /* the MOD pattern playing, from 1 (0 none) */
        *got = seq.mod_pat < NPATT ? seq.mod_pat + 1 : 0;
    else if (!strcmp(what, "modpos"))               /* its step, from 1 */
        *got = seq.mod_pos + 1;
    else if (!strncmp(what, "smod", 4) && isnum(what + 4))   /* smodS: scene S's MOD pattern (0 none) */
        *got = pats.scene_mod[(atoi(what + 4) - 1) & (NSCENE - 1)];
    else if (!strncmp(what, "live", 4) && strchr(what, '.')) {   /* liveT.P: a lock's (or a MOD lane's) value on the
                                                     * parameter now, -1 none */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = engine_live(t, p);
    } else if (!strncmp(what, "mlive.", 6)) {       /* mlive.NAME: a MOD lane's value on a master value now, -1 none */
        int k;
        for (k = 0; k < NMS && !ieq(what + 6, MN[k]); k++)
            ;
        if (k == NMS)
            return 0;
        *got = host_mst_live[k];
    } else if (!strcmp(what, "songlen"))            /* the song's slots */
        *got = pats.song.len;
    else if (!strncmp(what, "slotsc", 6))          /* slotscN: song slot N's scene, both from 1 */
        *got = pats.song.slot[(atoi(what + 6) - 1) & (NSONG - 1)].scene + 1;
    else if (!strcmp(what, "theme"))              /* the theme (THEME_*) */
        *got = theme_ix();
    else if (!strcmp(what, "listopen"))             /* a SEL list up */
        *got = lst.open;
    else if (!strncmp(what, "room", 4) && strchr(what, '.')) {   /* roomT.Q: track T's slot Q has its memory (from 1;
                                                     * the effects' pool: synth_slot_wait) */
        int t = atoi(what + 4) - 1, q = atoi(strchr(what, '.') + 1) - 1;
        if (t < 0 || t >= NTRK || q < 0 || q > 1)
            return 0;
        *got = engine_slot_room(t, q);
    } else if (!strncmp(what, "fxroom", 6))         /* fxroomK: FX K's (1, 2) memory holds its effect */
        *got = engine_fx_room((atoi(what + 6) - 1) & 1);
    else if (!strcmp(what, "mstroom"))              /* Master FX's memory holds its effect */
        *got = engine_master_room();
    else if (!strcmp(what, "slot_reads"))           /* project_exists's reads of the flash so far */
        *got = (int)slot_reads;
    else if (!strcmp(what, "projslot"))             /* the open project's slot, from 1 (0: none yet) */
        *got = proj_slot < NPROJ ? proj_slot + 1 : 0;
    else if (!strncmp(what, "pad", 3) && what[3] >= '1' && what[3] <= '9')   /* padK: kit pad K's flash as drawn, 0..16 */
        *got = (int)pad_a((atoi(what + 3) - 1) % NDRUM);
    else if (!strncmp(what, "kvel", 4)) {          /* kvelT.PAT.S.K: kit sound K's own velocity on that step (0 none) */
        int t, pt, st, k;
        if (sscanf(what + 4, "%d.%d.%d.%d", &t, &pt, &st, &k) != 4)
            return 0;
        *got = step_vel(pats.lane, t - 1, pt - 1, st - 1, k - 1);
    } else if (!strncmp(what, "ktune", 5)) {       /* ktuneT.PAT.S.K: kit sound K's pitch on that step (its own, or the
                                                     * step's), semitones */
        int t, pt, st, k, own;
        if (sscanf(what + 5, "%d.%d.%d.%d", &t, &pt, &st, &k) != 4)
            return 0;
        own = step_tune_own(pats.lane, t - 1, pt - 1, st - 1, k - 1);
        *got = own != LOCK_NONE ? own - TUNE_0 : step_tune(pats.lane, t - 1, pt - 1, st - 1);
    } else if (!strncmp(what, "kcond", 5) || !strncmp(what, "ktrick", 6)) {   /* kcondT.PAT.S.K / ktrickT.PAT.S.K: kit
                                                     * sound K's condition / first trick (its own, or the step's) */
        int t, pt, st, k, tr = what[1] == 't';
        hit_t h;
        if (sscanf(what + (tr ? 6 : 5), "%d.%d.%d.%d", &t, &pt, &st, &k) != 4 || t < 1 || t > NTRK || pt < 1 ||
            pt > NPATT || st < 1 || st > NSTEP || k < 1 || k > NDRUM)
            return 0;
        hit_get(t - 1, pt - 1, st - 1, k - 1, &h);
        *got = tr ? h.comp : h.cond;
    } else if (!strcmp(what, "lanes"))              /* the lanes in use */
        *got = lane_count(pats.lane);
    else if (!strncmp(what, "kmute", 5))           /* kmute (the first kit's) or kmuteK (kit K's, from 1): the scene's
                                                     * kit sounds muted (bit k: sound k + 1) */
        *got = seq.kmute[(what[5] ? atoi(what + 5) - 1 : 0) & (NKITM - 1)];
    else if (!strcmp(what, "songpos"))              /* the song slot playing, from 1 */
        *got = seq.song_pos + 1;
    else if (!strcmp(what, "chloop"))               /* a change looping (SEQ + PLAY on Song): its bars before, 0 none */
        *got = seq.cl_on ? seq.cl_lead : 0;
    else if (!strcmp(what, "rise"))                 /* the riser now: 0 none, 1 rising, 2 its tail */
        *got = seq.rise_kind;
    else if (!strcmp(what, "songcut"))              /* in the cut at a slot's end */
        *got = seq.cut;
    else if (!strcmp(what, "chleft"))               /* (its bar lines to come before it jumps back) */
        *got = seq.cl_left;
    else if (!strcmp(what, "saveparts"))              /* the objects a save writes: the settings and the patterns' */
        *got = save_objects();
    else if (!strcmp(what, "used"))                 /* the scenes that exist: bit s-1 for scene s */
        for (int i = *got = 0; i < NSCENE; i++)
            *got |= (pats.scene[i].used != 0) << i;
    else if (!strcmp(what, "voices"))
        *got = eng_voices;
    else if (!strncmp(what, "held", 4) && isnum(what + 4) && atoi(what + 4) >= 1 && atoi(what + 4) <= NTRK) {
        *got = synth_held_trk(SY, atoi(what + 4) - 1);   /* heldT: track T's synth voices held (synth.c) */
    } else if (!strncmp(what, "arp", 3) && isnum(what + 3) && atoi(what + 3) >= 1 && atoi(what + 3) <= NTRK)
        *got = seq.player[atoi(what + 3) - 1].nheld;   /* arpT: the notes track T's arp holds (0: none, it stopped) */
    else if (!strcmp(what, "drumhits"))             /* the kit's hits so far (sequenced and played) */
        *got = (int)host_drum_hits;
    else if (!strcmp(what, "kitsilent"))            /* the kit tracks with no drum unit: bit t-1 for track t */
        *got = eng_kit_silent;
    else if (!strcmp(what, "guard"))
        *got = eng_voices_max;
    else if (!strcmp(what, "model_avg"))            /* the last "meter": the model's mean and peak load, % */
        *got = (int)(meter_avg + 0.5f);
    else if (!strcmp(what, "model_peak"))
        *got = (int)(meter_peak + 0.5f);
    else if (!strcmp(what, "cores"))
        *got = engine_core2_state();
    else if (!strcmp(what, "dirty"))
        *got = ui_dirty();
    else if (!strcmp(what, "ask"))
        *got = ui_asking();
    else if (!strncmp(what, "sendnb", 6) && (what[6] == '1' || what[6] == '2')) {   /* sendnbK: FX K's blocks of the pool */
        extern int engine_send_nb(int k);
        *got = engine_send_nb(what[6] - '1');
    } else if (!strcmp(what, "mem"))                  /* the last save's share of a project slot, % */
        *got = project_mem_pct();
    else if (!strcmp(what, "loopf") || !strcmp(what, "loope")) {   /* the steps the track picked loops, 1-based */
        int f, e;
        pat_loop(tpat(sel_trk()), &f, &e);
        *got = what[4] == 'f' ? f + 1 : e;
    } else if (!strcmp(what, "tempo"))
        *got = (int)(seq_tempo(&seq) + 0.5f);
    else if (!strcmp(what, "trk"))
        *got = proj.trk_sel + 1;
    else if (!strncmp(what, "named", 5) && what[5] == '.')   /* named.T.WORD: track T's name is WORD */
        *got = !strncmp(proj.trk[(atoi(what + 6) - 1 + NALLTRK) % NALLTRK].name, strchr(what + 6, '.') + 1, NAME_LEN);
    else if (!strncmp(what, "name", 4) && what[4])  /* nameT: track T's name, its first letter's code */
        *got = (uint8_t)proj.trk[(atoi(what + 4) - 1 + NALLTRK) % NALLTRK].name[0];
    else if (!strcmp(what, "user"))                 /* the user bank: its samples, its data's bytes, user N's rate */
        *got = smp_user_slots();
    else if (!strcmp(what, "userbytes"))
        *got = (int)smp_user_bytes();
    else if (!strncmp(what, "rate", 4) && isnum(what + 4)) {
        const smp_t *sm = smp_get(smp_factory() + atoi(what + 4) - 1);
        *got = sm ? sm->rate : 0;
    }
    else if (!strcmp(what, "punch_drum"))           /* the punch masks in effect (seq.h PX_* bits) */
        *got = (int)eng_punch_drum;
    else if (!strcmp(what, "punch_mel"))
        *got = (int)eng_punch_mel;
    else if (!strcmp(what, "pump"))                 /* the pump's duck now, tenths of a dB */
        *got = (int)(eng_pump_db * 10.0f + 0.5f);
    else if (!strcmp(what, "tkmiss"))               /* key presses the tick played but the main loop routed elsewhere */
        *got = (int)tk_miss;
    else if (!strcmp(what, "tkfast"))               /* key presses whose note the tick played at once */
        *got = (int)tk_fast;
    else if (!strcmp(what, "clip"))                 /* how deep CLIP clips now, % of its knee (Master EQ's column) */
        *got = (int)(eng_clip * 100.0f + 0.5f);
    else if (!strncmp(what, "mst.", 4)) {           /* mst.NAME: a master value */
        int k;
        for (k = 0; k < NMS && !ieq(what + 4, MN[k]); k++)
            ;
        if (k == NMS)
            return 0;
        *got = proj.master[k];
    }
    else if (!strcmp(what, "ccouts"))               /* CCs / Program Changes sent (midicc.c) since "ccreset" */
        *got = (int)cc_out_n;
    else if (!strcmp(what, "ccst"))                 /* the last one's status, first and second data byte */
        *got = (int)(cc_out_last >> 16);
    else if (!strcmp(what, "ccd1"))
        *got = (int)(cc_out_last >> 8 & 0xFFu);
    else if (!strcmp(what, "ccd2"))
        *got = (int)(cc_out_last & 0xFFu);
    else if (!strncmp(what, "smp", 3) && strchr(what, '.')) {   /* smpT.P: 1 if the sample parameter P of track T
                                                                  * names is there (issue 67) */
        int t = atoi(what + 3) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = smp_get(proj.trk[t].par[p]) != 0;
    }
    else if (!strncmp(what, "par", 3) && strchr(what, '.')) {   /* parT.P: parameter P of track T */
        int t = atoi(what + 3) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = proj.trk[t].par[p];
    } else
        return 0;
    return 1;
}

static int expect_val(const char *what, int got, const char *val)   /* (fm1-base's expect's way with a value) */
{
    if (val[0] == '<' || val[0] == '>') {
        int lim = (int)strtol(val + 1, 0, 0);
        if (val[0] == '<' ? got >= lim : got <= lim) {
            printf("FAIL expect %s %s, got %d\n", what, val, got);
            return 1;
        }
        printf("  ok %s == %d (%s)\n", what, got, val);
        return 0;
    }
    if (got != (int)strtol(val, 0, 0)) {
        printf("FAIL expect %s == %s, got %d\n", what, val, got);
        return 1;
    }
    printf("  ok %s == %d\n", what, got);
    return 0;
}

static int cuts_kept(const cuts_t *want, const char *what, int a)   /* (cutsweep) every track's points as they were */
{
    cuts_t c;
    for (int t = 0; t < NTRK; t++) {
        engine_cuts_get(t, &c);
        if (memcmp(&c, &want[t], sizeof c) || synth_cuts[t] != pats.lane[cuts_lane(t)].val) {
            printf("FAIL cutsweep: %s (action %d) changed T%d's points\n", what, a, t + 1);
            host_fails++;
            return 0;
        }
    }
    return 1;
}
static void cuts_sweep(void)
{
    static const uint8_t NOT[] = {A_SL_ADD, A_SL_REMOVE, A_SL_START, A_SL_SAMPLE, A_PASTE_SOUND, A_SAVE_PRESET, A_NEW_PROJ, A_USB_AUDIO, A_SAVE_TO, A_AUTOSAVE, A_SAVE_KIT,
                                  A_USB_HOST, A_BT_MIDI, A_BT_AUDIO, A_BT_ADEV, A_BT_DEVICE, A_BT_DEV, A_BT_LOOK,
                                  A_BT_FORGET, A_BT_DISCONNECT, A_LARGE_TYPE, A_THEME, A_CPU,
#if FM1B_MAPPS
                                  A_REC_SAMPLE,
#endif
    };
    cuts_t c[NTRK];
    int done = 0, locks = 0;
    for (int t = 0; t < NTRK; t++) {
        for (int i = 0; i < (int)sizeof c[t].v; i++)
            c[t].v[i] = (uint8_t)(1 + t + i);
        engine_cuts_set(t, &c[t]);
    }
    for (int lap = 0; lap < 2; lap++)
        for (int a = 0; a < NACTIONS; a++) {
            const int trk = sel_trk(), pt = cur_pat(trk);
            int k, skip = 0;
            for (k = 0; k < (int)sizeof NOT; k++)
                skip |= NOT[k] == a;
            skip |= a >= A_PROJ1 && a <= A_PROJ_LAST;
            if (skip)
                continue;
            clip_ok = 1, clip_trk = (uint8_t)trk, clip_pat = (uint8_t)((pt + 1) % NPATT), clip_kind = (uint8_t)(a % 3), clip_from = 2;
            for (int p = 2; p < NPATT && is_seqt(trk); p++) {   /* (the others empty: COPY TO EMPTY's) */
                pattern_init(&pats.pat[trk][(pt + p) % NPATT]);
                pattern_clear_locks(pats.lane, trk, (pt + p) % NPATT);
            }
            if (is_seqt(trk)) {                     /* (something to copy and clear: a note and a lock here and there) */
                for (int p = 0; p < 2; p++) {
                    k = lane_alloc(pats.lane, trk, (pt + p) % NPATT, TP_CUT + p, 2);
                    if (k >= 0)
                        pats.lane[k].val[2] = 40, locks++;
                    pat_stw(&pats, &pats.pat[trk][(pt + p) % NPATT], 2)->note[0] = 60;
                    tp_len_set(&pats.pat[trk][(pt + p) % NPATT], 16);
                }
                ui.held = lap ? 4u : 0u;
            }
            action_run(a);
            run_ms(2);
            char ab[TXT_MAX];
            if (!cuts_kept(c, txt(TXT(ACTION_NAME_OFF[a]), ab), a))
                return;
            do_undo(0);
            do_undo(1);
            run_ms(2);
            if (!cuts_kept(c, "undo and redo", a))
                return;
            done++;
        }
    ui.held = 0;
    do_random_sounds();
    cuts_kept(c, "RANDOMIZE PRESETS", A_RANDOM_SOUNDS);
    step_clear_locks_held();
    printf("%s cutsweep: %d actions, %d locks written\n", done > 100 && locks > 100 ? "  ok" : "FAIL", done, locks);
    host_fails += !(done > 100 && locks > 100);
    for (int t = 0; t < NTRK; t++) {
        c[t].v[0] = 0;
        engine_cuts_set(t, &c[t]);
    }
}
static const char *const CE_NAME[] = {"ok", "same", "first", "two", "32", "short", "sample", "lane", "count",
                                      "room"};
static int cut_why = -1;                            /* the last cuts command's answer (CE_*) */
static int expect_cuts(const char *what, const char *a, const char *b, const char *c)   /* 1 = handled */
{
    static const char *const SRC[] = {"even", "sample", "track"};
    const int t = atoi(a) - 1;
    const smp_t *sm = cuts_smp(t);
    smp_pts_t pt = {0, 0};
    const char *got, *want = b;
    cuts_t own;
    int from = -1, n;
    if (sm)
        pt = engine_cuts_pts(t, sm, &from);
    n = sm ? sl_slices(pt, SL_CUSTOM) : 0;
    if (!strcmp(what, "cuts")) {
        host_fails += expect_val(what, n, b);
        return 1;
    }
    if (!strcmp(what, "cut")) {
        host_fails += expect_val(what, sm && atoi(b) >= 1 && atoi(b) <= n ? (int)smp_cut_at(pt, sm->n, n, atoi(b) - 1) : -1, c);
        return 1;
    }
    if (!strcmp(what, "cutlane")) {
        engine_cuts_get(t, &own);
        host_fails += expect_val(what, own.v[0], b);
        return 1;
    }
    if (!strcmp(what, "slicenow")) {
        int k = 0;
        int32_t pos;
        host_fails += expect_val(what, synth_slice_now(SY, t, &k, &pos) ? k + 1 : 0, b);
        return 1;
    }
    if (!strcmp(what, "cutsrc"))
        got = from < 0 ? "none" : SRC[from];
    else if (!strcmp(what, "cutedit")) {
        got = cut_why < 0 ? "none" : CE_NAME[cut_why];
        want = a;
    } else
        return 0;
    printf("%s %s %s%s%s\n", strcmp(got, want) ? "FAIL expect" : "  ok", what, got, strcmp(got, want) ? ", expected " : "",
           strcmp(got, want) ? want : "");
    host_fails += strcmp(got, want) != 0;
    return 1;
}
/* the expects with more words than fm1-base's: 1 = handled (a failure counted in host_fails) */
static int expect_more(const char *what, const char *a, const char *b, const char *c)
{
    if (expect_cuts(what, a, b, c))
        return 1;
#if LOOM_CARD
    if (!strcmp(what, "carddry")) {                 /* expect carddry MAX: the streams' frames not there in time, at most */
        uint32_t d = 0;
        for (int i = 0; i < NCS; i++)
            d += smp_cs[i].dry;
        printf("%s carddry: %u (at most %s)\n", d <= (uint32_t)atoi(a) ? "  ok" : "FAIL", (unsigned)d, a);
        host_fails += d > (uint32_t)atoi(a);
        return 1;
    }
    if (!strcmp(what, "carddrysum")) {              /* expect carddrysum MAX|<N: every stream's frames not there in time
                                                     * since cardstat_reset (app.c's count, as card_stat.py reads it) */
        const uint32_t lim = a[0] == '<' ? (uint32_t)atoi(a + 1) - 1u : (uint32_t)atoi(a);   /* (<N: under N) */
        printf("%s carddrysum: %u (at most %u)\n", cs_stat.dry <= lim ? "  ok" : "FAIL", (unsigned)cs_stat.dry, (unsigned)lim);
        host_fails += cs_stat.dry > lim;
        return 1;
    }
    if (!strcmp(what, "cardcuts")) {                /* expect cardcuts S N: user slot S has N slice starts kept in flash (N+:
                                                     * N or more); S tT: the slot track T's sample knob is on */
        const int j = a[0] == 't' ? (int)proj.trk[atoi(a + 1) - 1].par[1] - (int)smp_factory() : atoi(a) - 1,
                  n = j >= 0 && j < SMP_NUSER && csc_slot[j] ? csc_slot[j]->n : 0;
        const int good = strchr(b, '+') ? n >= atoi(b) : n == atoi(b);
        extern int cse_cuts_rc(void);
        printf("%s cardcuts %s: %d kept (last write %d, %d ms%s)\n", good ? "  ok" : "FAIL", a, n, cse_cuts_rc(),
               n ? csc_slot[j]->rsv & 0x7F : 0, n && csc_slot[j]->rsv & 0x80 ? ", fewer than wanted" : "");
        host_fails += !good;
        return 1;
    }
    if (!strcmp(what, "cardcutsall") || !strcmp(what, "cardcutms")) {   /* expect cardcutsall S: all the slice starts user slot
                                                     * S wants kept; cardcutms S MS+: at MS or longer */
        const int j = atoi(a) - 1, c = j >= 0 && j < SMP_NUSER && csc_slot[j] ? csc_slot[j]->rsv : 0x80;
        const int good = !(c & 0x80) && (what[7] == 's' || (c & 0x7F) >= atoi(b));
        printf("%s %s %s: %d ms%s\n", good ? "  ok" : "FAIL", what, a, c & 0x7F, c & 0x80 ? ", fewer than wanted" : "");
        host_fails += !good;
        return 1;
    }
    if (!strcmp(what, "cutwrites")) {               /* expect cutwrites N: slice starts' writes since the command cutwrites */
        printf("%s cutwrites: %u\n", csc_writes == (uint32_t)atoi(a) ? "  ok" : "FAIL", (unsigned)csc_writes);
        host_fails += csc_writes != (uint32_t)atoi(a);
        return 1;
    }
    if (!strcmp(what, "cardmips")) {                /* expect cardmips S N: user slot S has its N copies at lower rates */
        const int j = atoi(a) - 1;
        const cs_mips_t *m = (const cs_mips_t *)smp_card_mips_of(j);
        const int n = m && j >= 0 && j < SMP_NUSER && cse_slot[j] && m->hseq == cse_slot[j]->seq ? m->n : 0;
        printf("%s cardmips %s: %d\n", n == atoi(b) ? "  ok" : "FAIL", a, n);
        host_fails += n != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardnoring")) {              /* expect cardnoring N: N voices' card streams play without a ring */
        int n = 0;
        for (int i = 0; i < NVOICE; i++)
            n += smp_cs[i].src && !smp_cs[i].cap;
        printf("%s cardnoring: %d\n", n == atoi(a) ? "  ok" : "FAIL", n);
        host_fails += n != atoi(a);
        return 1;
    }
    if (!strcmp(what, "cardplaying")) {             /* expect cardplaying N: N card streams play (voices' and kits') */
        int n = 0;
        for (int i = 0; i < NCS; i++)
            n += smp_cs[i].src != 0;
        printf("%s cardplaying: %d\n", n == atoi(a) ? "  ok" : "FAIL", n);
        host_fails += n != atoi(a);
        return 1;
    }
    if (!strcmp(what, "cardcopy")) {                /* expect cardcopy S L: a stream plays user slot S's copy L (0: the
                                                     * file itself, 1 half its rate, 2 a quarter) */
        const int j = atoi(a) - 1, lv = atoi(b);
        const cs_mips_t *m = (const cs_mips_t *)smp_card_mips_of(j);
        const cs_src_t *want = j < 0 || j >= SMP_NUSER || !cse_slot[j] ? 0 : !lv ? &cse_slot[j]->src : m ? &m->src[lv - 1] : 0;
        int found = 0;
        for (int i = 0; i < NCS && want; i++)
            found |= smp_cs[i].src == want;
        printf("%s cardcopy %s %s\n", found ? "  ok" : "FAIL", a, b);
        host_fails += !found;
        return 1;
    }
    if (!strcmp(what, "projat")) {                  /* expect projat P WHERE: project P's place, 0 none, 1 the flash,
                                                     * 2 the card, 3 both, 4 out of reach (the card out: project_away) */
        const int s = atoi(a) - 1;
        int w = 0;
        if (s >= 0 && s < NPROJ) {
            char p[LP_NAME];
            FILINFO fi;
            lp_name(p, s, 0, 0);
            w = project_away(s) ? 4 : lp_in_flash(s) | (lp_card && f_stat(p, &fi) == FR_OK) << 1;
        }
        printf("%s projat %s: %d\n", w == atoi(b) ? "  ok" : "FAIL", a, w);
        host_fails += w != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardpacked")) {              /* expect cardpacked S 0|1: user slot S plays a DD4 file (its packed copy) */
        const int j = atoi(a) - 1, pk = j >= 0 && j < SMP_NUSER && cse_slot[j] && cse_slot[j]->src.fmt == CS_DD4;
        printf("%s cardpacked %s: %d (%s)\n", pk == atoi(b) ? "  ok" : "FAIL", a, pk, pk ? cse_slot[j]->path : "");
        host_fails += pk != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardlist")) {                /* expect cardlist N MADE: N files listed; MADE lists made so far */
        const int ok = clib_count() == (uint32_t)atoi(a) && clib_made == (uint32_t)atoi(b);
        printf("%s cardlist: %u files, %u made\n", ok ? "  ok" : "FAIL", (unsigned)clib_count(), (unsigned)clib_made);
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "cardfile")) {                /* expect cardfile I PATH: the list's file I (from 0) */
        static clib_rec_t r;
        const int ok = clib_get((uint32_t)atoi(a), &r) == 0 && !strcmp(r.path, b);
        printf("%s cardfile %s: %s\n", ok ? "  ok" : "FAIL", a, ok || !clib_get((uint32_t)atoi(a), &r) ? r.path : "-");
        host_fails += !ok;
        return 1;
    }
#if LOOM_CARD
    if (!strcmp(what, "mslist")) {                  /* expect mslist N [I NAME]: N .sfz files in the list; file I's name */
        char nm[SMP_NAME] = "-";
        int ok = (int)ms_count() == atoi(a);
        if (b[0]) {
            ms_list_name((uint32_t)atoi(b), nm);
            ok = ok && !strcmp(nm, c);
        }
        printf("%s mslist: %u files%s%s\n", ok ? "  ok" : "FAIL", (unsigned)ms_count(), b[0] ? ", " : "", b[0] ? nm : "");
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "msregs") || !strcmp(what, "msloaded")) {   /* expect msregs IN N: instrument IN's regions taken;
                                                     * msloaded IN N: ... of them playing (their files in) */
        int n = 0;
        for (int r = 0; r < MS_NREG; r++)
            n += synth_ms[r].inst == atoi(a) && (what[2] == 'r' || synth_ms[r].e);
        printf("%s %s %s: %d (%s)\n", n == atoi(b) ? "  ok" : "FAIL", what, a, n, ms_inst_name(atoi(a)));
        host_fails += n != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardslots")) {               /* expect cardslots N: N of the project's numbers hold a file */
        int n = 0;
        for (int j = 0; j < CS_NTAB; j++)
            n += cse_ent(j) != 0;
        printf("%s cardslots: %d\n", n == atoi(a) ? "  ok" : "FAIL", n);
        host_fails += n != atoi(a);
        return 1;
    }
    if (!strcmp(what, "cardval")) {                 /* expect cardval T PARAM NAME: track T's sample knob on a card slot
                                                     * whose sample is NAME */
        const int t = atoi(a) - 1, p = param_of(b), v = t >= 0 && t < NTRK && p >= 0 ? proj.trk[t].par[p] : -1;
        const int ok = v >= smp_factory() && !strcmp(smp_name(v), c);
        printf("%s cardval %s %s: %d (%s)\n", ok ? "  ok" : "FAIL", a, b, v, v >= 0 ? smp_name(v) : "-");
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "cardtab")) {                 /* expect cardtab J PATH: the project's table's slot J (from 0)
                                                     * holds PATH ("-": none) */
        static clib_rec_t r;
        tab(CLIB_CUR, atoi(a), &r, 0);
        const int ok = !strcmp(r.path, strcmp(b, "-") ? b : "");
        printf("%s cardtab %s: %s\n", ok ? "  ok" : "FAIL", a, r.path[0] ? r.path : "-");
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "fbdir") || !strcmp(what, "fbsel")) {   /* expect fbdir DIR|-: the card's files browser's folder
                                                     * ("/": the samples folder; "-": closed); expect fbsel NAME: its row
                                                     * picked (its whole name, a folder's without "/") */
        char got[CLIB_PATH];
        got[0] = 0;
        if (!cfb.on)
            s_cat(got, "-");
        else if (what[2] == 'd')
            s_cat(got, cfb.dir[0] ? cfb.dir : "/");
        else {
            fb_names();
            s_cat(got, cfb.sel < cfb.up ? ".." : cfb.full);
        }
        const int ok = !strcmp(got, a);
        printf("%s %s: %s\n", ok ? "  ok" : "FAIL", what, got);
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "cardpick")) {                /* expect cardpick NAME: the file the sample knob shows, not taken yet */
        const int ok = cpick.on && !strcmp(cpick.name, a);
        printf("%s cardpick: %s\n", ok ? "  ok" : "FAIL", cpick.on ? cpick.name : "-");
        host_fails += !ok;
        return 1;
    }
    if (!strcmp(what, "cardpk")) {                  /* expect cardpk J 0|1: the packed copy of the file in the table's
                                                     * slot J (from 0) is on the card */
        static clib_rec_t r;
        char pk[64];
        FILINFO fi;
        tab(CLIB_CUR, atoi(a), &r, 0);
        pack_name(r.path, r.size, r.date, CSP_DD4, pk);
        const int on = f_stat(pk, &fi) == FR_OK;
        printf("%s cardpk %s: %d (%s)\n", on == atoi(b) ? "  ok" : "FAIL", a, on, pk);
        host_fails += on != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardentries")) {             /* expect cardentries N: N slots have their starts in the flash (<N:
                                                     * fewer) */
        int n = 0;
        for (int j = 0; j < SMP_NUSER; j++)
            n += cse_slot[j] != 0;
        const int good = a[0] == '<' ? n < atoi(a + 1) : n == atoi(a);
        printf("%s cardentries: %d (%d sectors free)\n", good ? "  ok" : "FAIL", n, cse_free_sectors());
        host_fails += !good;
        return 1;
    }
#endif
    if (!strcmp(what, "cardsorted")) {              /* expect cardsorted: every file in the list after the one before
                                                     * (paths case folded, "/" first), and each record's size and hash
                                                     * its file's */
        static clib_rec_t r, p;
        int bad = 0;
        for (uint32_t i = 0; i < clib_count() && !bad; i++) {
            FILINFO fi;
            char full[300];
            bad = clib_get(i, &r) != 0;
            snprintf(full, sizeof full, CS_SAMPLES "/%s", r.path);
            bad = bad || f_stat(full, &fi) != FR_OK || (uint32_t)fi.fsize != r.size ||
                  r.hash != fnv(2166136261u, r.path, (uint32_t)strlen(r.path));
            if (!bad && i) {
                clib_key_t ka, kb;
                clib_key(&ka, p.path, 0);
                clib_key(&kb, r.path, 0);
                bad = key_lt(&kb, &ka);
            }
            if (bad)
                printf("cardsorted: at %u: %s after %s\n", (unsigned)i, r.path, i ? p.path : "-");
            p = r;
        }
        printf("%s cardsorted: %u files\n", bad ? "FAIL" : "  ok", (unsigned)clib_count());
        host_fails += bad;
        return 1;
    }
    if (!strcmp(what, "factory")) {                 /* expect factory R FRAMES: factory row R (from 0) plays FRAMES frames
                                                     * (0: silent; the card build's rows are files on the card) */
        const smp_t *sm = smp_get(atoi(a));
        uint32_t n = sm ? sm->n : 0u;
        printf("%s factory %s: %u frames (%s)\n", n == (uint32_t)atoi(b) ? "  ok" : "FAIL", a, (unsigned)n, smp_name(atoi(a)));
        host_fails += n != (uint32_t)atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardroot")) {                /* expect cardroot S NOTE: user slot S's root note */
        const smp_t *sm = smp_get(smp_factory() + atoi(a) - 1);
        const int r = sm ? sm->root : -1;
        printf("%s cardroot %s: %d\n", r == atoi(b) ? "  ok" : "FAIL", a, r);
        host_fails += r != atoi(b);
        return 1;
    }
    if (!strcmp(what, "cardslot")) {                /* expect cardslot S FRAMES: user slot S plays FRAMES frames (0: silent) */
        const smp_t *sm = smp_get(smp_factory() + atoi(a) - 1);
        uint32_t n = sm ? sm->n : 0u;
        printf("%s cardslot %s: %u frames (%s)\n", n == (uint32_t)atoi(b) ? "  ok" : "FAIL", a, (unsigned)n,
               smp_name(smp_factory() + atoi(a) - 1));
        host_fails += n != (uint32_t)atoi(b);
        return 1;
    }
#endif
    if (!strcmp(what, "step")) {                    /* expect step T VALUE: the playhead of track T (0-based) */
        host_fails += expect_val(what, eng_step[(atoi(a) - 1) % NSEQT], b);
    } else if (!strcmp(what, "slot")) {             /* expect slot S TEMPO_X10 SCENES: slot S's summary (GLO's list) */
        uint16_t tx = 0;
        uint8_t ns = 0;
        int have = project_slot_info(atoi(a) - 1, &tx, &ns), bad = !have || tx != atoi(b) || ns != atoi(c);
        printf("%s slot %s: %s, tempo_x10 %u, scenes %u\n", bad ? "FAIL" : "  ok", a, have ? "saved" : "empty",
               (unsigned)tx, (unsigned)ns);
        host_fails += bad;
    } else if (!strcmp(what, "page")) {             /* expect page NAME ('_' for a space: Play_2) */
        const char *p = plain(ui_page_name());
        int bad = 0, i;
        for (i = 0; !bad && (p[i] || a[i]); i++)    /* (stops at the first difference: neither read past its end) */
            bad = p[i] != (a[i] == '_' ? ' ' : a[i]);
        printf("%s page \"%s\"%s%s\n", bad ? "FAIL" : "  ok", p, bad ? ", expected " : "", bad ? a : "");
        host_fails += bad;
    } else if (!strcmp(what, "foot")) {             /* expect foot TEXT: the hints at the foot hold it ('_' for a space) */
        char t[80], w[48];
        unsigned i;
        for (i = 0; a[i] && i < sizeof w - 1; i++)
            w[i] = a[i] == '_' ? ' ' : a[i];
        w[i] = 0;
        page_footer(t);
        int bad = !strstr(t, w);
        printf("%s foot \"%s\"%s%s\n", bad ? "FAIL" : "  ok", t, bad ? ", expected " : "", bad ? w : "");
        host_fails += bad;
    } else if (!strcmp(what, "lockpage")) {         /* expect lockpage NAME: the lock editor's page (a step held) */
        const char *p = plain(ui.lockpg ? page_name_of(ui.lockpg - 1, sel_trk()) : "-");
        int bad = 0, i;
        for (i = 0; !bad && (p[i] || a[i]); i++)
            bad = p[i] != (a[i] == '_' ? ' ' : a[i]);
        printf("%s lockpage \"%s\"%s%s\n", bad ? "FAIL" : "  ok", p, bad ? ", expected " : "", bad ? a : "");
        host_fails += bad;
    } else if (!strcmp(what, "comp")) {             /* expect comp T S VALUE: step S's component on the playing pattern */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect comp: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        printf("  comp %s step %s: %d/%d and %d/%d\n", a, b, pat_st(&pats, tp, s)->comp, pat_st(&pats, tp, s)->cval, pat_st(&pats, tp, s)->comp2,
               pat_st(&pats, tp, s)->cval2);
        host_fails += expect_val(what, pat_st(&pats, tp, s)->comp, c);
    } else if (!strcmp(what, "snudge") || !strcmp(what, "smask")) {   /* expect snudge T S TICKS, smask T S BITS: step S's
                                                     * nudge, a kit step's sounds (bit k: sound k + 1), on the playing pattern */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect %s: no track %s step %s\n", what, a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, what[1] == 'n' ? pat_st(&pats, tp, s)->nudge : (int)kit_mask(pat_st(&pats, tp, s)), c);
    } else if (!strcmp(what, "rot")) {              /* expect rot N: ROTATE's count, as Feel shows it */
        knob_t k[4];
        const uint8_t keep = ui.page;
        ui.page = P_BAR;
        page_knobs(k);
        ui.page = keep;
        host_fails += expect_val(what, atoi(k[2].val[0] == '+' ? k[2].val + 1 : k[2].val), a);
    } else if (!strcmp(what, "dlen")) {             /* expect dlen T SOUND N: sound's own length on the playing pattern, 0 PAT */
        host_fails += expect_val(what, drum_len(pats.lane, atoi(a) - 1, cur_pat(atoi(a) - 1), atoi(b) - 1), c);
    } else if (!strcmp(what, "nsteps")) {           /* expect nsteps T N: the steps with notes on track T's playing pattern */
        tpat_t *tp = pat_of(atoi(a), 0);
        int n = 0;
        for (int i = 0; tp && i < NSTEP; i++)
            n += !step_empty(pat_st(&pats, tp, i));
        host_fails += expect_val(what, n, b);
    } else if (!strcmp(what, "slen")) {             /* expect slen T S VALUE: step S's length code on the playing pattern (0 = the pattern's) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect slen: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, pat_st(&pats, tp, s)->len, c);
    } else if (!strcmp(what, "loop")) {             /* expect loop T FROM TO: the loop of track T's playing pattern (1-based steps) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int f, e;
        if (!tp) {
            printf("FAIL expect loop: no track %s\n", a);
            host_fails++;
            return 1;
        }
        pat_loop(tp, &f, &e);
        printf("  loop %s: steps %d to %d\n", a, f + 1, e);
        host_fails += expect_val("loop from", f + 1, b);
        host_fails += expect_val("loop to", e, c);
    } else if (!strcmp(what, "cval")) {             /* expect cval T S VALUE: step S's first component's value */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect cval: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, pat_st(&pats, tp, s)->cval, c);
    } else if (!strcmp(what, "note")) {             /* expect note T PAT S VALUE: five words */
        char t[16], pt[16], st[16], v[16];
        tpat_t *tp;
        int s, got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", t, pt, st, v) != 4) {
            printf("FAIL expect note: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        got = !tp || s < 0 || s >= NSTEP ? -1 : host_kit(atoi(t) - 1) ? kit_first(pat_st(&pats, tp, s)) : pat_st(&pats, tp, s)->note[0];
        if (got != atoi(v)) {
            printf("FAIL expect note %s %s %s == %s, got %d\n", t, pt, st, v, got);
            host_fails++;
        } else
            printf("  ok note %s %s %s == %d\n", t, pt, st, got);
    } else if (!strcmp(what, "noteat") || !strcmp(what, "stepvel")) {   /* expect noteat T PAT S I VALUE: the step's
                                                     * I-th note (1-4); expect stepvel T PAT S VALUE: its velocity */
        char t[16], pt[16], st[16], i[16], v[16];
        tpat_t *tp;
        int s, k, got, at = !strcmp(what, "noteat");
        if (sscanf(plat_host_line, at ? "%*s %*s %15s %15s %15s %15s %15s" : "%*s %*s %15s %15s %15s %15s",
                   t, pt, st, at ? i : v, v) != 4 + at) {
            printf(at ? "FAIL expect noteat: T PAT S I VALUE\n" : "FAIL expect stepvel: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        k = at ? atoi(i) - 1 : 0;
        got = !tp || s < 0 || s >= NSTEP || k < 0 || k >= SN ? -1 : at ? pat_st(&pats, tp, s)->note[k] : pat_st(&pats, tp, s)->vel;
        if (got != atoi(v)) {
            printf("FAIL expect %s %s %s %s%s%s == %s, got %d\n", what, t, pt, st, at ? " " : "", at ? i : "", v, got);
            host_fails++;
        } else
            printf("  ok %s %s %s %s%s%s == %d\n", what, t, pt, st, at ? " " : "", at ? i : "", got);
    } else if (!strcmp(what, "pagesfree")) {       /* expect pagesfree N: the step pages no pattern holds */
        int f = expect_val("pages free", pat_pages_free(&pats), a);
        for (int k = 0; f && k < NSEQT * NPATT; k++)  /* (who holds them) */
            for (int q = 0; q < NQUART; q++)
                if (pats.pat[k / NPATT][k % NPATT].pg[q])
                    printf("    T%d P%d quarter %d: page %d\n", k / NPATT + 1, k % NPATT + 1, q + 1,
                           pats.pat[k / NPATT][k % NPATT].pg[q]);
        for (int q = 0; f && q < NQUART; q++)
            if (pat_held[q])
                printf("    held %d: page %d\n", q + 1, pat_held[q]);
        host_fails += f;
    } else if (!strcmp(what, "pool")) {            /* expect pool T PAT MASK: a random pattern's pitch-class pool */
        char t[16], pt[16], v[16];
        int got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s", t, pt, v) != 3) {
            printf("FAIL expect pool: T PAT MASK\n");
            host_fails++;
            return 1;
        }
        got = lane_pool_get(pats.lane, atoi(t) - 1, atoi(pt) - 1);
        if (got != (int)strtol(v, 0, 0)) {
            printf("FAIL expect pool %s %s == %s, got 0x%03x\n", t, pt, v, got);
            host_fails++;
        } else
            printf("  ok pool %s %s == 0x%03x\n", t, pt, got);
    } else if (!strcmp(what, "kpl")) {             /* expect kpl T SOUND FIELD VALUE: a drum's player, the knobs' places: FIELD 0
                                                     * which, 1 amount, 2 level, 3 where, 4 every, 5 length, 6 density */
        int t = 0, sd = 0, f = 0, v = 0, got;
        kp_t e;
        sscanf(plat_host_line, "%*s %*s %d %d %d %d", &t, &sd, &f, &v);
        kp_get(pats.lane, t - 1, sd - 1, &e);
        got = ((const uint8_t *)&e)[f % 7];
        printf("%s T%d's sound %d, player %d: %d%s\n", got == v ? "  ok" : "FAIL", t, sd, f, got, got == v ? "" : " (not as expected)");
        host_fails += got != v;
    } else if (!strcmp(what, "euc")) {             /* expect euc T PAT E FIELD VALUE: Euclid's entry E (from 1), FIELD 0 pulses,
                                                     * 1 length, 2 rotate, 3 velocity, 4 the note; none: 0 */
        int t = 0, pt = 0, e = 0, f = 0, want = 0;
        sscanf(plat_host_line, "%*s %*s %d %d %d %d %d", &t, &pt, &e, &f, &want);
        const int v = lane_val(pats.lane, NLANE, t - 1, pt - 1, LANE_EUC, f == 4 ? EU_NOTE : EU_AT(e - 1) + f);
        host_fails += (v == LOCK_NONE ? 0 : v) != want;
        printf("%s euc %d %d %d %d: %d (want %d)\n", (v == LOCK_NONE ? 0 : v) == want ? "  ok" : "FAIL", t, pt, e, f,
               v == LOCK_NONE ? 0 : v, want);
    } else if (!strcmp(what, "chordon")) {         /* expect chordon N1 N2 ..: the selected track sends exactly these notes */
        const int trk = sel_trk();
        uint32_t want[4] = {0}, got[4] = {0};
        char *q = strstr(plat_host_line, "chordon") + 7;
        int v, used;
        while (sscanf(q, "%d%n", &v, &used) == 1 && v >= 0 && v < 128)
            want[v >> 5] |= 1u << (v & 31), q += used;
        for (int w = 0; trk < NTRK && w < 4; w++)
            got[w] = seq.player[trk].sent[w];
        int same = !memcmp(want, got, sizeof got);
        printf("%s chordon:", same ? "  ok" : "FAIL");
        for (int n = 0; n < 128; n++)
            if (got[n >> 5] >> (n & 31) & 1u)
                printf(" %d", n);
        printf("\n");
        host_fails += !same;
    } else if (!strcmp(what, "lane")) {            /* expect lane T PAT PARAM N: the steps a lock / motion lane holds */
        char t[16] = {0}, pt[16] = {0}, pn[24] = {0}, nv[16] = {0};
        int ln, got = 0;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s", t, pt, pn, nv);
        for (int q = 0; q < NQUART; q++)        /* (every page's lane) */
            if ((ln = lane_find(pats.lane, atoi(t) - 1, atoi(pt) - 1, param_of(pn), q * PAGE_STEPS)) >= 0)
                for (int i = 0; i < PAGE_STEPS; i++)
                    got += pats.lane[ln].val[i] != LOCK_NONE;
        if ((atoi(nv) == 0) != (got == 0) || (atoi(nv) > 0 && got < atoi(nv))) {
            printf("FAIL expect lane %s %s %s >= %s, got %d\n", t, pt, pn, nv, got);
            host_fails++;
        } else
            printf("  ok lane %s %s %s: %d steps\n", t, pt, pn, got);
    } else if (!strcmp(what, "lock")) {            /* expect lock T PAT S PARAM V: a lane's value on a step */
        char t[16] = {0}, pt[16] = {0}, st[16] = {0}, pn[24] = {0}, v[16] = {0};
        int ln, got;
        sscanf(plat_host_line, "%*s %*s %15s %15s %15s %23s %15s", t, pt, st, pn, v);
        ln = atoi(st) >= 1 && atoi(st) <= NQUART * PAGE_STEPS ? lane_find(pats.lane, atoi(t) - 1, atoi(pt) - 1, param_of(pn),
                                                                         atoi(st) - 1) : -1;
        got = ln >= 0 ? pats.lane[ln].val[LV(atoi(st) - 1)] : -1;
        if (got != atoi(v)) {
            printf("FAIL expect lock %s %s %s %s = %s, got %d\n", t, pt, st, pn, v, got);
            host_fails++;
        } else
            printf("  ok lock %s %s %s %s: %d\n", t, pt, st, pn, got);
    } else if (!strcmp(what, "modval")) {          /* expect modval PAT TARGET PARAM S V: a MOD lane's value on a step
                                                     * (-1: no lane; 255 none) */
        char pt[16] = {0}, tw[16] = {0}, pn[24] = {0}, st[16] = {0}, v[16] = {0};
        int tg, pm, ln, got;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s %15s", pt, tw, pn, st, v);
        mod_target(tw, pn, &tg, &pm);
        ln = mod_lane_find(pats.lane, atoi(pt) - 1, tg, pm);
        got = ln >= 0 && atoi(st) >= 1 && atoi(st) <= MOD_STEPS ? mod_val_at(pats.lane, ln, atoi(st) - 1) : -1;
        if (got != atoi(v)) {
            printf("FAIL expect modval %s %s %s %s = %s, got %d\n", pt, tw, pn, st, v, got);
            host_fails++;
        } else
            printf("  ok modval %s %s %s %s: %d\n", pt, tw, pn, st, got);
    } else if (!strcmp(what, "rowval")) {          /* expect rowval NAME VALUE: the open list's row NAME shows VALUE ('_'
                                                     * for a space in both) */
        const int keep = lst.sub, r = host_row_find(a, strlen(a), 1, 0);   /* (in a submenu too) */
        const int bad = r < 0 || !ieq(list_value(r), b);
        printf("%s rowval %s: \"%s\"%s%s\n", bad ? "FAIL" : "  ok", a, r >= 0 ? list_value(r) : "(no row)",
               bad ? ", expected " : "", bad ? b : "");
        host_fails += bad;
        lst.sub = (uint8_t)keep;
    } else if (!strcmp(what, "label")) {           /* expect label NAME SHOWN: a knob's name as the screen has it
                                                     * ('_' for a space in both) */
        char in[LABEL_MAX], nm[LABEL_MAX];
        snprintf(in, sizeof in, "%s", a);
        for (char *c = in; *c; c++)
            *c = *c == '_' ? ' ' : *c;
        label(in, nm);
        for (char *c = nm; *c; c++)
            *c = *c == ' ' ? '_' : *c;
        printf("%s label %s: %s\n", strcmp(nm, b) ? "FAIL" : "  ok", a, nm);
        host_fails += strcmp(nm, b) != 0;
    } else if (!strcmp(what, "modvals")) {         /* expect modvals PAT TARGET PARAM N: the steps a MOD lane has values on */
        char pt[16] = {0}, tw[16] = {0}, pn[24] = {0}, v[16] = {0};
        int tg, pm, ln, got = -1;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s", pt, tw, pn, v);
        mod_target(tw, pn, &tg, &pm);
        if ((ln = mod_lane_find(pats.lane, atoi(pt) - 1, tg, pm)) >= 0)
            for (int i = got = 0; i < MOD_STEPS; i++)
                got += mod_val_at(pats.lane, ln, i) != LOCK_NONE;
        host_fails += expect_val(what, got, v);
    } else if (!strcmp(what, "modlanes")) {        /* expect modlanes PAT N: the lanes of MOD pattern PAT */
        uint8_t ix[NMODL];
        host_fails += expect_val(what, mod_lanes(pats.lane, (atoi(a) - 1) & (NPATT - 1), ix), b);
    } else if (!strcmp(what, "modshape")) {        /* expect modshape PAT I V: lane I's (from 1) shape (LS_*: 0 step,
                                                     * 1 linear, 2 ease in, 3 ease out, 4 smooth) */
        uint8_t ix[NMODL];
        int nl = mod_lanes(pats.lane, (atoi(a) - 1) & (NPATT - 1), ix), i = atoi(b) - 1;
        host_fails += expect_val(what, i >= 0 && i < nl ? lane_shape(&pats.lane[ix[i]]) : -1, c);
    } else if (!strcmp(what, "modglide")) {        /* expect modglide PAT I V: lane I's (from 1) glide (1) or step (0) */
        uint8_t ix[NMODL];
        int nl = mod_lanes(pats.lane, (atoi(a) - 1) & (NPATT - 1), ix), i = atoi(b) - 1;
        host_fails += expect_val(what, i >= 0 && i < nl ? lane_glide(&pats.lane[ix[i]]) : -1, c);
    } else if (!strcmp(what, "weave")) {           /* expect weave PAT S MASK LEN: the WEAVE track's step */
        char pt[16] = {0}, st[16] = {0}, m[16] = {0}, l[16] = {0};
        const wv_step_t *w;
        sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", pt, st, m, l);
        w = &pats.weave[(atoi(pt) - 1) & (NPATT - 1)].st[(atoi(st) - 1) & (WV_NSTEP - 1)];
        if (wv_mask(w) != (uint32_t)strtol(m, 0, 0) || w->len != atoi(l)) {
            printf("FAIL expect weave %s %s == %s %s, got 0x%03x %d\n", pt, st, m, l, (unsigned)wv_mask(w), w->len);
            host_fails++;
        } else
            printf("  ok weave %s %s == %s %s\n", pt, st, m, l);
    } else if (!strcmp(what, "ledkey")) {          /* expect ledkey K LEVEL: key K 0..26, 0 off, 1 dim/mid, 2 full */
        int key = atoi(a), want = atoi(b), got;
        if (key < 0 || key > 26) {
            printf("FAIL expect ledkey %s %s: key 0..26\n", a, b);
            host_fails++;
            return 1;
        }
        got = (lit_keys >> key & 1u) ? 2 : ((dim_keys | mid_keys) >> key & 1u) ? 1 : 0;
        printf("%s ledkey %d == %d, got %d\n", got == want ? "  ok" : "FAIL", key, want, got);
        host_fails += got != want;
    } else if (!strcmp(what, "playleds")) {        /* screen window vs key LEDs: active keys full, others not */
        const int base = KEY_BASE + ui.oct * 12;
        int bad = 0;
        if (!proj.lights || ui.page < P_PLAYERS || ui.page > P_PLAYERS3 || sel_trk() >= NTRK || is_drum(sel_trk())) {
            printf("FAIL playleds: Players, a melodic track and Lights on\n");
            host_fails++;
            return 1;
        }
        for (int i = 0; i < 27; i++) {
            const int n = base + i, full = lit_keys >> i & 1u;
            const int on = n >= 0 && n < 128 && (play_m[n >> 5] >> (n & 31) & 1u);
            bad += on != full;
        }
        printf("%s playleds\n", bad ? "FAIL" : "  ok");
        host_fails += bad != 0;
    } else if (!strcmp(what, "playhi")) {          /* bright keyboard keys match the held pitches in this window */
        const int base = KEY_BASE + ui.oct * 12;
        uint32_t want = 0;
        for (int i = 0; i < 27; i++) {
            const int n = base + i;
            if (n >= 0 && n < 128 && (play_m[n >> 5] >> (n & 31) & 1u))
                want |= 1u << i;
        }
        printf("%s playhi\n", play_hi == want ? "  ok" : "FAIL");
        host_fails += play_hi != want;
    } else if (!strcmp(what, "playline")) {        /* expect playline TEXT: the formatted Players line */
        const char *want = strstr(plat_host_line, "playline");
        size_t n;
        int same;
        want = want ? want + 8 : "";
        while (*want == ' ')
            want++;
        n = strcspn(want, "\r\n");
        same = strlen(play_line) == n && !memcmp(want, play_line, n);
        if (ui_tw(LARGE ? FT_XS : FT_S, play_line) > 216) {
            printf("FAIL playline \"%s\": wider than 216\n", play_line);
            host_fails++;
            return 1;
        }
        printf("%s playline \"%s\"\n", same ? "  ok" : "FAIL", play_line);
        host_fails += !same;
    } else if (!strcmp(what, "playnotes")) {       /* expect playnotes N1 N2 ..: this frame's Players pitch mask */
        uint32_t want[4] = {0}, got[4];
        char *q = strstr(plat_host_line, "playnotes") + 9;
        int v, used, same;
        while (sscanf(q, "%d%n", &v, &used) == 1 && v >= 0 && v < 128)
            want[v >> 5] |= 1u << (v & 31), q += used;
        memcpy(got, play_m, sizeof got);
        same = !memcmp(want, got, sizeof got);
        printf("%s playnotes:", same ? "  ok" : "FAIL");
        for (int n = 0; n < 128; n++)
            if (got[n >> 5] >> (n & 31) & 1u)
                printf(" %d", n);
        printf("\n");
        host_fails += !same;
    } else if (!strcmp(what, "heldnotes")) {       /* expect heldnotes T N1 N2 ..: track T's gated voice / sent mask */
        uint32_t want[4] = {0}, got[4] = {0};
        char *q = strstr(plat_host_line, "heldnotes") + 9;
        int t = atoi(a), v, used, same;
        while (*q == ' ')
            q++;
        while (*q && *q != ' ')
            q++;
        while (sscanf(q, "%d%n", &v, &used) == 1 && v >= 0 && v < 128)
            want[v >> 5] |= 1u << (v & 31), q += used;
        if (t < 1 || t > NTRK) {
            printf("FAIL heldnotes %d: track 1..8\n", t);
            host_fails++;
            return 1;
        }
        engine_trk_held(t - 1, got);
        same = !memcmp(want, got, sizeof got);
        printf("%s heldnotes %d:", same ? "  ok" : "FAIL", t);
        for (int n = 0; n < 128; n++)
            if (got[n >> 5] >> (n & 31) & 1u)
                printf(" %d", n);
        printf("\n");
        host_fails += !same;
    } else if (!strcmp(what, "knobs")) {           /* expect knobs P1 P2 P3 P4: the parameter each knob of the page
                                                     * turns (TP_* names as knob's, "-" none), and the names shown */
        char pn[4][24] = {{0}};
        knob_t kn[4] = {{0}};
        int bad = 0;
        sscanf(plat_host_line, "%*s %*s %23s %23s %23s %23s", pn[0], pn[1], pn[2], pn[3]);
        page_knobs(kn);
        for (int k = 0; k < 4; k++) {
            int want = !strcmp(pn[k], "-") ? -1 : param_of(pn[k]), got = tp_page_param(ui.page, k, sel_trk());
            bad |= want != got;
        }
        printf("%s knobs %s %s %s %s: %s, %s, %s, %s\n", bad ? "FAIL" : "  ok", pn[0], pn[1], pn[2], pn[3],
               plain(kn[0].name ? kn[0].name : "-"), plain(kn[1].name ? kn[1].name : "-"),
               plain(kn[2].name ? kn[2].name : "-"), plain(kn[3].name ? kn[3].name : "-"));
        host_fails += bad;
    } else if (!strncmp(what, "par", 3) && !strchr(what, '.')) {
        printf("FAIL unknown expect %s\n", what);
        host_fails++;
    } else
        return 0;
    return 1;
}

/* ---- the song commands (tools/demos): what a player writes on the device, in fewer words. Names where the
 * screen has them, so a script reads as the pages do and survives a parameter's index moving:
 *   knob T PARAM VALUE           a knob turned to VALUE as the UI turns it (set_tp: an engine, LFO type or drum
 *                                model starts from its own defaults; FX tracks re-applied). PARAM: a TP_* name
 *                                (below) or its number; VALUE: a number, a name of the value's list (spaces as _),
 *                                a sample's name, or uN = user sample N; a kit's send1 / send2: every key's (the
 *                                kit has no track sends: each key its own, dK.send1)
 *   preset T NAME [ENGINE]       a factory preset by name (exact, else the first holding the word; else, with
 *                                ENGINE, that engine's first, with a warning)
 *   pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]]   a pattern's length, scale (sixteenths a step: h 1 2 3 4 5 6
 *                                8 16), note length %, groove amount, lock shape
 *   patloop T PAT FROM TO        a pattern's loop: steps FROM to TO (from 1)
 *   hits T PAT SOUND STRING      a drum sound on the steps: one character a step from step 1 (| and spaces skip):
 *                                . or - none, x 100, X 127, o 80, g 45, 1..9 = 14..126; a step's other sounds stay
 *                                (a drum step has one velocity: the loudest written)
 *   notes T PAT S LEN VEL N1 [N2 [N3 [N4]]]   notes on step S, LEN steps long (decimals: 0.25 steps; 0 = the
 *                                pattern's note length); N a number or a name (C4 = 60, F#3, Bb2)
 *   trick T PAT S NAME VAL[:MODE] [SOUND]  a trick (pulse hold multiply velocity rampup rampdown random porta bend
 *                                tonality jump skiplock skiptrick skip flam) at its value 1..9 (10 random), the black
 *                                keys'; skips' MODE 0 last pass, 1 not the last, 2 only the first. A third replaces the
 *                                second. SOUND (a kit, 1..11): that sound's own, on the step (as a held step's ARP)
 *   weaveset T FROM PAT RULE     track T's weave (ARP's Weave page): with track FROM's pattern PAT by RULE
 *   weave T DST A B RULE         pattern DST of track T = A woven with B (bars steps rhythm pitch: SEL's WEAVE WITH
 *                                COPIED, A the pattern, B the copy)
 *   chance T PAT S PCT|A:B [SOUND]   the step's condition; SOUND (a kit, 1..11): that sound's own
 *   nudge T PAT S TICKS          -12..12 (24 a step)
 *   lock T PAT S PARAM VALUE     a parameter lock on the step (PARAM / VALUE as knob)
 *   kitdata FILE                 the samples page's kit maker's data as JSON: a kit's layout, the models, the factory
 *                                kits' images, the factory samples' names (app/web/samples/kitdata.json)
 *   scenedef N P1 .. P10         scene N's pattern for tracks 1-8, COND, THROW (1-based; 0 = pattern 1); used
 *   scenemute N MASK             scene N's mutes: a character a track 1-8, COND, THROW (an 11th: MOD): x muted, . not
 *   scenemod N PAT|-             scene N's MOD pattern (1..8), or none
 *   track N                      track N picked as ALGORITHM picks it (1..13 as knob's; 14 the MOD track)
 *   modpat PAT LEN [SCALE]       a MOD pattern's length (1..64 steps) and scale (sixteenths a step: 1 2 3 4 5 6 8 16)
 *   modlane PAT TARGET PARAM glide|step   a lane on MOD pattern PAT: TARGET a track as knob's (1..12: T1-T8, COND,
 *                                THROW, FX 1, FX 2) with PARAM as knob's, or mst with a master value (mst's names)
 *   modval PAT TARGET PARAM S V [S V ...]   the lane's values: step S (1..64) at V (as knob's or mst's values; - none)
 *   song S:R [S:R ...]           the song: scene S (1-based) for R bars (16 sixteenths each)
 *   songloop 0|1
 *   mst NAME VALUE               a master knob (lo mid hi clip, perc mel comp pump), Master FX's slot (color: the
 *                                effect, a number or its name; camount ctone ck3 its knobs, cmix its mix, cx1..cx4 its
 *                                extras), the out page's list (pumpby kick|t1..t8|metro, release, accent on|off,
 *                                level) or Master Filter's (dfilt melf mfilt: the drums', the melodic group's and the
 *                                mix's filters, 64 off; fres their resonance)
 *   groove NAME                  the project's groove type (swing lilt weave ...)
 *   play T NOTE on|off [VEL]     a key on track T (through its player and the conductor), at any octave
 *   throw NAME on|off perc|mel [T]   a throw (mute stutter repeat fade build floor jumble warble pan octave chop
 *                                ring) held or let go, on the percussive or melodic group, or on track T only
 *   forget                       every button but GLO opens its first page again (ui.pg_last)
 *   bars N                       run N bars at the tempo (in sixteenths: 0.25 a beat), counted from the start on the
 *                                sequencer's own sixteenths while it plays (the waits never drift)
 *   stats [reset]                the peaks since the last reset: synth and drum voices, guard trips, and the load
 *                                the FM-1 would show (a model: below) */
static const char *const TPN[TP_DRUM0] = {
    "engine", "e1", "e2", "e3", "e4", "vmode", "porta", "bend", "volume", "a", "d", "s", "r", "fa", "fd", "fs", "fr",
    "cut", "res", "fenv", "ktrk", "ftype", "send1", "send2", "ltype", "lspeed", "lamt", "ldest", "lx", "lx2",
    "ctype", "camt", "ctone", "cmix", "x1", "x2", "x3", "x4", "oct", "player", "p1", "p2", "p3", "p4", "ap1", "ap2",
    "ap3", "ap4", "level", "pan", "brain", "chan"};
_Static_assert(TP_X1 == 34 && TP_OCT == 38 && TP_PLAYER == 39 && TP_CHAN == TP_DRUM0 - 1,
               "TPN: a name for every TP_* in its place");
static const char *const DPN[DP_N] = {"model", "k1", "k2", "k3", "k4", "random", "pan", "volume", "mode", "attack",
                                      "hold", "decay", "lag", "cut", "res", "fenv", "drive", "ftype", "send1",
                                      "send2"};
static int ieq(const char *a, const char *b)       /* names alike: case and '_' for ' ' */
{
    a = plain(a), b = plain(b);
    for (; *a && *b; a++, b++) {
        char x = *a == '_' ? ' ' : *a, y = *b == '_' ? ' ' : *b;
        if (x >= 'A' && x <= 'Z')
            x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (char)(y + 32);
        if (x != y)
            return 0;
    }
    return !*a && !*b;
}
static int isnum(const char *s) { return *s && strspn(s + (*s == '-'), "0123456789") == strlen(s + (*s == '-')); }
/* the open list's row NM (l chars; ci: case alike, '_' for ' '), at this level or in a submenu under it (depth
 * first, as SEL on its row would open it): its index, lst.sub the level it is at; -1: none (lst.sub as it was).
 * pick: a row that can be picked only */
static int host_row_find_at(const char *nm, size_t l, int ci, int pick, int depth)
{
    uint8_t sub[16];
    int n = 0;
    char want[64];
    snprintf(want, sizeof want, "%.*s", (int)l, nm);
    list_build();
    for (int pass = 0; pass < 2; pass++)             /* (a row in use first: PASTE is in two sections, one dimmed) */
        for (int r = 0; r < lst.n; r++) {
            char rnb[TXT_MAX];
            const char *rn = txt(lst.row[r].name, rnb);
            if ((pick && !list_pickable(r)) || (!pass && lst.row[r].off))
                continue;
            if (ci ? ieq(rn, want) : strlen(rn) == l && !strncmp(rn, nm, l))
                return r;
        }
    for (int r = 0; r < lst.n && n < 16; r++)
        if (lst.row[r].kind == LK_MENU)
            sub[n++] = lst.row[r].id;
    for (int i = 0; i < n && depth < 3; i++) {
        const int keep = lst.sub;
        int f;
        lst.sub = sub[i];
        if ((f = host_row_find_at(nm, l, ci, pick, depth + 1)) >= 0)
            return f;
        lst.sub = (uint8_t)keep;
    }
    list_build();
    return -1;
}
static int host_row_find(const char *nm, size_t l, int ci, int pick)   /* (here and under; then from the top, as HOME
                                                                      * back up and down another submenu) */
{
    const int keep = lst.sub;
    int r = host_row_find_at(nm, l, ci, pick, 0);
    if (r < 0 && keep) {
        lst.sub = SM_TOP;
        if ((r = host_row_find_at(nm, l, ci, pick, 0)) < 0) {
            lst.sub = (uint8_t)keep;
            list_build();
        }
    }
    return r;
}
static void host_die(const char *what, const char *s)
{
    printf("demo: %s \"%s\" (line: %s)\n", what, s, plat_host_line);
    exit(2);
}
static int param_of(const char *s)                 /* a TP_* name, dK.NAME (drum key K 1..11), or a number */
{
    int k;
    if (isnum(s))
        return atoi(s);
    if (s[0] == 'd' && s[1] >= '1' && s[1] <= '9') {
        int key = atoi(s + 1);
        const char *dot = strchr(s, '.');
        if (dot && key >= 1 && key <= NDRUM)
            for (k = 0; k < DP_N + DPX_N; k++)       /* (k5..k8: the key's knobs 5..8, TP_DRUMX) */
                if (k < DP_N ? ieq(dot + 1, DPN[k]) : (dot[1] == 'k' && dot[2] == (char)('5' + k - DP_N) && !dot[3]))
                    return k < DP_N ? TP_DRUM(key - 1, k) : TP_DRUMX(key - 1, k - DP_N);
        if (dot && key >= 1 && key <= NDRUM && (ieq(dot + 1, "fattack") || ieq(dot + 1, "fdecay")))   /* its filter envelope */
            return TP_DFE(key - 1, ieq(dot + 1, "fdecay") ? DFE_D : DFE_A);
    }
    for (k = 0; k < TP_DRUM0; k++)
        if (ieq(s, TPN[k]))
            return k;
    if (ieq(s, "fine"))                             /* knit's osc 2 fine (TP_O2FINE, after the kit's) */
        return TP_O2FINE;
    if (ieq(s, "rup"))                              /* the random player's octaves up (TP_RUP; p4 its octaves down) */
        return TP_RUP;
    if (ieq(s, "o2wave") || ieq(s, "o2shape"))      /* knit's osc 2 wave and shape (TP_O2WAVE, TP_O2SHAPE) */
        return s[2] == 'w' || s[2] == 'W' ? TP_O2WAVE : TP_O2SHAPE;
    if (ieq(s, "ksync") || ieq(s, "ksweep") || ieq(s, "kcross") || ieq(s, "ksub"))   /* knit's Mod page */
        return ieq(s, "ksync") ? TP_KSYNC : ieq(s, "ksweep") ? TP_KSWEEP : ieq(s, "kcross") ? TP_KCROSS : TP_KSUB;
    if (ieq(s, "kanalog"))                          /* knit's analog */
        return TP_KANALOG;
    if (ieq(s, "lowcut") || ieq(s, "hpf"))
        return TP_HPF;
    if (ieq(s, "itype") || ieq(s, "i1") || ieq(s, "i2") || ieq(s, "i3"))   /* slot 2: its effect, its knobs */
        return ieq(s, "itype") ? TP_ITYPE : TP_I1 + (s[1] - '1');
    if (ieq(s, "s1k3") || ieq(s, "s2mix"))         /* slot 1's knob 3, slot 2's mix, their extras (s1x1 .. s2x4) */
        return s[1] == '1' ? TP_S1K3 : TP_S2MIX;
    if ((s[0] == 's' || s[0] == 'S') && (s[1] == '1' || s[1] == '2') && (s[2] == 'x' || s[2] == 'X') && s[3] >= '1' &&
        s[3] <= '4' && !s[4])
        return (s[1] == '1' ? TP_S1X1 : TP_S2X1) + (s[3] - '1');
    if (ieq(s, "k1cut") || ieq(s, "kswto"))      /* knit's extras (rayon's Ops bytes: synth.h TP_K1CUT, TP_KSWTO) */
        return ieq(s, "k1cut") ? TP_K1CUT : TP_KSWTO;
    if ((s[0] == 'm' || s[0] == 'M') && (s[1] == '1' || s[1] == '2')) {   /* the mod envelopes: m1tgt, m1a, m1d, m1s,
                                                     * m1r, m1amt, m1loop (m2...) */
        static const char *const MEN[ME_N] = {"tgt", "a", "d", "s", "r", "amt", "loop"};
        for (k = 0; k < ME_N; k++)
            if (ieq(s + 2, MEN[k]))
                return TP_ME(s[1] - '1', k);
    }
    if (ieq(s, "rops") || ieq(s, "rratio") || ieq(s, "rdepth") || ieq(s, "rfb"))   /* rayon's Ops page */
        return ieq(s, "rops") ? TP_ROPS : ieq(s, "rratio") ? TP_RRATIO : ieq(s, "rdepth") ? TP_RDEPTH : TP_RFB;
    host_die("no parameter", s);
    return 0;
}
static int value_of(int t, int p, const char *s)   /* a number, a name of the value's list, uN */
{
    const tp_info_t *in = t < NTRK || t == AUX_FX1 || t == AUX_FX2 ? tp_info_par(p, proj.trk[t].par) : 0;
    if (in && in->kind == PK_NAMES && in->names)
        for (int k = in->lo; k <= in->hi; k++)
        {
            const char *nm = plain(nm_at(in->names, k));   /* (a reverb's SPU mode: "hall" or "PSX hall") */
            if (ieq(s, nm) || (!strncmp(nm, "PSX ", 4) && ieq(s, nm + 4)))
                return k;
        }
    if (in && p == TP_LDEST)                        /* (the LFO's module: "filter", "filter free", as the presets say it;
                                                     * the page shows its start alone) */
        for (int k = 0; k < NLD; k++)
            if (ieq(s, nm_at(tp_info(TP_LDEST, 0)->names, k)))
                return k;
    if (s[0] == 'u' && isnum(s + 1))
        return smp_factory() + atoi(s + 1) - 1;
    if (in && in->kind == PK_SAMPLE)                /* a sample by its name: "ah", "break" */
        for (int k = 0; k < smp_slots(); k++)
            if (ieq(s, smp_name(k)))
                return k;
    if (!isnum(s))
        host_die("no value", s);
    return atoi(s);
}
/* an FX track's values as a script set them before format 29 ("knob 11 engine hall", "knob 11 e1 85", x1..x3, level:
 * its pick, four knobs, the delay's PING WIDTH, WOBBLE, SMEAR, its return): the old ones read back from its slot, the
 * one named set, the slot again (fx.h fx_pick_slot, as project.c converts a project) */
static int fx_old_par(int k) { return k == TP_ENGINE || (k >= TP_E1 && k <= TP_E4) || (k >= TP_X1 && k <= TP_X3) || k == TP_LEVEL; }
static void fx_old_knob(int t, int k, const char *val)
{
    static const char *const FXN[NFXT] = {"chorus", "delay", "lofi", "phaser", "reverb"};
    const uint8_t *p = proj.trk[t].par;
    const int ef = p[TP_CTYPE] % NEF, dl = ef == EF_DELAY;
    int pick = dl ? FXT_DELAY : ef == EF_LOFI ? FXT_LOFI : ef == EF_PHASER ? FXT_PHASER
             : ef == EF_REVERB ? FXT_REVERB + p[TP_S1X1] % NRV : FXT_CHORUS;
    uint8_t e[4] = {p[TP_CAMT], dl ? p[TP_S1X1] : p[TP_CTONE], dl ? p[TP_CTONE] : p[TP_S1K3],
                    dl ? p[TP_S1K3] : ef == EF_REVERB ? p[TP_S1X2] : p[TP_S1X1]}, o[SL_N];
    int w = dl ? p[TP_S1X2] : 127, wob = dl ? p[TP_S1X3] : 0, smr = dl ? p[TP_S1X4] : 0, lev = p[TP_CMIX], v = -1;
    if (k == TP_ENGINE)
        for (int i = 0; i < NFXPICK && v < 0; i++)
            if (ieq(val, i < FXT_REVERB ? FXN[i] : nm_at(RV_NAME, i - FXT_REVERB)) ||   /* (an SPU mode: "hall" or "PSX hall") */
                (i >= FXT_REVERB && !strncmp(plain(nm_at(RV_NAME, i - FXT_REVERB)), "PSX ", 4) &&
                 ieq(val, plain(nm_at(RV_NAME, i - FXT_REVERB)) + 4)))
                v = i;
    if (v < 0 && !isnum(val))
        host_die("no value", val);
    v = v < 0 ? atoi(val) : v;
    if (k == TP_ENGINE)
        pick = v;
    else if (k >= TP_E1 && k <= TP_E4)
        e[k - TP_E1] = (uint8_t)v;
    else if (k == TP_LEVEL)
        lev = v;
    else
        *(k == TP_X1 ? &w : k == TP_X2 ? &wob : &smr) = v;
    fx_pick_slot(pick, e, w, wob, smr, o);
    o[SL_MIX] = (uint8_t)lev;
    for (int j = 0; j < SL_N; j++)
        set_tp(t, TP_SLOT[0][j], o[j]);
}
static int note_of(const char *s)                  /* 60, C4, F#3, Bb2 */
{
    static const int8_t L[7] = {9, 11, 0, 2, 4, 5, 7};   /* a .. g */
    int n, i = 1;
    char c = s[0];
    if (isnum(s))
        return atoi(s);
    if (c >= 'a' && c <= 'g')
        c = (char)(c - 32);
    if (c < 'A' || c > 'G')
        host_die("no note", s);
    n = L[c - 'A'];
    if (s[1] == '#')
        n++, i++;
    else if (s[1] == 'b')
        n--, i++;
    return n + 12 * (atoi(s + i) + 1);
}
static int words(char *buf, char **w, int max)     /* the script's line in words (w[0] the command) */
{
    int n = 0;
    char *p;
    snprintf(buf, 512, "%s", plat_host_line);
    for (p = strtok(buf, " \t\r\n"); p && n < max; p = strtok(0, " \t\r\n")) {
        if (p[0] == '#')
            break;
        w[n++] = p;
    }
    return n;
}
static tpat_t *pat_or_die(const char *t, const char *p)
{
    tpat_t *tp = pat_of(atoi(t), atoi(p));
    if (!tp || atoi(p) < 1)
        host_die("no track / pattern", plat_host_line);
    return tp;
}
static step_t *step_or_die(tpat_t *tp, const char *s)
{
    int k = atoi(s) - 1;
    if (k < 0 || k >= NSTEP)
        host_die("no step", s);
    return pat_stw(&pats, tp, k);
}

/* the peaks, every simulated millisecond: the voices, and the load the FM-1's Status page would show, by a model
 * of its stages (tools/perf_read.py: what each took on the FM-1, 2026-10-18; tests/scenarios/loadmodel.xy checks the
 * fit to tools/measure_load.sh, tools/demos/device_load.py the songs'). A block is a serial part on the first core
 * (the sequencer, a stretch's set-up, the mix, the master: idle LOAD_IDLE, a little more playing; the lofi and
 * the phaser, which run in time there) and a parallel part: the second core renders the effects a block behind
 * (the delay, the reverbs, the chorus: each its cost awake, a little asleep: fx_awake) and voices [0, k) (engine.c
 * split_at), the first the rest and the drum tracks, and waits for the second. The voices cost by split_at's units
 * (synth_voice_cost: an ordinary voice 4, LOAD_UNIT % of a block a unit; a drum voice 2, a drum track sounding 1).
 * A block where notes start or drums hit costs more on the first core (their set-up, in the sequencer's stage:
 * LOAD_HIT a hit, LOAD_NOTE a note). With one core both halves are on the first. */
static uint32_t st_ms, st_syn, st_drum, st_guard0, st_hi_ms;
static float st_load, st_load_sum;
#define LOAD_IDLE 9.5f
#define LOAD_PLAY 1.5f
#define LOAD_UNIT 1.5f                                      /* a cost unit, % of a block: an ordinary voice is 4 (the
                                                             * FM-1, tools/preset_prof.py 2026-10-19: 1.36 x the 1.1 of
                                                             * 2026-10-18's engines) */
#define LOAD_SYNCFX 3.0f                                   /* the lofi or the phaser, in time on the first core */
#define LOAD_DRUM_VOICE 2
#define LOAD_DRUM_TRACK 1
#define LOAD_HIT 4.5f
#define LOAD_NOTE 1.5f
#define LOAD_HIT_MS 6                                      /* a block, 5.8 ms */
static float fx_cost(int k)                                /* an effect a block behind, on the second core (%) */
{
    int mode, ef = fx_effect(FXS(k), &mode);
    if (!fx_lags(FXS(k)))
        return 0.0f;
    if (!fx_awake(FXS(k)))
        return 0.7f;
    return ef == EF_DELAY ? 3.9f : ef == EF_CHORUS ? 3.0f : mode == RV_PLATE ? 10.4f : 7.5f;
}
static float load_model(int *nsyn, int *ndrum)
{
    static uint32_t hits0, notes0;
    static float hit_ring[LOAD_HIT_MS], hit_pct;   /* each millisecond's hits and notes, the last LOAD_HIT_MS: a hit
                                                     * costs its share for LOAD_HIT_MS ms, then leaves the sum */
    static int hit_at;
    int k, v0 = 0, v1 = 0, n = 0, t;
    float serial = LOAD_IDLE + (seq.playing ? LOAD_PLAY : 0.0f), c0, c1, fx_left;
    *ndrum = 0;
    for (int i = 0; i < NVOICE; i++)
        n += synth_sounding(SY, i, i + 1);
    for (t = 0; t < NTRK; t++) {
        int nv = eng_drum[t] && dl_slot[t] != 0xFFu ? drumline_voices(DL(t)) : 0;
        if (nv) {
            v0 += LOAD_DRUM_TRACK + LOAD_DRUM_VOICE * nv;
            *ndrum += nv;
        }
    }
    {   /* hits and notes since the last millisecond */
        float now = LOAD_HIT * (float)(host_drum_hits - hits0) + LOAD_NOTE * (float)(host_note_ons - notes0);
        hit_pct += now - hit_ring[hit_at];
        hit_ring[hit_at] = now;
        hit_at = (hit_at + 1) % LOAD_HIT_MS;
        if (hit_pct < 0.0f)
            hit_pct = 0.0f;
        hits0 = host_drum_hits;
        notes0 = host_note_ons;
    }
    {   /* the effects' job runs on the second core from the block's start, beside the sequencer: what is left of it
         * when the voices start shares the second core with them (engine.c render_sub) */
        float seq_part = (seq.playing ? LOAD_PLAY : 0.0f) + hit_pct;
        fx_left = fx_cost(0) + fx_cost(1) - seq_part;
        if (fx_left < 0.0f)
            fx_left = 0.0f;
    }
    k = (int)split_at((int)(fx_left / LOAD_UNIT + 0.5f), NVOICE);
    for (int i = 0; i < NVOICE; i++)
        if (synth_sounding(SY, i, i + 1))
            *(i < k ? &v1 : &v0) += synth_voice_cost(SY, i);
    serial += hit_pct;
    *nsyn = n;
    for (t = 0; t < 2; t++)
        if (!fx_lags(FXS(t)) && fx_awake(FXS(t)))
            serial += LOAD_SYNCFX;
    c0 = LOAD_UNIT * (float)v0;
    c1 = LOAD_UNIT * (float)v1 + fx_left;
    return serial + (engine_core2_state() == 1 ? (c0 > c1 ? c0 : c1) : c0 + c1);
}
/* the model's load over MS milliseconds of the device, its mean and peak (the "meter" command; expect model_avg,
 * model_peak) */
static void meter_run(uint32_t ms)
{
    double sum = 0.0;
    meter_peak = 0.0f;
    for (uint32_t i = 0; i < ms; i++) {
        float l;
        run_ms(1);
        l = host_load;
        sum += l;
        if (l > meter_peak)
            meter_peak = l;
    }
    meter_avg = ms ? (float)(sum / ms) : 0.0f;
    printf("meter: %u ms, model load mean %.1f %%, peak %.1f %%, voices %d\n", ms, meter_avg, meter_peak, eng_voices);
}
void app_host_ms(void)
{
    int ns, nd;
    float l = host_load = load_model(&ns, &nd);      /* (every millisecond: the model keeps its hits' time) */
    if (!seq.playing)
        return;
    st_ms++;
    st_load_sum += l;
    if (l > st_load)
        st_load = l;
    if (l > 85.0f)
        st_hi_ms++;
    if ((uint32_t)ns > st_syn)
        st_syn = (uint32_t)ns;
    if ((uint32_t)nd > st_drum)
        st_drum = (uint32_t)nd;
}
static void stats_print(void)
{
    printf("stats: %.1f s playing, peak synth voices %u (of %d), peak drum voices %u, guard trips %u; "
           "model load peak %.0f %%, mean %.0f %%, over 85 %% for %u ms\n", st_ms / 1000.0, st_syn, NVOICE, st_drum,
           (unsigned)(eng_guard_count - st_guard0), st_load, st_ms ? st_load_sum / (float)st_ms : 0.0f, st_hi_ms);
    printf("look-ahead: at most %u calls a block, %u found the queue full\n", (unsigned)engine_lookahead_most(),
           (unsigned)engine_lookahead_lost());
}

/* a master value as a script writes it: a number, or for pumpby kick / t1..t8 / metro, for accent on / off */
static int mst_value(int k, const char *v)
{
    if (k == MS_PUMP_BY) {
        if (ieq(v, "kick"))
            return PB_KICK;
        if (ieq(v, "metro") || ieq(v, "metronome"))
            return PB_METRO;
        if ((v[0] == 't' || v[0] == 'T') && v[1] >= '1' && v[1] <= '8' && !v[2])
            return PB_T1 + v[1] - '1';
    }
    if (k == MS_PUMP_ACC && (ieq(v, "on") || ieq(v, "off")))
        return ieq(v, "on");
    for (int e = 0; k == MS_CTYPE && e < NEF; e++)   /* (the slot's effect by its name: "mst color tape") */
        if (ieq(v, nm_at(EF_N, e)))
            return e;
    if (!(v[0] >= '0' && v[0] <= '9'))
        host_die("not a master value", v);
    return clampi(atoi(v), 0, master_max(k));
}
static void host_env(void)                          /* LOOM_SOLO, LOOM_MST (once) */
{
    static int done;
    const char *e;
    if (done)
        return;
    done = 1;
    if ((e = getenv("LOOM_SOLO")) && *e) {
        char b[128], *p;
        uint16_t m = 0;
        snprintf(b, sizeof b, "%s", e);
        for (p = strtok(b, ", "); p; p = strtok(0, ", "))
            m |= (uint16_t)(!strcmp(p, "fx1") ? 1u << 8 : !strcmp(p, "fx2") ? 1u << 9
                            : atoi(p) >= 1 && atoi(p) <= 8 ? 1u << (atoi(p) - 1) : 0u);
        synth_host_solo = m;
    }
    if ((e = getenv("LOOM_LOOKAHEAD")) && *e)       /* the sequencer a block ahead (engine.c), or live as before */
        engine_lookahead(atoi(e) != 0);
    if ((e = getenv("LOOM_LOAD")) && *e)            /* the guard's input fixed (a script's "load N" still wins) */
        load_force = atoi(e);
#ifdef GFX_AUDIT
    if ((e = getenv("LOOM_MARGIN")) && *e)          /* the layout audit's margin check: labels N px apart (gfx_loom.c) */
        ga_margin = atoi(e);
#endif
    if ((e = getenv("LOOM_MST")) && *e)
        fx_host_stage = !strcmp(e, "raw") ? 0 : !strcmp(e, "eq") ? 1 : !strcmp(e, "comp") ? 3 : 9;
}
static void mst_override(void)                      /* LOOM_MSTSET: knobs held where it says */
{
    const char *e = getenv("LOOM_MSTSET");
    char b[256], *p;
    if (!e || !*e)
        return;
    snprintf(b, sizeof b, "%s", e);
    for (p = strtok(b, ","); p; p = strtok(0, ",")) {
        char *eq = strchr(p, '=');
        int k;
        if (!eq)
            continue;
        *eq = 0;
        for (k = 0; k < NMS && !ieq(p, MN[k]); k++)
            ;
        if (k < NMS) {
            proj.master[k] = (uint8_t)mst_value(k, eq + 1);
            engine_master(k, proj.master[k]);
        }
    }
}

/* a MOD lane's target from a script's words (modlane, modval, expect modval): mst NAME, or a track and a parameter */
static void mod_target(const char *tw, const char *pw, int *tgt, int *param)
{
    if (ieq(tw, "mst")) {
        int k;
        for (k = 0; k < NMS && !ieq(pw, MN[k]); k++)
            ;
        if (k == NMS)
            host_die("no master value", pw);
        *tgt = MODT_MST;
        *param = k;
        return;
    }
    *tgt = atoi(tw) - 1;
    if (*tgt < 0 || *tgt >= NALLTRK)
        host_die("no track", tw);
    *param = param_of(pw);
    if (*param < 0 || *param >= NTP)
        host_die("no parameter", pw);
}
static int song_cmd(const char *cmd)
{
    char buf[512], *w[80];
    int n = words(buf, w, 80), t, k;
    host_env();
    if (!strcmp(cmd, "knob")) {                     /* knob T PARAM VALUE (a name of words: "filter free") */
        static char val[80];
        if (n < 4)
            host_die("knob T PARAM VALUE", "");
        if (n > 4) {                             /* (the value's words together: until 2026-11-27 only the first was
                                                  * read, "ldest filter free" the key-synced "filter") */
            snprintf(val, sizeof val, "%s", w[3]);
            for (k = 4; k < n; k++)
                snprintf(val + strlen(val), sizeof val - strlen(val), " %s", w[k]);
            w[3] = val;
        }
        t = atoi(w[1]) - 1;
        if (t < 0 || t >= NALLTRK)
            host_die("no track", w[1]);
        k = param_of(w[2]);
        if (t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE && (k == TP_SEND1 || k == TP_SEND2)) {
            int v = value_of(t, k, w[3]);         /* a kit's send1 / send2: every key's (it has no track sends) */
            for (int d = 0; d < DL_NSOUND; d++)
                set_tp(t, TP_DRUM(d, k == TP_SEND1 ? DP_SEND1 : DP_SEND2), v);
        } else if ((t == AUX_FX1 || t == AUX_FX2) && fx_old_par(k))
            fx_old_knob(t, k, w[3]);
        else
            set_tp(t, k, value_of(t, k, w[3]));
        run_ms(1);
    } else if (!strcmp(cmd, "listdump")) {          /* listdump: the page's SEL list, a row a line (the menu inventory),
                                                     * each row's value last */
        static const char *const KIND[] = {"knob", "more", "action", "pick", "note", "head"};
        list_build();
        for (uint32_t i = 0; i < lst.n; i++) {
            int k = lst.row[i].kind, set = k == LK_PICK && pick_sets(lst.row[i].id);
            char rnb[TXT_MAX];
            printf("LIST\t%s\t%s\t%s\t%s\t%s\n", plain(page_name_of(ui.page, sel_trk())), KIND[k % 6],
                   k == LK_PICK ? (set ? "setting" : "choice") : "", txt(lst.row[i].name, rnb), list_value(i));
        }
    } else if (!strcmp(cmd, "large")) {             /* large 0|1: large type (Setup > SEL > LARGE TYPE) off or on */
        large_type_set(n > 1 && atoi(w[1]) != 0);
        run_ms(40);
    } else if (!strcmp(cmd, "bootanim")) {          /* bootanim: the start animation (boot_anim.c) from its first moment */
        sting_start();
    } else if (!strcmp(cmd, "webtables")) {         /* webtables FILE: what the presets page needs to make a knit preset
                                                     * of a Juno or Prophet patch (app/web/presets/convert.js), as JSON:
                                                     * knit's defaults, a preset's layout, the converters' parameters'
                                                     * indices and their lists' names (tools/make_pages.py) */
        static const char *const NM[] = {"engine", "e1", "e2", "e3", "e4", "x1", "fine", "kanalog", "o2wave", "o2shape",
            "x2", "x3", "ksub", "x4", "a", "d", "s", "r", "fa", "fd", "fs", "fr", "ftype", "cut", "res", "fenv", "ktrk",
            "ltype", "lspeed", "lamt", "ldest", "lx", "lx2", "hpf", "oct", "vmode", "volume", "itype", "ctype", "i1",
            "i2", "s2mix", "ksync", "ksweep", "kcross", "kswto", "k1cut", "porta", "bend"};
        FILE *f = fopen(w[1], "w");
        uint8_t par[NTP];
        if (!f)
            host_die("webtables: cannot write", w[1]);
        sound_default(par, EG_KNIT);
        memcpy(proj.trk[1].par, par, NTP);       /* (the lists' names as knit has them: tp_info_par; the LFO's with
                                                  * it a wave, as the converters set it) */
        proj.trk[1].par[TP_LTYPE] = LT_WAVE;
        fprintf(f, "{\"fmt\": %u, \"name_len\": %d, \"ntp_sound\": %d, \"knit\": %d, \"preset_len\": %u,\n",
                (unsigned)PRESETS_FORMAT, NAME_LEN, NTP_SOUND, EG_KNIT, (unsigned)sizeof(user_preset_t));
        fprintf(f, " \"ps_x\": [");
        for (k = 0; k < PS_N - NTP_SOUND; k++)
            fprintf(f, "%s%d", k ? ", " : "", PS_X[k]);
        fprintf(f, "],\n \"defaults\": [");
        for (k = 0; k < NTP; k++)
            fprintf(f, "%s%d", k ? ", " : "", par[k]);
        fprintf(f, "],\n \"params\": {");
        for (k = 0; k < (int)(sizeof NM / sizeof NM[0]); k++)
            fprintf(f, "%s\"%s\": %d", k ? ", " : "", NM[k], param_of(NM[k]));
        fprintf(f, "},\n \"lists\": {");
        for (k = 0, t = 0; k < (int)(sizeof NM / sizeof NM[0]); k++) {
            const int p = param_of(NM[k]);
            const tp_info_t *in = p == TP_ENGINE ? 0 : p == TP_LDEST ? tp_info(p, 0) : tp_info_par(p, proj.trk[1].par);
            if (p == TP_ENGINE) {                /* (the engines by name) */
                fprintf(f, "%s\"%s\": [", t++ ? ", " : "", NM[k]);
                for (int e = 0; e < NENGINE; e++)
                    fprintf(f, "%s\"%s\"", e ? ", " : "", plain(nm_at(EG_NAME, e)));
                fprintf(f, "]");
                continue;
            }
            if (!in || in->kind != PK_NAMES || !in->names)
                continue;
            fprintf(f, "%s\"%s\": [", t++ ? ", " : "", NM[k]);
            for (int v = 0; v <= in->hi; v++)
                fprintf(f, "%s\"%s\"", v ? ", " : "", v >= in->lo ? plain(nm_at(in->names, v)) : "");
            fprintf(f, "]");
        }
        fprintf(f, "}}\n");
        fclose(f);
    } else if (!strcmp(cmd, "trkname")) {           /* trkname T NAME: track T's name (_ a space; a user preset takes it) */
        t = atoi(w[1]) - 1;
        if (t < 0 || t >= NALLTRK || n < 3)
            host_die("trkname T NAME", "");
        memset(proj.trk[t].name, 0, NAME_LEN);
        for (k = 0; w[2][k] && k < NAME_LEN - 1; k++)
            proj.trk[t].name[k] = w[2][k] == '_' ? ' ' : w[2][k];
        run_ms(1);
    } else if (!strcmp(cmd, "userdump")) {          /* userdump SLOT FILE: user preset SLOT (1..16) as saved: the presets
                                                     * format (4 bytes, little-endian), then its bytes (tools/loom_presets.py) */
        FILE *f;
        k = atoi(w[1]) - 1;
        user_preset_t up;
        if (k < 0 || k >= NUSER_PRESETS || n < 3 || user_preset_get(k, &up))
            host_die("userdump SLOT FILE: no user preset", w[1]);
        if (!(f = fopen(w[2], "wb")))
            host_die("cannot write", w[2]);
        {
            const uint32_t fmt = PRESETS_FORMAT;
            fwrite(&fmt, 4, 1, f);
            fwrite(&up, sizeof up, 1, f);
        }
        fclose(f);
    } else if (!strcmp(cmd, "kitdata")) {           /* kitdata FILE: what the samples page's kit maker needs, as JSON
                                                     * (app/web/samples/kitdata.json): a kit's layout (KIT_PUT's image),
                                                     * the models (names, knobs, defaults), the factory kits' images
                                                     * (kit_factory), the factory samples' names; tests/run_tests.sh
                                                     * checks the committed one is this build's */
        FILE *f = fopen(w[1], "w");
        uint8_t img[KIT_LEN];
        const int keys = NAME_LEN + NTP_SOUND;
        if (!f)
            host_die("cannot write", w[1]);
        fprintf(f, "{\"format\": %u, \"kit_len\": %d, \"name_len\": %d, \"keys_at\": %d, \"dp_n\": %d, \"x_at\": %d, "
                   "\"dpx_n\": %d,\n \"dp\": {\"model\": %d, \"k1\": %d, \"random\": %d, \"pan\": %d, \"volume\": %d, "
                   "\"mode\": %d, \"decay\": %d},\n \"sample_model\": %d, \"nfact\": %d, \"nuser\": %d,\n \"keys\": [",
                PRESETS_FORMAT, KIT_LEN, NAME_LEN, keys, DP_N, keys + (TP_DRUMX0 - TP_DRUM0), DPX_N, DP_MODEL, DP_K1,
                DP_RANDOM, DP_PAN, DP_VOLUME, DP_MODE, DP_DECAY, DM_SAMPLE, smp_factory(), SMP_NUSER);
        for (int k = 0; k < DL_NSOUND; k++)
            fprintf(f, "%s\"%s\"", k ? ", " : "", plain(nm_at(DL_SOUND_NAME, k)));
        fprintf(f, "],\n \"models\": [");
        for (int m = 0; m < NDM; m++) {
            fprintf(f, "%s\n  {\"name\": \"%s\", \"knobs\": [", m ? "," : "", plain(nm_at(DM_NAME, m)));
            for (int j = 0; j < 4; j++)
                fprintf(f, "%s\"%s\"", j ? ", " : "", plain(nm_at(DM_KNOB, m * 4 + j)));
            fprintf(f, "], \"def\": [%d, %d, %d, %d], \"def2\": [%d, %d, %d, %d]}", DM_DEFAULT[m][0], DM_DEFAULT[m][1],
                    DM_DEFAULT[m][2], DM_DEFAULT[m][3], DM_DEFAULT2[m][0], DM_DEFAULT2[m][1], DM_DEFAULT2[m][2],
                    DM_DEFAULT2[m][3]);
        }
        fprintf(f, "],\n \"samples\": [");
        for (int i = 0; i < smp_factory(); i++)
            fprintf(f, "%s\"%s\"", i ? ", " : "", smp_name(i));
        fprintf(f, "],\n \"kits\": [");
        for (int k = 0; k <= NGKITS; k++) {
            kit_factory(k, img);
            fprintf(f, "%s\n  {\"name\": \"%s\", \"img\": [", k ? "," : "", plain(kit_name(k)));
            for (int i = 0; i < KIT_LEN; i++)
                fprintf(f, "%s%d", i ? "," : "", img[i]);
            fprintf(f, "]}");
        }
        fprintf(f, "]}\n");
        fclose(f);
    } else if (!strcmp(cmd, "sysexfile")) {         /* sysexfile FILE: each F0 .. F7 frame of a .syx as from USB (smp_frame);
                                                     * "sysex: CMD rc R" for each answer (a preset pack's USER_PUT) */
        static uint8_t buf[65536];
        FILE *f;
        size_t nb, i0 = 0, i;
        if (!(f = fopen(w[1], "rb")))
            host_die("no file", w[1]);
        nb = fread(buf, 1, sizeof buf, f);
        fclose(f);
        for (i = 0; i < nb; i++)
            if (buf[i] == 0xF0)
                i0 = i;
            else if (buf[i] == 0xF7 && i > i0) {
                if (smp_frame(buf + i0 + 1, (uint32_t)(i - i0 - 1)))
                    printf("sysex: %u rc %u\n", (unsigned)rp.b[4], (unsigned)rp.b[6]);
                run_ms(1);
            }
    } else if (!strcmp(cmd, "usersave")) {          /* usersave T SLOT: track T's sound as user preset SLOT (1..16) */
        t = atoi(w[1]) - 1;
        k = n > 2 ? atoi(w[2]) - 1 : -1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS)
            host_die("usersave T SLOT", "");
        proj.trk_sel = (uint8_t)t;
        save_user_preset(k);
        run_ms(1);
    } else if (!strcmp(cmd, "preset") && n > 2 && (w[2][0] == 'U' || w[2][0] == 'u') && isnum(w[2] + 1)) {
        t = atoi(w[1]) - 1;                         /* preset T Uk: user preset k (1..16) */
        k = atoi(w[2] + 1) - 1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS || !preset_apply(t, NPRESETS + k))
            host_die("no user preset", w[2]);
        ui.preset_i = (uint16_t)(NPRESETS + k);     /* (as PRESETS leaves it) */
        run_ms(1);
    } else if (!strcmp(cmd, "preset")) {            /* preset T NAME [ENGINE] (NAME: _ for spaces) */
        int pick = -1;
        t = atoi(w[1]) - 1;
        if (n < 3 || t < 0 || t >= NTRK)
            host_die("preset T NAME", "");
        for (k = 0; k < NPRESETS && pick < 0; k++)
            if (ieq(w[2], preset_nm(k)))
                pick = k;
        for (k = 0; k < NPRESETS && pick < 0; k++) {
            char nm[32];
            snprintf(nm, sizeof nm, "%s", w[2]);
            for (char *q = nm; *q; q++)
                if (*q == '_')
                    *q = ' ';
            if (strstr(plain(preset_nm(k)), nm))
                pick = k;
        }
        if (pick < 0 && n > 3) {
            for (k = 0; k < NENGINE; k++)
                if (ieq(w[3], nm_at(EG_NAME, k)))
                    pick = preset_first(k);
            if (pick >= 0)
                printf("demo: no preset \"%s\": %s's first, \"%s\"\n", w[2], w[3], plain(preset_nm(pick)));
        }
        if (pick < 0)
            host_die("no preset", w[2]);
        load_preset(t, pick);
        run_ms(1);
    } else if (!strcmp(cmd, "pat")) {               /* pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]] */
        static const char *const SC[NTS] = {"h", "1", "2", "3", "4", "5", "6", "8", "16"};
        tpat_t *tp = pat_or_die(w[1], w[2]);
        if (n < 4)
            host_die("pat T PAT LEN ...", "");
        tp_len_set(tp, (atoi(w[3]) < 1 ? 1 : atoi(w[3]) > NSTEP ? NSTEP : atoi(w[3])));
        if (n > 4) {
            for (k = 0; k < NTS && strcmp(w[4], SC[k]); k++)
                ;
            if (k == NTS)
                host_die("no scale", w[4]);
            tp->scale = (uint8_t)(k | (int)TP_DIR(tp) << 4);
        }
        if (n > 5)
            tp->nlen = (uint8_t)atoi(w[5]);
        if (n > 6)
            tp->groove = (int8_t)atoi(w[6]);
        if (n > 7)
            tp->shape = (uint8_t)atoi(w[7]);
    } else if (!strcmp(cmd, "hits")) {              /* hits T PAT SOUND STRING... */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        int snd = atoi(w[3]), s = 0;
        if (n < 5 || snd < 1 || snd > NDRUM)
            host_die("hits T PAT SOUND STRING", "");
        for (int i = 4; i < n; i++)
            for (const char *q = w[i]; *q; q++) {
                int vel = *q == 'x' ? 100 : *q == 'X' ? 127 : *q == 'o' ? 80 : *q == 'g' ? 45
                        : (*q >= '1' && *q <= '9') ? (*q - '0') * 14 : 0;
                step_t *st;
                if (*q == '|')
                    continue;
                if (s >= NSTEP)
                    host_die("more than 64 steps", w[i]);
                st = pat_stw(&pats, tp, s++);
                if (!vel)
                    continue;
                kit_add(st, snd);
                if (vel > st->vel)
                    st->vel = (uint8_t)vel;
            }
    } else if (!strcmp(cmd, "kpl")) {               /* kpl T SOUND TYPE AMOUNT LEVEL WHERE EVERY LEN DENSITY: a drum's player (pattern.h
                                                     * LANE_KPL), its settings as their knobs' places */
        if (n < 10)
            host_die("kpl T SOUND TYPE AMOUNT LEVEL WHERE EVERY LEN DENSITY", "");
        kp_t p = {(uint8_t)atoi(w[3]), (uint8_t)atoi(w[4]), (uint8_t)atoi(w[5]), (uint8_t)atoi(w[6]), (uint8_t)atoi(w[7]), (uint8_t)atoi(w[8]), (uint8_t)atoi(w[9])};
        for (int f = 0; f < KP_N; f++)
            step_val_put(atoi(w[1]) - 1, KP_PAT, LANE_KPL, KP_AT(atoi(w[2]) - 1) + f, kp_byte(&p, f));
    } else if (!strcmp(cmd, "euc")) {               /* euc T PAT E PULSES LEN ROT VEL [NOTE]: Euclid's entry E (a kit's
                                                     * sound 1..11, a synth track's 1) on pattern PAT (pattern.h LANE_EUC) */
        const int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, e = atoi(w[3]) - 1;
        if (n < 8 || t < 0 || t >= NSEQT || pt < 0 || pt >= NPATT || e < 0 || e >= NDRUM)
            host_die("euc T PAT E PULSES LEN ROT VEL [NOTE]", "");
        for (int k = 0; k < 4; k++)
            step_val_put(t, pt, LANE_EUC, EU_AT(e) + k, atoi(w[4 + k]) ? atoi(w[4 + k]) : LOCK_NONE);
        if (n > 8)
            step_val_put(t, pt, LANE_EUC, EU_NOTE, atoi(w[8]));
    } else if (!strcmp(cmd, "notes")) {             /* notes T PAT S LEN VEL N1 [N2 [N3 [N4]]] */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        step_t *st = step_or_die(tp, w[3]);
        uint8_t nn[SN];
        int m = 0;
        if (n < 7)
            host_die("notes T PAT S LEN VEL N1 ..", "");
        for (int i = 6; i < n && m < SN; i++)
            nn[m++] = (uint8_t)note_of(w[i]);
        step_set_notes(st, nn, m, atoi(w[5]));
        k = (int)(atof(w[4]) * 4.0 + 0.5);
        st->len = (uint8_t)(k > 0 ? step_len_code(k) : 0);
    } else if (!strcmp(cmd, "trick")) {             /* trick T PAT S NAME VAL[:MODE] */
        static const char *const TN[NSC] = {"none", "pulse", "hold", "multiply", "velocity", "rampup", "rampdown",
                                            "random", "porta", "bend", "tonality", "jump", "skiplock", "skiptrick",
                                            "skip", "flam"};
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        int v;
        if (n < 6)
            host_die("trick T PAT S NAME VAL", "");
        for (k = 1; k < NSC && !ieq(w[4], TN[k]); k++)
            ;
        if (k == NSC)
            host_die("no trick", w[4]);
        v = atoi(w[5]) - 1;
        if (v < 0 || v > (k == SC_JUMP ? JUMP_LAST : SC_RANDOM_VAL))
            host_die("a trick's value is 1..10 (a jump's 1..22)", w[5]);
        if (sc_is_skip(k))
            v = SK_VAL(v, strchr(w[5], ':') ? atoi(strchr(w[5], ':') + 1) : 0);
        if (n > 6) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[6]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("trick .. SOUND: a sound on a kit's step", w[6]);
            hit_get(t, pt, sn, snd, &h);
            if (!h.comp || h.comp == k)
                h.comp = (uint8_t)k, h.cval = (uint8_t)v;
            else
                h.comp2 = (uint8_t)k, h.cval2 = (uint8_t)v;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("trick: no lane or room", w[6]);
        } else if (!st->comp || st->comp == k) {
            st->comp = (uint8_t)k;
            st->cval = (uint8_t)v;
        } else {
            st->comp2 = (uint8_t)k;
            st->cval2 = (uint8_t)v;
        }
    } else if (!strcmp(cmd, "weaveset")) {          /* weaveset T FROM PAT RULE: track T weaves with track FROM's PAT */
        static const char *const RN2[NWV] = {"bars", "steps", "rhythm", "pitch"};
        int t = atoi(w[1]) - 1, r = -1;
        for (k = 0; k < NWV; k++)
            if (n > 4 && ieq(w[4], RN2[k]))
                r = k;
        if (n < 5 || t < 0 || t >= NSEQT || r < 0)
            host_die("weaveset T FROM PAT bars|steps|rhythm|pitch", "");
        weave_set(t, atoi(w[2]), atoi(w[3]) - 1, r);
    } else if (!strcmp(cmd, "wvpat")) {             /* wvpat PAT LEN: the WEAVE track's pattern, emptied, LEN sixteenths */
        int p = atoi(w[1]) - 1, l = n > 2 ? atoi(w[2]) : 16;
        if (p < 0 || p >= NPATT || (l != 16 && l != 32 && l != 48 && l != 64))
            host_die("wvpat PAT 16|32|48|64", "");
        memset(&pats.weave[p], 0, sizeof pats.weave[p]);
        pats.weave[p].len = (uint8_t)l;
    } else if (!strcmp(cmd, "wvstep")) {            /* wvstep PAT S TRACKS LEN: a WEAVE step, as REC writes it (TRACKS
                                                     * 1-8, c = COND, t = THROW, by commas; LEN sixteenths) */
        int p = atoi(w[1]) - 1, s = atoi(w[2]) - 1;
        uint32_t m = 0;
        char b[32], *q;
        if (n < 5 || p < 0 || p >= NPATT || s < 0 || s >= WV_NSTEP || atoi(w[4]) < 1 || atoi(w[4]) > WV_NSTEP)
            host_die("wvstep PAT S TRACKS LEN", "");
        snprintf(b, sizeof b, "%s", w[3]);
        for (q = strtok(b, ","); q; q = strtok(0, ","))
            m |= *q == 'c' ? 1u << AUX_BRAIN : *q == 't' ? 1u << AUX_PUNCH
                 : atoi(q) >= 1 && atoi(q) <= NTRK ? 1u << (atoi(q) - 1) : 0u;
        if (!m)
            host_die("no track to weave", w[3]);
        pats.weave[p].st[s].m0 = (uint8_t)m;
        pats.weave[p].st[s].m1 = (uint8_t)(m >> 8);
        pats.weave[p].st[s].len = (uint8_t)atoi(w[4]);
    } else if (!strcmp(cmd, "sceneweave")) {        /* sceneweave N PAT: scene N plays the WEAVE track's PAT */
        int sc = atoi(w[1]) - 1;
        if (sc < 0 || sc >= NSCENE || n < 3 || atoi(w[2]) < 1 || atoi(w[2]) > NPATT)
            host_die("sceneweave N PAT", "");
        pats.scene[sc].weave = (uint8_t)(atoi(w[2]) - 1);
    } else if (!strcmp(cmd, "weave")) {             /* weave T DST A B RULE: pattern DST = A woven with B */
        static const char *const RN[NWV] = {"bars", "steps", "rhythm", "pitch"};
        tpat_t *d = pat_or_die(w[1], w[2]), *a = pat_or_die(w[1], w[3]), *b = pat_or_die(w[1], w[4]);
        int r = -1;
        for (k = 0; k < NWV; k++)
            if (n > 5 && ieq(w[5], RN[k]))
                r = k;
        if (r < 0 || d == a || d == b)
            host_die("weave T DST A B bars|steps|rhythm|pitch (DST another pattern)", "");
        {
            int tk = atoi(w[1]) - 1, kd = tk == AUX_PUNCH ? WK_FX : host_kit(tk) ? WK_KIT : WK_MEL;
            pattern_woven(&pats, d, a, kd, b, kd, r);
        }
    } else if (!strcmp(cmd, "chance")) {            /* chance T PAT S PCT|A:B|FILL[PCT]|LAST[PCT]|NOTFILL */
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        if (n < 5)
            host_die("chance T PAT S PCT|A:B|FILL[PCT]|LAST[PCT]|NOTFILL", "");
        if (!strcmp(w[4], "NOTFILL"))
            k = COND_NFILL;
        else if (!strncmp(w[4], "FILL", 4) || !strncmp(w[4], "LAST", 4)) {
            int pc = w[4][4] ? atoi(w[4] + 4) : 100;
            if (pc != 100 && pc != 75 && pc != 50 && pc != 25)
                host_die("FILL / LAST: 100, 75, 50 or 25", w[4]);
            k = (w[4][0] == 'F' ? COND_FILL : COND_LAST) + (100 - pc) / 25;
        } else if (strchr(w[4], ':')) {
            int A = atoi(w[4]), B = atoi(strchr(w[4], ':') + 1), a2, b2;
            for (k = 0; k < COND_NAB; k++) {
                cond_ab(k, &a2, &b2);
                if (a2 == A && b2 == B)
                    break;
            }
            if (k == COND_NAB)
                host_die("no cycle", w[4]);
            k += COND_AB;
        } else
            k = atoi(w[4]);
        if (n > 5) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[5]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("chance .. SOUND: a sound on a kit's step", w[5]);
            hit_get(t, pt, sn, snd, &h);
            h.cond = (uint8_t)k;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("chance: no lane or room", w[5]);
        } else
            st->cond = (uint8_t)k;
    } else if (!strcmp(cmd, "nudge")) {
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        st->nudge = (int8_t)atoi(w[4]);
    } else if (!strcmp(cmd, "lock")) {              /* lock T PAT S PARAM VALUE */
        int p, l, s = atoi(w[3]) - 1;
        if (n < 6 || s < 0 || s >= NSTEP)
            host_die("lock T PAT S PARAM VALUE", "");
        pat_or_die(w[1], w[2]);
        t = atoi(w[1]) - 1;
        p = param_of(w[4]);
        if (p < 0 || p >= NTP)
            host_die("no parameter", w[4]);
        l = lane_alloc(pats.lane, t, atoi(w[2]) - 1, p, s);
        if (l < 0)
            host_die("the lanes are full", "");
        pats.lane[l].val[LV(s)] = (uint8_t)value_of(t, p, w[5]);
    } else if (!strcmp(cmd, "patloop")) {           /* patloop T PAT FROM TO */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        if (n < 5 || atoi(w[3]) < 1 || atoi(w[4]) < atoi(w[3]) || atoi(w[4]) > NSTEP)
            host_die("patloop T PAT FROM TO", "");
        tp->lstart = (uint8_t)(atoi(w[3]) - 1);
        tp->lend = (uint8_t)atoi(w[4]);
    } else if (!strcmp(cmd, "scenedef")) {          /* scenedef N P1 .. P10 ("-": no pattern, tracks 1..8) */
        int sc = atoi(w[1]) - 1;
        if (sc < 0 || sc >= NSCENE)
            host_die("no scene", w[1]);
        for (t = 0; t < NSEQT; t++)
            pats.scene[sc].pat[t] = (uint8_t)(n > 2 + t && w[2 + t][0] == '-' && t < NTRK ? PAT_NONE   /* ("-": none) */
                                              : n > 2 + t && atoi(w[2 + t]) > 0 ? (atoi(w[2 + t]) - 1) % NPATT : 0);
        pats.scene[sc].used = 1;
        pats.scene[sc].brain_key = seq.brain_key;
        pats.scene[sc].brain_scale = seq.brain_scale;
    } else if (!strcmp(cmd, "scenemute")) {         /* scenemute N MASK */
        int sc = atoi(w[1]) - 1;
        uint16_t m = 0;
        if (sc < 0 || sc >= NSCENE || n < 3)
            host_die("scenemute N MASK", "");
        for (t = 0; t <= MOD_BIT && w[2][t]; t++)
            if (w[2][t] == 'x')
                m |= (uint16_t)(1u << t);
        pats.scene[sc].mute = m;
    } else if (!strcmp(cmd, "track")) {             /* track N: track N picked, as ALGORITHM picks it (14: MOD) */
        t = atoi(w[1]) - 1;
        if (t < 0 || t > AUX_MOD)
            host_die("track N (1..14)", "");
        track_select(t);
        run_ms(1);
    } else if (!strcmp(cmd, "scenemod")) {          /* scenemod N PAT|- */
        int sc = atoi(w[1]) - 1, pt = n > 2 && strcmp(w[2], "-") ? atoi(w[2]) : 0;
        if (sc < 0 || sc >= NSCENE || n < 3 || pt < 0 || pt > NPATT)
            host_die("scenemod N PAT|-", "");
        pats.scene_mod[sc] = (uint8_t)pt;
    } else if (!strcmp(cmd, "modpat")) {            /* modpat PAT LEN [SCALE] */
        static const char *const SC[NTS] = {"h", "1", "2", "3", "4", "5", "6", "8", "16"};
        int pt = atoi(w[1]) - 1;
        if (n < 3 || pt < 0 || pt >= NPATT || atoi(w[2]) < 1 || atoi(w[2]) > MOD_STEPS)
            host_die("modpat PAT LEN [SCALE]", "");
        md_len_set(&pats.mod[pt], atoi(w[2]));
        if (n > 3) {
            for (k = TS_1; k < NTS && strcmp(w[3], SC[k]); k++)
                ;
            if (k == NTS)
                host_die("no MOD scale (1 2 3 4 5 6 8 16)", w[3]);
            pats.mod[pt].scale = (uint8_t)k;
        }
    } else if (!strcmp(cmd, "cuts")) {
        static const char *const OP[] = {"add", "remove", "move", "even", "clear"};
        int op = 0;
        while (n > 2 && op < 5 && !ieq(w[2], OP[op]))
            op++;
        if (n < 3 || op == 5 || n < (op == 4 ? 3 : op == 2 ? 5 : 4))
            host_die("cuts T add K | remove K | move K D | even N | clear", "");
        k = op < 3 ? atoi(w[3]) - 1 : 0;
        cut_why = cuts_change(atoi(w[1]) - 1, CE_ADD + op, k, op == 2 ? atoi(w[4]) : op == 3 ? atoi(w[3]) : 0);
        printf("  cuts: %s\n", CE_NAME[cut_why]);
        run_ms(5);
    } else if (!strcmp(cmd, "rawlane")) {
        lane_t *l = pats.lane;
        while (l < pats.lane + NLANE && l->used)
            l++;
        if (n < 4 || l == pats.lane + NLANE)
            host_die("rawlane TRK PAT PARAM V..: no lane left, or too few words", "");
        l->trk = (uint8_t)strtol(w[1], 0, 0);
        l->pat = (uint8_t)strtol(w[2], 0, 0);
        l->param = (uint16_t)strtol(w[3], 0, 0);
        for (k = 0; k < PAGE_STEPS; k++)
            l->val[k] = k + 4 < n ? (uint8_t)strtol(w[k + 4], 0, 0) : LOCK_NONE;
        l->gen++;
        l->used = 1;
        mark_dirty();
    } else if (!strcmp(cmd, "lanefill")) {
        int want = atoi(w[1]);
        for (k = 0; !want && k < NLANE; k++)
            if (pats.lane[k].used && pats.lane[k].trk == NTRK - 1 && pats.lane[k].pat == NPATT - 1)
                lane_clear(pats.lane, k);
        for (k = 0; want && lane_count(pats.lane) < want && k < NTP; k++)
            lane_alloc(pats.lane, NTRK - 1, NPATT - 1, k, 0);
    } else if (!strcmp(cmd, "cutsweep")) {
        cuts_sweep();
    } else if (!strcmp(cmd, "undo") || !strcmp(cmd, "redo")) {
        do_undo(cmd[0] == 'r');
        run_ms(5);
    } else if (!strcmp(cmd, "undosize")) {
        host_fails += expect_val(cmd, (int)sizeof undo.u, w[1]);
    } else if (!strcmp(cmd, "modlane")) {           /* modlane PAT TARGET PARAM SHAPE: step, linear (or glide),
                                                     * ease_in, ease_out, smooth */
        static const char *const SH[NLS] = {"step", "linear", "ease_in", "ease_out", "smooth"};
        int pt = atoi(w[1]) - 1, tg, pm, l, sh = -1;
        for (int i = 0; n >= 5 && i < NLS; i++)
            if (!strcmp(w[4], SH[i]))
                sh = i;
        if (n >= 5 && !strcmp(w[4], "glide"))
            sh = LS_LINEAR;
        if (n < 5 || pt < 0 || pt >= NPATT || sh < 0)
            host_die("modlane PAT TARGET PARAM step|linear|glide|ease_in|ease_out|smooth", "");
        mod_target(w[2], w[3], &tg, &pm);
        l = mod_lane_add(pats.lane, pt, tg, pm, sh);
        if (l < 0)
            host_die(l == -2 ? "eight lanes a MOD pattern" : "the lanes are full", "");
        pats.lane[l].pat = (uint8_t)(pt | lane_shape_bits(sh));
    } else if (!strcmp(cmd, "modval")) {            /* modval PAT TARGET PARAM S V [S V ...] */
        int pt = atoi(w[1]) - 1, tg, pm, l;
        if (n < 6 || pt < 0 || pt >= NPATT)
            host_die("modval PAT TARGET PARAM S V ..", "");
        mod_target(w[2], w[3], &tg, &pm);
        if ((l = mod_lane_find(pats.lane, pt, tg, pm)) < 0)
            host_die("no such MOD lane (modlane first)", plat_host_line);
        for (int i = 4; i + 1 < n; i += 2) {
            int st = atoi(w[i]) - 1;
            if (st < 0 || st >= MOD_STEPS)
                host_die("no step", w[i]);
            const int j = mod_lane_pgw(pats.lane, l, st);   /* (its page's lane) */
            if (j < 0)
                host_die("the lanes are full", "");
            pats.lane[j].val[LV(st)] = !strcmp(w[i + 1], "-") ? LOCK_NONE
                                 : (uint8_t)(tg == MODT_MST ? mst_value(pm, w[i + 1]) : value_of(tg, pm, w[i + 1]));
        }
    } else if (!strcmp(cmd, "song")) {              /* song S:R ... */
        pats.song.len = 0;
        for (int i = 1; i < n && pats.song.len < NSONG; i++) {
            int sc = atoi(w[i]) - 1, r = strchr(w[i], ':') ? atoi(strchr(w[i], ':') + 1) : 1;
            if (sc < 0 || sc >= NSCENE || r < 1 || r > SONG_BARS)
                host_die("a song slot is S:R (scene 1..32, 1..64 bars)", w[i]);
            pats.song.slot[pats.song.len].scene = (uint8_t)sc;
            pats.song.slot[pats.song.len].rise = 0;
            slot_tail_set(&pats.song.slot[pats.song.len], 0);
            pats.song.slot[pats.song.len++].rep = (uint8_t)r;
        }
    } else if (!strcmp(cmd, "riser")) {             /* riser SLOT RISE TAIL: a riser at the end of song slot SLOT (from 1): RISE
                                                     * 0 off, 1, 2, 4 (bars); TAIL cut, beat, bar, 2bars */
        static const char *const TN[NTAIL] = {"cut", "beat", "bar", "2bars"};
        int k = n > 1 ? atoi(w[1]) - 1 : -1, b = n > 2 ? atoi(w[2]) : -1, tl = -1;
        for (int i = 0; n > 3 && i < NTAIL; i++)
            if (ieq(w[3], TN[i]))
                tl = i;
        if (n < 3 || k < 0 || k >= pats.song.len || (b != 0 && b != 1 && b != 2 && b != 4) || (n > 3 && tl < 0))
            host_die("riser SLOT 0|1|2|4 [cut|beat|bar|2bars]", "");
        pats.song.slot[k].rise = (uint8_t)(b == 4 ? 3 : b);
        slot_tail_set(&pats.song.slot[k], tl < 0 ? 0 : tl);
    } else if (!strcmp(cmd, "songcut")) {           /* songcut SLOT 0..3: the cut at the end of song slot SLOT (from 1): off, 1, 2 beats, a bar */
        int k = n > 2 ? atoi(w[1]) - 1 : -1;
        if (k < 0 || k >= pats.song.len || pats.song.slot[k].rise || atoi(w[2]) < 0 || atoi(w[2]) >= NCUT)
            host_die("songcut SLOT 0..3 (a slot without a riser)", "");
        slot_tail_set(&pats.song.slot[k], atoi(w[2]));
    } else if (!strcmp(cmd, "songold")) {           /* the song as before 0.44 (song_ends): a slot's riser leads into it; turned at the load */
        pats.song.ends = 0;
    } else if (!strcmp(cmd, "songloop"))
        pats.song.loop = (uint8_t)(atoi(w[1]) != 0);
    else if (!strcmp(cmd, "mst")) {                 /* mst NAME VALUE (MN: the knobs, then pumpby, release, accent,
                                                     * level: the out page's list) */
        for (k = 0; k < NMS && !ieq(w[1], MN[k]); k++)
            ;
        if (k == NMS || n < 3)
            host_die("no master knob", w[1]);
        proj.master[k] = (uint8_t)mst_value(k, w[2]);
        engine_master(k, proj.master[k]);
        mst_override();
        run_ms(1);
    } else if (!strcmp(cmd, "groove")) {
        for (k = 0; k < NGROOVE && !ieq(w[1], nm_at(GR_NAME, k)); k++)
            ;
        if (k == NGROOVE)
            host_die("no groove", w[1]);
        set_groove_type(k);
    } else if (!strcmp(cmd, "play")) {              /* play T NOTE on|off [VEL] */
        if (n < 4)
            host_die("play T NOTE on|off [VEL]", "");
        engine_key(atoi(w[1]) - 1, note_of(w[2]), !strcmp(w[3], "on"), n > 4 ? atoi(w[4]) : 100);
        run_ms(1);
    } else if (!strcmp(cmd, "throw")) {             /* throw NAME on|off perc|mel [T]: HOME + its key */
        int fx;
        for (k = 0; k < NPUNCH && !ieq(w[1], nm_at(PUNCH_NAME, k)); k++)
            ;
        if (k == NPUNCH || n < 4)
            host_die("throw NAME on|off perc|mel [T]", w[1]);
        fx = k + (!strcmp(w[3], "mel") ? PX_MEL : 0);
        engine_punch(fx, !strcmp(w[2], "on"), n > 4 ? atoi(w[4]) - 1 : -1);
        run_ms(1);
    } else if (!strcmp(cmd, "forget")) {            /* the page each button but GLO remembers */
        memset(ui.pg_last, 0, G_GLO);
    } else if (!strcmp(cmd, "bars")) {              /* on the sequencer's sixteenths while it plays: no drift */
        static uint32_t mark, base, last;           /* (base: the sixteenths before a loop's jumps back, which start
                                                     * step_tick again: the count goes on across them) */
        uint32_t six = (uint32_t)(atof(w[1]) * 16.0 + 0.5), guard = 0;
        if (!seq.playing) {
            run_ms((uint32_t)(atof(w[1]) * 240000.0 / seq_tempo(&seq) + 0.5));
            mark = base = last = 0;
        } else {
            if (seq.step_tick < last && seq.cl_on)
                base += last + 1u;
            else if (seq.step_tick < last || base + seq.step_tick + 1u < mark)   /* (started again) */
                mark = base = 0;
            last = seq.step_tick;
            mark += six;
            while (seq.playing && base + seq.step_tick < mark && guard++ < 600000u) {
                run_ms(1);
                if (seq.step_tick < last && seq.cl_on)   /* (the loop's jump: its tick 0 is the one after last) */
                    base += last + 1u;
                last = seq.step_tick;
            }
        }
    }
    else if (!strcmp(cmd, "work"))                     /* work: the blocks' work since the last (LOOM_WORK=1) */
        work_print();
    else if (!strcmp(cmd, "seqbench"))                 /* seqbench BARS [FILE]: the sequencer alone (LOOM_WORK=1) */
        seq_bench(n > 1 ? atoi(w[1]) : 64, n > 2 ? w[2] : 0);
    else if (!strcmp(cmd, "seqfire"))                  /* seqfire N [SIXTEENTH]: one firing call, replayed N times */
        seq_fire(n > 1 ? atoi(w[1]) : 1000, n > 2 ? atoi(w[2]) : 1);
    else if (!strcmp(cmd, "stats")) {
        if (n > 1 && !strcmp(w[1], "reset")) {     /* (quietly) */
            st_ms = st_syn = st_drum = st_hi_ms = 0;
            st_load = st_load_sum = 0.0f;
            st_guard0 = eng_guard_count;
            mst_override();
        } else
            stats_print();
    } else
        return 0;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    if (song_cmd(cmd))
        return 1;
    if (!strcmp(cmd, "expect"))
        return expect_more(a, b, c, d);
#if LOOM_CARD
    if (!strcmp(cmd, "cardpcm")) {                  /* cardpcm PATH OUT: the card's file PATH as the FM-1 reads it
                                                     * (card.c cs_read: a packed one decoded), int16 frames to OUT */
        static cs_src_t sr;
        static int16_t x[2048];
        FIL f;
        FILE *o = fopen(b, "wb");
        int rc = o ? cs_open(a, &sr, &f) : -1;
        for (uint32_t f0 = 0; rc == 0 && f0 < sr.frames; f0 += 1024u / sr.ch) {
            const uint32_t n = sr.frames - f0 < 1024u / sr.ch ? sr.frames - f0 : 1024u / sr.ch;
            if ((rc = cs_read(&f, &sr, f0, n, x)) == 0)
                fwrite(x, 2, n * sr.ch, o);
        }
        if (rc == 0 || o)
            f_close(&f);
        if (o)
            fclose(o);
        printf("%s cardpcm %s: %d (%u frames, %u ch)\n", rc ? "FAIL" : "  ok", a, rc, (unsigned)sr.frames, (unsigned)sr.ch);
        host_fails += rc != 0;
        run_ms(1);
        return 1;
    }
#endif
    if (!strcmp(cmd, "listgo")) {                   /* listgo NAME: the open SEL list's row NAME picked (as SELECT
                                                     * would; case alike), in a submenu if it is there */
        const int r = host_row_find(a, strlen(a), 1, 0);
        if (r >= 0) {
            lst.sel = (uint8_t)r;
            list_scroll(0);
        }
        run_ms(1);
        return 1;
    }
    if (!strcmp(cmd, "drumhit")) {                  /* drumhit K VEL: the selected kit track's key K (from 1) hit at VEL,
                                                     * as a step plays it */
        s_drum(0, proj.trk_sel, atoi(a) - 1, atoi(b), 0, 0, 0);
        return 1;
    }
    if (!strcmp(cmd, "rowval") || !strcmp(cmd, "norow")) {   /* rowval NAME = VALUE: the open list's row NAME shows
                                                               * VALUE; norow NAME: the list has no row NAME */
        int val = cmd[0] == 'r';
        const char *nm = plat_host_line + (val ? 6 : 5), *eq;
        size_t l, vl = 0;
        while (*nm == ' ')
            nm++;
        eq = val ? strstr(nm, " = ") : 0;
        l = eq ? (size_t)(eq - nm) : strcspn(nm, "\r\n");
        while (l && nm[l - 1] == ' ')
            l--;
        if (eq)
            vl = strcspn(eq + 3, "\r\n");
        {
            const int keep = lst.sub, r = host_row_find(nm, l, 0, 0);   /* (in a submenu too; the list left as it was) */
            if (r >= 0) {
                int bad = !val || strlen(list_value(r)) != vl || strncmp(list_value(r), eq + 3, vl);
                printf("%s %s %.*s: \"%s\"\n", bad ? "FAIL" : "  ok", cmd, (int)l, nm, list_value(r));
                host_fails += bad;
                lst.sub = (uint8_t)keep;
                list_build();
                return 1;
            }
        }
        printf("%s %s %.*s: not in the list\n", val ? "FAIL" : "  ok", cmd, (int)l, nm);
        host_fails += val;
        return 1;
    }
    if (!strcmp(cmd, "row")) {                      /* row NAME: the open list's row of that name picked (as SELECT
                                                     * would: remembered), whatever the order; none: a failure */
        const char *nm = plat_host_line + 3;
        size_t l;
        while (*nm == ' ')
            nm++;
        l = strcspn(nm, "\r\n");
        while (l && nm[l - 1] == ' ')
            l--;
        {
            const int sub_was = lst.sub, r = host_row_find(nm, l, 0, 1);   /* (into the submenu that has it, as SEL on
                                                                       * its rows would go) */
            if (r >= 0) {
                if (lst.sub != sub_was)
                    lst.sel = lst.top = 0;
                list_move(r - lst.sel);
                sp_in_t = plat_ms();                 /* (as a turn of SELECT: the reader says the row) */
                run_ms(80);
                return 1;
            }
        }
        printf("  FAIL row %.*s: not in the list%s\n", (int)l, nm, lst.open ? "" : " (no list open)");
        host_fails++;
        return 1;
    }
    if (!strcmp(cmd, "passkey")) {                  /* passkey N: a pairing waits for code N to be typed (-1 none) */
        sim_passkey = atoi(a);
        run_ms(1);
    } else if (!strcmp(cmd, "param")) {             /* param T P V */
        int t = atoi(a) - 1, p = param_of(b), v = atoi(c);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP) {
            printf("no param %s %s\n", a, b);
            exit(2);
        }
        proj.trk[t].par[p] = (uint8_t)v;
        engine_set(t, p, v);
        run_ms(1);
#if LOOM_CARD
    } else if (!strcmp(cmd, "msload")) {            /* msload T PATH [WANT]: the .sfz at PATH (under the samples folder)
                                                     * picked on track T's instrument knob; WANT its value expected */
        char full[300], at[MS_PATH];
        int v = -1, t = atoi(a) - 1;
        snprintf(full, sizeof full, CS_SAMPLES "/%s", b);
        for (uint32_t i = 0; i < ms_count(); i++)
            if (!ms_list_get(i, at) && !strcmp(at, full))
                v = ms_take(i, t);
        if (v > 0) {
            proj.trk[t].par[TP_E1] = (uint8_t)v;
            engine_set(t, TP_E1, v);
        }
        printf("%s msload %s %s: %d\n", !c[0] || v == atoi(c) ? "  ok" : "FAIL", a, b, v);
        host_fails += c[0] && v != atoi(c);
        run_ms(1);
    } else if (!strcmp(cmd, "cardload")) {          /* cardload SLOT PATH [RC]: the card's file into user slot SLOT (from
                                                     * 1), its start into the flash (cstore.c); RC the answer expected
                                                     * (default 0) */
        const int codec = strchr(b, ':') ? atoi(b) : 0;   /* (PATH, or CODEC:PATH: 1 16-bit, 3 DD4) */
        const char *path = strchr(b, ':') ? strchr(b, ':') + 1 : b;
        int rc = cse_load(atoi(a) - 1, path, codec), want = c[0] ? atoi(c) : 0;
        printf("%s cardload %s %s: %d (%s, %d sectors free)\n", rc == want ? "  ok" : "FAIL", a, b, rc,
               smp_name(smp_factory() + atoi(a) - 1), cse_free_sectors());
        host_fails += rc != want;
        run_ms(1);
    } else if (!strcmp(cmd, "cardstreams")) {       /* cardstreams: each card stream that plays, for finding a dry one */
        for (int i = 0; i < NCS; i++)
            if (smp_cs[i].src || smp_cs[i].dry)
                printf("stream %d: %s ch %u ring %u frames, head %u at %u, rd %u hi %u end %u, %.0f fps, dry %u\n", i,
                       smp_cs[i].src ? "on" : "off", smp_cs[i].ch, (unsigned)smp_cs[i].cap, (unsigned)smp_cs[i].head_n,
                       (unsigned)smp_cs[i].h0, (unsigned)smp_cs[i].rd, (unsigned)smp_cs[i].hi, (unsigned)smp_cs[i].end,
                       (double)smp_cs[i].fps, (unsigned)smp_cs[i].dry);
        run_ms(1);
    } else if (!strcmp(cmd, "cardstat_reset")) {    /* cardstat_reset: expect carddrysum counts from here */
        memset(&cs_stat, 0, sizeof cs_stat);
    } else if (!strcmp(cmd, "cardclear")) {         /* cardclear SLOT: user slot SLOT emptied */
        cse_clear(atoi(a) - 1);
        run_ms(1);
    } else if (!strcmp(cmd, "cardcheck")) {         /* cardcheck: the slots' files read again (as at boot) */
        if (plat_sd_start() == 0) {
            cse_check();
            clib_scan();
            if (a[0] == 'b')                        /* cardcheck boot: the project's table too, as at boot */
                lcard_boot();
        } else
            cse_gone();
        run_ms(1);
#if FM1B_USB_DRIVE
    } else if (!strcmp(cmd, "drive")) {             /* drive usb | drive host | drive mcard: USB PORT host with CARD on a
                                                     * USB drive, host with the m-card, standard (ui.c A_USB_HOST, A_CARD) */
        const int usb = !strcmp(a, "usb"), host = usb || !strcmp(a, "host");
        proj.rsv[9] = (uint8_t)((proj.rsv[9] & ~(DRIVE_USB | USB_HOST_ON)) | (usb ? DRIVE_USB : 0u) |
                                (host ? USB_HOST_ON : 0u));
        mark_dirty();
        app_usb_port();
        run_ms(1);
#endif
    } else if (!strcmp(cmd, "cutwrites")) {         /* cutwrites: counted from 0 */
        csc_writes = 0;
    } else if (!strcmp(cmd, "cardout")) {           /* cardout: the FM-1 started without its card (its samples silent,
                                                     * the projects only on it out of reach) */
        lp_card = 0;
        cse_gone();
        slot_known = 0;
        run_ms(1);
    } else if (!strcmp(cmd, "cardin")) {            /* cardin: started again with the card in (as at boot) */
        if (plat_sd_start() == 0) {
            lproj_mount();
            cse_check();
            clib_scan();
            lcard_boot();
        }
        run_ms(1);
    } else if (!strcmp(cmd, "cardscan")) {          /* cardscan: the flash's entries read again (as at boot) */
        cse_scan();
        run_ms(1);
    } else if (!strcmp(cmd, "cardlist")) {          /* cardlist: the folder's list made again if it changed (as at boot) */
        const uint32_t m = clib_made;
        int n = clib_scan();
        printf("cardlist: %d files%s\n", n, clib_made != m ? " (made)" : "");
        run_ms(1);
    } else if (!strcmp(cmd, "cardmv")) {            /* cardmv A B: a file on the card renamed */
        printf("cardmv %s %s: %d\n", a, b, (int)f_rename(a, b));
    } else if (!strcmp(cmd, "cardrm")) {            /* cardrm A: a file on the card removed */
        printf("cardrm %s: %d\n", a, (int)f_unlink(a));
#endif
    } else if (!strcmp(cmd, "samples")) {           /* samples FILE: the user bank as uploaded */
        static uint8_t img[SMP_BANK_SIZE + 1];
        FILE *bf = fopen(a, "rb");
        size_t nb;
        uint32_t v;
        if (!bf) {
            printf("no bank %s\n", a);
            exit(2);
        }
        memset(img, 0xFF, sizeof img);
        nb = fread(img, 1, sizeof img, bf);
        fclose(bf);
        if (nb > SMP_BANK_SIZE) {
            printf("bank %s: larger than the bank's windows (%u B)\n", a, (unsigned)SMP_BANK_SIZE);
            exit(2);
        }
        smp_user_drop();
        for (v = 0; v < SMP_BANK_SIZE; v += 0x1000u) {   /* as written: each sector erased, then the image's */
            uint32_t off;
            smp_reg_of(v, &off);
            plat_data_erase(off);
            plat_data_write(off, img + v, 0x1000u);
        }
        smp_user_scan();
        printf("samples: %s, %d B, %d user samples\n", a, (int)nb, smp_user_slots());
        run_ms(1);
    } else if (!strcmp(cmd, "readback")) {          /* readback IMG: the bank read back through SMP_READ (as the samples
                                                     * page reads it), the header's used part and the data, against IMG */
        static uint8_t img[SMP_BANK_SIZE], got[SMP_BANK_SIZE];
        FILE *rf = fopen(a, "rb");
        uint32_t nb, off, bad = 0, i;
        if (!rf) {
            printf("no image %s\n", a);
            exit(2);
        }
        nb = (uint32_t)fread(img, 1, sizeof img, rf);
        fclose(rf);
        for (off = 0; off < nb; off += SB_READ_MAX) {
            uint32_t want = nb - off < SB_READ_MAX ? nb - off : SB_READ_MAX;
            uint8_t fr[10] = {SB_HDR0, SB_HDR1, SB_HDR2, SB_READ, 0, (uint8_t)(off & 127u), (uint8_t)(off >> 7 & 127u),
                              (uint8_t)(off >> 14 & 127u), (uint8_t)(want & 127u), (uint8_t)(want >> 7)};
            if (!smp_frame(fr, sizeof fr) || rp.b[4] != SB_READ || rp.b[9]) {
                printf("readback: read at %u not answered or failed\n", (unsigned)off);
                exit(2);
            }
            if (rp_unpack(rp.b + 10, rp.n - 11u, got + off, want) != want) {
                printf("readback: read at %u short\n", (unsigned)off);
                exit(2);
            }
        }
        for (i = 0; i < nb; i++)                     /* (the header past its entries: zeros in the image, 0xFF or old
                                                      * bytes in flash, never read by the page) */
            if (got[i] != img[i] && !(i >= SMP_ENT0 + (uint32_t)img[6] * SMP_ENT && i < SMP_BANK_HDR))
                bad++;
        if (bad) {
            printf("FAIL readback %s: %u of %u bytes differ\n", a, (unsigned)bad, (unsigned)nb);
            host_fails++;
        } else
            printf("  ok readback %s: %u bytes\n", a, (unsigned)nb);
    } else if (!strcmp(cmd, "upload")) {            /* upload FILE: the SysEx frames of an upload (tools/loom_samples.py
                                                     * syx), each through samples.c as from USB, its answer checked */
        static uint8_t fr[2048];
        FILE *uf = fopen(a, "rb");
        int c, nf = 0;
        uint32_t n = 0;
        if (!uf) {
            printf("no frames %s\n", a);
            exit(2);
        }
        while ((c = fgetc(uf)) != EOF) {
            if (c == 0xF0) {
                n = 0;
                continue;
            }
            if (c != 0xF7) {
                if (n < sizeof fr)
                    fr[n++] = (uint8_t)c;
                continue;
            }
            if (!smp_frame(fr, n) || rp.n < 7u || rp.b[4] != fr[3]) {
                printf("upload: frame %d (command %d) not answered\n", nf, n > 3 ? fr[3] : -1);
                exit(2);
            }
            if (fr[3] >= SB_BEGIN && fr[3] <= SB_HDR && fr[3] != SB_SINFO && rp.b[rp.n - 2u]) {
                printf("upload: frame %d (command %d) failed, rc %d\n", nf, fr[3], rp.b[rp.n - 2u]);
                exit(2);
            }
            if (fr[3] == SB_SINFO) {                /* the info's answer: size, used, count, names, rates, lengths */
                uint32_t i = 13, k;
                printf("info: version %d, %d KB, %d KB used, %d samples from %d:", rp.b[5], rp.b[6] | rp.b[7] << 7,
                       rp.b[8] | rp.b[9] << 7, rp.b[10], rp.b[11]);
                for (k = 0; k < rp.b[12] && i < rp.n; k++) {
                    printf(" %s", (const char *)rp.b + i);
                    i += (uint32_t)strlen((const char *)rp.b + i) + 1u;
                    printf(" %u Hz %u", (unsigned)(rp.b[i] | rp.b[i + 1] << 7 | rp.b[i + 2] << 14),
                           (unsigned)(rp.b[i + 3] | rp.b[i + 4] << 7 | rp.b[i + 5] << 14));
                    i += 6;
                }
                printf("\n");
            }
            nf++;
        }
        fclose(uf);
        printf("upload: %s, %d frames, %d user samples, %u B\n", a, nf, smp_user_slots(), (unsigned)smp_user_bytes());
        run_ms(1);
    } else if (!strcmp(cmd, "meter"))               /* meter MS: the model's load over MS ms */
        meter_run((uint32_t)atoi(a));
    else if (!strcmp(cmd, "load"))
        load_force = atoi(a);
    else if (!strcmp(cmd, "steps"))
        steps_print(atoi(a), atoi(b));
    else if (!strcmp(cmd, "weavesteps")) {          /* weavesteps PAT: the WEAVE track's pattern: each step's tracks, length */
        const wvpat_t *wp = &pats.weave[(atoi(a) - 1) & (NPATT - 1)];
        printf("  weave pattern %d: %d sixteenths\n", atoi(a), wp->len);
        for (int s2 = 0; s2 < WV_NSTEP; s2++)
            if (wv_mask(&wp->st[s2]))
                printf("    %2d: tracks 0x%03x len %d\n", s2 + 1, (unsigned)wv_mask(&wp->st[s2]), wp->st[s2].len);
    }
    else if (!strcmp(cmd, "step")) {                /* step T PAT S NOTE [VEL] */
        char e[16] = {0};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, note = atoi(d), vel;
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s", e);
        vel = e[0] ? atoi(e) : 100;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        if (note <= 0) {
            memset(pat_stw(&pats, tp, s), 0, sizeof(step_t));
        } else {
            uint8_t n1 = (uint8_t)note;
            if (host_kit(atoi(a) - 1)) {             /* a kit track: the sound note on the step, alone */
                kit_set(pat_stw(&pats, tp, s), 0);
                kit_add(pat_stw(&pats, tp, s), note);
                pat_stw(&pats, tp, s)->vel = (uint8_t)vel;
            } else
                step_set_notes(pat_stw(&pats, tp, s), &n1, 1, vel);
        }
    } else if (!strcmp(cmd, "chord")) {             /* chord T PAT S LEN N1 N2 [N3 [N4]]: notes on one step */
        char w[4][16] = {{0}};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, n = 0;
        uint8_t notes[SN];
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s %15s %15s %15s", w[0], w[1], w[2], w[3]);
        for (int i = 0; i < SN; i++)
            if (w[i][0] && atoi(w[i]) > 0)
                notes[n++] = (uint8_t)atoi(w[i]);
        if (!tp || s < 0 || s >= NSTEP || !n) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        step_set_notes(pat_stw(&pats, tp, s), notes, n, 90);
        pat_stw(&pats, tp, s)->len = (uint8_t)atoi(d);
    } else if (!strcmp(cmd, "scene"))
        engine_scene((atoi(a) - 1) & (NSCENE - 1), 0);
    else if (!strcmp(cmd, "punch")) {               /* punch KEY on|off: through the key's punch bit, on the group */
        int fx = punch_of_key(key_of(a));
        if (fx < 0) {
            printf("key %s has no punch-in fx\n", a);
            exit(2);
        }
        engine_punch(fx, !strcmp(b, "on"), -1);
        run_ms(1);
    } else if (!strcmp(cmd, "brainkey")) {          /* brainkey NOTE on|off */
        engine_brain_key(atoi(a), !strcmp(b, "on"));
        run_ms(1);
    } else if (!strcmp(cmd, "bpm"))
        set_tempo_x10((int)(atof(a) * 10.0 + 0.5));     /* the project's tempo (saved with it), as SELECT turns it */
    else if (!strcmp(cmd, "projnew"))              /* as Setup's NEW PROJECT */
        do_new_proj();
    else if (!strcmp(cmd, "projpick")) {           /* projpick SLOT: GLO's list, project SLOT's row picked */
        act_project(atoi(a) - 1);
        run_ms(1);
    }
    else if (!strcmp(cmd, "projload")) {           /* projload SLOT: project SLOT (1..) loaded, as LOAD does */
        ui.ask_arg = (uint8_t)(atoi(a) - 1);
        do_load_proj();
        run_ms(1);
    }
    else if (!strcmp(cmd, "ccreset"))              /* the CCs-out count from 0 (expect ccouts) */
        cc_out_n = 0;
    else if (!strcmp(cmd, "upgrade9")) {           /* upgrade9 SLOT: a format-9 project (before the kit's keys had their
                                                    * own sends) in slot 1..3 made format 10 and saved there: each key's
                                                    * values in their new places, the kit's track sends on every key,
                                                    * the lanes' drum parameters and tune renumbered (a one-off rescue,
                                                    * build/rescue: restore a backup, upgrade9, backup) */
        enum { O_TRK = offsetof(settings_t, trk), ODP = 18, ONTP = TP_DRUM0 + 11 * ODP, OTRK = ONTP + NAME_LEN + 4 };
        static uint8_t old[4096];
        int slot = a ? atoi(a) - 1 : -1, len, k, p, t, nl = 0;
        if (slot < 0 || slot >= NPROJ)
            host_die("upgrade9 SLOT", "");
        len = plat_store_load(OBJ_SLOT(slot, 0), old, sizeof old);
        if (len != O_TRK + NALLTRK * OTRK || get32(old) != PROJ_MAGIC || get32(old + 4) != 9u)
            host_die("upgrade9: no format-9 project in slot", a);
        proj_slot = (uint8_t)slot;
        slot_objects(slot);
        project_defaults();
        len = plat_store_load(stream_obj[0], io_buf, sizeof io_buf);
        if (len < 4 || get32(io_buf) != PROJ_STREAM || load_stream(len, 0))
            host_die("upgrade9: its patterns do not load", a);
        for (k = 0; k < NLANE; k++) {               /* (before the clamp: an old index's range is another's now) */
            lane_t *l = &pats.lane[k];
            if (!l->used)
                continue;
            if (l->param == 0xFEu)                  /* format 9's LANE_TUNE */
                l->param = LANE_TUNE;
            else if (l->param >= TP_DRUM0)
                l->param = (uint16_t)TP_DRUM((l->param - TP_DRUM0) / ODP, (l->param - TP_DRUM0) % ODP);
            nl++;
        }
        patterns_clamp();
        memcpy(&proj, old, O_TRK);
        proj.format = PROJ_FORMAT;
        for (t = 0; t < NALLTRK; t++) {
            const uint8_t *o = old + O_TRK + t * OTRK;
            trk_t *nt = &proj.trk[t];
            int drum = t < NTRK && o[TP_ENGINE] == EG_DRUMLINE;
            memcpy(nt->par, o, TP_DRUM0);
            for (k = 0; k < DL_NSOUND; k++) {
                for (p = 0; p < ODP; p++)
                    nt->par[TP_DRUM(k, p)] = o[TP_DRUM0 + k * ODP + p];
                nt->par[TP_DRUM(k, DP_SEND1)] = drum ? o[TP_SEND1] : DL_DEFAULT_KIT[k][DP_SEND1];
                nt->par[TP_DRUM(k, DP_SEND2)] = drum ? o[TP_SEND2] : DL_DEFAULT_KIT[k][DP_SEND2];
            }
            memcpy(nt->name, o + ONTP, NAME_LEN);
            memcpy(nt->rsv, o + ONTP + NAME_LEN, 4);
        }
        if (!settings_valid(&proj))
            host_die("upgrade9: the settings do not check out", a);
        project_apply();
        if (project_save(slot))
            host_die("upgrade9: not saved", a);
        printf("upgrade9: slot %d made format %u (%d lanes)\n", slot + 1, PROJ_FORMAT, nl);
    }
#if LOOM_CARD
    else if (!strcmp(cmd, "projwipe")) {           /* projwipe: every project's objects gone from the flash, as an install
                                                    * of the standard build and back leaves it (its data erased) */
        for (int s = 0; s < NPLACE; s++)
            for (int k = PROJ_NOBJ - 1; k >= 0; k--)
                loom_store_save(OBJ_PROJ(s, k), io_buf, 0);
    }
#endif
    else if (!strcmp(cmd, "storesave") || !strcmp(cmd, "storeload")) {   /* storesave FILE / storeload FILE: the
                                                     * simulated flash's store objects to a file and back (an old
                                                     * build's projects, for the migrations' tests) */
        int save = cmd[5] == 's';
        FILE *f = fopen(a, save ? "wb" : "rb");
        if (!f)
            host_die(save ? "storesave: cannot write" : "storeload: cannot read", a);
        store_ready();
        for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
            int32_t n = store_len[o];
            if (save) {
                fwrite(&n, 4, 1, f);
                if (n > 0)
                    fwrite(store[o], 1, (size_t)n, f);
            } else {                             /* (past the projects' objects a file holds 3 (UP0, UP1, the radio's:
                                                  * since presets format 19), 1 (the radio's: 0.8 ..) or none) */
                if (o >= OBJ_UP0 && fread(&n, 4, 1, f) != 1) {
                    if (o == OBJ_UP1) {          /* (one past the projects': the radio's, read into UP0's place) */
                        memcpy(store[OBJ_BLE], store[OBJ_UP0], PLAT_STORE_MAX);
                        store_len[OBJ_BLE] = store_len[OBJ_UP0];
                        store_prev_len[OBJ_BLE] = -1;
                        o = OBJ_BLE;
                    }
                    for (uint32_t r = OBJ_UP0; r < OBJ_NOBJ; r++)
                        if (r != o || o != OBJ_BLE)
                            store_len[r] = store_prev_len[r] = -1;
                    break;
                }
                if ((o < OBJ_UP0 && fread(&n, 4, 1, f) != 1) || n > (int32_t)PLAT_STORE_MAX ||
                    (n > 0 && fread(store[o], 1, (size_t)n, f) != (size_t)n))
                    host_die("storeload: a short or broken file", a);
                store_len[o] = n;
                store_prev_len[o] = -1;
            }
        }
        fclose(f);
    }
    else if (!strcmp(cmd, "projdump")) {           /* projdump FILE: what the state's project hash covers (pats, proj,
                                                     * proj_par), raw: where two copies differ */
        FILE *f = fopen(a, "wb");
        if (!f)
            host_die("projdump: cannot write", a);
        fwrite(&pats, 1, sizeof pats, f);
        fwrite(&proj, 1, sizeof proj, f);
        fwrite(proj_par, 1, sizeof proj_par, f);
        fclose(f);
        printf("projdump: pats %u B, proj %u B, proj_par %u B\n", (unsigned)sizeof pats, (unsigned)sizeof proj,
               (unsigned)sizeof proj_par);
    }
    else if (!strcmp(cmd, "storecut")) {
        store_cut = atoi(a);
        store_cut_set = store_cut >= 0;            /* (a save that fails is no error of the scenario then) */
        store_cut_fail = !strcmp(b, "fail");
    } else if (!strcmp(cmd, "patnoise")) {         /* patnoise SEED: patterns that pack badly (a project of several parts),
                                                    * T4's first step the note SEED */
        uint32_t r = (uint32_t)atoi(a) * 7919u + 1u;
        for (int t = 0; t < NTRK; t++)
            for (int p = 0; p < 8; p++)
                for (int i = 0; i < 16; i++) {
                    step_t *st = pat_stw(&pats, &pats.pat[t][p], i);
                    if (!st)
                        continue;
                    for (int k = 0; k < 3; k++)
                        st->note[k] = (uint8_t)(36u + ((r = r * 1103515245u + 12345u) >> 16) % 60u);
                    st->vel = (uint8_t)(1u + ((r = r * 1103515245u + 12345u) >> 16) % 127u);
                }
        pat_stw(&pats, &pats.pat[3][0], 0)->note[0] = (uint8_t)atoi(a);
    }
    else if (!strcmp(cmd, "projsave")) {           /* projsave SLOT [NAME]: saved into slot 1..3 (as SAVE there) */
        int slot = atoi(a) - 1;
        if (slot < 0 || slot >= NPROJ) {
            printf("projsave: no slot %s\n", a);
            exit(2);
        }
        if (*b) {
            memset(proj.name, 0, sizeof proj.name);
            for (int i = 0; b[i] && i < NAME_LEN; i++)
                proj.name[i] = b[i] == '_' ? ' ' : b[i];
        }
        if (save_project(slot) != 0) {
            printf("projsave: slot %s not saved\n", a);
            if (!store_cut_set)
                exit(2);
            return 1;
        }
        printf("projsave: slot %d \"%.*s\", %d %% of the slot\n", slot + 1, NAME_LEN, proj.name, project_mem_pct());
    }
    else if (!strcmp(cmd, "say")) {                /* say FIRST [SECOND]: a message in the header, as the UI says one
                                                     * ('_' for a space): its fit checked (FAIL message too wide) */
        static char m0[40], m1[48];
        for (int i = 0; i < 39 && (m0[i] = a[i] == '_' ? ' ' : a[i]) != 0; i++) {}
        for (int i = 0; i < 47 && (m1[i] = b[i] == '_' ? ' ' : b[i]) != 0; i++) {}
        say(m0, *b ? m1 : 0);
    }
#ifndef PLAT_WEB
    else if (!strcmp(cmd, "c2probe"))
        hc_set(atoi(a));
#endif
    else if (!strcmp(cmd, "cores"))
        plat_cpu2_set(atoi(a));
    else if (!strcmp(cmd, "chordline"))            /* the Players heading as last drawn */
        printf("chordline %s\n", play_line);
    else
        return 0;
    return 1;
}

void app_speak_dump(void) { speak_dump(); }
void app_host_reboot(void) { memset(&proj, 0, sizeof proj); }   /* what RAM forgets (the flash keeps the rest) */
int app_host_fails(void)
{
    if (msg_too_wide)                               /* a hint row or a message that did not fit at its size (pages.c) */
        printf("HINTS: %d too wide\n", msg_too_wide);
    host_fails += msg_too_wide != 0;
#ifdef GFX_AUDIT
    if (ga_findings)                                /* the layout audit (gfx_loom.c): labels must not clip, touch or overlap */
        printf("LAYOUT: %u findings\n", (unsigned)ga_findings);
    return host_fails + (ga_findings != 0);
#else
    return host_fails;
#endif
}
#ifdef GFX_AUDIT
static const char *gfx_audit_where(void)          /* the layout audit's "where": the page and the track */
{
    static char w[64];
    snprintf(w, sizeof w, "%s, track %d", plain(ui_page_name()), (int)proj.trk_sel + 1);
    return w;
}
#endif
