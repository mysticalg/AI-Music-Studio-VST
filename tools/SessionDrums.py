"""Alternate tunings, electronic toms and original session percussion for VEC."""
import numpy as np
from StageVoices import Stage, SR


def body(kit, short):
    a = Stage(.49, 23 + kit + 9*short)
    if kit == 5:
        f = a.sweep((0,320),(.004,217),(.018,150),(.032,126),(.045,103),(.066,82),
                    (.091,68),(.109,59),(.15,51),(.198,49),(.45,48))
        env = a.sweep((0,0),(.001,.72),(.012,1),(.039,.91),(.088,.59),(.13,.41),
                      (.196,.29),(.271,.156),(.338,.064),(.385,.022),(.449,0))
        y = env*(a.tone(f,-.42)+.065*a.tone(f*2,.2))
        y += .17*a.band(3580,5740)*a.hit(0,.006,.00021) + .033*a.band(6510,15260)*a.hit(0,.018)
        y += .27*a.tone(209+.33*f)*a.hit(0,.011)
        y = np.tanh(1.36*y)
    elif kit == 9:
        pitch = 47 + 183*np.exp(-a.t/.020) + 142*np.exp(-a.t/.0025)
        y = a.tone(pitch)*a.hit(0,.155,.00068)+a.hit(0,.026)*.19*a.band(776,4460)
        y += .52*a.hit(0,.048)*a.tone(96+99*np.exp(-a.t/.027))
        y = np.tanh(1.48*y)
    elif kit == 7:
        f = a.sweep((0,244),(.004,155),(.014,104),(.02,94),(.034,70),(.041,53),(.048,66),
                    (.061,68),(.087,54),(.125,52))
        env = a.sweep((0,0),(.002,.47),(.008,.91),(.013,1),(.03,.84),(.039,.59),(.046,1),
                      (.055,.95),(.067,.37),(.08,.23),(.101,.122),(.14,.035),(.19,0))
        y = env*a.tone(f,-.96)
        y += .21*a.tone(f*1.53,-1.5)*a.hit(.0001,.022,.0012)
        y += .23*a.hit(0,.006,.00012)*a.band(2150,4490) + .13*a.hit(0,.004)*a.band(3280,8540)
        y += .182*a.tone(221+f)*a.hit(0,.013)
        y = y[:round(.209*SR)]
    else:
        f = a.sweep((0,255),(.003,192),(.009,144),(.017,102),(.024,82),(.033,70),(.044,63),
                    (.054,62),(.064,44),(.073,43),(.079,55),(.111,55),(.124,43))
        env = a.sweep((0,0),(.002,.21),(.009,.37),(.017,.72),(.022,1),(.03,.93),(.04,.79),
                      (.052,.58),(.063,.124),(.068,.097),(.074,.23),(.083,.39),(.091,.42),
                      (.099,.31),(.107,.22),(.116,.054),(.124,.009),(.162,0))
        y = env*a.tone(f,-.61)+.18*a.tone(f*1.32,-2.48)*a.hit(0,.017)
        y += .065*a.band(1950,3550)*a.hit(0,.007,.00022) + .04*a.band(4770,10020)*a.hit(0,.004)
        y += .022*a.band(7740,15100)*a.hit(.0001,.016,.00021)+.034*a.band(1250,2490)*a.hit(0,.009)
        y += .046*a.hit(0,.014)*a.tone(277+f*1.62)
        y = y[:round(.183*SR)]
    if short:
        y = y[:round(.182*SR)]*a.sweep((0,.97),(.04,1),(.086,.16),(.129,.02),(.17,0))[:round(.182*SR)]
    return y


def snap(kit, alt):
    a = Stage(.41,221+kit+alt*13)
    initial, settle, ring, tail = {1:(171,123,.028,.029),5:(266,211,.031,.059),
                                    7:(190,155,.036,.052),9:(346,119,.041,.072)}[kit]
    f = settle + (initial-settle)*np.exp(-a.t/(.026 if kit==9 else .013))
    y = a.tone(f * (.89 if alt else 1),-.6)*a.hit(0,ring,.0016)
    y += .44*a.tone(1.53*f)*a.hit(0,ring*.82) + .23*a.tone(2.29*f)*a.hit(.001,.017)
    z = .42*a.band(2100,5600) + .27*a.band(3950,10600) + .28*a.band(850,1700)
    if kit == 1:
        y += .27*a.tone(329+56*np.exp(-a.t/.004))*a.hit(0,.029)
        z = .24*a.band(2100,6200) + .19*a.band(6100,11200) + .098*a.band(641,2590)
    elif kit == 5:
        z += .54*a.band(1560,2130)
    elif kit == 7:
        z = .13*a.band(611,1881) + .18*a.band(3690,6190) + .093*a.band(6800,10500)
    y *= .26 if alt else 1.
    y += .49*a.band(4220,11700)*a.hit(0,.0048,.00015)
    y += .17*a.band(530,2300)*a.hit(0,.008,.0001)
    y += z*(a.hit(.0001,tail,.0006)+.34*a.hit(.011,tail*1.15,.004))
    if alt or kit == 9:
        y += z*.24*a.sweep((0,0),(.026,.94),(.109,.79),(.184,.38),(.208,0))
    return np.tanh(1.25*y)


def neon(kit,pad):
    n = pad-49
    a = Stage(.88,270+kit*3+pad)
    low = [53,68,85,112,155,87,112,133,197,268][n]
    tau = (.061 if kit == 9 else .104)
    v = {9:1.05,5:.86,1:1.,7:.91}[kit]
    f = low*v + (1.7*low+49)*np.exp(-a.t/tau)
    f += 45*np.exp(-a.t/.007)
    env = a.hit(0,.15 if n<5 else .064,.0018)
    y = a.tone(f)*env + .22*a.tone(f*1.016,.64)*env
    y += .19*a.tone(f*1.63)*a.hit(0,.074,.003)
    y += .29*a.band(353,1950)*a.hit(0,.039)+.13*a.band(1060,6110)*a.hit(0,.024)
    if kit == 9:
        y += .39*a.band(1780,4420)*a.hit(0,.018,.0004)
        if n >= 5:
            z = a.tone(low*(1+3.54*np.exp(-a.t/.027)))*a.hit(0,.198)
            y = .53*y + z
    return np.tanh(y*1.41)


def hands(kit):
    a = Stage(.39,319+kit)
    burst = sum(a.hit(t,.0053,.00039)*v for t,v in [(0,.78),(.006,.7),(.012,.96),
                                                       (.018,.62),(.023,.78),(.035,.55)])
    center = {1:1140,5:1720,7:963,9:839}[kit]
    y = a.band(center*.68,center*1.36) + .56*a.band(2230,5120) + .22*a.band(4810,10800)
    x = np.tanh((burst+.38*a.hit(.022,.056))*y*1.31)
    return x * a.hit(0,.14,.00024)


def brass(kit,pad):
    long = pad == 43
    air = pad == 47
    d = .134 if long else .035 if air else .022
    a = Stage(d*6.6,373+pad+kit)
    hz = {1:(6170,7051,8120,11900),5:(7742,10688,6895,5586),7:(6150,6630,8150,11821),
          9:(3211,4310,6732,9123)}[kit]
    x = np.zeros_like(a.t)
    for i,f in enumerate(hz):
        v = f*(.86 if air else 1)
        for j in range(6):
            x += a.tone(v*a.rng.uniform(.983,1.017),j*.83) * a.hit(0,a.rng.uniform(.67,1.3)*d,.00031) * .31
    x += a.band(4810,13520)*a.hit(0,d,.0002)*.85 + a.band(1940,7740)*a.hit(0,d*.78)*.33
    if air:
        x *= (.51+.49*a.tone(37+8*a.gust(34)))
    if long:
        x *= a.sweep((0,.92),(.037,.78),(.071,1.03),(.123,1.33),(.17,.31),(.38,.026))
    return x


def session(kit, base, clock, filt):
    for pad,(title,entry) in enumerate(base,36):
        menu = []
        if pad in (36,37):
            title = 'Bass drum' if pad==36 else 'Short kick'
            y = body(kit,pad==37)
            menu.append(('Rebound',clock(y,.907)))
        elif pad in (38,39):
            title = 'Snare' if pad==38 else 'Wires'
            y = snap(kit,pad==39)
            menu.append(('Down tune',clock(y,.84)))
        elif pad == 40:
            y = hands(kit)
        elif pad in (42,43,47):
            title = {42:'Closed hat',43:'Loose hat',47:'Shaker'}[pad]
            y = brass(kit,pad)
            menu.append(('Soft tip',clock(brass(kit,pad),.937)))
        elif pad >= 49 and (kit == 9 or (kit==7 and pad<54)):
            y = neon(kit,pad)
            if pad>=54:
                title = ['Laser','Zap','Zip','Clave','Blip'][pad-54]
            menu.append(('Hard',np.tanh(y*2.05)))
        else:
            ratio = {1:.973,5:1.142,7:1.095,9:.814}[kit]
            if kit == 1:
                ratio = {48:1.271,57:1.0218,58:1.016}.get(pad,ratio)
            if kit == 7:
                ratio = {41:1.951,46:.992}.get(pad,ratio)
            y = clock(entry[0][1],ratio)
            if kit == 7 and pad==41:
                a = Stage(len(y)/SR,130)
                y = y*.32 + a.tone(3187)*a.hit(0,.011,.00043) + .24*a.band(2880,4140)*a.hit(0,.019)
            if kit == 1 and pad in (57,58,48):
                menu.append(('Muted',y*np.exp(-np.arange(len(y))/(SR*.042))))
            if kit == 9 and pad==45:
                title = 'Reverse'
                y = y[::-1]
            if kit == 5:
                y = filt(y,13100,2,'lowpass')
        yield title,[(title,y)]+menu
