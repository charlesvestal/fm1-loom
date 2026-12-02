#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""A kit's inserts follow what moves their knobs, in the simulator (silent): a MOD lane, a step's lock and the shared
LFO, on each slot's mix and knobs. A lane or a lock that holds a value sounds as the knob at that value (the WAVs
compared, after the first hit), not as the knob under it; let go, the knob's sound is back.
  tests/kitslots.py HOST DIR"""
import array
import math
import os
import subprocess
import sys
import wave

HOST, DIR = sys.argv[1], sys.argv[2]
os.makedirs(DIR, exist_ok=True)
fails = checks = 0
DRIVE, TREMOLO = 1, 10                           # (efx.h: an effect without a phase of its own, and one with)
SLOT = {1: ("ctype", "camt", "ctone", "s1k3", "cmix"), 2: ("itype", "i1", "i2", "i3", "s2mix")}


def play(name, lines, scene=()):
    L = ["wait 300", "load 0", "projnew", "bpm 120", "hits 1 1 1 x.x.x.x.x.x.x.x.", "hits 1 1 5 .x.x.x.x.x.x.x.x", *lines,
         "scenedef 1 1 1 1 1 1 1 1 1 1", *scene, "wait 200", f"wav {name}.wav", "tap PLAY", "wait 3900", "tap PLAY", "wait 300",
         "wavstop"]
    path = f"{DIR}/{name}.xy"
    open(path, "w").write("\n".join(L) + "\n")
    r = subprocess.run([HOST, path, DIR], capture_output=True, text=True)
    if r.returncode:
        print("FAIL", name, r.stdout[-300:], r.stderr[-200:])
        sys.exit(1)
    w = wave.open(f"{DIR}/{name}.wav")
    assert w.getsampwidth() == 2
    x = array.array("h", w.readframes(w.getnframes()))
    k = next(i for i in range(len(x)) if abs(x[i]) > 30)
    return x[(k & ~1) + 2 * 4410:(k & ~1) + 2 * 160000]   # (from 0.1 s after the first hit, to 3.6 s)


def off(a, b):                                   # how far a is from b, dB (under b's level)
    n = min(len(a), len(b))
    d, e = sum((a[i] - b[i]) ** 2 for i in range(0, n)), sum(b[i] ** 2 for i in range(0, n))
    return 10 * math.log10((d + 1e-3) / (e + 1e-3))


def check(what, ok, got):
    global fails, checks
    checks += 1
    if not ok:
        fails += 1
        print(f"  FAIL {what}: {got}")


def lane(p, v, at=1):
    return ["modpat 1 16", f"modlane 1 1 {p} step", f"modval 1 1 {p} {at} {v}"]


for q, (t, k1, k2, k3, mix) in SLOT.items():
    for p, lo, hi in ((mix, 0, 127), (k1, 5, 120)):
        base = [f"param 1 {t} {DRIVE}", f"param 1 {k1} 120", f"param 1 {k2} 60", f"param 1 {mix} 127"]
        at = {v: play(f"knob{q}{p}{v}", base + [f"param 1 {p} {v}"]) for v in (lo, hi)}
        check(f"insert {q} {p}: its two values sound different", off(at[lo], at[hi]) > -25, f"{off(at[lo], at[hi]):.1f} dB")
        for knob, held in ((lo, hi), (hi, lo)):
            for how, extra, sc in (("a MOD lane", lane(p, held), ["scenemod 1 1"]), ("a step's lock", [f"lock 1 1 1 {p} {held}"] +
                                   [f"lock 1 1 {s} {p} {held}" for s in range(2, 17)], [])):
                y = play(f"{how[2:5].strip()}{q}{p}{held}", base + [f"param 1 {p} {knob}"] + extra, sc)
                a, b = off(y, at[held]), off(y, at[knob])
                check(f"insert {q} {p}: {how} holds {held} over the knob's {knob}", a < b - 20, f"{a:.1f} dB from it, {b:.1f} from the knob")
        # a muted MOD track: the knob's own sound
        y = play(f"mute{q}{p}", base + [f"param 1 {p} {hi}"] + lane(p, lo), ["scenemod 1 1", "scenemute 1 ..........x", "scene 1"])
        check(f"insert {q} {p}: a muted MOD track leaves the knob's", off(y, at[hi]) < -60, f"{off(y, at[hi]):.1f} dB")
# the effect's type by nothing else than its knob: an effect off stays off, whatever its mix's lane
dry = play("dry", [])
y = play("offlane", lane("cmix", 120), ["scenemod 1 1"])
check("no effect: a lane on its mix does nothing", off(y, dry) < -60, f"{off(y, dry):.1f} dB")
# the shared LFO on insert 1 (its first knob): moves the kit's
base = [f"param 1 ctype {DRIVE}", "param 1 camt 64", "param 1 ctone 60", "param 1 cmix 127"]
glfo = ["knob 9 ltype 1", "knob 9 lspeed 60", "knob 9 lamt 127", "knob 9 ldest 7", "knob 9 lx 1", "knob 9 lx2 0"]
a = play("glfo0", base)
check("the shared LFO moves a kit's insert 1", off(play("glfo1", base + glfo), a) > -30, "the same sound")
check("... and not a kit it does not reach", off(play("glfo2", base + glfo[:4] + ["knob 9 lx 2", "knob 9 lx2 0"]), a) < -60,
      "another sound")
print(f"kitslots: {checks} checks, {fails} failed")
sys.exit(1 if fails else 0)
