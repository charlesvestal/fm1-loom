#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The resource region's reader (app/res.c) against this build's region, an older version's and damaged ones.
#   tests/host/res_test.sh
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/gen build/host
"${PYTHON:-python3}" tools/gen_res.py build/gen/res.bin
$CC -O1 -std=c99 -Wall -Wextra -Werror -fsanitize=address,undefined -o build/host/res_test tests/host/res_test.c
build/host/res_test build/gen/res.bin
