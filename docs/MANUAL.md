# LOOM-8 manual

LOOM-8 turns your M-VAVE FM-1 into a pocket groovebox: eight threads of sound on a loom of up to 256 steps.

Each track can play one of nine synths, a sample, a chopped-up break, a cloud of grains, a drum kit, or another synth over MIDI. Write patterns of up to 256 steps and give each step its own tricks and knob settings. Let the conductor lead the band through a chord progression, throw in effects as it plays, and weave two patterns into a third. Then mix it all and arrange your scenes into a song.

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
- [Questions](#questions)
- [Troubleshooting](#troubleshooting)
- [Screen reader](#screen-reader)

## Quick start

This quick start takes you from a blank project to a jam in ten minutes. Count the white keys 1 to 16 from the left, and the black
keys 1 to 11.

1. **A beat.** Turn **ALGORITHM** until the tag line says T1 kit, and press **SEQ**. Press black key 1 for the
   kick, then press white keys 1, 5, 9 and 13. Press black key 2 for the snare, then white keys 5 and 13. Press
   black key 3 for the hat, then every other white key. Press **PLAY**.

   <img src="img/screen-beat-playing.png" width="240" alt="Steps on T1 kit, playing: kick on 1, 5, 9 and 13, snare on 5 and 13, hats between; a tick for every sound on a step, the playhead lit" title="The beat playing">
2. **A bass line.** Turn **ALGORITHM** to T2, which plays the bass. Hold **SEQ** and play a low note. While you hold **SEQ**,
   the keys play like a keyboard, and LOOM-8 remembers the note you played. Let go and press white keys 1, 4, 7
   and 11 to put it on those steps. Hold **SEQ** again, play another note, let go and press white key 14. Or tap
   **REC** and play the notes one after another, and each one lands on the next step. Press **EDIT** and turn
   **KNOB 1** while it plays to hear the shape change.

   <img src="img/screen-seq-held.png" width="240" alt="Steps on T2 with SEQ held: the keys play notes, and the line above the grid says the notes a step will write" title="SEQ held on Steps"> <img src="img/screen-step-record2.png" width="240" alt="Step record on T2: the red cursor on the next step after the notes written so far; the footer says KEYS write, OCT skip or back, REC+OCT clear, REC done" title="Step record">
3. **Tricks.** Still on T2, hold white key 7 and press **ARP**. Turn **KNOB 1** to ratchet and **KNOB 2** to 3,
   and step 7 plays three hits. Let go. Now hold white key 14, press **ARP**, turn **KNOB 1** to jump and **KNOB 2**
   to "fwd or back", and the pattern starts to wander. Last, hold white key 1, press **ARP** and turn **KNOB 1** to
   cycle step, so step 1 only plays every other time around.

   <img src="img/screen-trick.png" width="240" alt="Step 7 held with ARP: ratchet 3 on the step; the knob strip shows its two trick slots and their values" title="A trick on step 7">
4. **A chord track.** Turn **ALGORITHM** to T3. Press **EDIT** and turn **PRESETS** until you find a pad you
   like. Press **SEQ**, then hold **SEQ** and three keys together. Let go and press white key 1 to put the chord
   there. To make it last half the bar, hold white key 1 and press white key 8. A line under the cells shows how
   far it reaches. Now hold **SEQ** and three keys a little higher, let go and press white key 9. Each cell shows
   the name of its chord.

   <img src="img/screen-chords.png" width="240" alt="Steps on T3: a C chord on step 1 and a D minor on step 9, each named in its cell, with a bar under the steps they last" title="Two chords">
5. **The conductor.** Turn **ALGORITHM** to COND and press **EDIT** to open the conductor. It sets the key for
   every melodic track and starts in C major. While the pattern plays, play an F, then a G, then a C, and the
   whole band follows you, in key. The lit key is the root of the chord that's sounding now, so you can see where
   the progression is. The same note in other octaves glows dimmer.

   To write a progression, press **SEQ** and turn **KNOB 3** to 4, so each step lasts a beat. Hold **SEQ** and play a chord, then let go and press a step. Do the same for
   each chord. Four steps make one bar. To let T3's chords lead instead, press **EDIT**, turn **SELECT** to
   Follow and press black key 3.

   You can also have a track play the notes of the chord. On that track, press **SEL** and set FOLLOWS CONDUCTOR
   to **harmony**, and each note moves to the nearest note in the chord. With **degree**, each note's place in
   the scale decides which note of the chord it plays instead.

   <img src="img/screen-conductor.png" width="240" alt="The conductor&#x27;s Engine page: C major, degree 0, the tracks that follow lit; knobs key, scale, keys to, snap" title="The conductor"> <img src="img/screen-conductor-follow.png" width="240" alt="The conductor&#x27;s Follow page: chords from T3, its box in its color among the tracks that follow; T3&#x27;s notes set the chord" title="Chords from a track">
6. **Throws.** Press **FX** and turn **SELECT** all the way to the Throws page. Hold a key in the lower octave to throw
   an effect on the drums. F3 mutes them, G3 stutters them, A3 repeats, B3 echoes, C4 builds, D4 plays four on
   the floor and E4 jumbles them. The upper octave does the same to the melodic tracks. Let go and the pattern
   comes back.

   <img src="img/screen-throws.png" width="240" alt="The throws&#x27; page: the two octaves of the keyboard, drums below and melodic above, with the effect held lit" title="Throws">
7. **A scene.** Press **HOME**. White key 1 is the scene you're playing. Press white key 2 to copy it into a new
   scene. Now change something. Mute the drums with black key 1, or go to T2's Steps and turn **KNOB 1** to P2 for
   a new pattern. Press white keys 1 and 2 to switch between your scenes. While it plays, the new scene waits for
   the next bar. Press its key again to switch right away.

   <img src="img/screen-arrange.png" width="240" alt="Arrange: each track&#x27;s pattern with its playhead, scene 2 playing; knobs tempo, groove, amount, the track's pattern" title="Arrange">
8. **Save.** Press **SAVE**.

Next, hold a step to see its velocity, length, chance and pitch. Hold a step and press
**EDIT** to lock a knob on it. Press **ARP** on T2 and turn **KNOB 1** to arp. Press **GLO**, turn **SELECT** to
Master out and turn **KNOB 4** to make the mix pump while it plays. To find out what a button does, hold it for a
second.

## Cheat sheet

### The words

- A **track** (T1 to T8) is one sound and its patterns. After T8 come the aux tracks: COND for the conductor,
  THROW for the throws, WEAVE, MOD for the lanes, and FX I and FX II.
- A **pattern** (P1 to P8) holds a track's steps, up to 256 of them in 16 bars. Each track has eight patterns. All the patterns in a project share room for 320 bars of steps, so long patterns take room from the others. When the room is full, the screen says NO ROOM.
- A **step** is one cell of a pattern. It holds up to four notes, two tricks, a chance and parameter locks. On a
  drum track, it can hold any of the eleven sounds.
- A **trick** is something a step does as it plays, such as pulse, hold, ratchet, flam or jump. There are fifteen,
  and a step can have two. To give a step a trick, hold it and press **ARP**.
- A **lock** is a knob value that a step sets as it plays.
- A **lane** moves one knob over many bars on the MOD track. You give it a value on the steps you choose, and it
  moves from one value to the next along a shape (ramp, slow start, slow end or smooth), or jumps straight to it.
- A **scene** (S1 to S32) sets which pattern each track plays, the mutes and the conductor's key. The mutes
  include a kit's single sounds.
- A **song** is a chain of scenes, each played for a number of bars.
- An **engine** is the way a track makes its sound. There are nine synths (knit, rayon, jacquard, bellows, tartan,
  cane, lace, voile and acid), three sample engines (sample, slice and tulle) and a drum synth called the kit. LOOM-8 SD adds multi, for
  multisampled instruments from the card.
- A **preset** is a sound to load. 176 come with LOOM-8, from seven to forty-two for each engine, and 64 are your own.
- A **player** sets what the keys do on a track: arp, strum, hold or random.
- The **conductor** is an aux track that sets the key, scale and chords for the other tracks. It plays its own
  chords, or takes them from a track's notes.
- LOOM-8 has nineteen **effects**, from drive to reverb, all in one list. Each track has two of them, in Insert 1
  and Insert 2. FX I and FX II are the send effects, and Master FX is on the whole mix.
- A **throw** is a momentary effect on the drums or the melodic tracks. To play one, hold a key on FX's Throws page.
- To **weave** is to cross one pattern with another as they play. They take turns by bars or steps, or one plays
  its rhythm with the other's notes. Set it up on the track's ARP pages, and play it on the WEAVE track.
- A **groove** is a feel for timing and velocity. Choose the type for the project, and set how much each track gets.
- **Pump** makes everything but the drums duck on each kick and swell back. Set it on Master out. A track's pump
  LFO does the same to just that track.

### How do I…

Count the white keys 1 to 16 from the left, and the black keys 1 to 11. "Hold **HOME** and press…" means keep
**HOME** down while you press the next thing.

| How do I… | Do this |
| --- | --- |
| choose a track | Turn **ALGORITHM** on any page. |
| write a beat | Press **SEQ**. On a drum track, press black key 1 for the kick, then press white keys 1, 5, 9 and 13. Black key 2 is the snare. <!-- hint: press SEQ; black 1; white 1,5,9,13 --> |
| play along with the pattern | On Steps, tap **SEQ**. The keys play the track while the steps and the playhead stay on screen, and **REC** records what you play. Tap **SEQ** again to edit steps. |
| write a note | On Steps, hold **SEQ** and play the note. Let go and press a white key to put the note on that step. <!-- hint: hold SEQ; white 3 --> |
| write a chord | On Steps, hold **SEQ** and hold the notes together. Let go and press a step. <!-- hint: hold SEQ; white 3,5,7 --> |
| choose a drum sound | On a drum track's Steps page or its **EDIT** pages, press the sound's black key. You hear it, while it plays too. To choose it without hearing it, hold **SEQ** and press the black key. <!-- hint: press SEQ; black 1 --> |
| see a step | On Steps, hold its white key. The knobs show its velocity, length, chance and pitch. <!-- hint: white 5 --> |
| write a long note | Hold the step where it starts and press a later white key. It works on an empty step and on one with notes. A bar under the cells shows how far a note reaches. <!-- hint: white 1,5 --> |
| move a step | Hold its step and press **OCT−** or **OCT+**. Each press moves it one step. <!-- hint: press OCT−, OCT+; white 5 --> |
| give a drum its own length | On Steps, hold its black key and turn **KNOB 2**. Turn it all the way up, to PAT, to follow the pattern again. <!-- hint: turn KNOB 2; black 3 --> |
| nudge a step off the beat | Hold its step, turn **SELECT** for its second page, and turn **KNOB 1** (NUDGE). <!-- hint: turn SELECT, KNOB 1; white 5 --> |
| copy and paste | On Steps, press **SEL** and choose COPY PATTERN or COPY BAR. Go to where you want it, press **SEL** and choose PASTE. To paste just the locks, turn **ALGORITHM** to "locks only" on the PASTE row. To copy one step, hold it, press **SEL** and choose COPY STEP. Then hold another step, press **SEL** and choose PASTE STEP. The copied notes are added to the ones already there. |
| make a pattern twice as long | On Steps, press **SEL** and choose DOUBLE PATTERN. The pattern now holds two copies of itself, so you can vary the second half. |
| change a step's note | Hold its step and turn **KNOB 4**. On a drum step, this plays its hits higher or lower. <!-- hint: turn KNOB 4; white 5 --> |
| put a second sound on a drum step | Hold the step and press the sound's black key. <!-- hint: black 2; white 5 --> |
| take one note off a step | Hold the step, press **SEL**, choose the note and press **SEL**. <!-- hint: press SEL; white 5 --> |
| change a step's chord | Hold the step and tap **SEQ**, then play the chord. You can let go of the step. Tap **SEQ** again when you're done. <!-- hint: press SEQ; white 5 --> |
| add a trick | Hold the step and press **ARP**. Turn **KNOB 1** to choose the first trick (pulse, hold, ratchet, velocity, ramp up, ramp down, random, glide, bend, tonality, jump, cycle lock, cycle trick, cycle step, flam), and turn **KNOB 2** to set its value. Use **KNOB 3** and **KNOB 4** the same way for the second trick. Turn a trick back to "-" to remove it. <!-- hint: press ARP; turn KNOB 1, KNOB 2; white 5 --> |
| set a cycle's pattern | Keep turning its value past "random". The same cycles come around again, first set to "not on the last pass" and then to "only the first". |
| give a step a chance | Hold the step and turn **KNOB 3**. Keep turning past 99 % for the A:B cycles, then FILL, LAST and NOT FILL. <!-- hint: turn KNOB 3; white 5 --> |
| give one drum sound a chance or a trick | On a drum track, each sound on a step has its own chance and tricks. Hold the step and turn **PRESETS** until the header names the sound, then turn **KNOB 3** or press **ARP**. The step's other sounds keep theirs. <!-- hint: turn PRESETS, KNOB 3; white 5 --> |
| lock a knob on a step | Hold the step, press **EDIT**, **ENV**, **FX** or **LFO**, and turn a knob. To clear a lock, hold **SEL** and turn that knob. The step's **SEL** list also has CLEAR LOCKS. <!-- hint: press EDIT; turn KNOB 1; white 5 --> |
| open a filter over 32 bars | Turn **ALGORITHM** to MOD and press **SEQ**. Turn **KNOB 1** to P1 so the scene plays it. Press **SEL**, choose the track, page and knob (here T2, Filter, cutoff), then choose ADD LANE. Turn **KNOB 3** to 16 so each step lasts a bar, and turn **KNOB 2** to 32. Tap step 1. Then press **OCT+** to see step 29's bar, hold step 29 and turn **KNOB 4** up. For details, see [The MOD track](#the-mod-track). <!-- hint: turn ALGORITHM, KNOB 4; press SEQ, SEL; white 1 --> |
| move a knob on the MOD track by turning it | First choose a MOD pattern with **KNOB 1**. Then, on the MOD track's Lanes page, press **SEL** and choose LEARN. Turn the knob you want, on any page. It becomes a new lane, and the Lanes page comes back. |
| clear a knob's automation | Hold **SEL** and turn the knob. This clears its motion and locks in the pattern. If you hold steps first, it clears only theirs. <!-- hint: hold SEL; turn KNOB 1 --> |
| stop every sound at once | Hold **SEL** and press **PLAY**. Every note and drum sound stops within a few milliseconds, even a long sample still ringing out. The song keeps playing, and the effects' echoes fade on their own. ALL NOTES OFF on Arrange's **SEL** list does the same. <!-- hint: hold SEL; press PLAY --> |
| see the next bar | On Steps, press **OCT+**. While you hold **SEQ**, you can try notes before you write them. The keys play at the octave set by **OCT** on the sound pages, and turning **PRESETS** changes the track's sound. <!-- hint: press OCT+ --> |
| move a whole pattern an octave | On Steps, hold **SEQ** and press **OCT−** or **OCT+**. Hold **HOME** and press **REC** to undo it. <!-- hint: hold SEQ; press OCT+ --> |
| transpose a pattern, or rotate it | On Steps, press **SEL** and choose SHIFT NOTES (semitones) or ROTATE (steps). Turn **ALGORITHM** to set how far, such as +4 or L2, and press **SEL**. |
| set the track scale | On Steps, turn **KNOB 3**. It makes each step 1, 2, 3, 4, 5, 6, 8 or 16 sixteenths long, and black key 9 makes it half a sixteenth. <!-- hint: turn KNOB 3 --> |
| change the pattern | On Steps, turn **KNOB 1**. While it plays, the new pattern comes in at the next bar line. Until then, the knob reads NEXT 1>2 and the tag line says "next P2". |
| weave two patterns | On the track, press **ARP** and turn **SELECT** one click for the Weave page. Press a black key to choose the track to weave in, and a white key to choose its pattern. Turn **KNOB 3** (KEEP) to set the rule. From then on, the track plays woven. To bring it in by hand instead, set **KNOB 4** to "on WEAVE". Then turn **ALGORITHM** to the WEAVE track and hold that track's white key. <!-- hint: press ARP; black 2; white 1; turn KNOB 3 --> |
| change the sound | Press **EDIT** and turn **PRESETS** to step through the engine's own sounds. A name like "BASS 3/11" tells you what the sound is for and where you are in the list. To change the engine, press **SEL**. |
| change the engine | Hold **EDIT** and turn **ALGORITHM**. The track loads the new engine's first sound. |
| edit a drum sound | On a drum track, press **EDIT** and press the sound's black key. The knobs set the model's own four values. Turn **SELECT** to reach the model, random, pan and volume. The play mode is on the **SEL** list. <!-- hint: press EDIT; black 1 --> |
| shape one drum | On a drum track, press **ENV** and press the drum's black key to set its own attack, hold, decay and delay. Turn **SELECT** to reach its filter. Turn **PRESETS** to choose low-pass, high-pass or band-pass, and use the knobs to set cutoff, resonance, envelope and drive. <!-- hint: press ENV; black 1 --> |
| play a sample | On a drum track, set a key's model to sample. On a synth track, press **SEL** and set ENGINE to sample. Turn the sample knob to choose the sample. |
| load my own samples | Open <https://charlesvestal.github.io/fm1-loom/samples/> in Chrome or Edge with the FM-1 connected by USB. Add, replace, rename, reorder or remove samples, then press Send. Your samples come after the factory samples, named user 1, user 2 and so on. |
| make a WAV of a song | Save a backup, then open it on <https://charlesvestal.github.io/fm1-loom/export/>. Choose the project and its song or a scene, and press Export. |
| make a MIDI file of a song or a scene | Open the backup on the same page, choose the project and its song or a scene, and press Export MIDI. |
| get the breaks back (0.7 on) | On the samples page, press Add the breaks, then Send. |
| make a kit from my own samples | Open <https://charlesvestal.github.io/fm1-loom/samples/> in Chrome or Edge with the FM-1 connected by USB, and press Connect. Under Make a kit, give each black key a drum model, a sample or a new file, name the kit and press Save the kit. Then, on a kit track, press **EDIT**, press **SEL** and choose the kit on the KIT row. |
| chop a break | On a synth track, press **SEL** and set ENGINE to slice. Each key plays one slice of the break, starting with F3. Write them on the steps in any order. To load your own break, run `tools/loom_samples.py load "amen.wav@2"`. The @2 says the loop is 2 bars long. |
| change the filter | Press **ENV** and turn **SELECT** to Filter. Turn **PRESETS** to change the filter type. |
| put an effect on a track | Press **FX** to open Insert 1. Turn **SELECT** once for Insert 2. Turn **PRESETS** to step to the next effect, or press **SEL** and choose one from the list. Use the knobs to set its three values and the mix. For details, see [Effects](#effects). |
| use the send effects | Press **FX** and turn **SELECT** to Sends to set the track's sends. To set up the send effects themselves, press **GLO** and turn **SELECT** past Mix to FX I or FX II. You can also reach them from the Sends page's **SEL** list. On those pages, turn **PRESETS** to choose the effect and **KNOB 4** to set its return. |
| put an effect on the whole mix | Press **GLO** and turn **SELECT** to Master FX. Turn **PRESETS** to choose the effect and **KNOB 4** to set the mix. |
| play | Press **PLAY** to start every track from step 1. To start from the bar on screen, hold **SEQ** on Steps and press **PLAY**. |
| record live | Hold **REC** and press **PLAY**. Recording starts from step 1 straight away, or after the count-in if you set one. With COUNT on "first note", nothing moves until you play, and your first note lands on step 1. |
| record while playing | While it plays, tap **REC** and play. Recording stays on until you tap **REC** again. To record only for a moment, hold **REC** and play: it records for as long as you hold it. |
| record a knob's motion | While it plays, on a sound page, hold **REC** and turn the knob. The motion is recorded for as long as you hold **REC**. |
| set the click, count-in, quantize | While stopped, hold **REC** and turn the knobs to set CLICK, COUNT, QUANT and MODE (auto, overdub, replace or extend). |
| record step by step | While stopped, on Steps, tap **REC**. The red cursor starts after the last note. Each note or chord you play is written there, and the cursor moves on. Press **OCT+** to skip a step and **OCT−** to go back. Hold **REC** and press **OCT+** to clear a step and move on, or **OCT−** to go back and clear one. Tap **REC** again to finish. |
| undo | Hold **HOME** and press **REC**. Hold **HOME** and press **PLAY** to redo. |
| set the tempo | Press **HOME** and turn **KNOB 1**. To set tenths, hold **HOME** and turn it. On any page, you can also hold **HOME** and turn **SELECT**. |
| use a throw | Press **FX** and turn **SELECT** to Throws. Hold a key in the lower octave for the drums, or in the upper octave for the melodic tracks. To record throws into the THROW track, hold **REC** while it plays. <!-- hint: press FX; turn SELECT; white 1-16 --> |
| make a new scene | Press **HOME** and press an empty white key. It becomes a copy of the scene that is playing. Press **OCT+** to put scenes 17 to 32 on the white keys. <!-- hint: press HOME; white 2 --> |
| clear a scene | On Arrange, hold the scene's white key for about a second. LOOM-8 asks first. |
| write in another meter | On Arrange, press **SEL** and set TIME SIGNATURE. Your one-bar patterns stay one bar long. <!-- hint: press HOME, SEL --> |
| switch scenes while playing | On Arrange, press the scene's white key, and it starts at the next bar. Press it again to switch at once. To wait for the end of T1's pattern instead, set SWITCH SCENES AT in the **SEL** list to "T1 end". <!-- hint: press HOME; white 2 --> |
| mute a track | On Mix, tap its black key to turn its sound off. Its notes keep playing, so its reverb and echoes ring out. The mute stays on whichever scene plays. To take the track out of one scene's arrangement instead, press its black key on Arrange. Its notes stop in that scene. <!-- hint: press GLO; black 1 --> |
| mute tracks from another page | Hold **GLO** and tap black keys 1 to 8. Hold a kit's black key and press white keys to mute its sounds. The page stays open, so you can keep turning its knobs. <!-- hint: hold GLO; black 1 --> |
| hear only a track's reverb and echoes | On Mix, hold **SEL** and tap the track's black key. Its own sound goes off, but its sends to FX I and FX II stay on, so you hear only the wet sound. To bring it back, do it again or tap the key. <!-- hint: press GLO; black 1 --> |
| mute one drum sound | On Mix, hold the kit track's black key and press white keys 1 to 11 to turn those sounds off in every scene. To mute a sound's notes in one scene only, do the same on Arrange. <!-- hint: press GLO; black 1; white 1-11 --> |
| sweep the mix or the drums with a filter | Press **GLO** and turn **SELECT** to Master filter. Turn **KNOB 3** left for a low-pass on the whole mix, or right for a high-pass. Use **KNOB 1** the same way for the drums alone and **KNOB 2** for the synths. Each filter is off in the middle. <!-- hint: press GLO; turn SELECT, KNOB 3 --> |
| make the whole mix pump with the kick | Press **GLO**, turn **SELECT** to Master out and turn **KNOB 4** (pump). Press **SEL** to choose what drives it and how fast it swells back. <!-- hint: press GLO; turn SELECT, KNOB 4 --> |
| solo a track | On Mix, hold **HOME** and press the track's black key. The other tracks are muted at the mixer. Press more black keys while you hold **HOME** to solo those tracks too. To end the solo, tap any track's black key on Mix. <!-- hint: press GLO; hold HOME; black 1 --> |
| sweep a few tracks together | Press **GLO** and turn **SELECT** to LFO, which is shared by the tracks you choose. Press black keys to choose the tracks, and turn **KNOB 4** to choose what it moves. <!-- hint: press GLO; turn SELECT, KNOB 4; black 1,2,3 --> |
| play a progression | Turn **ALGORITHM** to COND and press **EDIT**. Play a chord, and every track that follows the conductor moves to it. To write it down, press **SEQ** and press a step to put the chord there. On Steps, turn **KNOB 3** to 4 so each step lasts a beat. <!-- hint: turn ALGORITHM; press EDIT; white 1,3,5 --> |
| let a track lead the chords | On COND, press **EDIT** and turn **SELECT** to Follow. Press the track's black key, and its notes set the chord for the others. A chord part or a bass line works well. Press the same key again to turn it off. <!-- hint: press EDIT; turn SELECT; black 3 --> |
| harmonize a track to the chords | First give the conductor some chords. Play them on COND's keys, or let a track lead from the Follow page. Then go to the track you want to harmonize, press **SEL** and set FOLLOWS CONDUCTOR to harmony. Each of its notes snaps to the nearest note of the conductor's chord. With **degree**, each note's place in the scale decides which chord note it plays instead. <!-- hint: press EDIT; press SEL; turn ALGORITHM --> |
| get new sounds for the band | Press **HOME**, press **SEL** and choose RANDOMIZE T2 TO T8. Press **SEL** for yes, and T2 to T8 each get a random preset for their part. |
| save | LOOM-8 saves by itself when it is stopped and quiet. Press **SAVE** to save at once. Hold **SAVE** and press white key 1 to 3 to save to that slot. <!-- hint: press SAVE --> |
| keep a sound | On a sound page, hold **SAVE** and press a white key. The sound becomes that user preset, U1 to U16. To save up to U64, use SAVE AS PRESET on the **SEL** list. <!-- hint: hold SAVE; white 1 --> |
| add a preset pack | Open the site's Presets page in Chrome or Edge, connect, open the pack (or a Juno-106 or Prophet-5 bank), drag presets onto slots and press Send to the FM-1. |
| load a project | Press **GLO**, press **SEL**, and press **SEL** again on PROJECTS. The list shows your projects, three or, on LOOM-8 SD, sixteen, each with its tempo and scenes. Turn **SELECT** to choose one and press **SEL** to load it. Choosing an empty slot starts a new project there with random sounds. <!-- hint: press GLO, SEL; turn SELECT --> |
| listen on Bluetooth headphones | Put them in pairing mode. Press **GLO** and press **SEL**. Choose SETTINGS, then BLUETOOTH, then AUDIO DEVICE, pressing **SEL** each time. Turn **SELECT** to the headphones and press **SEL**. |

### The buttons

| Control | What it does |
| --- | --- |
| **PLAY** | Starts and stops. Every track starts from step 1. To start from the bar on screen instead, hold **SEQ** on Steps and press **PLAY**. If you change a track's scale or length, it stays in time with the others. On the Song page, it plays the song from the selected slot; hold **SEQ** and press **PLAY** there to loop the change into it. Hold **REC** and press **PLAY** to record live. |
| **REC** | While it plays, tap **REC** to record, and tap it again to stop. Hold it to record for as long as you hold it. On a sound page, the knobs you turn are recorded too. While stopped, tap it to start step recording. Hold it while stopped (or on Steps) to set up recording with the knobs: click, count-in, quantize and mode. |
| **SEL** | Opens a list of this page's settings and actions. On a **GLO** page, the list starts with PROJECTS and SETTINGS. Hold a step and press it to see the step's notes. When LOOM-8 asks a question, **SEL** means yes. |
| **HOME** | Opens Arrange. On Arrange, it opens the Song page. Hold it as a shift key. With **HOME** held, **REC** undoes, **PLAY** redoes, **PRESETS** changes scenes, and turning a knob puts it back to its default. On Arrange, holding **HOME** and turning **KNOB 1** sets the tempo in tenths instead. In a **SEL** list, **HOME** goes back one level. When LOOM-8 asks a question, **HOME** means no. |
| **SEQ** | Opens Steps. Turn **SELECT** for a second page of knobs. On the MOD track, it opens Lanes. Hold it on Steps to play the track on the keys and set what a step writes. Tap it on Steps for free play: the keys play the track while the steps stay on screen, and SEQ blinks. Tap it again, or leave Steps, to edit steps. While you hold it, **PRESETS** changes the track's sound, and **OCT−** / **OCT+** move the whole pattern an octave. Hold it on Steps or Bar and press **PLAY** to start from the bar on screen. On the Song page, it loops the change into the selected slot. |
| **EDIT** | Opens Engine. The pages go from the sound to how it plays. On most engines, page 2 is Notes (mode, glide, bend and octave) and page 3 is Output (group, low cut and volume). On rayon, tulle and acid, page 2 is Sub, with the engine's second set of knobs. Lace has Exciter there, and tartan has Voices. Play and Output come next. Rayon has its Ops page after Sub, tulle its Grain page and tartan its Morph page. A MIDI track, and a kit key whose model has eight knobs, have Engine 2. On knit, the pages are Engine, Osc 2, Mod, Levels, Play and Output. A sample track in a loop mode has its Loop page second. On a drum track, page 2 holds the key's model, random, pan and volume, and page 3 its sends. On the conductor, the pages are its key, the routing and Follow. |
| **ENV** | Opens Amp env, then Filter, Filter env and the two mod envelopes. Acid has Envelope, Filter and the mod envelopes, and a MIDI track has none. On a drum track, the pages are Amp env, Filter and Filter env for the selected drum, then Kit filter for the whole kit. |
| **FX** | Opens Insert 1, then Insert 2, which hold the track's two effects. Next come Sends, where you set the track's sends to FX I and FX II, and then Throws. The two send effects themselves are on **GLO**. |
| **LFO** | Opens LFO. Page 2 has the type's fourth and fifth knobs. |
| **ARP** | Opens Players. Page 2 is Weave on every track. With the arp, page 3 has its second set of knobs and page 4 is hold. With random, page 3 has its randomization and page 4 the octaves. A kit has no players, so **ARP** opens Weave. |
| **GLO** | Opens the GLO page you had open last, or Mix the first time. Press it on a GLO page to go to Mix. Turn **SELECT** for FX I, FX II, Master EQ, Master FX, Master filter, Master out and LFO (the shared LFO), and in LOOM-8 SD, Voices. The FM-1's settings are in SETTINGS, on every GLO page's **SEL** list. |
| **SAVE** | Saves. Hold it and press a white key to save to a slot, or to keep a sound. |
| **OCT−** / **OCT+** | Move the keys an octave. On Steps, they show the bar before or after. Hold **SEQ** and press them to move the pattern an octave, or hold a step and press them to move it to the step before or after. In step record, they move the cursor. On Arrange and Song, they put scenes 1 to 16 or 17 to 32 on the white keys. |
| **SELECT** | Turns to a button's next page. In a list, it moves up and down. |
| **ALGORITHM** | Chooses the track. On the MOD track's Lanes page, it chooses the lane first. Turning it past the MOD track brings you back to the page you were on. In a list, it changes the row's value. |
| **PRESETS** | Steps to the next item of whatever the page shows: a preset, a drum key, an effect (it stops at the list's first and last), a pattern, a drum sound, a scene. On the MOD track's Lanes page, it steps the lane to its next shape. |
| **KNOB 1–4** | Set the four values at the bottom of the screen. Hold **HOME** and turn one to put it back to its default (see below). |

Hold any button except **HOME** for a second to see a card that explains it. The two lines at the bottom of the screen always say
what each control does on the page you're on.

To put a knob back to its default, hold **HOME** and turn it on a sound, effect or mix page. A master filter goes to off, a pan to the center, an effect's knob to that effect's own starting value, a sound's knob to the engine's, and a master value to a new project's. The screen and the screen reader say the new value ("melodic off"). The knobs on Steps, Bar, Arrange, Song, the MOD pages and the lists don't reset. There, the knob turns as usual, and on Arrange, **KNOB 1** keeps setting the tempo in tenths. With a step held, **HOME** doesn't reset its locks. To clear them, hold **SEL** and turn the knob.

When you turn a master filter, a pan or a pitch through its middle, it stops there for a couple of clicks before going on, so a sweep can rest at off. A value sent over MIDI lands exactly where it says.

## Getting around

### The screen

From top to bottom, the screen has five parts.

<img src="img/screen-beat.png" width="240" alt="The Steps page stopped: the header with the page and tempo, the line of what a step press writes and the bars, the 16 cells, the tag line, the knob strip and the two hint lines" title="The Steps page">

- **The header** shows the page's button and name, then the scene playing ("S3") and the tempo, with the battery beside it. The battery turns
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

The screen comes in three themes. Choose one with THEME in SETTINGS, under SCREEN (see [The SEL lists](#the-sel-lists)). **tape deck** is warm brown-black with cream text, **blueprint** is deep blue with white lines, and **b/w** is black with white text and red. A new FM-1 starts in b/w.

Each instrument track has its own color in every theme. In b/w, T1 is pink, T2 teal, T3 yellow, T4 blue, T5 orange, T6 green, T7 violet and T8 tan. In tape deck, T1 is mustard, T2 rust, T3 olive, T4 teal, T5 blue, T6 plum, T7 tan and T8 sage. Steps with notes show in the track's color, dimmed. Whatever is sounding right now shows in the track's color at full brightness, such as the step playing, the scene playing or a meter. On Arrange and Mix, every track keeps its color, so you can tell them apart at a glance. Cream (or white) outlines show what you are touching, such as the held step, the cursor or the knob you turned. Red is used only for recording and for locks.

### The SEL lists

Press **SEL** on any page for a list of what you can do there. Turn **SELECT** to choose a row.

- A row with ↵ is an action. If it shows a value, such as the slot SAVE TO saves to, turn **ALGORITHM** to choose
  it first. Press **SEL** to do it.
- A row with ▸ is a setting. Turn **ALGORITHM** to change it at once, and press **SEL** to go back.
- A row with › opens a shorter list. Press **SEL** to open it, and **HOME** to go back.
- A dimmed row can't be used right now, and its value says why ("nothing copied"). It keeps its place, so the rows
  under it don't move.

Lists that have actions put each page's knobs one level down, under "knobs": choose a page, such as ENGINE, to set
its four knobs from the list. **HOME** goes back one level, and the page's button closes the list.

On a **GLO** page, the list starts with PROJECTS and SETTINGS:

- PROJECTS has your projects, SAVE TO and NEW PROJECT (see [Saving](#saving)).
- SETTINGS has the FM-1's own settings. In LOOM-8 SD, USB PORT comes first: **standard** for a computer, or
  **host** for a USB MIDI keyboard or controller, or a USB drive (see
  [USB devices on LOOM-8 SD](#usb-devices-on-loom-8-sd)). With host, CARD chooses where samples come from: the
  **m-card**, or a **USB drive**. With standard, CARD shows the m-card, or "not detected" without one. Then come
  BLUETOOTH (see [Bluetooth](#bluetooth)), USB AUDIO, MIDI (CLOCK, NOTES OUT, CC OUT, PROGRAM CHANGE OUT, CC IN and
  OTHER CHANNELS; see [MIDI over USB and Bluetooth](#midi-over-usb-and-bluetooth)), SCREEN (LIGHTS, THEME, LARGE TYPE and SHOW MODULATION) and PLAYING (AUTOSAVE,
  LOOP THROWS and AUDITION; see [Hear samples as you browse](#hear-samples-as-you-browse)). The last line shows LOOM-8's version.

These settings belong to the FM-1, not to the project. Every project you load or start keeps them as you left them.

### Messages

Short messages cover the header for a moment. An **i** is news, and a **✓** means something is done. An arrow
means an undo or a redo. A **?** on red is a question, waiting for you to press **SEL** or **HOME**. A **!** means
LOOM-8 couldn't do something, and the message tells you why.

<img src="img/screen-card.png" width="240" alt="SEQ held alone for a second: a card explaining the Steps page; let go and nothing changes" title="A help card">

### The tracks

Turn **ALGORITHM** to choose a track. After T1 to T8 come COND (the conductor), THROW (the throws), WEAVE and MOD. On Mix, **ALGORITHM** steps through the mixer strips instead: T1 to T8, then the effect returns FX I and FX II. On the Engine, Notes, Amp env, Filter, LFO and Players pages, the keys play the track you chose. On a drum track, the black keys are the eleven drum keys. On a kit's **EDIT** pages, the white keys are its steps (see [Kit](#kit)), and they play the drums while you hold **EDIT** or while you record. On FX I and FX II, the keys play the instrument track you chose last, so you can hear the effect.

### The lights

**PLAY** is green while it plays and red while you record. **REC** lights while you record or while recording is armed. **SAVE** lights when there is something to save, and the current page's button is lit. On Steps, the steps with notes glow and the step playing is bright. On a kit, the black keys glow for its drums and flash as they play. The selected drum stays lit, and a muted one is dark. On Arrange, the scenes in use glow and the one playing is bright. On Arrange and Mix, a track's black key is lit while the track plays. It is bright for the selected track and dark while the track is muted. On Arrange, that means its notes are muted in the scene. On Mix, it means its sound is muted at the mixer or left out of a solo, and the key is dim while the track plays wet only. Use LIGHTS in SETTINGS, under SCREEN, to choose what lights up. With **on**, the setting a new FM-1 starts with, the keys light and the other buttons glow. With **keys**, only the keys light, and with **off**, they all stay dark.

## Steps

The Steps page is where you write a track's patterns. Press **SEQ** to open it. The main band shows one bar of the pattern as 16 cells, and the 16 white keys are those cells. The
top line shows what a key press writes. On a drum track, that's the sound shown. On a synth track, it's the
remembered notes, which are the last keys you held together on a play page. On the THROW track, it's the last
effect you played. The four squares on the right are the bars. Press **OCT−** or **OCT+** to see the previous or
next bar.

<img src="img/screen-step-held.png" width="240" alt="Step 13 held on T1: its velocity, length, chance and pitch on the knobs; the footer offers its length, its sounds, the move and the lock pages" title="A step held">

- **Hold SEQ and play keys** to choose what a step writes. The keys play the track, and the keys you hold together become the remembered notes, so you can write a chord. On a drum track, the key you play becomes the sound shown. Hold **SEQ** and press **OCT−** or **OCT+** to move the whole pattern an octave. On a synth track, hold **SEQ** and turn **PRESETS** to step through the track's sounds, so you can try the notes before you write them. Letting go of **SEQ** changes nothing else.
- **Tap a white key** to put the remembered notes on that step, or to clear the step.
- **Hold a white key** to see the step. The title changes to "Step 5", and the knobs change that step instead of the pattern. If you hold it longer than a tap, the step stays as it is. Turn **KNOB 1** to set its velocity and **KNOB 2** to set its length in steps. A note that lasts until the next one starts ends just as the next begins, so you hear each note start again. Make it one step longer for the notes to run into each other. Turn **KNOB 3** to set its chance. It goes from always, through a percentage, to the A:B cycles, which play on the A-th of every B times around. They count the pattern's loops, not bars, so on a long pattern they come around slowly: 1:8 on a 128-step pattern plays once every 64 bars. On a drum track, each sound on a step has its own velocity, chance, tricks and pitch, and the knobs show those of the sound named in the header. Choose the sound with its black key before you hold the step, or turn **PRESETS** while you hold it to go through the step's sounds. Turn **KNOB 4** to set the step's pitch. On a synth track, its notes move by semitones, and a chord moves all together. On a drum track, it sets the pitch of the sound named in the header, up to 24 semitones from its key's pitch, so you can pitch the snare down without moving the clap on the same step. This is separate from the key's pitch knob and its locks. Turn **SELECT** for the step's second page, where **KNOB 1** (NUDGE) plays it up to half a step early or late, a small amount at each click.
- **Hold a step and press OCT−** or **OCT+** to move it to the step before or after, with its velocity, length, tricks and locks. Keep pressing to take it further. The screen follows it from bar to bar. Past the last step it comes around to step 1, and the pattern keeps its length. You can move a step through others, because each one is back as it was once you've moved on. If you let go on a step that has notes, yours are added to them. That step keeps its own velocity, length, chance and tricks, and its own locks come first. A step holds four notes, and LOOM-8 tells you if one didn't fit. On a drum track, only the sound named in the header moves. Hold several steps to move them together. Undo takes the whole move back.
- **Hold a step and tap a later white key** to stretch its note to that step. If the step is empty, this adds a note that long. The length is set when you let go
  of that key. Turn **KNOB 2** to take it further, up to the pattern's whole length. It moves in quarter steps up
  to 16 steps, then in whole steps up to 64, then in beats up to 256. A note held past the end of the pattern wraps around to the start. The bar
  under the cells shows how far the note reaches. An arrow marks where it carries on into another bar or comes in
  from one.
- **Hold several steps** to edit them all at once. Hold one, then press the others. Turn a knob, press a black
  key, or open a lock page or the tricks, and every held step changes. Each knob moves each step from its own
  value, and the knob strip shows the first step's. If you hold two steps and let go without editing anything,
  you stretch the note as above, so to edit a pair, turn a knob before you let go. A step earlier than the first,
  or a third step, is always added to the steps held.
- **Hold a step and press a black key** on a drum track to put that sound on the step, or take it off. With
  several steps held, it goes on all of them or off all of them.
- **Hold a step and press SEL** for a list of its notes. Choose one and press **SEL** to remove it. Choose CLEAR STEP to clear the step's notes and locks (with several steps held, all of them). The list opens on the action you used last, so the next time it's hold, **SEL**, **SEL**. The list also has COPY STEP. After you copy, hold another step (or several), and its list has PASTE STEP and PASTE LOCKS ONLY. PASTE STEP adds the copied notes and locks to what the step already has. While you still hold the step, press **OCT−** or **OCT+** to move only what you pasted. PASTE LOCKS ONLY pastes just the locks onto the notes already there.
- **Hold a step and press ARP** for its tricks (below).
- **Hold a step and tap SEQ** to play a new chord into it on a melodic track. The screen shows the keys with the step's notes lit. The keys you play together become the step's notes and replace what it held. Its length, tricks and locks stay. You can let go of the step, and it stays in this mode until you tap **SEQ** again. In this mode, press **OCT−** or **OCT+** to change the keys' octave.

### Tricks

A trick changes what a step does as it plays. To give a step tricks, hold it and press **ARP**. The knob strip shows the step's two tricks. Turn **KNOB 1** to choose the first trick and **KNOB 2** to set its value, and use **KNOB 3** and **KNOB 4** the same way for the second. Turn a trick back to "-" to remove it. If you hold several steps, each turn changes them all the same way. Let go of the steps when you are done.

Each trick can have its own chance. On the tricks page, turn **SELECT** to Chances, then turn **KNOB 2** for the first trick's chance and **KNOB 4** for the second's. They run like a step's chance: always, a percentage, the A:B cycles, then FILL, LAST and NOT FILL. The step's own chance decides whether the step plays at all, and a trick's chance decides whether its trick happens when it does. That way a hat can ratchet every time and flam on every other pass. A project holds up to seven different trick chances, and any number of tricks can share one.

On a synth track, turn **SELECT** past Chances to lock the step's player. Turn **KNOB 1** to choose arp, strum, hold or random for that step, while the track's own player stays as it is. The other knobs lock the player's settings for the step, such as the arp's rate, and turning **SELECT** shows the player's other pages, such as the arp's style and hold. The step plays through that player, and the next step without a lock plays through the track's again. Lock it on every step of a pattern to give that pattern its own player, or on a few steps for variations. Keep turning **SELECT** to go back to the tricks. You can also record it: hold **REC** while it plays and turn **KNOB 1** on Players.

On a drum track, each sound on the step has its own tricks, just as it has its own chance. The knobs show the tricks of the sound on screen. If you flam the snare, the kick on the same step still hits once, and you can ratchet the hat in fours while the snare flams. On an empty drum step, the tricks belong to the step itself, so a jump works there, and a sound you add later plays them. When you take a sound off a step, it loses its own velocity, chance, tricks and pitch there. If you put it back or record it again, it starts plain.

| # | Trick | Values: 1 to 9, then random |
| --- | --- | --- |
| 1 | pulse: plays the step again on the next steps | 1 to 9 times |
| 2 | hold: keeps the note going over the next steps | 1 to 9 steps |
| 3 | ratchet: retriggers the step | 1 to 9 hits |
| 4 | velocity | 4, 8, 16, 32, 64, 100, 112, 127, 0 |
| 5 | ramp up: the note climbs the scale each time around | 2 to 6 steps over one octave ("2 in 1 oct" .. "6 in 1 oct"), 2 to 5 over three ("2 in 3 oct" .. "5 in 3 oct"), random |
| 6 | ramp down | the same |
| 7 | random: a different note of the scale each time around | the same |
| 8 | glide: slides into the note | 10 % to 80 %, then off |
| 9 | bend | down-up, up-down, bumps, springs, fades, random 1 and 2 |
| 10 | tonality: how the step follows the conductor | ignore, transpose, oct up, 5th up, 3rd up, semi up, semi down, snap 33 %, 66 %, 100 % |
| 11 | jump: moves the playhead | to step 1, 5, 9, 13, forward, back, fwd or back, stay, align, random, then to step 17 .. 253 for longer patterns |
| 12 | cycle lock: the locks play every Nth time around | a cycle of 1 to 9 |
| 13 | cycle trick: the other trick plays every Nth time around | a cycle of 1 to 9 |
| 14 | cycle step: the step plays every Nth time around | a cycle of 1 to 9 |
| 15 | flam: a soft grace hit, then the step's own a moment later | 1 to 9 32nds of a step apart |

A step whose tonality is **ignore** follows nothing. Its notes stay as they are, whatever the conductor's chord, and harmony leaves them alone too. For the three cycles, the values carry on past random and run through the cycles twice more. In the second run, the cycle plays every time around except the last, and in the third, it plays only the first time around. A new trick starts at its default. Pulse and hold start at 4, ratchet at 2, velocity at 64, the ramps and random at "5 in 1 oct", glide at 40 %, bend at down-up, tonality at fifth up, jump to step 13, the cycles at 2, and flam at 4 32nds.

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
stay, starts the pattern around again, so the A:B cycles, the cycle tricks and the ramps keep counting inside the loop it
makes.

Past the A:B cycles, **KNOB 3** has three conditions for scene changes. A FILL step plays only in the bar before the
scene changes, so you can write a snare roll into the next scene. A LAST step plays only on the pattern's last time
around before the change. On a one-bar pattern, LAST and FILL are the same. On a four-bar pattern, LAST plays in all
four bars before the change. A NOT FILL step plays in every bar but the one before the change, so the kick can drop
out ahead of the drop. FILL and LAST also come at 75 %, 50 % and 25 %, so each change comes out a little different.
On a drum track, each sound can have its own, as it has its own chance.

A change is the song moving to another scene, or a scene you cue on Arrange while LOOM-8 plays. In the song, a slot
with the same scene as the one before it isn't a change, and the end of a song that doesn't loop is one. When you cue
a scene for the next bar line, the rest of the bar you are in is the fill. When no change is coming, FILL and LAST
steps don't play and NOT FILL steps always do. To hear a fill again and again while you write it, loop the change on
the Song page. For details, see [Scenes and the song](#arrange-scenes-and-the-song).

A cell shows its note, two notes one above the other, or the first note and how many more there are ("+2"). A
chord shows its name with its bass note underneath. If the name is too long for the cell, it is shortened: CM7
for maj7, C+ for aug, Co for dim, and Cs2 and Cs4 for the sus chords. If it is still too long (C#M7, Ebm7), the root
goes above its quality. An effect on the throw track shows three letters (PAN) above its group (drm or mel). On a
drum track, every sound on the step has a tick, and the tick of the sound shown is bright, so you can see the
whole beat while you edit one sound. A bar along the bottom of the cells shows how far a long note reaches, and an
arrow at its end means the note carries on. The tricks' letters sit at the bottom right. A percent sign marks a
chance, F a FILL step, L a LAST step and a crossed F a NOT FILL step, and a red dot marks locks. On a drum step, the percent sign means one of its sounds has a chance. The
letters show the tricks of the sound on screen, or of another sound when that one has none.

### Locks

A lock gives a step its own value for a knob. To set one, hold a step and press **EDIT**, **ENV**, **FX** or **LFO**. The knob strip becomes that module's four knobs for
the held step. Turn **SELECT** for the module's other pages. **ENV** has the envelope, the filter and the filter
envelope, and **FX** has Insert 1, Insert 2 and the sends. A knob shows "–" when the step has no lock on it, and locked
values show in red. Turn a knob to lock its value on the step, and let go of the step to go back. A lock lasts
until the next step that plays without one, and that step plays the knob's own value again.

To clear locks, hold **SEL** and turn a knob. This clears that knob's locks on the held steps. With no step held, it clears the knob's motion and locks in the whole pattern. To clear all of a held step's locks, press **SEL** and choose CLEAR LOCKS. A drum step keeps its pitch. While you record, any knob you turn writes locks on the steps as they play. Use the RAMP knob on Feel to turn a track's locks into a line, where each lock holds until the next one and moves toward it.

<img src="img/screen-lock.png" width="240" alt="Step 1 held with ENV&#x27;s filter page: the cutoff locked at 481 Hz in red; the other knobs show a dash, unlocked" title="A lock">

### The Steps knobs

With no step held, turn **KNOB 1** to choose the pattern (P1 to P8) and **KNOB 2** (PAT LEN) to set the pattern's length in steps. It goes a step at a time up to 64, then a bar at a time up to 256. A pattern longer than four bars shows its bars four at a time: press **OCT+** past bar 4 to see bars 5 to 8. Turn **KNOB 3** to set the track scale, which is how many sixteenths a step takes, from 1/2 to 16. Turn **KNOB 4** (PLAY DIR) to set which way the pattern plays: forward, reverse, ping-pong or random. Reverse keeps step 1 on the downbeat and then runs back from the last step. Ping-pong goes up and back down, playing each end once, and random plays the pattern's steps in any order. Each pattern keeps its own direction. The groove amount is on Feel.

<img src="img/screen-list.png" width="240" alt="SEL on Steps: the pattern's actions (copy to empty, copy, paste dimmed with nothing copied, clear, rotate, shift notes, double), then the bar's" title="The Steps list">

On a drum track, each sound can have its own length, so a 12-step hat can run against a 16-step kick. Hold the sound's black key and turn **KNOB 2** (DRM LEN). At first it shows PAT, which follows the pattern's length. Turn it down for a number. A number stays when you change PAT LEN, and PAT follows it. With a number, the sound goes around its own steps from the moment the pattern starts. Its length shows next to its name ("hat 12"), the steps past it are dim, and the moving light shows where that sound is. Its chances, tricks and locks go with it, and ROTATE turns it around its own length. If you add a step past the end, the sound gets longer. A sound never plays longer than its pattern, so set PAT LEN to your longest sound.

Turn **SELECT** for the second page of knobs, Feel. The steps stay on screen and the keys work as on Steps. Turn **KNOB 1** (GROOVE) to set the groove amount, **KNOB 2** (GATE) to set the note length of steps that have none of their own, as a percentage of a step, **KNOB 3** (ROTATE) to slide the pattern along its steps, and **KNOB 4** (RAMP) to smooth the pattern's locks into ramps. On a drum track, ROTATE slides only the sound you chose, so you can shift the hats against the kick. What goes past the last step comes around to the first, and locks go with their notes. The knob counts how far you've turned it. Turn it back to 0, or undo, and the pattern is as it was. If you change PAT LEN in between, the count stays, and the notes wrap at the new length from then on. The count starts from 0 for another pattern or drum sound.

Turn **SELECT** again for the third page, Euclid. It gives the track hits of its own, spread as evenly as they go, and they play along with your steps. They aren't written into the steps, so turning these knobs never changes what you wrote, and you can come back and change them any time.

- **KNOB 1** (PULSES) sets how many hits there are. At 0, Euclid is off.
- **KNOB 2** (LENGTH) sets how many steps the hits are spread over. At "pattern", they follow the pattern's loop. Turn it up for a length of its own, such as 5 hits over 7 steps against a 16-step kick. A length of its own keeps counting across the pattern's repeats, so the two drift apart and meet again.
- **KNOB 3** (OFFSET) moves the hits along, so the first one lands later.
- **KNOB 4** (VELOCITY) sets how hard they play.

On a kit, each sound has its own Euclid. Play a sound's key, or turn **PRESETS**, to choose it. So you can give the hats 5 over 8 and the kick 4 over 16. On a synth track, Euclid plays one note: the last key you played on this page.

Euclid's hits show on Steps as outlines, in steps you haven't filled. Where your step and a Euclid hit land on the same step, it plays once, as your step. Locks belong to the step, so a lock on step 5 also changes a Euclid hit there. ROTATE on Feel and in the **SEL** list turns Euclid's hits with the steps. Copying a pattern takes its Euclid with it.

Press **SEL** on either page for the actions. The pattern's actions come first, then the bar's, then the two pages' knobs under "knobs". For a row with a value, such as ROTATE's "R1", turn **ALGORITHM** to choose it, and press **SEL** to do it. PASTE stays dimmed until you copy a pattern or a bar.

- **COPY TO EMPTY** copies the pattern into the track's first empty pattern, with its locks and motion. The
  row shows which pattern that is, such as P3. The track switches to the copy in the scene playing, and while it
  plays, the copy comes in at the next bar. Use this to make a variation. On **HOME**, press an empty scene key, and
  the new scene plays the same patterns. Then use COPY TO EMPTY on the tracks you want to change. The scene you
  started from keeps the original. Undo puts the scene back on the original.
- **COPY PATTERN** copies the pattern, and **PASTE** (pattern, or locks only) pastes it where you want it. LOOM-8 reads the copied pattern when you paste, so changes you make to it in between are pasted too. A kit's steps paste only onto a kit.
- **CLEAR** clears the notes, the locks, or both.
- On a kit track, **CLEAR HAT** (or CLEAR SNARE, CLEAR KICK, after the sound you've chosen with a black key) takes
  that one sound off every step of the pattern and leaves the others.
- **ROTATE** moves every step, with its notes and locks, along the pattern. On a drum track it moves all the sounds together. Turn **ALGORITHM** to set how far, from
  L16 (16 steps to the left) to R16, and press **SEL** to do it. **SHIFT NOTES** moves every note up or down, from
  -24 to +24 semitones. It isn't there on a kit or THROW. Both keep the amount you set, and the list reopens on
  the row you used, so to do it again, press **SEL** twice.
- **DOUBLE PATTERN** makes the pattern twice as long, and it plays itself twice, locks included. A 16-step pattern
  becomes 32, so you can vary its second half.
- For the bar shown, there are **COPY BAR**, **PASTE** (the bar, or locks only), **CLEAR BAR**, which clears its
  notes and locks, **DUPLICATE BAR**, which copies it into the next bar, and **DELETE BAR**, which takes the bar
  out and moves the bars after it up, with their locks, so the pattern is a bar shorter. It works on any bar. On a
  pattern of one bar, it clears the bar instead.

Every list opens on the row you used last, until you switch the FM-1 off.

### Weave

A weave crosses what a track plays with another pattern while the song plays, without writing anything. Set up a
weave on a track, and from then on that track plays woven while the other track plays as it was. Or keep the weave for
the WEAVE track and bring it in by hand.

To set up a weave, go to the track, press **ARP** and turn **SELECT** one click for the Weave page. The keys you can use glow, and the ones you've chosen are lit. Press a black key to choose the track to weave in. Keys 1 to 8 are the tracks, 9 is COND and 10 is THROW. Press the same key again to set none. Then press a white key, 1 to 8, to choose its pattern. You can also turn **KNOB 1** (FROM) to choose the track and **KNOB 2** (PATTERN) to choose its pattern. Turn **KNOB 3** (KEEP) to choose how the two are woven. The page spells it out in words ("T1 P1 woven into T2 P1", "by rhythm: T2 P1's rhythm, T1 P1's pitch"). Only the track you set it up on changes. In this example, T2 plays woven, and T1 plays as it was. The page draws a bar three ways: the track's own steps, the other pattern's steps, and what plays. Each step is in the color of the pattern it comes from. If a pattern is longer than a bar, press **OCT+** and **OCT−** to go through its bars ("bar 2 of 4"). The last line tells you whether the weave plays (on), or which WEAVE track key brings it in. These are the rules:

| Rule | What the track plays |
| --- | --- |
| bars | its own bars and the other pattern's in turn: its bar, the other's bar ... |
| steps | its own steps and the other's in turn |
| rhythm | its own rhythm, playing the other pattern's pitches in order, around and around |
| pitch | the other pattern's rhythm, playing this track's pitches |

Each pattern loops at its own length, and the turns count from the start, so a one-bar pattern woven by bars
plays its own bar, then the other's. A track can weave with any track. On a melodic track, a drum track's sounds
become notes on a ladder from C3: the kick is C3, the snare Eb3, the hat F3 and so on. A melody's notes become a
kit's sounds. The throw track weaves only with throws. The conductor weaves too, one progression with another.

Turn **KNOB 4** (PLAYS) on the Weave page to set when the weave plays. With **always**, the default, it plays as soon as it is set up. With **on WEAVE**, it plays only while the WEAVE track's key for that track is on, whether it's held, latched, or on its steps. While a weave set to **always** is on, the line above the knobs names it beside the pattern, as in "P1 > woven T2 P5". Look there if some of a track's steps don't play. In large type, the Steps page doesn't show this line, so press **EDIT** to see it.

To play a weave set to PLAYS on WEAVE, turn **ALGORITHM** to WEAVE. White keys 1 to 10 are T1 to T8, COND and THROW. Hold one, and that track weaves for as long as you hold it. The key lights, and so does its box on the screen. Turn **KNOB 1** (latch) to make one tap start a weave and the next tap stop it. Hold **REC** while it plays, and the weaves you play are written onto the WEAVE track. Each one starts at the step where it began and lasts as long as it lasted. The song then plays them back.

On **SEQ**, the WEAVE track's steps show the tracks they weave and, underneath, for how long. Tap a step to put the tracks you last wove on it, and tap it again to clear it. Hold a step and press black keys 1 to 10 to choose its tracks, and press a later white key to set its end. Turn **KNOB 1** to choose its pattern. Each scene keeps its own. Turn **KNOB 2** to set the pattern's length, from 16 to 64 sixteenths, or the step's length with a step held. Use the **SEL** list to clear the pattern.

To keep a weave, press **SEL** on the Weave page and choose KEEP AS PATTERN. It writes the weave into the track's first empty pattern, so you can edit it like any other. To make variations, weave a pattern with a shifted copy of itself. Copy it, use ROTATE (turn **ALGORITHM** to set how far), then weave it by steps. To make a riff, weave a drum pattern's rhythm with a melody's notes.

<img src="img/screen-weave.png" width="240" alt="ARP's Weave page on T2: T2 weaves with T1, by rhythm: T2 P1's rhythm, T1 P1's pitch; rows for T2 P1's steps, T1 P1's, and what plays; on, it plays woven" title="A weave set up"> <img src="img/screen-woven.png" width="240" alt="The WEAVE track's page: ten boxes, T1 to T8, COND and THROW; T2's lit while its key is held, its weave T1 P1, rhythm" title="Weaving">

## Recording

- To record live, hold **REC** and press **PLAY**. Every track starts from step 1, and recording starts at once,
  after the count-in if you set one. The keys write steps as you play, quantized by QUANT, and a chord lands
  together on one step. Press **PLAY** to stop. With COUNT on "first note", the header shows "Play a note" and nothing
  moves until you play. That note lands on step 1, and everything runs from there.
- To record while it plays, tap **REC** and play. Recording stays on until you tap **REC** again. To record only
  for a moment, hold **REC** and play. It records only while you hold **REC**.
- While you record, any knob you turn on a sound page (Engine, Amp env, Filter, Insert 1, Sends, LFO ...) writes
  its motion onto the steps as locks as they play. To punch it in, hold **REC** while it plays and turn the knob.
  It records while you hold **REC**, and the keys record too.
- With the arp or strum on, recording writes the keys you hold, and the track's pattern is played back through the
  player.
- To record chords on the conductor, turn **ALGORITHM** to COND and record the same way. Each chord lands on the
  nearest step and replaces the chord that was there. On Steps, turn **KNOB 3** to 4 for the conductor, so that a
  step is a beat.
- To change the record settings, hold **REC** while stopped (or on Steps) and turn the knobs. Set CLICK to off, count only (clicks during the count-in, then stops once recording begins; if COUNT is off, picking it sets COUNT to 1 bar), rec only, or on. Set COUNT to a count-in of off, 1 or 2 bars, or to "first note", which waits for your first note. Use QUANT to set how far notes are pulled onto the steps. Set MODE to auto, overdub, replace or extend. Auto is where a project starts. Recording on an empty pattern, the pattern goes round at its length until you play a note. From then on, it grows by a bar each time the playhead reaches its end, up to 256 steps, so the part you play sets the pattern's length. Recording on a pattern that has notes, it adds to them, as overdub does. Overdub always adds to the pattern at its length, replace clears the steps the playhead passes as you record over them, and extend grows the pattern on every take, also from its first note. When a take that grew a pattern ends, the pattern is cut back to its last bar with notes, and never shorter than it was. While you record, Steps shows the bar the playhead is in, so you see each new bar as the pattern grows. Holding **REC** to turn them changes nothing else.
- To record step by step, tap **REC** while stopped. On Steps, the keys become a keyboard, and a red cursor marks the step they write, starting after the pattern's last note. Play a key, or several keys together, to write the step. The cursor moves on when you let go. Press **OCT+** to skip a step or **OCT−** to go back one, leaving the steps as they are. To clear steps, hold **REC** and press **OCT+** to clear the step and move on, leaving a rest, or press **OCT−** to go back and clear the step before, like backspace. On a drum track, the sound is added to the step. A MIDI keyboard (USB, Bluetooth or the jack) writes steps the same way when it plays the track on the screen, on the track's channel or on a channel no track is set to. Notes held together make a chord, and the first note's velocity becomes the step's. The notes you hold on it also become what a step tap writes next, with no need to hold **SEQ**. When you're writing a chord into a held step (hold a step and tap **SEQ**), they write that step. Tap **REC** again to stop. Step recording works on the sound pages too, with a strip of the bar along the bottom of the screen.
- Throws you hold while you record are written into the THROW track's pattern.

<img src="img/screen-step-record.png" width="240" alt="REC tapped on Steps: the red cursor waits on the step after the last note" title="Step record armed">

Hold **HOME** and press **REC** to undo the last change, and hold **HOME** and press **PLAY** to redo it. There is
one level of undo, and it covers whatever changed last. That can be a pattern with its locks (including CLEAR
LOCKS), a track's sound (or T2 to T8 after RANDOMIZE T2 TO T8), the master, or the song, scenes and weaves.

## Sounds

Each track plays one sound engine, and each engine comes with its own presets. Press **EDIT** to see the track's sound on the Engine page, and turn **PRESETS** to step through the engine's sounds. Press **SEL** for the list:

- Use PRESET to choose a preset by name. Use ENGINE to change the engine, which also loads that engine's first sound.
- RANDOMIZE SOUND gives you a random sound.
- Use SAVE AS PRESET to keep the sound as one of your 64 user presets, U1 to U64. Turn **ALGORITHM** to the slot and press **SEL**. The row shows the preset a slot holds, or "(empty)". If the slot already holds a preset, LOOM-8 asks first. For U1 to U16 there's a shortcut: hold **SAVE** and press a white key. Use RESET SOUND to set the sound back to the engine's defaults.
- To put the same sound on another track, use COPY SOUND, then PASTE SOUND on that track. As with loading a preset, the track keeps its own level, pan, player and MIDI OUT. You can paste a synth's sound onto a synth track, and undo takes it back. On a kit track, COPY KIT and PASTE KIT
  do the same for the whole kit, and COPY SOUND and PASTE SOUND copy one drum (see [Kit](#kit)).
- Use FOLLOWS CONDUCTOR to choose whether the track follows the conductor, and how: no, diatonic, transpose, harmony or degree. For what each one does to the same notes, see [Following the conductor](#following-the-conductor).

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
| degree | The note's place in the scale chooses a note of the chord. The 1st degree gets the chord's 1st note, the 2nd gets its 2nd, and so on around the chord. You hear it in the octave nearest the note. | D A F <!-- roll: 2,9,5 --> |

You can hear the difference between the modes best with a note that is not in the scale. Take C♯ in C major, with
the same chord:

| Mode | What it does with C♯ | C♯ sounds as |
| --- | --- | --- |
| diatonic | The nearest scale note to C♯ is C. Diatonic moves C up one step of the scale and keeps the note a semitone above it. | D♯ <!-- roll: 3 --> |
| diatonic, SNAP on | Moves it down to C first, then up one step of the scale. A note halfway between two scale notes goes down. | D <!-- roll: 2 --> |
| transpose | Simply moves it up two semitones, so it can land outside the scale. | D♯ <!-- roll: 3 --> |
| harmony | Moves it to the nearest note in the chord. | D <!-- roll: 2 --> |
| degree | Moves it to C, and since C is the 1st degree, it gets the chord's 1st note. | D <!-- roll: 2 --> |

With diatonic, a note outside the scale stays outside it, so when the chord's degree is 0, a C♯ plays, records and plays back as C♯. To keep every note in the scale instead, turn on SNAP with **KNOB 4** on the conductor's Engine page. It's off in a new project.

Harmony and degree need a chord. Until the conductor has played one, they behave like diatonic. A step whose
tonality is **ignore** follows nothing.

<img src="img/screen-engine.png" width="240" alt="The Engine page on T2: the engine, its picture, the preset name, and its four knobs from 00 to 99" title="The Engine page"> <img src="img/screen-play.png" width="240" alt="Notes: voice mode, portamento, bend range and octave" title="The Notes page">

| Engine | Knobs | Presets |
| --- | --- | --- |
| knit | wave, detune, voices, width | 42 |
| rayon | bright, ratio, edge, tine | 20 |
| jacquard | table, scan, bend, ripple | 14 |
| bellows | stops, pedal, rotor, rate | 9 |
| tartan | chord, spread, rotate, detune | 16 |
| cane | model, timbre, color, damp | 8 |
| lace | material, bright, damp, position | 14 |
| voile | model, timbre, color, breath | 7 |
| sample | sample, start, length, mode | 18 |
| slice | sample, slices, pitch, length | 11 |
| tulle | sample, position, spray, scan | 9 |
| acid | wave, accent, slide, tune | 8 |
| kit | the model knobs of the key shown | |
| midi | eight knobs, each sending a CC | |

The Engine page shows the track's engine and a picture of it. The picture moves as you turn the knobs, and while the track plays, it follows their motion and locks too. Below it are the four knobs, with values from 00 to 99. When you turn **PRESETS**, you get the engine's factory presets first, then any user presets you saved from it. The message tells you what the sound is for and where you are in the list, for example "PAD 3/11". The roles are bass, lead, keys, pluck, bell, stab, brass, strings, pad, voice, chord, fx, drum and loop, and a user preset shows "PRESET". Each engine's presets start from its plain sound and run through basses, leads, keys, plucks and bells to pads. Most are dry, but pads, strings, voices and bells send to the reverb, and some plucks and leads send to the delay.

Rayon, tartan, lace, acid and tulle have a second page of knobs. To reach it, press **EDIT** and turn **SELECT** once. It's called Sub on most of them, Exciter on lace and Voices on tartan. Rayon, tartan and tulle have a third page after it: Ops on rayon, Morph on tartan and Grain on tulle. Knit has three more pages instead: Osc 2, Mod and Levels.

### Knit

<img src="img/screen-engine-knit.png" width="240" alt="Engine on T3 knit, the ribbon preset: two square waves of the unison drawn; knobs wave 50, detune 20, voices 2, width 63" title="Knit">

Knit is the everyday subtractive voice. Use it for basses, brass, strings, stabs and pads. **wave** sweeps from a
saw through a square to a narrow pulse. Put an LFO on it for PWM. **voices** stacks one to seven copies of that wave
in unison. **detune** spreads their pitches, finely at first and widely toward the end, and **width** spreads them
across the stereo field. With a single voice, **detune** gives a slow drift of the pitch instead.

Osc 2 adds one more copy of the wave. To set it up, press **EDIT** and turn **SELECT** once to reach the Osc 2 page. **interval** puts osc 2 up to 24 semitones above or below the note. **fine** tunes it by up to 50 cents either way, without the drift or spread that detune brings. **detune** on the Engine page also tunes osc 2 up to 20 cents above its interval, however many voices you have. For the classic sound of two oscillators beating, set the interval to 0 semitones and add a little detune. **wave** starts at same, which makes osc 2 play osc 1's wave and follow an LFO on it. Turn it to saw, square, pulse, triangle or sine to give osc 2 a wave of its own. **shape** sweeps osc 2 from a saw through a square to a narrow pulse, as **wave** does for osc 1. It only counts when osc 2's wave is saw, square or pulse, and turning **wave** to one of those sets **shape** to match.

Turn **SELECT** again for the Mod page, where osc 2 shapes osc 1 and you choose the sub's wave. **sync** restarts osc 2 each time osc 1 starts a new cycle, so osc 2 always plays at osc 1's pitch and its interval changes its tone instead. For the SH-101's saw and pulse from one oscillator, turn on **sync** and set osc 2 to pulse in unison on the Osc 2 page. **sweep** lets the filter envelope raise osc 2's pitch, by up to 48 semitones at the envelope's peak, and with **sync** on, a sweep gives the classic sync lead. **cross** lets osc 2 move osc 1's frequency, for metallic and growling tones. It works even when osc 2's level is 0, so you hear only its effect. **sub** chooses the sub's wave: a sine or a square an octave down, or a square or a narrow pulse two octaves down, like the SH-101's. With all four at 0 or off, the Mod page changes nothing. To hear the Mod page, try the presets sync lead, rubber bass, poly sync, cross growl and step bleeps.

For the Mod page's two extras, press **SEL** and choose MOD under knobs. They come after the page's knobs. Use **OSC 1 LEVEL** to turn osc 1 down from 100% to 0, so that in a synced patch you hear only osc 2, or to balance the two oscillators either way. Use **SWEEP TO** to choose what **sweep** moves: osc 2's pitch, as it always did, or osc 1's pulse width, so the filter envelope narrows the pulse as a Prophet-5's Poly-Mod does. Both start where knit always was, so older projects and presets sound the same.

Turn **SELECT** once more for the Levels page. **osc 2** sets how loud osc 2 is, and at 0 osc 2 is off. **sub** sets how loud the sub is, and **noise** adds noise. **analog** makes knit behave more like an analog synth: each oscillator drifts slowly in pitch on its own, each note comes out a little different in pitch, brightness and envelope, the edges of the wave get softer, and the sound saturates a little before the filter. At 0, knit is exact. To hear what osc 2 does, try the presets fifth lead, pulse bass, chime keys and reed pad, and for analog, try warm poly, old strings and old lead. Knit's Play and Output pages come last, after Levels, and as on the other engines, Output has the track's volume.

Some of knit's presets come with an effect on Insert 2. The Juno-style ones (juno pad, juno brass, juno bass, juno str) have the juno chorus, and so do hoover, deep stab, liquid pad and rave stab. Dub chord has a delay, rat stab and noise burst have the rat, hypnotic and dirty reese have a phaser, and neuro has an autowah. Rumble is made for techno: put it on its own track and play a low note with each kick, and its rumble rings on under the beat.

Unison costs processing power, so it decides how many notes knit can play at once, counted over all your knit tracks:
ten with **voices** at one or two, six with more, and five at seven. One track plays at most eight of them. Sync, sweep and
cross on the Mod page count as more unison. A new note beyond that takes over the oldest one.

### Rayon

<img src="img/screen-engine-rayon.png" width="240" alt="Engine on T3 rayon, the glass bell preset: the carrier's circle with the modulator turning on it; knobs bright 47, ratio 3.5:1, edge 00, tine 23" title="Rayon">

Rayon is FM synthesis in the DX style, built from a pair of operators with an optional second pair. Use it for e-pianos, bells, mallets and basses, and add the second pair for growls, clavs, digital leads and layered bells. **bright** sets how much the modulator moves the carrier, and softer notes get less. **ratio** sets the modulator's pitch relative to the note. The left half of the knob gives a detuned 1:1 for slow beating, and the right half gives ratios from 0.5:1 to 8:1, including the inharmonic ones that make bells. **edge** feeds the modulator back into itself, which turns it from a sine toward a saw. **tine** adds a high partial that you hear as the note is struck and that dies away within a quarter of a second. The harder you play, the louder it is, and it gives an e-piano its bark.

On the Sub page, **fm decay** sets how fast the brightness falls from the start of the note, and at 0 it holds. **fm hold** sets how much brightness is left, and **keyscale** makes high notes less bright.

Turn **SELECT** once more for the Ops page, where ops 3 and 4 join the pair. **ops** sets how they join. At off, rayon is the pair alone. On stack, ops 3 and 4 move the modulator, for denser and harsher sounds such as growls, metal and digital leads. On layer, they play as a second pair beside the first, for sounds such as a bell over a soft body. **ratio** sets op 3's pitch relative to the note, from 0.5:1 to 16:1, with inharmonic ratios at the top of the knob. **depth** sets how much op 4 moves op 3, and on stack, how much op 3 moves the modulator. It falls as the brightness does. **feedback** feeds op 4 back into itself for grit. To hear the Ops page, try the presets clav, growl bass, digital, grit brass, layer pad, metal hit and bell layer.

### Jacquard and bellows

<img src="img/screen-engine-jacquard.png" width="240" alt="Engine on T3 jacquard, the spiral pad preset: the wave drawn; knobs table spiral, scan 39, bend 08, ripple 16" title="Jacquard"> <img src="img/screen-engine-bellows.png" width="240" alt="Engine on T3 bellows, the gospel preset: six drawbars, the 8-foot one lit, and the rotor; knobs stops 4, pedal 3, rotor 6, rate 7" title="Bellows">

**Jacquard** plays wavetables. **table** chooses one of nine: shapes, nasal, grit, vocal, spiral, fold, octaves, glass and chirp. **scan** moves through the table's frames, and **bend** bends the shape of the wave. **ripple** wobbles the wave with a second oscillator, slowly at first and then as fast as the note itself.

You can add your own wavetables on the samples page ("Add wavetables"), and **table** then goes on past the nine, from U1 up to U16, each shown by name ("U1 resonant"). Each one is a WAV file of one of two kinds:

- A **wavetable** has frames of 2048 samples back to back, as Serum and Vital save them. A `clm` chunk in the file can give another frame size.
- A **single cycle** is one wave that fills the whole file.

LOOM-8 keeps 16 frames, spread across the table. Each frame is 128 samples, which is 128 bytes, so a table takes 2 KB, and LOOM-8 smooths each frame to the harmonics a 128-sample wave can hold. Wavetables live in the sample bank beside your samples, and each one takes one of the 32 places your samples use, plus room in the bank. To load one from a computer, use `tools/loom_samples.py load ... wt:FILE.wav`, or `wt:FILE.wav#8` to keep 8 frames.

**Bellows** is the organ, with six drawbars, and its four knobs go from 1 to 8. **stops** chooses the registration: transistor, combo, jazz, gospel, rock, theater, pipe or church. **pedal** adds the low 16' bar, and at 1 it's left out. **rotor** sets how deeply the rotating speaker swirls, with no swirl at 1, and **rate** sets how fast it turns.

### Tartan

**Tartan** brings the Chordism chord synth to LOOM-8 as an engine. Each key plays a chord of four voices, and each voice has its own wave, level and place in the stereo field. Use it for chord stabs, pads and keys from single notes. These are its knobs:

| Knob | What it does |
| --- | --- |
| chord | Chooses the chord: octaves, fifth, minor, min7, min9, min11, major, maj7, maj9, sus4, 6/9, min6, 10th, dom7, 7b9 or half-dim. Two more, in key and conductor, follow the conductor. |
| spread | Spreads the voicing in whole semitones. At 50 you hear the chord as it is. Lower values pull the voices closer, and higher values push them wider. |
| rotate | Turns the chord's voices around, from 0 to 3, so each voice's level and place, set on the Morph page, falls on another note. |
| detune | Detunes each voice a little more than the one before. |

The Voices page sets the sound of the four voices. **waves** chooses their waves together: saws, sines, pulses, squares, glass, harmonic, or one of the mixes. **shape** changes every wave: the sine folds, the triangle leans, the saw blends with its octave, the pulses narrow, and harmonic adds partials. **width** spreads the voices across the stereo field, and **fm** lets the first voice bend the other three's phase, for bells and metal.

The Morph page moves the voices. **morph** sets how loud each voice is, from sixteen shapes such as all equal, rising, falling, the outer two and the inner two, and **amount** sets how far the shape goes. **pan** sets where each voice sits, from sixteen patterns, and **sway** sweeps each voice's shape a quarter cycle apart, so the chord's color slowly moves. The picture shows the chord, with each voice at its place, as high as its note and as big as it is loud.

The last two chords follow the conductor. **in key** stacks the conductor's scale in thirds on each note you play. In C major, D plays D minor 7, G plays G7 and B plays B half-diminished, so every note's chord belongs to the key. **conductor** plays the conductor's chord of the moment, voiced from your note up. Whichever key you press, you hear the song's chord at that height, and a chord you hold moves to the next one when the conductor changes. Until the conductor has a chord, conductor plays as in key.

Tartan is a track like any other. Set it to follow the conductor to move its chords with the song, use the filter, envelopes, LFO and players as usual, and send it to the effects. Each note is already a chord of four, so a tartan track plays two chords at a time: the one you play and the last one ringing out its release. A third takes over the oldest. Its presets are sixteen of Chordism's own, converted.

### Cane and voile

These two engines come from Braids, which Émilie Gillet designed for Mutable Instruments as a macro oscillator. Each engine is a family of Braids models, and you turn **model** to choose one. **timbre** and **color** are Braids' own two knobs, and what they do depends on the model. The fourth knob is LOOM-8's own.

**Cane** plays the physical models. These are instruments built from their parts, such as a string, a tube or a bell.

<img src="img/screen-engine-cane.png" width="240" alt="Engine on T3 cane, the koto preset: the string drawn between its two ends; knobs model pluck, timbre 55, color 23, damp 43" title="Cane">

| Model | timbre | color |
| --- | --- | --- |
| pluck | how long the string rings | how wide the pluck is, from hollow to full |
| bow | how hard the bow presses | where it crosses the string |
| reed | how steady the breath is (less noise) | the tone of the body |
| flute | the breath, from breathy to clean as you turn it up | how hard it is blown |
| bell | how long it rings, and at the top it never stops | how far apart the partials are pulled |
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

**Lace** is a resonator. Its twelve tuned modes are the ways a bar, a bell, a bowl or a string rings. Something sets them ringing, and each one dies away at its own speed. Use it for mallets, bells, singing bowls, plucked and bowed strings, glass and gongs. These are its knobs:

| Knob | What it does |
| --- | --- |
| material | Picks what rings: bar, marimba, church, glass, plate, string, wood, gong or bowl. Church is a church bell, with its hum two octaves under the note. Bowl is a singing bowl, with its modes in pairs that beat. |
| bright | Sets how loud the higher modes are, from dark to bright. |
| damp | Sets how fast the modes die away. The higher ones always die first. |
| position | Sets where it's struck, from near the end to the middle. Each spot leaves out different modes. |

The Exciter page sets what makes it ring. **exciter** chooses what plays it: a mallet strikes once on each note, noise breathes for as long as the note lasts, and a bow drives it with a held scrape that settles into a tone. **stretch** pulls the modes closer together or further apart, from glassy to metallic. **spread** sends the modes across the stereo field, and **hardness** sets how hard the mallet is, how bright the noise is or how hard the bow presses. Lace rings in the release of the amp envelope, so its presets hold the sustain at the top and leave a long release.

The picture shows what rings, shaking as it sounds. The mallet, the breath or the bow sits where it's struck, so turning **position** moves it. **bright** sends sparks off it, **damp** presses a felt pad on it, and **hardness** gives the mallet a soft, fuzzy head or a small, hard one. Up to five lace notes play at once across all tracks, and a sixth takes over the oldest. Each note keeps its modes in memory, so a repeated note on a ringing voice strikes it again, but after you change the preset, the next note starts on silent modes. A note frees its voice once its modes have died away, so a long release doesn't hold one of the five. There are fourteen presets: lace, rosewood, kalimba, church bell, glass harp, air glass, harp, bowed wire, steel plate, wood block, gong, storm bell, prayer bowl and rubbed bowl.

### Acid

**Acid** is a bass line machine after the TB-303. It's X0X's 303, which is Open303 with the Devilfish's extra controls. Because it's the whole instrument, with its own filter, envelopes, accent and slide, an acid track's pages hold the 303's knobs. Each Devilfish knob starts where a stock 303 has it.

| Page | Knobs |
| --- | --- |
| Engine | **wave** chooses saw or square. **accent** sets how hard an accented note hits. **slide** sets how long a slide takes, from 2 to 360 ms. **tune** tunes the 303, about a semitone and a half either way. |
| Envelope | **attack** sets how the filter opens on a note without an accent, from a snap to a swell (0.3 ms to 3 s). **decay** sets how long the filter takes to close (0.2 to 2 s). **acc dec** does the same for an accented note (30 ms to 3 s). **length** sets how long a held note takes to fade (30 ms to 3 s). |
| Filter | **cutoff** sets where the filter sits before the envelope opens it, from 60 Hz to 2.4 kHz. The top half of the knob works as on a stock 303, from 870 Hz up. The bottom half goes darker than a 303 can, since a 303's cutoff stops at 314 Hz. **reso** sets the resonance. **env mod** sets how far each note opens the filter. **low cut** sets how much bass stays in the resonance, from 350 down to 100 Hz. |
| Sub | **drive** sets how hard the distortion is pushed. **type** chooses off, soft or rat, and rat clips like a distortion pedal. **shaper** sets how square the square wave is. It works only with **wave** on square, and most of its change is in the bottom third of the knob. |

The picture on the Envelope page draws three seconds of the filter opening and closing. An accented note's curve is drawn dimmer, and a line shows the held note's level. An acid track has no filter envelope page, and its filter type is always the 303's own. It plays one note at a time, whatever the Notes page's mode says.

Accents, slides and ties come from the steps:

- A step with a velocity of 112 or more plays with an **accent**. To set the velocity, hold the step and turn **KNOB 1**. The "accent" groove adds velocity on the beats, so it accents them.
- A **slide** happens when a note still sounds as the next one starts, and the next note slides in without a new attack. To slide, hold a step and turn **KNOB 2** to make it long enough to reach the next note. Or give the next step the **glide** trick, which slides into it even after a short note. When you play live, keys held legato slide.
- A **tie** is a long step, which plays as one long note. A slide onto the same pitch also keeps the note going, so a held step followed by a step on the same note with **glide** sounds as one note.

Two acid tracks can play at once. A third takes over the oldest one.

### Kit

A kit track plays drums. It has eleven keys, which you play on the black keys, and each key has its own drum model. There are simple models such as a kick, a snare and a plucked string, as well as the x models, sophie, clang and the 909 models. To choose the key the knobs edit, press a black key or turn **PRESETS**.

Only three kit tracks can play at once, because each kit takes its own share of the FM-1's memory, even with only one sound in use. If you make a fourth kit track, LOOM-8 tells you which track is silent, for example "T4 SILENT, only 3 kits play", and that track's Engine page shows its pads faded behind "SILENT, only 3 kits play". It starts playing as soon as you switch one of the other kit tracks to another engine.

The knobs on the Engine page depend on the key's model:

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

- The **x models** are the eight drum engines from Omodaka9375's MACHINEDRUM, which is a drum machine that runs in the browser. Their pitch is a note number, where 60 is middle C. Long lengths and high pitches turn the hat into cymbals. On x fm, mod decay sets how soon the brightness falls.
- **sophie** is Matt Estela's Sophie, which makes metallic FM percussion. Turn its model knob to choose the voice: fuse, stack, split, shard, pipe, boom, or its kick. color sets the inharmonic partials, metal sets how much FM, and feedback sets how much the operator feeds itself. Turn sweep right to drop the pitch, or left to raise it. crush lowers the bit depth.
- **clang** is digisophie, which is Sophie as made for the Digitakt. It has two operators, sounds coarser and uses less of the FM-1's time than sophie, and adds a wavefolder, which you set with fold.
- The **909 models** come from athousanddetails' 9W9. They are circuit models of the TR-909's kick, snare, toms, rim shot and clap, with the 909's knobs. On the kick, attack sets the beater's click, sweep sets how long the pitch takes to fall, and depth sets how far it falls. On the snare, snappy sets the wires and tone sets how long they ring. On the tom, size chooses the low, mid or high tom, and attack sets the stick. shape chooses 9W9's distortion (diode, clip, sat, fuzz, pdist, fold, crush), and drive pushes it. Eight 909 hits can sound at once across every drum track, and a ninth takes over the oldest.
- The **909 hat, open hat, ride and crash** are 9W9's cymbals. They play the samples the TR-909 plays its cymbals from (ER-99's, as 9W9 has them), with 9W9's knobs. pitch plays the sample slower or faster, up to two octaves each way, and decay sets how long it rings. As on the 909, both hats play the same sample. To make the hat and the open hat cut each other off, give them the same choke group. The samples are stored beside the firmware, not in it, along with jacquard's nine wavetables and the largest letters. The installer writes all of them after an update, which takes a few seconds for about 90 KB. In LOOM-8 SD, the
cymbals are files on the card instead. Until it has, these four models are silent, and choosing one shows NO SAMPLES. Jacquard's tables play as a sine (**scan** turns it into a triangle), and its Engine page says "install sounds: bit.ly/fm1-loom8". The largest text and large type look rougher, and LARGE TYPE says "on (reinstall)". To fix all of this, install again from [LOOM-8's own install page](https://charlesvestal.github.io/fm1-loom/install/), which writes everything that is missing. Other installers may leave these and LOOM-8's own sounds out.

The x models and clang use up to twice as much of the FM-1's time as a voice of a built-in model, and sophie and the 909 models up to three times as much. Even with a kit made of them, the busiest demo stays well within what the FM-1 can do.

On every sound page of a drum track, press a black key to choose the key the knobs edit. On **EDIT**'s pages, the white keys then put that key on the bar's steps, just as on Steps. Tap a white key to add the key to that step, tap again to take it off, and the white keys light where it plays. That way you can shape a sound and write it without leaving the page. To lock a knob on a step, hold its white key and turn the knob, and the key goes on the step if it wasn't there already. To clear the lock, hold **SEL** and turn the knob. To play the kit on the white keys instead, hold **EDIT**, or record.
Turn **SELECT** for the Sound page, and once more for the Sends page, which has the shown key's sends to FX I and FX II. The Sound page has the model, random (a variation on every hit), pan, and volume in dB, and you set the play mode on its **SEL** list: one-shot, gated, loop, or choke group 1 to 3. When you change a key's model, the new model starts from its own knob settings. On a kit track, **EDIT**'s **SEL** list starts with the drum shown, named after it ("snare"): its sample on the
sample model, PLAY MODE, COPY SOUND and PASTE SOUND. COPY SOUND copies that drum, and PASTE SOUND puts it on another
key, in this kit or another. It copies the model, knobs, envelope, filter and sends, which makes it a quick way to start two snares tuned apart. On **ENV**, the **SEL** list has the sound's filter type (SOUND FILTER) and the kit's bus filter (KIT FILTER, on or off) on all four pages.

You can load and save whole kits. On a kit track, **EDIT**'s **SEL** list has **KIT** and **SAVE KIT**. Use KIT to load a whole kit onto the track. You get its eleven keys with all their settings, plus the kit's filter, LFO and inserts, while the track's level, pan, player and MIDI OUT stay as they are. Turn **ALGORITHM** on the KIT row to hear each kit on the playing pattern: the kit loads when the knob stops. Press **SEL** to keep the one you hear, or **HOME** to go back to the kit you had. If you've changed the kit since you loaded it, the row starts on **custom**, your kit as you left it, and you can turn back to it while you browse. Once you keep another kit, custom is gone, but undo still brings it back. With AUDITION off (SETTINGS, PLAYING), a kit loads only when you press **SEL**. LOOM-8 comes with eleven kits, named for fibers and cloth:

- **Loom** is the kit a new project starts with.
- **Nylon** uses the x models throughout.
- **Elastane** uses sophie throughout. It's rubbery, with a bouncing kick, crushed ticks, a latex snap and toms that boing.
- **Wire** uses clang throughout. It's hard and metallic, short, bright and folded.
- **Burlap** is rough and quick, with a tight kick, a cracking snare, a ghost snare on the clap's key and a ride.
- **Sequin** is shiny, with a long boom, a full-bodied snare and clap, FM toms and a driven shaker.
- **Frayed** is crushed and folded, with Sophie's crusher and digisophie's fold.
- **Denim** has the factory 909 samples, with sophie's toms and the x models' conga and shaker.
- **Linen** is short and dry, with a tight kick, ticking hats, clicks and a small clap.
- **Velvet** is deep, with a round, long kick, the 909 clap, dusty hats and a round conga.
- **Twill** has the 909's own circuits and cymbals (9W9's kick, snare, toms, clap, rim shot and hats).

Loom is tuned to C: kick G1, snare G3, low tom C3, high tom G3, conga C4, string C3, fm C5. The other kits keep its layout of kick, snare, closed hat, open hat, clap, low and high tom, conga, shaker, string, and fm (a short FM blip), with the two hats sharing choke group 1. That way a pattern plays the same parts on every kit.

SAVE KIT stores the track's kit in one of eight user kits, K1 to K8, named after the track's sound. LOOM-8 asks
before it replaces one. After that, KIT loads your kits just like the others, in any project. User kits are kept
with the user presets, and a backup includes them too.

**ENV** on a drum track has four pages. The first two belong to the key shown, and follow its model:

- **Amp env** shapes the drum's volume, with attack, hold, decay and delay. Attack rises from silence over up to a second, and hold keeps the key at full level for up to a second. Decay falls to silence, and at "off" the model's own length decides. Delay starts the key up to 60 ms late, for a lazy snare or a flam. The picture draws the shape, and the line above the knobs shows the key's name.
- **Filter** has cutoff (50 Hz to 20 kHz), resonance, env and drive. Env sets how far the filter envelope moves the cutoff, up or down. Drive squares off the key while keeping its level. Turn **PRESETS** to choose the type: off, low-pass, high-pass or band-pass. The picture draws the curve, and shows faintly where the envelope takes it.
- **Filter env** sweeps the drum's filter on every hit. Attack sets how long the filter takes to open, and decay how fast it falls back. Env is the same knob as on the Filter page. At "as amp", decay follows the drum's amp envelope. Turn it down to give the filter its own, so a long sound can start with a short zap. You need a filter type first, so choose one on the Filter page.

A key left at its defaults sounds like its model alone and costs nothing extra. The defaults are attack, hold and
delay at 0, decay off, no filter and no drive. The last page is for the whole kit:

- **Kit filter** works on the entire kit, after the drums are mixed together, with low cut, compression, drive and high cut. Turn **PRESETS** to switch it on or off.

Each key has its own sends, and a kit has no sends besides those of its keys. Press **FX** and turn **SELECT** to Sends to see the shown key's sends to FX I and FX II, and press a black key or turn **PRESETS** to choose the key. This lets you send the clap into the reverb and keep the kick and the hats dry. In a new kit, the clap and the fm key send a little to the reverb, and the rest are dry.

You can lock a key's own settings too. Hold a step and press **ENV**, and the knobs edit the envelope of the step's key. Turn **SELECT** for its filter. If the step plays the key shown, you edit that key, and otherwise you edit the first key the step plays. The line above the knobs names it.

<img src="img/screen-drum-key-envelope.png" width="240" alt="ENV on T1 kit: the snare&#x27;s own envelope, attack 3 ms, hold 4 ms, decay 550 ms, delay 0, its shape drawn" title="A key&#x27;s envelope"> <img src="img/screen-drum-key-filter.png" width="240" alt="ENV&#x27;s Filter page on T1 kit: the snare through a low-pass at 1.2 kHz, resonance 71 %, the envelope opening it, drive 24 %" title="A key&#x27;s filter">

The **sample** model plays a sample from the bank on the key. For the bank, see [Samples](#samples). Turn sample to choose the sample, pitch to tune it up to 24 semitones either way from its own rate, start to make it begin later, and reverse to play it from the end back to the start. It plays to the end of the sample, or for as long as the key's decay allows. Four sample keys can sound at once, and a fifth takes over from the oldest.
### Samples

LOOM-8 carries a bank of samples: seventeen of its own, then thirty-two slots for yours, user 1 to user 32. The sample model on a drum key and the sample engine on a synth track both play them, and the knob shows each one's name. Turning the knob skips the slots that are empty, so it only stops on samples that are there.

LOOM-8's seventeen sounds are a 909 kick, snare, hat and clap, a noise sweep, piano, upright bass, strings, brass, flute, an orchestra hit, a vinyl loop, four breaks for the slice engine (classic, heat, choke and ecstasy), and a singing bowl for tulle called bowl. They live in the sample bank, in the FM-1's flash, beside yours. The bank holds 200 KB of sound, about 17 seconds at 22 kHz, and the thirteen sounds other than the breaks take about 110 KB of it. The installer puts them there after your samples. (Before 0.8, they were built into the firmware.) They don't use up user slots, so user 1 to user 32 are all still yours. The sounds keep their own places on the sample knob, so kits, presets and your projects can find them.

If your samples leave no room for LOOM-8's sounds, the installer asks you first. You can make room by storing the
samples it names at a lower rate, install without the sounds, or stop. A lower rate loses everything above half
that rate, and you can't undo it on the FM-1, so keep the original files. Without the sounds, the kits and presets
that use them are silent, and the picture says "install sounds: bit.ly/fm1-loom8". To add them later, open
[the samples page](https://charlesvestal.github.io/fm1-loom/samples/), press **Add LOOM-8's sounds**, then Send.
You can also run `tools/loom_samples.py factory`, and add `--make-room` to make room the same way.

Since 0.7, the four breaks aren't in the firmware either. To add them, press **Add the breaks** on the samples
page, then Send, or run `tools/loom_samples.py load breaks`. They take 92 KB. They keep their own places on the
sample knob, so the slice presets and your projects find them by name. Until you add them, the breaks are silent
and the picture says "add the breaks on the samples page".

To build a kit from your own samples, use **Make a kit** on the samples page. Give each black key a drum model, one
of the samples in the bank or a new file, then name the kit and save it to a user kit, K1 to K8. The page sends any
new samples first. The rest of the kit, such as each key's tuning, envelope and filter, comes from the kit you start
from, so shape it on the FM-1 afterwards and save it again.

The **sample** engine plays a sample at the pitch of the note. The sample's root note plays it at its own rate, and an octave up plays it twice as fast. These are its knobs:

| Knob | What it does |
| --- | --- |
| sample | Chooses the sample. An empty user slot plays nothing. |
| start | Sets where it begins, 0 to 99 % of the way in. |
| length | Sets how much of the rest plays. At 100 % it plays to the end. |
| mode | one-shot plays once, then the note ends. loop plays over and over, and a sample with its own loop loops that part. reverse plays once, backwards. ping-pong plays forward, then back. |

The picture shows the sample's waveform. The part that plays is drawn bright, a dot marks where it starts, and the loop's ends are marked. In loop and ping-pong modes, **SELECT** has one more page, Loop, right after Engine. Use **loop start** to set where the loop begins within the part that plays, and **loop len** to set how much of the rest it loops. At 0, loop len reads "auto" and uses the sample's own loop, or loops to the end if it has none. The loop point is crossfaded over 8 ms, so you won't hear a click wherever you set it. After that, the track's envelopes, filter, inserts and LFO shape the sound as they do for any engine. There are eighteen presets:

- piano is looped, with a little tape. dusty keys is darker, with the tape wobbling. piano stab is short and
  bright, and rev piano is the piano backwards.
- upright and dusty bass are the upright bass, plucked. dusty bass is short and deep in the tape.
- strings is the string section. str stab is its attack, cut short, and swell is the strings backwards.
- brass and horn stab.
- flute and air flute. air flute is an octave down, played as a pad.
- orch hit is the orchestra hit, and dark hit is the same an octave down.
- vinyl is the run-out groove, riser is the noise sweep, and boom is the kick, low and long.

<img src="img/screen-sample-engine.png" width="240" alt="Engine on T3 sample: the piano&#x27;s waveform, its root C4, in loop mode; knobs sample, start, length, mode" title="The sample engine">

### Slice

The **slice** engine cuts a loop, such as a break, into slices and plays one slice per note. Use it to replay a break, or to build a new beat from its pieces in any order, with repeats and gaps. The sample's root note plays slice 1, the next note up plays slice 2, and so on, and after the last slice it wraps around to the first. With eight slices, F3 to C4 play slices 1 to 8, and C#4 plays slice 1 again. Below the root, the notes count back from the last slice. With the keys at their own octave, F3 (the lowest key) plays slice 1 of a factory break. To replay a break cut in eight over a bar, put slice 1 on step 1, slice 2 on step 3, and so on, one on every other step. These are its knobs:

| Knob | What it does |
| --- | --- |
| sample | Chooses the loop, which can be a factory break or one of yours. |
| slices | Cuts it into 4, 8, 16 or 32 even slices. Choose custom to use your own slice points, which are the track's if you edited them on the FM-1, or else the sample's. If there are none, you get 8 even slices. |
| pitch | Tunes it up to 24 semitones either way. Turned down, a slice plays slower and runs longer than its place. Turned up, it plays faster and shorter. |
| length | Sets how much of each slice plays. At 100 % the whole slice plays. Both ends get a short fade, so a cut never clicks. |

With **slices** on custom, press **EDIT** and turn **SELECT** once to open the Slices page, and edit the slices there:

- Press a key to play its slice and select it. To select a slice without playing it, turn **KNOB 1** or **PRESETS**.
- Turn **KNOB 2** to move the slice's start, and **KNOB 3** to move it in the smallest steps. Turn **KNOB 4** to zoom in, up to x16. Press the key again to hear the change. A slice that's playing keeps the start and end it began with.
- Hold a slice's key and press **OCT+** to split the slice in half, or **OCT-** to remove its start. The slice before
  it then plays on through its sound.
- Press **SEL** for a list. SPLIT SLICE and MERGE SLICE do the same for the selected slice. EVEN SLICES makes 4, 8, 16 or 32 even slices. Turn **ALGORITHM** to choose how many. USE SAMPLE'S SLICES goes back to the sample's own slices, or to 8 even slices if it has none.
- Hold **HOME** and turn **KNOB 2** or **KNOB 3** to put the start back where the sample has it. This works as long as the number of slices hasn't changed and there's room for it between its neighbors.

Hold **HOME** and press **REC** to undo an edit, or **PLAY** to redo it. Your edits belong to the track and are saved with the project. The sample and the other tracks stay as they are. Adding or removing a slice renumbers the ones after it, and your patterns don't follow, so do that first and then make the pattern. Moving a start doesn't renumber anything, so you can do it while the pattern plays. Nothing before slice 1's start plays, so move it to skip silence or a pickup. To move it, use 31 slices or fewer, because with 32, slice 1 starts at the beginning of the sample. Each slice is at least 64 samples long. Each track with slices of its own uses one of the project's 96 parameter lock lanes. The edits belong to one sample, so if you choose another, the track plays that one's points until you choose the first again.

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

After Send, turn **slices** to custom on a track with the slice engine. If you add four points, the sample plays as five slices, and the notes wrap after the last one. An LFO on **slices** does not change the slices while custom is selected. LOOM-8 0.20.3 and earlier ignore all slice points, including those you edit on the FM-1, and cut evenly. If you save a project in one of those versions, its edited slices are lost. Sending the samples again with an older copy of the samples page or `loom_samples.py` loses the points.

<img src="img/screen-custom-slices.png" width="240" alt="Engine on T3 slice: the classic break&#x27;s waveform cut in seven slices at points of its own, slice 5 playing; knobs sample classic, slices custom, pitch 0 st, length 100 %" title="Custom slices">

A loop with a bar count follows the tempo, so each of its bars lasts one bar of the song. A factory break plays slower at a slower tempo, with each slice still on its steps, and the pitch knob works on top of that. A sample without a bar count plays at its own speed.

How notes overlap depends on the play mode:

- In poly mode, each note plays its slice up to its length and overlaps the next one.
- In mono mode, a new note cuts off the playing slice with a quick fade and starts the new slice from its
  beginning.
- In legato mode, a new note moves to the same position in the new slice, so the time keeps running.

The slice engine plays in mono, so each slice cuts off the one before, as in the break itself. Set the Notes page's mode to poly to let slices overlap.

After that, the envelopes, filter, inserts and LFO shape the sound as they do for any engine. The presets keep
the filter's key tracking at 0, so every slice sounds alike. A slice plays to its length, however short the
note, so slices on the steps play through just as the break did. To stop a slice when you let go of its key, press
**SEL** on the Engine page and set PLAY MODE to gated. On the steps, each slice then stops when its note ends. The
release on the ENV page sets how quickly it fades. PLAY MODE is one-shot in every preset.

When you choose the slice engine from **SEL**, the track stops following the conductor. Its notes choose slices, so a chord change would move them to other slices. Turn FOLLOWS CONDUCTOR back on if you want it.

The picture shows the loop's waveform cut at the slices. The part of each slice that plays is drawn, and what
**length** leaves out is faint. The playing slice is lit, with a line at the play position, and slice 1 has a dot. Above
the waveform are the loop's name and bars, and the slice count or the slice playing. There are eleven presets:

- breaks, heat, choke and ecstasy play each break in eight slices, as it was played.
- jungle plays classic in sixteenths, driven, with each slice cutting off the last.
- roller plays choke in sixteenths, tight.
- two step plays choke in sixteenths, short, with a touch of delay.
- dusty loop plays ecstasy three semitones down, in the tape.
- half time plays classic an octave down, dark.
- hits plays classic's eighths one at a time, short, so you can play them as a kit.
- ghosts plays classic's sixteenths, soft and short, to sit under another beat.

<img src="img/screen-slice-engine.png" width="240" alt="Engine on T3 slice: the classic break&#x27;s waveform (1 bar) cut in eight, slice 5 playing; knobs sample classic, slices 8, pitch 0 st, length 100 %" title="The slice engine">

You can add your own samples from a computer. Connect the FM-1 to it by USB with LOOM-8 running, open the samples page at <https://charlesvestal.github.io/fm1-loom/samples/> in Chrome or Edge, and press Connect to read the samples on the FM-1. From there you can:

- add files (WAV, AIFF, MP3 or FLAC) by dropping them on the page
- replace a sample by dropping a file on it
- rename, move up or down, or remove samples
- set each sample's root note and, for a loop, its bars
- set each sample's quality, the rate it is stored at (a sample already on the FM-1 can only go lower)
- set where the slice engine cuts a sample, with Edit slices (see [Slice](#slice))

Then press Send. The samples already on the FM-1 are kept exactly as they were, unless you lower their quality. Use Quality above the list to choose the rate new samples are stored at. On auto, the page uses the best rate at which everything fits. A sample's own Quality overrides it for that sample. Each sample shows its length, rate and size in KB.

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

The tool keeps the slice points of samples it reads back, such as those in `bank:FILE.bin` or a backup you restore, and of the samples already on the FM-1 when `factory` adds LOOM-8's sounds. It can't make points, so use the samples page for that.

The bank holds 200 KB of sound, and how much fits depends on the rate. Each sample keeps its own rate, and a lower rate fits more:

| rate | keeps sound up to | fits in all |
|---|---|---|
| 32000 Hz (`%32k`) | 16 kHz: bright drums and loops | 11.9 seconds |
| 22050 Hz (`%22k`) | 11 kHz: most sounds | 17.3 seconds |
| 16000 Hz (`%16k`) | 8 kHz: bass, pads, voices | 23.9 seconds |
| 11025 Hz (`%11k`) | 5.5 kHz: lo-fi, sub bass | 34.6 seconds |

Put `%RATE` after a file to set its rate, or put `--rate RATE` right after `load` to set the rate for the rest. Otherwise the tool chooses the highest of 22050, 16000 and 11025 Hz at which everything fits. It prints each sample's rate, length and size, and the seconds left at each rate. A bar at 120 BPM is two seconds, so eight one-bar breaks fit at 22050 Hz. A sample plays at its own pitch whatever its rate, and a loop with `@BARS` keeps the tempo. A higher rate only costs room, plus a little more of the FM-1's time while it plays. One sample can be up to about 16 seconds long at 22050 Hz.

The sound stops while the FM-1 writes the samples, and a fuller bank takes longer. When the screen says LOADED,
the FM-1 has checked every byte. A track that was playing a sample keeps pointing at the same slot, so user 2 is
still user 2, whatever is in it now.

### Tulle

**Tulle** plays a sample as a cloud of grains, which are short, overlapping pieces of it, each with its own fade, place, pitch and position in the stereo field. Use it for pads, drones, frozen moments, shimmers and smeared textures. Notes play the grains at their pitch, just as the sample engine plays a sample. These are its knobs:

| Knob | What it does |
| --- | --- |
| sample | Chooses the sample. It can be one of LOOM-8's own or one of yours. |
| position | Sets where in the sample the grains come from. |
| spray | Scatters each grain's position and its start in time. At 0 the grains start at a steady rate, for a pitched buzz, and turned up, they start at random, for a cloud. |
| scan | Moves the position through the sample on its own. At 0 it stays still, for a frozen sound. |

The Engine page sets where in the sample the grains come from, and the Sub page shapes the grains themselves. **size** sets how long each grain is, from 10 ms (a buzz) to half a second (a smear). **density** sets how many grains start each second, from 2 (sparse) to 60 (a thick cloud). **pitch** detunes each grain at random, by up to an octave at the top, and **width** spreads the grains across the stereo field. To move through the sample by hand or with a pattern, put an LFO or a lock on **position**.

Turn **SELECT** once more for the Grain page. **shape** changes each grain's fade. At 0, each grain swells and fades evenly, and turned up, it starts sharply and rings out, like a pluck. **reverse** sets how many grains play backwards, from none to all of them. A new tulle track starts on **bowl**, which is a singing bowl that comes with LOOM-8 for tulle.

The picture shows the sample's waveform, with the part the grains come from lit and a dot at the position. While
a note plays, each grain shows as a line at the spot it reads from, rising and fading as the grain does. Up to five
tulle notes play at once across all tracks, and a sixth takes over the oldest. Each note has up to 8 grains sounding
at once. When size and density ask for more, the grains spread out evenly instead. Tulle sounds best on a long, changing sample, such as a voice,
a field recording or a pad of your own. LOOM-8's own sounds are short. There are nine presets: tulle, frozen keys,
flute glow, brass haze, vinyl dust, hit stutter, thick cloud, backwards and bowl rain.

### Samples on the card (LOOM-8 SD)

LOOM-8 SD is a second build of LOOM-8 that plays samples from a card, as long as you like. The card is a microSD
card in the m-card, a mod that adds a card slot to the FM-1, or a USB drive (see below). Without either, install the
standard LOOM-8. Install LOOM-8 SD from [its install page](https://charlesvestal.github.io/fm1-loom/install/card/),
not with M-Flasher or another tool, because the page also copies LOOM-8's own sounds and the 909 cymbals to the card.

Before you install:

- Use a card or drive of 32 GB or less, formatted FAT32. Cards and drives of 64 GB and more come formatted exFAT,
  which LOOM-8 SD can't read. Format them FAT32 first, or use a smaller one.
- With the m-card, put the card in the m-card before you install. At the end, the installer copies LOOM-8's sounds
  to it through the FM-1.
- With a USB drive, plug the drive into your computer. At the end, the installer copies LOOM-8's sounds to it, and
  then you move it to the FM-1 (see [A USB drive instead of the m-card](#a-usb-drive-instead-of-the-m-card)).

Use [the card samples page](https://charlesvestal.github.io/fm1-loom/samples/card/) to add your samples. Open it in
Chrome or Edge with the FM-1 connected by USB and LOOM-8 SD running, and press Connect. Drop files or whole folders on
it. It packs long sounds in the browser to a quarter of their size, so more of them play at once, and puts them in the
card's /samples folder. Press **Listen** to hear a sound as the FM-1 will play it.

To play a sample, turn the sample knob on a sample, slice or tulle track, or on a kit key set to the sample model.
After LOOM-8's own samples come yours from the card, sorted by folder and name. To pick from the card's folders
instead, press **SEL**, choose the sample row and press **SEL** again.

You can also copy WAV files to the card's /samples folder yourself, with a card reader or the m-card's drive mode.
LOOM-8 SD makes the folder the first time it starts with the card in. It plays WAVs as they are, unpacked.

Every engine that plays samples plays the card's: the sample engine, the slice engine, tulle and the kits' sample
model. Each sample's start is kept on the FM-1, so a note starts at once, and the card gives the rest as it plays.
A long sample's picture fills in a few seconds after you pick it.

To back up LOOM-8 SD, switch the FM-1 on with the card in and use its backup page, which saves projects 1 to 3,
your presets and your kits. Projects 4 to 16 live only on the card, and a restore leaves them as they are. To keep
them and your samples, copy the card's FM1 and samples folders to your computer.

You can also back up without the card. LOOM-8 SD keeps the open project, your presets and your kits in its own memory,
so the backup holds those, and both the page and the FM-1 tell you the projects on the card were left out. Restoring
that backup later leaves your other projects as they are.

If your card is a USB drive, the FM-1 can't use it while it's plugged into your computer, so its projects are always
left out. Plug the drive into your computer and copy its FM1 and samples folders.

#### Hear samples as you browse

Turn **SELECT** through the card's files and LOOM-8 plays the one you stop on, straight from the card. The file is not
loaded until you press **SEL**, so you can listen to as many as you like. Turn again, play a key or leave the list to
stop it. When you open a folder that starts with a file, you hear that file. You also hear each sample when you turn a
**sample** knob, in LOOM-8 and LOOM-8 SD.

You always hear the sample on its own, at its own speed, without the track's settings or effects.

To change when you hear them, press **GLO**, press **SEL** and choose SETTINGS, then PLAYING. Set AUDITION to:

- **off**, to browse in silence
- **when stopped**, to hear samples only while the sequencer is stopped. LOOM-8 starts with this.
- **on**, to hear them over the music too

You can't hear SFZ instruments before you load them.

#### A USB drive instead of the m-card

LOOM-8 SD can also read its samples from a USB drive: a USB stick, or a microSD card in a card reader, of 32 GB or
less and formatted FAT32. The FM-1 gives its USB port no power, so plug the drive in through a powered OTG cable, a Y-cable with its
power leg on a charger.

To set it up, plug the drive into your computer, then install LOOM-8 SD from its install page with no m-card in the
FM-1. When the page finds no card in the FM-1, it offers to copy LOOM-8's sounds to a USB drive: choose the drive. Then eject the drive, press **GLO**, press **SEL**
and choose SETTINGS. Set **USB PORT** to **host** and **CARD** to **USB drive**, and plug the drive into the FM-1.

While the drive is in, the FM-1's USB port is the drive's, so the FM-1 can't connect to a computer. To add samples,
plug the drive into the computer, open the card samples page and press **Choose the card's top folder**. Before you
take the drive out or connect the FM-1 to a computer, set **USB PORT** back to **standard**.

A few things take a moment. Right after you switch a sample to reverse, its first note may start a little late. A
long 16-bit WAV plays once its packed copy is made, which the screen shows as "preparing".

### Instruments on the card (LOOM-8 SD)

Use the **multi** engine to play a multisampled instrument from the card, such as a piano sampled note by note. An
instrument is an SFZ file and its samples, anywhere in the card's /samples folder. Each note plays the sample its key
and velocity fall on, with the instrument's loops, round robins and release samples.

To choose an instrument, press **SEL** on the Engine page, choose the inst row and press **SEL** again. The list shows the card's folders and instruments, and it
holds as many as the card does. Turn **inst** to step through the instruments in the same folder as the one you have.
The Engine page shows the instrument's name. While its samples load, it shows "loading" and how many are in. A note
whose sample is still loading plays the nearest one that is in. A project holds up to 8 instruments, and they share
48 samples on the FM-1 at a time.

The other knobs are **vel**, **tune** and **mod**. **vel** at 0 plays each note at the velocity you play it. Turn it
up to play every note at one velocity. **tune** moves the instrument up to 50 cents either way. **mod** works like a
mod wheel (MIDI CC 1) for instruments that use one. Picking an instrument also sets the track's envelope from the
instrument's own. A multi track plays up to 10 notes at once.

Use the card samples page's Instruments section to add instruments. Drop an SFZ folder or an SF2 SoundFont on it, and
choose which of the SoundFont's instruments you want. The page writes each instrument flat for the FM-1: layers that
sound together on one key are mixed into one sample, each at its own pitch, and everything is packed. Mono is the
default, because a stereo note reads twice as much from the card. You can also copy an SFZ folder to /samples
yourself. LOOM-8 plays it as it is, but an instrument that stacks layers on one key then plays one of them, and its
samples read four times as much from the card as packed ones.

#### How many notes play at once

LOOM-8 plays up to 16 notes across all tracks, and a multi track up to 10 of them. Notes from the card have limits
of their own:

- Short sounds play from the FM-1's own memory, so they don't count against the card. That covers most drum hits and
  the small looped samples of many SoundFont instruments.
- Longer sounds stream from the card, which can feed about 7 stereo notes or 14 mono ones at a time. A note pitched
  well up reads faster and counts for more. If the card falls behind, LOOM-8 plays fewer card notes for a few seconds.
- Each streaming note also needs a little working memory, shared with the delays and reverbs. A project with several
  of them leaves room for fewer card notes, about five held notes in a busy project.

When a limit is reached, a new note takes over the quietest or oldest one. To see which limit you're reaching, use the
Voices page, the last page of **GLO**: it shows the notes sounding, the card notes, and how many notes were cut and
why.

### MIDI

Use the **midi** engine to play an outside synth instead of one of LOOM-8's own sounds. The track makes no sound
on the FM-1. Its notes from the keys, the steps, the arp and strums go out over USB and Bluetooth on the track's
channel, set by MIDI CHANNEL on its **SEL** list. They go out whether or not the track's MIDI OUT is on.

It has eight knobs, four on the Engine page and four more on Engine 2. To reach Engine 2, press **EDIT** and turn **SELECT**. Each knob sends a CC on the track's channel whenever it moves, whether you turn it, a step's lock moves it, or recorded motion plays it back. The picture shows all eight as bars, with the current page's four bright and each one's CC number under it. To change which CC a knob sends, press **SEL** and set KNOB 1 CC to KNOB 8 CC (0 to 119). They start as 74, 71, 73 and 72, which are cutoff, resonance, attack and release on most synths. The next four are 1, 75, 91 and 93: mod wheel, decay, reverb and chorus.

A MIDI track has no envelope, filter, inserts or sends, so **ENV** takes you to its knobs. **FX** shows only Throws. The Notes page keeps its glide, voice mode and octave. RANDOMIZE SOUND sets the eight knobs at random and leaves their CC numbers alone. The Mix page's mutes turn off sound, so they leave a MIDI track's notes alone, and to mute a MIDI track, you use Arrange. CC 9 on the track's channel still mutes it, but other CCs coming in on its channel do nothing. That way, a synth that echoes CCs back can't change the CC numbers.

A MIDI track has an LFO, and **LFO** opens it as on any track. Use it to sweep the outside synth's filter or add vibrato from LOOM-8:

- A wave or a drift moves one knob's CC or the pitch bend. Choose which with **control** on LFO page 2, such as "cc 74" or "bend". The knob's own value, or a step's lock, is where the LFO moves from. **run** on page 1 sets whether the LFO starts again on each note or runs free.
- A wobble sends vibrato as pitch bend and tremolo as CC 7.
- A pump ducks CC 7, starting from the track's VOLUME on the Notes page.

The shared LFO moves a MIDI track too. Cutoff and resonance move knobs 1 and 2, and the FX I and FX II sends move knobs 7 and 8, so they reach CCs 74, 71, 91 and 93 until you change those knobs' CCs. Pitch sends pitch bend, pan sends CC 10 and volume and pump send CC 7. "insert 1" does nothing on a MIDI track.

Pitch bend assumes the outside synth's bend range is the track's BEND on the Notes page, so set them the same. The CCs go out only while they change, at most every 6 ms. When you turn an LFO off, each control it moved goes back to its own value.

### The synth pages

Synth tracks share the same pages for how a sound plays, its envelopes and filter, its effects and its LFO. **EDIT**'s pages start with the sound and end with how it plays. On most engines, turn **SELECT** once from the Engine page for the Notes page. Some engines have pages before it. Knit has Osc 2, Mod and Levels (see [Knit](#knit)), rayon has Sub and Ops, tartan has Voices and Morph, tulle has Sub and Grain, lace has Exciter, acid has Sub and midi has Engine 2. The sample engine has Loop when the sample loops.

On the Notes page, set the voice mode (poly, mono, legato or retrig), portamento, the bend range (off, 1 to 7 semitones, or an octave) and the sound's octave, from two down to two up. These four knobs are the same on every synth engine. Mono restarts the envelopes from where they are, so with a slow release, a new note starts partway up. Retrig is mono with both envelopes starting from zero on every note, which gives the same attack and filter sweep however the release is set. Bass presets come an octave or two down, and the octave moves every note the track plays, including the steps. Turn **SELECT** once more for Output. Use **GROUP** (**KNOB 1**) to put the track with the drums or the melodic tracks. The group decides which throws reach the track, how its fills play and which master filter it goes through (the drums' or the melodic one). A slice track starts as drums and every other engine as melodic. Set a slice track to melodic for a sliced vocal or chord, or a synth track to drums for a synth kick. A kit is always drums. Use **low cut** (**KNOB 3**) to take the lows out of each note before the filter, like the Juno-106's high-pass slider. It's off at 0, then runs from 20 Hz up to 2 kHz. Use it to thin out pads, strings and stabs so they sit above the bass. **KNOB 4** sets the track's volume.

<img src="img/screen-envelope.png" width="240" alt="ENV: the amp envelope&#x27;s attack, decay, sustain and release, drawn" title="The Amp env page"> <img src="img/screen-filter.png" width="240" alt="ENV&#x27;s Filter page: an lp24 filter at 481 Hz, its curve drawn; PRESETS turns the type" title="The Filter page"> <img src="img/screen-lfo.png" width="240" alt="LFO: a wave LFO at 1/4 moving the filter cutoff, its shape drawn" title="The LFO page">

**ENV** opens on the amp envelope. Its attack, decay and release go from 1 ms to 10 s over most of the knob, and keep going past that up to about 40 s, for slow swells and long, sweeping releases. The filter's envelope works the same way. A MIDI CC reaches only 10 s, so set the longer times by hand. Next comes the filter, with cutoff in Hz, resonance, envelope amount and key tracking. Turn **PRESETS** to change its type (lp24, ladder, lp12, hp12, bp12, off). Then comes the filter's envelope, and last the two mod envelopes (see [Mod envelopes](#mod-envelopes)). **FX** has the track's two inserts (see [Effects](#effects)), then its sends to FX I and FX II, its pan and its level, and then Throws. The two send effects themselves are on **GLO**. **LFO** has the type and its first three knobs on page 1, and its fourth and fifth on page 2.
When you choose a new type, it starts from its own defaults:

| Type | Page 1 | Page 2 |
| --- | --- | --- |
| wave | rate, amount, target | control, shape |
| drift | rate, amount, target | control, envelope |
| wobble | rate, vibrato, volume | envelope, shape |
| pump | source, amount, hold | release |

The wave's shapes are square, sine, ramp, saw and random. Random holds a new value for each cycle, like the sample and hold on an SH-101. Put it on the filter's cutoff for stepped bleeps.

Turn the rate knob left for synced rates, from 2/1 to 1/64, or right to run it free in Hz. Use target to choose a module, and control to choose one of that module's knobs:

- synth: the engine's four knobs, then the engine's other knobs that a mod envelope can move. On knit, that's osc 2's interval, level and fine tune, the sub, the noise, and sync's sweep and cross. On rayon, it includes the FM depth and feedback.
- envelope: attack, decay, sustain, release
- filter: cutoff, resonance, envelope, key tracking, low cut
- voice: volume, pitch, pan, then the inserts' knobs: Insert 1's three and Insert 2's three, named by their effect, such as "ins2 time" for a delay on Insert 2

A target marked "free", such as "filter free", keeps running instead of restarting on each note.

The pump ducks the track each time its source plays. Turn **source** to choose a track, the conductor, the throws, the metronome or **kicks**. A kit track as the source ducks on every one of its hits, hats and snares too. **kicks** ducks only on kicks, from every kit track: black key 1, or any key with the kick model. A muted kick still counts. Give the bass, the chords and the pad each a pump on **kicks** with its own amount and release.

#### Mod envelopes

The last two pages of **ENV** are **Mod env 1** and **Mod env 2**. Each is an envelope you point at one knob of the sound, and every note runs its own from its start, as the amp envelope does. Use them for a wavetable scan on every note, a pitch blip at the start of a pluck, an FM index that falls, or a filter that opens slowly on a pad.

The knobs are attack, decay, release and amount. Release sets how long the envelope takes to fall back once you let go of the key. It starts at the same setting as decay, so the envelope falls after the note just as it does during it. Amount is 0 at the middle, so turn it right to push the target up, or left to pull it down. At the ends it moves the target through its whole range, or 12 semitones for pitch. For the rest, press **SEL** and choose MOD ENV 1 or MOD ENV 2 under knobs:

- **TARGET** chooses the knob it moves: pitch, the engine's four knobs, the engine's second page, knit's osc 2 and Mod pages, rayon's Ops depth and feedback, cutoff, resonance, filter envelope, key tracking, pan or low cut. Turn **ALGORITHM** to step through the ones the track's engine has.
- **SUSTAIN** sets the level it holds at after the decay while you hold the key. It's 0 at first, so the envelope rises, falls and is done. Set it higher for a filter that opens and stays open while you hold a note.
- **LOOP** runs the attack and decay again and again while you hold the key, for a rhythmic wobble on each note.

The envelope adds to the knob, and to a lock on the step, the way the LFO does. The LFO and both envelopes can move the
same knob together. A kit and a MIDI track have no mod envelopes.

SHOW MODULATION shows what the LFOs and envelopes do to the selected track's newest note while it sounds. A knob that the track's LFO or the shared LFO is moving gets a thin tick on its bar, at the value it has now, and a lock's red dot can show beside it. The Filter page draws its curve at the cutoff you hear, with the filter envelope and the LFOs added, and a faint line stays where the knob is set. On the Envelope pages, a dot travels along the curve as the note goes through its attack, decay, sustain and release. When the track is silent, you still see a free-running LFO and the shared LFO, because they keep moving the sound between notes. The envelopes and an LFO that restarts on each note wait for the next note. SHOW MODULATION is on to start with. To turn it off, press **GLO**, press **SEL**, and set SHOW MODULATION to off in SETTINGS, under SCREEN. It pauses while the sound takes more than 80 % of the processor, and comes back once that falls under 70 %.

## Effects

LOOM-8 has one list of effects, and you choose from it wherever an effect goes: each track's two inserts, the two send effects FX I and FX II, and Master FX on the whole mix. An effect has the same name, the same three knobs and the same sound wherever it sits, and the fourth knob is always its mix. On an insert and on Master FX, the mix goes from dry to wet. On FX I and FX II, it sets the return level.

### The list

The effects come in four groups, and you turn **PRESETS** to step through them in this order. When you choose an effect, its knobs go to their starting values. Settings that don't fit on the knobs are in the page's **SEL** list, under the effects.

At their starting values, the effects sound about as loud as the sound without them, within about 1.5 dB on a track at an everyday level. So when you scroll through them, you compare sounds, not levels. The dirt effects keep the level, tremolo keeps it on average, and the effects with a dry and a wet sound (chorus, juno, lofi, delay, reverb) are as loud half mixed as dry. Rumble is the one effect that adds level, because its tail rings between the kicks, while the kicks stay as loud as dry. Gate takes level away, because it closes steps.

| Group | Effect | Knob 1 | Knob 2 | Knob 3 | In SEL | Memory |
| --- | --- | --- | --- | --- | --- | --- |
| | off | | | | | |
| dirt | drive | amount: how hard it saturates; the level stays the same | tone: a low-pass after it, 400 Hz to 20 kHz | | | |
| dirt | rat | distort: after the RAT pedal, more gain and darker as it rises | filter: darker turned up | level: at its starting value (80) it's as loud as without the effect, whatever the distortion and however loud the track; turn it to trim from there | | |
| dirt | fold | amount: how far the wave folds over | bias: away from the center it folds one side more | | | |
| dirt | crush | amount: how far the bits and the sample rate drop | bits/rate: to the left it lowers the sample rate, to the right the bits, and in the middle both | | | |
| dirt | ring | depth of the ring modulation | ratio of its sine to the note, 0.25:1 to 7:1 | | | |
| color | tilt | pivot, 150 Hz to 6 kHz | tilt: darker to the left, brighter to the right, 6 dB each way at the ends | | | |
| color | tape | amount: worn tape, with saturation and a pitch wow that deepens as you turn it up | tone: the top-end roll-off, 1.5 to 18 kHz | | | for its wow, on FX I, FX II and Master FX |
| color | sampler | amount: an old sampler's grain, 26 kHz and 14 bits down to 11 kHz and 11 bits | tone: its output filter, 2 to 20 kHz | | | |
| color | lofi | rate | bits | smooth | width | yes |
| movement | tremolo | rate: synced divisions to the left, free rates to the right, as on the LFO | depth | pan: at 0 both sides rise and fall together; turn it up and they move apart, until it auto-pans at the top | | |
| movement | gate | pattern: which of its 16 steps let the sound through | rate: the length of a step, 1/32 to 1/4D | length: how much of each step stays open | vary, smooth, swing | |
| movement | phaser | freq | depth: how far the notches sweep | rate | feedback: sharper, more ringing notches; style: phaser, jet or deep, the slow whoosh of 90s jungle's phasing; sync: for jet and deep, one sweep over 1, 2, 4 or 8 bars, starting with the bar | jet and deep |
| movement | univibe | rate, as on tremolo | depth | vibrato: at 0 you hear the classic chorus; turn it up for the swept sound alone, a pitch wobble | | |
| movement | chorus | rate | depth | feedback | width | yes |
| movement | juno | mode: I, II or I+II, like the Juno-60's three buttons | tone: turn it down for a darker sound, like the Juno's bucket-brigade chips | | | yes |
| movement | autowah | sense: how far your playing opens the filter | reso | decay: how slowly it closes again | | |
| space | delay | time: a note value at the tempo | repeats | tone: how bright the repeats are | fine, width, wobble, smear | yes, a lot |
| space | rumble | decay: how long it rings after each kick | tone: its low-pass, 80 to 320 Hz | | | yes |
| space | reverb | size | decay (the plate: motion) | tone | type, damp (shimmer: shimmer) | yes, by its type |

A knob that chooses from a list moves one value a click. That goes for the delay's time, the gate's pattern and rate, juno's mode, a synced rate and, in **SEL**, the reverb's type. On a synth track, ring and tape work on each note separately: ring's sine follows each note's pitch, and tape's wow bends every note together. On a kit, on FX I and FX II, and on Master FX, ring uses a ratio of C4, and tape's wow runs through a short delay line.

The delay's **time** runs from 1/32 to 1/4D of the tempo, one value a click, with triplets and dotted values. Use **fine** in **SEL** to move it up to 25 % either way. A delay takes only the memory its time needs, so a short delay leaves room for other effects. It holds at most a second, so below 60 BPM a 1/4 plays at half its time, and below 90 BPM a 1/4D does, and the knob says "max". If you turn the time up and there's no memory for it, the delay keeps the memory it has and plays at half time, and LOOM-8 tells you "CAPPED AT 1/8, REMOVE AN EFFECT". To make room, turn off an effect you don't need or choose a smaller reverb. When there is memory, the echoes fade out for a moment and start again at the new time. At 56, **repeats** gives about eight echoes, and each 14 steps up doubles them. At 127 the knob says "hold", and the echoes ring on until you turn it down. **width** sets how far apart the echoes bounce, from the center at 0 to hard left and right at 127. **wobble** makes the time drift slowly, like tape, more with each repeat, and **smear** blurs each repeat a little more than the last, until the echoes turn into a wash. Turn **repeats** up high and add a little wobble and smear, and a single pluck rings on for many bars.

The reverb has thirteen types. Choose one by name in **SEL**, and it starts at its own settings. When you choose the reverb, it starts as **lush S**, a small, wide reverb built like lush (Jon Dattorro's plate) at the scale of the reverbs in Mutable Instruments' Clouds and Rings. It needs the least memory of the smooth types. Turn **TYPE** to go through the types in this order: lush S, the PSX types, lush, shimmer, and the plate last. Nine types are the reverbs the original PlayStation's games used on its sound chip, and their names start with PSX: **PSX room**, **PSX studio S**, **PSX studio M**, **PSX studio L**, **PSX hall**, **PSX half echo**, **PSX space echo**, **PSX chaos echo** (it almost never stops) and **PSX one echo** (a single repeat). They run at the console's 22 kHz, so their top is soft and a little grainy, as the games sounded. **lush** is a smooth, wide plate based on Jon Dattorro's. **shimmer** is lush with its own sound fed back an octave up, so the tail rises in octaves, and its **shimmer** setting in **SEL** decides how much goes back in. **plate** is the reverb LOOM-8 started with, after 9W9's. The bigger types need more of LOOM-8's effects memory. If two delays already hold memory, say on a track's insert and on FX I, the largest types aren't offered until one of them goes. On the console types, **size** stretches their delays, from small and metallic up to the console's own at the top. **decay** sets how long the tail lasts, with the console's own in the middle, **tone** darkens the tail below the middle and thins it above, and **damp** softens the reflections. On lush and lush S, size also lengthens the gap before the tail, and damp darkens the tail as it fades. Lush S's size goes from a small room to about half of lush's. The page shows "Reverb" with the type's name under it.

**Gate** is a trance gate. It chops a held sound into a rhythm, in time with the song. Put it on a pad, hold a chord, and turn **KNOB 1** to choose one of 24 patterns. The picture shows the 16 steps, with the beats in the track's color and the softer steps lower. **Mix** sets how far the closed steps drop: at 100 % they're silent, and lower down the sound stays under the gate. There are three more settings in **SEL**. **Vary** takes steps away, the first step last. **Smooth** makes the gate open and close more slowly. **Swing** makes every other step longer. The gate follows the song's place, so it's on the beat wherever you start it, and while LOOM-8 is stopped it runs at the tempo. It needs no memory.

**Rumble** is for techno. It treats the kick's reverb as a bass instrument: it keeps the lowest part of the kick out, filters the tail steeply, saturates it a little, and ducks on each kick so the tail swells back between them. Its decay starts at about 1.8 s, and you can turn it up to eight seconds or down to a short thump at 0. On a kit, rumble hears only the kicks, which are the first key and any key with the kick model, so the snare and hats stay out of it.

The effects marked in the Memory column share one pool of memory with FX I, FX II and Master FX. An effect that holds memory keeps it, so a slot only offers the effects that would find room there now, counting the memory it already has. A delay you change to a reverb, for example, can use the delay's memory. When you turn **PRESETS**, it skips the effects that don't fit, and in the **SEL** list they're dimmed with "no memory" beside them. Pressing **SEL** on one says "no memory" and changes nothing. Turn another effect off or change it, and they come back. A new project's delay and lush S leave room for another delay or two, a few reverbs, or many choruses. A big reverb type takes more than a small one, and the reverb's **TYPE** skips the ones that won't fit.

An effect can still end up where there's no room, from a preset, a kit, a lock, MIDI or a project. It then passes the sound through unchanged (a send stays silent), and its page says "memory full, so it's silent" until something else gives its memory back. When a project loads, it gives out memory in a fixed order: FX I, FX II, Master FX, then the tracks in order, with Insert 1 before Insert 2. So a project that played when you saved it plays the same when you load it. When you stop, a delay's repeats and the tail of a reverb or rumble ring out.

### Insert 1 and Insert 2

Each track has two inserts, one after the other, after its filter and before its sends. Press **FX** for Insert 1, and turn **SELECT** once for Insert 2. Each takes any effect from the list. They work on the whole track, as a pedal would. A chord's notes go through them together, so a driven chord growls as one, and turning the track's level down on the Mix page doesn't change how hard it drives. On a kit, the inserts work on the whole kit, after its bus filter, and the keys' sends are taken before them.

<img src="img/screen-character.png" width="240" alt="FX&#x27;s Insert 1 page on T2: drive, a soft saturation, its curve drawn; knobs amount, tone and mix" title="Insert 1">

The page shows the effect's name, what it does and where it sits, with a picture of what it does to the sound: the curve a sample goes through (the faint line is the sound without it), the delay's repeats, the reverb's rings or the phaser's notches. Use **KNOB 1** to **3** for the effect's settings and **KNOB 4** for the mix, and at mix 0 the insert is off. Turn **PRESETS** to step to the next effect. The **SEL** list has every effect in its groups, then the effect's extras, and you press **SEL** on an effect to use it. The hint at the bottom says what the extras are, such as "SEL type, damp" on a reverb.

You can lock the knobs on a step like any knob: hold the step and press **FX**. To move an insert's knob with the track's LFO, set the LFO to voice and its **control** knob on LFO page 2 to that knob, such as "ins1 depth". To move it with the shared LFO, set the shared LFO's destination to "insert 1". Each factory preset carries its inserts, so a preset is a whole sound, and COPY SOUND carries them too.

### FX I and FX II

FX I and FX II are the two send effects, and every track shares them. Set how much each track sends to them on its Sends page: press **FX** and turn **SELECT** twice. Because they're shared, their own pages are under **GLO**, right after Mix, and you can go straight there by choosing FX I or FX II in the Sends page's **SEL** list. Their pages work like an insert's page. Choose any effect from the list, use its three knobs, and turn **PRESETS** for the next effect. **KNOB 4** is the **return**, which sets how loud the effect comes back. An effect on a send returns only the sound it makes, and the track's own sound stays on the track. The keys play the track you were on.

<img src="img/screen-fx1.png" width="240" alt="GLO&#x27;s FX I page: the delay with time, repeats, tone and return" title="FX I"> <img src="img/screen-fx2-hall.png" width="240" alt="GLO&#x27;s FX II page: the reverb, hall, with size, decay, tone and return" title="FX II, the reverb">

The **SEL** list has the effects and the effect's extras, then the send's own **HIGH-PASS** and **LOW-PASS**. On FX I it also has **SEND TO FX II**, which feeds FX I into FX II. A new project starts with a delay on FX I and lush S on FX II, and their high-passes keep the lows dry, so the echoes start at about 130 Hz and the reverb at about 230 Hz. You can also reach them from Mix: turn **ALGORITHM** to FX I or FX II, or press black key 9 or 10. **EDIT** then has the same knobs, and its page 2 has the high-pass, low-pass and feed.

### Master FX

Master FX puts one effect on the whole mix, after the master EQ and before the compressor. To reach it, press **GLO** and turn **SELECT** four times, past FX I, FX II and Master EQ. It's the same page again, with the mix on **KNOB 4**, and at 0 the effect is off. A new project starts with Master FX off. An effect that needs memory shares the pool with the sends and the tracks, and when a project loads, Master FX gets its memory after FX I and FX II and before the tracks. A project from an older version keeps its master tape or sampler, which becomes the effect on Master FX with the same settings.

## Players

Press **ARP** and turn **KNOB 1** to choose the player: off, arp, strum, hold or random. The player belongs to the track, like its sound, so every pattern on the track plays through it. To change it for a pattern or a few steps, lock it on the steps (see [Tricks](#tricks)).

<img src="img/screen-players.png" width="240" alt="Players: the arp at 1/16, up, one octave, with C4 E4 G4 held" title="The arp">

- **arp** plays the held notes one after another. Page 1 has the rate, the pattern and the range. The rate goes from 1/4D (a dotted quarter) to 1/64, with triplets and dotted 1/8 and 1/16, and the patterns are up, down, bounce, bounce+, played and random. Page 2 has the gate, a style, glide and stereo. **gate** sets how long each note lasts, from 1 % of the time to the next note up to 100 %, where the notes touch. Turn it while the arp plays to open the notes up or tighten them, or lock it on a step. Page 3 has hold and **KEYS**. Turn **KNOB 2** to set KEYS to **chords**, and each key gives the arp a whole chord, built on that key in the conductor's key and scale. It's the chord the strum plays: a triad at first, so in C major the D key arpeggiates D minor. To use another chord, choose strum, hold the chord's keys together, and choose arp again. A step with one note plays its chord the same way.
- **strum** plays a chord from one key, built on that key in the conductor's key and scale. At first it plays a
  triad, so the white keys in C major give the chords of the key: C, Dm, Em, F, G, Am and Bdim. Hold up to eight
  keys together, and they become the chord. You hear them as you hold them. From then on, one key plays that chord
  moved along the scale. A C7 gives Dm7 on D and G7 on G, and a note outside the scale stays where it is. A key
  outside the scale plays the chord exactly as you held it, moved to that key. Use Roll to strum the chord, up to
  one note per step.
  Use **KNOB 4** (chord) to dial a chord in without playing it. At **held** it plays the chord you last held, and the
  knob shows its name, such as m7, or how many notes it has. Turn it right for shapes that follow the scale: **triad**,
  **7th**, **9th**, **sus2** and **sus4**. In C major, 7th plays Cmaj7 on C, Dm7 on D and G7 on G. Then come fixed
  shapes, the same on every key whatever the scale: **maj**, **m**, **5**, **6**, **m6**, **7**, **maj7**, **m7**,
  **dim**, **aug**, **9**, **m9** and **add9**. A dialled shape is saved with the project. Turn back to held to play
  what you hold again.
- **hold** keeps the notes you play until you play the next ones.
- **random** makes up each step's note from a pool of notes. The steps are its active slots, and you tap a step to switch it on. With no step set, every step plays, and the slots show dim. A step's note only sets the register, and a plain tap gives C4. The pool sets the pitches, and the pattern's length and scale set the grid. To choose the pool, go to Steps, hold a step and press **SEQ**, as you would for a chord. The keys then switch the current pattern's notes on and off. With no pool chosen, it uses all twelve notes, and each pattern has its own pool. A dot under a key marks a note your follow mode allows, which is the conductor's scale, or the notes of the chord for **harmony** and **chord deg**. A track that follows the conductor still harmonizes the notes it makes up. A step's own options apply to them as they do to a written note: ignore the progression, transpose only, or move by the scale. The player's settings are spread over three pages:
  - **density** is the chance a step sounds.
- **new note** is the chance the notes change when a cycle ends. At 0 % the phrase repeats exactly, and at 100 % it changes every cycle.
  - **new beat** does the same for the rhythm: which steps sound, and their timing, velocity and length.
  - **late %** is the chance a step comes late, by a random amount up to half a step. At 0 % every step is on the
    grid. At 100 % every step is late, by anything from nothing to half a step.
- **length** is the length of a cycle, in steps (1 to 64). It counts the track's steps, so it doesn't have to match the pattern. With **new note** and **new beat** at 0 %, a 16-step pattern with a length of 32 makes a phrase that goes twice around the pattern before it repeats. A 32-step pattern with a length of 16 plays the same phrase twice each time around.
  - **vel %** is the chance a step's velocity changes, to anything from half to one and a half times its own.
  - **gate %** is the chance a step's note length changes, to anything from a tenth to twice its own.
  - **oct down** and **oct up** on Players page 3 set how far a note may stray from the step's own octave. They count the octaves below it and above it, 0 to 3 each. At 0 and 0, every note stays in the step's octave. At 1 and 1, notes spread over three octaves around it. A step's own octave is its note's, shown under its **on**. To move a pattern's notes, hold **SEQ** and press **OCT-** or **OCT+**. A step with no note set uses C4.

The arp and the strum play the track's steps too. The arp plays a step's notes for as long as the step lasts, together with any keys you hold. Give the step a longer **LENGTH** for more notes. The strum plays a step with a chord in its direction and roll, and every note ends with the step. A step with one note strums the strum's chord from that note, just as a key does. When you change the player, or turn its hold off with no key down, it lets go of whatever it was holding.
## Arrange, scenes and the song

Press **HOME** to see the whole arrangement. Each row is a track, with its pattern and a playhead. A small meter at
the left of each row shows what the track plays. For COND and THROW, the meter lights while one of their steps
plays. Muted tracks are dimmed. The scene number is at the right. When you cue a scene, its number appears beside
the current one with the beats left until it starts, and its key blinks.

The 16 white keys are scenes 1 to 16. Press **OCT+** to put scenes 17 to 32 on them, and **OCT−** to go back. The dots at the right show all 32 scenes, with a mark beside the ones the keys hold now. The keys follow the scene that is playing.

- While stopped, press a scene's key to switch to it at once.
- While playing, press a scene's key and it starts at the next bar line. Press its key again to switch at once, or press the playing scene's key to cancel the cue.
- When a scene starts, a track whose pattern changes starts it from step 1. A track that keeps the same pattern carries on where it was, muted or not, so it stays in its phrase. To start it from step 1, set its pattern to "–" in the scene before (see **KNOB 4** below).
- To make a key wait for the end of T1's pattern instead, set SWITCH SCENES AT in the **SEL** list to "T1 end".
  The tracks can have different lengths and drift apart, so T1's pattern sets the scene's length. On a 64-step T1,
  that's up to four bars.
- Choose COPY SCENE in the **SEL** list to copy the scene that is playing. Switch to another scene and choose PASTE SCENE to make it the same. It gets the copied scene's patterns, mutes, conductor key and weave. While playing, you hear the change at the next bar.
- Turn **PRESETS** to cue the next scene. It starts when a key's scene would, at the next bar or at the end of T1's pattern (T1 end). It steps through the scenes you've
  made and skips the empty ones, so a turn never makes a new scene.
- Press an empty scene's key to turn it into a copy of the scene that is playing.
- Hold a white key for a second to clear that scene. The playing scene keeps going while LOOM-8 asks you to
  confirm. Holding an empty scene's key does nothing.

The black keys mute notes in the scene that is playing. Mutes are part of the arrangement, and each scene keeps its own. Keys 1 to 8 mute the tracks, 9 mutes the conductor, 10 mutes the throws and 11 the MOD track. When you mute a track, its notes stop and what it was playing rings out. On a kit track, the black key mutes it when you let go. To mute the kit's sounds one by one in this scene, hold its black key and press white keys 1 to 11. A lit key means that sound is playing. The first four kit tracks each have their own sound mutes, and the row shows how many are off. A muted sound still drives the pump, and its key still plays when you press it. To change scenes from any page, hold **HOME** and turn **PRESETS**.

The Mix page has mutes of its own, for playing live. They mute a track's sound at the mixer, not its notes, and scenes don't change them. For details, see [Mix and master](#mix-and-master). A track can be muted both ways at once.

<img src="img/screen-song.png" width="240" alt="The Song page: S1, S1 and S2 in a row, a bar each, looping" title="The song">

The knobs on Arrange:

- **KNOB 1** sets the tempo. To set tenths, hold **HOME** and turn it.
- **KNOB 2** sets the groove type: swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway or
  swell.
- **KNOB 3** sets the groove amount of the selected track's pattern, from −99 to 99 (the same as GROOVE on Feel).
- **KNOB 4** sets the selected track's pattern in this scene ("T2 PAT"). Turn **ALGORITHM** to choose the track. While playing, the new pattern comes in at the track's next bar line. Turn it below P1 for "–", no pattern: the track stops in this scene, and starts again from step 1 in the next scene that gives it a pattern. Use it to set a scene's patterns track by track without leaving Arrange. With the MOD track chosen, it sets the scene's MOD pattern ("MOD PAT"), or none ("-").

The last row, MD, is the MOD track. It shows the scene's MOD pattern and where it is.

To set the click, hold **REC** while stopped and turn **KNOB 1** (CLICK).

Turn **SELECT** for the Song page. Press a white key to add that scene after the selected slot. Press **OCT+** for
scenes 17 to 32. The knobs move to the new slot, which plays as many bars as the one before it. The first slot
plays four.

- Turn **KNOB 1** to choose the slot.
- Turn **KNOB 2** to change its scene.
- Turn **KNOB 3** to set how many bars it plays, from 1 to 64. In 4/4 a bar is 16 sixteenths, whatever the patterns' lengths, so a 64-step pattern takes four bars. For other bar lengths, see [Time signatures](#time-signatures).
- Turn **KNOB 4** to choose whether the song loops or stops at the end.

The MOD track follows the song's scenes too. If a slot's scene plays a different MOD pattern, that pattern starts from step 1, and if it plays the same one, the pattern carries on. So a sweep can span a 32-bar slot and go on through the next.

Press **PLAY** on the Song page to play the song from the selected slot. To play it from the top, choose PLAY SONG in the **SEL** list. As the song plays, a bar along the bottom of the playing slot fills up over its bars. In the **SEL** list you can also insert the scene that is playing (INSERT SLOT), repeat the selected slot right after itself (DUPLICATE SLOT), delete a slot or clear the song.

To work on a change, loop it. Select the slot the change goes into, hold **SEQ** and press **PLAY**. LOOM-8 plays the
4 bars before that slot and its first 2 bars, then goes back and plays them again until you press **PLAY**. Every track
starts where it would be in the song, so fills, LAST steps and throws come out as they will in the song, and you
hear each edit on the next time around. Notes still held end when the loop goes back, and the effects' tails ring
on. To loop 2 or 8 bars before the change instead, set LOOP LEAD-IN in the **SEL** list. Before the first slot, the
loop takes its bars from the end of the song if the song loops; if it doesn't, the loop plays only the first 2 bars.

A slot can have a riser: noise that rises in pitch and level into the slot's first beat. Select the slot and set RISER
in the **SEL** list to 1, 2 or 4 bars. RISER TAIL sets what happens after the change: the riser stops at once (cut),
or falls away over a beat, a bar or 2 bars as its sound closes down. The riser also feeds FX II more and more as it
rises, so set FX II to a reverb for it to wash out. A slot with a riser shows a small rising mark at its left. When
two risers overlap, the one into the nearer slot plays. Risers play in the song, and in a loop of the change, so you
can hear one as often as you like while you set it.

### Time signatures

A project is in 4/4 until you change it. To write in another meter, set TIME SIGNATURE in the **SEL** list on Arrange or Song. You can choose 3/4, 5/4, 6/4, 7/4, 6/8, 7/8 or 12/8.

Your patterns follow it. A pattern that was one bar long is still one bar long, so in 3/4 its 16 steps become 12, and two bars become 24:

| Signature | Steps in a bar |
|---|---|
| 4/4 | 16 |
| 3/4, 6/8 | 12 |
| 5/4 | 20 |
| 6/4, 12/8 | 24 |
| 7/4 | 28 |
| 7/8 | 14 |

The steps past the new end aren't deleted. Go back to 4/4 and they play again. A pattern that isn't a whole number of bars long, such as 12 steps in 4/4, keeps its length.

Song slots, a scene cued for the next bar, FILL steps, risers, the count-in and the click all count bars of the new length. Arrange shows the signature under the scene's number when it isn't 4/4.

## The aux tracks

Turn **ALGORITHM** past T8 to reach the aux tracks. Each one has its own page under **EDIT** and its own steps
under **SEQ**.

- **COND** is the conductor. Its knobs are key, scale, keys to and snap. Set **keys to** to an instrument track, and that track also plays the conductor's keys. With **snap** on, the tracks that follow move their notes diatonically in the scale, and with it off, a note outside the scale keeps its sharp or flat. Play a chord on its keys, and the tracks that follow move to it. Its steps hold the chords you played: to write one, press **SEQ** and a white key. Set the track scale to 4 so each step lasts a beat, or to 16 for a bar. Page 2 is the routing, where black keys 1 to 8 turn each track on or off. Use its **SEL** list to set how each track follows:
  - **no** doesn't follow.
  - **diatonic** moves by the chord's scale degree.
  - **transpose** moves the same distance in semitones.
  - **harmony** moves each note to the nearest note of the chord itself.
- **degree** uses each note's place in the scale to choose a note of the chord. It goes root, third, fifth and so on, around and around, and keeps the note in its own octave.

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
- **WEAVE** holds the weaves. Hold its white keys 1 to 10 to weave T1 to T8, COND and THROW. With latch on, tap once to turn a weave on and again to turn it off. Each track weaves the way its ARP's Weave page sets it. When you record with REC, your weaves are written onto the WEAVE steps. For more, see Weave, above.
- **MOD** moves knobs over many bars. See [The MOD track](#the-mod-track), below.
- **THROW** holds the throws. Use the keys to fire them: the lower octave fires throws on the drum tracks, and the upper one on the melodic tracks. Slice tracks count as drums unless you set their group to melodic on Output, and their fills play the pattern's own slices. The slice on the downbeat acts as the kick, the one on the backbeat as the snare, and an off-beat one as the hat, and the octave throw takes them up. A step writes the last throw you played. **KNOB 1** is latch, and with latch on, a key turns its effect on and off.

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

  When you let go of a loop throw (stutter, repeat or echo), the track comes back in time. It plays the step it would have reached if it had never looped. To have it stay where the loop left it, press **GLO**, press **SEL**, and set LOOP THROWS to "where it left" in SETTINGS, under PLAYING. The track then stays out of step with the others until a scene change or the transport sets it straight.

You can also throw from any track. Press **FX** and turn **SELECT** three times for the Throws page, which has the same keys and the latch.

- **FX I** and **FX II** are the two send effects. On Mix, turn **ALGORITHM** to one of them, and **EDIT** has the effect's knobs and the return. Page 2 has its high-pass and low-pass and, on FX I, the send into FX II. For details, see [FX I and FX II](#fx-i-and-fx-ii).

### The MOD track

The MOD track moves knobs while the song plays. Use it to open a filter over 32 bars, push a send for a bar, or close the master filter on the drums before a drop. It has no sound and no notes, only lanes. A lane is one knob with values on the steps you choose. Lanes live in the project, so a loop can change slowly with your hands off the knobs.

Turn **ALGORITHM** to MOD and press **SEQ** or **EDIT** to open its Lanes page. MOD has eight patterns, like any track, and each pattern has up to eight lanes, a length and a scale. Turn **KNOB 2** to set the length, from 1 to 256 steps (a step at a time up to 64, then a bar at a time), and **KNOB 3** to set the scale, from a sixteenth a step through an eighth and a beat up to a bar. At a bar a step, 256 steps last 256 bars. Turn **KNOB 1** to choose the MOD pattern the scene plays, or none ("-"). A new scene starts with none, so a lane plays only where you put it. With none, the page says so, and once you choose a pattern for the scene, its lanes appear. The page draws the chosen lane as a line over the pattern's steps, with its values as dots, and the playhead. The line is in its knob's color: a track's color, or white for the master, FX I and FX II. Under it, the grid follows the scale. At a sixteenth a step, there's a tick on each beat and a line on each bar. At a beat a step, there's a line on each bar, and at a bar a step, a tick on each bar and a line every four bars. The top right names the lane, its shape and the pattern's length ("1/2 smooth, 32 bars"). Turn **ALGORITHM** to choose the lane, and turn it past the last lane, or the first, to go on to the next track.

<img src="img/screen-mod.png" width="240" alt="The MOD track's Lanes page: T2 cutoff in T2's colour, a ramp lane from step 1 to step 9 then held, a line on each bar, the playhead at step 4, 1/1 linear, 4 bars; KNOB 1 P1, KNOB 2 16 steps, KNOB 3 4 (a beat a step), KNOB 4 STEP and a dash: no step tapped yet" title="A lane">

To add a lane, press **SEL**. Its list has three parts: "lanes", "this lane" and "new lane". "lanes" lists each lane with its knob and its shape, and you press **SEL** on one to choose it. "this lane" has the lane you chose, with its SHAPE, its target, REMOVE LANE and CLEAR LANE. Under "new lane", use **ALGORITHM** to choose the TRACK (T1 to T8, FX I, FX II or master), the PAGE and the KNOB, as you would find the knob on its own page, and then choose ADD LANE. Or choose LEARN and turn the knob you mean, on any page. It becomes the lane, and the Lanes page comes back. A lane can move any knob of a sound, a kit's keys too, and any knob of FX I and FX II. On the master, it can move the EQ, Master FX, the master filter and Master out. Knobs that choose something, such as an engine, an effect, a type or a model, can't be lanes.

To move a lane to another knob, go to "this lane" and turn **ALGORITHM** on TARGET TRACK, TARGET PAGE or TARGET KNOB. The lane moves at once to the next knob there that can be a lane and that no other lane of the pattern has. Or choose LEARN TARGET and turn the knob you mean, on any page. The lane keeps its steps and values, kept inside the new knob's range, and the knob it left goes back to its own value.

On the Lanes page, the white keys are the pattern's steps, and **OCT−** and **OCT+** show its other bars. A step's key is lit when the lane has a value there. Tap a step to put the knob's current value on it, and tap it again to take it off. Hold a step and turn **KNOB 4** to set its value, which reads in the knob's own units, as on its page. With no step held, **KNOB 4** sets the step you tapped last. That step is outlined, and the knob reads STEP and its number. Here **KNOB 4** only ever sets the lane's values. It never moves the knob itself, which you play on its own page. To take the values off steps, hold them and press **SEL**.

A lane's shape is how it goes from one value to the next. **step** jumps at each value, **ramp** moves in an even line, **slow start** goes slow and then fast, **slow end** goes fast and then slow, and **smooth** is slow at both ends, like an S. A new lane starts smooth. A lane from a project saved before shapes existed is a ramp, because it used to glide. On the Lanes page, turn **PRESETS** for the next shape (after smooth comes step again), and the curve on the screen changes to match. In the **SEL** list, turn **ALGORITHM** on the SHAPE row under "this lane" to go through them. A moving shape goes from each value to the next over the steps between. After the last value, the knob stays there until the pattern comes around. Before the first value, a step lane leaves the knob alone, and the other shapes move there from wherever the knob is. If you change a value while the lane plays, it follows at once, going from where the knob is now to the new next value in its shape.

To record a lane, hold **REC** on Lanes while it plays and turn **KNOB 4**. Your moves are written on the steps as they play.

While a lane holds a knob, the knob shows the value playing and moves with the lane wherever the knob is drawn: on its page, in the Master filter's curves, in an effect's picture and on Mix. A thin tick on its bar shows where the knob itself is set. This is part of SHOW MODULATION. With it off, the knob shows its own value, and the value playing is a red dot, as for a lock.

When a knob is moved in more than one way, the knob you turn by hand wins. Turning it takes the knob back until the lane's next value, starting from the value playing so it doesn't jump, and that becomes the knob's own value. The lane comes next, from its first value on. While a lane holds a knob, the pattern's own locks and motion on that knob wait. They aren't changed, and they play again when the MOD track lets go. The knob's own value comes last.

When a scene or a song slot starts a different MOD pattern, that pattern starts from step 1. When it has the same MOD pattern as the one playing, the pattern carries on where it is, so a sweep can run across scenes. When the MOD track lets go of a knob, the knob glides back to its own value, or to the pattern's lock on it. That happens with a scene set to none ("-"), with the mute (black key 11 on Arrange), with a pattern that has no lane on that knob, and when you remove the lane. If the next pattern has a lane on the same knob, the lane carries on from where it is instead. When the mute ends, the lanes pick up from where the pattern is. When you stop, every knob goes back to its own value, as the locks do. The MOD track has no MIDI channel. It sends no CCs, and a lane's moves aren't sent out as the knob's CC.

The lanes share their room with the locks and motion. The project holds 96 in all.

## Mix and master

Press **GLO** for the Mix page, with a meter for each track. Each black key belongs to its track, and its mutes are the mixer's: they turn off the track's sound, not its notes. The track keeps playing underneath, so whatever is already in FX I and FX II rings out, and a mixer mute stays as it is whatever the scenes or the song do. The project saves these mutes, but the scenes don't hold them. Arrange's black keys are different, because they mute notes, scene by scene.

- Tap a black key to mute the track's sound. Its own sound and its sends to FX I and FX II fade out over a few milliseconds. Tap it again to bring it back. A crossed speaker replaces the track's number, and its fader dims.
- To do all of this from any other page, hold **GLO**. The black keys then work as they do here: tap to mute, hold **HOME** and press a black key to solo, hold a kit's key and press white keys for its sounds. The page and the selected track stay as they are, so you can sweep a filter with one hand and mute with the other. While you hold it, the other keys do nothing, so you can't play a note or change a step by mistake.
- Hold **SEL** and tap a black key to make the track **wet only**. Its own sound goes off, but its sends stay on, so you hear only its reverb and echoes. A "W" replaces its number. To bring the track back, do the same again, or just tap the key.
- To mute a kit's sounds one by one at the mixer, hold the kit track's black key and press white keys 1 to 11. A lit white key means that sound is heard.
- Hold **HOME** and press a black key to solo its track. Every other track is muted at the mixer. Press more black keys while you hold **HOME** to solo those tracks together, and press a soloed track's key again to take it out. A soloed track is heard even if you had muted it. The solo stays on when you leave Mix, and **SOLO** shows to the right of the meters. To end it, tap any track's black key on Mix, and the tracks come back as they were.

A black key is lit when its track is heard, dim when it is wet only, and off when it is muted at the mixer or left out of a solo. A kit's key flashes when some of its sounds are muted. FX I and FX II's black keys only select them, and they have no mute. A track whose notes are muted in the scene is dimmed, with a bar under its number, and its meter still moves in gray as its steps go by, so you can tell it from an empty track. Turn **KNOB 1** and **KNOB 2** to set the sends to FX I and FX II, **KNOB 3** to set the pan and **KNOB 4** to set the level. On a drum track, you set the sends for each key on the Sends page of **FX**.

Turn **SELECT** for more pages:

- FX I and FX II are the two send effects (see [FX I and FX II](#fx-i-and-fx-ii)).
- Master EQ has low, mid and high (64 is flat) and **drive**. At 0, drive is off and the screen says "drive off". Turn it up to drive the whole mix, by up to +8 dB, into a soft clipper just before the limiter. Nothing changes up to about 6 dB under the ceiling. Above that, the peaks are rounded off smoothly, so the mix gets louder and denser, with the tips of the kick and snare shaved and a little grit added. The column at the right of the page rises from the bottom to show how hard you push, and a gray bar hanging from the top shows how deep the loudest peaks go into the clipper right now. With no bar, nothing is touched, and a short bar means the peaks are just being rounded. If the bar keeps reaching the bottom, the peaks are flattened against the ceiling, with several dB taken off them. You hear that as distortion, so push less.
- Master FX has one effect on the whole mix (see [Effects](#effects)).
- Master filter has DJ filters on the drums, on the synths and on the whole mix (below).
- Master out sets the drums' level, the melodic tracks' level, the compressor and the pump. On each of these pages, the **SEL** list shows that page's knobs under PROJECTS and SETTINGS. On Master out, it also has what the pump follows, its release and accent, and the master level.

The FM-1's own settings are in SETTINGS, at the top of every GLO page's **SEL** list (see [The SEL lists](#the-sel-lists)). The clock can be internal, receive or send (see MIDI, below). NOTES OUT is on to start with. The theme starts as b/w, and you can switch it to tape deck or blueprint. On every page, the header shows the scene that's playing ("S3") before the tempo. To set the count-in, hold **REC** while stopped and turn **KNOB 2** (COUNT).

The **LFO** page comes after Master out, and it holds the shared LFO. The project has one, and it moves the tracks you choose. Use it to open the filters of a few tracks together in one sweep, or to make a one-bar loop breathe across a 16-bar section.

- **KNOB 1** sets the shape: off, sine, triangle, saw up, saw down, square, random or pump.
- **KNOB 2** sets the rate, from 16 bars to a sixteenth in time with the tempo, or 0.02 to 10 Hz free.
- **KNOB 3** sets how much, in either direction.
- **KNOB 4** sets what it moves: cutoff, resonance, pitch (up to 12 semitones), pan, volume, the FX I or FX II
  send, or Insert 1's first knob ("insert 1").

Press black keys 1 to 8 to choose the tracks it moves, and their keys light up. The LFO starts again from the beginning when you press **PLAY**, so a long sweep lines up with the bars. On a kit, it moves every sound or just one. Press white keys 1 to 11 to choose one sound, such as a hat's pitch or the snare's send, and press white key 12 to go back to every sound. The "insert 1" destination always moves the whole kit's Insert 1.

Choose **pump** to duck the tracks you choose, as a track LFO's pump does, but for several tracks at once. Use it to duck a pad and a bass under the kick and leave a drum loop alone. With pump, **KNOB 2** sets the source (kicks at first, or a track, the metronome), **KNOB 3** how much it ducks and **KNOB 4** how fast the sound comes back. A pump always ducks the volume. On a kit, press a white key to duck just one sound, such as the hats.

**Master FX** puts one effect on the whole mix, after the EQ and before the compressor. You can choose any effect from the list the inserts and FX I and FX II use. For details, see [Master FX](#master-fx).

**Master filter** has three DJ filters, one knob each. **KNOB 1** filters the drums: every kit track, and what they send to FX I and FX II. Their reverb and echoes follow the filter, while what is already ringing in FX I and FX II rings out. **KNOB 2** filters the melodic tracks and what they send, before the drums and the FX returns join them. **KNOB 3** filters the whole mix, returns and all, after the compressor and the pump and before Master EQ's drive and the limiter. Turn a knob left of the middle for a low-pass that closes from 20 kHz down to 60 Hz, or right of it for a high-pass that opens from 20 Hz up to 8 kHz. In the middle (62 to 66) the filter is off and the sound is exactly as it would be without it, and a new project starts there. **KNOB 4** sets the resonance of all three, up to a strong peak at the cutoff, and the level is made up for it so a resonant sweep doesn't jump. A filter glides as you turn it, by hand or over MIDI, and fades in when you leave the middle. To take the drums out for a breakdown, turn **KNOB 1** to the left and leave the bass and chords playing. To thin the synths under a full kick, turn **KNOB 2**. For a build, open the mix's high-pass, and drop it back to the middle on the one. The screen draws each filter's curve, and each knob's bar grows from the middle, to the left for a low-pass and to the right for a high-pass.

A kit's sends go through its own filter too, just as its sound does. That's the dynamic filter on the Filter page under **ENV**. A kit's inserts don't reach its sends, so a kit with drive on Insert 1 sends clean hits to FX I and FX II.

**Pump** is **KNOB 4** on Master out. Each time the kick plays, it lowers the mix by up to 24 dB and lets it swell back up. That's the big-beat breathing of house and French touch. When a kit drives the pump, through its kick or as a kit track, it lowers the melodic tracks and leaves the drums alone, so the kick keeps its punch. When a melodic track or the metronome drives it, it lowers everything. Accented kicks pump harder. The pump works even with comp at 0, and even when the kick is muted. So a silent kick can drive it: write a kick on a track, mute it, and the mix breathes to a beat nobody hears. At 0 the pump is off, and a new project starts there. Its **SEL** list has these rows:

- **PUMP SOURCE** sets what drives the pump. **kick** means any kick of a kit: black key 1, or any key with the kick model. **T1** to **T8** means that track. On a kit track, that means its kicks, so one kit's kick drives the pump and another's doesn't. On a melodic track, it means any note, whether it's a bass, a chord or a muted ghost track. **metronome** means the click, on every beat while it sounds.
- **release** sets how fast the mix swells back, from 10 ms to 1.5 s. It starts at 107 ms. Long releases breathe
  across the beat, and short ones only nick the kick's tail.
- **accent**, when on, makes each hit pump by its velocity, so a soft hit pumps about half as deep as a full one.
  When it's off, every hit pumps fully.
- **master level** sets the output level, which is the drive into the limiter. 100 is unity.

This pump works on the whole mix. A track's own pump LFO (above) still ducks just that track. Use the track's pump LFO for a bass that gets out of the kick's way while the rest plays on.

<img src="img/screen-mix.png" width="240" alt="Mix: a meter for each track while playing; knobs fx I, fx II, pan and level" title="The mixer"> <img src="img/screen-sends.png" width="240" alt="FX&#x27;s Sends page: the track&#x27;s sends to FX I (delay) and FX II (reverb lush), its pan and level" title="The sends"> <img src="img/screen-master.png" width="240" alt="Master EQ: low, mid and high, flat at 64" title="Master EQ"> <img src="img/screen-master-filter.png" width="240" alt="Master filter: three curves, the drums' a resonant low-pass at 5.8 kHz, the melodic group's and the mix's high-passes at 73 Hz; knobs drums LP 5.8 kHz, mel HP 73 Hz, mix HP 73 Hz, res 90" title="Master filter"> <img src="img/screen-master-out.png" width="240" alt="Master out: bars for drums, melodic, comp and pump; knobs drums 100, melodic 100, comp 30, pump 4.0 dB" title="Master out">

### Bluetooth

LOOM-8 can play through Bluetooth headphones or a Bluetooth speaker, and it can connect to a Bluetooth MIDI keyboard or controller. You set both up in SETTINGS, under BLUETOOTH: press **GLO**, press **SEL**, and choose SETTINGS, then BLUETOOTH. The BLUETOOTH row shows whether MIDI and audio are on. Its list has two pairs:

- **BT MIDI** turns Bluetooth MIDI on or off. To switch it, turn **ALGORITHM** or press **SEL**. When it's off, the FM-1 stops showing up as a Bluetooth MIDI device and lets go of any computer, phone or MIDI device connected. Bluetooth audio keeps working. BT MIDI is on to start with.
- **MIDI DEVICE** shows the MIDI device connected, "choose", or "BT MIDI off". Press **SEL** to choose one. If BT
  MIDI is off, turn it on first.
- **BT AUDIO** turns Bluetooth audio on or off. To switch it, turn **ALGORITHM** or press **SEL**. Turning it on connects the device you used last.
- **AUDIO DEVICE** shows the headphones or speaker playing, or "choose". Press **SEL** to choose one.

To connect headphones or a speaker, put them in pairing mode, then press **SEL** on AUDIO DEVICE. The list's first line tells you what to do. It says "looking for devices..." while LOOM-8 looks, "choose one and press SEL" once it has found some, or "none found. Turn on pairing". The devices you've used before come first, marked "paired", and the one in use shows "playing" or "connecting" instead. After them come the devices LOOM-8 found, marked "new". Turn **SELECT** to one and press **SEL** to connect. A new device is paired and remembered, and LOOM-8 remembers four. While Bluetooth audio plays, the FM-1's own speaker and headphone jack are silent. The sound reaches your ears 250 to 400 ms after you play, because LOOM-8 keeps a little sound in reserve so that it doesn't break up. Use it for listening, not for playing in time. If the headphones go silent or the sound breaks up, turn them off and on again.

- **LOOK AGAIN** looks for devices again. The sound stops for a moment while it looks, because the radio can't look
  and play at once.
- **FORGET** forgets a remembered device. Choose the device with **ALGORITHM** and press **SEL**. LOOM-8 asks first.

LOOM-8 keeps both settings when you restart. BT MIDI stays off if you switched it off. When BT AUDIO is on, LOOM-8 reconnects the device you used last. A new project, and every project you load, keeps these settings as they are.

To connect a MIDI keyboard or controller, switch it on, then press **SEL** on MIDI DEVICE. LOOM-8 looks for Bluetooth MIDI devices while the list is open, and the list's first line says so. The devices it finds are marked "found". Turn **SELECT** to one and press **SEL** to connect. Its notes and CCs play LOOM-8 just as a computer's would, and what LOOM-8 sends goes to it too. To disconnect it, press **SEL** on MIDI DEVICE again, then on DISCONNECT. LOOM-8 has one Bluetooth MIDI link at a time, so while a computer or phone is connected to the FM-1, LOOM-8 can't connect to a device.

In both lists, press **SAVE** or **SEL** to connect the device you've chosen, and press **HOME** to go back to BLUETOOTH.

When a phone or an app asks for a code to pair with the FM-1, the header shows the code on every page ("PIN 042613"), and the screen reader says it. Type it on the phone.

### MIDI over USB and Bluetooth

LOOM-8 speaks MIDI over USB and over Bluetooth, and it works the same on both. What comes in from either one plays,
and what LOOM-8 sends goes out on both.

While LOOM-8 runs, the FM-1 shows up as a Bluetooth MIDI device, unless BT MIDI is off. Its name is "FM-1" and four letters and digits of its own ("FM-1 5132"). The name stays the same every time, so you can tell two FM-1s apart. On a Mac, open Audio MIDI Setup, choose Window > Show MIDI Studio, click the Bluetooth button, and click Connect next to your FM-1. On an iPhone or iPad, connect from the app you play with. Most apps have a Bluetooth MIDI button in their MIDI settings. Bluetooth bunches messages together, so LOOM-8 plays a clock that comes over Bluetooth by the times the sender stamped on it. The tempo is as steady as over USB, but about 75 ms late. To line LOOM-8 up with your DAW, set the DAW's clock delay (or MIDI sync offset) to send the clock about 75 ms early. Notes and CCs play as they arrive.

#### Clock

Use CLOCK, in SETTINGS under MIDI, to decide who keeps time:

- **receive** is the setting to start with. LOOM-8 follows a MIDI clock coming in, with its Start, Continue and
  Stop, and sends no clock. With no clock coming in, it plays at its own tempo. Half a second after a clock stops,
  it goes back to its own tempo.
  If clocks come in on two ports, such as USB and the TRS jack, LOOM-8 follows the first one and ignores the other,
  with its Start and Stop, until the first has stopped for half a second.
  When your DAW starts from the middle of its song over USB, LOOM-8 starts there too. The DAW sends LOOM-8 a Song
  Position Pointer, and on Continue LOOM-8 starts at that place. On the Song page, that means the right slot and bar.
  On other pages, each track starts at the step it would be on. Start always plays from the top, including the
  song's first slot.
- **send** has LOOM-8 keep time and send its clock, with Start, Continue and Stop, over USB and Bluetooth. It
  ignores any clock or Start and Stop coming in.
- **internal** has LOOM-8 keep time without following or sending a clock.

A project from 0.7 or older opens on send if it sent the clock, and on internal if it didn't.

Notes and clock from USB and the TRS jack play about 6 ms after they arrive, always by the same amount, so a DAW's timing stays even.

The TRS jack is a MIDI input. Notes, CCs, Program Change, and MIDI clock with start and stop all work from it, just as over USB. Only SysEx doesn't. The FM-1 has no MIDI out jack, so LOOM-8 sends only over USB and Bluetooth.

#### Channels and notes

Each track has its own channel. T1 to T8 start on channels 1 to 8. To put a track on another channel, use MIDI CHANNEL on the track's **SEL** list (**EDIT**). The track sends its notes and CCs on that channel, and notes and CCs that come in on it play the track. Several tracks can share a channel: they all send on it, and a note that comes in plays them all. FX I is on 9, FX II on 10, and the master and the scenes on 11, as long as no track is set to that channel. Notes on any channel that no track is set to (12 to 16 to start with) play whichever instrument track is selected. If the conductor or the throws track is selected, those notes play the last instrument track you had selected. To keep those channels free for other gear on the same MIDI connection, set OTHER CHANNELS (SETTINGS, under MIDI) to **ignore**. With **play selected**, the setting to start with, they play the selected track. LOOM-8 then ignores everything on a channel that no track, FX or the master is on, including CC 113 to 116. Like CC IN, OTHER CHANNELS belongs to the FM-1 and is kept across projects. Notes on 9 and 10 do nothing while FX I and FX II have them. On a kit track, notes 36 to 46 (C1 to A#1) play black keys 1 to 11, both coming in and going out. Other notes do nothing on a kit. Pitch bend on a track's channel (or on a channel no track is set to) bends that track up to 2 semitones either way.

A kit's eleven sounds are on eleven notes in a row, in and out: the first sound (black key 1) on note 36, the second on 37, up to 46. To match a drum machine that starts its kit elsewhere, such as a Seqtrak on note 60, use FIRST NOTE on the kit's **SEL** list (**EDIT**). It shows the note's name and number, such as "C4 (60)", and it's saved with the project.

A sustain pedal (CC 64) works on the tracks of its channel, the same as their notes. While it's down, keys you let
go keep sounding until the pedal comes up. Notes you record while it's down last until it comes up, so they play
back the same without the pedal. A kit's keys ignore it.

Each track's **SEL** list on **EDIT** has MIDI OUT and MIDI CHANNEL. With MIDI OUT on, the track's notes go out on
its channel, as long as NOTES OUT (SETTINGS, under MIDI) is on too. MIDI OUT is on in a new project. To play an outside synth that
listens on a fixed channel, set the track's MIDI CHANNEL to that channel. If a note is still sounding when you change
the channel, it ends on the old one.

Notes that come in play the track, and record, but LOOM-8 doesn't send them back out. It doesn't send the arp or
strum they start either, so a DAW that sends them back doesn't cause a loop. The keys you play on LOOM-8 and the
sequencer's notes do go out. A track's arp, strum or hold follows the last key that played it. So if a note from
your DAW joins an arp you're holding on LOOM-8, the arp stays off MIDI out until you play a key on LOOM-8 again.

#### CCs and Program Change

Each track listens for CCs on its own channel. FX I listens on channel 9, FX II on channel 10 and the master on
channel 11. A CC moves the matching knob or switch, scaled to its range. On a channel no track is set to, it moves the knob or
switch of the selected instrument track.

| CC | Synth track | Kit track |
| --- | --- | --- |
| 7 | level | level |
| 10 | pan | pan |
| 91 / 93 | send I / send II | every sound's send I / II, moved by the same amount |
| 9 | mute (64 and up: muted) | mute |
| 74 | cutoff | the bus's hi cut |
| 71 | resonance | the bus's low cut |
| 73 | attack | - |
| 72 | release | - |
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
| 16-18 / 19 | the effect's knobs 1-3 / the return | EQ low / mid / high / drive |
| 20-23 | - | Master FX: the effect / knob 1 / knob 2 / mix |
| 24-27 | - | drums level / melodic level / comp / pump |
| 28 | - | pump release |
| 29 | - | Master FX: knob 3 |
| 30 / 31 | - | Master filter: the drums' filter / the melodic filter |
| 74 / 75 | low-pass / high-pass | Master filter: the mix's filter (74) |
| 71 | - | Master filter: the resonance (all three) |
| 93 | feed into FX II (channel 9 only) | - |

To have a controller's knobs follow the FM-1's, send CC 113 to 116 on any channel. They turn **KNOB 1** to **KNOB 4** on the page on screen, for the track that's selected, so the same four knobs reach every engine's own knobs and every page. When you change page or track, they change with it. On a page whose knobs set a value, the CC sets it, scaled to its range. On other pages, such as Steps, a change in the CC turns the knob, as turning the FM-1's knob does, and the first value only tells LOOM-8 where your knob is. With CC IN set to relative, each value is a turn. LOOM-8 doesn't send these CCs back out. With OTHER CHANNELS set to ignore, they work only on the channels LOOM-8 uses.

A mute CC (CC 9, or 16 to 26 on a kit) works like a black key on Arrange. It mutes the track's notes and is saved into the scene that's playing. The Mix page's mutes turn off the sound, and they have no CC. The mutes for a kit's sounds work on the first four kit tracks, as on Arrange. While you record, a CC on a track's parameter records into that track's own automation. That works while you hold **REC** during playback, and while you record with **REC** held and **PLAY** pressed.

To choose scenes 1 to 32 over MIDI, send Program Change 0 to 31 on channel 11, or notes 36 to 67 (C1 up) on that channel. This works like Arrange's white keys, and SWITCH SCENES AT decides when the change happens.

Use CC IN, in SETTINGS under MIDI, to tell LOOM-8 what a controller's knobs send. **absolute** is the setting to start with, for pots and faders. A CC's value is where the parameter goes. **relative** is for endless encoders that send relative values. On a Launchkey, set its encoders to relative. Each message turns the parameter by its amount, in the knob's own steps, so nothing jumps when the FM-1's value and the encoder's disagree. Both of the usual relative codes work: values around 64 (65 is +1, 63 is -1) and signed values (1 is +1, 127 is -1). Mutes work the same in both settings, because a mute is a switch. A value of 64 or more mutes, and less unmutes, so a pad that sends 127 and 0 mutes and unmutes. Like CC OUT, CC IN belongs to the FM-1 and is kept across projects.

CC OUT is in SETTINGS, under MIDI, and is on to start with. With it on, when you turn a mapped knob or change a mapped **SEL** row by hand, LOOM-8 sends its CC on the track's channel, as long as the track's MIDI OUT is on. FX I, FX II and the master always send. Apart from mutes, LOOM-8 never sends back what comes in. It never sends locks, automation or presets either. It doesn't send a kit's CC 91 / 93, because each sound's own send is a separate parameter, and that isn't mapped.

Mutes are the exception. With CC OUT on, whenever a track's mute changes, LOOM-8 sends CC 9 on the track's channel (127 muted, 0 playing), as long as the track's MIDI OUT is on. It sends it however the mute changed: on Arrange, by a scene, or by a CC 9 that came in. That way a controller's mute pads follow LOOM-8. When the change came from the controller, LOOM-8 sends back the same value, so nothing changes there. Only the notes' mutes are sent. The Mix page's mutes and solo send nothing.

PROGRAM CHANGE OUT comes after CC OUT and is off to start with. With it on, when the scene changes
on LOOM-8 or when you load a project, LOOM-8 sends that scene's Program Change on channel 11. A scene change that
came in over MIDI isn't sent back.


#### Recording over USB

You can also record LOOM-8 on a computer over USB, where it appears as an audio input with ten channels at 44.1 kHz. Channels 1 and 2 carry the master, as you hear it. Channels 3 to 10 carry tracks 1 to 8, one track each, so you can record every track on its own. Each track's channel has the track at its level, before its pan, with its own filter and inserts. The send effects and the master's EQ, Master FX, filters, compressor and pump are only on channels 1 and 2. A track muted on Arrange or at the mixer is silent on its channel. To set the level of all ten, use USB AUDIO in SETTINGS. With **follows volume**, MASTER sets it. With **full level**, the speaker follows MASTER and the recording stays at full level. With **stereo**, the master is recorded at full level, as with **full level**, and channels 3 to 10 are silent. Use **stereo** when you only record the master, because sending the tracks takes some of LOOM-8's time, which a busy song may need.

On Windows, a DAW such as Reaper uses one audio driver at a time. With WASAPI or ASIO, LOOM-8 and the device you
listen on must run at the same rate. Most headphones and speakers are set to 48 kHz, so set yours to 44.1 kHz too:
open Windows' Sound settings, choose the output device, and set its format to 44100 Hz. If it has to stay at
48 kHz, choose DirectSound in your DAW instead, which converts between the two rates. A bridge such as ASIO4ALL also
converts, but what you hear through it can distort. The recording itself stays clean.

#### USB devices on LOOM-8 SD

In LOOM-8 SD, the FM-1's USB port can also host a device: a USB MIDI keyboard or controller, or a USB drive with
your samples. Press **GLO**, press **SEL** and choose SETTINGS, then set **USB PORT** to **host**. Then set
**CARD**: **m-card** to play a MIDI device on the port and keep your samples on the m-card, or **USB drive** to read
your samples from a drive (see [A USB drive instead of the m-card](#a-usb-drive-instead-of-the-m-card)).

- The FM-1 gives its USB port no power, so plug the device in through a powered OTG cable or a powered hub.
- A MIDI device plays LOOM-8 as a computer would, and what LOOM-8 sends goes to it.
- One device runs at a time. On a hub with several, LOOM-8 SD takes a USB drive when CARD is USB drive, and a MIDI
  device when CARD is m-card. If there's none of that kind, it takes the first one it finds.
- While USB PORT is host, a computer can't see the FM-1. Set it back to **standard** to connect a computer, install
  or back up. At every start, the FM-1 waits 3 seconds for a computer before it hosts.
- Audio devices on the port don't work. The standard LOOM-8 build has no USB host.

## Saving

When you turn the FM-1 on, LOOM-8 opens the project you saved or loaded last. It saves by itself three seconds
after your last change, but only once it is stopped and silent, because writing to the flash would cut the sound.
Until it saves, the header says "unsaved" and **SAVE** lights. Press **SAVE** to save at once.

To save to another slot, hold **SAVE** and press white key 1 to 3, or 1 to 16 on LOOM-8 SD. You can also choose SAVE TO in PROJECTS, on **GLO**'s **SEL** list, and turn **ALGORITHM** to the slot. If the slot holds another project, LOOM-8 asks first. NEW PROJECT starts in the first empty slot. If all three slots are taken, the new project has no slot, and it isn't saved until you use SAVE TO. To save only when you press **SAVE**, press **GLO**, press **SEL**, and set AUTOSAVE to off in SETTINGS, under PLAYING. That setting applies to every project.

A new project starts with a band chosen at random from the factory presets. T1 gets the kit. T2 to T8 get a mono bass, a polyphonic synth, a pad, a mono lead, keys, an effect, and a pluck, bell or voice, and every track follows the conductor. To choose another band for T2 to T8, use RANDOMIZE T2 TO T8 on **HOME**'s **SEL** list. It asks first, and it keeps your patterns, the kit and the mix. A project saves every knob as you left it, not the preset it came from.

Projects have no names. Each project is its slot. PROJECTS, on **GLO**'s **SEL** list, shows them as PROJ 1 to PROJ 3, or PROJ 1 to PROJ 16 on LOOM-8 SD, each with its tempo and scenes, and marks which slots are empty and which one is open. SAVE TO shows the slot it will save to the same way.

LOOM-8 loads projects saved by 0.5-beta to 0.5.4-beta and converts them. Their scenes go into the thirty-two scenes, MIDI notes are switched on, and T1 to T8 go on channels 1 to 8. Projects saved by this version don't open in older versions.

You can keep the three projects, the user presets and kits, and your samples on a computer, and put them back later. Open <https://charlesvestal.github.io/fm1-loom/backup/> in Chrome or Edge with the FM-1 connected by USB. A backup holds the projects as they were last saved, so save anything you want in it first. Putting a backup back replaces all three projects and the presets. LOOM-8 asks first on its screen, and only while it's stopped. Press **SEL** for yes or **HOME** for no. Once you say yes, the page sends the samples too. This takes about 20 seconds, and the sound stops while they are written. If the backup was made before the page kept samples, your samples stay as they are. To do the same from a terminal, run these in the firmware's folder:

- projects and presets: `python3 base/tools/fm1_backup.py backup FILE --magic LM8B` and `restore FILE`
- samples: `python3 tools/loom_samples.py backup FILE` and `restore FILE` (its `restore` also takes the backup
  page's file)

To keep a track's sound, go to a sound page, hold **SAVE** and press white key 1 to 16. The sound becomes that
user preset, U1 to U16. For U17 to U64, use SAVE AS PRESET on the page's **SEL** list.

To load preset packs or share your own, use the site's Presets page (<https://charlesvestal.github.io/fm1-loom/presets/>) in Chrome or Edge, with the FM-1 connected by USB. It shows a library beside the FM-1's 64 user presets and 8 user kits. Open a preset pack, a backup, or a Juno-106 or Prophet-5 bank of your own. A bank is a `.syx` file, and the page turns its patches into knit sounds. Drag the presets and kits you want onto the FM-1's slots, or select several and click a slot to fill the slots from there on, then press **Send to the FM-1**. LOOM-8 saves each one and says so. Sending replaces only the slots you filled. To rename a preset or kit on the FM-1, use **Rename** beside it, type the name (up to 11 characters) and press Enter. To keep what the FM-1 holds as a pack, to share or to put back later, use **Save the FM-1's presets**.

## Export a song

Use the export page to make a WAV file of a project's song, or of one of its scenes played up to 16 times. Open <https://charlesvestal.github.io/fm1-loom/export/> and open a backup there. It can be one you saved on the backup page, or one saved with Save backup in the emulator. Or read it straight from the FM-1: connect it by USB and press **Read from the FM-1** in Chrome or Edge. This reads the projects, the presets and the samples, and changes nothing on the FM-1. The samples take the longest, up to a minute. LOOM-8 can keep playing, but if you have changes that aren't saved yet, stop it first so they're in the export too. Then choose the project and what to play, and press **Export**. Once through a scene lasts as long as its longest track that plays. Your browser renders it faster than real time, so you don't need the FM-1 for it. The file is 16-bit, 44.1 kHz stereo, at the level LOOM-8 sends to USB audio. It goes on after the music until the reverb and the echoes fade out. Every voice sounds in the file, so a busy song can sound fuller than it does on the FM-1.

Press **Export stems** instead for a zip of the same render. It holds the master as master.wav, and each of tracks 1 to 8 as a mono WAV of its own, named after its track, engine and sound. All nine files are the same length, so they line up from the start. Each track's file has the track dry, at its level and before its pan, with its own filter and inserts. Its sends to FX I and FX II, those effects, and the master's EQ, Master FX, filters, compressor and pump are only in master.wav. A muted track's file is silent. These are the same tracks LOOM-8 sends over USB audio. The zip also holds the notes, as notes.mid.

Press **Export MIDI** to save the notes as you wrote them, in a MIDI file at the project's tempo. It's ready right away, because nothing plays. It has a track for each of T1 to T8 that has notes, with each step's notes, velocity, length and nudge. Patterns loop and scenes follow the song, as they do when LOOM-8 plays. Muted tracks and kit sounds are left out. A step with a chance or a condition is always in the file. Swing, players such as the arp, the conductor, weaves, throws, step tricks, locks and MOD aren't in it, so it can sound different from the audio. It starts at the same point and has the same tempo as the stems, so the two line up. A kit's black keys 1 to 11 are the notes 36, 38, 42, 46, 39, 45, 50, 63, 70, 67 and 75. On a slice track, each note chooses a slice.

## Page by page

| Button | Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | Keys |
| --- | --- | --- | --- | --- | --- | --- |
| HOME | Arrange | tempo | groove | amount | the track's pattern | white: scenes (OCT: 17 to 32), black: the scene's note mutes (hold a kit's: white 1-11 are its sounds); SEL: switch scenes at, time signature, copy, paste and clear scene, RANDOMIZE T2 TO T8, all notes off |
| HOME, SELECT | Song | slot | scene | bars | at end | white: add a scene (OCT: 17 to 32) |
| SEQ | Steps | pattern | length | scale | direction | white: steps, black: sound (drums); SEQ held: a keyboard |
| SEQ, a step held | Steps | velocity | length | chance | pitch | white: length or more steps, black: sounds; PRESETS: the step's sound shown (drums: velocity, chance and tricks are its) |
| SEQ, a step held + ARP | Steps | trick 1 | its value | trick 2 | its value | PRESETS: the step's sound shown (drums) |
| SEQ, SELECT | Feel | groove | gate | rotate (a kit: the sound chosen) | ramp | (the steps, as on Steps) |
| SEQ (MOD) | Lanes | the scene's MOD pattern | length | scale | the value on the step held, or the step tapped last (REC held while playing: the knob itself, written as it moves) | white: steps (tap: a value or none; hold + KNOB 4: its value), OCT: bars; ALGO: the lane; PRESETS: the lane's shape; SEL: the lanes (SEL chooses one), this lane (SHAPE, its target, LEARN TARGET, remove, clear), a new lane, LEARN |
| EDIT | Engine | the engine's four | | | | play |
| EDIT, SELECT | Notes | mode | porta | bend | octave | play |
| EDIT, SELECT twice | Output | group | | low cut | volume | play |
| EDIT, SELECT (slice, slices on custom) | Slices | slice | start | fine | zoom | play |
| EDIT, SELECT (rayon) | Sub | fm decay | fm hold | keyscale | | play |
| EDIT, SELECT twice (rayon) | Ops | ops | ratio | depth | feedback | play |
| EDIT, SELECT (acid) | Sub | drive | type | shaper | | play |
| EDIT, SELECT (knit) | Osc 2 | interval | fine | wave | shape | play |
| EDIT, SELECT twice (knit) | Mod | sync | sweep | cross | sub | play |
| EDIT, SELECT 3 times (knit) | Levels | osc 2 | sub | noise | analog | play |
| EDIT, SELECT 4 times (knit) | Notes | mode | porta | bend | octave | play |
| EDIT, SELECT 5 times (knit) | Output | group | | low cut | volume | play |
| EDIT, SELECT (sample, loop modes) | Loop | loop start | loop len | | | play |
| EDIT, SELECT (tartan; tulle; lace; midi) | Voices, then Morph; Sub, then Grain; Exciter; Engine 2 | see the engine's section | | | | play |
| EDIT, drum track | Engine (Engine 2), Sound, Sends | the key's knobs; model, random, pan, volume; its fx I, fx II | | | | black: the key |
| ENV | Amp env | attack | decay | sustain | release | play |
| ENV, SELECT | Filter | cutoff | reso | env | keytrack | play; PRESETS: the type |
| ENV, SELECT twice | Filter env (not on acid) | attack | decay | sustain | release | play |
| ENV, SELECT 3 or 4 times (acid: twice or 3 times) | Mod env 1, Mod env 2 | attack | decay | release | amount | play; SEL: under knobs, MOD ENV 1 or 2: TARGET, SUSTAIN, LOOP |
| ENV, drum track | Amp env | the drum's attack | hold | decay | delay | black: the key |
| ENV, drum track, SELECT | Filter | the key's cutoff | reso | env | drive | black: the key; PRESETS: the type |
| ENV, drum track, SELECT twice | Filter env | the drum's filter attack | decay | env | - | black: the drum |
| ENV, drum track, SELECT 3 times | Kit filter | low cut | comp | drive | hi cut | play; PRESETS: on or off |
| FX | Insert 1 | the effect's first | second | third | mix | play; PRESETS: the effect; SEL: the effects, its extras |
| FX, SELECT | Insert 2 | the effect's first | second | third | mix | play; PRESETS: the effect; SEL: the effects, its extras |
| FX, SELECT twice | Sends | fx I | fx II | pan | level | play; SEL: FX I, FX II (their pages) |
| FX, SELECT 3 times | Throws | latch | | | | low: drum throws, high: melodic throws |
| LFO | LFO | type | the type's three | | | play |
| LFO, SELECT | LFO 2 | the type's fourth and fifth | | | | play |
| ARP | Players | player | its first | its second | its third | play, through the player (random: Players 2 has its randomization, Players 3 the octaves down and up) |
| ARP, SELECT | Players 2, Hold | the arp's gate, style, glide, stereo; hold | | | | play |
| ARP, SELECT | Weave | from | pattern | keep | plays | black: the track woven in, white: its pattern; SEL: KEEP AS PATTERN |
| GLO | Mix | FX I | FX II | pan | level | black: tap to mute the sound, SEL held + tap: wet only, HOME held + tap: solo (several together), a kit's held: white 1-11 its sounds; SEL: PROJECTS, SETTINGS, then the page's knobs |
| GLO, SELECT | FX I, FX II | the effect's first | second | third | return | play; PRESETS: the effect; SEL: the effects, its extras, high-pass, low-pass, to FX II |
| GLO, SELECT | Master EQ | low | mid | high | drive | |
| GLO, SELECT | Master FX | the effect's first | second | third | mix | PRESETS: the effect; SEL: the effects, its extras |
| GLO, SELECT | Master filter | drums | melodic | mix | res | |
| GLO, SELECT | Master out | drums | melodic | comp | pump | SEL: pump source, release, accent, level |
| GLO, SELECT | LFO | shape | rate | amount | target | black: the tracks it moves; white 1-11: a kit's sound, 12 all |

The aux tracks have their own **EDIT** pages:

- On COND, the first page has key, scale, keys to and snap. Page 2 is Routing, where black keys 1 to 8 choose which tracks follow the conductor. A lit key follows, and a glowing one doesn't. Page 3 is Follow, where you turn **KNOB 1** or press a black key to choose the track the chords come from.
- THROW has latch.
- WEAVE has latch.
- MOD has its Lanes page on **SEQ** and **EDIT** alike.
- FX I and FX II have the effect's three knobs and the return. Page 2 has hp, lp and the send to FX II.

## Questions

### Is there a chord or scale mode?

Yes, the conductor. Turn **ALGORITHM** to COND to set the song's key and scale and play its chords, and the tracks that follow it move with them. The strum player builds a chord in the key from one key, and tartan's "in key" chords follow the scale. For details, see [Following the conductor](#following-the-conductor).

### Can the arp play the chords I write on steps?

Yes. With the arp on, a step's notes play as an arpeggio for as long as the step lasts. Give the step a longer length for more notes. For details, see [Players](#players).

### Does live recording quantize?

Yes. Hold **REC** while stopped and turn **KNOB 3** (QUANT) to set how far notes are pulled onto the steps, from 0 to 100 %.

### Can it record knob movements?

Yes. While it plays, hold **REC** on a sound page and turn a knob. The motion is recorded for as long as you hold **REC**. To move a knob over many bars instead, use a lane on the MOD track.

### Is there sidechain?

Yes, the pump. Press **GLO**, turn **SELECT** to Master out and turn **KNOB 4**. The whole mix ducks with the kick. Press **SEL** to choose what drives it and how fast it comes back.

### Can I use my own drum samples?

Yes. Use Make a kit on [the samples page](https://charlesvestal.github.io/fm1-loom/samples/) to put your samples on a kit's black keys and save it as a user kit. You can also set any kit key's model to sample and choose a sample there.

### Can I control LOOM-8 from a MIDI controller?

Yes. Notes and CCs come in over USB, Bluetooth and the TRS jack. Each track listens on its own channel (T1 to T8 start on channels 1 to 8), and a CC moves the matching knob. CC 113 to 116 on any channel turn **KNOB 1** to **KNOB 4** on the page on screen. For details, see MIDI in [Mix and master](#mix-and-master).

### Where is the tempo?

Press **HOME** and turn **KNOB 1**. You can also hold **HOME** and turn **SELECT** on any page.

### Is LOOM-8 the same as Loom FM-1?

No. Loom FM-1 is a different firmware by another author, with a similar name. LOOM-8 is this one, by Charles Vestal, and its card on The Firmware Hub says LOOM-8.

## Troubleshooting

To put the FM-1 in update mode, hold **REC** while you switch it on. If you installed m-bootloader with the web installer, the installer can reach the FM-1 in this mode, and you can hold **PLAY** instead to open m-bootloader's recovery menu. Without m-bootloader, **REC** starts the chip's own update mode, which only the rescue below can reach.

If LOOM-8 crashes, it shows a red CRASH screen and restarts by itself a few seconds later. If you report the
problem, include the numbers on that screen (a photo is easiest) and what you were doing.

If LOOM-8 crashes twice in a row while starting, it starts in SAFE MODE instead. There's no sound, but USB works,
so the web installer can reach it. Install LOOM-8 again, or put the stock firmware back from the same page. Press
**PLAY** to try starting LOOM-8 normally again. If even safe mode fails twice, the FM-1 drops into the chip's own
update mode, and only the rescue below can reach it.

### Recovering an FM-1 that won't start

An FM-1 in the chip's own update mode shows a blank screen, and neither the web installer nor M-VAVE's updater can see it. On a Mac, a script can put M-VAVE's firmware back using the USB cable you already have. M-VAVE's own M-FLASHER can do the same.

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
fork of LOOM-8. The fix that keeps the conductor's chord across the bar lines of a song comes from
[HeiaH-Shroom](https://github.com/HeiaH/HeiaH-Shroom), Lucien Kreiser's fork of LOOM-8.

Cane and voile are Mutable Instruments Braids by Émilie Gillet (MIT). Acid is X0X's 303, from Open303 by Robin Schmidt (MIT), with jc303's Devilfish ranges by midilab and dm-Rat's RAT drive by Dave Mollen (GPL-3.0). That makes LOOM-8 GPL-3.0 as a whole. The plate reverb is after 9W9 by athousanddetails, and its PlayStation modes are PSXVerb's. Lush and lush S follow Jon Dattorro's plate design, which Mutable Instruments' Clouds and Rings also use.

The factory breaks are free loops by u/FCTRYBEATS. The 909 kick, snare and clap are renders of 9W9 by
athousanddetails, and the hat is ER-99's, by Matthew Cieplak. The recorded instruments come from the Versilian
Studios Chamber Orchestra 2 Community Edition (CC0).

Bluetooth runs on Optimist's own stack by Henri David (MPL-2.0), with Android's SBC encoder (Apache-2.0), micro-ecc
by Kenneth MacKay (BSD-2-Clause), and the radio's set-up after JieLi's AC79 SDK (Apache-2.0).

LOOM-8 SD reads USB drives with code that follows [MDJ](https://mdj.mlcmgmt.workers.dev) by Midlife Crisis
Management (MPL-2.0).
