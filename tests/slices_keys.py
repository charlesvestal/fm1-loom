#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The Slices page's keys, in the simulator (silent):
  1. A key pressed selects the slice that is heard: for every octave, both ends of the keys and between, five and eleven
     slices, every play mode, player and conductor mode (its chord set, and changed between two presses), the slice
     selected is the one of a note the sequencer played on its track (its MIDI note out), and, where the key alone is
     played (no player, hold, random), the slice the newest voice plays.
  2. A held key's note ends when it is let go: for every event that can come meanwhile, with two keys let go in either
     order, for every player, following the conductor (its chord changed meanwhile) and not, and with keys pressed in
     step record (the main loop's, not the tick's): nothing is left held (expect keysheld 0: voices, the players' keys
     and notes, MIDI notes without their off, the panel's keys).
  tests/slices_keys.py HOST DIR [EVENT ...]"""
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HOST, DIR = sys.argv[1], sys.argv[2]
ONLY = sys.argv[3:]
START = ["wait 300", "samples build/gen/cuts_bank.bin", "projnew", "spin ALGO 2", "expect trk 3", "param 3 0 7",
         "param 3 1 17", "param 3 2 4", "param 3 4 127", "knob 3 chan 1", "tap GLO", "tap GLO", "tap SEL",
         "row NOTES OUT", "spin ALGO 1"]                 # (SETTINGS > MIDI, the list left open: CLOCK below)
PAGE = ["tap EDIT", "turn SELECT 1", "expect page Slices"]
COND = ["brainkey 62 on", "wait 40", "brainkey 62 off", "wait 40"]


def run(name, lines):
    path = os.path.join(DIR, name + ".xy")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    r = subprocess.run([HOST, path, DIR], capture_output=True, text=True)
    return r.returncode, r.stdout


def heard(job):
    """one setup: every octave's keys"""
    mode, player, follow, slices = job
    name = "keys_m%d_p%d_f%d_n%d" % job
    root, n = (60, 11) if slices == 11 else (53, 5)
    L = START + (["samples build/gen/cuts_sizes.bin", "param 3 1 20"] if slices == 11 else [])
    L += ["knob 3 vmode %d" % mode, "knob 3 player %d" % player, "knob 3 brain %d" % follow] + COND + PAGE + ["wait 30"]
    keys = []
    for octv in range(-4, 5):
        if octv == -4:
            L += ["tap OCT-"] * 4
        else:
            L += ["tap OCT+"]
        for k in (0, 1, 7, 13, 26):
            if octv == 0 and k == 13:                # (another chord between two presses)
                L += ["brainkey 65 on", "wait 40", "brainkey 65 off", "wait 40"]
            L += ["out", "key %d down" % k, "wait 40", "expect slicenow 3 99", "expect sel 99", "wait 300", "out",
                  "key %d up" % k, "wait 30"]
            keys.append((octv, k))
    L += ["knob 3 player 0", "wait 1500", "expect keysheld 0"]
    code, out = run(name, L)
    body = out[out.index('page "Slices"'):]
    got = re.findall(r"expect slicenow == 99, got (\d+)\n.*?expect sel == 99, got (\d+)\n((?:.*\n)*?)(?=FAIL expect slicenow|FAIL expect keysheld|  ok keysheld)", body)
    bad = []
    if len(got) != len(keys):
        return 0, ["%s: %d presses read of %d" % (name, len(got), len(keys))]
    for (octv, k), (now, sel, rest) in zip(keys, got):
        # this press's notes: up to its own key's end (the out before the next press starts the next's)
        notes = [int(x, 16) for x in re.findall(r"out 92 ([0-9A-F]{2}) [0-9A-F]{2} -> USB", rest)]
        want = {(x - root) % n + 1 for x in notes}
        if not notes or int(sel) not in want:
            bad.append("%s: octave %d key %d: selected %s, notes %s: slices %s" % (name, octv, k, sel, notes, sorted(want)))
        if player in (0, 3, 4) and now != sel:
            bad.append("%s: octave %d key %d: selected %s, %s plays" % (name, octv, k, sel, now))
    if "ok keysheld == 0" not in out:
        bad.append("%s: a note is left held" % name)
    return len(keys), bad


EV = {
    "none": [], "OCT+, split": ["tap OCT+"], "OCT-, joined": ["tap OCT-"],
    "OCT+ down at the release": ["press OCT+"], "SELECT": ["turn SELECT 1"], "EDIT": ["tap EDIT"], "SEQ": ["tap SEQ"],
    "HOME": ["press HOME", "release HOME"], "GLO": ["tap GLO"], "FX": ["tap FX"], "Mix key": ["tap GLO", "tapkey b4"],
    "track": ["turn ALGO 1"], "track and back": ["turn ALGO 1", "turn ALGO -1"], "kit track": ["turn ALGO -2"],
    "conductor track": ["turn ALGO 6"], "THROW track": ["turn ALGO 7"], "WEAVE track": ["turn ALGO 8"],
    "MOD track": ["turn ALGO 9"], "engine": ["param 3 0 2"], "engine, a kit": ["param 3 0 8"],
    "engine, MIDI": ["param 3 0 9"], "engine, EDIT held": ["press EDIT", "turn ALGO 1", "release EDIT"],
    "sample": ["param 3 1 18"], "no sample": ["param 3 1 40"], "bank": ["samples build/gen/cuts_sizes.bin"],
    "SLICES": ["param 3 2 3"], "preset": ["tap EDIT", "turn PRESET 1"], "Program Change": ["midi C2 05 00"],
    "pattern": ["tap SEQ", "turn PRESET 1"], "scene": ["scene 2"],
    "undo of an edit": ["tap OCT+", "wait 20", "press HOME", "tap REC", "release HOME"],
    "undo and redo": ["tap OCT+", "press HOME", "tap REC", "tap PLAY", "release HOME"],
    "undo of a sound": ["tap EDIT", "spin K3 5", "press HOME", "tap REC", "release HOME"],
    "undo of an engine": ["param 3 0 2", "wait 20", "press HOME", "tap REC", "release HOME"],
    "list": ["tap SEL"], "list, ADD POINT": ["tap SEL", "tap SEL"], "a third key in a list": ["tap SEL", "tapkey w6"],
    "ALL NOTES OFF": ["tap HOME", "tap SEL", "row ALL NOTES OFF", "tap SEL"],
    "question": ["tap GLO", "tap SEL", "row NEW PROJECT", "tap SEL"],
    "question, yes": ["tap GLO", "tap SEL", "row NEW PROJECT", "tap SEL", "tap SEL"],
    "SAVE": ["tap SAVE"], "play": ["tap PLAY"], "play and stop": ["tap PLAY", "wait 300", "tap PLAY"],
    "MIDI start": ["midi FA 00 00", "clock 12", "expect playing 1"], "MIDI start and stop": ["midi FA 00 00", "clock 12", "expect playing 1", "midi FC 00 00"],
    "player arp": ["knob 3 player 1"], "player strum": ["knob 3 player 2"], "player hold": ["knob 3 player 3"],
    "player random": ["knob 3 player 4"], "player off": ["knob 3 player 0"], "mono": ["knob 3 vmode 1"],
    "MIDI OUT off": ["knob 3 chan 0"], "conductor mode": ["knob 3 brain 1"], "chord": COND, "step record": ["tap REC"],
    "live record": ["tap PLAY", "press REC", "wait 60", "release REC"],
    "the same note over MIDI": ["midi 92 39 64", "midi 82 39 00"], "octave on Play": ["turn SELECT 1", "tap OCT+"],
    "octave and the keys 12 up": ["turn SELECT 1", "tap OCT+", "key w9 down", "wait 20", "key w9 up"],
}
CLOCK = ("MIDI start", "MIDI start and stop")


def held(job):
    ev, follow, player, rec, order = job
    name = "held_%s_f%d_p%d_r%d_o%d" % (re.sub(r"\W+", "_", ev), follow, player, rec, order)
    L = list(START)
    if ev in CLOCK:
        L += ["row CLOCK", "turn ALGO -3", "turn ALGO 1"]   # (CLOCK in SETTINGS > MIDI: internal, then receive)
    L += ["knob 3 player %d" % player, "knob 3 brain %d" % follow] + PAGE + ["wait 60"]
    L += ["expect keysheld 0", "out"]
    if rec:
        L += ["tap REC"]
    L += ["key w2 down", "key w4 down", "wait 40", "expect keysheld >1"] + (COND if follow else []) + EV[ev] + ["wait 60"]
    L += ["key %s up" % k + "\nwait 30" for k in (("w2", "w4") if order else ("w4", "w2"))]
    if ev == "OCT+ down at the release":
        L += ["release OCT+"]
    if ev in ("play", "live record"):
        L += ["tap PLAY"]
    if ev == "MIDI start":
        L += ["midi FC 00 00"]
    if player == 3 or ev == "player hold":           # (hold keeps its notes, as it should, till a stop)
        L += ["knob 3 player 0"]
    L += ["wait 1500", "out", "expect keysheld 0"]
    code, out = run(name, L)
    bad = [x.strip() for x in out.splitlines() if x.lstrip().startswith("FAIL")]
    ons, offs = len(re.findall(r"out 92 ", out)), len(re.findall(r"out 82 ", out))
    if code or not out.rstrip().splitlines()[-1].startswith("host:"):
        bad.append("exit %d: %s" % (code, out[-300:].replace("\n", " | ")))
    if not ons and not bad:
        bad.append("no note went out")
    return 1, ["%s: %s" % (name, "; ".join(bad[-4:]))] if bad else []


def main():
    os.makedirs(DIR, exist_ok=True)
    jobs = [] if ONLY else [(heard, (m, p, f, s)) for s in (5, 11) for m in range(4) for p in range(5) for f in range(5)
                            if not m or not (p or f)]
    n_heard = len(jobs)
    for ev in ONLY or EV:
        for order in (0, 1):
            jobs += [(held, (ev, f, p, 0, order)) for f in (0, 3) for p in range(5)]
            jobs.append((held, (ev, 0, 0, 1, order)))
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        res = list(ex.map(lambda j: j[0](j[1]), jobs))
    fails = [b for _, bad in res for b in bad]
    print("slices_keys: %d presses in %d setups, %d cases of held keys (%d events)" % (
        sum(n for n, _ in res[:n_heard]), n_heard, len(jobs) - n_heard, len(ONLY or EV)))
    for f in fails[:40]:
        print("  FAIL", f)
    if len(fails) > 40:
        print("  FAIL and %d more" % (len(fails) - 40))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
