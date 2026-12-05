#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The card streams (app/card.c, app/dsp/cstream.c) on a FAT volume in memory, with a model of the FM-1's time
# (tests/host/cstream_test.c).
#   tests/host/cstream_test.sh [sweep]
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -DPLAT_HOST -DFF_USE_MKFS=1 -Iapp -Iapp/dsp \
    -Ibase/include -Ibase/lib -o build/host/cstream_test tests/host/cstream_test.c app/dsp/cstream.c -lm
build/host/cstream_test "$@"
