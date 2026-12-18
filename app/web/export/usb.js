// SPDX-License-Identifier: MPL-2.0
// The export page's "Read from the FM-1": the backup taken straight from LOOM-8 over USB, as the backup page takes it,
// and handed to the export as the bytes of a backup file (nothing written to the FM-1: the backup's BU_REQ and the
// samples' INFO and READ only). tools/make_pages.py inlines it into the page inside one function, after what it uses:
// fm1-base's web/fm1ports.js and app/web/samples/loom_samples.js (seekLink, notFound: LOOM-8 found as the samples
// page finds it), the backup page's protocol (PB, from base/web/backup/index.html as the backup page has it filled in),
// its EXTRAS (tools/make_pages.py both_extras(): the standard build's sample bank; LOOM-8 SD's samples, files on its
// card, left out: its mark, LSD1, instead) and its Link (as QLink). tests/host/export_web.mjs runs it
// against a simulated FM-1.

// midi: a MIDIAccess with SysEx; on.status(text), on.progress(fraction, or null while the size is not known) ->
// { file: the backup file's bytes (the backup, then the samples' section, as the backup page saves it), flags (bit 0:
// LOOM-8 was playing, so what it hadn't saved yet is left out), sd: LOOM-8 SD's card (its folder read, the MIDI ports
// kept for projectCard), else null }; throws in plain words
async function readFM1(midi, on = {}) {
  const status = on.status || (() => {}), progress = on.progress || (() => {});
  const again = (e) => new Error(String(e.message || e).replace(/Press Back up again/g, "Press Read from the FM-1 again"));
  status("Looking for LOOM-8…");
  const res = await seekLink(midi);
  if (!res.link) throw new Error(notFound(res, "the export page").replace(/connect again/, "press Read from the FM-1 again"));
  const { input, output } = res.link;
  res.link.close();
  const link = new QLink(input, output);
  try {
    // which build: its identity (EXTRAS.pick: LOOM-8 SD keeps its samples on the card, so they aren't read)
    const id = await PB.handshake(link);
    if (!id || !PB.ours(id)) throw new Error("LOOM-8 didn't answer. Press Read from the FM-1 again.");
    const exs = EXTRAS.pick ? EXTRAS.pick(id) : EXTRAS;
    status("Reading the projects and presets from LOOM-8…");
    progress(null);
    let got;
    try { got = await PB.backup(link, () => progress(null)); } catch (e) { throw again(e); }
    const sections = [];
    for (const ex of exs) {
      if (!ex.backup)
        continue;                                // (a section only restored)
      if (!ex.what) {                            // (a mark, LOOM-8 SD's: nothing to read)
        sections.push({ tag: ex.tag, data: await ex.backup(link) });
        continue;
      }
      status(`Reading ${ex.what} from LOOM-8. This can take up to a minute.`);
      progress(0);
      try { sections.push({ tag: ex.tag, data: await ex.backup(link, (f) => progress(f)) }); } catch (e) { throw again(e); }
    }
    let sd = null;
    if (/^FM-1_16/.test(id)) {                   // LOOM-8 SD: its folder on the card (its projects, their samples' tables)
      status("Reading LOOM-8 SD's folder from the card…");
      progress(0);
      try {
        sd = { folder: await SD.cardFolder(new CardFiles(link), (n, t) => progress(t ? n / t : null)), input, output, have: new Map() };
      } catch (e) {
        throw new Error(`LOOM-8 SD couldn't read its card (${e.message}). Check that the card is in, then press Read from the FM-1 again.`);
      }
    }
    return { file: PB.join(got.image, sections), flags: got.flags, sd };
  } finally {
    link.close();
  }
}

// LOOM-8 SD: the files project slot (from 0) plays from the card, with its folder (readFM1's sd): the samples and
// instruments read over USB, each once; on: {status(text), progress(fraction)}
async function projectCard(sd, slot, on = {}) {
  const link = new QLink(sd.input, sd.output);
  try {
    const files = await SD.projectCard(new CardFiles(link), sd.folder, slot, sd.have,
      { status: on.status, part: (n, t) => on.progress && on.progress(t ? n / t : null) });
    return [...sd.folder, ...files];
  } catch (e) {
    throw new Error(`The samples couldn't be read from the FM-1 (${e.message}). Check the USB cable, then export again.`);
  } finally {
    link.close();
  }
}
