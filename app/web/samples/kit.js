// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// The samples page's kit maker: a kit (KIT_PUT's image, app/ui.c kit_pack: its name, the kit's sound values, then each
// key's DP_* values and its knobs 5..8, then its slots) changed key by key, from LOOM-8's own data (kitdata.json beside
// this page: the simulator's "kitdata" command writes it from the firmware, and tests/run_tests.sh checks it is this
// build's). A key plays a drum model with that model's own knobs, or the sample model on a sample of the bank. The rest
// of a kit (the kit's envelope and filter, each key's envelope, filter, pan, volume and sends) stays as it was.
import { KIT_PUT, KIT_GET, packBytes, packUnpack } from "../presets/presets.js";

// key k's values: its model, its four knobs and its knobs 5..8
export function keyOf(D, img, k) {
  const at = D.keys_at + k * D.dp_n, x = D.x_at + k * D.dpx_n;
  return { model: img[at + D.dp.model], k: [...img.slice(at + D.dp.k1, at + D.dp.k1 + 4)],
           x: [...img.slice(x, x + D.dpx_n)] };
}
// a copy of img with key k on model m, at that model's own knobs (its decay the model's own: 127)
export function setModel(D, img, k, m) {
  const out = Uint8Array.from(img), at = D.keys_at + k * D.dp_n, x = D.x_at + k * D.dpx_n, md = D.models[m];
  out[at + D.dp.model] = m;
  md.def.forEach((v, j) => { out[at + D.dp.k1 + j] = v; });
  md.def2.forEach((v, j) => { out[x + j] = v; });
  out[at + D.dp.decay] = 127;
  return out;
}
// a copy of img with key k on the sample model, playing sample s (the sample knob's number: the factory samples first,
// then user 1, user 2…), at its own pitch, from its start, forward
export function setSample(D, img, k, s) {
  const out = setModel(D, img, k, D.sample_model);
  out[D.keys_at + k * D.dp_n + D.dp.k1] = s;
  return out;
}
// a copy of img named name (up to name_len - 1 characters of printable ASCII)
export function setName(D, img, name) {
  const out = Uint8Array.from(img), clean = String(name).replace(/[^\x20-\x7e]/g, "").slice(0, D.name_len - 1);
  out.fill(0, 0, D.name_len);
  for (let i = 0; i < clean.length; i++) out[i] = clean.charCodeAt(i);
  return out;
}
export function kitNameOf(D, img) {
  let s = "";
  for (let i = 0; i < D.name_len && img[i]; i++) s += String.fromCharCode(img[i]);
  return s.trim();
}
// the sample knob's number for the bank's list (the page's items, LOOM-8's own sounds apart): user samples count from
// nfact in the list's order, wavetables left out (dsp/sample.c: they are no user slots); -1 when it isn't there
export function userIndex(D, items, it, isWt) {
  const own = items.filter((x) => !isWt(x)), i = own.indexOf(it);
  return i < 0 ? -1 : D.nfact + i;
}
// a kit's message, as the presets page sends it (slot 0..7)
export function kitFrame(D, slot, img) {
  return [0xF0, 0x7D, 0x46, 0x4C, KIT_PUT, slot & 127, D.format & 127, (D.format >> 7) & 127, ...packBytes([...img]), 0xF7];
}
// send it: 0, or LOOM-8's rc (presets.js PUT_RC)
export async function putKit(D, link, slot, img) {
  const r = await link.req(KIT_PUT, [slot, D.format & 127, (D.format >> 7) & 127, ...packBytes([...img])], 5000);
  return r.length > 1 ? r[1] : 99;
}
// user kit `slot` from the FM-1 as an image to start from: null when it is empty, or saved in a format this page does
// not edit (before 18: its keys were laid out otherwise; the FM-1 converts those when it loads them)
export async function getKit(D, link, slot) {
  const r = await link.retry(KIT_GET, [slot], 3000);
  if (r.length <= 4 || r[1] !== 0) return null;
  const fmt = r[2] | r[3] << 7, img = Uint8Array.from(packUnpack(r.slice(4)));
  return fmt >= 18 && fmt <= D.format && img.length === D.kit_len && img[0] ? img : null;
}
