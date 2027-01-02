// SPDX-License-Identifier: MPL-2.0
// One project of a backup (fm1-base's web/backup page, EXTRAS.parts): what each project in a file is, and what goes with
// one saved by itself. Its file is a .loom8 like any other, the other projects, the presets and the kits marked as left
// out (PB.only), with two sections of its own:
//   LPRJ  JSON: { from: the project it was (from 1), samples: [paths] } - standard: samples: [[user slot, name]]
//   LTAB  LOOM-8 SD: which of the card's files its samples and instruments are (the card's TAB/PROJn and INST/PROJn: u32
//         the first's length, the first, the second), as the firmware keeps them for each slot
// The samples stay out of it: the page says which ones the project needs, and which of them the FM-1 has.
// tools/make_pages.py inlines it into both builds' EXTRAS; tests/host/backup_parts.mjs tests it on the simulator's files.
const PJ = { n: 3, first: 1, per: 7,                     // (app.h APP_BACKUP_OBJS: the presets, then 7 parts a slot)
  magicAt: 0, fmtAt: 4, tempo: 20, tag: 32, scenes: 40,  // (app.h settings_t; PROJ_FORMAT: the packed tracks below)
  fmt: 40, hdr: 67, trk: 396, ntrk: 8, raw: 5172, engine: 0, e1: 1, drum0: 52, dpn: 20, keys: 11,
  dmSample: 10, ndm: 30, sample: 6, slice: 7, tulle: 11, drum: 8, nfact: 17 };
const pjU32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;

// app/lz.c's unpacking -> n bytes, or null
function pjUnpack(src, n) {
  const out = new Uint8Array(n);
  let i = 0, at = 0;
  while (at < n) {
    if (i >= src.length) return null;
    const c = src[i++];
    if (c < 0x80) {
      if (i + c + 1 > src.length || at + c + 1 > n) return null;
      out.set(src.subarray(i, i + c + 1), at);
      i += c + 1; at += c + 1;
    } else {
      const len = (c & 0x7F) + 3, d = (src[i] | src[i + 1] << 8) + 1;
      i += 2;
      if (i > src.length || d > at || at + len > n) return null;
      for (let k = 0; k < len; k++, at++) out[at] = out[at - d];
    }
  }
  return out;
}
// a project's settings (its first part): { bpm, scenes }, or null (none there)
function pjHead(data) {
  if (!data || data.length < PJ.hdr) return null;
  return { bpm: (data[PJ.tempo] | data[PJ.tempo + 1] << 8) / 10, scenes: data[PJ.scenes] };
}
// the user samples its tracks and kits play (from 0), or null: a project saved by another version, not read here. Not the
// ones only a step's lock picks
function pjSamples(data) {
  if (!pjHead(data) || pjU32(data, PJ.fmtAt) !== PJ.fmt) return null;
  const raw = pjUnpack(data.subarray(PJ.hdr + 4), PJ.raw), used = new Set();
  if (!raw) return null;
  for (let t = 0; t < PJ.ntrk; t++) {
    const p = raw.subarray(t * PJ.trk, (t + 1) * PJ.trk), eg = p[PJ.engine];
    if ([PJ.sample, PJ.slice, PJ.tulle].includes(eg)) used.add(p[PJ.e1]);
    if (eg === PJ.drum)
      for (let k = 0; k < PJ.keys; k++) {
        const at = PJ.drum0 + k * PJ.dpn;
        if (p[at] % PJ.ndm === PJ.dmSample) used.add(p[at + 1]);
      }
  }
  return [...used].filter((v) => v >= PJ.nfact).map((v) => v - PJ.nfact).sort((a, b) => a - b);
}
const pjList = (names) => names.length < 2 ? names.join("") : `${names.slice(0, -1).join(", ")} and ${names[names.length - 1]}`;
// the bank's user samples' names in slot order, from its header
const bankNames = (hdr) => {
  const h = parseHeader(hdr);
  return h ? h.entries.filter((e) => !isFactory(e) && !isWt(e)).map((e) => e.name) : [];
};
const pjJson = (o) => new TextEncoder().encode(JSON.stringify(o));
const pjRead = (secs) => {
  const s = secs.find((x) => x.tag === "LPRJ");
  try { return s ? JSON.parse(new TextDecoder().decode(s.data)) : null; } catch (_) { return null; }
};

const PARTS = {
  one: "project", tag: "LPRJ", n: PJ.n, first: PJ.first, per: PJ.per, ids: Array.from({ length: 24 }, (_, i) => i + 1), rest: "Your other projects, presets, kits and samples stay as they are.",
  // object i of a project's as it goes to another slot: its settings hold the slot it was in (app.h PROJ_TAG, LOOM-8 SD:
  // whose the first place in the flash is), which slot 1 took for another project's
  moved: (d, i) => i || d.length <= PJ.tag ? d : d.map((v, j) => j === PJ.tag ? v & 15 : v),
  // what project k's parts are, for the page's lists: "112 BPM, 4 scenes"; null: nothing saved there
  describe(objs) {
    const h = pjHead(objs[0].data);
    return h && `${h.bpm} BPM${h.scenes ? `, ${h.scenes} scene${h.scenes === 1 ? "" : "s"}` : ""}`;
  },
  // one saved by itself: its sections, and what to say about its samples
  async save(link, k, objs) {
    const used = pjSamples(objs[0].data) || [], names = used.length ? bankNames(await sbRead(link, 0, BANK_HDR)) : [];
    const samples = used.filter((j) => names[j]).map((j) => [j, names[j]]);
    return { sections: [{ tag: "LPRJ", data: pjJson({ from: k + 1, samples }) }],
             note: samples.length ? `Its samples aren't in the file. It plays ${pjList(samples.map((s) => s[1]))}.` : "" };
  },
  // after one was restored into slot k: its samples against the FM-1's
  async restored(link, k, objs, secs) {
    const used = pjSamples(objs[0].data) || [], own = pjRead(secs), bank = secs.find((s) => s.tag === "LSMP");
    if (secs.some((s) => s.tag === "LSD1"))             // (its samples by their paths: card_parts.js)
      return (own ? own.samples : used).length ? "It comes from LOOM-8 SD, whose samples are files on its card. Choose samples for its tracks again." : "";
    const names = bank ? bankNames(bank.data.subarray(0, BANK_HDR)) : [];
    const want = own ? own.samples : used.filter((j) => names[j]).map((j) => [j, names[j]]);
    if (!want.length) return "";
    const have = bankNames(await sbRead(link, 0, BANK_HDR)), gone = want.filter(([j, n]) => have[j] !== n);
    return gone.length ? `It plays samples that aren't in the same place on this FM-1: ${pjList(gone.map((s) => s[1]))}. ` +
                         "Choose them again on its tracks, or add them on the samples page first." : "";
  },
};
