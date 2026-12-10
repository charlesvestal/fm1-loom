// SPDX-License-Identifier: MPL-2.0
// An SF2's presets for the card build's multi engine, on the computer, through the card samples page's own code
// (app/web/card_samples: sf2.js, instrument.js, csp.js): each preset one flat .sfz in DST, their samples packed in
// DST/Samples, shared.
//   node tools/sf2_pack.mjs FILE.sf2 [--list] [--presets N,N..] [--melodic] [--mono] [--trim-start] [DST]
//   --list: its presets (N bank:program name, regions); --presets: those (by N); --melodic: all but the drum kits (bank
//   128); default: all
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { join, dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseSf2 } from "../app/web/card_samples/sf2.js";
import { flatInstrument } from "../app/web/card_samples/instrument.js";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const a = process.argv.slice(2), flag = (f) => { const i = a.indexOf(f); if (i < 0) return false; a.splice(i, 1); return true; };
const val = (f) => { const i = a.indexOf(f); if (i < 0) return null; const v = a[i + 1]; a.splice(i, 2); return v; };
const list = flag("--list"), mono = flag("--mono"), trim = flag("--trim-start"), melodic = flag("--melodic"), pick = val("--presets");
const [file, dst] = a;
if (!file || (!list && !dst)) { console.log(readFileSync(fileURLToPath(import.meta.url), "utf8").split("\n").slice(1, 7).join("\n")); process.exit(2); }
const src = readFileSync(join(ROOT, "base/lib/cards/cstream.c"), "utf8"), t = src.slice(src.indexOf("cs_dd4_lut[64][16] = {"));
const lut = t.slice(t.indexOf("{") + 1, t.indexOf("};")).replace(/\/\/[^\n]*/g, "").match(/-?\d+/g).map(Number);
const sf = parseSf2(new Uint8Array(readFileSync(file)));
const ps = sf.presets.map((p, i) => ({ ...p, i })).filter((p) => p.regions.length);
if (list) { for (const p of ps) console.log(`${p.i} ${p.bank}:${p.program} ${p.name} (${p.regions.length} regions)`); process.exit(0); }
const want = pick ? new Set(pick.split(",").map(Number)) : null;
const shared = { names: new Set(), done: new Map() }, names = new Set();
mkdirSync(join(dst, "Samples"), { recursive: true });
let bytes = 0;
for (const p of ps.filter((p) => (!want || want.has(p.i)) && !(melodic && p.bank === 128))) {
  const regions = p.regions.map((r) => ({ ...r, name: sf.samples[r.sample].name }));
  const out = await flatInstrument(p.name, regions, -1, async (r) => sf.samples[r.sample], { mono, trim, lut, shared });
  for (const f of out.files) { mkdirSync(dirname(join(dst, f.name)), { recursive: true }); writeFileSync(join(dst, f.name), f.data); bytes += f.data.length; }
  let nm = p.name.replace(/[\\/:*?"<>|]/g, "_").trim() || "preset", k = 2;
  while (names.has(nm.toLowerCase())) nm = p.name.trim() + " " + k++;
  names.add(nm.toLowerCase());
  writeFileSync(join(dst, nm + ".sfz"), out.sfz);
  console.log(`${nm}.sfz: ${out.regions} regions, ${out.files.length} new samples`);
}
console.log(`${(bytes / 1048576).toFixed(1)} MB of samples in ${dst}`);
