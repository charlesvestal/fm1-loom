#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""An SFZ instrument packed on the computer for the card build's multisample engine (docs/card/SFZ.md): each WAV under
SRC as a packed card file (.csp, fm1-base's DD4: tools/pack_csp.c), so the FM-1 plays it at once and never packs it
itself, and each .sfz rewritten to name the .csp files. The result in DST (a folder to copy into the card's /samples).
WAV: 8, 16, 24 or 32-bit PCM or 32-bit float, mono or stereo; its smpl loop and root kept. A .csp (packed already)
copied, or with --mono folded (tools/unpack_csp.c). Other files copied as they are; macOS ._ files left out.
--mono: stereo samples folded to mono (L+R)/2: a note then reads half as much from the card, so twice the notes fit
(the card reads about 470 KB/s: seven packed stereo notes, fourteen mono).
   tools/sfz_pack.py [--mono] SRC DST"""
import array, re, shutil, struct, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
CARDS = HERE.parent / "base" / "lib" / "cards"


def unpacker(d):
    exe = Path(d, "unpack_csp")
    subprocess.run(["cc", "-O2", "-I", d, "-o", str(exe), str(HERE / "unpack_csp.c")], check=True)
    return exe


def packer(d):
    src = (CARDS / "cstream.c").read_text()
    lut = re.search(r"cs_dd4_lut\[64\]\[16\] = \{(.*?)\n\};", src, re.S).group(1)
    Path(d, "lut.inc").write_text(lut)
    exe = Path(d, "pack_csp")
    subprocess.run(["cc", "-O2", "-I", d, "-I", str(CARDS), "-o", str(exe), str(HERE / "pack_csp.c")], check=True)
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


def main(src, dst, mono=False):
    src, dst = Path(src), Path(dst)
    with tempfile.TemporaryDirectory() as d:
        exe = packer(d)
        unp = unpacker(d) if mono else None
        n = 0
        for f in sorted(src.rglob("*")):
            if f.name.startswith(".") or not f.is_file():
                continue
            rel = f.relative_to(src)
            out = dst / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            if f.suffix.lower() == ".wav":
                rate, ch, x, root, loop = read_wav(f)
                if mono and ch == 2:
                    x, ch = to_mono(x), 1
                args = [str(exe), str(rate), str(root), str(ch)] + ([str(loop[0]), str(loop[1])] if loop else [])
                r = subprocess.run(args, input=x, capture_output=True, check=True)
                out.with_suffix(".csp").write_bytes(r.stdout)
                n += 1
            elif f.suffix.lower() == ".csp":     # (packed already: --mono folds a stereo one, else as it is)
                b = f.read_bytes()
                if mono and b[:4] == b"CSP1" and b[4] == 3 and b[5] == 2:
                    r = subprocess.run([str(unp)], input=b, capture_output=True, check=True)
                    h = r.stderr
                    rate, _, ls, le = struct.unpack_from("<IIII", h, 8)
                    args = [str(exe), str(rate), str(h[6]), "1"] + ([str(ls), str(le)] if le > ls else [])
                    b = subprocess.run(args, input=to_mono(r.stdout), capture_output=True, check=True).stdout
                    n_csp = 1
                else:
                    n_csp = 0
                out.write_bytes(b)
                n += n_csp
            elif f.suffix.lower() == ".sfz":     # (sample=NAME.wav, any case: NAME.csp)
                t = f.read_text(errors="replace")
                t = re.sub(r"(sample\s*=\s*[^\r\n<]*?)\.wav\b", r"\1.csp", t, flags=re.I)
                out.write_text(t)
        print(f"{n} samples packed into {dst}" + (" (mono)" if mono else ""))


if __name__ == "__main__":
    a = sys.argv[1:]
    mono = "--mono" in a
    a = [x for x in a if x != "--mono"]
    if len(a) != 2:
        sys.exit(__doc__)
    main(a[0], a[1], mono)
