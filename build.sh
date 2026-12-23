#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build LOOM-8 with fm1-base (base/, a git submodule) (see BUILDING.md).
#   ./build.sh [--card] [--dev] [--release X.Y] [--host | --web]   (--card: the card build, docs/card/STREAMING.md)   (--web: fm1-base's emulator page, app/web/emu/ its LOOM-8 bits)
#   --dev: a development build, no Bluetooth and the screen mirrored over USB (its RAM: Bluetooth's), NAME-usb.fwsc
#   JIELI_TOOLCHAIN  JieLi Linux toolchain (default: ~/.jieli/toolchain)
#   AC79_SDK         JieLi AC79 SDK checkout (default: ~/fw-AC79_AIoT_SDK)
#   PYTHON           a Python with Pillow (and libraqm, for the fonts; on macOS Homebrew's)
set -e
case $0 in */*) cd -- "${0%/*}";; esac      # (the repository: this script's folder, wherever it is called from)
: "${JIELI_TOOLCHAIN:=$HOME/.jieli/toolchain}" "${AC79_SDK:=$HOME/fw-AC79_AIoT_SDK}"
# ld.lld (the open toolchain, fm1.toml): strings that end another share its bytes (-O2), and functions of the same code
# are kept once (--icf=safe: never one whose address is taken, -faddrsig's tables). 3.7 KB of flash (2026-12-04)
# the machine outliner (-mllvm -enable-machine-outliner): runs of instructions repeated by cold/main-loop code kept
# once across unity.o and o2/*.o (tools/size_fns.py marks ISR-reachable, RAM, and hot -O2 DSP functions nooutline)
# FM_COPEX: sines, exp, log and square roots by the CPU's copex instruction (base/include/fastmath.h): 10 KB of flash,
# 800 B of RAM and 1 point of load less (2026-12-22, the SD build)
: "${FM1B_OPEN_LDFLAGS=-O2 --icf=safe}" "${FM1B_OPEN_CFLAGS=-faddrsig -mllvm -enable-machine-outliner -DFM_COPEX=1}"
export JIELI_TOOLCHAIN AC79_SDK FM1B_OPEN_LDFLAGS FM1B_OPEN_CFLAGS
PY="${PYTHON:-python3}"
# a release leaves the diagnostics out (app/diag.h LOOM_DIAG; tools/gen_build.py), DEVTEST keeps them
LOOM_RELEASE=0; prev=
for x in "$@"; do
    if [ "$prev" = --release ]; then case $x in [Dd][Ee][Vv]*) ;; *) LOOM_RELEASE=1;; esac; fi
    prev=$x
done
export LOOM_RELEASE
[ -f base/tools/build.py ] || { echo "build.sh: no fm1-base in base/ (git submodule update --init --recursive)"; exit 1; }
"$PY" -c 'import PIL' 2>/dev/null || { echo "build.sh: $PY has no Pillow (pip3 install Pillow)"; exit 1; }
case " $* " in                              # --dev: no Bluetooth, the screen mirrored (fm1-base's web/mirror/)
    *" --dev "*)
        FM1B_MIRROR=1; export FM1B_MIRROR
        args=; for x in "$@"; do [ "$x" = --dev ] && x=--no-ble; args="$args $x"; done
        set -- $args;;
esac
case " $* " in                              # --card: the card build (tools/card_conf.py: loom-card.fwsc, the SD card)
    *" --card "*)
        LOOM_CARD=1; export LOOM_CARD
        args=; for x in "$@"; do [ "$x" = --card ] || args="$args $x"; done
        set -- $args
        # (fm1-base writes the repository's firmware.json from every build: the standard build's stays; the card
        # build's own is app/build/firmware.json)
        cp firmware.json build-card-firmware.json.keep
        rc=0; "$PY" base/tools/build.py app "$@" || rc=$?
        mv build-card-firmware.json.keep firmware.json
        exit $rc;;
esac
case " $* " in
    *" --web "*)                            # the emulator: fm1-base's page with LOOM-8's bits (tools/emu_page.py)
        "$PY" base/tools/build.py app "$@"
        exec "$PY" tools/emu_page.py;;
esac
exec "$PY" base/tools/build.py app "$@"
