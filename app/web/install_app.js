// SPDX-License-Identifier: MPL-2.0
// LOOM-8's steps around an install (fm1-base's web/installer.html APP): since 0.8 LOOM-8's own sounds (the kits'
// drums, the instruments, the sweep, the vinyl) live in the user sample bank, marked as the factory set's, after the
// user's samples. Before writing: the bank read from the LOOM-8 running (if one is), and whether the factory set fits
// beside it; if not, asked: the user's samples made smaller to fit (makeRoom), the install without the set, or
// nothing. A bank too full for 0.19's windows (200 KB; 216 before) is handled the same way: made smaller to fit, or
// only the set kept. After: the set added, the bank sent. A bank that couldn't be read is never written: it may hold
// the user's samples. A bank with none of the user's samples (a first install) also gets the four breaks, which the slice
// engine's presets play: they and the set nearly fill it, so a bank with samples in it is left without them (the samples
// page adds them, or leaves them out again). tools/make_pages.py inlines app/web/samples/loom_samples.js
// before this and wraps both into one expression: ({ before, after }).

const FACTORY_URL = "../samples/factory.bin", BREAKS_URL = "../samples/breaks.bin";
const esc = (t) => String(t).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const kb = (b) => `${Math.round(b / 1024)} KB`;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function fetchBank(url) {
  const r = await fetch(url);
  if (!r.ok) throw new Error(`Couldn't fetch LOOM-8's sounds (HTTP ${r.status}).`);
  return new Uint8Array(await r.arrayBuffer());
}

// items, with the breaks before them when none of them is the user's and it all fits
function withBreaks(items, breaks) {
  if (items.some((it) => !isFactory(it))) return items;
  const all = [...breaks, ...items];
  return fitsBank(all) ? all : items;
}

// the last thing said: which breaks a bank with the user's samples is without, if any
function installed(items, breaks) {
  const out = breaks.filter((b) => !items.some((it) => it.name === b.name));
  return "LOOM-8 is installed, with its sounds." + (out.length ? ` ${out.length === breaks.length ? "The breaks" : "Some breaks"} ` +
    "the slice presets play aren't in the sample bank, to leave room for your samples: add them from the samples page." : "");
}

// -> { found: a LOOM-8 answered, items: its bank's (kept as stored; [] an empty bank), or null if they couldn't be
// read (it failed, or that LOOM-8 is too old to send them) }; { found: false } when there's no LOOM-8 running
async function readItems(midi, ui, wait) {
  const { link, loom } = await seekLink(midi, wait);
  if (!link) return loom ? { found: true, items: null } : { found: false };   // (loom: it answered, but not for its samples)
  try {
    ui.say("Reading your samples…");
    const img = await readBank(link, (f) => ui.progress(f * 100));
    return { found: true, items: img ? keptOf(img) : [] };
  } catch (e) {
    ui.log(String(e.message));
    return { found: true, items: null };
  } finally {
    link.close();
    ui.progress(0);
  }
}

// the bank as it is fits the windows of the firmware being installed (a bank from 0.18 or older was made for 216 KB,
// the bank is 200 KB since 0.19: the new firmware refuses a fuller one whole, LOOM-8's own sounds with it)
function fitsBank(items) {
  if (!items.length) return true;                           // (an empty bank)
  try { userBank(items); return true; } catch (e) { if (e instanceof TooLong) return false; throw e; }
}

// what to do when the set does not fit as it is (or the bank is too full for 0.19's): "room" (r.items), "skip" or
// "cancel"
async function decide(ui, kept, factory, r, tooBig) {
  const own = kept.filter((it) => !isFactory(it));
  const ownBytes = own.reduce((a, it) => a + sampleBytes(it.n, it.cuts ? it.cuts.length : 0), 0);
  const setBytes = factoryMissing(kept, factory).reduce((a, it) => a + sampleBytes(it.n), 0);
  if (tooBig) {
    const intro = `<p>From 0.19 the sample bank holds 200 KB, 16 KB less than before, to make room for new sounds.
      Your samples take ${kb(ownBytes)}, so they don't fit beside LOOM-8's own sounds as they are.</p>`;
    if (r) {
      return ui.ask("Make room in the sample bank?", intro +
        `<p>They fit if ${r.changed.map((n) => `<b>${esc(n)}</b>`).join(", ")} ${r.changed.length > 1 ? "are" : "is"}
        stored at ${r.cap / 1000 | 0} kHz: what is above ${r.cap / 2000 | 0} kHz goes. That can't be undone on the
        FM-1, so keep a backup (or the original files). The rest stays as it is.</p>
        <p>If you install without your samples, the bank keeps only LOOM-8's own sounds.</p>`,
        [["room", "Make room"], ["skip", "Install without my samples"], ["cancel", "Cancel"]]);
    }
    return ui.ask("Your samples don't fit", intro +
      `<p>Even at 11 kHz they don't fit. To keep them, cancel, remove some samples on the samples page and install
      again. If you install now, the bank keeps only LOOM-8's own sounds.</p>`,
      [["skip", "Install without my samples"], ["cancel", "Cancel"]]);
  }
  const intro = `<p>From 0.8, LOOM-8's own sounds (the kits' drums, the instruments, the sweep and the vinyl:
    ${kb(setBytes)}) live in the sample bank, after your samples. Your samples take ${kb(ownBytes)}, so they
    don't fit beside them as they are.</p>`;
  if (r) {
    return ui.ask("Make room for LOOM-8's sounds?", intro +
      `<p>They fit if ${r.changed.map((n) => `<b>${esc(n)}</b>`).join(", ")} ${r.changed.length > 1 ? "are" : "is"}
      stored at ${r.cap / 1000 | 0} kHz: what is above ${r.cap / 2000 | 0} kHz goes. That can't be undone on the FM-1,
      so keep a backup (or the original files). The rest stays as it is.</p>
      <p>Without LOOM-8's sounds, the kits and presets that use them are silent until you add them from the samples
      page.</p>`,
      [["room", "Make room"], ["skip", "Install without them"], ["cancel", "Cancel"]]);
  }
  return ui.ask("Not enough room for LOOM-8's sounds", intro +
    `<p>Even at 11 kHz they don't fit. You can install now and, on the samples page, remove some samples and then add
    LOOM-8's sounds. Until then the kits and presets that use them are silent.</p>`,
    [["skip", "Install without them"], ["cancel", "Cancel"]]);
}

// LOOM-8 SD running (its USB name, "LOOM-8 SD FM-1"; a development build's "LOOM-8 card FM-1"): the standard build in its
// place erases what LOOM-8 SD keeps in the FM-1's own flash, the open project among it (2026-12-15) -> said and asked
const SD_PORT = /LOOM-8 (SD|card) FM-1/i;
async function crossing(midi, ui) {
  if (![...midi.inputs.values()].some((p) => SD_PORT.test(p.name || ""))) return true;
  return (await ui.ask("This FM-1 runs LOOM-8 SD",
    `<p>Installing the standard LOOM-8 erases what LOOM-8 SD keeps on the FM-1 itself, including the project that is
    open. The projects and samples on the card stay.</p>
    <p>Back up on LOOM-8 SD's backup page first. A restore there brings everything back if you return.</p>`,
    [["go", "I backed up, install"], ["cancel", "Cancel"]])) === "go";
}

async function before(midi, ui) {
  let factory, breaks = [];
  if (!(await crossing(midi, ui))) return false;
  try { factory = factoryOf(await fetchBank(FACTORY_URL)); } catch (e) { ui.log(String(e.message)); return { factory: null }; }
  try { breaks = keptOf(await fetchBank(BREAKS_URL)); } catch (e) { ui.log(String(e.message)); }   // (without them, then)
  const { found, items: kept } = await readItems(midi, ui, 800);
  ui.say("");
  // looked at after the install: no LOOM-8 running, or (unread) there is one but its samples couldn't be read
  if (!kept) return { factory, breaks, later: true, unread: found };
  const tooBig = !fitsBank(kept);                           // (a bank from 0.18 or older: up to 216 KB)
  if (!tooBig && !factoryMissing(kept, factory).length) {
    const items = withBreaks(kept, breaks);
    return items === kept ? { factory, breaks, kept } : { factory, breaks, items };   // (kept: nothing to add)
  }
  const r = makeRoom(kept, factory);
  if (r && !r.cap) return { factory, breaks, items: withBreaks(r.items, breaks) };
  const how = await decide(ui, kept, factory, r, tooBig);
  if (how === "cancel") return false;
  if (how === "skip") return tooBig ? { factory, breaks, items: factoryMissing([], factory) } : { factory, skipped: true };
  return { factory, breaks, items: r.items };
}

async function after(midi, ui, state) {
  if (!state || !state.factory) return;
  if (state.skipped) {
    ui.say("LOOM-8 is installed. Its own sounds aren't in the sample bank yet: add them from the samples page.");
    return;
  }
  let link = null;
  ui.say("Waiting for LOOM-8 to start…");
  for (let t = 0; t < 30 && !link; t++) {                   // (it restarts after the install)
    link = await findLink(midi, 800);
    if (!link) await sleep(1000);
  }
  if (!link) throw new Error("LOOM-8 is installed, but didn't answer for its sounds: add them from the samples page.");
  try {
    let items = state.items, there = state.kept;             // (no items: nothing to add to what is there)
    if (state.later) {                                       // read now, from the LOOM-8 just installed
      link.close();
      link = null;
      const { items: kept } = await readItems(midi, ui, 1500);
      // couldn't be read (or it went away), or couldn't before and is empty now: the new LOOM-8 may not take the bank
      // that is there (0.18's 216 KB, too full for 0.19), so it isn't known to be empty
      if (!kept || (state.unread && !kept.length)) {
        ui.say("LOOM-8 is installed. Your samples couldn't be read, so they were left as they are. You can add " +
          "LOOM-8's sounds on the samples page.");
        return;
      }
      if (factoryMissing(kept, state.factory).length) {
        const r = makeRoom(kept, state.factory);
        let how = r && !r.cap ? "room" : await decide(ui, kept, state.factory, r);
        if (how !== "room") {
          ui.say("LOOM-8 is installed. Its own sounds aren't in the sample bank yet: add them from the samples page.");
          return;
        }
        items = r.items;
      }
      const all = withBreaks(items || kept, state.breaks);
      if (all !== kept) items = all;
      there = kept;
      link = await findLink(midi, 1500);
      if (!link) throw new Error("LOOM-8 stopped answering: add its sounds from the samples page.");
    }
    if (!items) { ui.say(installed(there, state.breaks)); return; }
    const img = build(items).img;
    ui.say("Adding LOOM-8's sounds to the sample bank…");
    await sendBank(link, img, (f) => ui.progress(f * 100));
    ui.progress(100);
    ui.say(installed(items, state.breaks));
  } finally {
    if (link) link.close();
  }
}
