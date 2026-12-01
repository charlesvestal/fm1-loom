#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The user bank's builder (tools/sampleio.py user_bank, tools/loom_samples.py build): the layout over the three
windows (each sample's checkpoints in one window, its ADPCM read back across a seam exactly as encoded), the rates
(each sample's own, auto choosing the highest that fits), the bounds (a bank larger than the windows refused, 33
samples refused), and an update record's mark kept out of the extra windows.
  tests/host/bank_test.py           (tests/run_tests.sh runs it)"""
import math
import struct
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import sampleio as sio  # noqa: E402
import loom_samples as ls  # noqa: E402

bad = 0


def check(what, ok):
    global bad
    print(f"{what:<88} {'ok' if ok else 'FAIL'}")
    bad += not ok


def tone(n, hz, rate, amp=20000):
    return [int(amp * math.sin(2 * math.pi * hz * i / rate)) for i in range(n)]


def entries(img):
    """the header as the firmware reads it (dsp/sample.c smp_user_scan)"""
    magic, ver, cnt, flags, ln, crc, size = struct.unpack_from("<IHBBIII", img, 0)
    out = []
    for i in range(cnt):
        e = struct.unpack_from("<12sIIIIIBBBBHH", img, sio.ENT0 + i * sio.ENT)
        out.append(dict(name=e[0].rstrip(b"\0").decode(), adp=e[1], ck=e[2], n=e[3], ls=e[4], le=e[5], root=e[6],
                        bars=e[8], rate=e[10]))
    return dict(magic=magic, ver=ver, cnt=cnt, len=ln, crc=crc, size=size), out


def window_end(v):
    r = sio.region_of(v)
    return sio.region_starts()[r] + sio.REGIONS[r][1]


# ---- a bank over the windows: the first sample long enough to run into the second window
rate = 22050
a = tone(210000, 440, rate)                         # 109 KB: past the first window's 106 KB of data
b = tone(30000, 220, 16000)
c = tone(5000, 880, 11025)
img = sio.user_bank([("long", a, 69, None, 0, rate), ("mid", b, 57, None, 0, 16000), ("short", c, 81, (100, 4000), 2,
                                                                                         11025)])
h, es = entries(img)
check("header: magic, version 3, 3 samples, made for 200 KB, CRC of the data",
      h["magic"] == sio.BANK_MAGIC and h["ver"] == 3 and h["cnt"] == 3 and h["size"] == sio.BANK_SIZE == 204800 and
      h["len"] == len(img) - sio.BANK_HDR and h["crc"] == (__import__("zlib").crc32(img[sio.BANK_HDR:]) & 0xFFFFFFFF))
check("each sample's rate, root, loop and bars kept",
      [e["rate"] for e in es] == [22050, 16000, 11025] and [e["root"] for e in es] == [69, 57, 81] and
      (es[2]["ls"], es[2]["le"], es[2]["bars"]) == (100, 4000, 2))
ok = all(e["ck"] % 4 == 0 and e["ck"] >= sio.BANK_HDR and
         e["ck"] + 4 * ((e["n"] + sio.BLK - 1) // sio.BLK) <= window_end(e["ck"]) for e in es)
check("every sample's checkpoints in one window, 4-aligned, after the header", ok)
e0 = es[0]
nb = (e0["n"] + 1) // 2
seam = e0["adp"] + nb > window_end(e0["adp"])
check(f"the long one's ADPCM runs on into the second window (from {e0['adp']:#x}, {nb} B)", seam)
adp, ck = sio.ima_encode(a)
check("read back across the seam: the bytes as encoded", bytes(img[e0["adp"]:e0["adp"] + nb]) == adp)
full = img + b"\xFF" * (sio.BANK_SIZE - len(img))
win = [full[v:v + n] for v, (_, n) in zip(sio.region_starts(), sio.REGIONS)]
r0 = sio.region_of(e0["adp"])
room = window_end(e0["adp"]) - e0["adp"]
part1 = win[r0][e0["adp"] - sio.region_starts()[r0]:]
part2 = win[r0 + 1][:nb - room]
check("and through the windows apart (as the FM-1 maps them): the same bytes", part1 + part2 == adp)
check("the flash offsets: virtual 0 at 0xC1000, the second window at 0xE5000, the bank's end at 0xFBFFF",
      sio.flash_of(0) == 0xC1000 and sio.flash_of(sio.region_starts()[1]) == 0xE5000 and
      sio.flash_of(sio.BANK_SIZE - 1) == 0xFBFFF)
dec = sio.ima_decode(img[e0["adp"]:e0["adp"] + nb], 2000)
check("its decode is the encoder's own state", dec == sio.ima_decode(adp, 2000))

# ---- bounds
try:
    sio.user_bank([("big", tone(int(sio.BANK_MAX_DATA / sio.bytes_per_second(11025) * 11025) + 2000, 300, 11025), 60,
                    None, 0, 11025)])
    check("a bank larger than the windows is refused", False)
except ValueError as e:
    check("a bank larger than the windows is refused", str(e).startswith("too long"))
try:
    sio.user_bank([(f"s{i}", tone(100, 300, 22050), 60, None) for i in range(33)])
    check("33 samples are refused", False)
except ValueError:
    check("33 samples are refused", True)
check("32 samples are taken", entries(sio.user_bank([(f"s{i}", tone(100, 300, 22050), 60, None)
                                                     for i in range(32)]))[0]["cnt"] == 32)
try:
    sio.user_bank([("x", tone(100, 300, 22050), 60, None, 0, 60000)])
    check("a rate past 48 kHz is refused", False)
except ValueError:
    check("a rate past 48 kHz is refused", True)
# the biggest that fits, at 22050 Hz (the whole of the first two windows, about 16 s), and the seconds in all
one = int((sio.REGIONS[0][1] - sio.BANK_HDR + sio.REGIONS[1][1]) / sio.bytes_per_second(22050) * 22050) - 2000
img = sio.user_bank([("one", tone(one, 300, 22050), 60, None)])
check(f"one sample of {one / 22050:.1f} s at 22050 Hz fits (two windows)", entries(img)[0]["cnt"] == 1)
secs = {r: sio.BANK_MAX_DATA / sio.bytes_per_second(r) for r in sio.RATES}
check("in all: 34.6 s at 11025, 23.9 at 16000, 17.3 at 22050, 11.9 at 32000",
      [round(secs[r], 1) for r in sio.RATES] == [34.6, 23.9, 17.3, 11.9])

# ---- an update record's mark ("AT" at 0xF06 of a sector of an extra window) kept out: make the layout see one
long = tone(150000, 523, 22050)
img = sio.user_bank([("a", long, 60, None), ("b", long, 60, None)])
marks0 = sio._marks(img, len(img))
v = sio.region_starts()[1] + 0x3000 + sio.REC_MARK
was = bytes(img[v:v + 2])
saved = sio._marks


def fake(im, end):                                  # these bytes there count as a mark, as "AT" would
    return [v] if bytes(im[v:v + 2]) == was else []


sio._marks = fake
img2 = sio.user_bank([("a", long, 60, None), ("b", long, 60, None)])
sio._marks = saved
_, e2 = entries(img2)
_, e1 = entries(img)
check(f"no mark in the extra windows of a real bank ({len(marks0)})", not marks0)
check("a mark: the sample under it moved on by 4 bytes, nothing else",
      bytes(img2[v:v + 2]) != was and e2[0] == e1[0] and e2[1]["ck"] in (e1[1]["ck"] + 4, e1[1]["ck"] + 8))

# ---- the tool: rates by spec, auto, the frames of an upload
with tempfile.TemporaryDirectory() as d:
    d = Path(d)

    def wav(name, secs_, rate_=44100):
        p = d / name
        with wave.open(str(p), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(rate_)
            w.writeframes(struct.pack("<%dh" % int(secs_ * rate_), *tone(int(secs_ * rate_), 220, rate_)))
        return str(p)

    small = [wav("a.wav", 1.0), wav("b.wav", 1.5)]
    img = ls.build([small[0] + "%32k", small[1]], quiet=True, factory=False)
    _, es = entries(img)
    check("per sample: %32k, the other auto at 22050 (it fits)", [e["rate"] for e in es] == [32000, 22050])
    check("lengths at those rates (1.0 s, 1.5 s)", abs(es[0]["n"] - 32000) < 40 and abs(es[1]["n"] - 33075) < 40)
    big = [wav(f"l{i}.wav", 5.5) for i in range(4)]    # 22 s: too long at 22050 (17.3 s), fits at 16000 (23.9)
    img = ls.build(big, quiet=True, factory=False)
    check("auto: 22 s of sound at 16000 Hz (not 22050)", {e["rate"] for e in entries(img)[1]} == {16000})
    img = ls.build(big[:2], rate=11025, quiet=True, factory=False)
    check("--rate 11025 for all", {e["rate"] for e in entries(img)[1]} == {11025})
    try:
        ls.build(big * 2, quiet=True, factory=False)
        check("44 s is refused, even at 11025 Hz", False)
    except ValueError as e:
        check("44 s is refused, even at 11025 Hz", str(e).startswith("too long"))
    img = ls.build(small, quiet=True, factory=False)
    fr = list(ls.frames(img))
    pages = [f for f in fr if f[0] == 12]
    check(f"an upload: begin, {len(pages)} pages from 2048, {ls.NPART} header parts, end",
          fr[0][0] == 11 and fr[-1][0] == 13 and [f[0] for f in fr].count(16) == ls.NPART == 6 and
          pages[0][3] == sio.BANK_HDR and pages[-1][3] + 256 >= len(img))
    # the header's parts, unpacked, are the header
    out = bytearray()
    for f in fr:
        if f[0] == 16:
            body, i = f[1][2:], 0
            while i < len(body):
                m, g = body[i], body[i + 1:i + 8]
                out += bytes(x | ((m >> j) & 1) << 7 for j, x in enumerate(g))
                i += 1 + len(g)
    check("the header's parts carry the header", bytes(out[:sio.ENT0 + 2 * sio.ENT]) == img[:sio.ENT0 + 2 * sio.ENT])

# a version 2 bank (a checkpoint every 64 samples, before 0.8) read back: kept as version 3 (every 128), its checkpoints
# every other one of the old (the same decoder states: none lost), the ADPCM as it was
smps = [("a", tone(5000, 220, 22050), 60, None), ("b", tone(777, 440, 16000), 64, (100, 700), 0, 16000)]
blk, ver = sio.BLK, sio.BANK_VER
sio.BLK, sio.BANK_VER = sio.BLK_V2, 2
try:
    v2 = sio.user_bank(smps)
finally:
    sio.BLK, sio.BANK_VER = blk, ver
kept = sio.stored_of(v2)
v3 = sio.user_bank(kept)
fresh = sio.user_bank(smps)
check("a version 2 bank, rebuilt: the version 3 bank of the same samples, byte for byte",
      struct.unpack_from("<H", v2, 4)[0] == 2 and v3 == fresh)
check("a checkpoint every 128 samples: 0.53 bytes a sample, not 0.56", abs(sio.bytes_per_second(1) - 0.53125) < 1e-9)

# ---- a sample's own slice points: byte 35 and the starts just before the checkpoints
# (the firmware's reader: dsp/sample.c cuts_ok, smp_cut_at)
cuts2, cuts5 = [0, 30000], [0, 8192, 24576, 32768, 49152]
cuts32 = [k * 2048 for k in range(32)]
c_long, c_odd = tone(210000, 440, 22050), tone(30000, 220, 16000)
c_two, c_none = tone(5000, 880, 11025), tone(3000, 330, 11025)
smps = [("long", c_long, 60, None, 1, 22050, 0, cuts32), ("odd", c_odd, 60, None, 0, 16000, 0, cuts5),
        ("two", c_two, 60, None, 0, 11025, 0, cuts2), ("none", c_none, 60, None, 0, 11025)]
img = sio.user_bank(smps)
h, es = entries(img)
check("the long sample runs across the two windows (its ADPCM starts in the first, ends in the second)",
      sio.region_of(es[0]["adp"]) == 0 and sio.region_of(es[0]["adp"] + (es[0]["n"] + 1) // 2 - 1) == 1)
for k, cu in enumerate((cuts32, cuts5, cuts2, [])):
    tb = sio.cut_bytes(len(cu))
    ck = es[k]["ck"]
    got = list(struct.unpack_from(f"<{len(cu)}H", img, ck - tb)) if cu else []
    check(f"{es[k]['name']}: {len(cu)} slices in byte 35, the starts before the checkpoints, in one window",
          img[sio.ENT0 + k * sio.ENT + 35] == len(cu) and got == cu and ck % 4 == 0 and
          (not cu or (sio.region_of(ck - tb) == sio.region_of(ck) and ck - tb >= sio.BANK_HDR)))
check("odd counts are padded with zeros to 4 bytes (5 slices: 12 bytes, the last 2 zero)",
      sio.cut_bytes(5) == 12 and img[es[1]["ck"] - 2:es[1]["ck"]] == b"\0\0")
check("the data's CRC covers the starts", h["crc"] == (__import__("zlib").crc32(img[sio.BANK_HDR:]) & 0xFFFFFFFF))
check("read back and built again: the same image", sio.user_bank(sio.stored_of(img)) == img)
check("read back: the points, and none for the sample without",
      [t[7] for t in sio.stored_of(img)] == [cuts32, cuts5, cuts2, None])
check("no points: the same bytes however it is said (absent, None, empty)",
      sio.user_bank([smps[3][:6]]) == sio.user_bank([smps[3][:6] + (0, None)]) ==
      sio.user_bank([smps[3][:6] + (0, [])]))
# the starts and the checkpoints move together when they would not fit at a window's end
win1 = sio.region_starts()[1]
want = win1 - 8 - sio.BANK_HDR
lead_n = next(n for n in range(want, 2 * want) if sio.sample_bytes(n) == want)
lead = sio.Stored(lead_n, b"\0" * ((lead_n + sio.BLK - 1) // sio.BLK * 4), b"\0" * ((lead_n + 1) // 2))
t = sio.user_bank([("lead", lead, 60, None, 0, 22050), ("two", c_two, 60, None, 0, 11025, 0, cuts2)])
_, e2 = entries(t)
check("the starts and the checkpoints move together: the lead ends 8 bytes before the window, the sample starts in it",
      e2[0]["ck"] + sio.sample_bytes(lead_n) == win1 - 8 and e2[1]["ck"] - 4 == win1 and
      list(struct.unpack_from("<2H", t, win1)) == cuts2)
# a version 2 bank's byte 35, and a wavetable's, are ignored
v2img = bytearray(v2)
v2img[sio.ENT0 + 35] = 5
check("a version 2 bank's byte 35 is ignored", all(t[7] is None for t in sio.stored_of(bytes(v2img))))
wt = sio.user_bank([("tone", c_none, 60, None), ("table", bytes(range(256)) * 4, 60, None, 0, sio.RATE, sio.E_WT, cuts2)])
check("a wavetable has no points: byte 35 is 0", wt[sio.ENT0 + sio.ENT + 35] == 0 and sio.stored_of(wt)[1][7] is None)
wt2 = bytearray(wt)
wt2[sio.ENT0 + sio.ENT + 35] = 5
check("a wavetable's byte 35 is ignored when read", sio.stored_of(bytes(wt2))[1][7] is None)
# points that are not valid: an error naming the sample
for what, bad_cuts in (("one", [0]), ("33", [k * 1900 for k in range(33)]), ("first not 0", [4, 30000]),
                       ("out of order", [0, 40000, 30000]), ("too close", [0, 30000, 30001]),
                       ("a last slice of 38", [0, 65536 - 500]), ("not whole", [0, 3000.5]),
                       ("past 65535", [0, 65536])):
    try:
        sio.user_bank([("wrong", c_two, 60, None, 0, 11025, 0, bad_cuts)])
        check(f"bad points refused ({what})", False)
    except ValueError as e:
        check(f"bad points refused, the sample named ({what})", "wrong" in str(e))
check("slices of exactly 64 samples are fine (5000 samples), 63 are not",
      sio.cuts_valid([0, 64 * 65536 // 5000 + 1], 5000) and not sio.cuts_valid([0, 64 * 65536 // 5000 - 2], 5000))
# a bank read from the FM-1 whose points the firmware would leave out: dropped when read, nothing thrown
ck1 = es[1]["ck"] - sio.cut_bytes(5)
for what, edit in (("count 1", lambda b: b.__setitem__(sio.ENT0 + sio.ENT + 35, 1)),
                   ("count 33", lambda b: b.__setitem__(sio.ENT0 + sio.ENT + 35, 33)),
                   ("first not 0", lambda b: b.__setitem__(ck1, 7)),
                   ("too close", lambda b: struct.pack_into("<H", b, ck1 + 2, 1)),
                   ("out of order", lambda b: struct.pack_into("<H", b, ck1 + 4, 100))):
    b = bytearray(img)
    edit(b)
    st = sio.stored_of(bytes(b))
    check(f"read with bad points ({what}): dropped, the rest and this one's audio kept",
          st[1][7] is None and st[0][7] == cuts32 and st[2][7] == cuts2 and st[1][1].adp == sio.stored_of(img)[1][1].adp)
# points in the window before their checkpoints': the firmware leaves them out (cuts_ok: room > tb), so does the reader
b = bytearray(img)
struct.pack_into("<I", b, sio.ENT0 + sio.ENT + 16, win1)           # the checkpoints at the window's very start: the 12 bytes before are in the first
check("read: starts in another window than their checkpoints are dropped", sio.stored_of(bytes(b))[1][7] is None)
# a sample made smaller keeps its points; one whose slices would get too short stays at its rate
small = ls.at_rate_stored(sio.stored_of(img)[1], 11025)
check("made smaller: the points kept, the rate changed", small[5] == 11025 and list(small[7]) == cuts5)
def lengths_right():
    return all(len(sio.resample([float(i % 97) for i in range(n)], sr, to)) == sio.resampled_length(n, sr, to)
               for n in list(range(2, 400, 7)) + list(range(400, 4000, 40))
               for sr, to in ((22050, 16000), (22050, 11025), (32000, 11025), (16000, 11025), (48000, 11025)))


check("the resampled length is the resampler's own, short samples too: 5 rate pairs, 150 lengths each", lengths_right())
had = {k: sys.modules.pop(k) for k in list(sys.modules) if k == "numpy"}
sys.modules["numpy"] = None                        # (an import of it fails, as where it isn't installed)
check("... and the resampler's without numpy", lengths_right())
del sys.modules["numpy"]
sys.modules.update(had)


def edge(n0, rate, cu):
    return ls.Factory(("edge", sio.Stored(n0, b"\0" * (-(-n0 // sio.BLK) * 4), b"\0" * ((n0 + 1) // 2)), 60, None, 0,
                       rate, 0, cu))


filler = [ls.Factory(sio.stored_of(img)[2])]
tried = made = held = wrong = 0
for n0 in range(5000, 5040):                       # the boundary: a slice of 64 samples at 16000 Hz, give or take
    n1 = sio.resampled_length(n0, 22050, 16000)
    for k in range(-3, 4):
        cu = [0, 65536 * 64 // n1 + k]
        if not sio.cuts_valid(cu, n0):
            continue
        tried += 1
        r = ls.make_room([edge(n0, 22050, cu)] + filler, 22050)
        if not r:                                  # (nothing could be made smaller: it stays, and the call says so)
            held += 1
            continue
        got = [t for t in sio.stored_of(r[0]) if t[0] == "edge"][0]
        made += got[5] == 16000
        held += got[5] == 22050
        wrong += got[5] != 22050 and not (got[7] and sio.cuts_valid(got[7], got[1].n))
check(f"make_room at the length boundary ({tried} cases, {made} made smaller, {held} held back): never an error, "
      "the points valid", tried > 100 and made > 10 and held > 10 and not wrong)
# the mark: "AT" (0x41 0x54, a u16 of 0x5441) at bytes 0xF06..0xF07 of a sector of the second window. Put a sample's
# second start there: its points begin 2 bytes before (0xF04 is 4-aligned)
mark_v = win1 + 0x2000 + sio.REC_MARK
lead_bytes = mark_v - 2 - sio.BANK_HDR
lead_n = next(n for n in range(lead_bytes, 2 * lead_bytes) if sio.sample_bytes(n) == lead_bytes)
lead = sio.Stored(lead_n, b"\0" * ((lead_n + sio.BLK - 1) // sio.BLK * 4), b"\0" * ((lead_n + 1) // 2))
markers = [("lead", lead, 60, None, 0, 22050), ("mark", c_two, 60, None, 0, 11025, 0, [0, 0x5441])]
real_marks = sio._marks
sio._marks = lambda im, end: []                    # the layout as it falls with no search for marks: no padding
try:
    raw = sio.user_bank(markers)
finally:
    sio._marks = real_marks
_, er = entries(raw)
check("without the padding the starts' second one lies on the mark: \"AT\" is in the image there",
      er[1]["ck"] - 4 == mark_v - 2 and raw[mark_v:mark_v + 2] == b"AT" and sio._marks(raw, len(raw)) == [mark_v])
t = sio.user_bank(markers)
_, em = entries(t)
check("with it: the sample moved on by 4 bytes, starts and checkpoints with it, no mark left, the lead as it was",
      em[1]["ck"] == er[1]["ck"] + 4 and not sio._marks(t, len(t)) and em[0] == er[0] and
      list(struct.unpack_from("<2H", t, em[1]["ck"] - 4)) == [0, 0x5441])
check("... read back and built again: the same image", sio.user_bank(sio.stored_of(t)) == t)

print("bank tool:", "all ok" if not bad else f"{bad} FAILED")
sys.exit(1 if bad else 0)
