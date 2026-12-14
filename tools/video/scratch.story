# LOOM-8: a beat from scratch, the manual's quick start played from a fresh start
# (python3 tools/video.py tools/video/scratch.story OUT.mp4). 120 BPM: a bar 2000 ms.
# Keys: w0 is F3, so key 0 F, 2 G, 4 A, 7 C, 11 E, 12 F, 16 A, 19 C. Am: 4 7 11. F: 12 16 19.
head a beat from scratch
theme b/w
barms 2000

card a beat from scratch | from a blank project to a jam
wait 3600
card -
wait 600

# ---- 1. a beat
cap 1. A beat | LOOM-8 starts on track 1, the drum kit. Each white key is a step. Press white keys 1, 5, 9 and 13 for the kick.
wait 3200
tapkey w0
wait 420
tapkey w4
wait 420
tapkey w8
wait 420
tapkey w12
wait 1400
cap 1. A beat | Press black key 2 for the snare, then white keys 5 and 13.
wait 1800
tapkey b1
wait 700
tapkey w4
wait 420
tapkey w12
wait 1400
cap 1. A beat | Press black key 3 for the hat, then white keys 3, 7, 11 and 15.
wait 1800
tapkey b2
wait 700
tapkey w2
wait 420
tapkey w6
wait 420
tapkey w10
wait 420
tapkey w14
wait 1400
cap 1. A beat | Press PLAY.
wait 1200
anchor A
tap PLAY
at A 3

# ---- 2. a bass line
cap 2. A bass line | Turn ALGORITHM to T2, the bass.
wait 1500
turn ALGO 1
at A 5
cap 2. A bass line | Hold SEQ and play a low note. LOOM-8 remembers it.
wait 1500
press SEQ
wait 900
note 600 4
wait 500
release SEQ
wait 600
cap 2. A bass line | Let go, then press white keys 1, 4 and 7 to put it on those steps.
wait 1500
tapkey w0
wait 420
tapkey w3
wait 420
tapkey w6
at A 11
cap 2. A bass line | Hold SEQ and play another note. Let go and press white keys 9, 12 and 14.
wait 1500
press SEQ
wait 700
note 600 0
wait 400
release SEQ
wait 700
tapkey w8
wait 420
tapkey w11
wait 420
tapkey w13
at A 16
cap 2. A bass line | Press EDIT and turn KNOB 1 to change the shape of the sound.
wait 1200
tap EDIT
wait 1800
turn K1 6 320
wait 1500
turn K1 -4 320
at A 21

# ---- 3. a trick
cap 3. A trick | Press SEQ. Hold white key 7 and press ARP.
wait 1200
tap SEQ
wait 1200
key w6 down
wait 500
tap ARP
wait 1500
cap 3. A trick | Turn KNOB 1 to ratchet and KNOB 2 to 3. Step 7 plays three hits.
wait 1000
turn K1 3 300
wait 700
turn K2 1 300
wait 1500
key w6 up
at A 27

# ---- 4. chords
cap 4. Chords | Turn ALGORITHM to T3. Press EDIT and turn PRESETS to find a sound you like.
wait 1200
turn ALGO 1
wait 900
tap EDIT
wait 1200
turn PRESET 8 330
at A 31
cap 4. Chords | Press SEQ. Hold SEQ and play three keys together, then let go and press white key 1.
wait 1200
tap SEQ
wait 1000
press SEQ
wait 600
chord 900 4 7 11
wait 400
release SEQ
wait 700
tapkey w0
at A 35
cap 4. Chords | To make the chord last half the bar, hold white key 1 and press white key 8.
wait 1500
key w0 down
wait 600
tapkey w7
wait 500
key w0 up
at A 38
cap 4. Chords | Do the same with a second chord on white key 9, held to white key 16.
wait 1200
press SEQ
wait 600
chord 900 12 16 19
wait 400
release SEQ
wait 700
tapkey w8
wait 700
key w8 down
wait 600
tapkey w15
wait 500
key w8 up
at A 44

# ---- 5. throws
cap 5. Throws | Press FX and turn SELECT to the Throws page.
wait 1200
tap FX
wait 800
turn SELECT 3 400
at A 47
cap 5. Throws | Hold a key in the lower octave to throw an effect on the drums. Let go and the beat comes back.
at A 48
note 1000 2
at A 49
note 1900 4
at A 51
cap 5. Throws | The upper octave does the same to the bass and the chords.
at A 52
note 1900 18
at A 54
note 1900 14
at A 56

# ---- 6. a scene
cap 6. A scene | Press HOME. White key 1 is the scene you're playing. Press white key 2 to copy it into a new scene.
wait 1200
tap HOME
wait 1800
tapkey w1
at A 59
cap 6. A scene | Change something. Black key 1 mutes the drums.
wait 1200
tapkey b0
at A 62
cap 6. A scene | Press white keys 1 and 2 to switch between your scenes. The new scene waits for the next bar.
at A 62 1200
tapkey w0
at A 64 1200
tapkey w1
at A 66 1200
tapkey w0
at A 68

# ---- 7. save
cap 7. Save | Press SAVE.
wait 1200
tap SAVE
at A 71
card LOOM-8 | charlesvestal.github.io/fm1-loom
at A 74
