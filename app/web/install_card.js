// SPDX-License-Identifier: MPL-2.0
// The card build's steps around an install (fm1-base's web/installer.html APP; docs/card/PLAN.md). Before: when a
// standard LOOM-8 is running, its sample bank is read and, if it holds samples, the user is asked whether to copy them
// to the card. After: once the card build answers, LOOM-8's own sounds (the site's firmware/factory/, made by
// tools/factory_files.py) go to the card's /FM1/FM-1_16/FACTORY when missing or different, then the user's samples
// (app/web/card_migrate.js). tools/make_pages.py inlines app/web/samples/loom_samples.js, base/web/fm1files.js (in a
// function of its own), app/web/card_migrate.js and this into one expression: ({ before, after }).

const FACTORY_URL = "../../firmware/factory/";
const FACTORY_CARD = "/FM1/FM-1_16/FACTORY";
const pause = (ms) => new Promise((r) => setTimeout(r, ms));

async function fetchFactoryFiles() {
  const r = await fetch(FACTORY_URL + "index.json");
  if (!r.ok) throw new Error(`Couldn't fetch LOOM-8's sounds (HTTP ${r.status}).`);
  const out = [];
  for (const f of await r.json()) {
    const w = await fetch(FACTORY_URL + encodeURIComponent(f.name));
    if (!w.ok) throw new Error(`Couldn't fetch ${f.name} (HTTP ${w.status}).`);
    const data = new Uint8Array(await w.arrayBuffer());
    if (data.length !== f.size || crc32(data) !== f.crc) throw new Error(`${f.name} arrived damaged. Try again.`);
    out.push({ name: f.name, data });
  }
  return out;
}

async function before(midi, ui) {
  const already = await findCard(midi, () => true, 500);   // (the card build running: nothing to copy from it)
  if (already) { already.close(); return {}; }
  const { link } = await seekLink(midi, 800);
  if (!link) return {};
  let img = null;
  try {
    ui.say("Reading your samples…");
    img = await readBank(link, (f) => ui.progress(f * 100));
  } catch (e) {
    ui.log(String(e.message));
  } finally {
    link.close();
    ui.progress(0);
    ui.say("");
  }
  const n = img ? userSlots(img).length : 0;
  if (!n) return {};
  const how = await ui.ask("Copy your samples to the card?",
    `<p>Your LOOM-8 holds ${n} sample${n === 1 ? "" : "s"} in its sample bank. The card build plays samples from the
    card instead, so the installer can copy yours to the card's <code>/samples/LOOM-8 bank</code> folder, set up so
    your projects find them.</p>
    <p>Back up on the backup page first: a restore there brings your projects and presets to the card build.</p>`,
    [["copy", "Copy them"], ["skip", "Don't copy them"], ["cancel", "Cancel"]]);
  if (how === "cancel") return false;
  return { img: how === "copy" ? img : null };
}

async function after(midi, ui, state) {
  ui.say("Waiting for LOOM-8 to start…");
  let card = null;
  for (let t = 0; t < 30 && !card; t++) {                // (it restarts after the install)
    card = await findCard(midi, () => true, 800);
    if (!card) await pause(1000);
  }
  if (!card) throw new Error("LOOM-8 is installed, but didn't answer for its card. Install again to copy its sounds.");
  try {
    const files = await fetchFactoryFiles();
    ui.say("Copying LOOM-8's sounds to the card…");
    await card.sync(files, FACTORY_CARD, (name, i, n) => ui.progress((i / n) * 100));
    let copied = 0;
    if (state && state.img) {
      ui.say("Copying your samples to the card…");
      copied = (await bankToCard(card, state.img, (f) => ui.progress(f * 100))).count;
    }
    ui.progress(100);
    ui.say("LOOM-8 is installed, with its sounds on the card" + (copied ? ` and your ${copied} samples` : "") +
      ". Turn the FM-1 off and on to load them" + (copied ? ", then restore your backup on the backup page." : ".") +
      " Add your own samples on the card samples page.");
  } catch (e) {
    if (e instanceof CardError && e.status === 1)
      throw new Error("LOOM-8 is installed, but there's no card in the FM-1. Put the m-card in and install again " +
        "to copy its sounds.");
    throw e;
  } finally {
    card.close();
  }
}
