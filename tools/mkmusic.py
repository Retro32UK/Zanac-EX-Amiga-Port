#!/usr/bin/env python3
"""The Amiga soundtrack: synthesises the instruments, runs the game's own music code to get the notes of each tune,
arranges them for four Paula channels and writes build/music.bin (rows) and build/samples.bin.

   channel 0 lead, 1 bass, 2 chords / arpeggio / echo, 3 drums. One row = 6 frames of 50 = a sixteenth at 125 beats a minute.
   mkmusic.py wav DIR also writes what it sounds like (a simple Paula model, without sound effects)."""
import math, os, struct, subprocess, sys
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R)
PAL = 3546895.0
rng = np.random.default_rng(1986)

# ---------------------------------------------------------------- instruments: name -> (data, loop start or None, samples a cycle)
INS, ORDER = {}, []
def add(name, x, loop=None, spc=0, peak=127):
    x = np.asarray(x, float); x = x / np.abs(x).max() * peak
    if len(x) & 1: x = x[:-1]
    if loop is None: x[-64:] *= np.linspace(1, 0, 64)
    if loop != 0: x[0:2] *= .5
    INS[name] = (np.round(x).astype(np.int8), loop, spc); ORDER.append(name)

def additive(spc, cycles, attack, bright, amp, partials, seed, odd=1.0, hmax=None):
    """Harmonics whose level falls with a cutoff that moves (bright(t), t in cycles); the last `cycles` cycles loop seamlessly
    because every partial makes a whole number of turns in them. partials: list of (offset in turns a loop, level)."""
    r = np.random.default_rng(seed); n = spc * (attack + cycles); t = np.arange(n) / spc
    y = np.zeros(n); c = bright(np.minimum(t, attack)); hm = hmax or spc // 2 - 1
    for k in range(1, hm + 1):
        a = (1.0 / k) * (odd if k % 2 == 0 else 1) / (1 + (k / c) ** 4)
        for off, lv in partials:
            m = off if k > 1 else 0                 # the fundamental stays steady: that is the weight of the bass
            y += a * lv * np.sin(2 * np.pi * (k + m / cycles) * t + (r.uniform(0, 1.5) if off else 0))
    return np.tanh(1.4 * y * amp(t) / np.abs(y).max()), spc * attack

def drums():
    sr = PAL / 214
    def T(s): return np.arange(int(sr * s)) / sr
    def hp(x, n=1):
        for _ in range(n): x = np.diff(x, prepend=0)
        return x
    t = T(.24); ph = 2 * np.pi * np.cumsum(47 + 190 * np.exp(-t * 38) + 500 * np.exp(-t * 220)) / sr
    k = np.tanh(2.6 * np.sin(ph) * np.exp(-t * 9)) + .35 * hp(rng.standard_normal(len(t))) * np.exp(-t * 300)
    add('kick', k)
    t = T(.23); ph = 2 * np.pi * np.cumsum(185 + 160 * np.exp(-t * 60)) / sr; nz = rng.standard_normal(len(t))
    s = np.tanh(1.6 * (.9 * np.sin(ph) * np.exp(-t * 22) + .55 * hp(nz) * np.exp(-t * 15) + .25 * nz * np.exp(-t * 30)))
    add('snare', s)
    t = T(.12); nz = rng.standard_normal(len(t))
    add('ghost', .5 * np.sin(2 * np.pi * 210 * t) * np.exp(-t * 45) + .6 * hp(nz) * np.exp(-t * 38))
    def metal(t): return sum(np.sign(np.sin(2 * np.pi * f * t + f)) for f in (3170, 4210, 5333, 6027, 7411, 2713))
    t = T(.05); add('hat', hp(metal(t) + 2 * rng.standard_normal(len(t)), 2) * np.exp(-t * 85))
    t = T(.2); add('ohat', hp(metal(t) + 2 * rng.standard_normal(len(t)), 2) * np.exp(-t * 17))
    t = T(.62); add('crash', (hp(metal(t) * .7 + 3 * rng.standard_normal(len(t)))) * np.exp(-t * 6.5))
    t = T(.22); ph = 2 * np.pi * np.cumsum(105 + 120 * np.exp(-t * 25)) / sr
    add('tom', np.tanh(2 * np.sin(ph) * np.exp(-t * 12)) + .15 * hp(rng.standard_normal(len(t))) * np.exp(-t * 90))

def chord(iv, seed):
    """Detuned saws on several notes through a closing filter; root 220 Hz at period 214."""
    sr = PAL / 214; n = int(sr * .46); t = np.arange(n) / sr; r = np.random.default_rng(seed); y = np.zeros(n)
    for i in iv:
        for d in (-.0045, .0045):
            f = 220 * 2 ** (i / 12) * (1 + d)
            for k in range(1, int(7600 / f)):
                y += np.sin(2 * np.pi * f * k * t + r.uniform(0, 6.28) * (k > 1)) / k / (1 + (f * k / (700 + 4800 * np.exp(-t * 9))) ** 4)
    return np.tanh(1.3 * y / np.abs(y).max()) * np.minimum(1, t * 400) * np.exp(-t * 4.2)

def instruments():
    drums()
    x, l = additive(128, 32, 20, lambda t: 5 + 34 * np.exp(-t / 5), lambda t: 1 + .25 * np.exp(-t / 3), [(0, 1), (1, .7), (-2, .5)], 5, .85, 48)
    add('bass', x, l, 128)
    x, l = additive(32, 128, 40, lambda t: 7 + 9 * np.exp(-t / 14), lambda t: np.minimum(1, t / 2) * (1 + .2 * np.exp(-t / 12)), [(0, 1), (1, .8), (-1, .6)], 7, .55)
    add('lead', x, l, 32)
    x, l = additive(16, 128, 64, lambda t: 6 + 4 * np.exp(-t / 20), lambda t: np.minimum(1, t / 3) * (1 + .2 * np.exp(-t / 20)), [(0, 1), (1, .8), (-1, .6)], 8, .55)
    add('leadhi', x, l, 16)
    for n, iv, s in (('min', (0, 3, 7, 12), 1), ('maj', (0, 4, 7, 12), 2), ('sus', (0, 5, 7, 12), 3)): add(n, chord(iv, s))
    x, _ = additive(32, 64, 32, lambda t: 2.2 + 11 * np.exp(-t / 14), lambda t: np.minimum(1, t) * np.exp(-t / 34), [(0, 1), (1, .5)], 11, .35)
    add('pluck', x, None, 32)
    x, _ = additive(16, 96, 64, lambda t: 2 + 6 * np.exp(-t / 30), lambda t: np.minimum(1, t / 2) * np.exp(-t / 60), [(0, 1), (1, .5)], 12, .35)
    add('pluckhi', x, None, 16)
    x, _ = additive(8, 64, 0, lambda t: 9 + 0 * t, lambda t: 1 + 0 * t, [(0, 1), (1, .8), (-1, .5)], 13, .6)
    add('jingle', x, 0, 8)

def room(x, secs, wet, seed, dark=.5, gate=None):
    """the same in a room: a tail of decaying noise, with the bass left out of it"""
    sr = PAL / 214; n = int(sr * secs); g = np.random.default_rng(seed); t = np.arange(n) / sr; h = g.standard_normal(n) * np.exp(-t * 6.9 / secs)
    for i in range(1, n): h[i] = dark * h[i - 1] + (1 - dark) * h[i]
    h[:int(.008 * sr)] = 0; h /= np.sqrt((h ** 2).sum()); L = 1 << (len(x) + n).bit_length(); f = np.fft.rfftfreq(L, 1 / sr)
    w = np.fft.irfft(np.fft.rfft(x, L) * np.fft.rfft(h, L) / (1 + (220 / np.maximum(f, 1)) ** 4), L)[:len(x)]
    if gate: w *= np.clip((gate - np.arange(len(x)) / sr) / .04, 0, 1)
    return x + wet * w * np.abs(x).max() / max(np.abs(w).max(), 1e-9)

def instruments2():
    """The same instruments for machines with room for them (build/samples2.bin, part of aga.bin): longer, thicker, in a room.
    Names, order and samples a cycle are those of the first set, so that the tunes fit both."""
    sr = PAL / 214; g = np.random.default_rng(2026)
    def T(s): return np.arange(int(sr * s)) / sr
    def hp(x, n=1):
        for _ in range(n): x = np.diff(x, prepend=0)
        return x
    t = T(.34); ph = 2 * np.pi * np.cumsum(43 + 150 * np.exp(-t * 34) + 620 * np.exp(-t * 200)) / sr
    k = np.tanh(3.1 * np.sin(ph) * np.exp(-t * 6.2)) + .3 * np.tanh(2 * np.sin(2 * ph)) * np.exp(-t * 26) + .45 * hp(g.standard_normal(len(t))) * np.exp(-t * 260); add('kick', np.tanh(1.15 * room(k, .16, .10, 1)) * np.minimum(1, (.34 - t) * 9), peak=96)
    t = T(.36); ph = 2 * np.pi * np.cumsum(178 + 170 * np.exp(-t * 55)) / sr; nz = g.standard_normal(len(t))
    s = 1.0 * np.sin(ph) * np.exp(-t * 19) + .45 * np.sin(1.62 * ph) * np.exp(-t * 26) + .55 * hp(nz) * np.exp(-t * 13) + .3 * nz * np.exp(-t * 26) + .5 * hp(g.standard_normal(len(t))) * np.exp(-t * 160)
    add('snare', np.tanh(1.7 * room(s, .5, .42, 2, .35, .33)), peak=104)
    t = T(.17); nz = g.standard_normal(len(t)); add('ghost', peak=112, x=room(.5 * np.sin(2 * np.pi * 205 * t) * np.exp(-t * 42) + .6 * hp(nz) * np.exp(-t * 34), .25, .3, 3))
    def metal(t): return sum(np.sign(np.sin(2 * np.pi * f * t + f)) for f in (3170, 4210, 5333, 6027, 7411, 2713, 4817, 6641))
    t = T(.07); add('hat', hp(metal(t) + 2 * g.standard_normal(len(t)), 2) * (np.exp(-t * 95) + .25 * np.exp(-t * 40)))
    t = T(.34); add('ohat', hp(metal(t) + 2 * g.standard_normal(len(t)), 2) * (.6 * np.exp(-t * 20) + .4 * np.exp(-t * 9)), peak=104)
    t = T(.78); add('crash', room(hp(metal(t) * .8 + 3 * g.standard_normal(len(t))) * (.5 * np.exp(-t * 14) + .5 * np.exp(-t * 4.2)), .8, .3, 4), peak=100)
    t = T(.36); ph = 2 * np.pi * np.cumsum(98 + 135 * np.exp(-t * 22)) / sr
    add('tom', np.tanh(1.8 * room(np.sin(ph) * np.exp(-t * 9) + .3 * np.sin(1.5 * ph) * np.exp(-t * 18) + .2 * hp(g.standard_normal(len(t))) * np.exp(-t * 90), .4, .28, 5)), peak=104)
    x, l = additive(128, 56, 28, lambda t: 5.5 + 40 * np.exp(-t / 6) + 1.5 * np.sin(2 * np.pi * np.maximum(t - 28, 0) / 56) ** 2, lambda t: 1 + .3 * np.exp(-t / 3), [(0, 1), (1, .7), (-1, .6), (3, .35)], 5, .85, 56)
    add('bass', x, l, 128)
    x, l = additive(32, 320, 48, lambda t: 8 + 9 * np.exp(-t / 14), lambda t: np.minimum(1, t / 2) * (1 + .22 * np.exp(-t / 12)), [(0, 1), (2, .75), (-2, .75), (5, .4), (-4, .4)], 7, .6)
    add('lead', x, l, 32)
    x, l = additive(16, 320, 80, lambda t: 6.5 + 4 * np.exp(-t / 20), lambda t: np.minimum(1, t / 3) * (1 + .22 * np.exp(-t / 20)), [(0, 1), (1, .75), (-1, .75), (3, .4), (-2, .4)], 8, .6)
    add('leadhi', x, l, 16)
    for n, iv, sd in (('min', (0, 3, 7, 12), 1), ('maj', (0, 4, 7, 12), 2), ('sus', (0, 5, 7, 12), 3)):
        n2 = int(sr * .6); t = np.arange(n2) / sr; q = np.random.default_rng(sd); y = np.zeros(n2)
        for i in iv:
            for d, lv in ((-.0075, .7), (-.0025, 1), (.003, 1), (.0085, .7)):
                f = 220 * 2 ** (i / 12) * (1 + d)
                for k in range(1, int(7900 / f)): y += lv * np.sin(2 * np.pi * f * k * t + q.uniform(0, 6.28) * (k > 1)) / k / (1 + (f * k / (800 + 5600 * np.exp(-t * 8))) ** 4)
        add(n, np.tanh(1.5 * room(y / np.abs(y).max() * np.minimum(1, t * 500) * np.exp(-t * 3.6), .6, .3, 6 + sd)))
    x, _ = additive(32, 96, 64, lambda t: 2.4 + 13 * np.exp(-t / 16), lambda t: np.minimum(1, t) * np.exp(-t / 42), [(0, 1), (1, .6), (-1, .4)], 11, .4)
    add('pluck', x, None, 32)
    x, _ = additive(16, 160, 100, lambda t: 2.2 + 6 * np.exp(-t / 34), lambda t: np.minimum(1, t / 2) * np.exp(-t / 72), [(0, 1), (1, .6), (-1, .4)], 12, .4)
    add('pluckhi', x, None, 16)
    x, _ = additive(8, 64, 0, lambda t: 9 + 0 * t, lambda t: 1 + 0 * t, [(0, 1), (1, .8), (-1, .5)], 13, .6)
    add('jingle', x, 0, 8)

# ---------------------------------------------------------------- the notes of the original
def original(sound, rows, delay=0):
    """One row = 6 frames: for each voice (starts a note?, note or None, noise)"""
    o = subprocess.run(['build/tunedump', 'zanacex.rom', str(sound), str(rows * 6 + delay)], capture_output=True, text=True, check=True).stdout.splitlines()
    fr = [[tuple(map(int, q.split(','))) for q in l.split()] for l in o]; out = []
    for i in range(rows):
        row = []
        for v in range(6):
            q = fr[i * 6 + delay][v]; on = q[0] and q[5] == 0 and q[13] == q[7]
            row.append((bool(on), None if not q[0] or not q[1] or not q[0] & 1 else q[1] + q[2] - 1, bool(q[0] & 2)))
        out.append(row)
    return out
MIDI = 21                                           # the game's note 0 is 27.5 Hz

def per(name, midi):
    d, l, spc = INS[name]; f = 440 * 2 ** ((midi - 69) / 12)
    p = PAL / f / spc if spc else 214 * 2 ** ((57 - midi) / 12)
    return int(round(p))
def fit(lo, hi, midi, top):
    n = lo if per(lo, midi) >= 126 else hi
    while per(n, midi) < 126: midi -= 12
    while midi > top: midi -= 12
    return n, midi

DR = {'K': ('kick', 64), 'k': ('kick', 44), 'S': ('snare', 60), 's': ('ghost', 30), 'h': ('hat', 26), 'H': ('hat', 38), 'o': ('ohat', 34), 'C': ('crash', 52), 'T': ('tom', 56), 't': ('tom', 56)}
BEATS = {                                           # own patterns
    'drive':  ['K.hkS.h.KkhkS.hs', 'K.hkS.hkh.KkS.hs'],
    'break':  ['K.K.S.hsHsKKS.hs', 'K.KhS.hs.sK.HsSs'],
    'half':   ['K.h.h.h.S.h.h.ks', 'K.h.hkh.S.h.hsh.'],
    'four':   ['K.ohKsohK.ohKsoh', 'K.oSK.ohK.oSKsoS'],
    'march':  ['K.hhS.hhKkhhS.ho', 'K.hhS.hkh.KhS.ss'],
}
FILLS = ['K.hkS.hsSsKTSTtS', 'K.K.SsKsSsSsTTtt', 'K.hkS.KkTTttSsSS']
BASS = {                                            # R root, O octave up, 5 fifth, - let it ring, . nothing new but stop
    'roll':   ['R-RRO-R-RRO-RROR', 'R-RRO-R-RRO-5-RO'],
    'gallop': ['R-RRR-RRR-RRO-5R', 'R-RRR-RRR-RRO-RO'],
    'off':    ['R-.RO-.RR-.RO-5R', 'R-.RO-.RR-.R5-OR'],
}
STAB = {'a': '..X..X....X..X..', 'b': 'X..X..X...X..X..', 'c': '..X...X...X...X.', 'long': 'X.......X.......', 'none': '................'}

def arrange(sound, rows, intro=0, lead=0, root=2, bass='roll', beat='drive', stab='a', arp=None, up=0, delay=0, split=False, crash=True, form=None, basslo=33):
    """form: one letter for each 8 bars, choosing the variation: a plain, b fuller"""
    src = original(sound, rows, delay); out = []
    allpc = {n % 12 for r in src for on, n, z in r if n is not None}
    ld_last = [None] * 8
    for i in range(rows):
        bar, s = divmod(i, 16); r = src[i]; cells = [None] * 4; half = i - i % 8
        # harmony of this half bar
        rn = next((src[j][root][1] for j in range(half, half + 8) if j < rows and src[j][root][1] is not None), 24)
        low = rn
        if bass == 'orig': low = min(src[j][root][1] for j in range(i - i % 16, min(rows, i - i % 16 + 16)) if src[j][root][1] is not None)
        pcs = {src[j][v][1] % 12 for j in range(half, min(rows, half + 8)) for v in range(5) if src[j][v][1] is not None}
        a, b = (low + 3) % 12, (low + 4) % 12
        q = 'min' if a in pcs and b not in pcs else 'maj' if b in pcs and a not in pcs else 'min' if a in allpc and b not in allpc else 'maj' if b in allpc and a not in allpc else 'sus'
        # lead
        on, n, z = r[lead]
        if on:
            if n is None: cells[0] = ('off', 0, 0)
            else:
                m = n + MIDI + up; pedal = split and s & 1 and not (bar % 4 == 3 and s > 8)
                nm, m = fit('lead', 'leadhi', m, 93); cells[0] = (nm, m, 26 if pedal else 44)
        # bass: an octave or more under the original's
        base = low + MIDI
        while base >= basslo + 12: base -= 12
        while base < basslo: base += 12
        if bass == 'orig':
            on, n, z = r[root]
            if on and n is not None:
                m = n + MIDI
                while m >= basslo + 24: m -= 12
                while m < basslo: m += 12
                cells[1] = ('bass', m, 64)
            elif s % 4 == 3 and bar % 2: cells[1] = ('bass', base, 46)
        else:
            c = BASS[bass][bar % 2][s]
            if c in 'RO5': cells[1] = ('bass', base + {'R': 0, 'O': 12, '5': 7}[c], 64 if c == 'R' else 54)
            elif c == '.': cells[1] = ('off', 0, 0)
        # chords, then the original's own arpeggio, then an echo of the lead in what is left
        cm = low + MIDI
        while cm >= 63: cm -= 12
        while cm < 51: cm += 12
        if STAB[stab][s] == 'X': cells[2] = (q, cm, 38)
        elif arp is not None and r[arp][0] and r[arp][1] is not None:
            nm, m = fit('pluck', 'pluckhi', r[arp][1] + MIDI + 12, 88); cells[2] = (nm, m, 34)
        elif i >= 3 and out[i - 3][0] and out[i - 3][0][0] != 'off' and STAB[stab][s - 1] != 'X':
            nm, m = fit('pluck', 'pluckhi', out[i - 3][0][1], 93); cells[2] = (nm, m, 24)
        # drums
        p = FILLS[bar // 8 % 3] if bar % 8 == 7 else BEATS[beat][bar % 2] if bar % 4 != 3 else BEATS[beat][1]
        c = p[s]
        if c in DR: cells[3] = (DR[c][0], 57 + (-3 if c == 't' else 3 if c == 'T' else 0), DR[c][1])
        if crash and i % 128 == 0: cells[3] = ('crash', 57, 52)
        out.append(cells)
    return out, intro

def tunes():
    T = {}
    T[1] = arrange(1, 256, beat='break', stab='a', arp=1)
    a, _ = arrange(7, 32, lead=2, root=3, bass='gallop', beat='march', stab='b', arp=3)
    T[7] = (a + T[1][0], 32)
    T[2] = arrange(2, 288, root=1, bass='gallop', beat='four', stab='b', up=12)       # the last area
    T[3] = arrange(3, 128, root=1, bass='off', beat='drive', stab='a', split=True)
    T[10] = arrange(10, 264, lead=2, root=4, bass='gallop', beat='break', stab='a', arp=3)
    T[25] = arrange(25, 192, bass='roll', beat='four', stab='c', arp=1, up=12)
    T[26] = arrange(26, 160, bass='orig', beat='half', stab='long', up=12)
    T[29] = arrange(29, 512, bass='gallop', beat='break', stab='a', arp=1)
    T[31] = arrange(31, 128, root=1, bass='orig', beat='march', stab='c', up=12)
    T[32] = arrange(32, 256, bass='orig', beat='half', stab='a', arp=1)
    T[33] = arrange(33, 224, bass='orig', beat='drive', stab='b')
    return T

def write(T):
    """music.bin: 36 longs (offset of the tune or 0), then the offset of the table; a tune: rows, loop row, then rows of 4 cells: instrument + 1 (255 stops), entry of the table; there period, volume
    samples.bin: count, then (offset, words, loop offset, loop words) for each instrument, then the data"""
    head = [0] * 36; body = b''; pers = []
    for t, (rows, loop) in sorted(T.items()):
        head[t] = 148 + len(body); body += struct.pack('>HH', len(rows), loop)
        for r in rows:
            for c in r:
                if c is None: body += bytes(2)
                elif c[0] == 'off': body += b'\xff\0'
                else:
                    p = per(c[0], c[1]); assert 124 <= p < 1400, (t, c, p)
                    if (p, c[2]) not in pers: pers.append((p, c[2]))
                    body += bytes([ORDER.index(c[0]) + 1, pers.index((p, c[2]))])
    assert len(pers) < 256; open('build/music.bin', 'wb').write(struct.pack('>37I', *head, 148 + len(body)) + body + b''.join(struct.pack('>HH', *q) for q in pers))
    bank('build/samples.bin'); print('music: %d tunes, %d bytes' % (len(T), len(body) + 148 + 4 * len(pers)))

def mixrate():
    """The drums of the second set at the one rate of the mixer (period 203: 350 samples a tick), the toms in their two pitches."""
    def at(x, p, peak):
        x = x.astype(float); L = 1 << len(x).bit_length() + 1; n = int(len(x) * p / 203); y = np.fft.irfft(np.fft.rfft(x, L) * (1 / (1 + (np.fft.rfftfreq(L) / (.47 * min(1, p / 203))) ** 24)), L)[:len(x)]
        y = np.interp(np.arange(n) * 203 / p, np.arange(len(x)), y); y = y / np.abs(y).max() * peak; y[-64:] *= np.linspace(1, 0, 64); return np.round(y[:n & ~1]).astype(np.int8), None, 0
    tom = INS['tom'][0]
    for n in ORDER[:6]: INS[n] = at(INS[n][0], 214, np.abs(INS[n][0].astype(int)).max())
    INS['tom'] = at(tom, 180, 104); INS['tomlow'] = at(tom, 254, 104); ORDER.append('tomlow')

def bank(name):
    d = bytes(4); tab = b''; have = {}         # the same sound under two names is there once
    for n in ORDER:
        x, l, _ = INS[n]; q = x.tobytes(); o = have.setdefault(q, len(d)); d += q if o == len(d) else b''
        tab += struct.pack('>IHIH', o, len(x) // 2, o + l if l is not None else 0, (len(x) - l) // 2 if l is not None else 1)
    d += bytes(-len(d) % 4); tab = struct.pack('>HH', len(ORDER), len(d) // 4) + tab; tab += bytes(-len(tab) % 4)
    open(name, 'wb').write(tab + d); print('%s: %d instruments, %d bytes' % (name, len(ORDER), len(d)))

def wav(T, d):
    import wave
    sr = 28000
    for t, (rows, loop) in T.items():
        n = int(len(rows) * .12 * sr); ch = np.zeros((4, n)); cur = [None] * 4
        for i, r in enumerate(rows):
            a, b = int(i * .12 * sr), min(n, int((i + 1) * .12 * sr))
            for c in range(4):
                if r[c]: cur[c] = None if r[c][0] == 'off' else [r[c], 0.0]
                if cur[c]:
                    (nm, m, v), pos = cur[c]; x, l, _ = INS[nm]; step = PAL / per(nm, m) / sr
                    p = pos + np.arange(b - a) * step; cur[c][1] = pos + (b - a) * step
                    if l is not None: p = np.where(p >= len(x), l + (p - l) % (len(x) - l), p)
                    k = p.astype(int); ok = k < len(x); ch[c, a:b] = np.where(ok, x[np.minimum(k, len(x) - 1)], 0).astype(float) * v / 64
        L, Rr = ch[0] + ch[3], ch[1] + ch[2]
        y = np.stack([.75 * L + .25 * Rr, .25 * L + .75 * Rr], 1) / 256 * 32000 * .9
        w = wave.open('%s/tune%02d.wav' % (d, t), 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes(np.clip(y, -32767, 32767).astype('<i2').tobytes()); w.close()
        if t in (1, 32): print('   channel rms', ' '.join('%s %.1f' % (nm, np.sqrt((c ** 2).mean())) for nm, c in zip(('lead', 'bass', 'chords', 'drums'), ch)), ' clipped %.3f%%' % (100 * (np.abs(y) > 32767).mean()))
        S = np.abs(np.fft.rfft(y.sum(1))) ** 2; f = np.fft.rfftfreq(n, 1 / sr); tot = S[f > 20].sum()
        print('tune %2d %5.1f s, rms %5d; share below 150 Hz %2d%%, 150-600 %2d%%, 600-2500 %2d%%, above %2d%%' % ((t, n / sr, np.sqrt((y ** 2).mean())) + tuple(round(100 * S[(f > a) & (f <= b)].sum() / tot) for a, b in ((20, 150), (150, 600), (600, 2500), (2500, 14000)))))

if __name__ == '__main__':
    import mkmetal
    instruments(); INS['tomlow'] = INS['tom']; ORDER.append('tomlow'); names = list(ORDER); mkmetal.add(INS, ORDER, False); T = tunes(); write(T); mkmetal.write(ORDER)
    first = [(n, INS[n][2]) for n in ORDER]
    if len(sys.argv) > 2 and sys.argv[1] == 'wav': wav(T, sys.argv[2])
    INS.clear(); ORDER.clear(); instruments2(); assert first[:len(ORDER)] == [(n, INS[n][2]) for n in ORDER]
    if len(sys.argv) > 2 and sys.argv[1] == 'wav2': wav(T, sys.argv[2])
    mixrate(); assert ORDER == names; mkmetal.add(INS, ORDER, True); bank('build/samples2.bin')
