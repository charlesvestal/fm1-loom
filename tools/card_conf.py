#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's card build (./build.sh --card: LOOM_CARD=1): fm1.toml's lines it changes, printed for fm1-base's conf_gen
(base/tools/build.py). Without LOOM_CARD it prints nothing: the standard build is fm1.toml as it is.

The card build (docs/card/STREAMING.md): fm1-base's SD card code (sd = true: FM1B_SD, which app.h keys the card's
flash map and the card code on), its own package (loom-card.fwsc, identity FM-1_16...), and the app area to 0xA0000:
the project pool's first 9 sectors for code (projects live on the card; slot 1 stays in flash as the working copy)."""
import os
import re
from pathlib import Path

if os.environ.get("LOOM_CARD") == "1":
    conf = (Path(__file__).resolve().parent.parent / "app" / "fm1.toml").read_text()
    o2 = re.search(r"^o2 = (\[[^\]]*\])", conf, re.M)[1]
    print('name = "loom-card"')
    print('id_prefix = "FM-1_16"')
    print('usb_product = "LOOM-8 card FM-1"')
    print("sd = true")
    # crash records not kept across power-offs (fm1-base crash_history, off by default): its 2.2 KB of flash for the
    # card sample folder (app/clib.c, 2026-12-06); the crash screen stays
    print("crash_history = false")
    # the card at 10 MHz (fm1-base's steps 20, 15, 10, 5: 10 where 15 fails): the user's Lexar 32 GB gave a CRC error or
    # two a second at 12 MHz (sd_clock_fine) under load, none at 10 (2026-12-06). LOOM_SD_FINE=1: 12 MHz, to measure
    if os.environ.get("LOOM_SD_FINE") == "1":
        print("sd_clock_fine = true")
    print("sd_read_ahead = 16")           # (the pump's blocks taken in SPI1's interrupt: card.c; 8.7 KB, EFX_NB)
    print("app_end = 0xA0000")
    print("o2 = " + o2.rstrip("]").rstrip() + ', "dsp/cstream.c", "dsp/dd4enc.c"]')
    if os.environ.get("LOOM_TRK_VOICES"):  # (a measuring build: one track's voices, to count card voices)
        print('o2_cflags = ["-DNVOICE_TRK=%d"]' % int(os.environ["LOOM_TRK_VOICES"]))
