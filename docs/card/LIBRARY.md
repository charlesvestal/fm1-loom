# Card samples without loading (plan, 2026-12-06)

The user's ask: drop WAV files in one folder on the card and they're there to play. No loading step, no slot numbers,
no limit on how many files the card holds, and nothing kept in the FM-1's flash for a sample no project uses.

## What the user sees

- Every WAV in `/LOOM` (and its folders) is in the sample choice of the sample, slice and tulle engines and of a kit
  key, by name, sorted, after the factory samples. Turning the knob goes through them; the screen shows the name.
- Adding, removing or renaming files never changes what a project plays.
- Picking a long file shows "Preparing sample" while its packed copy is made (as now).
- A file a project uses that is gone from the card shows as missing (its name, crossed or "missing"), silent.

## How it works

**One list of the folder, on the card.** `/LOOM8/LIST` holds every WAV under `/LOOM`, sorted by name, fixed-size
records (name hash, size, date, start and end hash, path). Remade when the card is mounted (boot, card in) if the
folder changed: the folder's entries read once; at a few hundred files tens of ms. The knob's position N reads record
N (one seek), so the folder can hold any number of files; RAM keeps one record.

**A file's fingerprint** (16 bytes): a hash of its name, its size, its date, a hash of its first and last sectors.
Name first; a file whose name is new but whose size, date and sector hash match a file that is gone is that file
renamed. A file that changed under its name (re-saved) is the same file, its start made again.

**Numbers per project.** A track's sample stays a `uint8_t` parameter: 0..16 the factory samples, then the
project's own numbers 17.. (up to about 200 a project). Each project has a table, number -> fingerprint and path, in
a file on the card (`/LOOM8/PROJ1` .. `PROJ3`), written when the project is saved. Pattern locks of the sample, undo
and copy-paste within the project use the numbers as they are.

**Presets and kits.** A user preset or user kit with a card sample keeps its number in flash as now, and the
fingerprint of each card sample it uses in `/LOOM8/PRESETS` (by preset or kit slot and key). Loading it into a
project finds the file by fingerprint and gives it a number in that project (the next free one, or the one it has
already). Copying a track to another project: the same, at the paste.

**The flash cache is the current project's.** The 50 sectors of entries (`cstore.c`: the start, the slice starts,
the lower-rate copies) hold the samples the current project uses, by its numbers. Loading a project: an entry
whose file the project doesn't use is freed, a sample it uses without an entry gets one (its start read from the
card: a moment per sample, the screen says "Preparing samples"). Picking a file for a track: an entry made then.

## Clearing what isn't used

- **Flash entries**: at a project load, every entry the project doesn't use is freed (its start, slice starts and
  lower-rate copies with it). While a project is open, a number nothing in it uses (no track, kit key, pattern lock,
  preset slot of the project, undo step) is freed at the next save, and its entry with it.
- **At boot**: entries not in the current project's table are freed (a crash or a card swap leaves nothing behind).
- **The project tables**: a number nothing uses is dropped when the project is saved.
- **Packed copies on the card** (`/LOOM8/PACK`): a copy whose source file is gone is deleted when the list is
  remade. Copies of files no project uses stay (the card has room; they save packing again), unless the card is
  nearly full (then the oldest first).
- **`/LOOM8/PRESETS`**: a fingerprint is dropped when its preset or kit slot is overwritten or cleared.

## Stages (each tested in the simulator, then on the FM-1)

1. The list: `/LOOM8/LIST` made from the folder, fingerprints, kept up to date at mount; `card_stat.py list`.
   Simulator test: files added, removed, renamed.
2. Project numbers: the table per project on the card, the knob through the list (factory, then the list), a pick
   gives a number and an entry; project load swaps the cache. Replaces the 32 global user slots in the card build.
3. Clearing: entries, numbers and packed copies as above; a boot check.
4. Presets, kits and paste across projects through fingerprints.
5. The old way goes: `card_stat.py load` / `SB_CLOAD` become a test tool only; the docs.

## Not in this

- Projects themselves on the card (still the three in flash).
- More than one sample folder.
