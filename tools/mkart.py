#!/usr/bin/env python3
"""The moving things for the AGA chips, drawn again in up to 21 colours: build/art.bin, loaded as part of aga.bin.
   listing/shapes.bin holds every 16 x 16 shape the game was seen to show, as amiga/native.c makes them (16 rows of 4 words;
   tests/shapes.py collects them). Each gets a painted version here; the program finds it by what the old shape looks like, and
   draws the old one if there is none. Every material of the old picture has a ramp of colours; a rounded body is thought up from
   the outline and the parts, and lit from the upper left."""
import os, struct, sys, zlib
import numpy as np
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# colours 0-15: the game's own, of which only 1 4 5 6 7 never change; 16-31 are ours
FIX = {1: 0xff2200, 4: 0xff6622, 5: 0x22bbff, 6: 0xffdd00, 7: 0xffffff}
def edt(m):                                                   # distance of each pixel to the nearest outside
    n = len(m); i = np.arange(n); d2 = (i[:, None] - i[None]) ** 2; g = np.where(m, 1e6, 0)
    g = (g[None] + d2[:, :, None]).min(1); return np.sqrt((g[:, None, :] + d2[None]).min(2))
def blur(a, s):
    k = np.exp(-np.arange(-5, 6) ** 2 / (2 * s * s)); k /= k.sum()
    for _ in range(2): a = np.apply_along_axis(lambda v: np.convolve(np.pad(v, 5, 'edge'), k, 'valid'), 0, a).T
    return a
OWN = [0x0a0c1a, 0x1c2642, 0x384c70, 0x6480a6, 0x9cb8d8, 0xd6e8f6,   0x0c3480, 0x1670cc, 0x88e2ff,   0x380a0a, 0x9c2c10, 0xffac68, 0x6e3c0a, 0xc4860e, 0xfff29a, 0x2a9ce8]
HALO = 31; K, N1, N2, S1, S2, S3, B0, B1, B3, R0, R1, O3, G0, G1, Y3, T1 = range(16, 32); W = 7
RAMP = {7: [N2, S1, S2, S3, W, W, W], 5: [B0, B0, B1, 5, 5, B3, W], 3: [K, K, K, N1, N1, N2, S1], 0: [K, K, K, N1, N1, N2, S1], 4: [R0, R1, 4, 4, 4, O3, Y3], 6: [G0, G1, G1, 6, 6, Y3, W], 1: [R0, R1, R1, 1, 1, 4, O3], 8: [K, R0, R0, R1, R1, 1, 4]}
SHINE = set(range(5, 32)) | {58}                                # which of them are flames, shots and shields, and which explosions
GLOW = {32, 33, 34, 35} | set(range(55, 62)) | set(range(83, 99))
FIRE = [55, 56, 57] + list(range(59, 71))
def redrim(q, m):
    P = np.pad(m, 1); inner = P[:-2, 1:-1] & P[2:, 1:-1] & P[1:-1, :-2] & P[1:-1, 2:]; e = m & ~inner; return np.isin(q[e], (1, 8)).mean() > .6
def shape(b):
    w = np.frombuffer(b, '>u2').reshape(16, 4); return sum(((w[:, p][:, None] >> (15 - np.arange(16))) & 1).astype(int) << p for p in range(4))
def nd_open(b):                                                 # how thick the thing is around here
    a = b.copy()
    for _ in range(8): a = np.maximum.reduce([a] + [np.roll(a, d, ax) for d in (1, -1) for ax in (0, 1)]) * (b > 0)
    return a
def fire(q, m, seed):                                           # the discs and rings of the explosions
    r = np.random.default_rng(seed); y, x = np.mgrid[0:16, 0:16] - 7.5; ys, xs = np.where(m); rad = max(2.0, (xs.max() - xs.min() + 1) / 2); cy, cx = ys.mean() - 7.5, xs.mean() - 7.5
    n = blur(np.pad(r.standard_normal((16, 16)), 0), 1.1); n = n / n.std() * .13; d = np.hypot(y - cy + .7, x - cx + .7) / rad + n; f = [W, Y3, Y3, 6, 6, 4, 4, 1, R1, R0]
    out = np.where(m, np.array(f)[np.clip(d * 8.2, 0, 9).astype(int)], 0); return out
def paint(q, m):
    """q: old colours, m: outline; returns colours 0-31"""
    pad = np.pad(m, 2); lab = np.zeros_like(pad, int); Q = np.pad(q, 2)
    body = edt(np.repeat(np.repeat(pad, 4, 0), 4, 1)) / 4; top = max(1.5, min(5, body.max())); h = np.sqrt(np.clip(1 - (1 - np.minimum(body, top) / top) ** 2, 0, 1)) * top * .9
    part = np.zeros_like(body)
    for c in np.unique(q[m]):
        d = edt(np.repeat(np.repeat((Q == c) & pad, 4, 0), 4, 1)) / 4; part = np.maximum(part, np.sqrt(np.minimum(d, 1.6)) * (.95 if c not in (0, 3) else -.35))
    h = blur(h + part, 1.6); gy, gx = np.gradient(h); gy *= 4; gx *= 4; n = np.sqrt(gx * gx + gy * gy + 1); lx, ly, lz = -.52, -.62, .59
    s = (-gx * lx - gy * ly + lz) / n; hv = np.maximum(0, (-gx * -.3 - gy * -.36 + .88) / n) ** 18
    thin = np.clip(1.6 - nd_open(body), 0, 1) * .12; s = .06 + .74 * s + .42 * hv + thin; s = s.reshape(20, 4, 20, 4).mean((1, 3))[2:18, 2:18]
    out = np.zeros((16, 16), int)
    P = np.pad(m, 1)
    for y in range(16):
        for x in range(16):
            if not m[y, x]: continue
            r = RAMP[int(q[y, x])]; v = s[y, x]; low = not P[y + 2, x + 1]; right = not P[y + 1, x + 2]; up = not P[y, x + 1]; left = not P[y + 1, x]
            if (low or right) and not (up and low) and not (left and right): v -= .17
            if (up or left) and not low and not right: v += .1
            out[y, x] = r[int(np.clip(v * 7, 0, 6))]
    return out
def noise(n, r, s): a = blur(r.standard_normal((n, n)), s); return a / a.std()
def blast(size, frames, seed):
    """a ball of fire that swells, tears open, cools and leaves smoke; frames x size x size"""
    r = np.random.default_rng(seed); c = (size - 1) / 2; y, x = np.mgrid[0:size, 0:size] - c; out = []; a, b = noise(size, r, size / 11), noise(size, r, size / 24); ball = [(6.2832 * i / 9 + r.uniform(-.25, .25), r.uniform(.42, .6), r.uniform(.32, .46)) for i in range(9)]
    heat = [W, W, Y3, Y3, 6, 6, O3, 4, 4, 1, R1, R1, R0, G0, N1, K]
    for f in range(frames):
        t = (f + .6) / frames; big = c * min(1, .34 + 1.5 * t ** .8); d = np.full((size, size), 9.0)
        for an, off, rad in ball: d = np.minimum(d, np.hypot(x - np.cos(an) * off * big, y - np.sin(an) * off * big) / (rad * big + .5))
        d = np.minimum(d, np.hypot(x, y) / (big * .62)) + .16 * a + .12 * b; v = d * .55 + t * 1.02 - .16 + .08 * np.roll(b, f, 0); solid = (d < 1.0) & (np.hypot(x, y) < c + .5)
        solid &= (.75 * a + .5 * b) < 3.4 - 4.1 * max(0, t - .22)
        if t > .55: solid &= ((np.mgrid[0:size, 0:size].sum(0) & 1) == 0) | (d < .8 - (t - .55))
        o = np.where(solid, np.array(heat)[np.clip(v * 11.5, 0, 15).astype(int)], 0)
        if size == 48 and f < 5: e = np.abs(np.hypot(x, y) - c * (.52 + .115 * f)); o[~solid & (e < (1.3, 1.1, .8, .6, .5)[f]) & ((f < 3) | (np.mgrid[0:size, 0:size].sum(0) % 2 == 0))] = (W, W, Y3, O3, 4)[f]      # the shock runs ahead
        out.append(o)
    return np.array(out)
def halo(a, m, n, q):
    """a glow around what shines by itself: dithered, thinner outwards; HALO is a colour that beats (amiga/aga.c)"""
    d = edt(~np.pad(m, 6, constant_values=False))[6:22, 6:22]; y, x = np.mgrid[0:16, 0:16]; o = a.copy()
    warm = np.isin(q[m], (1, 4, 6, 8)).mean() > .5; near, far = (R1, R0) if warm else (HALO, B0)
    o[~m & (d <= 1.0)] = near; o[~m & (d > 1.0) & (d < 2.3) & ((x + y) % 2 == 0)] = far; o[~m & (d >= 2.3) & (d < 3.2) & (x % 2 == 0) & (y % 2 == 0)] = far
    return o
# the eight ships (each kind of weapon chip and its level can bring another), drawn by hand: columns 1 to 8 of 16, the ninth is the middle and the rest the mirror image, a step darker
SHIPS = """
..d..... .......W .....d.. .......W .....d.. ...dW... ......W. .......W
..e....W ......dW .....e.. ......dW .....e.d ...eW... ......W. .......W
..e...eW ......eW .....e.. ..d...eW .....e.e ...eW... ......W. ......eW
..W...ep ......ep .....W.. ..e..deW ....bW.W ...ab... ......W. ......eq
.de..eWp ......Wp .....W.. ..e.deWW ....dWaW ..deW... .....eW. .....dWp
.dW..eoq .....dWq ....eW.d ..WdeWWe ....eWdp ..deW..W .....eWn .....eWq
.dW..eoo .....eWo .d..eW.e ..eeWddp ....eWWp ..deW.eW .....eWo .d..deno
.cWa.eWn c....eWo .e..eWdp .dWWdnpq b...eWpq .deWaeWW ....deWq .e..eWeW
.cWaeWWe d...deWn .W..eWpq .eWdnopq d...eWpo .eWdWnqp ....dWnp .W.deWnq
cdWdWWee W..cdWWe .W..eWpo cWedoqpq e...eWWn .dWdWnoq ...deWoq .W.eWdnp
cWedWede W.4deWee .W.deWen cWdnoqqo W..deWWe ..WceWno .a.dWenq dWceWdno
cWdcedcd WcedWWed .WddWWeo cWednooo W.deWWee deWceWbn 1ceWWeno eWceWdbn
cWb.eoba WedeWedd .WdeWeed ceWdnnon WedWWedd dWWceWdb cdWWeWWe cWbWedcb
c4b.co.b W.1eedcb cWeWedcd .deedcnc WeeWedcc cWdbdWWc dWWedeWW bWdWedcW
cb..bn.k e.cddboa c4eWdcdc ..4ddeod c4ee.doa .cbadeec .dWdcbnn ceWWdbbc
b....... c..bdnoa .1.cb.ob ...1c.na .1.d..nc ..cb1c.. cWdb1boo .4deb1ac"""
INK = dict(zip('.kabcdeWnoqprR14OyY', (0, K, N1, N2, S1, S2, S3, W, B0, B1, 5, B3, R0, R1, 1, 4, O3, 6, Y3)))
DARK = {W: S3, S3: S2, S2: S1, S1: N2, N2: N1, N1: K, B3: 5, 5: B1, B1: B0, B0: N1, 4: R1, 1: R0, O3: 4}; LIGHT = {S3: W, S2: S3, S1: S2, N2: S1, B1: 5, 5: B3, B0: B1}
def ships(plain):
    """what each shape of the ship, upright or leaning, becomes: {old shape: colours}. The leaning ones are made as shipbob() in amiga/native.c does it"""
    rows = [l.split() for l in SHIPS.split('\n')[1:]]; out = {}; flash = {}
    FROM = ((255, 0, 1, 2, 4, 5, 6, 7, 8, 9, 11, 13, 15, 255, 255, 255), (255, 255, 0, 2, 4, 5, 6, 7, 8, 10, 12, 15, 255, 255, 255, 255)); dn, up, dk = (0x0018, 0x0030, 0x1800, 0x0c00), (0, 0x3000, 0, 0x000c), (0x0078, 0x0070, 0x1e00, 0x0e00)
    for s in range(8):
        a = np.zeros((16, 16), int)
        for y in range(16):
            h = [INK[c] for c in rows[y][s]]
            for i in range(8): a[y, 1 + i] = h[i]; a[y, 15 - i] = h[i] if i == 7 else DARK.get(h[i], h[i])
        old = shape(plain[s]); out[plain[s]] = a; flash[(old > 0).tobytes()] = a
        for v in range(4):
            col = [0] * 16
            for i in range(16):
                c = FROM[v & 1][i]; col[15 - i if v & 2 else i] = None if c == 255 else 15 - c if v & 2 else c
            def bend(p, pic):
                q = np.zeros((16, 16), int); flat = np.zeros((16, 16), int)
                for x in range(16):
                    if col[x] is None: continue
                    b = 0x8000 >> x; flat[:, x] = p[:, col[x]]
                    q[:, x] = np.concatenate([[0], flat[:-1, x]]) if dn[v] & b else np.concatenate([flat[1:, x], [flat[15, x] if not pic else 0]]) if up[v] & b else flat[:, x]
                    if up[v] & b and not pic: q[15, x] = 0
                    if dk[v] & b: q[:, x] = [DARK.get(c, c) for c in q[:, x]] if pic else np.where(q[:, x] == 7, 5, q[:, x])
                    elif pic and v & 1 and (x < 7 if not v & 2 else x > 8): q[:, x] = [LIGHT.get(c, c) for c in q[:, x]]
                return q
            q = bend(old, 0); m = bend((old > 0) * 1, 0) > 0
            w = np.zeros((16, 4), '>u2')
            for pl in range(4): w[:, pl] = [int(''.join(str(c >> pl & 1) for c in rr), 2) for rr in q]
            out[w.tobytes()] = bend(a, 1); flash[m.tobytes()] = out[w.tobytes()]
    return out, flash
HOT = {W: W, S3: W, S2: B3, S1: HALO, N2: HALO, N1: B1, K: B0, B0: B1, B1: 5, 5: B3, B3: W, 4: Y3, 1: O3, R0: 4, R1: 4}        # hit, or just back: electric
def dome(m):
    """half of the shield: four thin arcs in the original, here one dome of light, bright at its edge and thinner inwards"""
    a = np.zeros((16, 16), int)
    for x in range(16):
        ys = np.where(m[:, x])[0]
        if len(ys):
            for y in range(ys[0], ys[-1] + 1): k = (ys <= y).sum() - 1; a[y, x] = (W, B3, 5, HALO)[k] if y in ys else ((B3, HALO, B1)[k] if (x + y) % 2 == 0 or k == 0 else 0)
    return a
def main():
    sh = open(R + '/listing/shapes.bin', 'rb').read(); sh = [sh[i:i + 128] for i in range(0, len(sh), 128)]; art = []
    odd = lambda q: bool(set(np.unique(q)) & {2, 9, 10, 11, 12, 13, 14, 15}); plain = [shape(b) for b in sh]; plain = [q for q in plain if q.any() and not odd(q)]; burning = {(plain[n] > 0).tobytes() for n in FIRE}
    serial = [5]; ship, flash = ships([b for b in sh if shape(b).any() and not odd(shape(b))][:5] + sh[385:388]); found = 0
    for b in list(sh) + [b for b in ship if b not in sh]:
        q = shape(b); w = np.frombuffer(b, '>u2').reshape(16, 4); m = q > 0
        if b in ship: found += b in sh; art.append((b, q, m, ship[b])); continue
        if m.tobytes() in flash and (odd(q) or q.max() < 7): art.append((b, q, m, np.vectorize(lambda c: HOT.get(c, c))(flash[m.tobytes()]))); continue
        if not m.any() or odd(q) and not (m.tobytes() in burning and redrim(q, m)): continue            # flashing, in colours that change: stays as it is
        n = serial[0]; serial[0] += 1
        if b in sh[388:392]: art.append((b, q, m, dome(m))); continue
        if n in SHINE or q.max() == 3 and m.sum() < 40: a = np.choose(q, [0, 1, 1, K, 4, B3, 6, 7, R1] + [0] * 7)
        elif m.tobytes() in burning and redrim(q, m): a = fire(q, m, n)
        else: a = paint(q, m)
        if n in SHINE or n in GLOW: a = halo(a, m, n, q)
        art.append((b, q, m, a))
    print('ships: %d shapes, %d of them seen; flashing: %d' % (len(ship), found, sum(1 for a in art if a[2].tobytes() in flash and a[0] not in ship))); return art
BIG, SMALL = (48, 11, 5), (32, 10, 23)
def words(a, n): return np.packbits(np.stack([(a >> p) & 1 for p in range(n)], 1).astype(np.uint8), axis=2).tobytes()       # planes line by line
def key(b):                                                     # as in amiga/aga.c
    h = 0
    for (v,) in struct.iter_unpack('>I', b): h = ((h << 7 | h >> 25) + v) & 0xffffffff
    return h
def parts():
    """for tools/mkaga.py: the table of shapes, the explosions, the light they throw on the ground"""
    art = main(); slot = [0] * 1024; data = b''; seen = {}
    for i, (b, q, m, a) in enumerate(art):
        h = key(b); assert h not in seen; seen[h] = 1; s = h & 1023
        while slot[s]: s = s + 1 & 1023
        slot[s] = i + 1; data += struct.pack('>I', h) + words(a, 5)
    fire = b''.join(words(f, 5) for z in (BIG, SMALL) for f in blast(*z))
    bay = np.array([[0]]);
    for _ in range(3): bay = np.block([[4 * bay, 4 * bay + 2], [4 * bay + 3, 4 * bay + 1]])
    lights = b''
    for size, levels in ((64, (1.0, 1.25, 1.1, .9, .65, .4)), (32, (.55, .7, .85, 1.0)), (96, (1.0, 1.3, 1.15, .9, .5))):
        y, x = np.mgrid[0:size, 0:size] - (size - 1) / 2; d = np.hypot(x, y * 1.05) / (size / 2)
        for i, l in enumerate(levels):
            v = np.clip(l * (1 - d ** 1.3), 0, 1) * (d < 1)
            if size > 32: R = .3 + .155 * i; v = np.clip(v * (1, .9, .62, .45, .3, .2)[i] + (.5, .95, .95, .8, .6, 0)[i] * np.exp(-((d - R) / .085) ** 2), 0, 1) * (d < 1)       # a wave of light that runs outwards over the ground
            lights += np.packbits((v * 64 > np.tile(bay, (size // 8, size // 8)) + .5).astype(np.uint8), axis=1).tobytes()
    return struct.pack('>1024H', *slot) + data, fire, lights
if __name__ == '__main__':
    art = main(); print(len(art), 'shapes painted')
    if len(sys.argv) > 1:
        col = [0] * 32
        for k, v in FIX.items(): col[k] = v
        col[16:] = OWN; C = np.array([[v >> 16, v >> 8 & 255, v & 255] for v in col], np.uint8); O = np.array([[(v >> 8) * 17, (v >> 4 & 15) * 17, (v & 15) * 17] for v in (0, 0xf20, 0xf, 0x202, 0xf62, 0x2bf, 0xfd0, 0xfff, 0x920) + (0,) * 7], np.uint8)
        n = int(sys.argv[2]) if len(sys.argv) > 2 else 24; pick = art[int(sys.argv[3]):int(sys.argv[4])] if len(sys.argv) > 4 else art; H = (len(pick) + n - 1) // n; im = np.full((H * 36, n * 18, 3), (40, 44, 60), np.uint8)
        for i, (b, q, m, a) in enumerate(pick):
            y, x = i // n * 36 + 1, i % n * 18 + 1; im[y:y + 16, x:x + 16][m] = O[q][m]; im[y + 17:y + 33, x:x + 16][a > 0] = C[a][a > 0]
        e = np.concatenate([np.concatenate(list(np.pad(blast(*BIG), ((0, 0), (0, 0), (0, 2)))), 1), np.pad(np.concatenate(list(np.pad(blast(*SMALL), ((0, 0), (0, 0), (0, 2)))), 1), ((0, 0), (0, 210)))]); k = np.full(e.shape + (3,), (24, 60, 50), np.uint8); k[e > 0] = C[e][e > 0]; Image.fromarray(k).resize((k.shape[1] * 3, k.shape[0] * 3), 0).save(sys.argv[1] + '-blast.png')
        z = int(sys.argv[5]) if len(sys.argv) > 5 else 4; Image.fromarray(im).resize((im.shape[1] * z, im.shape[0] * z), 0).save(sys.argv[1])
