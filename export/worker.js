// SPDX-License-Identifier: MPL-2.0
// The export page's Worker (a module worker): render.js away from the page, so the page stays responsive. Messages in:
// {type: "setup", wasm, file, card} -> {type: "slots", slots} | {type: "error", message} (card: LOOM-8 SD's files,
// [{path, data}], the wasm LOOM-8 SD's: render.js boot);
// {type: "open", slot} -> {type: "opened", song, scenes}; {type: "render", pick} -> {type: "progress", p} ...,
// then {type: "wav", bytes} (transferred: a WAV, or with pick.stems a zip of the master, the tracks' WAVs and their
// notes' MIDI file); {type: "midi", pick} -> {type: "mid", bytes} (transferred: a MIDI file; null without a note).
// ./extras.js is written by tools/make_pages.py next to this file: a module whose default export returns the backup
// page's EXTRAS (app/web/samples/loom_samples.js and app/web/backup/extras.js in one function, as the backup page has
// them), for a backup's samples.
import { exportSetup, exportOpen, exportRender, exportMidi, useExtras } from "./render.js";
import extras from "./extras.js";

useExtras(extras);
self.onmessage = async (e) => {
  const m = e.data;
  try {
    if (m.type === "setup") {
      postMessage({ type: "slots", slots: await exportSetup(m.wasm, new Uint8Array(m.file), m.card || null) });
    } else if (m.type === "open") {
      postMessage({ type: "opened", ...exportOpen(m.slot) });
    } else if (m.type === "render") {
      const bytes = await exportRender(m.pick, (p) => postMessage({ type: "progress", p }));
      postMessage({ type: "wav", bytes }, [bytes.buffer]);
    } else if (m.type === "midi") {
      const bytes = exportMidi(m.pick);
      postMessage({ type: "mid", bytes }, bytes ? [bytes.buffer] : []);
    }
  } catch (err) {
    postMessage({ type: "error", message: err.message || String(err) });
  }
};
