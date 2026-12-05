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

- **Its head**, the first 100 ms or so as 16-bit frames, kept in flash, which the audio interrupt can read at any
  time. A note starts at once from it.
- **A ring** in RAM, filled from the card by the main loop while the head plays, and then ahead of the voice.

The card shares the screen's SPI bus, so only the main loop reads it, between the screen's transfers. The audio
interrupt never waits: a frame not there yet plays as silence and is counted (a dry frame).

| Part | Where | What |
| --- | --- | --- |
| `app/dsp/cstream.c` | the audio render (either core) | a voice's frames from the head or the ring, at any pitch (forward), loops, mono or stereo |
| `app/card.c` | the main loop | a WAV's header (8, 16, 24, 32-bit PCM, 32-bit float; a smpl loop); its sectors from FatFs's fast seek, so a stream never reads the FAT; its head; the pump that fills the rings, the most urgent first |
| `tests/host/cstream_test.c` | the computer | the checks, and a model of the FM-1's time |

A file in more than 12 pieces on the card is refused for now (`CS_E_FRAG`). A copy into one contiguous file
(`f_expand`) would fix it.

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

## What the first card must measure

1. `fm1-base/examples/sd` on the FM-1 with the board: the clock it settles on, DMA, CRC errors, the speed test.
2. The time from a read's command to its first block, and its cost per read (the model's 300 us).
3. LOOM-8's main loop's longest stall: a save, a project load, a screen change. Can the pump run between a save's
   erase steps? A shorter stall means shorter heads and rings.
4. Then the model's numbers put in, and the head and ring sizes chosen from them.

## Next, in the simulator

1. The card build: `./build.sh --card` (`FM1B_SD=1`, a package of its own), with projects on the card and the project
   pool's flash for code (`app_end` up).
2. The sampler: a sample slot that is a card file; stereo through the voice (pan as balance); rings from `efx_pool`;
   the pump in the main loop, the screen put off while a stream is short.
3. Heads in flash: the user bank's windows as a cache of heads and of whole short samples.
4. The browser: folders, names sorted a page at a time, preview, a sample's length, rate and channels.
