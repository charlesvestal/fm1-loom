#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's BPE+LZ-packed help cards and cold UI / screen-reader strings:
the human-readable entries live here, compressed together by 128-token byte-pair encoding
(bytes 128..255) plus non-recursive 2-byte/3-byte LZ back-references (bytes 1..31) and suffix
sharing into build/gen/cards.h which app/pages.c includes and unpacks on demand (zero static
RAM, direct uint16_t byte offsets, and build-feature tier guards so STD/CARD omit unused pools).
  tools/gen_cards.py OUT.h          (run by the build: app/fm1.toml gen)"""
import collections
import sys
from pathlib import Path

# (btn macro, pages mask expression, title, line 1, line 2 or None)
CARDS = [
    ('B_SEQ', 'PG(P_MOD)', 'MOD lanes',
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
     "Press PRESETS for the next sound.",
     "Hold EDIT to play the keys. Turn ALGORITHM to change the engine."),
    ("B_ENV", "PG(P_MENV1) | PG(P_MENV2)", "Mod Env",
     "Moves one setting of the sound from the start of each note.",
     "Press SEL to set the target, sustain and loop."),
    ("B_ENV", "PG_ANY", "Envelopes",
     "Shapes each note: amp, filter and two mod envelopes.",
     "PRESETS changes the filter type."),
    ("B_FX", "PG_ANY", "Effects",
     "Two inserts, the sends and the throws. Keys play throws.",
     "Press PRESETS for the next effect, SEL to list them all."),
    ("B_LFO", "PG_ANY", "LFO",
     "Turn KNOB 1 for the type and the others to shape it.",
     "Turn SELECT for two more knobs."),
    ("B_ARP", "PG_ANY", "Players",
     "Plays the notes you hold as an arp, a strum, held or at random.",
     "Random: tap steps on or off. Hold one and press SEQ for the pool."),
    ("B_ARP", "PG_STEPS", "Tricks",
     "Hold a step and press ARP. Turn KNOB 1 and 3 to choose tricks,",
     "KNOB 2 and 4 to set them. SELECT locks the step's player."),
    ("B_GLO", "PG(P_MFILT)", "Master Filter",
     "KNOB 1 for drums, KNOB 2 for melodic, KNOB 3 for the mix.",
     "Left is low-pass, right high-pass. KNOB 4 sets resonance."),
    ("B_GLO", "~PG(P_MIX)", "Mutes",
     "Hold GLO: tap black keys to mute tracks. Add HOME to solo one.",
     "Hold a kit's and press white keys to mute its sounds."),
    ("B_GLO", "PG_ANY", "Mix",
     "Black keys mute. Hold SEL for wet only, HOME to solo.",
     "Hold a kit's key and press white keys to mute its sounds."),
    ('B_HOME', 'PG_ANY', 'Arrange',
     'Press white keys for scenes and black keys to mute tracks.',
     'Hold HOME and press REC to undo or PLAY to redo.'),
    ('B_SEL', 'PG(P_CHARACTER) | PG(P_INSERT) | PG(P_FX1) | PG(P_FX2) | PG(P_MASTER2)', 'Effects',
     'Effects first, then extra settings. Press SEL to use one.',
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
     "Tap to save now.",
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
    ('B_OCTUP', 'PG_SLICES', 'Octave',
     'Press to move the keys up an octave.',
     "Hold a slice's key and press to split it."),
    ('B_OCTDN', 'PG_ANY', 'Octave',
     'Press to move the keys down an octave.',
     None),
    ('B_OCTUP', 'PG_ANY', 'Octave',
     'Press to move the keys up an octave.',
     None),
]

# ACTION_NAME[NACTIONS] strings (pages.c ACTION_NAME_OFF)
ACTIONS = [
    'CLEAR NOTES', 'CLEAR LOCKS', 'CLEAR NOTES AND LOCKS', 'COPY PATTERN', 'PASTE PATTERN',
    'DUPLICATE BAR', 'ENGINE', 'PRESET', 'RANDOMIZE SOUND', 'SAVE AS PRESET',
    'RESET SOUND', 'FOLLOWS CONDUCTOR', 'INSERT SLOT', 'DELETE SLOT', 'CLEAR SONG',
    'PLAY SONG', 'NEW PROJECT', 'USB AUDIO', 'CLEAR SCENE', 'ALL NOTES OFF',
    'EFFECT', 'REMOVE', 'COUNT-IN', 'PLAY MODE', 'FILTER TYPE',
    'LOW CUT', 'HIGH CUT', 'SEND TO FX 2', 'KEEP AS PATTERN', 'THEME',
    'PUMP SOURCE', 'RELEASE', 'ACCENT', 'MASTER LEVEL', 'SWITCH SCENES AT',
    'SAVE TO', 'AUTOSAVE', 'RANDOMIZE T2 TO T8', 'MIDI OUT', 'LOOP THROWS',
    'COPY BAR', 'COPY STEP', 'PASTE BAR', 'PASTE STEP', 'PASTE LOCKS ONLY',
    'DOUBLE PATTERN', 'CLEAR LOCKS', 'CC OUT', 'PROGRAM CHANGE OUT', 'KIT',
    'SAVE KIT', 'KNOB CC', 'USB PORT', 'BT MIDI', 'BT AUDIO',
    'AUDIO DEVICE', 'MIDI DEVICE', 'DEVICE', 'LOOK AGAIN', 'FORGET',
    'DISCONNECT', 'CLEAR', 'ROTATE', 'PASTE', 'COPY TO EMPTY',
    'CLEAR BAR', 'COPY SOUND', 'PASTE SOUND', 'COPY KIT', 'PASTE KIT',
    'COPY SCENE', 'PASTE SCENE', 'DUPLICATE SLOT', 'KIT FILTER', 'SHIFT NOTES',
    'LARGE TYPE', 'CC IN', 'OTHER CHANNELS', 'SHOW MODULATION', 'CPU',
    'PROJECT 1', 'PROJECT 2', 'PROJECT 3', 'LANE', 'REMOVE LANE',
    'CLEAR LANE', 'TRACK', 'PAGE', 'KNOB', 'ADD LANE',
    'LEARN', 'SHAPE', 'TARGET TRACK', 'TARGET PAGE', 'TARGET KNOB',
    'LEARN TARGET', 'FX 1', 'FX 2', 'OSC 1 LEVEL', 'SWEEP TO',
    'EXTRA 1', 'EXTRA 2', 'EXTRA 3', 'EXTRA 4', 'TARGET',
    'RELEASE', 'LOOP', 'TARGET', 'RELEASE', 'LOOP',
    'SPLIT SLICE', 'MERGE SLICE', 'EVEN SLICES', "USE SAMPLE'S SLICES", 'MIDI CHANNEL',
    'LOOP LEAD-IN', 'ENDING', 'RISER TAIL', 'DELETE BAR', 'CLEAR STEP',
    'AUDITION', 'TIME SIGNATURE', 'CLEAR SOUND', 'FIRST NOTE', 'SYNC', 'LOOP BAR', 'LENGTH',
]
ACTION_USB_DRIVE = 'CARD'

# ABOUT[NEF] strings (pages.c draw_slot ABOUT_OFF)
ABOUT = [
    'no effect', 'a soft saturation', 'a distortion pedal',
    'a sine wavefolder', 'fewer bits, lower sample rate', 'a ring modulator',
    'a tilt EQ', "a worn tape's warmth and wow", "an old sampler's grain",
    "a lofi sampler's grit", 'volume rises and falls', 'sweeping notches',
    'a throbbing vintage phase', 'two voices swaying apart', "the Juno's chorus",
    'a filter opened as you play', 'rhythmic echoes', 'a dark, ducking tail',
    '', 'rhythmic chopping',
]

# Tier 0 (always compiled): STD + shared cold UI & screen-reader strings
STRS_CORE = [
    ('S_ABSOLUTE', 'absolute'),
    ('S_ACTION', ', action'),
    ('S_ADDED_TO_STEP', 'added to step'),
    ('S_ADDED_TO_STEPS', 'added to steps'),
    ('S_ADD_ONE_BELOW', 'add one below'),
    ('S_ADD_THE_BREAKS_ON_THE_SAMPLES_PAGE', 'add the breaks on the samples page'),
    ('S_AFTER', 'after '),
    ('S_AFTER_A_RESTART', 'after a restart'),
    ('S_IS_STOPPED_IN_THIS_SCENE', ' is stopped in this scene. Turn KNOB 1 to choose.'),
    ('S_NO_PATTERN', 'NO PATTERN'),
    ('S_NO_PATTERN_DOT', 'No pattern. '),
    ('S_ALL_SOUNDS', 'all sounds'),
    ('S_DUCKS_THE_VOLUME', 'ducks the volume'),
    ('S_EUCLID_WORKS_ON_T1_TO_T8', 'Euclid works on T1 to T8.'),
    ('S_IN_THE_SCALE_ON_ANY_KEY', ', in the scale, on any key'),
    ('S_KEYS_SET_THE_NOTE', 'KEYS set the note'),
    ('S_OFF_TURN_PULSES_TO_ADD_HITS', 'off. Turn PULSES to add hits.'),
    ('S_ON_ANY_KEY', ', on any key'),
    ('S_THE_CONDUCTORS_CHORD', ", the conductor's chord"),
    ('S_SPREAD_ACROSS_YOUR_PATTERN', ', spread across your pattern'),
    ('S_SPREADS_PULSES_ACROSS_YOUR_PATTERN', 'Spreads pulses across your pattern.'),
    ('S_PUMPS_THIS_TRACKS_VOLUME', "pumps this track's volume"),
    ('S_TURN_PULSES_TO_ADD_HITS', 'Turn PULSES to add hits.'),
    ('S_ALGO_CHANGE_ENGINE', 'ALGORITHM change engine'),
    ('S_ALGO_CHANGE_HOME_BACK', 'ALGORITHM change|HOME back'),
    ('S_ALGO_CHANGE_SEL_TARGETS', 'ALGORITHM change|SEL targets'),
    ('S_ALGO_CHOOSE_ANOTHER_TRACK', 'ALGORITHM choose another track'),
    ('S_ALGO_LANE_TRACK', '|ALGORITHM lane, track'),
    ('S_ALGO_NEXT_LANE_OR_TRACK', 'ALGORITHM next lane or track'),
    ('S_ALGO_SET_SEL_CONFIRM_HOME_BACK', 'ALGORITHM set|SEL confirm|HOME back'),
    ('S_ALGO_TRACK', '|ALGORITHM track'),
    ('S_ALGO_TRACK_2', 'ALGORITHM track'),
    ('S_ALIGN', 'align'),
    ('S_ALL_FULL', 'all full'),
    ('S_ALL_NOTES_OFF', 'ALL NOTES OFF'),
    ('S_ALL_TRACKS', 'all tracks'),
    ('S_ALREADY_A_LANE', 'ALREADY A LANE'),
    ('S_AMP_ENVELOPE', 'amp envelope'),
    ('S_AND', ' and '),
    ('S_AN_EIGHTH_EACH', 'an eighth each'),
    ('S_AN_OCTAVE_DOWN_BASS', 'an octave down (bass)'),
    ('S_AN_OCTAVE_UP', 'an octave up'),
    ('S_AS_PLAYED', 'as played'),
    ('S_AT_32_SLICES', 'at 32 slices'),
    ('S_AT_END', ' at end'),
    ('S_AT_T1_END', 'at T1 end'),
    ('S_AUDIO_LOAD', 'audio load'),
    ('S_AUDIO_LOAD_2', 'audio load '),
    ('S_AUDIO_OFF', ', audio off'),
    ('S_AUDIO_ON', ', audio on'),
    ('S_A_BAR_EACH', 'a bar each'),
    ('S_A_BAR_OF', 'a bar of '),
    ('S_A_BEAT_EACH', 'a beat each'),
    ('S_A_KIT_S_PATTERN', "a kit's pattern"),
    ('S_A_KIT_S_STEPS', "a kit's steps"),
    ('S_A_NOTE_IS_TOO_HIGH', 'a note is too high'),
    ('S_A_NOTE_IS_TOO_LOW', 'a note is too low'),
    ('S_A_SIXTEENTH_EACH', 'a sixteenth each'),
    ('S_A_STEP_OF', 'a step of '),
    ('S_BACK', 'back'),
    ('S_BACK_IN_TIME', 'back in time'),
    ('S_BARS_INTO_S', ' bars into S'),
    ('S_BAR_3', 'bar'),
    ('S_BEND', 'bend'),
    ('S_BLACK_1_10_CHOOSE_TRACKS_WHITE_SET_END', 'BLACK 1-10 choose tracks|WHITE set end'),
    ('S_BLACK_CHOOSE_SOUND_KEYS_PLAY', 'BLACK choose sound|KEYS play'),
    ('S_BLACK_CHOOSE_SOUND_WHITE_SET_ITS_STEPS', 'BLACK choose sound|WHITE set its steps'),
    ('S_BLACK_CHOOSE_SOURCE', 'BLACK choose source'),
    ('S_BLACK_CHOOSE_TRACKS_WHITE_KIT_SOUND_12_F', 'BLACK choose tracks|WHITE kit sound, 12 for all'),
    ('S_BLACK_CHOOSE_TRACK_TO_WEAVE_IN_WHITE_CHO', 'BLACK choose track to weave in|WHITE choose its pattern'),
    ('S_BLACK_MUTE_SEL_BLACK_WET_ONLY_HOLD_TO_SO', 'BLACK mute|SEL+BLACK wet only|HOME+BLACK solo'),
    ('S_BLACK_ROUTE_TRACK', 'BLACK route track'),
    ('S_BT_AUDIO', 'BT AUDIO'),
    ('S_BT_MIDI', 'BT MIDI'),
    ('S_BT_MIDI_OFF', 'BT MIDI OFF'),
    ('S_BUMP_DOWN', 'bump down'),
    ('S_BUMP_UP', 'bump up'),
    ('S_BUTTON', ' button'),
    ('S_CAN_T_MERGE', "CAN'T MERGE"),
    ('S_CAN_T_MOVE', "CAN'T MOVE"),
    ('S_CAN_T_PASTE', "CAN'T PASTE"),
    ('S_CAN_T_RESET', "CAN'T RESET"),
    ('S_CAPPED', ' capped'),
    ('S_CAPPED_AT', 'CAPPED AT '),
    ('S_CARD_NEEDED', 'CARD NEEDED'),
    ('S_CENTER', 'center'),
    ('S_CHANNEL', 'channel '),
    ('S_CHOOSE', 'choose'),
    ('S_CHOOSE_A_PAGE_AND_A_KNOB', 'choose a page and a knob'),
    ('S_CHOOSE_ONE_AND_PRESS_SEL', 'choose one and press SEL'),
    ('S_CHOOSE_ONE_ON_EDIT_FIRST', 'choose one on EDIT first'),
    ('S_CHORD', 'chord: '),
    ('S_CHORDS', 'chords'),
    ('S_CHORDS_FROM', 'chords from '),
    ('S_CHORDS_OR_BASS_IT_FOLLOWS_NOTHING', 'Play chords or a bass line on it.'),
    ('S_CHORD_2', 'CHORD'),
    ('S_CLEARED', 'CLEARED'),
    ('S_CLEAR_LOCKS_FIRST', 'clear locks first'),
    ('S_CLEAR_ONE_FIRST', 'clear one first'),
    ('S_CLEAR_SCENE', 'CLEAR SCENE '),
    ('S_CLEAR_THE_SONG', 'CLEAR THE SONG?'),
    ('S_COMPUTER_CONNECTED', 'computer connected'),
    ('S_CONNECTED_2', 'CONNECTED'),
    ('S_CONNECTING', 'connecting'),
    ('S_CONNECTING_2', 'connecting...'),
    ('S_CONNECTING_3', 'CONNECTING'),
    ('S_CONNECTION_LOST', 'connection lost'),
    ('S_COPIED', 'COPIED'),
    ('S_COPIED_FROM_HERE', 'copied from here'),
    ('S_COPIED_LOCKS_FULL', 'COPIED, LOCKS FULL'),
    ('S_COPIED_TO', 'COPIED TO'),
    ('S_COUNT_CHANGED', 'count changed'),
    ('S_COUNT_IN', 'Count-in'),
    ('S_COUNT_IN_2', 'COUNT-IN'),
    ('S_CPU_360_MHZ', 'CPU 360 MHz'),
    ('S_CPU_396_MHZ', 'CPU 396 MHz'),
    ('S_CROSS', ', cross '),
    ('S_CYCLE_LOCK', 'cycle lock'),
    ('S_CYCLE_STEP', 'cycle step'),
    ('S_CYCLE_TRICK', 'cycle trick'),
    ('S_DEFAULTS_LOADED', 'defaults loaded'),
    ('S_DEGREE', 'degree '),
    ('S_DELETED', 'DELETED'),
    ('S_DELETE_PROJECT', 'DELETE PROJECT '),
    ('S_DISCONNECTED', 'DISCONNECTED'),
    ('S_DOUBLED', 'DOUBLED'),
    ('S_DOWN_UP', 'down-up'),
    ('S_DRIVE', 'drive'),
    ('S_DRIVEN', ', driven'),
    ('S_DRIVE_OFF', 'drive off'),
    ('S_DROPOUTS', 'dropouts'),
    ('S_DROPOUTS_2', ', dropouts '),
    ('S_DRUMS', ' (drums)'),
    ('S_DRUMS_2', 'drums'),
    ('S_DUPLICATED', 'DUPLICATED'),
    ('S_EACH_KEY_ADDS_ITS_CHORD_S_NOTES', "each key adds its chord's notes"),
    ('S_EACH_NOTE_HOLDS_UNTIL_THE_NEXT', 'each note holds until the next'),
    ('S_EDITED', ', edited'),
    ('S_EFFECT', 'EFFECT'),
    ('S_EIGHT_LANES', 'EIGHT LANES'),
    ('S_EMPTY_4', ' (empty)'),
    ('S_EMPTY_5', ''),
    ('S_EMPTY_8', ' '),
    ('S_EMPTY_SLOT', 'EMPTY SLOT'),
    ('S_ENGINE', 'ENGINE'),
    ('S_ENGINE_2', 'engine '),
    ('S_FADE_DOWN', 'fade down'),
    ('S_FADE_UP', 'fade up'),
    ('S_FILTER', 'FILTER'),
    ('S_BRIGHT_FILTER_DIM_ACCENT_LINE_LEVEL', 'bright: filter, dim: accent, line: level'),
    ('S_FILTER_ENVELOPE', 'filter envelope'),
    ('S_FLAM', 'flam'),
    ('S_FLASH_ERROR', 'flash error '),
    ('S_FLAT', ' flat'),
    ('S_FOLLOW', 'FOLLOW'),
    ('S_FOLLOWS', ' FOLLOWS'),
    ('S_FOLLOWS_CONDUCTOR', 'follows conductor'),
    ('S_FORGET', 'FORGET '),
    ('S_FORGOTTEN', 'FORGOTTEN'),
    ('S_FORWARD', 'forward'),
    ('S_FOR_HEADPHONES_OR_SPEAKERS', 'for headphones or speakers'),
    ('S_FOR_THIS_ENGINE', 'for this engine'),
    ('S_FOR_THIS_SCENE', 'for this scene'),
    ('S_FROM_A_KNOB', 'from a knob'),
    ('S_FROM_THE_NOTE_S_START_OVER_TWO_SECONDS', "from the note's start, over two seconds"),
    ('S_FWD_OR_BACK', 'fwd or back'),
    ('S_GLIDE', 'glide'),
    ('S_GRAINS_S', ' grains/s, '),
    ('S_GROUP', 'GROUP'),
    ('S_GUARD_TRIPS', 'guard trips'),
    ('S_GUARD_TRIPS_DROPOUTS', 'guard trips / dropouts'),
    ('S_HAS_NO_STEPS_TURN_ALGORITHM', 'has no steps. Turn ALGORITHM'),
    ('S_HELD', 'held: '),
    ('S_HELD_NOTES_PLAY_ONE_AFTER_ANOTHER', 'held notes play one after another'),
    ('S_HOLD', 'hold'),
    ('S_HOLD_A_KEY_OCT_SPLITS_OCT_MERGES', 'hold a key, OCT+ splits, OCT- merges'),
    ('S_HOLD_A_KEY_TO_THROW_AN_EFFECT', 'hold a key to throw an effect'),
    ('S_HOLD_A_KEY_TO_WEAVE_ITS_TRACK', 'hold a key to weave its track'),
    ('S_HOLD_A_STEP', 'HOLD A STEP'),
    ('S_HOLD_A_STEP_SEQ_FOR_THE_POOL_WHITE_STEPS', 'hold a step + SEQ for the pool|WHITE steps on or off'),
    ('S_HOME_BACK', 'HOME back'),
    ('S_HOME_REC_UNDO', 'HOME+REC undo'),
    ('S_IGNORE', 'ignore'),
    ('S_INSERTED', 'INSERTED'),
    ('S_IN_UNISON', 'in unison'),
    ('S_IN_USE_NOW', 'in use now'),
    ('S_IS_A_KIT_SO_IT_HAS_NO_NOTES', ' is a kit, so it has no notes'),
    ('S_JUMP', 'jump'),
    ('S_KEPT_AS', 'KEPT AS'),
    ('S_KEYS', 'KEYS'),
    ('S_KEYS_CHOOSE_CHORD_SEQ_EXIT', 'KEYS choose chord|SEQ exit'),
    ('S_KEYS_PLAY_SEQ_EDIT_STEPS', 'KEYS play|SEQ edit steps'),
    ('S_FREE_PLAY', 'FREE PLAY'),
    ('S_KEYS_CHOOSE_NOTES_OCT_SHIFT_OCTAVE', 'KEYS choose notes|OCT shift octave'),
    ('S_KEYS_CHOOSE_NOTES_SEQ_EXIT', 'KEYS choose notes|SEQ exit'),
    ('S_KEYS_CHOOSE_SOUND', 'KEYS choose sound'),
    ('S_KEYS_CHORD', 'KEYS chord'),
    ('S_KEYS_HOLD_NOTES_TO_ARPEGGIATE', 'KEYS hold notes to arpeggiate'),
    ('S_KEYS_HOLD_TO_THROW_REC_HOLD_TO_RECORD', 'KEYS hold to throw|REC hold to record'),
    ('S_KEYS_MUTED', ' keys muted: '),
    ('S_KEYS_PLAY', 'KEYS play'),
    ('S_KEYS_PLAY_2', '|KEYS play'),
    ('S_KEYS_PLAY_3', 'KEYS play '),
    ('S_KEYS_PLAY_NORMALLY', 'keys play normally'),
    ('S_KEYS_PLAY_REC_HOLD_TO_RECORD', 'KEYS play|REC hold to record'),
    ('S_KEYS_RECORD_REC_STOP', 'KEYS record|REC stop'),
    ('S_HEARD_ON', 'heard on'),
    ('S_KEYS_WRITE_OCT_MOVE_REC_OCT_CLEAR_REC_DO', 'KEYS write|OCT move|REC+OCT clear|REC done'),
    ('S_KEY_STRUM_THE_CHORD_KEYS_TOGETHER_SET_CH', 'KEY strum the chord|KEYS together set chord'),
    ('S_KEY_TRACKING_ON', 'key tracking on'),
    ('S_KIT_2', 'kit'),
    ('S_KIT_FILTER', 'KIT FILTER'),
    ('S_KIT_FILTER_LOW_CUT_COMPRESSION_DRIVE_HI', 'kit filter: low cut, compression, drive, high cut'),
    ('S_KITS_PLAY_SOUNDS_NOT_NOTES_SO_THEY_HAVE_NO', 'Kits play sounds, not notes, so they have no player.'),
    ('S_KIT_SAVED', 'KIT SAVED'),
    ('S_KIT_SOUND', 'KIT SOUND'),
    ('S_KNOBS_LOCK_SELECT_PAGE_SEL_HOLD_AND_TURN', 'KNOBS lock|SELECT page|SEL hold and turn to clear'),
    ('S_KNOBS_RECORD_MOTION_KEYS_NOTES_PLAY_KEEP', 'KNOBS record motion|KEYS notes|PLAY keep recording'),
    ('S_KNOBS_SET_LOCKS_SEL_HOLD_AND_TURN_TO_CLE', 'KNOBS set locks|SEL hold and turn to clear'),
    ('S_KNOBS_SET_UP_RECORDING_KEYS_RECORD_PLAY', 'KNOBS set up recording|KEYS record|PLAY keep recording'),
    ('S_KNOBS_SET_UP_RECORDING_PLAY_RECORD', 'KNOBS set up recording|PLAY record'),
    ('S_KNOB_1_3_TRICK_KNOB_2_4_VALUE_SELECT_PLAYER', 'KNOB 1 3 trick|KNOB 2 4 value|SELECT chance, player'),
    ('S_KNOB_1_3_TRICK_KNOB_2_4_VALUE_SELECT_CHANCE', 'KNOB 1 3 trick|KNOB 2 4 value|SELECT chance'),
    ('S_KNOB_2_4_EACH_TRICK_S_CHANCE_SELECT_PAGE', "KNOB 2 4 each trick's chance|SELECT page"),
    ('S_7_TRICK_CHANCES_IN_USE', '7 trick chances in use'),
    ('S_KNOB_1_CHOOSE_A_MOD_PATTERN', 'KNOB 1 choose a MOD pattern'),
    ('S_KNOB_4_SET_STEP_VALUE_SEL_CLEAR_IT', 'KNOB 4 set step value|SEL clear it'),
    ('S_LANES_FULL', 'LANES FULL'),
    ('S_LANE_ADDED', 'LANE ADDED'),
    ('S_LATCH_ON', 'latch on'),
    ('S_LEARN', 'LEARN'),
    ('S_LEFT', 'left '),
    ('S_LENGTH', 'LENGTH'),
    ('S_LET_GO_TO_CLOSE_THE_HELP', 'let go to close the help'),
    ('S_LET_GO_TO_SET_LENGTH_KNOBS_BOTH_STEPS', 'let go to set length|KNOBS both steps'),
    ('S_LFO_OFF', 'LFO off'),
    ('S_LFO_OFF_2', 'LFO OFF'),
    ('S_LFO_ON', 'LFO ON'),
    ('S_LIST', 'LIST'),
    ('S_LIST_2', ' list. '),
    ('S_LOADED', 'LOADED'),
    ('S_LOAD_A_SAMPLE_ON_THE_SAMPLES_PAGE', 'load a sample on the samples page'),
    ('S_LOCKS', 'locks'),
    ('S_LOCKS_CLEARED', 'LOCKS CLEARED'),
    ('S_LOCKS_FULL', 'LOCKS FULL'),
    ('S_LOOKING_2', 'LOOKING'),
    ('S_LOOKING_FOR_DEVICES', 'looking for devices...'),
    ('S_LOOKING_FOR_MIDI_DEVICES', 'looking for MIDI devices...'),
    ('S_LOOPING', 'LOOPING'),
    ('S_LOOPING_INTO_SLOT', 'looping into slot '),
    ('S_LOSE_UNSAVED_CHANGES', 'LOSE UNSAVED CHANGES?'),
    ('S_MELODIC', ' (melodic)'),
    ('S_MELODIC_2', 'melodic'),
    ('S_MEMORY_FULL_SO_IT_S_SILENT', "memory full, so it's silent"),
    ('S_MENU', ', menu'),
    ('S_MINUS', 'minus '),
    ('S_MINUS_2', ' minus '),
    ('S_MOD', 'MOD'),
    ('S_MOD_NONE', 'MOD>none'),
    ('S_MUTED', 'MUTED'),
    ('S_MUTED_2', 'muted: '),
    ('S_NEED_2_SLICES', 'need 2 slices'),
    ('S_NEW_PROJECT', 'NEW PROJECT'),
    ('S_NEW_PROJECT_2', 'NEW PROJECT?'),
    ('S_NEW_PROJECT_IN_PROJ', 'NEW PROJECT '),
    ('S_NEW_SCENE', 'NEW SCENE'),
    ('S_NEW_SOUNDS_ON_T2_TO_T8', 'NEW SOUNDS ON T2 TO T8?'),
    ('S_NEXT_BAR', 'next bar'),
    ('S_NEXT_P', '>next P'),
    ('S_NEXT_S', '>next S'),
    ('S_NONE', 'none'),
    ('S_NONE_FOUND_TURN_ON_PAIRING', 'none found. Turn on pairing'),
    ('S_NONE_FOUND_YET_IS_IT_ON', 'none found yet. Is it on?'),
    ('S_NOT', 'not '),
    ('S_NOTES', 'notes: '),
    ('S_NOTES_2', 'notes'),
    ('S_NOTES_AND_LOCKS', 'notes and locks'),
    ('S_NOTHING_COPIED', 'nothing copied'),
    ('S_NOTHING_HERE', 'nothing here'),
    ('S_NOTHING_TO_CLEAR', 'NOTHING TO CLEAR'),
    ('S_NOTHING_TO_MOVE', 'NOTHING TO MOVE'),
    ('S_NOTHING_TO_REDO', 'NOTHING TO REDO'),
    ('S_NOTHING_TO_RESET', 'NOTHING TO RESET'),
    ('S_NOTHING_TO_UNDO', 'NOTHING TO UNDO'),
    ('S_NOTHING_WOVEN_INTO', 'Nothing woven into '),
    ('S_NOT_AVAILABLE', ', not available'),
    ('S_NOT_FILL', 'NOT FILL'),
    ('S_NOT_FOLLOWING', 'not following'),
    ('S_NOT_ON_THIS_STEP', 'NOT ON THIS STEP'),
    ('S_NOT_SAVED', 'not saved'),
    ('S_NOT_SAVED_2', 'NOT SAVED'),
    ('S_NO_ANSWER', 'no answer'),
    ('S_NO_AUTOMATION', 'NO AUTOMATION'),
    ('S_NO_BAR_HERE', 'NO BAR HERE'),
    ('S_LOOPING', 'LOOPING'),
    ('S_LOOP_BAR', 'LOOP BAR'),
    ('S_ONE_BAR', 'ONE BAR'),
    ('S_IT_LOOPS_ALREADY', 'it loops already'),
    ('S_NO_DEVICE', 'NO DEVICE'),
    ('S_NO_EFFECT_YET', 'NO EFFECT YET'),
    ('S_NO_EMPTY_PATTERN', 'NO EMPTY PATTERN'),
    ('S_NO_ENVELOPE', 'NO ENVELOPE'),
    ('S_NO_FILTER_PRESS_PRESET_TO_ADD_ONE', ': no filter. Press PRESETS to add one'),
    ('S_NO_FREE_SLOT', 'no free slot'),
    ('S_NO_KIT', 'NO KIT'),
    ('S_NO_KIT_FILTER_PRESS_PRESET_TO_ADD_ONE', 'No kit filter. Press PRESETS to add one'),
    ('S_NO_KNOB', 'NO KNOB'),
    ('S_NO_LANE', 'NO LANE'),
    ('S_NO_LANES', 'no lanes'),
    ('S_NO_LANES_ON_P', 'No lanes on P'),
    ('S_NO_LANES_YET', 'NO LANES YET'),
    ('S_NO_LANE_LEFT', 'NO LANE LEFT'),
    ('S_NO_MEMORY_2', 'NO MEMORY'),
    ('S_NO_MOD_PATTERN_HERE', 'No MOD pattern here'),
    ('S_NO_MOD_PATTERN_IN_THIS_SCENE', 'No MOD pattern in this scene'),
    ('S_NO_MOD_PATTERN_IN_THIS_SCENE_KNOB_1_PICK', 'no MOD pattern in this scene, knob 1 picks one'),
    ('S_NO_MOD_PATTERN_YET', 'NO MOD PATTERN YET'),
    ('S_NO_OCTAVES', 'NO OCTAVES'),
    ('S_NO_PLAYER', 'no player'),
    ('S_NO_PRESETS', 'NO PRESETS'),
    ('S_NO_ROOM', 'NO ROOM'),
    ('S_NO_SAMPLE', 'NO SAMPLE'),
    ('S_NO_SAMPLES', 'NO SAMPLES'),
    ('S_NO_SCENES_IN_THE_SONG_YET', 'No scenes in the song yet'),
    ('S_NO_SLOT_HERE', 'NO SLOT HERE'),
    ('S_NO_SONG', 'NO SONG'),
    ('S_NO_SOUND_MUTES', 'NO SOUND MUTES'),
    ('S_NO_TRANSPOSE', 'NO TRANSPOSE'),
    ('S_NO_WEAVE', 'no weave'),
    ('S_NO_WEAVES_YET_SET_ONE_UP_ON_A_TRACK_S_ARP', "No weaves yet. Set one up on a track's ARP."),
    ('S_N_16_BARS_AT_MOST', '16 bars at most'),
    ('S_N_17_TO_32', '17 to 32'),
    ('S_N_1ST_OF', '1st of '),
    ('S_N_1_TO_16', '1 to 16'),
    ('S_N_256_STEPS_AT_MOST', '256 steps at most'),
    ('S_N_2_BARS', '2 bars'),
    ('S_N_2_IN_1_OCT', '2 in 1 oct'),
    ('S_N_2_IN_3_OCT', '2 in 3 oct'),
    ('S_N_32_SLICES_IS_THE_LIMIT', '32 slices is the limit'),
    ('S_N_3RD_UP', '3rd up'),
    ('S_N_3_AND_4_MODULATE_THE_PAIR', '3 and 4 modulate the pair'),
    ('S_N_3_IN_1_OCT', '3 in 1 oct'),
    ('S_N_3_IN_3_OCT', '3 in 3 oct'),
    ('S_N_4_BARS', '4 bars'),
    ('S_N_4_IN_1_OCT', '4 in 1 oct'),
    ('S_N_4_IN_3_OCT', '4 in 3 oct'),
    ('S_N_4_NOTES_AT_MOST', '4 notes at most'),
    ('S_N_5TH_UP', '5th up'),
    ('S_N_5_IN_1_OCT', '5 in 1 oct'),
    ('S_N_5_IN_3_OCT', '5 in 3 oct'),
    ('S_N_64_KEEPS_A_BAND_FLAT', '64 keeps a band flat'),
    ('S_N_64_SLOTS_AT_MOST', '64 slots at most'),
    ('S_N_6_IN_1_OCT', '6 in 1 oct'),
    ('S_N_909_CYMBALS', '909 cymbals'),
    ('S_N_96_LOCKS_AND_LANES_AT_MOST', '96 locks and lanes at most'),
    ('S_OCTAVE', 'OCTAVE'),
    ('S_OCTAVE_DOWN', 'OCTAVE DOWN'),
    ('S_OCTAVE_UP', 'OCTAVE UP'),
    ('S_OCT_MOVE_BLACK_ADD_SOUND_ARP_TRICKS_EDIT', 'OCT move|BLACK add sound|ARP tricks|EDIT ENV FX LFO lock'),
    ('S_OCT_MOVE_WHITE_LENGTH_ARP_TRICKS_EDIT_EN', 'OCT move|WHITE length|ARP tricks|EDIT ENV FX LFO lock|SEQ notes'),
    ('S_OCT_UP', 'oct up'),
    ('S_OFF', 'off'),
    ('S_OLD_FORMAT', 'OLD FORMAT'),
    ('S_ON', 'on '),
    ('S_ONE_CHORD_AT_A_TIME_WITH_A_TAIL', 'one chord at a time, with a tail'),
    ('S_ONE_VOICE_EACH_NOTE_FROM_SILENCE', 'one voice, each note from silence'),
    ('S_ONE_VOICE_EVERY_KEY_RESTARTS_IT', 'one voice, every key restarts it'),
    ('S_ONE_VOICE_HELD_KEYS_GLIDE', 'one voice, held keys glide'),
    ('S_ONE_VOICE_HELD_NOTES_SLIDE', 'one voice, held notes slide'),
    ('S_ONLY_3_KITS_PLAY', 'only 3 kits play'),
    ('S_ONLY_ON_THE_FIRST_FOUR_KITS', 'only on the first four kits'),
    ('S_ON_2', 'on'),
    ('S_ON_ALL_OF', 'on all of '),
    ('S_ON_A_KIT', 'on a kit'),
    ('S_ON_A_MIDI_TRACK', 'on a MIDI track'),
    ('S_ON_REINSTALL', 'on (reinstall)'),
    ('S_ON_THAT_KNOB', 'on that knob'),
    ('S_ON_THE_CARD', ' (on the card)'),
    ('S_ON_THE_CARD_2', 'on the card'),
    ('S_ON_THE_WHOLE_MIX', 'on the whole mix'),
    ('S_ON_THIS_TRACK', 'on this track'),
    ('S_OPEN', ' (open)'),
    ('S_OPS_1_AND_2_ONLY', 'ops 1 and 2 only'),
    ('S_OR_LEARN_ONE_FROM_A_KNOB', 'or learn one from a knob'),
    ('S_OR_TAP_ONE_FIRST', 'or tap one first'),
    ('S_OSC_1_WIDTH', 'osc 1 width'),
    ('S_OSC_2', 'osc 2 +'),
    ('S_OSC_2_2', 'osc 2 '),
    ('S_OSC_2_IN_UNISON', 'osc 2 in unison'),
    ('S_OSC_2_IS_OFF', 'osc 2 is off'),
    ('S_OSC_2_PITCH', 'osc 2 pitch'),
    ('S_OUT_OF_RANGE', 'OUT OF RANGE'),
    ('S_OWN_KEYS_AND_STEPS_SET_THE_CHORDS', 'own keys and steps set the chords.'),
    ('S_PAGE', ', page '),
    ('S_PAGE_2', ' page'),
    ('S_PASTED', 'PASTED'),
    ('S_PASTED_LOCKS_FULL', 'PASTED, LOCKS FULL'),
    ('S_PAST_THE_PATTERN_S_END', "past the pattern's end"),
    ('S_PATTERN', 'PATTERN'),
    ('S_PATTERN_2', 'pattern'),
    ('S_PEAK', '%, peak '),
    ('S_PEAK_2', ', peak '),
    ('S_PERCENT_GUARD_TRIPS', ' percent, guard trips '),
    ('S_PERCENT_VOICES', ' percent, voices '),
    ('S_PLAYING', 'playing'),
    ('S_PLAYS_NOTES_FROM_THE_POOL_AT_RANDOM', 'plays notes from the pool at random'),
    ('S_PLAYS_WOVEN', ' plays woven'),
    ('S_PLAY_A_KEY_ON_EDIT_FIRST', 'play a key on EDIT first'),
    ('S_PLAY_A_NOTE', 'Play a note'),
    ('S_PLAY_A_NOTE_TO_START', 'play a note to start'),
    ('S_PLAY_FROM_BAR', 'PLAY FROM BAR'),
    ('S_PLAY_SELECTED', 'play selected'),
    ('S_PLAY_TO_ADD_NOTES', 'play to add notes'),
    ('S_PLUCKED', 'plucked, '),
    ('S_POOL', 'POOL'),
    ('S_PRESET', '|PRESETS '),
    ('S_PRESET_2', 'PRESETS '),
    ('S_PRESET_3', 'PRESET'),
    ('S_PRESET_EFFECT', 'PRESETS effect'),
    ('S_PRESET_FILTER_TYPE_KEYS_PLAY', 'PRESETS filter type|KEYS play'),
    ('S_PRESET_NEXT_SOUND_EDIT_ALGO_ENGINE', 'PRESETS next sound|EDIT+ALGORITHM engine'),
    ('S_PRESET_SAVED', 'PRESET SAVED'),
    ('S_PRESET_TURN_ON_OR_OFF_KEYS_PLAY', 'PRESETS turn on or off|KEYS play'),
    ('S_PRESET_TYPE_BLACK_CHOOSE_SOUND', 'PRESETS type|BLACK choose sound'),
    ('S_PRESS_A_WHITE_KEY', 'press a white key'),
    ('S_PRESS_A_WHITE_KEY_TO_ADD_SCENE_17_32', 'Press a white key to add scene 17-32'),
    ('S_PRESS_A_WHITE_KEY_TO_ADD_SCENE_1_16', 'Press a white key to add scene 1-16'),
    ('S_PRESS_BLACK_KEYS_1_TO_8_TO_ROUTE_TRACKS', 'press black keys 1 to 8 to route tracks'),
    ('S_ONE_KEY_STRUMS_THE_CHORD_SEVERAL_SET_IT', 'one key strums the chord, several set it'),
    ('S_PRESS_REC_TO_STOP', 'press REC to stop'),
    ('S_PRESS_SELECT_FOR_WEAVE', 'Press SELECT for Weave.'),
    ('S_PRESS_SEL_TO_ADD_ONE', 'Press SEL to add one'),
    ('S_PRESS_SEL_TO_ADD_ONE_2', 'press SEL to add one'),
    ('S_PRESS_SEL_TO_CHOOSE_A_TARGET', 'press SEL to choose a target'),
    ('S_PRESS_SEL_TO_DISCONNECT', 'Press SEL to disconnect'),
    ('S_PRESS_WEAVE_S_WHITE_KEY', "press WEAVE's white key "),
    ('S_PROJECT', 'Project '),
    ('S_PULSE', 'pulse'),
    ('S_RAMP_DOWN', 'ramp down'),
    ('S_RAMP_UP', 'ramp up'),
    ('S_RANDOM', 'random'),
    ('S_RANDOMIZED', 'RANDOMIZED'),
    ('S_RANDOMIZE_KIT', 'RANDOMIZE KIT'),
    ('S_RANDOM_1', 'random 1'),
    ('S_RANDOM_2', 'random 2'),
    ('S_RATCHET', 'ratchet'),
    ('S_RECORDED', 'RECORDED'),
    ('S_RECORDING', 'RECORDING'),
    ('S_RECORDING_2', ', recording'),
    ('S_RECORD_OFF', 'RECORD OFF'),
    ('S_RAISE_TEMPO', 'RAISE TEMPO'),
    ('S_RECORD_SETTINGS', 'record settings'),
    ('S_REC_UNDO_PLAY_REDO_KNOBS_RESET', 'REC undo|PLAY redo|KNOBS reset'),
    ('S_REC_UNDO_PLAY_REDO_KNOB_2_FINE_LEN', 'REC undo|PLAY redo|KNOB 2 fine length'),
    ('S_REC_UNDO_PLAY_REDO_KNOB_1_FINE_TEMPO', 'REC undo|PLAY redo|KNOB 1 fine tempo'),
    ('S_REFUSED', 'refused'),
    ('S_RELATIVE', 'relative'),
    ('S_REMOVE', 'REMOVE '),
    ('S_REMOVED', 'REMOVED'),
    ('S_REMOVED_FROM_STEP', 'removed from step'),
    ('S_REMOVED_FROM_STEPS', 'removed from steps'),
    ('S_REMOVE_AN_FX', 'REMOVE AN FX'),
    ('S_REPLACE_KIT_K', 'REPLACE KIT K'),
    ('S_REPLACE_PROJECT', 'REPLACE PROJECT '),
    ('S_REPLACE_USER_PRESET', 'REPLACE USER PRESET '),
    ('S_RESET', 'RESET'),
    ('S_RESET_SLICE_1_FIRST', 'reset slice 1 first'),
    ('S_RESTART_WITH_IT_IN', 'restart with it in'),
    ('S_REVERSE', '% reverse'),
    ('S_RIGHT', 'right '),
    ('S_ROOT', ', root '),
    ('S_ROTATED', 'ROTATED'),
    ('S_SAMPLE_TOO_SHORT', 'SAMPLE TOO SHORT'),
    ('S_SAVED', 'SAVED'),
    ('S_SCENE', ' scene'),
    ('S_SCENES', ' scenes'),
    ('S_SCENES_2', 'SCENES'),
    ('S_SCENE_2', 'scene'),
    ('S_SCENE_3', ', scene '),
    ('S_SCENE_4', 'Scene '),
    ('S_SCRAMBLED', 'SCRAMBLED'),
    ('S_SEARCH_AGAIN', 'search again'),
    ('S_SECOND_CORE', 'second core'),
    ('S_SELECT_FILTER', 'SELECT filter'),
    ('S_SELECT_INSERT_2', 'SELECT insert 2'),
    ('S_SELECT_MORE_KNOBS', 'SELECT more knobs'),
    ('S_SELECT_PAGE', 'SELECT page'),
    ('S_SELECT_PAGE_ALGO_CHANGE_ENGINE', 'SELECT page|ALGORITHM change engine'),
    ('S_SELECT_SENDS', 'SELECT sends'),
    ('S_SELECT_TEMPO_PRESET_SCENE_KNOBS_RESET', 'SELECT tempo|PRESETS scene|KNOBS reset'),
    ('S_SELECT_TEMPO_PRESET_SCENE_KNOB_2_FINE_LEN', 'SELECT tempo|PRESETS scene|KNOB 2 fine length'),
    ('S_SELECT_TEMPO_PRESET_SCENE_KNOB_1_FINE_TE', 'SELECT tempo|PRESETS scene|KNOB 1 fine tempo'),
    ('S_SELECT_THROWS', 'SELECT throws'),
    ('S_SEL_ADD_A_LANE_SEL_THEN_TURN_A_KNOB_TO_L', 'SEL add a lane|SEL then turn a knob to learn'),
    ('S_SEL_CHOOSE_LANE_HOME_BACK', 'SEL choose lane|HOME back'),
    ('S_SEL_CONFIRM_HOME_BACK', 'SEL confirm|HOME back'),
    ('S_SEL_CONNECT_HOME_BACK', 'SEL connect|HOME back'),
    ('S_SEL_FILTER', '|SEL filter'),
    ('S_SEL_LOAD_REC_DELETE_HOME_BACK', 'SEL load|REC delete|HOME back'),
    ('S_SEL_OPEN_HOME_BACK', 'SEL open|HOME back'),
    ('S_SEL_SET_PUMP_AND_LEVEL_KEYS_PLAY', 'SEL pump, level|KEYS play'),
    ('S_SEL_SWITCH_HOME_BACK', 'SEL switch|HOME back'),
    ('S_SEL_YES_HOME_NO', 'SEL yes|HOME no'),
    ('S_SWITCH', ', switch'),
    ('S_SEMI_DOWN', 'semi down'),
    ('S_SEMI_UP', 'semi up'),
    ('S_SENDS_TO', ' sends to'),
    ('S_SEND_II', 'send 2'),
    ('S_SEND_I', 'send 1'),
    ('S_SEQ_TO_EXIT', 'SEQ to exit'),
    ('S_SET_EVEN_SLICES_TO_4', 'set EVEN SLICES to 4'),
    ('S_SET_UP_FX_I_AND_FX_II_ON_GLO', 'Set up FX 1 and FX 2 on GLO'),
    ('S_SET_WEAVE_ON_THE_ARP_PAGE', 'set Weave on the ARP page'),
    ('S_SHAPER_SHARPENS_THE_SQUARE', 'shaper sharpens the square'),
    ('S_SHARP', 'sharp, '),
    ('S_SHARP_2', ' sharp'),
    ('S_SHIFTED', 'SHIFTED'),
    ('S_SILENT', ' SILENT'),
    ('S_SIXTEENTHS_EACH', ' sixteenths each'),
    ('S_SLICES', ' slices'),
    ('S_SLICES_2', ' SLICES'),
    ('S_SLICES_IN_THE_WAY', 'slices in the way'),
    ('S_SLICE_1', 'slice 1'),
    ('S_SLICE_1_CAN_T_MOVE', "SLICE 1 CAN'T MOVE"),
    ('S_SLICE_TOO_SHORT', 'SLICE TOO SHORT'),
    ('S_SLOT', 'slot'),
    ('S_SMOOTH', 'smooth, '),
    ('S_SNAP_100', 'snap 100%'),
    ('S_SNAP_33', 'snap 33%'),
    ('S_SNAP_66', 'snap 66%'),
    ('S_SOLO_OFF', 'SOLO OFF'),
    ('S_SOME_LOCKS_LEFT_OUT', 'some locks left out'),
    ('S_SONG', 'song'),
    ('S_SONG_AND_SCENES', 'song and scenes'),
    ('S_SONG_FULL', 'SONG FULL'),
    ('S_SONG_SLOTS', 'song>slots '),
    ('S_SOUND_2', 'sound'),
    ('S_SPRING_IN', 'spring in'),
    ('S_SPRING_OUT', 'spring out'),
    ('S_STAY', 'stay'),
    ('S_STEP', ' step, '),
    ('S_STEPS', ' steps, '),
    ('S_STEPS_CLEARED', 'STEPS CLEARED'),
    ('S_STEPS_ON', 'steps on: '),
    ('S_STEP_2', 'step'),
    ('S_STEP_CLEARED', 'STEP CLEARED'),
    ('S_STEP_FULL', 'STEP FULL'),
    ('S_STEP_RECORD', 'STEP RECORD'),
    ('S_STEP_RECORD_2', ', step record'),
    ('S_STEP_VALUES', 'step values'),
    ('S_STOPPED', 'stopped'),
    ('S_STOP_FIRST', 'STOP FIRST'),
    ('S_STOP_RECORDING', 'STOP RECORDING'),
    ('S_SWEEP', ', sweep +'),
    ('S_AMP_ENV', ': amp envelope'),
    ('S_AMP_ENV_OWN_LEN', ': amp env, its own length'),
    ('S_S_FILTER', "'s filter"),
    ('S_S_INSERT_1', "'s insert 1"),
    ('S_S_KEYS', "'s sounds"),
    ('S_S_NOTES_SET_THE_CHORD', "'s notes set the chord."),
    ('S_S_PITCH', "'s pitch"),
    ('S_S_RHYTHM', "'s rhythm, "),
    ('S_T1_END', 'T1 end'),
    ('S_T2_TO_T8', 'T2 to T8'),
    ('S_TAP_A_KEY_TO_WEAVE_AGAIN_TO_STOP', 'tap a key to weave, again to stop'),
    ('S_TARGET', 'TARGET'),
    ('S_TEMPO', ', tempo '),
    ('S_TEMPO_2', 'Tempo '),
    ('S_THEN', ', then '),
    ('S_THEN_RECORDING', 'then recording'),
    ('S_THE_BRIGHTNESS_FALLS', 'the brightness falls'),
    ('S_THE_BRIGHTNESS_HOLDS', 'the brightness holds'),
    ('S_ENV_SHIFTS_IT', ', env shifts it'),
    ('S_ITS_ENV_CLOSES_IT', ', its envelope closes it'),
    ('S_ITS_ENV_OPENS_IT', ', its envelope opens it'),
    ('S_THE_MOST_PER_PATTERN', 'the most per pattern'),
    ('S_THE_PATTERNS_ARE_FULL', 'the patterns are full'),
    ('S_TAKES_NO_EFFECTS', ' takes no effects'),
    ('S_SET_EFFECTS_ON_T1_TO_T8', 'Set effects on T1 to T8'),
    ('S_THE_SHARED_LFO_IS_OFF', 'the shared LFO is off'),
    ('S_THIS_SCENE', 'this scene'),
    ('S_THIS_SOUND_S_LEVEL_BEFORE_MIX', "this sound's level, before Mix"),
    ('S_THREE_PROJECTS', 'THREE PROJECTS'),
    ('S_TONALITY', 'tonality'),
    ('S_TOO_MANY_DIFFERENT_HITS', 'too many different hits'),
    ('S_TOO_SHORT', 'TOO SHORT'),
    ('S_TO_SAVE', 'to save'),
    ('S_TO_SPLIT', 'to split'),
    ('S_TO_DELETE', 'to delete'),
    ('S_NOT_DELETED', 'NOT DELETED'),
    ('S_TO_SWITCH_PROJECTS', 'to switch projects'),
    ('S_TRACKS_THAT_FOLLOW', 'tracks that follow'),
    ('S_TRACKS_THAT_FOLLOW_THE_SOURCE_IN_COLOR', 'tracks that follow; the source in color'),
    ('S_TRANSPOSE', 'transpose'),
    ('S_TURN_ANY_KNOB_TO_LEARN_IT_SEL_LANES', 'turn any knob to learn it|SEL lanes'),
    ('S_TURN_A_KNOB', 'turn a knob'),
    ('S_TURN_A_KNOB_ON_ANY_PAGE', 'turn a knob on any page'),
    ('S_TURN_IT_ON_FIRST', 'turn it on first'),
    ('S_TURN_KNOB_1', 'turn KNOB 1'),
    ('S_TURN_KNOB_1_FOR_A_PATTERN', 'turn KNOB 1 for a pattern'),
    ('S_TURN_KNOB_1_TO_CHOOSE_A_SHAPE', 'turn KNOB 1 to choose a shape'),
    ('S_TURN_KNOB_1_TO_CHOOSE_ONE', 'Turn KNOB 1 to choose one'),
    ('S_TURN_THE_KNOB_YOU_WANT_TO_MOVE', 'Turn the knob you want to move'),
    ('S_TWO_OCTAVES_DOWN_SUB', 'two octaves down (sub)'),
    ('S_TWO_OCTAVES_UP', 'two octaves up'),
    ('S_TWO_PAIRS_SIDE_BY_SIDE', 'two pairs side by side'),
    ('S_UNMUTED', 'UNMUTED'),
    ('S_UNSAVED', 'unsaved'),
    ('S_UP_DOWN', 'up-down'),
    ('S_UP_TO_10_NOTES_AT_ONCE', 'up to 10 notes at once'),
    ('S_UP_TO_6_NOTES_AT_ONCE', 'up to 6 notes at once'),
    ('S_USE_KEYS_1_TO_3', 'use keys 1 to 3'),
    ('S_VALUES_ON', ', values on: '),
    ('S_VALUE_CLEARED', 'value cleared'),
    ('S_VELOCITY', 'velocity'),
    ('S_VERSION', 'version'),
    ('S_VOICES_SOUNDING', 'voices sounding '),
    ('S_WEAVES', 'weaves'),
    ('S_WEAVE_OFF', 'WEAVE OFF'),
    ('S_WEAVE_P', 'WEAVE P'),
    ('S_WEAVING_NOW', 'weaving now'),
    ('S_WET_ONLY', 'WET ONLY'),
    ('S_WHERE_IT_LEFT', 'where it left'),
    ('S_WHILE_HELD', 'while held'),
    ('S_WHITE_1_10_WEAVE_A_TRACK_REC_RECORD', 'WHITE 1-10 weave a track|REC record'),
    ('S_WHITE_ADD_A_VALUE_HOLD_TO_SET_IT_PRESET', 'WHITE add a value|hold to set it|PRESETS shape|OCT bar'),
    ('S_WHITE_ADD_SCENE_PLAY_SONG_OCT_1_16_17_32', 'WHITE add scene|PLAY song|OCT 1-16, 17-32'),
    ('S_WHITE_ADD_STEPS_ARP_TRICKS_EDIT_ENV_FX_L', 'WHITE add steps|ARP tricks|EDIT ENV FX LFO lock|SEQ notes'),
    ('S_WHITE_CUE_SCENE_AT_T1_END_BLACK_MUTE_ALG', 'WHITE cue scene at T1 end|BLACK mute|ALGORITHM track|OCT '),
    ('S_WHITE_CUE_SCENE_TAP_TWICE_TO_JUMP_BLACK', 'WHITE cue scene, tap twice to jump|BLACK mute|ALGORITHM track|OCT '),
    ('S_WHITE_MUTE_A_SOUND_LET_GO_TO_MUTE_THE_KI', 'WHITE mute a sound|let go to mute the kit'),
    ('S_WHITE_MUTE_A_SOUND_LET_GO_WHEN_DONE', 'WHITE mute a sound|let go when done'),
    ('S_WHITE_STEPS_BLACK_SOUND_OCT_BARS_SEQ_HOL', 'WHITE steps|BLACK sound|OCT bars|SEQ hold to choose sound'),
    ('S_WHITE_STEPS_BLACK_SOUND_SEQ_HOLD_TO_CHOO', 'WHITE steps|BLACK sound|SEQ hold to choose sound'),
    ('S_WHITE_STEPS_OCT_BARS_SEQ_HOLD_TO_CHOOSE', 'WHITE steps|OCT bars|SEQ hold to choose notes'),
    ('S_WHITE_STEPS_PLAY_PLAY_HOLD_A_BUTTON_FOR', 'WHITE steps|PLAY play|hold a button for help'),
    ('S_WHITE_STEPS_SEQ_HOLD_TO_CHOOSE_NOTES', 'WHITE steps|SEQ hold to choose notes'),
    ('S_WHITE_TAP_TO_ADD_AGAIN_TO_CLEAR', 'WHITE tap to add, again to clear'),
    ('S_TURN_FM_DECAY_UP_TO_MAKE_IT_FALL', 'turn FM DECAY up to make it fall'),
    ('S_WITH_FOLLOW_OFF_THE_CONDUCTOR_S', "With follow off, the conductor's"),
    ('S_WOVEN', 'WOVEN'),
    ('S_WOVEN_2', '>woven '),
    ('S_WOVEN_IN', 'WOVEN IN'),
    ('S_WOVEN_INTO', ' woven into '),
]

# Tier 1 (#if LOOM_CARD || FM1B_SD): SD-card build cold strings
STRS_CARD = [
    ('S_ALGO_CHANGE_SEL_BROWSE', 'ALGORITHM change|SEL browse'),
    ('S_ALL_2', ', all '),
    ('S_ALL_TRACKS_2', 'all tracks: '),
    ('S_ALL_TRACKS_3', 'all tracks '),
    ('S_AND_A_HALF_OF', ' and a half of '),
    ('S_A_SHORTER_FOLDER_NAME', 'a shorter folder name'),
    ('S_CAN_T_READ', "CAN'T READ"),
    ('S_CARD', ', card '),
    ('S_CARD_FILES', 'Card files, '),
    ('S_FLASH_FULL', 'FLASH FULL'),
    ('S_FOLDER', ', folder'),
    ('S_LOADING', 'loading '),
    ('S_NOTES_CUT_TRACK', 'notes cut: track '),
    ('S_NOTES_CUT_TRACK_2', ', notes cut: track '),
    ('S_NO_CARD', 'NO CARD'),
    ('S_NO_CARD_IN_THE_FM_1', 'no card in the FM-1'),
    ('S_NO_INSTRUMENT', 'no instrument'),
    ('S_NO_INSTRUMENTS', 'NO INSTRUMENTS'),
    ('S_NO_INSTRUMENT_LEFT', 'NO INSTRUMENT LEFT'),
    ('S_NO_REGIONS_LEFT', 'NO REGIONS LEFT'),
    ('S_NO_SLOT_LEFT', 'NO SLOT LEFT'),
    ('S_NO_WAVS_HERE', 'no WAVs here'),
    ('S_OF', ' of '),
    ('S_PLAYING_2', ', playing'),
    ('S_PREPARING', 'preparing '),
    ('S_PREPARING_SAMPLES', 'PREPARING SAMPLES'),
    ('S_PUT_SFZ_FILES_IN_SAMPLES_ON_THE_CARD', 'put .sfz files in /samples on the card'),
    ('S_PUT_THE_M_CARD_IN', 'put the m-card in'),
    ('S_PUT_WAVS_IN_SAMPLES_ON_THE_CARD', 'put WAVs in /samples on the card'),
    ('S_READING', 'reading'),
    ('S_READING_THE_CARD', 'Reading the card'),
    ('S_RECORD_SAMPLE', 'RECORD SAMPLE'),
    ('S_REGION', ' region'),
    ('S_REGIONS', ' regions'),
    ('S_RINGS', ', rings '),
    ('S_SEL_OPEN_HOME_UP', 'SEL open|HOME up'),
    ('S_SEL_TAKE_HOME_BACK', 'SEL take|HOME back'),
    ('S_SEL_TAKE_HOME_UP', 'SEL take|HOME up'),
    ('S_SORTING', 'sorting '),
    ('S_NO_SAMPLER', 'NO SAMPLER'),
    ('S_PUT_THE_SAMPLER_ON_THE_CARD', 'add it to the card'),
    ('S_IT_DIDN_T_START', "it didn't start"),
    ('S_SAMPLER', 'SAMPLER'),
    ('S_WAIT', 'WAIT'),
    ('S_A_SAMPLE_IS_LOADING', 'a sample is loading'),
    ('S_SET_CARD_TO_M_CARD', 'set CARD to m-card'),
    ('S_TOO_DEEP', 'TOO DEEP'),
    ('S_VELOCITY_2', ', velocity '),
]

# Tier 2 (#if FM1B_USB_HOST || FM1B_USB_DRIVE || LOOM_DIAG || defined(PLAT_HOST)): optional/host strings
STRS_OPT = [
    ('S_ALL', 'all'),
    ('S_ALL_EIGHT_USED', 'all eight used'),
    ('S_A_LOW_SPEED_DEVICE', 'a low-speed device'),
    ('S_BACK_2', 'BACK'),
    ('S_BAR', ' bar'),
    ('S_BARS', ' bars'),
    ('S_BAR_2', 'BAR'),
    ('S_BEAT', ' beat'),
    ('S_BEATS', ' beats'),
    ('S_BLACK_KEYS', 'black keys'),
    ('S_CO', 'CO'),
    ('S_CONNECTED', 'connected'),
    ('S_EMPTY', '?'),
    ('S_EMPTY_10', '>'),
    ('S_EMPTY_11', '<'),
    ('S_EMPTY_12', 'EMPTY'),
    ('S_EMPTY_13', ': '),
    ('S_EMPTY_2', '!'),
    ('S_EMPTY_3', ', '),
    ('S_EMPTY_6', '-'),
    ('S_EMPTY_7', '+'),
    ('S_EMPTY_9', ', +'),
    ('S_FILE', ' file'),
    ('S_FILES', ' files'),
    ('S_FILL', 'FILL'),
    ('S_FREE', 'free'),
    ('S_FX', 'fx'),
    ('S_FX_I', 'FX 1'),
    ('S_FX_II', 'FX 2'),
    ('S_HOST', 'host'),
    ('S_HP', 'HP '),
    ('S_I', 'i'),
    ('S_IN_USE', 'in use'),
    ('S_KEY', 'KEY'),
    ('S_KEYS_2', 'keys'),
    ('S_KIT', 'KIT'),
    ('S_KNOBS', 'knobs'),
    ('S_L', 'L'),
    ('S_LAST', 'LAST'),
    ('S_LOCKS_ONLY', 'locks only'),
    ('S_LOOKING', 'looking'),
    ('S_LOOP', 'loop'),
    ('S_LOST', 'lost'),
    ('S_LP', 'LP '),
    ('S_MASTER', 'master'),
    ('S_M_CARD', 'm-card'),
    ('S_NONE_ON_THAT_KNOB', 'none on that knob'),
    ('S_NOT_DETECTED', 'not detected'),
    ('S_NOT_MIDI_OR_A_DRIVE', 'not MIDI or a drive'),
    ('S_NOT_SUPPORTED', 'NOT SUPPORTED'),
    ('S_NO_COPY', 'no copy'),
    ('S_NO_MEMORY', 'no memory'),
    ('S_NO_USB_MIDI', 'NO USB MIDI'),
    ('S_N_0', '0'),
    ('S_N_17_32', '17-32'),
    ('S_N_1_16', '1-16'),
    ('S_N_5', '.5'),
    ('S_N_8_BARS', '8 bars'),
    ('S_OFF_2', ' off'),
    ('S_ON_3', ' on'),
    ('S_ON_A_COMPUTER', 'on a computer'),
    ('S_ON_THAT_DEVICE', 'on that device'),
    ('S_ON_THE_STEP', ' on the step'),
    ('S_PAIRED', 'paired'),
    ('S_PLUG_IN_A_DEVICE', 'plug in a device'),
    ('S_PRESETS', 'PRESETS'),
    ('S_R', 'R'),
    ('S_RAT', 'rat'),
    ('S_READY', 'ready'),
    ('S_REDO', 'REDO'),
    ('S_S', 's'),
    ('S_SEL', '|SEL '),
    ('S_SET_CARD_TO_USB_DRIVE', 'set CARD to USB drive'),
    ('S_SKIP', 'SKIP'),
    ('S_SLICE', 'slice '),
    ('S_SOFT', 'soft'),
    ('S_SOLO', 'SOLO'),
    ('S_SOLO_2', 'solo'),
    ('S_SOUND', 'SOUND'),
    ('S_STANDARD', 'standard'),
    ('S_STOP', 'stop'),
    ('S_SYNCED', 'synced'),
    ('S_TH', 'TH'),
    ('S_TP', 'TP'),
    ('S_UNDO', 'UNDO'),
    ('S_USB', 'USB'),
    ('S_USB_DRIVE', 'USB DRIVE'),
    ('S_USB_DRIVE_2', 'USB drive'),
    ('S_USB_HOST', 'USB HOST'),
    ('S_USB_MIDI', 'USB MIDI'),
    ('S_WHITE_KEYS', 'white keys'),
]


def train_bpe(raw_chunks):
    """Train 128-token BPE (codes 128..255) over printable 7-bit ASCII chunks, never crossing NUL."""
    seqs = []
    for ch in raw_chunks:
        for b in ch:
            assert b == 0 or 32 <= b < 127, f"BPE text must be printable 7-bit ASCII, got {b}"
        seqs.append(list(ch))
    pairs = []
    for tok in range(128, 256):
        cnt = collections.Counter()
        for s in seqs:
            for i in range(len(s) - 1):
                a, b = s[i], s[i + 1]
                if a != 0 and b != 0:
                    cnt[(a, b)] += 1
        if not cnt:
            break
        best_p, best_n = cnt.most_common(1)[0]
        if best_n <= 3:
            break
        pairs.append(best_p)
        a, b = best_p
        for s in seqs:
            nb, i, L = [], 0, len(s)
            while i < L:
                if i + 1 < L and s[i] == a and s[i + 1] == b:
                    nb.append(tok)
                    i += 2
                else:
                    nb.append(s[i])
                    i += 1
            s[:] = nb

    depth = {b: 0 for b in range(32, 127)}
    depth[0] = 0
    for idx, (a, b) in enumerate(pairs):
        depth[128 + idx] = 1 + max(depth[a], depth[b])
    return pairs, seqs, (max(depth.values()) if pairs else 0)


def lz_encode_segment(bpe_seqs, out, is_plain, search_floor, allow_suffix=True):
    """Append bpe_seqs into out[] using optimal-DP non-recursive LZ2 (1..29: len 3..6, dist 1..1856)
    and LZ3 (30..31: len 4..19, dist 1..8192), plus free suffix-sharing for single-NUL strings."""
    offs = []
    # Map plain-suffix tuple -> start index in out (for exact suffix reuse before a NUL!)
    suffix_map = {}

    def register_suffixes(start_idx, tok_starts):
        # Register every token-boundary suffix of the just-emitted string (ends with 0 at len(out)-1)
        end_idx = len(out) - 1
        # Only register pure-plain suffix tails (fast & exact): walk back from end_idx - 1 while plain
        p = end_idx - 1
        tail = []
        while p >= start_idx and is_plain[p]:
            tail.append(out[p])
            key = tuple(reversed(tail))
            if key not in suffix_map:
                suffix_map[key] = p
            p -= 1

    # Seed suffix_map from any prior contiguous plain tails in out[search_floor:]
    if allow_suffix and search_floor < len(out):
        for i in range(search_floor, len(out)):
            if out[i] == 0:
                p = i - 1
                tail = []
                while p >= search_floor and is_plain[p]:
                    tail.append(out[p])
                    key = tuple(reversed(tail))
                    if key not in suffix_map:
                        suffix_map[key] = p
                    p -= 1

    for seq in bpe_seqs:
        # Check exact suffix share for single-NUL strings
        if allow_suffix and seq.count(0) == 1 and seq[-1] == 0:
            key = tuple(seq[:-1])
            if key and key in suffix_map:
                offs.append(suffix_map[key])
                continue
        start_pos = len(out)
        offs.append(start_pos)
        # Split on NUL (cards have 3 NUL-terminated fields)
        parts = []
        cur_p = []
        for b in seq:
            if b == 0:
                parts.append(cur_p)
                cur_p = []
            else:
                cur_p.append(b)
        for part in parts:
            L = len(part)
            if L == 0:
                out.append(0)
                is_plain.append(False)
                continue
            # Optimal DP over positions 0..L; matches reference out[search_floor:cur] ONLY
            # (within a single string, matches can also reference earlier plain bytes of the same string?
            # Wait: DP needs fixed match positions; referencing out[search_floor:base] is exact & still optimal!)
            base = len(out)
            # Precompute best match ending/starting at each i against out[search_floor:base]
            dp = [10**9] * (L + 1)
            choice = [None] * L
            dp[L] = 0
            # Build 3-byte hash index on plain positions in out[search_floor:base]
            idx3 = collections.defaultdict(list)
            for pos in range(search_floor, base - 2):
                if is_plain[pos] and is_plain[pos + 1] and is_plain[pos + 2]:
                    idx3[(out[pos], out[pos + 1], out[pos + 2])].append(pos)
            # Note: cur offset at step i depends on emitted bytes before i, so forward DP!
            # Forward DP with exact emitted byte count = len(out) + dp_fwd[i] is 100% exact for distance!
            dp_f = [10**9] * (L + 1)
            prev = [None] * (L + 1)
            dp_f[0] = 0
            for i in range(L):
                if dp_f[i] >= 10**9:
                    continue
                cur_abs = base + dp_f[i]
                # Option 1: literal byte
                if dp_f[i] + 1 < dp_f[i + 1]:
                    dp_f[i + 1] = dp_f[i] + 1
                    prev[i + 1] = (i, "lit", part[i])
                # Option 2: LZ2 / LZ3 match in out[search_floor:base]
                if i + 3 <= L:
                    cands = idx3.get((part[i], part[i + 1], part[i + 2]))
                    if cands:
                        # Scan newest-first so distances are smallest (favors LZ2!)
                        best_for_len = {}
                        for pos in reversed(cands):
                            d = cur_abs - pos
                            if d < 1 or d > 8192:
                                continue
                            ml = 3
                            max_ml = min(19, L - i, base - pos)
                            while ml < max_ml and is_plain[pos + ml] and out[pos + ml] == part[i + ml]:
                                ml += 1
                            # Consider every usable match length 3..ml
                            for l in range(3, ml + 1):
                                if l <= 6 and d <= 1856:
                                    cost = 2
                                    if l not in best_for_len or cost < best_for_len[l][0]:
                                        best_for_len[l] = (cost, "lz2", d, l)
                                elif l >= 4 and d <= 8192:
                                    cost = 3
                                    if l not in best_for_len or cost < best_for_len[l][0]:
                                        best_for_len[l] = (cost, "lz3", d, l)
                        for l, (cost, kind, d, _) in best_for_len.items():
                            if dp_f[i] + cost < dp_f[i + l]:
                                dp_f[i + l] = dp_f[i] + cost
                                prev[i + l] = (i, kind, d, l)
            # Reconstruct forward DP path
            ops = []
            k = L
            while k > 0:
                p = prev[k]
                ops.append(p)
                k = p[0]
            ops.reverse()
            for op in ops:
                if op[1] == "lit":
                    out.append(op[2])
                    is_plain.append(True)
                elif op[1] == "lz2":
                    d, l = op[2], op[3]
                    code = ((d - 1) << 2) | (l - 3)
                    c0 = 1 + (code >> 8)
                    c1 = code & 0xFF
                    assert 1 <= c0 <= 29
                    out.extend([c0, c1])
                    is_plain.extend([False, False])
                else:
                    d, l = op[2], op[3]
                    dm = d - 1
                    c0 = 30 + (dm >> 12)
                    c1 = dm & 0xFF
                    c2 = ((l - 4) << 4) | ((dm >> 8) & 0x0F)
                    assert 30 <= c0 <= 31
                    out.extend([c0, c1, c2])
                    is_plain.extend([False, False, False])
            out.append(0)
            is_plain.append(False)
            if allow_suffix:
                register_suffixes(base, None)
    return offs


def decode_c_replica(data, pairs, pos, n_nuls=1):
    """Exact replica of C bpe_next() for strict round-trip verification."""
    out = bytearray()
    for _ in range(n_nuls):
        rp, rn = 0, 0
        stk = []
        while True:
            if stk:
                c = stk.pop()
            elif rn:
                c = data[rp]
                rp += 1
                rn -= 1
            else:
                c = data[pos]
                pos += 1
                if c == 0:
                    out.append(0)
                    break
                if c < 32:
                    b1 = data[pos]
                    pos += 1
                    if c < 30:
                        k = ((c - 1) << 8) | b1
                        rn = 3 + (k & 3)
                        d = 1 + (k >> 2)
                        rp = pos - 2 - d
                    else:
                        b2 = data[pos]
                        pos += 1
                        rn = 4 + (b2 >> 4)
                        d = 1 + (b1 | ((b2 & 0x0F) << 8) | ((c - 30) << 12))
                        rp = pos - 3 - d
                    continue
            if c >= 128:
                a, b = pairs[c - 128]
                stk.append(b)
                stk.append(a)
            else:
                out.append(c)
    return bytes(out)


def header():
    card_chunks = [
        (title + "\0" + l1 + "\0" + (l2 or "") + "\0").encode("ascii")
        for _, _, title, l1, l2 in CARDS
    ]

    # Deduplicate strings into 3 tiers: Tier 0 (CORE), Tier 1 (CARD-only), Tier 2 (OPT/HOST-only)
    tier_uniq = [[], [], []]
    seen = {}  # s -> (tier, idx_in_tier)

    def intern(s, tier):
        if s in seen and not (tier == 2 and seen[s][0] == 1):
            return seen[s]
        ref = (tier, len(tier_uniq[tier]))
        if s not in seen:
            seen[s] = ref
        tier_uniq[tier].append(s)
        return ref

    act_refs = [intern(s, 0) for s in ACTIONS]
    act_proj_extra = [intern(f"PROJECT {n}", 1) for n in range(4, 17)]
    proj_split = ACTIONS.index("PROJECT 3") + 1
    abt_refs = [intern(s, 0) for s in ABOUT]
    core_refs = [(sym, intern(s, 0)) for sym, s in STRS_CORE]
    card_refs = [(sym, intern(s, 1)) for sym, s in STRS_CARD]
    opt_refs = [(sym, intern(s, 2)) for sym, s in STRS_OPT]
    act_drv_ref = intern(ACTION_USB_DRIVE, 2)

    # Sort single strings longest-first within each tier to maximize suffix sharing & LZ match quality!
    order = []
    inv_map = [{}, {}, {}]
    for t in range(3):
        idxs = sorted(range(len(tier_uniq[t])), key=lambda k: (-len(tier_uniq[t][k]), tier_uniq[t][k]))
        order.append(idxs)
        for new_i, old_i in enumerate(idxs):
            inv_map[t][old_i] = new_i

    t0_chunks = [(tier_uniq[0][k] + "\0").encode("ascii") for k in order[0]]
    t1_chunks = [(tier_uniq[1][k] + "\0").encode("ascii") for k in order[1]]
    t2_chunks = [(tier_uniq[2][k] + "\0").encode("ascii") for k in order[2]]

    all_raw = card_chunks + t0_chunks + t1_chunks + t2_chunks
    pairs, all_bpe, max_depth = train_bpe(all_raw)

    nc = len(card_chunks)
    n0 = len(t0_chunks)
    n1 = len(t1_chunks)
    card_bpe = all_bpe[:nc]
    t0_bpe = all_bpe[nc:nc + n0]
    t1_bpe = all_bpe[nc + n0:nc + n0 + n1]
    t2_bpe = all_bpe[nc + n0 + n1:]

    # Encode Tier 0 (CARDS + CORE): LZ within Tier 0
    out01, plain01 = [], []
    card_offs = lz_encode_segment(card_bpe, out01, plain01, 0, allow_suffix=False)
    t0_offs_ord = lz_encode_segment(t0_bpe, out01, plain01, 0, allow_suffix=True)
    t0_size = len(out01)

    # Encode Tier 1 (CARD-only): LZ across Tier 0 + Tier 1
    t1_offs_ord = lz_encode_segment(t1_bpe, out01, plain01, 0, allow_suffix=True)
    out0 = out01[:t0_size]
    out1 = out01[t0_size:]
    t1_size = len(out1)

    # Encode Tier 2 (OPT/HOST-only): self-contained LZ within Tier 2 (independent of whether Tier 1 is compiled in!)
    out2, plain2 = [], []
    t2_offs_ord = lz_encode_segment(t2_bpe, out2, plain2, 0, allow_suffix=True)
    t2_size = len(out2)

    assert t0_size + t1_size + t2_size < 65534, "BPE_TEXT exceeds uint16_t offset limit"

    # Strict round-trip verification across ALL build configurations (STD, CARD, T0+T2, ALL)!
    for cfg_name, blob, has1, has2 in [
        ("STD", out0, False, False),
        ("CARD", out0 + out1, True, False),
        ("T0+T2", out0 + out2, False, True),
        ("ALL", out0 + out1 + out2, True, True),
    ]:
        for ch, off in zip(card_chunks, card_offs):
            dec = decode_c_replica(blob, pairs, off, 3)
            assert dec == ch, f"{cfg_name} card mismatch: {dec!r} != {ch!r}"
        for ch, off in zip(t0_chunks, t0_offs_ord):
            dec = decode_c_replica(blob, pairs, off, 1)
            assert dec == ch, f"{cfg_name} t0 mismatch: {dec!r} != {ch!r}"
        if has1:
            for ch, off in zip(t1_chunks, t1_offs_ord):
                dec = decode_c_replica(blob, pairs, off, 1)
                assert dec == ch, f"{cfg_name} t1 mismatch: {dec!r} != {ch!r}"
        if has2:
            t2_base = t0_size + (t1_size if has1 else 0)
            for ch, rel in zip(t2_chunks, t2_offs_ord):
                dec = decode_c_replica(blob, pairs, t2_base + rel, 1)
                assert dec == ch, f"{cfg_name} t2 mismatch: {dec!r} != {ch!r}"

    def ref_expr(ref):
        t, old_i = ref
        new_i = inv_map[t][old_i]
        if t == 0:
            return f"{t0_offs_ord[new_i]}u"
        if t == 1:
            return f"{t1_offs_ord[new_i]}u"
        return f"(BPE_T2_BASE + {t2_offs_ord[new_i]}u)"

    max_card_raw = max(len(ch) for ch in card_chunks)
    max_str_raw = max((len(s) for t in range(3) for s in tier_uniq[t]), default=1)
    lines = [
        "/* SPDX-License-Identifier: MPL-2.0 */",
        "/* generated by tools/gen_cards.py: unified BPE+LZ help cards & cold UI/speech strings */",
        "#ifndef LOOM_BPE_H",
        "#define LOOM_BPE_H",
        f"#define CARD_BUF_MAX {max_card_raw + 1}",
        f"#define BPE_STR_MAX {max_str_raw}",
        f"#define BPE_STK_MAX {max_depth + 4}",
        "#if LOOM_CARD || FM1B_SD",
        f"#define BPE_T2_BASE {t0_size + t1_size}u",
        "#else",
        f"#define BPE_T2_BASE {t0_size}u",
        "#endif",
        f"static const uint8_t BPE_PAIR[{len(pairs)}][2] = {{",
    ]
    for i in range(0, len(pairs), 8):
        row = ", ".join(f"{{{a}, {b}}}" for a, b in pairs[i:i + 8])
        lines.append(f"    {row},")
    lines += [
        "};",
        "static const uint8_t BPE_TEXT[] = {",
    ]
    for i in range(0, len(out0), 24):
        lines.append("    " + ", ".join(str(b) for b in out0[i:i + 24]) + ",")
    if out1:
        lines.append("#if LOOM_CARD || FM1B_SD")
        for i in range(0, len(out1), 24):
            lines.append("    " + ", ".join(str(b) for b in out1[i:i + 24]) + ",")
        lines.append("#endif")
    if out2:
        lines.append("#if FM1B_USB_HOST || FM1B_USB_DRIVE || LOOM_DIAG || defined(PLAT_HOST)")
        for i in range(0, len(out2), 24):
            lines.append("    " + ", ".join(str(b) for b in out2[i:i + 24]) + ",")
        lines.append("#endif")
    lines += [
        "};",
        "static const uint16_t ACTION_NAME_OFF[] = {",
    ]
    for i in range(0, proj_split, 16):
        lines.append("    " + ", ".join(ref_expr(r) for r in act_refs[i:min(i + 16, proj_split)]) + ",")
    lines += [
        "#if NPROJ == 16",
        "    " + ", ".join(ref_expr(r) for r in act_proj_extra) + ",",
        "#endif",
    ]
    for i in range(proj_split, len(act_refs), 16):
        lines.append("    " + ", ".join(ref_expr(r) for r in act_refs[i:i + 16]) + ",")
    lines += [
        "#if FM1B_USB_DRIVE",
        f"    {ref_expr(act_drv_ref)},",
        "#endif",
        "#if FM1B_MAPPS",
        f"    {ref_expr(dict(card_refs)['S_RECORD_SAMPLE'])},",
        "#endif",
        "};",
        "static const uint16_t ABOUT_OFF[] = {",
        "    " + ", ".join(ref_expr(r) for r in abt_refs) + ",",
        "};",
    ]
    for sym, r in core_refs:
        lines.append(f"#define {sym} {ref_expr(r)}")
    if card_refs:
        lines.append("#if LOOM_CARD || FM1B_SD")
        for sym, r in card_refs:
            lines.append(f"#define {sym} {ref_expr(r)}")
        lines.append("#endif")
    if opt_refs:
        lines.append("#if FM1B_USB_HOST || FM1B_USB_DRIVE || LOOM_DIAG || defined(PLAT_HOST)")
        for sym, r in opt_refs:
            lines.append(f"#define {sym} {ref_expr(r)}")
        lines.append("#endif")
    lines += [
        "#endif /* LOOM_BPE_H */",
        "#ifdef LOOM_CARDS_TABLE",
        "static const struct { uint64_t pages; uint16_t off; uint8_t btn; } CARD[] = {",
    ]
    for (btn, pages, title, _, _), off in zip(CARDS, card_offs):
        lines.append(f"    {{{pages}, {off}u, {btn}}}, /* {title} */")
    lines += [
        "};",
        "#endif /* LOOM_CARDS_TABLE */",
    ]
    return "\n".join(lines) + "\n"


def main(out):
    p = Path(out)
    text = header()
    if not p.exists() or p.read_text() != text:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)


if __name__ == "__main__":
    main(sys.argv[1])
