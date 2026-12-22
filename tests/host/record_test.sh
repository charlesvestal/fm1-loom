#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Recorded notes across a scene or pattern change, and on a track with no pattern (tests/host/record_test.c).
#   sh tests/host/record_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibase/include \
    -o build/host/record_test tests/host/record_test.c app/seq/seq.c app/seq/pattern.c
build/host/record_test
