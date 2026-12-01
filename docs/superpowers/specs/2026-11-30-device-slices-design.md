# Custom slices, step 3: editing on the FM-1 (2026-11-30)

Step 1 (`2026-11-30-custom-slices-design.md`) gave samples their own slice points, edited on the samples page. This is
editing them on the FM-1. It goes before step 2 (REX import and finding hits on the samples page), at the user's word.
It builds on the branch `flash-room`.

**The user's decisions:** edits belong to the track and are saved in the project, never in the sample bank. Playing a
key selects its slice. Hold a slice's key and press OCT+ to add a slice, or OCT- to remove one ("yes, that's all
fine").

Not included: finding hits, snapping, slice ends of their own, zooming anything but this page, moving a track's points
back to the samples page or into presets, and renumbering the notes of patterns.

## The page

**Slices** is an EDIT page, right after Engine, on a slice track whose SLICES **knob** is custom (as the sample engine's
Loop page comes and goes with its mode). A step lock or an LFO on SLICES does not change whether the page is there. If
it goes away while it is open (SLICES turned, another engine or track), Engine is shown.

| | |
|---|---|
| Keys | Play as always, and select the slice played (the note's slice by the points in effect: `(note - root) mod count`) |
| KNOB 1, PRESETS | Select a slice, without playing it. They stop at the first and last |
| KNOB 2 START | The selected slice's start, shown as a time. A detent is 1/128 of what the picture shows |
| KNOB 3 FINE | The same, in 1/65536ths of the sample (a fraction's smallest step) |
| KNOB 4 ZOOM | x1, x2, x4, x8, x16, around the selected start. Not saved |
| Slice's key held + OCT+ | Splits that slice in half, and the second half is selected |
| Slice's key held + OCT- | Removes that slice's start: the slice before it gets its audio and is selected |
| SEL | ADD POINT (split the selected slice), REMOVE POINT, START FROM (ALGORITHM: 4, 8, 16, 32), USE SAMPLE'S POINTS |

- Holding more than one key: OCT acts on the last one pressed. Without a key held, OCT is the keys' octave. Held keys
  keep their notes, and their release must still end them whatever OCT did.
- Notes from MIDI, the sequencer or step record do not select. Keys while a list, question or lock page is open act as
  they do there, and so do HOME, SAVE and SEQ held with the keys. In step record OCT keeps its own meaning.
- Slice 1's start moves too, from 0 to slice 2's: what is before it does not play (the user asked, 2026-12-01). It is not
  removed. With 32 slices it is 0: KNOB 2 and 3 show "fixed", and turning them says so once. With it moved, 31 slices are
  the most. HOME + KNOB 2 or 3 puts the point back where
  the points it was copied from had it, only when the slice count is the same and it fits between its neighbors. If
  not, nothing changes and the screen says so. HOME + KNOB 1 selects slice 1, and HOME + KNOB 4 is x1.
- Adding and removing say the new count ("12 SLICES"). A slice too short to split, 32 slices, 2 slices and slice 1's
  removal each say why, and change nothing.
- Adding or removing renumbers the slices after it, so existing patterns play other slices from there on. Patterns are
  never changed. The manual says to add and remove first, then make the pattern.
- With no sample, or one shorter than 128 samples, the knobs show "-" and edits are refused with the usual words for a
  missing sample.

**The picture** is the slice picture's, with its own code where possible: the cuts in effect, the selected slice's
start as a solid line and the slice tinted, and the position as it plays. Zoomed, it shows the part around the start
and marks at its sides where there is more. The line above has the sample's name with "edited" when the track has its
own points, and "5 of 11". The two hint lines and the help card say the keys, OCT and PRESETS. It has both type sizes
and every theme. Its bands and knobs stay where they are as points change.

The screen reader says the selected slice, its start in seconds and the count, and each message. It is not repeated
while the picture moves. New words go in `words.tsv` if the audit asks for them.

## The points a track plays

With SLICES at custom (the knob or its lock, not an LFO), in this order: the track's own points when they are valid for
its sample, the sample's own points, 8 even slices. **One function** gives them to the engine, the picture, the page,
key selection and the first edit's copy, so what is shown is what plays.

The first edit copies the points in effect (the sample's, or the 8 even ones) to the track. USE SAMPLE'S POINTS removes
the track's, and START FROM replaces them. Turning SLICES, choosing another sample, engine or preset, and SCRAMBLE leave
them in the project unused.

Step 1's rules hold: fractions of 65,536, the first 0 (a track's may move), 2 to 32 slices, each at least 64 samples at the sample's stored
rate. Moves stop at the neighbors by the same rule as `moveCut` (a point already as close as allowed stays), without
64-bit multiplies. A split is at the middle of the fractions.

## Storage

One lock lane (`lane_t`, 70 B, of the project's 96) for each track with points:

- `trk` = `LANE_CUTS` + track, with `LANE_CUTS` 0x60 (past every track and the MOD lanes, 0x40..0x4D), `pat` 0, `param`
  `LANE_CUT` (past every parameter, and none of the note lanes'). One lane a track.
- `val[0]`: the count, 2..32. `val[1]`: the sample's check, 8 bits. `val[2k], val[2k + 1]` for k = 1..31: slice k + 1's
  start, little-endian, those past the count 0xFF. Slice 1's two bytes hold the count and the check, so its start is in the last place
  (`val[62], val[63]`) with 31 slices or fewer: 0xFFFF there, or 32 slices, is 0.
- The check is a hash of the sample's name, length, rate, root and bars, so it survives the bank's order changing. It
  is not the audio, so two samples that match by chance (1 in 256 for unrelated ones), or a replacement with the same
  details, can share points. Points must still be valid for the new sample.
- A lane whose points aren't valid for the sample now is ignored and kept. A lane that no sample could use (count
  outside 2..32, starts not increasing, a second one for a track) is freed at load.
- No change to the project's format number or its size. Backups have the points, as part of the project. Firmware
  without this frees the lanes when it loads the project (`trk` >= `NALLTRK`), so its next save loses them. The
  sample's own points stay.
- No free lane: "NO LANE LEFT", and nothing changes.

**Every lane loop is checked** (about 45, listed in the plan by function with what it must do with such a lane: skip,
keep or free it). In particular: the sequencer never plays one or treats it as a MOD lane; `lane_alloc`, `lane_find`
and the clear and copy of patterns, steps, scenes and tracks never match one; loading clamps no value in one; lane
counts shown on screen count it as used. Whatever copies, swaps or clears a whole **track** takes its points along
with its sound. A new project has none.

**Changes while it plays.** The main loop makes the new points complete and valid in a 64-byte buffer. It then changes
the lane so that neither core can read half of it: either the steps `mod_lane_retarget` takes, if they are shown to be
enough for a reader on the second core, or a short critical section. Nothing is allocated or searched for each sample.
Each track needs a small index or pointer (8 to 32 B), refreshed whenever lanes or the project change. **What sounds
is never changed by an edit** ("to hear a change, just press the key again", the user): a voice finds its slice once,
by the points there are when it starts it (a note, a mono retrigger, a legato switch, a return to a held note), and
keeps that slice's start and end until it starts another. Edits, undo, another track's points, SLICES (the knob, a
lock, an LFO), a steal and the points of a project loaded don't reach it. GATE still does. A slice start uses the
SLICES choice and the points there are when its note is first rendered, also when a step's lock comes with it in the
middle of a chunk, and also when either changes again in the fade to it. A note change goes as far into its slice as
the kept one was. Another sample under a note does as it does for an even slice. The even choices, changed between
themselves, are as they were (a lock and a note together too), but for one thing: an even note stolen by a track at
custom plays on in its fade, where 9cd658e moved it to the slice the thief's SLICES gave. The plan gives the
memory-ordering argument from felucca-bsp's docs and the code, and tests it with a thread that edits while another
reads, under ThreadSanitizer if it runs here.

**Undo.** A new kind (`U_CUTS`) holds whether the track had points and its 64 values, in the undo's existing union. A
run of knob turns on the same track and slice is one step, and each add, remove, START FROM and USE SAMPLE'S POINTS is
its own. Redo brings the edit back. Undo needs a free lane when it brings points back: without one, it says so and
keeps the state. Undoing a sound or a pattern leaves the points alone. If a track action that now moves or clears
points can be undone, its undo brings them back too.

## Space

Where it starts (`flash-room` 9cd658e): 581,836 B in a 597,948 B slot (16,112 B free); a release-style build at
c964a8d, with the same image size, left 16,100 B. SRAM: 2,224 B free, 1,984 B of it spare, so 240 B usable.

Guesses: 3 to 6 KB of flash and under 100 B of static RAM. Any stack buffers count against the main stack's margin and
the interrupt stack, which the plan measures. **Storage, the engine and undo are built and measured first.** Stop and
show the user the options if they take more than 2.5 KB of flash or 100 B of RAM, or if the estimate for the page takes
the total over 7.5 KB or past the usable RAM. (The limit was 6 KB, because about 7 KB is free if jacquard's tables must
go back in the image. After Task 1, which took 2,416 B with its editing code, the user raised it to 7.5 KB: "go
ahead". If the tables do go back, the page may no longer fit, and the choice then is between simpler large type
layouts and no zoom.)

After Task 1, also decided: a sample too short for 8 even slices can't be edited until START FROM 4 (from 256 samples;
shorter ones can't be edited on the FM-1), and RESET SOUND keeps the points, as a preset change does.

## Tests

1. **Points:** every rule, against the JavaScript editing functions where they match. Random edits stay valid, from 128
   to 409,600 samples. 2 and 32 slices, the shortest slices, slice 1.
2. **Which points play:** track, sample, even; every way a check can fail; another sample and back; step locks and LFOs
   on SLICES; the engine, picture and key selection agree.
3. **Storage:** save, restart, load (with other values put in RAM before the restart, so it proves what is loaded);
   backup and restore; damaged and duplicate lanes; all 96 lanes used; a project from before this is the same; the
   0.20.3 simulator loads a project with points, frees them, and plays 8 even slices (it has no custom slices).
4. **Nothing else touches them:** every pattern, step, scene and MOD operation, and each track copy or clear. A check
   that fails when a new loop over the lanes isn't in the reviewed list.
5. **Live:** edits while the slice plays, on both cores' paths: finite, inside the sample, what sounds the same samples
   as without the edit, the next slice the same as with the new points all along, no mix of old and new points. Held keys end after OCT, page, track and engine changes.
6. **Undo and redo** of each edit, runs of turns, no free lane, and after pattern and sound edits between them.
7. **The page:** scenarios for each control and message; screenshots in both type sizes and all themes; the layout
   audits with **large type really on**; the screen reader's audit.
8. **No change elsewhere:** `dsp_hash` (1,555 cases, the reference untouched), and regular type identical on every
   screen that has nothing new. All of `tests/run_tests.sh`.

Everything runs in the simulator and compares samples: nothing plays through any speaker. Each new check must be seen
to fail on a wrong version first.

**On the FM-1**, only when the user says so for that install: check for other sessions, take the lock, back up, compare
formats, then use a **new project, never techno (slot 1)**. Autosave is on, so it saves what the test changes. Ask right
before any sound and say how long it takes. Measure the load with notes really sounding (USB audio at full, MASTER at
0, their level checked) with edits while it plays, the stacks, and saves while playing. The tests of `flash-room`
itself (jacquard's tables read from the resource region, large type's speed) come first.

## Docs

The manual's Slice section (the page, OCT with a key held, adding and removing before making a pattern, what is saved
where, older firmware), Page by page, the buttons table, the cheat sheet and Saving. A screenshot made as the others
are. The samples page's help says that a track can have its own points.

## Done when

Every control above works in the simulator, the tests pass, and the whole feature fits the limits. Edits survive a
save and a restart, undo and redo work, and nothing else in the project changes. Installing, pushing, merging and
releasing each wait for the user.
