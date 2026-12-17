# SPDX-License-Identifier: MPL-2.0
"""The manual's drawings, made from short text blocks in docs/MANUAL.md (tools/make_manual.py calls render()). GitHub shows
the blocks as they are, so each one is written to be read as plain text too.

  ```steps        a grid of steps, a row a line: a label, two spaces, then the cells
    #       1... 5... 9... 13..     a line of small text over the cells (no boxes): numbers, bars, scenes
    kick    x... x... x... x...     x a hit, o a hit LOOM-8 adds (an outline), . an empty step; xx, xxx hits inside a step
    ---                         a little space between the rows
    T2      C . . E  . . G .        or a word a cell, spaces between them; E* in the second track's color
  ```
  ```notes        what is heard, a drawn piano roll a row: columns apart by |, the first line their names
              C         | Am
    diatonic  C4 E4 G4  | A3 C4 E4
  ```
  ```keys         names on the FM-1's keys: white or black, then the names apart by |, from the lowest key
  ```flow         a signal's way: names apart by >, a path a line, with an optional label and two spaces in front
  <!-- panel -->  the FM-1's panel with every control named and the keys numbered (nothing on GitHub)
  <!-- curve: smooth -->  in a table's cell: a MOD lane's shape (make_manual.py)

A row's color is its track's, as on the FM-1's screen in b/w: from a label starting T1 to T8, or T1's for a drum."""
import html
import re

TRACK = ["#ff5caa", "#28ccc0", "#f4c83c", "#6898ff", "#ff8840", "#6ed86e", "#b288ff", "#d6b088"]
W, WS = 690, 500                                             # a drawing's width: wide (two bars, the whole keyboard), small
CSS = """
.art { margin: 14px 0 20px; overflow-x: auto; }
.art svg { display: block; width: 100%; height: auto; } .art .wide { min-width: 500px; }
.art text { font-family: "Barlow Semi Condensed", "Helvetica Neue", Arial, sans-serif; font-weight: 600; }
.art .lab { fill: var(--ink); } .art .small { fill: var(--dim); } .art .in { fill: #141416; }
.art .cell { fill: var(--now, var(--panel)); } .art .rule { stroke: var(--line); stroke-width: 1; }
.art .add { fill: none; stroke-width: 2.5; }
.flow { display: flex; flex-wrap: wrap; align-items: center; gap: 6px 8px; margin: 8px 0; padding: 0; list-style: none; }
.flow li { padding: 4px 10px; border-radius: 6px; background: var(--now, var(--panel)); font-size: 14px; line-height: 1.3; white-space: nowrap; }
.flow .to, .flow .from { background: none; padding-inline: 0; } .flow .to { color: var(--dim); }
.flow .from { font-weight: 600; min-width: 72px; }
.curve { display: block; width: 120px; height: 34px; margin-top: 4px; }
.curve path { fill: none; stroke: var(--red); stroke-width: 2.5; stroke-linejoin: round; }
.curve circle { fill: var(--ink); }
"""


def esc(s):
    return html.escape(str(s), quote=True)


def split_row(ln):
    """(label, body): apart by two spaces or more; no label for a line that starts with spaces"""
    if ln.startswith("  "):
        return "", ln.strip()
    m = re.match(r"(\S.*?)\s{2,}(.*)$", ln.rstrip())
    return (m.group(1), m.group(2)) if m else ("", ln.strip())


def ink(label, default=0):
    if label.startswith("COND"):
        return "#a9abb2"                                     # (the conductor's: gray, for a light page too)
    m = re.match(r"T([1-8])\b", label)
    return TRACK[int(m.group(1)) - 1] if m else TRACK[default]


def svg(w, h, body, label):
    """a drawing: a small one fits a phone, a wide one scrolls there; neither grows much past its own size"""
    size = 'class="wide"' if w > WS + 60 else f'style="max-width:{w * 1.2:.0f}px"'
    return (f'<div class="art"><svg viewBox="0 0 {w} {h:g}" {size} role="img" aria-label="{esc(label)}">'
            + "".join(body) + "</svg></div>")


def text(x, y, s, size, cls, anchor="start", extra=""):
    return f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" class="{cls}" text-anchor="{anchor}"{extra}>{esc(s)}</text>'


# ---- steps

def cells_of(body):
    """a row's cells: a character each when it is all x, o and dots (or after a "#", any run apart by spaces), or a word
    each; "|" a bar line"""
    words = body.split()
    if all(re.fullmatch(r"[xo.|]+", w) for w in words) and any(len(w) > 3 for w in words):
        return list("".join(words))
    return words


def head_of(body):
    """a "#" line's cells: words apart by spaces, or with dots in them each word from its place in the run of characters"""
    words = body.split()
    if not any("." in w and len(w) > 1 for w in words):
        return words
    out = []
    for w in words:
        out += ["|"] if w == "|" else [w.rstrip(".")] + ["."] * (len(w) - 1)
    return out


def steps(lines):
    rows = [(lab, head_of(body) if lab == "#" else cells_of(body)) for lab, body in map(split_row, lines) if lab or body]
    tracks = []
    for lab, _ in rows:
        c = ink(lab)
        if re.match(r"T[1-8]\b", lab) and c not in tracks:
            tracks.append(c)
    n = max(sum(c != "|" for c in cells) for _, cells in rows)
    bars = max(sum(c == "|" for c in cells) for _, cells in rows)
    labw = 12 + 7.4 * max(len(lab) for lab, _ in rows if lab != "#")
    labw = max(labw, 56)
    group = 4 if n % 4 == 0 and n > 8 else n
    gaps = (n // group - 1) * 5 + bars * 8
    wd = WS if n <= 16 else W
    cw = min(38, (wd - labw - gaps) / n)
    y, out, said = 2, [], []
    for lab, cells in rows:
        if cells == ["---"]:
            y += 10
            continue
        head = lab == "#"
        ch = 15 if head else 26
        x, k, hits = labw, 0, []
        if not head:
            out.append(text(0, y + 18, lab, 15, "lab"))
        for c in cells:
            if c == "|":
                x += 8
                continue
            w = cw - 3
            mid = x + w / 2
            if head:
                if c.strip("."):
                    out.append(text(mid, y + 11, c, 12, "small", "middle"))
            else:
                star = c.endswith("*") and len(tracks) > 1
                color = tracks[1] if star else tracks[0] if tracks and not re.match(r"T[1-8]\b", lab) else ink(lab)
                t = c.rstrip("*")
                if t == "-":                                   # held: joined to the cell before it
                    out.append(f'<rect x="{x - 5:.1f}" y="{y}" width="{w + 5:.1f}" height="{ch - 3}" rx="4" fill="{color}"/>')
                elif t == "." or t == "o":
                    out.append(f'<rect x="{x:.1f}" y="{y}" width="{w:.1f}" height="{ch - 3}" rx="4" class="cell"/>')
                if t == "o":
                    out.append(f'<rect x="{x + 1.5:.1f}" y="{y + 1.5}" width="{w - 3:.1f}" height="{ch - 6}" rx="3" class="add" stroke="{color}"/>')
                elif re.fullmatch(r"x+", t):
                    part = w / len(t)
                    for j in range(len(t)):
                        out.append(f'<rect x="{x + j * part:.1f}" y="{y}" width="{part - (2 if len(t) > 1 else 0):.1f}" height="{ch - 3}" '
                                   f'rx="{4 if len(t) == 1 else 2}" fill="{color}"/>')
                elif t not in (".", "-"):
                    out.append(f'<rect x="{x:.1f}" y="{y}" width="{w:.1f}" height="{ch - 3}" rx="4" fill="{color}"/>')
                    out.append(text(mid, y + 16, t, 13 if cw > 26 else 11, "in", "middle"))
                if t not in (".", "-"):
                    hits.append(str(k + 1) if re.fullmatch(r"x|o", t) else f"{t} on {k + 1}")
            k += 1
            x += cw + (5 if k % group == 0 and k < n else 0)
        if not head:
            said.append(f"{lab}: {', '.join(hits) or 'none'}")
        y += ch + 3
    return svg(wd, y, out, "Steps. " + "; ".join(said))


# ---- notes

STEP = {"C": 0, "D": 1, "E": 2, "F": 3, "G": 4, "A": 5, "B": 6}


def place(name):
    m = re.fullmatch(r"([A-G])([#b♯♭]?)(-?\d)", name)
    if not m:
        raise SystemExit(f"manual_art: no note {name!r}")
    return int(m.group(3)) * 7 + STEP[m.group(1)] + {"#": .5, "♯": .5, "b": -.5, "♭": -.5}.get(m.group(2), 0)


def notes(lines):
    rows = [(lab, [c.split() for c in body.split("|")]) for lab, body in map(split_row, lines) if lab or body]
    heads, rows = rows[0][1], rows[1:]
    allp = [place(n) for _, cols in rows for c in cols for n in c]
    lo, hi = min(allp), max(allp)
    labw = max(72, 14 + 7.4 * max(len(lab) for lab, _ in rows))
    wd = WS if len(heads) <= 4 else WS + 60
    cw = (wd - labw) / len(heads)
    dy, nh = 9, 13
    rh = (hi - lo) * dy + nh + 12
    out, said, y = [], [], 18
    for i, h in enumerate(heads):
        out.append(text(labw + i * cw + cw / 2, 12, " ".join(h), 14, "small", "middle"))
    for r, (lab, cols) in enumerate(rows):
        out.append(f'<rect x="{labw:.1f}" y="{y}" width="{wd - labw:.1f}" height="{rh - 6:.1f}" rx="5" class="cell"/>')
        out.append(text(0, y + rh / 2 + 2, lab, 15, "lab"))
        for i, c in enumerate(cols):
            x = labw + i * cw
            if i:
                out.append(f'<line x1="{x:.1f}" x2="{x:.1f}" y1="{y}" y2="{y + rh - 6:.1f}" class="rule"/>')
            for n in c:
                ny = y + 3 + (hi - place(n)) * dy
                out.append(f'<rect x="{x + 3:.1f}" y="{ny:.1f}" width="{cw - 6:.1f}" height="{nh}" rx="3" fill="{ink(lab, (r + 1) % 8)}"/>')
                out.append(text(x + cw / 2, ny + 10.5, re.sub(r"\d", "", n), 11.5, "in", "middle"))
        said.append(f"{lab}: " + ", ".join(f"{' '.join(h)} {' '.join(c)}" for h, c in zip(heads, cols)))
        y += rh
    return svg(wd, y - 4, out, "Notes heard. " + "; ".join(said))


# ---- keys

BLACK_AFTER = [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]          # black key k sits after white key BLACK_AFTER[k], from F3


def keys(lines):
    names = {lab: [w.strip() for w in body.split("|")] for lab, body in map(split_row, lines) if lab}
    white, black = names.get("white", []), names.get("black", [])
    nw = max(len(white), BLACK_AFTER[len(black) - 1] + 2 if black else 0)
    wd = WS if nw <= 8 else W
    kw = wd / nw
    wide = kw > 60
    h, bh = (120, 70) if wide else (150, 96)
    out = []
    for i in range(nw):
        out.append(f'<rect x="{i * kw + 1:.1f}" y="0" width="{kw - 2:.1f}" height="{h}" rx="6" fill="#d9dadc"/>')
        if i < len(white):
            out.append(text(i * kw + kw / 2, h - 14, white[i], 15 if wide else 11, "in", "middle"))
    for k, name in enumerate(black):
        x, w = (BLACK_AFTER[k] + 1) * kw, kw * (.74 if wide else .7)
        out.append(f'<rect x="{x - w / 2:.1f}" y="0" width="{w:.1f}" height="{bh}" rx="5" fill="#232427"/>')
        if wide:
            out.append(text(x, bh - 14, name, 14, "", "middle", ' fill="#f2f2f4"'))
        else:
            out.append(text(0, 0, name, 14, "", "middle", f' fill="#f2f2f4" transform="translate({x + 5:.1f} {bh / 2:.1f}) rotate(-90)"'))
    said = [f"white {i + 1} {n}" for i, n in enumerate(white)] + [f"black {i + 1} {n}" for i, n in enumerate(black)]
    return svg(wd, h, out, "Keys. " + ", ".join(said))


# ---- flow

def flow(lines):
    out = []
    for lab, body in map(split_row, lines):
        li = '<li class="to" aria-hidden="true">&rarr;</li>'.join(f"<li>{esc(w.strip())}</li>" for w in body.split(">"))
        out.append('<ol class="flow">' + (f'<li class="from">{esc(lab)}</li>' if lab else "") + li + "</ol>")
    return "".join(out)


# ---- the panel (fm1-base's web/fm1panel.js, its places and sizes)

def panel():
    o = ['<rect x="4" y="4" width="992" height="632" rx="44" fill="#3a3d42"/>']
    lab = ' fill="#e8e8ea" letter-spacing=".04em"'
    knobs = [(105, 100, "MASTER"), (215, 100, "SELECT"), (105, 205, "PRESETS"), (215, 205, "ALGORITHM")]
    knobs += [(610 + i * 104, 100, f"KNOB {i + 1}") for i in range(4)]
    for x, y, n in knobs:
        o.append(f'<circle cx="{x}" cy="{y}" r="29" fill="#26282c"/><circle cx="{x}" cy="{y}" r="24" fill="#1f2124" stroke="#44474c" '
                 f'stroke-width="2"/><line x1="{x}" y1="{y - 19}" x2="{x}" y2="{y - 9}" stroke="#e8e8ea" stroke-width="3" stroke-linecap="round"/>')
        o.append(text(x, y - 36, n, 17, "", "middle", lab))

    def button(x, y, w, h, n):
        o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="9" fill="#2e3135" stroke="#4a4d52" stroke-width="1.5"/>')
        o.append(text(x + w / 2, y + h / 2 + 6, n, 18, "", "middle", lab))
    o.append('<rect x="58" y="258" width="210" height="58" rx="14" fill="#26282c"/>')
    button(72, 268, 82, 38, "OCT−")
    button(170, 268, 82, 38, "OCT+")
    o.append('<rect x="300" y="44" width="236" height="236" rx="26" fill="#111214"/>')
    o.append(text(418, 168, "screen", 20, "", "middle", ' fill="#8a8a92"'))
    o.append('<rect x="568" y="160" width="400" height="140" rx="18" fill="#26282c"/>')
    for r, row in enumerate((["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"], ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"])):
        for i, n in enumerate(row):
            button(582 + i * 63, 174 + r * 62, 54, 48, n)
    o.append('<rect x="36" y="340" width="928" height="270" rx="18" fill="#26282c"/>')
    pitch = 904 / 16
    kw = pitch * .78
    for k, a in enumerate(BLACK_AFTER):
        x = 48 + (a + 1) * pitch
        o.append(f'<rect x="{x - kw / 2:.1f}" y="356" width="{kw:.1f}" height="89" rx="{kw / 2:.1f}" fill="#111214" stroke="#55585e" stroke-width="2"/>')
        o.append(text(x, 408, k + 1, 22, "", "middle", ' fill="#f2f2f4"'))
    for i in range(16):
        x = 48 + i * pitch + pitch / 2
        o.append(f'<rect x="{x - kw / 2:.1f}" y="456" width="{kw:.1f}" height="140" rx="{kw / 2:.1f}" fill="#d9dadc"/>')
        o.append(text(x, 580, i + 1, 22, "in", "middle"))
    return ('<div class="art"><svg viewBox="0 0 1000 640" role="img" aria-label="The FM-1\'s panel. Left: MASTER, SELECT, PRESETS and '
            'ALGORITHM, with OCT− and OCT+ under them. Middle: the screen. Right: KNOB 1 to KNOB 4, then FX, SEL, ENV, LFO, EDIT, GLO, then '
            'HOME, SAVE, ARP, SEQ, PLAY, REC. Below: eleven black keys in a row, numbered 1 to 11, over sixteen white keys, numbered 1 to 16.">'
            + "".join(o) + "</svg></div>")


# ---- a MOD lane's shapes

CURVES = {"step": None, "ramp": lambda t: t, "slow start": lambda t: t * t, "slow end": lambda t: 1 - (1 - t) ** 2,
          "smooth": lambda t: t * t * (3 - 2 * t)}


def curve(name):
    if name not in CURVES:
        raise SystemExit(f"manual_art: no curve {name!r}")
    f, pts = CURVES[name], [(6, 28), (60, 6), (114, 20)]
    if f is None:
        d = "M6,28 H60 V6 H114 V20"
    else:
        d = "M6,28" + "".join(f" L{a[0] + (b[0] - a[0]) * t:.1f},{a[1] + (b[1] - a[1]) * f(t):.1f}"
                              for a, b in zip(pts, pts[1:]) for t in (i / 12 for i in range(1, 13)))
    dots = "".join(f'<circle cx="{x}" cy="{y}" r="3.5"/>' for x, y in pts)
    return f'<svg class="curve" viewBox="0 0 120 34" role="img" aria-label="{esc(name)}"><path d="{d}"/>{dots}</svg>'


KINDS = {"steps": steps, "notes": notes, "keys": keys, "flow": flow}


def render(kind, lines):
    return KINDS[kind]([ln for ln in lines if ln.strip()])
