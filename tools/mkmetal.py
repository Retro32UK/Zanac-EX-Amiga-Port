#!/usr/bin/env python3
"""The third soundtrack: hardcore. Every sound is synthesised here (strings, distortion, a loudspeaker cabinet, a drum kit, people shouting) and
every riff is our own; it is in the manner of the hardcore bands of the American Midwest and copies none of them.
   channel 0 guitar with the bass under it, 1 the same played a second time, 2 leads, squeals and shouts, 3 drums. A bar is 16 rows; each has its own speed.
   mkmusic.py calls add() for both sets of instruments and write() for the songs (build/metal.bin).   mkmetal.py wav DIR [2]: what it sounds like"""
import os, struct, sys
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAL = 3546895.; SR = 44100; BASE = 280           # BASE: the period at which guitars sound their lowest note, B1
def noise(n, s): return np.random.default_rng(s).uniform(-1, 1, n)
def T(s): return np.arange(int(SR * s)) / SR
def fft(x, h):                                   # a filter given as the response at each frequency
    L = 1 << (len(x) + 4000).bit_length(); f = np.maximum(np.fft.rfftfreq(L, 1 / SR), 1); return np.fft.irfft(np.fft.rfft(x, L) * h(f), L)[:len(x)]
def hp(f, c, n=2): s = 1j * f / c; return (s / (1 + s)) ** n
def lp(f, c, n=2): return 1 / (1 + 1j * f / c) ** n
def peak(f, c, g, q): s = 1j * (f / c - c / f) * q; return 1 + g / (1 + s)
def rate(x, r):                                  # to the rate r, nothing above its half
    x = fft(x, lambda f: 1 / (1 + (f / (.45 * r)) ** 20)); n = int(len(x) * r / SR); return np.interp(np.arange(n) * SR / r, np.arange(len(x)), x)
def norm(x, p=127): return x / np.abs(x).max() * p
def pluck(t, f, k0, k1, seed, spread=0, turn=None):
    """a string: partials that die the sooner the higher they are"""
    g = np.random.default_rng(seed); y = np.zeros(len(t))
    for k in range(1, int(5200 / f)):
        for o in ((0,) if not spread else (0, spread)):
            q = k * f + o * (1 + k % 3); q = round(q * turn) / turn if turn else q
            y += abs(np.sin(np.pi * k * .13)) / k ** .8 * np.sin(2 * np.pi * q * t + g.uniform(0, 6.28)) * (k1 + (1 - k1) * np.exp(-t * (k0 * (1 + .18 * k))))
    return y / 2.2
def cab(x): return fft(x, lambda f: hp(f, 95) * peak(f, 130, .5, 1.4) * peak(f, 420, -.4, 1.) * peak(f, 1500, 1.3, .8) * peak(f, 2900, 1.6, 1.) * lp(f, 6000, 4))
def loud(x, g=2.4): return np.tanh(g * x / np.abs(x).max())          # the desk is in the red as well
def amp(x, gain, tight=150):                     # two valves, the second one lopsided
    x = fft(x, lambda f: hp(f, tight, 1) * peak(f, 900, 1.2, .7)); x = np.tanh(gain * x); x = fft(x, lambda f: hp(f, 60, 1) * lp(f, 7500, 1)); return cab(np.tanh(2.4 * x + .25) - .245)
def bass(t, f, k0, k1, seed, turn=None):
    x = pluck(t, f, k0, k1, seed, 0, turn); return fft(np.tanh(2.2 * x), lambda f: lp(f, 1500, 2) * hp(f, 38, 1))
def pick(t, seed): return .35 * fft(noise(len(t), seed), lambda f: hp(f, 1800)) * np.exp(-t * 260)
F0 = PAL / BASE / 205                            # 205 samples a cycle: loops are whole numbers of cycles

def guitar(kind, take, big):
    if kind == 'chug':                           # the hand lies on the strings
        t = T(.27 if big else .19); x = sum(a * pluck(t, F0 * r, 15, .0, 10 * take + i) for i, (r, a) in enumerate(((1, 1), (1.498, .8), (2, .6)))); y = amp(x + pick(t, take), 9, 120) + .7 * bass(t, F0, 4, 0, 5 + take); y = loud(y, 3) * np.exp(-t * 7.5)
        return rate(y * np.minimum(1, (t[-1] - t) * 60), PAL / BASE), None
    cyc = 48 if big else 24; loop = cyc / F0; att = 20 / F0 if big else 10 / F0; t = np.arange(int(SR * (att + 2 * loop)) + 9) / SR
    iv = {'open': ((1, 1), (1.5, .9), (2, .7)), 'dis': ((2, 1), (2.125, .95), (2.83, .8), (1, .5))}[kind]
    x = sum(a * pluck(t, round(F0 * r * loop) / loop, 7, .5, 10 * take + i + 40, 1 / loop, loop) for i, (r, a) in enumerate(iv)); y = amp(x + pick(t, take + 7), 8, 130) + (.6 if kind == 'open' else .35) * bass(t, F0, 3, .7, 8 + take, loop)
    y = rate(loud(y), PAL / BASE); a = int(round(205 * (20 if big else 10))) & ~1; n = 205 * cyc; y = y[:a + n]; return y, a
def lead(big):
    f = 4 * F0; cyc = 192 if big else 96; loop = cyc / f; att = .12; t = np.arange(int(SR * (att + 2 * loop))) / SR
    v = lambda c: np.sin(2 * np.pi * (round(c * loop) / loop) * t); x = sum(np.abs(np.sin(np.pi * k * .18)) / k * np.sin(k * (2 * np.pi * f * t + .22 * v(5.5) * np.minimum(1, t / att)) + k) for k in range(1, 14)); y = amp(x * .5 + pick(t, 3), 7, 300)
    y = rate(y, PAL / BASE); a = int(att * PAL / BASE) & ~1; n = int(round(205 * cyc / 4)) & ~1; return y[:a + n], a
def squeal(big):                                 # a harmonic pinched with the thumb, and the arm
    t = T(.75 if big else .5); f = F0 * 4; b = np.minimum(1, t / .05); p = 2 * np.pi * np.cumsum(f * (1 + .028 * np.sin(2 * np.pi * 6.5 * t) * b + .06 * (1 - np.exp(-t * 6)))) / SR
    x = .9 * np.sin(5 * p) + .55 * np.sin(6 * p + 1) + .4 * np.sin(p) + .4 * np.sin(10 * p); return rate(amp(x * np.exp(-t * 1.5) + pick(t, 9), 5, 300) * np.exp(-t * 2.2) * np.minimum(1, (t[-1] - t) * 20), PAL / BASE), None
def formants(x, tr, t):
    y = np.zeros(len(x)); w = 1024; h = np.hanning(w * 2)[:w * 2]          # overlapping pieces, each with the mouth as it stands then
    pad = np.concatenate([np.zeros(w), x, np.zeros(2 * w)]); out = np.zeros(len(pad) + 5000)
    for i in range(0, len(pad) - 2 * w, w):
        u = min(1, max(0, i / len(x))); fr = np.arange(2048 * 2 + 1) * SR / 8192; H = sum(g / (1 + ((fr - (a + (b - a) * u)) / bw) ** 2) for a, b, g, bw in tr); out[i:i + 8192] += np.fft.irfft(np.fft.rfft(pad[i:i + 2 * w] * h, 8192) * H, 8192)[:len(out[i:i + 8192])]
    return out[w:w + len(x)]
def voices(kind, big):
    g = np.random.default_rng(77); s = {'hey': .42, 'scream': .95 if big else .7}[kind]; t = T(s); y = np.zeros(len(t))
    for i in range(6 if kind == 'hey' else 2):
        j = np.interp(t, np.arange(0, s + .02, .012), g.standard_normal(len(np.arange(0, s + .02, .012)))); f0 = g.uniform(190, 330) * (1.12 - .35 * t / s) if kind == 'hey' else (430 + 25 * i) * (1.05 - .25 * (t / s) ** 2)
        p = np.cumsum(f0 * (1 + .03 * j)) / SR + g.uniform(); d = int(g.uniform(0, .022) * SR) if kind == 'hey' else 0
        v = (2 * (p % 1) - 1) * (1 + .7 * np.sign(np.sin(2 * np.pi * np.cumsum(f0 * .5) / SR + i))) + (1.1 if kind == 'hey' else 2.2) * noise(len(t), 80 + i); y += np.concatenate([np.zeros(d), v[:len(v) - d]])
    y = formants(y, ((620, 400, 1, 110), (1750, 2150, .8, 170), (2700, 2800, .5, 260), (3700, 3700, .25, 400)) if kind == 'hey' else ((900, 780, 1, 150), (1500, 1250, .9, 200), (2800, 2700, .8, 300), (3900, 3900, .4, 500)), t)
    y = np.tanh(2.6 * y / np.abs(y).max() * np.minimum(1, t / .025)); return rate(y * np.minimum(1, (s - t) / (.16 if kind == 'hey' else .3)), PAL / BASE), None
def kit(kind, big):
    r = PAL / (203 if big else 230)
    def kick(t): p = 2 * np.pi * np.cumsum(49 + 130 * np.exp(-t * 42) + 900 * np.exp(-t * 330)) / SR; return np.tanh(2.8 * np.sin(p) * np.exp(-t * 15)) + .7 * fft(noise(len(t), 1), lambda f: hp(f, 2200) * lp(f, 6500)) * np.exp(-t * 190)
    def china(t, k): return fft(noise(len(t), 2) + .22 * sum(np.sign(np.sin(2 * np.pi * f * t)) for f in (523, 817, 1249, 1733, 2411, 3307)), lambda f: hp(f, 900, 2) * peak(f, 3400, 1, 1)) * (.55 * np.exp(-t * 18) + .45 * np.exp(-t * k))
    if kind == 'kick': t = T(.24 if big else .17); y = kick(t)
    elif kind == 'snare':                        # tuned high and left to ring
        t = T(.32 if big else .21); p = 2 * np.pi * np.cumsum(262 + 190 * np.exp(-t * 90)) / SR; y = np.sin(p) * np.exp(-t * 17) + .5 * np.sin(1.79 * p) * np.exp(-t * 15) + 1.1 * fft(noise(len(t), 3), lambda f: hp(f, 1300) * lp(f, 7500)) * (np.exp(-t * 17) + .8 * np.exp(-t * 110)); y = np.tanh(2.1 * y)
    elif kind == 'china': t = T(.8 if big else .5); y = np.tanh(1.1 * kick(t) + 1.0 * china(t, 4.5 if big else 6))
    elif kind == 'snac': t = T(.6); y = np.tanh(1.2 * np.sin(2 * np.pi * 262 * t) * np.exp(-t * 17) + fft(noise(len(t), 3), lambda f: hp(f, 1300)) * np.exp(-t * 17) + .8 * china(t, 5))
    return rate(y * np.minimum(1, (t[-1] - t) * 40), r), None
NAMES = ['chug', 'chug2', 'open', 'open2', 'dis', 'dis2', 'mlead', 'squeal', 'hey', 'scream', 'mkick', 'msnare', 'china']
def add(INS, ORDER, big):
    """as INS and ORDER of mkmusic.py. The second player uses the sounds of the first, a little out of tune: a plain A1200 has no room for his own."""
    for n in NAMES:
        two = n[-1] == '2'; b = n.rstrip('2')
        if two: INS[n] = INS[b]
        else:
            x, l = guitar(b, 1 + two, big) if b in ('chug', 'open', 'dis') else lead(big) if b == 'mlead' else squeal(big) if b == 'squeal' else voices(b, big) if b in ('hey', 'scream') else kit({'mkick': 'kick', 'msnare': 'snare'}.get(b, b), big)
            x = norm(x)[:len(x) & ~1]; x[:2] *= .5; INS[n] = np.round(x).astype(np.int8), l, 0
        ORDER.append(n)

# ---------------------------------------------------------------- the songs
# a riff: bars of (muted, ringing, dissonant): notes as half tones above B, 0-9 a b c; - stops the string
def G(m, o='', d=''): return m, o.ljust(16, '.'), d.ljust(16, '.')
RIFF = {
 'stomp': [G('0.00..0.0.00....', '....3.......1.0.'), G('0.00..0.0.00....', '....3.......6.5.')],
 'run':   [G('.0.0.0.0.0.0.0.0', '0...0...3...1...'), G('.0.0.0.0.0......', '0...0...5.6.5.3.')],
 'punk':  [G('................', '0.0.0.0.3.3.3.3.'), G('................', '1.1.1.1.6.6.5.3.')],
 'gallop':[G('0.000.000.000.00', ''), G('0.000.000.0.....', '............3.1.')],
 'saw':   [G('0.0.0.0.0.0.....', '............1...', '................'), G('0.0.0.0.0.0.....', '', '............8.6.')],
 'panic': [G('................', '', 'c.c.c.c.b.b.b.b.'), G('0.00.00.........', '', '........6...7...')],
 'drop':  [G('0..0..0.....0.0.', '..........-.....', '........0.......'), G('0..0..0...00....', '........-...1...')],
 'crush': [G('0.....00..0.....', '....-.....-.1...'), G('0.....00..0.0.00', '....-...........', '................')],
 'toll':  [G('................', '0...............'), G('............0.00', '1.......3.......')],
 'climb': [G('0.0.0.0.0.0.0.0.', '..1...3...5...6.'), G('0.0.0.0.........', '..1...3.8.7.6.5.')],
 'swing': [G('0..00..0........', '........3..1..0.'), G('0..00..0........', '........5..6..3.')],
 'halt':  [G('0.-.0.0.-...0000', '........1.......')], 'ring': [G('................', '0...............')], 'hold': [G('................', '................')],
}
# K kick S snare C kick with a china, h H hats, o open hat, T t toms, X crash
DRUM = {'step': ['K.H.S.H.K.K.S.H.', 'K.H.S.HKK.K.S.K.'], 'dbeat': ['K.S.KKS.K.S.KKS.', 'K.S.KKS.K.S.S.SS'], 'gal': ['KhKKS.KKKhKKS.KK', 'KhKKS.KKKhKKS.SS'], 'blast': ['KSKSKSKSKSKSKSKS', 'KSKSKSKSKSKSSSSS'],
        'half': ['C..K..K.S...K.K.', 'C..K..K.S.KKC...'], 'slow': ['C.....KKS.K.C...', 'C.....KKS.K.K.KK'], 'tom': ['T.TtT.TtT.TtT.Tt', 'T.TtT.TtTTttSSSS'], 'bell': ['C...o...S...o...', 'C...o...S.o.S.SS'], 'crash': ['C.C.S.C.C.C.S.C.', 'C.C.S.C.C.S.SSTt'],
        'none': ['................'] * 2, 'count': ['H...H...H...H...'] * 2, 'swing': ['K..KS..KK..KS..K', 'K..KS..KK..KS.SS'], 'roll': ['S.S.S.S.SSSSSSSS'] * 2}
# notes of the lead two octaves up; H shout, A scream, Q squeal, X the dissonance an octave up
LEAD = {'': ['................'], 'tap': ['0.3.6.3.0.3.7.3.', '1.5.8.5.1.6.8.6.'], 'cry': ['c.......b.......', 'a.......8...6...'], 'hey': ['....H.......H...'], 'hey1': ['............H...'], 'aah': ['A...............', '................'], 'q': ['............Q...', '................'],
        'qh': ['................', '........Q.......'], 'alarm': ['X...X...X...X...', 'X.X.X.X.X.X.X.X.'], 'fast': ['036a63036a630367', '158b85158b851587'], 'low': ['0.0.1.0.3.1.0.1.', '0.0.1.0.6.5.3.1.'], 'gang': ['H.......H.......', 'H...H...H.H.H...']}
def S(riff, drum, sp, n, lead='', tr=0): return [(RIFF[riff][i % len(RIFF[riff])], DRUM[drum][(i % 2) if i < n - 1 else 1], LEAD[lead][i % len(LEAD[lead])], sp, tr) for i in range(n)]
A = S('stomp', 'step', 5, 4) + S('stomp', 'step', 5, 4, 'hey1')
SONG = {}
intro = S('ring', 'roll', 6, 1, 'aah') + S('halt', 'tom', 6, 1)
SONG[1] = [A + S('run', 'gal', 5, 4, 'low') + S('panic', 'crash', 5, 4, 'alarm') + S('punk', 'dbeat', 4, 8, 'hey') + S('climb', 'gal', 4, 4, 'tap') + S('halt', 'count', 6, 1, 'aah') + S('drop', 'half', 7, 8, 'gang')
           + S('gallop', 'gal', 5, 4) + S('gallop', 'gal', 5, 4, 'cry') + S('punk', 'blast', 4, 4, 'fast', 1) + S('stomp', 'crash', 5, 4, 'hey') + S('crush', 'slow', 8, 4, 'qh'), 0]
SONG[7] = [intro + SONG[1][0], 2]                # leads into the first
SONG[2] = [S('gallop', 'blast', 4, 4, 'low', 1) + S('panic', 'crash', 5, 4, 'alarm', 1) + S('run', 'gal', 4, 8, 'fast', 1) + S('halt', 'count', 6, 1, 'aah') + S('drop', 'half', 7, 8, 'gang') + S('saw', 'blast', 4, 8, 'cry', 2) + S('crush', 'slow', 8, 4, 'hey', 0), 0]        # the last area
SONG[3] = [S('toll', 'none', 6, 2) + S('toll', 'tom', 6, 2, 'cry') + S('swing', 'swing', 6, 4) + S('swing', 'swing', 6, 4, 'tap') + S('drop', 'half', 6, 4, 'q') + S('climb', 'step', 6, 4, 'cry'), 2]
SONG[10] = [S('gallop', 'gal', 4, 4, '', 2) + S('gallop', 'gal', 4, 4, 'alarm', 2) + S('punk', 'dbeat', 4, 4, 'fast', 2) + S('saw', 'crash', 5, 4, 'hey', 2) + S('panic', 'half', 6, 2, 'aah', 2) + S('drop', 'half', 7, 4, 'gang', 0), 0]
SONG[25] = [S('swing', 'swing', 5, 8, 'hey1', 3) + S('climb', 'step', 5, 4, 'tap', 3) + S('punk', 'dbeat', 4, 4, 'cry', 3) + S('crush', 'slow', 7, 4, 'q', 0), 0]
SONG[26] = [S('toll', 'bell', 8, 4, 'cry') + S('crush', 'slow', 8, 4) + S('crush', 'slow', 8, 2, 'gang') + S('saw', 'step', 6, 4, 'low'), 0]
SONG[29] = [S('run', 'gal', 4, 8, '', 1) + S('run', 'dbeat', 4, 4, 'tap', 1) + S('saw', 'step', 5, 8, 'hey', 1) + S('climb', 'gal', 5, 4, 'fast', 1) + S('panic', 'crash', 5, 4, 'alarm', 1) + S('halt', 'none', 6, 1, 'aah') + S('drop', 'half', 7, 4) + S('crush', 'slow', 8, 4, 'gang')
            + S('punk', 'blast', 4, 8, 'cry', 3) + S('stomp', 'step', 5, 8, 'hey1', 3) + S('swing', 'swing', 5, 4, 'tap', 1), 0]
SONG[31] = [S('panic', 'crash', 5, 2, 'alarm', 3) + S('gallop', 'blast', 4, 4, '', 3) + S('saw', 'gal', 4, 4, 'low', 3), 0]
SONG[32] = [S('drop', 'half', 7, 4) + S('drop', 'half', 7, 4, 'cry') + S('stomp', 'step', 6, 4, 'low') + S('climb', 'gal', 5, 4, 'tap') + S('crush', 'slow', 8, 4, 'qh'), 0]
SONG[33] = [S('saw', 'gal', 4, 8, '', 2) + S('punk', 'dbeat', 4, 8, 'hey', 0) + S('stomp', 'crash', 5, 4, 'tap', 0) + S('panic', 'half', 6, 4, 'q', 0), 0]
V = [64, 56, 48, 40, 32, 26, 20, 14]             # the loudnesses there are
KIT = {'K': ('mkick', 64), 'S': ('msnare', 64), 'C': ('china', 64), 'h': ('hat', 26), 'H': ('hat', 40), 'o': ('ohat', 40), 'T': ('tom', 56), 't': ('tomlow', 56), 'X': ('crash', 56)}
def semi(c): return '0123456789abc'.index(c)
def period(i, cents=0): return int(round(BASE * 2 ** (-(i + cents / 100) / 12)))
def cells(bar):
    """the four channels of a bar: 16 times (instrument, loudness, period), ('off',) or None"""
    (m, o, d), dr, ld, sp, tr = bar; ch = [[None] * 16 for _ in range(4)]
    for i in range(16):
        for c in (0, 1):
            two = '2' * c; q = None
            for s, n, v in ((m, 'chug', 64), (o, 'open', 48), (d, 'dis', 48)):
                if s[i] == '-': q = ('off',)
                elif s[i] != '.': q = (n + two, v, period(min(12, semi(s[i]) + tr), -7 * c))
            ch[c][i] = q
        x = ld[i]
        if x in 'HAQX': ch[2][i] = {'H': ('hey', 64, BASE - 10), 'A': ('scream', 56, BASE), 'Q': ('squeal', 40, BASE), 'X': ('dis', 32, period(12))}[x]
        elif x != '.': ch[2][i] = ('mlead', 40, period(min(12, semi(x) + tr)))
        if dr[i] in KIT: n, v = KIT[dr[i]]; ch[3][i] = (n, v, {'mkick': 230, 'msnare': 230, 'china': 230, 'tom': 180, 'tomlow': 254}.get(n, 214))
    if ld != LEAD[''][0] and '.' == ld[0]: ch[2][0] = ('off',)
    if ld == LEAD[''][0]: ch[2][0] = ('off',)
    return ch
def write(ORDER):
    """metal.bin: 36 words (where a song begins, in words, or 0), where the bars are, where the periods are; a song: bars, the bar it goes back to, then for each bar speed and the numbers of its four patterns;
    a pattern: 16 times instrument (1 on, 255 stop) and number of the period; the loudness is in the top three bits of that: see notes()"""
    pat, pers, body, head = [], [], b'', []
    def num(p):
        b = b''
        for c in p:
            if c is None: b += b'\0\0'
            elif c[0] == 'off': b += b'\xff\0'
            else:
                k = (c[2], V.index(c[1]))
                if k not in pers: pers.append(k)
                b += bytes([ORDER.index(c[0]) + 1, pers.index(k)])
        if b not in pat: pat.append(b)
        return pat.index(b)
    for s in range(36):
        if s not in SONG: head.append(0); continue
        bars, back = SONG[s]; head.append(76 + len(body)); body += struct.pack('>HH', len(bars), back)
        for b in bars: body += bytes([b[3], *[num(p) for p in cells(b)], 0])
    assert len(pat) < 256 and len(pers) < 256; a = 76 + len(body); b = a + 32 * len(pat); out = struct.pack('>38H', *head, a, b) + body + b''.join(pat) + b''.join(struct.pack('>HH', p, V[v]) for p, v in pers)
    open(R + '/build/metal.bin', 'wb').write(out); print('metal: %d songs, %d patterns, %d bytes' % (len(SONG), len(pat), len(out)))
def wav(INS, d, only=None):
    import wave
    r = 28000
    for s, (bars, back) in SONG.items():
        if only and s not in only: continue
        n = sum(16 * b[3] for b in bars) * r // 50; ch = np.zeros((4, n)); cur = [None] * 4; at = 0
        for b in bars:
            q = cells(b)
            for i in range(16):
                e = min(n, at + b[3] * r // 50)
                for c in range(4):
                    if q[c][i]: cur[c] = None if q[c][i][0] == 'off' else [q[c][i], 0.]
                    if cur[c]:
                        (nm, v, p), pos = cur[c]; x, l, _ = INS[nm]; p = 203 if c == 3 and 'snare2' in INS else p; k = pos + np.arange(e - at) * PAL / p / r; cur[c][1] = pos + (e - at) * PAL / p / r
                        if l is not None: k = np.where(k >= len(x), l + (k - l) % (len(x) - l), k)
                        k = k.astype(int); ch[c, at:e] = np.where(k < len(x), x[np.minimum(k, len(x) - 1)], 0).astype(float) * v / 64.
                at = e
        L, Q = ch[0] + ch[3], ch[1] + ch[2]; y = np.stack([.75 * L + .25 * Q, .25 * L + .75 * Q], 1) / 256 * 32000
        w = wave.open('%s/metal%02d.wav' % (d, s), 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(r); w.writeframes(np.clip(y, -32767, 32767).astype('<i2').tobytes()); w.close()
        S_ = np.abs(np.fft.rfft(y.sum(1))) ** 2; f = np.fft.rfftfreq(n, 1 / r); tot = S_[f > 20].sum()
        print('song %2d %5.1f s rms %5d channels %s; below 150 Hz %2d%%, -600 %2d%%, -2500 %2d%%, above %2d%%' % ((s, n / r, np.sqrt((y ** 2).mean()), ' '.join('%.0f' % np.sqrt((c ** 2).mean()) for c in ch)) + tuple(round(100 * S_[(f > a) & (f <= b)].sum() / tot) for a, b in ((20, 150), (150, 600), (600, 2500), (2500, 14000)))))
if __name__ == '__main__':
    sys.path.insert(0, R + '/tools'); import mkmusic as M
    big = len(sys.argv) > 3
    M.instruments2() if big else M.instruments()
    if big: M.mixrate()
    else: M.INS['tomlow'] = M.INS['tom']; M.ORDER.append('tomlow')
    add(M.INS, M.ORDER, big); print({n: len(M.INS[n][0]) for n in NAMES}, sum(len(M.INS[n][0]) for n in NAMES if big or n[-1] != '2')); write(M.ORDER); wav(M.INS, sys.argv[2])
