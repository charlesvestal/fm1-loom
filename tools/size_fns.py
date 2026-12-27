#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build the unity build's main-loop code for size (fm1-base's tools/build.py runs it: app/fm1.toml ir_pass): the
functions defined in SIZE_FILES (the UI, the pages, the drawing, the stores, the update, the backup, the screen
reader) get LLVM's `minsize` (about -Oz) while the rest of fm1-base's device/unity.c (the audio and timer
interrupts, the engine glue, USB, MIDI, libc) keeps -Os. The idea is Melodee's (github.com/keremimo/melodee,
tools/size_fns.py): the JieLi clang has no `#pragma clang attribute`, so the build compiles unity.c to LLVM IR
without the optimiser, this script adds `minsize` to those definitions, and the IR is then compiled at -Os
(without the edit the round trip is byte-identical to compiling unity.c directly).

Safety net: nothing an interrupt can reach is marked. The roots are the C bodies of the ISRs
(hal/fm1_isr.S: *_irq), the crash handlers and the second core's code; from them every function and
global they name is followed (a function pointer in a table counts as a call), and whatever is reached
keeps -Os, whichever file it is in. Functions placed in a section (.ram_text, .c1_text) are left alone.
SIZE_FILES are relative to the repository (the app's, and fm1-base's in base/).

Non-ISR main-loop functions in unity.o (UI, pages, stores, non-ISR BLE/FatFS/SD) and COLD functions in o2/*.o may have
LLVM's machine outliner share their repeated runs of instructions (build.sh's FM1B_OPEN_CFLAGS); every ISR-reachable or
section-placed function in unity.o and every non-COLD (hot -O2 DSP / RAM) function in o2/*.o is marked `nooutline`:
an outlined run costs a call each time (and RAM code must never call into XIP flash).

The DSP units (build.py O2_UNITS, built at -O2) name theirs in COLD: what runs once a note, a hit, a step
or a setting change (and the UI's text), never once a sample or a block. The same IR round trip.

Code built for size computes the same samples: the FPU is single precision only and no fused multiply-add
or reassociation is allowed at any level (-ffp-contract=off); only its speed differs.

The effects' and the master's per-sample code (RAM_DSP, of dsp/fx.c) runs from RAM: in section .c1_text.dsp, which
fm1-base's app.ld keeps in .ram_text's RAM (RAMTEXT, 24 KB; .c1_text*: the second core's RAM code, copied at boot,
inside the PC guard's window, and left out of the check that RAM code calls nothing in the flash: it runs only from the
audio interrupt and the second core's job, never while the flash is off). Out of the XIP cache's way, it leaves the
cache to the synth, the drums and the sequencer (on the FM-1, 2026-10-18: the master as fast either way, the rest
~10 % faster). A direct call does not reach from the XIP window to that RAM (R_PI32V2_LONG_JUMP_23M2: 4 MB) or back,
so the set is closed (RAM_INLINE: what both sides call is inlined into each) and engine.c calls in through a pointer
(DSP_FAR); the linker refuses any call that was missed.

    size_fns.py IN.ll OUT.ll [UNIT]        (XY_SIZE=0: copy unchanged; UNIT: an o2 unit, relative to app/)"""
import os
import re
import sys
from pathlib import Path

import ram_far

SRC = Path(__file__).resolve().parents[1]
SIZE_FILES = ["app/ui.c", "app/pages.c", "app/project.c", "app/lz.c", "app/samples.c", "app/gfx_loom.c", "app/app.c",
              "app/plat_loom.c", "base/device/panel.c", "base/device/main_fm1.c", "base/device/gfx.c",
              "base/device/storage.c", "base/bsp/chip/ota.c", "base/device/announce.c", "base/device/backup.c",
              "app/engine.c", "app/cuts.c", "base/lib/cards/card.c", "base/lib/cards/cstore.c",
              "base/lib/cards/clib.c", "app/lcard.c"]   # (engine.c 2026-11-27: its main-loop side; the render and what the audio reaches stay)
# (voice_chunk and voice_subblock left it 2026-11-14: a voice's set-up every 64 / 16 samples, 16 % and 7 % of its time
# on the FM-1; at -O2 the voices -4 % (pop's both cores 47.1 -> 45.3 %), 2.35 KB of flash)
# (seq.c's and pattern.c's per-step and per-note code joined 2026-11-14: the six demo songs on the FM-1 the same within
# noise, mean and slowest block, the sequencer's share of the slowest block too; 3.3 KB of flash)
# (drumline.c's control joined 2026-11-26: a voice's gains once a 64-sample chunk, as eng_prep)
COLD = {
    "dsp/drumline.c": ["start", "control", "knob", "drumline_filter", "drumline_hit", "reso_set", "drumline_init",
                       # (2026-11-26: the x models' and sophie's set-up at a hit, a choke: once a hit)
                       "x_start", "sophie_start", "drumline_choke",
                       "drumline_release", "drumline_sounding", "drumline_voices", "drumline_cs", "drumline_amute"],
    "dsp/fx.c": ["fx_derive", "eq_coefs", "fx_filter", "master_set", "master_init", "comp_coefs",
                 "fx_set", "fx_init", "fx_delay_halves", "slot_set", "master_room", "biq_shelf",
                 "fx_clear", "master_clear", "coef_ms", "master_pump_ms", "fx_pick_slot",
                 "master_memory", "fx_lags", "master_filter_hz", "master_filter_db",
                 "biq_peak", "fx_need",   # (2026-12-13: an EQ band's numbers, as a knob moves; the memory an effect needs, once a block)
                 "mf_plan", "mf_coefs", "master_filters_block",
                 "master_need", "master_key", "fx_tempo", "fx_room", "fx_memory", "fx_regrow",
                 "master_regrow", "master_max", "master_tempo", "fx_effect", "master_group_on",
                 "master_effect", "master_pump_db", "fx_awake", "master_gr_db"],
    "dsp/sample.c": ["smp_user_scan", "fact_init", "smp_bank_crc", "smp_name",
                     "smp_entry", "smp_user_bytes", "smp_user_attach", "cuts_ok",
                     "cuts_edit", "smp_from", "cuts_valid", "smp_get", "smp_cut_at",
                     "smp_check", "smp_wt", "smp_reg_of", "smp_crc32",
                     "smp_dup", "smp_user_count", "smp_wt_count", "smp_factory", "smp_user_slots"],   # (the samples page's, the boot's)
    "dsp/digisophie.c": ["ds_voice_init"],
    "../base/lib/cards/cstream.c": ["cs_stop", "cs_start", "cs_loop_exit", "cs_head_win"],
    "../base/lib/cards/dd4enc.c": ["cs_dd_put"],   # (offline SD card WAV->DD4 packing on main loop; never audio render)
    "dsp/d909.c": ["d909_start", "d9_biquad_set", "d9_shape_prep", "d9_env_exp", "d909_res_ok",
                   "d9s_find", "d9_len", "d9_exp_small"],
    "dsp/bass303.c": ["bass303_init", "rat_coeffs", "bq_low_shelf", "bq_lowpass", "bass303_set", "env_tables",
                      "bass303_note_on", "bass303_cutoff_hz", "fixed_init",
                      "c_powf", "calc_envmod", "square_set", "clear_audio_state",
                      "bass303_get", "bass303_set_lite", "bass303_note_off", "bass303_pitch",
                      "bass303_max", "bass303_all_off"],
    "dsp/bench.c": [],
    "dsp/synth.c": ["tp_text_i", "tp_text_par", "tp_info_par", "tp_text", "slot_picture", "slot_info", "tp_slot_of",
                    "synth_note_off", "synth_duck_trigger", "synth_all_off",
                    "sound_default", "synth_init", "eknob_init", "synth_prepare",
                    "hz_text", "ms_text", "organ_bars", "synth_cut",
                    # (2026-11-23: the engines' set-up, when a knob or the pitch moves, a chunk's at most; the
                    # character's coefficients, the buses' and inserts' per block)
                    "eng_prep", "wt_prep", "rayon_prep", "organ_prep", "knit_prep", "tl_prep", "lc_prep", "tt_prep",
                    "smp_prep", "slc_prep", "cn_prep", "vo_prep", "eng_init", "knit_init",
                    "bus_prepare", "ins_alloc", "synth_slots_mark", "synth_slot_wait",
                    # (the pages' pictures, the presets' loading; tp_info: a knob's range, from synth_prepare a track's
                    # LFO's destination once a block)
                    "wt_value", "tartan_voices", "tp_info", "preset_sound", "preset_first", "preset_eng",
                    "preset_role", "huf_get",
                    # (the engine's questions once a block: a kit's slots, a split's readiness; the pages' slice, grains)
                    "synth_kit_slots", "synth_split_ready", "synth_slice_now", "synth_slice_at", "slc_newest",
                    "synth_tulle_grains",
                    # (2026-11-27: the mod envelopes' set-up, once a block a track, and their targets' questions)
                    "me_prepare", "me_coef", "menv_target_ok", "menv_target_par", "menv_targets", "menv_def",
                    "menv_defaults",
                    # (once a block: MOD VIEW's values, the shared LFO's chunks; tartan's intervals, once a note)
                    "mod_publish", "glfo_prepare", "tt_iv",
                    # (once a note/steal/block/knob lookup: never per-sample; synth_note_on keeps its -O2 .ram clone)
                    "voice_steal", "voice_start", "dknob_of", "synth_bus_reset", "slc_find",
                    # (voice_chunk rare/change-only helpers: pitch/prep refresh on moved!=0, env exp on knob move)
                    "voice_pitch", "env_seconds", "env_coef",
                    # (UI/control-plane and once-per-block queries never called per-sample)
                    "lfo_target_at", "lparam_mod", "lfo_ext", "lparam_midi",
                    "synth_voices_used", "synth_idle", "synth_choke_all", "synth_slot_nb",
                    "dfe_defaults", "tp_auto_hi", "wt_missing", "synth_sound_new", "preset_nm",
                    "synth_load_hint", "synth_bus_joins", "synth_bus_join", "synth_order",
                    "synth_voice_cost", "synth_conductor", "synth_midi_lfo", "synth_lock",
                    "synth_lock_value", "synth_duck_now", "synth_tap_trk", "synth_tempo",
                    "synth_share", "synth_kit_scratch", "synth_acid_lite", "synth_perf",
                    "synth_split", "synth_voice_trk", "synth_limit", "synth_glfo_restart",
                    "synth_glfo_now", "synth_drum_tracks", "synth_trk_held", "synth_bend",
                    "synth_sounding"],
    # (the effects' coefficients, when a knob moves; the pages' pictures and texts)
    "dsp/efx.c": ["efx_gate_levels", "lu_moving", "efx_char_coefs", "efx_char_picture", "efx_char_hz", "efx_knob_name", "efx_list_name", "ch_lp_hz",
                  "ch_pivot_hz", "ch_alpha", "ch_tape_hz", "ch_smp_hz", "ch_smp_rate", "efx_send_nums", "efx_nums",
                  "efx_delay_secs", "fx_delay_fb", "efx_knob_word", "efx_rv_ring", "efx_lfo_hz", "efx_op_coef",
                  # (2026-11-26: a slot's block, its decisions: what moves, the coefficients when they change; the
                  # effects' loops are their own functions)
                  "slot_moving", "efx_slot_run", "rb_gate",
                  # (and the memory's and the lines' bookkeeping, a block's or a change's at most)
                  "rv_reset", "efx_rumble_secs", "efx_meets", "efx_send_reset", "efx_delay_width", "efx_mark", "efx_need",
                  "spu_top", "spu_derive", "efx_send_awake", "efx_big_awake",
                  "efx_ring_norm", "efx_slot_want", "efx_delay_blocks", "efx_ring_from",
                  "efx_fit", "efx_ring_glide", "efx_clear_step", "efx_delay_len", "dl_reset"],
    "seq/pattern.c": ["pattern_init", "patterns_init", "lane_alloc", "lane_clear", "lane_count", "lane_pool_set",
                      "lane_pool_free", "step_clear_locks", "pattern_clear_locks", "step_set_notes",
                      "step_toggle_note", "kit_set", "kit_toggle", "kit_add", "pattern_woven", "weave_step",
                      "notes_cross", "step_hit",
                      "step_has_lock", "step_vel", "lane_val", "drum_len", "kit_first", "lane_pool_get", "lane_find",
                      "modpats_init", "mod_lanes", "mod_lane_find", "mod_lane_add",
                      # (2026-12-04: the step pages: taken, freed, copied, counted; a write, never a read)
                      "pat_stw", "pat_page_new", "pat_free", "pat_copy", "pat_pages_free", "pages_used",
                      "mod_lane_drop", "mod_lane_retarget",
                      "meter_fit", "pat_hold", "lens_get", "mod_lane_pg", "mod_lane_pgw",
                      "step_tune", "cond_ab", "step_tune_own", "step_empty"],   # (the pages', a pool's)   # (the UI's edits, a recording's lanes, a step's weave)
    "seq/seq.c": ["fire_notes", "key_in", "seq_init", "bar_end", "do_start", "emit_drum", "rec_key_off",
                  "rec_key_on", "restart", "track_reset", "seq_rec_pos", "deg_to_note", "seq_cue_pattern",
                  "arp_stop", "keys_all_off", "seq_bar_go", "scene_read", "jump_set", "arp_fire", "kit_group",
                  "apply_locks", "kit_emit", "step_note", "brain_note", "next_pos", "roll_fire", "step_roll_fire",
                  "kit_lanes", "chord_at", "groove_vel", "fill_hit", "rand_wrap", "midi_on", "fill_collect",
                  "brain_chord_of_root", "fire_off", "add_off", "sounding_off", "grid_index", "loop_release",
                  "brain_set_near_notes", "lane_masks_make", "kit_rec_fresh", "tracks_go", "brain_shift", "arp_off",
                  "bar_len_update",
                  # (the LEDs', the pages', PLAY's, the recording's)
                  "punch_of_key", "seq_brain_root", "seq_start_at", "seq_cue_left", "seq_rec",
                  # (2026-11-26: a step's, a sixteenth's, a ratchet's, a stop's, an external clock's tick: inlined into
                  # seq_advance they were its 13 KB)
                  "fire_step", "six_tick", "fire_sub", "step_arp_end", "stop_now", "ext_ticks",
                  # (and seq_advance's bookkeeping once a block, most of it a look and out: the keys' queue, the
                  # throws, the players' and FOLLOW's settings, a track's grid, its bend, the locks' ramps)
                  "keys_play", "punch_update", "players_follow_par", "brain_follow_par", "resync", "bend_tick",
                  "locks_tick",
                  # (2026-11-26: the MOD track's, a sixteenth's at most: its steps, a scene's lanes, a knob let go)
                  "mod_tick", "mod_step", "mod_read", "mod_let_go", "mod_hands", "mod_now", "mod_under", "mod_active",
                  "seq_mod_hand",
                  # (2026-11-27, flash for the mod envelopes: a step's, a note's, a key's, a stop's, as the rest)
                  "rand_notes", "rand_pool", "step_strum", "strum_learn", "maestro_play", "brain_key_in",
                  "rec_count_in", "do_stop", "ext_tempo", "fill_slices", "mod_plan", "resolve_set", "tonal",
                  "kit_step", "weave_at", "step_off",
                  # (2026-12-13: a key's in a chord, a clock tick's; and for their room a take's first key's, a start's,
                  # an aux track's step's, a step recorded, a note snapped to the chord)
                  "arp_again", "seq_ext_from", "rec_step1", "rec_go", "origins_zero", "kit_rt_clear", "fire_aux", "midi_flush",
                  "chord_snap", "skip_add", "seq_step_add_notes", "seq_step_rec",
                  # (and what runs a few times a block, never a sample)
                  "seq_until_event", "seq_punch_mask", "seq_advance",
                  # (2026-12-13: a drum's own length: a step's)
                  "drum_at", "grid_go", "lock_step",
                  "fire_fills", "weave_tick", "riser_plan", "pedal_set", "cond_plays",
                  "cl_plan", "seq_keys_live", "arp_line", "note_to_deg",
                  "seq_ext_clock", "seq_rec_knob", "seq_song_six", "scale_step",
                  "seq_step_q8", "seq_cue_scene", "seq_mod_value", "seq_punch_key",
                  "seq_ext_start", "seq_loop_change", "seq_midi_notes_off", "seq_start",
                  "seq_bar_six", "seq_continue", "seq_key", "seq_key_midi", "seq_pedal",
                  "seq_key_all_off", "seq_keys_let_go", "seq_brain_key", "seq_song_position",
                  "seq_tempo", "seq_stop", "seq_is_perc", "seq_set_scene", "scale_snap",
                  "punch_key_of", "seq_bar_step", "punch_group_of", "seq_maestro_record"],
}
# Optional build-variant (e.g. FM1B_SD card-only) non-per-sample functions marked cold when present
COLD_OPT = {
    "dsp/synth.c": ["ms_prep", "cs_rings", "cs_ring_steal", "cs_start_from", "synth_cs_rings", "synth_slots_ring",
                    "synth_cs_kit", "synth_trk_mask", "synth_cs_lend", "synth_card_load",
                    "synth_cs_unlend", "synth_cs_mark", "synth_cs_rings_new", "synth_trk_notes"],
    "dsp/sample.c": ["smp_card_put", "smp_crc32_more", "smp_user_drop", "smp_card_mips_of", "smp_card_cuts"],
}
# Cold functions that stay functions of their own, the unity build's and (the second list) the sequencer's. The compiler
# would copy each into its callers (most have one only), which makes them larger together: a large function runs out of
# registers and near addresses. Found by trying, each on top of the ones before; the code does the same either way.
NOINLINE = """
    act_keep_weave act_paste_key app_card_cuts arp_steps_set arp_style_pos ba_poll ba_sig_in bavr_in bl_record
    ble_ad_parse ble_init ble_midi_drain ble_scan_add bsd_answer bsd_head bt_audio_set bt_state_word bti_poll
    btp_iocap_spec bu_next bu_obj bu_wr32 button_up card_paint cc_on cc_track cdd_sector_block cdd_unit cf_sread
    cfw_frame cl_at cl_plan clamp_note clampi comp_val_text crash_keep csc_fair cse_tick cut_put dm_knobs draw_glfo
    draw_mix draw_song draw_weave_play draw_weave_steps drum_fade fm1_ble_vco_scan fm1_cache_ram_init fm1_cache_test
    fm1_power_stock fm1_rfc_us_since fm1_time_init fx_ef fx_mode gen_numname hash_u hdr_meter is_fx jump_turn
    key_queue kit_note0 kit_step knob_clear knob_large lane_glide lane_is_cuts lane_is_hit lanes_set lc_quick
    lcd_init leds list_bt_dev list_home list_open list_paint list_sound llc_cind lock_knob mapp_boot md_len
    merge_pass midi_flush mod_curve_at mod_retarget_step mod_step_tap ms_choose ms_pick ms_tick old_slot_lane
    ota_boot_valid ota_stage ota_wr32 own_bta_poll panel_setup patterns_clamp pic_drumline pic_tartan pick_amount
    pot_exp preset_name preset_named put_c radio_boot_note rc_coeff rec_count_in res_rx rs_boot rv_defaults
    safe_main sampler_open sampler_take scale_mask scene_hold sd_app_got segs_w settings_valid slv_make
    smp_cache_reset smp_reg_off song_ends sp_clear st_pct step_length_to step_strum steps_page sz_header sz_opcode
    tk_settle tp_len uh_frames uh_parse_midi uh_parse_msc usb_cmd usb_host_message x_start
""".split()

# Per-chunk functions compiled at -Os (optsize + nooutline, NOT minsize): keeps tiny hot helpers
# (PL, pfl, glide_to, v_sounding) inlined and loops fast while avoiding -O2 code bloat and XIP pressure.
OPTSIZE = {
    "dsp/synth.c": ["voice_chunk"],
    "dsp/efx.c": ["spu_tick_m"],
}
NOINLINE_FM = re.compile(
    r'(call [^\n@(]*@"?fm_(?:exp2f|expf|cosf|sinf|sin_turns)\.(?:o2|cold)"?\([^\n]*\))(?: #(\d+))?'
)
# the two FX slots' and the master's per-sample code, closed under calls (~18 KB; the 24 KB RAMTEXT region holds
# .ram_text's ~3 KB and the second core's loop besides)
# the master's per-sample code (in RAM since 2026-10-18; the effects joined it then and left it 2026-10-23: they run on the
# second core at the block's start, beside the first core's sequencer, where its time hides; their 14 KB went to the
# kit's voices below, the first core's)
RAM_DSP = ["master_process", "master_clip", "master_line"]
RAM_INLINE = ["fx_states", "zero16"]
# and a synth note's start (a drum hit's, with every model's set-up inlined, came to ~15 KB: left out): the code a chord change runs once, cold in the XIP cache when
# it does (on the FM-1, 2026-10-19: the blocks where notes start took twice the others). RAMTEXT is 32 KB for them
# (and some of the kit's voices, until 2026-10-23)
RAM_SETS = {"dsp/fx.c": (RAM_DSP, RAM_INLINE), "dsp/synth.c": (["synth_note_on"], [])}
RAM_UNITS = list(RAM_SETS)
RAM_SECTION = ".c1_text.dsp"
ROOTS = re.compile(r"^(?:\w+_irq|fm1_fault_c|fm1_fatal_common|core2_job|plat_bta_job|plat_cpu2_run|plat_cpu2_wait|plat_cycles|boot_lzma|boot_upkr|boot_image)$")
DEF = re.compile(r"^(?:static\s+|inline\s+|const\s+|unsigned\s+|signed\s+|struct\s+\w+\s+|__attribute__\s*\(\(.*?\)\)\s*)*"
                 r"(?:void|int|char|float|uint\d+_t|int\d+_t|size_t|\w+_t)\s*\**\s*([A-Za-z_]\w*)\s*\(", re.M)
IR_DEF = re.compile(r"^define [^\n]*?@\"?([\w.]+)\"?\(", re.M)


ATTRS = re.compile(r"(?:__attribute__\s*\(\(.*?\)\)\s*)+")


def _past_parens(text, at):
    """the index just past the ')' matching the '(' at text[at]"""
    depth = 0
    for j in range(at, len(text)):
        if text[j] == "(":
            depth += 1
        elif text[j] == ")":
            depth -= 1
            if depth == 0:
                return j + 1
    return len(text)


def definitions(text):
    """the names of the functions a C file defines: a signature at column 0 (DEF) whose parameter list is followed,
    past any attributes, by a body ('{'), not by ';' (a declaration)"""
    code = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)   # (comments out: a '(' in one would count)
    found = []
    for m in DEF.finditer(code):
        tail = code[_past_parens(code, m.end() - 1):][:200].lstrip()
        attrs = ATTRS.match(tail)
        if attrs:
            tail = tail[attrs.end():]
        if tail.startswith("{"):
            found.append(m.group(1))
    return found


def ir_bodies(ir):
    """name -> (header line, body text) of every function defined in the IR; name -> initialiser of every global"""
    funcs, glob = {}, {}
    for m in re.finditer(r"^(define [^\n]*\{)\n(.*?)^\}", ir, re.M | re.S):
        n = IR_DEF.match(m.group(1))
        funcs[n.group(1)] = (m.group(1), m.group(2))
    for m in re.finditer(r"^@\"?([\w.]+)\"? = ([^\n]*)$", ir, re.M):
        glob[m.group(1)] = m.group(2)
    return funcs, glob


def reachable(funcs, glob):
    """everything the interrupt roots name, transitively (functions and globals)"""
    refs = {n: set(re.findall(r"@\"?([\w.]+)", b)) for n, (_, b) in funcs.items()}
    refs.update({n: set(re.findall(r"@\"?([\w.]+)", v)) for n, v in glob.items()})
    todo = [n for n in funcs if ROOTS.match(n)]
    seen = set(todo)
    while todo:
        for r in refs.get(todo.pop(), ()):
            if r not in seen:
                seen.add(r)
                todo.append(r)
    return seen


# what only COLD functions call but runs once a sample, kept -O2 (cold_helpers would take it along): a moving slot's
# ramp, the tape's wow
HOT = {"char_ramp", "wow_run"}


def cold_helpers(funcs, glob, cold):
    """the unit's static functions that only its COLD ones call (and those that only they call, and so on), cold
    too: optimised at -O2 before being inlined into their cold caller, they came to it unrolled and expanded (a drum
    hit's set-up 17.6 KB, 3.8 KB without its models' at -O2). One a table or a hot function names is left alone"""
    refs = {n: set(re.findall(r"@\"?([\w.]+)", b)) for n, (_, b) in funcs.items()}
    named = {r for v in glob.values() for r in re.findall(r"@\"?([\w.]+)", v)}
    static = {n for n, (h, _) in funcs.items() if " internal " in h and n not in named}
    cold, more = set(cold), set()
    while True:
        add = {n for n in static - cold - HOT
               if (by := {c for c, r in refs.items() if n in r and c != n}) and by <= cold}
        if not add:
            return more
        cold |= add
        more |= add


# Verified shared header static-inline helpers (identical C body in every unit that includes the header):
# deduplicated across unity.o and o2/*.o via linkonce_odr (keeping .cold and .o2 apart, as share_math does for fm_*).
SHARED_INLINES = {
    "fx_delay_div", "smp_pts", "step_len_q", "step_len_code", "kit_has", "pat_loop",
    "lane_is_note", "lane_on", "hit_plain", "lane_curve", "pat_st", "mod_val_at",
    "step_slot_set", "cs_file_frame", "onepole_k",
    "eu_hit", "lane_is_cuts", "lane_is_mod", "efx_is_char", "tp_level_gain",
    "k127", "slot_mode",
}


def share_math(ir, cold):
    """fastmath.h's functions (fm_*) and verified shared header inlines (SHARED_INLINES) kept out of line:
    one copy across all units via linkonce_odr, keeping cold (-Oz) and hot (-O2) copies apart."""
    found = set(re.findall(r"^define internal [^@\n]*@(fm_\w+)\(", ir, re.M))
    found |= set(re.findall(r"^define internal [^@\n]*@(\w+)\(", ir, re.M)) & SHARED_INLINES
    for n in found:
        new = f'@"{n}.{"cold" if n in cold else "o2"}"'
        ir = re.sub(rf"^define internal ([^@\n]*)@{n}\(", rf"define linkonce_odr hidden \1{new}(", ir, flags=re.M)
        ir = re.sub(rf"@{n}\b(?![.\w])", new, ir)
    return ir


def ram_place(ir, names, inl, groups, made, kept=None, extra_maps=()):
    """Place `names` into section .c1_text.dsp so they run from RAM without calling into XIP flash.
    Transitive callees (`inl`) called only from RAM functions get `alwaysinline` directly.
    Callees also referenced by XIP flash functions are cloned into private `alwaysinline` `@"fn.ram"`
    helpers for RAM callers, leaving the original `@fn` intact (preserving COLD/share_math in flash)."""
    kept = kept or {}
    maps = (made, kept, *extra_maps)
    extra = {}
    all_new = [v for d in maps for v in d.values()]
    funcs = ir_bodies(ir)[0]
    name_set = set(names)
    todo = [n for n in names if n in funcs]
    inl = set(inl)
    while todo:
        for c in re.findall(r"call [^\n@(]*@\"?([\w.]+)\"?\(", funcs[todo.pop()][1]):
            if c in funcs and c not in name_set and c not in inl and not c.startswith("llvm."):
                inl.add(c)
                todo.append(c)

    ram_all = name_set | inl
    xip_seen = {n for n in funcs if n not in ram_all}
    xtodo = list(xip_seen)
    while xtodo:
        for c in re.findall(r"@\"?([\w.]+)\"?", funcs[xtodo.pop()][1]):
            if c in funcs and c not in xip_seen and c not in name_set:
                xip_seen.add(c)
                xtodo.append(c)
    shared = inl & xip_seen
    ram_only = inl - shared

    # synth_note_on runs once per note-on (not per sample), so placing it and its multi-called heavy
    # helpers (eng_init, cn_strike, vo_strike, fm_expf, ...) in .app_ram (verified by fm1-base's
    # ramcode.py to call only RAM code) avoids duplicating them in permanent SRAM.
    note_on_ram = "synth_note_on" in name_set
    sec = ".app_ram" if note_on_ram else RAM_SECTION
    ram_call_n = {}
    if note_on_ram:
        for rn in ram_all:
            if rn in funcs:
                for c in re.findall(r"call [^\n@(]*@\"?([\w.]+)\"?\(", funcs[rn][1]):
                    if c in inl:
                        ram_call_n[c] = ram_call_n.get(c, 0) + 1
    out_ram = {fn for fn in inl if note_on_ram and ram_call_n.get(fn, 0) >= 2 and len(funcs[fn][1]) > 300}

    def alloc_sz(g, noinl=False):
        key = ("sz", g, noinl)
        if key not in extra:
            extra[key] = 1 + max([int(x) for x in groups] + all_new + list(extra.values()))
        return extra[key]

    def alloc_ai(g):
        if g not in extra:
            extra[g] = 1 + max([int(x) for x in groups] + all_new + list(extra.values()))
        return extra[g]

    shared_re = (re.compile(r"(call [^\n@(]*@)\"?(" +
                            "|".join(re.escape(s) for s in sorted(shared, key=len, reverse=True)) +
                            r")\"?(?=\()")
                 if shared else None)

    def rewrite_calls(body):
        return shared_re.sub(lambda m: f'{m.group(1)}"{m.group(2)}.ram"', body) if shared_re else body

    clones = []
    for fn in sorted(shared):
        hdr, body = funcs[fn]
        g = re.search(r" #(\d+) ", hdr).group(1)
        chdr = re.sub(r"^define (?:dso_local |internal )?", "define internal ", hdr, count=1)
        chdr = re.sub(r'@\"?' + re.escape(fn) + r'\"?\(', f'@"{fn}.ram"(', chdr, count=1)
        if fn in out_ram:
            chdr = chdr.replace(f" #{g} ", f" #{alloc_sz(g, True)} ", 1)
            if " section " not in chdr:
                chdr = chdr[:-1].rstrip() + ' section "' + sec + '" {'
        else:
            chdr = chdr.replace(f" #{g} ", f" #{alloc_ai(g)} ", 1)
        clones.append(f"{chdr}\n{rewrite_calls(body)}}}\n")

    def place(m):
        hdr, body = m.group(1), m.group(2)
        n = IR_DEF.match(hdr).group(1)
        if n in ram_only:
            g = re.search(r" #(\d+) ", hdr).group(1)
            if n in out_ram:
                hdr = hdr.replace(f" #{g} ", f" #{alloc_sz(g, True)} ", 1)
                if " section " not in hdr:
                    hdr = hdr[:-1].rstrip() + ' section "' + sec + '" {'
            else:
                hdr = hdr.replace(f" #{g} ", f" #{alloc_ai(g)} ", 1)
            body = rewrite_calls(body)
        elif n in name_set:
            if note_on_ram and n == "synth_note_on":
                g = re.search(r" #(\d+) ", hdr).group(1)
                hdr = hdr.replace(f" #{g} ", f" #{alloc_sz(g, False)} ", 1)
            if " section " not in hdr:
                hdr = hdr[:-1].rstrip() + ' section "' + sec + '" {'
            body = rewrite_calls(body)
        return f"{hdr}\n{body}}}"

    ir = re.sub(r"^(define [^\n]* #\d+ [^\n]*\{)\n(.*?)^\}", place, ir, flags=re.M | re.S)
    if clones:
        ir += "\n" + "".join(clones)
    back = {str(v): k for d in maps for k, v in d.items()}  # (new group -> original group)
    for g, new in extra.items():
        if isinstance(g, tuple):
            _, og, noinl = g
            src = groups[back.get(og, og)]
            src = " ".join(a for a in src.split()
                           if a not in ("noinline", "alwaysinline", "minsize", "optsize", "optnone", "inlinehint", "nooutline"))
            pref = 'noinline optsize nooutline "no-jump-tables"="true"' if noinl else 'optsize nooutline "no-jump-tables"="true"'
            ir += f"\nattributes #{new} = {{ {pref} {src} }}\n"
        else:
            src = groups[back.get(g, g)]
            src = " ".join(a for a in src.split()
                           if a not in ("noinline", "minsize", "optnone", "inlinehint", "nooutline"))
            ir += f"\nattributes #{new} = {{ alwaysinline nooutline {src} }}\n"
    return ir


GEP_EXPR = re.compile(r"getelementptr inbounds(?: nuw)? \(i8, ptr @(\"?[\w.]+\"?), i32 (\d+)\)")
GEP_INST = re.compile(r"getelementptr inbounds(?: nuw)? i8, ptr @(\"?[\w.]+\"?), i32 (\d+)(?!\s*,)\b")
GLOBAL_HDR = re.compile(
    r"^(?:(?:internal|private|dso_local|hidden|unnamed_addr|local_unnamed_addr|thread_local|externally_initialized)\s+)*global\s+(.*)"
)


def _ir_type_sizes(ir):
    """Conservative byte sizes for LLVM IR global types on 32-bit pi32v2 (e-p:32:32-i64:32-f64:32)."""
    structs = {m[1]: (bool(m[2]), m[3].strip())
               for m in re.finditer(r"^(%[\w.\"]+)\s*=\s*type\s*(<)?\{(.*)\}(>)?$", ir, re.M)}
    cache = {}

    def split_top(s):
        out, cur, d = [], [], 0
        for ch in s:
            if ch in "([{<":
                d += 1
            elif ch in ")]}>":
                d -= 1
            if ch == "," and d == 0:
                out.append("".join(cur).strip())
                cur = []
            else:
                cur.append(ch)
        if cur:
            out.append("".join(cur).strip())
        return [x for x in out if x]

    def sizeof_align(ty):
        ty = ty.strip()
        if ty in cache:
            return cache[ty]
        if ty in ("ptr", "float", "i32"):
            res = (4, 4)
        elif ty in ("i64", "double"):
            res = (8, 4)
        elif ty == "i16":
            res = (2, 2)
        elif ty in ("i8", "i1"):
            res = (1, 1)
        elif ty.startswith("[") and ty.endswith("]"):
            m = re.match(r"^\[(\d+)\s+x\s+(.+)\]$", ty)
            sub = sizeof_align(m[2]) if m else None
            res = (int(m[1]) * sub[0], sub[1]) if sub else None
        elif ty.startswith("<") and ty.endswith(">") and not ty.startswith("<{"):
            m = re.match(r"^<(\d+)\s+x\s+(.+)>$", ty)
            sub = sizeof_align(m[2]) if m else None
            if sub:
                n = int(m[1]) * sub[0]
                res = (n, min(n, 4))
            else:
                res = None
        elif ty.startswith(("{", "<{")) or ty in structs:
            if ty in structs:
                packed, inner = structs[ty]
            else:
                packed = ty.startswith("<{")
                inner = ty[2:-2] if packed else ty[1:-1]
            off, ma = 0, 1
            res = None
            for f in split_top(inner):
                sub = sizeof_align(f)
                if not sub:
                    break
                sz, al = sub
                if not packed:
                    off = (off + al - 1) & ~(al - 1)
                    ma = max(ma, al)
                off += sz
            else:
                if not packed:
                    off = (off + ma - 1) & ~(ma - 1)
                res = (off, ma)
        else:
            res = None
        cache[ty] = res
        return res

    def leading_type(tail):
        if tail.startswith("["):
            d = 0
            for i, c in enumerate(tail):
                if c == "[":
                    d += 1
                elif c == "]":
                    d -= 1
                    if d == 0:
                        return tail[:i + 1]
        if tail.startswith(("{", "<{")):
            d = 0
            for i, c in enumerate(tail):
                if c == "{":
                    d += 1
                elif c == "}":
                    d -= 1
                    if d == 0:
                        return tail[:i + (2 if tail.startswith("<{") else 1)]
        return tail.split()[0]

    def size_of_tail(tail):
        sa = sizeof_align(leading_type(tail))
        return sa[0] if sa else 0

    return size_of_tail


def alias_offsets(ir, protect=(), fn_min=16):
    """Work around pi32v2-llvm not folding constant offsets into R_PI32V2_MOV_ABS32 relocations:
    - Any RAM global (never .noinit*) accessed at byte offset >= 8192 gets clustered link-time aliases
      (eliminates 6-byte offset loads + adds for pats.lane/scene/song/hit/mod and bp_mq).
    - In any non-ISR/non-RAM function that only touches a RAM global at constant offsets >= fn_min
      (never at 0), rebase to its lowest offset so short [r+N] displacements replace 4-byte adds."""
    size_of_tail = _ir_type_sizes(ir)
    defined = {}
    for m in re.finditer(r'^@"?([\w.]+)"? = ([^\n]+)$', ir, re.M):
        nm, rest = m[1], m[2]
        if 'section ".noinit' in rest or 'section "llvm.metadata"' in rest:
            continue
        hm = GLOBAL_HDR.match(rest)
        if not hm:
            continue
        sz = size_of_tail(hm[1])
        if sz > 0:
            defined[nm] = (not rest.startswith(("internal ", "private ")), sz)
    if not defined:
        return ir

    # Global anchors for offsets >= 8192 (clustered into 255-byte windows for 4-byte b[r+N])
    occ8 = {}
    for fm in re.finditer(r"^define [^\n]*\{(.*?)^\}", ir, re.M | re.S):
        body = fm[1]
        for pat in (GEP_EXPR, GEP_INST):
            for m in pat.finditer(body):
                sym, off = m[1].strip('"'), int(m[2])
                if sym in defined and 8192 <= off < defined[sym][1]:
                    occ8.setdefault(sym, set()).add(off)
    anc8 = {}
    for sym, offs in occ8.items():
        s = sorted(offs)
        chs, i = [], 0
        while i < len(s):
            b = s[i]
            j = i
            while j < len(s) and s[j] - b <= 255:
                j += 1
            chs.append(b)
            i = j
        anc8[sym] = chs

    def pick8(sym, off):
        for a in anc8.get(sym, ()):
            if a <= off <= a + 255:
                return a
        return None

    aliases = {}

    def rewrite_fn(fm):
        hdr, body = fm[1], fm[2]
        fn_nm = IR_DEF.match(hdr).group(1)
        fn_anc = {}
        if fn_min and fn_nm not in protect and ' section "' not in hdr:
            gep_spans = []
            sym_offs = {}
            for pat in (GEP_EXPR, GEP_INST):
                for m in pat.finditer(body):
                    sym, off = m[1].strip('"'), int(m[2])
                    if sym in defined and 0 < off < defined[sym][1]:
                        gep_spans.append((m.start(), m.end(), sym))
                        sym_offs.setdefault(sym, []).append(off)
            if sym_offs:
                bare = set()
                for m in re.finditer(r'@"?([\w.]+)"?', body):
                    sym = m[1]
                    if sym not in sym_offs:
                        continue
                    pos = m.start()
                    if not any(s <= pos < e and gs == sym for s, e, gs in gep_spans):
                        bare.add(sym)
                for sym, offs in sym_offs.items():
                    if sym not in bare:
                        lo = min(offs)
                        if fn_min <= lo < 8192:
                            fn_anc[sym] = lo

        def get_anc(sym, off):
            if off >= defined[sym][1]:
                return None
            if off >= 8192:
                return pick8(sym, off)
            a = fn_anc.get(sym)
            return a if a is not None and off >= a else None

        def sub_expr(m):
            sym, off = m[1].strip('"'), int(m[2])
            if sym not in defined:
                return m[0]
            a = get_anc(sym, off)
            if a is None:
                return m[0]
            an = f"{sym}.__a{a}"
            aliases[(sym, a)] = an
            rem = off - a
            return f'@"{an}"' if rem == 0 else f'getelementptr inbounds (i8, ptr @"{an}", i32 {rem})'

        def sub_inst(m):
            sym, off = m[1].strip('"'), int(m[2])
            if sym not in defined:
                return m[0]
            a = get_anc(sym, off)
            if a is None:
                return m[0]
            an = f"{sym}.__a{a}"
            aliases[(sym, a)] = an
            return f'getelementptr inbounds i8, ptr @"{an}", i32 {off - a}'

        body = GEP_EXPR.sub(sub_expr, body)
        body = GEP_INST.sub(sub_inst, body)
        return f"{hdr}{body}}}"

    ir = re.sub(r"^(define [^\n]*\{)(.*?)^\}", rewrite_fn, ir, flags=re.M | re.S)
    if aliases:
        ir += "\n" + "\n".join(
            f'@"{an}" = {"hidden" if defined[sym][0] else "internal"} alias i8, '
            f'getelementptr inbounds (i8, ptr @"{sym}", i32 {a})'
            for (sym, a), an in sorted(aliases.items())
        ) + "\n"
    return ir


def main(src, dst, unit=None):
    ir = Path(src).read_text()
    if os.environ.get("XY_SIZE") == "0":
        Path(dst).write_text(ir)
        return 0
    funcs, glob = ir_bodies(ir)
    if unit:
        names, hot = set(COLD[unit]), set()
        missing = names - set(funcs)
        if missing:                   # renamed or gone: the list is out of date
            raise SystemExit(f"size_fns: {unit} defines no {sorted(missing)}")
        names |= set(COLD_OPT.get(unit, ())) & set(funcs)
        names |= cold_helpers(funcs, glob, names)
        opt_names = set(OPTSIZE.get(unit, ()))
        opt_missing = opt_names - set(funcs)
        if opt_missing:
            raise SystemExit(f"size_fns: {unit} defines no {sorted(opt_missing)}")
        if opt_names:
            opt_helpers = cold_helpers(funcs, glob, names | opt_names) - names
            # keep shared fm_* and SHARED_INLINES on consistent -O2 linkonce_odr copies across units
            opt_helpers = {n for n in opt_helpers if not n.startswith("fm_") and n not in SHARED_INLINES}
            opt_names |= opt_helpers
    else:
        hot = reachable(funcs, glob)
        names = {fn for rel in SIZE_FILES for fn in definitions((SRC / rel).read_text())}
        opt_names = set()
    pick = {n for n in names & set(funcs) if n not in hot and " section " not in funcs[n][0]}
    opt_pick = {n for n in opt_names & set(funcs) if n not in pick and n not in hot and " section " not in funcs[n][0]}
    if unit:
        protect = set(funcs) - pick - opt_pick
    else:
        protect = {n for n in funcs if n in hot or " section " in funcs[n][0]}

    # each picked definition gets its own attribute group: the old one plus minsize (or optsize+nooutline)
    groups = dict(re.findall(r"^attributes #(\d+) = \{ (.*) \}$", ir, re.M))
    nxt = max(map(int, groups)) + 1 if groups else 0
    made, opt_made, kept, made_alone = {}, {}, {}, {}
    alone = set(NOINLINE) & set(funcs) - protect - opt_pick    # (a build without the SD card or Bluetooth lacks some)
    if unit:                          # and what fast code or code in RAM calls: cold code is inlined into cold code only
        fast = set(funcs) - pick | set(ram_far.RAM_FAR.get(unit, ())) | set(RAM_SETS.get(unit, ((),))[0])
        called = {n for f in fast & set(funcs) for n in re.findall(r"@([\w.]+)", funcs[f][1])}
        alone |= {n for n in pick if n in called or n in fast or not funcs[n][0].startswith("define internal ")}

    def mark(m):
        nonlocal nxt
        n = IR_DEF.match(m.group(0)).group(1)
        g = m.group(1)
        if n in alone:
            if g not in made_alone:
                made_alone[g] = nxt
                nxt += 1
            return m.group(0)[:m.start(1) - m.start(0)] + str(made_alone[g]) + m.group(0)[m.end(1) - m.start(0):]
        if n in pick:
            if g not in made:
                made[g] = nxt
                nxt += 1
            return m.group(0)[:m.start(1) - m.start(0)] + str(made[g]) + m.group(0)[m.end(1) - m.start(0):]
        if n in opt_pick:
            if g not in opt_made:
                opt_made[g] = nxt
                nxt += 1
            return m.group(0)[:m.start(1) - m.start(0)] + str(opt_made[g]) + m.group(0)[m.end(1) - m.start(0):]
        if n in protect:
            if g not in kept:         # (no machine outlining in hot -O2 DSP, ISR-reachable, or section-placed code)
                kept[g] = nxt
                nxt += 1
            return m.group(0)[:m.start(1) - m.start(0)] + str(kept[g]) + m.group(0)[m.end(1) - m.start(0):]
        return m.group(0)
    ir = re.sub(r"^define [^\n]* #(\d+) [^\n]*\{$", mark, ir, flags=re.M)
    if unit in RAM_SETS:
        ir = ram_place(ir, RAM_SETS[unit][0], RAM_SETS[unit][1], groups, made, kept, (opt_made, made_alone))
    if unit:
        ir = share_math(ir, pick)
    else:
        minsize_g = {g for g, a in groups.items() if "minsize" in a.split()}
        u_cold = pick | {n for n, (h, _) in funcs.items()
                         if (mm := re.search(r" #(\d+) ", h)) and mm.group(1) in minsize_g}
        ir = share_math(ir, u_cold)
    call_noinl = {}
    if opt_pick:
        # keep transcendental fm_* calls inside optsize functions out-of-line to shared -O2 copies
        cnxt = 1 + max([int(x) for x in re.findall(r"^attributes #(\d+) =", ir, re.M)] + [nxt])

        def noinl_fm_body(m):
            nonlocal cnxt
            hdr, body = m.group(1), m.group(2)
            if IR_DEF.match(hdr).group(1) not in opt_pick:
                return m.group(0)

            def rep(cm):
                nonlocal cnxt
                cg = cm.group(2) or ""
                if cg not in call_noinl:
                    call_noinl[cg] = cnxt
                    cnxt += 1
                return f"{cm.group(1)} #{call_noinl[cg]}"
            return f"{hdr}\n{NOINLINE_FM.sub(rep, body)}}}"
        ir = re.sub(r"^(define [^\n]*\{)\n(.*?)^\}", noinl_fm_body, ir, flags=re.M | re.S)
    for g, new in made.items():
        a = groups[g] if "optsize" in groups[g].split() else "optsize " + groups[g]
        ir += f"\nattributes #{new} = {{ minsize {a} }}\n"
    for g, new in made_alone.items():
        a = groups[g] if "optsize" in groups[g].split() else "optsize " + groups[g]
        a = a if "noinline" in a.split() else "noinline " + a
        ir += f"\nattributes #{new} = {{ minsize {a} }}\n"
    for g, new in opt_made.items():
        a = groups[g] if "optsize" in groups[g].split() else "optsize " + groups[g]
        ir += f"\nattributes #{new} = {{ nooutline {a} }}\n"
    for g, new in kept.items():
        ir += f"\nattributes #{new} = {{ nooutline {groups[g]} }}\n"
    for g, new in call_noinl.items():
        a = groups[g] if g in groups else 'nounwind "no-builtins"'
        ir += f"\nattributes #{new} = {{ noinline {a} }}\n"
    ir = ram_far.place(ir, unit)       # (the functions run from RAM, and the calls to and from them)
    ir = alias_offsets(ir, protect)
    Path(dst).write_text(ir)
    if unit:
        opt_note = f", {len(opt_pick)} at -Os" if opt_pick else ""
        print(f"size: {unit}: {len(pick)} functions built for size{opt_note}")
    else:
        print(f"size: {len(pick)} main-loop functions built for size; {len(names & set(funcs) & hot)} in those "
              f"files reachable from an interrupt keep -Os")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
