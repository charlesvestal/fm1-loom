#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Pan at its ends (#170): a kit and a synth track at -64 and +63 leave nothing on the other side (their sends and
inserts off), and in the middle both sides are alike.
  tests/host/pan_test.py LOOM_HOST OUT_DIR"""
import array, math, os, subprocess, sys, wave

host, out = sys.argv[1:3]
os.makedirs(out, exist_ok=True)
s = ["wait 300", "master 4096"]
cases = [(t, p) for t in (1, 2) for p in (0, 64, 127)]
for t, p in cases:                                   # (a project of its own each: that track's notes alone)
    s += ["projnew", "wait 50", "mst comp 0", "mst pump 0",
          "hits 1 1 1 x...x...x...x..." if t == 1 else "notes 2 1 1 8 100 A3"]
    s += ["knob %d %s 0" % (t, k) for k in ("send1", "send2", "ctype", "itype")]
    s += ["knob %d pan %d" % (t, p), "wait 1500", "tap PLAY", "wait 450", "wav %d_%d.wav" % (t, p), "wait 1900",
          "wavstop", "tap PLAY", "wait 1500"]            # (a kit's pan glides there over its next hit, 10 ms: past it)
with open(os.path.join(out, "pan.xy"), "w") as f:
    f.write("\n".join(s) + "\n")
subprocess.run([host, os.path.join(out, "pan.xy"), out], check=True, stdout=subprocess.DEVNULL)
fails = 0
for t, p in cases:
    with wave.open(os.path.join(out, "%d_%d.wav" % (t, p))) as w:
        x = array.array("h", w.readframes(w.getnframes()))
    l, r = (math.sqrt(sum(v * v for v in x[c::2]) / (len(x) // 2)) + 1e-3 for c in (0, 1))
    d = 20 * math.log10(r / l)                       # the right over the left, dB
    ok = l + r > 100 and (d < -60 if p == 0 else d > 60 if p == 127 else abs(d) < 0.5)
    fails += not ok
    print("%s %s pan %+d: right over left %.1f dB" % ("  ok  " if ok else "FAIL  ", "kit  " if t == 1 else "synth", p - 64, d))
sys.exit(fails != 0)
