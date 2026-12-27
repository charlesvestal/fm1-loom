#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The card scenarios' SD card: a 64 MiB FAT32 image (mtools) with test WAVs in /samples and the factory samples in
/FM1/FM-1_16/FACTORY (tools/factory_files.py).
   tests/card/make_image.py OUT.img [--multi: multi.xy's instruments too] [--multi2: multi2.xy's]"""
import math, os, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import factory_files

def wav(path, rate, ch, bits, frames, freqs, fmt=1, smpl=None, cues=()):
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
    if cues:                                  # (markers, as an audio editor writes them: a slice from each)
        chunks += struct.pack('<4sII', b'cue ', 4 + 24 * len(cues), len(cues))
        for i, c in enumerate(cues):
            chunks += struct.pack('<II4sIII', i + 1, c, b'data', 0, 0, c)
    chunks += struct.pack('<4sI', b'data', len(data)) + data
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks)

def scatter(out, name, step=64):
    """A file in the image (its 11-character FAT name), in one piece, put into pieces of `step` clusters, last first."""
    b = bytearray(Path(out).read_bytes())
    u16, u32 = (lambda o: struct.unpack_from('<H', b, o)[0]), (lambda o: struct.unpack_from('<I', b, o)[0])
    spc, res, nfat, fatsz = b[13], u16(14), b[16], u32(36)
    clb = spc * 512
    data = lambda c: (res + nfat * fatsz) * 512 + (c - 2) * clb
    e = next(i for i in range(data(2), len(b), 32) if b[i:i + 11] == name)
    first, n = u16(e + 26) | u16(e + 20) << 16, -(-u32(e + 28) // clb)
    assert all(u32(res * 512 + 4 * c) & 0xFFFFFFF == c + 1 for c in range(first, first + n - 1))
    groups = [list(range(i, min(i + step, n))) for i in range(0, n, step)]
    order = [first + k for g in reversed(groups) for k in g]          # (where each group's clusters go, by place)
    at = dict(zip([k for g in reversed(groups) for k in g], range(first, first + n)))
    assert len(order) == n
    old = bytes(b[data(first):data(first) + n * clb])
    for k in range(n):
        b[data(at[k]):data(at[k]) + clb] = old[k * clb:(k + 1) * clb]
        for f in range(nfat):
            struct.pack_into('<I', b, (res + f * fatsz) * 512 + 4 * at[k], at[k + 1] if k + 1 < n else 0x0FFFFFFF)
    struct.pack_into('<H', b, e + 26, at[0] & 0xFFFF)
    struct.pack_into('<H', b, e + 20, at[0] >> 16)
    Path(out).write_bytes(b)
    return len(groups)

def main(out, multi=False, multi2=False):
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
        subprocess.run(['mmd', '-i', out, '::/samples', '::/FM1', '::/FM1/FM-1_16', '::/FM1/FM-1_16/FACTORY'], check=True)
        fd = os.path.join(d, 'factory')
        os.mkdir(fd)
        for name, x, rate, root, loop in FACTORY:
            factory_files.wav(Path(fd) / f'{name}.wav', x, rate, root, loop)
        for n, b in factory_files.cymbals():   # (the 909 cymbals, packed: app/lcard.c LC_909)
            (Path(fd) / n).write_bytes(b)
        subprocess.run(['mcopy', '-i', out] + [os.path.join(fd, n) for n in sorted(os.listdir(fd))] +
                       ['::/FM1/FM-1_16/FACTORY/'], check=True)
        for n in ('pad.wav', 'tone24.wav', 'float.wav', 'blip.wav', 'loop.wav', 'hit.wav'):
            subprocess.run(['mcopy', '-i', out, os.path.join(d, n), '::/samples/' + n], check=True)
        # the folder list's (list.xy): 250 short files in a folder (three sorting runs, two merges), names in mixed
        # case, numbered out of order; a macOS ._ file and a text file, left out
        m = os.path.join(d, 'many')
        os.mkdir(m)
        for i in range(250):
            n = ('Kick_%03d.WAV' if i % 3 == 0 else 'kick_%03d.wav') % ((i * 97) % 250)
            wav(os.path.join(m, n), 22050, 1, 16, 64, (1000.0,))
        with open(os.path.join(m, '._kick_000.wav'), 'wb') as f:
            f.write(b'\0' * 64)
        with open(os.path.join(m, 'notes.txt'), 'w') as f:
            f.write('not a sample')
        subprocess.run(['mmd', '-i', out, '::/samples/Drums'], check=True)
        subprocess.run(['mcopy', '-i', out] + [os.path.join(m, n) for n in sorted(os.listdir(m))] + ['::/samples/Drums/'],
                       check=True)
        if multi:
            add_multi(d, out)
        if multi2:
            add_multi2(d, out)

def add_multi(d, out):
    # the multisample's (multi.xy): an .sfz with two velocity layers, a release region, its samples in a
    # folder of their own; and a second .sfz, before it in the list
    i = os.path.join(d, 'inst')
    os.mkdir(i)
    wav(os.path.join(i, 'lo.wav'), 44100, 1, 16, 44100, (220.0,))
    wav(os.path.join(i, 'hi.wav'), 44100, 1, 16, 44100, (880.0,))
    wav(os.path.join(i, 'loud.wav'), 44100, 2, 16, 44100, (440.0, 660.0), smpl=(4410, 44100))
    wav(os.path.join(i, 'rel.wav'), 44100, 1, 16, 4410, (100.0,))
    with open(os.path.join(d, 'tone.sfz'), 'w') as f:
        f.write('// a test instrument\r\n<control> default_path=s\\\n<global> ampeg_release=0.3\n'
                '<group> lovel=1 hivel=64\n'
                '<region> sample=lo.wav lokey=0 hikey=68 pitch_keycenter=a3\n'
                '<region> sample=hi.wav lokey=69 hikey=127 pitch_keycenter=a5\n'
                '<group> lovel=65 hivel=127\n'
                '<region> sample=loud.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=loop_continuous\n'
                '<group> trigger=release\n<region> sample=rel.wav\n')
    with open(os.path.join(d, 'b.sfz'), 'w') as f:
        f.write('<region> sample=../Inst/s/lo.wav\n')
    subprocess.run(['mmd', '-i', out, '::/samples/Inst', '::/samples/Inst/s', '::/samples/A'], check=True)
    subprocess.run(['mcopy', '-i', out] + [os.path.join(i, n) for n in sorted(os.listdir(i))] + ['::/samples/Inst/s/'],
                   check=True)
    subprocess.run(['mcopy', '-i', out, os.path.join(d, 'tone.sfz'), '::/samples/Inst/tone.sfz'], check=True)
    with open(os.path.join(d, 'b2.sfz'), 'w') as f:  # (a second in tone's folder: the knob's next there)
        f.write('<region> sample=s/lo.wav\n')
    subprocess.run(['mcopy', '-i', out, os.path.join(d, 'b2.sfz'), '::/samples/Inst/b2.sfz'], check=True)
    subprocess.run(['mcopy', '-i', out, os.path.join(d, 'b.sfz'), '::/samples/A/b.sfz'], check=True)

def add_multi2(d, out):
    # multi2.xy's: round robins (220 / 330 Hz), an offset past 0.2 s of 100 Hz into 440 Hz, a release region (880 Hz at
    # A4); and 60 regions in six velocity layers (layer L at 200 * (L + 1) Hz), too many for MS_NREG
    j = os.path.join(d, 'feat')
    os.mkdir(j)
    wav(os.path.join(j, 'ra.wav'), 44100, 1, 16, 44100, (220.0,))
    wav(os.path.join(j, 'rb.wav'), 44100, 1, 16, 44100, (330.0,))
    pre, body = int(0.2 * 44100), 44100
    x = bytearray()
    for i in range(pre + body):
        x += struct.pack('<h', int(round(16000 * math.sin(2 * math.pi * (100.0 if i < pre else 440.0) * i / 44100))))
    with open(os.path.join(j, 'off.wav'), 'wb') as f:
        ch = struct.pack('<4sIHHIIHH', b'fmt ', 16, 1, 1, 44100, 88200, 2, 16) + struct.pack('<4sI', b'data', len(x)) + x
        f.write(b'RIFF' + struct.pack('<I', 4 + len(ch)) + b'WAVE' + ch)
    wav(os.path.join(j, 'rel.wav'), 44100, 1, 16, 22050, (880.0,))
    for L in range(6):
        wav(os.path.join(j, 'v%d.wav' % L), 22050, 1, 16, 22050, (200.0 * (L + 1),))
    with open(os.path.join(d, 'feat.sfz'), 'w') as f:
        f.write('<group> seq_length=2\n'
                '<region> sample=ra.wav lokey=0 hikey=59 pitch_keycenter=57 seq_position=1\n'
                '<region> sample=rb.wav lokey=0 hikey=59 pitch_keycenter=57 seq_position=2\n'
                '<group>\n<region> sample=off.wav lokey=60 hikey=127 pitch_keycenter=69 offset=%d\n'
                '<group> trigger=release\n<region> sample=rel.wav lokey=60 hikey=127 pitch_keycenter=69\n' % pre)
    with open(os.path.join(d, 'layers.sfz'), 'w') as f:
        for L in range(6):
            lo, hi = 1 + L * 21, 127 if L == 5 else 21 + L * 21
            for z in range(10):
                f.write('<region> sample=v%d.wav lokey=%d hikey=%d pitch_keycenter=%d lovel=%d hivel=%d\n' %
                        (L, z * 12, z * 12 + 11, z * 12, lo, hi))
    # a sustain loop (sus.sfz): 330 Hz to 0.5 s, its loop 0.1 .. 0.4 s, then 550 Hz to 1.5 s; held it loops, let go
    # it plays on into the 550 (a continuous loop, cont.sfz: 330 for ever)
    x = bytearray()
    for i in range(int(1.5 * 44100)):
        x += struct.pack('<h', int(round(16000 * math.sin(2 * math.pi * (330.0 if i < 22050 else 550.0) * i / 44100))))
    with open(os.path.join(j, 'sus.wav'), 'wb') as f:
        ch = struct.pack('<4sIHHIIHH', b'fmt ', 16, 1, 1, 44100, 88200, 2, 16) + struct.pack('<4sI', b'data', len(x)) + x
        f.write(b'RIFF' + struct.pack('<I', 4 + len(ch)) + b'WAVE' + ch)
    for name, mode in (('sus.sfz', 'loop_sustain'), ('cont.sfz', 'loop_continuous')):
        with open(os.path.join(d, name), 'w') as f:
            f.write('<global> ampeg_release=3\n<region> sample=sus.wav pitch_keycenter=60 loop_mode=%s '
                    'loop_start=4410 loop_end=17639\n' % mode)
    subprocess.run(['mmd', '-i', out, '::/samples/Feat'], check=True)
    # 150 more instruments in a folder of their own (the list has no limit: fm1-base cls_*)
    m = os.path.join(d, 'many_sfz')
    os.mkdir(m)
    for k in range(150):
        with open(os.path.join(m, 'inst_%03d.sfz' % ((k * 37) % 150)), 'w') as f:
            f.write('<region> sample=../Feat/ra.wav\n')
    subprocess.run(['mmd', '-i', out, '::/samples/Many'], check=True)
    subprocess.run(['mcopy', '-i', out] + [os.path.join(m, n) for n in sorted(os.listdir(m))] + ['::/samples/Many/'],
                   check=True)

    subprocess.run(['mcopy', '-i', out] + [os.path.join(j, n) for n in sorted(os.listdir(j))] +
                   [os.path.join(d, n) for n in ('feat.sfz', 'layers.sfz', 'sus.sfz', 'cont.sfz')] + ['::/samples/Feat/'],
                   check=True)

FACTORY = factory_files.files()

if __name__ == '__main__':
    main(sys.argv[1], '--multi' in sys.argv[2:], '--multi2' in sys.argv[2:])
