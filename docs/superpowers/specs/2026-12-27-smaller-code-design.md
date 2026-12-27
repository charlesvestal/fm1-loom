# Smaller code and data from the same source (2026-12-27)

What is left of the image after the texts and the letters (`2026-12-26-text-packing-design.md`) is code and tables. These
steps make it 21.3 KB smaller on Standard and 26.2 KB on SD Card (43.8 KB and 48.7 KB with the packed texts and fonts),
and free 2.1 KB of SRAM. The first wave (checkpoint 7) does not need the packed texts; the second wave (checkpoint 8)
builds on both where it touches packed text offsets and preset/kit names, while the compiler passes, struct layouts,
tables and DSP helpers stand on their own. The code gives the same results: the same pixels, speech and sound to the bit.

| Step | Standard | SD Card | Where |
| --- | ---: | ---: | --- |
| Main-loop functions kept apart from their callers | 3,148 B | 3,448 B | `NOINLINE`, `tools/size_fns.py` |
| Cold functions of the sound and the sequencer inlined into each other | 1,304 B | 1,320 B | `main()`, `tools/size_fns.py` |
| KNIT: its outer loop once for mono and stereo | 800 B | 800 B | `knit_run()`, `app/dsp/synth.c` |
| LLVM's own settings | 6,660 B | 9,212 B | `llvm`, `build.sh` |
| The functions kept apart, found again under these settings | 964 B | 644 B | `NOINLINE` |
| Hot scalars first in `ui`, `seq_t`, `cfb`; UI statics folded into `ui` in `.cache_ram` | 3,100 B | 3,264 B | `app/pages.c`, `app/ui.c`, `app/seq/seq.h` |
| Link-time offset aliases for large RAM globals | 1,252 B | 1,280 B | `alias_offsets()`, `tools/size_fns.py` |
| Smaller constant tables (`d9_tanh_tab`, `ORGAN_SET`, `GROOVE_T/V`, `do_reverb`, `CARD`) | 688 B | 680 B | `d909.c`, `synth.c`, `efx.c`, `seq.c`, `gen_cards.py` |
| Canonical Huffman deltas for factory presets and kits; `PRESETS[]` gone | 1,436 B | 1,452 B | `gen_presets.py`, `gen_kits.py`, `synth.c`, `ui.c` |
| `HRC`/`FCAP`/`HFR` signed 16-bit packing, `hash_tag2`/`sp_cat2`, `ui_*`, `leds()` masks | 404 B | 272 B | `app/pages.c`, `app/ui.c` |
| Signed 16-bit BPE/name-table offsets and verified `SHARED_INLINES` | 148 B | 160 B | `names.h`, `gen_cards.py`, `size_fns.py`, `pages.c`, `ui.c` |
| Table-driven SFZ opcode dispatch | 0 B | 960 B | `app/sfz.c` |
| Cold drum hit setup helpers factored | 140 B | 132 B | `app/dsp/drumline.c` |
| Constant `pic_*` arguments dropped; `SPU_REG` one-echo row shared | 12 B | 108 B | `app/pages.c`, `app/dsp/psxrev.h`, `app/dsp/efx.c` |
| `NOINLINE` searched again across Standard, SD Card and `-O2` units; `bass303` wrappers | 1,264 B | 2,468 B | `tools/size_fns.py`, `app/dsp/bass303.c` |
| Audit hardening (`page_footer_str` `uint16_t`/`BPE_NULL`, alias type bounds, Huffman guards) | 0 B | 4 B | `pages.c`, `ui.c`, `synth.c`, `size_fns.py` |
| **All** | **21,320 B** | **26,204 B** | |

Image, free SRAM and `.cache_ram` app free with all of it:
- **Standard (`--release 0.44`):** 538,272 B (`-43,828 B` vs `main` `8abaf54`), 6,064 B free SRAM (`+2,088 B`), 1,672 B `.cache_ram` app free (`-432 B`).
- **SD Card (`--card --release 0.44`):** 622,032 B (`-48,668 B` vs `main` `8abaf54`), 5,360 B free SRAM (`+2,096 B`), 1,668 B `.cache_ram` app free (`-432 B`).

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

## Struct layout, `.cache_ram`, and `alias_offsets()`

On `pi32v2`, `[r + N]` load/store instructions are 2 bytes for small offsets, 4 bytes up to 255/510/1020, and 6+ bytes
beyond that; and LLVM does not fold constant byte offsets into `R_PI32V2_MOV_ABS32` symbol relocations, so accessing
`pats.scene` or `bp_mq` at offsets `>= 8192` emitted a 6-byte base address plus a 4-to-6-byte add every time.

- **Hot scalars first in runtime structs (`ui`, `seq_t`, `cfb`):** moving the frequently read small fields ahead of the
  large arrays shrinks hundreds of `[r + N]` accesses without touching any serialized struct (`patterns_t`, `settings_t`,
  `trk_t` and `user_preset_t` are untouched). Static UI globals that were only read from the main loop (`th`, `bd`, `lg`,
  knob-cache and meter state) fold into `ui` in `.cache_ram` (432 B of `.cache_ram`, freeing 672 B of SRAM and letting
  one base pointer reach them all). Verified on the IR call graph that `ui` is unreachable from every ISR, Core 2 job,
  `app_render` and `app_tick`.
- **`alias_offsets()` in `tools/size_fns.py`:** emits link-time LLVM `alias i8` symbols at 255-byte-clustered offsets
  `>= 8192` for large RAM globals, and rebases non-ISR/non-RAM functions that only touch a RAM global at offsets
  `>= 16` (never at 0) to their lowest offset. Never touches `.noinit*`, constants, `llvm.metadata`, or offsets at or
  beyond the global's conservative LLVM IR type size (verified 100% against `llvm-nm -S`).

## Canonical Huffman presets and kits

Factory presets (`176` across `15` engines, `80` parameters each) and factory drum kits (`10` kits after Loom) are only
read when loading a preset or kit.

- **Presets (`tools/gen_presets.py`, `app/dsp/synth.c`):** one global base (delta from 0), each engine's template
  (delta from base), and each preset (delta from its engine's template) are encoded as canonical Huffman `(gap, value)`
  streams read by a single 8-line `ps_delta()` loop (`PRESET_BITS` 2,548 B + `PS_GAP_TAB` 41 B + `PS_VAL_TAB` 124 B +
  `PRESET_ENG_N` 15 B + nibble-packed `PRESET_ROLE` 88 B = 2,816 B, vs 4,244 B before — within 15 B of the 2,533 B
  Shannon entropy of the stream). `PRESETS[]` (704 B), `PRESET_BASE`, `PRESET_TPL_*` and `PRESET_ENG_BIT` are gone;
  `preset_eng()` and `preset_role()` read `PRESET_ENG_N` and `PRESET_ROLE`. `_Static_assert`s in generated `presets.h`
  verify every enum symbol parsed from `synth.h`/`efx.h`, and `gen_presets.py` round-trip checks every preset at build time.
- **Kits (`tools/gen_kits.py`, `app/ui.c`):** share `huf_get()` with three small tables (`GKIT_M_TAB`, `GKIT_H_TAB`,
  `GKIT_V_TAB`, `GKIT_BITS` 745 B; `GKIT_AT` gone). Both generators verify bit-exact round-trip decoding on every build,
  and `synth_test.sh` compares all 176 decoded presets against the full reference table.

## Signed 16-bit immediates, compact tables, and cold-path refactoring

- **Signed 16-bit immediates:** on `pi32v2`, `r = N` takes 2 B for `[-32..255]`, 4 B for `[-32768..32767]`, and 6 B for
  `32768..65535`. Repacking `HRC`/`FCAP`/`HFR` with `S16(...)` and typing `S_*`, `names_t`, `bpe_cat*`, `sp_bi`, and
  `ask_b` offsets as signed `int16_t` (zero-extended back to `uint16_t` inside the readers) turns hundreds of 6-byte
  loads into 4-byte loads. `page_footer_str()` returns `uint16_t` with `BPE_NULL` (`0xFFFEu`) so no footer offset `>= 32768`
  can ever sign-extend negative.
- **Constant tables (0 ULP verified):** `d9_tanh_tab` drops 112 trailing `65535` saturation entries (`224 B`),
  `ORGAN_SET` stores `uint8_t` scaled by `1/20.0f` (`120 B`, exact float32 bit match), `GROOVE_T`/`GROOVE_V` fold symmetric
  halves to `[8]` (`176 B`), `do_reverb` zeros a stack `z[SUB]` (`128 B` `.bss`), `CARD` deduplicates identical page masks,
  and `SPU_REG` drops the duplicate `RV_ECHO_ONE` row (which differed from `RV_CHAOS_ECHO` only in `R_VWALL = 0`).
- **Cold code:** `app/sfz.c` replaces two chains of `strcmp` ladders with double-NUL-terminated tables (`sz_find`,
  `FL_N`/`FL_O` float field offsets, `OP_N` non-float opcodes: `-960 B` on SD Card, all 52 opcodes verified identical).
  `app/dsp/drumline.c` factors cold hit-setup helpers (`x_layer0`, `x_len`, `dl_midi_hz`, `dl_pitch_hz`, `uint8_t XFIX`);
  `app/pages.c` drops redundant constant `(x0, y0, w, h, f)` args from 15 `pic_*` helpers, adds `hash_tag2`/`sp_cat2`,
  and replaces `leds()` key loops with bitmasks.

## What stays apart, what goes together

The compiler copies a function that has one caller into it. Two large functions made one run out of registers and near
addresses, so it often costs bytes, and no simple rule finds where. `NOINLINE` was found by trying: each function apart, on
top of the ones kept before. Re-searching `NOINLINE` across Standard unity, SD Card unity (never searched before), and all
11 `o2/` cold units (jointly pruned so every entry helps both targets, excluding `protect` and `opt_pick`) saved another
1,264 B on Standard and 2,468 B on SD Card, while dropping 5 redundant `BASS303_COLD` math wrappers in `bass303.c`.
Seven verified identical cross-unit helpers (`eu_hit`, `lane_is_cuts`, `lane_is_mod`, `efx_is_char`, `tp_level_gain`,
`k127`, `slot_mode`) join `SHARED_INLINES` while keeping `.o2` and `.cold` copies strictly separated.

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
- **Alternative preset encodings modeled before choosing `(gap, value)` canonical Huffman (2,816 B total):**
  - LZ77 (`app/lz.c`) on `PRESET_DATA`: `3,297 B` (`+133 B` worse than raw).
  - Minimum spanning tree preset-to-earlier-preset inheritance: only 137 fewer diffs, eaten by ~110 B of parent indices.
  - Bitmask Huffman variants: full 20 nibbles (`1,083 B`), 10-bit head + nonzero nibbles (`999 B`), RLE-0 + EOR nibbles
    (`950 B`), packed mask bytes (`927 B`), packed 3B+head nibbles (`908 B`, larger C decoder); field-index + END
    (`1,784 B`); mod-256 value diffs (`1,935 B`); frequency-sorted field permutation (`-78 B` eaten by `80 B` table).
    Natural-order `(gap, value)` Huffman won overall with the smallest C decoder.
- **Unconditional `alias_offsets(min_off=256)`** (`-720 B` vs `-1,252 B` for `>= 8192` clusters + per-function `>= 16`)
  and `fn_min=1` (disrupted `GlobalMerge`).
- **Reordering `patterns_t`:** rejected immediately — it is raw-serialized in flash/backups.
- **Merging `cdd_block` (604 B on SD Card):** rejected because `cstream.c`'s copy is hot `-O2` streaming while `unity`'s
  is cold `-Oz`.
- **Removing `dl_tanh` (`noinline` wrapper in `efx.c`):** rejected because `fm_tanhf` is not in `NOINLINE_FM` and would
  inline into hot `dl_full`/`dl_plain`.
- **Removing C-source `__attribute__((noinline))` on `draw_env`/`draw_steps_as`/`draw_tag`/`draw_knobs`:** skipped to
  preserve main stack depth.
- **`GT_PAT` superstring packing (`-102 B` raw):** left readable in `efx.c`.

## How it was checked

The simulator does not see most of this: the settings, `alias_offsets()` and `NOINLINE` work on the FM-1's code alone.
So an FM-1 had the full run, everything together with the packed texts, against `main` (`8abaf54`):

- **CPU:** in eight songs, light to very dense, **+0.26 points on average and +0.69 at most** (83.52 % at the densest,
  `main` 82.83 %; `techno` -0.10 % faster than `main`). In a sweep of 13 engines, **+0.26 more on average, +0.84 at most**
  (`tartan` -0.41 %, `cane` -0.11 %, `rayon` -0.04 % faster than `main`). That is faster than checkpoint 7 (+0.40 % songs,
  +0.6 % sweep).
- **The worst single block** (2.9 ms) passed outright on the first run: **+1.4 points at most** across all eight songs
  (`stress` 110.9 % vs `main` 110.5 %, `stress_new` 111.4 % vs 111.1 %, `stress_lace` -0.7 %, `weave_demo` -1.3 %,
  `weave_live` -0.8 %).
- No dropout, guard trip, voice steal delta, audio glitch, or crash. Six live FM-1 screens the same to the pixel
  (`arrange`, `list_engine`, `help_card`, `env_curve`, `filter_curve`, `large_type`), every page and list opened.
- **Stacks:** the main one's deepest use is **120 B less** than `main`'s (`9,812 B` unused vs `9,692 B`), interrupts'
  36 B more (`5,660 B` unused), Core 2's 12 B more (`2,064 B` unused).
- **Bluetooth** (the final `--release 0.44` build; `--dev` has none): `BT: starting (own stack)`, advertises `FM-1 01A1`,
  computer connects for MIDI (`MIDI on x2`), scans BLE MIDI and Classic audio (`heard 24`, lists `LG SH2(DB)`),
  `cache ram ways 6 st 1 free 0x688 bad 0`, zero late audio blocks, zero crashes. **Not tried: sound to headphones,
  pairing.**

In the simulator and host suites:
- `tests/host/dsp_hash.sh`: 1,603 cases of all engines, filters and effects, the same to the bit.
- `tests/host/synth_test.sh`: all synth and preset-table tests pass.
- `tests/host/slew_test.sh`: 0 controls over their click limit.
- `tests/host/sfz_test.sh` & `sfz_js_test.mjs`: `sfz: ok` (all 52 opcodes matched).
- `base/tests/boot_pack_test.sh`: passed.
- `compare_trees.sh` against `main` (`8abaf54`): 455 screens identical (`res/jacquard_missing.png` is the intentional
  resource-region font fallback from checkpoint 4; 456/456 identical vs checkpoint 7), 11,440 screen-reader lines and
  267 words identical, `.noinit` identical on both Standard and SD Card, `tests/run_tests.sh` passes, and
  `tests/card/run.sh` gives 580 ok / 4 not (exact same macOS `._` `bg.xy` test noise as `main`).

An independent review of all ten checkpoint 8 commits, the LLVM IR and both built ELFs checked `.noinit`, `.cache_ram`
ISR/Core 2 reachability, serialized structs, Huffman decoding, signed `int16_t` BPE offsets, `HRC`/`FCAP`/`HFR`, `sfz.c`,
DSP table exactness (0 ULP), and `SHARED_INLINES`/`NOINLINE`. It found one latent cliff (`page_footer_str()` returning
signed `int` with `-1` sentinel, which would drop any footer string at offset `>= 32768`, 867 B away) plus IR parser
hardening in `alias_offsets()` and bounds guards in `kit_factory()`/`preset_role()`/`huf_get()`. Those cold-code fixes
went in right after the FM-1 deep CPU run (0 B change to Standard, -4 B on SD Card, zero change to `.ram_text` or any
hot `-O2` DSP function), followed by the release build, full `compare_trees.sh --quick` (456/456 identical vs checkpoint
7), `dsp_hash.sh`, `synth_test.sh`, `boot_pack_test.sh`, and the release Bluetooth scan on the FM-1 above.
