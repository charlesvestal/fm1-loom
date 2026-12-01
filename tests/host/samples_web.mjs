// SPDX-License-Identifier: MPL-2.0
// app/web/samples/loom_samples.js against tools/loom_samples.py (and sampleio.py): the samples page builds the bank
// the command line builds.
//   1. the same int16 samples -> the same bank image, byte for byte (layout, the update record's marks, header, CRC)
//   2. WAV files -> the same samples at a rate (numpy's path: within a rounding), the same loop points
//   3. loom_samples.py build (auto rate) -> the same rate chosen and the same layout (the header but its CRC)
//   4. a bank read back (keptOf) and built again -> the same image; with a sample removed, the rest kept as stored
//   node tests/host/samples_web.mjs [PYTHON]     (PYTHON: one with numpy for 2 and 3; without, they are skipped)
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import * as L from "../../app/web/samples/loom_samples.js";

const PY = process.argv[2] || process.env.PYTHON || "python3";
const dir = mkdtempSync(join(tmpdir(), "loom-samples-"));
let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const py = (code) => execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools")\n${code}`],
  { encoding: "utf8", maxBuffer: 1 << 28, stdio: ["ignore", "pipe", "pipe"] });
const hasNumpy = (() => { try { py("import numpy"); return true; } catch (_) { return false; } })();

let seed = 12345;
const rnd = () => { seed = (seed * 1103515245 + 12345) >>> 0; return (seed >>> 8) / 16777216 - 0.5; };

// 1. the same int16 samples -> the same image
{
  const specs = [];
  const lens = [30000, 5, 64, 65, 120000, 47000, 90000, 333, 22050, 41000, 70000];   // over the windows' seams
  lens.forEach((n, k) => {
    const s = new Int16Array(n);
    for (let i = 0; i < n; i++) s[i] = Math.round(20000 * Math.sin(i * (0.01 + k * 0.003)) + 4000 * rnd());
    specs.push({ name: `Test_${k}!`, s, root: 40 + k, loop: k % 3 ? [k * 10, Math.max(1, n - k)] : null, bars: k % 5,
      rate: [11025, 16000, 22050, 32000][k % 4] });
  });
  const f = join(dir, "spec.json");
  writeFileSync(f, JSON.stringify(specs.map((p) => ({ ...p, s: Array.from(p.s) }))));
  let pyImg = null, jsImg = null, pyErr = "", jsErr = "";
  try {
    pyImg = Buffer.from(py(`import json, sampleio as sio
sp = json.load(open("${f}"))
img = sio.user_bank([(p["name"], p["s"], p["root"], tuple(p["loop"]) if p["loop"] else None, p["bars"], p["rate"]) for p in sp])
sys.stdout.write(img.hex())`), "hex");
  } catch (e) { pyErr = String(e.stderr || e).split("\n").filter(Boolean).pop(); }
  try { jsImg = Buffer.from(L.userBank(specs)); } catch (e) { jsErr = e.message; }
  if (pyErr || jsErr)
    check(`too long in both, the same way (${pyErr} / ${jsErr})`, pyErr.includes("too long") && jsErr.includes("too long"));
  else check(`the same samples: the same image (${specs.length} samples, ${jsImg.length} B)`, Buffer.compare(pyImg, jsImg) === 0);
  // a smaller set that fits (into the second window): byte for byte
  const fit = specs.filter((_, k) => [0, 1, 2, 3, 5, 6, 7, 8, 9].includes(k));
  writeFileSync(f, JSON.stringify(fit.map((p) => ({ ...p, s: Array.from(p.s) }))));
  const a = Buffer.from(py(`import json, sampleio as sio
sp = json.load(open("${f}"))
img = sio.user_bank([(p["name"], p["s"], p["root"], tuple(p["loop"]) if p["loop"] else None, p["bars"], p["rate"]) for p in sp])
sys.stdout.write(img.hex())`), "hex");
  const b = Buffer.from(L.userBank(fit));
  check(`the same samples (fitting): the same image (${fit.length} samples, ${b.length} B)`, Buffer.compare(a, b) === 0);
  for (const nm of ["Kick_C2.wav", "pad F#3", "x", "!!", "a_very_long_name_indeed"])
    check(`names: ${nm}`, L.cleanName(nm) === py(`import sampleio as sio; print(sio.clean_name(${JSON.stringify(nm)}), end="")`) &&
      L.noteFromName(nm) === Number(py(`import sampleio as sio; print(sio.note_from_name(${JSON.stringify(nm)}), end="")`)));
}

function wav(path, rate, nch, bits, seconds, loop) {
  const n = Math.round(rate * seconds), bps = bits >> 3, data = Buffer.alloc(n * nch * bps);
  for (let i = 0; i < n; i++) {
    const v = 0.6 * Math.sin(i * 2 * Math.PI * 220 / rate) * Math.exp(-i / rate) + 0.05 * rnd() + 0.2 * Math.sin(i * 2 * Math.PI * 7000 / rate);
    for (let c = 0; c < nch; c++) {
      const s = Math.max(-1, Math.min(1, c ? v * 0.7 : v)), o = (i * nch + c) * bps;
      if (bits === 16) data.writeInt16LE(Math.round(s * 32767), o);
      else data.writeIntLE(Math.round(s * 8388607), o, 3);
    }
  }
  const h = Buffer.alloc(44);
  h.write("RIFF", 0); h.write("WAVE", 8); h.write("fmt ", 12);
  h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(nch, 22); h.writeUInt32LE(rate, 24);
  h.writeUInt32LE(rate * nch * bps, 28); h.writeUInt16LE(nch * bps, 32); h.writeUInt16LE(bits, 34);
  h.write("data", 36); h.writeUInt32LE(data.length, 40);
  let smpl = Buffer.alloc(0);
  if (loop) {
    smpl = Buffer.alloc(8 + 60);
    smpl.write("smpl", 0); smpl.writeUInt32LE(60, 4); smpl.writeUInt32LE(1, 8 + 28);
    smpl.writeUInt32LE(loop[0], 8 + 44); smpl.writeUInt32LE(loop[1], 8 + 48);
  }
  const all = Buffer.concat([h, data, smpl]);
  all.writeUInt32LE(all.length - 8, 4);
  writeFileSync(path, all);
}

const files = [
  [join(dir, "pad_C3.wav"), 44100, 2, 16, 1.5, [4410, 40000]],
  [join(dir, "brk.wav"), 48000, 1, 24, 2.0, null],
  [join(dir, "hit.wav"), 22050, 1, 16, 0.4, null],
];
for (const f of files) wav(...f);

// 2. WAV -> samples at a rate
if (hasNumpy) {
  for (const [path, , , , , loop] of files)
    for (const rate of [32000, 22050, 11025]) {
      const { rate: sr, x, loop: lp } = L.readWav(readFileSync(path));
      const js = L.atRate(x, sr, lp, rate);
      const out = JSON.parse(py(`import json, loom_samples as ls
p = ls.parse("${path}")
t = ls.at_rate(p, ${rate})
print(json.dumps({"s": t[1], "loop": t[3]}))`));
      let diff = 0, worst = 0;
      for (let i = 0; i < Math.max(js.s.length, out.s.length); i++) {
        const d = Math.abs((js.s[i] ?? 99999) - (out.s[i] ?? -99999));
        if (d) diff++;
        if (d > worst) worst = d;
      }
      const sameLoop = JSON.stringify(js.loop) === JSON.stringify(out.loop) && (loop ? !!js.loop : !js.loop);
      check(`${path.split("/").pop()} at ${rate}: ${js.s.length} samples, ${diff} differ (at most ${worst}), loop ${JSON.stringify(js.loop)}`,
        js.s.length === out.s.length && worst <= 1 && diff <= js.s.length / 1000 && sameLoop);
    }
} else console.log(`  skip WAV comparisons (${PY} has no numpy: sampleio's other path)`);

// 3. the command line's bank: the same rate, the same layout
if (hasNumpy) {
  const specs = [`${files[0][0]}`, `beat=${files[1][0]}@1`, `${files[2][0]}:62%32k`];
  const out = join(dir, "py.bin");
  const log = py(`import loom_samples as ls
from pathlib import Path
Path("${out}").write_bytes(ls.build(${JSON.stringify(specs)}, None, factory=False))`);
  const pyImg = readFileSync(out);
  const items = specs.map((sp) => {
    let name = null, s = sp, rate = null, bars = 0, root = null;
    if (s.includes("=")) [name, s] = s.split("=");
    if (s.includes("%")) { const r = s.split("%"); s = r[0]; rate = { "32k": 32000 }[r[1]]; }
    if (/@\d+$/.test(s)) { bars = Number(s.split("@").pop()); s = s.replace(/@\d+$/, ""); }
    if (/:\d+$/.test(s)) { root = Number(s.split(":").pop()); s = s.replace(/:\d+$/, ""); }
    const { rate: sr, x, loop } = L.readWav(readFileSync(s));
    const stem = s.split("/").pop().replace(/\.wav$/, "");
    return { name: name || stem, x, sr, loop, root: root ?? (bars ? L.LOOP_ROOT : L.noteFromName(stem)), bars, rate };
  });
  const { img, chose } = L.build(items);
  const ph = Buffer.from(pyImg.subarray(0, L.BANK_HDR)), jh = Buffer.from(img.subarray(0, L.BANK_HDR));
  ph.fill(0, 12, 16); jh.fill(0, 12, 16);
  check(`loom_samples.py build: auto chose ${chose} Hz; the same header but the CRC (${img.length} B, ${log.trim().split("\n").pop()})`,
    img.length === pyImg.length && Buffer.compare(ph, jh) === 0);
}

// 3b. with the factory set (0.8): the page's (factory.bin's entries, kept as stored, after the samples) is the command
// line's (its default), byte for byte; and the factory set's entries are the image's own until 0.8 (gen_samples.py)
if (hasNumpy) {
  const fb = join(dir, "factory.bin"), out2 = join(dir, "py_f.bin");
  py(`import gen_samples, sampleio as sio
from pathlib import Path
Path("${fb}").write_bytes(sio.user_bank(gen_samples.factory_set()))`);
  const factory = L.factoryOf(new Uint8Array(readFileSync(fb)));
  check(`the factory set: ${factory.length} entries, all marked`, factory.length === L.NFENT && factory.every(L.isFactory));
  const specs = [`${files[0][0]}`, `beat=${files[1][0]}@1`];
  py(`import loom_samples as ls
from pathlib import Path
Path("${out2}").write_bytes(ls.build(${JSON.stringify(specs)}, None, quiet=True))`);
  const items = specs.map((sp) => {
    let name = null, s = sp, bars = 0;
    if (s.includes("=")) [name, s] = s.split("=");
    if (/@\d+$/.test(s)) { bars = Number(s.split("@").pop()); s = s.replace(/@\d+$/, ""); }
    const { rate: sr, x, loop } = L.readWav(readFileSync(s));
    const stem = s.split("/").pop().replace(/\.wav$/, "");
    return { name: name || stem, x, sr, loop, root: bars ? L.LOOP_ROOT : L.noteFromName(stem), bars, rate: null };
  });
  const missing = L.factoryMissing(items, factory);
  const { img } = L.build([...items, ...missing]);
  const pyImg = readFileSync(out2);
  const ph = Buffer.from(pyImg.subarray(0, L.BANK_HDR)), jh = Buffer.from(img.subarray(0, L.BANK_HDR));
  ph.fill(0, 12, 16); jh.fill(0, 12, 16);
  check(`with the factory set: the page's bank is the command line's (${img.length} B)`,
    missing.length === L.NFENT && img.length === pyImg.length && Buffer.compare(ph, jh) === 0);
  const h = L.parseHeader(img.subarray(0, L.BANK_HDR));
  check("the samples first (user 1, user 2), the factory set after them",
    h.count === 2 + L.NFENT && !(h.entries[0].flags & L.E_FACTORY) && !(h.entries[1].flags & L.E_FACTORY) &&
    h.entries.slice(2).every((e) => e.flags & L.E_FACTORY));
  check("a bank with the factory set needs none of it again", L.factoryMissing(L.keptOf(img), factory).length === 0);
}

// 4. read back and built again
{
  const items = files.map(([path]) => {
    const { rate: sr, x, loop } = L.readWav(readFileSync(path));
    return { name: path.split("/").pop(), x, sr, loop, root: 60, bars: 0, rate: null };
  });
  const { img } = L.build(items);
  const kept = L.keptOf(img);
  const again = L.build(kept).img;
  check(`a bank read back and built again: the same image (${kept.length} samples)`, Buffer.compare(Buffer.from(img), Buffer.from(again)) === 0);
  const fewer = L.build([kept[0], kept[2]]).img, h = L.parseHeader(fewer.subarray(0, L.BANK_HDR));
  const e = h.entries[1], k2 = kept[2];
  const same = Buffer.compare(Buffer.from(fewer.subarray(e.adpOff, e.adpOff + k2.adpcm.length)), Buffer.from(k2.adpcm)) === 0;
  check("one removed: the others kept as stored", h.count === 2 && e.n === k2.n && same && L.crc32(fewer.subarray(L.BANK_HDR)) === h.crc);
  // the frames: as loom_samples.frames sends them
  const fr = [...L.frames(img)].map(([c, a]) => [c, a]);
  writeFileSync(join(dir, "web.bin"), img);
  const pyFr = JSON.parse(py(`import json, loom_samples as ls
from pathlib import Path
img = Path("${join(dir, "web.bin")}").read_bytes()
print(json.dumps([[c, a] for c, a, _, _ in ls.frames(img)]))`));
  check(`the upload's frames: as loom_samples.py sends them (${fr.length})`, JSON.stringify(fr) === JSON.stringify(pyFr));
}
// findLink: the FM-1's ports as each system names them, found as fm1-base's web/fm1ports.js finds FM-1s: every port
// asked the screen reader's HELLO (F0 7D 53 52 01 01 F7), and only the one that answers as LOOM-8 sent LOOM-8's own
// SysEx (F0 7D 46 4C ..., PING 25). fw: what the port answers HELLO with (null: other gear, which answers nothing)
{
  const fm1 = (names, opts = {}) => {
    const sent = [];                                  // [port name, the SysEx's bytes 1..4]
    const ins = [], outs = [];
    for (const [inName, outName, fw = null, ping = true] of names) {
      const ears = new Set();
      const input = { name: inName, state: "connected", onmidimessage: null,
        open: async () => { if (opts.busy) throw new Error("busy"); },
        addEventListener: (t, f) => ears.add(f), removeEventListener: (t, f) => ears.delete(f) };
      const reply = (data) => setTimeout(() => {
        if (opts.busy) return;                         // (a port another app holds: nothing reaches the page)
        for (const f of ears) f({ data });
        if (input.onmidimessage) input.onmidimessage({ data });
      }, 1);
      const output = { name: outName, state: "connected", open: async () => {},
        send: (d) => {
          sent.push([outName, d.slice(1, 5).join(" ")]);
          if (!fw) return;
          if (d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x52 && d[4] === 1)
            reply([0xF0, 0x7D, 0x53, 0x52, 1, 1, ...[...`${fw}\0https://x/words/1.json`].map((c) => c.charCodeAt(0)), 0xF7]);
          if (ping && /^LOOM-8/.test(fw) && d[1] === 0x7D && d[2] === 0x46 && d[3] === 0x4C && d[4] === 25)
            reply([0xF0, 0x7D, 0x46, 0x4C, 25, 0, 0xF7]);
        } };
      ins.push(input); outs.push(output);
    }
    return { midi: { inputs: new Map(ins.map((p, i) => [i, p])), outputs: new Map(outs.map((p, i) => [i, p])) }, sent };
  };
  const L8 = "LOOM-8 0.14";
  // only the HELLO for gear that isn't LOOM-8: never LOOM-8's SysEx (7D 46 4C)
  const onlyHello = (sent, other) => sent.filter(([n]) => other.test(n)).every(([, h]) => h === "125 83 82 1");
  const cases = [
    ["macOS: an earlier firmware's name", [["IAC Driver Bus 1", "IAC Driver Bus 1"], ["X0X FM-1", "X0X FM-1", L8]], true],
    ["Windows: the ends named apart", [["LOOM-8 FM-1", "MIDIOUT2 (LOOM-8 FM-1)", L8], ["loopMIDI", "loopMIDI"]], true],
    ["Windows: numbered", [["LOOM-8 FM-1 0", "LOOM-8 FM-1 1", L8], ["Digital Piano", "Digital Piano"]], true],
    ["Windows: USB-MIDI", [["USB-MIDI", "USB-MIDI", L8]], true],
    ["a name no list knows (MIDI Device)", [["MIDI Device", "MIDI Device", L8], ["Digital Piano", "Digital Piano"]], true],
    ["Windows: a second one (2- Port 1)", [["Digital Piano", "Digital Piano"], ["2- Port 1", "2- Port 1", L8]], true],
    ["a dev build (LOOM-8 DEV)", [["Port 1", "Port 1", "LOOM-8 DEV"]], true],
    ["other gear only", [["Digital Piano", "Digital Piano"]], false],
    ["a Bluetooth port passed over", [["LOOM-8 Bluetooth", "LOOM-8 Bluetooth", L8]], false],
  ];
  for (const [what, names, found] of cases) {
    const { midi, sent } = fm1(names);
    const l = await L.findLink(midi, 50);
    check(`findLink: ${what}`, !!l === found && onlyHello(sent, /IAC|Piano|loopMIDI/) && !sent.some(([n]) => /Bluetooth/.test(n)));
    if (l) l.close();
  }
  const msg = async (names, opts, re, what) => {
    const { midi, sent } = fm1(names, opts);
    const r = await L.seekLink(midi, 50);
    const m = r.link ? "(found)" : L.notFound(r);
    check(`seekLink: ${what}: "${m}"`, !r.link && re.test(m) && onlyHello(sent, /MIDI Device|Piano/));
  };
  await msg([["MIDI Device", "MIDI Device", "X0X 1.2"], ["Digital Piano", "Digital Piano"]], {},
    /running X0X 1\.2, not LOOM-8\. Install LOOM-8 on the install page/, "another firmware refused");
  await msg([["LOOM-8 FM-1", "LOOM-8 FM-1", "LOOM-8 0.4", false]], {}, /LOOM-8 0\.4 didn't answer.*Update LOOM-8 on the install page/,
    "a LOOM-8 without PING");
  await msg([["FM-1", "FM-1"]], {}, /An FM-1 is connected, but LOOM-8 didn't answer.*update mode/, "an FM-1 not running LOOM-8 (update mode, stock)");
  await msg([["LOOM-8 FM-1", "LOOM-8 FM-1", L8]], { busy: true }, /An FM-1 is connected, but LOOM-8 didn't answer.*other apps/,
    "a port another app holds");
  await msg([["Digital Piano", "Digital Piano"]], {}, /^No FM-1 running LOOM-8 found/, "nothing");
}
{ // 5. a wavetable (E_WT: raw int8 frames) in a bank sampleio.py makes: read back (keptOf) and built again, byte for byte
  const out = join(dir, "wt.bin");
  py(`import sampleio as s, math
wt = bytes(((round(127 * (math.sin(2 * math.pi * i / 128) if f < 4 else (1 if i < 64 else -1))) & 255) for f in range(8) for i in range(128)))
img = s.user_bank([("tone", [int(3000 * math.sin(i / 9)) for i in range(4000)], 60, None), ("table", wt, 60, None, 0, s.RATE, s.E_WT)])
open(${JSON.stringify(out)}, "wb").write(img)`);
  const img = new Uint8Array(readFileSync(out));
  const kept = L.keptOf(img);
  const again = L.userBank(kept);
  check("a wavetable in a bank: read back as its frames, built again the same, byte for byte",
        kept.length === 2 && L.isWt(kept[1]) && kept[1].adpcm.length === 1024 && again.length === img.length &&
        again.every((b, i) => b === img[i]));
}
{ // 6. a sample's own slice points: the same bank as the command line's, kept, and the page's editing rules
  const mk = (n, f) => Int16Array.from({ length: n }, (_, i) => Math.round(15000 * Math.sin(i * f)));
  const cuts = [[0, 30000], [0, 8192, 24576, 32768, 49152], Array.from({ length: 32 }, (_, k) => k * 2048)];
  // 210000 at 22050 Hz runs across the two windows; the others, and one without points
  const specs = [[210000, 2], [30000, 1], [5000, 0]].map(([n, c], k) => ({ name: `cut ${k}`, s: mk(n, 0.02 + k * 0.01),
    root: 60, loop: null, bars: k, rate: [22050, 16000, 11025][k], cuts: cuts[c] }));
  specs.push({ name: "none", s: mk(3000, 0.05), root: 60, loop: null, bars: 0, rate: 11025 });
  const f = join(dir, "cuts.json");
  const viaPy = (list) => {
    writeFileSync(f, JSON.stringify(list.map((p) => ({ ...p, s: Array.from(p.s) }))));
    return Buffer.from(py(`import json, sampleio as sio
sp = json.load(open("${f}"))
sys.stdout.write(sio.user_bank([(p["name"], p["s"], p["root"], None, p["bars"], p["rate"], 0, p.get("cuts")) for p in sp]).hex())`), "hex");
  };
  const img = L.userBank(specs), kept = L.keptOf(img), win = (v) => (v < L.REGIONS[0][1] ? 0 : 1);
  check(`points: the same image as sampleio's (${img.length} B)`, Buffer.compare(viaPy(specs), Buffer.from(img)) === 0);
  check("points: entry byte 35 the count, the starts before the checkpoints (JS reads what Python wrote)",
    L.parseHeader(img.subarray(0, L.BANK_HDR)).entries.every((e, k) => e.ncut === (specs[k].cuts || []).length &&
      (!e.ncut || (win(e.ckOff) === win(e.ckOff - L.cutBytes(e.ncut)) && e.ckOff % 4 === 0))));
  check("points: read back as they were", specs.every((p, k) => JSON.stringify(kept[k].cuts) === JSON.stringify(p.cuts || null)));
  check("points: built again, the same image", Buffer.compare(Buffer.from(L.build(kept).img), Buffer.from(img)) === 0);
  const moved = { ...kept[1], cuts: [0, 20000] }, re = L.keptOf(L.build([moved]).img)[0];
  check("points changed on a kept sample: its audio byte for byte", Buffer.compare(Buffer.from(re.adpcm), Buffer.from(kept[1].adpcm)) === 0 &&
    Buffer.compare(Buffer.from(re.ckb), Buffer.from(kept[1].ckb)) === 0 && JSON.stringify(re.cuts) === "[0,20000]");
  check("points: kept when a sample is made smaller", JSON.stringify(L.atRateKept(kept[0], 11025).cuts) === JSON.stringify(cuts[2]));
  const tight = { ...kept[1], cuts: [0, Math.ceil(66 * 65536 / kept[1].n)] };
  check("a sample whose slices would get too short isn't made smaller", L.cutsValid(tight.cuts, tight.n) && !L.canShrink(tight, 11025) &&
    L.canShrink(tight, 16000) && L.canShrink({ ...tight, cuts: null }, 11025));
  let err = null;
  try { L.userBank([{ ...specs[3], name: "wrong", cuts: [0, 1] }]); } catch (e) { err = e; }
  check("bad points: refused, the sample named", err instanceof L.CutsError && err.message.includes("wrong"));
  for (const bad2 of [[0], [5, 30000], [0, 40000, 30000], [0, 30000, 30001], [0, 3000.5], [0, 65536], [0, NaN], Array.from({ length: 33 }, (_, k) => k * 1900)]) {
    err = null;
    try { L.userBank([{ ...specs[2], name: "wrong", cuts: bad2 }]); } catch (e) { err = e; }
    check(`bad points ${JSON.stringify(bad2).slice(0, 30)}: refused, the sample named`, err instanceof L.CutsError && /wrong/.test(err.message));
  }
  // a bank the firmware would leave the points out of (its cuts_ok): dropped when read, nothing thrown, the rest kept
  const ckAt = (k) => L.parseHeader(img.subarray(0, L.BANK_HDR)).entries[k].ckOff;
  const dv = (b) => new DataView(b.buffer);
  for (const [what, edit] of [["count 1", (b) => { b[L.ENT0 + L.ENT + 35] = 1; }], ["count 33", (b) => { b[L.ENT0 + L.ENT + 35] = 33; }],
    ["first not 0", (b) => { b[ckAt(1) - 12] = 7; }], ["too close", (b) => { dv(b).setUint16(ckAt(1) - 12 + 2, 1, true); }],
    ["out of order", (b) => { dv(b).setUint16(ckAt(1) - 12 + 4, 100, true); }],
    ["the other window", (b) => { dv(b).setUint32(L.ENT0 + L.ENT + 16, L.REGIONS[0][1], true); }]]) {
    const b = Uint8Array.from(img);
    edit(b);
    const kk = L.keptOf(b);
    check(`read with bad points (${what}): dropped, the others kept`, kk[1].cuts === null && JSON.stringify(kk[0].cuts) === JSON.stringify(cuts[2]) &&
      JSON.stringify(kk[2].cuts) === JSON.stringify(cuts[0]) && Buffer.compare(Buffer.from(kk[1].adpcm), Buffer.from(kept[1].adpcm)) === 0);
  }
  { // a version 2 bank's byte 35 and a wavetable's are ignored
    const v2 = Uint8Array.from(img);
    new DataView(v2.buffer).setUint16(4, 2, true);
    check("a version 2 bank's byte 35 is ignored", L.keptOf(v2).every((it) => it.cuts === null));
    const wtImg = L.userBank([{ ...specs[3] }, { name: "table", adpcm: new Uint8Array(256), n: 256, flags: L.E_WT, cuts: [0, 100] }]);
    check("a wavetable has no points (byte 35 is 0, and read, ignored)", wtImg[L.ENT0 + L.ENT + 35] === 0 && L.keptOf(wtImg)[1].cuts === null);
    wtImg[L.ENT0 + L.ENT + 35] = 5;
    check("a wavetable's byte 35 is ignored when read", L.keptOf(wtImg)[1].cuts === null);
  }
  // 32-bit floor of the firmware's smp_cut_at: (n >> 16) * f + (((n & 0xFFFF) * f) >> 16), against BigInt
  { let okAt = true;
    const ref = (fr, n) => Number((BigInt(fr) * BigInt(n)) / 65536n);
    const fw = (fr, n) => (((n >>> 16) * fr) + ((((n & 0xFFFF) * fr) >>> 16))) >>> 0;
    for (let i = 0; i < 20000 && okAt; i++) {
      const n = 1 + Math.floor((rnd() + 0.5) * 409600), fr = Math.floor((rnd() + 0.5) * 65536);
      if (L.cutAt(fr, n) !== ref(fr, n) || fw(fr, n) !== ref(fr, n)) { okAt = false; console.log("  at", fr, n, L.cutAt(fr, n), ref(fr, n)); }
    }
    for (const n of [1, 65535, 65536, 65537, 409600]) for (const fr of [0, 1, 65535]) okAt &&= L.cutAt(fr, n) === ref(fr, n);
    check("cutAt is the firmware's 32-bit floor: 20000 random fractions and lengths up to 409,600, and the corners", okAt);
  }
  // the resampler's length: what canShrink and makeRoom count with, the real one's, short samples too
  { let okLen = true;
    for (const [sr, to] of [[22050, 16000], [22050, 11025], [32000, 11025], [16000, 11025], [48000, 11025], [32000, 22050]])
      for (let n = 0; n < 700 && okLen; n += n < 300 ? 7 : 41)
        if (L.resample(new Float64Array(n).fill(1), sr, to).length !== L.resampledLength(n, sr, to)) { okLen = false; console.log("  len", n, sr, to); }
    const pyLen = py("import sampleio as s\nprint([s.resampled_length(n, a, b) for n in (0, 1, 2, 100, 150, 1000, 4999) for a, b in ((22050, 16000), (48000, 11025), (16000, 16000))])");
    if (!hasNumpy) console.log("  skip resampledLength against sampleio.py's (no numpy: its other path, checked by bank_test.py)");
    check(`resampledLength is resample()'s own length (short samples too)${hasNumpy ? ", and sampleio.py's" : ""}`,
      okLen && (!hasNumpy || pyLen.trim() === JSON.stringify([0, 1, 2, 100, 150, 1000, 4999].flatMap((n) => [[22050, 16000], [48000, 11025], [16000, 16000]].map(([a, b]) => L.resampledLength(n, a, b)))).replace(/,/g, ", ")));
  }
  // makeRoom: a sample whose slices would be too short at the new rate stays, never an error. The bank does not fit
  // beside a big sample of the factory set's (never made smaller), by less than the edge sample's saving
  { const zeros = (n, rate, o) => ({ name: "edge", n, root: 60, loop: null, bars: 0, rate, flags: 0, ckb: new Uint8Array(Math.ceil(n / 128) * 4),
      adpcm: new Uint8Array((n + 1) >> 1), cuts: null, ...o });
    const big = (n) => zeros(n, 22050, { name: "set", flags: L.E_FACTORY });
    const fitsList = (l) => { try { L.userBank(l); return true; } catch (e) { if (e instanceof L.TooLong) return false; throw e; } };
    let nBig = 0;
    for (let n = 380000; n > 300000; n -= 64) if (fitsList([zeros(5000, 22050, { cuts: [0, 20000] }), big(n)])) { nBig = n; break; }
    nBig += 600;                                   // (just too much for the edge at 22050, enough once it is 16000)
    let tried = 0, made = 0, held = 0, wrong = 0;
    for (let n0 = 5000; n0 < 5040; n0++) {
      const n1 = L.resampledLength(n0, 22050, 16000);
      for (let k = -3; k <= 3; k++) {
        const cu = [0, Math.floor(65536 * 64 / n1) + k];
        if (!L.cutsValid(cu, n0)) continue;
        tried++;
        let r = null;
        try { r = L.makeRoom([zeros(n0, 22050, { cuts: cu }), big(nBig)], []); } catch (e) { wrong++; console.log("  threw", n0, k, e.message); continue; }
        if (!r) { held++; continue; }
        const e = r.items[0];
        if (r.cap && e.rate < 22050) { made++; try { L.userBank(r.items); } catch (x) { wrong++; } if (!L.cutsValid(e.cuts, e.s.length)) wrong++; }
        else held++;
      }
    }
    check(`makeRoom at the length boundary (${tried} cases: ${made} made smaller, ${held} kept at their rate): no error, points valid`,
      tried > 100 && made > 10 && held > 10 && !wrong);
  }
  // the mark: "AT" at bytes 0xF06..0xF07 of a sector of the second window, on the second start of a sample's points
  { const markV = L.REGIONS[0][1] + 0x2000 + 0xF06, leadBytes = markV - 2 - L.BANK_HDR;
    let ln = leadBytes; while (L.sampleBytes(ln) !== leadBytes) ln++;
    const mspecs = [{ name: "lead", s: new Int16Array(ln), root: 60, loop: null, bars: 0, rate: 22050 },
      { name: "mark", s: mk(5000, 0.3), root: 60, loop: null, bars: 0, rate: 11025, cuts: [0, 0x5441] }];
    const t = L.userBank(mspecs), he = L.parseHeader(t.subarray(0, L.BANK_HDR)).entries;
    check("the mark in the starts: the sample's checkpoints are 4 bytes past where they would fall (markV - 2 + 4), no mark left",
      he[1].ckOff === markV - 2 + 4 + 4 && !(t[markV] === 0x41 && t[markV + 1] === 0x54) &&
      [0x1000, 0x2000, 0x3000].every((s) => !(t[L.REGIONS[0][1] + s + 0xF06] === 0x41 && t[L.REGIONS[0][1] + s + 0xF07] === 0x54)));
    check("... the same image as sampleio's", Buffer.compare(viaPy(mspecs), Buffer.from(t)) === 0);
    check("... read back and built again: the same image", Buffer.compare(Buffer.from(L.build(L.keptOf(t)).img), Buffer.from(t)) === 0);
  }
  // the editing rules
  const n = 11025, frozen = (a) => Object.freeze(a);
  let c = L.addCut(null, 32768, n);
  check("add: the first point makes two slices", JSON.stringify(c) === "[0,32768]");
  check("add: too close to another, or to the end, is refused", L.addCut(frozen(c), 32769, n) === null && L.addCut(frozen(c), 65535, n) === null);
  check("add: out of range, not whole or not a number: refused or rounded, and valid",
    [-5, 70000, 65536, 1e12, -Infinity, NaN, undefined, 0, 16384.4, 49152.6].every((x) => { const r = L.addCut(frozen(c), x, n); return r === null || L.cutsValid(r, n); }) &&
    JSON.stringify(L.addCut(frozen(c), 16384.4, n)) === "[0,16384,32768]" && L.addCut(null, -5, n) === null && JSON.stringify(L.addCut([], 5000, n)) === "[0,5000]");
  check("move: stops at its neighbours and never moves slice 1", L.cutsValid(L.moveCut(frozen(c), 1, -999, n), n) &&
    L.cutsValid(L.moveCut(c, 1, 99999, n), n) && JSON.stringify(L.moveCut(c, 0, 500, n)) === JSON.stringify(c));
  check("move: not a number, a place that is no slice, no points", JSON.stringify(L.moveCut(c, 1, NaN, n)) === JSON.stringify(c) &&
    L.moveCut(c, 1.5, 100, n) === c && L.moveCut(c, 7, 100, n) === c && L.moveCut(null, 1, 100, n) === null);
  check("move: a point as close as allowed stays where it is", [[2, 500, 1064], [2, 1064, 1064], [1, 1050, 1000]].every(([k, f, at]) =>
    L.moveCut(frozen([0, 1000, 1064]), k, f, 65536)[k] === at));
  { let wrong = null;                              // any length, points as close as they can be or not: never the other way
    for (let i = 0; i < 20000 && !wrong; i++) {
      const len = 200 + Math.floor((rnd() + 0.5) ** 3 * 400000), pts = [0];
      for (let j = 0; j < 12; j++) {               // (the next at the nearest place that is valid, half of the time)
        let f = Math.ceil((L.cutAt(pts.at(-1), len) + 64) * 65536 / len);
        if (rnd() > 0) f += Math.floor((rnd() + 0.5) * 6000);
        if (!L.cutsValid([...pts, f], len)) break;
        pts.push(f);
      }
      if (pts.length < 2) continue;
      const k = 1 + Math.floor((rnd() + 0.5) * (pts.length - 1)), was = pts[k];
      const f = rnd() > 0 ? was + Math.round(rnd() * 300) : Math.round((rnd() * 1.2 + 0.5) * 65536);
      const r = L.moveCut(frozen(pts), k, f, len);
      if (!L.cutsValid(r, len) || r.some((v, j) => j !== k && v !== pts[j]) || Math.abs(r[k] - f) > Math.abs(was - f) ||
          (f <= was ? r[k] > was || r[k] < f : r[k] < was || r[k] > f)) wrong = JSON.stringify({ len, pts, k, f, r });
    }
    check(`move: 20000 moves are valid, towards the place asked for and never past it${wrong ? ` (${wrong})` : ""}`, !wrong); }
  { let wrong = typeof L.cutRange === "function" ? null : "no cutRange";   // what it says is what moveCut does, to the last place
    if (!wrong && JSON.stringify(L.cutRange([0, 1000, 1064], 2, 65536)) !== "[1064,65471]") wrong = "at the least distance";
    if (!wrong && L.cutRange([0, 1000, 1064], 1, 65536)[1] !== 1000) wrong = "the next at the least distance";
    for (let i = 0; i < 5000 && !wrong; i++) {
      const len = 200 + Math.floor((rnd() + 0.5) ** 3 * 400000), pts = [0];
      for (let j = 0; j < 8; j++) {
        let f = Math.ceil((L.cutAt(pts.at(-1), len) + 64) * 65536 / len);
        if (rnd() > 0) f += Math.floor((rnd() + 0.5) * 6000);
        if (!L.cutsValid([...pts, f], len)) break;
        pts.push(f);
      }
      for (let k = 1; k < pts.length; k++) {
        const [lo, hi] = L.cutRange(frozen(pts), k, len);
        if (lo > pts[k] || hi < pts[k] || L.moveCut(pts, k, 0, len)[k] !== lo || L.moveCut(pts, k, 65536, len)[k] !== hi)
          wrong = JSON.stringify({ len, pts, k, lo, hi });
      }
    }
    check(`move: its limits (cutRange) are the places it reaches, a point as close as allowed too${wrong ? ` (${wrong})` : ""}`, !wrong); }
  check("remove: the last movable point leaves none", L.removeCut(frozen(c), 1) === null && JSON.stringify(L.removeCut(c, 0)) === JSON.stringify(c));
  check("even: 4, 8, 16, 32 are valid; a short sample has none", [4, 8, 16, 32].every((k) => L.evenCuts(k, n).length === k) &&
    L.evenCuts(32, 1000) === null);
  check("even points are the even slices' cuts: floor(k * n / count)", [4, 8, 16, 32].every((k) => L.evenCuts(k, 409600).every((fr, i) =>
    L.cutAt(fr, 409600) === Math.floor(i * 409600 / k))));
  check("add: never more than 32", L.addCut(frozen(L.evenCuts(32, 100000)), 1000, 100000) === null);
  for (let i = 0; i < 3000; i++) {                 // anything at all: always none, or valid, and the argument as it was
    const r = Math.floor((rnd() + 0.5) * 3), k = Math.floor((rnd() + 0.5) * (c ? c.length : 1)), at = Math.floor((rnd() + 0.5) * 65536);
    const before = JSON.stringify(c);
    if (r === 0) c = L.addCut(c && frozen(Array.from(c)), at, n) || c;
    else if (c) c = r === 1 ? L.moveCut(frozen(Array.from(c)), k, at, n) : L.removeCut(frozen(Array.from(c)), k);
    if (!L.cutsValid(c, n) || (c && c.length > 32)) { check(`edit ${i}: still valid (was ${before})`, false); break; }
  }
  check("3000 edits: always valid", L.cutsValid(c, n));
}
console.log(bad ? "SAMPLES WEB FAILED" : "samples web: as loom_samples.py");
process.exit(bad ? 1 : 0);
