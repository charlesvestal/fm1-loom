#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The card build in the simulator (docs/card/STREAMING.md): the streams' checks and timing model, then the app with a
# card image (tests/card/card.xy) and its recordings checked. Builds the card build's simulator (./build.sh --card --host).
set -e
cd "$(dirname "$0")/../.."
PY="${PYTHON:-python3}"
sh tests/host/cstream_test.sh
./build.sh --card --host >/dev/null
mkdir -p build/gen build/card
"$PY" tests/card/make_image.py build/gen/card.img
app/build/host/loom-card_host tests/card/card.xy build/card > build/card/log.txt 2>&1 || { cat build/card/log.txt; exit 1; }
if grep -q FAIL build/card/log.txt; then grep FAIL build/card/log.txt; exit 1; fi
grep -c '  ok' build/card/log.txt | sed 's/^/card.xy: /; s/$/ checks ok/'
"$PY" tests/card/check_audio.py build/card
echo "card: ok"
