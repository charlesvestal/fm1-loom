# Card samples: handoff, 2026-12-07

Nothing committed yet. The worktree fm1-xy-mcard (branch mcard) and its base/ (fm1-base, card-samples work) hold
uncommitted changes.

## Done and confirmed on the FM-1

- Read-ahead fixes in base/device/sd_ahead.h and sd.c: the stale SPI1 interrupt, "card silent" counted by capped
  steps, kept slots. Tests in base/tests/sd_stream_test.c. Read-ahead stays off in LOOM-8's card build (no gain
  measured).
- Slice starts grow back and never go under 40 ms (cstore.c cse_tick). Playback without knob changes: 0 dry
  frames, confirmed by ear.
- UI: the sample knob rests 800 ms; "loading" while a sample loads; missing factory files left off the knob; no
  "own speed".
- Diagnostics: tools/card_stat.py stat / dry / check (SB_CDRY, SB_CCHECK under FM1B_SD_CHECK).

## Tried, switched off (CS_BG 0 in base/lib/cards/cards.h)

The background take: cse_load split into cl_begin / cl_step (cstore.c), clib_take_bg + clib_tick (clib.c), factory
rows loaded in the background (lcard.c), slice starts written during play. On the FM-1 with the user changing the
slice and kit samples while playing:

- A screen frame (ui_frame, which runs the knob's take) took 516 ms. Cause not found; not the erases (kill writes
  one word). Measure the parts of clib_take_rec / cl_begin (clib_used, tab() reads, cs_open, f_stat, alloc) on the
  device before changing anything.
- The flash fills: every pick takes a new slot and the old ones stay until the project is loaded again; at 2-3
  sectors free the slice and kit starts can't be written, so those hits play silence (most of the dry frames).
  Needs a rule: a slot no track or lock uses is freed when a new one is taken.
- Kit hits partway into a fresh sample (kit start knob) play dry until its slice starts are written.

## Next

1. Reproduce in the simulator first (FM1B_HOST_LOOP_MS, FM1B_HOST_SD_OPEN_US, FM1B_HOST_SD_BLOCK_US): playback plus
   quick picks on a kit track and a slice track; assert the worst loop gap and dry frames.
2. Time each step of the take on the device.
3. Free unused slots on a take.
4. Only then put a build on the user's FM-1.
