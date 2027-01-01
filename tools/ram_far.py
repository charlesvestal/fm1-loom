# SPDX-License-Identifier: MPL-2.0
"""Hot functions run from RAM, one by one (tools/size_fns.py's last step on each unit's IR).

The two cores share a 32 KB instruction cache over the flash, and a busy block runs about 55 KB of code on the first
core alone, so most of it is fetched again every block: about 1.7 us for each 32 bytes, a third of the render's time
(2026-12-22, the stall counters of an FM-1). A function in RAM is never fetched from the flash, and leaves its room in
the cache to the rest.

RAM_FAR names the functions, by unit (None: the unity build). They go in the same section as the master's code
(.c1_text.dsp: only the audio interrupt and the second core's jobs run it, never while the flash is off). A direct call
reaches 4 MB, and the flash is further from the RAM than that. So every call that crosses, in either direction, goes
through the function's address in a register (one more instruction). Which calls cross is only known once the optimiser
has inlined what it inlines, so the unit is optimised here first, the calls left between the two sides are found, and
those are rewritten in the IR that is then built. The linker refuses any call that was missed.

The same code, moved: every sample is the same.

Which ones: what 10,000 samples a second of both cores' program counters found while the eight test songs played on an
FM-1 (2026-12-27), and then, of what still ran from the flash, what waited longest for its code for each of its bytes in
three busy songs (2026-12-31; tools/ram_rank.py makes that list again from a new measurement). What never came up
there is not here. A function that runs once a block is worth its room as much as a loop: its 64-byte lines have left the
cache by the next block, about 600 cycles each. RAM is short: look at the free SRAM of both builds before adding one, and
leave 1.5 KB."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

SECTION = ".c1_text.dsp"
RAM_FAR = {
    None: ["add_peak", "app_render", "out_conv", "zerof", "engine_core2_state", "engine_duck_now",
        "engine_render", "eu_entry", "fm1_cpu1_wait", "midi_due", "mst_finish", "plat_bta_job_pending",
        "plat_cpu2_busy", "plat_cpu2_run", "plat_cpu2_wait", "plat_sysex_send", "plat_usb_ch", "render_block",
        "ua_clear_app", "ret_after", "fx_done", "eng_midi_out", "c2_late", "pool_sends",
        "mel_side", "meter_put", "c2_in", "fx_job_timed", "engine_load"],
    'dsp/bass303.c': ["run_decim"],
    'dsp/drumline.c': ["drumline_render", "drumline_render_kick", "mix_1", "mix_2", "drumline_sounding",
        "dynf_bus"],
    'dsp/efx.c': ["efx_delay_blocks", "efx_lfo_hz", "efx_need", "efx_slot_run", "efx_slot_want", "in_exp2",
        "efx_delay_secs", "efx_word", "efx_send_run", "rv_need16", "lu_taps",
        "lu_line", "lu_two", "lu_wander", "lu_tank", "lu_half"],
    'dsp/fx.c': ["fx_delay_ask", "fx_lags", "fx_memory", "fx_need", "master_filters_block", "master_memory",
        "master_need", "master_room", "mf_on", "in_hp", "master_group_on", "fx_add", "fx_add_glide",
        "fx_fading"],
    'dsp/sample.c': ["smp_get", "ima_span"],
    'dsp/synth.c': ["mod_publish", "P", "P2", "bus_prepare", "cs_cost", "eng_prep", "eng_run", "ins_alloc",
        "ins_tail_set", "slot_awake", "slot_need", "slot_run", "synth_bus_join",
        "synth_conductor", "synth_idle", "synth_kit_scratch", "synth_kit_slots", "synth_load_hint", "synth_order",
        "synth_perf", "synth_prepare", "synth_tap_trk", "synth_voice_trk", "v_sounding", "voice_pitch",
        "voice_samples", "voice_render", "synth_render_on", "bus_out", "voice_chunk", "voice_knobs", "lfo_wave_value", "wrap1",
        "synth_voices_used", "tt_prep", "synth_split_ready", "organ_prep", "flt_lp", "out_mid", "out_two", "out_sends",
        "smp_on", "eng_ahead", "flt_run", "lfo_value", "lfo_hz", "synth_drum_tracks", "synth_tempo",
        "lfo_make", "lfo_wave_trem", "synth_slots_ring", "synth_bus_joins"],
    'seq/seq.c': ["arp_speed", "bar_len_update", "locks_tick", "s_pp", "seq_advance",
        "seq_is_perc", "seq_song_six", "seq_step_q8", "seq_until_event", "settings_same", "ts_halves", "loop_len",
        "s_player", "six_q8"],
}
STANDARD = {}                               # (the standard build's besides)
if os.environ.get("LOOM_CARD") != "1":        # (build.sh --card)
    RAM_FAR = {u: v + STANDARD.get(u, []) for u, v in RAM_FAR.items()}
CARD_ONLY = {"cs_cost"}                    # (the SD build's: the standard one has none)
LEVEL = {None: "-Oz", "seq/pattern.c": "-Os", "seq/seq.c": "-Os"}   # (fm1.toml unity_opt, os; the others -O2)

DEF = re.compile(r"^(define [^\n]*?@\"?([\w.]+)\"?\([^\n]*\{)\n(.*?)^\}", re.M | re.S)
CALL = re.compile(r"\bcall\b[^\n@(]*(?:\([^\n@()]*\)[^\n@(]*)?@\"?([\w.]+)\"?\(")


def clang():
    d = Path(os.environ.get("FM1B_OPEN_TC") or Path.home() / ".pi32v2-llvm" / "current" / "bin").expanduser()
    return d / "clang"


def names():
    """every function in RAM by RAM_FAR, whatever its unit"""
    return {n for v in RAM_FAR.values() for n in v}


def in_ram(header):
    return bool(re.search(r'section "\.(?:c1_text|app_ram|ram_text)', header))


def crossings(ir, level):
    """the calls left between RAM and flash once `ir` is optimised: {(caller, callee)}"""
    with tempfile.TemporaryDirectory() as d:
        src, out = Path(d) / "a.ll", Path(d) / "b.ll"
        src.write_text(ir)
        r = subprocess.run([str(clang()), "-target", "pi32v2", level, "-S", "-emit-llvm", str(src), "-o", str(out)],
                           capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"ram_far: clang: {r.stderr[:2000]}")
        text = out.read_text()
    fns = {m[2]: (in_ram(m[1]), m[3]) for m in DEF.finditer(text)}
    ram = names()
    far = set()
    for f, (here, body) in fns.items():
        for c in CALL.findall(body):
            if c.startswith("llvm."):
                continue
            there = fns[c][0] if c in fns else c in ram
            if here != there:
                far.add((f, c))
    return far


def rewrite(ir, pairs):
    """each call in `pairs` {(function, callee)} through a register"""
    want = {}
    for f, c in pairs:
        want.setdefault(f, set()).add(c)
    n = 0

    def body(m):
        nonlocal n
        if m[2] not in want:
            return m[0]
        lines = []
        for ln in m[3].split("\n"):
            c = CALL.search(ln)
            if c and c[1] in want[m[2]]:
                n += 1
                dbg = re.search(r", !dbg !\d+", ln)
                lines.append(f'  %far.{n} = call ptr asm "", "=r,0"(ptr @"{c[1]}") #{GROUP}{dbg[0] if dbg else ""}')
                ln = re.sub(r"@\"?" + re.escape(c[1]) + r"\"?\(", f"%far.{n}(", ln, count=1)
            lines.append(ln)
        return m[1] + "\n" + "\n".join(lines) + "}"
    return DEF.sub(body, ir)


GROUP = 9999                       # (the attribute group of the address: no memory, so it leaves a loop)


def place(ir, unit):
    """`ir` with the unit's RAM_FAR functions in RAM and the calls that cross made through a register"""
    mine = RAM_FAR.get(unit, ())
    ir = re.sub(r'( !dbg !\d+)( section "[^"]*") \{$', r"\2\1 {", ir, flags=re.M)   # (a build with -g: size_fns.py's order)
    groups = dict(re.findall(r"^attributes #(\d+) = \{ (.*) \}$", ir, re.M))
    top = max(map(int, groups), default=0) + 1
    made = {}

    def mark(m):
        head = m[1]
        if m[2] not in mine:
            return m[0]
        if in_ram(head):
            raise SystemExit(f"ram_far: {m[2]} is in RAM already")
        g = re.search(r" #(\d+)", head)[1]
        made.setdefault(g, top + len(made))
        head = head.replace(f" #{g}", f" #{made[g]}", 1)
        head = re.sub(r"((?: align \d+)?(?: !dbg !\d+)? \{)$", f' section "{SECTION}"' + r"\1", head)
        seen.add(m[2])
        return head + "\n" + m[3] + "}"
    seen = set()
    ir = DEF.sub(mark, ir)
    if set(mine) - seen - CARD_ONLY:
        raise SystemExit(f"ram_far: {unit} defines no {sorted(set(mine) - seen - CARD_ONLY)}")
    for g, new in made.items():       # (no outlining: the outlined piece would be in the flash)
        keep = [a for a in groups[g].split() if a not in ("alwaysinline", "inlinehint", "noinline", "nooutline")]
        ir += f"\nattributes #{new} = {{ noinline nooutline {' '.join(keep)} }}\n"
    ir += f"\nattributes #{GROUP} = {{ nounwind memory(none) }}\n"
    level = LEVEL.get(unit, "-O2")
    pairs = set()
    for _ in range(8):
        far = crossings(rewrite(ir, pairs) if pairs else ir, level)
        if not far:
            break
        bodies = {m[2]: m[3] for m in DEF.finditer(ir)}
        add = set()
        for f, c in far:              # the call may come from a helper inlined into f: those that make it, too
            todo, met = [f], {f}
            while todo:
                h = todo.pop()
                for x in CALL.findall(bodies.get(h, "")):
                    if x == c:
                        add.add((h, c))
                    elif x in bodies and x not in met:
                        met.add(x)
                        todo.append(x)
        if add <= pairs:
            raise SystemExit(f"ram_far: {unit}: calls still cross: {sorted(far)}")
        pairs |= add
    else:
        raise SystemExit(f"ram_far: {unit}: calls still cross after 8 passes: {sorted(far)}")
    if pairs or mine:
        print(f"ram: {unit or 'unity'}: {len(mine)} functions in RAM, {len(pairs)} calls through a register")
    return rewrite(ir, pairs) if pairs else ir
