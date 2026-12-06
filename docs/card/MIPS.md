# Card samples played high: half-rate copies (plan, 2026-12-06)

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

## Open questions for the user

- Show "preparing high notes" on the slot's page, or say nothing?
- Make the copies for every long slot, or only once a note above the root has played from it (saves card space and
  time for samples only ever played low)?
