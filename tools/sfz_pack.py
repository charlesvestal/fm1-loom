#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""An SFZ instrument packed on the computer for the card build's multisample engine (docs/card/SFZ.md): each WAV under
SRC as a packed card file (.csp, fm1-base's DD4: tools/pack_csp.c), so the FM-1 plays it at once and never packs it
itself, and each .sfz rewritten to name the .csp files. The result in DST (a folder to copy into the card's /samples).
WAV: 8, 16, 24 or 32-bit PCM or 32-bit float, mono or stereo; its smpl loop and root kept. A .csp (packed already)
copied, or with --mono folded (tools/unpack_csp.c). Other files copied as they are; macOS ._ files left out.
--mono: stereo samples folded to mono (L+R)/2: a note then reads half as much from the card, so twice the notes fit
(the card reads about 470 KB/s: seven packed stereo notes, fourteen mono).
Each region starts at its offset, as the file says (--trim-start: where its sample sounds, the first frame within 40 dB
of its peak less 3 ms, from its offset on: a library whose offsets leave silence). Each .sfz is written flat, as the FM-1 reads it (app/sfz.c, through tools/sfz_dump.c): regions that share keys,
velocities, round robin turn and trigger (a converted instrument's mic or amp layers, mixed by its own knobs) mixed into
one sample at their levels, each from its offset; the instrument's envelope, filter and LFOs in <global>; the knobs'
defaults (set_hdccN) applied. Only the samples its regions play are written.
   tools/sfz_pack.py [--mono] [--trim-start] SRC DST"""
import array, os, re, shutil, struct, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
CARDS = HERE.parent / "base" / "lib" / "cards"


def csp_v1(b):
    """a packed card file in the format this packs (fm1-base card.h: "CSP1", version 1)"""
    return len(b) >= 8 and b[:4] == b"CSP1" and b[7] == 1


def unpacker(d):
    exe = Path(d, "unpack_csp")
    subprocess.run(["cc", "-O2", "-I", str(CARDS), "-o", str(exe), str(HERE / "unpack_csp.c")], check=True)
    return exe


def packer(d):
    exe = Path(d, "pack_csp")
    subprocess.run(["cc", "-O2", "-I", str(CARDS), "-o", str(exe), str(HERE / "pack_csp.c")], check=True)
    return exe


def read_wav(p):
    """(rate, channels, int16 interleaved bytes, root or 60, (ls, le) or None)"""
    b = p.read_bytes()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        raise ValueError("not a WAV")
    i, fmt, data, root, loop = 12, None, None, 60, None
    while i + 8 <= len(b):
        tag, n = b[i:i + 4], struct.unpack_from("<I", b, i + 4)[0]
        body = b[i + 8:i + 8 + n]
        if tag == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", body)
            if fmt[0] == 0xFFFE and len(body) >= 26:   # (WAVE_FORMAT_EXTENSIBLE: its sub-format's first word)
                fmt = (struct.unpack_from("<H", body, 24)[0],) + fmt[1:]
        elif tag == b"data":
            data = body
        elif tag == b"smpl" and len(body) >= 36:
            root = struct.unpack_from("<I", body, 12)[0] or 60
            if struct.unpack_from("<I", body, 28)[0] >= 1 and len(body) >= 60:
                ls, le = struct.unpack_from("<II", body, 36 + 8)
                loop = (ls, le + 1)
        i += 8 + n + (n & 1)
    if not fmt or data is None:
        raise ValueError("no fmt or data")
    code, ch, rate, bits = fmt[0], fmt[1], fmt[2], fmt[5]
    if ch not in (1, 2):
        raise ValueError(f"{ch} channels")
    if code == 3 and bits == 32:
        n = len(data) // 4
        x = struct.unpack(f"<{n}f", data[:n * 4])
        out = struct.pack(f"<{n}h", *(max(-32768, min(32767, int(round(v * 32767)))) for v in x))
    elif code == 1 and bits == 16:
        out = data[:len(data) // 2 * 2]
    elif code == 1 and bits == 24:
        out = b"".join(data[k + 1:k + 3] for k in range(0, len(data) - 2, 3))
    elif code == 1 and bits == 32:
        out = b"".join(data[k + 2:k + 4] for k in range(0, len(data) - 3, 4))
    elif code == 1 and bits == 8:
        out = struct.pack(f"<{len(data)}h", *((v - 128) << 8 for v in data))
    else:
        raise ValueError(f"format {code}, {bits}-bit")
    return rate, ch, out, min(root, 127), loop


def to_mono(x):
    """int16 stereo interleaved bytes -> mono, (L + R) / 2"""
    try:
        import numpy as np
        a = np.frombuffer(x, "<i2")[: len(x) // 4 * 2].astype(np.int32)
        return ((a[0::2] + a[1::2]) >> 1).astype("<i2").tobytes()
    except ImportError:
        a = array.array("h", x)
        if sys.byteorder != "little":
            a.byteswap()
        m = array.array("h", ((a[k] + a[k + 1]) >> 1 for k in range(0, len(a) - 1, 2)))
        if sys.byteorder != "little":
            m.byteswap()
        return m.tobytes()


def dumper(d):
    exe = Path(d, "sfz_dump")
    subprocess.run(["cc", "-O2", "-std=c99", "-I", str(HERE.parent / "app"), "-o", str(exe), str(HERE / "sfz_dump.c"),
                    str(HERE.parent / "app" / "sfz.c")], check=True)
    return exe


def regions(dump, sfz):
    """the regions the FM-1 plays (as lmulti.c takes them): dicts of numbers, and 'path'"""
    out, sw = [], -1
    for line in subprocess.run([str(dump), str(sfz)], capture_output=True, check=True, text=True).stdout.splitlines():
        if line.startswith("sw "):
            sw = int(line[3:])
            continue
        r = {}
        for kv in line.split("\t"):
            k, v = kv.split("=", 1)
            r[k] = v if k == "path" else float(v)
        out.append(r)
    sw = sw if sw >= 0 else next((int(r["sw"]) for r in out if r["sw"] >= 0), -1)
    kept = [r for r in out if not (r["sw"] >= 0 and r["sw"] != sw) and r["volume"] > -60 and r["amp"] > 0 and
            r["trigger"] in (0, 1)]
    # velocity layers that play the same sample at the same pitch over the same keys: one region over their velocities
    # (the FM-1 scales the level by velocity itself), at the level of the one holding velocity 100, else the loudest
    same = {}
    for r in kept:
        k = (r["path"], r["lokey"], r["hikey"], r["seq_pos"], r["trigger"], r["root"], r["cents"], r["offset"], r["ls"], r["le"])
        same.setdefault(k, []).append(r)
    keep = []
    for rr in same.values():
        if len(rr) == 1:
            keep.append(rr[0])
            continue
        at = next((r for r in rr if r["lovel"] <= 100 <= r["hivel"]), max(rr, key=lambda r: r["volume"]))
        keep.append(dict(at, lovel=min(r["lovel"] for r in rr), hivel=max(r["hivel"] for r in rr)))
    return keep


def audio(f, unp):
    """a sample's int16 frames (n x ch numpy), its rate, root and loop ((ls, le) or None)"""
    import numpy as np
    b = Path(f).read_bytes()
    if csp_v1(b):
        r = subprocess.run([str(unp)], input=b, capture_output=True, check=True)
        h = r.stderr
        ch, root = h[5], h[6]
        rate, _, ls, le = struct.unpack_from("<IIII", h, 8)
        x = np.frombuffer(r.stdout, "<i2").reshape(-1, ch)
        return x, rate, root, (ls, le) if le > ls else None
    rate, ch, x, root, loop = read_wav(Path(f))
    return np.frombuffer(x, "<i2").reshape(-1, ch), rate, root, loop


def onset(x, rate, at):
    """the first frame from `at` within 40 dB of the sample's peak, less 3 ms (its attack kept whole): where it sounds"""
    import numpy as np
    a = np.abs(x[at:].astype(np.int32)).max(axis=1) if len(x) > at else np.zeros(0)
    if not len(a) or not a.max():
        return at
    k = int(np.argmax(a >= a.max() * 0.01))
    return at + max(0, k - int(0.003 * rate))


FIL = {1: "lpf_2p", 2: "lpf_4p", 3: "hpf_2p", 4: "bpf_2p"}
LOOP = {1: "no_loop", 2: "one_shot", 3: "loop_continuous", 4: "loop_sustain"}


def g(v):
    return ("%.4f" % v).rstrip("0").rstrip(".")


def flatten(sfz, rs, src, dst, exe, unp, mono, trim=False):
    """the flat .sfz for regions rs, its samples packed into dst (mixed where regions share a zone): how many samples"""
    import numpy as np
    zones = {}
    for r in rs:
        z = (r["lokey"], r["hikey"], r["lovel"], r["hivel"], r["seq_pos"], r["trigger"])
        zones.setdefault(z, []).append(r)
    turns = {}                                   # (a round robin's length: the turns it has, whatever seq_length says)
    for z in zones:
        turns[z[:4] + z[5:]] = max(turns.get(z[:4] + z[5:], 1), int(z[4]))
    first = next((r for r in rs if r["trigger"] == 0), rs[0] if rs else None)
    lines = ["// written by tools/sfz_pack.py from %s" % sfz.name, "<global>"]
    if first:
        for k, op in (("amp_a", "ampeg_attack"), ("amp_d", "ampeg_decay"), ("amp_s", "ampeg_sustain"),
                      ("amp_r", "ampeg_release"), ("fil_a", "fileg_attack"), ("fil_d", "fileg_decay"),
                      ("fil_s", "fileg_sustain"), ("fil_r", "fileg_release")):
            if first[k] >= 0:
                lines.append("%s=%s" % (op, g(first[k])))
        for k, op in (("veltrack", "amp_veltrack"), ("amp", "amplitude"), ("cc1_amp", "amplitude_oncc1"),
                      ("cc1_pitch", "pitch_oncc1"), ("cc1_cut", "cutoff_oncc1"), ("res", "resonance"),
                      ("fil_keytrack", "fil_keytrack"), ("fil_depth", "fileg_depth"), ("plfo_hz", "pitchlfo_freq"),
                      ("plfo_depth", "pitchlfo_depth"), ("plfo_delay", "pitchlfo_delay"), ("alfo_hz", "amplfo_freq"),
                      ("alfo_depth", "amplfo_depth"), ("flfo_hz", "fillfo_freq"), ("flfo_depth", "fillfo_depth"),
                      ("pan", "pan")):
            if k == "pan" and any(r["pan"] != first["pan"] for r in rs):
                continue                         # (regions panned apart, a stereo pair of mono samples: centred)
            if first[k] != 0 or k in ("veltrack", "amp"):
                lines.append("%s=%s" % (op, g(first[k])))
        if first["fil"]:
            lines.append("fil_type=" + FIL[int(first["fil"])])
        if first["cutoff"] >= 0:
            lines.append("cutoff=" + g(first["cutoff"]))
    n, made = 0, {}
    out_dir = dst / sfz.parent.relative_to(src)
    for z, rr in zones.items():
        r0 = rr[0]
        if len(rr) > 1 and all(r["path"] == r0["path"] and r["root"] == r0["root"] for r in rr):
            # one sample played as a pair, detuned and panned apart (a chorus): one region, the tuning's middle
            r0 = dict(r0, cents=round(sum(r["cents"] for r in rr) / len(rr)),
                      volume=10 * np.log10(sum(10 ** (r["volume"] / 10) for r in rr)))
            rr = [r0]
        if len(rr) > 1:                          # (layers at other pitches: the region plays at the loudest one's
            ref = max(rr, key=lambda r: r["volume"])   # root and tuning, each other layer resampled so it still sounds
                                                 # at its own: one recording's microphones tuned a few cents apart)
            rr = [ref] + [r for r in rr if r is not ref]
            r0 = ref
        if len(rr) == 1:                         # one sample: packed as it is, its offset and volume as opcodes
            rel = os.path.relpath(r0["path"], sfz.parent)
            key = r0["path"]
            name = os.path.splitext(rel)[0] + ".csp"
            if key not in made:
                x, rate, root, loop = audio(r0["path"], unp)
                made[key] = (name, x, rate, root, loop, r0["path"])
            name, x, rate, root, loop, _ = made[key]
            vol, off, mixed = r0["volume"], int(r0["offset"]), False
            if trim and r0["trigger"] == 0:      # (its silence after the offset skipped too)
                off = onset(x, rate, off)
        else:                                    # layers mixed at their levels, each from its offset
            parts, rate, got = [], None, []
            for r in rr:
                x, rt, root, loop = audio(r["path"], unp)
                rate = rate or rt
                if rt != rate:
                    continue
                d = (r["root"] - r0["root"]) * 100 + r["cents"] - r0["cents"]   # (its pitch over the first's, cents)
                if d:                            # (resampled by its difference: played at the first's root and tuning, it
                                                 # sounds at its own pitch, as in the original)
                    import soxr
                    f = 2 ** (-d / 1200)
                    x = soxr.resample(x.astype(np.float64), rate, rate * f, quality="VHQ")
                    r = dict(r, offset=int(r["offset"] * f))
                    loop = (int(loop[0] * f), int(loop[1] * f)) if loop else loop
                got.append((r, x, loop))
            shift = min(onset(x, rate, int(r["offset"])) - int(r["offset"]) for r, x, _ in got) if trim and r0["trigger"] == 0 else 0
            for r, x, loop in got:               # (each from its offset, all later by the same: their timing kept)
                gain = 10 ** (r["volume"] / 20) * r["amp"] / 100
                at = int(r["offset"]) + shift
                parts.append((x[at:].astype(np.float64) * gain, loop, at))
            ch = max(p[0].shape[1] for p in parts)
            m = np.zeros((max(len(p[0]) for p in parts), ch))
            for p, _, _ in parts:
                m[:len(p)] += p if p.shape[1] == ch else np.repeat(p, ch, axis=1)
            peak = np.abs(m).max() or 1.0
            scale = min(1.0, 32000.0 / peak)
            x = np.round(m * scale).astype("<i2")
            vol = -20 * np.log10(scale) if scale < 1.0 else 0.0
            lp = parts[0][1]
            loop = (lp[0] - parts[0][2], lp[1] - parts[0][2]) if lp and lp[0] >= parts[0][2] else None
            stem = os.path.splitext(os.path.relpath(r0["path"], sfz.parent))[0]
            name = "%s_mix%d.csp" % (stem, n)
            made[name] = (name, x, rate, root, loop, None)
            off, mixed = 0, True
        n += 1
        reg = ["<region>", "sample=" + name, "lokey=%d" % z[0], "hikey=%d" % z[1], "lovel=%d" % z[2],
               "hivel=%d" % z[3], "pitch_keycenter=%d" % r0["root"]]
        if r0["cents"]:
            reg.append("tune=%d" % r0["cents"])
        if abs(vol) > 0.01:
            reg.append("volume=" + g(vol))
        if off:
            reg.append("offset=%d" % off)
        if r0["loop"]:
            reg.append("loop_mode=" + LOOP[int(r0["loop"])])
        if r0["le"] != 0xFFFFFFFF and not mixed:
            reg += ["loop_start=%d" % r0["ls"], "loop_end=%d" % r0["le"]]
        elif r0["le"] != 0xFFFFFFFF and mixed and r0["ls"] >= parts[0][2]:
            reg += ["loop_start=%d" % (r0["ls"] - parts[0][2]), "loop_end=%d" % (r0["le"] - parts[0][2])]
        if r0["trigger"] == 1:
            reg.append("trigger=release")
        if turns[z[:4] + z[5:]] > 1:
            reg += ["seq_length=%d" % turns[z[:4] + z[5:]], "seq_position=%d" % z[4]]
        lines.append(" ".join(reg))
    for name, x, rate, root, loop, orig in made.values():   # the samples (a packed one left as it is, unless folded)
        o = out_dir / name
        o.parent.mkdir(parents=True, exist_ok=True)
        if orig and csp_v1(Path(orig).read_bytes()[:8]) and not (mono and x.shape[1] == 2):
            shutil.copyfile(orig, o)
            continue
        if mono and x.shape[1] == 2:
            x = ((x[:, 0].astype(np.int32) + x[:, 1]) >> 1).astype("<i2").reshape(-1, 1)
        args = [str(exe), str(rate), str(root), str(x.shape[1])] + ([str(loop[0]), str(loop[1])] if loop else [])
        o.write_bytes(subprocess.run(args, input=x.tobytes(), capture_output=True, check=True).stdout)
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / sfz.name).write_text("\n".join(lines) + "\n")
    return len(made)


def main(src, dst, mono=False, trim=False):
    src, dst = Path(src), Path(dst)
    with tempfile.TemporaryDirectory() as d:
        exe, unp, dump = packer(d), unpacker(d), dumper(d)
        n = 0
        for f in sorted(src.rglob("*.sfz")):
            if f.name.startswith("."):
                continue
            rs = regions(dump, f)
            k = flatten(f, rs, src, dst, exe, unp, mono, trim)
            print(f"{f.relative_to(src)}: {len(rs)} regions, {k} samples")
            n += k
        print(f"{n} samples packed into {dst}" + (" (mono)" if mono else ""))


if __name__ == "__main__":
    a = sys.argv[1:]
    mono, trim = "--mono" in a, "--trim-start" in a
    a = [x for x in a if x not in ("--mono", "--trim-start")]
    if len(a) != 2:
        sys.exit(__doc__)
    main(a[0], a[1], mono, trim)
