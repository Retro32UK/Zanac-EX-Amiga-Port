#!/usr/bin/env python3
"""The Amiga sound effects, all synthesised: build/sfx.bin for the A500, build/sfx2.bin (longer, brighter, in a room) for the AGA machines.
build/sfx.head: room for the sounds in chip memory; then for both sets the count and for each effect offset, words, period, frames, volume, priority.
The sounds are 8 bits. amiga/music.c says which of the game's sounds they stand for, and plays them.
   mksfx.py wav DIR   also writes each one as a wav file"""
import os, struct, sys, wave
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R)
PAL = 3546895; SR = 44100
def T(s): return np.arange(int(SR * s)) / SR
def sweep(f): return 2 * np.pi * np.cumsum(f) / SR             # the phase for a frequency that moves
def noise(n, seed): return np.random.default_rng(seed).uniform(-1, 1, n)
def saw(p): return 2 * ((p / (2 * np.pi)) % 1) - 1
def filt(x, f, q=.8, kind='lp'):
    """a filter with two poles whose corner moves"""
    f = np.broadcast_to(np.minimum(np.asarray(f, float), SR / 6.5), x.shape); g = 2 * np.sin(np.pi * f / SR); lo = bp = 0.0; y = np.empty(len(x)); d = 1 / q
    for i in range(len(x)):
        lo += g[i] * bp; hi = x[i] - lo - d * bp; bp += g[i] * hi; y[i] = lo if kind == 'lp' else bp if kind == 'bp' else hi
    return y
def e(t, k): return np.exp(-t * k)
def crackle(n, seed, rate, k):                                  # bits that fall down afterwards
    r = np.random.default_rng(seed); y = np.zeros(n)
    for p in np.cumsum(r.exponential(SR / rate, int(3 * rate * n / SR) + 9)).astype(int):
        if p < n: m = min(n - p, 500); y[p:p + m] += r.uniform(.2, 1) * r.choice((-1, 1)) * np.exp(-np.arange(m) / r.uniform(20, 160)) * np.sin(np.arange(m) * r.uniform(.12, .7))
    return y * np.exp(-np.arange(n) / SR * k)
def boom(s, seed, f0, f1, k, top, sub, drive=2.2, bits=60, att=.0015):
    """an explosion: a crack, noise through a filter that closes, a body that drops from f0 to f1 Hz, falling bits. Most of it lies
    between 80 and 2000 Hz, where a television has a voice."""
    t = T(s); n = len(t); z = noise(n, seed); u = np.minimum(1, t / att); m = lambda x: x / np.sqrt((x[:n // 3] ** 2).mean())
    a = m(filt(z, 420 + top * e(t, k * 1.6) + 900 * e(t, k * .5), .9) * e(t, k)); g = m(filt(noise(n, seed + 4), 330 + 500 * e(t, k), 1.6, 'bp') * e(t, k * .75))
    b = m((np.sin(sweep(f1 + (f0 - f1) * e(t, 9))) + .35 * np.sin(sweep(2 * f1 + 2 * (f0 - f1) * e(t, 9)))) * e(t, k)); c = filt(noise(n, seed + 1), 3000., .7, 'hp') * e(t, 60)
    x = .42 * a + .30 * g + .34 * sub * b + .5 * c + .7 * crackle(n, seed + 3, bits, k * .5); y = np.tanh(drive * x * u); return y * (.35 + .65 * e(t, k * .4))
def room(x, secs, wet, seed):
    n = int(SR * secs); t = np.arange(n) / SR; h = noise(n, seed) * np.exp(-t * 6.9 / secs); h = filt(h, 3500 * e(t, 3 / secs) + 300, .7); h[:int(.007 * SR)] = 0; h /= np.sqrt((h ** 2).sum())
    x = np.concatenate([x, np.zeros(n * 2 // 3)]); L = 1 << (len(x) + n).bit_length(); f = np.fft.rfftfreq(L, 1 / SR)
    w = np.fft.irfft(np.fft.rfft(x, L) * np.fft.rfft(h, L) / (1 + (160 / np.maximum(f, 1)) ** 4), L)[:len(x)]
    return x + wet * w * np.abs(x).max() / np.abs(w).max()

def shot(level):                                                # thin, double, heavy: a falling pulse with a click in front
    s = (.075, .095, .125)[level]; t = T(s); top, low, k = ((2600, 420, 34), (2300, 300, 28), (1900, 170, 22))[level]
    f = low + (top - low) * e(t, k); p = sweep(f); y = np.tanh(2.2 * np.sin(p + 1.6 * np.sin(2 * p) * e(t, 25)))
    if level: q = sweep(f * 1.012 + 9); y = .6 * y + .5 * np.tanh(2 * np.sin(q + 1.2 * np.sin(q)))
    if level == 2: y += .8 * np.sin(sweep(70 + 260 * e(t, 30))) * e(t, 14)
    return np.tanh(1.5 * (y * e(t, 15 - 3 * level) + .3 * filt(noise(len(t), 5 + level), 5000., .8, 'bp') * e(t, 90))) * np.minimum(1, (s - t) / .012)
def zap():                                                      # the special weapon: heard four times a second for as long as the button is held, so short and soft
    t = T(.13); p = sweep(300 + 900 * e(t, 24)); y = np.sin(p + 1.1 * np.sin(1.5 * p) * e(t, 20)) + .45 * np.sin(2.01 * p + .6 * np.sin(p)) * e(t, 25)
    return np.tanh(1.2 * filt(y, 900 + 3600 * e(t, 22), 1.1)) * np.minimum(1, t / .003) * e(t, 17) * np.minimum(1, (.13 - t) / .02)
def wave_():                                                    # the fifth weapon at its strongest: a wall of energy
    t = T(.55); p = sweep(130 + 420 * t / .55); y = saw(p) + saw(1.01 * p + 1) + saw(.503 * p + 2) + .8 * noise(len(t), 30)
    return np.tanh(1.3 * filt(y, 500 + 3800 * np.sin(np.pi * np.minimum(1, t / .5)) ** 2, 3.0)) * np.minimum(1, t / .02) * e(t, 3.4) * (.75 + .25 * np.sign(np.sin(2 * np.pi * 24 * t)))
def ping():                                                     # it holds
    t = T(.11); y = sum(a * np.sin(2 * np.pi * f * t) * e(t, k) for f, a, k in ((1870, 1, 38), (2963, .8, 48), (4410, .6, 62), (5630, .4, 80), (640, .6, 45)))
    return np.tanh(1.1 * (y + .5 * filt(noise(len(t), 40), 4000., 1, 'bp') * e(t, 150)))
def spit():                                                     # an enemy fires: lower and rounder than any shot of one's own
    t = T(.2); p = sweep(190 + 520 * e(t, 20) * (1 + .3 * np.sin(2 * np.pi * 60 * t))); return np.tanh(1.8 * filt(np.sin(p) + .5 * np.sin(1.5 * p) + .5 * noise(len(t), 50) * e(t, 30), 1900 * e(t, 6) + 300, 1.6)) * e(t, 11)
def plasma():
    t = T(.5); m = np.sin(sweep(38 + 120 * t)); p = sweep(170 + 190 * np.sin(np.pi * np.minimum(1, t / .45)) ** 2); y = np.sin(p + 3.2 * m * e(t, 2)) + .5 * np.sin(2.01 * p + 2 * m)
    return np.tanh(1.7 * y + .25 * filt(noise(len(t), 60), 2500., 2, 'bp')) * np.minimum(1, t / .012) * e(t, 4.6)
def power():                                                    # a chip: an arpeggio of bells that climbs
    t = T(.68); y = np.zeros(len(t))
    for i, n in enumerate((0, 4, 7, 12, 16, 19, 24)):
        a = int(i * .052 * SR); u = t[:len(t) - a]; f = 523.25 * 2 ** (n / 12); y[a:] += (np.sin(2 * np.pi * f * u + 1.3 * np.sin(4 * np.pi * f * u) * e(u, 14)) + .35 * np.sin(2 * np.pi * 2.004 * f * u)) * e(u, 7.5 if i == 6 else 11) * np.minimum(1, u * 900)
    return np.tanh(1.1 * y)
def blip(up):
    t = T(.07); f = 880 if up else 660; y = np.where(t < .028, np.sin(2 * np.pi * f * t), np.sin(2 * np.pi * f * 1.5 * t)); return np.tanh(2.5 * y) * e(t, 26)
def bomb():                                                     # everything on the screen goes: it is drawn in, then let loose
    t = T(.16); s = filt(noise(len(t), 80), 300 + 5000 * (t / .16) ** 2, 2.5, 'bp') * (t / .16) ** 2; s = s / np.abs(s).max() * .6
    return np.concatenate([s, boom(1.2, 81, 210, 46, 3.2, 7500, 1.1, 2.0, 110)])
def death():                                                    # one's own ship: a howl that falls into the explosion
    x = boom(1.1, 91, 250, 52, 3.2, 6000, 1.0, 1.7, 70); t = T(1.1); p = sweep(75 + 900 * e(t, 4.2)); return np.tanh(x + .55 * filt(saw(p) + saw(1.013 * p), 400 + 4000 * e(t, 4), 2) * e(t, 3.4) * (.6 + .4 * np.sin(2 * np.pi * 27 * t)))

# name, sound, rate on the A500 and on AGA, volume, priority, room for AGA (seconds, how much)
FX = [('shot1', lambda: shot(0), 14, 22, 30, 2, None), ('shot2', lambda: shot(1), 14, 22, 34, 2, None), ('shot3', lambda: shot(2), 14, 22, 38, 2, None),
      ('zap', zap, 12.5, 22, 28, 1, None), ('wave', wave_, 11, 20, 44, 3, None),
      ('kill', lambda: boom(.40, 71, 260, 85, 8, 6500, .8, 1.6), 11, 20, 50, 4, (.35, .25)), ('ground', lambda: boom(.62, 75, 200, 62, 5.6, 4200, 1.1, 1.8, 80), 10, 18, 56, 5, (.4, .25)),
      ('big', lambda: boom(1.0, 85, 240, 50, 3.6, 7000, 1.1, 1.9, 90), 9.5, 18, 64, 7, (.6, .3)), ('death', death, 9.5, 18, 64, 9, (.7, .3)), ('bomb', bomb, 9.5, 18, 64, 8, (.7, .3)),
      ('ping', ping, 15, 22, 30, 2, None), ('spit', spit, 11, 20, 38, 2, None), ('plasma', plasma, 10, 20, 42, 3, None), ('power', power, 13, 22, 48, 6, (.4, .22)),
      ('up', lambda: blip(1), 14, 22, 40, 1, None), ('down', lambda: blip(0), 14, 22, 40, 1, None)]
def make(which, x, wd=None):
    data = bytes(4); tab = b''; names = []          # the mixer of the AGA machines has one rate, period 203
    for (n, _, r1, r2, vol, prio, rm), y in zip(FX, x):
        if which and rm: y = room(y, rm[0], rm[1], 7)
        per = 203 if which else round(PAL / 1000 / r1); sr = PAL / per; L = 1 << (len(y) - 1).bit_length() + 1; f = np.fft.rfftfreq(L, 1 / SR)
        y = np.fft.irfft(np.fft.rfft(y, L) * (f > 25) / (1 + (f / (sr * .46)) ** 24), L)[:len(y)]
        y = np.interp(np.arange(0, len(y) - 1, SR / sr), np.arange(len(y)), y); y = y / np.abs(y).max()
        if n in ('kill', 'ground', 'big', 'death', 'bomb'): y = np.tanh(2.4 * y) / np.tanh(2.4)         # as loud as eight bits allow
        lv = np.abs(y) > .012; y = y[:len(y) - lv[::-1].argmax()]; k = min(len(y) // 6, 400); y[-k:] *= np.linspace(1, 0, k)
        y = y[:len(y) & ~1]; y = y * 127 + np.random.default_rng(9).uniform(-.5, .5, len(y)) * (np.abs(y) > .004); d = np.clip(np.round(y), -127, 127).astype(np.int8); d[:2] = 0; d[-2:] = 0
        tab += struct.pack('>IHHHBB', len(data), len(d) // 2, per, int(len(d) * per / PAL * 50) + 2, vol, prio); data += d.tobytes()
        S = np.abs(np.fft.rfft(d.astype(float))) ** 2; g = np.fft.rfftfreq(len(d), 1 / sr); a = lambda lo, hi: round(100 * S[(g >= lo) & (g < hi)].sum() / S.sum())
        if wd: print('  %-7s %5d bytes %5.2f s, rms %3d; below 150 Hz %2d%%, 150-600 %2d%%, 600-2500 %2d%%, above %2d%%' % (n, len(d), len(d) / sr, np.sqrt((d.astype(float) ** 2).mean()), a(0, 150), a(150, 600), a(600, 2500), a(2500, 1e9)))
        if wd: w = wave.open('%s/%s%d.wav' % (wd, n, which + 1), 'wb'); w.setparams((1, 1, int(sr), 0, 'NONE', '')); w.writeframes((d.astype(int) + 128).astype(np.uint8).tobytes()); w.close()
    data += bytes(-len(data) % 4); return struct.pack('>HH', len(FX), 0) + tab, data
wd = sys.argv[2] if len(sys.argv) > 2 else None
x = [f[1]() for f in FX]
t = [make(w, x, wd) for w in (0, 1)]
room_ = max(os.path.getsize('build/samples.bin') + len(t[0][1]), len(t[1][1]) + 1400) + 3 & ~3       # AGA machines do not need the plain instruments: their effects go there
room2 = len(t[1][1]) + 1400 + 3 & ~3; open('build/room2.h', 'w').write('#define ROOM2 %d\n' % room2); open('build/sfx.head', 'wb').write(struct.pack('>I', room_) + t[0][0] + t[1][0]); open('build/sfx.bin', 'wb').write(t[0][1]); open('build/sfx2.bin', 'wb').write(t[1][1])
print('effects: %d; %d bytes, %d for AGA; room for all sounds %d' % (len(FX), len(t[0][1]), len(t[1][1]), room_))
