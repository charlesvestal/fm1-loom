# Multisamples from SFZ files (card build)

A track engine, **multi** (`EG_MULTI`), plays an SFZ instrument from the card. Each note plays the region its key and
velocity fall in, at the region's root and tune, with its loop, streamed from the card as the sample engine's card
samples are. For using it, see the manual's "Instruments on the card".

## What is read (app/sfz.c)

Headers `<control>`, `<global>`, `<master>`, `<group>`, `<region>`, each scope the default of the ones under it.
Opcodes: `sample`, `default_path`, `lokey` / `hikey` / `key`, `lovel` / `hivel`, `pitch_keycenter`, `tune`, `transpose`,
`volume`, `amplitude`, `pan`, `offset`, `loop_mode` (`no_loop`, `one_shot`, `loop_continuous`, `loop_sustain`),
`loop_start` / `loop_end`, `trigger` (`attack`, `release`, `first`, `legato`), `seq_length` / `seq_position`,
`sw_last` / `sw_default`, `ampeg_*`, `amp_veltrack`, the filter (`fil_type`, `cutoff`, `resonance`, `fil_keytrack`,
`fileg_*`), the LFOs (`amplfo_*`, `fillfo_*`, `pitchlfo_*`), the `_oncc1` modulations and `set_cc` / `set_hdcc` (their
defaults). Note names (c4 = 60), `\` in paths, `//` and `/* */` comments.

Left out: `#define`, `#include`, keyswitches other than the default, crossfades, CCs other than 1.

## How it plays

- **Choosing a region**: by key and velocity, then the round robin's turn (`seq_position`, a turn per note), then
  `trigger`. A key let go starts the regions with `trigger=release` that fall on it, as notes of their own.
- **Several regions on one key** (layers sounding together): the FM-1 plays one. The converters mix them first (below).
- **Offsets**: a region's start in flash begins at its offset (fm1-base `cse_load_bg_from`).
- **Loops**: `loop_continuous` loops; `loop_sustain` loops while the key is held and plays on past the loop's end once
  it is let go.

## Where it is kept

- **The list**: the second list of fm1-base `clib.c` (`SFZ_LIST`, `SFZ_ORDER` in `/FM1/FM-1_16/`), every `.sfz` under
  `/samples`, sorted by path, any number. Made at start and when files change.
- **Instruments**: a project holds 8 (`MS_NINST`); their paths are a table on the card, `/FM1/FM-1_16/INST/CUR`, saved
  with the project as `INST/PROJ1..3`. Each instrument's regions are in `INST/R1..R8` (256 bytes each).
- **Regions in flash**: 48 at once (`MS_NREG`), for all instruments, each a lean card number (fm1-base `card_lean`):
  its start in flash only, from its offset. A looped region whose whole sample fits in 4 sectors is kept whole, so its
  loop plays from flash (`MS_LOOP_WHOLE`). The instruments in use share the regions evenly (`ms_balance`); the card
  samples the project uses come first (`cse_samples_need`), and the regions get at least 8 sectors. A region with no
  room clears a region no instrument uses, then the unused samples' copies and slice starts (`cse_make_room`).
- **Ring buffers**: a note streaming from the card takes a ring from the effects' pool (5 blocks); a note on a sample
  kept whole in flash takes none. With the effects holding most of the pool, the notes past the rings are cut (the
  Voices page's "rings").

## The converters

- **The card samples page** (Instruments): an SFZ folder or an SF2 file (its presets chosen). Written flat:
  `app/web/card_samples/instrument.js`, with `sfz.js` and `sf2.js` reading.
- **On the computer**: `tools/sfz_pack.py [--mono] [--trim-start] SRC DST` and `tools/sf2_pack.mjs FILE --melodic
  --mono DST`.

Both mix the layers that sound together on one key into one sample: each layer at its level, from its offset, and
resampled by its tuning's difference from the loudest layer's (the region plays at that one's), so each still sounds
at its own pitch. A SoundFont's detuned, panned pair of one sample becomes one region at the pair's middle tuning.
Velocity layers that play the same sample become one region. `--mono` folds stereo to mono (a mono note reads half
the card a stereo one does); `--trim-start` skips silence before a note's first sound. Samples are packed (fm1-base
`cdd.h`); files already packed are copied as they are.

## Tests

`sh tests/host/sfz_test.sh` (the reader, fed in blocks of 1 byte up); `tests/host/sfz_js_test.mjs` (the page's reader
against the FM-1's) and `tests/host/sf2_test.mjs`; `tests/card/multi.xy` with `check_multi.py` (layers, a release
region, each note's pitch, saved and loaded again) and `multi2.xy` with `check_multi2.py` (round robins, offsets,
release regions, velocity layers, sharing between instruments, 154 instruments in the list, a sustain loop).

## Open

- Layers on one key played together on the FM-1 (now: the converters mix them).
- More card notes beside a project with many effects (now: five held notes once the effects hold 43 of the pool's 68
  blocks; 3-block rings ran dry, 2026-12-10).
