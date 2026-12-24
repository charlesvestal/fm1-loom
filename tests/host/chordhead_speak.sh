#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# COND's screen reader names a chord that is not the scene's home triad, and only on the conductor views.
#   sh tests/host/chordhead_speak.sh
set -eu
cd "$(dirname "$0")/../.."
HOST="${HOST:-app/build/host/loom_host}"
[ -x "$HOST" ] || { echo "chordhead_speak: build the simulator first (./build.sh --host)"; exit 1; }
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

screen() {                                          # the COND Engine line from a speakdump
    grep 'SCREEN	Engine, page 1 of 3. COND' "$1" | head -1
}

cat > "$OUT/cm.xy" <<'EOF'
wait 350
master 0
spin ALGO 8
expect trk 9
tap EDIT
key 7 down
key 10 down
key 14 down
wait 200
speakdump
EOF
"$HOST" "$OUT/cm.xy" "$OUT" > "$OUT/cm.out"
screen "$OUT/cm.out" | grep -q 'Cm in C major, C Eb G' || {
    echo "FAIL COND speech: C minor in C major"
    screen "$OUT/cm.out" || true
    exit 1
}

cat > "$OUT/home.xy" <<'EOF'
wait 350
master 0
spin ALGO 8
expect trk 9
tap EDIT
key 7 down
key 11 down
key 14 down
wait 200
speakdump
EOF
"$HOST" "$OUT/home.xy" "$OUT" > "$OUT/home.out"
HOME=$(screen "$OUT/home.out")
echo "$HOME" | grep -q 'C major, C E G' || {
    echo "FAIL COND speech: home triad in C major"
    echo "$HOME"
    exit 1
}
echo "$HOME" | grep -q 'C in C major' && {
    echo "FAIL COND speech: home triad said a borrowed name"
    echo "$HOME"
    exit 1
}

cat > "$OUT/speech.xy" <<'EOF'
wait 350
master 0
spin ALGO 8
expect trk 9
tap EDIT
key 7 down
key 10 down
key 14 down
wait 200
listen
where
wait 300
key 7 up
key 10 up
key 14 up
tap SEQ
wait 250
expect page Steps
listen
where
wait 300
unsaid Cm in C major
tap HOME
wait 200
listen
where
wait 300
unsaid Cm in C major
tap GLO
wait 200
listen
where
wait 300
unsaid Cm in C major
EOF
"$HOST" "$OUT/speech.xy" "$OUT" > "$OUT/speech.out"
grep -q 'Cm in C major, C Eb G' "$OUT/speech.out" || {
    echo "FAIL COND speech: conductor page did not announce the chord"
    cat "$OUT/speech.out"
    exit 1
}
grep -q 'FAIL line' "$OUT/speech.out" && {
    echo "FAIL COND speech: chord announced off the conductor views"
    cat "$OUT/speech.out"
    exit 1
}
echo "ok chordhead_speak"
