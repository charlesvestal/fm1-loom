#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Does the assembly that tools/loops.py wrote still run the compiler's instructions in the compiler's order?

  tools/loops_check.py [WALKS]     after a build: every unit in app/build/o2 that has a .pass.s (exit 0: all the same)

Both texts of each changed function are walked from its top and from each label that a branch goes to, with the same
made-up outcomes of its branches and jump tables and the same made-up loop counts (1 to 100), and what runs is compared line
by line, with the value of a loop's count wherever an instruction names it. `rep rN` runs as an FM-1 was measured to run it:
n turns if n is 31 or less, else (n mod 32) + 1, and rN keeps the rest. Only `rep`, its end and the jump behind it are left
out of the comparison. Says how many of the changed loops the walks came through."""
import re
import sys
from functools import lru_cache
from pathlib import Path
from zlib import crc32

import loops

FUNC = re.compile(r'^"?([\w.$]+)"?:\s+; @')
LABEL = re.compile(r"^(\.L[\w.$]+):")
BRANCH = re.compile(r"^(?:(ifs?|iff) \((.*)\) )?goto (\.L[\w.$]+)$")
SAME = {"==": ("==", 0), "!=": ("==", 1), "<": ("<", 0), ">=": ("<", 1), ">": (">", 0), "<=": (">", 1)}   # (whole numbers)


def functions(path):
    fns, cur, text = {}, None, path.read_text(encoding="latin-1").split("\n")
    loops.exact(text)
    for ln in text:
        m = FUNC.match(ln)
        if m:
            cur = fns[m[1]] = {"ins": [], "at": {}}
        elif cur is not None and ln.startswith(".Lfunc_end"):
            cur = None
        elif cur is not None:
            m = LABEL.match(ln)
            s = ln.split(";")[0].strip()
            if m:
                cur["at"][m[1]] = len(cur["ins"])
            elif s and (s[0] != "." or s.startswith((".short", ".byte"))):
                cur["ins"].append(s)
    return fns


@lru_cache(None)
def touches(s, counts):
    """the counts that an instruction names; those it writes: (register, its value or the most it can be, is it that value)"""
    left = []
    for r in counts:
        m = re.match(rf"{r} = (?:r\d+ & )?(0x[0-9a-fA-F]+|\d+)\s*#?$", s)
        if m and int(m[1], 0):
            left.append((r, int(m[1], 0), "&" not in s))
        elif re.match(rf"(?:r\d+_)?{r}(?:_r\d+)? [-+*/&|^<>]*= ", s) or "} = " in s or s.startswith("call"):
            left.append((r, 0, False))
    return [r for r in counts if re.search(rf"(?<![a-z0-9]){r}(?!\d)", s)], left


def walk(f, start, counts, new, seed, seen, most=3000):
    """what runs from a label on ("": from the top): [(instruction, the counts it names)]"""
    ins, at, out, pc, tests, steps, rep, turns = f["ins"], f["at"], [], f["at"].get(start, 0), 0, 0, None, 0

    def made_up(*k):
        return crc32(repr((seed, k)).encode()) * 2654435761 % (1 << 32) / (1 << 32)

    def count(*k):                                 # (small ones as a rule)
        x = made_up(*k) * 4
        return 1 + int(x * 3 if x < 3 else (x - 3) * 100)
    val = {r: count(r) for r in counts}
    while pc < len(ins) and len(out) < most and steps < 9 * most:
        s, steps = ins[pc], steps + 1
        m = re.match(r"rep (r\d+) \{$", s)
        if m:
            n = val.get(m[1], 0)
            if rep or n < 1:
                raise SystemExit(f"loops_check: a rep in a rep, or of nothing: {s}")
            turns = n if n < 32 else n % 32 + 1
            val[m[1]] = n - turns
            rep, pc = (m[1], pc + 1), pc + 1
            seen.add(pc)
            continue
        if rep and s == "}":
            turns -= 1
            if turns:
                pc = rep[1]
                continue
            r, rep, pc = rep[0], None, pc + 1
            m = BRANCH.match(ins[pc])
            if m and m[2] == f"{r} != 0":          # (the jump round it)
                pc = at[m[3]] if val[r] else pc + 1
            continue
        m = BRANCH.match(s)
        if m:
            kind, test, to = m.groups()
            if test is None:
                go = True
            elif re.match(r"--r\d+ != 0$", test):
                val[test[2:].split()[0]] -= 1
                go = val[test[2:].split()[0]] != 0
            else:
                a, op, b = re.match(r"(.+) (u?[<>]=?|u?==|u?!=) (\S+)$", test).groups()
                op, turned = (op, 0) if kind == "iff" else SAME[op]
                tests += 1
                out.append((kind, a, op, b))
                go = (made_up("test", tests) < .5) != bool(turned)
            pc = at[to] if go else pc + 1
            continue
        if re.match(r"tb[bh] \[", s):               # a switch's jump table: one of its places
            to = pc + 1
            while to < len(ins) and re.match(r"\.(short|byte)\s+\(\.L", ins[to]):
                to += 1
            tests += 1
            k = int(made_up("table", tests) * (to - pc - 1))
            out.append((s, k))
            pc = at[re.match(r"\.\w+\s+\((\.L[\w.$]+)-", ins[pc + 1 + k])[1]]
            continue
        named, left = touches(s, counts)
        out.append((s, *((r, val[r]) for r in named)))
        for r, most_, exact in left:               # (what an instruction leaves in it, a call too, is made up)
            val[r] = most_ if exact else 1 + int(made_up(r, len(out)) * most_) if most_ else count(r, len(out))
        if re.match(r"rts\b|\{pc|pc = |goto r", s):
            break
        pc += 1
    return out


def check(old, new, walks):
    a, b, bad, changed, seen, all_ = functions(old), functions(new), 0, 0, 0, 0
    if a.keys() != b.keys():
        raise SystemExit("loops_check: not the same functions")
    for fn in a:
        if a[fn]["ins"] == b[fn]["ins"]:
            continue
        changed += 1
        counts = tuple(sorted({r for s in a[fn]["ins"] for r in re.findall(r"--(r\d+) != 0", s)}))
        came = set()
        t = b[fn]["ins"]
        starts = ["", *(k for k in a[fn]["at"] if any(BRANCH.match(s) and s.endswith(f" {k}") for s in t))]   # (not the top of a rep with no jump)
        for w in range(walks * len(starts)):
            k = starts[w % len(starts)]
            x, y = walk(a[fn], k, counts, False, w, set()), walk(b[fn], k, counts, True, w, came)
            n = min(len(x), len(y))
            if x[:n] != y[:n] or (len(x) != len(y) and n < 2990):
                i = next((i for i in range(n) if x[i] != y[i]), n)
                print(f"  {fn}: not the same at {i}: {x[i:i + 2]} {y[i:i + 2]}")
                bad += 1
                break
        all_ += sum(s.startswith("rep r") for s in t)
        seen += len(came)
    print(f"loops: {old.stem}: {changed} functions changed, {walks} walks from each place through {seen} of {all_} loops: "
          + ("all as the compiler has it" if not bad else f"{bad} NOT THE SAME"))
    return bad


if __name__ == "__main__":
    if len(sys.argv) > 2:
        sys.exit(bool(check(Path(sys.argv[1]), Path(sys.argv[2]), 30)))
    o2 = Path(__file__).resolve().parents[1] / "app/build/o2"
    found = [p for p in sorted(o2.glob("*.pass.s"))]
    if not found:
        raise SystemExit("loops_check: no .pass.s in app/build/o2: build first (./build.sh --release 0.1)")
    sys.exit(bool(sum(check(p.with_name(p.name.replace(".pass.s", ".s")), p, int(sys.argv[1]) if len(sys.argv) > 1 else 30) for p in found)))
