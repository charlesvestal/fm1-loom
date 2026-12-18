// SPDX-License-Identifier: MPL-2.0
// LOOM-8 SD's card for the export page: what a project plays from the FM-1's card, read over USB (fm1-base's
// web/fm1files.js CardFiles, its streamed read: ~550 KB/s) and handed to the SD build's wasm as files on its card in
// memory (render.js boot). LOOM-8 SD's own folder (CS_DIR: /FM1/FM-1_16) whole but its packed copies (PACK: the FM-1
// makes them again); then a project's samples, as its table names them (CS_DIR/TAB/PROJn: base's lib/cards clib.c,
// records of CLIB_REC bytes, each a whole path), and its instruments (CS_DIR/INST/PROJn: app/lmulti.c, records of
// MS_PATH bytes, each a .sfz's path) with the samples their regions play (readSfz: app/web/card_samples/sfz.js, as
// app/sfz.c reads them). tools/make_pages.py inlines it into the page's LIB after fm1files.js and sfz.js;
// tests/host/export_web.mjs runs it against a simulated card.
//   cardFolder(card, onPart) -> [{path, data}]; projectNeeds(folder, slot) -> {samples, sfz};
//   projectCard(card, folder, slot, have, on) -> [{path, data}] (have: a Map of the files read before, kept up to date)

const SD_DIR = "/FM1/FM-1_16";                    // (tools/card_conf.py id_prefix: fm1-base's CS_DIR /FM1/<id_prefix>)
const CLIB_REC_B = 256, CLIB_PATH_B = 240, MS_PATH_B = 232;

// each record's path (the zero-ended string at its start) and, at sizeAt, its file's size (u32; null: none kept), the
// empty ones left out
function recs(data, rec, max, sizeAt) {
  const out = [], dec = new TextDecoder();
  for (let at = 0; at + max <= data.length; at += rec) {
    const z = data.subarray(at, at + max).indexOf(0), n = z < 0 ? max : z;
    const s = sizeAt == null ? null : (data[at + sizeAt] | data[at + sizeAt + 1] << 8 | data[at + sizeAt + 2] << 16 | data[at + sizeAt + 3] << 24) >>> 0;
    if (n) out.push({ path: dec.decode(data.subarray(at, at + n)), size: s });
  }
  return out;
}

// LOOM-8 SD's folder on the card, but its packed copies: [{path, data}]; onPart(bytes, total) as it reads
export async function cardFolder(card, onPart) {
  const files = [];
  const walk = async (dir) => {
    for (const e of await card.ls(dir)) {
      const p = `${dir}/${e.name}`;
      if (e.folder) { if (e.name !== "PACK") await walk(p); } else files.push({ path: p, size: e.size });
    }
  };
  await walk(SD_DIR);
  const total = files.reduce((n, f) => n + f.size, 0);
  let done = 0;
  for (const f of files) {
    f.data = await card.readFast(f.path, f.size, (n) => { if (onPart) onPart(done + n, total); });
    done += f.size;
  }
  return files.map(({ path, data }) => ({ path, data }));
}

// a project's (slot, from 0) samples [{path, size}] and instruments [{path}], as its table (clib_rec_t: the path, then
// hash, size, date) and its instruments' list name them
export function projectNeeds(folder, slot) {
  const get = (p) => folder.find((f) => f.path === p);
  const tab = get(`${SD_DIR}/TAB/PROJ${slot + 1}`), inst = get(`${SD_DIR}/INST/PROJ${slot + 1}`);
  return { samples: tab ? recs(tab.data, CLIB_REC_B, CLIB_PATH_B, CLIB_PATH_B + 4) : [],
           sfz: inst ? recs(inst.data, MS_PATH_B, MS_PATH_B, null) : [] };
}

// the files a project needs on the card besides LOOM-8 SD's folder: its samples, its instruments' .sfz files and the
// samples they play, each read once (have: path -> data, the ones read for other projects), no folder listed (the
// streamed read gives each one's size). A file gone from the card is left out (the FM-1 plays it silent too).
// on: {status(text), part(bytes, total)}
export async function projectCard(card, folder, slot, have, on = {}) {
  const need = projectNeeds(folder, slot);
  const read = async (list, what) => {
    const todo = list.filter((f, i) => !have.has(f.path) && list.findIndex((g) => g.path === f.path) === i);
    const known = todo.reduce((n, f) => n + (f.size || 0), 0);
    let done = 0;
    if (todo.length && on.status) on.status(what(todo.length, known));
    for (const f of todo) {
      try {
        const d = await card.readFast(f.path, f.size, (n) => { if (on.part) on.part(done + n, known); });
        have.set(f.path, d);
        done += d.length;
      } catch (e) {
        if (e.status !== 2) throw e;              // (CF_E_NONE: gone from the card)
      }
    }
  };
  await read(need.sfz, (n) => `Reading ${n === 1 ? "the instrument" : `${n} instruments`} from the card…`);
  const want = [...need.samples];
  for (const s of need.sfz)
    if (have.has(s.path))
      want.push(...readSfz(new TextDecoder("latin1").decode(have.get(s.path)), s.path).regions.map((r) => ({ path: r.path, size: null })));
  await read(want, (n, kb) => `Reading ${n} sample${n === 1 ? "" : "s"} from the card${kb ? ` (${Math.round(kb / 1024)} KB or more)` : ""}…`);
  return [...need.sfz, ...want].map((f) => f.path).filter((p, i, a) => a.indexOf(p) === i && have.has(p))
    .map((p) => ({ path: p, data: have.get(p) }));
}
