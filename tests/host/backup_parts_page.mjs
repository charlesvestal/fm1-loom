// SPDX-License-Identifier: MPL-2.0
// The backup page's one-project choices in Chrome (Playwright and axe-core from ../fm1-reader/tools/a11y), the FM-1 stood
// in for behind the page's PB: a file chosen, project 1 to slot 3, what is sent; one saved by itself, chosen again
//   node tests/host/backup_parts_page.mjs THREE.bkp BANK.bin OUTDIR [PYTHON]
import { execFileSync } from "node:child_process";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const [THREE, BANK, OUT] = process.argv.slice(2).map((p) => resolve(p)), PY = process.argv[5] || "python3";
const req = createRequire(resolve("../fm1-reader/tools/a11y/package.json"));
const { chromium } = req("playwright"), AXE = req.resolve("axe-core/axe.min.js");
let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
mkdirSync(OUT, { recursive: true });
writeFileSync(join(OUT, "index.html"), execFileSync(PY, ["-c", "import sys; sys.path.insert(0, 'tools'); import make_pages as m; sys.stdout.write(m.dress(m.backup_tools()['backup/index.html'], 'backup/'))"],
  { encoding: "utf8", maxBuffer: 1 << 26 }));
writeFileSync(join(OUT, "three.loom8"), readFileSync(THREE));
const b = await chromium.launch(), page = await (await b.newContext({ viewport: { width: 760, height: 1000 }, acceptDownloads: true })).newPage();
const errs = [];
page.on("pageerror", (e) => errs.push(e.message));
await page.goto(pathToFileURL(join(OUT, "index.html")).href);
await page.evaluate(({ three, bank }) => {
  access = {};                                   // (no Web MIDI here)
  const link = { close() {} }, B = (a) => Uint8Array.from(a);
  PB.find = async () => ({ link, id: "FM-1_10004300", name: "LOOM-8 FM-1" });
  PB.backup = async () => ({ image: B(three), flags: 0 });
  PB.restore = async (l, image) => { window.sent = Array.from(image); return 0; };
  const P = EXTRAS.parts, save = P.save;
  P.restored = async () => "";
  P.save = async (l, k, objs) => ({ sections: [{ tag: "LPRJ", data: new TextEncoder().encode('{"from":1,"samples":[]}') }], note: "Its samples aren't in the file. It plays sweep two." });
}, { three: [...readFileSync(THREE)], bank: [...readFileSync(BANK)].slice(0, 2048) });
const text = (id) => page.locator(id).innerText();

const open = async (name) => {                       // (the page reads it in its own time)
  await page.setInputFiles("#file", join(OUT, name));
  await page.waitForFunction((n) => document.querySelector("#fileInfo").textContent.includes(n), name);
};
await open("three.loom8");
check(`a whole backup: ${await page.locator("#partFrom option").allInnerTexts()}`, (await page.locator("#partFrom option").count()) === 4 && !(await page.locator("#partTo").isVisible()));
await page.selectOption("#partFrom", "0");
check("project 1 picked: its own slot offered first", (await page.locator("#partTo").inputValue()) === "0");
await page.selectOption("#partTo", "2");
await page.click("#restore");
const q = await text("#askText");
check(`asked: ${q}`, /Replace project 3 on LOOM-8 with project 1/.test(q) && /stay as they are/.test(q) && (await text("#askYes")) === "Replace project 3");
await page.screenshot({ path: join(OUT, "restore.png"), fullPage: true });
await page.click("#askYes");
await page.waitForFunction(() => /^Done/.test(document.querySelector("#status").textContent));
const sent = await page.evaluate(() => { const o = PB.parse(Uint8Array.from(window.sent)); return [o.objs.length, o.left, o.objs.findIndex((x) => !x.left)]; });
check(`sent: ${sent}; ${await text("#status")}`, sent.join() === "24,17,15");

await page.selectOption("#savePart", "0");
const [dl] = await Promise.all([page.waitForEvent("download"), page.click("#backup")]);
await dl.saveAs(join(OUT, "one.loom8"));
await page.waitForFunction(() => /It holds project 1/.test(document.querySelector("#status").textContent));
check(`saved: ${dl.suggestedFilename()}; ${await text("#status")}`, /^loom-8-project-1-\d{4}-\d\d-\d\d\.loom8$/.test(dl.suggestedFilename()));
await open("one.loom8");
check(`opened again: ${await text("#fileInfo")}`, (await page.locator("#partFrom option").count()) === 1 && (await page.locator("#partTo").isVisible()));
await page.setViewportSize({ width: 375, height: 800 });
check("375 px: nothing wider than the screen", await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
await page.addScriptTag({ path: AXE });
const v = await page.evaluate(async () => (await axe.run()).violations.map((x) => x.id));
check(`axe: ${v.length ? v : "no violations"}`, !v.length);
check(`no page errors ${errs}`, !errs.length);
await b.close();
process.exit(bad ? 1 : 0);
