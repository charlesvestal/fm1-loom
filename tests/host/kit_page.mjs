// SPDX-License-Identifier: MPL-2.0
// The samples page's kit maker (app/web/samples/index.html, kit.js) in a headless Chrome, against a stand-in FM-1 in
// the page (answering as samples.c does): connect, the keys as the kit to start from has them, a drum model, one of
// LOOM-8's sounds and a new file on three keys, a name, Save: the samples sent first, then the kit (KIT_PUT) into the
// first empty user kit, each key as chosen; a user kit to start from (KIT_GET); the layout at 375 px, axe.
// Silent and offline, as tests/host/slices_page.mjs: no audio, no MIDI, no other hosts. Screenshots in build/kit_page/.
//   node tests/host/kit_page.mjs [PYTHON]     (Playwright and axe-core: ../fm1-reader/tools/a11y; without: skipped)
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { dirname, extname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { keyOf, setModel } from "../../app/web/samples/kit.js";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");
const PY = process.argv[2] || process.env.PYTHON || "python3";
const A11Y = resolve(ROOT, "../fm1-reader/tools/a11y");
if (!existsSync(join(A11Y, "node_modules/playwright")) || !existsSync(join(A11Y, "node_modules/axe-core"))) {
  console.log("  skip kit-page (no Playwright and axe-core in ../fm1-reader/tools/a11y)");
  process.exit(0);
}
const need = createRequire(join(A11Y, "package.json"));
const { chromium } = need("playwright");
const AXE = readFileSync(need.resolve("axe-core/axe.min.js"), "utf8");
const D = JSON.parse(readFileSync(join(ROOT, "app/web/samples/kitdata.json"), "utf8"));

let bad = 0;
const check = (what, ok, saw) => {
  console.log(`  ${ok ? "ok  " : "FAIL"} ${what}${ok || saw === undefined ? "" : ` (${JSON.stringify(saw)})`}`);
  if (!ok) bad++;
};
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

// ---- the page, as tools/make_pages.py makes it
const OUT = join(ROOT, "build/kit_page");
rmSync(OUT, { recursive: true, force: true });
mkdirSync(join(OUT, "samples"), { recursive: true });
execFileSync(PY, ["-c", `
import sys
from pathlib import Path
sys.path.insert(0, "tools")
import make_pages as m, gen_samples, sampleio
d = Path("app/web/samples")
page = (d / "index.html").read_text(encoding="utf-8")
lib = m.base_site.ports_js() + "\\n" + m.strip_module((d / "loom_samples.js").read_text(encoding="utf-8")) + "\\n" + "\\n".join(
    m.strip_module(Path("app/web", f).read_text(encoding="utf-8")) for f in ("presets/presets.js", "samples/kit.js"))
out = Path("build/kit_page/samples")
(out / "index.html").write_text(m.dress(page.replace("/*LIB*/", lib), "samples/"), encoding="utf-8")
(out / "factory.bin").write_bytes(sampleio.user_bank(gen_samples.factory_set()))
(out / "kitdata.json").write_bytes((d / "kitdata.json").read_bytes())
`], { cwd: ROOT, stdio: ["ignore", "ignore", "inherit"] });

// the stand-in: a bank (one sample of the user's, "beat"), eight user kits (K1 "Old" as Loom with key 1 on the conga), and
// what it was sent
const HOOK = `
{ const fm1 = { bank: null, next: null, log: [], kits: Array(8).fill(null), fmt: Array(8).fill(0),
    async req(cmd, a) {
      this.log.push(cmd);
      const off = a[1] | a[2] << 7 | a[3] << 14;
      if (cmd === 15) return [2, 0, 0, 0, 0, this.bank ? this.bank[6] : 0, 0, 0];
      if (cmd === 17) return [0, 0, 0, 0, 0, ...pack7(this.bank.slice(off, off + (a[4] | a[5] << 7)))];
      if (cmd === 11) { this.bank = null; this.next = new Uint8Array(BANK_SIZE); }
      if (cmd === 12) this.next.set(unpack7(a.slice(4)), off);
      if (cmd === 16) this.next.set(unpack7(a.slice(2)), a[1] * PART);
      if (cmd === 13) this.bank = this.next;
      if (cmd === 14) this.bank = null;
      if (cmd === KIT_NAMES) {
        const out = [8];
        for (const k of this.kits) { if (k) for (let i = 0; i < 11 && k[i]; i++) out.push(k[i]); out.push(0); }
        return out;
      }
      if (cmd === KIT_GET) return this.kits[a[0]] ? [a[0], 0, this.fmt[a[0]] & 127, this.fmt[a[0]] >> 7, ...packBytes([...this.kits[a[0]]])] : [a[0], 1];
      if (cmd === KIT_PUT) { this.kits[a[0]] = Uint8Array.from(packUnpack(a.slice(3))); this.fmt[a[0]] = a[1] | a[2] << 7; return [a[0], 0]; }
      return [0, 0];
    },
    retry(cmd, a) { return this.req(cmd, a); } };
  connect = async () => fm1;
  window.__t = { fm1, get working() { return busy; }, get items() { return items; }, get K() { return K; },
    L: { userBank, keptOf } };
}`;
const END = "\nrender();\n</script>";
const TYPES = { ".html": "text/html; charset=utf-8", ".bin": "application/octet-stream", ".json": "application/json" };
const built = readFileSync(join(OUT, "samples/index.html"), "utf8");
if (built.split(END).length !== 2) { console.log("  FAIL the hook's place is in the page once"); process.exit(1); }
const server = createServer((q, r) => {
  const p = q.url.split("?")[0].replace(/\/$/, "/index.html"), f = join(OUT, p);
  if (!f.startsWith(OUT) || !existsSync(f)) { r.writeHead(p === "/favicon.ico" ? 204 : 404); r.end(); return; }
  r.writeHead(200, { "Content-Type": TYPES[extname(f)] || "application/octet-stream" });
  r.end(extname(f) === ".html" ? built.replace(END, () => `\nrender();${HOOK}\n</script>`) : readFileSync(f));
});
function stubs() {
  navigator.requestMIDIAccess = () => Promise.reject(new Error("no MIDI in this test"));
  window.AudioContext = window.webkitAudioContext = class { constructor() { throw new Error("no audio in this test"); } };
}
function wavFile(n = 4000) {                         // a short 16 kHz mono WAV
  const w = Buffer.alloc(44 + 2 * n);
  w.write("RIFF", 0); w.writeUInt32LE(36 + 2 * n, 4); w.write("WAVEfmt ", 8); w.writeUInt32LE(16, 16);
  w.writeUInt16LE(1, 20); w.writeUInt16LE(1, 22); w.writeUInt32LE(16000, 24); w.writeUInt32LE(32000, 28);
  w.writeUInt16LE(2, 32); w.writeUInt16LE(16, 34); w.write("data", 36); w.writeUInt32LE(2 * n, 40);
  for (let i = 0; i < n; i++) w.writeInt16LE(Math.round(12000 * Math.sin(i * 0.2) * (1 - i / n)), 44 + 2 * i);
  return { name: "Umami_Rim.wav", mimeType: "audio/wav", buffer: w };
}

let browser = null, base = "";
const trouble = [];
const idle = (page) => page.waitForFunction(() => !window.__t.working);
const told = async (page) => `${await page.locator("#status").textContent()}${await page.locator("#alert").textContent()}`;
async function open(width = 1280, scheme = "light") {
  const ctx = await browser.newContext({ viewport: { width, height: 900 }, colorScheme: scheme });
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
  await page.waitForFunction(() => window.__t && window.__t.K);
  const old = Array.from(setModel(D, Uint8Array.from(D.kits[0].img), 0, D.models.findIndex((m) => m.name === "conga")));
  "Old".split("").forEach((c, i) => { old[i] = c.charCodeAt(0); });
  old.fill(0, 3, D.name_len);
  await page.evaluate((o) => {
    const { userBank, keptOf } = window.__t.L, s = new Int16Array(8000).map((_, i) => 9000 * Math.sin(i * 0.1));
    window.__t.fm1.bank = userBank([{ name: "beat", s, root: 60, loop: null, bars: 0, rate: 16000 }]);
    window.__t.fm1.kits[0] = Uint8Array.from(o);
    window.__t.fm1.fmt[0] = window.__t.K.format;
  }, old);
  await page.locator("#connect").click();
  await idle(page);
  return page;
}
async function axe(page, what) {
  await page.addScriptTag({ content: AXE });
  const v = await page.evaluate(async () => (await window.axe.run(document, { resultTypes: ["violations"] })).violations
    .filter((x) => x.impact === "serious" || x.impact === "critical").map((x) => [x.id, x.nodes.map((n) => n.target.join(" "))]));
  check(`${what}: axe finds nothing serious`, !v.length, v);
}

async function main() {
  await new Promise((go) => server.listen(0, "127.0.0.1", go));
  base = `http://127.0.0.1:${server.address().port}/`;
  browser = await chromium.launch();
  const M = (n) => D.models.findIndex((m) => m.name === n), S = (n) => D.samples.indexOf(n);
  {
    const page = await open();
    check("after Connect: eleven keys, starting from Loom, named My kit", await page.locator("#kit .key").count() === 11 &&
      await page.locator("#kitfrom").inputValue() === "f0" && await page.locator("#kitname").inputValue() === "My kit");
    check("... K1 holds Old, so the kit goes to K2, the first empty one", await page.locator("#kitslot").inputValue() === "1" &&
      /replaces Old/.test(await page.locator("#kitslot option").first().textContent()));
    check("... black key 1 is Loom's kick model", await page.locator("#kit select").first().inputValue() === `m${M("kick")}`);
    check("... the user's sample is a choice", await page.locator(`#kit select >> nth=0 >> option[value="u0"]`).textContent() === "user 1: beat");
    await page.locator("#kit select").nth(0).selectOption(`m${M("909 kick")}`);
    await page.locator("#kit select").nth(1).selectOption(`f${S("piano")}`);
    const chooser = page.waitForEvent("filechooser");
    await page.locator("#kit .key").nth(2).locator("button").click();
    await (await chooser).setFiles(wavFile());
    await page.waitForFunction(() => window.__t.items.length === 2);
    check("a new file on black key 3: added to the list as user 2, and on the key", await page.locator("#kit select").nth(2).inputValue() === "u1" &&
      /umami rim/.test(await page.locator("#kit select").nth(2).locator("option:checked").textContent()) && /black key 3/.test(await told(page)), await told(page));
    check("... the three keys set are marked", await page.locator("#kit .key.changed").count() === 3);
    await page.locator("#kitname").fill("Umami");
    await page.screenshot({ path: join(OUT, "kit_1280.png"), fullPage: true });
    await axe(page, "1280 px, a kit being made");
    await page.evaluate(() => { window.__t.fm1.log = []; });
    await page.locator("#kitsend").click();
    await idle(page);
    const log = await page.evaluate(() => window.__t.fm1.log);
    check("Save: the samples sent first (the new one), then the kit", log.includes(13) && log.indexOf(31) > log.lastIndexOf(13), log);
    const img = await page.evaluate(() => Array.from(window.__t.fm1.kits[1] || []));
    const k = (i) => (img.length ? keyOf(D, img, i) : {});
    check("... K2 holds it, named Umami", img.length === D.kit_len && String.fromCharCode(...img.slice(0, 5)) === "Umami" && img[5] === 0);
    check("... black key 1 the 909 kick, at its own knobs", k(0).model === M("909 kick") && same(k(0).k, D.models[M("909 kick")].def));
    check("... black key 2 the piano", k(1).model === D.sample_model && k(1).k[0] === S("piano"));
    check("... black key 3 the new sample, user 2", k(2).model === D.sample_model && k(2).k[0] === D.nfact + 1);
    check("... the other keys as Loom has them", [3, 4, 5, 6, 7, 8, 9, 10].every((i) => same(k(i), keyOf(D, D.kits[0].img, i))));
    check("... it says where and how to load it", /Saved Umami to K2/.test(await told(page)) && /KIT row/.test(await told(page)), await told(page));
    check("... and the slot list has it", /K2 \(replaces Umami\)/.test(await page.locator("#kitslot").textContent()));
    await page.locator("#kitfrom").selectOption("u0");
    await idle(page);
    check("start from K1, Old: its name, and black key 1 its conga", await page.locator("#kitname").inputValue() === "Old" &&
      await page.locator("#kit select").first().inputValue() === `m${M("conga")}`, await page.locator("#kit select").first().inputValue());
    await page.context().close();
  }
  for (const scheme of ["light", "dark"]) {
    const page = await open(375, scheme);
    const wide = await page.evaluate(() => document.documentElement.scrollWidth);
    check(`375 px, ${scheme}: no sideways scroll`, wide <= 375, wide);
    await page.screenshot({ path: join(OUT, `kit_375_${scheme}.png`), fullPage: true });
    await axe(page, `375 px, ${scheme}`);
    await page.context().close();
  }
  check("no errors in the page and no other hosts asked", !trouble.length, trouble);
}
try { await main(); } catch (e) { check(`the test stopped: ${e.message}`, false); }
if (browser) await browser.close();
server.close();
if (bad) { console.log("KIT PAGE FAILED"); process.exit(1); }
console.log("kit page: every check passed");
