# LOOM-8 manual

LOOM-8 turns your M-VAVE FM-1 into a pocket groovebox: eight threads of sound on a 64-step loom.

Each track can play one of nine synths, a sample, a chopped-up break, a cloud of grains, a drum kit, or another
synth over MIDI.
Write patterns of up to 64 steps, then give any step a trick, or lock a knob to its own value there. Use the
conductor to lead the band through a chord progression, and hold a key to throw in a momentary effect while it
plays. Weave two patterns into a third: bar by bar, step by step, or with one's rhythm and the other's notes. Mix
it all with two send effects (the reverb's modes include the PlayStation's own reverbs) and a master section, and
arrange it into a song of up to thirty-two scenes.

LOOM-8 is made for one way of working. Write a short pattern, add a few tricks and weave it with another. Let the
conductor play a progression, and season it with throws while it plays. Then put your scenes in order.

To see it played first, watch the [LOOM-8 video](https://www.youtube.com/watch?v=d84QXnfulRE).

- [Quick start](#quick-start)
- [Cheat sheet](#cheat-sheet)
- [Getting around](#getting-around)
- [Steps](#steps)
- [Recording](#recording)
- [Sounds](#sounds)
- [Effects](#effects)
- [Players](#players)
- [Arrange, scenes and the song](#arrange-scenes-and-the-song)
- [The aux tracks](#the-aux-tracks)
- [Mix and master](#mix-and-master)
- [Saving](#saving)
- [Export a song](#export-a-song)
- [Page by page](#page-by-page)
- [Troubleshooting](#troubleshooting)
- [Screen reader](#screen-reader)

## Quick start

This quick start takes you from a blank project to a jam in ten minutes. Count the white keys 1 to 16 from the left, and the black
keys 1 to 11.

1. **A beat.** Turn **ALGORITHM** until the tag line says T1 kit, and press **SEQ**. Press black key 1 for the
   kick, then press white keys 1, 5, 9 and 13. Press black key 2 for the snare, then white keys 5 and 13. Press
   black key 3 for the hat, then every other white key. Press **PLAY**.

   <img src="img/screen-beat-playing.png" width="240" alt="Steps on T1 kit, playing: kick on 1, 5, 9 and 13, snare on 5 and 13, hats between; a tick for every sound on a step, the playhead lit" title="The beat playing">
2. **A bass line.** Turn **ALGORITHM** to T2, the bass. Hold **SEQ** and play a low note. While you hold **SEQ**,
   the keys play like a keyboard, and LOOM-8 remembers the note you played. Let go and press white keys 1, 4, 7
   and 11 to put it on those steps. Hold **SEQ** again, play another note, let go and press white key 14. Or tap
   **REC** and play the notes one after another, and each one lands on the next step. Press **EDIT** and turn
   **KNOB 1** while it plays to hear the shape change.

   <img src="img/screen-seq-held.png" width="240" alt="Steps on T2 with SEQ held: the keys play notes, and the line above the grid says the notes a step will write" title="SEQ held on Steps"> <img src="img/screen-step-record2.png" width="240" alt="Step record on T2: the red cursor on the next step after the notes written so far; the footer says KEYS write, OCT skip or back, REC+OCT clear, REC done" title="Step record">
3. **Tricks.** Still on T2, hold white key 7 and press **ARP**. Turn **KNOB 1** to ratchet and **KNOB 2** to 3,
   and step 7 plays three hits. Let go. Now hold white key 14, press **ARP**, turn **KNOB 1** to jump and **KNOB 2**
   to "fwd or back", and the pattern starts to wander. Last, hold white key 1, press **ARP** and turn **KNOB 1** to
   cycle step, so step 1 only plays every other time round.

   <img src="img/screen-trick.png" width="240" alt="Step 7 held with ARP: ratchet 3 on the step; the knob strip shows its two trick slots and their values" title="A trick on step 7">
4. **A chord track.** Turn **ALGORITHM** to T3. Press **EDIT** and turn **PRESETS** until you find a pad you
   like. Press **SEQ**, then hold **SEQ** and three keys together. Let go and press white key 1 to put the chord
   there. To make it last half the bar, hold white key 1 and press white key 8; a line under the cells shows how
   far it reaches. Now hold **SEQ** and three keys a little higher, let go and press white key 9. Each cell shows
   the name of its chord.

   <img src="img/screen-chords.png" width="240" alt="Steps on T3: a C chord on step 1 and a D minor on step 9, each named in its cell, with a bar under the steps they last" title="Two chords">
5. **The conductor.** Turn **ALGORITHM** to COND and press **EDIT**. This is the conductor. It sets the key for
   every melodic track, and it starts in C major. While the pattern plays, play an F, then a G, then a C, and the
   whole band follows you, in key. The lit key is the chord's root, the key that plays the chord now sounding,
   so you can see where the progression is. The same note in other octaves glows dimmer.

   To write a progression, press **SEQ**, turn **SELECT** to the Bar page and press black key 4, so each step
   lasts a beat. Go back to Steps. Hold **SEQ** and play a chord, then let go and press a step. Do the same for
   each chord; four steps make one bar. Or let T3's chords lead instead: press **EDIT**, turn **SELECT** to
   Follow and press black key 3.

   You can also have a track play the notes of the chord. On that track, press **SEL** and set FOLLOWS CONDUCTOR
   to **harmony**, and each note moves to the nearest note in the chord. With **degree**, each note's place in
   the scale picks a note of the chord instead.

   <img src="img/screen-conductor.png" width="240" alt="The conductor&#x27;s Engine page: C major, degree 0, the tracks that follow lit; knobs key, scale, keys to, snap" title="The conductor"> <img src="img/screen-conductor-follow.png" width="240" alt="The conductor&#x27;s Follow page: chords from T3, its box in its color among the tracks that follow; T3&#x27;s notes set the chord" title="Chords from a track">
6. **Throws.** Press **FX** and turn **SELECT** to the last page, Throws. Hold a key in the lower octave to throw
   an effect on the drums: F3 mutes them, G3 stutters them, A3 repeats, B3 echoes, C4 builds, D4 plays four on
   the floor and E4 jumbles them. The upper octave does the same to the melodic tracks. Let go and the pattern
   comes back.

   <img src="img/screen-throws.png" width="240" alt="The throws&#x27; page: the two octaves of the keyboard, drums below and melodic above, with the effect held lit" title="Throws">
7. **A scene.** Press **HOME**. White key 1 is the scene you're playing; press white key 2 to copy it into a new
   scene. Now change something. Mute the drums with black key 1, or go to T2's Steps and turn **KNOB 1** to P2 for
   a new pattern. Press white keys 1 and 2 to switch between your scenes. While it plays, the new scene waits for
   the next bar; press its key again to switch right away.

   <img src="img/screen-arrange.png" width="240" alt="Arrange: each track&#x27;s pattern with its playhead, scene 2 playing; knobs tempo, groove, amount, the track's pattern" title="Arrange">
8. **Save.** Press **SAVE**.

Next, hold a step to see its velocity, length, chance and pitch. Hold a step and press
**EDIT** to lock a knob on it. Press **ARP** on T2 and turn **KNOB 1** to arp. Press **GLO**, turn **SELECT** to
Master out and turn **KNOB 4** to make the mix pump while it plays. To find out what a button does, hold it for a
second.

## Cheat sheet

### The words

- **Track** (T1 to T8): one sound and its patterns. After T8 come the aux tracks: COND (the conductor), THROW (the
  throws), WEAVE, MOD (the lanes), FX I and FX II.
- **Pattern** (P1 to P8): a track's steps, up to 64 of them in four bars. Each track has eight patterns.
- **Step**: one cell of a pattern. It holds up to four notes (on a drum track, any of the eleven sounds), two
  tricks, a chance and parameter locks.
- **Trick**: something a step does as it plays, such as pulse, hold, ratchet, flam or jump. There are fifteen,
  and a step can have two: hold it and press ARP.
- **Lock**: a knob value that a step sets as it plays.
- **Lane**: a knob moved by the MOD track over many bars, with a value on the steps you choose. It moves from one
  value to the next in a shape (ramp, slow start, slow end, smooth), or steps.
- **Scene** (S1 to S32): which pattern each track plays, plus the mutes (a kit's individual sounds too) and the
  conductor's key.
- **Song**: a chain of scenes, each played for a number of bars.
- **Engine**: the way a track makes its sound. There are nine synths (knit, rayon, jacquard, bellows, tartan, cane,
  lace, voile and acid), three sample engines (sample, slice and tulle) and the kit, a drum synth.
- **Preset**: a sound to load. 169 come with LOOM-8, from seven to forty for each engine, and 64 are your own.
- **Player**: what the keys do on a track: arp, strum, hold or random.
- **Conductor**: an aux track that sets the key, scale and chords for the other tracks. It plays its own chords,
  or takes them from a track's notes.
- **Effect**: one of LOOM-8's eighteen effects (drive to reverb), in one list. Each track has two, Insert 1 and
  Insert 2; FX I and FX II are the send effects, and Master FX is on the whole mix.
- **Throw**: a momentary effect on the drums or the melodic tracks. Hold a key on FX's Throws page to play one.
- **Weave**: crossing one pattern with another as they play. They take turns by bars or steps, or one plays its
  rhythm with the other's notes. Set it up on the track's ARP pages, and play it on the WEAVE track.
- **Groove**: a feel for timing and velocity. Pick the type for the project, and set how much each track gets.
- **Pump**: everything but the drums ducks on each kick and swells back. Set it on Master out. A track's pump LFO
  does the same to just that track.

### How do I…

Count the white keys 1 to 16 from the left, and the black keys 1 to 11. "Hold **HOME** and press…" means keep
**HOME** down while you press the next thing.

| How do I… | Do this |
| --- | --- |
| pick a track | Turn **ALGORITHM** on any page. |
| write a beat | Press **SEQ**. On a drum track, black key 1 is the kick: press it, then white keys 1, 5, 9 and 13. Black key 2 is the snare. <!-- hint: press SEQ; black 1; white 1,5,9,13 --> |
| write a note | On Steps, hold **SEQ** and play the note. Let go and press a white key: the note goes on that step. <!-- hint: hold SEQ; white 3 --> |
| write a chord | On Steps, hold **SEQ** and hold the notes together. Let go and press a step. <!-- hint: hold SEQ; white 3,5,7 --> |
| pick a drum sound | On a drum track's Steps page or its **EDIT** pages, press its black key, or hold **SEQ** and press any key. <!-- hint: press SEQ; black 1 --> |
| see a step | On Steps, hold its white key. The knobs show its velocity, length, chance and pitch. <!-- hint: white 5 --> |
| make a note longer | Hold its step and press a later white key. A bar under the cells shows how far a note reaches. <!-- hint: white 1,5 --> |
| nudge a step | Hold its step and press **OCT−** or **OCT+**. <!-- hint: press OCT−, OCT+; white 5 --> |
| copy and paste | On Steps, press **SEL** and pick COPY PATTERN or COPY BAR. Where you want it, pick PASTE (turn **ALGORITHM** to "locks only" to paste just the locks). For one step, hold it, press **SEL** and pick COPY STEP; then hold another step, press **SEL** and pick PASTE STEP. |
| make a pattern twice as long | On Steps, press **SEL** and pick DOUBLE PATTERN. The pattern plays itself twice, so you can vary the second half. |
| change a step's note | Hold its step and turn **KNOB 4**. This works on a drum step too: its hits play higher or lower. <!-- hint: turn KNOB 4; white 5 --> |
| put a second sound on a drum step | Hold the step and press the sound's black key. <!-- hint: black 2; white 5 --> |
| take one note off a step | Hold the step, press **SEL**, pick the note and press **SEL**. <!-- hint: press SEL; white 5 --> |
| change a step's chord | Hold the step and tap **SEQ**, then play the chord (you can let go of the step). Tap **SEQ** again when you're done. <!-- hint: press SEQ; white 5 --> |
| add a trick | Hold the step and press **ARP**. **KNOB 1** picks the first trick (pulse, hold, ratchet, velocity, ramp up, ramp down, random, glide, bend, tonality, jump, cycle lock, cycle trick, cycle step, flam) and **KNOB 2** sets its value. **KNOB 3** and **KNOB 4** do the same for the second trick. Turn a trick back to "-" to remove it. <!-- hint: press ARP; turn KNOB 1, KNOB 2; white 5 --> |
| set a cycle's pattern | Keep turning its value past "random". The same cycles come round again, first as "not on the last pass", then as "only the first". |
| give a step a chance | Hold the step and turn **KNOB 3**. Past 99 %, the A:B cycles come next. <!-- hint: turn KNOB 3; white 5 --> |
| give one drum sound a chance or a trick | On a drum track, each sound on a step has its own chance and tricks. Hold the step, turn **PRESETS** to the sound (the header names it), then turn **KNOB 3** or press **ARP**. The step's other sounds keep theirs. <!-- hint: turn PRESETS, KNOB 3; white 5 --> |
| lock a knob on a step | Hold the step, press **EDIT**, **ENV**, **FX** or **LFO**, and turn a knob. To clear a lock, hold **SEL** and turn that knob. The step's **SEL** list also has CLEAR LOCKS. <!-- hint: press EDIT; turn KNOB 1; white 5 --> |
| open a filter over 32 bars | Turn **ALGORITHM** to MOD and press **SEQ**. Turn **KNOB 1** to P1 so the scene plays it. Press **SEL**, pick the track, page and knob (T2, Filter, cutoff) and ADD LANE. Turn **KNOB 3** to 16 (a bar a step) and **KNOB 2** to 32. Tap step 1, then hold step 29 (**OCT+** for its bar) and turn **KNOB 4** up. See [The MOD track](#the-mod-track). <!-- hint: turn ALGORITHM, KNOB 4; press SEQ, SEL; white 1 --> |
| move a knob on the MOD track by turning it | On the MOD track's Lanes page (with a MOD pattern picked on **KNOB 1**), press **SEL** and pick LEARN. Then turn the knob you mean, on any page: it becomes a new lane, and the Lanes page comes back. |
| clear a knob's automation | Hold **SEL** and turn the knob. This clears its motion and locks in the pattern (or, with steps held, only theirs). <!-- hint: hold SEL; turn KNOB 1 --> |
| see the next bar | Press **OCT+** on Steps. (While **SEQ** is held, **PRESETS** sets the track's sound, so you can try notes before you write them; the keys play at the octave **OCT** set on the sound pages.) <!-- hint: press OCT+ --> |
| move a whole pattern an octave | On Steps, hold **SEQ** and press **OCT−** or **OCT+**. Hold **HOME** and press **REC** to undo it. <!-- hint: hold SEQ; press OCT+ --> |
| transpose a pattern, or rotate it | On Steps, press **SEL** and pick SHIFT NOTES (semitones) or ROTATE (steps). Turn **ALGORITHM** for how far, such as +4 or L2, and press **SEL**. |
| play one bar of a long pattern, or jump about in it | Press **SEQ** and turn **SELECT** to the Bar page. Hold **SEQ** and press black key 1 to 4 to jump to that bar. Hold two of them to loop those bars, or tap one twice to loop that bar. <!-- hint: hold SEQ; black 1,2,3,4 --> |
| set the track scale | On Steps, turn **KNOB 3**. Or, on the Bar page of a synth track, press a black key: 1, 2, 3, 4, 5, 6, 8, 16 sixteenths a step, or black key 9 for half a sixteenth. <!-- hint: turn KNOB 3 --> |
| change the pattern | On Steps, turn **KNOB 1**. While it plays, the new pattern comes in at the next bar line. Until then, the knob reads NEXT 1>2 and the tag line says "next P2". |
| weave two patterns | On the track, press **ARP** and go to its last page, Weave. Press a black key for the track to weave in and a white key for its pattern; **KNOB 3** sets the rule. From then on, it plays woven. To bring it in by hand instead, set **KNOB 4** to "on WEAVE", then pick the WEAVE track with **ALGORITHM** and hold that track's white key. <!-- hint: press ARP; black 2; white 1; turn KNOB 3 --> |
| change the sound | Press **EDIT** and turn **PRESETS** to step through the engine's own sounds. A name like "BASS 3/11" tells you what the sound is for and where you are in the list. **SEL** changes the engine. |
| change the engine | Hold **EDIT** and turn **ALGORITHM**. The track loads the new engine's first sound. |
| edit a drum sound | On a drum track, press **EDIT** and press the sound's black key. The knobs are the model's own four. Turn **SELECT** for the model, random, pan and volume. Its **SEL** list has the play mode. <!-- hint: press EDIT; black 1 --> |
| shape one drum | On a drum track, press **ENV** and press the drum's black key to get its own attack, hold, decay and delay. Turn **SELECT** for its filter: **PRESETS** picks low-pass, high-pass or band-pass, and the knobs set cutoff, resonance, envelope and drive. <!-- hint: press ENV; black 1 --> |
| play a sample | On a drum track, set a key's model to sample. On a synth track, press **SEL** and set ENGINE to sample. The sample knob picks the sample. |
| load my own samples | Open <https://charlesvestal.github.io/fm1-loom/samples/> in Chrome or Edge with the FM-1 connected by USB. Add, replace, rename, reorder or remove samples, then press Send. They come after the factory samples, as user 1, user 2 ... |
| make a WAV of a song | Save a backup, then open it on <https://charlesvestal.github.io/fm1-loom/export/>, pick the project and its song or a scene, and press Export. |
| get the breaks back (0.7 on) | On the samples page, press Add the breaks, then Send. |
| chop a break | On a synth track, press **SEL** and set ENGINE to slice. Each key plays one slice of the break, with F3 playing the first. Write them on the steps in any order. To load your own break, run `tools/loom_samples.py load "amen.wav@2"` (here, a loop of 2 bars). |
| change the filter | Press **ENV** and turn **SELECT** to Filter. **PRESETS** changes the filter type. |
| put an effect on a track | Press **FX** for Insert 1 (turn **SELECT** once for Insert 2). **PRESETS** steps to the next effect, or press **SEL** and pick one from the list. The knobs set its three values and the mix. See [Effects](#effects). |
| use the send effects | Press **FX** and turn **SELECT** to Sends, the track's sends. FX I and FX II are **GLO**'s, after Mix (or pick them in Sends' **SEL** list): there **PRESETS** picks the effect and **KNOB 4** sets its return. |
| put an effect on the whole mix | Press **GLO** and turn **SELECT** to Master FX. **PRESETS** picks the effect, and **KNOB 4** sets the mix. |
| play | Press **PLAY**: every track starts from step 1. On Steps or Bar, hold **SEQ** and press **PLAY** to start from the bar on screen. |
| record live | Hold **REC** and press **PLAY**. Recording starts from step 1 straight away (after the count-in, if you set one). With COUNT on "first note", nothing moves until you play: your first note lands on step 1. |
| record while playing | While it plays, hold **REC** and play: it records for as long as you hold **REC**. Hold **REC** and press **PLAY** to keep recording on. |
| record a knob's motion | While it plays, on a sound page, hold **REC** and turn the knob. The motion is recorded for as long as you hold **REC**. |
| set the click, count-in, quantize | While stopped, hold **REC** and turn the knobs: CLICK, COUNT, QUANT and MODE (overdub or replace). |
| record step by step | While stopped, on Steps, tap **REC**. The red cursor starts after the last note. Each key (or chord) you play is written there, and the cursor moves on. **OCT+** skips a step and **OCT−** goes back. Hold **REC** and press **OCT+** to clear a step and move on, or **OCT−** to go back and clear one. Tap **REC** again to finish. |
| undo | Hold **HOME** and press **REC**. Hold **HOME** and press **PLAY** to redo. |
| set the tempo | Press **HOME** and turn **KNOB 1**. Hold **HOME** while you turn it for tenths. On any page, you can also hold **HOME** and turn **SELECT**. |
| use a throw | Press **FX** and turn **SELECT** to Throws. Hold a key: the lower octave works on the drums and the upper octave on the melodic tracks. Hold **REC** while it plays to record throws into the THROW track. <!-- hint: press FX; turn SELECT; white 1-16 --> |
| make a new scene | Press **HOME** and press an empty white key. It becomes a copy of the scene that is playing. **OCT+** puts scenes 17 to 32 on the white keys. <!-- hint: press HOME; white 2 --> |
| clear a scene | On Arrange, hold the scene's white key for about a second. LOOM-8 asks first. |
| switch scenes while playing | On Arrange, press the scene's white key, and it starts at the next bar. Press it again to switch at once. To wait for the end of T1's pattern instead, set SWITCH SCENES AT in the **SEL** list to "pattern end". <!-- hint: press HOME; white 2 --> |
| mute a track | On Mix, tap its black key: its sound goes off (its notes keep playing, so its reverb and echoes ring out), and the mute stays whatever scene plays. To take the track out of a scene's arrangement instead, press its black key on Arrange: its notes stop in that scene. <!-- hint: press GLO; black 1 --> |
| hear only a track's reverb and echoes | On Mix, hold **SEL** and tap the track's black key: wet only, its own sound off, its sends to FX I and FX II still on. Do it again, or tap the key, to have it back. <!-- hint: press GLO; black 1 --> |
| mute one drum sound | On Mix, hold the kit track's black key and press white keys 1 to 11: their sound goes off, in every scene. To mute a sound's notes in one scene, do the same on Arrange. <!-- hint: press GLO; black 1; white 1-11 --> |
| sweep the mix or the drums with a filter | Press **GLO** and turn **SELECT** to Master filter. Turn **KNOB 3** left for a low-pass on the whole mix, right for a high-pass; **KNOB 1** does the same to the drums alone, **KNOB 2** to the synths. In the middle, they're off. <!-- hint: press GLO; turn SELECT, KNOB 3 --> |
| make the whole mix pump with the kick | Press **GLO**, turn **SELECT** to Master out and turn **KNOB 4** (pump). **SEL** picks what drives it and how fast it swells back. <!-- hint: press GLO; turn SELECT, KNOB 4 --> |
| solo a track | On Mix, hold its black key (hold several to solo them together): the others are muted at the mixer. Let go and they come back. Tap it twice and the solo stays when you let go (also on other pages); tap any track's black key on Mix to end it. <!-- hint: press GLO; black 1 --> |
| sweep a few tracks together | Press **GLO** and turn **SELECT** to LFO, the shared LFO. The black keys pick the tracks, and **KNOB 4** picks what it moves. <!-- hint: press GLO; turn SELECT, KNOB 4; black 1,2,3 --> |
| play a progression | Turn **ALGORITHM** to COND and press **EDIT**. Play a chord, and every track that follows the conductor moves to it. To write it down, press **SEQ** and press a step to put the chord there. On the Bar page, set the scale to 4 so each step lasts a beat. <!-- hint: turn ALGORITHM; press EDIT; white 1,3,5 --> |
| let a track lead the chords | On COND, press **EDIT** and turn **SELECT** to Follow. Press the track's black key, and its notes set the chord for the others. A chord part or a bass line works well. Press the same key again to turn it off. <!-- hint: press EDIT; turn SELECT; black 3 --> |
| harmonize a track to the chords | Give the conductor some chords: play them on COND's keys, or let a track lead from its Follow page. Then go to the track you want to harmonize, press **SEL** and set FOLLOWS CONDUCTOR to harmony. Each of its notes snaps to the nearest note of the conductor's chord. With **degree**, each note's place in the scale picks a chord note instead. <!-- hint: press EDIT; press SEL; turn ALGORITHM --> |
| get new sounds for the band | Press **HOME**, press **SEL** and pick RANDOMIZE SOUNDS: T2 to T8 each get a random preset for their part. Press **SEL** for yes. |
| save | LOOM-8 saves by itself when it is stopped and quiet. **SAVE** saves at once. Hold **SAVE** and press white key 1 to 3 to save to that slot. <!-- hint: press SAVE --> |
| keep a sound | On a sound page, hold **SAVE** and press a white key. The sound becomes that user preset (U1 to U16; SAVE AS PRESET on the **SEL** list reaches U64). <!-- hint: hold SAVE; white 1 --> |
| add a preset pack | Open the site's Presets page in Chrome or Edge, connect, open the pack (or a Juno-106 or Prophet-5 bank), drag presets onto slots and press Send to the FM-1. |
| load a project | Press **GLO** and press **SEL**. The list starts with your three projects, each with its tempo and scenes. Pick one with **SELECT** and press **SEL** to load it. An empty slot starts a new project there, with its sounds picked at random. <!-- hint: press GLO, SEL; turn SELECT --> |
| listen on Bluetooth headphones | Put them in pairing mode. Press **GLO**, turn **SELECT** to Setup and press **SEL**. Turn **SELECT** to AUDIO DEVICE and press **SEL**. Turn **SELECT** to the headphones and press **SEL**. |

### The buttons

| Control | What it does |
| --- | --- |
| **PLAY** | Starts and stops. Every track starts from step 1. To start from the bar on screen instead, hold **SEQ** on Steps or Bar and press **PLAY**. If you change a track's scale or length, it stays in time with the others. On the Song page, it plays the song from the selected slot. Hold **REC** and press **PLAY** to record live. |
| **REC** | While it plays, hold **REC** to record for as long as you hold it. On a sound page, the knobs you turn are recorded too. While stopped, tap it to start step recording. Hold it while stopped (or on Steps) to set up recording with the knobs: click, count-in, quantize and mode. |
| **SEL** | Opens a list of this page's settings and actions. Hold a step and press it to see the step's notes. When LOOM-8 asks a question, **SEL** means yes. |
| **HOME** | Opens Arrange. On Arrange, it opens the Song page. Hold it as a shift key for buttons and knobs: undo and redo, the scenes on **PRESETS**, and a knob back to its default (on Arrange, **KNOB 1** sets the tempo in tenths). When LOOM-8 asks a question, **HOME** means no. |
| **SEQ** | Opens Steps; page 2 is Bar. On the MOD track, it opens Lanes. Hold it on Steps and the keys play the track and set what a step writes (**PRESETS** sets the track's sound, and **OCT** moves the whole pattern an octave). Hold it on Bar and black keys 1 to 4 jump to a bar or loop bars. Hold it on Steps or Bar and press **PLAY** to start from the bar on screen. |
| **EDIT** | Opens Engine. The pages go from the sound to how it plays. On most engines, page 2 is Play (mode, glide, bend and octave) and page 3 is Play 2 (low cut and volume). On rayon, tulle and acid, page 2 is Sub, with the engine's second set of knobs (on lace, Exciter; on tartan, Voices), and Play and Play 2 follow it. Rayon has its Ops page after Sub, tulle its Grain page and tartan its Morph page. A MIDI track, and a kit key whose model has eight knobs, have Engine 2. On knit, the pages are Engine, Osc 2, Mod, Levels, Play and Play 2. A sample track in a loop mode has its Loop page second. On a drum track, page 2 holds the key's model, random, pan and volume, and page 3 its sends. On the conductor, the pages are its key, the routing and Follow. |
| **ENV** | Opens Envelope, then Filter, then the filter's envelope (acid: Envelope and Filter only; a MIDI track has none). On a drum track: the key's Envelope (attack, hold, decay, delay) and Filter, then Kit env (delay, attack, random, length) and Kit filter. |
| **FX** | Opens Insert 1, the track's first effect, then Insert 2. Next come Sends, the track's sends to FX I and FX II, and Throws. The two send effects themselves are on **GLO**. |
| **LFO** | Opens LFO. Page 2 has the type's fourth and fifth knobs. |
| **ARP** | Opens Players. With the arp, page 2 has its second set of knobs and page 3 is hold. With random, page 2 has its randomization and page 3 the octaves. Weave is last. |
| **GLO** | Opens the page you had open last of its own (Mix at first; pressed on one of them, Mix). Turn **SELECT** for FX I, FX II, Master EQ, Master FX, Master filter, Master out, LFO (the shared LFO) and Setup. |
| **SAVE** | Saves. Hold it and press a white key to save to a slot, or to keep a sound. |
| **OCT−** / **OCT+** | Move the keys an octave. On Steps, they show the bar before or after (with **SEQ** held, they move the pattern an octave), and with a step held, they nudge it. In step record, they move the cursor. On Arrange and Song, they put scenes 1 to 16 or 17 to 32 on the white keys. |
| **SELECT** | Turns to a button's next page. In a list, it moves up and down. |
| **ALGORITHM** | Picks the track. On the MOD track's Lanes page, it picks the lane first. In a list, it changes the row's value. |
| **PRESETS** | Steps to the next item of whatever the page shows: a preset, a drum key, an effect (it stops at the list's first and last), a pattern, a drum sound, a scene. On the MOD track's Lanes page, it steps the lane to its next shape. |
| **KNOB 1–4** | Set the four values at the bottom of the screen. Hold **HOME** and turn one to put it back to its default (see below). |

Hold any button but **HOME** for a second, and a card explains it. The two lines at the bottom of the screen always say
what each control does on the page you're on.

**Back to the default.** Hold **HOME** and turn a knob, on a sound, effect or mix page, and it goes back to where it starts: a master
filter to off, a pan to the centre, an effect's knob to that effect's own starting value, a sound's knob to the
engine's, a master value to a new project's. The screen and the screen reader say it ("melodic off"). (Steps, Bar, Arrange, Song, Setup, the MOD pages and the
lists don't reset; there the knob turns as usual. On Arrange, **KNOB 1** keeps setting the tempo in tenths.) With a step held, **HOME** doesn't reset its locks: hold **SEL** and
turn the knob to clear them.

**The middle holds.** The master filters, a pan and a pitch that sit in the middle stop there as you turn through
it, and stay for a couple of clicks before going on, so a sweep can rest at off. A value sent over MIDI lands where
it says.

## Getting around

### The screen

From top to bottom, the screen has five parts.

<img src="img/screen-beat.png" width="240" alt="The Steps page stopped: the header with the page and tempo, the line of what a step press writes and the bars, the 16 cells, the tag line, the knob strip and the two hint lines" title="The Steps page">

- **The header** shows the page's button and name, then the tempo with the battery beside it. The battery turns
  red when it is low, and it shows a bolt while a computer powers the FM-1. A red dot appears while you record,
  and "unsaved" appears when the project has changes you haven't saved. On a track's pages, the track's pill comes
  first. A small meter before it shows what the track is playing right now, so you can tell its notes from the
  other tracks'. Messages and questions cover the header for a moment.
- **The middle** is the page itself.
- **The tag line** tells you where you are. It names the track and its engine, the pattern and the scene, such as
  "T3 knit › P2 › S1". The dots on the right show which of the button's pages you're on.
- **The knob strip** shows the names and values of the four knobs, each with a bar in the track's color. The
  knob you just turned shows in the text color.
- **The two bottom lines** tell you what the encoders and the keys do here.

The screen comes in three themes. Pick one with Setup's THEME knob. **tape deck** is warm brown-black with cream
text, **blueprint** is deep blue with white lines, and **b/w** is black with white text and red. A new FM-1 starts
in b/w.

Each instrument track has its own color in every theme. In b/w, T1 is pink, T2 teal, T3 yellow, T4 blue, T5
orange, T6 green, T7 violet and T8 tan. In tape deck, T1 is mustard, T2 rust, T3 olive, T4 teal, T5 blue, T6 plum,
T7 tan and T8 sage. Steps with notes show in the track's color, dimmed. Whatever is sounding right now shows in the
track's color at full brightness, such as the step playing, the scene playing or a meter. On Arrange and Mix,
every track keeps its color, so you can tell them apart at a glance. Cream (or white) outlines show what you are
touching: the held step, the cursor, the knob you turned. Red is used only for recording and for locks.

### Messages

Short messages cover the header for a moment. An **i** is news, and a **✓** means something is done. An arrow
means an undo or a redo. A **?** on red is a question, waiting for you to press **SEL** or **HOME**. A **!** means
LOOM-8 couldn't do something, and the message tells you why.

<img src="img/screen-card.png" width="240" alt="SEQ held alone for a second: a card explaining the Steps page; let go and nothing changes" title="A help card">

### The tracks

Turn **ALGORITHM** to pick a track. After T1 to T8 come COND (the conductor), THROW (the throws), WEAVE and MOD. On Mix,
**ALGORITHM** steps through the mixer strips instead: T1 to T8, then the effect returns FX I and FX II. On the
Engine, Play, Envelope, Filter, LFO and Players pages, the keys play the track you picked. On a drum track, the
black keys are the eleven drum keys. On a kit's **EDIT** pages the white keys are its steps (see [Kit](#kit)), and they
play the drums while **EDIT** is held or while you record. On FX I and FX II, the keys play the
instrument track you picked last, so you can hear the effect.

### The lights

**PLAY** is green while it plays and red while you record. **REC** lights while you record or while recording is
armed. **SAVE** lights when there is something to save, and the current page's button is lit. On Steps, the steps
with notes glow and the step playing is bright. On Arrange, the scenes in use glow and the one playing is bright.
On Arrange and Mix, a track's black key is lit while the track plays. It is bright for the selected track and dark
while the track is muted (on Arrange, its notes in the scene; on Mix, its sound at the mixer, or left out of a solo;
dim there while it is wet only). Setup's LIGHTS sets all this: on (as a new project starts) lights the keys and makes
the other buttons glow, keys lights only the keys, and off leaves them dark.

## Steps

Press **SEQ**. The main band shows one bar of the pattern as 16 cells, and the 16 white keys are those cells. The
top line shows what a key press writes. On a drum track, that's the sound shown. On a synth track, it's the
remembered notes, which are the last keys you held together on a play page. On the THROW track, it's the last
effect you played. The four squares on the right are the bars. Press **OCT−** or **OCT+** to see the previous or
next bar.

<img src="img/screen-step-held.png" width="240" alt="Step 13 held on T1: its velocity, length, chance and pitch on the knobs; the footer offers its length, its sounds, the nudge and the lock pages" title="A step held">

- **Hold SEQ and play keys** to choose what a step writes. The keys play the track, and the keys you hold
  together become the remembered notes, so you can write a chord. On a drum track, the key you play becomes the
  sound shown. While **SEQ** is down, **OCT−** and **OCT+** move the whole pattern an octave. On a synth track, **PRESETS**
  steps through the track's sounds, so you can try the notes before you write them. Letting go of **SEQ** changes
  nothing else.
- **Tap a white key** to put the remembered notes on that step, or to clear the step.
- **Hold a white key** to see the step. If you hold it longer than a tap, the step stays as it is. **KNOB 1** sets
  its velocity, and **KNOB 2** sets its length in steps. **KNOB 3** sets its chance. It goes from always, through
  a percentage, to the A:B cycles, which play on the A-th of every B times round. On a drum track, each sound on a
  step has its own velocity, chance, tricks and pitch, and the knobs show those of the sound named in the header. Pick
  the sound with its black key before you hold the step, or turn **PRESETS** while you hold it to go through the
  step's sounds. **KNOB 4** sets the step's pitch. On a synth track, its notes move by semitones, and a chord moves
  all together. On a drum track, it sets the pitch of the sound named in the header, up to 24 semitones from
  its key's pitch, so you can pitch the snare down without moving the clap on the same step. This is separate
  from the key's pitch knob and its locks. **OCT−** and **OCT+** nudge the step earlier
  or later.
- **Hold a step and tap a later white key** to stretch its note to that step. The length is set when you let go
  of that key. Turn **KNOB 2** to take it further, up to the pattern's whole length. It moves in quarter steps up
  to 16 steps, then in whole steps. A note held past the end of the pattern wraps around to the start. The bar
  under the cells shows how far the note reaches. An arrow marks where it carries on into another bar or comes in
  from one.
- **Hold several steps** to edit them all at once. Hold one, then press the others. Turn a knob, press a black
  key, or open a lock page or the tricks, and every held step changes. Each knob moves each step from its own
  value, and the knob strip shows the first step's. If you hold two steps and let go without editing anything,
  you stretch the note as above, so to edit a pair, turn a knob before you let go. A step earlier than the first,
  or a third step, is always added to the steps held.
- **Hold a step and press a black key** on a drum track to put that sound on the step, or take it off. With
  several steps held, it goes on all of them or off all of them.
- **Hold a step and press SEL** for a list of its notes. Pick one and press **SEL** to remove it. The list also
  has COPY STEP. Then hold another step (or several), and its list has PASTE STEP and PASTE LOCKS ONLY. PASTE STEP
  pastes the notes and locks. PASTE LOCKS ONLY pastes just the locks onto the notes already there.
- **Hold a step and press ARP** for its tricks (below).
- **Hold a step and tap SEQ** to play its chord in on a melodic track. The screen shows the keys with the step's
  notes lit. The keys you play together become the step's notes and replace what it held. Its length, tricks and
  locks stay. You can let go of the step, and it stays in this mode until you tap **SEQ** again. Meanwhile,
  **OCT−** and **OCT+** move the keys' octave.

### Tricks

Hold a step and press **ARP**. The knob strip shows the step's two tricks. **KNOB 1** picks the first trick and
**KNOB 2** sets its value, and **KNOB 3** and **KNOB 4** do the same for the second. Turn a trick back to "-" to
remove it. If you hold several steps, each turn changes them all the same way. Let go of the steps when you are
done.

On a drum track, each sound on the step has its own tricks, as it has its own chance. The knobs show the tricks
of the sound on screen. If you flam the snare, the kick on the same step still hits once, and you can ratchet the hat in
fours while the snare flams. On an empty drum step, the tricks belong to the step itself (a jump works there), and
a sound you add later plays them. When you take a sound off a step, it loses its own velocity, chance, tricks and
pitch there. If you put it back or record it again, it starts plain.

| # | Trick | Values: 1 to 9, then random |
| --- | --- | --- |
| 1 | pulse: plays the step again on the next steps | 1 to 9 times |
| 2 | hold: keeps the note going over the next steps | 1 to 9 steps |
| 3 | ratchet: retriggers the step | 1 to 9 hits |
| 4 | velocity | 4, 8, 16, 32, 64, 100, 112, 127, 0 |
| 5 | ramp up: the note climbs the scale each time round | 2 to 6 steps over one octave ("2 in 1 oct" .. "6 in 1 oct"), 2 to 5 over three ("2 in 3 oct" .. "5 in 3 oct"), random |
| 6 | ramp down | the same |
| 7 | random: a different note of the scale each time round | the same |
| 8 | glide: slides into the note | 10 % to 80 %, then off |
| 9 | bend | down-up, up-down, bumps, springs, fades, random 1 and 2 |
| 10 | tonality: how the step follows the conductor | ignore, transpose only, octave up, fifth up, third up, semi up, semi down, snap 33 %, 66 %, 100 % |
| 11 | jump: moves the playhead | to step 1, 5, 9, 13, forward, back, fwd or back, stay, align, random, then to step 17 .. 61 for longer patterns |
| 12 | cycle lock: the locks play every Nth time round | a cycle of 1 to 9 |
| 13 | cycle trick: the other trick plays every Nth time round | a cycle of 1 to 9 |
| 14 | cycle step: the step plays every Nth time round | a cycle of 1 to 9 |
| 15 | flam: a soft grace hit, then the step's own a moment later | 1 to 9 32nds of a step apart |

A step whose tonality is **ignore** follows nothing. Its notes stay as they are, whatever the conductor's chord,
and harmony leaves them alone too. For the three cycles, the value carries on past random. The same cycles come
round again, first playing every time but the last, then playing only the first time. A new trick starts at its
default: pulse and hold 4, ratchet 2, velocity 64, the ramps and random "5 in 1 oct", glide 40 %, bend down-up, tonality
fifth up, jump to 13, the cycles 2, and flam 4 32nds.

Pulse and hold keep time. The playhead keeps moving, the steps they cover give way to them, and the track carries
on where it would have been. On a drum track, only the sound with the trick gives way. The other sounds play
their steps as written, so a pulsed kick does not stop the hats.

On a drum track, a sound's chance and cycle step decide whether that sound plays. The other sounds on the step
play by their own. A few tricks move the whole track, so on a drum track they happen when their sound plays. A
jump moves the playhead, a bend bends the whole kit, and a cycle lock skips the step's locks. Ramp up, ramp down,
random, glide and tonality change notes, so they do nothing on a drum track. In a project saved before each sound
had its own, a drum step's chance and tricks stay shared by all its sounds until you give one of them its own.

A step's chance and its cycle step decide whether the step happens at all. When it doesn't, its tricks don't
happen either, and that includes a jump. A jump with a 25 % chance jumps about one time in four. A jump back, or
stay, starts the pattern round again, so the A:B cycles, the cycle tricks and the ramps keep counting inside the loop it
makes.

A cell shows its note, two notes one above the other, or the first note and how many more there are ("+2"). A
chord shows its name with its bass note underneath. If the name is too long for the cell, it is shortened: CM7
for maj7, C+ for aug, Co for dim, and Cs2 and Cs4 for the sus chords. If it is still too long (C#M7, Ebm7), the root
goes above its quality. An effect on the throw track shows three letters (PAN) above its group (drm or mel). On a
drum track, every sound on the step has a tick, and the tick of the sound shown is bright, so you can see the
whole beat while you edit one sound. A bar along the bottom of the cells shows how far a long note reaches, and an
arrow at its end means the note carries on. The tricks' letters sit at the bottom right. A percent sign marks a
chance, and a red dot marks locks. On a drum step, the percent sign means one of its sounds has a chance. The
letters show the tricks of the sound on screen, or of another sound when that one has none.

### Locks

Hold a step and press **EDIT**, **ENV**, **FX** or **LFO**. The knob strip becomes that module's four knobs for
the held step. Turn **SELECT** for the module's other pages. **ENV** has the envelope, the filter and the filter
envelope, and **FX** has Insert 1, Insert 2 and the sends. A knob shows "–" when the step has no lock on it, and locked
values show in red. Turn a knob to lock its value on the step, and let go of the step to go back. A lock lasts
until the next step that plays without one, and that step plays the knob's own value again.

To clear locks, hold **SEL** and turn a knob. This clears that knob's locks on the held steps. With no step held,
it clears the knob's motion and locks in the whole pattern. The held step's **SEL** list has CLEAR LOCKS, which
clears all of its locks (a drum step keeps its pitch). While you record, any knob you turn writes locks on the
steps as they play. Use the Bar page's SHAPE knob to turn a track's locks into a line, where each lock holds until
the next one and moves toward it.

<img src="img/screen-lock.png" width="240" alt="Step 1 held with ENV&#x27;s filter page: the cutoff locked at 481 Hz in red; the other knobs show a dash, unlocked" title="A lock">

### The Steps knobs and the Bar page

With no step held, **KNOB 1** picks the pattern (P1 to P8) and **KNOB 2** sets the length in steps. **KNOB 3** sets
the track scale, which is how many sixteenths a step takes, from 1/2 to 16. **KNOB 4** sets the track's groove
amount.

<img src="img/screen-list.png" width="240" alt="SEL on Steps: the pattern's actions (copy to empty, copy, clear, rotate, shift notes, double), then the bar's (copy, clear, duplicate)" title="The Steps list">

Turn **SELECT** for the Bar page. Its knobs set the quantize for live recording, the note length of new steps (as
a percentage of a step), the groove amount and the shape. The keys write steps just as on Steps. Hold a step for
its knobs, tricks and locks, and on a kit, use the black keys to pick and place its sounds. The box of the bar the
keys write to is outlined, and **OCT-** and **OCT+** move it. On a synth track, the black keys set the track scale.
Black keys 1 to 8 give 1, 2, 3, 4, 5, 6, 8 and 16 sixteenths a step, and black key 9 gives half a sixteenth.

Press **SEL** on either page for the actions. The pattern's actions come first, then the bar's, then the two pages'
knobs. A row with a ▸ is a choice. Turn **ALGORITHM** to pick it, and press **SEL** to do it.

- **COPY TO EMPTY** copies the pattern into the track's first empty pattern, with its locks, motion and loop. The
  row shows which pattern that is, such as P3. The track switches to the copy in the scene playing, and while it
  plays, the copy comes in at the next bar. Use this to make a variation. On **HOME**, press an empty scene key, and
  the new scene plays the same patterns. Then use COPY TO EMPTY on the tracks you want to change. The scene you
  started from keeps the original. Undo puts the scene back on the original.
- **COPY PATTERN** copies the pattern, and **PASTE** (pattern, or locks only) pastes it where you want it. The copy
  is read when you paste, and a kit's steps paste only onto a kit.
- **CLEAR** clears the notes, the locks, or both.
- **ROTATE** moves every step, with its notes and locks, along the pattern. Turn **ALGORITHM** to set how far, from
  L16 (16 steps to the left) to R16, and press **SEL** to do it. **SHIFT NOTES** moves every note up or down, from
  -24 to +24 semitones. It isn't there on a kit or THROW. Both keep the amount you set, and the list reopens on
  the row you used, so to do it again, press **SEL** twice.
- **DOUBLE PATTERN** makes the pattern twice as long, and it plays itself twice, locks included. A 16-step pattern
  becomes 32, so you can vary its second half.
- For the bar shown, there are **COPY BAR**, **PASTE** (the bar, or locks only), **CLEAR BAR**, which clears its
  notes and locks, and **DUPLICATE BAR**, which copies it into the next bar.

Every list opens on the row you used last, until you switch the FM-1 off.

On the Bar page, hold **SEQ** and press black keys 1 to 4, which stand for the pattern's bars. Press one key to
jump to that bar at the next bar line and play on from there. This releases any loop you had. Hold two keys to
loop that range of bars, or tap one key twice to loop that bar. The loop is saved with the pattern, for each track
and each pattern. Only the loop plays, so a bar you are editing comes round straight away. A bar under the boxes
marks the loop, and a small bracket marks a jump waiting for its bar line. Arrange draws the loop bright inside the
pattern's line, with the playhead repeating inside it. While stopped, the keys set the loop immediately. On the
other pages, holding SEQ still picks the notes a step writes.

### Weave

A weave crosses what a track plays with another pattern, live, while the song plays. Nothing is written. Set up a
weave on a track, and from then on that track plays woven. The other track plays as it was. Or keep the weave for
the WEAVE track and bring it in by hand.

**Set it up.** On a track, press **ARP** and turn **SELECT** to the last page, Weave. Press a black key to choose
the track to weave in. Keys 1 to 8 are the tracks, 9 is COND and 10 is THROW, and pressing the same key again sets
none. Then press a white key, 1 to 8, to choose its pattern. **KNOB 1** (FROM: the track), **KNOB 2** (PATTERN: its
pattern) and **KNOB 3** (RULE) set the same things. The page spells it out in words ("T1 P1 woven into T2 P1", "by
rhythm: T2 P1's rhythm, T1 P1's pitch"). Only the track you set it up on changes: T2 plays woven, and T1 plays as it
was. It draws a bar three ways: the track's own steps, the other pattern's
steps, and what plays, with each step in the color of the pattern it comes from. If a pattern is longer than a
bar, use **OCT+** and **OCT−** to go through its bars ("bar 2 of 4"). The last line tells you whether the weave
plays (on), or which WEAVE track key brings it in. The rules:

| Rule | What the track plays |
| --- | --- |
| bars | its own bars and the other pattern's in turn: its bar, the other's bar ... |
| steps | its own steps and the other's in turn |
| rhythm | its own rhythm, playing the other pattern's pitches in order, round and round |
| pitch | the other pattern's rhythm, playing this track's pitches |

Each pattern loops at its own length, and the turns count from the start, so a one-bar pattern woven by bars
plays its own bar, then the other's. A track can weave with any track. On a melodic track, a drum track's sounds
become notes on a ladder from C3: the kick is C3, the snare Eb3, the hat F3 and so on. A melody's notes become a
kit's sounds. The throw track weaves only with throws. The conductor weaves too, one progression with another.

**When it plays.** **KNOB 4** on the Weave page (PLAYS) sets when the weave plays. With **always**, the
default, it plays as soon as it is set up. With **on WEAVE**, it plays only while the WEAVE track's key for that
track is on, whether it's held, latched, or on its steps. While a weave set to **always** is on, the line above
the knobs names it beside the pattern, as in "P1 > woven T2 P5". Look there if some of a track's steps don't play.
In large type, the Steps page doesn't show this line, so press **EDIT** to see it.

**Play it.** For a weave set to PLAYS on WEAVE, turn **ALGORITHM** to WEAVE. White keys 1 to 10 are T1 to T8, COND
and THROW. Hold one, and that track weaves for as long as you hold it. The key lights, and so does its box on the
screen. Use **KNOB 1** (latch) to make one tap start a weave and the next tap stop it. Hold **REC** while it
plays, and the weaves you play are written onto the WEAVE track. Each one starts at the step where it began and
lasts as long as it lasted. The song then plays them back.

**The WEAVE track's steps.** On **SEQ**, its steps show the tracks they weave and, underneath, for how long. Tap a
step to put the tracks you last wove on it, and tap it again to clear it. Hold a step and press black keys 1 to 10
to choose its tracks, and press a later white key to set its end. **KNOB 1** picks its pattern, and each scene
keeps its own. **KNOB 2** sets its length, from 16 to 64 sixteenths, or the step's length with a step held.
**SEL** clears the pattern.

**Keep it.** The **SEL** list on the Weave page has KEEP AS PATTERN. It writes the weave into the track's first
empty pattern, so you can edit it like any other. To make variations, weave a pattern with a shifted copy of
itself: copy it, use ROTATE (turn **ALGORITHM** to how far), then weave it by steps. To make a riff, weave a drum pattern's rhythm with a
melody's notes.

<img src="img/screen-weave.png" width="240" alt="ARP's Weave page on T2: T2 weaves with T1, by rhythm: T2 P1's rhythm, T1 P1's pitch; rows for T2 P1's steps, T1 P1's, and what plays; on, it plays woven" title="A weave set up"> <img src="img/screen-woven.png" width="240" alt="The WEAVE track's page: ten boxes, T1 to T8, COND and THROW; T2's lit while its key is held, its weave T1 P1, rhythm" title="Weaving">

## Recording

- To record live, hold **REC** and press **PLAY**. Every track starts from step 1, and recording starts at once,
  after the count-in if you set one. The keys write steps as you play, quantized by QUANT, and a chord lands
  together on one step. Press **PLAY** to stop. With COUNT on "first note", the header shows "Play a note" and nothing
  moves until you play. That note lands on step 1, and everything runs from there.
- To record while it plays, hold **REC** and play. It records only while you hold **REC**. To keep recording on,
  hold **REC** and press **PLAY**. Press **REC** again to turn it off.
- While you record, any knob you turn on a sound page (Engine, Envelope, Filter, Insert 1, Sends, LFO ...) writes
  its motion onto the steps as locks as they play. To punch it in, hold **REC** while it plays and turn the knob.
  It records while you hold **REC**, and the keys record too.
- To record chords on the conductor, turn **ALGORITHM** to COND and record the same way. Each chord lands on the
  nearest step and replaces the chord that was there. On the Bar page, set the conductor's scale to 4, so that a
  step is a beat.
- To change the record settings, hold **REC** while stopped (or on Steps and Bar) and turn the knobs. CLICK is off,
  while recording, or on. COUNT is a count-in of off, 1 or 2 bars, or "first note", which waits for your first note.
  QUANT sets how far notes are pulled onto the steps. MODE is overdub, which adds to the pattern, or replace,
  which clears the steps the playhead passes as you record over them. Holding **REC** to turn them changes nothing
  else.
- To record step by step, tap **REC** while stopped. On Steps, the keys become a keyboard, and a red cursor marks
  the step they write, starting after the pattern's last note. Play a key, or several keys together, to write the
  step, and the cursor moves on when you let go. **OCT+** skips a step and **OCT−** goes back one, leaving them as
  they are. To clear steps, hold **REC** and press **OCT+** to clear the step and move on (a rest), or **OCT−** to go
  back and clear the step before, like backspace. On a drum track, the sound is added to the step. A MIDI keyboard (USB, Bluetooth or the jack) writes steps the same way
  when it plays the track on the screen, on the track's own channel or on 12 to 16. Notes held together make a
  chord, and the first note's velocity becomes the step's. The notes you hold on it are also what a step tap
  writes next, with no need to hold **SEQ**, and in chord mode they write the held step. Tap **REC** again to
  stop. Step recording works on the sound pages too,
  with a strip of the bar along the bottom of the screen.
- Throws you hold while you record are written into the THROW track's pattern.

<img src="img/screen-step-record.png" width="240" alt="REC tapped on Steps: the red cursor waits on the step after the last note" title="Step record armed">

Hold **HOME** and press **REC** to undo the last change, and hold **HOME** and press **PLAY** to redo it. There is
one level of undo, and it covers whatever changed last. That can be a pattern with its locks (including CLEAR
LOCKS), a track's sound (or T2 to T8 after RANDOMIZE SOUNDS), the master, or the song, scenes and weaves.

## Sounds

Press **EDIT**. The Engine page shows the track's engine and a picture of it. The picture moves as you turn the
knobs, and while the track plays it follows their motion and locks too. Below it are the four knobs, with values
from 00 to 99. Turn **PRESETS** to step to the engine's next sound. You get its factory presets first, then any
user presets you saved from it. The message tells you what the sound is for and where you are in the list, for
example "PAD 3/11". The roles are bass, lead, keys, pluck, bell, stab, brass, strings, pad, voice, chord, fx, drum
and loop, and a user preset shows "PRESET". Each engine's presets start from its plain sound and run through basses,
leads, keys, plucks and bells to pads. Most are dry. Pads, strings, voices and bells send to the reverb, and some
plucks and leads send to the delay. Press **SEL** for the list:

- PRESET picks a preset by name. ENGINE changes the engine and loads its first sound.
- SCRAMBLE gives you a random sound.
- The list also has SAVE AS PRESET and RESET SOUND. SAVE AS PRESET keeps the sound as one of your 64 user presets,
  U1 to U64: turn **ALGORITHM** to the slot and press **SEL**. If the slot holds a preset, LOOM-8 asks first. For
  U1 to U16 there's a shortcut: hold **SAVE** and press a white key.
- Use COPY SOUND, then PASTE SOUND on another track, to put the same sound there, just as loading a preset would.
  The track keeps its own level, pan, player and MIDI OUT. A synth's sound pastes onto a synth track, and a kit onto
  a kit track. Undo takes it back.
- FOLLOWS CONDUCTOR sets whether the track follows the conductor, and how: no, diatonic, transpose, harmony or
  degree. [Following the conductor](#following-the-conductor) shows what each one does to the same notes.

### Following the conductor

The conductor holds a key, a scale and a chord. When a track follows it, the track's notes move to match. Set how
they move with FOLLOWS CONDUCTOR on the track's **SEL** list. In these examples the conductor is in C major and plays
a D minor chord (D F A), and the track plays C E G. The keyboard in each row shows the notes you hear.

| Mode | What it does | C E G sounds as |
| --- | --- | --- |
| no | The track plays its own notes. | C E G <!-- roll: 0,4,7 --> |
| diatonic | Moves each note by the chord's degree (here 1), counted in steps of the scale. The notes stay in the scale. | D F A <!-- roll: 2,5,9 --> |
| transpose | Moves each note by the same number of semitones (here 2), whatever the scale. | D F♯ A <!-- roll: 2,6,9 --> |
| harmony | Moves each note to the nearest note in the chord. If two are equally near, it goes down. | D F F <!-- roll: 2,5,5 --> |
| degree | The note's place in the scale picks a note of the chord. The 1st degree gets the chord's 1st note, the 2nd gets its 2nd, and so on round the chord. You hear it in the octave nearest the note. | D A F <!-- roll: 2,9,5 --> |

You can hear the difference between the modes best with a note that is not in the scale. Take C♯ in C major, with
the same chord:

| Mode | What it does with C♯ | C♯ sounds as |
| --- | --- | --- |
| diatonic | Keeps it a semitone above C, the scale note it's nearest, and moves C up one step of the scale. | D♯ <!-- roll: 3 --> |
| diatonic, SNAP on | Moves it down to C first (when it's halfway, it goes down), then up one step of the scale. | D <!-- roll: 2 --> |
| transpose | Simply moves it up two semitones, so it can land outside the scale. | D♯ <!-- roll: 3 --> |
| harmony | Moves it to the nearest note in the chord. | D <!-- roll: 2 --> |
| degree | Moves it to C, the 1st degree, so it gets the chord's 1st note. | D <!-- roll: 2 --> |

Diatonic keeps the notes you play. At degree 0 a C♯ plays, records and plays back as C♯. To keep every note in the
scale instead, turn on SNAP, **KNOB 4** on the conductor's Engine page. It's off in a new project.

Harmony and degree need a chord. Until the conductor has played one, they behave like diatonic. A step whose
tonality is **ignore** follows nothing.

<img src="img/screen-engine.png" width="240" alt="The Engine page on T2: the engine, its picture, the preset name, and its four knobs from 00 to 99" title="The Engine page"> <img src="img/screen-play.png" width="240" alt="Play: voice mode, portamento, bend range and octave" title="The Play page">

| Engine | Knobs | Presets |
| --- | --- | --- |
| knit | wave, detune, voices, width | 40 |
| rayon | bright, ratio, edge, tine | 18 |
| jacquard | table, scan, bend, ripple | 11 |
| bellows | stops, pedal, rotor, rate | 9 |
| tartan | chord, spread, rotate, detune | 16 |
| cane | model, timbre, color, damp | 8 |
| lace | material, bright, damp, position | 14 |
| voile | model, timbre, color, breath | 7 |
| sample | sample, start, length, mode | 18 |
| slice | sample, slices, pitch, gate | 11 |
| tulle | sample, position, spray, scan | 9 |
| acid | wave, accent, slide, tune | 8 |
| kit | the model knobs of the key shown | |
| midi | eight knobs, each sending a CC | |

Rayon, tartan, lace, acid and tulle have a second set of knobs. To reach them, press **EDIT** and turn **SELECT** once:
the Sub page (on lace, Exciter; on tartan, Voices). Rayon, tartan and tulle have a third after it: Ops, Morph and
Grain. Knit has three more pages instead, Osc 2, Mod and Levels.

### Knit

<img src="img/screen-engine-knit.png" width="240" alt="Engine on T3 knit, the ribbon preset: two square waves of the unison drawn; knobs wave 50, detune 20, voices 2, width 63" title="Knit">

Knit is the everyday subtractive voice. Use it for basses, brass, strings, stabs and pads. **wave** sweeps from a
saw through a square to a narrow pulse. Put an LFO on it for PWM. **voices** stacks one to seven copies of that wave
in unison. **detune** spreads their pitches, finely at first and widely toward the end, and **width** spreads them
across the stereo field. With a single voice, **detune** gives a slow drift of the pitch instead.

Osc 2 adds one more copy of the wave. To set it up, press **EDIT** and turn **SELECT** once, to the Osc 2 page.
**interval** puts osc 2 up to 24 semitones above or below the note. **fine** tunes it by up to 50 cents either way,
without the drift or spread that detune brings. **detune** on the Engine page also tunes osc 2 up to 20 cents above
its interval, however many voices you have. For the classic sound of two oscillators beating, set the interval to 0
semitones and add a little detune. **wave** starts at same, where osc 2 plays osc 1's wave and follows an LFO on it.
Turn it to saw, square, pulse, triangle or sine to give osc 2 a wave of its own. **shape** sweeps osc 2 from a saw
through a square to a narrow pulse, as **wave** does for osc 1. It counts for saw, square and pulse, and turning
**wave** to one of them sets **shape** there.

Turn **SELECT** again for the Mod page, where osc 2 shapes osc 1 and the sub gets its wave. **sync** restarts osc 2
each time osc 1 starts a new cycle, so osc 2 always plays at osc 1's pitch and its interval changes its tone instead.
With **sync** on, set osc 2 to pulse in unison on the Osc 2 page for the SH-101's saw and pulse from one oscillator.
**sweep** lets the filter envelope raise osc 2's pitch, by up to 48 semitones at the envelope's peak. With **sync**
on, a sweep gives the classic sync lead. **cross** lets osc 2 move osc 1's frequency, for metallic and growling
tones. It works even when osc 2's level is 0, so you hear only its effect. **sub** picks the sub's wave: a sine or a
square an octave down, or a square or a narrow pulse two octaves down, like the SH-101's. At 0 and off, the four
knobs leave knit as it was. To hear the Mod page, try the presets sync lead, rubber bass, poly sync, cross growl and
step bleeps.

On the Mod page, the **SEL** list has two extras after the knobs. **OSC 1 LEVEL** turns osc 1 down, from 100% to 0,
so in a synced patch you hear only osc 2, or the two oscillators balance either way. **SWEEP TO** picks what
**sweep** moves: osc 2's pitch (as it always did) or osc 1's pulse width, so the filter envelope narrows the pulse as
a Prophet-5's Poly-Mod does. Both start where knit always was, so older projects and presets sound the same.

Turn **SELECT** once more for the Levels page. **osc 2** sets how loud osc 2 is, and 0 turns it off, so osc 2 sounds
only when this is above 0. **sub** sets how loud the sub is, and **noise** adds noise. **analog** makes knit behave
more like an analog synth. Each oscillator drifts slowly in pitch on its own, each note comes out a little different
in pitch, brightness and envelope, the edges of the wave get softer, and the sound saturates a little before the
filter. At 0, knit is exact. To hear what osc 2 does, try the presets fifth lead, pulse bass, chime keys and reed pad,
and for analog, warm poly, old strings and old lead. Knit's Play and Play 2 pages come last, after Levels, and Play 2
has the track's volume, as on the other engines.

Some of knit's presets come with an effect on Insert 2. The Juno-style ones (juno pad, juno brass, juno bass, juno
str) carry the juno chorus, and so do hoover, deep stab, liquid pad and rave stab. Dub chord carries a delay, rat stab
and noise burst the rat, hypnotic and dirty reese a phaser, neuro an autowah. Rumble is for techno: put it on its own
track and play a low note with each kick, and its rumble rings on under the beat.

A wide unison costs more than an ordinary voice, so knit plays at most six voices, or five when its unison is set
to seven. A new note beyond that takes over the oldest one.

### Rayon

<img src="img/screen-engine-rayon.png" width="240" alt="Engine on T3 rayon, the glass bell preset: the carrier's circle with the modulator turning on it; knobs bright 47, ratio 3.5:1, edge 00, tine 23" title="Rayon">

Rayon is FM synthesis in the DX style: a pair of operators, with an optional second pair. Use it for e-pianos, bells,
mallets and basses, and with the second pair for growls, clavs, digital leads and layered bells. **bright** sets how much
the modulator moves the carrier, and a soft note gets less. **ratio** sets the modulator's pitch relative to the
note. The left half of the knob gives a detuned 1:1 for slow beating. The right half gives ratios from 0.5:1 to 8:1,
including the inharmonic ones that make bells. **edge** feeds the modulator back into itself, which turns it from a
sine toward a saw. **tine** adds a high partial that you hear as the note is struck and that dies away within a
quarter of a second. The harder you play, the louder it is. This is an e-piano's bark.

On the Sub page, **fm decay** sets how fast the brightness falls from the start of the note, and 0 holds it. **fm hold**
sets how much brightness is left, and **keyscale** makes high notes less bright.

Turn **SELECT** once more for the Ops page, where ops 3 and 4 join the pair. **ops** picks how. At off, rayon is the
pair alone. On stack, ops 3 and 4 move the modulator, for denser and harsher sounds: growls, metal and digital leads.
On layer, they play as a second pair beside the first, such as a bell over a soft body. **ratio** sets op 3's pitch
relative to the note, from 0.5:1 to 16:1, with inharmonic ratios at the top of the knob. **depth** sets how much op 4
moves op 3, and op 3 the modulator on stack. It falls with the brightness. **feedback** feeds op 4 back into itself
for grit. To hear the Ops page, try the presets clav, growl bass, digital, grit brass, layer pad, metal hit and bell
layer.

### Jacquard and bellows

<img src="img/screen-engine-jacquard.png" width="240" alt="Engine on T3 jacquard, the spiral pad preset: the wave drawn; knobs table spiral, scan 39, bend 08, ripple 16" title="Jacquard"> <img src="img/screen-engine-bellows.png" width="240" alt="Engine on T3 bellows, the gospel preset: six drawbars, the 8-foot one lit, and the rotor; knobs stops 4, pedal 3, rotor 6, rate 7" title="Bellows">

**Jacquard** plays wavetables. **table** picks one of nine: shapes, nasal, grit, vocal, spiral, fold, octaves,
glass and chirp. **scan** moves through the table's frames, and **bend** bends the shape of the wave. **ripple**
wobbles the wave with a second oscillator, slowly at first and then as fast as the note itself.

**Your own wavetables.** Add wavetables on the samples page ("Add wavetables"), and **table** goes on past the nine:
U1, U2 and so on up to U16, by name ("U1 resonant"). Each is a WAV file:

- a **wavetable**: frames of 2048 samples back to back, as Serum and Vital save them (a `clm` chunk in the file may
  give another frame size), or
- a **single cycle**: the whole file one wave.

LOOM-8 keeps 16 frames, spread across the table, each 128 samples (128 bytes a frame, 2 KB a table), and smooths each
frame to the harmonics a 128-sample wave can hold. Wavetables live in the sample bank beside your samples: each takes
one of the 32 places your samples use, and room in the bank. From a computer: `tools/loom_samples.py load ...
wt:FILE.wav` (`wt:FILE.wav#8` keeps 8 frames).

**Bellows** is the organ, with six drawbars. Its four knobs go from 1 to 8. **stops** picks the registration:
transistor, combo, jazz, gospel, rock, theater, pipe or church. **pedal** adds the low 16' bar, and 1 leaves it out.
**rotor** sets how deeply the rotating speaker swirls, with none at 1, and **rate** sets how fast it turns.

### Tartan

**Tartan** is Chordism, the chord synth, as an engine. Each key plays a chord of four voices, and each voice has its
own wave, level and place in the stereo field. Use it for chord stabs, pads and keys from single notes. Its knobs:

| Knob | What it does |
| --- | --- |
| chord | Picks the chord: octaves, fifth, minor, min7, min9, min11, major, maj7, maj9, sus4, 6/9, min6, 10th, dom7, 7b9 or half-dim, or one of the two that follow the conductor, in key and conductor. |
| spread | Spreads the voicing: at 50 the chord as it is, lower closer, higher wider, in whole semitones. |
| rotate | Turns the chord's voices around, from 0 to 3, so the levels and places below fall on other notes. |
| detune | Detunes each voice a little more than the one before. |

The Voices page sets the sound of the four. **waves** picks their waves together: saws, sines, pulses, squares,
glass, harmonic, or one of the mixes. **shape** changes every wave: the sine folds, the triangle leans, the saw blends
with its octave, the pulses narrow, harmonic adds partials. **width** spreads the voices across the stereo field,
and **fm** lets the first voice bend the other three's phase, for bells and metal.

The Morph page moves the voices. **morph** picks how loud each voice is, from sixteen shapes (all equal, rising,
falling, the outer two, the inner two and so on), and **amount** sets how far. **pan** picks where each voice sits,
from sixteen patterns, and **sway** sweeps each voice's shape a quarter cycle apart, so the chord's color slowly
moves. The picture shows the chord: each voice at its place, as high as its note, as big as it is loud.

The last two chords follow the conductor. **in key** stacks the conductor's scale in thirds on each note you play:
in C major, D plays D minor 7, G plays G7, B plays B half-diminished, so every note's chord belongs to the key.
**conductor** plays the conductor's chord of the moment, voiced from your note up: whichever key you press, you hear
the song's chord at that height, and a chord you hold moves to the next one when the conductor changes. Until the
conductor has a chord, conductor plays as in key.

Tartan is a track like any other: follow the conductor to move its chords with the song, use the filter, envelopes,
LFO and players as usual, and send it to the effects. Each note is already a chord of four, so a tartan track plays
two at a time: the chord you play and the last one ringing out its release; a third takes over the oldest. Its presets are sixteen of Chordism's own, converted.

### Cane and voile

These two engines come from Mutable Instruments' Braids, Émilie Gillet's macro oscillator. Each one is a family of
Braids models, and **model** picks one. **timbre** and **color** are Braids' own two knobs, and what they do depends
on the model. The fourth knob is LOOM-8's own.

**Cane** plays the physical models. These are instruments built from their parts, such as a string, a tube or a bell.

<img src="img/screen-engine-cane.png" width="240" alt="Engine on T3 cane, the koto preset: the string drawn between its two ends; knobs model pluck, timbre 55, color 23, damp 43" title="Cane">

| Model | timbre | color |
| --- | --- | --- |
| pluck | how long the string rings | how wide the pluck is, from hollow to full |
| bow | how hard the bow presses | where it crosses the string |
| reed | how steady the breath is (less noise) | the tone of the body |
| flute | how breathy it is; high is clean | how hard it is blown |
| bell | how long it rings; at the top it never stops | how far apart the partials are pulled |
| drum | how long it rings | from tone to rattle |

**damp** darkens the sound. The pluck gets softer, the bridge or bore duller, and on the bell and the drum the
upper partials die first. The pluck and the strikes play once on each note. The bow and the breath start again on
each note, and when you play legato they carry on while the pitch moves. Cane plays at most five voices at once,
because each voice keeps its own strings and tubes in memory. A new note beyond that takes over the oldest one. If a
note is too low for the bow or the flute, you hear it an octave up.

**Voile** plays the voices.

<img src="img/screen-engine-voile.png" width="240" alt="Engine on T3 voile, the ooh choir preset: the voice's formants drawn as peaks; knobs model choir, timbre 78, color 23, breath 23" title="Voile">

| Model | timbre | color |
| --- | --- | --- |
| vosim | the first formant | the second formant |
| vowel | the vowel, through nine of them | shifts the formants |
| choir | the vowel: a, e, i, o, u | the singer, from bass to soprano |
| whisper | how sharp the two peaks are | how far the second peak is from the note |

**breath** is the noise in the voice. On vosim and choir, it is the air passing through. On vowel, it is the
consonant at the start of each note, from none to long. On whisper, it sets the balance of noise against a buzz.
Turn it all the way up for a pure whisper.

Most of these models cost about as much as any other voice, or less. Cane's bell, with its eleven partials, costs
about a third more.

### Lace

**Lace** is a resonator: a set of twelve tuned modes, the ways a bar, a bell, a bowl or a string rings. Something sets the
modes ringing, and each one dies away at its own speed. Use it for mallets, bells, singing bowls, plucked and bowed strings,
glass and gongs. Its knobs:

| Knob | What it does |
| --- | --- |
| material | Picks what rings: bar, marimba, church (a church bell, its hum two octaves under the note), glass, plate, string, wood, gong or bowl (a singing bowl, its modes in pairs that beat). |
| bright | Sets how loud the higher modes are, from dark to bright. |
| damp | Sets how fast the modes die away. The higher ones always die first. |
| position | Sets where it's struck, from near the end to the middle. Each spot leaves out different modes. |

The Exciter page sets what makes it ring. **exciter** picks a mallet (a strike on each note), noise (a breath, held
as long as the note) or a bow (a held, scraping drive that settles into a tone). **stretch** pulls the modes closer
together or further apart, from glassy to metallic. **spread** sends the modes across the stereo field, and
**hardness** sets how hard the mallet is, how bright the noise is or how hard the bow presses. Lace rings in the
release of the amp envelope, so its presets hold the sustain at the top and leave a long release.

The picture shows what rings, shaking as it sounds. The mallet, the breath or the bow sits where it's struck, so
turning **position** moves it. **bright** sends sparks off it, **damp** presses a felt pad on it, and **hardness**
gives the mallet a soft, fuzzy head or a small, hard one. Up to five lace notes
play at once across all tracks, and a sixth takes over the oldest. Each note keeps its modes in memory, and a
repeated note on a ringing voice strikes it again; after you change the preset, the next note starts on silent modes.
A note frees its voice once its modes have died away, so a long release doesn't hold one of the five. There are fourteen presets: lace, rosewood, kalimba, church bell,
glass harp, air glass, harp, bowed wire, steel plate, wood block, gong, storm bell, prayer bowl and rubbed bowl.

### Acid

**Acid** is a bass line machine after the TB-303. It is X0X's 303, which is Open303 with the Devilfish's extra
controls. It is the whole instrument, with its own filter, envelopes, accent and slide, so on an acid track the pages
hold the 303's knobs. Each Devilfish knob starts where the stock 303 has it.

| Page | Knobs |
| --- | --- |
| Engine | **wave** is saw or square. **accent** sets how hard an accented note hits. **slide** sets how long a slide takes, from 2 to 360 ms. **tune** is the 303's tuning, about a semitone and a half either way. |
| Envelope | **attack** sets how the filter opens on a plain note, from a snap to a swell (0.3 ms to 3 s). **decay** sets how long the filter takes to close (0.2 to 2 s). **acc dec** does the same for an accented note (30 ms to 3 s). **length** sets how long a held note takes to fade (30 ms to 3 s). |
| Filter | **cutoff** goes from 60 Hz to 2.4 kHz, before the envelope opens it. The top half is the stock 303's range, from 870 Hz. The bottom half goes darker than a 303 can, which stops at 314 Hz. **reso** is the resonance. **env mod** sets how far each note opens the filter. **low cut** sets how much bass stays in the resonance, from 350 down to 100 Hz. |
| Sub | **drive** and its **type**: off, soft or rat (a distortion pedal's clipping). **shaper** sets how square the square wave is. It works only with wave on square, and most of its change is in the bottom third of the knob. |

The picture on the Envelope page draws three seconds of the filter opening and closing. An accented note's curve is
drawn dimmer, and the held note's level is a line. An acid track has no filter envelope page, and its filter type is
the 303's own. It plays one note at a time, whatever the Play page's mode says.

Accents, slides and ties come from the steps:

- **Accent**: a step with a velocity of 112 or more. To set it, hold the step and turn **KNOB 1**. The "accent"
  groove adds velocity on the beats, which accents them.
- **Slide**: when a note is still held as the next one starts, it slides into it without a new attack. Make a step
  long enough to reach the next note (hold it and turn **KNOB 2**). Or give the next step the **glide** trick, which
  slides into it even after a short note. When you play live, keys held legato slide.
- **Tie**: a long step is one long note. A slide onto the same pitch also keeps the note going, so a held step
  followed by a step on the same note with **glide** sounds as one.

Two acid tracks can play at once. A third takes over the oldest one.

### Kit

A drum track has eleven keys, and you play them on the black keys. Each key has a drum model: kick, snare, hat,
clap, shaker, tambourine, string (a plucked string), conga, tom, fm or sample. It can also be one of the x models
(x kick, x snare, x hat, x clap, x tom, x rim, x fm, x noise), sophie, clang, or one of the 909 models (909 kick,
909 snare, 909 tom, 909 rim, 909 clap, 909 hat, 909 open, 909 ride, 909 crash). The kit is tuned to C: kick G1,
snare G3, low tom C3, high tom G3, conga C4, string C3, fm C5. To pick the key the knobs edit, press a black key or
turn **PRESETS**.

Three kit tracks can play at once, because each kit takes its own share of the FM-1's memory, even with only one
sound in use. If you make a fourth kit track, LOOM-8 tells you which track is silent (for example "T4 SILENT, only 3
kits play"), and that track's Engine page shows its pads faded behind "SILENT, only 3 kits play". It plays as soon
as one of the other kits becomes another engine.

The four knobs on the Engine page belong to the key's model:

<img src="img/screen-drum-engine.png" width="240" alt="Engine on T1 kit: the eleven keys as pads, the snare picked; its knobs pitch, length, wires, punch" title="A drum key&#x27;s knobs"> <img src="img/screen-drum-key.png" width="240" alt="The Sound page: the snare&#x27;s model, random, pan and volume" title="The Sound page"> <img src="img/screen-drum-envelope.png" width="240" alt="ENV&#x27;s Kit env page on a drum track: delay, attack, random and length for the whole kit" title="The kit&#x27;s envelope">

| Model | Knobs |
| --- | --- |
| kick | pitch, length, punch, tone |
| snare | pitch, length, wires, punch |
| hat | pitch, length, metal, focus |
| clap | tone, length, spread, tail |
| shaker | color, length, swell, return |
| tambourine | tone, length, jingle, hiss |
| string | pitch, length, bright, pluck |
| conga | pitch, length, slide, drive |
| tom | pitch, length, sweep, rate |
| fm | pitch, length, mod, feedback |
| sample | sample, pitch (24 semitones each way), start, reverse |
| x kick | pitch, length, tone, sweep · click, harm, drive |
| x snare | pitch, length, tone, snap · wire, body, drive |
| x hat | pitch, length, tone, res · noise, metal, drive |
| x clap | tone, length, drive |
| x tom | pitch, length, tone, sweep · noise, fm, drive |
| x rim | pitch, length, tone, sweep · noise, drive |
| x fm | pitch, length, ratio, mod decay · click, index, drive |
| x noise | tone, length, drive |
| sophie | pitch, length, color, metal · model, feedback, sweep, crush |
| clang | pitch, length, color, metal · model, sweep, feedback, fold |
| 909 kick | pitch, decay, attack, sweep · depth, drive, shape |
| 909 snare | pitch, decay, snappy, tone · drive, shape |
| 909 tom | pitch, decay, attack, size · drive, shape |
| 909 rim | pitch, drive, shape |
| 909 clap | tone, tail, drive, shape |
| 909 hat, 909 open | pitch, decay, drive, shape |
| 909 ride, 909 crash | pitch, decay, drive, shape |

The knobs after the dot are on a second Engine page. Turn **SELECT** to reach them.

- The **x models** are the eight drum engines of Omodaka9375's MACHINEDRUM, a drum machine in the browser. Their
  pitch is a note number, and 60 is middle C. Long lengths and high pitches turn the hat into cymbals. On x fm,
  mod decay sets how soon its brightness falls.
- **sophie** is Matt Estela's Sophie, metallic FM percussion. Its model knob picks the voice: fuse, stack, split,
  shard, pipe, boom, or its kick. color sets the inharmonic partials, metal sets how much FM, and feedback sets how
  much the operator feeds itself. Turn sweep right to drop the pitch, or left to raise it. crush lowers the bit
  depth.
- **clang** is digisophie, the version of Sophie made for the Digitakt. It has two operators and is coarser and
  cheaper, with a wavefolder (fold).
- The **909 models** are athousanddetails' 9W9. They are circuit models of the TR-909's kick, snare, toms, rim shot
  and clap, with its knobs. On the kick, attack is the beater's click, sweep sets how long the pitch takes to fall,
  and depth sets how far. On the snare, snappy is the wires and tone sets how long they ring. On the tom, size picks
  the low, mid or high tom, and attack is the stick. shape is 9W9's distortion (diode, clip, sat, fuzz, pdist, fold,
  crush), and drive pushes it. Eight 909 hits can sound at once across every drum track, and a ninth takes over the
  oldest.
- The **909 hat, open hat, ride and crash** are 9W9's cymbals. They play the samples the TR-909 plays its cymbals
  from (ER-99's, as 9W9 has them), with 9W9's knobs. pitch plays the sample slower or faster, up to two octaves each
  way, and decay sets how long it rings. As on the 909, both hats play the same sample. Give the hat and the open hat
  the same choke group so that each cuts the other off. The samples live beside the firmware, not in it, with
  jacquard's nine wavetables and the largest letters. The installer writes all of them after an update, which takes a
  few seconds for about 90 KB. Until it has, these four models are silent, and picking one says NO SAMPLES. Jacquard's
  tables play as a sine (**scan** turns it into a triangle), and its Engine page says "reinstall LOOM-8". The largest
  text and large type look rougher, and LARGE TYPE says "on (reinstall)". Installing again from the site writes
  everything that is missing.

The x models and clang cost up to twice as much as a voice of a built-in model, and sophie and the 909 models up to
three times as much. Even with a kit made of them, the busiest demo stays well within what the FM-1 can do.

On every sound page of a drum track, a black key picks the key the knobs edit. On **EDIT**'s pages, the white keys
then put that key on the bar's steps, just as on Steps. Tap to add it and tap again to take it off, and the keys
light where it plays. That way you can shape a sound and write it without leaving the page. To lock a knob on a
step, hold its white key and turn the knob. The key goes on the step if it was not there. To clear the lock, hold
**SEL** and turn the knob. Hold **EDIT**, or record, and the white keys play the kit as before.
Turn **SELECT** for the Sound page, and once more for the Sends page, the shown key's sends to FX I and FX II.
The Sound page has the model, random (a variation on every hit), pan, and volume in dB. Its **SEL** list sets the play mode:
one-shot, gated, loop, or choke group 1 to 3. When you change a key's model, the new model starts from its own knob
settings. COPY DRUM copies the drum on the key shown, and PASTE DRUM puts it on another key, in this kit or another.
It copies the model, knobs, envelope, filter and sends. This is a quick way to start two snares tuned apart. On
**ENV**, the list has the sound's filter type (SOUND FILTER) and the kit's bus filter (KIT FILTER, on or off) on all
four pages.

**Kits.** On a kit track, **EDIT**'s **SEL** list has **KIT** and **SAVE KIT**. Use KIT to load a whole kit onto the
track. You get its eleven keys with all their settings, plus the kit's envelope, filter, LFO and inserts. The
track's level, pan, player and MIDI OUT stay as they are. LOOM-8 comes with eleven kits, named for fibers and cloth:

- **Loom**: the kit a new project starts with.
- **Nylon**: the x models throughout.
- **Elastane**: sophie throughout, rubbery, with a bouncing kick, crushed ticks, a latex snap and toms that boing.
- **Wire**: clang throughout, hard and metallic, short, bright and folded.
- **Burlap**: rough and quick, with a tight kick, a cracking snare, a ghost snare on the clap's key and a ride.
- **Sequin**: shiny, with a long boom, a full-bodied snare and clap, FM toms and a driven shaker.
- **Frayed**: crushed and folded, with Sophie's crusher and digisophie's fold.
- **Denim**: the factory 909 samples, with sophie's toms and the x models' conga and shaker.
- **Linen**: short and dry, with a tight kick, ticking hats, clicks and a small clap.
- **Velvet**: deep, with a round, long kick, the 909 clap, dusty hats and a round conga.
- **Twill**: the 909's own circuits and cymbals (9W9's kick, snare, toms, clap, rim shot and hats).

The new kits keep the default kit's layout: kick, snare, closed hat, open hat (these two share choke group 1),
clap, low and high tom, conga, shaker, string, and fm (a short FM blip). That way a pattern plays the same parts on
every kit.

SAVE KIT stores the track's kit in one of eight user kits, K1 to K8, named after the track's sound. LOOM-8 asks
before it replaces one. After that, KIT loads your kits just like the others, in any project. User kits are kept
with the user presets, and a backup includes them too.

**ENV** on a drum track has four pages. The first two belong to the key shown, and follow its model:

- **Envelope**: attack, hold, decay and delay. Attack rises from silence, up to a second. Hold keeps it at full level,
  up to a second. Decay falls to silence, and at "off" the model's own length decides. Lag starts the key up to
  60 ms late, for a lazy snare or a flam. The picture draws the shape, and the line above the knobs shows the key's
  name.
- **Filter**: cutoff (50 Hz to 20 kHz), resonance, env and drive. Env sets how far the key's envelope moves the
  cutoff, up or down, so with a decay set you get a sweep on every hit. Drive squares off the key while keeping its
  level. **PRESETS** picks the type: off, low-pass, high-pass or band-pass. The picture draws the curve, and shows
  faintly where the envelope takes it.

A key left at its defaults sounds like its model alone and costs nothing extra. The defaults are attack, hold and
delay at 0, decay off, no filter and no drive. The next two pages are for the whole kit:

- **Kit env**: delay (a wait before every hit), attack, random and length. Random varies every key's knobs on each
  hit, and length scales the length of every model.
- **Kit filter**: the kit's bus, after the keys are mixed together, with low cut, compression, drive and hi cut.
  **PRESETS** turns it on or off.

Each key has its own sends. Press **FX** and turn **SELECT** to Sends to see the shown key's sends to FX I and
FX II. A black key or **PRESETS** picks the key. This lets you send the clap into the reverb and keep the kick and
the hats dry. A kit has no sends of its own besides those of its keys. In a new kit, the clap and the fm key send a
little to the reverb, and the rest are dry.

You can lock a key's own settings too. Hold a step and press **ENV**, and the knobs now edit the envelope of the
step's key. Turn **SELECT** for its filter. If the step plays the key shown, that is the one you edit. Otherwise it
is the first key the step plays. The line above the knobs names it.

<img src="img/screen-drum-key-envelope.png" width="240" alt="ENV on T1 kit: the snare&#x27;s own envelope, attack 3 ms, hold 4 ms, decay 550 ms, delay 0, its shape drawn" title="A key&#x27;s envelope"> <img src="img/screen-drum-key-filter.png" width="240" alt="ENV&#x27;s Filter page on T1 kit: the snare through a low-pass at 1.2 kHz, resonance 71 %, the envelope opening it, drive 24 %" title="A key&#x27;s filter">

The **sample** model plays a sample from the bank on the key. The bank is described below. sample picks the sample,
pitch tunes it up to 24 semitones either way from its own rate, start makes it begin later, and reverse plays it
from the end back to the start. It plays to the end of the sample, or for as long as the key's decay allows. Four
sample keys can sound at once, and a fifth takes over from the oldest.
### Samples

LOOM-8 carries a bank of samples. Seventeen of them are its own. There's a 909 kick, snare, hat and clap, a noise
sweep, and piano, upright bass, strings, brass, flute and an orchestra hit. There's a vinyl loop, four breaks
for the slice engine (classic, heat, choke and ecstasy), and bowl, a singing bowl for tulle. After those come thirty-two slots for your own samples,
user 1 to user 32. The sample model on a drum key and the sample engine on a synth track both play them, and the
knob shows each one's name.

LOOM-8's own sounds live in the sample bank, in the FM-1's flash, beside yours. The bank holds 200 KB of sound,
about 17 seconds at 22 kHz. The thirteen sounds other than the breaks take about 110 KB of it. The installer puts them
there after your samples. (Before 0.8, they were built into the firmware.) They don't use up user slots, so user 1
to user 32 are all still yours. The sounds keep their own places on the sample knob, so kits, presets and your
projects can find them.

If your samples leave no room for LOOM-8's sounds, the installer asks you first. You can make room by storing the
samples it names at a lower rate, install without the sounds, or stop. A lower rate loses everything above half
that rate, and you can't undo it on the FM-1, so keep the original files. Without the sounds, the kits and presets
that use them are silent, and the picture says "add sounds on the samples page". To add them later, open
[the samples page](https://charlesvestal.github.io/fm1-loom/samples/), press **Add LOOM-8's sounds**, then Send.
You can also run `tools/loom_samples.py factory`, and add `--make-room` to make room the same way.

Since 0.7, the four breaks aren't in the firmware either. To add them, press **Add the breaks** on the samples
page, then Send, or run `tools/loom_samples.py load breaks`. They take 92 KB. They keep their own places on the
sample knob, so the slice presets and your projects find them by name. Until you add them, the breaks are silent
and the picture says "add the breaks on the samples page".

The **sample** engine plays a sample at the pitch of the note. The sample's root note plays it at its own rate,
and an octave up plays it twice as fast. Its knobs:

| Knob | What it does |
| --- | --- |
| sample | Picks the sample. An empty user slot plays nothing. |
| start | Sets where it begins, 0 to 99 % of the way in. |
| length | Sets how much of the rest plays. At 100 % it plays to the end. |
| mode | one-shot plays once, then the note ends. loop plays round and round, and a sample with its own loop loops that part. reverse plays once, backwards. ping-pong plays forward, then back. |

The picture shows the sample's waveform. The part that plays is drawn bright, a dot marks where it starts, and
the loop's ends are marked. In loop and ping-pong modes, **SELECT** has one more page, Loop, right after Engine.
Use **loop start** to set where the loop begins within the part that plays, and **loop len** to set how much of
the rest it loops. At 0, loop len reads "auto", and it uses the sample's own loop or loops to the end. The loop
point is crossfaded over 8 ms, so you won't hear a click wherever you set it. After that, the track's envelopes,
filter, inserts and LFO shape the sound as they do for any engine. There are eighteen presets:

- piano is looped, with a little tape. dusty keys is darker, with the tape wobbling. piano stab is short and
  bright, and rev piano is the piano backwards.
- upright and dusty bass are the upright bass, plucked. dusty bass is short and deep in the tape.
- strings, str stab and swell. str stab is the section's attack, cut short, and swell is the strings backwards.
- brass and horn stab.
- flute and air flute. air flute is an octave down, played as a pad.
- orch hit and dark hit, which is an octave down.
- vinyl is the run-out groove, riser is the noise sweep, and boom is the kick, low and long.

<img src="img/screen-sample-engine.png" width="240" alt="Engine on T3 sample: the piano&#x27;s waveform, its root C4, in loop mode; knobs sample, start, length, mode" title="The sample engine">

### Slice

The **slice** engine cuts a loop, such as a break, into slices and plays one slice per note. The sample's
root note plays slice 1, the next note up plays slice 2, and so on. After the last slice, it wraps round to the
first. With eight slices, F3 to C4 play slices 1 to 8, and C#4 plays slice 1 again. Below the root, the notes
count back from the last slice. With the keys at their own octave, F3 (the lowest key) plays slice 1 of a factory
break. Write slices on the steps to replay the break, with slice k on every other step for eight slices over a
bar. Or build a new beat from its pieces, in any order, with repeats and gaps. Its knobs:

| Knob | What it does |
| --- | --- |
| sample | Picks the loop: the factory break, or one of yours. |
| slices | Cuts it into 4, 8, 16 or 32 even slices. Choose custom to use slice points of your own: the track's, if you edited them on the FM-1, or else the sample's. If there are none, you get 8 even slices. |
| pitch | Moves it up to 24 semitones either way. Down, a slice plays slower and runs longer than its place. Up, it plays faster and shorter. |
| gate | Sets how much of each slice plays, all of it at 100 %. Both ends get a short fade, so a cut never clicks. |

With **slices** on custom, press **EDIT** and turn **SELECT** once to open the Slices page, and edit the slices there:

- Press a key to play its slice and select it. To select a slice without playing it, turn **KNOB 1** or **PRESETS**.
- Turn **KNOB 2** to move the slice's start, and **KNOB 3** to move it in the smallest steps. **KNOB 4** zooms in, up to
  x16. Press the key again to hear the change: a slice that's playing keeps the start and end it began with.
- Hold a slice's key and press **OCT+** to split the slice in half, or **OCT-** to remove its start. The slice before
  it then plays on through its sound.
- Press **SEL** for a list: SPLIT SLICE and MERGE SLICE do the same for the selected slice. EVEN SLICES makes 4, 8, 16 or
  32 even slices (turn **ALGORITHM** to choose). USE SAMPLE'S SLICES goes back to the sample's own slices, or to 8 even
  slices if it has none.
- Hold **HOME** and turn **KNOB 2** or **KNOB 3** to put the start back where the sample has it. This works while the
  number of slices is the same, and there's room for it between its neighbors.

Hold **HOME** and press **REC** to undo an edit, or **PLAY** to redo it. Your edits belong to the track and are saved
with the project. The sample and the other tracks stay as they are. Adding or removing a slice renumbers the ones after
it, and your patterns don't follow, so do that first and then make the pattern. Moving a start doesn't renumber
anything, so you can do it while the pattern plays. Nothing before slice 1's start plays, so move it to skip silence
or a pickup. To move it, use 31 slices or fewer. With 32, slice 1 starts at the beginning of the sample. Each slice is
at least 64 samples long. Each track with slices of its own uses one of the project's 96 parameter lock lanes. The edits
are for one sample: choose another, and the track plays that one's points until you choose the first again.

<img src="img/screen-slices.png" width="240" alt="The Slices page on T3 slice: the classic break's waveform, slice 5 of 7 selected and playing; knobs slice, start, fine and zoom" title="Slices">

You can also make slice points for the sample itself, which every track then starts with. Open [the samples page](https://charlesvestal.github.io/fm1-loom/samples/) in Chrome
or Edge, press Connect, and press Edit slices on a sample. Click the waveform to add a point, and drag a point to move
it. You can also press Start from 4, 8, 16 or 32 to begin with even slices, Add point to split the chosen slice in half,
Remove point to take one away, and Clear to remove them all. Press Play slice to hear the chosen slice in the browser.
On the keyboard, Tab reaches the points as one control. Use the up and down arrows to choose a slice and the left and
right arrows to move its point. Hold Shift and press an arrow to move it further, use Home and End to move it as far as
its neighbors allow, and press Delete or Backspace to remove it. On this page, slice 1 always starts at the beginning of the sample,
so its point does not move. Start from and Clear have no undo, but nothing on the FM-1 changes until you press Send, and
Discard changes reads the samples from the FM-1 again.

After Send, turn **slices** to custom on a track with the slice engine. If you add four points, the
sample plays as five slices, and the notes wrap after the last one. An LFO on **slices** does not change the slices while custom is selected. LOOM-8 0.20.3
and earlier ignore the points, those you edit on the FM-1 too, and cut evenly. If you save a project there, its edited slices are lost. Sending the samples again with an older copy of the samples page or
`loom_samples.py` loses the points.

<img src="img/screen-custom-slices.png" width="240" alt="Engine on T3 slice: the classic break&#x27;s waveform cut in seven slices at points of its own, slice 5 playing; knobs sample classic, slices custom, pitch 0 st, gate 100 %" title="Custom slices">

A loop that knows how many bars it lasts follows the tempo, so its bars last as many bars of the song. A factory
break plays slower at a slower tempo, with each slice still on its steps, and the pitch knob works on top of
that. A sample without a bar count plays at its own speed, and the picture says "own speed".

How notes overlap depends on the play mode:

- In poly mode, each note plays its slice up to its gate and overlaps the next one.
- In mono mode, a new note cuts off the playing slice with a quick fade and starts the new slice from its
  beginning.
- In legato mode, a new note moves to the same position in the new slice, so the time keeps running.

After that, the envelopes, filter, inserts and LFO shape the sound as they do for any engine. The presets keep
the filter's key tracking at 0, so every slice sounds alike. A slice always plays to its gate, however short the
note. The gate sets the length, not the step, so slices on the steps play through just as the break did.

When you choose the slice engine from **SEL**, the track comes off the conductor. Its notes pick slices, and a
chord change would move them. Turn FOLLOWS CONDUCTOR back on if you want it.

The picture shows the loop's waveform cut at the slices. Each slice's gated part is drawn, and what the gate
leaves out is faint. The playing slice is lit, with a line at the play position, and slice 1 has a dot. Above
the waveform are the loop's name and bars, and the slice count or the slice playing. There are eleven presets:

- breaks, heat, choke and ecstasy play each break in eight slices, as it was played.
- jungle plays classic in sixteenths, driven, with each slice cutting off the last.
- roller plays choke in sixteenths, tight.
- two step plays choke in sixteenths, short, with a touch of delay.
- dusty loop plays ecstasy three semitones down, in the tape.
- half time plays classic an octave down, dark.
- hits plays classic's eighths one at a time, short, so you can play them as a kit.
- ghosts plays classic's sixteenths, soft and short, to sit under another beat.

<img src="img/screen-slice-engine.png" width="240" alt="Engine on T3 slice: the classic break&#x27;s waveform (1 bar) cut in eight, slice 5 playing; knobs sample classic, slices 8, pitch 0 st, gate 100 %" title="The slice engine">

**Your own samples.** Connect the FM-1, running LOOM-8, to a computer by USB. Open the Samples page,
<https://charlesvestal.github.io/fm1-loom/samples/>, in Chrome or Edge, and press Connect to read the samples on
the FM-1. From there you can:

- add files (WAV, AIFF, MP3 or FLAC) by dropping them on the page
- replace a sample by dropping a file on it
- rename, move up or down, or remove samples
- set each sample's root note and, for a loop, its bars
- set where the slice engine cuts a sample, with Edit slices (see [Slice](#slice))

Then press Send. The samples already on the FM-1 are kept exactly as they were. Use Quality to pick the rate new
samples are stored at. On auto, it picks the best rate at which everything fits.

You can do the same from the command line, in the firmware's folder:

```sh
pip install mido python-rtmidi numpy
python3 tools/loom_samples.py load kick.wav snare.wav "vox=ah_A3.wav" "pad=pad.wav:57" "amen=amen.wav@1%32k"
python3 tools/loom_samples.py info
python3 tools/loom_samples.py erase
```

`load` replaces the user samples with the files you give, in that order: user 1, user 2, and so on, up to 32.
Each WAV can be any rate, mono or stereo, 8 to 32 bit. The tool converts it to mono at its own sample rate and
evens out its peak level.

- `NAME=` sets the name shown on the screen (11 characters). Without it, the tool uses the file's name.
- `:ROOT` sets the note that plays the sample at its own pitch on a synth track. Without it, the tool uses a note
  in the file's name (such as "ah_A3"), or C4.
- A loop stored in the WAV is kept.
- `@BARS` marks the file as a loop of that many bars (1 to 16), for the slice engine. The loop then follows the
  tempo, and its root (slice 1) is F3 unless `:ROOT` says otherwise. The tool prints the tempo the loop has at its
  own speed. Trim the loop to exactly its bars first, because even slices are cut from
  the whole file.

The tool keeps the slice points of samples it reads back, such as those in `bank:FILE.bin` or a backup you restore,
and of the samples already on the FM-1 when `factory` adds LOOM-8's sounds. It cannot make points: use the samples page.

**How much fits.** The bank holds 200 KB of sound. Each sample keeps its own rate, and a lower rate fits more:

| rate | keeps sound up to | fits in all |
|---|---|---|
| 32000 Hz (`%32k`) | 16 kHz: bright drums and loops | 11.9 seconds |
| 22050 Hz (`%22k`) | 11 kHz: most sounds | 17.3 seconds |
| 16000 Hz (`%16k`) | 8 kHz: bass, pads, voices | 23.9 seconds |
| 11025 Hz (`%11k`) | 5.5 kHz: lo-fi, sub bass | 34.6 seconds |

Put `%RATE` after a file to set its rate, or put `--rate RATE` right after `load` to set the rate for the rest.
Otherwise the tool picks the highest of 22050, 16000 and 11025 Hz at which everything fits. It prints each
sample's rate, length and size, and the seconds left at each rate. A bar at 120 BPM is two seconds, so eight
one-bar breaks fit at 22050 Hz. A sample plays at its own pitch whatever its rate, and a loop with `@BARS` keeps
the tempo. A higher rate only costs room, plus a little more of the FM-1's time while it plays. One sample can be
up to about 16 seconds long at 22050 Hz.

The sound stops while the FM-1 writes the samples, and a fuller bank takes longer. When the screen says LOADED,
the FM-1 has checked every byte. A track that was playing a sample keeps pointing at the same slot, so user 2 is
still user 2, whatever is in it now.

### Tulle

**Tulle** plays a sample as a cloud of grains: short, overlapping pieces of it, each with its own fade, place, pitch
and position in the stereo field. Use it for pads, drones, frozen moments, shimmers and smeared textures. Notes play
the grains at their pitch, as the sample engine plays a sample. Its knobs:

| Knob | What it does |
| --- | --- |
| sample | Picks the sample: one of LOOM-8's own, or one of yours. |
| position | Sets where in the sample the grains come from. |
| spray | Scatters each grain's position around it, and its start in time: at 0 the grains start at a steady rate, for a pitched buzz, and turned up they start at random, for a cloud. |
| scan | Moves the position through the sample on its own. At 0 it stays still, for a frozen sound. |

The Engine page is the playhead: where the grains come from. The Sub page is the grains themselves: **size** sets
how long each grain is, from 10 ms (a buzz) to half a second (a smear), **density** sets how many start each second,
from 2 (sparse) to 60 (a thick cloud), **pitch** detunes each grain at random, by up to an octave at the top, and
**width** spreads the grains across the stereo field. To move through the sample by hand or with a pattern, put an
LFO or a lock on **position**.

Turn **SELECT** once more for the Grain page. **shape** changes each grain's fade: at 0 it swells and fades evenly,
and turned up it starts sharply and rings out, like a pluck. **reverse** sets how many grains play backwards, from
none to all of them. A new tulle track starts on **bowl**, a singing bowl that comes with LOOM-8 for tulle.

The picture shows the sample's waveform, with the part the grains come from lit and a dot at the position. While
a note plays, each grain shows as a line at the spot it reads from, rising and fading as the grain does. Up to five
tulle notes play at once across all tracks, and a sixth takes over the oldest. Each note has up to 8 grains sounding
at once. When size and density ask for more, the grains spread out evenly instead. Tulle sounds best on a long, changing sample, such as a voice,
a field recording or a pad of your own. LOOM-8's own sounds are short. There are nine presets: tulle, frozen keys,
flute glow, brass haze, vinyl dust, hit stutter, thick cloud, backwards and bowl rain.

### MIDI

Use the **midi** engine to play an outside synth instead of one of LOOM-8's own sounds. The track makes no sound
on the FM-1. Its notes from the keys, the steps, the arp and strums go out over USB and Bluetooth on the track's
own channel: T1 on channel 1, up to T8 on channel 8. They go out whether or not the track's MIDI OUT is on.

It has eight knobs, four on the Engine page and four more on Engine 2. To reach Engine 2, press **EDIT** and turn
**SELECT**. Each knob sends a CC on the track's channel whenever it moves, whether you turn it, a step's lock
moves it, or recorded motion plays it back. The picture shows all eight as bars, with the page's four bright and
each one's CC number under it. To change which CC a knob sends, press **SEL** and turn KNOB 1 CC to KNOB 8 CC (0
to 119). They start as 74, 71, 73 and 72, which are cutoff, resonance, attack and release on most synths. The
next four are 1, 75, 91 and 93: mod wheel, decay, reverb and chorus.

A MIDI track has no envelope, filter, LFO, inserts or sends, so **ENV** and **LFO** take you to its knobs.
**FX** shows only Throws. Play keeps its glide, voice mode and octave. SCRAMBLE sets the eight
knobs at random and leaves their CC numbers alone. The Mix page's mutes turn off sound, so they leave a MIDI track's
notes alone: mute it on Arrange. CC 9 on the track's channel still mutes it, but other CCs
coming in on its channel do nothing. That way, a synth that echoes CCs back can't change the CC numbers.

### The synth pages

EDIT's pages start with the sound and end with how it plays. On most engines, turn **SELECT** once from the Engine
page for the Play page. Some engines have pages before it: knit Osc 2, Mod and Levels (see [Knit](#knit)); rayon
Sub and Ops; tartan Voices and Morph; tulle Sub and Grain; lace Exciter; acid Sub; midi Engine 2; and the sample
engine Loop, when the sample loops.

The Play page sets poly, mono, legato or retrig, portamento, the bend range (off, 1 to 7 semitones, or an octave) and
the sound's octave, from two down to two up. Mono restarts the envelopes from where they are, so with a slow release a
new note starts partway up; retrig is mono with both envelopes starting from zero on every note, for the same attack
and filter sweep however the release is set. Bass presets come an octave or two down. The octave moves every note the
track plays, including the steps. These four knobs are the same on every synth engine. Turn **SELECT** once more for
Play 2. **low cut** (KNOB 3) takes the lows out of each note before the filter, like the Juno-106's high-pass
slider: off at 0, then from 20 Hz up to 2 kHz. Use it to thin out pads, strings and stabs so they sit above the
bass. KNOB 4 is the track's volume.

<img src="img/screen-envelope.png" width="240" alt="ENV: the amp envelope&#x27;s attack, decay, sustain and release, drawn" title="The Envelope page"> <img src="img/screen-filter.png" width="240" alt="ENV&#x27;s Filter page: an lp24 filter at 481 Hz, its curve drawn; PRESETS turns the type" title="The Filter page"> <img src="img/screen-lfo.png" width="240" alt="LFO: a wave LFO at 1/4 moving the filter cutoff, its shape drawn" title="The LFO page">

**ENV** opens on the amp envelope. Its attack, decay and release go from 1 ms to 10 s over most of the knob, then
keep turning past it for up to about 40 s, for slow swells and long sweeping releases (the filter's envelope too). A
MIDI CC reaches 10 s, as before; the longer times are turned by hand. Next comes the filter, with cutoff in Hz,
resonance, envelope amount and key tracking. Turn **PRESETS** to change its type (lp24, ladder, lp12, hp12, bp12, off). Then comes the filter's
envelope, and last the two mod envelopes (see [Mod envelopes](#mod-envelopes)). **FX** has the track's two inserts (see [Effects](#effects)), then its sends to FX I and FX II, its pan and
its level, and then Throws (the two send effects are **GLO**'s). **LFO** has the type and its first three knobs on page 1, and its fourth and fifth on page
2. When you pick a new type, it starts from its own defaults:

| Type | Page 1 | Page 2 |
| --- | --- | --- |
| wave | rate, amount, target | control, shape |
| drift | rate, amount, target | control, envelope |
| wobble | rate, vibrato, volume | envelope, shape |
| pump | source, amount, hold | release |

The wave's shapes are square, sine, ramp, saw and random. Random holds a new value for each cycle, like the
sample and hold on an SH-101: put it on the filter's cutoff for stepped bleeps.

Turn the rate knob left for synced rates, from 2/1 to 1/64, or right to run it free in Hz. The target is
a module, and the control is one of that module's four:

- synth: the engine's four knobs
- envelope: attack, decay, sustain, release
- filter: cutoff, resonance, envelope, key tracking
- voice: volume, pitch, pan, insert 1 (Insert 1's first knob)

A destination marked "free" keeps running instead of restarting on each note.

#### Mod envelopes

ENV's last two pages, **Mod env 1** and **Mod env 2**, are envelopes you point at one knob of the sound. Each note
runs its own, from the note's start, as the amp envelope does. Use them for a wavetable scan on every note, a pitch
blip at the start of a pluck, an FM index that falls, or a filter that opens slowly on a pad.

The knobs are attack, decay, release and amount. Release sets how long it takes to fall back once you let go of the
key; it starts at the same time as decay, so the envelope falls after the note as it does during it. Amount is 0 at the middle: turn it right to push the target up, or
left to pull it down. At the ends it moves the target through its whole range, or 12 semitones for pitch. Press
**SEL** for the rest:

- **TARGET** picks the knob it moves: pitch, the engine's four knobs, the engine's second page, knit's osc 2 and Mod
  pages, rayon's Ops depth and feedback, cutoff, resonance, filter envelope, key tracking, pan or low cut. Turn
  **ALGORITHM** to step through the ones the track's engine has.
- **SUSTAIN** sets the level it holds at after the decay while you hold the key. It's 0 at first, so the envelope
  rises, falls and is done: set it higher for a filter that opens and stays open while you hold a note.
- **LOOP** runs the attack and decay again and again while you hold the key, for a rhythmic wobble on each note.

The envelope adds to the knob, and to a lock on the step, the way the LFO does. The LFO and both envelopes can move the
same knob together. A kit and a MIDI track have no mod envelopes.

MOD VIEW shows what the LFOs and envelopes do to the selected track's newest note while it sounds. A knob that the
track's LFO or the shared LFO is moving gets a thin tick on its bar, at the value it has now. A lock's red dot can
show beside it. The Filter page draws its curve at the cutoff as it sounds, with the filter envelope and the LFOs
added to the knob, and the faint line stays where the knob is. On the Envelope pages, a dot travels along the curve
as the note goes through its attack, decay, sustain and release. When the track is silent, you still see a
free-running LFO and the shared LFO, because they keep moving the sound between notes. An LFO that restarts on each
note and the envelopes wait for the next note. MOD VIEW is on to start with. To turn it off, set MOD VIEW to off in Setup's **SEL** list (**GLO**).
It pauses while LOOM-8 is busy, when the sound takes more than 80 % of the processor, and comes back once that falls
under 70 %.

## Effects

LOOM-8 has one list of effects, and every place that takes an effect picks from it: each track's two inserts, the
two send effects FX I and FX II, and Master FX on the whole mix. An effect has the same name, the same three knobs
and the same sound wherever it sits. The fourth knob is always its mix: from dry to wet on an insert and on Master
FX, and the return level on FX I and FX II.

### The list

The effects come in four groups, and **PRESETS** steps through them in this order. Picking an effect sets its knobs
to their starting values. What doesn't fit on the knobs is in the page's **SEL** list, under the effects.

At their starting values the effects sound about as loud as the sound without them (within about 1.5 dB, on a track at
an everyday level), so scrolling through them compares sounds, not levels: the dirt keeps the level, tremolo keeps
it on average, and the effects with a dry and a wet (chorus, juno, lofi, delay, reverb) are as loud half mixed as dry.
Rumble is the one that adds: its tail rings between the kicks, the kicks as loud as dry.

| Group | Effect | Knob 1 | Knob 2 | Knob 3 | In SEL | Memory |
| --- | --- | --- | --- | --- | --- | --- |
| | off | | | | | |
| dirt | drive | amount: how hard it saturates; the level stays the same | tone: a low-pass after it, 400 Hz to 20 kHz | | | |
| dirt | rat | distort, after the RAT pedal: more gain, and darker as it rises | filter: darker turned up | level: at its starting value (80) as loud as without it, whatever the distortion and however loud the track; it trims from there | | |
| dirt | fold | amount: how far the wave folds over | bias: away from the center it folds one side more | | | |
| dirt | crush | amount: how far it drops | bits/rate: the sample rate to the left, the bits to the right, both in the middle | | | |
| dirt | ring | depth of the ring modulation | ratio of its sine to the note, 0.25:1 to 7:1 | | | |
| dirt | tilt | pivot, 150 Hz to 6 kHz | tilt: darker to the left, brighter to the right, 6 dB each way at the ends | | | |
| color | tape | amount: worn tape, saturation and a pitch wow that deepens with it | tone: the top-end roll-off, 1.5 to 18 kHz | | | on FX I, FX II and Master FX (its wow) |
| color | sampler | amount: an old sampler's grain, 26 kHz and 14 bits down to 11 kHz and 11 bits | tone: its output filter, 2 to 20 kHz | | | |
| color | lofi | rate | bits | smooth | width | yes |
| movement | tremolo | rate: synced divisions to the left, free rates to the right, as the LFO's rate | depth | pan: at 0 both sides rise and fall together; turned up they move apart, at the top an auto-pan | | |
| movement | phaser | freq | depth: how far the notches sweep | rate | feedback: sharper, more ringing notches | |
| movement | univibe | rate, as tremolo's | depth | vibrato: at 0 the classic chorus; turned up, the swept sound alone, a pitch wobble | | |
| movement | chorus | rate | depth | feedback | width | yes |
| movement | juno | mode: I, II or I+II, the Juno-60's three buttons | tone: darker turned down, like the Juno's bucket-brigade chips | | | yes |
| movement | autowah | sense: how far your playing opens the filter | reso | decay: how slowly it closes again | | |
| space | delay | time: a note value at the tempo | repeats | tone: how bright the repeats are | fine, width, wobble, smear | yes, a lot |
| space | rumble | decay: how long it rings after each kick | tone: its low-pass, 80 to 320 Hz | | | yes |
| space | reverb | size | decay (the plate: motion) | tone | type, damp (shimmer: shimmer) | yes, by its type |

A list's knob moves one value a click: the delay's time, juno's mode, a synced rate and, in **SEL**, the reverb's
type. On a synth track, ring and tape work on each note on its own: ring's sine follows every note's pitch, and
tape's wow bends every note together. On a kit, on FX I and FX II and on Master FX, ring uses a ratio of C4 and
tape's wow runs through a short line.

**The delay.** Its time runs from 1/32 to 1/4D of the tempo, with triplets and dotted values, a value a click, and
**fine** (in **SEL**) moves it up to 25 % either way. A delay takes only the memory its time needs, so a short delay
leaves room for other effects. It holds at most a second: below 60 BPM a 1/4 (below 90, a 1/4D) plays at half its
time, and the knob says "max". When you turn the time up and there is no memory for it, the delay keeps the memory it
has and plays at half time, and LOOM-8 tells you: "CAPPED AT 1/8, REMOVE AN EFFECT" (turn off an effect you don't need, or
pick a smaller reverb). When there is memory, the echoes fade out for a moment and start again at the new time.
**repeats** at 56 gives about eight;
each 14 steps doubles them, and at 127 the knob says "hold": they ring on until you turn it down. **width** sets how
far apart the echoes bounce (at 127, hard left and right; at 0, in the center). **wobble** makes the time drift
slowly, like tape, more with each repeat, and **smear** blurs each repeat a little more than the last, until the
echoes turn into a wash. With repeats high and a little of each, a single pluck rings on for many bars.

**The reverb.** It has thirteen types, picked in **SEL** by name, and each starts at its own settings. A reverb you
pick starts as **lush S**, a small, wide reverb built like lush (Jon Dattorro's plate) at the scale of the
reverbs in Mutable Instruments' Clouds and Rings. It needs the least memory of the smooth types. **TYPE** turns
through them in this order: lush S, the PSX types, lush, shimmer, and the plate last. **plate** is the reverb LOOM-8
started with, after 9W9's. Nine come from the original PlayStation's sound chip, the reverbs its games used, and are named PSX:
**PSX room**, **PSX studio S**, **PSX studio M** and **PSX studio L**, **PSX hall**, **PSX half echo**, **PSX space
echo**, **PSX chaos echo** (it almost never stops) and **PSX one echo** (a single repeat). They run at the console's
22 kHz, so their top is soft and a little grainy, as the games sounded. The bigger types need more of LOOM-8's effects
memory: with two delays already holding it (a track's insert and FX I), the largest are not offered until one goes. **lush** is a smooth, wide plate based on Jon Dattorro's. **shimmer** is lush with
its own sound fed back an octave up, so the tail rises in octaves; its **shimmer** sets how much goes back in. On
the console types, **size** stretches their delays, from small and metallic to the console's own at the top,
**decay** sets how long the tail lasts (the console's own in the middle), **tone** darkens the tail below the
middle and thins it above, and **damp** softens the reflections. On lush and lush S, size also lengthens the gap before the
tail, and damp darkens the tail as it fades. Lush S's size goes from a small room to about half of lush's. The page shows "Reverb" with the type's name under it.

**Rumble** is for techno: the kick's reverb treated as a bass instrument. The lowest of the kick is kept out of it,
the tail is filtered steeply and saturated a little, and it ducks on each kick so it swells back between them. Its
decay is about 1.8 s to start, up to eight seconds, and down to a short thump at 0. On a kit, rumble hears only the
kicks (the first key, and any key with the kick model), so the snare and hats stay out of it.

**Memory.** The effects marked in the table share one pool of memory with FX I, FX II and Master FX. Whatever holds
memory keeps it: a slot only offers the effects that would find room where it is now, counting the memory it already
has (a delay changed to a reverb can use the delay's). **PRESETS** passes the others by, and in the **SEL** list they
are dimmed with "no memory" beside them; **SEL** on one says "no memory" and changes nothing. Turn another effect off
or change it, and they come back. A new project's delay and lush S leave room for another delay or two, a few reverbs, or many
choruses. A big reverb type takes more than a small one, and the reverb's **TYPE** skips the ones that won't fit.

An effect can still arrive where there's no room: from a preset or kit, a lock, MIDI, or a project. Then it passes the
sound through unchanged (a send stays silent) and its page says "memory full, so it's silent", until something else gives
its memory back. A project gives memory out in a fixed order when it loads: FX I, FX II, Master FX, then the tracks in
order, Insert 1 before Insert 2, so a project that played when you saved it plays the same when you load it. When you
stop, a delay's repeats and a reverb's or rumble's tail ring out.

### Insert 1 and Insert 2

Each track has two inserts, one after the other, after its filter and before its sends. Press **FX** for Insert 1,
and turn **SELECT** once for Insert 2. Both take any effect of the list. They work on the whole track, as a pedal
would: a chord's notes go through them together, so a driven chord growls as one, and turning the track's level
down on the Mix page doesn't change how hard it drives. On a kit, they work on the whole kit, after its bus filter;
the keys' sends are taken before them.

<img src="img/screen-character.png" width="240" alt="FX&#x27;s Insert 1 page on T2: drive, a soft saturation, its curve drawn; knobs amount, tone and mix" title="Insert 1">

The page shows the effect's name, what it does and where it sits, with a picture of what it does: the curve a sample
goes through (the faint line is the sound without it), the delay's repeats, the reverb's rings, the phaser's
notches. **KNOB 1** to **3** are the effect's, **KNOB 4** the mix; at mix 0 the insert is off. **PRESETS** steps to
the next effect. The **SEL** list has every effect, in its groups (press **SEL** on one to use it), then the effect's
extras. The hint at the bottom says what the extras are, such as "SEL type, damp" on a reverb.

You can lock the knobs on a step like any knob: hold the step and press **FX**. The LFO can reach Insert 1's first
knob through the voice module's fourth knob, "insert 1", and the shared LFO through its destination "insert 1".
Each factory preset carries its inserts, so a preset is a whole sound, and COPY SOUND carries them too.

### FX I and FX II

Each track sends to the two send effects on its Sends page (**FX**, then **SELECT**). FX I and FX II are shared by
every track, so their pages are **GLO**'s, right after Mix (on Sends, its **SEL** list has FX I and FX II to go
straight there). Their pages are the inserts' page: any effect of the list, its three knobs, **PRESETS** for the
next. **KNOB 4** is the **return**, how loud the effect comes back. An effect on a send returns only the sound it
makes; the track's own sound stays on the track. The keys play the track you were on.

<img src="img/screen-fx1.png" width="240" alt="GLO&#x27;s FX I page: the delay with time, repeats, tone and return" title="FX I"> <img src="img/screen-fx2-hall.png" width="240" alt="GLO&#x27;s FX II page: the reverb, hall, with size, decay, tone and return" title="FX II, the reverb">

The **SEL** list has the effects, the effect's extras, and then the send's own **HIGH-PASS** and **LOW-PASS** and,
on FX I, **SEND TO FX II**, the send from FX I into FX II. A new project starts with a delay on FX I and lush S on FX II,
and its high-passes keep the lows dry: the echoes start at about 130 Hz and the reverb at about 230 Hz. If you turn
to FX I or FX II with **ALGORITHM** on Mix (or press black key 9 or 10 there), **EDIT** has the same knobs, and its page 2 the high-pass, low-pass and feed.

### Master FX

**GLO**, then **SELECT** four times (after FX I, FX II and Master EQ): one effect on the whole mix, after the master EQ and before the compressor. It is the
same page again, with the mix on **KNOB 4** (at 0 it's off). An effect that needs memory finds it beside the sends and
the tracks' (when a project loads: after FX I and FX II, before the tracks). A new project starts with it off. A project from an older version keeps its master color: its
tape or sampler is Master FX's, with the same settings.

## Players

Press **ARP** and turn **KNOB 1** to pick the player: off, arp, strum, hold or random.

<img src="img/screen-players.png" width="240" alt="Players: the arp at 1/16, up, one octave, with C4 E4 G4 held" title="The arp">

- **arp** plays the held notes one after another. Page 1 has the rate (1/4D, a dotted quarter, to 1/64, with triplets and dotted 1/8 and 1/16), the pattern
  (up, down, bounce, bounce+, played, random) and the range. Page 2 has the note length, a style, glide
  and stereo. Page 3 is hold.
- **strum** plays a chord from one key, built on that key in the conductor's key and scale. At first it plays a
  triad, so the white keys in C major give the chords of the key: C, Dm, Em, F, G, Am and Bdim. Hold up to eight
  keys together, and they become the chord. You hear them as you hold them. From then on, one key plays that chord
  moved along the scale. A C7 gives Dm7 on D and G7 on G, and a note outside the scale stays where it is. A key
  outside the scale plays the chord exactly as you held it, moved to that key. Use Roll to strum the chord, up to
  one note per step.
- **hold** keeps the notes you play until you play the next ones.
- **random** makes up each step's note from a pool of notes. The steps are its active slots. Tap a step to switch
  it on. With no step set, every step plays, and the slots show dim. A step's note only sets the register, and a
  plain tap gives C4. The pool gives the pitches, and the pattern's length and scale give the grid. To pick the
  pool, go to Steps, hold a step and press **SEQ** as you would for a chord. The keys then switch the current
  pattern's notes on and off. With no pool picked, it uses all twelve notes. Each pattern has its own pool. A dot
  under a key marks a note your follow mode allows: the conductor's scale, or the notes of the chord for
  **harmony** and **chord deg**. A track that follows the conductor still harmonizes the notes it makes up. A
  step's own options apply to them as they do to a written note: ignore the progression, transpose only, or a move
  by the scale. The player's settings are spread over three pages:
  - **density** is the chance a step sounds.
  - **new note** is the chance the notes change when a cycle ends. At 0 % the phrase repeats exactly, and at 100 %
    it changes every cycle.
  - **new beat** does the same for the rhythm: which steps sound, and their timing, velocity and length.
  - **late %** is the chance a step comes late, by a random amount up to half a step. At 0 % every step is on the
    grid. At 100 % every step is late, by anything from nothing to half a step.
  - **length** is the length of a cycle, in steps (1 to 64). It counts the track's steps, so it doesn't have to
    match the pattern. With pitch % and rhythm % at 0 %, a 16-step pattern with a length of 32 makes a phrase
    that takes two times round the pattern before it repeats. A 32-step pattern with a length of 16 plays the same
    phrase twice each time round.
  - **vel %** is the chance a step's velocity changes, to anything from half to one and a half times its own.
  - **gate %** is the chance a step's note length changes, to anything from a tenth to twice its own.
  - **oct down** and **oct up** (Players 3) set how far a note may stray from the step's own octave. They count
    the octaves below it and above it, 0 to 3 each. At 0 and 0, every note stays in the step's octave. At 1 and 1,
    it spreads over three octaves around it. A step's own octave is its note's, shown under its **on**. Hold
    **SEQ** and press **OCT-** or **OCT+** to move a pattern's notes. A step with no note set uses C4.

The arp and the strum play the track's steps too. A step's notes are arpeggiated for as long as the step lasts,
together with any keys you hold. Give the step a longer **LENGTH** for more notes. A step with a chord is strummed
in the strum's direction and roll, and every note ends with the step. A step with one note strums the strum's
chord from that note, just as a key does. When you change the player, or turn its hold off with no key down, it
lets go of whatever it was holding.
## Arrange, scenes and the song

Press **HOME** to see the whole arrangement. Each row is a track, with its pattern and a playhead. A small meter at
the left of each row shows what the track plays. For COND and THROW, the meter lights while one of their steps
plays. Muted tracks are dimmed. The scene number is at the right. When you cue a scene, its number appears beside
the current one with the beats left until it starts, and its key blinks.

The 16 white keys are scenes 1 to 16. Press **OCT+** to put scenes 17 to 32 on them, and **OCT−** to go back. The
dots at the right show all 32 scenes, with a mark beside the rows the keys hold now. The keys follow the scene
that is playing.

- When stopped, press a scene's key and it switches at once.
- While playing, the scene starts at the next bar line. Press its key again to switch at once, or press the
  playing scene's key to cancel the cue.
- To make a key wait for the end of T1's pattern instead, set SWITCH SCENES AT in the **SEL** list to "pattern end".
  The tracks can have different lengths and drift apart, so T1's pattern sets the scene's length. On a 64-step T1,
  that's up to four bars.
- COPY SCENE in the **SEL** list copies the scene that is playing. Switch to another scene and pick PASTE SCENE to
  make it the same again: its patterns, its mutes, the conductor's key and the weave. While playing, you hear the
  change at the next bar.
- Turn **PRESETS** to cue the next scene for the next bar in the same way. It steps through the scenes you've
  made and skips the empty ones, so a turn never makes a new scene.
- Press an empty scene's key to turn it into a copy of the scene that is playing.
- Hold a white key for a second to clear that scene. The playing scene keeps going while LOOM-8 asks you to
  confirm. Holding an empty scene's key does nothing.

The black keys mute notes, in the scene playing: they are part of the arrangement, and each scene keeps its own.
Keys 1 to 8 mute the tracks, 9 mutes the conductor, 10 mutes the throws and 11 the MOD track. A muted track's notes
stop, and what it was playing rings out. A kit track's
black key mutes it when you let go. To mute the kit's sounds one by one in this scene, hold its black key instead
and press white keys 1 to 11. A lit key means that sound is playing. The first four kit tracks each have their own
sound mutes, and the row shows how many are off. A muted sound still drives the pump, and its key still plays when
you press it. To change scenes from any page, hold **HOME** and turn **PRESETS**.

The Mix page has mutes of its own, for playing live: they mute a track's sound at the mixer, not its notes, and no
scene changes them (see [Mix and master](#mix-and-master)). A track can be muted in both ways at once.

<img src="img/screen-song.png" width="240" alt="The Song page: S1, S1 and S2 in a row, a bar each, looping" title="The song">

The knobs on Arrange:

- **KNOB 1** sets the tempo. Hold **HOME** while you turn it for tenths.
- **KNOB 2** sets the groove type: swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway or
  swell.
- **KNOB 3** sets the groove amount of the selected track's pattern, from −99 to 99 (the same as GROOVE on Steps).
- **KNOB 4** sets the selected track's pattern in this scene ("T2 PAT"). **ALGORITHM** picks the track. While it
  plays, the new pattern comes in at the track's next bar line. Use it to set a scene's patterns track by track
  without leaving Arrange. With the MOD track picked, it sets the scene's MOD pattern ("MOD PAT"), or none ("-").

The last row, MD, is the MOD track: the scene's MOD pattern and where it is.

You'll find the click on **REC**'s knobs.

Turn **SELECT** for the Song page. Press a white key to add that scene after the selected slot. Press **OCT+** for
scenes 17 to 32. The knobs move to the new slot, which plays as many bars as the one before it. The first slot
plays four.

- **KNOB 1** picks the slot.
- **KNOB 2** changes its scene.
- **KNOB 3** sets how many bars it plays, from 1 to 64. A bar is always 16 sixteenths, whatever the patterns'
  lengths, so a 64-step pattern takes four bars.
- **KNOB 4** sets whether the song loops or stops at the end.

The song follows the scenes, and so does the MOD track: a slot whose scene plays another MOD pattern starts it from
step 1, and a slot with the same MOD pattern carries it on, so a sweep can span a slot of 32 bars and go on through
the next.

Press **PLAY** on the Song page to play the song from the selected slot. To play it from the top, pick PLAY SONG in
the **SEL** list. As the song plays, a bar along the bottom of the playing slot fills up over its bars. The **SEL**
list can also insert the scene that is playing (INSERT SLOT), repeat the selected slot right after itself
(DUPLICATE SLOT), delete a slot or clear the song.

## The aux tracks

Turn **ALGORITHM** past T8 to reach the aux tracks. Each one has its own page under **EDIT** and its own steps
under **SEQ**.

- **COND** is the conductor. Its knobs are key, scale, keys to and snap. Keys to picks an instrument track that also plays
  the conductor's keys. Snap puts the notes of the tracks that follow diatonically in the scale; off, a note outside it keeps its sharp or flat. Play a chord on its keys and the tracks that follow move to it. Its steps hold the chords
  you played: press **SEQ** and a white key. Set the track scale to 4 so each step lasts a beat, or to 16 for a
  bar. Page 2 is the routing, where black keys 1 to 8 turn each track on or off. Its **SEL** list sets how each
  track follows:
  - **no** doesn't follow.
  - **diatonic** moves by the chord's scale degree.
  - **transpose** moves the same distance in semitones.
  - **harmony** moves each note to the nearest note of the chord itself.
  - **degree** uses each note's place in the scale to pick a note of the chord: root, third, fifth and so on,
    round and round, kept in the note's octave.

  The last two are the harmony modes. The conductor's Engine page shows the chord it hears beside the degree. Drum
  tracks never follow.

  Page 3, **Follow**, takes the chords from a track instead. Press that track's black key, or turn **KNOB 1**.
  Press the key again to turn it off. Each time the track plays, its notes set the chord. That's all the notes on
  a step, or the keys held, so a chord part sets the whole chord and a single note sets its triad. This way a chord
  part or a bass line can lead the others. The degree comes from the note's place in the scale, not its octave, and
  the other tracks move the nearer way. In C major, a G takes them down a fourth and an F takes them up a fourth.
  A single leading note is taken as the root of its diatonic triad. In C major, C gives C E G and G gives G B D.
  The leading track plays as written and follows nothing, and it still leads when muted. While a track leads, the
  conductor's own steps rest. Its keys still change the chord, until the leading track's next note. A kit has no
  notes, so it can't lead.
- **WEAVE** holds the weaves. Hold its white keys 1 to 10 to weave T1 to T8, COND and THROW. With latch on, one
  tap turns a weave on and another turns it off. Each track weaves the way its ARP's Weave page sets it, and REC
  records the weaves onto the WEAVE steps. For more, see Weave, above.
- **MOD** moves knobs over many bars. See [The MOD track](#the-mod-track), below.
- **THROW** holds the throws. The keys fire them, on the drum tracks from the lower octave and on the melodic
  tracks from the upper one. Slice tracks count as drums. Their fills play the pattern's own slices: the slice on
  the downbeat acts as the kick, the one on the backbeat as the snare, and an off-beat one as the hat. The octave
  throw takes them up. A step writes the last throw you played. **KNOB 1** is latch. With it on, a key turns its
  effect on and off.

| Key of the octave | Effect |
| --- | --- |
| white 1 | mute: silences the group |
| white 2 | stutter: a fast loop from where the throw starts |
| white 3 | repeat: a slow loop |
| white 4 | echo: the loop repeats and fades |
| white 5 | build: a fill that builds |
| white 6 | floor: four on the floor |
| white 7 | jumble: a random fill |
| black 1 | warble: high-passed drums, vibrato on melodic notes |
| black 2 | pan: the sounds move across the field |
| black 3 | octave: drums an octave up, melodic tracks an octave down |
| black 4 | chop: short notes |
| black 5 | ring: long notes |

  When you let go of a loop throw (stutter, repeat or echo), the track comes back in time, at the step it would
  have reached if it had never looped. To have it stay where the loop left it instead, press **GLO**, open Setup's
  **SEL** list and set LOOP THROWS to "drift". The track then stays out of step with the others until a scene or
  the transport sets it straight.

  You can also throw from any track. The last page of **FX**, Throws, has the same keys and the latch.

- **FX I** and **FX II** are the two send effects. Selected with **ALGORITHM** on Mix, **EDIT** has the effect's knobs and
  the return, and page 2 its high-pass, low-pass and, on FX I, the send into FX II. See [FX I and FX II](#fx-i-and-fx-ii).

### The MOD track

The MOD track moves knobs while the song plays: a filter opening over 32 bars, a send pushed for a bar, the master
filter closing on the drums before a drop. It has no sound and no notes, only lanes. A lane is one knob and a value
on the steps you choose. Lanes live in the project, so a loop can change slowly with your hands off the knobs.

Turn **ALGORITHM** to MOD and press **SEQ** (or **EDIT**) for its page, Lanes. It has eight patterns, like any
track. Each pattern has up to eight lanes, its length (1 to 64 steps, **KNOB 2**) and its scale (**KNOB 3**: a step
is a sixteenth, an eighth, a beat ... up to a bar). At a bar a step, 64 steps last 64 bars. **KNOB 1** picks the MOD
pattern the scene plays, or none ("-"). A new scene starts with none, so a lane plays only where you put it. With
none, the page says so: turn **KNOB 1** to pick a pattern for the scene, and its lanes appear. The page shows the
lane you picked as a line in its knob's colour (a track's colour; the master, FX I and FX II in white) over the
pattern's steps, with its values as dots and the playhead. Under it, the grid follows the scale: at a sixteenth a
step, a tick on each beat and a line on each bar; at a beat a step, a line on each bar; at a bar a step, a tick on
each bar and a line every four bars. The top right says which lane it is, its shape, and the pattern's length
("1/2 smooth, 32 bars"). **ALGORITHM** picks the lane. Turn it past the last lane (or the first) to go on to the next
track.

<img src="img/screen-mod.png" width="240" alt="The MOD track's Lanes page: T2 cutoff in T2's colour, a ramp lane from step 1 to step 9 then held, a line on each bar, the playhead at step 4, 1/1 linear, 4 bars; KNOB 1 P1, KNOB 2 16 steps, KNOB 3 4 (a beat a step), KNOB 4 STEP and a dash: no step tapped yet" title="A lane">

**Add a lane.** Press **SEL**. Its list has three parts: "lanes" (each lane, with its knob and its shape: press
**SEL** on one to pick it), "this lane" (the lane you picked, named: its SHAPE, its target, REMOVE LANE and
CLEAR LANE) and "new lane". Under "new lane", pick the TRACK (T1 to T8, FX I, FX II or master), the PAGE and
the KNOB with **ALGORITHM**, as you would find the knob on its own page, then pick ADD LANE. Or pick LEARN and turn
the knob you mean, on any page: it becomes the lane, and the Lanes page comes back. A lane can move any knob of a
sound (a kit's keys too), FX I and FX II, and the master's: EQ, Master FX, the master filter and Master out. Knobs
that pick something (an engine, an effect, a type, a model) can't be lanes.

**Move a lane to another knob.** Under "this lane", turn **ALGORITHM** on TARGET TRACK, TARGET PAGE or TARGET KNOB:
the lane moves at once to the next knob there that can be a lane (and that no other lane of the pattern has). Or pick
LEARN TARGET and turn the knob you mean, on any page. The lane keeps its steps and values (kept inside the new knob's
range), and the knob it left goes back to its own value.

**Values.** The white keys are the pattern's steps, and **OCT−** and **OCT+** show its other bars. A step's key is
lit when the lane has a value there. Tap a step to put the knob's value now on it, and tap it again to take it off.
Hold a step and turn **KNOB 4** to set its value; the knob reads in its own units, as on its page. Without a step
held, **KNOB 4** sets the step you tapped last (it is outlined, and the knob reads STEP and its number). Here
**KNOB 4** only ever sets the lane's values: it never moves the knob itself, which you play on its own page. With
steps held, **SEL** takes their values off.

**Shape.** How the lane goes from one value to the next: **step** (it jumps at each value), **ramp** (an even
line), **slow start** (slow, then fast), **slow end** (fast, then slow) or **smooth** (slow at both ends, an S). A new
lane starts smooth; a lane from a project saved before shapes is a ramp (it was a glide). On the Lanes page, turn
**PRESETS** for the next shape (after smooth comes step again), and the curve on the screen takes it. In the **SEL**
list, it is the SHAPE row under "this lane": turn **ALGORITHM** to go through them. A moving shape goes from each value
to the next over the steps between. After the last value, the knob stays there until the pattern comes round. Before
the first value, a step lane leaves the knob alone, and the others move there from wherever the knob is. Change a
value while the lane plays and it follows at once: it goes from where the knob is now to the new next value, in its
shape.

**Record it.** While it plays, hold **REC** on Lanes and turn **KNOB 4**: the knob's moves are written on the steps
as they play.

**What you see.** While a lane holds a knob, the knob shows the value playing, moving with the lane, wherever it is
drawn (the knob's page, the Master filter's curves, an effect's picture, Mix), with a thin tick on its bar where the
knob itself is set. This is part of MOD VIEW: with MOD VIEW off, the knob shows its own value and the value playing is
a red dot, as a lock's.

**Who wins.** A knob you turn by hand wins: it takes the knob back until the lane's next value, starting from the
value playing (so it doesn't jump), and that is now the knob's own value. Next comes the lane, from its first value
on. While a lane holds a knob, the pattern's own locks and motion on that knob wait. They aren't changed, and they
play again when the MOD track lets go. Last comes the knob's own value.

**Scenes, the song and the mute.** When a scene (or a song slot) starts another MOD pattern, it starts from step 1.
When it has the same MOD pattern as the one playing, the pattern carries on where it is, so a sweep can run across
scenes. When the MOD track lets go of a knob, the knob glides back to its own value (or the pattern's lock on it):
with a scene of none ("-"), with the mute (black key 11 on Arrange), with a pattern that has no lane on that knob,
and when you remove the lane. A lane of the next pattern on the same knob carries on from where it is instead. When
the mute ends, the lanes pick up from where the pattern is. When you stop, every knob goes back to its own value, as
the locks do. The MOD track has no MIDI channel. It sends no CCs, and a lane's moves
are not sent out as the knob's CC.

The lanes share their room with the locks and motion: the project holds 96 in all.

## Mix and master

Press **GLO** for the Mix page, with a meter for each track. Each black key belongs to its track, and its mutes are
the mixer's: they turn the track's sound off, not its notes. The track keeps playing underneath, so what is already
in FX I and FX II rings out, and the mute stays as it is whatever scene plays or the song does. The project keeps
these mutes when you save it; the scenes don't. (Arrange's black keys mute notes, scene by scene.)

- Tap a black key to mute the track's sound: its own sound and its sends to FX I and FX II go off, faded over a few
  milliseconds. Tap it again to have it back. A crossed speaker takes the place of the track's number, and its fader
  dims.
- Hold **SEL** and tap a black key for **wet only**: the track's own sound goes off, but its sends stay on, so you
  hear only its reverb and echoes. A "W" takes the place of its number. Do it again, or tap the key, to have it back.
- Hold a kit track's black key and press white keys 1 to 11 to mute its sounds one by one, in the same way. A lit
  white key means that sound is heard.
- Hold a black key to solo the track until you let go: every other track is muted at the mixer. Hold several to
  solo them together. Each one you let go leaves the solo, and when you let go of the last one, the tracks come
  back as they were. A soloed track is heard even if you had muted it. Tap a black key twice and its track stays
  soloed after you let go, on every page, and **SOLO** shows at the right of the meters. It stays until you tap a
  track's black key on Mix again or mute another track there.

A black key is lit when its track is heard, dim when it is wet only, and off when it is muted at the mixer or left
out of a solo. FX I and FX II's black keys only pick them: they have no mute. A track whose notes are muted in the
scene is dimmed, with a bar under its number, and its meter still moves, in gray, while its steps go by, so you can
tell it from an empty track. The knobs are the sends to FX I and FX II, the pan and the level. On a drum track, you
set the sends for each key, on the Sends page of **FX**.

Turn **SELECT** for more pages:

- FX I and FX II, the two send effects (see [FX I and FX II](#fx-i-and-fx-ii)).
- Master EQ has low, mid and high (64 is flat) and **drive**: 0 is off; turning it up drives the whole mix, up to
  +8 dB, into a soft clipper just before the limiter. Up to about 6 dB under the ceiling nothing changes; above that
  the peaks are rounded off smoothly, so the mix gets louder and denser, the kick's and snare's tips shaved and a
  little grit added. Its column at the right of the page shows how hard you push (from the bottom), and a grey bar
  hanging from the top shows how deep into the clipper the loudest peaks go right now: no bar, nothing is touched;
  a short bar, the peaks are just being rounded; a bar that keeps reaching the bottom means the peaks are flattened
  against the ceiling (several dB taken off them) and you hear it as distortion, so push less.
- Master FX has one effect on the whole mix (see [Effects](#effects)).
- Master filter has DJ filters on the drums, on the synths and on the whole mix (below).
- Master out has the drums' level, the melodic tracks' level, the compressor and the pump. The **SEL** list on
  these pages lists their knobs, page by page, along with what the pump follows, its release and accent, and the
  master level.

On Setup, the knobs set the lights, the MIDI clock, sending MIDI notes and the theme. The clock is internal, receive
or send (see MIDI, below). Sending notes is on to start with. The theme is b/w to start with, or tape deck or
blueprint. The page also shows where the tempo comes from (LOOM-8, or a MIDI clock coming in), the USB audio level,
the autosave, Bluetooth audio, the Bluetooth MIDI device (see Bluetooth, below) and LOOM-8's version, which is also
the first line under the projects in the **SEL** list. The **SEL** list on Setup has the FM-1's own settings, in three groups:

- Bluetooth: BT MIDI, MIDI DEVICE, BT AUDIO and AUDIO DEVICE.
- USB and MIDI: the USB audio level, CLOCK, NOTES, CC IN, CC OUT and PROGRAM CHANGE OUT.
- LOOM-8: LIGHTS, THEME, LARGE TYPE (bigger text on the pages), AUTOSAVE, LOOP THROWS, MOD VIEW (see [The synth pages](#the-synth-pages)) and CPU, then ALL NOTES OFF.

CPU sets the FM-1's processor speed: 360 MHz, as it comes, or 396 MHz for about 10 % more room for voices and
effects. The new speed starts the next time you turn the FM-1 on ("(restart)" shows until then). 396 MHz is the
top speed the chip's maker gives, and they don't use it for mass production, so it's off to start with; it uses a
little more battery and makes the FM-1 a little warmer. If the FM-1 can't start at 396 MHz, it starts at 360
instead.

All of Setup's settings, the theme too, belong to the FM-1, not the project. Every project you load or start keeps
them as you left them. On every page, the header shows the scene playing ("S3") before the tempo. You'll find the
projects in **GLO**'s **SEL** list and the count-in on **REC**'s knobs.

**LFO** comes after Master out. It's the shared LFO. The project has one, and it moves the tracks you give it. Use
it to open the filters of a few tracks together in a single sweep, or to breathe across a 16-bar section of a
one-bar loop.

- **KNOB 1** sets the shape: off, sine, triangle, saw up, saw down, square or random.
- **KNOB 2** sets the rate, from 16 bars to a sixteenth in time with the tempo, or 0.02 to 10 Hz free.
- **KNOB 3** sets how much, in either direction.
- **KNOB 4** sets what it moves: cutoff, resonance, pitch (up to 12 semitones), pan, volume, the FX I or FX II
  send, or Insert 1's first knob ("insert 1").

Black keys 1 to 8 pick the tracks it moves, and they light up. The LFO starts again from the beginning when PLAY
starts, so a long sweep lines up with the bars. On a kit, it moves every sound, or just one. White keys 1 to 11
pick the sound, such as a hat's pitch or the snare's send, and white key 12 goes back to every sound. Insert 1 is
the whole kit's.

**Master FX** puts one effect on the whole mix, after the EQ and before the compressor: any effect of the list the
inserts and FX I and FX II use. See [Master FX](#master-fx).

**Master filter** has three DJ filters, one knob each. **KNOB 1** filters the drums: every kit track, and what they
send to FX I and FX II, so their reverb and echoes follow the filter (what is already ringing in FX I and FX II rings
out). **KNOB 2** filters the melodic tracks, the synths, and what they send, before the drums and the FX returns join
them. **KNOB 3** filters the whole mix, returns and all, after the compressor and the pump and before PUSH and the
limiter. Turn a knob left of the middle for a low-pass that closes from 20 kHz down to 60 Hz, or right of it for a
high-pass that opens from 20 Hz up to 8 kHz. In the middle (62 to 66) the filter is off and the sound is exactly as
without it, and a new project starts there. **KNOB 4** sets the resonance of all three, up to a strong peak at the
cutoff. The level is made up for it, so a resonant sweep doesn't jump. A filter glides as you turn it, by hand or
over MIDI, and fades in when you leave the middle. To take the drums out for a breakdown, close KNOB 1 to the left
and leave the bass and chords playing; thin the synths with KNOB 2 under a full kick; or open the mix's high-pass for
a build and drop it back to the middle on the one. The screen draws each filter's curve, and each knob's bar grows
from the middle: to the left for a low-pass, to the right for a high-pass.

A kit's sends go through its own filter too (its dynamic filter on Filter, under **ENV**), as its sound does. Its
inserts don't reach its sends: a kit with drive on Insert 1 sends its clean hits to FX I and FX II.

**Pump** is Master out's fourth knob. It lowers the mix each time the kick plays, by up to 24 dB, and lets it swell
back up, for the big-beat breathing of house and French touch. When a kit drives it, through its kick or as a kit
track, it lowers the melodic tracks and leaves the drums alone, so the kick keeps its punch. When a melodic track or
the metronome drives it, it lowers everything. Accented kicks pump harder. The pump works even with comp at 0, and
even when the kick is muted. So a silent kick can drive it: write a kick on a track, mute it, and the mix breathes
to a beat nobody hears. At 0 it is off, and a new project starts there. Its **SEL** list has these rows:

- **pump by** sets what drives it. **kick** is any kick of a kit: black key 1, or any key with the kick model.
  **T1** to **T8** is that track. On a kit, that means its kicks, so one kit's kick drives it and another's
  doesn't. On a melodic track, it means any note, whether a bass, a chord or a muted ghost track. **metronome** is
  the click, on every beat while it sounds.
- **release** sets how fast the mix swells back, from 10 ms to 1.5 s. It starts at 107 ms. Long releases breathe
  across the beat, and short ones only nick the kick's tail.
- **accent**, when on, makes each hit pump by its velocity, so a soft hit pumps about half as deep as a full one.
  When it's off, every hit pumps fully.
- **master level** sets the output level, which is the drive into the limiter. 100 is unity.

This pump works on the whole mix. A track's own pump LFO (above) still ducks just that track. Use it for a bass that
gets out of the kick's way while the rest plays on.

<img src="img/screen-mix.png" width="240" alt="Mix: a meter for each track while playing; knobs fx I, fx II, pan and level" title="The mixer"> <img src="img/screen-sends.png" width="240" alt="FX&#x27;s Sends page: the track&#x27;s sends to FX I (delay) and FX II (reverb lush), its pan and level" title="The sends"> <img src="img/screen-master.png" width="240" alt="Master EQ: low, mid and high, flat at 64" title="Master EQ"> <img src="img/screen-master-filter.png" width="240" alt="Master filter: three curves, the drums' a resonant low-pass at 5.8 kHz, the melodic group's and the mix's high-passes at 73 Hz; knobs drums LP 5.8 kHz, mel HP 73 Hz, mix HP 73 Hz, res 90" title="Master filter"> <img src="img/screen-master-out.png" width="240" alt="Master out: bars for drums, melodic, comp and pump; knobs drums 100, melodic 100, comp 30, pump 4.0 dB" title="Master out">

### Bluetooth

LOOM-8 can play through Bluetooth headphones or a Bluetooth speaker, and it can connect to a Bluetooth MIDI keyboard
or controller. Setup shows both. **BT audio** says off, the device playing, or what it is doing. **BT MIDI** says
off, on, or the MIDI device connected. Press **SEL** on Setup and the list opens on BT MIDI. Its Bluetooth rows
come in two pairs:

- **BT MIDI** turns Bluetooth MIDI on or off. Turn **ALGORITHM**, or press **SEL**. When it's off, the FM-1 stops
  showing up as a Bluetooth MIDI device and lets go of any computer, phone or MIDI device connected. Bluetooth audio
  keeps working. It is on to start with.
- **MIDI DEVICE** shows the MIDI device connected, "choose", or "BT MIDI off". Press **SEL** to choose one. If BT
  MIDI is off, turn it on first.
- **BT AUDIO** turns Bluetooth audio on or off. Turn **ALGORITHM**, or press **SEL**. Turning it on connects the
  device you used last.
- **AUDIO DEVICE** shows the headphones or speaker playing, or "choose". Press **SEL** to choose one.

**Headphones and speakers.** Put the headphones or speaker in pairing mode, then press **SEL** on AUDIO DEVICE. The
list's first line tells you what to do. It says "looking for devices..." while LOOM-8 looks, "pick one and press
SEL" once it has found some, or "none found. Turn on pairing". The devices you've used before come first,
marked "paired". The one in use says "playing" or "connecting". After them come the ones it found, marked
"new". Turn **SELECT** to one and press **SEL** to connect. A new one is paired and remembered, and LOOM-8 remembers
four. While Bluetooth audio plays, the FM-1's own speaker and headphone jack are silent. The sound reaches your ears
150 to 300 ms after you play, so use it for listening, not for playing in time.

- **LOOK AGAIN** looks for devices again. The sound stops for a moment while it looks, because the radio can't look
  and play at once.
- **FORGET** forgets a remembered device. Pick it with **ALGORITHM** and press **SEL**. LOOM-8 asks first.

LOOM-8 keeps both settings over a restart. BT MIDI stays off if you switched it off, and when BT AUDIO is on,
LOOM-8 connects the device you used last again. A new project, and every project you load, keeps them as they are.

**MIDI devices.** Switch the keyboard or controller on, then press **SEL** on MIDI DEVICE. LOOM-8 looks for
Bluetooth MIDI devices while the list is open, and its first line says so. The ones it finds are marked "found".
Turn **SELECT** to one and press **SEL** to connect. Its notes and CCs play LOOM-8 as a computer's would, and what
LOOM-8 sends goes to it too. To let it go, press **SEL** on MIDI DEVICE again, then on DISCONNECT. LOOM-8 has one
Bluetooth MIDI link at a time, so while a computer or a phone is connected to the FM-1, it can't connect to a
device.

In both lists, **SAVE** connects the device picked, as **SEL** does, and **HOME** goes back.

**Pairing codes.** When a phone or an app asks for a code to pair with the FM-1, the header shows it on every page
("PIN 042613"), and the screen reader says it. Type it on the phone.

### MIDI

LOOM-8 speaks MIDI over USB and over Bluetooth, and it works the same on both. What comes in from either one plays,
and what LOOM-8 sends goes out on both.

**Bluetooth.** While LOOM-8 runs, the FM-1 shows up as a Bluetooth MIDI device, unless BT MIDI is off. It's named
"FM-1" and four letters and digits of its own ("FM-1 5132"). The name is the same every time, so you can tell two
FM-1s apart. On a Mac, open Audio MIDI Setup, choose Window, Show MIDI Studio, click the Bluetooth button, and press
Connect next to your FM-1. On an iPhone or iPad, connect from the app you play with. Most have a Bluetooth MIDI
button in their MIDI settings. Bluetooth bunches messages together, so LOOM-8 plays a clock that comes over
Bluetooth by the times the sender stamped on it. The tempo is as steady as over USB, but about 75 ms late. To line
LOOM-8 up with your DAW, set the DAW's clock delay (or MIDI sync offset) to send the clock about 75 ms early. Notes
and CCs play as they arrive.

**Clock.** Setup's **CLOCK** knob decides who keeps time:

- **receive** is the setting to start with. LOOM-8 follows a MIDI clock coming in, with its Start, Continue and
  Stop, and sends no clock. With no clock coming in, it plays at its own tempo. Half a second after a clock stops,
  it goes back to its own tempo.
- **send** has LOOM-8 keep time and send its clock, with Start, Continue and Stop, over USB and Bluetooth. It
  ignores any clock or Start and Stop coming in.
- **internal** has LOOM-8 keep time without following or sending a clock.

A project from 0.7 or older that sent the clock opens on send, and one that didn't opens on internal.

Each track has its own channel. T1 to T8 are on channels 1 to 8, FX I on 9, FX II on 10, and the master and the
scenes on 11. Notes on channels 12 to 16 play whichever instrument track is selected. If the conductor or the throws
track is selected, they play the last instrument track you had. LOOM-8 never sends on 12 to 16. Notes on 9 and 10
do nothing. Pitch bend on a track's channel (or on 12 to 16) bends that track up to 2 semitones either way.

You can also record LOOM-8 on a computer over USB, as an audio input with ten channels at 44.1 kHz. Channels 1
and 2 carry the master, as you hear it. Channels 3 to 10 carry tracks 1 to 8, one track each, so you can record
every track on its own. Each track's channel has the track at its level, before its pan, with its own filter and
inserts. The sends' effects and the master's EQ, Master FX, filters, compressor and pump are only on channels 1 and 2. A
muted track's channel is silent (muted on Arrange or at the mixer). To set the level of all ten, use USB audio on Setup's **SEL** list. With
**follows volume**, MASTER sets it. With **full level**, the speaker follows MASTER and the recording stays at full level.
With **stereo**, the master is recorded at full level as with **full level**, and channels 3 to 10 are silent. Use it when
you only record the master: sending the tracks takes some of LOOM-8's time, which a busy song may need.

On Windows, a DAW such as Reaper uses one audio driver at a time. With WASAPI or ASIO, LOOM-8 and the device you
listen on must run at the same rate. Most headphones and speakers are set to 48 kHz, so set yours to 44.1 kHz too:
open Windows' Sound settings, choose the output device, and set its format to 44100 Hz. If it has to stay at
48 kHz, choose DirectSound in your DAW instead, which converts between the two rates. A bridge such as ASIO4ALL also
converts, but what you hear through it can distort. The recording itself stays clean.

The TRS jack is MIDI in. Everything that comes in over USB works from it too, except SysEx: notes, CCs, Program
Change, and MIDI clock with start and stop. The FM-1 has no MIDI out jack, so LOOM-8 sends only over USB and
Bluetooth.

Each track's **SEL** list on **EDIT** has MIDI OUT. With it on, the track's notes go out on its own channel, as
long as Setup's NOTES is on too. MIDI OUT is on in a new project. A project from an older version that had a MIDI
channel number set opens with MIDI OUT on.

Notes that come in play the track, and record, but LOOM-8 doesn't send them back out. It doesn't send the arp or
strum they start either, so a DAW that sends them back doesn't cause a loop. The keys you play on LOOM-8 and the
sequencer's notes do go out. A track's arp, strum or hold follows the last key that played it. So if a note from
your DAW joins an arp you're holding on LOOM-8, the arp stays off MIDI out until you play a key on LOOM-8 again.

A CC moves the matching knob or switch, scaled to its range. On channels 12 to 16, it moves the knob or switch of
the selected instrument track.

| CC | Synth track | Kit track |
| --- | --- | --- |
| 7 | level | level |
| 10 | pan | pan |
| 91 / 93 | send I / send II | every sound's send I / II, moved by the same amount |
| 9 | mute (64 and up: muted) | mute |
| 74 | cutoff | the bus's hi cut |
| 71 | resonance | the bus's low cut |
| 73 | attack | kit attack |
| 72 | release | kit length |
| 75 | decay | - |
| 5 | glide | - |
| 1 | LFO amount | - |
| 76 | LFO rate (on a pump, its source) | - |
| 94 / 95 | Insert 1 mix / Insert 2 mix | Insert 1 mix / Insert 2 mix |
| 16-26 | - | mute sound 1-11 (64 and up: muted) |
| 80-90 | - | pan of sound 1-11 |
| 102-112 | - | level of sound 1-11 |

| CC | FX I / FX II | Master |
| --- | --- | --- |
| 7 | return level | level |
| 16-18 / 19 | the effect's knobs 1-3 / the return | EQ low / mid / high / push |
| 20-23 | - | Master FX: the effect / knob 1 / knob 2 / mix |
| 24-27 | - | drums level / melodic level / comp / pump |
| 28 | - | pump release |
| 29 | - | Master FX: knob 3 |
| 30 / 31 | - | Master filter: the drums' filter / the melodic filter |
| 74 / 75 | low-pass / high-pass | Master filter: the mix's filter (74) |
| 71 | - | Master filter: the resonance (all three) |
| 93 | feed into FX II (channel 9 only) | - |

A mute (CC 9, or 16 to 26 on a kit) works like a black key on Arrange: it mutes the track's notes and is saved into
the scene that is playing. The Mix page's mutes, which mute the sound, have no CC. The mutes for a kit's sounds work on the first four kit tracks, as on Arrange. While you record, a CC on
a track's parameter records into that track's own automation. That's while you hold **REC** during playback, or
after you keep recording on with **REC** and **PLAY**.

To pick scenes 1 to 32 over MIDI, send Program Change 0 to 31 on channel 11, or notes 36 to 67 (C1 up) on that
channel. This works like Arrange's white keys, and SWITCH SCENES AT decides when the change happens.

CC IN, in Setup's **SEL** list (**GLO**), tells LOOM-8 what a controller's knobs send. **absolute** is the setting
to start with, for pots and faders: a CC's value is where the parameter goes. **relative** is for endless encoders
that send relative values. On a Launchkey, set its encoders to relative. Each message turns the parameter by its
amount, in the knob's own steps, so nothing jumps when the FM-1's value and the encoder's disagree. Both of the
usual relative codes work: values around 64 (65 is +1, 63 is -1) and signed values (1 is +1, 127 is -1). Mutes
work the same in both settings, because a mute is a switch: 64 or more mutes, less unmutes, so a pad that sends 127
and 0 mutes and unmutes. Like CC OUT, CC IN belongs to the FM-1 and is kept across
projects.

CC OUT is in Setup's **SEL** list (**GLO**) and is on to start with. With it on, when you turn a mapped knob or
**SEL** row by hand, LOOM-8 sends its CC on its channel, if the track's MIDI OUT is on. FX and the master always
send. Apart from mutes, LOOM-8 never sends back what comes in. It never sends locks, automation, presets or a
kit's 91 / 93 either, because each sound's own send is a separate parameter, and it isn't mapped.

Mutes are the exception. With CC OUT on, whenever a track's mute changes, LOOM-8 sends CC 9 on the track's channel
(127 muted, 0 playing), if the track's MIDI OUT is on. It sends it however the mute changed: on Arrange, by a scene,
or by a CC 9 that came in. These are the notes' mutes; the Mix page's mutes and solo send nothing. That way a controller's mute pads follow LOOM-8. Since the value sent
back is the one that came in, it changes nothing on the controller.

PROGRAM CHANGE OUT comes after CC OUT in Setup's **SEL** list and is off to start with. With it on, when the scene changes
on LOOM-8 or when you load a project, LOOM-8 sends that scene's Program Change on channel 11. A scene change that
came in over MIDI isn't sent back.
## Saving

When you turn the FM-1 on, LOOM-8 opens the project you saved or loaded last. It saves by itself three seconds
after your last change, but only once it is stopped and silent, because writing to the flash would cut the sound.
Until it saves, the header says "unsaved" and **SAVE** lights. Press **SAVE** to save at once.

To save to another slot, hold **SAVE** and press white key 1 to 3. You can also pick SAVE TO on **GLO**'s **SEL**
list and turn **ALGORITHM** to the slot. If the slot holds another project, LOOM-8 asks first. NEW PROJECT starts
in the first empty slot. If all three slots are taken, the new project has none, and it waits for you to use
SAVE TO before it saves. To save only when you press **SAVE**, press **GLO**, go to Setup and set AUTOSAVE to off
in its **SEL** list. Every project keeps that choice.

A new project starts with a band picked at random from the factory presets. T1 gets the kit. T2 to T8 get a mono
bass, a polyphonic synth, a pad, a mono lead, keys, an effect, and a pluck, bell or voice, and every track follows the
conductor. To pick another band for T2 to T8, use RANDOMIZE SOUNDS on **HOME**'s **SEL** list. It asks first,
and it keeps your patterns, the kit and the mix. A project saves every knob as you left it, not the preset it
came from.

**Projects have no names.** Each project is its slot. **GLO**'s **SEL** list shows them as PROJ 1, PROJ 2 and
PROJ 3, each with its tempo and scenes, and marks which slots are empty and which one is open. SAVE TO shows the
slot it will save to the same way.

**Older projects.** Projects saved by 0.5-beta to 0.5.4-beta load and are converted. Their scenes go into the
thirty-two, MIDI notes are switched on, and T1 to T8 go on channels 1 to 8. Projects saved by this version don't
open in older ones.

**Backup.** You can keep the three projects, the user presets and kits, and your samples on a computer, and put
them back later. Open <https://charlesvestal.github.io/fm1-loom/backup/> in Chrome or Edge with the FM-1 connected
by USB. A backup holds the projects as they were last saved, so save anything you want in it first. Putting a
backup back replaces all three projects and the presets. LOOM-8 asks first on its screen (**SEL** yes, **HOME**
no), and only while stopped. Once you say yes, the page sends the samples too. This takes about 20 seconds, and
the sound stops while they are written. If the backup was made before the page kept samples, your samples stay as
they are. To do the same from a terminal, run these in the firmware's folder:

- projects and presets: `python3 base/tools/fm1_backup.py backup FILE --magic LM8B` and `restore FILE`
- samples: `python3 tools/loom_samples.py backup FILE` and `restore FILE` (its `restore` also takes the backup
  page's file)

To keep a track's sound, go to a sound page, hold **SAVE** and press white key 1 to 16. The sound becomes that
user preset, U1 to U16. For U17 to U64, use SAVE AS PRESET on the page's **SEL** list.

**Preset packs.** The site's Presets page (<https://charlesvestal.github.io/fm1-loom/presets/>, Chrome or Edge with
the FM-1 connected by USB) shows a library beside the FM-1's 64 user presets and 8 user kits. Open a preset pack, a
backup, or a Juno-106 or Prophet-5 bank of your own (a `.syx` file: its patches become knit sounds, there in the
page). Drag the presets and kits you want onto the FM-1's slots, or select several and click a slot to fill the slots
from there on, then press **Send to the FM-1**. LOOM-8 saves each one and says so. **Save the FM-1's presets** keeps
what the FM-1 holds as a pack, to share or to put back later. Sending replaces only the slots you filled.

## Export a song

Use the export page to make a WAV file of a project's song, or of one of its scenes played up to 16 times. Open
<https://charlesvestal.github.io/fm1-loom/export/> and open a backup there: one you saved on the backup page, or with
Save backup in the emulator. Or read it straight from the FM-1: connect it by USB, and press **Read from the FM-1**
in Chrome or Edge. That reads the projects, the presets and the samples, and changes nothing on the FM-1. The
samples take the longest, up to a minute. LOOM-8 can keep playing, but stop it first if you have changes that
aren't saved yet, so they're in the export too. Then pick the project and what to play, and press **Export**. Once through a scene is as long as its longest track that plays. Your browser plays it faster than real time, so you don't need the FM-1 for it. The file is
16-bit, 44.1 kHz stereo, at the level LOOM-8 sends to USB audio, and it goes on after the music until the reverb
and the echoes fade out. Every voice sounds in the file, so a busy song can sound fuller than it does on the FM-1.

Press **Export stems** instead for a zip of the same render: the master as master.wav, and each of tracks 1 to 8 in a
mono WAV of its own, named for its track, engine and sound. All nine files are the same length, so they line up from
the start. Each track's file is the track dry, at its level and before its pan, with its own filter and inserts.
Its sends to FX I and FX II, those effects, and the master's EQ, Master FX, filters, compressor and pump are only in
master.wav. A muted track's file is silent. These are the tracks LOOM-8 sends over USB audio.

## Page by page

| Button | Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | Keys |
| --- | --- | --- | --- | --- | --- | --- |
| HOME | Arrange | tempo | groove | amount | the track's pattern | white: scenes (OCT: 17 to 32), black: the scene's note mutes (hold a kit's: white 1-11 are its sounds); SEL: copy, paste and clear scene, randomize presets, all notes off |
| HOME, SELECT | Song | slot | scene | bars | at end | white: add a scene (OCT: 17 to 32) |
| SEQ | Steps | pattern | length | scale | groove | white: steps, black: sound (drums); SEQ held: a keyboard |
| SEQ, a step held | Steps | velocity | length | chance | pitch | white: length or more steps, black: sounds; PRESETS: the step's sound shown (drums: velocity, chance and tricks are its) |
| SEQ, a step held + ARP | Steps | trick 1 | its value | trick 2 | its value | PRESETS: the step's sound shown (drums) |
| SEQ, SELECT | Bar | quant | note | groove | shape | black: scale; SEQ held, black 1-4: jump or loop bars |
| SEQ (MOD) | Lanes | the scene's MOD pattern | length | scale | the value on the step held, or the step tapped last (REC held while playing: the knob itself, written as it moves) | white: steps (tap: a value or none; hold + KNOB 4: its value), OCT: bars; ALGO: the lane; PRESETS: the lane's shape; SEL: the lanes (SEL picks one), this lane (SHAPE, its target, LEARN TARGET, remove, clear), a new lane, LEARN |
| EDIT | Engine | the engine's four | | | | play |
| EDIT, SELECT | Play | mode | porta | bend | octave | play |
| EDIT, SELECT twice | Play 2 | | | low cut | volume | play |
| EDIT, SELECT (slice, slices on custom) | Slices | slice | start | fine | zoom | play |
| EDIT, SELECT (rayon) | Sub | fall | floor | keyscale | | play |
| EDIT, SELECT twice (rayon) | Ops | ops | ratio | depth | feedback | play |
| EDIT, SELECT (acid) | Sub | drive | type | shaper | | play |
| EDIT, SELECT (knit) | Osc 2 | interval | fine | wave | shape | play |
| EDIT, SELECT twice (knit) | Mod | sync | sweep | cross | sub | play |
| EDIT, SELECT 3 times (knit) | Levels | osc 2 | sub | noise | analog | play |
| EDIT, SELECT 4 times (knit) | Play | mode | porta | bend | octave | play |
| EDIT, SELECT 5 times (knit) | Play 2 | | | low cut | volume | play |
| EDIT, SELECT (sample, loop modes) | Loop | loop start | loop len | | | play |
| EDIT, SELECT (tartan; tulle; lace; midi) | Voices, then Morph; Sub, then Grain; Exciter; Engine 2 | see the engine's section | | | | play |
| EDIT, drum track | Engine, Key, Sends | the key's knobs; model, random, pan, volume; its fx I, fx II | | | | black: the key |
| ENV | Envelope | attack | decay | sustain | release | play |
| ENV, SELECT | Filter | cutoff | reso | env | keytrack | play; PRESETS: the type |
| ENV, SELECT twice | Filter env (not on acid) | attack | decay | sustain | release | play |
| ENV, SELECT 3 or 4 times | Mod env 1, Mod env 2 | attack | decay | release | amount | play; SEL: TARGET, SUSTAIN, LOOP |
| ENV, drum track | Envelope | the key's attack | hold | decay | delay | black: the key |
| ENV, drum track, SELECT | Filter | the key's cutoff | reso | env | drive | black: the key; PRESETS: the type |
| ENV, drum track, SELECT twice | Kit env | delay | attack | random | length | play |
| ENV, drum track, SELECT 3 times | Kit filter | low cut | comp | drive | hi cut | play; PRESETS: on or off |
| FX | Insert 1 | the effect's first | second | third | mix | play; PRESETS: the effect; SEL: the effects, its extras |
| FX, SELECT | Insert 2 | the effect's first | second | third | mix | play; PRESETS: the effect; SEL: the effects, its extras |
| FX, SELECT twice | Sends | fx I | fx II | pan | level | play; SEL: FX I, FX II (their pages) |
| FX, SELECT 3 times | Throws | latch | | | | low: drum throws, high: melodic throws |
| LFO | LFO | type | the type's three | | | play |
| LFO, SELECT | LFO 2 | the type's fourth and fifth | | | | play |
| ARP | Players | player | its first | its second | its third | play, through the player (random: Players 2 has its randomization, Players 3 the octaves down and up) |
| ARP, SELECT | Players 2, Hold | the arp's length, style, glide, stereo; hold | | | | play |
| ARP, SELECT (last) | Weave | from | pattern | rule | plays | black: the track woven in, white: its pattern; SEL: KEEP AS PATTERN |
| GLO | Mix | FX I | FX II | pan | level | black: tap to mute the sound, SEL held + tap: wet only, hold to solo (several together), a kit's held: white 1-11 its sounds; SEL: the projects, save to, new project |
| GLO, SELECT | FX I, FX II | the effect's first | second | third | return | play; PRESETS: the effect; SEL: the effects, its extras, high-pass, low-pass, to FX II |
| GLO, SELECT | Master EQ | low | mid | high | push | |
| GLO, SELECT | Master FX | the effect's first | second | third | mix | PRESETS: the effect; SEL: the effects, its extras |
| GLO, SELECT | Master filter | drums | melodic | mix | res | |
| GLO, SELECT | Master out | drums | melodic | comp | pump | SEL: pump by, release, accent, level |
| GLO, SELECT | LFO | shape | rate | amount | dest | black: the tracks it moves; white 1-11: a kit's sound, 12 all |
| GLO, SELECT | Setup | lights | clock | notes | theme | SEL: Bluetooth MIDI and audio, their devices, USB audio, loop throws, autosave, CC out, scenes out |

The aux tracks have their own **EDIT** pages:

- On COND, the first page has key, scale and link. On page 2, the black keys switch each track's routing on or
  off. Page 3 is Follow, where **KNOB 1** or a black key picks the track the chords come from.
- THROW has latch.
- WEAVE has latch.
- MOD has its Lanes page on **SEQ** and **EDIT** alike.
- FX I and FX II have the effect's three knobs and the return. Page 2 has hp, lp and the send to FX II.

## Troubleshooting

To put the FM-1 in update mode, hold **REC** while you switch it on. If you installed m-bootloader with the web
installer, the installer can reach the FM-1 from there, and holding **PLAY** instead opens m-bootloader's recovery
menu. Without m-bootloader, **REC** starts the chip's own update mode, which only the rescue below can reach.

If LOOM-8 crashes, it shows a red CRASH screen and restarts by itself a few seconds later. If you report the
problem, include the numbers on that screen (a photo is easiest) and what you were doing.

If LOOM-8 crashes twice in a row while starting, it starts in SAFE MODE instead. There's no sound, but USB works,
so the web installer can reach it. Install LOOM-8 again, or put the stock firmware back from the same page. Press
**PLAY** to try starting LOOM-8 normally again. If even safe mode fails twice, the FM-1 drops into the chip's own
update mode, and only the rescue below can reach it.

### Recovering an FM-1 that won't start

An FM-1 in the chip's own update mode shows a blank screen, and neither the web installer nor M-VAVE's updater can
see it. A script can put M-VAVE's firmware back, on a Mac, with the USB cable you already have. M-VAVE's own
M-FLASHER can do the same.

Open Terminal, paste this line and press Return:

```
bash -c "$(curl -fsSL https://raw.githubusercontent.com/hugelton/felucca-bsp/main/tools/fm1_rescue.sh)"
```

1. If a window asks to install the command line developer tools, click Install. When it's finished, paste the line
   again.
2. If it asks for a password, type your Mac password (nothing shows as you type) and press Return.
3. When it says it's waiting, plug the FM-1 in and switch it on. If it starts normally instead, switch it off, then
   hold **REC** while you switch it back on. The script catches it and checks the chip. It saves a backup of the
   FM-1's memory in the `fm1-rescue` folder in your home folder, and asks before it writes anything.
4. Type **yes** and press Return. Don't unplug anything until it says it's restarting the FM-1. The FM-1 then
   starts into its original firmware, and you can install LOOM-8 again from there.

The script downloads M-VAVE's FM-1 firmware (V16 and V15) and JieLi's flash loader, and checks them against known
fingerprints. It writes only the firmware area of the memory, never the bootloader or the FM-1's own settings, and
it checks everything it writes. Running it again is always safe. If it fails, copy everything in the Terminal
window and [open an issue](https://github.com/charlesvestal/fm1-loom/issues). If the FM-1 never shows up at all,
Felucca's [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) can still reach it. It's a small
RP2040 board wired to the USB lines.

## Screen reader

Connect the FM-1 by USB and open https://charlesvestal.github.io/fm1-reader/ in Chrome or Edge. LOOM-8 then
speaks each page, knob value, step, scene and message as it changes, and reads the whole screen when you ask. The
words it uses are published with this site, so every version reads its own screen correctly.

## Credits

LOOM-8's way of working owes a great deal to teenage engineering's OP-XY. LOOM-8 is not affiliated with teenage
engineering. It is built on fm1-base and felucca-bsp, from Felucca by Leo Kuroshita (Hügelton Instruments), and it
borrows Polly's menus and X0X's sequencer discipline. The idea for the export page came from Bloomy, gfcalvi's
fork of LOOM-8.

Cane and voile are Mutable Instruments Braids by Émilie Gillet (MIT). Acid is X0X's 303, from Open303 by Robin
Schmidt (MIT), with jc303's Devilfish ranges by midilab and dm-Rat's RAT drive by Dave Mollen (GPL-3.0). That
makes LOOM-8 GPL-3.0 as a whole. The plate reverb is after 9W9 by athousanddetails, its PlayStation modes are
PSXVerb's, and lush and lush S follow Jon Dattorro's plate, the design Mutable Instruments' Clouds and Rings use.

The factory breaks are free loops by u/FCTRYBEATS. The 909 kick, snare and clap are renders of 9W9 by
athousanddetails, and the hat is ER-99's, by Matthew Cieplak. The recorded instruments come from the Versilian
Studios Chamber Orchestra 2 Community Edition (CC0).

Bluetooth runs on Optimist's own stack by Henri David (MPL-2.0), with Android's SBC encoder (Apache-2.0), micro-ecc
by Kenneth MacKay (BSD-2-Clause), and the radio's set-up after JieLi's AC79 SDK (Apache-2.0).
