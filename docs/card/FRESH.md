# The card build on a fresh install (checked 2026-12-07, in the simulator)

What a new user's FM-1 and card go through, and what isn't right yet.

## What works

- **A blank card (FAT32), a fresh flash.** The first boot makes `/FM1/FM-1_16` with `PROJ`, `TAB`, `PACK` and the
  sample list (`LIST`, `ORDER`), and starts on an empty project. The kits play their drum models; nothing needs the
  card until a sample is picked.
- **The web installer** (`app/web/install_card.js`): installs, waits for LOOM-8 to start, makes
  `/FM1/FM-1_16/FACTORY` and copies LOOM-8's own sounds there (only the missing or changed ones), then the old sample
  bank to `/samples/LOOM-8 bank` if asked. It ends with "Turn the FM-1 off and on to load them".
- **No card in the FM-1 during the install:** the installer says so and asks to install again with the card in.

## What isn't right

1. **Files written over USB aren't seen until a restart.** The factory sounds the installer copies, and any WAV put
   in `/samples` while LOOM-8 runs: the factory rows stay silent and the sample knob doesn't list the new files
   until the FM-1 is turned off and on (the factory files and the folder's list are looked at only at boot, a
   project opened). The installer asks for the restart, so the install works, but a samples page can't work this way.
2. **A card put in after the start isn't noticed.** The card is only looked for at boot.
3. **The empty-sample hint points at the samples page** ("load a sample on the samples page", "add sounds on the
   samples page"), which refuses the card build (its sample bank holds the card samples' starts).
4. **An install without the web installer** (`fm1_install.py`, M-Flasher) has no factory sounds: every factory row
   is silent and the knob skips them, with no word on the screen except the 909 cymbals' "NO SAMPLES".
5. **No way to add samples but a card reader** (or `tools/fm1_files.py`): no page, no USB drive mode.

## Next (step 1, the card samples page)

- fm1-base: an app hook when the card's files were written over USB (`files.c`), once a burst of writes ends; LOOM-8
  rescans the factory files and the folder's list then, so a page's (and the installer's) files play at once.
- The hint words for the card build: "put WAVs in /samples on the card" (or "no card" without one).
- A card samples page (`fm1files.js`): the folders and WAVs in `/samples`, add (any format the browser decodes, saved
  as 16-bit WAV), delete, new folder.
- Slices with the file: the page's slice editor writes `cue ` points into the WAV, and the firmware reads them as the
  sample's own slice points (custom slices then follow the file to any track or project).
