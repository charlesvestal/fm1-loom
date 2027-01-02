// SPDX-License-Identifier: MPL-2.0
// One project of a backup (app/web/backup/parts.js, card_parts.js, fm1-base's PB.only), on the simulator's own files:
//   1. three projects told apart, the user samples one plays; 2. project 1 alone restored as project 3 by the firmware:
//   projects 1 and 2 and the presets as they were; 3. a one-project file: its sections, its samples against the FM-1's;
//   4. an older file (its presets' parts missing): a restore leaves the presets; 5. LOOM-8 SD: the slot's table moves along
//   node tests/host/backup_parts.mjs HOST THREE.bkp BANK.bin [PYTHON]
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { FakeFM1 } from "./fake_fm1.mjs";

const [HOST, THREE, BANK] = process.argv.slice(2), PY = process.argv[5] || "python3";
let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const strip = (src) => src.replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const page = execFileSync(PY, ["-c", "import sys; sys.path.insert(0, 'tools'); import make_pages; sys.stdout.write(make_pages.backup_tools()['backup/index.html'])"],
  { encoding: "utf8", maxBuffer: 1 << 26 });
const proto = /\/\/ --- backup protocol: begin[^\n]*\n([\s\S]*?)\/\/ --- backup protocol: end/.exec(page)[1];
const PB = new Function(`"use strict";\n${proto}\nreturn PB;`)();
const js = execFileSync(PY, ["-c", "import sys; sys.path.insert(0, 'tools'); import make_pages; sys.stdout.write(make_pages.both_extras())"],
  { encoding: "utf8", maxBuffer: 1 << 26 });
const EXTRAS = new Function(`${js}\nreturn EXTRAS;`)(), P = EXTRAS.pick("FM-1_10004300").parts, SD = EXTRAS.pick("FM-1_16004300").parts;
const L = new Function(strip(readFileSync("app/web/samples/loom_samples.js", "utf8")) + "\nreturn { BANK_HDR, BANK_SIZE, BANK_MAGIC, REGIONS, userBank, pack7, unpack7, crc32, parseHeader, keptOf };")();
const dir = mkdtempSync(join(tmpdir(), "loom-part-"));

const three = Uint8Array.from(readFileSync(THREE)), bank = Uint8Array.from(readFileSync(BANK));
const names = L.parseHeader(bank.subarray(0, L.BANK_HDR)).entries.map((e) => e.name);
const all = PB.partsOf(PB.parse(three).objs, P);
check(`1. three projects: ${all.map((x) => x.said).join("; ")}`, all.map((x) => x.said).join() === "91 BPM, 1 scene,122 BPM, 2 scenes,143 BPM, 2 scenes");

const one = PB.only(three, P, 0, 2), p = PB.parse(one);
check(`2. project 1 for slot 3: ${p.objs.length} parts, ${p.left} left out`, p.objs.length === 24 && p.left === 17 &&
      p.objs.slice(15, 22).every((o, i) => same(o.data, all[0].objs[i].data)));
writeFileSync(join(dir, "one.bkp"), one);
writeFileSync(join(dir, "three.bkp"), three);
const sim = (lines) => {
  writeFileSync(join(dir, "t.xy"), lines.join("\n") + "\n");
  try { return execFileSync(HOST, [join(dir, "t.xy"), dir], { encoding: "utf8", stdio: ["ignore", "pipe", "ignore"] }); }
  catch (e) { return `FAIL ${e.stdout}`; }
};
const fresh = ["wait 300", `restore ${dir}/three.bkp`, "wait 300", "expect slot 1 910 1", "expect slot 3 1430 2"];
let out = sim([...fresh, `restore ${dir}/one.bkp`, "wait 300", "expect slot 1 910 1", "expect slot 2 1220 2", "expect slot 3 910 1",
  "backup out:after.bkp"]);
check("   the firmware takes it: slot 3 is project 1, slots 1 and 2 as they were", !/FAIL/.test(out));
if (/FAIL/.test(out)) console.log(out);
const after = PB.parse(Uint8Array.from(readFileSync(join(dir, "after.bkp")))).objs, before = PB.parse(three).objs;
check("   ... the presets and kits byte for byte", [0, 22, 23].every((i) => same(after[i].data, before[i].data)));

const dev = new FakeFM1(L, bank), k0 = all[0].objs;
const s = await P.save(dev, 0, k0), own = JSON.parse(new TextDecoder().decode(s.sections[0].data));
check(`3. saved by itself: ${s.note}`, own.from === 1 && own.samples.length === 1 && own.samples[0][0] === 1 && s.note.includes(names[1]));
check("   ... its file still reads as a backup, the section after it", PB.split(PB.join(one, s.sections)).sections[0].tag === "LPRJ");
check("   restored where its sample is: nothing to say", (await P.restored(dev, 2, k0, s.sections)) === "");
const bare = await P.restored(new FakeFM1(L, null), 2, k0, s.sections);
check(`   ... where it isn't: ${bare}`, bare.includes(names[1]));
check("   from a whole backup, its bank's names used", (await P.restored(new FakeFM1(L, null), 2, k0, [{ tag: "LSMP", data: bank }])).includes(names[1]));

// 4. a file from before the user presets had parts of their own (version 1: 22 parts)
{
  const objs = PB.parse(three).objs.slice(0, 22), le = (v, n) => Array.from({ length: n }, (_, i) => (v >>> (8 * i)) & 0xFF);
  const b = [...PB.MAGIC, ...le(1, 2), ...le(22, 2), ...le(0, 4)];
  b.push(...le(PB.crc32(b), 4));
  for (const o of objs) b.push(...le(o.obj, 2), ...le(o.data.length, 2), ...le(PB.crc32(o.data), 4), ...o.data);
  const old = Uint8Array.from([...b, ...le(PB.crc32(b), 4)]), q = PB.parse(PB.only(old, P, 1, 0));
  check("4. an older file's project: the user presets left as they are, not erased", q.objs.length === 24 && q.objs[22].left && q.objs[23].left &&
        same(q.objs[1].data, objs[8].data));
}
// 5. LOOM-8 SD: the slot's table and instruments with it, put at the slot it goes to (a card in memory)
{
  const src = readFileSync("app/web/backup/parts.js", "utf8") + "\n" + readFileSync("app/web/backup/card_parts.js", "utf8");
  const card = new Map();
  class CardFiles { async stat(f) { return card.has(f) ? { size: card.get(f).length } : null; } async read(f) { return card.get(f); }
    async write(f, d) { card.set(f, Uint8Array.from(d)); } async mkdir() {} }
  const X = new Function("CardFiles", strip(readFileSync("app/web/samples/loom_samples.js", "utf8")) + '\nconst CARD_DIR = "/FM1/FM-1_16";\n' +
    src + "\nreturn PARTS;")(CardFiles);
  const rec = (n, paths) => { const o = new Uint8Array(n * paths.length); paths.forEach((f, i) => o.set(new TextEncoder().encode(f), i * n)); return o; };
  const tab = rec(256, ["", "/samples/a.wav", "/samples/gone.wav"]), inst = rec(232, ["/samples/keys/keys.sfz"]);
  card.set("/FM1/FM-1_16/TAB/PROJ1", tab); card.set("/FM1/FM-1_16/INST/PROJ1", inst);
  card.set("/FM1/FM-1_16/TAB/PROJ3", rec(256, ["/samples/other.wav"]));
  card.set("/samples/a.wav", new Uint8Array(1)); card.set("/samples/keys/keys.sfz", new Uint8Array(1));
  const sv = await X.save({}, 0, k0), said = await X.restored({}, 2, k0, sv.sections);
  check(`5. LOOM-8 SD: ${sv.note}`, /a\.wav, gone\.wav and keys\.sfz/.test(sv.note));
  check("   ... its tables at slot 3, slot 1's kept", same(card.get("/FM1/FM-1_16/TAB/PROJ3"), tab) && same(card.get("/FM1/FM-1_16/INST/PROJ3"), inst) &&
        same(card.get("/FM1/FM-1_16/TAB/PROJ1"), tab));
  check(`   ... ${said}`, /off and on/.test(said) && /gone\.wav/.test(said) && !/a\.wav/.test(said));
  const at = P.moved(Uint8Array.from(k0[0].data, (v, i) => i === 32 ? 0x23 : v), 0);
  check("   ... moved to another slot: not its old slot's any more, the count-in kept", at[32] === 3 && at.every((v, i) => i === 32 || v === k0[0].data[i]));
  const std = await P.restored(dev, 2, k0, sv.sections);
  check(`   ... its file on the standard build: ${std}`, /comes from LOOM-8 SD/.test(std) && !/same place/.test(std));
  check("   the page gives LOOM-8 SD its own", SD !== P && SD.save !== P.save && SD.n === 3);
}
console.log(bad ? `backup parts test FAILED (${bad})` : "backup parts test passed");
process.exit(bad ? 1 : 0);
