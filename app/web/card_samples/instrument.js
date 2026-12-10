// SPDX-License-Identifier: MPL-2.0
// An instrument (an .sfz's regions, sfz.js, or an SF2 preset's, sf2.js) made into the files the card build plays: one
// flat .sfz and its samples packed (.csp), as tools/sfz_pack.py writes them. Regions that share keys, velocities, round
// robin turn and trigger (a converted instrument's mic or amp layers, mixed by its own knobs) mixed into one sample at
// their levels; a round robin's length the turns it has; the instrument's envelope, filter and LFOs in <global>; muted
// layers and other keyswitches left out, as the FM-1 leaves them.
//   flatInstrument(name, regions, swDefault, audio, opt)   { sfz: text, files: [{ name, data }] } (names under the .sfz's
//       folder; opt.shared { names, done } across the instruments of one folder: their samples written once).
//       audio(region) gives the region's sample: { x: Int16Array (interleaved), ch, rate, root, ls, le, raw }
//       (raw: a packed file's bytes, kept as they are when nothing changes); opt { mono, trim, lut, base }: stereo
//       folded to mono; each region from where its sample sounds (its offset otherwise); the packer's table; the folder
//       for samples ("Samples")

import { packFrames } from "./csp.js";

const SFZ_NONE = 0xFFFFFFFF;
const SFZ_FIL_NAME = { 1: "lpf_2p", 2: "lpf_4p", 3: "hpf_2p", 4: "bpf_2p" };
const SFZ_LOOP_NAME = { 1: "no_loop", 2: "one_shot", 3: "loop_continuous", 4: "loop_sustain" };
const fmtNum = (v) => String(Math.round(v * 10000) / 10000);
const safeName = (s) => s.replace(/[\\/:*?"<>|\x00-\x1f]/g, "_").replace(/^\.+/, "_").slice(0, 60) || "sample";

// the first frame from `at` within 40 dB of the sample's peak, less 3 ms: where it sounds
function soundsAt(a, at) {
  const { x, ch, rate } = a, n = x.length / ch;
  let pk = 0;
  for (let i = at * ch; i < x.length; i++) pk = Math.max(pk, Math.abs(x[i]));
  if (!pk) return at;
  for (let f = at; f < n; f++)
    for (let c = 0; c < ch; c++)
      if (Math.abs(x[f * ch + c]) >= pk * 0.01) return Math.max(at, f - Math.floor(0.003 * rate));
  return at;
}
function foldMono(x) {                                 // stereo interleaved to mono, (L + R) / 2
  const m = new Int16Array(x.length >> 1);
  for (let i = 0; i < m.length; i++) m[i] = (x[2 * i] + x[2 * i + 1]) >> 1;
  return m;
}

// x (ch interleaved) resampled by f (its frames times f: f > 1 lower when played at the same rate): a windowed sinc,
// 16 taps a side, Blackman, its cutoff at the lower rate's Nyquist (a few cents' change: no change heard but the pitch)
function resample(x, ch, f) {
  const n = x.length / ch, m = Math.floor(n * f), y = new Float64Array(m * ch), fc = Math.min(1, f), W = 16;
  for (let i = 0; i < m; i++) {
    const t = i / f, t0 = Math.floor(t);
    for (let c = 0; c < ch; c++) {
      let acc = 0, ws = 0;
      for (let k = t0 - W + 1; k <= t0 + W; k++) {
        const u = t - k, v = (u / W + 1) / 2;
        if (v <= 0 || v >= 1) continue;
        const w = 0.42 - 0.5 * Math.cos(2 * Math.PI * v) + 0.08 * Math.cos(4 * Math.PI * v);
        const sc = u === 0 ? fc : Math.sin(Math.PI * fc * u) / (Math.PI * u), h = sc * w;
        ws += h;
        if (k >= 0 && k < n) acc += x[k * ch + c] * h;
      }
      y[i * ch + c] = ws ? acc / ws : 0;
    }
  }
  return y;
}

export async function flatInstrument(name, regions, swDefault, audio, opt) {
  const base = opt.base || "Samples";
  const sw = swDefault >= 0 ? swDefault : (regions.find((r) => r.sw >= 0) || { sw: -1 }).sw;
  const kept = regions.filter((r) => !(r.sw >= 0 && r.sw !== sw) && r.volume > -60 && r.amp > 0 && r.trigger <= 1);
  // velocity layers that play the same sample at the same pitch over the same keys: one region over their velocities
  // (the FM-1 scales the level by velocity itself), at the level of the one that holds velocity 100, else the loudest
  const same = new Map();
  for (const r of kept) {
    const k = [r.sample ?? r.path, r.lokey, r.hikey, r.seq_pos, r.trigger, r.root, r.cents, r.offset, r.ls, r.le].join(" ");
    if (!same.has(k)) same.set(k, []);
    same.get(k).push(r);
  }
  const keep = [];                                 // (in the file's order: its first region's place)
  for (const rr of same.values()) {
    if (rr.length === 1) { keep.push(rr[0]); continue; }
    const at = rr.find((r) => r.lovel <= 100 && r.hivel >= 100) || rr.reduce((a, b) => (b.volume > a.volume ? b : a));
    keep.push({ ...at, lovel: Math.min(...rr.map((r) => r.lovel)), hivel: Math.max(...rr.map((r) => r.hivel)) });
  }
  const zones = new Map(), turns = new Map();
  for (const r of keep) {
    const z = [r.lokey, r.hikey, r.lovel, r.hivel, r.seq_pos, r.trigger].join(" ");
    if (!zones.has(z)) zones.set(z, []);
    zones.get(z).push(r);
    const t = [r.lokey, r.hikey, r.lovel, r.hivel, r.trigger].join(" ");
    turns.set(t, Math.max(turns.get(t) || 1, r.seq_pos));
  }
  const first = keep.find((r) => r.trigger === 0) || keep[0];
  const lines = [`// written for LOOM-8's card build from ${name}`, "<global>"];
  if (first) {
    for (const [k, op] of [["amp_a", "ampeg_attack"], ["amp_d", "ampeg_decay"], ["amp_s", "ampeg_sustain"],
      ["amp_r", "ampeg_release"], ["fil_a", "fileg_attack"], ["fil_d", "fileg_decay"], ["fil_s", "fileg_sustain"],
      ["fil_r", "fileg_release"]])
      if (first[k] >= 0) lines.push(`${op}=${fmtNum(first[k])}`);
    for (const [k, op] of [["veltrack", "amp_veltrack"], ["amp", "amplitude"], ["cc1_amp", "amplitude_oncc1"],
      ["cc1_pitch", "pitch_oncc1"], ["cc1_cut", "cutoff_oncc1"], ["res", "resonance"], ["fil_keytrack", "fil_keytrack"],
      ["fil_depth", "fileg_depth"], ["plfo_hz", "pitchlfo_freq"], ["plfo_depth", "pitchlfo_depth"],
      ["plfo_delay", "pitchlfo_delay"], ["alfo_hz", "amplfo_freq"], ["alfo_depth", "amplfo_depth"],
      ["flfo_hz", "fillfo_freq"], ["flfo_depth", "fillfo_depth"], ["pan", "pan"]]) {
      if (k === "pan" && !keep.every((r) => r.pan === first.pan)) continue;   // (regions panned apart, a stereo
                                                   // pair of mono samples: mixed, so the instrument centred)
      if (first[k] !== 0 || k === "veltrack" || k === "amp") lines.push(`${op}=${fmtNum(first[k])}`);
    }
    if (first.fil) lines.push("fil_type=" + SFZ_FIL_NAME[first.fil]);
    if (first.cutoff >= 0) lines.push("cutoff=" + fmtNum(first.cutoff));
  }
  const sh = opt.shared || {}, made = new Map(), names = sh.names || new Set(), cache = new Map(), done = sh.done || new Map();
  const get = async (r) => { const k = r.sample ?? r.path; if (!cache.has(k)) cache.set(k, await audio(r)); return cache.get(k); };
  const nameFor = (stem) => {
    let n = safeName(stem), k = 2;
    while (names.has(n.toLowerCase())) n = safeName(stem) + "_" + k++;
    names.add(n.toLowerCase());
    return `${base}/${n}.csp`;
  };
  const stemOf = (r) => (r.name || r.path || "sample").replace(/^.*\//, "").replace(/\.[^.]*$/, "");
  let n = 0;
  for (const [z, rr0] of zones) {
    const zz = z.split(" ").map(Number), r0 = rr0[0];
    let rr = rr0;
    if (rr.length > 1 && rr.every((r) => (r.sample ?? r.path) === (r0.sample ?? r0.path) && r.root === r0.root)) {
      // one sample played as a pair (or more), detuned and panned apart (a SoundFont's chorus): one region at their
      // tuning's middle, their levels' sum (as two copies sum)
      const cents = Math.round(rr.reduce((a, r) => a + r.cents, 0) / rr.length);
      const vol = 10 * Math.log10(rr.reduce((a, r) => a + Math.pow(10, r.volume / 10), 0));
      rr = [{ ...r0, cents, volume: vol }];
    }
    if (rr.length > 1) {                           // (layers: the region plays at the loudest one's root and tuning,
      const ref = rr.reduce((a, b) => (b.volume > a.volume ? b : a));   // each other one resampled so it still
      rr = [ref, ...rr.filter((r) => r !== ref)];  // sounds at its own pitch: microphones tuned a few cents apart)
    }
    const rz = rr[0];                              // (the zone's region as it plays: its root and tuning)
    let file, vol, off, loopAt = 0, mixed = false;
    const rel = r0.trigger === 1;
    if (rr.length === 1) {                         // one sample: packed as it is, its offset and volume as opcodes
      const r = rr[0], a = await get(r), k = r.sample ?? r.path;
      if (done.has(k)) file = done.get(k);       // (another instrument of the batch wrote it already)
      else {
        if (!made.has(k)) made.set(k, { name: nameFor(stemOf(r)), a });
        file = made.get(k).name;
      }
      vol = r.volume;
      off = opt.trim && !rel ? soundsAt(a, Math.min(r.offset, a.x.length / a.ch)) : r.offset;
    } else {                                       // layers mixed at their levels, each from its offset
      const got = [];
      for (const r0_ of rr) {
        let r = r0_, a = await get(r);
        if (got.length && a.rate !== got[0].a.rate) continue;
        const d = (r.root - rz.root) * 100 + r.cents - rz.cents;   // (its pitch over the first's, cents)
        if (d) {
          const f = Math.pow(2, -d / 1200);
          a = { ...a, x: resample(a.x, a.ch, f) };
          r = { ...r, offset: Math.floor(r.offset * f) };
        }
        got.push({ r, a });
      }
      const shift = opt.trim && !rel ? Math.min(...got.map(({ r, a }) => soundsAt(a, r.offset) - r.offset)) : 0;
      const ch = Math.max(...got.map(({ a }) => a.ch));
      const len = Math.max(...got.map(({ r, a }) => Math.max(0, a.x.length / a.ch - r.offset - shift)));
      const m = new Float64Array(len * ch);
      for (const { r, a } of got) {
        const gain = Math.pow(10, r.volume / 20) * r.amp / 100, at = r.offset + shift, nf = a.x.length / a.ch - at;
        for (let f = 0; f < nf; f++)
          for (let c = 0; c < ch; c++) m[f * ch + c] += a.x[(at + f) * a.ch + (a.ch === ch ? c : 0)] * gain;
      }
      let pk = 1;
      for (let i = 0; i < m.length; i++) pk = Math.max(pk, Math.abs(m[i]));
      const scale = Math.min(1, 32000 / pk), x = new Int16Array(m.length);
      for (let i = 0; i < m.length; i++) x[i] = Math.round(m[i] * scale);
      const a0 = got[0].a;
      loopAt = got[0].r.offset + shift;
      const ls = a0.le !== SFZ_NONE && a0.ls >= loopAt ? a0.ls - loopAt : SFZ_NONE, le = ls === SFZ_NONE ? SFZ_NONE : a0.le - loopAt;
      file = nameFor(stemOf(rz) + "_mix");
      made.set("mix:" + file, { name: file, a: { x, ch, rate: a0.rate, root: a0.root, ls, le } });
      vol = scale < 1 ? -20 * Math.log10(scale) : 0;
      off = 0;
      mixed = true;
    }
    n++;
    const reg = ["<region>", "sample=" + file, `lokey=${zz[0]}`, `hikey=${zz[1]}`, `lovel=${zz[2]}`, `hivel=${zz[3]}`,
      `pitch_keycenter=${rz.root}`];
    if (rz.cents) reg.push(`tune=${rz.cents}`);
    if (Math.abs(vol) > 0.01) reg.push("volume=" + fmtNum(vol));
    if (off) reg.push(`offset=${off}`);
    if (rz.loop) reg.push("loop_mode=" + SFZ_LOOP_NAME[rz.loop]);
    if (rz.le !== SFZ_NONE && !mixed) reg.push(`loop_start=${rz.ls}`, `loop_end=${rz.le}`);
    else if (rz.le !== SFZ_NONE && mixed && rz.ls >= loopAt) reg.push(`loop_start=${rz.ls - loopAt}`, `loop_end=${rz.le - loopAt}`);
    if (rel) reg.push("trigger=release");
    const t = turns.get([zz[0], zz[1], zz[2], zz[3], zz[5]].join(" "));
    if (t > 1) reg.push(`seq_length=${t}`, `seq_position=${zz[4]}`);
    lines.push(reg.join(" "));
  }
  const files = [];
  for (const [k, m] of made) if (!(typeof k === "string" && k.startsWith("mix:"))) done.set(k, m.name);   // (a mix: its own)
  for (const { name: fname, a } of made.values()) {
    let { x, ch } = a;
    if (a.raw && !(opt.mono && ch === 2)) { files.push({ name: fname, data: a.raw }); continue; }
    if (opt.mono && ch === 2) { x = foldMono(x); ch = 1; }
    const frames = x.length / ch, loop = a.le !== SFZ_NONE && a.le > a.ls && a.le <= frames;
    files.push({ name: fname, data: packFrames(x, { ch, rate: a.rate, frames, root: a.root || 60,
      ls: loop ? a.ls : 0, le: loop ? a.le : 0 }, opt.lut) });
  }
  return { sfz: lines.join("\n") + "\n", files, regions: n };
}
