#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The sequencer plays as it did at an older commit (REF, main's before the work on its load by default), event for event:
# tests/host/seq_same.c built against both, random projects and hands, a hash a seed compared.
#   sh tests/host/seq_same.sh [SEEDS] [REF]
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
N="${1:-600}"
REF="${2:-9f9eb569}"
D=build/host/seq_same
rm -rf "$D/ref"
mkdir -p "$D/ref/app/seq" "$D/ref/app/dsp"
for f in $(git ls-tree -r --name-only "$REF" app | grep -E '^app/([a-z]+|dsp/[a-z0-9]+)\.h$|^app/seq/'); do git show "$REF:$f" > "$D/ref/$f"; done
one() {     # one TREE OUT FLAGS..
    t="$1"; o="$2"; shift 2
    $CC -O2 -ffp-contract=off -std=gnu99 -Wall -Wextra -DPLAT_HOST -I"$t/app" -I"$t/app/seq" -I"$t/app/dsp" -Ibase/include \
        "$@" -o "$D/$o" tests/host/seq_same.c "$t/app/seq/seq.c" "$t/app/seq/pattern.c"
}
one "$D/ref" old
one . new -DSEQ_RUN
J=4; i=0; P=$(( (N + J - 1) / J ))
while [ $i -lt $J ]; do
    for w in old new; do "$D/$w" $((1 + i * P)) $P > "$D/$w.$i" 2> "$D/$w.$i.n" & done
    i=$((i + 1))
done
wait
for w in old new; do cat "$D/$w".[0-9] > "$D/$w.txt"; done
if ! cmp -s "$D/old.txt" "$D/new.txt"; then
    s=$(diff "$D/old.txt" "$D/new.txt" | awk '/^</ {print $2; exit}')
    echo "FAIL seq_same: $(diff "$D/old.txt" "$D/new.txt" | grep -c '^<') of $((P * J)) seeds differ; seed $s first:"
    "$D/old" "$s" 1 -v > "$D/old.v"
    "$D/new" "$s" 1 -v > "$D/new.v"
    diff "$D/old.v" "$D/new.v" | head -20
    exit 1
fi
echo "ok seq_same: $((P * J)) random songs, $(awk '{n += $3} END {print n}' "$D/new.txt") events, as at $REF"
