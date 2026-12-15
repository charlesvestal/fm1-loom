// SPDX-License-Identifier: MPL-2.0
// The card build's steps around an install (fm1-base's web/installer.html APP; docs/card/PLAN.md). Before: when a
// standard LOOM-8 is running, its sample bank is read and, if it holds samples, the user is asked whether to copy them
// to the card. After: once the card build answers, LOOM-8's own sounds (the site's firmware/factory/, made by
// tools/factory_files.py) go to the card's /FM1/FM-1_16/FACTORY when missing or different, then the user's samples
// (app/web/card_migrate.js); with no m-card in the FM-1, to a USB drive on this computer instead (fm1files.js
// DriveFiles). tools/make_pages.py inlines app/web/samples/loom_samples.js, base/web/fm1files.js (in a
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
  if ((await ui.ask("This FM-1 runs the standard LOOM-8",
    `<p>Installing LOOM-8 SD erases what the standard LOOM-8 keeps on the FM-1: its three projects and your presets.</p>
    <p>Back up on the backup page first, then restore that backup on LOOM-8 SD's backup page.</p>`,
    [["go", "I backed up, install"], ["cancel", "Cancel"]])) !== "go") {
    link.close();
    return false;
  }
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
    `<p>Your LOOM-8 holds ${n} sample${n === 1 ? "" : "s"} in its sample bank. LOOM-8 SD plays samples from the
    card instead, so the installer can copy yours to the card's <code>/samples/LOOM-8 bank</code> folder, set up so
    your projects find them.</p>
    <p>Back up on the backup page first: a restore there brings your projects and presets to LOOM-8 SD.</p>`,
    [["copy", "Copy them"], ["skip", "Don't copy them"], ["cancel", "Cancel"]]);
  if (how === "cancel") return false;
  return { img: how === "copy" ? img : null };
}

// LOOM-8's sounds, then the user's samples (state.img), to a card: the m-card through the FM-1 (CardFiles) or a drive on
// this computer (DriveFiles) -> how many of the user's samples were copied
async function fill(card, state, ui) {
  const files = await fetchFactoryFiles();
  ui.say("Copying LOOM-8's sounds to the card…");
  await card.sync(files, FACTORY_CARD, (name, i, n) => ui.progress((i / n) * 100));
  let copied = 0;
  if (state && state.img) {
    ui.say("Copying your samples to the card…");
    copied = (await bankToCard(card, state.img, (f) => ui.progress(f * 100))).count;
  }
  ui.progress(100);
  return copied;
}

// no m-card to fill: a USB drive instead (USB PORT set to host in SETTINGS on the FM-1), filled here on the computer, as the FM-1's port is
// the drive's while it reads one -> true when it was filled
async function toDrive(ui, state, why) {         // (why 0: the drive already chosen over the m-card: no question)
  const how = why === 0 ? "drive" : await ui.ask("Use a USB drive?",
    `<p>${why}</p>
    <p>LOOM-8 SD can read its samples from a USB drive instead: a USB stick, or a card in a card reader, of 32 GB or
    less and formatted FAT32 (bigger ones come formatted exFAT, which LOOM-8 SD can't read). Plug it into this computer
    and choose it, and the installer copies LOOM-8's sounds to it.</p>`,
    [["drive", "Choose the drive…"], ["skip", "Not now"]]);
  if (how !== "drive") return false;
  const drive = await chooseDrive();               // (the click on the button above lets the page ask for a folder)
  if (!drive) return false;
  const copied = await fill(drive, state, ui);
  ui.say(`LOOM-8 is installed, with its sounds on ${drive.root.name}` + (copied ? ` and your ${copied} samples` : "") +
    ". Eject the drive. On the FM-1, press GLO, press SEL, choose SETTINGS, set USB PORT to host and CARD to USB drive. Then plug the " +
    "drive into the FM-1 through " +
    "a powered OTG cable. Add your own samples on the card samples page, with the drive plugged into the computer.");
  return true;
}

async function after(midi, ui, state) {
  ui.say("Waiting for LOOM-8 to start…");
  let card = null;
  for (let t = 0; t < 30 && !card; t++) {                // (it restarts after the install)
    card = await findCard(midi, () => true, 800);
    if (!card) await pause(1000);
  }
  if (!card) {
    if (await toDrive(ui, state, "LOOM-8 is installed, but it didn't answer for its card.")) return;
    throw new Error("LOOM-8 is installed, but didn't answer for its card. Install again to copy its sounds.");
  }
  let inCard = true;                                    // (a card in the m-card: its root lists; none: status 1)
  try {
    await card.ls("/");
  } catch (e) {
    if (!(e instanceof CardError && e.status === 1)) throw e;
    inCard = false;
  }
  if (inCard && await ui.ask("Copy LOOM-8's sounds to the m-card?",
    `<p>The FM-1 has a card in its m-card. The installer can copy LOOM-8's sounds to it, or to a USB drive plugged
    into this computer: a USB stick, or a card in a card reader, of 32 GB or less and formatted FAT32.</p>`,
    [["mcard", "Use the m-card"], ["drive", "Choose a USB drive…"]]) === "drive") {
    card.close();
    if (await toDrive(ui, state, 0)) return;
    throw new Error("LOOM-8 is installed, but its sounds weren't copied. Install again to copy them.");
  }
  let copied;
  try {
    copied = await fill(card, state, ui);
  } catch (e) {
    if (!(e instanceof CardError && e.status === 1)) throw e;
    card.close();
    card = null;
    if (await toDrive(ui, state, "There's no m-card in the FM-1.")) return;
    throw new Error("LOOM-8 is installed, but there's no card in the FM-1. Put the m-card in and install again " +
      "to copy its sounds, or install again and choose a USB drive.");
  } finally {
    if (card) card.close();
  }
  ui.say("LOOM-8 is installed, with its sounds on the card" + (copied ? ` and your ${copied} samples` : "") +
    ". Turn the FM-1 off and on to load them" + (copied ? ", then restore your backup on the backup page." : ".") +
    " Add your own samples on the card samples page.");
}
