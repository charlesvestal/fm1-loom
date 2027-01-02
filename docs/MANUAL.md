# LOOM-8 manual

LOOM-8 turns your M-VAVE FM-1 into a pocket groovebox with eight tracks.

A track can play a synth, a sample, a chopped-up break, a drum kit, or another instrument over MIDI. You write short patterns, then make them move: give a step a trick, let the conductor take the band through some chords, weave two patterns together, and throw effects over the top. When you have a few scenes you like, put them in order and you have a song.

To see it played first, watch the [LOOM-8 video](https://www.youtube.com/watch?v=d84QXnfulRE).

- [Quick start](#quick-start)
- [The basics](#the-basics)
- [Steps](#steps)
- [Recording](#recording)
- [Sounds](#sounds)
- [The synth engines](#the-synth-engines)
- [Drums](#drums)
- [Samples](#samples)
- [Effects](#effects)
- [Players](#players)
- [The conductor](#the-conductor)
- [Weave](#weave)
- [Throws](#throws)
- [Scenes and the song](#scenes-and-the-song)
- [The MOD track](#the-mod-track)
- [Mix and master](#mix-and-master)
- [Saving](#saving)
- [Export a song](#export-a-song)
- [Connect other gear](#connect-other-gear)
- [LOOM-8 SD](#loom-8-sd)
- [Cheat sheet](#cheat-sheet)
- [Troubleshooting](#troubleshooting)
- [Screen reader](#screen-reader)
- [Credits](#credits)

## Quick start

This takes about ten minutes and starts from an empty project.

<!-- panel -->

The manual and the FM-1's screen name the keys as on a piano, whatever color yours are. The white keys are the 16 in the bottom row, and the black keys are the 11 in the top row. The manual counts both from the left, so white key 1 is the first key in the bottom row. On the Steps page, the white keys are the steps of the bar.

### 1. Write a beat

LOOM-8 opens on the Steps page with T1 selected, which is a drum kit. If you're somewhere else, turn **ALGORITHM** to T1 and press **SEQ**.

Press black key 1 to choose the kick, then white keys 1, 5, 9 and 13. Press black key 2 for the snare, then white keys 5 and 13. Press black key 3 for the hat, then every other white key. Press **PLAY**.

```steps
#       1... 5... 9... 13..
kick    x... x... x... x...
snare   .... x... .... x...
hat     x.x. x.x. x.x. x.x.
```

### 2. Add a bass line

Turn **ALGORITHM** one click to T2, which has a bass sound. Hold **SEQ** and play a low note. While you hold **SEQ**, the keys play notes, and LOOM-8 remembers the last one. Let go, and press white keys 1, 4, 7 and 11 to write that note. Then hold **SEQ**, play another note, let go and press white key 14.

```steps
#     1... 5... 9... 13..
T2    C . . C . . C . . . C . . A . .
```

Press **EDIT** and turn **KNOB 1** to change the sound while it plays.

### 3. Give a step a trick

Press **SEQ** to go back to the steps. Hold white key 7 and press **ARP**. Turn **KNOB 1** to ratchet and **KNOB 2** to 3, then let go. Step 7 now plays three quick notes.

Next, hold white key 1, press **ARP** and turn **KNOB 1** to cycle step. Step 1 now plays only every other time around.

```steps
#              1... 5... 9... 13..
T2 first time  . . . C . . xxx . . . C . . A . .
T2 next time   C . . C . . xxx . . . C . . A . .
```

### 4. Write one chord

Turn **ALGORITHM** to T3. Press **EDIT** and turn **PRESETS** until you find a pad you like, then press **SEQ**. Hold **SEQ** and play C, E and G together, which are white keys 5, 7 and 9. Let go and press white key 1. To make the chord last the whole bar, hold white key 1 and press white key 16.

### 5. Let the conductor move it

Turn **ALGORITHM** past T8 to COND. This is the conductor, which tells the other tracks what chord to play. Each of its steps lasts a beat, so its 16 steps are four bars.

Write a chord at the start of each bar. Hold **SEQ** and play the three keys, let go, then press the step.

| Step | Chord | White keys |
| --- | --- | --- |
| 1 | C | 5, 7, 9 |
| 5 | A minor | 3, 5, 7 |
| 9 | F | 1, 3, 5 |
| 13 | G | 2, 4, 6 |

Press **PLAY** twice to start again from the top. The bass and the pad follow the chords, though you only wrote one bar for each of them.

```notes
            C         | Am        | F         | G
T3 plays    C4 E4 G4  | A3 C4 E4  | F3 A3 C4  | G3 B3 D4
```

### 6. Throw an effect

Press **FX** and turn **SELECT** three clicks to Throws. Hold white key 2 to stutter the drums, or white key 5 for a drum build. Let go and the beat comes back. The right half of the keyboard does the same to the other tracks.

### 7. Make a second scene

Press **HOME** for the Arrange page. White key 1 is the scene you've been playing. Press white key 2 to copy it to a new scene, which starts at the next bar.

Now change something in it. Press black key 1 to take out the drums, for example. Press white keys 1 and 2 to go back and forth between the two scenes.

<img src="img/screen-arrange.png" width="240" alt="The Arrange page with scene 2 playing: each track's pattern and playhead, and knobs for tempo, groove, groove amount and the track's pattern" title="Two scenes on Arrange">

### 8. Save it

Press **SAVE**. That's a song started.

From here, try [chance and cycles](#chance-and-cycles) to keep a loop from repeating exactly, [Euclid](#euclid) for rhythms you wouldn't have played, or [weaving](#weave) two patterns into a third. To find out what a button does, hold it for a second.

## The basics

### Tracks, patterns and scenes

LOOM-8 has eight tracks, T1 to T8. Each one has a sound and eight patterns, P1 to P8. Turn **ALGORITHM** on almost any page to choose the track you're working on.

A scene says which pattern each track plays, which tracks are silent, and what key you're in. There are 32 scenes, and a song plays them in the order you choose.

```flow
Build up   steps > pattern > scene > song
```

After T8 come four more tracks that don't make sound themselves. COND is [the conductor](#the-conductor), THROW records [throws](#throws), WEAVE brings in [weaves](#weave), and MOD [moves knobs](#the-mod-track) over many bars.

### The buttons

Each button opens a group of pages, and you turn **SELECT** to go through them. The dots on the right of the screen show which page you're on.

| Button | Pages |
| --- | --- |
| **SEQ** | The pattern's steps, then Feel and Euclid |
| **EDIT** | The sound: the engine's knobs, then how the notes play and the output |
| **ENV** | The envelopes and the filter |
| **LFO** | The track's LFO |
| **FX** | The track's two effects, its sends and the throws |
| **ARP** | The arp and other players, then Weave |
| **HOME** | Arrange, where your scenes are. Press it again for Song |
| **GLO** | The mixer, the send effects and the master |

Each button opens the page you last used under it. Press it again for its first page. **HOME** always opens Arrange.

**KNOB 1** to **KNOB 4** change the four values along the bottom of the screen. **PRESETS** steps through whatever the page is about, such as sounds, effects or patterns. **OCT−** and **OCT+** move the keys an octave, except on Steps, where they show the next bar.

Hold **HOME** and turn a knob to put it back to its default. This works for sounds, effects and the mix. On a **SEL** list, hold **HOME** and turn **ALGORITHM** to do the same for the row you're on.

### The screen

<img src="img/screen-beat-playing.png" width="240" alt="Steps on T1 while a beat plays: the header, the sound a key press writes, sixteen cells, the line naming the track, pattern and scene, four knobs and two lines of hints" title="Steps, with a beat playing">

The top line names the track and the page, then the scene and the tempo. It says "unsaved" when you have changes to save. The line above the knobs tells you where you are, such as "T3 knit › P2 › S1". The two lines at the bottom always say what the controls do on this page.

Every track has its own color, and pages for the whole project share one more. What's playing right now is bright, and white outlines show what you're touching. Red means recording, or a value that's locked to a step.

Messages cover the top line for a moment. If a message ends in a question, press **SEL** for yes or **HOME** for no.

### The SEL list

Press **SEL** on any page for a list of everything else you can do there. Turn **SELECT** to choose a row.

- Rows with ↵ do something. Press **SEL** to do it. If the row shows a value, turn **ALGORITHM** to choose it first.
- Rows with ◂▸ are settings with other values. Turn **ALGORITHM** to change one, and press **HOME** when you're done.
- Rows with a small switch are on or off. Press **SEL** to switch, or turn **ALGORITHM**.
- Rows with → open another list. Press **SEL** to go in and **HOME** to come back.

If a row is dim, you can't use it right now, and it says why. The list opens on the row you used last.

### Undo

Hold **HOME** and press **REC** to undo your last change. Hold **HOME** and press **PLAY** to redo it. There is one step of undo.

### Stop the sound

Hold **SEL** and press **PLAY** to silence every note at once. The song keeps running, and echoes fade by themselves.

## Steps

Press **SEQ** to write a track's patterns. The 16 cells are one bar, and the white keys are those cells. If the pattern is longer than a bar, press **OCT+** and **OCT−** to move through it.

### Grid

On a drum or melodic track, press **SEQ** and turn **SELECT** to `Grid`. Use the same editing gestures as on Steps.

On drums, each row is a sound. The selected sound's row is highlighted. Symbols on hits show conditions and tricks,
and a plus means several modifiers. Red dots mark parameter locks.

<img src="img/screen-grid-drums.png" width="240" alt="Drum Grid with a selected sound, modifier symbols on hits and red parameter lock markers" title="Drum Grid">

On melodic tracks, Grid shows a piano roll. Bright marks show where notes start, and shaded bars show their sustain.
Turn **KNOB 4** to scroll the pitch range. White chevrons mark note starts outside the view.

<img src="img/screen-grid-melody.png" width="240" alt="Melodic Grid with piano keys, highlighted pitches and notes extending across several steps" title="Melodic Grid">

### Write notes

Hold **SEQ** and play the note or chord you want. Let go, and press white keys to write it on those steps. Press a step again to clear it. The line above the cells shows what a press will write. If you write past the end of the pattern, the pattern grows to fit.

On a drum track, press a black key to choose the sound, then press white keys.

To play along without writing anything, tap **SEQ**. The keys now play the track while the steps stay on screen, and **SEQ** blinks. Tap it again to go back to writing steps.

### Edit a step

Hold a step's white key, and the four knobs change that step.

| Knob | What it sets |
| --- | --- |
| **KNOB 1** | Velocity |
| **KNOB 2** | Length, in steps |
| **KNOB 3** | [Chance](#chance-and-cycles) |
| **KNOB 4** | Pitch. A chord moves together |

Turn **SELECT** while you hold the step for NUDGE, which plays it up to half a step early or late.

You can do more while you hold a step:

- Tap a later white key to stretch the note to that step. A line under the cells shows how far it reaches. Hold the
  later key for 700 ms or longer to release both steps without changing their length.
- Press **OCT−** or **OCT+** to move the step left or right.
- Press a black key on a drum track to add another sound, or take it off.
- Tap **SEQ** to replace its notes. Play the new chord, then tap **SEQ** again.
- Tap **SEL** to open the step menu. The keys of the steps you chose flash, and you can let them go while the menu is open. Press **HOME** to close it. With several steps selected,
  the menu lists each distinct note or drum sound. Removing one takes it off every selected step that contains it.
  You can clear or paste to several steps at once. To copy, select one step.

To edit several steps at once, hold the first one, press the others, and turn a knob.

Each sound on a drum step has its own velocity, chance, pitch and tricks. Choose the sound with its black key before you hold the step, or turn **PRESETS** while you hold it.

### Copy and change a pattern

With no step held, the knobs change the whole pattern.

| Knob | What it sets |
| --- | --- |
| **KNOB 1** PATTERN | Which of the track's eight patterns plays. While you're playing, the change waits for the next bar. Below 1 is "-", and the track is silent in this scene |
| **KNOB 2** PAT LEN | The length, up to 256 steps. Hold **HOME** to change it one step per click, even above 64. This also works on MOD's Lanes page. |
| **KNOB 3** SCALE | How long a step lasts, in sixteenths. At 4, a step is a beat, and at 1/2 it's a 32nd |
| **KNOB 4** DIRECTION | Forward, reverse, ping-pong or random |

Here is a four-step pattern in each direction:

```steps
#          1 . . . 5 . . . 9 . . .
forward    1 2 3 4 1 2 3 4 1 2 3 4
reverse    4 3 2 1 4 3 2 1 4 3 2 1
ping-pong  1 2 3 4 3 2 1 2 3 4 3 2
random     3 1 4 4 2 1 3 2 4 1 1 3
```

Press **SEL** for what you can do to the pattern.

- COPY TO EMPTY is the quickest way to make a variation. It copies the pattern to the track's first empty one and switches to it.
- COPY PATTERN and PASTE take it to another pattern or track. A kit's steps only paste onto a kit.
- DOUBLE PATTERN repeats the pattern, so you can change the second half.
- ROTATE slides every step left or right, and SHIFT NOTES moves every note up or down. Turn **ALGORITHM** to choose how far, then press **SEL**.
- CLEAR removes the notes, the locks, or both. On a drum track, the row below it clears only the sound you've chosen.
- LOOP BAR plays only the bar you're looking at, over and over, while you edit it. The other tracks play on. **OCT−** and **OCT+** take the loop to another bar. Choose LOOP BAR again to hear the whole pattern: it comes back in step with the other tracks.
- Further down, you can copy, paste, clear, duplicate or delete the bar you're looking at.

To move the whole pattern an octave, hold **SEQ** and press **OCT−** or **OCT+**.

All the patterns in a project share room for 320 bars. If it runs out, the screen says NO ROOM.

### Chance and cycles

Hold a step and turn **KNOB 3** to decide how often it plays. First come the percentages, in steps of 5. Keep turning for the cycles, such as 1:2, which plays the first of every two times around.

Here is the same step with five different settings, over eight times around the pattern:

```steps
#      1 2 3 4 5 6 7 8
1:2    x . x . x . x .
2:2    . x . x . x . x
1:4    x . . . x . . .
3:4    . . x . . . x .
50 %   x x . x . . x .
```

A cycle counts times around the pattern, not bars. On a four-bar pattern, 1:4 plays once every 16 bars.

### Fills

Turn **KNOB 3** past the cycles for three settings that listen for a scene change. Use them to write a fill that plays only when it's needed.

| Setting | When the step plays |
| --- | --- |
| FILL | In the bar before the scene changes |
| LAST | The last time around the pattern before the scene changes |
| NOT FILL | In every bar except the one before the scene changes |

In this example the kick's steps are set to NOT FILL and the snare roll's steps to FILL. Each cell is a beat, and the scene changes after bar 4.

```steps
#      1 . . .  | 2 . . .  | 3 . . .  | 4 . . .
kick   x x x x  | x x x x  | x x x x  | . . . .
snare  . x . x  | . x . x  | . x . x  | xx xx xxx xxx
```

FILL and LAST also come in 75, 50 and 25 percent versions, so the fill isn't the same each time. A change is the song moving on to a different scene, or a scene you've cued on Arrange.

### Tricks

A trick is something a step does when it plays. Hold the step, press **ARP**, and choose one with **KNOB 1**. Set its value with **KNOB 2**. **KNOB 3** and **KNOB 4** give the step a second trick.

```steps
#        1 2 3 4 5 6 7 8
plain    x . . . . . . .
pulse 4  x x x x x . . .
hold 4   x - - - - . . .
ratchet  xxx . . . . . . .
```

| Trick | What the step does |
| --- | --- |
| pulse | Plays again on the next steps |
| hold | Keeps sounding over the next steps |
| ratchet | Plays several quick notes inside the step |
| velocity | Plays at a set velocity |
| ramp up, ramp down | Plays the next note of the scale each time around |
| random | Plays a different note of the scale each time around |
| glide | Slides into the note from the one before |
| bend | Bends the pitch up, down or around |
| tonality | Follows the conductor in its own way, or ignores it |
| jump | Moves the playhead to another step |
| cycle lock | Uses the step's locks only every few times around |
| cycle trick | Plays the step's other trick only every few times around |
| cycle step | Plays the step only every few times around |
| flam | Plays a soft hit just before the main one |

Pulse and hold cover the steps that follow, and the pattern carries on in time after them. On a drum track they only cover the same sound, so the hats keep going under a pulsed kick. The ramps, random, glide and tonality change notes, so they do nothing on a drum track.

Try jump set to "fwd or back" on one step to make a pattern wander. Or put ramp up on step 1, and a short loop turns into a melody:

```steps
#          1 . . . 5 . . . 9 . . .
T2 pass 1  C . . G . . G . . . G .
T2 pass 2  D . . G . . G . . . G .
T2 pass 3  E . . G . . G . . . G .
```

A trick can have its own chance. While you hold the step with its tricks open, turn **SELECT** to Chances. On a synth track, one more page lets the step play through an arp or another [player](#players) of its own.

### Locks

A lock gives a step its own value for a knob. Use one to open the filter on a single note, or to send one snare to the reverb.

Hold a step, press **EDIT**, **ENV**, **LFO** or **FX**, and turn a knob. The locked value shows in red. It lasts until the next step that plays.

```steps
#       1 . . . 5 . . . 9 . . . 13 . . .
T2      C . . C . . C . . . C . . A . .
cutoff  20 . . 20 . . 85 . . . 20 . . 60 . .
```

To clear a lock, open the step's lock page. Hold **SEL**, and the steps' keys flash. You can let them go and turn the knob with that hand. The steps stay chosen until you let go of **SEL**. If you start with no steps held, **SEL** and a knob clear that knob's locks in the whole pattern.

For a lock that selects an option, you can also turn one click left from its first option to `-`. For example, turning left from a step's Player set to Off clears that step's Player lock.

The step editor uses the Player, LFO Type and Osc 2 Wave locks on the selected step, with the track settings as defaults. Playback can carry a lock from an earlier step or change the active control through Shape or MOD. The editor continues to show the controls for the selected step’s written settings.

To record locks, hold **REC** and turn a knob while the pattern plays.

### Feel

Turn **SELECT** once on Steps for Feel.

- GROOVE sets how much of the project's groove this track gets. You choose the groove on [Arrange](#tempo-and-groove).
- GATE sets how long notes are when you haven't given them a length. It starts at half a step.
- ROTATE slides the pattern around. On a drum track it slides only the sound you've chosen.
- RAMP turns the steps' locks into smooth movement from one to the next.

### Euclid

Euclid spreads a number of hits as evenly as it can over a number of steps. It's a quick way to find rhythms. Turn **SELECT** twice on Steps to open it, set **KNOB 1** (PULSES) to how many hits you want and **KNOB 2** (LENGTH) to how many steps they're spread over.

Here the hat plays 5 pulses over 8 steps against a plain kick. Euclid's hits are drawn as outlines, here and on the FM-1.

```steps
#      1... 5... 9... 13..
kick   x... x... x... x...
hat    o.o. oo.o o.o. oo.o
```

<img src="img/screen-euclid.png" width="240" alt="The Euclid page with the hat chosen: 5 of 8, with pulses on steps 1, 3, 5, 6 and 8" title="Euclid">

Set LENGTH to 7, and the hat no longer fits the bar. It starts in a different place each time, and lines up with the kick again after seven bars.

```steps
#      1... 5... 9... 13.. | 1... 5... 9... 13..
kick   x... x... x... x... | x... x... x... x...
hat    o.oo .ooo .oo. ooo. | oo.o oo.o o.oo o.oo
```

**KNOB 3** (OFFSET) starts the rhythm later, and **KNOB 4** (VELOCITY) sets how hard it plays. At "pattern", LENGTH follows the pattern. Turn PULSES to 0 to switch Euclid off.

Every drum sound has its own Euclid, so you can give the hat 5 over 8 and the shaker 7 over 16. Press a black key to choose the sound. On a synth track, Euclid plays the last note you played on this page.

Your own steps keep playing alongside, and they win where both land on the same step. Euclid never changes what you wrote.

### Give a drum its own length

On a drum track, hold a sound's black key and turn **KNOB 2**. Here the kick goes around in 16 steps and the hat in 12, so the two drift apart and meet again every three bars.

```steps
#      1... 5... 9... 13.. | 1... 5... 9... 13..
kick   x... x... x... x... | x... x... x... x...
hat    x... .x.. x... x... | .x.. x... x... .x..
```

Turn it all the way up to PAT to follow the pattern's length again. A sound can't be longer than its pattern.

## Recording

### Live

Hold **REC** and press **PLAY**, or tap **REC** and then press **PLAY**. The pattern starts from step 1, and what you play is written onto its steps. Press **PLAY** to stop.

If the pattern is already playing, tap **REC** to start recording and tap it again to stop. To record only for a moment, hold **REC** while you play.

While you record, the knobs you turn on a sound page are recorded too, as locks on the steps.

### Step by step

With the song stopped, tap **REC** on Steps. A red cursor shows where the next note goes. Play a note or chord to write it. On a melodic track, keep it held and tap **OCT+** to tie it through the next step without writing another attack. Tap again for each extra step. Release the last key to move to the next entry.

With no key held, press **OCT+** to skip a step or **OCT−** to go back. Hold **REC** while you press them to clear a step as well. Tap **REC** to finish. If you press **PLAY** while the cursor is showing, live recording starts, so tap **REC** first when you only want to listen.

### The record settings

Hold **REC** with the song stopped, and the knobs change how recording works. Don't do this while it plays, because holding **REC** then records.

| Knob | What it sets |
| --- | --- |
| CLICK | The metronome: off, count only, only while recording, or on. Count only clicks through the count-in and stops when recording starts. If COUNT is off, choosing it sets COUNT to 1 bar |
| COUNT | One or two bars to count you in, or "first note", which waits for you to play |
| QUANT | How far your notes are pulled onto the steps |
| MODE | Auto, overdub, replace or extend |

On auto, an empty pattern grows by a bar at a time as you play, and a pattern with notes keeps its length. Overdub always keeps the length and adds notes. Replace clears the steps you record over, and extend always lets the pattern grow.

## Sounds

### Choose a sound

Press **EDIT** to see a track's sound, and turn **PRESETS** to go through the presets. The message tells you what each one is for, such as "BASS 3/11".

What makes the sound is called an engine, and every track can use any of them. To change it, hold **EDIT** and turn **ALGORITHM**. You can also press **SEL** and use the ENGINE row.

LOOM-8 has nine synth engines (knit, rayon, jacquard, bellows, tartan, cane, lace, voile and acid), three that play samples (sample, slice and tulle), a drum kit, and midi for playing other instruments. 176 presets come with it.

The **SEL** list on the sound pages has the rest:

- PRESET steps through the presets of every engine, so it can change the engine too.
- SAVE AS PRESET keeps your sound in one of 64 places, U1 to U64. The first 16 have a shortcut: hold **SAVE** and press a white key. Your presets come after the factory ones when you turn **PRESETS**.
- COPY SOUND and PASTE SOUND put the same sound on another track.
- RANDOMIZE SOUND changes the main knobs, the filter and the amp envelope at random.
- RESET SOUND goes back to the engine's plain sound.
- FOLLOWS COND sets [how the track follows the chords](#how-a-track-follows).

<img src="img/screen-engine-knit.png" width="240" alt="Knit's page: the wave, drawn, and the knobs wave, detune, voices and width" title="Knit"> <img src="img/screen-engine-rayon.png" width="240" alt="Rayon's page: one operator circling another, and the knobs bright, ratio, edge and tine" title="Rayon"> <img src="img/screen-engine-lace.png" width="240" alt="Lace's page: the thing that rings and what strikes it, and the knobs material, bright, damp and position" title="Lace">

The picture on each engine's page moves with the knobs, and with the sound while it plays.

### How notes play

After the engine's own pages, every synth has two more under **EDIT**.

Notes sets how the keys behave. In poly, notes overlap. In mono there's one at a time. Legato lets a joined note continue without a new attack, and retrig starts every note from zero. The other knobs are glide (portamento), the pitch bend range and the octave.

Output has the track's volume and a low cut, which thins out a pad or a stab so it leaves room for the bass. GROUP puts the track with the drums or the melodic tracks. That decides which [throws](#throws) and which [master filter](#the-master) it goes through.

LOOM-8 plays up to 16 synth notes at once. Simple sounds can play eight on one track, and heavy ones fewer. When you go past the limit, the quietest or oldest note gives way.

### Envelopes and the filter

Press **ENV** and turn **SELECT** to go through the pages.

| Page | What it does |
| --- | --- |
| Amp Env | Attack, decay, sustain and release of the volume |
| Filter | Cutoff, resonance, how far the envelope moves the cutoff, and key tracking. Turn **PRESETS** to choose the type |
| Filter Env | The filter's own attack, decay, sustain and release |
| Mod Env 1, Mod Env 2 | Two more envelopes, each for any knob you like |

The filter types are lp24, ladder, lp12, hp12, bp12 and off.

To use a mod envelope, press **SEL**, choose MOD ENV 1 under "knobs", and set TARGET to the knob you want it to move. Then turn AMOUNT to the right to push that knob up on each note, or to the left to pull it down. Use one to sweep a wavetable on every note, or to start a pluck with a blip in pitch. SUSTAIN and LOOP are in the same list.

### The LFO

Press **LFO** and turn **KNOB 1** to choose a type. Its last knobs are on the second page.

| Type | What it's for |
| --- | --- |
| wave | A steady wave on any knob. Its shapes are square, sine, ramp, saw and random |
| wobble | Vibrato and tremolo |
| drift | Slow, random movement |
| pump | Ducks the track each time another one plays |

Turn the rate to the left for speeds in time with the song, and to the right for a speed in Hz. Choose what moves with TARGET. It turns through every knob the LFO can reach: pitch, volume and pan, then the engine, the filter, the envelope and the two inserts. To see them all in a list, press **SEL**, go to TARGET and press **SEL** again.

Turn START on the second page to choose whether the LFO starts again on each note or runs free.

To set the LFO on a single step, hold the step and press **LFO**. If you change its type, any unlocked controls
that keep the same meaning inherit the track's values. The other controls use the selected LFO type's defaults.

To duck a bass under the kick, set the type to pump and SOURCE to kicks. It then listens only to the kick drum. If you choose a whole track as the source, every sound on it counts.

When an LFO or an envelope moves a knob, a small tick on that knob's bar shows where it is now.

## The synth engines

### Knit

Knit is the everyday synth, good for basses, brass, strings, stabs and pads. It stacks up to seven copies of one wave, with a second oscillator beside them.

| Page | Knobs |
| --- | --- |
| Engine | WAVE goes from a saw through a square to a thin pulse. DETUNE spreads the copies in pitch, VOICES sets how many there are, and WIDTH spreads them left and right |
| Osc 2 | INTERVAL and FINE tune the second oscillator. WAVE and SHAPE set its sound. At "same", it copies the first one |
| Mod | SYNC, SWEEP and CROSS let the two oscillators affect each other, for sync leads and metallic tones. SUB chooses the sub's wave |
| Levels | The volume of osc 2, the sub and some noise. ANALOG adds drift and a little dirt |

Osc 2 and the sub are silent until you turn them up on Levels. For a classic two-oscillator sound, turn up osc 2, leave its interval at 0 and add a little detune.

If a step locks Osc 2 to a different wave, Shape starts at that wave's default. Lock Shape on the same step to override it.

### Rayon

Rayon is an FM synth for electric pianos, bells, mallets and hard basses.

| Page | Knobs |
| --- | --- |
| Engine | BRIGHT sets how much FM you hear, and RATIO sets its character, from soft to bell-like. EDGE makes it harsher. TINE adds the click at the start of a struck note |
| Sub | FM DECAY sets how fast the brightness falls, FM HOLD how much stays, and KEYSCALE makes high notes softer |
| Ops | OPS adds a second pair of operators. On "stack" they make the sound denser, for growls and metal. On "layer" they play beside the first pair. The other knobs set their ratio, depth and feedback |

### Jacquard

Jacquard plays wavetables. TABLE chooses one of nine, SCAN moves through it, BEND reshapes the wave, and RIPPLE wobbles it, slowly or very fast. Put an LFO or a mod envelope on SCAN to keep the sound moving.

You can add wavetables of your own from Serum, Vital or a single-cycle WAV. On [the samples page](https://charlesvestal.github.io/fm1-loom/samples/), press Add wavetables, then Send. They follow the nine as U1 to U16.

### Bellows

Bellows is an organ. STOPS chooses one of eight registrations, PEDAL adds the low pipes, ROTOR sets how much the speaker swirls, and RATE sets how fast it turns.

### Tartan

Tartan plays a four-note chord from every key, so one finger gives you stabs and pads. It's the engine from Chordism.

| Page | Knobs |
| --- | --- |
| Engine | CHORD chooses the chord. SPREAD moves the notes apart or together, ROTATE swaps which voice plays which note, and DETUNE loosens the tuning |
| Voices | WAVES sets the waves of the four voices, and SHAPE changes them. WIDTH spreads them left and right, and FM adds bells and metal |
| Morph | MORPH and AMOUNT set how loud each voice is. PAN places them, and SWAY keeps them moving |

The last two chords in the list follow the conductor. With "in key", each key plays the chord that belongs there in the scale. With "cond", every key plays the conductor's chord of the moment, starting from the note you press.

A tartan track plays two chords at a time.

### Cane

Cane models instruments from their parts. MODEL chooses pluck, bow, reed, flute, bell or drum. DAMP makes any of them darker. The other two knobs depend on the model.

| Model | TIMBRE | COLOR |
| --- | --- | --- |
| pluck | How long the string rings | How full the pluck is |
| bow | How hard the bow presses | Where it crosses the string |
| reed | How steady the breath is | The tone of the body |
| flute | From breathy to clean | How hard it's blown |
| bell | How long it rings | How far apart the overtones are |
| drum | How long it rings | From tone to rattle |

Cane can play five notes at once.

### Lace

Lace is a resonator. Something strikes, blows or bows an object, and the object rings. Use it for mallets, bells, singing bowls, plucked strings, glass and gongs.

| Page | Knobs |
| --- | --- |
| Engine | MATERIAL is what rings: bar, marimba, church, glass, plate, string, wood, gong or bowl. BRIGHT sets its overtones, DAMP how fast it dies away, and POSITION where it's struck |
| Exciter | EXCITER chooses a mallet, noise or a bow, and HARDNESS how hard it is. STRETCH makes the overtones more glassy or metallic, and SPREAD widens them |

Lace rings during the release, so give its amp envelope a long one. It can play five notes at once.

### Voile

Voile sings. MODEL chooses the kind of voice, BREATH adds air, and the other two knobs depend on the model.

| Model | TIMBRE | COLOR |
| --- | --- | --- |
| vosim | The first formant | The second formant |
| vowel | The vowel | Moves the formants |
| choir | The vowel, from a to u | The singer, from bass to soprano |
| whisper | How sharp the peaks are | How far apart they are |

### Acid

Acid is a TB-303. It has its own filter and envelope, so its pages carry the 303's knobs. CUTOFF, RESO and ENV MOD are under **ENV**. On the Sub page, DRIVE and TYPE distort it. It plays one note at a time, and two acid tracks can play at once.

The movement comes from the steps. A step with a velocity of 112 or more plays with an accent. A note that's long enough to reach the next one slides into it.

```steps
#       1 . . . 5 . . . 9 . . . 13 . . .
T2      C . C . Eb - C . C . Bb . C - G .
accent  . . x . . . . . x . . . . . x .
slide   . . . . . . x . . . . . . . x .
```

To make a note slide, hold its step and turn **KNOB 2** until it reaches the next note. The glide trick on the next step does the same.

### MIDI tracks

Choose the midi engine to play another instrument with a track. It makes no sound on the FM-1. Its notes go out over USB and Bluetooth on the track's channel, which you set with MIDI CHANNEL on the **SEL** list.

Its eight knobs, on two pages, each send a MIDI CC. They start as cutoff, resonance, attack, release, mod wheel, decay, reverb and chorus. You can change each CC number on the **SEL** list, and you can lock and record the knobs like any others.

The LFO works too. Wave and drift move a CC or the pitch bend, which you choose with TARGET. Wobble sends vibrato, and pump turns the volume down. Set BEND on the Notes page to the same range as the other instrument.

A MIDI track has no envelope, filter or effects. To mute it, use Arrange, because the mixer only mutes sound.

## Drums

A kit has eleven sounds, and you play them with the black keys. A new project has one on T1, and you can use up to three kits in a project.

```keys
black   kick | snare | hat | open | clap | ltom | htom | conga | shaker | string | fm
```

The sounds are in the same places in every factory kit, so a pattern still makes sense when you change the kit.

### Shape a sound

Press **EDIT**, then press the sound's black key. The knobs change that sound. The white keys are its steps, so you can shape a sound and write its part on the same page. To play the kit with the white keys instead, hold **EDIT**. To pick a sound without playing it, hold **SEQ** and press its black key.

| Button | Page | What it's for |
| --- | --- | --- |
| **EDIT** | Engine | The sound's own knobs, such as pitch, length and punch. Some sounds have a second page |
| | Sound | MODEL, a little RANDOM on every hit, pan and volume |
| | Sends | How much goes to FX 1 and FX 2 |
| **ENV** | Amp Env | Attack, hold, decay and delay. Delay plays the sound late, for a lazy snare |
| | Filter | The sound's own filter. Turn **PRESETS** to switch it on |
| | Filter Env | Sweeps that filter on every hit |
| | Kit Filter | Low cut, compression, drive and high cut for the whole kit |

On **EDIT**'s **SEL** list, PLAY MODE decides what happens when you let go or play another sound. Give two sounds the same choke group and each one cuts the other off, as the two hats do. COPY SOUND and PASTE SOUND copy one drum to another key.

### Change a kit

Press **EDIT** and turn **PRESETS** to go through the kits, the factory ones first and then your own. The message tells you which one it is, such as "KIT 2/11 Nylon".

You can also press **SEL** and turn **ALGORITHM** on the KIT row. If a pattern is playing, you hear each kit as you go. Press **SEL** to keep one, or **HOME** to go back to yours.

| Kit | What it's like |
| --- | --- |
| Loom | The one a project starts with |
| Nylon | Electronic, made with the x models |
| Elastane | Rubbery and bouncing |
| Wire | Hard, short and metallic |
| Burlap | Rough and quick |
| Sequin | Shiny, with a long boom |
| Frayed | Crushed and folded |
| Denim | 909 samples with a driven kick and rubbery toms |
| Linen | Short and dry |
| Velvet | Deep and round |
| Twill | The 909 |

SAVE KIT keeps your own kit in one of eight places, K1 to K8, and any project can load it. RANDOMIZE KIT gives all eleven drums new knob settings, and each drum keeps its model.

### Drum models

Every key can use any of these 30 models. Choose one with MODEL on the Sound page. The knobs after the dot are on a second page.

| Model | Knobs |
| --- | --- |
| kick | pitch, length, punch, tone |
| snare | pitch, length, wires, punch |
| hat | pitch, length, metal, focus |
| clap | tone, length, spread, tail |
| shaker | color, length, swell, return |
| tamb (tambourine) | tone, length, jingle, hiss |
| string | pitch, length, bright, pluck |
| conga | pitch, length, slide, drive |
| tom | pitch, length, sweep, rate |
| fm | pitch, length, mod, feedback |
| sample | sample, pitch, start, reverse |
| x kick | pitch, length, tone, sweep · click, harmonics, drive |
| x snare | pitch, length, tone, snap · wire, body, drive |
| x hat | pitch, length, tone, reso · noise, metal, drive |
| x clap | tone, length, drive |
| x tom | pitch, length, tone, sweep · noise, fm, drive |
| x rim | pitch, length, tone, sweep · noise, drive |
| x fm | pitch, length, ratio, mod decay · click, index, drive |
| x noise | tone, length, drive |
| clang | pitch, length, color, metal · model, sweep, feedback, fold |
| sophie | pitch, length, color, metal · model, feedback, sweep, crush |
| 909 kick | pitch, decay, attack, sweep · depth, drive, shape |
| 909 snare | pitch, decay, snappy, tone · drive, shape |
| 909 tom | pitch, decay, attack, size · drive, shape |
| 909 rim | pitch, drive, shape |
| 909 clap | tone, tail, drive, shape |
| 909 hat, 909 open | pitch, decay, drive, shape |
| 909 ride, 909 crash | pitch, decay, drive, shape |

The x models are electronic drums from MACHINEDRUM, a drum machine that runs in the browser. Sophie and clang are metallic FM drums, and clang is the rougher of the two. The 909 models copy the circuits of the TR-909. If a 909 hat or cymbal shows NO SAMPLES, its sounds aren't on your FM-1 yet. Install LOOM-8 again from [its install page](https://charlesvestal.github.io/fm1-loom/install/) to add them.

## Samples

LOOM-8 comes with 13 sounds, including a piano, strings, a flute and a vinyl loop, and has room for 32 of yours. On LOOM-8 SD, samples come from a card instead. For that version, see [LOOM-8 SD](#loom-8-sd).

### Load your own

1. Connect the FM-1 to your computer by USB, with LOOM-8 running.
2. Open [the samples page](https://charlesvestal.github.io/fm1-loom/samples/) in Chrome or Edge and press Connect.
3. Drop your files on the page. It takes WAV, AIFF, MP3, FLAC, M4A and OGG.
4. Set each sample's root note, so it plays in tune. If it's a loop, set how many bars it has, and it will follow the tempo.
5. Press Send.

Your samples are named user 1, user 2 and so on. Turn the sample knob to find them on a drum key with the sample model, or on a track with the sample, slice or tulle engine.

To build a kit from your own sounds, use Make a kit on the same page. Give each key a sound, name the kit, and save it to K1 to K8.

### How much fits

Space depends on the sample's quality. This is the total for all your samples, in seconds.

| Quality | Keeps sound up to | With LOOM-8's sounds | Without them |
| --- | --- | --- | --- |
| 32 kHz | 16 kHz | 5.3 | 11.9 |
| 22 kHz | 11 kHz | 7.8 | 17.3 |
| 16 kHz | 8 kHz | 10.7 | 23.9 |
| 11 kHz | 5.5 kHz | 15.5 | 34.6 |

On auto, the page picks the best quality at which everything fits. To make room, press Leave out LOOM-8's sounds. The kits and presets that use them are then silent until you add them again.

### The breaks

LOOM-8 has four breaks for the slice engine: classic, heat, choke and ecstasy. The installer puts them on the FM-1 when it holds no samples of yours. If yours were there first, press Add the breaks on the samples page, then Send. The breaks and LOOM-8's own sounds nearly fill the space between them, so to add your own, press Leave out the breaks or Leave out LOOM-8's sounds.

### The sample engine

The sample engine plays a sample at the pitch of the key. START and LENGTH choose the part you hear. MODE plays it once, in a loop, in reverse, or back and forth.

When it loops, turn **SELECT** for the Loop page, where you set where the loop starts and how long it is. The joins are smoothed, so it won't click.

### The slice engine

The slice engine cuts a loop into pieces and puts one on each key, so you can play a break in a new order. This is where the slices are when a factory break is cut into eight:

```keys
white   1 | 3 | 5 | 7 | 8
black   2 | 4 | 6
```

Write them on every other step, and the break plays as it was recorded. Then move, repeat and leave out slices to make it yours.

```steps
#            1 . . . 5 . . . 9 . . . 13 . . .
T3 original  1 . 2 . 3 . 4 . 5 . 6 . 7 . 8 .
T3 cut up    1 . 2 . 3 . 4 3 1 . 1 . 3 . 4 4
```

Classic, heat and ecstasy are one bar long. Choke is two bars, so its eight slices go on every fourth step instead.

SLICES sets how many pieces you get: 4, 8, 16, 32 or custom. PITCH tunes the break, and LENGTH shortens each slice. A slice plays to its end even if you let go early. To stop it with the key, set PLAY MODE to gated on the **SEL** list.

When you choose this engine, the track stops following the conductor, because a new chord would move every slice.

#### Cut it yourself

Turn SLICES to custom, then turn **SELECT** once for the Slices page.

<img src="img/screen-slices.png" width="240" alt="The Slices page: the waveform of a break with slice 5 of 7 highlighted, and knobs for the slice, its start, fine and zoom" title="Slices">

- Press a key to hear its slice and choose it.
- Turn **KNOB 2** to move where it starts, and **KNOB 3** to move it in tiny steps. **KNOB 4** zooms in.
- Hold the slice's key and press **OCT+** to split it in two, or **OCT−** to join it to the one before.

Add or remove slices before you write the pattern, because the ones after it get new numbers. Your cuts belong to the track and are saved with the project.

You can also set the cuts on the samples page. Press Edit slices on a sample, and every track that uses it starts from those.

### Tulle

Tulle plays a sample as a cloud of short grains. Use it for pads, drones and frozen moments. It works best with a long sound that changes, such as a voice or a field recording.

| Page | Knobs |
| --- | --- |
| Engine | POSITION chooses where in the sample the grains come from, SPRAY scatters them, and SCAN moves slowly through the sample. At 0, the sound is frozen |
| Sub | SIZE and DENSITY set how long the grains are and how many there are. PITCH detunes them, and WIDTH spreads them left and right |
| Grain | SHAPE goes from a soft swell to a pluck. REVERSE plays some of them backwards |

Tulle can play five notes at once.

### From the command line

The firmware's source has a tool that does the same as the page. `load` replaces all your samples with the files you give it, so save the ones you have first.

```sh
pip install mido python-rtmidi numpy
python3 tools/loom_samples.py backup my.bin
python3 tools/loom_samples.py load bank:my.bin kick.wav "vox=ah_A3.wav" "amen=amen.wav@1"
python3 tools/loom_samples.py info
```

Put a name and `=` in front of a file to name it, `:57` after it to set the root note, `@1` for a one-bar loop, and `%32k` for the quality.

## Effects

Every effect in LOOM-8 comes from one list, and you can use it in four places.

```flow
A track     engine > filter > Insert 1 > Insert 2 > the mix
Its sends   FX 1 and FX 2 > the mix
The mix     Master EQ > Master FX > compressor > pump > Master Filter > limiter
```

| Place | How to get there | What it's for |
| --- | --- | --- |
| Insert 1 and Insert 2 | Press **FX**, then turn **SELECT** once for the second | One track's own effects |
| Sends | Press **FX** and turn **SELECT** twice | How much of the track goes to FX 1 and FX 2 |
| FX 1 and FX 2 | Press **GLO** until you see Mix, then turn **SELECT** once or twice | Two effects that all the tracks share |
| Master FX | Press **GLO** until you see Mix, then turn **SELECT** four times | One effect on everything |

Turn **PRESETS** to choose an effect. **KNOB 1** to **KNOB 3** shape it, and **KNOB 4** sets how much you hear. On a track, the mix starts at 100 %, so turn it down on a delay or a reverb, or use the sends. A new project has a delay on FX 1 and a reverb on FX 2.

Some effects have more settings than knobs. Press **SEL** and look under "more knobs". On FX 1 and FX 2, the list also has a low cut and a high cut, and FX 1 can feed FX 2, so the echoes get reverb.

### The list of effects

| Effect | What it does | Knobs | More in **SEL** |
| --- | --- | --- | --- |
| drive | Warm saturation | amount, tone | |
| rat | A distortion pedal | distort, filter, level | |
| fold | Folds the wave over itself | amount, bias | |
| crush | Lowers the bits and the sample rate | amount, bits/rate | |
| ring | Ring modulation that follows the note | depth, ratio | |
| tilt | Darker one way, brighter the other | pivot, tilt | |
| tape | Saturation and a slow wobble | amount, tone | |
| sampler | The grain of an old sampler | amount, tone | |
| lofi | Worn and rough | rate, bits, smooth | width |
| tremolo | Moves the volume, or pans it | rate, depth, pan | |
| gate | Chops a held sound into a rhythm | pattern, rate, length | vary, smooth, swing |
| phaser | Sweeping notches | frequency, depth, rate | feedback, style, sync |
| univibe | A slow, uneven swirl | rate, depth, vibrato | |
| chorus | Thickens the sound | rate, depth, feedback | width |
| juno | The Juno's chorus, I, II or both | mode, tone | |
| autowah | A filter that follows your playing | sense, reso, decay | |
| delay | Echoes in time with the song | time, repeats, tone | fine, width, wobble, smear |
| rumble | Techno bass made from the kick's reverb | decay, tone | |
| reverb | Thirteen kinds of space | size, decay, tone | type, damp |

### Gate

Put the gate on a pad, hold a chord, and you have a rhythm. **KNOB 1** chooses one of 24 patterns. These are a few of them:

```steps
#        1... 5... 9... 13..
chord    x.xx .x.x x.xx .xx.
3-3-2    x..x ..x. x..x ..x.
gallop   x.xx x.xx x.xx x.xx
build    x... x.x. xxx. xxxx
skip     x.x. x... x.x. x...
```

Turn the mix down to let some of the sound through between the hits. SMOOTH in the **SEL** list softens the edges.

### Delay

TIME goes from 1/32 to 1/4D, with triplets and dotted values. At the top, REPEATS says "hold", and the echoes never fade. For a long, blurry tail, turn REPEATS up and add a little WOBBLE and SMEAR.

### Reverb

Set TYPE in the **SEL** list. Lush S is small, smooth and light on memory. Lush is the big version, shimmer adds an octave above, and plate is bright and dense. The nine PSX types are the reverbs of the first PlayStation, with its soft, grainy sound.

### Rumble

Rumble listens to the kick and turns its reverb into a bass line that breathes between the hits. Put it on a kit, and it hears only the kicks. Or write a kick on its own track and use rumble there.

### When memory runs out

Delays, reverbs, choruses, lofi and rumble share one pool of memory. When there isn't enough left for an effect, it shows "no memory" in the list, and **PRESETS** skips it. Turn off an effect you don't need, choose a smaller reverb or a shorter delay, and it comes back.

## Players

A player changes what a track does with the notes you hold or write. Press **ARP** and turn **KNOB 1** to choose arp, strum, hold, random, echo or harmony. The other pages are further along **SELECT**. Weave is always the second page, so turn past it.

A kit's drums have [players of their own](#a-drums-player). Players work on a synth track's steps as well as its keys. Give a step a chord and a long length, and the arp plays it.

A step with a Player lock uses the track's settings when it has the same Player as the track. If it selects a
different Player, its unset controls use that Player's defaults. For example, an ARP locked onto a step on a track
with Player Off starts at 1/16 with a 50% gate. Turn the individual knobs to lock the settings you want to override.

On Players the keyboard shows the notes the track is holding, after the conductor and the player. A step or a chord change lights those pitches even with your hands off the keys, on the screen and on the FM-1's keys. Held keys stay marked. A remembered Strum shape stays as dots; the bright keys are what is sounding now. The line above the keyboard names that sounding set, and a leftover count when not every pitch fits. **OCT−** and **OCT+** move the window; a note outside it shows as an arrow at the right of that line. A MIDI track shows the notes it sent. With lookahead on, that MIDI line can move a block before the USB note leaves.

### Arp

This is what each pattern does with C, E and G:

```steps
#        1 2 3 4 5 6 7 8 9 10 11 12
up       C E G C E G C E G C E G
down     G E C G E C G E C G E C
bounce   C E G E C E G E C E G E
bounce+  C E G G E C C E G G E C
converge C G E C G E C G E C G E
diverge  E G C E G C E G C E G C
```

Converge works from the outside in and diverge from the middle out, which shows best with four or more notes. There are two more. "played" keeps the order you pressed the keys, and "random" has none. RATE sets the speed, and RANGE repeats the notes over up to four octaves.

On the third page, GATE sets how short the notes are, and STYLE changes the order within the pattern:

```steps
#         1 2 3 4 5 6 7 8 9 10 11 12
off       C E G C E G C E G C E G
pedal     C E C G C E C G C E C G
double    C C E E G G C C E E G G
thirds    C G E C G E C G E C G E
hi pedal  G C G E G C G E G C G E
```

On the fourth page, hold keeps the arp going when you let go. Set KEYS to "chords" there, and one key arpeggiates a whole chord.

**KNOB 3** (HITS) on the same page gives the arp a rhythm. It spreads that many notes as evenly as it can over the number of steps on **KNOB 4** (STEPS), as [Euclid](#euclid) does. A rest doesn't skip a note of the chord: the order waits, and goes on at the next hit. Here are C, E and G going up, with STEPS at 8:

```steps
#          1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16
hits off   C E G C E G C E G C  E  G  C  E  G  C
3 hits     C . . E . . G . C .  .  E  .  .  G  .
5 hits     C . E . G C . E G .  C  .  E  G  .  C
```

The rhythm starts with the first key you hold, or with the step that plays the chord. Turn HITS down to "off", and the arp plays every step.

### Strum

Strum plays a chord from one key. In C major, the white keys give you the chords of the key:

```notes
         C         | D         | E         | F         | G         | A         | B
1 key    C4 E4 G4  | D4 F4 A4  | E4 G4 B4  | F3 A3 C4  | G3 B3 D4  | A3 C4 E4  | B3 D4 F4
```

ROLL spreads the notes out, and PATTERN sets which way they go. To choose the chord, turn **KNOB 4**. The first shapes (triad, 7th, 9th, sus2 and sus4) stay in the key. The rest, such as maj, m7 and dim, are the same on every key. At "held", it uses the last chord you held on the keys, up to eight notes. The knob names that remembered shape when it can, the same name as the heading: Cdim7 reads "dim7", not a note count. The heading still lists the pitches that sounded. A single-voice sound may play fewer of them. At "cond", the last one, every key plays the conductor's chord of the moment, starting from the key you press. A step with one note plays the chord too.

### Hold

Hold keeps your notes sounding until you play new ones.

### Random

Random makes up a phrase and repeats it. The steps you've written say when it can play. With no steps, it can play on all of them.

- DENSITY is the chance that a step sounds.
- NEW NOTE and NEW BEAT are the chances that the notes or the rhythm change when the phrase comes around. At 0 %, it repeats exactly.
- LENGTH is how many steps the phrase has. It doesn't have to match the pattern.
- LATE, VEL and GATE loosen the timing, the velocity and the note length.
- OCT DOWN and OCT UP set how far it can wander.

To choose its notes, go to Steps, hold a step and press **SEQ**. The keys then switch notes on and off for this pattern. If you choose none, it uses all twelve.

### Echo

Echo repeats each note, quieter each time. It repeats the note itself, so the repeats go through the filter and the effects like any other note, and a MIDI track sends them too.

- TIMES is how many repeats, from 1 to 16.
- EVERY is the time between them, from a 1/32 to a 1/2.
- FADE is how much quieter each one is. At 0 %, they are all as loud as the note.
- PITCH moves each repeat up or down from the one before, by up to 24 semitones.
- SPEED brings the repeats closer together, or spreads them out.
- GATE is how long each repeat is, as a part of the time between them.
- CHANCE is how likely each one is to play.

TIMES, EVERY and FADE are on the first page, and the rest on the third:

```steps
#          1  2 3  4 5  6 7  8
C, 1/8     C4 . C4 . C4 . C4 .
pitch +3   C4 . D#4 . F#4 . A4 .
```

### Harmony

Harmony adds up to three notes to each one you play or write. NOTE 1, NOTE 2 and NOTE 3 each choose how far from yours: a 3rd up to a 10th above, a 3rd to an octave below, or off. The notes are in the conductor's key and scale. LEVEL, on the third page, sets how loud they are.

```notes
             C         | D         | E
3rd, 5th     C4 E4 G4  | D4 F4 A4  | E4 G4 B4
```

A mono sound plays one note at a time, so it keeps your melody and adds nothing. Set MODE on the Notes page to poly to hear the harmony.

### A player for one step

Hold a step and turn to the Players page, and **KNOB 1** gives that step a player of its own. One note in a line can echo while the rest play dry, or one can have a harmony. The step's other knobs there are its own too.

### A drum's player

On a kit, each drum has a player of its own. Press **ARP**, choose the drum with a black key, and turn **KNOB 1**. It adds hits on the steps the drum leaves empty, in every pattern of the track, and never writes them into the steps.

Ghost plays quiet hits between the drum's own. They fall in the same places every time, and a drum with no hits gets none.

- AMOUNT is how many of the free places get one. Above 0 %, there is always at least one.
- LEVEL is how loud they are, as a part of the drum's own hits.
- WHERE is all of the gaps, only the step before or after a hit, or only the offbeats.

Fill plays extra hits before a bar line, louder toward it. It works on a drum with no hits too, so a tom can play only the fills.

- EVERY is how often: every 1, 2, 4, 8 or 16 bars, or before the scene changes.
- LENGTH is how long it is, from one beat to a bar.
- DENSITY is how many of its sixteenths get a hit.

## The conductor

The conductor holds the song's key and the chord of the moment, and the other tracks move to fit. You can write one bass line and one chord, and hear them follow a whole progression.

Turn **ALGORITHM** past T8 to COND and press **EDIT**. Set the key with **KNOB 1** and the scale with **KNOB 2**. Play a chord on the keys, and every track that follows moves to it. The headline names that chord, with the key beside it, unless it is the key's own triad: C minor in C major reads "Cm" and "in C major". The key's own triad shows as the key and scale alone.

### Write a progression

Press **SEQ**. Write chords here as you would on any track: hold **SEQ**, play the chord, let go, and press a step. Each step lasts a beat, so a chord on steps 1, 5, 9 and 13 gives you a chord a bar.

```steps
#     1 . . . 5 . . . 9 . . . 13 . . .
COND  C . . . Am . . . F . . . G . . .
```

You can record the chords too. Turn **KNOB 3** (SCALE) to 16, and each step lasts a whole bar, which is good for slow changes.

### How a track follows

Each track follows in its own way. Set it with FOLLOWS COND on the track's **SEL** list under **EDIT**. This is one bar of C, E and G under the progression above:

```notes
            C         | Am         | F          | G
no          C4 E4 G4  | C4 E4 G4   | C4 E4 G4   | C4 E4 G4
diatonic    C4 E4 G4  | A3 C4 E4   | F3 A3 C4   | G3 B3 D4
transpose   C4 E4 G4  | A3 C#4 E4  | F3 A3 C4   | G3 B3 D4
harmony     C4 E4 G4  | C4 E4 A4   | C4 F4      | B3 D4 G4
degree      C4 E4 G4  | A3 E4 C5   | C4 F4 A4   | G3 D4 B4
```

| Mode | How the notes move | Good for |
| --- | --- | --- |
| no | They don't | Drones, sound effects |
| diatonic | Together, by steps of the scale, so they stay in key | Bass lines and chords. New tracks start here |
| transpose | Together, by the same distance, even out of the key. Here the A minor turns major | Riffs that must keep their exact shape |
| harmony | Each to the nearest note of the chord, so they move as little as possible | Pads and held chords |
| degree | The first note of the scale plays the chord's first note, the second its second, and so on around the chord, in the nearest octave | Melodies and arps that should always land on the chord |

In harmony, two notes can land on the same one, as the E and G do on F. Drum tracks never follow.

Two settings help with the details. SNAP, on **KNOB 4** of the conductor's page, moves notes outside the scale into it before diatonic moves them. On a single step, the [tonality trick](#tricks) can ignore the conductor, or follow it in another way.

To stop a track following, or start it again, turn **SELECT** to Routing on the conductor and press its black key. A track you switch back on starts with diatonic.

The key and scale belong to the scene, so a new scene can change key.

### Let a track lead

The chords can also come from a track. On COND, press **EDIT**, turn **SELECT** to Follow, and press the track's black key. Whatever that track plays sets the chord for the others. A bass line works too, because a single note sets the chord built on it.

The leading track plays what you wrote. While it leads, the conductor's own steps wait. Press its key again to stop.

### Play chords on a tartan or strum track

[Tartan](#tartan) and the [strum](#strum) player build chords in the conductor's key, so one finger always plays a chord that fits. Set strum's **KNOB 4** to "cond" and it plays the conductor's own chords, sevenths and all.

## Weave

Weave plays a track's pattern crossed with another track's pattern. Nothing you wrote changes, and you can switch it on and off while the song plays.

Go to the track, press **ARP** and turn **SELECT** once. Press a black key to choose the other track, and a white key to choose which of its patterns. Then turn **KNOB 3** (KEEP) to choose the rule. Only the track you're on changes.

### The four rules

Here T2 is a bass line and T3 is an arpeggio. T2 weaves with T3. The color shows which track each step comes from, as on the FM-1, and the letter is the note you hear.

```steps
#       1 . . . 5 . . . 9 . . . 13 . . .
T2      C . . C . . G . C . . C . . Bb .
T3      . E . G . B . G . E . G . B . G
---
steps   C E* . G* . B* G G* C E* . G* . B* Bb G*
rhythm  E . . G . . B . G . . E . . G .
pitch   . C* . C* . G* . C* . C* . Bb* . C* . C*
```

| Rule | What T2 plays |
| --- | --- |
| bars | Its own bar, then the other track's bar, and so on |
| steps | Its own steps on the odd numbers, and the other track's on the even ones |
| rhythm | Its own rhythm, with the other track's notes |
| pitch | The other track's rhythm, with its own notes |

<img src="img/screen-weave.png" width="240" alt="The Weave page: T2's pattern, T3's pattern and the result, with each step in the color of the track it comes from" title="Weave, set to steps">

With bars, T2 plays its own bar as written and then T3's, over and over.

Drums work too. Here T1 plays a clave, and T2 weaves with it by pitch. T2 takes the clave's rhythm and plays its own notes on it:

```steps
#           1 . . . 5 . . . 9 . . . 13 . . .
T2          C . . C . . G . C . . C . . Bb .
T1          x . . x . . x . . . x . x . . .
---
T2 plays    C* . . C* . . G* . . . C* . C* . . .
```

The clave has five hits and T2 has six notes, so the next bar starts on the Bb that's left over. The two keep shifting against each other.

### Play it by hand

A weave plays as soon as you set it up. To bring it in yourself, turn **KNOB 4** (PLAYS) to "on WEAVE". Then turn **ALGORITHM** to the WEAVE track and hold the track's white key, 1 to 8. White key 9 is the conductor, and 10 is the throws.

The WEAVE track has steps too, so the song can do it for you. Hold **REC** while you weave, or press **SEQ** and write it.

### Keep it

Press **SEL** on the Weave page and choose KEEP AS PATTERN. It writes what you hear into the track's first empty pattern, and you can edit it from there.

If some of a track's steps don't play, look at the line above the knobs. It says "woven" when a weave is on.

## Throws

A throw is an effect you hold for a moment, such as a stutter or a drum build. When you let go, the beat comes back where it would have been.

Press **FX** on any track and turn **SELECT** to Throws. The next time you press **FX**, it opens Throws again. The lower octave works on the drums and the upper one on the melodic tracks. These are the keys of each octave:

```keys
white   mute | stutter | repeat | fade | build | floor | jumble
black   warble | pan | octave | chop | ring
```

| Throw | What it does |
| --- | --- |
| mute | Silence |
| stutter | A fast loop |
| repeat | A slower loop |
| fade | A loop that fades |
| build | A fill that builds up |
| floor | Four on the floor |
| jumble | Shuffles the pattern |
| warble | Thins the drums, or adds vibrato to notes |
| pan | Moves the sound left and right |
| octave | Drums an octave up, notes an octave down |
| chop | Short notes |
| ring | Long notes |

The top key, white key 16, makes every throw work on the drums and the melodic tracks together. Hold it while you throw, or tap it to keep it on until you tap it again. While it's on, BOTH lights up on the screen, and the key blinks if you tapped it.

Turn **KNOB 1** (LATCH) on, and one press starts a throw and the next stops it. The other three knobs are the [master filters](#the-master), so you can sweep them while you throw: **KNOB 2** for the drums, **KNOB 3** for the melodic tracks and **KNOB 4** for the whole mix.

To make throws part of the song, hold **REC** while you play them. They're written on the THROW track, which has patterns and steps like any other. On that track, **EDIT** opens this same page.

You can also play throws from a MIDI controller. See [Throws over MIDI](#throws-over-midi).

You can move a track between the two groups with GROUP on its Output page. Slice tracks start with the drums.

## Scenes and the song

### Scenes

Press **HOME** for Arrange. Each row is a track with its pattern, and the white keys are scenes.

- Press a scene's key to play it. While you're playing, it starts at the next bar. Press the key again to jump straight away.
- Press an empty key to copy the scene you're in. This is how you make a new one.
- Hold a key for a second to clear its scene.
- Press **OCT+** for scenes 17 to 32.

Press black keys 1 to 8 to mute tracks in this scene. Keys 9, 10 and 11 mute the conductor, the throws and the MOD track. To mute one sound of a kit, hold the kit's black key and press white keys 1 to 11. While you hold it, each white key blinks off as its sound plays. Mutes here belong to the scene and stop the notes. The mixer has [mutes of its own](#mutes-and-solo), which stay put when the scene changes.

**KNOB 4** sets the pattern of the track you've chosen. Below 1 it shows "-", and the track doesn't play in this scene.

Scenes change at the next bar. To make them wait longer, press **SEL** and set SWITCH SCENES AT:

| Setting | The scene changes |
|---|---|
| **next bar** | At the next bar |
| 2 bars | At the start of every second bar, counted from when you pressed PLAY |
| 4 bars | At the start of every fourth bar. Press a scene's key in bar 3, and it starts at bar 5 |
| T1 end | When T1's pattern ends. It listens only to T1, so put your longest pattern there |

While a song plays, a scene you press always starts at the next bar.

### Tempo and groove

On Arrange, **KNOB 1** sets the tempo. Hold **HOME** while you turn it for tenths. From any other page, hold **HOME** and turn **SELECT**.

**KNOB 2** chooses a groove for the whole project: swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway or swell. **KNOB 3** sets how much the chosen track gets, so the hats can swing while the kick stays straight.

### The song

Press **HOME** twice for the Song page. Press white keys to add scenes in order. **KNOB 3** sets how many bars each one plays, and **KNOB 4** whether the song loops or stops at the end.

```flow
Song   S1, 8 bars > S2, 8 bars > S3, 16 bars > S2, 8 bars > S4, 4 bars
```

<img src="img/screen-song.png" width="240" alt="The Song page with three slots: S1, S2 and S1, four bars each, and a loop at the end" title="Song">

**KNOB 1** moves through the slots, and **KNOB 2** changes a slot's scene. Press **PLAY** on this page to play the song from the slot you've chosen. On any other page, **PLAY** plays the scene.

On the **SEL** list, you can insert, duplicate and delete slots, or play the song from the top.

### Work on a change

Choose the slot you're changing to, then hold **SEQ** and press **PLAY**. LOOM-8 loops the last four bars before the change and the first two after it, so you can work on your [fills](#fills) and hear them in place. Press **PLAY** to stop. LOOP LEAD-IN on the **SEL** list makes the first part two or eight bars.

### Risers and cuts

A slot can end with a riser or a cut, to lead into the next one. Choose the slot, press **SEL** and set ENDING.

- **riser** is rising noise that builds up to the next slot. Set LENGTH to 1, 2 or 4 bars. RISER TAIL decides whether it stops on the beat or fades out into the next slot. If FX 2 is a reverb, the riser washes into it.
- **cut** is a short silence, so the next slot hits harder. Set LENGTH to 1 beat, 2 beats or 1 bar. T1 to T8 stop and the echoes and reverb ring on. You can still play the keys.

### Time signatures

Press **SEL** on Arrange and set TIME SIGNATURE. You can use 3/4, 4/4, 5/4, 6/4, 7/4, 6/8, 7/8 and 12/8.

One-bar patterns stay one bar long, so in 3/4 they have 12 steps instead of 16. The steps past the end aren't deleted, and come back if you go back to 4/4.

## The MOD track

The MOD track moves knobs slowly, over many bars. Use it to open a filter through a whole section or bring up a reverb before a drop. Each knob it moves is called a lane, and a pattern can have eight.

### Open a filter over 32 bars

1. Turn **ALGORITHM** to MOD and press **SEQ**.
2. Turn **KNOB 1** to 1, so this scene plays MOD pattern 1.
3. Turn **KNOB 3** to 16, which makes each step last a bar. Turn **KNOB 2** to 32.
4. Press **SEL**. Under "new lane", set TRACK to T2, PAGE to Filter and KNOB to cutoff. Then choose ADD LANE.
5. Press white key 1 to put a value on the first bar, and turn **KNOB 4** down.
6. Press **OCT+** for the second half, press white key 16, and turn **KNOB 4** up.

Press **PLAY**, and the filter opens from bar 1 to bar 32.

<img src="img/screen-mod.png" width="240" alt="The Lanes page: a lane for T2's cutoff rising across the pattern, with its values as dots" title="A lane on the MOD track">

A quicker way to add a lane is LEARN, on the **SEL** list. Choose it, then turn the knob you want to move on any page. The knob needs to be one that sets an amount, so engines, models and effect types can't be lanes.

### Shapes

Turn **PRESETS** to choose how the lane moves from one value to the next.

| Shape | How it moves |
| --- | --- |
| step | Jumps to each value <!-- curve: step --> |
| ramp | Moves evenly <!-- curve: ramp --> |
| slow start | Starts slowly, then speeds up <!-- curve: slow start --> |
| slow end | Starts fast, then slows down <!-- curve: slow end --> |
| smooth | Eases in and out. New lanes start with this <!-- curve: smooth --> |

### How it fits with the rest

Each scene chooses its own MOD pattern, or none. If two scenes in a row use the same one, it carries on through the change. When the MOD track lets go of a knob, the knob glides back to where you set it.

You can still turn a knob while a lane moves it. Your hand wins until the lane reaches its next value.

To record a lane, hold **REC** on the Lanes page while the song plays, and turn **KNOB 4**. To change a lane's knob, clear it or remove it, press **SEL** and look under the lane's name.

A project has room for 96 lanes, shared between the MOD track and the knobs you've locked or recorded on steps.

## Mix and master

Press **GLO** for the mixer. If you see another page, press **GLO** again.

<img src="img/screen-mix.png" width="240" alt="The mixer: a meter for each track, and knobs for the two sends, pan and level" title="Mix">

Turn **ALGORITHM** to choose a track. The knobs set its sends to FX 1 and FX 2, its pan and its level. On a drum track, each sound has its own sends, on the Sends page under **FX**.

### Mutes and solo

- Press a black key to mute a track's sound. Its echoes ring out.
- Hold **HOME** and press a black key to hear only that track. Keep holding to add more. Press any track's key by itself to end the solo.
- Hold **SEL** and press a black key to hear only the track's reverb and echoes.
- Hold a kit's black key and press white keys 1 to 11 to mute its sounds. Each key blinks off as its sound plays.

These mutes belong to the project, so they stay as they are when the scene changes.

Hold **GLO** to do all this from any page. The knobs stay on the track you chose, so you can turn up a synth's reverb with one hand and mute the drums with the other. On Mix, a black key without **GLO** also chooses its track.

### The master

Turn **SELECT** past Mix for these pages:

| Page | Knobs |
| --- | --- |
| FX 1, FX 2 | [The two shared effects](#effects) |
| Master EQ | Low, mid, high and drive. Drive makes the mix louder and denser |
| Master FX | One effect on the whole mix |
| Master Filter | A DJ filter for the drums, one for the other tracks, one for the mix, and their resonance |
| Master Out | The level of the drums, the level of the other tracks, the compressor and the pump |
| LFO | [An LFO shared by several tracks](#the-shared-lfo) |

Turn a master filter to the left to take away the highs, or to the right to take away the lows. In the middle it's off.

### Pump

Pump ducks the music each time the kick plays, and lets it swell back. Turn **KNOB 4** on Master Out. The drums stay at full level when a kit drives it.

On the **SEL** list, PUMP SOURCE chooses what drives it, and RELEASE how quickly the music comes back. It still works if the kick is muted, so you can pump to a kick nobody hears.

There are three ways to duck:

- The master pump ducks everything but the drums.
- The shared LFO, set to pump, ducks the tracks you choose.
- A track's own [LFO](#the-lfo), set to pump, ducks only that track.

### The shared LFO

The last page moves one knob on several tracks at once, such as the cutoff of the bass and two pads. Choose the shape, rate, amount and target with the four knobs, then press black keys 1 to 8 to choose the tracks. On a kit, press a white key to move just one sound. White key 12 goes back to all of them.

Its rate goes down to one sweep in 16 bars, and it starts over each time you press **PLAY**.

## Saving

LOOM-8 saves by itself a few seconds after you stop. It waits until it's quiet, because saving would interrupt the sound. To save right away, press **SAVE**.

### Projects

You have three projects. To see them, press **GLO**, press **SEL** and choose PROJECTS. Choose one to load it, or choose an empty one to start something new there. Stop the music first.

To delete a project, choose it in PROJECTS, press **REC**, then press **SEL** to confirm or **HOME** to keep it. You can't undo this. If you delete the project you have open, LOOM-8 opens the one you used last, or starts a new one if there are no others.

To save a copy in another place, choose SAVE TO. You can also hold **SAVE** on Steps, Arrange or Mix and press white key 1, 2 or 3.

A new project starts with a kit on T1 and a random set of sounds on T2 to T8: a bass, a synth, a pad, a lead, keys, an effect and something plucked or sung. To get another set, press **HOME**, press **SEL** and choose RANDOMIZE T2 TO T8. Your patterns stay.

To save only when you say so, turn AUTOSAVE off in [the settings](#settings), under PLAYING.

### Presets and kits

To keep a sound, hold **SAVE** on any of the track's sound pages and press a white key, 1 to 16. For places 17 to 64, use SAVE AS PRESET on the **SEL** list. Every project can use your presets and kits.

You can load packs and share your own on [the presets page](https://charlesvestal.github.io/fm1-loom/presets/). Connect the FM-1 by USB, open a pack, drag the sounds to the places you want, and press Send to the FM-1. The page also opens Juno-106 and Prophet-5 patch banks and turns them into knit sounds.

### Back up to a computer

Save first, then connect the FM-1 by USB and open [the backup page](https://charlesvestal.github.io/fm1-loom/backup/) in Chrome or Edge. A backup has your three projects, presets, kits and samples.

Restoring replaces all of them. LOOM-8 asks on its screen before it starts. Press **SEL** for yes or **HOME** for no.

You can also save one project by itself: choose it next to Save. To restore only one, open its file or a whole backup, then pick the project and the slot it goes to. Everything else on the FM-1 stays as it is. A project's file doesn't hold its samples, but the page names the ones it plays. On LOOM-8 SD, this works for projects 1 to 3.

From a terminal, use `python3 base/tools/fm1_backup.py backup FILE --magic LM8B` for projects and presets, and `python3 tools/loom_samples.py backup FILE` for samples. Put `restore` in place of `backup` to send them back.

## Export a song

The export page turns a project into audio on your computer, faster than it plays. Open [the export page](https://charlesvestal.github.io/fm1-loom/export/), press Read from the FM-1, or open a backup. Choose the song or a scene, and then what you want:

- Export gives you a stereo WAV.
- Export stems gives you the stereo mix and a stereo file for each track, with the notes as a MIDI file. Each track keeps its pan and width, and has its own effects, but not the send or master effects.
- Export MIDI gives you only the notes, as you wrote them. Tricks, players, weaves, throws and the conductor aren't in it.

Export starts from the last save, so save first.

## Connect other gear

### Headphones and speakers over Bluetooth

1. Put your headphones or speaker in pairing mode.
2. Press **GLO**, press **SEL**, and choose SETTINGS, then BLUETOOTH, then AUDIO DEVICE.
3. Choose your device in the list and press **SEL**.

LOOM-8 remembers four devices, and connects to the last one when you switch it on. While Bluetooth audio plays, the FM-1's speaker and headphone jack are silent.

You hear the sound about a third of a second late. That's fine for listening, but use the headphone jack to play.

### Bluetooth MIDI

With LOOM-8 running, the FM-1 shows up as a Bluetooth MIDI device named "FM-1" and four characters, such as "FM-1 5132".

- On a Mac, open Audio MIDI Setup, choose Window > Show MIDI Studio, click the Bluetooth button and connect to it.
- On an iPhone or iPad, connect from the music app you use. Look for Bluetooth MIDI in its settings.

To connect a Bluetooth keyboard or controller to LOOM-8 instead, choose MIDI DEVICE under BLUETOOTH. LOOM-8 has one Bluetooth MIDI connection at a time, so disconnect your computer first.

### MIDI over USB and the jack

Connect the FM-1 to a computer by USB, and it appears as a MIDI device. The TRS jack is an input, so you can plug in a keyboard, a controller or a clock. LOOM-8 sends MIDI over USB and Bluetooth only.

Each track has its own MIDI channel. T1 to T8 start on channels 1 to 8, and you can change them with MIDI CHANNEL on the **SEL** list under **EDIT**. Notes on that channel play the track, and the track's own notes go out on it. Channels 12 to 16 play whichever track you've chosen.

A kit's eleven sounds are notes 36 to 46, starting at C2 on LOOM-8's screen. If your drum machine starts somewhere else, change FIRST NOTE on the kit's **SEL** list.

To choose scenes, send Program Change 0 to 31 on channel 11.

### Throws over MIDI

Use notes on channel 11 to play [throws](#throws) from a pad controller or a keyboard. Notes 72 to 83 throw on the drums, and 84 to 95 on the melodic tracks. Hold the note to hold the throw. To throw on both, play both notes.

| Throw | Drums | Melodic tracks |
| --- | --- | --- |
| mute | 72 | 84 |
| warble | 73 | 85 |
| stutter | 74 | 86 |
| pan | 75 | 87 |
| repeat | 76 | 88 |
| echo | 77 | 89 |
| octave | 78 | 90 |
| build | 79 | 91 |
| chop | 80 | 92 |
| floor | 81 | 93 |
| ring | 82 | 94 |
| jumble | 83 | 95 |

The notes work on any page. LATCH on the Throws page applies to them too, and if you're recording while LOOM-8 plays, they're written on the THROW track. If you set a track to channel 11, the notes play that track instead.

### Steps over MIDI

You can use the pads of a controller as the 16 step keys. In the controller's own app, set the pads to notes 96 to 111 on channel 11. Note 96 is white key 1, and 111 is white key 16.

The pads then do what the white keys do on Steps and Grid. Tap a pad to turn its step on or off, or hold it and turn a knob to change that step. To put a chord on a step, play the chord on your keyboard and then tap the pad. Your keyboard needs to be on the channel of the track you're looking at.

To play the FM-1's keys and place steps with the pads at the same time, tap **SEQ** on Steps or Grid. **SEQ** blinks and the keys play notes, while the pads stay on the steps. Tap **SEQ** again to go back.

The pads also work on the MOD track's page and on a kit's pages under **EDIT**, where the white keys are steps too. The pads are inactive on pages without step keys and while recording on Steps or Grid. If you set a track to channel 11, the notes play that track instead.

### Clock

By default, LOOM-8 follows a clock when one comes in, with its start and stop, and plays at its own tempo when there isn't one. Change this with CLOCK in [the settings](#settings), under MIDI.

- On receive, LOOM-8 follows an incoming clock.
- On send, LOOM-8 is the clock for everything else.
- On internal, it keeps its own tempo and sends no clock.

If your DAW starts in the middle of its song, LOOM-8 starts there too. On the Song page, it goes to the right slot and bar.

LOOM-8 keeps its own steady beat in time with the incoming clock, so steps don't wobble when the clock arrives unevenly. After a sudden tempo change, it takes about half a second to catch up.

Use SYNC, under MIDI in [the settings](#settings), to play ahead of the clock or behind it. A plus value plays earlier. On auto, LOOM-8 plays 75 ms early when the clock comes over Bluetooth, which arrives about that late, and on time otherwise.

### A MIDI controller's knobs

Four CCs turn the four knobs of whatever page you're on: 113, 114, 115 and 116, on any channel. Map a controller to those, and it follows you around LOOM-8.

You can also reach each track's main knobs directly on its channel. For the list, see [MIDI CCs](#midi-ccs). If your controller has endless knobs that send relative values, set CC IN to relative in the settings.

While you record, the CCs you send are recorded onto the track's steps.

### Record over USB

On your computer, the FM-1 is also an audio input with ten channels. Channels 1 and 2 are the mix, and 3 to 10 are tracks 1 to 8, each with its own effects but without the sends and the master.

Choose the level with USB AUDIO in the settings:

- With follows volume, the recording gets louder and quieter with **MASTER**.
- With full level, the recording is always at full level.
- With stereo, the FM-1 is an ordinary stereo input: you record only the mix, at full level, at 44.1 or 48 kHz. Use it with a phone or an app that doesn't take ten channels, or when a busy song needs all of the FM-1's power.

When you change to stereo or back, the FM-1 disconnects from USB for about a second, and your computer sees it as a different audio input. Choose it again in your DAW.

With ten channels on Windows, set your speakers or headphones to 44100 Hz in the Sound settings, because most DAWs need both devices at the same rate.

## LOOM-8 SD

LOOM-8 SD is a second version that plays samples from a memory card, so they can be as long as you like. It needs an m-card, which is a card slot you add to the FM-1, or a USB drive. Without either, use the standard LOOM-8.

| | LOOM-8 | LOOM-8 SD |
| --- | --- | --- |
| Projects | 3 | 16 |
| Your samples | 32 short ones, in mono | As many as the card holds, any length, in stereo |
| Samples in one project | 32 | 32 files from the card |
| Multisampled instruments | | Yes, with the multi engine |
| USB keyboards and controllers | Yes | Yes |
| USB drives | | Yes |
| Your own wavetables | 16 | |

### Install it

Installing LOOM-8 SD over the standard version erases your projects and presets, so [back up](#back-up-to-a-computer) first. You can restore the backup afterwards on LOOM-8 SD's own backup page.

1. Use a card or drive formatted as FAT32. Those of 64 GB and more usually come as exFAT, which LOOM-8 SD can't read.
2. Put the card in the m-card. If you're using a USB drive, plug it into your computer.
3. Open [the install page](https://charlesvestal.github.io/fm1-loom/install/card/). At the end, it copies LOOM-8's sounds to the card or the drive.
4. Switch the FM-1 off and on.

### Add samples

Put the card or the drive in your computer, open [the card samples page](https://charlesvestal.github.io/fm1-loom/samples/card/) and press Choose the card's top folder. Drop your files or folders on the page. It packs long sounds so that more of them can play at once. Connect over USB works without taking the card out, but it's slow.

You can also copy WAV files to the card's `samples` folder yourself. Files at 88.2 or 96 kHz won't load. A long one shows "preparing" the first time, while LOOM-8 packs it.

When you open a project that slices long samples, the top of the screen shows PREPARING SAMPLES for a few seconds. You can press **PLAY** right away, but the first slices may start late until the message clears.

To choose a sample, press **SEL**, choose the sample row and press **SEL** again for the card's folders. LOOM-8 plays each file as you stop on it, and loads it when you press **SEL**. To change when you hear them, set AUDITION in [the settings](#settings), under PLAYING.

Loops from the card play at their own speed. They don't follow the tempo.

### Record a sample

The Sampler records what a computer or a phone plays over USB, and LOOM-8 loads the recording into the sound you came from. It runs from the m-card, not from a USB drive. The installer puts it there. If LOOM-8 says NO SAMPLER, open [the card samples page](https://charlesvestal.github.io/fm1-loom/samples/card/) and press Add the Sampler.

1. Choose a track with the sample or slice engine, or a kit sound that plays a sample. Press **SEL** and choose RECORD SAMPLE. The screen goes dark for a moment and the Sampler opens.
2. Connect the computer or phone by USB and choose FM-1 Sampler as its sound output.
3. Press **REC** to start and again to stop.
4. Set the start and end with the knobs. Press **SEL** to normalize a quiet recording.
5. Press **SAVE**, type a name on the piano keys or keep the one it suggests, and press **SAVE** again.

You're back in LOOM-8 with the new sample loaded. To leave without a sample, press **HOME** in the Sampler. Either way the project is as you left it: if it had unsaved changes, they're still there and still unsaved.

### Play a multisampled instrument

The multi engine plays instruments sampled note by note, such as a grand piano. On the card samples page, press Add an SFZ folder or Add an SF2 file and choose the instruments you want. If the samples are in a different folder from the SFZ files, choose the folder that holds both.

Then set a track's engine to multi, press **SEL**, and choose the INSTRUMENT row. VEL at 0 plays at the velocity of your keys. TUNE moves it up to 50 cents, and MOD works as a mod wheel if the instrument uses one. A project can have eight instruments.

### How many notes can play

A multi track can play ten notes at once. Short sounds play from memory, but long ones come from the card, which can keep up with about seven in stereo or fourteen in mono. Delays and reverbs use some of the same memory.

To see what's holding you back, press **GLO** and turn **SELECT** to the last page, Voices. It shows how many notes are playing and why any were cut off.

### Use a USB drive instead of the m-card

The FM-1 doesn't power its USB port, so you need a powered OTG cable or hub.

1. Press **GLO**, press **SEL** and choose SETTINGS.
2. Set USB PORT to host and CARD to USB drive.
3. Plug the drive into the FM-1.

While USB PORT is on host, a computer can't see the FM-1. Set it back to standard before you take the drive out or connect a computer.

### Use a USB keyboard or controller

This works in both versions. Set USB PORT to host (in LOOM-8 SD, also set CARD to m-card), and plug the keyboard in through a powered OTG cable or hub. It plays LOOM-8, and LOOM-8's notes go to it. The port runs one device at a time, and audio devices don't work.

### Back up the card

The backup page saves projects 1 to 3, your presets and your kits. Projects 4 to 16 and your samples are only on the card, so copy its `FM1` and `samples` folders to your computer as well. LOOM-8's own folder is `FM1/FM-1_16`. The file `IDENT.TXT` in it says so.

## Cheat sheet

### How do I…

| How do I… | Do this |
| --- | --- |
| choose a track | Turn **ALGORITHM**. <!-- hint: turn ALGORITHM --> |
| change the tempo | Hold **HOME** and turn **SELECT**. <!-- hint: hold HOME; turn SELECT --> |
| undo | Hold **HOME** and press **REC**. To redo, hold **HOME** and press **PLAY**. <!-- hint: hold HOME; press REC, PLAY --> |
| stop every sound | Hold **SEL** and press **PLAY**. <!-- hint: hold SEL; press PLAY --> |
| write a beat | Press **SEQ**. Press a black key for the sound, then white keys for the steps. <!-- hint: press SEQ; black 1; white 1,5,9,13 --> |
| write a note or a chord | On Steps, hold **SEQ** and play it. Let go and press a step. <!-- hint: hold SEQ; white 3,5,7 --> |
| play along with the steps | On Steps, tap **SEQ**. Tap it again to go back. <!-- hint: press SEQ --> |
| make a note longer | Hold its step and press a later one. <!-- hint: white 1,5 --> |
| change a step's note | Hold the step and turn **KNOB 4**. <!-- hint: turn KNOB 4; white 5 --> |
| move a step | Hold it and press **OCT−** or **OCT+**. <!-- hint: press OCT−, OCT+; white 5 --> |
| see the next bar | On Steps, press **OCT+**. <!-- hint: press OCT+ --> |
| give a step a chance | Hold it and turn **KNOB 3**. <!-- hint: turn KNOB 3; white 5 --> |
| add a trick | Hold the step, press **ARP** and turn **KNOB 1**. <!-- hint: press ARP; turn KNOB 1, KNOB 2; white 5 --> |
| lock a knob on a step | Hold the step, press **EDIT**, **ENV**, **LFO** or **FX**, and turn the knob. <!-- hint: press EDIT; turn KNOB 1; white 5 --> |
| clear a knob's locks | Hold **SEL** and turn the knob. <!-- hint: hold SEL; turn KNOB 1 --> |
| make a variation | On Steps, press **SEL** and choose COPY TO EMPTY. <!-- hint: press SEQ, SEL --> |
| record live | Hold **REC** and press **PLAY**. <!-- hint: hold REC; press PLAY --> |
| record a knob | While it plays, hold **REC** and turn the knob. <!-- hint: hold REC; turn KNOB 1 --> |
| turn the click on or off | Stop, hold **REC** and turn **KNOB 1**. <!-- hint: hold REC; turn KNOB 1 --> |
| change the sound | Press **EDIT** and turn **PRESETS**. <!-- hint: press EDIT; turn PRESETS --> |
| change the engine | Hold **EDIT** and turn **ALGORITHM**. <!-- hint: hold EDIT; turn ALGORITHM --> |
| put a knob back to its default | Hold **HOME** and turn it. <!-- hint: hold HOME; turn KNOB 1 --> |
| load my own samples | Open [the samples page](https://charlesvestal.github.io/fm1-loom/samples/) with the FM-1 connected by USB. |
| add an effect | Press **FX** and turn **PRESETS**. <!-- hint: press FX; turn PRESETS --> |
| turn on the arp | Press **ARP** and turn **KNOB 1**. <!-- hint: press ARP; turn KNOB 1 --> |
| play a throw | Press **FX**, turn **SELECT** to Throws and hold a key. <!-- hint: press FX; turn SELECT; white 1-7; black 1-5 --> |
| play a chord progression | Turn **ALGORITHM** to COND, press **SEQ** and write chords on the steps. <!-- hint: turn ALGORITHM; press SEQ; white 1,5,9,13 --> |
| weave two patterns | Press **ARP**, turn **SELECT** once, then choose a track with a black key and its pattern with a white key. <!-- hint: press ARP; turn SELECT; black 3; white 1 --> |
| make a new scene | Press **HOME** and press an empty white key. <!-- hint: press HOME; white 2 --> |
| mute a track in this scene | Press **HOME** and press its black key. <!-- hint: press HOME; black 1 --> |
| mute a track from anywhere | Hold **GLO** and press its black key. <!-- hint: hold GLO; black 1 --> |
| solo a track | Hold **GLO** and **HOME**, and press its black key. <!-- hint: hold GLO, HOME; black 1 --> |
| make the mix pump | Press **GLO**, turn **SELECT** to Master Out and turn **KNOB 4**. <!-- hint: press GLO; turn SELECT, KNOB 4 --> |
| filter the whole mix | Press **GLO**, turn **SELECT** to Master Filter and turn **KNOB 3**. <!-- hint: press GLO; turn SELECT, KNOB 3 --> |
| save | Press **SAVE**. <!-- hint: press SAVE --> |
| keep a sound | On a sound page, hold **SAVE** and press a white key. <!-- hint: hold SAVE; white 1 --> |
| load a project | Press **GLO**, press **SEL** and choose PROJECTS. <!-- hint: press GLO, SEL --> |
| delete a project | Press **GLO**, press **SEL**, choose PROJECTS, then a project, and press **REC**. <!-- hint: press GLO, SEL --> |
| connect headphones | Press **GLO**, press **SEL**, and choose SETTINGS, BLUETOOTH, then AUDIO DEVICE. <!-- hint: press GLO, SEL --> |

### Every page

Turn **SELECT** to go from one page to the next, in this order.

| Button | Page | Knobs |
| --- | --- | --- |
| **HOME** | Arrange | tempo, groove, groove amount, the track's pattern |
| | Song | slot, scene, bars, at end |
| **SEQ** | Steps | pattern, length, scale, direction |
| | Feel | groove, gate, rotate, ramp |
| | Euclid | pulses, length, offset, velocity |
| | Grid | pattern, length, scale, direction (drums) |
| | Grid | pattern, length, scale, view pitch (melodic) |
| **SEQ**, step held | Step | velocity, length, chance, pitch |
| | Nudge | nudge |
| **ARP**, step held | Tricks | trick 1, its value, trick 2, its value |
| | Chances | a chance for each trick |
| | Players | a player for this step (synth tracks) |
| **EDIT** | Engine | the engine's own, on one to four pages |
| | Notes | mode, glide, bend, octave |
| | Output | group, low cut, volume |
| **EDIT**, kit | Engine | the sound's own, on one or two pages |
| | Sound | model, random, pan, volume |
| | Sends | to FX 1, to FX 2 |
| **EDIT**, COND | Engine | key, scale, hear, snap |
| | Routing | black keys choose which tracks follow, white keys play chords |
| | Follow | black keys choose the track the chords come from, white keys play chords |
| **EDIT**, THROW | Throws | latch, drum filter, melodic filter, mix filter |
| **ENV** | Amp Env | attack, decay, sustain, release |
| | Filter | cutoff, resonance, envelope, key tracking |
| | Filter Env | attack, decay, sustain, release |
| | Mod Env 1, Mod Env 2 | attack, decay, release, amount |
| **ENV**, acid | Envelope | attack, decay, accent decay, length |
| | Filter | cutoff, resonance, env mod, low cut |
| | Mod Env 1, Mod Env 2 | attack, decay, release, amount |
| **ENV**, kit | Amp Env | attack, hold, decay, delay |
| | Filter | cutoff, resonance, envelope, drive |
| | Filter Env | attack, decay, envelope |
| | Kit Filter | low cut, compression, drive, high cut |
| **LFO** | LFO, LFO 2 | type, then the type's own |
| **FX** | Insert 1, Insert 2 | the effect's three, mix |
| | Sends | to FX 1, to FX 2, pan, level |
| | Throws | latch, drum filter, melodic filter, mix filter |
| **ARP** | Players | player, then its own |
| | Weave | from, pattern, keep, plays |
| | Players 2 and up | the rest of the player's knobs |
| **GLO** | Mix | to FX 1, to FX 2, pan, level |
| | FX 1, FX 2 | the effect's three, return |
| | Master EQ | low, mid, high, drive |
| | Master FX | the effect's three, mix |
| | Master Filter | drums, melodic, mix, resonance |
| | Master Out | drums, melodic, compressor, pump |
| | LFO | shape, rate, amount, target |
| | Voices (LOOM-8 SD) | none |

"Hear", on the conductor, chooses a track to play the conductor's chords, both the ones you play on its keys and the ones on its steps. They play as you wrote them, through the track's player. The track's own steps still follow the chords. Chords you record go on the conductor's steps only, and a muted track stays silent.

With "hear" set, the scale also plays once on that track when you stop turning KEY or SCALE. AUDITION in [the settings](#settings) says when.

### Trick values

Turn **KNOB 2** or **KNOB 4** to set a trick's value.

| Trick | Values | Starts at |
| --- | --- | --- |
| pulse, hold | 1 to 9 more steps, random | 4 |
| ratchet | 1 to 9 hits, random | 2 |
| velocity | 4, 8, 16, 32, 64, 100, 112, 127, 0, random | 64 |
| ramp up, ramp down, random | 2 to 6 notes over one octave, 2 to 5 over three, random | 5 in one octave |
| glide | 10 to 80 %, off, random | 40 % |
| bend | down-up, up-down, bump down, bump up, spring out, spring in, fade down, fade up, random 1, random 2 | down-up |
| tonality | ignore, transpose, oct up, 5th up, 3rd up, semi up, semi down, snap 33, 66 or 100 % | 5th up |
| jump | to any beat of the pattern, forward, back, fwd or back, stay, align, random | to step 13 |
| cycle lock, cycle trick, cycle step | on every 1st to 9th time, random, then "not" on that time, then only the 1st of so many | every 2nd |
| flam | 1 to 9, from close to far, random | 4 |

### Settings

Press **GLO**, press **SEL** and choose SETTINGS. These belong to the FM-1, so they stay the same whichever project you load. The value in bold is the one LOOM-8 starts with.

| Setting | Values | What it does |
| --- | --- | --- |
| USB PORT | **standard**, host | Host lets you plug in a USB keyboard. In LOOM-8 SD, a USB drive too |
| CARD | **m-card**, USB drive | Where your samples are. LOOM-8 SD only |
| BT MIDI | **on**, off | Bluetooth MIDI |
| BT AUDIO | on, **off** | Sound over Bluetooth |
| USB AUDIO | **follows volume**, full level, stereo | The level when you record over USB |
| CLOCK | internal, send, **receive** | Who keeps time |
| NOTES OUT | **on**, off | Sends the tracks' notes |
| SYNC | **auto**, -20 to +150 ms | How far ahead of the incoming clock LOOM-8 plays |
| CC OUT | **on**, off | Sends a CC when you turn a knob |
| PROGRAM OUT | on, **off** | Sends a program change with each scene |
| CC IN | **absolute**, relative | What your controller's knobs send |
| OTHER CHANS | **play selected**, ignore | What channels without a track do |
| LIGHTS | off, **on**, keys | Which keys and buttons glow |
| THEME | tape deck, blueprint, **b/w** | The screen's colors |
| LARGE TYPE | on, **off** | Bigger text |
| SHOW MODULATION | **on**, off | Shows what LFOs and envelopes do to the knobs |
| AUTOSAVE | **on**, off | Saves by itself when you stop |
| LOOP THROWS | **back in time**, where it left | Where a track goes after a stutter, a repeat or a fade |
| AUDITION | off, **when stopped**, on | Plays a sample as you browse, and the conductor's scale as you choose its key or scale |

### MIDI CCs

These work on the track's own channel. A value of 64 or more mutes.

| CC | Synth track | Kit |
| --- | --- | --- |
| 7 | Level | Level |
| 10 | Pan | Pan |
| 91, 93 | Sends to FX 1, FX 2 | Every sound's sends, together |
| 9 | Mute | Mute |
| 74, 71 | Cutoff, resonance | The kit filter's high cut, low cut |
| 73, 75, 72 | Attack, decay, release | |
| 5 | Glide | |
| 1, 76 | LFO amount, rate | |
| 64 | Sustain pedal | |
| 94, 95 | Mix of Insert 1, Insert 2 | Mix of Insert 1, Insert 2 |
| 16 to 26 | | Mutes sound 1 to 11 |
| 80 to 90 | | Pan of sound 1 to 11 |
| 102 to 112 | | Level of sound 1 to 11 |

A MIDI track listens only to CC 9. FX 1 is on channel 9, FX 2 on channel 10 and the master on channel 11.

| CC | FX 1 and FX 2 | Master |
| --- | --- | --- |
| 7 | Return | Level |
| 16, 17, 18 | The effect's knobs | EQ low, mid, high |
| 19 | Return | Drive |
| 20 | | Master FX: which effect |
| 21, 22, 29 | | Master FX: its knobs |
| 23 | | Master FX: mix |
| 24, 25 | | Level of the drums, of the melodic tracks |
| 26, 27, 28 | | Compressor, pump, pump release |
| 30, 31 | | Master Filter: drums, melodic |
| 74 | High cut | Master Filter: the mix |
| 75 | Low cut | |
| 71 | | Master Filter: resonance |
| 93 | Send to FX 2 (FX 1 only) | |

CC 113 to 116, on any channel, turn **KNOB 1** to **KNOB 4** of the page on the screen.

LOOM-8 sends the same CCs when you turn a knob by hand. It doesn't send locks or recorded knobs, except on MIDI tracks.

## Troubleshooting

### Something isn't playing

- Press **GLO** and check the mixer. A track can be muted there, or left out of a solo.
- Press **HOME**. The track can also be muted in this scene, or have no pattern ("-").
- If some steps are missing, look above the knobs for "woven". A [weave](#weave) is on.
- If a break or a sample is silent, it may not be on your FM-1. The screen says what to add.
- Only three kits can play at once. The screen says which track is silent.
- If you hear nothing at all, check whether Bluetooth audio is connected. It silences the speaker and the jack.
- If an effect says "memory full", see [When memory runs out](#when-memory-runs-out).

### LOOM-8 crashed

A red CRASH screen appears, and LOOM-8 restarts after a few seconds. If it keeps happening, take a photo of the screen and [open an issue](https://github.com/charlesvestal/fm1-loom/issues). Say what you were doing.

After two failed starts in a row, the FM-1 starts in SAFE MODE, without sound. Connect it by USB and install LOOM-8 again from [the install page](https://charlesvestal.github.io/fm1-loom/install/), or put M-VAVE's own firmware back from there. Press **PLAY** to try LOOM-8 again.

### Update mode

Hold **REC** while you switch the FM-1 on. If you chose to install m-bootloader with the web installer, the installer can now reach the FM-1. Hold **PLAY** instead for m-bootloader's recovery menu.

### Recover an FM-1 that won't start

Without m-bootloader, update mode shows a blank screen, and the web installer can't see the FM-1. On a Mac, you can still put M-VAVE's firmware back with your USB cable. M-VAVE's own M-FLASHER can do it too.

Open Terminal, paste this line and press Return:

```
bash -c "$(curl -fsSL https://raw.githubusercontent.com/hugelton/felucca-bsp/main/tools/fm1_rescue.sh)"
```

1. If a window offers to install the command line developer tools, click Install. When it's done, paste the line again.
2. If it asks for a password, type your Mac's password and press Return. Nothing shows while you type.
3. When it says it's waiting, plug in the FM-1 and hold **REC** while you switch it on. The script saves a copy of the FM-1's memory in a folder called `fm1-rescue` in your home folder.
4. Type **yes** and press Return. Leave everything plugged in until it says it's restarting the FM-1.

The FM-1 starts with its original firmware, and you can install LOOM-8 again. The script never touches the bootloader, and it's safe to run more than once. If it fails, copy everything in the window into [an issue](https://github.com/charlesvestal/fm1-loom/issues).

If the FM-1 never shows up, Felucca's [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter), a small board wired to the USB lines, can still reach it.

### Is this the same as Loom FM-1?

No. Loom FM-1 is a different firmware by another author. On The Firmware Hub, this one is called LOOM-8.

## Screen reader

LOOM-8 can speak. Connect the FM-1 by USB and open [the screen reader](https://charlesvestal.github.io/fm1-reader/) in Chrome or Edge. It says each page, knob, step, scene and message as it changes, and reads the whole screen when you ask.

## Credits

LOOM-8's way of working owes a great deal to teenage engineering's OP-XY. LOOM-8 is not affiliated with teenage
engineering. It is built on fm1-base and felucca-bsp, from Felucca by Leo Kuroshita (Hügelton Instruments), and it
borrows Polly's menus and X0X's sequencer discipline. The idea for the export page came from Bloomy, gfcalvi's
fork of LOOM-8. The fix that keeps the conductor's chord across the bar lines of a song comes from
[HeiaH-Shroom](https://github.com/HeiaH/HeiaH-Shroom), Lucien Kreiser's fork of LOOM-8.

Cane and voile are Mutable Instruments Braids by Émilie Gillet (MIT). Acid is X0X's 303, from Open303 by Robin Schmidt (MIT), with jc303's Devilfish ranges by midilab and dm-Rat's RAT drive by Dave Mollen (GPL-3.0). That makes LOOM-8 GPL-3.0 as a whole. The plate reverb is after 9W9 by athousanddetails, and its PlayStation modes are PSXVerb's. Lush and lush S follow Jon Dattorro's plate design, which Mutable Instruments' Clouds and Rings also use.

The x drum models come from Omodaka9375's MACHINEDRUM. Sophie is Matt Estela's, and clang is digisophie, which is Sophie as made for the Digitakt. The 909 models are from 9W9 by athousanddetails. Tartan is the engine from Chordism.

The factory breaks are free loops by u/FCTRYBEATS. The 909 kick, snare and clap are renders of 9W9 by
athousanddetails, and the hat is ER-99's, by Matthew Cieplak. The recorded instruments come from the Versilian
Studios Chamber Orchestra 2 Community Edition (CC0).

Bluetooth runs on Optimist's own stack by Henri David (MPL-2.0), with Android's SBC encoder (Apache-2.0), micro-ecc
by Kenneth MacKay (BSD-2-Clause), and the radio's set-up after JieLi's AC79 SDK (Apache-2.0).

LOOM-8 SD reads USB drives with code that follows [MDJ](https://mdj.mlcmgmt.workers.dev) by Midlife Crisis
Management (MPL-2.0).
