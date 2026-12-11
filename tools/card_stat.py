#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The card build on an attached FM-1, for measuring its streams (app/samples.c SMP_CPARAM, SMP_CSTAT). Samples come
from the card's folder /samples (fm1-base cards), picked with the sample knob.

  tools/card_stat.py param T P V         track T's (1..) parameter P (0..) set to V (as the simulator's "param")
  tools/card_stat.py stat [--reset]      the card's counts since the last reset: reads, their time, the main loop's
                                         longest pass while a stream played, dry frames, xruns
  tools/card_stat.py watch S             stat every second for S seconds (each line the change in that second)
  tools/card_stat.py check start|stop|show   a test build's read check (FM1B_SD_CHECK=1: app.c ck_tick) of
                                         /samples/sdck.wav, every block marked with its number

Needs mido + python-rtmidi."""
import sys
import time

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from perf_read import Port, HDR  # noqa: E402

CPARAM, CSTAT, CCHECK, CDRY, CCHUNK, CSTALL = 36, 37, 38, 39, 40, 41
TICK_US = 24.0                      # plat_cycles: the 24 MHz timer
NAMES = ["t", "reads", "secs", "rd_sum", "rd_worst", "gap_worst", "dry", "pumps", "streaming", "xruns", "noring", "pool_used", "pool", "play_t", "play_n", "cuts", "cuts_rc", "free", "khz", "crc", "retries", "timeouts", "shared", "frame_worst", "why_token", "why_silent", "token", "dry_start", "cl_j", "cj_j", "csm_job", "which", "p_wall", "p_steps", "p_waits", "p_open", "p_pack", "p_flash", "p_erase", "miss_w", "miss_r", "hot_j", "hot_n", "held", "u_pkts", "u_under", "u_over", "u_missed", "u_stalls", "u_alt", "load_rc", "hold_f", "hs", "slow_us", "slow_ms", "lend_us", "lend_ms", "now_ms", "stops", "stop_late", "stop_bad", "stop_raw", "garbled",
         "drive", "ud_cmds", "ud_blocks", "ud_busy", "ud_resets", "ud_stalls", "ud_lost", "ud_hold", "ud_wait", "ud_errs"]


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
        d = {k: (s.get(k, 0) - a.get(k, 0)) & 0xFFFFFFFF for k in ("reads", "secs", "rd_sum", "dry", "pumps", "xruns", "shared", "dry_start")}
    else:
        d = s
    mean = d["rd_sum"] / d["reads"] / TICK_US if d["reads"] else 0.0
    kbs = d["secs"] * 512 / 1024.0
    print(f"reads {d['reads']:6d}  {kbs:8.0f} KB  mean read {mean:6.0f} us  worst read {s['rd_worst'] / TICK_US:6.0f} us"
          f"  worst loop gap {s['gap_worst'] / TICK_US / 1000:6.1f} ms  dry {d['dry']:7d} (at starts {d.get('dry_start', 0)})  pumps {d['pumps']:6d}"
          f"  streaming {s['streaming']}  xruns {d['xruns']}  no ring {s.get('noring', 0)}"
          f"  pool {s.get('pool_used', 0)}/{s.get('pool', 0)}"
          + (f"  cs_play {s['play_t'] / TICK_US * 1000 / s['play_n']:.0f} ns a frame" if s.get("play_n") else "")
          + (f"  slice starts {s['cuts']} (last write {s['cuts_rc'] - 64}), {s['free']} sectors free" if "cuts" in s else "")
          + (f"  card {s['khz']} kHz, crc errors {s['crc']}, retries {s['retries']}, timeouts {s['timeouts']}" if "khz" in s else "")
          + (f"  shared {d['shared']}" if "shared" in s else "")
          + (f"  failures: error token {s['why_token']} (last 0x{s['token']:02x}), card silent {s['why_silent']}, "
             f"other {max(0, s['retries'] - s['crc'] - s['why_token'] - s['why_silent'])}" if "why_token" in s else "")
          + ("  starts written in %.0f ms: %d steps, %d waits; open %.0f, pack %.0f, flash %.0f, erase %.0f ms"
             % (s["p_wall"] / 24000, s["p_steps"], s["p_waits"], s["p_open"] / 24000, s["p_pack"] / 24000,
                s["p_flash"] / 24000, s["p_erase"] / 24000) if "p_erase" in s else "")
          + ("  misses %d noted, %d read, hot slot %d (%d)" % (s["miss_w"], s["miss_r"], (s["hot_j"] ^ 0x80000000) - 0x80000000, s["hot_n"]) if "hot_n" in s else "")
          + (f"  erases that silenced the sound {s['held']}" if "held" in s else "")
          + ("  jobs: load %d, starts %d, copies %d, waiting %d" % tuple((s[k] ^ 0x80000000) - 0x80000000 for k in ("cl_j", "cj_j", "csm_job", "which")) if "which" in s else "")
          + (f"  USB audio to the computer (alt {s['u_alt']}): {s['u_pkts']} packets, {s['u_under']} run dry, "
             f"{s['u_over']} overfull, {s['u_missed']} missed, {s['u_stalls']} stalls" if "u_alt" in s else "")
          + (f"  last load {s['load_rc'] - 1000}" if "load_rc" in s else "")
          + (f"  frames held waiting {s['hold_f']}" if "hold_f" in s else "")
          + (f"  worst frame {s['frame_worst'] / TICK_US / 1000:.1f} ms"
             if "frame_worst" in s else ""))


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    port = None if a[0] == "drivebench" and "--file" in a else Port()   # (the drive's file: no FM-1 needed)
    if a[0] == "param":
        p = int(a[2])
        rc = ask(port, CPARAM, [int(a[1]) - 1, p & 127, p >> 7, int(a[3]) & 127])[0]
        sys.exit(rc)
    if a[0] == "stalls":                      # the last main-loop passes past 80 ms: where their time went (us)
        d = ask(port, CSTALL, [])
        K = ["at_ms", "gap", "outside", "pump", "cse_tick", "fixed", "frame"]
        num = lambda o: sum(d[o + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF
        print(f"frames drawn {num(1)}  at {num(6)} ms")
        for r in range(d[0]):
            v = [num(11 + 5 * (r * len(K) + i)) for i in range(len(K))]
            print("  ".join(f"{k} {x}" for k, x in zip(K, v)))
        return
    if a[0] == "regions":                     # the multi engine's regions: placed, loaded, failed, the share's numbers
        d = ask(port, CCHUNK, [0, 3, 0])
        v = [sum(d[1 + 5 * i + q] << (7 * q) for q in range(5)) & 0xFFFFFFFF for i in range((len(d) - 1) // 5)][:d[0]]
        print(f"regions placed {v[0]}, loaded {v[1]}, failed {v[2]}; card samples want {v[3]} sectors, regions at most "
              f"{v[4]}, budget {v[5]}; loading region {int(v[6]) - 1}, a card load going {v[7]}")
        print("instruments' regions in their files: " + " ".join(str(x) for x in v[8:]))
        return
    if a[0] == "flash":                       # the flash's use: each slot's sectors (start, copies, slice starts)
        v = []
        for part in range(40):                   # (a part a reply: as many as the slots need)
            d = ask(port, CCHUNK, [0, 2, part])
            v += [sum(d[1 + 5 * i + q] << (7 * q) for q in range(5)) & 0xFFFFFFFF for i in range((len(d) - 1) // 5)]
            if len(v) >= d[0]:
                break
        v = v[:d[0]]
        tot = [0, 0, 0]
        run = [x & 0xFFFF for x in v if x & 0x40000000 and not x & 0x80000000]
        lean = [x for x in v if x & 0x20000000 and not x & 0xC0000000]
        v = [x for x in v if not (x & 0x60000000 and not x & 0x80000000)]
        if lean:
            print(f"lean numbers (the multi engine's regions): {(lean[0] >> 16) & 0xFF} entries, {lean[0] & 0xFFFF} sectors")
        print(f"longest free run: {run[0] if run else '?'} sectors")
        for i in range(0, len(v) - 4, 4):
            print(f"slot {v[i]:>2}: start {v[i + 1]:>2}  copies {v[i + 2]:>2}  slice starts {v[i + 3]:>2}")
            for q in range(3):
                tot[q] += v[i + 1 + q]
        print(f"in all: starts {tot[0]}, copies {tot[1]}, slice starts {tot[2]}, free {v[-1] & 0x7FFFFFFF}")
        return
    if a[0] == "chunks":                      # chunks J [want]: slot J's slice starts as stored (or as wanted)
        j, want, v = int(a[1]), int(len(a) > 2 and a[2] == "want"), []
        for part in range(4):
            d = ask(port, CCHUNK, [j, want, part])
            n = d[0]
            v += [sum(d[1 + 5 * i + q] << (7 * q) for q in range(5)) & 0xFFFFFFFF for i in range((len(d) - 1) // 5)]
            if len(v) >= n:
                break
        if a[1:2] and len(a) > 2 and a[2] == "use":
            pass
        print(f"frames {v[0]}  start {v[1]}  entry {['none', 'this', 'stale'][v[2]]}  starts {v[3]}")
        for i in range(v[3]):
            print(f"  {v[4 + 2 * i]:>9}  +{v[5 + 2 * i]}")
        return
    if a[0] == "dry":                         # the last dry starts (app.c card_dry_log)
        d = ask(port, CDRY, [])
        K = ["stream", "trk", "ms", "dry", "frames", "fmt", "hpk", "h0", "head_n", "base", "hi", "rd", "fps", "cap"]
        for r in range(d[0]):
            v = [sum(d[1 + 5 * (r * len(K) + i) + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for i in range(len(K))]
            print("  ".join(f"{k} {x}" for k, x in zip(K, v)))
        return
    if a[0] == "drivebench":                  # a test build's bench of the last USB drive found (app.c drive_bench):
        us = lambda t: t / 24.0              # from the FM-1, or --file F: the usbbench.txt it left on the drive
        if "--file" in a:
            rows = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in open(a[a.index("--file") + 1]) if l.strip()}
            v = [1] + rows["seq16"] + rows["rand1"]
            s = rows["stats"]
            print(f"USB drive: {s[0]} commands, {s[1]} stream blocks, {s[2]} not ready yet, longest block held the "
                  f"loop {us(s[6]) / 1000:.2f} ms, longest first packet {us(s[7]) / 1000:.2f} ms; errors {s[8]} "
                  f"(stalls {s[4]}, resets {s[3]}), drive lost {s[5]}")
        else:
            d = ask(port, CCHECK, [4])
            v = [sum(d[1 + 5 * i + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for i in range(d[0])]
            print(f"USB drives benched since power-on: {v[0]}")
        for name, k, o in (("16 blocks in a row", 16, v[1:14]), ("1 block at random places", 1, v[14:27])):
            n, blocks = 64, max(1, o[5])
            if not o[10]:
                continue
            print(f"  {name} x {n}: {us(o[10]) / n / 1000:.2f} ms a read (longest {us(o[11]) / 1000:.1f}), "
                  f"{blocks * 512 / (us(o[10]) / 1e6) / 1024:.0f} KB/s, errors {o[12]}; command {us(o[7]) / n:.0f} us, "
                  f"first packet {us(o[0]) / n:.0f} us, later blocks' first packets "
                  f"{us(o[1]) / max(1, blocks - n):.1f} us, a block's other packets {us(o[2]) / blocks:.0f} us, "
                  f"status {us(o[4]) / n:.0f} us")
        return
    if a[0] == "bench":                       # a test build's bench (FM1B_SD_PROF): bench seq|rand K N [multi]
        rnd, k, n = int(a[1] == "rand"), int(a[2]), int(a[3])
        d = ask(port, CCHECK, [3, rnd, k, max(1, n // 8), {"multi": 2}.get(a[4] if len(a) > 4 else "", 0)],
                timeout=120.0)
        v = [sum(d[1 + 5 * i + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for i in range(d[0])]
        n = max(1, n // 8) * 8
        us = lambda t: t / 24.0
        blocks = max(1, v[5])
        drv = stat(port).get("drive", 0)
        if drv:                              # (the USB drive: a READ(10) a read, its blocks' packets timed)
            print(f"bench USB drive {a[1]} k {k} x {n}: {us(v[10]) / n / 1000:.2f} ms a read (longest "
                  f"{us(v[11]) / 1000:.1f}), {blocks * 512 / (us(v[10]) / 1e6) / 1024:.0f} KB/s, errors {v[12]}; a "
                  f"read's parts (us): command {us(v[7]) / n:.0f}, first packet {us(v[0]) / n:.0f}, later blocks' first "
                  f"packets {us(v[1]) / max(1, blocks - n):.1f} each, a block's other packets {us(v[2]) / blocks:.0f}, "
                  f"status {us(v[4]) / n:.0f}" + (" (whole blocks waited for)" if len(a) > 4 and a[4] == "multi" else ""))
            return
        print(f"bench {a[1]} k {k} x {n}: {us(v[10]) / n / 1000:.2f} ms a read (longest {us(v[11]) / 1000:.1f}), "
              f"{blocks * 512 / (us(v[10]) / 1e6) / 1024:.0f} KB/s, errors {v[12]}; a read's parts (us): "
              f"command {us(v[7]) / n:.0f}, first block's wait {us(v[0]) / n:.0f}, "
              f"later blocks' waits {us(v[1]) / max(1, blocks - n):.1f} each ({v[6] / max(1, blocks - n):.1f} bytes), "
              f"DMA+CRC bytes {us(v[2]) / blocks:.0f} a block, CRC16 table {us(v[3]) / blocks:.1f}"
              + (f", one DMA a read: blocks not held whole {v[9]}" if len(a) > 4 and a[4] == "multi" else "")
              + f", stop {us(v[4]) / n:.0f}")
        return
    if a[0] == "check":                       # a test build's read check (app.c ck_tick)
        d = ask(port, CCHECK, [{"start": 1, "stop": 0}.get(a[1] if len(a) > 1 else "show", 2)])
        v = [sum(d[1 + 5 * i + j] << (7 * j) for j in range(5)) & 0xFFFFFFFF for i in range(d[0])]
        on, ok, bad, errs, busy, opens, delta, nrun = v[:8]
        ahead_errs, stale = (v + [0, 0])[8:10]
        delta = delta - (1 << 32) if delta >> 31 else delta
        print(f"check {'on' if on else 'off'} ({nrun} runs): {ok} blocks right, {bad} WRONG"
              f"{f' (last off by {delta})' if bad else ''}, {errs} errors, {opens} opens, {busy} waits; "
              f"read-ahead runs ended by an error {ahead_errs}, stale interrupts dropped {stale}")
        return
    if a[0] == "stat":
        s = stat(port, "--reset" in a)
        show(s)
        if "slow_us" in s:                       # (the longest card session and LCD wait since power-on, and when)
            print(f"card: High Speed {s['hs']}, longest session {s['slow_us'] / 1000:.1f} ms at {s['slow_ms']} ms, "
                  f"longest LCD wait {s['lend_us'] / 1000:.1f} ms at {s['lend_ms']} ms (now {s['now_ms']} ms)")
        if s.get("drive"):                       # (Setup's CARD on the USB drive; its counters in a test build)
            print(f"USB drive: {s['ud_cmds']} commands, {s['ud_blocks']} stream blocks, {s['ud_busy']} not ready yet, "
                  f"longest block held the loop {s['ud_hold'] / 24 / 1000:.2f} ms, longest first packet "
                  f"{s['ud_wait'] / 24 / 1000:.2f} ms; errors {s['ud_errs']} (stalls {s['ud_stalls']}, resets "
                  f"{s['ud_resets']}), drive lost {s['ud_lost']}")
        if "stops" in s and not s.get("drive"):
            print(f"card {s['khz']} kHz: start tokens garbled {s.get('garbled', 0)}, error tokens {s['why_token']}, "
                  f"CRC errors {s['crc']}, card silent {s['why_silent']}")
            print(f"stops (CMD12) {s['stops']}: answered late {s['stop_late']}, badly {s['stop_bad']} "
                  f"(last bad answers {s['stop_raw']:08x})")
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
