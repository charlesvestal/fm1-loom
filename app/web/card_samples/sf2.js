// SPDX-License-Identifier: MPL-2.0
// A SoundFont 2 reader (written from the SoundFont 2.04 specification): each preset as a list of SFZ-style regions,
// with the sample audio its zones use. The chunk tables are read first; only the samples the presets use are copied.
//   parseSf2(bytes)   { name, presets: [{ name, bank, program, regions }], samples: [{ name, rate, x, ch, root, cents,
//                     ls, le }] }; presets in bank then program order; throws an Error when bytes are not an SF2

const NOLOOP = 0xFFFFFFFF;
const NGEN = 61;
// generator numbers (spec section 8.1.2)
const G_START = 0, G_STARTLOOP = 2, G_ENDLOOP = 3, G_START_COARSE = 4, G_VIB_PITCH = 6, G_FC = 8, G_Q = 9,
  G_MODLFO_FC = 10, G_MODENV_FC = 11, G_MODLFO_VOL = 13, G_PAN = 17, G_FREQ_MODLFO = 22,
  G_DELAY_VIB = 23, G_FREQ_VIB = 24, G_ATTACK = 34, G_DECAY = 36, G_SUSTAIN = 37, G_RELEASE = 38,
  G_INSTRUMENT = 41, G_KEYS = 43, G_VELS = 44, G_STARTLOOP_COARSE = 45, G_ATTEN = 48, G_ENDLOOP_COARSE = 50,
  G_COARSE = 51, G_FINE = 52, G_SAMPLE = 53, G_MODES = 54, G_ROOT = 58;
// generators a preset zone may not hold (spec section 8.5): sample offsets, keynum, velocity, modes, class, root
const NOT_IN_PRESET = new Set([0, 1, 2, 3, 4, 12, 45, 46, 47, 50, 54, 57, 58]);
// sampleType bits (spec section 7.10)
const ST_RIGHT = 2, ST_LEFT = 4, ST_ROM = 0x8000;

const riffTag = (b, o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
const secs = (tc) => Math.pow(2, tc / 1200);                 // timecents to seconds
const hz = (ac) => 8.176 * Math.pow(2, ac / 1200);           // absolute cents to Hz

// a zero-terminated ASCII name of n bytes or fewer
function nameAt(b, o, n) {
  let s = "";
  for (let i = 0; i < n && b[o + i]; i++) s += String.fromCharCode(b[o + i]);
  return s.trim();
}

// the chunks of a RIFF list body: { id, at, len } each, at the chunk's body
function chunksIn(b, from, to) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), out = [];
  for (let o = from; o + 8 <= to;) {
    const len = v.getUint32(o + 4, true);
    out.push({ id: riffTag(b, o), at: o + 8, len: Math.min(len, to - o - 8) });
    o += 8 + len + (len & 1);
  }
  return out;
}

// a zone's generators: v[g] the amount, has[g] set when present; ranges as lo | hi << 8
function zone() {
  return { v: new Int32Array(NGEN), has: new Uint8Array(NGEN) };
}
function copyZone(z) {
  return { v: z.v.slice(), has: z.has.slice() };
}

// the zones of each record in a header table (phdr or inst): list of zones per record, global zone first or null
function zonesOf(v, hdr, hsize, bagAt, bag, gen, terminal) {
  const nrec = Math.floor(hdr.len / hsize) - (terminal ? 1 : 0), nbag = Math.floor(bag.len / 4) - 1;
  const ngen = Math.floor(gen.len / 4), out = [];
  for (let r = 0; r < nrec; r++) {
    const b0 = v.getUint16(hdr.at + r * hsize + bagAt, true), b1 = v.getUint16(hdr.at + (r + 1) * hsize + bagAt, true);
    const zs = [];
    for (let k = b0; k < b1 && k < nbag; k++) {
      const g0 = v.getUint16(bag.at + k * 4, true), g1 = Math.min(v.getUint16(bag.at + (k + 1) * 4, true), ngen);
      const z = zone();
      for (let g = g0; g < g1; g++) {
        const o = gen.at + g * 4, op = v.getUint16(o, true);
        if (op >= NGEN) continue;
        z.v[op] = op === G_KEYS || op === G_VELS ? v.getUint16(o + 2, true)
          : op === G_INSTRUMENT || op === G_SAMPLE || op === G_MODES || op === G_ROOT ? v.getUint16(o + 2, true)
          : v.getInt16(o + 2, true);
        z.has[op] = 1;
      }
      zs.push(z);
    }
    out.push(zs);
  }
  return out;
}

// a record's zones split into the global zone (or null) and the zones that point at something (link: G_SAMPLE or
// G_INSTRUMENT); each of those starts from the global zone's generators
function withGlobal(zs, link) {
  let glob = null;
  const out = [];
  zs.forEach((z, i) => {
    if (z.has[link]) {
      if (!glob) { out.push(z); return; }
      const m = copyZone(glob);
      for (let g = 0; g < NGEN; g++) if (z.has[g]) { m.v[g] = z.v[g]; m.has[g] = 1; }
      out.push(m);
    } else if (i === 0) glob = z;
  });
  return out;
}

const rangeOf = (z, g, lo) => (z.has[g] ? [z.v[g] & 0xFF, z.v[g] >> 8] : [lo, 127]);

export function parseSf2(bytes) {
  const b = bytes;
  if (!(b instanceof Uint8Array) || b.length < 12 || riffTag(b, 0) !== "RIFF" || riffTag(b, 8) !== "sfbk")
    throw new Error("Not a SoundFont 2 file.");
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const end = Math.min(b.length, 8 + v.getUint32(4, true));
  const ck = {};
  let name = "";
  for (const c of chunksIn(b, 12, end)) {
    if (c.id !== "LIST" || c.len < 4) continue;
    const kind = riffTag(b, c.at);
    for (const s of chunksIn(b, c.at + 4, c.at + c.len)) {
      if (kind === "INFO" && s.id === "INAM") name = nameAt(b, s.at, s.len);
      else if (kind === "sdta" || kind === "pdta") ck[s.id] = s;
    }
  }
  for (const id of ["smpl", "phdr", "pbag", "pgen", "inst", "ibag", "igen", "shdr"])
    if (!ck[id]) throw new Error(`Not a usable SoundFont 2 file: no ${id} chunk.`);

  const smplN = Math.floor(ck.smpl.len / 2);
  const shdr = [];
  for (let i = 0, n = Math.floor(ck.shdr.len / 46) - 1; i < n; i++) {
    const o = ck.shdr.at + i * 46, p = b[o + 40];
    shdr.push({
      name: nameAt(b, o, 20), start: v.getUint32(o + 20, true), end: v.getUint32(o + 24, true),
      ls: v.getUint32(o + 28, true), le: v.getUint32(o + 32, true), rate: v.getUint32(o + 36, true),
      root: p > 127 ? 60 : p, cents: v.getInt8(o + 41), link: v.getUint16(o + 42, true), type: v.getUint16(o + 44, true),
    });
  }
  const instZones = zonesOf(v, ck.inst, 22, 20, ck.ibag, ck.igen, true).map((zs) => withGlobal(zs, G_SAMPLE));
  const presetZones = zonesOf(v, ck.phdr, 38, 24, ck.pbag, ck.pgen, true).map((zs) => withGlobal(zs, G_INSTRUMENT));

  // the sample entries, one per shdr or per left/right pair
  const samples = [], used = new Map();
  function slice(s) {
    const a = Math.min(s.start, smplN), e = Math.max(a, Math.min(s.end, smplN));
    const off = ck.smpl.at + 2 * a;
    return new Int16Array(b.buffer.slice(b.byteOffset + off, b.byteOffset + off + 2 * (e - a)));
  }
  function loopOf(s, n) {
    const ls = s.ls - s.start, le = s.le - s.start;
    return s.le > s.ls && s.ls >= s.start && le <= n ? [ls, le] : [NOLOOP, NOLOOP];
  }
  function monoSample(i) {
    const key = String(i);
    if (used.has(key)) return used.get(key);
    const s = shdr[i], x = slice(s), [ls, le] = loopOf(s, x.length);
    samples.push({ name: s.name, rate: s.rate, x, ch: 1, root: s.root, cents: s.cents, ls, le });
    used.set(key, samples.length - 1);
    return samples.length - 1;
  }
  function stereoSample(l, r) {
    const key = l + ":" + r;
    if (used.has(key)) return used.get(key);
    const sl = shdr[l], xl = slice(sl), xr = slice(shdr[r]), n = Math.min(xl.length, xr.length);
    const x = new Int16Array(2 * n);
    for (let i = 0; i < n; i++) { x[2 * i] = xl[i]; x[2 * i + 1] = xr[i]; }
    const [ls, le] = loopOf(sl, n);
    samples.push({ name: sl.name, rate: sl.rate, x, ch: 2, root: sl.root, cents: sl.cents, ls, le });
    used.set(key, samples.length - 1);
    return samples.length - 1;
  }

  // one region from an instrument zone and a preset zone; null when their ranges do not meet
  function region(iz, pz) {
    const sid = iz.v[G_SAMPLE];
    if (sid >= shdr.length || shdr[sid].type & ST_ROM) return null;
    const [ik0, ik1] = rangeOf(iz, G_KEYS, 0), [pk0, pk1] = rangeOf(pz, G_KEYS, 0);
    const [iv0, iv1] = rangeOf(iz, G_VELS, 0), [pv0, pv1] = rangeOf(pz, G_VELS, 0);
    const lokey = Math.max(ik0, pk0), hikey = Math.min(ik1, pk1);
    const lovel = Math.max(iv0, pv0, 1), hivel = Math.min(iv1, pv1);
    if (lokey > hikey || lovel > hivel) return null;
    const s = shdr[sid];
    const has = (g) => iz.has[g] || (pz.has[g] && !NOT_IN_PRESET.has(g));
    const sum = (g, def) => (iz.has[g] ? iz.v[g] : def) + (pz.has[g] && !NOT_IN_PRESET.has(g) ? pz.v[g] : 0);
    const env = (g, f, def) => (has(g) ? f(sum(g, def)) : -1);
    const mode = iz.v[G_MODES] & 3, loop = mode === 1 ? 3 : mode === 3 ? 4 : 1;
    let ls = NOLOOP, le = NOLOOP;
    if (loop !== 1) {
      ls = s.ls - s.start + iz.v[G_STARTLOOP] + 32768 * iz.v[G_STARTLOOP_COARSE];
      le = s.le - s.start + iz.v[G_ENDLOOP] + 32768 * iz.v[G_ENDLOOP_COARSE];
    }
    const fc = sum(G_FC, 13500), filt = has(G_FC) && fc < 13500;
    const vibDepth = sum(G_VIB_PITCH, 0), modVol = sum(G_MODLFO_VOL, 0), modFc = sum(G_MODLFO_FC, 0);
    return {
      shdr: sid, sample: -1, lokey, hikey, lovel, hivel,
      root: iz.has[G_ROOT] && iz.v[G_ROOT] <= 127 ? iz.v[G_ROOT] : s.root,
      cents: 100 * sum(G_COARSE, 0) + sum(G_FINE, 0) + s.cents,
      volume: -sum(G_ATTEN, 0) / 10,
      pan: clamp(sum(G_PAN, 0) / 5, -100, 100),
      loop, offset: iz.v[G_START] + 32768 * iz.v[G_START_COARSE], ls, le,
      amp_a: env(G_ATTACK, secs, -12000), amp_d: env(G_DECAY, secs, -12000),
      amp_s: env(G_SUSTAIN, (cb) => clamp(100 * Math.pow(10, -cb / 200), 0, 100), 0),
      amp_r: env(G_RELEASE, secs, -12000),
      trigger: 0, seq_len: 1, seq_pos: 1, sw: -1, veltrack: 100, amp: 100, cc1_amp: 0, cc1_pitch: 0, cc1_cut: 0,
      fil: filt ? 1 : 0, cutoff: filt ? hz(fc) : -1, res: sum(G_Q, 0) / 10, fil_keytrack: 0,
      fil_a: -1, fil_d: -1, fil_s: -1, fil_r: -1, fil_depth: has(G_MODENV_FC) ? sum(G_MODENV_FC, 0) : 0,
      plfo_hz: vibDepth ? hz(sum(G_FREQ_VIB, 0)) : 0, plfo_depth: vibDepth,
      plfo_delay: vibDepth && has(G_DELAY_VIB) ? secs(sum(G_DELAY_VIB, -12000)) : 0,
      alfo_hz: modVol ? hz(sum(G_FREQ_MODLFO, 0)) : 0, alfo_depth: modVol / 10,
      flfo_hz: modFc ? hz(sum(G_FREQ_MODLFO, 0)) : 0, flfo_depth: modFc,
    };
  }

  const presets = [];
  presetZones.forEach((pzs, p) => {
    const o = ck.phdr.at + p * 38;
    const regions = [];
    for (const pz of pzs) {
      const izs = instZones[pz.v[G_INSTRUMENT]];
      if (!izs) continue;
      for (const iz of izs) {
        const r = region(iz, pz);
        if (r) regions.push(r);
      }
    }
    // left/right pairs with the same ranges become one stereo region
    const gone = new Set();
    for (let i = 0; i < regions.length; i++) {
      const a = regions[i];
      if (gone.has(i)) continue;
      const sa = shdr[a.shdr];
      if (sa.type & (ST_LEFT | ST_RIGHT)) {
        const j = regions.findIndex((c, k) => k !== i && !gone.has(k) && c.shdr === sa.link &&
          shdr[c.shdr].link === a.shdr && shdr[c.shdr].type & (sa.type & ST_LEFT ? ST_RIGHT : ST_LEFT) &&
          c.lokey === a.lokey && c.hikey === a.hikey && c.lovel === a.lovel && c.hivel === a.hivel);
        if (j >= 0) {
          const [l, r] = sa.type & ST_LEFT ? [a, regions[j]] : [regions[j], a];
          l.sample = stereoSample(l.shdr, r.shdr);
          l.pan = 0;
          regions[i] = l;
          gone.add(j);
          continue;
        }
      }
      a.sample = monoSample(a.shdr);
    }
    presets.push({
      name: nameAt(b, o, 20), program: v.getUint16(o + 20, true), bank: v.getUint16(o + 22, true),
      regions: regions.filter((r, k) => !gone.has(k)).map((r) => { delete r.shdr; return r; }),
    });
  });
  presets.sort((x, y) => x.bank - y.bank || x.program - y.program);
  return { name, presets, samples };
}
