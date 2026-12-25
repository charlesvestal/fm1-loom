#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's card build (./build.sh --card: LOOM_CARD=1): fm1.toml's lines it changes, printed for fm1-base's conf_gen
(base/tools/build.py). Without LOOM_CARD it prints nothing: the standard build is fm1.toml as it is.

The card build (docs/card/STREAMING.md): fm1-base's SD card code (sd = true: FM1B_SD, which app.h keys the card's
flash map and the card code on), its own package (loom-card.fwsc, identity FM-1_16...), and the app area to 0xB3000:
the project pool's first 10 sectors and the 909 cymbals' 72 KB of the resource region for code (the open project in
the flash, the others on the card: app/lproj.c; the cymbals packed files on the card, kept whole in the sample cache
while a kit uses them: app/lcard.c)."""
import os

from card_identity import CARD_ID

if os.environ.get("LOOM_CARD") == "1":
    print('name = "loom-card"')
    print('id_prefix = "%s"' % CARD_ID)
    print('usb_product = "LOOM-8 SD FM-1"')
    print("sd = true")
    # crash records not kept across power-offs (fm1-base crash_history, off by default): its 2.2 KB of flash for the
    # card sample folder (fm1-base lib/cards/clib.c, 2026-12-06); the crash screen stays
    print("crash_history = %s" % ("true" if os.environ.get("LOOM_CRASH_HIST") == "1" else "false"))   # (LOOM_CRASH_HIST=1: a
    # test build that keeps them, to read a crash after a power-off)
    # the card at 10 MHz (fm1-base's steps 20, 15, 10, 5: 10 where 15 fails): the user's Lexar 32 GB gave a CRC error or
    # two a second at 12 MHz (sd_clock_fine) under load, none at 10 (2026-12-06). LOOM_SD_FINE=1: 12 MHz, to measure
    if os.environ.get("LOOM_SD_FINE") == "1":
        print("sd_clock_fine = true")
    # no read ahead in SPI1's interrupt (fm1-base sd_read_ahead): with it, the user's FM-1 gave garbage tokens, retries
    # and pops in a streamed slice track that no dry frame counted; without it none, worst read 11 ms (2026-12-07).
    # LOOM_SD_AHEAD=N: N blocks ahead, to find out why
    if os.environ.get("LOOM_SD_AHEAD"):
        print("sd_read_ahead = %d" % int(os.environ["LOOM_SD_AHEAD"]))
    # the app area's end: what the code needs and ~8 KB (a package holds 0x5044 B more than its image); the sectors up
    # to the resource region at 0xB3000 are the card's start cache's too (app/lcard.c LC_WIN2): a release leaves the
    # diagnostics out (app/diag.h), 6 sectors (8 until 2026-12-12: one to the USB MIDI host, one on 2026-12-13 to the
    # steps' moves, AUDITION and MIDI in on time); a development build 5
    print("app_end = %s" % ("0xAD000" if os.environ.get("LOOM_RELEASE") == "1" else "0xAE000"))
    # the resource region without the 909 cymbals (their files on the card: tools/factory_files.py)
    print('resources_what = "the jacquard wavetables and the large text"')
    print("resources_base = 0xB3000")     # (app.h's second APP_RES_BASE)
    # card samples from fm1-base (lib/cards, docs/CARD-SAMPLES.md): the folder /samples, its files by name, a number
    # a project's sample (LOOM-8's user slots: smp_factory() + j), copies at lower rates for notes pitched up
    print("card_samples = true")
    print("card_lower_rates = true")
    # the factory rows as files on the card (CS_DIR/FACTORY, tools/factory_files.py): numbers 32.. (app/lcard.c)
    # (and the 909 cymbals: three rows the sample knob never shows); then the multisample engine's regions, lean (only
    # their start in flash: app/lmulti.c, synth.h MS_NREG)
    print("card_fixed = %d" % (20 + 48))
    print("card_lean = 48")
    # the card's files over USB (fm1-base device/files.c): the installer writes the factory files with it
    print("card_files = true")
    print("mapps = true")                       # RECORD SAMPLE: the sampler m-app and back (fm1-base lib/mapp.h)
    # a USB stick or card reader as the card (Setup's CARD; fm1-base usb_drive, felucca-bsp's mass-storage host): the
    # port a host while it is chosen. LOOM_USB_DRIVE=0: a build without it
    if os.environ.get("LOOM_USB_DRIVE", "1") != "0":
        print("usb_drive = true")
        if os.environ.get("LOOM_BLE_REMOTE") == "1":
            # a test build driven over Bluetooth while the USB port is the drive's (fm1-base ble_remote: fm1_remote.py,
            # card_stat.py --port on the FM-1's Bluetooth MIDI port); its frame buffer from the SRAM's margin
            print("ble_remote = true")
            print("pool_spare = 200")
        else:
            # the SRAM's margin (fm1.toml's 1656): 156 B to base's card counters, 500 B to the USB drive (the host,
            # its configuration buffer, the drive's state; 2026-12-11), 400 B to MIDI in on time and AUDITION (2026-12-13)
            print("pool_spare = 600")
    else:
        print("pool_spare = 1500")                  # (156 B to base's card counters)
    # samples taken while others play, a step a pass (fm1-base card_bg: lib/cards/cards.h CS_BG). LOOM_CS_BG=0: off, each
    # take whole at once (the streams wait)
    if os.environ.get("LOOM_CS_BG") != "0":
        print("card_bg = true")
    # the sequencer for size (fm1-base os: -Os of the o2 units): 2.4 KB of flash, so the Bluetooth build fits with the USB
    # drive. On the FM-1 (2026-12-11, a slice project playing, 30 s each): seq 5.3 % of the render's budget at -Os, 5.5 %
    # at -O2, the whole render 46.2 / 46.7 %, the worst blocks alike. LOOM_SEQ_O2=1: as the standard build
    if os.environ.get("LOOM_SEQ_O2") != "1":
        print('os = ["seq/pattern.c", "seq/seq.c"]')
    o2 = []
    if os.environ.get("LOOM_TRK_VOICES"):  # (a measuring build: one track's voices, to count card voices)
        o2.append("-DNVOICE_TRK=%d" % int(os.environ["LOOM_TRK_VOICES"]))
    if os.environ.get("LOOM_RING_DD4"):    # (a measuring build: every DD4 ring's blocks fixed, mono and stereo; else
                                           # each sized to hold CS_RING_MS of its note, app/dsp/synth.c)
        o2 += ["-DCS_RING_DD4=%d" % int(os.environ["LOOM_RING_DD4"]), "-DCS_RING_DD4_FIXED=1"]
    if os.environ.get("LOOM_DD4_COST"):    # (a measuring build: a DD4 note's share of the card's budget)
        o2.append("-DCS_DD4_COST=%sf" % float(os.environ["LOOM_DD4_COST"]))
    if os.environ.get("LOOM_RING_TL"):     # (a measuring build: tulle's ring's blocks)
        o2.append("-DCS_RING_TL=%d" % int(os.environ["LOOM_RING_TL"]))
    if o2:
        print("o2_cflags = [%s]" % ", ".join('"%s"' % f for f in o2))
