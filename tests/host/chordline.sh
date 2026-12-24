#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The Players heading as drawn: remembered F#9 keeps its name, whole notes, and a +N remainder that adds up.
#   sh tests/host/chordline.sh
set -eu
cd "$(dirname "$0")/../.."
HOST="${HOST:-app/build/host/loom_host}"
[ -x "$HOST" ] || { echo "chordline: build the simulator first (./build.sh --host)"; exit 1; }
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

"$HOST" tests/scenarios/chordremember.xy "$OUT" > "$OUT/out"
grep -q 'LAYOUT' "$OUT/out" && {
    echo "FAIL chordline: layout audit"
    grep LAYOUT "$OUT/out"
    exit 1
}

python3 - "$OUT/out" <<'PY'
import sys
lines = [ln.split(" ", 1)[1] if ln.startswith("chordline ") else None for ln in open(sys.argv[1])]
got = [ln for ln in lines if ln is not None]
if len(got) < 3:
    sys.exit("FAIL chordline: missing heading dumps")
for i, s in enumerate(got[-3:]):
    if "chord:" not in s or "F#9" not in s:
        sys.exit("FAIL chordline: heading lost the production name: %r" % s)
    body = s.split("F#9", 1)[1].strip()
    notes, plus = [], 0
    for tok in body.split():
        if tok.startswith("+") and tok[1:].isdigit():
            plus = int(tok[1:])
        elif tok[-1:].isdigit() or (len(tok) >= 2 and tok[-2] in "#b" and tok[-1].isdigit()):
            notes.append(tok)
        elif tok:
            sys.exit("FAIL chordline: cut note %r in %r" % (tok, s))
    if len(notes) + plus != 6:
        sys.exit("FAIL chordline: visible %d + remainder %d != 6 in %r" % (len(notes), plus, s))
    if any(len(n) < 2 or not n[-1].isdigit() for n in notes):
        sys.exit("FAIL chordline: incomplete note in %r" % s)
print("ok chordline")
for s in got[-3:]:
    print(" ", s)
PY
