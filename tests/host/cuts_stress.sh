#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# A track's slice points edited while two other threads render them (cuts_stress.c): under ASan and UBSan, then under
# TSan (where a program built with it runs), then with the lock taken out, which must be noticed.
#   tests/host/cuts_stress.sh [EDITS]
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
N="${1:-10000}"
mkdir -p build/gen build/host
"$PY" tools/gen_wavetables.py build/gen/wavetables.h
"$PY" tools/gen_presets.py build/gen/presets.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
[ -f build/gen/breaks.bin ] || "$PY" tools/loom_samples.py build --no-factory build/gen/breaks.bin breaks >/dev/null
build() {
    out="$1"; shift
    $CC -O1 -g -ffp-contract=off -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-function -Werror -DPLAT_HOST "$@" -Iapp/dsp -Iapp/seq \
        -Ibase/include -Ibuild/gen -o "build/host/$out" tests/host/cuts_stress.c app/dsp/synth.c app/dsp/efx.c app/dsp/drumline.c \
        app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c app/dsp/bass303.c app/seq/pattern.c -lm -lpthread
}
echo "-- ASan and UBSan"
build cuts_stress_asan -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=undefined   # (shift-base:
                                                  # base/include/fastmath.h fm_exp2f shifts a negative exponent; the
                                                  # points' own code runs with it on: cuts_test.sh)
build/host/cuts_stress_asan "$N"
echo "-- TSan"
printf '#include <pthread.h>\nint main(void) { return 0; }\n' > build/host/tsan_try.c
if $CC -fsanitize=thread -o build/host/tsan_try build/host/tsan_try.c 2>/dev/null && build/host/tsan_try 2>/dev/null; then
    build cuts_stress_tsan -fsanitize=thread
    TSAN_OPTIONS="halt_on_error=0 exitcode=66 abort_on_error=0" build/host/cuts_stress_tsan "$N"
    echo "-- TSan with the lock taken out: the voices must be seen to read a lane's data as it is written"
    build cuts_stress_nolock -fsanitize=thread -DNOLOCK -DNOLOOK
    rc=0
    TSAN_OPTIONS="halt_on_error=0 exitcode=66 abort_on_error=0" build/host/cuts_stress_nolock "$N" > build/host/cuts_nolock.out 2>&1 || rc=$?
    # a report of pats (the lanes' memory), one side of it the points' reader, the other engine_cuts_set's copy
    "$PY" - build/host/cuts_nolock.out "$rc" <<'PY'
import re, sys
rep = re.split(r"={10,}", open(sys.argv[1], errors="replace").read())
lane = [r for r in rep if "data race" in r and "Location is global 'pats'" in r and
        re.search(r"#\d+ (cut_f|smp_cut_at|smp_pts|smp_from)\b", r) and "engine_cuts_set" in r]
print(f"  exit {sys.argv[2]}, {sum('data race' in r for r in rep)} races reported, {len(lane)} of a lane's data (read by the voices)")
if not lane:
    print("FAIL: no race in a lane's data was reported")
    sys.exit(1)
print("\n".join(l for l in lane[0].splitlines() if re.search(r"#[0-3] |Location|Read of|Write of|revious", l))[:900])
PY
else
    echo "  SKIPPED: no ThreadSanitizer here. Neither the race check nor the check that it notices the lock taken out ran"
fi
echo "-- the lock taken out, without TSan: half an edit must be seen"
build cuts_stress_plain -DNOLOCK
if build/host/cuts_stress_plain "$N" > build/host/cuts_plain.out 2>&1 || grep -q "half an edit seen 0 times" build/host/cuts_plain.out; then
    cat build/host/cuts_plain.out
    echo "FAIL: not noticed"
    exit 1
fi
head -1 build/host/cuts_plain.out
echo "stress passed"
