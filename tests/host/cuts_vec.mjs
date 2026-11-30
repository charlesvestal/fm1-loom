// SPDX-License-Identifier: MPL-2.0
// Edits of slice points by the samples page's own functions (app/web/samples/loom_samples.js), for cuts_test.c to do the
// same in C: one a line, "OP K D N | points before | points after", "-" where the page makes no change.
//   node tests/host/cuts_vec.mjs OUT
import { writeFileSync } from "node:fs";
import { addCut, moveCut, removeCut, evenCuts, cutsValid } from "../../app/web/samples/loom_samples.js";

let seed = 20261130;
const rnd = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
const NS = [128, 129, 191, 256, 400, 512, 1000, 2048, 2049, 4096, 8191, 16384, 22050, 65535, 65536, 65537, 100001, 200001, 405504, 409600];
const out = [];
const put = (op, k, d, n, a, b) => out.push(`${op} ${k} ${d} ${n} | ${a ? a.join(" ") : "-"} | ${b ? b.join(" ") : "-"}`);
for (const n of NS) {
  for (const c of [4, 8, 16, 32]) put("even", 0, c, n, null, evenCuts(c, n));
  for (let run = 0; run < 12; run++) {
    let c = evenCuts([4, 8, 16, 32][rnd(4)], n) || (cutsValid([0, 32768], n) ? [0, 32768] : null);
    if (run & 1 && n >= 2048 && cutsValid([0, 65536 - Math.ceil(65 * 65536 / n)], n)) c = [0, 65536 - Math.ceil(65 * 65536 / n)];
    for (let i = 0; c && i < 120; i++) {
      const op = rnd(8), k = rnd(c.length);
      let d = 0, r = null;
      if (op < 2 || (run > 8 && op < 5)) {
        if (c.length < 32) r = addCut(c, (c[k] + (k + 1 < c.length ? c[k + 1] : 65536)) / 2, n);
        put("add", k, 0, n, c, r);
      } else if (op < 3) {
        if (k && c.length > 2) r = removeCut(c, k);
        put("remove", k, 0, n, c, r);
      } else {
        d = (rnd(2) ? 1 : -1) * [1, 2, 7, 60, 512, 5000, 70000][rnd(7)];
        if (k) r = moveCut(c, k, c[k] + d, n);
        if (r && r[k] === c[k]) r = null;
        put("move", k, d, n, c, r);
      }
      if (r) c = r;
    }
  }
}
writeFileSync(process.argv[2], out.join("\n") + "\n");
console.log(`${out.length} edits`);
