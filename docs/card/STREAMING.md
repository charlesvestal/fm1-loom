# The card build: samples from the SD card

LOOM-8 with an m-card board ([jvitkauskas/m-card](https://github.com/jvitkauskas/m-card)): samples browsed, loaded and
played from anywhere on a microSD card, 16-bit 44.1 kHz stereo included. Status (2026-12-02): prep work in the
simulator, before the first card arrives. Nothing here has run on an FM-1.

## Decisions (the user, 2026-12-02)

- A second package, the card build (fm1-base's card code: `FM1B_SD=1`). The standard build stays as it is.
- Samples play from the card, not only load from it: WAV files as the card holds them, any depth and rate, mono or
  stereo.
- Browse and load from the whole card: folders, long names, exFAT.
- Bluetooth stays in the card build.
- No fixed limit on streaming voices: the card's speed and the pool's room are the limits, and voices are stolen past
  them, as the synths' are.
- The flash bank (200 KB) becomes a cache of the starts of card samples, about 30 ms each (some 37 stereo or 75 mono
  16/44 samples at once). The breaks, the bowl's texture and user wavetables come from the card as files; the USB
  samples page is not in the card build.
- Autosave waits while card samples sound (a flash write stalls the main loop, and the rings would run dry); SAVE
  still saves at once.

## How it works

A sample on the card plays from two places:

- **Its start**, at least 30 ms (to the end of its flash sectors), kept in the user bank's flash, which the audio
  interrupt can read at any time. A note starts at once from it. A DD4 copy's start is its DD4 sectors as the card
  has them (one flash sector holds 142 ms of mono, 71 ms of stereo); any other is 16-bit frames (41 ms mono, 22 ms
  stereo a flash sector). A sample of 48 KB or less (`CSE_WHOLE_KB`) is kept whole when there is room: as DD4 that
  is 1.9 s of mono or 0.96 s of stereo, a kit's hit.
- **A ring** of 16 KB in RAM, taken from the effects pool when the note starts, filled from the card by the main
  loop while the start plays, and then ahead of the voice. The ring goes back to the pool when the note ends.

The card shares the screen's SPI bus, so only the main loop reads it, between the screen's transfers. The audio
interrupt never waits: a frame not there yet plays as silence and is counted (a dry frame). While any stream has less
than 60 ms ready (`cs_lead`), the main loop doesn't draw (for 250 ms at most; the keys are still read), so the card
gets the bus.

**Slices.** A slice starts anywhere in the file, so the sample's start doesn't help it. Each slot has a second
flash entry (`cs_chunks_t`) with a short copy of the file at each slice start the slice tracks use (80 ms,
`CSE_SLICE_MS`, or shorter, down to 40 ms, when every slot's at 80 don't fit; DD4 from its sector's start). The main loop keeps it up to date (`cse_tick`): the slice tracks'
points (their own, or even slices at the SLICES knob's count) are compared every 250 ms, and a change is written once
it has stood for a second and no card sample sounds. A slice voice starts its card stream at the slice from that copy
(`smp_cs_at`), and its cache reads the rest from the ring (`cs_win`). 16 slices of a stereo DD4 file take 18 flash
sectors (72 KB); mono, about half. A slice at the sample's start plays from whichever kept copy runs longer.

**The kit.** A kit key on the sample model plays a card sample to its end, as the sample engine does: each kit unit's
four sample caches (`NDSC`) have a card stream of their own (`CS_NKIT` 12, after the synth voices' 16 in `smp_cs`), so
a cache's stream goes with it to the voice that takes it. A new hit starts its cache's stream at its start
(`synth_cs_kit`, from the render) and its windows come from the ring (`cs_win`), as a slice's; the ring is taken and
given back with the voice (`cs_kit_live`). A key whose start knob points past the sample's start in flash has that
frame kept as a slice start is (`csc_wants`: the kits' keys too), so it starts at once. Reversed, a kit key plays the
start in flash alone (the streams run forward). The 12 streams took one block from the effects pool (69, was 70).

**Tulle.** Grains land anywhere in the file, so a tulle voice streams a window around the grains' place (position plus
scan): a 16 KB ring (`CS_RING_TL`: 31 DD4 sectors, 0.31 s of stereo, 0.63 s of mono; 93 ms of stereo 16-bit), from a
quarter of it behind the place. Its grains start only inside the frames already there, so spray reaches no further than
the window, and a grain reads no more than 3/4 of it (a long grain at a high pitch is shortened). The window follows
the scan; when the place jumps (the position turned, the scan wrapping round) it starts again there, its grains let go,
and new grains wait until a grain's frames have come (`tl_card`). The voice sets the stream's `rd` itself, to its
grains' earliest frame (`rdv`), so the pump keeps what any grain still reads. A sample kept whole in flash needs none
of this.

| Part | Where | What |
| --- | --- | --- |
| `app/dsp/cstream.c` | the audio render (either core) | a voice's frames from the start or the ring, at any pitch (forward), loops, mono or stereo |
| `app/card.c` | the main loop | a WAV's header (8, 16, 24, 32-bit PCM, 32-bit float; a smpl loop); its sectors from FatFs's fast seek, so a stream never reads the FAT; the pump that fills the rings, the most urgent first |
| `app/cstore.c` | the main loop | the user slots: each one's entry in the bank's flash (path, size and date, sectors, start); read at boot, checked against the card when it starts |
| `app/dsp/sample.c` `smp_fill` | the audio render | the kit's sample model, slice and tulle on a card sample: its start from flash, mono (`cs_head_win`); a sample kept whole plays to its end, even with the card out. A slice voice's or a kit cache's window from its stream (`cs_win`) |
| `app/dsp/synth.c` `synth_cs_kit` | the audio render | a kit hit's card stream, from its start (drumline.c `render_voice`) |
| `app/cstore.c` `cse_tick` | the main loop | the slots' slice starts kept as the slice tracks want them |
| `app/dsp/synth.c` `tl_card` | the audio render | tulle's window on a card sample: where its grains may start, the stream moved along or started again |
| `app/dsp/synth.c` `smp_card_run` | the audio render | the sample engine on a card sample, forward: one-shot plays once, loop goes round the loop (no crossfade yet); stereo |
| `app/dsp/synth.c` `smp_card_dir`, `smp_card_back` | the audio render | the same backwards, for reverse and ping-pong: `cs_play_back` over a scattered ring of 16 KB, a reversed sample's end kept in flash so its note starts at once. A long file plays this way once its packed copy is in use; one kept whole plays from flash with no ring |
| `tests/host/cstream_test.c` | the computer | the checks, and a model of the FM-1's time |
| `tests/card/` | the computer | the card build in the simulator: a FAT image with test WAVs, `card.xy`, the recordings checked (`tests/card/run.sh`) |

A file in more than 12 pieces on the card is refused for now (`CS_E_FRAG`). A copy into one contiguous file
(`f_expand`) would fix it. Rates above 65535 Hz are refused (`CSE_E_RATE`).

In the card build the USB samples page cannot write the bank (SysEx `SMP_BEGIN` and `SMP_ERASE` answer 4), and the
factory set's samples that live in the standard build's bank (the breaks, the bowl's texture) are not there yet.

## The model's numbers

`tests/host/cstream_test.sh sweep` plays 16/44 stereo voices that restart now and then, for 20 s each. Its main loop
draws the screen for 6 ms every 16 ms and stalls 60 ms every 2 s (a save's flash erase). The card's speed and its cost
per read are guesses until a card is measured.

Stereo 16/44 voices with no dry frame, 2 KB reads:

| Card | 300 us a read | 1 ms a read |
| --- | --- | --- |
| 750 KB/s (m-apps' FM-1 prototype, 8 MHz) | 2 | 2 |
| 1.1 MB/s | 3 | 3 |
| 1.35 MB/s (fm1-base on the SMK-37, 15 MHz) | 4 | 3 |

- **Head 100 ms, ring 16 KB a voice.** A start or a ring shorter than the main loop's longest stall runs dry: the
  60 ms save decides both. 20 and 50 ms heads, and 8 KB rings, ran dry in every case.
- **2 KB reads.** 4 KB reads did no better; 8 KB reads needed 32 KB rings (a read takes the ring's margin).
- **The screen** kept 40 fps with the card busy about 70 % of the time. Putting the screen off while a stream ran
  short (`cs_lead`) changed little here: the save's stall, not the screen, ran the rings dry.
- Mono costs half a stereo voice, 22 kHz half again.

Four voices are 64 KB of rings, from `efx_pool` (156 KB, shared with the insert effects).

## Measured on the FM-1 (2026-12-05)

The user's FM-1 with an m-card (Lexar 32 GB SDHC, FAT32), read with `tools/card_stat.py` (SMP_CSTAT) while track 3
played a 60 s stereo 16/44 file from the card, MASTER at 0.

- **The clock.** fm1-base's `examples/sd` settles on 10 MHz (990 KB/s read, 879 KB/s write); with `sd_clock_fine`,
  12 MHz (1133 / 992 KB/s). 15 and 20 MHz fail their CRCs. Sampling on SPI1's falling edge (CON b4, the SDK's
  `SPI_UPDATE_SAMPLE_SAME`) failed at every clock: the card's data is not late, the board's lines are the limit.
  The card build has `sd_clock_fine` on.
- **A card left in SD mode** by m-bootloader's USB disk mode, or a soft restart after the loader, reads as "card not
  supported" until the FM-1 is switched off and on.
- **Voices.** 3 stereo 16/44 voices play clean; 4 run dry. The pump moves about 490 KB/s at most.

| Reads of | 1 voice | 3 voices | 4 voices | the pump's most |
| --- | --- | --- | --- | --- |
| 2 KB (CS_BOUNCE 4) | 1.8 ms a read | 2.5 ms | 3.4 ms, dry | ~460 KB/s |
| 8 KB (CS_BOUNCE 16, 32 KB rings) | 8.8 ms | 9.9 ms | 10.0 ms, dry | ~490 KB/s |

Bigger reads hardly help: a read runs at ~930 KB/s (raw 1.5 MB/s at 12 MHz: each block's token waited for and its
CRC checked on the main loop), and the main loop reads only ~60 % of the time (the screen and the UI the rest). The
main loop's longest pass while streaming: 27 ms (38 ms at 4+ voices).

**Read ahead** (`sd_read_ahead = 16`: fm1-base's read stream, its blocks taken in SPI1's interrupt while the main
loop draws; card.c's pump keeps one read open, for the most urgent stream, up to CS_RUN sectors; 8.7 KB of slots from
the effects pool, EFX_NB 70) and 8 KB rings (CS_RING_NB 4):

| Voices | moved | dry | |
| --- | --- | --- | --- |
| 4 | 617 KB/s | 0 | |
| 5 | 827 KB/s | 0 | |
| 6 | 1011 KB/s | 0 | the card's most is ~1090 KB/s at 12 MHz |
| 7 | 759 KB/s | 821k frames | past the card's speed |

The pump serves a stream already dry last (card.c urgent): before that, past the card's speed each voice in turn
ran dry and all of them did (6 voices: 446 KB/s moved). With 16 KB rings the pool (70 blocks, 24 held by the
default sends) had room for 5. A restart after an install by fm1_install.py found the card each time here.

**Packed copies** (cse_load's codec: `/LOOM8/PACK/NAME_HASH.L8S`, 16-bit or IMA ADPCM, each ADPCM sector with its own
decoder states). Packing a 60 s stereo 16/44 WAV as ADPCM took 32 s on the FM-1 (blocking: a progress screen
needed). ADPCM stereo voices, 8 KB rings of decoded frames:

| Voices | moved | dry |
| --- | --- | --- |
| 4 | 155 KB/s | 0 |
| 6 | 257 KB/s | 0 |
| 8 | 330 KB/s | 0 |
| 10 | 384 KB/s | 49k frames |
| 12 | 339 KB/s | 697k frames |

Far below the card's speed: an 8 KB ring of decoded frames holds 4 ADPCM sectors, so each read is 1 to 4 sectors and
its command's cost rules (550 reads a second at 8 voices). Rings that hold the ADPCM itself (decoded as the voice
plays) would hold 4 times as long and read 4 times as much at once.

**ADPCM kept packed in the rings** (cs_tiles_t: a ring of 8 KB holds 15 sectors, 7560 stereo frames, 4 times as
long; decoded as the voice plays, each frame about once whatever the pitch). No more RAM than before. The counts above
had a catch: a track holds 6 voices (NVOICE_TRK), so more keys stole voices. Measured with one track allowed 16
(`LOOM_TRK_VOICES=16 ./build.sh --card`), chromatic keys, 8 s each:

| Voices sounding | moved | dry | main loop pumps |
| --- | --- | --- | --- |
| 5 | 190 KB/s | 0 | 13385 |
| 7 | 277 KB/s | 0 | 9091 |
| 9 | 384 KB/s | 0 | 5581 |
| 11 | 396 KB/s | 775k frames | 4082 |

9 stereo ADPCM voices are clean. At 11 the render's share leaves the main loop too little time (its pumps fall) and
the pool has room for 11 rings at most. The 16-bit figures above (6 clean) also hit the 6-voice limit: to measure again.

**A packed format of our own in place of DD4** (2026-12-10). DD4 began every block of 32 afresh, so its step had to
cover the jump at a block's start: a tone at the block rate (1378 Hz, +8 dB over its noise) and hiss in quiet tails.
fm1-base's `cdd.h` carries the prediction from block to block within a unit (3 samples whole, then blocks with a step
and one of three predictors), at the same size: an electric piano note 78 dB (DD4 57), its tail exact; a Rhodes 76 dB
(59). The sectors hold the same frames as before (896 mono, 448 stereo), so the rest of this page holds. Tried and
dropped: 6-bit codes (67 dB, 1.4 times the bytes), mid/side with a thinned side channel, QOA (its own noise floor),
WavPack (too slow to decode for 14 voices). Not yet measured on the FM-1: the decoder's time a frame.

**DD4 in place of IMA ADPCM** (2026-12-05). Compared on the computer in our sector layout (stereo 44.1 kHz; SNR in dB;
the user's Roam keys and pads, the schwung breakbeat samples, synthetic decay, fade and noise):

| Clip | IMA | QOA | DD4 (libsac's pick) | DD4 (best of 16 near it) |
| --- | --- | --- | --- | --- |
| amen | 27.5 | 30.1 | 31.0 | 32.4 |
| funky drummer | 29.8 | 30.3 | 34.9 | 36.2 |
| keys | 49.7 | 56.3 | 57.5 | 58.2 |
| tines | 48.3 | 50.1 | 55.2 | 56.1 |
| pad | 44.1 | 61.7 | 41.7 | 52.9 |
| song | 48.7 | 58.8 | 42.3 | 56.9 |
| decay to silence | 29.1 | 59.9 | 48.4 | 55.9 |
| fade | 36.9 | 70.6 | 38.1 | 47.6 |
| noise (half scale) | 15.6 | 13.0 | 18.9 | 19.4 |
| stereo frames a sector | 504 | 600 | 448 | 448 |

The encoder tries both predictors with the maps from 6 below to 1 above libsac's pick: the same results as all 128
tries. Full-scale noise is DD4's worst (10 dB: steps past its largest map). Decoding on the FM-1, a stereo frame: IMA
542 ns, QOA 528 ns, DD4 135 ns. Packing 60 s of stereo on the FM-1: 77 s (IMA 32 s).

The real cost was elsewhere: cs_play took 1800 ns a frame fetching frame by frame (a tile found, the loop's modulo, for
each of two frames). Now a block of 32 frames is decoded at a time into the ring's last sector and played straight from
it: 490 ns a frame. 9 voices went from 86 % of the render to 58 %. DD4 rings are 6 KB (11 sectors, 112 ms; 4 KB ran dry
from short reads). One track allowed 16 voices, chromatic keys up from the file's pitch, 8 s each:

| Voices | render load | moved | dry |
| --- | --- | --- | --- |
| 11 | 65 % | 685 KB/s | 0 |
| 13 | 71 % | 871 KB/s | 0 |
| 14 | 84 % | 551 KB/s | 3.0M frames |

13 stereo DD4 voices clean; at 14 the card's speed and the CPU run out together.

**Slices** (2026-12-05, later). A 60 s stereo DD4 file in 16 slices, gate 3 %, played a slice every 125 ms from the
Engine page:

- With 40 ms kept at each slice start: dry at most slices. A read from a new place took 20 to 60 ms (and the first
  after a pause, up to 72 ms).
- With 80 ms kept and the screen put off below 60 ms ready: 64 slices in a row, no dry frame (worst read 100 ms).
- The same slices from a page that doesn't move (Envelope) were clean with 40 ms: the slice page's drawing slows the
  reads.
- One slice voice costs 10 % of the render, a sample voice 7 %. Ten slices sounding at once (gate 100 %, 3.75 s each)
  take the render to 88 % and starve the main loop: dry.

- Four files (2026-12-23), mono DD4 breaks in 16 slices, each track a slice every 16th at 112 BPM, all four at once. When
  each slot took the longest starts that fitted at its turn, they kept 80, 60, 40 and 40 ms, the fourth only 8 of its
  starts: 38,000 to 62,000 dry frames every four bars. With one length for all (`csc_fair`: 50, 50, 50 and 40 ms, every
  start kept): none, on the Song page and on the slice track's. All at 40 ms: none either, so 40 ms is enough since the
  packed files and the later fixes. The load was the same, 50 %. Three more sectors of flash changed nothing.

**Tulle** (2026-12-05, night). The 60 s stereo DD4 file, position 50 %, spray 24 %, scanning, 64 ms grains at 29 a
second: one, three notes, and the position turned four times while three sound: no dry frame. A note costs about
8.8 % of a core (cs_win 2.1 % of it, 470 ns a frame read: one DD4 block decoded per 32 frames, the tile found
directly, the next block's first frame read from its header).

Later the same evening the card read slower in every test, the last commit's build too: 10 sample voices that had
been clean (3 ms reads) ran dry (12 ms reads, one retry of about 215 ms a run), at 12 MHz with no CRC errors. With
nothing drawn while streaming: 7.5 ms reads, no retry, still dry. Not explained yet: the card itself (its own
housekeeping after the packed copies were written?) or the board.

**A song, flash against card** (2026-12-06). The jungle demo (`tools/demos/jungle.xy`: the amen and think breaks
on two slice tracks, 16 slices each, with sub, reese, pad, stabs, siren), its whole song (51 s), the breaks as
44.1 kHz mono files on the card. Two builds that differ only in CSE_WHOLE_KB: 64 (both breaks kept whole in flash:
no card read) and 0 (both streamed):

| breaks | load, mean | load, worst second | slowest block | slice engine | card | dry |
|---|---|---|---|---|---|---|
| DD4, kept whole in flash | 59.0 % | 69.9 % | 86 % | 7.8 % | 0 reads | 0 |
| DD4, streamed | 55.8 % | 67.2 % | 81 % | 7.9 % | 753 reads, 3.3 MB | 0 |
| 16-bit, streamed | 52.9 % | 62.3 % | 76 % | 8.3 % | 2443 reads, 7.1 MB | 128832 frames |

Streaming costs the render nothing measurable (the song's load differs between runs by its other tracks). The
16-bit run ran dry because its slice starts did not fit: 40 ms of 16-bit mono is 3.5 KB, a sector a slice, 32 for
the two breaks, with 31 free (the write answered CSE_E_FULL; 15 starts kept). A slice without its start waits for
the card at every hit.

Tulle on the think break (2.1 s mono), one voice (the track is legato), spray 24 %, scanning, size 60, density 100:
13.5 % with the break kept whole in flash, 13.7 % streamed as DD4, 13.4 % streamed as 16-bit; no dry frame. The card
adds about 0.2 points: the cost is tulle's grains. (One xrun in the flash and 16-bit runs: a flash write while the
notes sounded, the slice-starts write or the autosave after the test's own settings; neither waits for sound that
doesn't come from the card.)

Next (the user, 2026-12-05: all of them): reads in SPI1's interrupt (`sd_read_ahead`), so the card streams while the
main loop draws; packed samples on the card, lossless and 4:1 ADPCM, chosen per sample.

**The kit streaming** (2026-12-06). A kit key on the sample model, a 60 s 16-bit stereo file: it played on past its
start, steadily for 6 s (1.1 MB read). Hit after hit against the sample engine on the same file, one stream at a time:

- The sample engine: no dry frame in 12 hits.
- The kit: none in 6 of 10 hits; the others 352 to 1792 dry frames, mid-stream, where a slow read (45 to 100 ms)
  outlasted the ring (2048 frames, 46 ms of 16-bit stereo; 8 blocks instead didn't settle it). The kit's runs saw
  slower worst reads than the sample engine's (60 to 98 ms against 3 to 6 ms, mostly): not explained yet.
- A track's random (TP_S) or a key's moves the start too: on a long card sample a hit then starts where nothing is kept
  in flash, and waits for the card (352 dry frames a hit, the first read).
- Holding the screen until a stream's first read lands (cs_lead) changed nothing here; the screen's lead at 100 ms
  instead kept it off for its 250 ms at most and then let a ring run dry (a 16-bit stereo ring holds 93 ms or less).

**The screen and the card** (2026-12-06, later). The kit's slow reads were the screen's: they came only while the kit's
Engine page was shown (its pads redraw every frame while a key sounds; the sample engine's page stays still). Every
LCD access ends the card's open read (`sd_bus_lend`), and a frame holds the card off for 15 to 35 ms. (The worst
"reads" of 60 to 98 ms were whole reads timed across such waits; the card itself starts a read in 1 to 5 ms, measured
below.) Three changes:

- While a card sample sounds the screen draws 10 times a second at most (`CS_SCREEN_EVERY_MS` 100), and only when
  every stream has ready 60 ms, or 3/4 of what its ring holds when that is less (`cs_lead`; a 46 ms ring was never
  60 ms ahead, so the screen waited its 250 ms and then drew wherever the ring was).
- A stereo file that is not DD4 gets an 8-block ring (`CS_RING_ST`, 16 KB, 93 ms, like a mono one's), 4 blocks when
  the pool has no room.
- A stream reads a quarter of its ring at a time (at least 4 sectors, at most `CS_RUN_MIN` 16) unless it is short of
  `CS_URGENT_MS`: a hit's 1.5 s took 65 reads of 4 KB instead of 128 of 2 KB (half the ring ran dry in the timing
  model, `tests/host/cstream_test.c`, 2 voices on 16 KB rings).

Kit hit after sample hit, the kit page shown, 8 each: no dry frame in either; the kit's worst read 20 to 26 ms (was 60
to 98). Over the jungle song with a second 16-bit stereo stream (track 7, the sample engine on the same 60 s file):
each alone has no dry frame, both together run dry (1 to 8 thousand frames in 1.5 s, the HOME page or the kit's), the
main loop's worst gap 23 to 41 ms. Two 16-bit stereo streams (350 KB/s) are past this card at its 12 MHz with the
song's work; one is not.

Measured on the FM-1 the same day (temporary counters, then taken out), the kit's 60 s file over the song:

- The first block of a read: 1 ms where the last read ended, 1.5 to 5 ms at a new place, 5.5 ms (12 at worst) where
  the screen's frame ended the read.
- A frame: 15 to 22 ms (34 at worst), 57 KB to the panel, about 9 ms of it waiting for the panel's transfer, the rest
  drawing. Running the pump between a frame's strips would win the drawing time but add a 5 ms start for each strip:
  little, so not done.
- The main loop passes about 800 times a second over the song, under one sector a pass on average: the pump is not
  starved.
- The stream running dry is track 7's (the sample engine), mostly mid-note, not the kit's. The song's notes on it sit
  about two octaves above the sample's root: during a note it reads the file 3 to 4 times as fast as its own rate
  (138 000 to 185 000 frames a second, 550 to 740 KB/s of 16-bit stereo; the song alone averages 180 KB/s only
  because the notes are short). An octave up, 6 to 8 times (1.2 to 1.4 MB/s): past this card at 12 MHz.
- A note's start: the card's first frames land 6 to 7 ms after it (24 at worst); its start in flash (1920 frames)
  lasts 10 to 14 ms at 3 to 4 times the rate, 5 to 7 ms at 6 to 8: a few hundred dry frames a start, the rest
  mid-note.
- Two streams near their own rate over the song (track 7 two octaves down) have no dry frame: 6 of 6 kit hits.
- A ring twice as long for a voice faster than its file (32 KB) never took (the pool had no 16 blocks in a row); a
  longer ring would not help a rate the card can't keep up with anyway. What would: a half-rate (or quarter-rate)
  copy on the card for notes well above the root, like a mipmap, which also aliases less.

## High Speed and the read bench (2026-12-10)

The user's FM-1 with the m-card (Lexar 32 GB SDHC), measured with a test build's bench (`FM1B_SD_PROF=1
FM1B_SD_CHECK=1 ./build.sh --card --dev`, then `tools/card_stat.py bench seq|rand K N [multi]`) and the Voices page.

- **The clock.** At default speed the card's data comes out on SCK's falling edge and SPI1 reads it on the next
  rising one: half a period, so 15 MHz failed and 12 gave CRC errors under audio load (falling to 10). fm1-base now
  puts the card in High Speed (CMD6) when it offers it: its data on the rising edge, a whole period. The Lexar takes
  it and reads 20 MHz with no CRC error, nor a wrong block, under load. In one run under load 20 MHz gave garbled start
  tokens (115 in 90 s; none in five other runs, none at 15 or 12): a garbled token now counts as a damaged block, and
  16 in a minute step the clock down (fm1-base sd.c sd_slower).
- **Driving SCK hard** (`sd_sck_hd`) changed nothing: 15 MHz still failed at default speed.
- **A read's parts at 20 MHz, at rest:** the command 12 us; the first block's wait (the card's access) 0.15-0.3 ms,
  a random place 0.1 ms more than the next sector; one byte between blocks; a block's DMA 275 us where the clock
  alone is 205 (SPI1's DMA leaves gaps); its CRC16 by table 25-40 us. The chip's CRC unit (0x13500) gave other sums
  and saved ~7 us: not used.

| Reads, at rest | 1 sector | 4 | 8 | 16 | 32 |
| --- | --- | --- | --- | --- | --- |
| one after another | 957 KB/s | 1381 | 1482 | 1541 | 1588 |
| at random places | 782 KB/s | 1269 | 1414 | 1520 | |

- **Random reads are cheap on this card:** tulle's grains and slice starts lose little to the places they jump to.
- **Under the song's render** a block takes 400-550 us: the render interrupt runs between blocks and the bus waits.
  16 sectors a read then gives 865 KB/s. One DMA for every block after the first token (the blocks found in the
  buffer afterwards, `multi`) keeps the bus going through the interrupt: 1364 KB/s (1692 at rest); at 4 sectors a
  read it gains little (880 to 943). Not built into the pump: it needs a buffer of 16 sectors (four pool blocks, a
  card voice's rings) and packed voices don't need the bandwidth.
- **What limits card voices.** The card has bandwidth to spare (a DD4 mono note reads ~25 KB/s, a stereo one ~50),
  but the pump delivers it only between the main loop's other work, in passes up to 82 ms apart (the screen's
  frames): a fast note's ring drains meanwhile. The budget (`CS_CARD_BUDGET`, 14 channels) stands for that. Counting a
  DD4 note at 0.4 of a 16-bit one let 2.6 times the data through over the song (track 1 on the 4.6 MB break, 3 min)
  and ran 140k frames dry where the old count ran none: kept at 1 (`CS_DD4_COST`). What does hold: DD4 rings sized to
  190 ms of their note (`CS_RING_MS`: 3 blocks for a mono note at its rate instead of 5, 5 for a stereo one, up to 8
  fast; down to 2 rather than a note cut when the pool is short): the same song 0 dry, as with 5 blocks, and the pool's
  blocks go further. More card voices would need the pump to read during the main loop's long passes (the screen's
  frames), or reads that go on without it (one DMA a read, read ahead).
- **Long stalls** (a read of ~300 ms, the card silent) came only in runs with the read check reading nonstop beside
  the song; in plain play the longest read was 10-12 ms.

## A USB drive as the card (2026-12-11)

USB PORT (in SETTINGS, on every GLO page's SEL list) chooses the m-card (standard) or a USB drive (host) (a stick or a card reader on an OTG cable that powers it; fm1-base
`usb_drive`, base/docs/SD.md). The choice is the FM-1's own setting (`proj.rsv[3]` `DRIVE_USB`). The FM-1 always
starts as a computer's device, so the installer and the card files work; with CARD on the USB drive and no computer
after 3 s, the port becomes the drive's host (app.c `drive_poll`). A drive found reads its files as a card at boot;
pulled, its samples go silent until it is back. The card build's RAM spare went from 1656 B to 1000 B for it.

The USB drive's reads wait on the main loop, as the m-card's do: a block's eight 64-byte packets. How fast it streams
and what it costs the main loop is not measured yet. If the pump starves, the next step is reads that move in the USB
interrupt; USB doesn't share SPI1 with the screen, so those could go on while it draws. Tests: tests/card/drive.xy.

If they're needed, reads in the USB interrupt (not built; from the AC79 SDK's apps/common/usb/usb_host_config.c):
the controller's interrupt is index 9 (IRQ_USB_CTRL_IDX; 8 is SOF), with per-endpoint enables in the SIE's
INTRRX1E / INTRTX1E (the SDK's handler reads INTRUSB/INTRTX/INTRRX, masks them with the enables and calls each
endpoint's handler). fm1-base attaches a vector the way sd_ahead.h does SPI1's (fm1_irq_attach at boot, before the
guard locks the vectors). The plan: EP1's RX enable on only while a mass-storage session reads; the handler takes a
packet, points the DMA at the next 64 bytes of a ring of blocks and asks for the next packet, a few blocks ahead of
plat_sd_read_next, as the m-card's read-ahead does; the CBW and CSW stay the main loop's. Device mode keeps polling
(its enables stay off). What to measure first tonight: tools/card_stat.py bench seq 16 64, bench rand 1 64, then
stat while samples play (the USB drive line: the longest block held the loop, the longest first packet).

Later, USB audio through the same host: MDJ's patch also plays to a USB Audio Class 1.0 dongle (left out of the
port), and sampling from a USB microphone or interface would be the same stream inward (48 kHz stereo 16-bit is ~192
KB/s, within full speed). A drive and an audio device at once need two devices behind a hub, which the host does not
run yet; recording straight to the drive needs batched writes (now a WRITE(10) a block).

## What the first card must measure

1. `fm1-base/examples/sd` on the FM-1 with the board: the clock it settles on, DMA, CRC errors, the speed test.
2. The time from a read's command to its first block, and its cost per read (the model's 300 us).
3. LOOM-8's main loop's longest stall: a save, a project load, a screen change. Can the pump run between a save's
   erase steps? A shorter stall means shorter heads and rings.
4. Then the model's numbers put in, and the head and ring sizes chosen from them.

## Next, in the simulator

1. Done: the card build (`./build.sh --card`), the start cache, card samples on the sample engine.
2. The browser: folders, names sorted a page at a time, preview, a sample's length, rate and channels; loading into
   a slot from it (`cse_load`).
3. The rest of the engines that read samples. Done: they play a card sample's start from flash (`smp_fill`), so the
   kit's sample model plays a hit kept whole; slices stream, each slice's start kept in flash. tulle's grains from a streamed
   window around their place. Next: the sample's picture (peaks kept in its entry; for now the picture
   shows the start alone, a long sample's every frame would hold the main loop up); a sequenced step's slice read
   ahead.
4. The breaks, the bowl's texture and user wavetables as files on the card.
5. Projects as files on the card (slots 2 and 3 now share the 12 sectors with slot 1).
6. Done: the screen put off while a stream runs short (`cs_lead`).
