#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's help cards (a button held alone for a second says what it does on this page):
the human-readable entries live here, packed by byte-pair encoding (BPE) into build/gen/cards.h
which app/pages.c includes and unpacks on demand via card_unpack() (zero static RAM).
  tools/gen_cards.py OUT.h          (run by the build: app/fm1.toml gen)"""
import collections
import sys
import os
from pathlib import Path

# (btn macro, pages mask expression, title, line 1, line 2 or None)
CARDS = [
    ("B_SEQ", "PG(P_MOD)", "MOD lanes",
     "Each lane moves a knob over the pattern's steps. Tap a step for",
     "a value, or hold it and turn KNOB 4. SEL adds lanes, ALGO switches."),
    ("B_SEQ", "PG(P_EUC)", "Euclid",
     "Spreads pulses evenly across your pattern.",
     "PULSES adds hits. OFFSET moves them."),
    ("B_SEQ", "PG_ANY", "Steps",
     "The white keys are the bar's 16 steps. Hold SEQ and play notes,",
     "then press steps to write them. Hold several to edit them all."),
    ("B_EDIT", "PG_STEPS", "Lock",
     "Hold a step and press EDIT, ENV, FX or LFO to edit that step.",
     "Turn a knob to set it. Hold SEL and turn to clear."),
    ("B_EDIT", "PG_SLICES", "Slices",
     "Press a key or turn PRESETS to choose a slice.",
     "Hold its key and press OCT+ to split it, OCT- to merge it back."),
    ("B_EDIT", "PG_ANY", "Engine",
     "Press PRESET for the next sound.",
     "Hold EDIT to play the keys. Turn ALGORITHM to change the engine."),
    ("B_ENV", "PG(P_MENV1) | PG(P_MENV2)", "Mod env",
     "Moves one setting of the sound from the start of each note.",
     "Press SEL to set the target, sustain and loop."),
    ("B_ENV", "PG_ANY", "Envelopes",
     "Shapes each note: amp, filter and two mod envelopes.",
     "PRESET changes the filter type. On a kit, each sound has its own."),
    ("B_FX", "PG_ANY", "Effects",
     "Two inserts, the sends and the throws. Keys play throws.",
     "Press PRESET for the next effect, SEL to list them all."),
    ("B_LFO", "PG_ANY", "LFO",
     "Turn KNOB 1 for the type and the others to shape it.",
     "Turn SELECT for two more knobs."),
    ("B_ARP", "PG_ANY", "Players",
     "Plays the notes you hold as an arp, a strum, held or at random.",
     "Random: tap steps on or off. Hold one and press SEQ for the pool."),
    ("B_ARP", "PG_STEPS", "Tricks",
     "Hold a step and press ARP. Turn KNOB 1 and 3 to choose tricks,",
     "KNOB 2 and 4 to set them. Let go of the step when done."),
    ("B_GLO", "PG(P_MFILT)", "Master filter",
     "KNOB 1 for drums, KNOB 2 for melodic, KNOB 3 for the mix.",
     "Left is low-pass, right high-pass. KNOB 4 sets resonance."),
    ("B_GLO", "~PG(P_MIX)", "Mutes",
     "Hold GLO: tap black keys to mute tracks, hold one to solo it.",
     "Hold a kit's and press white keys to mute its sounds."),
    ("B_GLO", "PG_ANY", "Mix",
     "Black keys mute. Hold SEL for wet only. Hold a key to solo.",
     "Hold a kit's key; white keys mute its sounds. SEL for projects."),
    ("B_HOME", "PG_ANY", "Arrange",
     "Press white keys for scenes and black keys to mute tracks.",
     "Hold HOME and press REC to undo or PLAY to redo."),
    ("B_SEL", "PG(P_CHARACTER) | PG(P_INSERT) | PG(P_FX1) | PG(P_FX2) | PG(P_MASTER2)", "Effects",
     "Effects first, then extra settings. Press SEL to use one.",
     "Dimmed ones don't fit in memory."),
    ("B_SEL", "PG_ANY", "Lists",
     "Actions come first, then knobs. Press SEL to run an action.",
     "Turn SELECT to move and ALGORITHM to change a value."),
    ("B_SAVE", "PG_STEPS", "Save",
     "Tap to save. Hold a step and press SEL to clear its locks.",
     "Hold SAVE and press white key 1 to 3 to save to that project."),
    ("B_SAVE", "PG_SOUND", "Save",
     "Tap to save the project.",
     "Hold SAVE and press a white key to save the sound as a preset."),
    ("B_SAVE", "PG_ANY", "Save",
     "Tap to save now. LOOM-8 also saves when stopped and quiet.",
     "Hold SAVE and press white key 1 to 3 to save to that project."),
    ("B_REC", "PG_ANY", "Recording",
     "While playing, tap REC to record. Tap again to stop.",
     "Stopped: tap REC to write steps, or hold it to set up recording."),
    ("B_PLAY", "PG(P_SONG)", "Play",
     "Press to play the song from the chosen slot. Press again to stop.",
     "Hold SEQ and press PLAY to loop the change into the slot."),
    ("B_PLAY", "PG_ANY", "Play",
     "Press to start or stop. Press twice quickly to play from the top.",
     "Hold HOME and press PLAY to redo."),
    ("B_OCTDN", "PG_STEPS", "Bar",
     "Goes to the previous bar. Hold a step and tap to move it back.",
     "In step record, press to go back."),
    ("B_OCTUP", "PG_STEPS", "Bar",
     "Goes to the next bar. Hold a step and tap to move it on.",
     "In step record, press to go forward."),
    ("B_OCTDN", "PG_SLICES", "Octave",
     "Press to move the keys down an octave.",
     "Hold a slice's key and press to merge it back."),
    ("B_OCTUP", "PG_SLICES", "Octave",
     "Press to move the keys up an octave.",
     "Hold a slice's key and press to split it."),
    ("B_OCTDN", "PG_ANY", "Octave",
     "Press to move the keys down an octave.",
     None),
    ("B_OCTUP", "PG_ANY", "Octave",
     "Press to move the keys up an octave.",
     None),
]


def pack_bpe(chunks):
    """Greedy BPE over ASCII byte chunks (tokens 128..255), never crossing NUL so each card unpacks independently."""
    buf = []
    for ch in chunks:
        assert all(0 <= b < 128 for b in ch), "help card text must be 7-bit ASCII"
        buf.extend(ch)
    pairs = []
    for tok in range(128, 256):
        counts = collections.Counter(zip(buf, buf[1:]))
        best_p, best_n = None, 0
        for p, n in counts.items():
            if p[0] != 0 and p[1] != 0 and n > best_n:
                best_p, best_n = p, n
        if not best_p or best_n <= 3:
            break
        pairs.append(best_p)
        nb, i = [], 0
        while i < len(buf):
            if i + 1 < len(buf) and buf[i] == best_p[0] and buf[i + 1] == best_p[1]:
                nb.append(tok)
                i += 2
            else:
                nb.append(buf[i])
                i += 1
        buf = nb

    # Verify exact round-trip and compute max recursion depth for the C iterative stack
    depth = [0] * 128
    for a, b in pairs:
        depth.append(1 + max(depth[a], depth[b]))

    def decode_one(pos):
        out = bytearray()
        st = []
        nuls = 0
        while nuls < 3:
            b = buf[pos]
            pos += 1
            st.append(b)
            while st:
                t = st.pop()
                if t >= 128:
                    a, c = pairs[t - 128]
                    st.append(c)
                    st.append(a)
                else:
                    out.append(t)
                    if t == 0:
                        nuls += 1
        return bytes(out), pos

    offs = []
    pos = 0
    for ch in chunks:
        offs.append(pos)
        dec, pos = decode_one(pos)
        assert dec == ch, f"BPE round-trip mismatch: {dec!r} != {ch!r}"
    assert pos == len(buf)
    max_depth = max(depth) if depth else 0
    max_raw = max(len(ch) for ch in chunks)
    return pairs, buf, offs, max_depth, max_raw


IN_REGION = os.environ.get("LOOM_CARD") != "1"   # the standard build: the text in the resource region (gen_res.py
                                                   # CRD1, 1.4 KB; 2026-12-15, its image full), the tables in the image


def packed():
    chunks = [
        (title + "\0" + l1 + "\0" + (l2 or "") + "\0").encode("ascii")
        for _, _, title, l1, l2 in CARDS
    ]
    return pack_bpe(chunks)


def in_region():
    """the packed text (tools/gen_res.py, section CRD1)"""
    return bytes(packed()[1])


def header():
    pairs, data, offs, max_depth, max_raw = packed()
    lines = [
        "/* SPDX-License-Identifier: MPL-2.0 */",
        "/* generated by tools/gen_cards.py: BPE-packed help cards (app/pages.c card_unpack) */",
        f"#define CARD_BUF_MAX {max_raw + 1}",
        f"#define CARD_STK_MAX {max_depth + 4}",
        f"static const uint8_t CARD_PAIR[{len(pairs)}][2] = {{",
    ]
    for i in range(0, len(pairs), 8):
        row = ", ".join(f"{{{a}, {b}}}" for a, b in pairs[i:i + 8])
        lines.append(f"    {row},")
    lines += [
        "};",
    ]
    if IN_REGION:
        lines.append(f"#define CARD_TEXT_LEN {len(data)}u      /* (the text: the resource region, CRD1) */")
    else:
        lines.append(f"static const uint8_t CARD_TEXT[{len(data)}] = {{")
        for i in range(0, len(data), 24):
            lines.append("    " + ", ".join(str(b) for b in data[i:i + 24]) + ",")
        lines.append("};")
    lines += [
        "static const struct { uint64_t pages; uint16_t off; uint8_t btn; } CARD[] = {",
    ]
    for (btn, pages, title, _, _), off in zip(CARDS, offs):
        lines.append(f"    {{{pages}, {off}u, {btn}}}, /* {title} */")
    lines.append("};")
    return "\n".join(lines) + "\n"


def main(out):
    p = Path(out)
    text = header()
    if not p.exists() or p.read_text() != text:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)


if __name__ == "__main__":
    main(sys.argv[1])
