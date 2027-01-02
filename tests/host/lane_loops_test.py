#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Every mention of NLANE in app/ code, by file and function, against the list reviewed below: a lane may hold a track's
slice points (pattern.h LANE_CUTS) and not locks, so a new loop over the lanes has to be looked at with one in mind. It
must skip it, keep it or free it as its whole (never treat val[] as steps, or trk as an index), and a test must show it.
Then add it here. Comments and strings don't count.
   tests/host/lane_loops_test.py [ROOT]"""
import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
REVIEWED = {
    "app/cuts.c": {"engine_cuts_room": 1},                       # (a count)
    "app/lcard.c": {"app_card_used": 1},                              # (a track's locks of a sample knob: trk < NTRK and param
                                                                 # < NTP, never cuts (trk past NTRK, param LANE_CUT); lib.xy)
    "app/lmulti.c": {"ms_used_but": 1},                       # (a track's locks of its instrument knob: trk < NTRK and
                                                                 # param TP_E1, never cuts; multi.xy)
    "app/host.c": {"steps_print": 1, "app_host_cmd": 1,           # (upgrade9, before the clamp)
                   "song_cmd": 3,                                 # (rawlane's free place, lanefill)
                   "expect_more": 1},                             # (expect euc: lane_val of LANE_EUC on a track 1..10's
                                                                  # pattern, never a cut's; euclid.xy)
    "app/pages.c": {"mv_take": 1, "hits_gc": 1,
                    "grid_drum_locks": 1,                        # (the displayed drum track's lanes only; trackcuts.xy)
                    "eu_get": 1},                                 # (Euclid's lane by trk and LANE_EUC: never a cut's; euclid.xy)
    "app/project.c": {"patterns_clamp": 1, "project_load": 4},
    "app/render.c": {"render_midi": 1, "rm_eu": 4},               # (Euclid's lane by trk and LANE_EUC: never a cut's;
                                                                  # export_midi.xy)   # (the arp gate's, format 38: a track's locks, trk < NTRK; migrate37.xy)
    "app/seq/pattern.c": {
        "patterns_init": 1, "mod_lanes": 1, "mod_lane_find": 1, "lane_find": 1, "lane_alloc": 2, "lane_clear": 1,
        "lane_count": 1, "drum_len": 1, "step_has_lock": 1, "step_tune": 1, "step_tune_own": 1, "step_vel": 1, "step_hit": 1,
        "lane_pool_free": 1, "step_clear_locks": 1, "pattern_clear_locks": 1,
        "pat_page_new": 1,                                        # (a page taken back: its track 0..9's locks, never cuts)
        "mod_lane_pg": 2, "mod_lane_pgw": 1, "mod_lane_drop": 1},  # (a MOD lane's pages: its target's trk, never cuts')
    "app/seq/pattern.h": {"": 2},                                 # (its #define, patterns_t)
    "app/seq/seq.c": {
        "": 1,                                                    # (LANE_W)
        "lane_masks_make": 1, "lane_next": 2, "locks_tick": 1, "locks_release": 1, "mod_under": 1, "mod_read": 1,
        "mod_hands": 1, "kit_rec_fresh": 1, "seq_init": 1},
    "app/seq/seq.h": {"": 2},                                     # (the lanes' runtime; lanes_live, a bit a runtime: set only
                                                                  # with a value or a ramp, which cuts never get; seq_same)
    "app/ui.c": {
        "set_tp": 1,                                               # (Player locks on an instrument track; trackcuts.xy)
        "lanes_get": 1, "lanes_set": 1, "act_clear_notes": 1, "pat_copy_lanes": 2, "paste_steps": 2, "mv_put": 1, "step_add": 1, "step_locks_add": 1, "step_vals_off": 1,
        "step_player_off": 1,                                     # (a track 1..8's, TP_PLAYER and its settings: never a cut's)
        "act_clear_bar": 1, "act_double": 1,
        "act_del_bar": 2,
        "set_tp": 1,                                              # (a track's Player locks: param TP_PLAYER, never cuts;
                                                                  # randompoollocks.xy)
        "eu_rotate": 3},                                          # (Euclid's lane by trk and LANE_EUC: never a cut's;
                                                                  # euclidrot.xy; other entries: track 0..9's, never cuts)
}


def code_only(s):
    """comments, strings and characters as spaces, the lines kept"""
    pat = re.compile(r"/\*.*?\*/|//[^\n]*|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)
    return pat.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), s)


def uses(s):
    """function (\"\" outside any) -> how many times NLANE or a lane array's end is written in it"""
    out, fn, name = {}, "", ""
    for line in code_only(s).split("\n"):
        m = re.match(r"^(?!typedef|struct \w+ {|enum|extern)[A-Za-z_][\w \t*(),]*?\b(\w+)\(", line)
        if m and line[:1].strip():
            name = m.group(1)                                     # (a definition, or a prototype: its ; says)
            if "{" in line:
                fn = name
        if line.startswith("{"):
            fn = name
        for _ in re.findall(r"\bNLANE\b|sizeof\s*\(?\s*(?:\w+(?:\.|->))*lane\b", line):
            out[fn] = out.get(fn, 0) + 1
        if line.startswith("}") or (fn and line[:1].strip() and line.rstrip().endswith("}")):
            fn = ""
    return out


def main():
    bad, total = 0, 0
    files = [p for x in ("*.c", "*.h") for p in sorted((ROOT / "app").rglob(x))
             if not {"build", "web"} & set(p.relative_to(ROOT / "app").parts)]
    seen = {}
    for p in files:
        got = uses(p.read_text())
        if got:
            seen[str(p.relative_to(ROOT))] = got
    for f in sorted(set(seen) | set(REVIEWED)):
        got, want = seen.get(f, {}), REVIEWED.get(f, {})
        for fn in sorted(set(got) | set(want)):
            total += got.get(fn, 0)
            if got.get(fn, 0) != want.get(fn, 0):
                print(f"FAIL {f} {fn or '(outside functions)'}: NLANE {got.get(fn, 0)} times, reviewed {want.get(fn, 0)}"
                      " (see this file's top)")
                bad += 1
    print(f"{total} uses of NLANE in {len(seen)} files" + ("" if bad else ", all reviewed"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
