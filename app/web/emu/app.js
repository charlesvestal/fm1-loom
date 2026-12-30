// SPDX-License-Identifier: MPL-2.0
// LOOM-8's own part of fm1-base's emulator page (base/web/emu/index.html; fm1-base's build loads it as app_own.js
// beside the emulator's parts, when the emulator is switched on). It works through the page's own names (KEYMAP,
// holdDown, turn, knobs, buttons, shortcuts, controls, node): the projects saved by the earlier page, what each
// control does on hover, and LOOM-8's computer keys: Space PLAY, Enter REC, / SEQ, as everywhere on the page, not
// only on the panel. A control reached with Tab keeps Space and Enter for itself (it presses that control); one
// clicked with the mouse or a finger does not, so Space stays PLAY after playing the panel with the mouse.

// the projects the page kept before it was fm1-base's (its own key), moved to fm1-base's page's key once
const OLD_STORE = "xy-emu-store", STORE = "loom-emu-store";
function moveStore() {
  try {
    const old = localStorage.getItem(OLD_STORE);
    if (old === null) return;
    if (localStorage.getItem(STORE) === null) localStorage.setItem(STORE, old);
    localStorage.removeItem(OLD_STORE);
  } catch { /* private window: nothing kept */ }
}

// what each control does, on hover and for a screen reader (the Buttons list below the panel says the same)
const TIP = { FX: "Sends and effects", SEL: "The page's list: copy, paste, weave, presets", ENV: "Envelope and filter",
  LFO: "LFO", EDIT: "The sound", GLO: "Mix, master and setup", HOME: "Arrange; held, the shift key", SAVE: "Save",
  ARP: "Players: arp, strum, hold", SEQ: "Steps; held, play the notes a step takes", PLAY: "Start / stop",
  REC: "Held: record; stopped, a tap: step record", "OCT-": "An octave down", "OCT+": "An octave up", SELECT: "Page",
  ALGORITHM: "Track", PRESETS: "Next sound", MASTER: "Volume" };
function tips() {
  for (const [n, b] of Object.entries(buttons)) if (TIP[n]) { b.hit.title = TIP[n]; b.hit.setAttribute("aria-description", TIP[n]); }
  for (const [n, k] of Object.entries(knobs)) {
    if (!TIP[n] || n === "MASTER") continue;
    const how = k.hit.getAttribute("aria-description");
    k.hit.title = TIP[n];
    k.hit.setAttribute("aria-description", how ? `${TIP[n]}. ${how}` : TIP[n]);
  }
}

// the computer's keys: fm1-base's map (white keys Q-I, A-K; black keys 1-0, -; Esc HOME; Z / X octave) and LOOM-8's
const KNOB_KEYS = new Set(["ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "PageUp", "PageDown", "Home", "End"]);
function keyboard() {
  const map = { ...KEYMAP, Space: { btn: BTN.PLAY }, Enter: { btn: BTN.REC }, Slash: { btn: BTN.SEQ } };
  let clicked = null;                    // the control the mouse or a finger last gave the focus to
  controls.addEventListener("pointerdown", (e) => { clicked = e.target.closest(".hit"); }, true);
  addEventListener("keydown", (e) => { if (e.key === "Tab") clicked = null; }, true);
  addEventListener("keydown", (e) => {
    if (!node || !shortcuts.checked || e.metaKey || e.ctrlKey || e.altKey) return;
    const t = e.target;
    if (t !== document.body && t !== document.documentElement && !controls.contains(t)) return;   // the page's fields
    const hit = t.closest ? t.closest(".hit") : null;
    if (hit && hit.classList.contains("knob") && KNOB_KEYS.has(e.key)) return;   // a knob turns with its keys
    if (hit && hit !== clicked && (e.key === " " || e.key === "Enter")) return;   // reached with Tab: presses it
    if (e.code === "ArrowUp" || e.code === "ArrowDown") {
      turn(knobs.SELECT, e.code === "ArrowUp" ? 1 : -1);
      e.preventDefault(); e.stopPropagation();
      return;
    }
    const m = map[e.code];
    if (!m) return;
    e.preventDefault(); e.stopPropagation();
    if (!e.repeat) holdDown("k" + e.code, m.key !== undefined ? "key" : "btn", m.key !== undefined ? m.key : m.btn);
  }, true);
}

// ---------------------------------------------------------------- a real FM-1 as this page's panel
// Its buttons, keys, knobs and MASTER work this emulator. A firmware on fm1-base with screen mirroring (LOOM-8: a
// development build, ./build.sh --dev) reports its whole panel (base/device/mirror.c cmd 0x53). Any other firmware
// sends only the notes of its keys over USB: those press the panel's keys. The FM-1's own sound is muted while it
// reports its panel (mirror.c op 7): what is heard is the emulator. Nothing is written to the FM-1.
const MR_REQ = 0x50, MR_INPUT = 0x53, MR_REMOTE = 0x54;
const FM1_NAMES = /fm-?1|felucca|composite|sinco|usb-midi|optimist|sloop|melodee|loom/i;
const FM1_ENCS = ["SELECT", "ALGORITHM", "PRESETS", "KNOB1", "KNOB2", "KNOB3", "KNOB4"];
function pack7(bytes) {
  const out = []; let acc = 0, nb = 0;
  for (const b of bytes) { acc |= b << nb; nb += 8; while (nb >= 7) { out.push(acc & 0x7F); acc >>= 7; nb -= 7; } }
  if (nb) out.push(acc & 0x7F);
  return out;
}
function unpack7(src) {
  const out = []; let acc = 0, nb = 0;
  for (const b of src) { acc |= (b & 0x7F) << nb; nb += 7; if (nb >= 8) { out.push(acc & 0xFF); acc >>= 8; nb -= 8; } }
  return out;
}
function frame(cmd, body) {
  let s = 0;
  for (const b of body) s += b;
  return Uint8Array.from([0xF0, ...pack7([0x00, 0x59, cmd, body.length, 0, 0, ...body, ~s & 0xFF]), 0xF7]);
}
function realPanel() {
  const bar = document.querySelector(".bar"), btn = document.createElement("button"), said = document.createElement("span");
  if (!bar || document.getElementById("fm1-connect")) return;
  btn.type = "button"; btn.id = "fm1-connect"; btn.textContent = "Connect FM-1";
  said.id = "fm1-said"; said.setAttribute("role", "status");
  bar.append(btn, said);
  let access = null, input = null, output = null, alive = 0, full = false, noteKeys = new Map(), was = null, seq = 0;
  let sx = [], inSx = false;
  const tell = (t) => { said.textContent = t; };
  const out = (cmd, ...b) => { try { if (output) output.send(frame(cmd, b)); } catch { /* unplugged: onstatechange says so */ } };
  const hold = (map, id, on, v) => { if (on) map.set(id, v); else map.delete(id); };
  function letAllGo() {
    for (const id of [...btnHeldBy.keys()]) if (String(id).startsWith("fm1")) btnHeldBy.delete(id);
    for (const id of [...keyHeldBy.keys()]) if (String(id).startsWith("fm1")) keyHeldBy.delete(id);
    noteKeys.clear();
    syncButtons(); syncKeys();
  }
  function panelReport(b) {                 // buttons u16, keys u32, seven encoders int8, MASTER u16
    const first = !full;
    if (first) { full = true; letAllGo(); out(MR_REMOTE, seq = seq + 1 & 127, 7, 1, 0, 0); tell("FM-1 connected: all buttons, keys and knobs"); }
    const bm = b[0] | b[1] << 8, km = (b[2] | b[3] << 8 | b[4] << 16 | b[5] << 24) >>> 0, ms = b[13] | b[14] << 8;
    for (let i = 0; i < 14; i++) hold(btnHeldBy, "fm1b" + i, bm >>> i & 1, i);
    for (let i = 0; i < 27; i++) hold(keyHeldBy, "fm1k" + i, km >>> i & 1, i);
    syncButtons(); syncKeys();
    FM1_ENCS.forEach((n, i) => { const d = b[6 + i] << 24 >> 24; if (d) turn(knobs[n], d); });
    if (was === null || Math.abs(ms - was) > 24) {          // (the pot's last bits jitter)
      if (was !== null || ms > 0) turn(knobs.MASTER, (ms - master) / 64);
      was = ms;
    }
  }
  function sysex(raw) {
    const m = unpack7(raw);
    if (m[0] !== 0 || m[1] !== 0x59) return;
    const n = m[3] | m[4] << 8 | m[5] << 16;
    if (m.length < n + 7) return;
    let s = 0;
    for (let i = 6; i < 6 + n; i++) s += m[i];
    if ((~s & 0xFF) === m[6 + n] && m[2] === MR_INPUT && n >= 15) panelReport(m.slice(6, 6 + n));
  }
  function onMidi(e) {
    const d = e.data;
    if (!full && d.length >= 3 && ((d[0] & 0xF0) === 0x90 || (d[0] & 0xF0) === 0x80)) {   // F3 (53) is the first key
      const on = (d[0] & 0xF0) === 0x90 && d[2] > 0, note = d[1];
      if (on) noteKeys.set(note, note >= 53 && note <= 79 ? note - 53 : ((note - 53) % 12 + 12) % 12);
      if (noteKeys.has(note)) { hold(keyHeldBy, "fm1n" + note, on, noteKeys.get(note)); syncKeys(); }
      if (!on) noteKeys.delete(note);
      return;
    }
    for (const v of d) {
      if (v === 0xF0) { inSx = true; sx = []; }
      else if (!inSx || v >= 0xF8) continue;
      else if (v === 0xF7) { inSx = false; sysex(sx); }
      else if (v & 0x80) inSx = false;
      else sx.push(v);
    }
  }
  function find() {
    const live = (m) => [...m.values()].filter((p) => p.state !== "disconnected" && !/bluetooth/i.test(p.name || ""));
    const i = live(access.inputs).find((p) => FM1_NAMES.test(p.name || "")) || null;
    if (i === input && (i || !btn.dataset.asked)) return;
    btn.dataset.asked = "1";
    clearInterval(alive);
    if (input) input.onmidimessage = null;
    letAllGo();
    input = i; full = false; was = null;
    output = i && live(access.outputs).find((p) => p.name === i.name) || null;
    if (!input) { tell("No FM-1 found. Plug it in by USB: it is picked up by itself."); return; }
    input.onmidimessage = onMidi;
    tell(`${input.name}: its keys play here. Buttons and knobs need the development build on the FM-1.`);
    out(MR_REQ, 1);
    alive = setInterval(() => out(MR_REQ, 1), 2000);
  }
  btn.addEventListener("click", async () => {
    if (!navigator.requestMIDIAccess) { tell("This browser has no Web MIDI: use Chrome or Edge."); return; }
    try { access = access || await navigator.requestMIDIAccess({ sysex: true }); }
    catch { tell("MIDI wasn't allowed. Press Connect FM-1 again and allow it."); return; }
    access.onstatechange = find;
    find();
  });
  addEventListener("pagehide", () => out(MR_REQ, 0));
}

export function attach() {
  moveStore();
  tips();
  keyboard();
  realPanel();
}
