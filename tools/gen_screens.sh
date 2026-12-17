#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The manual's screenshots: tools/manual_screens.xy run in the host simulator (the whole app on the computer),
# each shot saved at twice its size (nearest neighbour, so the pixels stay sharp) as docs/img/screen-NAME.png.
#   tools/gen_screens.sh
set -e
cd "$(dirname "$0")/.."
PY="${PYTHON:-/opt/homebrew/bin/python3.14}"
PYTHON="$PY" sh build.sh --host >/dev/null
rm -rf build/manual && mkdir -p build/manual docs/img build/gen
# the bank for slices.png: the classic break with slice points of its own (seven uneven slices)
"$PY" tools/loom_samples.py build --no-factory build/gen/breaks.bin breaks >/dev/null
"$PY" - <<'PY'
import sys
sys.path.insert(0, "tools")
import sampleio as s
classic = s.stored_of(open("build/gen/breaks.bin", "rb").read())[0]
open("build/gen/manual_cuts.bin", "wb").write(s.user_bank([classic[:7] + ([0, 12288, 16384, 28672, 32768, 45056, 49152],)]))
PY
app/build/host/loom_host tools/manual_screens.xy build/manual > build/manual/log.txt || { grep FAIL build/manual/log.txt; exit 1; }
rm -f docs/img/screen-*.png
"$PY" - build/manual docs/img <<'PY'
import sys
from pathlib import Path
from PIL import Image
src, out = Path(sys.argv[1]), Path(sys.argv[2])
for f in sorted(src.glob("*.png")):
    im = Image.open(f).convert("RGB")
    im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(out / f"screen-{f.stem.replace('_', '-')}.png", optimize=True)
print(f"screens: {len(list(src.glob('*.png')))} in {out}")
PY
