# Transitions: handoff, 2026-12-03

Four features for scene changes, ideas the user liked in a private prototype and wants in LOOM-8 ("yes, i like them
all"). Nothing is built here yet. This is the brief for a new session: design each one against LOOM-8's code, discuss
the design with the user, then build on a branch off `main`, one feature at a time, each tested and committed.

## Why

A track's identity lives as much in its changes as in its loops: the snare roll into the drop, the kick that drops
out, the riser, the echo thrown into the break. LOOM-8 has scenes, a song, chances, A:B cycles and throws, but nothing
that knows a change is coming, and no way to hear a change again without replaying the scene before it. Research
(2026-12-03) found fills tied to changes elsewhere (Yamaha arrangers' Auto Fill-In, the Digitakt II's LAST condition,
the Deluge's fill clips) and looping across a change by hand in DAWs and the Octatrack, but no box that loops just the
change for editing.

## The four, in the suggested order

1. **FILL and LAST step conditions.** Beside a step's chance and A:B cycles (KNOB 3, past 99 %), two more conditions:
   FILL plays the step only in the bar before a scene change (in the song, or a queued scene while playing), LAST only on
   the pattern's last loop before the change. They combine with a chance, so each change comes out a little different
   (the user: "fills able to be randomized somewhat to give that end variation"). Per drum sound too, as chances are.
   The sequencer must know a change is coming one bar ahead: the song's next scene, or a scene queued from HOME.
2. **Tape character on the delay.** Its read point wanders: a slow wow (~0.5 Hz), a flutter (~6 Hz, the other side a
   little out of step) and a filtered random drift, about +-1.5 ms in all at a ~300 ms delay, read with linear
   interpolation; each repeat darkens (the loop's low-pass and high-pass) and saturates. At the top of FEEDBACK it holds
   forever (feedback ~1.05 against the loop's filter loss, the saturator bounding it), and stopping lets it die away
   (cap the feedback at ~0.8 when stopped). The 2026-11-25 techno handoff already lists "evolving delays" as next: this
   is that. A known-good design: two half-rate int16 lines, ping-pong, one-pole low-pass 0.36 and high-pass 0.05 in the
   loop, a soft clip t * (27 + t^2) / (27 + 9 t^2) on write, the wander from rounded-triangle LFOs (cheap, no sinf).
3. **Loop a change.** Hold SEL and press PLAY on Arrange (or the song view) to loop the last 2, 4 or 8 bars before the
   chosen scene's change plus the first 2 bars after it, over and over, so the user edits fills, throws and sounds while
   hearing the change repeat. LOOM-8's version can be simple: playback restarts at the loop's start each pass (the "play
   from the bar on screen" path), tails cut, rather than reconstructing everything sounding at the jump. The lead-in
   (2 / 4 / 8 bars) on SEL's list; PLAY stops it; the header says it is looping. Edits are heard on the next pass.
4. **A riser placed against the change.** Filtered noise (a state-variable band-pass, its cutoff every 16 samples)
   rising evenly in dB (-40 to 0) and in pitch (250 Hz to 12 kHz) over LENGTH before the change, then a TAIL after it
   (CUT, 1/2 beat, 1 beat, 2 beats, 1 bar, 2 bars, 4 bars), falling evenly in dB to silence with the filter closing; its
   own REVERB send rising with it. Per change (per scene in the song). Heaviest of the four (a voice, per-change
   storage, UI): only after 1-3, and only if they were worth it.

## Constraints

- **Flash is nearly full.** Read the image size from the latest `./build.sh` against the slot (581,564 B on the normal
  slot; branch `room` / the bigger slot: check what `main` uses now, memory "loom-flash-full" and "loom-engine-plan").
  Measure each feature's cost; look for inlined math in cold code first if room runs out.
- **RAM:** check the build's figures before adding state; the delay lines exist already (no new buffers for 2).
- **CPU:** measure on the FM-1 with sound (memory "measure-with-sound"), the user's word first for every install
  (memory "flash-on-request", "fm1-device-coordination": the lock and the other sessions).
- **The user's techno project** is slot 1 ("techno", 130 BPM): never test on it (autosave). A change to the project or
  preset formats: check `main`'s format numbers and the OBJ_ list first (memory "flash-format-collisions").
- **Public repo:** the manual (docs/MANUAL.md, its plain-language rules) and release notes for each feature; never
  name private, unannounced work in commits, PRs or docs (memory "private-work-stays-private").
- Discuss each feature's design with the user before building it (memory "discuss-features-first").
