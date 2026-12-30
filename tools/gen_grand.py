#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# grand's mode table, reduced from Open Grand's "Lune Physical" model (MIT; calibration from the
# bitKlavier Grand, CC BY 4.0: LICENSING.md). Needs numpy. Usage:
# python3 tools/gen_grand.py <open_grand checkout> app/dsp/grand_tables.h
import re
import sys
import numpy as np

# Every slot of the table means the same thing on every key (GP_SLOTS), and each value is
# smoothed across the keyboard, so neighbouring notes can't differ in timbre by accident
BAKE_FS = 44100          # The rate Open Grand's gain curves refer to
MODES = 16
KEYS = 30                # Every third key; the engine interpolates between them
PARTIALS = 18            # String partials taken from the model
AFTER = 2                # The lowest partials also get a slow "aftersound" mode
TOTAL_MODES = 125664
LEVEL = 0.75             # The loudest key's summed mode amplitudes
# slot -> (partial, aftersound); partial 0 is the hammer's knock. Even slots go to one side, odd
# slots to the other: the order alternates so neither side gets only odd or only even partials
GP_SLOTS = [(1, 0), (1, 1), (2, 1), (2, 0), (3, 0), (4, 0), (6, 0), (5, 0),
            (7, 0), (8, 0), (10, 0), (9, 0), (11, 0), (13, 0), (18, 0), (15, 0)]
# The hammer's thud is not in the table: the engine makes it from filtered noise (gp_strike)
TIMES = np.array([.02, .05, .1, .15, .2, .3, .5, .8, 1.2, 1.6, 2.0])


def load(root):
    raw = open(root + "/src/audio/lune.bin", "rb").read()
    course = np.dtype([("freq", "<f4"), ("gain", "<f4", 127)])
    strike = np.dtype([("first", "<i4"), ("n", "<i4"), ("contact", "<f4"), ("flight", "<f4"), ("life", "<f4")])
    curve = np.frombuffer(raw, course, 88)
    branch = np.frombuffer(raw, strike, 440, 88 * course.itemsize).reshape(5, 88)
    offset = 88 * course.itemsize + 440 * strike.itemsize
    assert len(raw) == offset + TOTAL_MODES * 24, "unexpected model layout"
    modes = np.frombuffer(raw, "<f4", TOTAL_MODES * 6, offset).reshape(-1, 6).astype(np.float64)
    text = open(root + "/src/audio/lune/touch.h").read()
    table = text[text.index("compensation[88][5]"):]
    table = table[:table.index("};")]
    comp = np.array([[float(x.strip().rstrip("f")) for x in r.split(",")] for r in re.findall(r"\{([^{}]+)\}", table)])
    assert comp.shape == (88, 5)
    return curve, branch[2], modes, comp


def analyse(curve, strikes, modes, comp):
    level = np.full((88, PARTIALS), 1e-9)
    fast, slow, share = (np.full((88, PARTIALS), np.nan) for _ in range(3))
    inharm, tune = np.full(88, np.nan), np.full(88, np.nan)
    for k in range(88):
        s = strikes[k]
        m = modes[s["first"]:s["first"] + s["n"]]
        m = m[(m[:, 1] > 0) & (m[:, 0] < 20000)]
        f, q = m[:, 0], m[:, 1]
        c = ((m[:, 2] + m[:, 4]) - 1j * (m[:, 3] + m[:, 5])) / 2
        r = f / (440.0 * 2 ** ((k + 21 - 69) / 12))
        weight = np.abs(c) / np.sqrt(1 + q)
        b, f1 = 3e-4, 1.0
        for it in range(4):
            n = np.round(r / f1)
            n = np.where(n > 0, np.round(r / (f1 * np.sqrt(1 + b * n * n))), 0)
            ok = (n >= 1) & (n <= PARTIALS) & (q < 6)
            ok &= np.abs(r / (np.maximum(n, 1) * f1 * np.sqrt(1 + b * n * n)) - 1) < (0.02 if it < 2 else 0.008)
            if len(set(n[ok])) < 3:
                break
            w = weight[ok]
            co = np.linalg.lstsq(np.stack([w, w * n[ok] ** 2], 1), w * (r[ok] / n[ok]) ** 2, rcond=None)[0]
            f1, b = np.sqrt(co[0]), max(co[1] / co[0], 0)
        if k < 70:
            inharm[k], tune[k] = max(b, 3e-5), f1
        gain = curve[k]["gain"][99] / comp[k][3]
        for p in range(1, PARTIALS + 1):
            sel = (np.abs(r / (p * f1 * np.sqrt(1 + b * p * p)) - 1) < 0.015) & (q < 60)
            if not sel.any():
                continue
            t = (TIMES[:, None] + np.linspace(-.015, .015, 61)).ravel()
            sig = np.exp((-q[sel] + 2j * np.pi * f[sel]) * t[:, None]) @ c[sel]
            a = gain * np.sqrt((np.abs(sig) ** 2).reshape(len(TIMES), -1).mean(axis=1)) + 1e-12
            level[k, p - 1] = np.sqrt(np.mean(a[:6] ** 2))
            d1 = -np.polyfit(TIMES[1:7], np.log(a[1:7]), 1)[0]
            d2 = -np.polyfit(TIMES[7:], np.log(a[7:]), 1)[0]
            d2 = np.clip(d2, 0.25, 60)
            d1 = np.clip(d1, d2, 80)
            fast[k, p - 1], slow[k, p - 1] = d1, d2
            late = np.exp(np.mean(np.log(a[7:]) + d2 * TIMES[7:]))
            share[k, p - 1] = np.clip(late / level[k, p - 1], 0.1, 0.5)
    return level, fast, slow, share, inharm, tune


def smooth(y, sigma, keys=np.arange(88)):
    x = np.arange(88.0)
    have = np.isfinite(y)
    xs, ys = x[have], y[have]
    ys = np.array([np.median(ys[max(i - 2, 0):i + 3]) for i in range(len(ys))])
    out = []
    for k in keys:
        at = min(max(k, xs[0]), xs[-1])
        w = np.exp(-0.5 * ((xs - at) / sigma) ** 2)
        d = xs - at
        s0, s1, s2 = w.sum(), (w * d).sum(), (w * d * d).sum()
        out.append((s2 * (w * ys).sum() - s1 * (w * d * ys).sum()) / (s0 * s2 - s1 * s1))
    return np.array(out)


def main():
    root, out = sys.argv[1], sys.argv[2]
    level, fast, slow, share, inharm, tune = analyse(*load(root))
    keys = np.arange(KEYS) * 3
    top = level.max(axis=1, keepdims=True)
    db = 20 * np.log10(np.maximum(level / top, 10 ** (-50 / 20)))
    db = np.stack([smooth(db[:, p], 6, keys) for p in range(PARTIALS)], 1)
    fast = np.exp(np.stack([smooth(np.log(fast[:, p]), 7, keys) for p in range(PARTIALS)], 1))
    slow = np.exp(np.stack([smooth(np.log(slow[:, p]), 7, keys) for p in range(PARTIALS)], 1))
    db[:, 4:-1] = (db[:, 3:-2] + 2 * db[:, 4:-1] + db[:, 5:]) / 4
    fast[:, 3:] = np.maximum.accumulate(fast[:, 3:], axis=1)
    slow[:, 3:] = np.maximum.accumulate(slow[:, 3:], axis=1)
    share = np.stack([smooth(share[:, p], 7, keys) for p in range(PARTIALS)], 1)
    inharm = np.exp(smooth(np.log(inharm), 6, keys))
    inharm = np.where(keys > 69, inharm * 2 ** ((keys - 69) / 12), inharm)
    tune = smooth(tune, 8, keys)
    loud = smooth(np.log(np.sqrt((level ** 2).sum(axis=1))), 9, keys)
    loud = np.exp(0.5 * (loud - loud.max()))
    rows = []
    for i, k in enumerate(keys):
        hz = 440.0 * 2 ** ((k + 21 - 69) / 12)
        x = k / 87.0
        lin = 10 ** (db[i] / 20)
        lin *= loud[i] / np.sqrt((lin ** 2).sum())
        row = []
        for p, after in GP_SLOTS:
            if True:
                b, j = inharm[i], p - 1
                ratio = tune[i] * p * np.sqrt((1 + b * p * p) / (1 + b))
                amp = lin[j]
                decay = fast[i, j]
                if p <= AFTER:
                    if after:
                        ratio *= 1 + np.clip(0.5 / (hz * p), 2e-4, 2e-3)
                        amp, decay = amp * share[i, j], min(slow[i, j], fast[i, j])
                    else:
                        amp *= 1 - share[i, j]
                elif decay > 0:
                    decay = np.sqrt(fast[i, j] * slow[i, j])
            row.append((ratio, decay, amp))
        rows.append(row)
    scale = LEVEL / max(sum(a for _, _, a in row) for row in rows)
    with open(out, "w") as h:
        h.write("/* SPDX-License-Identifier: MPL-2.0 */\n"
                "/* generated by tools/gen_grand.py, do not edit. Reduced from Open Grand (MIT, Open Grand\n"
                " * contributors); calibration from the bitKlavier Grand (CC BY 4.0): LICENSING.md */\n")
        h.write("#define GP_MODES %d\n#define GP_KEYS %d\n" % (MODES, KEYS))
        h.write("/* the slots that are a partial's second (aftersound) mode: DETUNE moves these */\n")
        h.write("#define GP_AFTER 0x%04Xu\n" % sum(1 << n for n, (_, a) in enumerate(GP_SLOTS) if a))
        h.write("/* ratio: to the note's equal-tempered pitch; decay: 1/100 s; amp Q15 */\n")
        h.write("typedef struct { float ratio; uint16_t decay; int16_t amp; } gp_mode_t;\n")
        h.write("static const gp_mode_t GP_TABLE[GP_KEYS][GP_MODES] = {\n")
        for row in rows:
            h.write("{" + ",".join("{%.6ff,%d,%d}" % (r, min(int(round(d * 100)), 65535),
                                                   int(round(a * scale * 32767))) for r, d, a in row) + "},\n")
        h.write("};\n")
    print("%d keys x %d modes" % (KEYS, MODES))


main()
