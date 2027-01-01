#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""keep_image.py BACKUP DIR: for openslot.xy. DIR/keep.loom8: BACKUP with every object left out (base/device/backup.c
BU_LEFT), a restore that changes nothing, as the iOS app's; DIR/bad: DIR/S16K1 damaged."""
import struct, sys, zlib
d, out = open(sys.argv[1], "rb").read(), sys.argv[2]
n, at, o = struct.unpack_from("<H", d, 6)[0], 16, d[:16]
for _ in range(n):
    i, l = struct.unpack_from("<HH", d, at)
    at += 8 + (0 if l == 0xFFFF else l)
    o += struct.pack("<HHI", i, 0xFFFF, 0)
open(out + "/keep.loom8", "wb").write(o + struct.pack("<I", zlib.crc32(o)))
b = bytearray(open(out + "/S16K1", "rb").read())
b[-1] ^= 1
open(out + "/bad", "wb").write(b)
