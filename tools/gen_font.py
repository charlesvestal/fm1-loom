#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal. The rendering of the faces (FONTSETS, upscale, render_bdf, render, the header) is
# fm1-base's tools/gen_font.py, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, under MPL-2.0
# as there (felucca-bsp#4)
"""LOOM-8's fonts as a C header (its own compact format: fm1-base's faces, in base/assets/fonts), the app's drawing's
(app/gfx_loom.c; fm1-base's own screens keep fm1-base's fonts):
  tools/gen_font.py OUT.h        LFONT_XS .. LFONT_L, of type loom_font_t

  XS / S / B / M / L: Terminus 12, 16, 16 bold, 24 bold, 32 bold (BDF, SIL OFL 1.1); see SIZES. TTF fonts also work through render()
(anti-aliased, tabular figures via the OpenType `tnum` feature).

Glyph format: a glyph's cell starts 2 pixels (PAD) left of the pen position (room for side bearings) and is the face's
height tall; only its ink box is stored, its pixels (alpha 0..15) row after row, in as few bits as their neighbours'
make likely (the coding, below: about 2.3 bits a pixel). app/gfx_loom.c loom_text decodes it as it draws (the main
loop only). Large type's sizes are no faces here: loom_text draws them from L, by the two faces' letter sizes and
baselines (loom_font_t px, base).
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONTS = Path(__file__).resolve().parents[1] / "base" / "assets" / "fonts"   # fm1-base's faces (SIL OFL 1.1)
# (name, file, px, scale, pixel, first, last): pixel fonts are rendered without
# anti-aliasing at their design size and enlarged by an integer factor
# X0X: five roles, XS (grid labels, units, hints), S (body), B (headers, names, the selected
# row), M (knob values) and L (the big readout). Each set gives them a face and a pixel size,
# chosen so the line height stays near the layout's 12 / 16 / 24 / 32. X0X_FONTSET picks one.
# A TTF entry "file.ttf@wght=600" sets a variable font's axis.
FONTSETS = {
    "terminus": [("XS", "ter-u12n.bdf", 12, 1, True, 32, 126),
                 ("S", "ter-u16n.bdf", 16, 1, True, 32, 126),
                 ("B", "ter-u16b.bdf", 16, 1, True, 32, 126),
                 ("M", "ter-u24b.bdf", 24, 1, True, 32, 95),
                 ("L", "ter-u32b.bdf", 32, 1, True, 32, 95)],
    "barlow": [("XS", "BarlowSemiCondensed-SemiBold.ttf", 12, 1, False, 32, 126),
               ("S", "BarlowSemiCondensed-Medium.ttf", 15, 1, False, 32, 126),
               ("B", "BarlowSemiCondensed-Bold.ttf", 15, 1, False, 32, 126),
               ("M", "BarlowSemiCondensed-SemiBold.ttf", 23, 1, False, 32, 95),
               ("L", "BarlowSemiCondensed-Bold.ttf", 31, 1, False, 32, 126)],
    "inter": [("XS", "Inter[opsz,wght].ttf@wght=600", 11, 1, False, 32, 126),
              ("S", "Inter[opsz,wght].ttf@wght=500", 14, 1, False, 32, 126),
              ("B", "Inter[opsz,wght].ttf@wght=700", 14, 1, False, 32, 126),
              ("M", "Inter[opsz,wght].ttf@wght=650", 21, 1, False, 32, 95),
              ("L", "Inter[opsz,wght].ttf@wght=700", 29, 1, False, 32, 95)],
    "rajdhani": [("XS", "Rajdhani-Bold.ttf", 14, 1, False, 32, 126),
                 ("S", "Rajdhani-SemiBold.ttf", 17, 1, False, 32, 126),
                 ("B", "Rajdhani-Bold.ttf", 17, 1, False, 32, 126),
                 ("M", "Rajdhani-Bold.ttf", 26, 1, False, 32, 95),
                 ("L", "Rajdhani-Bold.ttf", 35, 1, False, 32, 95)],
    "chakra": [("XS", "ChakraPetch-SemiBold.ttf", 11, 1, False, 32, 126),
               ("S", "ChakraPetch-Medium.ttf", 14, 1, False, 32, 126),
               ("B", "ChakraPetch-Bold.ttf", 14, 1, False, 32, 126),
               ("M", "ChakraPetch-SemiBold.ttf", 21, 1, False, 32, 95),
               ("L", "ChakraPetch-Bold.ttf", 29, 1, False, 32, 95)],
}
import os  # noqa: E402
FONTSET = os.environ.get("X0X_FONTSET", "barlow")    # the others need X0X_FONT_DIRS (not in assets/)
FONTDIRS = [Path(p) for p in os.environ.get("X0X_FONT_DIRS", "").split(":") if p]
SIZES = FONTSETS[FONTSET]
PAD = 2


def upscale(px_, w, h, scale):
    """integer nearest-neighbour enlargement of a w x h glyph"""
    if scale == 1:
        return px_
    big = []
    for y in range(h):
        row = []
        for x in range(w):
            row += [px_[y * w + x]] * scale
        big += row * scale
    return big


def render_bdf(path, scale, first, last):
    """BDF bitmap font (Terminus 8x16): exact pixels, cell = the font bounding box."""
    lines = path.read_text(errors="replace").splitlines()
    fbb = next(l for l in lines if l.startswith("FONTBOUNDINGBOX")).split()
    cw, ch, fx, fy = int(fbb[1]), int(fbb[2]), int(fbb[3]), int(fbb[4])
    base = ch + fy                                     # rows above the baseline
    glyphs, i = {}, 0
    while i < len(lines):
        if lines[i].startswith("ENCODING"):
            code = int(lines[i].split()[1])
            j = i
            while not lines[j].startswith("BBX"):
                j += 1
            bw, bh, bx, by = map(int, lines[j].split()[1:5])
            dw = cw
            k = i
            while not lines[k].startswith("BITMAP"):
                if lines[k].startswith("DWIDTH"):
                    dw = int(lines[k].split()[1])
                k += 1
            rows = [int(r, 16) for r in lines[k + 1:k + 1 + bh]]
            nbits = ((bw + 7) // 8) * 8
            cell = [0] * (cw * ch)
            top = base - (by + bh)
            for r, bits in enumerate(rows):
                for c in range(bw):
                    if bits >> (nbits - 1 - c) & 1:
                        x, y = bx + c, top + r
                        if 0 <= x < cw and 0 <= y < ch:
                            cell[y * cw + x] = 15
            glyphs[code] = (dw, cell)
            i = k + bh
        i += 1
    if last >= 0xDC and 0xDC not in glyphs and ord("U") in glyphs:      # Ü for "HÜGELTON": U with dots on its top row
        dw, cell = glyphs[ord("U")]
        cell = cell[:]
        lit = [x for y in range(ch) for x in range(cw) if cell[y * cw + x]]
        if lit:
            top = min(y for y in range(ch) for x in range(cw) if cell[y * cw + x])
            for x in range(cw):
                cell[top * cw + x] = 15 if x in (min(lit), max(lit)) else 0
            for x in range(cw):
                cell[(top + 1) * cw + x] = 0
            glyphs[0xDC] = (dw, cell)
    missing = [chr(c) for c in range(first, min(last, 126) + 1) if c not in glyphs]
    if missing:
        print(f"font {path.name}: no glyph for {''.join(missing)!r} (drawn as '?')")
    out = []
    for c in range(first, last + 1):
        dw, cell = glyphs.get(c, glyphs[ord("?")])
        bw = cw + 2 * PAD                              # keep the PAD convention of the TTF path
        px_ = []
        for y in range(ch):
            px_ += [0] * PAD + cell[y * cw:(y + 1) * cw] + [0] * PAD
        out.append((dw * scale, bw * scale, upscale(px_, bw, ch, scale)))
    return ch * scale, out


def font_path(name):
    for d in [FONTS, *FONTDIRS]:
        if (d / name).exists():
            return d / name
    raise SystemExit(f"gen_font: {name} not in {FONTS} or X0X_FONT_DIRS")


def render(ttf, px, scale, pixel, first, last):
    if ttf.endswith(".bdf"):
        return render_bdf(font_path(ttf), scale, first, last)
    name, _, var = ttf.partition("@")
    font = ImageFont.truetype(str(font_path(name)), px)
    if var:                                            # a variable font: "wght=600"
        axes = dict(kv.split("=") for kv in var.split(","))
        names = [a["name"] if isinstance(a["name"], str) else a["name"].decode() for a in font.get_variation_axes()]
        font.set_variation_by_axes([float(axes.get(n.lower()[:4], axes.get(n, 0)) or a["default"])
                                    for n, a in zip(names, font.get_variation_axes())])
    feats = None if pixel else ["tnum"]
    asc, desc = font.getmetrics()
    top = max(0, font.getbbox("A8|(", features=feats)[1] - 1)
    h = asc + desc - top
    glyphs = []
    for c in range(first, last + 1):
        ch = chr(c)
        adv = int(round(font.getlength(ch, features=feats)))
        bw = adv + 2 * PAD
        img = Image.new("L", (bw, asc + desc), 0)
        ImageDraw.Draw(img).text((PAD, 0), ch, font=font, fill=255, features=feats)
        img = img.crop((0, top, bw, top + h))
        px_ = [(15 if v >= 128 else 0) if pixel else min(15, (v + 8) // 17) for v in img.tobytes()]
        glyphs.append((adv * scale, bw * scale, upscale(px_, bw, h, scale)))
    return h * scale, glyphs


def ink_box(g, bw, h):
    """the glyph's ink box (bx, by, w, h) inside its bw x h cell; no rows for a blank one"""
    ys = [y for y in range(h) if any(g[y * bw:(y + 1) * bw])]
    xs = [x for x in range(bw) if any(g[y * bw + x] for y in range(h))]
    if not ys:
        return PAD, 4, bw - 2 * PAD, 0                # (its place: any that choices can say)
    x = min(xs[0], 7)                                # (as choices can say it: no further in, nor 6 narrower than the
    return x, ys[0], max(xs[-1] - x + 1, bw - 2 * PAD - 5), ys[-1] - ys[0] + 1       # advance; blank columns else)


# The coding, one for all the faces. A face's data: a byte a glyph, its bits' length (0: the face has it not, drawn as
# '?': DROPPED); the advances, ADV_BITS each from the low bit up; the glyphs' bits one after another, each from a byte's
# start. A glyph's bits are yes/no choices by a range coder (glyph_bits; app/gfx_loom.c loom_num), each choice with its
# chance in PROB, a table counted over the image's faces: first the ink box (its left edge, how much narrower than the
# advance, its top row, its foot from the baseline), then the pixels row after row. A pixel: is it the one above it? if
# not, is it 0? else 15? else its alpha's 4 bits. Which chances: by the kinds (0, between, 15) of the pixels at its left,
# above it and above left; for the first choice by whether those at its left and above were the ones above them (an upright
# edge goes on), for the others by whether the slope they make leads to a light place
ADV_BITS = 5
FOOT_LOW = 8                                        # (the lowest foot: 8 rows under the baseline)
# where PROB has each choice's chances, each part from its place + 1 on: 27 kinds x 4; 27 x 2 (a dark place, a light one),
# the first 9 of each 27 (above it a 0) never asked for; 27 x 2, nor the last 9 (above it a 15); the 4 bits, 15 x 2; the
# box: 3 bits, 3, 5 and 5. The parts lie over each other's unused places (two that met there would only code worse)
P_SAME, P_ZERO, P_FULL, P_MID = 0, 99, 153, 198
P_X, P_SLIM, P_TOP, P_FOOT = 126, 171, 228, 254
P_SZ = 286                                          # (less what the end has unused)
MARKS = '"$*=@[\\]`{|}'                               # no text of the firmware has them (gen_cards.py cased): only a
DROPPED = dict.fromkeys(("XS", "S", "B"), MARKS)    # name from outside may (a preset "a=b" shows "a?b"; "&" is kept for them). {face: those left out}
OTHERS = 0.02                                       # how much the resource region's face counts in PROB


def kind(a):
    return (a > 0) + (a > 14)


def number(base, v, bits):
    """a number's choices, the high bit first: [(its chance's place in PROB, the bit)]"""
    out, n = [], 1
    for i in range(bits - 1, -1, -1):
        out.append((base + n, v >> i & 1))
        n = 2 * n + (v >> i & 1)
    return out


def choices(adv, box, cell, baseline):
    """the glyph's choices, in the order loom_text reads them"""
    (x, y, w, h), out = box, []
    slim, foot = adv - w + 2, baseline + FOOT_LOW - y - h
    assert 0 <= x < 8 and 0 <= slim < 8 and 0 <= y < 32 and 0 <= foot < 32, (adv, box)
    out += number(P_X, x, 3) + number(P_SLIM, slim, 3) + number(P_TOP, y, 5) + number(P_FOOT, foot, 5)
    up, stays = [0] * w, [0] * w                   # the row above, and which of its pixels were the ones above them
    for r in range(h):
        left = ul = was = 0
        for i in range(w):
            u, a = up[i], cell[r * w + i]
            k, light = 1 + kind(left) + 3 * kind(ul) + 9 * kind(u), left + u > ul + 7
            out.append((P_SAME + k + 27 * was + 54 * stays[i], int(a != u)))
            if a != u:
                if u:
                    out.append((P_ZERO + k + 27 * light, int(a != 0)))
                if a and u != 15:
                    out.append((P_FULL + k + 27 * light, int(a != 15)))
                if 0 < a < 15:
                    out += number(P_MID + 15 * light, a, 4)
            was = stays[i] = int(a == u)
            left, ul, up[i] = a, u, a
    return out


def chances(faces, others=()):
    """PROB: the chance in 256 of a 0 at each place, counted over the faces' choices; the others' (coded with it too, but
    not in the image) count a little"""
    n = [[0.0, 0.0] for _ in range(P_SZ)]
    for fs, by in ((faces, 1.0), (others, OTHERS)):
        for face_choices in fs:
            for c in face_choices:
                for at, bit in c:
                    n[at][bit] += by
    while not sum(n[-1]):
        n.pop()
    return [min(255, max(1, round(256 * a / (a + b)))) if a + b else 0 for a, b in n]


def glyph_bits(cs, prob, after):
    """the choices cs as bytes: the fewest whose value, the bytes `after` them read on, falls in the last range"""
    low, rng, n = 0, 1, 0
    for at, bit in cs:
        while rng < 1 << 24:
            low, rng, n = low << 8, rng << 8, n + 1
        b = (rng >> 8) * prob[at]
        assert b or bit, "a choice PROB says never comes"
        low, rng = (low + b, rng - b) if bit else (low, b)
    for m in range(1, n + 1):
        k = n - m
        tail = after[:k]
        t = int.from_bytes(tail, "big") << 8 * (k - len(tail)) if k else 0
        slack = (1 << 8 * (k - len(tail))) - 1 if k else 0        # (past the data's end: any bytes)
        v = -((t - low) >> 8 * k)                                 # the least v with v << 8k | t >= low
        if v >= 0 and (v << 8 * k) + t >= low and (v << 8 * k) + t + slack < low + rng:
            return v.to_bytes(m, "big")
    raise AssertionError("no bytes for a glyph")


def unpack(prob, data, at, adv, baseline):
    """loom_text's decoder, for the check: the glyph whose bits start at `at` -> (box, pixels)"""
    s = [1, 0, at]                                 # the range, the value in it, the next byte

    def num(base, bits):
        n = 1
        for _ in range(bits):
            while s[0] < 1 << 24:
                s[0], s[1], s[2] = s[0] << 8, s[1] << 8 | (data[s[2]] if s[2] < len(data) else 0xA5), s[2] + 1
            b = (s[0] >> 8) * prob[base + n]
            n *= 2
            if s[1] < b:
                s[0] = b
            else:
                s[0], s[1], n = s[0] - b, s[1] - b, n + 1
        return n - (1 << bits)

    x, w, y = num(P_X, 3), adv + 2 - num(P_SLIM, 3), num(P_TOP, 5)
    h = baseline + FOOT_LOW - num(P_FOOT, 5) - y
    up, stays, px = [0] * w, [0] * w, []
    for _ in range(h):
        left = ul = was = 0
        for i in range(w):
            u = up[i]
            k, light = kind(left) + 3 * kind(ul) + 9 * kind(u), left + u > ul + 7
            if not num(P_SAME + k + 27 * was + 54 * stays[i], 1):
                a = u
            elif u and not num(P_ZERO + k + 27 * light, 1):
                a = 0
            elif u != 15 and not num(P_FULL + k + 27 * light, 1):
                a = 15
            else:
                a = num(P_MID + 15 * light, 4)
            was = stays[i] = int(a == u)
            left, ul, up[i] = a, u, a
            px.append(a)
    return (x, y, w, h), px


GLYPH_W = 32                                        # the widest glyph loom_text draws (app/gfx_loom.c LOOM_GW)


def face(name, ttf, px, scale, pixel, first, last):
    """one face: (h, last, letter size, baseline, advances, boxes, pixels)"""
    h, glyphs = render(ttf, px, scale, pixel, first, last)
    assert first == 32 and PAD * scale == 2, "app/gfx_loom.c: a face starts at the space, 2 px left of the pen"
    boxes = [ink_box(g, bw, h) for _, bw, g in glyphs]
    cells = [[g[(by + y) * bw + bx + x] for y in range(bh) for x in range(w)]
             for (_, bw, g), (bx, by, w, bh) in zip(glyphs, boxes)]
    _, bw, cap = glyphs[ord("H") - first]
    base = 1 + max(y for y in range(h) if any(v > 7 for v in cap[y * bw:(y + 1) * bw]))   # (the row under an H)
    assert max(b[2] for b in boxes) <= GLYPH_W, f"{name}: a glyph wider than loom_text's rows"
    if name == "B":                                  # (drawn at L's 31 px while L's letters are missing)
        assert (2 * px * scale - 2 + max(b[2] for b in boxes) * 31) // (px * scale) <= GLYPH_W, \
            "B: a glyph too wide for loom_text's rows at L's size"
    return h, last, px * scale, base, [a for a, _, _ in glyphs], boxes, cells


REGION = "L"                                        # the face whose data the resource region has, not the image
REGION2 = "M"                                       # and the one after it there (missing, as L: drawn from B)


def packed():
    """-> (PROB, {face: (h, last, letter size, baseline, advances, data)}), each face's data as above"""
    faces = {e[0]: face(*e) for e in SIZES}
    cs = {k: [choices(a, b, c, f[3]) if chr(32 + i) not in DROPPED.get(k, "") else [] for i, (a, b, c) in enumerate(zip(*f[4:]))]
          for k, f in faces.items()}
    prob = chances([c for k, c in cs.items() if k != REGION], [cs[REGION]])
    out = {}
    for k, (h, last, px, base, adv, boxes, cells) in faces.items():
        bits, after = [], b""
        for c in reversed(cs[k]):                    # (from the last: what comes after a glyph's bytes is known)
            bits.insert(0, glyph_bits(c, prob, after) if c else b"")
            after = bits[0] + after
        assert bits[ord("?") - 32] and max(map(len, bits)) < 256 and max(adv) < 1 << ADV_BITS
        advs = sum(a << ADV_BITS * i for i, a in enumerate(adv)).to_bytes(len(adv) * ADV_BITS // 8 + 2, "little")
        data = bytes(map(len, bits)) + advs + after + bytes(3)       # (the decoder reads up to 3 bytes past the last)
        at = len(bits) + len(advs)
        for a, b, c, z in zip(adv, boxes, cells, bits):
            assert not z or unpack(prob, data, at, a, base) == (b, c)     # decodes to the glyph's pixels exactly
            at += len(z)
        out[k] = h, last, px, base, adv, data
    return prob, out


def in_region():
    """that face's data, then REGION2's (tools/gen_res.py, section LFL1)"""
    faces = packed()[1]
    return faces[REGION][-1] + faces[REGION2][-1]


def c_bytes(name, data):
    return [f"static const uint8_t {name}[{len(data)}] = {{",
            *("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 24]) + "," for i in range(0, len(data), 24)), "};"]


def main(out):
    prob, faces = packed()
    lines = [f"/* generated by tools/gen_font.py: font set {FONTSET} */",
             "#pragma once", "#include <stdint.h>", "",
             "enum { " + ", ".join(f"LF_{k} = {v}" for k, v in (
                 ("ADV_BITS", ADV_BITS), ("FOOT_LOW", FOOT_LOW), ("SAME", P_SAME), ("ZERO", P_ZERO), ("FULL", P_FULL),
                 ("MID", P_MID), ("X", P_X), ("SLIM", P_SLIM), ("TOP", P_TOP), ("FOOT", P_FOOT))) + " };",
             *c_bytes("LFONT_PROB", prob)]
    total = len(prob)
    for name, (h, last, px, base, adv, data) in faces.items():
        here = name not in (REGION, REGION2)
        if here:
            lines += c_bytes(f"LFONT_{name}_DATA", data)
            total += len(data)
        else:
            lines.append(f"#define LFONT_{name}_LEN {len(data)}u      /* (its data: the resource region) */")
        lines.append(f"static {'const ' if here else ''}loom_font_t LFONT_{name} = {{ {h}, {last}, {px}, {base}, "
                     f"{f'LFONT_{name}_DATA' if here else '0'} }};")
        lines.append("")
        print(f"font {name}: {px}px h {h}, digit adv {adv[ord('0') - 32]}, {len(data)} B{'' if here else ' in the resource region'}")
    print(f"font set {FONTSET}: {total} B")
    Path(out).write_text("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1])
