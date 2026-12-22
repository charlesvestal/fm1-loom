// SPDX-License-Identifier: MPL-2.0
// An .sfz file's regions as the FM-1 reads them: app/sfz.c line for line (the same opcodes, scopes, CC defaults and
// path rules; tests/host/sfz_js_test.mjs checks it against the C reader through tools/sfz_dump.c).
//   readSfz(text, path)   { regions, swDefault }: each region the fields of sfz.h's sfz_region_t (lokey, hikey, lovel,
//                         hivel, root, loop, trigger, seq_len, seq_pos, sw, cents, volume, offset, ls, le, amp_a .. pan)
//                         and `path`, its sample's path joined to the file's folder and default_path

export const SFZ_NO_LOOP = 0xFFFFFFFF;
export const LOOP_FILE = 0, LOOP_NONE = 1, LOOP_ONESHOT = 2, LOOP_CONT = 3, LOOP_SUSTAIN = 4;
export const TRIG_ATTACK = 0, TRIG_RELEASE = 1, TRIG_FIRST = 2, TRIG_LEGATO = 3;
export const FIL_NONE = 0, FIL_LP12 = 1, FIL_LP24 = 2, FIL_HP = 3, FIL_BP = 4;
const SFZ_PATH = 240, SFZ_LINE = 320, SFZ_SAMPLE = 160;
const szF32 = Math.fround;

function szNum(s) {                                  // [-+]digits[.digits], as sz_num (single precision, as the FM-1)
  let v = 0, f = szF32(0.1), i = 0, neg = false;
  if (s[0] === "-" || s[0] === "+") { neg = s[0] === "-"; i++; }
  for (; i < s.length && s[i] >= "0" && s[i] <= "9"; i++) v = szF32(szF32(v * 10) + (s.charCodeAt(i) - 48));
  if (s[i] === ".")
    for (i++; i < s.length && s[i] >= "0" && s[i] <= "9"; i++, f = szF32(f * szF32(0.1))) v = szF32(v + szF32((s.charCodeAt(i) - 48) * f));
  return neg ? -v : v;
}
function szU32(s) {
  let v = 0;
  for (let i = 0; i < s.length && s[i] >= "0" && s[i] <= "9"; i++) v = (v * 10 + (s.charCodeAt(i) - 48)) >>> 0;
  return v;
}
const SZ_NOTE = [9, 11, 0, 2, 4, 5, 7];               // a .. g
export function sfzNote(s) {                       // a key: a number or a note name (c4 = 60); -1 none
  let c = s[0];
  if ((c >= "0" && c <= "9") || c === "-") { const v = Math.trunc(szNum(s)); return v >= 0 && v <= 127 ? v : -1; }
  c = (c || "").toLowerCase();
  if (c < "a" || c > "g" || c.length !== 1) return -1;
  let n = SZ_NOTE[c.charCodeAt(0) - 97], i = 1;
  if (s[i] === "#") { n++; i++; }
  else if (s[i] === "b" && (s[i + 1] === "-" || (s[i + 1] >= "0" && s[i + 1] <= "9"))) { n--; i++; }
  if (!(s[i] === "-" || (s[i] >= "0" && s[i] <= "9"))) return -1;
  n += (Math.trunc(szNum(s.slice(i))) + 1) * 12;
  return n >= 0 && n <= 127 ? n : -1;
}
const szKey = (v, old) => { const k = sfzNote(v); return k < 0 ? old : k; };
const szVel = (v) => { const k = Math.trunc(szNum(v)); return k < 0 ? 0 : k > 127 ? 127 : k; };
const szI16 = (x) => (x << 16) >> 16;
const szI8 = (x) => (x << 24) >> 24;

function szDefaults() {
  return { lokey: 0, hikey: 127, lovel: 1, hivel: 127, root: 60, loop: 0, trigger: 0, seq_len: 1, seq_pos: 1, sw: -1,
           cents: 0, transpose: 0, volume: 0, offset: 0, ls: SFZ_NO_LOOP, le: SFZ_NO_LOOP, amp_a: -1, amp_d: -1, amp_s: -1,
           amp_r: -1, veltrack: 100, amp: 100, cc1_amp: 0, cc1_pitch: 0, cc1_cut: 0, fil: 0, cutoff: -1, res: 0,
           fil_keytrack: 0, fil_a: -1, fil_d: -1, fil_s: -1, fil_r: -1, fil_depth: 0, plfo_hz: 0, plfo_depth: 0,
           plfo_delay: 0, alfo_hz: 0, alfo_depth: 0, flfo_hz: 0, flfo_depth: 0, pan: 0 };
}

export function readSfz(text, path) {
  const p = { sc: [szDefaults(), szDefaults(), szDefaults(), szDefaults()], level: -1, open: 0, cc: new Uint8Array(128),
              ccSet: new Uint8Array(128), sw: -1, smp: ["", ""], inBlock: false, defpath: "", regions: [] };
  let d = path.length;
  while (d > 0 && path[d - 1] !== "/") d--;
  p.dir = d >= SFZ_PATH ? "" : path.slice(0, d);

  const emit = () => {                             // (sz_emit) the region scope done: handed over if it has a sample
    let s = p.smp[1] || p.smp[0];
    if (p.level !== 3 || !s) return;
    let out = s[0] !== "/" ? p.dir + p.defpath.replace(/\\/g, "/") : "";
    out = (out + s.replace(/\\/g, "/")).slice(0, SFZ_PATH - 1);
    for (let i = 0; i < out.length;) {            // ("a/./b", "a/x/../b" made plain)
      if (out[i] === "." && out[i + 1] === "/" && (i === 0 || out[i - 1] === "/")) { out = out.slice(0, i) + out.slice(i + 2); continue; }
      if (out[i] === "." && out[i + 1] === "." && out[i + 2] === "/" && i >= 2 && out[i - 1] === "/") {
        let b = i - 1;
        while (b > 0 && out[b - 1] !== "/") b--;
        out = out.slice(0, b) + out.slice(i + 3);
        i = b;
        continue;
      }
      i++;
    }
    const { transpose, ...region } = p.sc[3];
    region.cents = szI16(region.cents + 100 * transpose);
    p.regions.push({ ...region, path: out });
  };
  const header = (h) => {
    if (p.level === 3) emit();
    const lv = h === "global" ? 0 : h === "master" ? 1 : h === "group" ? 2 : h === "region" ? 3 : -1;
    p.level = h === "control" ? -2 : lv < 0 ? -3 : lv;
    if (lv < 0) return;
    let up = lv - 1;
    while (up >= 0 && !((p.open >> up) & 1)) up--;
    p.sc[lv] = up < 0 ? szDefaults() : { ...p.sc[up] };
    p.open = (p.open & ((1 << lv) - 1)) | (1 << lv);
    if (lv <= 2) p.smp[0] = "";
    p.smp[1] = "";
  };
  const oncc = (k) => {                            // "name_onccN": [name, N], or null
    for (let i = 1; i + 5 < k.length; i++)
      if (k.slice(i, i + 5) === "_oncc") {
        const t = k.slice(i + 5);
        if (!/^[0-9]+$/.test(t)) return null;
        const n = Number(t);
        return n > 127 ? null : [k.slice(0, i), n];
      }
    return null;
  };
  const opcode = (k, v) => {
    if (k.length > 6 && k.startsWith("set_cc")) {
      const n = szU32(k.slice(6));
      if (n < 128) { p.cc[n] = szVel(v); p.ccSet[n] = 1; }
      return;
    }
    if (k.length > 8 && k.startsWith("set_hdcc")) {
      const n = szU32(k.slice(8)), f = szNum(v);
      if (n < 128) { p.cc[n] = f <= 0 ? 0 : f >= 1 ? 127 : Math.trunc(szF32(f * 127) + 0.5); p.ccSet[n] = 1; }
      return;
    }
    if (p.level === -3) return;
    if (p.level === -2 || p.level === -1) {
      if (k === "default_path") { p.defpath = v.slice(0, 95); return; }
      if (k === "sw_default") p.sw = szI8(sfzNote(v));
      if (p.level === -2) return;
      p.level = 0;
      p.open = 1;
      p.sc[0] = szDefaults();
    }
    if (p.level < 0) return;
    const r = p.sc[p.level], oc = oncc(k);
    if (oc && oc[1] !== 1) {                       // (at the CC's value the file sets: its knob's default)
      const [b, cc] = oc, set = p.ccSet[cc], dd = szF32(szF32(szNum(v) * p.cc[cc]) * szF32(1 / 127));
      if (b === "cutoff") r.cutoff = szF32((r.cutoff < 0 ? 0 : r.cutoff) + (set ? dd : szNum(v)));
      else if (b === "volume") r.volume = szF32(r.volume + dd);
      else if (b === "amplitude") r.amp = szF32(r.amp + dd);
      else if (b === "ampeg_attack") r.amp_a = szF32((r.amp_a < 0 ? 0 : r.amp_a) + dd);
      else if (b === "ampeg_decay") r.amp_d = szF32((r.amp_d < 0 ? 0 : r.amp_d) + dd);
      else if (b === "ampeg_sustain") r.amp_s = szF32((r.amp_s < 0 ? 100 : r.amp_s) + dd);
      else if (b === "ampeg_release") r.amp_r = szF32((r.amp_r < 0 ? 0 : r.amp_r) + dd);
      else if (b === "pitch" || b === "tune") r.cents = szI16(r.cents + Math.trunc(dd));
      return;
    }
    switch (k) {
      case "sample": p.smp[p.level >= 3 ? 1 : 0] = v.slice(0, SFZ_SAMPLE - 1); break;
      case "lokey": r.lokey = szKey(v, r.lokey); break;
      case "hikey": r.hikey = szKey(v, r.hikey); break;
      case "key": r.lokey = r.hikey = r.root = szKey(v, r.root); break;
      case "pitch_keycenter": r.root = szKey(v, r.root); break;
      case "lovel": r.lovel = szVel(v); break;
      case "hivel": r.hivel = szVel(v); break;
      case "tune": case "pitch": r.cents = szI16(Math.trunc(szNum(v))); break;
      case "transpose": r.transpose = szI16(Math.trunc(szNum(v))); break;
      case "volume": r.volume = szNum(v); break;
      case "offset": r.offset = szU32(v); break;
      case "loop_start": case "loopstart": r.ls = szU32(v); break;
      case "loop_end": case "loopend": r.le = szU32(v); break;
      case "loop_mode": case "loopmode":
        r.loop = v === "no_loop" ? LOOP_NONE : v === "one_shot" ? LOOP_ONESHOT : v === "loop_continuous" ? LOOP_CONT
               : v === "loop_sustain" ? LOOP_SUSTAIN : r.loop;
        break;
      case "trigger":
        r.trigger = v === "release" || v === "release_key" ? TRIG_RELEASE : v === "first" ? TRIG_FIRST
                  : v === "legato" ? TRIG_LEGATO : TRIG_ATTACK;
        break;
      case "seq_length": r.seq_len = szVel(v); break;
      case "seq_position": r.seq_pos = szVel(v); break;
      case "sw_last": r.sw = szI8(sfzNote(v)); break;
      case "sw_default": p.sw = szI8(sfzNote(v)); break;
      case "ampeg_attack": r.amp_a = szNum(v); break;
      case "ampeg_decay": r.amp_d = szNum(v); break;
      case "ampeg_sustain": r.amp_s = szNum(v); break;
      case "ampeg_release": r.amp_r = szNum(v); break;
      case "fil_type": case "filtype": {
        const c0 = (v[0] || "").toLowerCase(), poles = v[4] >= "1" && v[4] <= "6" ? Number(v[4]) : 2;
        r.fil = c0 === "l" ? (poles >= 4 ? FIL_LP24 : FIL_LP12) : c0 === "h" ? FIL_HP : c0 === "b" ? FIL_BP : r.fil;
        break;
      }
      case "cutoff": r.cutoff = szNum(v); break;
      case "resonance": r.res = szNum(v); break;
      case "fil_keytrack": r.fil_keytrack = szNum(v); break;
      case "fileg_attack": r.fil_a = szNum(v); break;
      case "fileg_decay": r.fil_d = szNum(v); break;
      case "fileg_sustain": r.fil_s = szNum(v); break;
      case "fileg_release": r.fil_r = szNum(v); break;
      case "fileg_depth": r.fil_depth = szNum(v); break;
      case "pitchlfo_freq": r.plfo_hz = szNum(v); break;
      case "pitchlfo_depth": r.plfo_depth = szNum(v); break;
      case "pitchlfo_delay": r.plfo_delay = szNum(v); break;
      case "amplfo_freq": r.alfo_hz = szNum(v); break;
      case "amplfo_depth": r.alfo_depth = szNum(v); break;
      case "fillfo_freq": r.flfo_hz = szNum(v); break;
      case "fillfo_depth": r.flfo_depth = szNum(v); break;
      case "pan": r.pan = szNum(v); break;
      case "amp_veltrack": r.veltrack = szNum(v); break;
      case "amplitude": r.amp = szNum(v); break;
      case "amplitude_oncc1": case "amplitude_cc1": r.cc1_amp = szNum(v); break;
      case "pitch_oncc1": r.cc1_pitch = szNum(v); break;
      case "cutoff_oncc1": case "cutoff_cc1": r.cc1_cut = szNum(v); break;
    }
  };
  const space = (c) => c === " " || c === "\t" || c === "\r" || c === "\n";
  const word = (c) => /[A-Za-z0-9_]/.test(c || "");
  const line = (s) => {                            // (sz_line) headers and opcodes, in order
    let i = 0;
    while (i < s.length) {
      while (space(s[i])) i++;
      if (i >= s.length || s[i] === "#") return;
      if (s[i] === "<") {
        const e = s.indexOf(">", i + 1);
        if (e < 0) return;
        header(s.slice(i + 1, e));
        i = e + 1;
        continue;
      }
      const k0 = i;
      while (word(s[i])) i++;
      if (s[i] !== "=" || i === k0) { while (i < s.length && !space(s[i]) && s[i] !== "<") i++; continue; }
      const k = s.slice(k0, i), v0 = ++i;
      let e = i;
      for (;;) {                                   // the value's end: before " name=" or "<"
        if (e >= s.length || s[e] === "<") break;
        if (space(s[e])) {
          let w = e;
          while (space(s[w])) w++;
          let q = w;
          while (word(s[q])) q++;
          if (w >= s.length || s[w] === "<" || (q > w && s[q] === "=")) break;
          e = w;
          continue;
        }
        e++;
      }
      let t = e;
      while (t > v0 && space(s[t - 1])) t--;
      opcode(k, s.slice(v0, t));
      i = e;
    }
  };
  let cur = "";
  const take = () => {                             // (sz_take) comments out, then the line
    let o = "";
    for (let i = 0; i < cur.length;) {
      if (p.inBlock) { if (cur[i] === "*" && cur[i + 1] === "/") { p.inBlock = false; i += 2; } else i++; continue; }
      if (cur[i] === "/" && cur[i + 1] === "/") break;
      if (cur[i] === "/" && cur[i + 1] === "*") { p.inBlock = true; i += 2; o += " "; continue; }
      o += cur[i++];
    }
    line(o);
    cur = "";
  };
  for (const c of text) {
    if (c === "\n" || c === "\r") { take(); continue; }
    if (cur.length < SFZ_LINE - 1) cur += c === "\t" ? " " : c;
  }
  take();
  if (p.level === 3) emit();
  return { regions: p.regions, swDefault: p.sw };
}
