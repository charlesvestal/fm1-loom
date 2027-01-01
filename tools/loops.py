#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The sound's short loops as `rep`, the CPU's own loop (app/fm1.toml asm_pass: base/tools/build.py runs it on a unit's assembly).

A loop's jump back to its top costs an FM-1 about 6 cycles a turn, and the bodies of the sound's short loops take 2 to 20.
`rep` runs its body with no jump. The compiler makes none with its count in a register; here they are made in its assembly,
so that the instructions, their order and the registers stay as they are:
    top:                                    top:
        r12 = [r1++=4]                          rep r3 {
        [r2++=4] = r12              ->          r12 = [r1++=4]
        if (--r3 != 0) goto top                 [r2++=4] = r12
                                                }
                                                if (r3 != 0) goto top
The compiler ends a loop that way only if its test is `!= 0`: to_zero() gives it to `for (; m > 0; m--)`, in the IR that
tools/size_fns.py passes on.
The jump behind a `rep` is for a count above 31: the CPU makes n turns of `rep rN` if n is 31 or less, else (n mod 32) + 1,
and leaves in rN what is left of the count (measured on an FM-1, 2026-12-31). So 64 is 1 turn, then 32, then 31, and rN ends
at 0 as with the branch. An interrupt waits for a `rep` to end: 32 turns at most. As many bytes as the branch if rN is r0 to
r7, 2 more if not; and 2 less with no jump at all, where the text shows a count of 31 or less (`r3 = 6`, `r3 = r8 & 3`).

Only a loop that counts rN down to 0, whose body is one straight run of 2 to 32 bytes (no branch, call, label or block) that
does not name rN. A `rep` inside an `if (...) {` block would run once even if the condition is false: the compiler has no
loop in one, and this stops if it finds one.

  tools/loops.py IN.s OUT.s UNIT IN.o    writes OUT.s if it changed a loop (without it the build takes the compiler's IN.o)
The way through the text must change nothing else: IN.s is assembled as it is too and compared with IN.o, and the build stops
if any instruction differs. (A variable called sp would be read as the stack pointer; the unity build has one.)
tools/loops_check.py compares what the two texts run. LOOPS=0: every loop as it was. LOOPS=list: prints what it did.
To find a loop by halves: LOOPS_ONLY=name,name (functions) or LOOPS_ONLY=0-15,20 (a unit's loops by the number LOOPS=list
gives them) or LOOPS_ONLY=dsp/synth.c:0-15 (the other units with none); LOOPS_ONLY=-name,name: all but those."""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

MOST = 31                           # a count that needs no jump
AS_IS = "lc_modes out_run spu_ticks".split()    # to_zero: a register too few in these, longer with it

FUNC = re.compile(r'^"?([\w.$]+)"?:\s+; @')
LABEL = re.compile(r"^(\.L[\w.$]+):")
BRANCH = re.compile(r"^\s+(?:(ifs?|iff) \((.*)\) )?goto (\.L[\w.$]+)\s*(?:;.*)?$")
GOTO = re.compile(r"\bgoto (\.L[\w.$]+)")
COUNT = re.compile(r"--(r\d+) != 0$")
CALL = re.compile(r"\b(?:call|rts|reti|rte|csync|idle|cli|sti|rep|tb[bh])\b|^[^\[]*\bpc\b|^\.(?!loc\b|L)|\bsp = |--sp|sp\+\+")
ENDS = re.compile(r"^(?:goto|rts|tb[bh])\b|^\{pc\b|^pc = ")


def code(ln):
    """the instruction of a line, or "" """
    s = ln.split(";")[0].strip()
    return "" if s.startswith(".loc") or LABEL.match(ln) else s


class Loop:
    """text[top] is its label's line, text[end] the branch back"""
    def __init__(self, fn, text, top, end):
        self.fn, self.top, self.end = fn, top, end
        self.at = [i for i in range(top + 1, end) if code(text[i])]
        self.body = [code(text[i]) for i in self.at]
        m = COUNT.match(BRANCH.match(text[end])[2] or "")
        self.count = m[1] if m else None
        self.fits = bool(m) and 0 < len(self.body) <= 16 and not any(
            GOTO.search(x) or CALL.search(x) or "{" in x or "}" in x or re.search(rf"(?<![a-z0-9]){m[1]}(?!\d)", x) for x in self.body) and \
            not any(LABEL.match(text[i]) and not text[i].startswith(".Ltmp") for i in range(top + 1, end))
        self.size = 0


def loops(text):
    """every loop that can be a rep, its bytes apart"""
    out, fn, at, block, inside = [], None, {}, 0, set()
    for i, ln in enumerate(text):
        m = FUNC.match(ln)
        if m:
            fn, at, block = m[1].removesuffix(".ram"), {}, 0
        block += code(ln).endswith("{") - code(ln).startswith("}")
        if block:
            inside.add(i)                          # (in an if block)
        m = LABEL.match(ln)
        if m:
            at[m[1]] = i
        m = BRANCH.match(ln)
        if m and m[3] in at:
            lp = Loop(fn, text, at[m[3]], i)
            if lp.fits and lp.top in inside:
                raise SystemExit(f"loops: {fn}: a loop in an if block")
            if lp.fits:
                out.append(lp)
    return out


def measure(text, found, cc):
    """each loop's body in bytes, from the assembler"""
    t = list(text)
    for k, lp in enumerate(found):
        t[lp.at[0]] = f".Lsize_a{k}:\n{t[lp.at[0]]}"
        t[lp.end] = f".Lsize_b{k}:\n{t[lp.end]}"
    t += ["\t.section\t.loop_sizes,\"\",@progbits"] + [f"\t.long\t.Lsize_b{k}-.Lsize_a{k}" for k in range(len(found))]
    with tempfile.TemporaryDirectory() as d:
        o, b = Path(d) / "a.o", Path(d) / "a.bin"
        assemble(t, o, cc)
        tool(Path(cc).with_name("llvm-objcopy"), "-O", "binary", "--only-section=.loop_sizes", "--set-section-flags",
             ".loop_sizes=alloc", o, b)
        raw = b.read_bytes()
    for k, lp in enumerate(found):
        lp.size = int.from_bytes(raw[4 * k:4 * k + 4], "little")


def short(text, lp):
    """does the text show a count of 1 to MOST?"""
    top = re.compile(re.escape(LABEL.match(text[lp.top])[1]) + r"(?![\w.$])")
    if sum(bool(top.search(ln.split(";")[0])) for ln in text) != 2:
        return False                               # (reached from elsewhere too)
    for i in range(lp.top - 1, 0, -1):
        s = code(text[i]).rstrip("# ")
        if LABEL.match(text[i]) and not text[i].startswith(".Ltmp") or FUNC.match(text[i]) or "}" in s or "{" in s or ENDS.match(s):
            return False
        if s and s[0] != "." and re.search(rf"(?<![a-z0-9]){lp.count}(?!\d)|^call|-r\d", s.split(" = ")[0] if " = " in s and "++" not in s else s):
            if BRANCH.match(text[i]) and "--" not in s:
                continue                           # (a way past the loop)
            m = re.match(rf"{lp.count} = (?:r\d+ & )?(0x[0-9a-fA-F]+|\d+)$", s)
            return bool(m) and 0 < int(m[1], 0) <= MOST
    return False


def exact(text):
    """`ifs (r3 > -1) {`: the assembler takes another form of the constant than the compiler does. The compiler's, in numbers"""
    i = 0
    while i < len(text):
        m = re.match(r"\s+ifs \((r\d+) (>|<=) -1\) \{$", text[i].split(";")[0].rstrip())
        if m:
            parts, k, n = [0, 0], i + 1, 0
            while True:
                s = code(text[k])
                if s == "} else {":
                    n = 1
                elif s == "}":
                    break
                elif s:
                    parts[n] += not code(text[k]).endswith("#")      # (a pair counts as one)
                if s.startswith("}"):
                    text[k] = ""
                k += 1
            text[k] = ""
            text[i] = f"\t.short\t{0xEE30 + (m[2] == '<=') * 0x80 + int(m[1][1:]):#x}, {(parts[0] - 1 << 14) + (parts[1] << 12) + 0xFFF:#x}"
        i += 1


def assemble(text, out, cc):
    s = Path(out).with_suffix(".tmp.s")
    s.write_text("\n".join(text) + "\n", encoding="latin-1")
    tool(cc, "-target", "pi32v2", "-mcpu=r3", "-c", s, "-o", out)
    s.unlink()


def tool(*c):
    r = subprocess.run([str(x) for x in c], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"loops: {Path(str(c[0])).name}: {r.stderr[:1000]}")
    return r.stdout


def same(a, b, cc):
    """stops if two objects do not hold the same instructions (a branch's distance may differ: the assembler takes a shorter
    form here and there; a table of them too)"""
    def functions(o):
        fns, cur = {}, None
        for ln in tool(Path(cc).with_name("llvm-objdump"), "-dr", "--no-show-raw-insn", o).split("\n"):
            m = re.match(r"[0-9a-f]+ <([^>]+)>:", ln)
            if m and not m[1].startswith(".L"):
                cur = fns.setdefault(m[1], [])
            m = re.match(r"\s+[0-9a-f]+:\s+(.*)$", ln)
            if m and cur is not None:
                t = re.sub(r"\b(goto|call) -?(?:0x)?[0-9a-f]+", r"\1", re.sub(r"\s*<[^>]*>", "", m[1]))
                t = re.sub(r"(R_\S+\s+\.L).*", r"\1", t)     # (a table's place)
                cur.append(re.sub(r"0x[0-9a-fA-F]+", lambda x: str(int(x[0], 16)), t))
        return fns
    x, y = functions(a), functions(b)
    for fn in x.keys() | y.keys():
        p, q = x.get(fn, []), y.get(fn, [])
        if p != q:
            n = min(len(p), len(q))
            i = next((i for i in range(n) if p[i] != q[i]), n)
            j = next((j for j in range(1, n + 1) if p[-j] != q[-j]), n)
            if not any(t.startswith("tb") for t in p[max(0, i - 40):i]) or len(p) - i - j > 200:
                raise SystemExit(f"loops: {fn}: the assembler makes other code of the compiler's text: {p[i:i + 1]} {q[i:i + 1]}")


def wanted(unit):
    """LOOPS_ONLY -> is a loop (its number in the unit, its function) to be a rep?"""
    only = os.environ.get("LOOPS_ONLY", "")
    if not only:
        return lambda k, fn: True
    out = only[0] == "-"
    where, _, what = only.lstrip("-").rpartition(":")
    names, ks = set(), set()
    for x in what.split(","):
        m = re.match(r"(\d+)(?:-(\d+))?$", x)
        if m:
            ks |= set(range(int(m[1]), int(m[2] or m[1]) + 1))
        else:
            names.add(x)
    return lambda k, fn: (where in ("", unit) and (k in ks or fn in names)) != out


def convert(text, unit, cc, show=False):
    """text: the unit's assembly, its lines -> how many loops became a rep, how many of them need no jump"""
    found = loops(text)
    if not found:
        return 0, 0
    measure(text, found, cc)
    n, plan, want = [0, 0], [], wanted(unit)
    for k, lp in enumerate(found):                 # (all of them looked at before any is changed)
        few = short(text, lp)
        if lp.size > 32 or not want(k, lp.fn):
            what = "as it was"
        else:
            what = "rep" if few else "rep and jump"
            n[0] += 1
            n[1] += few
            plan.append((lp, few))
        if show:
            print(f"  {k} {lp.fn}: {lp.size} B, {lp.count}: {what}")
    for lp, few in plan:
        text[lp.at[0]] = f"\trep {lp.count} {{\n{text[lp.at[0]]}"
        text[lp.end] = "\t}" + ("" if few else f"\n\tif ({lp.count} != 0) goto {LABEL.match(text[lp.top])[1]}")
    return tuple(n)


def to_zero(ir):
    """`for (; m > 0; m--)`: LLVM keeps the test `m > 1` at such a loop's end, and with it the branch and the subtraction. Here, in
    the IR before the optimiser (every variable still in memory), the loop's end gets a test of its own: `--m != 0`. The test at
    its start stays, so a turn begins with m at 1 or more, and that both say the same at the end needs no more than that m changes
    nowhere else in the loop: looked for in the loop's blocks, and m's address may not be taken.
    A count that is a number in the C goes through an empty asm: knowing it, LLVM would count a byte index up for all the loop's
    pointers instead, with more registers than there are. -> the IR, how many loops"""
    n = 0

    def function(f):
        nonlocal n
        if re.match(r"define [^\n]*?@([\w.]+)\(", f[0])[1] in AS_IS:
            return f[0]
        head, *rest = re.split(r"\n\n(?=\d+:)", f[0])
        blocks = {"0": head, **{b.split(":", 1)[0]: b for b in rest}}
        before = {k: [] for k in blocks}
        for k, b in blocks.items():
            for to in re.findall(r"label %(\d+)", b):
                before[to].append(k)
        for h, b in list(blocks.items()):
            t = re.match(r"\d+:[^\n]*\n  (%\d+) = load i32, ptr (%\d+), [^\n]*\n  (%\d+) = icmp sgt i32 \1, 0\n"
                         r"  br i1 \3, label %(\d+), label %(\d+)$", b)
            back = [k for k in before[h] if int(k) > int(h) and re.search(rf"\n  br label %{h}(?:, !llvm\.loop ![0-9]+)?$", blocks[k])]
            if not t or len(back) != 1:
                continue
            m, (last,), inside = t[2], back, {h}
            more = [last]
            while more:                            # (what comes to its end without its start)
                k = more.pop()
                if k not in inside:
                    inside.add(k)
                    more += before[k]
            step = re.search(rf"\n  (%\d+) = load i32, ptr {m}, [^\n]*\n  (%\d+) = (?:add nsw i32 \1, -1|sub nsw i32 \1, 1)\n"
                             rf"  store i32 \2, ptr {m}, ", blocks[last])
            named = [a for a in re.findall(rf"^(.*[^\w%]){m}(?!\w)(?! = alloca i32,)", f[0], re.M)]
            if "0" in inside or not step or sum(len(re.findall(rf"^  store .*, ptr {m},|lifetime.*\(ptr {m}\)", blocks[k], re.M)) for k in inside) != 1 \
                    or not all(re.match(r"  %\d+ = load i32, ptr $|  store i32 [^,]+, ptr $|  call void @llvm\.lifetime\.\w+\.p0\(ptr $", a) for a in named) \
                    or any(re.match(r"[^\n]*\n  %\d+ = phi ", blocks[k]) for k in t.group(4, 5)):      # (that would need the new way in)
                continue
            n += 1
            start, numbers = [k for k in before[h] if k != last], re.findall(rf"\n  store i32 ([^,]+), ptr {m},", f[0])
            numbers = [x for x in numbers if not re.search(rf"\n  {x} = (?:add nsw i32 %\d+, -|sub nsw i32 %\d+, )\d", f[0])]
            if len(start) == 1 and all(x.isdigit() for x in numbers):
                b, i = blocks[start[0]], blocks[start[0]].rindex("\n")
                blocks[start[0]] = b[:i] + f"\n  %to_zero.a{n} = load i32, ptr {m}, align 4\n  %to_zero.b{n} = call i32 asm \"\", \"=r,0\"" \
                    f"(i32 %to_zero.a{n})\n  store i32 %to_zero.b{n}, ptr {m}, align 4" + b[i:]
                here = re.findall(rf"\n  store i32 ([^,]+), ptr {m},", b)
                if here and here[-1].isdigit() and int(here[-1]):   # (the last thing it gets there, a number above 0: the
                    # test at the start has nothing to say)
                    blocks[h] = re.sub(r"\n  br i1 %\d+, label %(\d+), label %\d+$", r"\n  br label %\1", blocks[h])
            blocks[last] = re.sub(r"\n  br label %\d+(|, !llvm\.loop ![0-9]+)$", rf"\n  %to_zero.{n} = icmp ne i32 {step[2]}, 0"
                                  rf"\n  br i1 %to_zero.{n}, label %{t[4]}, label %{t[5]}\1", blocks[last])
            before[t[4]].append(last)
            before[t[5]].append(last)
            before[h].remove(last)
        return "\n\n".join(blocks.values())
    return re.sub(r"^define [^\n]*\{\n.*?(?=\n\}$)", function, ir, flags=re.M | re.S), n


def main():
    src, dst, unit, obj = sys.argv[1:5]
    how = os.environ.get("LOOPS", "")
    if how == "0":
        return
    cc = os.environ.get("FM1B_OPEN_TC") or str(Path.home() / ".pi32v2-llvm" / "current" / "bin")
    cc = str(Path(cc).expanduser() / "clang")
    text = Path(src).read_text(encoding="latin-1").split("\n")
    exact(text)
    as_is = list(text)
    n, m = convert(text, unit, cc, how == "list")
    if n:
        o = Path(dst).with_suffix(".same.o")
        assemble(as_is, o, cc)
        same(obj, o, cc)
        o.unlink()
        Path(dst).write_text("\n".join(text), encoding="latin-1")
        print(f"loops: {unit}: {n} as rep, {m} of them with no jump")


if __name__ == "__main__":
    main()
