#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's factory presets: the recipes in tools/presets/*.py (tools/presets/lib.py says how one is written) into
the Huffman-coded delta tables app/dsp/synth.c includes, each value by its parameter's name (synth.h TP_*), so a
change of the layout cannot shift them. The presets go in the engines' order (synth.h EG_*: an engine's first is its
sound in a new project), each engine's in the order its files list them (FILES, then any other file, by name).
  tools/gen_presets.py OUT.h        (run by the build: app/fm1.toml gen; the host tests run it too)
  tools/gen_presets.py --json       the presets as JSON (the checks, the docs)
  tools/gen_presets.py --full OUT.h each preset's fields whole (the host test checks the table decodes to them)"""
import collections
import heapq
import json
import re
import runpy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "presets"))
import lib  # noqa: E402

FILES = ["knit", "rayon", "jacquard", "bellows", "cane", "voile", "sample", "slice", "acid", "tulle", "lace",
         "tartan", "grand"]


def load():
    names = [f for f in FILES if (HERE / "presets" / f"{f}.py").exists()]
    names += sorted(p.stem for p in (HERE / "presets").glob("*.py") if p.stem not in FILES and p.stem != "lib")
    for n in names:
        runpy.run_path(str(HERE / "presets" / f"{n}.py"), run_name="presets." + n)
    ps = sorted(lib.PRESETS, key=lambda p: lib.ENGINES.index(p["engine"]))   # (stable: the files' order within)
    seen = set()
    for p in ps:
        assert p["name"] not in seen, f"two presets named {p['name']}"
        seen.add(p["name"])
    return ps


def fields(p):
    """a preset's fields as C values, by name: par[0..TP_PLAYER) (TP_* less its prefix), then the pages past it"""
    lf, ch, fl = p["lfo"], p["fx1"], p["filter"]
    dest = lib.DESTS.index(lf[3]) if lf[0] in ("off", "wave", "drift") else lf[3]
    f = [("ENGINE", "EG_" + p["engine"].upper())]
    f += [(f"E{i + 1}", v) for i, v in enumerate(p["knobs"])]
    f += [("VMODE", "VM_" + p["mode"].upper()), ("PORTA", p["glide"]), ("BEND", p["bend"]), ("VOLUME", p["volume"])]
    f += list(zip(("A", "D", "S", "R"), p["amp"])) + list(zip(("FA", "FD", "FS", "FR"), p["fenv"]))
    f += [("CUT", fl[1]), ("RES", fl[2]), ("FENV", fl[3]), ("KTRK", fl[4]), ("FTYPE", "FT_" + fl[0].upper())]
    f += [("SEND1", p["sends"][0]), ("SEND2", p["sends"][1])]
    f += [("LTYPE", "LT_" + lf[0].upper()), ("LSPEED", lf[1]), ("LAMT", lf[2]), ("LDEST", dest), ("LX", lf[4]),
          ("LX2", lf[5])]
    f += [("CTYPE", "EF_" + ch[0].upper()), ("CAMT", ch[1]), ("CTONE", ch[2]), ("CMIX", ch[4])]
    f += [(f"X{i + 1}", v) for i, v in enumerate(p["x"])] + [("OCT", p["octave"] + 2)]
    o2, md, op = p["osc2"], p["mod"], p["ops"]
    f += [("O2FINE", o2[2]), ("O2WAVE", "O2W_" + (o2[0].upper()[:3] if o2[0] == "triangle" else o2[0].upper())),
          ("O2SHAPE", o2[1])]
    if p["engine"] == "tartan":                  # (tartan's Morph page in knit's Mod page's bytes)
        f += list(zip(("KSYNC", "KSWEEP", "KCROSS", "KSUB"), p["morph"]))
    elif p["engine"] != "tulle":                 # (tulle's Grain page in knit's Mod page's bytes)
        f += [("KSYNC", int(md[0])), ("KSWEEP", md[1]), ("KCROSS", md[2]), ("KSUB", "KS_" + md[3].upper().replace(" ", "_"))]
    else:
        f += [("KSYNC", p["grain"][0]), ("KSWEEP", p["grain"][1]), ("KCROSS", 0), ("KSUB", 0)]
    f += [("ROPS", "RO_" + op[0].upper()), ("RRATIO", lib.RO_RATIOS.index(op[1])), ("RDEPTH", op[2]), ("RFB", op[3]),
          ("KANALOG", p["analog"])]
    ins = p["fx2"]
    f += [("ITYPE", "EF_" + ins[0].upper()), ("I1", ins[1]), ("I2", ins[2]), ("I3", ins[3]), ("HPF", p["lowcut"])]
    f += [("S1K3", ch[3])] + [(f"S1X{i + 1}", v) for i, v in enumerate(ch[5:])] + [("S2MIX", ins[4])]
    f += [(f"S2X{i + 1}", v) for i, v in enumerate(ins[5:])]
    f += [(f"ME{i}", v) for i, v in enumerate(p["menv"])]
    return {k: str(v) for k, v in f}


EXTRA = ["O2FINE", "O2WAVE", "O2SHAPE", "KSYNC", "KSWEEP", "KCROSS", "KSUB", "ROPS", "RRATIO", "RDEPTH", "RFB", "KANALOG",
         "ITYPE", "I1", "I2", "I3", "HPF", "S1K3", "S1X1", "S1X2", "S1X3", "S1X4", "S2MIX", "S2X1", "S2X2", "S2X3",
         "S2X4"] + [f"ME{i}" for i in range(14)]


def sound_order():
    """par[0..TP_PLAYER)'s names in synth.h's order (TP_ less its prefix), then EXTRA: the preset fields' order (synth.c
    PS_X)"""
    h = (HERE.parent / "app" / "dsp" / "synth.h").read_text()
    i = h.index("enum {\n    TP_ENGINE")
    names = re.findall(r"\bTP_([A-Z0-9]+)\b", h[i:h.index("TP_PLAYER", i)])
    return names + EXTRA


def parse_enums():
    """parse simple C enum constants from efx.h and synth.h; emitted _Static_asserts verify every symbol used"""
    env = {}
    for rel in ("app/dsp/efx.h", "app/dsp/synth.h"):
        text = (HERE.parent / rel).read_text()
        for m in re.finditer(r"\benum\s*\{([^}]*)\}", text, re.S):
            body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
            body = re.sub(r"//.*", "", body)
            val = 0
            for item in body.split(","):
                item = item.strip()
                if not item:
                    continue
                if "=" in item:
                    k, v = [x.strip() for x in item.split("=", 1)]
                    val = eval(v, {"__builtins__": {}}, env)
                else:
                    k = item
                env[k] = val
                val += 1
    return env


def huf_build(seq, max_len=14):
    """canonical Huffman table [max_len, count[1..max_len], syms...] and sym -> (code, nbits) map"""
    counts = collections.Counter(seq)
    if len(counts) == 1:
        s = next(iter(counts))
        return {s: (0, 1)}, [1, 1, s]
    heap = [(w, i, [s]) for i, (s, w) in enumerate(sorted(counts.items()))]
    heapq.heapify(heap)
    lens = {s: 0 for s in counts}
    nxt = len(heap)
    while len(heap) > 1:
        w1, _, s1 = heapq.heappop(heap)
        w2, _, s2 = heapq.heappop(heap)
        for s in s1 + s2:
            lens[s] += 1
        heapq.heappush(heap, (w1 + w2, nxt, s1 + s2))
        nxt += 1
    while max(lens.values()) > max_len:
        for s in lens:
            if lens[s] > max_len:
                lens[s] = max_len
        while sum(1 << (max_len - l) for l in lens.values()) > (1 << max_len):
            for s in sorted(lens, key=lambda x: (lens[x], counts[x], x)):
                if lens[s] < max_len:
                    lens[s] += 1
                    break
    ml = max(lens.values())
    by_len = sorted(lens.items(), key=lambda kv: (kv[1], kv[0]))
    cnt = [0] * (ml + 1)
    for _, l in by_len:
        cnt[l] += 1
    assert max(cnt) <= 255
    codes, code, prev_l = {}, 0, 0
    for s, l in by_len:
        code <<= (l - prev_l)
        codes[s] = (code, l)
        code += 1
        prev_l = l
    tab = [ml] + cnt[1:] + [s for s, _ in by_len]
    return codes, tab


def huf_decode_one(buf, pos, tab):
    syms = tab[1 + tab[0]:]
    code = first = idx = 0
    for ln in range(1, tab[0] + 1):
        c = tab[ln]
        bit = (buf[pos >> 3] >> (pos & 7)) & 1
        pos += 1
        code = (code << 1) | bit
        if code - first < c:
            return syms[idx + code - first], pos
        idx += c
        first = (first + c) << 1
    raise AssertionError("corrupt Huffman stream")


def fmt_arr(vals, per=24):
    return "\n".join("    " + ", ".join(map(str, vals[i:i + per])) + "," for i in range(0, len(vals), per))


def pack(ps, order):
    """encode base, per-engine templates and per-preset deltas as canonical Huffman (gap, value) streams"""
    env = parse_enums()
    used_syms = {"NENGINE": env["NENGINE"], "NRL": env["NRL"]}

    def eval_val(s):
        if s.lstrip("-").isdigit():
            v = int(s)
        else:
            v = env[s]
            used_syms[s] = v
        assert 0 <= v <= 255, f"preset value {s}={v} out of uint8_t range"
        return v

    nengine = env["NENGINE"]
    assert env["NRL"] <= 16
    rows = []
    engs = []
    roles = []
    for p in ps:
        f = fields(p)
        rows.append([eval_val(f[k]) for k in order])
        engs.append(eval_val("EG_" + p["engine"].upper()))
        roles.append(eval_val("RL_" + p["role"].upper()))

    # presets must be grouped in non-decreasing EG_* order
    assert engs == sorted(engs), "presets must be sorted in synth.h EG_* order"
    eng_n = [0] * nengine
    by_eng = collections.defaultdict(list)
    for e, r in zip(engs, rows):
        eng_n[e] += 1
        by_eng[e].append(r)

    tpl = {}
    for e, rs in by_eng.items():
        tpl[e] = [collections.Counter(r[i] for r in rs).most_common(1)[0][0] for i in range(len(order))]
    base = [collections.Counter(tpl[e][i] for e in tpl).most_common(1)[0][0] for i in range(len(order))]

    recs = [(base, [0] * len(order))]
    for e in range(nengine):
        if eng_n[e]:
            recs.append((tpl[e], base))
            for r in by_eng[e]:
                recs.append((r, tpl[e]))

    rec_pairs = []
    all_gaps, all_vals = [], []
    end_sym = len(order)
    for tgt, ref in recs:
        pairs = []
        prev = -1
        for i, (a, b) in enumerate(zip(tgt, ref)):
            if a != b:
                g = i - prev - 1
                pairs.append((g, a))
                all_gaps.append(g)
                all_vals.append(a)
                prev = i
        all_gaps.append(end_sym)
        rec_pairs.append(pairs)

    g_codes, g_tab = huf_build(all_gaps)
    v_codes, v_tab = huf_build(all_vals)

    bits = bytearray()
    bit_pos = 0

    def put(code, nbits):
        nonlocal bit_pos
        for shift in range(nbits - 1, -1, -1):
            if (bit_pos >> 3) >= len(bits):
                bits.append(0)
            if (code >> shift) & 1:
                bits[bit_pos >> 3] |= 1 << (bit_pos & 7)
            bit_pos += 1

    for pairs in rec_pairs:
        for g, v in pairs:
            put(*g_codes[g])
            put(*v_codes[v])
        put(*g_codes[end_sym])

    role_bytes = [roles[i] | ((roles[i + 1] if i + 1 < len(roles) else 0) << 4) for i in range(0, len(roles), 2)]

    # self-test: mirror synth.c preset_sound / preset_eng / preset_role / preset_first on every preset
    def dec_delta(pos, dst):
        i = -1
        while True:
            g, pos = huf_decode_one(bits, pos, g_tab)
            if g >= end_sym:
                return pos
            v, pos = huf_decode_one(bits, pos, v_tab)
            i += g + 1
            if dst is not None:
                dst[i] = v

    for k in range(len(ps)):
        rem, te, skip = k, 0, 0
        while te < nengine and rem >= eng_n[te]:
            if eng_n[te]:
                skip += 1 + eng_n[te]
            rem -= eng_n[te]
            te += 1
        assert te == engs[k]
        assert ((role_bytes[k >> 1] >> ((k & 1) << 2)) & 15) == roles[k]
        t = [0] * len(order)
        pos = dec_delta(0, t)
        for _ in range(skip):
            pos = dec_delta(pos, None)
        pos = dec_delta(pos, t)
        for _ in range(rem):
            pos = dec_delta(pos, None)
        pos = dec_delta(pos, t)
        assert t == rows[k], f"preset {k} ({ps[k]['name']}) round-trip mismatch"

    return eng_n, role_bytes, g_tab, v_tab, list(bits), used_syms


def main(argv):
    ps = load()
    if argv and argv[0] == "--json":
        print(json.dumps(ps, indent=1))
        return
    if argv and argv[0] == "--full":             # (the host test's check: every preset's fields whole, as decoded)
        order = sound_order()
        rows = [fields(p) for p in ps]
        Path(argv[1]).write_text("/* generated by tools/gen_presets.py --full: each preset's fields whole (tests) */\n"
                                 f"static const uint8_t PRESET_FULL[{len(ps)}][{len(order)}] = {{\n" +
                                 "\n".join("    {" + ", ".join(r[k] for k in order) + "}," for r in rows) + "\n};\n")
        return
    order = sound_order()
    eng_n, role_bytes, g_tab, v_tab, bits, used_syms = pack(ps, order)
    checks = " && ".join(f"{k} == {v}" for k, v in sorted(used_syms.items()))
    text = ("/* generated by tools/gen_presets.py from the recipes in tools/presets/: edit those, not this.\n"
            " * Canonical Huffman (gap, value) deltas: global base, then each engine's template and presets\n"
            " * (synth.c preset_sound, preset_eng, preset_role, preset_first) */\n"
            "_Static_assert(TP_OCT + 1 == NTP_SOUND, \"gen_presets.py: a preset names every sound parameter\");\n"
            f"_Static_assert(PS_N == {len(order)}, \"gen_presets.py: the preset fields as synth.c's\");\n"
            "_Static_assert(NRL <= 16, \"gen_presets.py: roles packed two per byte\");\n"
            f"_Static_assert({checks}, \"gen_presets.py: enum values drifted from synth.h/efx.h\");\n"
            f"#define NPRESETS_N {len(ps)}\n"
            f"static const uint8_t PRESET_ENG_N[NENGINE] = {{{', '.join(map(str, eng_n))}}};\n"
            f"static const uint8_t PRESET_ROLE[{len(role_bytes)}] = {{\n{fmt_arr(role_bytes)}\n}};\n"
            f"static const uint8_t PS_GAP_TAB[{len(g_tab)}] = {{\n{fmt_arr(g_tab)}\n}};\n"
            f"static const uint8_t PS_VAL_TAB[{len(v_tab)}] = {{\n{fmt_arr(v_tab)}\n}};\n"
            f"static const uint8_t PRESET_BITS[{len(bits)}] = {{\n{fmt_arr(bits)}\n}};\n"
            f"NAMES(PRESET_NAME, {len(ps)},\n" +
            ",\n".join("    " + ", ".join(f'"{p["name"]}"' for p in ps[i:i + 8]) for i in range(0, len(ps), 8)) + ");\n")
    out = Path(argv[0])
    if not out.exists() or out.read_text() != text:   # (unchanged: left alone, so nothing rebuilds for it)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text)


if __name__ == "__main__":
    main(sys.argv[1:])
