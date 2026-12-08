# SFZ for the LOOM-8 card build: handoff (2026-12-08)

## Where things stand

- Branches, pushed: fm1-loom `mcard`, fm1-base `card-samples`, felucca-bsp `card-erase-gap`. Worktree
  `fm1-xy-mcard/`. Build `./build.sh --card` (PYTHON=/opt/homebrew/bin/python3.14), tests `sh tests/card/run.sh`
  (card), `sh tests/run_tests.sh` (LOOM-8), `cd base && sh tests/run_tests.sh` (fm1-base).
- The user's test project plays clean on the normal card build (5 min, 0 dropouts). Key-mashing clean since the card
  streams are refilled between screen strips (fm1-base gfx.c APP_BLIT_GAP, app.c app_blit_gap).
- Limits: 7 stereo card voices at once (CS_CARD_BUDGET 14 channels; mono half), 32 card samples a project
  (CS_NTAB), a 50-sector flash cache for starts (compacted when fragmented), slice starts 40-80 ms.
- RAM: the normal card build has ~3.5 KB free (1,656 kept spare); the `--dev` build (no Bluetooth, mirror) ~28 KB.
- Don't judge audio on a `--dev` build with the mirror page open. The open project lives in the flash: take a full
  backup (base/tools/fm1_backup.py) before device tests; never press keys on the Steps page in tests.
- Measuring: `tools/card_stat.py stat|watch|dry|stalls|flash|chunks J`.

## The SFZ plan (agreed: SFZ on the device, SF2 converted in the browser)

1. A parser for a .sfz on the card (regions: sample, lokey/hikey/key, lovel/hivel, pitch_keycenter, loop_start/
   loop_end/loop_mode, tune/transpose, volume, ampeg_*; group/global/control default_path). Text, small.
2. An instrument = a set of card sample numbers, one per region, loaded together (clib's kept groups: a kit's samples
   already work this way). 32 numbers a project caps the regions.
3. A track engine or a sample-engine mode: each note picks its region (key, velocity) and plays it at
   pitch_keycenter, with its loop and envelope; streaming as the sample engine does.
4. The browser: the card samples page lists .sfz files; an SF2 dropped there becomes an .sfz plus packed/WAV files.
5. Flash for the code: find ~5-10 KB in the card build first (it is near full).

Start by reading app/lcard.c, base/lib/cards/clib.c (kept groups), app/dsp/synth.c (the sample engine's card path,
smp_prep / smp_cs_at), and docs/card/*.md.
