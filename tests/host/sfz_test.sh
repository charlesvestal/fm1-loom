#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build and run the SFZ reader's host test (tests/host/sfz_test.c), under sanitizers.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host
${CC:-cc} -O1 -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -fsanitize=address,undefined \
    -o build/host/sfz_test tests/host/sfz_test.c app/sfz.c
build/host/sfz_test
