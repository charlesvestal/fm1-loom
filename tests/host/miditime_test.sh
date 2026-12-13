#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build and run tests/host/miditime_test.c (app/miditime.h: MIDI in played a block after it came in, on time).
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host
${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -Iapp -o build/host/miditime_test tests/host/miditime_test.c
build/host/miditime_test
