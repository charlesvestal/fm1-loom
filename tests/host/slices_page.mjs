// SPDX-License-Identifier: MPL-2.0
// The samples page's slice editor (app/web/samples/index.html) in a headless Chrome: mouse, touch, keyboard, what Send
// writes, what Play plays, the layout, axe. The page is made as tools/make_pages.py makes the site's, in
// build/slices_page/samples/ (for fm1-reader's check.mjs too), and screenshots go in build/slices_page/.
// Silent and offline: AudioContext and Web MIDI are replaced before the page loads, other hosts are never asked, and the
// FM-1 is an object in the page. The test's hook (window.__t) is only in the copy served here.
//   node tests/host/slices_page.mjs [PYTHON]     (Playwright and axe-core: ../fm1-reader/tools/a11y; without: skipped)
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { dirname, extname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import * as L from "../../app/web/samples/loom_samples.js";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");
const PY = process.argv[2] || process.env.PYTHON || "python3";
const A11Y = resolve(ROOT, "../fm1-reader/tools/a11y");
if (!existsSync(join(A11Y, "node_modules/playwright")) || !existsSync(join(A11Y, "node_modules/axe-core"))) {
  console.log("  skip slices-page (no Playwright and axe-core in ../fm1-reader/tools/a11y)");
  process.exit(0);
}
const need = createRequire(join(A11Y, "package.json"));
const { chromium } = need("playwright");
const AXE = readFileSync(need.resolve("axe-core/axe.min.js"), "utf8");

let bad = 0;
const check = (what, ok, saw) => {
  console.log(`  ${ok ? "ok  " : "FAIL"} ${what}${ok || saw === undefined ? "" : ` (${JSON.stringify(saw)})`}`);
  if (!ok) bad++;
};
const near = (a, b, d) => Math.abs(a - b) <= d;
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

// ---- the page, as tools/make_pages.py makes it
const OUT = join(ROOT, "build/slices_page");
rmSync(OUT, { recursive: true, force: true });
mkdirSync(join(OUT, "samples"), { recursive: true });
execFileSync(PY, ["-c", `
import sys
from pathlib import Path
sys.path.insert(0, "tools")
import make_pages as m, gen_samples, sampleio
d = Path("app/web/samples")
page = (d / "index.html").read_text(encoding="utf-8")
assert page.count("/*LIB*/") == 1
lib = m.base_site.ports_js() + "\\n" + m.strip_module((d / "loom_samples.js").read_text(encoding="utf-8")) + "\\n" + "\\n".join(
    m.strip_module(Path("app/web", f).read_text(encoding="utf-8")) for f in ("presets/presets.js", "samples/kit.js"))
out = Path("build/slices_page/samples")
(out / "index.html").write_text(m.dress(page.replace("/*LIB*/", lib), "samples/"), encoding="utf-8")
(out / "factory.bin").write_bytes(sampleio.user_bank(gen_samples.factory_set()))
(out / "kitdata.json").write_bytes((d / "kitdata.json").read_bytes())
`], { cwd: ROOT, stdio: ["ignore", "ignore", "inherit"] });

const HOOK = `
{ const foot0 = foot;
  let feet = 0;
  foot = () => { feet++; foot0(); };
  // an FM-1 in the page: its bank, and the commands it was sent
  const fm1 = { bank: null, next: null, log: [], stop: null, garble: false, gone: false,
    async req(cmd, a) {                            // stop: {cmd, n}: no answer to that command after n of them
      this.log.push(cmd);
      if (this.gone || (this.stop && this.stop.cmd === cmd && this.stop.n-- <= 0)) throw new Error("The FM-1 stopped answering.");
      const off = a[1] | a[2] << 7 | a[3] << 14;
      if (cmd === 15) return [2, 0, 0, 0, 0, this.bank ? this.bank[6] : 0, 0, 0];   // (its header's count, as the firmware)
      if (cmd === 17) {
        const b = this.bank.slice(off, off + (a[4] | a[5] << 7));
        if (this.garble && off >= BANK_HDR) b[0] ^= 1;
        return [0, 0, 0, 0, 0, ...pack7(b)];
      }
      if (cmd === 11) this.bank = null;              // (as the firmware: its header is erased first)
      if (cmd === 11) this.next = new Uint8Array(BANK_SIZE);
      if (cmd === 12) this.next.set(unpack7(a.slice(4)), off);
      if (cmd === 16) this.next.set(unpack7(a.slice(2)), a[1] * PART);
      if (cmd === 13) this.bank = this.next;
      if (cmd === 14) this.bank = null;
      return [0, 0];
    },
    retry(cmd, a) { return this.req(cmd, a); } };
  connect = async () => { if (fm1.gone) throw new Error("No FM-1 running LOOM-8 found."); return fm1; };
  window.__t = { get ready() { return readOk; }, get link() { return !!link; }, get working() { return busy; }, get fset() { return fset; },
    press(id) { const e = document.getElementById(id); e.disabled = false; e.click(); },   // (even when it's off)
    L: { userBank, keptOf, build, lengthAt, BANK_HDR }, fm1,
    get items() { return items; }, get plan() { return plan; }, get sel() { return cutSel; }, get open() { return items.indexOf(cutIt); },
    get feet() { return feet; }, get dev() { return devImg; },
    set(v) { items = v; fset = []; cutIt = null; readOk = true; link = fm1; devImg = v.length ? build(v, null, cache).img : null; fm1.bank = devImg; fm1.log = []; render(); },
    busy(v) { busy = v; render(); }, render: () => render(), changed: () => changed(),
    time() { const t = performance.now(); replan(); foot(); return performance.now() - t; } };
}`;
const END = "\nrender();\n</script>";
const TYPES = { ".html": "text/html; charset=utf-8", ".bin": "application/octet-stream", ".json": "application/json" };
const built = readFileSync(join(OUT, "samples/index.html"), "utf8");
if (built.split(END).length !== 2) { console.log("  FAIL the hook's place is in the page once"); process.exit(1); }
if (built.includes("__t")) { console.log("  FAIL the page itself has no hook"); process.exit(1); }
const server = createServer((q, r) => {
  const p = q.url.split("?")[0].replace(/\/$/, "/index.html"), f = join(OUT, p);
  if (!f.startsWith(OUT) || !existsSync(f)) { r.writeHead(p === "/favicon.ico" ? 204 : 404); r.end(); return; }
  r.writeHead(200, { "Content-Type": TYPES[extname(f)] || "application/octet-stream" });
  r.end(extname(f) === ".html" ? built.replace(END, () => `\nrender();${HOOK}\n</script>`) : readFileSync(f));
});

// the browser side before the page's own scripts: no audio device, no MIDI
function stubs() {
  const a = window.__audio = { contexts: 0, starts: [], stops: 0 };
  window.AudioContext = window.webkitAudioContext = class {
    constructor() { if (a.fail === "new") throw new Error("no audio"); a.contexts++; this.destination = {}; }
    resume() { return a.fail === "resume" ? Promise.reject(new Error("no audio")) : a.fail === "never" ? new Promise(() => {}) : Promise.resolve(); }
    createBuffer(ch, length, sampleRate) {
      if (!(sampleRate >= 8000 && sampleRate <= 96000) || !(length >= 1)) throw new DOMException("createBuffer", "NotSupportedError");
      return { length, sampleRate, data: null, copyToChannel(x) {
        if (!(x instanceof Float32Array)) throw new TypeError("not a Float32Array");
        this.data = Array.from(x);
      } };
    }
    createBufferSource() {
      return { buffer: null, playbackRate: { value: 1 }, connect() {}, on: false,
        stop() { if (!this.on) throw new DOMException("stop", "InvalidStateError"); a.stops++; },
        start() { if (a.fail === "start") throw new Error("no audio"); this.on = true; a.starts.push({ n: this.buffer.length, rate: this.buffer.sampleRate * this.playbackRate.value, data: this.buffer.data }); } };
    }
  };
  navigator.requestMIDIAccess = () => Promise.reject(new Error("no MIDI in this test"));
}

// a sample stored in a bank (read back), one new, a wavetable between them (so that "user 2" is the third item)
function fill(n = 22050) {
  const { userBank, keptOf } = window.__t.L;
  const s = new Int16Array(n);
  for (let i = 0; i < n; i++) s[i] = 20000 * Math.sin(i * 0.05) * Math.exp(-((i * 8 / n) % 1) * 4);
  const [kept] = keptOf(userBank([{ name: "beat", s, root: 53, loop: null, bars: 1, rate: 22050 }]));
  const x = Float64Array.from({ length: 44100 }, (_, i) => 0.5 * Math.sin(i * 0.03));
  const wt = { name: "table", n: 256, root: 60, loop: null, bars: 0, rate: 22050, flags: 2, ckb: new Uint8Array(0),
    adpcm: Uint8Array.from({ length: 256 }, (_, i) => Math.round(100 * Math.sin(i * Math.PI / 64)) & 255) };
  window.__t.set([kept, wt]);                       // (as on the FM-1) and a new one
  window.__t.items.push({ name: "tone", x, sr: 44100, loop: null, root: 60, rootSet: false, bars: 0, rate: null, file: "tone.wav", isNew: true });
  window.__t.render();
}

let browser = null, base = "";
const trouble = [];
async function open(opts = {}) {
  const ctx = await browser.newContext({ viewport: { width: 1280, height: 900 }, colorScheme: "light", ...opts });
  await ctx.addInitScript(stubs);
  await ctx.route(/.*/, (r) => {
    const u = r.request().url();
    if (u.startsWith(base)) return r.continue();
    if (u.startsWith("https://fonts.googleapis.com/")) return r.fulfill({ status: 200, contentType: "text/css", body: "" });
    trouble.push(`asked for ${u}`);
    return r.abort();
  });
  const page = await ctx.newPage();
  page.on("pageerror", (e) => trouble.push(String(e.stack || e)));
  page.on("console", (m) => { if (m.type() === "error") trouble.push(`${m.text()} ${m.location().url}`); });
  page.setDefaultTimeout(5000);
  await page.goto(`${base}samples/`);
  if (!await page.evaluate(() => !!window.__t)) throw new Error("the page has no hook: its script stopped");
  await page.evaluate(fill);
  return page;
}
const cuts = (page, i = 0) => page.evaluate((k) => window.__t.items[k].cuts || null, i);
const focused = (page) => page.evaluate(() => { const a = document.activeElement; return a.getAttribute("aria-label") || a.textContent.trim() || a.tagName; });
const said = (page, role) => page.locator(`.cuts [role=${role}]`).textContent();
const audio = (page) => page.evaluate(() => window.__audio);
const edit = (page, k = 0) => page.locator(".ced").nth(k);
const wave = async (page) => { await page.locator(".cutwave").scrollIntoViewIfNeeded(); return page.locator(".cutwave").boundingBox(); };
const at = (b, f, y = 0.5) => [b.x + b.width * f, b.y + b.height * y];
async function drag(page, from, to, { up = true, steps = 8 } = {}) {
  await page.mouse.move(...from);
  await page.mouse.down();
  await page.mouse.move(...to, { steps });
  if (up) await page.mouse.up();
}

const CROWD = Array.from({ length: 32 }, (_, k) => k * 1500);   // 32 points with an empty place after them

const idle = (page) => page.waitForFunction(() => !window.__t.working);
const WRITES = [11, 12, 13, 14, 16];
const writes = (page) => page.evaluate((w) => window.__t.fm1.log.filter((c) => w.includes(c)), WRITES);
const told = async (page) => `${await page.locator("#status").textContent()}${await page.locator("#alert").textContent()}`;
const wavFile = (n = 4000) => {
  const w = Buffer.alloc(44 + 2 * n);
  w.write("RIFF", 0); w.writeUInt32LE(36 + 2 * n, 4); w.write("WAVEfmt ", 8); w.writeUInt32LE(16, 16); w.writeUInt16LE(1, 20); w.writeUInt16LE(1, 22);
  w.writeUInt32LE(22050, 24); w.writeUInt32LE(44100, 28); w.writeUInt16LE(2, 32); w.writeUInt16LE(16, 34); w.write("data", 36); w.writeUInt32LE(2 * n, 40);
  for (let i = 0; i < n; i++) w.writeInt16LE(Math.round(9000 * Math.sin(i / 9)), 44 + 2 * i);
  return { name: "other.wav", mimeType: "audio/wav", buffer: w };
};

// after a read that failed: every way to change, send or erase is shut, even pressed although it's off
async function shut(page, when) {
  await page.evaluate(() => { window.__t.fm1.log = []; });
  const off = await page.evaluate(() => [window.__t.ready, window.__t.items.length, window.__t.fset.length, window.__t.dev,
    ...["add", "addwt", "factory", "breaks", "send"].map((id) => document.getElementById(id).disabled), document.getElementById("discard").hidden,
    document.querySelectorAll(".smp, .cuts").length]);
  check(`${when}: nothing is shown as if it were on the FM-1, and Add, wavetables, LOOM-8's sounds, the breaks, Send and Discard are off`,
    same(off, [false, 0, 0, null, true, true, true, true, true, true, 0]), off);
  const label = await page.locator("#connect").textContent();
  check(`${when}: the list says to press ${label}, not that it's empty`, (await page.locator("#list").textContent()).startsWith(label));
  await page.locator("#files").setInputFiles(wavFile());                       // Add, and a Replace whose file was still being picked
  await page.locator("#wtfiles").setInputFiles(wavFile(2048));
  await page.evaluate(() => {
    for (const el of [document.body, document.getElementById("list")]) {
      const dataTransfer = new DataTransfer();
      dataTransfer.items.add(new File(["x"], "drop.wav"));
      el.dispatchEvent(new DragEvent("drop", { dataTransfer, bubbles: true, cancelable: true }));
    }
  });
  for (const id of ["factory", "breaks", "send"]) await page.evaluate((k) => window.__t.press(k), id);
  await page.waitForTimeout(300);
  check(`${when}: files, a drop, wavetables, LOOM-8's sounds, the breaks and Send change nothing and send nothing`,
    await page.evaluate(() => window.__t.items.length + window.__t.fset.length + window.__t.fm1.log.length) === 0);
}

// reads and sends that fail. Each starts on a page of its own
async function failures() {
  console.log("reads and sends that fail");
  const start = async () => {                        // "beat" with five slices and a table, read from the FM-1
    const page = await open();
    await page.evaluate(() => { window.__t.items.pop(); window.__t.items[0].cuts = [0, 9000, 21000, 34500, 52000];
      window.__t.set([...window.__t.items]); document.getElementById("connect").textContent = "Read again"; });
    return page;
  };
  const addPoint = async (page) => { await edit(page).click(); await page.locator(".cadd").click(); await page.waitForTimeout(350); };
  const restored = async (page, want, when) => {
    await page.evaluate(() => { const f = window.__t.fm1; f.stop = null; f.garble = f.gone = false; });
    await page.locator("#connect").click();
    await idle(page);
    check(`${when}: the next good read brings every sample back, with its points, ready to edit`, same(await cuts(page), want) &&
      await page.evaluate(() => window.__t.ready && window.__t.items.length === 2) && await page.locator("#add").isEnabled() && await page.locator("#send").isDisabled());
  };

  for (const [how, trouble] of [["stops part way", { stop: { cmd: 17, n: 12 } }], ["has bad data", { garble: true }], ["isn't answered", { stop: { cmd: 15, n: 0 } }]]) {
    const page = await start();
    await addPoint(page);
    const want = await cuts(page);
    await page.evaluate((t) => Object.assign(window.__t.fm1, t), trouble);
    await page.locator("#send").click();
    await idle(page);
    const text = await told(page);
    const label = await page.locator("#connect").textContent();
    const cause = { "stops part way": /stopped answering/, "has bad data": /damaged/, "isn't answered": /stopped answering/ }[how];
    check(`... and the message says why, once`, cause.test(text) && text.split("Check the cable").length === 2, text);
    check(`Send works, and the read back ${how}: the page says they were sent, couldn't be read back, and to press ${label}`,
      /were sent/.test(text) && /read them back/.test(text) && text.includes(`press ${label}`), text);
    await shut(page, `the read back ${how}`);
    await restored(page, want, `the read back ${how}`);
    await page.context().close();
  }
  {
    const page = await open();
    const bank = await page.evaluate(() => Array.from(window.__t.dev));
    await page.reload();                             // (nothing read yet)
    await page.evaluate((b) => { window.__t.fm1.bank = Uint8Array.from(b); window.__t.fm1.stop = { cmd: 17, n: 12 }; }, bank);
    await page.locator("#connect").click();
    await idle(page);
    await shut(page, "the first Connect's read stops");
    await restored(page, null, "the first Connect's read stops");
    await page.context().close();
  }
  for (const [button, how, trouble] of [["discard", "Discard's read stops", { stop: { cmd: 17, n: 12 } }], ["connect", "Read again's read stops", { stop: { cmd: 17, n: 12 } }]]) {
    const page = await start(), want = await cuts(page);
    await addPoint(page);
    await page.evaluate((t) => Object.assign(window.__t.fm1, t), trouble);
    await page.locator(`#${button}`).click();
    await idle(page);
    await shut(page, how);
    await restored(page, want, how);
    await page.context().close();
  }
  for (const id of ["files", "wtfiles"]) {           // a file still being read when the read fails
    const page = await start();
    await page.evaluate(() => {
      const read = File.prototype.arrayBuffer;
      const held = new Promise((go) => { window.__go = go; });
      File.prototype.arrayBuffer = async function () { await held; return read.call(this); };
    });
    await page.locator(`#${id}`).setInputFiles(wavFile(id === "files" ? 4000 : 2048));
    await page.evaluate(() => { window.__t.fm1.stop = { cmd: 17, n: 12 }; });
    await page.locator("#connect").click();
    await idle(page);
    const text = await told(page);
    await page.evaluate(() => window.__go());
    await page.waitForTimeout(300);
    check(`a file (#${id}) still being read when the read fails isn't added, and the message stays`,
      await page.evaluate(() => window.__t.items.length) === 0 && await told(page) === text, await told(page));
    await page.context().close();
  }
  for (const [cmd, n, how] of [[11, 0, "at its start"], [12, 3, "part way"], [16, 1, "in the header"], [13, 0, "at its end"]]) {
    const page = await start(), first = await cuts(page);
    await addPoint(page);
    const want = await cuts(page);
    await page.evaluate((t) => { window.__t.fm1.stop = t; }, { cmd, n });
    await page.locator("#send").click();
    await idle(page);
    const text = await told(page);
    check(`Send stops ${how}: every sample and point is still on the page, and it says so and to press Send again`, same(await cuts(page), want) &&
      await page.evaluate(() => window.__t.items.length) === 2 && /still on this page/.test(text) && /press Send/.test(text), text);
    await page.evaluate((c) => { window.__t.items[0].cuts = c; window.__t.render(); }, first);
    check("... Send is on even for what the FM-1 had before (it may not have it now)", await page.locator("#send").isEnabled());
    check("... Discard and Read again, which would lose them, are off", !await page.locator("#discard").isVisible() && await page.locator("#connect").isDisabled());
    await page.evaluate(() => { window.__t.fm1.gone = true; });
    await page.locator("#send").click();
    await idle(page);
    check("... Send again with no FM-1: they are still there", same(await cuts(page), first) && await page.locator("#send").isEnabled() &&
      /still on this page/.test(await told(page)));
    await page.evaluate((c) => { window.__t.items[0].cuts = c; window.__t.render(); Object.assign(window.__t.fm1, { gone: false, stop: null }); }, want);
    await page.locator("#send").click();
    await idle(page);
    check("... Send again with the FM-1 back: all of it is written and read back", same(await cuts(page), want) && (await told(page)).startsWith("Done") &&
      await page.locator("#send").isDisabled() && await page.locator("#connect").isEnabled() &&
      same(await page.evaluate(() => window.__t.L.keptOf(window.__t.fm1.bank)[0].cuts), want));
    await page.context().close();
  }
  {                                                  // everything taken out on purpose, LOOM-8's sounds too
    const page = await start();
    await page.evaluate(async () => {
      const { userBank, keptOf } = window.__t.L, set = keptOf(new Uint8Array(await (await fetch("factory.bin")).arrayBuffer()));
      window.__t.fm1.bank = userBank([...window.__t.items, ...set]);
    });
    await page.locator("#connect").click();
    await idle(page);
    check("the fake FM-1 has two samples and LOOM-8's sounds", await page.evaluate(() => window.__t.items.length === 2 && window.__t.fset.length > 0));
    for (let k = 0; k < 2; k++) await page.locator(".smp .del").first().click();
    await page.locator("#factory").click();
    await page.evaluate(() => { window.__t.fm1.log = []; });
    await page.locator("#send").click();
    await idle(page);
    check("every sample removed and LOOM-8's sounds left out, Send: the erase alone, once", same(await writes(page), [14]), await writes(page));
    check("... read back as empty: the list says so, samples can be added, and there's nothing to send", await page.evaluate(() =>
      window.__t.fm1.bank === null && window.__t.ready && window.__t.dev === null && window.__t.items.length + window.__t.fset.length === 0) &&
      (await page.locator("#list").textContent()).startsWith("No samples of your own yet") && await page.locator("#add").isEnabled() &&
      await page.locator("#send").isDisabled() && (await told(page)).startsWith("Done: 0 samples"), await told(page));
    await page.context().close();
  }
  {
    const page = await start(), want = await cuts(page);   // an erase that fails: nothing on the page to lose
    for (let k = 0; k < 2; k++) await page.locator(".smp .del").first().click();
    await page.evaluate(() => { window.__t.fm1.stop = { cmd: 14, n: 0 }; });
    await page.locator("#send").click();
    await idle(page);
    const text = await told(page);
    check("an erase that stops: it says so, and both Send and Read again are on", /may not all be erased/.test(text) && /press Send/.test(text) &&
      await page.locator("#send").isEnabled() && await page.locator("#connect").isEnabled(), text);
    await restored(page, want, "an erase that stopped, then Read again (the FM-1 still has them, and Send is off)");
    check("... and only the erase was ever sent", same(await writes(page), [14]));
    await page.context().close();
  }
}

const hold = (page) => page.evaluate(() => {         // files and fetches wait for window.__go()
  const read = File.prototype.arrayBuffer, get = window.fetch;
  const held = new Promise((go) => { window.__go = go; });
  window.__gets = 0;
  File.prototype.arrayBuffer = async function () { await held; return read.call(this); };
  window.fetch = async (url, o) => {
    window.__gets++;
    await held;
    if (!/breaks\//.test(url)) return get(url, o);
    const w = new Uint8Array(44 + 800), v = new DataView(w.buffer), tag = (t, at) => [...t].forEach((c, i) => { w[at + i] = c.charCodeAt(0); });
    tag("RIFF", 0); tag("WAVEfmt ", 8); tag("data", 36);
    for (const [at, n] of [[4, 836], [16, 16], [24, 16000], [28, 32000], [40, 800]]) v.setUint32(at, n, true);
    for (const [at, n] of [[20, 1], [22, 1], [32, 2], [34, 16]]) v.setUint16(at, n, true);
    return new Response(w);
  };
});
// three samples, as on the FM-1
const three = (page, n = 3) => page.evaluate((k) => {
  const { userBank, keptOf } = window.__t.L;
  window.__t.set(keptOf(userBank(Array.from({ length: k }, (_, i) => ({ name: `s${i + 1}`, s: new Int16Array(3000 + i).fill(900), root: 60,
    loop: null, bars: 0, rate: 22050, cuts: [0, 20000 + i] })))));
  document.getElementById("connect").textContent = "Read again";
}, n);
const names = (page) => page.evaluate(() => Array.from({ length: window.__t.items.length }, (_, i) => window.__t.items[i] && window.__t.items[i].name));
const backupFile = () => {
  const bank = L.userBank([{ name: "saved", s: new Int16Array(9000).fill(700), root: 60, loop: null, bars: 0, rate: 22050 }]);
  const f = Buffer.alloc(32 + bank.length);
  f.write("LM8B", 0); f.write("LSMP", 20); f.writeUInt32LE(bank.length, 24); f.set(bank, 28); f.writeUInt32LE(L.crc32(bank), 28 + bank.length);
  return { name: "my.loom8", mimeType: "application/octet-stream", buffer: f };
};
const replaceWith = async (page, row) => {
  const chooser = page.waitForEvent("filechooser");
  await page.locator(".smp").nth(row).locator(".rep").click();
  await (await chooser).setFiles(wavFile());
};

async function late() {
  console.log("work that ends late, or twice");
  const ways = { "a file": (p) => p.locator("#files").setInputFiles(wavFile()), "a backup": (p) => p.locator("#files").setInputFiles(backupFile()),
    "a wavetable": (p) => p.locator("#wtfiles").setInputFiles(wavFile(2048)), "LOOM-8's sounds": (p) => p.locator("#factory").click(),
    "the breaks": (p) => p.locator("#breaks").click(), "a Replace": (p) => replaceWith(p, 2) };
  for (const [what, go] of Object.entries(ways)) {
    const page = await open();
    await three(page);
    await hold(page);
    await go(page);
    await page.evaluate(() => { const { userBank, keptOf } = window.__t.L; window.__t.fm1.bank = userBank(keptOf(window.__t.fm1.bank).slice(0, 1)); });
    await page.locator("#connect").click();
    await idle(page);
    await page.evaluate(() => window.__go());
    await page.waitForTimeout(300);
    check(`${what} still being read when Read again has brought another list: the list is as it was read, and it says nothing was added`,
      same(await names(page), ["s1"]) && await page.evaluate(() => window.__t.fset.length) === 0 && await send_off(page) && /again/.test(await told(page)),
      [await names(page), await told(page)]);
    await page.context().close();
  }
  {
    const page = await open();
    await three(page);
    await hold(page);
    await replaceWith(page, 2);
    await page.locator(".smp").nth(2).locator(".up").click();
    await page.evaluate(() => window.__go());
    await page.waitForFunction(() => window.__t.items.some((it) => it.name === "other")).catch(() => {});
    check("a Replace whose sample has moved meanwhile replaces that one", same(await names(page), ["s1", "other", "s2"]), await names(page));
    await page.context().close();
  }
  {
    const page = await open();
    await three(page);
    await hold(page);
    await replaceWith(page, 2);
    await page.locator(".smp").nth(2).locator(".del").click();
    await page.evaluate(() => window.__go());
    await page.waitForTimeout(300);
    check("a Replace whose sample was removed meanwhile replaces none, and says so", same(await names(page), ["s1", "s2"]) && /isn't in the list/.test(await told(page)),
      [await names(page), await told(page)]);
    await page.context().close();
  }
  for (const [what, id, gets, want] of [["the breaks", "breaks", 4, 7], ["LOOM-8's sounds", "factory", 1, 3]]) {
    const page = await open();
    await three(page);
    await hold(page);
    await page.evaluate((k) => { for (let i = 0; i < 3; i++) document.getElementById(k).click(); window.__go(); }, id);
    await page.waitForFunction(([k, n]) => window.__t.items.length >= n && (k !== "factory" || window.__t.fset.length), [id, want]).catch(() => {});
    await page.waitForTimeout(300);
    const r = await page.evaluate(() => [window.__gets, window.__t.items.length, window.__t.fset.length]);
    check(`${what} pressed three times: added once`, r[0] === gets && r[1] === want && (id !== "factory" || r[2] === L.NFENT), r);
    await page.context().close();
  }
  {
    const page = await open();
    await three(page, 31);
    await hold(page);
    await page.locator("#files").setInputFiles(wavFile());
    await page.locator("#files").setInputFiles(wavFile());
    await page.locator("#wtfiles").setInputFiles(wavFile(2048));
    check("more files while the first are still being read: it says to wait", /Wait/.test(await told(page)), await told(page));
    await page.evaluate(() => window.__go());
    await page.waitForFunction(() => window.__t.items.length >= 32).catch(() => {});
    await page.waitForTimeout(300);
    check("... and the list never has more than 32", (await names(page)).length === 32, (await names(page)).length);
    await page.locator(".smp .del").first().click();
    await page.locator("#files").setInputFiles(wavFile());
    await page.waitForFunction(() => window.__t.items.length === 32).catch(() => {});
    check("... and more can be added afterward", (await names(page)).length === 32);
    await page.context().close();
  }
}
const send_off = (page) => page.locator("#send").isDisabled();
const leaving = (page) => page.evaluate(() => {      // the page would ask before it's left
  const ev = new Event("beforeunload", { cancelable: true });
  window.dispatchEvent(ev);
  return ev.defaultPrevented;
});

async function reconnect() {
  console.log("connecting again, and leaving the page");
  for (const button of ["connect", "discard"]) {
    const page = await open();
    await three(page);
    await edit(page).click();
    await page.locator(".cadd").click();
    await page.waitForTimeout(350);
    const want = await cuts(page);
    check(`(${button}) ordinary unsent edits: leaving the page asks nothing`, !await leaving(page));
    await page.evaluate(() => { window.__t.fm1.gone = true; window.__t.fm1.log = []; });
    await page.locator(`#${button}`).click();
    await idle(page);
    check(`${button === "connect" ? "Read again" : "Discard"} that finds no FM-1 keeps the list, its points and the open editor, and Send stays on`,
      same(await cuts(page), want) && (await names(page)).length === 3 && await page.locator(".cut").count() === want.length &&
      await page.locator("#send").isEnabled() && await page.locator("#add").isEnabled() && /No FM-1/.test(await told(page)), await told(page));
    check("... its old connection, whose answers may not arrive, isn't used again", !await page.evaluate(() => window.__t.link));
    await page.locator("#send").click();
    await idle(page);
    const text = await told(page);
    check("... Send with still no FM-1 sends nothing, keeps it all and only says it found none", same(await cuts(page), want) && !(await writes(page)).length &&
      /No FM-1/.test(text) && !/may be gone/.test(text) && await page.locator("#send").isEnabled() && await page.locator("#connect").isEnabled() &&
      !await leaving(page), text);
    await page.evaluate(() => { window.__t.fm1.gone = false; });
    await page.locator("#send").click();
    await idle(page);
    check("... and with the FM-1 back, Send connects and writes it all", (await told(page)).startsWith("Done") &&
      same(await page.evaluate(() => window.__t.L.keptOf(window.__t.fm1.bank)[0].cuts), want), await told(page));
    await page.context().close();
  }
  {
    const page = await open();
    await three(page, 2);
    await edit(page).click();
    await page.locator(".cadd").click();
    await page.waitForTimeout(350);
    await page.evaluate(() => { window.__t.fm1.stop = { cmd: 12, n: 2 }; });
    await page.locator("#send").click();
    await idle(page);
    check("after a Send that fails, leaving the page asks first", await leaving(page));
    await page.evaluate(() => { window.__t.fm1.stop = null; });
    await page.locator("#send").click();
    await idle(page);
    check("... and no longer after one that works", !await leaving(page) && (await told(page)).startsWith("Done"));
    await page.locator(".cadd").click().catch(() => {});
    if (!await page.locator("#send").isEnabled()) { await edit(page).click(); await page.locator(".cclr").click(); await page.waitForTimeout(350); }
    await page.evaluate(() => { window.__t.fm1.stop = { cmd: 12, n: 2 }; });
    await page.locator("#send").click();
    await idle(page);
    const asked = await leaving(page);
    for (let k = 0; k < 2; k++) await page.locator(".smp .del").first().click();
    check("after another that fails it asks, until the list is empty", asked && !await leaving(page));
    await page.context().close();
  }
  {
    const page = await open();
    await three(page, 1);
    await page.locator(".smp .del").first().click();
    await page.evaluate(() => { window.__t.fm1.stop = { cmd: 14, n: 0 }; });
    await page.locator("#send").click();
    await idle(page);
    check("after an erase that fails, with nothing on the page, it doesn't ask", !await leaving(page));
    await page.locator("#files").setInputFiles(wavFile());
    await page.waitForFunction(() => window.__t.items.length === 1);
    check("... and asks once a sample is added", await leaving(page));
    await page.context().close();
  }
}

async function main() {
  await new Promise((ok) => server.listen(0, "127.0.0.1", ok));
  base = `http://127.0.0.1:${server.address().port}/`;
  try { browser = await chromium.launch({ args: ["--mute-audio"] }); }
  catch (_) { browser = await chromium.launch({ channel: "chrome", args: ["--mute-audio"] }); }   // (its own new profile)
  let page = await open(), b;

  console.log("the panel");
  check("two Edit slices buttons, none for the wavetable", await page.locator(".ced").count() === 2 &&
    await page.locator(".smp").nth(1).locator(".ced").count() === 0);
  check("they are closed at first, and no audio is made", await page.locator(".cuts").count() === 0 && (await audio(page)).contexts === 0);
  await edit(page).click();
  check("a press opens the first, keeps the focus and says so", await page.locator(".cuts").count() === 1 &&
    await edit(page).getAttribute("aria-expanded") === "true" && (await focused(page)).includes("Edit slices") &&
    await page.evaluate(() => !!document.getElementById(document.querySelector('.ced[aria-expanded="true"]').getAttribute("aria-controls"))));
  await edit(page, 1).press("Enter");
  check("the second closes the first", await page.locator(".cuts").count() === 1 && await edit(page).getAttribute("aria-expanded") === "false" &&
    await edit(page, 1).getAttribute("aria-expanded") === "true" && (await page.locator(".cuts").getAttribute("aria-label")).includes("user 2"));
  await edit(page, 1).press("Enter");
  check("pressed again, it closes", await page.locator(".cuts").count() === 0 && (await focused(page)).includes("Edit slices"));
  check("the name of each starts with the words on it", await page.locator(".ced").evaluateAll((l) =>
    l.every((e) => e.getAttribute("aria-label").startsWith(e.textContent.trim()))));

  console.log("the mouse");
  await edit(page).click();
  b = await wave(page);
  const send = page.locator("#send");
  const stored = await page.evaluate(() => Array.from(window.__t.items[0].adpcm));
  await page.mouse.click(...at(b, 0.5));
  let c = await cuts(page);
  check("a click at the middle adds a point there, with the focus", c && c.length === 2 && near(c[1], 32768, 100) &&
    await focused(page) === "Slice 2 start", c);
  check("Edit slices says how many at once", (await edit(page).textContent()).includes("(2)"));
  await page.mouse.click(...at(b, 0.5));
  await page.mouse.click(b.x + b.width / 2 + 9, b.y + 20);
  await page.mouse.click(b.x + 5, b.y + 20);
  check("a click on a point, or within 12 px of one, adds none", same(await cuts(page), c));
  check("... the one at slice 1 selects it", await focused(page) === "Slice 1 start");
  await page.mouse.click(...at(b, 0.5));
  await page.mouse.move(...at(b, 0.5));
  await page.mouse.down();
  await page.mouse.move(b.x + b.width / 2 + 2, b.y + 60);
  await page.mouse.up();
  check("a press that moves by 2 px moves nothing", same(await cuts(page), c));
  let feet = await page.evaluate(() => window.__t.feet);
  await drag(page, at(b, 0.5), at(b, 0.75), { up: false });
  await page.waitForTimeout(350);
  check("a drag plans no bank until it ends", await page.evaluate(() => window.__t.feet) === feet);
  await page.mouse.up();
  c = await cuts(page);
  check("a drag to 75 % moves the point there and adds none", c.length === 2 && near(c[1], 49152, 250), c);
  await page.waitForTimeout(350);
  check("... Send is enabled after it", await send.isEnabled());
  const img = await page.evaluate(() => Array.from(window.__t.plan.img));
  const back = L.keptOf(Uint8Array.from(img))[0];
  check("the planned bank has the points, and the stored audio is the same", same(back.cuts, c) && same(Array.from(back.adpcm), stored));
  await drag(page, at(b, 0.75), [b.x + b.width + 200, b.y + 300]);
  c = await cuts(page);
  check("dragged past the end (and off the wave), it stops before it: no point more", c.length === 2 && c[1] > 64000 && L.cutsValid(c, 22050), c);
  await page.mouse.click(...at(b, 0.3));
  await drag(page, at(b, 0.3), [b.x - 100, b.y + 10]);
  c = await cuts(page);
  check("dragged past the start, it stops after it", c.length === 3 && c[1] > 0 && c[1] < 400 && L.cutsValid(c, 22050), c);
  await page.locator(".cclr").click();
  await page.mouse.click(...at(b, 0.5));
  c = await cuts(page);
  await drag(page, at(b, 0.2), at(b, 0.3));
  check("a press on an empty place, dragged and let go elsewhere, adds none", same(await cuts(page), c));
  await page.mouse.click(...at(b, 0.2), { button: "right" });
  check("nor does the right button", same(await cuts(page), c));
  await page.mouse.click(b.x + b.width - 1, b.y + 50);
  await page.mouse.click(b.x + 0.5, b.y + 50);
  check("clicks at the very edges leave valid points", L.cutsValid(await cuts(page), 22050));

  // a press that was canceled, or let go outside, is no part of a later click (a screen reader's has no press of its own)
  for (const [how, finish] of [["canceled", (w, o) => w.dispatchEvent(new PointerEvent("pointercancel", o))],
    ["let go outside the wave", (w, o) => document.body.dispatchEvent(new PointerEvent("pointerup", o))]]) {
    await page.evaluate(() => { window.__t.items[0].cuts = [0, 32768]; window.__t.render(); });
    const r = await page.evaluate((src) => {
      const w = document.querySelector(".cutwave"), q = w.getBoundingClientRect();
      const o = { bubbles: true, isPrimary: true, pointerId: 7, pointerType: "touch", button: 0, clientX: q.left + q.width * 0.25, clientY: q.top + 50 };
      w.dispatchEvent(new PointerEvent("pointerdown", o));
      (0, eval)(`(${src})`)(w, o);
      w.dispatchEvent(new MouseEvent("click", { ...o, detail: 0 }));
      const n = window.__t.items[0].cuts.length;
      w.dispatchEvent(new PointerEvent("pointerdown", o));
      (0, eval)(`(${src})`)(w, o);
      w.querySelectorAll(".cut")[1].dispatchEvent(new MouseEvent("click", { ...o, detail: 0 }));
      return [n, window.__t.items[0].cuts.length, window.__t.sel];
    }, finish.toString());
    check(`a press ${how}: a click without one adds no point, and on a point it chooses that one, as any other`, same(r, [2, 2, 1]), r);
  }
  console.log("the keyboard");
  await page.evaluate(fill);
  await edit(page).click();
  await page.locator(".cadd").focus();
  await page.keyboard.press("Enter");
  check("Add point splits the slice in half and focuses the point", same(await cuts(page), [0, 32768]) && await focused(page) === "Slice 2 start" &&
    /2 slices/.test(await said(page, "status")));
  const h = page.locator('.cut[tabindex="0"]');
  const ms = 65.536;                                // (1 second)
  const now = async () => (await cuts(page))[1];
  let v = await now();
  const quiet = await said(page, "status");
  await page.evaluate(() => { window.__said = 0; new MutationObserver(() => window.__said++).observe(document.querySelector(".cutmsg"), { subtree: true, childList: true, characterData: true }); });
  await page.keyboard.press("ArrowRight");
  check("the right arrow moves it by 1 ms", near(await now() - v, ms, 1), await now() - v);
  v = await now();
  await page.keyboard.press("Shift+ArrowLeft");
  check("Shift and the left arrow, by 10 ms", near(v - await now(), 10 * ms, 1), v - await now());
  check("the focus stays on it, and no message repeats", await focused(page) === "Slice 2 start" && await said(page, "status") === quiet &&
    await page.evaluate(() => window.__said) === 0);
  v = await now();
  for (const k of ["Alt+ArrowRight", "Control+ArrowRight", "Meta+Shift+ArrowRight"]) await page.locator(".cut.sel").press(k);
  check("a browser shortcut (Alt, Control or Command and an arrow) moves nothing", await now() === v);
  const aria = await h.evaluate((e) => ["role", "aria-valuemin", "aria-valuemax", "aria-valuenow", "aria-valuetext"].map((a) => e.getAttribute(a)));
  check("a slider with its range, value and time", aria[0] === "slider" && +aria[1] <= +aria[3] && +aria[3] <= +aria[2] && aria[1] !== aria[2] &&
    aria[4] === `${(v / 65536).toFixed(3)} seconds`, aria);
  await page.keyboard.press("End");
  const ends = (k) => page.locator(".cut").nth(k).evaluate((e) => ["min", "max", "now"].map((x) => +e.getAttribute(`aria-value${x}`)));
  check("at End its value is the slider's maximum", (await ends(1))[2] === (await ends(1))[1] && (await ends(1))[1] < 1000, await ends(1));
  check("End and Home move it to its neighbors, never past them", L.cutsValid(await cuts(page), 22050) && await now() > 64000);
  await page.keyboard.press("ArrowRight");
  check("... and it stays there", L.cutsValid(await cuts(page), 22050));
  await page.keyboard.press("Home");
  check("... at Home its minimum", (await ends(1))[2] === (await ends(1))[0] && (await ends(1))[0] > 0, await ends(1));
  check("... at the start too", L.cutsValid(await cuts(page), 22050) && await now() < 400);
  await page.locator('.ceven[data-n="8"]').focus();
  await page.keyboard.press("Space");
  check("Start from 8: eight even slices, the focus still there", same(await cuts(page), L.evenCuts(8, 22050)) && /^8/.test(await focused(page)) &&
    /8 slices/.test(await said(page, "status")));
  check("one point is in the Tab order, the slice selected", await page.locator('.cut[tabindex="0"]').count() === 1);
  await page.locator(".cut").first().focus();
  for (const k of ["ArrowDown", "ArrowDown", "ArrowDown", "ArrowUp"]) await page.keyboard.press(k);
  const ring = await page.evaluate(() => { const s = getComputedStyle(document.activeElement); return [s.outlineStyle, s.outlineWidth]; });
  check("the point with the keyboard's focus has a visible ring", same(ring, ["solid", "2px"]), ring);
  await page.screenshot({ path: join(OUT, "focus-light-1280.png") });
  check("the up and down arrows choose a slice and move no point", await focused(page) === "Slice 3 start" && same(await cuts(page), L.evenCuts(8, 22050)));
  await page.keyboard.press("Tab");
  check("Tab goes on to Play, and the slice stays selected", await focused(page) === "Play slice 3" && await page.evaluate(() => window.__t.sel) === 2);
  check("no audio until Play is pressed", (await audio(page)).contexts === 0);
  await page.keyboard.press("Enter");
  let a = await audio(page);
  check("Play plays the selected slice alone, once", a.contexts === 1 && a.starts.length === 1 && near(a.starts[0].n, 22050 / 8, 1) && a.starts[0].rate === 22050, a.starts.length);
  const pcm = L.imaDecode(Uint8Array.from(stored), 22050), from = L.cutAt(L.evenCuts(8, 22050)[2], 22050);
  check("... its own samples", a.starts[0].data.every((x, i) => near(x, pcm[from + i] / 32768, 1e-6)));
  await page.keyboard.press("Tab");
  await page.keyboard.press("Enter");
  c = await cuts(page);
  check("Add point splits the slice chosen with the keyboard", c.length === 9 && c[3] === 20480 && await focused(page) === "Slice 4 start", c);
  a = await audio(page);
  check("... which stops the sound, and starts none", a.stops >= 1 && a.starts.length === 1);
  await page.keyboard.press("Delete");
  check("Delete removes it: the focus on the one before", same(await cuts(page), L.evenCuts(8, 22050)) && await focused(page) === "Slice 3 start");
  await page.keyboard.press("Backspace");
  check("so does Backspace", (await cuts(page)).length === 7 && await focused(page) === "Slice 2 start");
  await page.evaluate(() => document.activeElement.dispatchEvent(new KeyboardEvent("keydown", { key: "Delete", repeat: true, bubbles: true, cancelable: true })));
  check("Delete held down removes no more", (await cuts(page)).length === 7);
  await page.locator(".cut").first().focus();
  await page.keyboard.press("Delete");
  await page.keyboard.press("ArrowRight");
  check("slice 1 neither moves nor goes", (await cuts(page)).length === 7 && (await cuts(page))[0] === 0 && await page.locator(".cdel").isDisabled());
  await page.locator(".cut").nth(1).focus();
  await page.locator(".cdel").focus();
  await page.keyboard.press("Enter");
  check("Remove point: the focus on the one before", (await cuts(page)).length === 6 && await focused(page) === "Slice 1 start");
  await page.locator(".cclr").focus();
  await page.keyboard.press("Enter");
  check("Clear leaves none, the focus on slice 1", await cuts(page) === null && await focused(page) === "Slice 1 start" &&
    await page.locator(".cclr").isDisabled() && await edit(page).textContent() === "Edit slices");
  await page.locator(".cadd").click();
  await page.keyboard.press("Delete");
  check("removing the last movable point leaves none too", await cuts(page) === null && await focused(page) === "Slice 1 start");
  await page.waitForTimeout(350);
  check("as it was on the FM-1 again: nothing to send for this sample", await page.evaluate(() => {
    const p = window.__t.L.keptOf(window.__t.plan.img)[0];
    return p.cuts === null;
  }));

  console.log("limits");
  await page.locator('.ceven[data-n="32"]').click();
  check("at 32 the page says there can be no more, and Add point is off", /32/.test(await said(page, "status")) && await page.locator(".cadd").isDisabled());
  b = await wave(page);
  await page.evaluate((q) => { window.__t.items[0].cuts = q; window.__t.render(); }, CROWD);
  await page.mouse.click(...at(b, 0.9));
  check("a click adds none, and an alert says at most 32", (await cuts(page)).length === 32 && /at most 32/.test(await said(page, "alert")), await said(page, "alert"));
  // two points a hair apart: the one chosen with the keyboard is the one a drag moves
  for (const k of [10, 11]) {
    await page.evaluate(() => { window.__t.items[0].cuts = [0, 32768, 33000]; window.__t.render(); });
    await page.locator(".cut").nth(k - 9).focus();
    const bx = await wave(page);
    await drag(page, at(bx, 32900 / 65536), at(bx, k === 10 ? 0.25 : 0.75));
    c = await cuts(page);
    check(`of two points a hair apart, a drag moves the one chosen (slice ${k - 8})`, k === 10 ? near(c[1], 16384, 400) && c[2] === 33000 :
      near(c[2], 49152, 400) && c[1] === 32768, c);
  }
  // with many points close together, each can be pressed right on its line
  await page.setViewportSize({ width: 375, height: 800 });
  await page.evaluate(() => { window.__t.items[0].cuts = Array.from({ length: 32 }, (_, k) => k * 2048); window.__t.render(); });
  b = await wave(page);
  const got = [];
  for (const k of [1, 7, 15, 30, 31]) { await page.mouse.click(...at(b, k / 32)); got.push(await focused(page)); }
  check("32 points at phone width: a press on a point's line chooses that one", same(got, [2, 8, 16, 31, 32].map((k) => `Slice ${k} start`)), got);
  await page.setViewportSize({ width: 1280, height: 900 });
  await page.evaluate(fill, 1000);                  // (64 samples are 6 % of it)
  await edit(page).click();
  check("a short sample: only the even slices that fit are offered", same(await page.locator(".ceven").evaluateAll((l) => l.map((e) => e.disabled)),
    [false, false, true, true]));
  b = await wave(page);
  await page.mouse.click(...at(b, 0.5));
  await page.mouse.click(...at(b, 0.54));
  check("a click too close to a point adds none, and an alert says so", (await cuts(page)).length === 2 && /no room/.test(await said(page, "alert")));
  await page.locator(".cut").nth(1).focus();
  await page.locator(".cadd").click();
  check("... the alert goes with the next change", await said(page, "alert") === "" && (await cuts(page)).length === 3);
  await page.evaluate(fill, 100);
  await edit(page).click();
  check("a sample too short for two slices: no Add point, no even slices", await page.locator(".cadd").isDisabled() &&
    await page.locator(".ceven:enabled").count() === 0 && await page.locator(".cplay").isEnabled());
  await page.evaluate(fill);                        // the new sample: 44100 samples, stored at 11025 at the lowest
  await edit(page, 1).click();
  await page.evaluate(() => { const it = window.__t.items[2]; it.cuts = [0, 32768]; window.__t.render(); });
  await page.locator(".cut").nth(1).focus();
  await page.keyboard.press("Home");
  c = await cuts(page, 2);
  const low = L.resampledLength(44100, 44100, 11025);
  const inks = await page.evaluate(() => { const cv = document.querySelector(".cutwave canvas"), root = getComputedStyle(document.documentElement);
    const px = (color) => { const g = new OffscreenCanvas(1, 1).getContext("2d"); g.fillStyle = color; g.fillRect(0, 0, 1, 1); return Array.from(g.getImageData(0, 0, 1, 1).data).join(); };
    return [Array.from(cv.getContext("2d").getImageData(cv.width >> 1, cv.height >> 1, 1, 1).data).join(), px(root.getPropertyValue("--accent"))]; });
  check("a new sample's waveform isn't the color of the point chosen", inks[0] !== inks[1], inks);
  await page.screenshot({ path: join(OUT, "new-light-1280.png") });
  check("a new sample's slices fit at the lowest rate it could be stored at", L.cutsValid(c, low) && L.cutAt(c[1], low) <= 66, c);

  console.log("playing");
  await page.locator(".cut").nth(1).focus();
  await page.locator(".cplay").click();
  a = await audio(page);
  let p = a.starts.at(-1);
  const st = L.cutAt(c[1], 44100);
  check("a new sample's slice: its own audio at its own rate", p.rate === 44100 && p.n === 44100 - st && near(p.data[100], 0.5 * Math.sin((st + 100) * 0.03), 1e-6));
  let stops = a.stops;
  await edit(page, 1).click();
  check("closing the panel stops it", (await audio(page)).stops === stops + 1);
  for (const [sr, isNew] of [[4000, false], [6000, true], [192000, true]]) {
    await page.evaluate(([rate, fresh]) => {
      const { userBank, keptOf } = window.__t.L, s = new Int16Array(rate).fill(1000);
      window.__t.set(fresh ? [{ name: "odd", x: new Float64Array(rate).fill(0.1), sr: rate, loop: null, root: 60, bars: 0, rate: null, isNew: true }] :
        keptOf(userBank([{ name: "low", s, root: 60, loop: null, bars: 0, rate }])));
    }, [sr, isNew]);
    await edit(page).click();
    await page.locator(".cplay").click();
    p = (await audio(page)).starts.at(-1);
    check(`${sr} Hz (${isNew ? "new" : "stored"}) plays at its own speed`, p.rate === sr && p.n === sr, [p.rate, p.n]);
  }
  for (const how of ["new", "start", "resume", "never"]) {
    await page.reload();
    await page.evaluate(fill);
    await edit(page).click();
    await page.evaluate((h) => { window.__audio.fail = h; }, how);
    await page.locator(".cplay").click();
    await page.waitForFunction(() => document.querySelector(".cuts [role=alert]").textContent !== "").catch(() => {});
    const t = await said(page, "alert");
    check(`audio that can't start (${how}): the panel says so`, /couldn't start/.test(t), t);
    a = await audio(page);
    check("... and nothing is left to sound later", a.stops === a.starts.length);
    await page.evaluate(() => { window.__audio.fail = null; });
    await page.locator(".cplay").click();
    await page.waitForTimeout(100);
    check("... pressed again once it can, it plays and the message goes", (await audio(page)).starts.length === a.starts.length + 1 && await said(page, "alert") === "");
  }
  check("... with no script error", !trouble.length, trouble.slice(0, 3));
  stops = (await audio(page)).stops;
  await page.evaluate(() => window.__t.busy(true));
  check("a read or a send stops it", (await audio(page)).stops === stops + 1);
  await page.evaluate(() => window.__t.busy(false));

  console.log("the list");
  await page.evaluate(fill);
  await edit(page).click();
  await page.locator('.ceven[data-n="4"]').click();
  await page.locator(".cut").nth(2).focus();
  await page.keyboard.press("ArrowRight");
  c = await cuts(page);
  await page.locator("#s0n").fill("loop");
  await page.locator("#s0n").press("Enter");
  check("a new name keeps the points and the panel", same(await cuts(page), c) && await page.evaluate(() => window.__t.items[0].name === "loop" && window.__t.open === 0 && window.__t.sel === 2));
  await page.locator("#s0n").fill("again");         // the name still being typed, then a press on the wave
  b = await wave(page);
  await page.mouse.click(...at(b, 0.1));
  check("a press on the wave with a name half typed: the name is kept, the points valid", await page.evaluate(() => window.__t.items[0].name) === "again" &&
    L.cutsValid(await cuts(page), 22050));
  await page.locator("#s0n").fill("more");
  await drag(page, at(b, 0.75), at(b, 0.8));
  check("... a drag too", await page.evaluate(() => window.__t.items[0].name) === "more" && L.cutsValid(await cuts(page), 22050));
  c = await cuts(page);
  await page.locator(".smp").first().locator(".dn").click();
  await page.locator(".smp").nth(1).locator(".dn").click();
  check("moved down twice: the points and the open panel go along", same(await cuts(page, 2), c) && await page.evaluate(() => window.__t.open) === 2 &&
    await page.locator(".smp").nth(2).locator(".cuts").count() === 1 && await edit(page, 1).getAttribute("aria-controls") === await page.locator(".cuts").getAttribute("id"));
  await page.locator(".smp").nth(2).locator(".root").selectOption("60");
  await page.locator(".smp").nth(2).locator(".bars").selectOption("2");
  await page.locator("#rate").selectOption("11025");
  check("so do a new root, loop and quality", same(await cuts(page, 2), c) && await page.locator(".cuts").count() === 1);
  await page.locator("#rate").selectOption("auto");
  await page.locator(".cut").nth(1).focus();
  await page.evaluate(() => window.__t.render());
  check("the list drawn again under it: the focus stays on the point", await focused(page) === "Slice 2 start");
  await page.locator(".cplay").focus();
  await page.evaluate(() => window.__t.render());
  check("... or on the button", await focused(page) === "Play slice 2");
  const wav = Buffer.alloc(44 + 8000);
  wav.write("RIFF", 0); wav.writeUInt32LE(36 + 8000, 4); wav.write("WAVEfmt ", 8); wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
  wav.writeUInt32LE(22050, 24); wav.writeUInt32LE(44100, 28); wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34); wav.write("data", 36); wav.writeUInt32LE(8000, 40);
  for (let i = 0; i < 4000; i++) wav.writeInt16LE(Math.round(9000 * Math.sin(i / 9)), 44 + 2 * i);
  const pickFile = async (name, buffer) => {
    const chooser = page.waitForEvent("filechooser");
    await page.locator(".smp").nth(2).locator(".rep").click();
    await (await chooser).setFiles({ name, mimeType: "application/octet-stream", buffer });
  };
  await pickFile("other.wav", wav);
  await page.waitForFunction(() => window.__t.items[2].name === "other");
  check("a new file in its place clears them, and the panel is on the new sample", await cuts(page, 2) === null &&
    await page.evaluate(() => window.__t.open === 2 && window.__t.sel === 0) && await page.locator(".cut").count() === 1);
  // a backup (.loom8: its header, no sections of its own, then LSMP): its samples bring their points
  const bank = L.userBank([{ name: "saved", s: new Int16Array(9000).fill(700), root: 60, loop: null, bars: 0, rate: 22050, cuts: [0, 20000, 50000] }]);
  const file = Buffer.alloc(20 + 12 + bank.length);
  file.write("LM8B", 0); file.write("LSMP", 20); file.writeUInt32LE(bank.length, 24); file.set(bank, 28); file.writeUInt32LE(L.crc32(bank), 28 + bank.length);
  await page.locator("#files").setInputFiles({ name: "my.loom8", mimeType: "application/octet-stream", buffer: file });
  await page.waitForFunction(() => window.__t.items.length === 4);
  check("a backup's sample brings its points", same(await cuts(page, 3), [0, 20000, 50000]) && (await edit(page, 2).textContent()).includes("(3)"));
  await page.locator(".smp").nth(2).locator(".del").click();
  check("the sample removed: its panel is gone", await page.locator(".cuts").count() === 0 && await page.evaluate(() => window.__t.open) === -1);

  console.log("busy");
  await page.evaluate(fill);
  await edit(page).click();
  await page.locator('.ceven[data-n="4"]').click();
  c = await cuts(page);
  await page.waitForTimeout(300);
  await page.evaluate(() => window.__t.busy(true));
  check("every control of the panel is off, and the points say so", await page.locator(".cuts button:enabled").count() === 0 &&
    await page.locator('.cut:not([aria-disabled="true"])').count() === 0);
  b = await wave(page);
  await page.mouse.click(...at(b, 0.1));
  await drag(page, at(b, 0.5), at(b, 0.6));
  await page.locator(".cut").nth(1).focus();
  for (const k of ["ArrowRight", "Shift+ArrowLeft", "Home", "End", "Delete", "Backspace"]) await page.keyboard.press(k);
  const plays = (await audio(page)).starts.length;
  await page.locator(".cuts button").evaluateAll((l) => l.forEach((e) => { e.disabled = false; e.click(); }));
  check("neither the mouse, the keys nor a late press changes or plays anything", same(await cuts(page), c) && (await audio(page)).starts.length === plays);
  await page.evaluate(() => window.__t.busy(false));
  b = await wave(page);
  await drag(page, at(b, 0.5), at(b, 0.55), { up: false });
  const mid = await cuts(page);
  await page.evaluate(() => window.__t.busy(true));
  await page.mouse.move(...at(b, 0.65), { steps: 4 });
  check("busy in the middle of a drag: the point stays where it was then", !same(mid, c) && same(await cuts(page), mid));
  await page.evaluate(() => window.__t.busy(false));
  await page.mouse.move(...at(b, 0.6), { steps: 4 });
  await page.mouse.up();
  check("... and letting go, after it, neither moves it nor adds one", same(await cuts(page), mid));
  await drag(page, at(b, 0.25), at(b, 0.3));
  check("... and the next drag works", near((await cuts(page))[1], 19660, 250));
  b = await wave(page);
  await drag(page, at(b, 0.75), at(b, 0.8), { up: false });
  c = await cuts(page);
  await page.keyboard.press("Delete");
  await page.keyboard.press("ArrowLeft");
  await page.locator(".cclr").evaluate((e) => e.click());
  check("in a drag, keys and buttons change nothing", same(await cuts(page), c));
  await page.mouse.up();

  console.log("Send and Discard");
  await page.evaluate(fill);
  await page.evaluate(() => { window.__t.items.pop(); window.__t.render(); });   // (as on the FM-1: nothing to send)
  check("nothing changed: Send is off", await send.isDisabled());
  await edit(page).click();
  check("opening the panel is no change", await send.isDisabled() && !await page.evaluate(() => window.__t.changed()));
  await page.locator('.ceven[data-n="4"]').click();
  await page.waitForTimeout(350);
  check("points alone are a change: Send is on, Discard shown", await send.isEnabled() && await page.locator("#discard").isVisible());
  await page.locator(".cut").nth(2).focus();
  // the last edit and Send in one go, long before the delay is over
  c = await page.evaluate(() => {
    document.activeElement.dispatchEvent(new KeyboardEvent("keydown", { key: "ArrowRight", shiftKey: true, bubbles: true, cancelable: true }));
    const sent = [...window.__t.items[0].cuts];
    document.getElementById("send").click();
    return sent;
  });
  check("(the last edit moved a point)", c[2] > 33000, c);
  await page.waitForFunction(() => document.getElementById("status").textContent.startsWith("Done"));
  const dev = await page.evaluate(() => window.__t.L.keptOf(window.__t.fm1.bank).map((x) => ({ cuts: x.cuts, adpcm: Array.from(x.adpcm) })));
  check("Send within the delay writes the newest points and the stored audio as it was", same(dev[0].cuts, c) && same(dev[0].adpcm, stored));
  check("... read back, they are the page's, and there's nothing to send", same(await cuts(page), c) && await send.isDisabled() &&
    (await edit(page).textContent()).includes("(4)"));
  if (!await page.locator(".cuts").count()) await edit(page).click();
  await page.locator(".cut").nth(1).focus();
  await page.evaluate(() => {
    document.activeElement.dispatchEvent(new KeyboardEvent("keydown", { key: "ArrowRight", shiftKey: true, bubbles: true, cancelable: true }));
    document.getElementById("discard").hidden = false;
    document.getElementById("discard").click();
  });
  await page.waitForFunction(() => document.getElementById("status").textContent.startsWith("Read "));
  await page.waitForFunction(() => !document.getElementById("rate").disabled);
  feet = await page.evaluate(() => window.__t.feet);
  await page.waitForTimeout(400);
  check("Discard within the delay: the FM-1's points, nothing to send, and no plan comes after it", same(await cuts(page), c) &&
    await send.isDisabled() && await page.evaluate(() => window.__t.feet) === feet);
  // the points edited, then Send, with a plan that can't be made: nothing may be sent (no plan was "erase")
  if (!await page.locator(".cuts").count()) await edit(page).click();
  await page.locator(".cadd").click();
  await page.waitForTimeout(350);
  const before = await page.evaluate(() => { window.__t.fm1.log = []; return Array.from(window.__t.fm1.bank); });
  await page.evaluate(() => { window.__t.items[0].cuts = [0, 10, 40000]; document.getElementById("send").click(); });
  await page.waitForTimeout(350);
  check("points that can't be sent, Send pressed before the page has noticed: nothing is sent or erased", await page.evaluate(() =>
    window.__t.fm1.log.length === 0) && same(await page.evaluate(() => window.__t.fm1.bank && Array.from(window.__t.fm1.bank)), before));
  const room = await page.locator("#room").textContent();
  check("the page names the sample and says what to do, not that it's too much", room.includes("beat") && !/Too much|undefined|null/.test(room) &&
    /remove/i.test(room) && await send.isDisabled() && await page.locator("#discard").isVisible(), room);
  check("... the points are still there, as they were", same(await cuts(page), [0, 10, 40000]));
  console.log(`       "${room}"`);
  await page.locator(".cut").nth(1).focus();
  await page.keyboard.press("Delete");
  await page.waitForTimeout(350);
  check("... the short slice removed: Send is on again", await send.isEnabled() && !/bad/.test(await page.locator("#room").getAttribute("class") || ""));

  console.log("LOOM-8's sounds");
  await page.evaluate(() => {
    const { userBank, keptOf } = window.__t.L, mk = (n, f) => Int16Array.from({ length: n }, (_, i) => 9000 * Math.sin(i * f));
    window.__t.set(keptOf(userBank([{ name: "tight", s: mk(6000, 0.1), root: 60, loop: null, bars: 0, rate: 22050, cuts: [0, 720, 30000] },
      { name: "long", s: mk(225000, 0.02), root: 60, loop: null, bars: 4, rate: 22050, cuts: [0, 20000, 40000] }])));
  });
  await edit(page, 1).click();
  await page.locator(".cut").nth(2).focus();
  await page.locator("#factory").click();
  await page.waitForFunction(() => !!window.__t.items[1].s);
  check("samples made smaller: the points stay, the panel is open on the same sample and slice", same(await cuts(page, 1), [0, 20000, 40000]) &&
    await page.evaluate(() => window.__t.open === 1 && window.__t.sel === 2));
  check("... one whose slice would be too short is as it was", same(await cuts(page), [0, 720, 30000]) && await page.evaluate(() => window.__t.items[0].rate === 22050));
  await page.locator(".cut").nth(2).focus();
  await page.keyboard.press("ArrowLeft");
  await page.locator(".cplay").click();
  p = (await audio(page)).starts.at(-1);
  c = await cuts(page, 1);
  const smaller = await page.evaluate(() => [window.__t.items[1].rate, window.__t.items[1].s.length]);
  check("... and it's edited and played at its new rate", c[2] < 40000 && p.rate === smaller[0] && p.n === smaller[1] - L.cutAt(c[2], smaller[1]), [c, p.rate, p.n]);

  console.log("quality and size (issue 66)");
  await page.evaluate(() => {
    const { userBank, keptOf } = window.__t.L, mk = (n, f) => Int16Array.from({ length: n }, (_, i) => 9000 * Math.sin(i * f));
    window.__t.set(keptOf(userBank([{ name: "tight", s: mk(6000, 0.1), root: 60, loop: null, bars: 0, rate: 22050, cuts: [0, 720, 30000] },
      { name: "long", s: mk(44100, 0.02), root: 60, loop: null, bars: 0, rate: 22050, cuts: [0, 20000, 40000] }])));
    window.__t.items.push({ name: "tone", x: Float64Array.from({ length: 44100 }, (_, i) => 0.5 * Math.sin(i * 0.05)), sr: 44100,
      loop: null, root: 60, rootSet: false, bars: 0, rate: null, file: "tone.wav", isNew: true });
    window.__keep = window.__t.items[1];
    window.__t.render();
  });
  const facts = (k) => page.locator(".smp").nth(k).locator(".facts").textContent();
  check("each sample says its size in KB", (await facts(1)).trim().endsWith(`· ${Math.round(L.sampleBytes(44100, 3) / 1024)} KB`) && /KB/.test(await facts(0)), await facts(1));
  const opts = (k) => page.locator(".smp").nth(k).locator("select.q option").evaluateAll((os) => os.map((o) => [o.value, o.disabled]));
  check("a kept sample's quality: as it is or lower", same(await opts(1), [["22050", false], ["16000", false], ["11025", false]]), await opts(1));
  check("... lower only while its slices stay long enough", same((await opts(0)).find((o) => o[0] === "11025"), ["11025", true]), await opts(0));
  check("a new sample's quality: auto or any rate", same((await opts(2)).map((o) => o[0]), ["auto", "32000", "22050", "16000", "11025"]), await opts(2));
  await page.locator(".smp").nth(1).locator("select.q").selectOption("16000");
  check("a kept sample lowered: the same item (kits keep it), at 16 kHz, its points kept", await page.evaluate(() =>
    window.__t.items[1] === window.__keep && window.__keep.rate === 16000 && !!window.__keep.s && JSON.stringify(window.__keep.cuts) === "[0,20000,40000]"));
  check("... the row says it", /16 kHz/.test(await facts(1)) && /smaller/.test(await facts(1)), await facts(1));
  await page.locator(".smp").nth(1).locator("select.q").selectOption("11025");
  check("... lower again from the stored sample, not from 16 kHz", await page.evaluate(() => window.__keep.rate === 11025 &&
    window.__keep.orig && window.__keep.orig.rate === 22050));
  await page.locator(".smp").nth(1).locator("select.q").selectOption("22050");
  check("... and back as it is: unchanged, nothing to send", await page.evaluate(() => !!window.__keep.adpcm && !window.__keep.s &&
    !window.__keep.orig && window.__keep.rate === 22050));
  await page.locator(".smp").nth(2).locator("select.q").selectOption("11025");
  check("a new sample at its own rate while the bank's is auto", /· 11 kHz ·/.test(await facts(2)) && await page.evaluate(() => window.__t.items[2].rate === 11025), await facts(2));
  await page.locator(".smp").nth(1).locator("select.q").selectOption("16000");
  await page.locator("#send").click();
  await page.waitForFunction(() => !window.__t.working);
  check("Send writes both at their rates", await page.evaluate(() => {
    const k = window.__t.L.keptOf(window.__t.fm1.bank);
    return k.length === 3 && k[1].rate === 16000 && k[2].rate === 11025 && k[0].rate === 22050;
  }), await page.evaluate(() => window.__t.fm1.bank && window.__t.L.keptOf(window.__t.fm1.bank).map((q) => q.rate)));

  console.log("speed");
  await page.evaluate(() => {
    window.__t.set([]);
    const x = Float64Array.from({ length: 18 * 44100 }, (_, i) => 0.6 * Math.sin(i * 0.05) + 0.2 * Math.sin(i * 1.7));
    window.__t.items.push({ name: "long", x, sr: 44100, loop: null, root: 60, bars: 0, rate: null, isNew: true });
    window.__t.render();
  });
  await edit(page).click();
  await page.locator('.ceven[data-n="32"]').click();
  const times = await page.evaluate(() => Array.from({ length: 6 }, () => window.__t.time()));
  console.log(`       an 18 s new sample, planned: ${times.map((t) => t.toFixed(0)).join(", ")} ms`);
  check("an 18 s new sample is planned again in under 150 ms", Math.min(...times) < 150);
  b = await wave(page);
  await page.evaluate(() => { window.__long = 0; new PerformanceObserver((l) => { window.__long += l.getEntries().length; }).observe({ entryTypes: ["longtask"] }); });
  await drag(page, at(b, 1 / 32), at(b, 1.5 / 32), { up: false, steps: 30 });
  await page.waitForTimeout(100);
  check("no long task while one of its points is dragged", await page.evaluate(() => window.__long) === 0 && (await cuts(page))[1] > 2500);
  await page.mouse.up();
  await page.context().close();

  console.log("touch, 375 px");
  page = await open({ viewport: { width: 375, height: 700 }, hasTouch: true, isMobile: true, deviceScaleFactor: 3 });
  await edit(page).tap();
  b = await wave(page);
  await page.touchscreen.tap(...at(b, 0.5));
  c = await cuts(page);
  check("a tap adds a point", c && c.length === 2 && near(c[1], 32768, 250), c);
  const cdp = await page.context().newCDPSession(page);
  const touch = (type, ...pts) => cdp.send("Input.dispatchTouchEvent", { type, touchPoints: pts.map(([x, y], id) => ({ x, y, id })) });
  const slide = async (from, to, other = null) => {
    await touch("touchStart", from);
    for (let k = 1; k <= 10; k++) {
      await touch("touchMove", from.map((q, i) => q + (to[i] - q) * k / 10));
      await page.waitForTimeout(16);
    }
    if (other) {
      await touch("touchStart", to, other);
      await page.waitForTimeout(50);
      await touch("touchMove", to, other.map((q) => q + 10));
      await touch("touchEnd", to);
      await page.waitForTimeout(50);
    }
    await touch("touchEnd");
    await page.waitForTimeout(50);
  };
  const top = () => page.evaluate(() => Math.round(window.scrollY));
  let y0 = await top();
  await slide(at(b, 0.5), at(b, 0.75, 0.1));
  c = await cuts(page);
  check("a finger drags it, and the page doesn't scroll", c.length === 2 && near(c[1], 49152, 500) && await top() === y0, c);
  await slide(at(b, 0.75), at(b, 0.6), at(b, 0.3));
  c = await cuts(page);
  check("a second finger during a drag adds and moves nothing", c.length === 2 && near(c[1], 0.6 * 65536, 600), c);
  b = await wave(page);
  y0 = await top();
  await slide(at(b, 0.25, 0.9), [b.x + b.width * 0.25, b.y - 120]);
  await page.waitForTimeout(400);
  check("a finger on the wave scrolls the page, and adds no point", await top() > y0 + 60 && (await cuts(page)).length === 2, [y0, await top()]);
  check("no sideways scroll", await page.evaluate(() => document.documentElement.scrollWidth) <= 375);
  check("each point can be pressed across 24 px", await page.locator(".cut").evaluateAll((l) => l.every((e) => e.getBoundingClientRect().width >= 24)));
  check("every button of the panel is at least 24 px", await page.locator(".cuts button, .ced").evaluateAll((l) =>
    l.every((e) => { const r = e.getBoundingClientRect(); return r.width >= 24 && r.height >= 24; })));
  await page.context().close();

  console.log("the layout, the checker and the screenshots");
  const FIVE = [0, 9000, 21000, 34500, 52000];
  for (const width of [1280, 375, 320]) for (const colorScheme of ["light", "dark"]) {
    page = await open({ viewport: { width, height: 1000 }, colorScheme, deviceScaleFactor: 2 });
    await edit(page).click();
    const places = () => page.evaluate(() => [...document.querySelectorAll(".cuts button, .cutwave, .cuts p, .ced, .opts label, .smp, #add, #send")].map((e) => {
      const r = e.getBoundingClientRect();
      return [e.className || e.id, r.left + scrollX, r.top + scrollY, r.width, r.height].join(" ");
    }));
    const first = await places(), moved = new Set();
    const still = async () => { (await places()).forEach((q, i) => { if (q !== first[i] && !q.startsWith("quiet cplay")) moved.add(`${first[i]} -> ${q}`); }); };
    await page.locator(".cadd").click(); await still();
    await page.keyboard.press("Shift+ArrowRight"); await still();
    await page.locator('.ceven[data-n="32"]').click(); await still();
    await page.evaluate((q) => { window.__t.items[0].cuts = q; window.__t.render(); }, CROWD); await still();
    for (let k = 0; k < 31; k++) { await page.locator(".cut.sel").press("ArrowDown"); if (k % 10 === 0 || k === 30) await still(); }
    { const q = await wave(page); await page.mouse.click(...at(q, 0.9)); }
    check(`${width} px, ${colorScheme}: (the alert shows)`, /at most 32/.test(await said(page, "alert"))); await still();
    await page.evaluate(() => { window.__audio.fail = "new"; });
    await page.locator(".cplay").click();
    check(`${width} px, ${colorScheme}: (the message about the sound shows)`, /couldn't start/.test(await said(page, "alert"))); await still();
    await page.evaluate(() => { window.__audio.fail = null; });
    await page.waitForTimeout(350); await still();
    await page.locator(".cdel").click(); await still();
    await page.locator(".cclr").click(); await still();
    await page.evaluate(() => { window.__t.busy(true); }); await still();
    await page.evaluate(() => { window.__t.busy(false); }); await still();
    check(`${width} px, ${colorScheme}: nothing moves while the points change`, moved.size === 0, [...moved].slice(0, 4));
    check(`${width} px, ${colorScheme}: no sideways scroll`, await page.evaluate(() => document.documentElement.scrollWidth) <= width);
    for (const [name, pts, sel] of [["5", FIVE, 2], ["32", L.evenCuts(32, 22050), 9], ["none", null, 0]]) {
      await page.evaluate((q) => { window.__t.items[0].cuts = q; window.__t.render(); }, pts);
      if (name === "5") await page.locator(".cut").nth(sel).focus();
      else if (pts) { const q = await wave(page); await page.mouse.click(...at(q, sel / 32)); }
      if (name === "5") await page.locator(".cadd").hover();
      await page.addScriptTag({ content: AXE });
      const r = await page.evaluate(async () => (await window.axe.run(document, { runOnly: { type: "tag",
        values: ["wcag2a", "wcag2aa", "wcag21a", "wcag21aa", "wcag22aa", "best-practice"] } })).violations.map((q) => [q.id, q.impact, q.nodes.map((n) => n.target.join(" "))]));
      const serious = r.filter((q) => q[1] === "serious" || q[1] === "critical");
      check(`${width} px, ${colorScheme}, ${name === "none" ? "no points" : `${name} slices`}: axe finds nothing serious`, !serious.length, serious);
      for (const q of r) if (!serious.includes(q)) console.log(`       axe, ${q[1]}: ${JSON.stringify(q)}`);
      await page.evaluate(() => document.querySelector(".smp").scrollIntoView());
      await page.screenshot({ path: join(OUT, `panel-${name}-${colorScheme}-${width}.png`) });
    }
    await page.context().close();
  }
  await failures();
  await late();
  await reconnect();
  check("no script error, no console error, no other host asked", !trouble.length, trouble.slice(0, 5));
}

try { await main(); } catch (e) {
  bad++;
  console.log(`  FAIL the test stopped: ${e.stack || e}`);
  if (trouble.length) console.log(trouble.slice(0, 5).join("\n"));
} finally {
  if (browser) await browser.close();
  server.close();
}
console.log(bad ? "SLICES PAGE FAILED" : "slices page: every check passed");
process.exit(bad ? 1 : 0);
