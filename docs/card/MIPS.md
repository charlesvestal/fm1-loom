# Card samples played high: half-rate copies (2026-12-06: phase 1 done)

## Why

A note above a card sample's root reads the file faster than its own rate, and the card gives whole sectors, so every
frame of them is read. A 16-bit stereo file two octaves up needs 700 KB/s, more than the user's m-card gives at 12 MHz
with the screen and the song (STREAMING.md, "The screen and the card"). Playing it high also aliases: the voice skips
frames without filtering them first.

A copy of the file at half its rate, filtered, holds everything a note an octave or more up can play (its top octave
is above the output's 22 kHz anyway). A quarter-rate copy covers two octaves up. A note reads the copy that matches its
speed: half or a quarter of the data, and no aliasing from the skipped frames.

## What the user sees

Nothing new. A long sample loaded into a slot plays as before. In the background the FM-1 makes its high copies on the
card; until they are ready, high notes play from the file as now. The slot's page may say "preparing high notes"
while it works, and nothing once done.

## Design

1. **The copies.** `cs_pack` gets two codecs, `L8S_HALF` and `L8S_QUARTER`: 16-bit PCM at the rate / 2 and / 4,
   filtered by a half-band FIR (about 31 taps, 60 dB down past the new Nyquist), the quarter made from the half the
   same way. Files in `/LOOM8/PACK/` beside the packed copies, named by the same hash (source path, size, date, codec),
   so a copy made once is found again, even for another slot or project. Contiguous (`f_expand`), as packed copies
   are. Loop points scaled.
2. **When.** Only for slots whose file is not kept whole in flash, and not DD4 (a DD4 copy two octaves up needs
   176 KB/s: no problem). Made by the main loop a few sectors a pass (as `cse_tick` keeps slice starts), only while no
   card sample sounds (the bus is the streams'), so the keys and screen never wait. A 60 s stereo file: about 10 MB
   read, 8 MB written, roughly 30 to 60 s of quiet time. Stopped and resumed (the copy written so far is kept, its
   progress in RAM; after a restart it starts again).
3. **The flash entry.** A third kind of entry per slot, like the slice starts' (`cs_mips_t`): magic, dead, seq, the
   slot's entry `hseq`, and for each copy its `cs_src_t` (the runs on the card) and its start: the first 1920 frames
   (as the full file's), so a high note starts at once. One flash sector for both starts of a stereo file. Written
   once both copies are made; dropped with the slot.
4. **Choosing.** At a note's start, from its speed s (`c->ex[0]` times the file's rate over ours): s >= 4 the quarter
   copy, s >= 2 the half, else the file. The whole note stays on that copy (a bend or LFO moves the speed, not the copy).
   No sound is lost: a copy at rate / 2 played at s >= 2 still reaches the output's Nyquist.
5. **Playing.** The voice starts its stream on the copy's `cs_src_t` and start, with its frames, loop points and
   position divided by 2 or 4 and its speed multiplied. Nothing else in the stream or the pump changes: a copy is a file
   like any other.

## Phases

1. The sample engine (one-shot, loop, pingpong). Host test: a sine played two octaves up from each copy against the
   file (same pitch, level within 0.5 dB, alias products lower). `card.xy`: a high note recorded, `expect carddry 0`.
   FM-1: the jungle test that runs dry now (track 7 at its octave, the kit over it), expect no dry frame.
2. The kit and slices. Their caches index the file's frames (`smp_fill`, `cs_win`), so their windows scale too. Worth it
   only if phase 1 shows the kit or slices played high run dry in real projects.
3. Not planned: tulle (its grains each have their own pitch, and its window is already short), DD4 copies.

## Costs

- Card space: 75 % of the file's size again, as 16-bit (the half copy 50 %, the quarter 25 %); less for a 24-bit or
  float file, whose copies are 16-bit.
- Flash: one sector per long slot.
- Code: the FIR and the codec in `cs_pack` (main loop), the choice in `smp_card_run` (render), the entry in `cstore.c`.
  No cost in the audio render beyond the choice at a note's start.
- RAM: the FIR's history (a few hundred bytes, main loop) and the pack's work buffer (`io_buf`, as now).

## Decided (the user, 2026-12-06)

- The sample engine's page says "Preparing sample" (where the mode is) while a slot's copies are made.
- Every long slot gets its copies, not only those played high.
- All of it is the card build's only (`FM1B_SD`): the standard build is unchanged.
- (Later the same day) A long slot that is not DD4 first gets a packed DD4 copy, made in the background, and then
  plays it: rings of 6 KB, not 16, and a third of the card's reads, for poly from long files. The user compared A/B
  pairs from their own mixes (31 to 55 dB) and heard no difference. The copies here are then made from the packed
  copy (they keep the outline and the filtered high notes).

## Phase 1 as built

- `card.c`: `cs_mip_begin` / `cs_mip_step` / `cs_mip_abort`: one pass over the file makes both copies (the quarter from
  the half's output), 1024 bytes of int16 frames a channel a step in `io_buf`, the filters' last 30 frames kept
  between steps. Written as `.L8_` and renamed `.L8S` once whole, so a copy cut short is never found as made. Each
  is an `L8S_PCM` file: `cs_open` reads it as any packed copy.
- `cstore.c`: `csm_tick` (every main loop pass, from `cse_tick`): a step a pass while no card sample sounds and the
  card is in; a slot whose copies are on the card already only gets its entry. `cs_mips_t` entries (magic "LCSM"),
  3 sectors: the half copy's first 1962 stereo frames, the quarter's 982 (89 ms each at its own rate; 2 sectors
  gave 58 ms, 29 at 8 times the file's rate, shorter than a screen frame). Dropped with
  the slot's sample. `streams_off` now stops the kits' streams too (it stopped the voices' only).
- `synth.c` `smp_card_run`: the copy chosen at a note's start (`o[12]`), positions and speed in its frames.
- RAM: 1,648 B at first, 840 after sharing the flash staging buffer with the slice starts, the render's table for the
  entries, and names made on the fly. The card build now has exactly its 1,656 B spare: nothing more fits without
  taking it from elsewhere (an effects pool block is 2 KB).
- Tests: `card.xy` makes slot 1's copies, plays it 2.7 and 4.5 times its rate (`expect cardcopy`: the half and the
  quarter copy), the recordings at their pitch, steady, at the file's level, no dry frame.

## Measured on the FM-1 (2026-12-06)

- Copies made in the background after a flash: `think` within a second, the 60 s stereo file within 86 s.
- The jungle song with track 7 on the 60 s file (its notes 3 to 4 times the file's rate): it reads 140 KB in 1.5 s,
  was 271. Kit hits on the same file over it: 4 of 6 with no dry frame, 86 and 126 in the others (were 6 of 6 dry,
  700 to 11,000).
- Track 7 an octave up (6 to 8 times, the quarter copy): alone 34 dry frames; with kit hits 400 to 4,100. The quarter
  copy's start lasts about 29 ms at that speed, less than a note's first read can take when a kit read of up to
  16 KB and a screen frame are ahead of it. Next: let a stream about to run dry end another's long read
  (`cs_pump`), or longer starts in flash for the quarter copy.
- Then (`cs_pump`, `run_yields`): a stream with less than `CS_URGENT_MS` left, its start in flash counted, ends
  another's read once that has brought 4 sectors and has twice that left. Without the 4 sectors the streams took
  turns in tiny reads and fell far behind (29 000 dry frames a hit). Kit hits over the song, 6 each: at track 7's
  octave none dry (were 2 of 6); an octave up 0, 0, 426, 426, 944, 1480 (were 410 to 4110). The song alone an octave
  up: 34 frames, the same every time. What is left: a screen frame (27 to 36 ms with the kit's page) is longer than
  the quarter copy's start in flash at that speed (29 ms). A third sector for the starts would make it 43 ms.
- With 3 sectors (43 ms): an octave up, the song alone has no dry frame, kit hits over it 5 of 6 none, 68 in one.
- Open: slot 3 loaded again (the same file) made its copies again (about a minute), where they should have been
  found on the card at once.
