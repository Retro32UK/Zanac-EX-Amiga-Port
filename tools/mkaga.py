#!/usr/bin/env python3
"""What only machines with the AGA chips load (amiga/aga.c): build/aga.bin. All of it lives in chip memory.
   16 longs: where each part starts; then
   0 backdrops: 256 rows of 6 x 40 bytes, three pictures of two planes that repeat in both directions
   1 title sky: 236 rows of 4 x 112 bytes, each band of clouds repeating after 512 pixels
   2 title copper list    3 words: places in that list    4 the word AGA for the help    5 options screen with three kinds of graphics
   6 two clouds of 2 x 64 pixels as sprites    7 backdrop colours of each area"""
import os, random, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); TOP = 0x42
src = open(R + '/tools/mkgfx.py').read(); G = {}
# parts 8 and 9: the word AGA+ and the options with four kinds, for machines with fast memory; 10 the lines of the logo: place, colour
exec('G = ' + src[src.index("G = {'A'") + 4:src.index("FONT = ")], G); G = G['G']
rng = np.random.default_rng(1986)
BAYER = np.array([[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26], [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
                  [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25], [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]]) / 64
def noise(h, w, beta, lo=1, hi=999, sx=1):                    # smooth, and repeats in both directions
    fy = np.fft.fftfreq(h)[:, None] * h; fx = np.fft.fftfreq(w)[None, :] * w * sx * 256 / w; f = np.hypot(fy * 256 / h, fx); f[0, 0] = 1
    a = np.where((f >= lo) & (f <= hi), f ** -beta, 0) * np.exp(2j * np.pi * rng.random((h, w))); n = np.fft.ifft2(a).real; n -= n.mean(); return n / n.std()
def planes(px, n):                                            # rows x n planes x bytes
    return np.stack([np.packbits((px >> p & 1).astype(np.uint8), axis=1) for p in range(n)], 1)
def dither(v): return (np.floor(v + np.tile(BAYER, (v.shape[0] // 8 + 1, v.shape[1] // 8 + 1))[:v.shape[0], :v.shape[1]])).astype(int)

# ---- 0: backdrops, 320 wide of which 256 show; 0 dark, 1 mist, 2 bright (3 belongs to the sprites)
def stars(px, n, big):
    for _ in range(n): px[rng.integers(256), rng.integers(256)] = 2
    for _ in range(big):
        y, x = rng.integers(256), rng.integers(256); px[y, x] = 2
        for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0)): px[(y + a) % 256, (x + b) % 256] = max(1, px[(y + a) % 256, (x + b) % 256])
back = []
n = noise(256, 256, 1.9, 1, 60); p = np.clip(dither(np.clip(n * .75 + .25, 0, 1.6)), 0, 1); hi = np.clip(dither(np.clip(n * .9 - 1.0, 0, 1)), 0, 1); p = np.where(hi > 0, 2, p); back.append(p)
n = noise(256, 256, 2.0, 1, 90); w = 1 - np.abs(noise(256, 256, 1.7, 2, 40)) * 1.6; v = np.clip(n * .55 + w * .5 - .05, 0, 1); p = np.clip(dither(v), 0, 1); stars(p, 170, 14); back.append(p)
p = np.zeros((256, 256), int); y, x = np.mgrid[0:256, 0:256]                   # far down: girders and pipes
for d, s, wd in ((1, 64, 5), (-1, 64, 5)): t = (x + d * y) % s; p[t < wd] = 1; p[t == 0] = 2
t = y % 128; p[(t > 50) & (t < 62)] = 1; p[t == 51] = 2; p[(t > 50) & (t < 62) & (x % 32 < 3)] = 2; t = x % 128; p[(t > 20) & (t < 30)] = 1; p[t == 21] = 2; back.append(p)
bg = np.zeros((256, 6, 40), np.uint8)
for i, p in enumerate(back): q = np.roll(p, 32, 1); q = np.concatenate([q, q[:, :64]], 1); bg[:, 2 * i:2 * i + 2] = planes(q, 2)
def lerp(keys, r):
    for (a, ca), (b, cb) in zip(keys, keys[1:]):
        if a <= r <= b: return [((ca >> s & 255) + ((cb >> s & 255) - (ca >> s & 255)) * (r - a) / (b - a)) for s in (16, 8, 0)]
# ---- 1, 2: the title
BANDS = [(0, 38), (38, 24), (62, 32), (94, 34), (128, 40), (168, 44), (212, 24)]     # first row, rows
SPEED = [5, 34, 72, 130, 215, 350, 150]                                              # 1/256 pixels a picture
SKY = [(0, 0x02030f), (45, 0x0d0a35), (100, 0x35166b), (145, 0x73309a), (178, 0xb9488f), (198, 0xf07a5a), (211, 0xffc266), (212, 0x7c3a80), (218, 0x3a1f66), (235, 0x0c0a30)]
def cloudbank(h, w, n, size, dark, sun):
    """heaps of balls as a height field, lit from the low sun behind; returns shade 0-1 or nan"""
    z = np.full((h, w), -1.0); nx = np.zeros((h, w)); ny = np.zeros((h, w)); yy, xx = np.mgrid[0:h, 0:w]; base = h - 3
    for k in range(n):
        cx = (k + rng.uniform(.1, .9)) * w / n; wide = size * rng.uniform(.8, 1.5); tall = min(h - 5, size * rng.uniform(.55, .95))
        for _ in range(26):
            u = rng.uniform(-1, 1); top = (1 - u * u) ** .7 * tall; r = max(2.5, rng.uniform(.16, .34) * tall); by = base - rng.uniform(0, 1) ** .7 * max(0, top - r) - r * .55; bx = cx + u * wide
            dx = (xx - bx + w / 2) % w - w / 2; dy = yy - by; q = r * r - dx * dx - dy * dy * 1.25; t = np.sqrt(np.maximum(q, 0)) + rng.uniform(0, r * .5); m = (q > 0) & (t > z)
            z[m] = t[m]; nx[m] = (dx / r)[m]; ny[m] = (dy / r)[m]
    fluff = noise(h, w, 1.15, 6) * .085; nx += np.roll(fluff, 3, 0) * 2; ny += fluff * 2
    s = .47 - .42 * ny - .16 * nx + fluff; hgt = np.clip((base - yy) / h, 0, 1); s = s * (.72 + .5 * hgt) + sun * np.clip(1 - hgt * 3.2, 0, 1) * .55 * np.clip(ny + .4, 0, 1)
    out = np.where((z > 0) & (yy < base + 1), s, np.nan); edge = (z > 0) & (yy >= base - 3) & (np.tile(BAYER, (h // 8 + 1, w // 8))[:h, :w] < (yy - base + 4) / 5); out[edge] = np.nan
    return out
pal, art = [], np.zeros((236, 512), int)
def mix(a, b, t): return [a[i] + (b[i] - a[i]) * t for i in range(3)]
def rgb(v): return [v >> 16, v >> 8 & 255, v & 255]
for b, (y0, h) in enumerate(BANDS):
    if b == 0:                                                # stars, a moon and its glow
        px = np.zeros((h, 512), int)
        for _ in range(150): px[rng.integers(1, h - 1), rng.integers(512)] = rng.choice([1, 2, 3, 4, 5, 6])
        for _ in range(9):
            y, x = rng.integers(2, h - 2), rng.integers(2, 510); px[y, x] = 7
            for a, c in ((0, 1), (1, 0), (0, -1), (-1, 0)): px[y + a, x + c] = 3
        yy, xx = np.mgrid[0:h, 0:512]; mx, my, r = 432, 18, 14; dx, dy = (xx - mx) / r, (yy - my) / r; q = dx * dx + dy * dy; nz = np.sqrt(np.maximum(0, 1 - q)); lit = np.clip(-.55 * dx + .45 * dy + .55 * nz, 0, 1)
        cr = noise(h, 512, 1.1, 8) * .06
        for a, c, d in ((-.3, -.25, .25), (.25, .35, .2), (-.1, .4, .14), (.35, -.3, .16), (-.5, .2, .13)): t = np.hypot(dx - a, dy - c) / d; cr = cr - .16 * (t < 1) + .1 * ((t >= 1) & (t < 1.35))
        px[q < 1] = np.clip(8 + dither((lit * (1 + cr) + cr * .6) * 7.2), 8, 15)[q < 1]
        pal.append([rgb(v) for v in (0x2a2c58, 0x474b80, 0x6a70a8, 0x8f97cc, 0xb8c0ea, 0xffe9c0, 0xffffff, 0x1a1638, 0x3a3154, 0x60516f, 0x8b7788, 0xb39c9e, 0xd6c2b4, 0xf0e2cc, 0xfffbe8)])
    elif b == 6:                                              # the sea: glints that get longer towards us
        yy = np.arange(h)[:, None] / h; v = np.zeros((h, 512))
        for y in range(h): t = noise(8, 512, 1.0, 4 + int(20 * (1 - y / h)), 200)[0]; v[y] = t
        v = np.clip((v - .55) * .8, 0, 1) * (1 - .55 * yy); px = np.clip(dither(v * 15), 0, 15); px[0] = 0
        pal.append([mix(rgb(0x4a2668), rgb(0xffc890), (i / 14) ** 1.2) for i in range(15)])
    else:
        far = 1 - (b - 1) / 4; s = cloudbank(h, 512, (13, 9, 6, 5, 4)[b - 1], (15, 25, 38, 50, 62)[b - 1], 0, .3 + .7 * b / 5)
        px = np.where(np.isnan(s), 0, np.clip(1 + dither(np.nan_to_num(s) * 14.5), 1, 15))
        dk, md, lt, hi = [rgb(v) for v in ((0x1f1150, 0x3a2478, 0x6549a4, 0x9c7fd0), (0x2c1560, 0x5b3494, 0x9a66c4, 0xe0b4ee), (0x3b1a6c, 0x7e429f, 0xc97fc8, 0xffdcf4), (0x451c68, 0x984a98, 0xe88fb4, 0xfff0e4), (0x3c1558, 0x8c3a80, 0xe87c86, 0xffe6b8))[b - 1]]
        pal.append([mix(dk, md, i / 5) if i < 5 else mix(md, lt, (i - 5) / 5) if i < 10 else mix(lt, hi, (i - 10) / 4) for i in range(15)])
    if b: px[0] = 0                                           # the colours change in this row
    art[y0:y0 + h] = px
sky4 = planes(np.concatenate([art, art[:, :384]], 1), 4); assert sky4.shape == (236, 4, 112)
def hl(c):
    v = [max(0, min(255, int(round(q)))) for q in c]; return (v[0] >> 4) << 8 | (v[1] >> 4) << 4 | v[2] >> 4, (v[0] & 15) << 8 | (v[1] & 15) << 4 | v[2] & 15
LOGO = [(0, 0xffd800), (26, 0xffd000), (37, 0xfff6c8), (48, 0xffe260), (57, 0xf7a81c), (61, 0xb85a10), (65, 0x7c2c08), (68, 0xc06a14), (71, 0xffc848), (77, 0xffe88c), (89, 0xe88a28), (235, 0xe88a28)]
B3 = 0x1020                                                   # the second playfield has colours 16 to 31
L = []; at = {}; shine = []
def m(*w): L.extend(w)
def mark(k): at.setdefault(k, []).append(len(L) + 1)
m(0x1fc, 3); mark('con0'); m(0x100, 0x0611); m(0x104, 0, 0x106, B3, 0x10c, 0x11, 0x108, 112, 0x10a, 400, 0x92, 0x18, 0x94, 0xb8, 0x8e, TOP << 8 | 0x81, 0x90, (TOP + 236 & 255) << 8 | 0xc1)
mark('con1'); m(0x102, 0)
for i in range(4): mark('fg'); m(0xe0 + 8 * i, 0, 0xe2 + 8 * i, 0)
for i in range(4): mark('bg'); m(0xe4 + 8 * i, 0, 0xe6 + 8 * i, 0)
for lo in (0, 1):
    m(0x106, B3 | 0x200 * lo); mark('pal%d' % lo)
    for i in range(16): m(0x180 + 2 * i, hl(lerp(SKY, 0))[lo] if not i else hl(lerp(LOGO, 0))[lo])
def bandpal(b):
    return [w for lo in (0, 1) for w in [0x106, B3 | 0x200 * lo] + [w for i, c in enumerate(pal[b]) for w in (0x1a2 + 2 * i, hl(c)[lo])]]
m(*bandpal(0)); starts = {y: b for b, (y, h) in enumerate(BANDS) if b}
TXT = [rgb(v) for v in (0xffffff, 0xffcf50, 0x120c30)]
for r in range(236):                                          # everything before the first visible pixel of its line
    y = TOP + r; sk, lg = hl(lerp(SKY, r)), hl(lerp(LOGO, r)); m((y & 255) << 8 | 0x07, 0xfffe)
    for lo in (0, 1):
        m(0x106, B3 | 0x200 * lo, 0x180, sk[lo])
        if r < 212:
            m(0x18c, lg[lo])
            if not lo and 32 <= r < 96: shine += [len(L) - 1, *lg]
    if r in starts: mark('con1'); m(0x102, 0)
    if r == 211:                                              # the picture may be sliding; the help below it stays. The last data of the line is in by now
        m((y & 255) << 8 | 0xc3, 0xfffe)
        for i in range(4): mark('fg2'); m(0xe0 + 8 * i, 0, 0xe2 + 8 * i, 0)
    if r == 212: m(*[w for lo in (0, 1) for w in [0x106, B3 | 0x200 * lo] + [w for i, t in enumerate(TXT) for w in (0x182 + 2 * i, hl(t)[lo])]])
    if r + 1 in starts: mark('mod'); m(0x10a, 400)
    elif r in starts: m(0x10a, 400); m(*bandpal(starts[r]))
    if y == 255: m(0xffd9, 0xfffe, *[0x1fe, 0] * 4)
m(0xffff, 0xfffe)
where = at['con0'] + at['pal0'] + at['pal1'] + at['fg'] + at['bg'] + at['con1'] + at['mod']; assert len(where) == 3 + 4 + 4 + 7 + 6, len(where)
info = where + [y for y, h in BANDS] + SPEED + at['fg2']; assert len(info) == 42
word = word2 = b''                                            # no longer needed
# ---- 5: the options
PAL = [0x001, 0x113, 0x225, 0x447, 0x88a, 0xfff, 0xd75, 0xfa7, 0x843, 0xc22, 0xf44, 0x711, 0xfd3, 0xa81, 0x3cf, 0x178]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import font8
def options(plus):
    im = Image.new('P', (256, 212), 0); font8.options(im, ('MSX', 'AMIGA', 'AGA', 'AGA+') if plus else ('MSX', 'AMIGA', 'AGA'))
    return struct.pack('>16H', *PAL) + planes(np.array(im), 4).tobytes()
opt, opt2 = options(0), options(1)
# ---- 6: drifting clouds, 128 x 64 in four sprites with dots of half the width: an even mesh, one dot in three, in three tones hardly brighter than the ground; sixteen bytes before each, and after
cl = b''
for g in range(2):
    y, x = np.mgrid[0:64, 0:256]; q = np.clip(1 - ((x - 127.5) / 126) ** 2 - ((y - 31.5) / 31) ** 2, 0, 1) ** .6; n = np.repeat(noise(64, 128, 1.9, 2), 2, 1); v = q * (.55 + .45 * n)
    px = np.where((x + y) % 3 == 0, (v > .10).astype(int) + (v > .30) + (v > .50), 0); pl = planes(px, 2)
    for i in range(4): cl += bytes(16) + pl[:, :, 8 * i:8 * i + 8].tobytes() + bytes(16)
# ---- 7: for each area: backdrop picture, the colour it shows through (255: none), mist and bright at the top and bottom, dark too: 2 + 6 x 3 bytes
W = {1: (0, 13, 0x070418, 0x120830, 0x24104e, 0x4a1f78, 0x5a2d8c, 0xa04cc0), 2: (0, 0, 0x100208, 0x1c0410, 0x300a24, 0x4c1238, 0x60184a, 0x8c2860), 3: (0, 0, 0x02100a, 0x041c14, 0x0a3024, 0x124c38, 0x1c6a4c, 0x30986c),
     4: (0, 0, 0x0c0a04, 0x181408, 0x2c2410, 0x443818, 0x5c4c24, 0x807038), 5: (1, 0, 0x02020e, 0x060420, 0x101048, 0x2c1460, 0xa8b8ff, 0xffd0f0), 6: (2, 0, 0x010604, 0x021008, 0x06180e, 0x0c3018, 0x0e3a20, 0x1c6034),
     7: (2, 0, 0x020208, 0x040414, 0x0a0a20, 0x141438, 0x1c1c4c, 0x303078), 8: (1, 0, 0x0a0102, 0x160204, 0x340608, 0x5c0e0a, 0xc04020, 0xff9040)}
W[9] = W[1][:1] + (0,) + W[1][2:]; W[10] = W[3]; W[11] = W[5]; W[12] = W[6]; W[13] = W[7]; W[0] = W[1]
areas = b''.join(bytes([W[i][0], W[i][1]]) + b''.join(bytes(rgb(v)) for v in W[i][2:]) for i in range(14))
parts = [bg.tobytes(), sky4.tobytes(), struct.pack('>%dH' % len(L), *L), struct.pack('>%dH' % len(info), *info), word, opt, cl, areas, word2, opt2, struct.pack('>%dH' % len(shine), *shine)]
import mkart; parts += list(mkart.parts()) + [open(R + '/build/samples2.bin', 'rb').read()]        # 11-13: shapes, explosions, their light; 14: the instruments
o = b''; off = []
off = [0] * 15; assert len(parts) == 15
for i in (0, 1, 2, 3, 4, 5, 9, 6, 7, 8, 10, 11, 12, 13, 14): o += bytes(-(len(o) + 64) % 16); off[i] = 64 + len(o); o += parts[i]        # 5 and 9, seen once, lie together: later the place of the explosions, see aga_init()
assert off[6] - off[5] >= 11 * 3456 + 10 * 1536 + 512
o += bytes(-(len(o) + 64) % 16); open(R + '/build/aga.bin', 'wb').write(struct.pack('>16I', *(off + [64 + len(o)])) + o)
print('aga.bin: %d bytes, title list %d' % (len(o) + 64, 2 * len(L)))
if len(sys.argv) > 1:
    q = Image.new('RGB', (512, 236)); w = q.load()
    for r in range(236):
        b = max(i for i, (y, h) in enumerate(BANDS) if y <= r)
        for x in range(512): w[x, r] = tuple(int(round(v)) for v in (pal[b][art[r, x] - 1] if art[r, x] else lerp(SKY, r)))
    q.resize((1536, 708), 0).save(sys.argv[1] + '/agasky.png')
    q = Image.new('RGB', (768, 256))
    for i, p in enumerate(back):
        t = W[(1, 5, 6)[i]]; w = np.zeros((256, 256, 3))
        for r in range(256): cs = np.array([mix(rgb(t[2 + 2 * k]), rgb(t[3 + 2 * k]), r / 255) for k in range(3)]); w[r] = cs[p[r]]
        q.paste(Image.fromarray(w.astype(np.uint8)), (256 * i, 0))
    q.resize((1536, 512), 0).save(sys.argv[1] + '/agaback.png')
