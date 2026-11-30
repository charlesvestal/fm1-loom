#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's slice engine picture with a sample's own slice points, as tests/scenarios/customslice.xy shot it: the
sample "cut" (points at 0, 1/8, 3/8, 1/2 and 3/4 of it) with slices at custom has its cuts at columns 25, 75, 100 and
150 of the picture's 200 (the stored points), before a key and while one is held, and again after a project saved with
it is loaded; "plain" (no points) at custom has eight even slices (cuts at 25, 50 .. 175).
A cut is a gap through the wave (pic_slice: a column of the background colour from the wave's top to its bottom, the
centre line of every other column), so a column is a cut where the centre rows are the background, one pixel wide.
  tests/customslice_check.py DIR"""
import sys
from PIL import Image

X0, W = 20, 200                 # the picture's left edge and width (pages.c pic_slice, drawn at x 20, 200 wide)
ROWS = range(98, 105)           # rows around the centre line of its wave, on the Engine page (the picture at y 90..112)
POINTS = [0, 8192, 24576, 32768, 49152]       # the test bank's "cut" (run_tests.sh, cuts-bank), out of 65536


def cuts(path):
    im = Image.open(path).convert("RGB")
    bg = im.getpixel((X0 // 2, ROWS[0]))      # (left of the picture: the page's background)
    return [x - X0 for x in range(X0, X0 + W) if all(im.getpixel((x, y)) == bg for y in ROWS)]


def main(d):
    own = [p * W // 65536 for p in POINTS[1:]]            # the firmware's cut: floor(f * n / 65536) of the width
    even = [k * W // 8 for k in range(1, 8)]
    want = (("custom_points", own), ("custom_playing", own), ("custom_loaded", own), ("custom_none", even))
    fails = []
    for name, exp in want:
        got = cuts(f"{d}/{name}.png")
        print(f"customslice: {name}: cuts at {got}")
        if got != exp:
            fails.append(f"{name}: cuts at {got}, want {exp}")
    for f in fails:
        print("  FAIL", f)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
