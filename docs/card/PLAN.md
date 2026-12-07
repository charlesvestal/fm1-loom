# The card build: everything on the card (plan, 2026-12-07)

The goal: the card build keeps on the card what the standard build keeps in flash, so the flash is a cache, the card
can hold any amount, and moving from the standard build loses nothing. SFZ comes after this.

Each step is built in fm1-base where it is generic, in LOOM-8 where it is LOOM-8's, tested in the simulator on a FAT
image (`tests/card/run.sh`), and committed on its own. Nothing is pushed and nothing goes on the FM-1 without the user.

## 1. The built-in samples on the card

The factory set (the kits' drums, the instruments, the sweep, the vinyl, the four breaks, the bowl: 17 rows) lives in
the standard build's sample bank. In the card build the bank holds card starts, so these rows are silent.

- fm1-base: fixed numbers (`card_fixed = N` in fm1.toml). Numbers past `card_slots` belong to the app: the tables don't
  hold them and picking a file never gives one out. The app loads them with `cse_load` from its own paths; base frees
  their starts like any number's when nothing uses them.
- LOOM-8: numbers 32..48 are factory rows 0..16, files `/FM1/FM-1_16/FACTORY/<name>.wav`. A factory row a project uses
  is loaded when it is needed (a project opened, a sample knob turned), its start kept in flash; one nothing uses takes
  no flash.
- `tools/factory_files.py DIR`: the factory set as WAV files (16-bit, at each sample's rate). The card test image
  gets them.

## 2. User wavetables on the card

The standard build keeps jacquard's 16 user wavetables in the bank (`SMP_E_WT`). In the card build they come from
WAVs in `/samples/wavetables/`, listed in jacquard's table choice by name.

- fm1-base: a codec that keeps a file whole as signed 8-bit mono (`CSW_I8`), for data read in place at any position
  (a wavetable's frames), within the store's whole-sample limit.
- LOOM-8: jacquard's user tables are numbers whose entry is that copy.

## 3. Files over USB

- fm1-base: a file service over USB-MIDI SysEx on the card (list a folder, read, write with a CRC each chunk, delete,
  make a folder), for any firmware with `sd = true` (`card_files = true`). `tools/fm1_files.py` and `web/fm1files.js`.
- The card build's installer: after the install, the factory files written to the card (only those missing or
  different).

## 4. From the standard build to the card build

The card build's first start with the card in, while the flash still holds a standard build's sample bank:

- each user sample written to `/samples/LOOM-8 bank/NN name.wav`, each user wavetable to `/samples/wavetables/`;
- the table seeded so number j is user slot j's file: restored projects play what they played;
- only then the bank's flash used for card starts.

The order a user follows: back up, install the card build, restore with the card in. The restore can come before or
after the first start.

## 5. Projects by name, as many as the card holds

- Projects as folders on the card (`/FM1/FM-1_16/PROJECTS/<name>/`), the open one also in flash; every save written
  to the card too, so the card is always complete.
- GLO's project list scrolls through them by name; NEW, SAVE AS and DELETE.
- The user presets and kits as files too.
- A backup is a copy of `/FM1/FM-1_16`. The backup page keeps working for the card build.
