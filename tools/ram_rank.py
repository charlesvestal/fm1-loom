#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Which functions to run from RAM (tools/ram_far.py RAM_FAR): those of a profile, by the time they wait for their code
for each byte they are long.

  python3 tools/ram_rank.py PROFILE LOOM.elf [LEAST]

PROFILE: what an FM-1 measured, for each song a line '== name' and then a line a function:
  out_voice   calls   90.6    5.27 %  code  0.66  data  0.47  work  953
of which 'code' is read: the first core's wait for code, in percent of a block. LOOM.elf: a build's (app/build), for the
sizes and for what is in RAM already. LEAST: the least worth listing, cycles a byte (default 8).

The order is the mean of the songs. What renders voices (BOTH) counts twice: both cores run it and share the voices, so
the second waits about as long. What only runs while a computer takes the USB audio input's ten channels (TAPS) counts
half. Take from the top until 1.5 KB of SRAM is left in the smaller build (the SD card's), build both, and measure again:
a function in RAM leaves its room in the cache to the others, so the order of the rest changes."""
import re
import subprocess
import sys
from pathlib import Path

BLOCK = 2089796                            # a block's cycles: 256 frames at 44.1 kHz, 360 MHz
BOTH = set("""out_voice lfo_wave_value wrap1 flt_channel smp_get smp_play smp_play_h smp_cut_at smp_fill_h ima_span ima_run
    slc_find slc_bounds slc_run slc_prep tt_prep tt_run tt_iv lc_prep lc_run cn_prep cn_run wt_prep wt_run organ_prep
    organ_run organ_want vo_run rayon_prep rayon_run knit_osc_add_s knit_hp bus_out voice_chunk voice_samples voice_render
    synth_render_on""".split())
TAPS = {"tap_voice", "tap_drum", "tap_c2"}


def main(profile, elf, least=8.0):
    songs, waits = 0, {}
    for ln in Path(profile).read_text().splitlines():
        songs += ln.startswith("== ")
        m = re.match(r"(\S+)\s+calls\s.*?%\s+code\s+([\d.]+)", ln)
        if m:
            waits[m[1]] = waits.get(m[1], 0.0) + float(m[2])
    nm = Path.home() / ".pi32v2-llvm" / "current" / "bin" / "llvm-nm"
    sizes = {}
    for ln in subprocess.run([str(nm), "-S", elf], capture_output=True, text=True, check=True).stdout.splitlines():
        f = ln.split()
        if len(f) == 4 and f[2] in "tT":
            sizes[f[3]] = (int(f[1], 16), int(f[0], 16) < 0x02000000)
    rows = []
    for name, w in waits.items():
        if name in sizes:
            size, ram = sizes[name]
            part = w / songs * (2.0 if name in BOTH else 0.5 if name in TAPS else 1.0)
            rows.append((part * BLOCK / 100.0 / size, name, size, part, ram))
    total = 0
    print("cycles a byte  function               bytes  % of a block  bytes in all")
    for per, name, size, part, ram in sorted(rows, reverse=True):
        if per < least:
            break
        total += 0 if ram else size
        print(f"{per:13.1f}  {name:20s} {size:7d} {part:13.2f}  {'in RAM' if ram else total}")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], *map(float, sys.argv[3:4]))
