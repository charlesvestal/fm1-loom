// SPDX-License-Identifier: MPL-2.0
// The card build's backup page: a backup's samples (its LSMP section, from the standard build) restored to the card as
// WAV files, with the tables that let the projects find them (app/web/card_migrate.js). The card build keeps its
// samples on the card, so a backup from it has no samples section (no backup here). tools/make_pages.py inlines
// app/web/samples/loom_samples.js, base/web/fm1files.js (in a function of its own) and card_migrate.js before this,
// all inside one function that returns EXTRAS.
function cardBank(data) {
  const h = data.length >= BANK_HDR ? parseHeader(data.subarray(0, BANK_HDR)) : null;
  if (!h || data.length !== BANK_HDR + h.dataLen || crc32(data.subarray(BANK_HDR)) !== h.crc)
    throw new Error("The samples in this backup are damaged.");
  return userSlots(data).length;
}
const CARD_SAMPLES = {
  tag: "LSMP",
  what: "the samples",
  check(data) {
    const n = cardBank(data);
    return n ? `${n} sample${n === 1 ? "" : "s"}, which go to the card's /samples/LOOM-8 bank folder` : "no samples";
  },
  async restore(link, data, onProgress = () => {}) {
    if (!cardBank(data)) { onProgress(1); return; }
    await bankToCard(new CardFiles(link), data, onProgress);
  },
};
// a mark that the backup came from LOOM-8 SD (one byte): the standard build's backup page says what a restore there
// leaves out (app/web/backup/extras.js SD_MARK)
const SD_MARK = {
  tag: "LSD1",
  what: "",
  async backup() { return new Uint8Array([1]); },
  check() { return "made by LOOM-8 SD, with projects 1 to 3 (projects 4 to 16 stay on the card as they are)"; },
  async restore(link, data, onProgress = () => {}) { onProgress(1); },
};
// a backup made with no card in the FM-1 (fm1-base's page: the parts left out of it)
const LEFT = {
  made: "The card wasn't in the FM-1, so the projects on it were left out. This backup has the project in the FM-1's memory, " +
        "your presets and your kits. To back up every project, put the card in, turn the FM-1 off and on, and back up " +
        "again. If your card is a USB drive, plug the drive into your computer and copy its FM1 folder.",
  opened: "It was made without the card in the FM-1, so it doesn't have every project. Restoring leaves the others as they are.",
};
return Object.assign([CARD_SAMPLES, SD_MARK], { left: LEFT, parts: typeof PARTS === "undefined" ? null : PARTS });
