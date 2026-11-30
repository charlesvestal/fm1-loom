#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Slice points' rules (dsp/sample.c): cuts_test.c, with the samples page's edits to compare with when there is node.
#   tests/host/cuts_test.sh
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/gen build/host
[ -f build/gen/samples.h ] || "${PYTHON:-python3}" tools/gen_samples.py build/gen/samples.h >/dev/null
V=
if command -v node >/dev/null 2>&1; then
    V=build/gen/cuts_vec.txt
    node tests/host/cuts_vec.mjs $V
fi
$CC -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -std=c99 -Wall -Wextra -Wdouble-promotion \
    -Werror -DPLAT_HOST -Iapp/dsp -Ibase/include -Ibuild/gen -o build/host/cuts_test tests/host/cuts_test.c app/dsp/sample.c
build/host/cuts_test $V
