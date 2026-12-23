// SPDX-License-Identifier: MPL-2.0
// The Sampler, the app RECORD SAMPLE opens (app/sampler, on the site as firmware/sampler/ with its
// index.json), onto the m-card: the installer (install_card.js) and the card samples page (card_samples/) copy it.

const SAMPLER_CARD = "/MBOOT/APPS/SAMPLER";
const FACTORY_CARD = "/FM1/FM-1_16/FACTORY";     // (LOOM-8's own sounds, the site's firmware/factory/: app/lcard.c)

// the files a folder of the site holds, by its index.json, each checked -> [{ name, data }]; what: for the errors
async function fetchFiles(url, what) {
  const r = await fetch(url + "index.json");
  if (!r.ok) throw new Error(`Couldn't fetch ${what} (HTTP ${r.status}).`);
  const out = [];
  for (const f of await r.json()) {
    const w = await fetch(url + encodeURIComponent(f.name));
    if (!w.ok) throw new Error(`Couldn't fetch ${f.name} (HTTP ${w.status}).`);
    const data = new Uint8Array(await w.arrayBuffer());
    if (data.length !== f.size || cfCrc32(data) !== f.crc) throw new Error(`${f.name} arrived damaged. Try again.`);
    out.push({ name: f.name, data });
  }
  return out;
}

const appVersion = (meta) => (/^version=([\d.]+)/m.exec(new TextDecoder().decode(meta)) || ["", "0"])[1].split(".").map(Number);
function newer(a, b) {                            // (0.10 is newer than 0.9)
  for (let i = 0; i < Math.max(a.length, b.length); i++) if ((a[i] || 0) !== (b[i] || 0)) return (a[i] || 0) > (b[i] || 0);
  return false;
}

// the Sampler into the card's folder: "copied", "there" (the same already), or "newer" (the card's is, and stays)
async function addSampler(card, url, onFile) {
  const files = await fetchFiles(url, "the Sampler"), meta = SAMPLER_CARD + "/META.TXT";
  if (await card.stat(meta) && newer(appVersion(await card.read(meta)), appVersion(files.find((f) => f.name === "META.TXT").data)))
    return "newer";
  for (const d of ["/MBOOT", "/MBOOT/APPS"]) await card.mkdir(d);
  return (await card.sync(files, SAMPLER_CARD, onFile)).length ? "copied" : "there";
}

// LOOM-8's own sounds into the card's folder, those missing or different -> how many were copied
async function addFactory(card, url, onFile) {
  return (await card.sync(await fetchFiles(url, "LOOM-8's sounds"), FACTORY_CARD, onFile)).length;
}
