// SPDX-License-Identifier: MPL-2.0
// fm1-base's packed card file (CSP1, DDPCM 4-bit: base/lib/cards card.c cs_pack_begin / cs_pack_step, dd4enc.c) made in
// the browser, so a long sample goes to the card packed and the FM-1 plays it at once (no packing on the device). The
// same as the FM-1's, byte for byte (tests/host/csp_test.mjs checks it against tools/pack_csp.c's encoder):
//   parseWav(bytes)       the WAV as card.c cs_wav_parse reads it: { ch, rate, frames, fmt, data, bpf, root, ls, le,
//                         ncut, cut } or null (not one the FM-1 plays)
//   int16Frames(b, w)     its frames as int16, channels interleaved (card.c cs_conv)
//   packCsp(bytes, lut)   the CSP1 file (Uint8Array), or null; lut: cstream.c cs_dd4_lut, 64 x 16 numbers in order
//   packFrames(x, w, lut) int16 frames packed as a CSP1 file: w { ch, rate, frames, root, ls, le }
//   unpackCsp(bytes, lut) a CSP1 file decoded as the FM-1 plays it (card.c dd_sector): { rate, ch, x: Int16Array } or null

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

// ---- DDPCM 4-bit (dd4enc.c), its float sums in single precision as C's
const c16 = (v) => (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
const F = Math.fround;
function ddTry(L, x, map, pr, o, lim, tie) {
  const m = L[map], s = x[0], st = ((s >> 3) << 3) | (map >> 3);
  let bst = st;
  for (let k = -8; k <= 8; k += 16) {
    const v = st + k;
    if (v >= -32768 && v <= 32767 && Math.abs(v - s) < Math.abs(bst - s)) bst = v;
  }
  let err = F(F(bst - s) * F(bst - s));
  o.fill(0, 0, 18);
  o[0] = bst & 0xFF;
  o[1] = (bst >> 8) & 0xFF;
  o[2] = ((map & 7) << 5) | (pr << 4);
  let s1 = bst, s2 = bst;
  for (let k = 1; k < 32; k++) {
    const p = pr ? 2 * s1 - s2 : s1, d = x[k] - p, a = d < 0 ? -d : d;
    let c = 0;
    if (m[4] <= a) c = 4;
    if (m[c + 2] <= a) c += 2;
    if (m[c + 1] <= a) c += 1;
    if (c < 7 && m[c + 1] - a < a - m[c]) c++;
    if (d < 0) c += 8;
    const r = c16(p + m[c]), e = x[k] - r;
    err = F(err + F(F(e) * F(e)));
    if (err > lim || (err === lim && !tie)) return err;
    s2 = s1;
    s1 = r;
    if (k === 1) o[2] |= c;
    else o[3 + ((k - 2) >> 1)] |= (k - 2) & 1 ? c : c << 4;
  }
  return err;
}
function ddNearest(L, mx) {
  let lo = 0, hi = 64;
  while (lo < hi) {
    const m = (lo + hi) >> 1;
    if (L[m][7] < mx) lo = m + 1;
    else hi = m;
  }
  if (lo === 64) return 63;
  if (lo === 0) return 0;
  return L[lo][7] - mx < mx - L[lo - 1][7] ? lo : lo - 1;
}
function ddEnc(L, x, o, at) {
  const t = new Uint8Array(18), m0 = [0, 0];
  let bk = 1 << 30, best = F(3.4e38);
  for (let pr = 0; pr < 2; pr++) {
    let mx = 0;
    for (let k = 1; k < 32; k++) {
      const d = x[k] - (pr && k >= 2 ? 2 * x[k - 1] - x[k - 2] : x[k - 1]), a = d < 0 ? -d : d;
      if (a > mx) mx = a;
    }
    m0[pr] = ddNearest(L, mx);
  }
  for (let pass = 0; pass < 2; pass++)
    for (let pr = 0; pr < 2; pr++)
      for (let m = m0[pr] - 6 < 0 ? 0 : m0[pr] - 6; m <= m0[pr] + 1 && m < 64; m++) {
        if ((m === m0[pr]) !== !pass) continue;
        const key = pr * 64 + m, e = ddTry(L, x, m, pr, t, best, key < bk);
        if (e < best || (e === best && key < bk)) {
          best = e;
          bk = key;
          o.set(t, at);
        }
      }
}
// frames x[0 .. n) (ch interleaved) as one 512-byte sector (cs_dd_put)
function ddPut(L, x, n, ch, o) {
  const blk = new Int16Array(32);
  o.fill(0);
  for (let j = 0; j < fpsOf(ch); j += 32)
    for (let c = 0; c < ch; c++) {
      for (let k = 0; k < 32; k++) blk[k] = j + k < n ? x[(j + k) * ch + c] : 0;
      ddEnc(L, blk, o, ((j >> 5) * ch + c) * 18);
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
  const L = [];
  for (let i = 0; i < 64; i++) L.push(lut.slice(i * 16, i * 16 + 16));
  const per = fpsOf(w.ch), nsec = Math.ceil(w.frames / per), out = new Uint8Array(512 * (nsec + 1));
  const h = out.subarray(0, 512), put32 = (o, v) => { for (let i = 0; i < 4; i++) h[o + i] = (v >>> (8 * i)) & 0xFF; };
  h.set([0x43, 0x53, 0x50, 0x31]);                  // "CSP1"
  h[4] = CSP_DD4;
  h[5] = w.ch;
  h[6] = w.root;
  put32(8, w.rate);
  put32(12, w.frames);
  put32(16, w.ls);
  put32(20, w.le);
  h[24] = w.ncut || 0;
  if (w.cut) h.set(w.cut, 25);
  for (let s = 0; s < nsec; s++) {
    const f0 = s * per, n = Math.min(per, w.frames - f0);
    ddPut(L, x.subarray(f0 * w.ch, (f0 + n) * w.ch), n, w.ch, out.subarray(512 * (s + 1), 512 * (s + 2)));
    if (onPart && !(s & 63)) onPart(s, nsec);
  }
  return out;
}

// ---- the decoder (card.c dd_block, dd_sector): what the FM-1 plays
function ddBlock(L, b, at, o, oat, stride) {
  let s1 = (b[at] | (b[at + 1] << 8)) << 16 >> 16, s2 = s1;
  const m = L[((s1 << 3) & 0x38) | (b[at + 2] >> 5)], pr = (b[at + 2] >> 4) & 1;
  o[oat] = s1;
  for (let k = 1; k < 32; k++) {
    const jj = k - 2, code = k === 1 ? b[at + 2] & 15 : jj & 1 ? b[at + 3 + (jj >> 1)] & 15 : b[at + 3 + (jj >> 1)] >> 4;
    const p = pr ? 2 * s1 - s2 : s1;
    s2 = s1;
    s1 = c16(p + m[code]);
    o[oat + k * stride] = s1;
  }
}
export function unpackCsp(bytes, lut) {
  if (bytes.length < 1024 || tag(bytes, 0) !== "CSP1" || bytes[4] !== CSP_DD4) return null;
  const ch = bytes[5], rate = le32(bytes, 8), frames = le32(bytes, 12), per = fpsOf(ch);
  if (ch < 1 || ch > 2 || !rate || !frames) return null;
  const L = [];
  for (let i = 0; i < 64; i++) L.push(lut.slice(i * 16, i * 16 + 16));
  const x = new Int16Array(frames * ch), blk = new Int16Array(64);
  for (let f0 = 0; f0 < frames; f0 += per) {
    const sec = 512 * (1 + f0 / per);
    if (sec + 512 > bytes.length) break;
    for (let j = 0; j < per && f0 + j < frames; j += 32) {
      for (let c = 0; c < ch; c++) ddBlock(L, bytes, sec + ((j >> 5) * ch + c) * 18, blk, c, ch);
      for (let k = 0; k < 32 && f0 + j + k < frames; k++)
        for (let c = 0; c < ch; c++) x[(f0 + j + k) * ch + c] = blk[k * ch + c];
    }
  }
  return { rate, ch, x };
}
