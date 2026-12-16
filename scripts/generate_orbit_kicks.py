"""Recreate the four Orbit kicks with NumPy and SciPy, with no audio input."""

import argparse
import math
from pathlib import Path
import wave

import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator
from scipy.signal import resample_poly

RATE = 44100
OVER = 4


def waveout(target, samples):
    target.parent.mkdir(parents=True, exist_ok=True)
    audio = resample_poly(samples, 1, OVER)
    audio = audio / max(abs(audio)) * .92
    audio[-64:] *= np.linspace(1, 0, 64)
    pcm = np.round(audio * 8388607).astype("<i4").view("uint8").reshape(-1, 4)
    with wave.open(str(target), "wb") as fp:
        fp.setnchannels(1)
        fp.setsampwidth(3)
        fp.setframerate(RATE)
        fp.writeframes(pcm[:, :3].tobytes())


def kick(speed=1., pitch=0., punch=0., snap=0., grit=0.):
    # Share one phase-continuous oscillator across the attack and pitch fall.
    t = np.arange(int(RATE * OVER * .242 / speed)) * 1000 / (RATE * OVER) * speed
    anchors = [0, .8, 1.65, 2.5, 4, 6, 8, 10, 15, 20, 27, 35, 44, 54, 65, 76,
               88, 100, 111, 122, 136, 152, 171, 192, 208, 219, 239]
    frequency = [940, 710, 475, 395, 376, 361, 347, 330, 300, 271, 242, 213, 186,
                 164, 141.5, 124, 110, 97.5, 87, 83.5, 71, 63, 57.5, 50.5, 43, 36.7, 22]
    curve = CubicSpline(anchors, frequency, bc_type="natural").antiderivative()
    phase = 2 * np.pi * (.02 + (curve(t) - curve(1.98)) * .001 * (2 ** (pitch / 12)) / speed)
    tail = PchipInterpolator(
        [0, .65, .9, 1.28, 2.5, 5, 10, 20, 32, 43, 55, 65, 76, 92, 110, 121, 140, 153,
         169, 187, 200, 210, 220, 226, 232, 242],
        [-106, -53, -22, -8.8, -10.9, -11.1, -11.2, -11.4, -12.65, -12.5, -12.1, -11.2,
         -9.6, -9.1, -8.5, -10, -8.3, -8.3, -9.2, -10.55, -13, -17.2, -26, -39, -75, -105])
    amp = 10 ** ((tail(t) + punch * np.exp(-t / 56)) / 20.)
    body = np.cos(phase)
    if grit > 0:
        body = np.tanh(body * grit) / math.tanh(grit)
    click = np.sin(t * 2 * np.pi * (3.8 + 3.1 * np.exp(-t / .84))) * np.exp(-t / 1.7)
    return (body + snap * click) * amp


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path("examples"), help="Sample pack root")
    folder = parser.parse_args().output / "Orbit/Kicks"
    waveout(folder / "Orbit 01 - Clean glide.wav", kick())
    waveout(folder / "Orbit 02 - Short pulse.wav", kick(1.26, 1.1, 2.8, .27, .4))
    waveout(folder / "Orbit 03 - Dark matter.wav", kick(.88, -1.2, -1.7, 0, .36))
    waveout(folder / "Orbit 04 - Hard edge.wav", kick(1.06, 0, 3, .43, 1.3))
