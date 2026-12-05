#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tests/card/card.xy's recordings: the stereo card samples sound for as long as they are held, steadily (no gap), both
channels at their own pitch (the file's 440 / 660 Hz: a ratio of 3 / 2 whatever the note).
   tests/card/check_audio.py DIR"""
import sys, wave
import numpy as np

def check(path, t0, t1):
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float) / 32768
    seg = x[int(t0 * r):int(t1 * r)]
    e = np.sqrt((seg[:len(seg) // 256 * 256, 0].reshape(-1, 256) ** 2).mean(1))
    db = 20 * np.log10(e + 1e-9)
    spread = db.max() - db.min()
    f = []
    for c in range(2):
        s = seg[:8192, c]
        k = np.argmax(abs(np.fft.rfft(s * np.hanning(len(s)))))
        f.append(k * r / len(s))
    ratio = f[1] / f[0] if f[0] else 0
    ok = spread < 3.0 and db.min() > -60 and abs(ratio - 1.5) < 0.02
    print('%s %s: %.1f .. %.1f s level %.1f .. %.1f dB, L %.1f Hz R %.1f Hz (ratio %.3f)' %
          ('  ok' if ok else 'FAIL', path, t0, t1, db.min(), db.max(), f[0], f[1], ratio))
    return ok

d = sys.argv[1]
ok = check(d + '/card_pad.wav', 0.1, 2.9) & check(d + '/card_loop.wav', 0.1, 2.0) & check(d + '/card_dd4.wav', 0.1, 2.9)
sys.exit(0 if ok else 1)
