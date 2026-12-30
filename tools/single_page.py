#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The browser emulator (app/build/emu/, ./build.sh --web) as one HTML file that opens with a double click: the wasm and
every script inside it, handed to the page as blobs.

    tools/single_page.py OUT.html [NAME]
"""
import base64
import json
import re
import sys
from pathlib import Path

EMU = Path(__file__).resolve().parents[1] / "app" / "build" / "emu"
IMP = re.compile(r'^(import\s[^;]*?from\s+|import\s+)"(\./[^"]+)"', re.M)


def closure(name, order):
    """name and what it imports, the imported first"""
    if name in order:
        return
    for _, dep in IMP.findall((EMU / name).read_text()):
        closure(str((Path(name).parent / dep).as_posix()), order)
    order.append(name)


def main():
    out, title = Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else ""
    order = []
    closure("app.js", order)
    worklet = []                                  # (a worklet opened from a file: may not import: its scripts in one)
    for root in ("app_worklet.js", "worklet.js"):
        closure(root, worklet)
    joined = "\n".join("{\n" + IMP.sub("", (EMU / n).read_text()) + "\n}" for n in worklet)
    if re.search(r"^\s*(import|export)\s", joined, re.M):
        raise SystemExit("single_page: a worklet script imports or exports something: it can't be joined")
    files = [[n, (EMU / n).read_text(), {d: (Path(n).parent / d).as_posix() for _, d in IMP.findall((EMU / n).read_text())}] for n in order]
    files.append(["worklet.js", joined, {}])
    wasm = base64.b64encode((EMU / "app.wasm").read_bytes()).decode()
    head = """<script>
const FM1_FILES = %s, FM1_URL = {};
for (const [name, text, deps] of FM1_FILES) {
  let t = text;
  for (const [spec, file] of Object.entries(deps)) t = t.split(JSON.stringify(spec)).join(JSON.stringify(FM1_URL[file]));
  FM1_URL[name] = URL.createObjectURL(new Blob([t], { type: "text/javascript" }));
}
// (as data: a page opened from a file has no origin a worklet could load a blob from)
FM1_URL["worklet.js"] = "data:text/javascript;charset=utf-8," + encodeURIComponent(FM1_FILES.find((f) => f[0] === "worklet.js")[1]);
const FM1_WASM = "%s";
const fm1Wasm = async () => ({ ok: true, arrayBuffer: async () => Uint8Array.from(atob(FM1_WASM), (c) => c.charCodeAt(0)).buffer });
</script>
""" % (json.dumps(files).replace("</", "<\\/"), wasm)
    page = (EMU / "index.html").read_text()
    for old, new in (('fetch("app.wasm")', "fm1Wasm()"), ('ac.audioWorklet.addModule("app_worklet.js")', 'Promise.resolve()'),
                     ('addModule("worklet.js")', 'addModule(FM1_URL["worklet.js"])'), ('import("./app.js")', 'import(FM1_URL["app.js"])'),
                     ('import("./reader/words.js")', 'Promise.reject(new Error("no reader here"))')):
        if page.count(old) != 1:
            raise SystemExit(f"single_page: {old} is in the page {page.count(old)} times, not once")
        page = page.replace(old, new)
    if title:
        page = re.sub(r"<title>.*?</title>", lambda m: f"<title>{title}</title>", page, count=1)
    i = page.index("</head>")
    out.write_text(page[:i] + head + page[i:])
    print(out, out.stat().st_size, "B")


main()
