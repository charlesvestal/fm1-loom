# Custom slices, step 1: stored with the sample, played, edited on the samples page (2026-11-30)

The user, 2026-11-30: move slice points (1) on the samples page, (2) from REX files with VelociLoops, (3) on the
FM-1 if it fits. Three steps, each with its own spec. This is step 1. Approved in discussion the same day.

| Step | What |
|---|---|
| 1 (this) | Points stored in the bank, the engine's **custom** choice, its picture, the samples page's editor |
| 2 | REX import (.rx2, .rex, .rcy) in the browser, and "Find the hits". First: the licence of VelociLoops' `src/fft8g.h`. Gated slices go back to their places with silence between |
| 3 | Editing on the FM-1, once flash is freed. The user chose: edits are the **track's**, in the project (copied from the sample's points at the first edit), never written to the bank |

Not in step 1: REX, finding hits, editing on the FM-1, any change to the project or presets format.

## The points

- A sample has no points, or 2 to 32 slices. Each slice's start is a fraction of the sample's length, a u16
  `f` = floor(65536 * position / length). The fraction is the stored form everywhere (bank, page, tool): a bank
  read back and sent again keeps it, never recomputed from samples. A change of rate keeps the points' places.
- The start in samples is floor(f * n / 65536), in 32 bits (no 64-bit multiply, see bsp docs/CPU.md):
  `(n >> 16) * f + (((n & 0xFFFF) * f) >> 16)`, unsigned. A point lands at or before the place asked for, by at
  most ceil(n / 65536) samples (7 for a sample that fills the bank: about 0.3 ms at 22 kHz).
- Slice 1 starts at 0. A slice ends where the next starts, the last at n. For 4, 8, 16 and 32 the even points
  (`f = k * 65536 / count`) give exactly the cuts the even choices make.
- Valid points: 2..32 of them, the first 0, and every slice, the last too, at least 64 samples long at the
  sample's stored rate. (`slc_bounds` lets the gate play at least 32 samples, so a shorter slice would run into
  the next.)

## In the bank

- Entry byte 35 (spare, 0 from both writers today) is the number of slices, 0 for none. The bank stays version 3.
- The starts, little-endian u16, then zeros to a multiple of 4 bytes, sit immediately before the sample's
  checkpoints: at `ck - ((2 * count + 3) & ~3)`. Starts and checkpoints are in one window. Entry bytes 16..19
  still point at the checkpoints, so nothing else in the entry changes. The data's CRC covers the starts. They
  count towards the bank's size, and the update record's mark check covers them as it does all data: when the mark
  is in a sample's starts, that sample moves on by 4 bytes.
- A wavetable never has points. A version 2 bank's byte 35 is ignored.
- A bank without points is byte for byte what it was.
- Firmware before this ignores byte 35 and the starts: it loads the bank and cuts evenly. An older samples page or
  `loom_samples.py` that reads the bank and sends it again drops the points. Backups carry the bank as it is.

## The firmware

`smp_t` gets `ncut`, 6 bits beside `le` (26 bits are plenty), so it uses **no more RAM**. The starts are found from
`ck` and `ncut`. `smp_user_scan` sets `ncut` after the entry's other checks: start offset at or past
`SMP_BANK_HDR`, in the checkpoints' window, and the points valid. Otherwise `ncut` = 0 and **the bank still loads**.

**One function for the cuts**, in `dsp/sample.c`, used by the engine and the picture:
`smp_cut(sm, custom, ns, k)` = slice k's start, and n for k = ns. Even: `k * n / ns`, as today. `slc_bounds` and
`pic_slice` both call it. If the hot path cannot call it where it lives, it is an inline function in `sample.h`.

**The choice.** `slices` becomes 4, 8, 16, 32, **custom** (`TP_E2` 0..4). `sl_count` must keep clamping the even
choices at 32 (with `SL_NCOUNT` 5 it would make 64). Values 0..3 keep their meaning, and any value above 4 (an old
lock) still means 32. LOOM-8 never selects custom by itself. Custom on a sample without points plays 8 even slices.
With points, the note wraps at the sample's own count. The picture shows that count and those cuts.

**Nothing existing may change or reach custom by accident** (every writer of `TP_E2` checked, 2026-11-30):

- *LFOs.* An LFO's depth is scaled by its target's range (`lscale`), and an LFO can push slices past 32, where it
  stays at 32. Both keep the old range, 0..3 (`tp_auto_hi`). Custom is chosen only when the **value before
  modulation** (the knob, or the step's lock) is 4. Then an LFO does not change the slices.
- *Loading a project* clamps a lane's values to the range: a leftover lock of 90 (from another engine) became 32.
  Any value above 4 still becomes 3 (32). 4 itself is custom now. A leftover value of exactly 4, in a project saved
  before this, can't be told apart: it selects custom, so 8 even slices on a sample without points. This is the one
  known exception.
- *Not affected:* mod envelopes (`menv_target_ok`) and MOD lanes (`mod_target_ok`) refuse a knob with named choices.
  No MIDI CC, in or out, sets slices, so `midicc.c` is unchanged. SCRAMBLE is a new action, not saved playback, so it
  may pick custom.

**Playback** is otherwise unchanged: gate, fades, tempo, pitch, mono and poly. Legato keeps the same offset into the
new slice. When that is past its gate's end, the note ends (as the code does now).

## The samples page

- Each sample, not wavetables, has **Edit slices** (`aria-expanded`), which opens a panel below its waveform with a
  larger one. One panel is open at a time. It uses the same colors, light and dark, and works at phone width.
- Pointer: click an empty place to add a point, drag a point to move it. Points cannot cross. They stay 64 samples
  apart at the sample's stored rate, and for a new sample at the lowest rate it could be stored at. At 32 slices, no
  more can be added, and the page says so.
- Point 1 is fixed at 0. Each other point is a focusable slider control, labeled "Slice 3 start" with its time as the
  value text. Left and right arrows move it by 1 ms, with Shift by 10 ms, and Delete removes it. **Add point** splits
  the selected slice in half, so adding a point does not need a pointer. After a removal, focus goes to the
  point before it.
- **Play** plays the selected slice in the browser, only when pressed. **Remove** removes the selected point.
  **Start from 4 / 8 / 16 / 32** replaces the points with even ones. A choice is disabled when its slices would be too
  short. **Clear** removes all points. Removing the last movable point also leaves the sample with none.
- A note in the panel says: on the FM-1, set the slice engine's **slices** to **custom**.
- The points are `cuts` on the page's items (an array of fractions, or null). A sample read from the FM-1 keeps its
  ADPCM and checkpoints byte for byte when its points change. Renaming and reordering keep the points. Replacing the
  audio clears them. When samples are made smaller to fit LOOM-8's sounds (`makeRoom`, `make_room`), points are kept,
and a sample whose slices would become too short stays at its rate. A backup's samples bring theirs. An edit counts as a change for **Send** and **Discard
  changes**. Nothing is written until **Send**. A change of quality that makes a slice too short stops **Send** with
  that sample's name and never drops points silently.

The editing rules (add, move, remove, even, valid) are pure functions in `loom_samples.js`, tested in Node. The panel
only draws them and passes on input. The installer rebuilds banks with the same file (`install_app.js`), so it must
keep points too.

## The Python tool

`sampleio.py`'s `user_bank` and `stored_of` write and read the points, so `loom_samples.py` keeps the points of
samples it reads back and keeps. Invalid points are an error that names the sample. There is no editor or new
command-line option.

## Space

0.20.3 is 597,420 B in a 597,948 B slot: 528 B free. The firmware part is built first, and its flash and RAM are
measured before the page is started. If it does not fit, stop and show the user what could be trimmed and what each
trim saves. Nothing is removed without their word.

## Tests

1. **Bank:** Python and JS make the same bytes from the same samples with points. Without points, the bytes are the
   same as before the change. Read back and sent again, points and ADPCM are identical. Cover odd counts (the padding),
   2 and 32 slices, starts and checkpoints moved together at a window's end, ADPCM crossing windows, the update
   record's mark in the starts, a version 2 bank, the factory set, wavetables, a backup, and the installer's rebuild.
2. **Bad points** (count 1 or 33, first not 0, out of order, too close, table before the data or in another window):
   the firmware ignores the points and the bank loads with every sample.
3. **Engine:** uneven slices start and end at the right samples, including in a sample longer than 65,536 samples;
   note wrap below and above the root; gate; legato into a shorter slice; custom without points is the same as 8.
   Even points through custom match each even choice sample for sample.
4. **Nothing else moved:** save the `dsp_hash` reference from `origin/main` before the change, with cases added for
   an LFO on slices (deep and shallow, each even choice) and a lock of 127, then compare. A scenario loads a project
   with a leftover lock of 90 and finds 3.
5. **Older firmware:** the 0.20.3 simulator loads a bank with points and plays even cuts.
6. **Page:** the editing functions in Node. In the browser: mouse and touch input, every action from the keyboard,
   focus, light and dark, phone width, and the accessibility check (fm1-reader `tools/a11y/check.mjs`).
7. **Screen:** simulator screenshots of custom with points and without. "custom" in `words.tsv` if needed, then the
   screen-reader words audit. The whole of `tests/run_tests.sh`.

Audio tests run in the simulator and compare samples: nothing plays through the computer's speakers or the FM-1's.
The page's **Play** is checked with its output muted. Load on the FM-1 is measured only once the user says to install
it: USB audio at full, MASTER at 0, real notes sounding and their level checked. Before that: take the device lock,
make a backup, and compare save formats and `OBJ_*` with what the FM-1 last ran.

## Docs

MANUAL.md's Slice and Samples sections, the samples page's help, `sample.h`, `synth.h`, and
`sampleio.py`'s format notes. They say how to select custom, what it does without points, and that older firmware cuts
evenly. Use US spelling in the manual and on the page.

## Done when

The firmware fits, the tests above pass, and points drawn on the page survive a send and a read back in the simulator
and play at those places. Installing, pushing and releasing each wait for the user's word.
