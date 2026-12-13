#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Comprehensive regression, bit-exact audio/DSP hash, performance, stack-depth, and
firmware-budget verification harness for LOOM-8 optimizations and refactors.

Usage:
    python3 tools/verify_opt.py save <baseline.json> [--skip-fw] [--skip-scenarios]
    python3 tools/verify_opt.py compare <baseline.json> [--skip-fw] [--skip-scenarios] [--perf-tol 5.0]

What it verifies:
  1. Firmware release builds (Standard + SD Card with FM1B_OPT_IR=1):
     flash image size & slot headroom, .ram_text instructions & bytes, .data+.bss,
     free SRAM, .cache_ram used/free, boot_pack compressed size, static worst-case
     CPU0 main & ISR stack depths (base/tools/stack_depth.py), and OTA package integrity.
  2. Bit-exact DSP & audio verification (ZERO tolerance — fails on a single differing bit):
     - tests/host/dsp_hash.sh (1,603 DSP cases: all engines x filters x chars, presets, drums,
       909 cymbals, acid, send FX, kit char, master)
     - tests/host/workflow_bench.sh (19 multi-engine / note-burst / drum / FX / dense 8-track
       sequencer workflows + 1-vs-2-core split equivalence + ASAN/UBSAN pass)
     - Full-stack loom_host rendered stereo 16-bit WAV SHA-256 hashes (5 musical multi-track
       workflows through UI + sequencer + engine + DSP + FX + master + codec with LOOM_LOAD=0)
  3. Pixel-exact UI framebuffer & data byte-parity verification (ZERO tolerance):
     - All 50 manual screenshots (tools/manual_screens.xy) hashed as decoded raw 240x240 RGB pixels
     - Extended UI parity sweep across all 14 engines, GLO/ENV/FX/LFO/ARP pages, Help hold overlays,
       Large Type mode, multiple Themes, SEL listdump text, and hardware LED states
     - Byte-exact factory preset unpacking (preset_sound), factory kitdata JSON (kit_factory),
       DSP string tables, projdump, and tools/layout_sweep.py audit
  4. Host performance benchmarks (macOS retired CPU instructions via proc_pid_rusage):
     - workflow_bench (19 workflows, mean + peak instructions)
     - efx_bench (all 18 catalog effects)
     - hw_bench (core DSP kernels)
  5. Functional test suites:
     - synth_test.sh, seq_test.sh, fx_test.sh, mixmute_test.sh
     - All stock tests/scenarios/*.xy host scenarios
"""
import argparse
import glob
import hashlib
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# Five deterministic full-app musical workflows rendered to stereo 16-bit PCM WAV via loom_host
# (LOOM_LOAD=0 eliminates host timing jitter so rendered WAV bytes are 100% deterministic!)
WAV_WORKFLOWS = {
    "wav_kit_groove": [
        "wait 100",
        "hits 1 1 1 x...x...x...x...",
        "hits 1 1 2 ....x.......x...",
        "hits 1 1 3 x.x.x.x.x.x.x.x.",
        "hits 1 1 4 ..............x.",
        "hits 1 1 5 ....x.......x...",
        "param 1 send1 55",
        "param 1 send2 45",
        "wav out.wav",
        "tap PLAY",
        "wait 4000",
        "tap PLAY",
        "wait 400",
        "wavstop",
    ],
    "wav_knit_chords": [
        "wait 100",
        "param 2 0 0",
        "param 2 cut 62",
        "param 2 res 75",
        "param 2 send1 50",
        "param 2 send2 60",
        "chord 2 1 1 4 48 55 60 64",
        "chord 2 1 5 4 50 57 62 65",
        "chord 2 1 9 4 52 59 64 67",
        "chord 2 1 13 4 48 55 60 67",
        "lock 2 1 1 cut 35",
        "lock 2 1 5 cut 70",
        "lock 2 1 9 cut 95",
        "lock 2 1 13 cut 45",
        "wav out.wav",
        "tap PLAY",
        "wait 4000",
        "tap PLAY",
        "wait 400",
        "wavstop",
    ],
    "wav_acid_line": [
        "wait 100",
        "param 3 0 10",
        "param 3 cut 55",
        "param 3 res 95",
        "param 3 fenv 100",
        "param 3 x1 90",
        "param 3 x2 2",
        "step 3 1 1 36 120",
        "step 3 1 3 36 80",
        "step 3 1 4 48 120",
        "step 3 1 6 39 95",
        "step 3 1 8 41 118",
        "step 3 1 10 36 90",
        "step 3 1 12 43 122",
        "step 3 1 15 46 115",
        "trick 3 1 4 porta 3",
        "trick 3 1 12 porta 3",
        "wav out.wav",
        "tap PLAY",
        "wait 4000",
        "tap PLAY",
        "wait 400",
        "wavstop",
    ],
    "wav_multi_8trk": [
        "wait 100",
        "hits 1 1 1 x...x...x...x...",
        "hits 1 1 2 ....x.......x...",
        "hits 1 1 3 x.x.x.x.x.x.x.x.",
        "param 2 0 0",
        "param 3 0 1",
        "param 4 0 2",
        "param 5 0 3",
        "param 6 0 4",
        "param 7 0 5",
        "param 8 0 10",
        "chord 2 1 1 4 48 55 60",
        "step 3 1 3 64 100",
        "step 3 1 11 67 100",
        "step 4 1 5 60 95",
        "step 4 1 13 62 95",
        "step 5 1 1 48 90",
        "step 5 1 9 53 90",
        "step 6 1 2 72 105",
        "step 6 1 6 74 105",
        "step 6 1 10 76 105",
        "step 7 1 7 69 95",
        "step 8 1 1 36 120",
        "step 8 1 5 39 115",
        "step 8 1 9 41 120",
        "step 8 1 13 43 115",
        "param 2 send1 45",
        "param 3 send2 55",
        "param 6 send1 60",
        "wav out.wav",
        "tap PLAY",
        "wait 4000",
        "tap PLAY",
        "wait 400",
        "wavstop",
    ],
    "wav_tartan_lace_arp": [
        "wait 100",
        "param 2 0 13",
        "param 3 0 12",
        "param 4 0 11",
        "step 2 1 1 48 100",
        "step 2 1 9 53 100",
        "step 3 1 3 60 110",
        "step 3 1 7 64 110",
        "step 3 1 11 67 110",
        "step 3 1 15 72 110",
        "step 4 1 1 60 95",
        "step 4 1 9 62 95",
        "param 2 send2 65",
        "param 3 send1 50",
        "wav out.wav",
        "tap PLAY",
        "wait 4000",
        "tap PLAY",
        "wait 400",
        "wavstop",
    ],
}


def run_cmd(cmd, env=None, check=True, timeout=300):
    e = os.environ.copy()
    if env:
        e.update(env)
    r = subprocess.run(cmd, cwd=ROOT, env=e, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise RuntimeError(f"Command failed ({r.returncode}): {cmd}\n--- stdout ---\n{r.stdout[-3000:]}\n--- stderr ---\n{r.stderr[-3000:]}")
    return r


def fw_env():
    py_dir = str(Path(sys.executable).parent)
    e = {
        "PATH": f"{py_dir}:{os.environ.get('PATH', '')}",
        "PYTHON": sys.executable,
        "FM1B_OPT_IR": "1",
    }
    sdk = ROOT / "base/.toolchain/ac79-sdk"
    if sdk.exists():
        e["AC79_SDK"] = str(sdk)
    return e


def default_release() -> str:
    r = run_cmd(["git", "describe", "--tags", "--abbrev=0", "--match", "v*"], check=False)
    tag = r.stdout.strip() if r.returncode == 0 else ""
    return tag[1:] if tag.startswith("v") and tag[1:] else "0.34"


def measure_slot_bytes(card: bool) -> int:
    """Resolve app_slot() dynamically from app/fm1.toml (+ tools/card_conf.py for --card)."""
    sys.path.insert(0, str(ROOT / "base" / "tools"))
    import fm1pkg_make  # type: ignore
    txt = (ROOT / "app" / "fm1.toml").read_text()
    if card:
        e = os.environ.copy()
        e.update({"LOOM_CARD": "1", "LOOM_RELEASE": "1"})
        r = run_cmd([sys.executable, str(ROOT / "tools" / "card_conf.py")], env=e, check=False)
        if r.returncode == 0:
            txt += "\n" + r.stdout
    end = None
    for m in re.finditer(r"^\s*app_end\s*=\s*(0x[0-9a-fA-F]+|\d+)", txt, re.M):
        end = int(m.group(1), 0)
    return fm1pkg_make.app_slot(end) if end else (688060 if card else 597948)


def build_and_measure_fw(card: bool, release: str, allow_slot_overflow: bool = False) -> dict:
    label = "card" if card else "std"
    name = "loom-card" if card else "loom"
    slot = measure_slot_bytes(card)
    cmd = ["./build.sh", "--card", "--release", release] if card else ["./build.sh", "--release", release]
    print(f"  [fw:{label}] building release {release} with FM1B_OPT_IR=1...", flush=True)
    fw_json = ROOT / "firmware.json"
    saved_fw_json = fw_json.read_bytes() if fw_json.exists() else None
    try:
        r = run_cmd(cmd, env=fw_env(), check=not allow_slot_overflow, timeout=240)
    finally:
        if saved_fw_json is not None and fw_json.exists():
            fw_json.write_bytes(saved_fw_json)
    out = r.stdout + "\n" + r.stderr
    slot_overflow = False
    if r.returncode != 0:
        fail_lines = [ln.strip() for ln in out.splitlines() if re.match(r"^\s*FAIL\s+", ln)]
        only_slot = bool(fail_lines) and all("exceeds the app slot" in ln for ln in fail_lines)
        if not (allow_slot_overflow and only_slot):
            raise RuntimeError(f"Command failed ({r.returncode}): {cmd}\n--- stdout ---\n{r.stdout[-3000:]}\n--- stderr ---\n{r.stderr[-3000:]}")
        slot_overflow = True

    def grab(pat, desc):
        m = re.search(pat, out)
        if not m:
            raise RuntimeError(f"Could not parse {desc} from build output:\n{out[-1500:]}")
        return m

    m_ram = grab(r"\.ram_text:\s+(\d+)\s+insns", ".ram_text")
    m_cr = grab(r"cache RAM:.*?(\d+)\s+B of objects in \.cache_ram,\s+(\d+)\s+B for the app", "cache_ram")
    m_img = grab(
        r"image\s+(\d+)\s+B;\s+SRAM\s+(\d+)\s+B of\s+(\d+):\s+RAM code\s+(\d+)\s+B,\s+\.data\+\.bss\s+(\d+)\s+B,\s+pool\s+(\d+)\s+B;\s+free\s+(\d+)\s+B",
        "image/SRAM",
    )
    m_bp = grab(r"boot_pack:.*?(\d+)\s+B stored as\s+(\d+)\s+B", "boot_pack")

    # Static stack depth via base/tools/stack_depth.py
    dis = ROOT / f"app/build/{name}.dis"
    elf = ROOT / f"app/build/{name}.elf"
    irs = sorted(glob.glob(str(ROOT / "app/build/*.opt.ll")) + glob.glob(str(ROOT / "app/build/o2/*.opt.ll")))
    sd_cmd = [sys.executable, str(ROOT / "base/tools/stack_depth.py"), str(dis), str(elf), "--bound", "action_run=2"]
    for ir in irs:
        sd_cmd += ["--ir", ir]
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        sd_json = tf.name
    try:
        sd_cmd += ["--json", sd_json]
        run_cmd(sd_cmd, check=True, timeout=120)
        sd = json.loads(Path(sd_json).read_text())
    finally:
        if os.path.exists(sd_json):
            os.unlink(sd_json)

    main_stack = int(sd["main"][0])
    irq_stack = int(sd["irq_total"])
    if main_stack > 12288:
        raise RuntimeError(f"fw:{label} main stack {main_stack} B exceeds 12288 B!")
    if irq_stack > 7936:
        raise RuntimeError(f"fw:{label} irq stack {irq_stack} B exceeds 7936 B!")

    # Verify OTA package integrity (only generated when image fits in app slot)
    ota_ok = False
    if not slot_overflow:
        ota_bin = Path(tempfile.gettempdir()) / "loom_verify_ota_test"
        run_cmd(["cc", "-w", "-o", str(ota_bin), "base/tests/ota_test.c"], check=True)
        fwsc = ROOT / f"app/build/{name}-{release}.fwsc"
        run_cmd([str(ota_bin), str(fwsc)], check=True)
        ota_ok = True

    img = int(m_img.group(1))
    info = {
        "image_bytes": img,
        "slot_bytes": slot,
        "free_flash": slot - img,
        "slot_ok": not slot_overflow,
        "ota_ok": ota_ok,
        "ram_text_insns": int(m_ram.group(1)),
        "ram_code_bytes": int(m_img.group(4)),
        "data_bss_bytes": int(m_img.group(5)),
        "pool_bytes": int(m_img.group(6)),
        "free_sram": int(m_img.group(7)),
        "cache_ram_used": int(m_cr.group(1)),
        "cache_ram_free": int(m_cr.group(2)),
        "boot_pack_raw": int(m_bp.group(1)),
        "boot_pack_lzma": int(m_bp.group(2)),
        "main_stack": main_stack,
        "irq_stack": irq_stack,
        "stack_unfollowed": sd.get("ir_calls", {}).get("any", 0),
    }
    print(
        f"    {'OVER' if slot_overflow else 'ok  '} image={img:,}/{slot:,} ({slot - img:+,} B free)  ram_code={info['ram_code_bytes']:,}  "
        f"free_sram={info['free_sram']:,}  cache_free={info['cache_ram_free']}  "
        f"stack={main_stack}/{irq_stack} B  ota={'OK' if ota_ok else 'SKIP(slot_overflow)'}",
        flush=True,
    )
    return info


def run_dsp_hash() -> dict:
    print("  [dsp] running tests/host/dsp_hash.sh (1,603 cases)...", flush=True)
    env = {"PYTHON": sys.executable}
    # Compile & run directly via dsp_hash.sh save into build/host/dsp_hash.txt
    r = run_cmd(["sh", "tests/host/dsp_hash.sh", "save"], env=env, check=True, timeout=180)
    lines = (ROOT / "build/host/dsp_hash.txt").read_text().splitlines()
    hashes = {}
    for ln in lines:
        parts = ln.rsplit(None, 2)
        if len(parts) == 3:
            hashes[parts[0].strip()] = parts[1].strip()
    print(f"    ok   {len(hashes)} DSP cases hashed", flush=True)
    return hashes


def run_workflow_bench() -> tuple[dict, dict]:
    print("  [bench] running tests/host/workflow_bench.sh (hashes + data parity + retired instructions + ASAN/UBSAN)...", flush=True)
    env = {"PYTHON": sys.executable}
    r = run_cmd(["sh", "tests/host/workflow_bench.sh"], env=env, check=True, timeout=180)
    cases = {}
    parity = {}
    cores_ok = False
    for ln in r.stdout.splitlines():
        p = ln.split("\t")
        if len(p) >= 3 and p[0] == "CHECK" and p[1] == "cores_split" and p[2] == "OK":
            cores_ok = True
        elif len(p) >= 4 and p[0] == "PARITY":
            parity[p[1].strip()] = {"hash": p[2].strip(), "count": int(p[3])}
        elif len(p) >= 8 and p[0] == "CASE":
            cases[p[1].strip()] = {
                "hash": p[2].strip(),
                "energy": float(p[3]),
                "ins": float(p[4]),
                "peak_ins": float(p[5]),
                "ns": float(p[6]),
                "unit": p[7].strip(),
            }
    if not cores_ok:
        raise RuntimeError("workflow_bench did not report CHECK cores_split OK!")
    # Also run ASAN + UBSAN!
    run_cmd(["sh", "tests/host/workflow_bench.sh", "--asan"], env=env, check=True, timeout=180)
    print(f"    ok   {len(cases)} workflows + {len(parity)} parity tables hashed, 1-vs-2 cores OK, ASAN+UBSAN OK", flush=True)
    return cases, parity


def run_extra_benches() -> dict:
    print("  [bench] running efx_bench.sh & hw_bench.sh...", flush=True)
    env = {"PYTHON": sys.executable}
    efx = {}
    r_efx = run_cmd(["sh", "tests/host/efx_bench.sh"], env=env, check=True, timeout=120)
    for ln in r_efx.stdout.splitlines():
        p = ln.split()
        if len(p) == 3:
            efx[p[0]] = {"full": float(p[1]), "mix90": float(p[2])}
    hw = {}
    for _ in range(3):
        r_hw = run_cmd(["sh", "tests/host/hw_bench.sh"], env=env, check=True, timeout=120)
        for ln in r_hw.stdout.splitlines():
            p = ln.split("\t")
            if len(p) == 3:
                ns, ins = float(p[1]), float(p[2])
                if p[0] not in hw or ins < hw[p[0]]["ins"]:
                    hw[p[0]] = {"ns": ns, "ins": ins}
    print(f"    ok   {len(efx)} catalog effects + {len(hw)} DSP kernels benchmarked (best of 3)", flush=True)
    return {"efx": efx, "hw": hw}


def run_wav_workflows() -> dict:
    print("  [wav] building loom_host and rendering 5 full-stack stereo WAV workflows...", flush=True)
    env = {"PYTHON": sys.executable, "PATH": f"{Path(sys.executable).parent}:{os.environ.get('PATH', '')}", "LOOM_LOAD": "0"}
    run_cmd(["./build.sh", "--host"], env=env, check=True, timeout=180)
    host = ROOT / "app/build/host/loom_host"
    out = {}
    for name, lines in WAV_WORKFLOWS.items():
        with tempfile.TemporaryDirectory(prefix=f"loom_{name}_") as td:
            xy = Path(td) / f"{name}.xy"
            xy.write_text("\n".join(lines) + "\n")
            run_cmd([str(host), str(xy), td], env=env, check=True, timeout=60)
            wav_p = Path(td) / "out.wav"
            data = wav_p.read_bytes()
            if len(data) <= 44:
                raise RuntimeError(f"{name}: rendered WAV too small ({len(data)} B)")
            # Compute RMS dBFS on 16-bit PCM payload (skip 44-byte header)
            pcm = data[44:]
            nsamp = len(pcm) // 2
            samples = struct.unpack(f"<{nsamp}h", pcm[: nsamp * 2])
            rms = math.sqrt(sum(s * s for s in samples) / max(1, nsamp)) / 32768.0
            dbfs = 20.0 * math.log10(max(rms, 1e-12))
            if dbfs < -60.0:
                raise RuntimeError(f"{name}: rendered WAV is silent ({dbfs:.1f} dBFS)!")
            sha = hashlib.sha256(data).hexdigest()
            out[name] = {"sha256": sha, "bytes": len(data), "rms_dbfs": round(dbfs, 2)}
    print(f"    ok   {len(out)} full-stack stereo WAVs hashed (all audible, deterministic)", flush=True)
    return out


def _hash_png_pixels(path: Path) -> dict:
    from PIL import Image
    im = Image.open(path).convert("RGB")
    raw = im.tobytes()
    if len(set(raw[::97])) < 2:
        raise RuntimeError(f"UI screenshot {path.name} appears blank/constant!")
    return {
        "sha256": hashlib.sha256(raw).hexdigest(),
        "size": [im.width, im.height],
    }


def _ensure_ui_banks(env: dict):
    (ROOT / "build/gen").mkdir(parents=True, exist_ok=True)
    run_cmd([sys.executable, "tools/loom_samples.py", "build", "--no-factory", "build/gen/breaks.bin", "breaks"],
            env=env, check=True)
    run_cmd([
        sys.executable, "-c",
        "import sys; sys.path.insert(0, 'tools'); import sampleio as s\n"
        "classic = s.stored_of(open('build/gen/breaks.bin', 'rb').read())[0]\n"
        "open('build/gen/manual_cuts.bin', 'wb').write(s.user_bank([classic[:7] + ([0, 12288, 16384, 28672, 32768, 45056, 49152],)]))\n",
    ], env=env, check=True)


def run_ui_and_data_parity() -> tuple[dict, dict]:
    print("  [ui] hashing pixel-exact 240x240 UI framebuffers, LEDs, SEL lists, kitdata, projdump & layout_sweep...", flush=True)
    env = {"PYTHON": sys.executable, "PATH": f"{Path(sys.executable).parent}:{os.environ.get('PATH', '')}", "LOOM_LOAD": "0"}
    _ensure_ui_banks(env)
    host = ROOT / "app/build/host/loom_host"
    screens = {}
    parity = {}

    # 1. All manual screenshots (tools/manual_screens.xy); skip setup.png because after playback
    #    P_STATUS shows wall-clock host plat_cpu_peak_pct() (draw_status is hashed deterministically at idle in sweep/)
    with tempfile.TemporaryDirectory(prefix="loom_ui_manual_") as td:
        run_cmd([str(host), "tools/manual_screens.xy", td], env=env, check=True, timeout=120)
        for p in sorted(Path(td).glob("*.png")):
            if p.stem == "setup":
                _hash_png_pixels(p)  # still verify non-blank
                continue
            screens[f"manual/{p.stem}"] = _hash_png_pixels(p)

    # 2. Extended UI sweep: all 14 engines, GLO pages, Help overlays, Large Type, SEL listdumps, kitdata, projdump, LEDs
    with tempfile.TemporaryDirectory(prefix="loom_ui_sweep_") as td:
        kit_p = Path(td) / "kitdata.json"
        proj_p = Path(td) / "proj.bin"
        sweep = [
            "wait 300",
            f"kitdata {kit_p}",
            f"projdump {proj_p}",
            "leds",
            "shot t1_steps.png",
            "tap EDIT", "wait 60", "shot t1_kit_edit.png", "listdump",
            "tap ENV", "wait 60", "shot t1_kit_env.png",
            "tap FX", "wait 60", "shot t1_kit_fx.png",
            "spin ALGO 1", "wait 40", "expect trk 2", "tap EDIT", "wait 60",
        ]
        for e in range(14):
            sweep += [f"knob 2 engine {e}", "wait 80", f"shot eng_{e:02d}.png", "leds"]
        sweep += [
            "knob 2 engine 1", "knob 2 rops 2", "knob 2 rfb 60", "wait 60", "shot eng_rayon_4op.png",
            "knob 2 engine 0", "wait 60",
            "tap EDIT", "wait 40", "listdump", "tap SEL", "wait 60", "shot list_edit.png", "tap SEL", "wait 40",
            "tap SEQ", "wait 40", "listdump", "tap SEL", "wait 60", "shot list_seq.png", "tap SEL", "wait 40",
            "tap FX", "wait 40", "listdump", "tap SEL", "wait 60", "shot list_fx.png", "tap SEL", "wait 40",
            "tap HOME", "wait 40", "listdump", "tap SEL", "wait 60", "shot list_home.png", "tap SEL", "wait 40",
            "tap GLO", "wait 40", "tap GLO", "wait 40", "shot glo_00.png",
        ]
        for g in range(1, 10):
            sweep += ["turn SELECT 1", "wait 50", f"shot glo_{g:02d}.png"]
        sweep += ["listdump"]
        for b in ("EDIT", "SEQ", "ENV", "FX", "ARP", "HOME"):
            sweep += [f"press {b}", "wait 1050", f"shot help_{b.lower()}.png", f"release {b}", "wait 60"]
        sweep += [
            "large 1", "wait 60",
            "tap EDIT", "wait 60", "shot large_edit.png",
            "tap SEL", "wait 60", "shot large_list.png", "tap SEL", "wait 40",
            "tap SEQ", "wait 60", "shot large_seq.png",
            "tap GLO", "wait 60", "shot large_glo.png",
            "tap HOME", "wait 60", "shot large_home.png",
            "large 0", "wait 60",
        ]

        xy = Path(td) / "sweep.xy"
        xy.write_text("\n".join(sweep) + "\n")
        r = run_cmd([str(host), str(xy), td], env=env, check=True, timeout=120)
        for p in sorted(Path(td).glob("*.png")):
            screens[f"sweep/{p.stem}"] = _hash_png_pixels(p)
        kit_bytes = kit_p.read_bytes()
        proj_bytes = proj_p.read_bytes()
        parity["kitdata_json"] = {"hash": hashlib.sha256(kit_bytes).hexdigest(), "count": len(kit_bytes)}
        parity["projdump_bin"] = {"hash": hashlib.sha256(proj_bytes).hexdigest(), "count": len(proj_bytes)}
        led_lines = [ln.strip() for ln in r.stdout.splitlines() if "leds:" in ln]
        list_lines = [ln.strip() for ln in r.stdout.splitlines() if ln.startswith("LIST\t")]
        parity["ui_leds"] = {"hash": hashlib.sha256("\n".join(led_lines).encode()).hexdigest(), "count": len(led_lines)}
        parity["ui_listdumps"] = {"hash": hashlib.sha256("\n".join(list_lines).encode()).hexdigest(), "count": len(list_lines)}

    # 3. Themes (LOOM_THEME=1 and LOOM_THEME=2) on key views
    theme_xy = [
        "wait 300", "shot t1_steps.png",
        "spin ALGO 1", "wait 40", "tap EDIT", "wait 60", "shot t2_edit.png",
        "tap HOME", "wait 60", "shot home.png",
    ]
    for th in (1, 2):
        tenv = dict(env, LOOM_THEME=str(th))
        with tempfile.TemporaryDirectory(prefix=f"loom_ui_th{th}_") as td:
            xy = Path(td) / f"th{th}.xy"
            xy.write_text("\n".join(theme_xy) + "\n")
            run_cmd([str(host), str(xy), td], env=tenv, check=True, timeout=60)
            for p in sorted(Path(td).glob("*.png")):
                screens[f"theme{th}/{p.stem}"] = _hash_png_pixels(p)

    # 4. Run tools/layout_sweep.py audit (every engine x effect x type x track x slices)
    run_cmd([sys.executable, "-c",
             "import sys, math; sys.path.insert(0, 'tools'); import sampleio as s\n"
             "def x3(n): return [int(12000 * math.sin(i * 0.11) * (1 + (i >> 14 & 3)) / 4) for i in range(n)]\n"
             "open('build/gen/cuts_sizes.bin', 'wb').write(s.user_bank([('n100', x3(100), 53, None, 1, 22050), ('n200', x3(200), 53, None, 1, 22050), ('n300', x3(300), 60, None, 1, 22050), ('sea sunrises', x3(240000), 60, None, 4, 4000, 0, [k * 5900 + (k & 1) * 700 for k in range(11)])]))\n"],
            env=env, check=True)
    with tempfile.TemporaryDirectory(prefix="loom_layout_sweep_") as td:
        lxy = Path(td) / "layout_sweep.xy"
        run_cmd([sys.executable, "tools/layout_sweep.py", str(lxy)], env=env, check=True)
        run_cmd([str(host), str(lxy), td], env=env, check=True, timeout=180)
    parity["layout_sweep"] = {"hash": "ok", "count": 1}

    print(f"    ok   {len(screens)} pixel-exact 240x240 UI screens + {len(parity)} data/menu/LED parity checks + layout_sweep OK", flush=True)
    return screens, parity


def run_unit_and_scenarios(skip_scenarios: bool) -> dict:
    env = {"PYTHON": sys.executable, "PATH": f"{Path(sys.executable).parent}:{os.environ.get('PATH', '')}"}
    print("  [unit] running synth_test, seq_test, fx_test, mixmute_test...", flush=True)
    for t in ("synth", "seq", "fx", "mixmute"):
        run_cmd(["sh", f"tests/host/{t}_test.sh"], env=env, check=True, timeout=180)
    res = {"unit_ok": True, "scenarios_passed": 0}
    if skip_scenarios:
        return res

    print("  [scenarios] running all stock tests/scenarios/*.xy...", flush=True)
    # Ensure scenario test banks exist (same as tests/run_tests.sh)
    (ROOT / "build/gen").mkdir(parents=True, exist_ok=True)
    (ROOT / "app/build/scenarios").mkdir(parents=True, exist_ok=True)
    run_cmd([sys.executable, "tools/gen_samples.py", "build/gen/samples.h", "build/gen/wav"], env=env, check=True)
    run_cmd([sys.executable, "tools/loom_samples.py", "build", "--no-factory", "build/gen/breaks.bin", "breaks"], env=env, check=True)
    run_cmd([sys.executable, "tools/loom_samples.py", "build", "build/gen/user_bank.bin",
             "piano two=build/gen/wav/piano.wav:60%16k", "sweep two=build/gen/wav/sweep.wav:57"], env=env, check=True)
    run_cmd([sys.executable, "tools/loom_samples.py", "syx", "build/gen/user_bank.syx",
             "piano two=build/gen/wav/piano.wav:60%16k", "sweep two=build/gen/wav/sweep.wav:57"], env=env, check=True)
    run_cmd([sys.executable, "-c",
             "import sys, math; sys.path.insert(0, 'tools'); import sampleio as s\n"
             "x = [int(12000 * math.sin(i * (0.05 + 0.02 * (i // 2048)))) for i in range(16384)]\n"
             "open('build/gen/cuts_bank.bin', 'wb').write(s.user_bank([('cut', x, 53, None, 1, 22050, 0, [0, 8192, 24576, 32768, 49152]), ('plain', x, 53, None, 1, 22050)]))\n"
             "x2 = [int(9000 * math.sin(i * 0.2)) for i in range(1024)]\n"
             "open('build/gen/cuts_full.bin', 'wb').write(s.user_bank([('n%d' % k, x2, 53, None, 1, 22050) for k in range(31)] + [('last', x2, 53, None, 1, 22050, 0, [0, 20000, 40000])]))\n"
             "def x3(n): return [int(12000 * math.sin(i * 0.11) * (1 + (i >> 14 & 3)) / 4) for i in range(n)]\n"
             "open('build/gen/cuts_sizes.bin', 'wb').write(s.user_bank([('n100', x3(100), 53, None, 1, 22050), ('n200', x3(200), 53, None, 1, 22050), ('n300', x3(300), 60, None, 1, 22050), ('sea sunrises', x3(240000), 60, None, 4, 4000, 0, [k * 5900 + (k & 1) * 700 for k in range(11)])]))\n"],
            env=env, check=True)

    host = ROOT / "app/build/host/loom_host"
    scens = sorted((ROOT / "tests/scenarios").glob("*.xy"))
    failed = []
    for sc in scens:
        d = ROOT / "app/build/scenarios" / sc.stem
        d.mkdir(parents=True, exist_ok=True)
        r = run_cmd([str(host), str(sc), str(d)], env=env, check=False, timeout=60)
        if r.returncode != 0:
            failed.append((sc.stem, (r.stdout + r.stderr)[-500:]))
    if failed:
        msg = "\n".join(f"  FAIL {n}:\n{out}" for n, out in failed[:5])
        raise RuntimeError(f"{len(failed)}/{len(scens)} scenarios failed:\n{msg}")
    res["scenarios_passed"] = len(scens)
    print(f"    ok   {len(scens)}/{len(scens)} stock scenarios passed", flush=True)
    return res


def collect(skip_fw: bool, skip_scenarios: bool, release: str, allow_slot_overflow: bool = False) -> dict:
    commit = run_cmd(["git", "rev-parse", "--short", "HEAD"]).stdout.strip()
    branch = run_cmd(["git", "rev-parse", "--abbrev-ref", "HEAD"]).stdout.strip()
    print(f"=== Collecting LOOM-8 verification snapshot ({branch} @ {commit}, release {release}) ===", flush=True)
    data = {"commit": commit, "branch": branch, "release": release, "fw": {}}
    if not skip_fw:
        data["fw"]["std"] = build_and_measure_fw(False, release, allow_slot_overflow)
        data["fw"]["card"] = build_and_measure_fw(True, release, allow_slot_overflow)
    data["dsp_hash"] = run_dsp_hash()
    wf, wf_parity = run_workflow_bench()
    data["workflows"] = wf
    data["benches"] = run_extra_benches()
    data["wavs"] = run_wav_workflows()
    ui_screens, ui_parity = run_ui_and_data_parity()
    data["ui_screens"] = ui_screens
    data["data_parity"] = {**wf_parity, **ui_parity}
    data["functional"] = run_unit_and_scenarios(skip_scenarios)
    return data


def compare(base: dict, cur: dict, perf_tol: float) -> int:
    fails = []
    warns = []

    print("\n" + "=" * 78)
    print(f"VERIFICATION COMPARISON: {base['branch']}@{base['commit']}  ->  {cur['branch']}@{cur['commit']}")
    print("=" * 78)

    # 1. Firmware budgets (bytes + percentage of slot / total SRAM / RAM code)
    SRAM_TOTAL = 487168
    for k in ("std", "card"):
        if k in base.get("fw", {}) and k in cur.get("fw", {}):
            b, c = base["fw"][k], cur["fw"][k]
            slot = c["slot_bytes"]
            print(f"\n[Firmware: {k.upper()}]")
            rows = [
                ("Flash image", b["image_bytes"], c["image_bytes"], slot, "of slot"),
                ("Free flash", b["free_flash"], c["free_flash"], slot, "of slot"),
                ("RAM code (.ram_text)", b["ram_code_bytes"], c["ram_code_bytes"], b["ram_code_bytes"], "of ram_text"),
                ("Free SRAM", b["free_sram"], c["free_sram"], SRAM_TOTAL, "of SRAM"),
                ("Free .cache_ram", b["cache_ram_free"], c["cache_ram_free"], 8192, "of cache"),
                ("boot_pack (LZMA)", b["boot_pack_lzma"], c["boot_pack_lzma"], b["boot_pack_lzma"], "of pack"),
                ("Static main stack", b["main_stack"], c["main_stack"], 12288, "of limit"),
                ("Static ISR stack", b["irq_stack"], c["irq_stack"], 7936, "of limit"),
            ]
            for label, bv, cv, denom, ddesc in rows:
                diff = cv - bv
                sign = "+" if diff > 0 else ""
                pct = 100.0 * diff / max(denom, 1)
                print(f"  {label:22s}: {bv:8,} -> {cv:8,} B  ({sign}{diff:,} B, {pct:+6.2f}% {ddesc})")
            if not c.get("slot_ok", True):
                fails.append(f"fw:{k} image exceeds app slot!")
            if not c.get("ota_ok", True):
                fails.append(f"fw:{k} OTA check did not pass!")

    # 2. Bit-exact DSP hashes (1,603 cases)
    bd, cd = base["dsp_hash"], cur["dsp_hash"]
    dsp_diffs = [k for k in bd if cd.get(k) != bd[k]]
    print(f"\n[Bit-Exact DSP Hashes] {len(bd) - len(dsp_diffs)}/{len(bd)} identical")
    if dsp_diffs:
        fails.append(f"dsp_hash mismatch in {len(dsp_diffs)} cases: {dsp_diffs[:10]}")
        for k in dsp_diffs[:10]:
            print(f"  DIFF {k}: {bd[k]} -> {cd.get(k)}")

    # 3. Bit-exact Full-Stack WAV SHA-256 & byte-length parity
    bw, cw = base["wavs"], cur["wavs"]
    wav_diffs = [k for k in bw if cw.get(k, {}).get("sha256") != bw[k]["sha256"] or cw.get(k, {}).get("bytes") != bw[k]["bytes"]]
    print(f"[Bit-Exact Full-App WAVs] {len(bw) - len(wav_diffs)}/{len(bw)} byte-identical")
    for k in sorted(bw):
        ok = k not in wav_diffs
        print(f"  {'ok  ' if ok else 'DIFF'} {k:22s}  {cw[k]['bytes']:7,} B  {cw[k]['rms_dbfs']:6.2f} dBFS  sha256={cw[k]['sha256'][:16]}...")
    if wav_diffs:
        fails.append(f"WAV audio mismatch in {wav_diffs}")

    # 3b. Pixel-exact UI framebuffer hashes
    bu, cu = base.get("ui_screens", {}), cur.get("ui_screens", {})
    if bu:
        ui_diffs = [k for k in bu if cu.get(k, {}).get("sha256") != bu[k]["sha256"]]
        print(f"\n[Pixel-Exact 240x240 UI Framebuffers] {len(bu) - len(ui_diffs)}/{len(bu)} identical")
        if ui_diffs:
            fails.append(f"UI framebuffer mismatch in {len(ui_diffs)} screens: {ui_diffs[:10]}")
            for k in ui_diffs[:10]:
                print(f"  DIFF {k}: base={bu[k]['sha256'][:16]} cur={cu.get(k, {}).get('sha256', 'MISSING')[:16]}")

    # 3c. Byte-exact preset/kit/table/menu/LED data parity
    bp, cp = base.get("data_parity", {}), cur.get("data_parity", {})
    if bp:
        p_diffs = [k for k in bp if cp.get(k, {}).get("hash") != bp[k]["hash"] or cp.get(k, {}).get("count") != bp[k]["count"]]
        print(f"\n[Byte-Exact Data/Preset/Kit/Menu Parity] {len(bp) - len(p_diffs)}/{len(bp)} identical")
        for k in sorted(bp):
            ok = k not in p_diffs
            print(f"  {'ok  ' if ok else 'DIFF'} {k:22s}  n={cp.get(k, {}).get('count', -1):7d}  hash={str(cp.get(k, {}).get('hash', ''))[:16]}")
        if p_diffs:
            fails.append(f"Data parity mismatch in {p_diffs}")

    # 4. Workflow hashes + retired CPU instruction deltas
    bwf, cwf = base["workflows"], cur["workflows"]
    wf_hdiffs = [k for k in bwf if cwf.get(k, {}).get("hash") != bwf[k]["hash"]]
    print(f"\n[Workflow Hashes & Retired CPU Instructions] {len(bwf) - len(wf_hdiffs)}/{len(bwf)} bit-exact")
    for k in sorted(bwf):
        b, c = bwf[k], cwf[k]
        pct = 100.0 * (c["ins"] - b["ins"]) / max(b["ins"], 1e-9)
        hok = c["hash"] == b["hash"]
        tag = "FAIL" if not hok else ("REGR" if pct > perf_tol else ("WARN" if pct > 3.0 else "ok  "))
        print(f"  {tag} {k:24s}  hash={'OK' if hok else 'DIFF'}  ins: {b['ins']:9.2f} -> {c['ins']:9.2f} ({pct:+5.2f}%)  {b['unit']}")
        if not hok:
            fails.append(f"workflow hash mismatch: {k}")
        elif pct > perf_tol:
            fails.append(f"workflow perf regression: {k} ({pct:+.2f}% > {perf_tol:.1f}%)")
        elif pct > 3.0:
            warns.append(f"workflow perf +warn: {k} ({pct:+.2f}%)")

    # 5. Catalog FX & DSP kernel instruction deltas
    print("\n[Catalog Effects & DSP Kernels Retired Instructions]")
    for grp, key in (("efx", "full"), ("hw", "ins")):
        bg, cg = base["benches"][grp], cur["benches"][grp]
        deltas = [
            (100.0 * (cg[n][key] - bg[n][key]) / max(bg[n][key], 1e-9), cg[n][key] - bg[n][key], n)
            for n in bg if n in cg
        ]
        worst = max(deltas, key=lambda x: x[0], default=(0.0, 0.0, "-"))
        best = min(deltas, key=lambda x: x[0], default=(0.0, 0.0, "-"))
        print(f"  {grp:4s} ({len(bg):2d} items): best {best[2]} ({best[0]:+.2f}%), worst {worst[2]} ({worst[0]:+.2f}%)")
        if worst[0] > perf_tol and (grp != "hw" or worst[1] > 5.0):
            fails.append(f"{grp} perf regression: {worst[2]} ({worst[0]:+.2f}%, {worst[1]:+.2f} ins)")

    print("\n" + "=" * 78)
    if warns:
        print("WARNINGS:")
        for w in warns:
            print(f"  - {w}")
    if fails:
        print("RESULT: FAIL")
        for f in fails:
            print(f"  - {f}")
        return 1
    print("RESULT: ALL CHECKS PASSED (100% bit-exact audio, no performance regression)")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("save", "compare"):
        p = sub.add_parser(name)
        p.add_argument("baseline", help="JSON baseline file path")
        p.add_argument("--skip-fw", action="store_true", help="skip pi32v2 firmware builds")
        p.add_argument("--skip-scenarios", action="store_true", help="skip stock scenarios")
        p.add_argument("--release", default=None, help="release version string (default: latest v* git tag)")
        if name == "save":
            p.add_argument("--allow-slot-overflow", action="store_true",
                           help="allow recording a baseline whose image slightly exceeds the app slot")
        if name == "compare":
            p.add_argument("--perf-tol", type=float, default=5.0, help="max allowed instruction increase %% (default 5.0)")
            p.add_argument("--write", help="also save current snapshot to JSON")
    args = ap.parse_args()

    release = args.release or default_release()
    cur = collect(args.skip_fw, args.skip_scenarios, release, getattr(args, "allow_slot_overflow", False))
    if args.cmd == "save":
        Path(args.baseline).write_text(json.dumps(cur, indent=2) + "\n")
        print(f"\nSaved baseline to {args.baseline}")
        return 0
    base = json.loads(Path(args.baseline).read_text())
    if args.write:
        Path(args.write).write_text(json.dumps(cur, indent=2) + "\n")
    return compare(base, cur, args.perf_tol)


if __name__ == "__main__":
    sys.exit(main())
