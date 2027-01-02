// SPDX-License-Identifier: MPL-2.0
// One project of a LOOM-8 SD backup restored to another slot (the backup page: fm1-base's PB.only), each of the three to
// each slot: it opens there as it was, and the slot is saved again after. Also in a file as older pages made it: the slot
// it came from still in its settings (app/lproj.c lp_in)
//   node tests/card/moved_test.mjs HOST CARD.img [PYTHON]
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [HOST, CARD] = process.argv.slice(2), PY = process.argv[4] || "python3", dir = mkdtempSync(join(tmpdir(), "loom-moved-"));
const py = (code) => execFileSync(PY, ["-c", `import sys; sys.path.insert(0, 'tools'); import make_pages; sys.stdout.write(${code})`],
  { encoding: "utf8", maxBuffer: 1 << 26 });
const proto = /\/\/ --- backup protocol: begin[^\n]*\n([\s\S]*?)\/\/ --- backup protocol: end/.exec(py("make_pages.backup_tools()['backup/index.html']"))[1];
const PB = new Function(`"use strict";\n${proto}\nreturn PB;`)();
const P = new Function(`${py("make_pages.both_extras()")}\nreturn EXTRAS;`)().pick("FM-1_16004300").parts;
const sim = (lines) => {
  writeFileSync(join(dir, "t.xy"), [`sd ${CARD}`, "cardin", ...lines].join("\n") + "\n");
  try { return execFileSync(HOST, [join(dir, "t.xy"), dir], { encoding: "utf8", stdio: ["ignore", "pipe", "ignore"] }); }
  catch (e) { return `FAIL ${e.stdout}`; }
};
let bad = 0;
sim([1, 2, 3].flatMap((n) => ["projnew", `bpm ${100 + n}`, "wait 20", `projsave ${n}`, "wait 300"]).concat("backup out:three.loom8"));
const three = Uint8Array.from(readFileSync(join(dir, "three.loom8")));
const old = { ...P, moved: undefined };
for (const [from, to, parts] of [1, 2, 3].flatMap((f) => [1, 2, 3].map((t) => [f, t, P])).concat([[2, 1, old], [3, 1, old]])) {
  writeFileSync(join(dir, "one.loom8"), PB.only(three, parts, from - 1, to - 1));
  const out = sim([`restore ${dir}/three.loom8`, "wait 300", `restore ${dir}/one.loom8`, "wait 300", `projload ${to}`, `expect tempo ${100 + from}`,
    "bpm 90", "wait 20", `projsave ${to}`, "wait 300", `projload ${to % 3 + 1}`, `expect tempo ${100 + to % 3 + 1}`, `projload ${to}`, "expect tempo 90"]);
  const ok = !/FAIL|not saved/.test(out);
  console.log(`  ${ok ? "ok  " : "FAIL"} project ${from} restored to slot ${to}${parts === old ? ", an older page's file" : ""}: opened, saved again`);
  if (!ok) { bad++; console.log(out.split("\n").filter((l) => /FAIL|not saved/.test(l)).map((l) => `         ${l}`).join("\n")); }
}
process.exit(bad ? 1 : 0);
