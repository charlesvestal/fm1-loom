#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tests/card/card.xy's recordings: the stereo card samples sound for as long as they are held, steadily (no gap), both
channels at their own pitch (the file's 440 / 660 Hz: a ratio of 3 / 2 whatever the note).
   tests/card/check_audio.py DIR [--factory: factory.xy's only]"""
import sys, wave
import numpy as np

def check(path, t0, t1):
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float) / 32768
    seg = x[int(t0 * r):int(t1 * r)]
    e = np.sqrt((seg[:len(seg) // 256 * 256, 0].reshape(-1, 256) ** 2).mean(1))
    db = 20 * np.log10(e + 1e-9)
    spread = db.max() - db.min()
    f = []
    for c in range(2):
        s = seg[:8192, c]
        k = np.argmax(abs(np.fft.rfft(s * np.hanning(len(s)))))
        f.append(k * r / len(s))
    ratio = f[1] / f[0] if f[0] else 0
    ok = spread < 3.0 and db.min() > -60 and abs(ratio - 1.5) < 0.02
    print('%s %s: %.1f .. %.1f s level %.1f .. %.1f dB, L %.1f Hz R %.1f Hz (ratio %.3f)' %
          ('  ok' if ok else 'FAIL', path, t0, t1, db.min(), db.max(), f[0], f[1], ratio))
    return ok

def level(path, t0, t1, blk=256):
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(float) / 32768
    seg = x[int(t0 * r):int(t1 * r)].sum(1)
    e = np.sqrt((seg[:len(seg) // blk * blk].reshape(-1, blk) ** 2).mean(1))
    return 20 * np.log10(e + 1e-9)

def backward(path, t1):
    # reverse / ping-pong: sounds within 30 ms of the key, then as forwards (check: steady, each channel at its pitch)
    early = level(path, 0.0, 0.03)
    ok = early.max() > -60
    print('%s %s: start %.1f dB (backwards)' % ('  ok' if ok else 'FAIL', path, early.max()))
    return check(path, 0.05, t1) & ok

def kit(path, whole):
    # the hit sounds from 0.1 to 0.7 s steadily (kept whole, or streamed), or only at its start (its start alone: 25 dB
    # down after, the key's sends ringing)
    early, late = level(path, 0.0, 0.03), level(path, 0.1, 0.7)
    ok = early.max() > -60 and ((late.min() > -60 and late.max() - late.min() < 3.0) if whole else late.max() < early.max() - 25)
    print('%s %s: start %.1f dB, 0.1 .. 0.7 s %.1f .. %.1f dB (%s)' % ('  ok' if ok else 'FAIL', path, early.max(),
          late.min(), late.max(), 'to its end' if whole else 'its start alone'))
    return ok

def kit_from(path):
    # the hit from halfway in: it sounds at once and steadily to its end (0.4 s left)
    early, late = level(path, 0.0, 0.03), level(path, 0.05, 0.35)
    ok = early.max() > -60 and late.min() > -60 and late.max() - late.min() < 3.0
    print('%s %s: start %.1f dB, 0.05 .. 0.35 s %.1f .. %.1f dB (from halfway in)' % ('  ok' if ok else 'FAIL', path,
          early.max(), late.min(), late.max()))
    return ok

d = sys.argv[1]
if sys.argv[2:] == ['--factory']:          # (factory.xy's: the piano row from its file, held 1.5 s: sounding throughout,
    lv = level(d + '/card_factory.wav', 0.05, 1.4)   # past its loop's start at 0.95 s)
    ok = lv.min() > -60
    print('%s %s: 0.05 .. 1.4 s level %.1f .. %.1f dB' % ('  ok' if ok else 'FAIL', d + '/card_factory.wav', lv.min(), lv.max()))
    sys.exit(0 if ok else 1)
if sys.argv[2:] == ['--same']:             # (audition's on a kit key: aud_kit1.wav and aud_kit2.wav the same, from their
    def sound(p):                          # first sample on, and sounding)
        w = wave.open(p)
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()).astype(int)
        return x[np.argmax(abs(x).max(1) > 0):]
    a, b = sound(d + '/aud_kit1.wav'), sound(d + '/aud_kit2.wav')
    n = min(len(a), len(b))
    ok = n > 22050 and abs(a).max() > 300 and (a[:n] == b[:n]).all()
    print('%s %s: a kit key\'s preview the plain sample, whatever its settings (peak %d)' % ('  ok' if ok else 'FAIL', d, abs(a).max()))
    sys.exit(0 if ok else 1)
if sys.argv[2:] == ['--audition']:         # (audition.xy's: pad.wav, 3 s, from 0.15 s after the turn, to its end)
    p = d + '/card_aud.wav'
    lv = level(p, 0, 3.6)
    a, b = np.argmax(lv > -60) * 256 / 44100, (len(lv) - np.argmax(lv[::-1] > -60)) * 256 / 44100
    ok = check(p, 0.5, 2.9) and 0.14 < a < 0.3 and abs(b - a - 3.0) < 0.03
    print('%s %s: from %.2f to %.2f s' % ('  ok' if ok else 'FAIL', p, a, b))
    sys.exit(0 if ok else 1)
ok = check(d + '/card_pad.wav', 0.1, 2.9) & check(d + '/card_loop.wav', 0.1, 2.0) & check(d + '/card_dd4.wav', 0.1, 2.9)
ok &= backward(d + '/card_rev.wav', 1.9) & backward(d + '/card_pp.wav', 3.9)
ok &= kit(d + '/card_kit.wav', True) & kit(d + '/card_kit16.wav', True) & kit_from(d + '/card_kit16b.wav')

def slices(path, t1):
    # one slice after another from the first press to t1: no gap where one starts (within 10 dB of the loudest: where
    # two slices overlap, the test's pure tones add or cancel by where the cuts fall, up to 4 dB either way, and the
    # cuts move a few frames with the sample's packed copy; a gap is silence, far lower)
    lv = level(path, 0.02, t1)
    ok = lv.max() > -60 and lv.min() > lv.max() - 10.0
    print('%s %s: 0.02 .. %.1f s level %.1f .. %.1f dB' % ('  ok' if ok else 'FAIL', path, t1, lv.min(), lv.max()))
    return ok

ok &= slices(d + '/card_slices.wav', 1.75)

def tulle(path):
    # grains from the middle of a 3 s file, all from the card: sounding throughout, no hole (within 10 dB, over 46 ms: a
    # cloud's own gaps are shorter)
    lv = level(path, 0.15, 1.9, 2048)
    ok = lv.max() > -50 and lv.min() > lv.max() - 10.0
    print('%s %s: 0.15 .. 1.9 s level %.1f .. %.1f dB' % ('  ok' if ok else 'FAIL', path, lv.min(), lv.max()))
    return ok

ok &= tulle(d + '/card_tulle.wav')

def high(path, fl, t1):
    # a note played from a copy at a lower rate: at its pitch (the file's 440 Hz times the note's ratio, within 1.5 %),
    # both channels a fifth apart, steady from 0.05 s to t1 (the 3 s file played 2.7 or 4.5 times as fast: 1.1 or
    # 0.67 s)
    w = wave.open(path)
    r = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2).astype(float) / 32768
    s = x[int(0.1 * r):int(0.1 * r) + 8192, 0]
    f = np.argmax(abs(np.fft.rfft(s * np.hanning(len(s))))) * r / len(s)
    good = check(path, 0.05, t1) and abs(f / fl - 1) < 0.015
    print('%s %s: L %.1f Hz (want %.1f)' % ('  ok' if good else 'FAIL', path, f, fl))
    return good

ok &= high(d + '/card_half.wav', 296.1 * 4, 1.0) & high(d + '/card_quarter.wav', 296.1 * 4 * 2 ** (9 / 12), 0.6)
def shared(path):
    # one card sample on five tracks at once: sounding from the first hit to the last slice (1.2 s), no hole (within
    # 12 dB over 46 ms: the slices' changes dip a little)
    lv = level(path, 0.02, 1.2, 2048)
    ok = lv.max() > -50 and lv.min() > lv.max() - 12.0
    print('%s %s: 0.02 .. 1.2 s level %.1f .. %.1f dB' % ('  ok' if ok else 'FAIL', path, lv.min(), lv.max()))
    return ok

ok &= shared(d + '/card_shared.wav')

def panic(path):
    # SEL + PLAY at 0.2 s: sounding before, 40 dB down from 0.25 s on (the effects' tails aside: none here)
    before, after = level(path, 0.05, 0.19), level(path, 0.25, 0.45)
    ok = before.min() > -60 and after.max() < before.min() - 40
    print('%s %s: before %.1f .. %.1f dB, after %.1f dB at most' % ('  ok' if ok else 'FAIL', path, before.min(),
          before.max(), after.max()))
    return ok

ok &= panic(d + '/card_panic.wav')

def outline(path, flat):
    # the sample page's waveform of a card sample: drawn to its end from the outline kept with its copies (the right
    # half's wave as tall as the left's), not flat past its start in flash (card_engine.png: before the copies)
    from PIL import Image
    im = Image.open(path).convert('RGB')
    def tall(x0, x1):
        n = 0
        for x in range(x0, x1, 4):
            col = [im.getpixel((x, y)) for y in range(66, 126)]
            n += sum(1 for r, g, b in col if r > 200 and g > 160 and b < 120)
        return n / len(range(x0, x1, 4))
    left, right = tall(30, 110), tall(130, 210)
    ok = right < 3 if flat else right > 0.8 * left > 10
    print('%s %s: the wave %.0f px tall on the left, %.0f on the right (%s)' % ('  ok' if ok else 'FAIL', path, left,
          right, 'flat past its start' if flat else 'to its end'))
    return ok

ok &= outline(d + '/card_outline.png', False)
sys.exit(0 if ok else 1)
