#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The Slices page's picture, and Engine's with the points edited as a note plays, in the simulator (silent), in regular
and large type: with 2, 5, 11 and 32 slices, the first, a middle and the last one selected, at x1, x4 and x16, stopped
and while a key is held with the points edited under it. In each screenshot the columns of the cuts' ticks, the selected
slice's start line, its dot and its shading, the tint of what plays (its own start and end, whatever its number is now), the line
where it plays (in it) the marks at the sides and (regular type) the waveform's height are those worked out here from the stored points, not by the firmware's
code.
  tests/slices_picture.py HOST DIR"""
import os
import subprocess
import sys
from PIL import Image

HOST, DIR = sys.argv[1], sys.argv[2]
X0, W = 8, 224
LONG = [k * 5900 + (k & 1) * 700 for k in range(11)]      # run_tests.sh, cuts-bank-sizes: "sea sunrise", 240,000 samples
CUT = [0, 8192, 24576, 32768, 49152]                      # cuts-bank: "cut", 16,384 samples
fails, checks = [], 0


def band(large):
    """the wave's top row and height on the screen"""
    return (27 + 24 + 21, 35) if large else (20 + 24 + 20, 70)


def view(pts, sel, zoom):
    """the whole sample's columns, the first one shown (pages.c: the start 84 to 139 columns in, by 56, but at the ends)"""
    vw = W * zoom
    s = pts[sel] * vw // 65536
    vx = max(0, s - 84)
    vx = min(vx, vw - W)
    return vw, vx - vx % 56


def check(name, what, got, want):
    global checks
    checks += 1
    if got != want:
        fails.append("%s: %s %s, want %s" % (name, what, got, want))


def loud(n):                                     # (the long one's and n100's: run_tests.sh, cuts-bank-sizes)
    return lambda i: 12000 * (1 + (i >> 14 & 3)) / 4 if i < n else -1


def look(name, large, pts, sel, zoom, play=None, wave=None):
    """sel None: the Engine page (no selection, x1). play: what plays, (its start, its end) as fractions"""
    im = Image.open("%s/%s.png" % (DIR, name)).convert("RGB")
    wy, wh = band(large)
    bg = im.getpixel((2, wy + 4))
    vw, vx = view(pts, sel, zoom) if sel is not None else (W, 0)
    cols = [f * vw // 65536 - vx for f in pts] + [vw - vx]
    row = [im.getpixel((X0 + x, wy + wh - 2)) for x in range(W)]           # through the lower ticks, below any wave
    mid = [im.getpixel((X0 + x, wy + wh - 5)) for x in range(W)]           # just above them
    text = im.getpixel((X0 + (cols[sel] if sel is not None else 2), wy + 2))       # (the dot)
    tall = [x for x in range(W) if all(im.getpixel((X0 + x, y)) == text for y in range(wy, wy + wh))]
    start = cols[sel] if sel is not None else None
    a = b = 0
    if play:
        a, b = play[0] * vw // 65536 - vx, (vw if play[1] == 65536 else play[1] * vw // 65536) - vx
    inside = lambda x, lo, hi: max(lo, 0) <= x < min(hi, W)
    # the position: a line in what plays; the start line where it should be
    lines = [x for x in tall if x != start]
    if sel is not None:
        check(name, "start line at", start in tall, True)
        dot = [x for x in range(W) if im.getpixel((X0 + x, wy + 2)) == text and x not in lines]
        left = min(max(start - 3, 0), W - 6)
        check(name, "its dot", (left in dot or left + 1 in dot) and (left + 4 in dot or left + 5 in dot), True)
    if play is None:
        check(name, "lines besides the start", lines, [])
    elif min(b, W) - max(a, 0) > 0 and lines:
        check(name, "the position is in what plays", all(inside(x, a, b) for x in lines) and len(lines) == 1, True)
    ticks = {x for x in cols[cols[0] <= 0:-1] if 0 <= x < W}              # (slice 1's too, when it starts late)
    seen = {x for x in range(W) if x not in tall and row[x] != mid[x] and mid[x] == bg and row[x] != bg or
            (x in ticks and x in tall)}
    check(name, "cuts at", sorted(seen), sorted(ticks))
    shade, tint = [], []
    skip = ticks | set(tall)
    kinds = {}
    for x in range(W):
        if x not in skip:
            kinds.setdefault(mid[x], []).append(x)
    want_tint = [x for x in range(W) if x not in skip and play and inside(x, a, b)]
    want_shade = [x for x in range(W) if x not in skip and sel is not None and inside(x, cols[sel], cols[sel + 1]) and
                  x not in want_tint]
    want_bg = [x for x in range(W) if x not in skip and x not in want_tint and x not in want_shade]
    check(name, "unshaded columns", kinds.pop(bg, []), want_bg)
    check(name, "shaded and tinted columns", sorted(kinds.values()), sorted(v for v in (want_shade, want_tint) if v))
    if want_tint:                                # (the track's own ink thinned: its hue, not a grey)
        c = im.getpixel((X0 + want_tint[0], wy + wh - 5))
        check(name, "the tint is the track's", max(c) - min(c) > 30, True)
    cy = wy + wh // 2
    check(name, "more to the left", im.getpixel((X0 - 5, cy)) != bg, sel is not None and vx > 0)
    check(name, "more to the right", im.getpixel((X0 + W + 4, cy)) != bg, sel is not None and vx < vw - W)
    for y in (wy - 1, wy + wh):                  # nothing above or below the wave's band
        check(name, "row %d" % y, {im.getpixel((x, y)) for x in range(8, 232)}, {bg})
    for x in [*range(X0), *range(X0 + W, 240)]:   # nor at its sides, but the marks (7 rows, 4 columns)
        mark = X0 - 8 <= x < X0 - 4 or X0 + W + 4 <= x < X0 + W + 8
        check(name, "column %d" % x, {im.getpixel((x, y)) for y in range(wy, wy + wh) if not mark or abs(y - cy) > 3}, {bg})
    if cols[0] > 20 and sel == 0 and not play:   # before slice 1, the wave is faint (it does not play)
        ink = lambda x: im.getpixel((X0 + x, cy - 3))
        check(name, "the wave before slice 1 is faint", sum(ink(cols[0] // 2)) < sum(ink(cols[0] + 4)), True)
    top = [im.getpixel((X0 + x, wy + 1)) for x in range(W)]               # the upper ticks, where no line or dot is
    dot = start - 3 if sel is not None else cols[0] - 3
    over = set(tall) | set(range(max(0, min(dot, W - 6)), max(0, min(dot, W - 6)) + 6))
    check(name, "cuts above at", [x for x in range(W) if x not in over and top[x] != mid[x]], sorted(ticks - over))
    if wave and not large:                       # each column's height, where it is all one loudness (a few rows)
        for x in range(W):
            lo, hi = (vx + x) * wave[1] // vw, (vx + x + 1) * wave[1] // vw
            if x in skip or x in ticks or wave[0](lo) != wave[0](hi):
                continue
            want = wave[0](lo) / 32768 * (wh // 2 - 1)
            got = sum(im.getpixel((X0 + x, y)) != mid[x] for y in range(wy + 4, wy + wh - 4))
            check(name, "the wave's height at %d" % x, abs(got - (2 * want + 1)) <= 3, True)


def split(pts, k):
    end = pts[k + 1] if k + 1 < len(pts) else 65536
    return pts[:k + 1] + [(pts[k] + end + 1) >> 1] + pts[k + 1:]


def main():
    os.makedirs(DIR, exist_ok=True)
    looks = []
    for large in (0, 1):
        L = ["wait 300", "large %d" % large, "samples build/gen/cuts_sizes.bin", "projnew", "spin ALGO 2", "param 3 0 7",
             "param 3 1 20", "param 3 2 4", "param 3 3 64", "param 3 4 127", "param 3 brain 0", "tap EDIT",
             "turn SELECT 1", "expect page Slices", "expect large %d" % large, "wait 1500"]
        n = 0

        def shot(pts, sel, zoom, play=None, wave=(loud(240001), 240000)):
            nonlocal n
            name = "%s%03d_%d_%s_x%d%s" % ("lg" if large else "rg", n, len(pts), "e" if sel is None else sel + 1, zoom,
                                           "_playing" if play else "")
            n += 1
            L.extend(["wait 40", "shot %s.png" % name])
            looks.append((name, large, pts, sel, zoom, play, wave))

        def zooms(pts, sel, wave=(loud(240001), 240000)):
            for z, turn in ((1, "turn K4 -9"), (4, "turn K4 2"), (16, "turn K4 2")):
                L.append(turn)
                shot(pts, sel, z, None, wave)

        for pts, how in ((LONG, []), ([0, 32768], ["cuts 3 even 2"]), ([k * 2048 for k in range(32)], ["cuts 3 even 32"])):
            L += how
            for sel in sorted({0, 1, len(pts) // 2, len(pts) - 1}):
                L += ["turn K1 -9"] * 4 + ["turn K1 %d" % sel] * (sel > 0) + ["expect sel %d" % (sel + 1)]
                zooms(pts, sel)
        # slice 1's start moved
        L += ["cuts 3 even 4", "cuts 3 move 1 9000"] + ["turn K1 -9"] * 4
        for sel in (0, 1):
            L += ["turn K1 1"] * sel
            zooms([9000, 16384, 32768, 49152], sel)
        # what plays, with edits under it: slice 7 (of 11; key 13 is F#4, the root C4: 6 over it) held
        L += ["cuts 3 clear", "wait 100"]
        for z, turns in ((1, []), (4, ["turn K4 2"]), (16, ["turn K4 4"])):
            pts, own = list(LONG), (LONG[6], LONG[7])
            L += ["turn K4 -9", "key 13 down", "wait 60", "expect sel 7", "expect slicenow 3 7"] + turns
            shot(pts, 6, z, own)
            L.append("cuts 3 add 2")             # (an earlier slice split: it is number 8 now, 7 is another)
            pts = split(pts, 1)
            shot(pts, 6, z, own)
            L += ["turn K1 1", "expect sel 8"]
            shot(pts, 7, z, own)
            L.append("cuts 3 move 8 300")        # (its start moved: what plays keeps its own)
            pts = pts[:7] + [pts[7] + 300] + pts[8:]
            shot(pts, 7, z, own)
            L.append("cuts 3 remove 8")          # (joined to the one before)
            pts = pts[:7] + pts[8:]
            shot(pts, 7, z, own)
            L += ["key 13 up", "wait 700", "cuts 3 clear", "wait 1200"]
        # Engine: the same slice, the same edits; an even count turned to custom keeps its even slice
        pts = list(LONG)
        L += ["tap EDIT", "expect page Engine", "key 13 down", "wait 60"]
        shot(pts, None, 1, (LONG[6], LONG[7]))
        L.append("cuts 3 add 2")
        pts = split(pts, 1)
        shot(pts, None, 1, (LONG[6], LONG[7]))
        L += ["cuts 3 move 8 300"]
        pts = pts[:7] + [pts[7] + 300] + pts[8:]
        shot(pts, None, 1, (LONG[6], LONG[7]))
        L += ["key 13 up", "wait 1500", "param 3 2 0", "key 8 down", "wait 60", "expect slicenow 3 2"]
        shot([0, 16384, 32768, 49152], None, 1, (16384, 32768))
        L += ["param 3 2 4"]
        shot(pts, None, 1, (16384, 32768))
        L += ["key 8 up", "wait 2500"]
        shot(pts, None, 1)
        # another bank with the same numbers: its picture at once, on both pages (five slices, then eight even ones)
        L += ["cuts 3 clear", "param 3 1 17"]
        shot([k * 8192 for k in range(8)], None, 1, None, None)
        L += ["samples build/gen/cuts_bank.bin"]
        shot(CUT, None, 1, None, (lambda i: 12000 if i > 4200 else i, 16384))   # (before: a column is less than a cycle)
        L += ["turn SELECT 1", "expect page Slices", "turn K1 -9", "turn K4 -9", "turn K1 4", "expect sel 5"]
        zooms(CUT, 4, None)
        L += ["undo", "wait 10", "expect keysheld 0"]
        path = "%s/%s.xy" % (DIR, "large" if large else "regular")
        open(path, "w").write("\n".join(L) + "\n")
        r = subprocess.run([HOST, path, DIR], capture_output=True, text=True)
        if r.returncode:
            fails.extend([x for x in r.stdout.splitlines() if "FAIL" in x or x.startswith("LAYOUT")][:10] or [r.stdout[-200:]])
    for args in looks:
        try:
            look(*args)
        except FileNotFoundError as e:
            fails.append(str(e))
    print("slices_picture: %d screens, %d checks" % (len(looks), checks))
    for f in fails[:30]:
        print("  FAIL", f[:400])
    if len(fails) > 30:
        print("  FAIL and %d more" % (len(fails) - 30))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
