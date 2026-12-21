"""Render PandaWindow's eight original cues. Only the Python standard library is required."""
import math
from pathlib import Path
import random
import struct
import sys
import wave

RATE = 48000
ROOT = Path(__file__).resolve().parents[1] / 'resources'
# Index 0 is one tick. Keep a presence band for small phone speakers.
PITCH = (185, 247, 370, 494, 659, 880, 1175, 1480)
DURATION = (.355, .30, .235, .207, .186, .165, .15, .14)
TAU = math.tau


def render(i):
    random_source = random.Random(143 + i)
    f, duration = PITCH[i], DURATION[i]
    tension = (7-i) / 7
    impact = (1., .68, .18, .08, 0., 0., 0., 0.)[i]
    n = round(duration * RATE)
    audio = []
    noise = 0.
    # A tuned bell, two struck-metal overtones and a progressively darker body.
    for j in range(n):
        t = j / RATE
        decay = t / duration
        phase = TAU * f * t
        strike = math.exp(-t * 370)
        noise = .4 * noise + .6 * random_source.uniform(-1, 1)
        bell = math.sin(phase) * math.exp(-4.6 * decay)
        bell += .38 * math.sin(phase * (2.004 + .18 * tension)) * math.exp(-7.1 * decay)
        bell += .20 * math.sin(phase * (3.01 + .53 * tension)) * math.exp(-10.8 * decay)
        bell += .12 * math.sin(phase * 4.86) * math.exp(-16 * decay)
        bell += .24 * tension * math.sin(phase * 1.508) * math.exp(-6 * decay)
        bell += (.16 + .22*tension) * noise * strike
        if impact:
            # Descending impact and beating tritone, with harmonics above the bass.
            sweep = TAU * (f*.535*t + 3.2*(1-math.exp(-60*t)))
            hit = math.tanh(1.8 * math.sin(sweep)) * math.exp(-19*t)
            hit += .54 * math.sin(2*sweep) * math.exp(-33*t)
            hit += .42 * math.sin(phase * 1.414) * math.exp(-16*t)
            hit += .39 * math.sin(phase * 3.974) * math.exp(-20*t)
            hit += .22 * math.sin(phase * 6.06) * math.exp(-30*t)
            bell += impact * hit
        attack = min(1., t/.00065)
        release = min(1., (n-1-j) / (.015 * RATE))
        audio.append(math.tanh(.92 * bell) * attack * release)
    # Short early reflections give the metal some space. Keep the decay short
    # so rapid windows do not build into a continuous wall of sound.
    for ms, gain in [(9, .085), (17, .052), (29, .029)]:
        d = round(ms * RATE / 1000)
        for j in range(n-1, d-1, -1):
            audio[j] += gain * audio[j-d] * min(1, (n-j-1)/480)
    peak = max(map(abs, audio))
    scale = (.49 + .07*tension + .08 * impact) * 32767 / peak
    return [round(x*scale) for x in audio]


def write(path, samples):
    with wave.open(str(path), 'wb') as w:
        w.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        w.writeframes(struct.pack('<%dh' % len(samples), *samples))


if __name__ == '__main__':
    preview = [0] * 2400
    for i in reversed(range(8)):
        cue = render(i)
        assert cue[0] == cue[-1] == 0 and max(map(abs, cue)) < 22000
        write(ROOT / f'window-{i}.wav', cue)
        preview += cue + [0] * (int(.55 * RATE)-len(cue))
    if len(sys.argv) == 2:
        write(sys.argv[1], preview)
