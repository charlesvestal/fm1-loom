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

## 2026-12-07, later: reproduced and fixed in the simulator

The simulator now charges the main loop for the card and the flash (fm1-base plat_host.c: FM1B_HOST_SD_CMD_US,
FM1B_HOST_SD_SECTOR_US, FM1B_HOST_ERASE_US; `expect loop_gap`, `loop_gap_reset`; FM1B_HOST_STALL_LOG=MS prints each
stall that long, FM1B_HOST_STALL_TRACE=1 adds the call stacks, resolved with `atos`). tests/card/bg.xy runs with the
FM-1's costs (1 ms a command, 0.5 ms a sector, 40 ms an erase, a pass every 25 ms) and is part of tests/card/run.sh.

What it found, and the fixes:

- A take read the project's table once a slot, each read an open that walks /FM1/FM-1_16/TAB: ~113 sector reads,
  170 ms in the model (likely the 516 ms frame on the FM-1). Now a RAM index of the table's paths (clib.c clib_th, 128 B),
  read whole once after a table is copied in.
- The knob's first turn binary-searched the list, a file open a probe (~70 reads). Now each slot's place in the list is
  kept once known (clib_at, 64 B), set by a take.
- cl_begin opened the file and then f_stat-ed it: two walks of the folder (23 reads each in a 250-file folder). The date
  now comes from the folder entry still in FatFs's window after the open (card.c cs_open_date).
- Dry hits: a whole (blocking) load or copy ran in the moment between two slice hits when no stream sounded. Base's
  store now asks the app (app_card_soon: LOOM-8's sequencer running) and works a step at a time while it says yes.
- The flash filling: a take now empties every slot no track or lock uses (its table entry stays).

Result in the model: no dry frame, worst main-loop gap 106 ms (a packing step, then the first pick's table read), the
flash keeps its room, a new file on a slice track gets its 8 slice starts during play. The card build now has card_bg on
(tools/card_conf.py; LOOM_CS_BG=0 turns it off).

Left as it is: opening a file near the end of a big folder walks the folder (up to ~65 ms for 250 files); a packing step
while playing reopens its source each pass (~50 ms a pass in the model, what the user already heard clean).

## Next

1. Time it on the FM-1 (with the user's word to flash): picks on a slice track and a kit while playing; card_stat.py
   stat for dry frames and the worst read; the frame times. Compare with the model's numbers above.
2. Only then hand the build over for listening.

## Device timing (2026-12-07, later)

On the FM-1, myhouse.wav sliced 32 on T2, the kit on T1, playing, MASTER at 0:

- Picks on the kit's key while playing: dry 0, loop gap 30-75 ms, frames under 60 ms. Done.
- Picks on the slice track while playing: the main loop is fine (gap under 140 ms, frames under 80 ms), but every
  hit comes from the card until the new file's slice starts are written, about 9 s on the device (1.2 s in the
  simulator). Those hits run dry at their starts (2-14k frames a second). After that: dry 0.

Fixed on the way:

- csm_room_for compared cs_lead(.., 0) with the wanted lead, so the 3/4-of-a-ring cap never applied: a stereo ring
  holds 93 ms and the erase lead is 100 ms, so slice starts were never written while the sequencer ran. Now
  cs_lead(.., lead) >= 0.
- Slice starts were rewritten (grown) while playing, dropping the old ones first: no growing while cs_busy().
- Slice starts no track wants (a picked-over file) are dropped first, when no stream plays that slot.
- jobs diagnostics: cse_jobs() in SB_CSTAT, card_stat.py prints "jobs: load, starts, copies, waiting".
- Simulator: expect carddrysum (cumulative dry since cardstat_reset); bg.xy bounds the slice-pick phase at <80000.

Next: make a fresh pick's slice starts quicker on the device. The step writes one sector per pass while playing
(budget 1) and reopens the file every step; 32 slices x ~3 sectors at one a pass plus the erases is the 9 s. Ideas:
keep the file open across steps, a bigger budget when cs_lead is well ahead, write the slices the pattern hits
first (in step order) so the first bars sound.

## The 9 s fixed: the slices played written first (2026-12-07, later still)

Where the 9 s went, from the new timers (card_stat.py "starts written in"): not waiting for a turn (5 waits in 180
steps) but the work: flash 2.4 s (a 256-byte page takes ~5 ms even when stopped: felucca-bsp's flash driver, not
looked into yet), opening the file every step 1.3 s, packing 1.3 s, erases 0.5 s.

Now: the render notes each hit that finds no slice start (cse_miss, a ring), and while samples play the store writes
those slices first, at 40 ms, as a short entry placed at the top of the free flash (alloc_top), and rewrites it as new
slices are hit. The whole set waits until about a bar (2.5 s) brings no new slice, is written beside the short entry
(which stays live), and replaces it. With no room beside it while playing, the short entry stays and the rest waits for
the stop. A slot's starts for the file it held before are dropped at once (they hid that the new file had none).

On the FM-1 (T2 myhouse, a pick while playing): dropouts stop ~2 s after the pick (6k frames in all, was 50-70k over
9 s); the whole set then written in the background, dry 0.

Tried and dropped: keeping the file open between steps (saves ~1 s) made the simulator's next take fail; not found why.

Open: the flash page write speed (~5 ms a page); the file kept open.

Erases: the card build erased in one window, the sound silenced ~20 ms each (about 20 a write after a pick: gaps the
counters didn't see). Now FM1B_ERASE_SLICED=1 (app.h, card build): on the FM-1, 0 erases held the sound and 0 xruns over
a pick. card_stat.py prints "erases that silenced the sound" (plat_flash_held).

## While playing, only the starts the notes hit (2026-12-07, last)

Long file to long file at 32 slices still dropped out: three causes, each fixed.

- Sliced erases hold the main loop 45-90 ms (no stream refills): fm1-base plat_erase_gap(fn), called in the erase's
  pauses every 4 ms at most (felucca-bsp FLS_GAP_HOOK); LOOM-8 refills the card streams there (app.c card_gap_pump).
- The background packed copy writes the card while playing: a card write holds reads up, mid-note dry every step.
  Copies now only when stopped; one begun is given up when playing starts and begun again at the stop.
- The whole set's write while playing starved the streams on long files (7-18 s of dry). While playing only the short
  entry of the starts the notes hit is written (added to as new ones are hit); whole sets at the stop.

Also: the sample knob turned again before the last pick had loaded counted from the slot's old file (clib_pos now
uses the pending take's place). bg.xy's slice phase starts from the list's end (its old expectations matched that bug).

On the FM-1 (long1 / pad / float picks while playing): dry for ~2.5 s after a pick, then 0; no xruns, no held erases.
Open: the flash page write (~5 ms); an open file (kept-open csc file) breaking a take in the simulator, not explained.

## State 2026-12-08 (handoff)

- Pushed branches: fm1-loom `mcard`, fm1-base `card-samples`, felucca-bsp `card-erase-gap`. User approved merging all
  three to main (fast-forward); the pushes were refused by the push guard's hours and wait. Local, not pushed yet:
  LOOM-8 608e114 (lib.xy flaky-check fix, re-timed) + e2ac8be (base link), fm1-base 94fc46e (resource region written
  through RAM: its install failed "a flash write" since LOOM-8's backup buffer is in cache RAM; on main too).
  Push order: bsp card-erase-gap -> main; base card-samples (with 94fc46e) -> card-samples and main; loom mcard -> mcard
  and main; re-time with bin/retime_linked.py first, re-point links. Then run release.yml on main by hand, no tag.
- Verified on the user's FM-1: standard build OK (samples, resources); card build installed for the final test.
- Open: the sample engine's reverse and ping-pong play forward for card samples (smp_card_run). Plan: (1) kept-whole
  samples played from flash in any direction (small); (2) long files: a reversed packed copy on the card, made in the
  background like the lower-rate copies (or by the card samples page), reverse plays it forward, ping-pong switches
  between file and copy with starts kept at both loop ends. Not a backward-reading pump.
- Declined for now: packing kept-whole samples when the flash is short (would free ~16 of 50 sectors on a full project).
- Tried and reverted (2026-12-08): sliding tulle's window (rd jumped past what was loaded: grains found nothing, the
  voice sometimes silent). The rhythmic drops remain; they belong to the spray plan above (fetch places on request).
- Tulle scatter (2026-12-08, local commits up to the one after cfc1bed; on the user's FM-1, no crashes since the fix):
  a DD4 tulle stream is a cache of places (fm1-base `scat`, card.c scat_fill, tiles replaced by last read, tiles.use/clk);
  grains ask for their place (sw_at/sw_n, one outstanding a voice) and meanwhile start from a place already in
  (synth.c tl_cached). Open: (1) clicks: card.xy's tulle part still has one tile (448 frames) dry, not the
  choose-and-write race (fixed under one lock, still 448); look at a fallback grain's first block (SMP_WIN back?) or a
  reverse grain's range; (2) "doesn't feel granular": one fetch outstanding a voice, 31 tiles (~0.3 s stereo) of
  variety; allow 2-4 asks queued and bigger tiles/ring for tulle; (3) several notes on one file share nothing: share
  fetched sectors across a file's scat streams, and let fallbacks use other notes' places.

## Paused 2026-12-08 (afternoon)

- On the user's FM-1: the card build with the mirror (`./build.sh --card --dev`, loom-card-usb.fwsc), LOOM-8 6980871.
- Done since the tulle notes above, all local commits, nothing pushed:
  - tulle: grains stream as they play (requests list in the tiles' sector), shared across notes on one file, releases
    where frames run short, size limited by density (both builds), a let-go note's cache kept while others read it,
    fallbacks only if they end inside the sample;
  - the sample engine's reverse and ping-pong on card files, stereo (smp_card_back, base cs_play_back); a reversed
    region's end kept in flash (app_card_cuts, 64 frames later so it reaches the end); card tests card_rev, card_pp;
  - MIDI sustain pedal (CC 64), both builds (seq_pedal, seq_test "record");
  - the card build's screen no longer slowed while keys play (was 4 fps; the tick plays keys, the strips refill).
- Release planned as 0.26 when the push window opens (push order above). Notes agreed in outline: new LOOM-8 card
  (samples from the SD card, card samples page, every engine, factory sounds on the card); both builds: sustain pedal,
  SEL + PLAY stops every sound, presets page (free slots, rename), tulle density holds with long grains (a sound
  change), slice poly cut, SWITCH SCENES AT "T1 end" (#54), ALGORITHM past MOD keeps its page. Limits: a first
  reversed note right after switching may start late; long 16-bit files unpacked play forward only. Open questions to
  the user: 0.26?, card build marked beta?, the tulle and SWITCH SCENES lines.
- Not done: a pedal from the FM-1's own keys (MIDI only, as asked); a stray base/midi_out.txt (untracked, a test's).
- 2026-12-08 evening: USB audio dropouts on loads/saves fixed in the card build (bsp 7d4c772, base 9b43d0e, LOOM-8 1ee8df3): the FM-1 drops a USB packet past ~0.3 ms with interrupts off; flash windows 200 us, store + data writes windowed (updates not), card copy a sector a lock. The standard build still drops on saves (no sliced erase: no RAM). bsp's commit must be re-timed and pushed with the rest.
