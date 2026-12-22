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
PITCH = (130.81, 196, 293.66, 392, 523.25, 698.46, 932.33, 1244.51)
DURATION = (1.12, .94, .82, .73, .66, .59, .53, .47)
TAU = math.tau


def render(i):
    random_source = random.Random(143 + i)
    f, duration = PITCH[i], DURATION[i]
    tension = (7-i) / 7
    impact = (1., .69, 0., 0., 0., 0., 0., 0.)[i]
    n = round(duration * RATE)
    audio = []
    noise = 0.
    # Inharmonic bar modes, a hard mallet and a slower resonator. The low
    # bars have more beating and a dissonant undertone. The two lowest cues
    # are original fallback impacts and can be replaced from the audio panel.
    for j in range(n):
        t = j / RATE
        decay = t / duration
        phase = TAU * f * t
        noise = .4 * noise + .6 * random_source.uniform(-1, 1)
        bell = math.sin(phase) * math.exp(-3.35 * decay)
        bell += .37 * math.sin(phase * 2.756) * math.exp(-7.4 * decay)
        bell += .21 * math.sin(phase * 5.404) * math.exp(-11.2 * decay)
        bell += .14 * math.sin(phase * 8.932) * math.exp(-17 * decay)
        bell += .32 * tension * math.sin(phase + TAU * 3.7*t) * math.exp(-4 * decay)
        bell += .41 * tension**2 * math.sin(phase * 1.4142) * math.exp(-4.8 * decay)
        bell += .36 * tension**2 * math.sin(phase * .5) * math.exp(-3.9 * decay)
        bell += (.23 + .18*tension) * noise * math.exp(-t*440)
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
    scale = (.42 + .06*tension + .07 * impact) * 32767 / peak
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
        preview += cue + [0] * (int(.18 * RATE))
    if len(sys.argv) == 2:
        write(sys.argv[1], preview)
