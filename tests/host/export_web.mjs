// SPDX-License-Identifier: MPL-2.0
// The WAV export page's render (app/web/export/render.js) in Node: the fixture's backup set up, its song rendered to
// a WAV, checked against the host simulator's render of the same song (tests/scenarios/export_fixture.xy); bad files
// refused in plain words; a backup with a sample section (the fixture's, with build/gen/user_bank.bin joined as base's
// backup page joins it) restored through extras.js into the wasm's bank. "Read from the FM-1" (app/web/export/usb.js,
// as tools/make_pages.py export_lib() inlines it in the page) against a simulated FM-1 on Web MIDI holding the fixture
// and the bank: the file it reads is the joined one byte for byte, and renders; nothing but reads sent; its messages;
// the page's scripts, LIB filled in, node --check'ed.
//   node tests/host/export_web.mjs app/build/emu/app.wasm app/build/scenarios/export_fixture [BANK [PYTHON]]
import fs from "fs";
import os from "os";
import path from "path";
import { execFileSync } from "child_process";
import { FakeFM1 } from "./fake_fm1.mjs";
import { exportSetup, exportRender, exportSamples, exportMidi, midiFile, useExtras } from "../../app/web/export/render.js";
const wasm = fs.readFileSync(process.argv[2]), dir = process.argv[3], bankPath = process.argv[4] || "build/gen/user_bank.bin";
const PY = process.argv[5] || process.env.PYTHON || "python3";
const file = new Uint8Array(fs.readFileSync(`${dir}/export.bkp`));
let fails = 0;
const check = (what, ok, got) => { console.log(`${ok ? "  ok" : "FAIL"} ${what}: ${got}`); fails += !ok; };

// the samples' code as tools/make_pages.py assembles the backup page's EXTRAS (base's strip_module, then extras.js)
const strip = (t) => t.replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const extrasSrc = strip(fs.readFileSync("app/web/samples/loom_samples.js", "utf8")) + "\n" +
                  fs.readFileSync("app/web/backup/extras.js", "utf8");
useExtras(new Function(extrasSrc));

// a WAV's samples as floats, by its fmt chunk (16-bit, 24-bit or float), interleaved
function pcm(wav) {
  const v = new DataView(wav.buffer, wav.byteOffset, wav.byteLength);
  let o = 12, fmt = 1, bits = 16, data = null;
  while (o + 8 <= wav.length) {
    const id = String.fromCharCode(...wav.subarray(o, o + 4)), n = v.getUint32(o + 4, true);
    if (id === "fmt ") { fmt = v.getUint16(o + 8, true); bits = v.getUint16(o + 22, true); }
    if (id === "data") { data = [o + 8, Math.min(n, wav.length - o - 8)]; break; }
    o += 8 + n + (n & 1);
  }
  const bs = bits / 8, out = new Float32Array(Math.floor(data[1] / bs));
  for (let i = 0, p = data[0]; i < out.length; i++, p += bs)
    out[i] = fmt === 3 ? v.getFloat32(p, true)
           : bits === 24 ? ((wav[p] | wav[p + 1] << 8 | wav[p + 2] << 16) << 8 >> 8) / 8388608
           : v.getInt16(p, true) / 32768;
  return out;
}
const rms = (s, from, n) => { let a = 0; for (let i = from; i < from + n; i++) a += s[i] ** 2; return Math.sqrt(a / n); };
const first = (s) => { let i = 0; while (i < s.length && Math.abs(s[i]) < 1e-3) i++; return i & ~1; };   // (a frame's left)

// bad files
for (const [what, bytes, msg] of [["not a backup", new Uint8Array(64), "That file is not a LOOM-8 backup."],
                                  ["cut short", file.subarray(0, 40), "This backup is damaged."]]) {
  try { await exportSetup(wasm, bytes); check(what, false, "accepted"); }
  catch (e) { check(what, e.message === msg, e.message); }
}

// the samples: the fixture with a bank as its LSMP section (tag, u32 length, the bytes, u32 CRC-32)
const crcT = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc32 = (b) => { let c = 0xFFFFFFFF; for (const x of b) c = crcT[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
const bank = new Uint8Array(fs.readFileSync(bankPath)), want = bank[6];   // (the bank header's count)
const joined = new Uint8Array(file.length + 12 + bank.length), jv = new DataView(joined.buffer);
joined.set(file);
joined.set([..."LSMP"].map((c) => c.charCodeAt(0)), file.length);
jv.setUint32(file.length + 4, bank.length, true);
joined.set(bank, file.length + 8);
jv.setUint32(file.length + 8 + bank.length, crc32(bank), true);
let slots = await exportSetup(wasm, joined);
check("with samples: slots", slots[0] && slots[0].tempo === 1200 && slots[0].scenes === 2, JSON.stringify(slots));
const got = await exportSamples();
check("with samples: the bank's count", got === want && want > 0, `${got} of ${want}`);
const damaged = joined.slice();
damaged[file.length + 8 + 100] ^= 1;
try { await exportSetup(wasm, damaged); check("a damaged section", false, "accepted"); }
catch (e) { check("a damaged section", e.message === "This backup is damaged.", e.message); }

// the plain fixture (no section): its song to a WAV
slots = await exportSetup(wasm, file);
check("slots", slots[0] && slots[0].tempo === 1200 && slots[0].scenes === 2 && !slots[1] && !slots[2], JSON.stringify(slots));
let last = 0;
const wav = await exportRender({ slot: 0, scene: -1 }, (p) => { last = p; });
const v = new DataView(wav.buffer, wav.byteOffset);
check("RIFF WAVE", String.fromCharCode(...wav.subarray(0, 4)) === "RIFF" && String.fromCharCode(...wav.subarray(8, 12)) === "WAVE", "");
check("16-bit 44.1 kHz stereo", v.getUint16(22, true) === 2 && v.getUint32(24, true) === 44100 && v.getUint16(34, true) === 16, "");
const s = pcm(wav), secs = s.length / 2 / 44100;
check("length: the song, then its tail", secs >= 8 && secs <= 8 + 20 + 1024 / 44100, secs.toFixed(2));
const end = rms(s, s.length - 88200, 88200);
check("ends quiet (the last second under -80 dBFS)", end < 1e-4, end.toExponential(2));
check("progress reached 1", last === 1, last);
const ref = pcm(new Uint8Array(fs.readFileSync(`${dir}/export_ref.wav`)));
const a = rms(s, first(s), 8 * 88200), b = rms(ref, first(ref), 8 * 88200), db = 20 * Math.log10(a / b);
check("level: the host's render within 1 dB", Math.abs(db) <= 1, `${db.toFixed(2)} dB (${a.toFixed(4)} / ${b.toFixed(4)})`);

// stems: the same song as a zip (stored) of master.wav and T1..T8's stereo WAVs, all the master's length; the master as
// the plain export's (its level, its length within a block of the tail); the tracks that play sound in their files
// (T1 and T2 play in the fixture)
{
  const zip = await exportRender({ slot: 0, scene: -1, stems: true }, () => {});
  const zv = new DataView(zip.buffer, zip.byteOffset), files = [];
  const eocd = zip.length - 22;
  check("stems: a zip", zv.getUint32(eocd, true) === 0x06054B50, `${zip.length} B`);
  for (let o = zv.getUint32(eocd + 16, true), k = 0; k < zv.getUint16(eocd + 10, true); k++) {
    const nl = zv.getUint16(o + 28, true), at = zv.getUint32(o + 42, true), size = zv.getUint32(o + 20, true);
    const name = String.fromCharCode(...zip.subarray(o + 46, o + 46 + nl));
    const lo = at + 30 + zv.getUint16(at + 26, true), data = zip.subarray(lo, lo + size);
    files.push({ name, data, crcOk: zv.getUint32(o + 16, true) === crc32(data) && zv.getUint32(at, true) === 0x04034B50 });
    o += 46 + nl + zv.getUint16(o + 30, true) + zv.getUint16(o + 32, true);
  }
  const last = files.pop();                        // (the notes: checked below)
  check("stems: nine WAVs, master.wav then T1..T8, then notes.mid, their CRCs right", last.name === "notes.mid" && last.crcOk && files.length === 9 && files[0].name === "master.wav" &&
        files.slice(1).every((f, i) => f.name.startsWith(`T${i + 1}`) && f.name.endsWith(".wav")) && files.every((f) => f.crcOk),
        files.map((f) => f.name).join(" "));
  const ch = (f) => new DataView(f.data.buffer, f.data.byteOffset).getUint16(22, true);
  const frames = files.map((f) => pcm(f.data).length / ch(f));
  check("stems: the master and the tracks stereo, 16-bit", files.every((f) => ch(f) === 2) &&
        files.every((f) => new DataView(f.data.buffer, f.data.byteOffset).getUint16(34, true) === 16), "");
  check("stems: all the same length", frames.every((n) => n === frames[0]), frames.join(" "));
  check("stems: the master as the plain export's, within a block of the tail", Math.abs(frames[0] * 2 - s.length) <= 2 * 1024,
        `${frames[0]} / ${s.length / 2}`);
  const m = pcm(files[0].data), ma = rms(m, first(m), 8 * 88200);
  check("stems: the master's level as the plain export's (within 0.1 dB)", Math.abs(20 * Math.log10(ma / a)) < 0.1, `${ma.toFixed(4)} / ${a.toFixed(4)}`);
  const lv = files.slice(1).map((f) => { const x = pcm(f.data); return rms(x, 0, x.length); });
  check("stems: tracks that play sound in their files", lv.filter((x) => x > 1e-4).length >= 2, lv.map((x) => x.toExponential(1)).join(" "));
  // the pair is the track as the master has it: T1 (the kit, centred) on both sides, T2 panned hard left (the
  // fixture's CC 10) on its left alone
  const side = files.slice(1, 3).map((f) => { const x = pcm(f.data); let l = 0, r = 0; for (let i = 0; i + 1 < x.length; i += 2) { l += x[i] ** 2; r += x[i + 1] ** 2; } return [Math.sqrt(l), Math.sqrt(r)]; });
  check("stems: T1 centred, sounding on both sides", side[0][0] > 1 && side[0][1] > 1 && Math.abs(Math.log10(side[0][0] / side[0][1])) < 0.1, side[0].map((x) => x.toFixed(0)).join(" / "));
  check("stems: T2 panned hard left, silent on the right", side[1][0] > 1 && side[1][1] < side[1][0] * 0.01, side[1].map((x) => x.toFixed(0)).join(" / "));
}

// the stems add up to the master: eight tracks at their own pans, two with a stereo sound, no sends, nothing on the
// master (tests/scenarios/export_stems.xy). The master is 64 frames later (its limiter's look-ahead), at its LEVEL
{
  await exportSetup(wasm, new Uint8Array(fs.readFileSync(path.join(dir, "../export_stems/stems.bkp"))));
  const zip = await exportRender({ slot: 0, scene: -1, stems: true }), zv = new DataView(zip.buffer, zip.byteOffset), w = [];
  for (let o = 0; zv.getUint32(o, true) === 0x04034B50;) {
    const n = zv.getUint16(o + 26, true), size = zv.getUint32(o + 18, true), at = o + 30 + n;
    if (new TextDecoder().decode(zip.subarray(o + 30, at)).endsWith(".wav")) w.push(pcm(zip.slice(at, at + size)));
    o = at + size;
  }
  const LATE = 64, m = w[0], sum = new Float32Array(m.length);
  for (const x of w.slice(1)) for (let i = 2 * LATE; i < m.length; i++) sum[i] += x[i - 2 * LATE];
  let mx = 0, xx = 0, mm = 0, ee = 0;
  for (let i = 0; i < m.length; i++) { mx += m[i] * sum[i]; xx += sum[i] ** 2; mm += m[i] ** 2; }
  const g = mx / xx;
  for (let i = 0; i < m.length; i++) ee += (m[i] - g * sum[i]) ** 2;
  const db = 10 * Math.log10(ee / mm);
  check("stems: they add up to the master (what is left under -50 dB)", w.length === 9 && db < -50, `${db.toFixed(1)} dB, gain ${g.toFixed(3)}`);
  const lr = w.slice(1).map((x) => { let l = 0, r = 0, d = 0; for (let i = 0; i < x.length; i += 2) { l += x[i] ** 2; r += x[i + 1] ** 2; d += (x[i] - x[i + 1]) ** 2; } return { l, r, d }; });
  check("stems: a stereo sound at the centre keeps its width", [4, 7].every((t) => lr[t].d > 0.001 * (lr[t].l + lr[t].r)),
        [4, 7].map((t) => `T${t + 1} ${(lr[t].d / (lr[t].l + lr[t].r)).toFixed(3)}`).join(" "));
  check("stems: hard left and hard right on one side alone", lr[1].l > 0 && lr[1].r < 1e-3 * lr[1].l && lr[2].r > 0 && lr[2].l < 1e-2 * lr[2].r, "");
}

// custom slices, the sample's own points and a track's (tests/scenarios/export_slices.xy, build/gen/cuts_bank.bin): the
// render is the host's, sample for sample but for rounding (even slices in their place are not)
{
  const sd = `${dir}/../export_slices`, sf = new Uint8Array(fs.readFileSync(`${sd}/export.bkp`));
  const sb = new Uint8Array(fs.readFileSync("build/gen/cuts_bank.bin")), all = new Uint8Array(sf.length + 12 + sb.length);
  const av = new DataView(all.buffer);
  all.set(sf);
  all.set([..."LSMP"].map((c) => c.charCodeAt(0)), sf.length);
  av.setUint32(sf.length + 4, sb.length, true);
  all.set(sb, sf.length + 8);
  av.setUint32(sf.length + 8 + sb.length, crc32(sb), true);
  await exportSetup(wasm, all);
  const x = pcm(await exportRender({ slot: 0, scene: 0, loops: 2 })), y = pcm(new Uint8Array(fs.readFileSync(`${sd}/export_ref.wav`)));
  const xi = first(x), yi = first(y), n = 4 * 88200 - 8820;
  let best = 0;
  for (let d = -256; d <= 256; d += 2) {
    let xy = 0, xx = 0, yy = 0;
    for (let i = 512; i < n; i++) { const p = x[xi + i + d] || 0, q = y[yi + i] || 0; xy += p * q; xx += p * p; yy += q * q; }
    best = Math.max(best, xy / Math.sqrt(xx * yy || 1));
  }
  check("custom slices: the host's sound", best > 0.99, best.toFixed(4));
}

// the MIDI file (exportMidi): read by a reader of its own, then each note compared with what the sequencer sent as it
// played the same song (tests/scenarios/export_midi.xy, its midi_out.txt: a block's time, to a few ms)
function readMidi(b) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), id = (o) => String.fromCharCode(...b.subarray(o, o + 4));
  const out = { ok: id(0) === "MThd" && v.getUint32(4) === 6, format: v.getUint16(8), ppq: v.getUint16(12), tracks: [] };
  let o = 14;
  for (let k = v.getUint16(10); k--;) {
    const end = o + 8 + v.getUint32(o + 4), t = { name: "", tempo: 0, notes: [], len: 0, ended: false, hung: 0, bad: id(o) !== "MTrk" };
    const on = new Map();
    let at = 0;
    const vlq = () => { let n = 0, c; do { c = b[o++]; n = n * 128 + (c & 127); } while (c & 128); return n; };
    for (o += 8; o < end;) {
      at += vlq();
      const st = b[o++];
      if (st === 0xFF) {
        const type = b[o++], n = vlq();
        if (type === 3) t.name = new TextDecoder().decode(b.subarray(o, o + n));
        if (type === 0x51) t.tempo = b[o] << 16 | b[o + 1] << 8 | b[o + 2];
        if (type === 0x2F) { t.ended = true; t.len = at; }
        o += n;
      } else if ((st & 0xE0) === 0x80) {
        const note = b[o++], vel = b[o++];
        if (st >> 4 === 9 && vel) { if (on.has(note)) t.bad = true; on.set(note, { ch: st & 15, note, vel, at }); }
        else if (on.has(note)) { t.notes.push({ ...on.get(note), off: at }); on.delete(note); }
        else t.bad = true;
      } else { t.bad = true; break; }
    }
    t.hung = on.size;
    t.bad ||= o !== end || !t.ended;
    o = end;
    out.tracks.push(t);
  }
  out.ok &&= o === b.length;
  return out;
}
{
  const md = `${dir}/../export_midi`;
  await exportSetup(wasm, new Uint8Array(fs.readFileSync(`${md}/export.bkp`)));
  const bytes = exportMidi({ slot: 0, scene: -1 }), m = readMidi(bytes), tr = m.tracks.slice(1);
  check("MIDI: format 1, 384 a quarter, tempo 120, each track whole", m.ok && m.format === 1 && m.ppq === 384 && m.tracks[0].tempo === 500000 &&
        m.tracks.every((t) => !t.bad && !t.hung && t.len === 8 * 4 * 384), `${bytes.length} B, ${m.tracks.length} tracks`);
  check("MIDI: the six tracks with notes (T6 Euclid's alone), named, each on its channel", tr.map((t) => t.name.slice(0, 7)).join() === "T1 kit,T2 knit,T3 knit,T4 knit,T5 knit,T6 knit" &&
        tr.every((t, i) => t.notes.every((n) => n.ch === i)), tr.map((t) => `${t.name}: ${t.notes.length}`).join(", "));
  const ms = (t) => t / 384 * 500, got = tr.flatMap((t) => t.notes).map((n) => ({ ...n, at: ms(n.at), off: ms(n.off) }));
  const want = [], open = new Map();
  let t0 = -1;
  for (const l of fs.readFileSync(`${md}/midi_out.txt`, "utf8").split("\n")) {
    const x = l.match(/^(\d+) ms: ([89])([0-9A-F]) ([0-9A-F]{2}) ([0-9A-F]{2})/);
    if (!x) continue;
    const at = Number(x[1]), key = x[3] + x[4], p = open.get(key);
    if (x[2] === "9") { if (t0 < 0) t0 = at; const n = { ch: parseInt(x[3], 16), note: parseInt(x[4], 16), vel: parseInt(x[5], 16), at: at - t0, off: -1 }; want.push(n); open.set(key, n); }
    else if (p) { p.off = at - t0; open.delete(key); }
  }
  const ord = (a, b) => a.ch - b.ch || a.note - b.note || a.at - b.at, TOL = 9;
  got.sort(ord); want.sort(ord);
  let badNotes = 0, worst = 0;
  for (let i = 0; i < Math.max(got.length, want.length); i++) {
    const g = got[i], w = want[i];
    const ok = g && w && g.ch === w.ch && g.note === w.note && g.vel === w.vel && Math.abs(g.at - w.at) <= TOL && Math.abs(g.off - w.off) <= TOL;
    if (ok) worst = Math.max(worst, Math.abs(g.at - w.at), Math.abs(g.off - w.off));
    else if (badNotes++ < 6) console.log("   file", JSON.stringify(g), "played", JSON.stringify(w));
  }
  check("MIDI: every note is one the sequencer played (track, note, velocity, start, end), and none is missing",
        !badNotes && got.length > 200, `${got.length} in the file, ${want.length} played, ${badNotes} differ, at most ${worst.toFixed(1)} ms apart`);
  // one scene, twice: its own notes from the start
  const one = readMidi(exportMidi({ slot: 0, scene: 1, loops: 2 }));
  check("MIDI: a scene twice, its muted track and kit sound left out", one.ok && one.tracks.every((t) => !t.bad && !t.hung) &&
        one.tracks.slice(1).map((t) => t.name.slice(0, 2)).join() === "T1,T2,T3,T5,T6" && one.tracks[1].notes.length > 0 &&
        one.tracks[1].notes.every((n) => n.note !== 39), one.tracks.slice(1).map((t) => `${t.name}: ${t.notes.length}`).join(", "));
  // in the stems' zip, the same file
  const zip = await exportRender({ slot: 0, scene: 1, loops: 2, stems: true }), solo = exportMidi({ slot: 0, scene: 1, loops: 2 });
  const z = Buffer.from(zip), at = z.indexOf(Buffer.from("notes.mid")) + 9;
  check("MIDI: notes.mid in the stems' zip is the same file", at > 9 && z.subarray(at, at + solo.length).equals(Buffer.from(solo)), `${solo.length} B`);
  // the writer: a note again while it's on, twice at once, past the end, long times
  const w = readMidi(midiFile([{ t: 3, name: "T4 x", notes: [{ at: 0, off: 900, note: 60, vel: 5 }, { at: 400, off: 500, note: 60, vel: 6 },
    { at: 400, off: 700, note: 60, vel: 9 }, { at: 500000, off: 3000000, note: 61, vel: 127 }] }], 93.7, 3000000)).tracks;
  check("MIDI: a note again ends the one before; at once, the louder stays, as long as the longer; long times",
        JSON.stringify(w[1].notes.map((n) => [n.note, n.vel, n.at, n.off])) === "[[60,5,0,400],[60,9,400,700],[61,127,500000,3000000]]" &&
        !w[1].bad && !w[1].hung && w[1].len === 3000000 && w[0].tempo === Math.round(60e6 / 93.7), JSON.stringify(w[1].notes.map((n) => [n.note, n.vel, n.at, n.off])));
  // as written: whatever its chance, condition, tricks, swing, arp, the conductor and MIDI OUT would do
  const raw = readMidi(exportMidi({ slot: 1, scene: 0, loops: 1 })).tracks;
  check("MIDI: every written step as it is (a 1 % step, 8:8, a ratchet, swing, an arp, the conductor, MIDI OUT off)",
        raw[0].tempo === 600000 && JSON.stringify(raw.slice(1).map((t) => t.notes.map((n) => [n.ch, n.note, n.vel, n.at, n.off]))) ===
        "[[[0,36,127,0,48]],[[1,60,100,0,96],[1,62,90,96,192],[1,64,80,384,480],[1,67,80,384,480]]]",
        JSON.stringify(raw.slice(1).map((t) => t.notes.map((n) => [n.ch, n.note, n.vel, n.at, n.off]))));
  // no notes: none
  await exportSetup(wasm, new Uint8Array(fs.readFileSync(`${dir}/../export_len/export_len.bkp`)));
  check("MIDI: a scene without a note has no file", exportMidi({ slot: 0, scene: 1, loops: 1 }) === null, "");
}

// "Read from the FM-1": the page's LIB as tools/make_pages.py makes it
const lib = execFileSync(PY, ["-c", "import sys; sys.path.insert(0, 'tools'); import make_pages; sys.stdout.write(make_pages.export_lib())"],
  { encoding: "utf8", maxBuffer: 1 << 26 });
const USB = new Function(`${lib}\nreturn USB;`)();
const L = new Function(strip(fs.readFileSync("app/web/samples/loom_samples.js", "utf8")) +
  "\nreturn { BANK_HDR, BANK_SIZE, parseHeader, pack7, unpack7, crc32 };")();
// a simulated FM-1 on Web MIDI: the screen reader's HELLO answered with fw, LOOM-8's PING (25), the backup (BU_REQ:
// image in frames of 512 bytes, then BU_END with flags; no answer when backup is false), the bank's commands
// (tests/host/fake_fm1.mjs, as the backup page's test has them; INFO's version info), the update loader's identity
// query (id: the standard build's FM-1_10..., LOOM-8 SD's FM-1_16...)
function fm1(fw, { image = file, flags = 0, backup = true, info = 2, id = "FM-1_10003800" } = {}) {
  const dev = new FakeFM1(L, bank), sent = [];
  const ears = new Set();
  const input = { name: "LOOM-8 FM-1", state: "connected", onmidimessage: null, open: async () => {},
    addEventListener: (t, f) => ears.add(f), removeEventListener: (t, f) => ears.delete(f) };
  const reply = (d) => setTimeout(() => {
    const data = Uint8Array.from(d);
    for (const f of ears) f({ data });
    if (input.onmidimessage) input.onmidimessage({ data });
  }, 0);
  const le32 = (v) => [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, (v >>> 24) & 0xFF];
  const output = { name: "LOOM-8 FM-1", state: "connected", open: async () => {}, send: (d) => {
    d = Array.from(d);
    if (d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x52) {             // the screen reader's HELLO
      sent.push("hello");
      if (d[4] === 1) reply([0xF0, 0x7D, 0x53, 0x52, 1, 1, ...[...`${fw}\0https://x/words/1.json`].map((c) => c.charCodeAt(0)), 0xF7]);
      return;
    }
    if (d[1] === 0x7D && d[2] === 0x46 && d[3] === 0x4C) {             // LOOM-8's own
      sent.push(d[4]);
      if (!/^LOOM-8/.test(fw)) return;
      if (d[4] === 25) return reply([0xF0, 0x7D, 0x46, 0x4C, 25, 0, 0xF7]);
      if (d[4] === 15 && info !== 2) return reply([0xF0, 0x7D, 0x46, 0x4C, 15, info, 0, 0, 0, 0, 0, 0, 0, 0xF7]);
      const r = dev.answer(d[4], d.slice(5, -1));
      if (r) reply([0xF0, 0x7D, 0x46, 0x4C, d[4], ...r, 0xF7]);
      return;
    }
    if (d.length === USB.PB.HS_QUERY.length && d.every((v, i) => v === USB.PB.HS_QUERY[i])) {   // the identity
      sent.push("hs");
      const t = [...[...id].map((c) => c.charCodeAt(0)), ...new Array(27 - id.length).fill(0)];
      return reply([0xF0, ...USB.PB.pack7([0, 0x59, 0x11, 27, 0, 0, ...t, ~t.reduce((a, v) => a + v, 0) & 255]), 0xF7]);
    }
    const f = USB.PB.parseFrame(d);
    sent.push(f ? `frame ${f.cmd}` : "other");
    if (f && f.cmd === 0x70 && /^FM-1_16/.test(id)) return reply(USB.PB.frame(0x70, [0, 0xFF, 0xFF]));   // (LOOM-8 SD's
                                                    // card: its folder listed, empty: fm1-base files.c 0x70)
    if (!f || f.cmd !== USB.PB.BU_REQ || !backup || !/^LOOM-8/.test(fw)) return;
    for (let o = 0; o < image.length; o += 512) reply(USB.PB.frame(USB.PB.BU_REQ, [...le32(o), ...image.subarray(o, o + 512)]));
    reply(USB.PB.frame(USB.PB.BU_END, [...le32(image.length), ...le32(USB.PB.crc32(image)), 0, flags]));
  } };
  return { midi: { inputs: new Map([[0, input]]), outputs: new Map([[0, output]]) }, sent };
}
{
  const { midi, sent } = fm1("LOOM-8 0.18");
  const said = []; let part = 0;
  const got = await USB.readFM1(midi, { status: (t) => said.push(t), progress: (f) => { if (f != null) part = f; } });
  check("read from the FM-1: the backup and its samples, as the backup page saves them", got.file.length === joined.length &&
        got.file.every((v, i) => v === joined[i]) && got.flags === 0, `${got.file.length} B`);
  check("   ... the samples' progress reached 1", part === 1, part);
  check("   ... its status says the samples take a while", said.some((t) => /samples.*up to a minute/.test(t)), said.join(" | "));
  const reads = new Set(["hello", 25, "hs", `frame ${USB.PB.BU_REQ}`, 15, 17]);
  check("   ... nothing written: only HELLO, PING, the identity, the backup's request, INFO and READ sent", sent.every((c) => reads.has(c)),
        [...new Set(sent)].join(" "));
  slots = await exportSetup(wasm, got.file);
  check("   ... set up: the fixture's slots", slots[0] && slots[0].tempo === 1200 && slots[0].scenes === 2, JSON.stringify(slots));
  const n = await exportSamples();
  check("   ... and its samples", n === want, `${n} of ${want}`);
  const w2 = await exportRender({ slot: 0, scene: 0, loops: 1 }, () => {});
  check("   ... and renders a scene", String.fromCharCode(...w2.subarray(0, 4)) === "RIFF" && w2.length > 44 + 4 * 44100, `${w2.length} B`);
  const p = await USB.readFM1(fm1("LOOM-8 0.18", { flags: 1 }).midi);
  check("   taken while playing: its flag (the page says to stop LOOM-8 for unsaved changes)", p.flags === 1, p.flags);
}
{
  // LOOM-8 SD (FM-1_16...): its samples are files on the card, so none read; its mark (LSD1) in the file instead
  const { midi, sent } = fm1("LOOM-8 0.38", { id: "FM-1_16003800" });
  const got = await USB.readFM1(midi);
  const sp = USB.PB.split(got.file);
  check("read from LOOM-8 SD: the backup and its mark, no samples asked for",
        sp.image.length === file.length && sp.sections.map((s) => s.tag).join() === "LSD1" &&
        !sent.includes(15) && !sent.includes(17), `${sp.sections.map((s) => s.tag).join()} | ${[...new Set(sent)].join(" ")}`);
  check("   ... and LOOM-8 SD's card: its folder listed, the MIDI ports kept for a project's samples",
        got.sd && Array.isArray(got.sd.folder) && got.sd.folder.length === 0 && !!got.sd.input && sent.includes("frame 112"),
        got.sd ? `${got.sd.folder.length} files` : "none");
  check("   ... the standard build has no card", (await USB.readFM1(fm1("LOOM-8 0.38").midi)).sd === null, "");
  slots = await exportSetup(wasm, got.file);
  check("   ... set up: the fixture's slots", slots[0] && slots[0].tempo === 1200, JSON.stringify(slots));
}
for (const [what, fw, opts, re] of [
  ["another firmware", "X0X 1.2", {}, /^The FM-1 is running X0X 1\.2, not LOOM-8\. Install LOOM-8 on the install page/],
  ["a LOOM-8 without backup", "LOOM-8 0.4", { backup: false }, /^LOOM-8 didn't answer\. If it's an older LOOM-8 without backup, update it on the Install page\./],
  ["a LOOM-8 too old for its samples", "LOOM-8 0.4", { info: 1 }, /^This LOOM-8 is too old to back up its samples\. Update it/],
]) {
  let m = "(read)";
  try { await USB.readFM1(fm1(fw, opts).midi); } catch (e) { m = e.message; }
  check(`read from the FM-1: ${what}`, re.test(m), m);
}
{
  let m = "(read)";
  try { await USB.readFM1({ inputs: new Map(), outputs: new Map() }); } catch (e) { m = e.message; }
  check("read from the FM-1: none connected", /^No FM-1 running LOOM-8 found\. Connect it by USB/.test(m), m);
}
// LOOM-8 SD's card (app/web/export/sdcard.js, with app/web/card_samples/sfz.js as make_pages.py inlines them): a
// project's table (TAB/PROJn: records of 256 bytes, the path, then hash, size, date) and instruments (INST/PROJn:
// records of 232, a .sfz's path); the files read once, a region's sample gone from the card left out
{
  const SD = new Function(strip(fs.readFileSync("app/web/card_samples/sfz.js", "utf8")) + "\n" +
    strip(fs.readFileSync("app/web/export/sdcard.js", "utf8")) + "\nreturn { cardFolder, projectNeeds, projectCard };")();
  const rec = (n, len, path, size) => { const b = new Uint8Array(n * len), e = new TextEncoder();
    path.forEach((p, i) => { b.set(e.encode(p), i * len); if (size) new DataView(b.buffer).setUint32(i * len + 244, size[i], true); }); return b; };
  const files = new Map([
    ["/FM1/FM-1_16/TAB/PROJ2", rec(32, 256, ["/samples/a.wav", "/samples/big.csp"], [3, 1500])],
    ["/FM1/FM-1_16/INST/PROJ2", rec(8, 232, ["/samples/SFZ/p/p.sfz"])],
    ["/FM1/FM-1_16/PACK/x.CSP", new Uint8Array(9)],
    ["/FM1/FM-1_16/LIST", new Uint8Array(40)],
    ["/samples/a.wav", new Uint8Array([1, 2, 3])], ["/samples/big.csp", new Uint8Array(1500).fill(7)],
    ["/samples/SFZ/p/p.sfz", new TextEncoder().encode("<region> sample=lo.wav key=60\n<region> sample=../hi.wav key=72\n<region> sample=gone.wav\n")],
    ["/samples/SFZ/p/lo.wav", new Uint8Array(10)], ["/samples/SFZ/hi.wav", new Uint8Array(20)]]);
  const reads = [];
  const card = {
    async ls(d) {
      const names = new Map();
      for (const [p, v] of files) if (p.startsWith(d + "/")) { const n = p.slice(d.length + 1).split("/")[0]; names.set(n, { name: n, folder: p.slice(d.length + 1).includes("/"), size: v.length }); }
      return [...names.values()];
    },
    async readFast(p, size, on) {
      if (!files.has(p)) { const e = new Error("none"); e.status = 2; throw e; }
      reads.push(p); if (on) on(files.get(p).length, size || 0); return files.get(p);
    },
  };
  const folder = await SD.cardFolder(card);
  check("LOOM-8 SD: its folder read without its packed copies", folder.length === 3 && !folder.some((f) => f.path.includes("/PACK/")),
        folder.map((f) => f.path).join(" "));
  const need = SD.projectNeeds(folder, 1);
  check("   ... a project's samples (their sizes from its table) and instruments",
        JSON.stringify(need) === '{"samples":[{"path":"/samples/a.wav","size":3},{"path":"/samples/big.csp","size":1500}],"sfz":[{"path":"/samples/SFZ/p/p.sfz","size":null}]}',
        JSON.stringify(need));
  const have = new Map(), said = [];
  reads.length = 0;
  const got = await SD.projectCard(card, folder, 1, have, { status: (s) => said.push(s) });
  check("   ... its files read: the instrument, its regions' samples (the one gone left out), the table's",
        got.map((f) => f.path).join(" ") === "/samples/SFZ/p/p.sfz /samples/a.wav /samples/big.csp /samples/SFZ/p/lo.wav /samples/SFZ/hi.wav",
        got.map((f) => f.path).join(" ") + " | " + said.join(" | "));
  reads.length = 0;
  await SD.projectCard(card, folder, 1, have);
  check("   ... and not read again for the next export", reads.length === 0, reads.join(" "));
  check("   ... a project with nothing on the card: nothing read", (await SD.projectCard(card, folder, 5, have)).length === 0, "");
}
// LOOM-8 SD's wasm (build/card-emu/app.wasm, tools/publish_pages.sh builds it; skipped without it): the card in
// memory made and filled before the app starts (base web_card_new, web_card_put), the backup restored on it, a
// project's scene played
if (fs.existsSync("build/card-emu/app.wasm")) {
  const cw = new Uint8Array(fs.readFileSync("build/card-emu/app.wasm"));
  const card = [{ path: "/FM1/FM-1_16/LIST", data: new Uint8Array(0) }, { path: "/samples/a folder/x.bin", data: new Uint8Array(70000).fill(3) }];
  const sl = await exportSetup(cw, file, card);
  check("LOOM-8 SD's wasm: its card in memory, the backup restored, 16 slots", sl.length === 16 && sl[0] && sl[0].tempo === 1200,
        JSON.stringify(sl.slice(0, 3)));
  const w3 = await exportRender({ slot: 0, scene: 0, loops: 1 }, () => {});
  check("   ... and a scene played", String.fromCharCode(...w3.subarray(0, 4)) === "RIFF" && w3.length > 44 + 4 * 44100, `${w3.length} B`);
} else
  console.log("  skip LOOM-8 SD's wasm (no build/card-emu/app.wasm: tools/publish_pages.sh builds it)");
// the page's scripts, LIB filled in as make_pages.py fills it, node --check'ed (the module one as a module)
{
  const page = fs.readFileSync("app/web/export/index.html", "utf8").replace("/*LIB*/", () => lib);
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "loom-export-"));
  const scripts = [...page.matchAll(/<script( type="module")?>([\s\S]*?)<\/script>/g)];
  let ok = scripts.length === 2;
  scripts.forEach(([, mod, body], i) => {
    const f = path.join(tmp, `s${i}.${mod ? "mjs" : "js"}`);
    fs.writeFileSync(f, body);
    try { execFileSync(process.execPath, ["--check", f], { stdio: "pipe" }); } catch (e) { ok = false; console.log(String(e.stderr)); }
  });
  check("the page's scripts (LIB filled in): node --check", ok, `${scripts.length} scripts`);
}
process.exit(fails ? 1 : 0);
