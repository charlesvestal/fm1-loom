#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Real-FM-1 hardware-in-the-loop benchmark, A/B profiling, and release QA harness.

Companion to tools/verify_opt.py for validating firmware changes directly on an
attached M-VAVE FM-1 over USB-MIDI and 10-channel USB Audio — using only
in-repo factory demo/stress scripts (zero private break WAVs, zero changes to
the user's sample bank).

Subcommands:
  pack [--out DIR]
      Generate 100%-factory dense project backups (pack_stress.loom8: stress,
      stress_new, stress_lace; pack_songs.loom8: techno, ambient, weave_demo)
      using app/build/host/loom_host.

  save OUT.json [--pkg PKG | --no-flash] [--out DIR] [--packs DIR]
                [--only stress,songs,sweep,ui,stacks] [--no-record]
                [--no-mirror] [--no-backup] [--leave-stress] [--resume]
      Run the full hardware profiling battery on a DEV build (./build.sh or
      ./build.sh --dev, LOOM_DIAG=1):
        - Safely backs up user projects/presets before touching slots and
          restores them on completion or error (unless --no-backup).
        - Plays 5 dense factory songs (stress, stress_new, stress_lace, techno,
          ambient) while recording 24 MHz cycle-accurate perf_read.py stages,
          worst-block peaks, per-engine costs, guard/dropout/steal counts, and
          optional 10-channel USB audio via sox + glitch_scan.py.
        - Runs a 10-engine rapid polyphonic note-on + chord hold sweep.
        - Exercises all UI modes, GLO > SEL > PROJECTS/SETTINGS/Screen submenus,
          8 Help cards, all 14 engines & presets, 5 factory kits, Large Type,
          Themes, and (when --dev mirror is built in) live 240x240 LCD captures.
        - Reads hardware stack watermarks (perf_read.py --stacks) and asserts
          zero crashes throughout.
      Note: fm1_backup.py restore asks "RESTORE FROM USB? SEL yes, HOME no" on
      standard DEV builds (press SEL on the FM-1, or use a local DEVTEST build
      for unattended batch runs as in tools/demos/device_load.py).

  compare BASE.json [CAND.json] [--pkg PKG | --no-flash] [--out DIR]
          [--max-cpu-reg PCT] [--max-sweep-reg PCT] [--max-stack-drop BYTES]
      Compare two hardware JSON snapshots offline, or collect a fresh candidate
      snapshot on the attached FM-1 and compare against BASE.json. Exits
      non-zero on any crash, USB audio glitch, CPU regression, or stack drop.

  release-qa [--pkg RELEASE.fwsc | --no-flash] [--out DIR] [--no-songs]
             [--no-record]
      Validate an unmodified release package (BLE stack active, LOOM_DIAG=0):
      fast-install OTA flash, dense pre-loaded stress song playback with
      glitch_scan.py, full UI/submenu/Help-card/preset/kit/Large-Type/Theme
      walkthrough via fm1_remote.py, BLE advertising log check, and zero crashes.

Requirements:
  - Python with mido + python-rtmidi (and numpy + Pillow for audio/mirror checks)
  - Optional: sox (macOS CoreAudio / Linux ALSA recording for glitch_scan.py)
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BASE_TOOLS = ROOT / "base" / "tools"
TOOLS = ROOT / "tools"
DEMOS = TOOLS / "demos"
DEFAULT_PACKS = ROOT / "build" / "hw_qa" / "packs"
PY = sys.executable
REC_DEVICE = os.environ.get("FM1_AUDIO", "LOOM-8 FM-1")

GLO_ALL = [
    "Mix", "FX I", "FX II", "Master EQ", "Master FX",
    "Master filter", "Master out", "LFO", "Debug",
]
EG_STD = [
    "knit", "rayon", "jacquard", "bellows", "cane", "voile", "sample",
    "slice", "kit", "midi", "acid", "tulle", "lace", "tartan",
]
SWEEP_ENGINES = [
    "knit", "rayon", "jacquard", "bellows", "cane",
    "voile", "acid", "tulle", "lace", "tartan",
]
WHITE_K = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]
CHORD6 = [WHITE_K[i] for i in (1, 3, 5, 7, 9, 11)]

STRESS_SLOTS = ((1, "stress", 15), (2, "stress_new", 15), (3, "stress_lace", 15))
SONG_SLOTS = ((1, "techno", 30), (2, "ambient", 38))

_fr = None
_pr = None
_gs = None
_dev = None


def _load_hw_modules():
    global _fr, _pr, _gs
    if _fr is None:
        for p in (str(BASE_TOOLS), str(TOOLS), str(DEMOS)):
            if p not in sys.path:
                sys.path.insert(0, p)
        import fm1_remote as fr  # noqa: E402
        import perf_read as pr  # noqa: E402
        _fr, _pr = fr, pr
        try:
            import glitch_scan as gs  # noqa: E402
            _gs = gs
        except ImportError:
            _gs = None


# ------------------------------------------------------------ Factory packs ---

def _setup_lines(song: str) -> list[str]:
    lines = (DEMOS / f"{song}.xy").read_text().splitlines()
    for i, ln in enumerate(lines):
        if ln.strip() == "tap HOME":
            return [
                x for x in lines[:i]
                if x.strip() and not x.lstrip().startswith("#")
                and not x.startswith(("master ", "samples "))
            ]
    raise RuntimeError(f"verify_hw: no 'tap HOME' marker in {DEMOS / (song + '.xy')}")


def build_factory_packs(out_dir: Path, host_bin: Path | None = None, verify: bool = True) -> dict:
    """Build 100%-factory dense project backups via loom_host (zero private WAVs)."""
    host = host_bin or (ROOT / "app" / "build" / "host" / "loom_host")
    if not host.exists():
        raise SystemExit(f"verify_hw: host simulator missing ({host}); run ./build.sh --host first")
    out_dir.mkdir(parents=True, exist_ok=True)

    pack_specs = {
        "stress": (["stress", "stress_new", "stress_lace"], {}),
        "songs": (
            ["techno", "ambient", "weave_demo"],
            {"techno": "song 3:4 4:4 5:8", "ambient": "song 1:2 2:2 3:4 4:2"},
        ),
    }
    built = {}
    for name, (songs, overrides) in pack_specs.items():
        script = [f"# verify_hw factory pack: {name}", "master 4096"]
        for slot, song in enumerate(songs, 1):
            if slot > 1:
                script.append("projnew")
            lines = _setup_lines(song)
            if song in overrides:
                lines = [ln for ln in lines if not ln.startswith("song ")] + [overrides[song]]
            script += lines
            script += [f"projsave {slot} {song}", "wait 200"]
        pack_path = out_dir / f"pack_{name}.loom8"
        script.append(f"backup out:pack_{name}.loom8")
        xy_path = out_dir / f"pack_{name}.xy"
        xy_path.write_text("\n".join(script) + "\n")
        r = subprocess.run([str(host), str(xy_path), str(out_dir)], capture_output=True, text=True)
        (out_dir / f"pack_{name}.log").write_text(r.stdout + r.stderr)
        if r.returncode != 0 or not pack_path.exists():
            raise SystemExit(
                f"verify_hw: failed to build pack_{name}.loom8 (rc={r.returncode})\n"
                f"{r.stdout[-1200:]}\n{r.stderr[-1200:]}"
            )
        print(f"  ok   {pack_path} ({pack_path.stat().st_size} B)", flush=True)
        built[name] = str(pack_path)
        if verify:
            with tempfile.TemporaryDirectory(prefix=f"verify_hw_{name}_") as td:
                for slot, song in enumerate(songs, 1):
                    other = 3 if slot == 2 else 2
                    play_xy = Path(td) / f"play_{slot}.xy"
                    play_xy.write_text(
                        f"master 4096\nrestore {pack_path}\nexpect restore_rc 0\nwait 300\nlisten\n"
                        f"tap GLO\nwait 300\ntap SEL\nwait 300\nrow Projects\nwait 200\ntap SEL\nwait 300\n"
                        f"row PROJ {other}\nwait 200\ntap SEL\nwait 500\nsaid LOADED slot {other}\n"
                        f"tap SEL\nwait 300\nrow Projects\nwait 200\ntap SEL\nwait 300\n"
                        f"row PROJ {slot}\nwait 200\ntap SEL\nwait 500\nsaid LOADED slot {slot}\n"
                        f"tap HOME\nwait 300\ntap HOME\nwait 300\nstats reset\ntap PLAY\n"
                        f"wait 1000\nsaid Play\nwait 90000\nexpect playing 0\nstats\n"
                    )
                    pr = subprocess.run(
                        [str(host), str(play_xy), td], capture_output=True, text=True,
                        env={**os.environ, "LOOM_LOAD": "0"},
                    )
                    if pr.returncode != 0:
                        raise SystemExit(
                            f"verify_hw: pack_{name} slot {slot} ({song}) failed host playback\n"
                            f"{pr.stdout[-1200:]}\n{pr.stderr[-1200:]}"
                        )
                    st = [ln for ln in (pr.stdout + pr.stderr).splitlines() if ln.startswith("stats:")]
                    print(f"       slot {slot} ({song}): {st[-1] if st else 'ok'}", flush=True)
    return built


def _ensure_packs(packs_dir: Path) -> Path:
    if not (packs_dir / "pack_stress.loom8").exists() or not (packs_dir / "pack_songs.loom8").exists():
        print(f"==> Generating factory stress/song packs in {packs_dir} ...", flush=True)
        build_factory_packs(packs_dir, verify=False)
    return packs_dir


# --------------------------------------------------------- Device control ---

def connect(tries: int = 45):
    global _dev
    _load_hw_modules()
    for _ in range(tries):
        try:
            _dev = _fr.FM1()
            return _dev
        except SystemExit:
            time.sleep(1.0)
    raise SystemExit("verify_hw: no FM-1 found on USB-MIDI")


def disconnect():
    global _dev
    if _dev is not None:
        try:
            _dev.sysex(_fr.SR + [2])  # BYE screen reader
        except Exception:
            pass
        for p in (_dev.out, _dev.inp):
            try:
                p.close()
            except Exception:
                pass
    _dev = None


def run(*cmds):
    _dev.run([str(c) for c in cmds])


def release_all():
    _dev.btn = 0
    _dev.keys = 0
    _dev.buttons()
    time.sleep(0.06)
    _dev.keys_send()
    time.sleep(0.06)
    _dev.sysex(_fr.LC + [4, 4097 & 0x7F, 4097 >> 7])  # MASTER back to pot
    time.sleep(0.15)


def where(retries: int = 5) -> str:
    s = ""
    for _ in range(retries):
        _dev.sysex(_fr.SR + [1, 1])
        time.sleep(0.12)
        for _ in _dev.inp.iter_pending():
            pass
        _dev.sysex(_fr.SR + [3])
        s = " ".join(
            f[2:].decode("latin1", "replace")
            for f in _dev.frames(_fr.SR, 0.85, until=lambda f: f[:2] == b"\x10\x00")
            if f and f[0] == 16
        )
        if s.strip():
            return s
        time.sleep(0.15)
    return s


def crash_log() -> list[str]:
    _dev.sysex(_fr.LG)
    return [f.decode("latin1", "replace") for f in _dev.frames(_fr.LG, 2.0, until=lambda f: f == b"end") if f != b"end"]


def crashes_list():
    _dev.sysex(_fr.LH)
    raw = [f.decode("latin1", "replace") for f in _dev.frames(_fr.LH, 2.0, until=lambda f: f.startswith(b"end "))]
    return _fr.parse_crash_frames(raw)


def assert_no_crash(tag: str, base_crashes: int = 0) -> int:
    recs, _ = crashes_list()
    if len(recs) > base_crashes:
        print(f"!! CRASH DETECTED after {tag}: {recs}", flush=True)
        for ln in crash_log():
            print("  log:", ln, flush=True)
        raise RuntimeError(f"crash detected after {tag}")
    return len(recs)


def device_info() -> str:
    disconnect()
    time.sleep(0.25)
    r = subprocess.run([PY, str(BASE_TOOLS / "fm1_install.py"), "--info"], capture_output=True, text=True)
    connect()
    return r.stdout.strip()


def flash_pkg(pkg: str | Path) -> str:
    disconnect()
    time.sleep(0.4)
    print(f"==> Flashing {pkg} ...", flush=True)
    r = subprocess.run([PY, str(BASE_TOOLS / "fm1_install.py"), str(pkg), "--yes"])
    if r.returncode != 0:
        raise SystemExit(f"verify_hw: fm1_install.py failed (rc={r.returncode})")
    time.sleep(4.0)
    connect()
    time.sleep(0.6)
    ident = device_info()
    print(f"  identity: {ident}", flush=True)
    return ident


def backup_device(path: Path):
    disconnect()
    time.sleep(0.4)
    path.parent.mkdir(parents=True, exist_ok=True)
    print(f"==> Backing up current FM-1 projects/presets -> {path} ...", flush=True)
    r = subprocess.run([PY, str(BASE_TOOLS / "fm1_backup.py"), "backup", str(path), "--magic", "LM8B"])
    connect()
    if r.returncode != 0:
        raise SystemExit(f"verify_hw: fm1_backup.py backup failed (rc={r.returncode})")


def restore_backup(path: Path):
    disconnect()
    time.sleep(0.4)
    print(f"==> Restoring {path} (press SEL on FM-1 if prompted) ...", flush=True)
    r = subprocess.run([PY, str(BASE_TOOLS / "fm1_backup.py"), "restore", str(path), "--yes"])
    time.sleep(2.0)
    connect()
    time.sleep(0.4)
    if r.returncode != 0:
        raise SystemExit(f"verify_hw: fm1_backup.py restore failed (rc={r.returncode})")


# ----------------------------------------------------------- UI navigation ---

def is_playing(s: str) -> bool:
    return re.search(r"\bplaying, tempo", s) is not None


def stop():
    if is_playing(where()):
        run("tap", "PLAY", "wait", 500)


def close_lists() -> str:
    for _ in range(5):
        s = where()
        if " list." not in s and "?" not in s:
            return s
        run("tap", "HOME", "wait", 280)
    return where()


def glo(page: str) -> str:
    s = where()
    for _ in range(4):
        if s.split(",")[0] in GLO_ALL and " list." not in s and "?" not in s:
            break
        run("tap", "HOME" if (" list." in s or "?" in s) else "GLO", "wait", 350)
        s = where()
    for _ in range(len(GLO_ALL) + 3):
        if s.startswith(page + ","):
            return s
        m = re.search(r"page (\d+) of (\d+)", s)
        cur = int(m.group(1)) if m else 1
        want = GLO_ALL.index(page) + 1
        run("turn", "SELECT", 1 if cur < want else -1, "wait", 260)
        s = where()
    if s.startswith(page + ","):
        return s
    raise SystemExit(f"verify_hw: could not reach GLO page {page}: {s!r}")


def open_glo_submenu(name: str) -> str:
    close_lists()
    glo("Mix")
    s = ""
    for _ in range(4):
        run("tap", "SEL", "wait", 380)
        s = where()
        if " list." in s:
            break
    else:
        raise SystemExit(f"verify_hw: GLO list did not open: {s!r}")
    for _ in range(10):
        if re.search(r", 1 of \d+", s):
            break
        run("turn", "SELECT", -5, "wait", 180)
        s = where()
    for _ in range(8):
        if re.search(rf"\b{re.escape(name)}\b", s, re.I):
            break
        run("turn", "SELECT", 1, "wait", 180)
        s = where()
    else:
        raise SystemExit(f"verify_hw: no {name} in GLO list: {s!r}")
    run("tap", "SEL", "wait", 380)
    return where()


def arrange() -> str:
    close_lists()
    for _ in range(5):
        s = where()
        if s.startswith("Arrange,") and " list." not in s and "?" not in s:
            return s
        run("tap", "HOME", "wait", 320)
    raise SystemExit(f"verify_hw: could not reach Arrange: {where()!r}")


def on_edit() -> str:
    close_lists()
    for _ in range(5):
        s = where()
        if s.startswith("Engine,") and " list." not in s and "?" not in s:
            return s
        run("tap", "HOME" if (" list." in s or "?" in s) else "EDIT", "wait", 320)
    raise SystemExit(f"verify_hw: could not reach Engine: {where()!r}")


def set_usb_full():
    s = open_glo_submenu("SETTINGS")
    for _ in range(12):
        if "USB AUDIO" in s:
            break
        run("turn", "SELECT", 1, "wait", 180)
        s = where()
    if "USB AUDIO" not in s:
        raise SystemExit(f"verify_hw: no USB AUDIO in SETTINGS list: {s!r}")
    for _ in range(4):
        if "USB AUDIO full" in s:
            break
        run("turn", "ALGO", 1, "wait", 280)
        s = where()
    close_lists()
    time.sleep(3.8)  # let autosave finish before audio playback
    if "USB AUDIO full" not in s:
        raise SystemExit(f"verify_hw: USB AUDIO did not switch to full: {s!r}")


def open_proj(slot: int) -> bool:
    s = open_glo_submenu("PROJECTS")
    for _ in range(10):
        if re.search(r", 1 of \d+", s):
            break
        run("turn", "SELECT", -5, "wait", 200)
        s = where()
    for _ in range(8):
        if re.search(rf"\bPROJ {slot}\b", s, re.I):
            break
        run("turn", "SELECT", 1, "wait", 180)
        s = where()
    else:
        raise SystemExit(f"verify_hw: no PROJ {slot} in PROJECTS list: {s!r}")
    tail = s.lower().split(f"proj {slot}")[1][:12]
    if "open" in tail:
        close_lists()
        return False
    run("tap", "SEL", "wait", 550)
    if "?" in where():
        run("tap", "SEL", "wait", 650)
    for _ in range(14):
        s = where()
        if " list." not in s and "?" not in s:
            return True
        time.sleep(0.4)
    raise SystemExit(f"verify_hw: load PROJ {slot} did not finish: {s!r}")


def load_slot_song(slot: int) -> str:
    if not open_proj(slot):
        open_proj(3 if slot == 2 else 2)
        open_proj(slot)
    s = arrange()
    for _ in range(4):
        if s.startswith("Song,"):
            return s
        run("turn", "SELECT", 1 if s.startswith("Arrange,") else -1, "wait", 280)
        s = where()
    raise SystemExit(f"verify_hw: could not reach Song page: {s!r}")


def new_project():
    s = open_glo_submenu("PROJECTS")
    for _ in range(10):
        if "NEW PROJECT" in s:
            break
        run("turn", "SELECT", 1, "wait", 180)
        s = where()
    if "NEW PROJECT" not in s:
        raise SystemExit(f"verify_hw: no NEW PROJECT in PROJECTS list: {s!r}")
    run("tap", "SEL", "wait", 380)
    if "?" in where():
        run("tap", "SEL", "wait", 750)
    close_lists()


def select_track(t: int) -> str:
    for _ in range(16):
        s = on_edit()
        m = re.search(r"\bT(\d+) ", s)
        if m and int(m.group(1)) == t:
            return s
        cur = int(m.group(1)) if m else 0
        run("turn", "ALGO", 1 if cur < t else -1, "wait", 240)
    raise SystemExit(f"verify_hw: could not select T{t}: {where()!r}")


def select_engine(name: str, force_reload: bool = False) -> str:
    s = on_edit()
    m = re.search(r"\bengine ([a-z0-9-]+)", s)
    if m and m.group(1) == name and not force_reload:
        return s
    if m and m.group(1) == name and force_reload:
        other = "rayon" if name != "rayon" else "knit"
        select_engine(other, force_reload=False)
    run("tap", "SEL", "wait", 350)
    s = where()
    if not re.search(r"\bENGINE ([a-z0-9-]+)", s):
        for _ in range(10):
            if re.search(r", 1 of \d+", s):
                break
            run("turn", "SELECT", -5, "wait", 160)
            s = where()
        for _ in range(16):
            if re.search(r"\bENGINE ([a-z0-9-]+)", s):
                break
            run("turn", "SELECT", 1, "wait", 160)
            s = where()
    # Scan clamped ALGO list in both directions so engine picker order never matters
    found = False
    for step_dir in (1, -1):
        prev = None
        for _ in range(20):
            s = where()
            m = re.search(r"\bENGINE ([a-z0-9-]+)", s)
            if not m:
                raise SystemExit(f"verify_hw: could not locate ENGINE row in list: {s!r}")
            now = m.group(1)
            if now == name:
                found = True
                break
            if now == prev:
                break
            prev = now
            run("turn", "ALGO", step_dir, "wait", 150)
        if found:
            break
    if not found:
        raise SystemExit(f"verify_hw: could not find engine {name} in list: {s!r}")
    run("tap", "SEL", "wait", 580)
    s = on_edit()
    if f"engine {name}" not in s:
        raise SystemExit(f"verify_hw: engine is not {name}: {s!r}")
    return s


def set_poly():
    on_edit()
    run("turn", "SELECT", 1, "wait", 280)
    for _ in range(6):
        if "mode poly" in where():
            break
        run("turn", "K1", -1, "wait", 200)
    run("turn", "SELECT", -1, "wait", 280)


def chord(ks: list[int], down: int):
    m = 0
    for k in ks:
        m |= 1 << k
    _dev.keys = (_dev.keys | m) if down else (_dev.keys & ~m)
    _dev.keys_send()


# ------------------------------------------------------- Audio & telemetry ---

def _sox_available() -> bool:
    return shutil.which("sox") is not None and _gs is not None


def record_start(wav_path: Path):
    wav_path.parent.mkdir(parents=True, exist_ok=True)
    driver = "coreaudio" if sys.platform == "darwin" else "alsa"
    p = subprocess.Popen(
        ["sox", "-q", "-t", driver, REC_DEVICE, "-b", "16", str(wav_path)],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
    )
    time.sleep(1.2)
    return p, wav_path


def record_stop_and_analyze(rec) -> dict:
    import numpy as np
    p, wav_path = rec
    p.send_signal(signal.SIGINT)
    try:
        p.wait(timeout=10)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
    r = subprocess.run([PY, str(DEMOS / "glitch_scan.py"), str(wav_path)], capture_output=True, text=True)
    scan_line = (r.stdout.strip() or r.stderr.strip())
    x, fs = _gs.read(str(wav_path))
    dur = len(x) / fs
    st = x[:, :2].astype(np.float64) / 32768.0
    rms = float(np.sqrt(np.mean(st ** 2)))
    peak = float(np.max(np.abs(st)))
    rms_db = round(20 * np.log10(max(rms, 1e-12)), 2)
    peak_db = round(20 * np.log10(max(peak, 1e-12)), 2)
    m_rep = re.search(r"repeat (\d+)", scan_line)
    m_z = re.search(r"zeros (\d+)", scan_line)
    m_h = re.search(r"hold (\d+)", scan_line)
    return {
        "wav": str(wav_path),
        "seconds": round(dur, 2),
        "channels": int(x.shape[1]),
        "fs": int(fs),
        "rms_db": rms_db,
        "peak_db": peak_db,
        "repeat": int(m_rep.group(1)) if m_rep else -1,
        "zeros": int(m_z.group(1)) if m_z else -1,
        "hold": int(m_h.group(1)) if m_h else -1,
        "scan": scan_line,
    }


def play_slot(slot: int, name: str, expected_secs: int, out_dir: Path,
              has_prof: bool = True, record: bool = True) -> dict:
    print(f"  [song] slot {slot}: {name} (~{expected_secs}s)...", flush=True)
    stop()
    load_slot_song(slot)
    run("master", 0, "wait", 150)  # keep speaker silent while recording USB audio
    rec = record_start(out_dir / f"rec_{name}.wav") if record else None
    p0 = None
    if has_prof:
        try:
            p0 = _pr.snap(_dev, reset_worst=True)
        except TimeoutError:
            p0 = None
    run("tap", "PLAY", "wait", 300)
    t0 = time.time()
    p_prev = p_last = p0
    worst = None
    max_load = max_voices = 0
    guard_0 = drops_0 = steals_0 = None
    guard_last = drops_last = steals_last = 0
    if has_prof:
        glo("Debug")
    limit = expected_secs * 1.5 + 15
    stopped_n = 0
    while time.time() - t0 < limit:
        time.sleep(0.8)
        s = where()
        playing = is_playing(s)
        if has_prof:
            try:
                pn = _pr.snap(_dev, reset_worst=True)
                if p_prev:
                    dd = _pr.diff(p_prev, pn)
                    if dd:
                        if guard_0 is None:
                            guard_0, drops_0, steals_0 = dd["guard"], dd["drops"], dd.get("steals", 0)
                        guard_last, drops_last, steals_last = dd["guard"], dd["drops"], dd.get("steals", 0)
                        max_load = max(max_load, dd["load"])
                        max_voices = max(max_voices, dd["voices"])
                        if playing and (worst is None or dd["worst"]["all"] > worst["all"]):
                            worst = dict(dd["worst"])
                if playing:
                    p_last = pn
                p_prev = pn
            except TimeoutError:
                pass
        if not playing and re.search(r"\bstopped, tempo", s):
            stopped_n += 1
            if stopped_n >= 2:
                break
        else:
            stopped_n = 0
    elapsed = round(time.time() - t0, 1)
    audio = record_stop_and_analyze(rec) if rec else None
    res = {"song": name, "slot": slot, "elapsed": elapsed, "ended": stopped_n >= 2, "audio": audio}
    if has_prof and p0 and p_last:
        whole = _pr.diff(p0, p_last)
        if whole:
            res["stages"] = {k: round(v, 2) for k, v in whole["stage"].items()}
            res["worst"] = {k: round(v, 1) for k, v in (worst or whole["worst"]).items()}
            eng = {}
            for h in ("eng0", "eng1"):
                for k, v in whole[h].items():
                    eng[k] = round(eng.get(k, 0.0) + v, 2)
            res["engines"] = eng
            res["guard"] = guard_last - (guard_0 or 0)
            res["drops"] = drops_last - (drops_0 or 0)
            res["steals"] = steals_last - (steals_0 or 0)
            res["max_load_pct"] = max_load
            res["max_voices"] = max_voices
            st, w = res["stages"], res["worst"]
            print(
                f"    all={st['all']:.1f}% (seq={st['seq']:.1f} s0={st['synth0']:.1f} s1={st['synth1']:.1f} "
                f"drm={st['drum']:.1f} mst={st['master']:.1f} note={st['note']:.1f} prep={st['prep']:.1f}) | "
                f"worst={w['all']:.0f}% | guard=+{res['guard']} drops=+{res['drops']} steals=+{res['steals']}",
                flush=True,
            )
    if audio:
        print(
            f"    audio: {audio['seconds']}s rms={audio['rms_db']}dB peak={audio['peak_db']}dB | {audio['scan']}",
            flush=True,
        )
    if not res["ended"]:
        stop()
    return res


def note_on_sweep(engines: list[str]) -> dict:
    print("  [sweep] rapid polyphonic note-on + chord hold across engines...", flush=True)
    new_project()
    run("master", 0, "wait", 150)
    select_track(3)
    out = {}
    for eng in engines:
        # Force reload so preset 1 is always tested deterministically (even if T3 already holds that engine)
        select_engine(eng, force_reload=True)
        set_poly()
        time.sleep(0.2)
        p0 = _pr.snap(_dev, reset_worst=True)
        for _ in range(5):
            for k in CHORD6:
                chord([k], 1)
                time.sleep(0.025)
            time.sleep(0.32)
            chord(CHORD6, 0)
            time.sleep(0.08)
        p1 = _pr.snap(_dev, reset_worst=True)
        dd = _pr.diff(p0, p1)
        st, w = dd["stage"], dd["worst"]
        out[eng] = {
            "all": round(st["all"], 2),
            "synth0": round(st["synth0"], 2),
            "synth1": round(st["synth1"], 2),
            "note": round(st["note"], 2),
            "worst_all": round(w["all"], 1),
            "worst_note": round(w["note"], 1),
            "guard": dd["guard"],
            "drops": dd["drops"],
        }
        print(
            f"    {eng:10s}: all={st['all']:5.1f}% (s0={st['synth0']:4.1f} s1={st['synth1']:4.1f} "
            f"note={st['note']:4.2f}%) worst={w['all']:4.0f}% (note={w['note']:4.1f}%)",
            flush=True,
        )
    chord(CHORD6, 0)
    return out


def mirror_grab(png_path: Path) -> str | None:
    disconnect()
    time.sleep(0.25)
    r = subprocess.run([PY, str(BASE_TOOLS / "fm1_mirror.py"), str(png_path)], capture_output=True, text=True)
    connect()
    if r.returncode != 0:
        return None
    try:
        from PIL import Image
        im = Image.open(png_path).convert("RGB")
        return hashlib.sha256(im.tobytes()).hexdigest()[:16]
    except ImportError:
        return hashlib.sha256(png_path.read_bytes()).hexdigest()[:16]


def read_stacks() -> dict:
    v = [x - (1 << 32) if x >= (1 << 31) else x for x in _pr.ask(_dev, 5)]
    return {
        "left": {"main": v[0], "irq": v[1], "cpu1": v[2]},
        "least_ever": {"main": v[3], "irq": v[4], "cpu1": v[5]},
    }


def ui_and_mirror_checks(out_dir: Path, do_mirror: bool = True) -> dict:
    print("  [ui] exercising pages, SEL submenus, 8 Help cards, 14 engines/presets, 5 kits, Large Type & Themes...", flush=True)
    new_project()
    run("master", 0, "wait", 150)
    shots, screens = {}, {}

    screens["arrange"] = arrange()
    if do_mirror:
        h = mirror_grab(out_dir / "lcd_arrange.png")
        if h:
            shots["arrange"] = h

    select_track(3)
    select_engine("knit", force_reload=True)
    screens["engine_knit"] = on_edit()

    run("tap", "SEL", "wait", 350)
    screens["list_engine"] = where()
    if do_mirror:
        h = mirror_grab(out_dir / "lcd_list_engine.png")
        if h:
            shots["list_engine"] = h
    close_lists()

    # 8 Help cards (tests card_unpack / BPE decompression on real silicon)
    help_texts = {}
    for btn in ("EDIT", "ENV", "LFO", "FX", "SEQ", "ARP", "GLO", "SAVE"):
        if btn in ("GLO", "SAVE"):
            run("tap", "EDIT", "wait", 200)
        else:
            run("tap", btn, "wait", 220)
        run("press", btn, "wait", 1050)
        help_texts[btn] = where()
        run("release", btn, "wait", 250)
    screens["help"] = help_texts

    # Walk EDIT subpages, ENV, LFO, FX, SEQ, ARP, and all 8 release GLO pages
    on_edit()
    for p in range(4):
        screens[f"edit_p{p + 1}"] = where()
        run("turn", "SELECT", 1, "wait", 200)
    for btn in ("ENV", "LFO", "FX", "SEQ", "ARP"):
        run("tap", btn, "wait", 260)
        screens[f"mode_{btn.lower()}"] = where()
        run("turn", "SELECT", 1, "wait", 200)
        screens[f"mode_{btn.lower()}_p2"] = where()
    for gp in ("Mix", "FX I", "FX II", "Master EQ", "Master FX", "Master filter", "Master out", "LFO"):
        screens[f"glo_{gp}"] = glo(gp)

    # All 14 engines + preset stepping (tests PRESET_TPL unpacking)
    select_track(3)
    preset_ok = {}
    for eng in EG_STD:
        select_engine(eng)
        if eng not in ("kit", "midi"):
            run("turn", "PRESET", 1, "wait", 240)
            s1 = where()
            run("turn", "PRESET", 1, "wait", 240)
            s2 = where()
            chord([WHITE_K[3], WHITE_K[5]], 1)
            time.sleep(0.10)
            chord([WHITE_K[3], WHITE_K[5]], 0)
            preset_ok[eng] = [s1[:90], s2[:90]]
        else:
            preset_ok[eng] = [where()[:90]]
    screens["presets"] = preset_ok

    # 5 factory kits on T1 (tests GKIT unpacking)
    select_track(1)
    on_edit()
    def goto_kit_row():
        run("tap", "SEL", "wait", 350)
        s = where()
        for _ in range(10):
            if re.search(r", 1 of \d+", s):
                break
            run("turn", "SELECT", -5, "wait", 160)
            s = where()
        for _ in range(18):
            if re.search(r"list\.\s+KIT\s+", s):
                return s
            run("turn", "SELECT", 1, "wait", 160)
            s = where()
        return None

    kit_loaded = []
    if goto_kit_row():
        for i in range(5):
            run("turn", "ALGO", 1, "wait", 220)
            ks = where()
            run("tap", "SEL", "wait", 380)
            for pad in (0, 2, 4, 6):
                chord([pad], 1)
                time.sleep(0.05)
                chord([pad], 0)
                time.sleep(0.04)
            kit_loaded.append(f"{ks[:60]} -> {where()[:60]}")
            if i < 4 and not goto_kit_row():
                break
    close_lists()
    screens["kits"] = kit_loaded

    # Large Type + Theme toggle & restore (GLO > SEL > SETTINGS > Screen)
    toggled = []
    for item in ("LARGE TYPE", "THEME"):
        def goto_screen_item():
            s = open_glo_submenu("SETTINGS")
            for _ in range(12):
                if re.search(r"\bScreen\b", s, re.I):
                    break
                run("turn", "SELECT", 1, "wait", 160)
                s = where()
            if not re.search(r"\bScreen\b", s, re.I):
                return None
            run("tap", "SEL", "wait", 350)
            s = where()
            for _ in range(10):
                if re.search(rf"\b{re.escape(item)}\b", s, re.I):
                    return s
                run("turn", "SELECT", 1, "wait", 160)
                s = where()
            return None

        before = goto_screen_item()
        if before:
            run("turn", "ALGO", 1, "wait", 280)
            after = where()
            close_lists()
            run("tap", "EDIT", "wait", 260)
            toggled.append((item, before[:65], after[:65]))
            if goto_screen_item():
                run("turn", "ALGO", -1, "wait", 280)
            close_lists()
    screens["setup_toggles"] = toggled
    return {"mirror_sha256": shots, "screens": screens}


# --------------------------------------------------------------- Commands ---

def collect_profile(out_json: Path, label: str, pkg: str | None, out_dir: Path,
                    packs_dir: Path, only_str: str | None, record: bool,
                    do_mirror: bool, do_backup: bool, leave_stress: bool,
                    resume: bool) -> dict:
    packs = _ensure_packs(packs_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    if record and not _sox_available():
        print("  note: sox or numpy not found; skipping USB audio recording (pass --no-record to silence)", flush=True)
        record = False

    ident = flash_pkg(pkg) if pkg else device_info()
    release_all()
    stop()
    base_crashes = assert_no_crash("initial")

    user_bak = out_dir / "user_before.loom8"
    if do_backup and not user_bak.exists():
        backup_device(user_bak)

    only = set(only_str.split(",")) if only_str else {"stress", "songs", "sweep", "ui", "stacks"}
    if resume and out_json.exists():
        results = json.loads(out_json.read_text())
        if ident:
            results["identity"] = ident
    else:
        results = {
            "label": label, "pkg": str(pkg or ""), "identity": ident,
            "songs": {}, "sweep": {}, "ui": {}, "stacks": {},
        }

    def save_now():
        out_json.parent.mkdir(parents=True, exist_ok=True)
        out_json.write_text(json.dumps(results, indent=2) + "\n")

    try:
        if "stress" in only and any(n not in results["songs"] for _, n, _ in STRESS_SLOTS):
            restore_backup(packs / "pack_stress.loom8")
            if record:
                set_usb_full()
            for slot, name, secs in STRESS_SLOTS:
                if name in results["songs"]:
                    continue
                results["songs"][name] = play_slot(slot, name, secs, out_dir, has_prof=True, record=record)
                assert_no_crash(f"song:{name}", base_crashes)
                save_now()

        if "songs" in only and any(n not in results["songs"] for _, n, _ in SONG_SLOTS):
            restore_backup(packs / "pack_songs.loom8")
            if record:
                set_usb_full()
            for slot, name, secs in SONG_SLOTS:
                if name in results["songs"]:
                    continue
                results["songs"][name] = play_slot(slot, name, secs, out_dir, has_prof=True, record=record)
                assert_no_crash(f"song:{name}", base_crashes)
                save_now()

        if "sweep" in only and not results["sweep"]:
            results["sweep"] = note_on_sweep(SWEEP_ENGINES)
            assert_no_crash("note_on_sweep", base_crashes)
            save_now()

        if "ui" in only and not results["ui"]:
            results["ui"] = ui_and_mirror_checks(out_dir, do_mirror=do_mirror)
            assert_no_crash("ui_and_mirror", base_crashes)
            save_now()

        if "stacks" in only:
            results["stacks"] = read_stacks()
            print("  [stacks]", json.dumps(results["stacks"]), flush=True)

        if leave_stress:
            restore_backup(packs / "pack_stress.loom8")
            if record:
                set_usb_full()
        elif do_backup and user_bak.exists():
            restore_backup(user_bak)

        release_all()
        results["crashes_total"] = assert_no_crash("final", base_crashes)
        save_now()
        print(f"==> Saved hardware snapshot: {out_json}", flush=True)
        return results
    except Exception:
        if do_backup and user_bak.exists() and not leave_stress:
            try:
                restore_backup(user_bak)
            except Exception:
                pass
        release_all()
        raise
    finally:
        disconnect()


def compare_snapshots(base_path: Path, cand_path: Path,
                      max_cpu_reg: float = 1.0, max_sweep_reg: float = 2.5,
                      max_stack_drop: int = 512) -> int:
    b = json.loads(base_path.read_text())
    o = json.loads(cand_path.read_text())
    fails = []

    print("\n================ REAL FM-1 SILICON A/B COMPARISON ================")
    print(f"Baseline : {b.get('label', base_path.name)} ({b.get('identity', '')})")
    print(f"Candidate: {o.get('label', cand_path.name)} ({o.get('identity', '')})\n")

    common_songs = [n for n in ("stress", "stress_new", "stress_lace", "techno", "ambient")
                    if n in b.get("songs", {}) and n in o.get("songs", {})]
    if common_songs:
        print("--- 1. Dense Songs (24 MHz Cycle Profiler + USB Audio Glitch Scan) ---")
        print(f"{'Song':<12} {'Base all%':>9} {'Cand all%':>9} {'Delta':>7} | {'Base Wst':>8} {'Cand Wst':>8} | "
              f"{'Base Note':>9} {'Cand Note':>9} | {'Glitches (B/C)':>14} | {'RMS dB (B/C)':>14}")
        for name in common_songs:
            bs, os_ = b["songs"][name], o["songs"][name]
            ba, oa = bs["stages"]["all"], os_["stages"]["all"]
            bw, ow = bs["worst"]["all"], os_["worst"]["all"]
            bn, on = bs["stages"]["note"], os_["stages"]["note"]
            delta = oa - ba
            ba_aud, oa_aud = bs.get("audio"), os_.get("audio")
            bg = f"{ba_aud['repeat']}/{ba_aud['zeros']}/{ba_aud['hold']}" if ba_aud else "-"
            og = f"{oa_aud['repeat']}/{oa_aud['zeros']}/{oa_aud['hold']}" if oa_aud else "-"
            rms_s = f"{ba_aud['rms_db']:6.2f}/{oa_aud['rms_db']:6.2f}" if (ba_aud and oa_aud) else "-"
            flag = "  FAIL" if delta > max_cpu_reg else ""
            print(f"{name:<12} {ba:8.2f}% {oa:8.2f}% {delta:+6.2f}% | {bw:7.1f}% {ow:7.1f}% | "
                  f"{bn:8.2f}% {on:8.2f}% | {bg:>6} / {og:<5} | {rms_s:>14}{flag}")
            if delta > max_cpu_reg:
                fails.append(f"song {name}: CPU load regressed {delta:+.2f}% (limit +{max_cpu_reg:.2f}%)")
            if oa_aud and any(oa_aud[k] > 0 for k in ("repeat", "zeros", "hold")):
                fails.append(f"song {name}: USB audio glitch detected ({og})")
            if os_.get("drops", 0) > bs.get("drops", 0):
                fails.append(f"song {name}: audio dropouts increased ({bs.get('drops')} -> {os_.get('drops')})")

        print("\n--- 2. Stage Breakdown on Worst Stress ---")
        for name in ("stress", "stress_new"):
            if name not in common_songs:
                continue
            bs, os_ = b["songs"][name]["stages"], o["songs"][name]["stages"]
            parts = [f"{k}:{bs[k]:.1f}->{os_[k]:.1f}({os_[k] - bs[k]:+.1f})"
                     for k in ("all", "seq", "synth0", "synth1", "drum", "fx1", "fx2", "master", "note", "wait", "prep", "out")
                     if k in bs and k in os_]
            print(f"  {name}: " + "  ".join(parts))

    common_eng = [e for e in b.get("sweep", {}) if e in o.get("sweep", {})]
    if common_eng:
        print("\n--- 3. Rapid Polyphonic Note-On + Chord Sweep ---")
        print(f"{'Engine':<10} {'Base all%':>9} {'Cand all%':>9} {'Delta':>7} | "
              f"{'Base note%':>10} {'Cand note%':>10} | {'Base Wst':>8} {'Cand Wst':>8}")
        for eng in common_eng:
            be, oe = b["sweep"][eng], o["sweep"][eng]
            delta = oe["all"] - be["all"]
            flag = "  FAIL" if delta > max_sweep_reg else ""
            print(f"{eng:<10} {be['all']:8.2f}% {oe['all']:8.2f}% {delta:+6.2f}% | "
                  f"{be['note']:9.2f}% {oe['note']:9.2f}% | {be['worst_all']:7.1f}% {oe['worst_all']:7.1f}%{flag}")
            if delta > max_sweep_reg:
                fails.append(f"sweep {eng}: CPU load regressed {delta:+.2f}% (limit +{max_sweep_reg:.2f}%)")

    bm = b.get("ui", {}).get("mirror_sha256", {})
    om = o.get("ui", {}).get("mirror_sha256", {})
    common_m = [k for k in bm if k in om]
    if common_m:
        print("\n--- 4. Live Hardware LCD Mirror Pixel Parity (240x240 RGB SHA-256) ---")
        for k in common_m:
            st = "MATCH" if bm[k] == om[k] else "DIFF"
            print(f"  {k:<15}: base={bm[k]} cand={om[k]} -> {st}")

    bst = b.get("stacks", {}).get("left", {})
    ost = o.get("stacks", {}).get("left", {})
    if bst and ost:
        print("\n--- 5. Hardware Stack Watermarks (bytes never used; higher = more headroom) ---")
        for k in ("main", "irq", "cpu1"):
            if k in bst and k in ost:
                diff = ost[k] - bst[k]
                flag = "  FAIL" if diff < -max_stack_drop else ""
                print(f"  {k:<6}: base={bst[k]:5d} B -> cand={ost[k]:5d} B ({diff:+d} B){flag}")
                if diff < -max_stack_drop:
                    fails.append(f"stack {k}: headroom dropped by {-diff} B (limit {max_stack_drop} B)")

    bc, oc = b.get("crashes_total", 0), o.get("crashes_total", 0)
    print(f"\nCrashes: base={bc}, cand={oc}")
    if oc > bc:
        fails.append(f"crashes increased ({bc} -> {oc})")

    if fails:
        print("\nRESULT: FAILED")
        for f in fails:
            print("  -", f)
        return 1
    print("\nRESULT: ALL REAL-HARDWARE CHECKS PASSED")
    return 0


def cmd_release_qa(args) -> int:
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    record = not args.no_record
    if record and not _sox_available():
        print("  note: sox or numpy not found; skipping USB audio recording", flush=True)
        record = False

    ident = flash_pkg(args.pkg) if args.pkg else device_info()
    release_all()
    stop()
    base_crashes = assert_no_crash("release_initial")
    if record:
        set_usb_full()

    results = {"pkg": str(args.pkg or ""), "identity": ident, "songs": {}, "ui": {}, "log_tail": []}
    fails = []
    try:
        if not args.no_songs:
            for slot, name, secs in STRESS_SLOTS:
                sres = play_slot(slot, name, secs, out_dir, has_prof=False, record=record)
                results["songs"][name] = sres
                assert_no_crash(f"release_song:{name}", base_crashes)
                aud = sres.get("audio")
                if aud and any(aud[k] > 0 for k in ("repeat", "zeros", "hold")):
                    fails.append(f"release song {name}: USB audio glitch ({aud['scan']})")

        results["ui"] = ui_and_mirror_checks(out_dir, do_mirror=False)
        assert_no_crash("release_ui", base_crashes)

        ui_s = results["ui"]["screens"]
        for btn in ("EDIT", "ENV", "LFO", "FX", "SEQ", "ARP", "GLO", "SAVE"):
            if f"{btn} button." not in ui_s["help"].get(btn, ""):
                fails.append(f"help card {btn} did not read back cleanly: {ui_s['help'].get(btn, '')!r}")
        if len(ui_s.get("presets", {})) != len(EG_STD):
            fails.append(f"expected {len(EG_STD)} engines tested, got {len(ui_s.get('presets', {}))}")
        if len(ui_s.get("kits", [])) < 4:
            fails.append(f"expected >=4 factory kits loaded, got {len(ui_s.get('kits', []))}")
        if len(ui_s.get("setup_toggles", [])) != 2:
            fails.append(f"expected LARGE TYPE + THEME toggles, got {ui_s.get('setup_toggles')}")

        log = crash_log()
        results["log_tail"] = log
        results["ble_advertising"] = any("advertise:" in ln for ln in log)
        results["sound_ready"] = any("sound back: ready" in ln for ln in log)
        results["crashes_total"] = assert_no_crash("release_final", base_crashes)
    finally:
        release_all()
        disconnect()

    out_path = out_dir / "release_qa.json"
    out_path.write_text(json.dumps(results, indent=2) + "\n")
    print(f"==> Saved {out_path} (BLE={results['ble_advertising']} sound_ready={results['sound_ready']} "
          f"crashes={results['crashes_total']})", flush=True)
    if fails:
        print("RELEASE QA FAILED:")
        for f in fails:
            print("  -", f)
        return 1
    print("RESULT: RELEASE QA PASSED")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_pack = sub.add_parser("pack", help="Generate factory-only dense project backups via loom_host")
    p_pack.add_argument("--out", type=Path, default=DEFAULT_PACKS)
    p_pack.add_argument("--host", type=Path, default=None)
    p_pack.add_argument("--no-verify", action="store_true")

    p_save = sub.add_parser("save", help="Profile a DEV firmware on the real FM-1 and save a JSON snapshot")
    p_save.add_argument("out_json", type=Path)
    p_save.add_argument("--label", default=None)
    p_save.add_argument("--pkg", default=None, help=".fwsc package to flash first (omit with --no-flash)")
    p_save.add_argument("--no-flash", action="store_true")
    p_save.add_argument("--out", type=Path, default=None, help="Directory for WAV/LCD artifacts")
    p_save.add_argument("--packs", type=Path, default=DEFAULT_PACKS)
    p_save.add_argument("--only", help="Comma subset: stress,songs,sweep,ui,stacks")
    p_save.add_argument("--no-record", action="store_true")
    p_save.add_argument("--no-mirror", action="store_true")
    p_save.add_argument("--no-backup", action="store_true")
    p_save.add_argument("--leave-stress", action="store_true")
    p_save.add_argument("--resume", action="store_true")

    p_cmp = sub.add_parser("compare", help="Compare two hardware snapshots or profile live against a baseline JSON")
    p_cmp.add_argument("base_json", type=Path)
    p_cmp.add_argument("cand_json", type=Path, nargs="?", default=None)
    p_cmp.add_argument("--label", default="candidate")
    p_cmp.add_argument("--pkg", default=None)
    p_cmp.add_argument("--no-flash", action="store_true")
    p_cmp.add_argument("--out", type=Path, default=ROOT / "build" / "hw_qa" / "compare")
    p_cmp.add_argument("--packs", type=Path, default=DEFAULT_PACKS)
    p_cmp.add_argument("--no-record", action="store_true")
    p_cmp.add_argument("--no-mirror", action="store_true")
    p_cmp.add_argument("--no-backup", action="store_true")
    p_cmp.add_argument("--max-cpu-reg", type=float, default=1.0)
    p_cmp.add_argument("--max-sweep-reg", type=float, default=2.5)
    p_cmp.add_argument("--max-stack-drop", type=int, default=512)

    p_rel = sub.add_parser("release-qa", help="Run full automated QA on an unmodified release .fwsc")
    p_rel.add_argument("--pkg", default=None)
    p_rel.add_argument("--no-flash", action="store_true")
    p_rel.add_argument("--out", type=Path, default=ROOT / "build" / "hw_qa" / "release_qa")
    p_rel.add_argument("--no-songs", action="store_true")
    p_rel.add_argument("--no-record", action="store_true")

    args = ap.parse_args()
    if args.cmd == "pack":
        build_factory_packs(args.out, host_bin=args.host, verify=not args.no_verify)
        return 0
    if args.cmd == "save":
        if not args.pkg and not args.no_flash:
            ap.error("save requires --pkg PKG or --no-flash")
        out_dir = args.out or (args.out_json.parent / (args.out_json.stem + "_artifacts"))
        collect_profile(
            args.out_json, args.label or args.out_json.stem,
            None if args.no_flash else args.pkg, out_dir, args.packs,
            args.only, not args.no_record, not args.no_mirror,
            not args.no_backup, args.leave_stress, args.resume,
        )
        return 0
    if args.cmd == "compare":
        if args.cand_json is None:
            if not args.pkg and not args.no_flash:
                ap.error("compare requires CAND.json, or --pkg PKG / --no-flash to collect live")
            cand_json = args.out / "candidate.json"
            collect_profile(
                cand_json, args.label, None if args.no_flash else args.pkg,
                args.out, args.packs, None, not args.no_record, not args.no_mirror,
                not args.no_backup, False, False,
            )
        else:
            cand_json = args.cand_json
        return compare_snapshots(
            args.base_json, cand_json,
            max_cpu_reg=args.max_cpu_reg,
            max_sweep_reg=args.max_sweep_reg,
            max_stack_drop=args.max_stack_drop,
        )
    if args.cmd == "release-qa":
        if not args.pkg and not args.no_flash:
            ap.error("release-qa requires --pkg RELEASE.fwsc or --no-flash")
        return cmd_release_qa(args)
    return 1


if __name__ == "__main__":
    sys.exit(main())
