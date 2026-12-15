# Strum's CHORD knob (design, 2026-12-15, for the user's OK)

## What it is

The strum player gets a third knob, CHORD. It shows the shape the keys play and holds it, and you can also turn it to
dial a shape in without playing it. Playing a new chord moves the knob to it. Turning the knob picks a shape from a
list. The last one wins.

Strum's knobs today: ROLL, PATTERN, (none), HOLD. CHORD takes the empty third knob, so HOLD stays where it is.

## The list

Turning right from the start:

1. **held**: the chord last held with the keys, exactly as today (at first the scale's triad). The knob comes back
   here when you hold a chord it has no name for, and shows how many notes it has ("held, 5 notes").
2. **Shapes that follow the scale**, built in the conductor's key and scale on whatever key you press, the way a held
   chord moves today: **triad**, **7th**, **9th**, **sus2**, **sus4**. In C major, "7th" gives Cmaj7 on C, Dm7 on D,
   G7 on G.
3. **Fixed shapes**, the same intervals on every key, whatever the scale: **maj**, **min**, **5** (power), **6**,
   **m6**, **7**, **maj7**, **m7**, **dim**, **aug**, **9**, **m9**, **add9**, **sus2**, **sus4**.

## Holding a chord names it

When you hold keys, strum learns the chord as now, then looks its intervals up in the fixed list, trying each note as
the root so that inversions are recognised too. On a match, the knob moves to that shape and the page shows its name,
for example "m9". With no match, it goes to **held**.

## Stored with the project

The knob's value is a track parameter (TP_P3, unused by strum now), so a dialled shape comes back with the project.
A held chord with no name stays in the player's working memory, as today, and is lost on reload. The knob shows
**held** then, and plays the default triad until you hold a chord again.

## Where it touches

- seq.c: `maestro_play` builds the chord from the knob's shape when it isn't **held**: the fixed shapes from a
  semitone table, the scale shapes from the conductor's scale, by stacking thirds. `strum_learn` names the shape and
  sets TP_P3 through the main loop, not from the interrupt.
- synth.c `STRUM_P[2]`: "chord", PK_NAMES over the list.
- pages / speech: the knob's value is the shape's name; the screen reader reads it.
- Manual: the strum paragraph.
- Tests: a scenario that holds C E G B, expects "maj7" and then strums it on D; one that dials "m9" and checks the
  notes on a key; one with an inversion.

## Cost

A table of about 20 shapes (intervals and names), the lookup, and the knob's names: well under 1 KB of flash, nothing
in the audio path.

## Open

- Whether the scale-following shapes should be in the same list as the fixed ones, or behind a separate switch.
  The user said "probably" both; this note puts them in one list, scale ones first.
