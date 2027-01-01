#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tests/card/multi.xy's recordings: each note sounding at the pitch of the region it should play (the strongest
frequency of each channel while held), and steadily (no gap: the stream kept up). And its last two screenshots: a number
with no instrument in it has the picture of none.
   tests/card/check_multi.py DIR"""
import sys, wave
import numpy as np
from PIL import Image

def peak(path, t0, t1):
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float) / 32768
    seg = x[int(t0 * r):int(t1 * r)]
    e = np.sqrt((seg[:len(seg) // 256 * 256, 0].reshape(-1, 256) ** 2).mean(1))
    db = 20 * np.log10(e + 1e-9)
    f = []
    for c in range(2):
        s = seg[:16384, c]
        k = np.argmax(abs(np.fft.rfft(s * np.hanning(len(s)))))
        f.append(k * r / len(s))
    return f, db.min(), db.max()

CASES = [('card_ms_lo.wav', 0.6, 220.0, None), ('card_ms_hi.wav', 0.6, 659.26, None),
         ('card_ms_loud.wav', 1.5, 440.0, 660.0), ('card_ms_vel.wav', 0.6, 220.0, 330.0)]
bad = 0
for name, held, fl, fr in CASES:
    f, lo, hi = peak(sys.argv[1] + '/' + name, 0.05, held - 0.05)
    ok = abs(f[0] - fl) < fl * 0.015 and (fr is None or abs(f[1] - fr) < fr * 0.015) and lo > -60 and hi - lo < 3.0
    print('%s %s: L %.1f Hz R %.1f Hz (want %.1f%s), level %.1f .. %.1f dB' %
          ('  ok' if ok else 'FAIL', name, f[0], f[1], fl, ' / %.1f' % fr if fr else '', lo, hi))
    bad += not ok
none, empty = (Image.open(sys.argv[1] + '/card_multi_%s.png' % n).convert('RGB').crop((0, 40, 240, 150)) for n in ('none', 'empty'))
ok = none.tobytes() == empty.tobytes()
print('%s card_multi_empty.png: %s' % ('  ok' if ok else 'FAIL', 'no instrument' if ok else 'not what none shows'))
bad += not ok
sys.exit(1 if bad else 0)
