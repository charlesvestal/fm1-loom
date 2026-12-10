# Multisamples from SFZ files (card build, 2026-12-08)

**Parked 2026-12-08** (branch `sfz`, fm1-base `card-sfz`; neither pushed). On the FM-1 with the user's test project:

- Dropouts when chords are played on a multi track while the song runs (the user's guess: voice stealing; not measured).
  Suspects: the card budget (7 stereo card voices, CS_CARD_BUDGET: a chord past it cuts the oldest short), and each
  region's start being one flash sector (about 70 ms of stereo), so a chord's 3 to 4 new streams all need the card at once.
- The flash cache held only 11 to 16 regions beside that project (it keeps one sample whole in 11 sectors). Notes
  outside them play the nearest region, stretched; the first try (2 regions loaded) played every note from the lowest.
- Unpacked 24-bit WAVs were packed by the FM-1 itself while playing (card writes during playback). `tools/sfz_pack.py`
  packs an instrument on the computer instead (.csp, DD4, about a fifth of the size); the tests on the FM-1 used that.
- DecentSampler packs: converted with schwung-sfz's converter plus their knobs' defaults as `set_hdccN` (a wrapper, not
  committed); each preset an .sfz.

Next, if picked up: measure the dropouts (`tools/card_stat.py dry` and `stalls` while chords play over the song), longer
region starts, and more cache room (move the pool into the unused code area).

A track engine, **multi** (`EG_MULTI`), plays an SFZ instrument from the card: each note plays the region its key and
velocity fall in, at the region's root and tune, with its loop, streamed from the card as the sample engine's card
samples are.

## Using it

- Put the `.sfz` file and its samples anywhere under `/samples`. The engine's first knob goes through every `.sfz` file
  on the card, by path; it shows the file's name while it turns and takes the one it rests on (800 ms).
- Knobs: **inst** (the instrument), **vel** (0: the note's velocity; else this one, which picks the layer), **tune**
  (+-50 cents), **mod** (as MIDI CC 1 for the file's `amplitude_oncc1`, `pitch_oncc1`, `cutoff_oncc1`).
- Picking an instrument sets the track's amp envelope from the file's `ampeg_*` (attack 0 and sustain full when the
  file says none).
- The Engine page draws the instrument's map: keys across, velocity up, a box a region (solid once loaded).

## What is read (app/sfz.c)

Headers `<control>`, `<global>`, `<master>`, `<group>`, `<region>`, each scope the default of the ones under it.
Opcodes: `sample`, `lokey` / `hikey` / `key`, `lovel` / `hivel`, `pitch_keycenter`, `tune`, `transpose`, `volume`,
`amplitude`, `loop_mode`, `loop_start` / `loop_end`, `offset` (read, not played yet), `trigger`, `seq_length` /
`seq_position`, `sw_last` / `sw_default`, `ampeg_attack` / `_decay` / `_sustain` / `_release`, `amp_veltrack` (read,
not used yet), the three `_oncc1` above, `default_path`. Note names (c4 = 60), `\` in paths, `//` and `/* */` comments.

Left out: `#define`, `#include`, release triggers, round robins after the first, other keyswitches than the default (or
the first), filters and LFOs of the file's own, crossfades.

## How it works

- **The list**: `/FM1/FM-1_16/SFZLIST`, every `.sfz` under `/samples` (up to 128), sorted by path, a 232-byte record
  each; made at boot and when files change over USB.
- **Instruments**: a project holds 8 (`MS_NINST`); a track's inst knob is one of them (1..8). Their paths are a table
  on the card, `/FM1/FM-1_16/INST/CUR`, saved with the project as `INST/PROJ1..3`.
- **Regions**: picking (or opening the project) reads the `.sfz` a block at a time (the streams pumped between blocks),
  writes its regions to `INST/R1..R8` (path and settings, 256 bytes each), and takes those that fit into the render's
  40 regions (`MS_NREG`, `synth_ms`). Each region is a card number of its own (fm1-base `card_lean`: numbers 52..91),
  loaded in the background one at a time. A note whose region is still loading falls back to the nearest loaded one.
- **Lean numbers** (fm1-base, `card_lean = N`): only their start in flash (one entry), never the whole sample, no
  copies at lower rates. A region costs one flash entry, not the 4 to 12 a sample can.
- **Too many regions**: the layer that holds velocity 100 first, whole if it fits; else spread evenly over it. A note
  with no region of its own plays the nearest.

## Limits now

- 40 regions loaded at once, for all instruments of the project; 8 instruments; 128 `.sfz` files on the card.
- The flash cache is shared with the other card samples: about 45 starts in all.
- A user preset keeps the instrument's number, not its file (it plays whatever that number is in another project).
- RAM: the card build has 1,824 B free (1,656 kept spare).

## Tests

`sh tests/host/sfz_test.sh` (the reader, fed in blocks of 1 byte up), `tests/card/multi.xy` with
`tests/card/check_multi.py` (in `tests/card/run.sh`: an instrument with two layers and a release region, each note's
pitch checked, saved and loaded again, picked with the knob).

## Next

- SF2 dropped on the card samples page becomes an `.sfz` and WAVs (the browser).
- More cache room: the code area's end moved down (about 50 KB unused), the pool and resources with it.
- `#include` and `#define` (larger libraries use them), round robin, release triggers.
