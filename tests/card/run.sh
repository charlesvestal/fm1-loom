#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The card build in the simulator (docs/card/STREAMING.md; the streams' own checks: fm1-base's tests, cards-stream): the app with a
# card image (tests/card/card.xy) and its recordings checked. Builds the card build's simulator (./build.sh --card --host).
set -e
cd "$(dirname "$0")/../.."
PY="${PYTHON:-python3}"
./build.sh --card --host >/dev/null
mkdir -p build/gen build/card
"$PY" tests/card/make_image.py build/gen/card.img
app/build/host/loom-card_host tests/card/card.xy build/card > build/card/log.txt 2>&1 || { cat build/card/log.txt; exit 1; }
if grep -q FAIL build/card/log.txt; then grep FAIL build/card/log.txt; exit 1; fi
grep -c '  ok' build/card/log.txt | sed 's/^/card.xy: /; s/$/ checks ok/'
"$PY" tests/card/check_audio.py build/card   # (card.xy's recordings, before the others run)
app/build/host/loom-card_host tests/card/tullemono.xy build/card > build/card/tullemono.txt 2>&1 || { cat build/card/tullemono.txt; exit 1; }
if grep -q FAIL build/card/tullemono.txt; then grep FAIL build/card/tullemono.txt; exit 1; fi
"$PY" -c "import sys, wave; w = wave.open(sys.argv[1]); d = w.readframes(w.getnframes()); sys.exit(0 if any(d) else 'tullemono: silent')" build/card/card_tulle_mono.wav
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card: no list on it yet)
app/build/host/loom-card_host tests/card/list.xy build/card > build/card/list.txt 2>&1 || { cat build/card/list.txt; exit 1; }
if grep -q FAIL build/card/list.txt; then grep FAIL build/card/list.txt; exit 1; fi
grep -c '  ok' build/card/list.txt | sed 's/^/list.xy: /; s/$/ checks ok/'
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/lib.xy build/card > build/card/lib.txt 2>&1 || { cat build/card/lib.txt; exit 1; }
if grep -q FAIL build/card/lib.txt; then grep FAIL build/card/lib.txt; exit 1; fi
grep -c "  ok" build/card/lib.txt | sed "s/^/lib.xy: /; s/$/ checks ok/"
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/proj.xy build/card > build/card/proj.txt 2>&1 || { cat build/card/proj.txt; exit 1; }
if grep -q FAIL build/card/proj.txt; then grep FAIL build/card/proj.txt; exit 1; fi
grep -c "  ok" build/card/proj.txt | sed "s/^/proj.xy: /; s/$/ checks ok/"
grep -q "^LOOM-8 SD" build/card/ident.txt && grep -q "github.com/charlesvestal/fm1-loom" build/card/ident.txt \
    || { echo "FAIL the card's IDENT.TXT"; exit 1; }   # (proj.xy got it)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/projback.xy build/card > build/card/projback.txt 2>&1 || { cat build/card/projback.txt; exit 1; }
if grep -q FAIL build/card/projback.txt; then grep FAIL build/card/projback.txt; exit 1; fi
grep -c "  ok" build/card/projback.txt | sed "s/^/projback.xy: /; s/$/ checks ok/"
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/proj16.xy build/card > build/card/proj16.txt 2>&1 || { cat build/card/proj16.txt; exit 1; }
if grep -q FAIL build/card/proj16.txt; then grep FAIL build/card/proj16.txt; exit 1; fi
grep -c "  ok" build/card/proj16.txt | sed "s/^/proj16.xy: /; s/$/ checks ok/"
# the power lost while another project opens (tests/card/projcut.xy)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/projcut.xy build/card > build/card/projcut.txt 2>&1 || { cat build/card/projcut.txt; exit 1; }
if grep -q FAIL build/card/projcut.txt; then grep FAIL build/card/projcut.txt; exit 1; fi
"$PY" -c "import struct, sys
def left(name):                     # patterns in the flash without their settings (storesave's file)
    b, n = open(name, 'rb').read(), []
    while b:
        n.append(max(struct.unpack_from('<i', b)[0], 0))
        b = b[4 + n[-1]:]
    return any(not n[p] and any(n[p + 1:p + 7]) for p in (2, 9, 16))
half, after = map(left, sys.argv[1:])
sys.exit(0 if half and not after else 'projcut.xy: patterns left in the flash' if after else 'projcut.xy: not cut half way')" \
    build/card/cut_half.bin build/card/cut_after.bin
grep -c "  ok" build/card/projcut.txt | sed "s/^/projcut.xy: /; s/$/ checks ok/"
# the open project replaced from outside, as the iOS app does (tests/card/openslot.xy)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
rm -rf build/card/openslot && mkdir -p build/card/openslot
app/build/host/loom-card_host tests/card/openslot_make.xy build/card > build/card/openslot.txt 2>&1 || { cat build/card/openslot.txt; exit 1; }
mcopy -n -i build/gen/card.img '::/FM1/FM-1_16/PROJ/S16K*' build/card/openslot/
"$PY" tests/card/keep_image.py build/card/keep_src.loom8 build/card/openslot
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/openslot.xy build/card >> build/card/openslot.txt 2>&1 || { cat build/card/openslot.txt; exit 1; }
if grep -q FAIL build/card/openslot.txt; then grep FAIL build/card/openslot.txt; exit 1; fi
grep -c "  ok" build/card/openslot.txt | sed "s/^/openslot.xy: /; s/$/ checks ok/"
# one project of a backup restored to another slot (tests/card/moved_test.mjs)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
node tests/card/moved_test.mjs app/build/host/loom-card_host build/gen/card.img "$PY" > build/card/moved.txt || { cat build/card/moved.txt; exit 1; }
grep -c "  ok" build/card/moved.txt | sed "s/^/moved_test: /; s/$/ checks ok/"
# the sends' memory on a project opened after another (tests/card/sendmem.xy)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/sendmem.xy build/card > build/card/sendmem.txt 2>&1 || { cat build/card/sendmem.txt; exit 1; }
if grep -q FAIL build/card/sendmem.txt; then grep FAIL build/card/sendmem.txt; exit 1; fi
grep -c "  ok" build/card/sendmem.txt | sed "s/^/sendmem.xy: /; s/$/ checks ok/"
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
app/build/host/loom-card_host tests/card/factory.xy build/card > build/card/factory.txt 2>&1 || { cat build/card/factory.txt; exit 1; }
if grep -q FAIL build/card/factory.txt; then grep FAIL build/card/factory.txt; exit 1; fi
grep -c "  ok" build/card/factory.txt | sed "s/^/factory.xy: /; s/$/ checks ok/"
"$PY" tests/card/check_audio.py build/card --factory   # (the piano from its file: sounding, its loop holding)
# from the standard build: a bank's samples to the card over USB (node, card_migrate.js), then played by the card build
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
"$PY" tools/loom_samples.py build build/card/bank.bin "my piano=app/samples/piano.wav:48" "hat=app/samples/909/hh.wav" >/dev/null
node tests/card/migrate_test.mjs app/build/host/loom-card_host build/gen/card.img build/card/bank.bin > build/card/migrate.txt || { cat build/card/migrate.txt; exit 1; }
F1=$(awk '/^slot 1 /{print $3}' build/card/migrate.txt); R1=$(awk '/^slot 1 /{print $4}' build/card/migrate.txt)
F2=$(awk '/^slot 2 /{print $3}' build/card/migrate.txt)
sed "s/FRAMES1/$F1/; s/ROOT1/$R1/; s/FRAMES2/$F2/" tests/card/migrate.xy > build/card/migrate.xy
app/build/host/loom-card_host build/card/migrate.xy build/card > build/card/migrate_xy.txt 2>&1 || { cat build/card/migrate_xy.txt; exit 1; }
if grep -q FAIL build/card/migrate_xy.txt; then grep FAIL build/card/migrate_xy.txt; exit 1; fi
echo "migrate: $(grep -c '  ok' build/card/migrate.txt build/card/migrate_xy.txt | awk -F: '{n+=$2} END {print n}') checks ok"
# picks while samples play, with the FM-1's costs (a card command ~1 ms, a sector ~0.5 ms, a flash erase 40 ms, the main
# loop every 25 ms): no stream dry, the main loop never held long (tests/card/bg.xy)
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card again)
FM1B_HOST_LOOP_MS=25 FM1B_HOST_SD_CMD_US=1000 FM1B_HOST_SD_SECTOR_US=500 FM1B_HOST_ERASE_US=40000 FM1B_HOST_SD_OPEN_US=3000 \
FM1B_HOST_SD_BLOCK_US=500 FM1B_HOST_SD_LEND=1 app/build/host/loom-card_host tests/card/bg.xy build/card > build/card/bg.txt 2>&1 \
    || { cat build/card/bg.txt; exit 1; }
if grep -q FAIL build/card/bg.txt; then grep FAIL build/card/bg.txt; exit 1; fi
grep -c "  ok" build/card/bg.txt | sed "s/^/bg.xy: /; s/$/ checks ok/"
# PLAY before the slice starts are written: the ones the notes hit written while they play (tests/card/early.xy)
"$PY" tests/card/make_image.py build/gen/card.img
"$PY" -c "import sys; sys.path[:0] = ['tests/card']; import make_image
make_image.wav('build/card/long10.wav', 44100, 2, 16, 441000, (220.0, 330.0))"
mcopy -o -i build/gen/card.img build/card/long10.wav ::/samples/long10.wav
FM1B_HOST_LOOP_MS=25 FM1B_HOST_SD_CMD_US=1000 FM1B_HOST_SD_SECTOR_US=500 FM1B_HOST_ERASE_US=40000 FM1B_HOST_SD_OPEN_US=3000 \
FM1B_HOST_SD_BLOCK_US=500 FM1B_HOST_SD_LEND=1 app/build/host/loom-card_host tests/card/early.xy build/card > build/card/early.txt 2>&1 \
    || { cat build/card/early.txt; exit 1; }
if grep -q FAIL build/card/early.txt; then grep FAIL build/card/early.txt; exit 1; fi
grep -c "  ok" build/card/early.txt | sed "s/^/early.xy: /; s/$/ checks ok/"
# a project opened with its slice starts to be written: PREPARING SAMPLES until they are (tests/card/prep.xy)
"$PY" tests/card/make_image.py build/gen/card.img
FM1B_HOST_LOOP_MS=25 FM1B_HOST_SD_CMD_US=1000 FM1B_HOST_SD_SECTOR_US=500 FM1B_HOST_ERASE_US=40000 FM1B_HOST_SD_OPEN_US=3000 \
FM1B_HOST_SD_BLOCK_US=500 FM1B_HOST_SD_LEND=1 app/build/host/loom-card_host tests/card/prep.xy build/card > build/card/prep.txt 2>&1 \
    || { cat build/card/prep.txt; exit 1; }
if grep -q FAIL build/card/prep.txt; then grep FAIL build/card/prep.txt; exit 1; fi
grep -c "  ok" build/card/prep.txt | sed "s/^/prep.xy: /; s/$/ checks ok/"
# a fresh install: a blank card, files over USB played without a restart (tests/card/fresh.xy, docs/card/FRESH.md)
rm -f build/gen/blank.img && mkdir -p build/card/fresh && truncate -s 64m build/gen/blank.img && mformat -i build/gen/blank.img -F -v BLANK ::
"$PY" -c "import sys; sys.path[:0] = ['tools', 'tests/card']; import factory_files, make_image
from pathlib import Path
for n, x, rate, root, loop in factory_files.files():
    if n == 'piano': factory_files.wav(Path('build/card/fresh/piano.wav'), x, rate, root, loop)
make_image.wav('build/card/fresh/beat.wav', 44100, 2, 16, 22050, (220.0, 330.0))"
FM1B_SD_IMAGE=build/gen/blank.img app/build/host/loom-card_host tests/card/fresh.xy build/card > build/card/fresh.txt 2>&1 \
    || { cat build/card/fresh.txt; exit 1; }
if grep -q FAIL build/card/fresh.txt; then grep FAIL build/card/fresh.txt; exit 1; fi
grep -c "  ok" build/card/fresh.txt | sed "s/^/fresh.xy: /; s/$/ checks ok/"
# a blank card gets the /samples folder at its first boot (tests/card/blank.xy)
rm -f build/gen/blank.img && truncate -s 64m build/gen/blank.img && mformat -i build/gen/blank.img -F -v BLANK ::
FM1B_SD_IMAGE=build/gen/blank.img app/build/host/loom-card_host tests/card/blank.xy build/card > build/card/blank.txt 2>&1 \
    || { cat build/card/blank.txt; exit 1; }
mdir -i build/gen/blank.img ::/samples >/dev/null 2>&1 || { echo "blank.xy: no /samples folder made on a blank card"; exit 1; }
echo "blank.xy: /samples made"
# CARD in SETTINGS: a USB drive in place of the m-card, pulled, back, and chosen at a start (tests/card/drive.xy)
"$PY" tests/card/make_image.py build/gen/card.img
cp build/gen/card.img build/gen/usb.img && mcopy -i build/gen/usb.img build/card/fresh/beat.wav ::/samples/usbonly.wav
FM1B_SD_IMAGE=build/gen/card.img app/build/host/loom-card_host tests/card/drive.xy build/card > build/card/drive.txt 2>&1 \
    || { cat build/card/drive.txt; exit 1; }
if grep -q FAIL build/card/drive.txt; then grep FAIL build/card/drive.txt; exit 1; fi
grep -c "  ok" build/card/drive.txt | sed "s/^/drive.xy: /; s/$/ checks ok/"
# custom slices on a card sample: the track's own edits, their starts kept in flash (tests/card/slices.xy)
"$PY" tests/card/make_image.py build/gen/card.img
"$PY" -c "import sys; sys.path[:0] = ['tools', 'tests/card']; import make_image
make_image.wav('build/card/marked.wav', 44100, 1, 16, 88200, (330.0,), cues=(66150, 22050, 44100))"   # (cue markers, out of order)
app/build/host/loom-card_host tests/card/slices.xy build/card > build/card/slices.txt 2>&1 || { cat build/card/slices.txt; exit 1; }
if grep -q FAIL build/card/slices.txt; then grep FAIL build/card/slices.txt; exit 1; fi
grep -c "  ok" build/card/slices.txt | sed "s/^/slices.xy: /; s/$/ checks ok/"
# the card's files browser on the FM-1 (tests/card/browse.xy)
"$PY" tests/card/make_image.py build/gen/card.img
"$PY" -c "import sys; sys.path[:0] = ['tests/card']; import make_image
make_image.wav('build/card/longname.wav', 22050, 1, 16, 4000, (200.0,))"
app/build/host/loom-card_host tests/card/browse.xy build/card > build/card/browse.txt 2>&1 || { cat build/card/browse.txt; exit 1; }
if grep -q FAIL build/card/browse.txt; then grep FAIL build/card/browse.txt; exit 1; fi
grep -c "  ok" build/card/browse.txt | sed "s/^/browse.xy: /; s/$/ checks ok/"
# RECORD SAMPLE: the sampler m-app and back, the simulator answering for it (tests/card/sampler.xy, sampler_kit.xy)
"$PY" tests/card/make_image.py build/gen/card.img
FM1B_SD_IMAGE=build/gen/card.img FM1B_HOST_MAPP="saved /samples/hit.wav" app/build/host/loom-card_host tests/card/sampler.xy build/card \
    > build/card/sampler.txt 2>&1 || { cat build/card/sampler.txt; exit 1; }
for end in "hit:saved /samples/hit.wav" "Kick_000:nothing" "Kick_000:"; do
    "$PY" tests/card/make_image.py build/gen/card.img
    { cat tests/card/sampler_kit.xy; echo "expect cardval 1 d11.k1 ${end%%:*}"; } > build/card/sampler_kit.xy
    FM1B_SD_IMAGE=build/gen/card.img FM1B_HOST_MAPP="${end#*:}" app/build/host/loom-card_host build/card/sampler_kit.xy build/card \
        >> build/card/sampler.txt 2>&1 || { cat build/card/sampler.txt; exit 1; }
done
"$PY" tests/card/make_image.py build/gen/card.img
FM1B_SD_IMAGE=build/gen/card.img FM1B_HOST_MAPP="nothing" app/build/host/loom-card_host tests/card/sampler_keep.xy build/card \
    >> build/card/sampler.txt 2>&1 || { cat build/card/sampler.txt; exit 1; }
if grep -q FAIL build/card/sampler.txt; then grep FAIL build/card/sampler.txt; exit 1; fi
grep -c "  ok" build/card/sampler.txt | sed "s/^/sampler.xy: /; s/$/ checks ok/"
# AUDITION: the file a turn stops on heard from the card (tests/card/audition.xy)
"$PY" tests/card/make_image.py build/gen/card.img
app/build/host/loom-card_host tests/card/audition.xy build/card > build/card/audition.txt 2>&1 || { cat build/card/audition.txt; exit 1; }
if grep -q FAIL build/card/audition.txt; then grep FAIL build/card/audition.txt; exit 1; fi
grep -c "  ok" build/card/audition.txt | sed "s/^/audition.xy: /; s/$/ checks ok/"
"$PY" tests/card/check_audio.py build/card --audition
"$PY" tests/card/make_image.py build/gen/card.img   # (a fresh card: the factory samples not loaded yet)
app/build/host/loom-card_host tests/card/audition_kit.xy build/card > build/card/audition_kit.txt 2>&1 || { cat build/card/audition_kit.txt; exit 1; }
if grep -q FAIL build/card/audition_kit.txt; then grep FAIL build/card/audition_kit.txt; exit 1; fi
"$PY" tests/host/audition_same.py build/card
# the page's packer (csp.js) against the FM-1's, byte for byte: the simulator packs, node compares (tests/card/pack.xy)
"$PY" tests/card/make_image.py build/gen/card.img
app/build/host/loom-card_host tests/card/pack.xy build/card > build/card/pack.txt 2>&1 || { cat build/card/pack.txt; exit 1; }
rm -rf build/csp/pack build/csp/wav && mkdir -p build/csp/pack build/csp/wav
mcopy -n -i build/gen/card.img "::/FM1/FM-1_16/PACK/*" build/csp/pack/
for f in pad tone24 float loop blip marked; do mcopy -n -i build/gen/card.img ::/samples/$f.wav build/csp/wav/; done
# (and each packed file as the FM-1 decodes it, card.c cs_read: the page's decoder must give the same)
mkdir -p build/csp/pcm && : > build/csp/pcm.xy && echo "sd build/gen/card.img" >> build/csp/pcm.xy && echo "cardcheck" >> build/csp/pcm.xy
for f in build/csp/pack/*.CSP; do b=$(basename "$f"); echo "cardpcm /FM1/FM-1_16/PACK/$b build/csp/pcm/${b%_*}.raw" >> build/csp/pcm.xy; done
app/build/host/loom-card_host build/csp/pcm.xy build/card > build/card/pcm.txt 2>&1 || { cat build/card/pcm.txt; exit 1; }
if command -v node >/dev/null; then
    node tests/host/csp_test.mjs build/csp > build/card/csp.txt 2>&1 || { cat build/card/csp.txt; exit 1; }
    tail -1 build/card/csp.txt
fi
# the page's instruments: its SFZ reader against the FM-1's (tools/sfz_dump.c over app/sfz.c), its SF2 reader
if command -v node >/dev/null; then
    ${CC:-cc} -O2 -std=c99 -Wall -Iapp -o build/card/sfz_dump tools/sfz_dump.c app/sfz.c
    node tests/host/sfz_js_test.mjs build/card/sfz_dump > build/card/sfzjs.txt 2>&1 || { cat build/card/sfzjs.txt; exit 1; }
    tail -1 build/card/sfzjs.txt
    node tests/host/sf2_test.mjs > build/card/sf2.txt 2>&1 || { cat build/card/sf2.txt; exit 1; }
    grep -c "  ok" build/card/sf2.txt | sed "s/^/sf2.js: /; s/$/ checks ok/"
fi
# a slice track an octave up, retriggered every step, with the FM-1's costs: no note starts dry (tests/card/pitched.xy)
"$PY" tests/card/make_image.py build/gen/card.img
FM1B_HOST_LOOP_MS=30 FM1B_HOST_SD_CMD_US=1000 FM1B_HOST_SD_SECTOR_US=500 FM1B_HOST_ERASE_US=40000 FM1B_HOST_SD_OPEN_US=3000 \
FM1B_HOST_SD_BLOCK_US=500 FM1B_HOST_SD_LEND=1 app/build/host/loom-card_host tests/card/pitched.xy build/card > build/card/pitched.txt 2>&1 \
    || { cat build/card/pitched.txt; exit 1; }
if grep -q FAIL build/card/pitched.txt; then grep FAIL build/card/pitched.txt; exit 1; fi
grep -c "  ok" build/card/pitched.txt | sed "s/^/pitched.xy: /; s/$/ checks ok/"
# the card's budget: seven stereo voices stream, the oldest cut short past it (tests/card/cap.xy)
"$PY" tests/card/make_image.py build/gen/card.img
app/build/host/loom-card_host tests/card/cap.xy build/card > build/card/cap.txt 2>&1 || { cat build/card/cap.txt; exit 1; }
if grep -q FAIL build/card/cap.txt; then grep FAIL build/card/cap.txt; exit 1; fi
grep -c "  ok" build/card/cap.txt | sed "s/^/cap.xy: /; s/$/ checks ok/"
# the cache's room in pieces, compacted: a long file's 31 slice starts all kept (tests/card/frag.xy)
"$PY" tests/card/make_image.py build/gen/card.img
"$PY" -c "import sys; sys.path[:0] = ['tests/card']; import make_image
make_image.wav('build/card/long10.wav', 44100, 2, 16, 441000, (220.0, 330.0))"
app/build/host/loom-card_host tests/card/frag.xy build/card > build/card/frag.txt 2>&1 || { cat build/card/frag.txt; exit 1; }
if grep -q FAIL build/card/frag.txt; then grep FAIL build/card/frag.txt; exit 1; fi
grep -c "  ok" build/card/frag.txt | sed "s/^/frag.xy: /; s/$/ checks ok/"
# a WAV scattered over the card plays as the same one in one piece (tests/card/scatter.xy)
for k in whole pieces; do
    "$PY" tests/card/make_image.py build/gen/card.img
    [ $k = whole ] || "$PY" -c "import sys; sys.path[:0] = ['tests/card']; import make_image
assert make_image.scatter('build/gen/card.img', b'PAD     WAV', 32) > 12"
    app/build/host/loom-card_host tests/card/scatter.xy build/card > build/card/scatter.txt 2>&1 || { cat build/card/scatter.txt; exit 1; }
    if grep -q FAIL build/card/scatter.txt; then grep FAIL build/card/scatter.txt; exit 1; fi
    mv build/card/scatter.wav build/card/scatter_$k.wav
done
cmp build/card/scatter_whole.wav build/card/scatter_pieces.wav
grep -c "  ok" build/card/scatter.txt | sed "s/^/scatter.xy: /; s/$/ checks ok/"
# four long files in 16 slices each: every slice start kept, at one length (tests/card/fair.xy)
"$PY" tests/card/make_image.py build/gen/card.img
"$PY" -c "import sys; sys.path[:0] = ['tests/card']; import make_image
for i in range(4): make_image.wav('build/card/long%d.wav' % (i + 1), 44100, 2, 16, 330000 + 9000 * i, (200.0 + 20 * i, 330.0))"
app/build/host/loom-card_host tests/card/fair.xy build/card > build/card/fair.txt 2>&1 || { cat build/card/fair.txt; exit 1; }
if grep -q FAIL build/card/fair.txt; then grep FAIL build/card/fair.txt; exit 1; fi
grep -c "  ok" build/card/fair.txt | sed "s/^/fair.xy: /; s/$/ checks ok/"
# the multisample engine: an .sfz's regions as lean card numbers, each note its region at its pitch (tests/card/multi.xy)
"$PY" tests/card/make_image.py build/gen/card.img --multi
app/build/host/loom-card_host tests/card/multi.xy build/card > build/card/multi.txt 2>&1 || { cat build/card/multi.txt; exit 1; }
if grep -q FAIL build/card/multi.txt; then grep FAIL build/card/multi.txt; exit 1; fi
grep -c "  ok" build/card/multi.txt | sed "s/^/multi.xy: /; s/$/ checks ok/"
"$PY" tests/card/check_multi.py build/card
# region kinds: round robins, an offset, a release region, velocity layers too many to keep (tests/card/multi2.xy)
"$PY" tests/card/make_image.py build/gen/card.img --multi2
app/build/host/loom-card_host tests/card/multi2.xy build/card > build/card/multi2.txt 2>&1 || { cat build/card/multi2.txt; exit 1; }
if grep -q FAIL build/card/multi2.txt; then grep FAIL build/card/multi2.txt; exit 1; fi
grep -c "  ok" build/card/multi2.txt | sed "s/^/multi2.xy: /; s/$/ checks ok/"
"$PY" tests/card/check_multi2.py build/card
# the card samples page in Chrome against this simulator (skipped without Playwright)
if command -v node >/dev/null; then
    node tests/host/card_samples_page.mjs app/build/host/loom-card_host "$PY" > build/card/page.txt 2>&1 || { cat build/card/page.txt; exit 1; }
    tail -1 build/card/page.txt
fi
echo "card: ok"
