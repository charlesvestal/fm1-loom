# MIDI clock in: a phase-locked loop (design, for review)

2026-12-18. Not built. This proposes timing LOOM-8's steps from a smoothed copy of the incoming clock instead of from
each tick's arrival. It follows the feedback that compared LOOM-8 with SHRUB's clock handling.

## What the FM-1 does today

- Every 0xF8 that comes in over USB or the jack is time-stamped, then played a block later at the same place in the
  block, on a 32-frame grid (0.73 ms). This is `app/miditime.h`.
- `ext_ticks` (`app/seq/seq.c`) counts ticks. A track's step fires on the tick that completes it: ticks 1, 7, 13, …
  after Start for sixteenths. The step plays where that tick landed, later by its own offset but never earlier.
- `ext_tempo` estimates the tempo for the delay, the LFOs and the screen. It is not used to time steps.
- On external clock, rendering a block ahead (`la_ok` in `app/engine.c`) is off, because the next step's time is not
  known in advance.

## Measured on the FM-1

SD build, USB, 120 BPM, a hat on every step, recorded over USB with sox. The script is
`scratchpad clk/clk.py`; the runs are in the same folder.

| Clock | Step timing (std) | Spread (peak to peak) |
|---|---|---|
| FM-1's own | 0.016 ms | 0.09 ms |
| Mac, steady (sent to within 0.01 ms) | 0.30 ms | 1.9 ms |
| Mac, ±1.5 ms jitter | 0.96 ms | 6.0 ms |

- Steps follow each tick's timing one to one. Against the sent ticks the correlation is 0.94 and the gain 1.00. A tick
  sent 4 ms late made its step 4 ms late.
- Even a perfect sender leaves about 2 ms of spread. That comes from USB delivery and the 32-frame grid.
- Fixed on branch `clock-start` (`1f11f414`): a Start with no clock running before it played steps 1 and 2 on the
  FM-1's own timer, about 23 ms early.

## Proposal

Run a virtual tick clock and time steps from it. Ticks that come in only correct it.

**State:** `P` is the period of one tick in samples (Q8), and `phi` is the time of the next virtual tick.

**On each tick in** (at its time `a` in the render's timeline, which miditime already gives):

1. Prediction error: `e = a - phi`.
2. If `|e|` is more than half a tick, re-lock: `phi = a + P` and clear the period history. This covers a new clock, a
   jump, or a tempo change larger than the loop follows.
3. Otherwise nudge the phase by a fraction of the error: `phi += P + kp * e`.
4. Period: the mean of the last `N` intervals between ticks. The 3 % rule `ext_tempo` already uses still applies: an
   interval more than 3 % off starts a new average, so a tempo change is followed within a beat.

**Steps:** the sequencer's own timer (`to_next`) runs again on external clock, at the rate set by `P`. A step fires at
its virtual tick, `phi`, not at an arrival. Ticks still count position, as a guard: if the virtual clock gets more than
half a step ahead of or behind the ticks, it re-locks to them. That keeps bar and song positions exact.

**What this allows:**

- Steps play at exact sample positions, not on the 32-frame grid.
- A step's own negative offset (groove, early nudges) can play early, because the next tick's time is known before it
  arrives.
- Rendering a block ahead (`la_ok`) can stay on with external clock.
- A fixed **SYNC OFFSET** (ms, ±) becomes possible: the virtual clock is shifted by it. This replaces the manual's
  "send the clock 75 ms early" for Bluetooth.

## Choosing the loop's constants

I modelled the loop against arrivals calibrated to the measurements above (`scratchpad clk/pllsim.py`). The model's
"today" matches the FM-1: 0.37 ms std for a steady clock (measured 0.30), 0.92 for ±1.5 ms jitter (measured 0.96).

| Arrivals | Today | kp 1/4, N 24 | **kp 1/8, N 24** | kp 1/16, N 96 |
|---|---|---|---|---|
| USB, steady sender | 0.37 / 1.6 | 0.13 / 0.7 | **0.10 / 0.5** | 0.06 / 0.4 |
| USB, ±1.5 ms sender | 0.92 / 4.0 | 0.40 / 2.2 | **0.33 / 1.8** | 0.21 / 1.3 |
| Bluetooth (7.5 ms events) | 2.05 / 5.7 | 0.65 / 2.7 | **0.46 / 2.3** | 0.25 / 1.7 |
| Tempo 120 → 140: worst step | 0 | 6.3 ms | **7.9 ms** | 7.6 ms |
| Tempo 120 → 140: within 1 ms after | at once | 0.5 s | **0.5 s** | 2.1 s |

Each jitter cell is std / peak to peak, in ms.

I recommend **kp = 1/8, N = 24** (one beat), SHRUB's averaging length. It is three to four times steadier than today
on USB and Bluetooth and settles in half a second. The slower loop (1/16, 96) is steadier still but takes two seconds
to settle after a tempo change.

The cost is that a sudden tempo change puts the first few steps up to about 8 ms off for half a second. Today a
change is followed at once. A slow tempo ramp from DAW automation is followed with about 1 ms of lag.

## Code changes (estimate)

- **`seq.c`:**
  - `ext_ticks` feeds the loop rather than arming `to_next`.
  - The ext branches go:
    - `tracks_go`, `rec_go` and `do_start` (`to_next = NEVER` on ext);
    - `grid_index` and `loop_release` (ext stepping on ticks);
    - `arp_line` (the tick-based "left").

    All of them then use the timer path that the internal clock already uses.
  - `seq_tempo` returns the loop's tempo.

  About 80 lines. Mostly code is removed, because ext mode reuses the internal path.
- **`engine.c`:** `la_ok` on with external clock. MIDI clock in also needs the tick's sample position inside the
  render (`midi_due` has it).
- **Settings:** SYNC OFFSET under Settings > MIDI. This one needs your yes. It is a new knob.
- **RAM:** about 120 B for a 24-entry interval ring (u32). The SD build has 696 B above its 600 B spare. A running sum
  with an exponential average would need 8 B instead, with a slightly slower response.

## Tests

- `seq_test`:
  - arrivals as in `pllsim.py` (USB and Bluetooth), with steps within the modelled bounds;
  - the tempo jump settling within 0.6 s;
  - Start, Continue with SPP, a clock stopping (back to its own time after 0.5 s), and two ports;
  - positions after 10 minutes the same as the ticks counted.
- **On the FM-1:** the same three runs with `clk.py`, plus a 120 → 140 jump and a Bluetooth clock. Silent, as
  before: MASTER 0, USB AUDIO full, a spare project.

## Open questions for you

1. Is kp 1/8, N 24 the right trade, or do you want the steadier, slower loop?
2. Should there be a SYNC OFFSET setting, and should it default to 0 ms on USB and +75 ms on Bluetooth?
3. Should the loop be on for every clock, or a CLOCK option ("tight" / "follow")? I'd make it the only behaviour:
   simple over complete.
