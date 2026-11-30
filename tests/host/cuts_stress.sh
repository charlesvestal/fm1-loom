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
    TSAN_OPTIONS="halt_on_error=0 exitcode=66" build/host/cuts_stress_tsan "$N"
    echo "-- TSan with the lock taken out: a race must be found"
    build cuts_stress_nolock -fsanitize=thread -DNOLOCK
    if TSAN_OPTIONS="halt_on_error=1 exitcode=66" build/host/cuts_stress_nolock "$N" > build/host/cuts_nolock.out 2>&1 ||
        ! grep -q "data race" build/host/cuts_nolock.out; then
        echo "FAIL: not noticed"
        exit 1
    fi
    grep -m 1 -A 2 "data race" build/host/cuts_nolock.out
else
    echo "  (no TSan here)"
fi
echo "stress passed"
