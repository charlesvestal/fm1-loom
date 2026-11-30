# Custom Slices (step 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers-extended-cc:subagent-driven-development (recommended) or superpowers-extended-cc:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A sample can carry its own slice points: edited on the samples page, stored in the bank, played by the slice engine's new **custom** choice.

**Architecture:** Entry byte 35 holds the slice count. The starts (u16 fractions of the length) sit just before the sample's checkpoints, so the bank stays version 3. One inline function in `sample.h` gives every cut, to the engine and the picture. The page's editing rules are pure functions in `loom_samples.js`; the panel only draws them.

**Tech Stack:** C99 (single precision, no libm), Python 3, browser JavaScript (no libraries), Node for tests, fm1-base's build and simulator.

**User decisions (already made):**
- "1) have it be on the sample page 2) accept rex files via velociloops 3) support on device if we can": three steps, in that order. This plan is step 1 only.
- On-device edits (step 3): "A", in the project for that track. Nothing of it is built here.
- The step 1 design and spec are approved ("yes", "go ahead"): `docs/superpowers/specs/2026-11-30-custom-slices-design.md`.
- If the firmware doesn't fit, stop and show what could be trimmed. Remove nothing without the user's word.

**Rules for every task**
- Work in `/Volumes/ExtFS/charlesvestal/github/fm1-parent/fm1-xy-slices` (branch `custom-slices`). Never push, release or install on the FM-1.
- Silent: never play audio through the computer's or the FM-1's speakers. Never use `git stash` (shared by the worktrees).
- No Co-Authored-By or session lines in commits.
- `export PYTHON=/opt/homebrew/bin/python3.14 PATH=/Volumes/ExtFS/charlesvestal/github/fm1-parent/bin:$PATH` before building or testing.
- A package only counts when the whole build ends without a `FAIL`: after one, the old `.fwsc` is still there.
- One review per task, on a cheaper model, and no second review after small fixes.

## Files

| File | What changes |
|---|---|
| `app/dsp/sample.h`, `sample.c` | `ncut`, `smp_cuts`, `smp_cut`; the points read and checked |
| `app/dsp/synth.h`, `synth.c` | `SL_CUSTOM`, `tp_auto_hi`, the choice, the LFO's range, the cuts |
| `app/project.c` | leftover lane values keep meaning 32 |
| `app/pages.c` | `pic_slice` draws the same cuts |
| `tests/host/bank.h`, `synth_test.c`, `dsp_hash.c` | a bank with points; the tests |
| `tools/sampleio.py`, `tools/loom_samples.py` | points written, read back and kept |
| `app/web/samples/loom_samples.js`, `index.html` | the format and editing rules; the panel |
| `tests/host/bank_test.py`, `samples_web.mjs`, `install_web.mjs`, `backup_web.mjs` | format, editing, backup and installer tests |
| `tests/scenarios/customslice.xy`, `tests/run_tests.sh` | the app with points |
| `docs/MANUAL.md` | how to use it |

`app/midicc.c` is not changed: no CC sets slices. Mod envelopes and MOD lanes cannot target a knob with named choices.

---

### Task 1: References from before the change

**Goal:** Save what the unchanged code does (audio fingerprints, image size, the 0.20.3 simulator), so later tasks compare with it.

**Files:**
- Modify: `tests/host/dsp_hash.c` (in `synth_cases`, after the engine loop)

**Acceptance Criteria:**
- [ ] `build/host/dsp_hash.ref` holds 21 cases whose names start with `slice `, made with the `app/` code of `b110434`
- [ ] `build/ref/loom_host_0203` is a simulator built from tag `v0.20.3`
- [ ] `build/ref/size.txt` holds the unchanged firmware's `app.bin` size and the build's RAM lines, from a build that passed

**Verify:** `grep -c '^slice ' build/host/dsp_hash.ref; git diff --stat b110434 -- app; ls -l build/ref` → `21`, no `app/` changes, both files there.

**Steps:**

- [ ] **Step 1: Add the cases.** In `synth_cases`, directly after the `for (e = 0; e < NENGINE; e++)` loop:

```c
    for (k = 0; k < 4; k++)                       /* the slice engine's even choices: plain, an LFO shallow and deep on
                                                   * slices (its depth follows the knob's range), both directions */
        for (it = 0; it < 5; it++) {
            static const uint8_t AMT[5] = {64, 80, 127, 48, 0};
            for (int t = 0; t < NTRK; t++)
                sound_default(par[t], EG_SLICE);
            par[0][TP_E2] = (uint8_t)k;
            par[0][TP_LTYPE] = LT_WAVE;
            par[0][TP_LSPEED] = 60;
            par[0][TP_LDEST] = LD_SYNTH;
            par[0][TP_LX] = 1;                    /* KNOB 2: slices */
            par[0][TP_LAMT] = AMT[it];
            snprintf(name, sizeof name, "slice even %d lfo %d", k, it);
            synth_case(name);
        }
    for (int t = 0; t < NTRK; t++)
        sound_default(par[t], EG_SLICE);
    par[0][TP_E2] = 127;                          /* a leftover value: 32 slices */
    synth_case("slice leftover 127");
```

- [ ] **Step 2: Check the cases make sound.** `main` already loads the breaks (`breaks_attach`). After saving, check that every `slice ` line's last column (the energy) is above 0 and that not all of their hashes are the same. If any is silent, the notes in `synth_case` miss the break: fix that before saving. Silent cases prove nothing.

- [ ] **Step 3: Save the references.**

```bash
git submodule update --init --recursive
sh tests/host/dsp_hash.sh save
mkdir -p build/ref
set -o pipefail
./build.sh 2>&1 | tee build/ref/build.log
grep -n 'FAIL' build/ref/build.log && echo "STOP: the baseline build failed"
{ stat -f '%z %N' app/build/loom*app.bin app/build/app.bin 2>/dev/null; grep -iE 'app.bin|free|spare|\.bss|pool' build/ref/build.log; } > build/ref/size.txt
cat build/ref/size.txt
git worktree add --detach ../fm1-xy-slices-0203 v0.20.3
(cd ../fm1-xy-slices-0203 && git submodule update --init --recursive && ./build.sh --host)
cp ../fm1-xy-slices-0203/app/build/host/loom_host build/ref/loom_host_0203
git worktree remove --force ../fm1-xy-slices-0203
```

Only remove the worktree this step made. If `size.txt` has no `app.bin` size, find the file the build names in `build.log`, and add its size.

- [ ] **Step 4: Commit** (`build/` is ignored):

```bash
git add tests/host/dsp_hash.c && git commit -m "dsp_hash: the slice engine's even choices, an LFO on slices and a leftover value"
```

---

### Task 2: The firmware reads and plays the points

**Goal:** The slice engine plays a sample's own points when slices is custom, and everything else sounds exactly as before.

**Files:**
- Modify: `app/dsp/sample.h`, `app/dsp/sample.c`, `app/dsp/synth.h`, `app/dsp/synth.c`, `app/project.c`
- Test: `tests/host/bank.h`, `tests/host/synth_test.c`

**Acceptance Criteria:**
- [ ] Uneven slices start and end at their points, wrapping both ways, also in a sample longer than 65,536 samples
- [ ] Even points through custom give the same samples as 4, 8, 16 and 32. Custom without points gives the same as 8
- [ ] Gate 64 plays about half an uneven slice. Legato into a slice shorter than the offset ends the note
- [ ] Each kind of bad points is ignored, and the bank still loads
- [ ] An LFO on slices changes nothing when the knob or lock is custom, and never reaches custom otherwise
- [ ] `sizeof(smp_t)` is unchanged, and `dsp_hash` reports every case the same

**Verify:** `sh tests/host/synth_test.sh && sh tests/host/dsp_hash.sh` → every check `ok`, then `all the same`

**Steps:**

- [ ] **Step 1: A test bank with points.** In `tests/host/bank.h`, after `bank_pcm`:

```c
static uint16_t bank_cut[40];                    /* the next sample's slice starts (fractions of 65536) */
static int bank_ncut;                            /* how many, as byte 35 says (0: none) */
```

In `bank_add_at`, replace the declaration of `ck_off` and `adp_off` with:

```c
    uint32_t tb = (2u * (uint32_t)bank_ncut + 3u) & ~3u;   /* the starts, just before the checkpoints */
    uint32_t ck_off = at ? at : ((bank_end + 3u) & ~3u) + tb, adp_off = ck_off + (uint32_t)((n + bank_blk - 1) / bank_blk) * 4u;
```

and after `e[34] = (uint8_t)bars;`:

```c
    e[35] = (uint8_t)bank_ncut;
    memset(bank + ck_off - tb, 0, tb);
    for (i = 0; i < bank_ncut; i++) {
        bank[ck_off - tb + 2u * (uint32_t)i] = (uint8_t)bank_cut[i];
        bank[ck_off - tb + 2u * (uint32_t)i + 1u] = (uint8_t)(bank_cut[i] >> 8);
    }
```

- [ ] **Step 2: The failing tests.** In `tests/host/synth_test.c`, before `slice_tests`:

```c
static void cuts_set(const uint16_t *f, int n)
{
    bank_ncut = n;
    for (int i = 0; i < n && i < 40; i++)
        bank_cut[i] = f[i];
}
static void custom_slice_tests(void)
{
    static const uint16_t F[5] = {0, 8192, 24576, 32768, 49152};   /* sections 0, 1, 3, 4, 6 of eight */
    static const int SEC[6] = {0, 1, 3, 4, 6, 8};
    static float ref[22050];
    const int root = 60;
    int n, m, k, ok, stop;
    const smp_t *sm;
    char num[16], unit[8];
    printf("-- custom slices\n");
    reset();
    sound_default(par[0], EG_SLICE);
    par[0][TP_A] = 0;
    par[0][TP_S] = par[0][TP_R] = par[0][TP_CUT] = 127;
    par[0][TP_RES] = par[0][TP_KTRK] = 0;
    par[0][TP_FTYPE] = FT_LP12;
    par[0][TP_E1] = (uint8_t)smp_factory();
    par[0][TP_E2] = SL_CUSTOM;
    tp_text(TP_E2, SL_CUSTOM, EG_SLICE, num, unit);
    check("slices 4 shows custom", !strcmp(num, "custom"));
    check("a leftover value is still 32", sl_count(127) == 32 && sl_count(5) == 32);
    cuts_set(F, 5);
    bank_gen(gen_sections, 8 * SL_SEC, root, 0);
    ok = smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && sm->ncut == 5;
    for (k = -2; ok && k < 8; k++) {
        int w = ((k % 5) + 5) % 5, len = 2 * (SEC[w + 1] - SEC[w]) * SL_SEC, p;
        stop = slice_run(root + k, 0.5f, &n, 1);
        p = period_of(sbuf + 200, 600, 30, 140);
        if (abs(stop - len) > 64 || sl_slice_seen != w || abs(p - 2 * sl_per(SEC[w])) > 1) {
            printf("    note root%+d: slice %d (%d), ends %d (%d), period %d\n", k, sl_slice_seen, w, stop, len, p);
            ok = 0;
        }
    }
    check("five uneven slices: each starts and ends at its points, wrapping both ways", ok);
    par[0][TP_E4] = 64;
    stop = slice_run(root + 1, 0.5f, &n, 1);     /* sections 1 and 2 */
    check("gate 64 on an uneven slice: about half of it", abs(stop - 2 * (int)(64.0f / 127.0f * 2 * SL_SEC)) < 64);
    par[0][TP_E4] = 127;
    par[0][TP_VMODE] = VM_LEGATO;                /* past section 3's length, into slice 2 (one section) */
    {
        int finite = 1, b, i, gone = 0;
        synth_all_off(S, -1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(32, &finite);
        synth_note_on(S, 0, root + 1, 100, 0, 1);
        for (b = 0; b < 170; b++)                /* 5440 frames: 2720 samples into a slice of 4096 */
            block(32, &finite);
        synth_note_on(S, 0, root + 2, 100, 0, 2);
        for (b = 0; b < 20; b++)
            block(32, &finite);
        for (i = 0; i < 32; i++)
            gone |= L[i] != 0.0f;
        check("legato into a slice shorter than the offset: the note ends", !gone && !synth_sounding(S, 0, NVOICE) && finite);
        synth_note_off(S, 0, 1);
        synth_note_off(S, 0, 2);
    }
    par[0][TP_VMODE] = VM_POLY;
    ok = 1;
    for (k = 0; k < 5; k++) {                    /* k 0..3: even points as the even choice; 4: none as 8 */
        const int cnt = k < 4 ? 4 << k : 8;
        uint16_t f[32];
        for (int i = 0; i < cnt; i++)
            f[i] = (uint16_t)(i * 65536 / cnt);
        cuts_set(f, k < 4 ? cnt : 0);
        bank_gen(gen_sections, 8 * SL_SEC - 37, root, 0);
        ok &= smp_user_scan() == 1;
        for (int note = 0; note < cnt; note += 3) {
            reset();
            sound_default(par[0], EG_SLICE);
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E2] = (uint8_t)(k < 4 ? k : 1);
            slice_run(root + note, 0.4f, &n, 1);
            memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
            reset();
            sound_default(par[0], EG_SLICE);
            par[0][TP_E1] = (uint8_t)smp_factory();
            par[0][TP_E2] = SL_CUSTOM;
            slice_run(root + note, 0.4f, &m, 1);
            ok &= n == m && peak_of(ref, n) > 0.01f && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]);
        }
    }
    check("even points as 4, 8, 16, 32 and none as 8: the same samples", ok);
    for (int lfo = 0; lfo < 2; lfo++) {          /* custom with an LFO on slices, all the way: no change */
        cuts_set(F, 5);
        bank_gen(gen_sections, 8 * SL_SEC, root, 0);
        ok = smp_user_scan() == 1;
        reset();
        sound_default(par[0], EG_SLICE);
        par[0][TP_E1] = (uint8_t)smp_factory();
        par[0][TP_E2] = SL_CUSTOM;
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 60;
        par[0][TP_LDEST] = LD_SYNTH;
        par[0][TP_LX] = 1;
        par[0][TP_LAMT] = (uint8_t)(lfo ? 127 : 64);
        slice_run(root + 1, 0.4f, &n, 1);
        if (!lfo)
            memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
        else
            check("an LFO does not change custom's slices", ok && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]));
    }
    for (int lap = 0; lap < 2; lap++) {          /* 32 with an LFO: a sample with points plays as one without */
        cuts_set(F, lap ? 0 : 5);
        bank_gen(gen_sections, 8 * SL_SEC, root, 0);
        ok = smp_user_scan() == 1;
        reset();
        sound_default(par[0], EG_SLICE);
        par[0][TP_E1] = (uint8_t)smp_factory();
        par[0][TP_E2] = 3;
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 60;
        par[0][TP_LDEST] = LD_SYNTH;
        par[0][TP_LX] = 1;
        par[0][TP_LAMT] = 127;
        slice_run(root + 1, 0.4f, &n, 1);
        if (!lap)
            memcpy(ref, sbuf, (size_t)n * sizeof ref[0]);
        else
            check("an LFO past 32 stays at 32: points change nothing", ok && !memcmp(ref, sbuf, (size_t)n * sizeof ref[0]));
    }
    {   /* a long sample: 32-bit sums, the points at or before their places by at most n / 65536 + 1 */
        static const uint16_t G[3] = {0, 32769, 65000};
        const uint32_t len = 200001u;
        cuts_set(G, 3);
        bank_gen(gen_sections, (int)len, root, 0);
        ok = smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && sm->ncut == 3;
        for (k = 0; ok && k < 3; k++)
            ok = smp_cut(sm, 1, 3, k) == (uint32_t)((uint64_t)G[k] * len >> 16);
        check("200,001 samples: each point is floor(f * n / 65536), the last end n", ok && smp_cut(sm, 1, 3, 3) == len);
    }
    {   /* bad points: none of them, and the bank still loads */
        static const struct { const char *what; int n; uint16_t f[4]; uint32_t at; } BAD[] = {
            {"one slice", 1, {0}, 0}, {"33 slices", 33, {0}, 0}, {"the first not 0", 2, {4, 32768}, 0},
            {"out of order", 3, {0, 40000, 30000}, 0}, {"two too close", 3, {0, 32768, 32800}, 0},
            {"the last too short", 2, {0, 65500}, 0}, {"before the data", 2, {0, 32768}, SMP_BANK_HDR},
            {"in another window", 2, {0, 32768}, SMP_REG0_SIZE}};
        for (k = 0; k < (int)(sizeof BAD / sizeof BAD[0]); k++) {
            char what[96];
            memset(bank_cut, 0, sizeof bank_cut);
            cuts_set(BAD[k].f, BAD[k].n < 4 ? BAD[k].n : 4);
            if (BAD[k].n == 33)
                for (int i = 0; i < 33; i++)
                    bank_cut[i] = (uint16_t)(i * 1900);
            bank_ncut = BAD[k].n;
            bank_reset();
            bank_add_at("x", gen_sections, 8 * SL_SEC, root, 0, SMP_RATE, BAD[k].at);
            bank_seal();
            bank_attach();
            sprintf(what, "bad points (%s): ignored, the bank loads", BAD[k].what);
            check(what, smp_user_scan() == 1 && (sm = smp_get(smp_factory())) && !sm->ncut && sm->n == 8 * SL_SEC);
        }
    }
    bank_ncut = 0;
    breaks_attach();
    reset();
}
```

Call `custom_slice_tests();` directly after `slice_tests();` in `main`. In `slice_tests`, the loop `for (k = 0; k < SL_NCOUNT; k++)` becomes `for (k = 0; k < SL_CUSTOM; k++)`.

Run `sh tests/host/synth_test.sh`. Expected: it fails to compile, as `SL_CUSTOM`, `ncut` and `smp_cut` don't exist.

- [ ] **Step 3: `sample.h`.** In `smp_t`, replace `uint32_t ls, le;` and its comment with:

```c
    uint32_t ls;                          /* its loop (le 0: none) */
    uint32_t le : 26, ncut : 6;           /* ncut: its own slices (0 none, else 2..SMP_NCUT: smp_cut) */
```

After the `smp_cache_t` typedef:

```c
/* a sample's own slice points (2026-11-30): an entry's byte 35 says how many slices (0: none), and their starts,
 * u16 fractions of the length (of 65536, little-endian, the first 0, then zeros to 4 bytes), lie right before its
 * checkpoints, in their window. Each slice is at least SMP_CUT_MIN samples, or smp_user_scan leaves them all out.
 * A version 2 bank and firmware before this have none */
#define SMP_NCUT 32u
#define SMP_CUT_MIN 64u
static inline const uint8_t *smp_cuts(const uint32_t *ck, uint32_t ncut)
{
    return (const uint8_t *)ck - ((2u * ncut + 3u) & ~3u);
}
/* where slice k of ns starts (k = ns: the end): its own points (own, and it has them), else even cuts. In 32 bits:
 * floor(f * n / 65536) in two parts */
static inline uint32_t smp_cut(const smp_t *s, int own, int ns, int k)
{
    const uint8_t *c;
    uint32_t f, n = s->n;
    if (!own || !s->ncut)
        return (uint32_t)k * n / (uint32_t)ns;
    if (k >= (int)s->ncut)
        return n;
    c = smp_cuts(s->ck, s->ncut) + 2 * k;
    f = (uint32_t)c[0] | (uint32_t)c[1] << 8;
    return (n >> 16) * f + (((n & 0xFFFFu) * f) >> 16);
}
```

- [ ] **Step 4: `sample.c`.** Above `smp_user_scan`:

```c
/* a sample's slice points, read with its other fields set: cnt when they are good, else 0 (it plays without them) */
static uint32_t cuts_ok(smp_t *s, uint32_t cnt, uint32_t ck)
{
    const uint32_t tb = (2u * cnt + 3u) & ~3u;
    uint32_t k, r1, r2, a = 0, b;
    const uint8_t *p;
    if (cnt < 2u || cnt > SMP_NCUT || ck < SMP_BANK_HDR + tb)
        return 0;
    p = vptr(ck - tb, &r1);
    if (!p || !vptr(ck, &r2) || r1 != r2 + tb || p[0] || p[1])   /* (in the checkpoints' window; the first is 0) */
        return 0;
    s->ncut = cnt & 63u;
    for (k = 1; k <= cnt; k++, a = b) {
        b = smp_cut(s, 1, (int)cnt, (int)k);
        if (b < a + SMP_CUT_MIN)
            return 0;
    }
    return cnt;
}
```

In `smp_user_scan`, the wavetable branch's chain starts `s->ncut = 0, s->ck = 0, ...`. After `s->bars = ...` in the sample branch:

```c
        s->ncut = 0;
        s->ncut = (blk == SMP_BLK ? cuts_ok(s, e[35], ck) : 0u) & 63u;
```

Add `"cuts_ok"` to `dsp/sample.c` in `COLD` in `tools/size_fns.py`. `fact_init` leaves `ncut` at 0 (static).

- [ ] **Step 5: `synth.h`.** Replace the `SL_NCOUNT` and `sl_count` lines, and say custom in the engine's comment (lines 28..31):

```c
#define SL_CUSTOM 4                                  /* TP_E2: the sample's own points (none: SL_NONE even slices) */
#define SL_NCOUNT 5                                  /* the slice engine's choices: 4 << TP_E2, then custom */
#define SL_NONE 8
static inline int sl_count(int v) { return 4 << (v < 0 ? 0 : v >= SL_CUSTOM ? SL_CUSTOM - 1 : v); }   /* the even ones
                                                      * (a leftover value above custom: 32) */
static inline int sl_slices(const smp_t *s, int v)   /* how many slices s has at this choice */
{
    return v != SL_CUSTOM ? sl_count(v) : s->ncut ? (int)s->ncut : SL_NONE;
}
int tp_auto_hi(int p, int engine);                   /* the top an LFO's range and a leftover lane value keep: the
                                                      * parameter's hi, but slices' is 32 (custom only by hand) */
```

Add `#include "sample.h"` after `#include "efx.h"` in `synth.h` (`sample.h` itself includes only `stdint.h`).

- [ ] **Step 6: `synth.c`.**

```c
static const char *const SLICES_N[SL_NCOUNT] = {"4", "8", "16", "32", "custom"};
```

Before `tp_info_par`:

```c
int tp_auto_hi(int p, int engine)
{
    return p == TP_E2 && engine == EG_SLICE ? SL_CUSTOM - 1 : tp_info(p, engine)->hi;
}
```

In the LFO's setup: `t->lscale = (float)(tp_auto_hi(d, engine) - in->lo) * (1.0f / 127.0f);`

In `voice_chunk`, directly after the `for` loop that fills `c->ek`:

```c
        if (v->engine == EG_SLICE)               /* custom only from the knob or its lock, never an LFO (and an LFO
                                                  * leaves it alone) */
            c->ek[1] = PL(t->lock, s, trk, TP_E2, TP_E2) == SL_CUSTOM ? (float)SL_CUSTOM : fm_minf(c->ek[1], (float)(SL_CUSTOM - 1));
```

In `slc_prep`, replace the `c->ex[7] = ...` line with the following. Keep `ex[7]` set when there is no sample:

```c
    c->ex[4] = c->ek[1] > (float)SL_CUSTOM - 0.5f ? 1.0f : 0.0f;   /* custom: the sample's own points */
    c->ex[7] = (float)(sm ? sl_slices(sm, (int)(c->ek[1] + 0.5f)) : SL_NONE);
```

Change `slc_bounds`, and add `, own` to each of its calls in `slc_run` after `ns` (with `const int own = c->ex[4] > 0.5f;` beside `ns`):

```c
static void slc_bounds(const smp_t *sm, int ns, int own, int k, float gate, int32_t *s0, int32_t *e)
{
    int32_t a = (int32_t)smp_cut(sm, own, ns, k), b = (int32_t)smp_cut(sm, own, ns, k + 1);
```

The rest of `slc_bounds` does not change. Other callers: `grep -n 'slc_bounds(' app/dsp/synth.c`.

- [ ] **Step 7: `project.c`.** In the MOD lane clamp, a lane can't choose custom:

```c
                    int hi = tg == MODT_MST ? master_max(l->param) : tp_info_par(l->param, proj.trk[tg].par)
                                                                   ? tp_info_par(l->param, proj.trk[tg].par)->hi : 127;
                    if (tg < NTRK && l->param == TP_E2)      /* (slices: never custom) */
                        hi = tp_auto_hi(l->param, proj.trk[tg].par[TP_ENGINE]);
```

In the lock lane clamp below it, a value above custom is a leftover and keeps meaning 32. Custom itself stays:

```c
                    if (l->val[st] != LOCK_NONE && l->val[st] > i->hi)
                        l->val[st] = (uint8_t)(l->trk < NTRK && l->param == TP_E2 ?
                                               tp_auto_hi(TP_E2, proj.trk[l->trk].par[TP_ENGINE]) : i->hi);
```

- [ ] **Step 8: Run the tests.** Run `sh tests/host/synth_test.sh && sh tests/host/dsp_hash.sh`. Compare `sizeof(smp_t)` on the host before and after:

```bash
for r in b110434 HEAD; do git show $r:app/dsp/sample.h > build/ref/sample_$(echo $r | cut -c1-4).h; done
cp app/dsp/sample.h build/ref/sample_new.h
for h in sample_b110 sample_new; do printf '#include <stdio.h>\n#include "%s.h"\nint main(void){printf("%%zu\\n",sizeof(smp_t));}\n' $h > build/ref/sz.c; cc -DPLAT_HOST -Ibase/include -Ibuild/ref -o build/ref/sz build/ref/sz.c && build/ref/sz; done
```

Expected: the same number twice, every check `ok`, `all the same`. A `dsp_hash` difference is a bug in this task. Never save a new reference to make it pass.

- [ ] **Step 9: Commit**

```bash
git add app tests tools/size_fns.py && git commit -m "Slice engine: custom, the sample's own slice points (bank entry byte 35, the starts before the checkpoints). An LFO on slices keeps its range and never reaches custom"
```

---

### Task 3: The picture, and whether it fits

**Goal:** The slice picture shows the cuts that play, and the complete firmware change is built and measured against the flash slot and RAM before any page work.

> **USER-ORDERED GATE — NON-SKIPPABLE.** This task was requested by the user in the current conversation. It MUST NOT be closed by walking around it, by declaring it "verified inline", or by substituting a cheaper check. Close only after every item in `acceptanceCriteria` has been re-validated independently, with output captured.

**Files:**
- Modify: `app/pages.c` (`pic_slice`)
- Create: `build/ref/size_after.txt` (not committed)

**Acceptance Criteria:**
- [ ] `./build.sh` exits 0, prints no `FAIL`, and makes a new package
- [ ] `app.bin` is at most 597,948 B; its size, the change from `build/ref/size.txt` and the bytes left are reported
- [ ] RAM and `.ram_text` checks pass, and the RAM use compared with Task 1 is reported
- [ ] If it doesn't fit: work stops. The user gets a list of possible trims with the bytes each saves, and nothing is removed

**Verify:** `rm -f app/build/loom.fwsc; set -o pipefail; ./build.sh 2>&1 | tee build/ref/build_after.log; echo "exit $?"; grep -c FAIL build/ref/build_after.log; ls -l app/build/loom.fwsc; stat -f '%z %N' $(awk '/app.bin/{print $NF; exit}' build/ref/size.txt)` → `exit 0`, `0`, a new package, at most `597948`

**Steps:**

- [ ] **Step 1: The picture.** In `pic_slice`, declare `int own = p[TP_E2] == SL_CUSTOM;` and `uint8_t cx[SMP_NCUT + 1u];`. Initialize `ns` to `sl_count(p[TP_E2])` as now. After the `if (!sm) { ... return; }` block:

```c
    ns = sl_slices(sm, p[TP_E2]);
    for (int k = 0; k <= ns; k++)                    /* each cut's column (the + 1: an even cut's is k * w / ns) */
        cx[k] = (uint8_t)((smp_cut(sm, own, ns, k) + 1u) * (uint32_t)w / sm->n);
    cx[0] = 0;
    cx[ns] = (uint8_t)w;                             /* (w is 200 at most) */
```

Replace the tint, the column loop's first two lines, and the cuts loop:

```c
    if (on)
        cv_rect(x0 + cx[sl], wy, cx[sl + 1] - cx[sl], wh, K_TINT);
    cv_rect(x0, cy, w, 1, K_LINE);
    for (int32_t x = 0, k = 0; x < w; x++) {
        while (k < ns - 1 && x >= cx[k + 1])
            k++;
        int32_t a = cx[k], b = cx[k + 1], in = (x - a) * 1000 < gate * (b - a);
```

```c
    for (int k = 1; k < ns; k++) {                   /* the cuts: a gap through the wave, a tick above and below */
        cv_rect(x0 + cx[k], wy, 1, wh, K_BG);
        cv_rect(x0 + cx[k], wy, 1, 3, K_LINE);
        cv_rect(x0 + cx[k], wy + wh - 3, 1, 3, K_LINE);
    }
```

Compare `slice_engine.png` and `slice_playing.png` from `tests/scenarios/slice.xy` with the same shots from `b110434`. They must be identical. The old code put column x in slice `x * ns / w`, so if a column at a cut differs, compute even slices the old way: `k = own ? k : x * ns / w`.

- [ ] **Step 2: Build and measure.** Run the Verify command. Save the same lines as in Task 1 to `build/ref/size_after.txt`, then `diff build/ref/size.txt build/ref/size_after.txt`.

- [ ] **Step 3: If it doesn't fit, stop.** Find what grew: `llvm-nm -S --size-sort app/build/loom.elf | tail -60` (from `~/.pi32v2-llvm/current/bin`). Try only changes that don't alter sound or features: `smp_cut` called out of line from `pages.c`, and one shared cuts loop. Then report the trims that would change something, with the bytes each saves, and wait for the user.

- [ ] **Step 4: Commit** (only if it fits):

```bash
git add app/pages.c && git commit -m "Slice picture: the cuts that play, a sample's own points too"
```

---

### Task 4: The bank format in Python and JavaScript

**Goal:** Both writers make and read the same points, keep them when samples are re-sent or made smaller, and the JavaScript has the page's tested editing rules.

**Files:**
- Modify: `tools/sampleio.py`, `tools/loom_samples.py`, `app/web/samples/loom_samples.js`
- Test: `tests/host/bank_test.py`, `tests/host/samples_web.mjs`, `tests/host/install_web.mjs`, `tests/host/backup_web.mjs`

**Acceptance Criteria:**
- [ ] Python and JavaScript make identical banks with points (2, 5 and 32 slices, across both windows), and banks without points are the same bytes as `b110434`'s
- [ ] Reading a bank back and building it again gives the same image, in both
- [ ] Points survive `atRateKept` / `at_rate_stored`, a backup and the installer's rebuild. A sample whose slices would get too short is not made smaller
- [ ] Points that aren't valid throw an error naming the sample. A version 2 bank's byte 35 and a wavetable's are ignored
- [ ] The update record's mark in a sample's starts moves that sample on by 4 bytes
- [ ] The editing functions keep every result valid, and never return more than 32 points

**Verify:** `$PYTHON tests/host/bank_test.py && node tests/host/samples_web.mjs $PYTHON && node tests/host/backup_web.mjs $PYTHON && node tests/host/install_web.mjs $PYTHON` → no `FAIL`, `bank tool: all ok`, `samples web: as loom_samples.py`

**Steps:**

- [ ] **Step 1: The failing tests.** In `bank_test.py`, before its final `print`:

```python
# ---- a sample's own slice points: byte 35 and the starts before the checkpoints
cuts2, cuts5 = [0, 30000], [0, 8192, 24576, 32768, 49152]
cuts32 = [k * 2048 for k in range(32)]
smps = [("long", a, 60, None, 1, 22050, 0, cuts32), ("odd", b, 60, None, 0, 16000, 0, cuts5),
        ("two", c, 60, None, 0, 11025, 0, cuts2), ("none", c, 60, None, 0, 11025)]
img = sio.user_bank(smps)
h, es = entries(img)
for k, cu in enumerate((cuts32, cuts5, cuts2, [])):
    tb = sio.cut_bytes(len(cu))
    ck = es[k]["ck"]
    got = list(struct.unpack_from(f"<{len(cu)}H", img, ck - tb))
    check(f"{es[k]['name']}: {len(cu)} slices in byte 35, the starts before the checkpoints, in one window",
          img[sio.ENT0 + k * sio.ENT + 35] == len(cu) and got == cu and ck % 4 == 0 and
          (not cu or sio.region_of(ck - tb) == sio.region_of(ck)))
check("read back and built again: the same image", sio.user_bank(sio.stored_of(img)) == img)
v2img = bytearray(v2)
v2img[sio.ENT0 + 35] = 5
check("a version 2 bank's byte 35 is ignored", all(t[7] is None for t in sio.stored_of(bytes(v2img))))
for what, bad_cuts in (("one", [0]), ("33", [k * 1900 for k in range(33)]), ("first not 0", [4, 30000]),
                       ("out of order", [0, 40000, 30000]), ("too close", [0, 30000, 30001])):
    try:
        sio.user_bank([("wrong", c, 60, None, 0, 11025, 0, bad_cuts)])
        check(f"bad points refused ({what})", False)
    except ValueError as e:
        check(f"bad points refused, the sample named ({what})", "wrong" in str(e))
small = ls.at_rate_stored(sio.stored_of(img)[1], 11025)
check("made smaller: the points kept", small[5] == 11025 and list(small[7]) == cuts5)
# the mark in the starts: 0x5441 is "AT" in memory, put where a sector of the second window has its 0xF06
first = sio.region_starts()[1] + sio.REC_MARK - 2
fill = (first - sio.BANK_HDR) * 2                  # about this many samples before it
hit = None
for n in range(fill - 60000, fill, 16):
    lead = sio.Stored(n, b"\0" * ((n + sio.BLK - 1) // sio.BLK * 4), b"\0" * ((n + 1) // 2))
    t = sio.user_bank([("lead", lead, 60, None, 0, 22050), ("mark", c, 60, None, 0, 11025, 0, [0, 0x1000])])
    if struct.unpack_from("<I", t, sio.ENT0 + sio.ENT + 16)[0] - 4 == first:
        hit = lead
        break
check("a layout whose second start lands on the mark was found", hit is not None)
if hit:
    t = sio.user_bank([("lead", hit, 60, None, 0, 22050), ("mark", c, 60, None, 0, 11025, 0, [0, 0x5441])])
    ck = struct.unpack_from("<I", t, sio.ENT0 + sio.ENT + 16)[0]
    check("the mark in the starts: the sample moved on by 4 bytes", ck - 4 == first + 4 and not sio._marks(t, len(t)))
```

If `ls` isn't the name `bank_test.py` imports `loom_samples` as, use that name.

In `samples_web.mjs`, before its final `console.log`:

```js
// 6. a sample's own slice points: the same bank as the command line's, kept, and the page's editing
{
  const mk = (n, f) => Int16Array.from({ length: n }, (_, i) => Math.round(15000 * Math.sin(i * f)));
  const cuts = [[0, 30000], [0, 8192, 24576, 32768, 49152], Array.from({ length: 32 }, (_, k) => k * 2048)];
  const specs = [[210000, 2], [30000, 1], [5000, 0]].map(([n, c], k) => ({ name: `cut ${k}`, s: mk(n, 0.02 + k * 0.01),
    root: 60, loop: null, bars: k, rate: [22050, 16000, 11025][k], cuts: cuts[c] }));
  specs.push({ name: "none", s: mk(3000, 0.05), root: 60, loop: null, bars: 0, rate: 11025 });
  const f = join(dir, "cuts.json");
  writeFileSync(f, JSON.stringify(specs.map((p) => ({ ...p, s: Array.from(p.s) }))));
  const a = Buffer.from(py(`import json, sampleio as sio
sp = json.load(open("${f}"))
sys.stdout.write(sio.user_bank([(p["name"], p["s"], p["root"], None, p["bars"], p["rate"], 0, p.get("cuts")) for p in sp]).hex())`), "hex");
  const img = L.userBank(specs), kept = L.keptOf(img);
  check(`points: the same image as sampleio's (${img.length} B)`, Buffer.compare(a, Buffer.from(img)) === 0);
  check("points: read back as they were", specs.every((p, k) => JSON.stringify(kept[k].cuts) === JSON.stringify(p.cuts || null)));
  check("points: built again, the same image", Buffer.compare(Buffer.from(L.build(kept).img), Buffer.from(img)) === 0);
  const moved = { ...kept[1], cuts: [0, 20000] }, re = L.keptOf(L.build([moved]).img)[0];
  check("points changed on a kept sample: its audio byte for byte", Buffer.compare(Buffer.from(re.adpcm), Buffer.from(kept[1].adpcm)) === 0 &&
    Buffer.compare(Buffer.from(re.ckb), Buffer.from(kept[1].ckb)) === 0 && JSON.stringify(re.cuts) === "[0,20000]");
  check("points: kept when a sample is made smaller", JSON.stringify(L.atRateKept(kept[0], 11025).cuts) === JSON.stringify(cuts[2]));
  const tight = { ...kept[1], cuts: [0, Math.ceil(66 * 65536 / kept[1].n)] };
  check("a sample whose slices would get too short isn't made smaller", L.cutsValid(tight.cuts, tight.n) && !L.canShrink(tight, 11025));
  let err = null;
  try { L.userBank([{ ...specs[3], name: "wrong", cuts: [0, 1] }]); } catch (e) { err = e; }
  check("bad points: refused, the sample named", err instanceof L.CutsError && err.message.includes("wrong"));
  // the editing rules
  const n = 11025;
  let c = L.addCut(null, 32768, n);
  check("add: the first point makes two slices", JSON.stringify(c) === "[0,32768]");
  check("add: too close to another, or to the end, is refused", L.addCut(c, 32769, n) === null && L.addCut(c, 65535, n) === null);
  check("move: stops at its neighbours and never moves slice 1", L.cutsValid(L.moveCut(c, 1, -999, n), n) &&
    L.cutsValid(L.moveCut(c, 1, 99999, n), n) && JSON.stringify(L.moveCut(c, 0, 500, n)) === JSON.stringify(c));
  check("remove: the last movable point leaves none", L.removeCut(c, 1) === null && JSON.stringify(L.removeCut(c, 0)) === JSON.stringify(c));
  check("even: 4, 8, 16, 32 are valid; a short sample has none", [4, 8, 16, 32].every((k) => L.evenCuts(k, n).length === k) &&
    L.evenCuts(32, 1000) === null);
  check("add: never more than 32", L.addCut(L.evenCuts(32, 100000), 1000, 100000) === null);
  for (let i = 0; i < 3000; i++) {                 // anything at all: always none, or valid
    const r = Math.floor((rnd() + 0.5) * 3), k = Math.floor((rnd() + 0.5) * (c ? c.length : 1)), at = Math.floor((rnd() + 0.5) * 65536);
    if (r === 0) c = L.addCut(c, at, n) || c;
    else if (c) c = r === 1 ? L.moveCut(c, k, at, n) : L.removeCut(c, k);
    if (!L.cutsValid(c, n)) { check(`edit ${i}: still valid`, false); break; }
  }
  check("3000 edits: always valid", L.cutsValid(c, n));
}
```

In `backup_web.mjs` and `install_web.mjs`, give one of the user samples passed to `userBank` `cuts: [0, 20000, 40000]` (choose one at least 10,000 samples long). After the restored or rebuilt image is available, check that `keptOf(image).find((it) => it.name === NAME).cuts` is `[0, 20000, 40000]`, using that file's `check` and its variable names.

Run the Verify command. Expected: `cut_bytes`, `addCut` and the others don't exist.

- [ ] **Step 2: `sampleio.py`.** Add to the docstring's entry description: byte 35 is the number of slices of its own, 0 none, their starts (u16 fractions of 65536, zeros to 4 bytes) just before the checkpoints. After the constants:

```python
CUT_MAX, CUT_MIN = 32, 64       # a sample's own slices (dsp/sample.h SMP_NCUT), the fewest samples in one (SMP_CUT_MIN)


def cut_bytes(k):
    """the bytes of k slices' starts, before the checkpoints"""
    return (2 * k + 3) & ~3


def cuts_valid(cuts, n):
    """a sample of n samples can have these points (None or empty: none)"""
    if not cuts:
        return True
    if not 2 <= len(cuts) <= CUT_MAX or cuts[0] != 0 or any(not 0 <= f < 65536 for f in cuts):
        return False
    at = [f * n // 65536 for f in cuts] + [n]
    return all(q - p >= CUT_MIN for p, q in zip(at, at[1:]))
```

In `stored_of`, name the spare field `nc`. The wavetable tuple gets `None` as its eighth item, the sample tuple gets `cuts`:

```python
        cuts = None
        if blk == BLK and 2 <= nc <= CUT_MAX and c - cut_bytes(nc) >= BANK_HDR:
            cuts = list(struct.unpack_from(f"<{nc}H", img, c - cut_bytes(nc)))
            if not cuts_valid(cuts, n):
                cuts = None
```

Update its docstring: `[(name, Stored, root, loop, bars, rate, flags, cuts)]`. In `user_bank`, after `flags`:

```python
        cuts = more[3] if len(more) > 3 and not flags & E_WT else None
        if not cuts_valid(cuts, len(s)):
            raise ValueError(f"{name}: slice points: 2..{CUT_MAX} slices, the first at 0, each at least {CUT_MIN} samples")
        cutb = struct.pack(f"<{len(cuts)}H", *cuts).ljust(cut_bytes(len(cuts)), b"\0") if cuts else b""
```

Put the checkpoints after `cutb` in both `blobs.append` calls for samples (`cutb + s.ckb`, `cutb + struct.pack(...)`). Append `len(cuts) if cuts else 0` to both `meta.append` tuples (a wavetable's is 0). The header is:

```python
    ents = b"".join(struct.pack("<12sIIIIIBBBBHH", nm.encode().ljust(NAME_LEN, b"\0"), a, c + (cut_bytes(nc) if nc else 0),
                                n, ls, le, root, flags, bars, nc, rate, 0)
                    for (nm, n, ls, le, root, flags, bars, rate, nc), (c, a) in zip(meta, where))
```

- [ ] **Step 3: `loom_samples.py`.** `at_rate_stored` keeps the points:

```python
    name, st, root, loop, bars, old, flags, *more = p
    ...
    return Factory((name, s16, root, loop, bars, rate, flags, more[0] if more else None))
```

In `make_room`, add to the condition:

```python
                    and sio.cuts_valid(p[7] if len(p) > 7 else None, int(len(p[1]) * cap / p[5])):
```

Check every other place that unpacks these tuples: `grep -n 'flags = p\|in sio.stored_of\|\*p' tools/*.py tests/host/*.py`. Anything that unpacks exactly seven needs `*_` at the end.

- [ ] **Step 4: `loom_samples.js`.** After `HDR_USED`:

```js
// a sample's own slice points (dsp/sample.h smp_cut): `cuts`, each slice's start as a fraction of the length (of
// 65536), or null. Byte 35 of its entry says how many, and the starts lie before its checkpoints. A slice is at least
// CUT_MIN samples at the rate it's stored at. The page's editing rules: each returns new points (null: none, or for
// addCut and evenCuts "can't"), always valid for a sample of n samples
export const CUT_MAX = 32, CUT_MIN = 64;
export class CutsError extends Error {}
export const cutBytes = (k) => (2 * k + 3) & ~3;
export const cutAt = (f, n) => Math.floor(f * n / 65536);
export function cutsValid(cuts, n) {
  if (!cuts || !cuts.length) return true;
  if (cuts.length < 2 || cuts.length > CUT_MAX || cuts[0] !== 0) return false;
  return cuts.every((f, k) => Number.isInteger(f) && f >= 0 && f < 65536 &&
    (k + 1 < cuts.length ? cutAt(cuts[k + 1], n) : n) - cutAt(f, n) >= CUT_MIN);
}
export function evenCuts(count, n) {
  const c = Array.from({ length: count }, (_, k) => k * 65536 / count);
  return cutsValid(c, n) ? c : null;
}
export function addCut(cuts, f, n) {
  const c = [...new Set([...(cuts || [0]), Math.round(f)])].sort((a, b) => a - b);
  return c.length > (cuts ? cuts.length : 1) && cutsValid(c, n) ? c : null;
}
export function moveCut(cuts, k, f, n) {           // (it stops at its neighbours)
  if (k < 1 || k >= cuts.length) return cuts;
  const gap = Math.ceil((CUT_MIN + 1) * 65536 / n);
  const lo = cuts[k - 1] + gap, hi = (k + 1 < cuts.length ? cuts[k + 1] : 65536) - gap;
  if (lo > hi) return cuts;
  const c = [...cuts];
  c[k] = Math.max(lo, Math.min(hi, Math.round(f)));
  return cutsValid(c, n) ? c : cuts;
}
export function removeCut(cuts, k) {
  if (k < 1 || k >= cuts.length) return cuts;
  return cuts.length > 2 ? cuts.filter((_, i) => i !== k) : null;
}
```

Use these in the bank code:
- `blobOf(smp)` becomes `audioOf(smp)`. The new `blobOf` puts the starts first:

```js
function blobOf(smp) {
  const [ckb, adpb] = audioOf(smp);
  if (isWt(smp) || !smp.cuts || !smp.cuts.length) return [ckb, adpb];
  const tb = cutBytes(smp.cuts.length), b = new Uint8Array(tb + ckb.length);
  smp.cuts.forEach((f, k) => { b[2 * k] = f & 255; b[2 * k + 1] = f >> 8; });
  b.set(ckb, tb);
  return [b, adpb];
}
```

- In `userBank`, after the `no audio` check: ``if (!cutsValid(smp.cuts, n)) throw new CutsError(`${smp.name}: a slice is too short at this quality, or its slice points aren't valid`);``. The sample's `meta` gets `ncut: smp.cuts ? smp.cuts.length : 0`, a wavetable's `ncut: 0`.
- In the header: `v.setUint32(o + 16, where[k][0] + (m.ncut ? cutBytes(m.ncut) : 0), true);` and `hdr[o + 35] = m.ncut;`
- `parseHeader`'s entries get `ncut: hdr[o + 35]`.
- In `keptOf`, before its last `return`, and add `cuts` to the object it returns:

```js
    const at = e.ckOff - cutBytes(e.ncut);
    let cuts = null;
    if (blk === BLK && e.ncut >= 2 && e.ncut <= CUT_MAX && at >= BANK_HDR) {
      cuts = Array.from({ length: e.ncut }, (_, k) => img[at + 2 * k] | img[at + 2 * k + 1] << 8);
      if (!cutsValid(cuts, e.n)) cuts = null;
    }
```

- `build`'s new-item return and `atRateKept`'s return get `cuts: it.cuts || null`.
- In `makeRoom`, the condition becomes `isFactory(it) || !it.adpcm || it.rate <= cap || !canShrink(it, cap)`, with:

```js
export const canShrink = (it, rate) => cutsValid(it.cuts, lengthAt(it.n, it.rate, rate));
```

- [ ] **Step 5: Run the Verify command**, then check that banks without points have the same bytes as before:

```bash
mkdir -p build/ref/old && git archive b110434 tools app/samples | tar -x -C build/ref/old
for d in build/ref/old .; do (cd $d && $PYTHON -c "
import sys, hashlib; sys.path.insert(0, 'tools')
import sampleio as s
x=[int(9000*((i*37%200)/100-1)) for i in range(60000)]
print(hashlib.sha256(s.user_bank([('a',x,60,None,1,22050),('b',x[:5001],61,(5,900),0,16000)])).hexdigest())"); done
```

Expected: the same hash twice.

- [ ] **Step 6: Commit**

```bash
git add tools app/web tests && git commit -m "Sample bank: slice points written, read back and kept (sampleio.py, loom_samples.js), and the page's editing rules"
```

---

### Task 5: The samples page's slice editor

**Goal:** Edit slices on the samples page adds, moves, removes, previews and clears points by mouse, touch or keyboard.

**Files:**
- Modify: `app/web/samples/index.html`
- Create: `tests/host/slices_page.mjs`

**Acceptance Criteria:**
- [ ] One panel is open at a time, and wavetables have none. Each action works by pointer and by keyboard, and focus is never lost
- [ ] The points reach the planned bank, and **Send** is enabled after a change. Replacing a sample clears its points, and renaming and moving it keep them
- [ ] Sliders have a name, range and value text. axe finds no serious or critical problem in light or dark, at desktop or phone width, with the panel open
- [ ] No horizontal scroll at 375 px. Handles can be pressed across at least 24 px
- [ ] **Play** starts one source, for the selected slice only. The test replaces the audio output, so nothing sounds

**Verify:** `node tests/host/slices_page.mjs` → every line `ok`, exit 0. Then the a11y check in Step 5 exits 0.

**Steps:**

- [ ] **Step 1: The styles**, after `.smp .acts`:

```css
  .cuts { grid-column: 2; border: 1px solid var(--rule); border-radius: 8px; padding: 12px; min-width: 0; }
  .cutwave { position: relative; height: 120px; margin: 0 12px 12px; cursor: copy; }
  .smp .cutwave canvas { height: 120px; }
  .cut { position: absolute; top: 0; bottom: 0; width: 24px; margin-left: -12px; padding: 0; border: 0; border-radius: 4px;
         background: linear-gradient(var(--ink), var(--ink)) center / 2px 100% no-repeat; cursor: ew-resize; touch-action: none; }
  .cut.first { cursor: pointer; }
  .cut.sel { background-image: linear-gradient(var(--accent), var(--accent)); background-size: 4px 100%; }
  .cutbar { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin: 0 0 8px; font-size: 14px; }
  .cuts p { margin: 0; }
```

- [ ] **Step 2: The panel's code**, before `// ---- files -> samples`:

```js
// ---- the slice editor: one sample's points at a time (its item, the slice selected). The rules are loom_samples.js's
// (addCut, moveCut, ...): this draws them. A move redraws the handles at once, the bank's plan a moment later
let cutIt = null, cutSel = 0, cutTimer = 0, cutCtx = null, cutSrc = null;
// its length as the rules check it: stored, or for a new sample at the lowest rate it could be stored at
function cutLen(it) { return it.adpcm ? it.n : it.s ? it.s.length : lengthAt(it.x.length, it.sr, it.rate || AUTO[AUTO.length - 1]); }
function cutSecs(it) { return it.x ? it.x.length / it.sr : lengthOf(it) / it.rate; }
function cutStop() { if (cutSrc) { try { cutSrc.stop(); } catch (_) { /* it has ended */ } cutSrc = null; } }
function cutPlay(it) {                               // the slice selected, from the start of its place to the next
  cutStop();
  const x = it.x || Float32Array.from(it.s || imaDecode(it.adpcm, it.n), (v) => v / 32768), sr = it.x ? it.sr : it.rate;
  const c = it.cuts || [0], a = cutAt(c[cutSel] || 0, x.length), b = cutSel + 1 < c.length ? cutAt(c[cutSel + 1], x.length) : x.length;
  cutCtx = cutCtx || new AudioContext();
  cutCtx.resume();
  const at = Math.max(8000, sr), buf = cutCtx.createBuffer(1, Math.max(1, b - a), at);   // (a browser's lowest rate)
  buf.copyToChannel(Float32Array.from(x.subarray(a, b)), 0);
  cutSrc = cutCtx.createBufferSource();
  cutSrc.buffer = buf;
  cutSrc.playbackRate.value = sr / at;
  cutSrc.connect(cutCtx.destination);
  cutSrc.start();
}
function cutPanel(it, i) {
  const p = document.createElement("div"), secs = cutSecs(it), n = cutLen(it);
  p.className = "cuts";
  p.id = `cuts${i}`;
  p.setAttribute("role", "group");
  p.setAttribute("aria-label", `user ${i + 1}: slices`);
  p.innerHTML = `<div class="cutwave"><canvas width="1400" height="240" aria-hidden="true"></canvas></div>
    <div class="cutbar">
      <button class="quiet cplay">Play slice</button>
      <button class="quiet cadd">Add point</button>
      <button class="quiet cdel">Remove point</button>
      <button class="quiet cclr">Clear</button>
    </div>
    <div class="cutbar" role="group" aria-label="Start from even slices"><span>Start from</span>
      ${[4, 8, 16, 32].map((k) => `<button class="quiet ceven" data-n="${k}" aria-label="${k} even slices">${k}</button>`).join("")}
    </div>
    <p class="small">Click the waveform to add a point, and drag a point to move it. With the keyboard, use the arrow keys
      to move a point (Shift for bigger steps) and Delete to remove it. On the FM-1, set the slice engine's
      <b>slices</b> to <b>custom</b>.</p>`;
  const w = p.querySelector(".cutwave");
  const fracAt = (ev) => { const r = w.getBoundingClientRect(); return (ev.clientX - r.left) / r.width * 65536; };
  const text = (f) => `${(f / 65536 * secs).toFixed(3)} seconds`;
  const buttons = () => {
    const c = it.cuts || [0];
    p.querySelector(".cdel").disabled = busy || cutSel < 1;
    p.querySelector(".cclr").disabled = busy || !it.cuts;
    p.querySelector(".cadd").disabled = busy || !halve(c);
    p.querySelector(".cplay").disabled = busy;
    for (const b of p.querySelectorAll(".ceven")) b.disabled = busy || !evenCuts(Number(b.dataset.n), n);
  };
  const halve = (c) => addCut(it.cuts, (c[cutSel] + (cutSel + 1 < c.length ? c[cutSel + 1] : 65536)) / 2, n);
  const place = (h, k) => {                          // a handle where its point is
    const c = it.cuts || [0];
    h.style.left = `${c[k] / 655.36}%`;
    h.classList.toggle("sel", k === cutSel);
    if (!k) { h.setAttribute("aria-pressed", String(cutSel === 0)); return; }
    h.setAttribute("aria-valuemin", Math.round(c[k - 1] / 65.536 * secs));
    h.setAttribute("aria-valuemax", Math.round((k + 1 < c.length ? c[k + 1] : 65536) / 65.536 * secs));
    h.setAttribute("aria-valuenow", Math.round(c[k] / 65.536 * secs));
    h.setAttribute("aria-valuetext", text(c[k]));
  };
  const placeAll = () => { w.querySelectorAll(".cut").forEach((h, k) => place(h, k)); buttons(); };
  const pick = (k) => { if (cutSel !== k) { cutSel = k; placeAll(); } };
  const move = (k, f) => { it.cuts = moveCut(it.cuts, k, f, n); placeAll(); cutsChanged(); };
  const handles = (focus) => {                       // as many as there are points; focus: the selected one
    w.querySelectorAll(".cut").forEach((h) => h.remove());
    (it.cuts || [0]).forEach((_, k) => {
      const h = document.createElement(k ? "div" : "button");
      h.className = k ? "cut" : "cut first";
      h.setAttribute("aria-label", k ? `Slice ${k + 1} start` : "Slice 1, starts at 0");
      if (k) {
        h.setAttribute("role", "slider");
        h.tabIndex = 0;
        if (busy) h.setAttribute("aria-disabled", "true");
      } else h.disabled = busy;
      h.onfocus = () => pick(k);
      h.onclick = (ev) => { ev.stopPropagation(); pick(k); };
      h.onpointerdown = (ev) => {
        ev.stopPropagation();
        if (busy) return;
        h.focus();
        pick(k);
        if (!k) return;
        const off = it.cuts[k] - fracAt(ev);         // (it doesn't jump to the pointer)
        h.setPointerCapture(ev.pointerId);
        h.onpointermove = (e) => move(k, fracAt(e) + off);
        h.onpointerup = h.onpointercancel = () => { h.onpointermove = null; };
      };
      h.onkeydown = (ev) => {
        if (busy || !k) return;
        const ms = Math.max(1, 65.536 / secs) * (ev.shiftKey ? 10 : 1);
        const d = { ArrowLeft: -ms, ArrowDown: -ms, ArrowRight: ms, ArrowUp: ms }[ev.key];
        if (d) move(k, it.cuts[k] + d);
        else if (ev.key === "Home") move(k, 0);
        else if (ev.key === "End") move(k, 65536);
        else if (ev.key === "Delete" || ev.key === "Backspace") drop(k);
        else return;
        ev.preventDefault();
      };
      w.appendChild(h);
    });
    placeAll();
    if (focus) w.querySelectorAll(".cut")[cutSel].focus();
  };
  const drop = (k) => {
    if (busy || k < 1) return;
    it.cuts = removeCut(it.cuts, k);
    cutSel = k - 1;
    handles(true);
    cutsChanged();
    say(it.cuts ? `Point removed: ${it.cuts.length} slices.` : "No slice points left.");
  };
  const add = (c, f) => {                            // c: the new points, f: the new one
    if (!c) {
      fail((it.cuts || []).length >= CUT_MAX ? `A sample has at most ${CUT_MAX} slices.` : "That's too close to another point or to an end.");
      return;
    }
    it.cuts = c;
    cutSel = f === undefined ? cutSel + 1 : c.indexOf(Math.round(f));
    handles(true);
    cutsChanged();
    say(`Point added: ${c.length} slices.`);
  };
  w.onclick = (ev) => { if (!busy) { const f = fracAt(ev); add(addCut(it.cuts, f, n), f); } };
  p.querySelector(".cplay").onclick = () => cutPlay(it);
  p.querySelector(".cadd").onclick = () => add(halve(it.cuts || [0]));
  p.querySelector(".cdel").onclick = () => drop(cutSel);
  p.querySelector(".cclr").onclick = () => { it.cuts = null; cutSel = 0; handles(true); cutsChanged(); say("Slice points cleared."); };
  for (const b of p.querySelectorAll(".ceven"))
    b.onclick = () => { it.cuts = evenCuts(Number(b.dataset.n), n); cutSel = 0; handles(false); cutsChanged(); say(`${it.cuts.length} even slices.`); };
  handles(false);
  return p;
}
function cutsChanged() {                             // the bank's plan, once the points rest (Send plans again itself)
  cutStop();
  clearTimeout(cutTimer);
  cutTimer = setTimeout(() => { replan(); foot(); }, 250);
}
```

`fracAt` uses the wave's box, which has the 12 px margins, so a handle at either end stays inside the panel. `say`, `fail`, `busy` and `lengthOf` are the page's own.

- [ ] **Step 3: Put it in the list.** In `render`:
- At the start: `clearTimeout(cutTimer); cutStop(); if (cutIt && !items.includes(cutIt)) cutIt = null;`
- In a sample's `.opts`, after Loop: `<button class="link ced" aria-label="Edit user ${i + 1}'s slices" aria-expanded="${it === cutIt}"${it === cutIt ? ` aria-controls="cuts${i}"` : ""}>Edit slices${it.cuts ? ` (${it.cuts.length})` : ""}</button>`
- With the other handlers: `r.querySelector(".ced").onclick = () => { cutIt = cutIt === it ? null : it; cutSel = 0; render({ row: i, sel: ".ced" }); };`
- After `list.appendChild(r)`: `if (it === cutIt) r.appendChild(cutPanel(it, i));`. Change the next line to draw the first canvas (`r.querySelector(":scope > canvas")`), then add `if (it === cutIt) wave(r.querySelector(".cutwave canvas"), picOf(it), "--wave");`. Move the loop that sets `disabled = true` while busy before the panel is added, as the panel sets its own.
- Move everything from `const ok = plan && !plan.err;` up to, but not including, `if (focus)` into a new `function foot() { ... }`, and call `foot();` there. `foot` must use no variables from `render` (check `list`).
- In `foot`, also update the open panel's button: `const ed = document.querySelector('.ced[aria-expanded="true"]'); if (ed && cutIt) ed.textContent = "Edit slices" + (cutIt.cuts ? ` (${cutIt.cuts.length})` : "");`
- In `replan`'s catch: `plan = { err: e.message, cuts: e instanceof CutsError };`. In `foot`'s room text, put this before `!ok ?`: `!ok && plan.cuts ? `${plan.err}. Move its points apart, or pick a higher quality.` :`. The message names the sample, and **Send** stays disabled because `changed()` is false with an error.
- `addFiles`' replacement is a new item without `cuts`. If the replaced item's panel was open, set `cutIt = got[0]; cutSel = 0` so it stays open on the new audio.

- [ ] **Step 4: The page's test.** Create `tests/host/slices_page.mjs`. It builds the page the way `tools/make_pages.py` does (read how it fills `/*LIB*/` with `loom_samples.js` and `fm1ports.js`, and run that function into `build/slices_page/`). It serves that folder from `127.0.0.1` with `node:http`, and opens it with the Playwright from `../fm1-reader/tools/a11y` (`createRequire` from that folder's `package.json`). If that isn't installed, it prints `skip` and exits 0, as `run_tests.sh` does without node.

Test setup:
- In the served copy only, add `window.__t = { get items() { return items; }, set(v) { items = v; readOk = true; render(); }, get plan() { return plan; }, get sel() { return cutSel; } };` after the final `render();`. The real page has no test hook.
- With `page.addInitScript`, replace `window.AudioContext` with a class that counts `start()` calls and records each buffer's length, so there is no audio device.
- Fill the list with two samples and a wavetable. The first sample is stored (made in Node with `L.keptOf(L.userBank(...))` and passed as arrays, rebuilt into typed arrays in the page). The second is new (`x`, `sr: 44100`, one second of a sine).

Check each of these, with one `ok` / `FAIL` line each and exit 1 on any failure:

1. Two **Edit slices** buttons, none for the wavetable. Opening the second closes the first, and `aria-expanded` follows.
2. A click at 50 % of the wave gives `cuts` `[0, about 32768]`, and the new handle has focus. A click 1 px from it adds nothing and fills `#alert`.
3. Dragging the handle to 75 % moves it (more than 40,000). Dragging it past the end keeps it before the end (`L.cutsValid`).
4. ArrowRight moves it by `round(65.536 / secs)` (within 1), Shift by ten times that, and focus stays on it. `aria-valuetext` ends in `seconds`.
5. After 300 ms, `L.keptOf(__t.plan.img)[0].cuts` equals the first sample's points, and its `adpcm` is the same as before.
6. **Add point** from the keyboard (focus the button and press Enter) adds one. Delete on a handle removes it, and focus goes to the one before. Clear leaves `null` and focuses slice 1.
7. Start from 8, focus handle 3, **Play slice**: one `start()`, and the buffer is an eighth of the sample (within 1).
8. Start from 32, then a click on the wave: still 32 points, and `#alert` says at most 32.
9. Renaming and moving the sample keep its points. Replacing it through `#files` with a WAV made in the test clears them.
10. Repeat the click and drag in a context with `hasTouch: true` and a 375 px viewport (`page.touchscreen.tap` to add, then pointer events with `pointerType: "touch"` to drag). `document.documentElement.scrollWidth <= 375`, and each `.cut` is at least 24 px wide.
11. Inject `axe-core/axe.min.js` from the same folder. With the panel open, in light and dark at 1280 and 375 px, there is no `serious` or `critical` problem.
12. No page errors or console errors, apart from fonts that couldn't load. Block requests to other hosts with `page.route`.

Save screenshots of the open panel (light and dark, desktop and phone) in `build/slices_page/`, read them, and fix anything that overlaps or is cut off. Add after the `samples-web` line in `tests/run_tests.sh`:

```sh
    run slices-page node tests/host/slices_page.mjs "$PY"   # the samples page's slice editor, in a headless Chrome, silent
```

- [ ] **Step 5: Check the built site's page too:**

```bash
node tests/host/slices_page.mjs $PYTHON
node ../fm1-reader/tools/a11y/check.mjs build/slices_page
```

- [ ] **Step 6: Commit**

```bash
git add app/web/samples tests && git commit -m "Samples page: edit a sample's slice points (mouse, touch or keyboard), hear a slice, start from even ones"
```

---

### Task 6: The whole thing together, and the docs

**Goal:** A bank with points works in the whole app and loads in 0.20.3, the manual explains it, and the full test suite and final build pass.

**Files:**
- Create: `tests/scenarios/customslice.xy`
- Modify: `tests/run_tests.sh`, `docs/MANUAL.md`, `app/web/samples/index.html` (its help text), `app/words.tsv` if the words audit needs it

**Acceptance Criteria:**
- [ ] The scenario shows custom with five uneven slices and, on a sample without points, eight. A project saved with custom still has it after a restart, and a leftover lock of 90 loads as 3
- [ ] The 0.20.3 simulator loads the bank with both samples, and the slice engine plays it
- [ ] The screen-reader words audit is clean, and the layout audit finds nothing new
- [ ] `tests/run_tests.sh` passes, with `dsp-hash` run, not skipped. The final build still fits, with the same checks as Task 3
- [ ] The manual and the page say how to choose custom, what it does without points, and that older firmware cuts evenly

**Verify:** `sh tests/run_tests.sh 2>&1 | tee build/ref/tests.log; grep -cE '^  FAIL' build/ref/tests.log; grep 'dsp-hash' build/ref/tests.log` → `0`, `ok   dsp-hash`. Then Task 3's Verify command again.

**Steps:**

- [ ] **Step 1: The test bank.** In `tests/run_tests.sh`, after the `bank-tool` line:

```sh
# a bank with slice points of its own (tests/scenarios/customslice.xy): "cut" (five uneven slices) and "plain" (none)
run cuts-bank "$PY" -c "import sys, math; sys.path.insert(0, 'tools'); import sampleio as s
x = [int(12000 * math.sin(i * (0.05 + 0.02 * (i // 2048)))) for i in range(16384)]
open('build/gen/cuts_bank.bin', 'wb').write(s.user_bank([('cut', x, 53, None, 1, 22050, 0, [0, 8192, 24576, 32768, 49152]),
    ('plain', x, 53, None, 1, 22050)]))"
```

- [ ] **Step 2: The scenario.** Write `tests/scenarios/customslice.xy`. Use the commands `slice.xy`, `samples.xy` and `midicc.xy` already use (and the save and restart commands of a scenario that saves a project: `grep -ln 'reboot' tests/scenarios/*.xy`):
  1. `samples build/gen/cuts_bank.bin`. On T3, choose the slice engine as `slice.xy` does, then `param 3 1 u1`. Turn K2 up (`spin K2 5`) and `expect par3.2 4`. Take a screenshot, `custom_points.png`.
  2. Hold a key (`key w2 down`, `wait 60`), take `custom_playing.png` and release it. Run `listen`, `where` and `said custom`.
  3. `param 3 1 u2`, `expect par3.2 4`, screenshot `custom_none.png`.
  4. `lock 3 1 1 TP_E2 90` and `lock 3 1 2 TP_E2 4` (the names `param_of` accepts). Save, `reboot`, load, then `expect lock 3 1 1 TP_E2 3`, `expect lock 3 1 2 TP_E2 4` and `expect par3.2 4`.

  Read the screenshots. `custom_points.png` has cuts at 25, 75, 100 and 150 of its 200 columns and says "5 slices". `custom_none.png` says "8 slices".

- [ ] **Step 3: Older firmware.** The bank has points, and 0.20.3 must load both samples and play even cuts:

```bash
mkdir -p build/ref/old_run
{ echo 'samples build/gen/cuts_bank.bin'; sed -n '1,/^expect par3.0 7/p' tests/scenarios/slice.xy | grep -v '^#'
  echo 'param 3 1 u1'; echo 'wav old.wav'; echo 'key w2 down'; echo 'wait 60'; echo 'shot old.png'; echo 'key w2 up'; echo 'wait 400'; echo 'wavstop'; } > build/ref/old.xy
build/ref/loom_host_0203 build/ref/old.xy build/ref/old_run
```

Expected: `2 user samples`, no `FAIL`, `old.png` with even cuts, and `old.wav` not silent (check its peak in Python, don't play it).

- [ ] **Step 4: Words.** Follow the `fm1-screen-reader` skill's audit for a changed choice. Add "custom" to `app/words.tsv` if the audit reports it.

- [ ] **Step 5: The docs** (US spelling, talk to the reader in whole sentences, no bold lead-ins). In `docs/MANUAL.md`, the Slice table's `slices` row becomes: "Cuts it into 4, 8, 16 or 32 even slices. Choose custom to use the sample's own slice points. If it has none, you get 8 even slices." After the Slice section's table, add:

```markdown
To make your own slice points, open the [samples page](../samples/), connect the FM-1 and press **Edit slices** on a
sample. Click the waveform to add a point, or start from 4, 8, 16 or 32 even slices and drag the points where you want
them. Press **Play slice** to hear the selected slice, then press **Send to the FM-1**. On the slice engine, turn
**slices** to custom. The loop still follows the tempo, but a slice longer than the gap to the next step overlaps it in
poly mode and is cut off in mono mode. An LFO doesn't change the slices while custom is selected. LOOM-8 0.20.3 and
earlier ignore the points and cut evenly. If you send the samples again with an older samples page or
`loom_samples.py`, the points are lost.
```

Match the link to the manual's other links to the samples page. Change "cuts a loop, such as a break, into even slices" to "cuts a loop, such as a break, into slices". In the Samples section, say that `loom_samples.py` keeps the points of samples it reads back. Add one sentence on **Edit slices** and custom to "How samples play" on the samples page.

- [ ] **Step 6: Run everything** with the Verify command, then Task 3's build check again, and compare the final size with `build/ref/size.txt`.

- [ ] **Step 7: Commit, and report.**

```bash
git add tests docs app && git commit -m "Custom slices: the app's scenario, the manual and the samples page's help"
git worktree list | grep fm1-xy-slices
git status -sb | head -5
```

Report the final flash and RAM figures, the test results, anything skipped, and the one known exception (a leftover slices value of exactly 4). Don't push, release or install: load on the FM-1 is measured only once the user asks for an install, following the spec's Tests section (device lock, backup and save formats first).

---

## Spec coverage

| Spec section | Task |
|---|---|
| The points; In the bank | 2 (reading), 4 (writing, keeping) |
| The firmware: one function for the cuts, the choice, no accidents, playback | 2; picture in 3 |
| The samples page; `makeRoom` keeps points | 5 (panel), 4 (rules, `makeRoom`) |
| The Python tool | 4 |
| Space: measured before the page | 3 (the gate); measured again in 6 |
| Tests 1 to 7 | 1: 4, 2: 2, 3: 2, 4: 1, 2 and 6, 5: 6, 6: 4 and 5, 7: 3 and 6 |
| Load on the FM-1 | after this plan, when the user asks for an install |
| Docs | 6; format notes in 2 and 4 |
