// SPDX-License-Identifier: MPL-2.0
// From the standard build to the card build (app/web/card_migrate.js): a sample bank's user samples written to the card
// by bankToCard over fm1-base's card files, against the card build's simulator (--serve) on a card image: the WAVs
// (their samples the bank's, decoded; root and loop in smpl), the four tables (number j: user slot j's file), and a
// second run that finds tables already in use (the files written, the tables kept). Prints "slot J FRAMES ROOT" for
// tests/card/run.sh, which then checks in a scenario that the card build plays them.
//   node tests/card/migrate_test.mjs SIM CARD.img BANK.bin
import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { readFileSync, mkdirSync } from "node:fs";
import { resolve } from "node:path";

const [sim, img, bankPath] = process.argv.slice(2).map((a) => resolve(a));
mkdirSync("build/card", { recursive: true });       // (the simulator's own files go there, not in the repository)
const strip = (f) => readFileSync(new URL(f, import.meta.url), "utf-8").replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const files = strip("../../base/web/fm1files.js");
const code = strip("../../app/web/samples/loom_samples.js") + "\nconst { CardFiles } = (() => {\n" + files +
  "\nreturn { CardFiles };\n})();\n" + strip("../../app/web/card_migrate.js") +
  "\nreturn { CardFiles, bankToCard, userSlots, imaDecode, crc32 };";
const M = new Function(code)();

const p = spawn(sim, ["--serve"], { env: { ...process.env, FM1B_SD_IMAGE: img, LOOM_LOAD: "0" }, stdio: ["pipe", "pipe", "inherit"], cwd: "build/card" });
const lines = createInterface({ input: p.stdout });
const q = [];
let ok = null, wake = null;
lines.on("line", (l) => {
  if (l.startsWith("sx ")) q.push([...Buffer.from(l.slice(3).trim(), "hex")]);
  if (l.startsWith("ok ")) ok = true;
  if (wake) { const w = wake; wake = null; w(); }
});
const tick = () => new Promise((r) => { wake = r; });
const link = {
  send: (d) => p.stdin.write("sx " + Buffer.from(d).toString("hex").toUpperCase() + "\nrun 1\n"),
  async read(ms) {
    const end = Date.now() + ms;
    while (!q.length && Date.now() < end) await Promise.race([tick(), new Promise((r) => setTimeout(r, 20))]);
    return q.length ? q.shift() : null;
  },
};
p.stdin.write("run 1500\n");
while (!ok) await tick();

let fails = 0;
const check = (c, what) => { console.log((c ? "  ok " : "FAIL ") + what); fails += !c; };
const bank = new Uint8Array(readFileSync(bankPath));
const card = new M.CardFiles(link);
const items = M.userSlots(bank);
const r = await M.bankToCard(card, bank);
check(r.count === items.length && r.tables, `bankToCard: ${r.count} samples, tables written`);
const dir = await card.ls("/samples/LOOM-8 bank");
check(dir.length === items.length, `${dir.length} WAVs in /samples/LOOM-8 bank`);
const tab = await card.read("/FM1/FM-1_16/TAB/PROJ2");
for (let j = 0; j < items.length; j++) {
  const path = new TextDecoder().decode(tab.slice(j * 256, j * 256 + 240)).replace(/\0.*$/s, "");
  const wav = await card.read(path);
  const v = new DataView(wav.buffer);
  const pcm = M.imaDecode(items[j].adpcm, items[j].n);
  let same = v.getUint32(24, true) === items[j].rate && v.getUint32(36 + 8 + 12, true) === (items[j].root || 60);
  for (let i = 0; same && i < pcm.length; i++) same = v.getInt16(wav.length - 2 * pcm.length + 2 * i, true) === pcm[i];
  check(same, `slot ${j + 1}: ${path}, the bank's samples at ${items[j].rate} Hz, root ${items[j].root}`);
  console.log(`slot ${j + 1} ${items[j].n} ${items[j].root || 60}`);
}
const again = await M.bankToCard(card, bank);
check(again.count === items.length && !again.tables, "again: the tables in use are kept");
p.stdin.write("quit\n");
console.log("migrate: " + (fails ? `${fails} failed` : "ok"));
process.exit(fails ? 1 : 0);
