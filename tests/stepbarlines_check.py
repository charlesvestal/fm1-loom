#!/usr/bin/env python3
"""Check where bar lines appear on the Steps grid in the host screenshots."""

import sys
from pathlib import Path

from PIL import Image


out = Path(sys.argv[1])


def shot(name):
    with Image.open(out / f"bars_{name}.png") as src:
        return src.convert("RGB")


ink = shot("aligned").getpixel((2, 55))
# Rows 44/94 are above the cells; rows 55/105 run through the gutters.
# Lines and ticks are two pixels wide. The top row of page 2 has only eight active steps.
expected = {
    "aligned": ((), (2, 118), (), (2, 118)),
    "fractional": ((95, 188), (2,), (49, 142), ()),
    "three_four": ((), (2, 89, 176), (), (31, 118, 205)),
    "page_two": ((26, 95, 165), (), (), ()),
}
for name, rows in expected.items():
    im = shot(name)
    for y, starts in zip((44, 55, 94, 105), rows):
        actual = [x for x in range(234) if im.getpixel((x, y)) == ink]
        want = [x for start in starts for x in (start, start + 1)]
        if actual != want:
            raise SystemExit(f"{name}, y={y}: expected bar pixels {want}, got {actual}")
print("Steps bar lines: aligned, fractional, 3/4, and page 2")
