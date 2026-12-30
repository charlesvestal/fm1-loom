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
// Its buttons, keys, knobs and MASTER work this emulator. RemoteFM1 does it best (below). A firmware on fm1-base with screen mirroring (LOOM-8: a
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
// RemoteFM1 (github.com/Quixotic7/RemoteFM1, docs/PROTOCOL.md version 2): a firmware that makes the FM-1 a panel for a
// computer: its keys, buttons, knobs and MASTER come in as plain MIDI, this page's screen and lights go back to it. This is
// a small host of that protocol, written from its description. feed / start / stop below; io: { send(bytes), panel, state }
const RF = { HELLO: 0x01, SESSION: 0x10, LEDS: 0x11, TILES: 0x12, HELLO_R: 0x41, ACK: 0x46, FRAME_ACK: 0x52, PANEL_R: 0x53 };
const RF_KEYMAP = [                          // the matrix id at (row bit, column): 0..13 the buttons, 14 + k key k
  [], [5, 11, 4, 10, 3, 9, 2, 8, -1, -1, -1], [34, 35, 36, 37, 38, 40, 39, 13, 7, 6, 12],
  [23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33], [0, 1, 15, 14, 17, 16, 19, 18, 20, 21, 22]];
const RF_BTN = ["OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"];
const RF_ENC = ["SELECT", "ALGORITHM", "KNOB1", "KNOB2", "KNOB3", "KNOB4", "PRESETS"];
const RF_TILE = 16, RF_W = 240, RF_BODY = 1024, RF_FRAME = 20000;   // a frame's most bytes: the rest goes with the next
function rfPack(b) {                         // 7 in 8: a byte of the seven's top bits, then the seven
  const out = [];
  for (let i = 0; i < b.length; i += 7) {
    let msb = 0;
    const g = Math.min(7, b.length - i);
    for (let k = 0; k < g; k++) msb |= (b[i + k] >> 7) << k;
    out.push(msb);
    for (let k = 0; k < g; k++) out.push(b[i + k] & 0x7F);
  }
  return out;
}
function rfUnpack(p) {
  const out = [];
  for (let i = 0; i < p.length; i += 8)
    for (let k = 1; k < 8 && i + k < p.length; k++) out.push(p[i + k] | (p[i] >> (k - 1) & 1) << 7);
  return out;
}
const rfMsg = (cmd, body) => Uint8Array.from([0xF0, 0x7D, 0x52, 0x46, cmd, ...rfPack(body), 0xF7]);
/** a tile of the screen (px: 240 x 240 in the panel's byte order) as the shortest of FILL, PAL, RLE and RAW */
function rfTile(px, x, y) {
  const n = RF_TILE * RF_TILE, t = new Uint16Array(n), pal = [], idx = new Uint8Array(n);
  for (let r = 0; r < RF_TILE; r++) t.set(px.subarray((y + r) * RF_W + x, (y + r) * RF_W + x + RF_TILE), r * RF_TILE);
  const be = (c) => [c & 0xFF, c >> 8];      // (as it lies in memory: high byte of the colour first)
  for (let i = 0; i < n && pal.length <= 16; i++) {
    let k = pal.indexOf(t[i]);
    if (k < 0) { k = pal.length; pal.push(t[i]); }
    idx[i] = k;
  }
  const head = [x, y, RF_TILE, RF_TILE];
  if (pal.length === 1) return [...head, 1, ...be(pal[0])];
  const rle = [];
  for (let i = 0; i < n;) {
    let r = 1;
    while (i + r < n && t[i + r] === t[i] && r < 256) r++;
    rle.push(r - 1, ...be(t[i]));
    i += r;
  }
  if (pal.length <= 16) {
    const bpp = pal.length <= 2 ? 1 : pal.length <= 4 ? 2 : 4, per = 8 / bpp, out = [pal.length];
    for (const c of pal) out.push(...be(c));
    for (let i = 0; i < n; i += per) {
      let v = 0;
      for (let k = 0; k < per; k++) v = v << bpp | idx[i + k];
      out.push(v);
    }
    return out.length <= rle.length ? [...head, 2, ...out] : [...head, 3, ...rle];
  }
  if (rle.length < 2 * n) return [...head, 3, ...rle];
  const raw = [];
  for (const c of t) raw.push(...be(c));
  return [...head, 0, ...raw];
}
export function remoteSession(io, now = () => performance.now()) {
  const id = [...crypto.getRandomValues(new Uint8Array(4))].map((v) => v || 1);
  let st = "off", hostId = false, frameNo = 0, ready = false, flight = [], sentAt = 0, startAt = 0, panelAt = 0, ledsAt = 0;
  let want = null, shown = new Uint16Array(RF_W * RF_W), leds = null, ledsSent = "";
  const send = (cmd, body = []) => io.send(rfMsg(cmd, body));
  const set = (s) => { if (s !== st) { st = s; io.state(s); } };
  const session = (on) => send(RF.SESSION, [on, 0xB8, 0x0B, ...(hostId ? id : [])]);   // (it lets go after 3 s without us)
  function begin() {
    set("starting"); startAt = now(); ready = false; flight = []; shown.fill(0); ledsSent = "";
    session(1);
  }
  function endFrame(body, n) {
    sentAt = now(); flight.push(frameNo);
    send(RF.TILES, [frameNo & 0xFF, frameNo >> 8, 1, n, ...body]);
    frameNo = frameNo + 1 & 0xFFFF;
  }
  function pump() {
    if (st !== "on") return;
    if (flight.length && now() - sentAt > 1500) { begin(); return; }      // (an answer lost: from the start, a black screen)
    if (!ready || !want || flight.length >= 2) return;
    let body = [], n = 0, total = 0;
    for (let y = 0; y < RF_W && total < RF_FRAME; y += RF_TILE)
      for (let x = 0; x < RF_W && total < RF_FRAME; x += RF_TILE) {
        let same = true;
        for (let r = 0; r < RF_TILE && same; r++)
          for (let i = (y + r) * RF_W + x, e = i + RF_TILE; i < e; i++) if (want[i] !== shown[i]) { same = false; break; }
        if (same) continue;
        const t = rfTile(want, x, y);
        if (4 + body.length + t.length > RF_BODY) {
          send(RF.TILES, [frameNo & 0xFF, frameNo >> 8, 0, n, ...body]);
          body = []; n = 0;
        }
        body.push(...t); n++; total += t.length;
        for (let r = 0; r < RF_TILE; r++) { const i = (y + r) * RF_W + x; shown.set(want.subarray(i, i + RF_TILE), i); }
      }
    if (n) endFrame(body, n);
  }
  function lights(force) {
    if (st !== "on" || !leds) return;
    const key = leds.join();
    if (!force && key === ledsSent) return;
    ledsSent = key; ledsAt = now();
    const [lb, lk, db, dk] = leds, body = new Uint8Array(45);
    for (let r = 1; r < 5; r++)
      for (let c = 0; c < 11; c++) {
        const m = RF_KEYMAP[r][c];
        if (m < 0) continue;
        const bit = m < 14 ? BTN[RF_BTN[m]] : m - 14, on = m < 14 ? lb : lk, dim = m < 14 ? db : dk;
        if (m === 12 && lb >>> BTN.PLAY & 1 && !(lb >>> BTN.REC & 1)) body[44] = 1;   // (PLAY: green, red while recording)
        else if (on >>> bit & 1) body[c] |= 1 << r;
        else if (dim >>> bit & 1) body[22 + c] |= 1 << r;
      }
    send(RF.LEDS, body);
  }
  return {
    get state() { return st; },
    hello() { set("asking"); send(RF.HELLO, [...new TextEncoder().encode("LOOM-8 Drift")]); },
    again: begin,
    stop() { if (st === "on" || st === "starting") session(0); set("off"); },
    screen(px) { want = px; pump(); },
    leds(...v) { leds = v; lights(false); },
    tick() {
      if (st === "starting" && now() - startAt > 1000) begin();
      if (st !== "on") return;
      if (now() - panelAt > 2500) { begin(); return; }
      if (now() - ledsAt > 900) lights(true);
      pump();
    },
    /** a whole message from the FM-1; true when it was RemoteFM1's */
    feed(d) {
      if (d[0] === 0xF0) {
        if (d[1] !== 0x7D || d[2] !== 0x52 || d[3] !== 0x46) return false;
        const cmd = d[4], b = rfUnpack(d.slice(5, d.length - 1));
        if (cmd === RF.HELLO_R && st === "asking" && String.fromCharCode(...b.slice(0, 9)) === "RemoteFM1" && b[16] === 2) {
          hostId = b.length > 58 && !!(b[56] & 0x80);
          begin();
        } else if (cmd === RF.ACK && st === "starting") {
          panelAt = now(); set("on"); lights(true);
          endFrame([], 0);                   // an empty frame: its answer says the screen is black, as shown here
        } else if (cmd === RF.FRAME_ACK && st === "on") {
          const k = flight.indexOf(b[0] | b[1] << 8);
          if (k >= 0) flight.splice(0, k + 1);
          if (!ready) ready = true;
          else if (b[2] & 3) shown = shown.map((v) => v ^ 0xFFFF);   // (something was not drawn: all of it again)
          pump();
        } else if (cmd === RF.PANEL_R && (st === "on" || st === "starting")) {
          const u32 = (o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
          if (b.length >= 29 && (b[24] & 1) && u32(25) && u32(25) !== (id[0] | id[1] << 8 | id[2] << 16 | id[3] << 24) >>> 0) {
            if (st === "on") set("taken");
            return true;
          }
          if (st !== "on") return true;
          if (!(b[24] & 1)) { begin(); return true; }
          panelAt = now();
          io.panel({ keys: u32(0), buttons: b[4] | b[5] << 8, master: b[20] | b[21] << 8 });
        }
        return true;
      }
      if (st !== "on") return st === "asking" ? false : true;
      const type = d[0] & 0xF0, ch = d[0] & 15;
      if (ch === 15 && (type === 0x90 || type === 0x80)) io.key(d[1] - 53, type === 0x90 && d[2] > 0);
      else if (ch === 14 && (type === 0x90 || type === 0x80)) io.button(d[1], type === 0x90 && d[2] > 0);
      else if (ch === 14 && type === 0xB0 && d[1] >= 16 && d[1] < 23) io.turn(d[1] - 16, d[2] - 64);
      return true;                           // (MASTER: PANEL_R has it, twice a second, and the two CCs)
    },
  };
}

function realPanel(ctx) {
  const bar = document.createElement("div"), btn = document.createElement("button"), said = document.createElement("span");
  const pick = document.createElement("select"), box = document.querySelector(".devicebox"), more = document.createElement("small");
  if (!box || document.getElementById("fm1-connect")) return;
  bar.style.cssText = "display:flex;flex-wrap:wrap;gap:.5rem .9rem;align-items:center;margin:0 0 .8rem;padding:.7rem 1rem;border:2px solid #c98a00;border-radius:12px;font-weight:600";
  more.style.cssText = "flex-basis:100%;font-weight:400;overflow-wrap:anywhere";
  more.id = "fm1-more"; pick.id = "fm1-pick"; pick.hidden = true;
  pick.setAttribute("aria-label", "The FM-1's MIDI port");
  box.before(bar);
  btn.type = "button"; btn.id = "fm1-connect"; btn.textContent = "Connect FM-1";
  said.id = "fm1-said"; said.setAttribute("role", "status");
  bar.append(btn, said, pick, more);
  let access = null, links = [], was = null, chosen = "";
  const tell = (t) => { said.textContent = t; };
  const hold = (map, id, on, v) => { if (on) map.set(id, v); else map.delete(id); };
  function letAllGo() {
    for (const m of [btnHeldBy, keyHeldBy]) for (const id of [...m.keys()]) if (String(id).startsWith("fm1")) m.delete(id);
    syncButtons(); syncKeys();
  }
  function setMaster(v) {                    // 0..4096 (the pot's last bits jitter)
    if (was !== null && Math.abs(v - was) <= 24) return;
    was = v;
    turn(knobs.MASTER, (v - master) / 64);
  }
  /** what is plugged in and what it said: for whoever looks for the fault */
  function details() {
    if (!access) return;
    const names = (m) => [...m.values()].map((p) => `"${p.name}"${p.state === "disconnected" ? " (unplugged)" : ""}`).join(", ") || "none";
    const on = links.some((l) => l.full || l.rf.state === "on");
    bar.style.borderColor = on ? "#1a9a50" : "#c98a00";
    more.textContent = `MIDI in: ${names(access.inputs)}. MIDI out: ${names(access.outputs)}.` +
      links.map((l) => ` ${l.input.name}: ${l.output ? "asked " + l.tried + "x" : "no way to answer it"}, ${l.got} messages came, ${l.rf.state}${l.err ? ", " + l.err : ""}.`).join("");
  }
  const live = (m) => [...m.values()].filter((p) => p.state !== "disconnected" && !/bluetooth/i.test(p.name || ""));

  function open(input, output) {
    const L = { input, output, full: false, seq: 0, notes: new Map(), sx: [], inSx: false, tried: 0, got: 0, err: "" };
    const out = (b) => { try { if (output) output.send(b); } catch (e) { L.err = String(e && e.message || e); } };
    L.rf = remoteSession({
      send: out,
      state(s) {
        if (s === "on") { letAllGo(); was = null; tell("FM-1 connected (RemoteFM1): play everything on it, it shows this screen"); }
        else if (s === "starting") { letAllGo(); tell("RemoteFM1 found: starting…"); }
        else if (s === "taken") { letAllGo(); tell("Another program took the FM-1 over. Press Connect FM-1 to take it back."); }
      },
      key(k, on) { if (k >= 0 && k < 27) { hold(keyHeldBy, "fm1k" + k, on, k); syncKeys(); } },
      button(i, on) { if (i < 14) { hold(btnHeldBy, "fm1b" + i, on, BTN[RF_BTN[i]]); syncButtons(); } },
      turn(e, d) { if (d) turn(knobs[RF_ENC[e]], d); },
      panel(p) {                             // the whole panel, twice a second: what a lost message left is put right
        for (let k = 0; k < 27; k++) hold(keyHeldBy, "fm1k" + k, p.keys >>> k & 1, k);
        for (let i = 0; i < 14; i++) hold(btnHeldBy, "fm1b" + i, p.buttons >>> i & 1, BTN[RF_BTN[i]]);
        syncButtons(); syncKeys();
        setMaster(Math.round(p.master * 4096 / 1023));
      },
    });
    function panelReport(b) {                // fm1-base's mirror: buttons u16, keys u32, seven encoders int8, MASTER u16
      if (!L.full) {
        L.full = true; letAllGo(); was = null;
        out(frame(MR_REMOTE, [L.seq = L.seq + 1 & 127, 7, 1, 0, 0]));
        tell("FM-1 connected: all buttons, keys and knobs");
      }
      const bm = b[0] | b[1] << 8, km = (b[2] | b[3] << 8 | b[4] << 16 | b[5] << 24) >>> 0;
      for (let i = 0; i < 14; i++) hold(btnHeldBy, "fm1b" + i, bm >>> i & 1, i);
      for (let i = 0; i < 27; i++) hold(keyHeldBy, "fm1k" + i, km >>> i & 1, i);
      syncButtons(); syncKeys();
      FM1_ENCS.forEach((n, i) => { const d = b[6 + i] << 24 >> 24; if (d) turn(knobs[n], d); });
      setMaster(b[13] | b[14] << 8);
    }
    function whole(d) {                      // one whole message
      if (L.rf.feed(d)) return;
      const type = d[0] & 0xF0;
      if (d[0] === 0xF0) {
        const m = unpack7(d.slice(1, d.length - 1));
        if (m[0] !== 0 || m[1] !== 0x59) return;
        const n = m[3] | m[4] << 8 | m[5] << 16;
        if (m.length < n + 7) return;
        let s = 0;
        for (let i = 6; i < 6 + n; i++) s += m[i];
        if ((~s & 0xFF) === m[6 + n] && m[2] === MR_INPUT && n >= 15) panelReport(m.slice(6, 6 + n));
      } else if (!L.full && (type === 0x90 || type === 0x80)) {   // another firmware's notes: F3 (53) is the first key
        const on = type === 0x90 && d[2] > 0, note = d[1];
        if (on) L.notes.set(note, note >= 53 && note <= 79 ? note - 53 : ((note - 53) % 12 + 12) % 12);
        if (L.notes.has(note)) { hold(keyHeldBy, "fm1n" + note, on, L.notes.get(note)); syncKeys(); }
        if (!on) L.notes.delete(note);
      }
    }
    L.onMidi = (e) => {
      const d = e.data;
      if (!d || !d.length) return;
      if (d[0] < 0xF8) L.got++;
      if (d[0] !== 0xF0 && !L.inSx) { whole(d); return; }
      for (const v of d) {                   // (a SysEx may come in pieces)
        if (v >= 0xF8) continue;
        if (v === 0xF0) { L.inSx = true; L.sx = [v]; }
        else if (L.inSx) { L.sx.push(v); if (v & 0x80) { L.inSx = false; if (v === 0xF7) whole(L.sx); } }
      }
    };
    L.tick = () => {
      if (L.rf.state === "off" || L.rf.state === "asking") {
        if (!L.full && (L.tried < 6 || ++L.wait % 6 === 0)) { L.tried++; L.rf.hello(); }   // RemoteFM1? it answers at once
        if (L.tried >= 3) out(frame(MR_REQ, [1]));                 // else fm1-base's mirror, asked and kept on
        if (L.tried === 5 && !L.full) tell(`"${input.name}" is there, but RemoteFM1 doesn't answer. Is it running on the FM-1, and is every other RemoteFM1 page or app closed?`);
      } else L.rf.tick();
      details();
    };
    L.close = () => { clearInterval(L.timer); L.rf.stop(); if (L.full) out(frame(MR_REQ, [0])); input.onmidimessage = null; };
    input.onmidimessage = L.onMidi;
    L.wait = 0;
    L.tick();
    L.timer = setInterval(L.tick, 500);
    return L;
  }
  function outputOf(i, outs) {               // an input's output: its name, its name but for a number or In / Out, the only one
    const bare = (n) => String(n || "").toLowerCase().replace(/\b(in|out|input|output|midi|port)\b|[\s\d]+$/g, "").trim();
    return outs.find((o) => o.name === i.name) || outs.find((o) => bare(o.name) === bare(i.name)) ||
      outs.find((o) => FM1_NAMES.test(o.name || "")) || (outs.length === 1 ? outs[0] : null);
  }
  function find() {
    const all = live(access.inputs), outs = live(access.outputs);
    let ins = chosen ? all.filter((p) => p.id === chosen) : all.filter((p) => FM1_NAMES.test(p.name || ""));
    if (!ins.length && all.length === 1) ins = all;          // (macOS may show the FM-1 under a name it had once)
    const gone = links.filter((l) => !ins.includes(l.input));
    for (const l of gone) l.close();
    links = links.filter((l) => !gone.includes(l));
    if (gone.length) letAllGo();
    for (const i of ins) if (!links.some((l) => l.input === i)) links.push(open(i, outputOf(i, outs)));
    pick.replaceChildren(new Option("find it by itself", ""), ...all.map((p) => new Option(p.name, p.id)));
    pick.value = all.some((p) => p.id === chosen) ? chosen : "";
    pick.hidden = !all.length;
    if (!links.length)
      tell(all.length ? "Which of these is the FM-1? Choose it:" : "The browser sees no MIDI device. Is the cable a data cable, and the FM-1 switched on?");
    details();
  }
  pick.addEventListener("change", () => { chosen = pick.value; tell("Asking…"); find(); });
  async function connect() {
    if (!navigator.requestMIDIAccess) { tell("This browser has no Web MIDI: open this page in Chrome or Edge."); return; }
    if (!access) tell("The browser asks whether this page may use MIDI: press Allow (top left).");
    try { access = access || await navigator.requestMIDIAccess({ sysex: true }); }
    catch (e) { tell("The browser refused MIDI. Allow it in the page's settings (left of the address), then reload."); more.textContent = String(e && (e.name + ": " + e.message) || e); return; }
    access.onstatechange = find;
    const taken = links.filter((l) => l.rf.state === "taken");
    for (const l of taken) l.rf.again();
    if (!taken.length) { for (const l of links) if (l.rf.state !== "on") { l.close(); } links = links.filter((l) => l.rf.state === "on"); }
    find();
  }
  btn.addEventListener("click", connect);
  ctx.node.port.addEventListener("message", (e) => {   // the emulator's screen and lights, on to the FM-1
    const m = e.data;
    if (m && m.type === "app" && m.trap) { ctx.status("The emulator stopped (" + m.trap + "). Reload the page."); $("start").hidden = false; }
    if (!m || m.type !== "frame") return;
    for (const l of links) { l.rf.leds(m.buttons, m.keys, m.dimButtons, m.dimKeys); if (m.fb) l.rf.screen(m.fb); }
  });
  addEventListener("pagehide", () => { for (const l of links) l.close(); });
  connect();                                 // (at once: the click on Switch on is the page's leave to ask)
}

export function attach(ctx) {
  moveStore();
  tips();
  keyboard();
  realPanel(ctx);
}
