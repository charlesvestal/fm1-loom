#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The card streams (app/card.c, app/dsp/cstream.c) on a FAT volume in memory, with a model of the FM-1's time
# (tests/host/cstream_test.c).
#   tests/host/cstream_test.sh [sweep]
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -DPLAT_HOST -DFF_USE_MKFS=1 -Iapp \
    -Ibase/include -Ibase/lib -o build/host/cstream_test tests/host/cstream_test.c app/dsp/cstream.c app/dsp/dd4enc.c -lm
build/host/cstream_test "$@"
# the read-ahead pump (fm1.toml sd_read_ahead)
$CC -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -DPLAT_HOST -DFF_USE_MKFS=1 -DFM1B_SD_AHEAD=16 -Iapp \
    -Ibase/include -Ibase/lib -o build/host/cstream_test_ahead tests/host/cstream_test.c app/dsp/cstream.c app/dsp/dd4enc.c -lm
build/host/cstream_test_ahead "$@"
