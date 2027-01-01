// SPDX-License-Identifier: MPL-2.0
// LOOM-8's WAV export (the export page's worker, and tests/host/export_web.mjs): the emulator's app.wasm, a backup
// file restored into it (the projects, then the samples through LOOM-8's own SysEx, as the backup page sends them),
// a project's song or a scene played to its end faster than real time, written as a 16-bit WAV. The wasm's clock
// never moves, so its overload guard sees 0 %: every voice sounds, and a project always gives the same file.

const BACKUP_MAGIC = 0x42384D4C;                   // "LM8B" (app.h APP_BACKUP_MAGIC)
const BLOCK = 1024, RATE = 44100, TAIL_MAX = 20, QUIET = 1e-4, QUIET_S = 1;   // -80 dBFS for one second

let ex = null, mem = null, extrasFn = null;
const u32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
const CRC_T = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
function crc32(b) {                                // zlib's, as base's backup page checks the file
  let c = 0xFFFFFFFF;
  for (let i = 0; i < b.length; i++) c = CRC_T[(c ^ b[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

/** fn: a function that returns the backup page's EXTRAS (app/web/backup/extras.js), for the samples */
export function useExtras(fn) { extrasFn = fn; }

// a file -> {image: the backup itself, sections: [{tag, data}]}, laid out as base/web/backup/index.html's split
// reads it; throws in plain words. The objects' CRCs are the wasm's to check (loom_x_restore).
function split(file) {
  const bad = () => new Error("This backup is damaged.");
  if (file.length < 4 || u32(file, 0) !== BACKUP_MAGIC) throw new Error("That file is not a LOOM-8 backup.");
  if (file.length < 20 || u32(file, 12) !== crc32(file.subarray(0, 12))) throw bad();
  let pos = 16;
  for (let k = 0, n = file[6]; k < n; k++) {
    if (pos + 8 > file.length) throw bad();
    pos += 8 + (file[pos + 2] | file[pos + 3] << 8);
  }
  if (pos + 4 > file.length) throw bad();
  const image = file.subarray(0, pos + 4), sections = [];
  for (let at = pos + 4; at < file.length;) {
    if (at + 8 > file.length) throw bad();
    const tag = String.fromCharCode(...file.subarray(at, at + 4)), ln = u32(file, at + 4);
    if (at + 8 + ln + 4 > file.length) throw bad();
    const data = file.subarray(at + 8, at + 8 + ln);
    if (u32(file, at + 8 + ln) !== crc32(data)) throw bad();
    sections.push({ tag, data });
    at += 8 + ln + 4;
  }
  return { image, sections };
}

// card: LOOM-8 SD's files [{path, data}] (the export page reads them from the FM-1's card), put on the wasm's card in
// memory before the app starts (base/web/emu/emu_web.c web_card_new, web_card_put)
async function boot(wasm, card = null) {
  const wasi = new Proxy({
    clock_time_get: (id, p, out) => { new DataView(mem.buffer).setBigUint64(out, 0n, true); return 0; },   // time stands still
    fd_prestat_get: () => 8,   // (no folders: WASI's EBADF)
    fd_write: (fd, iov, n, out) => { new DataView(mem.buffer).setUint32(out, 0, true); return 0; },
  }, { get: (t, k) => (k in t ? t[k] : () => 0) });
  const { instance } = await WebAssembly.instantiate(wasm, { wasi_snapshot_preview1: wasi, env: new Proxy({}, { get: () => () => 0 }) });
  ex = instance.exports; mem = ex.memory;
  if (ex._initialize) ex._initialize();
  if (card) {
    if (!ex.web_card_new) throw new Error("This page can't play LOOM-8 SD's samples. Reload the page to try again.");
    const bytes = card.reduce((n, f) => n + f.data.length + 4096, 0);
    const rc = ex.web_card_new(Math.max(32768, Math.ceil(bytes * 1.2 / 512) + 8192));   // (16 MB at least: FAT's room)
    if (rc) throw new Error("There isn't enough memory for the card's samples. Close other tabs and try again.");
    const enc = new TextEncoder();
    for (const f of card) {
      const name = enc.encode(f.path + "\0"), p = ex.web_alloc(name.length), d = ex.web_alloc(f.data.length);
      new Uint8Array(mem.buffer, p, name.length).set(name);
      new Uint8Array(mem.buffer, d, f.data.length).set(f.data);
      const r = ex.web_card_put(p, d, f.data.length);
      ex.web_free(p); ex.web_free(d);
      if (r) throw new Error(`The card's file ${f.path} didn't fit in the page's memory.`);
    }
  }
  ex.web_master(4096);
  ex.web_boot();
  ex.web_render(BLOCK);
}

// a link to the wasm for extras.js, as base's backup page gives it a USB one (send, read(ms), lost): a frame goes in
// through loom_x_sx; the app's answers (several frames at once, perhaps) come out of loom_x_out as it runs
function wasmLink() {
  const queue = [], room = 1024;                   // web.c's x_sx
  const take = () => {
    const n = ex.loom_x_out_len();
    if (!n) return;
    const out = new Uint8Array(mem.buffer, ex.loom_x_out(), n).slice();
    ex.loom_x_out_clear();
    for (let i = out.indexOf(0xF0); i >= 0;) {
      const j = out.indexOf(0xF7, i);
      if (j < 0) break;
      queue.push(out.slice(i, j + 1));
      i = out.indexOf(0xF0, j + 1);
    }
  };
  return {
    lost: false,
    send(bytes) {
      if (bytes.length > room) throw new Error("A piece of the samples is too big to send.");
      new Uint8Array(mem.buffer, ex.loom_x_sx_buf(), bytes.length).set(bytes);
      ex.loom_x_sx(bytes.length);
      ex.web_render(128);
      take();
      return true;
    },
    async read(ms) {                               // (the app runs as the wasm renders: up to ~1 s of its time)
      for (let k = 0; !queue.length && k < 50; k++) { ex.web_render(BLOCK); take(); }
      return queue.shift() || null;
    },
  };
}

/** the backup in file (bytes) set up in a fresh app.wasm: the three slots, {slot, tempo (x10), scenes} or null */
export async function exportSetup(wasm, file, card = null) {
  const { image, sections } = split(file);
  await boot(wasm, card);
  if (image.length > ex.loom_x_buf_max()) throw new Error("This backup is damaged.");
  new Uint8Array(mem.buffer, ex.loom_x_buf(), image.length).set(image);
  const rc = ex.loom_x_restore(image.length);
  if (rc === 3) throw new Error("That file is not a backup of this LOOM-8. Update this page, or the FM-1.");
  if (rc) throw new Error("This backup is damaged.");
  const smp = sections.find((s) => s.tag === "LSMP");
  if (smp) {
    const lib = extrasFn && extrasFn().find((e) => e.tag === "LSMP");
    if (!lib) throw new Error("This page can't read the samples in this backup.");
    await lib.restore(wasmLink(), smp.data);
  }
  const n = ex.loom_x_nslot ? ex.loom_x_nslot() : 3;
  return Array.from({ length: n }, (_, slot) => slot).map((slot) => {
    const v = ex.loom_x_slot(slot) >>> 0;
    return v ? { slot, tempo: v & 0xFFFF, scenes: v >>> 16 & 0xFF } : null;
  });
}

/** after exportSetup: the samples in the wasm's bank (samples.c INFO 15, as extras.js reads it) */
export async function exportSamples() {
  const link = wasmLink();
  link.send([0xF0, 0x7D, 0x46, 0x4C, 15, 0, 0xF7]);
  for (let p; (p = await link.read(0));) if (p[4] === 15) return p[10];
  throw new Error("LOOM-8 stopped answering.");
}

/** after exportSetup: a slot's song slots (-1: empty) and scenes (bit s: scene s + 1) */
export function exportOpen(slot) {
  const song = ex.loom_x_open(slot);
  // LOOM-8 SD: its card's samples loaded (in the background, as on the FM-1) before anything plays: up to a minute of
  // its time
  for (let k = 0; ex.loom_x_card_busy && ex.loom_x_card_busy() && k < (60 * RATE) / BLOCK; k++) ex.web_render(BLOCK);
  return { song, scenes: ex.loom_x_scenes() >>> 0 };
}

// track t's name as its file has it ("knit-round-sub") and as it reads ("knit round sub")
const trkName = (t) => new TextDecoder().decode(new Uint8Array(mem.buffer, ex.loom_x_trk_name(t), 32)).split("\0")[0];

/** pick {slot, scene (-1: the song), loops}: the patterns' notes as they are written (no groove, players, conductor,
 *  chances or tricks: app/render.c render_midi) as a MIDI file's bytes, or null without a note. Nothing plays */
export function exportMidi(pick) {
  exportOpen(pick.slot);
  return midiOf(pick, (ex.loom_x_slot(pick.slot) & 0xFFFF) / 10);
}
const PPQ = 384;
function midiOf(pick, tempo) {
  ex.loom_x_midi_song(pick.scene, pick.loops || 1);
  const slots = ex.loom_x_midi_slots(), tracks = [], meters = [];   // (each slot's time signature, where it changes)
  let end = 0;
  for (let k = 0; k < slots; k++) {
    const v = ex.loom_x_midi_slot(k), six = v >>> 8 & 255, den = 16 / (v & 255), num = six * den / 16;
    const was = meters[meters.length - 1];
    if (!was || was.num !== num || was.den !== den) meters.push({ at: end, num, den });
    end += (v >>> 16) * six * PPQ / 4;
  }
  for (let t = 0; t < 8; t++) {
    const notes = [];
    for (let k = 0; k < slots; k++) {
      const n = ex.loom_x_midi(t, k), v = new DataView(mem.buffer, ex.loom_x_midi_ev(), n * 12);
      for (let i = 0; i < n * 12; i += 12) {
        const at = v.getUint32(i, true);
        if (at < end) notes.push({ at, off: Math.min(end, at + v.getUint32(i + 4, true)), note: v.getUint8(i + 8), vel: v.getUint8(i + 9) });
      }
    }
    if (notes.length) tracks.push({ t, name: `T${t + 1} ${trkName(t)}`.trim(), notes });
  }
  return tracks.length ? midiFile(tracks, tempo, end, meters) : null;
}
/** a standard MIDI file (format 1): the tempo and the time signatures [{at, num, den}] (4/4), then a track for each of tracks {t, name, notes: [{at, off,
 *  note, vel}]} on its channel (t from 0), all as long as end. A note on again ends the one before (at the same time,
 *  the louder stays), so each on has its own off */
export function midiFile(tracks, tempo, end, meters = [{ at: 0, num: 4, den: 4 }]) {
  const enc = new TextEncoder();
  const vlq = (n) => { const b = [n & 127]; while ((n = Math.floor(n / 128))) b.unshift(n & 127 | 128); return b; };
  const meta = (type, data) => [0xFF, type, ...vlq(data.length), ...data];
  const chunk = (id, d) => [...enc.encode(id), d.length >>> 24, d.length >>> 16 & 255, d.length >>> 8 & 255, d.length & 255].concat(d);
  const track = (evs) => {                         // evs [{at, b}], in order
    let out = [], now = 0;
    for (const e of evs) { out.push(...vlq(e.at - now), ...e.b); now = e.at; }
    return chunk("MTrk", out.concat(vlq(end - now), meta(0x2F, [])));
  };
  const us = Math.round(60e6 / tempo);
  let out = chunk("MThd", [0, 1, 0, tracks.length + 1, PPQ >> 8, PPQ & 255])
    .concat(track([{ at: 0, b: meta(0x51, [us >> 16, us >> 8 & 255, us & 255]) }, ...meters.map((m) => ({ at: m.at, b: meta(0x58, [m.num, Math.log2(m.den), 96 / m.den, 8]) }))]));
  for (const { t, name, notes } of tracks) {
    const evs = [{ at: 0, o: -1, b: meta(0x03, [...enc.encode(name)]) }], last = new Map();
    const kept = [];
    for (const n of [...notes].sort((a, b) => a.at - b.at || a.note - b.note || b.vel - a.vel)) {
      const p = last.get(n.note);
      if (p && p.at === n.at) { p.off = Math.max(p.off, n.off); continue; }
      if (p && p.off > n.at) p.off = n.at;
      const c = { ...n };
      last.set(n.note, c);
      kept.push(c);
    }
    for (const n of kept) {
      evs.push({ at: n.at, o: 1, b: [0x90 | t, n.note, n.vel] }, { at: n.off, o: 0, b: [0x80 | t, n.note, 0] });
    }
    evs.sort((a, b) => a.at - b.at || a.o - b.o);  // (offs first: a note again at once is off, then on)
    out = out.concat(track(evs));
  }
  return new Uint8Array(out);
}

/** pick {slot, scene (-1: the song), loops, stems}: the WAV's bytes; progress(0..1) as it goes. With stems, a zip
 *  (stored) of the master and tracks 1-8 on their own, stereo: the engine's track taps (web.c loom_x_tap_block), each
 *  track at its level, with its pan and its sound's width, without the sends' effects and the master; all the master's
 *  length */
export async function exportRender(pick, progress = () => {}) {
  exportOpen(pick.slot);
  const stems = !!pick.stems, shape = stems ? ex.loom_x_tap_shape() >>> 0 : 0;
  const B = stems ? shape & 0xFFFF : BLOCK, CH = shape >>> 16;   // (stems: a render block at a time, the taps beside it)
  const tempo = (ex.loom_x_slot(pick.slot) & 0xFFFF) / 10, mid = stems ? midiOf(pick, tempo) : null;   // (as written: nothing plays)
  if (stems) ex.loom_x_taps(1);
  const bars = ex.loom_x_start(pick.scene, pick.loops || 1);
  const expect = Math.max(1, bars * 4 * 60 / tempo * RATE);
  const chunks = [], trk = stems ? Array.from({ length: 8 }, () => []) : null;
  let frames = 0, quiet = 0, tail = 0, ended = false;
  for (;;) {
    ex.web_render(B);
    const l = new Float32Array(mem.buffer, ex.web_out_l(), B), r = new Float32Array(mem.buffer, ex.web_out_r(), B);
    const pcm = new Int16Array(B * 2);
    let loud = 0;
    for (let i = 0; i < B; i++) {
      const a = Math.max(-1, Math.min(1, l[i])), b = Math.max(-1, Math.min(1, r[i]));
      pcm[2 * i] = Math.round(a * 32767); pcm[2 * i + 1] = Math.round(b * 32767);
      loud = Math.max(loud, Math.abs(a), Math.abs(b));
    }
    chunks.push(pcm);
    if (stems) {
      const at = ex.loom_x_tap_block();
      if (!at) throw new Error("The stems got out of step. Reload the page to try again.");
      const tap = new Int16Array(mem.buffer, at, B * CH);   // (a frame: track t's left on 2t, its right on 2t + 1)
      for (let t = 0; t < 8; t++) {
        const m = new Int16Array(B * 2);
        for (let i = 0; i < B; i++) { m[2 * i] = tap[i * CH + 2 * t]; m[2 * i + 1] = tap[i * CH + 2 * t + 1]; }
        trk[t].push(m);
      }
    }
    frames += B;
    if (!ended && !ex.loom_x_playing()) ended = true;
    if (ended) {                                   // the tail: until one second's blocks all peak under -80 dBFS
      tail += B;
      quiet = loud < QUIET ? quiet + B : 0;
      if (quiet >= QUIET_S * RATE || tail >= TAIL_MAX * RATE) break;
    } else if (frames % (BLOCK * 32) === 0) {
      progress(Math.min(0.99, frames / expect));
      await new Promise((res) => setTimeout(res, 0));   // (the worker answers messages between bursts)
    }
  }
  progress(1);
  if (!stems) return wavOf(chunks, frames);
  const files = [{ name: "master.wav", chunks, ch: 2 }];
  for (let t = 0; t < 8; t++) {
    const tag = trkName(t).toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
    files.push({ name: `T${t + 1}${tag ? "-" + tag : ""}.wav`, chunks: trk[t], ch: 2 });
  }
  const ents = files.map((f) => ({ name: f.name, parts: [wavHead(frames, f.ch), ...f.chunks.map((c) => new Uint8Array(c.buffer))] }));
  if (mid) ents.push({ name: "notes.mid", parts: [mid] });
  return zipOf(ents);
}

// a zip of files {name, parts: [Uint8Array]} stored (no compression), as any unzip reads it
function zipOf(files) {
  const enc = new TextEncoder(), DOS_DATE = (2026 - 1980) << 9 | 1 << 5 | 1;
  const ents = files.map((f) => {
    const name = enc.encode(f.name);
    let c = 0xFFFFFFFF, size = 0;
    for (const p of f.parts) { for (let i = 0; i < p.length; i++) c = CRC_T[(c ^ p[i]) & 0xFF] ^ (c >>> 8); size += p.length; }
    return { name, parts: f.parts, size, crc: (c ^ 0xFFFFFFFF) >>> 0 };
  });
  const total = ents.reduce((n, e) => n + 30 + e.name.length + e.size + 46 + e.name.length, 22);
  const out = new Uint8Array(total), v = new DataView(out.buffer);
  const head = (o, sig, e, central, at) => {
    v.setUint32(o, sig, true); o += 4;
    if (central) { v.setUint16(o, 20, true); o += 2; }
    v.setUint16(o, 20, true); v.setUint16(o + 2, 0, true); v.setUint16(o + 4, 0, true);   // version, flags, stored
    v.setUint16(o + 6, 0, true); v.setUint16(o + 8, DOS_DATE, true);
    v.setUint32(o + 10, e.crc, true); v.setUint32(o + 14, e.size, true); v.setUint32(o + 18, e.size, true);
    v.setUint16(o + 22, e.name.length, true); v.setUint16(o + 24, 0, true); o += 26;
    if (central) { o += 10; v.setUint32(o, at, true); o += 4; }   // (comment, disk, attributes: 0)
    out.set(e.name, o);
    return o + e.name.length;
  };
  let o = 0;
  for (const e of ents) {
    e.at = o;
    o = head(o, 0x04034B50, e, false);
    for (const p of e.parts) { out.set(p, o); o += p.length; }
  }
  const cd = o;
  for (const e of ents) o = head(o, 0x02014B50, e, true, e.at);
  v.setUint32(o, 0x06054B50, true); v.setUint16(o + 8, ents.length, true); v.setUint16(o + 10, ents.length, true);
  v.setUint32(o + 12, o - cd, true); v.setUint32(o + 16, cd, true);
  return out;
}

// a 16-bit 44.1 kHz WAV's header, ch channels, frames long
function wavHead(frames, ch) {
  const data = frames * 2 * ch, out = new Uint8Array(44), v = new DataView(out.buffer);
  const str = (o, s) => { for (let i = 0; i < 4; i++) out[o + i] = s.charCodeAt(i); };
  str(0, "RIFF"); v.setUint32(4, 36 + data, true); str(8, "WAVE");
  str(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, ch, true);
  v.setUint32(24, RATE, true); v.setUint32(28, RATE * 2 * ch, true); v.setUint16(32, 2 * ch, true); v.setUint16(34, 16, true);
  str(36, "data"); v.setUint32(40, data, true);
  return out;
}

function wavOf(chunks, frames) {
  const data = frames * 4, out = new Uint8Array(44 + data), v = new DataView(out.buffer);
  const str = (o, s) => { for (let i = 0; i < 4; i++) out[o + i] = s.charCodeAt(i); };
  str(0, "RIFF"); v.setUint32(4, 36 + data, true); str(8, "WAVE");
  str(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 2, true);
  v.setUint32(24, RATE, true); v.setUint32(28, RATE * 4, true); v.setUint16(32, 4, true); v.setUint16(34, 16, true);
  str(36, "data"); v.setUint32(40, data, true);
  let o = 44;
  for (const c of chunks) { out.set(new Uint8Array(c.buffer), o); o += c.byteLength; }
  return out;
}
