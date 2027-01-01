#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's pages drawn again when what they show changes, as tests/scenarios/redraw.xy shot them: a page is drawn when a
hash of what it shows changes, so each NAME_a (the screen at rest after one change) is the same picture as its NAME_b (all
of it drawn afresh). Then two that move: a MOD pattern of 256 steps has its playhead at another column at each of five
steps, and the pump's record on a page just opened has no dip longer than a few columns.
  tests/redraw_check.py DIR"""
import sys
from pathlib import Path
from PIL import Image, ImageChops

PAIRS = ("mute", "hold", "debug", "table", "conductor", "missing", "name", "weavenum", "voices", "weavestep", "bar")
MAIN = (0, 20, 240, 150)        # the page's own picture (under the header, over the knobs)
TOP = 38                        # the pump's line without a duck
DIP = 8                         # columns a dip may have at most, so soon after the page opened


def main(d):
    fails = []

    def pic(name):
        return Image.open(f"{d}/{name}.png").convert("RGB")

    for name in PAIRS:
        diff = ImageChops.difference(pic(name + "_a"), pic(name + "_b"))
        if name == "debug":         # (its first line is the computer's own load, another number at any moment)
            diff.paste((0, 0, 0), (0, 20, 240, 39))
        box = diff.getbbox()
        print(f"redraw: {name}: {'as drawn afresh' if not box else f'old in {box}'}")
        if box:
            fails.append(f"{name}: not drawn again in {box}")
    steps = [pic(f"modstep_{i}").crop(MAIN) for i in range(1, 6)]
    still = [i + 1 for i in range(4) if steps[i].tobytes() == steps[i + 1].tobytes()]
    print(f"redraw: modstep: the playhead stood still after {still or 'none'} of the shots 1..4")
    if still:
        fails.append(f"modstep: the playhead stood still after shots {still}")
    im = pic("pump")
    ink = im.getpixel((20, TOP))
    dip = sum(1 for x in range(232) if im.getpixel((x, TOP)) != ink)
    print(f"redraw: pump: a dip of {dip} columns")
    if dip > DIP:
        fails.append(f"pump: a dip of {dip} columns, at most {DIP}")
    for f in fails:
        print("  FAIL", f)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
