// SPDX-License-Identifier: MPL-2.0
// The page's SoundFont 2 reader (app/web/card_samples/sf2.js) on small SF2 files built here: ranges, root, tuning,
// level, release, loops, sample data, a left/right pair as one stereo region, preset order, a file that is not an SF2.
//   node tests/host/sf2_test.mjs
import { parseSf2 } from "../../app/web/card_samples/sf2.js";

// generator numbers (SoundFont 2.04 section 8.1.2)
const G = { pan: 17, release: 38, instrument: 41, keys: 43, vels: 44, atten: 48, coarse: 51, fine: 52, sample: 53,
  modes: 54, root: 58 };

// bytes of a RIFF chunk, padded to an even length
function chunk(id, body) {
  const n = body.length, out = new Uint8Array(8 + n + (n & 1));
  for (let i = 0; i < 4; i++) out[i] = id.charCodeAt(i);
  new DataView(out.buffer).setUint32(4, n, true);
  out.set(body, 8);
  return out;
}
const cat = (...a) => {
  const out = new Uint8Array(a.reduce((s, x) => s + x.length, 0));
  let o = 0;
  for (const x of a) { out.set(x, o); o += x.length; }
  return out;
};
const list = (type, ...subs) => chunk("LIST", cat(new TextEncoder().encode(type), ...subs));
const str = (s, n) => { const out = new Uint8Array(n); for (let i = 0; i < s.length && i < n - 1; i++) out[i] = s.charCodeAt(i); return out; };
// a record written field by field: [kind, value]; kinds u8, s8, u16, s16, u32, name20
function rec(fields) {
  const parts = fields.map(([k, x]) => {
    if (k === "name20") return str(x, 20);
    const n = { u8: 1, s8: 1, u16: 2, s16: 2, u32: 4 }[k], u = new Uint8Array(n), d = new DataView(u.buffer);
    if (k === "u8") d.setUint8(0, x); else if (k === "s8") d.setInt8(0, x);
    else if (k === "u16") d.setUint16(0, x, true); else if (k === "s16") d.setInt16(0, x, true);
    else d.setUint32(0, x, true);
    return u;
  });
  return cat(...parts);
}
const range = (lo, hi) => lo | (hi << 8);
const gen = (op, x) => rec([["u16", op], [op === G.keys || op === G.vels ? "u16" : "s16", x]]);

// an SF2 file: { name, data: Int16 sample points, samples: [{ name, start, end, ls, le, rate, pitch, corr, link,
// type }], insts: [{ name, zones: [[[op, x], ...], ...] }], presets: [{ name, program, bank, zones }] }
function sf2(f) {
  const smpl = new Uint8Array(new Int16Array(f.data).buffer);
  const shdr = cat(...f.samples.map((s) => rec([["name20", s.name], ["u32", s.start], ["u32", s.end], ["u32", s.ls],
    ["u32", s.le], ["u32", s.rate], ["u8", s.pitch], ["s8", s.corr], ["u16", s.link], ["u16", s.type]])),
  rec([["name20", "EOS"], ["u32", 0], ["u32", 0], ["u32", 0], ["u32", 0], ["u32", 0], ["u8", 0], ["s8", 0], ["u16", 0], ["u16", 0]]));
  // headers, bags and generators of one level; hdr(name, record, bagIndex) writes a header
  function level(recs, hdr, last) {
    const hs = [], bags = [], gens = [];
    let nb = 0, ng = 0;
    for (const r of recs) {
      hs.push(hdr(r, nb));
      for (const z of r.zones) {
        bags.push(rec([["u16", ng], ["u16", 0]]));
        for (const [op, x] of z) { gens.push(gen(op, x)); ng++; }
        nb++;
      }
    }
    hs.push(hdr(last, nb));
    bags.push(rec([["u16", ng], ["u16", 0]]));
    gens.push(rec([["u16", 0], ["u16", 0]]));
    return [cat(...hs), cat(...bags), cat(...gens)];
  }
  const [inst, ibag, igen] = level(f.insts, (r, nb) => rec([["name20", r.name], ["u16", nb]]), { name: "EOI" });
  const [phdr, pbag, pgen] = level(f.presets, (r, nb) => rec([["name20", r.name], ["u16", r.program || 0],
    ["u16", r.bank || 0], ["u16", nb], ["u32", 0], ["u32", 0], ["u32", 0]]), { name: "EOP" });
  const mod0 = new Uint8Array(10);
  const body = cat(new TextEncoder().encode("sfbk"),
    list("INFO", chunk("ifil", rec([["u16", 2], ["u16", 4]])), chunk("INAM", str(f.name, 16))),
    list("sdta", chunk("smpl", smpl)),
    list("pdta", chunk("phdr", phdr), chunk("pbag", pbag), chunk("pmod", mod0), chunk("pgen", pgen),
      chunk("inst", inst), chunk("ibag", ibag), chunk("imod", mod0), chunk("igen", igen), chunk("shdr", shdr)));
  return chunk("RIFF", body);
}

let bad = 0;
function check(name, fn) {
  const errs = [];
  const eq = (what, got, want) => {
    const same = typeof want === "number" ? Math.abs(got - want) < 1e-6 : JSON.stringify(got) === JSON.stringify(want);
    if (!same) errs.push(`${what}: ${JSON.stringify(got)}, want ${JSON.stringify(want)}`);
  };
  try { fn(eq); } catch (e) { errs.push(String(e && e.stack || e)); }
  console.log(errs.length ? `  FAIL ${name} (${errs.join("; ")})` : `  ok   ${name}`);
  bad += errs.length > 0;
}
const ramp = (n, from, step) => Array.from({ length: n }, (_, i) => from + i * step);
const NOLOOP = 0xFFFFFFFF;

check("one preset, global zone, two zones", (eq) => {
  // sample A at 0..100 (loop 20..80), sample B at 146..246 (46 points of padding between, as the spec asks)
  const data = [...ramp(100, -500, 7), ...new Array(46).fill(0), ...ramp(100, 300, -3), ...new Array(46).fill(0)];
  const f = sf2({ name: "Test Bank", data,
    samples: [{ name: "A", start: 0, end: 100, ls: 20, le: 80, rate: 32000, pitch: 57, corr: 5, link: 0, type: 1 },
      { name: "B", start: 146, end: 246, ls: 150, le: 200, rate: 22050, pitch: 64, corr: 0, link: 0, type: 1 }],
    insts: [{ name: "Inst", zones: [[[G.atten, 60], [G.release, -1200]],
      [[G.keys, range(0, 59)], [G.modes, 1], [G.sample, 0]],
      [[G.keys, range(60, 127)], [G.root, 72], [G.coarse, -1], [G.sample, 1]]] }],
    presets: [{ name: "Piano", zones: [[[G.vels, range(1, 100)], [G.fine, 10], [G.instrument, 0]]] }] });
  const sf = parseSf2(f);
  eq("name", sf.name, "Test Bank");
  eq("presets", sf.presets.length, 1);
  const [a, b] = sf.presets[0].regions;
  eq("preset name", sf.presets[0].name, "Piano");
  eq("regions", sf.presets[0].regions.length, 2);
  eq("A keys", [a.lokey, a.hikey, a.lovel, a.hivel], [0, 59, 1, 100]);
  eq("A root", a.root, 57);
  eq("A cents", a.cents, 15);
  eq("A volume", a.volume, -6);
  eq("A amp_r", a.amp_r, 0.5);
  eq("A amp_a", a.amp_a, -1);
  eq("A loop", [a.loop, a.ls, a.le, a.offset], [3, 20, 80, 0]);
  eq("B keys", [b.lokey, b.hikey, b.lovel, b.hivel], [60, 127, 1, 100]);
  eq("B root", b.root, 72);
  eq("B cents", b.cents, -90);
  eq("B volume", b.volume, -6);
  eq("B amp_r", b.amp_r, 0.5);
  eq("B loop", [b.loop, b.ls, b.le], [1, NOLOOP, NOLOOP]);
  eq("samples", sf.samples.length, 2);
  const sa = sf.samples[a.sample], sb = sf.samples[b.sample];
  eq("A sample", [sa.name, sa.rate, sa.ch, sa.root, sa.cents, sa.ls, sa.le], ["A", 32000, 1, 57, 5, 20, 80]);
  eq("A data", Array.from(sa.x), ramp(100, -500, 7));
  eq("B sample", [sb.name, sb.rate, sb.ch, sb.ls, sb.le], ["B", 22050, 1, 4, 54]);
  eq("B data", Array.from(sb.x), ramp(100, 300, -3));
  eq("filter", [a.fil, a.cutoff], [0, -1]);
});

check("a left/right pair is one stereo region", (eq) => {
  const data = [...ramp(60, 0, 10), ...new Array(46).fill(0), ...ramp(50, 1000, -10), ...new Array(46).fill(0)];
  const f = sf2({ name: "Stereo", data,
    samples: [{ name: "PadL", start: 0, end: 60, ls: 10, le: 40, rate: 44100, pitch: 60, corr: 0, link: 1, type: 4 },
      { name: "PadR", start: 106, end: 156, ls: 116, le: 146, rate: 44100, pitch: 60, corr: 0, link: 0, type: 2 }],
    insts: [{ name: "Pad", zones: [[[G.pan, -500], [G.modes, 1], [G.sample, 0]], [[G.pan, 500], [G.modes, 1], [G.sample, 1]]] }],
    presets: [{ name: "Pad", zones: [[[G.instrument, 0]]] }] });
  const sf = parseSf2(f);
  const rs = sf.presets[0].regions;
  eq("regions", rs.length, 1);
  eq("samples", sf.samples.length, 1);
  const r = rs[0], s = sf.samples[r.sample];
  eq("pan", r.pan, 0);
  eq("ranges", [r.lokey, r.hikey, r.lovel, r.hivel], [0, 127, 1, 127]);
  eq("sample", [s.ch, s.x.length, s.ls, s.le], [2, 100, 10, 40]);
  const want = [];
  for (let i = 0; i < 50; i++) want.push(i * 10, 1000 - i * 10);
  eq("data", Array.from(s.x), want);
});

check("presets in bank and program order", (eq) => {
  const f = sf2({ name: "", data: [...ramp(10, 0, 1), ...new Array(46).fill(0)],
    samples: [{ name: "S", start: 0, end: 10, ls: 0, le: 0, rate: 8000, pitch: 255, corr: 0, link: 0, type: 1 }],
    insts: [{ name: "I", zones: [[[G.sample, 0]]] }],
    presets: [{ name: "Second", program: 1, bank: 0, zones: [[[G.instrument, 0]]] },
      { name: "First", program: 0, bank: 0, zones: [[[G.instrument, 0]]] }] });
  const sf = parseSf2(f);
  eq("order", sf.presets.map((p) => [p.name, p.bank, p.program]), [["First", 0, 0], ["Second", 0, 1]]);
  eq("shared sample", sf.samples.length, 1);
  eq("root 255 is 60", sf.presets[0].regions[0].root, 60);
  eq("no loop", [sf.samples[0].ls, sf.samples[0].le], [NOLOOP, NOLOOP]);
});

check("not an SF2 throws", (eq) => {
  let threw = false;
  try { parseSf2(new TextEncoder().encode("RIFF\x04\x00\x00\x00WAVEfmt ")); } catch { threw = true; }
  eq("WAV throws", threw, true);
  threw = false;
  try { parseSf2(new Uint8Array(3)); } catch { threw = true; }
  eq("short throws", threw, true);
});

process.exit(bad ? 1 : 0);
