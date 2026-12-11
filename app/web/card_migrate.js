// SPDX-License-Identifier: MPL-2.0
// From the standard build to the card build (docs/card/PLAN.md, step 4): a sample bank's user samples (a backup's
// LSMP section, or the bank read from a standard LOOM-8 before an install) as WAV files on the card, in user slot order,
// and the card build's tables made so number j is user slot j's file: projects made in the standard build play the
// same samples. Written over fm1-base's card files (web/fm1files.js CardFiles). tools/make_pages.py inlines it after
// app/web/samples/loom_samples.js and base/web/fm1files.js.
//   const r = await bankToCard(card, img, (f) => ...);   // { count, tables }: tables false when the card build already
//                                                        // has samples in its tables (they are kept; the files written)

const CARD_DIR = "/FM1/FM-1_16";                  // (fm1-base cards CS_DIR: /FM1/ + the card build's id_prefix)
const BANK_DIR = "/samples/LOOM-8 bank";
const TAB_REC = 256, TAB_PATH = 240, TAB_N = 32;   // (fm1-base lib/cards clib.c: a table's records; LOOM-8's 32 numbers)
const TABLES = ["CUR", "PROJ1", "PROJ2", "PROJ3"];

// int16 mono samples as a WAV file: root and loop [ls, le) in a smpl chunk
export function wavOf(pcm, rate, root = 60, loop = null) {
  const data = pcm.length * 2, smpl = 8 + 36 + (loop ? 24 : 0);
  const out = new Uint8Array(12 + 24 + smpl + 8 + data), v = new DataView(out.buffer);
  const tag = (o, t) => { for (let i = 0; i < 4; i++) out[o + i] = t.charCodeAt(i); };
  tag(0, "RIFF"); v.setUint32(4, out.length - 8, true); tag(8, "WAVE");
  tag(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
  v.setUint32(24, rate, true); v.setUint32(28, rate * 2, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true);
  let o = 36;
  tag(o, "smpl"); v.setUint32(o + 4, smpl - 8, true);
  v.setUint32(o + 8 + 12, root, true);
  v.setUint32(o + 8 + 28, loop ? 1 : 0, true);
  if (loop) { v.setUint32(o + 8 + 36 + 8, loop[0], true); v.setUint32(o + 8 + 36 + 12, loop[1] - 1, true); }
  o += smpl;
  tag(o, "data"); v.setUint32(o + 4, data, true);
  for (let i = 0; i < pcm.length; i++) v.setInt16(o + 8 + 2 * i, pcm[i], true);
  return out;
}

// a name safe on the card (FAT): no / \ : * ? " < > |, no dots or spaces at its ends
const fileName = (n) => (n || "sample").replace(/[\\/:*?"<>|\x00-\x1F]/g, "_").replace(/^[. ]+|[. ]+$/g, "") || "sample";

// the bank's user samples in user slot order (the firmware's: the entries not the factory set's and not wavetables)
export function userSlots(img) {
  return keptOf(img).filter((it) => !isFactory(it) && !isWt(it)).slice(0, TAB_N);
}

// a table file: record j the path of paths[j] ("" none) and its size
export function tableOf(files) {
  const out = new Uint8Array(TAB_N * TAB_REC), v = new DataView(out.buffer), enc = new TextEncoder();
  files.forEach((f, j) => {
    if (!f) return;
    const p = enc.encode(f.path);
    if (p.length >= TAB_PATH) throw new Error(`${f.path}: the name is too long for the card's table.`);
    out.set(p, j * TAB_REC);
    v.setUint32(j * TAB_REC + TAB_PATH + 4, f.size, true);
  });
  return out;
}

// the card build's tables hold no sample yet (none, or every record empty)
async function tablesEmpty(card) {
  for (const t of TABLES) {
    const st = await card.stat(`${CARD_DIR}/TAB/${t}`);
    if (!st) continue;
    const b = await card.read(`${CARD_DIR}/TAB/${t}`);
    for (let j = 0; j * TAB_REC < b.length; j++) if (b[j * TAB_REC]) return false;
  }
  return true;
}

export async function bankToCard(card, img, onProgress = () => {}) {
  const items = userSlots(img);
  if (!items.length) return { count: 0, tables: false };
  await card.mkdir(BANK_DIR);
  const files = [];
  for (let j = 0; j < items.length; j++) {
    const it = items[j];
    const wav = wavOf(imaDecode(it.adpcm, it.n), it.rate, it.root || 60, it.loop);
    const path = `${BANK_DIR}/${String(j + 1).padStart(2, "0")} ${fileName(it.name)}.wav`;
    const st = await card.stat(path, true);
    if (!(st && st.size === wav.length && st.crc === crc32(wav))) await card.write(path, wav);
    files.push({ path, size: wav.length });
    onProgress((j + 1) / items.length);
  }
  if (!(await tablesEmpty(card))) return { count: items.length, tables: false };
  await card.mkdir(`${CARD_DIR}/TAB`);
  const tab = tableOf(files);
  for (const t of TABLES) await card.write(`${CARD_DIR}/TAB/${t}`, tab);
  return { count: items.length, tables: true };
}
