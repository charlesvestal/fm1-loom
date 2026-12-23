// SPDX-License-Identifier: MPL-2.0
// LOOM-8 SD's part of parts.js: a project's samples and instruments are files on the card, found through a table the card
// keeps for each slot, so a project saved by itself carries its table and a restore puts it at the slot it goes to
const CP_SLOT = (what, k) => `${CARD_DIR}/${what}/PROJ${k + 1}`, CP_REC = { TAB: [256, 240], INST: [232, 232] };
const cpRead = async (card, path) => ((await card.stat(path)) ? card.read(path) : new Uint8Array(0));
function cpPaths(data, what) {
  const [rec, max] = CP_REC[what], out = [];
  for (let at = 0; at + max <= data.length; at += rec) {
    const z = data.subarray(at, at + max).indexOf(0);
    if (z) out.push(new TextDecoder().decode(data.subarray(at, at + (z < 0 ? max : z))));
  }
  return out;
}
const cpJoin = (tab, inst) => {
  const out = new Uint8Array(4 + tab.length + inst.length);
  new DataView(out.buffer).setUint32(0, tab.length, true);
  out.set(tab, 4);
  out.set(inst, 4 + tab.length);
  return out;
};
const cpSplit = (d) => ({ tab: d.subarray(4, 4 + pjU32(d, 0)), inst: d.subarray(4 + pjU32(d, 0)) });
const cpNames = (paths) => pjList(paths.map((p) => p.split("/").pop()));

Object.assign(PARTS, {
  async save(link, k) {
    const card = new CardFiles(link), tab = await cpRead(card, CP_SLOT("TAB", k)), inst = await cpRead(card, CP_SLOT("INST", k));
    const samples = [...cpPaths(tab, "TAB"), ...cpPaths(inst, "INST")];
    return { sections: [{ tag: "LPRJ", data: pjJson({ from: k + 1, samples }) }, { tag: "LTAB", data: cpJoin(tab, inst) }, { tag: "LSD1", data: new Uint8Array([1]) }],
             note: samples.length ? `Its samples aren't in the file: they are on the card (${cpNames(samples)}).` : "" };
  },
  async restored(link, k, objs, secs) {
    const s = secs.find((x) => x.tag === "LTAB"), card = new CardFiles(link);
    if (!s) return (pjSamples(objs[0].data) || [0]).length ? "Its samples aren't in the file. If its tracks play the wrong ones, choose them again." : "";
    const { tab, inst } = cpSplit(s.data), gone = [];
    for (const [what, data] of [["TAB", tab], ["INST", inst]]) {
      await card.mkdir(`${CARD_DIR}/${what}`);
      await card.write(CP_SLOT(what, k), data);
      for (const p of cpPaths(data, what)) if (!(await card.stat(p))) gone.push(p);
    }
    return "Turn the FM-1 off and on to load its samples." + (gone.length ? ` These aren't on the card: ${cpNames(gone)}.` : "");
  },
});
