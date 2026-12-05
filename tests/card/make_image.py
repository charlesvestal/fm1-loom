#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The card scenarios' SD card: a 64 MiB FAT32 image (mtools) with test WAVs in /LOOM.
   tests/card/make_image.py OUT.img"""
import math, os, struct, subprocess, sys, tempfile

def wav(path, rate, ch, bits, frames, freqs, fmt=1, smpl=None):
    bpf = ch * bits // 8
    data = bytearray()
    for i in range(frames):
        for c in range(ch):
            x = 0.5 * math.sin(2 * math.pi * freqs[c] * i / rate)
            if fmt == 3:
                data += struct.pack('<f', x)
            elif bits == 16:
                data += struct.pack('<h', int(round(x * 32767)))
            elif bits == 24:
                data += struct.pack('<i', int(round(x * 8388607)))[:3]
    chunks = struct.pack('<4sIHHIIHH', b'fmt ', 16, fmt, ch, rate, rate * bpf, bpf, bits)
    if smpl:
        ls, le = smpl
        chunks += struct.pack('<4sI9I', b'smpl', 36 + 24, 0, 0, 0, 60, 0, 0, 0, 1, 0)
        chunks += struct.pack('<6I', 0, 0, ls, le - 1, 0, 0)
    chunks += struct.pack('<4sI', b'data', len(data)) + data
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks)

def main(out):
    with tempfile.TemporaryDirectory() as d:
        wav(os.path.join(d, 'pad.wav'), 44100, 2, 16, 3 * 44100, (440.0, 660.0))
        wav(os.path.join(d, 'tone24.wav'), 48000, 1, 24, 2 * 48000, (330.0,))
        wav(os.path.join(d, 'float.wav'), 44100, 2, 32, 44100, (220.0, 550.0), fmt=3)
        wav(os.path.join(d, 'blip.wav'), 22050, 1, 16, 400, (1000.0,))
        wav(os.path.join(d, 'loop.wav'), 44100, 2, 16, 44100, (440.0, 660.0), smpl=(4410, 44100))
        wav(os.path.join(d, 'hit.wav'), 44100, 1, 16, 35280, (220.0,))   # (0.8 s: whole in flash as DD4)
        with open(out, 'wb') as f:
            f.truncate(64 << 20)
        subprocess.run(['mformat', '-i', out, '-F', '-v', 'LOOMCARD', '::'], check=True)
        subprocess.run(['mmd', '-i', out, '::/LOOM'], check=True)
        for n in ('pad.wav', 'tone24.wav', 'float.wav', 'blip.wav', 'loop.wav', 'hit.wav'):
            subprocess.run(['mcopy', '-i', out, os.path.join(d, n), '::/LOOM/' + n], check=True)

if __name__ == '__main__':
    main(sys.argv[1])
