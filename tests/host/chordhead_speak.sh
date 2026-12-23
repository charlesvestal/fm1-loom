#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# COND's screen reader names a chord that is not the scene's home triad (C minor in C major).
#   sh tests/host/chordhead_speak.sh
set -eu
cd "$(dirname "$0")/../.."
HOST="${HOST:-app/build/host/loom_host}"
[ -x "$HOST" ] || { echo "chordhead_speak: build the simulator first (./build.sh --host)"; exit 1; }
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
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
grep -q 'SCREEN	Engine, page 1 of 3. COND, .*Cm in C major, C Eb G' "$OUT/cm.out" || {
    echo "FAIL COND speech: C minor in C major"
    grep 'SCREEN	Engine, page 1 of 3. COND' "$OUT/cm.out" || true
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
grep -q 'SCREEN	Engine, page 1 of 3. COND, .*C major, C E G' "$OUT/home.out" || {
    echo "FAIL COND speech: home triad in C major"
    grep 'SCREEN	Engine, page 1 of 3. COND' "$OUT/home.out" || true
    exit 1
}
echo "ok chordhead_speak"
