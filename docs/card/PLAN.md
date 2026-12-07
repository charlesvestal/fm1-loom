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

## 2. The resource region (revised)

The resource region (88 KB at 0xAB000) holds the 909 cymbals (71 KB), jacquard's nine wavetables (9 KB) and the
large letters (6.4 KB). The wavetables and the letters are read in place every sample or frame, so they need flash
wherever their files come from: moving them to the card frees nothing. The cymbals could free 71 KB, and with them
the card build's code area could grow by about 70 KB (the pool and the region moved up), but only if d909's hat,
ride and crash play from card streams like the kits' samples. That rewrites d909's sampler voices; it is left for
later, after the steps below.

## 3. Files over USB (done)

- fm1-base: `card_files = true` (`device/files.c`): list a folder, stat with a CRC-32, read, write, delete, rename and
  make folders on the card, over USB-MIDI SysEx in the update's framing (commands 0x70..0x76). `tools/fm1_files.py`
  (ls, get, put, sync, rm, mkdir) and `web/fm1files.js` write a file as NAME.part, check it, then rename it.
- The card build's installer (`app/web/install_card.js`): after the install, LOOM-8's own sounds (the site's
  `firmware/factory/`, from `tools/factory_files.py`, checked by CRC) go to `/FM1/FM-1_16/FACTORY`, only those
  missing or different. No card: it says so and asks to install again with the card in.

## 4. From the standard build to the card build (done, on the computer)

The card build has about 1 KB of flash left, so the move is done by the pages, not the firmware
(`app/web/card_migrate.js`):

- each user sample of a bank becomes `/samples/LOOM-8 bank/NN name.wav` (16-bit, root and loop in smpl);
- the tables CUR and PROJ1..3 are made so number j is user slot j's file: restored projects play what they played.
  Tables already holding samples are kept (the files are still written).

Two ways in:

- The card installer, when a standard LOOM-8 is running, reads its sample bank first and asks whether to copy the
  samples to the card after the install.
- The card build's backup page (`backup/card/`, `app/web/backup/card_extras.js`) restores a standard build's backup:
  the projects and presets as usual, and its samples section to the card.

The order a user follows: back up on the standard backup page, install the card build (copying the samples), restore
the backup on the card build's backup page, turn the FM-1 off and on. Tested in `tests/card/run.sh` (migrate): a bank
written through the simulator's card files, then a project on user slots 1 and 2 plays them at their roots.

## 5. Projects by name, as many as the card holds

- Projects as folders on the card (`/FM1/FM-1_16/PROJECTS/<name>/`), the open one also in flash; every save written
  to the card too, so the card is always complete.
- GLO's project list scrolls through them by name; NEW, SAVE AS and DELETE.
- The user presets and kits as files too.
- A backup is a copy of `/FM1/FM-1_16`. The backup page keeps working for the card build.
