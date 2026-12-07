#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The card build's factory samples as WAV files (16-bit mono, each at its own rate, as the standard build's factory
set; app/lcard.c loads them from /FM1/FM-1_16/FACTORY/<name>.wav).
   tools/factory_files.py DIR"""
import struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_samples


def wav(path, x, rate, root=60, loop=None):
    """a WAV file; root and the loop (start, end past its last sample) in a smpl chunk"""
    data = struct.pack(f"<{len(x)}h", *x)
    chunks = struct.pack("<4sIHHIIHH", b"fmt ", 16, 1, 1, rate, rate * 2, 2, 16)
    if loop or root != 60:
        chunks += struct.pack("<4sI9I", b"smpl", 36 + (24 if loop else 0), 0, 0, 0, root, 0, 0, 0, 1 if loop else 0, 0)
        if loop:
            chunks += struct.pack("<6I", 0, 0, loop[0], loop[1] - 1, 0, 0)
    chunks += struct.pack("<4sI", b"data", len(data)) + data
    path.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


def files():
    """the factory rows in order: (name, int16 samples, rate, root, loop)"""
    rows = gen_samples.build() + gen_samples.breaks() + gen_samples.after_breaks()
    assert [r[0] for r in rows] == gen_samples.names(), "the factory rows' order (gen_samples.names)"
    return [(name, [int(v) for v in s], rate, root, loop) for name, s, root, loop, _bars, rate in rows]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    total = 0
    for name, x, rate, root, loop in files():
        wav(out / f"{name}.wav", x, rate, root, loop)
        total += 44 + 2 * len(x)
    for name, b in cymbals():
        (out / name).write_bytes(b)
        total += len(b)
    print(f"factory files: {len(gen_samples.names())} and the 909 cymbals in {out}, {total // 1024} KB")


CYMBALS = ["hh", "ride", "crash"]                 # (app/lcard.c LC_909: the rows after the factory set, in this order)


def cymbals():
    """the 909 cymbals (app/samples/909, as gen_909res.py reads them) as packed card files, 9hh.csp ..: kept whole in the
    sample cache while a kit plays them (dsp/d909.c reads them in place)"""
    import gen_909res, re, subprocess, tempfile
    here = Path(__file__).resolve().parent
    cards = here.parent / "base" / "lib" / "cards"
    with tempfile.TemporaryDirectory() as d:
        src = (cards / "cstream.c").read_text()
        lut = re.search(r"cs_dd4_lut\[64\]\[16\] = \{(.*?)\n\};", src, re.S).group(1)
        Path(d, "lut.inc").write_text(lut)
        exe = Path(d, "pack_csp")
        subprocess.run(["cc", "-O2", "-I", d, "-I", str(cards), "-o", str(exe), str(here / "pack_csp.c")], check=True)
        out = []
        for n in CYMBALS:
            x = gen_909res.read16(gen_909res.SRC / f"{n}.wav")
            r = subprocess.run([str(exe), "44100", "60"], input=struct.pack(f"<{len(x)}h", *x), capture_output=True,
                               check=True)
            out.append((f"9{n}.csp", r.stdout))
        return out


if __name__ == "__main__":
    main()
