// SPDX-License-Identifier: MPL-2.0
// The card build's samples page (app/web/card_samples/index.html) in a headless Chrome, against the card build's
// simulator (--serve) on a blank card: its Web MIDI is a stand-in whose port carries the page's SysEx to the simulator
// and back (behind a loopback port listed first, as macOS's IAC Driver), so the page talks to LOOM-8's own card files (fm1-base device/files.c). Connect (/samples made), a WAV added
// as it is, a FLAC added as a 16-bit WAV, a folder made and opened, a file deleted, a folder picked whole; the simulator's sample knob lists
// the new files a second later without a restart (app/lcard.c lcard_fixed_tick); the layout at 375 px, axe.
// Silent and offline: no audio out, no real MIDI, no other hosts. Screenshots in build/card_samples_page/.
//   node tests/host/card_samples_page.mjs SIM [PYTHON]   (Playwright and axe-core: ../fm1-reader/tools/a11y; without: skipped)
import { execFileSync, spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { createInterface } from "node:readline";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");
const SIM = resolve(process.argv[2] || "app/build/host/loom-card_host");
const PY = process.argv[3] || process.env.PYTHON || "python3";
const A11Y = resolve(ROOT, "../fm1-reader/tools/a11y");
if (!existsSync(join(A11Y, "node_modules/playwright")) || !existsSync(join(A11Y, "node_modules/axe-core"))) {
  console.log("  skip card-samples-page (no Playwright and axe-core in ../fm1-reader/tools/a11y)");
  process.exit(0);
}
const need = createRequire(join(A11Y, "package.json"));
const { chromium } = need("playwright");
const AXE = readFileSync(need.resolve("axe-core/axe.min.js"), "utf8");

let bad = 0;
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const check = (what, ok, saw) => {
  console.log(`  ${ok ? "ok  " : "FAIL"} ${what}${ok || saw === undefined ? "" : ` (${JSON.stringify(saw)})`}`);
  if (!ok) bad++;
};

// ---- the page, as tools/make_pages.py makes it; a blank card; two sounds
const OUT = join(ROOT, "build/card_samples_page");
rmSync(OUT, { recursive: true, force: true });
mkdirSync(join(OUT, "samples/card"), { recursive: true });
execFileSync(PY, ["-c", `
import sys
from pathlib import Path
sys.path.insert(0, "tools")
import make_pages as m
page = Path("app/web/card_samples/index.html").read_text(encoding="utf-8")
lib = m.card_page_lib()
Path("build/card_samples_page/samples/card/index.html").write_text(m.dress(page.replace("/*LIB*/", lib), "samples/card/"), encoding="utf-8")
m.sampler_files(Path("build/card_samples_page"))
m.factory_files(Path("build/card_samples_page"))
# (three of its files, the smallest: the whole set takes minutes here)
import json
idx = Path("build/card_samples_page/firmware/factory/index.json")
idx.write_text(json.dumps(sorted(json.loads(idx.read_text(encoding="utf-8")), key=lambda f: f["size"])[:3]), encoding="utf-8")
`], { cwd: ROOT, stdio: ["ignore", "ignore", "inherit"] });
const IMG = join(OUT, "card.img");
writeFileSync(IMG, Buffer.alloc(0));
execFileSync("truncate", ["-s", "64m", IMG]);
execFileSync("mformat", ["-i", IMG, "-F", "-v", "BLANK", "::"]);
function wav(n, rate = 22050) {                      // a mono 16-bit WAV
  const w = Buffer.alloc(44 + 2 * n);
  w.write("RIFF", 0); w.writeUInt32LE(36 + 2 * n, 4); w.write("WAVEfmt ", 8); w.writeUInt32LE(16, 16);
  w.writeUInt16LE(1, 20); w.writeUInt16LE(1, 22); w.writeUInt32LE(rate, 24); w.writeUInt32LE(2 * rate, 28);
  w.writeUInt16LE(2, 32); w.writeUInt16LE(16, 34); w.write("data", 36); w.writeUInt32LE(2 * n, 40);
  for (let i = 0; i < n; i++) w.writeInt16LE(Math.round(12000 * Math.sin(i * 0.2) * (1 - i / n)), 44 + 2 * i);
  return w;
}
writeFileSync(join(OUT, "kick.wav"), wav(3000));
writeFileSync(join(OUT, "pad.wav"), wav(30000));      // (60 KB of 16-bit: long, packed on the way, pad.csp)
writeFileSync(join(OUT, "tone.wav"), wav(2000, 44100));
execFileSync("flac", ["-s", "-f", "-o", join(OUT, "tone.flac"), join(OUT, "tone.wav")]);
mkdirSync(join(OUT, "kit/hats"), { recursive: true });   // (a folder picked whole: its folder kept, other files left)
writeFileSync(join(OUT, "kit/snare.wav"), wav(1500));
writeFileSync(join(OUT, "kit/hats/hat.wav"), wav(800));
writeFileSync(join(OUT, "kit/notes.txt"), "not a sound");
writeFileSync(join(OUT, "kit/.DS_Store"), "x");
mkdirSync(join(OUT, "Keys/s"), { recursive: true });   // (an SFZ folder: two layers of one zone, mixed into one sample)
writeFileSync(join(OUT, "Keys/s/lo.wav"), wav(9000));
writeFileSync(join(OUT, "Keys/s/lo amp.wav"), wav(9000));
writeFileSync(join(OUT, "Keys/s/hi.wav"), wav(9000));
writeFileSync(join(OUT, "Keys/keys.sfz"), "<control> default_path=s/\n<group> volume=-3\n" +
  "<region> sample=lo.wav lokey=0 hikey=59 pitch_keycenter=57\n<group> volume=-6\n" +
  "<region> sample=lo amp.wav lokey=0 hikey=59 pitch_keycenter=57\n<group>\n<region> sample=hi.wav lokey=60 hikey=127\n");
const DEEP = "House Samples/Zero-G Deep House/single hits/track 87";   // (as dropped on the FM-1: four folders, long names)
mkdirSync(join(OUT, DEEP), { recursive: true });
for (let k = 1; k <= 3; k++) writeFileSync(join(OUT, DEEP, `Zero-G Deep House Kick ${k} long and low tail.wav`), wav(9000));

// ---- the simulator, as an FM-1 on USB
const sim = spawn(SIM, ["--serve"], { env: { ...process.env, FM1B_SD_IMAGE: IMG }, stdio: ["pipe", "pipe", "inherit"], cwd: OUT });
const lines = createInterface({ input: sim.stdout });
let page = null, said = [], waiting = null;
lines.on("line", (l) => {
  if (l.startsWith("sx ") && page) page.evaluate((h) => window.__rx(h), l.slice(3).trim()).catch(() => {});
  if (/^( {2}ok|FAIL) /.test(l)) said.push(l);
  if (l.startsWith("ok ") && waiting) { const w = waiting; waiting = null; w(); }
});
const run = (ms) => new Promise((r) => { waiting = r; sim.stdin.write(`run ${ms}\n`); });
async function expect(line) {                       // (the simulator's line for it: its values, whatever its verdict
  said = [];                                          // over --serve, which passes a check only its first value)
  sim.stdin.write(`expect ${line}\n`);
  await run(1);
  await run(1);
  return said.join(" ");
}
await run(2000);                                      // (the boot: the card's folders made)
let pump = true;
(async () => { while (pump) await run(5); })();      // (the device's time goes on while the page talks to it)

// ---- the page in Chrome, its Web MIDI the stand-in
const server = createServer((q, r) => {
  const p = q.url.split("?")[0].replace(/\/$/, "/index.html"), f = join(OUT, p);
  if (!f.startsWith(OUT) || !existsSync(f)) { r.writeHead(404); r.end(); return; }
  r.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
  r.end(readFileSync(f));
});
await new Promise((r) => server.listen(0, "127.0.0.1", r));
const base = `http://127.0.0.1:${server.address().port}/`;
const browser = await chromium.launch();
const trouble = [];
function stubs() {
  const input = { id: "in", name: "LOOM-8 card FM-1", state: "connected", onmidimessage: null, open: async () => {} };
  const output = { id: "out", name: "LOOM-8 card FM-1", state: "connected", open: async () => {},
    send: async (d) => { if (window.__slow) await new Promise((r) => setTimeout(r, window.__slow)); if (d.length <= 648) window.__sx(Array.from(d).map((b) => b.toString(16).padStart(2, "0")).join("")); else window.__big = (window.__big || 0) + 1; } };
  // (a SysEx over 648 bytes is lost, as felucca-bsp usb.c FELUCCA_SX_IN drops it on the FM-1: no answer)
  window.__rx = (hex) => { const d = new Uint8Array(hex.match(/../g).map((h) => parseInt(h, 16))); if (input.onmidimessage) input.onmidimessage({ data: d }); };
  // (first a loopback, as macOS's IAC Driver: what is sent to it comes back as it is)
  const loopIn = { id: "iac-in", name: "IAC Driver Bus 1", state: "connected", onmidimessage: null, open: async () => {} };
  const loopOut = { id: "iac-out", name: "IAC Driver Bus 1", state: "connected", open: async () => {},
    send: (d) => setTimeout(() => loopIn.onmidimessage && loopIn.onmidimessage({ data: new Uint8Array(d) }), 1) };
  // (no sound in a test: an AudioContext that only notes what it was asked to play)
  window.__played = [];
  window.AudioContext = class {
    createBuffer(ch, n, rate) { const d = Array.from({ length: ch }, () => new Float32Array(n)); return { getChannelData: (c) => d[c], n, rate, ch }; }
    createBufferSource() { return { connect() {}, start() { window.__played.push(this.buffer); }, stop() {}, set onended(_) {} }; }
    get destination() { return {}; }
  };
  navigator.requestMIDIAccess = async () => ({ inputs: new Map([["iac-in", loopIn], ["in", input]]),
                                               outputs: new Map([["iac-out", loopOut], ["out", output]]) });
}
const ctx = await browser.newContext({ viewport: { width: 1280, height: 900 } });
await ctx.exposeFunction("__sx", (hex) => { sim.stdin.write(`sx ${hex.toUpperCase()}\n`); });
await ctx.addInitScript(stubs);
await ctx.route(/.*/, (r) => {
  const u = r.request().url();
  if (u.startsWith(base)) return r.continue();
  if (u.startsWith("https://fonts.googleapis.com/")) return r.fulfill({ status: 200, contentType: "text/css", body: "" });
  trouble.push(`asked for ${u}`);
  return r.abort();
});
page = await ctx.newPage();
const dialogs = [], asked = [];                   // (a test's own answer to the next dialog; else OK, its text kept)
page.on("dialog", (d) => { asked.push(d.message()); const f = dialogs.shift(); return f ? f(d) : d.accept(); });
page.on("pageerror", (e) => trouble.push(String(e.stack || e)));
page.on("console", (m) => { if (m.type() === "error") trouble.push(m.text()); });
page.setDefaultTimeout(20000);
const status = () => page.locator("#status").textContent();
const idle = () => page.waitForFunction(() => !document.querySelector("#connect").disabled || document.querySelector("#connect").textContent === "Connected"
  && !document.querySelector("#mkdir").disabled);
await page.goto(`${base}samples/card/`);

await page.locator("#connect").click();
await page.waitForFunction(() => /^Connected/.test(document.querySelector("#status").textContent)).catch(async (e) => { console.log("status:", await status(), trouble); throw e; });
check("connect: /samples, empty", /\/samples holds 0 samples?/.test(await status()), await status());
await page.screenshot({ path: join(OUT, "connected.png") });

await page.locator("#pick").setInputFiles([join(OUT, "kick.wav"), join(OUT, "tone.flac")]);
await page.waitForFunction(() => /^Copied/.test(document.querySelector("#status").textContent));
check("two files copied", /Copied 2 of 2 files/.test(await status()), await status());
const names = await page.locator("#list .name").allTextContents();
check("listed: kick.wav and tone.wav (the FLAC as a WAV)", names.includes("kick.wav") && names.includes("tone.wav"), names);
await page.screenshot({ path: join(OUT, "added.png") });
// a slow copy: its speed and the time left, in sight wherever the page is scrolled to
await idle();
writeFileSync(join(OUT, "slow.wav"), wav(20000));
await page.locator("#drop").scrollIntoViewIfNeeded();
await page.evaluate(() => { window.__slow = 60; });
await page.locator("#pick").setInputFiles([join(OUT, "slow.wav")]);
await page.waitForFunction(() => /, [\d.]+ K?B a second, about \d+ (s|min) left/.test(document.querySelector("#copying").textContent));
check("one file's progress: its speed and the time left", /^Copying 1 of 1: slow/.test(await page.locator("#copying").textContent()), await page.locator("#copying").textContent());
check("... in sight by the drop area", await page.evaluate(() => { const r = document.querySelector("#going").getBoundingClientRect(); return r.top >= 0 && r.bottom <= innerHeight; }));
await page.screenshot({ path: join(OUT, "going.png") });
await page.evaluate(() => { window.__slow = 0; });
await page.waitForFunction(() => /^Copied \d+ of 1/.test(document.querySelector("#copying").textContent), null, { timeout: 60000 });
await idle();
await page.getByRole("button", { name: "Delete slow.wav" }).click();
await page.waitForFunction(() => ![...document.querySelectorAll("#list .name")].some((e) => e.textContent === "slow.wav"));
await idle();
pump = false;
await run(1500);                                      // (the writes rest a second: LOOM-8 looks at the card again)
check("the sample knob lists them without a restart", /cardlist: 2 files/.test(await expect("cardlist 2 2")), said);
check("the FLAC became tone.wav on the card", /cardfile 1: tone.wav/.test(await expect("cardfile 1 tone.wav")), said);
pump = true;
(async () => { while (pump) await run(5); })();

dialogs.push((d) => d.accept("drums"));
await idle();
await page.locator("#mkdir").click();
await page.waitForFunction(() => /\/samples\/drums holds 0 samples?/.test(document.querySelector("#status").textContent));
check("a new folder, opened", (await page.locator("#crumbs").textContent()).includes("drums"), await page.locator("#crumbs").textContent());
await page.getByRole("button", { name: "Up a folder" }).click();
await page.waitForFunction(() => /\/samples holds 2 samples?/.test(document.querySelector("#status").textContent));
dialogs.push((d) => d.accept());
await page.getByRole("button", { name: "Delete kick.wav" }).click();
await page.waitForFunction(() => /Deleted kick.wav/.test(document.querySelector("#status").textContent));
check("kick.wav deleted", !(await page.locator("#list .name").allTextContents()).includes("kick.wav"));
pump = false;
await run(1500);
check("the knob's list without it", /cardlist: 1 files/.test(await expect("cardlist 1 3")), said);
pump = true;
(async () => { while (pump) await run(5); })();
await page.locator("#pickdir").setInputFiles(join(OUT, "kit"));
await page.waitForFunction(() => /^Copied/.test(document.querySelector("#status").textContent));
check("a folder: its two sounds copied", /Copied 2 of 2 files/.test(await status()), await status());
await page.getByRole("button", { name: "kit/" }).click();
await page.waitForFunction(() => /\/samples\/kit holds 1 samples?/.test(document.querySelector("#status").textContent));
check("kit/ holds snare.wav and the folder hats/", same(await page.locator("#list .name").allTextContents(), ["Up a folder", "hats/", "snare.wav"]),
  await page.locator("#list .name").allTextContents());
pump = false;
await run(1500);
check("the knob lists the folder's files", /cardlist: 3 files/.test(await expect("cardlist 3 4")), said);
pump = true;
(async () => { while (pump) await run(5); })();
await page.getByRole("button", { name: "Up a folder" }).click();
await page.waitForFunction(() => /\/samples holds 1 samples?/.test(document.querySelector("#status").textContent));
await page.locator("#pickdir").setInputFiles(join(OUT, "House Samples"));
await page.waitForFunction(() => /^Copied \d+ of 3/.test(document.querySelector("#copying").textContent), null, { timeout: 90000 });
check("a deep folder with long names: all three copied", /Copied 3 of 3 files\. They/.test(await page.locator("#copying").textContent()),
  await page.locator("#copying").textContent());
check("no request too big for the FM-1", !(await page.evaluate(() => window.__big || 0)), await page.evaluate(() => window.__big));
await page.getByRole("button", { name: "House Samples/" }).click();
await page.waitForFunction(() => /House Samples holds 0 samples/.test(document.querySelector("#status").textContent));
check("a folder opened shows its own contents", same(await page.locator("#list .name").allTextContents(), ["Up a folder", "Zero-G Deep House/"]),
  await page.locator("#list .name").allTextContents());
pump = false;
await run(1500);
check("the knob lists them, four folders in", /cardlist: 6 files/.test(await expect("cardlist 6 5")), said);
pump = true;
(async () => { while (pump) await run(5); })();
await page.getByRole("button", { name: "Up a folder" }).click();
await page.waitForFunction(() => /\/samples holds 1 samples?/.test(document.querySelector("#status").textContent));
dialogs.push((d) => { check("the folder's delete asks with its count", /and the 3 files in it/.test(d.message()), d.message()); d.accept(); });
await page.getByRole("button", { name: "Delete House Samples" }).click();
await page.waitForFunction(() => /Deleted the folder House Samples/.test(document.querySelector("#copying").textContent), null, { timeout: 60000 });
check("a folder deleted with all it holds, said under the list", !(await page.locator("#list .name").allTextContents()).includes("House Samples/"),
  await page.locator("#list .name").allTextContents());
pump = false;
await run(1500);
check("the knob's list without them", /cardlist: 3 files/.test(await expect("cardlist 3 6")), said);

// a long file over USB: packed in the page (csp.js), on the card as pad.csp, on the knob, and the FM-1 reads it packed
pump = true;
(async () => { while (pump) await run(5); })();
await page.locator("#pick").setInputFiles([join(OUT, "pad.wav")]);
await page.waitForFunction(() => /^Copied \d+ of 1/.test(document.querySelector("#copying").textContent), null, { timeout: 60000 });
check("the copy said what it would do: 1 long, packed", asked.some((t) => /Copy 1 file into samples:\n  1 long sound, packed as .csp/.test(t)), asked.slice(-1));
check("a long file packed on the way: pad.csp", (await page.locator("#list .name").allTextContents()).includes("pad.csp"),
  await page.locator("#list .name").allTextContents());
pump = false;
await run(1500);
check("the knob lists the packed file", /cardlist: 4 files/.test(await expect("cardlist 4 7")), said);

// an SFZ folder through the page's instruments: flat on the card (keys.sfz, its two layers one sample), on the multi
// engine's list
pump = true;
(async () => { while (pump) await run(5); })();
await page.locator("#sfzpick").setInputFiles(join(OUT, "Keys"));
await page.waitForFunction(() => !document.querySelector("#inchoose").hidden);
check("the instrument offered: keys.sfz, 3 regions", /keys\.sfz\s*3 regions/.test(await page.locator("#inlist").textContent()),
  await page.locator("#inlist").textContent());
await page.locator("#h-inst").scrollIntoViewIfNeeded();
await page.screenshot({ path: join(OUT, "instruments.png") });
await page.locator("#incopy").click();
await page.waitForFunction(() => /^Copied \d+ of 1 instrument/.test(document.querySelector("#status").textContent), null, { timeout: 60000 });
check("the instrument copied", /Copied 1 of 1 instrument into samples\/Keys/.test(await status()), await status());
await page.getByRole("button", { name: "Keys/" }).click();
await page.waitForFunction(() => /Keys holds/.test(document.querySelector("#status").textContent));
check("its folder: keys.sfz and its samples", same(await page.locator("#list .name").allTextContents(), ["Up a folder", "Samples/", "keys.sfz"]),
  await page.locator("#list .name").allTextContents());
await page.getByRole("button", { name: "Samples/" }).click();
await page.waitForFunction(() => /Samples holds/.test(document.querySelector("#status").textContent));
check("two samples: the layers mixed, the high one", (await page.locator("#list .name").allTextContents()).length === 3,
  await page.locator("#list .name").allTextContents());
await page.getByRole("button", { name: "samples", exact: true }).click();
await page.waitForFunction(() => /^Connected\. \/samples holds/.test(document.querySelector("#status").textContent));
pump = false;
await run(1500);
check("the multi engine lists it", /mslist: 1 files/.test(await expect("mslist 1")), said);

// Add LOOM-8's sounds: the site's files in the card's folder, and again: there already
pump = true;
(async () => { while (pump) await run(5); })();
await page.locator("#addfactory").click();
await page.waitForFunction(() => /sounds are on the card/.test(document.querySelector("#status").textContent), null, { timeout: 90000 });
await page.locator("#addfactory").click();
await page.waitForFunction(() => /sounds are already on the card/.test(document.querySelector("#status").textContent), null, { timeout: 60000 });
// Add the Sampler: its folder on the card, and again: there already
await page.locator("#addsampler").click();
await page.waitForFunction(() => /The Sampler is on the card/.test(document.querySelector("#status").textContent), null, { timeout: 60000 });
await page.locator("#addsampler").click();
await page.waitForFunction(() => /The Sampler is already on the card/.test(document.querySelector("#status").textContent), null, { timeout: 60000 });
pump = false;
await run(50);
{
  const names = JSON.parse(readFileSync(join(OUT, "firmware/factory/index.json"))).map((f) => f.name);
  const same = names.filter((n) => {
    const f = join(OUT, "factory.tmp");
    rmSync(f, { force: true });
    execFileSync("mcopy", ["-n", "-i", IMG, "::/FM1/FM-1_16/FACTORY/" + n, f]);
    return readFileSync(f).equals(readFileSync(join(OUT, "firmware/factory", n)));
  });
  check(`Add LOOM-8's sounds: ${same.length} of ${names.length} files on the card as on the site`, names.length === 3 && same.length === names.length);
}
{
  const smp = join(OUT, "sampler.app");
  execFileSync("mcopy", ["-n", "-i", IMG, "::/MBOOT/APPS/SAMPLER/BOOT.APP", smp]);
  check("Add the Sampler: on the card as it is on the site", readFileSync(smp).equals(readFileSync(join(OUT, "firmware/sampler/BOOT.APP"))));
}

// the card's drive (the browser's own storage standing in for the m-card in drive mode): a folder copied there, the
// long file packed, the short one a WAV, in samples/
await page.evaluate(async () => {
  const root = await navigator.storage.getDirectory();
  await root.getDirectoryHandle("FM1", { create: true });
  window.showDirectoryPicker = async () => root;
});
await page.locator("#drive").click();
await page.waitForFunction(() => /Using the card in/.test(document.querySelector("#status").textContent));
await page.locator("#pickdir").setInputFiles(join(OUT, "kit"));
await page.waitForFunction(() => /^Copied \d+ of 2/.test(document.querySelector("#copying").textContent), null, { timeout: 60000 });
check("on the drive: eject and restart, it says", /Eject the card's drive/.test(await page.locator("#copying").textContent()),
  await page.locator("#copying").textContent());
const onDisk = await page.evaluate(async () => {
  const root = await navigator.storage.getDirectory(), out = [];
  const walk = async (d, at) => { for await (const [n, h] of d.entries()) h.kind === "directory" ? await walk(h, at + n + "/") : out.push(at + n); };
  await walk(await root.getDirectoryHandle("samples"), "");
  return out.sort();
});
check("the drive's samples: kit/snare.wav and kit/hats/hat.wav", JSON.stringify(onDisk) === JSON.stringify(["kit/hats/hat.wav", "kit/snare.wav"]), onDisk);
await page.locator("#pick").setInputFiles([join(OUT, "pad.wav")]);
await page.waitForFunction(() => /^Copied \d+ of 1/.test(document.querySelector("#copying").textContent), null, { timeout: 60000 });
const packed = await page.evaluate(async () => {
  const d = await (await navigator.storage.getDirectory()).getDirectoryHandle("samples");
  const f = await (await d.getFileHandle("pad.csp")).getFile();
  return Array.from(new Uint8Array(await f.slice(0, 8).arrayBuffer()));
});
check("the drive's long file packed: pad.csp, CSP1", packed[0] === 0x43 && packed[3] === 0x31 && packed[4] === 3, packed);
await page.locator("#pick").setInputFiles([join(OUT, "pad.wav")]);
await page.waitForFunction(() => /^Copied \d+ of 1/.test(document.querySelector("#copying").textContent) && !document.querySelector("#connect").disabled, null, { timeout: 60000 });
check("copied again: it said pad.csp was there and would be replaced", /1 of them is already there and will be replaced/.test(asked[asked.length - 1]), asked.slice(-1));

// a long WAV put on the drive some other way (Finder): Pack long WAVs here makes its .csp and deletes the WAV
const wavBytes = Array.from(readFileSync(join(OUT, "pad.wav")));
await page.evaluate(async (b) => {
  const d = await (await navigator.storage.getDirectory()).getDirectoryHandle("samples");
  const w = await (await d.getFileHandle("finder.wav", { create: true })).createWritable();
  await w.write(new Uint8Array(b));
  await w.close();
}, wavBytes);
await page.locator("#packhere").click();
await page.waitForFunction(() => /^Packed \d+ of 1/.test(document.querySelector("#status").textContent), null, { timeout: 60000 });
check("pack here asked first: 1 long WAV, the short ones stay", asked.some((t) => /Pack 1 long WAV in samples and its folders/.test(t) && /2 short ones stay/.test(t)), asked.slice(-1));
const after = await page.evaluate(async () => {
  const d = await (await navigator.storage.getDirectory()).getDirectoryHandle("samples"), out = [];
  for await (const [n] of d.entries()) out.push(n);
  return out.sort();
});
check("finder.wav packed in place: finder.csp, no finder.wav", after.includes("finder.csp") && !after.includes("finder.wav"), after);

// Listen: a long sound's original and packed versions, played (in the stand-in: noted, no sound)
await page.locator("#listenpick").setInputFiles(join(OUT, "pad.wav"));
await page.waitForFunction(() => !document.querySelector("#playpack").disabled);
check("Listen: pad.wav is long, it will be packed", /is long, so it will be packed/.test(await page.locator("#listenmsg").textContent()));
await page.locator("#playorig").click();
await page.locator("#playpack").click();
const played = await page.evaluate(() => window.__played.map((b) => [b.n, b.rate, b.ch]));
check("Listen: both played, 30000 frames at 22050 Hz", JSON.stringify(played) === JSON.stringify([[30000, 22050, 1], [30000, 22050, 1]]), played);
await page.locator("#listenpick").setInputFiles(join(OUT, "kick.wav"));
await page.waitForFunction(() => /short/.test(document.querySelector("#listenmsg").textContent));
check("Listen: kick.wav is short, no packed version", await page.locator("#playpack").isDisabled());

await page.setViewportSize({ width: 375, height: 800 });
await page.screenshot({ path: join(OUT, "narrow.png"), fullPage: true });
const wide = await page.evaluate(() => document.documentElement.scrollWidth > document.documentElement.clientWidth);
check("375 px: nothing wider than the screen", !wide);
await page.addScriptTag({ content: AXE });
const v = await page.evaluate(async () => (await window.axe.run(document, { resultTypes: ["violations"] })).violations
  .map((x) => `${x.id}: ${x.nodes.length}`));
check("axe: no violations", v.length === 0, v);
check("no page errors, no other hosts", trouble.length === 0, trouble);

await browser.close();
server.close();
sim.stdin.write("quit\n");
console.log(bad ? `card-samples-page: ${bad} failed` : "card-samples-page: ok");
process.exit(bad ? 1 : 0);
