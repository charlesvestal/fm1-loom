# USB drive speed: handoff (2026-12-12)

Goal for this session: make the USB drive at least as fast as the m-card, so a six-finger chord on a long sample plays
without dropouts. The user wants it fixed today.

## Where things stand

The FM-1 runs the Bluetooth test build with the drive's counters (`build/usbdrive-ble-remote.fwsc`, built with
`LOOM_BLE_REMOTE=1 LOOM_CRASH_HIST=1 FM1B_UD_PROF=1 ./build.sh --card`). The FM-1 is on the drive, so drive it over
Bluetooth: start the bridge from fm1-xy-mcard with
`/private/tmp/claude-501/s/706651061043/scratchpad/blevenv/bin/python base/tools/fm1_ble_bridge.py --name "FM-1"`
(it may still be running from the last session; it exits when the FM-1 goes off, so wrap it in a loop). Then use
`FM1_PORT="FM-1 BLE" tools/card_stat.py stat|watch N` and `base/tools/fm1_remote.py --port "FM-1 BLE" screen`.
To install a build, the user sets CARD to m-card and plugs the FM-1 into the Mac (port "LOOM-8 card FM-1"); check
`~/.fm1-device-lock`, tell the "M card Wi-Fi sample sharing" session, take the lock, `base/tools/fm1_install.py
build/usbdrive-ble-remote.fwsc --yes --port "LOOM-8 card"`, release the lock.

Passed on the FM-1 today: start with the drive in (about 3 s, was 7.5 s), one long sample streams clean, a sample
loaded while playing, the drive pulled and plugged in again while playing, save and reload a spare slot.

Fails: a six-finger chord on a long sample (packed or not) runs dry.

## What the measurements say

- LOOM-8 SD builds without `sd_read_ahead`, so `lib/cards/card.c` uses the plain pump (`fill`, the `#if
  !FM1B_SD_AHEAD` branch): each read is `plat_sd_read(lba, cs_buf, k)` with k at most `cs_bn` = CS_BOUNCE = 4
  sectors. On the drive that is one blocking READ(10) of 4 blocks (`device/usbdisk.c` ud_io), CBW and CSW included.
- The FM-1 during the chord: about 70-90 reads a second, every one exactly 2 KB, mean about 10 ms (worst 23-40 ms),
  so about 150-200 KB/s. The drive's counters agree: one command per read. Loop gaps 130-250 ms; dry in bursts at
  new notes. No background job runs meanwhile (`jobs:` all -1).
- The m-card does about 330-400 KB/s with the same 4-sector reads (2026-12-09 note at `cs_bounce` in card.c).
- Six voices at those pitches need about 350 KB/s packed (DD4), over 1 MB/s from a 16-bit WAV.
- The drive's bench at its start on 2026-12-11 (FM1B_SD_PROF build, nothing playing): 828 KB/s reading 16 blocks a
  command, 438 KB/s one block a command (m-card High Speed: 1563 / 796). So bigger reads alone should help a lot:
  step 3 below may be the cheapest win; try it before the bsp work.
- The 10 ms is wall time in the main loop, with the render's interrupts taking their share; a 1-block command at the
  card's start measured about 1.1 ms.

## Why the drive is slow (to confirm)

`bsp/chip/usb_host.c` reads one 64-byte packet per request: `usb_msc_rx_req` (address, index, DMA buffer, ReqPkt),
then `usb_msc_rx_poll` until RxPktRdy, copy if bounced, release, and again. Eight round trips per 512-byte block, each
through `sie_rd` / `sie_wr`. USB full speed allows about 1 MB/s.

## Next steps

1. Measure the per-packet and per-command time on the FM-1. `FM1B_UD_PROF` only keeps counts and maxima (UDS_HOLD,
   UDS_WAIT, stream path only; the plain pump uses ud_io, so those read 0). Add a sum of ud_io time and blocks, or
   time one READ(10) of 1, 4 and 16 blocks at drive start (the old `ud_bench` is under FM1B_SD_PROF, which overflows
   RAM by 8.6 KB in the Bluetooth build; the test build has exactly its 200 B spare left).
2. Faster packets in the bsp: check whether JieLi's controller can request several packets in a row (auto-request,
   or a multi-packet receive into the DMA buffer; look at the AC79 SDK's USB host code for how it reads bulk IN),
   and drop per-packet work (address and index set once per transfer, no bounce when the buffer is in main SRAM).
3. Bigger reads on the drive only: give the pump an 8 KB buffer through `cs_bounce` when the card is the USB drive
   (LOOM-8 dropped its 16-sector buffer in 1601c8b because one stream's long read kept the others waiting on the
   m-card; on the drive the command cost dominates). RAM: borrow from the effects pool as c42414b did.
4. Then the chord again on the FM-1, and `sh tests/card/run.sh`.

## Also changed today (uncommitted, in base/)

- `host/plat_host.c`: `FM1B_HOST_USB_TIMING=2` really times the m-card as the drive now (it set 1 before, so the
  "drive timing" chord runs of 2026-12-11 were at m-card speed); a stream's first block on the drive is
  `FM1B_HOST_USB_FIRST_US` (1500) after its command, SD_E_BUSY until then (usbdisk.c's ud_read_next), and a command
  closed before its first block still costs its blocks.
- `device/usbdisk.c`, `tools/build.py`, `app/samples.c`: `FM1B_UD_PROF=1`, the USB drive's counters without the
  card's (36 B).
- The simulator never shows the chord's dropouts: its drive costs 600 us a command and 500 us a block, and its main
  loop isn't slowed by the render. A six-key chord scenario is in the scratchpad
  (`.../scratchpad/chord/`, 40 s sample on a 32 KB-cluster image `long32.img`); with
  `FM1B_HOST_LOOP_MS=30` it plays 4 voices clean.

## Answered for the user

- Packing a loaded WAV runs only when nothing plays; until then the slot plays the 16-bit WAV. The samples page
  already packs long WAVs to .csp when adding them, and has a button to pack the long WAVs on the card.
- Flashing over Bluetooth: no (the boot loader's update mode is USB only). Samples and card files over Bluetooth
  work in the test build, at about 10-20 KB/s.
- Multi-instruments don't appear because the drive has no .sfz files.

## Result (later on 2026-12-12)

Measured on the FM-1 during the chord (a probe timing each READ(10)'s parts): 0.9-2 ms for the first packet, then
about 250 us a packet (77 at the bench). The drive was not slow: the next packet was asked for only when the main
loop ran, and the render held the CPU. felucca-bsp f55feab: usb_msc_tick, called from TIMER5 every tick (nested in
the render), moves usb_msc_rx's packets too. After it: 170 us a packet, a 2 KB read 6.8 ms instead of 10.5, no
xruns; the user: "much much better". Committed locally (bsp branch usb-msc, base branch usb-drive), not pushed.

Still open: 170 us is a packet a tick or so (the tick is 100 us). Bigger reads on the drive (step 3) would save the
1.3 ms first-packet wait a command.

## Bigger reads on the drive (later still)

A probe counting the tick's looks showed packets arriving about 2 ticks apart in 4-sector reads at six places: the
drive answers slowly to short reads at many places. The pump now gets an 8 KB buffer (16 sectors a read) from the
effects pool while the USB drive is the card (synth.c synth_cs_rings, app.c drive_poll sets synth_cs_big), given back
when it is not; the m-card keeps 4 sectors. On the FM-1 during the chord: 8-9 sectors a read, ~8.5 ms each (about
500 KB/s while reading, was ~290), packets 1.3 ticks apart, no xruns; the user: "seems good". The dry frames left
come with main-loop passes over the DD4 ring's 193 ms (worst loop gap 209 ms, a 151 ms frame) and at note starts.
Not yet tried on the FM-1: switching CARD from the drive to the m-card while running (the buffer given back).

The plain card build (`./build.sh --card`) fails its 1000 B SRAM margin: 904 B before today, 872 B now.
