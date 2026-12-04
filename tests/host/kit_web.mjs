// SPDX-License-Identifier: MPL-2.0
// The samples page's kit maker (app/web/samples/kit.js) against LOOM-8 itself:
//   1. app/web/samples/kitdata.json is this build's (the simulator's "kitdata" writes it again: they must match)
//   2. a kit made as the page makes it (from Loom: black key 1 the 909 kick, 2 the factory piano, 3 user 2, named), sent as
//      the page sends it (KIT_PUT), loaded on a kit track from the KIT row: each key what was chosen, at its model's own
//      knobs, and the keys not chosen as Loom has them
//   node tests/host/kit_web.mjs HOST     (HOST: app/build/host/loom_host)
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { keyOf, setModel, setSample, setName, kitNameOf, userIndex, kitFrame } from "../../app/web/samples/kit.js";

const HOST = process.argv[2] || "app/build/host/loom_host";
const dir = mkdtempSync(join(tmpdir(), "loom-kit-"));
let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const host = (script) => {
  writeFileSync(join(dir, "s.xy"), script);
  try { return execFileSync(HOST, [join(dir, "s.xy"), join(dir, "out")], { encoding: "utf8" }); }
  catch (e) { return String(e.stdout || "") + String(e.stderr || ""); }
};

// 1.
host(`wait 100\nkitdata ${join(dir, "kitdata.json")}\n`);
const fresh = readFileSync(join(dir, "kitdata.json"), "utf8"), D = JSON.parse(fresh);
check("kitdata.json is this build's (else: loom_host with \"kitdata app/web/samples/kitdata.json\")",
  fresh === readFileSync("app/web/samples/kitdata.json", "utf8"));

// 2.
const M = (name) => D.models.findIndex((m) => m.name === name), S = (name) => D.samples.indexOf(name);
const loom = Uint8Array.from(D.kits[0].img);
const items = [{ name: "a" }, { name: "wt", wt: true }, { name: "b" }];        // user 1, a wavetable, user 2
const u2 = userIndex(D, items, items[2], (x) => !!x.wt);
check(`user 2 is the sample knob's ${D.nfact + 1} (the wavetable left out)`, u2 === D.nfact + 1);
let img = setName(D, loom, "Umami kit!");
img = setModel(D, img, 0, M("909 kick"));
img = setSample(D, img, 1, S("piano"));
img = setSample(D, img, 2, u2);
check("the name, at most 11 characters", kitNameOf(D, img) === "Umami kit!");
check("an untouched key keeps Loom's values", JSON.stringify(keyOf(D, img, 4)) === JSON.stringify(keyOf(D, loom, 4)));
writeFileSync(join(dir, "kit.syx"), Buffer.from(kitFrame(D, 0, img)));
const out = host(`wait 300
sysexfile ${join(dir, "kit.syx")}
expect trk 1
tap EDIT
tap SEL
row KIT
turn ALGO -8
tap SEL
wait 40
expect par1.d1.model ${M("909 kick")}
expect par1.d1.k1 ${D.models[M("909 kick")].def[0]}
expect par1.d1.k2 ${D.models[M("909 kick")].def[1]}
expect par1.d1.decay 127
expect par1.d2.model ${D.sample_model}
expect par1.d2.k1 ${S("piano")}
expect par1.d2.k2 64
expect par1.d3.model ${D.sample_model}
expect par1.d3.k1 ${u2}
expect par1.d5.model ${keyOf(D, loom, 4).model}
expect par1.d5.k1 ${keyOf(D, loom, 4).k[0]}
`);
check("KIT_PUT answered 0 (saved)", /sysex: 31 rc 0/.test(out));
const fails = out.split("\n").filter((l) => /FAIL/.test(l));
check(`loaded on T1 from the KIT row, each key as made${fails.length ? ": " + fails.join("; ") : ""}`,
  !fails.length && /ok par1\.d3\.k1/.test(out));
if (bad) { console.log(`kit_web: ${bad} failed`); process.exit(1); }
console.log("kit_web: all ok");
