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
    print(f"factory files: {len(gen_samples.names())} in {out}, {total // 1024} KB")


if __name__ == "__main__":
    main()
