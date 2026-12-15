"""Render Mutagen's original drum-machine models for the VEC pad instrument.

Kits 1-10 use damped modes, filtered noise, short delays and synthetic
converter colour. No ROM or external recordings enter those kits. Kit 11
uses recorded drums. Run StudioRoom.py --download to cache its CC0 sources.
"""
from pathlib import Path
import math
import struct

import numpy as np
from scipy import signal
from StageVoices import sounds
from StudioRoom import samples as room
from SessionDrums import session
from ConsoleKit import render as console, inputs

RATE = 48000
TAU = math.tau
TARGET = Path(__file__).resolve().parents[1] / "Source" / "DrumMachines.mtg"


def filt(y, band, order=2, kind='bandpass'):
    return signal.sosfilt(signal.butter(order, band, btype=kind, fs=RATE, output="sos"), y)


def db(n):
    return 10.0 ** (np.asarray(n) / 20)


def unit(y):
    return y / max(1.e-8, max(abs(y)))


def clock(y, ratio):
    return np.interp(np.arange(round(len(y) / ratio)) * ratio, np.arange(len(y)), y)


class Instrument:
    def __init__(self, duration, seed):
        self.ms = np.arange(round(duration * RATE / 1000)) * (1000. / RATE)
        self.gen = np.random.default_rng(42617 + seed)

    def mode(self, hz, decay, pitch=0, bend=9, phase=0, attack=.1):
        t = self.ms
        cycles = (t * hz + pitch * bend * -np.expm1(-t / bend)) * .001
        return np.sin(TAU * cycles + phase) * np.exp(-t / decay) * -np.expm1(-t / attack)

    def air(self, lo, hi, decay, attack=.1, order=2):
        t = self.ms
        y = filt(self.gen.normal(size=t.size), (lo, hi), order)
        return y * (np.exp(-t / decay) * -np.expm1(-t / attack) / y.std())

    def rim(self, freqs, rings, levels, attack=.1):
        return sum(self.mode(f, d, .016*f, 7.5, self.gen.uniform(-2, 2), attack) * db(g)
                   for f, d, g in zip(freqs, rings, levels, strict=True))

    def shape(self, *points):
        return db(np.interp(self.ms, *zip(*points)))

    def metallic(self, ranges):
        # A different modal cloud for each cymbal, with higher modes dying first.
        x = np.zeros_like(self.ms)
        for lo, hi, n, decay, gain in ranges:
            cloud = np.zeros_like(x)
            for hz in np.exp(self.gen.uniform(np.log(lo), np.log(hi), n)):
                cloud += self.mode(hz, decay*self.gen.uniform(.67, 1.35),
                                   phase=self.gen.uniform(-math.pi, math.pi), attack=.15)
            x += db(gain) * cloud * math.sqrt(2 / n)
        return x


def kick(early, alt):
    a = Instrument(263 if early else 207, 35 + alt)
    if early:
        skin = a.mode(39, 350, 62, 14, 2.1, 2.1)
        skin += a.mode(85, 33, 87, 7, -.3) * .23 + a.mode(129, 18, 20, 12) * .19
        skin *= a.shape((0, -1), (14, 0), (32, -1), (57, -6), (91, -6),
                        (112, -18), (160, -30), (235, -52))
        skin *= a.shape((0,0), (9,-2), (18,1), (55,1), (98,2))
        thud = a.air(800, 2320, 5.8) * .44 + a.air(2200, 4500, 3.6) * .23
        thud += a.air(1440, 1870, 13) * .12 + a.air(4000, 7200, 3) * .061
        x = skin + 1.49 * thud + a.mode(319, 8, 78, 3, 1.3) * .087
    else:
        # The beater and shell ring in opposition at the end of the first cycle.
        body = a.mode(58, 177, 63, 7.8, -.87, 1.2)
        shell = a.mode(92, 51, 41, 8, -1.91, 1.2) * .55
        skin = a.mode(146, 24, 53, 6, -.35) * .19
        env = a.shape((0, -2), (11, 0), (31, -1), (49, -4), (64, -10),
                      (82, -27), (115, -32), (176, -44))
        x = (body + shell + skin) * env
        x += a.mode(81, 14, 191, 4.3, -.1) * .33 + a.air(1850, 4500, 3.1) * .16
        x += a.air(165, 415, 19) * .137 + a.mode(2340, 2.7, 540, 1.7, .6) * .22
        x += .215*a.air(1300, 4350, 6.) + .133*a.air(2860, 7160, 6.)
        x += .115*a.air(1050, 1660, 9.)
        x += .103*a.mode(52, 87, 19, 26, .73) + a.mode(122, 42, 43, 17, .9)*.23
        x *= a.shape((0,-2), (8,0), (24,3), (51,2), (86,6), (118,4), (196,0))
    if alt:
        x *= a.shape((0, -5), (6, -3), (14, 0), (52, 0), (81, -8), (124, -51))
        x = filt(x, 4330, 2, 'lowpass') + .08 * a.mode(101, 17, 16, 7)
        x = x[:round(RATE * .148)]
    return x


def snare(early, tone):
    a = Instrument(300 if early else 169, 44)
    if early:
        deep = tone == 1
        skin = a.mode(112 if not deep else 128, 37, 13, 4, -1.22) * (.63 if not deep else .35)
        skin += a.mode(294, 29, 5, 13, .4) * .21 + a.mode(180, 17, 58, 7, -2) * .12
        skin += a.mode(54, 71 if deep else 23, 18, 4, 2) * (.63 if deep else .22)
        tail = 82 if deep else 44
        wires = .144 * a.air(2300, 7600, tail, .42) + .089 * a.air(940, 2850, tail, .14)
        wires += .037 * a.air(6500, 12600, 27) + .047 * a.air(180, 800, 27, .32)
        if deep:
            wires *= a.shape((0, -1), (8, -2), (22, -5), (42, 1), (161, 2), (223, -5), (280, -44))
            skin *= a.shape((0, 0), (10, 0), (16, -5), (26, 0), (110, -4), (215, -15))
        wires *= 2.59 if deep else 1.88
        wires += .146 * a.air(470, 1243, tail*.75)
        snap = a.air(4100, 9680, 3) * .48 + a.mode(1110, 6, 150, 5, .8) * .24
        if deep:
            wires *= a.shape((0,-1),(3,-2),(11,-9),(23,-4),(46,-1),(140,3),(226,-16))
            snap *= 1.77
    else:
        skin = a.mode(157, 32, 19, 6.1, -1.5, 1.4) + a.mode(208, 26, 18, 4, .6) * .34
        skin += a.mode(355, 24, 4, 10, -1.8, .85) * .14 + a.mode(100, 12, 102, 4, 1.2) * .13
        wires = .076 * a.air(3310, 10500, 37, .35) + .043 * a.air(1000, 7000, 26)
        wires += a.air(7450, 14600, 29, .55) * .048
        wires *= 1.84 if tone == 1 else 1.61
        wires += .046*a.air(365, 1890, 30)
        skin *= a.shape((0,2),(3,3),(9,-1),(18,0),(34,1),(124,2))
        snap = a.mode(435, 4.2, 50, 2.8) * .24 + .227 * a.air(3700, 14200, 4)
    return clock(skin + wires + snap, (1, 1 if early else .64, 1.46 if early else 1.55)[tone])


def stick(early, alt):
    a = Instrument(420 if early else 125, 58)
    if early:
        x = a.rim([431, 488, 347, 1100, 798, 1580, 1270, 219],
                  [48, 33, 44, 38, 39, 33, 36, 31], [0, -2, -3, -3, -4, -8, -8, -10])
        x += .69 * a.air(380, 1670, 45) + .4 * a.air(1280, 3920, 30)
        x += .42 * a.air(160, 3300, 9) + a.mode(78, 68, 54, 14) * .37
        x = np.tanh(x * 1.4)
    else:
        x = a.rim([1220, 1270, 908, 707, 3260, 6410, 217, 4560],
                  [13, 14, 16, 12, 12, 10, 23, 14], [0, -1, -2, -4, -7, -10, -11, -6])
        x += a.air(640, 2790, 12) * .75 + a.air(2580, 10500, 11) * .68
        x += a.air(91, 390, 18) * .22
        x *= a.shape((0, -1), (9, 0), (28, 4), (48, 4), (81, 3))
    return clock(x, (1, 1.36, .72)[alt])


def clap(early, alt):
    a = Instrument(395 if early else 207, 73 + alt)
    burst = np.zeros_like(a.ms)
    times = (0, 7.1, 14.3, 21.6, 30.4, 39.3) if early else (0, 6.8, 12.9, 18.4, 25.2, 32.3)
    for j, ms in enumerate(times):
        t = a.ms - ms * (1.19 if alt else 1.)
        burst += (t >= 0) * np.exp(-np.maximum(0, t) / (7 if early else 4.2)) * [.96,.69,1,.58,.93,.63][j]
    x = a.air(410, 1800, 300) * .97 + .53 * a.air(920, 3130, 230)
    x += .25 * a.air(2040, 5900, 165) + a.air(150, 420, 88) * .134
    x += .28 * a.air(500, 660, 237) + .4 * a.air(781, 1050, 112)
    x *= burst + .52 * np.exp(-a.ms / (83 if early else 48))
    return np.tanh(x * (3.35 if early else 1.49)) * (np.exp(-a.ms/248) if early else 1.)



def tom(early, index):
    ratios = (.50, .683, 1., 1.355, 1.915)
    f = ratios[index]
    a = Instrument(591, 102)
    t = a.ms
    x = a.mode(98, 128, 74, 174, -.9, 2.7) + .19 * a.mode(170, 44, 65, 35, 1., 4.)
    x += .079 * a.mode(289, 29, 101, 27) + .064 * a.mode(473, 39, 66, 16)
    x += a.air(920, 5120, 16) * .277 + a.air(3100, 11000, 13) * .214
    x += a.air(300, 1200, 23) * .134
    x += a.mode(278, 22, 71, 17)*.139 + a.mode(76, 34, 21, 18)*.13
    x *= a.shape((0, 2), (9, 1), (29, 0), (104, 2), (214, 2), (310, 2), (390, 1), (444, -7), (576, -51))
    if early:
        f = (.61, .75, 1.02, 1.135, 1.36)[index]
        if index < 2:
            x *= a.shape((0, 1), (116, 1), (265, 4), (373, 6), (457, 5), (540, -2))
            x += .116*a.air(230, 489, 48) + .19*a.air(1900, 12900, 35)
        if index == 0:
            x += .56 * a.mode(215, 84, 33, 16) + .48 * a.mode(422, 46, 74, 36)
    return clock(x, f)


def conga(early, index):
    a = Instrument(386 if early else 300, 113)
    skin = a.mode(226 if early else 232, 76 if early else 57, -38, 18, .61)
    x = skin + a.mode(270 if early else 280, 47, 24, 7, -.92) * .52
    x += a.mode(406, 26, 33, 24) * .21 + a.mode(717, 17, 41, 7) * .19
    x += a.air(200, 2890, 12) * .139 + a.air(2430, 7770, 7) * .063
    if early:
        x = np.tanh(1.7*x) * np.exp(-a.ms/415)
    return clock(x, (.435, .674, 1., 1.426, 2.17, .303)[index])


def cowbell(early, high):
    a = Instrument(275 if early else 194, 89)
    f = 292 if early else 507
    z = a.mode(f, 30, 15, 7, -1.62, 3.9)
    z += a.rim([f*2.023, f*.907, f*4.53, f*6.2, f*7.7, f*9.2],
               [33, 15, 34, 16, 28, 11], [-18, -17, -16, -18, -19, -23])
    z += a.air(510, 6090, 16) * .084
    z *= a.shape((0,-8), (9,0), (19,0), (53,-9), (95,-4), (180,-7))
    if not early:
        z *= np.exp(-a.ms/84)
    return clock(np.tanh(z * 2.3), 1.79 if high else 1.)


def hat(early, opened, duration):
    a = Instrument(duration, 124 + int(opened))
    tc = duration / (2.85 if opened else (5.43 if early else 3.05))
    strike = a.air(300, 3700, tc*.68) * .29 + a.air(4400, 15200, tc*.83) * .72
    strike += a.air(165, 1080, tc*.95, .3) * (.26 if not opened else .053)
    strike += a.air(2220, 5350, tc*.94, .1) * (.43 if early else .26)
    strike += a.metallic([(2800, 7400, 33, tc, -7), (6520, 14940, 50, tc*.8, -4)])
    freqs = [2702, 2733, 3894, 4086, 2851] if early else [4991, 5061, 7148, 8083, 10056]
    strike += a.rim(freqs, [tc, tc, tc*.88, tc, tc*.97], [-6, -8, -8, -10, -9])
    strike += .15 * a.air(3500, 12700, 7.)
    strike += a.air(205, 1790, tc*.74) * (.69 if opened else (.94 if early else .43))
    strike += a.air(128, 375, tc*.73) * (.079 if opened else (.23 if early else .13))
    if opened:
        strike *= a.shape((0, 1), (7, 2), (48, -3), (duration*.53, 0),
                          (duration*.78, 0), (duration*.985, -11))
    if early:
        strike = np.tanh(strike * (1.69 if not opened else .91))
    return strike


def cymbal(early, crash):
    a = Instrument(1990 if early else 1430, 221 if crash else 205)
    tc = (548 if early else 320) if crash else (926 if early else 521)
    x = a.metallic([(290, 1190, 25, tc*1.19, -8 if crash else -12),
                    (1170, 3440, 42, tc, -5),
                    (3070, 5980, 55, tc*.96, -4),
                    (6110, 15200, 65, tc*.77, -6 if crash else -3)])
    x += a.air(1260, 7800, tc) * .47 + a.air(5360, 15300, tc) * .38
    if crash:
        x += a.rim([646, 594, 349, 754, 2905, 4490],
                   [tc*1.6, tc, tc, tc, tc*.79, tc*.77], [-4,-7,-7,-8,-9,-10], 4)
        x *= a.shape((0,-21), (7, -2), (24, -3), (47, 0), (166, 4),
                     (359, 5), (664, 5), (840, 2), (1250, -9), (1700, -17))
    else:
        x += a.rim([508, 1633, 2851, 2922, 4550, 8441],
                   [tc*1.23, tc, tc, tc, tc*.87, tc*.79], [-3,-4,-6,-5,-5,-6])
        x += a.air(1500, 11800, 9) * .9 + a.mode(463, 18, 33, 8, .4) * .93
        x *= a.shape((0,0), (40, -3), (180, -3), (384, -3), (657, 1), (920, -4), (1300, -17))
    if early:
        if crash:
            x *= a.shape((0, 4), (5,5), (20,1), (124,-2), (500,-1), (1800,-2))
        x = clock(x, .578)
    else:
        x += .08*a.air(42,172,140)
        x += .21*a.air(645, 3220, tc) if not crash else .6*a.air(3050, 7420, 333)
    return x


def cabasa(early, tamb=False):
    a = Instrument(183 if tamb else 101, 193 if tamb else 175)
    if tamb:
        y = a.metallic([(4330, 9050, 48, 35, -5), (7990, 13580, 38, 41, -9)])
        y += .55 * a.air(4700, 10350, 39) + a.air(2120, 8190, 26) * .24
        y += a.rim([6253, 6328, 9088, 7981], [50,41,34,44], [-2,-3,-4,-5], .65)
        y *= a.shape((0, -2), (4, 0), (15, -1), (37, -3), (120, -1), (167, -7))
    else:
        y = a.air(2900, 13820, 155) + .43 * a.air(2570, 5180, 110)
        y += a.metallic([(3500, 9600, 37, 75, -5), (8300, 15000, 17, 88, -9)])
        y *= a.shape((0, -20), (5,-10), (9,-15), (22,0), (30,-3), (36,1),
                     (42,-1), (49,-9), (52,-19), (68,-41), (97,-60))
    y += .056*a.air(70, 407, 35, 1) + .089*a.air(410, 2600, 25, 1)
    if early and not tamb:
        y *= a.shape((0, -3),(5, -9), (12, 4), (18,5), (31, -4), (51,-12), (90,-5))
        y += a.air(601,1380,95,24)*.115
    return clock(y, .571 if early else 1.)



def models(early):
    """Share pad assignments across the sets. The first strike is the default."""
    yield 'Bass drum', [('Round beater', kick(early, False)), ('Felt beater', kick(early, True))]
    yield 'Kick B', [('Short kick', kick(early, True)), ('Hard beater', kick(early, False))]
    snares = [('Dry snare', snare(early, 0)), ('Low snare', snare(early, 1)), ('Piccolo', snare(early, 2))]
    yield 'Snare', snares
    yield 'Snare B', snares[1:] + snares[:1]
    yield 'Handclap', [('Six hands', clap(early, False)), ('Wide stack', clap(early, True))]
    yield 'Side stick', [(title, stick(early, i)) for i,title in enumerate(('Stick','High rim','Low rim'))]
    hats = [('Closed', hat(early, False, 183 if early else 111)),
            ('Pedal', hat(early, False, 83 if early else 53)),
            ('Half open', hat(early, False, 295 if early else 187))]
    yield 'Tight hat', hats
    yield 'Open hat', [('Open edge', hat(early, True, 906 if early else 747))] + hats[::-1]
    for i, n in enumerate(('Ride','Crash','Cabasa','Tambourine')):
        orig = cymbal(early, i == 1) if i < 2 else cabasa(early, i == 3)
        yield n, [(n, orig), ('Bright ' + n.lower(), clock(orig, 1.22)), ('Dark ' + n.lower(), clock(orig, .798))]
    yield 'Cowbell', [('Iron', cowbell(early, False)), ('Small bell', cowbell(early, True))]
    for i, label in enumerate(('Floor tom','Low tom','Mid tom','High tom','Top tom')):
        x = tom(early, i)
        yield label, [(label, x), ('Felt mallet', filt(clock(x, .944), 3900, 2, 'lowpass'))]
    for i, label in enumerate(('Tumba','Low conga','Mid conga','High conga','Quinto')):
        x = conga(early, i)
        yield label, [(label, x), ('Muted slap', conga(early, 5) if not i else clock(x, 1.13)*np.exp(-np.arange(round(len(x)/1.13))/3130))]


def finish(y, early, bank, pad):
    # Band-limited capture, logarithmic 8-bit converter with headroom, then
    # analogue reconstruction. No programme-dependent normalisation at playback.
    hz = 20500 if early else 31600
    y = unit(filt(y, 29, 1, 'highpass'))
    y = signal.resample_poly(y, hz//100, RATE//100, window=('kaiser', 6.6))
    quantised = np.rint(127 * np.log1p(117*abs(y)) / np.log(118))
    y = np.sign(y) * np.expm1(quantised * np.log(118) / 127) / 117
    y = signal.resample_poly(y, RATE//100, hz//100, window=('kaiser', 6.6))
    if early:
        corner = 6950 if pad in (42,43,44,45,47) else 5450
        y = filt(y, corner, 2, 'lowpass')
    if early:
        # Converter images and stick noise remain audible above the drum modes.
        air = Instrument(1000 * len(y) / RATE, 176 + pad)
        level = {36:-43, 37:-49, 38:-31, 39:-26, 40:-48, 41:-41, 42:-33,
                 43:-20,44:-22,45:-32,46:-44,47:-22}.get(pad, -30 if pad<54 else -50)
        decay = {38:55, 39:84, 42:33, 43:302, 44:587,45:679,47:63}.get(pad, 17.)
        y += db(level) * air.air(8540, 13350, decay, .01)[:len(y)]
    if pad in (40, 41):
        y = filt(filt(y, 135 if pad==40 else 60, 2, 'highpass'),
                 (3350 if early else 4530) if pad==40 else 7380, 2, 'lowpass')
        if not early:
            x = Instrument(1000*len(y)/RATE, pad + 52)
            y += .032 * x.air(7480, 13900, 26, .15)[:len(y)]
    if bank == 2:
        # Repro head resonance, small cyclic time error, soft tape overload.
        t = np.arange(len(y)) / RATE
        ratio = 1.0017 + .0025*np.sin(TAU*1.14*t + .53*pad) + .00094*np.sin(TAU*6.5*t)
        y = np.interp(np.cumsum(ratio)-ratio[0], np.arange(len(y)), y)
        y = filt(y, 52, 1, 'highpass') + .17*filt(y, (51,122))
        y = filt(np.tanh(1.94*y), 5840, 2, 'lowpass')
    if bank == 3:
        if pad in (38,39,40,41,49,50,51,52,53):
            rng = np.random.default_rng(8933 + pad)
            t = np.arange(13584) / RATE
            impulse = filt(rng.normal(size=len(t)), (350,6510))
            impulse *= np.exp(-t/.102)*np.minimum(1, np.maximum(0, (.224-t)/.045))
            impulse[:525] = 0.
            impulse /= np.linalg.norm(impulse)
            room = signal.fftconvolve(y, impulse)
            y = np.pad(y, (0,len(room)-len(y))) + .63 * room
        y = clock(y, .963 if pad in (38,39,40,41) else 1.054)
        y = np.tanh(y * 1.48)
    fade = min(1550, len(y)//7)
    y[-fade:] *= np.cos(np.linspace(0,np.pi/2,fade))**2
    y[:9] *= np.linspace(0,1,9)
    y = unit(y)*db(-1.25)
    return signal.resample_poly(y, 2, 3)


def render(path=TARGET):
    pcm = {}
    entries = []
    audio = []
    def put(bank, pad, title, name, y):
        assert np.isfinite(y).all() and 0.01 < abs(y).max() <= 1.0 and 0 < len(y) <= 6*32000
        w = np.rint(y*32767).astype('<i2').tobytes()
        if w not in pcm:
            pcm[w] = len(pcm)
            audio.append(struct.pack('<I',len(y)) + w)
        entries.append(struct.pack('<BBH',bank,pad,pcm[w]) +
                       title.encode('ascii') + b'\0' + name.encode('ascii') + b'\0')
    for early, banks in [(True, (1,2)), (False, (3,4))]:
        standard = list(models(early))
        for pad,(title,variants) in enumerate(standard,36):
            for name,signal_ in variants:
                for bank in banks:
                    y = finish(signal_, early, bank, pad)
                    put(bank*2, pad, title, name, y)
    for bank in (1,3,5,7,9):
        kit = list(sounds() if bank==3 else session(bank,standard,clock,filt))
        assert len(kit)==23
        for pad,(title,variants) in enumerate(kit,36):
            for name,signal_ in variants:
                y = filt(signal_, 23, 1, 'highpass')
                fade = min(3170 if bank==3 else 1300, len(y)//9)
                y[-fade:] *= np.cos(np.linspace(0,np.pi/2,fade))**2
                y[:8] *= np.linspace(0,1,8)
                y = signal.resample_poly(y,2,3,window=('kaiser',8.2))
                put(bank,pad,title,name,unit(y)*db(-1.25))
    for pad, title, name, strike in console(list(models(False))):
        put(10, pad, title, name, strike)
    # Append alternate, pre-insert microphones to the dry Studio kit.
    # Keep its existing articulation indices stable for old sessions.
    for pad, title, name, strike in inputs(list(models(False))):
        put(8, pad, title, name, strike)
    for pad, title, name, strike in room():
        put(11, pad, title, name, strike)
    assert len(entries) <= 640
    bank = struct.pack('<4sHHI', b'MTG1', len(entries), len(audio), 32000) + b''.join(entries+audio)
    path.write_bytes(bank)
    print(f'{len(entries)} articulations, {len(audio)} waves, {len(bank)} bytes')


if __name__ == '__main__':
    render()
