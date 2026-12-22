// SPDX-License-Identifier: MPL-2.0
// The page's SFZ reader (app/web/card_samples/sfz.js) against the FM-1's (app/sfz.c, through tools/sfz_dump.c): the same
// regions, field by field, for files that use every opcode the FM-1 reads, and for each .sfz under the folders given.
//   node tests/host/sfz_js_test.mjs DUMP [FOLDER ...]     (DUMP: tools/sfz_dump.c built)
import { readFileSync, writeFileSync, mkdtempSync, readdirSync, statSync } from "node:fs";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { execFileSync } from "node:child_process";
import { readSfz } from "../../app/web/card_samples/sfz.js";

const dump = process.argv[2];
const CASES = {
  "signed-and-short.sfz": `<global> tune=-30
<master> transpose=1
<group> tune=-10
<region> transpose=2 sample=a.wav
<region> sample=b.wav
<group> tune=-30
<region> transpose=1 sample=c.wav
<region> transpose=-1 tune=20 sample=d.wav
<region> pitch=20 transpose=-1 sample=e.wav
<region> transpose=2 tune=-15 transpose=1 sample=f.wav
<group> sample=k.wav fil_type=hpf_2p
<region>
// 44444444444444444444
fil_type=lpf
<region> fil_type=lpf_1p
<region> fil_type=lpf_2p
<region> fil_type=lpf_4p
<region> fil_type=lpf_6p
<region> fil_type=hpf_4p
<region> fil_type=bpf_2p
<region> fil_type=
`,
  "scopes.sfz": `// a test\r\n<control> default_path=s\\\n<global> ampeg_release=0.3 volume=-3\n<master> transpose=1\n` +
    `<group> lovel=1 hivel=64 tune=-7\n<region> sample=lo.wav lokey=c3 hikey=68 pitch_keycenter=a3\n` +
    `<region> sample=../x/./hi.wav lokey=69 hikey=127 key=f#5 tune=12\n<group> lovel=65 hivel=127 /* a block\n comment */\n` +
    `<region> sample=loud sample.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=loop_continuous loop_start=10 loop_end=99\n` +
    `<group> trigger=release seq_length=3 seq_position=2\n<region> sample=rel.wav offset=4800 amp_veltrack=50\n`,
  "cc.sfz": `<control>\nset_hdcc102=1.0 set_hdcc103=0.5 set_cc7=100\n<global> volume=-80 ampeg_release=0\n` +
    `ampeg_release_oncc111=10\nset_hdcc111=0.235\n<group> volume_oncc102=80 tune_oncc7=12\n<region> sample=a.wav\n` +
    `<group> volume_oncc103=80 cutoff=500 cutoff_oncc103=1200 cutoff_oncc9=600\n<region> sample=b.wav\n`,
  "misc.sfz": `<global> fil_type=lpf_4p cutoff=2000 resonance=6 fil_keytrack=50 fileg_attack=0.1 fileg_depth=1200\n` +
    `pitchlfo_freq=5 pitchlfo_depth=20 pitchlfo_delay=0.5 amplfo_freq=3 amplfo_depth=2 pan=-30 amplitude=80\n` +
    `amplitude_oncc1=50 pitch_oncc1=100 cutoff_oncc1=1200\n<group> sw_last=c1 sw_default=c1\n<region> sample=a.wav\n` +
    `<group> sw_last=d1\n<region> sample=b.wav lokey=db2 hikey=e#3 hivel=-4 lovel=200\n<curve> v000=0 v127=1\n` +
    `<region> sample=c.wav loopmode=one_shot trigger=first\n`,
};
const FIELDS = ["lokey", "hikey", "lovel", "hivel", "root", "loop", "trigger", "seq_len", "seq_pos", "sw", "cents", "volume",
  "offset", "ls", "le", "amp_a", "amp_d", "amp_s", "amp_r", "veltrack", "amp", "cc1_amp", "cc1_pitch", "cc1_cut", "fil",
  "cutoff", "res", "fil_keytrack", "fil_a", "fil_d", "fil_s", "fil_r", "fil_depth", "plfo_hz", "plfo_depth", "plfo_delay",
  "alfo_hz", "alfo_depth", "flfo_hz", "flfo_depth", "pan"];
let bad = 0, n = 0;
function check(path, name) {
  const want = [];
  let sw = -1;
  for (const line of execFileSync(dump, [path], { maxBuffer: 1 << 26 }).toString("latin1").split("\n")) {
    if (!line) continue;
    if (line.startsWith("sw ")) { sw = Number(line.slice(3)); continue; }
    const r = {};
    for (const kv of line.split("\t")) { const i = kv.indexOf("="); r[kv.slice(0, i)] = kv.slice(i + 1); }
    want.push(r);
  }
  const got = readSfz(readFileSync(path).toString("latin1"), path);
  let why = got.regions.length !== want.length ? `${got.regions.length} regions, the FM-1 ${want.length}` :
            got.swDefault !== sw ? `sw_default ${got.swDefault}, the FM-1 ${sw}` : "";
  for (let i = 0; i < want.length && !why; i++) {
    if (got.regions[i].path !== want[i].path) why = `region ${i}: path ${got.regions[i].path}, the FM-1 ${want[i].path}`;
    for (const f of FIELDS) {
      const a = got.regions[i][f], b = Number(want[i][f]);
      if (!why && Math.abs(a - b) > Math.max(1e-3, Math.abs(b) * 1e-5)) why = `region ${i}: ${f} ${a}, the FM-1 ${b}`;
    }
  }
  console.log(`  ${why ? "FAIL" : "ok  "} ${name}: ${want.length} regions` + (why ? ` (${why})` : ""));
  bad += !!why;
  n++;
}
const tmp = mkdtempSync(join(tmpdir(), "sfzjs-"));
for (const [name, text] of Object.entries(CASES)) { writeFileSync(join(tmp, name), text, "latin1"); check(join(tmp, name), name); }
const walk = (d) => { for (const f of readdirSync(d)) { const p = join(d, f); if (f.startsWith(".")) continue;
  let st; try { st = statSync(p); } catch (_) { continue; }   // (a name the volume spells otherwise: left out)
  if (st.isDirectory()) walk(p); else if (/\.sfz$/i.test(f)) check(p, p); } };
for (const d of process.argv.slice(3)) walk(d);
console.log(`sfz.js: ${n - bad} of ${n} files as the FM-1 reads them`);
process.exit(bad ? 1 : 0);
