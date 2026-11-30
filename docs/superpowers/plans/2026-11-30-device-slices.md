# Custom slices on the FM-1 (step 3) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers-extended-cc:subagent-driven-development, task by task. One review a task, on a cheaper model (the user's rule); the live-edit code in Task 1 gets a second one.

**Goal:** Edit a track's own slice points on the FM-1, as `docs/superpowers/specs/2026-11-30-device-slices-design.md` says. The spec decides where this plan and it differ.

**Architecture:** A track's points are one lock lane with its own track numbers. One resolver (`track, sample -> points`) feeds the engine, the picture, the page and key selection. The page is EDIT's second, in `P_SUB`'s place (the sample engine's Loop page uses it the same way).

**User decisions (already made):** edits are the track's, in the project ("A"). A played key selects its slice. A slice's key held + OCT+ / OCT- adds / removes ("yes, that's all fine"). The spec is approved ("yes"). Regular type must stay the same; large type is not a priority, but must stay usable. Nothing is installed, pushed, merged or released without the user's word. Never use techno (slot 1) or play sound without asking.

## Rules

- Work in `/Volumes/ExtFS/charlesvestal/github/fm1-parent/fm1-xy-room2`, branch `flash-room`. Don't change `base/`. Leave every other worktree alone, above all `fm1-xy-slices-hotfix`.
- `export PYTHON=/opt/homebrew/bin/python3.14 PATH=/Volumes/ExtFS/charlesvestal/github/fm1-parent/bin:$PATH`. The shell is zsh, `sed` is GNU's. Scratch files go in `build/`. Restore `firmware.json` after builds if only generated fields changed.
- Never use `git stash`, `dsp_hash.sh save` or co-author lines, and never play audio or contact the FM-1.
- Firmware: single precision, no libm, no 64-bit multiplies, small code. Interrupt and second-core code never goes in `size_fns.py`'s COLD.
- A build counts only when it exits 0 with no FAIL and a new package. A check counts only once it has been seen to fail on a wrong version.
- The project's and presets' formats, object lists and the resource region don't change.

## The lane loops

Numbers are lines at 64610df. "Skips" means it can't match such a lane today, as its `trk` is past every track and MOD lane. Each is still tested.

| Where | With a `LANE_CUTS` lane |
|---|---|
| `project.c` `patterns_clamp` (622) | **Handle it first**: keep it if some sample could use it, else free it; free a track's second one. After that the general `trk >= NALLTRK` rule frees what it doesn't know. No value is clamped |
| `project.c` `project_load` (1174, 1182, 1198: migrations) | Must not touch it. Check that 1174's track (`LANE_MOD` or the lane's own) can't index `proj.trk` past its end |
| `pattern.c` `patterns_init` (42) | Frees all: a new project has none |
| `pattern.c` `lane_alloc` (121), `lane_count` (149) | Counts as used |
| `pattern.c` `lane_find` (107) | Found only by its own `trk`, `pat` and `param` |
| `pattern.c` `mod_lanes`, `mod_lane_find` (62, 69) | Skip (`lane_is_mod` is bounded): test it |
| `pattern.c` `step_has_lock`, `step_tune`, `step_tune_own`, `step_vel`, `step_hit`, `lane_pool_free`, `step_clear_locks`, `pattern_clear_locks` (159 to 257) | Skip |
| `seq.c` `lane_masks_make`, `lane_next` (1017, 1026) | Never in a mask (`trk < NSEQT`) |
| `seq.c` `locks_tick`, `locks_release`, `mod_under`, `mod_read`, `mod_hands`, `kit_rec_fresh`, `seq_init` (1323 to 3762) | Never played or applied, and no runtime of its own. A lane slot reused from or for a lock must not leave the old runtime's value in effect |
| `ui.c` `lanes_get`, `lanes_set`, `act_clear_notes`, `act_paste_pat`, `paste_steps`, `act_rotate`, `act_copy_empty`, `act_clear_bar`, `act_double` (504 to 3910) | Skip: pattern and step actions never change points |
| `pages.c` `hits_gc` (1838) | Skips (its `param` is not a hit's) |
| `host.c` `steps_print`, the clamp command (416, 2081) | Prints nothing for it, changes nothing |

`act_paste_sound` is the one action found that copies a whole track's sound. It takes the points too, and its undo brings back both. Look once more for others (SAVE's lists, HOME's actions, the MOD track, the export and backup code).

`tests/host/lane_loops_test.py` finds every `NLANE` loop in `app/` with its function, and fails if it isn't in its reviewed list (function and count). Show it failing with a loop added.

## Files

| File | What |
|---|---|
| `app/seq/pattern.h`, `pattern.c` | `LANE_CUTS`, `LANE_CUT`, `lane_is_cuts()`, reading, writing and freeing a track's lane |
| `app/dsp/sample.h`, `sample.c` | The rules on a list of points (valid, add, move, remove, even), the sample's check, and `smp_cut_at` / `sl_slices` with the points given by the caller |
| `app/dsp/synth.c`, `synth.h`, `app/engine.c`, `engine.h` | The resolver, each track's reference, the voices |
| `app/project.c` | Loading |
| `app/ui.c`, `app/pages.c` | Undo (`U_CUTS`), Paste Sound, then the page, its controls, list, help and picture |
| `app/host.c`, `tests/` | Commands (`cuts T ...`, `expect cuts ...`), unit tests, the loop check, scenarios |
| `docs/MANUAL.md`, `app/web/samples/index.html` (help), `words.tsv` if the audit asks | Docs |

---

### Task 1: Points, saving, playback and undo

**Goal:** A track's points can be set, saved, loaded, undone and played, through host commands only, with each piece measured.

**Interfaces (names may change if the code has better ones; report it):**

```c
/* pattern.h */
#define LANE_CUTS 0x60u                  /* + the track: its own slice points (val: count, the sample's check, then
                                          * starts 2..32 as u16) */
#define LANE_CUT 0xFFFCu                 /* their param */
static inline int lane_is_cuts(const lane_t *l) { return l->trk >= LANE_CUTS && l->trk < LANE_CUTS + NTRK && l->param == LANE_CUT && !l->pat; }

/* sample.h: fractions of 65536, f[0] = 0 */
typedef struct { uint8_t n; uint16_t f[SMP_NCUT]; } cuts_t;      /* 66 B: the main loop's stack only */
int cuts_valid(const cuts_t *c, uint32_t len);                   /* step 1's rules */
int cuts_add(cuts_t *c, int k, uint32_t len);                    /* slice k split in half: 1, or 0 (c unchanged) */
int cuts_move(cuts_t *c, int k, int d, uint32_t len);            /* as moveCut; the fraction moved by d */
int cuts_remove(cuts_t *c, int k);
int cuts_even(cuts_t *c, int n, uint32_t len);
uint8_t smp_check(const smp_t *s);                               /* name, length, rate, root, bars */

/* engine.h: the points in effect on a track with this sample at custom */
int engine_cuts_get(int trk, const smp_t *s, cuts_t *c);         /* 0 even, 1 the sample's, 2 the track's */
int engine_cuts_set(int trk, const smp_t *s, const cuts_t *c);   /* c 0: the track's gone; -1 no lane */
```

`smp_cut_at` and `sl_slices` stay the only place that turns points into samples and counts. The voice carries which points it plays (the track's or the sample's), chosen at `slc_prep`, so one `slc_bounds` can't mix two sets.

**Acceptance criteria:**
- [ ] The spec's "points a track plays", "Storage", "Changes while it plays" and "Undo" hold, each with a test seen to fail on a wrong version
- [ ] A written argument that neither core can read half of an edit (the code and felucca-bsp's docs cited), and a stress test that edits while another thread renders. It is run under ThreadSanitizer if it works here, and the report says which of its findings are on purpose
- [ ] Editing under a sounding slice: finite, inside the sample, no jump over the limits the slice tests use, and the voice ends
- [ ] Save, restart and load in the simulator (other values put in RAM first); backup and restore; damaged, duplicate and unknown lanes; 96 lanes used; the 0.20.3 simulator (`../fm1-xy-slices/build/ref/loom_host_0203`, copied to `build/ref/` first) frees the lane and plays 8 even slices (it has no custom slices)
- [ ] Every row of the loop table tested, and `lane_loops_test.py` in `run_tests.sh`
- [ ] Paste Sound copies the points and its undo restores both. `U_CUTS` covers each edit, with a run of moves as one step, in the undo's existing union (its size unchanged)
- [ ] `dsp_hash`: 1,555 cases all the same, the reference's SHA unchanged. All of `run_tests.sh` passes
- [ ] The flash, static RAM and worst-case stack (main, interrupt and second core) are measured against 9cd658e

**Gate: USER-ORDERED, NON-SKIPPABLE.** If this task takes more than **2.5 KB of flash** or **100 B of static RAM**, or the page's estimate takes the total past **6 KB** (raised to **7.5 KB** by the user after Task 1), stop and show the user the options before Task 2. Remove or shrink no feature, check or test to pass it.

**Outcome (2026-11-30, 32b2998):** 2,728 B of flash with the editing code linked in, 40 B of static RAM. The user accepted the 168 B over ("Yes"). The limit for everything is still 7,680 B (an image of 589,516 B), so about 4,950 B is left for Task 2. What sounds is never changed by an edit (the spec's "Changes while it plays"). For Task 2: the picture may tint the wrong slice after an edit, as `synth_slice_now` gives the number it started with.

**Verify:** `sh tests/run_tests.sh`, then `rm -f app/build/loom.fwsc; ./build.sh` → no FAIL, `ok dsp-hash`, at most 584,396 B (581,836 + 2,560) and SRAM at least 2,124 B free.

---

### Task 2: The Slices page

**Goal:** Everything in the spec's "The page", with Task 1's functions doing all the work on points.

**Acceptance criteria:**
- [ ] Each row of the spec's control table, each bullet under it and each message has a scenario that checks the saved points, not only the screen
- [ ] Keys: select on press only for the panel's keys; the last one pressed wins; every held key ends after OCT, a page, track or engine change, or an undo. OCT without a key held, on every other page and in step record, is as before
- [ ] The page follows the SLICES knob, never a lock or LFO. Leaving it lands on Engine, and `SELECT`'s dots and pages agree
- [ ] The picture, the resolver and the engine agree at every zoom: the same cuts, the same selected slice. Nothing is drawn outside the band, and no cut is skipped by rounding
- [ ] Nothing moves as points change. Screenshots in regular and large type and in all themes, looked at. The layout sweeps have 0 findings with `expect large 1`. Regular type is identical to 9cd658e on every screen without anything new
- [ ] The screen reader says what the spec says, not again as the picture moves. The words audit is clean for what is new (the `fm1-screen-reader` skill)
- [ ] The help card, hints and list text say what to do, directly, and never as if settings or keys were people
- [ ] All of `run_tests.sh` passes. The total is at most 7.5 KB more than 9cd658e (589,516 B). The RAM is within the spare, and the stacks are measured. Otherwise stop, as in Task 1

**Verify:** as Task 1, at most 589,516 B.

---

### Task 3: Docs, and everything together

**Goal:** The manual and page help match what was built, and the final builds and tests pass.

**Acceptance criteria:**
- [ ] The spec's "Docs". The text talks to the reader in whole sentences in US spelling, with no bold lead-ins, and says what to hold or press before what it does. It says to add and remove slices before making a pattern, that edits are saved with the project and not with the samples or presets, and that 0.20.3 and earlier lose them when they save
- [ ] The new screenshot is made by the same script as the others
- [ ] From clean outputs: the full test suite with no FAIL and no unexpected skip, a development build, and a release-style build in a temporary worktree, removed afterwards (never tagged or published)
- [ ] A report of the final flash, RAM and stacks, everything not tested, and what to measure on the FM-1

**Verify:** `sh tests/run_tests.sh`; both builds exit 0 with no FAIL and fit the slot.

---

## Spec coverage

The page: Task 2. The points a track plays, Storage, Undo, Changes while it plays: Task 1. Space: the gates. Tests 1 to 6: Task 1 (the controls' part of 6 in Task 2); 7: Task 2; 8: every task. Docs: Task 3. On the FM-1: after this plan, when the user says so.
