#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Shared chord vocabulary: build and run tests/host/chords_test.c (chords.h, padsets.h and the packed notes of pattern.c, no synth).
#   sh tests/host/chords_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -std=c99 -Wall -Wextra -Werror -Iapp/seq \
    -o build/host/chords_test tests/host/chords_test.c app/seq/pattern.c
build/host/chords_test
