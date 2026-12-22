# SPDX-License-Identifier: MPL-2.0
"""Exercise the simulated FX handoff and compare master + eight USB tracks."""
from array import array
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import wave

# Two melodic voices, drums, repeating hits and a lagged effect. The host
# keeps the same voice order for late handoffs as for the normal two-core run.
MUSIC = """step 1 1 1 1 110
step 1 1 5 2 90
preset 2 round_sub knit
notes 2 1 1 3 101 A2
notes 2 1 5 1 97 E3
preset 3 house_stab knit
notes 3 1 1 2 80 A3 C4 E4
notes 3 1 5 2 82 G3 B3 D4
"""


def render(host, mode, cores=1):
    score = f"""wait 450
projnew
bpm 120
param 11 ctype 16
param 11 camt 83
param 12 ctype 18
{MUSIC if mode != 2 else ''}
cores {cores}
c2probe {mode}
wait 150
usbwav bus.wav
tap PLAY
wait 950
usbwavstop
tap PLAY
c2probe 0
expect playing 0
"""
    with TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path / 'probe.xy').write_text(score)
        run = subprocess.run([host, 'probe.xy', '.'], cwd=tmp,
                             env={**os.environ, 'LOOM_LOAD': '0', 'LOOM_WORK': '1'},
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if run.returncode or (mode and f'c2probe {mode}:' not in run.stdout):
            raise AssertionError(run.stdout)
        with wave.open(str(path / 'bus.wav')) as wav:
            assert wav.getnchannels() == 10 and wav.getsampwidth() == 2
            pcm = wav.readframes(wav.getnframes())
        if mode == 2:
            return
        samples = array('h', pcm)
        for ch in range(5):
            assert any(samples[ch::10]), (mode, ch, 'silent')
        return pcm


if __name__ == '__main__':
    host = Path(sys.argv[1]).resolve()
    reference = render(host, 0)
    for mode in (3, 4):                         # pickup before and after c2_late checks the flag
        assert render(host, mode) == reference, ('changed USB data', mode)
    render(host, 2)                            # slot already read, no voices to claim
    single = render(host, 0, cores=0)
    # A missed slot puts the first stretch on core 1. Subsequent stretches
    # can run on core 2 again. T3's three voices round in a different order.
    # Each ten-channel frame must match one of the two reference orders.
    missed = render(host, 1)
    assert len(missed) == len(single) == len(reference)
    for i in range(0, len(missed), 20):
        assert missed[i:i+20] in (single[i:i+20], reference[i:i+20]), ('missed slot', i // 20)
    # Failed worker claimed the whole queue. Re-render it exactly once in its original order.
    assert render(host, 5) == reference, 'failed worker fallback changed the output'
    print('core 2: early, late, missed, empty, failed and single-core handoffs OK')
