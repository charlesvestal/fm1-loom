// SPDX-License-Identifier: MPL-2.0
// fm1-base's packed card file (CSP1, cdd.h's 4-bit DPCM: base/lib/cards card.c cs_pack_begin / cs_pack_step, dd4enc.c) made in
// the browser, so a long sample goes to the card packed and the FM-1 plays it at once (no packing on the device). The
// same as the FM-1's, byte for byte (tests/host/csp_test.mjs checks it against tools/pack_csp.c's encoder):
//   parseWav(bytes)       the WAV as card.c cs_wav_parse reads it: { ch, rate, frames, fmt, data, bpf, root, ls, le,
//                         ncut, cut } or null (not one the FM-1 plays)
//   int16Frames(b, w)     its frames as int16, channels interleaved (card.c cs_conv)
//   packCsp(bytes)        the CSP1 file (Uint8Array), or null (a second argument, the old format's table, not read)
//   packFrames(x, w)      int16 frames packed as a CSP1 file: w { ch, rate, frames, root, ls, le }
//   unpackCsp(bytes)      a CSP1 file decoded as the FM-1 plays it (card.c dd_sector): { rate, ch, x: Int16Array } or null

const CS_U8 = 1, CS_S16 = 2, CS_S24 = 3, CS_S32 = 4, CS_F32 = 5;
const CS_NCUT = 32, CS_CUT_MIN = 64, CSP_DD4 = 3;
const fpsOf = (ch) => (ch === 1 ? 896 : 448);        // (cstream.h CS_DD4_FPS: frames a sector)
const le16 = (b, o) => b[o] | (b[o + 1] << 8);
const le32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const tag = (b, o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);

// the slice points from cue markers (card.c cuts_from): slice 1 at the start, then one from each marker inside the
// sample, each slice CS_CUT_MIN frames or more; each start as a 16-bit fraction of the frames, low byte first
function cutsFrom(frames, cues) {
  const q = cues.slice().sort((a, b) => a - b), cut = new Uint8Array(2 * CS_NCUT);
  let last = 0, k = 1;
  for (const f of q) {
    if (k >= CS_NCUT) break;
    if (f < last + CS_CUT_MIN || f + CS_CUT_MIN > frames) continue;
    let r = f, v = 0;
    for (let b = 0; b < 16; b++) {                   // (f * 65536 / frames, a bit at a time, as the FM-1)
      r *= 2;
      v *= 2;
      if (r >= frames) { r -= frames; v |= 1; }
    }
    cut[2 * k] = v & 0xFF;
    cut[2 * k + 1] = v >> 8;
    last = f;
    k++;
  }
  return { ncut: k >= 2 ? k : 0, cut };
}

// size: the whole file's bytes when b is only its start (a plan read from headers: the data chunk's length kept)
export function parseWav(b, size = b.length) {
  if (b.length < 12 || tag(b, 0) !== "RIFF" || tag(b, 8) !== "WAVE") return null;
  const w = { ch: 0, rate: 0, frames: 0, fmt: 0, data: 0, bpf: 0, root: 0, ls: 0, le: 0, ncut: 0, cut: new Uint8Array(64) };
  let off = 12, t = 0, bits = 0, align = 0, dlen = 0, fmt = false, data = false;
  const cues = [];
  for (let chunks = 0; off + 8 <= b.length && chunks < 64; chunks++) {
    const len = le32(b, off + 4), body = off + 8, room = size - body, id = tag(b, off);
    if (id !== "data" && body + Math.min(len, 64) > b.length) break;   // (a header chunk past what was read)
    if (id === "fmt ") {
      if (len < 16 || len > room) return null;
      t = le16(b, body);
      if (t === 0xFFFE && len >= 40) t = le16(b, body + 24);
      w.ch = le16(b, body + 2);
      w.rate = le32(b, body + 4);
      align = le16(b, body + 12);
      bits = le16(b, body + 14);
      fmt = true;
    } else if (id === "data") {
      w.data = body;
      dlen = len > room ? room : len;
      data = true;
    } else if (id === "cue " && len >= 4 && len <= room) {
      const n = le32(b, body);
      for (let i = 0; i < n && 4 + 24 * (i + 1) <= len && cues.length < CS_NCUT; i++)
        cues.push(le32(b, body + 4 + 24 * i + 20));   // (dwSampleOffset)
    } else if (id === "smpl" && len >= 36 && len <= room) {
      const u = le32(b, body + 12);
      if (u >= 1 && u <= 127) w.root = u;
      if (len >= 60 && le32(b, body + 28) > 0) {
        w.ls = le32(b, body + 36 + 8);
        w.le = le32(b, body + 36 + 12) + 1;
      }
    }
    if (len > room) break;
    off = body + len + (len & 1);
  }
  if (!fmt || !data || w.ch < 1 || w.ch > 2 || !w.rate) return null;
  if (t === 1 && [8, 16, 24, 32].includes(bits)) w.fmt = bits === 8 ? CS_U8 : bits === 16 ? CS_S16 : bits === 24 ? CS_S24 : CS_S32;
  else if (t === 3 && bits === 32) w.fmt = CS_F32;
  else return null;
  w.bpf = (w.ch * bits) / 8;
  if (align !== w.bpf) return null;
  w.frames = Math.floor(dlen / w.bpf);
  if (!w.frames) return null;
  if (!(w.ls < w.le && w.le <= w.frames)) w.ls = w.le = 0;
  Object.assign(w, cutsFrom(w.frames, cues));
  return w;
}

const f32 = new Float32Array(1), u32 = new Uint32Array(f32.buffer);
export function int16Frames(b, w) {
  const n = w.frames * w.ch, x = new Int16Array(n), s16 = (v) => (v << 16) >> 16;
  for (let i = 0, p = w.data; i < n; i++) {
    switch (w.fmt) {
      case CS_U8: x[i] = (b[p] - 128) * 256; p += 1; break;
      case CS_S16: x[i] = s16(le16(b, p)); p += 2; break;
      case CS_S24: x[i] = s16(le16(b, p + 1)); p += 3; break;
      case CS_S32: x[i] = s16(le16(b, p + 2)); p += 4; break;
      default: {                                     // (CS_F32, rounded as the FM-1 does, in single precision)
        u32[0] = le32(b, p);
        let v = Math.fround(f32[0] * 32768);
        if (!(v === v)) v = 0;
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        x[i] = Math.trunc(Math.fround(v + (v < 0 ? -0.5 : 0.5)));
        p += 4;
      }
    }
  }
  return x;
}

// ---- the packed format (fm1-base cdd.h, dd4enc.c), integers only as the FM-1's
const c16 = (v) => (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
const UK = (ch) => (ch === 1 ? 4 : 7), UF = (ch) => 32 * UK(ch), UB = (ch) => 5 + 17 * UK(ch);
const MANT = [256, 304, 362, 431];
const step = (k) => MANT[k & 3] << (k >> 2);
const pred = (pr, s1, s2, s3) => c16(pr === 0 ? s1 : pr === 1 ? 2 * s1 - s2 : 3 * (s1 - s2) + s3);
const EMAX = 2047, NEAR = [0, -1, 1, -2, -3];
function cddTry(v, i0, h, pr, k, q, h2, lim) {
  const st = step(k), half = st >> 1;
  let s1 = h[0], s2 = h[1], s3 = h[2], err = 0;
  for (let i = i0; i < 32; i++) {
    const p = pred(pr, s1, s2, s3), d = v[i] - p, a = (d < 0 ? -d : d) * 256;
    let c = Math.floor((a + half) / st);
    if (d < 0) c = c > 8 ? -8 : -c;
    else if (c > 7) c = 7;
    const y = c16(p + ((c * st) >> 8));
    let e = v[i] - y;
    e = e < -EMAX ? -EMAX : e > EMAX ? EMAX : e;
    err += e * e;
    if (err >= lim) return err;
    q[i] = c;
    s3 = s2; s2 = s1; s1 = y;
  }
  h2[0] = s1; h2[1] = s2; h2[2] = s3;
  return err;
}
// one channel's unit: x[at], x[at + stride] .. into o at u (zeroed)
function cddUnit(x, at, stride, uk, o, u) {
  const v = new Int16Array(32), q = new Int8Array(32), bq = new Int8Array(32), h2 = [0, 0, 0];
  for (let i = 0; i < 3; i++) {
    const s = x[at + i * stride];
    o[u + 2 * i] = s & 0xFF;
    o[u + 2 * i + 1] = (s >> 8) & 0xFF;
  }
  const h = [x[at + 2 * stride], x[at + stride], x[at]];
  for (let b = 0; b < uk; b++) {
    const i0 = b ? 0 : 3;
    let best = 0xFFFFFFFF, bk = 0, bp = 0;
    const bh = [h[0], h[1], h[2]];
    for (let i = 0; i < 32; i++) v[i] = x[at + (b * 32 + i) * stride];
    bq.fill(0);
    for (let pr = 0; pr < 3; pr++) {
      let mx = 0, s1 = h[0], s2 = h[1], s3 = h[2];
      for (let i = i0; i < 32; i++) {
        const d = v[i] - pred(pr, s1, s2, s3), a = d < 0 ? -d : d;
        if (a > mx) mx = a;
        s3 = s2; s2 = s1; s1 = v[i];
      }
      let k0 = 0;
      while (k0 < 63 && step(k0) * 15 < mx * 512) k0++;
      for (const t of NEAR) {
        const k = k0 + t;
        if (k < 0 || k > 63) continue;
        const e = cddTry(v, i0, h, pr, k, q, h2, best);
        if (e < best) {
          best = e; bk = k; bp = pr;
          bh[0] = h2[0]; bh[1] = h2[1]; bh[2] = h2[2];
          for (let i = i0; i < 32; i++) bq[i] = q[i];
        }
      }
    }
    o[u + 6 + b] = bk | (bp << 6);
    for (let i = i0; i < 32; i++) {
      const nb = b ? 29 + 32 * (b - 1) + i : i - 3, c = u + 6 + uk + (nb >> 1);
      o[c] |= nb & 1 ? bq[i] & 15 : (bq[i] & 15) << 4;
    }
    h[0] = bh[0]; h[1] = bh[1]; h[2] = bh[2];
  }
}
const unitOff = (j, ch, c) => (Math.floor(j / UF(ch)) * ch + c) * UB(ch);
// frames x[0 .. n) (ch interleaved) as one 512-byte sector (cs_dd_put)
function ddPut(x, n, ch, o) {
  const uf = UF(ch), w = new Int16Array(uf * ch);
  o.fill(0);
  for (let j = 0; j < fpsOf(ch); j += uf) {
    for (let k = 0; k < uf * ch; k++) w[k] = j + Math.floor(k / ch) < n ? x[j * ch + k] : 0;
    for (let c = 0; c < ch; c++) cddUnit(w, c, ch, UK(ch), o, unitOff(j, ch, c));
  }
}

export function packCsp(bytes, lut, onPart) {
  const w = parseWav(bytes);
  if (!w) return null;
  return packFrames(int16Frames(bytes, w), w, lut, onPart);
}
// frames already as int16 (channels interleaved) packed: w { ch, rate, frames, root, ls, le, ncut, cut } (ls = le: no
// loop; ncut 0: no slice points)
export function packFrames(x, w, lut, onPart) {
  const per = fpsOf(w.ch), nsec = Math.ceil(w.frames / per), out = new Uint8Array(512 * (nsec + 1));
  const h = out.subarray(0, 512), put32 = (o, v) => { for (let i = 0; i < 4; i++) h[o + i] = (v >>> (8 * i)) & 0xFF; };
  h.set([0x43, 0x53, 0x50, 0x31]);                  // "CSP1"
  h[4] = CSP_DD4;
  h[5] = w.ch;
  h[6] = w.root;
  h[7] = 1;                                          // (the format's version)
  put32(8, w.rate);
  put32(12, w.frames);
  put32(16, w.ls);
  put32(20, w.le);
  h[24] = w.ncut || 0;
  if (w.cut) h.set(w.cut, 25);
  for (let s = 0; s < nsec; s++) {
    const f0 = s * per, n = Math.min(per, w.frames - f0);
    ddPut(x.subarray(f0 * w.ch, (f0 + n) * w.ch), n, w.ch, out.subarray(512 * (s + 1), 512 * (s + 2)));
    if (onPart && !(s & 63)) onPart(s, nsec);
  }
  return out;
}

// ---- the decoder (cdd.h, card.c dd_sector): what the FM-1 plays
// block b of the unit at u (uk blocks) into o[oat + k * stride]; h the three before it, updated
function cddBlock(bytes, u, uk, b, h, o, oat, stride) {
  const hd = bytes[u + 6 + b], st = step(hd & 63), pr = hd >> 6;
  let s1 = h[0], s2 = h[1], s3 = h[2], i = 0;
  if (b === 0) {
    s3 = ((bytes[u] | (bytes[u + 1] << 8)) << 16) >> 16;
    s2 = ((bytes[u + 2] | (bytes[u + 3] << 8)) << 16) >> 16;
    s1 = ((bytes[u + 4] | (bytes[u + 5] << 8)) << 16) >> 16;
    o[oat] = s3; o[oat + stride] = s2; o[oat + 2 * stride] = s1;
    i = 3;
  }
  for (; i < 32; i++) {
    const n = b ? 29 + 32 * (b - 1) + i : i - 3, v = bytes[u + 6 + uk + (n >> 1)];
    const q = (((n & 1 ? v << 4 : v) & 0xF0) << 24) >> 28;
    const y = c16(pred(pr, s1, s2, s3) + ((q * st) >> 8));
    s3 = s2; s2 = s1; s1 = y;
    o[oat + i * stride] = y;
  }
  h[0] = s1; h[1] = s2; h[2] = s3;
}
export function unpackCsp(bytes) {
  if (bytes.length < 1024 || tag(bytes, 0) !== "CSP1" || bytes[4] !== CSP_DD4 || bytes[7] !== 1) return null;
  const ch = bytes[5], rate = le32(bytes, 8), frames = le32(bytes, 12), per = fpsOf(ch);
  if (ch < 1 || ch > 2 || !rate || !frames) return null;
  const x = new Int16Array(frames * ch), uk = UK(ch), uf = UF(ch), h = [0, 0, 0];
  for (let f0 = 0; f0 < frames; f0 += per) {
    const sec = 512 * (1 + f0 / per);
    if (sec + 512 > bytes.length) break;
    for (let j = 0; j < per && f0 + j < frames; j += uf)
      for (let c = 0; c < ch; c++) {
        const u = sec + unitOff(j, ch, c), t = new Int16Array(uf);
        for (let b = 0; b < uk; b++) cddBlock(bytes, u, uk, b, h, t, 32 * b, 1);
        for (let k = 0; k < uf && f0 + j + k < frames; k++) x[(f0 + j + k) * ch + c] = t[k];
      }
  }
  return { rate, ch, x };
}
