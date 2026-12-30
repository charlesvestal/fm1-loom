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
    head += """<script>
// the worklet's scripts as a plain function: run on the page itself when the browser takes no AudioWorklet here
function fm1WorkletCode(AudioWorkletProcessor, registerProcessor) {
%s
}
async function fm1Node(ac, name, opts) {
  const late = (p) => Promise.race([p, new Promise((_, no) => setTimeout(() => no(new Error("no answer")), 4000))]);
  if (ac.audioWorklet && !window.FM1_PLAIN)
    for (const url of [FM1_URL["worklet.js"], URL.createObjectURL(new Blob([FM1_FILES.find((f) => f[0] === "worklet.js")[1]], { type: "text/javascript" }))])
      try { await late(ac.audioWorklet.addModule(url)); return new AudioWorkletNode(ac, name, opts); }
      catch (e) { console.warn("worklet:", e && e.message); }
  let Made = null, here = null, frames = 0;
  Object.defineProperty(window, "currentTime", { configurable: true, get: () => frames / ac.sampleRate });
  Object.defineProperty(window, "sampleRate", { configurable: true, get: () => ac.sampleRate });
  fm1WorkletCode(class { constructor() { this.port = here; } }, (_, c) => { Made = c; });
  const ch = new MessageChannel(), node = ac.createScriptProcessor(1024, 0, 2);
  here = ch.port2;
  const proc = new Made(opts);
  node.onaudioprocess = (e) => {
    const l = e.outputBuffer.getChannelData(0), r = e.outputBuffer.getChannelData(1);
    for (let i = 0; i < l.length; i += 128) { proc.process([], [[l.subarray(i, i + 128), r.subarray(i, i + 128)]], {}); frames += 128; }
  };
  Object.defineProperty(node, "port", { value: ch.port1 });
  return node;
}
</script>
""" % joined.replace("</", "<\\/")
    page = (EMU / "index.html").read_text()
    for old, new in (('fetch("app.wasm")', "fm1Wasm()"), ('ac.audioWorklet.addModule("app_worklet.js")', 'Promise.resolve()'),
                     ('.then(() => ac.audioWorklet.addModule("worklet.js"))', ''),
                     ('new AudioWorkletNode(ac, "fm1",', 'await fm1Node(ac, "fm1",'),
                     ('function showAlert(t) { $("alert").textContent = t; }',
                      'function showAlert(t) { $("alert").textContent = t; let w = $("why"); if (!w) { w = document.createElement("p"); w.id = "why"; '
                      'w.style.cssText = "position:absolute;left:5%;right:5%;bottom:4%;margin:0;padding:.6rem;background:#fff;color:#a00;font-weight:600"; $("start").append(w); } w.textContent = t; w.hidden = !t; }'), ('import("./app.js")', 'import(FM1_URL["app.js"])'),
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
