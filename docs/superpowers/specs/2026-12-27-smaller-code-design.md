# Smaller code from the same source (2026-12-27)

What is left of the image after the texts and the letters (`2026-12-26-text-packing-design.md`) is code. These steps make
it 13 KB smaller on Standard and 15 KB on SD Card, and free 1.4 KB of RAM. They do not need the packed texts, nor the
packed texts them. The code gives the same results: only how the compiler writes it differs, but for one function of
the sound (KNIT, below).

| Step | Standard | SD Card | Where |
| --- | ---: | ---: | --- |
| Main-loop functions kept apart from their callers | 3,148 B | 3,448 B | `NOINLINE`, `tools/size_fns.py` |
| Cold functions of the sound and the sequencer inlined into each other | 1,304 B | 1,320 B | `main()`, `tools/size_fns.py` |
| KNIT: its outer loop once for mono and stereo | 800 B | 800 B | `knit_run()`, `app/dsp/synth.c` |
| LLVM's own settings | 6,660 B | 9,212 B | `llvm`, `build.sh` |
| The functions kept apart, found again under these settings | 964 B | 644 B | `NOINLINE` |
| **All** | **12,876 B** | **15,424 B** | |

Image and free SRAM with all of it: 546,716 B and 5,392 B (Standard), 632,812 B and 4,648 B (SD Card).

## LLVM's settings

LLVM has some 1,900 numbers and switches of its own (`clang -mllvm --help-hidden`). Their defaults fit large processors.
Each was tried alone on the finished code, the good ones then together, one added or changed at a time. `build.sh` has
two lists:

- **For every unit, the sound's too:** six beside the machine outliner, which was there, that cost the sound next to
  nothing. As a first guess, every function's instructions were counted, ten times for each loop round them: from 2.7 %
  fewer (`fx.c`) to 0.04 % more (`synth.c`) in a file; digisophie's voice 1.6 % more. Of 495 fast functions 33 have a
  longer loop or more code in loops, such as the reverb's (56 instructions, now 61). The guess is blind to jumps, so an
  FM-1 had the last word (below).
- **For the unity build alone:** eleven that stop the compiler from making loops and
  branches twice so that they run faster. That is the pages, the stores and the drivers, but also the sound's way out
  (`out_conv`, `copyf`) and the Bluetooth encoder, whose loops are 1 to 14 instructions longer.

`fm1-base` needs no change: its `FM1B_OPEN_CFLAGS` and `FM1B_OPEN_UNITY_CFLAGS` take them.

**When the toolchain changes:** a setting that is gone stops the build with `Unknown command line argument`. Take it out of
the list; nothing depends on it. The sizes may move, the results do not.

Left out, though they save more:

| Setting | Saves | Why not |
| --- | ---: | --- |
| `global-merge-on-external` for the unity build | 0.35 KB | it reorders `.noinit`, where `fm1_crash` and others must stay in place across a reset or an update (`base/device/app_packed.ld`) |
| `sink-common-insts` for the sound | 4.6 KB | 3.6 points of CPU on an FM-1: what a loop's cases end with is merged, for a jump each sample |
| `disable-machine-licm` for the sound | 1.0 KB | what a loop needs once is made again each time |
| `disable-block-placement` for the sound | 0.6 KB | more jumps in the loops |
| Lower unroll limits for the sound | 4 to 7 KB | the unrolled loops are there for speed |
| `rotation-max-header-size=2` (4 is used) | 0.9 KB | the Bluetooth encoder's bit allocation half as long again |
| Ten more for the unity build | 1 KB in all | 0 to 260 B each: a longer list for little |

## What stays apart, what goes together

The compiler copies a function that has one caller into it. Two large functions made one run out of registers and near
addresses, so it often costs bytes, and no simple rule finds where. `NOINLINE` was found by trying: each function apart, on
top of the ones kept before. A name in it that is gone does no harm.

In the units of the sound and the sequencer it was the other way round: all their cold functions were kept apart, so that
none takes its caller's place in a fast loop. Only those that fast code calls need that. The others may now go into each
other.

## KNIT

`knit_loop()` was made twice, for mono and for stereo. The loops over the samples are functions of their own already, for
either; around them were two copies of the same code, run once a block. It is one now, and the first voice's loop is
two functions (`knit_osc_set_m`, `knit_osc_set_s`), as the others' were. `tests/host/dsp_hash.sh`: 1,603 cases, the same
to the bit.

## Tried, not worth it

- **Whole-program optimization** (ThinLTO): 3.2 KB of code alone, 1.5 to 2 KB on top of the settings. It needs a change
  in `fm1-base`, and gives all units one list of settings at the link, the sound's too.
- **Variables and constants side by side, functions that differ in a constant merged** (LLVM's global merging): 0.5 KB at
  most, 0.35 of it by the setting left out above.
- **`alwaysinline` for small functions with few callers:** 0.15 KB.
- **`--icf=all`** in place of `safe`: 0.2 KB.
- **Rarely used code packed, unpacked to RAM to run:** code packs badly in small pieces, to 80 % (4 KB each). 60 KB
  of it would free 12 KB, less the loader, for 4 KB of RAM and a new part in the linker script.

## How it was checked

The simulator does not see most of this: the settings and `size_fns.py` work on the FM-1's code alone. So an FM-1 had the
full run, everything together with the packed texts, against `main` (`8abaf54`):

- **CPU:** in eight songs, light to very dense, 0.4 points more on average and 0.9 at most (83.6 % at the densest, `main` 82.8);
  in a sweep of 13 engines 0.6 more on average, 1.1 at most (LACE). 0.3 of the songs' 0.4 were there with the packed texts
  alone. The same code moves by up to a point when it lands elsewhere in the flash's cache.
- **The worst single block** (2.9 ms) of the densest song was 3.1 points over `main`'s in that run, past the test's limit of
  3.0. It differs by up to 3.6 between runs of the same firmware, so the three densest songs were played five times on
  each: 2.2 more on average in that song (112.0 %, `main` 109.8), 0.7 less and 0.9 more in the others.
- No dropout, guard trip or crash. Six screens the same to the pixel, every page and list opened.
- **Stacks:** the main one's deepest use is 80 B less than `main`'s, the interrupts' 40 B more (5,656 B are never used).
- **Bluetooth** (a release build; the one for the run above has none): it hears the devices near it (31 in its scan, `main`
  39 half an hour before), lists headphones and speakers, and a computer connects to it for MIDI. **Not tried: sound to
  headphones, pairing.**

In the simulator: the sound the same to the bit in 1,603 cases, 455 screens and the screen reader's 11,440 lines the
same, `tests/run_tests.sh` passes. `tests/card/run.sh`: 580 checks pass; 4 of `bg.xy`'s fail here on `main` too, with the
same numbers (macOS adds files of its own to the test's card). An earlier list of settings, longer than the one used, also
ran in the simulator: Apple's compiler takes the same settings, and all 207 scenarios passed.

A review of the code and the built images found the setting that moved `.noinit`. The sizes and the FM-1's numbers here
are from after it was taken out.
