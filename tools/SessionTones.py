"""Compile the optional Session voices of AI Sampler.

Two CC0 direct bass recordings and original synthesis. No production track,
stem, artist sample, or hardware ROM is used. See Session.md for rebuilding.
"""
from pathlib import Path
import struct

import numpy as np
from scipy import signal

from StudioRoom import source

RATE = 32000
TAU = 2 * np.pi
ROOT = Path(__file__).resolve().parent.parent


def db(x):
    return np.power(10., np.asarray(x) / 20.)


def freq(note):
    return 440. * 2 ** ((note - 69.) / 12.)


def clock(seconds):
    return np.arange(round(seconds * RATE)) / RATE


def sweep(t, *keys):
    return np.interp(t, *np.asarray(keys).T)


def phase(hz, start=0):
    return np.cumsum(hz * (TAU / RATE)) + start


def peak(x):
    return x / max(1.e-9, np.max(abs(x)))


def filtered(x, band, kind="bandpass", order=2):
    return signal.sosfilt(signal.butter(order, band, btype=kind, fs=RATE, output="sos"), x)


def hiss(rng, t, lo=180, hi=5200):
    return peak(filtered(rng.normal(size=len(t)), (lo, hi)))


def splice(y, root, length=.75, width=.14):
    # Phase-match the dominant partial, then crossfade the other players into
    # their next entrance. Keep a complete transient before the first repeat.
    x = y.copy()
    f = freq(root)
    overlap = round(width * RATE)
    n = round(round(length * f) * RATE / f)
    first = len(x) - n
    assert first > overlap
    c = np.linspace(0., np.pi / 2., overlap)
    x[-overlap:] = x[-overlap:] * np.cos(c)**2 + x[first-overlap:first] * np.sin(c)**2
    return x, first


def direct(pick, key):
    # Compensate the measured stable pitch. The bend from the pick attack is
    # kept intact. Leave the natural decay and fret noise in the one-shots.
    trim = ([0, 6, 12, 9, 5, 4, 7, 5, -1, -2, -3, -4],
            [3, 9, 12, 5, 9, -2, 5, 4, 2, 1, -2, -1, -4])
    filename = "E F F# G G# A A# B C C# D D# E2".split()[key]
    method = "pick" if pick else "finger"
    x = source("bassYR", f"samples/{method}/{filename}.flac")
    onset = int(np.argmax(abs(x) > .025 * np.max(abs(x))))
    x = filtered(signal.resample_poly(x[max(0, onset - 32):], 2, 3, window=("kaiser", 8.5)),
                 24, "highpass")
    p = np.arange(min(len(x), int(2.95 * RATE))) * 2**(-trim[pick][key] / 1200.)
    x = np.interp(p, np.arange(len(x)), x)
    # A short fingerboard transient on top of restrained preamp saturation.
    y = .83 * np.tanh(1.53 * peak(x)) + .17 * peak(x)
    fade = round(.34 * RATE)
    y[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade))**2
    return y, 0


def motor(root, take):
    """Reedy short bass, two unstable oscillators through a non-flat cabinet."""
    t = clock(1.65)
    f = freq(root)
    rng = np.random.default_rng(70131 + 17 * root + take)
    base = 3.2 * np.sin(TAU * 2.2 * t) + (14 - 3 * take) * np.exp(-t / .013)
    a = phase(f * 2**((base - 2.1) / 1200), -.25 + take * .14)
    b = phase(f * 2**((base + 4.8) / 1200), .37 + take * .51)
    body = 0
    power = [-11, -.6, 0, -2.7, -10.2, -15.2, -9.6, -9.4, -12.9, -15.1, -21, -24, -28, -24, -25, -29, -32, -33]
    for i, g in enumerate(db(power), 1):
        w = .62 * np.sin(a * i + i**.65) + .38 * np.sin(b * i + i**.56)
        if i in (2, 3, 4):
            w = .89 * np.sin(a * i + .25 * i) + .11 * np.sin(b * i + i**.56)
        body += g * w * (1 + np.exp(-t / .012) * (.09 * i - .23))
    x = peak(body) + hiss(rng, t, 120, 2500) * .135 * np.exp(-t / .021)
    x *= 1 - np.exp(-t / .0038)
    x = .7 * np.tanh(x * 1.16) + .3 * x
    x *= (.78 + .22 * np.exp(-t / .062)) * (.59 + .41 * np.exp(-t / .85))
    return splice(x, root, .79, .18)


def relay(root, layer, take):
    """Plucked phase-shifted pulse. Velocity changes the moving comb and vowel."""
    rng = np.random.default_rng(9513 + 100 * root + take + 7 * layer)
    t = clock(.395)
    f = freq(root)
    bend = (-21 + 9 * take) * np.exp(-t / .009) - 5 * np.sin(t * 40)
    a = phase(f * 2**((bend - 3.4) / 1200), rng.uniform(-.17, .18))
    b = phase(f * 2**((bend + 7.2) / 1200), rng.uniform(-.24, .1))
    # The harmonic which survives the filter's fall changes between strokes.
    stops = [[-15, -1, 0, -1, -6, -6, -13, -7, -12, -16, -17, -23, -27, -32],
             [-15, -8, 0, -2, -4, -1, -9, -8, -12, -13, -15, -23, -24, -29],
             [-15, -11, -4, -6, 0, -2, -4, -3, -7, -12, -16, -18, -22, -27],
             [-18, -10, -11, -4, -3, -7, 0, -5, -5, -8, -13, -17, -21, -26]]
    tail = [[-9, -2, -4, -4, -10, -11, -15, -17],
            [-12, -10, -1, -6, -11, -14, -16, -21],
            [-12, -7, -10, -7, -2, -12, -18, -19],
            [-11, -11, -9, -7, -4, -11, -7, -16]]
    x = 0
    for i, g in enumerate(db(stops[layer]), 1):
        if f*i > 13900:
            break
        sustain = db(tail[layer][i-1]) if i <= 8 else 0.
        fall = np.exp(-t / (.031 - .00135 * i))
        tone = (1.4 * g * fall + .67 * sustain * (1 - fall))
        turn = .36 * i * (1 - np.exp(-t / .013)) + .43 * np.sin(2 * i + layer)
        driver = .72 * np.sin(i*a + turn) + .28 * np.sin(i*b + turn - i * .063)
        x += tone * driver
    x = peak(x) * (1 - np.exp(-t / .0014))
    x += .135 * hiss(rng, t, 640, 3980) * np.exp(-t / .012)
    x += .073 * np.sin(phase(1285 + 500 * np.exp(-t / .02))) * np.exp(-t / .047)
    y = np.tanh(1.4 * x) * np.exp(-t / (.074 + .005 * layer))
    return y, 0


def wire(root, take):
    """Two partially muted strings. Off-axis bridge movement and pick scrape."""
    rng = np.random.default_rng(819 + root * 5 + take)
    t = clock(.79)
    f = freq(root)
    x = 0
    for p, delta in [(.79, -3.6), (.41, 4.8)]:
        a = phase(f * 2**((delta + 16*np.exp(-t/.024)) / 1200.))
        for n in range(1, min(35, int(13800 / f))):
            position = np.sin(n * np.pi * (.174 + .013*take))
            g = position * np.cos(n * np.pi * .123) * n**(-.43)
            x += p*g*np.sin(n*a * (1. + 1.18e-5 * n*n) + rng.normal(0, .096)) * np.exp(-t*(7.8+1.38*n))
    x = peak(x) + .27*hiss(rng,t,1800,8200)*np.exp(-t/.011)
    y = filtered(x, 140, "highpass") + .19 * filtered(x, (770, 2430))
    y *= 1 - np.exp(-t/.0013)
    return np.tanh(1.38*y), 0

def players(root, voice):
    """Independent envelopes, phase, pitch drift and entrance for each player."""
    rng = np.random.default_rng(241 + 253 * voice + 73 * root)
    f = freq(root)
    t = clock(1.832)
    if voice == 6:  # blooming reed with a brass register break
        curve = [-1., -1.85, -2., -3.7, -5.5, -8, -11, -10, -14, -17, -20, -23, -26, -32]
        if root >= 70:
            curve[:6] = [-3, 0, -.64, -3.5, -9.2, -9.]
        if root < 64:
            curve[:6] = [-1.6, -9., -1.6, 0, -8., -11.]
        players = [(-3., .81, .0), (5.6, .48, .008), (1.7, .23, .017)]
        attack = .016
        form = 1460
    elif voice == 7:  # bowed string ensemble
        curve = [-1., -2.4, -4.3, -4.7, -5.5, -6.2, -8.8, -9.6, -12.7, -14.5,
                 -16.2, -17.3, -18.5, -19.1, -20.6, -21, -22.4, -23.7, -24, -26, -28, -29]
        players = [(d, rng.uniform(.3, .7), rng.uniform(.0, .027))
                   for d in [-9.6, -5.8, -2.3, 1.5, 4.5, 7.6, 11]]
        attack = .038
        form = 2950
    else:  # high, singing soloist
        curve = [-.4, -3.1, -5.5, -3.7, -10.6, -11.4, -14.3, -12.8, -16, -22, -25, -29]
        if root < 74:
            curve[:6] = [-1.5, -2., -.5, -3.6, -7.6, -9.]
        players = [(2.4, .9, .001), (-5.3, .31, .011)]
        attack = .013
        form = 1830
    x = 0
    for detune, weight, lag in players:
        age = np.maximum(t - lag, 0.)
        bow = rng.uniform(.69, 1.2)
        speed = rng.uniform(4.2, 5.63)
        bend = (-rng.uniform(14, 41) * np.exp(-age / .014) + 8.5 * np.exp(-age/.105))
        bend += (1. - np.exp(-age/.153)) * (8 if voice == 6 else 13) * np.sin(
            TAU * (speed * age + .061*np.sin(12.*age)) + rng.uniform(0, TAU))
        bend += 4.6*np.sin(rng.uniform(6.1,10.3)*age + rng.uniform(0,TAU))
        a = phase(f * 2**((detune + bend) / 1200), rng.uniform(0, TAU))
        breath = 1 + rng.uniform(.065,.16) * np.sin(18.*age + rng.uniform(0,TAU))
        rise = 1. - np.exp(-age / (bow * attack))
        z = 0
        for i, g in enumerate(db(curve), 1):
            if f*i >= 13500:
                break
            formant = .72 + .68 * np.exp(-((f*i-form)/940)**2)
            if voice == 6:
                env = (1 - .46 * (1 - rise)) * (1.03 - .39 * (1 - np.exp(-age/.163)))
                if i == 1:
                    env = .39 + .66 * (1 - np.exp(-age/.217))
                if i >= 4:
                    env = (.235 + .99 * np.exp(-age/.154)) * (.87 + .13 * breath)
            else:
                env = 1 - .32 * np.exp(-age/.038) + .085 * np.sin(8*age+1.5*i)
            if voice == 7:
                # A slight bow scrape darkens into a warmer sustained tone.
                env *= 1 + np.exp(-age/.095) * (.055*i-.28)
            z += g * env * formant * np.sin(a * i + rng.normal(0, .17 * i))
        x += peak(z) * rise * breath * weight
    x = peak(x) * (.75 + .2 * np.exp(-t/.45) + .065*np.sin(9*t))
    x += (1-np.exp(-t/.002)) * (.016 + .06*np.exp(-t/.041)) * hiss(rng,t,900,5100)
    return splice(np.tanh(1.38*x), root, .927, .257)


def turbine():
    """One ignition cue. A rolling bank of exhaust pulses excites fixed formants."""
    rng = np.random.default_rng(8801)
    t = clock(1.74)
    hz = sweep(t, (0,58),(.108,62),(.219,71),(.317,72),(.412,78),
               (.466,73),(.504,77),(.59,95),(.685,118),(.776,143),
               (.855,166),(.947,176),(1.094,181),(1.29,163),(1.74,115))
    phase_noise = peak(filtered(rng.normal(size=len(t)), 140, "lowpass"))
    firing = phase(1.004 * hz * (1 + .068 * phase_noise + .018 * np.sin(49*t)))
    gas = sweep(t, (0,.34),(.071,.55),(.29,.64),(.4,.34),(.55,.67),(.815,1.),(1.01,.82),(1.41,.27))
    # Uneven ports and a little valve clatter in the cycle.
    pulse = .69 * np.sin(firing) + .31 * np.sin(2 * firing + .59) + .22 * np.sin(3 * firing + .9)
    pulse += .26 * np.sin(1.5 * firing) + .1 * np.sin(.5 * firing + .4)
    rasp = sum((.2 / n**.21) * np.sin(n * firing + n * .23) for n in range(4, 19))
    flare = np.exp(-((t - .61)/.205)**2)
    x = peak(.94 * pulse + .58 * rasp) * gas
    y = np.tanh(2.16 * x)
    gravel = (y - .6*x + hiss(rng,t,124,3790) * gas * (.73 + .18*np.sin(firing)))
    manifold = filtered(gravel,(361,465),order=3)
    motor = .84*y + 1.35*manifold + .5*filtered(gravel,(885,1074))
    motor += (.07 + .38 * flare) * hiss(rng,t,390,439)
    motor += .12 * gas * np.sin(phase(1550 + 24*np.sin(t*6) + 44*np.sin(t*2.3)))
    motor = filtered(motor,(42,4130))
    contour = sweep(t, (0,-50),(.018,-16),(.275,-14),(.365,-18),(.475,-19),(.503,-14),
                    (.64,-6),(.773,0.),(.85,-1.4),(.943,-5.5),(1.14,-14),(1.49,-36),(1.74,-66))
    return np.tanh(.94 * motor) * db(contour), 0


def voices():
    for pick in (0, 1):
        for index in range(12 + pick):
            yield 1 + pick, 28 + index, 0, 0, direct(pick, index)
    for root in (30, 35, 38, 40, 42, 43, 47, 50, 55, 61):
        for take in range(2):
            yield 3, root, 0, take, motor(root, take)
    for root in (45, 51, 54, 57, 59, 60, 61, 62, 64, 67, 70, 73, 78, 84):
        for level in range(4):
            for take in range(2):
                yield 4, root, level, take, relay(root, level, take)
    for root in (40, 45, 50, 54, 57, 59, 61, 62, 64, 67, 71, 76, 83):
        for take in range(2):
            yield 5, root, 0, take, wire(root, take)
    for v in (6, 7, 8):
        for root in (43, 48, 52, 55, 59, 61, 64, 66, 67, 70, 73, 74, 76, 78, 79, 82, 86, 90):
            yield v, root, 0, 0, players(root, v)
    yield 9, 60, 0, 0, turbine()


def regions():
    # Provide anti-aliased octaves above the last playable root, avoiding an
    # expensive variable-length resampler in the audio callback.
    for v, n, layer, take, (wave, start) in voices():
        yield v, n, layer, take, (wave, start)
        if n == (0, 39, 40, 61, 84, 83, 90, 90, 90, 60)[v]:
            for k in range(1, 1 + int((127 - n) / 12)):
                z = signal.resample_poly(wave, 1, 2**k, window=("kaiser", 9.))
                yield v, n + k * 12, layer, take, (z, round(start / 2**k))


if __name__ == "__main__":
    slots = []
    for v, n, layer, take, (wave, start) in regions():
        assert np.all(np.isfinite(wave)) and 20 <= len(wave) < RATE * 4
        y = peak(wave) * db(-1.64)
        y[:18] *= np.linspace(0., 1., 18)
        if not start:
            y[-190:] *= np.linspace(1., 0., 190)
        slots.append(struct.pack("<BBBBII", v, n, layer, take, len(y), start) +
                     np.rint(32767. * y).astype("<i2").tobytes())
    assert len(slots) <= 320
    data = struct.pack("<4sII", b"SES1", RATE, len(slots)) + b"".join(slots)
    (ROOT / "Source/SessionTones.mtg").write_bytes(data)
    print(f"{len(slots)} regions, {len(data)} bytes")
