# SPDX-License-Identifier: MPL-2.0
# grand's presets: the modal concert grand (synth.h EG_GRAND). knobs: bright, damp (64: the model's ring), hardness
# (the hammer), width. x = (detune, stretch, body, vel): honky-tonk, the upper partials (64: the model's), the
# fundamental, velocity to brightness. At most five grand and lace voices sound at once (lace's slots).
from lib import P

# Its sound in a new project
P("grand hall", "pad", "grand", knobs=dict(bright=58, damp=40, hardness=60, width=100), volume=104,
  amp=(0, 64, 127, 90), sends=(0, 80), x=(6, 64, 64, 40), genres=("lofi", "synthpop"))
P("cp upright", "keys", "grand", knobs=dict(bright=64, damp=64, hardness=80, width=64), volume=110,
  amp=(0, 64, 127, 80), sends=(0, 20), x=(0, 64, 64, 64), genres=("lofi", "synthpop", "house"))
P("house piano", "keys", "grand", knobs=dict(bright=96, damp=72, hardness=110, width=50), volume=112,
  amp=(0, 64, 127, 36), sends=(0, 20), x=(8, 64, 56, 80), genres=("house",))
P("felt piano", "keys", "grand", knobs=dict(bright=36, damp=72, hardness=24, width=60), volume=118,
  amp=(0, 64, 127, 66), sends=(0, 50), x=(0, 64, 80, 30), genres=("lofi",))
P("honky tonk", "keys", "grand", knobs=dict(bright=80, damp=70, hardness=100, width=40), volume=108,
  amp=(0, 64, 127, 68), sends=(0, 15), x=(100, 70, 56, 64), genres=("lofi",))
