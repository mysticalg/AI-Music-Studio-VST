"""Procedural stage and weather effects for Mutagen. No field recordings."""
import numpy as np
from scipy import signal

SR = 48000
TAU = 2 * np.pi


class Stage:
    def __init__(self, seconds, seed=1):
        self.t = np.arange(round(SR*seconds)) / SR
        self.rng = np.random.default_rng(822941+seed)

    def sweep(self, *points):
        return np.interp(self.t, *zip(*points))

    def tone(self, frequency, phase=0.0):
        frequency = frequency + np.zeros_like(self.t)
        return np.sin(phase + TAU/SR*np.cumsum(frequency))

    def band(self, bottom, top, order=3):
        y = signal.sosfilt(signal.butter(order, (bottom,top), btype='bandpass', fs=SR, output='sos'),
                           self.rng.normal(size=len(self.t)))
        return y / y.std()

    def hit(self, at, decay, rise=.001):
        a = np.maximum(0, self.t-at)
        return np.exp(-a/decay) * -np.expm1(-a/rise)

    def pulse(self, at, width):
        return np.exp(-((self.t-at)/width)**2)

    def wood(self, freq, at, size):
        return sum(self.tone(freq * ratio + 9*self.hit(at,.013), p)*vol*self.hit(at, d*size)
                   for ratio,vol,d,p in ((1,.98,.113,0), (1.41,.65,.065,2.1), (2.8,.38,.049,-.8),
                                         (3.91,.48,.067,2.1), (4.42,.19,.042,1), (6.91,.26,.011,1.5),
                                         (8.7,.11,.012,3.6), (9.4,.069,.008,1.8)))

    def gust(self, rate):
        q = self.rng.uniform(-1,1,int(self.t[-1]*rate)+3)
        return np.interp(self.t, np.linspace(0,self.t[-1]+1./rate,len(q)), q)


def hinge(wing=0):
    a = Stage(5.51, 30+wing)
    t = a.t
    # Friction changes from dry metal chatter to a rolling groan and finally
    # a very narrow whistle. The acceleration is independent of the MIDI pitch.
    drift = a.gust(19)*.014 + .004*a.gust(91) + .007*np.sin(TAU*(5*t+.34*wing))
    speed = a.sweep((0,9),(1.37,13),(1.68,8),(2.4,17),(3.41,34),(4.01,47),(5.08,81),(5.36,30))
    slip = .3 + .7*((a.tone(speed*(1+.21*a.gust(21)),wing*1.6)+1)*.5)**2.8
    u = t + .11*wing
    res = .13*a.band(180,760) + .128*a.band(1290,4900) + .052*a.band(5610,11900)
    for j,(hz,v) in enumerate(((512,.15),(572,.13),(853,.11),(1241,.13),(1891,.088),(2320,.093),(4163,.24),(4296,.15))):
        res += v*a.tone(hz*(1+drift*(.85+wing*.35)+.005*a.gust(57)),j*1.26)
    f = a.sweep((0,397),(1.09,488),(1.37,571),(1.81,593),(2.1,351),(2.7,358),(3.1,342),
                (3.33,285),(3.61,518),(3.88,702),(4.18,476),(4.53,519),(4.78,443),(5.1,809),(5.47,867))
    f *= 1 + drift + .036*a.gust(6) + .0031*wing
    z = sum(a.tone(f*j, 2*j+.5*wing)*v for j,v in enumerate([0,.51,.29,.25,.35,.12,.13,.08,.04]) if j)
    shriek = a.sweep((0,3770),(1.48,4180),(2.52,1740),(3.45,1420),(4.07,4350),
                     (4.35,3020),(4.76,4760),(5.23,7460),(5.5,7800))
    top = .34*a.tone(shriek*(1+.012*a.gust(36))) + .15*a.tone(1.014*shriek*(1+drift))
    metal = res*(.8*slip+.37)
    metal += z*(.22+.53*slip)*a.sweep((0,.11),(1.36,.1),(1.65,.92),(2.2,1),(3.21,.41),(4.1,.97),(4.8,.28),(5.41,.04))
    metal += top*a.sweep((0,.01),(1.8,.12),(2.5,.07),(3.5,.05),(4.1,.51),(4.8,.18),(5.4,.75))
    metal += .29*a.band(352,8620)*(.34+slip)*(.35+.65*a.gust(32)**2)
    for j in (1.7,2.03,3.05,3.12,4.33,5.17):
        metal += .39 * a.wood(176,j+.015*wing,.67)
    body = a.band(37,72)*.22 + a.tone(49+.52*a.gust(4))*.46 + a.band(82,280)*.14
    y = body + np.tanh(1.32*metal) * a.sweep((0,.45),(.15,.53),(.33,.087),(.6,.1),(.79,.76),(2,.8),(4.35,1.3),(5,1.04))
    return y * a.sweep((0,0),(.021,.15),(.074,.28),(.25,.04),(.4,.23),(.61,.18),
                       (.8,.33),(1.4,.45),(1.71,.75),(2.5,.63),(3.01,.52),(4.3,1),(4.6,.93),(5.25,.66),(5.33,.37),(5.43,.055),(5.51,0))


def latch(slam):
    a = Stage(1.28 if slam else .76, 55+slam)
    q = a.band(300,8100)
    if slam:
        x = a.wood(116, .027,1.42) + a.wood(192,.066,.64)*.46
        x += a.hit(.021,.16)*a.band(39,184)*.89 + a.hit(.024,.033)*q*.84
        x += a.hit(.032,.064)*a.band(6500,13000)*.28 + a.hit(.035,.25)*a.band(200,1700)*.19
        x += a.wood(221,.345,.38)*.34 + a.hit(.35,.03)*q*.22
        return x
    x = a.wood(124,.085,1.35)*.71 + a.band(42,73)*a.hit(.065,.14)
    for i,w in [(0,.51),(.027,.48),(.081,1.1),(.279,.53),(.309,.41),(.329,.32),(.49,.16)]:
        x += w*a.hit(i,.019)*q + .44*w*a.wood(313,i,.5)
    return x + .12*a.tone(1197+164*a.gust(10))*a.hit(.202,.081)


def steps(hard, variant):
    a = Stage(.56,73+variant+hard*9)
    f = (151 if hard else 118)*(1+variant*.086)
    y = a.wood(f, .007, .66) * (.43 if not hard else .96)
    y += a.wood(f*1.74, .088-.007*variant, .48)*(.12 if hard else .26)
    y += a.band(48,202) * a.hit(.003,.043,.004)*.59
    scuff = a.band(430,2960)*.37 + .17*a.band(2300,10200)
    y += scuff*(a.hit(0,.023,.0006) + a.hit(.077-.004*variant,.066,.008) * (.22 if hard else .77))
    y += a.band(264,654)*a.hit(.002,.041) * (.7 if hard else .27)
    return y


def wind(wing):
    a = Stage(5.92,91+wing)
    z = a.band(66,546)*.32 + a.band(397,1940)*.24 + a.band(1910,5100)*.07
    z += a.band(773,934)*(.3+.24*a.gust(1))
    z += a.band(972,1130)*(.31+.18*a.gust(1.4))
    z += a.tone(928+91*a.gust(1.1)+12*a.gust(6.1))*a.pulse(3.31,1.33)*.24
    z += a.band(42,100)*.26 + a.band(5100,15100)*.022
    return z*(.72+.23*a.gust(2.12)+.08*a.gust(12))*a.sweep((0,0),(.24,.7),(.57,1),(4.78,.79),(5.92,0))


def storm(wing):
    a = Stage(4.53,98+wing)
    boom = a.band(41,137) + a.band(76,210)*.54 + .44*a.band(210,750)
    x = np.zeros_like(a.t)
    for i,v in [(.003,.7),(.04,1),(.155,.83),(.28,.53),(.57,.34),(1.3,.27),(1.87,.18),(2.47,.23)]:
        x += v*boom*a.hit(i,.58,.044)
        x += a.band(620,6900)*v*.37*a.hit(i,.13,.003)
    x += .17*a.band(161,621)*a.hit(.013,1.27,.031)
    x += .92*a.band(66,1820)*a.hit(.014,.036,.004)
    return np.tanh(.83*x)*(.89+.11*a.gust(24))


def howl(variant=0):
    a = Stage(3.96,100+variant)
    t = a.t
    f = a.sweep((0,392),(.09,506),(.21,611),(.38,652),(.61,639),(.82,647),(.94,638),(1.15,618),(1.26,582),
                (1.72,520),(2.01,514),(2.18,491),(2.64,465),(2.88,452),(3.07,417),(3.32,395),(3.9,349))
    f *= 1 + .012*a.gust(21) + .005*a.gust(79) + .009*a.tone(6.1+.52*a.gust(2))
    y = sum(a.tone(j*f,j*.41) * g for j,g in [(1,.93),(2,.41),(3,.07),(4,.032),(5,.018)])
    y += .059*a.band(508,1870) + .027*a.band(1790,3211) + .016*a.band(2760,7890)
    y += a.tone(1.014*f,.98) * a.sweep((0,0),(.31,.16),(.77,.19),(1.83,.093),(3.2,.02))
    y *= (.97+.23*a.gust(11)+.087*a.gust(32))
    return y * a.sweep((0,0),(.037,.03),(.19,.42),(.41,.62),(.72,1),(.9,.89),(1.1,.71),(1.44,.48),
                       (1.8,.34),(2.31,.24),(2.52,.16),(3,.074),(3.5,.037),(3.955,0))


def cry(long=False):
    a = Stage(3.39 if long else 2.33, 124+long)
    f = a.sweep((0,433),(.08,850),(.21,1296),(.33,1533),(.37,1470),(.56,1560),(.77,1340),
                (.94,1090),(1.24,813),(1.51,778),(1.67,493),(2.25,366))
    if long:
        f = a.sweep((0,370),(.32,389),(.54,397),(1.9,397),(2.63,393),(2.96,381),(3.37,348))
    f *= 1 + .01*a.gust(30) + .011*a.tone(5.69+.61*a.gust(3))
    y = sum(a.tone(f*j,j+.2)*level for j,level in [(1,1),(2,.31),(3,.12),(4,.037),(5,.021),(7,.011)])
    y += .087*a.band(1220,3670) + .048*a.band(610,1400) + .024*a.band(3840,6550)
    if long:
        y += .17*a.tone(f*1.016,.54) + .034*a.band(312,741)
        return y*a.sweep((0,0),(.24,.13),(.72,.61),(.92,.84),(1.4,.82),(2.25,.67),(2.67,.57),(3.34,0))
    return np.tanh(y*1.49)*a.sweep((0,0),(.071,.17),(.23,.93),(.34,.95),(.44,.62),
                                   (.68,.83),(.84,.76),(1.35,.4),(1.7,.13),(2.3,0))


def chimes(high):
    a = Stage(3.82 if high else 5.85, 133+high)
    ring = 554.365 if high else 138.591
    x = np.zeros_like(a.t)
    for j,(ratio,decay,level) in enumerate(((1,1.32,.56),(2,1.9,.91),(2.37,.92,.48),(3.03,.47,.29),
                                           (4.03,1.47,.78),(5.27,.63,.28),(6.01,.65,.22),
                                           (6.64,.33,.24),(8.6,.45,.17),(13.23,.53,.064),(21.77,.06,.053))):
        f = ring*ratio
        beat = a.tone(f,j*2.37) + .61*a.tone(f + .71 + .0013*f,j*2.41+.3)
        x += a.hit(.005,decay*(.64 if high else 1),.002+decay*.006)*beat*level
    x += a.band(620 if high else 150,7410 if high else 2370)*a.hit(0,.014)*.28
    return np.tanh(x*.84)


def chain(variant):
    a = Stage(.97, 66+variant)
    x = np.zeros_like(a.t)
    for j in range(13):
        at = (j/13.)**1.1*.51 + (a.rng.random()*.027 if j else 0)
        hz = a.rng.uniform(1110,2610)
        for i,v in [(1,.83),(1.28,.66),(2.52,.58),(4.17,.38)]:
            x += a.hit(at,a.rng.uniform(.023,.113),.00045) * a.tone(hz*i) * v
        x += a.hit(at,.013,.0005)*a.band(3100,11300)*.7
    return np.tanh(x*.67)*a.sweep((0,1),(.135,.82),(.41,.3),(.97,0))


def airrush(reverse):
    a = Stage(1.3,151+reverse)
    x = (a.band(1340,2440) + .7*a.band(340,720) + .41*a.band(3040,9630))*(.85+.21*a.gust(14))
    y = x * a.sweep((0,0),(.011,.43),(.071,.91),(.21,.66),(.36,.21),(.7,.08),(1.28,0))
    return y[::-1] if reverse else y


def formant(variant):
    # A pitched comb into resonant filters. A MIDI phrase can control the
    # repetition rate, accent and tuning of these theatrical sound effects.
    a = Stage(.62 if variant<2 else .93, 166+variant)
    f = a.sweep((0,140),(.027,211),(.08,233),(.143,207),(.216,175),(.33,153),(.59,124))
    if variant == 1:
        f *= .84
    if variant == 2:
        f = a.sweep((0,157),(.084,207),(.32,235),(.41,219),(.66,171),(.87,112))
    f *= 1+.016*a.gust(60)+.033*a.gust(8)
    y = sum(a.tone(f*j, -.5*np.pi)*j**-.74 for j in range(1,39))
    y += .22*a.band(91,11800)
    z = y*.095
    for ring, q, level in ((795,8,.66),(920,11,.93),(1430,11,1.01),(1560,19,.55),
                            (2410,16,.57),(3040,14,.32),(4310,11,.31)):
        b,den = signal.iirpeak(ring,q,fs=SR)
        z += level*signal.lfilter(b,den,y)
    z += .12*a.band(1190,3740)*a.hit(0,.044)
    env = a.sweep((0,0),(.018,.22),(.037,.68),(.072,.96),(.14,.81),(.2,.42),
                  (.27,.19),(.32,.067),(.444,.011),(.55,0))
    if variant == 2:
        env = a.sweep((0,0),(.047,.77),(.11,.93),(.39,.79),(.57,.56),(.82,.03),(.93,0))
    return np.tanh(1.9*z)*env*(.89+.11*a.gust(34))


def crack():
    a = Stage(1.79, 176)
    x = .43*a.band(42,239) * a.hit(.071,.239,.027) + .49*a.wood(86, .013,2.2)
    for at,amp in [(0,.62),(.012,1.03),(.031,.73),(.14,.35),(.38,.18)]:
        x += amp*a.hit(at,.055,.00034)*(a.band(266,6700)+.62*a.band(1480,13700))
    return np.tanh(x*1.2)


def sky(reverse):
    a = Stage(2.31,205)
    hz = a.sweep((0,3900),(.33,2580),(.57,1980),(1.22,680),(1.8,430),(2.31,390))
    x = sum(a.tone(hz*r*(1+.1*a.gust(7)))*.2 for r in (1,1.1,.99,1.025,.52,1.74,2.81))
    x += a.band(531,12100)*.57 + .76*a.band(160,1370)
    x *= a.hit(0,.69,.025)
    return x[::-1] if reverse else x


def sounds():
    yield 'Latch', [('Bolt',latch(False))]
    yield 'Hinge L', [('Near',hinge(0))]
    yield 'Hinge R', [('Far',hinge(1))]
    yield 'Chain', [('Iron',chain(0)),('Brass',chain(1))]
    for i,label in enumerate(('Gravel','Timber')):
        yield label, [('Left foot',steps(i,0)),('Right foot',steps(i,1))]
    yield 'Scuff', [('Heel',steps(0,2)),('Toe',steps(0,3))]
    for key,fn in [('Wind',wind),('Thunder',storm)]:
        for i,side in enumerate('LR'):
            yield key+' '+side, [('Wide '+side,fn(i))]
    yield 'Howl', [('Near',howl()),('Far',howl(1))]
    yield 'Call', [('Answer',cry(True))]
    yield 'Shriek', [('High',cry(False))]
    yield 'Door slam', [('Wood',latch(True))]
    yield 'Bell', [('Tower',chimes(False))]
    yield 'Breath', [('Air',airrush(False)),('Backwards',airrush(True))]
    yield 'Chuckle', [('Short',formant(0)),('Dark',formant(1))]
    yield 'Cackle', [('Long',formant(2))]
    yield 'Crack', [('Lightning',crack())]
    yield 'Chime', [('Metal',chimes(True))]
    yield 'Comet', [('Down',sky(False))]
    yield 'Swell', [('Up',sky(True))]
