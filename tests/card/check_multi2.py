#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tests/card/multi2.xy's recordings: round robins taking turns, a region from its offset, a release region, and the
velocity layers kept of an instrument too big (the strongest frequency of each, and how soon the note sounds).
   tests/card/check_multi2.py DIR"""
import sys, wave
import numpy as np

def read(path):
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float) / 32768
    return x[:, 0], r

def freq(x, r, t0, t1):
    s = x[int(t0 * r):int(t1 * r)]
    s = s[:16384]
    k = np.argmax(abs(np.fft.rfft(s * np.hanning(len(s)))))
    return k * r / len(s)

def onset(x, r):                                   # the first 5 ms block at half the note's level (its median), s
    n = int(0.005 * r)
    e = np.array([np.sqrt((x[i:i + n] ** 2).mean()) for i in range(0, len(x) - n, n)])
    on = np.nonzero(e > 0.5 * np.median(e[e > 1e-5]))[0] if (e > 1e-5).any() else []
    return on[0] * n / r if len(on) else 99.0

bad = 0
def check(ok, what):
    global bad
    print(('  ok ' if ok else 'FAIL ') + what)
    bad += not ok

d = sys.argv[1]
for name, want in (('card_ms_rr1.wav', 220.0), ('card_ms_rr2.wav', 330.0), ('card_ms_off.wav', 440.0),
                   ('card_ms_soft.wav', 200.0), ('card_ms_top.wav', 1000.0)):
    x, r = read(d + '/' + name)
    f = freq(x, r, 0.02, 0.15) if 'off' in name else freq(x, r, 0.05, 0.45)   # (the offset's: its first 150 ms, where
                                                       # the 100 Hz before it would be)
    check(abs(f - want) < want * 0.02, '%s: %.1f Hz (want %.1f)' % (name, f, want))
x, r = read(d + '/card_ms_off.wav')
t = onset(x, r)
check(t < 0.03, 'card_ms_off.wav: sounds %.0f ms in (the offset skipped, its start in flash)' % (t * 1000))
x, r = read(d + '/card_ms_rel.wav')
f = freq(x, r, 0.05, 0.3)
check(abs(f - 880.0) < 880.0 * 0.02, 'card_ms_rel.wav: %.1f Hz after the key let go (want 880.0)' % f)
for name, late in (('card_ms_sus.wav', 550.0), ('card_ms_cont.wav', 330.0)):   # (held 0.8 s, then let go)
    x, r = read(d + '/' + name)
    held, after = freq(x, r, 0.3, 0.75), freq(x, r, 1.9, 2.7)
    check(abs(held - 330.0) < 7 and abs(after - late) < late * 0.02,
          '%s: %.1f Hz held, %.1f Hz a second after it is let go (want 330, %.0f)' % (name, held, after, late))
sys.exit(1 if bad else 0)
