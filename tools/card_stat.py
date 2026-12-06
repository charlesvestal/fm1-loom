#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The card build on an attached FM-1, for measuring its streams (app/samples.c SMP_CLOAD, SMP_CPARAM, SMP_CSTAT).

  tools/card_stat.py load SLOT PATH [pcm|dd4]   a file on the card into user slot SLOT (1..32), as it is or packed
                                         (a 16-bit or DD4 copy made in /LOOM8/PACK); prints cse_load's answer
  tools/card_stat.py param T P V         track T's (1..) parameter P (0..) set to V (as the simulator's "param")
  tools/card_stat.py stat [--reset]      the card's counts since the last reset: reads, their time, the main loop's
                                         longest pass while a stream played, dry frames, xruns
  tools/card_stat.py watch S             stat every second for S seconds (each line the change in that second)

Needs mido + python-rtmidi."""
import sys
import time

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from perf_read import Port, HDR  # noqa: E402

CLOAD, CPARAM, CSTAT = 35, 36, 37
TICK_US = 24.0                      # plat_cycles: the 24 MHz timer
NAMES = ["t", "reads", "secs", "rd_sum", "rd_worst", "gap_worst", "dry", "pumps", "streaming", "xruns", "noring", "pool_used", "pool", "play_t", "play_n", "cuts", "cuts_rc", "free", "khz", "crc", "retries", "timeouts", "shared", "frame_worst", "input_worst", "steal_fade", "steal_cut", "dry_start", "dry_kit", "dry_kit_start"]


def ask(port, cmd, args, timeout=3.0):
    import mido
    port.out.send(mido.Message("sysex", data=HDR + [cmd] + list(args)))
    t0 = time.time()
    while time.time() - t0 < timeout:
        for m in port.inp.iter_pending():
            if m.type == "sysex" and list(m.data[:4]) == HDR + [cmd]:
                return list(m.data[4:])
        time.sleep(0.002)
    raise TimeoutError("card_stat: no reply")


def stat(port, reset=False):
    d = ask(port, CSTAT, [64] if reset else [])
    n = d[0]
    v = [sum(d[1 + 5 * i + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for i in range(n)]
    return dict(zip(NAMES, v))


def show(s, a=None):
    if a:
        d = {k: (s.get(k, 0) - a.get(k, 0)) & 0xFFFFFFFF for k in ("reads", "secs", "rd_sum", "dry", "pumps", "xruns", "shared", "steal_fade", "steal_cut", "dry_start", "dry_kit", "dry_kit_start")}
    else:
        d = s
    mean = d["rd_sum"] / d["reads"] / TICK_US if d["reads"] else 0.0
    kbs = d["secs"] * 512 / 1024.0
    print(f"reads {d['reads']:6d}  {kbs:8.0f} KB  mean read {mean:6.0f} us  worst read {s['rd_worst'] / TICK_US:6.0f} us"
          f"  worst loop gap {s['gap_worst'] / TICK_US / 1000:6.1f} ms  dry {d['dry']:7d}  pumps {d['pumps']:6d}"
          f"  streaming {s['streaming']}  xruns {d['xruns']}  no ring {s.get('noring', 0)}"
          f"  pool {s.get('pool_used', 0)}/{s.get('pool', 0)}"
          + (f"  cs_play {s['play_t'] / TICK_US * 1000 / s['play_n']:.0f} ns a frame" if s.get("play_n") else "")
          + (f"  slice starts {s['cuts']} (last write {s['cuts_rc'] - 64}), {s['free']} sectors free" if "cuts" in s else "")
          + (f"  card {s['khz']} kHz, crc errors {s['crc']}, retries {s['retries']}, timeouts {s['timeouts']}" if "khz" in s else "")
          + (f"  shared {d['shared']}" if "shared" in s else "")
          + (f"  worst frame {s['frame_worst'] / TICK_US / 1000:.1f} ms, worst input {s['input_worst'] / TICK_US / 1000:.1f} ms"
             if "frame_worst" in s else "")
          + (f"  rings taken: fading {d['steal_fade']}, sounding {d['steal_cut']}" if "steal_cut" in s else "")
          + (f"  dry: cs_play (the sample engine) starts {d['dry_start']}, later"
             f" {d['dry'] - d['dry_start'] - d.get('dry_kit', 0)}; cs_win (slice, kit, tulle's windows)"
             f" {d.get('dry_kit', 0)}, starts {d.get('dry_kit_start', 0)}" if "dry_start" in s else ""))


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    port = Port()
    if a[0] == "load":
        codec = {"pcm": 1, "dd4": 3}.get(a[3], 0) if len(a) > 3 else 0
        rc = ask(port, CLOAD, [int(a[1]) - 1, codec] + [ord(c) & 127 for c in a[2]], timeout=180.0)[0] - 64
        print(f"load {a[1]} {a[2]}: {rc}")
        sys.exit(1 if rc else 0)
    if a[0] == "param":
        p = int(a[2])
        rc = ask(port, CPARAM, [int(a[1]) - 1, p & 127, p >> 7, int(a[3]) & 127])[0]
        sys.exit(rc)
    if a[0] == "stat":
        show(stat(port, "--reset" in a))
        return
    if a[0] == "streams":                     # every card stream playing (voices 0-15, the kits' 16 on)
        for i in range(int(a[1]) if len(a) > 1 else 28):
            d = ask(port, CSTAT, [32, i])
            v = [sum(d[1 + 5 * k + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for k in range(d[0])]
            on, cap, hn, base, rd, hi, end, fps, dry, fl, frames, h0 = v
            if on or dry:
                print(f"stream {i}: {'on' if on else 'off'} fmt {fl >> 4} pk {fl & 15} ring {cap} head {hn} at {h0}"
                      f" base {base} rd {rd} hi {hi} ahead {hi - rd if hi > rd else 0} end {end} of {frames},"
                      f" {fps} fps, dry {dry}")
        return
    if a[0] == "watch":
        prev = stat(port, True)
        for _ in range(int(a[1])):
            time.sleep(1.0)
            s = stat(port, True)
            show(s, {k: 0 for k in s})
            prev = s
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
