// SPDX-License-Identifier: MPL-2.0
// The installer's steps for LOOM-8 (app/web/install_app.js on app/web/samples/loom_samples.js, assembled as
// tools/make_pages.py assembles them for fm1-base's web/installer.html APP) against a simulated FM-1 on a Web MIDI
// shaped port, speaking app/samples.c's commands (PING 25, SINFO 15, READ 17, BEGIN 11, WRITE 12, HDR 16, END 13):
//   1. an old LOOM-8's bank (version 2) with room: nothing asked; after, the user's samples first, kept byte for byte
//      (their checkpoints every 128), then the factory set, marked; user 1 and 2 still theirs
//   2. no room as they are: asked; "Make room": the 32 kHz one put at 22 kHz, the other kept; it all fits
//   3. no room even at 11 kHz: asked, "Install without them": nothing sent
//   4. no LOOM-8 answering before (another firmware, or an old one): looked at after, from the one installed
//   5. a bank with none of the user's samples: the breaks and the set, once; nothing asked, nothing sent again; the set
//      alone when the breaks can't be fetched, and they come with the next install; "Cancel" before: the install stops (false)
//   6. a bank from 0.18 (made for 216 KB) too full for 0.19's 200 KB, the set in it: asked; "Make room": the 32 kHz
//      sample at 22 kHz, the set kept; "Install without my samples": the set alone
//   8. a bank that can't be read (before, after or both): nothing is written, and it says so; a good read after a
//      failed one, and a really empty bank, get the set
//   9. readBank: only a count of 0 is an empty bank; every bank a LOOM-8 since 0.5 plays is read (version 2, 0.18's
//      216 KB over its three windows, the same one seen by 0.19), and a damaged one is an error
//  10. LOOM-8 SD's installer (app/web/install_card.js, assembled by tools/make_pages.py card_js) from a standard LOOM-8:
//      its probe for a card build is not answered, and its first step still ends in seconds (it waited a stat's 300 s)
//  13. the Sampler onto the m-card, never over a newer one
//  11. LOOM-8 SD installed on an FM-1 with no m-card: after offers a USB drive; "Choose the drive": LOOM-8's sounds
//      go to the drive picked on the computer (base/tests/fake_drive.mjs), and it says to set USB PORT to host;
//      "Not now": an error that names both ways
//   node tests/host/install_web.mjs [PYTHON]
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

const PY = process.argv[2] || process.env.PYTHON || "python3";
const strip = (src) => src.replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const PORTS = strip(readFileSync("base/web/fm1ports.js", "utf8"));   // (inlined before them in the page: make_pages.py /*LIB*/)
const LIB = strip(readFileSync("app/web/samples/loom_samples.js", "utf8"));
const APP = new Function(PORTS + "\n" + LIB + "\n" + readFileSync("app/web/install_app.js", "utf8") + "\nreturn { before, after };")();
const L = new Function(LIB + "\nreturn { BANK_HDR, BANK_SIZE, BLK, BLK_V2, HDR_USED, NFENT, E_FACTORY, userBank, " +
  "pack7, unpack7, crc32, parseHeader, keptOf, isFactory, sampleBytes, readBank };")();

// the factory set and the breaks as the site publishes them (samples/factory.bin, breaks.bin): fetch() answers them
const [FACTORY, PACK] = ["factory_set", "breaks"].map((set) => new Uint8Array(execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools")
import gen_samples, sampleio
sys.stdout.buffer.write(sampleio.user_bank(gen_samples.${set}()))`], { maxBuffer: 1 << 24 })));
const BREAKS = ["classic", "heat", "choke", "ecstasy"];
let noBreaks = false;                                // (the site's breaks.bin doesn't come)
globalThis.fetch = async (url) => {
  const f = /factory\.bin$/.test(url) ? FACTORY : /breaks\.bin$/.test(url) && !noBreaks ? PACK : null;
  return { ok: !!f, status: f ? 200 : 404, arrayBuffer: async () => f.buffer.slice(0) };
};

let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);

// a simulated FM-1 behind a Web MIDI port pair: the bank (virtual offsets), samples.c's answers; quiet: not LOOM-8
class Fake {
  constructor(img) {
    this.bank = new Uint8Array(Math.max(L.BANK_SIZE, img ? img.length : 0)).fill(0xFF);   // (0.18's bank: 216 KB)
    if (img) this.bank.set(img);
    this.cmds = [];                                  // every command of samples.c's it was sent
    this.trouble = null;                             // what goes wrong with a read (see answer)
    this.quiet = false; this.sent = 0; this.open = false; this.hdr = null;
    const self = this;
    this.ears = new Set();
    this.input = { name: "LOOM-8 FM-1", state: "connected", open: async () => {}, onmidimessage: null,
      addEventListener: (t, f) => this.ears.add(f), removeEventListener: (t, f) => this.ears.delete(f) };
    this.output = { name: "LOOM-8 FM-1", state: "connected", open: async () => {}, send(d) { self.recv(d); } };
    this.midi = { inputs: new Map([["i", this.input]]), outputs: new Map([["o", this.output]]) };
  }
  count() { const h = L.parseHeader(this.bank.subarray(0, L.BANK_HDR)); return h ? h.count : 0; }
  image() { const h = L.parseHeader(this.bank.subarray(0, L.BANK_HDR)); return this.bank.slice(0, L.BANK_HDR + h.dataLen); }
  recv(d) {
    if (this.quiet) return;
    if (d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x52) {          // the screen reader's HELLO: answered with its name
      if (d[4] === 1) setTimeout(() => { for (const f of this.ears) f({ data: Uint8Array.from([0xF0, 0x7D, 0x53, 0x52, 1, 1, ..."LOOM-8 0.14\0".split("").map((c) => c.charCodeAt(0)), 0xF7]) }); }, 0);
      return;
    }
    const cmd = d[4], a = d.slice(5, -1), r = this.answer(cmd, a);
    if (r && this.input.onmidimessage)
      setTimeout(() => this.input.onmidimessage({ data: Uint8Array.from([0xF0, 0x7D, 0x46, 0x4C, cmd, ...r, 0xF7]) }), 0);
  }
  answer(cmd, a) {
    const off = (i) => a[i] | a[i + 1] << 7 | a[i + 2] << 14, t = this.trouble;
    this.cmds.push(cmd);
    if (cmd === 25 && t === "no ping") return null;
    if (cmd === 15 && t === "info") return [2];
    if (cmd === 15 && t === "count") return [2, 0, 0, 0, 0, this.count() + 1, 0, 0];
    if (cmd === 17 && t) {
      const o = off(1), n = a[4] | a[5] << 7, b = this.bank.slice(o, o + n);
      if (t === "refused") return [0, ...a.slice(1, 4), 1];
      if (t === "header" && !o) b[0] ^= 1;
      if (t === "no samples" && !o) b[6] = 0;
      if (t === "version" && !o) b[4] = 4;
      if (t === "length" && !o) b[10] = 0x10;        // (1 MB)
      if (t === "damaged" && o >= L.BANK_HDR) b[0] ^= 1;
      return [0, ...a.slice(1, 4), 0, ...L.pack7(t === "short" && o >= L.BANK_HDR ? b.subarray(0, n - 8) : b)];
    }
    if (cmd === 14) { this.bank.fill(0xFF); return [0, 0]; }
    if (cmd === 25) return [0];
    if (cmd === 15) return [2, 0, 0, 0, 0, this.count(), 0, 0];
    if (cmd === 17) { const o = off(1), n = a[4] | a[5] << 7; return [0, ...a.slice(1, 4), 0, ...L.pack7(this.bank.subarray(o, o + n))]; }
    if (cmd === 11) { this.open = true; this.sent++; this.hdr = new Uint8Array(L.BANK_HDR); this.bank.fill(0xFF, 0, 4096); return [0, 0]; }
    if (cmd === 12) { const o = off(1); this.bank.set(L.unpack7(a.slice(4)).subarray(0, 256), o); return [0, ...a.slice(1, 4), 0]; }
    if (cmd === 16) { this.hdr.set(L.unpack7(a.slice(2)).subarray(0, 320), a[1] * 320); return [0, a[1], 0]; }
    if (cmd === 13) {
      const h = L.parseHeader(this.hdr);
      const ok = h && L.crc32(this.bank.subarray(L.BANK_HDR, L.BANK_HDR + h.dataLen)) === h.crc;
      if (ok) this.bank.set(this.hdr.subarray(0, L.HDR_USED));
      this.open = false;
      return [0, ok ? 0 : 6];
    }
    return null;
  }
}
const ui = (answer) => {
  const u = { asked: [], said: [], say: (t) => u.said.push(t), log: () => {}, progress: () => {} };
  u.ask = async (title, body, choices) => {   // (answer: one for every question, or by its title)
    u.asked.push({ title, body, choices: choices.map((c) => c[0]) });
    return typeof answer === "function" ? answer(title) : answer;
  };
  return u;
};

// an old LOOM-8's bank: version 2 (a checkpoint every 64), n samples of noise at these rates
let seed = 7;
const rnd = () => { seed = (seed * 1103515245 + 12345) >>> 0; return ((seed >>> 8) / 16777216 - 0.5) * 30000; };
function oldBank(specs) {
  const src = LIB.replace("const BLK = 128, BLK_V2 = 64;", "const BLK = 64, BLK_V2 = 64;").replace("BANK_VER = 3;", "BANK_VER = 2;");
  if (src === LIB) throw new Error("oldBank: the library's BLK / BANK_VER lines moved");
  const L2 = new Function(src + "\nreturn { userBank };")();
  return L2.userBank(specs.map(([name, n, rate]) => ({ name, s: Int16Array.from({ length: n }, rnd), root: 60, loop: null,
    bars: 0, rate })));
}
const run = async (dev, answer, before = true) => {
  const u = ui(answer);
  if (!before) dev.quiet = true;
  const st = await APP.before(dev.midi, u);
  dev.quiet = false;
  if (st !== false) await APP.after(dev.midi, u, st);
  return { u, st };
};

// (what it ends with when the user's samples kept the breaks out)
const saysNoBreaks = (said) => /^LOOM-8 is installed, with its sounds\. The breaks .* aren't in the sample bank.*samples page\.$/.test(said);

console.log("installer: LOOM-8's sounds into the sample bank");
{
  const img = oldBank([["kick2", 9000, 22050], ["loop", 30000, 16000]]);
  const dev = new Fake(img), was = L.keptOf(img);
  const { u } = await run(dev, "cancel");
  const h = L.parseHeader(dev.bank.subarray(0, L.BANK_HDR)), now = L.keptOf(dev.image());
  check("1. room: nothing asked, the bank sent once", u.asked.length === 0 && dev.sent === 1);
  check("   the user's two first (user 1, 2), their ADPCM byte for byte, their checkpoints every other one",
    h.ver === 3 && now[0].name === "kick2" && now[1].name === "loop" && !L.isFactory(now[0]) && !L.isFactory(now[1]) &&
    same(now[0].adpcm, was[0].adpcm) && same(now[1].adpcm, was[1].adpcm) && same(now[1].ckb, was[1].ckb));
  check(`   then the factory set's ${L.NFENT}, marked, as factory.bin has them`,
    h.count === 2 + L.NFENT && now.slice(2).every(L.isFactory) &&
    same(now[2].adpcm, L.keptOf(FACTORY)[0].adpcm) && saysNoBreaks(u.said.at(-1)));
}
{
  const img = oldBank([["big", 230000, 32000], ["small", 20000, 16000]]);   // 126 + 11 KB: + the set's 109 does not fit
  const dev = new Fake(img), was = L.keptOf(img);
  const { u } = await run(dev, "room");
  const now = L.keptOf(dev.image());
  check("2. no room: asked, \"Make room\" offered, naming the sample", u.asked.length === 1 &&
    u.asked[0].choices.join() === "room,skip,cancel" && /<b>big<\/b>/.test(u.asked[0].body) && !/<b>small<\/b>/.test(u.asked[0].body));
  check("   made room: big at 16 kHz (22 too long beside the set's 13 since 0.19), small kept byte for byte, the factory set after them",
    now[0].name === "big" && now[0].rate === 16000 && Math.abs(now[0].n - 230000 * 16000 / 32000) < 4 &&
    now[1].name === "small" && same(now[1].adpcm, was[1].adpcm) && now.slice(2).length === L.NFENT);
}
{
  const img = oldBank([["huge", 252000, 11025]]);                         // 131 KB at 11 kHz already: + 86 does not fit
  const dev = new Fake(img);
  const { u, st } = await run(dev, "skip");
  check("3. no room at all: asked (install without them, or cancel), nothing sent",
    u.asked.length === 1 && u.asked[0].choices.join() === "skip,cancel" && st.skipped && dev.sent === 0 &&
    /add them from the samples page/.test(u.said.at(-1)));
}
{
  const img = oldBank([["kick2", 9000, 22050]]);
  const dev = new Fake(img);
  const { u } = await run(dev, "cancel", false);
  const now = L.keptOf(dev.image());
  check("4. no LOOM-8 answering before: looked at after, the set added", u.asked.length === 0 && dev.sent === 1 &&
    now[0].name === "kick2" && now.length === 1 + L.NFENT);
}
{
  const dev = new Fake(null);
  await run(dev, "cancel");
  const sent = dev.sent, got = L.keptOf(dev.image()), pack = L.keptOf(PACK);
  check("5. an empty bank: the four breaks as breaks.bin has them, as the user's, then the set", got.length === 4 + L.NFENT &&
    got.slice(0, 4).every((x, i) => x.name === BREAKS[i] && !L.isFactory(x) && x.bars === pack[i].bars && same(x.adpcm, pack[i].adpcm)) &&
    got.slice(4).every(L.isFactory));
  const { u } = await run(dev, "cancel");
  check("   all there already: nothing asked, nothing sent again", sent === 1 && dev.sent === 1 && u.asked.length === 0);
  const slow = new Fake(null);
  noBreaks = true;
  const { u: u2 } = await run(slow, "cancel");
  noBreaks = false;
  const alone = L.keptOf(slow.image()).length, said = u2.said.at(-1);
  await run(slow, "cancel");
  check("   the breaks can't be fetched: the set alone, and the breaks with the next install", alone === L.NFENT &&
    said === "LOOM-8 is installed, with its sounds." && slow.sent === 2 && L.keptOf(slow.image()).length === 4 + L.NFENT);
  const full = new Fake(oldBank([["big", 230000, 32000], ["small", 20000, 16000]]));
  const { st } = await run(full, "cancel");
  check("   \"Cancel\": before returns false (the install stops), nothing sent", st === false && full.sent === 0);
}
const WRITES = { 11: "BEGIN", 12: "WRITE", 16: "HDR", 13: "END", 14: "ERASE" };
const wrote = (dev) => Object.entries(WRITES).map(([c, nm]) => [nm, dev.cmds.filter((x) => x === +c).length]).filter((x) => x[1])
  .map(([nm, n]) => `${nm} x${n}`).join(", ");
{ // 8. a bank that can't be read; before and after: what goes wrong then ("none": no LOOM-8 running; null: nothing)
  const go = async (before, after, img = oldBank([["kick2", 9000, 22050], ["loop", 30000, 16000]]), mid = () => {}) => {
    const dev = new Fake(img), u = ui("skip");
    dev.quiet = before === "none";
    dev.trouble = dev.quiet ? null : before;
    let st = null, err = null;
    try {
      st = await APP.before(dev.midi, u);
      dev.quiet = false;
      dev.trouble = after;
      mid(dev);
      if (st !== false) await APP.after(dev.midi, u, st);
    } catch (e) { err = e; }
    return { dev, u, st, err, was: img };
  };
  const TOLD = /^LOOM-8 is installed\. .*couldn't be read.*left as they are.*samples page\.$/;
  const untouched = (what, { dev, u, st, err, was }) => check(`8. ${what}: nothing is written, nothing asked, and it says why` +
    (wrote(dev) ? ` (it sent ${wrote(dev)}; now ${L.keptOf(dev.image()).filter((x) => !L.isFactory(x)).length} of the user's samples)` : "") +
    (err ? ` (${err.message})` : TOLD.test(u.said.at(-1)) ? "" : ` ("${u.said.at(-1)}")`),
    !err && st !== false && !wrote(dev) && !u.asked.length && TOLD.test(u.said.at(-1)) && same(dev.bank.subarray(0, was.length), was));
  const KINDS = ["refused", "short", "damaged", "header", "version", "no samples", "length", "info", "count"];
  const none = await Promise.all(KINDS.map((k) => go("none", k))), both = await Promise.all(KINDS.map((k) => go(k, k)));   // (each its own FM-1)
  KINDS.forEach((k, i) => untouched(`no LOOM-8 before, a read that fails after (${k})`, none[i]));
  KINDS.forEach((k, i) => untouched(`a read that fails before and after (${k})`, both[i]));
  {
    // LOOM-8 answers when it has started, is away for the read, and is back for the write
    const r = await go("none", null, undefined, (dev) => {
      let mine = null, times = 0;
      Object.defineProperty(dev.input, "onmidimessage", { get: () => mine, set(f) {
        mine = f;
        if (f === null && !times++) { dev.quiet = true; setTimeout(() => { dev.quiet = false; }, 2000); }
      } });
    });
    untouched("no LOOM-8 before, and after, away just when it's to be read", r);
  }
  for (const [k, what] of [["refused", "a read that fails before"], ["no ping", "a LOOM-8 that answers its name but not its samples before"]]) {
    const r = await go(k, null, oldBank([["kick2", 9000, 22050]]), (dev) => {
      dev.count = () => 0;                           // (0.19's windows don't take a fuller bank from 0.18: it says none)
    });
    untouched(`${what}, then one that says it has none`, r);
  }
  for (const k of ["refused", "header", "damaged"]) {
    const { dev, u, err, was } = await go(k, null), now = L.keptOf(dev.image()), old = L.keptOf(was);
    check(`8. a read that fails before (${k}) and works after: the user's samples kept byte for byte, the set added`, !err && dev.sent === 1 &&
      !u.asked.length && now.length === 2 + L.NFENT && now.slice(0, 2).every((x, i) => x.name === old[i].name && same(x.adpcm, old[i].adpcm)) &&
      now.slice(2).every(L.isFactory) && saysNoBreaks(u.said.at(-1)));
  }
  for (const b of [null, "none"]) {
    const { dev, u, err } = await go(b, null, null), now = L.keptOf(dev.image());
    check(`8. a really empty bank (${b ? "no LOOM-8 before" : "read before"}): gets the breaks and the set`, !err && dev.sent === 1 &&
      now.length === 4 + L.NFENT && now.slice(0, 4).every((x, i) => x.name === BREAKS[i]) && now.slice(4).every(L.isFactory) && u.said.at(-1) === "LOOM-8 is installed, with its sounds.");
  }
}
{ // 9. readBank
  const read = async (dev) => {
    const link = { req: async (cmd, a) => dev.answer(cmd, a), retry: async (cmd, a) => dev.answer(cmd, a) };
    try { return { img: await L.readBank(link) }; } catch (e) { return { err: e.message }; }
  };
  // a LOOM-8's flash: the bank in its windows (dsp/sample.h SMP_REG*: the third only until 0.18), read through them as
  // samples.c SMP_READ does, refused past the bank
  const NEW = [[0xC1000, 0x1B000], [0xE5000, 0x17000]], OLD = [...NEW, [0x93000, 0x4000]];
  class Flash extends Fake {
    constructor(img, regs) {
      super(null);
      this.flash = new Uint8Array(0x100000).fill(0xFF);
      this.size = regs.reduce((x, r) => x + r[1], 0);
      this.at = (v) => { for (const [o, n] of regs) { if (v < n) return o + v; v -= n; } return -1; };
      img.forEach((x, v) => { if (this.at(v) >= 0) this.flash[this.at(v)] = x; });
      this.bank.set(img.subarray(0, Math.min(img.length, this.bank.length)));   // (count's header)
    }
    answer(cmd, a) {
      if (cmd !== 17) return super.answer(cmd, a);
      const o = a[1] | a[2] << 7 | a[3] << 14, n = Math.min(a[4] | a[5] << 7, this.size - o);
      if (o >= this.size) return [0, ...a.slice(1, 4), 1];
      return [0, ...a.slice(1, 4), 0, ...L.pack7(Uint8Array.from({ length: n }, (_, i) => this.flash[this.at(o + i)]))];
    }
  }
  const lib = (from, to) => { const src = LIB.replace(from, to); if (src === LIB) throw new Error(`the library's line moved: ${from}`); return src; };
  const three = "const REGIONS = [[0xC1000, 0x1B000], [0xE5000, 0x17000], [0x93000, 0x4000]];";
  const two = "const REGIONS = [[0xC1000, 0x1B000], [0xE5000, 0x17000]];";
  const as18 = (src) => new Function(src + "\nreturn { userBank };")().userBank;
  const v3 = as18(lib(two, three));
  const v2 = as18(lib(two, three).replace("const BLK = 128, BLK_V2 = 64;", "const BLK = 64, BLK_V2 = 64;").replace("BANK_VER = 3;", "BANK_VER = 2;"));
  const smp = (name, n, rate = 22050) => ({ name, s: Int16Array.from({ length: n }, rnd), root: 60, loop: null, bars: 0, rate });
  const big = (last) => [smp("a", 150000), smp("b", 150000), smp("c", last)], small = [smp("a", 20000), smp("b", 9000)];
  const size = (img) => new DataView(img.buffer, img.byteOffset).getUint32(16, true);
  for (const [what, img, regs] of [
    ["0.5 to 0.7: version 2, small", v2(small), OLD],
    ["0.5 to 0.7: version 2, in all three windows", v2(big(75000)), OLD],
    ["0.8 to 0.18: version 3, in all three windows", v3(big(100000)), OLD],
    ["0.8 to 0.18's version 3, small, on 0.19 (its header still says 216 KB)", v3(small), NEW],
    ["0.5 to 0.7's version 2, small, on 0.19", v2(small), NEW],
    ["0.19 and later", L.userBank(small), NEW]]) {
    const { img: got, err } = await read(new Flash(img, regs));
    check(`9. ${what}: read byte for byte (${Math.round(img.length / 1024)} KB, made for ${size(img) / 1024} KB)${err ? `: ${err}` : ""}`,
      !!got && same(got, img) && (!what.includes("all three") || img.length > 0x32000) && L.keptOf(got).length === L.parseHeader(img).count);
  }
  const none = await read(new Fake(null));
  check("9. a count of 0: an empty bank (null)", none.img === null);
  for (const k of ["refused", "short", "damaged", "header", "version", "no samples", "length", "info", "count"]) {
    const dev = new Fake(L.userBank(small));
    dev.trouble = k;
    const { img: got, err } = await read(dev);
    check(`9. ${k}: an error, never an empty bank${err ? ` ("${err}")` : got === null ? " (null: empty)" : " (taken as good)"}`, !!err && err !== "short read" && /^[A-Z].*\.$/.test(err));
  }
}
{
  // 0.18's bank: three windows (216 KB), its header made for them; the user's sample and the set, 211 KB in all
  const src = LIB.replace("const REGIONS = [[0xC1000, 0x1B000], [0xE5000, 0x17000]];",
                          "const REGIONS = [[0xC1000, 0x1B000], [0xE5000, 0x17000], [0x93000, 0x4000]];");
  if (src === LIB) throw new Error("0.18's bank: the library's REGIONS line moved");
  const L18 = new Function(src + "\nreturn { userBank };")();
  const img = L18.userBank([{ name: "wide", s: Int16Array.from({ length: 190000 }, rnd), root: 60, loop: null, bars: 0,
    rate: 32000 }, ...L.keptOf(FACTORY)]);
  const dev = new Fake(img);
  const { u } = await run(dev, "room");
  const now = L.keptOf(dev.image()), h = L.parseHeader(dev.bank.subarray(0, L.BANK_HDR));
  check(`6. 0.18's bank too full for 0.19's (${Math.round(img.length / 1024)} KB): asked, "Make room" offered, naming it`,
    img.length > L.BANK_SIZE && u.asked.length === 1 && u.asked[0].choices.join() === "room,skip,cancel" &&
    /0\.19/.test(u.asked[0].body) && /<b>wide<\/b>/.test(u.asked[0].body));
  check("   made room: wide at 22 kHz, the set after it, the bank made for 200 KB",
    dev.sent === 1 && now[0].name === "wide" && now[0].rate === 22050 && now.slice(1).length === L.NFENT &&
    now.slice(1).every(L.isFactory) && new DataView(dev.bank.buffer).getUint32(16, true) === L.BANK_SIZE &&
    h.dataLen <= L.BANK_SIZE - L.BANK_HDR);
  const dev2 = new Fake(img);
  const r2 = await run(dev2, "skip");
  const now2 = L.keptOf(dev2.image());
  check("   \"Install without my samples\": the set alone, sent", r2.u.asked.length === 1 && dev2.sent === 1 &&
    now2.length === L.NFENT && now2.every(L.isFactory));
}
{ // 7. slice points of the user's samples (a version 3 bank): kept when the set is added, kept when the sample is made smaller
  const pts = (n, rate, cuts, name) => ({ name, s: Int16Array.from({ length: n }, rnd), root: 60, loop: null, bars: 0, rate, cuts });
  const img = L.userBank([pts(20000, 16000, [0, 20000, 40000], "chop"), pts(9000, 22050, null, "plain")]);
  const dev = new Fake(img);
  const { u } = await run(dev, "cancel");
  const now = L.keptOf(dev.image());
  check("7. slice points: the set added beside them, the points kept (and a sample without none)", u.asked.length === 0 &&
    now[0].name === "chop" && JSON.stringify(now[0].cuts) === "[0,20000,40000]" && now[1].cuts === null &&
    same(now[0].adpcm, L.keptOf(img)[0].adpcm) && now.slice(2).length === L.NFENT);
  const img2 = L.userBank([pts(230000, 32000, [0, 20000, 40000], "bigchop"), pts(20000, 16000, [0, 65536 - 20000], "smallchop")]);
  const dev2 = new Fake(img2);
  await run(dev2, "room");
  const now2 = L.keptOf(dev2.image());
  check("   made room: the big one at 16 kHz with its points, the small one's points and audio kept byte for byte",
    now2[0].name === "bigchop" && now2[0].rate === 16000 && JSON.stringify(now2[0].cuts) === "[0,20000,40000]" &&
    JSON.stringify(now2[1].cuts) === JSON.stringify([0, 65536 - 20000]) && same(now2[1].adpcm, L.keptOf(img2)[1].adpcm) &&
    now2.slice(2).length === L.NFENT);
}
{ // 10. LOOM-8 SD's installer, from a standard LOOM-8: before ends in seconds, the user's samples offered for the card
  const src = execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools"); sys.argv = ["x"]
import make_pages; sys.stdout.write(make_pages.card_js("install_card.js"))`], { maxBuffer: 1 << 24 }).toString();
  const CARD = new Function(PORTS + "\n" + src + "\nreturn { before };")();
  const goOn = (t) => (/runs the standard/.test(t) ? "go" : "skip");   // (the crossing's question: past it)
  for (const [what, img, asked] of [["an empty bank", null, 1], ["a user sample", oldBank([["mine", 9000, 22050]]), 2]]) {
    const dev = new Fake(img), u = ui(goOn), t0 = Date.now();
    const st = await Promise.race([CARD.before(dev.midi, u), new Promise((r) => setTimeout(() => r("timeout"), 20000))]);
    const ms = Date.now() - t0;
    check(`10. LOOM-8 SD's installer from a standard LOOM-8, ${what}: its first step ends in ${ms} ms, ${asked} question`,
      st !== "timeout" && ms < 8000 && u.asked.length === asked && /runs the standard/.test(u.asked[0].title));
  }
  {   // cancelled at the crossing's question: nothing is written
    const u = ui("cancel");
    const st = await CARD.before(new Fake(null).midi, u);
    check("10. LOOM-8 SD's installer over the standard build, cancelled at its warning: no install", st === false && u.asked.length === 1);
  }
  {   // the standard installer over LOOM-8 SD (its port's name): warned, and cancel stops it
    const dev = new Fake(null);
    for (const p of dev.midi.inputs.values()) p.name = "LOOM-8 SD FM-1";
    const u = ui("cancel");
    const st = await APP.before(dev.midi, u);
    check("10. the standard installer over LOOM-8 SD: warned that its open project goes, cancel stops it",
      st === false && u.asked.length === 1 && /runs LOOM-8 SD/.test(u.asked[0].title) && /project that is\s+open/.test(u.asked[0].body));
  }
}
{ // 11. no m-card in the FM-1: a USB drive filled on the computer instead
  const { FakeDir } = await import("../../base/tests/fake_drive.mjs");
  const src = execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools"); sys.argv = ["x"]
import make_pages; sys.stdout.write(make_pages.card_js("install_card.js"))`], { maxBuffer: 1 << 24 }).toString();
  const CARD = new Function(PORTS + "\n" + src + "\nreturn { after };")();
  // the site's firmware/factory/: two sounds and their index
  const snd = { "kick.wav": Uint8Array.from({ length: 3000 }, (_, i) => i & 0xFF), "9hh.csp": Uint8Array.from({ length: 700 }, (_, i) => (i * 3) & 0xFF) };
  const index = Object.entries(snd).map(([name, d]) => ({ name, size: d.length, crc: L.crc32(d) }));
  const was = globalThis.fetch;
  globalThis.fetch = async (url) => {
    const n = decodeURIComponent(url.split("/").pop());
    if (n === "index.json") return { ok: true, json: async () => index };
    return snd[n] ? { ok: true, arrayBuffer: async () => snd[n].slice().buffer } : { ok: false, status: 404 };
  };
  // LOOM-8 SD with no card: every card request (the update framing, fm1files.js) answered 1, "no card"
  const unpack = (pkt) => { const u = []; let acc = 0, nb = 0; for (let i = 1; i < pkt.length - 1; i++) { acc |= (pkt[i] & 0x7F) << nb; nb += 7; if (nb >= 8) { u.push(acc & 0xFF); acc >>= 8; nb -= 8; } } return u; };
  const frame = (cmd, body) => { let sm = 0; for (const b of body) sm += b; const m = [0, 0x59, cmd, body.length, 0, 0, ...body, ~sm & 0xFF], out = [0xF0]; let acc = 0, nb = 0;
    for (const b of m) { acc |= b << nb; nb += 8; while (nb >= 7) { out.push(acc & 0x7F); acc >>= 7; nb -= 7; } } if (nb) out.push(acc & 0x7F); out.push(0xF7); return out; };
  const noCard = () => {
    const input = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, onmidimessage: null };
    const output = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, send(d) {
      const u = unpack(d);
      if (u[0] === 0 && u[1] === 0x59 && u[2] >= 0x70 && u[2] <= 0x76)
        setTimeout(() => input.onmidimessage && input.onmidimessage({ data: Uint8Array.from(frame(u[2], [1])) }), 0);
    } };
    return { inputs: new Map([["i", input]]), outputs: new Map([["o", output]]) };
  };
  const drive = new FakeDir("NO NAME");
  globalThis.showDirectoryPicker = async () => drive;
  const u = ui("drive");
  let err = null;
  try { await CARD.after(noCard(), u, {}); } catch (e) { err = e; }
  const tree = drive.tree().join();
  check(`11. no m-card, "Choose the drive": LOOM-8's sounds on the drive (${tree}), USB PORT to host said` + (err ? ` (${err.message})` : ""),
    !err && u.asked.length === 1 && u.asked[0].choices.join() === "drive,skip" && /no m-card/.test(u.asked[0].body) &&
    tree === "FM1/FM-1_16/FACTORY/9hh.csp 700,FM1/FM-1_16/FACTORY/kick.wav 3000" && /set USB PORT to host/.test(u.said.at(-1)));
  const u2 = ui("skip");
  err = null;
  try { await CARD.after(noCard(), u2, {}); } catch (e) { err = e; }
  check(`11. no m-card, "Not now": an error naming the m-card and a USB drive (${err && err.message})`,
    !!err && /m-card/.test(err.message) && /USB drive/.test(err.message));
  // 13. a card that can't be read (status 3) until the FM-1 has been off: asked, then its sounds offered as ever
  const unreadable = (bad) => {
    let lists = 0;
    const input = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, onmidimessage: null };
    const output = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, send(d) {
      const u = unpack(d);
      if (u[0] === 0 && u[1] === 0x59 && u[2] >= 0x70 && u[2] <= 0x76)
        setTimeout(() => input.onmidimessage && input.onmidimessage({ data: Uint8Array.from(frame(u[2],
          u[2] === 0x70 ? (lists++ < bad ? [3] : [0, 0xFF, 0xFF]) : [3])) }), 0);
    } };
    return { inputs: new Map([["i", input]]), outputs: new Map([["o", output]]) };
  };
  const pick = (t) => (/off and on/.test(t) ? "go" : "drive");
  for (const [what, bad, ask, asked, ok] of [["readable after a restart", 1, pick, 2, true], ["never readable", 99, pick, 1, false], ["not now", 1, "skip", 1, false]]) {
    const d = new FakeDir("NO NAME"), q = ui(ask);
    globalThis.showDirectoryPicker = async () => d;
    let er = null;
    try { await CARD.after(unreadable(bad), q, {}); } catch (e) { er = e; }
    check(`13. a card that can't be read, ${what}: ${q.asked.length} asked` + (er ? ` (${er.message})` : ""),
      q.asked.length === asked && /off and on/.test(q.asked[0].title) && (ok ? !er : !!er && /Add LOOM-8's sounds/.test(er.message)));
  }
  // 12. a card in the m-card: asked first; "Choose a USB drive…": the drive filled, not the card
  const withCard = () => {
    const input = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, onmidimessage: null };
    const output = { name: "LOOM-8 card FM-1", state: "connected", open: async () => {}, send(d) {
      const u = unpack(d);
      if (u[0] === 0 && u[1] === 0x59 && u[2] >= 0x70 && u[2] <= 0x76)   // (LIST: an empty root; the rest: never asked)
        setTimeout(() => input.onmidimessage && input.onmidimessage({ data: Uint8Array.from(frame(u[2], u[2] === 0x70 ? [0, 0xFF, 0xFF] : [3])) }), 0);
    } };
    return { inputs: new Map([["i", input]]), outputs: new Map([["o", output]]) };
  };
  const drive2 = new FakeDir("NO NAME");
  globalThis.showDirectoryPicker = async () => drive2;
  const u3 = ui("drive");
  err = null;
  try { await CARD.after(withCard(), u3, {}); } catch (e) { err = e; }
  const tree2 = drive2.tree().join();
  check(`12. a card in the m-card, "Choose a USB drive": asked once (${u3.asked.map((q) => q.choices.join()).join(" / ")}), the drive filled (${tree2})` + (err ? ` (${err.message})` : ""),
    !err && u3.asked.length === 1 && u3.asked[0].choices.join() === "mcard,drive" && /m-card/.test(u3.asked[0].body) &&
    tree2 === "FM1/FM-1_16/FACTORY/9hh.csp 700,FM1/FM-1_16/FACTORY/kick.wav 3000" && /CARD to USB drive/.test(u3.said.at(-1)));
  delete globalThis.showDirectoryPicker;
  // 13. the Sampler onto the card (app/web/sampler_app.js): its folder made and filled; there already: nothing written;
  // a newer one stays; one damaged on the way, or not on the site: nothing on the card
  const { addSampler, SAMPLER_CARD, DriveFiles } = new Function(PORTS + "\n" + src + "\nreturn { addSampler, SAMPLER_CARD, DriveFiles };")();
  const app = { "BOOT.APP": Uint8Array.from({ length: 5000 }, (_, i) => (i * 7) & 0xFF), "META.TXT": new TextEncoder().encode("name=Sampler\nversion=0.9\n") };
  const site = (damaged) => async (url) => {
    const n = url.split("/").pop();
    if (n === "index.json") return { ok: true, json: async () => Object.entries(app).map(([name, d]) => ({ name, size: d.length, crc: L.crc32(d) })) };
    const d = app[n].slice(); if (damaged) d[0] ^= 1;
    return { ok: true, arrayBuffer: async () => d.buffer };
  };
  globalThis.fetch = site(false);
  const root = new FakeDir("CARD"), smp = new DriveFiles(root), at = "MBOOT/APPS/SAMPLER/";
  const first = await addSampler(smp, "x/"), again = await addSampler(smp, "x/"), t13 = root.tree().join();
  check(`13. the Sampler copied, then there (${first}, ${again}: ${t13})`,
    first === "copied" && again === "there" && t13 === `${at}BOOT.APP 5000,${at}META.TXT ${app["META.TXT"].length}`);
  await smp.write(SAMPLER_CARD + "/META.TXT", new TextEncoder().encode("name=Sampler\nversion=0.10\n"));
  await smp.write(SAMPLER_CARD + "/BOOT.APP", new Uint8Array(9));
  check("13. a newer Sampler on the card (0.10 over 0.9) stays", await addSampler(smp, "x/") === "newer" && /BOOT.APP 9,/.test(root.tree().join()));
  await smp.write(SAMPLER_CARD + "/META.TXT", new TextEncoder().encode("name=Sampler\nversion=0.8\n"));
  check("13. an older one replaced", await addSampler(smp, "x/") === "copied" && root.tree().join() === t13);
  globalThis.fetch = site(true);
  const blank = new FakeDir("CARD");
  err = null;
  try { await addSampler(new DriveFiles(blank), "x/"); } catch (e) { err = e; }
  check(`13. damaged on the way: an error, nothing on the card (${err && err.message})`, !!err && /damaged/.test(err.message) && !blank.tree().length);
  globalThis.fetch = was;
}
console.log(bad ? "INSTALL WEB FAILED" : "install web: the factory set added as the installer adds it");
process.exit(bad ? 1 : 0);
