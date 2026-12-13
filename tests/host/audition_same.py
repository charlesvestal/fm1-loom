# SPDX-License-Identifier: MPL-2.0
"""AUDITION on a kit key (tests/scenarios/audition.xy, tests/card/audition_kit.xy): aud_kit1.wav and aud_kit2.wav in DIR,
the second with the key and its track turned down, pitched, filtered and sent to the effects, are the same plain
sample, from their first frame that sounds on.
   audition_same.py DIR"""
import array
import sys
import wave


def sound(path):
    with wave.open(path) as w:
        assert w.getsampwidth() == 2 and w.getnchannels() == 2, path
        x = array.array("h", w.readframes(w.getnframes()))
    if sys.byteorder == "big":
        x.byteswap()
    first = next((i for i, v in enumerate(x) if v), len(x))
    return x[first & ~1:]


d = sys.argv[1]
a, b = sound(d + "/aud_kit1.wav"), sound(d + "/aud_kit2.wav")
n, peak = min(len(a), len(b)), max((abs(v) for v in a), default=0)
ok = n > 2 * 22050 and peak > 300 and a[:n] == b[:n]
print("%s %s: a kit key's preview is the plain sample, whatever its settings (%d frames, peak %d)" %
      ("  ok" if ok else "FAIL", d, n // 2, peak))
sys.exit(0 if ok else 1)
