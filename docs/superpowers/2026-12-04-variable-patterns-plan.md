# Variable-length patterns (up to 256 steps): plan

Branch `var-patterns` off main d0f9f79, worktree `fm1-xy-varpat`. Patterns of any length up to 256 steps, their
steps from a shared pool of 64-step pages. No chaining.

## Measured (2026-12-04, a build of d0f9f79)

- Flash: image 594,764 B of the 597,948 B slot, so 3,184 B free.
- SRAM: 1,992 B free with 1,984 kept spare, so 8 B to spend.
- `pats` 71,620 B: 80 patterns of 776 B (62,080; the steps alone 61,440), 96 lanes of 70 B (6,720), weave 1,568,
  scenes 832, song 132, hits 240.
- Code that touches steps: `st[]` 98 uses in app/ (ui 41, host 24, pages 20, seq 17, pattern 12) plus 59 in
  seq_test; `NSTEP` 113 in app/; lane `val[]` 119 in app/.
- The undo keeps a whole pattern plus 13 lanes in cache RAM. KEEP AS PATTERN builds its pattern in the screen
  canvas.
- No page parses patterns: the export, backup and emulator pages all run the wasm. Rebuilding them is enough.
- Main's project format is 36, so the new one is 37.

## Design

1. **Store.** `page_t page[80]` (64 steps, 768 B each) and 80 pattern headers. A header keeps today's settings,
   `len` as steps − 1 (1..256 fits in a byte), and `pg[4]`, the page holding each quarter (0xFF means none). The
   headers grow 320 B (4 B each), but only 8 B are free. Pick one way to get the room:
   - (a) 79 pages instead of 80 frees 768 B. A project that uses all 80 patterns could then not load.
   - (b) Take 320 B from the kept spare (1,984 → 1,664 B).
   - (c) Find 320 B in step 1 and ask again if I can't.

   Decided (the user, 2026-12-04): (b), 320 B from the kept spare (1,984 → 1,664 B). Finding the room elsewhere
   is for another session.
   Replace recording's written-steps mask (`seq.rec_written`, 64 bits a track) wraps at 64 steps: no RAM.
2. **Accessors.** `pat_st(P, t, p, i)` reads a step. A missing page reads as a shared empty step.
   `pat_st_w(...)` writes a step, taking a page on its first write, and returns NULL when the pool is full (the
   screen says "NO ROOM"). Every `st[]` use moves to one of these. The interrupt reads only bytes (`pg[]`, `len`),
   so a page is cleared before its number goes into `pg[]`.
   Jumps reach every beat up to 256 steps: values 22..69 mean steps 65, 69 … 253 (`JUMP_LAST` 69). Old values keep
   their meaning. The knob turns through every beat the pattern has, then the moves, with the knob's acceleration
   (the user, 2026-12-04).
3. **When pages are freed.** CLEAR frees a pattern's pages. Pages past a pattern's length are kept, so turning
   LENGTH back brings their notes back, as it does now. When the pool is empty, a new page is taken from those
   kept pages.
4. **Lanes.** A lane covers one page of a pattern. The page number (0..3) goes in the high bits of `used`, so it
   costs no RAM. `lane_find` and `lane_alloc` take the page, and the step functions find it from the step.
   NLANE stays 96, so locks on long patterns use up lanes faster. MOD, cut and pool lanes stay on page 0.
5. **Undo.** A pattern edit keeps the header and the old pages: the edit copies onto a free page and the undo
   holds the old one. With no free page, that edit has no undo and the screen says so. Locks are undone as now,
   up to 13 lanes; past that, the locks stay out of the undo, as the code already allows.
6. **Format 37.** `pats` is still stored raw and lz-packed. Formats up to 36 migrate in place: pattern (t, p)'s
   64 steps move to page t·8+p (only when they are not all zero), and its header to the new layout. Lanes get page
   0. Before any device install, the format and OBJ_ list are checked against origin/main, and a backup is taken.
7. **Sequencer.** `pos` is already a byte, and `pat_loop` is clamped to 256. A note's longest length goes to 256 steps: length codes 113..160 are steps 68, 72 .. 256 (whole beats; old codes
   keep their meaning), so a note as long as the pattern covers a long one. MOD patterns go to 256 steps too, for
   consistency (their lanes are on pages like the tracks'; `modpat_t.len` steps − 1, migrated; LENGTH as the
   tracks'). Stay as they are: the WEAVE track's patterns (64 steps: their own store, no RAM), 8 patterns a track,
   96 lanes, song slots (counted in bars). Weaving two long patterns works because `weave_step` runs on the position. KEEP AS
   PATTERN writes straight into pool pages instead of the canvas.
8. **UI.**
   - LENGTH runs 1..64 a step at a time, then by whole bars to 256.
   - OCT −/+ moves through up to 16 bars. The four bar chips at the top show the current group of four (5 6 7 8),
     and SEQ with black keys 1-4 jumps within that group.
   - An auto or extend take grows past 64 steps to 256, or until the pool runs out.
   - COPY or PASTE PATTERN takes pages and says "NO ROOM" when there are none.
   - The pattern list could show the free pages ("pages: 61 free"). This is optional.
   - The manual covers all of this.

## Order (every step builds and passes `tests/run_tests.sh`; dsp_hash unchanged until step 4)

1. Accessors over today's layout, with no change in behaviour. This also measures what they cost in flash and
   finds the 320 B.
2. Page pool, format 37 and migration, still up to 64 steps. Add a test that loads format-36 projects.
3. Lanes on pages.
4. Lengths to 256: the sequencer, LENGTH, bars, takes, copy and paste, the undo, KEEP AS PATTERN. Add tests for
   256-step playback, the pool running out, and the length going down and back up.
5. The manual, then the emulator and the FM-1 on a spare slot (never slot 1).

Flash is tight (3.2 KB). If the accessors and new UI don't fit, I'll make room with `tools/size_fns.py` before
asking about anything else.
