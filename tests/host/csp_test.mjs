// SPDX-License-Identifier: MPL-2.0
// The page's packer (app/web/card_samples/csp.js) against the FM-1's (fm1-base card.c cs_pack): each WAV packed by the
// card build's simulator (tests/card/run.sh: build/csp/pack/NAME_HASH.CSP from build/csp/wav/NAME.wav) and by csp.js
// the same, byte for byte (header, slice points from cue markers, every packed sector).
//   node tests/host/csp_test.mjs DIR     (DIR: build/csp, with wav/ and pack/)
import { readFileSync, readdirSync } from "node:fs";
import { join, resolve, dirname } from "node:path";
import { fileURLToPath } from "node:url";
import { packCsp, unpackCsp } from "../../app/web/card_samples/csp.js";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");
const dir = resolve(process.argv[2] || "build/csp");
const lut = null;                                    // (the old format's table: none now)
let bad = 0, n = 0;
for (const f of readdirSync(join(dir, "pack"))) {
  const name = f.replace(/_[0-9A-F]{8}\.CSP$/, "");
  const want = new Uint8Array(readFileSync(join(dir, "pack", f)));
  const got = packCsp(new Uint8Array(readFileSync(join(dir, "wav", name + ".wav"))), lut);
  let at = -1;
  if (!got || got.length !== want.length) at = -2;
  else for (let i = 0; i < want.length && at < 0; i++) if (got[i] !== want[i]) at = i;
  console.log(`  ${at === -1 ? "ok  " : "FAIL"} ${name}: ${want.length} bytes` +
    (at === -2 ? ` (csp.js: ${got ? got.length : "none"})` : at >= 0 ? ` (first difference at byte ${at})` : ", the same"));
  bad += at !== -1;
  n++;
}
// the decoder: each packed file as the page plays it (unpackCsp) against the FM-1's (pcm/NAME.raw: the simulator's cs_read)
let dbad = 0, dn = 0;
for (const f of readdirSync(join(dir, "pack"))) {
  const name = f.replace(/_[0-9A-F]{8}\.CSP$/, ""), rawPath = join(dir, "pcm", name + ".raw");
  let want;
  try { want = new Int16Array(new Uint8Array(readFileSync(rawPath)).buffer); } catch (_) { continue; }
  const got = unpackCsp(new Uint8Array(readFileSync(join(dir, "pack", f))), lut);
  let at = -1;
  if (!got || got.x.length !== want.length) at = -2;
  else for (let i = 0; i < want.length && at < 0; i++) if (got.x[i] !== want[i]) at = i;
  console.log(`  ${at === -1 ? "ok  " : "FAIL"} decoded ${name}: ${want.length} samples` +
    (at === -2 ? ` (unpackCsp: ${got ? got.x.length : "none"})` : at >= 0 ? ` (first difference at sample ${at})` : ", the same"));
  dbad += at !== -1;
  dn++;
}
bad += dbad;
console.log(bad ? `csp: ${bad} differ` : `csp: ${n} packed and ${dn} decoded the same`);
process.exit(bad ? 1 : 0);
